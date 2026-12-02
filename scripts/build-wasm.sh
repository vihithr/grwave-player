#!/usr/bin/env bash
# Builds the C++ core to WebAssembly and copies grwave.js + grwave.wasm into web/wasm/.
#   scripts/build-wasm.sh [--test] [--clean]
#   --test   also builds the core unit tests and runs them under Node via ctest.
#   --clean  deletes this script's build directories first.
# Expects an activated emsdk (emcmake, emcc), cmake and ninja on PATH.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
run_tests=0
for arg in "$@"; do
  case "$arg" in
    --test) run_tests=1 ;;
    --clean) rm -rf "$root/build-wasm" "$root/build-test" ;;
    *) echo "unknown argument: $arg" >&2; exit 2 ;;
  esac
done

for tool in emcmake cmake ninja; do
  command -v "$tool" >/dev/null || { echo "$tool not found on PATH (activate emsdk first)" >&2; exit 1; }
done

cd "$root"
emcmake cmake -G Ninja -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DGRWAVE_BUILD_TESTS=OFF
cmake --build build-wasm --target grwave_wasm

mkdir -p web/wasm
cp build-wasm/platform/wasm/grwave.js build-wasm/platform/wasm/grwave.wasm web/wasm/
echo "web/wasm/grwave.wasm $(wc -c < web/wasm/grwave.wasm) bytes, grwave.js $(wc -c < web/wasm/grwave.js) bytes"

if [ "$run_tests" = 1 ]; then
  emcmake cmake -G Ninja -S . -B build-test -DCMAKE_BUILD_TYPE=Release -DGRWAVE_BUILD_TESTS=ON
  cmake --build build-test --target grwave_tests
  ctest --test-dir build-test --output-on-failure
fi
