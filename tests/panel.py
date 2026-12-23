"""Check the real controls offscreen in a disposable profile, without audio hardware."""

import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ENGINE = """#!/usr/bin/python3 -u
import sys, json
from pathlib import Path
if sys.argv[1:] == ['--list']:
    print(json.dumps(dict(sources=[dict(id='sample',name='USB microphone')])))
    sys.exit()
with (Path.home()/'invocations').open('a') as log:
    print(*sys.argv[1:],file=log)
print(json.dumps(dict(event='ready',gpu='NVIDIA GeForce RTX 5080')))
print(json.dumps(dict(event='levels',input=.38,output=.21,playback='--echo' in sys.argv)))
for request in sys.stdin:
    obj=json.loads(request)
    if obj.get('stop'):
        break
    if 'monitor' in obj:
        print(json.dumps(dict(event='monitor',enabled=obj['monitor'])))
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("--screenshots", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as name:
        root = Path(name)
        image = root / "panel"
        shutil.copy2(args.binary, image)
        engine = root / "vocum-engine"
        engine.write_text(ENGINE)
        engine.chmod(0o700)
        config = root / "config"
        old = {
            config / "Vocum/Vocum.conf": "[General]\nstrength=8\nmodel=classic\n",
            config / "autostart/vocum-login.desktop": "[Desktop Entry]\nX-Vocum-LoginMode=filter\n",
        }
        for path, text in old.items():
            path.parent.mkdir(parents=True)
            path.write_text(text)
        env = {
            "HOME": name,
            "PATH": os.defpath,
            "QT_QPA_PLATFORM": "offscreen",
            "XDG_RUNTIME_DIR": name,
            "XDG_CONFIG_HOME": str(config),
            "DBUS_SESSION_BUS_ADDRESS": "disabled:",
            "TEST_VOCUM_ENGINE": str(engine),
        }
        for options in ([], ["--return"]):
            subprocess.run([image, *options], env=env, check=True, timeout=18)
        assert (root / "invocations").read_text().splitlines() == [
            "--input sample --strength 85 --model temporal",
            "--input sample --strength 85 --model classic --echo",
        ]
        assert all(p.read_text() == text for p, text in old.items())
        if args.screenshots:
            args.screenshots.mkdir(exist_ok=True, parents=True)
            for file in root.glob("*.png"):
                shutil.copy2(file, args.screenshots / file.name)
    print(
        "PASS isolated preferences, initial settings, model selection, echo, monitoring and restart"
    )


if __name__ == "__main__":
    main()
