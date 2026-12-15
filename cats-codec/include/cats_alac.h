/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_alac.h - standalone Apple Lossless encoder, C99/C++11.
 * ALAC adaptive prediction/Rice syntax and configuration follow Apple's
 * published reference format. Original C implementation, no codec library.
 * 16/20/24/32-bit, 1..8 channels, 1..384000Hz, packets/M4A/CAF.
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_alac_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_alac_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_alac_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_alac_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossless, in an MP4/M4A container.
 */
#ifndef CATS_ALAC_H
#define CATS_ALAC_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
/* PCM int32_t values are signed, unshifted, within the requested bit depth.
 * scalar_samples counts all interleaved values and must be positive and
 * divisible by channels. For example 16-bit -32768 is supplied as -32768,
 * not left-aligned in int32_t. sample_rate: 1..384000 Hz; channels: 1..8;
 * bit_depth: 16,20,24,32. Every accepted sample value is preserved exactly.
 * frame_length: 0 selects 4096, otherwise 1..16384 sample frames per packet.
 * Short final packets carry their actual length, without priming or padding.
 *
 * Input order for the fixed layouts (converted to ALAC element order here):
 * 1: FC                         2: FL FR
 * 3: FL FR FC                   4: FL FR FC BC
 * 5: FL FR FC BL BR             6: FL FR FC LFE BL BR
 * 7: FL FR FC LFE BL BR BC       8: FL FR FC LFE BL BR FLC FRC
 * B means back, F means front; BC is back center. FLC/FRC are front left/
 * right of center. The eight-channel layout is 7.1 wide. Four is not quad.
 * No other channel mask is implemented by this header. */
typedef struct {
  unsigned sample_rate, channels, bit_depth, frame_length;
} cats_alac_config;
/* Opt-in extended search for the existing _ex encoders. 0/1 are unchanged. */
#define CATS_ALAC_ENCODE_HIGH_SEARCH 2u
#define CATS_ALAC_ENCODE_REFINE_SEARCH 3u
/* v1470: normal adaptive prediction plus optional residual differencing. */
#define CATS_ALAC_ENCODE_CASCADE_SEARCH 4u
/* v1471: jointly optimize candidate byte splits, mix weights, and
 * the standard normal/cascade adaptive predictor portfolio. */
#define CATS_ALAC_ENCODE_JOINT_SEARCH 5u
/* frames counts packets; samples counts PCM frames per channel. A packet with
 * any compressed element contributes to compressed_frames; an entirely raw
 * packet contributes to raw_frames. Their sum equals frames. bytes is the
 * returned payload or complete container length. stats may be NULL. */
typedef struct {
  size_t frames, bytes, compressed_frames, raw_frames, samples;
} cats_alac_stats;
/* Return 0 success, -1 invalid input, -2 allocation/coding failure. Outputs
 * remain untouched on failure. All successful output buffers use free(). */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  unsigned used;
  int bad;
} cats_alac__writer;
static inline void cats_alac__byte(cats_alac__writer *b, unsigned v)
{
  if (b->bad) return;
  if (b->n == b->cap) {
    size_t cap = b->cap ? b->cap : 256;
    uint8_t *p;
    if (cap > SIZE_MAX / 2) {
      b->bad = 1;
      return;
    }
    cap *= 2;
    p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  b->p[b->n++] = (uint8_t)v;
}
static inline void cats_alac__bits(cats_alac__writer *b, uint32_t v, unsigned n)
{
  while (n && !b->bad) {
    unsigned count, shift;
    uint32_t mask;
    if (!b->used) cats_alac__byte(b, 0);
    if (b->bad) return;
    count = 8 - b->used;
    if (count > n) count = n;
    shift = n - count;
    mask = (1u << count) -1;
    b->p[b->n - 1] |= (uint8_t)(((v >> shift)&mask) << (8 - b->used - count));
    b->used = (b->used + count) & 7u;
    n -= count;
  }
}
static inline size_t cats_alac__bitlen(const cats_alac__writer *b)
{
  return b->n * 8 - (b->used ? 8 - b->used : 0);
}
static inline void cats_alac__align(cats_alac__writer *b)
{
  if (b->used) cats_alac__bits(b, 0, 8 - b->used);
}
static inline void cats_alac__be32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}

/* Original ALAC predictor/Rice implementation from the published ALAC syntax.
 * Tables/parameters are described by Apple's Apache-2.0 reference codec.
 * Coefficient order on the wire and here is newest previous sample first.
 * The encoder uses quant=9 and <=21-bit prediction samples after low-byte split.
 */
static inline int64_t cats_alac__floor_shift(int64_t value, unsigned shift)
{
  if (!shift) return value;
  return value >= 0 ? value / (INT64_C(1) << shift) :
         -((-value + (INT64_C(1) << shift) -1) / (INT64_C(1) << shift));
}
static inline int32_t cats_alac__wrap(int64_t value, unsigned width)
{
  uint64_t mask = (UINT64_C(1) << width) -1u;
  uint64_t u = (uint64_t)value & mask;
  int64_t v = (int64_t)u;
  if (u & (UINT64_C(1) << (width - 1))) v -= INT64_C(1) << width;
  return (int32_t)v;
}
static inline int cats_alac__sign(int64_t value)
{
  return (value > 0) - (value < 0);
}

/* Produce exact adaptive prediction errors. coef[] is an in/out working copy
 * of the coefficients serialized in the packet. For order0/31 it is unused.
 * n may be a short tail; no warm-up access goes beyond n. */
static void cats_alac__predict(const int32_t *src, int32_t *res, size_t n,
                               unsigned order, int16_t *coef, unsigned quant, unsigned width)
{
  size_t i;
  if (!n) return;
  res[0] = src[0];
  if (order == 0) {
    for (i = 1; i < n; i++) res[i] = src[i];
    return;
  }
  if (order == 31) {
    for (i = 1; i < n; i++) res[i] = cats_alac__wrap((int64_t)src[i] - src[i - 1], width);
    return;
  }
  for (i = 1; i < n && i <= order; i++)
    res[i] = cats_alac__wrap((int64_t)src[i] - src[i - 1], width);
  for (; i < n; i++) {
    int64_t sum = 0, base = src[i - order - 1], remaining;
    unsigned j;
    int sign;
    for (j = 0; j < order; j++) sum += (int64_t)coef[j] * (src[i - 1 - j] - base);
    sum = cats_alac__floor_shift(sum + (INT64_C(1) << (quant - 1)), quant);
    res[i] = cats_alac__wrap((int64_t)src[i] - base - sum, width);
    remaining = res[i];
    sign = cats_alac__sign(remaining);
    for (j = order; j > 0 && remaining * sign > 0; j--) {
      unsigned k = j - 1;
      int64_t d = base - src[i - 1 - k];
      int adjustment = sign * cats_alac__sign(d);
      coef[k] = (int16_t)cats_alac__wrap((int64_t)coef[k] - adjustment, 16);
      remaining -= (int64_t)(order - k) *
                   cats_alac__floor_shift((int64_t)adjustment * d, quant);
    }
  }
}

static inline unsigned cats_alac__log2(uint32_t v)
{
  unsigned n = 0;
  while (v > 1) {
    v >>= 1;
    ++n;
  }
  return n;
}
/* Golomb divisor 2^k-1 with a truncated binary remainder; escape is nine
 * one-bits followed directly by the fixed-width value, without a zero bit. */
static void cats_alac__rice_scalar(cats_alac__writer *b, uint32_t x,
                                   unsigned k, unsigned width)
{
  uint32_t m = (UINT32_C(1) << k) -1u, q = x / m, r = x % m;
  unsigned i;
  if (q >= 9) {
    cats_alac__bits(b, 511, 9);
    cats_alac__bits(b, x, width);
    return;
  }
  for (i = 0; i < q; i++) cats_alac__bits(b, 1, 1);
  cats_alac__bits(b, 0, 1);
  if (!r) cats_alac__bits(b, 0, k - 1);
  else cats_alac__bits(b, r + 1, k);
}

/* Cookie defaults: history multiplier40, initial history10, Rice limit14.
 * Packet pbFactor4 makes the effective history multiplier40.
 * Return -1 for a very narrow Apple/FFmpeg history-clamp discrepancy after
 * zero runs; the caller discards this candidate or uses a raw element.
 * Writer allocation failure is reported independently through b->bad. */
static int cats_alac__rice(cats_alac__writer *b, const int32_t *res,
                           size_t n, unsigned width, unsigned mult)
{
  uint32_t history = 10, modifier = 0;
  size_t i = 0;
  while (i < n) {
    int64_t v = res[i++];
    uint32_t folded = (uint32_t)(v < 0 ? (-v * 2 - 1) : v * 2);
    uint32_t code;
    unsigned k = cats_alac__log2((history >> 9) +3);
    if (k > 14) k = 14;
    if ((modifier && folded == 65536) || folded < modifier) return -1;
    code = folded - modifier;
    cats_alac__rice_scalar(b, code, k, width);
    if (folded > 65535) history = 65535;
    else history += folded * mult - ((history * mult) >> 9);
    modifier = 0;
    if (history < 128 && i < n) {
      size_t first = i;
      unsigned run;
      while (i < n && res[i] == 0 && i - first < 65535) ++i;
      run = (unsigned)(i - first);
      k = history ? 7 - cats_alac__log2(history) + ((history + 16) >> 6) : 8;
      if (k > 14) k = 14;
      cats_alac__rice_scalar(b, run, k, 16);
      modifier = run < 65535;
      history = 0;
    }
  }
  return 0;
}

typedef struct {
  unsigned order, quant, pb;
  int16_t coeff[32];
  size_t bits;
  unsigned mode;
} cats_alac__filter;

/* Autocorrelation and Levinson recursion select an initial predictor only.
 * ALAC's integer adaptive predictor determines the actual reversible stream.
 * Mean removal and a small diagonal regularizer keep quiet/tonal data stable. */
static void cats_alac__lpc(const int32_t *src, unsigned n, unsigned order, unsigned quant, int16_t out[8])
{
  double r[9] = {0}, a[9] = {0}, old[9], mean = 0, error;
  unsigned i, j, k;
  for (i = 0; i < n; i++) mean += src[i];
  mean /= n;
  for (k = 0; k <= order; k++)
    for (i = k; i < n; i++) r[k] += ((double)src[i] - mean) * ((double)src[i - k] - mean);
  memset(out, 0, 8 * sizeof(*out));
  if (r[0] < 1) {
    out[0] = (int16_t)(1u << quant);
    return;
  }
  error = r[0] * 1.000001;
  for (i = 1; i <= order; i++) {
    double c = r[i];
    for (j = 1; j < i; j++) c -= a[j] * r[i - j];
    c /= error;
    if (c > 0.999) c = 0.999;
    if (c < -0.999) c = -0.999;
    memcpy(old, a, sizeof(a));
    a[i] = c;
    for (j = 1; j < i; j++) a[j] = old[j] - c * old[i - j];
    error *= 1 - c * c;
    if (error < r[0] * 1e-9) error = r[0] * 1e-9;
  }
  for (i = 0; i < order; i++) {
    double v = a[i + 1] * (1u << quant);
    if (v > 8191) v = 8191;
    if (v < -8192) v = -8192;
    out[i] = (int16_t)(v + (v < 0 ? -0.5 : 0.5));
  }
}

static int cats_alac__choose_filter(const int32_t *src, int32_t *res, unsigned n,
                                    unsigned width, cats_alac__writer *trial, cats_alac__filter *best)
{
  static const unsigned orders[7] = {0, 1, 2, 4, 8, 4, 8};
  unsigned c;
  best->mode = 0;
  best->bits = SIZE_MAX;
  best->order = 0;
  best->quant = 9;
  best->pb = 4;
  memset(best->coeff, 0, sizeof(best->coeff));
  for (c = 0; c < 7; c++) {
    unsigned order = orders[c];
    int16_t seed[8] = {0}, work[8];
    size_t cost;
    int rc;
    if (order >= n) continue;
    if (c == 1) seed[0] = 512;
    else if (c == 2) {
      seed[0] = 1024;
      seed[1] = -512;
    } else if (c == 3 || c == 4) cats_alac__lpc(src, n, order, 9, seed);
    else if (c >= 5) {
      seed[0] = 1216;
      seed[1] = -928;
      seed[2] = -64;
    }
    memcpy(work, seed, sizeof(work));
    cats_alac__predict(src, res, n, order, work, 9, width);
    trial->n = 0;
    trial->used = 0;
    rc = cats_alac__rice(trial, res, n, width, 40);
    if (trial->bad) return -2;
    if (rc) continue;
    cost = cats_alac__bitlen(trial) +16 * order;
    if (cost < best->bits) {
      best->bits = cost;
      best->order = order;
      memcpy(best->coeff, seed, sizeof(seed));
    }
  }
  return 0;
}

/* v1412: additional LPC seeds and entropy adaptation. The legacy search is
 * retained as a candidate; exact serialized bit counts decide the winner.
 * A candidate with overflowing 32-bit predictor arithmetic is rejected to
 * keep the new paths interoperable with fixed-width reference decoders. */
static int cats_alac__predict_safe(const int32_t *src, int32_t *res, unsigned n,
                                   unsigned order, int16_t *coef, unsigned quant, unsigned width)
{
  unsigned i, j;
  if (!n)return -1;
  res[0] = src[0];
  if (!order) {
    for (i = 1; i < n; i++)res[i] = src[i];
    return 0;
  }
  if (order == 31) {
    for (i = 1; i < n; i++)res[i] = cats_alac__wrap((int64_t)src[i] - src[i - 1], width);
    return 0;
  }
  for (i = 1; i < n && i <= order; i++)res[i] = cats_alac__wrap((int64_t)src[i] - src[i - 1], width);
  for (; i < n; i++) {
    int64_t base = src[i - order - 1], sum = 0, remaining;
    int sign;
    for (j = 0; j < order; j++)sum += (int64_t)coef[j] * ((int64_t)src[i - 1 - j] - base);
    if (sum < INT32_MIN || sum > INT32_MAX - (INT64_C(1) << (quant - 1)))return -1;
    sum = cats_alac__floor_shift(sum + (INT64_C(1) << (quant - 1)), quant);
    res[i] = cats_alac__wrap((int64_t)src[i] - base - sum, width);
    remaining = res[i];
    sign = cats_alac__sign(remaining);
    for (j = order; j > 0 && remaining * sign > 0; j--) {
      unsigned k = j - 1;
      int64_t d = base - src[i - 1 - k];
      int adjustment = sign * cats_alac__sign(d);
      if (d < INT32_MIN || d > INT32_MAX || adjustment * d > INT32_MAX)return -1;
      coef[k] = (int16_t)cats_alac__wrap((int64_t)coef[k] - adjustment, 16);
      remaining -= (int64_t)(order - k) * cats_alac__floor_shift((int64_t)adjustment * d, quant);
      if (remaining < INT32_MIN || remaining > INT32_MAX)return -1;
    }
  }
  return 0;
}
/* Exact bit count, without writing trial entropy payloads. */
static size_t cats_alac__scalar_cost(uint32_t x, unsigned k, unsigned width)
{
  uint32_t m = (1u << k) -1, q = x / m;
  return q >= 9 ? 9 + width : q + k + (x % m != 0);
}
static size_t cats_alac__rice_cost(const int32_t *res, unsigned n, unsigned width, unsigned mult)
{
  uint32_t history = 10, modifier = 0;
  unsigned i = 0;
  size_t cost = 0;
  while (i < n) {
    int64_t v = res[i++];
    uint32_t x = (uint32_t)(v < 0 ? -v * 2 - 1 : v * 2);
    unsigned k = cats_alac__log2((history >> 9) +3);
    if (k > 14)k = 14;
    if ((modifier && x == 65536) || x < modifier)return SIZE_MAX;
    cost += cats_alac__scalar_cost(x - modifier, k, width);
    if (x > 65535)history = 65535;
    else history += x * mult - ((history * mult) >> 9);
    modifier = 0;
    if (history < 128 && i < n) {
      unsigned first = i, run;
      while (i < n && !res[i] && i - first < 65535)i++;
      run = i - first;
      k = history ? 7 - cats_alac__log2(history) + ((history + 16) >> 6) : 8;
      if (k > 14)k = 14;
      cost += cats_alac__scalar_cost(run, k, 16);
      modifier = run < 65535;
      history = 0;
    }
  }
  return cost;
}
static int cats_alac__choose_enhanced(const int32_t *src, int32_t *res, unsigned n,
                                      unsigned width, cats_alac__writer *trial, cats_alac__filter *best)
{
  unsigned c, quant, pb, order;
  (void)trial;
  /* Baseline seeds followed by additional Levinson orders. */
  static const unsigned orders[] = {0, 1, 2, 4, 8, 4, 8, 1, 2, 3, 5, 6, 7};
  best->mode = 0;
  best->bits = SIZE_MAX;
  best->order = 0;
  best->quant = 9;
  best->pb = 4;
  memset(best->coeff, 0, sizeof(best->coeff));
  for (c = 0; c < sizeof(orders) / sizeof(orders[0]); c++) {
    order = orders[c];
    if (order >= n)continue;
    for (quant = 5; quant <= 11; quant += 2) {
      int16_t seed[8] = {0}, work[8];
      if (!order && quant != 9)continue;
      if (c == 1)seed[0] = (int16_t)(1u << quant);
      else if (c == 2) {
        seed[0] = (int16_t)(2u << quant);
        seed[1] = -(int16_t)(1u << quant);
      } else if (c == 5 || c == 6) {
        seed[0] = (int16_t)(1216 * (1u << quant) / 512);
        seed[1] = (int16_t)(-928 * (int)(1u << quant) / 512);
        seed[2] = (int16_t)(-64 * (int)(1u << quant) / 512);
      } else if (order)cats_alac__lpc(src, n, order, quant, seed);
      memcpy(work, seed, sizeof(work));
      if (cats_alac__predict_safe(src, res, n, order, work, quant, width))continue;
      for (pb = 1; pb <= 7; pb++) {
        size_t cost = cats_alac__rice_cost(res, n, width, pb * 10);
        if (cost == SIZE_MAX)continue;
        cost += 16 * order;
        if (cost < best->bits) {
          best->bits = cost;
          best->order = order;
          best->quant = quant;
          best->pb = pb;
          memcpy(best->coeff, seed, sizeof(seed));
        }
      }
    }
  }
  return 0;
}
/* v1468: reuse one autocorrelation/Levinson pass to construct initial
 * coefficients for every order up to 30. The serialized predictor remains the
 * ordinary adaptive ALAC FIR, not a new bitstream mode. Exact Rice costs include
 * the complete coefficient table. Retain the complete enhanced-mode winner. */
/* The mode-15 inverse integrates the entropy residual before the ordinary
 * adaptive predictor. Invert that step modulo the serialized sample width.
 * Traverse backwards so the first residual is preserved and no copy is needed. */
static void cats_alac__difference_residual(int32_t *res, unsigned n, unsigned width)
{
  unsigned i;
  for (i = n; i > 1; i--)res[i - 1] = cats_alac__wrap((int64_t)res[i - 1] - res[i - 2], width);
}
static void cats_alac__high_trial_mode(const int32_t *src, int32_t *res, unsigned n,
                                       unsigned width, unsigned order, unsigned quant, const int16_t seed[32], unsigned mode, cats_alac__filter *best)
{
  int16_t work[32];
  unsigned pb;
  memcpy(work, seed, sizeof(work));
  if (cats_alac__predict_safe(src, res, n, order, work, quant, width))return;
  if (mode == 15)cats_alac__difference_residual(res, n, width);
  for (pb = 1; pb <= 7; pb++) {
    size_t cost = cats_alac__rice_cost(res, n, width, pb * 10);
    if (cost == SIZE_MAX)continue;
    cost += 16u * order;
    if (cost < best->bits) {
      best->bits = cost;
      best->mode = mode;
      best->order = order;
      best->quant = quant;
      best->pb = pb;
      memcpy(best->coeff, seed, sizeof(best->coeff));
    }
  }
}
static void cats_alac__scan_high(const int32_t *src, int32_t *res, unsigned n,
                                 unsigned width, unsigned mode, cats_alac__filter *best)
{
  double r[31] = {0}, a[31] = {0}, prev[31], mean = 0, error;
  unsigned i, j, k, order, quant, max_order = n > 30 ? 30 : n - 1;
  int16_t seed[32] = {0};
  if (mode == 15) {
    /* Pure first difference, double difference and fixed polynomial
     * seeds are also useful when autocorrelation is ill-conditioned. */
    cats_alac__high_trial_mode(src, res, n, width, 0, 9, seed, mode, best);
    if (n > 1) {
      seed[0] = 512;
      cats_alac__high_trial_mode(src, res, n, width, 1, 9, seed, mode, best);
    }
    if (n > 2) {
      seed[0] = 1024;
      seed[1] = -512;
      cats_alac__high_trial_mode(src, res, n, width, 2, 9, seed, mode, best);
    }
    if (n > 3) {
      seed[0] = 1536;
      seed[1] = -1536;
      seed[2] = 512;
      cats_alac__high_trial_mode(src, res, n, width, 3, 9, seed, mode, best);
    }
    memset(seed, 0, sizeof(seed));
  }
  if (n > 31)cats_alac__high_trial_mode(src, res, n, width, 31, 9, seed, mode, best);
  if (!max_order)return;
  for (i = 0; i < n; i++)mean += src[i];
  mean /= n;
  for (k = 0; k <= max_order; k++)for (i = k; i < n; i++)r[k] += ((double)src[i] - mean) * ((double)src[i - k] - mean);
  if (r[0] < 1)return;
  error = r[0] * 1.000001;
  for (order = 1; order <= max_order; order++) {
    double c = r[order];
    for (j = 1; j < order; j++)c -= a[j] * r[order - j];
    c /= error;
    if (c > 0.999)c = 0.999;
    if (c < -0.999)c = -0.999;
    memcpy(prev, a, sizeof(a));
    a[order] = c;
    for (j = 1; j < order; j++)a[j] = prev[j] - c * prev[order - j];
    error *= 1 - c * c;
    if (error < r[0] * 1e-9)error = r[0] * 1e-9;
    /* A wider coefficient precision grid for short predictors; high-order
     * predictors use a bounded grid (five precisions). */
    for (quant = order <= 8 ? 4u : 5u; quant <= 13; quant += order <= 8 ? 1u : 2u) {
      memset(seed, 0, sizeof(seed));
      for (j = 0; j < order; j++) {
        double v = a[j + 1] * (1u << quant);
        if (v > 32767)v = 32767;
        if (v < -32768)v = -32768;
        seed[j] = (int16_t)(v + (v < 0 ? -0.5 : 0.5));
      }
      cats_alac__high_trial_mode(src, res, n, width, order, quant, seed, mode, best);
    }
  }
}
static int cats_alac__choose_high(const int32_t *src, int32_t *res, unsigned n,
                                  unsigned width, cats_alac__writer *trial, cats_alac__filter *best)
{
  if (cats_alac__choose_enhanced(src, res, n, width, trial, best))return -2;
  cats_alac__scan_high(src, res, n, width, 0, best);
  return 0;
}
/* Refine only the winning predictor for each selected element channel.
 * Re-evaluate the actual adaptive predictor and Rice bit count for every
 * coefficient perturbation, including entropy adaptation. Coordinate descent
 * cannot worsen the retained high-search candidate; all coefficients remain
 * signed 16-bit and all emitted syntax is the existing ALAC syntax. */
static void cats_alac__refine_filter(const int32_t *src, int32_t *res, unsigned n,
                                     unsigned width, cats_alac__filter *best)
{
  unsigned pass, k, order = best->order, quant = best->quant;
  if (!order || order == 31 || best->bits == SIZE_MAX)return;
  for (pass = 0; pass < 2; pass++) {
    int step = pass ? 1 : 1 << (quant > 8 ? quant - 8 : 0);
    if (pass && quant <= 8)break;
    for (k = 0; k < order; k++) {
      int16_t seed[32];
      int base = best->coeff[k], sign;
      memcpy(seed, best->coeff, sizeof(seed));
      for (sign = -1; sign <= 1; sign += 2) {
        int v = base + sign * step;
        if (v < INT16_MIN || v > INT16_MAX)continue;
        seed[k] = (int16_t)v;
        cats_alac__high_trial_mode(src, res, n, width, order, quant, seed, best->mode, best);
      }
    }
  }
}
/* Refine a normal candidate, then compare mode 15 using exactly the
 * same entropy model. A strict comparison retains the original candidate. */
static void cats_alac__cascade_filter(const int32_t *src, int32_t *res, unsigned n,
                                      unsigned width, cats_alac__filter *best)
{
  cats_alac__filter candidate;
  cats_alac__refine_filter(src, res, n, width, best);
  candidate = *best;
  cats_alac__high_trial_mode(src, res, n, width, best->order, best->quant, best->coeff, 15, &candidate);
  cats_alac__scan_high(src, res, n, width, 15, &candidate);
  if (candidate.mode == 15) {
    cats_alac__refine_filter(src, res, n, width, &candidate);
    if (candidate.bits < best->bits) * best = candidate;
  }
}
/* Mode 5 adds all odd 1/32 weights to the prior grid. The existing 0..17
 * indices and their emitted syntax remain unchanged. At most 24 source
 * bits enter a stereo mix, so the inverse product by <=31 fits int32. */
static unsigned cats_alac__mix_shift(unsigned mode)
{
  return mode >= 18 ? 5 : mode >= 10 ? 4 : mode == 1 ? 1 : mode > 2 ? 3 : 0;
}
static unsigned cats_alac__mix_weight(unsigned mode)
{
  return mode >= 18 ? 2 * (mode - 18) +1 : mode >= 10 ? 2 * (mode - 10) +1 : mode > 2 ? mode - 2 : mode ? 1 : 0;
}
static void cats_alac__mix(const int32_t *l, const int32_t *r, int32_t *u, int32_t *v,
                           unsigned n, unsigned mode)
{
  unsigned i;
  for (i = 0; i < n; i++) {
    if (mode) {
      int32_t side = l[i] - r[i];
      u[i] = mode == 2 ? l[i] : (int32_t)(r[i] + cats_alac__floor_shift((int64_t)side * cats_alac__mix_weight(mode), cats_alac__mix_shift(mode)));
      v[i] = side;
    } else {
      u[i] = l[i];
      v[i] = r[i];
    }
  }
}

/* Encode one SCE/CPE body. buf holds six frame_length int32_t scratch arrays.
 * Element type and instance tag are emitted by the packet loop. */
static int cats_alac__element(cats_alac__writer *out, cats_alac__writer *trial,
                              const int32_t *pcm, unsigned stride, unsigned left, unsigned right, unsigned pair,
                              unsigned n, unsigned frame_length, unsigned depth, int32_t *buf, unsigned *compressed, unsigned enhanced)
{
  int32_t *l = buf,*r = l + frame_length,*u = r + frame_length,*v = u + frame_length,*res = v + frame_length;
  cats_alac__filter best[2], current[2], side_filter;
  unsigned default_shift = depth == 32 ? 16 : depth >= 24 ? 8 : 0, shift, width;
  unsigned mode, best_mode = 0, best_shift = default_shift, si, i, k, ch = pair + 1;
  static const unsigned shifts[] = {0, 8, 16};
  size_t best_cost = SIZE_MAX, raw_cost = (size_t)n * depth * ch;
  memset(best, 0, sizeof(best));
  memset(current, 0, sizeof(current));
  for (si = 0; si < (enhanced ? 3u : 1u); si++) {
    shift = enhanced ? shifts[si] : default_shift;
    if (shift > default_shift || depth - shift + pair > 32)continue;
    width = depth - shift + pair;
    for (i = 0; i < n; i++) {
      l[i] = (int32_t)cats_alac__floor_shift(pcm[(size_t)i * stride + left], shift);
      r[i] = pair ? (int32_t)cats_alac__floor_shift(pcm[(size_t)i * stride + right], shift) : 0;
    }
    for (mode = 0; mode < (pair ? (enhanced == CATS_ALAC_ENCODE_JOINT_SEARCH ? 34u : enhanced >= CATS_ALAC_ENCODE_HIGH_SEARCH ? 18u : enhanced ? 10u : 3u) : 1u); mode++) {
      size_t cost = 16 + ch * 16 + (size_t)n * shift * ch;
      int good = 1;
      if (enhanced && mode == 6)continue; /* duplicate half weight */
      cats_alac__mix(l, r, u, v, n, mode);
      for (k = 0; k < ch; k++) {
        if (enhanced && k == 1 && mode > 1)current[k] = side_filter;
        else if ((enhanced >= CATS_ALAC_ENCODE_HIGH_SEARCH) ? cats_alac__choose_high(k ? v : u, res, n, width, trial, &current[k]) :
                 enhanced ? cats_alac__choose_enhanced(k ? v : u, res, n, width, trial, &current[k]) : cats_alac__choose_filter(k ? v : u, res, n, width, trial, &current[k]))return -2;
        /* Cost the complete refined/cascade candidate before
         * choosing its mix and split. Reuse the identical side signal. */
        if (enhanced == CATS_ALAC_ENCODE_JOINT_SEARCH && !(k == 1 && mode > 1))
          cats_alac__cascade_filter(k ? v : u, res, n, width, &current[k]);
        if (enhanced && k == 1 && mode == 1)side_filter = current[k];
        if (current[k].bits == SIZE_MAX)good = 0;
        else cost += current[k].bits;
      }
      if (good && cost < best_cost) {
        best_cost = cost;
        best_mode = mode;
        best_shift = shift;
        memcpy(best, current, sizeof(best));
      }
    }
  }
  shift = best_shift;
  width = depth - shift + pair;
  for (i = 0; i < n; i++) {
    l[i] = (int32_t)cats_alac__floor_shift(pcm[(size_t)i * stride + left], shift);
    r[i] = pair ? (int32_t)cats_alac__floor_shift(pcm[(size_t)i * stride + right], shift) : 0;
  }
  if ((enhanced == CATS_ALAC_ENCODE_REFINE_SEARCH || enhanced == CATS_ALAC_ENCODE_CASCADE_SEARCH) && best_cost != SIZE_MAX) {
    cats_alac__mix(l, r, u, v, n, best_mode);
    for (k = 0; k < ch; k++) {
      size_t before = best[k].bits;
      const int32_t *src = k ? v : u;
      if (enhanced == CATS_ALAC_ENCODE_CASCADE_SEARCH)
        cats_alac__cascade_filter(src, res, n, width, &best[k]);
      else cats_alac__refine_filter(src, res, n, width, &best[k]);
      best_cost -= before - best[k].bits;
    }
  }
  /* FFmpeg rejects 33-bit CPE arithmetic before inspecting raw mode.
   * For 32-bit CPEs retain the shifted compressed path. Independent/order0
   * is always available and reversible, although noise can expand. */
  if ((best_cost >= raw_cost && !(pair && depth == 32)) || best_cost == SIZE_MAX) {
    if (pair && depth == 32) return -2;
    cats_alac__bits(out, 0, 12);
    cats_alac__bits(out, (n != frame_length ? 8u : 0u) | 1u, 4);
    if (n != frame_length) cats_alac__bits(out, n, 32);
    for (i = 0; i < n; i++) {
      cats_alac__bits(out, (uint32_t)pcm[(size_t)i * stride + left], depth);
      if (pair) cats_alac__bits(out, (uint32_t)pcm[(size_t)i * stride + right], depth);
    }
    *compressed = 0;
    return out->bad ? -2 : 0;
  }
  cats_alac__bits(out, 0, 12);
  cats_alac__bits(out, (n != frame_length ? 8u : 0u) | (shift / 8u << 1), 4);
  if (n != frame_length) cats_alac__bits(out, n, 32);
  cats_alac__bits(out, cats_alac__mix_shift(best_mode), 8);
  cats_alac__bits(out, cats_alac__mix_weight(best_mode), 8);
  for (k = 0; k < ch; k++) {
    cats_alac__bits(out, (best[k].mode << 4) | best[k].quant, 8);
    cats_alac__bits(out, (best[k].pb << 5) | best[k].order, 8);
    for (i = 0; i < best[k].order; i++) cats_alac__bits(out, (uint16_t)best[k].coeff[i], 16);
  }
  if (shift) for (i = 0; i < n; i++) {
      cats_alac__bits(out, (uint32_t)pcm[(size_t)i * stride + left], shift);
      if (pair) cats_alac__bits(out, (uint32_t)pcm[(size_t)i * stride + right], shift);
    }
  cats_alac__mix(l, r, u, v, n, best_mode);
  for (k = 0; k < ch; k++) {
    int16_t coeff[32];
    memcpy(coeff, best[k].coeff, sizeof(coeff));
    if ((enhanced >= CATS_ALAC_ENCODE_HIGH_SEARCH)) {
      if (cats_alac__predict_safe(k ? v : u, res, n, best[k].order, coeff, best[k].quant, width))return -2;
    } else cats_alac__predict(k ? v : u, res, n, best[k].order, coeff, best[k].quant, width);
    if (best[k].mode == 15)cats_alac__difference_residual(res, n, width);
    if (cats_alac__rice(out, res, n, width, best[k].pb * 10)) return -2;
  }
  *compressed = 1;
  return out->bad ? -2 : 0;
}

/* Internal common packetizer. PCM uses canonical WAVE speaker order;
 * the channel map below converts to ALAC's serialized element order. */
static int cats_alac__packets(const int32_t *pcm, size_t scalar_samples,
                              const cats_alac_config *cfg, uint8_t **payload, size_t *payload_bytes,
                              uint32_t **packet_sizes, size_t *packet_count, uint8_t cookie24[24], cats_alac_stats *stats, unsigned enhanced)
{
  static const uint8_t map[8][8] = {
    {0}, {0, 1}, {2, 0, 1}, {2, 0, 1, 3}, {2, 0, 1, 3, 4}, {2, 0, 1, 4, 5, 3},
    {2, 0, 1, 4, 5, 6, 3}, {2, 6, 7, 0, 1, 4, 5, 3}
  };
  static const uint8_t pairs[8][5] = {
    {0}, {1}, {0, 1}, {0, 1, 0}, {0, 1, 1}, {0, 1, 1, 0}, {0, 1, 1, 0, 0}, {0, 1, 1, 1, 0}
  };
  cats_alac__writer out = {NULL, 0, 0, 0, 0}, trial = {NULL, 0, 0, 0, 0};
  cats_alac_stats st = {0, 0, 0, 0, 0};
  uint8_t cookie[24] = {0};
  uint32_t *sizes = NULL, max_size = 0;
  int32_t *scratch = NULL;
  size_t frames, count, at = 0, i;
  unsigned fl, ch, depth;
  int rc = -2;
  if (!pcm || !cfg || !scalar_samples || !payload || !payload_bytes ||
      !packet_sizes || !packet_count || !cookie24 || enhanced > CATS_ALAC_ENCODE_JOINT_SEARCH || scalar_samples > SIZE_MAX / sizeof(*pcm)) return -1;
  ch = cfg->channels;
  depth = cfg->bit_depth;
  fl = cfg->frame_length ? cfg->frame_length : 4096;
  if (!ch || ch > 8 || !cfg->sample_rate || cfg->sample_rate > 384000 ||
      (depth != 16 && depth != 20 && depth != 24 && depth != 32) || fl > 16384 ||
      scalar_samples % ch) return -1;
  frames = scalar_samples / ch;
  count = frames / fl + (frames % fl != 0);
  if (count > SIZE_MAX / sizeof(*sizes)) return -1;
  if (depth < 32) {
    int32_t limit = (int32_t)(UINT32_C(1) << (depth - 1));
    for (i = 0; i < scalar_samples; i++) if (pcm[i] < -limit || pcm[i] >= limit) return -1;
  }
  sizes = (uint32_t*)malloc(count * sizeof(*sizes));
  scratch = (int32_t*)malloc((size_t)fl * 6 * sizeof(*scratch));
  if (!sizes || !scratch) goto done;
  for (i = 0; i < count; i++) {
    unsigned n = frames - at < fl ? (unsigned)(frames - at) : fl;
    unsigned c = 0, e = 0, mono_tag = 0, pair_tag = 0, has_compressed = 0;
    size_t start = out.n;
    while (c < ch) {
      unsigned pair = pairs[ch - 1][e++], compressed;
      cats_alac__bits(&out, pair ? 1 : 0, 3);
      cats_alac__bits(&out, pair ? pair_tag++ : mono_tag++, 4);
      if (cats_alac__element(&out, &trial, pcm + at * ch, ch, map[ch - 1][c],
                             pair ? map[ch - 1][c + 1] : 0, pair, n, fl, depth, scratch, &compressed, enhanced)) goto done;
      has_compressed |= compressed;
      c += 1 + pair;
    }
    cats_alac__bits(&out, 7, 3);
    cats_alac__align(&out);
    if (out.bad || out.n - start > UINT32_MAX) goto done;
    sizes[i] = (uint32_t)(out.n - start);
    if (sizes[i] > max_size) max_size = sizes[i];
    st.compressed_frames += has_compressed != 0;
    st.raw_frames += has_compressed == 0;
    at += n;
  }
  cats_alac__be32(cookie, fl);
  cookie[4] = 0;
  cookie[5] = (uint8_t)depth;
  cookie[6] = 40;
  cookie[7] = 10;
  cookie[8] = 14;
  cookie[9] = (uint8_t)ch;
  cookie[10] = 0;
  cookie[11] = 255;
  cats_alac__be32(cookie + 12, max_size);
  cats_alac__be32(cookie + 16, 0); /* unknown average bit rate */
  cats_alac__be32(cookie + 20, cfg->sample_rate);
  st.frames = count;
  st.bytes = out.n;
  st.samples = frames;
  *payload = out.p;
  *payload_bytes = out.n;
  *packet_sizes = sizes;
  *packet_count = count;
  memcpy(cookie24, cookie, 24);
  if (stats) *stats = st;
  out.p = NULL;
  sizes = NULL;
  rc = 0;
done:
  free(out.p);
  free(trial.p);
  free(sizes);
  free(scratch);
  return rc;
}

/* Elementary packets for custom containers. Caller frees both returned arrays.
 * The complete 24-byte ALACSpecificConfig cookie is required for decoding. */
static inline int cats_alac_encode_packets(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **payload, size_t *payload_bytes,
    uint32_t **packet_sizes, size_t *packet_count, uint8_t cookie24[24], cats_alac_stats *stats)
{
  return cats_alac__packets(pcm, scalar_samples, cfg, payload, payload_bytes,
                            packet_sizes, packet_count, cookie24, stats, 0);
}

/* ALAC containers: ISO BMFF/M4A and Core Audio Format. Original C code.
 * Configuration and channel-layout atoms follow Apple's ALAC Magic Cookie
 * Description; CAF chunks follow the Apple Core Audio Format specification.
 * M4A uses a v2 sound description above 65535 Hz to preserve the full rate.
 * The encoder packetizer produces actual final-packet samples, without pad. */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_alac__container;

static inline void cats_alac__cput(cats_alac__container *b, const void *src, size_t n)
{
  size_t need, cap;
  uint8_t *p;
  if (b->bad || !n) return;
  if (n > SIZE_MAX - b->n) {
    b->bad = 1;
    return;
  }
  need = b->n + n;
  if (need > b->cap) {
    cap = b->cap ? b->cap : 512;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        cap = need;
        break;
      }
      cap *= 2;
    }
    p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  memcpy(b->p + b->n, src, n);
  b->n = need;
}
static inline void cats_alac__cbe(cats_alac__container *b, uint64_t v, unsigned n)
{
  uint8_t a[8];
  unsigned i;
  for (i = 0; i < n; i++) a[n - 1 - i] = (uint8_t)(v >> (i * 8));
  cats_alac__cput(b, a, n);
}
static inline void cats_alac__czero(cats_alac__container *b, unsigned n)
{
  static const uint8_t zeros[32] = {0};
  while (n) {
    unsigned k = n > 32 ? 32 : n;
    cats_alac__cput(b, zeros, k);
    n -= k;
  }
}
static inline size_t cats_alac__cbox(cats_alac__container *b, const char *type)
{
  size_t at = b->n;
  cats_alac__cbe(b, 0, 4);
  cats_alac__cput(b, type, 4);
  return at;
}
static inline void cats_alac__cend(cats_alac__container *b, size_t at)
{
  size_t n;
  unsigned i;
  if (b->bad) return;
  n = b->n - at;
  if (n < 8 || n > UINT32_MAX) {
    b->bad = 1;
    return;
  }
  for (i = 0; i < 4; i++) b->p[at + i] = (uint8_t)(n >> (24 - 8 * i));
}
static inline size_t cats_alac__cchunk(cats_alac__container *b, const char *type)
{
  size_t at = b->n;
  cats_alac__cput(b, type, 4);
  cats_alac__cbe(b, 0, 8);
  return at;
}
static inline void cats_alac__cchunk_end(cats_alac__container *b, size_t at)
{
  uint64_t n;
  unsigned i;
  if (b->bad) return;
  n = (uint64_t)(b->n - at - 12);
  if (n > INT64_MAX) {
    b->bad = 1;
    return;
  }
  for (i = 0; i < 8; i++) b->p[at + 4 + i] = (uint8_t)(n >> (56 - 8 * i));
}
/* Exact IEEE-754 binary64 representation of the positive integer sample rate,
 * constructed with integer operations and independent of host float format. */
static inline uint64_t cats_alac__crate(unsigned rate)
{
  unsigned exponent = 0, t = rate;
  while (t > 1) {
    t >>= 1;
    ++exponent;
  }
  return ((uint64_t)(exponent + 1023) << 52) |
         ((uint64_t)(rate - (1u << exponent)) << (52 - exponent));
}
static inline uint32_t cats_alac__ctag(unsigned channels)
{
  static const unsigned tags[8] = {100, 101, 113, 116, 120, 124, 142, 127};
  return ((uint32_t)tags[channels - 1] << 16) | channels;
}
static inline void cats_alac__cmatrix(cats_alac__container *b)
{
  unsigned i;
  for (i = 0; i < 9; i++) cats_alac__cbe(b, i == 0 || i == 4 ? 0x10000 : i == 8 ? 0x40000000 : 0, 4);
}
static inline void cats_alac__cvar(cats_alac__container *b, uint32_t value)
{
  uint8_t out[5];
  unsigned n = 1, i;
  out[4] = (uint8_t)(value & 127u);
  while ((value >>= 7) != 0) out[4 - n++] = (uint8_t)((value & 127u) | 128u);
  for (i = 5 - n; i < 5; i++) cats_alac__cput(b, out + i, 1);
}
static inline uint32_t cats_alac__cread32(const uint8_t *p)
{
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* v1470: lossless adaptive packet partitioning. A bounded dyadic search
 * retains the original packet, then compares both children with a conservative
 * 28-byte penalty per extra packet (MP4 stsz plus up to three stts entries;
 * also covers CAF packet-table and fMP4 trun overhead). The cookie always
 * describes the configured maximum packet length, never a leaf length.
 * Full packets can split at most three times, with >=32 samples per child. */
#define CATS_ALAC_ADAPT_MAX_DEPTH 3u
typedef struct {
  uint8_t *data[8];
  uint32_t sizes[8], durations[8];
  unsigned count, compressed, raw;
  size_t bytes;
} cats_alac__split;
static void cats_alac__split_free(cats_alac__split *g)
{
  unsigned i;
  for (i = 0; i < g->count; i++)free(g->data[i]);
  g->count = 0;
}
static int cats_alac__split_group(const int32_t *pcm, unsigned n,
                                  const cats_alac_config *cfg, unsigned enhanced, unsigned depth, cats_alac__split *g)
{
  uint32_t *sizes = NULL;
  size_t count = 0;
  uint8_t cookie[24];
  cats_alac_stats st;
  cats_alac__split a, b;
  unsigned i;
  int rc;
  memset(g, 0, sizeof(*g));
  rc = cats_alac__packets(pcm, (size_t)n * cfg->channels, cfg, &g->data[0], &g->bytes, &sizes, &count, cookie, &st, enhanced);
  if (rc)return rc;
  g->count = 1;
  if (count != 1 || g->bytes != sizes[0]) {
    free(sizes);
    cats_alac__split_free(g);
    return -2;
  }
  g->sizes[0] = sizes[0];
  g->durations[0] = n;
  g->compressed = (unsigned)st.compressed_frames;
  g->raw = (unsigned)st.raw_frames;
  free(sizes);
  if (!depth || n < 64)return 0;
  rc = cats_alac__split_group(pcm, n / 2, cfg, enhanced, depth - 1, &a);
  if (rc) {
    cats_alac__split_free(g);
    return rc;
  }
  rc = cats_alac__split_group(pcm + (size_t)(n / 2) * cfg->channels, n - n / 2, cfg, enhanced, depth - 1, &b);
  if (rc) {
    cats_alac__split_free(&a);
    cats_alac__split_free(g);
    return rc;
  }
  /* Each additional packet costs at most 28 bytes in the tables emitted
   * here. A strict improvement is required, preserving ties. */
  if (a.bytes + b.bytes + 28u * (a.count + b.count - 1) < g->bytes) {
    cats_alac__split_free(g);
    *g = a;
    for (i = 0; i < b.count; i++) {
      g->data[g->count] = b.data[i];
      g->sizes[g->count] = b.sizes[i];
      g->durations[g->count++] = b.durations[i];
    }
    g->bytes += b.bytes;
    g->compressed += b.compressed;
    g->raw += b.raw;
  } else {
    cats_alac__split_free(&a);
    cats_alac__split_free(&b);
  }
  return 0;
}
/* v1774: retain the complete legacy dyadic winner, then test noncentral
 * root cuts. Children reuse the bounded dyadic search, so the maximum
 * packet count is unchanged and ties preserve the legacy result.
 * mask 1: quarter cuts, mask 2: third cuts. Cost includes the existing
 * conservative 28-byte overhead per additional packet. No syntax change. */
#define CATS_ALAC_SPLIT_QUARTERS_V1774 1u
#define CATS_ALAC_SPLIT_THIRDS_V1774 2u
static int cats_alac__split_grid_v1774(const int32_t *pcm, unsigned n,
                                       const cats_alac_config *cfg, unsigned enhanced, unsigned depth, unsigned mask, cats_alac__split *g)
{
  unsigned cuts[4], count = 0, i, j, k;
  int rc;
  cats_alac__split a, b;
  if (mask > 3u)return -1;
  rc = cats_alac__split_group(pcm, n, cfg, enhanced, depth, g);
  if (rc || !depth || !mask || n < 64)return rc;
  if (mask & 1u) {
    cuts[count++] = n / 4;
    cuts[count++] = n - n / 4;
  }
  if (mask & 2u) {
    cuts[count++] = n / 3;
    cuts[count++] = n - n / 3;
  }
  for (i = 0; i < count; i++) {
    unsigned cut = cuts[i];
    if (cut < 32 || n - cut < 32 || cut == n / 2)continue;
    for (j = 0; j < i; j++)if (cuts[j] == cut)break;
    if (j < i)continue;
    rc = cats_alac__split_group(pcm, cut, cfg, enhanced, depth - 1, &a);
    if (rc) {
      cats_alac__split_free(g);
      return rc;
    }
    rc = cats_alac__split_group(pcm + (size_t)cut * cfg->channels, n - cut, cfg, enhanced, depth - 1, &b);
    if (rc) {
      cats_alac__split_free(&a);
      cats_alac__split_free(g);
      return rc;
    }
    if (a.bytes + b.bytes + 28u * (a.count + b.count - 1) < g->bytes + 28u * (g->count - 1)) {
      cats_alac__split_free(g);
      *g = a;
      for (k = 0; k < b.count; k++) {
        g->data[g->count] = b.data[k];
        g->sizes[g->count] = b.sizes[k];
        g->durations[g->count++] = b.durations[k];
      }
      g->bytes += b.bytes;
      g->compressed += b.compressed;
      g->raw += b.raw;
    } else {
      cats_alac__split_free(&a);
      cats_alac__split_free(&b);
    }
  }
  return 0;
}
/* Output packet sizes and sample-frame durations, each as a caller-owned
 * uint32_t array. All outputs unchanged on failure. No codec SDK. */
static inline int cats_alac_encode_packets_grid_v1774(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **payload, size_t *payload_bytes,
    uint32_t **packet_sizes, uint32_t **packet_durations, size_t *packet_count,
    uint8_t cookie24[24], cats_alac_stats *stats, unsigned enhanced, unsigned split_depth, unsigned mask)
{
  cats_alac__container b = {NULL, 0, 0, 0};
  cats_alac_stats st = {0, 0, 0, 0, 0};
  uint32_t *sizes = NULL,*durations = NULL, maxsize = 0;
  uint8_t cookie[24] = {0};
  size_t total, base, cap, at = 0;
  unsigned fl, ch;
  int rc = -2;
  if (!pcm || !cfg || !scalar_samples || !payload || !payload_bytes || !packet_sizes || !packet_durations ||
      !packet_count || !cookie24 || enhanced > CATS_ALAC_ENCODE_JOINT_SEARCH || split_depth > CATS_ALAC_ADAPT_MAX_DEPTH || mask > 3u ||
      scalar_samples > SIZE_MAX / sizeof(*pcm))return -1;
  ch = cfg->channels;
  fl = cfg->frame_length ? cfg->frame_length : 4096;
  if (!ch || ch > 8 || !cfg->sample_rate || cfg->sample_rate > 384000 || fl > 16384 || scalar_samples % ch ||
      (cfg->bit_depth != 16 && cfg->bit_depth != 20 && cfg->bit_depth != 24 && cfg->bit_depth != 32))return -1;
  total = scalar_samples / ch;
  base = total / fl + (total % fl != 0);
  if (base > SIZE_MAX / sizeof(*sizes) / (1u << split_depth))return -1;
  cap = base * (1u << split_depth);
  sizes = (uint32_t*)malloc(cap * sizeof(*sizes));
  durations = (uint32_t*)malloc(cap * sizeof(*durations));
  if (!sizes || !durations)goto done;
  while (at < total) {
    cats_alac__split g;
    unsigned i, n = total - at < fl ? (unsigned)(total - at) : fl;
    rc = cats_alac__split_grid_v1774(pcm + at * ch, n, cfg, enhanced, split_depth, mask, &g);
    if (rc)goto done;
    for (i = 0; i < g.count; i++) {
      sizes[st.frames] = g.sizes[i];
      durations[st.frames++] = g.durations[i];
      if (g.sizes[i] > maxsize)maxsize = g.sizes[i];
      cats_alac__cput(&b, g.data[i], g.sizes[i]);
    }
    st.compressed_frames += g.compressed;
    st.raw_frames += g.raw;
    cats_alac__split_free(&g);
    if (b.bad) {
      rc = -2;
      goto done;
    }
    at += n;
  }
  cats_alac__be32(cookie, fl);
  cookie[5] = (uint8_t)cfg->bit_depth;
  cookie[6] = 40;
  cookie[7] = 10;
  cookie[8] = 14;
  cookie[9] = (uint8_t)ch;
  cookie[11] = 255;
  cats_alac__be32(cookie + 12, maxsize);
  cats_alac__be32(cookie + 20, cfg->sample_rate);
  st.bytes = b.n;
  st.samples = total;
  *payload = b.p;
  *payload_bytes = b.n;
  *packet_sizes = sizes;
  *packet_durations = durations;
  *packet_count = st.frames;
  memcpy(cookie24, cookie, 24);
  if (stats) * stats = st;
  b.p = NULL;
  sizes = NULL;
  durations = NULL;
  rc = 0;
done: free(b.p);
  free(sizes);
  free(durations);
  return rc;
}

static inline int cats_alac_encode_packets_adaptive(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **payload, size_t *payload_bytes,
    uint32_t **packet_sizes, uint32_t **packet_durations, size_t *packet_count,
    uint8_t cookie24[24], cats_alac_stats *stats, unsigned enhanced, unsigned split_depth)
{
  return cats_alac_encode_packets_grid_v1774(pcm, scalar_samples, cfg, payload, payload_bytes,
         packet_sizes, packet_durations, packet_count, cookie24, stats, enhanced, split_depth, 0);
}

/* Shared CAF description, layout and magic cookie serialization. */
static inline void cats_alac__caf_prefix(cats_alac__container *b,
    const cats_alac_config *cfg, const uint8_t cookie[24])
{
  size_t chunk;
  uint32_t tag = cats_alac__ctag(cfg->channels);
  cats_alac__cput(b, "caff", 4);
  cats_alac__cbe(b, 1, 2);
  cats_alac__cbe(b, 0, 2);
  chunk = cats_alac__cchunk(b, "desc");
  cats_alac__cbe(b, cats_alac__crate(cfg->sample_rate), 8);
  cats_alac__cput(b, "alac", 4);
  /* ALAC source-depth flags:16/20/24/32 =>1/2/3/4. */
  cats_alac__cbe(b, cfg->bit_depth == 32 ? 4 : (cfg->bit_depth - 12) / 4, 4);
  cats_alac__cbe(b, 0, 4); /* variable bytes per packet */
  cats_alac__cbe(b, 0, 4); /* actual packet frame counts are in pakt */
  cats_alac__cbe(b, cfg->channels, 4);
  cats_alac__cbe(b, 0, 4);
  cats_alac__cchunk_end(b, chunk);
  chunk = cats_alac__cchunk(b, "chan");
  cats_alac__cbe(b, tag, 4);
  cats_alac__czero(b, 8);
  cats_alac__cchunk_end(b, chunk);
  chunk = cats_alac__cchunk(b, "kuki");
  cats_alac__cput(b, cookie, 24);
  cats_alac__cbe(b, 24, 4);
  cats_alac__cput(b, "chan", 4);
  cats_alac__cbe(b, 0, 4);
  cats_alac__cbe(b, tag, 4);
  cats_alac__czero(b, 8);
  cats_alac__cchunk_end(b, chunk);
}

static inline int cats_alac__encode_caf(const int32_t *pcm, size_t scalar_samples,
                                        const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned enhanced, unsigned split_depth)
{
  cats_alac__container b = {NULL, 0, 0, 0};
  cats_alac_stats st;
  uint8_t *payload = NULL, cookie[24];
  uint32_t *sizes = NULL,*durations = NULL, fl;
  size_t payload_bytes = 0, packets = 0, chunk, i;
  uint64_t duration, left;
  int rc;
  if (!out || !bytes) return -1;
  rc = split_depth ? cats_alac_encode_packets_adaptive(pcm, scalar_samples, cfg, &payload, &payload_bytes, &sizes, &durations, &packets, cookie, &st, enhanced, split_depth) :
       cats_alac__packets(pcm, scalar_samples, cfg, &payload, &payload_bytes, &sizes, &packets, cookie, &st, enhanced);
  if (rc) return rc;
  duration = scalar_samples / cfg->channels;
  if (duration > INT64_MAX || packets > INT64_MAX || payload_bytes > INT64_MAX - 4) {
    rc = -1;
    goto done;
  }
  fl = cats_alac__cread32(cookie);
  cats_alac__caf_prefix(&b, cfg, cookie);
  chunk = cats_alac__cchunk(&b, "pakt");
  cats_alac__cbe(&b, packets, 8);
  cats_alac__cbe(&b, duration, 8);
  cats_alac__czero(&b, 8); /* no priming or trailing pad */
  left = duration;
  for (i = 0; i < packets; i++) {
    uint32_t samples = durations ? durations[i] : left < fl ? (uint32_t)left : fl;
    cats_alac__cvar(&b, sizes[i]);
    cats_alac__cvar(&b, samples);
    left -= samples;
  }
  cats_alac__cchunk_end(&b, chunk);
  chunk = cats_alac__cchunk(&b, "data");
  cats_alac__cbe(&b, 0, 4);
  cats_alac__cput(&b, payload, payload_bytes);
  cats_alac__cchunk_end(&b, chunk);
  if (b.bad || left) {
    rc = -2;
    goto done;
  }
  st.bytes = b.n;
  *out = b.p;
  *bytes = b.n;
  if (stats) *stats = st;
  b.p = NULL;
  rc = 0;
done:
  free(b.p);
  free(payload);
  free(sizes);
  free(durations);
  return rc;
}

static inline int cats_alac_encode_caf_ex(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned enhanced)
{
  return cats_alac__encode_caf(pcm, scalar_samples, cfg, out, bytes, stats, enhanced, 0);
}
static inline int cats_alac_encode_caf_adaptive(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned enhanced, unsigned split_depth)
{
  return cats_alac__encode_caf(pcm, scalar_samples, cfg, out, bytes, stats, enhanced, split_depth);
}

/* Common sample description and track metadata for regular and fragmented MP4. */
static inline void cats_alac__m4a_moov(cats_alac__container *b,
                                       const cats_alac_config *cfg, const uint8_t cookie[24], const uint32_t *sizes, const uint32_t *durations,
                                       size_t packets, size_t payload_offset, uint64_t duration, unsigned tick_scale, int fragmented)
{
  size_t moov, trak, mdia, minf, stbl, box, sub, entry, i;
  uint32_t fl = cats_alac__cread32(cookie), tail = (uint32_t)(duration % fl);
  uint32_t time_rate = cfg->sample_rate * tick_scale;
  uint64_t time_duration = duration * tick_scale;
  unsigned version = cfg->sample_rate > 65535 ? 2 : 0;
  moov = cats_alac__cbox(b, "moov");
  box = cats_alac__cbox(b, "mvhd");
  cats_alac__cbe(b, 0x01000000, 4);
  cats_alac__czero(b, 16);
  cats_alac__cbe(b, time_rate, 4);
  cats_alac__cbe(b, time_duration, 8);
  cats_alac__cbe(b, 0x10000, 4);
  cats_alac__cbe(b, 0x100, 2);
  cats_alac__czero(b, 10);
  cats_alac__cmatrix(b);
  cats_alac__czero(b, 24);
  cats_alac__cbe(b, 2, 4);
  cats_alac__cend(b, box);
  trak = cats_alac__cbox(b, "trak");
  box = cats_alac__cbox(b, "tkhd");
  cats_alac__cbe(b, 0x01000007, 4);
  cats_alac__czero(b, 16);
  cats_alac__cbe(b, 1, 4);
  cats_alac__cbe(b, 0, 4);
  cats_alac__cbe(b, time_duration, 8);
  cats_alac__czero(b, 12);
  cats_alac__cbe(b, 0x100, 2);
  cats_alac__cbe(b, 0, 2);
  cats_alac__cmatrix(b);
  cats_alac__czero(b, 8);
  cats_alac__cend(b, box);
  mdia = cats_alac__cbox(b, "mdia");
  box = cats_alac__cbox(b, "mdhd");
  cats_alac__cbe(b, 0x01000000, 4);
  cats_alac__czero(b, 16);
  cats_alac__cbe(b, time_rate, 4);
  cats_alac__cbe(b, time_duration, 8);
  cats_alac__cbe(b, 0x55c4, 2);
  cats_alac__cbe(b, 0, 2);
  cats_alac__cend(b, box);
  box = cats_alac__cbox(b, "hdlr");
  cats_alac__czero(b, 8);
  cats_alac__cput(b, "soun", 4);
  cats_alac__czero(b, 12);
  cats_alac__cput(b, "cats ALAC", 10);
  cats_alac__cend(b, box);
  minf = cats_alac__cbox(b, "minf");
  box = cats_alac__cbox(b, "smhd");
  cats_alac__czero(b, 8);
  cats_alac__cend(b, box);
  box = cats_alac__cbox(b, "dinf");
  sub = cats_alac__cbox(b, "dref");
  cats_alac__cbe(b, 0, 4);
  cats_alac__cbe(b, 1, 4);
  entry = cats_alac__cbox(b, "url ");
  cats_alac__cbe(b, 1, 4);
  cats_alac__cend(b, entry);
  cats_alac__cend(b, sub);
  cats_alac__cend(b, box);
  stbl = cats_alac__cbox(b, "stbl");
  box = cats_alac__cbox(b, "stsd");
  cats_alac__cbe(b, 0, 4);
  cats_alac__cbe(b, 1, 4);
  sub = cats_alac__cbox(b, "alac");
  cats_alac__czero(b, 6);
  cats_alac__cbe(b, 1, 2);
  cats_alac__cbe(b, version, 2);
  cats_alac__czero(b, 6);
  if (version == 2) {
    cats_alac__cbe(b, 3, 2);
    cats_alac__cbe(b, 16, 2);
    cats_alac__cbe(b, 0xfffe, 2);
    cats_alac__cbe(b, 0, 2);
    cats_alac__cbe(b, 0x10000, 4);
    cats_alac__cbe(b, 72, 4);
    cats_alac__cbe(b, cats_alac__crate(cfg->sample_rate), 8);
    cats_alac__cbe(b, cfg->channels, 4);
    cats_alac__cbe(b, 0x7f000000, 4);
    cats_alac__czero(b, 12);
    cats_alac__cbe(b, fl, 4);
  } else {
    cats_alac__cbe(b, cfg->channels, 2);
    cats_alac__cbe(b, cfg->bit_depth, 2);
    cats_alac__czero(b, 4);
    cats_alac__cbe(b, (uint32_t)cfg->sample_rate << 16, 4);
  }
  entry = cats_alac__cbox(b, "alac");
  cats_alac__cbe(b, 0, 4);
  cats_alac__cput(b, cookie, 24);
  cats_alac__cend(b, entry);
  entry = cats_alac__cbox(b, "chan");
  cats_alac__cbe(b, 0, 4);
  cats_alac__cbe(b, cats_alac__ctag(cfg->channels), 4);
  cats_alac__czero(b, 8);
  cats_alac__cend(b, entry);
  cats_alac__cend(b, sub);
  cats_alac__cend(b, box);
  if (fragmented) {
    box = cats_alac__cbox(b, "stts");
    cats_alac__czero(b, 8);
    cats_alac__cend(b, box);
    box = cats_alac__cbox(b, "stsc");
    cats_alac__czero(b, 8);
    cats_alac__cend(b, box);
    box = cats_alac__cbox(b, "stsz");
    cats_alac__czero(b, 12);
    cats_alac__cend(b, box);
    box = cats_alac__cbox(b, "stco");
    cats_alac__czero(b, 8);
    cats_alac__cend(b, box);
  } else {
    box = cats_alac__cbox(b, "stts");
    cats_alac__cbe(b, 0, 4);
    if (durations) {
      size_t first = 0, groups = 0;
      for (i = 0; i < packets; i++)if (!i || durations[i] != durations[i - 1])groups++;
      cats_alac__cbe(b, groups, 4);
      while (first < packets) {
        i = first + 1;
        while (i < packets && durations[i] == durations[first])i++;
        cats_alac__cbe(b, i - first, 4);
        cats_alac__cbe(b, durations[first]*tick_scale, 4);
        first = i;
      }
    } else {
      cats_alac__cbe(b, tail && packets > 1 ? 2 : 1, 4);
      if (tail && packets > 1) {
        cats_alac__cbe(b, packets - 1, 4);
        cats_alac__cbe(b, fl * tick_scale, 4);
        cats_alac__cbe(b, 1, 4);
        cats_alac__cbe(b, tail * tick_scale, 4);
      } else {
        cats_alac__cbe(b, packets, 4);
        cats_alac__cbe(b, (tail ? tail : fl)*tick_scale, 4);
      }
    }
    cats_alac__cend(b, box);
    box = cats_alac__cbox(b, "stsc");
    cats_alac__cbe(b, 0, 4);
    cats_alac__cbe(b, 1, 4);
    cats_alac__cbe(b, 1, 4);
    cats_alac__cbe(b, packets, 4);
    cats_alac__cbe(b, 1, 4);
    cats_alac__cend(b, box);
    box = cats_alac__cbox(b, "stsz");
    cats_alac__czero(b, 8);
    cats_alac__cbe(b, packets, 4);
    for (i = 0; i < packets; i++) cats_alac__cbe(b, sizes[i], 4);
    cats_alac__cend(b, box);
    box = cats_alac__cbox(b, "stco");
    cats_alac__cbe(b, 0, 4);
    cats_alac__cbe(b, 1, 4);
    cats_alac__cbe(b, payload_offset, 4);
    cats_alac__cend(b, box);
  }
  cats_alac__cend(b, stbl);
  cats_alac__cend(b, minf);
  cats_alac__cend(b, mdia);
  cats_alac__cend(b, trak);
  if (fragmented) {
    box = cats_alac__cbox(b, "mvex");
    sub = cats_alac__cbox(b, "trex");
    cats_alac__cbe(b, 0, 4);
    cats_alac__cbe(b, 1, 4);
    cats_alac__cbe(b, 1, 4);
    cats_alac__cbe(b, fl * tick_scale, 4);
    cats_alac__cbe(b, 0, 4);
    cats_alac__cbe(b, 0x02000000, 4); /* independent audio samples */
    cats_alac__cend(b, sub);
    cats_alac__cend(b, box);
  }
  cats_alac__cend(b, moov);
}

/* Ordinary M4A header with large-size mdat; payload starts immediately. */
static inline size_t cats_alac__m4a_prefix(cats_alac__container *b, uint64_t payload_bytes)
{
  size_t box, mdat;
  box = cats_alac__cbox(b, "ftyp");
  cats_alac__cput(b, "M4A ", 4);
  cats_alac__cbe(b, 0x200, 4);
  cats_alac__cput(b, "M4A isomiso2", 12);
  cats_alac__cend(b, box);
  mdat = b->n;
  cats_alac__cbe(b, 1, 4);
  cats_alac__cput(b, "mdat", 4);
  cats_alac__cbe(b, payload_bytes + 16, 8);
  return mdat + 16;
}

static inline int cats_alac__encode_m4a(const int32_t *pcm, size_t scalar_samples,
                                        const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned enhanced, unsigned split_depth)
{
  cats_alac__container b = {NULL, 0, 0, 0};
  cats_alac_stats st;
  uint8_t *payload = NULL, cookie[24];
  uint32_t *sizes = NULL,*durations = NULL, fl;
  size_t payload_bytes = 0, packets = 0, mdat;
  uint64_t duration;
  unsigned tick_scale;
  int rc;
  if (!out || !bytes) return -1;
  rc = split_depth ? cats_alac_encode_packets_adaptive(pcm, scalar_samples, cfg, &payload, &payload_bytes, &sizes, &durations, &packets, cookie, &st, enhanced, split_depth) :
       cats_alac__packets(pcm, scalar_samples, cfg, &payload, &payload_bytes, &sizes, &packets, cookie, &st, enhanced);
  if (rc) return rc;
  if (packets > UINT32_MAX || payload_bytes > UINT64_MAX - 16) {
    rc = -1;
    goto done;
  }
  duration = scalar_samples / cfg->channels;
  fl = cats_alac__cread32(cookie);
  /* A sole stts delta of 1 triggers FFmpeg's legacy PCM chunk indexing.
   * Two exact media ticks per PCM sample avoid that path without changing
   * the actual sample rate, packet payload, sample count or play duration. */
  tick_scale = fl == 1 || duration == 1 ? 2 : 1;
  if (duration > UINT64_MAX / tick_scale) {
    rc = -1;
    goto done;
  }
  mdat = cats_alac__m4a_prefix(&b, payload_bytes);
  cats_alac__cput(&b, payload, payload_bytes);
  cats_alac__m4a_moov(&b, cfg, cookie, sizes, durations, packets, mdat, duration, tick_scale, 0);
  if (b.bad) {
    rc = -2;
    goto done;
  }
  st.bytes = b.n;
  *out = b.p;
  *bytes = b.n;
  if (stats) *stats = st;
  b.p = NULL;
  rc = 0;
done:
  free(b.p);
  free(payload);
  free(sizes);
  free(durations);
  return rc;
}

static inline int cats_alac_encode_m4a_ex(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned enhanced)
{
  return cats_alac__encode_m4a(pcm, scalar_samples, cfg, out, bytes, stats, enhanced, 0);
}
static inline int cats_alac_encode_m4a_adaptive(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned enhanced, unsigned split_depth)
{
  return cats_alac__encode_m4a(pcm, scalar_samples, cfg, out, bytes, stats, enhanced, split_depth);
}

/* Existing output APIs keep the original search and serialized output. */
static inline int cats_alac_encode_caf(const int32_t *pcm, size_t scalar_samples,
                                       const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats)
{
  return cats_alac_encode_caf_ex(pcm, scalar_samples, cfg, out, bytes, stats, 0);
}
static inline int cats_alac_encode_m4a(const int32_t *pcm, size_t scalar_samples,
                                       const cats_alac_config *cfg, uint8_t **out, size_t *bytes, cats_alac_stats *stats)
{
  return cats_alac_encode_m4a_ex(pcm, scalar_samples, cfg, out, bytes, stats, 0);
}
static inline int cats_alac_encode_packets_ex(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **payload, size_t *payload_bytes,
    uint32_t **packet_sizes, size_t *packet_count, uint8_t cookie24[24], cats_alac_stats *stats, unsigned enhanced)
{
  return cats_alac__packets(pcm, scalar_samples, cfg, payload, payload_bytes, packet_sizes, packet_count, cookie24, stats, enhanced);
}

/* v1468: sequence-independent configuration and one-packet encoder for
 * streaming callers. A cookie with zero maxFrameBytes/avgBitRate is legal and
 * does not depend on future packets. No sequence-wide sample buffering. The
 * caller supplies full configured blocks, except for the final short packet.
 * On failure all output arguments remain unchanged. Free each returned packet. */
static inline int cats_alac_stream_cookie(const cats_alac_config *cfg, uint8_t cookie24[24])
{
  uint8_t c[24] = {0};
  unsigned fl;
  if (!cfg || !cookie24)return -1;
  fl = cfg->frame_length ? cfg->frame_length : 4096;
  if (!cfg->channels || cfg->channels > 8 || !cfg->sample_rate || cfg->sample_rate > 384000 || fl > 16384 ||
      (cfg->bit_depth != 16 && cfg->bit_depth != 20 && cfg->bit_depth != 24 && cfg->bit_depth != 32))return -1;
  cats_alac__be32(c, fl);
  c[5] = (uint8_t)cfg->bit_depth;
  c[6] = 40;
  c[7] = 10;
  c[8] = 14;
  c[9] = (uint8_t)cfg->channels;
  c[11] = 255;
  cats_alac__be32(c + 20, cfg->sample_rate);
  memcpy(cookie24, c, 24);
  return 0;
}
static inline int cats_alac_encode_packet_ex(const int32_t *pcm, size_t scalar_samples,
    const cats_alac_config *cfg, uint8_t **packet, size_t *bytes, cats_alac_stats *stats, unsigned enhanced)
{
  uint8_t cookie[24],*out = NULL;
  uint32_t *sizes = NULL;
  size_t n = 0, count = 0;
  cats_alac_stats st;
  int rc;
  if (!packet || !bytes || cats_alac_stream_cookie(cfg, cookie) || !scalar_samples ||
      scalar_samples % cfg->channels || scalar_samples / cfg->channels > cats_alac__cread32(cookie))return -1;
  rc = cats_alac__packets(pcm, scalar_samples, cfg, &out, &n, &sizes, &count, cookie, &st, enhanced);
  if (rc)return rc;
  if (count != 1 || sizes[0] != n) {
    free(sizes);
    free(out);
    return -2;
  }
  free(sizes);
  *packet = out;
  *bytes = n;
  if (stats) * stats = st;
  return 0;
}

/* v1472: seekable ordinary M4A / CAF streaming encoder.
 * write_at(ctx, offset, data, bytes) must synchronously write ALL bytes at
 * the absolute offset (0=success), into a new/truncated, seekable object.
 * No stdio or external codec dependency. Each push encodes at most one
 * configured PCM block (short pushes, including midstream, are legal).
 * Audio payload is immediately written and discarded; only 8 bytes per
 * emitted packet (plus geometric allocation slack) are retained until finish.
 * Finish emits the packet index and patches the header. Not constant metadata
 * memory, not a nonseekable live stream (use fMP4 for that).
 * Return -1 invalid input/state/limit, -2 allocation/coding, -3 sink failure.
 * On a sink failure the stream is poisoned: do not publish its partial file.
 * Allocation/input failures before I/O allow retry. Always destroy the state.
 * The callback and ctx must remain valid; callbacks must not reenter the API.
 */
#define CATS_ALAC_FILE_M4A 0u
#define CATS_ALAC_FILE_CAF 1u
typedef int (*cats_alac_write_at)(void *ctx, uint64_t offset, const uint8_t *data, size_t bytes);
typedef struct {
  uint64_t frames, samples, bytes, compressed_frames, raw_frames, payload_bytes;
  uint32_t max_packet_bytes;
} cats_alac_file_stats;
typedef struct {
  cats_alac_config config;
  cats_alac_write_at write_at;
  void *ctx;
  unsigned format, enhanced, split_depth, status; /* 1=open,2=finished,3=failed */
  size_t count, capacity, header_bytes;
  uint32_t *index; /* [capacity sizes][capacity durations] */
  cats_alac_file_stats stats;
} cats_alac_file_encoder;
static inline void cats_alac_file_destroy(cats_alac_file_encoder *s)
{
  if (s) {
    free(s->index);
    free(s);
  }
}
static inline void cats_alac__file_prefix(cats_alac__container *b, const cats_alac_file_encoder *s,
    const uint8_t cookie[24])
{
  if (s->format == CATS_ALAC_FILE_M4A) {
    (void)cats_alac__m4a_prefix(b, s->stats.payload_bytes);
  } else {
    cats_alac__caf_prefix(b, &s->config, cookie);
    cats_alac__cput(b, "data", 4);
    cats_alac__cbe(b, s->stats.payload_bytes + 4, 8);
    cats_alac__cbe(b, 0, 4);
  }
}
static inline int cats_alac_file_init(cats_alac_file_encoder **out, const cats_alac_config *cfg,
                                      unsigned format, unsigned enhanced, unsigned split_depth, cats_alac_write_at write_at, void *ctx)
{
  cats_alac_file_encoder *s;
  cats_alac__container b = {NULL, 0, 0, 0};
  uint8_t cookie[24];
  int rc = -2;
  if (!out || !write_at || format > CATS_ALAC_FILE_CAF || enhanced > CATS_ALAC_ENCODE_JOINT_SEARCH ||
      split_depth > CATS_ALAC_ADAPT_MAX_DEPTH || cats_alac_stream_cookie(cfg, cookie))return -1;
  s = (cats_alac_file_encoder*)calloc(1, sizeof(*s));
  if (!s)return -2;
  s->config = *cfg;
  s->config.frame_length = cats_alac__cread32(cookie);
  s->write_at = write_at;
  s->ctx = ctx;
  s->format = format;
  s->enhanced = enhanced;
  s->split_depth = split_depth;
  cats_alac__file_prefix(&b, s, cookie);
  if (!b.bad) {
    if (write_at(ctx, 0, b.p, b.n))rc = -3;
    else {
      s->header_bytes = b.n;
      s->status = 1;
      *out = s;
      s = NULL;
      rc = 0;
    }
  }
  free(b.p);
  cats_alac_file_destroy(s);
  return rc;
}
static inline int cats_alac__file_reserve(cats_alac_file_encoder *s, size_t needed)
{
  size_t cap = s->capacity ? s->capacity : 64;
  uint32_t *p;
  if (needed <= s->capacity)return 0;
  if (needed > SIZE_MAX / (2 * sizeof(*p)))return -1;
  while (cap < needed) {
    if (cap > SIZE_MAX / (4 * sizeof(*p))) {
      cap = needed;
      break;
    }
    cap *= 2;
  }
  p = (uint32_t*)malloc(2 * cap * sizeof(*p));
  if (!p)return -2;
  if (s->count) {
    memcpy(p, s->index, s->count * sizeof(*p));
    memcpy(p + cap, s->index + s->capacity, s->count * sizeof(*p));
  }
  free(s->index);
  s->index = p;
  s->capacity = cap;
  return 0;
}
static inline int cats_alac_file_push_grid_v1774(cats_alac_file_encoder *s, const int32_t *pcm, size_t scalar_samples, unsigned mask)
{
  cats_alac__split g;
  unsigned i;
  size_t frames;
  uint64_t end;
  int rc;
  if (!s || s->status != 1 || !pcm || !scalar_samples || mask > 3u || scalar_samples % s->config.channels)return -1;
  frames = scalar_samples / s->config.channels;
  if (frames > s->config.frame_length || s->stats.samples > (uint64_t)INT64_MAX - frames)return -1;
  rc = cats_alac__split_grid_v1774(pcm, (unsigned)frames, &s->config, s->enhanced, s->split_depth, mask, &g);
  if (rc)return rc;
  /* moov 32-bit box: worst-case 12 bytes per packet plus fixed metadata. */
  if (g.count > SIZE_MAX - s->count || (s->format == CATS_ALAC_FILE_M4A && s->count + g.count > (UINT32_MAX - 4096u) / 12u) ||
      s->stats.payload_bytes > (uint64_t)INT64_MAX - s->header_bytes - g.bytes) {
    rc = -1;
    goto done;
  }
  rc = cats_alac__file_reserve(s, s->count + g.count);
  if (rc)goto done;
  end = s->header_bytes + s->stats.payload_bytes;
  for (i = 0; i < g.count; i++) {
    if (s->write_at(s->ctx, end, g.data[i], g.sizes[i])) {
      s->status = 3;
      rc = -3;
      goto done;
    }
    end += g.sizes[i];
  }
  for (i = 0; i < g.count; i++) {
    s->index[s->count] = g.sizes[i];
    s->index[s->capacity + s->count++] = g.durations[i];
    if (g.sizes[i] > s->stats.max_packet_bytes)s->stats.max_packet_bytes = g.sizes[i];
  }
  s->stats.frames += g.count;
  s->stats.samples += frames;
  s->stats.payload_bytes += g.bytes;
  s->stats.compressed_frames += g.compressed;
  s->stats.raw_frames += g.raw;
  s->stats.bytes = end;
  rc = 0;
done: cats_alac__split_free(&g);
  return rc;
}
static inline int cats_alac_file_push(cats_alac_file_encoder *s, const int32_t *pcm, size_t scalar_samples)
{
  return cats_alac_file_push_grid_v1774(s, pcm, scalar_samples, 0);
}
static inline int cats_alac_file_finish(cats_alac_file_encoder *s, cats_alac_file_stats *stats)
{
  cats_alac__container head = {NULL, 0, 0, 0}, tail = {NULL, 0, 0, 0};
  uint8_t cookie[24];
  size_t i, chunk;
  uint64_t end;
  int rc = -2;
  if (!s || s->status != 1 || !s->count || cats_alac_stream_cookie(&s->config, cookie))return -1;
  cats_alac__be32(cookie + 12, s->stats.max_packet_bytes);
  cats_alac__file_prefix(&head, s, cookie);
  if (s->format == CATS_ALAC_FILE_M4A) {
    /* Always two media ticks/sample: even an intermediate 1-frame packet
     * avoids legacy readers' special duration=1 interpretation. */
    cats_alac__m4a_moov(&tail, &s->config, cookie, s->index, s->index + s->capacity,
                        s->count, s->header_bytes, s->stats.samples, 2, 0);
  } else {
    chunk = cats_alac__cchunk(&tail, "pakt");
    cats_alac__cbe(&tail, s->count, 8);
    cats_alac__cbe(&tail, s->stats.samples, 8);
    cats_alac__czero(&tail, 8);
    for (i = 0; i < s->count; i++) {
      cats_alac__cvar(&tail, s->index[i]);
      cats_alac__cvar(&tail, s->index[s->capacity + i]);
    }
    cats_alac__cchunk_end(&tail, chunk);
  }
  if (head.bad || tail.bad || head.n != s->header_bytes)goto done;
  end = s->header_bytes + s->stats.payload_bytes;
  if (tail.n > (uint64_t)INT64_MAX - end) {
    rc = -1;
    goto done;
  }
  if (s->write_at(s->ctx, end, tail.p, tail.n) || s->write_at(s->ctx, 0, head.p, head.n)) {
    s->status = 3;
    rc = -3;
    goto done;
  }
  s->stats.bytes = end + tail.n;
  s->status = 2;
  free(s->index);
  s->index = NULL;
  s->capacity = 0;
  if (stats) * stats = s->stats;
  rc = 0;
done: free(head.p);
  free(tail.p);
  return rc;
}

/* v1469: bounded ALAC fragmented-MP4 streaming encoder. No I/O, no
 * sequence-wide allocation and no dependency on a future packet. The init
 * segment is returned once; append each successful fragment in order.
 * 2 media ticks per PCM sample avoid legacy duration=1 indexing paths.
 * At most 64 packets per push. All packet durations are exact, including
 * short packets. State/output arguments are unchanged on failure.
 * A successful push consumes all supplied PCM. Caller frees each segment. */
#define CATS_ALAC_FMP4_MAX_PACKETS 64u
typedef struct {
  cats_alac_config config;
  uint64_t samples; /* PCM frames per channel already emitted */
  uint32_t next_sequence; /* zero means exhausted */
  unsigned enhanced;
} cats_alac_fmp4_encoder;
static inline int cats_alac_fmp4_init(cats_alac_fmp4_encoder *state,
                                      const cats_alac_config *cfg, unsigned enhanced, uint8_t **out, size_t *bytes)
{
  cats_alac__container b = {NULL, 0, 0, 0};
  cats_alac_fmp4_encoder next;
  uint8_t cookie[24];
  size_t box;
  if (!state || !out || !bytes || enhanced > CATS_ALAC_ENCODE_JOINT_SEARCH || cats_alac_stream_cookie(cfg, cookie))return -1;
  next.config = *cfg;
  next.config.frame_length = cats_alac__cread32(cookie);
  next.samples = 0;
  next.next_sequence = 1;
  next.enhanced = enhanced;
  box = cats_alac__cbox(&b, "ftyp");
  cats_alac__cput(&b, "iso6", 4);
  cats_alac__cbe(&b, 0, 4);
  cats_alac__cput(&b, "iso6isommp41M4A ", 16);
  cats_alac__cend(&b, box);
  cats_alac__m4a_moov(&b, &next.config, cookie, NULL, NULL, 0, 0, 0, 2, 1);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  *state = next;
  *out = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_alac_fmp4_push_grid_v1774(cats_alac_fmp4_encoder *state,
    const int32_t *pcm, size_t scalar_samples, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned split_depth, unsigned mask)
{
  cats_alac__container b = {NULL, 0, 0, 0};
  cats_alac_stats st;
  uint8_t cookie[24],*payload = NULL;
  uint32_t *sizes = NULL,*durations = NULL, fl;
  size_t n = 0, packets = 0, moof, traf, box, offset, i;
  uint64_t frames, left;
  int rc;
  if (!state || !out || !bytes || !pcm || !scalar_samples || !state->next_sequence || state->enhanced > CATS_ALAC_ENCODE_JOINT_SEARCH ||
      cats_alac_stream_cookie(&state->config, cookie) || scalar_samples % state->config.channels)return -1;
  frames = scalar_samples / state->config.channels;
  fl = cats_alac__cread32(cookie);
  if (mask > 3u || split_depth > CATS_ALAC_ADAPT_MAX_DEPTH || frames > (uint64_t)fl * (CATS_ALAC_FMP4_MAX_PACKETS >> split_depth) || state->samples > UINT64_MAX / 2 ||
      frames > UINT64_MAX / 2 - state->samples)return -1;
  rc = split_depth ? cats_alac_encode_packets_grid_v1774(pcm, scalar_samples, &state->config, &payload, &n, &sizes, &durations, &packets, cookie, &st, state->enhanced, split_depth, mask) :
       cats_alac__packets(pcm, scalar_samples, &state->config, &payload, &n, &sizes, &packets, cookie, &st, state->enhanced);
  if (rc)return rc;
  rc = -2;
  if (!packets || packets > CATS_ALAC_FMP4_MAX_PACKETS || n > UINT32_MAX - 8)goto done;
  moof = cats_alac__cbox(&b, "moof");
  box = cats_alac__cbox(&b, "mfhd");
  cats_alac__cbe(&b, 0, 4);
  cats_alac__cbe(&b, state->next_sequence, 4);
  cats_alac__cend(&b, box);
  traf = cats_alac__cbox(&b, "traf");
  box = cats_alac__cbox(&b, "tfhd");
  cats_alac__cbe(&b, 0x020000, 4);
  cats_alac__cbe(&b, 1, 4);
  cats_alac__cend(&b, box);
  box = cats_alac__cbox(&b, "tfdt");
  cats_alac__cbe(&b, 0x01000000, 4);
  cats_alac__cbe(&b, state->samples * 2, 8);
  cats_alac__cend(&b, box);
  box = cats_alac__cbox(&b, "trun");
  cats_alac__cbe(&b, 0x000301, 4);
  cats_alac__cbe(&b, packets, 4);
  offset = b.n;
  cats_alac__cbe(&b, 0, 4);
  left = frames;
  for (i = 0; i < packets; i++) {
    uint32_t count = durations ? durations[i] : left < fl ? (uint32_t)left : fl;
    cats_alac__cbe(&b, count * 2, 4);
    cats_alac__cbe(&b, sizes[i], 4);
    left -= count;
  }
  cats_alac__cend(&b, box);
  cats_alac__cend(&b, traf);
  cats_alac__cend(&b, moof);
  if (b.bad || left || b.n > INT32_MAX - 8)goto done;
  cats_alac__be32(b.p + offset, (uint32_t)(b.n + 8));
  box = cats_alac__cbox(&b, "mdat");
  cats_alac__cput(&b, payload, n);
  cats_alac__cend(&b, box);
  if (b.bad)goto done;
  state->samples += frames;
  state->next_sequence++;
  st.bytes = b.n;
  *out = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  b.p = NULL;
  rc = 0;
done: free(payload);
  free(sizes);
  free(durations);
  free(b.p);
  return rc;
}

static inline int cats_alac__fmp4_push(cats_alac_fmp4_encoder *state,
                                       const int32_t *pcm, size_t scalar_samples, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned split_depth)
{
  return cats_alac_fmp4_push_grid_v1774(state, pcm, scalar_samples, out, bytes, stats, split_depth, 0);
}
static inline int cats_alac_fmp4_push(cats_alac_fmp4_encoder *state,
                                      const int32_t *pcm, size_t scalar_samples, uint8_t **out, size_t *bytes, cats_alac_stats *stats)
{
  return cats_alac__fmp4_push(state, pcm, scalar_samples, out, bytes, stats, 0);
}
/* At most 64 emitted packets; supply <=64/(2^split_depth) configured blocks. */
static inline int cats_alac_fmp4_push_adaptive(cats_alac_fmp4_encoder *state,
    const int32_t *pcm, size_t scalar_samples, uint8_t **out, size_t *bytes, cats_alac_stats *stats, unsigned split_depth)
{
  return cats_alac__fmp4_push(state, pcm, scalar_samples, out, bytes, stats, split_depth);
}

/* v1412 native decoder. Original code; fixed-width prediction and Rice syntax
 * checked against Apple's published ALAC decoder and FFmpeg 7.1.1. */
typedef struct {
  const uint8_t *p;
  size_t bits, at;
  int bad;
} cats_alac__reader;
static uint32_t cats_alac__get(cats_alac__reader *r, unsigned n)
{
  uint32_t v = 0;
  if (n > 32 || r->bad || n > r->bits - r->at) {
    r->bad = 1;
    return 0;
  }
  while (n) {
    unsigned shift = (unsigned)(r->at & 7), k = 8 - shift;
    if (k > n)k = n;
    v = (v << k)|((r->p[r->at/8]>>(8 - shift - k)) & ((1u << k) -1));
    r->at += k;
    n -= k;
  }
  return v;
}
static uint32_t cats_alac__read_scalar(cats_alac__reader *r, unsigned k, unsigned width)
{
  unsigned q = 0;
  uint32_t v, t;
  if (k < 1 || k > 31) {
    r->bad = 1;
    return 0;
  }
  while (q < 9 && cats_alac__get(r, 1))q++;
  if (q == 9)return cats_alac__get(r, width);
  if (k == 1)return q;
  /* Truncated binary remainder, zero is encoded in k-1 bits. */
  t = cats_alac__get(r, k - 1);
  v = q * ((1u << k) -1);
  if (t)v += (t << 1) + cats_alac__get(r, 1) -1;
  return v;
}
static int cats_alac__read_rice(cats_alac__reader *r, int32_t *res, unsigned n,
                                unsigned width, unsigned history, unsigned mult, unsigned limit)
{
  unsigned i = 0, modifier = 0;
  while (i < n && !r->bad) {
    uint32_t x;
    unsigned k = cats_alac__log2((history >> 9) +3);
    if (k > limit)k = limit;
    x = cats_alac__read_scalar(r, k, width);
    if (x == UINT32_MAX && modifier)return -1;
    x += modifier;
    modifier = 0;
    if (width < 32 && x >= (UINT32_C(1) << width))return -1;
    res[i++] = (x & 1) ? (int32_t)(-1 - (int64_t)(x >> 1)) : (int32_t)(x >> 1);
    if (x > 65535)history = 65535;
    else history += x * mult - ((history * mult) >> 9);
    if (history < 128 && i < n) {
      uint32_t run;
      k = 7 - cats_alac__log2(history) + ((history + 16) >> 6);
      if (k > limit)k = limit;
      run = cats_alac__read_scalar(r, k, 16);
      if (r->bad || run > n - i)return -1;
      memset(res + i, 0, (size_t)run * sizeof(*res));
      i += run;
      modifier = run <= 65535;
      history = 0;
    }
  }
  return r->bad ? -1 : 0;
}
static void cats_alac__unpredict(int32_t *res, unsigned n, unsigned order,
                                 int16_t *coef, unsigned quant, unsigned width)
{
  unsigned i, j;
  if (!order)return;
  for (i = 1; i < n && (order == 31 || i <= order); i++)res[i] = cats_alac__wrap((int64_t)res[i] + res[i - 1], width);
  for (; i < n; i++) {
    int64_t base = res[i - order - 1], sum = 0, remaining = res[i];
    int sign = cats_alac__sign(remaining);
    for (j = 0; j < order; j++)sum += (int64_t)coef[j] * ((int64_t)res[i - 1 - j] - base);
    /* ALAC predictor accumulation uses signed 32-bit wrap. */
    sum = cats_alac__floor_shift((int64_t)cats_alac__wrap(sum, 32) + (INT64_C(1) << (quant - 1)), quant);
    res[i] = cats_alac__wrap(base + sum + remaining, width);
    for (j = order; j > 0 && remaining * sign > 0; j--) {
      unsigned k = j - 1;
      int64_t d = cats_alac__wrap(base - res[i - 1 - k], 32);
      int adjustment = sign * cats_alac__sign(d);
      coef[k] = (int16_t)cats_alac__wrap((int64_t)coef[k] - adjustment, 16);
      remaining = cats_alac__wrap(remaining - (int64_t)(order - k) * cats_alac__floor_shift(cats_alac__wrap(adjustment * d, 32), quant), 32);
    }
  }
}
/* Read the exact 24-byte ALACSpecificConfig. Limits match this library's
 * encoder; 1..16384 samples per packet, default layout, 16/20/24/32-bit. */
static inline int cats_alac_read_cookie(const uint8_t cookie[24], cats_alac_config *cfg)
{
  cats_alac_config c;
  if (!cookie || !cfg)return -1;
  c.frame_length = cats_alac__cread32(cookie);
  c.bit_depth = cookie[5];
  c.channels = cookie[9];
  c.sample_rate = cats_alac__cread32(cookie + 20);
  if (cookie[4] || !c.frame_length || c.frame_length > 16384 || !c.channels || c.channels > 8 || !c.sample_rate || c.sample_rate > 384000 ||
      (c.bit_depth != 16 && c.bit_depth != 20 && c.bit_depth != 24 && c.bit_depth != 32) || cookie[8] > 14)return -1;
  *cfg = c;
  return 0;
}
/* Decode exactly one packet into caller-owned signed, right-aligned PCM32.
 * pcm_capacity is in scalar samples. *frames is zero on failure; PCM may
 * be modified on malformed input. Packet carries no integrity checksum. */
static inline int cats_alac_decode_packet(const uint8_t *packet, size_t bytes,
    const uint8_t cookie[24], int32_t *pcm, size_t pcm_capacity, size_t *frames)
{
  static const uint8_t map[8][8] = {{0}, {0, 1}, {2, 0, 1}, {2, 0, 1, 3}, {2, 0, 1, 3, 4}, {2, 0, 1, 4, 5, 3}, {2, 0, 1, 4, 5, 6, 3}, {2, 6, 7, 0, 1, 4, 5, 3}};
  static const uint8_t pairs[8][5] = {{0}, {1}, {0, 1}, {0, 1, 0}, {0, 1, 1}, {0, 1, 1, 0}, {0, 1, 1, 0, 0}, {0, 1, 1, 1, 0}};
  cats_alac_config cfg;
  cats_alac__reader r;
  int32_t *buf = NULL;
  unsigned c = 0, e = 0, n = 0;
  int rc = -1;
  if (!frames)return -1;
  *frames = 0;
  if (!packet || !bytes || bytes > SIZE_MAX / 8 || !pcm || cats_alac_read_cookie(cookie, &cfg))return -1;
  r.p = packet;
  r.bits = bytes * 8;
  r.at = 0;
  r.bad = 0;
  buf = (int32_t*)malloc((size_t)cfg.frame_length * 4 * sizeof(*buf));
  if (!buf)return -2;
  while (!r.bad) {
    unsigned type = cats_alac__get(&r, 3), pair, header, low, depth, width, ns, k, i, order[2], quant[2], mode[2], pb[2], mixshift = 0, weight = 0;
    int16_t coef[2][32];
    int32_t *v[2] = {buf, buf + cfg.frame_length},*extra[2] = {buf + 2 * cfg.frame_length, buf + 3 * cfg.frame_length};
    if (r.bad)break;
    if (type == 7) {
      if (c != cfg.channels || !n || r.bits - r.at > 7)break;
      if (cats_alac__get(&r, (unsigned)(r.bits - r.at)) || r.bad)break;
      *frames = n;
      rc = 0;
      break;
    }
    if (type != 0 && type != 1 && type != 3)break;
    pair = type == 1;
    if (c >= cfg.channels || e >= 5 || pair != pairs[cfg.channels - 1][e++] || pair + 1 > cfg.channels - c)break;
    cats_alac__get(&r, 4);
    if (cats_alac__get(&r, 12))break;
    header = cats_alac__get(&r, 4);
    low = ((header >> 1) & 3) * 8;
    depth = cfg.bit_depth;
    ns = (header & 8) ? cats_alac__get(&r, 32) : cfg.frame_length;
    if (r.bad || !ns || ns > cfg.frame_length || (n && n != ns) || ns > pcm_capacity / cfg.channels || low >= depth || low == 24)break;
    n = ns;
    width = depth - low + pair;
    if (header & 1) {
      if (low)break;
      for (i = 0; i < n; i++)for (k = 0; k <= pair; k++)v[k][i] = cats_alac__wrap(cats_alac__get(&r, depth), depth);
    } else {
      if (width > 32 || !cookie[8])break;
      mixshift = cats_alac__get(&r, 8);
      weight = cats_alac__get(&r, 8);
      if (weight && pair && mixshift > 31)break;
      for (k = 0; k <= pair; k++) {
        mode[k] = cats_alac__get(&r, 4);
        quant[k] = cats_alac__get(&r, 4);
        pb[k] = cats_alac__get(&r, 3);
        order[k] = cats_alac__get(&r, 5);
        if ((mode[k] != 0 && mode[k] != 15) || !quant[k] || order[k] >= cfg.frame_length)goto done;
        for (i = 0; i < order[k]; i++)coef[k][i] = (int16_t)cats_alac__wrap(cats_alac__get(&r, 16), 16);
      }
      if (low)for (i = 0; i < n; i++)for (k = 0; k <= pair; k++)extra[k][i] = (int32_t)cats_alac__get(&r, low);
      for (k = 0; k <= pair; k++) {
        if (cats_alac__read_rice(&r, v[k], n, width, cookie[7], (unsigned)cookie[6]*pb[k] / 4, cookie[8]))goto done;
        if (mode[k] == 15)cats_alac__unpredict(v[k], n, 31, NULL, 1, width);
        cats_alac__unpredict(v[k], n, order[k], coef[k], quant[k], width);
      }
      if (pair && weight)for (i = 0; i < n; i++) {
          int32_t side = v[1][i];
          int64_t right = (int64_t)v[0][i] - cats_alac__floor_shift(cats_alac__wrap((int64_t)side * weight, 32), mixshift);
          v[0][i] = cats_alac__wrap(right + side, 32);
          v[1][i] = cats_alac__wrap(right, 32);
        }
      if (low)for (i = 0; i < n; i++)for (k = 0; k <= pair; k++)v[k][i] = cats_alac__wrap((int64_t)v[k][i] * (1u << low) + extra[k][i], depth);
    }
    if (r.bad)break;
    for (i = 0; i < n; i++)for (k = 0; k <= pair; k++)pcm[(size_t)i * cfg.channels + map[cfg.channels - 1][c + k]] = cats_alac__wrap(v[k][i], depth);
    c += pair + 1;
  }
done: free(buf);
  return rc;
}

/* Container readers. No I/O or external demuxer. Decode one ALAC track from
 * unfragmented MP4/MOV/M4A, or a CAF file with a packet table. */
typedef struct {
  const uint8_t *p;
  size_t n;
} cats_alac__span;
static uint64_t cats_alac__read64(const uint8_t *p)
{
  return ((uint64_t)cats_alac__cread32(p) << 32) | cats_alac__cread32(p + 4);
}
static int cats_alac__next_box(cats_alac__span parent, size_t *at, cats_alac__span *body, uint32_t *type)
{
  size_t start = *at, head = 8;
  uint64_t size;
  if (start > parent.n || parent.n - start < 8)return -1;
  size = cats_alac__cread32(parent.p + start);
  *type = cats_alac__cread32(parent.p + start + 4);
  if (size == 1) {
    if (parent.n - start < 16)return -1;
    size = cats_alac__read64(parent.p + start + 8);
    head = 16;
  } else if (!size)size = parent.n - start;
  if (size < head || size > parent.n - start)return -1;
  body->p = parent.p + start + head;
  body->n = (size_t)size - head;
  *at = start + (size_t)size;
  return 0;
}
#define CATS_ALAC__TAG(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
static int cats_alac__find_box(cats_alac__span parent, uint32_t wanted, cats_alac__span *out)
{
  size_t at = 0;
  uint32_t type;
  cats_alac__span b;
  while (at < parent.n) {
    if (cats_alac__next_box(parent, &at, &b, &type))return -1;
    if (type == wanted) {
      *out = b;
      return 0;
    }
  }
  return -1;
}
/* Enforce that samples are in a local media-data box, not metadata or
 * out-of-file offsets. Fragmented media is outside this parser's contract. */
static int cats_alac__media_extent(cats_alac__span file, uint64_t offset, size_t *remaining)
{
  size_t at = 0;
  uint32_t type;
  cats_alac__span b;
  int found = 0;
  while (at < file.n) {
    size_t start;
    if (cats_alac__next_box(file, &at, &b, &type))return -1;
    if (type == CATS_ALAC__TAG('m', 'o', 'o', 'f'))return -1;
    if (type != CATS_ALAC__TAG('m', 'd', 'a', 't'))continue;
    start = (size_t)(b.p - file.p);
    if (offset >= start && offset < at) {
      *remaining = at - (size_t)offset;
      found = 1;
    }
  }
  return found ? 0 : -1;
}
static int cats_alac__m4a_table(cats_alac__span file, cats_alac__span *table, const uint8_t **cookie)
{
  cats_alac__span moov, track, mdia, minf, stbl, stsd, entries, entry, children, alac;
  size_t at = 0;
  uint32_t type, version;
  unsigned found = 0;
  if (cats_alac__find_box(file, CATS_ALAC__TAG('m', 'o', 'o', 'v'), &moov))return -1;
  while (at < moov.n) {
    size_t e = 0, head;
    if (cats_alac__next_box(moov, &at, &track, &type))return -1;
    if (type != CATS_ALAC__TAG('t', 'r', 'a', 'k'))continue;
    if (cats_alac__find_box(track, CATS_ALAC__TAG('m', 'd', 'i', 'a'), &mdia) ||
        cats_alac__find_box(mdia, CATS_ALAC__TAG('m', 'i', 'n', 'f'), &minf) ||
        cats_alac__find_box(minf, CATS_ALAC__TAG('s', 't', 'b', 'l'), &stbl) ||
        cats_alac__find_box(stbl, CATS_ALAC__TAG('s', 't', 's', 'd'), &stsd) || stsd.n < 8 || cats_alac__cread32(stsd.p + 4) != 1)continue;
    entries.p = stsd.p + 8;
    entries.n = stsd.n - 8;
    if (cats_alac__next_box(entries, &e, &entry, &type) || type != CATS_ALAC__TAG('a', 'l', 'a', 'c') || entry.n < 28)continue;
    version = ((unsigned)entry.p[8] << 8) | entry.p[9];
    head = version == 0 ? 28 : version == 1 ? 44 : version == 2 ? 64 : 0;
    if (!head || entry.n < head || entry.p[6] || entry.p[7] != 1)return -1;
    children.p = entry.p + head;
    children.n = entry.n - head;
    if (cats_alac__find_box(children, CATS_ALAC__TAG('a', 'l', 'a', 'c'), &alac)) {
      cats_alac__span wave;
      if (cats_alac__find_box(children, CATS_ALAC__TAG('w', 'a', 'v', 'e'), &wave) ||
          cats_alac__find_box(wave, CATS_ALAC__TAG('a', 'l', 'a', 'c'), &alac))return -1;
    }
    if (alac.n < 28 || cats_alac__cread32(alac.p))return -1;
    if (found++)return -1; /* single ALAC track, other track types may coexist */
    *cookie = alac.p + 4;
    *table = stbl;
  }
  return found ? 0 : -1;
}
/* Append a packet, respecting a caller-supplied maximum scalar sample count. */
static int cats_alac__append_pcm(const uint8_t *p, size_t bytes, const uint8_t *cookie,
                                 const cats_alac_config *cfg, int32_t **out, size_t *used, size_t *cap, size_t max_samples, size_t *frames)
{
  size_t n, need, reserve;
  int32_t *q;
  int rc;
  if (*used >= max_samples)return -1;
  reserve = (size_t)cfg->frame_length * cfg->channels;
  if (reserve > max_samples - *used)reserve = max_samples - *used;
  need = *used + reserve;
  if (need > *cap) {
    size_t c = *cap ? *cap : 256;
    if (c > max_samples)c = max_samples;
    while (c < need) {
      if (c > max_samples / 2) {
        c = max_samples;
        break;
      }
      c *= 2;
    }
    q = (int32_t*)realloc(*out, c * sizeof(**out));
    if (!q)return -2;
    *out = q;
    *cap = c;
  }
  rc = cats_alac_decode_packet(p, bytes, cookie, *out + *used, reserve, &n);
  if (rc)return rc;
  *used += n * cfg->channels;
  *frames = n;
  return 0;
}
/* Successful file decode returns malloc-owned PCM, scalar sample count and
 * config. max_samples is the maximum number of int32_t samples allowed.
 * Output parameters are unchanged on failure. No edit-list trimming. */
static inline int cats_alac_decode_m4a(const uint8_t *file, size_t bytes, size_t max_samples,
                                       int32_t **pcm, size_t *scalar_samples, cats_alac_config *cfg)
{
  cats_alac__span f = {file, bytes}, table, sz, sc, co;
  const uint8_t *cookie = NULL;
  cats_alac_config c;
  uint32_t chunks, packets, constant, scount, idx = 0, chunk, run = 0, per = 0;
  unsigned cw = 4;
  int32_t *out = NULL;
  size_t used = 0, cap = 0;
  int rc = -1;
  if (!file || !pcm || !scalar_samples || !cfg || !max_samples || max_samples > SIZE_MAX / sizeof(int32_t) ||
      cats_alac__m4a_table(f, &table, &cookie) || cats_alac_read_cookie(cookie, &c))return -1;
  if (cats_alac__find_box(table, CATS_ALAC__TAG('s', 't', 's', 'z'), &sz) || sz.n < 12 || cats_alac__cread32(sz.p) ||
      cats_alac__find_box(table, CATS_ALAC__TAG('s', 't', 's', 'c'), &sc) || sc.n < 8 || cats_alac__cread32(sc.p))return -1;
  if (cats_alac__find_box(table, CATS_ALAC__TAG('s', 't', 'c', 'o'), &co)) {
    cw = 8;
    if (cats_alac__find_box(table, CATS_ALAC__TAG('c', 'o', '6', '4'), &co))return -1;
  }
  if (co.n < 8 || cats_alac__cread32(co.p))return -1;
  constant = cats_alac__cread32(sz.p + 4);
  packets = cats_alac__cread32(sz.p + 8);
  scount = cats_alac__cread32(sc.p + 4);
  chunks = cats_alac__cread32(co.p + 4);
  if (!packets || packets > max_samples / c.channels || !chunks || !scount || scount > (sc.n - 8) / 12 ||
      chunks > (co.n - 8) / cw || chunks > packets || (!constant && packets > (sz.n - 12) / 4) || cats_alac__cread32(sc.p + 8) != 1)return -1;
  for (chunk = 0; chunk < chunks; chunk++) {
    const uint8_t *entry = sc.p + 8 + (size_t)run * 12;
    uint64_t off = cw == 4 ? cats_alac__cread32(co.p + 8 + (size_t)chunk * 4) : cats_alac__read64(co.p + 8 + (size_t)chunk * 8);
    uint32_t j;
    size_t remaining = 0;
    if (run < scount && cats_alac__cread32(entry) == chunk + 1) {
      per = cats_alac__cread32(entry + 4);
      if (!per || cats_alac__cread32(entry + 8) != 1)goto done;
      run++;
      if (run < scount && cats_alac__cread32(entry + 12) <= chunk + 1)goto done;
    }
    if (!per || per > packets - idx || cats_alac__media_extent(f, off, &remaining))goto done;
    for (j = 0; j < per; j++, idx++) {
      size_t n = constant ? constant : cats_alac__cread32(sz.p + 12 + (size_t)idx * 4), frames;
      if (!n || n > remaining)goto done;
      rc = cats_alac__append_pcm(file + (size_t)off, n, cookie, &c, &out, &used, &cap, max_samples, &frames);
      if (rc)goto done;
      rc = -1;
      off += n;
      remaining -= n;
    }
  }
  if (idx != packets || run != scount)goto done;
  *pcm = out;
  *scalar_samples = used;
  *cfg = c;
  return 0;
done: free(out);
  return rc;
}
static int cats_alac__caf_var(cats_alac__span p, size_t *at, uint32_t *v)
{
  unsigned i;
  uint32_t x = 0;
  for (i = 0; i < 5; i++) {
    uint8_t b;
    if (*at >= p.n || x > UINT32_MAX / 128)return -1;
    b = p.p[(*at)++];
    x = (x << 7) | (b & 127u);
    if (!(b & 128)) {
      *v = x;
      return 0;
    }
  }
  return -1;
}
static inline int cats_alac_decode_caf(const uint8_t *file, size_t bytes, size_t max_samples,
                                       int32_t **pcm, size_t *scalar_samples, cats_alac_config *cfg)
{
  cats_alac__span desc = {NULL, 0}, kuki = {NULL, 0}, pakt = {NULL, 0}, data = {NULL, 0};
  cats_alac_config c;
  const uint8_t *cookie;
  size_t at = 8, pa = 24, off = 0, used = 0, cap = 0;
  uint64_t count, valid, i;
  uint32_t bpp, fpp, priming, remainder;
  int32_t *out = NULL;
  int rc = -1;
  if (!file || bytes < 8 || memcmp(file, "caff\0\1\0\0", 8) || !pcm || !scalar_samples || !cfg || !max_samples || max_samples > SIZE_MAX / sizeof(int32_t))return -1;
  while (at < bytes) {
    uint64_t len;
    cats_alac__span *target = NULL;
    const uint8_t *p = file + at;
    if (bytes - at < 12)return -1;
    len = cats_alac__read64(p + 4);
    at += 12;
    if (!memcmp(p, "desc", 4))target = &desc;
    else if (!memcmp(p, "kuki", 4))target = &kuki;
    else if (!memcmp(p, "pakt", 4))target = &pakt;
    else if (!memcmp(p, "data", 4))target = &data;
    if (len == UINT64_MAX && target == &data)len = bytes - at;
    if (len > bytes - at)return -1;
    if (target) {
      if (target->p)return -1;
      target->p = file + at;
      target->n = (size_t)len;
    }
    at += (size_t)len;
  }
  if (desc.n < 32 || memcmp(desc.p + 8, "alac", 4) || kuki.n < 24 || pakt.n < 24 || data.n < 4 || cats_alac__cread32(data.p))return -1;
  cookie = kuki.p;
  /* Some CAF writers use the old frma+alac atom wrapper. */
  if (kuki.n >= 48 && !memcmp(kuki.p + 4, "frma", 4) && !memcmp(kuki.p + 16, "alac", 4))cookie += 24;
  else if (kuki.n >= 36 && !memcmp(kuki.p + 4, "alac", 4))cookie += 12;
  if (cats_alac_read_cookie(cookie, &c) || cats_alac__cread32(desc.p + 24) != c.channels)return -1;
  bpp = cats_alac__cread32(desc.p + 16);
  fpp = cats_alac__cread32(desc.p + 20);
  count = cats_alac__read64(pakt.p);
  valid = cats_alac__read64(pakt.p + 8);
  priming = cats_alac__cread32(pakt.p + 16);
  remainder = cats_alac__cread32(pakt.p + 20);
  if (!count || count > max_samples / c.channels || valid > max_samples / c.channels || priming > max_samples / c.channels - valid || remainder > max_samples / c.channels - valid - priming)return -1;
  for (i = 0; i < count; i++) {
    uint32_t n = bpp, samples = fpp;
    size_t frames;
    if ((!bpp && cats_alac__caf_var(pakt, &pa, &n)) || (!fpp && cats_alac__caf_var(pakt, &pa, &samples)) || !n || !samples || n > data.n - 4 - off)goto done;
    rc = cats_alac__append_pcm(data.p + 4 + off, n, cookie, &c, &out, &used, &cap, max_samples, &frames);
    if (rc)goto done;
    rc = -1;
    if ((!fpp && frames != samples) || (fpp && (frames > samples || (i + 1 < count && frames != samples))))goto done;
    off += n;
  }
  if (off != data.n - 4 || pa != pakt.n || used / c.channels < priming)goto done;
  /* FFmpeg CAF muxer advertises count*fpp valid samples even when the
   * final ALAC packet is shorter. Trust the explicit packet length only
   * for this particular zero-padding-metadata pattern. */
  if (fpp && !priming && !remainder && count <= UINT64_MAX / fpp && valid == count * fpp && valid > used / c.channels && valid - used / c.channels < fpp)valid = used / c.channels;
  if (valid > used / c.channels - priming || used / c.channels - priming - valid > remainder)goto done;
  if (priming)memmove(out, out + (size_t)priming * c.channels, (size_t)valid * c.channels * sizeof(*out));
  *pcm = out;
  *scalar_samples = (size_t)valid * c.channels;
  *cfg = c;
  return 0;
done: free(out);
  return rc;
}
/* Incremental decoder for the exact single-track, continuous CATS fMP4
 * profile emitted above. Reject unknown layouts/edits rather than silently
 * misinterpreting them. Not a general ISO BMFF demultiplexer.
 * Each successful push returns malloc-owned, unshifted interleaved PCM.
 * State and outputs remain unchanged on failure; no retained input pointer. */
typedef struct {
  cats_alac_config config;
  uint8_t cookie[24];
  uint64_t samples;
  uint32_t next_sequence;
} cats_alac_fmp4_decoder;
static inline int cats_alac_fmp4_decode_init(cats_alac_fmp4_decoder *state,
    const uint8_t *init, size_t bytes)
{
  cats_alac__span f = {init, bytes}, table;
  const uint8_t *cookie = NULL;
  cats_alac_fmp4_decoder next;
  cats_alac_fmp4_encoder enc;
  uint8_t *canonical = NULL;
  size_t n = 0;
  int rc;
  if (!state || !init || bytes > 4096 || cats_alac__m4a_table(f, &table, &cookie) ||
      cats_alac_read_cookie(cookie, &next.config))return -1;
  /* The canonical init check also validates track ID, media clock,
   * channel layout, empty sample tables, local data reference and trex. */
  rc = cats_alac_fmp4_init(&enc, &next.config, 0, &canonical, &n);
  if (rc)return rc;
  rc = (n == bytes && !memcmp(canonical, init, n)) ? 0 : -1;
  free(canonical);
  if (rc)return rc;
  memcpy(next.cookie, cookie, 24);
  next.samples = 0;
  next.next_sequence = 1;
  *state = next;
  return 0;
}
static inline int cats_alac__expect_box(cats_alac__span parent, size_t *at,
                                        uint32_t wanted, cats_alac__span *body)
{
  uint32_t type;
  return cats_alac__next_box(parent, at, body, &type) || type != wanted ? -1 : 0;
}
static inline int cats_alac_fmp4_decode_push(cats_alac_fmp4_decoder *state,
    const uint8_t *segment, size_t bytes, size_t max_samples, int32_t **pcm, size_t *scalar_samples)
{
  cats_alac__span f = {segment, bytes}, moof, mdat, mfhd, traf, tfhd, tfdt, trun;
  cats_alac_config cfg;
  size_t at = 0, ma = 0, ta = 0, i, off = 0, used = 0, total = 0;
  uint32_t count;
  int32_t *out = NULL;
  int rc;
  if (!state || !segment || !pcm || !scalar_samples || !max_samples || max_samples > SIZE_MAX / sizeof(int32_t) ||
      !state->next_sequence || state->samples > UINT64_MAX / 2 || cats_alac_read_cookie(state->cookie, &cfg))return -1;
  if (cats_alac__expect_box(f, &at, CATS_ALAC__TAG('m', 'o', 'o', 'f'), &moof) ||
      cats_alac__expect_box(f, &at, CATS_ALAC__TAG('m', 'd', 'a', 't'), &mdat) || at != bytes ||
      cats_alac__expect_box(moof, &ma, CATS_ALAC__TAG('m', 'f', 'h', 'd'), &mfhd) || mfhd.n != 8 ||
      cats_alac__cread32(mfhd.p) || cats_alac__cread32(mfhd.p + 4) != state->next_sequence ||
      cats_alac__expect_box(moof, &ma, CATS_ALAC__TAG('t', 'r', 'a', 'f'), &traf) || ma != moof.n ||
      cats_alac__expect_box(traf, &ta, CATS_ALAC__TAG('t', 'f', 'h', 'd'), &tfhd) || tfhd.n != 8 ||
      cats_alac__cread32(tfhd.p) != 0x020000 || cats_alac__cread32(tfhd.p + 4) != 1 ||
      cats_alac__expect_box(traf, &ta, CATS_ALAC__TAG('t', 'f', 'd', 't'), &tfdt) || tfdt.n != 12 ||
      cats_alac__cread32(tfdt.p) != 0x01000000 || cats_alac__read64(tfdt.p + 4) != state->samples * 2 ||
      cats_alac__expect_box(traf, &ta, CATS_ALAC__TAG('t', 'r', 'u', 'n'), &trun) || ta != traf.n || trun.n < 12 ||
      cats_alac__cread32(trun.p) != 0x301 ||
      (size_t)(mdat.p - segment) > INT32_MAX || cats_alac__cread32(trun.p + 8) != (size_t)(mdat.p - segment))return -1;
  count = cats_alac__cread32(trun.p + 4);
  if (!count || count > CATS_ALAC_FMP4_MAX_PACKETS || trun.n != 12 + (size_t)count * 8)return -1;
  for (i = 0; i < count; i++) {
    uint32_t dur = cats_alac__cread32(trun.p + 12 + i * 8), n = cats_alac__cread32(trun.p + 16 + i * 8);
    size_t samples = (size_t)(dur / 2) * cfg.channels;
    if (!dur || (dur & 1) || dur / 2 > cfg.frame_length || !n || n > mdat.n - off || samples > max_samples - total)return -1;
    total += samples;
    off += n;
  }
  if (off != mdat.n || total / cfg.channels > UINT64_MAX / 2 - state->samples)return -1;
  out = (int32_t*)malloc(total * sizeof(*out));
  if (!out)return -2;
  off = 0;
  for (i = 0; i < count; i++) {
    uint32_t dur = cats_alac__cread32(trun.p + 12 + i * 8), n = cats_alac__cread32(trun.p + 16 + i * 8);
    size_t frames = 0, expected = (size_t)(dur / 2) * cfg.channels;
    rc = cats_alac_decode_packet(mdat.p + off, n, state->cookie, out + used, expected, &frames);
    if (rc || frames != dur / 2) {
      free(out);
      return rc ? rc : -1;
    }
    used += expected;
    off += n;
  }
  state->samples += total / cfg.channels;
  state->next_sequence++;
  *pcm = out;
  *scalar_samples = total;
  return 0;
}
/* In-memory convenience decoder; incremental callers should use push above.
 * A prefix ending at a complete fragment is a valid shorter recording. */
static inline int cats_alac_decode_fmp4(const uint8_t *file, size_t bytes, size_t max_samples,
                                        int32_t **pcm, size_t *scalar_samples, cats_alac_config *cfg)
{
  cats_alac__span f = {file, bytes}, body;
  cats_alac_fmp4_decoder state;
  size_t at = 0, start, used = 0, cap = 0, n;
  int32_t *out = NULL,*part = NULL,*q;
  int rc;
  if (!file || !pcm || !scalar_samples || !cfg || !max_samples || max_samples > SIZE_MAX / sizeof(int32_t) ||
      cats_alac__expect_box(f, &at, CATS_ALAC__TAG('f', 't', 'y', 'p'), &body) ||
      cats_alac__expect_box(f, &at, CATS_ALAC__TAG('m', 'o', 'o', 'v'), &body))return -1;
  rc = cats_alac_fmp4_decode_init(&state, file, at);
  if (rc)return rc;
  rc = -1;
  while (at < bytes) {
    start = at;
    if (cats_alac__expect_box(f, &at, CATS_ALAC__TAG('m', 'o', 'o', 'f'), &body) ||
        cats_alac__expect_box(f, &at, CATS_ALAC__TAG('m', 'd', 'a', 't'), &body))goto done;
    rc = cats_alac_fmp4_decode_push(&state, file + start, at - start, max_samples - used, &part, &n);
    if (rc)goto done;
    if (n > cap - used) {
      size_t need = used + n, c = cap ? cap : 256;
      if (c > max_samples)c = max_samples;
      while (c < need) {
        if (c > max_samples / 2) {
          c = max_samples;
          break;
        }
        c *= 2;
      }
      q = (int32_t*)realloc(out, c * sizeof(*out));
      if (!q) {
        rc = -2;
        goto done;
      }
      out = q;
      cap = c;
    }
    memcpy(out + used, part, n * sizeof(*out));
    used += n;
    free(part);
    part = NULL;
    rc = -1;
  }
  if (!used)goto done;
  *pcm = out;
  *scalar_samples = used;
  *cfg = state.config;
  out = NULL;
  rc = 0;
done: free(part);
  free(out);
  return rc;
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
#ifndef CATS_ALAC_API_V1
#define CATS_ALAC_API_V1

/* ALAC in an MP4/M4A or CAF container. */
static inline int cats_alac_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_alac_config c;
  int32_t *p = NULL;
  size_t scalars = 0;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  int caf = n >= 8 && !memcmp(src, "caff", 4);
  if (!caf && (n < 12 || memcmp(src + 4, "ftyp", 4))) {
    return CATS_ERR_FORMAT;
  }
  memset(&c, 0, sizeof c);
  if ((caf ? cats_alac_decode_caf : cats_alac_decode_m4a)(src, n, (size_t)1 << 30, &p, &scalars, &c) || !c.channels) {
    return CATS_ERR_DECODE;
  }
  out->pcm = p;
  out->frames = scalars / c.channels;
  out->channels = c.channels;
  out->sample_rate = c.sample_rate;
  out->bits = c.bit_depth;
  return CATS_OK;
}
static inline int cats_alac_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_alac_config c;
  cats_alac_stats st;
  (void)opt;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  c.sample_rate = in->sample_rate;
  c.channels = in->channels;
  c.bit_depth = in->bits <= 16 ? 16 : in->bits <= 20 ? 20 : in->bits <= 24 ? 24 : 32;
  c.frame_length = 4096;
  if (cats_alac_encode_m4a_ex(in->pcm, in->frames * in->channels, &c, out, out_n, &st, 0)) {
    return CATS_ERR_ENCODE;
  }
  return CATS_OK;
}
#endif /* CATS_ALAC_API_V1 */

/* ---- Streaming decode of ALAC in M4A: read what you need, seek anywhere (borrows `file`, which must stay valid) ----
 *   cats_alac_stream *s = cats_alac_stream_open(file, bytes, &info);   // info: channels/rate/bits/frames
 *   n = cats_alac_stream_read(s, 4096, buf);                           // interleaved int32, returns frames
 *   cats_alac_stream_seek(s, frame);  cats_alac_stream_close(s);
 * Packets are independent, so seeking is exact and costs one packet.  Output equals cats_alac_decode_m4a. */
typedef struct cats_alac_stream {
  const uint8_t *src;
  uint8_t cookie[24];
  cats_alac_config cfg;
  uint32_t packets;
  uint64_t *off, total, pos, wpos;
  uint64_t *start; /* packet positions only for variable-length streams */
  uint32_t *sz;
  int32_t *win;
  size_t winframes;
} cats_alac_stream;
static inline void cats_alac_stream_close(cats_alac_stream *s)
{
  if (s) {
    free(s->start);
    free(s->off);
    free(s->sz);
    free(s->win);
    free(s);
  }
}
static inline cats_alac_stream *cats_alac_stream_open(const uint8_t *file, size_t bytes, cats_audio *info)
{
  cats_alac__span f = {file, bytes}, table, sz, sc, co;
  const uint8_t *cookie = NULL;
  cats_alac_config c;
  uint32_t chunks, packets, constant, scount, idx = 0, chunk, run = 0, per = 0;
  unsigned cw = 4;
  cats_alac_stream *s;
  size_t last = 0;
  if (!file || bytes < 16 || cats_alac__m4a_table(f, &table, &cookie) || cats_alac_read_cookie(cookie, &c))
    return NULL;
  if (cats_alac__find_box(table, CATS_ALAC__TAG('s', 't', 's', 'z'), &sz) || sz.n < 12 || cats_alac__cread32(sz.p) ||
      cats_alac__find_box(table, CATS_ALAC__TAG('s', 't', 's', 'c'), &sc) || sc.n < 8 || cats_alac__cread32(sc.p))
    return NULL;
  if (cats_alac__find_box(table, CATS_ALAC__TAG('s', 't', 'c', 'o'), &co)) {
    cw = 8;
    if (cats_alac__find_box(table, CATS_ALAC__TAG('c', 'o', '6', '4'), &co))
      return NULL;
  }
  if (co.n < 8 || cats_alac__cread32(co.p))
    return NULL;
  constant = cats_alac__cread32(sz.p + 4);
  packets = cats_alac__cread32(sz.p + 8);
  scount = cats_alac__cread32(sc.p + 4);
  chunks = cats_alac__cread32(co.p + 4);
  if (!packets || !chunks || !scount || scount > (sc.n - 8) / 12 || chunks > (co.n - 8) / cw || chunks > packets ||
      (!constant && packets > (sz.n - 12) / 4) || cats_alac__cread32(sc.p + 8) != 1)
    return NULL;
  s = (cats_alac_stream *)calloc(1, sizeof *s);
  if (!s)
    return NULL;
  s->src = file;
  s->cfg = c;
  s->packets = packets;
  memcpy(s->cookie, cookie, 24);
  s->off = (uint64_t *)malloc((size_t)packets * sizeof *s->off);
  s->sz = (uint32_t *)malloc((size_t)packets * sizeof *s->sz);
  s->win = (int32_t *)malloc((size_t)c.frame_length * c.channels * sizeof *s->win);
  if (!s->off || !s->sz || !s->win)
    goto fail;
  for (chunk = 0; chunk < chunks; chunk++) {
    const uint8_t *entry = sc.p + 8 + (size_t)run * 12;
    uint64_t off = cw == 4 ? cats_alac__cread32(co.p + 8 + (size_t)chunk * 4) : cats_alac__read64(co.p + 8 + (size_t)chunk * 8);
    uint32_t j;
    size_t remaining = 0;
    if (run < scount && cats_alac__cread32(entry) == chunk + 1) {
      per = cats_alac__cread32(entry + 4);
      if (!per || cats_alac__cread32(entry + 8) != 1)
        goto fail;
      run++;
      if (run < scount && cats_alac__cread32(entry + 12) <= chunk + 1)
        goto fail;
    }
    if (!per || per > packets - idx || cats_alac__media_extent(f, off, &remaining))
      goto fail;
    for (j = 0; j < per; j++, idx++) {
      size_t n = constant ? constant : cats_alac__cread32(sz.p + 12 + (size_t)idx * 4);
      if (!n || n > remaining)
        goto fail;
      /* The cookie specifies a maximum. A short packet can occur anywhere.
       * Read the sample count from the first element without decoding PCM. */
      cats_alac__reader r = {file + (size_t)off, (n < 7 ? n : 7) * 8, 19, 0};
      if (n < 3) goto fail;
      unsigned header = cats_alac__get(&r, 4);
      unsigned samples = (header & 8) ? cats_alac__get(&r, 32) : c.frame_length;
      if (r.bad || !samples || samples > c.frame_length) goto fail;
      if (!s->start && samples != c.frame_length && idx + 1 < packets) {
        s->start = (uint64_t *)calloc(packets, sizeof *s->start);
        if (!s->start) goto fail;
        for (uint32_t k = 0; k < idx; ++k) s->start[k] = (uint64_t)k * c.frame_length;
      }
      if (s->start) s->start[idx] = s->total;
      s->total += samples;
      s->off[idx] = off;
      s->sz[idx] = (uint32_t)n;
      off += n;
      remaining -= n;
    }
  }
  if (idx != packets || run != scount)
    goto fail;
  /* Keep the full validation of the final packet. */
  if (cats_alac_decode_packet(file + (size_t)s->off[packets - 1], s->sz[packets - 1], s->cookie, s->win,
                              (size_t)c.frame_length * c.channels, &last) || !last)
    goto fail;
  if (s->total > SIZE_MAX) goto fail;
  if (info) {
    memset(info, 0, sizeof *info);
    info->frames = (size_t)s->total;
    info->channels = c.channels;
    info->sample_rate = c.sample_rate;
    info->bits = c.bit_depth;
  }
  return s;
fail:
  cats_alac_stream_close(s);
  return NULL;
}
static inline int cats_alac_stream_seek(cats_alac_stream *s, uint64_t frame)
{
  if (!s)
    return CATS_ERR_ARG;
  s->pos = frame > s->total ? s->total : frame;
  return CATS_OK;
}
static inline uint64_t cats_alac_stream_tell(const cats_alac_stream *s) { return s ? s->pos : 0; }
/* Returns frames written (< `frames` only at the end or on a damaged packet). */
static inline size_t cats_alac_stream_read(cats_alac_stream *s, size_t frames, int32_t *out)
{
  size_t done = 0;
  const unsigned ch = s ? s->cfg.channels : 0;
  while (s && done < frames && s->pos < s->total) {
    if (!s->winframes || s->pos < s->wpos || s->pos >= s->wpos + s->winframes) {
      uint32_t k = (uint32_t)(s->pos / s->cfg.frame_length);
      if (s->start) {
        uint32_t lo = 0, hi = s->packets;
        while (hi - lo > 1) {
          uint32_t mid = lo + (hi - lo) / 2;
          if (s->start[mid] <= s->pos) lo = mid;
          else hi = mid;
        }
        k = lo;
      }
      size_t got = 0;
      s->winframes = 0;
      if (k >= s->packets || cats_alac_decode_packet(s->src + (size_t)s->off[k], s->sz[k], s->cookie, s->win,
                                                     (size_t)s->cfg.frame_length * ch, &got) || !got)
        break;
      s->wpos = s->start ? s->start[k] : (uint64_t)k * s->cfg.frame_length;
      s->winframes = got;
      if (s->pos < s->wpos || s->pos >= s->wpos + s->winframes)
        break;
    }
    {
      size_t off = (size_t)(s->pos - s->wpos), take = s->winframes - off;
      if (take > frames - done)
        take = frames - done;
      memcpy(out + done * ch, s->win + off * ch, take * ch * sizeof(int32_t));
      done += take;
      s->pos += take;
    }
  }
  return done;
}

#undef CATS_ALAC__TAG
/* ==== cats common API (end) ==== */
