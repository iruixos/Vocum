"""Same-filesystem staging and reversible replacement of one Vocum AppImage."""
from __future__ import annotations

import ctypes
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile

from releases import (LEGACY_V3, UpdateError, authenticate, channel_for, download, latest,
                      order, require, selected_release, unique, version_choices)

# The builder appends a build identity after the SquashFS payload. It prevents a
# stale APPIMAGE pointing to an unrelated executable from becoming our target.
MARKER = b'\0Vocum-AppImage-v1\0'


def identity(info):
    raw = json.dumps(info, sort_keys=True, separators=(',', ':')).encode()
    return MARKER + hashlib.sha256(raw).digest()


def digest(path):
    hasher = hashlib.sha256()
    with path.open('rb') as stream:
        for chunk in iter(lambda: stream.read(256 * 1024), b''):
            hasher.update(chunk)
    return hasher.hexdigest()


def regular(path):
    st = path.lstat()
    require(stat.S_ISREG(st.st_mode) and st.st_uid == os.getuid() and st.st_nlink == 1
            and not st.st_mode & 0o6022 and st.st_mode & stat.S_IXUSR, 'manual')
    return st


def matches(path, info):
    marker = identity(info)
    with path.open('rb') as stream:
        stream.seek(-len(marker), os.SEEK_END)
        return stream.read() == marker


def lock(fd, mode):
    try:
        fcntl.flock(fd, mode | fcntl.LOCK_NB)
    except BlockingIOError as exc:
        raise UpdateError('busy') from exc


def exchange(parent, name, folder):
    """Both paths always exist. An unsupported filesystem leaves both intact."""
    try:
        rename = ctypes.CDLL(None, use_errno=True).renameat2
    except AttributeError as exc:
        raise UpdateError('manual') from exc
    rename.argtypes = (ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint)
    rename.restype = ctypes.c_int
    if rename(parent, os.fsencode(name), folder, b'pending', 2):  # RENAME_EXCHANGE
        err = ctypes.get_errno()
        raise OSError(err, os.strerror(err))


def clean_env():
    env = os.environ.copy()
    for name in ('APPDIR', 'APPIMAGE', 'ARGV0', 'OWD', 'APPIMAGE_EXTRACT_AND_RUN',
                 'APPIMAGE_MOUNT', 'TARGET_APPIMAGE', 'VOCUM_UPDATE_FD', 'VOCUM_UPDATE_ACK',
                 'VOCUM_APPIMAGE_EXTRACTED', 'VOCUM_UPDATE_RESULT'):
        env.pop(name, None)
    return env


def command(image, *args):
    """Preserve how the outer image was opened, never replay user-supplied arguments."""
    extract = (Path(os.getenv('APPDIR', '')).name.startswith('appimage_extracted_')
               or 'APPIMAGE_EXTRACT_AND_RUN' in os.environ or os.getenv('VOCUM_APPIMAGE_EXTRACTED') == '1')
    return [str(image), *(['--appimage-extract-and-run'] if extract else []), *args]


# These published builds require CUDA and implement the non-recording --check
# diagnostic. Never pass new or unknown flags to an older AppImage.
CUDA_ONLY = frozenset(('1.2.3', '1.2.4', *(f'1.3.0beta{i}' for i in range(1, 10))))


def supports_legacy_cuda():
    """Query only the current AppImage's own helper, with no audio graph."""
    helper = Path(__file__).resolve().parents[1] / 'lib/vocum/vocum-engine'
    try:
        probe = subprocess.run([str(helper), '--list-gpus'], stdin=subprocess.DEVNULL, capture_output=True,
                               env=clean_env(), timeout=8, check=True)
        result = json.loads(probe.stdout)
        return (isinstance(result, dict) and isinstance(result.get('gpus'), list)
                and any(isinstance(gpu, dict) and isinstance(gpu.get('id'), str) and gpu['id']
                        for gpu in result['gpus']))
    except (OSError, subprocess.SubprocessError, ValueError, RecursionError):
        return False


def probe_target(image, item):
    """Test both loaders before asking the GUI to disconnect a live microphone."""
    def run(flag):
        try:
            probe = subprocess.run(command(image, flag), capture_output=True,
                                   stdin=subprocess.DEVNULL, env=clean_env(), timeout=25)
        except (OSError, subprocess.TimeoutExpired) as exc:
            raise UpdateError('incompatible') from exc
        require(probe.returncode == 0, 'incompatible')
        return probe.stdout.strip()

    require(run('--version') == f'Vocum {item.version}'.encode(), 'incompatible')
    # Older AppImages may open the GUI on an unknown argument.
    if item.number >= order('1.3.0beta4', 1):
        try:
            result = json.loads(run('--check-runtime'))
        except (ValueError, RecursionError) as exc:
            raise UpdateError('incompatible') from exc
        require(isinstance(result, dict) and result.get('event') == 'runtime', 'incompatible')
    if item.version in CUDA_ONLY:
        try:
            result = json.loads(run('--check'))
        except (ValueError, RecursionError, UpdateError) as exc:
            raise UpdateError('cuda') from exc
        require(isinstance(result, dict) and result.get('event') == 'check'
                and isinstance(result.get('gpu'), str) and result['gpu'], 'cuda')


def supports_legacy_v3():
    # The first bundled builds need both this ISA level and glibc 2.43.
    # The actual signed executable must still pass its own loader probe.
    try:
        name, version = os.confstr('CS_GNU_LIBC_VERSION').split()
        if name != 'glibc' or tuple(map(int, version.split('.')[:2])) < (2, 43):
            return False
        result = subprocess.run(['/lib64/ld-linux-x86-64.so.2', '--help'], env={'LC_ALL': 'C'},
                                capture_output=True, stdin=subprocess.DEVNULL, timeout=3)
        return result.returncode == 0 and b'x86-64-v3 (supported, searched)' in result.stdout
    except (AttributeError, OSError, ValueError, subprocess.TimeoutExpired):
        return False


class Installation:
    def __init__(self, image, info, key):
        self.image, self.info, self.key = image, info, key
        self.parent = image.parent
        require(os.getuid() == os.geteuid() != 0 and image.is_absolute()
                and image.resolve(strict=True) == image, 'manual')
        self.parent_stat = self.parent.stat()
        require(self.parent_stat.st_uid == os.getuid() and not self.parent_stat.st_mode & 0o022
                and os.access(self.parent, os.W_OK | os.X_OK), 'manual')
        self.original = regular(image)
        require(matches(image, info), 'manual')
        self.image_fd = os.open(image, os.O_RDONLY | os.O_NOFOLLOW)
        try:
            require(os.path.samestat(self.original, os.fstat(self.image_fd)), 'changed')
            lock(self.image_fd, fcntl.LOCK_SH)
        except BaseException:
            os.close(self.image_fd)
            raise
        # Share the original lock and recovery record across preview/stable transitions.
        scope = (image.name, 'stable', info['edition'], info['key_sha256'])
        token = hashlib.sha256(os.fsencode('\0'.join(scope))).hexdigest()[:20]
        self.folder = self.parent / ('.vocum-update-' + token)
        self.pending = self.folder / 'pending'
        self.state_file = self.folder / 'state.json'
        self.folder_fd = None
        self.release = self.selected = None
        self.version_cache = {}
        self.choices = {}
        self.current = order(info['version'], info['revision'])

    def reserve(self):
        if self.folder_fd is None:
            self.folder.mkdir(mode=0o700, exist_ok=True)
            st = self.folder.lstat()
            require(stat.S_ISDIR(st.st_mode) and st.st_uid == os.getuid() and not st.st_mode & 0o077
                    and st.st_dev == self.parent_stat.st_dev, 'manual')
            self.parent_fd = os.open(self.parent, os.O_DIRECTORY | os.O_NOFOLLOW)
            self.folder_fd = os.open(self.folder, os.O_DIRECTORY | os.O_NOFOLLOW)
            require(os.path.samestat(os.fstat(self.folder_fd), st), 'changed')
        lock(self.folder_fd, fcntl.LOCK_EX)
        self.check_dirs()
        self.check_original()
        self.state = {}
        if self.state_file.exists() or self.state_file.is_symlink():
            saved = self.state_file.lstat()
            require(stat.S_ISREG(saved.st_mode) and saved.st_uid == os.getuid() and saved.st_nlink == 1
                    and not saved.st_mode & 0o077 and saved.st_size <= 4096, 'changed')
            state = json.loads(self.state_file.read_text(), object_pairs_hook=unique)
            require(type(state) is dict, 'changed')
            self.state = state
        if 'trial' in self.state:
            # Reaching a new primary GUI proves this installation opened after
            # an interrupted exchange. Reconcile only the recorded pair.
            trial = self.state['trial']
            require(type(trial) is list and len(trial) == 2, 'changed')
            regular(self.pending)
            actual = [digest(self.image), digest(self.pending)]
            require(actual in (trial, trial[::-1]), 'changed')
            del self.state['trial']
            self.save()

    def check_original(self):
        actual = regular(self.image)
        require(os.path.samestat(self.original, actual)
                and self.original.st_ctime_ns == actual.st_ctime_ns
                and self.original.st_size == actual.st_size, 'changed')

    def check_dirs(self):
        require(os.path.samestat(self.parent_stat, self.parent.lstat())
                and os.path.samestat(self.parent_stat, os.fstat(self.parent_fd))
                and os.path.samestat(self.folder.lstat(), os.fstat(self.folder_fd))
                and self.image.resolve(strict=True) == self.image, 'changed')
        require(not self.parent.stat().st_mode & 0o022 and not self.folder.stat().st_mode & 0o077
                and os.access(self.parent, os.W_OK | os.X_OK), 'manual')

    def save(self):
        with tempfile.NamedTemporaryFile(dir=self.folder, delete=False) as out:
            out.write(json.dumps(self.state).encode())
            out.flush()
            os.fsync(out.fileno())
        os.replace(out.name, self.state_file)
        os.fsync(self.folder_fd)

    def check(self, progress, *, include_prereleases=False):
        self.choices.clear()
        self.release = self.selected = None
        self.check_original()
        item, raw, sig = latest(self.key, self.info['edition'],
                                include_prereleases=include_prereleases, current=self.current)
        require(item.source_tag is None or include_prereleases, 'channel')
        if item.number <= self.current:
            return None
        return self.stage_verified(item, raw, sig, progress)

    def list_versions(self, *, include_prereleases, refresh=False, index=None):
        """Browsing leaves any prepared update and the installed image alone."""
        self.choices.clear()
        self.check_original()
        legacy = (self.info['edition'] == 'x86_64' and self.current >= order('1.3.0beta4', 1)
                  and supports_legacy_v3())
        choices = version_choices(self.key, self.info['edition'], self.current,
                                  include_prereleases=include_prereleases,
                                  cache=self.version_cache, refresh=refresh, legacy=legacy, index=index)
        if any(c.release.version in CUDA_ONLY for c in choices) and not supports_legacy_cuda():
            choices[:] = [c for c in choices if c.release.version not in CUDA_ONLY]
            choices.warning = choices.warning or 'cuda'

        def old_bundle(choice):
            return choice.release.version in LEGACY_V3 and choice.release.edition == 'x86_64-v3'

        if any(map(old_bundle, choices)) and not supports_legacy_v3():
            choices[:] = [c for c in choices if not old_bundle(c)]
            choices.warning = choices.warning or 'hardware'
        offers = {choice.release.digest: choice for choice in choices}
        require(len(offers) == len(choices), 'conflict')
        self.choices = offers
        return choices

    def select(self, identity, progress, *, include_prereleases, legacy=False):
        """Only a single-use digest from this session's verified menu can select a build."""
        self.release = self.selected = None
        choice = self.choices.get(identity)
        self.choices.clear()
        require(choice and choice.release.number != self.current, 'selection')
        require(not choice.prerelease or include_prereleases, 'channel')
        require(legacy == (choice.release.edition != self.info['edition']), 'selection')
        self.check_original()
        self.version_cache.pop(choice.release.source_tag, None)
        item, raw, sig = selected_release(self.key, self.info['edition'], choice)
        return self.stage_verified(item, raw, sig, progress, choice=choice)

    def stage_verified(self, item, raw, sig, progress, *, choice=None):
        require(item.number > self.current if choice is None else item == choice.release, 'downgrade')
        # Current and offline checks leave no hidden files at the install path.
        self.reserve()
        require(self.state.get('failed') != item.digest, 'failed')
        self.check_target(item, choice)
        # The v3 edition has its own state scope. Do not import a v3 hash
        # into the automatic replay limits for standard x86_64.
        if item.edition == self.info['edition']:
            self.remember(item, choice=choice)
        self.save()
        self.old_hash = digest(self.image)
        if self.pending.exists() or self.pending.is_symlink():
            regular(self.pending)
        if not self.pending.exists() or digest(self.pending) != item.digest:
            self.stage(item, progress)
        self.raw, self.sig = raw, sig
        self.validate(item)
        probe_target(self.pending, item)
        self.release = item
        self.selected = choice
        return item

    def remember(self, item, *, choice=None):
        """An intentional switch never lowers either automatic replay limit."""
        current = [*item.number, item.digest]
        early = choice.prerelease if choice else item.source_tag is not None
        record = 'highest_preview' if early else 'highest'
        advance = True
        for name in ('highest', 'highest_preview'):
            if name not in self.state:
                continue
            previous = self.state[name]
            require(type(previous) is list and len(previous) == len(current)
                    and all(type(n) is int for n in previous[:-1]), 'changed')
            if current[:-1] == previous[:-1]:
                require(current == previous, 'downgrade')
            elif choice is not None:
                if name == record and current[:-1] < previous[:-1]:
                    advance = False
            elif name == 'highest' or record == 'highest_preview':
                require(current[:-1] > previous[:-1], 'downgrade')
        if advance:
            self.state[record] = current

    def stage(self, item, progress):
        # Fixed scratch name inside an exclusively locked, owner-only directory.
        # Reclaim an interrupted download before measuring the available space.
        scratch = self.folder / 'partial'
        scratch.unlink(missing_ok=True)
        require(shutil.disk_usage(self.folder).free > item.size + 1024 * 1024, 'space')
        try:
            with scratch.open('xb') as out:
                download(item, out, progress)
                out.flush()
                os.fchmod(out.fileno(), 0o700)
                os.fsync(out.fileno())
            self.check_dirs()
            os.replace(scratch, self.pending)
            os.fsync(self.folder_fd)
        finally:
            scratch.unlink(missing_ok=True)

    def check_target(self, item, choice):
        if item.edition != self.info['edition']:
            require(choice and choice.release == item and self.info['edition'] == 'x86_64'
                    and item.edition == 'x86_64-v3' and item.number < self.current
                    and item.version in LEGACY_V3, 'edition')
        if item.edition == 'x86_64-v3' and item.version in LEGACY_V3:
            require(supports_legacy_v3(), 'incompatible')

    def validate(self, item):
        require(item and authenticate(self.raw, self.sig, self.key, item.edition,
                                      source_tag=item.source_tag, allow_preview=item.source_tag is not None) == item,
                'signature')
        self.check_dirs()
        self.check_original()
        require(digest(self.image) == self.old_hash, 'changed')
        expected = dict(self.info, edition=item.edition, version=item.version, revision=item.revision, channel=channel_for(item.version))
        require(regular(self.pending).st_size == item.size and digest(self.pending) == item.digest,
                'corrupt')
        require(matches(self.pending, expected), 'incompatible')

    def prepare(self):
        if self.selected is None:
            require(self.release and self.release.number > self.current, 'downgrade')
        else:
            require(self.release == self.selected.release and self.release.number != self.current, 'selection')
        self.check_target(self.release, self.selected)
        try:
            lock(self.image_fd, fcntl.LOCK_EX)
            self.validate(self.release)
            require(shutil.disk_usage(self.folder).free > 1024 * 1024, 'space')
            # Write-ahead record. Its presence alone never authorizes a swap.
            self.state['trial'] = [self.old_hash, self.release.digest]
            self.save()
            os.fsync(self.parent_fd)
        except Exception:
            # A failed upgrade from a shared flock can lose the original lock.
            # Rejoin ordinary launches when installation is cancelled.
            lock(self.image_fd, fcntl.LOCK_SH)
            raise

    def swap(self):
        self.check_target(self.release, self.selected)
        self.validate(self.release)
        exchange(self.parent_fd, self.image.name, self.folder_fd)
        try:
            self.sync()
        except OSError:
            # No launch has been attempted. Put the original back if both
            # files are still ours, without quarantining an untested build.
            self.restore(failed=False)
            raise

    def sync(self):
        os.fsync(self.parent_fd)
        os.fsync(self.folder_fd)

    def restore(self, *, failed=True):
        self.check_dirs()
        require(os.path.samestat(self.original, regular(self.pending))
                and digest(self.pending) == self.old_hash, 'changed')
        regular(self.image)
        with self.image.open('rb') as unsuccessful:
            lock(unsuccessful.fileno(), fcntl.LOCK_EX)
            require(digest(self.image) == self.release.digest, 'changed')
            exchange(self.parent_fd, self.image.name, self.folder_fd)
        self.sync()
        if failed:
            self.state['failed'] = self.release.digest
        self.finish()

    def finish(self):
        self.state.pop('trial', None)
        self.save()
