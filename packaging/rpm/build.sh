#!/usr/bin/env bash
set -euo pipefail

project=$(cd -- "$(dirname -- "$0")/../.." && pwd)
spec="$project/packaging/rpm/vocum.spec"
version=$(awk '$1 == "Version:" { print $2; exit }' "$spec")
source_name="vocum-$version.tar.gz"
output=$project
fedora_release=
source_only=false

usage() {
    echo "Usage: $0 [--fedora NUMBER] [--output DIRECTORY] [--source-only]"
}

while (( $# )); do
    case $1 in
        --fedora)
            if (( $# < 2 )) || [[ ! $2 =~ ^[1-9][0-9]*$ ]]; then usage >&2; exit 2; fi
            fedora_release=$2
            shift 2 ;;
        --output)
            if (( $# < 2 )) || [[ -z $2 ]]; then usage >&2; exit 2; fi
            output=$2
            shift 2 ;;
        --source-only) source_only=true; shift ;;
        -h|--help) usage; exit 0 ;;
        *) usage >&2; exit 2 ;;
    esac
done

mkdir -p -- "$output"
output=$(cd -- "$output" && pwd)
staging=$(mktemp -d)
trap 'rm -rf -- "$staging"' EXIT
mkdir "$staging/input" "$staging/result"
tar --create --gzip --file="$staging/input/$source_name" --directory="$project" \
    --sort=name --mtime="@${SOURCE_DATE_EPOCH:-0}" --owner=0 --group=0 --numeric-owner \
    --exclude=__pycache__ --transform="flags=r;s,^,vocum-$version/," \
    audio engine resources service ui packaging/rpm Makefile build.sh PKGBUILD \
    README.md RELEASE_NOTES_1.0.0.md PROVENANCE.md LICENSE THIRD-PARTY.md COPYING.LGPL-3.0 COPYING.GPL-3.0
cp -- "$staging/input/$source_name" "$output/"
if [[ $source_only == true ]]; then
    printf 'Source archive: %s/%s\n' "$output" "$source_name"
    exit 0
fi

if [[ -z $fedora_release ]]; then
    fedora_release=$(rpm -E '%{fedora}' 2>/dev/null || :)
    if [[ ! $fedora_release =~ ^[1-9][0-9]*$ && -r /etc/os-release ]]; then
        fedora_release=$(
            . /etc/os-release
            case ${ID:-} in
                fedora|bazzite) printf '%s' "${VERSION_ID:-}" ;;
            esac
        )
    fi
    [[ $fedora_release =~ ^[1-9][0-9]*$ ]] || fedora_release=45
fi
if command -v podman >/dev/null; then
    runtime=podman
elif command -v docker >/dev/null; then
    runtime=docker
else
    echo 'Building RPMs needs Podman or Docker to run the Fedora build container.' >&2
    exit 1
fi

# Stream through the container so the host checkout and its SELinux labels
# remain private, and both rootless and rootful builders return user-owned RPMs.
cp -- "$spec" "$staging/input/vocum.spec"
tar -C "$staging/input" -cf - "$source_name" vocum.spec |
    "$runtime" run --rm -i --platform linux/amd64 "registry.fedoraproject.org/fedora:$fedora_release" \
    bash -euo pipefail -c '
        exec 3>&1 1>&2
        dnf5 -y install rpm-build redhat-rpm-config dnf5-plugins tar gzip </dev/null
        top=/tmp/vocum-rpmbuild
        mkdir -p "$top/SOURCES" "$top/export"
        tar --no-same-owner -C "$top/SOURCES" -xf -
        spec="$top/SOURCES/vocum.spec"
        dnf5 -y builddep "$spec"
        rpmbuild -ba --define "_topdir $top" "$spec"
        binary=("$top"/RPMS/x86_64/vocum-[0-9]*.x86_64.rpm)
        dnf5 -y install "${binary[@]}"
        rpm -V vocum
        /usr/bin/vocum --help
        cp -- "${binary[@]}" "$top"/SRPMS/vocum-*.src.rpm "$top/export/"
        cd "$top/export"
        tar -cf - -- *.rpm >&3
    ' >"$staging/rpms.tar"

tar -C "$staging/result" -xf "$staging/rpms.tar"
binary=("$staging/result"/vocum-"$version"-*.fc"$fedora_release".x86_64.rpm)
source_rpm=("$staging/result"/vocum-"$version"-*.fc"$fedora_release".src.rpm)
cp -- "${binary[@]}" "${source_rpm[@]}" "$output/"
printf 'Built %s and %s in %s\n' "$(basename "${binary[0]}")" "$(basename "${source_rpm[0]}")" "$output"
