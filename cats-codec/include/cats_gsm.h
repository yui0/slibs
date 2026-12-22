/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_gsm.h - standalone GSM 06.10 full-rate 8 kHz mono speech coder.
 * v1411: native analysis/synthesis, 33-byte GSM and WAV49 packing.
 * Arithmetic and parameters checked against the public GSM 06.10 description
 * and the TU Berlin libgsm reference.
 *
 * Common decoder: raw GSM 06.10 or RIFF/WAVE with WAV49 packing.
 * The common encoder remains unsupported.
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_gsm_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_gsm_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 */
#ifndef CATS_GSM_H
#define CATS_GSM_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_GSM_LIMIT ((size_t)128*1024*1024)
typedef struct {
  unsigned lar[8], lag[4], gain[4], grid[4], amp[4], pulse[4][13];
} cats_gsm_parameters;
typedef struct {
  int hist[120], lar[8], u[8], z1, mp;
  int32_t z2;
} cats_gsm_encoder;
typedef struct {
  int hist[120], lar[8], v[9], msr;
  unsigned lag;
} cats_gsm_decoder;
static const int cats_gsm__mic[8] = {-32, -32, -16, -16, -8, -8, -4, -4};
static const int cats_gsm__b[8] = {0, 0, 2048, -2560, 94, -1792, -341, -1144};
static const int cats_gsm__inva[8] = {13107, 13107, 13107, 13107, 19223, 17476, 31454, 29708};
static const unsigned cats_gsm__lw[8] = {6, 6, 5, 5, 4, 4, 3, 3};
static const int cats_gsm__gain[4] = {3277, 11469, 21299, 32767};
static const int cats_gsm__fac[8] = {18431, 20479, 22527, 24575, 26623, 28671, 30719, 32767};
static const int cats_gsm__h[11] = {-134, -374, 0, 2054, 5741, 8192, 5741, 2054, 0, -374, -134};
static inline int cats_gsm__sat(int64_t x)
{
  return x > 32767 ? 32767 : x < -32768 ? -32768 : (int)x;
}
static inline int32_t cats_gsm__sat32(int64_t x)
{
  return x > INT32_MAX ? INT32_MAX : x < INT32_MIN ? INT32_MIN : (int32_t)x;
}
static inline int cats_gsm__shr(int64_t x, unsigned n)
{
  int64_t d = (int64_t)1 << n;
  return (int)(x >= 0 ? x / d : -((-x + d - 1) / d));
}
static inline int cats_gsm__mul(int a, int b)
{
  return cats_gsm__sat(cats_gsm__shr((int64_t)a * b + 16384, 15));
}
static inline void cats_gsm_encoder_init(cats_gsm_encoder*s)
{
  if (s)memset(s, 0, sizeof(*s));
}
static inline void cats_gsm_decoder_init(cats_gsm_decoder*s)
{
  if (s) {
    memset(s, 0, sizeof(*s));
    s->lag = 40;
  }
}
static inline int cats_gsm__lar(unsigned i, unsigned code)
{
  int x = cats_gsm__sat(((int)code + cats_gsm__mic[i]) * 1024 - 2 * cats_gsm__b[i]);
  return cats_gsm__sat(2 * cats_gsm__mul(x, cats_gsm__inva[i]));
}
static inline int cats_gsm__rp(int x)
{
  int a = x < 0 ? (x == -32768 ? 32767 : -x) : x;
  int y = a < 11059 ? 2 * a : a < 20070 ? a + 11059 : (a / 4) +26112;
  return x < 0 ? -y : y;
}
static inline void cats_gsm__interp(const int*old, const int*cur, unsigned seg, int*r)
{
  for (unsigned i = 0; i < 8; i++) {
    int x = seg == 0 ? cats_gsm__sat(cats_gsm__shr(old[i], 2) + cats_gsm__shr(old[i], 1) + cats_gsm__shr(cur[i], 2)) : seg == 1 ? cats_gsm__sat(cats_gsm__shr(old[i], 1) + cats_gsm__shr(cur[i], 1)) : seg == 2 ? cats_gsm__sat(cats_gsm__shr(old[i], 2) + cats_gsm__shr(cur[i], 2) + cats_gsm__shr(cur[i], 1)) : cur[i];
    r[i] = cats_gsm__rp(x);
  }
}
static inline int cats_gsm__pulse(unsigned amp, unsigned code)
{
  int e = amp > 15 ? (int)(amp >> 3) -1 : 0, m = (int)amp - e * 8;
  if (!m) {
    e = -4;
    m = 7;
  } else {
    while (m <= 7) {
      m = 2 * m + 1;
      e--;
    }
    m -= 8;
  }
  unsigned sh = (unsigned)(6 - e);
  int x = cats_gsm__mul(cats_gsm__fac[m], ((int)code * 2 - 7) * 4096);
  return cats_gsm__shr(cats_gsm__sat(x + (sh ? (1 << (sh - 1)) : 0)), sh);
}
static inline void cats_gsm__put(uint8_t*b, unsigned*pos, unsigned v, unsigned n, int le)
{
  for (unsigned i = 0; i < n; i++) {
    unsigned p = (*pos)++;
    unsigned bit = le ? (v >> i) & 1u : (v >> (n - 1 - i)) & 1u;
    b[p / 8] |= (uint8_t)(bit << (le ? p % 8 : 7 - p % 8));
  }
}
static inline unsigned cats_gsm__get(const uint8_t*b, unsigned*pos, unsigned n, int le)
{
  unsigned v = 0;
  for (unsigned i = 0; i < n; i++) {
    unsigned p = (*pos)++;
    unsigned bit = (b[p / 8] >> (le ? p % 8 : 7 - p % 8)) & 1u;
    if (le)v |= bit << i;
    else v = (v << 1) | bit;
  }
  return v;
}
static inline void cats_gsm__pack(uint8_t*b, unsigned*pos, int le, const cats_gsm_parameters*p)
{
  for (unsigned i = 0; i < 8; i++)cats_gsm__put(b, pos, p->lar[i], cats_gsm__lw[i], le);
  for (unsigned s = 0; s < 4; s++) {
    cats_gsm__put(b, pos, p->lag[s], 7, le);
    cats_gsm__put(b, pos, p->gain[s], 2, le);
    cats_gsm__put(b, pos, p->grid[s], 2, le);
    cats_gsm__put(b, pos, p->amp[s], 6, le);
    for (unsigned i = 0; i < 13; i++)cats_gsm__put(b, pos, p->pulse[s][i], 3, le);
  }
}
static inline void cats_gsm__unpack(const uint8_t*b, unsigned*pos, int le, cats_gsm_parameters*p)
{
  for (unsigned i = 0; i < 8; i++)p->lar[i] = cats_gsm__get(b, pos, cats_gsm__lw[i], le);
  for (unsigned s = 0; s < 4; s++) {
    p->lag[s] = cats_gsm__get(b, pos, 7, le);
    p->gain[s] = cats_gsm__get(b, pos, 2, le);
    p->grid[s] = cats_gsm__get(b, pos, 2, le);
    p->amp[s] = cats_gsm__get(b, pos, 6, le);
    for (unsigned i = 0; i < 13; i++)p->pulse[s][i] = cats_gsm__get(b, pos, 3, le);
  }
}
static inline void cats_gsm__synth(cats_gsm_decoder*s, const cats_gsm_parameters*p, int16_t*out)
{
  int cur[8], dr[160], r[8];
  for (unsigned i = 0; i < 8; i++)cur[i] = cats_gsm__lar(i, p->lar[i]);
  for (unsigned k = 0; k < 4; k++) {
    unsigned lag = p->lag[k];
    if (lag < 40 || lag > 120)lag = s->lag;
    if (lag < 40 || lag > 120)lag = 40;
    s->lag = lag;
    int tmp[40] = {0};
    for (unsigned i = 0; i < 13; i++)tmp[p->grid[k] + 3 * i] = cats_gsm__pulse(p->amp[k], p->pulse[k][i]);
    for (unsigned i = 0; i < 40; i++)dr[k * 40 + i] = cats_gsm__sat(tmp[i] + cats_gsm__mul(cats_gsm__gain[p->gain[k]], s->hist[120 - lag + i]));
    memmove(s->hist, s->hist + 40, 80 * sizeof(int));
    memcpy(s->hist + 80, dr + 40 * k, 40 * sizeof(int));
  }
  for (unsigned j = 0; j < 160; j++) {
    if (j == 0 || j == 13 || j == 27 || j == 40)cats_gsm__interp(s->lar, cur, j == 0 ? 0 : j == 13 ? 1 : j == 27 ? 2 : 3, r);
    int v = dr[j];
    for (int i = 7; i >= 0; i--) {
      v = cats_gsm__sat(v - cats_gsm__mul(r[i], s->v[i]));
      s->v[i + 1] = cats_gsm__sat(s->v[i] + cats_gsm__mul(r[i], v));
    }
    s->v[0] = v;
    s->msr = cats_gsm__sat(v + cats_gsm__mul(s->msr, 28180));
    out[j] = (int16_t)(cats_gsm__shr(cats_gsm__sat(2 * s->msr), 3) * 8);
  }
  memcpy(s->lar, cur, sizeof(cur));
}
static inline void cats_gsm__analysis(cats_gsm_encoder*s, const int16_t*in, cats_gsm_parameters*p)
{
  int x[160], d[160], cur[8], rp[8];
  double cor[9] = {0}, a[9] = {0}, e;
  for (unsigned j = 0; j < 160; j++) {
    int so = cats_gsm__shr(in[j], 3) * 4, delta = so - s->z1;
    s->z1 = so;
    int ms = cats_gsm__shr(s->z2, 15), ls = (int)((int64_t)s->z2 - (int64_t)ms * 32768);
    s->z2 = cats_gsm__sat32((int64_t)delta * 32768 + cats_gsm__mul(ls, 32735) + (int64_t)ms * 32735);
    int m = cats_gsm__shr(cats_gsm__sat32((int64_t)s->z2 + 16384), 15);
    x[j] = cats_gsm__sat(m + cats_gsm__mul(s->mp, -28180));
    s->mp = m;
  }
  for (unsigned i = 0; i <= 8; i++) {
    for (unsigned j = i; j < 160; j++)cor[i] += (double)x[j] * x[j - i];
  }
  e = cor[0];
  a[0] = 1;
  for (unsigned i = 1; i <= 8; i++) {
    double k = 0;
    if (e > 1) {
      k = cor[i];
      for (unsigned j = 1; j < i; j++)k += a[j] * cor[i - j];
      k = -k / e;
      if (k > 0.999)k = 0.999;
      if (k < -0.999)k = -0.999;
    }
    double next[9] = {0};
    next[0] = 1;
    next[i] = k;
    for (unsigned j = 1; j < i; j++)next[j] = a[j] + k * a[i - j];
    memcpy(a, next, sizeof(a));
    e *= 1 - k * k;
    int q = (int)(k * 32768.0), ab = q < 0 ? -q : q;
    int lar = ab < 22118 ? ab / 2 : ab < 31130 ? ab - 11059 : (ab - 26112) * 4;
    if (q < 0)lar = -lar;
    int best = INT32_MAX;
    unsigned code = 0;
    for (unsigned c = 0; c < (1u << cats_gsm__lw[i - 1]); c++) {
      int z = cats_gsm__lar(i - 1, c), err = z - lar;
      if (err < 0)err = -err;
      if (err < best) {
        best = err;
        code = c;
      }
    }
    p->lar[i - 1] = code;
    cur[i - 1] = cats_gsm__lar(i - 1, code);
  }
  for (unsigned j = 0; j < 160; j++) {
    if (j == 0 || j == 13 || j == 27 || j == 40)cats_gsm__interp(s->lar, cur, j == 0 ? 0 : j == 13 ? 1 : j == 27 ? 2 : 3, rp);
    int di = x[j], sav = di;
    for (unsigned i = 0; i < 8; i++) {
      int u = s->u[i];
      s->u[i] = sav;
      sav = cats_gsm__sat(u + cats_gsm__mul(rp[i], di));
      di = cats_gsm__sat(di + cats_gsm__mul(rp[i], u));
    }
    d[j] = di;
  }
  memcpy(s->lar, cur, sizeof(cur));
  for (unsigned k = 0; k < 4; k++) {
    int64_t best = INT64_MAX;
    unsigned lag = 40, gain = 0;
    int residual[40], pred[40], weighted[40];
    for (unsigned l = 40; l <= 120; l++)for (unsigned g = 0; g < 4; g++) {
        int64_t score = 0;
        for (unsigned j = 0; j < 40; j++) {
          int z = cats_gsm__sat(d[k * 40 + j] - cats_gsm__mul(cats_gsm__gain[g], s->hist[120 - l + j]));
          score += (int64_t)z * z;
        }
        if (score < best) {
          best = score;
          lag = l;
          gain = g;
        }
      }
    for (unsigned j = 0; j < 40; j++) {
      pred[j] = cats_gsm__mul(cats_gsm__gain[gain], s->hist[120 - lag + j]);
      residual[j] = cats_gsm__sat(d[k * 40 + j] - pred[j]);
    }
    for (int j = 0; j < 40; j++) {
      int64_t sum = 4096;
      for (int i = 0; i < 11; i++) {
        int z = j + i - 5;
        if (z >= 0 && z < 40)sum += (int64_t)residual[z] * cats_gsm__h[i];
      }
      weighted[j] = cats_gsm__sat(cats_gsm__shr(sum, 13));
    }
    unsigned grid = 0, amp = 0;
    int64_t energy = -1;
    for (unsigned g = 0; g < 4; g++) {
      int64_t v = 0;
      for (unsigned j = 0; j < 13; j++) {
        int t = weighted[g + 3 * j];
        v += (int64_t)t * t;
      }
      if (v > energy) {
        energy = v;
        grid = g;
      }
    }
    best = INT64_MAX;
    unsigned codes[13] = {0};
    for (unsigned ac = 0; ac < 64; ac++) {
      int v[8];
      unsigned tmp[13];
      int64_t score = 0;
      for (unsigned c = 0; c < 8; c++)v[c] = cats_gsm__pulse(ac, c);
      for (unsigned j = 0; j < 13; j++) {
        int z = weighted[grid + 3 * j];
        int64_t mn = INT64_MAX;
        unsigned sel = 0;
        for (unsigned c = 0; c < 8; c++) {
          int err = z - v[c];
          int64_t sq = (int64_t)err * err;
          if (sq < mn) {
            mn = sq;
            sel = c;
          }
        }
        tmp[j] = sel;
        score += mn;
      }
      if (score < best) {
        best = score;
        amp = ac;
        memcpy(codes, tmp, sizeof(codes));
      }
    }
    p->lag[k] = lag;
    p->gain[k] = gain;
    p->grid[k] = grid;
    p->amp[k] = amp;
    memcpy(p->pulse[k], codes, sizeof(codes));
    int recon[40] = {0};
    for (unsigned j = 0; j < 13; j++)recon[grid + 3 * j] = cats_gsm__pulse(amp, codes[j]);
    memmove(s->hist, s->hist + 40, 80 * sizeof(int));
    for (unsigned j = 0; j < 40; j++)s->hist[80 + j] = cats_gsm__sat(pred[j] + recon[j]);
  }
}
/* Call init once per stream. Buffer lengths are fixed by the API. */
static inline int cats_gsm_encode_frame(cats_gsm_encoder*s, const int16_t*pcm, uint8_t*out)
{
  if (!s || !pcm || !out)return -1;
  cats_gsm_parameters p;
  unsigned pos = 4;
  cats_gsm__analysis(s, pcm, &p);
  memset(out, 0, 33);
  out[0] = 0xd0;
  cats_gsm__pack(out, &pos, 0, &p);
  return 0;
}
static inline int cats_gsm_decode_frame(cats_gsm_decoder*s, const uint8_t*in, int16_t*pcm)
{
  if (!s || !in || !pcm || (in[0] >> 4) != 13)return -1;
  cats_gsm_parameters p;
  unsigned pos = 4;
  cats_gsm__unpack(in, &pos, 0, &p);
  cats_gsm__synth(s, &p, pcm);
  return 0;
}
static inline int cats_gsm_encode_wav49(cats_gsm_encoder*s, const int16_t*pcm, uint8_t*out)
{
  if (!s || !pcm || !out)return -1;
  unsigned pos = 0;
  memset(out, 0, 65);
  for (unsigned i = 0; i < 2; i++) {
    cats_gsm_parameters p;
    cats_gsm__analysis(s, pcm + 160 * i, &p);
    cats_gsm__pack(out, &pos, 1, &p);
  }
  return 0;
}
static inline int cats_gsm_decode_wav49(cats_gsm_decoder*s, const uint8_t*in, int16_t*pcm)
{
  if (!s || !in || !pcm)return -1;
  unsigned pos = 0;
  for (unsigned i = 0; i < 2; i++) {
    cats_gsm_parameters p;
    cats_gsm__unpack(in, &pos, 1, &p);
    cats_gsm__synth(s, &p, pcm + 160 * i);
  }
  return 0;
}
static inline unsigned cats_gsm__r16(const uint8_t*p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8);
}
static inline uint32_t cats_gsm__r32(const uint8_t*p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void cats_gsm__w16(uint8_t*p, unsigned x)
{
  p[0] = (uint8_t)x;
  p[1] = (uint8_t)(x >> 8);
}
static inline void cats_gsm__w32(uint8_t*p, uint32_t x)
{
  for (unsigned i = 0; i < 4; i++)p[i] = (uint8_t)(x >> (8 * i));
}
/* Sequence APIs take sample counts, not bytes; outputs are malloc-owned. */
static inline int cats_gsm_encode(const int16_t*pcm, size_t count, int wav49, uint8_t**out, size_t*bytes)
{
  if (!pcm || !count || count > CATS_GSM_LIMIT / 2 || !out || !bytes || (wav49 != 0 && wav49 != 1))return -1;
  size_t ns = wav49 ? 320 : 160, nb = wav49 ? 65 : 33, blocks = (count + ns - 1) / ns;
  if (blocks > CATS_GSM_LIMIT / 2 / ns)return -1;
  uint8_t*q = (uint8_t*)malloc(blocks * nb);
  if (!q)return -2;
  cats_gsm_encoder s;
  cats_gsm_encoder_init(&s);
  for (size_t i = 0; i < blocks; i++) {
    int16_t buf[320] = {0};
    size_t rem = count - i * ns;
    if (rem > ns)rem = ns;
    memcpy(buf, pcm + i * ns, rem * sizeof(int16_t));
    if (wav49)cats_gsm_encode_wav49(&s, buf, q + i * nb);
    else cats_gsm_encode_frame(&s, buf, q + i * nb);
  }
  *out = q;
  *bytes = blocks * nb;
  return 0;
}
static inline int cats_gsm_decode(const uint8_t*in, size_t bytes, int wav49, size_t max_samples, int16_t**out, size_t*count)
{
  if (!in || !bytes || !out || !count || (wav49 != 0 && wav49 != 1))return -1;
  size_t ns = wav49 ? 320 : 160, nb = wav49 ? 65 : 33, blocks = bytes / nb;
  if (bytes % nb || blocks > CATS_GSM_LIMIT / 2 / ns || blocks > max_samples / ns)return -1;
  int16_t*q = (int16_t*)malloc(blocks * ns * sizeof(int16_t));
  if (!q)return -2;
  cats_gsm_decoder s;
  cats_gsm_decoder_init(&s);
  for (size_t i = 0; i < blocks; i++) {
    int rc = wav49 ? cats_gsm_decode_wav49(&s, in + i * nb, q + i * ns) : cats_gsm_decode_frame(&s, in + i * nb, q + i * ns);
    if (rc) {
      free(q);
      return rc;
    }
  }
  *out = q;
  *count = blocks * ns;
  return 0;
}
static inline int cats_gsm_encode_wav(const int16_t*pcm, size_t count, uint8_t**out, size_t*bytes)
{
  if (!out || !bytes)return -1;
  uint8_t*data = NULL;
  size_t n = 0;
  int rc = cats_gsm_encode(pcm, count, 1, &data, &n);
  if (rc)return rc;
  size_t total = 60 + n + (n & 1);
  uint8_t*q = (uint8_t*)calloc(total, 1);
  if (!q) {
    free(data);
    return -2;
  }
  memcpy(q, "RIFF", 4);
  cats_gsm__w32(q + 4, (uint32_t)(total - 8));
  memcpy(q + 8, "WAVEfmt ", 8);
  cats_gsm__w32(q + 16, 20);
  cats_gsm__w16(q + 20, 49);
  cats_gsm__w16(q + 22, 1);
  cats_gsm__w32(q + 24, 8000);
  cats_gsm__w32(q + 28, 1625);
  cats_gsm__w16(q + 32, 65);
  cats_gsm__w16(q + 36, 2);
  cats_gsm__w16(q + 38, 320);
  memcpy(q + 40, "fact", 4);
  cats_gsm__w32(q + 44, 4);
  cats_gsm__w32(q + 48, (uint32_t)count);
  memcpy(q + 52, "data", 4);
  cats_gsm__w32(q + 56, (uint32_t)n);
  memcpy(q + 60, data, n);
  free(data);
  *out = q;
  *bytes = total;
  return 0;
}
static inline int cats_gsm_decode_wav(const uint8_t*in, size_t bytes, size_t max_samples, int16_t**out, size_t*count)
{
  if (!in || bytes < 12 || !out || !count || memcmp(in, "RIFF", 4) || memcmp(in + 8, "WAVE", 4))return -1;
  size_t end = (size_t)cats_gsm__r32(in + 4);
  if (end > bytes - 8 || end < 4)return -1;
  end += 8;
  size_t dn = 0, fact = 0;
  const uint8_t*d = NULL;
  int fmt = 0, havefact = 0;
  for (size_t p = 12; p < end;) {
    if (end - p < 8)return -1;
    size_t n = cats_gsm__r32(in + p + 4);
    const uint8_t*b = in + p + 8;
    if (n > end - p - 8)return -1;
    if (!memcmp(in + p, "fmt ", 4)) {
      if (fmt || n < 20 || cats_gsm__r16(b) != 49 || cats_gsm__r16(b + 2) != 1 || cats_gsm__r32(b + 4) != 8000 || cats_gsm__r16(b + 12) != 65 || cats_gsm__r16(b + 16) < 2 || cats_gsm__r16(b + 18) != 320)return -1;
      fmt = 1;
    } else if (!memcmp(in + p, "fact", 4)) {
      if (havefact || n < 4)return -1;
      fact = cats_gsm__r32(b);
      havefact = 1;
    } else if (!memcmp(in + p, "data", 4)) {
      if (d)return -1;
      d = b;
      dn = n;
    }
    size_t skip = n + (n & 1);
    if (skip > end - p - 8)return -1;
    p += 8 + skip;
  }
  if (!fmt || !d || !dn || dn % 65)return -1;
  if (dn / 65 > CATS_GSM_LIMIT / 2 / 320)return -1;
  size_t padded = dn / 65 * 320;
  size_t wanted = havefact ? fact : padded;
  if (!wanted || wanted > padded || padded - wanted >= 320 || wanted > max_samples)return -1;
  int16_t*q = NULL;
  size_t n = 0;
  int rc = cats_gsm_decode(d, dn, 1, padded, &q, &n);
  if (rc)return rc;
  *out = q;
  *count = wanted;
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
#ifndef CATS_GSM_API_V1
#define CATS_GSM_API_V1

static inline int cats_gsm_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  int wave = n >= 12 && !memcmp(src, "RIFF", 4) && !memcmp(src + 8, "WAVE", 4);
  if (!wave && (!n || n % 33 || (src[0] >> 4) != 13)) return CATS_ERR_FORMAT;
  int16_t *samples = NULL;
  size_t count = 0;
  int rc = wave ? cats_gsm_decode_wav(src, n, CATS_GSM_LIMIT / 2, &samples, &count)
                : cats_gsm_decode(src, n, 0, CATS_GSM_LIMIT / 2, &samples, &count);
  if (rc) return rc == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  rc = cats__audio_from_s16(out, samples, count, 1, 8000);
  free(samples);
  return rc;
}

/* Raw GSM 06.10 frames (.gsm). The codec is defined for 8 kHz mono only: convert first. */
static inline int cats_gsm_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)opt;
  if (!in || !in->pcm || !in->frames || !out || !out_n) return CATS_ERR_ARG;
  if (in->channels != 1 || in->sample_rate != 8000) return CATS_ERR_UNSUPPORTED;
  int16_t *pcm = cats__audio_s16(in);
  if (!pcm) return CATS_ERR_NOMEM;
  int rc = cats_gsm_encode(pcm, in->frames, 0, out, out_n);
  free(pcm);
  return rc == -2 ? CATS_ERR_NOMEM : rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_GSM_API_V1 */

/* ==== cats common API (end) ==== */
