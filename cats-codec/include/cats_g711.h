/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_g711.h -- stand-alone ITU-T G.711 mu-law / A-law 8-bit companding.
 * ISO C99, no libavcodec, audio SDK or malloc. Encodes one sample/byte.
 * A-law/Mu-law 16-bit reconstructed PCM is intentionally lossy.
 *
 * Basic usage:
 *	// cats_g711.h has no encoder/decoder behind the common API yet;
 *	// cats_g711_audio_decode/encode return CATS_ERR_UNSUPPORTED. Use the native API below.
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_g711_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_g711_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 */
#ifndef CATS_G711_H
#define CATS_G711_H
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_G711_ULAW 0u
#define CATS_G711_ALAW 1u
/* 16-bit signed PCM quantization thresholds: each decision table was
 * generated from the G.711 transfer curve and independently compared
 * with FFmpeg on all 65536 possible PCM16 values.  Only normative
 * numerical thresholds, no third-party code or runtime SDK. */
static const int16_t cats_g711_mulaw_start_v992[255] = {
  -32768, -31608, -30584, -29560, -28536, -27512, -26488, -25464, -24440, -23416, -22392, -21368,
  -20344, -19320, -18296, -17272, -16376, -15736, -15224, -14712, -14200, -13688, -13176, -12664,
  -12152, -11640, -11128, -10616, -10104, -9592, -9080, -8568, -8120, -7800, -7544, -7288,
  -7032, -6776, -6520, -6264, -6008, -5752, -5496, -5240, -4984, -4728, -4472, -4216,
  -3992, -3832, -3704, -3576, -3448, -3320, -3192, -3064, -2936, -2808, -2680, -2552,
  -2424, -2296, -2168, -2040, -1928, -1848, -1784, -1720, -1656, -1592, -1528, -1464,
  -1400, -1336, -1272, -1208, -1144, -1080, -1016, -952, -896, -856, -824, -792,
  -760, -728, -696, -664, -632, -600, -568, -536, -504, -472, -440, -408,
  -380, -360, -344, -328, -312, -296, -280, -264, -248, -232, -216, -200,
  -184, -168, -152, -136, -124, -112, -104, -96, -88, -80, -72, -64,
  -56, -48, -40, -32, -24, -16, -8, 0, 4, 12, 20, 28,
  36, 44, 52, 60, 68, 76, 84, 92, 100, 108, 116, 128,
  140, 156, 172, 188, 204, 220, 236, 252, 268, 284, 300, 316,
  332, 348, 364, 384, 412, 444, 476, 508, 540, 572, 604, 636,
  668, 700, 732, 764, 796, 828, 860, 900, 956, 1020, 1084, 1148,
  1212, 1276, 1340, 1404, 1468, 1532, 1596, 1660, 1724, 1788, 1852, 1932,
  2044, 2172, 2300, 2428, 2556, 2684, 2812, 2940, 3068, 3196, 3324, 3452,
  3580, 3708, 3836, 3996, 4220, 4476, 4732, 4988, 5244, 5500, 5756, 6012,
  6268, 6524, 6780, 7036, 7292, 7548, 7804, 8124, 8572, 9084, 9596, 10108,
  10620, 11132, 11644, 12156, 12668, 13180, 13692, 14204, 14716, 15228, 15740, 16380,
  17276, 18300, 19324, 20348, 21372, 22396, 23420, 24444, 25468, 26492, 27516, 28540,
  29564, 30588, 31612
};
static const uint8_t cats_g711_mulaw_code_v992[255] = {
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
  20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
  40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59,
  60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
  80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99,
  100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119,
  120, 121, 122, 123, 124, 125, 126, 255, 254, 253, 252, 251, 250, 249, 248, 247, 246, 245, 244, 243,
  242, 241, 240, 239, 238, 237, 236, 235, 234, 233, 232, 231, 230, 229, 228, 227, 226, 225, 224, 223,
  222, 221, 220, 219, 218, 217, 216, 215, 214, 213, 212, 211, 210, 209, 208, 207, 206, 205, 204, 203,
  202, 201, 200, 199, 198, 197, 196, 195, 194, 193, 192, 191, 190, 189, 188, 187, 186, 185, 184, 183,
  182, 181, 180, 179, 178, 177, 176, 175, 174, 173, 172, 171, 170, 169, 168, 167, 166, 165, 164, 163,
  162, 161, 160, 159, 158, 157, 156, 155, 154, 153, 152, 151, 150, 149, 148, 147, 146, 145, 144, 143,
  142, 141, 140, 139, 138, 137, 136, 135, 134, 133, 132, 131, 130, 129, 128
};
static inline uint8_t cats_g711_mulaw_encode_sample(int16_t sample)
{
  size_t lo = 0u, hi = 255u;
  while (hi - lo > 1u) {
    size_t mid = lo + (hi - lo) / 2u;
    if (sample < cats_g711_mulaw_start_v992[mid])hi = mid;
    else lo = mid;
  }
  return cats_g711_mulaw_code_v992[lo];
}
static const int16_t cats_g711_alaw_start_v992[256] = {
  -32768, -31740, -30716, -29692, -28668, -27644, -26620, -25596, -24572, -23548, -22524, -21500,
  -20476, -19452, -18428, -17404, -16508, -15868, -15356, -14844, -14332, -13820, -13308, -12796,
  -12284, -11772, -11260, -10748, -10236, -9724, -9212, -8700, -8252, -7932, -7676, -7420,
  -7164, -6908, -6652, -6396, -6140, -5884, -5628, -5372, -5116, -4860, -4604, -4348,
  -4124, -3964, -3836, -3708, -3580, -3452, -3324, -3196, -3068, -2940, -2812, -2684,
  -2556, -2428, -2300, -2172, -2060, -1980, -1916, -1852, -1788, -1724, -1660, -1596,
  -1532, -1468, -1404, -1340, -1276, -1212, -1148, -1084, -1028, -988, -956, -924,
  -892, -860, -828, -796, -764, -732, -700, -668, -636, -604, -572, -540,
  -512, -492, -476, -460, -444, -428, -412, -396, -380, -364, -348, -332,
  -316, -300, -284, -268, -252, -236, -220, -204, -188, -172, -156, -140,
  -124, -108, -92, -76, -60, -44, -28, -12, 0, 16, 32, 48,
  64, 80, 96, 112, 128, 144, 160, 176, 192, 208, 224, 240,
  256, 272, 288, 304, 320, 336, 352, 368, 384, 400, 416, 432,
  448, 464, 480, 496, 516, 544, 576, 608, 640, 672, 704, 736,
  768, 800, 832, 864, 896, 928, 960, 992, 1032, 1088, 1152, 1216,
  1280, 1344, 1408, 1472, 1536, 1600, 1664, 1728, 1792, 1856, 1920, 1984,
  2064, 2176, 2304, 2432, 2560, 2688, 2816, 2944, 3072, 3200, 3328, 3456,
  3584, 3712, 3840, 3968, 4128, 4352, 4608, 4864, 5120, 5376, 5632, 5888,
  6144, 6400, 6656, 6912, 7168, 7424, 7680, 7936, 8256, 8704, 9216, 9728,
  10240, 10752, 11264, 11776, 12288, 12800, 13312, 13824, 14336, 14848, 15360, 15872,
  16512, 17408, 18432, 19456, 20480, 21504, 22528, 23552, 24576, 25600, 26624, 27648,
  28672, 29696, 30720, 31744
};
static const uint8_t cats_g711_alaw_code_v992[256] = {
  42, 43, 40, 41, 46, 47, 44, 45, 34, 35, 32, 33, 38, 39, 36, 37, 58, 59, 56, 57,
  62, 63, 60, 61, 50, 51, 48, 49, 54, 55, 52, 53, 10, 11, 8, 9, 14, 15, 12, 13,
  2, 3, 0, 1, 6, 7, 4, 5, 26, 27, 24, 25, 30, 31, 28, 29, 18, 19, 16, 17,
  22, 23, 20, 21, 106, 107, 104, 105, 110, 111, 108, 109, 98, 99, 96, 97, 102, 103, 100, 101,
  122, 123, 120, 121, 126, 127, 124, 125, 114, 115, 112, 113, 118, 119, 116, 117, 74, 75, 72, 73,
  78, 79, 76, 77, 66, 67, 64, 65, 70, 71, 68, 69, 90, 91, 88, 89, 94, 95, 92, 93,
  82, 83, 80, 81, 86, 87, 84, 85, 213, 212, 215, 214, 209, 208, 211, 210, 221, 220, 223, 222,
  217, 216, 219, 218, 197, 196, 199, 198, 193, 192, 195, 194, 205, 204, 207, 206, 201, 200, 203, 202,
  245, 244, 247, 246, 241, 240, 243, 242, 253, 252, 255, 254, 249, 248, 251, 250, 229, 228, 231, 230,
  225, 224, 227, 226, 237, 236, 239, 238, 233, 232, 235, 234, 149, 148, 151, 150, 145, 144, 147, 146,
  157, 156, 159, 158, 153, 152, 155, 154, 133, 132, 135, 134, 129, 128, 131, 130, 141, 140, 143, 142,
  137, 136, 139, 138, 181, 180, 183, 182, 177, 176, 179, 178, 189, 188, 191, 190, 185, 184, 187, 186,
  165, 164, 167, 166, 161, 160, 163, 162, 173, 172, 175, 174, 169, 168, 171, 170
};
static inline uint8_t cats_g711_alaw_encode_sample(int16_t sample)
{
  size_t lo = 0u, hi = 256u;
  while (hi - lo > 1u) {
    size_t mid = lo + (hi - lo) / 2u;
    if (sample < cats_g711_alaw_start_v992[mid])hi = mid;
    else lo = mid;
  }
  return cats_g711_alaw_code_v992[lo];
}
static inline int16_t cats_g711_mulaw_decode_sample(uint8_t u)
{
  unsigned b = (unsigned)(u ^ 0xffu);
  int t = (int)(((b & 15u) << 3u) +0x84u);
  t <<= (b>>4u) & 7u;
  return (int16_t)((b & 0x80u) ? 0x84-t : t - 0x84);
}
static inline int16_t cats_g711_alaw_decode_sample(uint8_t a)
{
  unsigned b = (unsigned)(a ^ 0x55u), seg = (b >> 4u) & 7u;
  int t = (int)((b & 15u) << 4u);
  if (seg == 0u)t += 8;
  else {
    t += 0x108;
    if (seg > 1u)t <<= seg - 1u;
  }
  return (int16_t)((b & 0x80u) ? t : -t);
}
/* Negative return: -1 invalid input, -2 short destination. dst==NULL is
 * an exact size query. Caller input is not modified. All bytes are valid. */
static inline int cats_g711_encode(const int16_t *src, size_t count,
                                   unsigned law, uint8_t *dst, size_t capacity, size_t *written)
{
  size_t i;
  if (written) * written = 0u;
  if (!src || !written || !count || law > 1u)return -1;
  if (!dst) {
    *written = count;
    return 0;
  }
  if (capacity < count)return -2;
  for (i = 0; i < count; i++)dst[i] = law == CATS_G711_ULAW ?
                                        cats_g711_mulaw_encode_sample(src[i]) : cats_g711_alaw_encode_sample(src[i]);
  *written = count;
  return 0;
}
/* dest samples rather than bytes (no ambiguity for 16-bit PCM output). */
static inline int cats_g711_decode(const uint8_t *src, size_t count,
                                   unsigned law, int16_t *dst, size_t capacity_samples, size_t *written)
{
  size_t i;
  if (written) * written = 0u;
  if (!src || !written || !count || law > 1u)return -1;
  if (!dst) {
    *written = count;
    return 0;
  }
  if (capacity_samples < count)return -2;
  for (i = 0; i < count; i++)dst[i] = law == CATS_G711_ULAW ?
                                        cats_g711_mulaw_decode_sample(src[i]) : cats_g711_alaw_decode_sample(src[i]);
  *written = count;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_G711_H */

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
#ifndef CATS_G711_API_V1
#define CATS_G711_API_V1

static inline int cats_g711_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  (void)src;
  (void)n;
  if (out) {
    memset(out, 0, sizeof *out);
  }
  return CATS_ERR_UNSUPPORTED;
}

static inline int cats_g711_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)in;
  (void)opt;
  (void)out;
  (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_G711_API_V1 */

/* ==== cats common API (end) ==== */
