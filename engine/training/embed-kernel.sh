#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")/.."
assembly=$(mktemp)
trap 'rm -f "$assembly"' EXIT
clang++ -x cuda --cuda-device-only --cuda-gpu-arch=sm_52 -nocudainc -nocudalib \
    -std=c++17 -O2 -S mask.cu -o "$assembly"
{
    echo '// Generated from mask.cu and weights.hpp with Clang/NVPTX.'
    echo 'static constexpr char spectralMaskPtx[] = R"vocum('
    cat "$assembly"
    echo ')vocum";'
} > kernel.hpp
