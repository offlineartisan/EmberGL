/* SPDX-License-Identifier: MIT */
#ifndef EMBERGL_RATTLE_H
#define EMBERGL_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Preconditions for tile min/max reductions:
 * - zbuf_ptr != NULL
 * - 16 <= pitch <= 4096
 * - base_off + 15 * pitch + 16 <= zbuf_len
 */
uint16_t embergl_hiz_tile_min_u8_base(const uint8_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);
uint16_t embergl_hiz_tile_max_u8_base(const uint8_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);
uint16_t embergl_hiz_tile_min_u16_base(const uint16_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);
uint16_t embergl_hiz_tile_max_u16_base(const uint16_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);

uint16_t embergl_hiz_tile_min_u8_opt(const uint8_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);
uint16_t embergl_hiz_tile_max_u8_opt(const uint8_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);
uint16_t embergl_hiz_tile_min_u16_opt(const uint16_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);
uint16_t embergl_hiz_tile_max_u16_opt(const uint16_t *zbuf_ptr, size_t zbuf_len, size_t base_off, size_t pitch);

/*
 * Preconditions for Hi-Z region culling predicates:
 * - hiz_ptr != NULL
 * - 0 < width <= pitch <= 256, 0 < height <= 256
 * - base_off + height * pitch <= hiz_len
 * Returns 1 if cluster is occluded (culled), 0 otherwise.
 */
uint8_t embergl_hiz_cull_min_base(const uint16_t *hiz_ptr, size_t hiz_len, size_t base_off, size_t width, size_t height, size_t pitch, uint16_t cluster_maxz);
uint8_t embergl_hiz_cull_max_base(const uint16_t *hiz_ptr, size_t hiz_len, size_t base_off, size_t width, size_t height, size_t pitch, uint16_t cluster_minz);

#ifdef __cplusplus
}
#endif

#endif /* EMBERGL_RATTLE_H */
