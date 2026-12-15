/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Native AC-3 / E-AC-3 family. Numeric allocation, exponent and
 * quantizer tables are the normative values of ATSC A/52:2018.
 * Native AC-3 / E-AC-3 encoder family. ATSC A/52:2018 sections 5,7,8,
 * Annex E; numeric bit allocation tables from the normative specification.
 * Standalone C99/C++11; no external codec runtime.
 *
 * Basic usage:
 *	cats_audio au;   // filled elsewhere
 *	uint8_t *out; size_t out_size;
 *	if (cats_ac3_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_ac3_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_ac3_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: encode only; opt->bitrate in bit/s (default 192000).
 */
#ifndef CATS_AC3_H
#define CATS_AC3_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned sample_rate, channels, bitrate;
} cats_ac3_config;
typedef struct {
  size_t frames, bytes, nonzero_coefficients, priming_samples, end_padding;
} cats_ac3_stats;
typedef struct {
  uint8_t *p;
  size_t bits, cap;
  int bad;
} cats_ac3__writer;
static inline void cats_ac3__put(cats_ac3__writer *w, unsigned n, unsigned x)
{
  if (w->bad || n > 32 || w->bits > w->cap || n > w->cap - w->bits) {
    w->bad = 1;
    return;
  }
  for (unsigned i = n; i; i--) {
    if (w->p)w->p[w->bits / 8] |= (uint8_t)(((x >> (i - 1)) & 1u) << (7 - w->bits % 8));
    w->bits++;
  }
}
static inline int cats_ac3__max(int a, int b)
{
  return a > b ? a : b;
}
static inline int cats_ac3__min(int a, int b)
{
  return a < b ? a : b;
}
/* A/52 tables 7.12, 7.14, 7.15, 7.16; hearing threshold in units of 16. */
static const uint8_t cats_ac3__band[51] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 31, 34, 37, 40, 43, 46, 49, 55, 61, 67, 73, 79, 85, 97, 109, 121, 133, 157, 181, 205, 229, 253};
static const uint8_t cats_ac3__lat[256] = {
  64, 63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 52, 51, 50, 49, 48, 47, 47,
  46, 45, 44, 44, 43, 42, 41, 41, 40, 39, 38, 38, 37, 36, 36, 35, 35, 34, 33, 33,
  32, 32, 31, 30, 30, 29, 29, 28, 28, 27, 27, 26, 26, 25, 25, 24, 24, 23, 23, 22,
  22, 21, 21, 21, 20, 20, 19, 19, 19, 18, 18, 18, 17, 17, 17, 16, 16, 16, 15, 15,
  15, 14, 14, 14, 13, 13, 13, 13, 12, 12, 12, 12, 11, 11, 11, 11, 10, 10, 10, 10,
  10, 9, 9, 9, 9, 9, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 7, 6, 6,
  6, 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 4,
  4, 4, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};
static const uint8_t cats_ac3__hth[3][50] = {
  {0x4d, 0x4d, 0x44, 0x40, 0x3e, 0x3c, 0x3b, 0x3b, 0x3a, 0x3a, 0x3a, 0x3a, 0x3a, 0x39, 0x39, 0x39, 0x38, 0x38, 0x37, 0x37, 0x36, 0x36, 0x35, 0x35, 0x34, 0x34, 0x33, 0x32, 0x31, 0x30, 0x2f, 0x2f, 0x2f, 0x2f, 0x30, 0x31, 0x34, 0x39, 0x3e, 0x42, 0x46, 0x49, 0x4a, 0x46, 0x44, 0x44, 0x52, 0x80, 0x84, 0x84},
  {0x4f, 0x4f, 0x46, 0x41, 0x3e, 0x3d, 0x3c, 0x3b, 0x3b, 0x3a, 0x3a, 0x3a, 0x3a, 0x3a, 0x39, 0x39, 0x39, 0x38, 0x38, 0x38, 0x37, 0x37, 0x36, 0x36, 0x35, 0x35, 0x34, 0x34, 0x32, 0x31, 0x30, 0x2f, 0x2f, 0x2f, 0x2f, 0x30, 0x32, 0x35, 0x39, 0x3e, 0x42, 0x45, 0x4a, 0x49, 0x46, 0x44, 0x48, 0x63, 0x84, 0x84},
  {0x58, 0x58, 0x4b, 0x45, 0x42, 0x3f, 0x3e, 0x3d, 0x3c, 0x3b, 0x3b, 0x3b, 0x3a, 0x3a, 0x3a, 0x3a, 0x3a, 0x3a, 0x3a, 0x3a, 0x39, 0x39, 0x39, 0x39, 0x38, 0x38, 0x38, 0x37, 0x36, 0x35, 0x34, 0x33, 0x32, 0x31, 0x30, 0x2f, 0x2f, 0x2f, 0x30, 0x31, 0x33, 0x35, 0x3c, 0x41, 0x47, 0x4a, 0x46, 0x44, 0x45, 0x4e}
};
static const uint8_t cats_ac3__baptab[64] = {0, 1, 1, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15, 15};
static const unsigned cats_ac3__bits[16] = {0, 0, 0, 3, 0, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14, 16};
static inline int cats_ac3__low(int low, int a, int b, int i)
{
  if (i >= 20)return cats_ac3__max(0, low - 128);
  if (a + 256 == b)return i < 7 ? 384 : 320;
  if (a > b)return cats_ac3__max(0, low - 64);
  return low;
}
typedef struct {
  double c[256];
  uint8_t exp[256], bap[256];
  int mask[50];
  unsigned end, groups, step;
} cats_ac3__channel;
/* Default bit allocation parameters: sdcy=2, fdcy=1, sgain=1, dbpb=3,
 * floor=7, fgain=4. Reconstruct the exact decoder's mask once per exponent set. */
static inline void cats_ac3__mask(cats_ac3__channel *c, unsigned rate)
{
  unsigned shift = rate >> 2;
  rate &= 3u;
  int bp[50] = {0}, exc[50] = {0}, nb = 0;
  int low = 0, fast = 0, slow = 0, begin = 7;
  for (int i = 0; i < 50 && cats_ac3__band[i] < c->end; i++) {
    unsigned k = cats_ac3__band[i], last = (unsigned)cats_ac3__min(cats_ac3__band[i + 1], (int)c->end);
    int v = 3072 - 128 * c->exp[k++];
    for (; k < last; k++) {
      int b = 3072 - 128 * c->exp[k];
      v = cats_ac3__max(v, b) + cats_ac3__lat[cats_ac3__min(abs(v - b) / 2, 255)];
    }
    bp[i] = v;
    nb++;
  }
  for (int i = 0; i < 2; i++) {
    low = cats_ac3__low(low, bp[i], bp[i + 1], i);
    exc[i] = bp[i] - 640 - low;
  }
  for (int i = 2; i < 7; i++) {
    if (i + 1 < nb)low = cats_ac3__low(low, bp[i], bp[i + 1], i);
    fast = bp[i] - 640;
    slow = bp[i] - 1240;
    exc[i] = fast - low;
    if (i + 1 < nb && bp[i] <= bp[i + 1]) {
      begin = i + 1;
      break;
    }
  }
  for (int i = begin; i < nb; i++) {
    fast = cats_ac3__max(fast - (83 >> shift), bp[i] - 640);
    slow = cats_ac3__max(slow - (19 >> shift), bp[i] - 1240);
    if (i < 22) {
      if (i + 1 < nb)low = cats_ac3__low(low, bp[i], bp[i + 1], i);
      exc[i] = cats_ac3__max(fast - low, slow);
    } else exc[i] = cats_ac3__max(fast, slow);
  }
  for (int i = 0; i < nb; i++) {
    if (bp[i] < 2816)exc[i] += (2816 - bp[i]) / 4;
    c->mask[i] = cats_ac3__max(exc[i], 16 * cats_ac3__hth[rate][(unsigned)i >> shift]);
  }
}
static inline void cats_ac3__allocation(cats_ac3__channel *c, int snr)
{
  if (!snr) {
    memset(c->bap, 0, sizeof(c->bap));
    return;
  }
  int off = (snr - 240) * 4;
  for (int i = 0; i < 50 && cats_ac3__band[i] < c->end; i++) {
    int m = (cats_ac3__max(0, c->mask[i] - off + 2048) & 0x1fe0) -2048;
    for (unsigned k = cats_ac3__band[i]; k < c->end && k < cats_ac3__band[i + 1]; k++) {
      int a = 3072 - 128 * c->exp[k] - m;
      c->bap[k] = cats_ac3__baptab[cats_ac3__min(63, cats_ac3__max(0, a) / 32)];
    }
  }
}
/* v1464: standard allocation parameter codes, local to a syncframe.
 * The legacy fixed mask/allocation above remains unchanged. */
typedef struct {
  unsigned sd, fd, sg, db, floor, fg[6];
} cats_ac3__ba;
static inline unsigned cats_ac3__has_fg(const cats_ac3__ba *ba, unsigned ch)
{
  if (ba)for (unsigned j = 0; j < ch; j++)if (ba->fg[j] != 4)return 1;
  return 0;
}
static inline void cats_ac3__mask_ex(cats_ac3__channel *c, unsigned rate, const cats_ac3__ba *ba, unsigned channel)
{
  static const int sdt[4] = {15, 17, 19, 21}, fdt[4] = {63, 83, 103, 123}, sgt[4] = {1344, 1240, 1144, 1040}, dbt[4] = {0, 1792, 2304, 2816};
  unsigned shift = rate >> 2;
  rate &= 3u;
  int sd = sdt[ba->sd] >> shift, fd = fdt[ba->fd] >> shift, sg = sgt[ba->sg], db = dbt[ba->db], fg = 128 * (1 + (int)ba->fg[channel]);
  int bp[50] = {0}, exc[50] = {0}, nb = 0;
  int low = 0, fast = 0, slow = 0, begin = 7;
  for (int i = 0; i < 50 && cats_ac3__band[i] < c->end; i++) {
    unsigned k = cats_ac3__band[i], last = (unsigned)cats_ac3__min(cats_ac3__band[i + 1], (int)c->end);
    int v = 3072 - 128 * c->exp[k++];
    for (; k < last; k++) {
      int b = 3072 - 128 * c->exp[k];
      v = cats_ac3__max(v, b) + cats_ac3__lat[cats_ac3__min(abs(v - b) / 2, 255)];
    }
    bp[i] = v;
    nb++;
  }
  for (int i = 0; i < 2; i++) {
    low = cats_ac3__low(low, bp[i], bp[i + 1], i);
    exc[i] = bp[i] - fg - low;
  }
  for (int i = 2; i < 7; i++) {
    if (i + 1 < nb)low = cats_ac3__low(low, bp[i], bp[i + 1], i);
    fast = bp[i] - fg;
    slow = bp[i] - sg;
    exc[i] = fast - low;
    if (i + 1 < nb && bp[i] <= bp[i + 1]) {
      begin = i + 1;
      break;
    }
  }
  for (int i = begin; i < nb; i++) {
    fast = cats_ac3__max(fast - fd, bp[i] - fg);
    slow = cats_ac3__max(slow - sd, bp[i] - sg);
    if (i < 22) {
      if (i + 1 < nb)low = cats_ac3__low(low, bp[i], bp[i + 1], i);
      exc[i] = cats_ac3__max(fast - low, slow);
    } else exc[i] = cats_ac3__max(fast, slow);
  }
  for (int i = 0; i < nb; i++) {
    if (bp[i] < db)exc[i] += (db - bp[i]) / 4;
    c->mask[i] = cats_ac3__max(exc[i], 16 * cats_ac3__hth[rate][(unsigned)i >> shift]);
  }
}
static inline void cats_ac3__allocation_ex(cats_ac3__channel *c, int snr, unsigned floor_code)
{
  if (!snr) {
    memset(c->bap, 0, sizeof(c->bap));
    return;
  }
  static const int floors[8] = {752, 688, 624, 560, 496, 368, 240, -2048};
  int off = (snr - 240) * 4, floor = floors[floor_code];
  for (int i = 0; i < 50 && cats_ac3__band[i] < c->end; i++) {
    int m = (cats_ac3__max(0, c->mask[i] - off - floor) & 0x1fe0) + floor;
    for (unsigned k = cats_ac3__band[i]; k < c->end && k < cats_ac3__band[i + 1]; k++) {
      int a = 3072 - 128 * c->exp[k] - m;
      c->bap[k] = cats_ac3__baptab[cats_ac3__min(63, cats_ac3__max(0, a) / 32)];
    }
  }
}
static inline int cats_ac3__exponent(double x)
{
  int e = 24;
  if (fabs(x) > 0) {
    int t;
    frexp(fabs(x), &t);
    e = -t;
  }
  return cats_ac3__max(0, cats_ac3__min(24, e));
}
static inline void cats_ac3__exponents(cats_ac3__channel *c, unsigned end, unsigned step)
{
  int ex[256];
  unsigned groups = (end - 1 + 3 * step - 1) / (3 * step), ng = 3 * groups;
  c->end = end;
  c->groups = groups;
  c->step = step;
  ex[0] = cats_ac3__min(15, cats_ac3__exponent(c->c[0]));
  for (unsigned j = 1; j <= ng; j++) {
    int e = 24;
    for (unsigned k = 1 + (j - 1) * step; k < 1 + j * step && k < end; k++)e = cats_ac3__min(e, cats_ac3__exponent(c->c[k]));
    ex[j] = e;
  }
  for (unsigned j = ng; j > 0; j--)ex[j - 1] = cats_ac3__min(ex[j - 1], ex[j] + 2);
  for (unsigned j = 1; j <= ng; j++)ex[j] = cats_ac3__min(ex[j], ex[j - 1] + 2);
  c->exp[0] = (uint8_t)ex[0];
  for (unsigned k = 1; k < end; k++)c->exp[k] = (uint8_t)ex[1 + (k - 1) / step];
  /* Last group can extend past endmant; store exponent padding for packing. */
  for (unsigned k = end; k <= ng * step && k < 256; k++)c->exp[k] = (uint8_t)ex[1 + (k - 1) / step];
}
static inline double cats_ac3__i0(double x)
{
  double y = x * x / 4, t = 1, s = 1;
  for (unsigned k = 1; k < 40; k++) {
    t *= y / ((double)k * k);
    s += t;
    if (t < s * 1e-16)break;
  }
  return s;
}
static inline void cats_ac3__window(double w[512])
{
  double v[257], s = 0, acc = 0;
  for (unsigned i = 0; i <= 256; i++) {
    double x = 2.0 * i / 256 - 1;
    v[i] = cats_ac3__i0(5 * 3.14159265358979323846 * sqrt((1 - x * x)));
    s += v[i];
  }
  for (unsigned i = 0; i < 256; i++) {
    acc += v[i];
    w[i] = w[511 - i] = sqrt(acc / s);
  }
}
static inline unsigned cats_ac3__quant(double x, unsigned exp, unsigned bap)
{
  static const unsigned levels[6] = {0, 3, 5, 7, 11, 15};
  double a = ldexp(x, (int)exp);
  if (bap <= 5) {
    int n = (int)levels[bap];
    return (unsigned)cats_ac3__min(n - 1, cats_ac3__max(0, (int)floor((a + 1) * n / 2)));
  }
  unsigned n = cats_ac3__bits[bap], half = 1u << (n - 1);
  int q = (int)floor(a * half + 0.5);
  q = cats_ac3__max(-(int)half, cats_ac3__min((int)half - 1, q));
  return (unsigned)q & ((1u << n) -1);
}
/* Grouped codes can span channel boundaries within the same audio block.
 * Build the groups first, then emit each at the position of its first mantissa. */
static inline size_t cats_ac3__mantissas(cats_ac3__writer *w, cats_ac3__channel *c, unsigned channels)
{
  unsigned packed[1536], width[1536], n = 0, gidx[3] = {0}, used[3] = {0};
  size_t nz = 0;
  for (unsigned ch = 0; ch < channels; ch++)for (unsigned k = 0; k < c[ch].end; k++) {
      unsigned bap = c[ch].bap[k];
      if (!bap)continue;
      unsigned v = cats_ac3__quant(c[ch].c[k], c[ch].exp[k], bap);
      if (bap <= 5) {
        static const unsigned middle[6] = {0, 1, 2, 3, 5, 7};
        nz += v != middle[bap];
      } else nz += v != 0;
      if (bap == 1 || bap == 2 || bap == 4) {
        unsigned g = bap == 4 ? 2u : bap == 2 ? 1u : 0u, base = g == 0 ? 3 : g == 1 ? 5 : 11, len = g == 2 ? 2 : 3;
        if (!used[g]) {
          gidx[g] = n;
          packed[n] = 0;
          width[n++] = g == 0 ? 5 : 7;
        }
        packed[gidx[g]] = packed[gidx[g]] * base + v;
        used[g]++;
        if (used[g] == len)used[g] = 0;
      } else {
        packed[n] = v;
        width[n++] = cats_ac3__bits[bap];
      }
    }
  for (unsigned g = 0; g < 3; g++)if (used[g]) {
      unsigned base = g == 0 ? 3 : g == 1 ? 5 : 11, len = g == 2 ? 2 : 3;
      while (used[g]++ < len)packed[gidx[g]] = packed[gidx[g]] * base + base / 2;
    }
  for (unsigned i = 0; i < n; i++)cats_ac3__put(w, width[i], packed[i]);
  return nz;
}
static inline void cats_ac3__write_exps(cats_ac3__writer *w, const cats_ac3__channel *c, int lfe)
{
  unsigned last = c->exp[0];
  cats_ac3__put(w, 4, last);
  for (unsigned g = 0; g < c->groups; g++) {
    unsigned v = 0;
    for (unsigned j = 0; j < 3; j++) {
      unsigned at = 1 + (3 * g + j) * c->step;
      unsigned next = c->exp[at < 256 ? at : 255];
      v = 5 * v + (unsigned)((int)next - (int)last + 2);
      last = next;
    }
    cats_ac3__put(w, 7, v);
  }
  if (!lfe)cats_ac3__put(w, 2, 0);
}
static inline size_t cats_ac3__blocks(cats_ac3__writer *w, cats_ac3__channel c[6][6], unsigned channels, unsigned acmod, unsigned lfe, unsigned bw, int snr)
{
  size_t nz = 0;
  unsigned full = channels - lfe;
  for (unsigned b = 0; b < 6; b++) {
    cats_ac3__put(w, full, 0);
    cats_ac3__put(w, full, 0);
    cats_ac3__put(w, 1, 0); /* long, no dither, no dynrng */
    cats_ac3__put(w, 1, b == 0);
    if (!b)cats_ac3__put(w, 1, 0); /* no coupling */
    if (acmod == 2) {
      cats_ac3__put(w, 1, b == 0);
      if (!b)cats_ac3__put(w, 4, 0);
    }
    for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 2, c[b][j].step == 4 ? 3 : c[b][j].step == 2 ? 2 : 1);
    if (lfe)cats_ac3__put(w, 1, 1);
    for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 6, bw);
    for (unsigned j = 0; j < channels; j++)cats_ac3__write_exps(w, &c[b][j], j >= full);
    cats_ac3__put(w, 1, b == 0);
    if (!b) {
      cats_ac3__put(w, 2, 2);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 3);
      cats_ac3__put(w, 3, 7);
    }
    cats_ac3__put(w, 1, b == 0);
    if (!b) {
      cats_ac3__put(w, 6, (unsigned)snr >> 4);
      for (unsigned j = 0; j < channels; j++) {
        cats_ac3__put(w, 4, (unsigned)snr & 15);
        cats_ac3__put(w, 3, 4);
      }
    }
    cats_ac3__put(w, 2, 0); /* no delta bit allocation or skip */
    for (unsigned j = 0; j < channels; j++)cats_ac3__allocation(&c[b][j], snr);
    nz += cats_ac3__mantissas(w, c[b], channels);
  }
  return nz;
}
static inline uint16_t cats_ac3__crc(uint16_t r, const uint8_t *p, size_t n)
{
  for (size_t j = 0; j < n; j++) {
    r ^= (uint16_t)p[j] << 8;
    for (unsigned k = 0; k < 8; k++)r = (uint16_t)((r << 1) ^ ((r & 0x8000) ? 0x8005 : 0));
  }
  return r;
}
static inline uint16_t cats_ac3__crc_reverse(uint16_t r)
{
  unsigned b = r & 1u;
  return (uint16_t)(((r ^ (b ? 0x8005 : 0)) >> 1) | (b << 15));
}
static inline void cats_ac3__crcs(uint8_t *p, size_t n)
{
  size_t cut = (n / 4 + n / 16) * 2;
  uint16_t r = 0;
  for (size_t i = cut; i > 4; i--) {
    for (unsigned k = 0; k < 8; k++)r = cats_ac3__crc_reverse(r);
    r ^= (uint16_t)p[i - 1] << 8;
  }
  for (unsigned k = 0; k < 16; k++)r = cats_ac3__crc_reverse(r);
  p[2] = (uint8_t)(r >> 8);
  p[3] = (uint8_t)r;
  r = cats_ac3__crc(0, p + cut, n - cut - 2);
  if (r == 0x0b77) {
    p[n - 3] ^= 1;
    r = cats_ac3__crc(0, p + cut, n - cut - 2);
  }
  p[n - 2] = (uint8_t)(r >> 8);
  p[n - 1] = (uint8_t)r;
}
static inline void cats_ac3__header(cats_ac3__writer *w, unsigned rate, unsigned code, unsigned acmod, unsigned lfe)
{
  cats_ac3__put(w, 16, 0x0b77);
  cats_ac3__put(w, 16, 0);
  cats_ac3__put(w, 2, rate & 3u);
  cats_ac3__put(w, 6, code);
  cats_ac3__put(w, 5, 8 + (rate >> 2));
  cats_ac3__put(w, 3, 0);
  cats_ac3__put(w, 3, acmod);
  if ((acmod & 1) && acmod != 1)cats_ac3__put(w, 2, 0);
  if (acmod & 4)cats_ac3__put(w, 2, 0);
  if (acmod == 2)cats_ac3__put(w, 2, 0);
  cats_ac3__put(w, 1, lfe);
  cats_ac3__put(w, 5, 31);
  cats_ac3__put(w, 3, 0);
  cats_ac3__put(w, 1, 0);
  cats_ac3__put(w, 1, 1);
  cats_ac3__put(w, 3, 0);
}
/* v1461: explicit AC-3 channel mode, LFE and dialog normalization.
 * Zero dialnorm fields request the legacy default (31, no attenuation).
 * Nonzero values are the positive magnitude of a negative dB level. */
typedef struct {
  unsigned acmod, lfe, dialnorm, dialnorm2, optimize_channels;
} cats_ac3_layout;
/* v1463: explicit standard metadata. compr and dynrng are coded gain words
 * (0..255), or -1 absent. dynrng is indexed [program][audio block]; a
 * missing word reuses the preceding block's gain, reset to unity at block 0.
 * The native decoder intentionally reconstructs unscaled PCM. */
typedef struct {
  unsigned bsmod, copyright_bit, original_bit, cmixlev, surmixlev, dsurmod;
  unsigned mix_present, dmixmod, ltrt_center, loro_center, ltrt_surround, loro_surround, lfe_mix_present, lfe_mix_level;
  int compr[2], dynrng[2][6];
} cats_ac3_metadata;
static inline void cats_ac3_metadata_init(cats_ac3_metadata *m)
{
  if (m) {
    memset(m, 0, sizeof(*m));
    m->original_bit = 1;
    for (unsigned j = 0; j < 2; j++) {
      m->compr[j] = -1;
      for (unsigned b = 0; b < 6; b++)m->dynrng[j][b] = -1;
    }
  }
}
/* Nearest representable A/52 dynrng gain (linear, nonnegative finite).
 * Endpoints are saturated; NaN/negative/inf are rejected. */
static inline int cats_ac3_dynrng_word(double gain, unsigned *word)
{
  if (!word || !isfinite(gain) || gain < 0)return -1;
  if (gain <= 0.0625) {
    *word = 128;
    return 0;
  }
  if (gain >= 15.75) {
    *word = 127;
    return 0;
  }
  unsigned best = 0;
  double err = HUGE_VAL;
  for (unsigned i = 0; i < 256; i++) {
    int e = (int)(i >> 5);
    if (e >= 4)e -= 8;
    double g = ldexp(1.0 + (double)(i & 31u) / 32.0, e), d = fabs(g - gain);
    if (d < err) {
      err = d;
      best = i;
    }
  }
  *word = best;
  return 0;
}
/* Heavy compression gain has a signed four-bit exponent and four-bit fraction. */
static inline int cats_ac3_compr_word(double gain, unsigned *word)
{
  if (!word || !isfinite(gain) || gain < 0)return -1;
  if (gain <= 1.0 / 256.0) {
    *word = 128;
    return 0;
  }
  if (gain >= 248.0) {
    *word = 127;
    return 0;
  }
  unsigned best = 0;
  double err = HUGE_VAL;
  for (unsigned i = 0; i < 256; i++) {
    int e = (int)(i >> 4);
    if (e >= 8)e -= 16;
    double g = ldexp(1.0 + (double)(i & 15u) / 16.0, e), d = fabs(g - gain);
    if (d < err) {
      err = d;
      best = i;
    }
  }
  *word = best;
  return 0;
}
static inline void cats_ac3__gain_word(cats_ac3__writer *w, int v)
{
  cats_ac3__put(w, 1, v >= 0);
  if (v >= 0)cats_ac3__put(w, 8, (unsigned)v);
}

static inline void cats_ac3__header_layout(cats_ac3__writer *w, unsigned rate, unsigned code, unsigned acmod, unsigned lfe, unsigned dn, unsigned dn2, const cats_ac3_metadata *m)
{
  cats_ac3__put(w, 16, 0x0b77);
  cats_ac3__put(w, 16, 0);
  cats_ac3__put(w, 2, rate & 3u);
  cats_ac3__put(w, 6, code);
  cats_ac3__put(w, 5, 8 + (rate >> 2));
  cats_ac3__put(w, 3, m ? m->bsmod : 0);
  cats_ac3__put(w, 3, acmod);
  if ((acmod & 1u) && acmod != 1)cats_ac3__put(w, 2, m ? m->cmixlev : 0);
  if (acmod & 4u)cats_ac3__put(w, 2, m ? m->surmixlev : 0);
  if (acmod == 2)cats_ac3__put(w, 2, m ? m->dsurmod : 0);
  cats_ac3__put(w, 1, lfe);
  cats_ac3__put(w, 5, dn);
  cats_ac3__gain_word(w, m ? m->compr[0] : -1);
  cats_ac3__put(w, 2, 0);
  if (!acmod) {
    cats_ac3__put(w, 5, dn2);
    cats_ac3__gain_word(w, m ? m->compr[1] : -1);
    cats_ac3__put(w, 2, 0);
  }
  cats_ac3__put(w, 1, m ? m->copyright_bit : 0);
  cats_ac3__put(w, 1, m ? m->original_bit : 1);
  cats_ac3__put(w, 3, 0);
}
/* Annex E independent substream, 6 blocks, explicit exponent strategy
 * (D45 for each block), no spectral extension, coupling, AHT or metadata. */
static inline void cats_ac3__eheader(cats_ac3__writer *w, unsigned rate, unsigned words, unsigned acmod, unsigned lfe, int snr, unsigned step)
{
  unsigned full = (acmod == 1 ? 1 : acmod == 2 ? 2 : acmod == 3 ? 3 : acmod == 5 ? 4 : 5);
  cats_ac3__put(w, 16, 0x0b77);
  cats_ac3__put(w, 5, 0);
  cats_ac3__put(w, 11, words - 1);
  cats_ac3__put(w, 2, rate);
  cats_ac3__put(w, 2, 3);
  cats_ac3__put(w, 3, acmod);
  cats_ac3__put(w, 1, lfe);
  cats_ac3__put(w, 5, 16);
  cats_ac3__put(w, 5, 31);
  cats_ac3__put(w, 4, 0); /* no compression, mixing, information, additional BSI */
  cats_ac3__put(w, 1, 1);
  cats_ac3__put(w, 1, 0); /* explicit exponents, no AHT */
  cats_ac3__put(w, 2, 0); /* frame SNR */
  cats_ac3__put(w, 8, 0x30); /* no transient/switch; explicit dither and bit allocation; other flags off */
  if (acmod > 1)cats_ac3__put(w, 6, 0); /* all blocks uncoupled */
  for (unsigned b = 0; b < 6; b++)for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 2, step == 4 ? 3 : step == 2 ? 2 : 1);
  if (lfe)cats_ac3__put(w, 6, 63);
  for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 5, 31); /* converter strategy */
  cats_ac3__put(w, 10, (unsigned)snr);
  cats_ac3__put(w, 1, 0); /* no block start info */
}
static inline size_t cats_ac3__eblocks(cats_ac3__writer *w, cats_ac3__channel c[6][6], unsigned channels, unsigned acmod, unsigned lfe, unsigned bw, int snr)
{
  size_t nz = 0;
  unsigned full = channels - lfe;
  for (unsigned b = 0; b < 6; b++) {
    cats_ac3__put(w, full, 0);
    cats_ac3__put(w, 1, 0);
    cats_ac3__put(w, 1, 0); /* dither, dynrng, spx (strategy flag after block 0) */
    if (acmod == 2) {
      if (b)cats_ac3__put(w, 1, 0);
      else cats_ac3__put(w, 4, 0);
    }
    for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 6, bw);
    for (unsigned j = 0; j < channels; j++)cats_ac3__write_exps(w, &c[b][j], j >= full);
    cats_ac3__put(w, 1, b == 0);
    if (!b) {
      cats_ac3__put(w, 2, 2);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 3);
      cats_ac3__put(w, 3, 7);
    }
    cats_ac3__put(w, 1, 0); /* no converter SNR offset */
    for (unsigned j = 0; j < channels; j++)cats_ac3__allocation(&c[b][j], snr);
    nz += cats_ac3__mantissas(w, c[b], channels);
  }
  return nz;
}
static inline void cats_ac3__ecrc(uint8_t *p, size_t n)
{
  uint16_t r = cats_ac3__crc(0, p + 2, n - 4);
  p[n - 2] = (uint8_t)(r >> 8);
  p[n - 1] = (uint8_t)r;
}
/* PCM order: mono, stereo, L R C (3.0), L R C S (4.0), L R C Ls Rs
 * (5.0), or L R C LFE Ls Rs (5.1). Output allocated by malloc, atomic
 * publication; count is the number of interleaved scalar samples. */
static inline int cats_ac3__encode(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, int enhanced, uint8_t **out, size_t *bytes, cats_ac3_stats *stats)
{
  static const unsigned rates[3] = {48000, 44100, 32000}, br[19] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640};
  static const unsigned modes[7] = {0, 1, 2, 3, 5, 7, 7};
  static const unsigned map[7][6] = {{0}, {0}, {0, 1}, {0, 2, 1}, {0, 2, 1, 3}, {0, 2, 1, 3, 4}, {0, 2, 1, 4, 5, 3}};
  if (!pcm || !cfg || !out || !bytes || !samples || cfg->channels < 1 || cfg->channels > 6 || samples % cfg->channels)return -1;
  unsigned ri = 3, shift = 0, bi = 0, ch = cfg->channels, lfe = ch == 6, acmod = modes[ch];
  for (unsigned sh = 0; sh <= (enhanced ? 0u : 2u) && ri == 3; sh++)for (unsigned r = 0; r < 3; r++)if ((rates[r]>>sh) == cfg->sample_rate) {
        ri = r;
        shift = sh;
        break;
      }
  while (bi < 19 && (br[bi] * 1000u >> shift) != cfg->bitrate)bi++;
  if (ri == 3 || (!enhanced && bi == 19) || (enhanced && (cfg->bitrate < 32000 || cfg->bitrate > 2048000 || cfg->bitrate % 1000 || ((uint64_t)cfg->bitrate * 96 + cfg->sample_rate - 1) / cfg->sample_rate > 2048)))return -1;
  ri |= shift << 2;
  size_t len = samples / ch;
  if (len > SIZE_MAX - 1791)return -1;
  size_t frames = (len + 256 + 1535) / 1536;
  if (frames > SIZE_MAX / 4098)return -1;
  size_t maxframe = 2 * ((size_t)cfg->bitrate * 96 / cfg->sample_rate + 1), cap = frames * maxframe;
  uint8_t *data = (uint8_t*)malloc(cap);
  cats_ac3__channel (*c)[6] = (cats_ac3__channel (*)[6])calloc(6, sizeof(*c));
  double (*kernel)[512] = (double (*)[512])malloc(256 * sizeof(*kernel));
  if (!data || !c || !kernel) {
    free(data);
    free(c);
    free(kernel);
    return -1;
  }
  double win[512];
  cats_ac3__window(win);
  for (unsigned k = 0; k < 256; k++)for (unsigned n = 0; n < 512; n++)kernel[k][n] = -win[n] * cos(3.14159265358979323846 / 256 * (n + 128.5) * (k + 0.5)) / 256;
  size_t pos = 0, nz = 0;
  uint64_t clock = 0;
  for (size_t frame = 0; frame < frames; frame++) {
    unsigned words = (unsigned)((clock + (uint64_t)cfg->bitrate * 96) / cfg->sample_rate);
    clock = (clock + (uint64_t)cfg->bitrate * 96) % cfg->sample_rate;
    size_t size = 2u * words;
    unsigned code = 2 * bi + ((ri & 3u) == 1 && words > (uint64_t)cfg->bitrate * 96 / cfg->sample_rate);
    for (unsigned b = 0; b < 6; b++)for (unsigned j = 0; j < ch; j++) {
        double x[512];
        size_t base = frame * 1536 + b * 256;
        for (unsigned n = 0; n < 512; n++) {
          size_t t = base + n;
          x[n] = (t >= 256 && t - 256 < len) ? pcm[(t - 256) * ch + map[ch][j]] / 32768.0 : 0;
        }
        for (unsigned k = 0; k < 256; k++) {
          double sum = 0;
          for (unsigned n = 0; n < 512; n++)sum += x[n] * kernel[k][n];
          c[b][j].c[k] = sum;
        }
      }
    unsigned bw = cfg->bitrate / (ch * 1000) >= 160 ? 60 : cfg->bitrate / (ch * 1000) >= 96 ? 48 : cfg->bitrate / (ch * 1000) >= 48 ? 36 : 20;
    int best = -1;
    for (;;) {
      unsigned step = 4;
      for (unsigned b = 0; b < 6; b++)for (unsigned j = 0; j < ch; j++) {
          int is_lfe = lfe && j == ch - 1;
          cats_ac3__exponents(&c[b][j], is_lfe ? 7 : 73 + 3 * bw, is_lfe ? 1 : step);
          cats_ac3__mask(&c[b][j], ri);
        }
      int lo = 0, hi = 1023;
      while (lo <= hi) {
        int mid = (lo + hi) / 2;
        cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
        if (enhanced) {
          cats_ac3__eheader(&dry, ri, words, acmod, lfe, mid, step);
          cats_ac3__eblocks(&dry, c, ch, acmod, lfe, bw, mid);
        } else {
          cats_ac3__header(&dry, ri, code, acmod, lfe);
          cats_ac3__blocks(&dry, c, ch, acmod, lfe, bw, mid);
        }
        if (!dry.bad) {
          best = mid;
          lo = mid + 1;
        } else hi = mid - 1;
      }
      if (best >= 0 || bw == 0)break;
      bw = bw >= 4 ? bw - 4 : 0;
    }
    if (best < 0) {
      free(data);
      free(c);
      free(kernel);
      return -1;
    }
    memset(data + pos, 0, size);
    cats_ac3__writer w = {data + pos, 0, size * 8 - 18, 0};
    if (enhanced) {
      cats_ac3__eheader(&w, ri, words, acmod, lfe, best, 4);
      nz += cats_ac3__eblocks(&w, c, ch, acmod, lfe, bw, best);
    } else {
      cats_ac3__header(&w, ri, code, acmod, lfe);
      nz += cats_ac3__blocks(&w, c, ch, acmod, lfe, bw, best);
    }
    if (w.bad) {
      free(data);
      free(c);
      free(kernel);
      return -1;
    }
    if (enhanced)cats_ac3__ecrc(data + pos, size);
    else cats_ac3__crcs(data + pos, size);
    pos += size;
  }
  free(c);
  free(kernel);
  *out = data;
  *bytes = pos;
  if (stats) {
    cats_ac3_stats s = {frames, pos, nz, 256, frames * 1536 - len - 256};
    *stats = s;
  }
  return 0;
}
static inline int cats_ac3_encode(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, uint8_t **out, size_t *bytes, cats_ac3_stats *stats)
{
  return cats_ac3__encode(pcm, samples, cfg, 0, out, bytes, stats);
}
static inline int cats_ac3_encode_eac3(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, uint8_t **out, size_t *bytes, cats_ac3_stats *stats)
{
  return cats_ac3__encode(pcm, samples, cfg, 1, out, bytes, stats);
}
static inline unsigned cats_ac3__full(unsigned mode)
{
  static const unsigned ch[8] = {2, 1, 2, 3, 3, 4, 4, 5};
  return ch[mode];
}
static inline unsigned cats_ac3__wave_index(unsigned mode, unsigned lfe, unsigned j)
{
  /* AC-3 bitstream channel order -> ascending WAVE speaker bits. */
  static const unsigned map[8][5] = {{0, 1}, {0}, {0, 1}, {0, 2, 1}, {0, 1, 2}, {0, 2, 1, 3}, {0, 1, 2, 3}, {0, 2, 1, 3, 4}};
  unsigned full = cats_ac3__full(mode);
  if (j == full)return mode == 1 ? 1u : mode == 0 || mode == 2 || mode == 4 || mode == 6 ? 2u : 3u;
  unsigned x = map[mode][j];
  unsigned lfe_at = mode == 1 ? 1u : mode == 0 || mode == 2 || mode == 4 || mode == 6 ? 2u : 3u;
  return x + (lfe && x >= lfe_at);
}
/* v1422: rate-bounded exponent strategy, reuse, and stereo rematrix search.
 * Original search code, MPL-2.0; A/52 AC-3 and Annex E E-AC-3 syntax.
 * Frame exponent strategy table per ATSC A/52:2018.
 * Existing v1387 APIs retain their original bitstreams. */
typedef struct {
  size_t candidates, exponent_sets[4], rematrix_bands, bandwidth_sum, short_blocks, lut_frames;
  double spectral_sse;
} cats_ac3_adaptive_stats;
static const uint8_t cats_ac3__frame_expstr[32][6] = {
  {1, 0, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 3}, {1, 0, 0, 0, 2, 0}, {1, 0, 0, 0, 3, 3},
  {2, 0, 0, 2, 0, 0}, {2, 0, 0, 2, 0, 3}, {2, 0, 0, 3, 2, 0}, {2, 0, 0, 3, 3, 3},
  {2, 0, 1, 0, 0, 0}, {2, 0, 2, 0, 0, 3}, {2, 0, 2, 0, 2, 0}, {2, 0, 2, 0, 3, 3},
  {2, 0, 3, 2, 0, 0}, {2, 0, 3, 2, 0, 3}, {2, 0, 3, 3, 2, 0}, {2, 0, 3, 3, 3, 3},
  {3, 1, 0, 0, 0, 0}, {3, 1, 0, 0, 0, 3}, {3, 2, 0, 0, 2, 0}, {3, 2, 0, 0, 3, 3},
  {3, 2, 0, 2, 0, 0}, {3, 2, 0, 2, 0, 3}, {3, 2, 0, 3, 2, 0}, {3, 2, 0, 3, 3, 3},
  {3, 3, 1, 0, 0, 0}, {3, 3, 2, 0, 0, 3}, {3, 3, 2, 0, 2, 0}, {3, 3, 2, 0, 3, 3},
  {3, 3, 3, 2, 0, 0}, {3, 3, 3, 2, 0, 3}, {3, 3, 3, 3, 2, 0}, {3, 3, 3, 3, 3, 3}
};
static const unsigned cats_ac3__remat[5] = {13, 25, 37, 61, 253};
static inline unsigned cats_ac3__strategy(unsigned step)
{
  return step == 4 ? 3 : step == 2 ? 2 : step;
}
static inline void cats_ac3__advance(cats_ac3__writer *w, size_t n)
{
  if (w->bad || w->bits > w->cap || n > w->cap - w->bits) {
    w->bad = 1;
    return;
  }
  w->bits += n;
}
static inline size_t cats_ac3__mantissa_bits(const cats_ac3__channel *c, unsigned ch)
{
  size_t bits = 0, n1 = 0, n2 = 0, n4 = 0;
  for (unsigned j = 0; j < ch; j++)for (unsigned k = 0; k < c[j].end; k++) {
      unsigned v = c[j].bap[k];
      if (v == 1)n1++;
      else if (v == 2)n2++;
      else if (v == 4)n4++;
      else bits += cats_ac3__bits[v];
    }
  return bits + 5 * ((n1 + 2) / 3) +7 * ((n2 + 2) / 3) +7 * ((n4 + 1) / 2);
}
static inline double cats_ac3__recon(double v, unsigned exp, unsigned bap)
{
  if (!bap)return 0;
  unsigned q = cats_ac3__quant(v, exp, bap);
  if (bap <= 5) {
    static const unsigned lev[6] = {0, 3, 5, 7, 11, 15};
    return ldexp(((double)(2 * q + 1) - lev[bap]) / lev[bap], -(int)exp);
  }
  unsigned n = cats_ac3__bits[bap], half = 1u << (n - 1);
  int a = q >= half ? (int)q - (int)(2 * half) : (int)q;
  return ldexp((double)a, -(int)(exp + n - 1));
}
/* Form an exponent envelope for each span; each reused set is legal for
 * every coefficient in that span, not merely the first block. */
static inline void cats_ac3__prepare(cats_ac3__channel c[6][6], const double src[6][6][256], unsigned ch, unsigned lfe, unsigned ri, unsigned bw, unsigned step, unsigned span, unsigned rem, unsigned flags[6], unsigned nb, const unsigned sw[6][6], const unsigned *widths)
{
  for (unsigned b = 0; b < nb; b++) {
    flags[b] = 0;
    for (unsigned j = 0; j < ch; j++)memcpy(c[b][j].c, src[b][j], sizeof(c[b][j].c));
    if (rem && sw[b][0] == sw[b][1]) {
      for (unsigned s = 0; s < 4; s++) {
        double ll = 0, rr = 0, mm = 0, ss = 0;
        unsigned shared = widths ? (unsigned)cats_ac3__min((int)widths[0], (int)widths[1]) : bw;
        unsigned end = (unsigned)cats_ac3__min((int)cats_ac3__remat[s + 1], (int)(73 + 3 * shared));
        for (unsigned k = cats_ac3__remat[s]; k < end; k++) {
          double a = src[b][0][k], v = src[b][1][k], m = (a + v) * 0.5, d = (a - v) * 0.5;
          ll += a * a;
          rr += v * v;
          mm += m * m;
          ss += d * d;
        }
        if (rem == 2 || (rem == 1 && 2 * fmin(mm, ss) < 0.95 * fmin(ll, rr))) {
          flags[b] |= 1u << (3 - s);
          for (unsigned k = cats_ac3__remat[s]; k < end; k++) {
            double a = src[b][0][k], v = src[b][1][k];
            c[b][0].c[k] = (a + v) * 0.5;
            c[b][1].c[k] = (a - v) * 0.5;
          }
        }
      }
    }
  }
  for (unsigned b = 0; b < nb; b += span)for (unsigned j = 0; j < ch; j++) {
      unsigned end = lfe && j == ch - 1 ? 7 : 73 + 3 * (widths ? widths[j] : bw), st = end == 7 ? 1 : step, stop = (unsigned)cats_ac3__min((int)nb, (int)(b + span));
      cats_ac3__channel envelope;
      memset(&envelope, 0, sizeof(envelope));
      for (unsigned t = b; t < stop; t++)for (unsigned k = 0; k < end; k++)envelope.c[k] = fmax(envelope.c[k], fabs(c[t][j].c[k]));
      cats_ac3__exponents(&envelope, end, st);
      cats_ac3__mask(&envelope, ri);
      for (unsigned t = b; t < stop; t++) {
        c[t][j].end = end;
        c[t][j].step = t == b ? st : 0;
        c[t][j].groups = envelope.groups;
        memcpy(c[t][j].exp, envelope.exp, sizeof(envelope.exp));
        memcpy(c[t][j].mask, envelope.mask, sizeof(envelope.mask));
      }
    }
}
/* v1462: independently optimize exponent strategy and reuse for each
 * channel. Rebuild only that channel's envelope from the selected rematrix
 * coefficients; a zero entry means reuse the preceding exponent set. */
static inline void cats_ac3__exp_plan(cats_ac3__channel c[6][6], unsigned j, unsigned nb, unsigned ri, const unsigned plan[6])
{
  for (unsigned b = 0; b < nb;) {
    unsigned stop = b + 1;
    while (stop < nb && !plan[stop])stop++;
    cats_ac3__channel env;
    memset(&env, 0, sizeof(env));
    unsigned end = c[b][j].end;
    for (unsigned t = b; t < stop; t++)for (unsigned k = 0; k < end; k++)env.c[k] = fmax(env.c[k], fabs(c[t][j].c[k]));
    cats_ac3__exponents(&env, end, plan[b]);
    cats_ac3__mask(&env, ri);
    for (unsigned t = b; t < stop; t++) {
      c[t][j].step = t == b ? plan[b] : 0;
      c[t][j].groups = env.groups;
      memcpy(c[t][j].exp, env.exp, sizeof(env.exp));
      memcpy(c[t][j].mask, env.mask, sizeof(env.mask));
    }
    b = stop;
  }
}
static inline unsigned cats_ac3__lut(cats_ac3__channel c[6][6], unsigned full, unsigned lut[6])
{
  for (unsigned j = 0; j < full; j++) {
    unsigned v;
    for (v = 0; v < 32; v++) {
      unsigned b = 0;
      for (; b < 6; b++)if (cats_ac3__frame_expstr[v][b] != cats_ac3__strategy(c[b][j].step))break;
      if (b == 6)break;
    }
    if (v == 32)return 0;
    lut[j] = v;
  }
  return 1;
}
/* v1465: one contiguous delta allocation segment per full-band channel
 * and audio block. The 5-bit offset is absolute for the first segment.
 * count==0 means no correction; code 0..7 denotes -24..-6,+6..+24 dB.
 * All maps are frame-local. Neither LFE nor coupling uses this encoder path. */
typedef struct {
  uint8_t start, count, code;
} cats_ac3__delta;
/* v1466: retain the original first-segment storage for the mode-4 path.
 * Additional entries are absolute, ordered, nonoverlapping segments. The
 * writer converts their starts to the normative relative offsets. */
typedef struct {
  cats_ac3__delta block[6][6], extra[6][6][7];
} cats_ac3__dba;
static inline cats_ac3__delta cats_ac3__delta_at(const cats_ac3__dba *m, unsigned b, unsigned j, unsigned i)
{
  return i ? m->extra[b][j][i - 1] : m->block[b][j];
}
static inline void cats_ac3__delta_set(cats_ac3__dba *m, unsigned b, unsigned j, unsigned i, cats_ac3__delta a)
{
  if (i)m->extra[b][j][i - 1] = a;
  else m->block[b][j] = a;
}
static inline unsigned cats_ac3__delta_count(const cats_ac3__dba *m, unsigned b, unsigned j)
{
  unsigned n = 0;
  while (n < 8 && cats_ac3__delta_at(m, b, j, n).count)n++;
  return n;
}
static inline int cats_ac3__delta_valid(const cats_ac3__dba *m, unsigned b, unsigned j)
{
  unsigned end = 0, empty = 0;
  for (unsigned i = 0; i < 8; i++) {
    cats_ac3__delta a = cats_ac3__delta_at(m, b, j, i);
    if (!a.count) {
      empty = 1;
      continue;
    }
    if (empty || a.code > 7 || a.count > 15 || a.start < end || a.start - end > 31 || (unsigned)a.start + a.count > 50)return 0;
    end = (unsigned)a.start + a.count;
  }
  return 1;
}
/* Atomic insertion: no overlap, at most eight entries, valid relative
 * offsets. An exactly matching interval may change its delta code. */
static inline int cats_ac3__delta_insert(cats_ac3__dba *m, unsigned b, unsigned j, cats_ac3__delta a)
{
  if (!a.count || a.code > 7 || a.count > 15 || (unsigned)a.start + a.count > 50 || !cats_ac3__delta_valid(m, b, j))return 0;
  unsigned n = cats_ac3__delta_count(m, b, j), i = 0;
  while (i < n && cats_ac3__delta_at(m, b, j, i).start < a.start)i++;
  cats_ac3__delta before[8];
  for (unsigned k = 0; k < 8; k++)before[k] = cats_ac3__delta_at(m, b, j, k);
  if (i < n && before[i].start == a.start && before[i].count == a.count) {
    if (before[i].code == a.code)return 0;
    cats_ac3__delta_set(m, b, j, i, a);
    return 1;
  }
  if (n == 8 || (i && ((unsigned)before[i - 1].start + before[i - 1].count > a.start)) || (i < n && ((unsigned)a.start + a.count > before[i].start)))return 0;
  for (unsigned k = n; k > i; k--)cats_ac3__delta_set(m, b, j, k, before[k - 1]);
  cats_ac3__delta_set(m, b, j, i, a);
  if (cats_ac3__delta_valid(m, b, j))return 1;
  for (unsigned k = 0; k < 8; k++)cats_ac3__delta_set(m, b, j, k, before[k]);
  return 0;
}
static inline int cats_ac3__delta_eq(cats_ac3__delta a, cats_ac3__delta b)
{
  return a.count == b.count && (!a.count || (a.start == b.start && a.code == b.code));
}
static inline int cats_ac3__delta_value(unsigned code)
{
  return (code >= 4 ? (int)code - 3 : (int)code - 4) * 128;
}
static inline void cats_ac3__delta_alloc(cats_ac3__channel *c, int snr, const cats_ac3__ba *ba, cats_ac3__delta seg)
{
  int d = cats_ac3__delta_value(seg.code);
  for (unsigned k = seg.start; k < (unsigned)seg.start + seg.count; k++)c->mask[k] += d;
  if (ba)cats_ac3__allocation_ex(c, snr, ba->floor);
  else cats_ac3__allocation(c, snr);
  for (unsigned k = seg.start; k < (unsigned)seg.start + seg.count; k++)c->mask[k] -= d;
}
/* Apply all segments exactly once, then restore the unmodified mask.
 * Retain the single segment routine for mode 4 and older numeric tests. */
static inline void cats_ac3__delta_alloc_map(cats_ac3__channel *c, int snr, const cats_ac3__ba *ba, const cats_ac3__dba *m, unsigned b, unsigned j)
{
  unsigned n = cats_ac3__delta_count(m, b, j);
  if (n <= 1) {
    cats_ac3__delta_alloc(c, snr, ba, m->block[b][j]);
    return;
  }
  for (unsigned i = 0; i < n; i++) {
    cats_ac3__delta a = cats_ac3__delta_at(m, b, j, i);
    int d = cats_ac3__delta_value(a.code);
    for (unsigned k = a.start; k < (unsigned)a.start + a.count; k++)c->mask[k] += d;
  }
  if (ba)cats_ac3__allocation_ex(c, snr, ba->floor);
  else cats_ac3__allocation(c, snr);
  for (unsigned i = 0; i < n; i++) {
    cats_ac3__delta a = cats_ac3__delta_at(m, b, j, i);
    int d = cats_ac3__delta_value(a.code);
    for (unsigned k = a.start; k < (unsigned)a.start + a.count; k++)c->mask[k] -= d;
  }
}
static inline int cats_ac3__delta_map_eq(const cats_ac3__dba *m, unsigned a, unsigned b, unsigned j)
{
  for (unsigned i = 0; i < 8; i++)if (!cats_ac3__delta_eq(cats_ac3__delta_at(m, a, j, i), cats_ac3__delta_at(m, b, j, i)))return 0;
  return 1;
}
/* If any channel changes, emit NEW/NONE/REUSE for all full-band channels.
 * Otherwise no side information is needed. Block zero never uses REUSE. */
static inline void cats_ac3__write_delta(cats_ac3__writer *w, const cats_ac3__dba *map, unsigned b, unsigned full)
{
  unsigned mode[6] = {0}, fresh = 0;
  if (map)for (unsigned j = 0; j < full; j++) {
      cats_ac3__delta now = map->block[b][j];
      if (!cats_ac3__delta_valid(map, b, j)) {
        w->bad = 1;
        return;
      }
      unsigned same = b && cats_ac3__delta_map_eq(map, b, b - 1, j);
      mode[j] = now.count ? (same ? 0u : 1u) : 2u;
      fresh |= b ? !same : now.count != 0;
    }
  cats_ac3__put(w, 1, fresh);
  if (!fresh)return;
  for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 2, mode[j]);
  for (unsigned j = 0; j < full; j++)if (mode[j] == 1) {
      unsigned n = cats_ac3__delta_count(map, b, j), end = 0;
      cats_ac3__put(w, 3, n - 1);
      for (unsigned i = 0; i < n; i++) {
        cats_ac3__delta a = cats_ac3__delta_at(map, b, j, i);
        cats_ac3__put(w, 5, a.start - end);
        cats_ac3__put(w, 4, a.count);
        cats_ac3__put(w, 3, a.code);
        end = (unsigned)a.start + a.count;
      }
    }
}
static inline void cats_ac3__eheader_ad_v1649(cats_ac3__writer *w, unsigned rate, unsigned words, unsigned acmod, unsigned lfe, int snr, cats_ac3__channel c[6][6], unsigned ch, unsigned nb, unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, const cats_ac3_metadata *m, const cats_ac3__ba *ba, const cats_ac3__dba *map, unsigned dep)
{
  unsigned full = ch - lfe, lut[6] = {0}, use_lut = nb == 6 && cats_ac3__lut(c, full, lut);
  /* A/52 Annex E: dependent stream 0, explicit channel map. */
  if (dep && (m || lfe || acmod != 6)) {
    w->bad = 1;
    return;
  }
  cats_ac3__put(w, 16, 0x0b77);
  cats_ac3__put(w, 5, dep ? 8u : 0u);
  cats_ac3__put(w, 11, words - 1);
  cats_ac3__put(w, 2, rate);
  cats_ac3__put(w, 2, nb == 6 ? 3 : nb - 1);
  cats_ac3__put(w, 3, acmod);
  cats_ac3__put(w, 1, lfe);
  cats_ac3__put(w, 5, 16);
  cats_ac3__put(w, 5, dn);
  cats_ac3__gain_word(w, m ? m->compr[0] : -1);
  if (!acmod) {
    cats_ac3__put(w, 5, dn2);
    cats_ac3__gain_word(w, m ? m->compr[1] : -1);
  }
  if (dep) {
    cats_ac3__put(w, 1, 1);
    cats_ac3__put(w, 16, 0x1a00u);
  }
  cats_ac3__put(w, 1, m && m->mix_present);
  if (m && m->mix_present) {
    if (acmod > 2) {
      cats_ac3__put(w, 2, m->dmixmod);
      if (acmod & 1u) {
        cats_ac3__put(w, 3, m->ltrt_center);
        cats_ac3__put(w, 3, m->loro_center);
      }
      if (acmod & 4u) {
        cats_ac3__put(w, 3, m->ltrt_surround);
        cats_ac3__put(w, 3, m->loro_surround);
      }
    }
    if (lfe) {
      cats_ac3__put(w, 1, m->lfe_mix_present);
      if (m->lfe_mix_present)cats_ac3__put(w, 5, m->lfe_mix_level);
    }
    cats_ac3__put(w, acmod ? 1 : 2, 0); /* program scale factors absent */
    cats_ac3__put(w, 1, 0);
    cats_ac3__put(w, 2, 0); /* external scale, mixdef */
    if (acmod < 2)cats_ac3__put(w, acmod ? 1 : 2, 0); /* pan info absent */
    cats_ac3__put(w, 1, 0); /* per-block mix configuration absent */
  }
  cats_ac3__put(w, 1, m != NULL); /* informational metadata */
  if (m) {
    cats_ac3__put(w, 3, m->bsmod);
    cats_ac3__put(w, 1, m->copyright_bit);
    cats_ac3__put(w, 1, m->original_bit);
    if (acmod == 2) {
      cats_ac3__put(w, 2, m->dsurmod);
      cats_ac3__put(w, 2, 0);
    }
    if (acmod >= 6)cats_ac3__put(w, 2, 0);
    cats_ac3__put(w, acmod ? 1 : 2, 0); /* audio production info absent */
    cats_ac3__put(w, 1, 0); /* sourcefscod */
  }
  if (!dep && nb != 6)cats_ac3__put(w, 1, frame % (6 / nb) == 0);
  cats_ac3__put(w, 1, 0); /* addbsi */
  if (nb == 6) {
    cats_ac3__put(w, 1, !use_lut);
    cats_ac3__put(w, 1, 0);
  }
  cats_ac3__put(w, 2, 0);
  cats_ac3__put(w, 8, (switch_syntax ? 0x70u : 0x30u) | (cats_ac3__has_fg(ba, ch) ? 8u : 0u) | (map ? 4u : 0u));
  if (acmod > 1)cats_ac3__put(w, nb, 0);
  if (use_lut) {
    for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 5, lut[j]);
  } else for (unsigned b = 0; b < nb; b++)for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 2, cats_ac3__strategy(c[b][j].step));
  if (lfe)for (unsigned b = 0; b < nb; b++)cats_ac3__put(w, 1, c[b][full].step != 0);
  if (!dep) {
    if (nb == 6) {
      for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 5, 31);
    } else cats_ac3__put(w, 1, 0);
  }
  cats_ac3__put(w, 10, (unsigned)snr);
  if (nb > 1)cats_ac3__put(w, 1, 0);
}
static inline void cats_ac3__eheader_ad(cats_ac3__writer *w, unsigned rate, unsigned words, unsigned acmod, unsigned lfe, int snr, cats_ac3__channel c[6][6], unsigned ch, unsigned nb, unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, const cats_ac3_metadata *m, const cats_ac3__ba *ba, const cats_ac3__dba *map)
{
  cats_ac3__eheader_ad_v1649(w, rate, words, acmod, lfe, snr, c, ch, nb, switch_syntax, frame, dn, dn2, m, ba, map, 0);
}
static inline size_t cats_ac3__write_ad_delta_plan(cats_ac3__writer *w, cats_ac3__channel c[6][6], unsigned ch, unsigned acmod, unsigned lfe, unsigned ri, unsigned code, unsigned words, unsigned bw, int snr, unsigned enhanced, const unsigned flags[6], unsigned nb, const unsigned sw[6][6], unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, const int *snrs, const cats_ac3_metadata *m, const cats_ac3__ba *ba, const cats_ac3__dba *map, const cats_ac3__ba *plan, const int (*block_snrs)[6])
{
  unsigned full = ch - lfe;
  size_t nz = 0;
  (void)bw;
  if (block_snrs) {
    if (enhanced) {
      w->bad = 1;
      return 0;
    }
    for (unsigned b = 0; b < nb; b++)for (unsigned j = 0; j < ch; j++)if (block_snrs[b][j]<0||block_snrs[b][j]>1023||(block_snrs[b][j]>>4) != (block_snrs[b][0] >> 4)) {
          w->bad = 1;
          return 0;
        }
  }
  if (map)for (unsigned b = 0; b < nb; b++)for (unsigned j = 0; j < full; j++)if (!cats_ac3__delta_valid(map, b, j)) {
          w->bad = 1;
          return 0;
        }
  /* A frame-level E-AC-3 flag enables block-local fast gain updates. */
  cats_ac3__ba header_ba;
  const cats_ac3__ba *hb = ba;
  if (plan) {
    header_ba = plan[0];
    for (unsigned b = 0; b < nb; b++)if (cats_ac3__has_fg(&plan[b], ch))header_ba.fg[0] = 0;
    hb = &header_ba;
  }
  if (enhanced)cats_ac3__eheader_ad_v1649(w, ri, words, acmod, lfe, snr, c, ch, nb, switch_syntax, frame, dn, dn2, m, hb, map, enhanced > 1);
  else cats_ac3__header_layout(w, ri, code, acmod, lfe, dn, dn2, m);
  for (unsigned b = 0; b < nb; b++) {
    const cats_ac3__ba *cur = plan ? &plan[b] : ba;
    const int *offsets = block_snrs ? block_snrs[b] : snrs;
    unsigned newba = b == 0, newfg = b == 0;
    if (plan && b) {
      const cats_ac3__ba *prev = &plan[b - 1];
      newba = cur->sd != prev->sd || cur->fd != prev->fd || cur->sg != prev->sg || cur->db != prev->db || cur->floor != prev->floor;
      for (unsigned j = 0; j < ch; j++)newfg |= cur->fg[j] != prev->fg[j];
    }
    if (block_snrs && b)for (unsigned j = 0; j < ch; j++)newfg |= offsets[j] != block_snrs[b - 1][j];
    if (!enhanced || switch_syntax)for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 1, sw[b][j]);
    cats_ac3__put(w, full, 0);
    cats_ac3__gain_word(w, m ? m->dynrng[0][b] : -1);
    if (!acmod)cats_ac3__gain_word(w, m ? m->dynrng[1][b] : -1);
    if (enhanced)cats_ac3__put(w, 1, 0);
    else {
      cats_ac3__put(w, 1, b == 0);
      if (!b)cats_ac3__put(w, 1, 0);
    }
    if (acmod == 2) {
      unsigned fresh = !b || flags[b] != flags[b - 1];
      if (!enhanced || b)cats_ac3__put(w, 1, fresh);
      if (fresh)cats_ac3__put(w, 4, flags[b]);
    }
    if (!enhanced) {
      for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 2, cats_ac3__strategy(c[b][j].step));
      if (lfe)cats_ac3__put(w, 1, c[b][full].step != 0);
    }
    for (unsigned j = 0; j < full; j++)if (c[b][j].step)cats_ac3__put(w, 6, (c[b][j].end - 73u) / 3u);
    for (unsigned j = 0; j < ch; j++)if (c[b][j].step)cats_ac3__write_exps(w, &c[b][j], j >= full);
    cats_ac3__put(w, 1, newba);
    if (newba) {
      cats_ac3__put(w, 2, cur ? cur->sd : 2);
      cats_ac3__put(w, 2, cur ? cur->fd : 1);
      cats_ac3__put(w, 2, cur ? cur->sg : 1);
      cats_ac3__put(w, 2, cur ? cur->db : 3);
      cats_ac3__put(w, 3, cur ? cur->floor : 7);
    }
    if (enhanced) {
      if (cats_ac3__has_fg(hb, ch)) {
        cats_ac3__put(w, 1, newfg);
        if (newfg)for (unsigned j = 0; j < ch; j++)cats_ac3__put(w, 3, cur->fg[j]);
      }
      if (enhanced == 1)cats_ac3__put(w, 1, 0);
    } else {
      cats_ac3__put(w, 1, newfg);
      if (newfg) {
        cats_ac3__put(w, 6, (unsigned)(offsets ? offsets[0] : snr) >> 4);
        for (unsigned j = 0; j < ch; j++) {
          cats_ac3__put(w, 4, (unsigned)(offsets ? offsets[j] : snr) & 15u);
          cats_ac3__put(w, 3, cur ? cur->fg[j] : 4);
        }
      }
    }
    if (!enhanced || map)cats_ac3__write_delta(w, map, b, full);
    if (!enhanced)cats_ac3__put(w, 1, 0); /* no skip field */
    for (unsigned j = 0; j < ch; j++) {
      if (plan)cats_ac3__mask_ex(&c[b][j], ri, cur, j);
      if (map && j < full)cats_ac3__delta_alloc_map(&c[b][j], offsets ? offsets[j] : snr, cur, map, b, j);
      else if (cur)cats_ac3__allocation_ex(&c[b][j], offsets ? offsets[j] : snr, cur->floor);
      else cats_ac3__allocation(&c[b][j], offsets ? offsets[j] : snr);
    }
    if (w->p)nz += cats_ac3__mantissas(w, c[b], ch);
    else cats_ac3__advance(w, cats_ac3__mantissa_bits(c[b], ch));
  }
  return nz;
}
static inline size_t cats_ac3__write_ad_delta(cats_ac3__writer *w, cats_ac3__channel c[6][6], unsigned ch, unsigned acmod, unsigned lfe, unsigned ri, unsigned code, unsigned words, unsigned bw, int snr, unsigned enhanced, const unsigned flags[6], unsigned nb, const unsigned sw[6][6], unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, const int *snrs, const cats_ac3_metadata *m, const cats_ac3__ba *ba, const cats_ac3__dba *map)
{
  return cats_ac3__write_ad_delta_plan(w, c, ch, acmod, lfe, ri, code, words, bw, snr, enhanced, flags, nb, sw, switch_syntax, frame, dn, dn2, snrs, m, ba, map, NULL, NULL);
}
static inline size_t cats_ac3__write_ad_ex(cats_ac3__writer *w, cats_ac3__channel c[6][6], unsigned ch, unsigned acmod, unsigned lfe, unsigned ri, unsigned code, unsigned words, unsigned bw, int snr, unsigned enhanced, const unsigned flags[6], unsigned nb, const unsigned sw[6][6], unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, const int *snrs, const cats_ac3_metadata *m, const cats_ac3__ba *ba)
{
  return cats_ac3__write_ad_delta(w, c, ch, acmod, lfe, ri, code, words, bw, snr, enhanced, flags, nb, sw, switch_syntax, frame, dn, dn2, snrs, m, ba, NULL);
}
static inline size_t cats_ac3__write_ad(cats_ac3__writer *w, cats_ac3__channel c[6][6], unsigned ch, unsigned acmod, unsigned lfe, unsigned ri, unsigned code, unsigned words, unsigned bw, int snr, unsigned enhanced, const unsigned flags[6], unsigned nb, const unsigned sw[6][6], unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, const int *snrs, const cats_ac3_metadata *m)
{
  return cats_ac3__write_ad_ex(w, c, ch, acmod, lfe, ri, code, words, bw, snr, enhanced, flags, nb, sw, switch_syntax, frame, dn, dn2, snrs, m, NULL);
}
static inline double cats_ac3__ad_error(cats_ac3__channel c[6][6], unsigned ch, const unsigned flags[6], unsigned nb, const unsigned sw[6][6])
{
  double error = 0;
  for (unsigned b = 0; b < nb; b++)for (unsigned j = 0; j < ch; j++)for (unsigned k = 0; k < 256; k++) {
        double x = c[b][j].c[k], d = x - (k < c[b][j].end ? cats_ac3__recon(x, c[b][j].exp[k], c[b][j].bap[k]) : 0), w = 1;
        if (j < 2 && ch >= 2 && k < c[b][0].end && k < c[b][1].end)for (unsigned s = 0; s < 4; s++)if (k >= cats_ac3__remat[s] && k < cats_ac3__remat[s + 1] && (flags[b] & (1u << (3 - s))))w = 2;
        error += w * d * d * (sw[b][j] ? 0.5 : 1.0);
      }
  return error;
}
/* v1461: shared single-syncframe encoder and bounded-memory stream API.
 * Existing batch adaptive API retains its legacy layouts/bitstreams.
 * New layout API uses ascending WAVE speaker order (L/R/C/LFE/...);
 * dual mono uses programme 1, programme 2, then optional LFE.
 * PCM scalar counts are interleaved int16. One encoder owns its workspace. */
typedef struct cats_ac3_encoder {
  cats_ac3_config cfg;
  cats_ac3_layout layout;
  cats_ac3_metadata metadata;
  unsigned have_metadata;
  unsigned enhanced, effort, nb, transient, ri, bi, map[6], finished;
  size_t frame_samples, max_packet, input_samples, fine_snr_frames, bandwidth_frames;
  uint64_t clock;
  /* Source overlap in exact PCM16 units, also retaining fractions from
   * normalized high-precision PCM. Legacy integer values are exact doubles. */
  double history[256 * 6];
  cats_ac3__channel (*c)[6], (*bestc)[6];
  double (*src)[6][256], (*kernel)[512], (*short_kernel)[128];
  double win[512];
  cats_ac3_stats stats;
  cats_ac3_adaptive_stats detail;
} cats_ac3_encoder;
static inline void cats_ac3_encoder_destroy(cats_ac3_encoder *s)
{
  if (s) {
    free(s->c);
    free(s->bestc);
    free(s->src);
    free(s->kernel);
    free(s->short_kernel);
    free(s);
  }
}
static inline int cats_ac3_encoder_create(cats_ac3_encoder **out, const cats_ac3_config *cfg, const cats_ac3_layout *layout, unsigned enhanced, unsigned effort, unsigned nb, unsigned transient)
{
  static const unsigned rates[3] = {48000, 44100, 32000}, br[19] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640};
  static const unsigned modes[7] = {0, 1, 2, 3, 5, 7, 7};
  if (!out || !cfg || cfg->channels < 1 || cfg->channels > 6 || enhanced > 1 || effort > 1 || transient > 2 || (nb != 1 && nb != 2 && nb != 3 && nb != 6) || (!enhanced && nb != 6))return -1;
  cats_ac3_layout l = {modes[cfg->channels], cfg->channels == 6, 31, 31, 0};
  if (layout)l = *layout;
  if (l.acmod > 7 || l.lfe > 1 || l.dialnorm > 31 || l.dialnorm2 > 31 || l.optimize_channels > 6 || cats_ac3__full(l.acmod) + l.lfe != cfg->channels)return -1;
  if (!l.dialnorm)l.dialnorm = 31;
  if (!l.dialnorm2)l.dialnorm2 = 31;
  /* AC-3 bsid 9/10 (half/quarter-rate extensions); bitrate is actual bps,
   * not the nominal frmsizecod bitrate. Keep E-AC-3 on full rates until
   * reduced-rate bit allocation is independently validated. */
  unsigned ri = 3, shift = 0, bi = 0;
  for (unsigned sh = 0; sh <= (enhanced ? 0u : 2u) && ri == 3; sh++)for (unsigned r = 0; r < 3; r++)if ((rates[r]>>sh) == cfg->sample_rate) {
        ri = r;
        shift = sh;
        break;
      }
  while (bi < 19 && (br[bi] * 1000u >> shift) != cfg->bitrate)bi++;
  if (ri == 3 || (!enhanced && bi == 19) || (enhanced && (cfg->bitrate < 32000 || cfg->bitrate > 6144000 || cfg->bitrate % 1000 || ((uint64_t)cfg->bitrate * 16 * nb + cfg->sample_rate - 1) / cfg->sample_rate > 2048)))return -1;
  cats_ac3_encoder *s = (cats_ac3_encoder*)calloc(1, sizeof(*s));
  if (!s)return -1;
  s->cfg = *cfg;
  s->layout = l;
  s->enhanced = enhanced;
  s->effort = effort;
  s->nb = nb;
  s->transient = transient;
  s->ri = ri | (shift << 2);
  s->bi = bi;
  s->frame_samples = 256u * nb;
  s->max_packet = (size_t)(2 * (((uint64_t)cfg->bitrate * 16 * nb + cfg->sample_rate - 1) / cfg->sample_rate));
  s->stats.priming_samples = 256;
  for (unsigned j = 0; j < cfg->channels; j++)s->map[j] = cats_ac3__wave_index(l.acmod, l.lfe, j);
  s->c = (cats_ac3__channel (*)[6])calloc(6, sizeof(*s->c));
  s->bestc = (cats_ac3__channel (*)[6])calloc(6, sizeof(*s->bestc));
  s->src = (double (*)[6][256])malloc(6 * sizeof(*s->src));
  s->kernel = (double (*)[512])malloc(256 * sizeof(*s->kernel));
  s->short_kernel = (double (*)[128])malloc(128 * sizeof(*s->short_kernel));
  if (!s->c || !s->bestc || !s->src || !s->kernel || !s->short_kernel) {
    cats_ac3_encoder_destroy(s);
    return -1;
  }
  cats_ac3__window(s->win);
  for (unsigned k = 0; k < 128; k++)for (unsigned i = 0; i < 128; i++)s->short_kernel[k][i] = cos(3.14159265358979323846 / 128 * (128.5 + i) * (k + 0.5)) / 128;
  for (unsigned k = 0; k < 256; k++)for (unsigned n = 0; n < 512; n++)s->kernel[k][n] = -s->win[n] * cos(3.14159265358979323846 / 256 * (n + 128.5) * (k + 0.5)) / 256;
  *out = s;
  return 0;
}
/* Configure metadata before a push or finish. NULL restores old syntax.
 * AC-3 legacy and E-AC-3 extended downmix fields use different codebooks.
 * Unused program/block fields must be absent. */
static inline int cats_ac3_encoder_set_metadata(cats_ac3_encoder *s, const cats_ac3_metadata *m)
{
  if (!s || s->finished)return -1;
  if (!m) {
    s->have_metadata = 0;
    return 0;
  }
  if (m->bsmod > 7 || m->copyright_bit > 1 || m->original_bit > 1 || m->cmixlev > 2 || m->surmixlev > 2 || m->dsurmod > 2 ||
      (s->enhanced && (m->cmixlev || m->surmixlev)) ||
      (m->cmixlev && (!(s->layout.acmod & 1u) || s->layout.acmod == 1)) ||
      (m->surmixlev && !(s->layout.acmod & 4u)) || (m->dsurmod && s->layout.acmod != 2))return -1;
  unsigned mode = s->layout.acmod, center = (mode > 2 && (mode & 1u)), surround = (mode & 4u) != 0;
  if (m->mix_present > 1 || m->lfe_mix_present > 1 || m->dmixmod > 2 || m->lfe_mix_level > 31 ||
      m->ltrt_center > 7 || m->loro_center > 7 || m->ltrt_surround > 7 || m->loro_surround > 7)return -1;
  if (!m->mix_present) {
    if (m->dmixmod || m->ltrt_center || m->loro_center || m->ltrt_surround || m->loro_surround || m->lfe_mix_present || m->lfe_mix_level)return -1;
  } else if (!s->enhanced || (mode <= 2 && m->dmixmod) ||
             (center ? (m->ltrt_center < 3 || m->loro_center < 3):(m->ltrt_center || m->loro_center)) ||
             (surround ? (m->ltrt_surround < 3 || m->loro_surround < 3):(m->ltrt_surround || m->loro_surround)) ||
             (m->lfe_mix_present && !s->layout.lfe) || (!m->lfe_mix_present && m->lfe_mix_level))return -1;
  for (unsigned j = 0; j < 2; j++) {
    int unused = j && s->layout.acmod != 0;
    if (m->compr[j] < -1 || m->compr[j] > 255 || (unused && m->compr[j] != -1))return -1;
    for (unsigned b = 0; b < 6; b++)if (m->dynrng[j][b] < -1||m->dynrng[j][b]>255||((unused||b>=s->nb) && m->dynrng[j][b] != -1))return -1;
  }
  s->metadata = *m;
  s->have_metadata = 1;
  return 0;
}
/* Common coarse SNR, independent 4-bit fine offsets (AC-3 only). */
static inline unsigned cats_ac3__fine_search_delta(cats_ac3__channel bestc[6][6], unsigned ch, unsigned acmod, unsigned lfe, unsigned ri, unsigned code, unsigned words, unsigned bestbw, int bestsnr, unsigned enhanced, const unsigned bestflags[6], unsigned nb, const unsigned sw[6][6], unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, size_t size, cats_ac3_adaptive_stats *d, double *besterr, size_t *bestbits, int selected[6], const cats_ac3_metadata *m, const cats_ac3__ba *ba, const cats_ac3__dba *map)
{
  unsigned refined = 0;
  int first = cats_ac3__max(0, (bestsnr >> 4) -1), last = cats_ac3__min(63, (bestsnr >> 4) +1);
  for (int coarse = first; coarse <= last; coarse++)for (unsigned order = 0; order < 2; order++) {
      int offsets[6];
      for (unsigned j = 0; j < ch; j++)offsets[j] = coarse * 16;
      cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
      cats_ac3__write_ad_delta(&dry, bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, dn, dn2, offsets, m, ba, map);
      d->candidates++;
      if (dry.bad)continue;
      double err = cats_ac3__ad_error(bestc, ch, bestflags, nb, (const unsigned (*)[6])sw);
      size_t bits = dry.bits;
      for (unsigned pass = 0; pass < 2; pass++)for (unsigned q = 0; q < ch; q++) {
          unsigned j = order ? ch - 1 - q : q;
          int chosen = offsets[j];
          double localerr = err;
          size_t localbits = bits;
          for (int fine = 0; fine < 16; fine++) {
            offsets[j] = 16 * coarse + fine;
            cats_ac3__writer trial = {NULL, 0, size * 8 - 18, 0};
            cats_ac3__write_ad_delta(&trial, bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, dn, dn2, offsets, m, ba, map);
            d->candidates++;
            if (!trial.bad) {
              double v = cats_ac3__ad_error(bestc, ch, bestflags, nb, (const unsigned (*)[6])sw);
              if (v < localerr || (v == localerr && trial.bits < localbits)) {
                localerr = v;
                localbits = trial.bits;
                chosen = offsets[j];
              }
            }
          }
          offsets[j] = chosen;
          err = localerr;
          bits = localbits;
        }
      if (err < *besterr || (err == *besterr && bits < *bestbits)) {
        *besterr = err;
        *bestbits = bits;
        memcpy(selected, offsets, ch * sizeof(int));
        refined = 1;
      }
    }
  return refined;
}
static inline unsigned cats_ac3__fine_search(cats_ac3__channel bestc[6][6], unsigned ch, unsigned acmod, unsigned lfe, unsigned ri, unsigned code, unsigned words, unsigned bestbw, int bestsnr, unsigned enhanced, const unsigned bestflags[6], unsigned nb, const unsigned sw[6][6], unsigned switch_syntax, size_t frame, unsigned dn, unsigned dn2, size_t size, cats_ac3_adaptive_stats *d, double *besterr, size_t *bestbits, int selected[6], const cats_ac3_metadata *m, const cats_ac3__ba *ba)
{
  return cats_ac3__fine_search_delta(bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, sw, switch_syntax, frame, dn, dn2, size, d, besterr, bestbits, selected, m, ba, NULL);
}
/* Internal one-frame transaction. len is per-channel valid input; zero pads
 * the rest. Scratch arrays may change on failure, logical state does not. */
static inline int cats_ac3__adaptive_frame_input_v1767(cats_ac3_encoder *s, const int16_t *pcm, const double *prec, size_t len, uint8_t *data, size_t capacity, size_t *bytes)
{
  const cats_ac3_config *cfg = &s->cfg;
  const cats_ac3_metadata *m = s->have_metadata ? &s->metadata : NULL;
  unsigned ch = cfg->channels, acmod = s->layout.acmod, lfe = s->layout.lfe, ri = s->ri, bi = s->bi, nb = s->nb, enhanced = s->enhanced, effort = s->effort, transient = s->transient;
  size_t frame_samples = s->frame_samples, frame = s->stats.frames, nz = 0;
  if (len > frame_samples || (len && !pcm && !prec) || s->input_samples > SIZE_MAX - len || frame >= SIZE_MAX / 65536u)return -1;
  if (prec)for (size_t i = 0; i < len * ch; i++)if (!(prec[i] >= -1.0 && prec[i] <= 1.0))return -1;
  uint64_t clock = s->clock + (uint64_t)cfg->bitrate * 16 * nb;
  unsigned words = (unsigned)(clock / cfg->sample_rate);
  clock %= cfg->sample_rate;
  size_t size = 2u * words;
  if (size < 8 || size > capacity || size > 4096)return -1;
  unsigned code = 2 * bi + ((ri & 3u) == 1 && words > (uint64_t)cfg->bitrate * 16 * nb / cfg->sample_rate);
  cats_ac3__channel (*c)[6] = s->c, (*bestc)[6] = s->bestc;
  double (*src)[6][256] = s->src, (*kernel)[512] = s->kernel, (*short_kernel)[128] = s->short_kernel,*win = s->win;
  cats_ac3_adaptive_stats d;
  memset(&d, 0, sizeof(d));
  unsigned sw[6][6] = {{0}}, switch_syntax = 0;
  for (unsigned b = 0; b < nb; b++) {
    double block[6][512];
    size_t base = b * 256u;
    unsigned any_short = 0;
    for (unsigned j = 0; j < ch; j++) {
      double *x = block[j];
      for (unsigned n = 0; n < 512; n++) {
        size_t t = base + n;
        x[n] = t < 256 ? s->history[t * ch + s->map[j]] / 32768.0 : t - 256 < len?(prec?prec[(t-256)*ch+s->map[j]] : pcm[(t - 256) * ch + s->map[j]] / 32768.0) : 0;
      }
      if (transient && !(lfe && j == ch - 1)) {
        double power[8] = {0}, peak = 0, mean = 0;
        for (unsigned n = 0; n < 512; n++)power[n / 64] += x[n] * x[n];
        for (unsigned q = 0; q < 8; q++) {
          peak = fmax(peak, power[q]);
          mean += power[q];
        }
        sw[b][j] = transient == 2 || (peak > 0.08 && peak * 4 > mean * 2.1);
        any_short |= sw[b][j];
      }
    }
    /* AC-3/E-AC-3 interoperability: keep full-band transforms synchronous within
     * a block. LFE always uses the long transform. A transient in any full
     * channel therefore keeps short-window protection in that channel. */
    if (transient == 1)for (unsigned j = 0; j < ch - lfe; j++)sw[b][j] = any_short;
    switch_syntax |= any_short;
    for (unsigned j = 0; j < ch; j++) {
      double *x = block[j];
      if (sw[b][j]) {
        for (unsigned k = 0; k < 128; k++) {
          double a = 0, v = 0;
          for (unsigned i = 0; i < 128; i++) {
            a += (x[i] * win[i] - x[255 - i] * win[255 - i]) * short_kernel[k][127 - i];
            v -= (x[256 + i] * win[255 - i] + x[511 - i] * win[i]) * short_kernel[k][i];
          }
          src[b][j][2 * k] = a;
          src[b][j][2 * k + 1] = v;
        }
      } else for (unsigned k = 0; k < 256; k++) {
          double sum = 0;
          for (unsigned n = 0; n < 512; n++)sum += x[n] * kernel[k][n];
          src[b][j][k] = sum;
        }
    }
  }
  unsigned original = cfg->bitrate / (ch * 1000) >= 160 ? 60 : cfg->bitrate / (ch * 1000) >= 96 ? 48 : cfg->bitrate / (ch * 1000) >= 48 ? 36 : 20;
  unsigned bws[61] = {0}, bestbw = 0, bestflags[6] = {0}, beststep = 4, bestspan = 1, bestrem = 0;
  int bestsnr = -1;
  double besterr = 0;
  size_t bestbits = 0;
  for (unsigned v = original;; v = v >= 4 ? v - 4 : 0) {
    bws[v] = 1;
    if (!v)break;
  }
  bws[60] = bws[48] = bws[36] = bws[20] = bws[8] = bws[0] = 2;
  /* Search all legacy bandwidths, and enhanced strategies at a representative
   * bandwidth grid. This guarantees inclusion of the legacy budget candidate. */
  for (unsigned bw = 0; bw <= 60; bw++)if (bws[bw]) {
      unsigned flags[6] = {0};
      for (unsigned step = 4; step; step /= 2)for (unsigned si = 0; si < 4; si++) {
          static const unsigned spans[4] = {1, 2, 3, 6};
          unsigned span = spans[si];
          if (bws[bw] == 1 && (step != 4 || span != 1))continue;
          if (span > nb && si && spans[si - 1] >= nb)continue;
          if (!effort && (step == 1 || span == 3))continue;
          for (unsigned rem = 0; rem <= (acmod == 2 ? (effort ? 2u : 1u) : 0u); rem++) {
            if (bws[bw] == 1 && rem)continue;
            cats_ac3__prepare(c, (const double (*)[6][256])src, ch, lfe, ri, bw, step, span, rem, flags, nb, (const unsigned (*)[6])sw, NULL);
            d.candidates++;
            int lo = 0, hi = 1023, snr = -1;
            size_t bits = 0;
            while (lo <= hi) {
              int mid = (lo + hi) / 2;
              cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
              cats_ac3__write_ad(&dry, c, ch, acmod, lfe, ri, code, words, bw, mid, enhanced, flags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, NULL, m);
              if (!dry.bad) {
                snr = mid;
                bits = dry.bits;
                lo = mid + 1;
              } else hi = mid - 1;
            }
            if (snr < 0)continue;
            for (unsigned b = 0; b < nb; b++)for (unsigned j = 0; j < ch; j++)cats_ac3__allocation(&c[b][j], snr);
            double error = cats_ac3__ad_error(c, ch, flags, nb, (const unsigned (*)[6])sw);
            if (bestsnr < 0 || error < besterr || (error == besterr && bits < bestbits)) {
              besterr = error;
              bestbits = bits;
              bestsnr = snr;
              bestbw = bw;
              beststep = step;
              bestspan = span;
              bestrem = rem;
              memcpy(bestflags, flags, sizeof(flags));
              memcpy(bestc, c, 6 * sizeof(*c));
            }
          }
        }
    }
  if (bestsnr < 0)return -1;
  /* Standard channel-specific chbwcod optimization. The legacy exponent
   * strategy and rematrix choice stay available. All channels, including
   * LFE, participate in exact common-SNR rate and error trials. */
  unsigned widths[6] = {0}, changed_bw = 0;
  for (unsigned j = 0; j < ch; j++)widths[j] = bestbw;
  if (s->layout.optimize_channels && ch - lfe > 1) {
    unsigned full = ch - lfe;
    for (unsigned pass = 0; pass < (effort ? 2u : 1u); pass++)for (unsigned q = 0; q < full; q++) {
        unsigned j = pass ? full - 1 - q : q, old = widths[j], chosen = old;
        unsigned options[8] = {0, 8, 20, 36, 48, 60, old >= 4 ? old - 4 : 0, old <= 56 ? old + 4 : 60};
        for (unsigned k = 0; k < 8; k++) {
          unsigned v = options[k], duplicate = v == old;
          for (unsigned z = 0; z < k; z++)duplicate |= options[z] == v;
          if (duplicate)continue;
          widths[j] = v;
          unsigned flags[6] = {0};
          cats_ac3__prepare(c, (const double (*)[6][256])src, ch, lfe, ri, bestbw, beststep, bestspan, bestrem, flags, nb, (const unsigned (*)[6])sw, widths);
          d.candidates++;
          int lo = 0, hi = 1023, snr = -1;
          size_t bits = 0;
          while (lo <= hi) {
            int mid = (lo + hi) / 2;
            cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
            cats_ac3__write_ad(&dry, c, ch, acmod, lfe, ri, code, words, bestbw, mid, enhanced, flags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, NULL, m);
            if (!dry.bad) {
              snr = mid;
              bits = dry.bits;
              lo = mid + 1;
            } else hi = mid - 1;
          }
          if (snr < 0)continue;
          for (unsigned b = 0; b < nb; b++)for (unsigned k2 = 0; k2 < ch; k2++)cats_ac3__allocation(&c[b][k2], snr);
          double error = cats_ac3__ad_error(c, ch, flags, nb, (const unsigned (*)[6])sw);
          if (error < besterr || (error == besterr && bits < bestbits)) {
            besterr = error;
            bestbits = bits;
            bestsnr = snr;
            chosen = v;
            memcpy(bestflags, flags, sizeof(flags));
            memcpy(bestc, c, 6 * sizeof(*c));
          }
        }
        widths[j] = chosen;
      }
    for (unsigned j = 0; j < full; j++)changed_bw |= widths[j] != bestbw;
    bestbw = 0;
    for (unsigned j = 0; j < full; j++)if (widths[j] > bestbw)bestbw = widths[j];
  }
  double old_error = besterr;
  size_t old_bits = bestbits;
  int old_snr = bestsnr, old_selected[6] = {0};
  unsigned old_refined = 0, old_plan[6][6] = {{0}};
  if (s->layout.optimize_channels >= 2 && !enhanced && ch > 1) {
    for (unsigned j = 0; j < ch; j++)for (unsigned b = 0; b < nb; b++)old_plan[j][b] = bestc[b][j].step;
    old_refined = cats_ac3__fine_search(bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, size, &d, &old_error, &old_bits, old_selected, m, NULL);
  }
  /* Per-channel exponent strategy/reuse coordinate descent. Always retain
   * the old bandwidth/rematrix candidate. Each trial measures the complete
   * syncframe (including LUT-vs-explicit E-AC-3 signaling and grouped codes).
   * A channel's coefficient values and bandwidth are unchanged here. */
  if (s->layout.optimize_channels >= 2) {
    static const unsigned spans[4] = {1, 2, 3, 6};
    for (unsigned pass = 0; pass < (effort ? 2u : 1u); pass++)for (unsigned q = 0; q < ch; q++) {
        unsigned j = pass ? ch - 1 - q : q, is_lfe = lfe && j == ch - 1;
        /* Uniform plans followed by local single-block split/merge/step edits. */
        for (unsigned trial = 0; trial < 12 + 4 * nb; trial++) {
          unsigned plan[6] = {0}, duplicate = 1;
          if (trial < 12) {
            unsigned step = 1u << (trial / 4), span = spans[trial % 4];
            if (is_lfe && step != 1)continue;
            for (unsigned b = 0; b < nb; b += span)plan[b] = step;
          } else {
            unsigned b = (trial - 12) / 4, code2 = (trial - 12) % 4, step = code2 ? 1u << (code2 - 1) : 0;
            if ((!b && !step) || (is_lfe && step > 1))continue;
            for (unsigned t = 0; t < nb; t++)plan[t] = bestc[t][j].step;
            plan[b] = step;
          }
          for (unsigned b = 0; b < nb; b++)if (plan[b] != bestc[b][j].step)duplicate = 0;
          if (duplicate)continue;
          memcpy(c, bestc, 6 * sizeof(*c));
          cats_ac3__exp_plan(c, j, nb, ri, plan);
          d.candidates++;
          int lo = 0, hi = 1023, snr = -1;
          size_t bits = 0;
          while (lo <= hi) {
            int mid = (lo + hi) / 2;
            cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
            cats_ac3__write_ad(&dry, c, ch, acmod, lfe, ri, code, words, bestbw, mid, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, NULL, m);
            if (!dry.bad) {
              snr = mid;
              bits = dry.bits;
              lo = mid + 1;
            } else hi = mid - 1;
          }
          if (snr < 0)continue;
          for (unsigned b = 0; b < nb; b++)for (unsigned k = 0; k < ch; k++)cats_ac3__allocation(&c[b][k], snr);
          double err = cats_ac3__ad_error(c, ch, bestflags, nb, (const unsigned (*)[6])sw);
          if (err < besterr || (err == besterr && bits < bestbits)) {
            besterr = err;
            bestbits = bits;
            bestsnr = snr;
            memcpy(bestc, c, 6 * sizeof(*c));
          }
        }
      }
  }
  int selected[6] = {0};
  unsigned refined = 0;
  if (s->layout.optimize_channels && !enhanced && ch > 1) {
    refined = cats_ac3__fine_search(bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, size, &d, &besterr, &bestbits, selected, m, NULL);
    /* Preserve the entire old mode-1 candidate, including its fine SNR
     * optimization, if the new exponent plan is not an improvement. */
    if (s->layout.optimize_channels >= 2 && (old_error < besterr || (old_error == besterr && old_bits <= bestbits))) {
      for (unsigned j = 0; j < ch; j++)cats_ac3__exp_plan(bestc, j, nb, ri, old_plan[j]);
      bestsnr = old_snr;
      besterr = old_error;
      bestbits = old_bits;
      refined = old_refined;
      memcpy(selected, old_selected, sizeof(selected));
    }
  }
  /* v1464: coordinate search over signaled allocation parameters. The
   * complete mode-2 result (including fine SNR offsets) remains eligible.
   * Exponents and transforms are reused; every trial counts exact syntax
   * and grouped mantissas. Only the selected candidate is written. */
  cats_ac3__ba chosen_ba = {2, 1, 1, 3, 7, {4, 4, 4, 4, 4, 4}};
  unsigned use_ba = 0;
  if (s->layout.optimize_channels >= 3) {
    for (unsigned pass = 0; pass < (effort ? 2u : 1u); pass++)for (unsigned field = 0; field < 5 + ch; field++) {
        cats_ac3__ba origin = chosen_ba;
        unsigned limit = field < 4 ? 4 : 8;
        for (unsigned v = 0; v < limit; v++) {
          cats_ac3__ba trial = origin;
          unsigned *codep = field == 0 ? &trial.sd : field == 1 ? &trial.fd : field == 2 ? &trial.sg : field == 3 ? &trial.db : field == 4 ? &trial.floor : &trial.fg[field - 5];
          if (*codep == v)continue;
          *codep = v;
          memcpy(c, bestc, 6 * sizeof(*c));
          for (unsigned b = 0; b < nb; b++)for (unsigned j = 0; j < ch; j++)cats_ac3__mask_ex(&c[b][j], ri, &trial, j);
          int lo = 0, hi = 1023, snr = -1;
          size_t bits = 0;
          d.candidates++;
          while (lo <= hi) {
            int mid = (lo + hi) / 2;
            cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
            cats_ac3__write_ad_ex(&dry, c, ch, acmod, lfe, ri, code, words, bestbw, mid, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, NULL, m, &trial);
            if (!dry.bad) {
              snr = mid;
              bits = dry.bits;
              lo = mid + 1;
            } else hi = mid - 1;
          }
          if (snr < 0)continue;
          for (unsigned b = 0; b < nb; b++)for (unsigned j = 0; j < ch; j++)cats_ac3__allocation_ex(&c[b][j], snr, trial.floor);
          double err = cats_ac3__ad_error(c, ch, bestflags, nb, (const unsigned (*)[6])sw);
          if (err < besterr || (err == besterr && bits < bestbits)) {
            besterr = err;
            bestbits = bits;
            bestsnr = snr;
            chosen_ba = trial;
            use_ba = 1;
            refined = 0;
            memcpy(bestc, c, 6 * sizeof(*c));
          }
        }
      }
  }
  if (use_ba && !enhanced && ch > 1) {
    refined = cats_ac3__fine_search(bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, size, &d, &besterr, &bestbits, selected, m, &chosen_ba);
  }
  /* v1465: preserve the entire mode-3 candidate, and explore frequency
   * intervals per channel. Effort 1 also refines individual audio blocks.
   * Reuse the existing exponents, transforms and masking curve. All trials
   * count side information and grouped mantissas at the actual frame cap. */
  cats_ac3__dba chosen_map;
  memset(&chosen_map, 0, sizeof(chosen_map));
  unsigned use_map = 0;
  if (s->layout.optimize_channels >= 4) {
    static const uint8_t starts[] = {0, 4, 8, 12, 16, 20, 24, 28, 31};
    static const uint8_t lengths[] = {4, 8, 12};
    static const uint8_t values[] = {2, 3, 4, 5};
    const cats_ac3__ba *ba = use_ba ? &chosen_ba : NULL;
    for (unsigned pass = 0; pass < (effort ? 2u : 1u); pass++)for (unsigned j = 0; j < ch - lfe; j++) {
        unsigned regions = pass ? nb : 1;
        for (unsigned region = 0; region < regions; region++) {
          unsigned begin = pass ? region : 0, stop = pass ? region + 1 : nb;
          cats_ac3__dba origin = chosen_map;
          unsigned endband = 0;
          while (endband < 50 && cats_ac3__band[endband] < bestc[begin][j].end)endband++;
          for (unsigned t = 0; t < 1 + sizeof(starts) * sizeof(lengths) * sizeof(values); t++) {
            cats_ac3__delta seg = {0, 0, 0};
            if (t) {
              unsigned v = t - 1;
              seg.code = values[v % sizeof(values)];
              v /= sizeof(values);
              seg.count = lengths[v % sizeof(lengths)];
              seg.start = starts[v / sizeof(lengths)];
              if (seg.start >= endband)continue;
              if ((unsigned)seg.start + seg.count > endband)seg.count = (uint8_t)(endband - seg.start);
            }
            cats_ac3__dba trial = origin;
            unsigned changed = 0, active = 0;
            for (unsigned b = begin; b < stop; b++) {
              changed |= !cats_ac3__delta_eq(seg, trial.block[b][j]);
              trial.block[b][j] = seg;
            }
            if (!changed)continue;
            for (unsigned b = 0; b < nb; b++)for (unsigned k = 0; k < ch - lfe; k++)active |= trial.block[b][k].count != 0;
            const cats_ac3__dba *map = active ? &trial : NULL;
            memcpy(c, bestc, 6 * sizeof(*c));
            int lo = 0, hi = 1023, snr = -1;
            size_t bits = 0;
            d.candidates++;
            while (lo <= hi) {
              int mid = (lo + hi) / 2;
              cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
              cats_ac3__write_ad_delta(&dry, c, ch, acmod, lfe, ri, code, words, bestbw, mid, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, NULL, m, ba, map);
              if (!dry.bad) {
                snr = mid;
                bits = dry.bits;
                lo = mid + 1;
              } else hi = mid - 1;
            }
            if (snr < 0)continue;
            /* The dry-run search may leave bap[] at a rejected SNR. Restore
             * the selected feasible SNR before evaluating distortion. */
            for (unsigned b = 0; b < nb; b++)for (unsigned k = 0; k < ch; k++) {
                if (map && k < ch - lfe)cats_ac3__delta_alloc(&c[b][k], snr, ba, map->block[b][k]);
                else if (ba)cats_ac3__allocation_ex(&c[b][k], snr, ba->floor);
                else cats_ac3__allocation(&c[b][k], snr);
              }
            double err = cats_ac3__ad_error(c, ch, bestflags, nb, (const unsigned (*)[6])sw);
            if (err < besterr || (err == besterr && bits < bestbits)) {
              besterr = err;
              bestbits = bits;
              bestsnr = snr;
              chosen_map = trial;
              use_map = active;
              refined = 0;
              memcpy(bestc, c, 6 * sizeof(*c));
            }
          }
        }
      }
    if (use_map && !enhanced && ch > 1) {
      refined = cats_ac3__fine_search_delta(bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, size, &d, &besterr, &bestbits, selected, m, ba, &chosen_map);
    }
  }
  /* v1466: a bounded additive search starts from the COMPLETE mode-4
   * result. Two frame-wide sweeps can add independent intervals; effort 1
   * also tries a block-local sweep. Exact side-information costs are counted
   * at every trial. No accepted change means the entire mode-4 candidate,
   * including its individual AC-3 fine SNRs, is retained unchanged. */
  if (s->layout.optimize_channels >= 5) {
    const cats_ac3__ba *ba = use_ba ? &chosen_ba : NULL;
    unsigned changed_map = 0;
    static const uint8_t values[] = {2, 3, 4, 5};
    for (unsigned pass = 0; pass < (effort ? 3u : 2u); pass++) {
      unsigned sweep = 0;
      for (unsigned q = 0; q < ch - lfe; q++) {
        unsigned j = pass % 2 ? ch - lfe - 1 - q : q, regions = pass == 2 ? nb : 1;
        for (unsigned region = 0; region < regions; region++) {
          unsigned begin = pass == 2 ? region : 0, stop = pass == 2 ? region + 1 : nb;
          cats_ac3__dba origin = chosen_map;
          unsigned endband = 0;
          while (endband < 50 && cats_ac3__band[endband] < bestc[begin][j].end)endband++;
          /* Full 50-band grid, not restricted to the first absolute offset.
           * An insertion above band 31 is possible after an earlier segment. */
          for (unsigned start = 0; start < endband; start += 4)for (unsigned len = 4; len <= 8; len += 4)for (unsigned v = 0; v < 4; v++) {
                cats_ac3__delta seg = {(uint8_t)start, (uint8_t)cats_ac3__min((int)len, (int)(endband - start)), values[v]};
                cats_ac3__dba trial = origin;
                unsigned changed = 0, valid = 1;
                for (unsigned b = begin; b < stop; b++) {
                  if (cats_ac3__delta_count(&trial, b, j) >= 4) {
                    valid = 0;
                    break;
                  }
                  if (!cats_ac3__delta_insert(&trial, b, j, seg)) {
                    /* An identical existing interval is harmless; overlap or an
                     * unrepresentable offset would make this region invalid. */
                    unsigned identical = 0;
                    for (unsigned i = 0; i < cats_ac3__delta_count(&trial, b, j); i++)identical |= cats_ac3__delta_eq(seg, cats_ac3__delta_at(&trial, b, j, i));
                    if (!identical) {
                      valid = 0;
                      break;
                    }
                  } else changed = 1;
                }
                if (!valid || !changed)continue;
                memcpy(c, bestc, 6 * sizeof(*c));
                int lo = 0, hi = 1023, snr = -1;
                size_t bits = 0;
                d.candidates++;
                while (lo <= hi) {
                  int mid = (lo + hi) / 2;
                  cats_ac3__writer dry = {NULL, 0, size * 8 - 18, 0};
                  cats_ac3__write_ad_delta(&dry, c, ch, acmod, lfe, ri, code, words, bestbw, mid, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, NULL, m, ba, &trial);
                  if (!dry.bad) {
                    snr = mid;
                    bits = dry.bits;
                    lo = mid + 1;
                  } else hi = mid - 1;
                }
                if (snr < 0)continue;
                for (unsigned b = 0; b < nb; b++)for (unsigned k = 0; k < ch; k++) {
                    if (k < ch - lfe)cats_ac3__delta_alloc_map(&c[b][k], snr, ba, &trial, b, k);
                    else if (ba)cats_ac3__allocation_ex(&c[b][k], snr, ba->floor);
                    else cats_ac3__allocation(&c[b][k], snr);
                  }
                double err = cats_ac3__ad_error(c, ch, bestflags, nb, (const unsigned (*)[6])sw);
                if (err < besterr || (err == besterr && bits < bestbits)) {
                  besterr = err;
                  bestbits = bits;
                  bestsnr = snr;
                  chosen_map = trial;
                  use_map = 1;
                  refined = 0;
                  changed_map = 1;
                  sweep = 1;
                  memcpy(bestc, c, 6 * sizeof(*c));
                }
              }
        }
      }
      if (!sweep && !effort)break;
    }
    if (changed_map && !enhanced && ch > 1) {
      refined = cats_ac3__fine_search_delta(bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, size, &d, &besterr, &bestbits, selected, m, ba, &chosen_map);
    }
  }
  /* v1467: retain the complete mode-5 result, including its exponent,
   * multisegment delta map and individual AC-3 fine offsets. Search block
   * allocation codes using exact syntax and grouped-mantissa bit counts. */
  cats_ac3__ba plan[6];
  int block_snrs[6][6] = {{0}};
  unsigned use_plan = 0, use_block_snrs = 0;
  if (s->layout.optimize_channels >= 6 && nb > 1) {
    const cats_ac3__ba defaults = {2, 1, 1, 3, 7, {4, 4, 4, 4, 4, 4}};
    for (unsigned b = 0; b < nb; b++)plan[b] = use_ba ? chosen_ba : defaults;
    memcpy(c, bestc, 6 * sizeof(*c));
    for (unsigned pass = 0; pass < (effort ? 2u : 1u); pass++)for (unsigned q = 0; q < nb; q++) {
        unsigned b = pass ? nb - 1 - q : q;
        for (unsigned field = 0; field < 5 + ch; field++) {
          unsigned *v = field == 0 ? &plan[b].sd : field == 1 ? &plan[b].fd : field == 2 ? &plan[b].sg : field == 3 ? &plan[b].db : field == 4 ? &plan[b].floor : &plan[b].fg[field - 5];
          unsigned chosen = *v, limit = field < 4 ? 4 : 8;
          for (unsigned k = 0; k < limit; k++) {
            if (k == chosen)continue;
            *v = k;
            cats_ac3__writer trial = {NULL, 0, size * 8 - 18, 0};
            d.candidates++;
            cats_ac3__write_ad_delta_plan(&trial, c, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, refined ? selected : NULL, m, NULL, use_map ? &chosen_map : NULL, plan, NULL);
            if (!trial.bad) {
              double err = cats_ac3__ad_error(c, ch, bestflags, nb, (const unsigned (*)[6])sw);
              if (err < besterr || (err == besterr && trial.bits < bestbits)) {
                besterr = err;
                bestbits = trial.bits;
                chosen = k;
                use_plan = 1;
              }
            }
            *v = chosen;
          }
        }
      }
  }
  /* AC-3 permits SNR offsets to change per block. Generate a bounded
   * bank of legal common-coarse/individual-fine vectors. A Lagrangian
   * trellis counts mantissas and the exact cost of each offset transition.
   * The original frame and actual full-frame dry writer remain the final
   * acceptance gate; there is no approximate-size or quality guarantee. */
  if (s->layout.optimize_channels >= 6 && !enhanced && nb > 1) {
    enum { MAXSNR = 129 };
    int bank[MAXSNR][6] = {{0}};
    unsigned nc = 1;
    for (unsigned j = 0; j < ch; j++)bank[0][j] = refined ? selected[j] : bestsnr;
    for (int shift = -128; shift <= 128; shift += 4)for (unsigned common = 0; common < 2; common++) {
        int row[6] = {0};
        unsigned valid = 1, dup = 0;
        for (unsigned j = 0; j < ch; j++) {
          row[j] = bank[0][common ? 0 : j] + shift;
          if (row[j] < 0 || row[j] > 1023 || (row[j] >> 4) != (row[0] >> 4))valid = 0;
        }
        if (!valid)continue;
        for (unsigned k = 0; k < nc; k++)if (!memcmp(row, bank[k], sizeof(row)))dup = 1;
        if (!dup && nc < MAXSNR) {
          memcpy(bank[nc], row, sizeof(row));
          nc++;
        }
      }
    memcpy(c, bestc, 6 * sizeof(*c));
    cats_ac3__writer base = {NULL, 0, size * 8 - 18, 0};
    const cats_ac3__ba *ba = use_ba ? &chosen_ba : NULL;
    const cats_ac3__dba *map = use_map ? &chosen_map : NULL;
    cats_ac3__write_ad_delta_plan(&base, c, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, refined ? selected : NULL, m, ba, map, use_plan ? plan : NULL, NULL);
    if (!base.bad && base.bits == bestbits) {
      size_t fixed = base.bits, mb[6][MAXSNR];
      double er[6][MAXSNR];
      unsigned fg_changed[6] = {0};
      for (unsigned b = 0; b < nb; b++) {
        fixed -= cats_ac3__mantissa_bits(c[b], ch);
        if (b && use_plan) {
          for (unsigned j = 0; j < ch; j++)fg_changed[b] |= plan[b].fg[j] != plan[b - 1].fg[j];
          if (fg_changed[b])fixed -= 6 + 7 * ch;
        }
        const cats_ac3__ba *cur = use_plan ? &plan[b] : ba;
        for (unsigned k = 0; k < nc; k++) {
          for (unsigned j = 0; j < ch; j++) {
            if (map && j < ch - lfe)cats_ac3__delta_alloc_map(&c[b][j], bank[k][j], cur, map, b, j);
            else if (cur)cats_ac3__allocation_ex(&c[b][j], bank[k][j], cur->floor);
            else cats_ac3__allocation(&c[b][j], bank[k][j]);
          }
          mb[b][k] = cats_ac3__mantissa_bits(c[b], ch);
          er[b][k] = cats_ac3__ad_error(c + b, ch, bestflags + b, 1, (const unsigned (*)[6])(sw + b));
        }
      }
      double low = 0, high = besterr + 1e-30;
      for (unsigned iter = 0; iter < 40; iter++) {
        double lam = iter == 0 ? 0 : iter == 1 ? high : (low + high) * 0.5;
        double cost[MAXSNR], next[MAXSNR];
        size_t bits[MAXSNR], nextbits[MAXSNR];
        unsigned prev[6][MAXSNR];
        for (unsigned k = 0; k < nc; k++) {
          bits[k] = mb[0][k];
          cost[k] = er[0][k] + lam * bits[k];
        }
        for (unsigned b = 1; b < nb; b++) {
          for (unsigned k = 0; k < nc; k++) {
            double best = HUGE_VAL;
            size_t bb = SIZE_MAX;
            unsigned pick = 0;
            for (unsigned j = 0; j < nc; j++) {
              size_t extra = mb[b][k] + ((j != k || fg_changed[b]) ? 6 + 7 * ch : 0), n = bits[j] + extra;
              double val = cost[j] + er[b][k] + lam * extra;
              if (val < best || (val == best && n < bb)) {
                best = val;
                bb = n;
                pick = j;
              }
            }
            next[k] = best;
            nextbits[k] = bb;
            prev[b][k] = pick;
          }
          memcpy(cost, next, nc * sizeof(*cost));
          memcpy(bits, nextbits, nc * sizeof(*bits));
        }
        unsigned k = 0;
        for (unsigned j = 1; j < nc; j++)if (cost[j] < cost[k] || (cost[j] == cost[k] && bits[j] < bits[k]))k = j;
        if (fixed + bits[k] > size * 8 - 18) {
          low = lam;
          continue;
        }
        high = lam;
        int offsets[6][6] = {{0}};
        for (unsigned b = nb; b > 0; b--) {
          memcpy(offsets[b - 1], bank[k], sizeof(bank[k]));
          if (b > 1)k = prev[b - 1][k];
        }
        cats_ac3__writer trial = {NULL, 0, size * 8 - 18, 0};
        d.candidates++;
        cats_ac3__write_ad_delta_plan(&trial, c, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, refined ? selected : NULL, m, ba, map, use_plan ? plan : NULL, (const int (*)[6])offsets);
        if (!trial.bad) {
          double err = cats_ac3__ad_error(c, ch, bestflags, nb, (const unsigned (*)[6])sw);
          if (err < besterr || (err == besterr && trial.bits < bestbits)) {
            besterr = err;
            bestbits = trial.bits;
            memcpy(block_snrs, offsets, sizeof(block_snrs));
            use_block_snrs = 1;
          }
        }
        if (lam == 0)break;
      }
    }
  }
  memset(data, 0, size);
  cats_ac3__writer w = {data, 0, size * 8 - 18, 0};
  nz += cats_ac3__write_ad_delta_plan(&w, bestc, ch, acmod, lfe, ri, code, words, bestbw, bestsnr, enhanced, bestflags, nb, (const unsigned (*)[6])sw, switch_syntax, frame, s->layout.dialnorm, s->layout.dialnorm2, refined ? selected : NULL, m, use_ba ? &chosen_ba : NULL, use_map ? &chosen_map : NULL, use_plan ? plan : NULL, use_block_snrs ? (const int (*)[6])block_snrs : NULL);
  if (w.bad || w.bits != bestbits)return -1;
  if (enhanced)cats_ac3__ecrc(data, size);
  else cats_ac3__crcs(data, size);
  d.spectral_sse = besterr;
  d.bandwidth_sum += 73 + 3 * bestbw;
  if (enhanced && nb == 6) {
    unsigned lut[6];
    d.lut_frames += cats_ac3__lut(bestc, ch - lfe, lut);
  }
  for (unsigned b = 0; b < nb; b++) {
    for (unsigned j = 0; j < ch; j++) {
      d.exponent_sets[cats_ac3__strategy(bestc[b][j].step)]++;
      d.short_blocks += sw[b][j];
    }
    for (unsigned s = 0; s < 4; s++)d.rematrix_bands += (bestflags[b] >> s) & 1u;
  }
  /* Keep the final 256 source samples (zero padded), not decoded overlap. */
  memset(s->history, 0, sizeof(s->history));
  if (len > frame_samples - 256) {
    size_t n = (len - (frame_samples - 256)) * ch, at = (frame_samples - 256) * ch;
    for (size_t i = 0; i < n; i++)s->history[i] = prec ? prec[at + i] * 32768.0 : (double)pcm[at + i];
  }
  s->fine_snr_frames += (unsigned)refined;
  s->bandwidth_frames += changed_bw;
  s->clock = clock;
  s->input_samples += len;
  s->stats.frames++;
  s->stats.bytes += size;
  s->stats.nonzero_coefficients += nz;
  s->detail.candidates += d.candidates;
  s->detail.rematrix_bands += d.rematrix_bands;
  s->detail.bandwidth_sum += d.bandwidth_sum;
  s->detail.short_blocks += d.short_blocks;
  s->detail.lut_frames += d.lut_frames;
  s->detail.spectral_sse += d.spectral_sse;
  for (unsigned k = 0; k < 4; k++)s->detail.exponent_sets[k] += d.exponent_sets[k];
  *bytes = size;
  return 0;
}
static inline int cats_ac3__adaptive_frame(cats_ac3_encoder *s, const int16_t *pcm, size_t len, uint8_t *data, size_t capacity, size_t *bytes)
{
  return cats_ac3__adaptive_frame_input_v1767(s, pcm, NULL, len, data, capacity, bytes);
}
/* Push exactly one full input frame, return one malloc-owned syncframe.
 * On failure outputs and persistent history/clock remain unchanged. */
static inline int cats_ac3_encoder_push(cats_ac3_encoder *s, const int16_t *pcm, size_t samples, uint8_t **out, size_t *bytes)
{
  if (!s || s->finished || !pcm || !out || !bytes || samples != s->frame_samples * s->cfg.channels)return -1;
  uint8_t *p = (uint8_t*)malloc(s->max_packet);
  size_t n = 0;
  if (!p)return -1;
  if (cats_ac3__adaptive_frame(s, pcm, s->frame_samples, p, s->max_packet, &n)) {
    free(p);
    return -1;
  }
  *out = p;
  *bytes = n;
  return 0;
}
/* Final partial input, or zero samples after at least one push. Emits one
 * or two final syncframes to drain the 256-sample analysis overlap. */
static inline int cats_ac3_encoder_finish(cats_ac3_encoder *s, const int16_t *pcm, size_t samples, uint8_t **out, size_t *bytes, cats_ac3_stats *stats, cats_ac3_adaptive_stats *detail)
{
  if (!s || s->finished || !out || !bytes || samples % s->cfg.channels || samples >= s->frame_samples * s->cfg.channels || (samples && !pcm) || (!samples && !s->input_samples))return -1;
  size_t len = samples / s->cfg.channels, n = 0, extra = 0;
  uint8_t *p = (uint8_t*)malloc(2 * s->max_packet);
  if (!p)return -1;
  cats_ac3_encoder next = *s;
  if (cats_ac3__adaptive_frame(&next, pcm, len, p, 2 * s->max_packet, &n) || (len > next.frame_samples - 256 && cats_ac3__adaptive_frame(&next, NULL, 0, p + n, 2 * s->max_packet - n, &extra))) {
    free(p);
    return -1;
  }
  next.finished = 1;
  next.stats.end_padding = next.stats.frames * next.frame_samples - next.input_samples - 256;
  *s = next;
  *out = p;
  *bytes = n + extra;
  if (stats) * stats = s->stats;
  if (detail) * detail = s->detail;
  return 0;
}
/* v1767: normalized interleaved double PCM [-1,1], no PCM16 conversion.
 * Same layouts, bitrates, metadata, transform and drain as legacy push.
 * Input precision can change between calls; source overlap stays exact.
 * Invalid/nonfinite input, failed allocation or coding does not commit. */
static inline int cats_ac3_encoder_push_f64_v1767(cats_ac3_encoder *s, const double *pcm, size_t samples, uint8_t **out, size_t *bytes)
{
  if (!s || s->finished || !pcm || !out || !bytes || samples != s->frame_samples * s->cfg.channels)return -1;
  uint8_t *p = (uint8_t*)malloc(s->max_packet);
  size_t n = 0;
  if (!p)return -1;
  if (cats_ac3__adaptive_frame_input_v1767(s, NULL, pcm, s->frame_samples, p, s->max_packet, &n)) {
    free(p);
    return -1;
  }
  *out = p;
  *bytes = n;
  return 0;
}
static inline int cats_ac3_encoder_finish_f64_v1767(cats_ac3_encoder *s, const double *pcm, size_t samples, uint8_t **out, size_t *bytes, cats_ac3_stats *stats, cats_ac3_adaptive_stats *detail)
{
  if (!s || s->finished || !out || !bytes || samples % s->cfg.channels || samples >= s->frame_samples * s->cfg.channels || (samples && !pcm) || (!samples && !s->input_samples))return -1;
  size_t len = samples / s->cfg.channels, n = 0, extra = 0;
  uint8_t *p = (uint8_t*)malloc(2 * s->max_packet);
  if (!p)return -1;
  cats_ac3_encoder next = *s;
  if (cats_ac3__adaptive_frame_input_v1767(&next, NULL, pcm, len, p, 2 * s->max_packet, &n) || (len > next.frame_samples - 256 && cats_ac3__adaptive_frame(&next, NULL, 0, p + n, 2 * s->max_packet - n, &extra))) {
    free(p);
    return -1;
  }
  next.finished = 1;
  next.stats.end_padding = next.stats.frames * next.frame_samples - next.input_samples - 256;
  *s = next;
  *out = p;
  *bytes = n + extra;
  if (stats) * stats = s->stats;
  if (detail) * detail = s->detail;
  return 0;
}
/* Explicit layout batch encode. NULL layout is legacy channel selection. */
static inline int cats_ac3_encode_layout_metadata(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, const cats_ac3_layout *layout, unsigned enhanced, unsigned effort, unsigned nb, unsigned transient, const cats_ac3_metadata *meta, uint8_t **out, size_t *bytes, cats_ac3_stats *stats, cats_ac3_adaptive_stats *detail)
{
  if (!pcm || !samples || !cfg || !cfg->channels || samples % cfg->channels || !out || !bytes)return -1;
  cats_ac3_encoder *s = NULL;
  if (cats_ac3_encoder_create(&s, cfg, layout, enhanced, effort, nb, transient))return -1;
  if (cats_ac3_encoder_set_metadata(s, meta)) {
    cats_ac3_encoder_destroy(s);
    return -1;
  }
  size_t len = samples / cfg->channels, fs = s->frame_samples;
  if (len > SIZE_MAX - fs - 255) {
    cats_ac3_encoder_destroy(s);
    return -1;
  }
  size_t frames = (len + fs + 255) / fs;
  if (frames > SIZE_MAX / s->max_packet || frames >= SIZE_MAX / 65536u) {
    cats_ac3_encoder_destroy(s);
    return -1;
  }
  size_t capacity = frames * s->max_packet, pos = 0, consumed = 0;
  uint8_t *p = (uint8_t*)malloc(capacity);
  if (!p) {
    cats_ac3_encoder_destroy(s);
    return -1;
  }
  for (size_t f = 0; f < frames; f++) {
    size_t valid = len - consumed, n = 0;
    if (valid > fs)valid = fs;
    if (cats_ac3__adaptive_frame(s, valid ? pcm + consumed * cfg->channels : NULL, valid, p + pos, capacity - pos, &n)) {
      free(p);
      cats_ac3_encoder_destroy(s);
      return -1;
    }
    pos += n;
    consumed += valid;
  }
  s->stats.end_padding = frames * fs - len - 256;
  *out = p;
  *bytes = pos;
  if (stats) * stats = s->stats;
  if (detail) * detail = s->detail;
  cats_ac3_encoder_destroy(s);
  return 0;
}
static inline int cats_ac3_encode_layout(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, const cats_ac3_layout *layout, unsigned enhanced, unsigned effort, unsigned nb, unsigned transient, uint8_t **out, size_t *bytes, cats_ac3_stats *stats, cats_ac3_adaptive_stats *detail)
{
  return cats_ac3_encode_layout_metadata(pcm, samples, cfg, layout, enhanced, effort, nb, transient, NULL, out, bytes, stats, detail);
}
static inline int cats_ac3_encode_adaptive_ex(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, unsigned enhanced, unsigned effort, unsigned nb, unsigned transient, uint8_t **out, size_t *bytes, cats_ac3_stats *stats, cats_ac3_adaptive_stats *detail)
{
  return cats_ac3_encode_layout(pcm, samples, cfg, NULL, enhanced, effort, nb, transient, out, bytes, stats, detail);
}
static inline int cats_ac3_encode_adaptive(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, unsigned enhanced, unsigned effort, uint8_t **out, size_t *bytes, cats_ac3_stats *stats, cats_ac3_adaptive_stats *detail)
{
  return cats_ac3_encode_adaptive_ex(pcm, samples, cfg, enhanced, effort, 6, 0, out, bytes, stats, detail);
}
/* v1508: original MPL-2.0 variable syncframe rate planner. Native A/52 syntax
 * and continuous analysis history are provided by the existing encoder.
 * Rate candidates are sorted ascending, actual bps (including half/quarter
 * AC-3 rates). cfg->bitrate must equal the largest candidate. The plan, if
 * supplied, includes the drain frame(s); weight is a positive extra-budget
 * weight. NULL plan uses a deterministic PCM activity weight. Output, trace
 * and statistics are published only on success. The budget is an offline
 * heuristic, not global optimization or a real-time buffer model. */
typedef struct {
  unsigned first_rate, last_rate, weight;
} cats_ac3_rate_frame;
typedef struct {
  unsigned bitrate;
  size_t bytes, trials;
  double spectral_sse;
} cats_ac3_rate_trace;
typedef struct {
  uint64_t minimum, weights;
  cats_ac3_rate_frame plan;
  cats_ac3_rate_trace trace;
} cats_ac3__rate_work;
static inline size_t cats_ac3_rate_frame_count(size_t samples, unsigned channels, unsigned nb)
{
  if (!samples || !channels || channels > 6 || samples % channels || (nb != 1 && nb != 2 && nb != 3 && nb != 6))return 0;
  size_t len = samples / channels, fs = 256u * nb;
  if (len > SIZE_MAX - fs - 255)return 0;
  return (len + fs + 255) / fs;
}
static inline int cats_ac3__rate_index(const cats_ac3_encoder *s, unsigned rate, unsigned *bi)
{
  static const unsigned br[19] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640};
  if (s->enhanced) {
    if (rate < 32000 || rate > 6144000 || rate % 1000 || ((uint64_t)rate * 16 * s->nb + s->cfg.sample_rate - 1) / s->cfg.sample_rate > 2048)return -1;
    *bi = 0;
    return 0; /* E-AC-3 uses frmsiz, not the AC-3 bitrate index. */
  }
  for (unsigned i = 0; i < 19; i++)if ((br[i] * 1000u >> (s->ri >> 2)) == rate) {
      *bi = i;
      return 0;
    }
  return -1;
}
/* Change bitrate for the next streaming push/finish, retaining history,
 * fractional word clock, metadata and statistics. A two-frame finish
 * uses the new rate for both frames. */
static inline int cats_ac3_encoder_set_bitrate(cats_ac3_encoder *s, unsigned bitrate)
{
  unsigned bi;
  if (!s || s->finished || cats_ac3__rate_index(s, bitrate, &bi))return -1;
  s->cfg.bitrate = bitrate;
  s->bi = bi;
  s->max_packet = (size_t)(2 * (((uint64_t)bitrate * 16 * s->nb + s->cfg.sample_rate - 1) / s->cfg.sample_rate));
  return 0;
}
static inline unsigned cats_ac3__rate_activity(const int16_t *pcm, size_t len, unsigned ch, size_t start, size_t fs)
{
  size_t a = start > 256 ? start - 256 : 0, b = start + fs;
  if (b > len)b = len;
  uint64_t activity = 0;
  size_t count = 0;
  for (size_t i = a; i < b; i++)for (unsigned j = 0; j < ch; j++) {
      int v = pcm[i * ch + j], prev = i ? pcm[(i - 1) * ch + j] : 0;
      activity += (unsigned)abs(v) + (unsigned)abs(v - prev);
      count++;
    }
  return 1u+(count ? (unsigned)(activity / count / 256) : 0u);
}
static inline int cats_ac3_encode_rate_plan(const int16_t *pcm, size_t samples, const cats_ac3_config *cfg, const cats_ac3_layout *layout, unsigned enhanced, unsigned effort, unsigned nb, unsigned transient, const cats_ac3_metadata *meta, const unsigned *rates, size_t rate_count, const cats_ac3_rate_frame *plan, size_t plan_count, size_t max_bytes, uint8_t **out, size_t *bytes, cats_ac3_stats *stats, cats_ac3_adaptive_stats *detail, cats_ac3_rate_trace *trace, size_t trace_count)
{
  if (!pcm || !cfg || !out || !bytes || !rates || !rate_count || rate_count > 64 || cfg->bitrate != rates[rate_count - 1])return -1;
  size_t frames = cats_ac3_rate_frame_count(samples, cfg->channels, nb);
  if (!frames || frames >= SIZE_MAX / 65536u || frames > SIZE_MAX / sizeof(cats_ac3__rate_work) -1 ||
      (plan ? plan_count != frames : plan_count != 0) || (trace ? trace_count < frames : trace_count != 0))return -1;
  cats_ac3_encoder *s = NULL;
  if (cats_ac3_encoder_create(&s, cfg, layout, enhanced, effort, nb, transient))return -1;
  int rc = -1;
  cats_ac3__rate_work *w = NULL;
  uint8_t *p = NULL;
  unsigned indexes[64];
  uint64_t units[64];
  size_t len = samples / cfg->channels, fs = s->frame_samples, pos = 0;
  for (size_t i = 0; i < rate_count; i++) {
    if ((i && rates[i] <= rates[i - 1]) || cats_ac3__rate_index(s, rates[i], &indexes[i]))goto done;
    units[i] = (uint64_t)rates[i] * 16u * nb;
  }
  if (cats_ac3_encoder_set_metadata(s, meta) || frames > SIZE_MAX / s->max_packet ||
      frames > (UINT64_MAX - cfg->sample_rate) / units[rate_count - 1])goto done;
  w = (cats_ac3__rate_work*)calloc(frames + 1, sizeof(*w));
  if (!w)goto done;
  for (size_t f = frames; f > 0; f--) {
    size_t i = f - 1;
    cats_ac3_rate_frame a = {0, (unsigned)rate_count - 1, 1};
    if (plan)a = plan[i];
    else a.weight = cats_ac3__rate_activity(pcm, len, cfg->channels, i * fs, fs);
    if (a.first_rate > a.last_rate || a.last_rate >= rate_count || !a.weight || w[f].weights > UINT64_MAX - a.weight)goto done;
    w[i].plan = a;
    w[i].weights = w[f].weights + a.weight;
    w[i].minimum = w[f].minimum + units[a.first_rate];
  }
  {
    size_t capacity = frames * s->max_packet;
    if (max_bytes && max_bytes < capacity)capacity = max_bytes;
    if (w[0].minimum / cfg->sample_rate > capacity / 2)goto done;
    p = (uint8_t*)malloc(capacity);
    if (!p)goto done;
    for (size_t f = 0; f < frames; f++) {
      cats_ac3_rate_frame a = w[f].plan;
      size_t start = f * fs, valid = start < len ? len - start : 0;
      if (valid > fs)valid = fs;
      size_t available = capacity - pos, min_total = (size_t)((s->clock + w[f].minimum) / cfg->sample_rate) * 2;
      if (min_total > available)goto done;
      size_t min_frame = (size_t)((s->clock + units[a.first_rate]) / cfg->sample_rate) * 2;
      size_t extra = available - min_total, local = available;
      if (max_bytes) {
        double share = (double)extra * ((double)a.weight / (double)w[f].weights);
        /* Clamp before conversion, including floating-point rounding at SIZE_MAX. */
        size_t part = share >= (double)extra ? extra : (size_t)share;
        local = min_frame + part; /* <= available */
      }
      cats_ac3_encoder chosen = *s;
      double best = 0;
      size_t bestn = 0, trials = 0;
      unsigned best_rate = 0, within = 0;
      uint8_t packet[4096];
      for (unsigned k = a.first_rate; k <= a.last_rate; k++) {
        uint64_t sum = s->clock + units[k];
        size_t n = (size_t)(sum / cfg->sample_rate) * 2;
        uint64_t future = (sum % cfg->sample_rate + w[f + 1].minimum) / cfg->sample_rate;
        if (n > available || future > (available - n) / 2)continue;
        unsigned fits = n <= local;
        if (within && !fits)continue;
        /* If no local candidate succeeds, the smallest feasible global candidate
         * is a fallback, preserving as much future budget as possible. */
        if (bestn && !within && !fits && n > bestn)break;
        cats_ac3_encoder trial = *s;
        trial.cfg.bitrate = rates[k];
        trial.bi = indexes[k];
        trial.detail.spectral_sse = 0;
        size_t got = 0;
        trials++;
        if (cats_ac3__adaptive_frame(&trial, valid ? pcm + start * cfg->channels : NULL, valid, packet, sizeof(packet), &got) || got != n || !isfinite(trial.detail.spectral_sse))continue;
        double err = trial.detail.spectral_sse;
        if (!bestn || (fits && !within) || (fits == within && (err < best || (err == best && n < bestn)))) {
          best = err;
          bestn = n;
          best_rate = rates[k];
          within = fits;
          chosen = trial;
          memcpy(p + pos, packet, n);
        }
      }
      if (!bestn)goto done;
      chosen.detail.spectral_sse += s->detail.spectral_sse;
      *s = chosen;
      w[f].trace.bitrate = best_rate;
      w[f].trace.bytes = bestn;
      w[f].trace.trials = trials;
      w[f].trace.spectral_sse = best;
      pos += bestn;
    }
  }
  s->stats.end_padding = frames * fs - len - 256;
  if (trace)for (size_t f = 0; f < frames; f++)trace[f] = w[f].trace;
  if (stats) * stats = s->stats;
  if (detail) * detail = s->detail;
  *out = p;
  *bytes = pos;
  p = NULL;
  rc = 0;
done: free(p);
  free(w);
  cats_ac3_encoder_destroy(s);
  return rc;
}
/* v1647: bounded live AC-3/E-AC-3 measured rate selection (MPL-2.0).
 * Scratch pointers in trial encoders are borrowed, never published; every
 * adaptive_frame rebuilds them. Committed overlap, word clock, rate credit,
 * counters and caller outputs change only after an entire push succeeds. */
#define CATS_AC3_LIVE_MAX_OUTPUT_V1647 8192u
#define CATS_AC3_LIVE_MAX_RATES_V1647 64u
typedef struct {
  unsigned rate_count, rates[CATS_AC3_LIVE_MAX_RATES_V1647];
  unsigned target_bps, bucket_bytes, max_packet_bytes;
} cats_ac3_live_control_v1647;
typedef struct {
  cats_ac3_encoder *encoder;
  cats_ac3_live_control_v1647 control;
  uint64_t credit, remainder;
} cats_ac3_live_v1647;
typedef struct {
  cats_ac3_rate_trace frame[2];
  uint64_t credit_after[2], total_source_frames;
  cats_ac3_stats stats;
  unsigned count, final_packet;
  size_t bytes;
} cats_ac3_live_packet_v1647;
static inline int cats_ac3__live_control_valid_v1647(const cats_ac3_encoder *s, const cats_ac3_live_control_v1647 *c)
{
  unsigned bi;
  if (!s || !c || !c->rate_count || c->rate_count > CATS_AC3_LIVE_MAX_RATES_V1647 || c->target_bps > 1000000000u ||
      (!!c->target_bps != !!c->bucket_bytes) || c->max_packet_bytes > 4096u)return -1;
  for (unsigned i = 0; i < c->rate_count; i++)if ((i && c->rates[i] <= c->rates[i - 1]) || cats_ac3__rate_index(s, c->rates[i], &bi))return -1;
  return 0;
}
/* Init a fresh caller-owned object. Destroy once, never copy a live owner.
 * cfg->bitrate must match the largest candidate. Credit counts elementary
 * bytes only; every coded frame, including overlap drain, earns its duration. */
static inline int cats_ac3_live_init_v1647(cats_ac3_live_v1647 *out, const cats_ac3_config *cfg, const cats_ac3_layout *layout,
    unsigned enhanced, unsigned effort, unsigned nb, unsigned transient, const cats_ac3_live_control_v1647 *control, unsigned initial_credit)
{
  if (!out || !cfg || !control || !control->rate_count || control->rate_count > CATS_AC3_LIVE_MAX_RATES_V1647 ||
      cfg->bitrate != control->rates[control->rate_count - 1] || initial_credit > control->bucket_bytes)return -1;
  cats_ac3_encoder *e = NULL;
  if (cats_ac3_encoder_create(&e, cfg, layout, enhanced, effort, nb, transient))return -1;
  if (cats_ac3__live_control_valid_v1647(e, control)) {
    cats_ac3_encoder_destroy(e);
    return -1;
  }
  cats_ac3_live_v1647 s;
  memset(&s, 0, sizeof(s));
  s.encoder = e;
  s.control = *control;
  s.credit = initial_credit;
  *out = s;
  return 0;
}
static inline void cats_ac3_live_destroy_v1647(cats_ac3_live_v1647 *s)
{
  if (s) {
    cats_ac3_encoder_destroy(s->encoder);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_ac3_live_set_control_v1647(cats_ac3_live_v1647 *s, const cats_ac3_live_control_v1647 *c)
{
  if (!s || !s->encoder || s->encoder->finished || cats_ac3__live_control_valid_v1647(s->encoder, c))return -1;
  if (!s->control.target_bps || !c->target_bps)s->credit = s->remainder = 0;
  if (s->credit > c->bucket_bytes)s->credit = c->bucket_bytes;
  s->control = *c;
  return 0;
}
static inline int cats_ac3_live_set_metadata_v1647(cats_ac3_live_v1647 *s, const cats_ac3_metadata *m)
{
  return s ? cats_ac3_encoder_set_metadata(s->encoder, m) : -1;
}
static inline void cats_ac3__live_earn_v1647(const cats_ac3_encoder *e, const cats_ac3_live_control_v1647 *c, uint64_t *credit, uint64_t *rem)
{
  if (c->target_bps) {
    uint64_t den = (uint64_t)e->cfg.sample_rate * 8u, acc = *rem + (uint64_t)c->target_bps * e->frame_samples;
    *credit += acc / den;
    *rem = acc % den;
    if (*credit > c->bucket_bytes) * credit = c->bucket_bytes;
  }
}
static inline int cats_ac3__live_frame_input_v1767(cats_ac3_encoder *e, const cats_ac3_live_control_v1647 *c,
    uint64_t *credit, uint64_t *rem, const int16_t *pcm, const double *prec, size_t len, unsigned reserve_drain, uint8_t *out, cats_ac3_rate_trace *trace)
{
  cats_ac3__live_earn_v1647(e, c, credit, rem);
  size_t bestn = 0, trials = 0;
  double besterr = 0;
  unsigned best_rate = 0;
  cats_ac3_encoder best = *e;
  uint8_t packet[4096];
  for (unsigned i = 0; i < c->rate_count; i++) {
    unsigned rate = c->rates[i];
    uint64_t sum = e->clock + (uint64_t)rate * 16u * e->nb;
    size_t n = (size_t)(sum / e->cfg.sample_rate) * 2u;
    if ((c->max_packet_bytes && n > c->max_packet_bytes) || (c->target_bps && n > *credit))continue;
    if (reserve_drain) { /* Keep at least the smallest next frame affordable. */
      uint64_t cr = c->target_bps ? *credit - n : 0, r = *rem;
      cats_ac3__live_earn_v1647(e, c, &cr, &r);
      size_t min_next = (size_t)((sum % e->cfg.sample_rate + (uint64_t)c->rates[0] * 16u * e->nb) / e->cfg.sample_rate) * 2u;
      if ((c->target_bps && min_next > cr) || (c->max_packet_bytes && min_next > c->max_packet_bytes))continue;
    }
    cats_ac3_encoder trial = *e;
    size_t got = 0;
    if (cats_ac3_encoder_set_bitrate(&trial, rate))return -1;
    trial.detail.spectral_sse = 0;
    trials++;
    if (cats_ac3__adaptive_frame_input_v1767(&trial, pcm, prec, len, packet, sizeof(packet), &got) || got != n || !isfinite(trial.detail.spectral_sse))continue;
    double err = trial.detail.spectral_sse;
    if (!bestn || err < besterr || (err == besterr && n < bestn)) {
      best = trial;
      bestn = n;
      besterr = err;
      best_rate = rate;
      memcpy(out, packet, n);
    }
  }
  if (!bestn)return -4;
  best.detail.spectral_sse += e->detail.spectral_sse;
  *e = best;
  if (c->target_bps) * credit -= bestn;
  trace->bitrate = best_rate;
  trace->bytes = bestn;
  trace->trials = trials;
  trace->spectral_sse = besterr;
  return 0;
}
/* Non-final input is exactly one full frame (interleaved scalar samples).
 * Final input is strictly shorter, possibly zero after a full push. One or
 * two standard syncframes are returned. Caller supplies nonaliasing output
 * and metadata. -1 invalid, -2 output capacity, -4 no feasible candidate.
 * The entire final call is atomic; the drain reserve is a lower bound, not
 * a global optimization. Change controls and retry if the cap is infeasible. */
static inline int cats_ac3__live_push_input_v1767(cats_ac3_live_v1647 *s, const int16_t *pcm, const double *prec, size_t samples, unsigned end,
    uint8_t *out, size_t capacity, cats_ac3_live_packet_v1647 *meta)
{
  if (!s || !s->encoder || s->encoder->finished || !out || !meta || end > 1)return -1;
  cats_ac3_encoder next = *s->encoder;
  unsigned ch = next.cfg.channels;
  size_t fs = next.frame_samples;
  if (samples % ch || (samples && !pcm && !prec) || (!end && samples != fs * ch) || (end && (samples >= fs * ch || (!samples && !next.input_samples))))return -1;
  if (prec)for (size_t i = 0; i < samples; i++)if (!(prec[i] >= -1.0 && prec[i] <= 1.0))return -1;
  size_t len = samples / ch;
  unsigned count = 1u+(end && len > fs - 256u);
  uint64_t credit = s->credit, rem = s->remainder;
  uint8_t staged[CATS_AC3_LIVE_MAX_OUTPUT_V1647];
  cats_ac3_live_packet_v1647 m;
  memset(&m, 0, sizeof(m));
  for (unsigned i = 0; i < count; i++) {
    int rc = cats_ac3__live_frame_input_v1767(&next, &s->control, &credit, &rem, i ? NULL : pcm, i ? NULL : prec, i ? 0 : len, i + 1 < count, staged + m.bytes, &m.frame[i]);
    if (rc)return rc;
    m.bytes += m.frame[i].bytes;
    m.credit_after[i] = credit;
  }
  if (m.bytes > capacity)return -2;
  if (end) {
    next.finished = 1;
    next.stats.end_padding = next.stats.frames * fs - next.input_samples - 256u;
  }
  m.stats = next.stats;
  m.count = count;
  m.final_packet = end;
  m.total_source_frames = next.input_samples;
  *s->encoder = next;
  s->credit = credit;
  s->remainder = rem;
  memcpy(out, staged, m.bytes);
  *meta = m;
  return 0;
}
static inline int cats_ac3_live_push_v1647(cats_ac3_live_v1647 *s, const int16_t *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, cats_ac3_live_packet_v1647 *meta)
{
  return cats_ac3__live_push_input_v1767(s, pcm, NULL, samples, end, out, capacity, meta);
}
static inline int cats_ac3_live_push_f64_v1767(cats_ac3_live_v1647 *s, const double *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, cats_ac3_live_packet_v1647 *meta)
{
  return cats_ac3__live_push_input_v1767(s, NULL, pcm, samples, end, out, capacity, meta);
}
/* v1649: native E-AC-3 7.1 access-unit streaming. MPL-2.0 new code.
 * Each access unit contains an independent 5.1 syncframe followed by a
 * dependent substream 0. WAVE order FL FR FC LFE BL BR SL SR (0x63f).
 * Core surrounds mix side+rear at -3 dB each; dependent four-channel
 * map 0x1a00 replaces the side pair and adds the rear pair.
 * No Atmos, additional programs or coupling.
 * Exact word-clock rates and measured total AU limit; all-or-nothing push.
 */
#define CATS_EAC3_SURROUND_MAX_OUTPUT_V1649 16384u
typedef struct {
  unsigned sample_rate, core_bitrate, dependent_bitrate, blocks, effort, transient, max_au_bytes;
} cats_eac3_surround_config_v1649;
typedef struct {
  cats_ac3_encoder *core,*dependent;
  unsigned max_au_bytes;
} cats_eac3_surround_v1649;
typedef struct {
  size_t bytes, core_bytes[2], dependent_bytes[2], source_frames, access_units, priming_samples, end_padding;
  unsigned count, final_packet;
} cats_eac3_surround_packet_v1649;
static inline void cats_eac3_surround_destroy_v1649(cats_eac3_surround_v1649 *s)
{
  if (s) {
    cats_ac3_encoder_destroy(s->core);
    cats_ac3_encoder_destroy(s->dependent);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_eac3_surround_init_v1649(cats_eac3_surround_v1649 *out, const cats_eac3_surround_config_v1649 *c)
{
  if (!out || !c || c->max_au_bytes > 8192u || (uint64_t)c->core_bitrate + c->dependent_bitrate > 6144000u)return -1;
  cats_eac3_surround_v1649 s;
  memset(&s, 0, sizeof(s));
  cats_ac3_config a = {c->sample_rate, 6, c->core_bitrate}, b = {c->sample_rate, 4u, c->dependent_bitrate};
  cats_ac3_layout al = {7, 1, 31, 31, 0}, bl = {6u, 0, 31, 31, 0};
  if (cats_ac3_encoder_create(&s.core, &a, &al, 1, c->effort, c->blocks, c->transient) ||
      cats_ac3_encoder_create(&s.dependent, &b, &bl, 1, c->effort, c->blocks, c->transient)) {
    cats_eac3_surround_destroy_v1649(&s);
    return -1;
  }
  s.dependent->enhanced = 2; /* private Annex E dependent syntax selector */
  s.max_au_bytes = c->max_au_bytes;
  *out = s;
  return 0;
}
static inline int cats_eac3_surround_set_rates_v1649(cats_eac3_surround_v1649 *s, unsigned core, unsigned dep, unsigned cap)
{
  if (!s || !s->core || !s->dependent || s->core->finished || s->dependent->finished || cap > 8192u || (uint64_t)core + dep > 6144000u)return -1;
  cats_ac3_encoder a = *s->core, b = *s->dependent;
  if (cats_ac3_encoder_set_bitrate(&a, core) || cats_ac3_encoder_set_bitrate(&b, dep))return -1;
  *s->core = a;
  *s->dependent = b;
  s->max_au_bytes = cap;
  return 0;
}
static inline int16_t cats_eac3__mix_v1649(int16_t side, int16_t rear)
{
  int32_t v = ((int32_t)side + rear) * 23170; /* Q15 1/sqrt(2); no signed shift */
  int32_t q = v >= 0 ? (v + 16384) / 32768 : -((-v + 16384) / 32768);
  return (int16_t)cats_ac3__max(-32768, cats_ac3__min(32767, q));
}
static inline int cats_eac3_surround_push_v1649(cats_eac3_surround_v1649 *s, const int16_t *pcm, size_t samples, unsigned end,
    uint8_t *out, size_t capacity, cats_eac3_surround_packet_v1649 *meta)
{
  if (!s || !s->core || !s->dependent || s->core->finished || s->dependent->finished || !out || !meta || end > 1)return -1;
  cats_ac3_encoder a = *s->core, b = *s->dependent;
  size_t fs = a.frame_samples;
  if (samples % 8u || (samples && !pcm) || (!end && samples != fs * 8u) || (end && (samples >= fs * 8u || (!samples && !a.input_samples))))return -1;
  size_t len = samples / 8u;
  unsigned count = 1u+(end && len > fs - 256u);
  int16_t core[1536 * 6], dep[1536 * 4];
  uint8_t staged[CATS_EAC3_SURROUND_MAX_OUTPUT_V1649];
  cats_eac3_surround_packet_v1649 m;
  memset(&m, 0, sizeof(m));
  for (size_t i = 0; i < len; i++) {
    const int16_t *x = pcm + i * 8u;
    int16_t *y = core + i * 6u,*z = dep + i * b.cfg.channels;
    memcpy(y, x, 4 * sizeof(int16_t));
    y[4] = cats_eac3__mix_v1649(x[6], x[4]);
    y[5] = cats_eac3__mix_v1649(x[7], x[5]);
    z[0] = x[6];
    z[1] = x[7];
    z[2] = x[4];
    z[3] = x[5];
  }
  for (unsigned i = 0; i < count; i++) {
    size_t n = 0, k = 0, ca = (size_t)((a.clock + (uint64_t)a.cfg.bitrate * 16u * a.nb) / a.cfg.sample_rate) * 2u,
                         cb = (size_t)((b.clock + (uint64_t)b.cfg.bitrate * 16u * b.nb) / b.cfg.sample_rate) * 2u;
    if (s->max_au_bytes && ca + cb > s->max_au_bytes)return -4;
    if (cats_ac3__adaptive_frame(&a, i ? NULL : core, i ? 0 : len, staged + m.bytes, 4096, &n) || n != ca ||
        cats_ac3__adaptive_frame(&b, i ? NULL : dep, i ? 0 : len, staged + m.bytes + n, 4096, &k) || k != cb)return -4;
    m.core_bytes[i] = n;
    m.dependent_bytes[i] = k;
    m.bytes += n + k;
  }
  if (m.bytes > capacity)return -2;
  if (end) {
    a.finished = b.finished = 1;
    a.stats.end_padding = b.stats.end_padding = a.stats.frames * fs - a.input_samples - 256u;
  }
  m.count = count;
  m.final_packet = end;
  m.source_frames = a.input_samples;
  m.access_units = a.stats.frames;
  m.priming_samples = 256;
  m.end_padding = a.stats.end_padding;
  *s->core = a;
  *s->dependent = b;
  memcpy(out, staged, m.bytes);
  *meta = m;
  return 0;
}
/* v1767: normalized double 7.1 input, with exact side/rear samples in
 * the dependent substream. Downmix uses double Q15 coefficient matching
 * the legacy gain, but without integer rounding. All state commits atomically. */
static inline int cats_eac3_surround_push_f64_v1767(cats_eac3_surround_v1649 *s, const double *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, cats_eac3_surround_packet_v1649 *meta)
{
  if (!s || !s->core || !s->dependent || s->core->finished || s->dependent->finished || !out || !meta || end > 1)return -1;
  cats_ac3_encoder a = *s->core, b = *s->dependent;
  size_t fs = a.frame_samples;
  if (samples % 8u || (samples && !pcm) || (!end && samples != fs * 8u) || (end && (samples >= fs * 8u || (!samples && !a.input_samples))))return -1;
  for (size_t i = 0; i < samples; i++)if (!(pcm[i] >= -1.0 && pcm[i] <= 1.0))return -1;
  size_t len = samples / 8u;
  unsigned count = 1u+(end && len > fs - 256u);
  double core[1536 * 6], dep[1536 * 4];
  uint8_t staged[CATS_EAC3_SURROUND_MAX_OUTPUT_V1649];
  cats_eac3_surround_packet_v1649 m;
  memset(&m, 0, sizeof(m));
  for (size_t i = 0; i < len; i++) {
    const double *x = pcm + i * 8u;
    double *y = core + i * 6u,*z = dep + i * 4u;
    memcpy(y, x, 4 * sizeof(double));
    y[4] = fmax(-1.0, fmin(1.0, (x[6] + x[4]) * (23170.0 / 32768.0)));
    y[5] = fmax(-1.0, fmin(1.0, (x[7] + x[5]) * (23170.0 / 32768.0)));
    z[0] = x[6];
    z[1] = x[7];
    z[2] = x[4];
    z[3] = x[5];
  }
  for (unsigned i = 0; i < count; i++) {
    size_t n = 0, k = 0, ca = (size_t)((a.clock + (uint64_t)a.cfg.bitrate * 16u * a.nb) / a.cfg.sample_rate) * 2u,
                         cb = (size_t)((b.clock + (uint64_t)b.cfg.bitrate * 16u * b.nb) / b.cfg.sample_rate) * 2u;
    if (s->max_au_bytes && ca + cb > s->max_au_bytes)return -4;
    if (cats_ac3__adaptive_frame_input_v1767(&a, NULL, i ? NULL : core, i ? 0 : len, staged + m.bytes, 4096, &n) || n != ca ||
        cats_ac3__adaptive_frame_input_v1767(&b, NULL, i ? NULL : dep, i ? 0 : len, staged + m.bytes + n, 4096, &k) || k != cb)return -4;
    m.core_bytes[i] = n;
    m.dependent_bytes[i] = k;
    m.bytes += n + k;
  }
  if (m.bytes > capacity)return -2;
  if (end) {
    a.finished = b.finished = 1;
    a.stats.end_padding = b.stats.end_padding = a.stats.frames * fs - a.input_samples - 256u;
  }
  m.count = count;
  m.final_packet = end;
  m.source_frames = a.input_samples;
  m.access_units = a.stats.frames;
  m.priming_samples = 256;
  m.end_padding = a.stats.end_padding;
  *s->core = a;
  *s->dependent = b;
  memcpy(out, staged, m.bytes);
  *meta = m;
  return 0;
}
/* v1422: native A/52 AC-3 and E-AC-3 independent-substream decoder.
 * Normative allocation/strategy tables and compatible deterministic dither
 * reference: ATSC A/52:2018 (tables, Annex E) and a seeded lagged-Fibonacci dither.
 * No runtime dependency. DRC/dialogue gain are intentionally not applied. */
typedef struct {
  unsigned sample_rate, channels, acmod, lfe, enhanced, blocks, bsid;
  size_t frame_bytes, frames, samples_per_channel;
  unsigned channel_mask; /* WAVE speaker mask; dual mono has mask 0 */
  size_t coupled_blocks, short_blocks, dithered_coefficients;
  /* v1652: sums over decoded conventional-coupling blocks. */
  size_t coupling_subbands, coupling_bands, merged_blocks, reused_coord_blocks, coord_updates;
  size_t partial_coord_blocks, variable_band_blocks;
} cats_ac3_decode_info;
typedef struct {
  double overlap[6][128];
  uint32_t random[64], random_index;
  unsigned initialized, sample_rate, acmod, lfe, enhanced;
} cats_ac3_decoder;
typedef struct {
  const uint8_t *p;
  size_t at, cap;
  int bad;
} cats_ac3__reader;
static inline unsigned cats_ac3__get(cats_ac3__reader *r, unsigned n)
{
  if (r->bad || n > 24 || r->at > r->cap || n > r->cap - r->at) {
    r->bad = 1;
    return 0;
  }
  unsigned a = 0;
  for (unsigned k = 0; k < n; k++, r->at++)a = (a << 1)|((r->p[r->at/8]>>(7 - r->at % 8)) & 1u);
  return a;
}
static inline void cats_ac3__skip(cats_ac3__reader *r, size_t n)
{
  if (r->bad || r->at > r->cap || n > r->cap - r->at)r->bad = 1;
  else r->at += n;
}

static inline unsigned cats_ac3__mask_ch(unsigned mode, unsigned lfe)
{
  static const unsigned masks[8] = {0, 4, 3, 7, 0x103, 0x107, 0x603, 0x607};
  return mode ? (masks[mode] | (lfe ? 8u : 0)) : 0;
}
/* Parse exact syncframe length without scanning or trusting the payload. */
static inline int cats_ac3_probe_frame(const uint8_t *p, size_t n, cats_ac3_decode_info *info)
{
  static const unsigned rate[3] = {48000, 44100, 32000}, br[19] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640};
  if (!p || !info || n < 7 || p[0] != 0x0b || p[1] != 0x77)return -1;
  cats_ac3_decode_info z;
  memset(&z, 0, sizeof(z));
  cats_ac3__reader r = {p, 16, 56, 0};
  unsigned ri, shift = 0;
  z.bsid = p[5] >> 3;
  if (z.bsid <= 10) {
    cats_ac3__skip(&r, 16);
    ri = cats_ac3__get(&r, 2);
    unsigned code = cats_ac3__get(&r, 6);
    if (ri >= 3 || code >= 38)return -1;
    z.frame_bytes = 2u * ((br[code / 2] * 96000u) / rate[ri] + (ri == 1 && (code & 1u)));
    cats_ac3__skip(&r, 8);
    z.acmod = cats_ac3__get(&r, 3);
    if ((z.acmod & 1u) && z.acmod != 1)cats_ac3__skip(&r, 2);
    if (z.acmod & 4u)cats_ac3__skip(&r, 2);
    if (z.acmod == 2)cats_ac3__skip(&r, 2);
    z.lfe = cats_ac3__get(&r, 1);
    z.blocks = 6;
    shift = z.bsid > 8 ? z.bsid - 8 : 0;
  } else if (z.bsid <= 16) {
    static const unsigned blocks[4] = {1, 2, 3, 6};
    z.enhanced = 1;
    if (cats_ac3__get(&r, 5))return -1; /* independent substream 0 */
    z.frame_bytes = 2u * (1 + cats_ac3__get(&r, 11));
    ri = cats_ac3__get(&r, 2);
    if (ri >= 3)return -1;
    z.blocks = blocks[cats_ac3__get(&r, 2)];
    z.acmod = cats_ac3__get(&r, 3);
    z.lfe = cats_ac3__get(&r, 1);
  } else return -1;
  if (r.bad || z.frame_bytes < 8 || z.frame_bytes > 4096)return -1;
  z.sample_rate = rate[ri] >> shift;
  z.channels = cats_ac3__full(z.acmod) + z.lfe;
  z.channel_mask = cats_ac3__mask_ch(z.acmod, z.lfe);
  z.samples_per_channel = 256 * z.blocks;
  z.frames = 1;
  *info = z;
  return 0;
}
static const uint8_t cats_ac3__default_cpl[18] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1};
typedef struct {
  unsigned start, end, valid;
  uint8_t exp[256], bap[256];
  int mask[50], delta[50];
  unsigned dba;
  int snr, fg;
  int32_t coeff[256];
} cats_ac3__dec_ch;
typedef struct {
  cats_ac3_decode_info info;
  cats_ac3__dec_ch c[7];
  unsigned ri, shift, full, nb, enh, dependent, sw_syntax, dither_syntax, ba_syntax, fg_syntax, dba_syntax, skip_syntax, snr_strategy;
  unsigned strategies[6][7], cpl_exists[6], cpl_use[6], coupled[7], have_coord[7], cpl_size[18], cpl_struct[18], phase[18], nband, phase_use, cpl_on, have_leak;
  int32_t coord[7][18];
  unsigned remat;
  int sd, fd, sg, db, floor, fl, sl;
} cats_ac3__frame;
static inline void cats_ac3__read_ba(cats_ac3__reader *r, cats_ac3__frame *f)
{
  static const int sd[4] = {15, 17, 19, 21}, fd[4] = {63, 83, 103, 123}, sg[4] = {1344, 1240, 1144, 1040}, db[4] = {0, 1792, 2304, 2816}, fl[8] = {752, 688, 624, 560, 496, 368, 240, -2048};
  f->sd = sd[cats_ac3__get(r, 2)] >> f->shift;
  f->fd = fd[cats_ac3__get(r, 2)] >> f->shift;
  f->sg = sg[cats_ac3__get(r, 2)];
  f->db = db[cats_ac3__get(r, 2)];
  f->floor = fl[cats_ac3__get(r, 3)];
}
static inline void cats_ac3__metadata(cats_ac3__reader *r, cats_ac3__frame *f)
{
  unsigned mode = f->info.acmod, programs = mode ? 1 : 2;
  for (unsigned i = 0; i < programs; i++) {
    cats_ac3__skip(r, 5);
    if (cats_ac3__get(r, 1))cats_ac3__skip(r, 8);
    if (!f->enh) {
      if (cats_ac3__get(r, 1))cats_ac3__skip(r, 8);
      if (cats_ac3__get(r, 1))cats_ac3__skip(r, 7);
    }
  }
  if (!f->enh) {
    cats_ac3__skip(r, 2);
    if (cats_ac3__get(r, 1))cats_ac3__skip(r, 14);
    if (cats_ac3__get(r, 1))cats_ac3__skip(r, 14);
  } else {
    if (f->dependent) {
      if (!cats_ac3__get(r, 1)) {
        r->bad = 1;
        return;
      }
      cats_ac3__skip(r, 16);
    }
    if (cats_ac3__get(r, 1)) {
      if (f->dependent) {
        r->bad = 1; /* dependent metadata subset: no mixing metadata */
        return;
      }
      if (mode > 2) {
        cats_ac3__skip(r, 2);
        if (mode & 1u)cats_ac3__skip(r, 6);
        if (mode & 4u)cats_ac3__skip(r, 6);
      }
      if (f->info.lfe && cats_ac3__get(r, 1))cats_ac3__skip(r, 5);
      for (unsigned i = 0; i < programs; i++)if (cats_ac3__get(r, 1))cats_ac3__skip(r, 6);
      if (cats_ac3__get(r, 1))cats_ac3__skip(r, 6);
      unsigned mix = cats_ac3__get(r, 2);
      if (mix == 1)cats_ac3__skip(r, 5);
      else if (mix == 2)cats_ac3__skip(r, 12);
      else if (mix == 3)cats_ac3__skip(r, (cats_ac3__get(r, 5) +2) * 8u);
      if (mode < 2)for (unsigned i = 0; i < programs; i++)if (cats_ac3__get(r, 1))cats_ac3__skip(r, 14);
      if (cats_ac3__get(r, 1))for (unsigned i = 0; i < f->nb; i++)if (f->nb == 1 || cats_ac3__get(r, 1))cats_ac3__skip(r, 5);
    }
    if (cats_ac3__get(r, 1)) {
      cats_ac3__skip(r, 5);
      if (mode == 2)cats_ac3__skip(r, 4);
      if (mode >= 6)cats_ac3__skip(r, 2);
      for (unsigned i = 0; i < programs; i++)if (cats_ac3__get(r, 1))cats_ac3__skip(r, 8);
      cats_ac3__skip(r, 1);
    }
    if (!f->dependent && f->nb != 6)cats_ac3__skip(r, 1);
  }
  if (cats_ac3__get(r, 1))cats_ac3__skip(r, 8u * (1 + cats_ac3__get(r, 6)));
}
static inline int cats_ac3__parse_frame(cats_ac3__reader *r, cats_ac3__frame *f, const cats_ac3_decode_info *info)
{
  memset(f, 0, sizeof(*f));
  f->info = *info;
  f->full = info->channels - info->lfe;
  f->nb = info->blocks;
  f->enh = info->enhanced;
  f->dependent = f->enh && ((r->p[2] >> 6) == 1u);
  f->shift = !f->enh && info->bsid > 8 ? info->bsid - 8 : 0;
  unsigned rate = info->sample_rate << f->shift;
  f->ri = rate == 48000 ? 0 : rate == 44100 ? 1 : 2;
  f->sd = 19 >> f->shift;
  f->fd = 83 >> f->shift;
  f->sg = 1240;
  f->db = 2304;
  f->floor = -2048;
  for (unsigned j = 0; j <= info->channels; j++)f->c[j].fg = 640;
  for (unsigned i = 0; i < 18; i++)f->cpl_struct[i] = cats_ac3__default_cpl[i];
  r->at = 16;
  r->bad = 0;
  if (!f->enh) {
    cats_ac3__skip(r, 16 + 2 + 6 + 5 + 3 + 3);
    if ((info->acmod & 1u) && info->acmod != 1)cats_ac3__skip(r, 2);
    if (info->acmod & 4u)cats_ac3__skip(r, 2);
    if (info->acmod == 2)cats_ac3__skip(r, 2);
    cats_ac3__skip(r, 1);
    f->sw_syntax = f->dither_syntax = f->ba_syntax = f->dba_syntax = f->skip_syntax = 1;
    f->snr_strategy = 2;
  } else cats_ac3__skip(r, 5 + 11 + 2 + 2 + 3 + 1 + 5);
  cats_ac3__metadata(r, f);
  if (f->enh) {
    unsigned explicit_exp = 1, aht = 0, trans, spx_atten;
    if (f->nb == 6) {
      explicit_exp = cats_ac3__get(r, 1);
      aht = cats_ac3__get(r, 1);
    }
    f->snr_strategy = cats_ac3__get(r, 2);
    trans = cats_ac3__get(r, 1);
    f->sw_syntax = cats_ac3__get(r, 1);
    f->dither_syntax = cats_ac3__get(r, 1);
    f->ba_syntax = cats_ac3__get(r, 1);
    f->fg_syntax = cats_ac3__get(r, 1);
    f->dba_syntax = cats_ac3__get(r, 1);
    f->skip_syntax = cats_ac3__get(r, 1);
    spx_atten = cats_ac3__get(r, 1);
    if (f->snr_strategy == 3 || trans || spx_atten)return -1;
    unsigned num_cpl = 0;
    if (info->acmod > 1)for (unsigned b = 0; b < f->nb; b++) {
        f->cpl_exists[b] = !b || cats_ac3__get(r, 1);
        f->cpl_use[b] = f->cpl_exists[b] ? cats_ac3__get(r, 1) : f->cpl_use[b - 1];
        num_cpl += f->cpl_use[b];
      }
    if (explicit_exp) {
      for (unsigned b = 0; b < f->nb; b++)for (unsigned j = !f->cpl_use[b]; j <= f->full; j++)f->strategies[b][j] = cats_ac3__get(r, 2);
    } else for (unsigned j = !num_cpl; j <= f->full; j++) {
        unsigned code = cats_ac3__get(r, 5);
        for (unsigned b = 0; b < 6; b++)f->strategies[b][j] = cats_ac3__frame_expstr[code][b];
      }
    if (info->lfe)for (unsigned b = 0; b < f->nb; b++)f->strategies[b][info->channels] = cats_ac3__get(r, 1);
    if (!f->dependent && (f->nb == 6 || cats_ac3__get(r, 1)))cats_ac3__skip(r, 5u * f->full);
    if (aht) {
      for (unsigned j = num_cpl == 6 ? 0u : 1u; j <= info->channels; j++) {
        unsigned use = 1;
        for (unsigned b = 1; b < 6; b++)if (f->strategies[b][j] || (!j && f->cpl_exists[b]))use = 0;
        if (use && cats_ac3__get(r, 1))return -1;
      }
    }
    if (!f->snr_strategy) {
      int snr = (int)cats_ac3__get(r, 10);
      for (unsigned j = 0; j <= info->channels; j++)f->c[j].snr = snr;
    }
    if (f->nb > 1 && cats_ac3__get(r, 1)) {
      unsigned v = (unsigned)info->frame_bytes - 2, lg = 0;
      while (v > 1) {
        lg++;
        v >>= 1;
      }
      cats_ac3__skip(r, (f->nb - 1) * (4u+lg));
    }
  }
  return r->bad ? -1 : 0;
}
static inline int cats_ac3__coupling(cats_ac3__reader *r, cats_ac3__frame *f, unsigned b)
{
  unsigned fresh = f->enh ? f->cpl_exists[b] : cats_ac3__get(r, 1);
  if (!b && !f->enh && !fresh)return -1;
  if (fresh) {
    f->cpl_on = f->enh ? f->cpl_use[b] : cats_ac3__get(r, 1);
    if (f->cpl_on) {
      if (f->info.acmod < 2 || (f->enh && cats_ac3__get(r, 1)))return -1;
      unsigned count = 0;
      for (unsigned j = 1; j <= f->full; j++) {
        unsigned v = f->enh && f->info.acmod == 2 ? 1 : cats_ac3__get(r, 1);
        if (v != f->coupled[j])f->have_coord[j] = 0;
        f->coupled[j] = v;
        count += v;
      }
      if (count < 2)return -1;
      f->phase_use = f->info.acmod == 2 ? cats_ac3__get(r, 1) : 0;
      unsigned a = cats_ac3__get(r, 4), z = cats_ac3__get(r, 4) +3;
      if (z > 18 || a >= z)return -1;
      unsigned start = 37 + 12 * a, end = 37 + 12 * z;
      if (start != f->c[0].start || end != f->c[0].end)f->c[0].valid = 0;
      f->c[0].start = start;
      f->c[0].end = end;
      if (!f->enh || cats_ac3__get(r, 1))for (unsigned i = a + 1; i < z; i++)f->cpl_struct[i] = cats_ac3__get(r, 1);
      f->nband = 1;
      f->cpl_size[0] = 12;
      for (unsigned i = a + 1; i < z; i++) {
        if (f->cpl_struct[i])f->cpl_size[f->nband - 1] += 12;
        else f->cpl_size[f->nband++] = 12;
      }
    } else {
      memset(f->coupled, 0, sizeof(f->coupled));
      memset(f->have_coord, 0, sizeof(f->have_coord));
      f->have_leak = 0;
      f->phase_use = 0;
      f->c[0].valid = 0;
    }
  }
  if (f->cpl_on) {
    unsigned any = 0, updates = 0, members = 0;
    for (unsigned j = 1; j <= f->full; j++)if (f->coupled[j]) {
        members++;
        unsigned update = (f->enh && !f->have_coord[j]) || cats_ac3__get(r, 1);
        if (update) {
          unsigned master = 3 * cats_ac3__get(r, 2);
          for (unsigned i = 0; i < f->nband; i++) {
            unsigned e = cats_ac3__get(r, 4), m = cats_ac3__get(r, 4);
            f->coord[j][i] = (int32_t)((e == 15 ? m << 22:(m+16)<<21) >> (e + master));
          }
          f->have_coord[j] = 1;
          any = 1;
          updates++;
          f->info.coord_updates++;
        } else if (!f->have_coord[j])return -1;
      }
    if (f->info.acmod == 2 && any)for (unsigned i = 0; i < f->nband; i++)f->phase[i] = f->phase_use ? cats_ac3__get(r, 1) : 0;
    unsigned sub = (f->c[0].end - f->c[0].start) / 12;
    f->info.coupling_subbands += sub;
    f->info.coupling_bands += f->nband;
    f->info.merged_blocks += f->nband < sub;
    f->info.reused_coord_blocks += !any;
    f->info.partial_coord_blocks += updates > 0 && updates < members;
    unsigned variable = 0;
    for (unsigned i = 1; i < f->nband; i++)if (f->cpl_size[i] > f->cpl_size[0] || (i + 1 < f->nband&&f->cpl_size[i] != f->cpl_size[0]))variable = 1;
    f->info.variable_band_blocks += variable;
  }
  return r->bad ? -1 : 0;
}
static inline int cats_ac3__get_exps(cats_ac3__reader *r, cats_ac3__dec_ch *c, unsigned strategy, unsigned kind)
{
  if (!strategy)return c->valid ? 0 : -1;
  unsigned step = 1u << (strategy-1), start=c->start, end = c->end;
  if (end > 253 || start >= end || strategy > 3)return -1;
  int e = (int)cats_ac3__get(r, 4) * (kind == 0 ? 2 : 1);
  if (e > 24)return -1;
  unsigned pos = start, groups = kind == 0 ? (end - start) / (3 * step) : (end + 3 * step - 4) / (3 * step);
  if (kind != 0)c->exp[pos++] = (uint8_t)e;
  for (unsigned g = 0; g < groups; g++) {
    unsigned v = cats_ac3__get(r, 7);
    if (v >= 125)return -1;
    for (unsigned j = 0; j < 3; j++) {
      unsigned base = j == 0 ? 25 : j == 1 ? 5 : 1;
      e += (int)(v / base % 5) -2;
      if (e < 0 || e > 24)return -1;
      for (unsigned k = 0; k < step; k++) {
        if (pos < 256)c->exp[pos] = (uint8_t)e;
        pos++;
      }
    }
  }
  if (pos < end)return -1;
  if (kind == 1)cats_ac3__skip(r, 2);
  c->valid = 1;
  return r->bad ? -1 : 0;
}
/* General A/52 bit allocation. The legacy encoder has a specialized version
 * of this calculation for its fixed allocation parameters. */
static inline unsigned cats_ac3__band_at(unsigned k)
{
  unsigned b = 0;
  while (b < 49 && cats_ac3__band[b + 1] <= k)b++;
  return b;
}
static inline int cats_ac3__dec_alloc(cats_ac3__frame *f, unsigned j)
{
  cats_ac3__dec_ch *c = &f->c[j];
  if (!c->valid || c->start >= c->end || c->end > 253)return -1;
  int bp[50] = {0}, exc[50] = {0}, fast = 0, slow = 0, low = 0;
  unsigned first = cats_ac3__band_at(c->start), last = cats_ac3__band_at(c->end - 1) +1, begin = first;
  for (unsigned b = first; b < last; b++) {
    unsigned k = cats_ac3__band[b] > c->start ? cats_ac3__band[b] : c->start, end = cats_ac3__band[b + 1] < c->end ? cats_ac3__band[b + 1] : c->end;
    int v = 3072 - 128 * c->exp[k++];
    for (; k < end; k++) {
      int q = 3072 - 128 * c->exp[k];
      v = cats_ac3__max(v, q) + cats_ac3__lat[cats_ac3__min(abs(v - q) / 2, 255)];
    }
    bp[b] = v;
  }
  if (!first) {
    for (unsigned b = 0; b < 2; b++) {
      low = cats_ac3__low(low, bp[b], bp[b + 1], (int)b);
      exc[b] = bp[b] - c->fg - low;
    }
    begin = 7;
    for (unsigned b = 2; b < 7; b++) {
      if (b + 1 < last)low = cats_ac3__low(low, bp[b], bp[b + 1], (int)b);
      fast = bp[b] - c->fg;
      slow = bp[b] - f->sg;
      exc[b] = fast - low;
      if (b + 1 < last && bp[b] <= bp[b + 1]) {
        begin = b + 1;
        break;
      }
    }
    for (unsigned b = begin; b < last && b < 22; b++) {
      if (b + 1 < last)low = cats_ac3__low(low, bp[b], bp[b + 1], (int)b);
      fast = cats_ac3__max(fast - f->fd, bp[b] - c->fg);
      slow = cats_ac3__max(slow - f->sd, bp[b] - f->sg);
      exc[b] = cats_ac3__max(fast - low, slow);
    }
    begin = 22;
  } else {
    fast = f->fl * 256 + 768;
    slow = f->sl * 256 + 768;
  }
  for (unsigned b = begin; b < last; b++) {
    fast = cats_ac3__max(fast - f->fd, bp[b] - c->fg);
    slow = cats_ac3__max(slow - f->sd, bp[b] - f->sg);
    exc[b] = cats_ac3__max(fast, slow);
  }
  memset(c->bap, 0, sizeof(c->bap));
  if (!c->snr)return 0;
  int snr = (c->snr - 240) * 4;
  for (unsigned b = first; b < last; b++) {
    int m = cats_ac3__max(exc[b] + cats_ac3__max(0, f->db - bp[b]) / 4, 16 * cats_ac3__hth[f->ri][b >> f->shift]) + c->delta[b];
    m = (cats_ac3__max(0, m - snr - f->floor) & 0x1fe0) + f->floor;
    for (unsigned k = cats_ac3__band[b] > c->start ? cats_ac3__band[b] : c->start; k < c->end && k < cats_ac3__band[b+1]; k++)c->bap[k] = cats_ac3__baptab[cats_ac3__min(63, cats_ac3__max(0, 3072 - 128 * c->exp[k] - m) / 32)];
  }
  return 0;
}
/* Integer Q23 reconstruction mirrors the 24-bit mantissa precision.
 * Fixed deterministic dither generator uses the FFmpeg-compatible seed-zero
 * lagged Fibonacci sequence, not a dependency on libavutil. */
static const uint32_t cats_ac3__rng_seed[64] = {UINT32_C(0x00000000), UINT32_C(0x00000000), UINT32_C(0x00000000), UINT32_C(0x00000000), UINT32_C(0x00000000), UINT32_C(0x00000000), UINT32_C(0x00000000), UINT32_C(0x00000000), UINT32_C(0x3b376b5e), UINT32_C(0xf56be763), UINT32_C(0xcba2a7fc), UINT32_C(0x9751b2c7), UINT32_C(0x5b1fe69a), UINT32_C(0x860b05af), UINT32_C(0x2b2650ca), UINT32_C(0x92a97fb0), UINT32_C(0x7315e8eb), UINT32_C(0x8b6287a3), UINT32_C(0x2ddbd8b3), UINT32_C(0x1d098ca2), UINT32_C(0x6a65b478), UINT32_C(0xc9b22db4), UINT32_C(0x9637fbcf), UINT32_C(0xd4427934), UINT32_C(0xb390e2b5), UINT32_C(0x92a84d32), UINT32_C(0x2110b086), UINT32_C(0x25a9182f), UINT32_C(0x239295f1), UINT32_C(0xc6f846f7), UINT32_C(0x5c5b3a51), UINT32_C(0xe6a7ba34), UINT32_C(0xd6597325), UINT32_C(0xa537e3df), UINT32_C(0xcb80e534), UINT32_C(0xeaecf2dc), UINT32_C(0x9bbb6bd1), UINT32_C(0x2ea8bd11), UINT32_C(0x8c06ce60), UINT32_C(0x6859af1d), UINT32_C(0xf159f64e), UINT32_C(0xc213bd06), UINT32_C(0x2a5d7785), UINT32_C(0xe621dc54), UINT32_C(0xb8cb9a8e), UINT32_C(0xe6a491f8), UINT32_C(0x85d7df25), UINT32_C(0x917d9aee), UINT32_C(0xb156c513), UINT32_C(0x5bd929dd), UINT32_C(0xf6a9dab1), UINT32_C(0xc3ec5f2a), UINT32_C(0x5215230d), UINT32_C(0xe2b677d7), UINT32_C(0x701e36e7), UINT32_C(0x5405e2c7), UINT32_C(0xddcb3ae2), UINT32_C(0x95b866ea), UINT32_C(0x1eb13c9a), UINT32_C(0x346646c2), UINT32_C(0x8ba48526), UINT32_C(0xb325e9bf), UINT32_C(0x29f07d49), UINT32_C(0xc986cf38)};
static inline void cats_ac3_decoder_init(cats_ac3_decoder *d)
{
  if (d) {
    memset(d, 0, sizeof(*d));
    memcpy(d->random, cats_ac3__rng_seed, sizeof(d->random));
  }
}
static inline int32_t cats_ac3__noise(cats_ac3_decoder *d)
{
  unsigned i = d->random_index++ & 63u;
  uint32_t u = d->random[(i + 40) & 63u] + d->random[(i + 9) & 63u];
  d->random[i] = u;
  return (int32_t)((((u >> 8) * 181u) >> 8)) - 5931008;
}
static inline int32_t cats_ac3__floor_shift(int64_t x, unsigned n)
{
  int64_t div = INT64_C(1) << n;
  return (int32_t)(x >= 0 ? x / div : -((-x + div - 1) / div));
}
typedef struct {
  unsigned value[3], left[3];
} cats_ac3__groups;
static inline int cats_ac3__coeffs(cats_ac3__reader *r, cats_ac3__dec_ch *c, cats_ac3__groups *g, cats_ac3_decoder *d, unsigned dither, size_t *noise)
{
  static const unsigned lev[6] = {0, 3, 5, 7, 11, 15};
  memset(c->coeff, 0, sizeof(c->coeff));
  for (unsigned k = c->start; k < c->end; k++) {
    unsigned bap = c->bap[k];
    int32_t v = 0;
    if (!bap) {
      if (dither) {
        v = cats_ac3__noise(d);
        (*noise)++;
      }
    } else if (bap <= 5) {
      unsigned q;
      if (bap == 1 || bap == 2 || bap == 4) {
        unsigned t = bap == 4 ? 2 : bap - 1, n = t == 2 ? 2 : 3, base = lev[bap], power = 1;
        if (!g->left[t]) {
          g->value[t] = cats_ac3__get(r, t == 0 ? 5 : 7);
          g->left[t] = n;
          unsigned lim = 1;
          for (unsigned h = 0; h < n; h++)lim *= base;
          if (g->value[t] >= lim)return -1;
        }
        for (unsigned h = 1; h < g->left[t]; h++)power *= base;
        q = g->value[t] / power % base;
        g->left[t]--;
      } else {
        q = cats_ac3__get(r, cats_ac3__bits[bap]);
        if (q >= lev[bap])return -1;
      }
      v = (int32_t)(((int64_t)(2 * (int)q + 1 - (int)lev[bap]) * 8388608) / lev[bap]);
    } else {
      unsigned n = cats_ac3__bits[bap], q = cats_ac3__get(r, n), half = 1u << (n - 1);
      int s = q >= half ? (int)q - (int)(2 * half) : (int)q;
      v = (int32_t)(s * (int)(1u << (24 - n)));
    }
    c->coeff[k] = cats_ac3__floor_shift(v, c->exp[k]);
  }
  return r->bad ? -1 : 0;
}
/* Direct middle-half IMDCT; cosine recurrence avoids a per-sample FFT plan
 * or external transform library. Long/short blocks share the same KBD OLA. */
static inline void cats_ac3__middle(const int32_t *c, unsigned stride, unsigned N, double *x)
{
  const double pi = 3.14159265358979323846;
  for (unsigned n = 0; n < N; n++) {
    double a = pi / N * (n + N + 0.5), z = cos(a), prev = cos(-a * 0.5), cur = prev, sum = 0;
    /* cos(a*(k+0.5)): cos(-a/2) == cos(a/2). */
    for (unsigned k = 0; k < N; k++) {
      sum += c[k * stride] * cur;
      double next = 2 * z * cur - prev;
      prev = cur;
      cur = next;
    }
    x[n] = -sum / 4194304.0;
  }
}
static inline void cats_ac3__synth(cats_ac3_decoder *d, unsigned j, const int32_t *c, unsigned short_block, const double win[512], double *out, unsigned channels, unsigned map)
{
  double x[256];
  if (short_block) {
    cats_ac3__middle(c, 2, 128, x);
    cats_ac3__middle(c + 1, 2, 128, x + 128);
  } else cats_ac3__middle(c, 1, 256, x);
  for (unsigned k = 0; k < 128; k++) {
    out[k * channels + map] = (d->overlap[j][k] * win[255 - k] - x[127 - k] * win[k]);
    out[(255 - k)*channels + map] = (d->overlap[j][k] * win[k] + x[127 - k] * win[255 - k]);
  }
  memcpy(d->overlap[j], x + 128, 128 * sizeof(double));
}

static inline int cats_ac3__decode_block(cats_ac3__reader *r, cats_ac3__frame *f, cats_ac3_decoder *d, unsigned b, const double win[512], double *out)
{
  unsigned ch = f->info.channels, mode = f->info.acmod, sw[7] = {0}, dither[7] = {0};
  for (unsigned j = 1; j <= f->full; j++)sw[j] = f->sw_syntax ? cats_ac3__get(r, 1) : 0;
  for (unsigned j = 1; j <= f->full; j++)dither[j] = f->dither_syntax ? cats_ac3__get(r, 1) : 1;
  for (unsigned i = 0; i < (mode ? 1u : 2u); i++)if (cats_ac3__get(r, 1))cats_ac3__skip(r, 8);
  if (f->enh && (!b || cats_ac3__get(r, 1)) && cats_ac3__get(r, 1))return -1; /* SPX not supported */
  if (cats_ac3__coupling(r, f, b))return -1;
  if (mode == 2) {
    unsigned fresh = (f->enh && !b) || cats_ac3__get(r, 1);
    if (fresh) {
      unsigned count = 4;
      if (f->cpl_on && f->c[0].start <= 61)count -= 1 + (f->c[0].start == 37);
      f->remat = 0;
      for (unsigned s = 0; s < count; s++)f->remat |= cats_ac3__get(r, 1) << (3 - s);
    } else if (!b)return -1;
  }
  unsigned first = !f->cpl_on;
  if (f->cpl_on)f->info.coupled_blocks++;
  if (!f->enh)for (unsigned j = first; j <= ch; j++)f->strategies[b][j] = cats_ac3__get(r, 2 - (f->info.lfe && j == ch));
  for (unsigned j = 1; j <= f->full; j++)if (f->strategies[b][j]) {
      f->c[j].start = 0;
      if (f->coupled[j])f->c[j].end = f->c[0].start;
      else {
        unsigned bw = cats_ac3__get(r, 6);
        if (bw > 60)return -1;
        f->c[j].end = 73 + 3 * bw;
      }
    } else if (!f->c[j].valid || (f->coupled[j] && f->c[j].end != f->c[0].start))return -1;
  if (f->info.lfe) {
    f->c[ch].start = 0;
    f->c[ch].end = 7;
  }
  for (unsigned j = first; j <= ch; j++)if (cats_ac3__get_exps(r, &f->c[j], f->strategies[b][j], !j ? 0u : (f->info.lfe && j == ch ? 2u : 1u)))return -1;
  if (f->ba_syntax) {
    if (cats_ac3__get(r, 1))cats_ac3__read_ba(r, f);
    else if (!b)return -1;
  }
  if ((!f->enh || !b) && f->snr_strategy) {
    if (cats_ac3__get(r, 1)) {
      int coarse = (int)cats_ac3__get(r, 6) * 16, off = 0;
      for (unsigned j = first; j <= ch; j++) {
        if (j == first || f->snr_strategy == 2)off = coarse + (int)cats_ac3__get(r, 4);
        f->c[j].snr = off;
        if (!f->enh)f->c[j].fg = 128 * (1 + (int)cats_ac3__get(r, 3));
      }
    } else if (!b)return -1;
  }
  if (f->fg_syntax && cats_ac3__get(r, 1))for (unsigned j = first; j <= ch; j++)f->c[j].fg = 128 * (1 + (int)cats_ac3__get(r, 3));
  if (f->enh && !f->dependent && cats_ac3__get(r, 1))cats_ac3__skip(r, 10);
  if (f->cpl_on) {
    if ((f->enh && !f->have_leak) || cats_ac3__get(r, 1)) {
      f->fl = (int)cats_ac3__get(r, 3);
      f->sl = (int)cats_ac3__get(r, 3);
      f->have_leak = 1;
    } else if (!f->have_leak)return -1;
  }
  if (f->dba_syntax && cats_ac3__get(r, 1)) {
    for (unsigned j = first; j <= f->full; j++) {
      unsigned a = cats_ac3__get(r, 2);
      if (a == 3 || (!b && !a))return -1;
      f->c[j].dba = a;
    }
    for (unsigned j = first; j <= f->full; j++) {
      cats_ac3__dec_ch *c = &f->c[j];
      if (c->dba == 2)memset(c->delta, 0, sizeof(c->delta));
      else if (c->dba == 1) {
        memset(c->delta, 0, sizeof(c->delta));
        unsigned n = 1 + cats_ac3__get(r, 3), pos = cats_ac3__band_at(c->start);
        for (unsigned s = 0; s < n; s++) {
          pos += cats_ac3__get(r, 5);
          unsigned count = cats_ac3__get(r, 4), value = cats_ac3__get(r, 3);
          if (pos >= 50 || count > 50 - pos)return -1;
          int delta = (value >= 4 ? (int)value - 3 : (int)value - 4) * 128;
          for (unsigned k = 0; k < count; k++)c->delta[pos++] = delta;
        }
      }
    }
  }
  for (unsigned j = first; j <= ch; j++)if (cats_ac3__dec_alloc(f, j))return -1;
  if (f->skip_syntax && cats_ac3__get(r, 1))cats_ac3__skip(r, 8u * cats_ac3__get(r, 9));
  if (r->bad)return -1;
  cats_ac3__groups g;
  memset(&g, 0, sizeof(g));
  unsigned got = 0;
  for (unsigned j = 1; j <= ch; j++) {
    if (cats_ac3__coeffs(r, &f->c[j], &g, d, dither[j], &f->info.dithered_coefficients))return -1;
    if (f->coupled[j] && !got) {
      if (cats_ac3__coeffs(r, &f->c[0], &g, d, 1, &f->info.dithered_coefficients))return -1;
      got = 1;
    }
    if (f->coupled[j]) {
      unsigned k = f->c[0].start;
      for (unsigned s = 0; s < f->nband; s++)for (unsigned i = 0; i < f->cpl_size[s]; i++, k++) {
          if (k >= f->c[0].end)return -1;
          int32_t v = f->c[0].bap[k] || dither[j] ? cats_ac3__floor_shift((int64_t)f->c[0].coeff[k] * f->coord[j][s], 23) : 0;
          f->c[j].coeff[k] = (j == 2 && f->phase[s]) ? -v : v;
        }
    }
  }
  if (mode == 2) {
    unsigned end = f->c[1].end < f->c[2].end ? f->c[1].end : f->c[2].end;
    for (unsigned s = 0; s < 4; s++)if (f->remat & (1u << (3 - s)))for (unsigned k = cats_ac3__remat[s]; k < end && k < cats_ac3__remat[s + 1]; k++) {
          int32_t a = f->c[1].coeff[k], v = f->c[2].coeff[k];
          f->c[1].coeff[k] = a + v;
          f->c[2].coeff[k] = a - v;
        }
  }
  for (unsigned j = 1; j <= ch; j++) {
    f->info.short_blocks += sw[j];
    cats_ac3__synth(d, j - 1, f->c[j].coeff, sw[j], win, out, ch, cats_ac3__wave_index(mode, f->info.lfe, j - 1));
  }
  return r->bad ? -1 : 0;
}
/* One complete CRC-checked syncframe. On failure state/output/info are not
 * modified. Call init once, then maintain decoder across adjacent frames. */
static inline int cats_ac3__decode_frame_pcm(cats_ac3_decoder *state, const uint8_t *p, size_t n, float *pcm, int32_t *integer, unsigned bits, size_t pcm_capacity, cats_ac3_decode_info *info, const cats_ac3_decode_info *parsed)
{
  if (!state || !p || (!pcm && !integer) || !parsed)return -1;
  cats_ac3_decode_info z = *parsed;
  if (n != z.frame_bytes || pcm_capacity < z.samples_per_channel * z.channels)return -1;
  if (z.enhanced) {
    if (cats_ac3__crc(0, p + 2, n - 2))return -1;
  } else {
    size_t cut = (n / 4 + n / 16) * 2;
    if (cut < 4 || cats_ac3__crc(0, p + 2, cut - 2) || cats_ac3__crc(0, p + cut, n - cut))return -1;
  }
  cats_ac3_decoder d = *state;
  if (!d.initialized) {
    cats_ac3_decoder_init(&d);
    d.initialized = 1;
    d.sample_rate = z.sample_rate;
    d.acmod = z.acmod;
    d.lfe = z.lfe;
    d.enhanced = z.enhanced;
  } else if (d.sample_rate != z.sample_rate || d.acmod != z.acmod || d.lfe != z.lfe || d.enhanced != z.enhanced)return -1;
  cats_ac3__frame f;
  cats_ac3__reader r = {p, 0, n * 8 - 16, 0};
  if (cats_ac3__parse_frame(&r, &f, &z))return -1;
  double win[512];
  double tmp[1536 * 6];
  cats_ac3__window(win);
  for (unsigned b = 0; b < z.blocks; b++)if (cats_ac3__decode_block(&r, &f, &d, b, win, tmp + b * 256 * z.channels))return -1;
  size_t count = z.samples_per_channel * z.channels;
  if (integer) {
    const double scale = ldexp(1.0, (int)bits - 1);
    for (size_t i = 0; i < count; i++) {
      /* Preserve legacy S16 rounding. Higher widths use the overlap sum directly. */
      double v = bits == 16 ? (double)(float)tmp[i] : tmp[i];
      double q = floor(v * scale + 0.5);
      integer[i] = (int32_t)(q >= scale ? scale - 1 : q < -scale ? -scale : q == q ? q : 0);
    }
  } else {
    for (size_t i = 0; i < count; i++) pcm[i] = (float)tmp[i];
  }
  *state = d;
  if (info) * info = f.info;
  return 0;
}
static inline int cats_ac3__decode_frame_info_v1649(cats_ac3_decoder *state, const uint8_t *p, size_t n, float *pcm, size_t pcm_capacity, cats_ac3_decode_info *info, const cats_ac3_decode_info *parsed)
{
  return cats_ac3__decode_frame_pcm(state, p, n, pcm, NULL, 0, pcm_capacity, info, parsed);
}
static inline int cats_ac3_decode_frame(cats_ac3_decoder *state, const uint8_t *p, size_t n, float *pcm, size_t pcm_capacity, cats_ac3_decode_info *info)
{
  cats_ac3_decode_info z;
  if (cats_ac3_probe_frame(p, n, &z))return -1;
  return cats_ac3__decode_frame_info_v1649(state, p, n, pcm, pcm_capacity, info, &z);
}
/* Strict dependent subset: single dependent substream 0, side replacement
 * plus rear pair, full rates, explicit channel map. */
static inline int cats_eac3__probe_dep_v1649(const uint8_t *p, size_t n, cats_ac3_decode_info *info, unsigned *map)
{
  static const unsigned rates[3] = {48000, 44100, 32000}, blocks[4] = {1, 2, 3, 6};
  if (!p || !info || !map || n < 9 || p[0] != 0x0b || p[1] != 0x77)return -1;
  cats_ac3__reader r = {p, 16, n > 4096u ? 32768u : n * 8u, 0};
  cats_ac3_decode_info z;
  memset(&z, 0, sizeof z);
  if (cats_ac3__get(&r, 5) != 8u)return -1;
  z.frame_bytes = 2u * (1u+cats_ac3__get(&r, 11));
  unsigned ri = cats_ac3__get(&r, 2);
  z.blocks = blocks[cats_ac3__get(&r, 2)];
  z.acmod = cats_ac3__get(&r, 3);
  z.lfe = cats_ac3__get(&r, 1);
  z.bsid = cats_ac3__get(&r, 5);
  if (ri >= 3 || z.lfe || z.bsid < 11 || z.bsid > 16 || z.acmod != 6 || z.frame_bytes < 12 || z.frame_bytes > n)return -1;
  r.cap = z.frame_bytes * 8u-16u;
  cats_ac3__skip(&r, 5);
  if (cats_ac3__get(&r, 1))cats_ac3__skip(&r, 8);
  if (!cats_ac3__get(&r, 1))return -1;
  unsigned m = cats_ac3__get(&r, 16);
  if (r.bad || m != 0x1a00u)return -1;
  z.sample_rate = rates[ri];
  z.enhanced = 1;
  z.channels = cats_ac3__full(z.acmod);
  z.samples_per_channel = 256u * z.blocks;
  z.frames = 1;
  z.channel_mask = 0x630u;
  *info = z;
  *map = m;
  return 0;
}
typedef struct {
  cats_ac3_decoder core, dependent;
  unsigned map;
} cats_eac3_surround_decoder_v1649;
typedef struct {
  size_t core_bytes, dependent_bytes, bytes, samples_per_channel;
  unsigned sample_rate, blocks, channel_mask, dependent_map;
} cats_eac3_surround_info_v1649;
static inline void cats_eac3_surround_decoder_init_v1649(cats_eac3_surround_decoder_v1649 *s)
{
  if (s) {
    memset(s, 0, sizeof(*s));
    cats_ac3_decoder_init(&s->core);
    cats_ac3_decoder_init(&s->dependent);
  }
}
/* Probe exactly one pair at the start of a byte range; return pair size.
 * Only the explicitly supported maps and matched sample clocks are accepted. */
static inline int cats_eac3_surround_probe_v1649(const uint8_t *p, size_t n, cats_eac3_surround_info_v1649 *info)
{
  cats_ac3_decode_info a, b;
  unsigned map;
  if (!info || cats_ac3_probe_frame(p, n, &a) || !a.enhanced || a.acmod != 7 || !a.lfe || a.frame_bytes >= n ||
      cats_eac3__probe_dep_v1649(p + a.frame_bytes, n - a.frame_bytes, &b, &map) || a.sample_rate != b.sample_rate || a.blocks != b.blocks)return -1;
  cats_eac3_surround_info_v1649 m = {a.frame_bytes, b.frame_bytes, a.frame_bytes + b.frame_bytes, a.samples_per_channel, a.sample_rate, a.blocks, 0x63fu, map};
  *info = m;
  return 0;
}
/* Decode a complete access unit; preserve both overlap histories and publish
 * PCM in WAVE order FL FR FC LFE BL BR SL SR. No gain metadata applied. */
static inline int cats_eac3_surround_decode_v1649(cats_eac3_surround_decoder_v1649 *s, const uint8_t *p, size_t n, float *pcm, size_t capacity, cats_eac3_surround_info_v1649 *info)
{
  cats_eac3_surround_info_v1649 m;
  cats_ac3_decode_info a, b;
  unsigned map;
  if (!s || !pcm || cats_eac3_surround_probe_v1649(p, n, &m) || m.bytes != n || capacity < m.samples_per_channel * 8u ||
      (s->map && s->map != m.dependent_map) || cats_ac3_probe_frame(p, n, &a) || cats_eac3__probe_dep_v1649(p + m.core_bytes, m.dependent_bytes, &b, &map))return -1;
  cats_eac3_surround_decoder_v1649 d = *s;
  float x[1536 * 6], y[1536 * 4];
  if (cats_ac3__decode_frame_info_v1649(&d.core, p, m.core_bytes, x, 1536u * 6u, NULL, &a) ||
      cats_ac3__decode_frame_info_v1649(&d.dependent, p + m.core_bytes, m.dependent_bytes, y, 1536u * 4u, NULL, &b))return -1;
  for (size_t i = 0; i < m.samples_per_channel; i++) {
    float *z = pcm + i * 8u;
    const float *u = x + i * 6u,*v = y + i * b.channels;
    memcpy(z, u, 4 * sizeof(float));
    z[4] = v[2];
    z[5] = v[3];
    z[6] = v[0];
    z[7] = v[1];
  }
  d.map = map;
  *s = d;
  if (info) * info = m;
  return 0;
}
/* Strict contiguous syncframes; bounded allocation and atomic publication. */
static inline int cats_ac3__decode_pcm(const uint8_t *p, size_t n, size_t max_pcm_bytes, float **out, int32_t **integer, unsigned bits, size_t *samples, cats_ac3_decode_info *info)
{
  if (!p || !n || (!out && !integer) || !samples || !max_pcm_bytes)return -1;
  const size_t stride = integer ? sizeof(int32_t) : sizeof(float);
  size_t at = 0, count = 0, frames = 0;
  cats_ac3_decode_info z, first;
  memset(&first, 0, sizeof(first));
  while (at < n) {
    if (cats_ac3_probe_frame(p + at, n - at, &z) || z.frame_bytes > n - at)return -1;
    if (!frames)first = z;
    else if (first.sample_rate != z.sample_rate || first.acmod != z.acmod || first.lfe != z.lfe || first.enhanced != z.enhanced)return -1;
    size_t need = z.samples_per_channel * z.channels;
    if (count > max_pcm_bytes / stride || need > max_pcm_bytes / stride - count)return -1;
    count += need;
    frames++;
    at += z.frame_bytes;
  }
  void *data = malloc(count * stride);
  if (!data)return -1;
  cats_ac3_decoder d;
  cats_ac3_decoder_init(&d);
  at = 0;
  size_t pos = 0;
  first.coupled_blocks = first.short_blocks = first.dithered_coefficients = 0;
  while (at < n) {
    if (cats_ac3_probe_frame(p + at, n - at, &z) || cats_ac3__decode_frame_pcm(&d, p + at, z.frame_bytes,
        integer ? NULL : (float *)data + pos, integer ? (int32_t *)data + pos : NULL, bits, count - pos, &z, &z)) {
      free(data);
      return -1;
    }
    pos += z.samples_per_channel * z.channels;
    at += z.frame_bytes;
    first.coupled_blocks += z.coupled_blocks;
    first.short_blocks += z.short_blocks;
    first.dithered_coefficients += z.dithered_coefficients;
    first.coupling_subbands += z.coupling_subbands;
    first.coupling_bands += z.coupling_bands;
    first.merged_blocks += z.merged_blocks;
    first.reused_coord_blocks += z.reused_coord_blocks;
    first.coord_updates += z.coord_updates;
    first.partial_coord_blocks += z.partial_coord_blocks;
    first.variable_band_blocks += z.variable_band_blocks;
  }
  first.frames = frames;
  first.frame_bytes = n;
  first.samples_per_channel = count / first.channels;
  if (integer) *integer = (int32_t *)data;
  else *out = (float *)data;
  *samples = count;
  if (info) * info = first;
  return 0;
}
static inline int cats_ac3_decode(const uint8_t *p, size_t n, size_t max_pcm_bytes, float **out, size_t *samples, cats_ac3_decode_info *info)
{
  return cats_ac3__decode_pcm(p, n, max_pcm_bytes, out, NULL, 0, samples, info);
}
/* v1650: native conventional stereo channel coupling (A/52 sections
 * 7.4, 8.2.4-5, Annex E). No enhanced coupling, SPX or short windows.
 * Rate-distortion selection includes the exact coupling side information
 * and grouped mantissas. Existing encoder APIs remain unchanged. */
#define CATS_AC3_COUPLING_MAX_OUTPUT_V1650 8192u
typedef struct {
  unsigned sample_rate, bitrate, enhanced, blocks, mode, effort; /* mode 0 off, 1 auto, 2 require coupling */
} cats_ac3_coupling_config_v1650;
typedef struct {
  cats_ac3_encoder *base;
  unsigned mode, effort;
  size_t coupled_frames, coupled_blocks, phase_bands, candidates;
  double spectral_sse;
  size_t merged_blocks, reused_coord_blocks, coord_saved_bits;
  size_t partial_coord_blocks, variable_band_blocks;
} cats_ac3_coupling_v1650;
typedef struct {
  cats_ac3_stats audio;
  size_t coupled_frames, coupled_blocks, phase_bands, candidates;
  double spectral_sse;
} cats_ac3_coupling_stats_v1650;
typedef struct {
  cats_ac3__channel q[6][3]; /* mantissa order L, coupling (if present), R */
  unsigned a, z, end, nb, step, span, remat[6], initial[6], fresh[6], group, bands, coordspan;
  unsigned partition, updates[6];
  uint8_t edges[19], band_index[18];
  uint8_t coord[6][2][18], phase[6][18];
  double gain[6][2][18];
} cats_ac3__cpl_candidate_v1650;
static inline void cats_ac3__cpl_coord_v1650(double gain, uint8_t *code, double *actual)
{
  double err = HUGE_VAL;
  unsigned best = 0;
  double value = 0;
  for (unsigned e = 0; e < 16; e++)for (unsigned m = 0; m < 16; m++) {
      double v = e == 15 ? ldexp((double)m, -16) : ldexp((double)(m + 16), -(int)(e + 2));
      double d = fabs(v - gain);
      if (d < err) {
        err = d;
        best = e * 16 + m;
        value = v;
      }
    }
  *code = (uint8_t)best;
  *actual = value;
}
/* Coupling exponents start with an even absolute exponent; unlike normal
 * channel exponents, that initial value is not itself a coded bin. */
static inline unsigned cats_ac3__cpl_exps_v1650(cats_ac3__channel *q, unsigned count, unsigned step)
{
  int x[217] = {0};
  unsigned n = count / step;
  for (unsigned i = 1; i <= n; i++) {
    x[i] = 24;
    for (unsigned k = (i - 1) * step; k < i * step; k++)x[i] = cats_ac3__min(x[i], cats_ac3__exponent(q->c[k]));
  }
  for (unsigned i = n; i > 1; i--)x[i - 1] = cats_ac3__min(x[i - 1], x[i] + 2);
  x[0] = cats_ac3__min(24, x[1] + 2) & ~1;
  for (unsigned i = 1; i <= n; i++)x[i] = cats_ac3__min(x[i], x[i - 1] + 2);
  q->end = count;
  q->step = step;
  q->groups = n / 3;
  for (unsigned i = 0; i < count; i++)q->exp[i] = (uint8_t)x[1 + i / step];
  return (unsigned)x[0];
}
static inline void cats_ac3__cpl_write_exps_v1650(cats_ac3__writer *w, const cats_ac3__channel *q, unsigned initial)
{
  cats_ac3__put(w, 4, initial / 2);
  unsigned last = initial;
  for (unsigned g = 0; g < q->groups; g++) {
    unsigned v = 0;
    for (unsigned j = 0; j < 3; j++) {
      unsigned next = q->exp[(3 * g + j) * q->step];
      v = 5 * v + (unsigned)((int)next - (int)last + 2);
      last = next;
    }
    cats_ac3__put(w, 7, v);
  }
}
/* v1652: explicit band structure and coordinate-reuse candidate profiles.
 * group is the maximum number of adjacent 12-bin subbands per band.
 * coordspan is the number of blocks sharing one quantized direction.
 * 0 is exactly the legacy candidate. The added bank is bounded. */
static inline int cats_ac3__cpl_profile_v1652(unsigned profile, unsigned sub, unsigned nb, unsigned *group, unsigned *coordspan)
{
  static const unsigned widths[4] = {1, 2, 4, 18};
  if (profile >= 12)return 0;
  unsigned w = profile < 8 ? profile / 2 : profile - 8;
  *group = widths[w];
  *coordspan = profile >= 8 ? 2 : (profile & 1) ? nb : 1;
  if (!profile)return 1;
  if (!sub || (*coordspan > 1 && nb == 1) || (profile >= 8 && nb <= 2))return 0;
  if (w && sub <= widths[w - 1])return 0;
  return 1;
}
static inline size_t cats_ac3__cpl_saved_v1652(unsigned sub, unsigned bands, unsigned nb, unsigned coordspan, unsigned channels, unsigned phase)
{
  unsigned updates = (nb + coordspan - 1) / coordspan;
  return (size_t)nb * (sub * (8 * channels + phase) +2 * channels) - (size_t)updates * (bands * (8 * channels + phase) +2 * channels);
}
/* v1653: optimize the partition of adjacent 12-bin subbands with a
 * small dynamic program on covariance-derived rank-one residual cost.
 * All candidate partitions are explicitly signalled, with no added SDK. */
static inline unsigned cats_ac3__cpl_pop_v1653(unsigned mask)
{
  unsigned n = 0;
  for (; mask; mask >>= 1)n += mask & 1u;
  return n;
}
static inline double cats_ac3__cpl_energy_v1653(double cov[5][5], unsigned full, unsigned mask, unsigned stereo)
{
  if (stereo)return 0.5 * (cov[0][0] + cov[1][1] + hypot(cov[0][0] - cov[1][1], 2 * cov[0][1]));
  double best = 0;
  for (unsigned seed = 0; seed < full; seed++)if (mask & (1u << seed)) {
      double x[5] = {0};
      x[seed] = 1;
      for (unsigned it = 0; it < 8; it++) {
        double y[5] = {0}, n = 0;
        for (unsigned j = 0; j < full; j++)if (mask & (1u << j)) {
            for (unsigned h = 0; h < full; h++)y[j] += cov[j][h] * x[h];
            y[j] = fmax(0, y[j]);
            n += y[j] * y[j];
          }
        if (n <= 0)break;
        n = sqrt(n);
        for (unsigned j = 0; j < full; j++)x[j] = y[j] / n;
      }
      double score = 0;
      for (unsigned j = 0; j < full; j++)for (unsigned h = 0; h < full; h++)score += x[j] * cov[j][h] * x[h];
      best = fmax(best, score);
    }
  return best;
}
static inline unsigned cats_ac3__cpl_partition_v1653(const cats_ac3_encoder *s, unsigned a, unsigned z, unsigned mask, unsigned stereo, unsigned strength)
{
  unsigned sub = z - a, full = stereo ? 2 : s->cfg.channels - s->layout.lfe;
  double part[18][5][5] = {{{0}}}, energy = 0, dp[19] = {0};
  unsigned path[19] = {0};
  for (unsigned i = 0; i < sub; i++)for (unsigned b = 0; b < s->nb; b++)for (unsigned k = 37 + 12 * (a + i); k < 37 + 12 * (a + i + 1); k++)
        for (unsigned j = 0; j < full; j++)if (mask & (1u << j))for (unsigned h = 0; h < full; h++)if (mask & (1u << h))part[i][j][h] += s->src[b][j][k] * s->src[b][h][k];
  for (unsigned i = 0; i < sub; i++)for (unsigned j = 0; j < full; j++)energy += part[i][j][j];
  double penalty = energy * (strength == 1 ? 0.002 : 0.025) / sub;
  for (unsigned e = 1; e <= sub; e++) {
    double cov[5][5] = {{0}}, trace = 0;
    dp[e] = HUGE_VAL;
    for (unsigned l = e; l > 0;) {
      --l;
      for (unsigned j = 0; j < full; j++) {
        trace += part[l][j][j];
        for (unsigned h = 0; h < full; h++)cov[j][h] += part[l][j][h];
      }
      double cost = dp[l] + fmax(0, trace - cats_ac3__cpl_energy_v1653(cov, full, mask, stereo)) + penalty;
      if (cost <= dp[e]) {
        dp[e] = cost;
        path[e] = path[l] | (1u << l);
      }
    }
  }
  return path[sub];
}
/* A boundary bit marks the start of a band; edges are in subband units. */
static inline unsigned cats_ac3__cpl_layout_v1653(unsigned sub, unsigned group, unsigned *partition, uint8_t *edges, uint8_t *index)
{
  unsigned p = *partition, bands = 0;
  if (!sub)return 0;
  if (!p)for (unsigned i = 0; i < sub; i += group)p |= 1u << i;
  p = (p & ((1u << sub) -1u)) | 1u;
  *partition = p;
  for (unsigned i = 0; i < sub; i++) {
    if (p & (1u << i))edges[bands++] = (uint8_t)i;
    index[i] = (uint8_t)(bands - 1);
  }
  edges[bands] = (uint8_t)sub;
  return bands;
}
static inline unsigned cats_ac3__cpl_irregular_v1653(unsigned bands, const uint8_t *edges)
{
  unsigned width = bands ? (unsigned)edges[1] - edges[0] : 0;
  for (unsigned j = 1; j < bands; j++) {
    unsigned w = (unsigned)edges[j + 1] - edges[j];
    if (w > width || (j + 1 < bands && w != width))return 1;
  }
  return 0;
}
/* Evaluate every possible refresh subset for one block. The candidate
 * gain vector is assembled from newly fitted and already decoded gains.
 * Covariance supplies exact unquantized projection error; the price on
 * refresh bits is heuristic. Final selection still uses coded SSE/bits. */
static inline unsigned cats_ac3__cpl_refresh_v1653(const cats_ac3_encoder *s, unsigned b, unsigned mask, unsigned stereo, unsigned start, unsigned bands, const uint8_t *edges, double (*fresh)[18], double (*prior)[18], const uint8_t *phase, const uint8_t *prevphase, unsigned hold)
{
  unsigned full = stereo ? 2 : s->cfg.channels - s->layout.lfe, chosen = mask;
  double cov[18][5][5] = {{{0}}}, energy = 0, best = HUGE_VAL;
  for (unsigned i = 0; i < bands; i++)for (unsigned k = start + 12u * edges[i]; k < start + 12u * edges[i + 1]; k++)for (unsigned j=0; j<full; j++)if (mask & (1u << j))for (unsigned h = 0; h < full; h++)if (mask & (1u << h))cov[i][j][h] += s->src[b][j][k] * s->src[b][h][k];
  for (unsigned i = 0; i < bands; i++)for (unsigned j = 0; j < full; j++)energy += cov[i][j][j];
  double price = energy * (hold == 1 ? 0.002 : 0.025) / (cats_ac3__cpl_pop_v1653(mask) * (2 + 8 * bands) + stereo * bands);
  for (unsigned u = mask;; u = (u - 1)&mask) {
    double cost = price * (cats_ac3__cpl_pop_v1653(u) * (2 + 8 * bands) + (u ? stereo*bands : 0));
    for (unsigned i = 0; i < bands; i++) {
      double g[5] = {0}, norm = 0, score = 0, trace = 0;
      for (unsigned j = 0; j < full; j++)if (mask & (1u << j)) {
          g[j] = (u & (1u << j)) ? fresh[j][i] : prior[j][i];
          if (stereo && j == 1 && (u ? phase[i] : prevphase[i]))g[j] = -g[j];
          norm += g[j] * g[j];
          trace += cov[i][j][j];
        }
      for (unsigned j = 0; j < full; j++)for (unsigned h = 0; h < full; h++)score += g[j] * cov[i][j][h] * g[h];
      cost += fmax(0, trace - (norm > 0 ? score / norm : 0));
    }
    if (cost < best || (cost == best && cats_ac3__cpl_pop_v1653(u) < cats_ac3__cpl_pop_v1653(chosen))) {
      best = cost;
      chosen = u;
    }
    if (!u)break;
  }
  return chosen;
}
static inline void cats_ac3__cpl_diag_v1653(unsigned sub, unsigned bands, unsigned nb, unsigned members, unsigned phase, const uint8_t *edges, const unsigned *updates, size_t *merged, size_t *reused, size_t *partial, size_t *variable, size_t *saved)
{
  size_t baseline = (size_t)nb * (members * (2 + 8 * sub) + phase * sub), payload = 0;
  *merged += bands < sub ? nb : 0;
  *variable += cats_ac3__cpl_irregular_v1653(bands, edges) ? nb : 0;
  for (unsigned b = 0; b < nb; b++) {
    unsigned n = cats_ac3__cpl_pop_v1653(updates[b]);
    *reused += !n;
    *partial += n > 0 && n < members;
    payload += n * (2 + 8 * bands) + (n ? phase*bands : 0);
  }
  *saved += baseline - payload;
}
/* Legacy profiles 0..11 retained; additional candidates use independent
 * refresh masks or DP partitions, including one-block E-AC-3 frames. */
static inline int cats_ac3__cpl_profile_v1653(const cats_ac3_encoder *s, unsigned a, unsigned z, unsigned mask, unsigned stereo, unsigned profile, unsigned *group, unsigned *span, unsigned *partition, unsigned *hold)
{
  *partition = *hold = 0;
  if (profile < 12)return cats_ac3__cpl_profile_v1652(profile, mask ? z - a : 0, s->nb, group, span);
  if (!mask || a >= z)return 0;
  *span = 1;
  *group = 1;
  if (profile < 16) {
    if (s->nb == 1)return 0;
    *group = profile == 13 ? 2 : profile == 14 ? 4 : 1;
    *hold = profile == 15 ? 2 : 1;
    return 1;
  }
  if (profile >= 20 || (profile >= 18 && s->nb == 1))return 0;
  *partition = cats_ac3__cpl_partition_v1653(s, a, z, mask, stereo, (profile & 1) ? 2 : 1);
  *hold = profile >= 18 ? 2 : 0;
  return 1;
}
static inline void cats_ac3__cpl_prepare_ex_v1653(cats_ac3__cpl_candidate_v1650 *v, const cats_ac3_encoder *s, unsigned a, unsigned z, unsigned end, unsigned step, unsigned span, unsigned group, unsigned coordspan, unsigned partition, unsigned hold)
{
  memset(v, 0, sizeof(*v));
  v->a = a;
  v->z = z;
  v->nb = s->nb;
  v->end = end;
  v->step = step;
  v->span = span;
  v->group = group;
  v->coordspan = coordspan;
  v->partition = partition;
  v->bands = cats_ac3__cpl_layout_v1653(z ? z - a : 0, group, &v->partition, v->edges, v->band_index);
  for (unsigned b = 0; b < v->nb; b++)v->updates[b] = z && b % coordspan == 0 ? 3 : 0;
  unsigned coupled = z != 0, start = coupled ? 37 + 12 * a : end, right = coupled ? 2 : 1, ch = coupled ? 3 : 2;
  for (unsigned b = 0; b < v->nb; b++) {
    cats_ac3__channel *q = v->q[b];
    const double *l = s->src[b][0],*r = s->src[b][1];
    q[0].end = q[right].end = start;
    memcpy(q[0].c, l, start * sizeof(double));
    memcpy(q[right].c, r, start * sizeof(double));
    /* Normal stereo sum/difference prediction in the independently coded region. */
    for (unsigned band = 0; band < 4; band++) {
      unsigned lo = cats_ac3__remat[band], hi = (unsigned)cats_ac3__min((int)start, (int)cats_ac3__remat[band + 1]);
      double ll = 0, rr = 0, mm = 0, ss = 0;
      for (unsigned k = lo; k < hi; k++) {
        double m = (l[k] + r[k]) * 0.5, d = (l[k] - r[k]) * 0.5;
        ll += l[k] * l[k];
        rr += r[k] * r[k];
        mm += m * m;
        ss += d * d;
      }
      if (2 * fmin(mm, ss) < 0.95 * fmin(ll, rr)) {
        v->remat[b] |= 1u << (3 - band);
        for (unsigned k = lo; k < hi; k++) {
          q[0].c[k] = (l[k] + r[k]) * 0.5;
          q[right].c[k] = (l[k] - r[k]) * 0.5;
        }
      }
    }
    if (coupled)q[1].end = end - start;
  }
  if (coupled)for (unsigned b = 0; b < v->nb; b += coordspan) {
      unsigned stop = (unsigned)cats_ac3__min((int)v->nb, (int)(b + coordspan));
      for (unsigned band = 0; band < v->bands; band++) {
        unsigned k0 = start + 12u * v->edges[band], k1 = start + 12u * v->edges[band + 1];
        double ll = 0, rr = 0, lr = 0;
        for (unsigned t = b; t < stop; t++)for (unsigned k = k0; k < k1; k++) {
            double l = s->src[t][0][k], r = s->src[t][1][k];
            ll += l * l;
            rr += r * r;
            lr += l * r;
          }
        double theta = 0.5 * atan2(2 * fabs(lr), ll - rr), u = 2 * cos(theta), t = 2 * sin(theta);
        cats_ac3__cpl_coord_v1650(u, &v->coord[b][0][band], &v->gain[b][0][band]);
        cats_ac3__cpl_coord_v1650(t, &v->coord[b][1][band], &v->gain[b][1][band]);
        u = v->gain[b][0][band];
        t = v->gain[b][1][band];
        if (lr < 0) {
          t = -t;
          v->phase[b][band] = 1;
        }
        double norm = u * u + t * t;
        for (unsigned h = b; h < stop; h++) {
          for (unsigned j = 0; j < 2; j++) {
            v->coord[h][j][band] = v->coord[b][j][band];
            v->gain[h][j][band] = v->gain[b][j][band];
          }
          v->phase[h][band] = v->phase[b][band];
          for (unsigned k = k0; k < k1; k++)v->q[h][1].c[k - start] = norm > 0 ? (u * s->src[h][0][k] + t * s->src[h][1][k]) / norm : 0;
        }
      }
    }
  if (coupled && hold)for (unsigned b = 1; b < v->nb; b++) {
      unsigned u = cats_ac3__cpl_refresh_v1653(s, b, 3, 1, start, v->bands, v->edges, v->gain[b], v->gain[b - 1], v->phase[b], v->phase[b - 1], hold);
      v->updates[b] = u;
      for (unsigned i = 0; i < v->bands; i++) {
        for (unsigned j = 0; j < 2; j++)if (!(u & (1u << j))) {
            v->gain[b][j][i] = v->gain[b - 1][j][i];
            v->coord[b][j][i] = v->coord[b - 1][j][i];
          }
        if (!u)v->phase[b][i] = v->phase[b - 1][i];
        double l = v->gain[b][0][i], r = v->gain[b][1][i] * (v->phase[b][i] ? -1 : 1), norm = l * l + r * r;
        for (unsigned k = start + 12u * v->edges[i]; k < start + 12u * v->edges[i + 1]; k++)v->q[b][1].c[k - start] = norm > 0 ? (l * s->src[b][0][k] + r * s->src[b][1][k]) / norm : 0;
      }
    }
  for (unsigned b = 0; b < v->nb; b += span) {
    unsigned stop = (unsigned)cats_ac3__min((int)v->nb, (int)(b + span));
    v->fresh[b] = 1;
    for (unsigned j = 0; j < ch; j++) {
      cats_ac3__channel env;
      memset(&env, 0, sizeof(env));
      unsigned len = v->q[b][j].end;
      for (unsigned t = b; t < stop; t++)for (unsigned k = 0; k < len; k++)env.c[k] = fmax(env.c[k], fabs(v->q[t][j].c[k]));
      unsigned init = 0;
      if (coupled && j == 1)init = cats_ac3__cpl_exps_v1650(&env, len, step);
      else {
        cats_ac3__exponents(&env, len, step);
        cats_ac3__mask(&env, s->ri);
      }
      for (unsigned t = b; t < stop; t++) {
        cats_ac3__channel *q = &v->q[t][j];
        q->step = step;
        q->groups = env.groups;
        memcpy(q->exp, env.exp, sizeof(q->exp));
        memcpy(q->mask, env.mask, sizeof(q->mask));
        if (coupled && j == 1)v->initial[t] = init;
      }
    }
  }
}
static inline void cats_ac3__cpl_prepare_v1652(cats_ac3__cpl_candidate_v1650 *v, const cats_ac3_encoder *s, unsigned a, unsigned z, unsigned end, unsigned step, unsigned span, unsigned group, unsigned coordspan)
{
  cats_ac3__cpl_prepare_ex_v1653(v, s, a, z, end, step, span, group, coordspan, 0, 0);
}
/* Compute exactly the normative BAP on the nonzero-start coupling range.
 * Reuse the general native allocator used by the independent decoder. */
static inline void cats_ac3__cpl_allocate_v1650(cats_ac3__cpl_candidate_v1650 *v, unsigned ri, int snr)
{
  unsigned coupled = v->z != 0, ch = coupled ? 3 : 2;
  for (unsigned b = 0; b < v->nb; b++)for (unsigned j = 0; j < ch; j++) {
      cats_ac3__channel *q = &v->q[b][j];
      if (coupled && j == 1) {
        cats_ac3__frame f;
        memset(&f, 0, sizeof(f));
        unsigned start = 37 + 12 * v->a;
        f.ri = ri & 3u;
        f.shift = ri >> 2;
        f.sd = 19 >> f.shift;
        f.fd = 83 >> f.shift;
        f.sg = 1240;
        f.db = 2816;
        f.floor = -2048;
        f.fl = 0;
        f.sl = 0;
        f.c[0].valid = 1;
        f.c[0].start = start;
        f.c[0].end = v->end;
        f.c[0].snr = snr;
        f.c[0].fg = 640;
        memcpy(f.c[0].exp + start, q->exp, q->end);
        (void)cats_ac3__dec_alloc(&f, 0);
        memcpy(q->bap, f.c[0].bap + start, q->end);
      } else cats_ac3__allocation(q, snr);
    }
}
static inline size_t cats_ac3__cpl_write_v1650(cats_ac3__writer *w, cats_ac3__cpl_candidate_v1650 *v, const cats_ac3_encoder *s, unsigned code, unsigned words, int snr)
{
  unsigned enh = s->enhanced, coupled = v->z != 0, right = coupled ? 2 : 1, ch = coupled ? 3 : 2;
  if (!enh)cats_ac3__header(w, s->ri, code, 2, 0);
  else {
    cats_ac3__put(w, 16, 0x0b77);
    cats_ac3__put(w, 5, 0);
    cats_ac3__put(w, 11, words - 1);
    cats_ac3__put(w, 2, s->ri);
    cats_ac3__put(w, 2, v->nb == 6 ? 3 : v->nb - 1);
    cats_ac3__put(w, 3, 2);
    cats_ac3__put(w, 1, 0);
    cats_ac3__put(w, 5, 16);
    cats_ac3__put(w, 5, 31);
    cats_ac3__put(w, 3, 0); /* compr/mix/info */
    if (v->nb != 6)cats_ac3__put(w, 1, s->stats.frames % (6 / v->nb) == 0);
    cats_ac3__put(w, 1, 0); /* addbsi */
    if (v->nb == 6) {
      cats_ac3__put(w, 1, 1);
      cats_ac3__put(w, 1, 0);
    }
    cats_ac3__put(w, 2, 0);
    cats_ac3__put(w, 8, 0x30); /* dither and bit allocation syntax */
    cats_ac3__put(w, 1, coupled);
    for (unsigned b = 1; b < v->nb; b++)cats_ac3__put(w, 1, 0);
    for (unsigned b = 0; b < v->nb; b++)for (unsigned j = 0; j < ch; j++)cats_ac3__put(w, 2, v->fresh[b] ? cats_ac3__strategy(v->step) : 0);
    if (v->nb == 6)cats_ac3__put(w, 10, 1023);
    else cats_ac3__put(w, 1, 0); /* conversion */
    cats_ac3__put(w, 10, (unsigned)snr);
    if (v->nb > 1)cats_ac3__put(w, 1, 0);
  }
  size_t nz = 0;
  for (unsigned b = 0; b < v->nb; b++) {
    cats_ac3__channel *q = v->q[b];
    if (!enh)cats_ac3__put(w, 2, 0); /* long windows */
    cats_ac3__put(w, 2, 0);
    cats_ac3__put(w, 1, 0); /* no dither, no dynrng */
    if (enh)cats_ac3__put(w, 1, 0); /* SPX */
    if (!enh) {
      cats_ac3__put(w, 1, b == 0);
      if (!b)cats_ac3__put(w, 1, coupled);
    }
    if (coupled) {
      if (!b) {
        if (enh)cats_ac3__put(w, 1, 0);
        else cats_ac3__put(w, 2, 3); /* conventional coupling */
        cats_ac3__put(w, 1, 1);
        cats_ac3__put(w, 4, v->a);
        cats_ac3__put(w, 4, v->z - 3);
        if (enh)cats_ac3__put(w, 1, 1);
        for (unsigned i = v->a + 1; i < v->z; i++)cats_ac3__put(w, 1, !(v->partition & (1u << (i - v->a))));
      }
      for (unsigned j = 0; j < 2; j++) {
        unsigned update = (v->updates[b] >> j) & 1u;
        if (!enh || b)cats_ac3__put(w, 1, update);
        if (update) {
          cats_ac3__put(w, 2, 0);
          for (unsigned i = 0; i < v->bands; i++)cats_ac3__put(w, 8, v->coord[b][j][i]);
        }
      }
      if (v->updates[b])for (unsigned i = 0; i < v->bands; i++)cats_ac3__put(w, 1, v->phase[b][i]);
    }
    unsigned remfresh = !b || v->remat[b] != v->remat[b - 1];
    if (!enh || b)cats_ac3__put(w, 1, remfresh);
    if (remfresh)cats_ac3__put(w, 4, v->remat[b]);
    if (!enh)for (unsigned j = 0; j < ch; j++)cats_ac3__put(w, 2, v->fresh[b] ? cats_ac3__strategy(v->step) : 0);
    if (v->fresh[b]) {
      if (!coupled)for (unsigned j = 0; j < 2; j++)cats_ac3__put(w, 6, (v->end - 73) / 3);
      if (coupled)cats_ac3__cpl_write_exps_v1650(w, &q[1], v->initial[b]);
      cats_ac3__write_exps(w, &q[0], 0);
      cats_ac3__write_exps(w, &q[right], 0);
    }
    cats_ac3__put(w, 1, b == 0);
    if (!b) {
      cats_ac3__put(w, 2, 2);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 3);
      cats_ac3__put(w, 3, 7);
    }
    if (!enh) {
      cats_ac3__put(w, 1, b == 0);
      if (!b) {
        cats_ac3__put(w, 6, (unsigned)snr >> 4);
        for (unsigned j = 0; j < ch; j++) {
          cats_ac3__put(w, 4, (unsigned)snr & 15);
          cats_ac3__put(w, 3, 4);
        }
      }
    }
    if (enh)cats_ac3__put(w, 1, 0); /* converter SNR */
    if (coupled) {
      if (!enh || b)cats_ac3__put(w, 1, b == 0);
      if (!b)cats_ac3__put(w, 6, 0); /* coupling leak */
    }
    if (!enh)cats_ac3__put(w, 2, 0); /* DBA/skip */
    if (w->p)nz += cats_ac3__mantissas(w, q, ch);
    else cats_ac3__advance(w, cats_ac3__mantissa_bits(q, ch));
  }
  return nz;
}
static inline double cats_ac3__cpl_error_v1650(const cats_ac3__cpl_candidate_v1650 *v, const cats_ac3_encoder *s)
{
  double err = 0;
  unsigned coupled = v->z != 0, right = coupled ? 2 : 1, start = v->q[0][0].end;
  for (unsigned b = 0; b < v->nb; b++) {
    const cats_ac3__channel *q = v->q[b];
    unsigned band = 0;
    for (unsigned k = 0; k < 256; k++) {
      double l = 0, r = 0;
      if (k < start) {
        l = cats_ac3__recon(q[0].c[k], q[0].exp[k], q[0].bap[k]);
        r = cats_ac3__recon(q[right].c[k], q[right].exp[k], q[right].bap[k]);
        while (band < 4 && k >= cats_ac3__remat[band + 1])band++;
        if (k >= 13 && band < 4 && (v->remat[b] & (1u << (3 - band)))) {
          double m = l;
          l = m + r;
          r = m - r;
        }
      } else if (coupled && k < v->end) {
        unsigned i = k - start, h = v->band_index[i / 12];
        double x = cats_ac3__recon(q[1].c[i], q[1].exp[i], q[1].bap[i]);
        l = x * v->gain[b][0][h];
        r = x * v->gain[b][1][h] * (v->phase[b][h] ? -1 : 1);
      }
      double dl = l - s->src[b][0][k], dr = r - s->src[b][1][k];
      err += dl * dl + dr * dr;
    }
  }
  return err;
}
static inline int cats_ac3_coupling_init_v1650(cats_ac3_coupling_v1650 *s, const cats_ac3_coupling_config_v1650 *cfg)
{
  if (!s || !cfg || cfg->mode > 2 || cfg->effort > 1)return -1;
  cats_ac3_config c = {cfg->sample_rate, 2, cfg->bitrate};
  cats_ac3_encoder *base = NULL;
  if (cats_ac3_encoder_create(&base, &c, NULL, cfg->enhanced, 0, cfg->blocks, 0))return -1;
  cats_ac3_coupling_v1650 t;
  memset(&t, 0, sizeof(t));
  t.base = base;
  t.mode = cfg->mode;
  t.effort = cfg->effort;
  *s = t;
  return 0;
}
static inline void cats_ac3_coupling_destroy_v1650(cats_ac3_coupling_v1650 *s)
{
  if (s) {
    cats_ac3_encoder_destroy(s->base);
    memset(s, 0, sizeof(*s));
  }
}
/* Atomic controls for the next frame, preserving overlap and word clock. */
static inline int cats_ac3_coupling_set_v1650(cats_ac3_coupling_v1650 *s, unsigned bitrate, unsigned mode, unsigned effort)
{
  if (!s || !s->base || mode > 2 || effort > 1)return -1;
  if (cats_ac3_encoder_set_bitrate(s->base, bitrate))return -1;
  s->mode = mode;
  s->effort = effort;
  return 0;
}
static inline int cats_ac3__cpl_frame_input_v1768(cats_ac3_coupling_v1650 *s, cats_ac3_encoder *base, const int16_t *pcm, const double *prec, size_t len, uint8_t *data, size_t capacity, size_t *bytes)
{
  size_t fs = base->frame_samples;
  if (len > fs || (len && !pcm && !prec) || base->input_samples > SIZE_MAX - len || base->stats.frames >= SIZE_MAX / 65536u)return -1;
  if (prec)for (size_t i = 0; i < len * 2; i++)if (!(prec[i] >= -1.0 && prec[i] <= 1.0))return -1;
  uint64_t clock = base->clock + (uint64_t)base->cfg.bitrate * 16 * base->nb;
  unsigned words = (unsigned)(clock / base->cfg.sample_rate);
  clock %= base->cfg.sample_rate;
  size_t size = 2u * words;
  if (size < 8 || size > 4096 || size > capacity)return -2;
  unsigned code = 2 * base->bi + ((base->ri & 3u) == 1 && words > (uint64_t)base->cfg.bitrate * 16 * base->nb / base->cfg.sample_rate);
  for (unsigned b = 0; b < base->nb; b++)for (unsigned j = 0; j < 2; j++) {
      double x[512];
      for (unsigned n = 0; n < 512; n++) {
        size_t t = b * 256u+n;
        x[n] = t < 256 ? base->history[t * 2 + j] / 32768.0 : t - 256 < len ? (prec ? prec[(t - 256) * 2 + j] : pcm[(t - 256) * 2 + j] / 32768.0) : 0;
      }
      for (unsigned k = 0; k < 256; k++) {
        double sum = 0;
        for (unsigned n = 0; n < 512; n++)sum += x[n] * base->kernel[k][n];
        base->src[b][j][k] = sum;
      }
    }
  cats_ac3__cpl_candidate_v1650 *v = (cats_ac3__cpl_candidate_v1650*)malloc(sizeof(*v)),*best = (cats_ac3__cpl_candidate_v1650*)malloc(sizeof(*best));
  if (!v || !best) {
    free(v);
    free(best);
    return -2;
  }
  double besterr = HUGE_VAL;
  int bestsnr = -1;
  size_t bestbits = 0, trials = 0;
  /* Independent bandwidth candidates and coupling ranges. Test exact bits
   * for every candidate, and compare reconstructed full-band stereo SSE. */
  for (unsigned kind = 0; kind < 2; kind++) {
    if ((!kind && s->mode == 2) || (kind && !s->mode))continue;
    for (unsigned a = kind ? 3 : 0; a <= (kind ? 11u : 5u); a += kind ? 2 : 1) {
      for (unsigned z = kind ? 12 : 0; z <= (kind ? 18u : 0u); z += kind ? 3 : 1) {
        if (kind && z <= a)continue;
        unsigned end = kind ? 37 + 12 * z : 73 + 36 * a;
        for (unsigned step = 4; step >= 2; step /= 2) {
          if (step == 2 && !s->effort)continue;
          for (unsigned span = 1; span <= base->nb; span += base->nb > 1 ? base->nb - 1 : 1) {
            unsigned profiles = s->effort >= 2 && kind && step == 4 && span == base->nb ? (s->effort == 3 ? 20 : 12) : 1;
            for (unsigned profile = 0; profile < profiles; profile++) {
              unsigned group, cs, partition, hold;
              if (!cats_ac3__cpl_profile_v1653(base, a, kind ? z : 0, kind ? 3 : 0, 1, profile, &group, &cs, &partition, &hold))continue;
              cats_ac3__cpl_prepare_ex_v1653(v, base, a, z, end, step, span, group, cs, partition, hold);
              trials++;
              int lo = 0, hi = 1023, chosen = -1;
              size_t bits = 0;
              while (lo <= hi) {
                int mid = (lo + hi) / 2;
                cats_ac3__cpl_allocate_v1650(v, base->ri, mid);
                cats_ac3__writer w = {NULL, 0, size * 8 - 18, 0};
                cats_ac3__cpl_write_v1650(&w, v, base, code, words, mid);
                if (!w.bad) {
                  chosen = mid;
                  bits = w.bits;
                  lo = mid + 1;
                } else hi = mid - 1;
              }
              if (chosen < 0)continue;
              cats_ac3__cpl_allocate_v1650(v, base->ri, chosen);
              double err = cats_ac3__cpl_error_v1650(v, base);
              if (err < besterr || (err == besterr && bits < bestbits)) {
                besterr = err;
                bestbits = bits;
                bestsnr = chosen;
                *best = *v;
              }
            }
          }
        }
      }
    }
  }
  if (bestsnr < 0) {
    free(v);
    free(best);
    return -4;
  }
  memset(data, 0, size);
  cats_ac3__writer w = {data, 0, size * 8 - 18, 0};
  size_t nz = cats_ac3__cpl_write_v1650(&w, best, base, code, words, bestsnr);
  if (w.bad || w.bits != bestbits) {
    free(v);
    free(best);
    return -4;
  }
  if (base->enhanced)cats_ac3__ecrc(data, size);
  else cats_ac3__crcs(data, size);
  if (best->z) {
    s->coupled_frames++;
    s->coupled_blocks += base->nb;
    for (unsigned b = 0; b < base->nb; b++)for (unsigned i = 0; i < best->bands; i++)s->phase_bands += best->phase[b][i];
    cats_ac3__cpl_diag_v1653(best->z - best->a, best->bands, base->nb, 2, 1, best->edges, best->updates, &s->merged_blocks, &s->reused_coord_blocks, &s->partial_coord_blocks, &s->variable_band_blocks, &s->coord_saved_bits);
  }
  s->spectral_sse += besterr;
  s->candidates += trials;
  memset(base->history, 0, sizeof(base->history));
  if (len > fs - 256)for (size_t i = 0; i < (len - (fs - 256)) * 2; i++)base->history[i] = prec ? prec[(fs - 256) * 2 + i] * 32768.0 : pcm[(fs - 256) * 2 + i];
  base->clock = clock;
  base->input_samples += len;
  base->stats.frames++;
  base->stats.bytes += size;
  base->stats.nonzero_coefficients += nz;
  *bytes = size;
  free(v);
  free(best);
  return 0;
}
static inline int cats_ac3__cpl_frame_v1650(cats_ac3_coupling_v1650 *s, cats_ac3_encoder *base, const int16_t *pcm, size_t len, uint8_t *data, size_t capacity, size_t *bytes)
{
  return cats_ac3__cpl_frame_input_v1768(s, base, pcm, NULL, len, data, capacity, bytes);
}
/* Full block or final strictly shorter tail (empty only after earlier input).
 * Stage both drain frames and publish state/output only on success. */
static inline int cats_ac3_coupling__push_input_v1768(cats_ac3_coupling_v1650 *s, const int16_t *pcm, const double *prec, size_t samples, unsigned end, uint8_t *out, size_t capacity, size_t *bytes, cats_ac3_coupling_stats_v1650 *stats)
{
  if (!s || !s->base || s->base->finished || !out || !bytes || end > 1 || samples % 2 || (samples && !pcm && !prec))return -1;
  size_t len = samples / 2, fs = s->base->frame_samples;
  if ((!end && len != fs) || (end && (len >= fs || (!len && !s->base->input_samples))))return -1;
  cats_ac3_coupling_v1650 next = *s;
  cats_ac3_encoder base = *s->base;
  uint8_t staged[8192];
  size_t n = 0, extra = 0;
  int rc = cats_ac3__cpl_frame_input_v1768(&next, &base, pcm, prec, len, staged, sizeof(staged), &n);
  if (rc)return rc;
  if (end && len > fs - 256) {
    rc = cats_ac3__cpl_frame_input_v1768(&next, &base, NULL, NULL, 0, staged + n, sizeof(staged) - n, &extra);
    if (rc)return rc;
  }
  if (n + extra > capacity)return -2;
  if (end) {
    base.finished = 1;
    base.stats.end_padding = base.stats.frames * fs - base.input_samples - 256;
  }
  *s->base = base;
  *s = next;
  memcpy(out, staged, n + extra);
  *bytes = n + extra;
  if (stats) {
    cats_ac3_coupling_stats_v1650 m = {base.stats, next.coupled_frames, next.coupled_blocks, next.phase_bands, next.candidates, next.spectral_sse};
    *stats = m;
  }
  return 0;
}
static inline int cats_ac3_coupling_push_v1650(cats_ac3_coupling_v1650 *s, const int16_t *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, size_t *bytes, cats_ac3_coupling_stats_v1650 *stats)
{
  return cats_ac3_coupling__push_input_v1768(s, pcm, NULL, samples, end, out, capacity, bytes, stats);
}
/* v1768: finite normalized F64 input; same coupling state, overlap and drain. */
static inline int cats_ac3_coupling_push_f64_v1768(cats_ac3_coupling_v1650 *s, const double *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, size_t *bytes, cats_ac3_coupling_stats_v1650 *stats)
{
  return cats_ac3_coupling__push_input_v1768(s, NULL, pcm, samples, end, out, capacity, bytes, stats);
}
/* v1651: conventional multichannel coupling, explicit channel subsets.
 * Full-band channels are in normative coded order; LFE is never coupled.
 * Nonnegative band direction (no multichannel phase flag in A/52).
 * All actual mantissa and side-information bits are accounted for. */
typedef struct {
  unsigned sample_rate, bitrate, enhanced, blocks, acmod, lfe, mode, effort, mask;
} cats_ac3_multi_coupling_config_v1651;
typedef struct {
  cats_ac3_encoder *base;
  unsigned mode, effort, mask;
  size_t coupled_frames, coupled_blocks, coupled_channel_blocks, candidates;
  double spectral_sse;
  size_t merged_blocks, reused_coord_blocks, coord_saved_bits;
  size_t partial_coord_blocks, variable_band_blocks;
} cats_ac3_multi_coupling_v1651;
typedef struct {
  cats_ac3_stats audio;
  size_t coupled_frames, coupled_blocks, coupled_channel_blocks, candidates;
  double spectral_sse;
} cats_ac3_multi_coupling_stats_v1651;
typedef struct {
  cats_ac3__channel q[6][7]; /* 0=shared; 1..full, optional LFE */
  unsigned a, z, end, mask, nb, step, initial[6], fresh[6], group, bands, coordspan;
  unsigned partition, updates[6];
  uint8_t edges[19], band_index[18];
  uint8_t coord[6][5][18];
  double gain[6][5][18];
} cats_ac3__mc_candidate_v1651;
static inline unsigned cats_ac3__mc_pop_v1651(unsigned m)
{
  unsigned n = 0;
  for (; m; m >>= 1)n += m & 1u;
  return n;
}
static inline int cats_ac3__mc_mask_v1651(unsigned full, unsigned m)
{
  return !m || (!(m >> full) && cats_ac3__mc_pop_v1651(m) >= 2);
}
static inline void cats_ac3__mc_prepare_ex_v1653(cats_ac3__mc_candidate_v1651 *v, const cats_ac3_encoder *s, unsigned mask, unsigned a, unsigned z, unsigned end, unsigned step, unsigned span, unsigned group, unsigned coordspan, unsigned partition, unsigned hold)
{
  memset(v, 0, sizeof(*v));
  v->mask = mask;
  v->a = a;
  v->z = z;
  v->end = end;
  v->nb = s->nb;
  v->step = step;
  v->group = group;
  v->coordspan = coordspan;
  v->partition = partition;
  v->bands = cats_ac3__cpl_layout_v1653(mask ? z - a : 0, group, &v->partition, v->edges, v->band_index);
  for (unsigned b = 0; b < v->nb; b++)v->updates[b] = b % coordspan == 0 ? mask : 0;
  unsigned full = s->cfg.channels - s->layout.lfe, ch = s->cfg.channels, start = mask ? 37 + 12 * a : end;
  for (unsigned b = 0; b < v->nb; b++) {
    cats_ac3__channel *q = v->q[b];
    for (unsigned j = 0; j < ch; j++) {
      unsigned len = j == full ? 7u : (mask & (1u << j)) ? start : end;
      q[j + 1].end = len;
      memcpy(q[j + 1].c, s->src[b][j], len * sizeof(double));
    }
    if (mask)q[0].end = end - start;
  }
  if (mask)for (unsigned b = 0; b < v->nb; b += coordspan) {
      unsigned stop = (unsigned)cats_ac3__min((int)v->nb, (int)(b + coordspan));
      for (unsigned band = 0; band < v->bands; band++) {
        unsigned k0 = start + 12u * v->edges[band], k1 = start + 12u * v->edges[band + 1];
        double cov[5][5] = {{0}}, u[5] = {0}, norm = 0;
        /* Search a nonnegative rank-one direction from each active channel.
         * Negative correlations cannot be signalled for non-stereo acmod. */
        for (unsigned j = 0; j < full; j++)if (mask & (1u << j))for (unsigned h = 0; h < full; h++)if (mask & (1u << h))for (unsigned t = b; t < stop; t++)for (unsigned k = k0; k < k1; k++)cov[j][h] += s->src[t][j][k] * s->src[t][h][k];
        double best = -1;
        for (unsigned seed = 0; seed < full; seed++)if (mask & (1u << seed)) {
            double x[5] = {0};
            x[seed] = 1;
            for (unsigned it = 0; it < 8; it++) {
              double y[5] = {0}, n = 0;
              for (unsigned j = 0; j < full; j++)if (mask & (1u << j)) {
                  for (unsigned h = 0; h < full; h++)y[j] += cov[j][h] * x[h];
                  y[j] = fmax(0, y[j]);
                  n += y[j] * y[j];
                }
              if (n <= 0)break;
              n = sqrt(n);
              for (unsigned j = 0; j < full; j++)x[j] = y[j] / n;
            }
            double score = 0;
            for (unsigned j = 0; j < full; j++)for (unsigned h = 0; h < full; h++)score += x[j] * cov[j][h] * x[h];
            if (score > best) {
              best = score;
              memcpy(u, x, sizeof(u));
            }
          }
        for (unsigned j = 0; j < full; j++)if (mask & (1u << j)) {
            cats_ac3__cpl_coord_v1650(2 * u[j], &v->coord[b][j][band], &v->gain[b][j][band]);
            u[j] = v->gain[b][j][band];
            norm += u[j] * u[j];
          }
        for (unsigned t = b; t < stop; t++) {
          for (unsigned j = 0; j < full; j++)if (mask & (1u << j)) {
              v->coord[t][j][band] = v->coord[b][j][band];
              v->gain[t][j][band] = v->gain[b][j][band];
            }
          for (unsigned k = k0; k < k1; k++) {
            double x = 0;
            for (unsigned j = 0; j < full; j++)if (mask & (1u << j))x += u[j] * s->src[t][j][k];
            v->q[t][0].c[k - start] = norm > 0 ? x / norm : 0;
          }
        }
      }
    }
  if (mask && hold)for (unsigned b = 1; b < v->nb; b++) {
      unsigned u = cats_ac3__cpl_refresh_v1653(s, b, mask, 0, start, v->bands, v->edges, v->gain[b], v->gain[b - 1], NULL, NULL, hold);
      v->updates[b] = u;
      for (unsigned i = 0; i < v->bands; i++) {
        double norm = 0;
        for (unsigned j = 0; j < full; j++)if (mask & (1u << j)) {
            if (!(u & (1u << j))) {
              v->gain[b][j][i] = v->gain[b - 1][j][i];
              v->coord[b][j][i] = v->coord[b - 1][j][i];
            }
            norm += v->gain[b][j][i] * v->gain[b][j][i];
          }
        for (unsigned k = start + 12u * v->edges[i]; k < start + 12u * v->edges[i + 1]; k++) {
          double x = 0;
          for (unsigned j = 0; j < full; j++)if (mask & (1u << j))x += v->gain[b][j][i] * s->src[b][j][k];
          v->q[b][0].c[k - start] = norm > 0 ? x / norm : 0;
        }
      }
    }
  for (unsigned b = 0; b < v->nb; b += span) {
    unsigned stop = (unsigned)cats_ac3__min((int)v->nb, (int)(b + span));
    v->fresh[b] = 1;
    for (unsigned j = !mask; j <= ch; j++) {
      cats_ac3__channel env;
      memset(&env, 0, sizeof(env));
      unsigned len = v->q[b][j].end, st = j > full ? 1 : step;
      for (unsigned t = b; t < stop; t++)for (unsigned k = 0; k < len; k++)env.c[k] = fmax(env.c[k], fabs(v->q[t][j].c[k]));
      unsigned init = 0;
      if (!j)init = cats_ac3__cpl_exps_v1650(&env, len, st);
      else {
        cats_ac3__exponents(&env, len, st);
        cats_ac3__mask(&env, s->ri);
      }
      for (unsigned t = b; t < stop; t++) {
        cats_ac3__channel *q = &v->q[t][j];
        q->step = st;
        q->groups = env.groups;
        memcpy(q->exp, env.exp, sizeof(q->exp));
        memcpy(q->mask, env.mask, sizeof(q->mask));
        if (!j)v->initial[t] = init;
      }
    }
  }
}
static inline void cats_ac3__mc_prepare_v1652(cats_ac3__mc_candidate_v1651 *v, const cats_ac3_encoder *s, unsigned mask, unsigned a, unsigned z, unsigned end, unsigned step, unsigned span, unsigned group, unsigned coordspan)
{
  cats_ac3__mc_prepare_ex_v1653(v, s, mask, a, z, end, step, span, group, coordspan, 0, 0);
}
static inline void cats_ac3__mc_allocate_v1651(cats_ac3__mc_candidate_v1651 *v, const cats_ac3_encoder *s, int snr)
{
  for (unsigned b = 0; b < v->nb; b++)for (unsigned j = !v->mask; j <= s->cfg.channels; j++) {
      cats_ac3__channel *q = &v->q[b][j];
      if (j) {
        cats_ac3__allocation(q, snr);
        continue;
      }
      cats_ac3__frame f;
      memset(&f, 0, sizeof(f));
      unsigned start = 37 + 12 * v->a, ri = s->ri;
      f.ri = ri & 3u;
      f.shift = ri >> 2;
      f.sd = 19 >> f.shift;
      f.fd = 83 >> f.shift;
      f.sg = 1240;
      f.db = 2816;
      f.floor = -2048;
      f.c[0].valid = 1;
      f.c[0].start = start;
      f.c[0].end = v->end;
      f.c[0].snr = snr;
      f.c[0].fg = 640;
      memcpy(f.c[0].exp + start, q->exp, q->end);
      (void)cats_ac3__dec_alloc(&f, 0);
      memcpy(q->bap, f.c[0].bap + start, q->end);
    }
}
static inline size_t cats_ac3__mc_write_v1651(cats_ac3__writer *w, cats_ac3__mc_candidate_v1651 *v, const cats_ac3_encoder *s, unsigned code, unsigned words, int snr)
{
  unsigned enh = s->enhanced, dep = enh == 2, coupled = v->mask != 0, full = s->cfg.channels - s->layout.lfe, ch = s->cfg.channels, lfe = s->layout.lfe, mode = s->layout.acmod;
  if (!enh)cats_ac3__header(w, s->ri, code, mode, lfe);
  else {
    cats_ac3__put(w, 16, 0x0b77);
    cats_ac3__put(w, 5, dep ? 8 : 0);
    cats_ac3__put(w, 11, words - 1);
    cats_ac3__put(w, 2, s->ri);
    cats_ac3__put(w, 2, v->nb == 6 ? 3 : v->nb - 1);
    cats_ac3__put(w, 3, mode);
    cats_ac3__put(w, 1, lfe);
    cats_ac3__put(w, 5, 16);
    cats_ac3__put(w, 5, 31);
    cats_ac3__put(w, 1, 0);
    if (dep) {
      cats_ac3__put(w, 1, 1);
      cats_ac3__put(w, 16, 0x1a00);
    }
    cats_ac3__put(w, 2, 0);
    if (!dep && v->nb != 6)cats_ac3__put(w, 1, s->stats.frames % (6 / v->nb) == 0);
    cats_ac3__put(w, 1, 0);
    if (v->nb == 6) {
      cats_ac3__put(w, 1, 1);
      cats_ac3__put(w, 1, 0);
    }
    cats_ac3__put(w, 2, 0);
    cats_ac3__put(w, 8, 0x30);
    cats_ac3__put(w, 1, coupled);
    for (unsigned b = 1; b < v->nb; b++)cats_ac3__put(w, 1, 0);
    for (unsigned b = 0; b < v->nb; b++)for (unsigned j = !coupled; j <= full; j++)cats_ac3__put(w, 2, v->fresh[b] ? cats_ac3__strategy(v->step) : 0);
    if (lfe)for (unsigned b = 0; b < v->nb; b++)cats_ac3__put(w, 1, v->fresh[b]);
    if (!dep) {
      if (v->nb == 6) {
        for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 5, 31);
      } else cats_ac3__put(w, 1, 0);
    }
    cats_ac3__put(w, 10, (unsigned)snr);
    if (v->nb > 1)cats_ac3__put(w, 1, 0);
  }
  size_t nz = 0;
  for (unsigned b = 0; b < v->nb; b++) {
    cats_ac3__channel *q = v->q[b];
    if (!enh)cats_ac3__put(w, full, 0);
    cats_ac3__put(w, full, 0);
    cats_ac3__put(w, 1, 0);
    if (enh)cats_ac3__put(w, 1, 0);
    if (!enh) {
      cats_ac3__put(w, 1, b == 0);
      if (!b)cats_ac3__put(w, 1, coupled);
    }
    if (coupled) {
      if (!b) {
        if (enh)cats_ac3__put(w, 1, 0);
        for (unsigned j = 0; j < full; j++)cats_ac3__put(w, 1, (v->mask >> j) & 1u);
        cats_ac3__put(w, 4, v->a);
        cats_ac3__put(w, 4, v->z - 3);
        if (enh)cats_ac3__put(w, 1, 1);
        for (unsigned i = v->a + 1; i < v->z; i++)cats_ac3__put(w, 1, !(v->partition & (1u << (i - v->a))));
      }
      for (unsigned j = 0; j < full; j++)if (v->mask & (1u << j)) {
          unsigned update = (v->updates[b] >> j) & 1u;
          if (!enh || b)cats_ac3__put(w, 1, update);
          if (update) {
            cats_ac3__put(w, 2, 0);
            for (unsigned i = 0; i < v->bands; i++)cats_ac3__put(w, 8, v->coord[b][j][i]);
          }
        }
    }
    if (!enh) {
      for (unsigned j = !coupled; j <= full; j++)cats_ac3__put(w, 2, v->fresh[b] ? cats_ac3__strategy(v->step) : 0);
      if (lfe)cats_ac3__put(w, 1, v->fresh[b]);
    }
    if (v->fresh[b]) {
      for (unsigned j = 0; j < full; j++)if (!(v->mask & (1u << j)))cats_ac3__put(w, 6, (v->end - 73) / 3);
      if (coupled)cats_ac3__cpl_write_exps_v1650(w, &q[0], v->initial[b]);
      for (unsigned j = 1; j <= ch; j++)cats_ac3__write_exps(w, &q[j], j > full);
    }
    cats_ac3__put(w, 1, b == 0);
    if (!b) {
      cats_ac3__put(w, 2, 2);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 1);
      cats_ac3__put(w, 2, 3);
      cats_ac3__put(w, 3, 7);
    }
    if (!enh) {
      cats_ac3__put(w, 1, b == 0);
      if (!b) {
        cats_ac3__put(w, 6, (unsigned)snr >> 4);
        for (unsigned j = !coupled; j <= ch; j++) {
          cats_ac3__put(w, 4, (unsigned)snr & 15);
          cats_ac3__put(w, 3, 4);
        }
      }
    }
    if (enh && !dep)cats_ac3__put(w, 1, 0);
    if (coupled) {
      if (!enh || b)cats_ac3__put(w, 1, b == 0);
      if (!b)cats_ac3__put(w, 6, 0);
    }
    if (!enh)cats_ac3__put(w, 2, 0);
    if (w->p) {
      /* Coupling mantissas follow the FIRST participating channel, not
       * necessarily channel one. Groups must span all coded channels. */
      cats_ac3__channel ordered[7];
      unsigned n = 0, inserted = 0;
      for (unsigned j = 1; j <= ch; j++) {
        ordered[n++] = q[j];
        if (!inserted && (v->mask & (1u << (j - 1)))) {
          ordered[n++] = q[0];
          inserted = 1;
        }
      }
      nz += cats_ac3__mantissas(w, ordered, n);
    } else cats_ac3__advance(w, cats_ac3__mantissa_bits(q + !coupled, ch + coupled));
  }
  return nz;
}
static inline double cats_ac3__mc_error_v1651(const cats_ac3__mc_candidate_v1651 *v, const cats_ac3_encoder *s)
{
  double err = 0;
  unsigned full = s->cfg.channels - s->layout.lfe, start = v->mask ? 37 + 12 * v->a : v->end;
  for (unsigned b = 0; b < v->nb; b++)for (unsigned j = 0; j < s->cfg.channels; j++) {
      const cats_ac3__channel *q = &v->q[b][j + 1],*c = &v->q[b][0];
      unsigned member = j < full && (v->mask & (1u << j));
      for (unsigned k = 0; k < (j == full ? 7u : 256u); k++) {
        double x = 0;
        if (k < q->end)x = cats_ac3__recon(q->c[k], q->exp[k], q->bap[k]);
        else if (member && k < v->end) {
          unsigned i = k - start;
          x = cats_ac3__recon(c->c[i], c->exp[i], c->bap[i]) * v->gain[b][j][v->band_index[i / 12]];
        }
        double d = x - s->src[b][j][k];
        err += d * d;
      }
    }
  return err;
}
static inline int cats_ac3_multi_coupling_init_v1651(cats_ac3_multi_coupling_v1651 *s, const cats_ac3_multi_coupling_config_v1651 *cfg)
{
  if (!s || !cfg || cfg->acmod < 3 || cfg->acmod > 7 || cfg->lfe > 1 || cfg->mode > 2 || cfg->effort > 1 || !cats_ac3__mc_mask_v1651(cats_ac3__full(cfg->acmod), cfg->mask))return -1;
  cats_ac3_config c = {cfg->sample_rate, cats_ac3__full(cfg->acmod) + cfg->lfe, cfg->bitrate};
  cats_ac3_layout l = {cfg->acmod, cfg->lfe, 31, 31, 0};
  cats_ac3_encoder *base = NULL;
  if (cats_ac3_encoder_create(&base, &c, &l, cfg->enhanced, 0, cfg->blocks, 0))return -1;
  cats_ac3_multi_coupling_v1651 t;
  memset(&t, 0, sizeof(t));
  t.base = base;
  t.mode = cfg->mode;
  t.effort = cfg->effort;
  t.mask = cfg->mask;
  *s = t;
  return 0;
}
static inline void cats_ac3_multi_coupling_destroy_v1651(cats_ac3_multi_coupling_v1651 *s)
{
  if (s) {
    cats_ac3_encoder_destroy(s->base);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_ac3_multi_coupling_set_v1651(cats_ac3_multi_coupling_v1651 *s, unsigned bitrate, unsigned mode, unsigned effort, unsigned mask)
{
  if (!s || !s->base || mode > 2 || effort > 1 || !cats_ac3__mc_mask_v1651(s->base->cfg.channels - s->base->layout.lfe, mask) || cats_ac3_encoder_set_bitrate(s->base, bitrate))return -1;
  s->mode = mode;
  s->effort = effort;
  s->mask = mask;
  return 0;
}
static inline int cats_ac3__mc_frame_input_v1768(cats_ac3_multi_coupling_v1651 *s, cats_ac3_encoder *base, const int16_t *pcm, const double *prec, size_t len, uint8_t *data, size_t capacity, size_t *bytes)
{
  size_t fs = base->frame_samples;
  unsigned ch = base->cfg.channels, full = ch - base->layout.lfe;
  if (len > fs || (len && !pcm && !prec) || base->input_samples > SIZE_MAX - len || base->stats.frames >= SIZE_MAX / 131072u)return -1;
  if (prec)for (size_t i = 0; i < len * ch; i++)if (!(prec[i] >= -1.0 && prec[i] <= 1.0))return -1;
  uint64_t clock = base->clock + (uint64_t)base->cfg.bitrate * 16 * base->nb;
  unsigned words = (unsigned)(clock / base->cfg.sample_rate);
  clock %= base->cfg.sample_rate;
  size_t size = 2u * words;
  if (size < 8 || size > 4096 || size > capacity)return -2;
  unsigned code = 2 * base->bi + ((base->ri & 3u) == 1 && words > (uint64_t)base->cfg.bitrate * 16 * base->nb / base->cfg.sample_rate);
  for (unsigned b = 0; b < base->nb; b++)for (unsigned j = 0; j < ch; j++) {
      unsigned map = base->map[j];
      double x[512];
      for (unsigned n = 0; n < 512; n++) {
        size_t t = b * 256u+n;
        x[n] = t < 256 ? base->history[t * ch + map] / 32768.0 : t - 256 < len ? (prec ? prec[(t - 256) * ch + map] : pcm[(t - 256) * ch + map] / 32768.0) : 0;
      }
      for (unsigned k = 0; k < 256; k++) {
        double sum = 0;
        for (unsigned n = 0; n < 512; n++)sum += x[n] * base->kernel[k][n];
        base->src[b][j][k] = sum;
      }
    }
  cats_ac3__mc_candidate_v1651 *v = (cats_ac3__mc_candidate_v1651*)malloc(sizeof(*v)),*best = (cats_ac3__mc_candidate_v1651*)malloc(sizeof(*best));
  if (!v || !best) {
    free(v);
    free(best);
    return -2;
  }
  double besterr = HUGE_VAL;
  int bestsnr = -1;
  size_t bestbits = 0, trials = 0;
  unsigned masks[12], nm = 0, all = (1u << full) -1;
  if (s->mode != 2)masks[nm++] = 0;
  if (s->mode) {
    if (s->mask)masks[nm++] = s->mask;
    else {
      masks[nm++] = all;
      for (unsigned j = 0; j < full; j++)for (unsigned h = j + 1; h < full; h++)masks[nm++] = (1u << j) | (1u << h);
    }
  }
  for (unsigned mi = 0; mi < nm; mi++) {
    unsigned m = masks[mi];
    for (unsigned a = m ? 3 : 0; a <= (m ? 11u : 5u); a += m ? 4 : 1) {
      for (unsigned z = m ? 15 : 0; z <= (m ? 18u : 0u); z += m ? 3 : 1) {
        unsigned end = m ? 37 + 12 * z : 73 + 36 * a;
        for (unsigned step = 4; step >= 2; step /= 2) {
          if (step == 2 && !s->effort)continue;
          for (unsigned span = base->nb;; span = 1) {
            unsigned profiles = s->effort >= 2 && m && step == 4 && span == base->nb ? (s->effort == 3 ? 20 : 12) : 1;
            for (unsigned profile = 0; profile < profiles; profile++) {
              unsigned group, cs, partition, hold;
              if (!cats_ac3__cpl_profile_v1653(base, a, m ? z : 0, m, 0, profile, &group, &cs, &partition, &hold))continue;
              cats_ac3__mc_prepare_ex_v1653(v, base, m, a, z, end, step, span, group, cs, partition, hold);
              trials++;
              int lo = 0, hi = 1023, chosen = -1;
              size_t bits = 0;
              while (lo <= hi) {
                int mid = (lo + hi) / 2;
                cats_ac3__mc_allocate_v1651(v, base, mid);
                cats_ac3__writer w = {NULL, 0, size * 8 - 18, 0};
                cats_ac3__mc_write_v1651(&w, v, base, code, words, mid);
                if (!w.bad) {
                  chosen = mid;
                  bits = w.bits;
                  lo = mid + 1;
                } else hi = mid - 1;
              }
              if (chosen >= 0) {
                cats_ac3__mc_allocate_v1651(v, base, chosen);
                double err = cats_ac3__mc_error_v1651(v, base);
                if (err < besterr || (err == besterr && bits < bestbits)) {
                  besterr = err;
                  bestbits = bits;
                  bestsnr = chosen;
                  *best = *v;
                }
              }
            }
            if (span == 1 || !s->effort)break;
          }
        }
      }
    }
  }
  if (bestsnr < 0) {
    free(v);
    free(best);
    return -4;
  }
  memset(data, 0, size);
  cats_ac3__writer w = {data, 0, size * 8 - 18, 0};
  size_t nz = cats_ac3__mc_write_v1651(&w, best, base, code, words, bestsnr);
  if (w.bad || w.bits != bestbits) {
    free(v);
    free(best);
    return -4;
  }
  if (base->enhanced)cats_ac3__ecrc(data, size);
  else cats_ac3__crcs(data, size);
  if (best->mask) {
    unsigned channels = cats_ac3__mc_pop_v1651(best->mask);
    s->coupled_frames++;
    s->coupled_blocks += base->nb;
    s->coupled_channel_blocks += base->nb * channels;
    cats_ac3__cpl_diag_v1653(best->z - best->a, best->bands, base->nb, channels, 0, best->edges, best->updates, &s->merged_blocks, &s->reused_coord_blocks, &s->partial_coord_blocks, &s->variable_band_blocks, &s->coord_saved_bits);
  }
  s->spectral_sse += besterr;
  s->candidates += trials;
  memset(base->history, 0, sizeof(base->history));
  if (len > fs - 256)for (size_t i = 0; i < (len - (fs - 256)) * ch; i++)base->history[i] = prec ? prec[(fs - 256) * ch + i] * 32768.0 : pcm[(fs - 256) * ch + i];
  base->clock = clock;
  base->input_samples += len;
  base->stats.frames++;
  base->stats.bytes += size;
  base->stats.nonzero_coefficients += nz;
  *bytes = size;
  free(v);
  free(best);
  return 0;
}
static inline int cats_ac3__mc_frame_v1651(cats_ac3_multi_coupling_v1651 *s, cats_ac3_encoder *base, const int16_t *pcm, size_t len, uint8_t *data, size_t capacity, size_t *bytes)
{
  return cats_ac3__mc_frame_input_v1768(s, base, pcm, NULL, len, data, capacity, bytes);
}
static inline int cats_ac3_multi_coupling__push_input_v1768(cats_ac3_multi_coupling_v1651 *s, const int16_t *pcm, const double *prec, size_t samples, unsigned end, uint8_t *out, size_t capacity, size_t *bytes, cats_ac3_multi_coupling_stats_v1651 *stats)
{
  if (!s || !s->base || s->base->finished || !out || !bytes || end > 1 || samples % s->base->cfg.channels || (samples && !pcm && !prec))return -1;
  size_t len = samples / s->base->cfg.channels, fs = s->base->frame_samples;
  if ((!end && len != fs) || (end && (len >= fs || (!len && !s->base->input_samples))))return -1;
  cats_ac3_multi_coupling_v1651 next = *s;
  cats_ac3_encoder base = *s->base;
  uint8_t staged[8192];
  size_t n = 0, extra = 0;
  int rc = cats_ac3__mc_frame_input_v1768(&next, &base, pcm, prec, len, staged, sizeof(staged), &n);
  if (rc)return rc;
  if (end && len > fs - 256) {
    rc = cats_ac3__mc_frame_input_v1768(&next, &base, NULL, NULL, 0, staged + n, sizeof(staged) - n, &extra);
    if (rc)return rc;
  }
  if (n + extra > capacity)return -2;
  if (end) {
    base.finished = 1;
    base.stats.end_padding = base.stats.frames * fs - base.input_samples - 256;
  }
  *s->base = base;
  *s = next;
  memcpy(out, staged, n + extra);
  *bytes = n + extra;
  if (stats) {
    cats_ac3_multi_coupling_stats_v1651 m = {base.stats, next.coupled_frames, next.coupled_blocks, next.coupled_channel_blocks, next.candidates, next.spectral_sse};
    *stats = m;
  }
  return 0;
}
static inline int cats_ac3_multi_coupling_push_v1651(cats_ac3_multi_coupling_v1651 *s, const int16_t *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, size_t *bytes, cats_ac3_multi_coupling_stats_v1651 *stats)
{
  return cats_ac3_multi_coupling__push_input_v1768(s, pcm, NULL, samples, end, out, capacity, bytes, stats);
}
/* v1768: finite normalized F64 input; same coupling state, overlap and drain. */
static inline int cats_ac3_multi_coupling_push_f64_v1768(cats_ac3_multi_coupling_v1651 *s, const double *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, size_t *bytes, cats_ac3_multi_coupling_stats_v1651 *stats)
{
  return cats_ac3_multi_coupling__push_input_v1768(s, NULL, pcm, samples, end, out, capacity, bytes, stats);
}
/* v1651: conventional coupling in BOTH 7.1 substreams. Retain the v1649
 * 5.1-compatible downmix and explicit side-replacement/rear-addition map. */
typedef struct {
  unsigned sample_rate, core_bitrate, dependent_bitrate, blocks, mode, effort, core_mask, dependent_mask, max_au_bytes;
} cats_eac3_surround_coupling_config_v1651;
typedef struct {
  cats_ac3_multi_coupling_v1651 core, dependent;
  unsigned max_au_bytes;
} cats_eac3_surround_coupling_v1651;
static inline void cats_eac3_surround_coupling_destroy_v1651(cats_eac3_surround_coupling_v1651 *s)
{
  if (s) {
    cats_ac3_multi_coupling_destroy_v1651(&s->core);
    cats_ac3_multi_coupling_destroy_v1651(&s->dependent);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_eac3_surround_coupling_init_v1651(cats_eac3_surround_coupling_v1651 *out, const cats_eac3_surround_coupling_config_v1651 *c)
{
  if (!out || !c || c->max_au_bytes > 8192u || (uint64_t)c->core_bitrate + c->dependent_bitrate > 6144000u)return -1;
  cats_eac3_surround_coupling_v1651 s;
  memset(&s, 0, sizeof(s));
  cats_ac3_multi_coupling_config_v1651 a = {c->sample_rate, c->core_bitrate, 1, c->blocks, 7, 1, c->mode, c->effort, c->core_mask}, b = {c->sample_rate, c->dependent_bitrate, 1, c->blocks, 6, 0, c->mode, c->effort, c->dependent_mask};
  if (cats_ac3_multi_coupling_init_v1651(&s.core, &a) || cats_ac3_multi_coupling_init_v1651(&s.dependent, &b)) {
    cats_eac3_surround_coupling_destroy_v1651(&s);
    return -1;
  }
  s.dependent.base->enhanced = 2;
  s.max_au_bytes = c->max_au_bytes;
  *out = s;
  return 0;
}
static inline int cats_eac3_surround_coupling_set_v1651(cats_eac3_surround_coupling_v1651 *s, unsigned core, unsigned dep, unsigned mode, unsigned effort, unsigned core_mask, unsigned dep_mask, unsigned cap)
{
  if (!s || !s->core.base || !s->dependent.base || cap > 8192u || (uint64_t)core + dep > 6144000u)return -1;
  cats_eac3_surround_coupling_v1651 next = *s;
  cats_ac3_encoder a = *s->core.base, b = *s->dependent.base;
  next.core.base = &a;
  next.dependent.base = &b;
  if (cats_ac3_multi_coupling_set_v1651(&next.core, core, mode, effort, core_mask) || cats_ac3_multi_coupling_set_v1651(&next.dependent, dep, mode, effort, dep_mask))return -1;
  *s->core.base = a;
  *s->dependent.base = b;
  next.core.base = s->core.base;
  next.dependent.base = s->dependent.base;
  next.max_au_bytes = cap;
  *s = next;
  return 0;
}
static inline int cats_eac3_surround_coupling_push_v1651(cats_eac3_surround_coupling_v1651 *s, const int16_t *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, cats_eac3_surround_packet_v1649 *meta)
{
  if (!s || !s->core.base || !s->dependent.base || s->core.base->finished || s->dependent.base->finished || !out || !meta || end > 1)return -1;
  cats_eac3_surround_coupling_v1651 next = *s;
  cats_ac3_encoder a = *s->core.base, b = *s->dependent.base;
  size_t fs = a.frame_samples;
  if (samples % 8u || (samples && !pcm) || (!end && samples != fs * 8u) || (end && (samples >= fs * 8u || (!samples && !a.input_samples))))return -1;
  size_t len = samples / 8u;
  unsigned count = 1u+(end && len > fs - 256u);
  int16_t core[1536 * 6], dep[1536 * 4];
  uint8_t staged[CATS_EAC3_SURROUND_MAX_OUTPUT_V1649];
  cats_eac3_surround_packet_v1649 m;
  memset(&m, 0, sizeof(m));
  for (size_t i = 0; i < len; i++) {
    const int16_t *x = pcm + i * 8u;
    int16_t *y = core + i * 6u,*z = dep + i * 4u;
    memcpy(y, x, 4 * sizeof(int16_t));
    y[4] = cats_eac3__mix_v1649(x[6], x[4]);
    y[5] = cats_eac3__mix_v1649(x[7], x[5]);
    z[0] = x[6];
    z[1] = x[7];
    z[2] = x[4];
    z[3] = x[5];
  }
  for (unsigned i = 0; i < count; i++) {
    size_t n = 0, k = 0, ca = (size_t)((a.clock + (uint64_t)a.cfg.bitrate * 16u * a.nb) / a.cfg.sample_rate) * 2u, cb = (size_t)((b.clock + (uint64_t)b.cfg.bitrate * 16u * b.nb) / b.cfg.sample_rate) * 2u;
    if (s->max_au_bytes && ca + cb > s->max_au_bytes)return -4;
    int rc = cats_ac3__mc_frame_v1651(&next.core, &a, i ? NULL : core, i ? 0 : len, staged + m.bytes, 4096, &n);
    if (rc)return rc;
    rc = cats_ac3__mc_frame_v1651(&next.dependent, &b, i ? NULL : dep, i ? 0 : len, staged + m.bytes + n, 4096, &k);
    if (rc)return rc;
    if (n != ca || k != cb)return -4;
    m.core_bytes[i] = n;
    m.dependent_bytes[i] = k;
    m.bytes += n + k;
  }
  if (m.bytes > capacity)return -2;
  if (end) {
    a.finished = b.finished = 1;
    a.stats.end_padding = b.stats.end_padding = a.stats.frames * fs - a.input_samples - 256u;
  }
  m.count = count;
  m.final_packet = end;
  m.source_frames = a.input_samples;
  m.access_units = a.stats.frames;
  m.priming_samples = 256;
  m.end_padding = a.stats.end_padding;
  *s->core.base = a;
  *s->dependent.base = b;
  *s = next;
  memcpy(out, staged, m.bytes);
  *meta = m;
  return 0;
}
/* v1768: conventional coupling in both 7.1 substreams, no PCM16 downmix. */
static inline int cats_eac3_surround_coupling_push_f64_v1768(cats_eac3_surround_coupling_v1651 *s, const double *pcm, size_t samples, unsigned end, uint8_t *out, size_t capacity, cats_eac3_surround_packet_v1649 *meta)
{
  if (!s || !s->core.base || !s->dependent.base || s->core.base->finished || s->dependent.base->finished || !out || !meta || end > 1)return -1;
  cats_eac3_surround_coupling_v1651 next = *s;
  cats_ac3_encoder a = *s->core.base, b = *s->dependent.base;
  size_t fs = a.frame_samples;
  if (samples % 8u || (samples && !pcm) || (!end && samples != fs * 8u) || (end && (samples >= fs * 8u || (!samples && !a.input_samples))))return -1;
  for (size_t i = 0; i < samples; i++)if (!(pcm[i] >= -1.0 && pcm[i] <= 1.0))return -1;
  size_t len = samples / 8u;
  unsigned count = 1u+(end && len > fs - 256u);
  double core[1536 * 6], dep[1536 * 4];
  uint8_t staged[CATS_EAC3_SURROUND_MAX_OUTPUT_V1649];
  cats_eac3_surround_packet_v1649 m;
  memset(&m, 0, sizeof(m));
  for (size_t i = 0; i < len; i++) {
    const double *x = pcm + i * 8u;
    double *y = core + i * 6u,*z = dep + i * 4u;
    memcpy(y, x, 4 * sizeof(double));
    y[4] = fmax(-1.0, fmin(1.0, (x[6] + x[4]) * (23170.0 / 32768.0)));
    y[5] = fmax(-1.0, fmin(1.0, (x[7] + x[5]) * (23170.0 / 32768.0)));
    z[0] = x[6];
    z[1] = x[7];
    z[2] = x[4];
    z[3] = x[5];
  }
  for (unsigned i = 0; i < count; i++) {
    size_t n = 0, k = 0, ca = (size_t)((a.clock + (uint64_t)a.cfg.bitrate * 16u * a.nb) / a.cfg.sample_rate) * 2u, cb = (size_t)((b.clock + (uint64_t)b.cfg.bitrate * 16u * b.nb) / b.cfg.sample_rate) * 2u;
    if (s->max_au_bytes && ca + cb > s->max_au_bytes)return -4;
    int rc = cats_ac3__mc_frame_input_v1768(&next.core, &a, NULL, i ? NULL : core, i ? 0 : len, staged + m.bytes, 4096, &n);
    if (rc)return rc;
    rc = cats_ac3__mc_frame_input_v1768(&next.dependent, &b, NULL, i ? NULL : dep, i ? 0 : len, staged + m.bytes + n, 4096, &k);
    if (rc)return rc;
    if (n != ca || k != cb)return -4;
    m.core_bytes[i] = n;
    m.dependent_bytes[i] = k;
    m.bytes += n + k;
  }
  if (m.bytes > capacity)return -2;
  if (end) {
    a.finished = b.finished = 1;
    a.stats.end_padding = b.stats.end_padding = a.stats.frames * fs - a.input_samples - 256u;
  }
  m.count = count;
  m.final_packet = end;
  m.source_frames = a.input_samples;
  m.access_units = a.stats.frames;
  m.priming_samples = 256;
  m.end_padding = a.stats.end_padding;
  *s->core.base = a;
  *s->dependent.base = b;
  *s = next;
  memcpy(out, staged, m.bytes);
  *meta = m;
  return 0;
}
/* v1652 controls: effort 0/1 retain their exact legacy candidate banks;
 * effort 2 also searches merged bands and block-pair/whole-frame reuse.
 * Existing state types and push/destroy APIs are shared. Recompile users
 * of the header; diagnostic fields have been appended to state structs. */
static inline int cats_ac3_coupling_init_v1652(cats_ac3_coupling_v1650 *s, const cats_ac3_coupling_config_v1650 *cfg)
{
  if (!cfg || cfg->effort > 2)return -1;
  cats_ac3_coupling_config_v1650 c = *cfg;
  c.effort = c.effort == 2 ? 1 : c.effort;
  int rc = cats_ac3_coupling_init_v1650(s, &c);
  if (!rc)s->effort = cfg->effort;
  return rc;
}
static inline int cats_ac3_coupling_set_v1652(cats_ac3_coupling_v1650 *s, unsigned bitrate, unsigned mode, unsigned effort)
{
  if (effort > 2)return -1;
  int rc = cats_ac3_coupling_set_v1650(s, bitrate, mode, effort == 2 ? 1 : effort);
  if (!rc)s->effort = effort;
  return rc;
}
static inline int cats_ac3_multi_coupling_init_v1652(cats_ac3_multi_coupling_v1651 *s, const cats_ac3_multi_coupling_config_v1651 *cfg)
{
  if (!cfg || cfg->effort > 2)return -1;
  cats_ac3_multi_coupling_config_v1651 c = *cfg;
  c.effort = c.effort == 2 ? 1 : c.effort;
  int rc = cats_ac3_multi_coupling_init_v1651(s, &c);
  if (!rc)s->effort = cfg->effort;
  return rc;
}
static inline int cats_ac3_multi_coupling_set_v1652(cats_ac3_multi_coupling_v1651 *s, unsigned bitrate, unsigned mode, unsigned effort, unsigned mask)
{
  if (effort > 2)return -1;
  int rc = cats_ac3_multi_coupling_set_v1651(s, bitrate, mode, effort == 2 ? 1 : effort, mask);
  if (!rc)s->effort = effort;
  return rc;
}
static inline int cats_eac3_surround_coupling_init_v1652(cats_eac3_surround_coupling_v1651 *s, const cats_eac3_surround_coupling_config_v1651 *cfg)
{
  if (!cfg || cfg->effort > 2)return -1;
  cats_eac3_surround_coupling_config_v1651 c = *cfg;
  c.effort = c.effort == 2 ? 1 : c.effort;
  int rc = cats_eac3_surround_coupling_init_v1651(s, &c);
  if (!rc)s->core.effort = s->dependent.effort = cfg->effort;
  return rc;
}
static inline int cats_eac3_surround_coupling_set_v1652(cats_eac3_surround_coupling_v1651 *s, unsigned core, unsigned dep, unsigned mode, unsigned effort, unsigned core_mask, unsigned dep_mask, unsigned cap)
{
  if (effort > 2)return -1;
  int rc = cats_eac3_surround_coupling_set_v1651(s, core, dep, mode, effort == 2 ? 1 : effort, core_mask, dep_mask, cap);
  if (!rc)s->core.effort = s->dependent.effort = effort;
  return rc;
}
/* v1653 effort 3 adds adaptive partitions and per-channel updates. */
static inline int cats_ac3_coupling_init_v1653(cats_ac3_coupling_v1650 *s, const cats_ac3_coupling_config_v1650 *cfg)
{
  if (!cfg || cfg->effort > 3)return -1;
  cats_ac3_coupling_config_v1650 c = *cfg;
  c.effort = c.effort >= 2 ? 1 : c.effort;
  int rc = cats_ac3_coupling_init_v1650(s, &c);
  if (!rc)s->effort = cfg->effort;
  return rc;
}
static inline int cats_ac3_coupling_set_v1653(cats_ac3_coupling_v1650 *s, unsigned bitrate, unsigned mode, unsigned effort)
{
  if (effort > 3)return -1;
  int rc = cats_ac3_coupling_set_v1650(s, bitrate, mode, effort >= 2 ? 1 : effort);
  if (!rc)s->effort = effort;
  return rc;
}
static inline int cats_ac3_multi_coupling_init_v1653(cats_ac3_multi_coupling_v1651 *s, const cats_ac3_multi_coupling_config_v1651 *cfg)
{
  if (!cfg || cfg->effort > 3)return -1;
  cats_ac3_multi_coupling_config_v1651 c = *cfg;
  c.effort = c.effort >= 2 ? 1 : c.effort;
  int rc = cats_ac3_multi_coupling_init_v1651(s, &c);
  if (!rc)s->effort = cfg->effort;
  return rc;
}
static inline int cats_ac3_multi_coupling_set_v1653(cats_ac3_multi_coupling_v1651 *s, unsigned bitrate, unsigned mode, unsigned effort, unsigned mask)
{
  if (effort > 3)return -1;
  int rc = cats_ac3_multi_coupling_set_v1651(s, bitrate, mode, effort >= 2 ? 1 : effort, mask);
  if (!rc)s->effort = effort;
  return rc;
}
static inline int cats_eac3_surround_coupling_init_v1653(cats_eac3_surround_coupling_v1651 *s, const cats_eac3_surround_coupling_config_v1651 *cfg)
{
  if (!cfg || cfg->effort > 3)return -1;
  cats_eac3_surround_coupling_config_v1651 c = *cfg;
  c.effort = c.effort >= 2 ? 1 : c.effort;
  int rc = cats_eac3_surround_coupling_init_v1651(s, &c);
  if (!rc)s->core.effort = s->dependent.effort = cfg->effort;
  return rc;
}
static inline int cats_eac3_surround_coupling_set_v1653(cats_eac3_surround_coupling_v1651 *s, unsigned core, unsigned dep, unsigned mode, unsigned effort, unsigned core_mask, unsigned dep_mask, unsigned cap)
{
  if (effort > 3)return -1;
  int rc = cats_eac3_surround_coupling_set_v1651(s, core, dep, mode, effort >= 2 ? 1 : effort, core_mask, dep_mask, cap);
  if (!rc)s->core.effort = s->dependent.effort = effort;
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
#ifndef CATS_AC3_API_V1
#define CATS_AC3_API_V1

/* Dolby Digital (AC-3) encode only. opt->bitrate in bit/s, default 192000. */
static inline int cats_ac3__audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n, int enhanced)
{
  cats_ac3_config c;
  cats_ac3_stats st;
  int16_t *s16;
  int rc;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  c.sample_rate = in->sample_rate;
  c.channels = in->channels;
  c.bitrate = (unsigned)(opt && opt->bitrate > 0 ? opt->bitrate : 192000);
  s16 = cats__audio_s16(in);
  if (!s16) {
    return CATS_ERR_NOMEM;
  }
  rc = (enhanced ? cats_ac3_encode_eac3 : cats_ac3_encode)(s16, in->frames * in->channels, &c, out, out_n, &st);
  free(s16);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

static inline int cats_ac3_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  return cats_ac3__audio_encode(in, opt, out, out_n, 0);
}

static inline int cats_eac3_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  return cats_ac3__audio_encode(in, opt, out, out_n, 1);
}

/* Whole-file lossy PCM output. Keep the legacy 16-bit default for callers. */
#ifndef CATS_AUDIO_DECODE_BITS
#define CATS_AUDIO_DECODE_BITS 16
#endif
#if CATS_AUDIO_DECODE_BITS != 16 && CATS_AUDIO_DECODE_BITS != 24 && CATS_AUDIO_DECODE_BITS != 32
#error "CATS_AUDIO_DECODE_BITS must be 16, 24 or 32"
#endif
static inline int cats_ac3__audio_decode(const uint8_t *src, size_t n, cats_audio *out, unsigned enhanced)
{
  cats_ac3_decode_info info;
  size_t count = 0;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 2 || src[0] != 0x0b || src[1] != 0x77) {
    return CATS_ERR_FORMAT;
  }
  if (n < 6) {
    return CATS_ERR_DECODE;
  }
  if ((unsigned)((src[5] >> 3) > 10) != enhanced) {
    return CATS_ERR_FORMAT;
  }
  if (cats_ac3__decode_pcm(src, n, (size_t)1 << 28, NULL, &out->pcm, CATS_AUDIO_DECODE_BITS, &count, &info)) {
    return CATS_ERR_DECODE;
  }
  out->frames = count / info.channels;
  out->channels = info.channels;
  out->sample_rate = info.sample_rate;
  out->bits = CATS_AUDIO_DECODE_BITS;
  return CATS_OK;
}

static inline int cats_ac3_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  return cats_ac3__audio_decode(src, n, out, 0);
}

static inline int cats_eac3_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  return cats_ac3__audio_decode(src, n, out, 1);
}
#endif /* CATS_AC3_API_V1 */

/* ==== cats common API (end) ==== */
