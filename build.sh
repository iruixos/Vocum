#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
project=$PWD
staging=$(mktemp -d)
trap 'rm -rf -- "$staging"' EXIT
tar --exclude=__pycache__ --transform='flags=r;s,^,vocum/,' \
    -cf "$staging/vocum-src.tar" audio engine packaging resources service ui Makefile build.sh PKGBUILD \
        README.md RELEASE_NOTES_1.0.0.md PROVENANCE.md LICENSE THIRD-PARTY.md COPYING.LGPL-3.0 COPYING.GPL-3.0
digest=$(sha256sum "$staging/vocum-src.tar" | cut -d' ' -f1)
sed "s/^sha256sums=.*/sha256sums=('$digest')/" PKGBUILD > "$staging/PKGBUILD"
cd "$staging"
PKGDEST="$staging" makepkg --noconfirm
SRCPKGDEST="$staging" makepkg --allsource --noconfirm
cp -- *.pkg.tar* *.src.tar* "$project/"
