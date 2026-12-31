#!/usr/bin/env bash
# One reviewed source list for the public tarball, pacman and RPM builders.
set -euo pipefail
cd -- "$(dirname -- "$0")/.."
version=$(sed -n 's/^pkgver=//p' PKGBUILD)
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+(-?(alpha|beta|rc)\.?[0-9]+)?$ ]] || exit 2
files=(
    .gitattributes .gitignore COPYING.GPL-3.0 COPYING.LGPL-3.0 LICENSE Makefile PKGBUILD
    PROVENANCE.md README.md "RELEASE_NOTES_${version}.md" THIRD-PARTY.md UPDATES.md build.sh sign_updates.py
    audio/*.{cpp,hpp} engine/CADENCE.md engine/quality48.safetensors engine/cadence.sha256 engine/MODEL.md engine/TEMPORAL.md engine/VOICE.md engine/temporal.f32 engine/temporal.sha256 engine/*.{cpp,cu,hpp} engine/training/*.{cpp,py,sh}
    engine/training/temporal/*.{py,sha256} engine/training/speaker/*.py
    packaging/KissFFT-COPYING packaging/source.sh packaging/{portable,vocum_build}.py
    packaging/appimage/{AppRun,vocum-engine,*.py,source-files.tsv}
    packaging/appimage/runtime-licenses/{libfuse-LGPL2.txt,musl-COPYRIGHT,*-LICENSE}
    packaging/flatpak/*.{py,sh,json,xml} packaging/rpm/{build.sh,vocum.spec}
    packaging/updater/{coordination.py,installation.py,releases.py,supervisor.py,public.pem}
    resources/*-COPYING resources/*.{svg,png,desktop,qrc} service/*.{cpp,hpp} tests/*.{py,hpp,cpp}
    ui/*.{cpp,hpp} ui/ext-background-effect-v1.xml
)
for file in "${files[@]}"; do
    if [[ ! -f "$file" || -L "$file" ]] || grep -aqE -- '^-----BEGIN ([A-Z0-9 ]+ )?PRIVATE KEY-----' "$file"; then
        echo "Unexpected or unsafe source file: $file" >&2
        exit 1
    fi
done
# Only the canonical public key is eligible for distribution.
openssl pkey -pubin -in packaging/updater/public.pem -pubout | cmp - packaging/updater/public.pem
case "${1:-}" in
    --list) printf '%s\n' "${files[@]}" | LC_ALL=C sort; exit ;;
    --pacman) folder=vocum; options=() ;;
    --release) folder=vocum-$version; options=(--gzip) ;;
    *) echo 'Usage: packaging/source.sh --list | --release OUTPUT | --pacman OUTPUT' >&2; exit 2 ;;
esac
tar --create "${options[@]}" --file="$2" --sort=name --mtime="@${SOURCE_DATE_EPOCH:-0}" \
    --owner=0 --group=0 --numeric-owner --mode='u+rw,go+rX,go-w' \
    --transform="flags=r;s,^,$folder/," -- "${files[@]}"
