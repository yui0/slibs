/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_qoi.h — SDK-free QOI (Quite OK Image) RGB/RGBA encoder and decoder.
 * One self-contained C99 header, no dependencies beyond stdint/stddef/string.
 * Normative QOI v1 pixel opcodes; strict end marker, overrun/trailing rejection.
 * Both encode and decode preflight before touching output memory.
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_qoi_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_qoi_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_qoi_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_qoi_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossless.
 */
#ifndef CATS_QOI_H
#define CATS_QOI_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct cats_qoi_info {
  uint32_t width, height;
  unsigned channels, colorspace;
} cats_qoi_info;
typedef struct cats_qoi_px {
  uint8_t r, g, b, a;
} cats_qoi_px;
static inline unsigned cats_qoi_hash(cats_qoi_px p)
{
  return (unsigned)((p.r * 3u+p.g * 5u+p.b * 7u+p.a * 11u) & 63u);
}
static inline int cats_qoi_equal(cats_qoi_px a, cats_qoi_px b)
{
  return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}
static inline void cats_qoi_be32(uint8_t *p, uint32_t x)
{
  p[0] = (uint8_t)(x >> 24);
  p[1] = (uint8_t)(x >> 16);
  p[2] = (uint8_t)(x >> 8);
  p[3] = (uint8_t)x;
}
static inline uint32_t cats_qoi_read32(const uint8_t *p)
{
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}
static inline int cats_qoi_enc_pass(const uint8_t *src, unsigned w, unsigned h,
                                    unsigned ch, unsigned colorspace, size_t stride, uint8_t *dst, size_t *size)
{
  cats_qoi_px idx[64] = {{0, 0, 0, 0}}, prev = {0, 0, 0, 255};
  size_t pos = 14u;
  uint64_t count = (uint64_t)w * h, j = 0u;
  unsigned run = 0u, x, y;
  if (dst) {
    memcpy(dst, "qoif", 4u);
    cats_qoi_be32(dst + 4u, w);
    cats_qoi_be32(dst + 8u, h);
    dst[12] = (uint8_t)ch;
    dst[13] = (uint8_t)colorspace;
  }
  for (y = 0; y < h; y++)for (x = 0; x < w; x++, j++) {
      const uint8_t *p = src + (size_t)y * stride + (size_t)x * ch;
      cats_qoi_px px = {p[0], p[1], p[2], (uint8_t)(ch == 4u ? p[3] : 255u)};
      unsigned hsh = cats_qoi_hash(px);
      if (cats_qoi_equal(px, prev)) {
        run++;
        if (run == 62u || j + 1u == count) {
          if (dst)dst[pos] = (uint8_t)(0xc0u | (run - 1u));
          pos++;
          run = 0u;
        }
        continue;
      }
      if (run) {
        if (dst)dst[pos] = (uint8_t)(0xc0u | (run - 1u));
        pos++;
        run = 0u;
      }
      if (cats_qoi_equal(idx[hsh], px)) {
        if (dst)dst[pos] = (uint8_t)hsh;
        pos++;
      } else {
        int dr = (int)px.r - prev.r, dg = (int)px.g - prev.g, db = (int)px.b - prev.b;
        idx[hsh] = px;
        if (px.a != prev.a) {
          if (dst) {
            dst[pos] = 0xffu;
            dst[pos + 1u] = px.r;
            dst[pos + 2u] = px.g;
            dst[pos + 3u] = px.b;
            dst[pos + 4u] = px.a;
          }
          pos += 5u;
        } else if (dr >= -2 && dr <= 1 && dg >= -2 && dg <= 1 && db >= -2 && db <= 1) {
          if (dst)dst[pos] = (uint8_t)(0x40u | ((unsigned)(dr + 2) << 4u) |
                                         ((unsigned)(dg + 2) << 2u) | (unsigned)(db + 2));
          pos++;
        } else if (dg >= -32 && dg <= 31 && dr - dg >= -8 && dr - dg <= 7 && db - dg >= -8 && db - dg <= 7) {
          if (dst) {
            dst[pos] = (uint8_t)(0x80u | (unsigned)(dg + 32));
            dst[pos + 1u] = (uint8_t)(((unsigned)(dr - dg + 8) << 4u) | (unsigned)(db - dg + 8));
          }
          pos += 2u;
        } else {
          if (dst) {
            dst[pos] = 0xfeu;
            dst[pos + 1u] = px.r;
            dst[pos + 2u] = px.g;
            dst[pos + 3u] = px.b;
          }
          pos += 4u;
        }
      }
      prev = px;
    }
  if (dst) {
    memset(dst + pos, 0, 7u);
    dst[pos + 7u] = 1u;
  }
  pos += 8u;
  *size = pos;
  return 0;
}
static inline int cats_qoi_encode(const uint8_t *pixels, size_t input_bytes,
                                  uint32_t width, uint32_t height, unsigned channels, unsigned colorspace,
                                  size_t stride, uint8_t *dst, size_t capacity, size_t *written)
{
  size_t row, needed, produced;
  uint64_t maxbytes;
  if (written) * written = 0u;
  if (!pixels || !written || !width || !height || width > 16384u || height > 16384u ||
      (channels != 3u && channels != 4u) || colorspace > 1u ||
      (uint64_t)width * height > UINT64_C(100000000) ||
      width > SIZE_MAX / channels)return -1;
  row = (size_t)width * channels;
  if (stride < row || stride > SIZE_MAX / height)return -1;
  needed = (size_t)(height - 1u) * stride + row;
  if (input_bytes < needed)return -1;
  maxbytes = (uint64_t)width * height * 5u+22u;
  if (maxbytes > SIZE_MAX)return -1;
  cats_qoi_enc_pass(pixels, width, height, channels, colorspace, stride, NULL, &produced);
  if (!dst) {
    *written = produced;
    return 0;
  }
  if (capacity < produced)return -2;
  {
    uintptr_t a = (uintptr_t)pixels, b = (uintptr_t)dst;
    if ((a <= b && b - a < needed) || (b < a && a - b < produced))return -1;
  }
  cats_qoi_enc_pass(pixels, width, height, channels, colorspace, stride, dst, &produced);
  *written = produced;
  return 0;
}
static inline int cats_qoi_dec_pass(const uint8_t *src, size_t bytes,
                                    const cats_qoi_info *info, uint8_t *dst, size_t stride)
{
  cats_qoi_px idx[64] = {{0, 0, 0, 0}}, prev = {0, 0, 0, 255};
  size_t pos = 14u, limit = bytes - 8u;
  uint64_t i, total = (uint64_t)info->width * info->height;
  unsigned run = 0u;
  for (i = 0u; i < total; i++) {
    if (run)run--;
    else {
      uint8_t b;
      if (pos >= limit)return -1;
      b = src[pos++];
      if (b == 0xfeu) {
        if (limit - pos < 3u)return -1;
        prev.r = src[pos++];
        prev.g = src[pos++];
        prev.b = src[pos++];
      } else if (b == 0xffu) {
        if (limit - pos < 4u)return -1;
        prev.r = src[pos++];
        prev.g = src[pos++];
        prev.b = src[pos++];
        prev.a = src[pos++];
      } else if ((b & 0xc0u) == 0u)prev = idx[b & 63u];
      else if ((b & 0xc0u) == 0x40u) {
        prev.r = (uint8_t)(prev.r + ((b >> 4u) & 3u) -2u);
        prev.g = (uint8_t)(prev.g + ((b >> 2u) & 3u) -2u);
        prev.b = (uint8_t)(prev.b + (b & 3u) -2u);
      } else if ((b & 0xc0u) == 0x80u) {
        int dg = (int)(b & 63u) -32, dr, db;
        uint8_t d;
        if (pos >= limit)return -1;
        d = src[pos++];
        dr = dg + (int)(d >> 4u) -8;
        db = dg + (int)(d & 15u) -8;
        prev.r = (uint8_t)((int)prev.r + dr);
        prev.g = (uint8_t)((int)prev.g + dg);
        prev.b = (uint8_t)((int)prev.b + db);
      } else run = b & 63u;
    }
    idx[cats_qoi_hash(prev)] = prev;
    if (dst) {
      size_t off = (size_t)(i / info->width) * stride + (size_t)(i % info->width) * info->channels;
      dst[off] = prev.r;
      dst[off + 1u] = prev.g;
      dst[off + 2u] = prev.b;
      if (info->channels == 4u)dst[off + 3u] = prev.a;
    }
  }
  return run || pos != limit ? -1 : 0;
}
static inline int cats_qoi_decode(const uint8_t *src, size_t bytes,
                                  uint8_t *dst, size_t capacity, size_t stride, size_t *written, cats_qoi_info *info)
{
  cats_qoi_info v;
  size_t row, needed;
  static const uint8_t end[8] = {0, 0, 0, 0, 0, 0, 0, 1};
  if (written) * written = 0u;
  if (!src || !written || !info || bytes < 22u || memcmp(src, "qoif", 4u) ||
      memcmp(src + bytes - 8u, end, 8u))return -1;
  v.width = cats_qoi_read32(src + 4u);
  v.height = cats_qoi_read32(src + 8u);
  v.channels = src[12];
  v.colorspace = src[13];
  if (!v.width || !v.height || v.width > 16384u || v.height > 16384u ||
      (uint64_t)v.width * v.height > UINT64_C(100000000) ||
      (v.channels != 3u && v.channels != 4u) || v.colorspace > 1u)return -1;
  row = (size_t)v.width * v.channels;
  if (stride == 0u)stride = row;
  if (stride < row || stride > SIZE_MAX / v.height)return -1;
  needed = (size_t)(v.height - 1u) * stride + row;
  if (dst && capacity < needed)return -2;
  if (dst) {
    uintptr_t a = (uintptr_t)src, b = (uintptr_t)dst;
    if ((a <= b && b - a < bytes) || (b < a && a - b < needed))return -1;
  }
  if (cats_qoi_dec_pass(src, bytes, &v, NULL, stride))return -1;
  if (dst && cats_qoi_dec_pass(src, bytes, &v, dst, stride))return -1;
  *info = v;
  *written = needed;
  return 0;
}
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
#ifndef CATS_QOI_API_V1
#define CATS_QOI_API_V1

static inline int cats_qoi_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  unsigned w, h, ch;
  uint8_t *px;
  size_t got = 0;
  cats_qoi_info qi;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 14 || memcmp(src, "qoif", 4)) {
    return CATS_ERR_FORMAT;
  }
  w = (unsigned)((uint32_t)src[4] << 24 | src[5] << 16 | src[6] << 8 | src[7]);
  h = (unsigned)((uint32_t)src[8] << 24 | src[9] << 16 | src[10] << 8 | src[11]);
  ch = src[12];
  if (ch != 3 && ch != 4) {
    return CATS_ERR_DECODE;
  }
  rc = cats__image_alloc(out, w, h);
  if (rc) {
    return rc;
  }
  px = (uint8_t *)malloc((size_t)w * h * ch);
  if (!px) {
    cats_image_free(out);
    return CATS_ERR_NOMEM;
  }
  if (cats_qoi_decode(src, n, px, (size_t)w * h * ch, (size_t)w * ch, &got, &qi)) {
    free(px);
    cats_image_free(out);
    return CATS_ERR_DECODE;
  }
  cats__expand_rgba(out, px, ch);
  free(px);
  return CATS_OK;
}

static inline int cats_qoi_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  unsigned w, h, ch;
  int alpha, rc;
  uint8_t *px, *dst;
  size_t cap, wr = 0;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  w = in->width;
  h = in->height;
  alpha = cats__has_alpha(in);
  ch = alpha ? 4 : 3;
  px = alpha ? in->rgba : cats__pack_rgb(in);
  cap = (size_t)w * h * 4 + (size_t)w * h / 2 + 65536;
  dst = (uint8_t *)malloc(cap);
  if (!px || !dst) {
    if (px != in->rgba) {
      free(px);
    }
    free(dst);
    return CATS_ERR_NOMEM;
  }
  rc = cats_qoi_encode(px, (size_t)w * h * ch, w, h, ch, 0, (size_t)w * ch, dst, cap, &wr);
  if (px != in->rgba) {
    free(px);
  }
  if (rc) {
    free(dst);
    return CATS_ERR_ENCODE;
  }
  *out = dst;
  *out_n = wr;
  return CATS_OK;
}
#endif /* CATS_QOI_API_V1 */

/* ==== cats common API (end) ==== */
