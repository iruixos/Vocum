"""Test the controls in a disposable profile, optionally using a private KWin display."""

import argparse
import json
import os
import runpy
import select
import shlex
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

ENGINE = """#!/usr/bin/python3 -u
import sys, json, time
from pathlib import Path
behavior = Path.home() / 'behavior'
mode = behavior.read_text() if behavior.exists() else ''
if sys.argv[1:] == ['--list-gpus']:
    cards = [dict(id="GPU-00000000-0000-0000-0000-00000000000"+str(n),
                  name="NVIDIA GeForce RTX 5080", bus="0000:0"+str(n)+":00.0") for n in (1,2)]
    print(json.dumps(dict(gpus=cards[::-1] if mode == 'reverse' else cards[:1] if mode == 'one' else cards)))
    sys.exit()
if sys.argv[1:] == ['--list']:
    if mode == 'only-sample':
        print(json.dumps(dict(default='sample', sources=[dict(id='sample', name='USB microphone')])))
        sys.exit()
    if mode == 'duplicates':
        print(json.dumps(dict(default='twice', sources=[
            dict(id=' '), dict(id='vocum.microphone'), dict(id='twice'), dict(id='twice'),
            dict(id='sample',name='Mic'), dict(id='other',name='Mic'), dict(id='usb',name='')])))
        sys.exit()
    if (Path.home()/'missing').exists():
        print(json.dumps(dict(sources=[])))
        sys.exit()
    other = 'USB audio interface with an unusually long port description ' * 4
    print(json.dumps(dict(default='other' if mode == 'default' else 'sample',
                          sources=[dict(id='sample',name='USB microphone'),
                                                    dict(id='other',name=other)])))
    sys.exit()
with (Path.home()/'invocations').open('a') as log:
    print(*sys.argv[1:],file=log)
if mode == 'hang':
    (Path.home()/'hung').touch()
    time.sleep(60)
if mode == 'invalid':
    print('not an event')
if mode == 'oversized':
    sys.stdout.write('X' * 20000)
if mode == 'error':
    print(json.dumps(dict(event='error',message='Fixture failed')))
    sys.exit(1)
if mode == 'crash':
    sys.exit(17)
print(json.dumps(dict(event='ready',gpu='' if mode=='cpu' else 'NVIDIA GeForce RTX 5080',cpuOnly=mode=='cpu')))
print(json.dumps(dict(event='levels',input=.38,output=.21,playback='--echo' in sys.argv,
                      p95=.78,late=3,lost=128,underruns=1,quantum=256,queued=480)))
def checked(track):
    print(json.dumps(dict(event='check',state=track,position=310,quiet=True,speech=True,
                          passed=True,reduction=17.3,voiceDb=-24.8,change=-1.2)))
if '--mic-check' in sys.argv:
    checked('recording')
    checked('ready')
for request in sys.stdin:
    obj=json.loads(request)
    with (Path.home()/'commands').open('a') as log:
        print(request.strip(),file=log)
    if obj.get('stop'):
        break
    if 'mute' in obj:
        print(json.dumps(dict(event='mute', muted=obj['mute'])))
    if 'replay' in obj:
        checked('ready' if obj['replay']=='stop' else obj['replay'])
    if 'voice' in obj:
        print(json.dumps(dict(event='levels',input=.38,output=.26,levelDb=-26,thresholdDb=-53,
                              gainDb=4,gateOpen=True,limiting=False)))
    if 'monitor' in obj and mode != 'lost-ack':
        print(json.dumps(dict(event='monitor',enabled=obj['monitor'])))
"""


INSTRUMENTS = ("celestial", "singularity", "reference", "mastering")


def check_dock(root, env, wayland):
    """Fit the 525 × 840 user window and its decorations even at 200% scaling."""
    env = env.copy()
    width, height = 2560, 1920
    image = root / "panel"
    cmd = [str(image), "--dock-geometry"]
    if wayland:
        env.pop("DBUS_SESSION_BUS_ADDRESS")
        env.update(QT_QPA_PLATFORM="wayland", QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="KDE",
                   XDG_DATA_HOME=str(root / "data"), XDG_STATE_HOME=str(root / "state"),
                   XDG_CACHE_HOME=str(root / "cache"), DBUS_SYSTEM_BUS_ADDRESS="disabled:",
                   ATSPI_DBUS_IMPLEMENTATION="dbus-daemon", KWIN_COMPOSE="Q", LIBGL_ALWAYS_SOFTWARE="1")
        cmd = ["dbus-run-session", "--", "kwin_wayland", "--virtual", "--no-kactivities", "--no-lockscreen",
               "--no-global-shortcuts", "--width", str(width), "--height", str(height), "--exit-with-session",
               shlex.join(cmd)]
    else:
        display = root / "dock-display.json"
        display.write_text(json.dumps({"screens": [{"name": "Dock", "x": 0, "y": 0, "width": width,
                                                    "height": height, "logicalDpi": 96}]}))
        env["QT_QPA_PLATFORM"] = f"offscreen:configfile={display}"
    profile = root / "config" / PROFILE
    for theme in ("dark", "the-developer", "spectrum", *INSTRUMENTS):
        live = theme != "dark"
        profile.write_text(f"[General]\nlayout=orbit\ntheme={theme}\ndeveloperHighlight=#f527a5\n"
                        f"strength={100 if theme == 'the-developer' else 85}\ncancelEcho={'true' if live else 'false'}\n")
        subprocess.run(cmd, env=env, cwd=root, timeout=45, check=True)
        # The compositor can exit successfully even when its client fails.
        assert (root / ("passed-" + theme)).exists(), theme
    if wayland:
        profile.write_text("[General]\ntheme=the-developer\ndeveloperHighlight=#f527a5\n")
        cmd[-1] = shlex.join([str(image), "--marks"])
        subprocess.run(cmd, env=env, cwd=root, timeout=60, check=True)
        assert (root / "passed-settings").is_file(), "Settings on KWin Wayland"
        print("PASS Settings pages, focused controls and child dialogs on KWin Wayland")
    print("PASS Dock geometry, focus, collapse and reflow on", "KWin Wayland" if wayland else "Qt offscreen")


def check_instruments(root, env):
    profile = root / "config" / PROFILE
    image = root / "panel"
    for slug in (*INSTRUMENTS, "spectrum"):
        profile.write_text("[General]\ntheme=aero\n")
        subprocess.run([image, "--theme-save", slug], env=env, check=True, timeout=25)
        subprocess.run([image, "--theme-restart", slug], env=env, check=True, timeout=25)
    subprocess.run([image, "--instruments"], env=env, check=True, timeout=45)
    logs = [root / name for name in ("invocations", "commands")]
    def session(option):
        profile.write_text("[General]\ntheme=dark\ncancelEcho=true\n")
        offsets = [path.stat().st_size for path in logs]
        subprocess.run([image, option], env=env, check=True, timeout=45)
        return [path.read_bytes()[offset:].splitlines() for path, offset in zip(logs, offsets)]
    baseline = session("--theme-control")
    assert len(baseline[0]) == 1 and [json.loads(line) for line in baseline[1]] == [
        {"monitor": True}, {"monitor": False}, {"stop": True}], baseline
    assert session("--theme-live") == baseline
    print("PASS theme persistence, rollback and unchanged filtering, echo and Listen commands")


def check_picker(root, env):
    """Drive the real panel with a private protocol peer. No file replacement."""
    directory = root / "fixture/usr/bin"
    directory.mkdir(parents=True)
    image = directory / "panel"
    shutil.copy2(root / "panel", image)
    (directory / "vocum-engine").symlink_to(root / "vocum-engine")
    notes = directory.parent / "updates" / "changes.md"
    notes.parent.mkdir()
    build = runpy.run_path(str(Path(__file__).resolve().parents[1] / "packaging/vocum_build.py"))
    notes.write_bytes(build["changes"]())
    profile = root / "config" / PROFILE
    items = [dict(version="1.2.4" if i == 8 else "1.2.3" if i == 7 else "1.3.0beta" + str(i),
                  prerelease=i < 7, revision=1, id=str(i)*64, latest=i == 8, downgrade=True,
                  legacy_v3=i >= 7 or i <= 3, published_at="2026-12-18T14:00:00Z" if i != 7 else "")
             for i in range(8, 0, -1)]
    for theme in ("dark", "spectrum", "celestial", "aero", "the-developer"):
        defaults = theme == "dark"
        profile.write_text("" if defaults else (
            f"[General]\ntheme={theme}\ndeveloperHighlight=#f527a5\n\n[updates]\nautomatic=false\nincludePrereleases=true\n"))
        receive, writer = os.pipe()
        reader, send = os.pipe()
        runenv = dict(env, APPIMAGE=str(image), APPDIR=str(root / "fixture"), VOCUM_UPDATE_FD=f"{receive},{send}")
        with subprocess.Popen([image, "--picker-defaults" if defaults else "--picker"], env=runenv, pass_fds=[receive, send]) as proc, \
                os.fdopen(reader, "rb", buffering=0) as messages, os.fdopen(writer, "wb", buffering=0) as replies:
            os.close(receive)
            os.close(send)
            def exchange(kind, response, **fields):
                assert select.select([messages], [], [], 10)[0], kind
                received = json.loads(messages.readline())
                assert received["type"] == kind and received.items() >= fields.items(), received
                replies.write((json.dumps(response, separators=(',', ':')) + '\n').encode())
            exchange("started", dict(type="hello", supported=True, revision=1, result=""))
            if defaults:
                assert proc.wait(timeout=15) == 0 and not messages.read(), "fresh AppImage settings"
                continue
            for refresh in (False, True):
                exchange("versions", dict(type="versions", items=items, warning=""),
                         include_prereleases=True, refresh=refresh)
            ready = dict(items[-1], type="ready", selected=True)
            ready.pop("published_at")
            exchange("select", ready, id=items[-1]["id"], legacy_v3=True, include_prereleases=True)
            exchange("versions", dict(type="versions", code="offline"), refresh=False)
            exchange("check", dict(type="ready", id="b"*64, version="1.4.0beta1", revision=1, prerelease=True),
                     include_prereleases=True)
            stable = dict(id="a"*64, version="1.4.0", revision=1)
            exchange("check", dict(type="progress", received=32*1048576, total=64*1048576, **stable), include_prereleases=False)
            deadline = time.monotonic() + 10
            while not (root / ("finish-download-" + theme)).is_file():
                assert proc.poll() is None and time.monotonic() < deadline, "download progress"
                time.sleep(.02)
            replies.write((json.dumps(dict(type="ready", prerelease=False, **stable)) + '\n').encode())
            assert proc.wait(timeout=15) == 0 and not messages.read(), "no install on dismissal"
    receive, writer = os.pipe()
    reader, send = os.pipe()
    runenv = dict(env, APPIMAGE=str(image), APPDIR=str(root / "fixture"), VOCUM_UPDATE_FD=f"{receive},{send}")
    profile.write_text("[General]\ntheme=celestial\n\n[updates]\nautomatic=false\nincludePrereleases=false\n")
    with subprocess.Popen([image, "--shared-choices"], env=runenv, pass_fds=[receive, send]) as proc, \
            os.fdopen(reader, "rb", buffering=0) as messages, os.fdopen(writer, "wb", buffering=0) as replies:
        os.close(receive)
        os.close(send)
        def receive_message():
            assert select.select([messages], [], [], 10)[0] and proc.poll() is None
            return json.loads(messages.readline())
        assert receive_message()["type"] == "started"
        options = dict(automatic=True, interval=12, include_prereleases=False)
        shared = dict(generation=1, preferences=options, held=False, pause_until=0, pause_all=0)
        replies.write((json.dumps(dict(type="hello", supported=True, revision=1, result="", verity=shared)) + "\n").encode())
        choice = receive_message()
        options["include_prereleases"] = True
        assert choice == dict(type="sync_preferences", generation=1, pause="fortnight", held=True,
                              preferences=options), choice
        shared.update(generation=2, held=True, pause_until=1)
        replies.write((json.dumps(dict(type="coordination", verity=shared, saved=True)) + "\n").encode())
        assert proc.wait(timeout=15) == 0 and not messages.read()
        assert "includePrereleases=true" not in profile.read_text()
    print("PASS Settings updater, v3 consent, refresh, Back, Later, opt-out, shared settings and background progress")


def check_blur(root, env):
    """Test real compositor negotiation separately from the software-only size checks."""
    env = env.copy()
    env.pop("DBUS_SESSION_BUS_ADDRESS")
    env.update(QT_QPA_PLATFORM="wayland", XDG_CURRENT_DESKTOP="KDE", XDG_DATA_HOME=str(root / "data"),
               XDG_STATE_HOME=str(root / "state"), XDG_CACHE_HOME=str(root / "cache"),
               DBUS_SYSTEM_BUS_ADDRESS="disabled:", KWIN_COMPOSE="O2", KWIN_FORCE_SW_CURSOR="1")
    (root / "config/kwinrc").write_text("[Plugins]\nblurEnabled=true\n")
    (root / "config" / PROFILE).write_text("[General]\ntheme=aero\n")
    cmd = [str(root / "panel"), "--aero", "--blur"]
    subprocess.run(["dbus-run-session", "--", "kwin_wayland", "--virtual", "--no-kactivities",
                    "--no-lockscreen", "--no-global-shortcuts", "--width", "2560", "--height", "1920",
                    "--exit-with-session", shlex.join(cmd)], cwd=root, env=env, check=True, timeout=50)
    assert (root / "passed-aero").is_file(), "KWin could not verify native Aero blur"


def main():
    global PROFILE
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--screenshots", type=Path)
    parser.add_argument("--wayland", action="store_true", help="Run the Dock cases on a private KWin compositor")
    parser.add_argument("--blur", action="store_true", help="Require Aero blur on a private OpenGL KWin display")
    parser.add_argument("--scale", type=float, choices=(1., 1.25, 1.5, 2.), default=1.)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as name:
        root = Path(name)
        image = root / "panel"
        shutil.copy2(args.binary, image)
        preview = subprocess.check_output([image, "--profile-name"], text=True).strip() == "VocumBeta"
        PROFILE = "Vocum/VocumBeta.conf" if preview else "Vocum/Vocum.conf"
        other = "Vocum/Vocum.conf" if preview else "Vocum/VocumBeta.conf"
        other_login = "vocum-login.desktop" if preview else "vocum-beta-login.desktop"
        engine = root / "vocum-engine"
        engine.write_text(ENGINE)
        engine.chmod(0o700)
        config = root / "config"
        old = {
            config / other: "[General]\nstrength=8\nmodel=classic\n",
            config / "autostart" / other_login: "[Desktop Entry]\nX-Vocum-LoginMode=filter\n",
        }
        for path, text in old.items():
            path.parent.mkdir(parents=True)
            path.write_text(text)
        env = {
            "HOME": name,
            "PATH": os.defpath,
            "LANG": "C.UTF-8",
            "QT_QPA_PLATFORM": "offscreen",
            "XDG_RUNTIME_DIR": name,
            "XDG_CONFIG_HOME": str(config),
            "DBUS_SESSION_BUS_ADDRESS": "disabled:",
            "TEST_VOCUM_ENGINE": str(engine),
        }
        if args.screenshots:
            env["TEST_VOCUM_SCREENSHOTS"] = "1"
        if args.scale != 1.:
            display = root / "display.json"
            display.write_text(json.dumps({"screens": [{"name": "Vocum tests", "x": 0, "y": 0,
                                                        "width": 2560, "height": 1600, "logicalDpi": 96}]}))
            env["QT_QPA_PLATFORM"] = f"offscreen:configfile={display}"
            env["QT_SCALE_FACTOR"] = str(args.scale)
        for options in ([], ["--no-tray"], ["--quit"], ["--return"]):
            subprocess.run([image, *options], env=env, check=True, timeout=45)
        voice = {"sensitivity": "auto", "autoGain": True, "lowCut": True, "target": -22, "threshold": -48,
                 "volumeDb": 0}
        options = json.dumps(voice, separators=(',', ':'), sort_keys=True)
        assert (root / "invocations").read_text().splitlines() == [
            "--input sample --strength 85 --model cadence",
            *[f"--input sample --strength 85 --model temporal --voice {options} --echo"] * 3,
        ]
        commands = [json.loads(s) for s in (root / "commands").read_text().splitlines()]
        assert commands == [
            {"strength": 76}, {"voice": dict(voice, lowCut=False)}, {"voice": voice}, {"strength": 85},
            {"voice": dict(voice, autoGain=False)}, {"voice": voice}, {"stop": True},
            {"monitor": True}, {"stop": True}, {"stop": True}, {"stop": True},
        ], commands
        profile = config / PROFILE
        (root / "missing").touch()
        profile.write_text("[General]\nlayout=dock\ndockCompact=true\n")
        subprocess.run([image, "--recovery"], env=env, check=True, timeout=15)
        for slug in ("studio-1978", "studio-1976", "sakura", "obsidian", "deep-space", "deepspace", "future"):
            profile.write_text(f"[General]\ntheme={slug}\nlayout=studio\ndeveloperHighlight=oops\nvoiceProcessing=invalid\n")
            subprocess.run([image, "--migration", slug], env=env, check=True, timeout=15)
        check_dock(root, env, args.wayland)
        profile.write_text("[General]\ntheme=aero\n")
        subprocess.run([image, "--aero"], env=env, check=True, timeout=20)
        assert (root / "passed-aero").exists()
        if args.blur:
            (root / "passed-aero").unlink()
            check_blur(root, env)
        assert (root / "invocations").read_text().splitlines()[4:] == [
            "--input sample --strength 100 --model cadence --echo",
            *(["--input sample --strength 85 --model cadence --echo"] * len(INSTRUMENTS))]
        assert [json.loads(s) for s in (root / "commands").read_text().splitlines()][len(commands):] == [
            {"stop": True}] * (1 + len(INSTRUMENTS))
        check_instruments(root, env)
        check_picker(root, env)
        for scenario, settings, mode in (
            ("--missing-login", "input=missing", ""),
            ("--login-settings", "input=other", "only-sample"),
            ("--draft-reconnect", "input=sample", ""),
            ("--missing-device", "input=missing", "duplicates"),
            ("--watchdog", "strength=broken", "default"),
        ):
            profile.write_text(f"[General]\n{settings}\n")
            (root / "behavior").write_text(mode)
            before = (root / "invocations").read_bytes()
            subprocess.run([image, scenario], env=env, check=True, timeout=40)
            if scenario != "--watchdog":
                assert (root / "invocations").read_bytes() == before
            else:
                calls = (root / "invocations").read_bytes()[len(before):].splitlines()
                assert len(calls) == 8 and all(b"--input other --strength 85 " in row for row in calls), calls
        profile.write_text("[General]\ntheme=aero\n")
        before = (root / "invocations").read_bytes()
        offset = len((root / "commands").read_bytes())
        subprocess.run([image, "--preview"], env=env, check=True, timeout=40)
        calls = (root / "invocations").read_bytes()[len(before):].splitlines()
        assert len(calls) == 4 and calls[0].startswith(b"--input other ") and calls[0].endswith(b"--listen-only"), calls
        assert calls[1] == b"--input sample --strength 85 --model cadence", calls
        assert all(row.startswith(b"--input other ") and row.endswith(b"--listen-only") and b"--echo" not in row
                   for row in calls[2:]), calls
        events = [json.loads(s) for s in (root / "commands").read_bytes()[offset:].splitlines()]
        assert events[-3] == {"monitor": True} and events[-2]["voice"]["volumeDb"] == -9
        assert events[-1] == {"stop": True}, events
        events = events[:-3]
        assert events[:2] == [{"monitor": True}, {"stop": True}], events
        assert events[-3:] == [{"monitor": True}, {"monitor": False}, {"stop": True}], events
        defaults = dict(voice, lowCut=False, autoGain=False, sensitivity="open")
        restore = dict(voice=defaults, strength=85, echo=False, model="cadence")
        assert events.count(restore) == 2, events
        assert dict(voice=dict(voice, volumeDb=-4, lowCut=False), strength=78, echo=True, model="temporal") in events
        assert [e["model"] for e in events if "model" in e] == ["temporal", "cadence", "temporal", "cadence", "temporal"]
        profile.write_text("[General]\n")
        subprocess.run([image, "--marks"], env=env, check=True, timeout=45)
        profile.write_text("[General]\n")
        before = (root / "invocations").read_bytes()
        offset = len((root / "commands").read_bytes())
        subprocess.run([image, "--compare"], env=env, check=True, timeout=45)
        calls = (root / "invocations").read_bytes()[len(before):].splitlines()
        assert len(calls) == 6, calls
        assert all(calls[n] == b"--input sample --listen-input" for n in (1,3,5)), calls
        assert all(calls[n].endswith(b"--gpu GPU-00000000-0000-0000-0000-000000000002") for n in (0,2,4)), calls
        assert all(b"--listen-only" in calls[n] for n in (0,4)) and b"--listen-only" not in calls[2]
        changes = [json.loads(s) for s in (root / "commands").read_bytes()[offset:].splitlines()]
        assert [item["monitorRaw"] for item in changes if "monitorRaw" in item] == [True, False], changes
        profile.write_text("[General]\nmodel=temporal\n")
        for mode,scenario in (("", "--cadence"), ("cpu", "--cadence-cpu")):
            (root / "behavior").write_text(mode)
            before = (root / "invocations").read_bytes()
            offset = len((root / "commands").read_bytes())
            subprocess.run([image, scenario], env=env, check=True, timeout=30)
            calls = (root / "invocations").read_bytes()[len(before):].splitlines()
            assert calls == [b"--input sample --strength 85 --model cadence --low-latency"], calls
            events = [json.loads(s) for s in (root / "commands").read_bytes()[offset:].splitlines()]
            assert [x["model"] for x in events if "model" in x] == ([] if mode else ["temporal","cadence"]), events
        print("PASS Cadence GPU and CPU sessions, live model rollback and opt-in buffer request")
        (root / "behavior").write_text("")
        before = len((root / "invocations").read_bytes())
        offset = len((root / "commands").read_bytes())
        profile.write_text("[General]\nmodel=classic\nstrength=69\ninput=other\nprocessingGpu=chosen-gpu\n")
        subprocess.run([image, "--privacy"], env=env, check=True, timeout=30)
        calls = (root / "invocations").read_bytes()[before:].splitlines()
        prefix = b"--input other --strength 69 --model cadence"
        assert calls == [prefix + b" --gpu chosen-gpu", prefix + b" --mic-check --gpu chosen-gpu"], calls
        changes = [json.loads(s) for s in (root / "commands").read_bytes()[offset:].splitlines()]
        assert [e["mute"] for e in changes if "mute" in e] == [True, False, True, False], changes
        assert [e["replay"] for e in changes if "replay" in e] == ["original", "filtered", "stop"], changes
        assert all("monitor" not in e for e in changes)
        print("PASS Classic migration, retained input and GPU, in-app mute shortcut, tray, timing and A/B controls")
        assert all(p.read_text() == text for p, text in old.items())
        if args.screenshots:
            args.screenshots.mkdir(exist_ok=True, parents=True)
            for file in root.glob("*.png"):
                shutil.copy2(file, args.screenshots / file.name)
    print(
        "PASS Orbit and Dock, 13 themes, 16 highlights, links, settings, tray close/recovery, "
        "audio controls, preference migration, safe device selection, worker timeouts and restart"
    )


if __name__ == "__main__":
    main()
