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

static inline unsigned cats_apv__component_qp(const cats_apv_options *o, const cats_apv__info *a, unsigned qp, unsigned tile, unsigned k)
{
  int q = (int)qp, hi = 51 + 6 * ((int)a->depth - 8);
  if (o) {
    q += o->qp_offset[k];
    if (o->tile_qp_offsets)q += o->tile_qp_offsets[(size_t)tile * a->components + k];
  }
  return (unsigned)(q < 0 ? 0 : q > hi ? hi : q);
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


#define CATS_APV__TAG(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))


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
/* ---- RGBA8 frames <-> planar YUV in uint16_t, limited range (identical in each header; defined once) ---- */
#ifndef CATS_COMMON_YUV16_V1
#define CATS_COMMON_YUV16_V1
/* matrix: 5/6 = BT.601, 9 = BT.2020, anything else BT.709 (H.273 numbers) */
static inline void cats__yuv_coeffs(unsigned matrix, double *kr, double *kb)
{
  *kr = matrix == 5 || matrix == 6 ? 0.299 : matrix == 9 ? 0.2627 : 0.2126;
  *kb = matrix == 5 || matrix == 6 ? 0.114 : matrix == 9 ? 0.0593 : 0.0722;
}
/* All frames of v as Y, Cb, Cr planes with chroma subsampled by hs x vs (1 or 2). NULL: no memory or too large. */
static inline uint16_t *cats__video_to_yuv16(const cats_video *v, unsigned hs, unsigned vs, unsigned depth, unsigned matrix, size_t *samples)
{
  size_t w = v->width, h = v->height, cw = (w + hs - 1) / hs, ch = (h + vs - 1) / vs, one = w * h + 2 * cw * ch;
  if (!one || v->frames > (SIZE_MAX / 8) / one) return NULL;
  uint16_t *out = (uint16_t *)malloc(one * v->frames * sizeof *out);
  double kr, kb;
  float unit = (float)(1u << (depth - 8));
  if (!out) return NULL;
  cats__yuv_coeffs(matrix, &kr, &kb);
  const float yr = (float)(kr * 219 / 255) * unit, yb = (float)(kb * 219 / 255) * unit, yg = (float)((1 - kr - kb) * 219 / 255) * unit;
  const float cu = (float)(112 / 255.0 / (1 - kb)) * unit, cv = (float)(112 / 255.0 / (1 - kr)) * unit;
  const float fr = (float)kr, fb = (float)kb, fg = (float)(1 - kr - kb), y0 = 16 * unit + 0.5f, c0 = 128 * unit + 0.5f;
  for (size_t f = 0; f < v->frames; f++) {
    const uint8_t *src = v->rgba + f * w * h * 4;
    uint16_t *py = out + f * one, *pu = py + w * h, *pv = pu + cw * ch;
    for (size_t i = 0; i < w * h; i++) {
      const uint8_t *p = src + i * 4;
      py[i] = (uint16_t)(y0 + yr * p[0] + yg * p[1] + yb * p[2]);
    }
    for (size_t y = 0; y < ch; y++) {
      for (size_t x = 0; x < cw; x++) {
        unsigned r = 0, g = 0, b = 0, n = 0;
        for (size_t sy = y * vs; sy < y * vs + vs && sy < h; sy++) {
          for (size_t sx = x * hs; sx < x * hs + hs && sx < w; sx++, n++) {
            const uint8_t *p = src + (sy * w + sx) * 4;
            r += p[0];
            g += p[1];
            b += p[2];
          }
        }
        float k = 1.0f / (float)n, luma = (fr * (float)r + fg * (float)g + fb * (float)b) * k;
        pu[y * cw + x] = (uint16_t)(c0 + cu * ((float)b * k - luma));
        pv[y * cw + x] = (uint16_t)(c0 + cv * ((float)r * k - luma));
      }
    }
  }
  *samples = one * v->frames;
  return out;
}
/* One planar frame to RGBA8. alpha: optional plane of adepth bits. */
static inline void cats__yuv16_to_rgba(const uint16_t *yuv, unsigned w, unsigned h, unsigned hs, unsigned vs, unsigned depth, unsigned matrix, int full,
                                       const uint16_t *alpha, unsigned adepth, uint8_t *rgba)
{
  size_t cw = ((size_t)w + hs - 1) / hs, ch = ((size_t)h + vs - 1) / vs;
  const uint16_t *pu = yuv + (size_t)w * h, *pv = pu + cw * ch;
  double kr, kb, unit = (double)(1u << (depth - 8)), top = (double)((1u << depth) - 1);
  cats__yuv_coeffs(matrix, &kr, &kb);
  const float ys = (float)(full ? 255 / top : 255 / (219 * unit)), cs = (float)(full ? 255 / top : 255 / (224 * unit));
  const float y0 = full ? 0 : (float)(16 * unit), c0 = (float)(128 * unit);
  const float rv = (float)(2 * (1 - kr)) * cs, bu = (float)(2 * (1 - kb)) * cs;
  const float gu = (float)(kb / (1 - kr - kb)) * bu, gv = (float)(kr / (1 - kr - kb)) * rv;
  for (size_t y = 0; y < h; y++) {
    for (size_t x = 0; x < w; x++) {
      size_t c = y / vs * cw + x / hs, i = y * w + x;
      float l = ((float)yuv[i] - y0) * ys + 0.5f, u = (float)pu[c] - c0, v = (float)pv[c] - c0, q[3];
      q[0] = l + rv * v;
      q[1] = l - gu * u - gv * v;
      q[2] = l + bu * u;
      for (unsigned k = 0; k < 3; k++) rgba[i * 4 + k] = (uint8_t)(q[k] < 0 ? 0 : q[k] > 255 ? 255 : q[k]);
      rgba[i * 4 + 3] = alpha ? (uint8_t)((alpha[i] * 255u + (1u << (adepth - 1))) / ((1u << adepth) - 1)) : 255;
    }
  }
}
static inline int cats__video_alloc(cats_video *v, unsigned w, unsigned h, size_t frames, uint32_t num, uint32_t den)
{
  size_t one = (size_t)w * h * 4;
  if (!one || !frames || one / 4 / w != h || frames > ((size_t)1 << 32) / one) return CATS_ERR_DECODE;
  v->rgba = (uint8_t *)malloc(one * frames);
  if (!v->rgba) return CATS_ERR_NOMEM;
  v->width = w;
  v->height = h;
  v->frames = frames;
  v->fps_num = num && den ? num : 25;
  v->fps_den = num && den ? den : 1;
  return CATS_OK;
}
static inline int cats__video_ok(const cats_video *in, uint8_t **out, size_t *out_n)
{
  return in && in->rgba && in->width && in->height && in->frames && out && out_n;
}
static inline void cats__video_fps(const cats_video *in, unsigned *num, unsigned *den)
{
  int ok = in->fps_num && in->fps_den;
  *num = ok ? in->fps_num : 25;
  *den = ok ? in->fps_den : 1;
}
/* options->quality 1..100 (0 or no options: def) to a quantiser between worst (1) and best (100) */
static inline unsigned cats__quant(const cats_options *opt, int def, unsigned best, unsigned worst)
{
  int q = opt && opt->quality > 0 ? opt->quality : def;
  if (q > 100) q = 100;
  return best + (unsigned)((worst - best) * (unsigned)(100 - q) + 49) / 99;
}
#endif /* CATS_COMMON_YUV16_V1 */
/* Frame rate of the first video track of a QuickTime/MP4 file: its media timescale over the first sample's duration. */
#ifndef CATS_COMMON_MOV_FPS_V1
#define CATS_COMMON_MOV_FPS_V1
static inline void cats__mov_fps(const uint8_t *p, size_t n, uint32_t *num, uint32_t *den)
{
#define CATS__BE32(q) ((uint32_t)(q)[0] << 24 | (uint32_t)(q)[1] << 16 | (uint32_t)(q)[2] << 8 | (q)[3])
  uint32_t scale = 0;
  size_t at = 0, end = n;
  while (end - at >= 8) {
    uint64_t size = CATS__BE32(p + at);
    const uint8_t *t = p + at + 4;
    size_t head = 8;
    if (size == 1 && end - at >= 16) {
      size = (uint64_t)CATS__BE32(p + at + 8) << 32 | CATS__BE32(p + at + 12);
      head = 16;
    } else if (!size) size = end - at;
    if (size < head || size > end - at) return;
    if (!memcmp(t, "moov", 4) || !memcmp(t, "trak", 4) || !memcmp(t, "mdia", 4) || !memcmp(t, "minf", 4) || !memcmp(t, "stbl", 4)) {
      at += head; /* containers: walk their children in place */
      continue;
    }
    if (!memcmp(t, "mdhd", 4) && size >= 32) scale = CATS__BE32(p + at + (p[at + 8] ? 28 : 20));
    if (!memcmp(t, "stts", 4) && size >= 24 && scale) {
      uint32_t d = CATS__BE32(p + at + 20), a = scale, b = d;
      if (!d) return;
      while (b) {
        uint32_t r = a % b;
        a = b;
        b = r;
      }
      *num = scale / a;
      *den = d / a;
      return;
    }
    at += (size_t)size;
  }
#undef CATS__BE32
}
#endif /* CATS_COMMON_MOV_FPS_V1 */
#ifndef CATS_APV_API_V1
#define CATS_APV_API_V1

static inline int cats_apv_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  size_t at = 0, frames = 0, px = 0;
  int rc = CATS_OK;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (n < 8 || memcmp(src + 4, "aPv1", 4)) return CATS_ERR_FORMAT;
  /* Every access unit starts with its size: count them first, so that the frames are allocated once. */
  while (n - at >= 4) {
    size_t size = (size_t)src[at] << 24 | (size_t)src[at + 1] << 16 | (size_t)src[at + 2] << 8 | src[at + 3];
    if (size > n - at - 4) return CATS_ERR_DECODE;
    at += size + 4;
    frames++;
  }
  at = 0;
  for (size_t f = 0; f < frames && !rc; f++) {
    cats_apv_picture_info info;
    uint16_t *yuv = NULL;
    size_t samples = 0, used = 0;
    if (cats_apv_decode_primary_au(src + at, n - at, (size_t)1 << 28, &yuv, &samples, &used, &info)) rc = CATS_ERR_DECODE;
    else if (!f && !(rc = cats__video_alloc(out, info.width, info.height, frames, 30, 1))) px = (size_t)info.width * info.height;
    if (!rc && (info.width != out->width || info.height != out->height || samples < px)) rc = CATS_ERR_DECODE;
    if (!rc) {
      uint8_t *q = out->rgba + f * px * 4;
      unsigned hs = info.chroma == 2 ? 2 : 1;
      size_t color = px + 2 * (((size_t)info.width + hs - 1) / hs) * info.height;
      if (samples >= color)
        cats__yuv16_to_rgba(yuv, info.width, info.height, hs, 1, info.depth, info.color_present ? info.matrix : 1, info.color_present && info.full_range,
                            info.components == 4 ? yuv + color : NULL, info.depth, q);
      else
        for (size_t i = 0; i < px; i++, q += 4) {
          int v = ((int)yuv[i] - (16 << (info.depth - 8))) * 255 / (219 << (info.depth - 8));
          q[0] = q[1] = q[2] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
          q[3] = 255;
        }
    }
    free(yuv);
    at += used;
  }
  if (rc) {
    free(out->rgba);
    memset(out, 0, sizeof *out);
  }
  return rc;
}

/* Raw APV access units (RFC 9924), profile 422-10, BT.709. The raw stream carries no frame rate. */
static inline int cats_apv_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_apv_config c;
  cats_apv_options o;
  cats_apv_stats st;
  size_t samples;
  if (!cats__video_ok(in, out, out_n)) return CATS_ERR_ARG;
  if (in->width & 1) return CATS_ERR_UNSUPPORTED; /* 4:2:2 */
  memset(&c, 0, sizeof c);
  memset(&o, 0, sizeof o);
  c.width = in->width;
  c.height = in->height;
  c.profile = 33;
  c.qp = cats__quant(opt, 75, 8, 51);
  cats__video_fps(in, &c.fps_num, &c.fps_den);
  o.color_present = o.primaries = o.transfer = o.matrix = 1;
  uint16_t *yuv = cats__video_to_yuv16(in, 2, 1, 10, 1, &samples);
  if (!yuv) return CATS_ERR_NOMEM;
  int rc = cats_apv_encode_ex(yuv, samples, in->frames, &c, &o, out, out_n, &st);
  free(yuv);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_APV_API_V1 */

/* ==== cats common API (end) ==== */
