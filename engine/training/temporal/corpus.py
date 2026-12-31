"""Download a fixed VCTK 0.92 subset from Edinburgh. See TEMPORAL.md for attribution."""

import argparse
import concurrent.futures
import hashlib
import io
import re
import time
import urllib.request
import zipfile
from pathlib import Path

URL = "https://datashare.ed.ac.uk/server/api/core/bitstreams/535f4286-e54c-4038-838c-a02285e32cb2/content"
SIZE = 11747302977


class PartialZip(io.RawIOBase):
    def __init__(self):
        self.position = 0
        self.cache = []

    def seek(self, offset, whence=0):
        self.position = (0, self.position, SIZE)[whence] + offset
        return self.position

    def tell(self):
        return self.position

    def seekable(self):
        return True

    def fetch(self, start, end):
        for offset, data in self.cache:
            if offset <= start and end <= offset + len(data):
                return data[start - offset : end - offset]
        if not 0 <= start < end <= SIZE or end - start > 13_000_000:
            raise ValueError("Unexpected range in the VCTK archive")
        request = urllib.request.Request(URL, headers={"Range": f"bytes={start}-{end - 1}"})
        with urllib.request.urlopen(request, timeout=90) as response:
            expected = f"bytes {start}-{end - 1}/{SIZE}"
            if response.status != 206 or response.headers.get("Content-Range") != expected:
                raise ValueError("Edinburgh did not return the requested archive range")
            data = response.read(end - start)
            if len(data) != end - start:
                raise ValueError("Incomplete VCTK download")
        self.cache.append((start, data))
        return data

    def read(self, size=-1):
        end = SIZE if size < 0 else min(SIZE, self.position + size)
        if end <= self.position:
            return b""
        data = self.fetch(self.position, end)
        self.position = end
        return data


HERE = Path(__file__).resolve().parent


def read_manifest(path):
    return {name: digest for digest, name in (row.split() for row in path.read_text().splitlines())}


def download(root, split, speaker, names, expected, directory):
    folder = root / split
    folder.mkdir(parents=True, exist_ok=True)
    for attempt in range(4):
        try:
            remote = PartialZip()
            remote.cache.append(directory)
            with zipfile.ZipFile(remote) as archive:
                entries = [
                    archive.getinfo(f"wav48_silence_trimmed/{speaker}/{name}") for name in names
                ]
                # Group neighbouring recordings into bounded HTTP ranges.
                start = end = None
                for entry in sorted(entries, key=lambda item: item.header_offset):
                    stop = min(SIZE, entry.header_offset + entry.compress_size + 1024)
                    if start is not None and stop - start > 12_000_000:
                        remote.fetch(start, end)
                        start = None
                    if start is None:
                        start = entry.header_offset
                    end = stop
                remote.fetch(start, end)
                for entry in entries:
                    name = Path(entry.filename).name
                    data = archive.read(entry)
                    if hashlib.sha256(data).hexdigest() != expected[name]:
                        raise ValueError(f"Checksum mismatch for {name}")
                    target = folder / name
                    if not target.exists():
                        with target.open("xb") as f:
                            f.write(data)
                    elif target.read_bytes() != data:
                        raise ValueError(f"Existing file has different contents: {target}")
            print(split, speaker, len(names), flush=True)
            return
        except (OSError, zipfile.BadZipFile):
            if attempt == 3:
                raise
            time.sleep(2 ** (attempt + 1))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--split", choices=("test", "train", "validation", "all"), default="all")
    args = parser.parse_args()
    holdout = read_manifest(HERE / "holdout.sha256")
    expected = read_manifest(HERE / "development.sha256") | holdout
    jobs = {}
    checked = 0
    for name, digest in expected.items():
        if not re.fullmatch(r"p[0-9]{3}_[0-9]{3}_mic1\.flac", name):
            raise ValueError(f"Invalid manifest entry {name}")
        speaker = name[:4]
        split = (
            "test" if name in holdout else ("validation" if int(speaker[1:]) <= 240 else "train")
        )
        if args.split not in ("all", split):
            continue
        path = args.root / split / name
        if path.exists():
            if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
                raise ValueError(f"Existing file has different contents: {path}")
            checked += 1
        else:
            jobs.setdefault((split, speaker), []).append(name)
    print("Verified", checked, "pending files", sum(map(len, jobs.values())), flush=True)
    if not jobs:
        return
    source = PartialZip()
    source.fetch(SIZE - 13_000_000, SIZE)
    directory = source.cache[0]
    with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
        futures = [
            pool.submit(download, args.root, split, speaker, names, expected, directory)
            for (split, speaker), names in jobs.items()
        ]
        for future in concurrent.futures.as_completed(futures):
            future.result()


if __name__ == "__main__":
    main()
