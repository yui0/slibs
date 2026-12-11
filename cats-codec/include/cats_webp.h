/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Compatibility include. VP8/VP9/VP8L and all WebP implementations now
 * reside in the standalone cats_vpx.h (v1737).
 * Include cats_vpx.h directly for a single-file deployment.
 *
 * Basic usage:
 *	cats_image img;   // filled elsewhere
 *	uint8_t *out; size_t out_size;
 *	if (cats_webp_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_webp_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_webp_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: encode only (lossy); opt->quality 1-100 (default 75).
 */
#ifndef CATS_WEBP_H
#define CATS_WEBP_H
#include "cats_vpx.h"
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
#ifndef CATS_WEBP_API_V1
#define CATS_WEBP_API_V1

/* Lossy WebP encode only. opt->quality 1-100 (default 75). */
static inline int cats_webp_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_vpx_webp_config_v1734 c;
  cats_vpx_webp_stats_v1734 st;
  uint8_t *px;
  unsigned ch, q;
  int alpha, quality, rc;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  alpha = cats__has_alpha(in);
  ch = alpha ? 4 : 3;
  px = alpha ? in->rgba : cats__pack_rgb(in);
  if (!px) {
    return CATS_ERR_NOMEM;
  }
  quality = opt && opt->quality > 0 ? opt->quality : 75;
  if (quality > 100) {
    quality = 100;
  }
  q = (unsigned)((100 - quality) * 127 / 100);
  memset(&c, 0, sizeof c);
  c.width = in->width;
  c.height = in->height;
  c.channels = ch;
  c.q_min = c.q_max = q;
  c.q_trials = 1;
  rc = cats_vpx_webp_encode_rgb_v1734(px, (size_t)in->width * in->height * ch, (size_t)in->width * ch, &c, out, out_n, &st);
  if (px != in->rgba) {
    free(px);
  }
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

static inline int cats_webp_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_webp_info info;
  uint8_t *rgba = NULL;
  size_t rgba_size = 0;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 12 || memcmp(src, "RIFF", 4) || memcmp(src + 8, "WEBP", 4)) {
    return CATS_ERR_FORMAT;
  }
  rc = cats_webp_decode(src, n, &rgba, &rgba_size, &info);
  if (rc) {
    unsigned lw = 0, lh = 0;
    int la = 0, lrc = cats_webp_lossy_decode(src, n, &rgba, &lw, &lh, &la);
    if (!lrc) {
      out->width = lw;
      out->height = lh;
      out->rgba = rgba;
      return CATS_OK;
    }
    return lrc == -5 ? CATS_ERR_NOMEM : lrc == -6 ? CATS_ERR_UNSUPPORTED : rc == -2 ? CATS_ERR_NOMEM : rc == -3 ? CATS_ERR_UNSUPPORTED : CATS_ERR_DECODE;
  }
  out->width = info.width;
  out->height = info.height;
  out->rgba = rgba;
  return CATS_OK;
}
#endif /* CATS_WEBP_API_V1 */

/* ==== cats common API (end) ==== */
