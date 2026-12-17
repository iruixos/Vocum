#!/usr/bin/env python3
"""Build an offline Flatpak using installed Arch/CachyOS libraries and Freedesktop 25.08."""
import argparse
import gzip
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent))
from portable import bundle_libraries, copy, write_notices
from vocum_build import VERSION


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


def build(output_dir, icon_validator_flags):
    app_id = "com.iruixos.Vocum"
    runtime = "org.freedesktop.Platform"
    manifest = json.loads((HERE / f"{app_id}.json").read_text())
    output_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vocum-flatpak-") as temporary:
        work = Path(temporary)
        stage = work / "bundle"
        files = stage / "files"
        private = "/app/lib/vocum-private"
        run("flatpak", "build-init", "--arch=x86_64", stage, app_id, runtime, runtime, "25.08")
        run("make", "-j2", f"BUILD={work / 'compile'}", "PREFIX=/app", f"DESTDIR={stage}",
            "CXXFLAGS=-O2 -march=x86-64 -mtune=generic",
            f"LDFLAGS=-Wl,--dynamic-linker,{private}/ld-linux-x86-64.so.2,--disable-new-dtags,-rpath,{private}",
            "install")
        # Move the DESTDIR install under Flatpak's /app mount.
        for item in (stage / "app").iterdir():
            item.rename(files / item.name)
        (stage / "app").rmdir()
        run("sh", HERE / "desktop.sh", files)
        write_bundle_catalog(files, app_id)
        inputs = bundle_libraries(files)
        library_dir = files / "lib"
        private_dir = library_dir / "vocum-private"
        private_dir.mkdir()
        for item in list(library_dir.iterdir()):
            if item.name not in {"vocum-private", "vocum"}:
                item.rename(private_dir / item.name)
        # Keep this libc and interpreter private to the two Vocum executables.
        # The runtime's ld.so cache continues to supply the NVIDIA driver extension.
        for soname in ("ld-linux-x86-64.so.2", "libc.so.6", "libm.so.6", "libpthread.so.0",
                       "libdl.so.2", "librt.so.1", "libresolv.so.2", "libutil.so.1",
                       "libmvec.so.1", "libanl.so.1", "libnss_files.so.2", "libnss_dns.so.2"):
            source = Path("/usr/lib") / soname
            if source.is_file():
                copy(source, private_dir / soname)
                inputs.add(source.resolve())
        tier = write_notices(files, inputs)
        (files / "bin/qt.conf").write_text("[Paths]\nPrefix=..\nPlugins=lib/vocum-private/qt6/plugins\n")
        run("flatpak", "build-finish", "--command=vocum",
            "--sdk=org.freedesktop.Sdk/x86_64/25.08", *manifest["finish-args"],
            "--env=PIPEWIRE_CONFIG_DIR=/app/share/pipewire",
            f"--env=PIPEWIRE_MODULE_DIR={private}/pipewire-0.3",
            f"--env=SPA_PLUGIN_DIR={private}/spa-0.2", stage)
        repo = work / "repo"
        run("flatpak", "build-export", "--arch=x86_64", *icon_validator_flags, repo, stage, "stable")
        arch = "x86_64" + (f"-v{tier}" if tier > 1 else "")
        output = output_dir / f"Vocum-{VERSION}-{arch}.flatpak"
        with tempfile.TemporaryDirectory(dir=output_dir, prefix=".vocum-bundle-") as staging:
            artifact = Path(staging) / output.name
            run("flatpak", "build-bundle", "--arch=x86_64",
                "--runtime-repo=https://flathub.org/repo/flathub.flatpakrepo",
                repo, artifact, app_id, "stable")
            artifact.replace(output)
        print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=PROJECT)
    parser.add_argument("--unsandboxed-icon-validation", action="store_true",
                        help="run the Flatpak icon validator directly when nested sandboxes are unavailable")
    args = parser.parse_args()
    build(args.output_dir.resolve(), ["--disable-sandbox"] if args.unsandboxed_icon_validation else [])
