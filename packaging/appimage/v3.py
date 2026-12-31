"""Reuse the verified 1.2.4 library set when the build host only has v4 packages."""

import hashlib
import re
import shutil
import subprocess
from pathlib import Path

from portable import HOST_LIBRARY, copy, output

# Pin the entire official artifact, including its license bundle and inventory.
SOURCE_SHA256 = "fcf69b16d3e6a7115f522c26d8612d56d028b614f40dbd704a92f30ff0160435"
SQUASHFS_OFFSET = 944632


def stage(image: Path, work: Path, prefix: Path):
    # Extract a private, verified copy. The older AppImage is never executed.
    archive = work / "libraries.AppImage"
    shutil.copyfile(image, archive)
    with archive.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != SOURCE_SHA256:
            raise SystemExit(
                "Expected Vocum-1.2.4-x86_64-v3.AppImage with SHA-256 " + SOURCE_SHA256
            )
    root = work / "v3"
    subprocess.run(
        [
            "unsquashfs",
            "-quiet",
            "-no-progress",
            "-offset",
            str(SQUASHFS_OFFSET),
            "-d",
            str(root),
            str(archive),
            "usr/lib",
            "usr/share/pipewire/client.conf",
            "usr/share/licenses",
            "usr/share/doc/vocum/PORTABLE-PACKAGES.tsv",
        ],
        check=True,
    )
    src = root / "usr"
    inventory = Path("share/doc/vocum/PORTABLE-PACKAGES.tsv")
    tiers = {line.split("\t")[2] for line in (src / inventory).read_text().splitlines()[1:]}
    if "x86_64_v3" not in tiers or not tiers <= {"any", "x86_64", "x86_64_v3"}:
        raise SystemExit("Unexpected architecture in the pinned v3 inventory")
    keep = ("share/pipewire/client.conf", inventory)
    for path in keep:
        copy(src / path, prefix / path)
    for relative, exclude in (
        ("lib", {"vocum"}),
        ("share/licenses", {"vocum", "AppImage-runtime", "AppImage-runtime.txt"}),
    ):
        for item in sorted((src / relative).iterdir()):
            if item.name in exclude:
                continue
            destination = prefix / relative / item.name
            if item.is_dir():
                shutil.copytree(item, destination)
            else:
                copy(item, destination)

    # Both fresh executables must resolve every non-host library from the
    # bundle. Fail if the local toolchain needs newer symbols or providers.
    lib = prefix / "lib"
    for program in (prefix / "bin/vocum", lib / "vocum/vocum-engine"):
        report = output("ldd", str(program))
        if "not found" in report:
            raise SystemExit(f"{program.name}: missing v3 dependencies\n{report}")
        for line in report.splitlines():
            match = re.match(r"\s*([^/\s]+) => (/.+) \(0x[\da-f]+\)$", line)
            if (
                match
                and not HOST_LIBRARY.fullmatch(match[1])
                and not Path(match[2]).resolve().is_relative_to(lib)
            ):
                raise SystemExit(f"{program.name}: unexpected host library {line}")
    print("Verified 1.2.4 v3 libraries, license inventory and beta dependency resolution.")
    return 3
