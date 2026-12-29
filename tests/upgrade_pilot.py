"""Exercise real GUI upgrades on disposable AppImages, without a web server.

Run explicitly as a regular user. All test transport and button automation are
inserted only in the temporary builds. No production code supports test feeds.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PACKER = ROOT / 'packaging/appimage'
sys.path.insert(0, str(ROOT / "packaging"))
from vocum_build import VERSION, release_tag
sys.path.pop(0)
prefix, patch = re.match(r'^(\d+\.\d+)\.(\d+)', VERSION).groups()
FIRST = VERSION
# A beta follows an older stable build on GitHub's Latest route.
STABLE = '1.2.4' if 'beta' in VERSION else FIRST
NEXT, FINAL, BROKEN = (f'{prefix}.{int(patch) + i}' for i in range(1, 4))
PREVIEW = FINAL + '-rc.1'

# Exercise the normal HTTPS redirect and bounded response path, replacing only
# the connection at its network boundary with a local HTTP response.
TRANSPORT = r'''
import io
class FixtureConnection:
    def __init__(self, host, **kwargs):
        self.host = host

    def request(self, method, path, headers):
        assert method == 'GET' and 'Authorization' not in headers
        self.path = path
        with (Path.home() / 'requests').open('a') as log:
            print(self.host, path, file=log)

    def getresponse(self):
        name = self.path.split('/')[-1]
        stable = Path.home() / 'release'
        preview = Path.home() / 'preview'
        # The feed and Latest routes are independent of the signed labels.
        root = '/iruixos/Vocum/releases'
        content, location = None, None
        if self.host == 'github.com':
            if self.path == root + '.atom':
                content = (Path.home() / 'releases.atom').read_bytes()
            elif self.path == root + '/latest/download/' + name:
                location = 'https://github.com' + root + '/download/' + (stable / 'github-tag').read_text() + '/' + name
            else:
                for folder in (stable, preview):
                    if folder.exists() and self.path == root + '/download/' + (folder / 'github-tag').read_text() + '/' + name:
                        if (folder / name).is_file():
                            location = 'https://release-assets.githubusercontent.com/' + folder.name + '/' + name
                        break
        elif self.host == 'api.github.com':
            content = json.dumps([dict(tag_name=(folder / 'github-tag').read_text(),
                                       published_at='2026-12-18T13:30:00Z')
                                  for folder in (stable, preview) if folder.exists()]).encode()
        else:
            assert self.host == 'release-assets.githubusercontent.com'
            content = (Path.home() / self.path.lstrip('/')).read_bytes()
        if content is None:
            status = '302 Found\r\nLocation: ' + location if location else '404 Not Found'
            data = f'HTTP/1.1 {status}\r\nContent-Length: 0\r\n\r\n'.encode()
        else:
            data = f'HTTP/1.1 200 OK\r\nContent-Length: {len(content)}\r\n\r\n'.encode() + content
        self.makefile = lambda mode: io.BytesIO(data)
        result = http.client.HTTPResponse(self)
        result.begin()
        return result

    def close(self):
        pass
http.client.HTTPSConnection = FixtureConnection
'''

ENGINE = r'''#!/usr/bin/python3 -IB
import json, os, sys
from pathlib import Path

assert all(k not in os.environ for k in ('VOCUM_UPDATE_FD', 'VOCUM_UPDATE_RESULT', 'VOCUM_UPDATE_ACK'))
def log(line):
    with (Path.home() / 'audio').open('a') as output:
        print(line, file=output)
def send(**fields):
    print(json.dumps(fields), flush=True)
if '--check-runtime' in sys.argv:
    send(event='runtime', qt='6.8.2', pipewire='1.4.2')
elif sys.argv[1:] == ['--list-gpus']:
    send(gpus=[dict(id='GPU-00000000-0000-0000-0000-000000000001',
                    name='Test GPU', bus='0000:01:00.0')])
elif '--list' in sys.argv:
    send(default='test', sources=[dict(id='test', name='Studio microphone')])
else:
    assert sys.argv[1:] == ['--input', 'test', '--strength', '71', '--model', 'cadence']
    log('start')
    send(event='ready', gpu='Test GPU', cpuOnly=False)
    for line in sys.stdin:
        message = json.loads(line)
        if message.get('stop'):
            log('stop')
            break
        if 'monitor' in message:
            log('monitor on' if message['monitor'] else 'monitor off')
            send(event='monitor', enabled=message['monitor'])
'''

def require(condition, reason):
    if not condition:
        raise AssertionError(reason)


def checksum(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def run(*args, **kwargs):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL, **kwargs)


def prepare(work, runtime, bundled, v3_libraries):
    # No test key or test transport ever touches the source or release tree.
    src = work / 'source'
    src.mkdir()
    for name in ('ui', 'audio', 'engine', 'packaging', 'resources', 'service', 'tests'):
        shutil.copytree(ROOT / name, src / name, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
    for pattern in ('*.md', 'Makefile', 'PKGBUILD', 'LICENSE', 'COPYING.*', 'sign_updates.py'):
        for file in ROOT.glob(pattern):
            shutil.copy2(file, src / file.name)
    password = work / 'passphrase'
    password.write_text(secrets.token_hex(32))
    password.chmod(0o600)
    run('openssl', 'genpkey', '-algorithm', 'ED25519', '-aes-256-cbc',
        '-pass', f'file:{password}', '-out', work / 'pilot.pem')
    updater = src / 'packaging/updater'
    run('openssl', 'pkey', '-in', work / 'pilot.pem', '-passin', f'file:{password}',
        '-pubout', '-out', updater / 'public.pem')
    with (updater / 'releases.py').open('a') as f:
        f.write(TRANSPORT)
    main = src / 'ui/main.cpp'
    source = main.read_text()
    # Simulate several versions with one compile. The CLI and GUI both read the
    # build identity which the pilot changes before repacking each fixture.
    source = source.replace('int main(int argc, char **argv) {',
                            '#include "../tests/pilot_driver.hpp"\nint main(int argc, char **argv) {')
    source = source.replace('std::puts("Vocum " VOCUM_VERSION);',
                            'std::puts(("Vocum " + pilot::version()).toUtf8().constData());')
    source = source.replace('setApplicationVersion(QStringLiteral(VOCUM_VERSION))',
                            'setApplicationVersion(pilot::version())')
    main.write_text(source.replace('return app.exec();', 'pilot::start(window);\n    return app.exec();'))
    appimage = src / 'packaging/appimage'
    # Build the genuine AppDir, then swap the audio executable for a deterministic
    # protocol peer before any GUI is started. Leave ordinary release builders intact.
    stage = work / 'appdir'
    code = ('import build, shutil, sys; from types import SimpleNamespace; from pathlib import Path; '
            'build.pack_appdir=lambda appdir,runtime,target:shutil.copytree(appdir,sys.argv[1],symlinks=True); '
            'build.build(SimpleNamespace(runtime=Path(sys.argv[2]),runtime_licenses=Path("runtime-licenses"),'
            'revision=1,portable=False,compat_v3=False,v3_libraries=Path(sys.argv[4]) if sys.argv[4] else None,'
            'system_libs=sys.argv[3]=="system",output_dir=Path(sys.argv[1]).parent))')
    run(sys.executable, '-B', '-c', code, stage, runtime, 'bundled' if bundled else 'system',
        str(v3_libraries.resolve()) if v3_libraries else '', cwd=appimage)
    engine = stage / 'usr/lib/vocum/vocum-engine'
    engine.write_text(ENGINE)
    engine.chmod(0o755)
    return src, stage


def make_release(work, runtime, src, stage, version):
    update = stage / 'usr/updates'
    info = json.loads((update / 'build.json').read_text())
    info.update(version=version, channel='preview' if version == PREVIEW or 'beta' in version else 'stable')
    (update / 'build.json').write_text(json.dumps(info, sort_keys=True, separators=(',', ':')))
    (update / 'changes.md').write_text(
        f'Changes for **{version}**.\n\n' + 'The microphone and strength settings were preserved.\n\n' * 25)
    if version == BROKEN:
        # Pass the CLI preflight, then exit before the new GUI acknowledges startup.
        launcher = stage / 'AppRun'
        launcher.write_text(launcher.read_text().replace('set -eu', 'set -eu\n[ "$#" -gt 0 ] || exit 17'))
    output = work / f"Vocum-{version}-{info['edition']}.AppImage"
    run(sys.executable, '-B', '-c', 'import build,sys;from pathlib import Path;build.pack_appdir(*map(Path,sys.argv[1:]))',
        stage, runtime, output, cwd=src / 'packaging/appimage')
    pkg = src / 'PKGBUILD'
    pkg.write_text(re.sub(r'^pkgver=.*$', 'pkgver=' + version, pkg.read_text(), flags=re.M))
    directory = work / ('signed-' + version)
    run(sys.executable, '-B', src / 'sign_updates.py', 'create', '--out', directory,
        '--key', work / 'pilot.pem', '--passphrase-file', work / 'passphrase', output)
    require(json.loads((directory / 'updates-v1.json').read_text())['tag'] == release_tag(version), 'label')
    (directory / 'github-tag').write_text('early-access' if version == PREVIEW else release_tag(version))
    output.rename(directory / output.name)
    return directory / output.name
def exercise(work, screenshots):
    src = work / 'source'
    stage = work / 'appdir'
    assets = {v: next((work / ('signed-' + v)).glob('*.AppImage')) for v in dict.fromkeys((STABLE, FIRST, NEXT, PREVIEW, FINAL, BROKEN))}
    live = work / 'My Vocum – pilot.AppImage'
    shutil.copy2(assets[FIRST], live)
    env = dict(PATH=os.defpath, HOME=str(work), TMPDIR=str(work), QT_QPA_PLATFORM='offscreen',
               XDG_RUNTIME_DIR=str(work), XDG_CONFIG_HOME=str(work / 'config'),
               XDG_DATA_HOME=str(work / 'data'), XDG_CACHE_HOME=str(work / 'cache'),
               DBUS_SESSION_BUS_ADDRESS='disabled:')
    settings = work / 'config/Vocum' / ('VocumBeta.conf' if 'beta' in VERSION else 'Vocum.conf')
    settings.parent.mkdir(parents=True, exist_ok=True)
    desktop = work / 'config/autostart' / ('vocum-beta-login.desktop' if 'beta' in VERSION else 'vocum-login.desktop')
    desktop.parent.mkdir(exist_ok=True)
    desktop.write_text(f'[Desktop Entry]\nExec="{live}" --appimage-extract-and-run --login\n')
    desktop_hash = checksum(desktop)

    def profile(auto=True, hour=6, early=False, theme='dark'):
        settings.write_text(f'[General]\ntheme={theme}\nstrength=71\ninput=test\n\n[updates]\n'
                            f'automatic={str(auto).lower()}\nintervalHours={hour}\nincludePrereleases={str(early).lower()}\n')

    def publish(version, name='release'):
        target = work / name
        if target.exists():
            shutil.rmtree(target)
        shutil.copytree(assets[version].parent, target)
        return target / assets[version].name

    def scenario(mode, *expected, args=None, **extra):
        for name in ('requests', 'audio', 'events'):
            (work / name).write_text('')
        (work / 'scenario').write_text(mode)
        result = subprocess.run(args or [live, '--appimage-extract-and-run'], env={**env, **extra},
                                cwd=work, capture_output=True, text=True, timeout=65)
        log, network, audio = [(work / name).read_text() for name in ('events', 'requests', 'audio')]
        print(mode, log.strip().replace('\n', ' / '), flush=True)
        require(result.returncode == 0 and all(s in log for s in expected) and 'FAILED' not in log,
                (result, log, network, audio))
        require(checksum(desktop) == desktop_hash and 'strength=71' in settings.read_text() and
                'input=test' in settings.read_text(), 'profile changed')
        require(audio.splitlines().count('stop') == audio.splitlines().count('start'), audio)
        return network, audio

    profile(auto='invalid', early='invalid')
    network, _ = scenario('disabled', 'disabled')
    require(not network, 'malformed setting enabled network checks')
    profile(hour='invalid')
    for mode in ('native', 'flatpak'):
        network, _ = scenario(mode, 'manual guidance', args=[stage / 'usr/bin/vocum'],
                              FLATPAK_ID='com.iruixos.Vocum' if mode == 'flatpak' else '')
        require(not network, 'managed install contacted GitHub')
    live.chmod(0o775)
    network, _ = scenario('manual', 'manual guidance')
    require(not network, 'unsafe image contacted GitHub')
    live.chmod(0o755)
    network, _ = scenario('preferences', 'preferences')
    require(not network and 'intervalHours=24' in settings.read_text() and
            'includePrereleases=true' in settings.read_text(), 'settings persistence')
    network, _ = scenario('disabled', 'disabled')
    require(not network, 'disabled update made requests')
    # Saving from Settings also writes the layout. Start the compact case
    # with a fresh profile to avoid duplicate general keys in the INI file.
    profile(auto=False, hour=24, early=True, theme="the-developer")
    settings.write_text(settings.read_text().replace(
        '[General]', '[General]\nlayout=dock\ndockCompact=true\nminimiseToTray=true\ndeveloperHighlight=#9b1b30'
    ))
    network, _ = scenario('settings', 'Dock preferences')
    require(not network and 'intervalHours=12' in settings.read_text()
            and 'includePrereleases=false' in settings.read_text(), 'Settings channel or timer')
    profile()
    published = publish(NEXT)
    published.unlink()
    network, _ = scenario('quiet', 'missing an update file')
    require(assets[NEXT].name in network and checksum(live) == checksum(assets[FIRST]), 'missing asset')
    shutil.copy2(assets[NEXT], published)
    (work / 'release/github-tag').write_text('amended-public-tag')
    run(sys.executable, '-B', src / 'sign_updates.py', 'verify', '--github',
        '--out', work / 'release', published, env=env)
    (work / 'release').rename(work / 'available')
    publish(STABLE)
    network, audio = scenario('later', FIRST + ' scheduled in tray', FIRST + ' ready Vocum ' + NEXT)
    latest = 'github.com /iruixos/Vocum/releases/latest/download/updates-v1.json\n'
    require(network.count(latest) == 2 and '/download/amended-public-tag/' in network and '.atom' not in network,
            'scheduled check or GitHub redirect')
    require(checksum(live) == checksum(assets[FIRST]) and 'monitor on' in audio, 'Later safety')
    (work / 'config/kdeglobals').write_text('[KDE]\nAnimationDurationFactor=0\n')
    scenario('reduced', 'ready Vocum ' + NEXT)
    (work / 'config/kdeglobals').unlink()
    if STABLE != FIRST:
        network, audio = scenario('cross-profile', FIRST + ' ready', NEXT + ' installed matching notes')
        require(audio.splitlines() == ['start', 'monitor on', 'stop'], 'different profile resumed capture')
        require(assets[NEXT].name not in network and network.count(latest) == 1, 'staged file not reused')
        shutil.copy2(assets[STABLE], live)
    network, _ = scenario('restart', STABLE + ' ready', NEXT + ' installed matching notes')
    require(network.count(latest) == 1, 'duplicate check on restart')
    require(checksum(live) == checksum(assets[NEXT]), 'update failed')
    require((work / 'audio').read_text().splitlines() == ['start', 'monitor on', 'stop', 'start', 'stop'],
            'resume did not wait for clean shutdown, or restarted listening')
    network, _ = scenario('current', NEXT + ' current')
    require('.AppImage' not in network and '.atom' not in network, 'current version requested an asset')
    preview = publish(PREVIEW, 'preview')
    (work / 'releases.atom').write_text(
        '<feed xmlns="http://www.w3.org/2005/Atom">'
        '<entry><title>Early build</title><link rel="alternate" '
        'href="https://github.com/iruixos/Vocum/releases/tag/early-access"/></entry></feed>')
    run(sys.executable, '-B', src / 'sign_updates.py', 'verify', '--github',
        '--out', work / 'preview', preview, env=env)
    scenario('optout', 'preview cleared')
    require(checksum(live) == checksum(assets[NEXT]), 'unapproved preview installed')
    network, _ = scenario('preview', 'ready Pre-release ' + PREVIEW, PREVIEW + ' installed matching notes')
    require('/releases.atom' in network and '/download/early-access/' in network and
            checksum(live) == checksum(assets[PREVIEW]), 'preview discovery failed')
    profile(theme='sakura')
    network, _ = scenario('current', PREVIEW + ' current')
    require('.AppImage' not in network and '.atom' not in network, 'opt-out caused a downgrade')
    publish(FINAL)
    scenario('tamper', 'ready Vocum ' + FINAL, 'error The download failed')
    require(checksum(live) == checksum(assets[PREVIEW]), 'tampered upgrade installed')
    network, audio = scenario('stop', 'ready Vocum ' + FINAL, FINAL + ' installed matching notes')
    require(checksum(live) == checksum(assets[FINAL]) and 'sakura' in settings.read_text() and
            audio.splitlines() == ['start', 'monitor on', 'stop'], 'idle restart or saved theme')
    publish(BROKEN)
    scenario('rollback', FINAL + ' ready', FINAL + ' restored')
    require(checksum(live) == checksum(assets[FINAL]), 'rollback failed')
    network, _ = scenario('quarantine', FINAL + ' error This build failed')
    require('.AppImage' not in network and checksum(live) == checksum(assets[FINAL]), 'retried failed release')
    profile(early=True, theme='dark')
    publish(STABLE)
    for kind, target in [('preview', PREVIEW), ('stable', STABLE)]:
        network, audio = scenario('picker-' + kind, 'deferred ' + kind, target + ' installed matching notes')
        require(checksum(live) == checksum(assets[target]), 'selected build')
        require(network.count('api.github.com ') == 2 and network.count(latest) == (4 if kind == 'stable' else 3),
                'browse, back, refresh and reconfirm selection')
        require(('includePrereleases=' + ('true' if kind == 'preview' else 'false')) in settings.read_text()
                and 'automatic=true' in settings.read_text() and 'intervalHours=6' in settings.read_text(),
                'check schedule after switch')
        require(audio.splitlines() == ['start', 'monitor on', 'stop'], 'downgrade must not resume')
    if screenshots:
        screenshots.mkdir(parents=True, exist_ok=True)
        for shot in work.glob('*.png'):
            shutil.copy2(shot, screenshots / shot.name)
    print('Passed signed GUI restart, scheduled and manual checks, audio consent, pre-releases, '
          'deferred install, notes, rollback, quarantine and both downgrade channels.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--runtime', type=Path, required=True)
    parser.add_argument('--bundled', action='store_true')
    parser.add_argument('--v3-libraries',type=Path)
    parser.add_argument('--screenshots', type=Path)
    args = parser.parse_args()
    require(os.getuid() != 0, 'Run as a regular user')
    runtime = args.runtime.resolve()
    with tempfile.TemporaryDirectory(prefix='vocum-pilot-') as tmp:
        work = Path(tmp).resolve()
        src, stage = prepare(work, runtime, args.bundled, args.v3_libraries)
        for version in dict.fromkeys((STABLE, FIRST, NEXT, PREVIEW, FINAL, BROKEN)):
            make_release(work, runtime, src, stage, version)
        exercise(work, args.screenshots)


if __name__ == '__main__':
    main()
