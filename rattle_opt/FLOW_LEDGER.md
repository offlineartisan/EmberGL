# Flow Ledger — `EmberGL-org/EmberGL`

## 1. Upstream Policy & Provenance
- **Upstream:** `EmberGL-org/EmberGL` (base commit `6c19745`, branch `main`)
- **License:** MIT (`LICENSE`, `README.md:86`; all `src/*` headers carry `Copyright (c) 2022, Jarkko Lempiainen`). Permissive; `rattle-opt` MAY be published.
- **CLA / DCO / AI policy:** None present (`CONTRIBUTING.md`, `AGENTS.md`, `.github/` absent). No issue-first rule.
- **Open/recent PRs:** `[]` (0 PRs in repo history). Open issues #1–#8 are roadmap items; no overlap with Hi-Z bug fix.
- **Topic branch:** `fix/hiz-min-depth-init` (commit `da78ef3`, off `upstream/main`). Separate from any SIMD optimization per `BACKPORT.md` §3.

## 2. Three Hi-Z Initialization Bugs Found & Fixed (`src/egl_rasterizer.cpp`)
1. **Line 188 (`rasterizer::clear_depth`):** `mem_set(m_cfg.depth.hiz_data, ..., num_tile_buffer_pixels/rasterizer_hiz_tile_pixels)` omitted `sizeof(uint16_t)*` (unlike line 503), clearing only the first half of the `uint16_t` Hi-Z array. On zero-initialized static `rasterizer_memory`, `clear_depth(cleardepth_max)` left the bottom half of `depth_hiz_tile` at `0x0000`, falsely culling visible clusters in the bottom half of the first rendered tile. Fixed to `sizeof(uint16_t)*(num_tile_buffer_pixels/rasterizer_hiz_tile_pixels)`.
2. **Line 349 (`rasterizer::rasterize_tile`):** `uint16_t min_hiz=0;` kept `min(min_hiz, *hiz_buf) == 0`, making `min_hiz > cluster.hiz_maxz` always false and disabling min-Hi-Z occlusion culling (`rstate_depthfunc_greater` / `rstate_depthfunc_greater_equal`). Fixed to `uint16_t min_hiz=0xffff;`.
3. **Line 595 (`rasterizer::update_hiz<T>`):** `T tile_minz=0;` kept `min(tile_minz, ...) == 0` for `uint8_t`, `uint16_t`, and non-negative `float32_t` depth buffers, writing `0` into every Hi-Z tile in `hizmode_min`. Fixed to `T tile_minz=zbuf[0];`.

## 3. Red Reproducer on Unmodified Upstream (`6c19745`)
Running `tests/test_hiz.cpp` against unmodified `upstream/main`:
- Exit code `1`: **66 check(s) failed**:
  - `clear_depth(cleardepth_max)`: `hiz[8..15] == 0x0000` (expected `0xffff`) across `uint8`, `uint16`, `float32`; bottom-half visible cluster falsely culled (`tform_count=0`) with framebuffer mismatch vs `hiz_test=false`.
  - `clear_depth(cleardepth_min)`: `hiz[8..15] == 0xffff` (expected `0x0000`) across `uint8`, `uint16`, `float32`.
  - `min-Hi-Z` (`greater` & `greater_equal`, full/partial/non-uniform/mode-switch): every occluded cluster NOT culled (`tform_count=1`, expected `0`) across `uint8`, `uint16`, `float32`.

## 4. Proved Rattle Crates (`rattle_opt/`)
- **Targets:** `@rattle_dsp_proofs//dsp_core:dsp_core_test`, `//base:embergl_base_test`, `//opt:embergl_opt_test`, `//:embergl_bridge`, `//:libembergl_rattle.so`
- **Properties:** `#![targets("x86_64-linux")]`, `#![total]`, `proved = True`, **0 axioms**, **0 `unsafe`**, **0 duplicates** of `dsp_core` (`dup_scan.py --min 2`).
- **Kernels proved:**
  - `hiz_tile_min_u8_base` / `hiz_tile_max_u8_base` / `hiz_tile_min_u16_base` / `hiz_tile_max_u16_base`: exact 16x16 tile min/max (`tile_minz = zbuf[base_off]`), plus universal pixel-bound soundness (`∀ r c < 16`, `result <= z[r,c]` / `z[r,c] <= result`).
  - `hiz_cull_min_base` / `hiz_cull_max_base`: exact 2D Hi-Z region culling soundness (`min_hiz = 0xffff` -> returns `true` iff every tile in region `> cluster_maxz`; `max_hiz = 0` -> returns `true` iff every tile `< cluster_minz`).
  - `hiz_tile_min_u8_opt` / `hiz_tile_max_u8_opt` (`u8x16` via `dsp_core::load_u8x16`) & `hiz_tile_min_u16_opt` / `hiz_tile_max_u16_opt` (`u16x8`): bit-exact equal to scalar `base` specs via `dsp_core` `IntSimdLanes` lemmas (`min16_u8_fold`, `max16_u8_fold`, `min_pair_8_eq`, `max_pair_8_eq`, `min16_congr`, `max16_congr`, `list_eq_8`).
- **Codegen audit (`objdump -d bazel-bin/libembergl_rattle.so`):** `vpminub` / `vpmaxub` emitted; `0` `ud2` traps in hot loops.
- **Rattle planted-bug checks:**
  - Planting upstream bugs `tile_minz = 0` and `min_hiz = 0` in `base/src/lib.rt`: `bazel test //base/...` REFUSED (`FAILED TO BUILD`).
  - Changing `while r < 16` to `while r < 15` in `opt/src/lib.rt`: `bazel test //opt/...` REFUSED (`FAILED TO BUILD`).
- **Direct C++ FFI parity (`rattle_opt/harness/test_rattle_ffi.cpp`):** `PASS: 4096 16x16 tiles x 4 reductions + Hi-Z cull predicates 0-diff parity (ref == rattle_base == rattle_opt).`

## 5. Native Verification Matrix (`fix/hiz-min-depth-init`)
- **x86-64 Linux (AMD Ryzen 9 7900X3D, Linux 7.3.6):**
  - `g++ 16.2.1 -O2 -std=c++17 -Wall -Wextra`: **PASS**
  - `g++ 16.2.1 -O3 -std=c++17 -Wall -Wextra`: **PASS**
  - `clang++ 23.1.5 -O3 -std=c++17 -Wall -Wextra`: **PASS**
  - `g++ 16.2.1 -O1 -g -fsanitize=address,undefined`: **PASS** (0 findings in modified code; pre-existing upstream `mem_zero(NULL, 0)` in `src/egl_core.h:401`)
  - `clang++ 23.1.5 -O1 -g -fsanitize=address,undefined`: **PASS** (0 findings in modified code)
- **Native planted-bug checks (4/4 caught RED by `tests/test_hiz.cpp`):**
  - Revert line 188 (`sizeof(uint16_t)`): **CAUGHT RED**
  - Revert line 349 (`min_hiz=0`): **CAUGHT RED**
  - Revert line 595 (`tile_minz=0`): **CAUGHT RED**
  - Skip row reduction inside `update_hiz`: **CAUGHT RED**
- **Cross-architecture:**
  - `zig c++ -target aarch64-linux-musl -O3 -std=c++17` (default FP contraction) under `qemu-aarch64-static`: **PASS** (run)
  - `zig c++ -target aarch64-linux-musl -O3 -std=c++17 -ffp-contract=off` under `qemu-aarch64-static`: **PASS** (run)
  - `zig c++ -target arm-linux-musleabi -O3 -std=c++17 -c src/egl_rasterizer.cpp`: **OK** (compiled only)
- **Stack frame & code size (`g++ 16.2.1 -O3 -std=c++17`):**
  - `rasterizer::clear_depth`: `48 B` -> `48 B` (0 B change)
  - `rasterizer::rasterize_tile`: `416 B` dynamic -> `400 B` dynamic (`-16 B`)
  - Linked `size` (`bench_hiz`): `.text` `48816 B` -> `49744 B` (`+928 B`, because compiler previously dead-code-eliminated `hizmode_min` when `min_hiz=0` / `tile_minz=0` proved culling unreachable). `nm -u` diff: 0 new runtime helpers.

## 6. Pinned CPU-0 Interleaved Benchmarks (`taskset -c 0`, AMD Ryzen 9 7900X3D, Linux x86-64)
Workload: 256x256 RGBA8 framebuffer (`64x64` tiles, `graphics_device_mem`), 1 full-screen foreground occluder + 32 occluded quads behind it, 3 interleaved pairs x 30 rounds x 10 frames/round after 5 warmup rounds (median of 3 pair medians reported; identical framebuffer checksum `525c31b4fe800000` across all arms):

| Workload | Compiler & Flags | Upstream (`6c19745`) | Fixed (`da78ef3`) | Speedup | Hidden Cluster Transforms/Frame |
|---|---|---:|---:|---:|---:|
| `revZ_uint8_32occluded` (`greater_equal`) | `g++ 16.2.1 -O3 -std=c++17` | `15975.58 us` | `611.31 us` | **26.1x** | `512` -> `0` |
| `revZ_uint16_32occluded` (`greater_equal`) | `g++ 16.2.1 -O3 -std=c++17` | `13398.02 us` | `569.56 us` | **23.5x** | `512` -> `0` |
| `revZ_float32_32occluded` (`greater_equal`) | `g++ 16.2.1 -O3 -std=c++17` | `13986.32 us` | `538.63 us` | **26.0x** | `512` -> `0` |
| `stdZ_uint16_32occluded` (`less_equal`) | `g++ 16.2.1 -O3 -std=c++17` | `773.58 us` | `774.53 us` | `1.00x` | `0` -> `0` |
| `revZ_uint8_32occluded` (`greater_equal`) | `clang++ 23.1.5 -O3 -std=c++17` | `14472.64 us` | `557.16 us` | **26.0x** | `512` -> `0` |
| `revZ_uint16_32occluded` (`greater_equal`) | `clang++ 23.1.5 -O3 -std=c++17` | `13978.28 us` | `563.81 us` | **24.8x** | `512` -> `0` |
| `revZ_float32_32occluded` (`greater_equal`) | `clang++ 23.1.5 -O3 -std=c++17` | `11005.34 us` | `344.27 us` | **32.0x** | `512` -> `0` |

## 7. Cleanroom `dsp_core` Proof Candidates (MIT)
- `min4x4_eq_row16` / `max4x4_eq_row16` (4x4 tree reduction == sequential 16-element min/max fold) and `min16_pair_fn` / `max16_pair_fn` (16-lane pairwise min/max interchange) could be promoted to `proofs/dsp_core/lemmas/IntSimdLanes.antt` if another library needs 2D 16-wide tile reductions.
