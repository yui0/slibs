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
/* entry: cats_jpeg.h */
/* cats_jpeg.h - C99 single-header, standalone baseline and progressive JPEG codec.
 * Copyright (c) 2026. MIT license. No external codec or runtime dependency.
 * Public API: cats_jpeg_decode / cats_jpeg_encode / cats_jpeg_free.
 * Define CATS_JPEG_IMPLEMENTATION in exactly one translation unit.
 * 8-bit Huffman JPEG: baseline scan or progressive spectral/successive scans;
 * 1 or 3 components (gray, YCbCr), including common 4:2:0/4:2:2/4:4:4.
 */
#ifndef CATS_JPEG_H
#define CATS_JPEG_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct cats_jpeg_image {
  unsigned width, height, channels; /* output is interleaved RGB or gray */
  unsigned char *pixels;             /* malloc owned; cats_jpeg_free */
} cats_jpeg_image;

typedef enum cats_jpeg_status {
  CATS_JPEG_OK = 0,
  CATS_JPEG_INVALID = -1,
  CATS_JPEG_UNSUPPORTED = -2,
  CATS_JPEG_NOMEM = -3
} cats_jpeg_status;

static inline int cats_jpeg_decode(const void *data, size_t size, cats_jpeg_image *output);
/* channels may be 1 (gray), 3 (RGB), or 4 (RGBA, alpha ignored).
   quality: 1 to 100. Output is malloc owned; on failure NULL/0. */
static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                   unsigned channels, int quality,
                                   unsigned char **encoded, size_t *encoded_size);
/* Encode sequential JPEG by default, or an SOF2 progressive JPEG using
 * DC scan followed by one AC scan per component (no refinement scans).
 * Both are native C99; no libjpeg dependency. */
static inline int cats_jpeg_encode_progressive(const unsigned char *pixels,
    unsigned width, unsigned height, unsigned channels, int quality,
    unsigned char **encoded, size_t *encoded_size);
/* v1707: checked 8-bit DCT JPEG and frame-at-a-time MJPEG encoder.
 * Full-range planar Y,Cb,Cr input has ceil-divided chroma dimensions, no strides.
 * RGB/RGBA uses JFIF conversion and box-filtered, centered subsampling.
 * Restart interval counts MCUs in each scan; zero disables it. */
#define CATS_JPEG_GRAY_V1707 0u
#define CATS_JPEG_RGB_V1707 1u
#define CATS_JPEG_RGBA_V1707 2u
#define CATS_JPEG_YCBCR_V1707 3u
#define CATS_JPEG_444_V1707 0u
#define CATS_JPEG_422_V1707 1u
#define CATS_JPEG_420_V1707 2u
typedef struct cats_jpeg_config_v1707 {
  unsigned width, height, format, sampling, quality, progressive, restart_interval;
} cats_jpeg_config_v1707;
static inline size_t cats_jpeg_input_bytes_v1707(const cats_jpeg_config_v1707 *c);
/* On failure output and size are unchanged; successful output is malloc-owned. */
static inline int cats_jpeg_encode_ex_v1707(const uint8_t *src, size_t src_bytes,
    const cats_jpeg_config_v1707 *c, uint8_t **out, size_t *bytes);
typedef struct cats_mjpeg_control_v1707 {
  unsigned quality_min, quality_max, target_bps;
  size_t max_frame_bytes;
} cats_mjpeg_control_v1707;
typedef struct cats_mjpeg_stream_v1707 {
  cats_jpeg_config_v1707 config;
  cats_mjpeg_control_v1707 control;
  size_t frame_bytes;
  unsigned fps_num, fps_den, last_quality, finished, fragmented;
  uint64_t frames, total_bytes, phase, total_wire_bytes;
  int64_t balance_bytes;
} cats_mjpeg_stream_v1707;
typedef struct cats_mjpeg_packet_v1707 {
  uint64_t frame_index, total_bytes, grant_bytes, budget_bytes;
  int64_t balance_bytes;
  size_t bytes, payload_bytes, init_bytes;
  unsigned quality, trials, over_budget;
} cats_mjpeg_packet_v1707;
/* Baseline MJPEG, concatenated independently decodable JFIF images,
 * or single-track fragmented MOV (jpeg sample entry). Rate/cap count only
 * JPEG payload; total_wire_bytes includes all emitted container bytes.
 * No timing metadata in elementary output. Target zero
 * uses fixed quality; nonzero uses measured quality search. Hard cap failure
 * returns -4. All rejected operations preserve state and outputs. */
static inline int cats_mjpeg_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
    const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den,
    const cats_mjpeg_control_v1707 *r);
/* Initialize direct Photo-JPEG fragmented MOV output. The first packet also
 * contains ftyp/moov; subsequent packets contain one moof/mdat pair. */
static inline int cats_mjpeg_mov_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
    const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den,
    const cats_mjpeg_control_v1707 *r);
static inline int cats_mjpeg_stream_set_control_v1707(cats_mjpeg_stream_v1707 *s,
    const cats_mjpeg_control_v1707 *r);
static inline int cats_mjpeg_stream_push_v1707(cats_mjpeg_stream_v1707 *s,
    const uint8_t *src, size_t src_bytes, uint8_t **out, size_t *bytes,
    cats_mjpeg_packet_v1707 *meta);
static inline int cats_mjpeg_stream_finish_v1707(cats_mjpeg_stream_v1707 *s);
static inline void cats_jpeg_free(void *p);
/* Extended sequential DCT (SOF1) at 12-bit precision; grayscale / RGB.
 * Input/output are uint16_t samples in the range 0..4095. JPEG is lossy.
 * Output is malloc owned; free with cats_jpeg_free(). This is separate
 * from SOF3 lossless JPEG and 8-bit baseline/progressive JPEG. */
typedef struct cats_jpeg12_image {
  unsigned width, height, channels; /* 1 = gray, 3 = RGB interleaved */
  uint16_t *pixels;
} cats_jpeg12_image;
static inline int cats_jpeg12_encode(const uint16_t *pixels, unsigned width, unsigned height,
                                     unsigned channels, int quality, unsigned char **encoded, size_t *encoded_size);
/* 12-bit interleaved SOF1. Sampling: 0=4:4:4, 1=4:2:2, 2=4:2:0.
 * Only RGB accepts nonzero sampling. Chroma is box-filtered and decoded with
 * nearest-neighbor expansion. All operations are native, no JPEG SDK. */
static inline int cats_jpeg12_encode_subsampled(const uint16_t *pixels, unsigned width,
    unsigned height, unsigned channels, int quality, unsigned sampling,
    unsigned char **encoded, size_t *encoded_size);
static inline int cats_jpeg12_encode_gray(const uint16_t *pixels, unsigned width, unsigned height,
    int quality, unsigned char **encoded, size_t *encoded_size);
static inline int cats_jpeg12_decode(const void *source, size_t bytes, cats_jpeg12_image *result);
/* Decode into 12-bit interleaved Y, Cb, Cr instead of RGB.
 * Subsampled chroma is nearest-neighbor expanded; preserve source colorspace. */
static inline int cats_jpeg12_decode_ycbcr(const void *source, size_t bytes, cats_jpeg12_image *result);
static inline int cats_jpeg12_decode_gray(const void *source, size_t bytes, cats_jpeg12_image *result);


#ifdef __cplusplus
}
#endif

/* SOF3 lossless JPEG (a distinct JPEG coding process, not baseline DCT).
 * Enable definitions once with CATS_JPEG_LOSSLESS_IMPLEMENTATION.
 * No libjpeg dependency. For 2..16 bit, 1..4 full-resolution channels.
 */
#if defined(CATS_JPEG_LOSSLESS_IMPLEMENTATION) && !defined(CATS_NATIVE_LJPEG_IMPLEMENTATION)
#define CATS_NATIVE_LJPEG_IMPLEMENTATION
#endif

/* ---- inlined from cats_native_ljpeg.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_ljpeg.h - baseline Lossless JPEG (SOF3, JPEG process 14) decoder.
 * Original C99 single-header implementation, no external libraries, no heap.
 * Supports 2..16-bit precision, 1..4 full-resolution interleaved components,
 * Huffman DC, Ss predictors 1..7, Al point transforms and row-aligned RST.
 * No arithmetic coding, subsampling, multi-scan or JPEG-DCT support.
 * Output is uint16_t interleaved pixels; caller owns storage.
 * Define CATS_NATIVE_LJPEG_IMPLEMENTATION in one translation unit. */
#ifndef CATS_NATIVE_LJPEG_H
#define CATS_NATIVE_LJPEG_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_LJPEG_OK 0
#define CATS_NATIVE_LJPEG_INVALID -1
#define CATS_NATIVE_LJPEG_TRUNCATED -2
#define CATS_NATIVE_LJPEG_NOSPACE -3
#define CATS_NATIVE_LJPEG_UNSUPPORTED -4
#define CATS_NATIVE_LJPEG_OVERFLOW -5
typedef struct cats_native_ljpeg_info {
  unsigned width, height, components, precision, predictor, point_transform, restart_interval;
} cats_native_ljpeg_info;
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
/* v1741: predictor 0 searches 1..7; table_policy 0=fixed, 1=also
 * shared adaptive, 2=also per-component adaptive. Point transform is exact
 * (discarded bits must be zero). Restart interval is row-aligned or zero.
 * max_bytes=0 means unlimited. Output malloc-owned, unchanged on failure. */
typedef struct cats_jpeg_lossless_config_v1741 {
  unsigned width, height, components, precision, predictor, point_transform, restart_interval, table_policy;
  size_t max_bytes;
} cats_jpeg_lossless_config_v1741;
typedef struct cats_jpeg_lossless_stats_v1741 {
  size_t baseline_bytes, selected_bytes;
  unsigned predictor, table_mode, tables, trials;
} cats_jpeg_lossless_stats_v1741;
static inline int cats_jpeg_lossless_encode_adaptive_v1741(const uint16_t *samples, size_t count,
    const cats_jpeg_lossless_config_v1741 *config, uint8_t **out, size_t *bytes, cats_jpeg_lossless_stats_v1741 *stats);
/* Decode an SOF3 image. output_elems counts u16 elements, NOT bytes. */
static inline int cats_native_ljpeg_decode(const uint8_t *jpeg, size_t length, uint16_t *output, size_t output_elems, cats_native_ljpeg_info *info);
#ifdef __cplusplus
}
#endif
#endif
#ifdef CATS_NATIVE_LJPEG_IMPLEMENTATION
#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED
#define CATS_NATIVE_LJPEG_IMPLEMENTED
#include <string.h>
#include <limits.h>
#include <stdlib.h>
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

#endif
#endif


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

/* v1742: classic TIFF/DNG raw writer and bounded raw-strip reader. The SOF3
 * implementation above is the single canonical JPEG compression core.
 * Define CATS_JPEG_LOSSLESS_IMPLEMENTATION before the first include. */
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_DNG_MONO_V1742 0u
#define CATS_DNG_RGB_V1742 1u
#define CATS_DNG_RGGB_V1742 2u
#define CATS_DNG_BGGR_V1742 3u
#define CATS_DNG_GRBG_V1742 4u
#define CATS_DNG_GBRG_V1742 5u
/* compression: 0=uncompressed, 1=SOF3, 2=smallest complete file.
 * Raw values are right-aligned uint16_t, tight interleaved rows. Color
 * requires actual caller-supplied XYZ-to-camera calibration and neutral.
 * black[]: CFA row-major sites or linear channels; white[] per sample.
 * rows_per_strip=0 selects 64 (or height if smaller).
 * fps_num/fps_den both zero omit the optional CinemaDNG FrameRate tag. */
typedef struct cats_dng_config_v1742 {
  unsigned width, height, precision, layout, rows_per_strip, compression;
  unsigned predictor, table_policy, group_cfa, orientation;
  uint32_t black[4], white[3];
  const char *camera_model;
  unsigned illuminant;
  int32_t color_matrix[9];
  uint32_t matrix_den, neutral[3], neutral_den;
  uint32_t fps_num, fps_den;
  size_t max_bytes;
} cats_dng_config_v1742;
typedef struct cats_dng_stats_v1742 {
  size_t bytes, raw_bytes, jpeg_bytes;
  unsigned strips, compression, grouped_strips;
} cats_dng_stats_v1742;
typedef struct cats_dng_info_v1742 {
  unsigned width, height, precision, components, layout, compression, rows_per_strip, orientation;
} cats_dng_info_v1742;
/* The writer and reader allocate their result with malloc. The caller frees
 * it. Output arguments and reports are untouched on error. Reader accepts
 * single-IFD contiguous unsigned raw strips, not arbitrary DNG/TIFF. */
typedef struct cats_dng_tag_v1742 {
  uint16_t tag, type;
  uint32_t count;
  const uint8_t *external;
  uint8_t data[72];
} cats_dng_tag_v1742;
typedef struct cats_dng_strip_v1742 {
  uint8_t *data;
  size_t bytes;
  unsigned grouped;
} cats_dng_strip_v1742;
static inline void cats_dng_w16_v1742(uint8_t*p, uint32_t v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}
static inline void cats_dng_w32_v1742(uint8_t*p, uint32_t v)
{
  cats_dng_w16_v1742(p, v);
  cats_dng_w16_v1742(p + 2, v >> 16);
}
static inline uint32_t cats_dng_r16_v1742(const uint8_t*p, int be)
{
  return be ? ((uint32_t)p[0] << 8) | p[1] : ((uint32_t)p[1] << 8) | p[0];
}
static inline uint32_t cats_dng_r32_v1742(const uint8_t*p, int be)
{
  return be ? (cats_dng_r16_v1742(p, 1) << 16) | cats_dng_r16_v1742(p + 2, 1) : (cats_dng_r16_v1742(p + 2, 0) << 16) | cats_dng_r16_v1742(p, 0);
}
static inline unsigned cats_dng_type_v1742(unsigned t)
{
  return t == 1 || t == 2 ? 1u : t == 3 ? 2u : t == 4 ? 4u : t == 5 || t == 10 ? 8u : 0u;
}
static inline cats_dng_tag_v1742 *cats_dng_add_v1742(cats_dng_tag_v1742*t, unsigned *nt, unsigned tag, unsigned type, unsigned count)
{
  cats_dng_tag_v1742 *p = t + (*nt)++;
  memset(p, 0, sizeof(*p));
  p->tag = (uint16_t)tag;
  p->type = (uint16_t)type;
  p->count = count;
  return p;
}
static inline void cats_dng_num_v1742(cats_dng_tag_v1742*t, unsigned*nt, unsigned tag, unsigned type, uint32_t v)
{
  cats_dng_tag_v1742*p = cats_dng_add_v1742(t, nt, tag, type, 1);
  cats_dng_w32_v1742(p->data, v);
}
static inline void cats_dng_array_v1742(cats_dng_tag_v1742*t, unsigned*nt, unsigned tag, unsigned type, const uint32_t*v, unsigned n)
{
  cats_dng_tag_v1742*p = cats_dng_add_v1742(t, nt, tag, type, n);
  unsigned i, s = cats_dng_type_v1742(type);
  for (i = 0; i < n; i++) {
    if (s == 1)p->data[i] = (uint8_t)v[i];
    else if (s == 2)cats_dng_w16_v1742(p->data + 2 * i, v[i]);
    else cats_dng_w32_v1742(p->data + 4 * i, v[i]);
  }
}
static inline int cats_dng_addsize_v1742(size_t *v, size_t n)
{
  if (n > UINT32_MAX - *v)return -1;
  *v += n;
  return 0;
}
static inline int cats_dng_padsize_v1742(size_t *v, size_t n)
{
  return cats_dng_addsize_v1742(v, n) || cats_dng_addsize_v1742(v, n & 1u);
}
static inline const uint8_t *cats_dng_bayer_v1742(unsigned layout)
{
  static const uint8_t pat[4][4] = {{0, 1, 1, 2}, {2, 1, 1, 0}, {1, 0, 2, 1}, {1, 2, 0, 1}};
  return pat[layout - 2];
}
static inline void cats_dng_pack_v1742(uint8_t*out, const uint16_t*p, size_t n, unsigned bits)
{
  size_t i, k = 0;
  unsigned used = 0, acc = 0;
  if (bits == 16) {
    for (i = 0; i < n; i++)cats_dng_w16_v1742(out + 2 * i, p[i]);
    return;
  }
  for (i = 0; i < n; i++) {
    acc = (acc << bits) | p[i];
    used += bits;
    while (used >= 8) {
      used -= 8;
      out[k++] = (uint8_t)(acc >> used);
    }
  }
  if (used)out[k] = (uint8_t)(acc << (8 - used));
}
static inline void cats_dng_unpack_v1742(uint16_t*out, const uint8_t*p, size_t n, unsigned bits, int be)
{
  size_t i, k = 0;
  unsigned used = 0, acc = 0, mask = (1u << bits) -1u;
  if (bits == 16) {
    for (i = 0; i < n; i++)out[i] = (uint16_t)cats_dng_r16_v1742(p + 2 * i, be);
    return;
  }
  for (i = 0; i < n; i++) {
    while (used < bits) {
      acc = (acc << 8) | p[k++];
      used += 8;
    }
    used -= bits;
    out[i] = (uint16_t)((acc >> used)&mask);
  }
}
/* v1743: shared strip/tile writer. Tile dimensions are multiples of 16;
 * the complete padded tile is coded. Edge extension preserves CFA phase
 * whenever that phase is present in the image. */
#define CATS_DNG_MAX_TILE_SAMPLES_V1743 (16u*1024u*1024u)
static inline void cats_dng_tile_copy_v1743(uint16_t*dst, const uint16_t*src, unsigned w, unsigned h, unsigned nc, unsigned cfa, unsigned x, unsigned y, unsigned tw, unsigned th)
{
  unsigned i, j, sx, sy;
  size_t dr = (size_t)tw * nc, sr = (size_t)w * nc;
  for (j = 0; j < th; j++) {
    sy = y + j;
    if (sy >= h) {
      sy = h - 1;
      if (cfa && h > 1 && ((sy ^ (y + j)) & 1u))sy--;
    }
    for (i = 0; i < tw; i++) {
      sx = x + i;
      if (sx >= w) {
        sx = w - 1;
        if (cfa && w > 1 && ((sx ^ (x + i)) & 1u))sx--;
      }
      memcpy(dst + (size_t)j * dr + (size_t)i * nc, src + (size_t)sy * sr + (size_t)sx * nc, nc * sizeof(uint16_t));
    }
  }
}
static inline int cats_dng_encode_storage_internal_v1743(const uint16_t*pixels, size_t samples, const cats_dng_config_v1742*c, unsigned tw, unsigned th, uint8_t**out, size_t*bytes, cats_dng_stats_v1742*report)
{
  cats_dng_tag_v1742 tags[40],*tag;
  cats_dng_strip_v1742 *strips = NULL;
  cats_dng_stats_v1742 st;
  uint8_t *arr = NULL,*dest = NULL;
  uint16_t *tile = NULL;
  unsigned nc, cfa, nblack, rows, ns, i, j, y, x, across = 1, nt = 0, compression = 1, groups = 0;
  size_t row, rb, need, blockrow, blockneed, rawsize = 0, jpegsize = 0, meta, full, at, modeln;
  uint32_t a[9];
  int rc = CATS_NATIVE_LJPEG_INVALID;
  if (!pixels || !c || !out || !bytes || !c->camera_model || !c->width || !c->height || c->width > 65535 || c->height > 65535 || c->precision < 8 || c->precision > 16 || c->layout > 5 || c->compression > 2 || c->predictor > 7 || c->table_policy > 2 || c->group_cfa > 1 || c->orientation < 1||c->orientation > 8)return rc;
  for (modeln = 0; modeln < 128 && c->camera_model[modeln]; modeln++)if ((unsigned char)c->camera_model[modeln] < 32||(unsigned char)c->camera_model[modeln] > 126)return rc;
  if (!modeln || modeln == 128)return rc;
  modeln++;
  cfa = c->layout >= 2;
  nc = c->layout == 1 ? 3u : 1u;
  nblack = cfa ? 4u : nc;
  if (c->layout != 0) {
    double m[9], det;
    if (!c->matrix_den || c->matrix_den > INT32_MAX || !c->neutral_den || !c->neutral[0] || !c->neutral[1] || !c->neutral[2] || !c->illuminant || c->illuminant > 254)return rc;
    for (i = 0; i < 9; i++)m[i] = (double)c->color_matrix[i] / c->matrix_den;
    det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
    if (det == 0.0)return rc;
  }
  if ((!c->fps_num) != (!c->fps_den) || c->fps_num > INT32_MAX || c->fps_den > INT32_MAX)return rc;
  for (i = 0; i < nc; i++)if (!c->white[i] || c->white[i] >= (1u << c->precision))return rc;
  for (i = 0; i < nblack; i++)if (c->black[i] >= c->white[cfa ? 0 : i])return rc;
  if (tw || th) {
    if (!tw || !th || tw > 65520 || th > 65520 || (tw & 15u) || (th & 15u) || c->rows_per_strip)return rc;
    rows = th;
    across = (c->width + tw - 1) / tw;
  } else {
    rows = c->rows_per_strip ? c->rows_per_strip : (c->height < 64 ? c->height : 64u);
    if (rows > c->height || (cfa && rows < c->height && (rows & 1u)))return rc;
  }
  row = (size_t)c->width * nc;
  if (row > SIZE_MAX / c->height || row > SIZE_MAX / c->precision)return CATS_NATIVE_LJPEG_OVERFLOW;
  need = row * c->height;
  if (need != samples || need > SIZE_MAX / 2)return rc;
  blockrow = tw ? (size_t)tw * nc : row;
  if (blockrow > SIZE_MAX / rows || blockrow > (SIZE_MAX - 7u) / c->precision)return CATS_NATIVE_LJPEG_OVERFLOW;
  blockneed = blockrow * rows;
  if (tw && blockneed > CATS_DNG_MAX_TILE_SAMPLES_V1743)return CATS_NATIVE_LJPEG_NOSPACE;
  rb = (blockrow * c->precision + 7u) / 8u;
  ns = across * ((c->height + rows - 1) / rows);
  if (rb > SIZE_MAX / rows)return CATS_NATIVE_LJPEG_OVERFLOW;
  if (tw && ((uint64_t)rb * rows * ns > UINT32_MAX))return CATS_NATIVE_LJPEG_OVERFLOW;
  for (at = 0; at < need; at++)if (pixels[at] >= (1u << c->precision))return rc;
  if (tw) {
    tile = (uint16_t*)malloc(blockneed * sizeof(uint16_t));
    if (!tile)return CATS_NATIVE_LJPEG_NOSPACE;
  }
  memset(&st, 0, sizeof(st));
  strips = (cats_dng_strip_v1742*)calloc(ns, sizeof(*strips));
  arr = (uint8_t*)malloc((size_t)ns * 8);
  if (!strips || !arr) {
    rc = CATS_NATIVE_LJPEG_NOSPACE;
    goto done;
  }
  for (i = 0; i < ns; i++) {
    unsigned h;
    size_t raw;
    const uint16_t *block;
    y = (i / across) * rows;
    x = tw ? (i % across) * tw : 0;
    h = tw ? rows : (c->height - y < rows ? c->height - y : rows);
    if (tw) {
      cats_dng_tile_copy_v1743(tile, pixels, c->width, c->height, nc, cfa, x, y, tw, th);
      block = tile;
    } else block = pixels + (size_t)y * row;
    if (rb > SIZE_MAX / h) {
      rc = CATS_NATIVE_LJPEG_OVERFLOW;
      goto done;
    }
    raw = rb * h;
    if (cats_dng_padsize_v1742(&rawsize, raw)) {
      rc = CATS_NATIVE_LJPEG_OVERFLOW;
      goto done;
    }
    if (c->compression) {
      cats_jpeg_lossless_config_v1741 jcfg;
      uint8_t *alt = NULL;
      size_t an = 0;
      memset(&jcfg, 0, sizeof(jcfg));
      jcfg.width = tw ? tw : c->width;
      jcfg.height = h;
      jcfg.components = nc;
      jcfg.precision = c->precision;
      jcfg.predictor = c->predictor;
      jcfg.table_policy = c->table_policy;
      rc = cats_jpeg_lossless_encode_adaptive_v1741(block, blockrow * h, &jcfg, &strips[i].data, &strips[i].bytes, NULL);
      if (rc)goto done;
      if (cfa && c->group_cfa && !(jcfg.width & 1u)) {
        jcfg.width /= 2;
        jcfg.components = 2;
        rc = cats_jpeg_lossless_encode_adaptive_v1741(block, blockrow * h, &jcfg, &alt, &an, NULL);
        if (rc) {
          free(alt);
          goto done;
        }
        if (an < strips[i].bytes) {
          free(strips[i].data);
          strips[i].data = alt;
          strips[i].bytes = an;
          strips[i].grouped = 1;
          groups++;
        } else free(alt);
      }
      if (cats_dng_padsize_v1742(&jpegsize, strips[i].bytes)) {
        rc = CATS_NATIVE_LJPEG_OVERFLOW;
        goto done;
      }
    }
  }
  if (c->compression == 1 || (c->compression == 2 && jpegsize < rawsize))compression = 7;
  /* Sorted IFD0, with the raw image itself in the first directory. */
  cats_dng_num_v1742(tags, &nt, 254, 4, 0);
  cats_dng_num_v1742(tags, &nt, 256, 4, c->width);
  cats_dng_num_v1742(tags, &nt, 257, 4, c->height);
  for (i = 0; i < nc; i++)a[i] = c->precision;
  cats_dng_array_v1742(tags, &nt, 258, 3, a, nc);
  cats_dng_num_v1742(tags, &nt, 259, 3, compression);
  cats_dng_num_v1742(tags, &nt, 262, 3, cfa ? 32803 : 34892);
  if (!tw) {
    tag = cats_dng_add_v1742(tags, &nt, 273, 4, ns);
    tag->external = arr;
  }
  cats_dng_num_v1742(tags, &nt, 274, 3, c->orientation);
  cats_dng_num_v1742(tags, &nt, 277, 3, nc);
  if (!tw) {
    cats_dng_num_v1742(tags, &nt, 278, 4, rows);
    tag = cats_dng_add_v1742(tags, &nt, 279, 4, ns);
    tag->external = arr + (size_t)ns * 4;
  }
  cats_dng_num_v1742(tags, &nt, 284, 3, 1);
  if (tw) {
    cats_dng_num_v1742(tags, &nt, 322, 4, tw);
    cats_dng_num_v1742(tags, &nt, 323, 4, th);
    tag = cats_dng_add_v1742(tags, &nt, 324, 4, ns);
    tag->external = arr;
    tag = cats_dng_add_v1742(tags, &nt, 325, 4, ns);
    tag->external = arr + (size_t)ns * 4;
  }
  for (i = 0; i < nc; i++)a[i] = 1;
  cats_dng_array_v1742(tags, &nt, 339, 3, a, nc);
  if (cfa) {
    a[0] = a[1] = 2;
    cats_dng_array_v1742(tags, &nt, 33421, 3, a, 2);
    tag = cats_dng_add_v1742(tags, &nt, 33422, 1, 4);
    memcpy(tag->data, cats_dng_bayer_v1742(c->layout), 4);
  }
  /* Version 1.4 for this restricted integer DNG subset. */
  cats_dng_num_v1742(tags, &nt, 50706, 1, 0);
  tags[nt - 1].count = 4;
  tags[nt - 1].data[0] = 1;
  tags[nt - 1].data[1] = 4;
  cats_dng_num_v1742(tags, &nt, 50707, 1, 0);
  tags[nt - 1].count = 4;
  tags[nt - 1].data[0] = 1;
  tags[nt - 1].data[1] = 4;
  tag = cats_dng_add_v1742(tags, &nt, 50708, 2, (unsigned)modeln);
  tag->external = (const uint8_t*)c->camera_model;
  if (cfa) {
    a[0] = 0;
    a[1] = 1;
    a[2] = 2;
    cats_dng_array_v1742(tags, &nt, 50710, 1, a, 3);
    cats_dng_num_v1742(tags, &nt, 50711, 3, 1);
  }
  a[0] = a[1] = cfa ? 2u : 1u;
  cats_dng_array_v1742(tags, &nt, 50713, 3, a, 2);
  cats_dng_array_v1742(tags, &nt, 50714, 4, c->black, nblack);
  cats_dng_array_v1742(tags, &nt, 50717, 4, c->white, nc);
  tag = cats_dng_add_v1742(tags, &nt, 50718, 5, 2);
  for (i = 0; i < 4; i++)cats_dng_w32_v1742(tag->data + 4 * i, 1);
  a[0] = a[1] = 0;
  cats_dng_array_v1742(tags, &nt, 50719, 4, a, 2);
  a[0] = c->width;
  a[1] = c->height;
  cats_dng_array_v1742(tags, &nt, 50720, 4, a, 2);
  if (c->layout) {
    tag = cats_dng_add_v1742(tags, &nt, 50721, 10, 9);
    for (i = 0; i < 9; i++) {
      cats_dng_w32_v1742(tag->data + 8 * i, (uint32_t)c->color_matrix[i]);
      cats_dng_w32_v1742(tag->data + 8 * i + 4, c->matrix_den);
    }
    tag = cats_dng_add_v1742(tags, &nt, 50728, 5, 3);
    for (i = 0; i < 3; i++) {
      cats_dng_w32_v1742(tag->data + 8 * i, c->neutral[i]);
      cats_dng_w32_v1742(tag->data + 8 * i + 4, c->neutral_den);
    }
    cats_dng_num_v1742(tags, &nt, 50778, 3, c->illuminant);
  }
  a[0] = a[1] = 0;
  a[2] = c->height;
  a[3] = c->width;
  cats_dng_array_v1742(tags, &nt, 50829, 4, a, 4);
  if (c->fps_num) {
    tag = cats_dng_add_v1742(tags, &nt, 51044, 10, 1);
    cats_dng_w32_v1742(tag->data, c->fps_num);
    cats_dng_w32_v1742(tag->data + 4, c->fps_den);
  }
  meta = 8u+2u+12u * nt + 4u;
  for (i = 0; i < nt; i++) {
    size_t len = (size_t)tags[i].count * cats_dng_type_v1742(tags[i].type);
    if (len > 4 && cats_dng_padsize_v1742(&meta, len)) {
      rc = CATS_NATIVE_LJPEG_OVERFLOW;
      goto done;
    }
  }
  full = meta;
  if (cats_dng_addsize_v1742(&full, compression == 7 ? jpegsize : rawsize)) {
    rc = CATS_NATIVE_LJPEG_OVERFLOW;
    goto done;
  }
  if (c->max_bytes && full > c->max_bytes) {
    rc = CATS_NATIVE_LJPEG_NOSPACE;
    goto done;
  }
  dest = (uint8_t*)calloc(full, 1);
  if (!dest) {
    rc = CATS_NATIVE_LJPEG_NOSPACE;
    goto done;
  }
  at = meta;
  for (i = 0; i < ns; i++) {
    unsigned h;
    size_t len;
    const uint16_t*block;
    y = (i / across) * rows;
    x = tw ? (i % across) * tw : 0;
    h = tw ? rows : (c->height - y < rows ? c->height - y : rows);
    len = compression == 7 ? strips[i].bytes : rb * h;
    cats_dng_w32_v1742(arr + 4 * i, (uint32_t)at);
    cats_dng_w32_v1742(arr + 4 * ns + 4 * i, (uint32_t)len);
    if (compression == 7)memcpy(dest + at, strips[i].data, len);
    else {
      if (tw) {
        cats_dng_tile_copy_v1743(tile, pixels, c->width, c->height, nc, cfa, x, y, tw, th);
        block = tile;
      } else block = pixels + (size_t)y * row;
      for (j = 0; j < h; j++)cats_dng_pack_v1742(dest + at + j * rb, block + j * blockrow, blockrow, c->precision);
    }
    at += len + (len & 1u);
  }
  dest[0] = dest[1] = 'I';
  cats_dng_w16_v1742(dest + 2, 42);
  cats_dng_w32_v1742(dest + 4, 8);
  cats_dng_w16_v1742(dest + 8, nt);
  at = 8u+2u+12u * nt + 4u;
  for (i = 0; i < nt; i++) {
    uint8_t *e = dest + 10u+12u * i;
    size_t len = (size_t)tags[i].count * cats_dng_type_v1742(tags[i].type);
    const uint8_t *src = tags[i].external ? tags[i].external : tags[i].data;
    cats_dng_w16_v1742(e, tags[i].tag);
    cats_dng_w16_v1742(e + 2, tags[i].type);
    cats_dng_w32_v1742(e + 4, tags[i].count);
    if (len <= 4)memcpy(e + 8, src, len);
    else {
      cats_dng_w32_v1742(e + 8, (uint32_t)at);
      memcpy(dest + at, src, len);
      at += len + (len & 1u);
    }
  }
  st.bytes = full;
  st.raw_bytes = rawsize;
  st.jpeg_bytes = jpegsize;
  st.strips = ns;
  st.compression = compression;
  st.grouped_strips = compression == 7 ? groups : 0;
  *out = dest;
  *bytes = full;
  if (report) * report = st;
  dest = NULL;
  rc = 0;
done: if (strips)for (i = 0; i < ns; i++)free(strips[i].data);
  free(strips);
  free(arr);
  free(dest);
  free(tile);
  return rc;
}
/* Existing ABI/API and strip output remain unchanged. For tiled output,
 * report.strips is the number of tiles (storage blocks). */
static inline int cats_dng_encode_v1742(const uint16_t*pixels, size_t samples, const cats_dng_config_v1742*c, uint8_t**out, size_t*bytes, cats_dng_stats_v1742*report)
{
  return cats_dng_encode_storage_internal_v1743(pixels, samples, c, 0, 0, out, bytes, report);
}
static inline int cats_dng_encode_tiled_v1743(const uint16_t*pixels, size_t samples, const cats_dng_config_v1742*c, unsigned tw, unsigned th, uint8_t**out, size_t*bytes, cats_dng_stats_v1742*report)
{
  if (!tw || !th)return CATS_NATIVE_LJPEG_INVALID;
  return cats_dng_encode_storage_internal_v1743(pixels, samples, c, tw, th, out, bytes, report);
}
/* Compare two complete files, including IFD arrays and all edge padding.
 * Both candidates must be valid/encodable; tie chooses the strip layout.
 * Keep the existing compression policy in both candidates. */
typedef struct cats_dng_layout_stats_v1743 {
  cats_dng_stats_v1742 selected;
  size_t strip_bytes, tiled_bytes;
  unsigned tile_width, tile_height;
} cats_dng_layout_stats_v1743;
static inline int cats_dng_encode_adaptive_layout_v1743(const uint16_t*pixels, size_t samples, const cats_dng_config_v1742*c, unsigned tw, unsigned th, uint8_t**out, size_t*bytes, cats_dng_layout_stats_v1743*report)
{
  cats_dng_config_v1742 cfg;
  cats_dng_stats_v1742 ss, ts;
  cats_dng_layout_stats_v1743 st;
  uint8_t *strip = NULL,*tile = NULL;
  size_t sn = 0, tn = 0;
  int rc;
  if (!c || !out || !bytes || !tw || !th)return CATS_NATIVE_LJPEG_INVALID;
  cfg = *c;
  cfg.max_bytes = 0;
  rc = cats_dng_encode_v1742(pixels, samples, &cfg, &strip, &sn, &ss);
  if (rc)goto done;
  cfg.rows_per_strip = 0;
  rc = cats_dng_encode_tiled_v1743(pixels, samples, &cfg, tw, th, &tile, &tn, &ts);
  if (rc)goto done;
  if (c->max_bytes && (sn < tn ? sn : tn) > c->max_bytes) {
    rc = CATS_NATIVE_LJPEG_NOSPACE;
    goto done;
  }
  memset(&st, 0, sizeof(st));
  st.strip_bytes = sn;
  st.tiled_bytes = tn;
  if (tn < sn) {
    st.selected = ts;
    st.tile_width = tw;
    st.tile_height = th;
    *out = tile;
    *bytes = tn;
    tile = NULL;
  } else {
    st.selected = ss;
    *out = strip;
    *bytes = sn;
    strip = NULL;
  }
  if (report) * report = st;
  rc = 0;
done: free(strip);
  free(tile);
  return rc;
}
/* Bounded first-IFD parser for this raw subset. Unknown tags are ignored;
 * no traversal of preview IFDs, SubIFDs, linearization or opcodes. */
typedef struct cats_dng_field_v1742 {
  const uint8_t *p;
  unsigned type;
  uint32_t count;
} cats_dng_field_v1742;
static inline int cats_dng_field_read_v1742(const uint8_t*src, size_t len, const uint8_t*e, int be, cats_dng_field_v1742*f)
{
  uint32_t off;
  size_t n;
  unsigned s;
  f->type = cats_dng_r16_v1742(e + 2, be);
  f->count = cats_dng_r32_v1742(e + 4, be);
  s = cats_dng_type_v1742(f->type);
  if (!s || !f->count || f->count > SIZE_MAX / s)return -1;
  n = (size_t)f->count * s;
  if (n <= 4)f->p = e + 8;
  else {
    off = cats_dng_r32_v1742(e + 8, be);
    if (off > len || n > len - off)return -1;
    f->p = src + off;
  }
  return 0;
}
static inline uint32_t cats_dng_val_v1742(const cats_dng_field_v1742*f, unsigned i, int be)
{
  return f->type == 3 ? cats_dng_r16_v1742(f->p + 2u * i, be) : f->type == 4 ? cats_dng_r32_v1742(f->p + 4u * i, be) : f->p[i];
}
static inline int cats_dng_unsigned_v1742(const cats_dng_field_v1742*f)
{
  return f->type == 3 || f->type == 4;
}
typedef struct cats_dng_storage_info_v1743 {
  cats_dng_info_v1742 raw;
  unsigned tile_width, tile_height, blocks;
} cats_dng_storage_info_v1743;
static inline int cats_dng_decode_storage_internal_v1743(const uint8_t*src, size_t len, size_t max_samples, size_t max_tile_samples, int allow_tiles, uint16_t**out, size_t*count, cats_dng_storage_info_v1743*report)
{
  static const unsigned ids[] = {254, 256, 257, 258, 259, 262, 266, 273, 274, 277, 278, 279, 284, 339, 33421, 33422, 50706, 50710, 50711, 322, 323, 324, 325};
  cats_dng_field_v1742 f[sizeof(ids) / sizeof(ids[0])];
  cats_dng_info_v1742 info;
  uint32_t off, nc, photo, ns, rows, tw = 0, th = 0;
  unsigned nt, i, j, prev = 0, y, x, across = 1, oi = 7, bi = 11;
  int be, rc = CATS_NATIVE_LJPEG_INVALID;
  size_t row, rb, need, k, blockrow, blockneed;
  uint16_t*dst = NULL,*tile = NULL;
  if (!src || !out || !count || !max_samples || len < 14)return rc;
  if (src[0] == 'I' && src[1] == 'I')be = 0;
  else if (src[0] == 'M' && src[1] == 'M')be = 1;
  else return rc;
  if (cats_dng_r16_v1742(src + 2, be) != 42)return rc;
  off = cats_dng_r32_v1742(src + 4, be);
  if (off < 8 || off > len || len - off < 6)return rc;
  nt = cats_dng_r16_v1742(src + off, be);
  if (!nt || nt > (len - off - 6) / 12)return rc;
  memset(f, 0, sizeof(f));
  memset(&info, 0, sizeof(info));
  for (i = 0; i < nt; i++) {
    const uint8_t*e = src + off + 2 + 12u * i;
    unsigned tagid = cats_dng_r16_v1742(e, be);
    if (tagid <= prev)return rc;
    prev = tagid;
    if (tagid == 330 || (!allow_tiles && tagid >= 322 && tagid <= 325))return CATS_NATIVE_LJPEG_UNSUPPORTED;
    for (j = 0; j < sizeof(ids) / sizeof(ids[0]); j++)if (tagid == ids[j]) {
        if (cats_dng_field_read_v1742(src, len, e, be, &f[j]))return rc;
        break;
      }
  }
  if (cats_dng_r32_v1742(src + off + 2 + 12u * nt, be))return CATS_NATIVE_LJPEG_UNSUPPORTED;
  for (i = 0; i < 14; i++)if (f[i].p && (!cats_dng_unsigned_v1742(&f[i]) || ((i != 3 && i != 7 && i != 11 && i != 13) && f[i].count != 1)))return rc;
  if (!f[1].p || !f[2].p || !f[3].p || !f[4].p || !f[5].p || !f[9].p || !f[16].p || f[16].type != 1 || f[16].count != 4 || f[16].p[0] != 1)return rc;
  if (f[16].p[1] < 1 || f[16].p[1] > 4)return CATS_NATIVE_LJPEG_UNSUPPORTED;
  if ((f[0].p && cats_dng_val_v1742(&f[0], 0, be) != 0) || (f[6].p && cats_dng_val_v1742(&f[6], 0, be) != 1) || (f[12].p && cats_dng_val_v1742(&f[12], 0, be) != 1))return CATS_NATIVE_LJPEG_UNSUPPORTED;
  info.width = cats_dng_val_v1742(&f[1], 0, be);
  info.height = cats_dng_val_v1742(&f[2], 0, be);
  info.precision = cats_dng_val_v1742(&f[3], 0, be);
  info.compression = cats_dng_val_v1742(&f[4], 0, be);
  photo = cats_dng_val_v1742(&f[5], 0, be);
  nc = cats_dng_val_v1742(&f[9], 0, be);
  rows = 0;
  info.orientation = f[8].p ? cats_dng_val_v1742(&f[8], 0, be) : 1;
  if (!info.width || !info.height || info.width > 65535 || info.height > 65535 || info.precision < 8 || info.precision > 16 || (nc != 1 && nc != 3) || f[3].count != nc || info.orientation < 1 || info.orientation > 8)return rc;
  for (i = 0; i < nc; i++)if (cats_dng_val_v1742(&f[3], i, be) != info.precision)return rc;
  if (f[13].p) {
    if (f[13].count != nc && f[13].count != 1)return rc;
    for (i = 0; i < f[13].count; i++)if (cats_dng_val_v1742(&f[13], i, be) != 1)return CATS_NATIVE_LJPEG_UNSUPPORTED;
  }
  if (info.compression != 1 && info.compression != 7)return CATS_NATIVE_LJPEG_UNSUPPORTED;
  if (photo == 34892)info.layout = nc == 1 ? 0 : 1;
  else if (photo == 32803 && nc == 1) {
    if (!f[14].p || f[14].type != 3 || f[14].count != 2 || cats_dng_val_v1742(&f[14], 0, be) != 2 || cats_dng_val_v1742(&f[14], 1, be) != 2 || !f[15].p || f[15].type != 1 || f[15].count != 4)return CATS_NATIVE_LJPEG_UNSUPPORTED;
    if (f[17].p && (f[17].type != 1 || f[17].count != 3 || f[17].p[0] != 0 || f[17].p[1] != 1 || f[17].p[2] != 2))return CATS_NATIVE_LJPEG_UNSUPPORTED;
    if (f[18].p && (!cats_dng_unsigned_v1742(&f[18]) || f[18].count != 1 || cats_dng_val_v1742(&f[18], 0, be) != 1))return CATS_NATIVE_LJPEG_UNSUPPORTED;
    for (i = 2; i <= 5; i++)if (!memcmp(f[15].p, cats_dng_bayer_v1742(i), 4))break;
    if (i > 5)return CATS_NATIVE_LJPEG_UNSUPPORTED;
    info.layout = i;
  } else return CATS_NATIVE_LJPEG_UNSUPPORTED;
  if (f[19].p || f[20].p || f[21].p || f[22].p) {
    if (f[7].p || f[10].p || f[11].p)return rc;
    for (i = 19; i < 23; i++)if (!f[i].p || !cats_dng_unsigned_v1742(&f[i]) || (i < 21 && f[i].count != 1))return rc;
    tw = cats_dng_val_v1742(&f[19], 0, be);
    th = cats_dng_val_v1742(&f[20], 0, be);
    if (!tw || !th || tw > 65520 || th > 65520 || (tw & 15u) || (th & 15u))return CATS_NATIVE_LJPEG_UNSUPPORTED;
    rows = th;
    across = (info.width + tw - 1) / tw;
    oi = 21;
    bi = 22;
  } else {
    if (!f[7].p || !f[10].p || !f[11].p)return rc;
    rows = cats_dng_val_v1742(&f[10], 0, be);
    if (!rows)return rc;
    if (rows > info.height)rows = info.height;
  }
  ns = across * ((info.height + rows - 1) / rows);
  if (f[oi].count != ns || f[bi].count != ns)return rc;
  info.components = nc;
  info.rows_per_strip = tw ? 0 : rows;
  row = (size_t)info.width * nc;
  if (row > SIZE_MAX / info.height || row > SIZE_MAX / info.precision)return CATS_NATIVE_LJPEG_OVERFLOW;
  need = row * info.height;
  if (need > max_samples || need > SIZE_MAX / 2)return CATS_NATIVE_LJPEG_NOSPACE;
  blockrow = tw ? (size_t)tw * nc : row;
  if (blockrow > SIZE_MAX / rows || blockrow > (SIZE_MAX - 7u) / info.precision)return CATS_NATIVE_LJPEG_OVERFLOW;
  blockneed = blockrow * rows;
  if (tw && (blockneed > max_tile_samples || blockneed > CATS_DNG_MAX_TILE_SAMPLES_V1743))return CATS_NATIVE_LJPEG_NOSPACE;
  rb = (blockrow * info.precision + 7u) / 8u;
  dst = (uint16_t*)malloc(need * 2);
  if (!dst)return CATS_NATIVE_LJPEG_NOSPACE;
  if (tw) {
    tile = (uint16_t*)malloc(blockneed * 2);
    if (!tile) {
      free(dst);
      return CATS_NATIVE_LJPEG_NOSPACE;
    }
  }
  for (i = 0; i < ns; i++) {
    unsigned h;
    uint32_t o = cats_dng_val_v1742(&f[oi], i, be), n = cats_dng_val_v1742(&f[bi], i, be);
    uint16_t*d;
    y = (i / across) * rows;
    x = tw ? (i % across) * tw : 0;
    h = tw ? rows : (info.height - y < rows ? info.height - y : rows);
    d = tw ? tile : dst + (size_t)y * row;
    if (o > len || !n || n > len - o) {
      rc = CATS_NATIVE_LJPEG_TRUNCATED;
      goto bad;
    }
    if (info.compression == 1) {
      if (rb > SIZE_MAX / h || n != rb * h)goto bad;
      for (j = 0; j < h; j++)cats_dng_unpack_v1742(d + j * blockrow, src + o + j * rb, blockrow, info.precision, be);
    } else {
      cats_native_ljpeg_info ji;
      if (n < 2 || src[o + n - 2] != 255 || src[o + n - 1] != 217)goto bad;
      if (cats_native_ljpeg_parse(src + o, n, &ji) || !ji.width || !ji.height || !ji.components || ji.width > SIZE_MAX / ji.height || (size_t)ji.width * ji.height > SIZE_MAX / ji.components || (size_t)ji.width * ji.height * ji.components != blockrow * h || ji.precision != info.precision)goto bad;
      rc = cats_native_ljpeg_decode(src + o, n, d, blockrow * h, &ji);
      if (rc)goto bad;
      rc = CATS_NATIVE_LJPEG_INVALID;
      for (k = 0; k < blockrow * h; k++)if (d[k] >= (1u << info.precision))goto bad;
    }
    if (tw) {
      unsigned copyw = info.width - x < tw ? info.width - x : tw, copyh = info.height - y < th ? info.height - y : th;
      for (j = 0; j < copyh; j++)memcpy(dst + (size_t)(y + j) * row + (size_t)x * nc, tile + (size_t)j * blockrow, (size_t)copyw * nc * 2);
    }
  }
  free(tile);
  *out = dst;
  *count = need;
  if (report) {
    report->raw = info;
    report->tile_width = tw;
    report->tile_height = th;
    report->blocks = ns;
  }
  return 0;
bad: free(tile);
  free(dst);
  return rc;
}
/* v1742 retains its strip-only acceptance rules. The new reader accepts
 * either layout and separately bounds padded tile scratch allocation. */
static inline int cats_dng_decode_v1742(const uint8_t*src, size_t len, size_t max_samples, uint16_t**out, size_t*count, cats_dng_info_v1742*report)
{
  cats_dng_storage_info_v1743 r;
  int rc = cats_dng_decode_storage_internal_v1743(src, len, max_samples, 0, 0, out, count, &r);
  if (!rc && report) * report = r.raw;
  return rc;
}
static inline int cats_dng_decode_storage_v1743(const uint8_t*src, size_t len, size_t max_samples, size_t max_tile_samples, uint16_t**out, size_t*count, cats_dng_storage_info_v1743*report)
{
  return cats_dng_decode_storage_internal_v1743(src, len, max_samples, max_tile_samples, 1, out, count, report);
}
#ifdef __cplusplus
}
#endif

#endif /* CATS_JPEG_H */

#ifdef CATS_JPEG_IMPLEMENTATION
#ifndef CATS_JPEG_IMPLEMENTED
#define CATS_JPEG_IMPLEMENTED
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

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

static int cats_jpg_u16(const unsigned char *p)
{
  return (p[0] << 8) | p[1];
}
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
static void cats_jpg_idct(const int qcoef[64], const unsigned short q[64],
                          const double b[8][8], unsigned char out[64])
{
  double t[8][8];
  int y, x, u, v;
  for (y = 0; y < 8; y++) for (u = 0; u < 8; u++) {
      double a = 0;
      for (v = 0; v < 8; v++) a += b[y][v] * ((double)qcoef[v * 8 + u] * q[v * 8 + u]);
      t[y][u] = a;
    }
  for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) {
      double a = 0;
      for (u = 0; u < 8; u++) a += b[x][u] * t[y][u];
      out[y * 8 + x] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(a * 0.25 + 128.5));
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
static int cats_jpg_get(cats_jpg_bits *bs, int n)
{
  int x = 0, i, bit;
  if (n < 0 || n > 16) {
    bs->error = 1;
    return -1;
  }
  for (i = 0; i < n; i++) {
    bit = cats_jpg_bit(bs);
    if (bit < 0)return -1;
    x = (x << 1) | bit;
  }
  return x;
}
static int cats_jpg_symbol(cats_jpg_bits *bs, const cats_jpg_huff *h)
{
  int i, code = 0, bit, idx;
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
static int cats_jpg_block(cats_jpg_bits *bs, cats_jpg_decoder *d, cats_jpg_comp *c,
                          unsigned char out[64])
{
  int coef[64] = {0};
  int s, delta, k = 1, run, sz, v;
  const cats_jpg_huff *dc = &d->huff[0][c->dc],*ac = &d->huff[1][c->ac];
  s = cats_jpg_symbol(bs, dc);
  if (s < 0 || s > 11 || !cats_jpg_receive(bs, s, &delta))return 0;
  if ((delta > 0 && c->pred > INT_MAX - delta) ||
      (delta < 0 && c->pred < INT_MIN - delta)) return 0;
  c->pred += delta;
  coef[0] = c->pred;
  while (k < 64) {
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
  cats_jpg_idct(coef, d->quant[c->tq], cats_jpg_basis, out);
  return !bs->error;
}
static int cats_jpg_restart(cats_jpg_bits *bs, int expected)
{
  int marker;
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
static unsigned char cats_jpg_sample(const cats_jpg_comp *c, unsigned x, unsigned y,
                                     unsigned mh, unsigned mv)
{
  unsigned sx = x * (unsigned)c->h / mh, sy = y * (unsigned)c->v / mv;
  return c->blocks[(sy >> 3) * (unsigned)c->h + (sx >> 3)][(sy & 7u) * 8 + (sx & 7u)];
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
  if (bs.p >= end || *bs.p != 255)return 0;
  *next = bs.p;
  for (i = 0; i < ns; i++)for (j = (int)ss; j <= (int)se; j++)pc[indices[i]].stage[j] = (unsigned char)al;
  return 1;
}

static int cats_jpg_progressive_decode(const unsigned char *data, size_t size,
                                       cats_jpeg_image *output)
{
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
      for (unsigned y = 0; y < mcu_h && mcu_y * mcu_h + y < d->h; y++)
        for (unsigned x = 0; x < mcu_w && mcu_x * mcu_w + x < d->w; x++) {
          unsigned oy = mcu_y * mcu_h + y, ox = mcu_x * mcu_w + x;
          size_t off = ((size_t)oy * d->w + ox) * d->nc;
          if (d->nc == 1)pixels[off] = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
          else {
            int yy = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
            int cb = (int)cats_jpg_sample(&d->comp[1], x, y, d->mh, d->mv) -128;
            int cr = (int)cats_jpg_sample(&d->comp[2], x, y, d->mh, d->mv) -128;
            pixels[off] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(yy + 1.402 * cr + 0.5));
            pixels[off + 1] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(yy - 0.344136 * cb - 0.714136 * cr + 0.5));
            pixels[off + 2] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(yy + 1.772 * cb + 0.5));
          }
        }
    }
  output->pixels = pixels;
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  pixels = NULL;
  status = CATS_JPEG_OK;
end_progressive:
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
  size_t result_size;
  int seen_sof = 0, have_scan = 0, status = CATS_JPEG_INVALID;
  int marker, i, j, seglen;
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
  for (mcu_y = 0; mcu_y < my; mcu_y++)for (mcu_x = 0; mcu_x < mx; mcu_x++) {
      for (i = 0; i < d->scan_n; i++) {
        cats_jpg_comp *c = &d->comp[d->scan_idx[i]];
        for (j = 0; j < c->h * c->v; j++)
          if (!cats_jpg_block(&bs, d, c, c->blocks[j]))goto finish;
      }
      /* Emit the decoded MCU; clamp at image boundary. */
      for (unsigned y = 0; y < mcu_h && mcu_y * mcu_h + y < d->h; y++) {
        for (unsigned x = 0; x < mcu_w && mcu_x * mcu_w + x < d->w; x++) {
          unsigned iy = mcu_y * mcu_h + y, ix = mcu_x * mcu_w + x;
          size_t ofs = ((size_t)iy * d->w + ix) * d->nc;
          if (d->nc == 1)result[ofs] = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
          else {
            int Y = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
            int Cb = (int)cats_jpg_sample(&d->comp[1], x, y, d->mh, d->mv) -128;
            int Cr = (int)cats_jpg_sample(&d->comp[2], x, y, d->mh, d->mv) -128;
            result[ofs] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(Y + 1.402 * Cr + 0.5));
            result[ofs + 1] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(Y - 0.344136 * Cb - 0.714136 * Cr + 0.5));
            result[ofs + 2] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(Y + 1.772 * Cb + 0.5));
          }
        }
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
    if (tail >= end || *tail != 255)goto finish;
    while (tail < end && *tail == 255)tail++;
    if (tail >= end || *tail != 0xd9)goto finish;
  }
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  output->pixels = result;
  result = NULL;
  status = CATS_JPEG_OK;
finish:
  free(result);
  free(d);
  return status;
}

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
static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                   unsigned channels, int quality,
                                   unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpg_encode_impl(pixels, width, height, channels, quality, encoded, encoded_size, 0, 0, 0, 0);
}
static inline int cats_jpeg_encode_progressive(const unsigned char *pixels, unsigned width, unsigned height,
    unsigned channels, int quality,
    unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpg_encode_impl(pixels, width, height, channels, quality, encoded, encoded_size, 1, 0, 0, 0);
}
static inline size_t cats_jpeg_input_bytes_v1707(const cats_jpeg_config_v1707 *c)
{
  size_t y, n, cn;
  unsigned dx, dy, k;
  if (!c || !c->width || !c->height || c->width > 65535u || c->height > 65535u ||
      c->format > 3u || c->sampling > 2u || (!c->format && c->sampling) ||
      !c->quality || c->quality > 100u || c->progressive > 1u || c->restart_interval > 65535u)return 0;
  if ((size_t)c->width > SIZE_MAX / c->height)return 0;
  y = (size_t)c->width * c->height;
  if (c->format == CATS_JPEG_YCBCR_V1707) {
    dx = c->sampling ? 2u : 1u;
    dy = c->sampling == 2u ? 2u : 1u;
    cn = (size_t)((c->width + dx - 1u) / dx) * ((c->height + dy - 1u) / dy);
    if (cn > (SIZE_MAX - y) / 2u)return 0;
    n = y + 2u * cn;
  } else {
    k = c->format == 0u ? 1u : c->format == 1u ? 3u : 4u;
    if (y > SIZE_MAX / k)return 0;
    n = y * k;
  }
  return n;
}
static inline int cats_jpeg_encode_ex_v1707(const uint8_t *src, size_t src_bytes,
    const cats_jpeg_config_v1707 *c, uint8_t **out, size_t *bytes)
{
  size_t need = cats_jpeg_input_bytes_v1707(c), n = 0;
  uint8_t *p = NULL;
  int rc;
  if (!need || src_bytes != need || !src || !out || !bytes)return CATS_JPEG_INVALID;
  rc = cats_jpg_encode_impl(src, c->width, c->height, c->format == 0u ? 1u : c->format == 2u ? 4u : 3u,
                            (int)c->quality, &p, &n, (int)c->progressive, c->sampling, c->restart_interval, c->format == 3u);
  if (rc)return rc;
  *out = p;
  *bytes = n;
  return 0;
}
static int cats_mjpeg_control_ok_v1707(const cats_mjpeg_control_v1707 *r)
{
  return r && r->quality_min >= 1u && r->quality_min <= r->quality_max && r->quality_max <= 100u;
}
static inline int cats_mjpeg_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
    const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den, const cats_mjpeg_control_v1707 *r)
{
  cats_mjpeg_stream_v1707 t;
  size_t n = cats_jpeg_input_bytes_v1707(c);
  if (!s || !n || c->progressive || !fps_num || !fps_den || fps_num > 1000000u || fps_den > 1000000u ||
      !cats_mjpeg_control_ok_v1707(r))return CATS_JPEG_INVALID;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.control = *r;
  t.frame_bytes = n;
  t.fps_num = fps_num;
  t.fps_den = fps_den;
  t.last_quality = c->quality;
  *s = t;
  return 0;
}
static inline int cats_mjpeg_mov_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
    const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den, const cats_mjpeg_control_v1707 *r)
{
  int rc = cats_mjpeg_stream_init_v1707(s, c, fps_num, fps_den, r);
  if (!rc)s->fragmented = 1;
  return rc;
}
/* Small native single-track ISO BMFF/QuickTime writer, using the same byte
 * buffer as the JPEG coder, not its stuffed entropy bit writer. */
static void cats_jpg_mov_u32_v1707(cats_jpg_writer *w, uint32_t v)
{
  cats_jpg_w16(w, v >> 16);
  cats_jpg_w16(w, v & 65535u);
}
static void cats_jpg_mov_zero_v1707(cats_jpg_writer *w, unsigned n)
{
  while (n--)cats_jpg_put(w, 0);
}
static size_t cats_jpg_mov_box_v1707(cats_jpg_writer *w, uint32_t tag)
{
  size_t p = w->size;
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, tag);
  return p;
}
static void cats_jpg_mov_close_v1707(cats_jpg_writer *w, size_t p)
{
  size_t n = w->size - p;
  if (w->fail || p > w->size || n < 8u || n > UINT32_MAX) {
    w->fail = 1;
    return;
  }
  w->data[p] = (uint8_t)(n >> 24);
  w->data[p + 1] = (uint8_t)(n >> 16);
  w->data[p + 2] = (uint8_t)(n >> 8);
  w->data[p + 3] = (uint8_t)n;
}
static void cats_jpg_mov_identity_v1707(cats_jpg_writer *w)
{
  static const uint32_t m[9] = {65536, 0, 0, 0, 65536, 0, 0, 0, 0x40000000};
  for (unsigned i = 0; i < 9u; i++)cats_jpg_mov_u32_v1707(w, m[i]);
}
static void cats_jpg_mov_init_v1707(cats_jpg_writer *w, const cats_mjpeg_stream_v1707 *s)
{
  size_t a, moov, trak, mdia, minf, dinf, dref, stbl, stsd, mvex;
  a = cats_jpg_mov_box_v1707(w, 0x66747970);
  cats_jpg_mov_u32_v1707(w, 0x71742020);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 0x71742020);
  cats_jpg_mov_close_v1707(w, a);
  moov = cats_jpg_mov_box_v1707(w, 0x6d6f6f76);
  a = cats_jpg_mov_box_v1707(w, 0x6d766864);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_mov_u32_v1707(w, s->fps_num);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 65536);
  cats_jpg_w16(w, 256);
  cats_jpg_mov_zero_v1707(w, 10);
  cats_jpg_mov_identity_v1707(w);
  cats_jpg_mov_zero_v1707(w, 24);
  cats_jpg_mov_u32_v1707(w, 2);
  cats_jpg_mov_close_v1707(w, a);
  trak = cats_jpg_mov_box_v1707(w, 0x7472616b);
  a = cats_jpg_mov_box_v1707(w, 0x746b6864);
  cats_jpg_mov_u32_v1707(w, 7);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_zero_v1707(w, 24);
  cats_jpg_mov_identity_v1707(w);
  cats_jpg_mov_u32_v1707(w, s->config.width << 16u);
  cats_jpg_mov_u32_v1707(w, s->config.height << 16u);
  cats_jpg_mov_close_v1707(w, a);
  mdia = cats_jpg_mov_box_v1707(w, 0x6d646961);
  a = cats_jpg_mov_box_v1707(w, 0x6d646864);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_mov_u32_v1707(w, s->fps_num);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x68646c72);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 0x6d686c72);
  cats_jpg_mov_u32_v1707(w, 0x76696465);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_put(w, 4);
  cats_jpg_mov_u32_v1707(w, 0x63617473);
  cats_jpg_mov_close_v1707(w, a);
  minf = cats_jpg_mov_box_v1707(w, 0x6d696e66);
  a = cats_jpg_mov_box_v1707(w, 0x766d6864);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  dinf = cats_jpg_mov_box_v1707(w, 0x64696e66);
  dref = cats_jpg_mov_box_v1707(w, 0x64726566);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 1);
  a = cats_jpg_mov_box_v1707(w, 0x75726c20);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, dref);
  cats_jpg_mov_close_v1707(w, dinf);
  stbl = cats_jpg_mov_box_v1707(w, 0x7374626c);
  stsd = cats_jpg_mov_box_v1707(w, 0x73747364);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 1);
  a = cats_jpg_mov_box_v1707(w, 0x6a706567);
  cats_jpg_mov_zero_v1707(w, 6);
  cats_jpg_w16(w, 1);
  cats_jpg_mov_zero_v1707(w, 16);
  cats_jpg_w16(w, s->config.width);
  cats_jpg_w16(w, s->config.height);
  cats_jpg_mov_u32_v1707(w, 0x00480000);
  cats_jpg_mov_u32_v1707(w, 0x00480000);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_w16(w, 1);
  {
    static const char name[] = "Photo-JPEG";
    cats_jpg_put(w, 10);
    for (unsigned i = 0; i < 10u; i++)cats_jpg_put(w, (uint8_t)name[i]);
    cats_jpg_mov_zero_v1707(w, 21);
  }
  cats_jpg_w16(w, s->config.format ? 24u : 40u);
  cats_jpg_w16(w, 65535);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, stsd);
  a = cats_jpg_mov_box_v1707(w, 0x73747473);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x73747363);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x7374737a);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x7374636f);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, stbl);
  cats_jpg_mov_close_v1707(w, minf);
  cats_jpg_mov_close_v1707(w, mdia);
  cats_jpg_mov_close_v1707(w, trak);
  mvex = cats_jpg_mov_box_v1707(w, 0x6d766578);
  a = cats_jpg_mov_box_v1707(w, 0x74726578);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_u32_v1707(w, s->fps_den);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 0x02000000);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, mvex);
  cats_jpg_mov_close_v1707(w, moov);
}
static int cats_jpg_mov_packet_v1707(const cats_mjpeg_stream_v1707 *s, const uint8_t *p, size_t n,
                                     uint8_t **out, size_t *bytes, size_t *init)
{
  cats_jpg_writer w;
  size_t a, moof, traf;
  uint64_t dts = s->frames * (uint64_t)s->fps_den;
  if (n > UINT32_MAX - 108u || s->frames >= UINT32_MAX)return CATS_JPEG_NOMEM;
  memset(&w, 0, sizeof(w));
  if (!s->frames)cats_jpg_mov_init_v1707(&w, s);
  *init = w.size;
  moof = cats_jpg_mov_box_v1707(&w, 0x6d6f6f66);
  a = cats_jpg_mov_box_v1707(&w, 0x6d666864);
  cats_jpg_mov_u32_v1707(&w, 0);
  cats_jpg_mov_u32_v1707(&w, (uint32_t)s->frames + 1u);
  cats_jpg_mov_close_v1707(&w, a);
  traf = cats_jpg_mov_box_v1707(&w, 0x74726166);
  a = cats_jpg_mov_box_v1707(&w, 0x74666864);
  cats_jpg_mov_u32_v1707(&w, 0x00020000);
  cats_jpg_mov_u32_v1707(&w, 1);
  cats_jpg_mov_close_v1707(&w, a);
  a = cats_jpg_mov_box_v1707(&w, 0x74666474);
  cats_jpg_mov_u32_v1707(&w, 0x01000000);
  cats_jpg_mov_u32_v1707(&w, (uint32_t)(dts >> 32));
  cats_jpg_mov_u32_v1707(&w, (uint32_t)dts);
  cats_jpg_mov_close_v1707(&w, a);
  a = cats_jpg_mov_box_v1707(&w, 0x7472756e);
  cats_jpg_mov_u32_v1707(&w, 0x00000701);
  cats_jpg_mov_u32_v1707(&w, 1);
  cats_jpg_mov_u32_v1707(&w, 108);
  cats_jpg_mov_u32_v1707(&w, s->fps_den);
  cats_jpg_mov_u32_v1707(&w, (uint32_t)n);
  cats_jpg_mov_u32_v1707(&w, 0x02000000);
  cats_jpg_mov_close_v1707(&w, a);
  cats_jpg_mov_close_v1707(&w, traf);
  cats_jpg_mov_close_v1707(&w, moof);
  if (w.fail || w.size - moof != 100u || w.size > SIZE_MAX - 8u-n) {
    free(w.data);
    return CATS_JPEG_NOMEM;
  }
  a = cats_jpg_mov_box_v1707(&w, 0x6d646174);
  if (!w.fail) {
    size_t need = w.size + n;
    uint8_t *q = (uint8_t*)realloc(w.data, need);
    if (!q)w.fail = 1;
    else {
      w.data = q;
      w.cap = need;
      memcpy(w.data + w.size, p, n);
      w.size = need;
    }
  }
  cats_jpg_mov_close_v1707(&w, a);
  if (w.fail) {
    free(w.data);
    return CATS_JPEG_NOMEM;
  }
  *out = w.data;
  *bytes = w.size;
  return 0;
}
static inline int cats_mjpeg_stream_set_control_v1707(cats_mjpeg_stream_v1707 *s, const cats_mjpeg_control_v1707 *r)
{
  if (!s || !s->frame_bytes || s->finished || !cats_mjpeg_control_ok_v1707(r))return CATS_JPEG_INVALID;
  if (s->control.target_bps != r->target_bps) {
    s->phase = 0;
    s->balance_bytes = 0;
  }
  s->control = *r;
  return 0;
}
static inline int cats_mjpeg_stream_push_v1707(cats_mjpeg_stream_v1707 *s, const uint8_t *src, size_t src_bytes,
    uint8_t **out, size_t *bytes, cats_mjpeg_packet_v1707 *meta)
{
  cats_jpeg_config_v1707 c;
  cats_mjpeg_packet_v1707 m;
  uint64_t phase = 0, grant = 0, budget = 0, den, amount;
  int64_t balance = 0, limit = 0;
  unsigned lo, hi, q, trial = 0, bestq = 0;
  uint8_t *best = NULL;
  size_t bestn = 0;
  int bestfit = 0;
  if (!s || !s->frame_bytes || s->finished || !src || src_bytes != s->frame_bytes || !out || !bytes || s->frames == UINT64_MAX || (s->fragmented && s->frames >= UINT32_MAX))return CATS_JPEG_INVALID;
  c = s->config;
  lo = s->control.quality_min;
  hi = s->control.quality_max;
  if (s->control.target_bps) {
    den = 8u * (uint64_t)s->fps_num;
    amount = (uint64_t)s->control.target_bps * s->fps_den + s->phase;
    grant = amount / den;
    phase = amount % den;
    balance = s->balance_bytes;
    budget = (int64_t)grant + balance > 0 ? (uint64_t)((int64_t)grant + balance) : 0;
    limit = (int64_t)s->control.target_bps / 8;
    if (limit < 1)limit = 1;
  } else {
    /* With no target, try the requested fixed quality only. */
    q = c.quality;
    if (q < lo)q = lo;
    if (q > hi)q = hi;
    lo = hi = q;
  }
  /* Endpoint checks followed by bounded binary search. Quality/file size is
   * not guaranteed monotone; best measured fitting candidate is retained. */
  {
    unsigned seen[101] = {0}, a = lo, b = hi;
    while (trial < 9u && a <= b) {
      uint8_t *p = NULL;
      size_t n = 0;
      int rc, hard, fit;
      q = trial == 0u ? hi : trial == 1u ? lo : a + (b - a) / 2u;
      if (seen[q]) {
        if (q == a) {
          a++;
          continue;
        }
        if (q == b) {
          b--;
          continue;
        }
        break;
      }
      seen[q] = 1;
      c.quality = q;
      trial++;
      rc = cats_jpeg_encode_ex_v1707(src, src_bytes, &c, &p, &n);
      if (rc) {
        free(best);
        return rc;
      }
      hard = !s->control.max_frame_bytes || n <= s->control.max_frame_bytes;
      fit = hard && (!s->control.target_bps || n <= budget);
      if (hard && (!best || (fit && !bestfit) || (fit && bestfit && q > bestq) ||
                   (!fit && !bestfit && (n < bestn || (n == bestn && q > bestq))))) {
        free(best);
        best = p;
        bestn = n;
        bestq = q;
        bestfit = fit;
        p = NULL;
      }
      free(p);
      if (trial == 1u) {
        if (fit || lo == hi)break;
        continue;
      }
      if (fit) {
        if (q >= b)break;
        a = q + 1u;
      } else {
        if (q == 0u)break;
        b = q - 1u;
      }
    }
  }
  if (!best)return -4;
  if (bestn > UINT64_MAX - s->total_bytes) {
    free(best);
    return CATS_JPEG_NOMEM;
  }
  if (s->control.target_bps) {
    int64_t avail = (int64_t)grant + balance;
    if (bestn > (uint64_t)INT64_MAX || avail < INT64_MIN + (int64_t)bestn)balance = -limit;
    else balance = avail - (int64_t)bestn;
    if (balance > limit)balance = limit;
    if (balance < -limit)balance = -limit;
  }
  memset(&m, 0, sizeof(m));
  m.frame_index = s->frames;
  m.total_bytes = s->total_bytes + bestn;
  m.grant_bytes = grant;
  m.budget_bytes = budget;
  m.balance_bytes = balance;
  m.bytes = m.payload_bytes = bestn;
  m.quality = bestq;
  m.trials = trial;
  m.over_budget = s->control.target_bps && !bestfit;
  if (s->fragmented) {
    uint8_t *p = NULL;
    int rc = cats_jpg_mov_packet_v1707(s, best, bestn, &p, &m.bytes, &m.init_bytes);
    free(best);
    if (rc)return rc;
    best = p;
  }
  if (m.bytes > UINT64_MAX - s->total_wire_bytes) {
    free(best);
    return CATS_JPEG_NOMEM;
  }
  s->frames++;
  s->total_bytes = m.total_bytes;
  s->total_wire_bytes += m.bytes;
  s->phase = phase;
  s->balance_bytes = balance;
  s->last_quality = bestq;
  *out = best;
  *bytes = m.bytes;
  if (meta) * meta = m;
  return 0;
}
static inline int cats_mjpeg_stream_finish_v1707(cats_mjpeg_stream_v1707 *s)
{
  if (!s || !s->frames || s->finished)return CATS_JPEG_INVALID;
  s->finished = 1;
  return 0;
}
/* Extended sequential DCT JPEG (SOF1), 12-bit grayscale. The 12-bit
 * coefficient path is independent of the baseline 8-bit output buffer.
 * Shared entropy, DCT basis, and canonical Huffman helpers remain canonical.
 * No libjpeg, libjpeg-turbo or other native runtime dependency. */
static void cats_jpg12_fdct(const uint16_t in[64], const uint8_t q[64], int coef[64])
{
  double tmp[8][8];
  unsigned x, y, u, v;
  for (v = 0; v < 8; v++)for (x = 0; x < 8; x++) {
      double a = 0;
      for (y = 0; y < 8; y++)a += cats_jpg_basis[y][v] * ((double)in[y * 8 + x] - 2048.0);
      tmp[v][x] = a;
    }
  for (v = 0; v < 8; v++)for (u = 0; u < 8; u++) {
      double a = 0;
      for (x = 0; x < 8; x++)a += cats_jpg_basis[x][u] * tmp[v][x];
      coef[v * 8 + u] = cats_jpg_round_int(a / (4.0 * q[v * 8 + u]));
    }
}
static void cats_jpg12_idct(const int coef[64], const uint16_t q[64], uint16_t out[64])
{
  double tmp[8][8];
  unsigned x, y, u, v;
  for (y = 0; y < 8; y++)for (u = 0; u < 8; u++) {
      double a = 0;
      for (v = 0; v < 8; v++)a += cats_jpg_basis[y][v] * ((double)coef[v * 8 + u] * (double)q[v * 8 + u]);
      tmp[y][u] = a;
    }
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      double a = 0;
      int val;
      for (u = 0; u < 8; u++)a += cats_jpg_basis[x][u] * tmp[y][u];
      val = cats_jpg_round_int(a * .25 + 2048.0);
      out[y * 8 + x] = (uint16_t)(val < 0 ? 0 : val > 4095 ? 4095 : val);
    }
}
static int cats_jpg12_dqt(cats_jpg_decoder *d, const uint8_t *p, size_t n)
{
  size_t pos = 0;
  unsigned i, t, prec, q;
  while (pos < n) {
    uint8_t b = p[pos++];
    t = b & 15u;
    prec = b >> 4;
    if (t > 3u || prec > 1u || n - pos < 64u * (size_t)(prec + 1u))return 0;
    for (i = 0; i < 64u; i++) {
      if (prec) {
        q = (unsigned)p[pos] << 8 | p[pos + 1];
        pos += 2;
      } else q = p[pos++];
      if (!q)return 0;
      d->quant[t][cats_jpg_zig[i]] = (uint16_t)q;
    }
    d->qpresent[t] = 1;
  }
  return pos == n;
}
static int cats_jpg12_block(cats_jpg_bits *bs, cats_jpg_decoder *d, cats_jpg_comp *c, uint16_t out[64])
{
  int coef[64] = {0}, s, v, k = 1, run, sz;
  s = cats_jpg_symbol(bs, &d->huff[0][c->dc]);
  if (s < 0 || s > 15 || !cats_jpg_receive(bs, s, &v))return 0;
  if ((v > 0 && c->pred > INT_MAX - v) || (v < 0 && c->pred < INT_MIN - v))return 0;
  c->pred += v;
  coef[0] = c->pred;
  while (k < 64) {
    s = cats_jpg_symbol(bs, &d->huff[1][c->ac]);
    if (s < 0)return 0;
    if (!s)break;
    run = s >> 4;
    sz = s & 15;
    if (!sz) {
      if (run != 15)return 0;
      k += 16;
      if (k > 64)return 0;
      continue;
    }
    k += run;
    if (k >= 64 || !cats_jpg_receive(bs, sz, &v))return 0;
    coef[cats_jpg_zig[k++]] = v;
  }
  cats_jpg12_idct(coef, d->quant[c->tq], out);
  return !bs->error;
}
static int cats_jpg12_huff_tables(cats_jpg_huff *dc, cats_jpg_huff *ac)
{
  unsigned i, r, s, k = 0;
  /* Fixed canonical tables cover JPEG 12-bit's complete category range.
   * DC: 16 codes of length 5; AC: 242 codes of length 8. Both leave
   * unused tail codes so that the all-ones marker pad is unambiguous. */
  memset(dc, 0, sizeof *dc);
  memset(ac, 0, sizeof *ac);
  dc->counts[4] = 16u;
  ac->counts[7] = 242u;
  for (i = 0; i < 16u; i++)dc->vals[i] = (uint8_t)i;
  ac->vals[k++] = 0;
  ac->vals[k++] = 0xf0;
  for (r = 0; r < 16u; r++)for (s = 1u; s <= 15u; s++)ac->vals[k++] = (uint8_t)((r << 4) | s);
  return k == 242u && cats_jpg_huff_init(dc) && cats_jpg_huff_init(ac);
}
static uint16_t cats_jpg12_clamp(double v)
{
  int x = cats_jpg_round_int(v);
  return (uint16_t)(x < 0 ? 0 : x > 4095 ? 4095 : x);
}
static uint16_t cats_jpg12_component(const uint16_t *p, unsigned channels, unsigned plane)
{
  if (channels == 1)return p[0];
  if (plane == 0)return cats_jpg12_clamp(.299 * p[0] + .587 * p[1] + .114 * p[2]);
  if (plane == 1)return cats_jpg12_clamp(2048.0 - .168736 * p[0] - .331264 * p[1] + .5 * p[2]);
  return cats_jpg12_clamp(2048.0 + .5 * p[0] - .418688 * p[1] - .081312 * p[2]);
}
static inline int cats_jpeg12_encode_subsampled(const uint16_t *pixels, unsigned width, unsigned height,
    unsigned channels, int quality, unsigned sampling, unsigned char **encoded, size_t *encoded_size)
{
  cats_jpg_writer w;
  cats_jpg_huff *h = NULL;
  uint8_t q[64];
  uint16_t block[64];
  int coef[64], pred[3] = {0, 0, 0}, scale, status = CATS_JPEG_INVALID;
  unsigned x, y, i, j, plane, hs = (sampling ? 2u : 1u), vs = (sampling == 2u ? 2u : 1u);
  if (!encoded || !encoded_size)return CATS_JPEG_INVALID;
  *encoded = NULL;
  *encoded_size = 0;
  if (!pixels || !width || !height || (channels != 1u && channels != 3u) ||
      width > 16384u || height > 16384u || sampling > 2u || (channels == 1u && sampling != 0u) ||
      width > SIZE_MAX / height / channels / sizeof(uint16_t) ||
      (size_t)width * height > 64000000u || quality < 1 || quality > 100)
    return CATS_JPEG_INVALID;
  for (i = 0; i < (size_t)width * height * channels; i++)if (pixels[i] > 4095u)return CATS_JPEG_INVALID;
  memset(&w, 0, sizeof w);
  h = (cats_jpg_huff*)calloc(2, sizeof *h);
  if (!h)return CATS_JPEG_NOMEM;
  if (!cats_jpg12_huff_tables(h, h + 1))goto finish;
  scale = quality < 50 ? 5000 / quality : 200 - 2 * quality;
  for (i = 0; i < 64; i++) {
    j = (unsigned)((cats_jpg_qy[i] * scale + 50) / 100);
    q[i] = (uint8_t)(j < 4u ? 4u : j > 255u ? 255u : j);
  }
  cats_jpg_marker(&w, 0xd8);
  cats_jpg_write_dqt(&w, 0, q);
  cats_jpg_marker(&w, 0xc1);
  cats_jpg_w16(&w, 8u+3u * channels);
  cats_jpg_put(&w, 12);
  cats_jpg_w16(&w, height);
  cats_jpg_w16(&w, width);
  cats_jpg_put(&w, (uint8_t)channels);
  for (i = 0; i < channels; i++) {
    cats_jpg_put(&w, (uint8_t)(i + 1u));
    cats_jpg_put(&w, (uint8_t)(!i ? ((hs << 4u) | vs) : 0x11u));
    cats_jpg_put(&w, 0);
  }
  cats_jpg_write_dht(&w, 0, 0, h);
  cats_jpg_write_dht(&w, 1, 0, h + 1);
  cats_jpg_marker(&w, 0xda);
  cats_jpg_w16(&w, 6u+2u * channels);
  cats_jpg_put(&w, (uint8_t)channels);
  for (i = 0; i < channels; i++) {
    cats_jpg_put(&w, (uint8_t)(i + 1u));
    cats_jpg_put(&w, 0);
  }
  cats_jpg_put(&w, 0);
  cats_jpg_put(&w, 63);
  cats_jpg_put(&w, 0);
  /* Each interleaved MCU holds hs*vs Y blocks and one block per Cb/Cr. */
  for (y = 0; y < height; y += 8u * vs)for (x = 0; x < width; x += 8u * hs)
      for (plane = 0; plane < channels; plane++) {
        unsigned bx, by, nx = plane ? 1u : hs, ny = plane ? 1u : vs;
        for (by = 0; by < ny; by++)for (bx = 0; bx < nx; bx++) {
            unsigned xx, yy, k = 0, stepx = plane ? hs : 1u, stepy = plane ? vs : 1u;
            int delta, cat, run = 0, v;
            for (yy = 0; yy < 8u; yy++)for (xx = 0; xx < 8u; xx++) {
                unsigned px = x + (bx * 8u+xx) * stepx, py = y + (by * 8u+yy) * stepy;
                unsigned ax, ay, sum = 0, number = stepx * stepy;
                for (ay = 0; ay < stepy; ay++)for (ax = 0; ax < stepx; ax++) {
                    unsigned ix = px + ax < width ? px + ax : width - 1u;
                    unsigned iy = py + ay < height ? py + ay : height - 1u;
                    sum += cats_jpg12_component(pixels + ((size_t)iy * width + ix) * channels, channels, plane);
                  }
                block[k++] = (uint16_t)((sum + number / 2u) / number);
              }
            cats_jpg12_fdct(block, q, coef);
            delta = coef[0] - pred[plane];
            pred[plane] = coef[0];
            cat = cats_jpg_category(delta);
            if (cat > 15) {
              status = CATS_JPEG_UNSUPPORTED;
              goto finish;
            }
            cats_jpg_write_symbol(&w, h, cat);
            cats_jpg_write_value(&w, delta, cat);
            for (k = 1; k < 64; k++) {
              v = coef[cats_jpg_zig[k]];
              if (!v) {
                run++;
                continue;
              }
              while (run >= 16) {
                cats_jpg_write_symbol(&w, h + 1, 0xf0);
                run -= 16;
              }
              cat = cats_jpg_category(v);
              if (cat > 15) {
                status = CATS_JPEG_UNSUPPORTED;
                goto finish;
              }
              cats_jpg_write_symbol(&w, h + 1, (run << 4) | cat);
              cats_jpg_write_value(&w, v, cat);
              run = 0;
            }
            if (run)cats_jpg_write_symbol(&w, h + 1, 0);
          }
      }
  cats_jpg_flush_bits(&w);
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
static inline int cats_jpeg12_encode(const uint16_t *pixels, unsigned width, unsigned height,
                                     unsigned channels, int quality, unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpeg12_encode_subsampled(pixels, width, height, channels, quality, 0u, encoded, encoded_size);
}
static inline int cats_jpeg12_encode_gray(const uint16_t *pixels, unsigned width, unsigned height,
    int quality, unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpeg12_encode(pixels, width, height, 1u, quality, encoded, encoded_size);
}
static int cats_jpeg12__decode_impl(const void *source, size_t bytes, cats_jpeg12_image *result, unsigned ycbcr)
{
  const uint8_t *src = (const uint8_t*)source,*p,*end;
  cats_jpg_decoder *d = NULL;
  cats_jpg_bits bs;
  uint16_t *pixels = NULL;
  int status = CATS_JPEG_INVALID, seen_sof = 0, seen_scan = 0, marker;
  if (!result)return CATS_JPEG_INVALID;
  memset(result, 0, sizeof *result);
  if (!src || bytes < 4u || src[0] != 255 || src[1] != 0xd8)return status;
  d = (cats_jpg_decoder*)calloc(1, sizeof *d);
  if (!d)return CATS_JPEG_NOMEM;
  p = src + 2;
  end = src + bytes;
  while (p < end) {
    size_t seglen;
    const uint8_t *s;
    size_t n;
    if (*p++ != 255u)goto done;
    do {
      if (p == end)goto done;
      marker = *p++;
    } while (marker == 255);
    if (marker == 0xd9)break;
    if (marker == 0xd8 || marker == 0 || (marker >= 0xd0 && marker <= 0xd7) || marker == 1)goto done;
    if ((size_t)(end - p) < 2u)goto done;
    seglen = cats_jpg_u16(p);
    p += 2;
    if (seglen < 2u || seglen - 2u > (size_t)(end - p))goto done;
    s = p;
    n = seglen - 2u;
    p += n;
    if (marker == 0xdb) {
      if (!cats_jpg12_dqt(d, s, n))goto done;
    } else if (marker == 0xc4) {
      if (!cats_jpg_parse_dht(d, s, n))goto done;
    } else if (marker == 0xc1) {
      uint8_t sof[15];
      unsigned j;
      if (seen_sof++ || (n != 9u && n != 15u) || s[0] != 12u ||
          (s[5] != 1u && s[5] != 3u) || n != 6u+3u * s[5])goto done;
      for (j = 0; j < s[5]; j++) {
        unsigned hv = s[7u+3u * j];
        if (s[6u+3u * j] != j + 1u || s[8u+3u * j] > 3u ||
            (j ? hv != 0x11u : (hv != 0x11u && hv != 0x21u && hv != 0x22u)))goto done;
      }
      memcpy(sof, s, n);
      sof[0] = 8; /* same dimensions/component parser */
      if (!cats_jpg_parse_sof(d, sof, n))goto done;
    } else if (marker == 0xdd) {
      if (n != 2u)goto done;
      d->ri = (unsigned)cats_jpg_u16(s);
    } else if (marker == 0xda) {
      unsigned x, y, idx = 0, rst = 0, bx, by, plane, hs, vs;
      uint16_t blocks[3][4][64];
      if (!seen_sof || seen_scan++ || !cats_jpg_parse_sos(d, s, n))goto done;
      if (d->w > SIZE_MAX / d->h / d->nc / sizeof(uint16_t) ||
          d->w > 16384u || d->h > 16384u || (size_t)d->w * d->h > 64000000u)goto done;
      pixels = (uint16_t*)malloc((size_t)d->w * d->h * d->nc * sizeof(uint16_t));
      if (!pixels) {
        status = CATS_JPEG_NOMEM;
        goto done;
      }
      memset(&bs, 0, sizeof bs);
      bs.p = p;
      bs.end = end;
      hs = d->mh;
      vs = d->mv;
      if ((hs != 1u && hs != 2u) || (vs != 1u && vs != 2u) ||
          (hs == 1u && vs != 1u) || (d->nc == 1u && (hs != 1u || vs != 1u)))goto done;
      bx = (d->w + 8u * hs - 1u) / (8u * hs);
      by = (d->h + 8u * vs - 1u) / (8u * vs);
      for (y = 0; y < by; y++)for (x = 0; x < bx; x++) {
          unsigned ix, iy;
          if (d->ri && idx && idx % d->ri == 0u) {
            if (!cats_jpg_restart(&bs, (int)(rst & 7u)))goto done;
            rst++;
            for (plane = 0; plane < d->nc; plane++)d->comp[plane].pred = 0;
          }
          for (plane = 0; plane < d->nc; plane++) {
            unsigned ci = (unsigned)d->scan_idx[plane], b, blocks_n = ci ? 1u : hs * vs;
            for (b = 0; b < blocks_n; b++)
              if (!cats_jpg12_block(&bs, d, &d->comp[ci], blocks[ci][b]))goto done;
          }
          for (iy = 0; iy < 8u * vs && y * 8u * vs + iy < d->h; iy++)
            for (ix = 0; ix < 8u * hs && x * 8u * hs + ix < d->w; ix++) {
              size_t pidx = ((size_t)(y * 8u * vs + iy) * d->w + x * 8u * hs + ix) * d->nc;
              unsigned yc = (iy / 8u) * hs + (ix / 8u), yi = (iy % 8u) * 8u+(ix % 8u);
              if (d->nc == 1)pixels[pidx] = blocks[0][0][yi];
              else {
                unsigned ci = (iy / vs) * 8u+(ix / hs);
                double yv = blocks[0][yc][yi], cb = (double)blocks[1][0][ci] - 2048.0;
                double cr = (double)blocks[2][0][ci] - 2048.0;
                if (ycbcr) {
                  pixels[pidx] = (uint16_t)yv;
                  pixels[pidx + 1] = (uint16_t)(cb + 2048.0);
                  pixels[pidx + 2] = (uint16_t)(cr + 2048.0);
                } else {
                  pixels[pidx] = cats_jpg12_clamp(yv + 1.402 * cr);
                  pixels[pidx + 1] = cats_jpg12_clamp(yv - .344136 * cb - .714136 * cr);
                  pixels[pidx + 2] = cats_jpg12_clamp(yv + 1.772 * cb);
                }
              }
            }
          idx++;
        }
      p = bs.p; /* entropy bits may end with a pad in the current byte */
      if ((size_t)(end - p) < 2u || p[0] != 255u || p[1] != 0xd9 || p + 2 != end)goto done;
      result->width = d->w;
      result->height = d->h;
      result->channels = d->nc;
      result->pixels = pixels;
      pixels = NULL;
      status = CATS_JPEG_OK;
      goto done;
    } else if (marker == 0xc0 || marker == 0xc2 || marker == 0xc3 ||
               (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4))goto done;
  }
done:
  free(pixels);
  free(d);
  return status;
}

static inline int cats_jpeg12_decode(const void *source, size_t bytes, cats_jpeg12_image *result)
{
  return cats_jpeg12__decode_impl(source, bytes, result, 0u);
}
static inline int cats_jpeg12_decode_ycbcr(const void *source, size_t bytes, cats_jpeg12_image *result)
{
  return cats_jpeg12__decode_impl(source, bytes, result, 1u);
}
static inline int cats_jpeg12_decode_gray(const void *source, size_t bytes, cats_jpeg12_image *result)
{
  cats_jpeg12_image image;
  int rc;
  if (!result)return CATS_JPEG_INVALID;
  memset(result, 0, sizeof *result);
  rc = cats_jpeg12_decode(source, bytes, &image);
  if (rc)return rc;
  if (image.channels != 1u) {
    cats_jpeg_free(image.pixels);
    return CATS_JPEG_UNSUPPORTED;
  }
  *result = image;
  return CATS_JPEG_OK;
}

#endif /* CATS_JPEG_IMPLEMENTED */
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

/* v1404: JPEG 2000 Part 1 (ITU-T T.800, 2015), reversible 5/3 and irreversible 9/7 DWT,
 * MQ arithmetic coding and EBCOT bitplanes. Original C99 implementation.
 * SPDX-License-Identifier: MPL-2.0. No external codec dependency.
 * Unsigned right-aligned u16, interleaved gray/GA/RGB/RGBA, one quality layer.
 * qstep_q8=0 selects 5/3; positive values select 9/7 scalar quantization
 * in units of 1/256 input sample. discard omits low bitplanes (0..16).
 */
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned width, height, channels, bits, levels, tile_size, discard, qstep_q8;
} cats_j2k_config;
typedef struct {
  size_t tiles, packets, codeblocks, coded_blocks, coding_passes, bytes;
} cats_j2k_stats;
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_j2k__buf;
static inline void cats_j2k__append(cats_j2k__buf *b, const void *p, size_t n)
{
  if (b->bad || !n)return;
  if (n > SIZE_MAX - b->n) {
    b->bad = 1;
    return;
  }
  if (b->n + n > b->cap) {
    size_t c = b->cap ? b->cap : 256;
    while (c < b->n + n) {
      if (c > SIZE_MAX / 2) {
        c = b->n + n;
        break;
      }
      c *= 2;
    }
    uint8_t *q = (uint8_t*)realloc(b->p, c);
    if (!q) {
      b->bad = 1;
      return;
    }
    b->p = q;
    b->cap = c;
  }
  memcpy(b->p + b->n, p, n);
  b->n += n;
}
static inline void cats_j2k__put(cats_j2k__buf*b, uint32_t v, unsigned n)
{
  uint8_t p[4];
  for (unsigned i = 0; i < n; i++)p[n - 1 - i] = (uint8_t)(v >> (8 * i));
  cats_j2k__append(b, p, n);
}
static inline void cats_j2k__patch(cats_j2k__buf*b, size_t off, uint32_t v)
{
  if (b->bad || off > b->n || b->n - off < 4) {
    b->bad = 1;
    return;
  }
  for (unsigned i = 0; i < 4; i++)b->p[off + i] = (uint8_t)(v >> (24 - 8 * i));
}
static inline unsigned cats_j2k__log2(unsigned v)
{
  unsigned n = 0;
  while (v >>= 1)n++;
  return n;
}
/* Annex C Table C.2: Qe, NMPS, NLPS, switch. */
static const struct {
  uint16_t q;
  uint8_t m, l, s;
} cats_j2k__prob[47] = {
  {0x5601, 1, 1, 1}, {0x3401, 2, 6, 0}, {0x1801, 3, 9, 0}, {0x0ac1, 4, 12, 0}, {0x0521, 5, 29, 0}, {0x0221, 38, 33, 0},
  {0x5601, 7, 6, 1}, {0x5401, 8, 14, 0}, {0x4801, 9, 14, 0}, {0x3801, 10, 14, 0}, {0x3001, 11, 17, 0}, {0x2401, 12, 18, 0}, {0x1c01, 13, 20, 0}, {0x1601, 29, 21, 0},
  {0x5601, 15, 14, 1}, {0x5401, 16, 14, 0}, {0x5101, 17, 15, 0}, {0x4801, 18, 16, 0}, {0x3801, 19, 17, 0}, {0x3401, 20, 18, 0}, {0x3001, 21, 19, 0}, {0x2801, 22, 19, 0}, {0x2401, 23, 20, 0}, {0x2201, 24, 21, 0}, {0x1c01, 25, 22, 0}, {0x1801, 26, 23, 0}, {0x1601, 27, 24, 0}, {0x1401, 28, 25, 0}, {0x1201, 29, 26, 0}, {0x1101, 30, 27, 0},
  {0x0ac1, 31, 28, 0}, {0x09c1, 32, 29, 0}, {0x08a1, 33, 30, 0}, {0x0521, 34, 31, 0}, {0x0441, 35, 32, 0}, {0x02a1, 36, 33, 0}, {0x0221, 37, 34, 0}, {0x0141, 38, 35, 0}, {0x0111, 39, 36, 0}, {0x0085, 40, 37, 0}, {0x0049, 41, 38, 0}, {0x0025, 42, 39, 0}, {0x0015, 43, 40, 0}, {0x0009, 44, 41, 0}, {0x0005, 45, 42, 0}, {0x0001, 45, 43, 0}, {0x5601, 46, 46, 0}
};
typedef struct {
  cats_j2k__buf b;
  uint32_t a, c;
  unsigned ct;
  uint8_t state[19], mps[19];
} cats_j2k__mq;
static inline void cats_j2k__mq_init(cats_j2k__mq *m)
{
  memset(m, 0, sizeof(*m));
  m->a = 0x8000;
  m->ct = 12;
  m->state[0] = 4;
  m->state[17] = 3;
  m->state[18] = 46;
  cats_j2k__put(&m->b, 0, 1);
}
/* The leading dummy byte allows carry propagation into the pending byte. */
static inline void cats_j2k__mq_byte(cats_j2k__mq*m)
{
  if (m->b.bad)return;
  uint8_t *last = m->b.p + m->b.n - 1;
  if (*last == 255) {
    cats_j2k__put(&m->b, m->c >> 20, 1);
    m->c &= 0xfffff;
    m->ct = 7;
  } else if (!(m->c & 0x8000000)) {
    cats_j2k__put(&m->b, m->c >> 19, 1);
    m->c &= 0x7ffff;
    m->ct = 8;
  } else {
    ++*last;
    if (*last == 255) {
      m->c &= 0x7ffffff;
      cats_j2k__put(&m->b, m->c >> 20, 1);
      m->c &= 0xfffff;
      m->ct = 7;
    } else {
      cats_j2k__put(&m->b, m->c >> 19, 1);
      m->c &= 0x7ffff;
      m->ct = 8;
    }
  }
}
static inline void cats_j2k__mq_bit(cats_j2k__mq*m, unsigned cx, unsigned bit)
{
  if (m->b.bad)return;
  unsigned i = m->state[cx], q = cats_j2k__prob[i].q;
  m->a -= q;
  if (bit == m->mps[cx]) {
    if (m->a & 0x8000) {
      m->c += q;
      return;
    }
    if (m->a < q)m->a = q;
    else m->c += q;
    m->state[cx] = cats_j2k__prob[i].m;
  } else {
    if (m->a < q)m->c += q;
    else m->a = q;
    m->mps[cx] ^= cats_j2k__prob[i].s;
    m->state[cx] = cats_j2k__prob[i].l;
  }
  do {
    m->a <<= 1;
    m->c <<= 1;
    if (!--m->ct) {
      cats_j2k__mq_byte(m);
      if (m->b.bad)return;
    }
  } while (!(m->a & 0x8000));
}
static inline void cats_j2k__mq_finish(cats_j2k__mq*m)
{
  if (m->b.bad)return;
  uint32_t lim = m->c + m->a;
  m->c |= 0xffff;
  if (m->c >= lim)m->c -= 0x8000;
  m->c <<= m->ct;
  cats_j2k__mq_byte(m);
  if (m->b.bad)return;
  m->c <<= m->ct;
  cats_j2k__mq_byte(m);
  if (m->b.bad)return;
  if (m->b.n > 1 && m->b.p[m->b.n - 1] == 255)m->b.n--;
  if (m->b.n > 1) {
    m->b.n--;
    memmove(m->b.p, m->b.p + 1, m->b.n);
  } else m->b.bad = 1;
}
/* Each cell has significance (bit0), sign (bit1), visited (bit2), refined
 * (bit3). A padded one-cell border is insignificant. */
static inline unsigned cats_j2k__ctx(const uint8_t *s, unsigned stride, unsigned orient)
{
  unsigned h = (s[-1] & 1) + (s[1] & 1), v = (s[-(int)stride] & 1) + (s[stride] & 1);
  unsigned d = (s[-(int)stride - 1] & 1) + (s[-(int)stride + 1] & 1) + (s[stride - 1] & 1) + (s[stride + 1] & 1);
  if (orient == 3) {
    unsigned hv = h + v;
    if (d >= 3)return 8;
    if (d == 2)return hv ? 7 : 6;
    if (d == 1)return hv >= 2 ? 5 : hv ? 4 : 3;
    return hv >= 2 ? 2 : hv;
  }
  if (orient == 1) {
    unsigned t = h;
    h = v;
    v = t;
  }
  if (h == 2)return 8;
  if (h == 1)return v ? 7 : d ? 6 : 5;
  return v == 2 ? 4 : v == 1 ? 3 : d >= 2 ? 2 : d;
}
static inline int cats_j2k__sgn(unsigned s)
{
  return (s & 1) ? ((s & 2) ? -1 : 1) : 0;
}
static inline int cats_j2k__clip_sign(int x)
{
  return (x > 0) - (x < 0);
}
static inline void cats_j2k__sign(cats_j2k__mq*m, uint8_t*s, unsigned stride, int val)
{
  int h = cats_j2k__clip_sign(cats_j2k__sgn(s[-1]) + cats_j2k__sgn(s[1]));
  int v = cats_j2k__clip_sign(cats_j2k__sgn(s[-(int)stride]) + cats_j2k__sgn(s[stride]));
  unsigned flip = (h < 0 || (!h && v < 0)), ctx;
  if (h < 0) {
    h = -h;
    v = -v;
  }
  ctx = h ? 12 + v : 9 + (v != 0);
  cats_j2k__mq_bit(m, ctx, (val < 0)^flip);
  *s |= 1 + (val < 0) * 2;
}
static inline unsigned cats_j2k__mag(int32_t x)
{
  return (unsigned)(x < 0 ? -x : x);
}
static inline void cats_j2k__sig(cats_j2k__mq*m, uint8_t*s, unsigned st, unsigned o, int32_t val, unsigned mask)
{
  unsigned bit = (cats_j2k__mag(val)&mask) != 0;
  cats_j2k__mq_bit(m, cats_j2k__ctx(s, st, o), bit);
  if (bit)cats_j2k__sign(m, s, st, val);
}
typedef struct {
  cats_j2k__buf data;
  unsigned planes, passes;
} cats_j2k__block;
static inline int cats_j2k__block_encode(cats_j2k__block*b, const int32_t*p, unsigned pitch, unsigned w, unsigned h, unsigned orient, unsigned discard)
{
  uint8_t state[66 * 66] = {0};
  unsigned st = w + 2, maximum = 0;
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
      unsigned v = cats_j2k__mag(p[(size_t)y * pitch + x]);
      if (v > maximum)maximum = v;
    }
  if (!maximum)return 0;
  b->planes = cats_j2k__log2(maximum) +1;
  if (b->planes <= discard) {
    b->planes = 0;
    return 0;
  }
  b->passes = 3 * (b->planes - discard) -2;
  cats_j2k__mq m;
  cats_j2k__mq_init(&m);
  for (int plane = (int)b->planes - 1; plane >= (int)discard; plane--) {
    unsigned mask = 1u << plane;
    if (plane != (int)b->planes - 1) {
      /* significance propagation, stripe scan */
      for (unsigned y0 = 0; y0 < h; y0 += 4)for (unsigned x = 0; x < w; x++)for (unsigned y = y0; y < h && y < y0 + 4; y++) {
            uint8_t*s = state + (y + 1) * st + x + 1;
            if (!(*s & 1) && cats_j2k__ctx(s, st, orient)) {
              cats_j2k__sig(&m, s, st, orient, p[(size_t)y * pitch + x], mask);
              *s |= 4;
            }
          }
      /* refinement for previously significant samples */
      for (unsigned y0 = 0; y0 < h; y0 += 4)for (unsigned x = 0; x < w; x++)for (unsigned y = y0; y < h && y < y0 + 4; y++) {
            uint8_t*s = state + (y + 1) * st + x + 1;
            if ((*s & 5) == 1) {
              unsigned cx = (*s & 8) ? 16 : 14 + (cats_j2k__ctx(s, st, orient) != 0);
              cats_j2k__mq_bit(&m, cx, (cats_j2k__mag(p[(size_t)y * pitch + x])&mask) != 0);
              *s |= 8;
            }
          }
    }
    /* cleanup, with a run symbol only for complete 4-row columns */
    for (unsigned y0 = 0; y0 < h; y0 += 4)for (unsigned x = 0; x < w; x++) {
        unsigned y = y0;
        int run = y0 + 4 <= h;
        if (run)for (unsigned k = 0; k < 4; k++) {
            uint8_t*s = state + (y0 + k + 1) * st + x + 1;
            if ((*s & 5) || cats_j2k__ctx(s, st, orient)) {
              run = 0;
              break;
            }
          }
        if (run) {
          unsigned k = 0;
          while (k < 4 && !(cats_j2k__mag(p[(size_t)(y0 + k) * pitch + x])&mask))k++;
          cats_j2k__mq_bit(&m, 17, k < 4);
          if (k == 4)continue;
          cats_j2k__mq_bit(&m, 18, k >> 1);
          cats_j2k__mq_bit(&m, 18, k & 1);
          y = y0 + k;
          cats_j2k__sign(&m, state + (y + 1)*st + x + 1, st, p[(size_t)y * pitch + x]);
          y++;
        }
        for (; y < h && y < y0 + 4; y++) {
          uint8_t*s = state + (y + 1) * st + x + 1;
          if (!(*s & 5))cats_j2k__sig(&m, s, st, orient, p[(size_t)y * pitch + x], mask);
          *s &= (uint8_t)~4u;
        }
      }
  }
  cats_j2k__mq_finish(&m);
  b->data = m.b;
  return m.b.bad ? -1 : 0;
}
/* Integer floor division; no implementation-defined negative shift. */
static inline int32_t cats_j2k__floor(int32_t x, unsigned s)
{
  int32_t d = (int32_t)(1u << s);
  return x >= 0 ? x / d : -1 - (-1 - x) / d;
}
static inline void cats_j2k__dwt1(int32_t*p, unsigned stride, unsigned n, int32_t*tmp)
{
  if (n < 2)return;
  unsigned lo = (n + 1) / 2, hi = n / 2;
  for (unsigned i = 0; i < hi; i++) {
    unsigned j = 2 * i + 1;
    int32_t l = p[(size_t)(j - 1) * stride], r = p[(size_t)(j + 1 < n ? j + 1 : j - 1) * stride];
    tmp[lo + i] = p[(size_t)j * stride] - cats_j2k__floor(l + r, 1);
  }
  for (unsigned i = 0; i < lo; i++) {
    int32_t l = tmp[lo + (i ? i - 1 : 0)], r = tmp[lo + (i < hi ? i : hi - 1)];
    tmp[i] = p[(size_t)2 * i * stride] + cats_j2k__floor(l + r + 2, 2);
  }
  for (unsigned i = 0; i < n; i++)p[(size_t)i * stride] = tmp[i];
}
static inline void cats_j2k__dwt(int32_t*p, unsigned w, unsigned h, unsigned levels, int32_t*tmp)
{
  unsigned xw = w, yh = h;
  for (unsigned l = 0; l < levels; l++) {
    for (unsigned x = 0; x < xw; x++)cats_j2k__dwt1(p + x, w, yh, tmp);
    for (unsigned y = 0; y < yh; y++)cats_j2k__dwt1(p + (size_t)y * w, 1, xw, tmp);
    xw = (xw + 1) / 2;
    yh = (yh + 1) / 2;
  }
}
/* Annex F.4.8.2, four lifting steps with symmetric boundaries. For
 * even-origin tiles, the first sample is a low-pass coefficient. */
static inline void cats_j2k__dwt97_1(double*p, unsigned stride, unsigned n, double*tmp)
{
  static const double lift[4] = {-1.586134342059924, -0.052980118572961, 0.882911075530934, 0.443506852043971};
  const double k = 1.230174104914001;
  if (n < 2)return;
  for (unsigned z = 0; z < 4; z++)for (unsigned i = (z & 1) ? 0 : 1; i < n; i += 2) {
      unsigned l = i ? i - 1 : 1, r = i + 1 < n ? i + 1 : i - 1;
      p[(size_t)i * stride] += lift[z] * (p[(size_t)l * stride] + p[(size_t)r * stride]);
    }
  unsigned lo = (n + 1) / 2;
  for (unsigned i = 0; i < n; i++)tmp[(i & 1) ? lo + i / 2 : i / 2] = p[(size_t)i * stride] * ((i & 1) ? k : 1.0 / k);
  for (unsigned i = 0; i < n; i++)p[(size_t)i * stride] = tmp[i];
}
static inline void cats_j2k__dwt97(double*p, unsigned w, unsigned h, unsigned levels, double*tmp)
{
  unsigned xw = w, yh = h;
  for (unsigned l = 0; l < levels; l++) {
    for (unsigned x = 0; x < xw; x++)cats_j2k__dwt97_1(p + x, w, yh, tmp);
    for (unsigned y = 0; y < yh; y++)cats_j2k__dwt97_1(p + (size_t)y * w, 1, xw, tmp);
    xw = (xw + 1) / 2;
    yh = (yh + 1) / 2;
  }
}
/* Q8 step in source sample units, converted to the normative 11-bit
 * mantissa. Quantization uses the exactly represented step, not the
 * potentially unrepresentable requested value. */
static inline unsigned cats_j2k__qm(unsigned q)
{
  unsigned l = cats_j2k__log2(q), base = 1u << l;
  return (unsigned)(((uint64_t)(q - base) * 2048) / base);
}
static inline unsigned cats_j2k__qe(const cats_j2k_config*c)
{
  return c->bits + 8 - cats_j2k__log2(c->qstep_q8);
}
static inline double cats_j2k__qstep(unsigned q)
{
  return ((double)(1u << cats_j2k__log2(q)) / 256.0) * (1.0 + cats_j2k__qm(q) / 2048.0);
}
/* Packet header bit writer (MSB first, seven bits after 0xff). */
typedef struct {
  cats_j2k__buf*b;
  unsigned acc, left;
} cats_j2k__ph;
static inline void cats_j2k__ph_bit(cats_j2k__ph*p, unsigned v)
{
  p->acc = (p->acc << 1) | (v & 1);
  if (!--p->left) {
    cats_j2k__put(p->b, p->acc, 1);
    p->left = p->acc == 255 ? 7 : 8;
    p->acc = 0;
  }
}
static inline void cats_j2k__ph_bits(cats_j2k__ph*p, unsigned v, unsigned n)
{
  while (n)cats_j2k__ph_bit(p, v >> (--n));
}
static inline void cats_j2k__ph_end(cats_j2k__ph*p)
{
  if (p->left != 8)cats_j2k__put(p->b, p->acc << p->left, 1);
}
/* Tile <=1024; a subband has at most 16x16 blocks. Tag trees store
 * minimum leaf value, and shared lower bound already signalled. */
typedef struct {
  unsigned w[5], h[5], off[5], levels;
  uint8_t val[341], low[341], known[341];
} cats_j2k__tree;
static inline void cats_j2k__tree_init(cats_j2k__tree*t, unsigned w, unsigned h, const uint8_t*v)
{
  memset(t, 0, sizeof(*t));
  t->w[0] = w;
  t->h[0] = h;
  t->levels = 1;
  memcpy(t->val, v, w * h);
  while (w > 1 || h > 1) {
    unsigned k = t->levels++, nw = (w + 1) / 2, nh = (h + 1) / 2, off = t->off[k - 1] + w * h;
    t->off[k] = off;
    t->w[k] = nw;
    t->h[k] = nh;
    memset(t->val + off, 255, nw * nh);
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
        uint8_t a = t->val[t->off[k - 1] + y * w + x],*b = t->val + off + (y / 2) * nw + x / 2;
        if (a < *b) * b = a;
      }
    w = nw;
    h = nh;
  }
}
static inline void cats_j2k__tree_emit(cats_j2k__tree*t, cats_j2k__ph*p, unsigned x, unsigned y, unsigned lim)
{
  unsigned low = 0;
  for (unsigned k = t->levels; k-->0;) {
    unsigned i = t->off[k] + (y >> k) * t->w[k] + (x >> k);
    if (low < t->low[i])low = t->low[i];
    while (low < lim) {
      if (low >= t->val[i]) {
        if (!t->known[i]) {
          cats_j2k__ph_bit(p, 1);
          t->known[i] = 1;
        }
        break;
      }
      cats_j2k__ph_bit(p, 0);
      low++;
    }
    t->low[i] = (uint8_t)low;
  }
}
static inline void cats_j2k__passes(cats_j2k__ph*p, unsigned n)
{
  if (n == 1)cats_j2k__ph_bit(p, 0);
  else if (n == 2)cats_j2k__ph_bits(p, 2, 2);
  else if (n <= 5)cats_j2k__ph_bits(p, 12 + n - 3, 4);
  else if (n <= 36)cats_j2k__ph_bits(p, 0x1e0+n - 6, 9);
  else cats_j2k__ph_bits(p, 0xff80+n - 37, 16);
}
/* One packet per component and resolution in each tile (one layer, LRCP,
 * default single precinct). A band owns all its 64x64 codeblocks. */
typedef struct {
  unsigned w, h, x, y, orient, mb, bw, bh;
  cats_j2k__block*blocks;
} cats_j2k__band;
static inline int cats_j2k__packet(cats_j2k__buf*out, const int32_t*plane, unsigned pitch, cats_j2k__band*band, unsigned nb, unsigned discard, cats_j2k_stats*stats)
{
  cats_j2k__ph ph = {out, 0, 8};
  int rc = -1, any = 0;
  for (unsigned j = 0; j < nb; j++) {
    cats_j2k__band*a = band + j;
    a->bw = (a->w + 63) / 64;
    a->bh = (a->h + 63) / 64;
    if (!a->bw || !a->bh)continue;
    a->blocks = (cats_j2k__block*)calloc((size_t)a->bw * a->bh, sizeof(*a->blocks));
    if (!a->blocks)goto end;
    for (unsigned y = 0; y < a->bh; y++)for (unsigned x = 0; x < a->bw; x++) {
        cats_j2k__block*b = a->blocks + y * a->bw + x;
        unsigned w = a->w - 64 * x, h = a->h - 64 * y;
        if (w > 64)w = 64;
        if (h > 64)h = 64;
        if (cats_j2k__block_encode(b, plane + (size_t)(a->y + 64 * y) * pitch + a->x + 64 * x, pitch, w, h, a->orient, discard) || b->planes > a->mb)goto end;
        stats->codeblocks++;
        if (b->planes) {
          any = 1;
          stats->coded_blocks++;
          stats->coding_passes += b->passes;
        }
      }
  }
  cats_j2k__ph_bit(&ph, (unsigned)any);
  stats->packets++;
  if (any)for (unsigned j = 0; j < nb; j++) {
      cats_j2k__band*a = band + j;
      unsigned n = a->bw * a->bh;
      if (!n)continue;
      uint8_t inc[256], zero[256];
      cats_j2k__tree it, zt;
      for (unsigned k = 0; k < n; k++) {
        cats_j2k__block*b = a->blocks + k;
        inc[k] = b->planes ? 0 : 1;
        zero[k] = (uint8_t)(a->mb - b->planes);
      }
      cats_j2k__tree_init(&it, a->bw, a->bh, inc);
      cats_j2k__tree_init(&zt, a->bw, a->bh, zero);
      for (unsigned y = 0; y < a->bh; y++)for (unsigned x = 0; x < a->bw; x++) {
          unsigned k = y * a->bw + x;
          cats_j2k__block*b = a->blocks + k;
          cats_j2k__tree_emit(&it, &ph, x, y, 1);
          if (!b->planes)continue;
          cats_j2k__tree_emit(&zt, &ph, x, y, zero[k] + 1);
          cats_j2k__passes(&ph, b->passes);
          if (!b->data.n || b->data.n > UINT32_MAX)goto end;
          unsigned lenbits = 3 + cats_j2k__log2(b->passes), need = cats_j2k__log2((unsigned)b->data.n) +1;
          while (lenbits < need) {
            cats_j2k__ph_bit(&ph, 1);
            lenbits++;
          }
          cats_j2k__ph_bit(&ph, 0);
          cats_j2k__ph_bits(&ph, (unsigned)b->data.n, lenbits);
        }
    }
  cats_j2k__ph_end(&ph);
  if (any)for (unsigned j = 0; j < nb; j++) {
      cats_j2k__band*a = band + j;
      for (unsigned k = 0; k < a->bw * a->bh; k++)cats_j2k__append(out, a->blocks[k].data.p, a->blocks[k].data.n);
    }
  rc = out->bad ? -1 : 0;
end: for (unsigned j = 0; j < nb; j++) {
    cats_j2k__band*a = band + j;
    if (a->blocks) {
      for (unsigned k = 0; k < a->bw * a->bh; k++)free(a->blocks[k].data.p);
      free(a->blocks);
      a->blocks = NULL;
    }
  }
  return rc;
}
static inline size_t cats_j2k_image_samples(const cats_j2k_config*c)
{
  if (!c || !c->width || !c->height || c->width > 16384 || c->height > 16384 || (c->channels < 1 || c->channels > 4) || c->bits < 1||c->bits>16||c->levels>5||c->discard>16||c->qstep_q8>(1u<<(c->bits+8))||c->tile_size<64 || c->tile_size > 1024 || (c->tile_size & (c->tile_size - 1)))return 0;
  if ((uint64_t)((c->width + c->tile_size - 1) / c->tile_size) * ((c->height + c->tile_size - 1) / c->tile_size) > 65535)return 0;
  if ((size_t)c->width > SIZE_MAX / c->height / c->channels / sizeof(uint16_t))return 0;
  return (size_t)c->width * c->height * c->channels;
}
static inline int cats_j2k__tile(cats_j2k__buf*out, const uint16_t*src, const cats_j2k_config*c, unsigned tx, unsigned ty, unsigned ti, cats_j2k_stats*stats)
{
  unsigned w = c->width - tx, h = c->height - ty, depth = c->bits, levels = c->levels;
  if (w > c->tile_size)w = c->tile_size;
  if (h > c->tile_size)h = c->tile_size;
  size_t n = (size_t)w * h, off = out->n;
  int32_t*planes = (int32_t*)malloc(n * c->channels * sizeof(*planes));
  int32_t*tmp = (int32_t*)malloc(c->tile_size * sizeof(*tmp));
  int rc = -1;
  double *fp = NULL,*ft = NULL;
  int32_t bias = (int32_t)(1u << (depth - 1));
  if (!planes || !tmp)goto end;
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
      const uint16_t*p = src + ((size_t)(ty + y) * c->width + tx + x) * c->channels;
      size_t i = (size_t)y * w + x;
      if (c->channels <= 2) {
        planes[i] = (int32_t)p[0] - bias;
        if (c->channels == 2)planes[n + i] = (int32_t)p[1] - bias;
      } else {
        int32_t r = p[0], g = p[1], b = p[2];
        planes[i] = (r + 2 * g + b) / 4 - bias;
        planes[n + i] = b - g;
        planes[2 * n + i] = r - g;
        if (c->channels == 4)planes[3 * n + i] = (int32_t)p[3] - bias;
      }
    }
  if (c->qstep_q8) {
    fp = (double*)malloc(n * c->channels * sizeof(*fp));
    ft = (double*)malloc(c->tile_size * sizeof(*ft));
    if (!fp || !ft)goto end;
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
        const uint16_t*p = src + ((size_t)(ty + y) * c->width + tx + x) * c->channels;
        size_t i = (size_t)y * w + x;
        if (c->channels <= 2) {
          fp[i] = (double)p[0] - bias;
          if (c->channels == 2)fp[n + i] = (double)p[1] - bias;
        } else {
          double r = (double)p[0] - bias, g = (double)p[1] - bias, b = (double)p[2] - bias;
          fp[i] = 0.299 * r + 0.587 * g + 0.114 * b;
          fp[n + i] = -0.16875 * r - 0.33126 * g + 0.5 * b;
          fp[2 * n + i] = 0.5 * r - 0.41869 * g - 0.08131 * b;
          if (c->channels == 4)fp[3 * n + i] = (double)p[3] - bias;
        }
      }
    double step = cats_j2k__qstep(c->qstep_q8);
    for (unsigned k = 0; k < c->channels; k++) {
      cats_j2k__dwt97(fp + k * n, w, h, levels, ft);
      for (size_t i = 0; i < n; i++) {
        double v = fp[k * n + i] / step;
        if (!(v >= -2147483647.0 && v <= 2147483647.0))goto end;
        planes[k * n + i] = (int32_t)v;
      }
    }
  } else for (unsigned k = 0; k < c->channels; k++)cats_j2k__dwt(planes + k * n, w, h, levels, tmp);
  cats_j2k__put(out, 0xff90, 2);
  cats_j2k__put(out, 10, 2);
  cats_j2k__put(out, ti, 2);
  cats_j2k__put(out, 0, 4);
  cats_j2k__put(out, 0, 1);
  cats_j2k__put(out, 1, 1);
  cats_j2k__put(out, 0xff93, 2);
  unsigned ws[6], hs[6];
  ws[0] = w;
  hs[0] = h;
  for (unsigned l = 1; l <= levels; l++) {
    ws[l] = (ws[l - 1] + 1) / 2;
    hs[l] = (hs[l - 1] + 1) / 2;
  }
  /* QCD + per-chroma QCC, four guard bits for bounded 5/3 coefficient growth. */
  for (unsigned res = 0; res <= levels; res++)for (unsigned k = 0; k < c->channels; k++) {
      unsigned d = levels - res, mb = (c->qstep_q8 ? cats_j2k__qe(c) : depth + (c->channels >= 3 && k > 0 && k < 3)) + 3;
      cats_j2k__band b[3];
      memset(b, 0, sizeof(b));
      unsigned nb = res ? 3 : 1;
      if (!res) {
        b[0].w = ws[d];
        b[0].h = hs[d];
        b[0].mb = mb;
      } else {
        unsigned lw = ws[d + 1], lh = hs[d + 1], hw = ws[d] - lw, hh = hs[d] - lh;
        b[0].x = lw;
        b[0].w = hw;
        b[0].h = lh;
        b[0].orient = 1;
        b[0].mb = mb + 1;
        b[1].y = lh;
        b[1].w = lw;
        b[1].h = hh;
        b[1].orient = 2;
        b[1].mb = mb + 1;
        b[2].x = lw;
        b[2].y = lh;
        b[2].w = hw;
        b[2].h = hh;
        b[2].orient = 3;
        b[2].mb = mb + 2;
      }
      if (cats_j2k__packet(out, planes + k * n, w, b, nb, c->discard, stats))goto end;
    }
  if (out->bad || out->n - off > UINT32_MAX)goto end;
  cats_j2k__patch(out, off + 6, (uint32_t)(out->n - off));
  stats->tiles++;
  rc = 0;
end: free(planes);
  free(tmp);
  free(fp);
  free(ft);
  return rc;
}
static inline void cats_j2k__quant(cats_j2k__buf*b, const cats_j2k_config*c, unsigned comp)
{
  cats_j2k__put(b, comp ? 0xff5d : 0xff5c, 2);
  if (c->qstep_q8) {
    unsigned d = cats_j2k__qe(c), m = cats_j2k__qm(c->qstep_q8);
    cats_j2k__put(b, 5 + 6 * c->levels + (comp != 0), 2);
    if (comp)cats_j2k__put(b, comp, 1);
    cats_j2k__put(b, 0x82, 1);
    cats_j2k__put(b, (d << 11) | m, 2);
    for (unsigned l = 0; l < c->levels; l++) {
      cats_j2k__put(b, ((d + 1) << 11) | m, 2);
      cats_j2k__put(b, ((d + 1) << 11) | m, 2);
      cats_j2k__put(b, ((d + 2) << 11) | m, 2);
    }
  } else {
    cats_j2k__put(b, 4 + 3 * c->levels + (comp != 0), 2);
    if (comp)cats_j2k__put(b, comp, 1);
    cats_j2k__put(b, 0x80, 1);
    unsigned d = c->bits + (comp != 0);
    cats_j2k__put(b, d << 3, 1);
    for (unsigned l = 0; l < c->levels; l++) {
      cats_j2k__put(b, (d + 1) << 3, 1);
      cats_j2k__put(b, (d + 1) << 3, 1);
      cats_j2k__put(b, (d + 2) << 3, 1);
    }
  }
}
/* Returns malloc-owned codestream; output and stats unchanged on error. */
static inline int cats_j2k_encode(const uint16_t*src, size_t samples, const cats_j2k_config*c, uint8_t**output, size_t*bytes, cats_j2k_stats*stats)
{
  size_t n = cats_j2k_image_samples(c);
  if (!n || n != samples || !src || !output || !bytes)return -1;
  unsigned max = (1u << c->bits) -1;
  for (size_t i = 0; i < n; i++)if (src[i] > max)return -1;
  cats_j2k__buf b = {NULL, 0, 0, 0};
  cats_j2k_stats st = {0, 0, 0, 0, 0, 0};
  cats_j2k__put(&b, 0xff4f, 2);
  cats_j2k__put(&b, 0xff51, 2);
  cats_j2k__put(&b, 38 + 3 * c->channels, 2);
  cats_j2k__put(&b, 0, 2);
  cats_j2k__put(&b, c->width, 4);
  cats_j2k__put(&b, c->height, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, c->tile_size, 4);
  cats_j2k__put(&b, c->tile_size, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, c->channels, 2);
  for (unsigned k = 0; k < c->channels; k++) {
    cats_j2k__put(&b, c->bits - 1, 1);
    cats_j2k__put(&b, 1, 1);
    cats_j2k__put(&b, 1, 1);
  }
  cats_j2k__put(&b, 0xff52, 2);
  cats_j2k__put(&b, 12, 2);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 1, 2);
  cats_j2k__put(&b, c->channels >= 3, 1);
  cats_j2k__put(&b, c->levels, 1);
  cats_j2k__put(&b, 4, 1);
  cats_j2k__put(&b, 4, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, c->qstep_q8 ? 0 : 1, 1);
  cats_j2k__quant(&b, c, 0);
  if (!c->qstep_q8 && c->channels >= 3)for (unsigned k = 1; k < 3; k++)cats_j2k__quant(&b, c, k);
  unsigned ti = 0;
  for (unsigned y = 0; y < c->height; y += c->tile_size)for (unsigned x = 0; x < c->width; x += c->tile_size)if (cats_j2k__tile(&b, src, c, x, y, ti++, &st)) {
        free(b.p);
        return -2;
      }
  cats_j2k__put(&b, 0xffd9, 2);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.bytes = b.n;
  *output = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  return 0;
}
/* JP2 signature, File Type, JP2 Header (IHDR, enumerated color), Codestream. */
static inline int cats_j2k_encode_jp2(const uint16_t*src, size_t samples, const cats_j2k_config*c, uint8_t**output, size_t*bytes, cats_j2k_stats*stats)
{
  uint8_t *data = NULL;
  size_t n = 0;
  cats_j2k_stats st;
  cats_j2k__buf b = {NULL, 0, 0, 0};
  if (!output || !bytes)return -1;
  int rc = cats_j2k_encode(src, samples, c, &data, &n, &st);
  if (rc)return rc;
  if (n > UINT32_MAX - 8) {
    free(data);
    return -2;
  }
  cats_j2k__put(&b, 12, 4);
  cats_j2k__put(&b, 0x6a502020, 4);
  cats_j2k__put(&b, 0x0d0a870a, 4);
  cats_j2k__put(&b, 20, 4);
  cats_j2k__put(&b, 0x66747970, 4);
  cats_j2k__put(&b, 0x6a703220, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, 0x6a703220, 4);
  unsigned alpha = (c->channels == 2 || c->channels == 4);
  cats_j2k__put(&b, 45 + (alpha ? 10 + 6 * c->channels : 0), 4);
  cats_j2k__put(&b, 0x6a703268, 4);
  cats_j2k__put(&b, 22, 4);
  cats_j2k__put(&b, 0x69686472, 4);
  cats_j2k__put(&b, c->height, 4);
  cats_j2k__put(&b, c->width, 4);
  cats_j2k__put(&b, c->channels, 2);
  cats_j2k__put(&b, c->bits - 1, 1);
  cats_j2k__put(&b, 7, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 15, 4);
  cats_j2k__put(&b, 0x636f6c72, 4);
  cats_j2k__put(&b, 1, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, c->channels <= 2 ? 17 : 16, 4);
  if (alpha) {
    cats_j2k__put(&b, 10 + 6 * c->channels, 4);
    cats_j2k__put(&b, 0x63646566, 4);
    cats_j2k__put(&b, c->channels, 2);
    for (unsigned k = 0; k < c->channels; k++) {
      cats_j2k__put(&b, k, 2);
      cats_j2k__put(&b, k == c->channels - 1, 2);
      cats_j2k__put(&b, k == c->channels - 1 ? 0 : k + 1, 2);
    }
  }
  cats_j2k__put(&b, (uint32_t)n + 8, 4);
  cats_j2k__put(&b, 0x6a703263, 4);
  cats_j2k__append(&b, data, n);
  free(data);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.bytes = b.n;
  *output = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  return 0;
}
/* Choose the smallest global bit-plane cutoff that fits the complete file.
 * Returns -3 if even cutoff 16 cannot fit. No output/stat mutation on failure.
 * This is a bounded quality search, not a target-size optimal PCRD allocator. */
static inline int cats_j2k_encode_budget(const uint16_t*src, size_t samples, const cats_j2k_config*c, int jp2, size_t budget, uint8_t**output, size_t*bytes, unsigned*discard, cats_j2k_stats*stats)
{
  if (!cats_j2k_image_samples(c) || samples != cats_j2k_image_samples(c) || !src || !output || !bytes || !budget || (jp2 != 0 && jp2 != 1))return -1;
  cats_j2k_config q = *c;
  for (unsigned d = q.discard; d <= 16; d++) {
    uint8_t*p = NULL;
    size_t n = 0;
    cats_j2k_stats st;
    q.discard = d;
    int rc = jp2 ? cats_j2k_encode_jp2(src, samples, &q, &p, &n, &st) : cats_j2k_encode(src, samples, &q, &p, &n, &st);
    if (rc)return rc;
    if (n <= budget) {
      *output = p;
      *bytes = n;
      if (discard) * discard = d;
      if (stats) * stats = st;
      return 0;
    }
    free(p);
  }
  return -3;
}
#ifdef __cplusplus
}
#endif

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

/* ==== cats common API (end) ==== */
