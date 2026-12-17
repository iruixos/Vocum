#!/usr/bin/env bash
set -euo pipefail

project=$(cd "$(dirname "$0")/../.." && pwd)
id=com.iruixos.Vocum
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
version=$(sed -n 's/^pkgver=//p' "$project/PKGBUILD")
output=${1:-"$project/Vocum-$version-x86_64.flatpak"}
flatpak-builder --arch=x86_64 --default-branch=stable --disable-rofiles-fuse \
    --install-deps-from=flathub --state-dir="$work/state" --repo="$work/repo" \
    "$work/build" "$project/packaging/flatpak/$id.json"
flatpak build-bundle --arch=x86_64 --runtime-repo=https://flathub.org/repo/flathub.flatpakrepo \
    "$work/repo" "$work/Vocum.flatpak" "$id" stable
mv -- "$work/Vocum.flatpak" "$output"
