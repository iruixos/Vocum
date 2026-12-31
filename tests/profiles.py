"""Exercise login using the real Qt executable, disposable profiles and a fake engine."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


HELPER = r'''#!/usr/bin/python3 -u
import json, sys
from pathlib import Path
if sys.argv[1:] == ["--list"]:
    print(json.dumps(dict(default="sample", sources=[dict(id=m, name=m) for m in ("sample", "other")])))
    (Path.home() / "scanned").touch()
else:
    (Path.home() / "opened").write_text(" ".join(sys.argv[1:]))
    print(json.dumps(dict(event="ready", cpuOnly=True)))
    sys.stdin.readline()
'''


def launch(binary, beta, *, flag="--login-filter", mode="legacy", expect=None, missing=False, separate=False,
           current=True, foreign=True, model="classic", blocked=False):
    with tempfile.TemporaryDirectory(prefix="vocum-launcher-") as home:
        root = Path(home)
        desktop = root / "config/autostart"
        desktop.mkdir(parents=True)
        profiles = root / "config/Vocum"
        profiles.mkdir()
        program = root / "vocum"
        shutil.copy2(binary, program)
        helper = root / "vocum-engine"
        helper.write_text(HELPER)
        helper.chmod(0o700)
        image = root / "test 100% – Vocum.AppImage"
        image.touch()
        mic = "sample" if beta else "other"
        strength = 94 if beta else 67
        channel = "beta" if beta else "stable"
        opposite = "stable" if beta else "beta"
        saved = {}
        for preview in (True, False):
            if not (current if preview == beta else foreign):
                continue
            path = profiles / ("VocumBeta.conf" if preview else "Vocum.conf")
            name = "sample" if preview else "other"
            if preview == beta and missing:
                name = "absent"
            saved[path] = f"[General]\ninput={name}\nstrength={94 if preview else 67}\n"
            if model is not None:
                saved[path] += f"model={model}\n"
            path.write_text(saved[path])

        def entry(preview):
            return desktop / ("vocum-beta-login.desktop" if preview else "vocum-login.desktop")

        def write(preview, bound, file):
            label = "Vocum Beta" if preview else "Vocum"
            option = "--login-filter"
            if bound:
                option += "-beta" if preview else "-stable"
            executable = str(file).replace("%", "%%")
            text = (f'[Desktop Entry]\nType=Application\nName={label}\nIcon=vocum\nTerminal=false\n'
                    f'TryExec={file}\nExec=/usr/bin/env -- "{executable}" --appimage-extract-and-run {option}\n'
                    'X-Vocum-LoginMode=filter\n')
            entry(preview).write_text(text)
            return text

        if mode in ("own", "bound"):
            write(beta, mode == "bound", image)
        if mode == "stale":
            remote = write(not beta, False, root / "other.AppImage" if separate else image)
        env = dict(PATH=os.defpath, HOME=home, APPIMAGE=str(image), QT_QPA_PLATFORM="offscreen",
                   DBUS_SESSION_BUS_ADDRESS="disabled:", XDG_RUNTIME_DIR=home, XDG_CONFIG_HOME=str(root / "config"))
        with subprocess.Popen([program, flag.format(channel=channel, opposite=opposite)], env=env,
                              stdout=subprocess.DEVNULL) as proc:
            try:
                if blocked:
                    assert proc.wait(5) == 0 and not (root / "scanned").exists(), mode
                else:
                    deadline = time.monotonic() + 6
                    marker = root / ("opened" if expect else "scanned")
                    while not marker.exists() and proc.poll() is None and time.monotonic() < deadline:
                        time.sleep(.025)
                    assert marker.exists(), (flag, mode, proc.poll())
                    time.sleep(.25)
                actual = (root / "opened").read_text() if (root / "opened").exists() else None
                wanted = f"--input {mic} --strength {strength} --model {expect}" if expect else None
                assert actual == wanted, (beta, flag, mode, actual, wanted)
                if mode == "own":
                    assert f"--login-filter-{channel}\n" in entry(beta).read_text()
                if mode == "stale":
                    assert entry(not beta).read_text() == remote
                for path, original in saved.items():
                    if blocked or path.name == ("Vocum.conf" if beta else "VocumBeta.conf"):
                        assert path.read_text() == original
                    elif model in ("classic", "temporal", "cadence"):
                        expected = "cadence" if model == "classic" else model
                        assert f"model={expected}" in path.read_text().splitlines()
            finally:
                if proc.poll() is None:
                    proc.terminate()


def check(binary):
    version = subprocess.check_output([binary, "--version"], text=True)
    beta = "beta" in version
    launch(binary, beta, mode="own", expect="cadence")
    launch(binary, beta, mode="bound", flag="--login-filter-{channel}", expect="cadence")
    launch(binary, beta, mode="bound", flag="--login-filter-{opposite}", blocked=True)
    launch(binary, beta, flag="--login-filter-{channel}", blocked=True)  # revoked
    launch(binary, beta, mode="stale", blocked=True)
    launch(binary, beta, mode="stale", separate=True, expect="cadence")
    launch(binary, beta, missing=True)
    launch(binary, beta, current=False)
    launch(binary, beta, foreign=False, expect="temporal", model="temporal")
    launch(binary, beta, expect="cadence", model="cadence")
    launch(binary, beta, expect="cadence", model=None)
    launch(binary, beta, expect="cadence", model="unknown")
    launch(binary, beta, foreign=False, current=False)
    launch(binary, beta, flag="--login")
    print("PASS", version.strip(), "14 real Qt launches, default, migration, mixed profiles, missing input and stale paths")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path)
    check(parser.parse_args().program.resolve(strict=True))
