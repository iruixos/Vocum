"""AppImage entry point. The desktop never receives signing credentials or file operations."""
from __future__ import annotations

import json
import os
from pathlib import Path
import select
import signal
import stat
import subprocess
import sys
import threading
import time

HERE = Path(__file__).resolve().parent
APPDIR = HERE.parents[1]
GUI = APPDIR / 'usr/bin/vocum'
KEY = HERE / 'public.pem'
EXIT_UPDATE = 42
EXIT_RESUME_FILTER = 43

# Run under Python -I so imports cannot come from the working directory.
sys.path.insert(0, str(HERE))
from coordination import Link, preferences
from installation import Installation, clean_env, command, digest, regular
from releases import PICKER_CACHE_SECONDS, STAGES, UpdateError, publication_index, require


def acknowledge(info):
    raw = os.environ.pop('VOCUM_UPDATE_ACK', '')
    if not raw.isdecimal() or len(raw) > 8 or int(raw) < 3:
        return
    fd = int(raw)
    try:
        if stat.S_ISFIFO(os.fstat(fd).st_mode):
            try:
                os.write(fd, f"{info['version']} {info['revision']}\n".encode())
                return True
            finally:
                os.close(fd)
    except OSError:
        pass


def launch(install, resume, result):
    """Run the outer image and wait only for its new primary GUI, never a worker."""
    env = clean_env()
    args = ['--login-filter'] if resume else []
    env['VOCUM_UPDATE_RESULT'] = result
    read, write = os.pipe()
    try:
        env['VOCUM_UPDATE_ACK'] = str(write)
        try:
            proc = subprocess.Popen(command(install.image, *args), cwd=install.parent, env=env, pass_fds=(write,),
                                    stdin=subprocess.DEVNULL, start_new_session=True)
        except OSError:
            return 'failed'
        finally:
            os.close(write)
        expected = install.release if result == 'updated' else None
        ready = (f"{expected.version} {expected.revision}\n" if expected else
                 f"{install.info['version']} {install.info['revision']}\n").encode()
        if select.select([read], [], [], 40)[0] and os.read(read, 128) == ready:
            return 'started'
        try:
            proc.wait(timeout=2)
            return 'failed'
        except subprocess.TimeoutExpired:
            # A slow application may be waiting for a desktop or a user dialog.
            # Never start a second copy or overwrite an image with a live GUI.
            return 'waiting'
    finally:
        os.close(read)


def restart(install, resume, link=None):
    try:
        link.swap(install) if link is not None else install.swap()
        status = launch(install, resume, 'updated')
        if status == 'started':
            install.finish()
        elif status == 'failed':
            install.restore()
            # The restored file is again the original, currently locked inode.
            os.close(install.image_fd)
            return int(launch(install, resume, 'restored') == 'failed')
        return 0
    except (OSError, UpdateError, ValueError) as error:
        print(f'Vocum could not complete the update ({error}).', file=sys.stderr)
        # Reopen only the positively identified original. A sync error can
        # happen after exchange, so do not assume which name it occupies.
        try:
            install.check_dirs()
            regular(install.image)
            if digest(install.image) == install.old_hash:
                os.close(install.image_fd)
                return int(launch(install, resume, 'unchanged') == 'failed')
        except (OSError, UpdateError):
            pass
        return 1


class Session:
    def __init__(self, channel, install, info):
        self.channel = channel
        self.install = install
        self.link = None
        self.info = info
        self.confirmed = None
        self.resume = False
        self.index = None
        self.index_until = 0
        self.index_error = None

    def send(self, kind, **data):
        payload = (json.dumps(dict(type=kind, **data), separators=(',', ':')) + '\n').encode()
        while payload:
            payload = payload[os.write(self.channel[1], payload):]

    def progress(self, item, received):
        self.send('progress', version=item.version, revision=item.revision, id=item.digest,
                  received=received, total=item.size)

    def browse(self, previews, refresh):
        # Look up dates and recovery hints at most once per menu. A failed
        # refresh may retain unexpired labels, never stale discovery hints.
        queried = False

        def lookup():
            nonlocal queried
            expired = time.monotonic() >= self.index_until
            if not queried and (refresh or expired):
                queried = True
                try:
                    self.index = publication_index()
                    self.index_error = None
                except (OSError, UpdateError) as exc:
                    self.index_error = 'limited' if str(exc) == 'limited' else 'history'
                    if expired:
                        self.index = None
                if expired or not self.index_error:
                    self.index_until = time.monotonic() + PICKER_CACHE_SECONDS
            if self.index_error:
                raise UpdateError(self.index_error)
            return self.index

        choices = self.install.list_versions(include_prereleases=previews, refresh=refresh, index=lookup)
        if choices and choices.warning != 'limited' and not queried:
            try:
                lookup()
            except UpdateError:
                pass
        dates = self.index.dates if self.index and time.monotonic() < self.index_until else {}
        items = [dict(self.describe(c.release, c.prerelease),
                      published_at=dates.get(c.release.source_tag or c.release.label, ''))
                 for c in choices]
        self.send('versions', warning=choices.warning, items=items)

    def describe(self, item, early):
        return dict(version=item.version, revision=item.revision, id=item.digest,
                    prerelease=early, latest=item.source_tag is None,
                    downgrade=item.number < self.install.current,
                    legacy_v3=item.edition != self.info['edition'])

    def can_resume(self, item):
        # --login-filter opens the target's saved microphone. Stable and beta
        # have independent profiles. Don't assume a profile for other stages.
        current, target = self.install.current, item.number
        early = self.install.selected.prerelease if self.install.selected else item.source_tag is not None
        return (target > current and target[3] == current[3]
                and STAGES[target[3]] == ('beta' if early else None))

    def share(self, *, saved=False, conflict=False):
        """Invalidate every offer and picker selection tied to an old generation."""
        if self.install:
            self.install.release = self.install.selected = None
            self.install.choices.clear()
        self.send('coordination', verity=self.link.describe(), saved=saved, conflict=conflict)

    def serve(self):
        try:
            with os.fdopen(self.channel[0], 'rb') as stream:
                started = False
                self.link = Link('Vocum', self.install)
                for line in self.link.messages(stream):
                    if line is None:
                        changed = self.link.refresh()
                        if started and changed:
                            self.share()
                        continue
                    if len(line) > 4096 or not line.endswith(b'\n'):
                        break
                    msg = json.loads(line)
                    if not isinstance(msg, dict):
                        break
                    kind = msg.get('type')
                    if not started:
                        if kind != 'started' or msg.get('version') != self.info['version']:
                            break
                        started = True
                        restarted = acknowledge(self.info)
                        self.send('hello', supported=self.install is not None, verity=self.link.describe(), revision=self.info['revision'],
                                  result=os.environ.get('VOCUM_UPDATE_RESULT', '') if restarted else '')
                        continue
                    try:
                        require(self.install, 'manual')
                        if self.link.refresh():
                            self.share(conflict=True)
                            continue
                        if kind == 'sync_preferences':
                            try:
                                self.link.save(msg)
                            except (UpdateError, OSError, ValueError, RecursionError):
                                self.link.refresh()
                                self.share(conflict=True)
                            else:
                                self.share(saved=True)
                            continue
                        generation = msg.pop('verity_generation', None)
                        if ((self.link.linked and (type(generation) is not int
                                                  or generation != self.link.data['generation']))
                                or (not self.link.linked and generation is not None)):
                            self.share(conflict=True)
                            continue
                        self.link.validate_request(msg)
                        if kind == 'versions':
                            previews = msg.get('include_prereleases', False)
                            refresh = msg.get('refresh', False)
                            require(type(previews) is bool and type(refresh) is bool)
                            self.browse(previews, refresh)
                        elif kind == 'select':
                            previews = msg.get('include_prereleases')
                            legacy = msg.get('legacy_v3', False)
                            require(type(previews) is bool and type(legacy) is bool and
                                    isinstance(msg.get('id'), str), 'selection')
                            item = self.install.select(msg['id'], self.progress, include_prereleases=previews,
                                                       legacy=legacy)
                            self.send('ready', selected=True, can_resume=self.can_resume(item),
                                      **self.describe(item, self.install.selected.prerelease))
                        elif kind == 'check':
                            previews = msg.get('include_prereleases', False)
                            require(type(previews) is bool)
                            self.send('checking')
                            release = self.install.check(self.progress, include_prereleases=previews)
                            if release:
                                self.send('ready', version=release.version, revision=release.revision,
                                          can_resume=self.can_resume(release),
                                          prerelease=release.source_tag is not None, id=release.digest)
                            else:
                                self.send('current')
                        elif kind in ('install', 'switch'):
                            item = self.install.release
                            require(item and msg.get('id') == item.digest and type(msg.get('resume')) is bool,
                                    'changed')
                            choice = self.install.selected
                            require((kind == 'switch') == (choice is not None), 'selection')
                            if choice is not None:
                                require(item == choice.release and msg.get('legacy_v3') is
                                        (item.edition != self.info['edition']), 'selection')
                                require(msg.get('include_prereleases') is True or not choice.prerelease, 'channel')
                            else:
                                require(item.number > self.install.current, 'downgrade')
                            require(not msg['resume'] or self.can_resume(item), 'selection')
                            if self.link.refresh():
                                self.share(conflict=True)
                                continue
                            self.install.prepare()
                            self.resume = msg['resume']
                            self.confirmed = time.monotonic()
                            self.send('quit', id=item.digest)
                            return
                        else:
                            self.send('error', code='invalid')
                    except UpdateError as exc:
                        self.send('versions' if kind == 'versions' else 'error', code=str(exc))
                    except (ValueError, OSError, TypeError, RecursionError) as exc:
                        print(f'Vocum update error ({type(exc).__name__}).', file=sys.stderr)
                        self.send('versions' if kind == 'versions' else 'error', code='storage')
        except (ValueError, OSError, RecursionError):
            pass
        finally:
            os.close(self.channel[1])


def main():
    os.umask(0o077)
    info = json.loads((HERE / 'build.json').read_bytes())
    install = None
    try:
        require(Path(os.environ['APPDIR']).resolve() == APPDIR, 'manual')
        require(APPDIR.name.startswith(('.mount_', 'appimage_extracted_')), 'manual')
        install = Installation(Path(os.environ['APPIMAGE']), info, KEY)
    except UpdateError as exc:
        # An exclusive image lock spans the old GUI's shutdown and exchange.
        # Don't race that handoff by starting another primary in the middle.
        if str(exc) == 'busy':
            return 0
    except (KeyError, ValueError, OSError):
        pass  # Filtering still works, even on read-only installations.
    from_gui, send = os.pipe()
    receive, to_gui = os.pipe()
    session = Session((from_gui, to_gui), install, info)
    env = dict(os.environ, VOCUM_UPDATE_FD=f'{receive},{send}')
    for name in ('VOCUM_UPDATE_ACK', 'VOCUM_UPDATE_RESULT'):
        env.pop(name, None)
    proc = subprocess.Popen([GUI, *sys.argv[1:]], env=env, pass_fds=(receive, send))
    os.close(receive)
    os.close(send)
    for sig in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        signal.signal(sig, lambda number, frame: proc.send_signal(number))
    # Network waits cannot hold a normal quit open. Only the installer handshake
    # can request a swap, and the child must also return the reserved exit code.
    worker = threading.Thread(target=session.serve, daemon=True)
    worker.start()
    result = proc.wait()
    if (result in (EXIT_UPDATE, EXIT_RESUME_FILTER) and session.confirmed is not None
            and time.monotonic() - session.confirmed < 60):
        worker.join(timeout=1)
        # Filtering needs both consent in the prompt and a clean shutdown
        # with the selected device still active and its settings saved.
        return restart(install, session.resume and result == EXIT_RESUME_FILTER, session.link)
    return result if result >= 0 else 128 - result


if __name__ == '__main__':
    sys.exit(main())
