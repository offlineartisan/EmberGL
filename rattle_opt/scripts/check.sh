#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT/rattle_opt"

bazel test --jobs=2 --nocache_test_results \
  @rattle_dsp_proofs//dsp_core:dsp_core_test //base/... //opt/...
bazel build --jobs=2 //:embergl_bridge //:libembergl_rattle.so

mkdir -p build
rm -f build/libembergl_rattle.so
cp bazel-bin/libembergl_rattle.so build/
g++ -O3 -std=c++17 -Wall -Wextra -Iinclude harness/test_rattle_ffi.cpp \
  -Lbuild -Wl,-rpath,"$PWD/build" -lembergl_rattle -o build/test_rattle_ffi
./build/test_rattle_ffi

echo "ALL RATTLE_OPT CHECKS PASSED"
