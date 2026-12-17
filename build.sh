#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
project=$PWD
staging=$(mktemp -d)
trap 'rm -rf -- "$staging"' EXIT
./packaging/source.sh --pacman "$staging/vocum-src.tar"
digest=$(sha256sum "$staging/vocum-src.tar" | cut -d' ' -f1)
sed "s/^sha256sums=.*/sha256sums=('$digest')/" PKGBUILD > "$staging/PKGBUILD"
cd "$staging"
PKGDEST="$staging" makepkg --noconfirm
SRCPKGDEST="$staging" makepkg --allsource --noconfirm
cp -- *.pkg.tar* *.src.tar* "$project/"
