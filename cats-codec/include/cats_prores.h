/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * ProRes progressive 10-bit 4:2:2 / 4:4:4 encoder, SMPTE RDD 36:2015
 * (sections 5-7). Standalone C99/C++11; libc/libm only.
 * No Apple certification or named commercial profile compliance claimed.
 *
 * Basic usage:
 *	#include "cats_prores.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_prores_encode_frame()
 *	//   cats_prores_encode_mov()
 *	//   cats_prores_decode_frame()
 *	//   cats_prores_encode_frame_ex()
 *	//   cats_prores_decode_stream()
 *	//   cats_prores_encode_mov_ex()
 */
#ifndef CATS_PRORES_H
#define CATS_PRORES_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned width, height, chroma, quant_index, slice_log2, frame_rate_code;
  size_t max_frame_bytes;
} cats_prores_config;
typedef struct {
  size_t bytes, slices, nonzero_ac;
  unsigned max_quant_index;
} cats_prores_stats;
typedef struct {
  uint8_t *p;
  size_t bits, cap;
  int failed;
} cats_prores__writer;
static inline void cats_prores__bits(cats_prores__writer *b, unsigned n, unsigned v)
{
  if (b->failed)return;
  if (n > 32 || b->bits > SIZE_MAX - n - 7u) {
    b->failed = 1;
    return;
  }
  size_t need = (b->bits + n + 7u) / 8u;
  if (need > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        b->failed = 1;
        return;
      }
      cap *= 2;
    }
    uint8_t *p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->failed = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  for (unsigned i = n; i; i--) {
    unsigned s = 7u-(unsigned)(b->bits & 7u);
    size_t j = b->bits / 8u;
    if (s == 7)b->p[j] = 0;
    b->p[j] |= (uint8_t)(((v >> (i - 1)) & 1u) << s);
    b->bits++;
  }
}
static inline void cats_prores__align(cats_prores__writer *b)
{
  if (b->bits & 7u)cats_prores__bits(b, 8u-(unsigned)(b->bits & 7u), 0);
}
static inline void cats_prores__patch(uint8_t *p, unsigned n, uint32_t v)
{
  while (n) {
    p[--n] = (uint8_t)v;
    v >>= 8;
  }
}
static inline void cats_prores__eg(cats_prores__writer *b, unsigned k, unsigned val)
{
  unsigned z = val + (1u << k), l = 0;
  for (unsigned t = z; t > 1; t >>= 1)l++;
  cats_prores__bits(b, l - k, 0);
  cats_prores__bits(b, l + 1, z);
}
static inline void cats_prores__combo(cats_prores__writer *b, unsigned r, unsigned k, unsigned e, unsigned val)
{
  unsigned lim = (r + 1u) << k;
  if (val < lim) {
    cats_prores__bits(b, val >> k, 0);
    cats_prores__bits(b, 1, 1);
    cats_prores__bits(b, k, val);
  } else {
    cats_prores__bits(b, r + 1u, 0);
    cats_prores__eg(b, e, val - lim);
  }
}
static inline unsigned cats_prores__abs(int n)
{
  return (unsigned)(n < 0 ? -n : n);
}
static inline unsigned cats_prores__signed(int n)
{
  return cats_prores__abs(n) * 2u-(n < 0);
}
static inline void cats_prores__dc(cats_prores__writer *b, int v, int prev)
{
  unsigned n = cats_prores__signed(prev < 0 ? -v : v), a = cats_prores__abs(prev);
  if (a == 2)cats_prores__combo(b, 1, 2, 3, n);
  else cats_prores__eg(b, a > 2 ? 3 : a, n);
}
static inline void cats_prores__run(cats_prores__writer *b, unsigned n, unsigned prev)
{
  if (prev < 2)cats_prores__combo(b, 2, 0, 1, n);
  else if (prev < 4)cats_prores__combo(b, 1, 0, 1, n);
  else if (prev == 4)cats_prores__eg(b, 0, n);
  else if (prev < 9)cats_prores__combo(b, 1, 1, 2, n);
  else cats_prores__eg(b, prev < 15 ? 1 : 2, n);
}
static inline void cats_prores__level(cats_prores__writer *b, unsigned n, unsigned prev)
{
  if (prev == 0)cats_prores__combo(b, 2, 0, 2, n);
  else if (prev == 1)cats_prores__combo(b, 1, 0, 1, n);
  else if (prev == 2)cats_prores__combo(b, 2, 0, 1, n);
  else cats_prores__eg(b, prev == 3 ? 0 : prev < 8 ? 1 : 2, n);
}
/* RDD 36 Figure 4, inverse of the scan-index matrix. */
static const uint8_t cats_prores__scan[64] = {0, 1, 8, 9, 2, 3, 10, 11, 16, 17, 24, 25, 18, 19, 26, 27, 4, 5, 12, 20, 13, 6, 7, 14, 21, 28, 29, 22, 15, 23, 30, 31, 32, 33, 40, 48, 41, 34, 35, 42, 49, 56, 57, 50, 43, 36, 37, 44, 51, 58, 59, 52, 45, 38, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
/* Orthogonal DCT on normalized signed 9-bit samples. Quantization uses
 * RDD36 default W=4: QF = round(8*F/(4*qScale)). */
static inline void cats_prores__dct(const uint16_t *p, unsigned w, unsigned h, unsigned bx, unsigned by, const double *basis, double *out)
{
  double tmp[64];
  for (unsigned y = 0; y < 8; y++)for (unsigned u = 0; u < 8; u++) {
      double a = 0;
      unsigned yy = by + y < h ? by + y : h - 1;
      for (unsigned x = 0; x < 8; x++) {
        unsigned xx = bx + x < w ? bx + x : w - 1;
        a += ((double)p[(size_t)yy * w + xx] * 0.5 - 256.0) * basis[u * 8 + x];
      }
      tmp[y * 8 + u] = a;
    }
  for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
      double a = 0;
      for (unsigned y = 0; y < 8; y++)a += tmp[y * 8 + u] * basis[v * 8 + y];
      out[v * 8 + u] = a;
    }
}
static inline void cats_prores__plane(cats_prores__writer *b, const double *d, unsigned nb, unsigned q, size_t *nz)
{
  int coeff[32][64];
  double factor = 2.0 / (q <= 128 ? q : 128 + 4 * (q - 128));
  for (unsigned i = 0; i < nb; i++)for (unsigned k = 0; k < 64; k++) {
      double v = d[i * 64 + cats_prores__scan[k]] * factor;
      coeff[i][k] = (int)(v < 0 ? ceil(v - 0.5) : floor(v + 0.5));
    }
  cats_prores__eg(b, 5, cats_prores__signed(coeff[0][0]));
  int prev = 3;
  for (unsigned i = 1; i < nb; i++) {
    int diff = coeff[i][0] - coeff[i - 1][0];
    cats_prores__dc(b, diff, prev);
    prev = diff;
  }
  unsigned run = 0, last_run = 4, last_level = 1;
  for (unsigned k = 1; k < 64; k++)for (unsigned i = 0; i < nb; i++) {
      int v = coeff[i][k];
      if (!v) {
        run++;
        continue;
      }
      unsigned a = cats_prores__abs(v) -1;
      cats_prores__run(b, run, last_run);
      cats_prores__level(b, a, last_level);
      cats_prores__bits(b, 1, v < 0);
      last_run = run;
      last_level = a;
      run = 0;
      (*nz)++;
    }
  cats_prores__align(b);
}
/* Tight planar 10-bit uint16_t Y,Cb,Cr (host endian). One frame per call.
 * chroma=422 or 444, width even for 422; h/w up to 8192; q=1..224;
 * slice_log2=0..3; optional hard frame byte budget (0=no limit).
 * 0 success; -1 input; -2 allocation; -3 budget or syntax size limit.
 * On success caller frees *out; no outputs/stats modified on failure. */
static inline int cats_prores_encode_frame(const uint16_t *src, size_t samples, const cats_prores_config *c, uint8_t **out, size_t *out_bytes, cats_prores_stats *stats)
{
  if (!src || !c || !out || !out_bytes || !c->width || !c->height || c->width > 8192 || c->height > 8192 || (c->chroma != 422 && c->chroma != 444) || (c->chroma == 422 && (c->width & 1u)) || !c->quant_index || c->quant_index > 224 || c->slice_log2 > 3 || c->frame_rate_code > 11)return -1;
  unsigned w = c->width, h = c->height, cw = c->chroma == 422 ? w / 2 : w, mw = (w + 15) / 16, mh = (h + 15) / 16, desired = 1u << c->slice_log2;
  size_t pixels = (size_t)w * h, cp = (size_t)cw * h;
  if (samples != pixels + 2 * cp)return -1;
  for (size_t i = 0; i < samples; i++)if (src[i] > 1023)return -1;
  unsigned sr = mw / desired, rem = mw % desired;
  for (; rem; rem >>= 1)sr += rem & 1u;
  size_t ns = (size_t)sr * mh;
  if (ns > 65535)return -3;
  double basis[64];
  for (unsigned u = 0; u < 8; u++)for (unsigned x = 0; x < 8; x++)basis[u * 8 + x] = (u ? 0.5 : 0.3535533905932737622) * cos(3.14159265358979323846 * (2 * x + 1) * u / 16.0);
  /* RDD36 frame/picture/slice layout. Default matrix, unspecified colour metadata. */
  for (unsigned q = c->quant_index; q <= 224;) {
    cats_prores__writer b = {NULL, 0, 0, 0};
    cats_prores_stats st = {0, ns, 0, q};
    cats_prores__bits(&b, 32, 0);
    cats_prores__bits(&b, 32, 0x69637066);
    cats_prores__bits(&b, 16, 20);
    cats_prores__bits(&b, 16, 0);
    cats_prores__bits(&b, 32, 0x63617473);
    cats_prores__bits(&b, 16, w);
    cats_prores__bits(&b, 16, h);
    cats_prores__bits(&b, 8, c->chroma == 422 ? 0x80 : 0xc0);
    cats_prores__bits(&b, 8, 0x10 | c->frame_rate_code);
    cats_prores__bits(&b, 24, 0x020202);
    cats_prores__bits(&b, 8, 0);
    cats_prores__bits(&b, 16, 0);
    size_t pic = b.bits / 8;
    cats_prores__bits(&b, 8, 8u << 3);
    cats_prores__bits(&b, 32, 0);
    cats_prores__bits(&b, 16, (unsigned)ns);
    cats_prores__bits(&b, 8, c->slice_log2 << 4);
    size_t table = b.bits / 8;
    for (size_t i = 0; i < ns; i++)cats_prores__bits(&b, 16, 0);
    size_t idx = 0;
    int too_big = 0;
    for (unsigned my = 0; my < mh && !b.failed && !too_big; my++)for (unsigned mx = 0; mx < mw && !b.failed && !too_big;) {
        unsigned count = desired;
        while (count > mw - mx)count >>= 1;
        size_t start = b.bits / 8;
        cats_prores__bits(&b, 8, 6u << 3);
        cats_prores__bits(&b, 8, q);
        cats_prores__bits(&b, 32, 0);
        for (unsigned ch = 0; ch < 3 && !b.failed; ch++) {
          unsigned pw = ch ? cw : w, mbw = ch && c->chroma == 422 ? 8 : 16, nb = 0;
          const uint16_t *plane = src + (ch ? pixels + (ch - 1) * cp : 0);
          double blocks[32 * 64];
          for (unsigned m = 0; m < count; m++)for (unsigned k = 0; k < mbw / 4; k++) {
              unsigned xx, yy;
              if (ch) {
                xx = (k / 2) * 8;
                yy = (k % 2) * 8;
              } else {
                xx = (k % 2) * 8;
                yy = (k / 2) * 8;
              }
              cats_prores__dct(plane, pw, h, (mx + m)*mbw + xx, my * 16 + yy, basis, blocks + 64 * nb++);
            }
          size_t before = b.bits / 8;
          cats_prores__plane(&b, blocks, nb, q, &st.nonzero_ac);
          size_t bytes = b.bits / 8 - before;
          if (bytes > 65535) {
            too_big = 1;
            break;
          }
          if (!b.failed && ch < 2)cats_prores__patch(b.p + start + 2 + 2 * ch, 2, (uint32_t)bytes);
        }
        if (!b.failed && !too_big) {
          size_t bytes = b.bits / 8 - start;
          if (bytes > 65535)too_big = 1;
          else cats_prores__patch(b.p + table + 2 * idx++, 2, (uint32_t)bytes);
        }
        mx += count;
        if (c->max_frame_bytes && b.bits / 8 > c->max_frame_bytes)too_big = 1;
      }
    if (b.failed) {
      free(b.p);
      return -2;
    }
    size_t bytes = b.bits / 8;
    if (!too_big && idx == ns && bytes <= UINT32_MAX) {
      cats_prores__patch(b.p, 4, (uint32_t)bytes);
      cats_prores__patch(b.p + pic + 1, 4, (uint32_t)(bytes - pic));
      st.bytes = bytes;
      *out = b.p;
      *out_bytes = bytes;
      if (stats) * stats = st;
      return 0;
    }
    free(b.p);
    if (q == 224)break;
    unsigned step = q / 8 + 1;
    q = q + step > 224 ? 224 : q + step;
  }
  return -3;
}
/* Minimal native QuickTime MOV, one progressive ProRes video track, constant
 * frame rate; all samples sync, no audio, no metadata/edit list/large atoms.
 * Uses apcn (422) / ap4h (444) sample entry identifiers for interoperability;
 * not a claim of Apple profile rate-control or certification. */
static inline size_t cats_prores__box(cats_prores__writer *b, uint32_t tag)
{
  size_t at = b->bits / 8;
  cats_prores__bits(b, 32, 0);
  cats_prores__bits(b, 32, tag);
  return at;
}
static inline void cats_prores__close(cats_prores__writer *b, size_t at)
{
  size_t n = b->bits / 8 - at;
  if (!b->failed && n <= UINT32_MAX)cats_prores__patch(b->p + at, 4, (uint32_t)n);
  else b->failed = 1;
}
static inline void cats_prores__zero(cats_prores__writer *b, unsigned bytes)
{
  while (bytes >= 4) {
    cats_prores__bits(b, 32, 0);
    bytes -= 4;
  }
  while (bytes--)cats_prores__bits(b, 8, 0);
}
static inline void cats_prores__identity(cats_prores__writer *b)
{
  static const uint32_t m[9] = {65536, 0, 0, 0, 65536, 0, 0, 0, 0x40000000};
  for (unsigned i = 0; i < 9; i++)cats_prores__bits(b, 32, m[i]);
}
static inline void cats_prores__append(cats_prores__writer *b, const uint8_t *p, size_t n)
{
  if (b->failed)return;
  size_t at = b->bits / 8;
  if ((b->bits & 7u) || n > UINT32_MAX - at || n > (SIZE_MAX - b->bits) / 8) {
    b->failed = 1;
    return;
  }
  size_t need = at + n;
  if (need > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        b->failed = 1;
        return;
      }
      cap *= 2;
    }
    uint8_t *v = (uint8_t*)realloc(b->p, cap);
    if (!v) {
      b->failed = 1;
      return;
    }
    b->p = v;
    b->cap = cap;
  }
  memcpy(b->p + at, p, n);
  b->bits += n * 8;
}
static inline int cats_prores_encode_mov(const uint16_t *src, size_t samples, size_t frames, const cats_prores_config *c, uint8_t **out, size_t *out_bytes, cats_prores_stats *stats)
{
  static const unsigned scale[12] = {0, 24000, 24, 25, 30000, 30, 50, 60000, 60, 100, 120000, 120}, tick[12] = {0, 1001, 1, 1, 1001, 1, 1, 1001, 1, 1, 1001, 1};
  if (!src || !frames || !c || !out || !out_bytes || !c->width || !c->height || c->width > 8192 || c->height > 8192 || (c->chroma != 422 && c->chroma != 444) || (c->chroma == 422 && (c->width & 1u)) || !c->frame_rate_code || c->frame_rate_code > 11 || frames > UINT32_MAX / 8 || frames > SIZE_MAX / (2 * sizeof(uint32_t)))return -1;
  size_t frame_samples = (size_t)c->width * c->height * (c->chroma == 422 ? 2 : 3);
  if (frames > SIZE_MAX / frame_samples || samples != frames * frame_samples || frames > UINT32_MAX / tick[c->frame_rate_code])return -1;
  unsigned timescale = scale[c->frame_rate_code], delta = tick[c->frame_rate_code];
  uint32_t duration = (uint32_t)(frames * delta);
  uint32_t *sizes = (uint32_t*)malloc(frames * 2 * sizeof(uint32_t));
  if (!sizes)return -2;
  uint32_t *offs = sizes + frames;
  cats_prores__writer b = {NULL, 0, 0, 0};
  cats_prores_stats st = {0, 0, 0, 0};
  int rc = -2;
  size_t moov, trak, mdia, minf, dinf, dref, stbl, stsd;
  size_t atom = cats_prores__box(&b, 0x66747970);
  cats_prores__bits(&b, 32, 0x71742020);
  cats_prores__bits(&b, 32, 0);
  cats_prores__bits(&b, 32, 0x71742020);
  cats_prores__close(&b, atom);
  size_t mdat = cats_prores__box(&b, 0x6d646174);
  for (size_t i = 0; i < frames && !b.failed; i++) {
    uint8_t *p = NULL;
    size_t n = 0;
    cats_prores_stats fs;
    int r = cats_prores_encode_frame(src + i * frame_samples, frame_samples, c, &p, &n, &fs);
    if (r) {
      rc = r;
      goto done;
    }
    if (n > UINT32_MAX - b.bits / 8) {
      free(p);
      rc = -3;
      goto done;
    }
    sizes[i] = (uint32_t)n;
    offs[i] = (uint32_t)(b.bits / 8);
    cats_prores__append(&b, p, n);
    free(p);
    st.slices += fs.slices;
    st.nonzero_ac += fs.nonzero_ac;
    if (fs.max_quant_index > st.max_quant_index)st.max_quant_index = fs.max_quant_index;
  }
  cats_prores__close(&b, mdat);
  if (b.failed)goto done;
  moov = cats_prores__box(&b, 0x6d6f6f76);
  atom = cats_prores__box(&b, 0x6d766864);
  cats_prores__zero(&b, 12);
  cats_prores__bits(&b, 32, timescale);
  cats_prores__bits(&b, 32, duration);
  cats_prores__bits(&b, 32, 65536);
  cats_prores__bits(&b, 16, 256);
  cats_prores__zero(&b, 10);
  cats_prores__identity(&b);
  cats_prores__zero(&b, 24);
  cats_prores__bits(&b, 32, 2);
  cats_prores__close(&b, atom);
  trak = cats_prores__box(&b, 0x7472616b);
  atom = cats_prores__box(&b, 0x746b6864);
  cats_prores__bits(&b, 32, 7);
  cats_prores__zero(&b, 8);
  cats_prores__bits(&b, 32, 1);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 32, duration);
  cats_prores__zero(&b, 16);
  cats_prores__identity(&b);
  cats_prores__bits(&b, 32, c->width << 16);
  cats_prores__bits(&b, 32, c->height << 16);
  cats_prores__close(&b, atom);
  mdia = cats_prores__box(&b, 0x6d646961);
  atom = cats_prores__box(&b, 0x6d646864);
  cats_prores__zero(&b, 12);
  cats_prores__bits(&b, 32, timescale);
  cats_prores__bits(&b, 32, duration);
  cats_prores__zero(&b, 4);
  cats_prores__close(&b, atom);
  atom = cats_prores__box(&b, 0x68646c72);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 32, 0x6d686c72);
  cats_prores__bits(&b, 32, 0x76696465);
  cats_prores__zero(&b, 12);
  cats_prores__bits(&b, 8, 4);
  cats_prores__bits(&b, 32, 0x63617473);
  cats_prores__close(&b, atom);
  minf = cats_prores__box(&b, 0x6d696e66);
  atom = cats_prores__box(&b, 0x766d6864);
  cats_prores__bits(&b, 32, 1);
  cats_prores__zero(&b, 8);
  cats_prores__close(&b, atom);
  dinf = cats_prores__box(&b, 0x64696e66);
  dref = cats_prores__box(&b, 0x64726566);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 32, 1);
  atom = cats_prores__box(&b, 0x75726c20);
  cats_prores__bits(&b, 32, 1);
  cats_prores__close(&b, atom);
  cats_prores__close(&b, dref);
  cats_prores__close(&b, dinf);
  stbl = cats_prores__box(&b, 0x7374626c);
  stsd = cats_prores__box(&b, 0x73747364);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 32, 1);
  atom = cats_prores__box(&b, c->chroma == 422 ? 0x6170636e : 0x61703468);
  cats_prores__zero(&b, 6);
  cats_prores__bits(&b, 16, 1);
  cats_prores__zero(&b, 16);
  cats_prores__bits(&b, 16, c->width);
  cats_prores__bits(&b, 16, c->height);
  cats_prores__bits(&b, 32, 0x00480000);
  cats_prores__bits(&b, 32, 0x00480000);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 16, 1);
  cats_prores__bits(&b, 8, 4);
  cats_prores__bits(&b, 32, 0x63617473);
  cats_prores__zero(&b, 27);
  cats_prores__bits(&b, 16, 24);
  cats_prores__bits(&b, 16, 65535);
  cats_prores__close(&b, atom);
  cats_prores__close(&b, stsd);
  atom = cats_prores__box(&b, 0x73747473);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 32, 1);
  cats_prores__bits(&b, 32, (uint32_t)frames);
  cats_prores__bits(&b, 32, delta);
  cats_prores__close(&b, atom);
  atom = cats_prores__box(&b, 0x73747363);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 32, 1);
  cats_prores__bits(&b, 32, 1);
  cats_prores__bits(&b, 32, 1);
  cats_prores__bits(&b, 32, 1);
  cats_prores__close(&b, atom);
  atom = cats_prores__box(&b, 0x7374737a);
  cats_prores__zero(&b, 8);
  cats_prores__bits(&b, 32, (uint32_t)frames);
  for (size_t i = 0; i < frames && !b.failed; i++)cats_prores__bits(&b, 32, sizes[i]);
  cats_prores__close(&b, atom);
  atom = cats_prores__box(&b, 0x7374636f);
  cats_prores__zero(&b, 4);
  cats_prores__bits(&b, 32, (uint32_t)frames);
  for (size_t i = 0; i < frames && !b.failed; i++)cats_prores__bits(&b, 32, offs[i]);
  cats_prores__close(&b, atom);
  cats_prores__close(&b, stbl);
  cats_prores__close(&b, minf);
  cats_prores__close(&b, mdia);
  cats_prores__close(&b, trak);
  cats_prores__close(&b, moov);
  if (!b.failed && b.bits / 8 <= UINT32_MAX) {
    st.bytes = b.bits / 8;
    *out = b.p;
    *out_bytes = st.bytes;
    if (stats) * stats = st;
    free(sizes);
    return 0;
  }
done: free(b.p);
  free(sizes);
  return rc;
}
/* v1423: RDD 36 packet entropy decode, field pictures, lossless alpha,
 * configurable matrices and bounded per-slice quantizer refinement.
 * Independently implemented using the existing CATS RDD36 coding primitives.
 */
typedef struct {
  cats_prores_config base;
  unsigned depth, alpha_bits, profile, interlace;
  /* profile: 0 Proxy,1 LT,2 Standard,3 HQ,4 4444,5 XQ */
  unsigned primaries, transfer, matrix, adaptive, profile_budget;
  const uint8_t *luma_matrix,*chroma_matrix;
  /* natural 8x8 order;
  NULL = default/inherit */
} cats_prores_options;
typedef struct {
  size_t bytes, slices, nonzero_ac, refined_slices, rate_trials;
  unsigned min_quant_index, max_quant_index, uniform_quant_index;
  double coefficient_sse;
} cats_prores_ex_stats;
typedef struct {
  unsigned width, height, chroma, depth, alpha_bits, alpha_depth, interlace;
  unsigned primaries, transfer, matrix, aspect, frame_rate_code;
  size_t samples, frames, slices, bytes;
} cats_prores_info;
static const uint8_t cats_prores__fieldscan[64] = {
  0, 8, 1, 9, 16, 24, 17, 25, 2, 10, 3, 11, 18, 26, 19, 27, 32, 40, 33, 34, 41, 48, 56, 49, 42, 35, 43, 50, 57, 58, 51, 59,
  4, 12, 5, 6, 13, 20, 28, 21, 14, 7, 15, 22, 29, 36, 44, 37, 30, 23, 31, 38, 45, 52, 60, 53, 46, 39, 47, 54, 61, 62, 55, 63
};
static inline unsigned cats_prores__be16(const uint8_t*p)
{
  return ((unsigned)p[0] << 8) | p[1];
}
static inline uint32_t cats_prores__be32(const uint8_t*p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline unsigned cats_prores__qscale(unsigned q)
{
  return q <= 128 ? q : 128 + 4 * (q - 128);
}
static inline void cats_prores__basis(double *b)
{
  for (unsigned u = 0; u < 8; u++)for (unsigned x = 0; x < 8; x++)b[8 * u + x] = (u ? 0.5 : 0.3535533905932737622) * cos(3.14159265358979323846 * (2 * x + 1) * u / 16.0);
}
static inline unsigned cats_prores__clampu(unsigned a, unsigned b)
{
  return a < b ? a : b;
}
static inline size_t cats_prores__ns(unsigned mw, unsigned mh, unsigned log)
{
  unsigned q = mw >> log, r = mw & ((1u << log) -1);
  while (r) {
    q += r & 1;
    r >>= 1;
  }
  return (size_t)q * mh;
}
static inline size_t cats_prores_ex_frame_samples(const cats_prores_options*o)
{
  if (!o)return 0;
  const cats_prores_config*c = &o->base;
  if (!c->width || !c->height || c->width > 8192 || c->height > 8192 || c->slice_log2 > 3 || !c->quant_index || c->quant_index > 224 || c->frame_rate_code > 11 ||
      o->depth < 8 || o->depth > 16 || o->profile > 5 || o->interlace > 2 || (o->interlace && (c->height & 1)) || o->primaries > 255 || o->transfer > 255 || o->matrix > 255 || o->adaptive > 1 || o->profile_budget > 1 ||
      c->chroma != (o->profile < 4 ? 422u : 444u) || (c->chroma == 422 && (c->width & 1)) || (o->alpha_bits && o->alpha_bits != 8 && o->alpha_bits != 16) || (o->alpha_bits && c->chroma != 444))return 0;
  for (unsigned k = 0; k < 64; k++) {
    if (o->luma_matrix && (!o->luma_matrix[k] || o->luma_matrix[k] > 63))return 0;
    if (o->chroma_matrix && (!o->chroma_matrix[k] || o->chroma_matrix[k] > 63))return 0;
  }
  if (cats_prores__ns((c->width + 15) / 16, (c->height + (o->interlace ? 31 : 15)) / (o->interlace ? 32 : 16), c->slice_log2) > 65535)return 0;
  return (size_t)c->width * c->height * (c->chroma == 422 ? 2 : 3) + (o->alpha_bits ? (size_t)c->width * c->height : 0);
}
/* Approximate nominal profile rate at 1920x1080/29.97, scaled by padded MB count.
 * This is an optional application cap, including alpha and headers; not certification. */
static inline size_t cats_prores_profile_frame_budget(const cats_prores_options*o)
{
  static const unsigned mbbits[6] = {184, 417, 601, 900, 1349, 2045};
  if (!cats_prores_ex_frame_samples(o))return 0;
  return ((size_t)((o->base.width + 15) / 16) * ((o->base.height + (o->interlace ? 31 : 15)) / (o->interlace ? 32 : 16)) * (o->interlace ? 2 : 1) * mbbits[o->profile] + 7) / 8;
}
/* CATS frequency-weighted presets (not copied proprietary profile matrices).
 * Used by profile-budget mode only when neither custom matrix was supplied. */
static inline int cats_prores_profile_matrices(unsigned profile, uint8_t*luma, uint8_t*chroma)
{
  if (profile > 5 || !luma || !chroma)return -1;
  for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
      unsigned f = u + v, l, c;
      switch (profile) {
      case 0:
        l = 4 + 2 * f + f * f / 4;
        c = l + f;
        break;
      case 1:
        l = 4 + f + f * f / 8;
        c = l + f / 2;
        break;
      case 2:
        l = 4 + f / 2 + f * f / 16;
        c = l + f / 3;
        break;
      case 3:
      case 4:
        l = 4 + f * f / 64;
        c = l;
        break;
      default:
        l = 2 + f * f / 64;
        c = 4 + f * f / 64;
        break;
      }
      luma[v * 8 + u] = (uint8_t)cats_prores__clampu(l, 63);
      chroma[v * 8 + u] = (uint8_t)cats_prores__clampu(c, 63);
    }
  return 0;
}
typedef struct {
  const uint8_t*p;
  size_t bit, end;
  int bad;
} cats_prores__reader;
static inline unsigned cats_prores__get(cats_prores__reader*r, unsigned n)
{
  unsigned v = 0;
  if (r->bad || n > 24 || r->bit > r->end || n > r->end - r->bit) {
    r->bad = 1;
    return 0;
  }
  while (n--) {
    v = (v << 1)|((r->p[r->bit>>3]>>(7 - (r->bit & 7))) & 1u);
    r->bit++;
  }
  return v;
}
static inline int cats_prores__padding(cats_prores__reader*r)
{
  if (r->bad || r->end - r->bit > 7)return 0;
  return cats_prores__get(r, (unsigned)(r->end - r->bit)) == 0 && !r->bad;
}
static inline unsigned cats_prores__unary(cats_prores__reader*r)
{
  unsigned z = 0;
  while (!r->bad && !cats_prores__get(r, 1)) {
    if (++z > 20) {
      r->bad = 1;
      break;
    }
  }
  return z;
}
static inline unsigned cats_prores__geteg(cats_prores__reader*r, unsigned k)
{
  unsigned z = cats_prores__unary(r);
  if (r->bad || z + k > 20) {
    r->bad = 1;
    return 0;
  }
  return (1u << (z + k)) - (1u << k) + cats_prores__get(r, z + k);
}
static inline unsigned cats_prores__getcombo(cats_prores__reader*r, unsigned sw, unsigned k, unsigned e)
{
  unsigned z = 0;
  while (z <= sw) {
    if (cats_prores__get(r, 1))return (z << k) | cats_prores__get(r, k);
    if (r->bad)return 0;
    z++;
  }
  return ((sw + 1) << k) + cats_prores__geteg(r, e);
}
static inline int cats_prores__unsign(unsigned u)
{
  return (u & 1) ? -(int)((u + 1) / 2) : (int)(u / 2);
}
static inline unsigned cats_prores__getdc(cats_prores__reader*r, unsigned a)
{
  return a == 2 ? cats_prores__getcombo(r, 1, 2, 3) : cats_prores__geteg(r, a > 2 ? 3 : a);
}
static inline unsigned cats_prores__getrun(cats_prores__reader*r, unsigned p)
{
  if (p < 2)return cats_prores__getcombo(r, 2, 0, 1);
  if (p < 4)return cats_prores__getcombo(r, 1, 0, 1);
  if (p == 4)return cats_prores__geteg(r, 0);
  if (p < 9)return cats_prores__getcombo(r, 1, 1, 2);
  return cats_prores__geteg(r, p < 15 ? 1 : 2);
}
static inline unsigned cats_prores__getlevel(cats_prores__reader*r, unsigned p)
{
  if (!p)return cats_prores__getcombo(r, 2, 0, 2);
  if (p == 1)return cats_prores__getcombo(r, 1, 0, 1);
  if (p == 2)return cats_prores__getcombo(r, 2, 0, 1);
  return cats_prores__geteg(r, p == 3 ? 0 : p < 8 ? 1 : 2);
}
static inline int cats_prores__unpack(const uint8_t*p, size_t n, unsigned nb, const uint8_t*scan, int*coeff)
{
  cats_prores__reader r = {p, 0, n * 8, 0};
  int dc = cats_prores__unsign(cats_prores__geteg(&r, 5)), prev = 3;
  memset(coeff, 0, (size_t)nb * 64 * sizeof(int));
  if (r.bad || dc < -32768 || dc > 32767)return 0;
  coeff[0] = dc;
  for (unsigned i = 1; i < nb; i++) {
    int d = cats_prores__unsign(cats_prores__getdc(&r, cats_prores__abs(prev)));
    if (prev < 0)d = -d;
    if (r.bad || d < -65535 || d > 65535)return 0;
    dc += d;
    if (dc < -32768 || dc > 32767)return 0;
    coeff[i * 64] = dc;
    prev = d;
  }
  unsigned pos = nb, run = 4, level = 1;
  while (r.bit < r.end) {
    if (r.end - r.bit <= 7) {
      cats_prores__reader t = r;
      if (cats_prores__padding(&t))return 1;
    }
    run = cats_prores__getrun(&r, run);
    if (r.bad || run >= 64 * nb - pos)return 0;
    pos += run;
    level = cats_prores__getlevel(&r, level);
    unsigned s = cats_prores__get(&r, 1);
    if (r.bad || level > 32767 || (!s && level == 32767))return 0;
    coeff[(pos % nb) * 64 + scan[pos / nb]] = s ? -(int)(level + 1) : (int)(level + 1);
    pos++;
  }
  return !r.bad;
}
static inline void cats_prores__idct(const int*coef, const uint8_t*mat, unsigned q, const double*b, unsigned depth, uint16_t*dst, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned step, unsigned field)
{
  double tmp[64], scale = ldexp(1.0, (int)depth - 12), mid = (double)(1u << (depth - 1));
  unsigned lo = depth >= 10 ? 4 : 1, hi = (1u << depth) -1 - lo;
  for (unsigned v = 0; v < 8; v++)for (unsigned x = 0; x < 8; x++) {
      double s = 0;
      for (unsigned u = 0; u < 8; u++)s += (double)coef[v * 8 + u] * mat[v * 8 + u] * q * b[u * 8 + x];
      tmp[v * 8 + x] = s;
    }
  for (unsigned y = 0; y < 8; y++) {
    unsigned yy = (by + y) * step + field;
    if (yy >= h)break;
    for (unsigned x = 0; x < 8 && bx + x < w; x++) {
      double s = 0;
      for (unsigned v = 0; v < 8; v++)s += tmp[v * 8 + x] * b[v * 8 + y];
      s = floor(s * scale + mid + 0.5);
      dst[(size_t)yy * w + bx + x] = (uint16_t)(s < lo ? lo : s > hi ? hi : s);
    }
  }
}
/* Alpha is raster scanned, modulo-differential; run count follows a zero continuation flag. */
static inline unsigned cats_prores__alpha_scale(unsigned val, unsigned from, unsigned to)
{
  if (to <= from)return val >> (from - to);
  return from == 8 ? ((val << 8)|val)>>(16 - to) : val;
}
static inline int cats_prores__alpha_decode(const uint8_t*p, size_t n, unsigned bits, unsigned outbits, uint16_t*dst, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned count, unsigned step, unsigned field)
{
  cats_prores__reader r = {p, 0, n * 8, 0};
  unsigned mask = (1u << bits) -1, val = mask, total = count * 256, i = 0, roww = count * 16;
  while (i < total) {
    unsigned v;
    if (cats_prores__get(&r, 1))v = cats_prores__get(&r, bits);
    else {
      unsigned u = cats_prores__get(&r, bits == 8 ? 4 : 7);
      int d = (int)(u / 2 + 1);
      v = (unsigned)((u & 1) ? -d : d);
    }
    if (r.bad)return 0;
    val = (val + v)&mask;
    unsigned y = (by + i / roww) * step + field, x = bx + i % roww;
    if (x < w && y < h)dst[(size_t)y * w + x] = (uint16_t)cats_prores__alpha_scale(val, bits, outbits);
    i++;
    if (cats_prores__get(&r, 1)) {
      if (r.bad)return 0;
      continue;
    }
    unsigned run = cats_prores__get(&r, 4);
    if (!run)run = cats_prores__get(&r, 11);
    if (r.bad || !run || run > total - i)return 0;
    while (run--) {
      y = (by + i / roww) * step + field;
      x = bx + i % roww;
      if (x < w && y < h)dst[(size_t)y * w + x] = (uint16_t)cats_prores__alpha_scale(val, bits, outbits);
      i++;
    }
  }
  /* Each difference has a run code, including the final singleton. */
  return cats_prores__padding(&r);
}
static inline int cats_prores__header(const uint8_t*p, size_t n, unsigned depth, unsigned ad, cats_prores_info*i, uint8_t*m, size_t*pos)
{
  if (!p || n < 28 || n > UINT32_MAX || cats_prores__be32(p) != n || cats_prores__be32(p + 4) != 0x69637066)return 0;
  unsigned hs = cats_prores__be16(p + 8), v = cats_prores__be16(p + 10), w = cats_prores__be16(p + 16), h = cats_prores__be16(p + 18), ch = p[20] >> 6, il = (p[20] >> 2) & 3, al = p[25] & 15, flags = p[27] & 3;
  if (hs < 20 || hs > n - 8 || v > 1 || !w || !h || w > 8192 || h > 8192 || (ch != 2 && ch != 3) || il > 2 || (il && (h & 1)) || al > 2 || hs < 20+64*((flags>>1) + (flags & 1)))return 0;
  if (!depth)depth = ch == 2 ? 10 : 12;
  if (depth < 8 || depth > 16 || ad > 16 || (ad && ad < 8))return 0;
  memset(i, 0, sizeof(*i));
  i->width = w;
  i->height = h;
  i->chroma = ch == 2 ? 422 : 444;
  i->depth = depth;
  i->interlace = il;
  i->alpha_bits = al * 8;
  i->alpha_depth = al ? (ad ? ad : al * 8) : 0;
  i->aspect = p[21] >> 4;
  i->frame_rate_code = p[21] & 15;
  i->primaries = p[22];
  i->transfer = p[23];
  i->matrix = p[24];
  i->samples = (size_t)w * h * (1 + (al != 0)) + 2 * (size_t)(ch == 2 ? (w + 1) / 2 : w) * h;
  i->frames = 1;
  i->bytes = n;
  const uint8_t*s = p + 28;
  if (flags & 2) {
    memcpy(m, s, 64);
    s += 64;
  } else memset(m, 4, 64);
  if (flags & 1)memcpy(m + 64, s, 64);
  else memcpy(m + 64, m, 64);
  for (unsigned k = 0; k < 128; k++)if (!m[k])return 0;
  *pos = 8 + hs;
  return 1;
}
static inline int cats_prores_probe(const uint8_t*p, size_t n, cats_prores_info*out)
{
  cats_prores_info i;
  uint8_t m[128];
  size_t pos;
  if (!out || !cats_prores__header(p, n, 0, 0, &i, m, &pos))return -1;
  *out = i;
  return 0;
}
static inline int cats_prores_decode_frame(const uint8_t*p, size_t n, unsigned depth, unsigned alpha_depth, size_t max_bytes, uint16_t**out, size_t*samples, cats_prores_info*info)
{
  cats_prores_info i;
  uint8_t mat[128];
  size_t pos;
  if (!out || !samples || !cats_prores__header(p, n, depth, alpha_depth, &i, mat, &pos))return -1;
  if (i.samples > SIZE_MAX / 2 || (max_bytes && i.samples > max_bytes / 2))return -2;
  uint16_t*dst = (uint16_t*)malloc(i.samples * 2);
  if (!dst)return -2;
  double b[64];
  cats_prores__basis(b);
  unsigned w = i.width, h = i.height, cw = i.chroma == 422 ? (w + 1) / 2 : w, mw = (w + 15) / 16, step = i.interlace ? 2 : 1, mh = (h + 16 * step - 1) / (16 * step);
  size_t py = (size_t)w * h, pc = (size_t)cw * h;
  const uint8_t*scan = i.interlace ? cats_prores__fieldscan : cats_prores__scan;
  for (unsigned pic = 0; pic < step; pic++) {
    if (n - pos < 8)goto invalid;
    const uint8_t*a = p + pos;
    unsigned hs = a[0] >> 3, lg = a[7] >> 4, field = step == 1 ? 0 : pic ^ (i.interlace == 2);
    size_t pn = cats_prores__be32(a + 1);
    if (hs < 8 || hs > pn || pn > n - pos || lg > 3 || (a[7] & 15))goto invalid;
    size_t ns = cats_prores__ns(mw, mh, lg);
    if (ns > 65535 || ns != cats_prores__be16(a + 5) || ns > (pn - hs) / 2)goto invalid;
    size_t at = hs + ns * 2, si = 0;
    for (unsigned my = 0; my < mh; my++)for (unsigned mx = 0; mx < mw;) {
        unsigned count = 1u << lg;
        while (count > mw - mx)count >>= 1;
        size_t sn = cats_prores__be16(a + hs + si * 2);
        si++;
        if (sn < 6 || sn > pn - at)goto invalid;
        const uint8_t*s = a + at;
        unsigned sh = s[0] >> 3, q = s[1];
        if (sh < 6 || sh > sn || !q || q > 224 || (i.alpha_bits && sh < 8))goto invalid;
        size_t ys = cats_prores__be16(s + 2), us = cats_prores__be16(s + 4);
        if (ys > sn - sh || us > sn - sh - ys)goto invalid;
        size_t vs = sh >= 8 ? cats_prores__be16(s + 6) : sn - sh - ys - us;
        if (vs > sn - sh - ys - us)goto invalid;
        size_t as = sn - sh - ys - us - vs;
        if ((i.alpha_bits && !as) || (!i.alpha_bits && as))goto invalid;
        size_t lens[3] = {ys, us, vs};
        size_t off = sh;
        int co[32 * 64];
        for (unsigned ch = 0; ch < 3; ch++) {
          unsigned pw = ch ? cw : w, mbw = ch && i.chroma == 422 ? 8 : 16, nb = count * mbw / 4;
          if (!lens[ch] || !cats_prores__unpack(s + off, lens[ch], nb, scan, co))goto invalid;
          uint16_t*plane = dst + (ch ? py + (ch - 1) * pc : 0);
          unsigned j = 0;
          for (unsigned mb = 0; mb < count; mb++)for (unsigned k = 0; k < mbw / 4; k++, j++) {
              unsigned x = ch ? (k / 2) * 8 : (k % 2) * 8, y = ch ? (k % 2) * 8 : (k / 2) * 8;
              cats_prores__idct(co + j * 64, mat + (ch ? 64 : 0), cats_prores__qscale(q), b, i.depth, plane, pw, h, (mx + mb)*mbw + x, my * 16 + y, step, field);
            }
          off += lens[ch];
        }
        if (i.alpha_bits && !cats_prores__alpha_decode(s + off, as, i.alpha_bits, i.alpha_depth, dst + py + 2 * pc, w, h, mx * 16, my * 16, count, step, field))goto invalid;
        at += sn;
        mx += count;
      }
    if (at != pn || si != ns)goto invalid;
    i.slices += ns;
    pos += pn;
  }
  if (pos != n)goto invalid;
  *out = dst;
  *samples = i.samples;
  if (info) * info = i;
  return 0;
invalid: free(dst);
  return -1;
}
/* Forward transform in the 12-bit signal domain, including field stride and edge padding. */
static inline void cats_prores__fdct_ex(const uint16_t*p, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned step, unsigned field, unsigned depth, const double*b, double*out)
{
  double tmp[64], scale = ldexp(1.0, 12 - (int)depth);
  unsigned fh = h / step;
  for (unsigned y = 0; y < 8; y++) {
    unsigned yy = cats_prores__clampu(by + y, fh - 1) * step + field;
    for (unsigned u = 0; u < 8; u++) {
      double s = 0;
      for (unsigned x = 0; x < 8; x++) {
        unsigned xx = cats_prores__clampu(bx + x, w - 1);
        s += ((double)p[(size_t)yy * w + xx] * scale - 2048.0) * b[u * 8 + x];
      }
      tmp[y * 8 + u] = s;
    }
  }
  for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
      double s = 0;
      for (unsigned y = 0; y < 8; y++)s += tmp[y * 8 + u] * b[v * 8 + y];
      out[v * 8 + u] = s;
    }
}
static inline void cats_prores__plane_ex(cats_prores__writer*b, const double*d, unsigned nb, unsigned q, const uint8_t*mat, const uint8_t*scan, size_t*nz, double*err)
{
  int co[32][64];
  unsigned qs = cats_prores__qscale(q);
  for (unsigned j = 0; j < nb; j++)for (unsigned k = 0; k < 64; k++) {
      unsigned at = scan[k];
      double z = d[j * 64 + at], step = qs * (mat ? mat[at] : 4), v = z / step;
      int c = (int)(v < 0 ? ceil(v - 0.5) : floor(v + 0.5));
      co[j][k] = c;
      double e = z - c * step;
      *err += e * e;
    }
  cats_prores__eg(b, 5, cats_prores__signed(co[0][0]));
  int prev = 3;
  for (unsigned j = 1; j < nb; j++) {
    int d0 = co[j][0] - co[j - 1][0];
    cats_prores__dc(b, d0, prev);
    prev = d0;
  }
  unsigned run = 0, pr = 4, pl = 1;
  for (unsigned k = 1; k < 64; k++)for (unsigned j = 0; j < nb; j++) {
      int v = co[j][k];
      if (!v) {
        run++;
        continue;
      }
      unsigned m = cats_prores__abs(v) -1;
      cats_prores__run(b, run, pr);
      cats_prores__level(b, m, pl);
      cats_prores__bits(b, 1, v < 0);
      pr = run;
      pl = m;
      run = 0;
      (*nz)++;
    }
  cats_prores__align(b);
}
static inline void cats_prores__alpha_encode(cats_prores__writer*b, const uint16_t*src, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned count, unsigned step, unsigned field, unsigned bits)
{
  uint16_t a[2048];
  unsigned roww = count * 16, total = count * 256, fh = h / step, mask = (1u << bits) -1, prev = mask, small = bits == 8 ? 4 : 7;
  for (unsigned j = 0; j < total; j++)a[j] = src[(size_t)(cats_prores__clampu(by + j / roww, fh - 1) * step + field) * w + cats_prores__clampu(bx + j % roww, w - 1)];
  for (unsigned j = 0; j < total;) {
    unsigned val = a[j++], u = (val - prev)&mask;
    int d = u > mask / 2 ? (int)u - (int)(mask + 1) : (int)u;
    unsigned mag = cats_prores__abs(d);
    if (mag && mag <= (1u << (small - 1))) {
      cats_prores__bits(b, 1, 0);
      cats_prores__bits(b, small, ((mag - 1) << 1) | (d < 0));
    } else {
      cats_prores__bits(b, 1, 1);
      cats_prores__bits(b, bits, u);
    }
    prev = val;
    /* A final singleton still requires its run-zero flag. */
    unsigned run = 0;
    while (j + run < total && a[j + run] == val)run++;
    if (run) {
      cats_prores__bits(b, 1, 0);
      if (run < 16)cats_prores__bits(b, 4, run);
      else {
        cats_prores__bits(b, 4, 0);
        cats_prores__bits(b, 11, run);
      }
      j += run;
    } else cats_prores__bits(b, 1, 1);
  }
  cats_prores__align(b);
}
typedef struct {
  double blocks[3][32 * 64];
  const uint16_t*alpha;
  unsigned mx, my, count, step, field;
} cats_prores__slice_data;
static inline void cats_prores__prepare(cats_prores__slice_data*d, const uint16_t*src, const cats_prores_options*o, const double*b, unsigned mx, unsigned my, unsigned count, unsigned step, unsigned field)
{
  unsigned w = o->base.width, h = o->base.height, cw = o->base.chroma == 422 ? w / 2 : w;
  size_t py = (size_t)w * h, pc = (size_t)cw * h;
  d->mx = mx;
  d->my = my;
  d->count = count;
  d->step = step;
  d->field = field;
  d->alpha = o->alpha_bits ? src + py + 2 * pc : NULL;
  for (unsigned ch = 0; ch < 3; ch++) {
    unsigned pw = ch ? cw : w, mbw = ch && o->base.chroma == 422 ? 8 : 16, j = 0;
    const uint16_t*p = src + (ch ? py + (ch - 1) * pc : 0);
    for (unsigned m = 0; m < count; m++)for (unsigned k = 0; k < mbw / 4; k++) {
        unsigned x = ch ? (k / 2) * 8 : (k % 2) * 8, y = ch ? (k % 2) * 8 : (k / 2) * 8;
        cats_prores__fdct_ex(p, pw, h, (mx + m)*mbw + x, my * 16 + y, step, field, o->depth, b, d->blocks[ch] + 64 * j++);
      }
  }
}
static inline int cats_prores__makeslice(cats_prores__writer*b, const cats_prores__slice_data*d, const cats_prores_options*o, unsigned q, size_t*nz, double*err)
{
  b->bits = 0;
  *nz = 0;
  *err = 0;
  unsigned sh = o->alpha_bits ? 8 : 6;
  cats_prores__bits(b, 8, sh << 3);
  cats_prores__bits(b, 8, q);
  cats_prores__zero(b, sh - 2);
  const uint8_t*scan = o->interlace ? cats_prores__fieldscan : cats_prores__scan;
  for (unsigned ch = 0; ch < 3; ch++) {
    size_t start = b->bits / 8;
    unsigned nb = d->count * (ch && o->base.chroma == 422 ? 2 : 4);
    const uint8_t*mat = ch && o->chroma_matrix ? o->chroma_matrix : o->luma_matrix;
    cats_prores__plane_ex(b, d->blocks[ch], nb, q, mat, scan, nz, err);
    size_t size = b->bits / 8 - start;
    if (b->failed)return -2;
    if (size > 65535)return -3;
    if (ch < 2 || o->alpha_bits)cats_prores__patch(b->p + 2 + ch * 2, 2, (uint32_t)size);
  }
  if (d->alpha)cats_prores__alpha_encode(b, d->alpha, o->base.width, o->base.height, d->mx * 16, d->my * 16, d->count, d->step, d->field, o->alpha_bits);
  if (b->failed)return -2;
  return b->bits / 8 > 65535 ? -3 : 0;
}
/* Uniform frame render; optional one-pass refinement from an already feasible
 * uniform frame. The slack is charged against actual serialized slice sizes. */
static inline int cats_prores__render_ex(const uint16_t*src, const cats_prores_options*o, unsigned q, size_t budget, const uint8_t*baseline, size_t basebytes, const uint8_t*quant, cats_prores__writer*out, cats_prores_ex_stats*st)
{
  const cats_prores_config*c = &o->base;
  unsigned w = c->width, h = c->height, mw = (w + 15) / 16, step = o->interlace ? 2 : 1, mh = (h + 16 * step - 1) / (16 * step), lg = c->slice_log2;
  size_t ns = cats_prores__ns(mw, mh, lg), slack = baseline ? budget - basebytes : 0, basepos = 0;
  unsigned flags = (o->luma_matrix ? 2 : 0) | (o->chroma_matrix ? 1 : 0), hs = 20 + 64 * ((flags >> 1) + (flags & 1));
  cats_prores__writer a = {NULL, 0, 0, 0}, trial = {NULL, 0, 0, 0};
  cats_prores__slice_data d;
  double b[64];
  cats_prores__basis(b);
  int rc = 0;
  memset(st, 0, sizeof(*st));
  st->min_quant_index = 224;
  st->uniform_quant_index = q;
  out->bits = 0;
  cats_prores__bits(out, 32, 0);
  cats_prores__bits(out, 32, 0x69637066);
  cats_prores__bits(out, 16, hs);
  cats_prores__bits(out, 16, c->chroma == 444 || o->alpha_bits ? 1 : 0);
  cats_prores__bits(out, 32, 0x63617473);
  cats_prores__bits(out, 16, w);
  cats_prores__bits(out, 16, h);
  cats_prores__bits(out, 8, (c->chroma == 422 ? 0x80 : 0xc0) | (o->interlace << 2));
  cats_prores__bits(out, 8, 0x10 | c->frame_rate_code);
  cats_prores__bits(out, 8, o->primaries);
  cats_prores__bits(out, 8, o->transfer);
  cats_prores__bits(out, 8, o->matrix);
  cats_prores__bits(out, 8, o->alpha_bits / 8);
  cats_prores__bits(out, 8, 0);
  cats_prores__bits(out, 8, flags);
  if (o->luma_matrix)cats_prores__append(out, o->luma_matrix, 64);
  if (o->chroma_matrix)cats_prores__append(out, o->chroma_matrix, 64);
  basepos = out->bits / 8;
  for (unsigned pic = 0; pic < step && !out->failed; pic++) {
    size_t ps = out->bits / 8;
    cats_prores__bits(out, 8, 64);
    cats_prores__bits(out, 32, 0);
    cats_prores__bits(out, 16, (unsigned)ns);
    cats_prores__bits(out, 8, lg << 4);
    size_t table = out->bits / 8;
    for (size_t j = 0; j < ns; j++)cats_prores__bits(out, 16, 0);
    unsigned field = step == 1 ? 0 : pic ^ (o->interlace == 2);
    size_t si = 0;
    for (unsigned my = 0; my < mh && !out->failed; my++)for (unsigned mx = 0; mx < mw && !out->failed;) {
        unsigned count = 1u << lg;
        while (count > mw - mx)count >>= 1;
        size_t nz = 0;
        double err = 0;
        unsigned chosen = quant ? quant[pic * ns + si] : q;
        cats_prores__prepare(&d, src, o, b, mx, my, count, step, field);
        rc = cats_prores__makeslice(&a, &d, o, chosen, &nz, &err);
        st->rate_trials++;
        if (rc)goto done;
        if (baseline && slack && q > c->quant_index) {
          size_t bn = cats_prores__be16(baseline + basepos + 8 + si * 2);
          if (bn != a.bits / 8) {
            rc = -1;
            goto done;
          }
          size_t allowed = bn + slack;
          unsigned lo = c->quant_index, hi = q - 1;
          while (lo <= hi) {
            unsigned x = lo + (hi - lo) / 2;
            size_t zn;
            double ee;
            int r = cats_prores__makeslice(&trial, &d, o, x, &zn, &ee);
            st->rate_trials++;
            if (r == -2) {
              rc = r;
              goto done;
            }
            if (!r && trial.bits / 8 <= allowed) {
              if (ee <= err) {
                cats_prores__writer tmp = a;
                a = trial;
                trial = tmp;
                chosen = x;
                err = ee;
                nz = zn;
              }
              if (x == 0)break;
              hi = x - 1;
            } else lo = x + 1;
          }
          if (chosen < q) {
            st->refined_slices++;
            if (a.bits / 8 >= bn)slack -= a.bits / 8 - bn;
            else slack += bn - a.bits / 8;
          }
        }
        if (quant && chosen < q)st->refined_slices++;
        if (chosen < st->min_quant_index)st->min_quant_index = chosen;
        if (chosen > st->max_quant_index)st->max_quant_index = chosen;
        st->coefficient_sse += err;
        st->nonzero_ac += nz;
        st->slices++;
        if (!out->failed)cats_prores__patch(out->p + table + 2 * si, 2, (uint32_t)(a.bits / 8));
        cats_prores__append(out, a.p, a.bits / 8);
        si++;
        mx += count;
        if (budget && out->bits / 8 > budget) {
          rc = -3;
          goto done;
        }
      }
    if (!out->failed)cats_prores__patch(out->p + ps + 1, 4, (uint32_t)(out->bits / 8 - ps));
    if (baseline)basepos += cats_prores__be32(baseline + basepos + 1);
  }
  if (out->failed) {
    rc = -2;
    goto done;
  }
  if (out->bits / 8 > UINT32_MAX) {
    rc = -3;
    goto done;
  }
  cats_prores__patch(out->p, 4, (uint32_t)(out->bits / 8));
  st->bytes = out->bits / 8;
done: free(a.p);
  free(trial.p);
  return rc;
}
/* Rate-distortion search over an actual serialized slice-size lattice.
 * Candidate storage contains only size/error (not compressed payloads).
 * A Lagrange multiplier yields a feasible allocation, then spare bytes are
 * assigned greedily. A uniform feasible baseline is always retained. */
#define CATS_PRORES_RD_MAX 19
static inline unsigned cats_prores__qinsert(uint8_t*q, unsigned n, unsigned v, unsigned lo)
{
  if (v < lo)v = lo;
  if (v > 224)v = 224;
  unsigned i = 0;
  while (i < n && q[i] < v)i++;
  if (i < n && q[i] == v)return n;
  if (n == CATS_PRORES_RD_MAX)return n;
  memmove(q + i + 1, q + i, n - i);
  q[i] = (uint8_t)v;
  return n + 1;
}
static inline void cats_prores__rd_select(const uint16_t*size, const double*err, size_t ns, unsigned nq, double lambda, uint8_t*sel, size_t*bytes, double*dist)
{
  size_t n = 0;
  double e = 0;
  for (size_t s = 0; s < ns; s++) {
    size_t at = s * nq;
    unsigned best = 0;
    double cost = 0;
    int have = 0;
    for (unsigned k = 0; k < nq; k++)if (size[at + k]) {
        double x = err[at + k] + lambda * size[at + k];
        if (!have || x < cost || (x == cost && size[at + k] < size[at + best])) {
          best = k;
          cost = x;
          have = 1;
        }
      }
    sel[s] = (uint8_t)best;
    n += size[at + best];
    e += err[at + best];
  }
  *bytes = n;
  *dist = e;
}
static inline int cats_prores__rd_allocate(const uint16_t*src, const cats_prores_options*o, unsigned uniform, size_t cap, uint8_t**quant, size_t*trials)
{
  unsigned w = o->base.width, h = o->base.height, mw = (w + 15) / 16, step = o->interlace ? 2 : 1, mh = (h + 16 * step - 1) / (16 * step), lg = o->base.slice_log2;
  size_t per = cats_prores__ns(mw, mh, lg), ns = per * step;
  size_t overhead = 28 + 64u * ((o->luma_matrix != NULL) + (o->chroma_matrix != NULL)) + (8 + 2 * per) * step;
  uint8_t qs[CATS_PRORES_RD_MAX];
  unsigned nq = 0, base = 0, lo = o->base.quant_index;
  /* Include fine/coarse alternatives and the caller's quality floor. */
  static const unsigned ratios[] = {40, 55, 70, 80, 90, 100, 110, 125, 145, 170, 200, 250};
  nq = cats_prores__qinsert(qs, nq, lo, lo);
  for (unsigned k = 0; k < sizeof(ratios) / sizeof(ratios[0]); k++)nq = cats_prores__qinsert(qs, nq, (uniform * ratios[k] + 50) / 100, lo);
  for (int k = -2; k <= 2; k++) {
    int v = (int)uniform + k;
    nq = cats_prores__qinsert(qs, nq, (unsigned)(v < 1 ? 1 : v), lo);
  }
  for (unsigned k = 0; k < nq; k++)if (qs[k] == uniform)base = k;
  if (cap < overhead || !ns || ns > SIZE_MAX / nq)return -3;
  size_t count = ns * nq, avail = cap - overhead;
  if (count > SIZE_MAX / sizeof(double))return -2;
  uint16_t*sizes = (uint16_t*)calloc(count, sizeof(uint16_t));
  double*errors = (double*)malloc(count * sizeof(double));
  uint8_t*best = (uint8_t*)malloc(ns),*current = (uint8_t*)malloc(ns);
  cats_prores__writer b = {NULL, 0, 0, 0};
  cats_prores__slice_data d;
  double basis[64], bestdist = 0, maxerr = 0;
  size_t bestbytes = 0, si = 0;
  int rc = -2;
  if (!sizes || !errors || !best || !current)goto done;
  cats_prores__basis(basis);
  for (unsigned pic = 0; pic < step; pic++) {
    unsigned field = step == 1 ? 0 : pic ^ (o->interlace == 2);
    for (unsigned my = 0; my < mh; my++)for (unsigned mx = 0; mx < mw;) {
        unsigned mb = 1u << lg;
        while (mb > mw - mx)mb >>= 1;
        cats_prores__prepare(&d, src, o, basis, mx, my, mb, step, field);
        for (unsigned k = 0; k < nq; k++) {
          size_t nz;
          double e;
          int r = cats_prores__makeslice(&b, &d, o, qs[k], &nz, &e);
          (*trials)++;
          if (r == -2)goto done;
          if (r)continue;
          size_t at = si * nq + k;
          sizes[at] = (uint16_t)(b.bits / 8);
          errors[at] = e;
          if (e > maxerr)maxerr = e;
        }
        if (!sizes[si * nq + base]) {
          rc = -3;
          goto done;
        }
        best[si] = (uint8_t)base;
        bestbytes += sizes[si * nq + base];
        bestdist += errors[si * nq + base];
        si++;
        mx += mb;
      }
  }
  if (si != ns || bestbytes > avail) {
    rc = -3;
    goto done;
  }
  {
    double lower = 0, upper = maxerr + 1;
    size_t n;
    double dist;
    cats_prores__rd_select(sizes, errors, ns, nq, 0, current, &n, &dist);
    if (n <= avail) {
      if (dist <= bestdist) {
        memcpy(best, current, ns);
        bestdist = dist;
        bestbytes = n;
      }
    } else for (unsigned it = 0; it < 40; it++) {
        double mid = (lower + upper) * 0.5;
        cats_prores__rd_select(sizes, errors, ns, nq, mid, current, &n, &dist);
        if (n > avail)lower = mid;
        else {
          upper = mid;
          if (dist < bestdist || (dist == bestdist && n < bestbytes)) {
            memcpy(best, current, ns);
            bestdist = dist;
            bestbytes = n;
          }
        }
      }
    /* Spend residual slack on exact, distortion-improving alternatives. */
    size_t slack = avail - bestbytes;
    for (size_t s = 0; s < ns; s++) {
      size_t at = s * nq;
      unsigned old = best[s], bidx = old;
      size_t lim = (size_t)sizes[at + old] + slack;
      for (unsigned k = 0; k < nq; k++)if (sizes[at + k] && sizes[at + k] <= lim && (errors[at + k] < errors[at + bidx] || (errors[at + k] == errors[at + bidx] && sizes[at + k] < sizes[at + bidx])))bidx = k;
      slack = lim - sizes[at + bidx];
      best[s] = (uint8_t)bidx;
    }
  }
  for (size_t s = 0; s < ns; s++)best[s] = qs[best[s]];
  *quant = best;
  best = NULL;
  rc = 0;
done: free(sizes);
  free(errors);
  free(best);
  free(current);
  free(b.p);
  return rc;
}
#undef CATS_PRORES_RD_MAX
static inline int cats_prores_encode_frame_ex(const uint16_t*src, size_t samples, const cats_prores_options*o, uint8_t**out, size_t*bytes, cats_prores_ex_stats*stats)
{
  size_t fs = cats_prores_ex_frame_samples(o);
  if (!src || !out || !bytes || !fs || samples != fs)return -1;
  size_t al = o->alpha_bits ? (size_t)o->base.width * o->base.height : 0;
  for (size_t j = 0; j < samples; j++)if (src[j] >= (1u << (j < samples - al ? o->depth : o->alpha_bits)))return -1;
  cats_prores_options local = *o;
  uint8_t preset_luma[64], preset_chroma[64];
  if (local.profile_budget && !local.luma_matrix && !local.chroma_matrix) {
    cats_prores_profile_matrices(local.profile, preset_luma, preset_chroma);
    local.luma_matrix = preset_luma;
    local.chroma_matrix = preset_chroma;
  }
  o = &local;
  size_t budget = o->base.max_frame_bytes;
  if (o->profile_budget) {
    size_t b = cats_prores_profile_frame_budget(o);
    if (!budget || b < budget)budget = b;
  }
  cats_prores__writer best = {NULL, 0, 0, 0}, tmp = {NULL, 0, 0, 0};
  cats_prores_ex_stats bs, ts;
  unsigned lo = o->base.quant_index, hi = 224, q = lo;
  size_t trials = 0;
  int rc = cats_prores__render_ex(src, o, q, budget, NULL, 0, NULL, &best, &bs);
  trials += bs.rate_trials;
  if (rc == -2)goto done;
  if (rc) {
    int found = 0;
    lo = q + 1;
    while (lo <= hi) {
      q = lo + (hi - lo) / 2;
      int r = cats_prores__render_ex(src, o, q, budget, NULL, 0, NULL, &tmp, &ts);
      trials += ts.rate_trials;
      if (r == -2) {
        rc = r;
        goto done;
      }
      if (!r) {
        cats_prores__writer sw = best;
        best = tmp;
        tmp = sw;
        bs = ts;
        found = 1;
        hi = q - 1;
      } else lo = q + 1;
    }
    if (!found) {
      rc = -3;
      goto done;
    }
    rc = 0;
  }
  if (o->adaptive && budget && bs.uniform_quant_index > o->base.quant_index) {
    uint8_t*quant = NULL;
    unsigned uq = bs.uniform_quant_index;
    /* Keep the uniform baseline until the RD candidate has been evaluated. */
    int rr = cats_prores__rd_allocate(src, o, uq, budget, &quant, &trials);
    if (rr == -2) {
      rc = rr;
      goto done;
    }
    if (!rr) {
      int r = cats_prores__render_ex(src, o, uq, budget, NULL, 0, quant, &tmp, &ts);
      free(quant);
      trials += ts.rate_trials;
      if (r == -2) {
        rc = r;
        goto done;
      }
      if (!r && ts.coefficient_sse <= bs.coefficient_sse) {
        cats_prores__writer sw = best;
        best = tmp;
        tmp = sw;
        bs = ts;
      }
    }
  }
  bs.rate_trials = trials;
  *out = best.p;
  *bytes = best.bits / 8;
  if (stats) * stats = bs;
  best.p = NULL;
  rc = 0;
done: free(best.p);
  free(tmp.p);
  return rc;
}
/* Nonfragmented QuickTime/ISO BMFF, all-intra ProRes samples. */
static inline uint32_t cats_prores__tag(unsigned profile)
{
  static const uint32_t tags[] = {0x6170636f, 0x61706373, 0x6170636e, 0x61706368, 0x61703468, 0x61703478};
  return profile < 6 ? tags[profile] : 0;
}
static inline int cats_prores__profile(uint32_t tag)
{
  for (unsigned i = 0; i < 6; i++)if (tag == cats_prores__tag(i))return (int)i;
  return -1;
}
static inline int cats_prores__same_layout(const cats_prores_info*a, const cats_prores_info*b)
{
  return a->width == b->width && a->height == b->height && a->chroma == b->chroma && a->depth == b->depth && a->alpha_bits == b->alpha_bits && a->alpha_depth == b->alpha_depth && a->samples == b->samples;
}
static inline int cats_prores_decode_stream(const uint8_t*p, size_t n, unsigned depth, unsigned alpha_depth, size_t max_bytes, uint16_t**out, size_t*samples, cats_prores_info*info)
{
  if (!p || !n || !out || !samples)return -1;
  cats_prores_info first, cur;
  uint8_t mat[128];
  size_t pos = 0, off, count = 0, total = 0;
  while (pos < n) {
    if (n - pos < 4)return -1;
    size_t z = cats_prores__be32(p + pos);
    if (z > n - pos || !cats_prores__header(p + pos, z, depth, alpha_depth, &cur, mat, &off))return -1;
    if (!count)first = cur;
    else if (!cats_prores__same_layout(&first, &cur))return -1;
    if (cur.samples > SIZE_MAX / 2 - total)return -2;
    total += cur.samples;
    count++;
    pos += z;
  }
  if (max_bytes && total > max_bytes / 2)return -2;
  uint16_t*dst = (uint16_t*)malloc(total * 2);
  if (!dst)return -2;
  pos = off = 0;
  first.slices = 0;
  while (pos < n) {
    size_t z = cats_prores__be32(p + pos), s = 0;
    uint16_t*frame = NULL;
    int r = cats_prores_decode_frame(p + pos, z, depth, alpha_depth, total * 2, &frame, &s, &cur);
    if (r) {
      free(dst);
      return r;
    }
    memcpy(dst + off, frame, s * 2);
    free(frame);
    off += s;
    pos += z;
    first.slices += cur.slices;
  }
  first.frames = count;
  first.samples = total;
  first.bytes = n;
  *out = dst;
  *samples = total;
  if (info) * info = first;
  return 0;
}
/* Shared QuickTime sample description and movie metadata. Zero samples selects fragmented initialization. */
static inline void cats_prores__mov_header_ex_v1769(cats_prores__writer *b, cats_prores_info first, unsigned profile, unsigned timescale, unsigned delta, uint32_t duration, size_t frames, const uint32_t *sizes, const uint32_t *offs, unsigned color, const uint32_t *durations)
{
  size_t moov, trak, mdia, minf, dinf, dref, stbl, stsd, atom;
  moov = cats_prores__box(b, 0x6d6f6f76);
  atom = cats_prores__box(b, 0x6d766864);
  cats_prores__zero(b, 12);
  cats_prores__bits(b, 32, timescale);
  cats_prores__bits(b, 32, duration);
  cats_prores__bits(b, 32, 65536);
  cats_prores__bits(b, 16, 256);
  cats_prores__zero(b, 10);
  cats_prores__identity(b);
  cats_prores__zero(b, 24);
  cats_prores__bits(b, 32, 2);
  cats_prores__close(b, atom);
  trak = cats_prores__box(b, 0x7472616b);
  atom = cats_prores__box(b, 0x746b6864);
  cats_prores__bits(b, 32, 7);
  cats_prores__zero(b, 8);
  cats_prores__bits(b, 32, 1);
  cats_prores__zero(b, 4);
  cats_prores__bits(b, 32, duration);
  cats_prores__zero(b, 16);
  cats_prores__identity(b);
  cats_prores__bits(b, 32, first.width << 16);
  cats_prores__bits(b, 32, first.height << 16);
  cats_prores__close(b, atom);
  mdia = cats_prores__box(b, 0x6d646961);
  atom = cats_prores__box(b, 0x6d646864);
  cats_prores__zero(b, 12);
  cats_prores__bits(b, 32, timescale);
  cats_prores__bits(b, 32, duration);
  cats_prores__zero(b, 4);
  cats_prores__close(b, atom);
  atom = cats_prores__box(b, 0x68646c72);
  cats_prores__zero(b, 4);
  cats_prores__bits(b, 32, 0x6d686c72);
  cats_prores__bits(b, 32, 0x76696465);
  cats_prores__zero(b, 12);
  cats_prores__bits(b, 8, 4);
  cats_prores__bits(b, 32, 0x63617473);
  cats_prores__close(b, atom);
  minf = cats_prores__box(b, 0x6d696e66);
  atom = cats_prores__box(b, 0x766d6864);
  cats_prores__bits(b, 32, 1);
  cats_prores__zero(b, 8);
  cats_prores__close(b, atom);
  dinf = cats_prores__box(b, 0x64696e66);
  dref = cats_prores__box(b, 0x64726566);
  cats_prores__zero(b, 4);
  cats_prores__bits(b, 32, 1);
  atom = cats_prores__box(b, 0x75726c20);
  cats_prores__bits(b, 32, 1);
  cats_prores__close(b, atom);
  cats_prores__close(b, dref);
  cats_prores__close(b, dinf);
  stbl = cats_prores__box(b, 0x7374626c);
  stsd = cats_prores__box(b, 0x73747364);
  cats_prores__zero(b, 4);
  cats_prores__bits(b, 32, 1);
  atom = cats_prores__box(b, cats_prores__tag(profile));
  cats_prores__zero(b, 6);
  cats_prores__bits(b, 16, 1);
  cats_prores__zero(b, 16);
  cats_prores__bits(b, 16, first.width);
  cats_prores__bits(b, 16, first.height);
  cats_prores__bits(b, 32, 0x00480000);
  cats_prores__bits(b, 32, 0x00480000);
  cats_prores__zero(b, 4);
  cats_prores__bits(b, 16, 1);
  cats_prores__bits(b, 8, 4);
  cats_prores__bits(b, 32, 0x63617473);
  cats_prores__zero(b, 27);
  cats_prores__bits(b, 16, first.alpha_bits ? 32 : 24);
  cats_prores__bits(b, 16, 65535);
  if (first.interlace) {
    size_t fiel = cats_prores__box(b, 0x6669656c);
    cats_prores__bits(b, 8, 2);
    cats_prores__bits(b, 8, first.interlace == 1 ? 1 : 6);
    cats_prores__close(b, fiel);
  }
  if (color) {
    size_t colr = cats_prores__box(b, 0x636f6c72);
    cats_prores__bits(b, 32, 0x6e636c63);
    cats_prores__bits(b, 16, first.primaries);
    cats_prores__bits(b, 16, first.transfer);
    cats_prores__bits(b, 16, first.matrix);
    cats_prores__close(b, colr);
  }
  cats_prores__close(b, atom);
  cats_prores__close(b, stsd);
  atom = cats_prores__box(b, 0x73747473);
  cats_prores__zero(b, 4);
  if (durations && frames) {
    size_t runs = 1;
    for (size_t i = 1; i < frames; i++)if (durations[i] != durations[i - 1])runs++;
    cats_prores__bits(b, 32, (uint32_t)runs);
    for (size_t i = 0, j; i < frames && !b->failed; i = j) {
      for (j = i + 1; j < frames && durations[j] == durations[i]; j++) {}
      cats_prores__bits(b, 32, (uint32_t)(j - i));
      cats_prores__bits(b, 32, durations[i]);
    }
  } else {
    cats_prores__bits(b, 32, frames ? 1u : 0u);
    if (frames) {
      cats_prores__bits(b, 32, (uint32_t)frames);
      cats_prores__bits(b, 32, delta);
    }
  }
  cats_prores__close(b, atom);
  atom = cats_prores__box(b, 0x73747363);
  cats_prores__zero(b, 4);
  cats_prores__bits(b, 32, frames ? 1u : 0u);
  if (frames) {
    cats_prores__bits(b, 32, 1);
    cats_prores__bits(b, 32, 1);
    cats_prores__bits(b, 32, 1);
  }
  cats_prores__close(b, atom);
  atom = cats_prores__box(b, 0x7374737a);
  cats_prores__zero(b, 8);
  cats_prores__bits(b, 32, (uint32_t)frames);
  for (size_t i = 0; i < frames && !b->failed; i++)cats_prores__bits(b, 32, sizes[i]);
  cats_prores__close(b, atom);
  atom = cats_prores__box(b, 0x7374636f);
  cats_prores__zero(b, 4);
  cats_prores__bits(b, 32, (uint32_t)frames);
  for (size_t i = 0; i < frames && !b->failed; i++)cats_prores__bits(b, 32, offs[i]);
  cats_prores__close(b, atom);
  cats_prores__close(b, stbl);
  cats_prores__close(b, minf);
  cats_prores__close(b, mdia);
  cats_prores__close(b, trak);
  if (!frames) {
    size_t mvex = cats_prores__box(b, 0x6d766578);
    atom = cats_prores__box(b, 0x74726578);
    cats_prores__bits(b, 32, 0);
    cats_prores__bits(b, 32, 1);
    cats_prores__bits(b, 32, 1);
    cats_prores__bits(b, 32, delta);
    cats_prores__bits(b, 32, 0);
    cats_prores__bits(b, 32, 0x02000000);
    cats_prores__close(b, atom);
    cats_prores__close(b, mvex);
  }
  cats_prores__close(b, moov);
}

/* Conventional (nonfragmented) MOV with variable sample durations. A NULL
 * duration array preserves nominal cadence. V0 MOV boxes/32-bit offsets
 * deliberately limit total duration and output size to UINT32_MAX. */
static inline int cats_prores_wrap_timed_mov_v1769(const uint8_t*src, size_t srcbytes, unsigned profile, unsigned fps_code, unsigned timebase, const uint32_t *durations, size_t count, unsigned color, uint8_t**out, size_t*out_bytes)
{
  static const unsigned scale[12] = {0, 24000, 24, 25, 30000, 30, 50, 60000, 60, 100, 120000, 120}, tick[12] = {0, 1001, 1, 1, 1001, 1, 1, 1001, 1, 1, 1001, 1};
  if (!src || !srcbytes || !out || !out_bytes || profile > 5 || !fps_code || fps_code > 11 || color > 1 || (!durations && count) || (durations && !count))return -1;
  cats_prores_info first, cur;
  size_t frames = 0, pos = 0;
  while (pos < srcbytes) {
    if (srcbytes - pos < 4)return -1;
    size_t n = cats_prores__be32(src + pos);
    if (n > srcbytes - pos || cats_prores_probe(src + pos, n, &cur))return -1;
    if (!frames)first = cur;
    else if (!cats_prores__same_layout(&first, &cur) || first.interlace != cur.interlace || (color && (first.primaries != cur.primaries || first.transfer != cur.transfer || first.matrix != cur.matrix)))return -1;
    frames++;
    pos += n;
  }
  if (first.chroma != (profile < 4 ? 422u : 444u) || frames > UINT32_MAX / 8 || frames > SIZE_MAX / (2 * sizeof(uint32_t)) || (durations && count != frames))return -1;
  unsigned timescale = scale[fps_code], delta = tick[fps_code];
  if (timebase) {
    uint64_t n = (uint64_t)timebase * delta;
    if (timebase > 1000000000u || n % timescale || n / timescale > UINT32_MAX)return -1;
    delta = (unsigned)(n / timescale);
    timescale = timebase;
  }
  uint64_t total = 0;
  if (durations) {
    for (size_t i = 0; i < frames; i++) {
      if (!durations[i] || total > UINT32_MAX - durations[i])return -1;
      total += durations[i];
    }
  } else {
    if (frames > UINT32_MAX / delta)return -1;
    total = frames * (uint64_t)delta;
  }
  uint32_t duration = (uint32_t)total;
  uint32_t*sizes = (uint32_t*)malloc(frames * 2 * sizeof(uint32_t));
  if (!sizes)return -2;
  uint32_t*offs = sizes + frames;
  cats_prores__writer b = {NULL, 0, 0, 0};
  int rc = -2;
  size_t atom = cats_prores__box(&b, 0x66747970);
  cats_prores__bits(&b, 32, 0x71742020);
  cats_prores__bits(&b, 32, 0);
  cats_prores__bits(&b, 32, 0x71742020);
  cats_prores__close(&b, atom);
  size_t mdat = cats_prores__box(&b, 0x6d646174);
  pos = 0;
  for (size_t i = 0; i < frames && !b.failed; i++) {
    size_t n = cats_prores__be32(src + pos);
    if (n > UINT32_MAX - b.bits / 8) {
      rc = -3;
      goto done;
    }
    sizes[i] = (uint32_t)n;
    offs[i] = (uint32_t)(b.bits / 8);
    cats_prores__append(&b, src + pos, n);
    pos += n;
  }
  cats_prores__close(&b, mdat);
  if (b.failed)goto done;
  cats_prores__mov_header_ex_v1769(&b, first, profile, timescale, delta, duration, frames, sizes, offs, color, durations);
  if (!b.failed && b.bits / 8 <= UINT32_MAX) {
    *out = b.p;
    *out_bytes = b.bits / 8;
    free(sizes);
    return 0;
  }
done: free(b.p);
  free(sizes);
  return rc;
}
static inline int cats_prores_wrap_mov(const uint8_t*src, size_t srcbytes, unsigned profile, unsigned fps_code, uint8_t**out, size_t*out_bytes)
{
  return cats_prores_wrap_timed_mov_v1769(src, srcbytes, profile, fps_code, 0, NULL, 0, 0, out, out_bytes);
}
static inline int cats_prores_encode_mov_ex(const uint16_t*src, size_t samples, size_t frames, const cats_prores_options*o, uint8_t**out, size_t*bytes, cats_prores_ex_stats*stats)
{
  size_t fs = cats_prores_ex_frame_samples(o);
  if (!fs || !src || !out || !bytes || !frames || frames > SIZE_MAX / fs || samples != frames * fs || samples > SIZE_MAX / 2 || !o->base.frame_rate_code)return -1;
  cats_prores__writer b = {NULL, 0, 0, 0};
  cats_prores_ex_stats st = {0, 0, 0, 0, 0, 224, 0, 0, 0};
  int rc = -2;
  for (size_t i = 0; i < frames; i++) {
    uint8_t*p = NULL;
    size_t n;
    cats_prores_ex_stats t;
    rc = cats_prores_encode_frame_ex(src + i * fs, fs, o, &p, &n, &t);
    if (rc)goto done;
    cats_prores__append(&b, p, n);
    free(p);
    if (b.failed) {
      rc = -2;
      goto done;
    }
    st.slices += t.slices;
    st.nonzero_ac += t.nonzero_ac;
    st.refined_slices += t.refined_slices;
    st.rate_trials += t.rate_trials;
    st.coefficient_sse += t.coefficient_sse;
    if (t.min_quant_index < st.min_quant_index)st.min_quant_index = t.min_quant_index;
    if (t.max_quant_index > st.max_quant_index)st.max_quant_index = t.max_quant_index;
    if (t.uniform_quant_index > st.uniform_quant_index)st.uniform_quant_index = t.uniform_quant_index;
  }
  rc = cats_prores_wrap_mov(b.p, b.bits / 8, o->profile, o->base.frame_rate_code, out, bytes);
  if (!rc) {
    st.bytes = *bytes;
    if (stats) * stats = st;
  }
done: free(b.p);
  return rc;
}
typedef struct {
  const uint8_t*p;
  size_t n;
  uint32_t tag;
} cats_prores__atom;
static inline uint64_t cats_prores__be64(const uint8_t*p)
{
  return ((uint64_t)cats_prores__be32(p) << 32) | cats_prores__be32(p + 4);
}
static inline int cats_prores__next(const uint8_t*p, size_t n, size_t*pos, cats_prores__atom*a)
{
  if (*pos == n)return 0;
  if (*pos > n || n - *pos < 8)return -1;
  const uint8_t*q = p + *pos;
  uint64_t z = cats_prores__be32(q);
  size_t h = 8;
  if (z == 1) {
    if (n - *pos < 16)return -1;
    z = cats_prores__be64(q + 8);
    h = 16;
  } else if (z == 0)z = n - *pos;
  if (z < h || z > n - *pos)return -1;
  a->tag = cats_prores__be32(q + 4);
  a->p = q + h;
  a->n = (size_t)z - h;
  *pos += (size_t)z;
  return 1;
}
static inline int cats_prores__child(const cats_prores__atom*a, uint32_t tag, cats_prores__atom*b)
{
  size_t pos = 0;
  cats_prores__atom v;
  int rc;
  while ((rc = cats_prores__next(a->p, a->n, &pos, &v)) > 0) {
    if (v.tag == tag) {
      *b = v;
      return 1;
    }
  }
  return rc;
}
static inline int cats_prores__inside_mdat(const uint8_t*p, size_t n, size_t off, size_t len)
{
  size_t pos = 0;
  cats_prores__atom a;
  int r;
  while ((r = cats_prores__next(p, n, &pos, &a)) > 0) {
    size_t start = (size_t)(a.p - p);
    if (a.tag == 0x6d646174 && off >= start && off - start <= a.n && len <= a.n - (off - start))return 1;
  }
  return 0;
}
static inline int cats_prores__mov_tables(const uint8_t*p, size_t n, cats_prores__atom*stbl, int*profile)
{
  cats_prores__atom root = {p, n, 0}, moov, trak, mdia, minf, stsd;
  int r = cats_prores__child(&root, 0x6d6f6f76, &moov);
  if (r <= 0)return 0;
  size_t pos = 0;
  int found = 0;
  while ((r = cats_prores__next(moov.p, moov.n, &pos, &trak)) > 0) {
    if (trak.tag != 0x7472616b)continue;
    if (cats_prores__child(&trak, 0x6d646961, &mdia) != 1 || cats_prores__child(&mdia, 0x6d696e66, &minf) != 1)continue;
    cats_prores__atom st;
    if (cats_prores__child(&minf, 0x7374626c, &st) != 1 || cats_prores__child(&st, 0x73747364, &stsd) != 1 || stsd.n < 16)continue;
    size_t a = 8;
    cats_prores__atom entry;
    if (cats_prores__be32(stsd.p + 4) != 1 || cats_prores__next(stsd.p, stsd.n, &a, &entry) != 1)continue;
    int pr = cats_prores__profile(entry.tag);
    if (pr < 0)continue;
    if (found || entry.n < 78 || cats_prores__be16(entry.p + 6) != 1)return 0;
    found = 1;
    *stbl = st;
    *profile = pr;
  }
  return r == 0 && found;
}
/* Extract samples in decode order; requires one local ProRes track, no fragments,
 * one sample description, stsz/stsc and stco/co64. Audio/other tracks ignored. */
static inline int cats_prores_unwrap_mov(const uint8_t*p, size_t n, size_t max_packet_bytes, uint8_t**out, size_t*out_bytes, unsigned*out_profile)
{
  if (!p || !n || !out || !out_bytes)return -1;
  cats_prores__atom st = {NULL, 0, 0}, z, c, o;
  int pr = 0;
  if (!cats_prores__mov_tables(p, n, &st, &pr))return -1;
  if (cats_prores__child(&st, 0x7374737a, &z) != 1 || cats_prores__child(&st, 0x73747363, &c) != 1 || z.n < 12 || c.n < 8)return -1;
  int wide = 0;
  if (cats_prores__child(&st, 0x7374636f, &o) != 1) {
    if (cats_prores__child(&st, 0x636f3634, &o) != 1)return -1;
    wide = 1;
  }
  if (o.n < 8)return -1;
  uint32_t fixed = cats_prores__be32(z.p + 4), ns = cats_prores__be32(z.p + 8), nc = cats_prores__be32(o.p + 4), nr = cats_prores__be32(c.p + 4);
  size_t stride = wide ? 8 : 4;
  if (!ns || !nc || !nr || (!fixed && ns > (z.n - 12) / 4) || nc > (o.n - 8) / stride || nr > (c.n - 8) / 12 || nr > nc || cats_prores__be32(c.p + 8) != 1)return -1;
  for (uint32_t j = 0; j < nr; j++) {
    const uint8_t*t = c.p + 8 + 12 * (size_t)j;
    uint32_t first = cats_prores__be32(t);
    if (!first || first > nc || !cats_prores__be32(t + 4) || cats_prores__be32(t + 8) != 1 || (j && first <= cats_prores__be32(t - 12)))return -1;
  }
  cats_prores__writer b = {NULL, 0, 0, 0};
  uint32_t k = 0, run = 0;
  int rc = -1;
  for (uint32_t j = 0; j < nc; j++) {
    while (run + 1 < nr && cats_prores__be32(c.p + 8 + 12 * (size_t)(run + 1)) == j + 1)run++;
    uint64_t off64 = wide ? cats_prores__be64(o.p + 8 + (size_t)j * stride) : cats_prores__be32(o.p + 8 + (size_t)j * stride);
    uint32_t cnt = cats_prores__be32(c.p + 12 + 12 * (size_t)run);
    if (off64 > n || cnt > ns - k)goto done;
    size_t off = (size_t)off64, start = off;
    for (uint32_t t = 0; t < cnt; t++) {
      size_t s = fixed ? fixed : cats_prores__be32(z.p + 12 + 4 * (size_t)(k + t));
      if (s > n - off || s < 28 || cats_prores__be32(p + off) != s || cats_prores__be32(p + off + 4) != 0x69637066)goto done;
      off += s;
    }
    size_t len = off - start;
    if (!cats_prores__inside_mdat(p, n, start, len))goto done;
    if (len > n - b.bits / 8 || (max_packet_bytes && (b.bits / 8 > max_packet_bytes || len > max_packet_bytes - b.bits / 8))) {
      rc = -2;
      goto done;
    }
    cats_prores__append(&b, p + start, len);
    if (b.failed) {
      rc = -2;
      goto done;
    }
    k += cnt;
  }
  if (k != ns)goto done;
  *out = b.p;
  *out_bytes = b.bits / 8;
  if (out_profile) * out_profile = (unsigned)pr;
  b.p = NULL;
  rc = 0;
done: free(b.p);
  return rc;
}
static inline int cats_prores_decode_mov(const uint8_t*p, size_t n, unsigned depth, unsigned alpha_depth, size_t max_bytes, uint16_t**out, size_t*samples, cats_prores_info*info)
{
  uint8_t*raw = NULL;
  size_t bytes = 0;
  unsigned profile;
  int r = cats_prores_unwrap_mov(p, n, n, &raw, &bytes, &profile);
  if (r)return r;
  r = cats_prores_decode_stream(raw, bytes, depth ? depth : (profile < 4 ? 10 : 12), alpha_depth, max_bytes, out, samples, info);
  free(raw);
  return r;
}


#define CATS_PRORES_FRAGMENT_OVERHEAD_V1702 108u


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

/* ---- common video API (identical in every video header; defined once) ---- */
#ifndef CATS_COMMON_VIDEO_API_V1
#define CATS_COMMON_VIDEO_API_V1
/* frames of RGBA8, back to back: rgba = frames * width * height * 4 bytes (malloc) */
typedef struct {
  uint32_t width, height;
  uint32_t fps_num, fps_den;
  size_t frames;
  uint8_t *rgba;
} cats_video;
static inline void cats_video_free(cats_video *v)
{
  if (v) {
    free(v->rgba);
    memset(v, 0, sizeof *v);
  }
}
/* RGBA8 -> planar I420 (BT.601, limited range); chroma planes are rounded up for odd sizes */
static inline void cats__rgba_to_i420(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *yuv)
{
  uint32_t x, y, cw = (w + 1) / 2, ch = (h + 1) / 2;
  uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      const uint8_t *p = rgba + ((size_t)y * w + x) * 4;
      py[(size_t)y * w + x] = (uint8_t)(16 + ((66 * p[0] + 129 * p[1] + 25 * p[2] + 128) >> 8));
    }
  }
  for (y = 0; y < ch; y++) {
    for (x = 0; x < cw; x++) {
      int r = 0, g = 0, b = 0, n = 0, dy, dx;
      for (dy = 0; dy < 2; dy++) {
        for (dx = 0; dx < 2; dx++) {
          uint32_t sx = x * 2 + dx, sy = y * 2 + dy;
          if (sx < w && sy < h) {
            const uint8_t *p = rgba + ((size_t)sy * w + sx) * 4;
            r += p[0];
            g += p[1];
            b += p[2];
            n++;
          }
        }
      }
      r /= n;
      g /= n;
      b /= n;
      pu[(size_t)y * cw + x] = (uint8_t)(128 + ((-38 * r - 74 * g + 112 * b + 128) >> 8));
      pv[(size_t)y * cw + x] = (uint8_t)(128 + ((112 * r - 94 * g - 18 * b + 128) >> 8));
    }
  }
}
/* planar Y,U,V (8-bit, chroma subsampled by hs x vs) -> RGBA8, BT.601 limited range */
static inline void cats__planar_to_rgba(const uint8_t *yuv, uint32_t w, uint32_t h, unsigned hs, unsigned vs, uint8_t *rgba)
{
  uint32_t x, y, cw = (w + hs - 1) / hs, ch = (h + vs - 1) / vs;
  const uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      size_t c = (size_t)(y / vs) * cw + x / hs;
      int Y = py[(size_t)y * w + x] - 16, U = pu[c] - 128, V = pv[c] - 128, r, g, b;
      uint8_t *o = rgba + ((size_t)y * w + x) * 4;
      if (Y < 0) {
        Y = 0;
      }
      r = (298 * Y + 409 * V + 128) >> 8;
      g = (298 * Y - 100 * U - 208 * V + 128) >> 8;
      b = (298 * Y + 516 * U + 128) >> 8;
      o[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
      o[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
      o[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
      o[3] = 255;
    }
  }
}
#endif
/* ---- RGBA8 frames <-> planar YUV in uint16_t, limited range (identical in each header; defined once) ---- */
#ifndef CATS_COMMON_YUV16_V1
#define CATS_COMMON_YUV16_V1
/* matrix: 5/6 = BT.601, 9 = BT.2020, anything else BT.709 (H.273 numbers) */
static inline void cats__yuv_coeffs(unsigned matrix, double *kr, double *kb)
{
  *kr = matrix == 5 || matrix == 6 ? 0.299 : matrix == 9 ? 0.2627 : 0.2126;
  *kb = matrix == 5 || matrix == 6 ? 0.114 : matrix == 9 ? 0.0593 : 0.0722;
}
/* All frames of v as Y, Cb, Cr planes with chroma subsampled by hs x vs (1 or 2). NULL: no memory or too large. */
static inline uint16_t *cats__video_to_yuv16(const cats_video *v, unsigned hs, unsigned vs, unsigned depth, unsigned matrix, size_t *samples)
{
  size_t w = v->width, h = v->height, cw = (w + hs - 1) / hs, ch = (h + vs - 1) / vs, one = w * h + 2 * cw * ch;
  if (!one || v->frames > (SIZE_MAX / 8) / one) return NULL;
  uint16_t *out = (uint16_t *)malloc(one * v->frames * sizeof *out);
  double kr, kb;
  float unit = (float)(1u << (depth - 8));
  if (!out) return NULL;
  cats__yuv_coeffs(matrix, &kr, &kb);
  const float yr = (float)(kr * 219 / 255) * unit, yb = (float)(kb * 219 / 255) * unit, yg = (float)((1 - kr - kb) * 219 / 255) * unit;
  const float cu = (float)(112 / 255.0 / (1 - kb)) * unit, cv = (float)(112 / 255.0 / (1 - kr)) * unit;
  const float fr = (float)kr, fb = (float)kb, fg = (float)(1 - kr - kb), y0 = 16 * unit + 0.5f, c0 = 128 * unit + 0.5f;
  for (size_t f = 0; f < v->frames; f++) {
    const uint8_t *src = v->rgba + f * w * h * 4;
    uint16_t *py = out + f * one, *pu = py + w * h, *pv = pu + cw * ch;
    for (size_t i = 0; i < w * h; i++) {
      const uint8_t *p = src + i * 4;
      py[i] = (uint16_t)(y0 + yr * p[0] + yg * p[1] + yb * p[2]);
    }
    for (size_t y = 0; y < ch; y++) {
      for (size_t x = 0; x < cw; x++) {
        unsigned r = 0, g = 0, b = 0, n = 0;
        for (size_t sy = y * vs; sy < y * vs + vs && sy < h; sy++) {
          for (size_t sx = x * hs; sx < x * hs + hs && sx < w; sx++, n++) {
            const uint8_t *p = src + (sy * w + sx) * 4;
            r += p[0];
            g += p[1];
            b += p[2];
          }
        }
        float k = 1.0f / (float)n, luma = (fr * (float)r + fg * (float)g + fb * (float)b) * k;
        pu[y * cw + x] = (uint16_t)(c0 + cu * ((float)b * k - luma));
        pv[y * cw + x] = (uint16_t)(c0 + cv * ((float)r * k - luma));
      }
    }
  }
  *samples = one * v->frames;
  return out;
}
/* One planar frame to RGBA8. alpha: optional plane of adepth bits. */
static inline void cats__yuv16_to_rgba(const uint16_t *yuv, unsigned w, unsigned h, unsigned hs, unsigned vs, unsigned depth, unsigned matrix, int full,
                                       const uint16_t *alpha, unsigned adepth, uint8_t *rgba)
{
  size_t cw = ((size_t)w + hs - 1) / hs, ch = ((size_t)h + vs - 1) / vs;
  const uint16_t *pu = yuv + (size_t)w * h, *pv = pu + cw * ch;
  double kr, kb, unit = (double)(1u << (depth - 8)), top = (double)((1u << depth) - 1);
  cats__yuv_coeffs(matrix, &kr, &kb);
  const float ys = (float)(full ? 255 / top : 255 / (219 * unit)), cs = (float)(full ? 255 / top : 255 / (224 * unit));
  const float y0 = full ? 0 : (float)(16 * unit), c0 = (float)(128 * unit);
  const float rv = (float)(2 * (1 - kr)) * cs, bu = (float)(2 * (1 - kb)) * cs;
  const float gu = (float)(kb / (1 - kr - kb)) * bu, gv = (float)(kr / (1 - kr - kb)) * rv;
  for (size_t y = 0; y < h; y++) {
    for (size_t x = 0; x < w; x++) {
      size_t c = y / vs * cw + x / hs, i = y * w + x;
      float l = ((float)yuv[i] - y0) * ys + 0.5f, u = (float)pu[c] - c0, v = (float)pv[c] - c0, q[3];
      q[0] = l + rv * v;
      q[1] = l - gu * u - gv * v;
      q[2] = l + bu * u;
      for (unsigned k = 0; k < 3; k++) rgba[i * 4 + k] = (uint8_t)(q[k] < 0 ? 0 : q[k] > 255 ? 255 : q[k]);
      rgba[i * 4 + 3] = alpha ? (uint8_t)((alpha[i] * 255u + (1u << (adepth - 1))) / ((1u << adepth) - 1)) : 255;
    }
  }
}
static inline int cats__video_alloc(cats_video *v, unsigned w, unsigned h, size_t frames, uint32_t num, uint32_t den)
{
  size_t one = (size_t)w * h * 4;
  if (!one || !frames || one / 4 / w != h || frames > ((size_t)1 << 32) / one) return CATS_ERR_DECODE;
  v->rgba = (uint8_t *)malloc(one * frames);
  if (!v->rgba) return CATS_ERR_NOMEM;
  v->width = w;
  v->height = h;
  v->frames = frames;
  v->fps_num = num && den ? num : 25;
  v->fps_den = num && den ? den : 1;
  return CATS_OK;
}
static inline int cats__video_ok(const cats_video *in, uint8_t **out, size_t *out_n)
{
  return in && in->rgba && in->width && in->height && in->frames && out && out_n;
}
static inline void cats__video_fps(const cats_video *in, unsigned *num, unsigned *den)
{
  int ok = in->fps_num && in->fps_den;
  *num = ok ? in->fps_num : 25;
  *den = ok ? in->fps_den : 1;
}
/* options->quality 1..100 (0 or no options: def) to a quantiser between worst (1) and best (100) */
static inline unsigned cats__quant(const cats_options *opt, int def, unsigned best, unsigned worst)
{
  int q = opt && opt->quality > 0 ? opt->quality : def;
  if (q > 100) q = 100;
  return best + (unsigned)((worst - best) * (unsigned)(100 - q) + 49) / 99;
}
#endif /* CATS_COMMON_YUV16_V1 */
/* Frame rate of the first video track of a QuickTime/MP4 file: its media timescale over the first sample's duration. */
#ifndef CATS_COMMON_MOV_FPS_V1
#define CATS_COMMON_MOV_FPS_V1
static inline void cats__mov_fps(const uint8_t *p, size_t n, uint32_t *num, uint32_t *den)
{
#define CATS__BE32(q) ((uint32_t)(q)[0] << 24 | (uint32_t)(q)[1] << 16 | (uint32_t)(q)[2] << 8 | (q)[3])
  uint32_t scale = 0;
  size_t at = 0, end = n;
  while (end - at >= 8) {
    uint64_t size = CATS__BE32(p + at);
    const uint8_t *t = p + at + 4;
    size_t head = 8;
    if (size == 1 && end - at >= 16) {
      size = (uint64_t)CATS__BE32(p + at + 8) << 32 | CATS__BE32(p + at + 12);
      head = 16;
    } else if (!size) size = end - at;
    if (size < head || size > end - at) return;
    if (!memcmp(t, "moov", 4) || !memcmp(t, "trak", 4) || !memcmp(t, "mdia", 4) || !memcmp(t, "minf", 4) || !memcmp(t, "stbl", 4)) {
      at += head; /* containers: walk their children in place */
      continue;
    }
    if (!memcmp(t, "mdhd", 4) && size >= 32) scale = CATS__BE32(p + at + (p[at + 8] ? 28 : 20));
    if (!memcmp(t, "stts", 4) && size >= 24 && scale) {
      uint32_t d = CATS__BE32(p + at + 20), a = scale, b = d;
      if (!d) return;
      while (b) {
        uint32_t r = a % b;
        a = b;
        b = r;
      }
      *num = scale / a;
      *den = d / a;
      return;
    }
    at += (size_t)size;
  }
#undef CATS__BE32
}
#endif /* CATS_COMMON_MOV_FPS_V1 */
#ifndef CATS_PRORES_API_V1
#define CATS_PRORES_API_V1

static inline int cats_prores_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  static const unsigned rn[9] = {0, 24000, 24, 25, 30000, 30, 50, 60000, 60}, rd[9] = {1, 1001, 1, 1, 1001, 1, 1, 1001, 1};
  cats_prores_info info;
  uint16_t *yuv = NULL;
  size_t samples = 0;
  uint32_t num = 0, den = 0;
  int mov, rc;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (n < 8) return CATS_ERR_FORMAT;
  mov = !memcmp(src + 4, "ftyp", 4) || !memcmp(src + 4, "moov", 4) || !memcmp(src + 4, "mdat", 4) || !memcmp(src + 4, "wide", 4) || !memcmp(src + 4, "free", 4);
  if (!mov && memcmp(src + 4, "icpf", 4)) return CATS_ERR_FORMAT;
  memset(&info, 0, sizeof info);
  rc = mov ? cats_prores_decode_mov(src, n, 10, 8, (size_t)1 << 32, &yuv, &samples, &info)
           : cats_prores_decode_stream(src, n, 10, 8, (size_t)1 << 32, &yuv, &samples, &info);
  if (rc) return mov ? CATS_ERR_FORMAT : CATS_ERR_DECODE;
  if (mov) cats__mov_fps(src, n, &num, &den);
  if ((!num || !den) && info.frame_rate_code < 9) {
    num = rn[info.frame_rate_code];
    den = rd[info.frame_rate_code];
  }
  rc = info.frames ? cats__video_alloc(out, info.width, info.height, info.frames, num, den) : CATS_ERR_DECODE;
  if (!rc) {
    size_t px = (size_t)info.width * info.height, one = samples / info.frames;
    unsigned hs = info.chroma == 444 ? 1 : 2;
    size_t color = px + 2 * ((size_t)info.width + hs - 1) / hs * info.height;
    for (size_t f = 0; f < info.frames; f++)
      cats__yuv16_to_rgba(yuv + f * one, info.width, info.height, hs, 1, 10, info.matrix, 0,
                          info.alpha_bits && one >= color + px ? yuv + f * one + color : NULL, 8, out->rgba + f * px * 4);
  }
  free(yuv);
  return rc;
}

/* QuickTime with ProRes 422 HQ (10-bit 4:2:2, BT.709); quality 100 = finest quantiser. */
static inline int cats_prores_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  static const unsigned rn[9] = {0, 24000, 24, 25, 30000, 30, 50, 60000, 60}, rd[9] = {1, 1001, 1, 1, 1001, 1, 1, 1001, 1};
  cats_prores_options o;
  cats_prores_ex_stats st;
  size_t samples;
  unsigned num, den;
  if (!cats__video_ok(in, out, out_n)) return CATS_ERR_ARG;
  memset(&o, 0, sizeof o);
  cats__video_fps(in, &num, &den);
  for (unsigned i = 1; i < 9; i++)
    if ((uint64_t)num * rd[i] == (uint64_t)rn[i] * den) o.base.frame_rate_code = i;
  if (!o.base.frame_rate_code) return CATS_ERR_UNSUPPORTED; /* the format only knows these rates */
  o.base.width = in->width;
  o.base.height = in->height;
  o.base.chroma = 422;
  o.base.quant_index = cats__quant(opt, 90, 1, 24);
  o.base.slice_log2 = 3;
  o.depth = 10;
  o.profile = 3;
  o.primaries = o.transfer = o.matrix = 1;
  uint16_t *yuv = cats__video_to_yuv16(in, 2, 1, 10, 1, &samples);
  if (!yuv) return CATS_ERR_NOMEM;
  int rc = cats_prores_encode_mov_ex(yuv, samples, in->frames, &o, out, out_n, &st);
  free(yuv);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_PRORES_API_V1 */

/* ==== cats common API (end) ==== */
