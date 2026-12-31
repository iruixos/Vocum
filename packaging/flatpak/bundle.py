"""Export the existing stable Flatpak ref with its reviewed desktop permissions."""
import gzip
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
APP_ID = "com.iruixos.Vocum"
RUNTIME = "org.freedesktop.Platform"
BRANCH = "25.08"


def run(*command):
    subprocess.run(command, check=True, cwd=PROJECT)


def write_bundle_catalog(files, app_id):
    # build-bundle reads the catalog and both icon sizes to populate its file header.
    share = files / "share"
    catalog = share / "app-info"
    components = ET.Element("components", version="1.0", origin="flatpak")
    app = ET.parse(share / f"metainfo/{app_id}.metainfo.xml").getroot()
    components.append(app)
    for size in ("64", "128"):
        filename = f"{app_id}.png"
        icon = catalog / "icons/flatpak" / f"{size}x{size}" / filename
        icon.parent.mkdir(parents=True, exist_ok=True)
        run("rsvg-convert", "--width", size, "--height", size, "--output", icon,
            share / f"icons/hicolor/scalable/apps/{app_id}.svg")
        ET.SubElement(app, "icon", type="cached", width=size, height=size).text = filename
    xml = catalog / f"xmls/{app_id}.xml.gz"
    xml.parent.mkdir(parents=True)
    xml.write_bytes(gzip.compress(ET.tostring(components, encoding="utf-8"), mtime=0))




def initialise(work):
    stage = work / "bundle"
    run("flatpak", "build-init", "--arch=x86_64", stage, APP_ID, RUNTIME, RUNTIME, BRANCH)
    return stage, stage / "files"


def export_bundle(stage, output, icon_validator_flags=(), environment=()):
    files = stage / "files"
    manifest = json.loads((HERE / f"{APP_ID}.json").read_text())
    if output.exists() or output.is_symlink():
        raise FileExistsError(output)
    run("sh", HERE / "desktop.sh", files)
    run("desktop-file-validate", files / f"share/applications/{APP_ID}.desktop")
    run("appstreamcli", "validate", "--no-net", files / f"share/metainfo/{APP_ID}.metainfo.xml")
    write_bundle_catalog(files, APP_ID)
    run("flatpak", "build-finish", "--command=vocum", f"--sdk=org.freedesktop.Sdk/x86_64/{BRANCH}",
        *manifest["finish-args"], *environment, stage)
    repo = stage.parent / "repo"
    run("flatpak", "build-export", "--arch=x86_64", *icon_validator_flags, repo, stage, "stable")
    with tempfile.TemporaryDirectory(dir=output.parent, prefix=".vocum-bundle-") as staging:
        artifact = Path(staging) / output.name
        run("flatpak", "build-bundle", "--arch=x86_64",
            "--runtime-repo=https://flathub.org/repo/flathub.flatpakrepo", repo, artifact, APP_ID, "stable")
        artifact.rename(output)


def baseline(prefix, output):
    """Only accept the freshly built, audited Debian payload before AppImage staging."""
    if {p.name for p in prefix.iterdir()} != {"bin", "lib", "share"}:
        raise ValueError("Unexpected Flatpak root. AppImage updates must be excluded.")
    if not all((prefix / name).is_file() for name in ("bin/vocum", "bin/qt.conf", "lib/vocum/vocum-engine",
                                                       "lib/vocum/vocum-engine.bin")):
        raise ValueError("Expected a bundled portable build with the PipeWire wrapper")
    if any((prefix / "lib").rglob("libc.so.6")) or any((prefix / "lib").rglob("ld-linux*")):
        raise ValueError("The Flatpak runtime supplies glibc")
    with tempfile.TemporaryDirectory(prefix="vocum-flatpak-") as temporary:
        stage, files = initialise(Path(temporary))
        for name in ("bin", "lib", "share"):
            shutil.copytree(prefix / name, files / name, symlinks=True)
        export_bundle(stage, output)
