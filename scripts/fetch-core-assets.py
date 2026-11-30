#!/usr/bin/env python3
"""Fetch the one compiled-in file the imported XSEmu Core (core/, VIctory-NVIDIA) needs.

`crates/victory-formats/src/bcpack-tables.bin` (78 KB) holds the constant tables of the BCPack
texture format, which `bcpack.rs` includes with `include_bytes!` to decode the title's textures. It
is a constant of the format, not game data: the same file is what the launcher already fetches for
the other VIctory forks, by the same SHA-256.

This repository keeps no binaries outside tests/data/ (CONTRIBUTING.md, "No game data"), so the file
is not committed with the import: this script fetches it from the pinned upstream tag and refuses
anything whose SHA-256 is not the one below. It is idempotent - a file that already has the right
hash is left alone - and CI runs it before building the Core.

    python scripts/fetch-core-assets.py            # fetch what is missing
    python scripts/fetch-core-assets.py --check    # exit 1 when a file is missing or wrong
"""

from __future__ import annotations

import argparse
import hashlib
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# One entry per build-time file: where it goes in core/, the tag it comes from, its SHA-256.
# The tag is the import's base (UPSTREAM.md); a moved tag is caught by the hash, not trusted.
TAG = "v2026.11.29.04"
REPOSITORY = "trustno1-coder/VIctory-NVIDIA"
ASSETS = [
    (
        "crates/victory-formats/src/bcpack-tables.bin",
        f"https://raw.githubusercontent.com/{REPOSITORY}/{TAG}/crates/victory-formats/src/bcpack-tables.bin",
        "1f1d4760419202bb5672f0c428ce51e456b5d08fbaec8f371d043fd94e01c36b",
    ),
]
# raw.githubusercontent.com answers a request with no User-Agent, but says which one it saw; a
# named one keeps the fetch out of the anonymous pool that gets rate limited.
USER_AGENT = "xsemu-fetch-core-assets/1"


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def fetch(url: str, destination: Path) -> bytes:
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=60) as response:
        return response.read()


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="report a missing or wrong file instead of fetching it")
    parser.add_argument("--quiet", action="store_true")
    options = parser.parse_args(argv)

    failed = False
    for relative, url, expected in ASSETS:
        destination = ROOT / "core" / relative
        if destination.is_file() and sha256_of(destination) == expected:
            if not options.quiet:
                print(f"{relative}: present")
            continue
        if options.check:
            print(f"{relative}: missing or not the pinned file, run scripts/fetch-core-assets.py", file=sys.stderr)
            failed = True
            continue
        try:
            data = fetch(url, destination)
        except OSError as error:
            print(f"{relative}: {url}: {error}", file=sys.stderr)
            return 1
        digest = hashlib.sha256(data).hexdigest()
        if digest != expected:
            print(f"{relative}: {url} gave SHA-256 {digest}, not {expected}; not written", file=sys.stderr)
            return 1
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
        if not options.quiet:
            print(f"{relative}: fetched {len(data)} bytes from {TAG}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
