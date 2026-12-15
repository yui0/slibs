/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_wavpack.h v1421 - standalone WavPack integer, float, DSD and hybrid codec.
 * Independent implementation of the public WavPack 4/5 format. Original buffer, search,
 * predictor selection, framing and public API. No external runtime codec.
 * PCM signed, right-aligned, interleaved. Returned arrays owned by caller/free.
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_wavpack_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_wavpack_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_wavpack_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_wavpack_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossless.
 */
#ifndef CATS_WAVPACK_H
#define CATS_WAVPACK_H
#include <stdint.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_WAVPACK_OK 0
#define CATS_WAVPACK_INVALID -1
#define CATS_WAVPACK_MEMORY -2
#define CATS_WAVPACK_UNSUPPORTED -3
#define CATS_WAVPACK_CORRUPT -4
#define CATS_WAVPACK_MAX_BLOCK 65536u
#define CATS_WAVPACK_MAX_DECODE_BLOCK 131072u
#define CATS_WAVPACK_LIMIT 1048576u
/* channel_mask=0 selects standard layout; block_frames=0 selects 8192.
 * 8,16,24,32 bit PCM; 1..8 channels; 6000..384000 Hz. */
typedef struct cats_wavpack_format {
  unsigned sample_rate, channels, bits, block_frames;
  uint32_t channel_mask;
} cats_wavpack_format;
typedef struct cats_wv_buf {
  uint8_t *p;
  size_t n, cap;
  int err;
} cats_wv_buf;
static inline uint16_t cats_wv_r16(const uint8_t *p)
{
  return (uint16_t)(p[0] | ((unsigned)p[1] << 8));
}
static inline uint32_t cats_wv_r32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void cats_wv_w16(uint8_t *p, unsigned v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}
static inline void cats_wv_w32(uint8_t *p, uint32_t v)
{
  unsigned i;
  for (i = 0; i < 4; i++)p[i] = (uint8_t)(v >> (i * 8));
}
static inline int32_t cats_wv_signed(uint32_t u)
{
  return u <= INT32_MAX ? (int32_t)u : -(int32_t)(UINT32_MAX - u) -1;
}
static inline int64_t cats_wv_floor(int64_t x, unsigned n)
{
  int64_t d = (int64_t)1 << n;
  return x >= 0 ? x / d : -1 - ((-1 - x) / d);
}
static inline unsigned cats_wv_width(uint32_t u)
{
  unsigned n = 0;
  while (u) {
    u >>= 1;
    n++;
  }
  return n;
}
static inline int cats_wv_grow(cats_wv_buf *b, size_t more)
{
  size_t need, c;
  uint8_t *p;
  if (b->err)return 0;
  if (more > SIZE_MAX - b->n) {
    b->err = CATS_WAVPACK_MEMORY;
    return 0;
  }
  need = b->n + more;
  if (need <= b->cap)return 1;
  c = b->cap ? b->cap : 256;
  while (c < need) {
    if (c > SIZE_MAX / 2) {
      c = need;
      break;
    }
    c *= 2;
  }
  p = (uint8_t*)realloc(b->p, c);
  if (!p) {
    b->err = CATS_WAVPACK_MEMORY;
    return 0;
  }
  b->p = p;
  b->cap = c;
  return 1;
}
static inline void cats_wv_append(cats_wv_buf *b, const void *p, size_t n)
{
  if (n && cats_wv_grow(b, n)) {
    memcpy(b->p + b->n, p, n);
    b->n += n;
  }
}
static inline void cats_wv_byte(cats_wv_buf *b, unsigned v)
{
  uint8_t x = (uint8_t)v;
  cats_wv_append(b, &x, 1);
}
static inline void cats_wv_meta(cats_wv_buf *b, unsigned id, const void *p, size_t n)
{
  size_t words = (n + 1) / 2;
  unsigned large = words > 255;
  cats_wv_byte(b, id | ((n & 1) ? 64 : 0) | (large ? 128 : 0));
  cats_wv_byte(b, (unsigned)words);
  if (large) {
    cats_wv_byte(b, (unsigned)(words >> 8));
    cats_wv_byte(b, (unsigned)(words >> 16));
  }
  cats_wv_append(b, p, n);
  if (n & 1)cats_wv_byte(b, 0);
}
typedef struct cats_wv_bits {
  cats_wv_buf b;
  uint64_t acc;
  unsigned used;
} cats_wv_bits;
static inline void cats_wv_put(cats_wv_bits *s, uint32_t v, unsigned n)
{
  if (!n)return;
  s->acc |= (uint64_t)v << s->used;
  s->used += n;
  while (s->used >= 8) {
    cats_wv_byte(&s->b, (unsigned)s->acc);
    s->acc >>= 8;
    s->used -= 8;
  }
}
static inline void cats_wv_finish(cats_wv_bits *s)
{
  if (s->used)cats_wv_put(s, (1u << (8-s->used)) - 1, 8 - s->used);
  if (s->b.n & 1)cats_wv_byte(&s->b, 255);
}
static inline void cats_wv_unary(cats_wv_bits *s, unsigned n)
{
  /* callers cap unary length */while (n >= 16) {
    cats_wv_put(s, 65535, 16);
    n -= 16;
  }
  cats_wv_put(s, (1u << n) -1, n + 1);
}
static inline void cats_wv_extended(cats_wv_bits *s, uint32_t n)
{
  unsigned k = cats_wv_width(n);
  cats_wv_unary(s, k);
  if (k > 1)cats_wv_put(s, n - ((uint32_t)1 << (k - 1)), k - 1);
}
static inline void cats_wv_prefix(cats_wv_bits *s, uint32_t n)
{
  if (n < 16)cats_wv_unary(s, n);
  else {
    cats_wv_unary(s, 16);
    cats_wv_extended(s, n - 16);
  }
}
typedef struct cats_wv_reader {
  const uint8_t *p;
  size_t n, pos;
  unsigned bit;
  int err;
} cats_wv_reader;
static inline uint32_t cats_wv_get(cats_wv_reader *r, unsigned n)
{
  uint32_t v = 0;
  unsigned i;
  if (n > 32) {
    r->err = 1;
    return 0;
  }
  for (i = 0; i < n; i++) {
    if (r->pos >= r->n) {
      r->err = 1;
      return 0;
    }
    v |= (uint32_t)((r->p[r->pos] >> r->bit) & 1u) << i;
    if (++r->bit == 8) {
      r->bit = 0;
      r->pos++;
    }
  }
  return v;
}
static inline unsigned cats_wv_run(cats_wv_reader *r, unsigned max)
{
  unsigned n = 0;
  while (cats_wv_get(r, 1)) {
    if (++n > max) {
      r->err = 1;
      break;
    }
  }
  return n;
}
static inline uint32_t cats_wv_readext(cats_wv_reader *r)
{
  unsigned k = cats_wv_run(r, 31);
  if (r->err)return 0;
  return k < 2 ? k : ((uint32_t)1 << (k - 1)) | cats_wv_get(r, k - 1);
}
/* Each median uses four fractional bits. Three nested magnitude intervals. */
typedef struct cats_wv_model {
  uint32_t m[2][3];
  unsigned one, zero;
  uint32_t zeros;
} cats_wv_model;
static inline uint32_t cats_wv_median(uint32_t m)
{
  return (m >> 4) +1;
}
static inline void cats_wv_adapt(uint32_t *m, unsigned i, int up)
{
  uint32_t d = 128u >> i;
  if (up) * m += ((*m + d) / d) * 5u;
  else *m -= ((*m + d - 2) / d) * 2u;
}
static inline unsigned cats_wv_class(const uint32_t *m, uint32_t x)
{
  uint32_t a = cats_wv_median(m[0]), b = cats_wv_median(m[1]), c = cats_wv_median(m[2]);
  if (x < a)return 0;
  x -= a;
  if (x < b)return 1;
  return 2 + (x - b) / c;
}
static inline uint32_t cats_wv_mag(int32_t v)
{
  return v < 0 ? ~(uint32_t)v : (uint32_t)v;
}
static inline int cats_wv_interval(uint32_t *m, uint32_t k, uint32_t *base, uint32_t *span)
{
  unsigned i, idx = k < 2 ? k : 2;
  uint64_t start = 0;
  for (i = 0; i < idx; i++) {
    start += cats_wv_median(m[i]);
    cats_wv_adapt(&m[i], i, 1);
  }
  *span = cats_wv_median(m[idx]);
  if (k > 2)start += (uint64_t)(k - 2) * (*span);
  cats_wv_adapt(&m[idx], idx, k > 2);
  if (start > INT32_MAX || *span > 0x8000000u)return 0;
  *base = (uint32_t)start;
  return 1;
}
static inline void cats_wv_tail(cats_wv_bits *s, uint32_t off, uint32_t span)
{
  unsigned k = cats_wv_width(span - 1);
  uint32_t shortn;
  if (!k)return;
  shortn = ((uint32_t)1 << k) - span;
  if (off < shortn)cats_wv_put(s, off, k - 1);
  else {
    uint32_t v = off + shortn;
    cats_wv_put(s, v >> 1, k - 1);
    cats_wv_put(s, v & 1, 1);
  }
}
static inline uint32_t cats_wv_untail(cats_wv_reader *r, uint32_t span)
{
  unsigned k = cats_wv_width(span - 1);
  uint32_t shortn, v;
  if (!k)return 0;
  shortn = ((uint32_t)1 << k) - span;
  v = cats_wv_get(r, k - 1);
  return v < shortn ? v : 2 * v - shortn + cats_wv_get(r, 1);
}
static inline int cats_wv_eligible(const cats_wv_model *m)
{
  return !m->one && !m->zero && m->m[0][0] < 2 && m->m[1][0] < 2;
}
/* Invert the decoder's unary lookahead: odd prefix predicts nonzero class
 * in the next word, even prefix implies next class zero. */
static inline int cats_wv_entropy_encode(cats_wv_bits *s, const int32_t *v, size_t n, unsigned ch, const uint32_t seed[2][3])
{
  cats_wv_model m;
  size_t i = 0;
  int after_run = 0;
  memset(&m, 0, sizeof(m));
  memcpy(m.m, seed, sizeof(m.m));
  while (i < n) {
    unsigned c = (unsigned)(i % ch);
    uint32_t x, k, base, span;
    if (cats_wv_eligible(&m) && !after_run) {
      if (!v[i]) {
        size_t j = i + 1;
        while (j < n && !v[j])j++;
        cats_wv_extended(s, (uint32_t)(j - i));
        memset(m.m, 0, sizeof(m.m));
        i = j;
        after_run = 1;
        continue;
      }
      cats_wv_extended(s, 0);
    }
    after_run = 0;
    x = cats_wv_mag(v[i]);
    k = cats_wv_class(m.m[c], x);
    if (!cats_wv_interval(m.m[c], k, &base, &span) || x < base || x - base >= span)return 0;
    if (m.zero) {
      if (k)return 0;
      m.zero = 0;
    } else {
      unsigned next = (i + 1 < n && cats_wv_class(m.m[(i + 1) % ch], cats_wv_mag(v[i + 1])) != 0);
      if (k < m.one)return 0;
      cats_wv_prefix(s, 2 * (k - m.one) + next);
      m.one = next;
      m.zero = !next;
    }
    cats_wv_tail(s, x - base, span);
    cats_wv_put(s, v[i] < 0, 1);
    i++;
  }
  cats_wv_finish(s);
  return !s->b.err;
}
static inline int cats_wv_entropy_get(cats_wv_reader *r, cats_wv_model *m, unsigned c, int32_t *value)
{
  uint32_t k, base, span, x;
  if (cats_wv_eligible(m)) {
    if (m->zeros) {
      if (--m->zeros) {
        *value = 0;
        return 1;
      }
    } else {
      m->zeros = cats_wv_readext(r);
      if (r->err)return 0;
      if (m->zeros) {
        memset(m->m, 0, sizeof(m->m));
        *value = 0;
        return 1;
      }
    }
  }
  if (m->zero) {
    k = 0;
    m->zero = 0;
  } else {
    uint32_t u = cats_wv_run(r, 16);
    if (u == 16) {
      uint32_t more = cats_wv_readext(r);
      if (more > UINT32_MAX - 16)return 0;
      u += more;
    }
    if (r->err)return 0;
    k = (u >> 1) + m->one;
    m->one = u & 1;
    m->zero = !m->one;
  }
  if (!cats_wv_interval(m->m[c], k, &base, &span))return 0;
  x = cats_wv_untail(r, span);
  if (x >= span || x > INT32_MAX - base)return 0;
  x += base;
  *value = cats_wv_get(r, 1) ? cats_wv_signed(~x) : (int32_t)x;
  return !r->err;
}
static const unsigned cats_wv_rates[15] = {6000, 8000, 9600, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000, 64000, 88200, 96000, 192000};
static inline unsigned cats_wv_rate_index(unsigned rate)
{
  unsigned i;
  for (i = 0; i < 15; i++)if (cats_wv_rates[i] == rate)break;
  return i;
}
static inline uint32_t cats_wv_default_mask(unsigned ch)
{
  static const uint32_t m[] = {0, 4, 3, 7, 0x33, 0x37, 0x3f, 0x70f, 0x63f};
  return ch <= 8 ? m[ch] : 0;
}
static inline unsigned cats_wv_pop(uint32_t m)
{
  unsigned n = 0;
  while (m) {
    m &= m - 1;
    n++;
  }
  return n;
}
static inline int cats_wv_valid(const cats_wavpack_format *f)
{
  return f && f->channels >= 1 && f->channels <= 8 && (f->bits == 8 || f->bits == 16 || f->bits == 24 || f->bits == 32) && f->sample_rate >= 6000 && f->sample_rate <= 384000&&(!f->channel_mask||cats_wv_pop(f->channel_mask)==f->channels) && f->block_frames <= CATS_WAVPACK_MAX_BLOCK;
}
static inline int cats_wv_inrange(int32_t v, unsigned bits)
{
  return bits == 32 || ((int64_t)v >= -((int64_t)1 << (bits - 1)) && (int64_t)v < ((int64_t)1 << (bits - 1)));
}
/* Candidate prediction uses fixed or adaptive WavPack decorrelation, with
 * independent, delayed, second-order, or damped second-order models.
 * The actual emitted byte count (not a proxy) chooses the winning model. */
typedef struct cats_wv_choice {
  unsigned term, delta, weight;
} cats_wv_choice;
static inline int cats_wv_residual(const int32_t *v, int32_t *r, size_t frames, unsigned ch, unsigned joint, cats_wv_choice mode)
{
  size_t i;
  unsigned c;
  int w[2] = {(int)mode.weight, (int)mode.weight};
  int32_t history[2][8] = {{0}};
  for (i = 0; i < frames; i++) {
    int32_t x[2] = {v[i * ch], 0};
    if (ch == 2) {
      x[1] = v[i * ch + 1];
      if (joint) {
        x[0] -= x[1];
        x[1] += (int32_t)cats_wv_floor(x[0], 1);
      }
    }
    for (c = 0; c < ch; c++) {
      int64_t pred;
      unsigned lag = mode.term, idx = (unsigned)i & 7;
      int32_t residual;
      int64_t value;
      if (lag == 17 || lag == 18) {
        int32_t a = history[c][(idx + 7) & 7], b = history[c][(idx + 6) & 7];
        pred = lag == 17 ? 2 * (int64_t)a - b : cats_wv_floor(3 * (int64_t)a - b, 1);
      } else pred = lag ? history[c][(idx + 8 - lag) & 7] : 0;
      value = (int64_t)x[c] - cats_wv_floor(w[c] * pred + 512, 10);
      if (value < -INT32_C(134217728) || value > INT32_C(134217727))return 0;
      residual = (int32_t)value;
      r[i * ch + c] = residual;
      if (pred && residual)w[c] += (pred < 0) == (residual < 0) ? (int)mode.delta : -(int)mode.delta;
      history[c][idx] = x[c];
    }
  }
  return 1;
}
/* Power-of-two initial medians derived from mean magnitude. The exact
 * log representation of 2^k is (k+1)*256, avoiding floating point tables. */
static inline void cats_wv_seed(const int32_t *v, size_t frames, unsigned ch, uint32_t seed[2][3], uint8_t meta[12])
{
  unsigned c, j;
  size_t i;
  memset(seed, 0, 6 * sizeof(uint32_t));
  memset(meta, 0, 12);
  for (c = 0; c < ch; c++) {
    uint64_t sum = 0;
    uint32_t mean;
    unsigned k;
    for (i = 0; i < frames; i++)sum += cats_wv_mag(v[i * ch + c]);
    mean = (uint32_t)(sum / frames);
    if (!mean)continue;
    k = cats_wv_width(mean) +1;/* medians are in sixteenths */if (k > 26)k = 26;
    for (j = 0; j < 3; j++) {
      unsigned p = k + j;
      seed[c][j] = (uint32_t)1 << p;
      cats_wv_w16(meta + 6 * c + 2 * j, (p + 1) * 256);
    }
  }
}
/* Float mode operates on IEEE 754 binary32 bit patterns, without FP arithmetic.
 * A block-wide exponent aligns the mantissas into signed integer core values;
 * the WVX stream retains all bits lost in alignment and exceptional values. */
static inline unsigned cats_wv_fexp(uint32_t u)
{
  return (u >> 23) & 255u;
}
static inline unsigned cats_wv_fshift(unsigned e, unsigned max)
{
  return e ? max - e : max ? max - 1 : 0;
}
static inline int32_t cats_wv_fcore(uint32_t u, unsigned max)
{
  unsigned e = cats_wv_fexp(u), sh;
  uint32_t v;
  if (e == 255)v = 0x1000000u;
  else {
    sh = cats_wv_fshift(e, max);
    v = (u & 0x7fffffu) | (e ? 0x800000u : 0);
    v = sh >= 25 ? 0 : v >> sh;
  }
  return u >> 31 ? -(int32_t)v : (int32_t)v;
}
static inline uint32_t cats_wv_fcrc(uint32_t crc, uint32_t u)
{
  return crc * 27u+(u & 0x7fffffu) * 9u+cats_wv_fexp(u) * 3u+(u >> 31);
}
static inline void cats_wv_float_write(cats_wv_bits *x, uint32_t u, int32_t core, unsigned max, unsigned flags)
{
  unsigned e = cats_wv_fexp(u), sh;
  uint32_t m = u & 0x7fffffu;
  if (e == 255) {
    cats_wv_put(x, m != 0, 1);
    if (m)cats_wv_put(x, m, 23);
    return;
  }
  if (!core) {
    if (flags & 8) {
      unsigned nonzero = e || m;
      cats_wv_put(x, nonzero, 1);
      if (nonzero) {
        cats_wv_put(x, m, 23);
        if (max >= 25)cats_wv_put(x, e, 8);
        cats_wv_put(x, u >> 31, 1);
      } else if (flags & 16)cats_wv_put(x, u >> 31, 1);
    }
    return;
  }
  sh = cats_wv_fshift(e, max);
  if (sh && (flags & 4))cats_wv_put(x, m & ((1u << sh) -1), sh);
  else if (sh && (flags & 2))cats_wv_put(x, m & 1, 1);
}
static inline int cats_wv_encode_block(cats_wv_buf *out, const int32_t *pcm, size_t index, unsigned frames, unsigned total, const cats_wavpack_format *f, unsigned start, unsigned ch, unsigned group_flags, uint32_t mask, unsigned float_mode)
{
  size_t n = (size_t)frames * ch, i, old = out->n;
  unsigned c, j, t, bj = 0, rate = cats_wv_rate_index(f->sample_rate), mag = 0, extra = f->bits == 32 ? 8 : 0, low_shift = 0, low_kind = 0, core_shift, fmax = 0, fflags = 0, fshift = 0;
  cats_wv_choice best_mode = {0, 0, 0};
  uint32_t crc = UINT32_MAX, xcrc = UINT32_MAX, seed[2][3];
  uint8_t hdr[32], ent[12], best_ent[12], z[16] = {0};
  cats_wv_bits best;
  cats_wv_buf block;
  int32_t *v = NULL,*r = NULL;
  int rc = CATS_WAVPACK_MEMORY;
  static const cats_wv_choice modes[] = {{0, 0, 0}, {1, 0, 1024}, {2, 0, 1024}, {3, 0, 1024}, {4, 0, 1024}, {8, 0, 1024}, {17, 0, 1024}, {18, 0, 1024}, {1, 2, 0}, {1, 2, 1024}, {17, 2, 0}, {17, 2, 1024}, {18, 2, 0}, {18, 2, 1024}};
  memset(&best, 0, sizeof(best));
  memset(&block, 0, sizeof(block));
  v = (int32_t*)malloc(n * sizeof(*v));
  r = (int32_t*)malloc(n * sizeof(*r));
  if (!v || !r)goto done;
  if (float_mode) {
    unsigned zeros = 0, ones = 0, mixed = 0;
    uint32_t ored = 0;
    extra = 0;
    for (i = 0; i < frames; i++)for (c = 0; c < ch; c++) {
        unsigned e = cats_wv_fexp((uint32_t)pcm[(index + i) * f->channels + start + c]);
        if (e != 255 && e > fmax)fmax = e;
      }
    for (i = 0; i < frames; i++)for (c = 0; c < ch; c++) {
        uint32_t u = (uint32_t)pcm[(index + i) * f->channels + start + c], m = u & 0x7fffffu;
        unsigned e = cats_wv_fexp(u);
        int32_t q = cats_wv_fcore(u, fmax);
        unsigned sh = e == 255 ? 0 : cats_wv_fshift(e, fmax);
        ored |= q < 0 ? 0u-(uint32_t)q : (uint32_t)q;
        if (e == 255)fflags |= 32;
        else if (!q) {
          if (e || m)fflags |= 8;
          else if (u >> 31)fflags |= 24;
        } else if (sh) {
          uint32_t mask1 = (1u << sh) -1, tail = m & mask1;
          if (!tail)zeros++;
          else if (tail == mask1)ones++;
          else mixed++;
        }
      }
    if (mixed)fflags |= 4;
    else if (ones)fflags |= zeros ? 2 : 1;
    /* Remove common core trailing zeros only when no lost fraction bits
     * need a separate restoration policy; specials are still exact. */
    if (!(fflags & 7) && ored)while (fshift < 24 && !(ored & (1u << fshift)))fshift++;
  } else if (f->bits == 32) {
    uint32_t any = 0, all = UINT32_MAX;
    for (i = 0; i < frames; i++)for (c = 0; c < ch; c++) {
        uint32_t u = (uint32_t)pcm[(index + i) * f->channels + start + c];
        any |= u;
        all &= u;
      }
    if (!(any & 1)) {
      low_kind = 1;
      while (low_shift < 8 && !(any & (1u << low_shift)))low_shift++;
    } else if (all & 1) {
      low_kind = 2;
      while (low_shift < 8 && (all & (1u << low_shift)))low_shift++;
    }/* Avoid mixed WVX+INT32 shifts: legacy FFmpeg validates WVX CRC before
         * suffix reconstruction, while the reference decoder checks after it. */
    if (low_shift < 8) {
      low_shift = 0;
      low_kind = 0;
    }
    extra = 8 - low_shift;
  }
  core_shift = extra + low_shift;
  for (i = 0; i < frames; i++)for (c = 0; c < ch; c++) {
      int32_t x = pcm[(index + i) * f->channels + start + c];
      uint32_t u = (uint32_t)cats_wv_floor(x, low_shift);
      v[i * ch + c] = float_mode ? (int32_t)cats_wv_floor(cats_wv_fcore((uint32_t)x, fmax), fshift) : (int32_t)cats_wv_floor(x, core_shift);
      crc = crc * 3 + (uint32_t)v[i * ch + c];
      xcrc = float_mode ? cats_wv_fcrc(xcrc, (uint32_t)x) : xcrc * 9 + (u & 65535) * 3 + (u >> 16);
      {
        unsigned w = cats_wv_width(cats_wv_mag(v[i * ch + c]));
        if (w > mag)mag = w;
      }
    }
  for (j = 0; j < (ch == 2 ? 2u : 1u); j++)for (t = 0; t < sizeof(modes) / sizeof(modes[0]); t++) {
      cats_wv_bits trial;
      unsigned seeded;
      cats_wv_choice mode = modes[t];
      if (!cats_wv_residual(v, r, frames, ch, j, mode))continue;
      for (seeded = 0; seeded < 2; seeded++) {
        size_t score, bscore;
        unsigned lag = mode.term > 8 ? 2 : mode.term ? mode.term : 1, bestlag = best_mode.term > 8 ? 2 : best_mode.term ? best_mode.term : 1;
        memset(&trial, 0, sizeof(trial));
        if (seeded)cats_wv_seed(r, frames, ch, seed, ent);
        else {
          memset(seed, 0, sizeof(seed));
          memset(ent, 0, sizeof(ent));
        }
        if (!cats_wv_entropy_encode(&trial, r, n, ch, (const uint32_t (*)[3])seed)) {
          free(trial.b.p);
          continue;
        }
        score = trial.b.n + 2u * lag * ch;
        bscore = best.b.n + 2u * bestlag * ch;
        if (!best.b.p || score < bscore) {
          free(best.b.p);
          best = trial;
          best_mode = mode;
          bj = j;
          memcpy(best_ent, ent, sizeof(ent));
        } else free(trial.b.p);
      }
    }
  if (!best.b.p)goto done;
  memset(hdr, 0, sizeof(hdr));
  memcpy(hdr, "wvpk", 4);
  cats_wv_w16(hdr + 8, 0x410);
  cats_wv_w32(hdr + 12, total);
  cats_wv_w32(hdr + 16, (uint32_t)index);
  cats_wv_w32(hdr + 20, frames);
  cats_wv_w32(hdr + 24, (f->bits / 8 - 1) | (ch == 1 ? 4u : 0) | (bj ? 16u : 0) | (float_mode ? 128u : f->bits == 32 ? 256u : 0) | group_flags | (mag << 18) | (rate << 23));
  cats_wv_w32(hdr + 28, crc);
  cats_wv_append(&block, hdr, 32);
  if (rate == 15) {
    cats_wv_w32(z, f->sample_rate);
    cats_wv_meta(&block, 0x27, z, 3);
    memset(z, 0, sizeof(z));
  }
  if ((group_flags & 0x800) && (f->channels > 2 || mask != cats_wv_default_mask(f->channels))) {
    z[0] = (uint8_t)f->channels;
    cats_wv_w32(z + 1, mask);
    cats_wv_meta(&block, 0x0d, z, 5);
    memset(z, 0, sizeof(z));
  }
  {
    unsigned term = best_mode.term ? best_mode.term : 1, lag = term > 8 ? 2 : term;
    uint8_t history[32] = {0};
    z[0] = (uint8_t)(term + 5 + 32 * best_mode.delta);
    cats_wv_meta(&block, 2, z, 1);
    memset(z, best_mode.weight ? 127 : 0, ch);
    cats_wv_meta(&block, 3, z, ch);
    cats_wv_meta(&block, 4, history, 2 * lag * ch);
    memset(z, 0, sizeof(z));
  }
  cats_wv_meta(&block, 5, best_ent, ch * 6);
  if (float_mode) {
    z[0] = (uint8_t)fflags;
    z[1] = (uint8_t)fshift;
    z[2] = (uint8_t)fmax;
    z[3] = 127;
    cats_wv_meta(&block, 8, z, 4);
  } else if (f->bits == 32) {
    z[0] = (uint8_t)extra;
    if (low_shift)z[low_kind] = (uint8_t)low_shift;
    cats_wv_meta(&block, 9, z, 4);
  }
  cats_wv_meta(&block, 10, best.b.p, best.b.n);
  if (float_mode && (fflags & (2 | 4 | 8 | 32))) {
    cats_wv_bits ex;
    memset(&ex, 0, sizeof(ex));
    cats_wv_w32(z, xcrc);
    cats_wv_append(&ex.b, z, 4);
    for (i = 0; i < frames; i++)for (c = 0; c < ch; c++) {
        uint32_t u = (uint32_t)pcm[(index + i) * f->channels + start + c];
        cats_wv_float_write(&ex, u, cats_wv_fcore(u, fmax), fmax, fflags);
      }
    cats_wv_finish(&ex);
    if (ex.b.err) {
      free(ex.b.p);
      goto done;
    }
    if (ex.b.n == 4) {
      cats_wv_byte(&ex.b, 255);
      cats_wv_byte(&ex.b, 255);
    }
    if (ex.b.err) {
      free(ex.b.p);
      goto done;
    }
    cats_wv_meta(&block, 12, ex.b.p, ex.b.n);
    free(ex.b.p);
  } else if (extra) {
    cats_wv_bits ex;
    memset(&ex, 0, sizeof(ex));
    cats_wv_w32(z, xcrc);
    cats_wv_append(&ex.b, z, 4);
    for (i = 0; i < frames; i++)for (c = 0; c < ch; c++) {
        uint32_t u = (uint32_t)cats_wv_floor(pcm[(index + i) * f->channels + start + c], low_shift);
        cats_wv_put(&ex, u & ((1u << extra) -1), extra);
      }
    cats_wv_finish(&ex);
    if (ex.b.err) {
      free(ex.b.p);
      goto done;
    }
    cats_wv_meta(&block, 12, ex.b.p, ex.b.n);
    free(ex.b.p);
  }
  if (block.err || block.n > CATS_WAVPACK_LIMIT)goto done;
  cats_wv_w32(block.p + 4, (uint32_t)(block.n - 8));
  cats_wv_append(out, block.p, block.n);
  if (out->err)goto done;
  rc = 0;
done: if (rc)out->n = old;
  free(v);
  free(r);
  free(best.b.p);
  free(block.p);
  return rc;
}
/* Pair canonical left/right speakers; keep center and LFE independent. */
static inline unsigned cats_wv_pair(uint32_t mask, unsigned start, unsigned channels)
{
  unsigned bit, idx = 0;
  uint32_t a = 0, b = 0;
  for (bit = 0; bit < 32; bit++)if (mask & ((uint32_t)1 << bit)) {
      if (idx == start)a = (uint32_t)1 << bit;
      if (idx == start + 1)b = (uint32_t)1 << bit;
      idx++;
    }
  if (start + 1 >= channels)return 1;
  return (a == 1 && b == 2) || (a == 16 && b == 32) || (a == 64 && b == 128) || (a == 512 && b == 1024) || (a == 4096 && b == 16384) || (a == 32768 && b == 131072) ? 2 : 1;
}
static inline int cats_wv_encode_file(const int32_t *pcm, size_t frames, const cats_wavpack_format *f, uint8_t **output, size_t *bytes, unsigned float_mode)
{
  cats_wv_buf out;
  size_t i, at;
  unsigned block, ch, start, flags;
  uint32_t mask;
  int rc;
  if (output) * output = NULL;
  if (bytes) * bytes = 0;
  if (!output || !bytes || !pcm || !cats_wv_valid(f) || (float_mode && f->bits != 32) || !frames || frames >= UINT32_MAX || frames > SIZE_MAX / f->channels / sizeof(*pcm))return CATS_WAVPACK_INVALID;
  for (i = 0; i < frames * f->channels; i++)if (!cats_wv_inrange(pcm[i], f->bits))return CATS_WAVPACK_INVALID;
  memset(&out, 0, sizeof(out));
  mask = f->channel_mask ? f->channel_mask : cats_wv_default_mask(f->channels);
  block = f->block_frames ? f->block_frames : 8192;
  for (at = 0; at < frames; at += block) {
    unsigned count = (unsigned)((frames - at < block) ? frames - at : block);
    for (start = 0; start < f->channels; start += ch) {
      ch = f->channels == 2 ? 2 : cats_wv_pair(mask, start, f->channels);
      flags = (start == 0 ? 0x800u : 0) | (start + ch == f->channels ? 0x1000u : 0);
      rc = cats_wv_encode_block(&out, pcm, at, count, (unsigned)frames, f, start, ch, flags, mask, float_mode);
      if (rc) {
        free(out.p);
        return rc;
      }
    }
  }
  *output = out.p;
  *bytes = out.n;
  return 0;
}
static inline int cats_wavpack_encode(const int32_t *pcm, size_t frames, const cats_wavpack_format *f, uint8_t **output, size_t *bytes)
{
  return cats_wv_encode_file(pcm, frames, f, output, bytes, 0);
}
/* Raw binary32 bits in int32_t storage; no numeric conversion or NaN changes. */
static inline int cats_wavpack_encode_float_bits(const int32_t *pcm, size_t frames, const cats_wavpack_format *f, uint8_t **output, size_t *bytes)
{
  return cats_wv_encode_file(pcm, frames, f, output, bytes, 1);
}
/* Lossless decoder: all ordinary integer decorrelation terms, up to 16
 * passes, standard and custom sample rates, multichannel groups, false
 * stereo, integer extension, and bounded leading/trailing tags. */
static const uint8_t cats_wv_exp_table[256] = {
  0, 1, 1, 2, 3, 3, 4, 5, 6, 6, 7, 8, 8, 9, 10, 11,
  11, 12, 13, 14, 14, 15, 16, 16, 17, 18, 19, 19, 20, 21, 22, 22,
  23, 24, 25, 25, 26, 27, 28, 29, 29, 30, 31, 32, 32, 33, 34, 35,
  36, 36, 37, 38, 39, 40, 40, 41, 42, 43, 44, 44, 45, 46, 47, 48,
  48, 49, 50, 51, 52, 53, 53, 54, 55, 56, 57, 58, 58, 59, 60, 61,
  62, 63, 64, 65, 65, 66, 67, 68, 69, 70, 71, 72, 72, 73, 74, 75,
  76, 77, 78, 79, 80, 81, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90,
  91, 92, 93, 94, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105,
  106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121,
  122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 135, 136, 137, 138,
  139, 140, 141, 142, 143, 144, 145, 146, 147, 149, 150, 151, 152, 153, 154, 155,
  156, 157, 159, 160, 161, 162, 163, 164, 165, 166, 168, 169, 170, 171, 172, 173,
  175, 176, 177, 178, 179, 180, 182, 183, 184, 185, 186, 188, 189, 190, 191, 192,
  194, 195, 196, 197, 198, 200, 201, 202, 203, 205, 206, 207, 208, 210, 211, 212,
  214, 215, 216, 217, 219, 220, 221, 222, 224, 225, 226, 228, 229, 230, 232, 233,
  234, 236, 237, 238, 240, 241, 242, 244, 245, 246, 248, 249, 250, 252, 253, 255,
};
static inline int cats_wv_exp(uint16_t v, int32_t *out)
{
  int neg = v >= 32768;
  unsigned x = neg ? 65536u-v : v, k = x >> 8;
  uint64_t val = 256u+cats_wv_exp_table[x & 255];
  if (k > 31)return 0;
  val = k >= 9 ? val << (k-9):val>>(9 - k);
  if (val > INT32_MAX)return 0;
  *out = neg ? -(int32_t)val : (int32_t)val;
  return 1;
}
typedef struct cats_wv_chunk {
  const uint8_t *p;
  size_t n;
} cats_wv_chunk;
typedef struct cats_wv_block {
  cats_wv_chunk m[64];
  size_t bytes;
  uint32_t flags, frames, index, total, crc, mask;
  unsigned rate, ch, in_ch, bits, decl_ch;
} cats_wv_block;
static inline int cats_wv_parse_mode(const uint8_t *p, size_t n, cats_wv_block *b, unsigned mode)
{
  unsigned dsd = mode == 1, hybrid = mode == 2;
  size_t q;
  unsigned rate, ver;
  uint32_t ck;
  memset(b, 0, sizeof(*b));
  if (n < 32 || memcmp(p, "wvpk", 4))return CATS_WAVPACK_CORRUPT;
  ck = cats_wv_r32(p + 4);
  if (ck < 24 || ck > CATS_WAVPACK_LIMIT - 8 || (ck & 1) || ck > n - 8)return CATS_WAVPACK_CORRUPT;
  b->bytes = (size_t)ck + 8;
  ver = cats_wv_r16(p + 8);
  if (ver < 0x402 || ver > 0x410 || p[10] || p[11])return CATS_WAVPACK_UNSUPPORTED;
  b->total = cats_wv_r32(p + 12);
  b->index = cats_wv_r32(p + 16);
  b->frames = cats_wv_r32(p + 20);
  b->flags = cats_wv_r32(p + 24);
  b->crc = cats_wv_r32(p + 28);
  if (b->frames > CATS_WAVPACK_MAX_DECODE_BLOCK)return CATS_WAVPACK_CORRUPT;
  if (((b->flags & 8u) && !hybrid) || ((b->flags & 0x80000000u) && !dsd) || (dsd && b->frames && (!(b->flags & 0x80000000u) || (b->flags & 0x0003e7fbu))))return CATS_WAVPACK_UNSUPPORTED;
  b->ch = (b->flags & 4) ? 1 : 2;
  b->in_ch = (b->flags & 0x40000000u) ? 1 : b->ch;
  if (b->ch == 1 && (b->flags & (16u | 0x40000000u)))return CATS_WAVPACK_CORRUPT;
  b->bits = ((b->flags & 3) +1) * 8;
  rate = (b->flags >> 23) & 15;
  b->rate = rate < 15 ? cats_wv_rates[rate] : 0;
  q = 32;
  while (q < b->bytes) {
    unsigned raw, id;
    size_t words, sz;
    if (b->bytes - q < 2)return CATS_WAVPACK_CORRUPT;
    raw = p[q++];
    id = raw & 63;
    words = p[q++];
    if (raw & 128) {
      if (b->bytes - q < 2)return CATS_WAVPACK_CORRUPT;
      words |= (size_t)p[q] << 8;
      words |= (size_t)p[q + 1] << 16;
      q += 2;
    }
    if (words > (b->bytes - q) / 2 || (!words && (raw & 64)))return CATS_WAVPACK_CORRUPT;
    sz = words * 2 - ((raw & 64) ? 1 : 0);
    if (id && id < 32 && id != 2 && id != 3 && id != 4 && id != 5 && id != 8 && id != 9 && id != 10 && id != 12 && id != 13 && !(dsd && (id == 14 || id == 1)) && !(hybrid && (id == 1 || id == 6 || id == 7 || id == 11)))return CATS_WAVPACK_UNSUPPORTED;
    if (id && (id < 32 || id == 0x27 || id == 0x2f || (hybrid && id == 0x2c))) {
      if (b->m[id].p)return CATS_WAVPACK_CORRUPT;
      b->m[id].p = p + q;
      b->m[id].n = sz;
    }
    q += words * 2;
  }
  if (b->m[0x2f].p || (b->flags & UINT32_C(0x10000000))) {
    const cats_wv_chunk *c = &b->m[0x2f];
    uint32_t sum = UINT32_MAX;
    size_t end, i;
    if (!c->p || (c->n != 2 && c->n != 4))return CATS_WAVPACK_CORRUPT;
    end = (size_t)(c->p - p) -2;
    if (end < 32 || (end & 1) || p[end] != 0x2f || end + 2 + c->n != b->bytes)return CATS_WAVPACK_CORRUPT;
    for (i = 0; i < end; i += 2)sum = sum * 3u+cats_wv_r16(p + i);
    if (c->n == 2) {
      sum ^= sum >> 16;
      if ((uint16_t)sum != cats_wv_r16(c->p))return CATS_WAVPACK_CORRUPT;
    } else if (sum != cats_wv_r32(c->p))return CATS_WAVPACK_CORRUPT;
  }
  if (b->m[0x27].p) {
    const cats_wv_chunk *c = &b->m[0x27];
    if (c->n != 3 && c->n != 4)return CATS_WAVPACK_CORRUPT;
    b->rate = (unsigned)c->p[0] | ((unsigned)c->p[1] << 8) | ((unsigned)c->p[2] << 16);
    if (c->n == 4 && c->p[3])return CATS_WAVPACK_UNSUPPORTED;
  }
  if (b->m[13].p) {
    const cats_wv_chunk *c = &b->m[13];
    size_t i;
    if (c->n < 1 || c->n > 5)return CATS_WAVPACK_UNSUPPORTED;
    b->decl_ch = c->p[0];
    for (i = 1; i < c->n; i++)b->mask |= (uint32_t)c->p[i] << (8 * (i - 1));
    if (!b->decl_ch || b->decl_ch > 8 || (b->mask && cats_wv_pop(b->mask) != b->decl_ch))return CATS_WAVPACK_UNSUPPORTED;
  }
  return 0;
}
static inline int cats_wv_parse(const uint8_t *p, size_t n, cats_wv_block *b)
{
  return cats_wv_parse_mode(p, n, b, 0);
}
typedef struct cats_wv_pass {
  int term, delta, w[2];
  int32_t h[2][8];
} cats_wv_pass;
static inline int cats_wv_restore_weight(uint8_t v)
{
  int w = (v < 128 ? (int)v : (int)v - 256) * 8;
  return w > 0 ? w + (w + 64) / 128 : w;
}
static inline int cats_wv_passes(const cats_wv_block *b, cats_wv_pass *p, unsigned *count)
{
  const cats_wv_chunk *t = &b->m[2],*w = &b->m[3],*s = &b->m[4];
  size_t i, j, q = 0;
  unsigned c, ch = b->in_ch;
  *count = (unsigned)t->n;
  if (t->n > 16 || w->n > t->n * ch || w->n % ch || s->n % 2)return 0;
  memset(p, 0, 16 * sizeof(*p));
  for (i = 0; i < t->n; i++) {
    cats_wv_pass *a = &p[t->n - 1 - i];
    a->term = (t->p[i] & 31) -5;
    a->delta = t->p[i] >> 5;
    if (!((a->term >= 1 && a->term <= 8) || a->term == 17 || a->term == 18 || (a->term >= -3 && a->term < 0 && ch == 2)))return 0;
    if (i * ch < w->n)for (c = 0; c < ch; c++)a->w[c] = cats_wv_restore_weight(w->p[i * ch + c]);
    if (q < s->n) {
      unsigned num = a->term > 8 ? 2 : a->term < 0 ? 1 : (unsigned)a->term;
      if (s->n - q < (size_t)num * ch * 2)return 0;
      if (a->term > 8) {
        for (c = 0; c < ch; c++)for (j = 0; j < num; j++) {
            if (!cats_wv_exp(cats_wv_r16(s->p + q), &a->h[c][j]))return 0;
            q += 2;
          }
      } else {
        for (j = 0; j < num; j++)for (c = 0; c < ch; c++) {
            if (!cats_wv_exp(cats_wv_r16(s->p + q), &a->h[c][j]))return 0;
            q += 2;
          }
      }
    }
  }
  return q == s->n;
}
static inline int32_t cats_wv_weighted(int w, int32_t x)
{
  return cats_wv_signed((uint32_t)cats_wv_floor((int64_t)w * x + 512, 10));
}
static inline int32_t cats_wv_plus(int32_t a, int32_t b)
{
  return cats_wv_signed((uint32_t)a + (uint32_t)b);
}
static inline int32_t cats_wv_minus(int32_t a, int32_t b)
{
  return cats_wv_signed((uint32_t)a - (uint32_t)b);
}
static inline void cats_wv_update(int *w, int delta, int32_t a, int32_t residual, int clip)
{
  if (a && residual) {
    *w += (a < 0) == (residual < 0) ? delta : -delta;
    if (clip) {
      if (*w > 1024) * w = 1024;
      if (*w < -1024) * w = -1024;
    }
  }
}
static inline void cats_wv_inverse(cats_wv_pass *p, unsigned count, unsigned ch, unsigned pos, int32_t x[2])
{
  unsigned i, c;
  for (i = 0; i < count; i++) {
    cats_wv_pass *a = &p[i];
    int t = a->term;
    if (t > 0) {
      for (c = 0; c < ch; c++) {
        int32_t pred;
        unsigned k;
        if (t > 8) {
          int32_t prev = a->h[c][0], prev2 = a->h[c][1];
          pred = t == 17 ? cats_wv_signed((uint32_t)prev * 2u-(uint32_t)prev2) : (int32_t)cats_wv_floor(cats_wv_signed((uint32_t)prev * 3u-(uint32_t)prev2), 1);
          a->h[c][1] = prev;
          k = 0;
        } else {
          pred = a->h[c][pos];
          k = (pos + (unsigned)t) & 7;
        }
        a->h[c][k] = cats_wv_plus(x[c], cats_wv_weighted(a->w[c], pred));
        cats_wv_update(&a->w[c], a->delta, pred, x[c], 0);
        x[c] = a->h[c][k];
      }
    } else if (t == -1) {
      int32_t pred = a->h[0][0], l = cats_wv_plus(x[0], cats_wv_weighted(a->w[0], pred));
      cats_wv_update(&a->w[0], a->delta, pred, x[0], 1);
      x[0] = l;
      pred = l;
      x[1] = cats_wv_plus(x[1], cats_wv_weighted(a->w[1], pred));/* use residual, not reconstructed value */cats_wv_update(&a->w[1], a->delta, pred, cats_wv_minus(x[1], cats_wv_weighted(a->w[1], pred)), 1);
      a->h[0][0] = x[1];
    } else {
      int32_t pred = a->h[1][0], r = cats_wv_plus(x[1], cats_wv_weighted(a->w[1], pred));
      cats_wv_update(&a->w[1], a->delta, pred, x[1], 1);
      x[1] = r;
      pred = t == -3 ? a->h[0][0] : r;
      if (t == -3)a->h[0][0] = r;
      {
        int32_t l = cats_wv_plus(x[0], cats_wv_weighted(a->w[0], pred));
        cats_wv_update(&a->w[0], a->delta, pred, x[0], 1);
        x[0] = l;
      }
      a->h[1][0] = x[0];
    }
  }
}
static inline int cats_wv_float_read(int32_t core, unsigned max, unsigned shift, unsigned flags, cats_wv_reader *r, uint32_t *u)
{
  uint32_t mag = core < 0 ? 0u-(uint32_t)core : (uint32_t)core, m = 0;
  unsigned sign = core < 0, e = 0;
  if (mag) {
    uint64_t full = (uint64_t)mag << shift;
    unsigned lost;
    if (full > 0x1000000u)return 0;
    mag = (uint32_t)full;
    if (mag == 0x1000000u) {
      if (!(flags & 32))return 0;
      e = 255;
      if (cats_wv_get(r, 1))m = cats_wv_get(r, 23);
    } else {
      lost = 24 - cats_wv_width(mag);
      if (max) {
        if (lost >= max)lost = max - 1;
        e = max - lost;/* subnormal if hidden bit is absent */if (((uint64_t)mag << lost) < 0x800000u)e = 0;
      } else lost = 0;
      m = mag << lost;
      if (lost) {
        if ((flags & 1) || ((flags & 2) && cats_wv_get(r, 1)))m |= (1u << lost) -1;
        else if (flags & 4)m |= cats_wv_get(r, lost);
      }
      m &= 0x7fffffu;
    }
  } else if (flags & 8) {
    if (cats_wv_get(r, 1)) {
      m = cats_wv_get(r, 23);
      if (max >= 25)e = cats_wv_get(r, 8);
      sign = cats_wv_get(r, 1);
    } else if (flags & 16)sign = cats_wv_get(r, 1);
  }
  if (r->err)return 0;
  *u = (sign << 31) | (e << 23) | m;
  return 1;
}
static inline int cats_wv_decode_block(const cats_wv_block *b, int32_t *dst, unsigned stride, unsigned start)
{
  cats_wv_pass p[16];
  cats_wv_reader r, extra;
  cats_wv_model model;
  unsigned terms, c, j, ext = 0, shift = 0, kind = 0, post = (b->flags >> 13) & 31, fmode = (b->flags & 128) != 0, fflags = 0, fshift = 0, fmax = 0;
  size_t i;
  uint32_t crc = UINT32_MAX, xcrc = UINT32_MAX;
  const cats_wv_chunk *e = &b->m[5],*data = &b->m[10],*intinfo = &b->m[9],*xb = &b->m[12];
  if (!b->frames)return 0;
  if (!e->p || e->n != 6 * b->in_ch || !data->p || !data->n || !cats_wv_passes(b, p, &terms))return CATS_WAVPACK_CORRUPT;
  memset(&model, 0, sizeof(model));
  for (c = 0; c < b->in_ch; c++)for (j = 0; j < 3; j++) {
      int32_t v;
      if (!cats_wv_exp(cats_wv_r16(e->p + 6 * c + 2 * j), &v) || v < 0 || v > 0x40000000)return CATS_WAVPACK_CORRUPT;
      model.m[c][j] = (uint32_t)v;
    }
  memset(&r, 0, sizeof(r));
  r.p = data->p;
  r.n = data->n;
  memset(&extra, 0, sizeof(extra));
  if (fmode) {
    const cats_wv_chunk *fl = &b->m[8];
    if (b->bits != 32 || post || intinfo->p || (b->flags & 256) || !fl->p || fl->n != 4)return CATS_WAVPACK_UNSUPPORTED;
    fflags = fl->p[0];
    fshift = fl->p[1];
    fmax = fl->p[2];
    if (fflags > 63 || fshift > 24 || fmax == 255 || ((fflags & 7) && ((fflags & 7) & ((fflags & 7) -1))) || ((fflags & 16) && !(fflags & 8)))return CATS_WAVPACK_CORRUPT;
    if (xb->p) {
      if (xb->n < 6)return CATS_WAVPACK_CORRUPT;
      extra.p = xb->p + 4;
      extra.n = xb->n - 4;
    } else if (fflags & (2 | 4 | 8 | 32))return CATS_WAVPACK_UNSUPPORTED;
  } else if (intinfo->p) {
    if (intinfo->n != 4)return CATS_WAVPACK_CORRUPT;
    ext = intinfo->p[0];
    for (j = 1; j < 4; j++)if (intinfo->p[j]) {
        if (shift)return CATS_WAVPACK_UNSUPPORTED;
        shift = intinfo->p[j];
        kind = j;
      }
    if (ext > 30 || shift > 31 || post + shift + ext > 32)return CATS_WAVPACK_UNSUPPORTED;
    if (ext) {
      if (!xb->p || xb->n < 4)return CATS_WAVPACK_CORRUPT;
      extra.p = xb->p + 4;
      extra.n = xb->n - 4;
    }
  } else if (b->flags & 256u)return CATS_WAVPACK_CORRUPT;
  for (i = 0; i < b->frames; i++) {
    int32_t x[2] = {0, 0};
    for (c = 0; c < b->in_ch; c++)if (!cats_wv_entropy_get(&r, &model, c, &x[c]))return CATS_WAVPACK_CORRUPT;
    cats_wv_inverse(p, terms, b->in_ch, (unsigned)i & 7, x);
    if (b->flags & 16) {
      x[1] = cats_wv_minus(x[1], (int32_t)cats_wv_floor(x[0], 1));
      x[0] = cats_wv_plus(x[0], x[1]);
    }
    for (c = 0; c < b->in_ch; c++) {
      uint32_t u = (uint32_t)x[c];
      crc = crc * 3 + u;
      if (fmode) {
        if (!cats_wv_float_read(x[c], fmax, fshift, fflags, &extra, &u))return CATS_WAVPACK_CORRUPT;
        xcrc = cats_wv_fcrc(xcrc, u);
        x[c] = cats_wv_signed(u);
        continue;
      }
      if (ext) {
        u = (u << ext) | cats_wv_get(&extra, ext);
        if (extra.err)return CATS_WAVPACK_CORRUPT;
      }
      if (shift) {
        uint32_t bit = kind == 2 ? 1 : kind == 3 ? u & 1 : 0;
        u = ((u + bit) << shift) - bit;
      }
      if (ext)xcrc = xcrc * 9 + (u & 65535) * 3 + (u >> 16);
      u <<= post;
      x[c] = cats_wv_signed(u);
      if (!cats_wv_inrange(x[c], b->bits))return CATS_WAVPACK_CORRUPT;
    }
    if (b->in_ch == 1 && b->ch == 2)x[1] = x[0];
    for (c = 0; c < b->ch; c++)dst[i * stride + start + c] = x[c];
  }
  if (crc != b->crc || ((ext || (fmode && xb->p)) && xcrc != cats_wv_r32(xb->p)) || model.zeros > 1)return CATS_WAVPACK_CORRUPT;
  return 0;
}
static inline int cats_wv_trim(const uint8_t **data, size_t *n)
{
  const uint8_t *p = *data;
  size_t len = *n;
  if (len >= 10 && !memcmp(p, "ID3", 3)) {
    size_t tag;
    if (p[3] < 2 || p[3] > 4 || (p[6] | p[7] | p[8] | p[9]) & 128)return 0;
    tag = 10 + ((size_t)p[6] << 21) + ((size_t)p[7] << 14) + ((size_t)p[8] << 7) + p[9];
    if (tag > len)return 0;
    if (p[3] == 4 && (p[5] & 16)) {
      if (len - tag < 10 || memcmp(p + tag, "3DI", 3))return 0;
      tag += 10;
    }
    p += tag;
    len -= tag;
  }
  if (len >= 128 && !memcmp(p + len - 128, "TAG", 3))len -= 128;
  if (len >= 32 && !memcmp(p + len - 32, "APETAGEX", 8)) {
    const uint8_t *f = p + len - 32;
    uint32_t sz = cats_wv_r32(f + 12), flags = cats_wv_r32(f + 20), ver = cats_wv_r32(f + 8);
    if ((ver != 1000 && ver != 2000) || sz < 32 || sz > len || (flags & 0x20000000u))return 0;
    len -= sz;
    if (flags & 0x80000000u) {
      if (len < 32 || memcmp(p + len - 32, "APETAGEX", 8) || memcmp(p + len - 24, f + 8, 12))return 0;
      len -= 32;
    }
  }
  *data = p;
  *n = len;
  return len > 0;
}
/* Two-pass walk validates the entire block sequence and allocation budget
 * before allocating PCM. max_samples counts scalar values, not frames. */
static inline int cats_wv_walk(const uint8_t *data, size_t bytes, size_t max_samples, cats_wavpack_format *f, size_t *frames, int32_t *dst, unsigned float_mode)
{
  size_t at = 0, done = 0;
  unsigned group_ch = 0, group_rate = 0, group_bits = 0, group_frames = 0, decl = 0;
  uint32_t mask = 0, known_total = UINT32_MAX;
  int in_group = 0, rc;
  cats_wv_block b;
  while (at < bytes) {
    rc = cats_wv_parse(data + at, bytes - at, &b);
    if (rc)return rc;
    at += b.bytes;
    if (!b.frames)continue;
    if (((b.flags & 128) != 0) != !!float_mode)return CATS_WAVPACK_UNSUPPORTED;
    if (b.index != done)return CATS_WAVPACK_CORRUPT;
    if (b.flags & 0x800) {
      if (in_group)return CATS_WAVPACK_CORRUPT;
      in_group = 1;
      group_ch = 0;
      group_frames = b.frames;
      group_rate = b.rate ? b.rate : f->sample_rate;
      group_bits = b.bits;
      decl = b.decl_ch;
      mask = b.mask;
      if (!done)known_total = b.total;
    } else if (!in_group || b.frames != group_frames || (b.rate && b.rate != group_rate) || b.bits != group_bits)return CATS_WAVPACK_CORRUPT;
    if (group_ch + b.ch > 8)return CATS_WAVPACK_UNSUPPORTED;
    if (dst) {
      if (group_ch + b.ch > f->channels || done > *frames || group_frames > *frames - done)return CATS_WAVPACK_CORRUPT;
      int32_t *block = dst + done * f->channels;
      rc = cats_wv_decode_block(&b, block, f->channels, group_ch);
      if (rc)return rc;
      /* Mode 1 preserves raw IEEE bits. Mode 2 scales the verified block
       * directly to S32 using its FLOAT_INFO normalization exponent. */
      if (float_mode == 2) {
        double scale = ldexp(1.0, 31 + 127 - (int)b.m[8].p[3]);
        for (size_t i = 0; i < b.frames; ++i) for (unsigned j = 0; j < b.ch; ++j) {
          int32_t *sample = block + i * f->channels + group_ch + j;
          float v;
          memcpy(&v, sample, sizeof v);
          double q = floor((double)v * scale + 0.5);
          *sample = (int32_t)(q >= 2147483648.0 ? INT32_MAX : q < -2147483648.0 ? INT32_MIN : q == q ? q : 0);
        }
      }
    }
    group_ch += b.ch;
    if (b.flags & 0x1000) {
      if (!in_group || (decl && decl != group_ch) || !group_rate)return CATS_WAVPACK_CORRUPT;
      if (!done && !dst) {
        f->sample_rate = group_rate;
        f->channels = group_ch;
        f->bits = group_bits;
        f->channel_mask = mask ? mask : cats_wv_default_mask(group_ch);
        f->block_frames = group_frames;
      }
      if (f->channels != group_ch || f->bits != group_bits || f->sample_rate != group_rate || (mask && f->channel_mask != mask))return CATS_WAVPACK_CORRUPT;
      if (group_frames > max_samples / group_ch || done > max_samples / group_ch - group_frames)return CATS_WAVPACK_INVALID;
      done += group_frames;
      in_group = 0;
    }
  }
  if (in_group || !done || (known_total != UINT32_MAX && known_total != done))return CATS_WAVPACK_CORRUPT;
  if (dst && done != *frames)return CATS_WAVPACK_CORRUPT;
  *frames = done;
  return 0;
}
static inline int cats_wv_decode_file(const uint8_t *data, size_t bytes, size_t max_samples, int32_t **pcm, size_t *frames, cats_wavpack_format *format, unsigned float_mode)
{
  cats_wavpack_format f;
  size_t n = 0;
  int32_t *p;
  int rc;
  if (pcm) * pcm = NULL;
  if (frames) * frames = 0;
  if (!data || !bytes || !max_samples || !pcm || !frames || !format || max_samples > SIZE_MAX / sizeof(*p))return CATS_WAVPACK_INVALID;
  if (!cats_wv_trim(&data, &bytes))return CATS_WAVPACK_CORRUPT;
  memset(&f, 0, sizeof(f));
  rc = cats_wv_walk(data, bytes, max_samples, &f, &n, NULL, float_mode);
  if (rc)return rc;
  p = (int32_t*)malloc(n * f.channels * sizeof(*p));
  if (!p)return CATS_WAVPACK_MEMORY;
  rc = cats_wv_walk(data, bytes, max_samples, &f, &n, p, float_mode);
  if (rc) {
    free(p);
    return rc;
  }
  *pcm = p;
  *frames = n;
  *format = f;
  return 0;
}
static inline int cats_wavpack_decode(const uint8_t *data, size_t bytes, size_t max_samples, int32_t **pcm, size_t *frames, cats_wavpack_format *format)
{
  return cats_wv_decode_file(data, bytes, max_samples, pcm, frames, format, 0);
}
static inline int cats_wavpack_decode_float_bits(const uint8_t *data, size_t bytes, size_t max_samples, int32_t **pcm, size_t *frames, cats_wavpack_format *format)
{
  return cats_wv_decode_file(data, bytes, max_samples, pcm, frames, format, 1);
}
/* v1754: lossless multi-pass, exact false stereo and common zero bits.
 * The legacy block encoder remains the baseline; optional trials replace only
 * the decorrelation/entropy metadata and core flags, preserving WVX data. */
typedef struct cats_wavpack_lossless_stats_v1754 {
  size_t blocks, candidates, improved_blocks, cascade_blocks, cross_blocks;
  size_t false_stereo_blocks, shifted_blocks, max_passes;
  uint64_t baseline_bytes, selected_bytes;
} cats_wavpack_lossless_stats_v1754;
typedef struct cats_wv_mode_v1754 {
  int term;
  unsigned delta, weight;
} cats_wv_mode_v1754;
typedef struct cats_wv_chain_v1754 {
  unsigned count;
  cats_wv_mode_v1754 m[4];
} cats_wv_chain_v1754;
static inline int cats_wv_forward_v1754(const int32_t *src, int32_t *dst, unsigned frames, unsigned ch, cats_wv_mode_v1754 mode)
{
  size_t i;
  int w[2] = {(int)mode.weight, (int)mode.weight};
  int32_t prev[2] = {0, 0};
  if (mode.term > 0) {
    cats_wv_choice m = {(unsigned)mode.term, mode.delta, mode.weight};
    return cats_wv_residual(src, dst, frames, ch, 0, m);
  }
  if (ch != 2 || mode.term < -3 || !mode.term)return 0;
  for (i = 0; i < frames; i++) {
    int32_t l = src[2 * i], r = src[2 * i + 1];
    int32_t p = mode.term == -1 ? prev[1] : mode.term == -2 ? r : prev[1];
    int32_t q = mode.term == -1 ? l : prev[0];
    int64_t a = (int64_t)l - cats_wv_weighted(w[0], p), b = (int64_t)r - cats_wv_weighted(w[1], q);
    if (a < -INT32_C(134217728) || a > INT32_C(134217727) || b < -INT32_C(134217728) || b > INT32_C(134217727))return 0;
    dst[2 * i] = (int32_t)a;
    dst[2 * i + 1] = (int32_t)b;
    cats_wv_update(w, (int)mode.delta, p, (int32_t)a, 1);
    cats_wv_update(w + 1, (int)mode.delta, q, (int32_t)b, 1);
    prev[0] = l;
    prev[1] = r;
  }
  return 1;
}
static inline void cats_wv_take_v1754(cats_wv_buf *best, cats_wv_buf *trial)
{
  if (!trial->err && trial->n && trial->n <= CATS_WAVPACK_LIMIT && (!best->p || trial->n < best->n)) {
    free(best->p);
    *best = *trial;
    memset(trial, 0, sizeof(*trial));
  }
  free(trial->p);
  memset(trial, 0, sizeof(*trial));
}
static inline void cats_wv_trial_v1754(const uint8_t *head, const cats_wv_block *b, const cats_wv_chain_v1754 *chain,
                                       const int32_t *res, unsigned post, unsigned mag, uint32_t crc, unsigned joint, unsigned cross, unsigned seeded,
                                       cats_wv_buf *best, cats_wavpack_lossless_stats_v1754 *st)
{
  cats_wv_bits bits;
  cats_wv_buf trial = {NULL, 0, 0, 0};
  uint32_t seed[2][3];
  uint8_t ent[12], hdr[32], terms[4], weights[8], hist[128] = {0}, shift_info[4] = {0, 0, 0, 0};
  unsigned i, c, ch = b->in_ch, h = 0;
  size_t n = (size_t)b->frames * ch;
  memset(&bits, 0, sizeof(bits));
  if (seeded)cats_wv_seed(res, b->frames, ch, seed, ent);
  else {
    memset(seed, 0, sizeof(seed));
    memset(ent, 0, sizeof(ent));
  }
  st->candidates++;
  if (!cats_wv_entropy_encode(&bits, res, n, ch, (const uint32_t (*)[3])seed)) {
    free(bits.b.p);
    return;
  }
  for (i = 0; i < chain->count; i++) {
    const cats_wv_mode_v1754 *m = chain->m + i;
    unsigned lag = m->term > 8 ? 2 : m->term < 0 ? 1 : (unsigned)m->term;
    terms[i] = (uint8_t)(m->term + 5 + 32 * (int)m->delta);
    for (c = 0; c < ch; c++)weights[i * ch + c] = (uint8_t)(m->weight ? 127 : 0);
    h += 2 * lag * ch;
  }
  memcpy(hdr, head, 32);
  cats_wv_w32(hdr + 24, (b->flags & ~(UINT32_C(0x007fe030))) | (joint ? 16u : 0u) | (cross ? 32u : 0u) | (post ? 256u : 0u) | (mag << 18));
  cats_wv_w32(hdr + 28, crc);
  cats_wv_append(&trial, hdr, 32);
  if (b->m[0x27].p)cats_wv_meta(&trial, 0x27, b->m[0x27].p, b->m[0x27].n);
  if (b->m[13].p)cats_wv_meta(&trial, 13, b->m[13].p, b->m[13].n);
  cats_wv_meta(&trial, 2, terms, chain->count);
  cats_wv_meta(&trial, 3, weights, chain->count * ch);
  cats_wv_meta(&trial, 4, hist, h);
  cats_wv_meta(&trial, 5, ent, ch * 6);
  if (b->m[8].p)cats_wv_meta(&trial, 8, b->m[8].p, b->m[8].n);
  if (post) {
    shift_info[1] = (uint8_t)post;
    cats_wv_meta(&trial, 9, shift_info, 4);
  } else if (b->m[9].p)cats_wv_meta(&trial, 9, b->m[9].p, b->m[9].n);
  cats_wv_meta(&trial, 10, bits.b.p, bits.b.n);
  if (b->m[12].p)cats_wv_meta(&trial, 12, b->m[12].p, b->m[12].n);
  free(bits.b.p);
  if (!trial.err && trial.n <= CATS_WAVPACK_LIMIT)cats_wv_w32(trial.p + 4, (uint32_t)(trial.n - 8));
  cats_wv_take_v1754(best, &trial);
}
static inline void cats_wv_optimize_block_v1754(const cats_wv_buf *base, const int32_t *pcm, size_t index,
    unsigned stride, unsigned start, unsigned effort, cats_wv_buf *best, cats_wavpack_lossless_stats_v1754 *st)
{
  /* Small deterministic bank: first/second order, delayed, cascaded,
   * and cross-channel predictors. Actual emitted metadata + entropy size
   * is evaluated; the original complete block is always a candidate. */
  static const cats_wv_chain_v1754 chains[] = {
    {1, {{1, 0, 1024}}}, {1, {{17, 0, 1024}}}, {1, {{18, 0, 1024}}}, {1, {{1, 2, 1024}}}, {1, {{17, 2, 1024}}}, {1, {{18, 2, 1024}}},
    {2, {{1, 0, 1024}, {1, 0, 1024}}}, {2, {{17, 0, 1024}, {1, 0, 1024}}}, {2, {{17, 0, 1024}, {17, 0, 1024}}},
    {2, {{18, 2, 1024}, {1, 2, 1024}}}, {2, {{17, 2, 1024}, {2, 2, 1024}}}, {2, {{17, 0, 1024}, {8, 0, 1024}}},
    {2, {{1, 0, 1024}, {8, 0, 1024}}}, {2, {{2, 0, 1024}, {2, 0, 1024}}}, {2, {{18, 0, 1024}, {4, 0, 1024}}},
    {3, {{1, 0, 1024}, {1, 0, 1024}, {1, 0, 1024}}}, {3, {{17, 0, 1024}, {1, 0, 1024}, {2, 0, 1024}}},
    {3, {{17, 0, 1024}, {17, 0, 1024}, {1, 0, 1024}}}, {3, {{17, 2, 1024}, {18, 2, 1024}, {4, 2, 0}}},
    {4, {{17, 0, 1024}, {17, 0, 1024}, {1, 0, 1024}, {8, 0, 1024}}}, {4, {{18, 2, 1024}, {18, 2, 1024}, {2, 2, 0}, {4, 2, 0}}},
    {1, {{-1, 2, 1024}}}, {1, {{-2, 2, 1024}}}, {1, {{-3, 2, 1024}}},
    {2, {{-1, 2, 1024}, {17, 0, 1024}}}, {2, {{-2, 2, 1024}, {17, 0, 1024}}}, {2, {{-3, 2, 1024}, {17, 0, 1024}}},
    {2, {{17, 0, 1024}, {-1, 2, 1024}}}, {2, {{17, 0, 1024}, {-2, 2, 1024}}}, {2, {{17, 0, 1024}, {-3, 2, 1024}}},
    {3, {{-1, 2, 1024}, {17, 0, 1024}, {1, 0, 1024}}}, {3, {{-2, 2, 1024}, {17, 0, 1024}, {1, 0, 1024}}}
  };
  cats_wv_block b;
  int32_t *v = NULL,*a = NULL,*r = NULL;
  unsigned ch, post = 0, common = 0, ext = 0, fmode, fs = 0, fmax = 0, mode, ci, joint, k, c;
  size_t i, n;
  uint32_t ored = 0;
  if (cats_wv_parse(base->p, base->n, &b) || !b.frames)return;
  ch = b.in_ch;
  n = (size_t)b.frames * ch;
  fmode = (b.flags & 128) != 0;
  v = (int32_t*)malloc(n * sizeof(*v));
  a = (int32_t*)malloc(n * sizeof(*a));
  r = (int32_t*)malloc(n * sizeof(*r));
  if (!v || !a || !r)goto done;
  if (fmode) {
    fs = b.m[8].p[1];
    fmax = b.m[8].p[2];
  } else if (b.m[9].p)ext = b.m[9].p[0] + b.m[9].p[1] + b.m[9].p[2] + b.m[9].p[3];
  else {
    for (i = 0; i < b.frames; i++)for (c = 0; c < ch; c++)ored |= (uint32_t)pcm[(index + i) * stride + start + c];
    while (common + 1 < b.bits && !(ored & (UINT32_C(1) << common)))common++;
  }
  for (mode = 0; mode < (common ? 2u : 1u); mode++) {
    unsigned mag = 0;
    uint32_t crc = UINT32_MAX;
    post = mode ? common : 0;
    for (i = 0; i < b.frames; i++)for (c = 0; c < ch; c++) {
        int32_t x = pcm[(index + i) * stride + start + c];
        int32_t q = fmode ? (int32_t)cats_wv_floor(cats_wv_fcore((uint32_t)x, fmax), fs) : (int32_t)cats_wv_floor(x, ext + post);
        unsigned w = cats_wv_width(cats_wv_mag(q));
        v[i * ch + c] = q;
        crc = crc * 3u+(uint32_t)q;
        if (w > mag)mag = w;
      }
    for (joint = 0; joint < (ch == 2 ? 2u : 1u); joint++)for (ci = 0; ci < (effort == 1 ? 15u : (unsigned)(sizeof(chains) / sizeof(chains[0]))); ci++) {
        const cats_wv_chain_v1754 *chain = chains + ci;
        const int32_t *src = a;
        int32_t *dst = r;
        unsigned cross = 0;
        if (ch == 1 && chain->m[0].term < 0)continue;
        for (i = 0; i < b.frames; i++) {
          a[i * ch] = v[i * ch];
          if (ch == 2) {
            a[2 * i + 1] = v[2 * i + 1];
            if (joint) {
              a[2 * i] -= a[2 * i + 1];
              a[2 * i + 1] += (int32_t)cats_wv_floor(a[2 * i], 1);
            }
          }
        }
        for (k = 0; k < chain->count; k++) {
          if (chain->m[k].term < 0) {
            if (ch != 2)break;
            cross = 1;
          }
          if (!cats_wv_forward_v1754(src, dst, b.frames, ch, chain->m[k]))break;
          src = dst;
          dst = dst == a ? r : a;
        }
        if (k != chain->count)continue;
        for (k = 0; k < 2; k++)cats_wv_trial_v1754(base->p, &b, chain, src, post, mag, crc, joint, cross, k, best, st);
      }
  }
done: free(v);
  free(a);
  free(r);
}
/* effort 0: exact legacy bytes; 1: <=2-pass + common bits + false stereo;
 * 2: <=4-pass + cross-channel. max_bytes=0 means no additional cap.
 * New API publishes output and stats only on success. Caller frees output. */
static inline int cats_wavpack_encode_lossless_v1754(const int32_t *pcm, size_t frames, const cats_wavpack_format *f,
    unsigned float_mode, unsigned effort, size_t max_bytes, uint8_t **output, size_t *bytes, cats_wavpack_lossless_stats_v1754 *stats)
{
  cats_wv_buf out = {NULL, 0, 0, 0};
  cats_wavpack_lossless_stats_v1754 st;
  size_t i, at;
  unsigned block, ch, start, flags;
  uint32_t mask;
  int rc = CATS_WAVPACK_INVALID;
  if (!output || !bytes || !pcm || !cats_wv_valid(f) || float_mode > 1 || effort > 2 || (float_mode && f->bits != 32) || !frames || frames >= UINT32_MAX || frames > SIZE_MAX / f->channels / sizeof(*pcm))return rc;
  for (i = 0; i < frames * f->channels; i++)if (!cats_wv_inrange(pcm[i], f->bits))return rc;
  memset(&st, 0, sizeof(st));
  mask = f->channel_mask ? f->channel_mask : cats_wv_default_mask(f->channels);
  block = f->block_frames ? f->block_frames : 8192;
  for (at = 0; at < frames; at += block) {
    unsigned count = (unsigned)((frames - at < block) ? frames - at : block);
    for (start = 0; start < f->channels; start += ch) {
      cats_wv_buf base = {NULL, 0, 0, 0}, best = {NULL, 0, 0, 0}, mono = {NULL, 0, 0, 0};
      cats_wv_block b;
      size_t baseline;
      ch = f->channels == 2 ? 2 : cats_wv_pair(mask, start, f->channels);
      flags = (start == 0 ? 0x800u : 0) | (start + ch == f->channels ? 0x1000u : 0);
      rc = cats_wv_encode_block(&base, pcm, at, count, (unsigned)frames, f, start, ch, flags, mask, float_mode);
      if (rc) {
        free(base.p);
        goto fail;
      }
      baseline = base.n;
      st.baseline_bytes += baseline;
      st.blocks++;
      if (effort) {
        cats_wv_optimize_block_v1754(&base, pcm, at, f->channels, start, effort, &best, &st);
        if (ch == 2) {
          for (i = 0; i < count; i++)if (pcm[(at + i) * f->channels + start] != pcm[(at + i) * f->channels + start + 1])break;
          if (i == count && !cats_wv_encode_block(&mono, pcm, at, count, (unsigned)frames, f, start, 1, flags, mask, float_mode)) {
            cats_wv_w32(mono.p + 24, (cats_wv_r32(mono.p + 24) & ~4u) | UINT32_C(0x40000000));
            cats_wv_optimize_block_v1754(&mono, pcm, at, f->channels, start, effort, &best, &st);
            cats_wv_take_v1754(&best, &mono);
          }
          free(mono.p);
        }
      }
      /* Legacy wins ties. */
      if (!best.p || best.n >= base.n) {
        free(best.p);
        best = base;
        memset(&base, 0, sizeof(base));
      }
      free(base.p);
      if (cats_wv_parse(best.p, best.n, &b)) {
        free(best.p);
        rc = CATS_WAVPACK_CORRUPT;
        goto fail;
      }
      if (best.n < baseline)st.improved_blocks++;
      if (b.m[2].n > 1)st.cascade_blocks++;
      if (b.m[2].n > st.max_passes)st.max_passes = b.m[2].n;
      if (b.flags & 32)st.cross_blocks++;
      if (b.flags & UINT32_C(0x40000000))st.false_stereo_blocks++;
      if (b.bits < 32 && b.m[9].p && b.m[9].p[1])st.shifted_blocks++;
      if (max_bytes && (out.n > max_bytes || best.n > max_bytes - out.n)) {
        free(best.p);
        rc = CATS_WAVPACK_MEMORY;
        goto fail;
      }
      cats_wv_append(&out, best.p, best.n);
      free(best.p);
      if (out.err) {
        rc = out.err;
        goto fail;
      }
    }
  }
  st.selected_bytes = out.n;
  *output = out.p;
  *bytes = out.n;
  if (stats) * stats = st;
  return 0;
fail: free(out.p);
  return rc;
}

/* v1421: WavPack 4/5 hybrid integer PCM, bitrate-adaptive binary interval
 * refinement, separate correction stream and closed-loop decorrelation.
 * Hybrid entropy coding, decorrelation and the log table follow the public
 * WavPack format description; no WavPack source code is included.
 * New implementation reuses the bounded CATS framing, medians, bit I/O,
 * predictor and metadata functions. No external runtime code or linkage.
 */
#define CATS_WAVPACK_HYBRID_BITRATE 0x200u
#define CATS_WAVPACK_HYBRID_BALANCE 0x400u
/* Rate is Q8 bits per scalar sample (512 = 2.0, 1024 = 4.0).
 * The bitrate is a target, not an upper bound. 0..2 predictor search levels.
 * Optional correction file contains the standard discarded refinement bits. */
/* SAFE32 avoids wraparound in decoders without saturating 32-bit output.
 * It may increase bitrate to make the 24-bit core exact. Static shaping
 * is Q10 (-1000..1024), zero disables shaping. */
#define CATS_WAVPACK_HYBRID_SAFE32 1u
typedef struct cats_wavpack_hybrid_options {
  unsigned bitrate_q8, effort;
  int shaping_q10;
  unsigned flags;
} cats_wavpack_hybrid_options;
typedef struct cats_wavpack_hybrid_stats {
  size_t blocks, lossy_blocks, joint_blocks, candidates;
  size_t clipped_blocks, compatibility_fallbacks, shaped_blocks;
  uint64_t main_bytes, correction_bytes;
  double squared_error;
} cats_wavpack_hybrid_stats;
static const uint8_t cats_wv_h_log_table[256] = {
  0, 1, 3, 4, 6, 7, 9, 10, 11, 13, 14, 16, 17, 18, 20, 21,
  22, 24, 25, 26, 28, 29, 30, 32, 33, 34, 36, 37, 38, 40, 41, 42,
  44, 45, 46, 47, 49, 50, 51, 52, 54, 55, 56, 57, 59, 60, 61, 62,
  63, 65, 66, 67, 68, 69, 71, 72, 73, 74, 75, 77, 78, 79, 80, 81,
  82, 84, 85, 86, 87, 88, 89, 90, 92, 93, 94, 95, 96, 97, 98, 99,
  100, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 116, 117,
  118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133,
  134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149,
  150, 151, 152, 153, 154, 155, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164,
  165, 166, 167, 168, 169, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 178,
  179, 180, 181, 182, 183, 184, 185, 185, 186, 187, 188, 189, 190, 191, 192, 192,
  193, 194, 195, 196, 197, 198, 198, 199, 200, 201, 202, 203, 203, 204, 205, 206,
  207, 208, 208, 209, 210, 211, 212, 212, 213, 214, 215, 216, 216, 217, 218, 219,
  220, 220, 221, 222, 223, 224, 224, 225, 226, 227, 228, 228, 229, 230, 231, 231,
  232, 233, 234, 234, 235, 236, 237, 238, 238, 239, 240, 241, 241, 242, 243, 244,
  244, 245, 246, 247, 247, 248, 249, 249, 250, 251, 252, 252, 253, 254, 255, 255,
};
static inline unsigned cats_wv_h_log(uint32_t x)
{
  unsigned n;
  x += x >> 9;
  n = cats_wv_width(x);
  return 256 * n + cats_wv_h_log_table[(n < 9 ? x << (9 - n) : x >> (n - 9)) & 255u];
}
typedef struct cats_wv_h_model {
  cats_wv_model words;
  uint32_t slow[2], acc[2], limit[2];
  int32_t delta[2];
  unsigned flags, ch;
} cats_wv_h_model;
static inline int cats_wv_h_read_model(const cats_wv_block *b, cats_wv_h_model *m)
{
  const cats_wv_chunk *e = &b->m[5],*p = &b->m[6];
  unsigned c, j, n = b->in_ch;
  size_t at = 0;
  int32_t v;
  memset(m, 0, sizeof(*m));
  m->flags = b->flags;
  m->ch = n;
  if (!e->p || e->n != n * 6 || !p->p)return 0;
  for (c = 0; c < n; c++)for (j = 0; j < 3; j++) {
      if (!cats_wv_exp(cats_wv_r16(e->p + c * 6 + j * 2), &v) || v < 0 || v > 0x40000000)return 0;
      m->words.m[c][j] = (uint32_t)v;
    }
  if (m->flags & 0x200u) {
    if (p->n < 4 * n)return 0;
    for (c = 0; c < n; c++, at += 2) {
      if (!cats_wv_exp(cats_wv_r16(p->p + at), &v) || v < 0 || v > 0x1000000)return 0;
      m->slow[c] = (uint32_t)v;
    }
  }
  if (p->n - at != n * 2 && p->n - at != n * 4)return 0;
  for (c = 0; c < n; c++, at += 2)m->acc[c] = (uint32_t)cats_wv_r16(p->p + at) << 16;
  if (at < p->n)for (c = 0; c < n; c++, at += 2)if (!cats_wv_exp(cats_wv_r16(p->p + at), &m->delta[c]))return 0;
  return 1;
}
static inline int cats_wv_h_update(cats_wv_h_model *m)
{
  int rate[2] = {0, 0}, s[2] = {0, 0};
  unsigned c;
  for (c = 0; c < m->ch; c++) {
    m->acc[c] += (uint32_t)m->delta[c];
    rate[c] = (int)(m->acc[c] >> 16);
    s[c] = (int)((m->slow[c] + 128) >> 8);
  }
  if (m->flags & 0x200u) {
    if (m->ch == 2 && (m->flags & 0x400u)) {
      int b = (int)cats_wv_floor((int64_t)s[1] - s[0] + rate[1] + 1, 1);
      if (b > rate[0])b = rate[0];
      if (b < -rate[0])b = -rate[0];
      rate[1] = rate[0] + b;
      rate[0] -= b;
    }
    for (c = 0; c < m->ch; c++)rate[c] = s[c] - rate[c] + 256;
  }
  for (c = 0; c < m->ch; c++) {
    int32_t x = 0;
    if (rate[c] > 0) {
      if (rate[c] > 0x1fff || !cats_wv_exp((uint16_t)rate[c], &x) || x < 0)return 0;
    }
    m->limit[c] = (uint32_t)x;
  }
  return 1;
}
static inline void cats_wv_h_slow(cats_wv_h_model *m, unsigned c, uint32_t mid)
{
  m->slow[c] -= (m->slow[c] + 128) >> 8;
  if (m->flags & 0x200u)m->slow[c] += cats_wv_h_log(mid);
}
/* The prefix uses the *next* magnitude class, so hold one tail until that
 * class is known. This is independent of the quantizer feedback state. */
typedef struct cats_wv_h_writer {
  cats_wv_h_model m;
  cats_wv_bits main, correction;
  uint32_t pending_class, pending_bits, run;
  unsigned pending_n, pending;
} cats_wv_h_writer;
static inline void cats_wv_h_flush(cats_wv_h_writer *w, unsigned next)
{
  if (w->run) {
    cats_wv_extended(&w->main, w->run);
    w->run = 0;
  }
  if (w->pending) {
    cats_wv_prefix(&w->main, 2 * w->pending_class + next);
    cats_wv_put(&w->main, w->pending_bits, w->pending_n);
    w->pending = 0;
  }
}
static inline void cats_wv_h_tail_pack(uint32_t off, uint32_t span, uint32_t *v, unsigned *n)
{
  unsigned k = cats_wv_width(span - 1);
  uint32_t shortn;
  if (!k) {
    *v = 0;
    *n = 0;
    return;
  }
  shortn = (1u << k) - span;
  if (off < shortn) {
    *v = off;
    *n = k - 1;
  } else {
    off += shortn;
    *v = (off >> 1) | ((off & 1) << (k - 1));
    *n = k;
  }
}
static inline int cats_wv_h_write(cats_wv_h_writer *w, unsigned c, int32_t value, int32_t *quant)
{
  uint32_t x = cats_wv_mag(value), k, lo, span, hi, mid, tail = 0;
  unsigned n = 0, implied = 0;
  if (!w->pending && w->m.words.m[0][0] < 2 && w->m.words.m[1][0] < 2) {
    if (!value) {
      w->run++;
      memset(w->m.words.m, 0, sizeof(w->m.words.m));
      cats_wv_h_slow(&w->m, c, 0);
      *quant = 0;
      return 1;
    }
    if (w->run)cats_wv_h_flush(w, 0);
    else cats_wv_extended(&w->main, 0);
  }
  if (!c && !cats_wv_h_update(&w->m))return 0;
  k = cats_wv_class(w->m.words.m[c], x);
  if (!cats_wv_interval(w->m.words.m[c], k, &lo, &span) || x < lo || x - lo >= span || span - 1 > INT32_MAX - lo || k > 0x3fffffffu)return 0;
  hi = lo + span - 1;
  if (!w->m.limit[c]) {
    mid = x;
    cats_wv_h_tail_pack(x - lo, span, &tail, &n);
  } else {
    while (hi - lo > w->m.limit[c]) {
      mid = lo + (hi - lo + 1) / 2;
      if (x >= mid) {
        tail |= 1u << n;
        lo = mid;
      } else hi = mid - 1;
      n++;
    }
    mid = lo + (hi - lo + 1) / 2;
    cats_wv_tail(&w->correction, x - lo, hi - lo + 1);
  }
  tail |= (uint32_t)(value < 0) << n;
  n++;
  if (w->pending) {
    cats_wv_h_flush(w, k != 0);
    if (k)k--;
    else implied = 1;
  }
  if (implied)cats_wv_put(&w->main, tail, n);
  else {
    w->pending = 1;
    w->pending_class = k;
    w->pending_bits = tail;
    w->pending_n = n;
  }
  cats_wv_h_slow(&w->m, c, mid);
  *quant = value < 0 ? cats_wv_signed(~mid) : (int32_t)mid;
  return !w->main.b.err && !w->correction.b.err;
}
static inline int cats_wv_h_get(cats_wv_reader *r, cats_wv_reader *corr, cats_wv_h_model *m, unsigned c, int32_t *value, int32_t *correction)
{
  cats_wv_model *a = &m->words;
  uint32_t k, lo, span, hi, mid, x;
  unsigned sign;
  *correction = 0;
  if (cats_wv_eligible(a)) {
    if (a->zeros) {
      if (--a->zeros) {
        *value = 0;
        cats_wv_h_slow(m, c, 0);
        return 1;
      }
    } else {
      a->zeros = cats_wv_readext(r);
      if (r->err)return 0;
      if (a->zeros) {
        memset(a->m, 0, sizeof(a->m));
        *value = 0;
        cats_wv_h_slow(m, c, 0);
        return 1;
      }
    }
  }
  if (a->zero) {
    k = 0;
    a->zero = 0;
  } else {
    uint32_t u = cats_wv_run(r, 16);
    if (u == 16) {
      uint32_t more = cats_wv_readext(r);
      if (more > UINT32_MAX - 16)return 0;
      u += more;
    }
    if (r->err)return 0;
    k = (u >> 1) + a->one;
    a->one = u & 1;
    a->zero = !a->one;
  }
  if (!c && !cats_wv_h_update(m))return 0;
  if (!cats_wv_interval(a->m[c], k, &lo, &span) || span - 1 > INT32_MAX - lo)return 0;
  hi = lo + span - 1;
  if (!m->limit[c]) {
    x = cats_wv_untail(r, span);
    if (x >= span)return 0;
    mid = lo + x;
  } else {
    while (hi - lo > m->limit[c]) {
      mid = lo + (hi - lo + 1) / 2;
      if (cats_wv_get(r, 1))lo = mid;
      else hi = mid - 1;
    }
    mid = lo + (hi - lo + 1) / 2;
  }
  sign = cats_wv_get(r, 1);
  if (corr && m->limit[c]) {
    x = cats_wv_untail(corr, hi - lo + 1);
    if (x > hi - lo || corr->err)return 0;
    x += lo;
    *correction = sign ? (int32_t)((int64_t)mid - x) : (int32_t)((int64_t)x - mid);
  }
  cats_wv_h_slow(m, c, mid);
  *value = sign ? cats_wv_signed(~mid) : (int32_t)mid;
  return !r->err;
}
static inline void cats_wv_h_unjoint(int32_t x[2])
{
  x[1] = cats_wv_minus(x[1], (int32_t)cats_wv_floor(x[0], 1));
  x[0] = cats_wv_plus(x[0], x[1]);
}
static inline int32_t cats_wv_h_clip(int64_t v, unsigned bits, unsigned shift)
{
  int64_t lo = -((int64_t)1 << (bits - 1)), hi = ((int64_t)1 << (bits - 1)) - 1;
  lo = cats_wv_floor(lo, shift);
  hi = cats_wv_floor(hi, shift);
  if (v < lo)v = lo;
  if (v > hi)v = hi;
  return cats_wv_signed((uint32_t)v << shift);
}
/* 16-pass inverse decorrelation for externally generated streams. A copy
 * receives the correction only when CROSS_DECORR couples instantaneous values;
 * the persistent predictor state always follows the lossy reconstruction. */
static inline int cats_wv_h_shape_init(const cats_wv_chunk *s, unsigned ch, uint32_t acc[2], int32_t delta[2], int32_t err[2])
{
  unsigned c;
  int32_t v;
  if (!s->p)return 1;
  if (s->n == 2) {
    for (c = 0; c < ch; c++)acc[c] = (uint32_t)cats_wv_restore_weight(s->p[c]) << 16;
    return 1;
  }
  if (s->n != 4 * ch && s->n != 6 * ch)return 0;
  for (c = 0; c < ch; c++) {
    if (!cats_wv_exp(cats_wv_r16(s->p + 4 * c), &err[c]) || !cats_wv_exp(cats_wv_r16(s->p + 4 * c + 2), &v))return 0;
    acc[c] = (uint32_t)v;
  }
  if (s->n == 6 * ch)for (c = 0; c < ch; c++)if (!cats_wv_exp(cats_wv_r16(s->p + 4 * ch + 2 * c), &delta[c]))return 0;
  return 1;
}
static inline int cats_wv_h_decode_block(const cats_wv_block *b, const cats_wv_block *cb, int32_t *dst, unsigned stride, unsigned start)
{
  cats_wv_h_model m;
  cats_wv_pass p[16], copy[16];
  cats_wv_reader main, cor, ex;
  unsigned terms, c, j, ext = 0, low = 0, kind = 0, post = (b->flags >> 13) & 31u, max_width = 0, has_extra = 0, lossless = cb != NULL;
  uint32_t crc = UINT32_MAX, xcrc = UINT32_MAX, acc[2] = {0, 0};
  int32_t delta[2] = {0, 0}, err[2] = {0, 0};
  size_t i;
  const cats_wv_chunk *data = &b->m[10],*info = &b->m[9],*xb = cb ? &cb->m[12] : &b->m[12];
  if ((b->flags & 128u) || !cats_wv_h_read_model(b, &m) || !cats_wv_passes(b, p, &terms) || !data->p || !data->n || (data->n & 1))return CATS_WAVPACK_UNSUPPORTED;
  memset(&main, 0, sizeof(main));
  memset(&cor, 0, sizeof(cor));
  memset(&ex, 0, sizeof(ex));
  main.p = data->p;
  main.n = data->n;
  if (cb && cb->m[11].p) {
    cor.p = cb->m[11].p;
    cor.n = cb->m[11].n;
    if (!cor.n || (cor.n & 1))return CATS_WAVPACK_CORRUPT;
  }
  if (cb && (b->flags & 64u) && !cats_wv_h_shape_init(cb->m[7].p ? &cb->m[7] : &b->m[7], b->in_ch, acc, delta, err))return CATS_WAVPACK_CORRUPT;
  if (info->p) {
    if (info->n != 4)return CATS_WAVPACK_CORRUPT;
    ext = info->p[0];
    for (j = 1; j < 4; j++)if (info->p[j]) {
        if (low)return CATS_WAVPACK_UNSUPPORTED;
        low = info->p[j];
        kind = j;
      }
    if (ext > 30 || low > 31 || post + low + ext >= b->bits)return CATS_WAVPACK_UNSUPPORTED;
  } else if (b->flags & 256u)return CATS_WAVPACK_CORRUPT;
  if (!xb->p) {
    xb = cb ? &cb->m[0x2c] : &b->m[0x2c];
    if (xb->p)max_width = 1;
  }
  if (cb && xb->p) {
    if (xb->n <= 4 || (xb->n & 1))return CATS_WAVPACK_CORRUPT;
    ex.p = xb->p + 4;
    ex.n = xb->n - 4;
    has_extra = 1;
    if (max_width)max_width = cats_wv_get(&ex, 5);
  }
  if (cb && ext && !has_extra)return CATS_WAVPACK_CORRUPT;
  for (i = 0; i < b->frames; i++) {
    int32_t x[2] = {0, 0}, correction[2] = {0, 0}, exact[2] = {0, 0};
    for (c = 0; c < b->in_ch; c++)if (!cats_wv_h_get(&main, cor.p ? &cor : NULL, &m, c, &x[c], &correction[c]))return CATS_WAVPACK_CORRUPT;
    if (cb && (b->flags & 32u) && b->in_ch == 2) {
      memcpy(copy, p, terms * sizeof(*p));
      for (c = 0; c < b->in_ch; c++)exact[c] = cats_wv_plus(x[c], correction[c]);
      cats_wv_inverse(copy, terms, b->in_ch, (unsigned)i & 7, exact);
    }
    cats_wv_inverse(p, terms, b->in_ch, (unsigned)i & 7, x);
    if (cb && (!(b->flags & 32u) || b->in_ch == 1))for (c = 0; c < b->in_ch; c++)exact[c] = cats_wv_plus(x[c], correction[c]);
    if (b->flags & 16u) {
      cats_wv_h_unjoint(x);
      if (cb)cats_wv_h_unjoint(exact);
    }
    for (c = 0; c < b->in_ch; c++) {
      uint32_t u;
      unsigned shift = post, sh = low;
      if (cb) {
        if (b->flags & 64u) {
          int32_t diff = cats_wv_minus(exact[c], x[c]), temp;
          int weight;
          acc[c] += (uint32_t)delta[c];
          weight = (int)cats_wv_floor(cats_wv_signed(acc[c]), 16);
          temp = cats_wv_minus(0, cats_wv_weighted(weight, err[c]));
          if ((b->flags & 0x20000000u) && weight < 0 && temp) {
            if (temp == err[c])temp += temp < 0 ? 1 : -1;
            err[c] = cats_wv_minus(temp, diff);
          } else err[c] = cats_wv_minus(0, diff);
          exact[c] = cats_wv_minus(exact[c], temp);
        }
        x[c] = exact[c];
      }
      crc = crc * 3u+(uint32_t)x[c];
      u = (uint32_t)x[c];
      if (has_extra) {
        unsigned take = ext;
        if (max_width) {
          unsigned width = cats_wv_width(cats_wv_mag(x[c])) + ext;
          if (width > max_width)take = width - max_width >= ext ? 0 : ext - (width - max_width);
        }
        u = (u << ext) | (cats_wv_get(&ex, take) << (ext - take));
        if (ex.err)return CATS_WAVPACK_CORRUPT;
      } else if (ext) {
        shift += ext + sh;
        sh = 0;
      } else if (!lossless && b->bits == 32 && sh) {
        unsigned q = shift < 8 ? 8 - shift : 0;
        if (q > sh)q = sh;
        shift += q;
        sh -= q;
      }
      if (sh) {
        uint32_t bit = kind == 2 ? 1 : kind == 3 ? u & 1 : 0;
        u = ((u + bit) << sh) - bit;
      }
      if (has_extra)xcrc = xcrc * 9u+(u & 65535) * 3u+(u >> 16);
      if (lossless) {
        x[c] = cats_wv_signed(u << shift);
        if (!cats_wv_inrange(x[c], b->bits))return CATS_WAVPACK_CORRUPT;
      } else x[c] = cats_wv_h_clip(cats_wv_signed(u), b->bits, shift);
    }
    if (b->in_ch == 1 && b->ch == 2)x[1] = x[0];
    for (c = 0; c < b->ch; c++)dst[i * stride + start + c] = x[c];
  }
  if (crc != (cb ? cb->crc : b->crc) || (has_extra && xcrc != cats_wv_r32(xb->p)) || m.words.zeros > 1)return CATS_WAVPACK_CORRUPT;
  return 0;
}
/* Each trial uses a closed-loop predictor (the previous *decoded* sample),
 * a seeded median model and an independent correction stream. */
typedef struct cats_wv_h_trial {
  cats_wv_buf main, cor;
  double error;
  unsigned joint, lossy, clipped, shaped;
} cats_wv_h_trial;
static inline void cats_wv_h_trial_free(cats_wv_h_trial *t)
{
  free(t->main.p);
  free(t->cor.p);
  memset(t, 0, sizeof(*t));
}
static inline int cats_wv_h_block_finish(cats_wv_buf *b)
{
  uint32_t sum = UINT32_MAX;
  size_t i;
  uint8_t z[4];
  if (b->err || b->n > CATS_WAVPACK_LIMIT - 6)return 0;
  cats_wv_w32(b->p + 4, (uint32_t)(b->n + 6 - 8));
  for (i = 0; i < b->n; i += 2)sum = sum * 3u+cats_wv_r16(b->p + i);
  cats_wv_w32(z, sum);
  cats_wv_meta(b, 0x2f, z, 4);
  return !b->err;
}
static inline int cats_wv_h_trial_encode(const int32_t *v, const int32_t *orig, unsigned frames, unsigned total, unsigned index, const cats_wavpack_format *f, unsigned ch, unsigned group, uint32_t mask, unsigned joint, cats_wv_choice mode, unsigned rate_q8, int shaping_q10, cats_wv_h_trial *t, int32_t *residual)
{
  cats_wv_h_writer w;
  cats_wv_pass pass[16];
  cats_wv_bits extra;
  uint8_t h[32] = {0}, z[16] = {0}, ent[12], prof[8];
  uint32_t crc = UINT32_MAX, exact_crc = UINT32_MAX, xcrc = UINT32_MAX;
  unsigned c, mag = 0, rate = cats_wv_rate_index(f->sample_rate), ext = f->bits == 32 ? 8 : 0, term = mode.term;
  size_t i;
  int ok = 0, shape_weight;
  int32_t shape_err[2] = {0, 0};
  uint8_t shape_byte;
  if (shaping_q10 > 0)shaping_q10 -= (shaping_q10 + 64) / 128;
  shape_byte = (uint8_t)cats_wv_floor(shaping_q10 + 4, 3);
  shape_weight = cats_wv_restore_weight(shape_byte);
  memset(&w, 0, sizeof(w));
  memset(pass, 0, sizeof(pass));
  memset(&extra, 0, sizeof(extra));
  memset(t, 0, sizeof(*t));
  if (!cats_wv_residual(v, residual, frames, ch, joint, mode))goto end;
  cats_wv_seed(residual, frames, ch, w.m.words.m, ent);
  w.m.ch = ch;
  w.m.flags = 8u | 0x200u | (ch == 2 ? 0x400u : 0) | (joint ? 16u : 0) | (shape_weight ? 0x20000040u : 0);
  for (c = 0; c < ch; c++) {
    uint64_t sum = 0;
    unsigned log;
    int32_t back;
    for (i = 0; i < frames; i++)sum += cats_wv_h_log(cats_wv_mag(residual[i * ch + c]));
    log = cats_wv_h_log((uint32_t)(sum * 256 / frames));
    if (!cats_wv_exp((uint16_t)log, &back) || back < 0)goto end;
    w.m.slow[c] = (uint32_t)back;
    cats_wv_w16(prof + c * 2, log);
  }
  w.m.acc[0] = (rate_q8 > 568 ? rate_q8 - 568 : 0) << 16;
  w.m.acc[1] = (joint ? 256u : 0) << 16;
  for (c = 0; c < ch; c++)cats_wv_w16(prof + ch * 2 + c * 2, w.m.acc[c] >> 16);
  pass[0].term = (int)term;
  pass[0].delta = (int)mode.delta;
  pass[0].w[0] = pass[0].w[1] = (int)mode.weight;
  for (i = 0; i < frames; i++) {
    int32_t x[2] = {v[i * ch], ch == 2 ? v[i * ch + 1] : 0};
    unsigned pos = (unsigned)i & 7;
    if (shape_weight)for (c = 0; c < ch; c++) {
        int32_t temp = cats_wv_minus(0, cats_wv_weighted(shape_weight, shape_err[c]));
        if (shape_weight < 0 && temp) {
          if (temp == shape_err[c])temp += temp < 0 ? 1 : -1;
          shape_err[c] = cats_wv_minus(0, x[c]);
          x[c] = cats_wv_plus(x[c], temp);
        } else {
          x[c] = cats_wv_plus(x[c], temp);
          shape_err[c] = cats_wv_minus(0, x[c]);
        }
      }
    if (joint) {
      x[0] = cats_wv_minus(x[0], x[1]);
      x[1] = cats_wv_plus(x[1], (int32_t)cats_wv_floor(x[0], 1));
    }
    for (c = 0; c < ch; c++) {
      int32_t pred = 0, r, q;
      int64_t d;
      if (term > 8) {
        int32_t a = pass[0].h[c][0], b = pass[0].h[c][1];
        pred = term == 17 ? cats_wv_signed((uint32_t)a * 2u-(uint32_t)b) : (int32_t)cats_wv_floor(cats_wv_signed((uint32_t)a * 3u-(uint32_t)b), 1);
      } else if (term)pred = pass[0].h[c][pos];
      d = (int64_t)x[c] - cats_wv_weighted(pass[0].w[c], pred);
      if (d < INT32_MIN + 1 || d > INT32_MAX)goto end;
      r = (int32_t)d;
      if (!cats_wv_h_write(&w, c, r, &q))goto end;
      x[c] = q;
    }
    if (term)cats_wv_inverse(pass, 1, ch, pos, x);
    if (joint)cats_wv_h_unjoint(x);
    for (c = 0; c < ch; c++) {
      int32_t clip = cats_wv_h_clip(x[c], f->bits, ext);
      double d = (double)clip - orig[i * ch + c];
      unsigned width = cats_wv_width(cats_wv_mag(v[i * ch + c]));
      if (width > mag)mag = width;
      width = cats_wv_width(cats_wv_mag(x[c]));
      if (width > mag)mag = width;
      if (shape_weight)shape_err[c] = cats_wv_plus(shape_err[c], x[c]);
      if (ext && clip != cats_wv_signed((uint32_t)x[c] << ext))t->clipped = 1;
      t->error += d * d;
      if (clip != orig[i * ch + c])t->lossy = 1;
      crc = crc * 3u+(uint32_t)x[c];
      exact_crc = exact_crc * 3u+(uint32_t)v[i * ch + c];
      if (ext) {
        uint32_t u = (uint32_t)orig[i * ch + c];
        xcrc = xcrc * 9u+(u & 65535) * 3u+(u >> 16);
      }
    }
  }
  if (mag > 29)goto end;
  cats_wv_h_flush(&w, 0);
  cats_wv_finish(&w.main);
  cats_wv_finish(&w.correction);
  if (w.main.b.err || w.correction.b.err || !w.main.b.n)goto end;
  memcpy(h, "wvpk", 4);
  cats_wv_w16(h + 8, 0x410);
  cats_wv_w32(h + 12, total);
  cats_wv_w32(h + 16, index);
  cats_wv_w32(h + 20, frames);
  cats_wv_w32(h + 24, (f->bits / 8 - 1) | (ch == 1 ? 4u : 0) | w.m.flags | (ext ? 256u : 0) | group | (mag << 18) | (rate << 23) | 0x10000000u);
  cats_wv_w32(h + 28, crc);
  cats_wv_append(&t->main, h, 32);
  cats_wv_w32(h + 28, exact_crc);
  cats_wv_append(&t->cor, h, 32);
  if (rate == 15) {
    cats_wv_w32(z, f->sample_rate);
    cats_wv_meta(&t->main, 0x27, z, 3);
  }
  if ((group & 0x800u) && (f->channels > 2 || mask != cats_wv_default_mask(f->channels))) {
    z[0] = (uint8_t)f->channels;
    cats_wv_w32(z + 1, mask);
    cats_wv_meta(&t->main, 13, z, 5);
  }
  {
    uint8_t history[32] = {0};
    unsigned stored = term ? term : 1, lag = stored > 8 ? 2 : stored;
    z[0] = (uint8_t)(stored + 5 + 32 * mode.delta);
    cats_wv_meta(&t->main, 2, z, 1);
    memset(z, mode.weight ? 127 : 0, ch);
    cats_wv_meta(&t->main, 3, z, ch);
    cats_wv_meta(&t->main, 4, history, 2 * lag * ch);
  }
  cats_wv_meta(&t->main, 5, ent, 6 * ch);
  cats_wv_meta(&t->main, 6, prof, 4 * ch);
  if (ext) {
    memset(z, 0, 4);
    z[0] = (uint8_t)ext;
    cats_wv_meta(&t->main, 9, z, 4);
  }
  cats_wv_meta(&t->main, 10, w.main.b.p, w.main.b.n);
  if (shape_weight) {
    z[0] = shape_byte;
    z[1] = ch == 2 ? shape_byte : 0;
    cats_wv_meta(&t->cor, 7, z, 2);
    t->shaped = 1;
  }
  if (w.correction.b.n)cats_wv_meta(&t->cor, 11, w.correction.b.p, w.correction.b.n);
  if (ext) {
    cats_wv_w32(z, xcrc);
    cats_wv_append(&extra.b, z, 4);
    for (i = 0; i < (size_t)frames * ch; i++)cats_wv_put(&extra, (uint32_t)orig[i] & 255u, 8);
    cats_wv_finish(&extra);
    if (extra.b.err)goto end;
    cats_wv_meta(&t->cor, 12, extra.b.p, extra.b.n);
  }
  if (!cats_wv_h_block_finish(&t->main) || !cats_wv_h_block_finish(&t->cor))goto end;
  t->joint = joint;
  ok = 1;
end: free(w.main.b.p);
  free(w.correction.b.p);
  free(extra.b.p);
  if (!ok)cats_wv_h_trial_free(t);
  return ok;
}
static inline int cats_wavpack_encode_hybrid(const int32_t *pcm, size_t frames, const cats_wavpack_format *f, const cats_wavpack_hybrid_options *opt, uint8_t **main, size_t *main_bytes, uint8_t **correction, size_t *correction_bytes, cats_wavpack_hybrid_stats *stats)
{
  static const cats_wv_choice modes[] = {{1, 0, 1024}, {17, 0, 1024}, {18, 0, 1024}, {0, 0, 0}, {2, 0, 1024}, {1, 2, 1024}, {17, 2, 1024}, {18, 2, 1024}, {4, 0, 1024}, {8, 0, 1024}};
  cats_wv_buf a, b;
  cats_wavpack_hybrid_stats st;
  int32_t *v = NULL,*orig = NULL,*r = NULL;
  size_t at, i;
  unsigned block, ch, start, mask, group, c, j, k, tries;
  int rc = CATS_WAVPACK_MEMORY;
  if (main) * main = NULL;
  if (main_bytes) * main_bytes = 0;
  if (correction) * correction = NULL;
  if (correction_bytes) * correction_bytes = 0;
  if (!main || !main_bytes || (correction == NULL) != (correction_bytes == NULL) || (correction && correction == main) || (correction_bytes && correction_bytes == main_bytes) || !pcm || !cats_wv_valid(f) || !opt || opt->bitrate_q8 < 512 || opt->bitrate_q8 > 6144 || opt->effort > 2 || opt->shaping_q10 < -1000||opt->shaping_q10>1024||opt->flags>1||!frames||frames>=UINT32_MAX||frames>SIZE_MAX / f->channels / sizeof(*pcm))return CATS_WAVPACK_INVALID;
  for (i = 0; i < frames * f->channels; i++)if (!cats_wv_inrange(pcm[i], f->bits))return CATS_WAVPACK_INVALID;
  memset(&a, 0, sizeof(a));
  memset(&b, 0, sizeof(b));
  memset(&st, 0, sizeof(st));
  block = f->block_frames ? f->block_frames : 8192;
  mask = f->channel_mask ? f->channel_mask : cats_wv_default_mask(f->channels);
  tries = opt->effort == 0 ? 1 : opt->effort == 1 ? 5 : 10;
  v = (int32_t*)malloc((size_t)block * 2 * sizeof(*v));
  orig = (int32_t*)malloc((size_t)block * 2 * sizeof(*orig));
  r = (int32_t*)malloc((size_t)block * 2 * sizeof(*r));
  if (!v || !orig || !r)goto done;
  for (at = 0; at < frames; at += block) {
    unsigned n = (unsigned)(frames - at < block ? frames - at : block);
    for (start = 0; start < f->channels; start += ch) {
      cats_wv_h_trial best;
      unsigned have = 0;
      double budget;
      int fits = 0;
      memset(&best, 0, sizeof(best));
      ch = f->channels == 2 ? 2 : cats_wv_pair(mask, start, f->channels);
      group = (start == 0 ? 0x800u : 0) | (start + ch == f->channels ? 0x1000u : 0);
      for (i = 0; i < n; i++)for (c = 0; c < ch; c++) {
          orig[i * ch + c] = pcm[(at + i) * f->channels + start + c];
          v[i * ch + c] = (int32_t)cats_wv_floor(orig[i * ch + c], f->bits == 32 ? 8 : 0);
        }
      budget = (double)n * ch * opt->bitrate_q8 / 2048.0 * 1.12 + 100;
      for (j = 0; j < (ch == 2 && opt->effort ? 2u : 1u); j++)for (k = 0; k < tries; k++) {
          cats_wv_h_trial t;
          int fit;
          st.candidates++;
          if (!cats_wv_h_trial_encode(v, orig, n, (unsigned)frames, (unsigned)at, f, ch, group, mask, j, modes[k], opt->bitrate_q8, opt->shaping_q10, &t, r))continue;
          if ((opt->flags & CATS_WAVPACK_HYBRID_SAFE32) && t.clipped) {
            cats_wv_h_trial_free(&t);
            continue;
          }
          fit = t.main.n <= budget;
          if (!have || (fit && !fits) || (fit == fits && (fit ? (t.error < best.error || (t.error == best.error && t.main.n < best.main.n)) : (t.main.n < best.main.n || (t.main.n == best.main.n && t.error < best.error))))) {
            cats_wv_h_trial_free(&best);
            best = t;
            have = 1;
            fits = fit;
          } else cats_wv_h_trial_free(&t);
        }
      if (!have && (opt->flags & CATS_WAVPACK_HYBRID_SAFE32) && f->bits == 32) {
        st.candidates++;
        if (cats_wv_h_trial_encode(v, orig, n, (unsigned)frames, (unsigned)at, f, ch, group, mask, 0, modes[3], 8192, 0, &best, r)) {
          if (best.clipped)cats_wv_h_trial_free(&best);
          else {
            have = 1;
            st.compatibility_fallbacks++;
          }
        }
      }
      if (!have)goto done;
      st.clipped_blocks += best.clipped;
      st.shaped_blocks += best.shaped;
      cats_wv_append(&a, best.main.p, best.main.n);
      if (correction)cats_wv_append(&b, best.cor.p, best.cor.n);
      st.blocks++;
      st.lossy_blocks += best.lossy;
      st.joint_blocks += best.joint;
      st.squared_error += best.error;
      cats_wv_h_trial_free(&best);
      if (a.err || b.err)goto done;
    }
  }
  *main = a.p;
  *main_bytes = a.n;
  a.p = NULL;
  if (correction) {
    *correction = b.p;
    *correction_bytes = b.n;
    b.p = NULL;
  }
  st.main_bytes = *main_bytes;
  st.correction_bytes = correction ? *correction_bytes : 0;
  if (stats) * stats = st;
  rc = 0;
done: free(v);
  free(orig);
  free(r);
  free(a.p);
  free(b.p);
  return rc;
}
/* Strict paired decode: every audio correction block must correspond to the
 * main block. Both CRCs can be checked by decoding main alone and with WVC. */
static inline int cats_wv_h_walk(const uint8_t *src, size_t bytes, const uint8_t *cor, size_t cbytes, size_t max, cats_wavpack_format *f, size_t *frames, int32_t *pcm)
{
  size_t at = 0, ca = 0, done = 0;
  unsigned gc = 0, gn = 0, gr = 0, gb = 0, decl = 0;
  uint32_t mask = 0, total = UINT32_MAX;
  int ing = 0, rc;
  while (at < bytes) {
    cats_wv_block b, cb;
    rc = cats_wv_parse_mode(src + at, bytes - at, &b, 2);
    if (rc)return rc;
    at += b.bytes;
    if (!b.frames)continue;
    if (!(b.flags & 8u) || (b.flags & 128u))return CATS_WAVPACK_UNSUPPORTED;
    if (b.index != done)return CATS_WAVPACK_CORRUPT;
    if (cor) {
      do {
        if (ca >= cbytes)return CATS_WAVPACK_CORRUPT;
        rc = cats_wv_parse_mode(cor + ca, cbytes - ca, &cb, 2);
        if (rc)return rc;
        ca += cb.bytes;
      } while (!cb.frames);
      if (cb.index != b.index || cb.frames != b.frames || cb.flags != b.flags || cb.total != b.total)return CATS_WAVPACK_CORRUPT;
    }
    if (b.flags & 0x800u) {
      if (ing)return CATS_WAVPACK_CORRUPT;
      ing = 1;
      gc = 0;
      gn = b.frames;
      gr = b.rate ? b.rate : f->sample_rate;
      gb = b.bits;
      mask = b.mask;
      decl = b.decl_ch;
      if (!done)total = b.total;
    } else if (!ing || gn != b.frames || gb != b.bits || (b.rate && b.rate != gr))return CATS_WAVPACK_CORRUPT;
    if (gc + b.ch > 8)return CATS_WAVPACK_UNSUPPORTED;
    if (pcm) {
      if (gc + b.ch > f->channels || done > *frames || gn > *frames - done)return CATS_WAVPACK_CORRUPT;
      rc = cats_wv_h_decode_block(&b, cor ? &cb : NULL, pcm + done * f->channels, f->channels, gc);
      if (rc)return rc;
    }
    gc += b.ch;
    if (b.flags & 0x1000u) {
      if (!ing || (decl && decl != gc) || !gr)return CATS_WAVPACK_CORRUPT;
      if (!done && !pcm) {
        f->sample_rate = gr;
        f->channels = gc;
        f->bits = gb;
        f->block_frames = gn;
        f->channel_mask = mask ? mask : cats_wv_default_mask(gc);
      }
      if (f->channels != gc || f->sample_rate != gr || f->bits != gb || (mask && mask != f->channel_mask) || gn > max / gc || done > max / gc - gn)return CATS_WAVPACK_CORRUPT;
      done += gn;
      ing = 0;
    }
  }
  if (cor)while (ca < cbytes) {
      cats_wv_block b;
      rc = cats_wv_parse_mode(cor + ca, cbytes - ca, &b, 2);
      if (rc)return rc;
      if (b.frames)return CATS_WAVPACK_CORRUPT;
      ca += b.bytes;
    }
  if (ing || !done || (total != UINT32_MAX && total != done) || (pcm && done != *frames))return CATS_WAVPACK_CORRUPT;
  *frames = done;
  return 0;
}
static inline int cats_wavpack_decode_hybrid(const uint8_t *src, size_t bytes, const uint8_t *correction, size_t correction_bytes, size_t max_samples, int32_t **pcm, size_t *frames, cats_wavpack_format *format)
{
  cats_wavpack_format f;
  size_t n = 0;
  int32_t *p;
  int rc;
  if (pcm) * pcm = NULL;
  if (frames) * frames = 0;
  if (!pcm || !frames || !format || !src || !bytes || (correction == NULL) != (correction_bytes == 0) || !max_samples || max_samples > SIZE_MAX / sizeof(*p))return CATS_WAVPACK_INVALID;
  if (!cats_wv_trim(&src, &bytes) || (correction && !cats_wv_trim(&correction, &correction_bytes)))return CATS_WAVPACK_CORRUPT;
  memset(&f, 0, sizeof(f));
  rc = cats_wv_h_walk(src, bytes, correction, correction_bytes, max_samples, &f, &n, NULL);
  if (rc)return rc;
  p = (int32_t*)malloc(n * f.channels * sizeof(*p));
  if (!p)return CATS_WAVPACK_MEMORY;
  rc = cats_wv_h_walk(src, bytes, correction, correction_bytes, max_samples, &f, &n, p);
  if (rc) {
    free(p);
    return rc;
  }
  *pcm = p;
  *frames = n;
  *format = f;
  return 0;
}

/* v1420: WavPack 5 DSD lossless bitstream.
 * DSDPACK syntax and filter equations follow the public WavPack 5 format.
 * Original bounded range I/O, histogram search, API, and container logic.
 * One frame = one MSB-first DSD byte per channel (8 one-bit samples).
 */
typedef struct cats_wavpack_dsd_format {
  unsigned bit_rate, channels, block_frames; /* per-channel bit rate in Hz */
  uint32_t channel_mask;
} cats_wavpack_dsd_format;
typedef struct cats_wavpack_dsd_stats {
  size_t raw_blocks, fast_blocks, high_blocks, mono_pair_blocks;
} cats_wavpack_dsd_stats;
#define CATS_WV_DSD_RAW 0u
#define CATS_WV_DSD_FAST 1u
#define CATS_WV_DSD_HIGH 2u
#define CATS_WV_DSD_AUTO 3u
/* Range coder shared by the two DSD modes. Flush exactly four bytes. */
typedef struct cats_wv_dsd_range {
  uint32_t lo, hi, code;
  const uint8_t *p,*end;
  cats_wv_buf *out;
  int err;
} cats_wv_dsd_range;
static inline void cats_wv_dsd_renorm(cats_wv_dsd_range *r)
{
  while (!((r->lo ^ r->hi)&UINT32_C(0xff000000))) {
    if (r->out)cats_wv_byte(r->out, r->lo >> 24);
    else if (r->p == r->end) {
      r->err = 1;
      return;
    } else r->code = (r->code << 8) | *r->p++;
    r->lo <<= 8;
    r->hi = (r->hi << 8) | 255u;
  }
}
static inline void cats_wv_dsd_flush(cats_wv_dsd_range *r)
{
  unsigned i;
  for (i = 0; i < 4; i++)cats_wv_byte(r->out, r->lo >> (24 - 8 * i));
}
static inline int cats_wv_dsd_init_read(cats_wv_dsd_range *r, const uint8_t *p, size_t n)
{
  unsigned i;
  if (n < 4)return 0;
  memset(r, 0, sizeof(*r));
  r->hi = UINT32_MAX;
  r->p = p + 4;
  r->end = p + n;
  for (i = 0; i < 4; i++)r->code = (r->code << 8) | p[i] ;
  return 1;
}
/* Format specifies up to 32 context bins, total frequency <=1280 per bin
 * on average. Cap each bin independently (a stronger bound). Search all
 * allowed history lengths by real serialized size, not estimated entropy. */
static inline int cats_wv_dsd_fast_try(const uint8_t *v, size_t n, unsigned ch, unsigned history, cats_wv_buf *b)
{
  unsigned bins = 1u << history, mask = bins - 1, prev[2] = {0, 0}, j, k;
  uint32_t *counts = (uint32_t*)calloc((size_t)bins * 256, sizeof(*counts));
  uint16_t *cum = (uint16_t*)malloc((size_t)bins * 257 * sizeof(*cum));
  size_t i;
  cats_wv_dsd_range r;
  unsigned zeros = 0;
  int rc = CATS_WAVPACK_MEMORY;
  if (!counts || !cum)goto done;
  for (i = 0; i < n; i++) {
    unsigned c = (unsigned)(i % ch);
    counts[prev[c] * 256 + v[i]]++;
    prev[c] = v[i] & mask;
  }
  cats_wv_byte(b, 1);
  cats_wv_byte(b, history);
  cats_wv_byte(b, 160);
  for (j = 0; j < bins; j++) {
    uint32_t max = 0, div = 1;
    unsigned total;
    uint32_t *h = counts + j * 256;
    uint16_t *s = cum + j * 257;
    for (k = 0; k < 256; k++)if (h[k] > max)max = h[k];
    div = (max + 159) / 160;
    if (!div)div = 1;
    for (;;) {
      total = 0;
      s[0] = 0;
      for (k = 0; k < 256; k++) {
        unsigned f = h[k] ? (h[k] + div / 2) / div : 0;
        if (h[k] && !f)f = 1;
        if (f > 160)f = 160;
        total += f;
        s[k + 1] = (uint16_t)total;
      }
      if (total <= 1280)break;
      div *= 2;
    }
    for (k = 0; k < 256; k++) {
      unsigned f = s[k + 1] - s[k];
      if (!f) {
        zeros++;
        if (zeros == 95) {
          cats_wv_byte(b, 255);
          zeros = 0;
        }
      } else {
        if (zeros) {
          cats_wv_byte(b, 160 + zeros);
          zeros = 0;
        }
        cats_wv_byte(b, f);
      }
    }
  }
  if (zeros)cats_wv_byte(b, 160 + zeros);
  cats_wv_byte(b, 0);
  memset(&r, 0, sizeof(r));
  r.hi = UINT32_MAX;
  r.out = b;
  prev[0] = prev[1] = 0;
  for (i = 0; i < n; i++) {
    unsigned c = (unsigned)(i % ch), x = v[i];
    uint16_t *s = cum + prev[c] * 257;
    uint32_t unit = (r.hi - r.lo) / s[256];
    if (!unit) {
      cats_wv_dsd_flush(&r);
      r.lo = 0;
      r.hi = UINT32_MAX;
      unit = r.hi / s[256];
    }
    r.lo += (uint32_t)s[x] * unit;
    r.hi = r.lo + (uint32_t)(s[x + 1] - s[x]) * unit - 1;
    cats_wv_dsd_renorm(&r);
    prev[c] = x & mask;
    if (b->err)goto done;
  }
  cats_wv_dsd_flush(&r);
  rc = b->err ? CATS_WAVPACK_MEMORY : 0;
done: free(counts);
  free(cum);
  return rc;
}
static inline int cats_wv_dsd_fast_read(const uint8_t *p, size_t n, uint8_t *v, size_t count, unsigned ch)
{
  unsigned hist, limit, bins, mask, prev[2] = {0, 0}, j, k;
  size_t at = 0, i, table_size;
  uint16_t *cum = NULL;
  uint8_t *prob = NULL;
  cats_wv_dsd_range r;
  int rc = CATS_WAVPACK_CORRUPT;
  unsigned total = 0;
  if (n < 6 || p[0] > 5)return rc;
  hist = p[at++];
  limit = p[at++];
  bins = 1u << hist;
  mask = bins - 1;
  table_size = (size_t)bins * 256;
  cum = (uint16_t*)malloc((size_t)bins * 257 * sizeof(*cum));
  prob = (uint8_t*)calloc(table_size, 1);
  if (!cum || !prob) {
    rc = CATS_WAVPACK_MEMORY;
    goto done;
  }
  if (limit == 255) {
    if (n - at < table_size)goto done;
    memcpy(prob, p + at, table_size);
    at += table_size;
  } else {
    i = 0;
    while (i < table_size && at < n) {
      unsigned x = p[at++];
      if (!x)goto done;
      if (x > limit) {
        unsigned run = x - limit;
        if (run > table_size - i)goto done;
        i += run;
      } else prob[i++] = (uint8_t)x;
    }
    if (i != table_size || at >= n || p[at++])goto done;
  }
  for (j = 0; j < bins; j++) {
    uint16_t *s = cum + j * 257;
    unsigned sum = 0;
    s[0] = 0;
    for (k = 0; k < 256; k++) {
      sum += prob[j * 256 + k];
      s[k + 1] = (uint16_t)sum;
    }
    total += sum;
  }
  if (total > bins * 1280u || !cats_wv_dsd_init_read(&r, p + at, n - at))goto done;
  for (i = 0; i < count; i++) {
    unsigned c = (unsigned)(i % ch), a = 0, z = 256, x;
    uint16_t *s = cum + prev[c] * 257;
    uint32_t unit, index;
    if (!s[256] || r.code < r.lo || r.code > r.hi)goto done;
    unit = (r.hi - r.lo) / s[256];
    if (!unit) {
      unsigned h;
      if ((size_t)(r.end - r.p) < 4)goto done;
      for (h = 0; h < 4; h++)r.code = (r.code << 8) | *r.p++;
      r.lo = 0;
      r.hi = UINT32_MAX;
      unit = r.hi / s[256];
    }
    index = (r.code - r.lo) / unit;
    if (index >= s[256])goto done;
    while (z - a > 1) {
      unsigned m = (a + z) / 2;
      if (s[m] <= index)a = m;
      else z = m;
    }
    x = a;
    if (s[x + 1] <= s[x])goto done;
    r.lo += (uint32_t)s[x] * unit;
    r.hi = r.lo + (uint32_t)(s[x + 1] - s[x]) * unit - 1;
    v[i] = (uint8_t)x;
    prev[c] = x & mask;
    cats_wv_dsd_renorm(&r);
    if (r.err)goto done;
  }
  if (r.p != r.end)goto done;
  rc = 0;
done: free(prob);
  free(cum);
  return rc;
}
/* High mode: probability predictor + six cascaded state variables per channel.
 * All format signed shifts explicitly floor; the reference's 32-bit product
 * semantics use modulo arithmetic, including on corrupt seeds. */
typedef struct cats_wv_dsd_filter {
  int32_t a, b, c, d, e, f, g;
} cats_wv_dsd_filter;
static inline int32_t cats_wv_dsd_asr(int32_t x, unsigned s)
{
  return (int32_t)cats_wv_floor(x, s);
}
static inline int32_t cats_wv_dsd_pred(const cats_wv_dsd_filter *s)
{
  return cats_wv_plus(s->a - s->e, cats_wv_dsd_asr(cats_wv_signed((uint32_t)s->f * (uint32_t)s->g), 2));
}
static inline void cats_wv_dsd_table(int32_t t[256], unsigned seed)
{
  int32_t v = 0x808000;
  int64_t rate = (int64_t)seed * 256;
  unsigned i;
  int64_t k;
  for (k = seed; k && v > 65536; k--)v += cats_wv_dsd_asr(65536 - v, 8);
  for (i = 0; i < 128; i++) {
    t[i] = v;
    t[255 - i] = 0x100ffff-v;
    if (v > 65536) {
      rate += (rate * 20 + 128) / 256;
      for (k = (rate + 64) / 128; k && v > 65536; k--)v += cats_wv_dsd_asr(65536 - v, 8);
    }
  }
}
static inline void cats_wv_dsd_filter_step(cats_wv_dsd_filter *s, int32_t pred, unsigned bit)
{
  int32_t x = cats_wv_plus(pred, s->f * 8), y = cats_wv_minus(x, s->f * 16), target = bit ? 1048576 : 0, delta;
  if ((x < 0) != (y < 0))s->g += (x < 0) != (bit != 0) ? -1 : 1;
  s->a += cats_wv_dsd_asr(target - s->a, 6);
  s->b += cats_wv_dsd_asr(target - s->b, 4);
  s->c += cats_wv_dsd_asr(s->b - s->c, 4);
  s->d += cats_wv_dsd_asr(s->c - s->d, 4);
  delta = cats_wv_dsd_asr(s->d - s->e, 4);
  s->e += delta;
  s->f += cats_wv_dsd_asr(delta - s->f, 3);
}
static inline void cats_wv_dsd_filter_end(cats_wv_dsd_filter *s)
{
  s->g -= cats_wv_dsd_asr(s->g + 512, 10);
}
static inline int cats_wv_dsd_high_try(const uint8_t *v, size_t frames, unsigned ch, unsigned seed, cats_wv_buf *b)
{
  cats_wv_dsd_filter f[2];
  int32_t t[256];
  cats_wv_dsd_range r;
  size_t i;
  unsigned c, k;
  cats_wv_byte(b, 3);
  cats_wv_byte(b, seed);
  cats_wv_byte(b, 20);
  memset(f, 0, sizeof(f));
  for (c = 0; c < ch; c++) {
    f[c].a = f[c].b = f[c].c = f[c].d = f[c].e = 524288;
    for (k = 0; k < 5; k++)cats_wv_byte(b, 128);
    cats_wv_byte(b, 0);
    cats_wv_byte(b, 0);
  }
  cats_wv_dsd_table(t, seed);
  memset(&r, 0, sizeof(r));
  r.hi = UINT32_MAX;
  r.out = b;
  for (i = 0; i < frames; i++) {
    for (k = 8; k; k--)for (c = 0; c < ch; c++) {
        int32_t pred = cats_wv_dsd_pred(f + c);
        int32_t *p = t + ((unsigned)cats_wv_dsd_asr(pred, 8) & 255u);
        unsigned bit = (v[i * ch + c] >> (k - 1)) & 1;
        uint32_t split = r.lo + ((r.hi - r.lo) >> 8) * (uint32_t)(*p >> 16);
        if (bit)r.hi = split;
        else r.lo = split + 1;
        *p += cats_wv_dsd_asr((bit ? 0x10000fe : 0x10000) - *p, 8);
        cats_wv_dsd_renorm(&r);
        cats_wv_dsd_filter_step(f + c, pred, bit);
      }
    for (c = 0; c < ch; c++)cats_wv_dsd_filter_end(f + c);
    if (b->err)return CATS_WAVPACK_MEMORY;
  }
  cats_wv_dsd_flush(&r);
  return b->err ? CATS_WAVPACK_MEMORY : 0;
}
static inline int cats_wv_dsd_high_read(const uint8_t *p, size_t n, uint8_t *v, size_t frames, unsigned ch)
{
  cats_wv_dsd_filter f[2];
  int32_t t[256];
  cats_wv_dsd_range r;
  size_t i, at = 2;
  unsigned c, k;
  if (n < 2 + ch * 7 + 4 || p[1] != 20)return CATS_WAVPACK_CORRUPT;
  cats_wv_dsd_table(t, p[0]);
  memset(f, 0, sizeof(f));
  for (c = 0; c < ch; c++) {
    unsigned a;
    f[c].a = p[at++] * 4096;
    f[c].b = p[at++] * 4096;
    f[c].c = p[at++] * 4096;
    f[c].d = p[at++] * 4096;
    f[c].e = p[at++] * 4096;
    a = cats_wv_r16(p + at);
    at += 2;
    f[c].g = a < 32768 ? (int)a : (int)a - 65536;
  }
  if (!cats_wv_dsd_init_read(&r, p + at, n - at))return CATS_WAVPACK_CORRUPT;
  for (i = 0; i < frames; i++) {
    for (c = 0; c < ch; c++)v[i * ch + c] = 0;
    for (k = 0; k < 8; k++)for (c = 0; c < ch; c++) {
        int32_t pred = cats_wv_dsd_pred(f + c);
        int32_t *q = t + ((unsigned)cats_wv_dsd_asr(pred, 8) & 255u);
        uint32_t split = r.lo + ((r.hi - r.lo) >> 8) * (uint32_t)(*q >> 16);
        unsigned bit = r.code <= split;
        if (r.code < r.lo || r.code > r.hi)return CATS_WAVPACK_CORRUPT;
        if (bit)r.hi = split;
        else r.lo = split + 1;
        *q += cats_wv_dsd_asr((bit ? 0x10000fe : 0x10000) - *q, 8);
        v[i * ch + c] = (uint8_t)((v[i * ch + c] << 1) | bit);
        cats_wv_dsd_renorm(&r);
        if (r.err)return CATS_WAVPACK_CORRUPT;
        cats_wv_dsd_filter_step(f + c, pred, bit);
      }
    for (c = 0; c < ch; c++)cats_wv_dsd_filter_end(f + c);
  }
  return r.p == r.end ? 0 : CATS_WAVPACK_CORRUPT;
}
static inline int cats_wv_dsd_rate(unsigned bit_rate, unsigned *base, unsigned *power)
{
  unsigned rate, idx, i;
  if (!bit_rate || bit_rate % 8)return 0;
  rate = bit_rate / 8;
  for (idx = 15; idx; idx--) {
    unsigned b = cats_wv_rates[idx - 1], v;
    if (rate % b)continue;
    v = rate / b;
    if (!v || (v & (v - 1)))continue;
    for (i = 0; v > 1; v >>= 1)i++;
    *base = b;
    *power = i ;
    return 1;
  }
  if (rate > 0xffffffu)return 0;
  *base = rate;
  *power = 0 ;
  return 1;
}
static inline size_t cats_wv_dsd_cost(size_t n)
{
  return ((n + 1) & ~(size_t)1) + (n > 510 ? 4 : 2);
}
static inline int cats_wv_dsd_pack_block(cats_wv_buf *out, const uint8_t *src, size_t index, unsigned frames, unsigned total, const cats_wavpack_dsd_format *f, unsigned start, unsigned ch, unsigned group, unsigned base, unsigned power, unsigned effort, cats_wavpack_dsd_stats *st)
{
  cats_wv_buf best = {NULL, 0, 0, 0}, b = {NULL, 0, 0, 0}, block = {NULL, 0, 0, 0};
  unsigned i, c, j, stored = ch, bestmode = 0, rate = cats_wv_rate_index(base);
  uint8_t hdr[32] = {0}, z[5] = {0};
  uint8_t *v;
  size_t n;
  uint32_t crc = UINT32_MAX, flags, mask = f->channel_mask ? f->channel_mask : cats_wv_default_mask(f->channels);
  int rc = CATS_WAVPACK_MEMORY;
  static const unsigned seeds[] = {0, 6, 12, 24};
  if (ch == 2) {
    for (i = 0; i < frames; i++)if (src[(index + i) * f->channels + start] != src[(index + i) * f->channels + start + 1])break;
    if (i == frames)stored = 1;
  }
  n = (size_t)frames * stored;
  v = (uint8_t*)malloc(n);
  if (!v)return rc;
  for (i = 0; i < frames; i++)for (c = 0; c < stored; c++) {
      unsigned x = src[(index + i) * f->channels + start + c];
      v[(size_t)i * stored + c] = (uint8_t)x;
      crc = crc * 3u+x;
    }
  cats_wv_byte(&best, 0);
  cats_wv_append(&best, v, n);
  if (best.err)goto done;
  if (effort & 1)for (j = 0; j < 6; j++) {
      if (cats_wv_dsd_fast_try(v, n, stored, j, &b))goto done;
      if (cats_wv_dsd_cost(b.n + 1) < cats_wv_dsd_cost(best.n + 1)) {
        free(best.p);
        best = b;
        memset(&b, 0, sizeof(b));
        bestmode = 1;
      }
      free(b.p);
      memset(&b, 0, sizeof(b));
    }
  if (effort & 2)for (j = 0; j < sizeof(seeds) / sizeof(seeds[0]); j++) {
      if (cats_wv_dsd_high_try(v, frames, stored, seeds[j], &b))goto done;
      if (cats_wv_dsd_cost(b.n + 1) < cats_wv_dsd_cost(best.n + 1)) {
        free(best.p);
        best = b;
        memset(&b, 0, sizeof(b));
        bestmode = 3;
      }
      free(b.p);
      memset(&b, 0, sizeof(b));
    }
  flags = UINT32_C(0x90000000) | group | ((uint32_t)rate << 23) | (ch == 1 ? 4u : stored == 1 ? UINT32_C(0x40000000) : 0u);
  memcpy(hdr, "wvpk", 4);
  cats_wv_w16(hdr + 8, 0x410);
  cats_wv_w32(hdr + 12, total);
  cats_wv_w32(hdr + 16, (uint32_t)index);
  cats_wv_w32(hdr + 20, frames);
  cats_wv_w32(hdr + 24, flags);
  cats_wv_w32(hdr + 28, crc);
  cats_wv_append(&block, hdr, 32);
  if (!index && !start) {
    const uint8_t cfg[2] = {3, 0x20};
    cats_wv_meta(&block, 0x2a, cfg, 2);
    cats_wv_meta(&block, 0x28, "dff", 3);
  }
  if (rate == 15) {
    cats_wv_w32(z, base);
    cats_wv_meta(&block, 0x27, z, 3);
  }
  if ((group & 0x800) && (f->channels > 2 || mask != cats_wv_default_mask(f->channels))) {
    z[0] = (uint8_t)f->channels;
    cats_wv_w32(z + 1, mask);
    cats_wv_meta(&block, 13, z, 5);
  }
  cats_wv_byte(&b, power);
  cats_wv_append(&b, best.p, best.n);
  if (b.err)goto done;
  cats_wv_meta(&block, 14, b.p, b.n);
  if (block.err || block.n > CATS_WAVPACK_LIMIT - 6)goto done;
  cats_wv_w32(block.p + 4, (uint32_t)(block.n + 6 - 8));
  {
    uint32_t sum = UINT32_MAX;
    size_t k;
    for (k = 0; k < block.n; k += 2)sum = sum * 3u+cats_wv_r16(block.p + k);
    cats_wv_w32(z, sum);
    cats_wv_meta(&block, 0x2f, z, 4);
  }
  if (block.err)goto done;
  cats_wv_append(out, block.p, block.n);
  if (out->err)goto done;
  if (bestmode == 0)st->raw_blocks++;
  else if (bestmode == 1)st->fast_blocks++;
  else st->high_blocks++;
  if (stored != ch)st->mono_pair_blocks++;
  rc = 0;
done: free(v);
  free(b.p);
  free(best.p);
  free(block.p);
  return rc;
}
/* Output is ordinary WavPack 5 DSD, not a private container. effort=0 raw
 * (still valid WavPack), 1 fast, 2 high, 3 both; all compressed efforts retain
 * raw as a size fallback. Input/output raw bytes always MSB-first. */
static inline int cats_wavpack_dsd_encode(const uint8_t *src, size_t frames, const cats_wavpack_dsd_format *f, unsigned effort, uint8_t **out, size_t *bytes, cats_wavpack_dsd_stats *stats)
{
  cats_wv_buf b = {NULL, 0, 0, 0};
  cats_wavpack_dsd_stats st = {0, 0, 0, 0};
  size_t at;
  unsigned base, power, block, start, ch;
  uint32_t mask;
  int rc;
  if (out) * out = NULL;
  if (bytes) * bytes = 0;

  if (!src || !f || !out || !bytes || effort > 3 || !frames || frames >= UINT32_MAX || f->channels < 1 || f->channels > 8 || frames > SIZE_MAX / f->channels || f->block_frames > CATS_WAVPACK_MAX_BLOCK || (f->channel_mask && cats_wv_pop(f->channel_mask) != f->channels) || !cats_wv_dsd_rate(f->bit_rate, &base, &power))return CATS_WAVPACK_INVALID;
  mask = f->channel_mask ? f->channel_mask : cats_wv_default_mask(f->channels);
  block = f->block_frames ? f->block_frames : 16384;
  for (at = 0; at < frames; at += block) {
    unsigned n = (unsigned)((frames - at < block) ? frames - at : block);
    for (start = 0; start < f->channels; start += ch) {
      unsigned group;
      ch = f->channels == 2 ? 2 : cats_wv_pair(mask, start, f->channels);
      group = (start == 0 ? 0x800 : 0) | (start + ch == f->channels ? 0x1000 : 0);
      rc = cats_wv_dsd_pack_block(&b, src, at, n, (unsigned)frames, f, start, ch, group, base, power, effort, &st);
      if (rc) {
        free(b.p);
        return rc;
      }
    }
  }
  *out = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  return 0;
}
static inline int cats_wv_dsd_block_read(const cats_wv_block *b, uint8_t *out, unsigned stride, unsigned start)
{
  const cats_wv_chunk *m = &b->m[14];
  unsigned ch = b->in_ch, mode = m->p[1];
  size_t n = (size_t)b->frames * ch, i;
  uint8_t *v = (uint8_t*)malloc(n);
  uint32_t crc = UINT32_MAX;
  int rc = CATS_WAVPACK_CORRUPT;
  if (!v)return CATS_WAVPACK_MEMORY;
  if (!mode) {
    if (m->n - 2 != n)goto done;
    memcpy(v, m->p + 2, n);
    rc = 0;
  } else if (mode == 1)rc = cats_wv_dsd_fast_read(m->p + 2, m->n - 2, v, n, ch);
  else if (mode == 3)rc = cats_wv_dsd_high_read(m->p + 2, m->n - 2, v, b->frames, ch);
  else rc = CATS_WAVPACK_UNSUPPORTED;
  if (rc)goto done;
  for (i = 0; i < n; i++)crc = crc * 3u+v[i];
  if (crc != b->crc) {
    rc = CATS_WAVPACK_CORRUPT;
    goto done;
  }
  for (i = 0; i < b->frames; i++) {
    unsigned c;
    for (c = 0; c < b->ch; c++)out[i * stride + start + c] = v[i * ch + (ch == 1 ? 0 : c)];
  }
done: free(v);
  return rc;
}
/* Two-pass validation of multichannel block groups before allocation. */
static inline int cats_wv_dsd_walk(const uint8_t *p, size_t n, size_t cap, cats_wavpack_dsd_format *f, size_t *frames, uint8_t *dst)
{
  size_t at = 0, done = 0;
  unsigned gc = 0, gf = 0, gr = 0, decl = 0;
  uint32_t mask = 0, total = UINT32_MAX;
  int active = 0;
  while (at < n) {
    cats_wv_block b;
    unsigned rate, power;
    int rc = cats_wv_parse_mode(p + at, n - at, &b, 1);
    if (rc)return rc;
    at += b.bytes;
    if (!b.frames)continue;
    if (!(b.flags & UINT32_C(0x80000000)) || !b.m[14].p || b.m[14].n < 2 || b.bits != 8 || b.index != done)return CATS_WAVPACK_CORRUPT;
    power = b.m[14].p[0];
    if (power > 28 || !b.rate || ((uint64_t)b.rate << power) > UINT_MAX / 8u)return CATS_WAVPACK_UNSUPPORTED;
    rate = (b.rate << power) * 8u;
    if (b.flags & 0x800) {
      if (active)return CATS_WAVPACK_CORRUPT;
      active = 1;
      gc = 0;
      gf = b.frames;
      gr = rate;
      mask = b.mask;
      decl = b.decl_ch;
      if (!done)total = b.total;
    } else if (!active || gf != b.frames || gr != rate)return CATS_WAVPACK_CORRUPT;
    if (gc + b.ch > 8)return CATS_WAVPACK_UNSUPPORTED;
    if (dst) {
      if (gc + b.ch > f->channels || done > *frames || gf > *frames - done)return CATS_WAVPACK_CORRUPT;
      rc = cats_wv_dsd_block_read(&b, dst + done * f->channels, f->channels, gc);
      if (rc)return rc;
    }
    gc += b.ch;
    if (b.flags & 0x1000) {
      if (!active || (decl && decl != gc))return CATS_WAVPACK_CORRUPT;
      if (!done && !dst) {
        f->channels = gc;
        f->bit_rate = gr;
        f->block_frames = gf;
        f->channel_mask = mask ? mask : cats_wv_default_mask(gc);
      }
      if (gc != f->channels || gr != f->bit_rate || (mask && mask != f->channel_mask) || gf > cap / gc || done > cap / gc - gf)return CATS_WAVPACK_INVALID;
      done += gf;
      active = 0;
    }
  }
  if (active || !done || (total != UINT32_MAX && done != total) || (dst && done != *frames))return CATS_WAVPACK_CORRUPT;
  *frames = done;
  return 0;
}
static inline int cats_wavpack_dsd_decode(const uint8_t *src, size_t bytes, size_t max_values, uint8_t **out, size_t *frames, cats_wavpack_dsd_format *format)
{
  cats_wavpack_dsd_format f = {0, 0, 0, 0};
  size_t n = 0;
  uint8_t *v;
  int rc;
  if (out) * out = NULL;
  if (frames) * frames = 0;

  if (!src || !bytes || !max_values || !out || !frames || !format)return CATS_WAVPACK_INVALID;
  if (!cats_wv_trim(&src, &bytes))return CATS_WAVPACK_CORRUPT;
  rc = cats_wv_dsd_walk(src, bytes, max_values, &f, &n, NULL);
  if (rc)return rc;
  v = (uint8_t*)malloc(n * f.channels);
  if (!v)return CATS_WAVPACK_MEMORY;
  rc = cats_wv_dsd_walk(src, bytes, max_values, &f, &n, v);
  if (rc) {
    free(v);
    return rc;
  }
  *out = v;
  *frames = n;
  *format = f;
  return 0;
}
/* DSF (Sony) and uncompressed DSDIFF (Philips). Byte-exact audio, not
 * archival preservation of arbitrary metadata or partial final bytes.
 * All APIs use canonical speaker order and MSB-first interleaved bytes. */
static inline uint64_t cats_wv_dsd_le64(const uint8_t *p)
{
  return cats_wv_r32(p) | ((uint64_t)cats_wv_r32(p + 4) << 32);
}
static inline void cats_wv_dsd_wle64(uint8_t *p, uint64_t v)
{
  cats_wv_w32(p, (uint32_t)v);
  cats_wv_w32(p + 4, (uint32_t)(v >> 32));
}
static inline uint32_t cats_wv_dsd_be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t cats_wv_dsd_be64(const uint8_t *p)
{
  return ((uint64_t)cats_wv_dsd_be32(p) << 32) | cats_wv_dsd_be32(p + 4);
}
static inline void cats_wv_dsd_wbe32(uint8_t *p, uint32_t v)
{
  unsigned i;
  for (i = 0; i < 4; i++)p[i] = (uint8_t)(v >> (24 - 8 * i));
}
static inline void cats_wv_dsd_wbe64(uint8_t *p, uint64_t v)
{
  cats_wv_dsd_wbe32(p, (uint32_t)(v >> 32));
  cats_wv_dsd_wbe32(p + 4, (uint32_t)v);
}
static inline uint8_t cats_wv_dsd_reverse(uint8_t v)
{
  unsigned x = v;
  x = ((x & 0x55) << 1)|((x>>1) & 0x55);
  x = ((x & 0x33) << 2)|((x>>2) & 0x33);
  return (uint8_t)((x << 4)|(x>>4));
}
static inline unsigned cats_wv_dsf_type(unsigned ch, uint32_t mask)
{
  static const unsigned counts[8] = {0, 1, 2, 3, 4, 4, 5, 6};
  static const uint32_t masks[8] = {0, 4, 3, 7, 0x33, 0xf, 0x37, 0x3f};
  unsigned i;
  if (!mask)mask = cats_wv_default_mask(ch);
  for (i = 1; i <= 7; i++)if (ch == counts[i] && mask == masks[i])return i;
  return 0;
}
static inline int cats_wavpack_dsf_write(const uint8_t *src, size_t frames, const cats_wavpack_dsd_format *f, unsigned lsb, uint8_t **out, size_t *bytes)
{
  unsigned ch, type;
  size_t blocks, n, i, j;
  uint8_t *v;
  unsigned base, power;
  if (out) * out = NULL;
  if (bytes) * bytes = 0;

  if (!src || !frames || !f || !out || !bytes || lsb > 1 || !cats_wv_dsd_rate(f->bit_rate, &base, &power) || !(type = cats_wv_dsf_type(f->channels, f->channel_mask)) || frames > UINT64_MAX / 8)return CATS_WAVPACK_INVALID;
  ch = f->channels;
  blocks = frames / 4096 + (frames % 4096 != 0);
  if (blocks > (SIZE_MAX - 92) / 4096 / ch)return CATS_WAVPACK_INVALID;
  n = blocks * 4096 * ch;
  v = (uint8_t*)calloc(n + 92, 1);
  if (!v)return CATS_WAVPACK_MEMORY;
  memcpy(v, "DSD ", 4);
  cats_wv_dsd_wle64(v + 4, 28);
  cats_wv_dsd_wle64(v + 12, n + 92);
  memcpy(v + 28, "fmt ", 4);
  cats_wv_dsd_wle64(v + 32, 52);
  cats_wv_w32(v + 40, 1);
  cats_wv_w32(v + 48, type);
  cats_wv_w32(v + 52, ch);
  cats_wv_w32(v + 56, f->bit_rate);
  cats_wv_w32(v + 60, lsb ? 1 : 8);
  cats_wv_dsd_wle64(v + 64, (uint64_t)frames * 8);
  cats_wv_w32(v + 72, 4096);
  memcpy(v + 80, "data", 4);
  cats_wv_dsd_wle64(v + 84, n + 12);
  for (i = 0; i < frames; i++)for (j = 0; j < ch; j++) {
      uint8_t x = src[i * ch + j];
      v[92 + (i / 4096 * ch + j) * 4096 + i % 4096] = lsb ? cats_wv_dsd_reverse(x) : x;
    }
  *out = v;
  *bytes = n + 92;
  return 0;
}
static inline int cats_wavpack_dsf_read(const uint8_t *p, size_t n, size_t cap, uint8_t **out, size_t *frames, cats_wavpack_dsd_format *f)
{
  static const uint32_t masks[8] = {0, 4, 3, 7, 0x33, 0xf, 0x37, 0x3f};
  unsigned ch, type, rate, bits, base, power;
  uint64_t count, decl, tag;
  size_t a, blocks, i, j;
  uint8_t *v;
  if (out) * out = NULL;
  if (frames) * frames = 0;
  if (!p || !out || !frames || !f || !cap || n < 92)return CATS_WAVPACK_INVALID;
  if (memcmp(p, "DSD ", 4) || cats_wv_dsd_le64(p + 4) != 28 || cats_wv_dsd_le64(p + 12) != n || memcmp(p + 28, "fmt ", 4) || cats_wv_dsd_le64(p + 32) != 52 || cats_wv_r32(p + 40) != 1 || cats_wv_r32(p + 44) || memcmp(p + 80, "data", 4) || cats_wv_r32(p + 72) != 4096)return CATS_WAVPACK_CORRUPT;
  tag = cats_wv_dsd_le64(p + 20);
  decl = cats_wv_dsd_le64(p + 84);
  type = cats_wv_r32(p + 48);
  ch = cats_wv_r32(p + 52);
  rate = cats_wv_r32(p + 56);
  bits = cats_wv_r32(p + 60);
  count = cats_wv_dsd_le64(p + 64);
  if (!type || type > 7 || cats_wv_dsf_type(ch, masks[type]) != type || !cats_wv_dsd_rate(rate, &base, &power) || (bits != 1 && bits != 8) || !count || count % 8)return CATS_WAVPACK_UNSUPPORTED;
  count /= 8;
  if (count > cap / ch || count > SIZE_MAX)return CATS_WAVPACK_INVALID;
  a = (size_t)count;
  blocks = a / 4096 + (a % 4096 != 0);
  if (blocks > (SIZE_MAX - 92) / 4096 / ch || decl != 12 + (uint64_t)blocks * 4096 * ch || decl > n - 80 || (tag ? tag != 80 + decl : 80 + decl != n))return CATS_WAVPACK_CORRUPT;
  v = (uint8_t*)malloc(a * ch);
  if (!v)return CATS_WAVPACK_MEMORY;
  for (i = 0; i < a; i++)for (j = 0; j < ch; j++) {
      uint8_t x = p[92 + (i / 4096 * ch + j) * 4096 + i % 4096];
      v[i * ch + j] = bits == 1 ? cats_wv_dsd_reverse(x) : x;
    }
  f->bit_rate = rate;
  f->channels = ch;
  f->channel_mask = masks[type];
  f->block_frames = 0;
  *frames = a;
  *out = v;
  return 0;
}
static inline void cats_wv_dff_chunk(cats_wv_buf *b, const char *id, const void *p, size_t n)
{
  uint8_t h[12];
  memcpy(h, id, 4);
  cats_wv_dsd_wbe64(h + 4, n);
  cats_wv_append(b, h, 12);
  cats_wv_append(b, p, n);
  if (n & 1)cats_wv_byte(b, 0);
}
static inline int cats_wavpack_dff_write(const uint8_t *src, size_t frames, const cats_wavpack_dsd_format *f, uint8_t **out, size_t *bytes)
{
  static const char ids[6][5] = {"MLFT", "MRGT", "C   ", "LFE ", "LS  ", "RS  "};
  cats_wv_buf b = {NULL, 0, 0, 0}, prop = {NULL, 0, 0, 0};
  unsigned ch, c, k = 0, base, power;
  uint32_t mask;
  uint8_t z[32] = {0}, h[16] = {0};
  int rc = CATS_WAVPACK_MEMORY;
  if (out) * out = NULL;
  if (bytes) * bytes = 0;
  if (!src || !frames || !f || !out || !bytes || !cats_wv_dsf_type(f->channels, f->channel_mask) || !cats_wv_dsd_rate(f->bit_rate, &base, &power) || frames > SIZE_MAX / f->channels)return CATS_WAVPACK_INVALID;
  ch = f->channels;
  mask = f->channel_mask ? f->channel_mask : cats_wv_default_mask(ch);
  memcpy(h, "FRM8", 4);
  memcpy(h + 12, "DSD ", 4);
  cats_wv_append(&b, h, 16);
  z[0] = 1;
  z[1] = 5;
  cats_wv_dff_chunk(&b, "FVER", z, 4);
  cats_wv_append(&prop, "SND ", 4);
  cats_wv_dsd_wbe32(z, f->bit_rate);
  cats_wv_dff_chunk(&prop, "FS  ", z, 4);
  z[0] = 0;
  z[1] = (uint8_t)ch;
  for (c = 0; c < 6; c++)if (mask & (1u << c)) {
      const char *s = ch == 2 ? (c == 0 ? "SLFT" : "SRGT") : ids[c];
      memcpy(z + 2 + 4 * k++, s, 4);
    }
  cats_wv_dff_chunk(&prop, "CHNL", z, 2 + 4 * ch);
  memcpy(z, "DSD ", 4);
  z[4] = 14;
  memcpy(z + 5, "not compressed", 14);
  cats_wv_dff_chunk(&prop, "CMPR", z, 19);
  if (prop.err)goto done;
  cats_wv_dff_chunk(&b, "PROP", prop.p, prop.n);
  cats_wv_dff_chunk(&b, "DSD ", src, frames * ch);
  if (b.err)goto done;
  cats_wv_dsd_wbe64(b.p + 4, b.n - 12);
  *out = b.p;
  *bytes = b.n;
  b.p = NULL;
  rc = 0;
done: free(b.p);
  free(prop.p);
  return rc;
}
static inline unsigned cats_wv_dff_chan(const uint8_t *p)
{
  if (!memcmp(p, "SLFT", 4) || !memcmp(p, "MLFT", 4))return 1;
  if (!memcmp(p, "SRGT", 4) || !memcmp(p, "MRGT", 4))return 2;
  if (!memcmp(p, "C   ", 4))return 4;
  if (!memcmp(p, "LFE ", 4))return 8;
  if (!memcmp(p, "LS  ", 4))return 16;
  if (!memcmp(p, "RS  ", 4))return 32;
  return 0;
}
static inline int cats_wavpack_dff_read(const uint8_t *p, size_t n, size_t cap, uint8_t **out, size_t *frames, cats_wavpack_dsd_format *f)
{
  size_t at = 16, ds = 0, i, j;
  const uint8_t *audio = NULL;
  unsigned ch = 0, rate = 0, order[6] = {0}, base, power, ver = 0, prop = 0, cmpr = 0;
  uint32_t mask = 0;
  uint8_t *v;
  if (out) * out = NULL;
  if (frames) * frames = 0;
  if (!p || !out || !frames || !f || !cap || n < 16)return CATS_WAVPACK_INVALID;
  if (memcmp(p, "FRM8", 4) || cats_wv_dsd_be64(p + 4) != n - 12 || memcmp(p + 12, "DSD ", 4))return CATS_WAVPACK_CORRUPT;
  while (at < n) {
    const uint8_t *h = p + at,*q;
    uint64_t sz;
    size_t s;
    if (n - at < 12)return CATS_WAVPACK_CORRUPT;
    sz = cats_wv_dsd_be64(h + 4);
    at += 12;
    if (sz > n - at || ((sz & 1) && sz == n - at))return CATS_WAVPACK_CORRUPT;
    s = (size_t)sz;
    q = p + at;
    at += s + (s & 1);
    if (!memcmp(h, "FVER", 4)) {
      if (ver || s != 4 || q[0] != 1)return CATS_WAVPACK_UNSUPPORTED;
      ver = 1;
    } else if (!memcmp(h, "PROP", 4)) {
      size_t z = 4;
      if (prop || s < 4 || memcmp(q, "SND ", 4))return CATS_WAVPACK_CORRUPT;
      prop = 1;
      while (z < s) {
        const uint8_t *ph = q + z,*d;
        uint64_t t;
        size_t w;
        if (s - z < 12)return CATS_WAVPACK_CORRUPT;
        t = cats_wv_dsd_be64(ph + 4);
        z += 12;
        if (t > s - z || ((t & 1) && t == s - z))return CATS_WAVPACK_CORRUPT;
        w = (size_t)t;
        d = q + z;
        z += w + (w & 1);
        if (!memcmp(ph, "FS  ", 4)) {
          if (rate || w != 4)return CATS_WAVPACK_CORRUPT;
          rate = cats_wv_dsd_be32(d);
        } else if (!memcmp(ph, "CHNL", 4)) {
          if (ch || w < 2)return CATS_WAVPACK_CORRUPT;
          ch = ((unsigned)d[0] << 8) | d[1];
          if (!ch || ch > 6 || w != 2 + 4 * ch)return CATS_WAVPACK_UNSUPPORTED;
          for (i = 0; i < ch; i++) {
            unsigned bit = cats_wv_dff_chan(d + 2 + 4 * i);
            if (!bit || mask & bit)return CATS_WAVPACK_UNSUPPORTED;
            mask |= bit;
            order[i] = bit;
          }
        } else if (!memcmp(ph, "CMPR", 4)) {
          if (cmpr || w < 5 || memcmp(d, "DSD ", 4))return CATS_WAVPACK_UNSUPPORTED;
          cmpr = 1;
        }
      }
    } else if (!memcmp(h, "DSD ", 4)) {
      if (audio || !prop || !ver)return CATS_WAVPACK_CORRUPT;
      audio = q;
      ds = s;
    } else if (!memcmp(h, "DST ", 4))return CATS_WAVPACK_UNSUPPORTED;
  }
  if (!audio || !cmpr || !ch || !ds || ds % ch || ds > cap || !cats_wv_dsf_type(ch, mask) || !cats_wv_dsd_rate(rate, &base, &power))return CATS_WAVPACK_UNSUPPORTED;
  for (i = 0; i < ch; i++)order[i] = cats_wv_pop(mask & (order[i] - 1));
  v = (uint8_t*)malloc(ds);
  if (!v)return CATS_WAVPACK_MEMORY;
  for (i = 0; i < ds; i += ch)for (j = 0; j < ch; j++)v[i + order[j]] = audio[i + j];
  f->bit_rate = rate;
  f->channels = ch;
  f->channel_mask = mask;
  f->block_frames = 0;
  *frames = ds / ch;
  *out = v;
  return 0;
}
/* v1772: one complete multichannel block group per push. Coding stays in
 * the native integer/float/hybrid/DSD encoders. No unbounded buffering. */
#define CATS_WAVPACK_STREAM_INTEGER 0u
#define CATS_WAVPACK_STREAM_FLOAT 1u
#define CATS_WAVPACK_STREAM_HYBRID 2u
#define CATS_WAVPACK_STREAM_DSD 3u
typedef struct cats_wavpack_stream_v1772 {
  cats_wavpack_format pcm;
  cats_wavpack_dsd_format dsd;
  cats_wavpack_hybrid_options hybrid;
  unsigned mode, effort, paired, block_frames, status;
  uint32_t total, position;
  uint64_t main_bytes, correction_bytes;
} cats_wavpack_stream_v1772;
typedef struct cats_wavpack_stream_packet_v1772 {
  uint8_t *main, *correction;
  size_t main_bytes, correction_bytes;
  uint32_t index, frames;
  cats_wavpack_lossless_stats_v1754 lossless;
  cats_wavpack_hybrid_stats hybrid;
  cats_wavpack_dsd_stats dsd;
} cats_wavpack_stream_packet_v1772;
static inline void cats_wavpack_stream_packet_free_v1772(cats_wavpack_stream_packet_v1772 *p)
{
  if (p) {
    free(p->main);
    free(p->correction);
    memset(p, 0, sizeof(*p));
  }
}
/* total_frames=0 means unknown. UINT32_MAX is the unknown-total sentinel. */
static inline int cats_wavpack_stream_init_pcm_v1772(cats_wavpack_stream_v1772 *s,
    const cats_wavpack_format *f, unsigned mode, unsigned effort,
    const cats_wavpack_hybrid_options *hybrid, unsigned paired, uint32_t total_frames)
{
  cats_wavpack_stream_v1772 t;
  if (!s || !cats_wv_valid(f) || mode > 2 || effort > 2 || paired > 1 || total_frames == UINT32_MAX ||
      (mode == 1 && f->bits != 32) || (mode != 2 && (hybrid || paired)) ||
      (mode == 2 && (!hybrid || hybrid->bitrate_q8 < 512 || hybrid->bitrate_q8 > 6144 || hybrid->effort > 2 ||
                     hybrid->shaping_q10 < -1000 || hybrid->shaping_q10 > 1024 || hybrid->flags > 1 || effort != hybrid->effort)))return CATS_WAVPACK_INVALID;
  memset(&t, 0, sizeof(t));
  t.pcm = *f;
  t.mode = mode;
  t.effort = effort;
  t.paired = paired;
  if (hybrid)t.hybrid = *hybrid;
  t.block_frames = f->block_frames ? f->block_frames : 8192;
  t.pcm.block_frames = t.block_frames;
  t.total = total_frames ? total_frames : UINT32_MAX;
  t.status = 1;
  *s = t;
  return 0;
}
static inline int cats_wavpack_stream_init_dsd_v1772(cats_wavpack_stream_v1772 *s,
    const cats_wavpack_dsd_format *f, unsigned effort, uint32_t total_frames)
{
  cats_wavpack_stream_v1772 t;
  unsigned base, power;
  if (!s || !f || effort > 3 || total_frames == UINT32_MAX || f->channels < 1 || f->channels > 8 ||
      f->block_frames > CATS_WAVPACK_MAX_BLOCK || (f->channel_mask && cats_wv_pop(f->channel_mask) != f->channels) ||
      !cats_wv_dsd_rate(f->bit_rate, &base, &power))return CATS_WAVPACK_INVALID;
  memset(&t, 0, sizeof(t));
  t.dsd = *f;
  t.mode = 3;
  t.effort = effort;
  t.block_frames = f->block_frames ? f->block_frames : 16384;
  t.dsd.block_frames = t.block_frames;
  t.total = total_frames ? total_frames : UINT32_MAX;
  t.status = 1;
  *s = t;
  return 0;
}
/* Only freshly generated private blocks are accepted. DSD file-level metadata
 * is emitted once; checksums are recalculated for both hybrid members and DSD. */
static inline int cats_wv_stream_rebase_v1772(uint8_t *p, size_t *bytes, unsigned mode,
    uint32_t index, uint32_t total, uint32_t frames, unsigned channels)
{
  size_t rd = 0, wr = 0;
  unsigned ch = 0;
  if (!p || !bytes || !*bytes)return CATS_WAVPACK_CORRUPT;
  while (rd < *bytes) {
    cats_wv_block b;
    uint8_t *q;
    size_t n, skip = 0, k;
    uint32_t sum = UINT32_MAX;
    int rc;
    rc = cats_wv_parse_mode(p + rd, *bytes - rd, &b, mode == 3 ? 1 : mode == 2 ? 2 : 0);
    if (rc)return rc;
    if (b.index || b.total != frames || b.frames != frames || ch + b.ch > channels ||
        ((b.flags & 0x800u) != 0) != (ch == 0) || ((b.flags & 0x1000u) != 0) != (ch + b.ch == channels))return CATS_WAVPACK_CORRUPT;
    n = b.bytes;
    q = p + rd;
    if (mode == 3 && index && !ch) {
      static const uint8_t filemeta[10] = {0x2a, 1, 3, 0x20, 0x68, 2, 'd', 'f', 'f', 0};
      if (n < 42 || memcmp(q + 32, filemeta, sizeof(filemeta)))return CATS_WAVPACK_CORRUPT;
      skip = sizeof(filemeta);
    }
    if ((mode == 2 || mode == 3) && (n < 38 || q[n - 6] != 0x2f || q[n - 5] != 2))return CATS_WAVPACK_CORRUPT;
    if (skip)memmove(q + 32, q + 32 + skip, n - 32 - skip);
    memmove(p + wr, q, n - skip);
    q = p + wr;
    rd += n;
    n -= skip;
    wr += n;
    cats_wv_w32(q + 4, (uint32_t)(n - 8));
    cats_wv_w32(q + 12, total);
    cats_wv_w32(q + 16, index);
    if (mode == 2 || mode == 3) {
      for (k = 0; k < n - 6; k += 2)sum = sum * 3u+cats_wv_r16(q + k);
      cats_wv_w32(q + n - 4, sum);
    }
    ch += b.ch;
  }
  if (ch != channels)return CATS_WAVPACK_CORRUPT;
  *bytes = wr;
  return 0;
}
/* 1..block_frames per push; DSD frame = one MSB-first byte per channel.
 * PCM is right-aligned int32; FLOAT is raw binary32 bits. Caps are per group,
 * zero unlimited. State and output untouched on failure. On success caller
 * owns both buffers; release packet before reusing it. */
static inline int cats_wv_stream_push_v1772(cats_wavpack_stream_v1772 *s, const void *src,
    size_t frames, size_t main_cap, size_t correction_cap, cats_wavpack_stream_packet_v1772 *out)
{
  cats_wavpack_stream_packet_v1772 p;
  unsigned channels;
  int rc;
  if (!s || !out || !src || s->status != 1 || s->mode > 3 || !frames || frames > s->block_frames ||
      frames > UINT32_MAX - 1u-s->position || (s->total != UINT32_MAX &&
          (s->position > s->total || frames > s->total - s->position)) || (!s->paired && correction_cap))return CATS_WAVPACK_INVALID;
  memset(&p, 0, sizeof(p));
  p.index = s->position;
  p.frames = (uint32_t)frames;
  channels = s->mode == 3 ? s->dsd.channels : s->pcm.channels;
  if (s->mode == 3)rc = cats_wavpack_dsd_encode((const uint8_t *)src, frames, &s->dsd, s->effort, &p.main, &p.main_bytes, &p.dsd);
  else if (s->mode == 2)rc = cats_wavpack_encode_hybrid((const int32_t *)src, frames, &s->pcm, &s->hybrid, &p.main, &p.main_bytes,
                               s->paired ? &p.correction : NULL, s->paired ? &p.correction_bytes : NULL, &p.hybrid);
  else rc = cats_wavpack_encode_lossless_v1754((const int32_t*)src, frames, &s->pcm, s->mode == 1, s->effort, main_cap, &p.main, &p.main_bytes, &p.lossless);
  if (rc)goto fail;
  rc = cats_wv_stream_rebase_v1772(p.main, &p.main_bytes, s->mode, s->position, s->total, p.frames, channels);
  if (rc)goto fail;
  if (s->paired) {
    rc = cats_wv_stream_rebase_v1772(p.correction, &p.correction_bytes, s->mode, s->position, s->total, p.frames, channels);
    if (rc)goto fail;
  }
  if ((main_cap && p.main_bytes > main_cap) || (correction_cap && p.correction_bytes > correction_cap) ||
      p.main_bytes > UINT64_MAX - s->main_bytes || p.correction_bytes > UINT64_MAX - s->correction_bytes) {
    rc = CATS_WAVPACK_MEMORY;
    goto fail;
  }
  s->position += p.frames;
  s->main_bytes += p.main_bytes;
  s->correction_bytes += p.correction_bytes;
  *out = p;
  return 0;
fail: cats_wavpack_stream_packet_free_v1772(&p);
  return rc;
}
static inline int cats_wavpack_stream_push_pcm_v1772(cats_wavpack_stream_v1772 *s, const int32_t *pcm,
    size_t frames, size_t main_cap, size_t correction_cap, cats_wavpack_stream_packet_v1772 *out)
{
  if (!s || s->mode > 2)return CATS_WAVPACK_INVALID;
  return cats_wv_stream_push_v1772(s, pcm, frames, main_cap, correction_cap, out);
}
static inline int cats_wavpack_stream_push_dsd_v1772(cats_wavpack_stream_v1772 *s, const uint8_t *dsd,
    size_t frames, size_t main_cap, cats_wavpack_stream_packet_v1772 *out)
{
  if (!s || s->mode != 3)return CATS_WAVPACK_INVALID;
  return cats_wv_stream_push_v1772(s, dsd, frames, main_cap, 0, out);
}
/* No trailer. Short known-length finish fails without changing state. */
static inline int cats_wavpack_stream_finish_v1772(cats_wavpack_stream_v1772 *s)
{
  if (!s || s->status != 1 || !s->position || (s->total != UINT32_MAX && s->position != s->total))return CATS_WAVPACK_INVALID;
  s->status = 2;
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
#ifndef CATS_WAVPACK_API_V1
#define CATS_WAVPACK_API_V1

/* Inspect the first audio block, skipping tags and metadata-only blocks.
 * The selected decoder still validates the full sequence and its CRCs. */
static inline int cats_wavpack_audio_flags(const uint8_t *src, size_t n, uint32_t *flags)
{
  if (!src || !flags || !cats_wv_trim(&src, &n)) return CATS_ERR_FORMAT;
  while (n >= 32 && !memcmp(src, "wvpk", 4)) {
    uint32_t size = cats_wv_r32(src + 4);
    if (size < 24 || size > n - 8) return CATS_ERR_DECODE;
    if (cats_wv_r32(src + 20)) {
      *flags = cats_wv_r32(src + 24);
      return CATS_OK;
    }
    src += (size_t)size + 8;
    n -= (size_t)size + 8;
  }
  return CATS_ERR_FORMAT;
}

/* Supplying WVC requests strict paired decoding. Never silently substitute
 * the lossy main stream if the caller requested lossless reconstruction. */
static inline int cats_wavpack_audio_decode_pair(const uint8_t *src, size_t n,
    const uint8_t *wvc, size_t wvc_bytes, cats_audio *out)
{
  cats_wavpack_format fm;
  int32_t *p = NULL;
  size_t frames = 0, limit = SIZE_MAX / sizeof *p;
  uint32_t flags;
  if (!src || !out || (!wvc != !wvc_bytes)) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  int rc = cats_wavpack_audio_flags(src, n, &flags);
  if (rc) return rc;
  if (limit > ((size_t)1 << 30)) limit = (size_t)1 << 30;
  if (flags & 8u) {
    rc = cats_wavpack_decode_hybrid(src, n, wvc, wvc_bytes, limit, &p, &frames, &fm);
  } else if (wvc) return CATS_ERR_FORMAT;
  else if (flags & 128u) {
    rc = cats_wv_decode_file(src, n, limit, &p, &frames, &fm, 2);
  } else rc = cats_wavpack_decode(src, n, limit, &p, &frames, &fm);
  if (rc == CATS_WAVPACK_MEMORY) return CATS_ERR_NOMEM;
  if (rc == CATS_WAVPACK_UNSUPPORTED) return CATS_ERR_UNSUPPORTED;
  if (rc) return CATS_ERR_DECODE;
  out->pcm = p;
  out->frames = frames;
  out->channels = fm.channels;
  out->sample_rate = fm.sample_rate;
  out->bits = fm.bits;
  return CATS_OK;
}

static inline int cats_wavpack_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  return cats_wavpack_audio_decode_pair(src, n, NULL, 0, out);
}

static inline int cats_wavpack_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_wavpack_format fm;
  (void)opt;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  memset(&fm, 0, sizeof fm);
  fm.sample_rate = in->sample_rate;
  fm.channels = in->channels;
  fm.bits = in->bits;
  fm.block_frames = 4096;
  if (cats_wavpack_encode(in->pcm, in->frames, &fm, out, out_n)) {
    return CATS_ERR_ENCODE;
  }
  return CATS_OK;
}
#endif /* CATS_WAVPACK_API_V1 */

/* ==== cats common API (end) ==== */
