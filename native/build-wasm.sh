#!/bin/sh
# Builds the freestanding WebAssembly module used by engine.js.
#   native/build-wasm.sh [output.wasm] [extra clang flags...]
# Default output is shared/sgp4.wasm. Needs clang and wasm-ld (LLVM 18 is what
# CI uses; set CLANG=clang++-18 to pick a specific one).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${1:-"$here/../shared/sgp4.wasm"}
[ $# -gt 0 ] && shift
CLANG=${CLANG:-clang++}

exports="sgp4_alloc sgp4_free sgp4_satrec_size sgp4_init sgp4_propagate sgp4_look sgp4_track sgp4_gstime"
link=""
for e in $exports; do link="$link -Wl,--export=$e"; done

# shellcheck disable=SC2086
"$CLANG" --target=wasm32 -std=c++20 -O3 -ffreestanding -nostdlib \
  -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffp-contract=off -mbulk-memory \
  -Wall -Wextra -Werror \
  "$@" \
  -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=131072 -Wl,--initial-memory=2097152 $link \
  -o "$out" \
  "$here/src/fmath.cpp" "$here/src/sgp4.cpp" "$here/src/heap.cpp" "$here/src/batch.cpp"
chmod 644 "$out"
echo "wrote $out ($(wc -c < "$out") bytes)"
