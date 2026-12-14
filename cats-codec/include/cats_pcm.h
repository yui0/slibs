/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_pcm.h - sample width conversion for the interleaved int32 PCM every cats_*.h audio decoder returns.
 *
 * A decoder reports its significant width in cats_audio.bits (16, 24, or 32 for float-native codecs:
 * cats_*_stream_open() / cats_*_decode() fill `bits`).  The output stage widens that to whatever it needs:
 *
 *   int32 (bits)  -> int32 full scale   cats_pcm_widen32()       exact, shift left
 *                 -> int64 full scale   cats_pcm_to_i64()        exact, shift left
 *                 -> double, +-1.0      cats_pcm_to_f64()        exact (a double holds every int32)
 *   double +-1.0  -> int32 / int64      cats_pcm_from_f64_i32/i64()  rounded, clipped
 *
 * Full scale means the sample uses the whole signed range of the type, so 16/24/32 bit sources share one
 * scale and bit reduction (dither, noise shaping) can be done once, at the end.
 */
#ifndef CATS_PCM_H
#define CATS_PCM_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Interleaved signed 64 bit PCM, full scale. */
typedef struct cats_audio64 {
  size_t frames;
  unsigned channels, sample_rate, bits;   /* bits = 64 */
  int64_t *pcm;
} cats_audio64;
/* Interleaved double PCM, nominal range +-1.0. */
typedef struct cats_audio_f64 {
  size_t frames;
  unsigned channels, sample_rate;
  double *pcm;
} cats_audio_f64;

static inline unsigned cats_pcm__bits(unsigned bits) { return bits < 1 ? 16u : bits > 32 ? 32u : bits; }

/* in place: `bits` significant bits -> 32 (full scale int32) */
static inline void cats_pcm_widen32(int32_t *pcm, size_t n, unsigned bits)
{
  unsigned sh = 32u - cats_pcm__bits(bits);
  if (!sh) return;
  for (size_t i = 0; i < n; i++)pcm[i] = (int32_t)((uint32_t)pcm[i] << sh);
}
/* `bits` significant bits -> int64 full scale */
static inline void cats_pcm_to_i64(const int32_t *in, size_t n, unsigned bits, int64_t *out)
{
  unsigned sh = 64u - cats_pcm__bits(bits);
  for (size_t i = 0; i < n; i++)out[i] = (int64_t)((uint64_t)(int64_t)in[i] << sh);
}
/* `bits` significant bits -> double, +-1.0 */
static inline void cats_pcm_to_f64(const int32_t *in, size_t n, unsigned bits, double *out)
{
  double k = ldexp(1.0, -(int)(cats_pcm__bits(bits) - 1u));
  for (size_t i = 0; i < n; i++)out[i] = (double)in[i] * k;
}
/* double +-1.0 -> `bits` significant bits int32 (rounded, clipped) */
static inline void cats_pcm_from_f64_i32(const double *in, size_t n, unsigned bits, int32_t *out)
{
  unsigned b = cats_pcm__bits(bits);
  double sc = ldexp(1.0, (int)(b - 1u)), hi = sc - 1.0;
  for (size_t i = 0; i < n; i++) {
    double v = floor(in[i] * sc + 0.5);
    out[i] = (int32_t)(v > hi ? hi : v < -sc ? -sc : v);
  }
}
/* double +-1.0 -> int64 full scale */
static inline void cats_pcm_from_f64_i64(const double *in, size_t n, int64_t *out)
{
  const double sc = 9223372036854775808.0;
  for (size_t i = 0; i < n; i++) {
    double v = in[i] * sc;
    out[i] = v >= sc ? INT64_MAX : v <= -sc ? INT64_MIN : (int64_t)floor(v + 0.5);
  }
}
/* int64 full scale -> double +-1.0 */
static inline void cats_pcm_i64_to_f64(const int64_t *in, size_t n, double *out)
{
  for (size_t i = 0; i < n; i++)out[i] = (double)in[i] * (1.0 / 9223372036854775808.0);
}
/* whole-buffer helpers: malloc the result; free with free(). frames*channels samples. */
static inline int64_t *cats_pcm_i64_alloc(const int32_t *in, size_t n, unsigned bits)
{
  int64_t *o = (int64_t *)malloc(n * sizeof *o + 8);
  if (o)cats_pcm_to_i64(in, n, bits, o);
  return o;
}
static inline double *cats_pcm_f64_alloc(const int32_t *in, size_t n, unsigned bits)
{
  double *o = (double *)malloc(n * sizeof *o + 8);
  if (o)cats_pcm_to_f64(in, n, bits, o);
  return o;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_PCM_H */
