"""Assemble source packages for the libraries in the portable Vocum release."""
import argparse
import csv
import hashlib
import io
from pathlib import Path
import re
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory
from typing import NamedTuple

# Adapted from iruixos DiskLens, copyright (c) 2026 iruixos, MIT (see LICENSE).
RUNTIME_COMMIT = "fedfad51acc2860b2916a1eef32ba4a500ff31ef"

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "packaging"))
from vocum_build import VERSION

INDEX = ROOT / "packaging/appimage/source-files.tsv"
PACKAGES = "usr/share/doc/vocum/PORTABLE-PACKAGES.tsv"
RUNTIME_SOURCES = {"type2-runtime", "fuse", "squashfuse", "musl", "mimalloc", "zstd", "zlib"}


class Source(NamedTuple):
    size: int
    digest: str
    url: str
    package: tuple[str, str]


def sources(inventory):
    """Match dpkg's source identity, including epochs and binary-only rebuilds."""
    packages = csv.DictReader(io.StringIO(inventory.decode()), delimiter="\t")
    required = {(p["Package base"], p["Source version"]) for p in packages}
    supplied = set()
    descriptors = set()
    runtime = set()
    files = {}
    for row in csv.DictReader(INDEX.read_text().splitlines(), delimiter="\t"):
        path = row["Path"]
        package = (row["Component"], row["Source version"])
        item = Source(int(row["Bytes"]), row["SHA256"], row["URL"], package)
        if (not re.fullmatch(r"(debian|runtime)/[A-Za-z0-9][A-Za-z0-9._+~-]*", path)
                or path in files or item.size <= 0 or not re.fullmatch(r"[0-9a-f]{64}", item.digest)
                or not all(package) or not item.url.startswith("https://")):
            raise ValueError(f"Invalid or duplicate source record for {path}")
        files[path] = item
        if path.startswith("debian/"):
            supplied.add(package)
            if path.endswith(".dsc"):
                if package in descriptors:
                    raise ValueError(f"Duplicate descriptor for {package}")
                descriptors.add(package)
        else:
            runtime.add(package[0])
            if package[0] == "type2-runtime" and package[1] != RUNTIME_COMMIT:
                raise ValueError("Wrong AppImage runtime source revision")
    if not required or supplied != required or descriptors != required:
        raise ValueError(f"Update the source index for this build. Missing {sorted(required - descriptors)}, "
                         f"extra {sorted(supplied - required)}")
    if runtime != RUNTIME_SOURCES:
        raise ValueError(f"Check AppImage runtime sources: {sorted(runtime ^ RUNTIME_SOURCES)}")
    return files


def check_descriptor(text, package, files):
    """Check the source package's own file list, even when the index omits a file."""
    name, version = package
    lines = text.splitlines()
    if f"Source: {name}" not in lines or f"Version: {version}" not in lines:
        raise ValueError(f"Incorrect source descriptor for {package}")
    parts = {path.removeprefix("debian/"): (item.digest, str(item.size))
             for path, item in files.items()
             if path.startswith("debian/") and item.package == package and not path.endswith(".dsc")}
    for line in lines[lines.index("Checksums-Sha256:") + 1:]:
        if not line.startswith((" ", "\t")):
            break
        digest, size, filename = line.split()
        if parts.pop(filename, None) != (digest, size):
            raise ValueError(f"Missing or mismatched source file {filename}")
    if parts:
        raise ValueError(f"Unlisted source files for {name}: {sorted(parts)}")


def documents(files, inventory):
    docs = {"THIRD-PARTY.md": (ROOT / "THIRD-PARTY.md").read_bytes(),
            "packaging/appimage/source-files.tsv": INDEX.read_bytes(), "PORTABLE-PACKAGES.tsv": inventory}
    hashes = {path: item.digest for path, item in files.items()}
    hashes.update({path: hashlib.sha256(data).hexdigest() for path, data in docs.items()})
    docs["SHA256SUMS"] = "".join(f"{digest}  {name}\n" for name, digest in sorted(hashes.items())).encode()
    return docs


def verify(archive, inventory):
    files = sources(inventory)
    docs = documents(files, inventory)
    expected = {path: (item.size, item.digest) for path, item in files.items()}
    expected.update({path: (len(data), hashlib.sha256(data).hexdigest()) for path, data in docs.items()})
    # Stream the exact files. Do not extract untrusted paths or accept an extra
    # archive entry just because the expected files also exist.
    with tarfile.open(archive, "r:") as tar:
        for member in tar:
            path = member.name.removeprefix(archive.stem + "/")
            if (member.name == path or path not in expected or not member.isfile()
                    or member.uid or member.gid or member.mode != 0o644):
                raise ValueError(f"Unexpected source archive entry {member.name}")
            size, digest = expected.pop(path)
            with tar.extractfile(member) as stream:
                if member.size != size or hashlib.file_digest(stream, "sha256").hexdigest() != digest:
                    raise ValueError(f"Source hash mismatch for {path}")
            if path.startswith("debian/") and path.endswith(".dsc"):
                with tar.extractfile(member) as stream:
                    check_descriptor(stream.read().decode(), files[path].package, files)
    if expected:
        raise ValueError(f"Missing source files {sorted(expected)}")
    return len(files)


def prepare(cache, path, item, fetch):
    file = cache / path
    if file.parent.is_symlink() or file.is_symlink():
        raise ValueError(f"Unexpected link in source cache at {file}")
    if not file.exists() and fetch:
        file.parent.mkdir(parents=True, exist_ok=True)
        with TemporaryDirectory(dir=file.parent) as work:
            part = Path(work) / "download"
            subprocess.run(["curl", "--disable", "-fsSL", "--proto", "=https", "--proto-redir", "=https",
                            "--max-filesize", str(item.size), "--retry", "2", "--output", part, item.url], check=True)
            with part.open("rb") as stream:
                if part.stat().st_size != item.size or hashlib.file_digest(stream, "sha256").hexdigest() != item.digest:
                    raise ValueError(f"Invalid download for {path}")
            part.rename(file)
    if not file.is_file() or file.stat().st_size != item.size:
        raise ValueError(f"Missing source or unexpected size at {file}")
    return file


def assemble(archive, inventory, cache, fetch=False):
    files = sources(inventory)
    docs = documents(files, inventory)
    with TemporaryDirectory(dir=archive.parent) as work:
        output = Path(work) / archive.name
        # Upstream tarballs are already compressed. Keep each original byte intact.
        with tarfile.open(output, "w") as tar:
            for name, data in docs.items():
                entry = tarfile.TarInfo(f"{archive.stem}/{name}")
                entry.size = len(data)
                tar.addfile(entry, io.BytesIO(data))
            for name, item in files.items():
                entry = tarfile.TarInfo(f"{archive.stem}/{name}")
                entry.size = item.size
                with prepare(cache, name, item, fetch).open("rb") as stream:
                    tar.addfile(entry, stream)
        verify(output, inventory)
        output.replace(archive)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir", type=Path, required=True, help="Directory containing the built AppImages")
    parser.add_argument("--cache", type=Path, help="Source cache containing debian/ and runtime/")
    parser.add_argument("--fetch", action="store_true", help="Download missing files from pinned HTTPS URLs")
    parser.add_argument("--verify", action="store_true", help="Check an existing archive offline")
    parser.add_argument("--revision", type=int, default=1)
    args = parser.parse_args()
    dist = args.output_dir.resolve()
    if args.revision < 1 or args.verify and args.fetch or not args.verify and args.cache is None:
        parser.error("Use --cache [--fetch] to build or --verify to check, with a positive revision")
    if args.cache and args.cache.resolve().is_relative_to(dist):
        parser.error("Keep the source cache outside the release directory")
    revision = f"-r{args.revision}" if args.revision > 1 else ""
    out = dist / f"Vocum-{VERSION}-third-party-sources.tar"
    # Only run this on a locally built release. Both bundled editions must
    # match, including every Debian source version, even on a repack.
    inventory = None
    for edition in ("x86_64", "x86_64-v3"):
        image = dist / f"Vocum-{VERSION}-{edition}{revision}.AppImage"
        with TemporaryDirectory() as work:
            subprocess.run([image, "--appimage-extract", PACKAGES], cwd=work, check=True, stdout=subprocess.DEVNULL)
            payload = (Path(work) / "squashfs-root" / PACKAGES).read_bytes()
        if inventory is not None and payload != inventory:
            raise ValueError("Bundled editions have different package inventories")
        inventory = payload
    if not args.verify:
        if out.exists() or out.is_symlink():
            raise FileExistsError(f"Refusing to replace {out}")
        assemble(out, inventory, args.cache.resolve(), args.fetch)
    print(f"Verified {verify(out, inventory)} component source files in {out.name}")


if __name__ == "__main__":
    main()
