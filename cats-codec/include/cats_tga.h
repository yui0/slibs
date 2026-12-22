/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for tga; source includes preserved.
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_tga_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_tga_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_tga_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_tga_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: RLE 24/32 bit; has no magic number, select it by file name.
 */
#ifndef CATS_TGA_SINGLE_DISTRIBUTION_V961
#define CATS_TGA_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_tga.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats_tga.h — SDK-free ISO C99 TGA 24/32-bit BGR(A) encoder/decoder.
 * Supports true-color types 2 (uncompressed) and 10 (RLE), both image
 * origin bits, 24/32 bits, non-paletted. Input/output pixels are RGBA8,
 * memory row order top-to-bottom. Encoding supports exact size query with
 * dst=NULL and transactional capacity preflight. Decode verifies packets
 * before writing anything. No heap, no file I/O, no external SDK.
 */
#ifndef CATS_TGA_H
#define CATS_TGA_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_TGA_OK 0
#define CATS_TGA_INVALID (-1)
#define CATS_TGA_CAPACITY (-2)
static inline unsigned cats_tga__u16(const uint8_t*p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8u);
}
static inline void cats_tga__put16(uint8_t*p, unsigned v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8u);
}
static inline int cats_tga__rgba_same(const uint8_t*a, const uint8_t*b, unsigned bpp)
{
  return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] &&
         (bpp == 24u || a[3] == b[3]);
}
static inline const uint8_t *cats_tga__pixel(const uint8_t*rgba, size_t stride,
    unsigned w, size_t i)
{
  return rgba + (i / w) * stride + 4u * (i % w);
}
static inline int cats_tga__encode_pass(const uint8_t*rgba, size_t stride,
                                        unsigned w, unsigned h, unsigned bpp, unsigned rle, uint8_t*dst,
                                        size_t capacity, size_t*size)
{
  size_t total = (size_t)w * h, pos = 18u, i = 0u;
  unsigned pixel_bytes = bpp / 8u;
  if (!rle) {
    if (total > (SIZE_MAX - 18u) / pixel_bytes)return -1;
    pos = 18u+total * pixel_bytes;
    if (dst) {
      size_t t;
      if (capacity < pos)return -2;
      for (t = 0u; t < total; t++) {
        const uint8_t*p = cats_tga__pixel(rgba, stride, w, t);
        uint8_t*q = dst + 18u+t * pixel_bytes;
        q[0] = p[2];
        q[1] = p[1];
        q[2] = p[0];
        if (pixel_bytes == 4u)q[3] = p[3];
      }
    }
  } else while (i < total) {
      size_t count = 1u, j, chunk;
      int run = 0;
      const uint8_t *start = cats_tga__pixel(rgba, stride, w, i);
      while (i + count < total && count < 128u &&
             cats_tga__rgba_same(start, cats_tga__pixel(rgba, stride, w, i + count), bpp))count++;
      if (count >= 2u) {
        run = 1;
        chunk = count;
      } else {
        chunk = 1u;
        while (i + chunk < total && chunk < 128u) {
          const uint8_t*a = cats_tga__pixel(rgba, stride, w, i + chunk);
          if (i + chunk + 1u < total && cats_tga__rgba_same(a,
              cats_tga__pixel(rgba, stride, w, i + chunk + 1u), bpp))break;
          chunk++;
        }
      }
      if (pos >= SIZE_MAX || chunk > (SIZE_MAX - pos - 1u) / pixel_bytes)return -1;
      if (dst) {
        if (capacity < pos + 1u+pixel_bytes * (run ? 1u : chunk))return -2;
        dst[pos] = (uint8_t)((chunk - 1u) | (run ? 0x80u : 0u));
        for (j = 0u; j < (run ? 1u : chunk); j++) {
          const uint8_t*p = cats_tga__pixel(rgba, stride, w, i + j);
          uint8_t*q = dst + pos + 1u+j * pixel_bytes;
          q[0] = p[2];
          q[1] = p[1];
          q[2] = p[0];
          if (pixel_bytes == 4u)q[3] = p[3];
        }
      }
      pos += 1u+pixel_bytes * (run ? 1u : chunk);
      i += chunk;
    }
  *size = pos;
  return 0;
}
static inline int cats_tga_encode_rgba(const uint8_t *rgba, size_t stride,
                                       unsigned width, unsigned height, unsigned bpp, unsigned rle,
                                       uint8_t *dst, size_t capacity, size_t *written)
{
  size_t need, minimum;
  int rc;
  if (written) * written = 0u;
  if (!written || !rgba || !width || !height || width > 65535u || height > 65535u ||
      (bpp != 24u && bpp != 32u) || rle > 1u ||
      stride < (size_t)width * 4u ||
      (size_t)(height - 1u) > (SIZE_MAX - (size_t)width * 4u) / stride)return -1;
  minimum = (size_t)(height - 1u) * stride + (size_t)width * 4u;
  (void)minimum; /* caller provides valid backing storage for rows */
  rc = cats_tga__encode_pass(rgba, stride, width, height, bpp, rle, NULL, 0u, &need);
  if (rc)return rc;
  *written = need;
  if (!dst)return 0;
  if (capacity < need)return CATS_TGA_CAPACITY;
  /* Reject overlap to preserve input through the second pass. */
  {
    uintptr_t a = (uintptr_t)rgba, b = (uintptr_t)dst;
    if ((a <= b && b - a < minimum) || (b < a && a - b < need))return CATS_TGA_INVALID;
  }
  memset(dst, 0, 18u);
  dst[2] = rle ? 10u : 2u;
  cats_tga__put16(dst + 12u, width);
  cats_tga__put16(dst + 14u, height);
  dst[16] = (uint8_t)bpp;
  dst[17] = (uint8_t)(0x20u | (bpp == 32u ? 8u : 0u));
  return cats_tga__encode_pass(rgba, stride, width, height, bpp, rle, dst, capacity, &need);
}
/* First pass scans all RLE packets with no output. Second pass writes RGBA.
 * Capacity error and malformed streams cannot partially modify dst. */
static inline int cats_tga__decode_pass(const uint8_t*src, size_t bytes,
                                        size_t start, unsigned w, unsigned h, unsigned pixel_bytes, unsigned rle,
                                        unsigned flip_x, unsigned flip_y, uint8_t*dst, size_t stride)
{
  size_t i = 0u, pos = start, total = (size_t)w * h;
  while (i < total) {
    size_t count = 1u, payload;
    unsigned run = 0u;
    if (rle) {
      uint8_t tag;
      if (pos >= bytes)return CATS_TGA_INVALID;
      tag = src[pos++];
      run = !!(tag & 128u);
      count = (size_t)(tag & 127u) +1u;
    }
    if (count > total - i)return CATS_TGA_INVALID;
    if (count > (SIZE_MAX / pixel_bytes))return CATS_TGA_INVALID;
    payload = (run ? 1u : count) * pixel_bytes;
    if (payload > bytes - pos)return CATS_TGA_INVALID;
    if (dst) {
      size_t j;
      for (j = 0u; j < count; j++) {
        const uint8_t*p = src + pos + (run ? 0u : j * pixel_bytes);
        size_t index = i + j;
        unsigned x = (unsigned)(index % w), y = (unsigned)(index / w);
        if (flip_x)x = w - 1u-x;
        if (flip_y)y = h - 1u-y;
        {
          uint8_t*q = dst + (size_t)y * stride + 4u * x;
          q[0] = p[2];
          q[1] = p[1];
          q[2] = p[0];
          q[3] = pixel_bytes == 4u ? p[3] : 255u;
        }
      }
    }
    i += count;
    pos += payload;
  }
  return 0;
}
static inline int cats_tga_decode_rgba(const uint8_t*src, size_t bytes,
                                       uint8_t*dst, size_t stride, size_t capacity, unsigned*width, unsigned*height)
{
  unsigned w, h, bpp, flip_x, flip_y;
  size_t first, row, minsize;
  int rc;
  if (!src || bytes < 18u || !width || !height || src[1] != 0u ||
      (src[2] != 2u && src[2] != 10u) ||
      (src[16] != 24u && src[16] != 32u) || (src[17] & 0xc0u))return -1;
  /* Exactly 0 or 8 alpha bits in descriptor for basic true-color formats. */
  bpp = src[16];
  if ((src[17] & 15u) != (bpp == 32u ? 8u : 0u))return -1;
  w = cats_tga__u16(src + 12u);
  h = cats_tga__u16(src + 14u);
  if (!w || !h)return -1;
  first = 18u+src[0];
  if (first > bytes)return -1;
  row = (size_t)w * 4u;
  flip_x = (src[17] >> 4u) & 1u;
  flip_y = ((src[17] >> 5u) & 1u) ^ 1u;
  rc = cats_tga__decode_pass(src, bytes, first, w, h, bpp / 8u,
                             src[2] == 10u, flip_x, flip_y, NULL, 0u);
  if (rc)return rc;
  if (dst) {
    if (stride < row || (size_t)(h - 1u) > (SIZE_MAX - row) / stride)return -1;
    minsize = (size_t)(h - 1u) * stride + row;
    if (capacity < minsize)return CATS_TGA_CAPACITY;
    {
      uintptr_t a = (uintptr_t)src, b = (uintptr_t)dst;
      if ((a <= b && b - a < bytes) || (b < a && a - b < minsize))return -1;
    }
    rc = cats_tga__decode_pass(src, bytes, first, w, h, bpp / 8u,
                               src[2] == 10u, flip_x, flip_y, dst, stride);
    if (rc)return rc;
  }
  *width = w;
  *height = h;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif


/* v1753: standard TGA image types 1/2/3/9/10/11, native stored samples,
 * exact RGBA8 layout selection, optimal row-bounded RLE packets. */
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_TGA_MAX_V1753 ((size_t)128u*1024u*1024u)


#ifdef __cplusplus
}
#endif

#endif /* CATS_TGA_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_TGA_API_V1
#define CATS_TGA_API_V1

static inline int cats_tga_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  unsigned w, h, rw = 0, rh = 0;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 18) {
    return CATS_ERR_FORMAT;
  }
  w = src[12] | src[13] << 8;
  h = src[14] | src[15] << 8;
  rc = cats__image_alloc(out, w, h);
  if (rc) {
    return rc;
  }
  if (cats_tga_decode_rgba(src, n, out->rgba, (size_t)w * 4, (size_t)w * h * 4, &rw, &rh)) {
    cats_image_free(out);
    return CATS_ERR_DECODE;
  }
  return CATS_OK;
}
static inline int cats_tga_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  size_t cap, wr = 0;
  uint8_t *dst;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  cap = (size_t)in->width * in->height * 4 + 65536;
  dst = (uint8_t *)malloc(cap);
  if (!dst) {
    return CATS_ERR_NOMEM;
  }
  if (cats_tga_encode_rgba(in->rgba, (size_t)in->width * 4, in->width, in->height,
                           cats__has_alpha(in) ? 32 : 24, 1, dst, cap, &wr)) {
    free(dst);
    return CATS_ERR_ENCODE;
  }
  *out = dst;
  *out_n = wr;
  return CATS_OK;
}
#endif /* CATS_TGA_API_V1 */

/* ==== cats common API (end) ==== */
