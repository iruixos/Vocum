"""Build the portable and legacy updater editions without access to the desktop or network."""
# Adapted from iruixos DiskLens, copyright (c) 2026 iruixos, MIT (see LICENSE).
import argparse
from hashlib import sha256
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from build import EDITIONS, PORTABLE_RUNTIME, PROJECT, VERSION, channel_for, order, suffix
sys.path.insert(0, str(HERE.parent / "flatpak"))
from bundle import baseline


def build_environment(runtime):
    if not os.getenv("DEBIAN_ROOT"):
        raise SystemExit("Set DEBIAN_ROOT to a separate, trusted Debian 13 amd64 build root.")
    root = Path(os.environ["DEBIAN_ROOT"]).resolve()
    version = root / "etc/debian_version"
    if root == Path("/") or not version.is_file() or not version.read_text().startswith("13."):
        raise SystemExit("Expected a separate Debian 13 amd64 build root.")
    for path in ("usr/bin/make", "usr/bin/qmake6", "usr/bin/mksquashfs", "usr/bin/openssl",
                 "usr/bin/wayland-scanner", "usr/include/wayland-client.h",
                 "usr/share/wayland-protocols/staging/xdg-toplevel-icon/xdg-toplevel-icon-v1.xml",
                 "usr/share/wayland-protocols/stable/xdg-shell/xdg-shell.xml", "usr/share/pipewire/client.conf",
                 "usr/bin/python3", "usr/bin/readelf", "usr/bin/patchelf", "usr/bin/dpkg-query", "var/lib/dpkg/status",
                 "usr/lib/x86_64-linux-gnu/libQt6Widgets.so.6", "usr/lib/x86_64-linux-gnu/libKF6DBusAddons.so.6",
                 "usr/lib/x86_64-linux-gnu/libpipewire-0.3.so.0", "usr/lib/x86_64-linux-gnu/libgstfft-1.0.so.0"):
        if not (root / path).is_file():
            raise SystemExit(f"Missing {path} in DEBIAN_ROOT. See README.md for the build dependencies.")
    if not shutil.which("bwrap"):
        raise SystemExit("Install bubblewrap on the build host.")
    if not runtime.is_file() or sha256(runtime.read_bytes()).hexdigest() != PORTABLE_RUNTIME:
        raise SystemExit(f"Expected the unmodified standalone fedfad5 runtime with SHA-256 {PORTABLE_RUNTIME}")
    return root


def isolated(root, work, *args):
    subprocess.run([
        "bwrap", "--unshare-all", "--die-with-parent", "--new-session", "--clearenv",
        "--ro-bind", root, "/", "--proc", "/proc", "--dev", "/dev",
        "--tmpfs", "/tmp", "--tmpfs", "/run", "--tmpfs", "/home", "--dir", "/home/build",
        "--bind", work, "/tmp/work", "--chdir", "/tmp/work/source",
        "--setenv", "HOME", "/home/build", "--setenv", "LANG", "C.UTF-8",
        "--setenv", "PATH", "/usr/bin:/bin", "--setenv", "TZ", "UTC",
        "--setenv", "PYTHONDONTWRITEBYTECODE", "1", "--", *args,
    ], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, help="A new directory to receive the images and checksums")
    parser.add_argument("--revision", type=int, default=1)
    parser.add_argument("--check", action="store_true", help="Check the build root and runtime without building")
    parser.add_argument("--flatpak", action="store_true",
                        help="also export the baseline stable Flatpak on Freedesktop 25.08")
    args = parser.parse_args()
    if args.flatpak and channel_for(VERSION) != "stable":
        parser.error("Do not export previews to the stable Flatpak branch.")
    order(VERSION, args.revision)
    system = build_environment(args.runtime)
    if args.check:
        print("Debian 13 build files and pinned AppImage runtime found.")
        return
    if not args.output_dir or args.output_dir.exists() or args.output_dir.is_symlink():
        parser.error("Choose a new --output-dir to preserve earlier builds.")
    dest = args.output_dir
    dest.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(prefix="vocum-portable-") as tmp:
        work = Path(tmp)
        source = work / "source"
        paths = subprocess.check_output(["bash", "packaging/source.sh", "--list"], cwd=PROJECT, text=True)
        for name in paths.splitlines():
            (source / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(PROJECT / name, source / name)
        runtime = work / "runtime-x86_64"
        shutil.copyfile(args.runtime, runtime)
        runtime.chmod(0o755)
        build = ["python3", "-IB", "packaging/appimage/build.py", "--runtime", "../runtime-x86_64",
                 "--portable", "--revision", str(args.revision), "--output-dir", "../images"]
        extra = ["--flatpak-tree", "../flatpak"] if args.flatpak else []
        isolated(system, work, *build, "--compat-v3", *extra)
        isolated(system, work, *build, "--system-libs")
        # Only publish a full set after every executable has passed its checks.
        with TemporaryDirectory(dir=dest.parent, prefix=".vocum-") as staging:
            stage = Path(staging) / "images"
            stage.mkdir()
            for edition in EDITIONS:
                name = f"Vocum-{VERSION}-{edition}{suffix(args.revision)}.AppImage"
                image = work / "images" / name
                if image.is_symlink() or not image.is_file():
                    raise ValueError(f"Missing regular image {name}")
                shutil.copy2(image, stage / name)
                digest = sha256((stage / name).read_bytes()).hexdigest()
                (stage / (name + ".sha256")).write_text(f"{digest}  {name}\n")
            if args.flatpak:
                name = f"Vocum-{VERSION}-x86_64{suffix(args.revision)}.flatpak"
                baseline(work / "flatpak", stage / name)
                digest = sha256((stage / name).read_bytes()).hexdigest()
                (stage / (name + ".sha256")).write_text(f"{digest}  {name}\n")
            stage.rename(dest)
    print(f"Portable release files in {dest}")


if __name__ == "__main__":
    main()
