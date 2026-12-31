#!/usr/bin/env python3
"""Build an offline Flatpak using installed Arch/CachyOS libraries and Freedesktop 25.08."""
import argparse
from pathlib import Path
import sys
import tempfile

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent))
from portable import bundle_libraries, copy, write_notices
from vocum_build import VERSION
sys.path.insert(0, str(HERE))
from bundle import export_bundle, initialise, run


def build(output_dir, icon_validator_flags):
    output_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vocum-flatpak-") as temporary:
        work = Path(temporary)
        stage, files = initialise(work)
        private = "/app/lib/vocum-private"
        run("make", "-j2", f"BUILD={work / 'compile'}", "PREFIX=/app", f"DESTDIR={stage}",
            "CXXFLAGS=-O2 -march=x86-64 -mtune=generic",
            f"LDFLAGS=-Wl,--dynamic-linker,{private}/ld-linux-x86-64.so.2,--disable-new-dtags,-rpath,{private}",
            "install")
        # Move the DESTDIR install under Flatpak's /app mount.
        for item in (stage / "app").iterdir():
            item.rename(files / item.name)
        (stage / "app").rmdir()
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
        arch = "x86_64" + (f"-v{tier}" if tier > 1 else "")
        output = output_dir / f"Vocum-{VERSION}-{arch}.flatpak"
        export_bundle(stage, output, icon_validator_flags, [
            "--env=PIPEWIRE_CONFIG_DIR=/app/share/pipewire",
            f"--env=PIPEWIRE_MODULE_DIR={private}/pipewire-0.3",
            f"--env=SPA_PLUGIN_DIR={private}/spa-0.2"])
        print(output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, default=PROJECT)
    parser.add_argument("--unsandboxed-icon-validation", action="store_true",
                        help="run the Flatpak icon validator directly when nested sandboxes are unavailable")
    args = parser.parse_args()
    build(args.output_dir.resolve(), ["--disable-sandbox"] if args.unsandboxed_icon_validation else [])
