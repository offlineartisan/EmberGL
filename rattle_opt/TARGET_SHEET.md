# Target Sheet — `EmberGL-org/EmberGL`

## 1. Repository & Upstream Policy

- **Upstream URL:** `https://github.com/EmberGL-org/EmberGL`
- **Base commit:** `6c19745` (`upstream/main`, v0.1.1)
- **Root license:** `MIT` ([`LICENSE`](../LICENSE), Copyright (c) 2022 Jarkko Lempiainen; also stated in `README.md:86`).
- **Per-file headers:** All files in `src/` carry the uniform EmberGL header (`Copyright (c) 2022, Jarkko Lempiainen / All rights reserved.`) under the repository MIT license. Zero copyleft files, zero GPL build flags. `rattle-opt` is permissive and MAY be published.
- **CLA / DCO / AI policy:** None detected (no `CONTRIBUTING.md`, no `AGENTS.md`, no `.github/` templates, no CLA/DCO bot).
- **PR base branch:** `main`
- **Line endings & style:** CRLF (`\r\n`) in `src/*.cpp` and `src/*.h`; 2-space indent; Allman braces; tight `=` without spaces (`x=0;`), `if(...)` without space after `if`, trailing underscore on parameters (`cfg_`), `m_` prefix on members. Preserve CRLF and surrounding formatting strictly.
- **Work in flight:** `gh pr list --repo EmberGL-org/EmberGL --state all` returns `[]` (0 open/closed PRs). Open issues #1–#8 are roadmap items (#4 "Support to control HiZ update frequency", #6 "Refined cluster occlusion & tile culling with PTV"); none conflict with fixing Hi-Z initialization bugs.

## 2. Intended Execution Environments & Build Matrix

| Target / Preset | Hot-Path Backend | Compiler / Arch | Default FP Contraction | Stack Constraints | Verification Method |
|---|---|---|---|---|---|
| x86-64 Linux desktop (GCC) | Portable C++17 `src/egl_rasterizer.cpp` | `g++ 16.2.1` (`-O3 -std=c++17`) | Off for integer, standard IEEE for float | Standard desktop stack | **Run** (native + ASan/UBSan + pinned CPU-0 benchmark) |
| x86-64 Linux desktop (Clang) | Portable C++17 `src/egl_rasterizer.cpp` | `clang++ 23.1.5` (`-O3 -std=c++17`) | Default | Standard desktop stack | **Run** (native + ASan/UBSan) |
| ARM64 Linux (cross) | Portable C++17 `src/egl_rasterizer.cpp` | `zig c++ -target aarch64-linux-musl -O3` | Default & `-ffp-contract=off` | Standard Linux stack | **Run** (`qemu-aarch64-static`) |
| 32-bit ARM Cortex-M / Teensy (MCU) | Portable C++17 `src/egl_rasterizer.cpp` | `zig c++ -target arm-linux-musleabi -O3` / `thumb` | N/A (integer) | Tight MCU SRAM (KB-scale) | **Run** (`qemu-arm-static`) / **Compiled only** (embedded) |
| Arduino / MSVC desktop | Portable C++17 | Arduino GCC / MSVC | Platform default | MCU SRAM / desktop | Not tested natively (portable standard C++ only) |

## 3. Configuration Options

| Option | Default | Effect on output | Effect on speed / memory | Upstream tests that build it |
|---|---|---|---|---|
| `EGL_BUILDOP_RASTERIZER_HIZ` (`src/egl_rasterizer_config.h:21`) | `1` | Enables Hi-Z buffer updates & cluster occlusion culling | Faster occluded cluster rejection; adds `uint16_t` per 16x16 pixels | Default in all core examples except `08_TightMem` |
| `Cfg::depth_hiz` (`src/egl_rasterizer.h:77`) | `true` | Allocates `depth_hiz_tile` and passes non-null `hiz_buf_` | Enables Hi-Z | Default (`02_RotoMonkey`, `03_MultiDispatch`, etc.) |
| `Cfg::depth_format` (`src/egl_rasterizer.h:76`) | `depthfmt_uint16` | Selects `uint8_t`, `uint16_t`, or `float32_t` depth buffer | 1, 2, or 4 bytes/pixel | `depthfmt_uint8`, `depthfmt_uint16`, `depthfmt_float32` |
| `PSC::depth_func` (`src/egl_rasterizer_psc.h:83`) | `rstate_depthfunc_less_equal` | Selects `hizmode_max` (`less`/`less_equal`), `hizmode_min` (`greater`/`greater_equal`), `hizmode_any` (`equal`/`not_equal`) | Switches Hi-Z comparison and reduction mode | Tested for both `less_equal` (`hizmode_max`) and `greater_equal` (`hizmode_min`) |
| `EGL_DEBUG` / `EGL_RELEASE` / `EGL_RETAIL` (`src/egl_core.h:35-37`) | `EGL_DEBUG` | Controls asserts/logging | Smaller/faster in `EGL_RETAIL` | Default (`EGL_DEBUG`); also check `EGL_RETAIL` |

## 4. Shipped-Build Impact Truth Table

Every desktop and MCU build with `EGL_BUILDOP_RASTERIZER_HIZ == 1` (default) and `Cfg::depth_hiz == true` (default) executes `src/egl_rasterizer.cpp`:
- `rasterizer::clear_depth()` (`src/egl_rasterizer.cpp:188`) — called during initialization in every depth-enabled example (`s_gfx_device.clear_depth(cleardepth_max)` or `cleardepth_min`).
- `rasterizer::rasterize_tile()` (`src/egl_rasterizer.cpp:349`) — called from `rasterizer::commit() -> rasterizer_callback_base::rasterize_tiles() -> rasterizer::rasterize_tile()`.
- `rasterizer::update_hiz<T>()` (`src/egl_rasterizer.cpp:595`) — called from `rasterizer::rasterize_tile()` lines 294, 296, 298 for `uint8_t`, `uint16_t`, and `float32_t` depth buffers.

## 5. Defects Identified & Numerical Contract (`Regime A`)

Three unambiguous Hi-Z initialization bugs in `src/egl_rasterizer.cpp`:
1. **`rasterizer::clear_depth()` line 188:** `mem_set(m_cfg.depth.hiz_data, ..., num_tile_buffer_pixels/rasterizer_hiz_tile_pixels)` omits `sizeof(uint16_t)*` (unlike line 503 which includes `sizeof(uint16_t)*`), clearing only the first half of the `uint16_t` Hi-Z buffer. On a zero-initialized static `rasterizer_memory` cleared with `cleardepth_max`, the bottom half of `depth_hiz_tile` stays `0x0000`, causing visible clusters in the bottom half of the first rendered tile to be falsely culled.
2. **`rasterizer::rasterize_tile()` line 349:** `uint16_t min_hiz=0;` causes `min(min_hiz, *hiz_buf)` over unsigned `uint16_t` values to always equal `0`, making `min_hiz > cluster.hiz_maxz` always false and completely disabling min-Hi-Z occlusion culling (`rstate_depthfunc_greater` / `rstate_depthfunc_greater_equal`). Should be `uint16_t min_hiz=0xffff;`.
3. **`rasterizer::update_hiz<T>()` line 595:** `T tile_minz=0;` causes `min(tile_minz, ...)` to always equal `0` for `uint8_t`, `uint16_t`, and non-negative `float32_t` depth buffers, so `update_hiz` in `hizmode_min` always writes `0` instead of the tile minimum depth. Should be `T tile_minz=zbuf[0];`.

**Contract (Regime A — exact integer / IEEE min/max):**
- For any 16x16 depth tile `z[0..16][0..16]`:
  - `hizmode_max`: `tile_maxz == max_{r,c} z[r][c]`
  - `hizmode_min`: `tile_minz == min_{r,c} z[r][c]`
- For any non-empty Hi-Z region `H[0..w][0..h]` (`uint16_t`):
  - `hizmode_max`: `max_hiz == max_{x,y} H[x][y]`, culls iff `max_hiz < cluster.hiz_minz`
  - `hizmode_min`: `min_hiz == min_{x,y} H[x][y]`, culls iff `min_hiz > cluster.hiz_maxz`
- **Two references:**
  - **Independent reference:** Framebuffer output rendered with `PSC::hiz_test = false` (per-pixel depth test only, exact ground truth) and exact analytical `min`/`max` over the depth tile.
  - **Previous implementation (upstream):** Has wrong framebuffer pixels on Bug 1 (bottom half of first tile falsely culled) and zero min-Hi-Z occlusion culling on Bugs 2 & 3.

## 6. Stack Frame Budget

Baseline `g++ -O3 -std=c++17 -fstack-usage -c src/egl_rasterizer.cpp`:
- `rasterizer::clear_depth`: `48` bytes static
- `rasterizer::rasterize_tile`: `416` bytes dynamic (due to `EGL_STACK_MALLOC` for PSO state)
- `rasterizer::commit`: `96` bytes static
- Hard ceiling: zero increase in stack frame size for all modified functions.

## 7. Role of Rattle on Each Target

- **x86-64 Linux (`rattle_opt/`):** Proved `#![total]`, 0-axiom Rattle kernels (`//base`, `//opt`, `libembergl_rattle.so`) proving the exact 16x16 `u8` and `u16` tile min/max reductions, SIMD equivalence (`u8x16`/`u16x8` == scalar), and Hi-Z region culling soundness (including exact equivalence with `tile[0]` / `0xffff` initialization).
- **All shipped targets (desktop C++ & MCU):** Clean, minimal 3-line native C++ bug fix in `src/egl_rasterizer.cpp` plus standalone regression test `tests/test_hiz.cpp` (zero Rattle coupling).
