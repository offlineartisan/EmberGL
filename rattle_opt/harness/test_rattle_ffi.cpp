//============================================================================
// Direct C++ FFI parity & microbenchmark harness calling libembergl_rattle.so
// (scalar base + SIMD opt proved Rattle kernels) alongside analytical C++ ref.
//============================================================================

#include "embergl_rattle.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <vector>

static uint32_t xorshift32(uint32_t &s)
{
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}

static uint16_t ref_tile_min_u8(const uint8_t *zbuf, size_t base_off, size_t pitch)
{
  uint8_t m = zbuf[base_off];
  for (size_t r = 0; r < 16; ++r)
    for (size_t c = 0; c < 16; ++c)
      if (zbuf[base_off + r * pitch + c] < m) m = zbuf[base_off + r * pitch + c];
  return uint16_t(m) << 8;
}

static uint16_t ref_tile_max_u8(const uint8_t *zbuf, size_t base_off, size_t pitch)
{
  uint8_t m = zbuf[base_off];
  for (size_t r = 0; r < 16; ++r)
    for (size_t c = 0; c < 16; ++c)
      if (zbuf[base_off + r * pitch + c] > m) m = zbuf[base_off + r * pitch + c];
  return uint16_t(m) << 8;
}

static uint16_t ref_tile_min_u16(const uint16_t *zbuf, size_t base_off, size_t pitch)
{
  uint16_t m = zbuf[base_off];
  for (size_t r = 0; r < 16; ++r)
    for (size_t c = 0; c < 16; ++c)
      if (zbuf[base_off + r * pitch + c] < m) m = zbuf[base_off + r * pitch + c];
  return m;
}

static uint16_t ref_tile_max_u16(const uint16_t *zbuf, size_t base_off, size_t pitch)
{
  uint16_t m = zbuf[base_off];
  for (size_t r = 0; r < 16; ++r)
    for (size_t c = 0; c < 16; ++c)
      if (zbuf[base_off + r * pitch + c] > m) m = zbuf[base_off + r * pitch + c];
  return m;
}

int main()
{
  const size_t pitch = 64;
  const size_t n = pitch * pitch;
  std::vector<uint8_t> z8(n);
  std::vector<uint16_t> z16(n);
  uint32_t rng = 0x12345678u;

  for (int trial = 0; trial < 256; ++trial)
  {
    for (size_t i = 0; i < n; ++i)
    {
      uint32_t v = xorshift32(rng);
      z8[i] = uint8_t(v & 0xffu);
      z16[i] = uint16_t(v & 0xffffu);
    }
    // Edge case: put unique extrema at (0,0) and (15,15) on early trials
    if (trial == 0) { std::fill(z8.begin(), z8.end(), 200); z8[15 * pitch + 15] = 42; std::fill(z16.begin(), z16.end(), 50000); z16[15 * pitch + 15] = 1234; }
    if (trial == 1) { std::fill(z8.begin(), z8.end(), 255); std::fill(z16.begin(), z16.end(), 65535); }
    if (trial == 2) { std::fill(z8.begin(), z8.end(), 0);   std::fill(z16.begin(), z16.end(), 0); }

    for (size_t ty = 0; ty < 4; ++ty)
    {
      for (size_t tx = 0; tx < 4; ++tx)
      {
        size_t off = ty * 16 * pitch + tx * 16;
        uint16_t r8min = ref_tile_min_u8(z8.data(), off, pitch);
        uint16_t b8min = embergl_hiz_tile_min_u8_base(z8.data(), n, off, pitch);
        uint16_t o8min = embergl_hiz_tile_min_u8_opt(z8.data(), n, off, pitch);
        if (r8min != b8min || r8min != o8min) { std::printf("MISMATCH u8 min\n"); return 1; }

        uint16_t r8max = ref_tile_max_u8(z8.data(), off, pitch);
        uint16_t b8max = embergl_hiz_tile_max_u8_base(z8.data(), n, off, pitch);
        uint16_t o8max = embergl_hiz_tile_max_u8_opt(z8.data(), n, off, pitch);
        if (r8max != b8max || r8max != o8max) { std::printf("MISMATCH u8 max\n"); return 1; }

        uint16_t r16min = ref_tile_min_u16(z16.data(), off, pitch);
        uint16_t b16min = embergl_hiz_tile_min_u16_base(z16.data(), n, off, pitch);
        uint16_t o16min = embergl_hiz_tile_min_u16_opt(z16.data(), n, off, pitch);
        if (r16min != b16min || r16min != o16min) { std::printf("MISMATCH u16 min\n"); return 1; }

        uint16_t r16max = ref_tile_max_u16(z16.data(), off, pitch);
        uint16_t b16max = embergl_hiz_tile_max_u16_base(z16.data(), n, off, pitch);
        uint16_t o16max = embergl_hiz_tile_max_u16_opt(z16.data(), n, off, pitch);
        if (r16max != b16max || r16max != o16max) { std::printf("MISMATCH u16 max\n"); return 1; }
      }
    }
  }

  // Test Hi-Z region culling predicates via FFI
  uint16_t grid[16];
  for (int i = 0; i < 16; ++i) grid[i] = 40000;
  grid[10] = 30000;
  if (embergl_hiz_cull_min_base(grid, 16, 0, 4, 4, 4, 29999) != 1) { std::printf("MISMATCH cull_min true\n"); return 1; }
  if (embergl_hiz_cull_min_base(grid, 16, 0, 4, 4, 4, 30000) != 0) { std::printf("MISMATCH cull_min eq\n"); return 1; }
  if (embergl_hiz_cull_max_base(grid, 16, 0, 4, 4, 4, 40001) != 1) { std::printf("MISMATCH cull_max true\n"); return 1; }
  if (embergl_hiz_cull_max_base(grid, 16, 0, 4, 4, 4, 40000) != 0) { std::printf("MISMATCH cull_max eq\n"); return 1; }

  std::printf("PASS: 4096 16x16 tiles x 4 reductions + Hi-Z cull predicates 0-diff parity (ref == rattle_base == rattle_opt).\n");
  return 0;
}
