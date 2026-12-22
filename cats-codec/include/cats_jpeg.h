/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for jpeg; source includes preserved.
 *
 * include-only: implementation is enabled automatically
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_jpeg_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_jpeg_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_jpeg_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_jpeg_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossy; opt->quality 1-100 (default 90), alpha is dropped.
 */
#ifndef CATS_JPEG_IMPLEMENTATION
#define CATS_JPEG_IMPLEMENTATION
#endif
#ifndef CATS_JPEG_LOSSLESS_IMPLEMENTATION
#define CATS_JPEG_LOSSLESS_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_LJPEG_IMPLEMENTATION
#define CATS_NATIVE_LJPEG_IMPLEMENTATION
#endif
#ifndef CATS_JPEG_SINGLE_DISTRIBUTION_V961
#define CATS_JPEG_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_JPEG_H_P1
#define CATS_JPEG_H_P1

typedef struct cats_jpeg_image {
  unsigned width, height, channels; /* output is interleaved RGB or gray */
  unsigned char *pixels;             /* malloc owned; cats_jpeg_free */
} cats_jpeg_image;
#endif /* CATS_JPEG_H_P1 */

#ifndef CATS_JPEG_H_P2
#define CATS_JPEG_H_P2

typedef enum cats_jpeg_status {
  CATS_JPEG_OK = 0,
  CATS_JPEG_INVALID = -1,
  CATS_JPEG_UNSUPPORTED = -2,
  CATS_JPEG_NOMEM = -3
} cats_jpeg_status;
#endif /* CATS_JPEG_H_P2 */

#ifndef CATS_JPEG_H_P3
#define CATS_JPEG_H_P3

static inline int cats_jpeg_decode(const void *data, size_t size, cats_jpeg_image *output);

/* channels may be 1 (gray), 3 (RGB), or 4 (RGBA, alpha ignored).
   quality: 1 to 100. Output is malloc owned; on failure NULL/0. */
static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                   unsigned channels, int quality,
                                   unsigned char **encoded, size_t *encoded_size);
#endif /* CATS_JPEG_H_P3 */

#ifndef CATS_JPEG_H_P4
#define CATS_JPEG_H_P4


/* v1707: checked 8-bit DCT JPEG and frame-at-a-time MJPEG encoder.
 * Full-range planar Y,Cb,Cr input has ceil-divided chroma dimensions, no strides.
 * RGB/RGBA uses JFIF conversion and box-filtered, centered subsampling.
 * Restart interval counts MCUs in each scan; zero disables it. */
#define CATS_JPEG_GRAY_V1707 0u
#define CATS_JPEG_RGB_V1707 1u
#define CATS_JPEG_RGBA_V1707 2u
#endif /* CATS_JPEG_H_P4 */

#ifndef CATS_JPEG_H_P5
#define CATS_JPEG_H_P5
#define CATS_JPEG_YCBCR_V1707 3u
#endif /* CATS_JPEG_H_P5 */

#ifndef CATS_JPEG_H_P6
#define CATS_JPEG_H_P6
#define CATS_JPEG_444_V1707 0u
#define CATS_JPEG_422_V1707 1u
#define CATS_JPEG_420_V1707 2u
#endif /* CATS_JPEG_H_P6 */

#ifndef CATS_JPEG_H_P7
#define CATS_JPEG_H_P7


#endif /* CATS_JPEG_H_P7 */

#ifndef CATS_JPEG_H_P9
#define CATS_JPEG_H_P9

static inline void cats_jpeg_free(void *p);
#endif /* CATS_JPEG_H_P9 */

#ifndef CATS_JPEG_H_P10
#define CATS_JPEG_H_P10


#endif /* CATS_JPEG_H_P10 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_JPEG_H_P11
#define CATS_JPEG_H_P11

/* SOF3 lossless JPEG (a distinct JPEG coding process, not baseline DCT).
 * Enable definitions once with CATS_JPEG_LOSSLESS_IMPLEMENTATION.
 * No libjpeg dependency. For 2..16 bit, 1..4 full-resolution channels.
 */
#if defined(CATS_JPEG_LOSSLESS_IMPLEMENTATION) && !defined(CATS_NATIVE_LJPEG_IMPLEMENTATION)
#define CATS_NATIVE_LJPEG_IMPLEMENTATION
#endif
#endif /* CATS_JPEG_H_P11 */
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_LJPEG_H_P1
#define CATS_NATIVE_LJPEG_H_P1
#define CATS_NATIVE_LJPEG_OK 0
#endif /* CATS_NATIVE_LJPEG_H_P1 */

#ifndef CATS_NATIVE_LJPEG_H_P2
#define CATS_NATIVE_LJPEG_H_P2
#define CATS_NATIVE_LJPEG_INVALID -1
#define CATS_NATIVE_LJPEG_TRUNCATED -2
#define CATS_NATIVE_LJPEG_NOSPACE -3
#define CATS_NATIVE_LJPEG_UNSUPPORTED -4
#define CATS_NATIVE_LJPEG_OVERFLOW -5
typedef struct cats_native_ljpeg_info {
  unsigned width, height, components, precision, predictor, point_transform, restart_interval;
} cats_native_ljpeg_info;
#endif /* CATS_NATIVE_LJPEG_H_P2 */

#ifndef CATS_NATIVE_LJPEG_H_P3
#define CATS_NATIVE_LJPEG_H_P3

/* Inspect headers without reading the entropy data. */
static inline int cats_native_ljpeg_parse(const uint8_t *jpeg, size_t length, cats_native_ljpeg_info *info);

/* Encode an SOF3 stream with fixed canonical DC Huffman categories 0..16.
 * The stream is lossless; compressed size is not optimal. Writes one scan.
 * restart_interval = 0 or a positive multiple of width (in pixels).
 * Input samples are uint16_t interleaved, in frame/component order.
 * Destination capacity is in bytes. */
static inline int cats_native_ljpeg_encode(const uint16_t *samples, unsigned width, unsigned height,
    unsigned components, unsigned precision, unsigned predictor,
    unsigned point_transform, unsigned restart_interval,
    uint8_t *dest, size_t cap, size_t *written);
#endif /* CATS_NATIVE_LJPEG_H_P3 */

#ifndef CATS_NATIVE_LJPEG_H_P4
#define CATS_NATIVE_LJPEG_H_P4

/* v1741: predictor 0 searches 1..7; table_policy 0=fixed, 1=also
 * shared adaptive, 2=also per-component adaptive. Point transform is exact
 * (discarded bits must be zero). Restart interval is row-aligned or zero.
 * max_bytes=0 means unlimited. Output malloc-owned, unchanged on failure. */
typedef struct cats_jpeg_lossless_config_v1741 {
  unsigned width, height, components, precision, predictor, point_transform, restart_interval, table_policy;
  size_t max_bytes;
} cats_jpeg_lossless_config_v1741;
#endif /* CATS_NATIVE_LJPEG_H_P4 */

#ifndef CATS_NATIVE_LJPEG_H_P5
#define CATS_NATIVE_LJPEG_H_P5

typedef struct cats_jpeg_lossless_stats_v1741 {
  size_t baseline_bytes, selected_bytes;
  unsigned predictor, table_mode, tables, trials;
} cats_jpeg_lossless_stats_v1741;

static inline int cats_jpeg_lossless_encode_adaptive_v1741(const uint16_t *samples, size_t count,
    const cats_jpeg_lossless_config_v1741 *config, uint8_t **out, size_t *bytes, cats_jpeg_lossless_stats_v1741 *stats);

/* Decode an SOF3 image. output_elems counts u16 elements, NOT bytes. */
static inline int cats_native_ljpeg_decode(const uint8_t *jpeg, size_t length, uint16_t *output, size_t output_elems, cats_native_ljpeg_info *info);
#endif /* CATS_NATIVE_LJPEG_H_P5 */

#ifdef __cplusplus
}
#endif
#ifdef CATS_NATIVE_LJPEG_IMPLEMENTATION
#include <string.h>
#include <limits.h>
#include <stdlib.h>

#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED_P1
#define CATS_NATIVE_LJPEG_IMPLEMENTED_P1
typedef struct cats_native_lj_huff {
  int32_t mincode[17], maxcode[17];
  unsigned base[17];
  uint8_t vals[256];
  unsigned count;
  int valid;
} cats_native_lj_huff;

typedef struct cats_native_lj_ctx {
  cats_native_ljpeg_info info;
  cats_native_lj_huff tables[4];
  uint8_t ids[4], scan_ids[4], scan_tables[4];
  size_t entropy;
} cats_native_lj_ctx;

typedef struct cats_native_lj_bits {
  const uint8_t *src;
  size_t length, pos;
  unsigned cur, left;
} cats_native_lj_bits;

static unsigned cats_native_lj_be16(const uint8_t *p)
{
  return (unsigned)((p[0] << 8) | p[1]);
}

static int cats_native_lj_huff_init(cats_native_lj_huff*h, const uint8_t*p, size_t n)
{
  unsigned i, j, k = 0, code = 0;
  int32_t left = 1;
  if (n < 16)return CATS_NATIVE_LJPEG_TRUNCATED;
  memset(h, 0, sizeof(*h));
  for (i = 1; i <= 16; i++) {
    unsigned cnt = p[i - 1];
    left = (left << 1) - (int32_t)cnt;
    if (left < 0 || k + cnt > 256)return CATS_NATIVE_LJPEG_INVALID;
    if (cnt) {
      h->mincode[i] = (int32_t)code;
      h->maxcode[i] = (int32_t)(code + cnt - 1);
      h->base[i] = k;
    } else h->maxcode[i] = -1;
    code = (code + cnt) << 1;
    k += cnt;
  }
  if (k == 0 || n < 16 + k)return CATS_NATIVE_LJPEG_INVALID;
  h->count = k;
  for (j = 0; j < k; j++) {
    if (p[16 + j] > 16)return CATS_NATIVE_LJPEG_UNSUPPORTED;
    h->vals[j] = p[16 + j];
  }
  h->valid = 1;
  return 0;
}

static int cats_native_lj_headers(const uint8_t*s, size_t n, cats_native_lj_ctx*ctx)
{
  size_t pos = 2;
  unsigned got_sof = 0, ns = 0, i;
  if (!s || !ctx || n < 2)return CATS_NATIVE_LJPEG_INVALID;
  if (s[0] != 255 || s[1] != 0xd8)return CATS_NATIVE_LJPEG_INVALID;
  memset(ctx, 0, sizeof(*ctx));
  while (pos < n) {
    unsigned m, seglen;
    const uint8_t*p;
    size_t k;
    if (s[pos++] != 255)return CATS_NATIVE_LJPEG_INVALID;
    while (pos < n && s[pos] == 255)pos++;
    if (pos == n)return CATS_NATIVE_LJPEG_TRUNCATED;
    m = s[pos++];
    if (m == 0 || m == 0xd8 || m == 0xd9 || (m >= 0xd0 && m <= 0xd7))return CATS_NATIVE_LJPEG_INVALID;
    if (n - pos < 2)return CATS_NATIVE_LJPEG_TRUNCATED;
    seglen = cats_native_lj_be16(s + pos);
    if (seglen < 2 || seglen > n - pos)return CATS_NATIVE_LJPEG_TRUNCATED;
    p = s + pos + 2;
    k = seglen - 2;
    if (m == 0xc3) {
      unsigned c;
      if (got_sof || k < 6)return CATS_NATIVE_LJPEG_INVALID;
      ctx->info.precision = p[0];
      ctx->info.height = cats_native_lj_be16(p + 1);
      ctx->info.width = cats_native_lj_be16(p + 3);
      c = ctx->info.components = p[5];
      if (ctx->info.precision < 2 || ctx->info.precision > 16 || !ctx->info.width || !ctx->info.height || c < 1 || c > 4 || k < 6 + c * 3)return CATS_NATIVE_LJPEG_UNSUPPORTED;
      for (i = 0; i < c; i++) {
        unsigned j;
        if (p[6 + 3 * i + 1] != 0x11)return CATS_NATIVE_LJPEG_UNSUPPORTED;
        for (j = 0; j < i; j++)if (ctx->ids[j] == p[6 + 3 * i])return CATS_NATIVE_LJPEG_INVALID;
        ctx->ids[i] = p[6 + 3 * i];
      }
      got_sof = 1;
    } else if (m == 0xc4) {
      while (k) {
        unsigned t, c = 0;
        int rc;
        if (k < 17)return CATS_NATIVE_LJPEG_TRUNCATED;
        t = *p++;
        if ((t & 0xe0) != 0 || (t & 0x0f) > 3)return CATS_NATIVE_LJPEG_UNSUPPORTED;
        for (i = 0; i < 16; i++)c += p[i];
        if (c > 256 || k < 17 + c)return CATS_NATIVE_LJPEG_TRUNCATED;
        if ((t >> 4) == 0) {
          rc = cats_native_lj_huff_init(&ctx->tables[t & 15], p, k - 1);
          if (rc)return rc;
        }
        p += 16 + c;
        k -= 17 + c;
      }
    } else if (m == 0xdd) {
      if (k != 2)return CATS_NATIVE_LJPEG_INVALID;
      ctx->info.restart_interval = cats_native_lj_be16(p);
    } else if (m == 0xda) {
      unsigned used = 0;
      if (!got_sof || k < 4)return CATS_NATIVE_LJPEG_INVALID;
      ns = p[0];
      if (ns != ctx->info.components || k < 1 + ns * 2 + 3)return CATS_NATIVE_LJPEG_UNSUPPORTED;
      for (i = 0; i < ns; i++) {
        unsigned j, id = p[1 + 2 * i], table = p[2 + 2 * i] >> 4;
        if ((p[2 + 2 * i] & 15) != 0 || table > 3 || !ctx->tables[table].valid)return CATS_NATIVE_LJPEG_UNSUPPORTED;
        for (j = 0; j < ns; j++)if (ctx->ids[j] == id)break;
        if (j == ns || (used & (1u << j)))return CATS_NATIVE_LJPEG_INVALID;
        used |= 1u << j;
        /* Output channels retain the frame's declared ordering. */
        ctx->scan_ids[i] = (uint8_t)j;
        ctx->scan_tables[i] = (uint8_t)table;
      }
      ctx->info.predictor = p[1 + ns * 2];
      ctx->info.point_transform = p[3 + ns * 2] & 15;
      if (p[2 + ns * 2] != 0 || ctx->info.predictor < 1 || ctx->info.predictor > 7 || ctx->info.point_transform >= ctx->info.precision)return CATS_NATIVE_LJPEG_UNSUPPORTED;
      ctx->entropy = pos + seglen;
      return 0;
    } else if (m == 0xc0 || m == 0xc1 || m == 0xc2 || m == 0xc5 || m == 0xc6 || m == 0xc7 || m == 0xc9 || m == 0xca || m == 0xcb || m == 0xcd || m == 0xce || m == 0xcf) {
      return CATS_NATIVE_LJPEG_UNSUPPORTED;
    }
    pos += seglen;
  }
  return CATS_NATIVE_LJPEG_TRUNCATED;
}

static int cats_native_lj_getbit(cats_native_lj_bits*b, unsigned *value)
{
  if (!b->left) {
    unsigned v;
    if (b->pos >= b->length)return CATS_NATIVE_LJPEG_TRUNCATED;
    v = b->src[b->pos++];
    if (v == 255) {
      if (b->pos >= b->length)return CATS_NATIVE_LJPEG_TRUNCATED;
      if (b->src[b->pos++] != 0)return CATS_NATIVE_LJPEG_INVALID;
    }
    b->cur = v;
    b->left = 8;
  }
  *value = (b->cur >> (--b->left)) & 1u;
  return 0;
}

static int cats_native_lj_getbits(cats_native_lj_bits*b, unsigned n, unsigned *v)
{
  unsigned x = 0, bit;
  int rc;
  while (n--) {
    rc = cats_native_lj_getbit(b, &bit);
    if (rc)return rc;
    x = (x << 1) | bit;
  }
  *v = x;
  return 0;
}

static int cats_native_lj_symbol(cats_native_lj_bits*b, const cats_native_lj_huff*h, unsigned*symbol)
{
  unsigned code = 0, i, bit;
  int rc;
  for (i = 1; i <= 16; i++) {
    rc = cats_native_lj_getbit(b, &bit);
    if (rc)return rc;
    code = (code << 1) | bit;
    if (h->maxcode[i] >= 0 && (int32_t)code >= h->mincode[i] && (int32_t)code <= h->maxcode[i]) {
      unsigned idx = h->base[i] + code - (unsigned)h->mincode[i];
      if (idx >= h->count)return CATS_NATIVE_LJPEG_INVALID;
      *symbol = h->vals[idx];
      return 0;
    }
  }
  return CATS_NATIVE_LJPEG_INVALID;
}

static int cats_native_lj_half_floor(int v)
{
  return v >= 0 ? v / 2 : -((1 - v) / 2);
}

static int cats_native_lj_predict(unsigned pred, int a, int b, int c)
{
  switch (pred) {
  case 1:
    return a;
  case 2:
    return b;
  case 3:
    return c;
  case 4:
    return a + b - c;
  case 5:
    return a + cats_native_lj_half_floor(b - c);
  case 6:
    return b + cats_native_lj_half_floor(a - c);
  default:
    return (a + b) / 2;
  }
}

static int cats_native_lj_restart(cats_native_lj_bits*b, unsigned rst)
{
  /* Only restart intervals aligned to whole rows are accepted. */
  b->left = 0;
  if (b->pos + 2 > b->length)return CATS_NATIVE_LJPEG_TRUNCATED;
  if (b->src[b->pos] != 255 || b->src[b->pos + 1] != (uint8_t)(0xd0+rst))return CATS_NATIVE_LJPEG_INVALID;
  b->pos += 2;
  return 0;
}
#endif /* CATS_NATIVE_LJPEG_IMPLEMENTED_P1 */

#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED_P2
#define CATS_NATIVE_LJPEG_IMPLEMENTED_P2

static inline int cats_native_ljpeg_parse(const uint8_t*s, size_t n, cats_native_ljpeg_info*info)
{
  cats_native_lj_ctx c;
  int rc;
  if (!info)return CATS_NATIVE_LJPEG_INVALID;
  rc = cats_native_lj_headers(s, n, &c);
  if (rc)return rc;
  *info = c.info;
  return 0;
}

static inline int cats_native_ljpeg_decode(const uint8_t*s, size_t n, uint16_t*out, size_t count, cats_native_ljpeg_info*info)
{
  cats_native_lj_ctx ctx;
  cats_native_lj_bits b;
  size_t w, h, nc, y, x, needed;
  unsigned line_since_rst = 0, rst = 0, lines_per_restart = 0, pt, prec;
  int rc;
  if (!s || !out)return CATS_NATIVE_LJPEG_INVALID;
  rc = cats_native_lj_headers(s, n, &ctx);
  if (rc)return rc;
  w = ctx.info.width;
  h = ctx.info.height;
  nc = ctx.info.components;
  prec = ctx.info.precision;
  pt = ctx.info.point_transform;
  if (w > SIZE_MAX / h || w * h > SIZE_MAX / nc)return CATS_NATIVE_LJPEG_OVERFLOW;
  needed = w * h * nc;
  if (count < needed)return CATS_NATIVE_LJPEG_NOSPACE;
  if (ctx.info.restart_interval) {
    if (ctx.info.restart_interval % w)return CATS_NATIVE_LJPEG_UNSUPPORTED;
    lines_per_restart = ctx.info.restart_interval / (unsigned)w;
  }
  b.src = s;
  b.length = n;
  b.pos = ctx.entropy;
  b.left = 0;
  b.cur = 0;
  for (y = 0; y < h; y++) {
    if (lines_per_restart && line_since_rst == lines_per_restart) {
      rc = cats_native_lj_restart(&b, rst);
      if (rc)return rc;
      rst = (rst + 1) & 7;
      line_since_rst = 0;
    }
    for (x = 0; x < w; x++) {
      unsigned c;
      for (c = 0; c < nc; c++) {
        unsigned ci = ctx.scan_ids[c], cat, raw = 0;
        int diff, pr;
        size_t at = (y * w + x) * nc + ci;
        rc = cats_native_lj_symbol(&b, &ctx.tables[ctx.scan_tables[c]], &cat);
        if (rc)return rc;
        if (cat == 16)diff = 32768;
        else if (cat == 0)diff = 0;
        else {
          rc = cats_native_lj_getbits(&b, cat, &raw);
          if (rc)return rc;
          diff = (int)raw;
          if (raw < (1u << (cat - 1)))diff -= (1 << cat) -1;
        }
        if (line_since_rst == 0 && x == 0)pr = 1 << (prec - pt - 1);
        else if (line_since_rst == 0)pr = out[at - nc];
        else if (x == 0)pr = out[at - w * nc];
        else pr = cats_native_lj_predict(ctx.info.predictor, out[at - nc], out[at - w * nc], out[at - (w + 1) * nc]);
        out[at] = (uint16_t)((pr + diff) & 0xffff);
      }
    }
    line_since_rst++;
  }
  /* Require an EOI rather than silently accepting a cut-off entropy stream. */
  b.left = 0;
  if (b.pos + 2 > n)return CATS_NATIVE_LJPEG_TRUNCATED;
  if (s[b.pos] != 255 || s[b.pos + 1] != 0xd9)return CATS_NATIVE_LJPEG_INVALID;
  if (pt) {
    size_t i;
    for (i = 0; i < needed; i++)out[i] = (uint16_t)((uint32_t)out[i] << pt);
  }
  if (info) * info = ctx.info;
  return 0;
}
#endif /* CATS_NATIVE_LJPEG_IMPLEMENTED_P2 */

#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED_P3
#define CATS_NATIVE_LJPEG_IMPLEMENTED_P3

typedef struct cats_native_lj_writer {
  uint8_t *dst;
  size_t cap, pos;
  unsigned bit_acc, bits;
} cats_native_lj_writer;

static int cats_native_lj_emit(cats_native_lj_writer*w, unsigned b)
{
  if (w->pos >= w->cap)return CATS_NATIVE_LJPEG_NOSPACE;
  if (w->dst)w->dst[w->pos] = (uint8_t)b;
  w->pos++;
  return 0;
}

static int cats_native_lj_data_byte(cats_native_lj_writer*w, unsigned b)
{
  int rc = cats_native_lj_emit(w, b);
  if (rc)return rc;
  if (b == 255)return cats_native_lj_emit(w, 0);
  return 0;
}

static int cats_native_lj_write_bits(cats_native_lj_writer*w, unsigned n, unsigned v)
{
  unsigned i;
  int rc;
  for (i = n; i > 0; i--) {
    w->bit_acc = (w->bit_acc << 1)|((v>>(i - 1)) & 1u);
    w->bits++;
    if (w->bits == 8) {
      rc = cats_native_lj_data_byte(w, w->bit_acc);
      if (rc)return rc;
      w->bits = 0;
      w->bit_acc = 0;
    }
  }
  return 0;
}

static int cats_native_lj_byte_align(cats_native_lj_writer*w)
{
  if (w->bits)return cats_native_lj_write_bits(w, 8 - w->bits, (1u << (8 - w->bits)) - 1u);
  return 0;
}

static int cats_native_lj_seg(cats_native_lj_writer*w, unsigned marker, const uint8_t*s, size_t n)
{
  size_t i;
  int rc;
  if (n > 65533)return CATS_NATIVE_LJPEG_OVERFLOW;
  if ((rc = cats_native_lj_emit(w, 255)))return rc;
  if ((rc = cats_native_lj_emit(w, marker)))return rc;
  if ((rc = cats_native_lj_emit(w, (n + 2) >> 8)))return rc;
  if ((rc = cats_native_lj_emit(w, (n + 2) & 255)))return rc;
  for (i = 0; i < n; i++)if ((rc = cats_native_lj_emit(w, s[i])))return rc;
  return 0;
}
#endif /* CATS_NATIVE_LJPEG_IMPLEMENTED_P3 */

#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED_P4
#define CATS_NATIVE_LJPEG_IMPLEMENTED_P4

static inline int cats_native_ljpeg_encode(const uint16_t*pcm, unsigned width, unsigned height, unsigned nc, unsigned precision, unsigned predictor,
    unsigned pt, unsigned restart_interval, uint8_t*dst, size_t cap, size_t*written)
{
  cats_native_lj_writer wr;
  uint8_t frame[6 + 12], dht[34], scan[1 + 8 + 3];
  unsigned y, x, c, row_rst = 0, rst = 0, limit, init;
  size_t i, size;
  int rc;
  if (!pcm || !dst || !written || !width || !height || width > 65535 || height > 65535 || nc < 1 || nc > 4 ||
      precision < 2 || precision > 16 || predictor < 1||predictor>7 || pt >= precision ||
      (restart_interval && (restart_interval % width || restart_interval > 65535)))return CATS_NATIVE_LJPEG_INVALID;
  if (width > SIZE_MAX / height || (size_t)width * height > SIZE_MAX / nc)return CATS_NATIVE_LJPEG_OVERFLOW;
  size = (size_t)width * height * nc;
  limit = precision == 16 ? 65535u : (1u << precision) -1u;
  for (i = 0; i < size; i++)if (pcm[i] > limit || (pcm[i] & ((1u << pt) -1)))return CATS_NATIVE_LJPEG_INVALID;
  wr.dst = dst;
  wr.cap = cap;
  wr.pos = wr.bit_acc = wr.bits = 0;
  if ((rc = cats_native_lj_emit(&wr, 255)))return rc;
  if ((rc = cats_native_lj_emit(&wr, 0xd8)))return rc;
  frame[0] = (uint8_t)precision;
  frame[1] = (uint8_t)(height >> 8);
  frame[2] = (uint8_t)height;
  frame[3] = (uint8_t)(width >> 8);
  frame[4] = (uint8_t)width;
  frame[5] = (uint8_t)nc;
  for (c = 0; c < nc; c++) {
    frame[6 + c * 3] = (uint8_t)(c + 1);
    frame[7 + c * 3] = 0x11;
    frame[8 + c * 3] = 0;
  }
  if ((rc = cats_native_lj_seg(&wr, 0xc3, frame, 6 + nc * 3)))return rc;
  memset(dht, 0, sizeof(dht));
  dht[0] = 0;
  dht[5] = 17;
  for (i = 0; i <= 16; i++)dht[17 + i] = (uint8_t)i;
  if ((rc = cats_native_lj_seg(&wr, 0xc4, dht, sizeof(dht))))return rc;
  if (restart_interval) {
    uint8_t dri[2] = {(uint8_t)(restart_interval >> 8), (uint8_t)restart_interval};
    if ((rc = cats_native_lj_seg(&wr, 0xdd, dri, 2)))return rc;
  }
  scan[0] = (uint8_t)nc;
  for (c = 0; c < nc; c++) {
    scan[1 + c * 2] = (uint8_t)(c + 1);
    scan[2 + c * 2] = 0;
  }
  scan[1 + nc * 2] = (uint8_t)predictor;
  scan[2 + nc * 2] = 0;
  scan[3 + nc * 2] = (uint8_t)pt;
  if ((rc = cats_native_lj_seg(&wr, 0xda, scan, 4 + nc * 2)))return rc;
  init = 1u << (precision - pt - 1);
  for (y = 0; y < height; y++) {
    if (restart_interval && row_rst * width == restart_interval) {
      if ((rc = cats_native_lj_byte_align(&wr)))return rc;
      if ((rc = cats_native_lj_emit(&wr, 255)))return rc;
      if ((rc = cats_native_lj_emit(&wr, 0xd0+rst)))return rc;
      rst = (rst + 1) & 7;
      row_rst = 0;
    }
    for (x = 0; x < width; x++)for (c = 0; c < nc; c++) {
        size_t k = ((size_t)y * width + x) * nc + c;
        unsigned v = pcm[k] >> pt, category;
        int left = 0, above = 0, diag = 0, diff, pred;
        if (x)left = pcm[k - nc] >> pt;
        if (y)above = pcm[k - (size_t)width * nc] >> pt;
        if (x && y)diag = pcm[k - ((size_t)width + 1) * nc] >> pt;
        if (row_rst == 0)pred = x ? left : (int)init;
        else if (x == 0)pred = above;
        else pred = cats_native_lj_predict(predictor, left, above, diag);
        diff = (int)v - pred;
        /* JPEG 16-bit lossless differences are modulo 2^16; category 16 encodes +32768. */
        diff = (int)((unsigned)diff & 65535u);
        if (diff >= 32768)diff -= 65536;
        if (diff == -32768)diff = 32768;
        {
          unsigned mag = (unsigned)(diff < 0 ? -diff : diff);
          category = 0;
          while (mag) {
            mag >>= 1;
            category++;
          }
        }
        if ((rc = cats_native_lj_write_bits(&wr, 5, category)))return rc;
        if (category && category < 16) {
          unsigned bits = diff > 0 ? (unsigned)diff : (unsigned)(diff + ((1 << category) -1));
          if ((rc = cats_native_lj_write_bits(&wr, category, bits)))return rc;
        }
      }
    row_rst++;
  }
  if ((rc = cats_native_lj_byte_align(&wr)))return rc;
  if ((rc = cats_native_lj_emit(&wr, 255)))return rc;
  if ((rc = cats_native_lj_emit(&wr, 0xd9)))return rc;
  *written = wr.pos;
  return 0;
}
#endif /* CATS_NATIVE_LJPEG_IMPLEMENTED_P4 */

#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED_P5
#define CATS_NATIVE_LJPEG_IMPLEMENTED_P5

/* v1741: count the exact stuffed SOF3 bytes for each candidate, then emit
 * only the winner. The Huffman tree includes a pseudo-symbol to reserve the
 * forbidden all-ones code. JPEG's length redistribution caps codes at 16. */
typedef struct cats_lj_table_v1741 {
  uint8_t len[17], counts[16], symbols[17];
  uint16_t code[17];
  unsigned n;
} cats_lj_table_v1741;

static int cats_lj_make_table_v1741(const uint64_t freq[17], cats_lj_table_v1741*t, int fixed)
{
  uint64_t weight[35] = {0};
  int parent[35], bits[18] = {0};
  unsigned order[17], n = 0, end = 18, i, j, k, code = 0;
  memset(t, 0, sizeof(*t));
  if (fixed) {
    t->n = 17;
    t->counts[4] = 17;
    for (i = 0; i < 17; i++) {
      t->len[i] = 5;
      t->symbols[i] = (uint8_t)i;
      t->code[i] = (uint16_t)i;
    }
    return 0;
  }
  for (i = 0; i < 35; i++)parent[i] = -1;
  for (i = 0; i < 17; i++)if (freq[i]) {
      weight[i] = freq[i];
      order[n++] = i;
    }
  if (!n)return CATS_NATIVE_LJPEG_INVALID;
  weight[17] = 1;
  for (;;) {
    int a = -1, b = -1;
    for (i = 0; i < end; i++)if (weight[i] && parent[i] < 0) {
        if (a < 0 || weight[i] < weight[a] || (weight[i] == weight[a] && i > (unsigned)a)) {
          b = a;
          a = (int)i;
        } else if (b < 0 || weight[i] < weight[b] || (weight[i] == weight[b] && i > (unsigned)b))b = (int)i;
      }
    if (b < 0)break;
    if (end >= 35)return CATS_NATIVE_LJPEG_OVERFLOW;
    parent[a] = parent[b] = (int)end;
    weight[end++] = weight[a] + weight[b];
  }
  for (i = 0; i < 18; i++)if (weight[i]) {
      unsigned depth = 0;
      int p = (int)i;
      while (parent[p] >= 0) {
        depth++;
        p = parent[p];
      }
      if (!depth || depth > 17)return CATS_NATIVE_LJPEG_INVALID;
      bits[depth]++;
    }
  for (i = 17; i > 16; i--)while (bits[i]) {
      j = i - 2;
      while (j && !bits[j])j--;
      if (!j || bits[i] < 2)return CATS_NATIVE_LJPEG_INVALID;
      bits[i] -= 2;
      bits[i - 1]++;
      bits[j]--;
      bits[j + 1] += 2;
    }
  /* Drop the pseudo-symbol from the longest length, then assign the shortest
   * lengths to the most frequent actual categories, ties by category. */
  for (i = 16; i && !bits[i]; i--) {} if (!i)return CATS_NATIVE_LJPEG_INVALID;
  bits[i]--;
  for (i = 1; i < n; i++) {
    unsigned sym = order[i];
    j = i;
    while (j && (freq[order[j - 1]] < freq[sym] || (freq[order[j - 1]] == freq[sym] && order[j - 1] > sym))) {
      order[j] = order[j - 1];
      j--;
    }
    order[j] = sym;
  }
  k = 0;
  for (i = 1; i <= 16; i++) {
    t->counts[i - 1] = (uint8_t)bits[i];
    for (j = 0; j < (unsigned)bits[i]; j++) {
      unsigned sym;
      if (k >= n || code >= (1u << i) -1u)return CATS_NATIVE_LJPEG_INVALID;
      sym = order[k];
      t->symbols[k++] = (uint8_t)sym;
      t->len[sym] = (uint8_t)i;
      t->code[sym] = (uint16_t)code++;
    }
    code <<= 1;
  }
  t->n = k;
  return k == n ? 0 : CATS_NATIVE_LJPEG_INVALID;
}

static int cats_lj_residual_v1741(const uint16_t*p, const cats_jpeg_lossless_config_v1741*c, unsigned x, unsigned y, unsigned ch, unsigned pred, unsigned row, unsigned*cat)
{
  size_t stride = (size_t)c->width * c->components, k = (size_t)y * stride + (size_t)x * c->components + ch;
  int a = x ? p[k - c->components] >> c->point_transform : 0, b = y ? p[k - stride] >> c->point_transform : 0, d = x && y ? p[k - stride - c->components] >> c->point_transform : 0;
  int pr = row == 0 ? (x ? a : 1 << (c->precision - c->point_transform - 1)) : x ? cats_native_lj_predict(pred, a, b, d) : b;
  int diff = (int)(((unsigned)((int)(p[k] >> c->point_transform) - pr)) & 65535u);
  unsigned mag;
  if (diff > 32768)diff -= 65536;
  mag = (unsigned)(diff < 0 ? -diff : diff);
  *cat = 0;
  while (mag) {
    mag >>= 1;
    (*cat)++;
  }
  return diff;
}

static int cats_lj_candidate_v1741(const uint16_t*p, const cats_jpeg_lossless_config_v1741*c, unsigned pred, unsigned mode, const cats_lj_table_v1741*t, uint8_t*dst, size_t cap, size_t*size)
{
  cats_native_lj_writer w;
  uint8_t frame[18], dht[4 * 34], scan[12];
  unsigned x, y, ch, i, row = 0, rst = 0, nt = mode == 2 ? c->components : 1;
  size_t n = 0;
  int rc;
  w.dst = dst;
  w.cap = cap;
  w.pos = w.bit_acc = w.bits = 0;
  if ((rc = cats_native_lj_emit(&w, 255)) || (rc = cats_native_lj_emit(&w, 0xd8)))return rc;
  frame[0] = (uint8_t)c->precision;
  frame[1] = (uint8_t)(c->height >> 8);
  frame[2] = (uint8_t)c->height;
  frame[3] = (uint8_t)(c->width >> 8);
  frame[4] = (uint8_t)c->width;
  frame[5] = (uint8_t)c->components;
  for (i = 0; i < c->components; i++) {
    frame[6 + 3 * i] = (uint8_t)(i + 1);
    frame[7 + 3 * i] = 0x11;
    frame[8 + 3 * i] = 0;
  }
  if ((rc = cats_native_lj_seg(&w, 0xc3, frame, 6 + 3 * c->components)))return rc;
  for (i = 0; i < nt; i++) {
    dht[n++] = (uint8_t)i;
    memcpy(dht + n, t[i].counts, 16);
    n += 16;
    memcpy(dht + n, t[i].symbols, t[i].n);
    n += t[i].n;
  }
  if ((rc = cats_native_lj_seg(&w, 0xc4, dht, n)))return rc;
  if (c->restart_interval) {
    uint8_t dri[2] = {(uint8_t)(c->restart_interval >> 8), (uint8_t)c->restart_interval};
    if ((rc = cats_native_lj_seg(&w, 0xdd, dri, 2)))return rc;
  }
  scan[0] = (uint8_t)c->components;
  for (i = 0; i < c->components; i++) {
    scan[1 + 2 * i] = (uint8_t)(i + 1);
    scan[2 + 2 * i] = (uint8_t)(mode == 2 ? i << 4 : 0);
  }
  scan[1 + 2 * c->components] = (uint8_t)pred;
  scan[2 + 2 * c->components] = 0;
  scan[3 + 2 * c->components] = (uint8_t)c->point_transform;
  if ((rc = cats_native_lj_seg(&w, 0xda, scan, 4 + 2 * c->components)))return rc;
  for (y = 0; y < c->height; y++) {
    if (c->restart_interval && row * c->width == c->restart_interval) {
      if ((rc = cats_native_lj_byte_align(&w)) || (rc = cats_native_lj_emit(&w, 255)) || (rc = cats_native_lj_emit(&w, 0xd0+rst)))return rc;
      rst = (rst + 1) & 7;
      row = 0;
    }
    for (x = 0; x < c->width; x++)for (ch = 0; ch < c->components; ch++) {
        unsigned cat;
        int diff = cats_lj_residual_v1741(p, c, x, y, ch, pred, row, &cat);
        const cats_lj_table_v1741*h = t + (mode == 2 ? ch : 0);
        if (!h->len[cat])return CATS_NATIVE_LJPEG_INVALID;
        if ((rc = cats_native_lj_write_bits(&w, h->len[cat], h->code[cat])))return rc;
        if (cat && cat < 16) {
          unsigned raw = diff > 0 ? (unsigned)diff : (unsigned)(diff + ((1 << cat) -1));
          if ((rc = cats_native_lj_write_bits(&w, cat, raw)))return rc;
        }
      }
    row++;
  }
  if ((rc = cats_native_lj_byte_align(&w)) || (rc = cats_native_lj_emit(&w, 255)) || (rc = cats_native_lj_emit(&w, 0xd9)))return rc;
  *size = w.pos;
  return 0;
}
#endif /* CATS_NATIVE_LJPEG_IMPLEMENTED_P5 */

#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED_P6
#define CATS_NATIVE_LJPEG_IMPLEMENTED_P6

static inline int cats_jpeg_lossless_encode_adaptive_v1741(const uint16_t*p, size_t samples, const cats_jpeg_lossless_config_v1741*c, uint8_t**out, size_t*bytes, cats_jpeg_lossless_stats_v1741*stats)
{
  cats_lj_table_v1741 t[4], best[4];
  cats_jpeg_lossless_stats_v1741 st;
  size_t need, i, n, bestn = 0;
  unsigned lo, hi, pred, mode, maxmode, y, x, ch, row;
  int rc;
  uint8_t*dst;
  if (!p || !c || !out || !bytes || !c->width || !c->height || c->width > 65535 || c->height > 65535 || !c->components || c->components > 4 || c->precision < 2 || c->precision > 16 || c->point_transform >= c->precision || c->predictor > 7 || c->table_policy > 2 || c->restart_interval > 65535 || (c->restart_interval % c->width))return CATS_NATIVE_LJPEG_INVALID;
  if (c->width > SIZE_MAX / c->height || (size_t)c->width * c->height > SIZE_MAX / c->components)return CATS_NATIVE_LJPEG_OVERFLOW;
  need = (size_t)c->width * c->height * c->components;
  if (need != samples || need > SIZE_MAX / 2)return CATS_NATIVE_LJPEG_INVALID;
  for (i = 0; i < need; i++)if (p[i] >= (1u << c->precision) || (p[i] & ((1u << c->point_transform) -1)))return CATS_NATIVE_LJPEG_INVALID;
  memset(&st, 0, sizeof(st));
  lo = c->predictor ? c->predictor : 1;
  hi = c->predictor ? c->predictor : 7;
  maxmode = c->table_policy;
  if (c->components == 1 && maxmode == 2)maxmode = 1;
  for (pred = lo; pred <= hi; pred++) {
    uint64_t freq[4][17] = {{0}}, sum[17] = {0};
    row = 0;
    if (maxmode)for (y = 0; y < c->height; y++) {
        if (c->restart_interval && row * c->width == c->restart_interval)row = 0;
        for (x = 0; x < c->width; x++)for (ch = 0; ch < c->components; ch++) {
            unsigned cat;
            (void)cats_lj_residual_v1741(p, c, x, y, ch, pred, row, &cat);
            freq[ch][cat]++;
            sum[cat]++;
          }
        row++;
      }
    for (mode = 0; mode <= maxmode; mode++) {
      unsigned nt = mode == 2 ? c->components : 1;
      memset(t, 0, sizeof(t));
      for (ch = 0; ch < nt; ch++) {
        rc = cats_lj_make_table_v1741(mode == 2 ? freq[ch] : sum, &t[ch], mode == 0);
        if (rc)return rc;
      }
      rc = cats_lj_candidate_v1741(p, c, pred, mode, t, NULL, SIZE_MAX, &n);
      if (rc)return rc;
      st.trials++;
      if (pred == lo && mode == 0)st.baseline_bytes = n;
      if (!bestn || n < bestn) {
        bestn = n;
        memcpy(best, t, sizeof(best));
        st.predictor = pred;
        st.table_mode = mode;
        st.tables = nt;
      }
    }
  }
  if (c->max_bytes && bestn > c->max_bytes)return CATS_NATIVE_LJPEG_NOSPACE;
  dst = (uint8_t*)malloc(bestn);
  if (!dst)return CATS_NATIVE_LJPEG_NOSPACE;
  rc = cats_lj_candidate_v1741(p, c, st.predictor, st.table_mode, best, dst, bestn, &n);
  if (rc || n != bestn) {
    free(dst);
    return rc ? rc : CATS_NATIVE_LJPEG_INVALID;
  }
  st.selected_bytes = n;
  *out = dst;
  *bytes = n;
  if (stats) * stats = st;
  return 0;
}
#endif /* CATS_NATIVE_LJPEG_IMPLEMENTED_P6 */
#endif

#ifndef CATS_JPEG_H_P12
#define CATS_JPEG_H_P12

/* ---- end cats_native_ljpeg.h ---- */

typedef cats_native_ljpeg_info cats_jpeg_lossless_info;

static inline int cats_jpeg_lossless_encode(const uint16_t *samples,
    unsigned width, unsigned height, unsigned channels, unsigned precision,
    unsigned predictor, unsigned point_transform, unsigned restart_interval,
    uint8_t *dst, size_t capacity, size_t *written)
{
  return cats_native_ljpeg_encode(samples, width, height, channels, precision, predictor,
                                  point_transform, restart_interval, dst, capacity, written);
}

static inline int cats_jpeg_lossless_decode(const uint8_t *src, size_t bytes,
    uint16_t *dst, size_t capacity_samples, cats_jpeg_lossless_info *info)
{
  return cats_native_ljpeg_decode(src, bytes, dst, capacity_samples, info);
}
#endif /* CATS_JPEG_H_P12 */

/* v1742: classic TIFF/DNG raw writer and bounded raw-strip reader. The SOF3
 * implementation above is the single canonical JPEG compression core.
 * Define CATS_JPEG_LOSSLESS_IMPLEMENTATION before the first include. */
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_JPEG_H_P13
#define CATS_JPEG_H_P13
#define CATS_DNG_MONO_V1742 0u
#define CATS_DNG_RGB_V1742 1u
#define CATS_DNG_RGGB_V1742 2u
#define CATS_DNG_BGGR_V1742 3u
#define CATS_DNG_GRBG_V1742 4u
#define CATS_DNG_GBRG_V1742 5u


/* v1743: shared strip/tile writer. Tile dimensions are multiples of 16;
 * the complete padded tile is coded. Edge extension preserves CFA phase
 * whenever that phase is present in the image. */
#define CATS_DNG_MAX_TILE_SAMPLES_V1743 (16u*1024u*1024u)


#endif /* CATS_JPEG_H_P13 */

#ifdef __cplusplus
}
#endif

#ifdef CATS_JPEG_IMPLEMENTATION
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#ifndef CATS_JPEG_IMPLEMENTED_P1
#define CATS_JPEG_IMPLEMENTED_P1

/* Header-only helpers have a private prefix to avoid colliding with apps. */
static const unsigned char cats_jpg_zig[64] = {
  0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35,
  42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58,
  59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63
};

static const unsigned char cats_jpg_qy[64] = {
  16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55,
  14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
  18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92,
  49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99
};

static const unsigned char cats_jpg_qc[64] = {
  17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99,
  24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99
};
#endif /* CATS_JPEG_IMPLEMENTED_P1 */

#ifndef CATS_JPEG_IMPLEMENTED_P2
#define CATS_JPEG_IMPLEMENTED_P2

static int cats_jpg_u16(const unsigned char *p)
{
  return (p[0] << 8) | p[1];
}
#endif /* CATS_JPEG_IMPLEMENTED_P2 */

#ifndef CATS_JPEG_IMPLEMENTED_P3
#define CATS_JPEG_IMPLEMENTED_P3

static int cats_jpg_clamp(int x)
{
  return x < 0 ? 0 : x > 255 ? 255 : x;
}

static const double cats_jpg_basis[8][8] = {
  { 0.70710678118654746, 0.98078528040323043, 0.92387953251128674, 0.83146961230254524, 0.70710678118654757, 0.55557023301960229, 0.38268343236508984, 0.19509032201612833 },
  { 0.70710678118654746, 0.83146961230254524, 0.38268343236508984, -0.19509032201612819, -0.70710678118654746, -0.98078528040323043, -0.92387953251128685, -0.55557023301960218 },
  { 0.70710678118654746, 0.55557023301960229, -0.38268343236508973, -0.98078528040323043, -0.70710678118654768, 0.1950903220161283, 0.92387953251128652, 0.83146961230254546 },
  { 0.70710678118654746, 0.19509032201612833, -0.92387953251128674, -0.55557023301960218, 0.70710678118654735, 0.83146961230254546, -0.38268343236508989, -0.98078528040323065 },
  { 0.70710678118654746, -0.19509032201612819, -0.92387953251128685, 0.55557023301960184, 0.70710678118654768, -0.83146961230254512, -0.38268343236509056, 0.98078528040323043 },
  { 0.70710678118654746, -0.55557023301960196, -0.38268343236509034, 0.98078528040323043, -0.70710678118654668, -0.19509032201612803, 0.92387953251128674, -0.83146961230254501 },
  { 0.70710678118654746, -0.83146961230254535, 0.38268343236509, 0.19509032201612878, -0.70710678118654713, 0.98078528040323065, -0.92387953251128641, 0.55557023301960151 },
  { 0.70710678118654746, -0.98078528040323043, 0.92387953251128652, -0.83146961230254512, 0.70710678118654657, -0.55557023301960151, 0.38268343236508956, -0.19509032201612858 }
};

static int cats_jpg_floor_int(double v)
{
  int n = (int)v;
  return (v < (double)n) ? n - 1 : n;
}

static int cats_jpg_round_int(double v)
{
  return v < 0 ? -cats_jpg_floor_int(-v + 0.5) : cats_jpg_floor_int(v + 0.5);
}

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(__FMA__)
/* Four independent samples per vector. Keep the scalar operation order
   and double precision, including at half-integer rounding boundaries. */
#if !defined(__clang__)
__attribute__((optimize("O3")))
#endif
__attribute__((target("avx")))
static void cats_jpg_idct_avx(const int coef[64], const unsigned short q[64],
                              const double b[8][8], unsigned char out[64])
{
  typedef double vec4 __attribute__((vector_size(32)));
  vec4 deq[8][2], transposed[2][8];
  for (int x = 0; x < 8; x += 4)
    for (int u = 0; u < 8; u++) {
      vec4 basis = {b[x][u], b[x+1][u], b[x+2][u], b[x+3][u]};
      transposed[x / 4][u] = basis;
    }
  for (int v = 0; v < 8; v++) {
    for (int h = 0; h < 2; h++) {
      int i = 8 * v + 4 * h;
      vec4 c = {(double)coef[i], (double)coef[i+1], (double)coef[i+2], (double)coef[i+3]};
      vec4 scale = {(double)q[i], (double)q[i+1], (double)q[i+2], (double)q[i+3]};
      deq[v][h] = c * scale;
    }
  }
  for (int y = 0; y < 8; y++) {
    vec4 lo = {0}, hi = {0};
    for (int v = 0; v < 8; v++) {
      lo += deq[v][0] * b[y][v];
      hi += deq[v][1] * b[y][v];
    }
    double t[8];
    memcpy(t, &lo, sizeof lo);
    memcpy(t + 4, &hi, sizeof hi);
    for (int x = 0; x < 8; x += 4) {
      vec4 sum = {0};
      for (int u = 0; u < 8; u++) {
        sum += transposed[x / 4][u] * t[u];
      }
      sum = sum * 0.25 + 128.5;
      for (int i = 0; i < 4; i++)
        out[y * 8 + x + i] = (unsigned char)cats_jpg_clamp(cats_jpg_floor_int(sum[i]));
    }
  }
}
#endif
static void cats_jpg_idct(const int qcoef[64], const unsigned short q[64],
                          const double b[8][8], unsigned char out[64])
{
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(__FMA__)
  if (__builtin_cpu_supports("avx")) {
    cats_jpg_idct_avx(qcoef, q, b, out);
    return;
  }
#endif
  /* Dequantize once. Accumulate independent columns in parallel while
     preserving the summation order of each output sample. */
  double t[8][8] = {{0}}, row[8];
  for (int v = 0; v < 8; v++) {
    for (int u = 0; u < 8; u++)
      row[u] = (double)qcoef[v * 8 + u] * q[v * 8 + u];
    for (int y = 0; y < 8; y++)
      for (int u = 0; u < 8; u++) t[y][u] += b[y][v] * row[u];
  }
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      double a = b[x][0] * t[y][0] + b[x][1] * t[y][1]
               + b[x][2] * t[y][2] + b[x][3] * t[y][3]
               + b[x][4] * t[y][4] + b[x][5] * t[y][5]
               + b[x][6] * t[y][6] + b[x][7] * t[y][7];
      out[y * 8 + x] = (unsigned char)cats_jpg_clamp(cats_jpg_floor_int(a * 0.25 + 128.5));
    }
  }
}

static void cats_jpg_fdct(const unsigned char input[64], const unsigned char q[64],
                          const double b[8][8], int output[64])
{
  double t[8][8];
  int y, x, u, v;
  for (v = 0; v < 8; v++) for (x = 0; x < 8; x++) {
      double a = 0;
      for (y = 0; y < 8; y++) a += b[y][v] * ((int)input[y * 8 + x] - 128);
      t[v][x] = a;
    }
  for (v = 0; v < 8; v++) for (u = 0; u < 8; u++) {
      double a = 0;
      for (x = 0; x < 8; x++) a += b[x][u] * t[v][x];
      a = a / (4.0 * q[v * 8 + u]);
      output[v * 8 + u] = (int)(cats_jpg_round_int(a));
    }
}

typedef struct cats_jpg_huff {
  unsigned short prefix[256]; /* high byte: bit count, low byte: symbol */
  unsigned char counts[16], vals[256];
  unsigned short codes[256];
  unsigned char sizes[256];
  int mincode[17], maxcode[17], valptr[17], n;
} cats_jpg_huff;

static int cats_jpg_huff_init(cats_jpg_huff *h)
{
  int i, j, k = 0, code = 0, n = 0;
  for (i = 0; i < 16; i++) n += h->counts[i];
  if (n < 1 || n > 256) return 0;
  h->n = n;
  memset(h->prefix, 0, sizeof h->prefix);
  for (i = 1; i <= 16; i++) {
    if (h->counts[i - 1]) {
      h->mincode[i] = code;
      h->valptr[i] = k;
    } else {
      h->mincode[i] = -1;
      h->valptr[i] = -1;
    }
    for (j = 0; j < h->counts[i - 1]; j++) {
      if (code >= (1 << i)) return 0;
      if (i <= 8) {
        int start = code << (8 - i);
        for (int z = 0; z < (1 << (8 - i)); z++)
          h->prefix[start + z] = (unsigned short)((i << 8) | h->vals[k]);
      }
      h->codes[h->vals[k]] = (unsigned short)code;
      h->sizes[h->vals[k]] = (unsigned char)i;
      ++code;
      ++k;
    }
    h->maxcode[i] = code - 1;
    code <<= 1;
  }
  return k == n;
}

typedef struct cats_jpg_bits {
  const unsigned char *p,*end;
  uint64_t data;
  int nbits, error;
} cats_jpg_bits;

static int cats_jpg_bit(cats_jpg_bits *bs)
{
  int x;
  if (bs->error) return -1;
  if (!bs->nbits) {
    unsigned c;
    if (bs->p >= bs->end) {
      bs->error = 1;
      return -1;
    }
    c = *bs->p++;
    if (c == 255) {
      if (bs->p >= bs->end || *bs->p++ != 0) {
        bs->error = 1;
        return -1;
      }
    }
    bs->data = c;
    bs->nbits = 8;
  }
  x = (int)((bs->data >> (--bs->nbits)) & 1u);
  return x;
}

/* Buffer whole entropy bytes only. Never read through a marker, even
   when a Huffman code ends in the last few bits before a restart. */
static inline void cats_jpg_fill(cats_jpg_bits *bs)
{
  if (bs->nbits >= 16) return;
  const unsigned char *p = bs->p;
  if (bs->end - p >= 4) {
    uint32_t w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                 ((uint32_t)p[2] << 8) | p[3];
    uint32_t inv = ~w;
    if (!((inv - 0x01010101u) & ~inv & 0x80808080u)) {
      bs->data = (bs->data << 32) | w;
      bs->nbits += 32;
      bs->p += 4;
      return;
    }
  }
  while (bs->nbits < 16 && p < bs->end) {
    unsigned byte = *p;
    if (byte == 255) {
      if (bs->end - p < 2 || p[1]) break;
      p++;
    }
    bs->data = (bs->data << 8) | byte;
    bs->nbits += 8;
    p++;
  }
  bs->p = p;
}

static int cats_jpg_get(cats_jpg_bits *bs, int n)
{
  if (n < 0 || n > 16 || bs->error) {
    bs->error = 1;
    return -1;
  }
  if (bs->nbits < n) cats_jpg_fill(bs);
  if (bs->nbits >= n) {
    bs->nbits -= n;
    return (int)((bs->data >> bs->nbits) & ((1u << n) - 1));
  }
  bs->error = 1;
  return -1;
}

static int cats_jpg_symbol(cats_jpg_bits *bs, const cats_jpg_huff *h)
{
  int i, code = 0, bit, idx;
  if (bs->error) return -1;
  cats_jpg_fill(bs);
  if (bs->nbits >= 8) {
    unsigned entry = h->prefix[(bs->data >> (bs->nbits - 8)) & 255];
    if (entry) {
      bs->nbits -= entry >> 8;
      return entry & 255;
    }
  }
  for (i = 1; i <= 16; i++) {
    bit = cats_jpg_bit(bs);
    if (bit < 0)return -1;
    code = (code << 1) | bit;
    if (h->mincode[i] >= 0 && code <= h->maxcode[i]) {
      idx = h->valptr[i] + code - h->mincode[i];
      if (idx < 0 || idx >= h->n) {
        bs->error = 1;
        return -1;
      }
      return h->vals[idx];
    }
  }
  bs->error = 1;
  return -1;
}

static int cats_jpg_receive(cats_jpg_bits *bs, int n, int *out)
{
  int v;
  if (n == 0) {
    *out = 0;
    return 1;
  }
  v = cats_jpg_get(bs, n);
  if (v < 0)return 0;
  *out = (v < (1 << (n - 1))) ? v + 1 - (1 << n) : v;
  return 1;
}

typedef struct cats_jpg_comp {
  int id, h, v, tq, dc, ac, pred;
  unsigned char blocks[16][64];
} cats_jpg_comp;

typedef struct cats_jpg_decoder {
  unsigned w, h, nc, mh, mv, ri;
  int scan_n;
  int scan_idx[3];
  unsigned short quant[4][64];
  unsigned char qpresent[4], hpresent[2][4];
  cats_jpg_huff huff[2][4];
  cats_jpg_comp comp[3];
} cats_jpg_decoder;
#endif /* CATS_JPEG_IMPLEMENTED_P3 */

#ifndef CATS_JPEG_IMPLEMENTED_P4
#define CATS_JPEG_IMPLEMENTED_P4

static int cats_jpg_coefficients(cats_jpg_bits *bs, cats_jpg_decoder *d, cats_jpg_comp *c,
                          int coef[64])
{
  memset(coef, 0, 64 * sizeof(int));
  int s, delta, k = 1, run, sz, v;
  const cats_jpg_huff *dc = &d->huff[0][c->dc],*ac = &d->huff[1][c->ac];
  s = cats_jpg_symbol(bs, dc);
  if (s < 0 || s > 11 || !cats_jpg_receive(bs, s, &delta))return 0;
  if ((delta > 0 && c->pred > INT_MAX - delta) ||
      (delta < 0 && c->pred < INT_MIN - delta)) return 0;
  c->pred += delta;
  coef[0] = c->pred;
  while (k < 64) {
    /* Decode run, magnitude and sign together for common short codes. */
    cats_jpg_fill(bs);
    if (bs->nbits >= 16) {
      unsigned bits = (unsigned)(bs->data >> (bs->nbits - 16));
      unsigned entry = ac->prefix[(bits >> 8) & 255];
      unsigned len = entry >> 8, size = entry & 15;
      if (len && size && size <= 10 && len + size <= 16) {
        unsigned sign = 1u << (size - 1);
        unsigned mask = 2 * sign - 1;
        int value = (int)((bits >> (16 - len - size)) & mask);
        bs->nbits -= len + size;
        k += (entry >> 4) & 15;
        if (k >= 64) return 0;
        coef[cats_jpg_zig[k++]] = value < (int)sign ? value - (int)mask : value;
        continue;
      }
    }
    s = cats_jpg_symbol(bs, ac);
    if (s < 0)return 0;
    if (s == 0)break;
    run = s >> 4;
    sz = s & 15;
    if (sz == 0) {
      if (run != 15)return 0;
      k += 16;
      if (k > 64)return 0;
      continue;
    }
    k += run;
    if (k >= 64 || sz > 10 || !cats_jpg_receive(bs, sz, &v))return 0;
    coef[cats_jpg_zig[k++]] = v;
  }
  return !bs->error;
}

static int cats_jpg_restart(cats_jpg_bits *bs, int expected)
{
  int marker;
  if (bs->nbits >= 8) return 0;
  bs->nbits = 0;
  if (bs->end - bs->p < 2 || *bs->p++ != 255)return 0;
  do {
    if (bs->p >= bs->end)return 0;
    marker = *bs->p++;
  } while (marker == 255);
  return marker == (0xd0+expected);
}

static int cats_jpg_parse_dqt(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  size_t k = 0;
  int t, i, j;
  while (k < n) {
    t = p[k++];
    if ((t >> 4) != 0 || (t & 15) > 3 || n - k < 64)return 0;
    t &= 15;
    for (i = 0; i < 64; i++) {
      j = p[k++];
      if (!j)return 0;
      d->quant[t][cats_jpg_zig[i]] = (unsigned short)j;
    }
    d->qpresent[t] = 1;
  }
  return k == n;
}

static int cats_jpg_parse_dht(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  size_t k = 0;
  int t, c, i, sum;
  while (k < n) {
    t = p[k++];
    if ((t >> 4) > 1 || (t & 15) > 3 || n - k < 16)return 0;
    c = t >> 4;
    t &= 15;
    memset(&d->huff[c][t], 0, sizeof(d->huff[c][t]));
    sum = 0;
    for (i = 0; i < 16; i++)sum += d->huff[c][t].counts[i] = p[k++];
    if (sum < 1 || sum > 256 || n - k < (size_t)sum)return 0;
    memcpy(d->huff[c][t].vals, p + k, (size_t)sum);
    k += (size_t)sum;
    if (!cats_jpg_huff_init(&d->huff[c][t]))return 0;
    d->hpresent[c][t] = 1;
  }
  return k == n;
}

static int cats_jpg_parse_sof(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  int i, mh = 0, mv = 0;
  if (n < 6 || p[0] != 8)return 0;
  d->h = (unsigned)cats_jpg_u16(p + 1);
  d->w = (unsigned)cats_jpg_u16(p + 3);
  d->nc = p[5];
  if (!d->w || !d->h || (d->nc != 1 && d->nc != 3) || n != 6 + 3 * d->nc)return 0;
  for (i = 0; i < (int)d->nc; i++) {
    cats_jpg_comp *c = &d->comp[i];
    c->id = p[6 + 3 * i];
    c->h = p[7 + 3 * i] >> 4;
    c->v = p[7 + 3 * i] & 15;
    c->tq = p[8 + 3 * i];
    if (!c->h || !c->v || c->h > 4 || c->v > 4 || c->h * c->v > 16 || c->tq > 3)return 0;
    if (c->h > mh)mh = c->h;
    if (c->v > mv)mv = c->v;
    if (i && c->id == d->comp[0].id)return 0;
    if (i == 2 && c->id == d->comp[1].id)return 0;
  }
  d->mh = (unsigned)mh;
  d->mv = (unsigned)mv;
  if (d->nc == 3)for (i = 0; i < 3; i++) {
      if (mh % d->comp[i].h || mv % d->comp[i].v)return 0;
    }
  return 1;
}

static int cats_jpg_parse_sos(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  int i, j, id, sel, found;
  if (n < 1 || p[0] != d->nc || n != 1 + 2 * d->nc + 3)return 0;
  d->scan_n = (int)d->nc;
  for (i = 0; i < (int)d->nc; i++) {
    id = p[1 + 2 * i];
    sel = p[2 + 2 * i];
    found = -1;
    for (j = 0; j < (int)d->nc; j++)if (d->comp[j].id == id)found = j;
    if (found < 0 || (sel >> 4) > 3 || (sel & 15) > 3)return 0;
    for (j = 0; j < i; j++)if (d->scan_idx[j] == found)return 0;
    d->scan_idx[i] = found;
    d->comp[found].dc = sel >> 4;
    d->comp[found].ac = sel & 15;
    if (!d->qpresent[d->comp[found].tq] ||
        !d->hpresent[0][sel >> 4] || !d->hpresent[1][sel & 15])return 0;
  }
  /* Baseline sequential Huffman, full spectral scan. */
  return p[n - 3] == 0 && p[n - 2] == 63 && p[n - 1] == 0;
}

/* Progressive JPEG decoder: multiple DC/AC spectral scans with refinement.
 * Kept in the existing cats_jpeg.h to avoid a second JPEG codec or SDK.
 * Coefficients are held until all entropy scans complete, then a single IDCT
 * pass is performed. The 384 MiB coefficient cap bounds untrusted input.
 */
typedef struct cats_jpg_prog_comp {
  int *coeff;
  unsigned bw, bh, stride, rows;
  unsigned char stage[64]; /* 255 before first scan, otherwise current Al */
} cats_jpg_prog_comp;

static int cats_jpg_prog_entropy_block(cats_jpg_bits *bs, cats_jpg_decoder *d,
                                       cats_jpg_comp *c, int *co, unsigned ss, unsigned se, unsigned ah,
                                       unsigned al, unsigned *eobrun)
{
  unsigned k;
  int s, r, v, delta;
  int bit;
  const int p1 = (int)(1u << al);
  if (ss == 0) {
    if (ah == 0) {
      s = cats_jpg_symbol(bs, &d->huff[0][c->dc]);
      if (s < 0 || s > 11 || !cats_jpg_receive(bs, s, &delta))return 0;
      if ((delta > 0 && c->pred > INT_MAX - delta) || (delta < 0 && c->pred < INT_MIN - delta))return 0;
      c->pred += delta;
      if (c->pred > INT_MAX / p1 || c->pred < INT_MIN / p1)return 0;
      co[0] = c->pred * p1;
    } else {
      bit = cats_jpg_bit(bs);
      if (bit < 0)return 0;
      if (bit)co[0] |= p1;
    }
    return !bs->error;
  }
  if (ah == 0) {
    if (*eobrun) {
      --*eobrun;
      return 1;
    }
    for (k = ss; k <= se;) {
      s = cats_jpg_symbol(bs, &d->huff[1][c->ac]);
      if (s < 0)return 0;
      r = s >> 4;
      s &= 15;
      if (!s) {
        if (r == 15) {
          if (k + 16u > se + 1u)return 0;
          k += 16u;
          continue;
        }
        *eobrun = 1u << r;
        if (r) {
          v = cats_jpg_get(bs, r);
          if (v < 0)return 0;
          *eobrun += (unsigned)v;
        }
        --*eobrun;
        break;
      }
      if (s > 10 || k + (unsigned)r > se)return 0;
      k += (unsigned)r;
      if (!cats_jpg_receive(bs, s, &delta))return 0;
      co[cats_jpg_zig[k++]] = delta * p1;
    }
  } else {
    /* Refine existing nonzero coefficients and optionally introduce one.
     * EOBRUN covers whole blocks, but their nonzeros still have refinement
     * bits in the entropy stream. */
    k = ss;
    if (!*eobrun) {
      while (k <= se) {
        unsigned char z;
        int newcoef = 0;
        s = cats_jpg_symbol(bs, &d->huff[1][c->ac]);
        if (s < 0)return 0;
        r = s >> 4;
        s &= 15;
        if (s == 1) {
          bit = cats_jpg_bit(bs);
          if (bit < 0)return 0;
          newcoef = bit ? p1 : -p1;
        } else if (s != 0)return 0;
        if (s == 0 && r != 15) {
          *eobrun = 1u << r;
          if (r) {
            v = cats_jpg_get(bs, r);
            if (v < 0)return 0;
            *eobrun += (unsigned)v;
          }
          break;
        }
        /* r counts only zero-valued coefficients, not refinements. */
        while (k <= se) {
          z = cats_jpg_zig[k];
          if (co[z] != 0) {
            bit = cats_jpg_bit(bs);
            if (bit < 0)return 0;
            if (bit && !(co[z]&p1))co[z] += co[z] > 0 ? p1 : -p1;
          } else {
            if (r == 0)break;
            --r;
          }
          ++k;
        }
        if (s == 1) {
          if (k > se || co[cats_jpg_zig[k]] != 0)return 0;
          co[cats_jpg_zig[k++]] = newcoef;
        } else {
          /* A ZRL consumes sixteen zero slots, including the
           * final slot at k; a new huffman symbol follows it. */
          if (r || k > se)return 0;
          ++k;
        }
      }
    }
    if (*eobrun) {
      while (k <= se) {
        const unsigned z = cats_jpg_zig[k++];
        if (co[z] != 0) {
          bit = cats_jpg_bit(bs);
          if (bit < 0)return 0;
          if (bit && !(co[z]&p1))co[z] += co[z] > 0 ? p1 : -p1;
        }
      }
      --*eobrun;
    }
  }
  return !bs->error;
}

static int cats_jpg_prog_scan(cats_jpg_decoder *d, cats_jpg_prog_comp pc[3],
                              const unsigned char *s, size_t n, const unsigned char *end,
                              const unsigned char **next)
{
  int indices[3], ns, i, j, sel, found;
  unsigned ss, se, ah, al, mx, my, units, unit, rest = 0, eobrun = 0;
  cats_jpg_bits bs;
  if (n < 6)return 0;
  ns = s[0];
  if (ns < 1 || ns > (int)d->nc || n != (size_t)(4 + 2 * ns))return 0;
  for (i = 0; i < ns; i++) {
    found = -1;
    sel = s[2 + 2 * i];
    for (j = 0; j < (int)d->nc; j++)if (d->comp[j].id == s[1 + 2 * i])found = j;
    if (found < 0 || (sel >> 4) > 3 || (sel & 15) > 3)return 0;
    for (j = 0; j < i; j++)if (indices[j] == found)return 0;
    indices[i] = found;
    d->comp[found].dc = sel >> 4;
    d->comp[found].ac = sel & 15;
  }
  ss = s[n - 3];
  se = s[n - 2];
  ah = s[n - 1] >> 4;
  al = s[n - 1] & 15;
  if (ss > se || se > 63 || al > 13 || ah > 13 || (ah && ah != al + 1) ||
      (ss == 0 && se != 0) || (ss != 0 && ns != 1))return 0;
  for (i = 0; i < ns; i++) {
    cats_jpg_comp *c = &d->comp[indices[i]];
    if (!d->qpresent[c->tq])return 0;
    if (ss == 0 && ah == 0 && !d->hpresent[0][c->dc])return 0;
    if (ss != 0 && !d->hpresent[1][c->ac])return 0;
    for (j = (int)ss; j <= (int)se; j++) {
      if (ah == 0 ? pc[indices[i]].stage[j] != 255 : pc[indices[i]].stage[j] != ah)return 0;
    }
  }
  memset(&bs, 0, sizeof(bs));
  bs.p = *next;
  bs.end = end;
  for (i = 0; i < (int)d->nc; i++)d->comp[i].pred = 0;
  if (ns > 1) {
    mx = (d->w + d->mh * 8u-1u) / (d->mh * 8u);
    my = (d->h + d->mv * 8u-1u) / (d->mv * 8u);
  } else {
    mx = pc[indices[0]].bw;
    my = pc[indices[0]].bh;
  }
  if (mx == 0 || my == 0 || mx > UINT_MAX / my)return 0;
  units = mx * my;
  for (unit = 0; unit < units; unit++) {
    for (i = 0; i < ns; i++) {
      cats_jpg_comp *c = &d->comp[indices[i]];
      cats_jpg_prog_comp *q = &pc[indices[i]];
      unsigned ix, iy, xcount = ns == 1 ? 1u : (unsigned)c->h;
      unsigned ycount = ns == 1 ? 1u : (unsigned)c->v;
      for (iy = 0; iy < ycount; iy++)for (ix = 0; ix < xcount; ix++) {
          unsigned bx = ns == 1 ? unit % mx : unit % mx * (unsigned)c->h + ix;
          unsigned by = ns == 1 ? unit / mx : unit / mx * (unsigned)c->v + iy;
          int *co;
          if (bx >= q->stride || by >= q->rows)return 0;
          co = q->coeff + ((size_t)by * q->stride + bx) * 64u;
          if (!cats_jpg_prog_entropy_block(&bs, d, c, co, ss, se, ah, al, &eobrun))return 0;
        }
    }
    if (d->ri && (unit + 1u) % d->ri == 0u && unit + 1u != units) {
      if (eobrun || !cats_jpg_restart(&bs, (int)(rest++ & 7u)))return 0;
      for (i = 0; i < (int)d->nc; i++)d->comp[i].pred = 0;
    }
  }
  if (eobrun)return 0;
  if (bs.nbits >= 8 || bs.p >= end || *bs.p != 255)return 0;
  *next = bs.p;
  for (i = 0; i < ns; i++)for (j = (int)ss; j <= (int)se; j++)pc[indices[i]].stage[j] = (unsigned char)al;
  return 1;
}
#endif /* CATS_JPEG_IMPLEMENTED_P4 */

#ifndef CATS_JPEG_IMPLEMENTED_P5
#define CATS_JPEG_IMPLEMENTED_P5

/* libjpeg-compatible chroma reconstruction: planes are kept at component resolution, then "fancy" (triangle)
 * upsampling and fixed-point YCbCr->RGB are applied the way libjpeg/libjpeg-turbo do, so pixels match system decoders. */
typedef struct { unsigned char *p; size_t stride; unsigned w, h; } cats_jpg_plane;
#endif /* CATS_JPEG_IMPLEMENTED_P5 */

#ifndef CATS_JPEG_IMPLEMENTED_P6
#define CATS_JPEG_IMPLEMENTED_P6

static void cats_jpg_planes_free(cats_jpg_plane pl[3])
{
  for (int i = 0; i < 3; i++) { free(pl[i].p); pl[i].p = NULL; }
}

static int cats_jpg_planes_alloc(const cats_jpg_decoder *d, unsigned mx, unsigned my, cats_jpg_plane pl[3])
{
  memset(pl, 0, 3 * sizeof(pl[0]));
  for (int i = 0; i < (int)d->nc && i < 3; i++) {
    pl[i].w = mx * (unsigned)d->comp[i].h * 8u;
    pl[i].h = my * (unsigned)d->comp[i].v * 8u;
    pl[i].stride = pl[i].w;
    pl[i].p = (unsigned char *)malloc((size_t)pl[i].w * pl[i].h);
    if (!pl[i].p) { cats_jpg_planes_free(pl); return 0; }
  }
  return 1;
}

static void cats_jpg_plane_put(cats_jpg_plane *pl, const cats_jpg_comp *c, unsigned mcu_x, unsigned mcu_y)
{
  for (unsigned j = 0; j < (unsigned)(c->h * c->v); j++) {
    unsigned bx = mcu_x * (unsigned)c->h + j % (unsigned)c->h, by = mcu_y * (unsigned)c->v + j / (unsigned)c->h;
    for (unsigned y = 0; y < 8; y++)
      memcpy(pl->p + (size_t)(by * 8 + y) * pl->stride + bx * 8, c->blocks[j] + y * 8, 8);
  }
}
#endif /* CATS_JPEG_IMPLEMENTED_P6 */

#ifndef CATS_JPEG_IMPLEMENTED_P7
#define CATS_JPEG_IMPLEMENTED_P7

/* one output row of component plane upsampled to full width; returns pointer into row (length >= w) */
static void cats_jpg_up_row(const cats_jpg_plane *pl, unsigned dw, unsigned dh, unsigned fh, unsigned fv,
                            unsigned oy, unsigned w, unsigned char *out, int *tmp)
{
  unsigned i;
  if (fv == 2 && dh > 0) {
    unsigned r = oy >> 1, nb = (oy & 1) ? r + 1 : (r ? r - 1 : 0);
    const unsigned char *a, *b;
    if (nb >= dh) nb = dh - 1;
    if (r >= dh) r = dh - 1;
    a = pl->p + (size_t)r * pl->stride; b = pl->p + (size_t)nb * pl->stride;
    for (i = 0; i < dw; i++) tmp[i] = 3 * a[i] + b[i];
    if (fh == 2) {
      for (i = 0; i < dw; i++) {
        unsigned x0 = 2 * i, x1 = 2 * i + 1;
        int t = tmp[i];
        if (x0 < w) out[x0] = (unsigned char)(i == 0 ? (t * 4 + 8) >> 4 : (3 * t + tmp[i - 1] + 8) >> 4);
        if (x1 < w) out[x1] = (unsigned char)(i == dw - 1 ? (t * 4 + 7) >> 4 : (3 * t + tmp[i + 1] + 7) >> 4);
      }
    } else {
      int bias = (oy & 1) ? 2 : 1;
      for (i = 0; i < w && i < dw; i++) out[i] = (unsigned char)((tmp[i] + bias) >> 2);
    }
  } else {
    unsigned r = oy / (fv ? fv : 1);
    const unsigned char *a;
    if (r >= dh) r = dh - 1;
    a = pl->p + (size_t)r * pl->stride;
    if (fh == 2) {
      for (i = 0; i < dw; i++) {
        unsigned x0 = 2 * i, x1 = 2 * i + 1;
        int t = a[i];
        if (x0 < w) out[x0] = (unsigned char)(i == 0 ? t : (3 * t + a[i - 1] + 1) >> 2);
        if (x1 < w) out[x1] = (unsigned char)(i == dw - 1 ? t : (3 * t + a[i + 1] + 2) >> 2);
      }
    } else {
      for (i = 0; i < w && i < dw; i++) out[i] = a[i];
    }
  }
}

static int cats_jpg_finish_rows(const cats_jpg_decoder *d, const cats_jpg_plane pl[3], unsigned char *out, unsigned first, unsigned last)
{
  unsigned w = d->w, h = d->h, x, y;
  if (d->nc == 1) {
    for (y = first; y < last; y++) memcpy(out + (size_t)y * w, pl[0].p + (size_t)y * pl[0].stride, w);
    return 1;
  }
  {
    unsigned dw[3], dh[3], fh[3], fv[3];
    unsigned char *row[3];
    int *tmp = (int *)malloc(sizeof(int) * (w + 2));
    int cr_r[256], cb_b[256], cr_g[256], cb_g[256];
    int i;
    for (i = 0; i < 256; i++) {
      int v = i - 128;
      cr_r[i] = (91881 * v + 32768) >> 16;
      cb_b[i] = (116130 * v + 32768) >> 16;
      cr_g[i] = -46802 * v;
      cb_g[i] = -22554 * v + 32768;
    }
    row[0] = row[1] = row[2] = NULL;
    if (!tmp) return 0;
    for (i = 0; i < 3; i++) {
      const cats_jpg_comp *c = &d->comp[i];
      dw[i] = (w * (unsigned)c->h + d->mh - 1) / d->mh;
      dh[i] = (h * (unsigned)c->v + d->mv - 1) / d->mv;
      fh[i] = d->mh / (unsigned)c->h;
      fv[i] = d->mv / (unsigned)c->v;
      if (d->mh % (unsigned)c->h || d->mv % (unsigned)c->v || fh[i] > 2 || fv[i] > 2) fh[i] = fv[i] = 0;
      if (i) { row[i] = (unsigned char *)malloc(w + 2); if (!row[i]) { free(row[1]); free(tmp); return 0; } }
    }
    for (y = first; y < last; y++) {
      const unsigned char *yr = pl[0].p + (size_t)y * pl[0].stride;
      unsigned char *o = out + (size_t)y * w * 3;
      for (i = 1; i < 3; i++) {
        if (fh[i]) cats_jpg_up_row(&pl[i], dw[i], dh[i], fh[i], fv[i], y, w, row[i], tmp);
        else {
          const cats_jpg_comp *c = &d->comp[i];
          unsigned sy = y * (unsigned)c->v / d->mv;
          for (x = 0; x < w; x++) row[i][x] = pl[i].p[(size_t)sy * pl[i].stride + x * (unsigned)c->h / d->mh];
        }
      }
      for (x = 0; x < w; x++) {
        int Y = yr[x], cb = row[1][x], cr = row[2][x];
        o[x * 3] = (unsigned char)cats_jpg_clamp(Y + cr_r[cr]);
        o[x * 3 + 1] = (unsigned char)cats_jpg_clamp(Y + ((cb_g[cb] + cr_g[cr]) >> 16));
        o[x * 3 + 2] = (unsigned char)cats_jpg_clamp(Y + cb_b[cb]);
      }
    }
    free(row[1]); free(row[2]); free(tmp);
  }
  return 1;
}

#ifdef CATS_JPEG_PTHREADS
#include <pthread.h>
/* Entropy decoding is sequential. Double-buffer batches so the previous
   batch can be transformed while the next one is being read. */
typedef struct {
  int coef[64];
  const unsigned short *quant;
  unsigned char *dst;
  size_t stride;
} cats_jpg_work;
typedef struct {
  cats_jpg_work blocks[4096];
  unsigned count;
} cats_jpg_batch;

static void *cats_jpg_transform_batch(void *arg)
{
  cats_jpg_batch *batch = (cats_jpg_batch *)arg;
  for (unsigned i = 0; i < batch->count; i++) {
    cats_jpg_work *w = &batch->blocks[i];
    unsigned char block[64];
    cats_jpg_idct(w->coef, w->quant, cats_jpg_basis, block);
    for (unsigned y = 0; y < 8; y++)
      memcpy(w->dst + y * w->stride, block + y * 8, 8);
  }
  return NULL;
}

typedef struct {
  const cats_jpg_decoder *d;
  const cats_jpg_plane *pl;
  unsigned char *out;
  unsigned first, last;
  int ok;
} cats_jpg_rows;

static void *cats_jpg_convert_rows(void *arg)
{
  cats_jpg_rows *r = (cats_jpg_rows *)arg;
  r->ok = cats_jpg_finish_rows(r->d, r->pl, r->out, r->first, r->last);
  return NULL;
}
#endif
#endif /* CATS_JPEG_IMPLEMENTED_P7 */

#ifndef CATS_JPEG_IMPLEMENTED_P8
#define CATS_JPEG_IMPLEMENTED_P8

static int cats_jpg_planes_finish(const cats_jpg_decoder *d, const cats_jpg_plane pl[3], unsigned char *out)
{
#ifdef CATS_JPEG_PTHREADS
  if (d->nc == 3 && (size_t)d->w * d->h >= 1048576) {
    cats_jpg_rows rows[4];
    pthread_t threads[3];
    int started[3], ok = 1;
    for (unsigned i = 0; i < 4; i++) {
      cats_jpg_rows job = {d, pl, out, d->h * i / 4, d->h * (i + 1) / 4, 0};
      rows[i] = job;
      if (i < 3) {
        started[i] = pthread_create(&threads[i], NULL, cats_jpg_convert_rows, &rows[i]) == 0;
        if (started[i]) continue;
      }
      cats_jpg_convert_rows(&rows[i]);
    }
    for (unsigned i = 0; i < 3; i++)
      if (started[i]) pthread_join(threads[i], NULL);
    for (unsigned i = 0; i < 4; i++) ok &= rows[i].ok;
    return ok;
  }
#endif
  return cats_jpg_finish_rows(d, pl, out, 0, d->h);
}

static int cats_jpg_progressive_decode(const unsigned char *data, size_t size,
                                       cats_jpeg_image *output)
{
  cats_jpg_plane planes[3] = {{0}};
  cats_jpg_decoder *d = NULL;
  cats_jpg_prog_comp pc[3];
  const unsigned char *p = data + 2,*end = data + size;
  unsigned char *pixels = NULL;
  size_t output_size = 0, coeff_bytes = 0;
  int status = CATS_JPEG_INVALID, seen_sof = 0, seen_scan = 0, seen_eoi = 0;
  unsigned i, mx, my, mcu_x, mcu_y, mcu_w, mcu_h;
  int marker, seglen;
  memset(pc, 0, sizeof(pc));
  d = (cats_jpg_decoder*)calloc(1, sizeof(*d));
  if (!d)return CATS_JPEG_NOMEM;
  while (p < end) {
    const unsigned char *s;
    size_t n;
    if (*p++ != 255)goto end_progressive;
    do {
      if (p >= end)goto end_progressive;
      marker = *p++;
    } while (marker == 255);
    if (marker == 0xd9) {
      seen_eoi = 1;
      break;
    }
    if (marker == 0 || marker == 0xd8 || marker == 0x01 ||
        (marker >= 0xd0 && marker <= 0xd7) || end - p < 2)goto end_progressive;
    seglen = cats_jpg_u16(p);
    p += 2;
    if (seglen < 2 || (size_t)(end - p) < (size_t)seglen - 2u)goto end_progressive;
    s = p;
    n = (size_t)seglen - 2u;
    p += n;
    if (marker == 0xdb) {
      if (!cats_jpg_parse_dqt(d, s, n))goto end_progressive;
    } else if (marker == 0xc4) {
      if (!cats_jpg_parse_dht(d, s, n))goto end_progressive;
    } else if (marker == 0xc2) {
      if (seen_sof++ || !cats_jpg_parse_sof(d, s, n))goto end_progressive;
      if ((size_t)d->w * d->h * d->nc > 268435456u) {
        status = CATS_JPEG_UNSUPPORTED;
        goto end_progressive;
      }
      output_size = (size_t)d->w * d->h * d->nc;
      mx = (d->w + d->mh * 8u-1u) / (d->mh * 8u);
      my = (d->h + d->mv * 8u-1u) / (d->mv * 8u);
      for (i = 0; i < d->nc; i++) {
        cats_jpg_prog_comp *q = &pc[i];
        cats_jpg_comp *c = &d->comp[i];
        size_t blocks, bytes;
        q->stride = mx * (unsigned)c->h;
        q->rows = my * (unsigned)c->v;
        q->bw = (d->w * (unsigned)c->h + (d->mh * 8u-1u)) / (d->mh * 8u);
        q->bh = (d->h * (unsigned)c->v + (d->mv * 8u-1u)) / (d->mv * 8u);
        blocks = (size_t)q->stride * q->rows;
        if (blocks > SIZE_MAX / (64u * sizeof(int)))goto end_progressive;
        bytes = blocks * 64u * sizeof(int);
        if (bytes > 402653184u-coeff_bytes) {
          status = CATS_JPEG_UNSUPPORTED;
          goto end_progressive;
        }
        coeff_bytes += bytes;
        q->coeff = (int*)calloc(blocks * 64u, sizeof(int));
        if (!q->coeff) {
          status = CATS_JPEG_NOMEM;
          goto end_progressive;
        }
        memset(q->stage, 255, sizeof(q->stage));
      }
    } else if (marker == 0xdd) {
      if (n != 2)goto end_progressive;
      d->ri = (unsigned)cats_jpg_u16(s);
    } else if (marker == 0xda) {
      if (!seen_sof || !cats_jpg_prog_scan(d, pc, s, n, end, &p))goto end_progressive;
      ++seen_scan;
    } else if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4) {
      status = CATS_JPEG_UNSUPPORTED;
      goto end_progressive;
    }
  }
  if (!seen_sof || !seen_scan || !seen_eoi)goto end_progressive;
  for (i = 0; i < d->nc; i++) {
    unsigned k;
    for (k = 0; k < 64; k++)if (pc[i].stage[k] == 255)goto end_progressive;
  }
  pixels = (unsigned char*)malloc(output_size);
  if (!pixels) {
    status = CATS_JPEG_NOMEM;
    goto end_progressive;
  }
  mcu_w = d->mh * 8u;
  mcu_h = d->mv * 8u;
  mx = (d->w + mcu_w - 1u) / mcu_w;
  my = (d->h + mcu_h - 1u) / mcu_h;
  if (!cats_jpg_planes_alloc(d, mx, my, planes)) { status = CATS_JPEG_NOMEM; goto end_progressive; }
  for (mcu_y = 0; mcu_y < my; mcu_y++)for (mcu_x = 0; mcu_x < mx; mcu_x++) {
      for (i = 0; i < d->nc; i++) {
        cats_jpg_comp *c = &d->comp[i];
        cats_jpg_prog_comp *q = &pc[i];
        unsigned j;
        for (j = 0; j < (unsigned)(c->h * c->v); j++) {
          unsigned bx = mcu_x * (unsigned)c->h + j % (unsigned)c->h;
          unsigned by = mcu_y * (unsigned)c->v + j / (unsigned)c->h;
          cats_jpg_idct(q->coeff + ((size_t)by * q->stride + bx) * 64u,
                        d->quant[c->tq], cats_jpg_basis, c->blocks[j]);
        }
      }
      for (i = 0; i < d->nc; i++)cats_jpg_plane_put(&planes[i], &d->comp[i], mcu_x, mcu_y);
    }
  if (cats_jpg_planes_finish(d, planes, pixels) != 1) { status = CATS_JPEG_NOMEM; goto end_progressive; }
  output->pixels = pixels;
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  pixels = NULL;
  status = CATS_JPEG_OK;
end_progressive:
  cats_jpg_planes_free(planes);
  for (i = 0; i < 3; i++)free(pc[i].coeff);
  free(pixels);
  free(d);
  return status;
}

static inline void cats_jpeg_free(void *p)
{
  free(p);
}

static inline int cats_jpeg_decode(const void *src, size_t size, cats_jpeg_image *output)
{
  const unsigned char *data = (const unsigned char*)src, *p,*end;
  cats_jpg_decoder *d = NULL;
  cats_jpg_bits bs;
  unsigned char *result = NULL;
  cats_jpg_plane planes[3] = {{0}};
  size_t result_size;
  int seen_sof = 0, have_scan = 0, status = CATS_JPEG_INVALID;
  int marker, i, j, seglen;
#ifdef CATS_JPEG_PTHREADS
  cats_jpg_batch *batches = NULL, *batch = NULL;
  pthread_t worker;
  int running = 0;
#endif
  unsigned mx, my, mcu_w, mcu_h, mcu_x, mcu_y, mcu_idx = 0, total_mcus;
  if (!output)return CATS_JPEG_INVALID;
  memset(output, 0, sizeof(*output));
  if (!data || size < 4 || data[0] != 255 || data[1] != 0xd8)return CATS_JPEG_INVALID;
  d = (cats_jpg_decoder*)calloc(1, sizeof(*d));
  if (!d)return CATS_JPEG_NOMEM;
  p = data + 2;
  end = data + size;
  while (p < end) {
    if (*p++ != 255)goto finish;
    do {
      if (p >= end)goto finish;
      marker = *p++;
    } while (marker == 255);
    if (marker == 0xd9)break;
    if (marker == 0xd8 || marker == 0 || marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7))goto finish;
    if (end - p < 2)goto finish;
    seglen = cats_jpg_u16(p);
    p += 2;
    if (seglen < 2 || (size_t)(end - p) < (size_t)seglen - 2)goto finish;
    {
      const unsigned char *s = p;
      size_t n = (size_t)seglen - 2;
      if (marker == 0xdb) {
        if (!cats_jpg_parse_dqt(d, s, n))goto finish;
      } else if (marker == 0xc4) {
        if (!cats_jpg_parse_dht(d, s, n))goto finish;
      } else if (marker == 0xc0) {
        if (seen_sof++ || !cats_jpg_parse_sof(d, s, n))goto finish;
      } else if (marker == 0xc2) {
        free(d);
        return cats_jpg_progressive_decode(data, size, output);
      } else if (marker == 0xdd) {
        if (n != 2)goto finish;
        d->ri = (unsigned)cats_jpg_u16(s);
      } else if (marker == 0xda) {
        if (!seen_sof || have_scan++ || !cats_jpg_parse_sos(d, s, n))goto finish;
        p += n;
        break;
      } else if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4) {
        status = CATS_JPEG_UNSUPPORTED;
        goto finish;
      }
    }
    p += (size_t)seglen - 2;
  }
  if (!have_scan)goto finish;
  if ((size_t)d->w > SIZE_MAX / (size_t)d->h / d->nc)goto finish;
  result_size = (size_t)d->w * d->h * d->nc;
  if (result_size > 268435456u) {
    status = CATS_JPEG_UNSUPPORTED;
    goto finish;
  }
  result = (unsigned char*)malloc(result_size);
  if (!result) {
    status = CATS_JPEG_NOMEM;
    goto finish;
  }
  memset(&bs, 0, sizeof(bs));
  bs.p = p;
  bs.end = end;
  mcu_w = d->mh * 8;
  mcu_h = d->mv * 8;
  mx = (d->w + mcu_w - 1) / mcu_w;
  my = (d->h + mcu_h - 1) / mcu_h;
  if ((size_t)mx * my > UINT_MAX)goto finish;
  total_mcus = mx * my;
  if (!cats_jpg_planes_alloc(d, mx, my, planes)) { status = CATS_JPEG_NOMEM; goto finish; }
#ifdef CATS_JPEG_PTHREADS
  if ((size_t)d->w * d->h >= 1048576) {
    batch = batches = (cats_jpg_batch *)malloc(2 * sizeof(*batch));
    if (batch) batch->count = 0;
  }
#endif
  for (mcu_y = 0; mcu_y < my; mcu_y++)for (mcu_x = 0; mcu_x < mx; mcu_x++) {
      for (i = 0; i < d->scan_n; i++) {
        cats_jpg_comp *c = &d->comp[d->scan_idx[i]];
        cats_jpg_plane *pl = &planes[d->scan_idx[i]];
        for (j = 0; j < c->h * c->v; j++) {
#ifdef CATS_JPEG_PTHREADS
          if (batch) {
            cats_jpg_work *w = &batch->blocks[batch->count++];
            if (!cats_jpg_coefficients(&bs, d, c, w->coef))goto finish;
            w->quant = d->quant[c->tq];
            w->stride = pl->stride;
            w->dst = pl->p + (size_t)(mcu_y * c->v + j / c->h) * 8 * pl->stride
                            + (mcu_x * c->h + j % c->h) * 8;
            if (batch->count == sizeof(batch->blocks) / sizeof(batch->blocks[0])) {
              if (running) pthread_join(worker, NULL);
              running = pthread_create(&worker, NULL, cats_jpg_transform_batch, batch) == 0;
              if (!running) cats_jpg_transform_batch(batch);
              batch = batch == batches ? batches + 1 : batches;
              batch->count = 0;
            }
            continue;
          }
#endif
          int coef[64];
          if (!cats_jpg_coefficients(&bs, d, c, coef))goto finish;
          cats_jpg_idct(coef, d->quant[c->tq], cats_jpg_basis, c->blocks[j]);
        }
#ifdef CATS_JPEG_PTHREADS
        if (batch) continue;
#endif
        cats_jpg_plane_put(pl, c, mcu_x, mcu_y);
      }
      ++mcu_idx;
      if (d->ri && (mcu_idx % d->ri) == 0 && mcu_idx != total_mcus) {
        if (!cats_jpg_restart(&bs, (int)(mcu_idx / d->ri - 1) % 8))goto finish;
        for (i = 0; i < (int)d->nc; i++)d->comp[i].pred = 0;
      }
    }
  /* A completed baseline scan must terminate with EOI. Reject truncation. */
  {
    const unsigned char *tail = bs.p;
    if (bs.nbits >= 8 || tail >= end || *tail != 255)goto finish;
    while (tail < end && *tail == 255)tail++;
    if (tail >= end || *tail != 0xd9)goto finish;
  }
#ifdef CATS_JPEG_PTHREADS
  if (batch) cats_jpg_transform_batch(batch);
  if (running) { pthread_join(worker, NULL); running = 0; }
#endif
  if (cats_jpg_planes_finish(d, planes, result) != 1) { status = CATS_JPEG_NOMEM; goto finish; }
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  output->pixels = result;
  result = NULL;
  status = CATS_JPEG_OK;
finish:
#ifdef CATS_JPEG_PTHREADS
  if (running) pthread_join(worker, NULL);
  free(batches);
#endif
  cats_jpg_planes_free(planes);
  free(result);
  free(d);
  return status;
}
#endif /* CATS_JPEG_IMPLEMENTED_P8 */

#ifndef CATS_JPEG_IMPLEMENTED_P9
#define CATS_JPEG_IMPLEMENTED_P9

static const unsigned char cats_jpg_dc_y_counts[16] = {
  0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0
};

static const unsigned char cats_jpg_dc_c_counts[16] = {
  0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0
};

static const unsigned char cats_jpg_ac_y_counts[16] = {
  0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 125
};

static const unsigned char cats_jpg_ac_c_counts[16] = {
  0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 119
};

static const unsigned char cats_jpg_dc_values[12] = {
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
};

static const unsigned char cats_jpg_ac_y_values[162] = {
  0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41,
  0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1,
  0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62,
  0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27,
  0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44,
  0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
  0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74,
  0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
  0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2,
  0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5,
  0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8,
  0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1,
  0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3,
  0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa
};

static const unsigned char cats_jpg_ac_c_values[162] = {
  0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12,
  0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14,
  0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15,
  0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17,
  0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37,
  0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a,
  0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65,
  0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78,
  0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a,
  0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3,
  0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5,
  0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7,
  0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9,
  0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2,
  0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa
};

typedef struct cats_jpg_writer {
  unsigned char *data;
  size_t size, cap;
  unsigned bits;
  int nbits, fail;
} cats_jpg_writer;

static int cats_jpg_put(cats_jpg_writer *w, unsigned char c)
{
  unsigned char *p;
  size_t next;
  if (w->fail)return 0;
  if (w->size == w->cap) {
    if (w->cap > SIZE_MAX / 2) {
      w->fail = 1;
      return 0;
    }
    next = w->cap ? w->cap * 2 : 512;
    p = (unsigned char*)realloc(w->data, next);
    if (!p) {
      w->fail = 1;
      return 0;
    }
    w->data = p;
    w->cap = next;
  }
  w->data[w->size++] = c;
  return 1;
}

static void cats_jpg_w16(cats_jpg_writer *w, unsigned x)
{
  cats_jpg_put(w, (unsigned char)(x >> 8));
  cats_jpg_put(w, (unsigned char)x);
}

static void cats_jpg_marker(cats_jpg_writer *w, unsigned char c)
{
  cats_jpg_put(w, 255);
  cats_jpg_put(w, c);
}

static void cats_jpg_bits_write(cats_jpg_writer *w, unsigned v, int count)
{
  if (w->fail || count < 0 || count > 16) {
    w->fail = 1;
    return;
  }
  v &= (count ? ((1u << count) -1u) : 0u);
  w->bits = (w->bits << count) | v;
  w->nbits += count;
  while (w->nbits >= 8) {
    unsigned char c = (unsigned char)(w->bits >> (w->nbits - 8));
    cats_jpg_put(w, c);
    if (c == 255)cats_jpg_put(w, 0);
    w->nbits -= 8;
  }
}

static int cats_jpg_category(int x)
{
  unsigned v = (unsigned)(x < 0 ? -x : x);
  int count = 0;
  while (v) {
    v >>= 1;
    count++;
  }
  return count;
}

static void cats_jpg_write_symbol(cats_jpg_writer *w, const cats_jpg_huff *h, int s)
{
  if (s < 0 || s > 255 || !h->sizes[s]) {
    w->fail = 1;
    return;
  }
  cats_jpg_bits_write(w, h->codes[s], h->sizes[s]);
}

static void cats_jpg_write_value(cats_jpg_writer *w, int v, int n)
{
  if (n)cats_jpg_bits_write(w, (unsigned)(v < 0 ? v + (1 << n) -1 : v), n);
}

static void cats_jpg_write_dc(cats_jpg_writer *w, const cats_jpg_huff *dc,
                              int first, int *pred)
{
  int delta = first - *pred, cat = cats_jpg_category(delta);
  *pred = first;
  if (cat > 11) {
    w->fail = 1;
    return;
  }
  cats_jpg_write_symbol(w, dc, cat);
  cats_jpg_write_value(w, delta, cat);
}

static void cats_jpg_write_ac(cats_jpg_writer *w, const cats_jpg_huff *ac,
                              const int coef[64])
{
  int i, run = 0, v, cat;
  for (i = 1; i < 64; i++) {
    v = coef[cats_jpg_zig[i]];
    if (!v) {
      ++run;
      continue;
    }
    while (run >= 16) {
      cats_jpg_write_symbol(w, ac, 0xf0);
      run -= 16;
    }
    cat = cats_jpg_category(v);
    if (cat > 10) {
      w->fail = 1;
      return;
    }
    cats_jpg_write_symbol(w, ac, (run << 4) | cat);
    cats_jpg_write_value(w, v, cat);
    run = 0;
  }
  if (run)cats_jpg_write_symbol(w, ac, 0);
}

static void cats_jpg_write_block(cats_jpg_writer *w, const cats_jpg_huff *dc,
                                 const cats_jpg_huff *ac, const int coef[64], int *pred)
{
  cats_jpg_write_dc(w, dc, coef[0], pred);
  cats_jpg_write_ac(w, ac, coef);
}

static void cats_jpg_flush_bits(cats_jpg_writer *w)
{
  if (w->nbits)cats_jpg_bits_write(w, (1u << (8-w->nbits)) - 1u, 8 - w->nbits);
}

static int cats_jpg_make_huff(cats_jpg_huff *h, const unsigned char cnt[16],
                              const unsigned char *vals, int n)
{
  memset(h, 0, sizeof(*h));
  memcpy(h->counts, cnt, 16);
  memcpy(h->vals, vals, (size_t)n);
  return cats_jpg_huff_init(h) && h->n == n;
}

static void cats_jpg_write_dht(cats_jpg_writer *w, int cls, int table,
                               const cats_jpg_huff *h)
{
  int i;
  cats_jpg_marker(w, 0xc4);
  cats_jpg_w16(w, 19 + (unsigned)h->n);
  cats_jpg_put(w, (unsigned char)((cls << 4) | table));
  for (i = 0; i < 16; i++)cats_jpg_put(w, h->counts[i]);
  for (i = 0; i < h->n; i++)cats_jpg_put(w, h->vals[i]);
}

static void cats_jpg_write_dqt(cats_jpg_writer *w, int table, const unsigned char q[64])
{
  int i;
  cats_jpg_marker(w, 0xdb);
  cats_jpg_w16(w, 67);
  cats_jpg_put(w, (unsigned char)table);
  for (i = 0; i < 64; i++)cats_jpg_put(w, q[cats_jpg_zig[i]]);
}

static unsigned cats_jpg_sample_v1707(const unsigned char *p, unsigned channels, unsigned plane)
{
  int value;
  if (channels == 1) value = p[0];
  else if (plane == 0) value = cats_jpg_floor_int(0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2] + 0.5);
  else if (plane == 1) value = cats_jpg_floor_int(-0.168736 * p[0] - 0.331264 * p[1] + 0.5 * p[2] + 128.5);
  else value = cats_jpg_floor_int(0.5 * p[0] - 0.418688 * p[1] - 0.081312 * p[2] + 128.5);
  return (unsigned)cats_jpg_clamp(value);
}

static void cats_jpg_fill_block_v1707(const unsigned char *pixels, unsigned w, unsigned h,
                                      unsigned channels, unsigned sx, unsigned sy, unsigned plane, unsigned hs, unsigned vs,
                                      int planar, unsigned char block[64])
{
  unsigned x, y, dx = plane ? hs : 1u, dy = plane ? vs : 1u;
  unsigned pw = (w + dx - 1u) / dx, ph = (h + dy - 1u) / dy;
  if (planar && plane) {
    size_t cn = (size_t)pw * ph;
    pixels += (size_t)w * h + (plane - 1u) * cn;
  }
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      unsigned ix = sx + x < pw ? sx + x : pw - 1u, iy = sy + y < ph ? sy + y : ph - 1u;
      unsigned sum = 0, ax, ay;
      if (planar) {
        block[y * 8u+x] = pixels[(size_t)iy * pw + ix];
        continue;
      }
      for (ay = 0; ay < dy; ay++)for (ax = 0; ax < dx; ax++) {
          unsigned px = ix * dx + ax, py = iy * dy + ay;
          if (px >= w)px = w - 1u;
          if (py >= h)py = h - 1u;
          sum += cats_jpg_sample_v1707(pixels + ((size_t)py * w + px) * channels, channels, plane);
        }
      block[y * 8u+x] = (unsigned char)((sum + dx * dy / 2u) / (dx * dy));
    }
}

static void cats_jpg_rst_v1707(cats_jpg_writer *w, unsigned *rst, int pred[3])
{
  cats_jpg_flush_bits(w);
  cats_jpg_marker(w, (unsigned char)(0xd0u+(*rst & 7u)));
  ++*rst;
  pred[0] = pred[1] = pred[2] = 0;
}

static int cats_jpg_encode_impl(const unsigned char *pixels, unsigned width, unsigned height,
                                unsigned channels, int quality,
                                unsigned char **encoded, size_t *encoded_size, int progressive,
                                unsigned sampling, unsigned ri, int planar)
{
  cats_jpg_writer w;
  cats_jpg_huff *h = NULL;
  unsigned char q[2][64], block[64];
  int coef[64], pred[3] = {0, 0, 0};
  unsigned x, y, i, j, plane, nc, hs, vs, mx, my, unit = 0, rst = 0;
  int scale, status = CATS_JPEG_INVALID;
  if (!encoded || !encoded_size)return CATS_JPEG_INVALID;
  *encoded = NULL;
  *encoded_size = 0;
  if (!pixels || !width || !height || width > 65535 || height > 65535 ||
      (channels != 1 && channels != 3 && channels != 4) || quality < 1 || quality > 100)
    return CATS_JPEG_INVALID;
  if ((size_t)width > SIZE_MAX / (size_t)height / channels)return CATS_JPEG_INVALID;
  nc = channels == 1 ? 1 : 3;
  if (sampling > 2u || ri > 65535u || (nc == 1 && sampling))return CATS_JPEG_INVALID;
  hs = sampling ? 2u : 1u;
  vs = sampling == 2u ? 2u : 1u;
  mx = (width + 8u * hs - 1u) / (8u * hs);
  my = (height + 8u * vs - 1u) / (8u * vs);
  memset(&w, 0, sizeof(w));
  h = (cats_jpg_huff*)calloc(4, sizeof(*h));
  if (!h)return CATS_JPEG_NOMEM;
  if (!cats_jpg_make_huff(&h[0], cats_jpg_dc_y_counts, cats_jpg_dc_values, 12) ||
      !cats_jpg_make_huff(&h[1], cats_jpg_ac_y_counts, cats_jpg_ac_y_values, 162) ||
      !cats_jpg_make_huff(&h[2], cats_jpg_dc_c_counts, cats_jpg_dc_values, 12) ||
      !cats_jpg_make_huff(&h[3], cats_jpg_ac_c_counts, cats_jpg_ac_c_values, 162)) goto finish;
  scale = quality < 50 ? 5000 / quality : 200 - 2 * quality;
  for (i = 0; i < 64; i++) {
    j = (unsigned)((cats_jpg_qy[i] * scale + 50) / 100);
    q[0][i] = (unsigned char)(j < 1 ? 1 : j > 255 ? 255 : j);
    j = (unsigned)((cats_jpg_qc[i] * scale + 50) / 100);
    q[1][i] = (unsigned char)(j < 1 ? 1 : j > 255 ? 255 : j);
  }
  cats_jpg_marker(&w, 0xd8);
  cats_jpg_marker(&w, 0xe0);
  cats_jpg_w16(&w, 16);
  {
    static const unsigned char jfif[14] = {
      'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0
    };
    for (i = 0; i < 14; i++)cats_jpg_put(&w, jfif[i]);
  }
  cats_jpg_write_dqt(&w, 0, q[0]);
  if (nc == 3)cats_jpg_write_dqt(&w, 1, q[1]);
  cats_jpg_marker(&w, progressive ? 0xc2 : 0xc0);
  cats_jpg_w16(&w, 8 + 3 * nc);
  cats_jpg_put(&w, 8);
  cats_jpg_w16(&w, height);
  cats_jpg_w16(&w, width);
  cats_jpg_put(&w, (unsigned char)nc);
  for (i = 0; i < nc; i++) {
    cats_jpg_put(&w, (unsigned char)(i + 1));
    cats_jpg_put(&w, (unsigned char)(i ? 0x11u : (hs << 4u) | vs));
    cats_jpg_put(&w, (unsigned char)(i ? 1 : 0));
  }
  cats_jpg_write_dht(&w, 0, 0, &h[0]);
  cats_jpg_write_dht(&w, 1, 0, &h[1]);
  if (nc == 3) {
    cats_jpg_write_dht(&w, 0, 1, &h[2]);
    cats_jpg_write_dht(&w, 1, 1, &h[3]);
  }
  if (ri) {
    cats_jpg_marker(&w, 0xdd);
    cats_jpg_w16(&w, 4);
    cats_jpg_w16(&w, ri);
  }
  /* DC scan first. Progressive mode defers the AC bands to a separate
   * non-interleaved scan for each channel. No EOBRUN optimization is needed. */
  cats_jpg_marker(&w, 0xda);
  cats_jpg_w16(&w, 6 + 2 * nc);
  cats_jpg_put(&w, (unsigned char)nc);
  for (i = 0; i < nc; i++) {
    cats_jpg_put(&w, (unsigned char)(i + 1));
    cats_jpg_put(&w, (unsigned char)(i ? 0x11 : 0x00));
  }
  cats_jpg_put(&w, 0);
  cats_jpg_put(&w, progressive ? 0 : 63);
  cats_jpg_put(&w, 0);
  for (y = 0; y < my; y++)for (x = 0; x < mx; x++) {
      for (plane = 0; plane < nc; plane++) {
        unsigned bx, by, nx = plane ? 1u : hs, ny = plane ? 1u : vs;
        for (by = 0; by < ny; by++)for (bx = 0; bx < nx; bx++) {
            cats_jpg_fill_block_v1707(pixels, width, height, channels, (x * nx + bx) * 8u,
                                      (y * ny + by) * 8u, plane, hs, vs, planar, block);
            cats_jpg_fdct(block, q[plane ? 1 : 0], cats_jpg_basis, coef);
            if (progressive)cats_jpg_write_dc(&w, &h[plane ? 2 : 0], coef[0], &pred[plane]);
            else cats_jpg_write_block(&w, &h[plane ? 2 : 0], &h[plane ? 3 : 1], coef, &pred[plane]);
          }
      }
      ++unit;
      if (ri && unit % ri == 0u && unit != mx * my)cats_jpg_rst_v1707(&w, &rst, pred);
    }
  cats_jpg_flush_bits(&w);
  if (progressive)for (plane = 0; plane < nc; plane++) {
      unsigned dx = plane ? hs : 1u, dy = plane ? vs : 1u;
      unsigned bw = (width + 8u * dx - 1u) / (8u * dx), bh = (height + 8u * dy - 1u) / (8u * dy);
      unit = rst = 0;
      cats_jpg_marker(&w, 0xda);
      cats_jpg_w16(&w, 8);
      cats_jpg_put(&w, 1);
      cats_jpg_put(&w, (unsigned char)(plane + 1));
      cats_jpg_put(&w, (unsigned char)(plane ? 0x11 : 0x00));
      cats_jpg_put(&w, 1);
      cats_jpg_put(&w, 63);
      cats_jpg_put(&w, 0);
      for (y = 0; y < bh; y++)for (x = 0; x < bw; x++) {
          cats_jpg_fill_block_v1707(pixels, width, height, channels, x * 8u, y * 8u, plane, hs, vs, planar, block);
          cats_jpg_fdct(block, q[plane ? 1 : 0], cats_jpg_basis, coef);
          cats_jpg_write_ac(&w, &h[plane ? 3 : 1], coef);
          ++unit;
          if (ri && unit % ri == 0u && unit != bw * bh)cats_jpg_rst_v1707(&w, &rst, pred);
        }
      cats_jpg_flush_bits(&w);
    }
  cats_jpg_marker(&w, 0xd9);
  if (w.fail) {
    status = CATS_JPEG_NOMEM;
    goto finish;
  }
  *encoded = w.data;
  *encoded_size = w.size;
  w.data = NULL;
  status = CATS_JPEG_OK;
finish:
  free(w.data);
  free(h);
  return status;
}
#endif /* CATS_JPEG_IMPLEMENTED_P9 */

#ifndef CATS_JPEG_IMPLEMENTED_P10
#define CATS_JPEG_IMPLEMENTED_P10

static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                   unsigned channels, int quality,
                                   unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpg_encode_impl(pixels, width, height, channels, quality, encoded, encoded_size, 0, 0, 0, 0);
}
#endif /* CATS_JPEG_IMPLEMENTED_P10 */

#ifndef CATS_JPEG_IMPLEMENTED_P11
#define CATS_JPEG_IMPLEMENTED_P11

#endif /* CATS_JPEG_IMPLEMENTED_P11 */

#ifndef CATS_JPEG_IMPLEMENTED_P12
#define CATS_JPEG_IMPLEMENTED_P12


#endif /* CATS_JPEG_IMPLEMENTED_P12 */

#ifndef CATS_JPEG_IMPLEMENTED_P14
#define CATS_JPEG_IMPLEMENTED_P14


#endif /* CATS_JPEG_IMPLEMENTED_P14 */

#ifndef CATS_JPEG_IMPLEMENTED_P16
#define CATS_JPEG_IMPLEMENTED_P16


#endif /* CATS_JPEG_IMPLEMENTED_P16 */

#ifndef CATS_JPEG_IMPLEMENTED_P17
#define CATS_JPEG_IMPLEMENTED_P17


#endif /* CATS_JPEG_IMPLEMENTED_P17 */
#endif /* CATS_JPEG_IMPLEMENTATION */

/* v1396: JPEG-LS (ITU-T T.87 / ISO/IEC 14495-1), independent LOCO-I
 * encoder. Original code, MPL-2.0. Does not require CATS_JPEG_IMPLEMENTATION.
 * Gray or RGB line-interleaved, 2..16 bit samples; default presets.
 * Input is unsigned, unshifted interleaved uint16_t. Output malloc-owned. */
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned width, height, channels, bits, near_lossless;
} cats_jpegls_config;
typedef struct {
  size_t samples, bytes, regular_samples, run_samples, run_interruptions, escape_codes, stuffed_bytes;
} cats_jpegls_stats;
typedef struct {
  uint8_t *p;
  size_t n, cap;
  unsigned acc, used, room;
  int bad;
  cats_jpegls_stats *st;
} cats_jpegls__writer;
static inline void cats_jpegls__byte(cats_jpegls__writer *b, unsigned v)
{
  if (b->bad)return;
  if (b->n == b->cap) {
    size_t nc = b->cap ? b->cap * 2 : 1024;
    uint8_t *p;
    if (nc <= b->cap) {
      b->bad = 1;
      return;
    }
    p = (uint8_t*)realloc(b->p, nc);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = nc;
  }
  b->p[b->n++] = (uint8_t)v;
}
static inline void cats_jpegls__word(cats_jpegls__writer *b, unsigned v)
{
  cats_jpegls__byte(b, v >> 8);
  cats_jpegls__byte(b, v & 255);
}
static inline void cats_jpegls__bits(cats_jpegls__writer *b, unsigned n, unsigned v)
{
  while (n && !b->bad) {
    unsigned bit = (v >> (--n)) & 1u;
    b->acc = (b->acc << 1) | bit;
    if (++b->used == b->room) {
      unsigned a = b->acc;
      cats_jpegls__byte(b, a);
      b->used = b->acc = 0;
      b->room = a == 255 ? 7 : 8;
      if (a == 255)b->st->stuffed_bytes++;
    }
  }
}
static inline void cats_jpegls__zeros(cats_jpegls__writer *b, unsigned n)
{
  while (n && !b->bad) {
    unsigned k = n > 24 ? 24 : n;
    cats_jpegls__bits(b, k, 0);
    n -= k;
  }
}
static inline void cats_jpegls__flush(cats_jpegls__writer *b)
{
  if (b->used || b->room == 7)cats_jpegls__bits(b, b->room - b->used, 0);
  b->room = 8;
}
static inline int cats_jpegls__clip(int x, int lo, int hi)
{
  return x < lo ? lo : x > hi ? hi : x;
}
static inline int cats_jpegls__max(int a, int b)
{
  return a > b ? a : b;
}
static inline unsigned cats_jpegls__log2ceil(unsigned n)
{
  unsigned b = 0;
  while (n > 1) {
    n = (n + 1) >> 1;
    b++;
  }
  return b;
}
typedef struct {
  int a, b, c, n, nn;
} cats_jpegls__ctx;
typedef struct {
  int maxval, near, step, range, t1, t2, t3;
  unsigned qbpp, limit;
  cats_jpegls__ctx ctx[367];
  unsigned ri[3];
} cats_jpegls__state;
static const uint8_t cats_jpegls__j[32] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15};
static inline void cats_jpegls__init(cats_jpegls__state *s, const cats_jpegls_config *c)
{
  int f, t1, t2, t3;
  memset(s, 0, sizeof(*s));
  s->maxval = (int)((1u << c->bits) -1);
  s->near = (int)c->near_lossless;
  s->step = 2 * s->near + 1;
  s->range = (s->maxval + 2 * s->near) / s->step + 1;
  s->qbpp = cats_jpegls__log2ceil((unsigned)s->range);
  s->limit = 2 * (c->bits + (c->bits > 8 ? c->bits : 8));
  if (s->maxval >= 128) {
    f = ((s->maxval < 4095 ? s->maxval : 4095) +128) / 256;
    t1 = f + 2 + 3 * s->near;
    t2 = 4 * f + 3 + 5 * s->near;
    t3 = 17 * f + 4 + 7 * s->near;
  } else {
    f = 256 / (s->maxval + 1);
    t1 = cats_jpegls__max(2, 3 / f + 3 * s->near);
    t2 = cats_jpegls__max(3, 7 / f + 5 * s->near);
    t3 = cats_jpegls__max(4, 21 / f + 7 * s->near);
  }
  /* Default threshold CLAMP in T.87: out-of-range values use the lower bound. */
  s->t1 = t1 < s->near + 1 || t1 > s->maxval ? s->near + 1 : t1;
  s->t2 = t2 < s->t1 || t2 > s->maxval ? s->t1 : t2;
  s->t3 = t3 < s->t2 || t3 > s->maxval ? s->t2 : t3;
  for (unsigned i = 0; i < 367; i++) {
    s->ctx[i].a = cats_jpegls__max(2, (s->range + 32) / 64);
    s->ctx[i].n = 1;
  }
}
static inline int cats_jpegls__gradient(const cats_jpegls__state *s, int d)
{
  if (d <= -s->t3)return -4;
  if (d <= -s->t2)return -3;
  if (d <= -s->t1)return -2;
  if (d < -s->near)return -1;
  if (d <= s->near)return 0;
  if (d < s->t1)return 1;
  if (d < s->t2)return 2;
  if (d < s->t3)return 3;
  return 4;
}
static inline int cats_jpegls__err(const cats_jpegls__state *s, int d)
{
  d = d >= 0 ? (d + s->near) / s->step : -((s->near - d) / s->step);
  if (d < 0)d += s->range;
  if (d >= (s->range + 1) / 2)d -= s->range;
  return d;
}
static inline unsigned cats_jpegls__rice_k(int a, int n)
{
  unsigned k = 0;
  while (((uint32_t)n << k) < (unsigned)a)k++;
  return k;
}
static inline void cats_jpegls__golomb(cats_jpegls__writer *b, const cats_jpegls__state *s, unsigned e, unsigned k, unsigned limit)
{
  unsigned q = e >> k, threshold = limit - s->qbpp - 1;
  if (q < threshold) {
    cats_jpegls__zeros(b, q);
    cats_jpegls__bits(b, 1, 1);
    cats_jpegls__bits(b, k, e & ((1u << k) -1));
  } else {
    cats_jpegls__zeros(b, threshold);
    cats_jpegls__bits(b, 1, 1);
    cats_jpegls__bits(b, s->qbpp, e - 1);
    b->st->escape_codes++;
  }
}
static inline int cats_jpegls__recon(const cats_jpegls__state *s, int pred, int err)
{
  int x = pred + err * s->step;
  if (x < -s->near)x += s->range * s->step;
  else if (x > s->maxval + s->near)x -= s->range * s->step;
  return cats_jpegls__clip(x, 0, s->maxval);
}
static inline void cats_jpegls__update_regular(const cats_jpegls__state *s, cats_jpegls__ctx *x, int err)
{
  x->b += err * s->step;
  x->a += abs(err);
  if (x->n == 64) {
    x->a /= 2;
    x->b = x->b >= 0 ? x->b / 2 : -((-x->b + 1) / 2);
    x->n /= 2;
  }
  x->n++;
  if (x->b <= -x->n) {
    x->b += x->n;
    if (x->b <= -x->n)x->b = -x->n + 1;
    if (x->c > -128)x->c--;
  } else if (x->b > 0) {
    x->b -= x->n;
    if (x->b > 0)x->b = 0;
    if (x->c < 127)x->c++;
  }
}
static inline int cats_jpegls__regular(cats_jpegls__writer *w, cats_jpegls__state *s, int a, int b, int c, int q, int sample)
{
  int sign = q < 0 ? -1 : 1, pred, err, mapped;
  cats_jpegls__ctx *x = &s->ctx[q < 0 ? -q : q];
  unsigned k = cats_jpegls__rice_k(x->a, x->n);
  int low = a < b ? a : b, high = a > b ? a : b;
  pred = c >= high ? low : c <= low ? high : a + b - c;
  pred = cats_jpegls__clip(pred + sign * x->c, 0, s->maxval);
  err = cats_jpegls__err(s, sign * (sample - pred));
  if (!s->near && !k && 2 * x->b <= -x->n)mapped = err >= 0 ? 2 * err + 1 : -2 * (err + 1);
  else mapped = err >= 0 ? 2 * err : -2 * err - 1;
  cats_jpegls__golomb(w, s, (unsigned)mapped, k, s->limit);
  w->st->regular_samples++;
  cats_jpegls__update_regular(s, x, err);
  return cats_jpegls__recon(s, pred, err * sign);
}
static inline void cats_jpegls__update_run(cats_jpegls__ctx *x, int err, unsigned mapped, int type)
{
  if (err < 0)x->nn++;
  x->a += (int)((mapped + 1 - (unsigned)type) >> 1);
  if (x->n == 64) {
    x->a /= 2;
    x->n /= 2;
    x->nn /= 2;
  }
  x->n++;
}
static inline int cats_jpegls__interrupt(cats_jpegls__writer *w, cats_jpegls__state *s, int a, int b, int sample, unsigned ri)
{
  int type = abs(a - b) <= s->near, sign = (!type && a > b) ? -1 : 1, pred = type ? a : b, err = cats_jpegls__err(s, sign * (sample - pred));
  cats_jpegls__ctx *x = &s->ctx[365 + type];
  unsigned k = cats_jpegls__rice_k(x->a + (type ? (x->n >> 1) : 0), x->n);
  int map = (k == 0 && err > 0 && 2 * x->nn < x->n) || (err < 0&&(2*x->nn>=x->n || k != 0));
  unsigned mapped = (unsigned)(2 * abs(err) - type - map);
  cats_jpegls__golomb(w, s, mapped, k, s->limit - cats_jpegls__j[ri] - 1);
  w->st->run_interruptions++;
  cats_jpegls__update_run(x, err, mapped, type);
  return cats_jpegls__recon(s, pred, err * sign);
}
static inline void cats_jpegls__line(cats_jpegls__writer *w, cats_jpegls__state *s, const uint16_t *in, unsigned width, unsigned stride, const uint16_t *prev, uint16_t *cur, int left_prev, unsigned comp)
{
  unsigned col = 0, ri = s->ri[comp];
  while (col < width && !w->bad) {
    int b = prev[col], a = col ? cur[col - 1] : b, c = col ? prev[col - 1] : left_prev, d = prev[col + 1 < width ? col + 1 : col];
    int q = cats_jpegls__gradient(s, d - b) * 81 + cats_jpegls__gradient(s, b - c) * 9 + cats_jpegls__gradient(s, c - a);
    if (q) {
      cur[col] = (uint16_t)cats_jpegls__regular(w, s, a, b, c, q, in[(size_t)col * stride]);
      col++;
      continue;
    }
    unsigned start = col, remaining, unit;
    while (col < width && abs((int)in[(size_t)col * stride] - a) <= s->near) {
      cur[col++] = (uint16_t)a;
    }
    remaining = col - start;
    w->st->run_samples += remaining;
    while (remaining >= (unit = 1u << cats_jpegls__j[ri])) {
      cats_jpegls__bits(w, 1, 1);
      remaining -= unit;
      if (ri < 31)ri++;
    }
    if (col == width) {
      if (remaining)cats_jpegls__bits(w, 1, 1);
      break;
    }
    cats_jpegls__bits(w, 1, 0);
    cats_jpegls__bits(w, cats_jpegls__j[ri], remaining);
    cur[col] = (uint16_t)cats_jpegls__interrupt(w, s, a, prev[col], in[(size_t)col * stride], ri);
    col++;
    if (ri)ri--;
  }
  s->ri[comp] = ri;
}
static inline size_t cats_jpegls_image_samples(const cats_jpegls_config *c)
{
  if (!c || !c->width || !c->height || c->width > 65535 || c->height > 65535 || (c->channels != 1 && c->channels != 3) || c->bits < 2 || c->bits > 16 || c->near_lossless > 254 || c->near_lossless > ((1u << c->bits) -1) / 2)return 0;
  if ((size_t)c->width > SIZE_MAX / c->height / c->channels / sizeof(uint16_t))return 0;
  return (size_t)c->width * c->height * c->channels;
}
static inline int cats_jpegls_encode(const uint16_t *in, size_t samples, const cats_jpegls_config *c, uint8_t **out, size_t *out_bytes, cats_jpegls_stats *stats)
{
  size_t need = cats_jpegls_image_samples(c), row;
  uint16_t *rows = NULL,*prev,*cur;
  int left_prev[3] = {0, 0, 0};
  cats_jpegls__state s;
  cats_jpegls_stats st = {0, 0, 0, 0, 0, 0, 0};
  cats_jpegls__writer w = {NULL, 0, 0, 0, 0, 8, 0, &st};
  if (!need || !in || !out || !out_bytes || need != samples)return -1;
  cats_jpegls__init(&s, c);
  for (size_t i = 0; i < need; i++)if (in[i] > (unsigned)s.maxval)return -1;
  row = (size_t)c->width * c->channels;
  rows = (uint16_t*)calloc(row * 2, sizeof(*rows));
  if (!rows)return -2;
  prev = rows;
  cur = rows + row;
  cats_jpegls__word(&w, 0xffd8);
  cats_jpegls__word(&w, 0xfff7);
  cats_jpegls__word(&w, 8 + 3 * c->channels);
  cats_jpegls__byte(&w, c->bits);
  cats_jpegls__word(&w, c->height);
  cats_jpegls__word(&w, c->width);
  cats_jpegls__byte(&w, c->channels);
  for (unsigned j = 0; j < c->channels; j++) {
    cats_jpegls__byte(&w, j + 1);
    cats_jpegls__byte(&w, 0x11);
    cats_jpegls__byte(&w, 0);
  }
  cats_jpegls__word(&w, 0xffda);
  cats_jpegls__word(&w, 6 + 2 * c->channels);
  cats_jpegls__byte(&w, c->channels);
  for (unsigned j = 0; j < c->channels; j++) {
    cats_jpegls__byte(&w, j + 1);
    cats_jpegls__byte(&w, 0);
  }
  cats_jpegls__byte(&w, c->near_lossless);
  cats_jpegls__byte(&w, c->channels == 1 ? 0 : 1);
  cats_jpegls__byte(&w, 0);
  for (unsigned y = 0; y < c->height && !w.bad; y++) {
    for (unsigned j = 0; j < c->channels; j++) {
      size_t off = (size_t)j * c->width;
      cats_jpegls__line(&w, &s, in + (size_t)y * row + j, c->width, c->channels, prev + off, cur + off, left_prev[j], j);
      left_prev[j] = prev[off];
    }
    uint16_t *tmp = cur;
    cur = prev;
    prev = tmp;
  }
  cats_jpegls__flush(&w);
  cats_jpegls__word(&w, 0xffd9);
  free(rows);
  if (w.bad) {
    free(w.p);
    return -2;
  }
  st.samples = samples;
  st.bytes = w.n;
  *out = w.p;
  *out_bytes = w.n;
  if (stats) * stats = st;
  return 0;
}
/* Native decoder for the supported T.87 subset; bounded allocation through
 * max_samples. Default thresholds only, one scan, gray or RGB line interleave.
 * Header and output arguments are not modified on error. */
typedef struct {
  const uint8_t *p;
  size_t n, pos;
  unsigned value, avail, ff;
  int bad;
} cats_jpegls__reader;
static inline unsigned cats_jpegls__get(cats_jpegls__reader *r, unsigned n)
{
  unsigned v = 0;
  while (n-- && !r->bad) {
    if (!r->avail) {
      unsigned a;
      if (r->pos >= r->n) {
        r->bad = 1;
        break;
      }
      a = r->p[r->pos++];
      if (r->ff) {
        if (a & 128) {
          r->bad = 1;
          break;
        }
        r->avail = 7;
      } else {
        if (a == 255 && (r->pos >= r->n || (r->p[r->pos] & 128))) {
          r->bad = 1;
          break;
        }
        r->avail = 8;
      }
      r->value = a;
      r->ff = a == 255;
    }
    v = (v << 1)|((r->value>>(--r->avail)) & 1u);
  }
  return v;
}
static inline unsigned cats_jpegls__read_golomb(cats_jpegls__reader *r, const cats_jpegls__state *s, unsigned k, unsigned limit)
{
  unsigned q = 0, threshold = limit - s->qbpp - 1, e;
  while (!r->bad && !cats_jpegls__get(r, 1)) {
    if (++q > threshold) {
      r->bad = 1;
      break;
    }
  }
  if (r->bad)return 0;
  if (q == threshold)e = cats_jpegls__get(r, s->qbpp) +1;
  else e = (q << k) | cats_jpegls__get(r, k);
  if (e >= (unsigned)s->range)r->bad = 1;
  return e;
}
static inline int cats_jpegls__read_regular(cats_jpegls__reader *r, cats_jpegls__state *s, int a, int b, int c, int q)
{
  int sign = q < 0 ? -1 : 1, lo = a < b ? a : b, hi = a > b ? a : b, err;
  int pred = c >= hi ? lo : c <= lo ? hi : a + b - c;
  cats_jpegls__ctx *x = &s->ctx[q < 0 ? -q : q];
  unsigned k = cats_jpegls__rice_k(x->a, x->n), e = cats_jpegls__read_golomb(r, s, k, s->limit);
  if (r->bad)return 0;
  if (!s->near && !k && 2 * x->b <= -x->n)e ^= 1;
  err = (e & 1) ? -(int)((e + 1) >> 1) : (int)(e >> 1);
  if (err < -(s->range / 2) || err > (s->range - 1) / 2) {
    r->bad = 1;
    return 0;
  }
  pred = cats_jpegls__clip(pred + sign * x->c, 0, s->maxval);
  cats_jpegls__update_regular(s, x, err);
  return cats_jpegls__recon(s, pred, err * sign);
}
static inline int cats_jpegls__read_interrupt(cats_jpegls__reader *r, cats_jpegls__state *s, int a, int b, unsigned ri)
{
  int type = abs(a - b) <= s->near, sign = (!type && a > b) ? -1 : 1, pred = type ? a : b, err;
  cats_jpegls__ctx *x = &s->ctx[365 + type];
  unsigned k = cats_jpegls__rice_k(x->a + (type ? (x->n >> 1) : 0), x->n);
  unsigned e = cats_jpegls__read_golomb(r, s, k, s->limit - cats_jpegls__j[ri] - 1), map = (e + (unsigned)type) & 1u;
  err = (int)((e + (unsigned)type + map) >> 1);
  if ((k == 0 && 2 * x->nn < x->n) ? !map : map)err = -err;
  if (r->bad || err < -(s->range / 2) || err > (s->range - 1) / 2 || (type && !err)) {
    r->bad = 1;
    return 0;
  }
  cats_jpegls__update_run(x, err, e, type);
  return cats_jpegls__recon(s, pred, err * sign);
}
static inline void cats_jpegls__decode_line(cats_jpegls__reader *r, cats_jpegls__state *s, unsigned width, const uint16_t *prev, uint16_t *cur, int left_prev, unsigned comp)
{
  unsigned col = 0, ri = s->ri[comp];
  while (col < width && !r->bad) {
    int b = prev[col], a = col ? cur[col - 1] : b, c = col ? prev[col - 1] : left_prev, d = prev[col + 1 < width ? col + 1 : col];
    int q = cats_jpegls__gradient(s, d - b) * 81 + cats_jpegls__gradient(s, b - c) * 9 + cats_jpegls__gradient(s, c - a);
    if (q) {
      cur[col] = (uint16_t)cats_jpegls__read_regular(r, s, a, b, c, q);
      col++;
      continue;
    }
    while (!r->bad && cats_jpegls__get(r, 1)) {
      unsigned unit = 1u << cats_jpegls__j[ri], n = unit < width - col ? unit : width - col;
      for (unsigned j = 0; j < n; j++)cur[col++] = (uint16_t)a;
      if (unit == n && ri < 31)ri++;
      if (col == width)break;
    }
    if (col == width || r->bad)break;
    unsigned n = cats_jpegls__get(r, cats_jpegls__j[ri]);
    if (n >= width - col) {
      r->bad = 1;
      break;
    }
    for (unsigned j = 0; j < n; j++)cur[col++] = (uint16_t)a;
    cur[col] = (uint16_t)cats_jpegls__read_interrupt(r, s, a, prev[col], ri);
    col++;
    if (ri)ri--;
  }
  s->ri[comp] = ri;
}
static inline unsigned cats_jpegls__be16(const uint8_t *p)
{
  return ((unsigned)p[0] << 8) | p[1];
}
/* Returns 0 success, -1 malformed/unsupported, -2 allocation, -3 sample cap.
 * max_samples must be positive. Accepts APPn/COM, default preset LSE, and one
 * full-component scan; rejects other scan organizations/restart markers. */
static inline int cats_jpegls_decode(const uint8_t *data, size_t bytes, size_t max_samples, uint16_t **out, size_t *out_samples, cats_jpegls_config *config)
{
  cats_jpegls_config c = {0, 0, 0, 0, 0};
  cats_jpegls__state s;
  unsigned ids[3] = {0, 0, 0}, preset[5] = {0, 0, 0, 0, 0};
  int have_frame = 0, have_preset = 0, have_scan = 0, left[3] = {0, 0, 0}, rc = -1;
  size_t pos = 2, need, row;
  uint16_t *rows = NULL,*pixels = NULL,*prev,*cur;
  cats_jpegls__reader r = {data, bytes, 0, 0, 0, 0, 0};
  if (!data || bytes < 4 || !out || !out_samples || !config || !max_samples || data[0] != 255 || data[1] != 216)return -1;
  while (pos < bytes && !have_scan) {
    unsigned marker, len;
    const uint8_t *p;
    if (data[pos++] != 255)return -1;
    while (pos < bytes && data[pos] == 255)pos++;
    if (bytes - pos < 3)return -1;
    marker = data[pos++];
    len = cats_jpegls__be16(data + pos);
    if (len < 2 || len > bytes - pos)return -1;
    p = data + pos + 2;
    pos += len;
    if (marker == 0xf7) {
      if (have_frame || len < 8)return -1;
      c.bits = p[0];
      c.height = cats_jpegls__be16(p + 1);
      c.width = cats_jpegls__be16(p + 3);
      c.channels = p[5];
      if ((c.channels != 1 && c.channels != 3) || len != 8 + 3 * c.channels)return -1;
      for (unsigned j = 0; j < c.channels; j++) {
        ids[j] = p[6 + 3 * j];
        if (p[7 + 3 * j] != 0x11 || p[8 + 3 * j])return -1;
        for (unsigned k = 0; k < j; k++)if (ids[j] == ids[k])return -1;
      }
      have_frame = 1;
    } else if (marker == 0xf8) {
      if (have_preset || len != 13 || p[0] != 1)return -1;
      for (unsigned j = 0; j < 5; j++)preset[j] = cats_jpegls__be16(p + 1 + 2 * j);
      have_preset = 1;
    } else if (marker == 0xda) {
      if (!have_frame || len != 6 + 2 * c.channels || p[0] != c.channels)return -1;
      for (unsigned j = 0; j < c.channels; j++)if (p[1 + 2 * j] != ids[j] || p[2 + 2 * j])return -1;
      c.near_lossless = p[1 + 2 * c.channels];
      if (p[2 + 2 * c.channels] != (c.channels == 1 ? 0 : 1) || p[3 + 2 * c.channels])return -1;
      have_scan = 1;
    } else if (marker == 0xe8 && len >= 6 && !memcmp(p, "mrfx", 4))return -1;
    else if (marker < 0xe0 || (marker > 0xef && marker != 0xfe))return -1;
  }
  if (!have_scan || !(need = cats_jpegls_image_samples(&c)))return -1;
  if (need > max_samples)return -3;
  cats_jpegls__init(&s, &c);
  if (have_preset && (preset[0] != (unsigned)s.maxval || preset[1] != (unsigned)s.t1 || preset[2] != (unsigned)s.t2 || preset[3] != (unsigned)s.t3 || preset[4] != 64))return -1;
  row = (size_t)c.width * c.channels;
  rows = (uint16_t*)calloc(row * 2, sizeof(*rows));
  pixels = (uint16_t*)malloc(need * sizeof(*pixels));
  if (!rows || !pixels) {
    rc = -2;
    goto done;
  }
  prev = rows;
  cur = rows + row;
  r.pos = pos;
  for (unsigned y = 0; y < c.height && !r.bad; y++) {
    for (unsigned j = 0; j < c.channels && !r.bad; j++) {
      size_t off = (size_t)j * c.width;
      cats_jpegls__decode_line(&r, &s, c.width, prev + off, cur + off, left[j], j);
      left[j] = prev[off];
      for (unsigned x = 0; x < c.width; x++)pixels[(size_t)y * row + (size_t)x * c.channels + j] = cur[off + x];
    }
    uint16_t *tmp = cur;
    cur = prev;
    prev = tmp;
  }
  if (r.bad || (r.avail && (r.value & ((1u << r.avail) -1))))goto done;
  if (r.ff) {
    if (r.pos >= bytes || data[r.pos++] != 0)goto done;
  }
  /* Some writers flush one extra all-zero byte. Only tolerate one. */
  if (r.pos < bytes && data[r.pos] == 0)r.pos++;
  if (bytes - r.pos != 2 || data[r.pos] != 255 || data[r.pos + 1] != 217)goto done;
  *out = pixels;
  *out_samples = need;
  *config = c;
  pixels = NULL;
  rc = 0;
done: free(rows);
  free(pixels);
  return rc;
}

#ifdef __cplusplus
}
#endif

#include "cats_jpeg2000.h"

#endif /* CATS_JPEG_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_JPEG_API_V1
#define CATS_JPEG_API_V1

static inline int cats_jpeg_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_jpeg_image ji;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 4 || src[0] != 0xFF || src[1] != 0xD8) {
    return CATS_ERR_FORMAT;
  }
  memset(&ji, 0, sizeof ji);
  if (cats_jpeg_decode(src, n, &ji)) {
    return CATS_ERR_DECODE;
  }
  rc = cats__image_alloc(out, ji.width, ji.height);
  if (!rc) {
    cats__expand_rgba(out, ji.pixels, ji.channels);
  }
  cats_jpeg_free(ji.pixels);
  return rc;
}
static inline int cats_jpeg_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  unsigned char *e = NULL;
  size_t en = 0;
  uint8_t *px;
  int rc;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  px = cats__pack_rgb(in);
  if (!px) {
    return CATS_ERR_NOMEM;
  }
  rc = cats_jpeg_encode(px, in->width, in->height, 3, opt && opt->quality > 0 ? opt->quality : 90, &e, &en);
  free(px);
  if (rc) {
    return CATS_ERR_ENCODE;
  }
  *out = (uint8_t *)malloc(en ? en : 1);
  if (!*out) {
    cats_jpeg_free(e);
    return CATS_ERR_NOMEM;
  }
  memcpy(*out, e, en);
  *out_n = en;
  cats_jpeg_free(e);
  return CATS_OK;
}
#endif /* CATS_JPEG_API_V1 */
/* ---- JPEG-LS (.jls): lossless; one-component input when every pixel is grey. Alpha is not kept. ---- */
#ifndef CATS_JPEGLS_API_V1
#define CATS_JPEGLS_API_V1
static inline int cats_jpegls_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_jpegls_config c;
  uint16_t *pix = NULL;
  size_t samples = 0, at = 2;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (n < 4 || src[0] != 255 || src[1] != 0xd8) return CATS_ERR_FORMAT;
  while (n - at >= 4 && src[at] == 255 && src[at + 1] != 0xf7) { /* SOF55 tells it from ordinary JPEG */
    size_t len = (size_t)src[at + 2] << 8 | src[at + 3];
    if (src[at + 1] == 0xda || (src[at + 1] >= 0xc0 && src[at + 1] <= 0xc3) || len < 2 || len > n - at - 2) return CATS_ERR_FORMAT;
    at += len + 2;
  }
  if (n - at < 4 || src[at] != 255) return CATS_ERR_FORMAT;
  if (cats_jpegls_decode(src, n, (size_t)1 << 29, &pix, &samples, &c)) return CATS_ERR_DECODE;
  int rc = cats__image_alloc(out, c.width, c.height);
  if (!rc) {
    size_t px = (size_t)c.width * c.height;
    unsigned top = (1u << c.bits) - 1;
    for (size_t i = 0; i < px; i++) {
      for (unsigned k = 0; k < 3; k++) {
        unsigned v = pix[c.channels == 3 ? i * 3 + k : i];
        out->rgba[i * 4 + k] = (uint8_t)(c.bits == 8 ? v : (v * 255u + top / 2) / top);
      }
      out->rgba[i * 4 + 3] = 255;
    }
  }
  free(pix);
  return rc;
}
static inline int cats_jpegls_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_jpegls_config c;
  cats_jpegls_stats st;
  (void)opt;
  if (!in || !in->rgba || !in->width || !in->height || !out || !out_n) return CATS_ERR_ARG;
  if (in->width > 65535 || in->height > 65535) return CATS_ERR_UNSUPPORTED;
  size_t px = (size_t)in->width * in->height;
  memset(&c, 0, sizeof c);
  c.width = in->width;
  c.height = in->height;
  c.bits = 8;
  c.channels = 1;
  for (size_t i = 0; i < px && c.channels == 1; i++) {
    const uint8_t *p = in->rgba + i * 4;
    if (p[0] != p[1] || p[0] != p[2]) c.channels = 3;
  }
  uint16_t *pix = (uint16_t *)malloc(px * c.channels * sizeof *pix);
  if (!pix) return CATS_ERR_NOMEM;
  for (size_t i = 0; i < px; i++) for (unsigned k = 0; k < c.channels; k++) pix[i * c.channels + k] = in->rgba[i * 4 + k];
  int rc = cats_jpegls_encode(pix, px * c.channels, &c, out, out_n, &st);
  free(pix);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_JPEGLS_API_V1 */

/* ==== cats common API (end) ==== */
