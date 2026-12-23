#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
assembly="$work/temporal.ptx"
header=$(mktemp ./temporal_ptx.hpp.XXXXXX)
trap 'rm -f "$assembly" "$header"; rmdir "$work"' EXIT
# This kernel is self-contained. Point Clang at an empty toolkit directory
# so the installed CUDA SDK cannot silently raise the required PTX version.
clang++ -x cuda --cuda-device-only --cuda-path="$work" --cuda-gpu-arch=sm_52 -nocudainc -nocudalib \
    -std=c++17 -O2 -S temporal.cu -o "$assembly"
grep -qxF '.version 4.1' "$assembly" || { echo "Expected PTX 4.1 for sm_52" >&2; exit 1; }
{
    echo '// Generated from temporal.cu with Clang/NVPTX.'
    echo 'static constexpr char temporalPtx[] = R"vocum('
    cat "$assembly"
    echo ')vocum";'
} > "$header"
chmod 644 "$header"
mv "$header" temporal_ptx.hpp
