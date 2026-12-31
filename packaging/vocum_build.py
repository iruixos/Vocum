"""Shared release identity. Never execute PKGBUILD as Python or shell code."""
from pathlib import Path
import re

PROJECT = Path(__file__).resolve().parents[1]
VERSION, = re.findall(r'^pkgver=([0-9][0-9a-z.-]*)$', (PROJECT / 'PKGBUILD').read_text(), re.M)


def release_tag(version, revision=1):
    """Keep the public tag separate from the comparable package version."""
    beta = re.fullmatch(r'(\d+\.\d+\.\d+)beta([1-9]\d*)', version)
    tag = f'beta-{beta[1]}-{beta[2]}' if beta else f'release-{version}'
    return tag if revision == 1 else f'{tag}-r{revision}'


def changes():
    """Only ship the user-facing section in the post-update dialog."""
    notes = (PROJECT / f'RELEASE_NOTES_{VERSION}.md').read_text(encoding='utf-8')
    section = re.search(r"^## What[’']s new\s*\n(.*?)(?=^## |\Z)", notes, re.M | re.S)
    if not section or not section[1].strip():
        raise ValueError(f"Missing What's new section in the release notes for Vocum {VERSION}")
    body = (section[1].strip() + '\n').encode()
    if len(body) > 64 * 1024:
        raise ValueError('Reduce the update notes to 64 KiB or less')
    return body
