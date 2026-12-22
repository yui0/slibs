/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_qoa.h — self-contained QOA (Quite OK Audio) encoder and decoder.
 * Implements the public QOA format: 5120-sample frames, 20-sample slices,
 * 4-tap sign-sign LMS predictor, 16 scale factors, 3-bit residual codes.
 * Format constants: scale factor sf has nominal step round((sf+1)^2.75);
 * dequant[sf][q] = round(step * {.75,-.75,2.5,-2.5,4.5,-4.5,7,-7}); the
 * reciprocal table is ceil(65536/step). The encoder picks each slice's scale
 * factor by minimum squared reconstruction error.
 * No runtime library or implementation macro needed. One header, C99/C++11.
 * API works on interleaved signed 16-bit PCM. No file I/O, no global state.
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_qoa_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_qoa_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_qoa_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_qoa_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossy, 16-bit.
 */
#ifndef CATS_QOA_H
#define CATS_QOA_H
#include <stddef.h>
#include <stdint.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_QOA_MAX_CHANNELS 8u
#define CATS_QOA_FRAME_SAMPLES 5120u
#define CATS_QOA_SLICE_SAMPLES 20u

typedef struct cats_qoa_info {
  uint32_t samples;
  uint32_t sample_rate;
  unsigned channels;
} cats_qoa_info;
typedef struct cats_qoa_lms {
  int history[4], weights[4];
} cats_qoa_lms;
static const int cats_qoa_recip[16] = {65536, 9363, 3121, 1457, 781, 475, 311, 216, 156, 117, 90, 71, 57, 47, 39, 32};
static const uint8_t cats_qoa_quant[17] = {7, 7, 7, 5, 5, 3, 3, 1, 0, 0, 2, 2, 4, 4, 6, 6, 6};
static const int cats_qoa_dequant[16][8] = {
  {1, -1, 3, -3, 5, -5, 7, -7}, {5, -5, 18, -18, 32, -32, 49, -49},
  {16, -16, 53, -53, 95, -95, 147, -147}, {34, -34, 113, -113, 203, -203, 315, -315},
  {63, -63, 210, -210, 378, -378, 588, -588}, {104, -104, 345, -345, 621, -621, 966, -966},
  {158, -158, 528, -528, 950, -950, 1477, -1477}, {228, -228, 760, -760, 1368, -1368, 2128, -2128},
  {316, -316, 1053, -1053, 1895, -1895, 2947, -2947}, {422, -422, 1405, -1405, 2529, -2529, 3934, -3934},
  {548, -548, 1828, -1828, 3290, -3290, 5117, -5117}, {696, -696, 2320, -2320, 4176, -4176, 6496, -6496},
  {868, -868, 2893, -2893, 5207, -5207, 8099, -8099}, {1064, -1064, 3548, -3548, 6386, -6386, 9933, -9933},
  {1286, -1286, 4288, -4288, 7718, -7718, 12005, -12005}, {1536, -1536, 5120, -5120, 9216, -9216, 14336, -14336}
};
static inline void cats_qoa_wr64(uint8_t *p, uint64_t x)
{
  unsigned i;
  for (i = 0; i < 8u; i++)p[i] = (uint8_t)(x >> (56u-i * 8u));
}
static inline uint64_t cats_qoa_rd64(const uint8_t *p)
{
  uint64_t x = 0;
  unsigned i;
  for (i = 0; i < 8u; i++)x = (x << 8u) | p[i];
  return x;
}
static inline unsigned cats_qoa_clamp(int v, unsigned limit)
{
  return v < 0 ? 0u : (unsigned)v > limit ? limit : (unsigned)v;
}
static inline int cats_qoa_s16(int x)
{
  return x < -32768 ? -32768 : x > 32767 ? 32767 : x;
}
static inline int cats_qoa_asr(int x, unsigned bits)
{
  /* Arithmetic shift with fully defined signed semantics. */
  return x >= 0 ? x >> bits : ~(~x >> bits);
}
static inline int cats_qoa_predict(const cats_qoa_lms *l)
{
  int64_t v = 0;
  unsigned i;
  for (i = 0; i < 4u; i++)v += (int64_t)l->history[i] * l->weights[i];
  v = v >= 0 ? v >> 13 : ~(~v >> 13);
  return (int)(v > INT_MAX ? INT_MAX : v < INT_MIN ? INT_MIN : v);
}
static inline void cats_qoa_update(cats_qoa_lms *l, int sample, int residual)
{
  int delta = cats_qoa_asr(residual, 4u);
  unsigned i;
  for (i = 0; i < 4u; i++)l->weights[i] += l->history[i] < 0 ? -delta : delta;
  for (i = 0; i < 3u; i++)l->history[i] = l->history[i + 1u];
  l->history[3] = sample;
}
static inline int cats_qoa_div(int v, unsigned sf)
{
  int64_t prod = (int64_t)v * cats_qoa_recip[sf] + 32768;
  int n = (int)(prod >= 0 ? prod >> 16u : ~(~prod >> 16u));
  return n + (v > 0) - (v < 0) - (n > 0) + (n < 0);
}
/* Upper bound equals exact encoded size; dst=NULL queries the size.
 * Return -1 invalid input/overflow, -2 capacity too small (dst untouched).
 */
static inline int cats_qoa_encoded_size(uint32_t samples, unsigned channels, size_t *size)
{
  size_t frames, slices;
  if (!size || !samples || !channels || channels > CATS_QOA_MAX_CHANNELS)return -1;
  frames = ((size_t)samples + 5119u) / 5120u;
  slices = ((size_t)samples + 19u) / 20u;
  if (frames > (SIZE_MAX - 8u) / ((size_t)8u+16u * channels) ||
      slices > (SIZE_MAX - 8u-frames * (8u+16u * channels)) / (8u * channels))return -1;
  *size = 8u+frames * (8u+16u * channels) + slices * 8u * channels;
  return 0;
}
static inline int cats_qoa_encode(const int16_t *pcm, uint32_t samples,
                                  unsigned rate, unsigned channels, uint8_t *dst, size_t capacity, size_t *written)
{
  cats_qoa_lms lms[8];
  size_t need, at = 0u;
  unsigned c, start, last[8] = {0};   /* scale factor chosen for the previous slice */
  if (written) * written = 0u;
  if (!written || !pcm || !rate || rate > 0xffffffu ||
      cats_qoa_encoded_size(samples, channels, &need))return -1;
  if (!dst) {
    *written = need;
    return 0;
  }
  if (capacity < need)return -2;
  memset(lms, 0, sizeof(lms));
  for (c = 0u; c < channels; c++) {
    lms[c].weights[2] = -8192;
    lms[c].weights[3] = 16384;
  }
  cats_qoa_wr64(dst, ((uint64_t)UINT32_C(0x716f6166) << 32u) | samples);
  at += 8u;
  for (start = 0u; start < samples;) {
    unsigned n = samples - start > 5120u ? 5120u : samples - start;
    unsigned slices = (n + 19u) / 20u;
    unsigned frame_size = 8u+16u * channels + 8u * slices * channels;
    unsigned slice, ch;
    cats_qoa_wr64(dst + at, ((uint64_t)channels << 56u) | ((uint64_t)rate << 32u) | ((uint64_t)n << 16u) | frame_size);
    at += 8u;
    for (ch = 0u; ch < channels; ch++) {
      uint64_t h = 0, w = 0;
      unsigned j;
      for (j = 0; j < 4u; j++) {
        h = (h << 16u) | (uint16_t)lms[ch].history[j];
        w = (w << 16u) | (uint16_t)lms[ch].weights[j];
      }
      cats_qoa_wr64(dst + at, h);
      at += 8u;
      cats_qoa_wr64(dst + at, w);
      at += 8u;
    }
    for (slice = 0u; slice < slices; slice++)for (ch = 0u; ch < channels; ch++) {
        unsigned si, sl = n - 20u * slice > 20u ? 20u : n - 20u * slice;
        uint64_t best = UINT64_MAX, bits = 0u;
        cats_qoa_lms best_state = lms[ch];
        unsigned k, selected = 16u;
        /* begin near the previous choice: a good early match cuts the other trials short */
        for (k = 0u; k < 16u; k++) {
          const unsigned sf = (last[ch] + k) & 15u;
          cats_qoa_lms state = lms[ch];
          uint64_t rank = 0u, chunk = sf;
          for (si = 0u; si < sl; si++) {
            int sample = pcm[((size_t)start + 20u * slice + si) * channels + ch];
            int pred = cats_qoa_predict(&state), res = sample - pred;
            int scaled = cats_qoa_div(res, sf);
            unsigned q = cats_qoa_quant[cats_qoa_clamp(scaled + 8, 16u)];
            int deq = cats_qoa_dequant[sf][q], re = cats_qoa_s16(pred + deq);
            int64_t dif = (int64_t)sample - re;
            rank += (uint64_t)(dif * dif);
            if (rank > best)break;
            cats_qoa_update(&state, re, deq);
            chunk = (chunk << 3u) | q;
          }
          if (rank < best || (rank == best && sf < selected)) {   /* ties go to the smallest */
            best = rank;
            bits = chunk;
            best_state = state;
            selected = sf;
          }
        }
        last[ch] = selected;
        lms[ch] = best_state;
        bits <<= (20u-sl) * 3u;
        cats_qoa_wr64(dst + at, bits);
        at += 8u;
      }
    start += n;
  }
  if (at != need)return -1;
  *written = at;
  return 0;
}
/* Strict file validator, also reports decoded PCM size. Empty/unknown length
 * and streaming QOA are deliberately not accepted by this static-file API. */
static inline int cats_qoa_probe(const uint8_t *src, size_t bytes, cats_qoa_info *info)
{
  size_t pos = 8u;
  uint32_t total, done = 0u, rate = 0u;
  unsigned channels = 0u;
  if (!src || !info || bytes < 8u || memcmp(src, "qoaf", 4u))return -1;
  total = (uint32_t)cats_qoa_rd64(src); /* low 32 bits */
  if (!total)return -1;
  while (pos < bytes) {
    uint64_t h;
    uint32_t n, fs, fr;
    unsigned ch;
    size_t expected;
    if (bytes - pos < 8u)return -1;
    h = cats_qoa_rd64(src + pos);
    ch = (unsigned)(h >> 56u);
    fr = (uint32_t)((h >> 32u) & 0xffffffu);
    n = (uint32_t)((h >> 16u) & 0xffffu);
    fs = (uint32_t)h & 0xffffu;
    if (!ch || ch > 8u || !fr || !n || n > 5120u ||
        ((uint64_t)done + n > total) || (done + n < total && n != 5120u))return -1;
    expected = 8u+16u * ch + 8u * ((n + 19u) / 20u) * ch;
    if (fs != expected || fs > bytes - pos)return -1;
    if (channels && (channels != ch || rate != fr))return -1;
    channels = ch;
    rate = fr;
    done += n;
    pos += fs;
  }
  if (pos != bytes || done != total)return -1;
  info->samples = total;
  info->sample_rate = rate;
  info->channels = channels;
  return 0;
}
/* All frame sizes and channel counts have already been checked by probe. */
static inline void cats_qoa__unpack(const uint8_t *src, size_t bytes, const cats_qoa_info *info,
                                   int16_t *stage, int32_t *wide)
{
  size_t pos = 8u;
  unsigned done = 0u;
  while (pos < bytes) {
    uint64_t h = cats_qoa_rd64(src + pos);
    unsigned ch = info->channels;
    unsigned n = (unsigned)((h >> 16u) & 0xffffu), slice, ns = (n + 19u) / 20u, c;
    cats_qoa_lms lms[8];
    pos += 8u;
    for (c = 0u; c < ch; c++) {
      uint64_t hist = cats_qoa_rd64(src + pos), weight = cats_qoa_rd64(src + pos + 8u);
      unsigned j;
      pos += 16u;
      for (j = 0u; j < 4u; j++) {
        lms[c].history[j] = (int16_t)(hist >> (48u-16u * j));
        lms[c].weights[j] = (int16_t)(weight >> (48u-16u * j));
      }
    }
    for (slice = 0u; slice < ns; slice++)for (c = 0u; c < ch; c++) {
        uint64_t bits = cats_qoa_rd64(src + pos);
        unsigned s;
        unsigned sf = (unsigned)(bits >> 60u), sl = n - slice * 20u > 20u ? 20u : n - slice * 20u;
        pos += 8u;
        for (s = 0u; s < sl; s++) {
          unsigned code = (unsigned)((bits >> (57u-s * 3u)) & 7u);
          int pred = cats_qoa_predict(&lms[c]), deq = cats_qoa_dequant[sf][code];
          int v = cats_qoa_s16(pred + deq);
          size_t at = ((size_t)done + slice * 20u+s)*ch + c;
          if (wide) wide[at] = v;
          else stage[at] = (int16_t)v;
          cats_qoa_update(&lms[c], v, deq);
        }
      }
    done += n;
  }
}

static inline int cats_qoa_decode(const uint8_t *src, size_t bytes,
                                  int16_t *dst, size_t sample_capacity, cats_qoa_info *info)
{
  cats_qoa_info hdr;
  int16_t *stage = NULL;
  if (!info || cats_qoa_probe(src, bytes, &hdr))return -1;
  if (!dst) {
    *info = hdr;
    return 0;
  }
  if ((size_t)hdr.samples > SIZE_MAX / hdr.channels)return -1;
  if (sample_capacity < (size_t)hdr.samples * hdr.channels)return -2;
  if ((size_t)hdr.samples * hdr.channels > SIZE_MAX / sizeof(int16_t))return -1;
  stage = (int16_t*)malloc((size_t)hdr.samples * hdr.channels * sizeof(int16_t));
  if (!stage)return -1;
  cats_qoa__unpack(src, bytes, &hdr, stage, NULL);
  memcpy(dst, stage, (size_t)hdr.samples * hdr.channels * sizeof(int16_t));
  *info = hdr;
  free(stage);
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_QOA_H */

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
#ifndef CATS_QOA_API_V1
#define CATS_QOA_API_V1

static inline int cats_qoa_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_qoa_info qi;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (n < 8 || memcmp(src, "qoaf", 4)) return CATS_ERR_FORMAT;
  if (cats_qoa_probe(src, n, &qi) || qi.samples > SIZE_MAX / qi.channels / sizeof(int32_t))
    return CATS_ERR_DECODE;
  out->pcm = (int32_t *)malloc((size_t)qi.samples * qi.channels * sizeof *out->pcm);
  if (!out->pcm) return CATS_ERR_NOMEM;
  cats_qoa__unpack(src, n, &qi, NULL, out->pcm);
  out->frames = qi.samples;
  out->channels = qi.channels;
  out->sample_rate = qi.sample_rate;
  out->bits = 16;
  return CATS_OK;
}
static inline int cats_qoa_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  int16_t *s16;
  uint8_t *dst;
  size_t cap, wr = 0;
  (void)opt;
  if (!in || !in->pcm || !out || !out_n || !in->channels || !in->frames) {
    return CATS_ERR_ARG;
  }
  s16 = cats__audio_s16(in);
  cap = in->frames * in->channels * 2 + 65536;
  dst = (uint8_t *)malloc(cap);
  if (!s16 || !dst) {
    free(s16);
    free(dst);
    return CATS_ERR_NOMEM;
  }
  if (cats_qoa_encode(s16, (uint32_t)in->frames, in->sample_rate, in->channels, dst, cap, &wr)) {
    free(s16);
    free(dst);
    return CATS_ERR_ENCODE;
  }
  free(s16);
  *out = dst;
  *out_n = wr;
  return CATS_OK;
}
#endif /* CATS_QOA_API_V1 */

/* ==== cats common API (end) ==== */
