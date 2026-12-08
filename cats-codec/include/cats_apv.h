/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * APV (RFC 9924, Feb 2026), primary-frame encoder, raw AU stream Appendix A.
 * 7 profiles at 10/12 bits, planar uint16_t; no external dependencies.
 * Quantization index is the transmitted tile_qp (0..51+6*(depth-8)).
 * Optional RFC frame colour description, per-component quantization matrix,
 * per-tile/component quantizer offsets and frame-header tile size index.
 * Optional adaptive tile/component QP allocation, AU information, metadata and
 * exact raw AU byte count using normative filler.
 * Optional block-level rate-distortion coefficient optimization (v1456).
 * Bounded raw primary-frame decoding, all seven profiles (v1456).
 * All 25 permitted profile/chroma/depth tuples, including 11-bit (v1457).
 * Native APV ISO BMFF/MP4 mux, demux, direct encode (v1458).
 * Variable-rate native encode and exact MP4 media timing (v1459).
 * Incremental native rate encoder, bounded saved-byte budget and fMP4 (v1460).
 * Returns 0, -1 invalid, -2 allocation/size, -3 cannot meet frame budget.
 * Outputs untouched on failure, free() output on success.
 *
 * Basic usage:
 *	#include "cats_apv.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_apv_encode_format_rdo()
 *	//   cats_apv_encode_rdo()
 *	//   cats_apv_encode_advanced()
 *	//   cats_apv_encode_ex()
 *	//   cats_apv_encode()
 *	//   cats_apv_decode_primary_au()
 */
#ifndef CATS_APV_H
#define CATS_APV_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  unsigned width, height, profile, qp, fps_num, fps_den;
  unsigned tile_width_mbs, tile_height_mbs; /* 0: 32x16 MB grid */
  size_t max_frame_bytes; /* 0: no application limit, includes 4-byte AU size */
} cats_apv_config;
/* Optional settings for cats_apv_encode_ex. Zero-init for legacy defaults.
 * Matrices are component-major, raster 8x8 frequency order (1..255).
 * Tile offsets are signed, tile-raster-major then component-major; add to
 * the base QP and component offset and clip to the legal tile_qp range.
 * The same settings apply to every frame; metadata describes input samples. */
typedef struct {
  unsigned color_present, primaries, transfer, matrix, full_range, tile_size_table;
  const uint8_t *quant_matrices;
  size_t quant_matrix_bytes;
  int qp_offset[4];
  const int8_t *tile_qp_offsets;
  size_t tile_qp_count;
} cats_apv_options;
/* Static metadata carried in the primary frame group (group_id=1).
 * Payloads are RFC 9924 section 8 wire bytes, not host-endian structs.
 * Supported types: T.35 (4), MDCV (5), CLL (6), filler (10), UUID (170). */
typedef struct {
  unsigned type;
  const uint8_t *data;
  size_t size;
} cats_apv_metadata;
/* Optional advanced encoder settings. Zero-init preserves encode_ex bytes.
 * Adaptive radius 1..12 enables measured per-tile/component QP allocation;
 * requires a nonzero max_frame_bytes or fixed_au_bytes. Fixed size includes
 * the raw 4-byte length, AU signature, all PBUs and filler. */
typedef struct {
  unsigned adaptive_qp_radius, au_info;
  size_t fixed_au_bytes;
  const cats_apv_metadata *metadata;
  size_t metadata_count;
} cats_apv_advanced_options;
typedef struct {
  size_t frames, bytes, tiles, nonzero_ac;
  unsigned max_qp, level_idc, band_idc;
} cats_apv_stats;
typedef struct {
  unsigned depth, chroma, components, tw, th, nx, ny;
  size_t samples;
} cats_apv__info;
static inline unsigned cats_apv__min(unsigned a, unsigned b)
{
  return a < b ? a : b;
}
/* RFC 9924 section 9.3: profiles set allowable depth/chroma ranges, not
 * just the largest nominal format. The legacy API still uses that maximum. */
static inline int cats_apv_format_valid(unsigned profile, unsigned chroma, unsigned depth)
{
  unsigned max_chroma, max_depth;
  switch (profile) {
  case 33:
    max_chroma = 2;
    max_depth = 10;
    break;
  case 44:
    max_chroma = 2;
    max_depth = 12;
    break;
  case 55:
    max_chroma = 3;
    max_depth = 10;
    break;
  case 66:
    max_chroma = 3;
    max_depth = 12;
    break;
  case 77:
    max_chroma = 4;
    max_depth = 10;
    break;
  case 88:
    max_chroma = 4;
    max_depth = 12;
    break;
  case 99:
    return chroma == 0 && depth == 10;
  default:
    return 0;
  }
  return chroma >= 2 && chroma <= max_chroma && depth >= 10 && depth <= max_depth;
}
/* Smallest profile supporting the requested primary picture format, or 0.
 * 11-bit input uses the corresponding 12-bit profile without expanding samples. */
static inline unsigned cats_apv_min_profile(unsigned chroma, unsigned depth)
{
  static const unsigned profiles[] = {33, 44, 55, 66, 77, 88, 99};
  for (unsigned i = 0; i < sizeof(profiles) / sizeof(profiles[0]); i++)if (cats_apv_format_valid(profiles[i], chroma, depth))return profiles[i];
  return 0;
}
static inline int cats_apv__layout_format(const cats_apv_config *c, cats_apv__info *a, unsigned chroma, unsigned depth)
{
  size_t pixels;
  if (!c || !a || !c->width || !c->height || c->width > 8192 || c->height > 8192 ||
      !c->fps_num || !c->fps_den || c->fps_num > 1000000u || c->fps_den > 1000000u ||
      (uint64_t)c->fps_num > 240ull * c->fps_den || c->fps_num < 4ull * c->fps_den ||
      !cats_apv_format_valid(c->profile, chroma, depth))return 0;
  a->depth = depth;
  a->chroma = chroma;
  a->components = chroma == 0 ? 1 : chroma == 4 ? 4 : 3;
  if ((chroma == 2 && (c->width & 1)) || c->qp > 51 + 6 * (depth - 8))return 0;
  a->tw = c->tile_width_mbs ? c->tile_width_mbs : 32;
  a->th = c->tile_height_mbs ? c->tile_height_mbs : 16;
  if (a->tw < 16 || a->th < 8||a->tw>1048575||a->th > 1048575)return 0;
  a->nx = ((c->width + 15) / 16 + a->tw - 1) / a->tw;
  a->ny = ((c->height + 15) / 16 + a->th - 1) / a->th;
  if (a->nx > 20 || a->ny > 20)return 0;
  pixels = (size_t)c->width * c->height;
  a->samples = pixels * (chroma == 2 ? 2 : a->components);
  return 1;
}
static inline int cats_apv__default_format(unsigned profile, unsigned *chroma, unsigned *depth)
{
  switch (profile) {
  case 33:
    *chroma = 2;
    *depth = 10;
    break;
  case 44:
    *chroma = 2;
    *depth = 12;
    break;
  case 55:
    *chroma = 3;
    *depth = 10;
    break;
  case 66:
    *chroma = 3;
    *depth = 12;
    break;
  case 77:
    *chroma = 4;
    *depth = 10;
    break;
  case 88:
    *chroma = 4;
    *depth = 12;
    break;
  case 99:
    *chroma = 0;
    *depth = 10;
    break;
  default:
    return 0;
  }
  return 1;
}
static inline int cats_apv__layout(const cats_apv_config *c, cats_apv__info *a)
{
  unsigned chroma, depth;
  return c && cats_apv__default_format(c->profile, &chroma, &depth) && cats_apv__layout_format(c, a, chroma, depth);
}
/* Validates active components only. Unknown H.273 codes are not guessed. */
static inline int cats_apv__options_valid(const cats_apv_options *o, const cats_apv__info *a)
{
  if (!o)return 1;
  if (o->color_present > 1 || o->full_range > 1 || o->tile_size_table > 1)return 0;
  if (o->color_present) {
    if (!(o->primaries == 1 || o->primaries == 2 || (o->primaries >= 4 && o->primaries <= 12) || o->primaries == 22) ||
        !(o->transfer == 1 || o->transfer == 2 || (o->transfer >= 4 && o->transfer <= 18)) ||
        !(o->matrix <= 2 || (o->matrix >= 4 && o->matrix <= 14))||(!o->matrix&&a->chroma != 3 && a->chroma != 4))return 0;
  }
  if (o->quant_matrices) {
    if (o->quant_matrix_bytes != 64u * a->components)return 0;
    for (size_t i = 0; i < o->quant_matrix_bytes; i++)if (!o->quant_matrices[i])return 0;
  } else if (o->quant_matrix_bytes)return 0;
  for (unsigned k = 0; k < a->components; k++)if (o->qp_offset[k] < -75||o->qp_offset[k] > 75)return 0;
  if (o->tile_qp_offsets) {
    if (o->tile_qp_count != (size_t)a->nx * a->ny * a->components)return 0;
    for (size_t i = 0; i < o->tile_qp_count; i++)if (o->tile_qp_offsets[i] < -75||o->tile_qp_offsets[i] > 75)return 0;
  } else if (o->tile_qp_count)return 0;
  return 1;
}
static inline int cats_apv_options_valid(const cats_apv_config *c, const cats_apv_options *o)
{
  cats_apv__info a;
  return cats_apv__layout(c, &a) && cats_apv__options_valid(o, &a);
}
static inline int cats_apv_format_options_valid(const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o)
{
  cats_apv__info a;
  return cats_apv__layout_format(c, &a, chroma, depth) && cats_apv__options_valid(o, &a);
}
static inline unsigned cats_apv__component_qp(const cats_apv_options *o, const cats_apv__info *a, unsigned qp, unsigned tile, unsigned k)
{
  int q = (int)qp, hi = 51 + 6 * ((int)a->depth - 8);
  if (o) {
    q += o->qp_offset[k];
    if (o->tile_qp_offsets)q += o->tile_qp_offsets[(size_t)tile * a->components + k];
  }
  return (unsigned)(q < 0 ? 0 : q > hi ? hi : q);
}
static inline size_t cats_apv_frame_samples(const cats_apv_config *c)
{
  cats_apv__info a;
  return cats_apv__layout(c, &a) ? a.samples : 0;
}
static inline size_t cats_apv_format_frame_samples(const cats_apv_config *c, unsigned chroma, unsigned depth)
{
  cats_apv__info a;
  return cats_apv__layout_format(c, &a, chroma, depth) ? a.samples : 0;
}
typedef struct {
  uint8_t *p;
  size_t bits, cap;
  int bad;
} cats_apv__buf;
static inline void cats_apv__put(cats_apv__buf *b, unsigned n, uint32_t v)
{
  size_t need, cap;
  uint8_t *p;
  if (b->bad)return;
  if (n > 32 || b->bits > SIZE_MAX - n) {
    b->bad = 1;
    return;
  }
  /* Counting-only writer: identical syntax, no allocation or byte access. */
  if (!b->p && b->cap == SIZE_MAX) {
    b->bits += n;
    return;
  }
  need = (b->bits + n) / 8 + ((b->bits + n) % 8 != 0);
  if (need > b->cap) {
    cap = b->cap ? b->cap : 1024;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        b->bad = 1;
        return;
      }
      cap *= 2;
    }
    p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  while (n) {
    unsigned used = (unsigned)(b->bits & 7), take = cats_apv__min(n, 8 - used), shift = 8 - used - take;
    unsigned old = used ? b->p[b->bits / 8] : 0;
    unsigned mask = ((1u << take) -1u) << shift;
    b->p[b->bits / 8] = (uint8_t)((old & ~mask) | (((v >> (n - take)) << shift)&mask));
    b->bits += take;
    n -= take;
  }
}
/* Byte-aligned growth for AU assembly. No implicit unbounded bit loops. */
static inline int cats_apv__grow(cats_apv__buf *b, size_t add)
{
  size_t at = b->bits / 8, need, cap;
  uint8_t *p;
  if (b->bad || (b->bits & 7) || add > (SIZE_MAX - b->bits) / 8) {
    b->bad = 1;
    return 0;
  }
  need = at + add;
  if (need <= b->cap)return 1;
  cap = b->cap ? b->cap : 1024;
  while (cap < need) {
    if (cap > SIZE_MAX / 2) {
      b->bad = 1;
      return 0;
    }
    cap *= 2;
  }
  p = (uint8_t*)realloc(b->p, cap);
  if (!p) {
    b->bad = 1;
    return 0;
  }
  b->p = p;
  b->cap = cap;
  return 1;
}
static inline void cats_apv__bytes(cats_apv__buf *b, const uint8_t *p, size_t n)
{
  if (n && cats_apv__grow(b, n)) {
    memcpy(b->p + b->bits / 8, p, n);
    b->bits += n * 8;
  }
}
static inline void cats_apv__align(cats_apv__buf *b)
{
  cats_apv__put(b, (unsigned)((8 - b->bits % 8) % 8), 0);
}
static inline void cats_apv__patch(cats_apv__buf *b, size_t at, size_t value)
{
  if (b->bad)return;
  if (value >= UINT32_MAX || at > b->bits / 8 || b->bits / 8 - at < 4) {
    b->bad = 1;
    return;
  }
  for (unsigned i = 0; i < 4; i++)b->p[at + i] = (uint8_t)(value >> (24 - 8 * i));
}
/* Tile sizes in the frame header are not necessarily byte-aligned. Patch
 * only the reserved 32 bits, without touching adjacent syntax fields. */
static inline void cats_apv__patch_bits32(cats_apv__buf *b, size_t at, size_t value)
{
  if (b->bad)return;
  if (value >= UINT32_MAX || at > b->bits || b->bits - at < 32) {
    b->bad = 1;
    return;
  }
  for (unsigned i = 0; i < 32; i++) {
    size_t pos = at + i;
    unsigned mask = 1u << (7 - (pos & 7));
    b->p[pos / 8] = (uint8_t)((b->p[pos / 8] & ~mask) | (((value >> (31 - i)) & 1u) ? mask : 0));
  }
}
/* RFC 9924 section 7: two short Rice prefixes, then exponential extension. */
static inline void cats_apv__vlc(cats_apv__buf *b, unsigned v, unsigned k)
{
  unsigned unit = 1u << k;
  if (v < unit)cats_apv__put(b, 1, 1);
  else if (v < 2 * unit) {
    cats_apv__put(b, 2, 0);
    v -= unit;
  } else {
    cats_apv__put(b, 2, 1);
    v -= 2 * unit;
    while (v >= (1u << k)) {
      v -= 1u << k;
      cats_apv__put(b, 1, 0);
      k++;
    }
    cats_apv__put(b, 1, 1);
  }
  cats_apv__put(b, k, v);
}
static const int8_t cats_apv__mat[8][8] = {
  {64, 64, 64, 64, 64, 64, 64, 64}, {89, 75, 50, 18, -18, -50, -75, -89},
  {84, 35, -35, -84, -84, -35, 35, 84}, {75, -18, -89, -50, 50, 89, 18, -75},
  {64, -64, -64, 64, 64, -64, -64, 64}, {50, -89, 18, 75, -75, -18, 89, -50},
  {35, -84, 84, -35, -35, 84, -84, 35}, {18, -50, 75, -89, 89, -75, 50, -18}
};
static const uint8_t cats_apv__scan[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static inline void cats_apv__block(const uint16_t *src, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned depth, unsigned qp, const uint8_t *matrix, int *q)
{
  static const unsigned scale[6] = {40, 45, 51, 57, 64, 71};
  int32_t tmp[64];
  int64_t step = (int64_t)32 * scale[qp % 6] * (1u << (qp / 6));
  /* Forward integer DCT, centered input. Frequency rows of the RFC matrix;
   * the decoder's inverse uses its transpose. Scaling cancels depth in quantization. */
  for (unsigned y = 0; y < 8; y++)for (unsigned u = 0; u < 8; u++) {
      int32_t s = 0;
      for (unsigned x = 0; x < 8; x++)s += ((int)src[(size_t)cats_apv__min(by + y, h - 1) * w + cats_apv__min(bx + x, w - 1)] - (1 << (depth - 1))) * cats_apv__mat[u][x];
      tmp[y * 8 + u] = s;
    }
  for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
      int64_t s = 0;
      for (unsigned y = 0; y < 8; y++)s += (int64_t)tmp[y * 8 + u] * cats_apv__mat[v][y];
      int64_t denom = step * (matrix ? matrix[v * 8 + u] : 16u);
      int64_t z = s < 0 ? -((-s + denom / 2) / denom) : (s + denom / 2) / denom;
      q[v * 8 + u] = (int)(z < -32768 ? -32768 : z > 32767 ? 32767 : z);
    }
}
static inline void cats_apv__coeffs(cats_apv__buf *b, const int *q, int *dc, unsigned *prev_diff, unsigned *first, size_t *ac)
{
  int diff = q[0] - *dc;
  unsigned d = (unsigned)(diff < 0 ? -diff : diff), pos = 1, runprev = 0, levelprev = *first, have = 0;
  cats_apv__vlc(b, d, cats_apv__min(5, *prev_diff >> 1));
  if (d)cats_apv__put(b, 1, diff < 0);
  *dc = q[0];
  *prev_diff = d;
  while (pos < 64) {
    unsigned run = 0;
    while (pos + run < 64 && !q[cats_apv__scan[pos + run]])run++;
    cats_apv__vlc(b, run, cats_apv__min(2, runprev >> 2));
    runprev = run;
    pos += run;
    if (pos < 64) {
      int v = q[cats_apv__scan[pos++]];
      unsigned m = (unsigned)(v < 0 ? -v : v);
      cats_apv__vlc(b, m - 1, cats_apv__min(4, levelprev >> 2));
      cats_apv__put(b, 1, v < 0);
      levelprev = m;
      if (!have) {
        *first = m;
        have = 1;
      }
      (*ac)++;
    }
  }
}
/* RFC 9924 Table 4. One table for automatic and explicit constraints. */
static inline int cats_apv__level_limits(unsigned level, unsigned band, uint64_t *luma, uint64_t *bits)
{
  static const uint64_t samples[] = {3041280, 6082560, 15667200, 31334400, 66846720, 133693440, 265420800, 530841600, 1061683200, 2123366400, 4777574400ull, 8493465600ull, 16986931200ull, 33973862400ull};
  static const unsigned rate[][4] = {{8, 11, 15, 23}, {16, 21, 30, 45}, {39, 54, 76, 114}, {78, 108, 152, 227}, {114, 159, 222, 333}, {227, 317, 444, 666}, {455, 637, 892, 1338}, {910, 1274, 1784, 2675}, {1820, 2548, 3567, 5350}, {3639, 5095, 7133, 10699}, {7278, 10189, 14265, 21397}, {14556, 20378, 28529, 42793}, {29111, 40756, 57058, 85586}, {58222, 81511, 114115, 171172}};
  unsigned i;
  if (level < 30 || level > 213 || (level % 30 != 0 && level % 30 != 3) || band > 3)return 0;
  i = 2 * (level / 30 - 1) + (level % 30 != 0);
  *luma = samples[i];
  *bits = (uint64_t)rate[i][band] * 1000000u;
  return 1;
}
static inline int cats_apv__level(const cats_apv_config *c, size_t bytes, unsigned *level, unsigned *band)
{
  for (unsigned i = 0; i < 14; i++)for (unsigned j = 0; j < 4; j++) {
      uint64_t luma = 0, limit = 0, lhs;
      unsigned lv = 30u * (i / 2 + 1) +3u * (i % 2);
      if (!cats_apv__level_limits(lv, j, &luma, &limit))return 0;
      if ((uint64_t)c->width * c->height * c->fps_num > luma * c->fps_den)break;
      /* bytes bounded by UINT32_MAX and fps_num <= 1000000 in encoder. */
      lhs = (uint64_t)bytes * 8 * c->fps_num;
      if (lhs / c->fps_den < limit || (lhs / c->fps_den == limit && lhs % c->fps_den == 0)) {
        *level = lv;
        *band = j;
        return 1;
      }
    }
  return 0;
}
/* Reconstruction model uses frequency-row transform matrix, transposed for
 * inverse, matching the existing independent APV model. Rounded shifts use
 * division so C99/C++11 do not rely on negative signed right shifts. */
static inline int64_t cats_apv__rshift(int64_t v, unsigned n)
{
  int64_t d = (int64_t)1 << n;
  v += d / 2;
  return v >= 0 ? v / d : -((-v + d - 1) / d);
}
/* Shared scalar reconstruction used by the encoder's RD metric and the
 * bounded primary-frame decoder. The frequency-row matrix is transposed
 * for inverse, consistent with the OpenAPV scalar inverse implementation. */
static inline void cats_apv__reconstruct(unsigned depth, unsigned qp, const uint8_t *matrix, const int *q, uint16_t *dst)
{
  static const unsigned scale[6] = {40, 45, 51, 57, 64, 71};
  int32_t d[64], t[64];
  int peak = (1 << depth) -1;
  int64_t step = (int64_t)scale[qp % 6] * (1u << (qp / 6));
  for (unsigned k = 0; k < 64; k++) {
    int64_t v = cats_apv__rshift((int64_t)q[k] * step * (matrix ? matrix[k] : 16u), depth - 2);
    d[k] = (int32_t)(v < -32768 ? -32768 : v > 32767 ? 32767 : v);
  }
  for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
      int64_t v = 0;
      for (unsigned k = 0; k < 8; k++)v += (int64_t)cats_apv__mat[k][y] * d[k * 8 + x];
      t[y * 8 + x] = (int32_t)cats_apv__rshift(v, 7);
    }
  for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
      int64_t v = 0;
      for (unsigned k = 0; k < 8; k++)v += (int64_t)t[y * 8 + k] * cats_apv__mat[k][x];
      v = cats_apv__rshift(v, 20 - depth) + (1 << (depth - 1));
      dst[y * 8 + x] = (uint16_t)(v < 0 ? 0 : v > peak ? peak : v);
    }
}
static inline uint64_t cats_apv__block_error(const uint16_t *src, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned depth, unsigned qp, const uint8_t *matrix, const int *q)
{
  uint16_t block[64];
  uint64_t err = 0;
  cats_apv__reconstruct(depth, qp, matrix, q, block);
  /* Only visible samples affect the quality objective, not replicated padding. */
  for (unsigned y = 0; y < 8 && by + y < h; y++)for (unsigned x = 0; x < 8 && bx + x < w; x++) {
      int e = (int)block[y * 8 + x] - (int)src[(size_t)(by + y) * w + bx + x];
      err += (uint64_t)((int64_t)e * e);
    }
  return err;
}
/* Exact coded bit count using the production VLC writer and copies of all
 * incoming contexts. No mutation of the real bitstream or predictors. */
static inline size_t cats_apv__block_bits(const int *q, int dc, unsigned pd, unsigned first)
{
  cats_apv__buf count = {NULL, 0, SIZE_MAX, 0};
  size_t ac = 0;
  cats_apv__coeffs(&count, q, &dc, &pd, &first, &ac);
  return count.bits;
}
/* Local modeled SSE + lambda * VLC bits. Baseline is always retained as
 * a candidate. The search is causal: subsequent block contexts may change.
 * Lambda is in sample-domain squared error per bit, with a QP-dependent
 * flat-matrix quantization step. Integer arithmetic is deterministic. */
static inline void cats_apv__rdo_try(const uint16_t *src, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned depth, unsigned qp, const uint8_t *matrix, const int *candidate, int *best, int dc, unsigned pd, unsigned first, uint64_t lambda, uint64_t *best_cost, uint64_t *best_err, size_t *best_bits)
{
  size_t bits = cats_apv__block_bits(candidate, dc, pd, first);
  uint64_t err = cats_apv__block_error(src, w, h, bx, by, depth, qp, matrix, candidate), cost = err + lambda * bits;
  if (cost < *best_cost || (cost == *best_cost && (err < *best_err || (err == *best_err && bits < *best_bits)))) {
    memcpy(best, candidate, 64 * sizeof(*best));
    *best_cost = cost;
    *best_err = err;
    *best_bits = bits;
  }
}
static inline uint64_t cats_apv__rdo_block(const uint16_t *src, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned depth, unsigned qp, const uint8_t *matrix, int *q, int dc, unsigned pd, unsigned first, unsigned strength)
{
  static const unsigned scale[6] = {40, 45, 51, 57, 64, 71};
  int base[64], cand[64];
  size_t bits;
  uint64_t err, cost;
  uint64_t step = (uint64_t)scale[qp % 6] * (1u << (qp / 6));
  uint64_t lambda = (step * step * strength + 131072u) / 262144u;
  memcpy(base, q, sizeof(base));
  bits = cats_apv__block_bits(q, dc, pd, first);
  err = cats_apv__block_error(src, w, h, bx, by, depth, qp, matrix, q);
  cost = err + lambda * bits;
  /* Structured candidates: suppress weak AC, suppress weak high-frequency AC,
   * shrink small AC magnitudes, and truncate the last two nonzero scan terms. */
  for (unsigned mode = 0; mode < 5; mode++) {
    unsigned removed = 0;
    memcpy(cand, base, sizeof(cand));
    if (mode == 4) {
      for (unsigned i = 64; i > 1 && removed < 2;) {
        unsigned k = cats_apv__scan[--i];
        if (cand[k]) {
          cand[k] = 0;
          removed++;
        }
      }
    } else for (unsigned i = 1; i < 64; i++) {
        unsigned k = cats_apv__scan[i];
        int v = cand[k], m = v < 0 ? -v : v;
        if ((mode == 0 && m == 1) || (mode == 1 && m <= 2) || (mode == 2 && i >= 20 && m <= 2))cand[k] = 0;
        else if (mode == 3 && m <= 3 && m)cand[k] += v < 0 ? 1 : -1;
      }
    if (memcmp(cand, base, sizeof(cand)))cats_apv__rdo_try(src, w, h, bx, by, depth, qp, matrix, cand, q, dc, pd, first, lambda, &cost, &err, &bits);
  }
  /* Fine search on the DC predictor and the last few nonzero coefficients.
   * A single-coordinate move can improve rounded reconstruction as well as rate. */
  for (unsigned i = 0; i < 2; i++) {
    memcpy(cand, q, sizeof(cand));
    int delta = i ? 1 : -1;
    if ((delta < 0 && cand[0] > -32768) || (delta > 0 && cand[0] < 32767)) {
      cand[0] += delta;
      cats_apv__rdo_try(src, w, h, bx, by, depth, qp, matrix, cand, q, dc, pd, first, lambda, &cost, &err, &bits);
    }
  }
  for (unsigned i = 64, checked = 0; i > 1 && checked < 2;) {
    unsigned k = cats_apv__scan[--i];
    if (q[k]) {
      checked++;
      memcpy(cand, q, sizeof(cand));
      cand[k] += cand[k] < 0 ? 1 : -1;
      cats_apv__rdo_try(src, w, h, bx, by, depth, qp, matrix, cand, q, dc, pd, first, lambda, &cost, &err, &bits);
    }
  }
  return err;
}
/* Common component writer used by both production output and measured trials.
 * Each tile/component resets all VLC contexts, so byte costs are additive. */
static inline void cats_apv__component(cats_apv__buf *b, const uint16_t *src, unsigned pw, unsigned h, unsigned bw, unsigned x0, unsigned y0, unsigned x1, unsigned y1, unsigned depth, unsigned qp, const uint8_t *matrix, size_t *ac, uint64_t *err, unsigned rdo)
{
  int dc = 0;
  unsigned pd = 20, first = 0;
  for (unsigned my = y0; my < y1 && !b->bad; my++)for (unsigned mx = x0; mx < x1 && !b->bad; mx++)
      for (unsigned by = 0; by < 16; by += 8)for (unsigned bx = 0; bx < bw; bx += 8) {
          int q[64];
          cats_apv__block(src, pw, h, mx * bw + bx, my * 16 + by, depth, qp, matrix, q);
          if (rdo) {
            uint64_t e = cats_apv__rdo_block(src, pw, h, mx * bw + bx, my * 16 + by, depth, qp, matrix, q, dc, pd, first, rdo);
            if (err) * err += e;
          } else if (err) * err += cats_apv__block_error(src, pw, h, mx * bw + bx, my * 16 + by, depth, qp, matrix, q);
          cats_apv__coeffs(b, q, &dc, &pd, &first, ac);
        }
  cats_apv__align(b);
}
static inline int cats_apv__frame(cats_apv__buf *b, const uint16_t *src, const cats_apv_config *c, const cats_apv__info *a, const cats_apv_options *o, unsigned qp, unsigned distance, size_t *ac, unsigned *max_qp, const uint8_t *qmap, unsigned rdo, uint64_t *error)
{
  unsigned mw = (c->width + 15) / 16, mh = (c->height + 15) / 16;
  size_t pbu, table = 0;
  *max_qp = 0;
  if (error) * error = 0;
  b->bits = 0;
  *ac = 0;
  cats_apv__put(b, 32, 0);
  cats_apv__put(b, 32, 0x61507631);
  pbu = b->bits / 8;
  cats_apv__put(b, 32, 0);
  cats_apv__put(b, 8, 1);
  cats_apv__put(b, 16, 1);
  cats_apv__put(b, 8, 0);
  cats_apv__put(b, 8, c->profile);
  cats_apv__put(b, 8, 0);
  cats_apv__put(b, 8, 0);
  cats_apv__put(b, 24, c->width);
  cats_apv__put(b, 24, c->height);
  cats_apv__put(b, 4, a->chroma);
  cats_apv__put(b, 4, a->depth - 8);
  cats_apv__put(b, 8, distance);
  cats_apv__put(b, 8, 0);
  cats_apv__put(b, 8, 0); /* frame_info, reserved */
  cats_apv__put(b, 1, o && o->color_present);
  if (o && o->color_present) {
    cats_apv__put(b, 8, o->primaries);
    cats_apv__put(b, 8, o->transfer);
    cats_apv__put(b, 8, o->matrix);
    cats_apv__put(b, 1, o->full_range);
  }
  cats_apv__put(b, 1, o && o->quant_matrices);
  if (o && o->quant_matrices)for (size_t i = 0; i < o->quant_matrix_bytes; i++)cats_apv__put(b, 8, o->quant_matrices[i]);
  cats_apv__put(b, 20, a->tw);
  cats_apv__put(b, 20, a->th);
  cats_apv__put(b, 1, o && o->tile_size_table);
  if (o && o->tile_size_table) {
    table = b->bits;
    for (unsigned i = 0; i < a->nx * a->ny; i++)cats_apv__put(b, 32, 0);
  }
  cats_apv__put(b, 8, 0);
  cats_apv__align(b);
  for (unsigned ty = 0; ty < a->ny && !b->bad; ty++)for (unsigned tx = 0; tx < a->nx && !b->bad; tx++) {
      size_t tile = b->bits / 8, szpos, off = 0;
      unsigned idx = ty * a->nx + tx, qs[4];
      unsigned x0 = tx * a->tw, y0 = ty * a->th, x1 = cats_apv__min(x0 + a->tw, mw), y1 = cats_apv__min(y0 + a->th, mh);
      cats_apv__put(b, 32, 0);
      cats_apv__put(b, 16, 5 + 5 * a->components);
      cats_apv__put(b, 16, ty * a->nx + tx);
      szpos = b->bits / 8;
      for (unsigned k = 0; k < a->components; k++)cats_apv__put(b, 32, 0);
      for (unsigned k = 0; k < a->components; k++) {
        qs[k] = qmap ? qmap[(size_t)idx * a->components + k] : cats_apv__component_qp(o, a, qp, idx, k);
        cats_apv__put(b, 8, qs[k]);
        if (qs[k] > *max_qp) * max_qp = qs[k];
      }
      cats_apv__put(b, 8, 0);
      for (unsigned k = 0; k < a->components && !b->bad; k++) {
        unsigned bw = (k && a->chroma == 2) ? 8 : 16, pw = (k && a->chroma == 2) ? c->width / 2 : c->width;
        size_t begin = b->bits / 8;
        cats_apv__component(b, src + off, pw, c->height, bw, x0, y0, x1, y1, a->depth, qs[k], o && o->quant_matrices ? o->quant_matrices + 64 * k : NULL, ac, error, rdo);
        cats_apv__patch(b, szpos + 4 * k, b->bits / 8 - begin);
        off += (size_t)pw * c->height;
      }
      cats_apv__patch(b, tile, b->bits / 8 - tile - 4);
      if (table)cats_apv__patch_bits32(b, table + (size_t)idx * 32, b->bits / 8 - tile - 4);
    }
  cats_apv__patch(b, pbu, b->bits / 8 - pbu - 4);
  cats_apv__patch(b, 0, b->bits / 8 - 4);
  return !b->bad;
}
typedef struct {
  size_t bytes;
  uint64_t err;
  unsigned qp;
} cats_apv__trial;
#define CATS_APV__TRIALS 7u
/* Choose each independent component by SSE+lambda*bytes. Only measured byte
 * sizes enter the selection. Ties favor smaller bytes then lower QP. */
static inline void cats_apv__pick(const cats_apv__trial *tr, size_t count, double lambda, uint8_t *map, size_t *bytes, uint64_t *err)
{
  *bytes = 0;
  *err = 0;
  for (size_t i = 0; i < count; i++) {
    const cats_apv__trial *t = tr + i * CATS_APV__TRIALS;
    unsigned best = 0;
    double cost = (double)t[0].err + lambda * (double)t[0].bytes;
    for (unsigned j = 1; j < CATS_APV__TRIALS; j++) {
      double v = (double)t[j].err + lambda * (double)t[j].bytes;
      if (v < cost || (v == cost && (t[j].bytes < t[best].bytes || (t[j].bytes == t[best].bytes && t[j].qp < t[best].qp)))) {
        cost = v;
        best = j;
      }
    }
    map[i] = (uint8_t)t[best].qp;
    *bytes += t[best].bytes;
    *err += t[best].err;
  }
}
/* Baseline is always a candidate. Find the best feasible observed SSE using
 * bounded multiplier search; not an exhaustive multi-choice knapsack. */
static inline int cats_apv__allocate(const uint16_t *src, const cats_apv_config *c, const cats_apv__info *a, const cats_apv_options *o, unsigned qp, unsigned radius, size_t base_bytes, size_t cap, uint8_t *outmap, unsigned rdo)
{
  size_t count = (size_t)a->nx * a->ny * a->components, base_cost = 0, best_bytes, bytes;
  uint64_t best_err = 0, err;
  cats_apv__trial *tr = (cats_apv__trial*)realloc(NULL, count * CATS_APV__TRIALS * sizeof(*tr));
  cats_apv__buf scratch = {NULL, 0, 0, 0};
  uint8_t map[1600];
  int ok = 0;
  unsigned mw = (c->width + 15) / 16, mh = (c->height + 15) / 16, hi = 51 + 6 * (a->depth - 8);
  if (!tr)return 0;
  for (unsigned ty = 0; ty < a->ny; ty++)for (unsigned tx = 0; tx < a->nx; tx++) {
      unsigned tile = ty * a->nx + tx, x0 = tx * a->tw, y0 = ty * a->th, x1 = cats_apv__min(x0 + a->tw, mw), y1 = cats_apv__min(y0 + a->th, mh);
      size_t off = 0;
      for (unsigned k = 0; k < a->components; k++) {
        unsigned pw = k && a->chroma == 2 ? c->width / 2 : c->width, bw = k && a->chroma == 2 ? 8 : 16;
        size_t i = (size_t)tile * a->components + k;
        cats_apv__trial *t = tr + CATS_APV__TRIALS * i;
        unsigned center = cats_apv__component_qp(o, a, qp, tile, k);
        int delta[CATS_APV__TRIALS] = {0, -1, 1, -(int)radius, -(int)((radius + 1) / 2), (int)((radius + 1) / 2), (int)radius};
        for (unsigned j = 0; j < CATS_APV__TRIALS; j++) {
          int q = (int)center + delta[j];
          unsigned qv = (unsigned)(q < 0 ? 0 : q > (int)hi ? (int)hi : q), same = j;
          size_t ac = 0;
          uint64_t e = 0;
          for (unsigned m = 0; m < j; m++)if (t[m].qp == qv) {
              same = m;
              break;
            }
          if (same != j) {
            t[j] = t[same];
            continue;
          }
          scratch.bits = 0;
          cats_apv__component(&scratch, src + off, pw, c->height, bw, x0, y0, x1, y1, a->depth, qv, o && o->quant_matrices ? o->quant_matrices + 64 * k : NULL, &ac, &e, rdo);
          if (scratch.bad)goto done;
          t[j].bytes = scratch.bits / 8;
          t[j].err = e;
          t[j].qp = qv;
        }
        base_cost += t[0].bytes;
        best_err += t[0].err;
        outmap[i] = (uint8_t)center;
        off += (size_t)pw * c->height;
      }
    }
  if (base_cost > base_bytes || base_bytes > cap)goto done;
  cap -= base_bytes - base_cost;
  best_bytes = base_cost;
  /* lambda=0, then a bracket covering all SSE-per-byte breakpoints.
   * Every positive rate difference is at least one byte; total max SSE
   * is bounded by samples*peak^2 (<2^53 in the supported layout). */
  {
    double lo = 0, hi_lambda = (double)a->samples * (double)((1u << a->depth) -1) * ((1u << a->depth) -1) +1.0;
    cats_apv__pick(tr, count, 0, map, &bytes, &err);
    if (bytes <= cap) {
      if (err < best_err || (err == best_err && bytes < best_bytes))memcpy(outmap, map, count);
      ok = 1;
      goto done;
    }
    for (unsigned j = 0; j < 48; j++) {
      double lambda = j ? lo + (hi_lambda - lo) * 0.5 : hi_lambda;
      cats_apv__pick(tr, count, lambda, map, &bytes, &err);
      if (bytes <= cap) {
        hi_lambda = lambda;
        if (err < best_err || (err == best_err && bytes < best_bytes)) {
          best_err = err;
          best_bytes = bytes;
          memcpy(outmap, map, count);
        }
      } else lo = lambda;
    }
  }
  /* The multiplier can skip feasible discrete combinations. Refine the
   * best feasible map with exact-budget single-coordinate improvements.
   * Bounded iterations and strictly improving objective prevent cycling. */
  for (size_t pass = 0; pass < 4 * count; pass++) {
    size_t bi = count;
    unsigned bj = 0;
    double benefit = 0;
    size_t next_bytes = best_bytes;
    uint64_t next_err = best_err;
    for (size_t i = 0; i < count; i++) {
      const cats_apv__trial *t = tr + i * CATS_APV__TRIALS;
      unsigned cur = 0;
      while (cur + 1 < CATS_APV__TRIALS && t[cur].qp != outmap[i])cur++;
      for (unsigned j = 0; j < CATS_APV__TRIALS; j++) {
        size_t nb = best_bytes - t[cur].bytes + t[j].bytes;
        uint64_t ne = best_err - t[cur].err + t[j].err;
        if (nb > cap || ne > best_err || (ne == best_err && nb >= best_bytes))continue;
        /* Prefer quality improvements per extra byte; free improvements first. */
        double v = ne == best_err ? 0.5 : (double)(best_err - ne) / (double)(nb > best_bytes ? nb - best_bytes : 1);
        if (bi == count || v > benefit || (v == benefit && (ne < next_err || (ne == next_err && nb < next_bytes)))) {
          bi = i;
          bj = j;
          benefit = v;
          next_bytes = nb;
          next_err = ne;
        }
      }
    }
    if (bi == count)break;
    outmap[bi] = (uint8_t)tr[bi * CATS_APV__TRIALS + bj].qp;
    best_bytes = next_bytes;
    best_err = next_err;
  }
  ok = 1;
done: free(scratch.p);
  free(tr);
  return ok;
}
/* RFC 9924 metadata size fields use repeated 0xff followed by remainder. */
static inline void cats_apv__extval(cats_apv__buf *b, size_t v)
{
  while (v >= 255 && !b->bad) {
    cats_apv__put(b, 8, 255);
    v -= 255;
  }
  cats_apv__put(b, 8, (uint32_t)v);
}
static inline int cats_apv__advanced_valid(const cats_apv_config *c, const cats_apv_advanced_options *adv, size_t *extra)
{
  size_t m = 0;
  *extra = 0;
  if (!adv)return 1;
  if (adv->adaptive_qp_radius > 12 || adv->au_info > 1 || adv->fixed_au_bytes >= UINT32_MAX ||
      (adv->fixed_au_bytes && c->max_frame_bytes && adv->fixed_au_bytes > c->max_frame_bytes) ||
      (adv->adaptive_qp_radius && !adv->fixed_au_bytes && !c->max_frame_bytes) ||
      adv->metadata_count > 64 || (!adv->metadata) != (!adv->metadata_count))return 0;
  for (size_t i = 0; i < adv->metadata_count; i++) {
    const cats_apv_metadata *t = adv->metadata + i;
    size_t n = t->size;
    if (!t->data || !n || n > 1048576)return 0;
    switch (t->type) {
    case 4:
      if (t->data[0] == 255 && n < 2)return 0;
      break;
    case 5:
      if (n != 24)return 0;
      break;
    case 6:
      if (n != 4)return 0;
      break;
    case 10:
      for (size_t j = 0; j < n; j++)if (t->data[j] != 255)return 0;
      break;
    case 170:
      if (n < 16)return 0;
      break;
    default:
      return 0;
    }
    m += 2 + n + n / 255; /* all supported types <255 */
    if (m > 4194304)return 0;
  }
  *extra = (adv->au_info ? 27u : 0u) + (m ? 12u+m : 0u);
  return 1;
}
static inline int cats_apv_advanced_options_valid(const cats_apv_config *c, const cats_apv_options *o, const cats_apv_advanced_options *adv)
{
  size_t extra;
  return cats_apv_options_valid(c, o) && cats_apv__advanced_valid(c, adv, &extra);
}
static inline int cats_apv_format_advanced_options_valid(const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o, const cats_apv_advanced_options *adv)
{
  size_t extra;
  return cats_apv_format_options_valid(c, chroma, depth, o) && cats_apv__advanced_valid(c, adv, &extra);
}
static inline int cats_apv__assemble(cats_apv__buf *b, const cats_apv_advanced_options *adv, size_t extra)
{
  size_t base = b->bits / 8, pad = 0;
  if (!adv)return 1;
  if (adv->fixed_au_bytes) {
    if (base > adv->fixed_au_bytes || extra > adv->fixed_au_bytes - base)return 0;
    pad = adv->fixed_au_bytes - base - extra;
  }
  /* Filler at end of primary PBU (5.3.4) permits exact sizes even for a
   * 1..7-byte gap, unlike a separate filler PBU which costs >=8 bytes. */
  if (pad) {
    if (!cats_apv__grow(b, pad))return 0;
    memset(b->p + base, 255, pad);
    b->bits += pad * 8;
    cats_apv__patch(b, 8, base + pad - 12);
  }
  if (adv->au_info) {
    size_t at = b->bits / 8;
    uint8_t fi[12];
    memcpy(fi, b->p + 16, 12);
    if (!cats_apv__grow(b, 27))return 0;
    memmove(b->p + 8 + 27, b->p + 8, at - 8);
    b->bits = 8 * 8;
    cats_apv__put(b, 32, 23);
    cats_apv__put(b, 8, 65);
    cats_apv__put(b, 16, 0);
    cats_apv__put(b, 8, 0);
    cats_apv__put(b, 16, 1);
    cats_apv__put(b, 8, 1);
    cats_apv__put(b, 16, 1);
    cats_apv__put(b, 8, 0);
    cats_apv__bytes(b, fi, 12);
    cats_apv__put(b, 8, 0);
    b->bits = (at + 27) * 8;
  }
  if (adv->metadata_count) {
    size_t pbu = b->bits / 8, meta = pbu + 8;
    cats_apv__put(b, 32, 0);
    cats_apv__put(b, 8, 66);
    cats_apv__put(b, 16, 1);
    cats_apv__put(b, 8, 0);
    cats_apv__put(b, 32, 0);
    for (size_t i = 0; i < adv->metadata_count && !b->bad; i++) {
      const cats_apv_metadata *t = adv->metadata + i;
      cats_apv__extval(b, t->type);
      cats_apv__extval(b, t->size);
      cats_apv__bytes(b, t->data, t->size);
    }
    cats_apv__patch(b, meta, b->bits / 8 - meta - 4);
    cats_apv__patch(b, pbu, b->bits / 8 - pbu - 4);
  }
  cats_apv__patch(b, 0, b->bits / 8 - 4);
  return !b->bad;
}
/* Trial the full fixed-QP/retry/adaptive path. The frame-level comparison
 * below measures final reconstructed SSE, not a sum of approximate rate costs. */
static inline int cats_apv__prepare_frame(cats_apv__buf *frame, const uint16_t *src, const cats_apv_config *c, const cats_apv__info *a, const cats_apv_options *o, const cats_apv_advanced_options *adv, unsigned distance, size_t cap, size_t extra, unsigned strength, size_t *ac, unsigned *actual_qp, uint64_t *error)
{
  unsigned qp = c->qp, level, band;
  size_t n;
  uint8_t qmap[1600];
  for (;;) {
    if (!cats_apv__frame(frame, src, c, a, o, qp, distance, ac, actual_qp, NULL, strength, error))return -2;
    n = frame->bits / 8;
    if (n <= cap && cats_apv__level(c, n + extra, &level, &band))break;
    if (qp >= 51 + 6 * (a->depth - 8))return -3;
    qp++;
  }
  if (adv && adv->adaptive_qp_radius) {
    if (!cats_apv__allocate(src, c, a, o, qp, adv->adaptive_qp_radius, n, cap, qmap, strength))return -2;
    if (!cats_apv__frame(frame, src, c, a, o, qp, distance, ac, actual_qp, qmap, strength, error))return -2;
    if (frame->bits / 8 > cap)return -3;
  }
  return 0;
}
/* strength=0 is the v1455 path; 1..8 select increasingly rate-oriented
 * local coefficient optimization. Compatible with adaptive QP and filler.
 * Explicit byte ceiling: compare to the complete legacy candidate by SSE. */
static inline int cats_apv_encode_format_rdo(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *options, const cats_apv_advanced_options *adv, unsigned strength, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  cats_apv__info a;
  cats_apv__buf frame = {NULL, 0, 0, 0}, legacy = {NULL, 0, 0, 0};
  cats_apv_stats st = {0, 0, 0, 0, 0, 0, 0};
  uint8_t *dst = NULL;
  size_t cap = 0;
  int rc = -2;
  size_t max_bytes = 0, extra = 0, cap_bytes;
  uint64_t phase = 0;
  if (strength > 8 || !src || !out || !out_bytes || !frames || !cats_apv__layout_format(c, &a, chroma, depth) || !cats_apv__options_valid(options, &a) || !cats_apv__advanced_valid(c, adv, &extra) || frames > SIZE_MAX / a.samples || samples != frames * a.samples || samples > SIZE_MAX / sizeof(*src))return -1;
  for (size_t i = 0; i < samples; i++)if (src[i] >= (1u << a.depth))return -1;
  /* Bound candidate allocation by both application and RFC level limits. */
  cap_bytes = c->max_frame_bytes ? c->max_frame_bytes : UINT32_MAX - 1u;
  if (cap_bytes >= UINT32_MAX)cap_bytes = UINT32_MAX - 1u;
  if (adv && adv->fixed_au_bytes)cap_bytes = adv->fixed_au_bytes;
  {
    unsigned lv, bd;
    size_t lo = 0, hi = cap_bytes;
    if (!cats_apv__level(c, 0, &lv, &bd))return -3;
    if (!cats_apv__level(c, hi, &lv, &bd)) {
      if (adv && adv->fixed_au_bytes)return -3;
      while (lo < hi) {
        size_t mid = lo + (hi - lo + 1) / 2;
        if (cats_apv__level(c, mid, &lv, &bd))lo = mid;
        else hi = mid - 1;
      }
      cap_bytes = lo;
    }
  }
  if (cap_bytes <= extra)return -3;
  cap_bytes -= extra;
  for (size_t i = 0; i < frames; i++) {
    unsigned actual_qp = 0, dist = 0;
    size_t ac = 0, n;
    uint64_t error = 0;
    int guard = strength && (c->max_frame_bytes || (adv && adv->fixed_au_bytes));
    if (i) {
      phase += (uint64_t)c->fps_den * 1000;
      dist = (unsigned)(phase / c->fps_num);
      phase %= c->fps_num;
    }
    int result = cats_apv__prepare_frame(&frame, src + i * a.samples, c, &a, options, adv, dist, cap_bytes, extra, strength, &ac, &actual_qp, guard ? &error : NULL);
    if (result == -2)goto done;
    /* At an explicit common byte ceiling retain the old entire-frame candidate.
     * This prevents the new causal local decisions from making the modeled
     * quality worse than the v1455 adaptive allocation at the same ceiling. */
    if (guard) {
      size_t old_ac = 0;
      unsigned old_qp = 0;
      uint64_t old_error = 0;
      int old_result = cats_apv__prepare_frame(&legacy, src + i * a.samples, c, &a, options, adv, dist, cap_bytes, extra, 0, &old_ac, &old_qp, &old_error);
      if (old_result == -2)goto done;
      if (!old_result && (result || old_error < error || (old_error == error && legacy.bits < frame.bits))) {
        cats_apv__buf swap = frame;
        frame = legacy;
        legacy = swap;
        ac = old_ac;
        actual_qp = old_qp;
        result = 0;
      }
    }
    if (result) {
      rc = result;
      goto done;
    }
    if (!cats_apv__assemble(&frame, adv, extra))goto done;
    n = frame.bits / 8;
    if (n > SIZE_MAX - st.bytes || a.nx * a.ny > SIZE_MAX - st.tiles || ac > SIZE_MAX - st.nonzero_ac)goto done;
    if (st.bytes + n > cap) {
      size_t need = st.bytes + n, newcap = cap ? cap : 1024;
      uint8_t *p;
      while (newcap < need) {
        if (newcap > SIZE_MAX / 2)goto done;
        newcap *= 2;
      }
      p = (uint8_t*)realloc(dst, newcap);
      if (!p)goto done;
      dst = p;
      cap = newcap;
    }
    memcpy(dst + st.bytes, frame.p, n);
    st.bytes += n;
    st.frames++;
    st.tiles += a.nx * a.ny;
    st.nonzero_ac += ac;
    if (actual_qp > st.max_qp)st.max_qp = actual_qp;
    if (n > max_bytes)max_bytes = n;
  }
  if (!cats_apv__level(c, max_bytes, &st.level_idc, &st.band_idc)) {
    rc = -3;
    goto done;
  }
  /* Same advertised capability on all AUs. Offsets after raw length/signature/PBU. */
  for (size_t p = 0; p < st.bytes;) {
    size_t n = ((size_t)dst[p] << 24) | ((size_t)dst[p + 1] << 16) | ((size_t)dst[p + 2] << 8) | dst[p + 3];
    size_t shift = adv && adv->au_info ? 27u : 0u;
    dst[p + 17 + shift] = (uint8_t)st.level_idc;
    dst[p + 18 + shift] = (uint8_t)(st.band_idc << 5);
    if (shift) {
      dst[p + 23] = (uint8_t)st.level_idc;
      dst[p + 24] = (uint8_t)(st.band_idc << 5);
    }
    p += 4 + n;
  }
  *out = dst;
  *out_bytes = st.bytes;
  if (stats) * stats = st;
  dst = NULL;
  rc = 0;
done: free(frame.p);
  free(legacy.p);
  free(dst);
  return rc;
}
/* v1456 API: default profile format, identical output. */
static inline int cats_apv_encode_rdo(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, const cats_apv_options *options, const cats_apv_advanced_options *adv, unsigned strength, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  unsigned chroma, depth;
  if (!c || !cats_apv__default_format(c->profile, &chroma, &depth))return -1;
  return cats_apv_encode_format_rdo(src, samples, frames, c, chroma, depth, options, adv, strength, out, out_bytes, stats);
}
/* v1455 API, no coefficient RDO: output and public structure unchanged. */
static inline int cats_apv_encode_advanced(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, const cats_apv_options *options, const cats_apv_advanced_options *adv, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  return cats_apv_encode_rdo(src, samples, frames, c, options, adv, 0, out, out_bytes, stats);
}
/* v1454 API, no advanced allocation or additional PBUs. */
static inline int cats_apv_encode_ex(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, const cats_apv_options *options, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  return cats_apv_encode_advanced(src, samples, frames, c, options, NULL, out, out_bytes, stats);
}
/* Legacy entry point is the identical flat-matrix, no-metadata path. */
static inline int cats_apv_encode(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  return cats_apv_encode_ex(src, samples, frames, c, NULL, out, out_bytes, stats);
}
/* Raw Appendix A primary-frame decoder. Additional views/preview/depth/alpha
 * frame PBUs and metadata are skipped by their bounded lengths; the alpha
 * component of 4444 primary frames is reconstructed. No color conversion.
 * One AU per call; success consumes exactly its 4-byte size + payload.
 * All output arguments remain untouched on error. The caller supplies a
 * nonzero sample ceiling to bound allocation on untrusted bitstreams. */
typedef struct {
  unsigned width, height, profile, depth, chroma, components, level_idc, band_idc;
  unsigned capture_time_distance, group_id, color_present, primaries, transfer, matrix, full_range;
} cats_apv_picture_info;
typedef struct {
  const uint8_t *p;
  size_t bits, pos;
  int bad;
} cats_apv__reader;
static inline uint32_t cats_apv__read(cats_apv__reader *r, unsigned n)
{
  uint32_t v = 0;
  if (r->bad || n > 32 || n > r->bits - r->pos) {
    r->bad = 1;
    return 0;
  }
  for (unsigned i = 0; i < n; i++) {
    v = (v << 1)|((r->p[r->pos/8]>>(7 - (r->pos & 7))) & 1u);
    r->pos++;
  }
  return v;
}
static inline cats_apv__reader cats_apv__take(cats_apv__reader *r, size_t n)
{
  cats_apv__reader sub = {NULL, 0, 0, 1};
  if (r->bad || (r->pos & 7) || n > (r->bits - r->pos) / 8) {
    r->bad = 1;
    return sub;
  }
  sub.p = r->p + r->pos / 8;
  sub.bits = n * 8;
  sub.bad = 0;
  r->pos += sub.bits;
  return sub;
}
static inline int cats_apv__read_zero(cats_apv__reader *r, unsigned n)
{
  if (cats_apv__read(r, n))r->bad = 1;
  return !r->bad;
}
static inline int cats_apv__read_align(cats_apv__reader *r)
{
  return cats_apv__read_zero(r, (unsigned)((8 - r->pos % 8) % 8));
}
static inline unsigned cats_apv__read_vlc(cats_apv__reader *r, unsigned k, unsigned max)
{
  unsigned base = 0, tail;
  if (r->bad)return 0;
  if (!cats_apv__read(r, 1)) {
    if (!cats_apv__read(r, 1))base = 1u << k;
    else {
      base = 2u << k;
      while (!cats_apv__read(r, 1)) {
        if (r->bad || k >= 16 || base > max || ((1u << k) > max - base)) {
          r->bad = 1;
          return 0;
        }
        base += 1u << k;
        k++;
      }
    }
  }
  tail = cats_apv__read(r, k);
  if (r->bad || base > max || tail > max - base) {
    r->bad = 1;
    return 0;
  }
  return base + tail;
}
static inline int cats_apv__read_coeffs(cats_apv__reader *r, int *q, int *dc, unsigned *pd, unsigned *first)
{
  unsigned d = cats_apv__read_vlc(r, cats_apv__min(5, *pd >> 1), 65535), pos = 1, runprev = 0, levelprev = *first, have = 0;
  int v = *dc;
  if (d)v += cats_apv__read(r, 1) ? -(int)d : (int)d;
  if (r->bad || v < -32768 || v > 32767)return 0;
  memset(q, 0, 64 * sizeof(*q));
  q[0] = v;
  *dc = v;
  *pd = d;
  while (pos < 64) {
    unsigned run = cats_apv__read_vlc(r, cats_apv__min(2, runprev >> 2), 64 - pos);
    if (r->bad)return 0;
    runprev = run;
    pos += run;
    if (pos < 64) {
      unsigned m = cats_apv__read_vlc(r, cats_apv__min(4, levelprev >> 2), 32767) +1, neg = cats_apv__read(r, 1);
      if (r->bad || (!neg && m > 32767))return 0;
      q[cats_apv__scan[pos++]] = neg ? -(int)m : (int)m;
      levelprev = m;
      if (!have) {
        *first = m;
        have = 1;
      }
    }
  }
  return !r->bad;
}
static inline int cats_apv__decode_component(cats_apv__reader *r, uint16_t *dst, unsigned pw, unsigned h, unsigned bw, unsigned x0, unsigned y0, unsigned x1, unsigned y1, unsigned depth, unsigned qp, const uint8_t *matrix)
{
  int dc = 0;
  unsigned pd = 20, first = 0;
  for (unsigned my = y0; my < y1; my++)for (unsigned mx = x0; mx < x1; mx++)
      for (unsigned by = 0; by < 16; by += 8)for (unsigned bx = 0; bx < bw; bx += 8) {
          int q[64];
          uint16_t block[64];
          unsigned xx = mx * bw + bx, yy = my * 16 + by;
          if (!cats_apv__read_coeffs(r, q, &dc, &pd, &first))return 0;
          cats_apv__reconstruct(depth, qp, matrix, q, block);
          for (unsigned y = 0; y < 8 && yy + y < h; y++)for (unsigned x = 0; x < 8 && xx + x < pw; x++)dst[(size_t)(yy + y) * pw + xx + x] = block[y * 8 + x];
        }
  return cats_apv__read_align(r) && r->pos == r->bits;
}
static inline int cats_apv__decode_frame(cats_apv__reader *r, unsigned group, size_t max_samples, uint16_t **out, size_t *ns, cats_apv_picture_info *pic)
{
  cats_apv_config c = {0, 0, 0, 0, 30, 1, 1048575, 1048575, 0};
  cats_apv__info a;
  cats_apv_picture_info pi;
  uint8_t matrices[256];
  uint32_t table[400];
  uint16_t *dst = NULL;
  unsigned chroma, depth, indexed, mw, mh;
  int rc = -1;
  memset(&pi, 0, sizeof(pi));
  memset(matrices, 16, sizeof(matrices));
  c.profile = cats_apv__read(r, 8);
  pi.level_idc = cats_apv__read(r, 8);
  pi.band_idc = cats_apv__read(r, 3);
  if (!cats_apv__read_zero(r, 5) || pi.band_idc > 3 || pi.level_idc < 30 || pi.level_idc > 213 || (pi.level_idc % 30 != 0 && pi.level_idc % 30 != 3))return -1;
  c.width = cats_apv__read(r, 24);
  c.height = cats_apv__read(r, 24);
  chroma = cats_apv__read(r, 4);
  depth = cats_apv__read(r, 4) +8;
  pi.capture_time_distance = cats_apv__read(r, 8);
  if (!cats_apv__read_zero(r, 16) || !cats_apv__layout_format(&c, &a, chroma, depth))return -1;
  pi.color_present = cats_apv__read(r, 1);
  pi.primaries = pi.transfer = pi.matrix = 2;
  if (pi.color_present) {
    pi.primaries = cats_apv__read(r, 8);
    pi.transfer = cats_apv__read(r, 8);
    pi.matrix = cats_apv__read(r, 8);
    pi.full_range = cats_apv__read(r, 1);
  }
  if (cats_apv__read(r, 1))for (unsigned i = 0; i < 64 * a.components; i++) {
      matrices[i] = (uint8_t)cats_apv__read(r, 8);
      if (!matrices[i])return -1;
    }
  c.tile_width_mbs = cats_apv__read(r, 20);
  c.tile_height_mbs = cats_apv__read(r, 20);
  if (r->bad || !c.tile_width_mbs || !c.tile_height_mbs || !cats_apv__layout_format(&c, &a, chroma, depth))return -1;
  indexed = cats_apv__read(r, 1);
  if (indexed)for (unsigned i = 0; i < a.nx * a.ny; i++) {
      table[i] = cats_apv__read(r, 32);
      if (!table[i])return -1;
    }
  if (!cats_apv__read_zero(r, 8) || !cats_apv__read_align(r))return -1;
  if (a.samples > max_samples || a.samples > SIZE_MAX / sizeof(*dst))return -3;
  /* At least one size field plus minimal tile header per tile. */
  if ((r->bits - r->pos) / 8 < (size_t)a.nx * a.ny * (9 + 5 * a.components))return -1;
  dst = (uint16_t*)malloc(a.samples * sizeof(*dst));
  if (!dst)return -2;
  mw = (c.width + 15) / 16;
  mh = (c.height + 15) / 16;
  for (unsigned ty = 0; ty < a.ny; ty++)for (unsigned tx = 0; tx < a.nx; tx++) {
      unsigned idx = ty * a.nx + tx, x0 = tx * a.tw, y0 = ty * a.th, x1 = cats_apv__min(x0 + a.tw, mw), y1 = cats_apv__min(y0 + a.th, mh), qs[4];
      uint32_t sizes[4], size = cats_apv__read(r, 32);
      size_t off = 0;
      if (!size || (indexed && size != table[idx]))goto done;
      cats_apv__reader tile = cats_apv__take(r, size);
      if (tile.bad || cats_apv__read(&tile, 16) != 5 + 5 * a.components || cats_apv__read(&tile, 16) != idx)goto done;
      for (unsigned k = 0; k < a.components; k++) {
        sizes[k] = cats_apv__read(&tile, 32);
        if (!sizes[k])goto done;
      }
      for (unsigned k = 0; k < a.components; k++) {
        qs[k] = cats_apv__read(&tile, 8);
        if (qs[k] > 51 + 6 * (depth - 8))goto done;
      }
      if (!cats_apv__read_zero(&tile, 8))goto done;
      for (unsigned k = 0; k < a.components; k++) {
        unsigned bw = k && chroma == 2 ? 8 : 16, pw = k && chroma == 2 ? c.width / 2 : c.width;
        cats_apv__reader component = cats_apv__take(&tile, sizes[k]);
        if (component.bad || !cats_apv__decode_component(&component, dst + off, pw, c.height, bw, x0, y0, x1, y1, depth, qs[k], matrices + 64 * k))goto done;
        off += (size_t)pw * c.height;
      }
      /* The remaining tile bytes are arbitrary tile_dummy_byte values. */
    }
  if (r->bad)goto done;
  while (r->pos < r->bits)if (cats_apv__read(r, 8) != 255)goto done;
  if (r->bad)goto done;
  pi.width = c.width;
  pi.height = c.height;
  pi.profile = c.profile;
  pi.depth = depth;
  pi.chroma = chroma;
  pi.components = a.components;
  pi.group_id = group;
  *out = dst;
  *ns = a.samples;
  *pic = pi;
  dst = NULL;
  rc = 0;
done: free(dst);
  return rc;
}
static inline int cats_apv_decode_primary_au(const uint8_t *src, size_t bytes, size_t max_samples, uint16_t **out, size_t *out_samples, size_t *consumed, cats_apv_picture_info *info)
{
  uint32_t n;
  uint16_t *dst = NULL;
  size_t samples = 0;
  cats_apv_picture_info pi;
  int rc = -1;
  if (!src || bytes < 8 || !max_samples || !out || !out_samples || !consumed)return -1;
  n = ((uint32_t)src[0] << 24) | ((uint32_t)src[1] << 16) | ((uint32_t)src[2] << 8) | src[3];
  if (n < 4 || n == UINT32_MAX || n > bytes - 4)return -1;
#if SIZE_MAX <= UINT32_MAX
  if (n > SIZE_MAX / 8)return -1;
#endif
  cats_apv__reader au = {src + 4, (size_t)n * 8, 0, 0};
  if (cats_apv__read(&au, 32) != 0x61507631u)return -1;
  while (au.pos < au.bits) {
    uint32_t sz = cats_apv__read(&au, 32);
    if (sz < 4 || sz == UINT32_MAX || au.bad)goto done;
    cats_apv__reader pbu = cats_apv__take(&au, sz);
    if (pbu.bad)goto done;
    unsigned type = cats_apv__read(&pbu, 8), group = cats_apv__read(&pbu, 16), reserved = cats_apv__read(&pbu, 8);
    if (pbu.bad)goto done;
    if (reserved || type != 1)continue; /* skip non-primary and reserved PBUs */
    if (!group || group == 65535 || dst)goto done;
    rc = cats_apv__decode_frame(&pbu, group, max_samples, &dst, &samples, &pi);
    if (rc)goto done;
    rc = -1; /* subsequent malformed PBU must fail transactionally */
  }
  if (au.bad || !dst)goto done;
  *out = dst;
  *out_samples = samples;
  *consumed = (size_t)n + 4;
  if (info) * info = pi;
  dst = NULL;
  rc = 0;
done: free(dst);
  return rc;
}
/* v1458 explicit compatibility and bitrate budget. The rate is the raw AU
 * stream rate (includes size fields/metadata/filler, excludes container bytes).
 * A constant rate ceiling is conservative; it is not a VBV/HRD model.
 * level_idc=0 selects automatic level/band; otherwise the specified pair
 * is signaled verbatim after enforcing its exact sample/data-rate limits.
 * target_bps=0 uses the selected level/band limit (or maximum auto limit).
 * constant_au=1 pads every AU to floor(target_bps / (8*fps)); no overshoot.
 * Zero-init opts into automatic rate ceiling without changing legacy APIs. */
typedef struct {
  uint64_t target_bps;
  unsigned level_idc, band_idc, constant_au;
} cats_apv_rate_config;
static inline int cats_apv_rate_frame_limit(const cats_apv_config *c, const cats_apv_rate_config *r, size_t *limit)
{
  uint64_t luma = 0, bps = 0, cap;
  unsigned level, band;
  if (!c || !r || !limit || !c->width || !c->height || c->width > 8192 || c->height > 8192 || !c->fps_num || !c->fps_den || c->fps_num > 1000000u || c->fps_den > 1000000u || (uint64_t)c->fps_num > 240ull * c->fps_den || c->fps_num < 4ull * c->fps_den || r->constant_au > 1 || (!r->level_idc && r->band_idc))return -1;
  level = r->level_idc ? r->level_idc : 213;
  band = r->level_idc ? r->band_idc : 3;
  if (!cats_apv__level_limits(level, band, &luma, &bps))return -1;
  if ((uint64_t)c->width * c->height * c->fps_num > luma * c->fps_den)return -3;
  if (r->target_bps && r->target_bps < bps)bps = r->target_bps;
  if (r->constant_au && (!r->target_bps || r->target_bps > bps))return -3;
  /* Table 4 maximum times 1e6 fits uint64_t; round down to whole bytes. */
  cap = bps * c->fps_den / (8ull * c->fps_num);
  if (!cap)return -3;
  if (cap >= UINT32_MAX) {
    if (r->constant_au)return -3;
    cap = UINT32_MAX - 1u;
  }
  if (c->max_frame_bytes && c->max_frame_bytes < cap) {
    if (r->constant_au)return -3;
    cap = c->max_frame_bytes;
  }
  *limit = (size_t)cap;
  return 0;
}
static inline int cats_apv_encode_format_rate(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o, const cats_apv_advanced_options *adv, unsigned strength, const cats_apv_rate_config *rate, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  cats_apv_config cfg;
  cats_apv_advanced_options a;
  cats_apv_stats st = {0, 0, 0, 0, 0, 0, 0};
  size_t cap = 0, bytes = 0;
  uint8_t *raw = NULL;
  int rc;
  if (!c || !rate || !out || !out_bytes)return -1;
  rc = cats_apv_rate_frame_limit(c, rate, &cap);
  if (rc)return rc;
  cfg = *c;
  cfg.max_frame_bytes = cap;
  memset(&a, 0, sizeof(a));
  if (adv)a = *adv;
  if (a.fixed_au_bytes > cap || (rate->constant_au && a.fixed_au_bytes && a.fixed_au_bytes != cap))return -3;
  if (rate->constant_au)a.fixed_au_bytes = cap;
  rc = cats_apv_encode_format_rdo(src, samples, frames, &cfg, chroma, depth, o, &a, strength, &raw, &bytes, &st);
  if (rc)return rc;
  if (rate->level_idc) {
    /* Automatic minimum level selection is not ordered in both dimensions;
     * emit the caller's independently constrained pair in all frame_info.
     * Layout is the encoder's own known output, not externally supplied data. */
    for (size_t pos = 0; pos < bytes;) {
      size_t n = ((size_t)raw[pos] << 24) | ((size_t)raw[pos + 1] << 16) | ((size_t)raw[pos + 2] << 8) | raw[pos + 3];
      size_t shift = a.au_info ? 27u : 0u;
      raw[pos + 17 + shift] = (uint8_t)rate->level_idc;
      raw[pos + 18 + shift] = (uint8_t)(rate->band_idc << 5);
      if (shift) {
        raw[pos + 23] = (uint8_t)rate->level_idc;
        raw[pos + 24] = (uint8_t)(rate->band_idc << 5);
      }
      pos += n + 4;
    }
    st.level_idc = rate->level_idc;
    st.band_idc = rate->band_idc;
  }
  *out = raw;
  *out_bytes = bytes;
  if (stats) * stats = st;
  return 0;
}
/* v1458: APV ISO BMFF binding, based on the public OpenAPV apv_isobmff.md.
 * Each sample is one complete Appendix A raw AU (length prefix included).
 * Single video track, constant frame rate, fast-start moov, 64-bit offsets.
 * Remux validates framing/header metadata, not the entropy payload. */
typedef struct {
  unsigned width, height, chroma, depth, fps_num, fps_den;
  size_t frames, raw_bytes;
} cats_apv_mp4_info;
static inline uint32_t cats_apv__be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t cats_apv__be64(const uint8_t *p)
{
  return ((uint64_t)cats_apv__be32(p) << 32) | cats_apv__be32(p + 4);
}
static inline unsigned cats_apv__be16(const uint8_t *p)
{
  return ((unsigned)p[0] << 8) | p[1];
}
/* Get one primary picture header without allocating or reconstructing samples.
 * Deliberately reject other coded-picture PBUs for the current primary profiles. */
static inline int cats_apv__au_header(const uint8_t *src, size_t bytes, size_t *used, cats_apv_picture_info *pi)
{
  size_t pos = 8, end;
  uint32_t n;
  int found = 0;
  cats_apv_picture_info q;
  cats_apv__info a;
  if (!src || bytes < 8)return 0;
  n = cats_apv__be32(src);
  if (n < 4 || n == UINT32_MAX || n > bytes - 4 || memcmp(src + 4, "aPv1", 4))return 0;
  end = (size_t)n + 4;
  memset(&q, 0, sizeof(q));
  while (pos < end) {
    uint32_t size;
    unsigned type, group;
    if (end - pos < 8)return 0;
    size = cats_apv__be32(src + pos);
    pos += 4;
    if (size < 4 || size == UINT32_MAX || size > end - pos)return 0;
    type = src[pos];
    group = cats_apv__be16(src + pos + 1);
    if (src[pos + 3])return 0;
    if (type == 2 || (type >= 25 && type <= 27))return 0; /* other picture types */
    if (type == 1) {
      cats_apv_config c = {0, 0, 0, 0, 30, 1, 1048575, 1048575, 0};
      if (found || !group || group == 65535 || size < 18)return 0;
      /* Read only the fixed frame_info and color description prefix. */
      cats_apv__reader r = {src + pos + 4, (size_t)cats_apv__min(size - 4, 64) * 8, 0, 0};
      q.profile = c.profile = cats_apv__read(&r, 8);
      q.level_idc = cats_apv__read(&r, 8);
      q.band_idc = cats_apv__read(&r, 3);
      if (!cats_apv__read_zero(&r, 5) || q.level_idc < 30 || q.level_idc > 213 || (q.level_idc % 30 != 0 && q.level_idc % 30 != 3) || q.band_idc > 3)return 0;
      q.width = c.width = cats_apv__read(&r, 24);
      q.height = c.height = cats_apv__read(&r, 24);
      q.chroma = cats_apv__read(&r, 4);
      q.depth = cats_apv__read(&r, 4) +8;
      q.capture_time_distance = cats_apv__read(&r, 8);
      if (!cats_apv__read_zero(&r, 16) || !cats_apv__layout_format(&c, &a, q.chroma, q.depth))return 0;
      q.components = a.components;
      q.group_id = group;
      q.primaries = q.transfer = q.matrix = 2;
      q.color_present = cats_apv__read(&r, 1);
      if (q.color_present) {
        q.primaries = cats_apv__read(&r, 8);
        q.transfer = cats_apv__read(&r, 8);
        q.matrix = cats_apv__read(&r, 8);
        q.full_range = cats_apv__read(&r, 1);
      }
      if (r.bad)return 0;
      found = 1;
    }
    pos += size;
  }
  if (!found)return 0;
  *used = end;
  *pi = q;
  return 1;
}
static inline int cats_apv__same_format(const cats_apv_picture_info *a, const cats_apv_picture_info *b)
{
  return a->width == b->width && a->height == b->height && a->chroma == b->chroma && a->depth == b->depth;
}
static inline int cats_apv__same_record(const cats_apv_picture_info *a, const cats_apv_picture_info *b, int ignore_distance)
{
  return cats_apv__same_format(a, b) && a->profile == b->profile && a->level_idc == b->level_idc && a->band_idc == b->band_idc &&
         (ignore_distance || a->capture_time_distance == b->capture_time_distance) && a->color_present == b->color_present &&
         (!a->color_present || (a->primaries == b->primaries && a->transfer == b->transfer && a->matrix == b->matrix && a->full_range == b->full_range));
}
static inline void cats_apv__mp4u(cats_apv__buf *b, uint32_t x)
{
  cats_apv__put(b, 32, x);
}
static inline void cats_apv__mp4u64(cats_apv__buf *b, uint64_t x)
{
  cats_apv__mp4u(b, (uint32_t)(x >> 32));
  cats_apv__mp4u(b, (uint32_t)x);
}
static inline void cats_apv__mp4zero(cats_apv__buf *b, size_t n)
{
  if (cats_apv__grow(b, n)) {
    memset(b->p + b->bits / 8, 0, n);
    b->bits += 8 * n;
  }
}
static inline size_t cats_apv__mp4box(cats_apv__buf *b, const char *tag)
{
  size_t p = b->bits / 8;
  cats_apv__mp4u(b, 0);
  cats_apv__bytes(b, (const uint8_t*)tag, 4);
  return p;
}
static inline void cats_apv__mp4end(cats_apv__buf *b, size_t p)
{
  cats_apv__patch(b, p, b->bits / 8 - p);
}
static inline void cats_apv__mp4matrix(cats_apv__buf *b)
{
  for (unsigned i = 0; i < 9; i++)cats_apv__mp4u(b, i == 0 || i == 4 ? 0x10000u : i == 8 ? 0x40000000u : 0);
}
/* Caller owns the malloc'ed output; output arguments untouched on error.
 * A constant frame format is required. Distinct profile/level/color/capture
 * records are listed verbatim (<=255), not guessed from the first frame. */
static inline int cats_apv__mux_timed(const uint8_t *raw, size_t bytes, unsigned fps_num, unsigned fps_den, const uint32_t *durations, size_t count, int init_only, uint8_t **out, size_t *out_bytes, cats_apv_mp4_info *info)
{
  cats_apv_picture_info records[255], pi;
  unsigned nr = 0;
  size_t nframes = 0, pos = 0, used, moov, trak, mdia, minf, stbl, box, sub, entry, offset;
  uint64_t duration = 0;
  uint32_t constant = 0, runs = 0, delta = 0;
  int variable = 0;
  cats_apv__buf b = {NULL, 0, 0, 0};
  cats_apv_mp4_info mi;
  int rc = -1;
  if (!raw || !bytes || !out || !out_bytes || !fps_num || (!durations && (!fps_den || fps_num > 1000000u || fps_den > 1000000u || (uint64_t)fps_num > 240ull * fps_den || fps_num < 4ull * fps_den)) || (durations && (!count || count > UINT32_MAX)))return -1;
  while (pos < bytes) {
    unsigned j;
    if (!cats_apv__au_header(raw + pos, bytes - pos, &used, &pi) || used >= UINT32_MAX || nframes == UINT32_MAX || (nr && !cats_apv__same_format(records, &pi)))return -1;
    if (!nframes)constant = (uint32_t)used;
    else if (constant != used)constant = 0;
    for (j = 0; j < nr; j++)if (cats_apv__same_record(&records[j], &pi, 0))break;
    if (j == nr) {
      if (nr == 255)return -1;
      records[nr++] = pi;
    }
    nframes++;
    pos += used;
  }
  if (!nframes || (durations && count != nframes) || (init_only && nframes != 1))return -1;
  if (durations) {
    for (size_t i = 0; i < count; i++) {
      uint32_t d = durations[i];
      if (!d)return -1;
      if (!i || d != delta) {
        runs++;
        if (i)variable = 1;
      }
      delta = d;
      duration += d;
    }
  } else {
    duration = (uint64_t)nframes * fps_den;
    delta = fps_den;
    runs = 1;
  }
  if (init_only)duration = 0;
  mi.width = records[0].width;
  mi.height = records[0].height;
  mi.chroma = records[0].chroma;
  mi.depth = records[0].depth;
  mi.fps_num = fps_num;
  mi.fps_den = variable ? 0 : delta;
  mi.frames = nframes;
  mi.raw_bytes = bytes;
  box = cats_apv__mp4box(&b, "ftyp");
  cats_apv__bytes(&b, (const uint8_t*)(init_only ? "iso6" : "isom"), 4);
  cats_apv__mp4u(&b, 512);
  if (init_only)cats_apv__bytes(&b, (const uint8_t *)"iso6iso5", 8);
  else cats_apv__bytes(&b, (const uint8_t*)"isomiso2mp41", 12);
  cats_apv__mp4end(&b, box);
  moov = cats_apv__mp4box(&b, "moov");
  box = cats_apv__mp4box(&b, "mvhd");
  cats_apv__mp4u(&b, 0x01000000);
  cats_apv__mp4zero(&b, 16);
  cats_apv__mp4u(&b, fps_num);
  cats_apv__mp4u64(&b, duration);
  cats_apv__mp4u(&b, 0x10000);
  cats_apv__put(&b, 16, 0x100);
  cats_apv__mp4zero(&b, 10);
  cats_apv__mp4matrix(&b);
  cats_apv__mp4zero(&b, 24);
  cats_apv__mp4u(&b, 2);
  cats_apv__mp4end(&b, box);
  trak = cats_apv__mp4box(&b, "trak");
  box = cats_apv__mp4box(&b, "tkhd");
  cats_apv__mp4u(&b, 0x01000007);
  cats_apv__mp4zero(&b, 16);
  cats_apv__mp4u(&b, 1);
  cats_apv__mp4u(&b, 0);
  cats_apv__mp4u64(&b, duration);
  cats_apv__mp4zero(&b, 16);
  cats_apv__mp4matrix(&b);
  cats_apv__mp4u(&b, mi.width << 16);
  cats_apv__mp4u(&b, mi.height << 16);
  cats_apv__mp4end(&b, box);
  mdia = cats_apv__mp4box(&b, "mdia");
  box = cats_apv__mp4box(&b, "mdhd");
  cats_apv__mp4u(&b, 0x01000000);
  cats_apv__mp4zero(&b, 16);
  cats_apv__mp4u(&b, fps_num);
  cats_apv__mp4u64(&b, duration);
  cats_apv__put(&b, 16, 0x55c4);
  cats_apv__put(&b, 16, 0);
  cats_apv__mp4end(&b, box);
  box = cats_apv__mp4box(&b, "hdlr");
  cats_apv__mp4zero(&b, 8);
  cats_apv__bytes(&b, (const uint8_t*)"vide", 4);
  cats_apv__mp4zero(&b, 12);
  cats_apv__bytes(&b, (const uint8_t*)"cats APV", 9);
  cats_apv__mp4end(&b, box);
  minf = cats_apv__mp4box(&b, "minf");
  box = cats_apv__mp4box(&b, "vmhd");
  cats_apv__mp4u(&b, 1);
  cats_apv__mp4zero(&b, 8);
  cats_apv__mp4end(&b, box);
  box = cats_apv__mp4box(&b, "dinf");
  sub = cats_apv__mp4box(&b, "dref");
  cats_apv__mp4u(&b, 0);
  cats_apv__mp4u(&b, 1);
  entry = cats_apv__mp4box(&b, "url ");
  cats_apv__mp4u(&b, 1);
  cats_apv__mp4end(&b, entry);
  cats_apv__mp4end(&b, sub);
  cats_apv__mp4end(&b, box);
  stbl = cats_apv__mp4box(&b, "stbl");
  box = cats_apv__mp4box(&b, "stsd");
  cats_apv__mp4u(&b, 0);
  cats_apv__mp4u(&b, 1);
  sub = cats_apv__mp4box(&b, "apv1");
  cats_apv__mp4zero(&b, 6);
  cats_apv__put(&b, 16, 1);
  cats_apv__mp4zero(&b, 16);
  cats_apv__put(&b, 16, mi.width);
  cats_apv__put(&b, 16, mi.height);
  cats_apv__mp4u(&b, 0x480000);
  cats_apv__mp4u(&b, 0x480000);
  cats_apv__mp4u(&b, 0);
  cats_apv__put(&b, 16, 1);
  /* Pascal string length counts the ten bytes of "APV Coding". */
  cats_apv__put(&b, 8, 10);
  cats_apv__bytes(&b, (const uint8_t*)"APV Coding", 10);
  cats_apv__mp4zero(&b, 21);
  cats_apv__put(&b, 16, 24);
  cats_apv__put(&b, 16, 65535);
  entry = cats_apv__mp4box(&b, "apvC");
  cats_apv__mp4u(&b, 0);
  cats_apv__put(&b, 8, 1);
  cats_apv__put(&b, 8, 1);
  cats_apv__put(&b, 8, 1);
  cats_apv__put(&b, 8, nr);
  for (unsigned i = 0; i < nr; i++) {
    const cats_apv_picture_info *r = &records[i];
    cats_apv__put(&b, 8, (r->color_present << 1) | (unsigned)init_only);
    cats_apv__put(&b, 8, r->profile);
    cats_apv__put(&b, 8, r->level_idc);
    cats_apv__put(&b, 8, r->band_idc);
    cats_apv__mp4u(&b, r->width);
    cats_apv__mp4u(&b, r->height);
    cats_apv__put(&b, 8, (r->chroma << 4) | (r->depth - 8));
    cats_apv__put(&b, 8, r->capture_time_distance);
    if (r->color_present) {
      cats_apv__put(&b, 8, r->primaries);
      cats_apv__put(&b, 8, r->transfer);
      cats_apv__put(&b, 8, r->matrix);
      cats_apv__put(&b, 8, r->full_range << 7);
    }
  }
  cats_apv__mp4end(&b, entry);
  /* Optional nclx only if all samples declare the same colour description. */
  if (records[0].color_present) {
    unsigned i;
    for (i = 1; i < nr; i++)if (!records[i].color_present || records[i].primaries != records[0].primaries || records[i].transfer != records[0].transfer || records[i].matrix != records[0].matrix || records[i].full_range != records[0].full_range)break;
    if (i == nr) {
      entry = cats_apv__mp4box(&b, "colr");
      cats_apv__bytes(&b, (const uint8_t*)"nclx", 4);
      cats_apv__put(&b, 16, records[0].primaries);
      cats_apv__put(&b, 16, records[0].transfer);
      cats_apv__put(&b, 16, records[0].matrix);
      cats_apv__put(&b, 8, records[0].full_range << 7);
      cats_apv__mp4end(&b, entry);
    }
  }
  cats_apv__mp4end(&b, sub);
  cats_apv__mp4end(&b, box);
  box = cats_apv__mp4box(&b, "stts");
  cats_apv__mp4u(&b, 0);
  cats_apv__mp4u(&b, init_only ? 0 : runs);
  if (init_only) {} else if (durations) {
    for (size_t start = 0; start < count;) {
      size_t end = start + 1;
      while (end < count && durations[end] == durations[start])end++;
      cats_apv__mp4u(&b, (uint32_t)(end - start));
      cats_apv__mp4u(&b, durations[start]);
      start = end;
    }
  } else {
    cats_apv__mp4u(&b, (uint32_t)nframes);
    cats_apv__mp4u(&b, fps_den);
  }
  cats_apv__mp4end(&b, box);
  /* No stss: all APV samples are sync samples. One contiguous chunk. */
  box = cats_apv__mp4box(&b, "stsc");
  cats_apv__mp4u(&b, 0);
  cats_apv__mp4u(&b, init_only ? 0 : 1);
  if (!init_only) {
    cats_apv__mp4u(&b, 1);
    cats_apv__mp4u(&b, (uint32_t)nframes);
    cats_apv__mp4u(&b, 1);
  }
  cats_apv__mp4end(&b, box);
  box = cats_apv__mp4box(&b, "stsz");
  cats_apv__mp4u(&b, 0);
  cats_apv__mp4u(&b, init_only ? 0 : constant);
  cats_apv__mp4u(&b, init_only ? 0 : (uint32_t)nframes);
  if (!init_only && !constant)for (pos = 0; pos < bytes; pos += used) {
      used = (size_t)cats_apv__be32(raw + pos) +4;
      cats_apv__mp4u(&b, (uint32_t)used);
    }
  cats_apv__mp4end(&b, box);
  box = cats_apv__mp4box(&b, "co64");
  cats_apv__mp4u(&b, 0);
  cats_apv__mp4u(&b, init_only ? 0 : 1);
  offset = b.bits / 8;
  if (!init_only)cats_apv__mp4u64(&b, 0);
  cats_apv__mp4end(&b, box);
  cats_apv__mp4end(&b, stbl);
  cats_apv__mp4end(&b, minf);
  cats_apv__mp4end(&b, mdia);
  cats_apv__mp4end(&b, trak);
  if (init_only) {
    box = cats_apv__mp4box(&b, "mvex");
    sub = cats_apv__mp4box(&b, "trex");
    cats_apv__mp4u(&b, 0);
    cats_apv__mp4u(&b, 1);
    cats_apv__mp4u(&b, 1);
    cats_apv__mp4u(&b, 0);
    cats_apv__mp4u(&b, 0);
    cats_apv__mp4u(&b, 0x02000000);
    cats_apv__mp4end(&b, sub);
    cats_apv__mp4end(&b, box);
  }
  cats_apv__mp4end(&b, moov);
  if (init_only) {
    if (b.bad) {
      rc = -2;
      goto done;
    }
    *out = b.p;
    *out_bytes = b.bits / 8;
    b.p = NULL;
    rc = 0;
    goto done;
  }
  rc = -2;
  if (b.bad || bytes > UINT64_MAX - 16 || b.bits / 8 > SIZE_MAX - 16)goto done;
  {
    uint64_t v = (uint64_t)(b.bits / 8) +16;
    for (unsigned i = 0; i < 8; i++)b.p[offset + i] = (uint8_t)(v >> (56 - 8 * i));
  }
  cats_apv__mp4u(&b, 1);
  cats_apv__bytes(&b, (const uint8_t*)"mdat", 4);
  cats_apv__mp4u64(&b, (uint64_t)bytes + 16);
  cats_apv__bytes(&b, raw, bytes);
  if (b.bad)goto done;
  *out = b.p;
  *out_bytes = b.bits / 8;
  if (info) * info = mi;
  b.p = NULL;
  rc = 0;
done: free(b.p);
  return rc;
}
/* CFR API stays byte-identical. Timed remux preserves the supplied raw AU
 * bytes (including capture_time_distance); the caller supplies the timeline.
 * In VFR info, fps_num is the timescale and fps_den=0 is the VFR sentinel. */
static inline int cats_apv_mux_mp4(const uint8_t *raw, size_t bytes, unsigned fps_num, unsigned fps_den, uint8_t **out, size_t *out_bytes, cats_apv_mp4_info *info)
{
  return cats_apv__mux_timed(raw, bytes, fps_num, fps_den, NULL, 0, 0, out, out_bytes, info);
}
static inline int cats_apv_mux_mp4_timed(const uint8_t *raw, size_t bytes, uint32_t timescale, const uint32_t *durations, size_t count, uint8_t **out, size_t *out_bytes, cats_apv_mp4_info *info)
{
  if (!durations)return -1;
  return cats_apv__mux_timed(raw, bytes, timescale, 0, durations, count, 0, out, out_bytes, info);
}
/* VFR native encoder. Per-AU rate cap uses its display interval (not a
 * sliding-window HRD). Exact media ticks, fractional-ms carry for APV's
 * 8-bit previous-capture interval. Existing 4..240 fps and 1e6 tick/s
 * limits apply to each interval. Signaling uses a common level/band able
 * to cover the maximum luma and coded rates of every encoded interval.
 * c->fps_num/fps_den are ignored: durations are authoritative. */
static inline int cats_apv_encode_format_timed_rate(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o, const cats_apv_advanced_options *adv, unsigned strength, const cats_apv_rate_config *rate, uint32_t timescale, const uint32_t *durations, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  cats_apv__info a;
  cats_apv_config cfg;
  cats_apv_stats st = {0, 0, 0, 0, 0, 0, 0}, one;
  cats_apv__buf all = {NULL, 0, 0, 0};
  uint8_t *raw = NULL;
  size_t n = 0, cap;
  uint64_t peak_luma = 0, peak_bits = 0, phase = 0;
  unsigned distance = 0;
  int rc = -1;
  size_t shift = adv && adv->au_info ? 27u : 0u;
  if (!c || !rate || !src || !out || !out_bytes || !frames || frames > UINT32_MAX || !durations || !timescale || timescale > 1000000u)return -1;
  cfg = *c;
  cfg.fps_num = timescale;
  cfg.fps_den = durations[0];
  if (!cats_apv__layout_format(&cfg, &a, chroma, depth) || frames > SIZE_MAX / a.samples || samples != frames * a.samples || samples > SIZE_MAX / sizeof(*src))return -1;
  /* Validate the whole schedule before any frame allocation. */
  for (size_t i = 0; i < frames; i++) {
    cfg.fps_den = durations[i];
    rc = cats_apv_rate_frame_limit(&cfg, rate, &cap);
    if (rc)return rc;
    if (adv && (adv->fixed_au_bytes > cap || (rate->constant_au && adv->fixed_au_bytes && adv->fixed_au_bytes != cap)))return -3;
  }
  for (size_t i = 0; i < frames; i++) {
    uint64_t luma, bits;
    cfg.fps_den = durations[i];
    rc = cats_apv_encode_format_rate(src + i * a.samples, a.samples, 1, &cfg, chroma, depth, o, adv, strength, rate, &raw, &n, &one);
    if (rc)goto done;
    /* frame_info starts at 16; capture_time_distance is byte 10 of it. */
    raw[26 + shift] = (uint8_t)distance;
    if (shift)raw[32] = (uint8_t)distance;
    phase += (uint64_t)durations[i] * 1000;
    distance = (unsigned)(phase / timescale);
    phase %= timescale;
    luma = (uint64_t)cfg.width * cfg.height * timescale;
    bits = (uint64_t)n * 8 * timescale;
    luma = luma / cfg.fps_den + (luma % cfg.fps_den != 0);
    bits = bits / cfg.fps_den + (bits % cfg.fps_den != 0);
    if (luma > peak_luma)peak_luma = luma;
    if (bits > peak_bits)peak_bits = bits;
    rc = -2;
    if (n > SIZE_MAX - st.bytes || one.tiles > SIZE_MAX - st.tiles || one.nonzero_ac > SIZE_MAX - st.nonzero_ac)goto done;
    cats_apv__bytes(&all, raw, n);
    if (all.bad)goto done;
    free(raw);
    raw = NULL;
    st.frames++;
    st.bytes += n;
    st.tiles += one.tiles;
    st.nonzero_ac += one.nonzero_ac;
    if (one.max_qp > st.max_qp)st.max_qp = one.max_qp;
  }
  if (rate->level_idc) {
    st.level_idc = rate->level_idc;
    st.band_idc = rate->band_idc;
  } else for (unsigned i = 0; i < 14 && !st.level_idc; i++)for (unsigned j = 0; j < 4; j++) {
        unsigned lv = 30u * (i / 2 + 1) +3u * (i % 2);
        uint64_t luma = 0, bits = 0;
        if (!cats_apv__level_limits(lv, j, &luma, &bits)) {
          rc = -3;
          goto done;
        }
        if (luma >= peak_luma && bits >= peak_bits) {
          st.level_idc = lv;
          st.band_idc = j;
          break;
        }
      }
  if (!st.level_idc) {
    rc = -3;
    goto done;
  }
  for (size_t pos = 0; pos < st.bytes;) {
    size_t len = (size_t)cats_apv__be32(all.p + pos) +4;
    all.p[pos + 17 + shift] = (uint8_t)st.level_idc;
    all.p[pos + 18 + shift] = (uint8_t)(st.band_idc << 5);
    if (shift) {
      all.p[pos + 23] = (uint8_t)st.level_idc;
      all.p[pos + 24] = (uint8_t)(st.band_idc << 5);
    }
    pos += len;
  }
  *out = all.p;
  *out_bytes = st.bytes;
  if (stats) * stats = st;
  all.p = NULL;
  rc = 0;
done: free(raw);
  free(all.p);
  return rc;
}
static inline int cats_apv_encode_format_timed_rate_mp4(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o, const cats_apv_advanced_options *adv, unsigned strength, const cats_apv_rate_config *rate, uint32_t timescale, const uint32_t *durations, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  uint8_t *raw = NULL;
  size_t n = 0;
  cats_apv_stats st;
  int rc;
  if (!out || !out_bytes)return -1;
  rc = cats_apv_encode_format_timed_rate(src, samples, frames, c, chroma, depth, o, adv, strength, rate, timescale, durations, &raw, &n, &st);
  if (!rc)rc = cats_apv_mux_mp4_timed(raw, n, timescale, durations, frames, out, out_bytes, NULL);
  free(raw);
  if (!rc && stats) * stats = st;
  return rc;
}
/* Direct native encoder + lossless container packaging. stats->bytes is the
 * raw APV byte count, out_bytes is the complete MP4 file size. */
static inline int cats_apv_encode_format_mp4(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o, const cats_apv_advanced_options *adv, unsigned strength, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  uint8_t *raw = NULL;
  size_t bytes = 0;
  cats_apv_stats st;
  int rc;
  if (!c || !out || !out_bytes)return -1;
  rc = cats_apv_encode_format_rdo(src, samples, frames, c, chroma, depth, o, adv, strength, &raw, &bytes, &st);
  if (!rc)rc = cats_apv_mux_mp4(raw, bytes, c->fps_num, c->fps_den, out, out_bytes, NULL);
  free(raw);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_apv_encode_format_rate_mp4(const uint16_t *src, size_t samples, size_t frames, const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o, const cats_apv_advanced_options *adv, unsigned strength, const cats_apv_rate_config *rate, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  uint8_t *raw = NULL;
  size_t bytes = 0;
  cats_apv_stats st;
  int rc;
  if (!c || !out || !out_bytes)return -1;
  rc = cats_apv_encode_format_rate(src, samples, frames, c, chroma, depth, o, adv, strength, rate, &raw, &bytes, &st);
  if (!rc)rc = cats_apv_mux_mp4(raw, bytes, c->fps_num, c->fps_den, out, out_bytes, NULL);
  free(raw);
  if (!rc && stats) * stats = st;
  return rc;
}
/* v1460: incremental primary picture encoder. No frame history is needed by
 * APV. An explicit level/band keeps the configuration stable without looking
 * ahead. Borrowed option arrays/metadata must remain immutable and valid until
 * the last push. State and output arguments are unchanged on any error.
 * burst_bytes=0 exactly preserves the v1459 per-interval rate algorithm.
 * A nonzero burst permits spending saved whole bytes from earlier intervals;
 * credits start at zero, are bounded, and never exceed the independent RFC
 * level/band and application per-AU limits. This is NOT normative HRD/VBV. */
typedef struct {
  cats_apv_config config;
  cats_apv_options options;
  cats_apv_advanced_options advanced;
  cats_apv_rate_config rate;
  unsigned chroma, depth, strength, fragmented, initialized;
  uint32_t timescale, frames;
  size_t frame_samples, burst_bytes;
  uint64_t ticks, phase, credit, rate_phase;
  unsigned previous_distance;
} cats_apv_stream;
static inline int cats_apv_stream_init(cats_apv_stream *s, const cats_apv_config *c, unsigned chroma, unsigned depth, const cats_apv_options *o, const cats_apv_advanced_options *adv, unsigned strength, const cats_apv_rate_config *rate, uint32_t timescale, unsigned fragmented, size_t burst_bytes)
{
  cats_apv_stream t;
  cats_apv__info a;
  cats_apv_config cfg;
  size_t extra;
  uint64_t luma, bps;
  if (!s || !c || !rate || !timescale || timescale > 1000000u || fragmented > 1 || strength > 8 || !rate->level_idc || rate->constant_au > 1 || !cats_apv__level_limits(rate->level_idc, rate->band_idc, &luma, &bps) || burst_bytes >= UINT32_MAX)return -1;
  if (burst_bytes && (!rate->target_bps || rate->target_bps > bps || rate->constant_au))return -1;
  if (rate->constant_au && (!rate->target_bps || rate->target_bps > bps))return -1;
  cfg = *c;
  cfg.fps_num = 30;
  cfg.fps_den = 1;
  if (!cats_apv__layout_format(&cfg, &a, chroma, depth) || !cats_apv__options_valid(o, &a))return -1;
  /* The actual interval cap is checked before each push. */
  if (!cfg.max_frame_bytes)cfg.max_frame_bytes = UINT32_MAX - 1u;
  if (!cats_apv__advanced_valid(&cfg, adv, &extra))return -1;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  if (o)t.options = *o;
  if (adv)t.advanced = *adv;
  t.rate = *rate;
  t.chroma = chroma;
  t.depth = depth;
  t.strength = strength;
  t.fragmented = fragmented;
  t.timescale = timescale;
  t.frame_samples = a.samples;
  t.burst_bytes = burst_bytes;
  t.initialized = 1;
  *s = t;
  return 0;
}
/* Append one sync sample, with explicit duration and size, relative moof
 * addressing and a 64-bit decode time. Each output is an independent media
 * segment when preceded by the initial ftyp/moov. */
static inline int cats_apv__fragment(cats_apv__buf *b, const uint8_t *raw, size_t n, uint32_t sequence, uint64_t ticks, uint32_t duration)
{
  size_t moof, box, traf, offset;
  if (!raw || !n || n >= UINT32_MAX || !sequence || !duration || b->bad)return 0;
  moof = cats_apv__mp4box(b, "moof");
  box = cats_apv__mp4box(b, "mfhd");
  cats_apv__mp4u(b, 0);
  cats_apv__mp4u(b, sequence);
  cats_apv__mp4end(b, box);
  traf = cats_apv__mp4box(b, "traf");
  box = cats_apv__mp4box(b, "tfhd");
  cats_apv__mp4u(b, 0x020000);
  cats_apv__mp4u(b, 1);
  cats_apv__mp4end(b, box);
  box = cats_apv__mp4box(b, "tfdt");
  cats_apv__mp4u(b, 0x01000000);
  cats_apv__mp4u64(b, ticks);
  cats_apv__mp4end(b, box);
  box = cats_apv__mp4box(b, "trun");
  cats_apv__mp4u(b, 0x000301);
  cats_apv__mp4u(b, 1);
  offset = b->bits / 8;
  cats_apv__mp4u(b, 0);
  cats_apv__mp4u(b, duration);
  cats_apv__mp4u(b, (uint32_t)n);
  cats_apv__mp4end(b, box);
  cats_apv__mp4end(b, traf);
  cats_apv__mp4end(b, moof);
  if (b->bad || b->bits / 8 - moof > 0x7fffffffu-16u)return 0;
  cats_apv__patch(b, offset, b->bits / 8 - moof + 16);
  cats_apv__mp4u(b, 1);
  cats_apv__bytes(b, (const uint8_t*)"mdat", 4);
  cats_apv__mp4u64(b, (uint64_t)n + 16);
  cats_apv__bytes(b, raw, n);
  return !b->bad;
}
/* Input is exactly one planar uint16 frame. In fragmented mode first success
 * returns init + media segment, later calls return just moof + mdat. Outputs
 * are owned by caller; stats describe one raw AU, not container overhead. */
static inline int cats_apv_stream_push(cats_apv_stream *s, const uint16_t *src, size_t samples, uint32_t duration, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats)
{
  cats_apv_stream t;
  cats_apv_config cfg;
  cats_apv_rate_config rate;
  cats_apv_stats st;
  cats_apv__buf b = {NULL, 0, 0, 0};
  uint8_t *raw = NULL,*init = NULL;
  size_t n = 0, ni = 0, cap;
  uint64_t available = 0;
  int rc;
  if (!s || s->initialized != 1 || !src || samples != s->frame_samples || !out || !out_bytes || !duration || s->frames == UINT32_MAX || s->ticks > UINT64_MAX - duration)return -1;
  t = *s;
  cfg = t.config;
  cfg.fps_num = t.timescale;
  cfg.fps_den = duration;
  rate = t.rate;
  if (t.burst_bytes) {
    /* RFC limit and caller cap remain hard even when saved credit is spent. */
    rate.target_bps = 0;
    rate.constant_au = 0;
    rc = cats_apv_rate_frame_limit(&cfg, &rate, &cap);
    if (rc)return rc;
    uint64_t denom = 8ull * t.timescale, units = t.rate.target_bps * duration + t.rate_phase;
    available = units / denom + t.credit;
    t.rate_phase = units % denom;
    if (available < cap)cap = (size_t)available;
    if (!cap)return -3;
    cfg.max_frame_bytes = cap;
  }
  rc = cats_apv_encode_format_rate(src, samples, 1, &cfg, t.chroma, t.depth, &t.options, &t.advanced, t.strength, &rate, &raw, &n, &st);
  if (rc)return rc;
  if (t.burst_bytes) {
    if (n > available) {
      rc = -3;
      goto done;
    }
    t.credit = available - n;
    if (t.credit > t.burst_bytes)t.credit = t.burst_bytes;
  }
  /* Preserve the previous capture interval (also in the optional AU-info). */
  raw[26 + (t.advanced.au_info ? 27u : 0u)] = (uint8_t)t.previous_distance;
  if (t.advanced.au_info)raw[32] = (uint8_t)t.previous_distance;
  if (t.fragmented) {
    if (!t.frames) {
      rc = cats_apv__mux_timed(raw, n, t.timescale, 0, &duration, 1, 1, &init, &ni, NULL);
      if (rc)goto done;
      cats_apv__bytes(&b, init, ni);
    }
    if (!cats_apv__fragment(&b, raw, n, t.frames + 1, t.ticks, duration)) {
      rc = -2;
      goto done;
    }
  }
  t.phase += (uint64_t)duration * 1000;
  t.previous_distance = (unsigned)(t.phase / t.timescale);
  t.phase %= t.timescale;
  t.ticks += duration;
  t.frames++;
  if (t.fragmented) {
    *out = b.p;
    *out_bytes = b.bits / 8;
    b.p = NULL;
  } else {
    *out = raw;
    *out_bytes = n;
    raw = NULL;
  }
  *s = t;
  if (stats) * stats = st;
  rc = 0;
done: free(raw);
  free(init);
  free(b.p);
  return rc;
}
/* v1739: opt-in measured picture refinement, with no change to the v1460
 * state layout. Every trial starts from the same committed stream state.
 * Score visible reconstructed samples, including alpha (APV is lossy).
 * Existing rate/level limits and fixed-AU padding apply to every candidate. */
typedef struct {
  unsigned trials;       /* 1..32 extra native encode attempts */
  unsigned use_budget;   /* 0: baseline AU ceiling; 1: explicit rate/cap */
  unsigned tile_mask;    /* bits 0..2: 16x8, 32x16, 64x32 MB */
  unsigned components;   /* 1: also explore component QP offsets */
} cats_apv_pixel_config_v1739;
typedef struct {
  uint64_t baseline_sse, selected_sse;
  size_t baseline_bytes;
  unsigned attempts, decoded_candidates, selected_qp, selected_strength;
  unsigned selected_tile_width_mbs, selected_tile_height_mbs;
  int selected_offsets[4];
} cats_apv_pixel_stats_v1739;
static inline int cats_apv__score_v1739(const uint8_t *p, size_t n, const uint16_t *src, size_t samples, uint64_t *score)
{
  uint16_t *dec = NULL;
  size_t count = 0, used = 0;
  uint64_t e = 0;
  int rc = cats_apv_decode_primary_au(p, n, samples, &dec, &count, &used, NULL);
  if (rc || count != samples || used != n) {
    free(dec);
    return -2;
  }
  for (size_t i = 0; i < count; i++) {
    int64_t d = (int64_t)src[i] - dec[i];
    e += (uint64_t)(d * d);
  }
  free(dec);
  *score = e;
  return 0;
}
static inline int cats_apv_stream_push_pixels_v1739(cats_apv_stream *s, const uint16_t *src, size_t samples, uint32_t duration, const cats_apv_pixel_config_v1739 *opt, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats, cats_apv_pixel_stats_v1739 *pixels)
{
  cats_apv_stream base, best, trial;
  cats_apv_stats st, bestst;
  cats_apv_pixel_stats_v1739 ps;
  cats_apv__buf b = {NULL, 0, 0, 0};
  uint8_t *raw = NULL,*cand = NULL,*init = NULL;
  size_t n = 0, cn = 0, ni = 0;
  unsigned maxq, geometry, component_count;
  uint64_t e;
  int rc;
  /* Candidate list is deterministic. Baseline is always retained as fallback.
   * Type 0: geometry, 1: requested QP, 2: RDO strength, 3: offsets. */
  static const int plan[][3] = {
    {0, 0, 0}, {0, 1, 0}, {0, 2, 0}, {1, -4, 0}, {1, 4, 0}, {2, 0, 0}, {2, 2, 0},
    {3, -3, 0}, {3, 3, 0}, {3, -3, 1}, {3, 3, 1}, {1, -1, 0}, {1, 1, 0}, {2, 1, 0},
    {1, -8, 0}, {1, 8, 0}, {2, 4, 0}, {3, -6, 0}, {3, 6, 0}, {3, -3, 2}, {3, 3, 2},
    {1, -2, 0}, {1, 2, 0}, {2, 8, 0}, {0, 0, -4}, {0, 1, -4}, {0, 2, -4},
    {0, 0, 4}, {0, 1, 4}, {0, 2, 4}, {1, -12, 0}, {1, 12, 0}
  };
  static const unsigned tw[] = {16, 32, 64}, th[] = {8, 16, 32};
  if (!s || !opt || !src || !out || !out_bytes || !opt->trials || opt->trials > 32 || opt->use_budget > 1 || opt->tile_mask > 7 || opt->components > 1)return -1;
  base = *s;
  base.fragmented = 0;
  best = base;
  rc = cats_apv_stream_push(&best, src, samples, duration, &raw, &n, &bestst);
  if (rc)return rc;
  memset(&ps, 0, sizeof(ps));
  rc = cats_apv__score_v1739(raw, n, src, samples, &ps.baseline_sse);
  if (rc)goto done;
  ps.selected_sse = ps.baseline_sse;
  ps.baseline_bytes = n;
  ps.selected_qp = base.config.qp;
  ps.selected_strength = base.strength;
  ps.selected_tile_width_mbs = base.config.tile_width_mbs ? base.config.tile_width_mbs : 32;
  ps.selected_tile_height_mbs = base.config.tile_height_mbs ? base.config.tile_height_mbs : 16;
  memcpy(ps.selected_offsets, base.options.qp_offset, sizeof(ps.selected_offsets));
  maxq = 51 + 6 * (base.depth - 8);
  component_count = base.chroma == 0 ? 1 : base.chroma == 4 ? 4 : 3;
  geometry = base.options.tile_qp_offsets ? 0 : opt->tile_mask;
  for (size_t k = 0; k < sizeof(plan) / sizeof(plan[0]) && ps.attempts < opt->trials; k++) {
    int type = plan[k][0], v = plan[k][1], other = plan[k][2], q = (int)base.config.qp;
    trial = base;
    if (type == 0) {
      if (!(geometry & (1u << v)))continue;
      trial.config.tile_width_mbs = tw[v];
      trial.config.tile_height_mbs = th[v];
      q += other;
      if (tw[v] == (base.config.tile_width_mbs ? base.config.tile_width_mbs : 32) && th[v] == (base.config.tile_height_mbs ? base.config.tile_height_mbs : 16) && !other)continue;
    } else if (type == 1)q += v;
    else if (type == 2) {
      if ((unsigned)v == base.strength)continue;
      trial.strength = (unsigned)v;
    } else {
      if (!opt->components || component_count == 1 || (other == 2 && component_count != 4))continue;
      /* Offset a single group while balancing the other channels. Existing
       * application offsets are the center of the search, not overwritten. */
      for (unsigned c = 0; c < component_count; c++) {
        int d = other == 0 ? (c == 0 ? v : -v / 2) : other == 1 ? ((c == 1 || c == 2) ? v : -v / 2) : (c == 3 ? v : -v / 2);
        int z = base.options.qp_offset[c] + d;
        trial.options.qp_offset[c] = z < -75 ? -75 : z > 75 ? 75 : z;
      }
    }
    if (q < 0)q = 0;
    if (q > (int)maxq)q = (int)maxq;
    trial.config.qp = (unsigned)q;
    if (type == 1 && trial.config.qp == base.config.qp)continue;
    /* Preserve the original caller budget as well as saved-credit limits.
     * With no explicit budget, the budget policy also uses baseline size. */
    if (!opt->use_budget || (!base.rate.target_bps && !base.config.max_frame_bytes && !base.advanced.fixed_au_bytes)) {
      if (!trial.config.max_frame_bytes || trial.config.max_frame_bytes > ps.baseline_bytes)trial.config.max_frame_bytes = ps.baseline_bytes;
    }
    ps.attempts++;
    rc = cats_apv_stream_push(&trial, src, samples, duration, &cand, &cn, &st);
    if (rc == -3 || rc == -1) {
      free(cand);
      cand = NULL;
      continue;
    }
    if (rc)goto done;
    rc = cats_apv__score_v1739(cand, cn, src, samples, &e);
    if (rc)goto done;
    ps.decoded_candidates++;
    if ((opt->use_budget || cn <= ps.baseline_bytes) && (e < ps.selected_sse || (e == ps.selected_sse && cn < n))) {
      free(raw);
      raw = cand;
      cand = NULL;
      n = cn;
      best = trial;
      bestst = st;
      ps.selected_sse = e;
      ps.selected_qp = trial.config.qp;
      ps.selected_strength = trial.strength;
      ps.selected_tile_width_mbs = trial.config.tile_width_mbs ? trial.config.tile_width_mbs : 32;
      ps.selected_tile_height_mbs = trial.config.tile_height_mbs ? trial.config.tile_height_mbs : 16;
      memcpy(ps.selected_offsets, trial.options.qp_offset, sizeof(ps.selected_offsets));
    }
    free(cand);
    cand = NULL;
  }
  /* Package only the winning AU. Restore persistent controls: geometry,
   * offsets and requested QP changes are local to this picture. */
  best.config = s->config;
  best.options = s->options;
  best.strength = s->strength;
  best.fragmented = s->fragmented;
  if (s->fragmented) {
    if (!s->frames) {
      rc = cats_apv__mux_timed(raw, n, s->timescale, 0, &duration, 1, 1, &init, &ni, NULL);
      if (rc)goto done;
      cats_apv__bytes(&b, init, ni);
    }
    if (!cats_apv__fragment(&b, raw, n, s->frames + 1, s->ticks, duration)) {
      rc = -2;
      goto done;
    }
    *out = b.p;
    *out_bytes = b.bits / 8;
    b.p = NULL;
  } else {
    *out = raw;
    *out_bytes = n;
    raw = NULL;
  }
  *s = best;
  if (stats) * stats = bestst;
  if (pixels) * pixels = ps;
  rc = 0;
done: free(raw);
  free(cand);
  free(init);
  free(b.p);
  return rc;
}

/* v1771: measured picture quantization-matrix selection. All matrices are
 * component-major 8x8 raster order and use the existing RFC 9924 syntax.
 * The caller's matrix (or implicit flat 16) is the baseline. No candidate
 * state or stack matrix pointer escapes the call. */
typedef struct {
  unsigned preset_mask; /* bits 0..3: implicit flat, low/high freq, component */
  unsigned use_budget;  /* 0: no larger than baseline; 1: explicit rate/cap */
  const uint8_t *custom_matrix;
  size_t custom_bytes; /* optional candidate 5 */
} cats_apv_matrix_config_v1771;
typedef struct {
  unsigned attempted_mask, valid_mask, selected; /* bit/id 0: baseline; 1..4 presets; 5 custom */
  uint64_t sse[6];
  size_t bytes[6]; /* valid only where valid_mask has a bit */
} cats_apv_matrix_report_v1771;
/* Returns 0 for a valid explicit preset (2..4). Preset 1 is implicit flat
 * and must omit the matrix flag, saving 64 bytes per component. */
static inline int cats_apv_matrix_preset_v1771(unsigned preset, unsigned chroma, uint8_t *matrix, size_t bytes)
{
  unsigned nc = chroma == 0 ? 1 : chroma == 4 ? 4 : chroma == 2 || chroma == 3 ? 3 : 0;
  if (!matrix || !nc || bytes != 64u * nc || preset < 2 || preset > 4)return -1;
  for (unsigned k = 0; k < nc; k++)for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
        unsigned f = x + y, v = 16;
        if (preset == 2)v = 8u+2u * f; /* protect DC and low frequencies */
        else if (preset == 3)v = 30u-(3u * f) / 2u; /* give high frequencies relatively finer steps */
        else v = (k == 1 || k == 2) ? 24u : 12u; /* preserve luma and alpha relative to chroma */
        matrix[k * 64u+y * 8u+x] = (uint8_t)v;
      }
  return 0;
}
static inline int cats_apv_stream_push_matrix_v1771(cats_apv_stream *s, const uint16_t *src, size_t samples, uint32_t duration, const cats_apv_matrix_config_v1771 *opt, uint8_t **out, size_t *out_bytes, cats_apv_stats *stats, cats_apv_matrix_report_v1771 *report)
{
  cats_apv_stream base, best, trial;
  cats_apv_stats bestst, st;
  cats_apv_matrix_report_v1771 r;
  cats_apv__buf b = {NULL, 0, 0, 0};
  uint8_t matrix[256],*raw = NULL,*cand = NULL,*init = NULL;
  size_t n = 0, cn = 0, ni = 0, mb;
  unsigned mask;
  int rc = 0, have = 0;
  if (!s || s->initialized != 1 || !src || !out || !out_bytes || !opt || opt->preset_mask > 15 || opt->use_budget > 1)return -1;
  mb = 64u * (s->chroma == 0 ? 1u : s->chroma == 4 ? 4u : 3u);
  if (opt->custom_matrix) {
    if (opt->custom_bytes != mb)return -1;
    for (size_t i = 0; i < mb; i++)if (!opt->custom_matrix[i])return -1;
  } else if (opt->custom_bytes)return -1;
  memset(&r, 0, sizeof(r));
  base = *s;
  base.fragmented = 0;
  mask = 1u | (opt->preset_mask << 1) | (opt->custom_matrix ? 32u : 0u);
  for (unsigned i = 0; i < 6; i++)if (mask & (1u << i)) {
      trial = base;
      if (i == 1) {
        trial.options.quant_matrices = NULL;
        trial.options.quant_matrix_bytes = 0;
      } else if (i >= 2 && i <= 4) {
        if (cats_apv_matrix_preset_v1771(i, base.chroma, matrix, mb)) {
          rc = -1;
          goto done;
        }
        trial.options.quant_matrices = matrix;
        trial.options.quant_matrix_bytes = mb;
      } else if (i == 5) {
        trial.options.quant_matrices = opt->custom_matrix;
        trial.options.quant_matrix_bytes = mb;
      }
      if (i && (r.valid_mask & 1u) && (!opt->use_budget || (!base.rate.target_bps && !base.config.max_frame_bytes && !base.advanced.fixed_au_bytes))) {
        if (!trial.config.max_frame_bytes || trial.config.max_frame_bytes > r.bytes[0])trial.config.max_frame_bytes = r.bytes[0];
      }
      r.attempted_mask |= 1u << i;
      rc = cats_apv_stream_push(&trial, src, samples, duration, &cand, &cn, &st);
      /* Only a true budget failure may be rescued. Invalid source/options and
       * allocation failures remain hard failures. Never skip an invalid input. */
      if (rc == -3) {
        if (!i && !opt->use_budget)goto done;
        continue;
      }
      if (rc)goto done;
      rc = cats_apv__score_v1739(cand, cn, src, samples, &r.sse[i]);
      if (rc)goto done;
      r.valid_mask |= 1u << i;
      r.bytes[i] = cn;
      if (!have || r.sse[i] < r.sse[r.selected] || (r.sse[i] == r.sse[r.selected] && cn < n)) {
        free(raw);
        raw = cand;
        cand = NULL;
        n = cn;
        best = trial;
        bestst = st;
        r.selected = i;
        have = 1;
      }
      free(cand);
      cand = NULL;
    }
  if (!have) {
    rc = -3;
    goto done;
  }
  /* Restore persistent controls including the caller's original pointers. */
  best.config = s->config;
  best.options = s->options;
  best.fragmented = s->fragmented;
  if (s->fragmented) {
    if (!s->frames) {
      rc = cats_apv__mux_timed(raw, n, s->timescale, 0, &duration, 1, 1, &init, &ni, NULL);
      if (rc)goto done;
      cats_apv__bytes(&b, init, ni);
    }
    if (!cats_apv__fragment(&b, raw, n, s->frames + 1, s->ticks, duration)) {
      rc = -2;
      goto done;
    }
    *out = b.p;
    *out_bytes = b.bits / 8;
    b.p = NULL;
  } else {
    *out = raw;
    *out_bytes = n;
    raw = NULL;
  }
  *s = best;
  if (stats) * stats = bestst;
  if (report) * report = r;
  rc = 0;
done: free(raw);
  free(cand);
  free(init);
  free(b.p);
  return rc;
}
/* Native input adapter for common planar video. Input chroma codes use APV
 * numbering except 1 = input-only 4:2:0. Samples are unshifted unsigned codes.
 * Output is 400/422/444/4444; 420 is promoted to 422 by replicating each
 * chroma row twice (no implicit colorspace/range conversion). Depth increase
 * shifts codes left; reduction rounds to nearest and clips to legal range.
 * All inputs are validated before any output is written. Buffers must not alias.
 * Width must be even for 420/422; odd heights use ceil(h/2) source rows. */
static inline int cats_apv_convert_planar_v1771(const uint16_t *src, size_t samples, unsigned width, unsigned height, unsigned src_chroma, unsigned src_depth, unsigned dst_depth, uint16_t *dst, size_t capacity, size_t *written)
{
  size_t y, c, need, inneed;
  unsigned nc = src_chroma == 0 ? 1u : src_chroma == 4 ? 4u : 3u;
  if (!src || !dst || !written || !width || !height || width > 8192 || height > 8192 || src_chroma > 4 || src_depth < 8 || src_depth > 16 || dst_depth < 10 || dst_depth > 12 || (src_chroma == 0 && dst_depth != 10) || ((src_chroma == 1 || src_chroma == 2) && (width & 1)))return -1;
  y = (size_t)width * height;
  c = (src_chroma == 1 || src_chroma == 2) ? y / 2u : y;
  need = y + c * (nc - 1u);
  inneed = src_chroma == 1 ? y + (size_t)width * ((height + 1u) / 2u) : need;
  if (samples != inneed || capacity < need)return -1;
  for (size_t i = 0; i < inneed; i++)if (src[i] > ((1u << src_depth) -1u))return -1;
  for (unsigned k = 0; k < nc; k++) {
    unsigned pw = k && (src_chroma == 1 || src_chroma == 2) ? width / 2u : width;
    size_t ph = k && src_chroma == 1 ? (height + 1u) / 2u : height, so = k ? y + (k - 1u) * (size_t)pw * ph : 0, doff = k ? y + (k - 1u) * c : 0;
    for (unsigned row = 0; row < height; row++)for (unsigned x = 0; x < pw; x++) {
        unsigned v = src[so + (size_t)(k && src_chroma == 1 ? row / 2u : row) * pw + x];
        if (src_depth < dst_depth)v <<= dst_depth - src_depth;
        else if (src_depth > dst_depth) {
          unsigned shift = src_depth - dst_depth;
          v = (v + (1u << (shift-1u)))>>shift;
          if (v >= (1u << dst_depth))v = (1u << dst_depth) -1u;
        }
        dst[doff + (size_t)row * pw + x] = (uint16_t)v;
      }
  }
  *written = need;
  return 0;
}

/* Bounded ISO BMFF box walker; sizes include header, including largesize. */
typedef struct {
  const uint8_t *p;
  size_t n;
  uint32_t tag;
} cats_apv__box;
#define CATS_APV__TAG(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
static inline int cats_apv__nextbox(const uint8_t *p, size_t n, size_t *at, cats_apv__box *b)
{
  size_t left, head = 8;
  uint64_t len;
  if (*at > n)return -1;
  left = n - *at;
  if (!left)return 0;
  if (left < 8)return -1;
  p += *at;
  len = cats_apv__be32(p);
  b->tag = cats_apv__be32(p + 4);
  if (len == 1) {
    if (left < 16)return -1;
    len = cats_apv__be64(p + 8);
    head = 16;
  } else if (!len)len = left;
  if (len < head || len > left)return -1;
  b->p = p + head;
  b->n = (size_t)len - head;
  *at += (size_t)len;
  return 1;
}
/* Returns -1 on malformed or duplicate box, 0 if absent, 1 if unique. */
static inline int cats_apv__getbox(const cats_apv__box *parent, uint32_t tag, cats_apv__box *dst)
{
  size_t pos = 0;
  cats_apv__box b;
  int r, found = 0;
  while ((r = cats_apv__nextbox(parent->p, parent->n, &pos, &b)) > 0)if (b.tag == tag) {
      if (found)return -1;
      *dst = b;
      found = 1;
    }
  return r < 0 ? -1 : found;
}
static inline int cats_apv__mp4records(const cats_apv__box *conf, cats_apv_picture_info *records, uint8_t *ignore, unsigned *count, unsigned w, unsigned h)
{
  size_t pos = 8;
  const uint8_t *p = conf->p;
  unsigned nr;
  /* Only a primary-picture configuration entry is supported. */
  if (conf->n < 8 || cats_apv__be32(p) || p[4] != 1 || p[5] != 1 || p[6] != 1 || !p[7])return 0;
  nr = p[7];
  for (unsigned i = 0; i < nr; i++) {
    cats_apv_picture_info *r = records + i;
    unsigned flags;
    if (conf->n - pos < 14)return 0;
    flags = p[pos];
    if (flags & 252)return 0;
    memset(r, 0, sizeof(*r));
    ignore[i] = (uint8_t)(flags & 1);
    r->color_present = (flags >> 1) & 1;
    r->profile = p[pos + 1];
    r->level_idc = p[pos + 2];
    r->band_idc = p[pos + 3];
    r->width = cats_apv__be32(p + pos + 4);
    r->height = cats_apv__be32(p + pos + 8);
    r->chroma = p[pos + 12] >> 4;
    r->depth = (p[pos + 12] & 15) +8;
    r->capture_time_distance = p[pos + 13];
    if (r->width != w || r->height != h || r->band_idc > 3 || r->level_idc < 30 || r->level_idc > 213 || (r->level_idc % 30 != 0 && r->level_idc % 30 != 3) || !cats_apv_format_valid(r->profile, r->chroma, r->depth) || (i && !cats_apv__same_format(records, r)))return 0;
    pos += 14;
    r->primaries = r->transfer = r->matrix = 2;
    if (r->color_present) {
      if (conf->n - pos < 4 || (p[pos + 3] & 127))return 0;
      r->primaries = p[pos];
      r->transfer = p[pos + 1];
      r->matrix = p[pos + 2];
      r->full_range = p[pos + 3] >> 7;
      pos += 4;
    }
  }
  if (pos != conf->n)return 0;
  *count = nr;
  return 1;
}
/* Find one APV video track. Other tracks are ignored, not copied. A track
 * with multiple sample descriptions is outside this extractor's scope. */
static inline int cats_apv__apvtrack(const cats_apv__box *trak, cats_apv__box *stbl, cats_apv__box *mdhd, cats_apv__box *entry)
{
  cats_apv__box mdia, hdlr, minf, sd, e;
  size_t pos = 8;
  int r;
  if (cats_apv__getbox(trak, CATS_APV__TAG('m', 'd', 'i', 'a'), &mdia) != 1)return -1;
  if (cats_apv__getbox(&mdia, CATS_APV__TAG('h', 'd', 'l', 'r'), &hdlr) != 1 || hdlr.n < 12)return -1;
  if (cats_apv__be32(hdlr.p + 8) != CATS_APV__TAG('v', 'i', 'd', 'e'))return 0;
  if (cats_apv__getbox(&mdia, CATS_APV__TAG('m', 'd', 'h', 'd'), mdhd) != 1 || cats_apv__getbox(&mdia, CATS_APV__TAG('m', 'i', 'n', 'f'), &minf) != 1 || cats_apv__getbox(&minf, CATS_APV__TAG('s', 't', 'b', 'l'), stbl) != 1 || cats_apv__getbox(stbl, CATS_APV__TAG('s', 't', 's', 'd'), &sd) != 1 || sd.n < 8 || cats_apv__be32(sd.p))return -1;
  unsigned n = cats_apv__be32(sd.p + 4), found = 0;
  for (unsigned i = 0; i < n; i++) {
    r = cats_apv__nextbox(sd.p, sd.n, &pos, &e);
    if (r != 1)return -1;
    if (e.tag == CATS_APV__TAG('a', 'p', 'v', '1')) {
      if (found)return -1;
      *entry = e;
      found = 1;
    }
  }
  if (pos != sd.n)return -1;
  if (!found)return 0;
  if (n != 1 || entry->n < 78 || cats_apv__be16(entry->p + 6) != 1)return -1;
  /* Only self-contained media data is accepted. */
  {
    cats_apv__box dinf, dref, url;
    size_t p = 8;
    if (cats_apv__getbox(&minf, CATS_APV__TAG('d', 'i', 'n', 'f'), &dinf) != 1 || cats_apv__getbox(&dinf, CATS_APV__TAG('d', 'r', 'e', 'f'), &dref) != 1 || dref.n < 8 || cats_apv__be32(dref.p) || !cats_apv__be32(dref.p + 4) || cats_apv__nextbox(dref.p, dref.n, &p, &url) != 1 || url.tag != CATS_APV__TAG('u', 'r', 'l', ' ') || url.n != 4 || cats_apv__be32(url.p) != 1)return -1;
  }
  return 1;
}
/* Extract sample bytes without transcoding from a non-fragmented CFR APV
 * track with a single apv1 description. stco/co64 and fixed/variable stsz,
 * multiple chunks and interleaving are accepted; one mdat is required.
 * max_raw_bytes bounds allocation. No presentation edits are applied. */
typedef struct {
  uint32_t timescale;
  uint64_t total_ticks;
  size_t count;
  uint32_t *durations;
} cats_apv_mp4_timing;
static inline int cats_apv__demux_timed(const uint8_t *src, size_t bytes, size_t max_raw_bytes, uint8_t **out, size_t *out_bytes, cats_apv_mp4_info *info, cats_apv_mp4_timing *timing)
{
  cats_apv__box root = {src, bytes, 0}, moov, mdat, b, stbl = {NULL, 0, 0}, mdhd = {NULL, 0, 0}, entry = {NULL, 0, 0}, conf, sz, sc, co, ts, ss;
  cats_apv_picture_info records[255], pi;
  uint8_t ignore[255];
  unsigned nr = 0, w, h, scale, delta = 0, constant, ns, nc, nsc, offset_size, nt;
  size_t pos = 0, media_start, media_end, previous_end = 0, total = 0;
  uint64_t time_count = 0, duration = 0, declared_duration = 0;
  int found = 0, r, rc = -1, variable = 0;
  uint8_t *dst = NULL;
  uint32_t *durations = NULL;
  cats_apv_mp4_info mi;
  if (!src || !bytes || !max_raw_bytes || !out || !out_bytes)return -1;
  if (cats_apv__getbox(&root, CATS_APV__TAG('m', 'o', 'o', 'v'), &moov) != 1 || cats_apv__getbox(&root, CATS_APV__TAG('m', 'd', 'a', 't'), &mdat) != 1 || cats_apv__getbox(&root, CATS_APV__TAG('m', 'o', 'o', 'f'), &b) != 0)return -1;
  media_start = (size_t)(mdat.p - src);
  media_end = media_start + mdat.n;
  if (cats_apv__getbox(&moov, CATS_APV__TAG('m', 'v', 'e', 'x'), &b) != 0)return -1;
  while ((r = cats_apv__nextbox(moov.p, moov.n, &pos, &b)) > 0)if (b.tag == CATS_APV__TAG('t', 'r', 'a', 'k')) {
      cats_apv__box s, m, e;
      int t = cats_apv__apvtrack(&b, &s, &m, &e);
      if (t < 0)return -1;
      if (t) {
        if (found)return -1;
        stbl = s;
        mdhd = m;
        entry = e;
        found = 1;
      }
    }
  if (r < 0 || !found)return -1;
  w = cats_apv__be16(entry.p + 24);
  h = cats_apv__be16(entry.p + 26);
  {
    cats_apv__box children = {entry.p + 78, entry.n - 78, 0};
    if (!w || !h || cats_apv__getbox(&children, CATS_APV__TAG('a', 'p', 'v', 'C'), &conf) != 1 || !cats_apv__mp4records(&conf, records, ignore, &nr, w, h))return -1;
  }
  if (mdhd.n < 24)return -1;
  if (cats_apv__be32(mdhd.p) == 0) {
    scale = cats_apv__be32(mdhd.p + 12);
    declared_duration = cats_apv__be32(mdhd.p + 16);
  } else if (cats_apv__be32(mdhd.p) == 0x01000000 && mdhd.n >= 36) {
    scale = cats_apv__be32(mdhd.p + 20);
    declared_duration = cats_apv__be64(mdhd.p + 24);
  } else return -1;
  if (!scale)return -1;
  if (cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 's', 'z'), &sz) != 1 || sz.n < 12 || cats_apv__be32(sz.p) || cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 's', 'c'), &sc) != 1 || sc.n < 8 || cats_apv__be32(sc.p) || cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 't', 's'), &ts) != 1 || ts.n < 8 || cats_apv__be32(ts.p) || cats_apv__getbox(&stbl, CATS_APV__TAG('c', 't', 't', 's'), &b) != 0)return -1;
  constant = cats_apv__be32(sz.p + 4);
  ns = cats_apv__be32(sz.p + 8);
  nsc = cats_apv__be32(sc.p + 4);
  nt = cats_apv__be32(ts.p + 4);
  if (!ns || !nsc || !nt || (!constant && ((sz.n - 12) % 4 || ns != (sz.n - 12) / 4)) || (constant && sz.n != 12) || (sc.n - 8) % 12 || nsc != (sc.n - 8) / 12 || (ts.n - 8) % 8 || nt != (ts.n - 8) / 8 || ns > mdat.n / 8)return -1;
  for (unsigned i = 0; i < nt; i++) {
    const uint8_t *p = ts.p + 8 + (size_t)i * 8;
    unsigned cnt = cats_apv__be32(p), d = cats_apv__be32(p + 4);
    if (!cnt || !d)return -1;
    if (i && d != delta) {
      if (!timing)return -1;
      variable = 1;
    }
    delta = d;
    time_count += cnt;
    if (time_count > ns)return -1;
    duration += (uint64_t)cnt * d;
  }
  if (time_count != ns || (timing && duration != declared_duration))return -1;
  r = cats_apv__getbox(&stbl, CATS_APV__TAG('c', 'o', '6', '4'), &co);
  if (r < 0)return -1;
  if (r) {
    offset_size = 8;
    if (cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 'c', 'o'), &b) != 0)return -1;
  } else {
    offset_size = 4;
    if (cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 'c', 'o'), &co) != 1)return -1;
  }
  if (co.n < 8 || cats_apv__be32(co.p))return -1;
  nc = cats_apv__be32(co.p + 4);
  if (!nc || (co.n - 8) % offset_size || nc != (co.n - 8) / offset_size || nc > ns || nsc > nc)return -1;
  r = cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 's', 's'), &ss);
  if (r < 0)return -1;
  if (r) {
    if (ss.n < 8 || cats_apv__be32(ss.p) || cats_apv__be32(ss.p + 4) != ns || (ss.n - 8) % 4 || (ss.n - 8) / 4 != ns)return -1;
    for (unsigned i = 0; i < ns; i++)if (cats_apv__be32(ss.p + 8 + (size_t)i * 4) != i + 1)return -1;
  }
  for (unsigned i = 0; i < nsc; i++) {
    const uint8_t *p = sc.p + 8 + (size_t)i * 12;
    unsigned start = cats_apv__be32(p);
    if (!start || start > nc || (!i && start != 1) || (i && start <= cats_apv__be32(p - 12)) || !cats_apv__be32(p + 4) || cats_apv__be32(p + 8) != 1)return -1;
  }
  /* Two passes: validate every sample and compute exact allocation before copy. */
  for (unsigned pass = 0; pass < 2; pass++) {
    unsigned idx = 0, map = 0;
    size_t written = 0;
    previous_end = media_start;
    for (unsigned j = 0; j < nc; j++) {
      const uint8_t *p = co.p + 8 + (size_t)j * offset_size;
      uint64_t off = offset_size == 8 ? cats_apv__be64(p) : cats_apv__be32(p);
      size_t at;
      if (off < previous_end || off > media_end)goto done;
      at = (size_t)off;
      if (map + 1 < nsc && cats_apv__be32(sc.p + 8 + (size_t)(map + 1) * 12) == j + 1)map++;
      unsigned count = cats_apv__be32(sc.p + 12 + (size_t)map * 12);
      if (count > ns - idx)goto done;
      for (unsigned k = 0; k < count; k++, idx++) {
        size_t n = constant ? constant : cats_apv__be32(sz.p + 12 + (size_t)idx * 4), used;
        unsigned t;
        if (n < 8 || n > media_end - at || written > max_raw_bytes || n > max_raw_bytes - written)goto done;
        if (!pass) {
          if (!cats_apv__au_header(src + at, n, &used, &pi) || used != n)goto done;
          for (t = 0; t < nr; t++)if (cats_apv__same_record(records + t, &pi, ignore[t]))break;
          if (t == nr)goto done;
        } else {
          if (written > total || n > total - written)goto done;
          memcpy(dst + written, src + at, n);
        }
        written += n;
        at += n;
      }
      previous_end = at;
    }
    if (idx != ns)goto done;
    if (!pass) {
      total = written;
      dst = (uint8_t*)malloc(total);
      if (!dst) {
        rc = -2;
        goto done;
      }
    } else if (written != total)goto done;
  }
  if (timing) {
    size_t at = 0;
#if SIZE_MAX <= UINT32_MAX
    if (ns > SIZE_MAX / sizeof(*durations)) {
      rc = -2;
      goto done;
    }
#endif
    durations = (uint32_t*)malloc((size_t)ns * sizeof(*durations));
    if (!durations) {
      rc = -2;
      goto done;
    }
    for (unsigned i = 0; i < nt; i++) {
      const uint8_t *p = ts.p + 8 + (size_t)i * 8;
      unsigned cnt = cats_apv__be32(p), d = cats_apv__be32(p + 4);
      for (unsigned j = 0; j < cnt; j++)durations[at++] = d;
    }
  }
  mi.width = w;
  mi.height = h;
  mi.chroma = records[0].chroma;
  mi.depth = records[0].depth;
  mi.fps_num = scale;
  mi.fps_den = variable ? 0 : delta;
  mi.frames = ns;
  mi.raw_bytes = total;
  *out = dst;
  *out_bytes = total;
  if (info) * info = mi;
  if (timing) {
    timing->timescale = scale;
    timing->total_ticks = duration;
    timing->count = ns;
    timing->durations = durations;
    durations = NULL;
  }
  dst = NULL;
  rc = 0;
done: free(durations);
  free(dst);
  return rc;
}
/* CFR legacy extractor keeps rejecting VFR. Timed extractor returns an
 * owned duration array in addition to raw bytes; free both on success.
 * Timing describes the media decode timeline, not presentation edits. */
static inline int cats_apv_demux_mp4(const uint8_t *src, size_t bytes, size_t max_raw_bytes, uint8_t **out, size_t *out_bytes, cats_apv_mp4_info *info)
{
  return cats_apv__demux_timed(src, bytes, max_raw_bytes, out, out_bytes, info, NULL);
}
static inline int cats_apv_demux_mp4_timed(const uint8_t *src, size_t bytes, size_t max_raw_bytes, uint8_t **out, size_t *out_bytes, cats_apv_mp4_info *info, cats_apv_mp4_timing *timing)
{
  if (!timing)return -1;
  return cats_apv__demux_timed(src, bytes, max_raw_bytes, out, out_bytes, info, timing);
}
/* For the deliberately limited fragmented profile, do not silently ignore
 * extra sample-group, encryption, or addressing boxes with new semantics. */
static inline int cats_apv__exact_children(const cats_apv__box *parent, unsigned expected)
{
  size_t pos = 0;
  unsigned count = 0;
  cats_apv__box b;
  int r;
  while ((r = cats_apv__nextbox(parent->p, parent->n, &pos, &b)) > 0) {
    if (++count > expected)return 0;
  }
  return r == 0 && count == expected;
}
/* v1460 bounded extractor for single-track fragmented primary APV.
 * Accepts the emitted profile: empty init tables, one traf/trun per moof,
 * explicit per-sample durations/sizes, default-base-is-moof, contiguous
 * decode timestamps and one immediately following mdat. No edits, hybrid
 * tables, encryption, other tracks or arbitrary fragment layouts. */
static inline int cats_apv_demux_fmp4_timed(const uint8_t *src, size_t bytes, size_t max_raw_bytes, uint8_t **out, size_t *out_bytes, cats_apv_mp4_info *info, cats_apv_mp4_timing *timing)
{
  cats_apv__box ftyp, moov, trak, stbl, mdhd, entry = {NULL, 0, 0}, conf, mvex, trex, b;
  cats_apv_picture_info records[255], pi;
  uint8_t ignore[255];
  unsigned nr, w, h, scale;
  size_t first = 0, total = 0, frames = 0;
  uint64_t ticks = 0;
  uint8_t *dst = NULL;
  uint32_t *durations = NULL, first_delta = 0;
  int rc = -1, variable = 0;
  if (!src || !bytes || !max_raw_bytes || !out || !out_bytes || !timing)return -1;
  if (cats_apv__nextbox(src, bytes, &first, &ftyp) != 1 || ftyp.tag != CATS_APV__TAG('f', 't', 'y', 'p') || ftyp.n < 8 || cats_apv__nextbox(src, bytes, &first, &moov) != 1 || moov.tag != CATS_APV__TAG('m', 'o', 'o', 'v'))return -1;
  if (cats_apv__getbox(&moov, CATS_APV__TAG('t', 'r', 'a', 'k'), &trak) != 1 || !cats_apv__exact_children(&trak, 2) || cats_apv__apvtrack(&trak, &stbl, &mdhd, &entry) != 1 || !cats_apv__exact_children(&stbl, 5) || cats_apv__getbox(&trak, CATS_APV__TAG('e', 'd', 't', 's'), &b) != 0)return -1;
  if (cats_apv__getbox(&trak, CATS_APV__TAG('t', 'k', 'h', 'd'), &b) != 1 || b.n < 24)return -1;
  if (b.p[0] == 1) {
    if (b.n < 36 || cats_apv__be32(b.p + 20) != 1 || cats_apv__be64(b.p + 28))return -1;
  } else if (b.p[0] || cats_apv__be32(b.p + 12) != 1 || cats_apv__be32(b.p + 20))return -1;
  if (mdhd.n < 24)return -1;
  if (cats_apv__be32(mdhd.p) == 0) {
    scale = cats_apv__be32(mdhd.p + 12);
    if (cats_apv__be32(mdhd.p + 16))return -1;
  } else if (cats_apv__be32(mdhd.p) == 0x01000000 && mdhd.n >= 36) {
    scale = cats_apv__be32(mdhd.p + 20);
    if (cats_apv__be64(mdhd.p + 24))return -1;
  } else return -1;
  if (!scale)return -1;
  w = cats_apv__be16(entry.p + 24);
  h = cats_apv__be16(entry.p + 26);
  {
    cats_apv__box children = {entry.p + 78, entry.n - 78, 0};
    if (!w || !h || cats_apv__getbox(&children, CATS_APV__TAG('a', 'p', 'v', 'C'), &conf) != 1 || !cats_apv__mp4records(&conf, records, ignore, &nr, w, h))return -1;
    int color = cats_apv__getbox(&children, CATS_APV__TAG('c', 'o', 'l', 'r'), &b);
    if (color < 0 || !cats_apv__exact_children(&children, 1u+(unsigned)color))return -1;
  }
  if (cats_apv__getbox(&moov, CATS_APV__TAG('m', 'v', 'e', 'x'), &mvex) != 1 || !cats_apv__exact_children(&mvex, 1) || cats_apv__getbox(&mvex, CATS_APV__TAG('t', 'r', 'e', 'x'), &trex) != 1 || trex.n != 24 || cats_apv__be32(trex.p) || cats_apv__be32(trex.p + 4) != 1 || cats_apv__be32(trex.p + 8) != 1 || cats_apv__be32(trex.p + 12) || cats_apv__be32(trex.p + 16) || cats_apv__be32(trex.p + 20) != 0x02000000)return -1;
  {
    const uint32_t tags[] = {CATS_APV__TAG('s', 't', 't', 's'), CATS_APV__TAG('s', 't', 's', 'c')};
    for (unsigned i = 0; i < 2; i++)if (cats_apv__getbox(&stbl, tags[i], &b) != 1 || b.n != 8 || cats_apv__be64(b.p))return -1;
  }
  if (cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 's', 'z'), &b) != 1 || b.n != 12 || cats_apv__be64(b.p) || cats_apv__be32(b.p + 8))return -1;
  {
    int r = cats_apv__getbox(&stbl, CATS_APV__TAG('c', 'o', '6', '4'), &b);
    cats_apv__box q;
    int u = cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 'c', 'o'), &q);
    if (r < 0 || u < 0 || r + u != 1)return -1;
    if (u)b = q;
    if (b.n != 8 || cats_apv__be64(b.p))return -1;
  }
  if (cats_apv__getbox(&stbl, CATS_APV__TAG('c', 't', 't', 's'), &b) != 0 || cats_apv__getbox(&stbl, CATS_APV__TAG('s', 't', 's', 's'), &b) != 0)return -1;
  for (unsigned pass = 0; pass < 2; pass++) {
    size_t pos = first, written = 0, count = 0;
    uint64_t elapsed = 0;
    uint32_t seq = 0;
    while (pos < bytes) {
      cats_apv__box moof, mdat, mfhd, traf, tfhd, tfdt, trun;
      size_t start = pos, off = 0;
      uint32_t n;
      if (cats_apv__nextbox(src, bytes, &pos, &moof) != 1 || moof.tag != CATS_APV__TAG('m', 'o', 'o', 'f') || cats_apv__nextbox(src, bytes, &pos, &mdat) != 1 || mdat.tag != CATS_APV__TAG('m', 'd', 'a', 't'))goto done;
      if (!cats_apv__exact_children(&moof, 2) || cats_apv__getbox(&moof, CATS_APV__TAG('m', 'f', 'h', 'd'), &mfhd) != 1 || mfhd.n != 8 || cats_apv__be32(mfhd.p) || seq == UINT32_MAX || cats_apv__be32(mfhd.p + 4) != ++seq || cats_apv__getbox(&moof, CATS_APV__TAG('t', 'r', 'a', 'f'), &traf) != 1)goto done;
      if (!cats_apv__exact_children(&traf, 3) || cats_apv__getbox(&traf, CATS_APV__TAG('t', 'f', 'h', 'd'), &tfhd) != 1 || tfhd.n != 8 || cats_apv__be32(tfhd.p) != 0x020000 || cats_apv__be32(tfhd.p + 4) != 1 || cats_apv__getbox(&traf, CATS_APV__TAG('t', 'f', 'd', 't'), &tfdt) != 1 || tfdt.n < 8)goto done;
      if (cats_apv__be32(tfdt.p) == 0) {
        if (tfdt.n != 8 || cats_apv__be32(tfdt.p + 4) != elapsed)goto done;
      } else if (cats_apv__be32(tfdt.p) == 0x01000000) {
        if (tfdt.n != 12 || cats_apv__be64(tfdt.p + 4) != elapsed)goto done;
      } else goto done;
      if (cats_apv__getbox(&traf, CATS_APV__TAG('t', 'r', 'u', 'n'), &trun) != 1 || trun.n < 12 || cats_apv__be32(trun.p) != 0x301 || (trun.n - 12) % 8)goto done;
      n = cats_apv__be32(trun.p + 4);
      if (!n || n != (trun.n - 12) / 8 || cats_apv__be32(trun.p + 8) > 0x7fffffffu || (size_t)(mdat.p - src) - start != cats_apv__be32(trun.p + 8))goto done;
      for (uint32_t j = 0; j < n; j++) {
        const uint8_t *p = trun.p + 12 + (size_t)j * 8;
        uint32_t d = cats_apv__be32(p), len = cats_apv__be32(p + 4);
        size_t used;
        unsigned k;
        if (!d || len < 8 || len > mdat.n - off || elapsed > UINT64_MAX - d || len > max_raw_bytes - written || count == SIZE_MAX)goto done;
        if (!pass) {
          if (!cats_apv__au_header(mdat.p + off, len, &used, &pi) || used != len)goto done;
          for (k = 0; k < nr; k++)if (cats_apv__same_record(records + k, &pi, ignore[k]))break;
          if (k == nr)goto done;
          if (!count)first_delta = d;
          else if (d != first_delta)variable = 1;
        } else {
          if (count >= frames || len > total - written)goto done;
          memcpy(dst + written, mdat.p + off, len);
          durations[count] = d;
        }
        count++;
        elapsed += d;
        written += len;
        off += len;
      }
      if (off != mdat.n)goto done;
    }
    if (!pass) {
      if (!count || count > SIZE_MAX / sizeof(*durations))goto done;
      frames = count;
      total = written;
      ticks = elapsed;
      dst = (uint8_t*)malloc(total);
      durations = (uint32_t*)malloc(frames * sizeof(*durations));
      if (!dst || !durations) {
        rc = -2;
        goto done;
      }
    } else if (count != frames || written != total || elapsed != ticks)goto done;
  }
  if (info) {
    cats_apv_mp4_info mi = {w, h, records[0].chroma, records[0].depth, scale, variable ? 0 : first_delta, frames, total};
    *info = mi;
  }
  timing->timescale = scale;
  timing->total_ticks = ticks;
  timing->count = frames;
  timing->durations = durations;
  durations = NULL;
  *out = dst;
  *out_bytes = total;
  dst = NULL;
  rc = 0;
done: free(dst);
  free(durations);
  return rc;
}
#undef CATS_APV__TAG
#ifdef __cplusplus
}
#endif
#endif

/* ==== cats common API (begin) ==== */

/* ---- common cats API (identical in every cats_*.h; defined once) ---- */
#ifndef CATS_COMMON_API_V1
#define CATS_COMMON_API_V1
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
enum {
  CATS_OK = 0,
  CATS_ERR_ARG = -1,
  CATS_ERR_FORMAT = -2,      /* input is not this format */
  CATS_ERR_DECODE = -3,      /* corrupt or unsupported stream */
  CATS_ERR_ENCODE = -4,
  CATS_ERR_NOMEM = -5,
  CATS_ERR_UNSUPPORTED = -6  /* this codec has no encoder/decoder */
};
/* RGBA, 8 bits per channel, row-major, no padding. pixels are malloc'd. */
typedef struct cats_image {
  unsigned width, height;
  uint8_t *rgba;
} cats_image;
/* Interleaved signed PCM. bits = significant bits per sample (8..32). */
typedef struct cats_audio {
  size_t frames;
  unsigned channels, sample_rate, bits;
  int32_t *pcm;
} cats_audio;
/* Encoder options; 0 selects the codec default. NULL is accepted. */
typedef struct cats_options {
  int quality;   /* image: JPEG 1-100; audio: Vorbis 0-10 */
  int bitrate;   /* audio, bits per second (MP3) */
} cats_options;
static inline void cats_free(void *p)
{
  free(p);
}
static inline void cats_image_free(cats_image *im)
{
  if (im) {
    free(im->rgba);
    memset(im, 0, sizeof *im);
  }
}
static inline void cats_audio_free(cats_audio *au)
{
  if (au) {
    free(au->pcm);
    memset(au, 0, sizeof *au);
  }
}
static inline int cats__image_alloc(cats_image *im, unsigned w, unsigned h)
{
  memset(im, 0, sizeof *im);
  if (!w || !h || w > 65535u || h > 65535u) {
    return CATS_ERR_FORMAT;
  }
  im->rgba = (uint8_t *)calloc((size_t)w * h, 4);
  if (!im->rgba) {
    return CATS_ERR_NOMEM;
  }
  im->width = w;
  im->height = h;
  return CATS_OK;
}
/* expand 1..4 channel samples to RGBA */
static inline void cats__expand_rgba(cats_image *im, const uint8_t *src, unsigned ch)
{
  size_t i, n = (size_t)im->width * im->height;
  for (i = 0; i < n; i++) {
    uint8_t *d = im->rgba + i * 4;
    const uint8_t *s = src + i * ch;
    if (ch < 3) {
      d[0] = d[1] = d[2] = s[0];
      d[3] = ch == 2 ? s[1] : 255;
    } else {
      d[0] = s[0];
      d[1] = s[1];
      d[2] = s[2];
      d[3] = ch == 4 ? s[3] : 255;
    }
  }
}
static inline int cats__has_alpha(const cats_image *im)
{
  size_t i, n = (size_t)im->width * im->height;
  for (i = 0; i < n; i++) {
    if (im->rgba[i * 4 + 3] != 255) {
      return 1;
    }
  }
  return 0;
}
static inline uint8_t *cats__pack_rgb(const cats_image *im)
{
  size_t i, n = (size_t)im->width * im->height;
  uint8_t *o = (uint8_t *)malloc(n * 3 + 1);
  if (!o) {
    return NULL;
  }
  for (i = 0; i < n; i++) {
    o[i * 3] = im->rgba[i * 4];
    o[i * 3 + 1] = im->rgba[i * 4 + 1];
    o[i * 3 + 2] = im->rgba[i * 4 + 2];
  }
  return o;
}
typedef struct cats__buf {
  uint8_t *b;
  size_t n, cap;
} cats__buf;
static inline int cats__buf_sink(void *u, const uint8_t *p, size_t n)
{
  cats__buf *o = (cats__buf *)u;
  if (o->n + n > o->cap) {
    size_t c = o->cap ? o->cap : 4096;
    uint8_t *t;
    while (c < o->n + n) {
      c *= 2;
    }
    t = (uint8_t *)realloc(o->b, c);
    if (!t) {
      return -1;
    }
    o->b = t;
    o->cap = c;
  }
  memcpy(o->b + o->n, p, n);
  o->n += n;
  return 0;
}
/* interleaved int32 (any bit depth) -> malloc'd int16 */
static inline int16_t *cats__audio_s16(const cats_audio *a)
{
  size_t i, n = a->frames * a->channels;
  int16_t *o = (int16_t *)malloc(n * sizeof *o + 2);
  if (!o) {
    return NULL;
  }
  for (i = 0; i < n; i++) {
    int32_t v = a->pcm[i];
    if (a->bits > 16) {
      v = (int32_t)(((int64_t)v + (1LL << (a->bits - 17))) >> (a->bits - 16));
      if (v > 32767) {
        v = 32767;
      }
    } else if (a->bits < 16) {
      v *= 1 << (16 - a->bits);
    }
    o[i] = (int16_t)v;
  }
  return o;
}
/* malloc'd int16 -> cats_audio (takes a copy) */
static inline int cats__audio_from_s16(cats_audio *a, const int16_t *p, size_t frames, unsigned ch, unsigned rate)
{
  size_t i, n = frames * ch;
  memset(a, 0, sizeof *a);
  a->pcm = (int32_t *)malloc(n * sizeof(int32_t) + 4);
  if (!a->pcm) {
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < n; i++) {
    a->pcm[i] = p[i];
  }
  a->frames = frames;
  a->channels = ch;
  a->sample_rate = rate;
  a->bits = 16;
  return CATS_OK;
}
#endif /* CATS_COMMON_API_V1 */

/* ---- common video API (identical in every video header; defined once) ---- */
#ifndef CATS_COMMON_VIDEO_API_V1
#define CATS_COMMON_VIDEO_API_V1
/* frames of RGBA8, back to back: rgba = frames * width * height * 4 bytes (malloc) */
typedef struct {
  uint32_t width, height;
  uint32_t fps_num, fps_den;
  size_t frames;
  uint8_t *rgba;
} cats_video;
static inline void cats_video_free(cats_video *v)
{
  if (v) {
    free(v->rgba);
    memset(v, 0, sizeof *v);
  }
}
/* RGBA8 -> planar I420 (BT.601, limited range); chroma planes are rounded up for odd sizes */
static inline void cats__rgba_to_i420(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *yuv)
{
  uint32_t x, y, cw = (w + 1) / 2, ch = (h + 1) / 2;
  uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      const uint8_t *p = rgba + ((size_t)y * w + x) * 4;
      py[(size_t)y * w + x] = (uint8_t)(16 + ((66 * p[0] + 129 * p[1] + 25 * p[2] + 128) >> 8));
    }
  }
  for (y = 0; y < ch; y++) {
    for (x = 0; x < cw; x++) {
      int r = 0, g = 0, b = 0, n = 0, dy, dx;
      for (dy = 0; dy < 2; dy++) {
        for (dx = 0; dx < 2; dx++) {
          uint32_t sx = x * 2 + dx, sy = y * 2 + dy;
          if (sx < w && sy < h) {
            const uint8_t *p = rgba + ((size_t)sy * w + sx) * 4;
            r += p[0];
            g += p[1];
            b += p[2];
            n++;
          }
        }
      }
      r /= n;
      g /= n;
      b /= n;
      pu[(size_t)y * cw + x] = (uint8_t)(128 + ((-38 * r - 74 * g + 112 * b + 128) >> 8));
      pv[(size_t)y * cw + x] = (uint8_t)(128 + ((112 * r - 94 * g - 18 * b + 128) >> 8));
    }
  }
}
/* planar Y,U,V (8-bit, chroma subsampled by hs x vs) -> RGBA8, BT.601 limited range */
static inline void cats__planar_to_rgba(const uint8_t *yuv, uint32_t w, uint32_t h, unsigned hs, unsigned vs, uint8_t *rgba)
{
  uint32_t x, y, cw = (w + hs - 1) / hs, ch = (h + vs - 1) / vs;
  const uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      size_t c = (size_t)(y / vs) * cw + x / hs;
      int Y = py[(size_t)y * w + x] - 16, U = pu[c] - 128, V = pv[c] - 128, r, g, b;
      uint8_t *o = rgba + ((size_t)y * w + x) * 4;
      if (Y < 0) {
        Y = 0;
      }
      r = (298 * Y + 409 * V + 128) >> 8;
      g = (298 * Y - 100 * U - 208 * V + 128) >> 8;
      b = (298 * Y + 516 * U + 128) >> 8;
      o[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
      o[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
      o[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
      o[3] = 255;
    }
  }
}
#endif
#ifndef CATS_APV_API_V1
#define CATS_APV_API_V1

static inline int cats_apv_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  (void)src;
  (void)n;
  if (out) {
    memset(out, 0, sizeof *out);
  }
  return CATS_ERR_UNSUPPORTED;
}

static inline int cats_apv_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)in;
  (void)opt;
  (void)out;
  (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_APV_API_V1 */

/* ==== cats common API (end) ==== */
