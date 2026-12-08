/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for pnm; source includes preserved.
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_pnm_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_pnm_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_pnm_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_pnm_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: PPM (P6) 8-bit output, alpha is dropped.
 */
#ifndef CATS_PNM_SINGLE_DISTRIBUTION_V961
#define CATS_PNM_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_pnm.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats_pnm.h: standalone C99 binary PGM (P5) / PPM (P6) codec.
 * 8-bit or 16-bit samples (16-bit big-endian Netpbm order); no allocator,
 * dependency, external image SDK, or global state. P4 PBM handled by dedicated cats_pnm_pbm_* APIs; not PAM/PFM.
 */
#ifndef CATS_PNM_H
#define CATS_PNM_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct cats_pnm_info {
  unsigned width, height, channels, depth;
  size_t bytes;
} cats_pnm_info;
typedef int (*cats_pnm_sink)(void *, const uint8_t *, size_t);
static inline int cats_pnm_encode(
  const uint8_t *pixels, size_t capacity, size_t stride, unsigned width,
  unsigned height, unsigned channels, unsigned depth, cats_pnm_sink sink, void *user,
  size_t *written)
{
  char header[80];
  int header_n;
  size_t row_bytes, y, total = 0u;
  if (written) * written = 0u;
  if (!pixels || !sink || !written || !width || !height ||
      (channels != 1u && channels != 3u) || (depth != 8u && depth != 16u) ||
      width > 65535u || height > 65535u ||
      width > SIZE_MAX / channels / (depth / 8u))return -1;
  row_bytes = (size_t)width * channels * (depth / 8u);
  if (stride < row_bytes || stride > (SIZE_MAX - row_bytes) / (height - 1u ? height - 1u : 1u) ||
      capacity < (size_t)(height - 1u) * stride + row_bytes)return -1;
  if (row_bytes > SIZE_MAX / (size_t)height)return -1;
  header_n = snprintf(header, sizeof(header), "P%c\n%u %u\n%u\n",
                      channels == 1u ? '5' : '6', width, height, depth == 8u ? 255u : 65535u);
  if (header_n <= 0 || (size_t)header_n >= sizeof(header) ||
      (size_t)header_n > SIZE_MAX - (size_t)height * row_bytes)return -1;
  if (sink(user, (const uint8_t *)header, (size_t)header_n))return -3;
  total = (size_t)header_n;
  for (y = 0u; y < height; y++) {
    if (sink(user, pixels + y * stride, row_bytes))return -3;
    total += row_bytes;
  }
  *written = total;
  return 0;
}
static inline int cats_pnm__number(const uint8_t*s, size_t n, size_t*pos,
                                   unsigned *result)
{
  unsigned x = 0u, digits = 0u;
  for (;;) {
    if (*pos >= n)return -1;
    if (s[*pos] == '#') {
      while (*pos < n && s[*pos] != '\n' && s[*pos] != '\r')(*pos)++;
      continue;
    }
    if (s[*pos] == ' ' || s[*pos] == '\t' || s[*pos] == '\n' || s[*pos] == '\r') {
      (*pos)++;
      continue;
    }
    break;
  }
  while (*pos < n && s[*pos] >= '0' && s[*pos] <= '9') {
    unsigned d = s[(*pos)++] - '0';
    if (x > (UINT32_MAX - d) / 10u)return -1;
    x = x * 10u+d;
    digits++;
  }
  if (!digits)return -1;
  *result = x;
  return 0;
}
static inline int cats_pnm_decode(const uint8_t *data, size_t data_size,
                                  uint8_t *pixels, size_t capacity, cats_pnm_info *info)
{
  size_t p = 2u, need;
  unsigned w, h, maxv, ch, depth;
  if (!data || !info || data_size < 11u || data[0] != 'P' ||
      (data[1] != '5' && data[1] != '6'))return -1;
  ch = data[1] == '5' ? 1u : 3u;
  if (cats_pnm__number(data, data_size, &p, &w) ||
      cats_pnm__number(data, data_size, &p, &h) ||
      cats_pnm__number(data, data_size, &p, &maxv) ||
      !w || !h || w > 65535u || h > 65535u ||
      (maxv != 255u && maxv != 65535u) || p >= data_size)return -1;
  depth = maxv == 255u ? 8u : 16u;
  /* Netpbm header ends at exactly one whitespace separator (or CRLF).
   * Do not skip additional whitespaces: pixel data may begin with 0x20. */
  if (data[p] != ' ' && data[p] != '\n' && data[p] != '\r' && data[p] != '\t')return -1;
  if (data[p++] == '\r' && p < data_size && data[p] == '\n')p++;
  if ((size_t)w > SIZE_MAX / ch / (depth / 8u) ||
      (size_t)h > SIZE_MAX / ((size_t)w * ch * (depth / 8u)))return -1;
  need = (size_t)w * h * ch * (depth / 8u);
  if (need != data_size - p)return -1;
  if (pixels) {
    if (capacity < need)return -2;
    if ((uintptr_t)pixels <= (uintptr_t)data) {
      if ((uintptr_t)data - (uintptr_t)pixels < need)return -1;
    } else if ((uintptr_t)pixels - (uintptr_t)data < data_size)return -1;
    memcpy(pixels, data + p, need);
  }
  info->width = w;
  info->height = h;
  info->channels = ch;
  info->depth = depth;
  info->bytes = need;
  return 0;
}
/* v947: packed binary PBM (P4), standard 1=black bit order (MSB first).
 * Input/output pixels are unpacked bytes 0 or 1, not RGB/luminance values.
 * Source is fully validated before publishing any bytes. */
static inline int cats_pnm_pbm_encode(const uint8_t*pixels, size_t capacity,
                                      size_t stride, unsigned width, unsigned height, cats_pnm_sink sink, void*user,
                                      size_t*written)
{
  char header[64];
  uint8_t row[8192];
  size_t row_n, y, x, total = 0u;
  int hn;
  if (written) * written = 0u;
  if (!written || !pixels || !sink || !width || !height || width > 65535u || height > 65535u ||
      stride < width || stride > (SIZE_MAX - width) / (height - 1u ? height - 1u : 1u) ||
      capacity < (size_t)(height - 1u) * stride + width)return -1;
  row_n = (width + 7u) / 8u;
  for (y = 0u; y < height; y++)for (x = 0u; x < width; x++)
      if (pixels[y * stride + x] > 1u)return -1;
  hn = snprintf(header, sizeof(header), "P4\n%u %u\n", width, height);
  if (hn <= 0 || (size_t)hn >= sizeof(header) || row_n > SIZE_MAX / height ||
      row_n * height > SIZE_MAX - (size_t)hn)return -1;
  if (sink(user, (const uint8_t *)header, (size_t)hn))return -3;
  total = (size_t)hn;
  for (y = 0u; y < height; y++) {
    memset(row, 0, row_n);
    for (x = 0u; x < width; x++)
      row[x >> 3u] |= (uint8_t)(pixels[y * stride + x] << (7u-(x & 7u)));
    if (sink(user, row, row_n))return -3;
    total += row_n;
  }
  *written = total;
  return 0;
}
static inline int cats_pnm_pbm_decode(const uint8_t*data, size_t bytes,
                                      uint8_t*pixels, size_t capacity, cats_pnm_info*info)
{
  size_t pos = 2u, row_n, need, x, y;
  unsigned w, h;
  if (!data || !info || bytes < 8u || data[0] != 'P' || data[1] != '4' ||
      cats_pnm__number(data, bytes, &pos, &w) ||
      cats_pnm__number(data, bytes, &pos, &h) || !w || !h ||
      w > 65535u || h > 65535u || pos >= bytes)return -1;
  if (data[pos] != ' ' && data[pos] != '\t' && data[pos] != '\n' && data[pos] != '\r')return -1;
  if (data[pos++] == '\r' && pos < bytes && data[pos] == '\n')pos++;
  row_n = ((size_t)w + 7u) / 8u;
  if (row_n > SIZE_MAX / h || row_n * h != bytes - pos || w > SIZE_MAX / h)return -1;
  need = (size_t)w * h;
  if (pixels) {
    if (capacity < need)return -2;
    /* Reject in-place and overlapping inputs before writing. */
    if ((uintptr_t)pixels <= (uintptr_t)data) {
      if ((uintptr_t)data - (uintptr_t)pixels < need)return -1;
    } else if ((uintptr_t)pixels - (uintptr_t)data < bytes)return -1;
    for (y = 0u; y < h; y++)for (x = 0u; x < w; x++)
        pixels[(size_t)y * w + x] = (uint8_t)((data[pos + y * row_n + (x >> 3u)] >>
                                               (7u-(x & 7u))) & 1u);
  }
  info->width = w;
  info->height = h;
  info->channels = 1u;
  info->depth = 1u;
  info->bytes = need;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif


#endif /* CATS_PNM_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_PNM_API_V1
#define CATS_PNM_API_V1

static inline int cats_pnm_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_pnm_info pi;
  uint8_t *px;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 3 || src[0] != 'P' || src[1] < '1' || src[1] > '6') {
    return CATS_ERR_FORMAT;
  }
  memset(&pi, 0, sizeof pi);
  cats_pnm_decode(src, n, NULL, 0, &pi);
  if (!pi.width || !pi.height || !pi.channels || pi.depth > 8) {
    return CATS_ERR_DECODE;
  }
  px = (uint8_t *)malloc(pi.bytes ? pi.bytes : 1);
  if (!px) {
    return CATS_ERR_NOMEM;
  }
  if (cats_pnm_decode(src, n, px, pi.bytes, &pi)) {
    free(px);
    return CATS_ERR_DECODE;
  }
  rc = cats__image_alloc(out, pi.width, pi.height);
  if (!rc) {
    cats__expand_rgba(out, px, pi.channels);
  }
  free(px);
  return rc;
}
static inline int cats_pnm_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats__buf bf;
  uint8_t *px;
  size_t wn = 0;
  int rc;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  memset(&bf, 0, sizeof bf);
  px = cats__pack_rgb(in);
  if (!px) {
    return CATS_ERR_NOMEM;
  }
  rc = cats_pnm_encode(px, (size_t)in->width * in->height * 3, (size_t)in->width * 3,
                       in->width, in->height, 3, 8, cats__buf_sink, &bf, &wn);
  free(px);
  if (rc) {
    free(bf.b);
    return CATS_ERR_ENCODE;
  }
  *out = bf.b;
  *out_n = bf.n;
  return CATS_OK;
}
#endif /* CATS_PNM_API_V1 */

/* ==== cats common API (end) ==== */
