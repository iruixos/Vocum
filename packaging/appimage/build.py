#!/usr/bin/env python3
"""Build a Type 2 AppImage using installed Arch/CachyOS packages and an upstream runtime."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(HERE.parent))
from portable import bundle_libraries, copy, write_notices


def write_runtime_notice(licenses, runtime, notice_dir):
    runtime_info = subprocess.check_output([runtime, "--appimage-version"], text=True, stderr=subprocess.STDOUT).strip()
    help_text = subprocess.check_output([runtime, "--appimage-help"], text=True, stderr=subprocess.STDOUT)
    runtime_license = help_text.partition("License:")[2].strip()
    if not runtime_license:
        raise SystemExit("Use an upstream type2-runtime that identifies its embedded components")
    shutil.copytree(notice_dir, licenses / "AppImage-runtime")
    (licenses / "AppImage-runtime.txt").write_text(runtime_info + "\n" + runtime_license + "\n")


def digest_field(runtime):
    # appimagetool stores the completed image MD5 in this ELF section.
    # Reject mounted payloads and old update/signature metadata as build inputs.
    content = runtime.read_bytes()
    if content[:6] != b"\x7fELF\x02\x01" or content[8:11] != b"AI\x02" or content[18:20] != b">\0":
        raise SystemExit("Expected an x86_64 Type 2 AppImage runtime")
    table, = struct.unpack_from("<Q", content, 40)
    size, count, stridx = struct.unpack_from("<HHH", content, 58)
    if table + count * size != len(content):
        raise SystemExit("Provide a standalone runtime-x86_64 without an application payload")
    strings, = struct.unpack_from("<Q", content, table + size * stridx + 24)
    digest = None
    for index in range(count):
        header = table + size * index
        pos = strings + struct.unpack_from("<I", content, header)[0]
        name = content[pos:content.index(b"\0", pos)]
        start, length = struct.unpack_from("<QQ", content, header + 24)
        if name == b".digest_md5" and length == 16:
            digest = start
        if name in (b".digest_md5", b".upd_info", b".sha256_sig", b".sig_key") and any(content[start:start+length]):
            raise SystemExit(f"Runtime contains existing {name.decode()} metadata")
    if digest is None:
        raise SystemExit("Runtime lacks the AppImage digest section")
    return digest


def build(args):
    runtime = args.runtime.resolve()
    digest = digest_field(runtime)
    target_dir = args.output_dir.resolve()
    target_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vocum-appimage-") as temp:
        work = Path(temp)
        appdir = work / "Vocum.AppDir"
        # Qt may spawn the system browser. Relative ELF search paths keep the bundled
        # libraries inside Vocum and its helper, without exporting LD_LIBRARY_PATH.
        rpath = "LDFLAGS=-Wl,--disable-new-dtags,-rpath,'$$ORIGIN/../lib:$$ORIGIN/..'"
        subprocess.run(["make", "-C", str(PROJECT), "-j2", f"BUILD={work / 'build'}", "PREFIX=/usr",
                        "LIBEXECDIR=/usr/lib/vocum", f"DESTDIR={appdir}", "CXXFLAGS=-O2 -march=x86-64 -mtune=generic", rpath, "install"], check=True)
        copy(HERE / "AppRun", appdir / "AppRun")
        (appdir / "usr/bin/qt.conf").write_text("[Paths]\nPrefix=..\nPlugins=lib/qt6/plugins\n")
        for name, target in {"vocum.desktop": "usr/share/applications/vocum.desktop",
                             "vocum.svg": "usr/share/icons/hicolor/scalable/apps/vocum.svg",
                             ".DirIcon": "vocum.svg"}.items():
            (appdir / name).symlink_to(target)
        prefix = appdir / "usr"
        inputs = bundle_libraries(prefix)
        # Restrict the private PipeWire plugin paths to the audio helper. A browser
        # opened from Vocum then inherits the desktop's normal audio environment.
        helper = prefix / "lib/vocum/vocum-engine"
        helper.rename(helper.with_suffix(".bin"))
        copy(HERE / "vocum-engine", helper)
        baseline = write_notices(prefix, inputs)
        write_runtime_notice(prefix / "share/licenses", runtime, args.runtime_licenses)
        # Each GLIBC_* string in an imported symbol version table names a required ABI.
        elf_files = [p for p in prefix.rglob("*") if p.is_file() and
                     (p.name.endswith(".so") or ".so." in p.name or p.name in ("vocum", "vocum-engine.bin"))]
        versions = [tuple(map(int, match.split(b"."))) for p in elf_files
                    for match in re.findall(rb"\bGLIBC_(2(?:\.[0-9]+)+)\x00", p.read_bytes())]
        glibc = ".".join(map(str, max(versions)))
        note = (f"Minimum glibc version: {glibc}\n"
                f"Maximum x86-64 package architecture level: v{baseline}\n"
                f"Standalone runtime SHA-256: {hashlib.sha256(runtime.read_bytes()).hexdigest()}\n")
        (prefix / "share/doc/vocum/APPIMAGE-BUILD.txt").write_text(note)
        print(note, flush=True)
        payload = work / "payload.squashfs"
        subprocess.run(["mksquashfs", str(appdir), str(payload), "-noappend", "-no-xattrs", "-all-root",
                        "-no-progress", "-comp", "zstd", "-processors", "2"], check=True)
        architecture = "x86_64" + (f"-v{baseline}" if baseline > 1 else "")
        target = target_dir / f"Vocum-1.1.0-{architecture}.AppImage"
        with tempfile.NamedTemporaryFile(dir=target_dir, prefix=".vocum-", delete=False) as handle:
            staging = Path(handle.name)
        try:
            with staging.open("w+b") as handle:
                for piece in [runtime, payload]:
                    with piece.open("rb") as source:
                        shutil.copyfileobj(source, handle)
                handle.seek(0)
                md5 = hashlib.file_digest(handle, "md5").digest()
                handle.seek(digest)
                handle.write(md5)
            staging.chmod(0o755)
            subprocess.run([str(staging), "--appimage-extract-and-run", "--help"], check=True)
            staging.replace(target)
        finally:
            staging.unlink(missing_ok=True)
        print(target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True,
                        help="executable standalone runtime-x86_64 from AppImage/type2-runtime")
    parser.add_argument("--runtime-licenses", type=Path, default=HERE / "runtime-licenses",
                        help="runtime component notices (defaults to those for fedfad5)")
    parser.add_argument("--output-dir", type=Path, default=PROJECT)
    build(parser.parse_args())
