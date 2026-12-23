#!/usr/bin/env python3
"""Build a Type 2 AppImage using installed Arch/CachyOS packages and an upstream runtime."""
import argparse
import hashlib
import json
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
from portable import bundle_libraries, copy, output, write_notices
from vocum_build import VERSION, changes
sys.path.insert(0, str(HERE.parent / "updater"))
from installation import identity
from releases import EDITIONS, channel_for, order, suffix


def stage_updates(prefix, edition, revision):
    if edition not in EDITIONS:
        raise ValueError(f"Unsupported Vocum update edition: {edition}")
    order(VERSION, revision)
    source = HERE.parent / "updater"
    target = prefix / "updates"
    key = source / "public.pem"
    der = subprocess.check_output(["openssl", "pkey", "-pubin", "-in", key, "-outform", "DER"])
    if len(der) != 44 or der[:12] != bytes.fromhex("302a300506032b6570032100"):
        raise ValueError("Expected an Ed25519 update public key")
    for name in ("installation.py", "releases.py", "supervisor.py"):
        copy(source / name, target / name)
    # Re-export just the public portion, never an arbitrary PEM file.
    (target / "public.pem").write_bytes(subprocess.check_output(
        ["openssl", "pkey", "-pubin", "-in", key, "-pubout"]))
    info = dict(app="Vocum", channel=channel_for(VERSION), edition=edition, version=VERSION,
                revision=revision, key_sha256=hashlib.sha256(der).hexdigest())
    (target / "build.json").write_text(json.dumps(info, sort_keys=True, separators=(",", ":")))
    (target / "changes.md").write_bytes(changes())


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


def check_baseline_isa(binary):
    # -march applies to the app sources. The toolchain's startup objects can
    # independently raise the ISA requirement of the linked executable.
    notes = output("readelf", "--notes", "--wide", str(binary))
    higher = re.findall(r"\bx86-64-v[2-9]\b", notes)
    if higher:
        raise SystemExit(f"{binary.name} declares {', '.join(sorted(set(higher)))}. "
                         "Build the system-libraries edition with a baseline x86-64 toolchain and startup files.")


def build(args):
    if args.system_libs and args.v3_libraries:
        raise SystemExit("Use --v3-libraries only for bundled builds")
    order(VERSION, args.revision)
    changes()  # Fail early if the matching update notes are missing.
    runtime = args.runtime.resolve()
    digest_field(runtime)  # Reject invalid runtimes before executing them.
    if args.system_libs or args.v3_libraries:
        check_baseline_isa(runtime)
    target_dir = args.output_dir.resolve()
    target_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="vocum-appimage-") as temp:
        work = Path(temp)
        appdir = work / "Vocum.AppDir"
        # Qt may spawn the system browser. Relative ELF search paths keep the bundled
        # libraries inside Vocum and its helper, without exporting LD_LIBRARY_PATH.
        ldflags = "LDFLAGS=" if args.system_libs else "LDFLAGS=-Wl,--disable-new-dtags,-rpath,'$$ORIGIN/../lib:$$ORIGIN/..'"
        subprocess.run(["make", "-C", str(PROJECT), "-j2", f"BUILD={work / 'build'}", "PREFIX=/usr",
                        "LIBEXECDIR=/usr/lib/vocum", f"DESTDIR={appdir}", "CXXFLAGS=-O2 -march=x86-64 -mtune=generic",
                        ldflags, "install"], check=True)
        copy(HERE / "AppRun", appdir / "AppRun")
        (appdir / "AppRun").chmod(0o755)
        for name, target in {"vocum.desktop": "usr/share/applications/vocum.desktop",
                             "vocum.svg": "usr/share/icons/hicolor/scalable/apps/vocum.svg",
                             ".DirIcon": "vocum.svg"}.items():
            (appdir / name).symlink_to(target)
        prefix = appdir / "usr"
        helper = prefix / "lib/vocum/vocum-engine"
        if args.system_libs or args.v3_libraries:
            from audit_isa import check_baseline_code

            for binary in (prefix / "bin/vocum", helper):
                check_baseline_isa(binary)
                instructions = check_baseline_code(binary)
                print(f"Verified x86-64 baseline code in {binary.name} ({instructions} instructions).", flush=True)
        if args.system_libs:
            architecture = "x86_64-system-libs"
            cpu_note = ("Vocum CPU target: x86-64 baseline\n"
                        "Library provider: host Qt, KDE, GStreamer and PipeWire")
        else:
            (prefix / "bin/qt.conf").write_text("[Paths]\nPrefix=..\nPlugins=lib/qt6/plugins\n")
            if args.v3_libraries:
                from v3 import stage
                baseline = stage(args.v3_libraries, work, prefix)
            else:
                baseline = write_notices(prefix, bundle_libraries(prefix))
            # Restrict the private PipeWire plugin paths to the audio helper. A browser
            # opened from Vocum then inherits the desktop's normal audio environment.
            helper.rename(helper.with_suffix(".bin"))
            copy(HERE / "vocum-engine", helper)
            architecture = "x86_64" + (f"-v{baseline}" if baseline > 1 else "")
            cpu_note = f"Maximum x86-64 package architecture level: v{baseline}"
        write_runtime_notice(prefix / "share/licenses", runtime, args.runtime_licenses)
        # Each GLIBC_* string in an imported symbol version table names a required ABI.
        elf_files = [p for p in prefix.rglob("*") if p.is_file() and
                     (p.name.endswith(".so") or ".so." in p.name or p.name in ("vocum", "vocum-engine", "vocum-engine.bin"))]
        versions = [tuple(map(int, match.split(b"."))) for p in elf_files
                    for match in re.findall(rb"\bGLIBC_(2(?:\.[0-9]+)+)\x00", p.read_bytes())]
        glibc = ".".join(map(str, max(versions)))
        note = (f"Minimum glibc version: {glibc}\n"
                f"{cpu_note}\n"
                f"Standalone runtime SHA-256: {hashlib.sha256(runtime.read_bytes()).hexdigest()}\n")
        (prefix / "share/doc/vocum/APPIMAGE-BUILD.txt").write_text(note)
        print(note, flush=True)
        stage_updates(prefix, architecture, args.revision)
        pack_appdir(appdir, runtime, target_dir / f"Vocum-{VERSION}-{architecture}{suffix(args.revision)}.AppImage")


def pack_appdir(appdir, runtime, target):
    """Write and smoke-test the Type 2 image before publishing the filename."""
    digest = digest_field(runtime)
    target_dir = target.parent
    with tempfile.TemporaryDirectory(prefix="vocum-payload-") as temp:
        payload = Path(temp) / "payload.squashfs"
        subprocess.run(["mksquashfs", str(appdir), str(payload), "-noappend", "-no-xattrs", "-all-root",
                        "-no-progress", "-comp", "zstd", "-processors", "2"], check=True)
        with tempfile.NamedTemporaryFile(dir=target_dir, prefix=".vocum-", delete=False) as handle:
            staging = Path(handle.name)
        try:
            with staging.open("w+b") as handle:
                for piece in [runtime, payload]:
                    with piece.open("rb") as source:
                        shutil.copyfileobj(source, handle)
                # Bind the outer executable to the running edition even if renamed.
                info = json.loads((appdir / "usr/updates/build.json").read_bytes())
                handle.write(identity(info))
                handle.seek(0)
                md5 = hashlib.file_digest(handle, "md5").digest()
                handle.seek(digest)
                handle.write(md5)
            staging.chmod(0o755)
            probe = [str(staging), "--appimage-extract-and-run"]
            if (subprocess.check_output([*probe, "--version"]).strip() != f"Vocum {info['version']}".encode()
                    or json.loads(subprocess.check_output([*probe, "--update-info"])) != info):
                raise ValueError("The built AppImage failed its version or identity check")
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
    parser.add_argument("--revision", type=int, default=1, help="packaging revision, starting at 1 per version")
    parser.add_argument("--v3-libraries", type=Path,
                        help="reuse the pinned libraries of Vocum-1.2.4-x86_64-v3.AppImage")
    parser.add_argument("--system-libs", action="store_true",
                        help="package baseline x86-64 Vocum executables that use the host's Qt, KDE and audio libraries")
    build(parser.parse_args())
