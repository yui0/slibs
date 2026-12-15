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
#if !defined(CATS_PCM_SCALAR) && defined(__SSE2__)
#include <emmintrin.h>
#elif !defined(CATS_PCM_SCALAR) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif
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

/* Strip low padding from MSB-aligned PCM and right-align the container.
 * Input is sign-extended to int32 with 'width' occupied bits. */
static inline void cats_pcm_align_valid(int32_t *v, size_t n, unsigned width,
                                        unsigned container, unsigned valid)
{
  if (!valid || valid > container || container > width || width > 32 || valid == width) return;
  size_t i = 0;
  unsigned drop = width - valid, pad = container - valid;
#if !defined(CATS_PCM_SCALAR) && defined(__SSE2__)
  __m128i r = _mm_cvtsi32_si128((int)drop), l = _mm_cvtsi32_si128((int)pad);
  for (; n - i >= 4; i += 4) {
    __m128i x = _mm_loadu_si128((const __m128i *)(v+i));
    _mm_storeu_si128((__m128i *)(v+i), _mm_sll_epi32(_mm_sra_epi32(x, r), l));
  }
#elif !defined(CATS_PCM_SCALAR) && defined(__ARM_NEON)
  int32x4_t r = vdupq_n_s32(-(int)drop), l = vdupq_n_s32((int)pad);
  for (; n - i >= 4; i += 4)
    vst1q_s32(v+i, vshlq_s32(vshlq_s32(vld1q_s32(v+i), r), l));
#endif
  for (; i < n; ++i) v[i] = (int32_t)((uint32_t)(v[i] >> drop) << pad);
}

/* Saturating pack for right-aligned PCM16. */
static inline void cats_pcm_pack_s16(const int32_t *in, size_t n, int16_t *out)
{
  size_t i = 0;
#if !defined(CATS_PCM_SCALAR) && defined(__SSE2__)
  for (; n - i >= 8; i += 8) {
    __m128i a = _mm_loadu_si128((const __m128i *)(in + i));
    __m128i b = _mm_loadu_si128((const __m128i *)(in + i + 4));
    _mm_storeu_si128((__m128i *)(out + i), _mm_packs_epi32(a, b));
  }
#elif !defined(CATS_PCM_SCALAR) && defined(__ARM_NEON)
  for (; n - i >= 8; i += 8)
    vst1q_s16(out + i, vcombine_s16(vqmovn_s32(vld1q_s32(in + i)),
                                    vqmovn_s32(vld1q_s32(in + i + 4))));
#endif
  for (; i < n; i++)
    out[i] = (int16_t)(in[i] > 32767 ? 32767 : in[i] < -32768 ? -32768 : in[i]);
}

static inline void cats_pcm_to_f32(const int32_t *in, size_t n, unsigned bits, float *out)
{
  float k = ldexpf(1.0f, 1 - (int)cats_pcm__bits(bits));
  for (size_t i = 0; i < n; i++) out[i] = (float)in[i] * k;
}

/* 8x peak estimation only. Never resample the playback signal.
 * The caller supplies 31 preceding and 32 following samples per channel. */
enum { CATS_PCM_TAPS = 64, CATS_PCM_PHASES = 8 };
typedef struct cats_pcm_peak_filter {
  double fir[CATS_PCM_PHASES - 1][CATS_PCM_TAPS];
} cats_pcm_peak_filter;

static inline void cats_pcm_peak_init(cats_pcm_peak_filter *f)
{
  const double pi = 3.14159265358979323846;
  for (int p = 1; p < CATS_PCM_PHASES; ++p) {
    double sum = 0;
    for (int k = 0; k < CATS_PCM_TAPS; ++k) {
      double x = k - (CATS_PCM_TAPS / 2 - 1) - (double)p / CATS_PCM_PHASES;
      double a = pi * x / (CATS_PCM_TAPS / 2);
      double w = 0.42 + 0.5 * cos(a) + 0.08 * cos(2 * a);
      f->fir[p-1][k] = w * sin(pi*x) / (pi*x);
      sum += f->fir[p-1][k];
    }
    for (int k = 0; k < CATS_PCM_TAPS; ++k) f->fir[p-1][k] /= sum;
  }
}

static inline double cats_pcm_peak_at(const cats_pcm_peak_filter *f, const double *window, unsigned channels)
{
  double peak = 0;
  for (unsigned c = 0; c < channels; ++c) {
    double a = fabs(window[(CATS_PCM_TAPS / 2 - 1) * channels + c]);
    if (a > peak) peak = a;
    for (int p = 0; p < CATS_PCM_PHASES - 1; ++p) {
      double v = 0;
      for (unsigned k = 0; k < CATS_PCM_TAPS; ++k)
        v += window[k * channels + c] * f->fir[p][k];
      if (fabs(v) > peak) peak = fabs(v);
    }
  }
  return peak;
}

/* Per-channel triangular dither with first-order error feedback.
 * Call only when reducing precision. Zero-initialize on start and seek. */
typedef struct cats_pcm_dither {
  uint32_t seed;
  double error;
} cats_pcm_dither;

static inline int32_t cats_pcm_quantize(double x, unsigned bits, cats_pcm_dither *state, unsigned channel)
{
  double scale = (double)(UINT32_C(1) << (cats_pcm__bits(bits) - 1));
  if (!isfinite(x)) x = 0;
  double v = x * scale;
  if (state && x != 0.0) {
    uint32_t r = state->seed ? state->seed : (channel + 1u) * 0x9e3779b9u;
    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
    int a = (int)(r & 65535);
    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
    state->seed = r;
    v += (a - (int)(r & 65535)) / 65536.0 - state->error;
  }
  double q = floor(v + 0.5);
  if (state) state->error = q >= scale || q < -scale ? 0.0 : q - v;
  return (int32_t)(q >= scale ? scale - 1 : q < -scale ? -scale : q);
}

/* ALSA S24_LE uses the low 24 bits of a four-byte slot. */
static inline void cats_pcm_store_le(uint8_t *p, int32_t sample, unsigned bytes)
{
  uint32_t u = (uint32_t)sample;
  p[0] = (uint8_t)u;
  p[1] = (uint8_t)(u >> 8);
  if (bytes > 2) p[2] = (uint8_t)(u >> 16);
  if (bytes > 3) p[3] = (uint8_t)(u >> 24);
}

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
