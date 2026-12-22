/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_JPEG2000_H
#define CATS_JPEG2000_H

#include <stdint.h>
#include <stddef.h>
#include <math.h>

/* v1404: JPEG 2000 Part 1 (ITU-T T.800, 2015), reversible 5/3 and irreversible 9/7 DWT,
 * MQ arithmetic coding and EBCOT bitplanes. Original C99 implementation.
 * SPDX-License-Identifier: MPL-2.0. No external codec dependency.
 * Unsigned right-aligned u16, interleaved gray/GA/RGB/RGBA, one quality layer.
 * qstep_q8=0 selects 5/3; positive values select 9/7 scalar quantization
 * in units of 1/256 input sample. discard omits low bitplanes (0..16).
 */
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned width, height, channels, bits, levels, tile_size, discard, qstep_q8;
} cats_j2k_config;
typedef struct {
  size_t tiles, packets, codeblocks, coded_blocks, coding_passes, bytes;
} cats_j2k_stats;
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_j2k__buf;
static inline void cats_j2k__append(cats_j2k__buf *b, const void *p, size_t n)
{
  if (b->bad || !n)return;
  if (n > SIZE_MAX - b->n) {
    b->bad = 1;
    return;
  }
  if (b->n + n > b->cap) {
    size_t c = b->cap ? b->cap : 256;
    while (c < b->n + n) {
      if (c > SIZE_MAX / 2) {
        c = b->n + n;
        break;
      }
      c *= 2;
    }
    uint8_t *q = (uint8_t*)realloc(b->p, c);
    if (!q) {
      b->bad = 1;
      return;
    }
    b->p = q;
    b->cap = c;
  }
  memcpy(b->p + b->n, p, n);
  b->n += n;
}
static inline void cats_j2k__put(cats_j2k__buf*b, uint32_t v, unsigned n)
{
  uint8_t p[4];
  for (unsigned i = 0; i < n; i++)p[n - 1 - i] = (uint8_t)(v >> (8 * i));
  cats_j2k__append(b, p, n);
}
static inline void cats_j2k__patch(cats_j2k__buf*b, size_t off, uint32_t v)
{
  if (b->bad || off > b->n || b->n - off < 4) {
    b->bad = 1;
    return;
  }
  for (unsigned i = 0; i < 4; i++)b->p[off + i] = (uint8_t)(v >> (24 - 8 * i));
}
static inline unsigned cats_j2k__log2(unsigned v)
{
  unsigned n = 0;
  while (v >>= 1)n++;
  return n;
}
/* Annex C Table C.2: Qe, NMPS, NLPS, switch. */
static const struct {
  uint16_t q;
  uint8_t m, l, s;
} cats_j2k__prob[47] = {
  {0x5601, 1, 1, 1}, {0x3401, 2, 6, 0}, {0x1801, 3, 9, 0}, {0x0ac1, 4, 12, 0}, {0x0521, 5, 29, 0}, {0x0221, 38, 33, 0},
  {0x5601, 7, 6, 1}, {0x5401, 8, 14, 0}, {0x4801, 9, 14, 0}, {0x3801, 10, 14, 0}, {0x3001, 11, 17, 0}, {0x2401, 12, 18, 0}, {0x1c01, 13, 20, 0}, {0x1601, 29, 21, 0},
  {0x5601, 15, 14, 1}, {0x5401, 16, 14, 0}, {0x5101, 17, 15, 0}, {0x4801, 18, 16, 0}, {0x3801, 19, 17, 0}, {0x3401, 20, 18, 0}, {0x3001, 21, 19, 0}, {0x2801, 22, 19, 0}, {0x2401, 23, 20, 0}, {0x2201, 24, 21, 0}, {0x1c01, 25, 22, 0}, {0x1801, 26, 23, 0}, {0x1601, 27, 24, 0}, {0x1401, 28, 25, 0}, {0x1201, 29, 26, 0}, {0x1101, 30, 27, 0},
  {0x0ac1, 31, 28, 0}, {0x09c1, 32, 29, 0}, {0x08a1, 33, 30, 0}, {0x0521, 34, 31, 0}, {0x0441, 35, 32, 0}, {0x02a1, 36, 33, 0}, {0x0221, 37, 34, 0}, {0x0141, 38, 35, 0}, {0x0111, 39, 36, 0}, {0x0085, 40, 37, 0}, {0x0049, 41, 38, 0}, {0x0025, 42, 39, 0}, {0x0015, 43, 40, 0}, {0x0009, 44, 41, 0}, {0x0005, 45, 42, 0}, {0x0001, 45, 43, 0}, {0x5601, 46, 46, 0}
};
typedef struct {
  cats_j2k__buf b;
  uint32_t a, c;
  unsigned ct;
  uint8_t state[19], mps[19];
} cats_j2k__mq;
static inline void cats_j2k__mq_init(cats_j2k__mq *m)
{
  memset(m, 0, sizeof(*m));
  m->a = 0x8000;
  m->ct = 12;
  m->state[0] = 4;
  m->state[17] = 3;
  m->state[18] = 46;
  cats_j2k__put(&m->b, 0, 1);
}
/* The leading dummy byte allows carry propagation into the pending byte. */
static inline void cats_j2k__mq_byte(cats_j2k__mq*m)
{
  if (m->b.bad)return;
  uint8_t *last = m->b.p + m->b.n - 1;
  if (*last == 255) {
    cats_j2k__put(&m->b, m->c >> 20, 1);
    m->c &= 0xfffff;
    m->ct = 7;
  } else if (!(m->c & 0x8000000)) {
    cats_j2k__put(&m->b, m->c >> 19, 1);
    m->c &= 0x7ffff;
    m->ct = 8;
  } else {
    ++*last;
    if (*last == 255) {
      m->c &= 0x7ffffff;
      cats_j2k__put(&m->b, m->c >> 20, 1);
      m->c &= 0xfffff;
      m->ct = 7;
    } else {
      cats_j2k__put(&m->b, m->c >> 19, 1);
      m->c &= 0x7ffff;
      m->ct = 8;
    }
  }
}
static inline void cats_j2k__mq_bit(cats_j2k__mq*m, unsigned cx, unsigned bit)
{
  if (m->b.bad)return;
  unsigned i = m->state[cx], q = cats_j2k__prob[i].q;
  m->a -= q;
  if (bit == m->mps[cx]) {
    if (m->a & 0x8000) {
      m->c += q;
      return;
    }
    if (m->a < q)m->a = q;
    else m->c += q;
    m->state[cx] = cats_j2k__prob[i].m;
  } else {
    if (m->a < q)m->c += q;
    else m->a = q;
    m->mps[cx] ^= cats_j2k__prob[i].s;
    m->state[cx] = cats_j2k__prob[i].l;
  }
  do {
    m->a <<= 1;
    m->c <<= 1;
    if (!--m->ct) {
      cats_j2k__mq_byte(m);
      if (m->b.bad)return;
    }
  } while (!(m->a & 0x8000));
}
static inline void cats_j2k__mq_finish(cats_j2k__mq*m)
{
  if (m->b.bad)return;
  uint32_t lim = m->c + m->a;
  m->c |= 0xffff;
  if (m->c >= lim)m->c -= 0x8000;
  m->c <<= m->ct;
  cats_j2k__mq_byte(m);
  if (m->b.bad)return;
  m->c <<= m->ct;
  cats_j2k__mq_byte(m);
  if (m->b.bad)return;
  if (m->b.n > 1 && m->b.p[m->b.n - 1] == 255)m->b.n--;
  if (m->b.n > 1) {
    m->b.n--;
    memmove(m->b.p, m->b.p + 1, m->b.n);
  } else m->b.bad = 1;
}
/* Each cell has significance (bit0), sign (bit1), visited (bit2), refined
 * (bit3). A padded one-cell border is insignificant. A second plane, CATS_J2K__CELLS
 * bytes further on, caches which neighbours are significant (W E N S NW NE SW SE from bit0):
 * it changes once per coefficient but is read several times per bit plane. */
#define CATS_J2K__CELLS (66 * 66)
static const uint8_t cats_j2k__ctx_table[3][256] = { /* LL/LH, HL, HH */
  {
    0, 5, 5, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 1, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
    1, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
    1, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
    2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
    1, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
    2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
    2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
    2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8, 2, 6, 6, 8, 3, 7, 7, 8, 3, 7, 7, 8, 4, 7, 7, 8,
  },
  {
    0, 3, 3, 4, 5, 7, 7, 7, 5, 7, 7, 7, 8, 8, 8, 8, 1, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
    1, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8, 2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
    1, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8, 2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
    2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8, 2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
    1, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8, 2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
    2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8, 2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
    2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8, 2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
    2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8, 2, 3, 3, 4, 6, 7, 7, 7, 6, 7, 7, 7, 8, 8, 8, 8,
  },
  {
    0, 1, 1, 2, 1, 2, 2, 2, 1, 2, 2, 2, 2, 2, 2, 2, 3, 4, 4, 5, 4, 5, 5, 5, 4, 5, 5, 5, 5, 5, 5, 5,
    3, 4, 4, 5, 4, 5, 5, 5, 4, 5, 5, 5, 5, 5, 5, 5, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    3, 4, 4, 5, 4, 5, 5, 5, 4, 5, 5, 5, 5, 5, 5, 5, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    3, 4, 4, 5, 4, 5, 5, 5, 4, 5, 5, 5, 5, 5, 5, 5, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
    6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
    8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
  },
};
static inline unsigned cats_j2k__ctx(const uint8_t *s, unsigned orient)
{
  return cats_j2k__ctx_table[orient == 3 ? 2 : orient == 1][s[CATS_J2K__CELLS]];
}
static inline void cats_j2k__significant(uint8_t *s, unsigned stride, unsigned negative)
{
  uint8_t *n = s + CATS_J2K__CELLS, *up = n - stride, *down = n + stride;
  *s |= (uint8_t)(1 + 2 * negative);
  n[1] |= 1;
  n[-1] |= 2;
  down[0] |= 4;
  up[0] |= 8;
  down[1] |= 16;
  down[-1] |= 32;
  up[1] |= 64;
  up[-1] |= 128;
}
static inline int cats_j2k__sgn(unsigned s)
{
  return (s & 1) ? ((s & 2) ? -1 : 1) : 0;
}
static inline int cats_j2k__clip_sign(int x)
{
  return (x > 0) - (x < 0);
}
static inline void cats_j2k__sign(cats_j2k__mq*m, uint8_t*s, unsigned stride, int val)
{
  int h = cats_j2k__clip_sign(cats_j2k__sgn(s[-1]) + cats_j2k__sgn(s[1]));
  int v = cats_j2k__clip_sign(cats_j2k__sgn(s[-(int)stride]) + cats_j2k__sgn(s[stride]));
  unsigned flip = (h < 0 || (!h && v < 0)), ctx;
  if (h < 0) {
    h = -h;
    v = -v;
  }
  ctx = h ? 12 + v : 9 + (v != 0);
  cats_j2k__mq_bit(m, ctx, (val < 0)^flip);
  cats_j2k__significant(s, stride, val < 0);
}
static inline unsigned cats_j2k__mag(int32_t x)
{
  return (unsigned)(x < 0 ? -x : x);
}
#include "cats_htj2k.h"

static inline void cats_j2k__sig(cats_j2k__mq*m, uint8_t*s, unsigned st, unsigned o, int32_t val, unsigned mask)
{
  unsigned bit = (cats_j2k__mag(val)&mask) != 0;
  cats_j2k__mq_bit(m, cats_j2k__ctx(s, o), bit);
  if (bit)cats_j2k__sign(m, s, st, val);
}
typedef struct {
  cats_j2k__buf data;
  unsigned planes, passes;
} cats_j2k__block;
static inline int cats_j2k__block_encode(cats_j2k__block*b, const int32_t*p, unsigned pitch, unsigned w, unsigned h, unsigned orient, unsigned discard)
{
  uint8_t state[2 * CATS_J2K__CELLS] = {0};
  unsigned st = w + 2, maximum = 0;
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
      unsigned v = cats_j2k__mag(p[(size_t)y * pitch + x]);
      if (v > maximum)maximum = v;
    }
  if (!maximum)return 0;
  b->planes = cats_j2k__log2(maximum) +1;
  if (b->planes <= discard) {
    b->planes = 0;
    return 0;
  }
  b->passes = 3 * (b->planes - discard) -2;
  cats_j2k__mq m;
  cats_j2k__mq_init(&m);
  for (int plane = (int)b->planes - 1; plane >= (int)discard; plane--) {
    unsigned mask = 1u << plane;
    if (plane != (int)b->planes - 1) {
      /* significance propagation, stripe scan */
      for (unsigned y0 = 0; y0 < h; y0 += 4)for (unsigned x = 0; x < w; x++)for (unsigned y = y0; y < h && y < y0 + 4; y++) {
            uint8_t*s = state + (y + 1) * st + x + 1;
            if (!(*s & 1) && cats_j2k__ctx(s, orient)) {
              cats_j2k__sig(&m, s, st, orient, p[(size_t)y * pitch + x], mask);
              *s |= 4;
            }
          }
      /* refinement for previously significant samples */
      for (unsigned y0 = 0; y0 < h; y0 += 4)for (unsigned x = 0; x < w; x++)for (unsigned y = y0; y < h && y < y0 + 4; y++) {
            uint8_t*s = state + (y + 1) * st + x + 1;
            if ((*s & 5) == 1) {
              unsigned cx = (*s & 8) ? 16 : 14 + (cats_j2k__ctx(s, orient) != 0);
              cats_j2k__mq_bit(&m, cx, (cats_j2k__mag(p[(size_t)y * pitch + x])&mask) != 0);
              *s |= 8;
            }
          }
    }
    /* cleanup, with a run symbol only for complete 4-row columns */
    for (unsigned y0 = 0; y0 < h; y0 += 4)for (unsigned x = 0; x < w; x++) {
        unsigned y = y0;
        int run = y0 + 4 <= h;
        if (run)for (unsigned k = 0; k < 4; k++) {
            uint8_t*s = state + (y0 + k + 1) * st + x + 1;
            if ((*s & 5) || cats_j2k__ctx(s, orient)) {
              run = 0;
              break;
            }
          }
        if (run) {
          unsigned k = 0;
          while (k < 4 && !(cats_j2k__mag(p[(size_t)(y0 + k) * pitch + x])&mask))k++;
          cats_j2k__mq_bit(&m, 17, k < 4);
          if (k == 4)continue;
          cats_j2k__mq_bit(&m, 18, k >> 1);
          cats_j2k__mq_bit(&m, 18, k & 1);
          y = y0 + k;
          cats_j2k__sign(&m, state + (y + 1)*st + x + 1, st, p[(size_t)y * pitch + x]);
          y++;
        }
        for (; y < h && y < y0 + 4; y++) {
          uint8_t*s = state + (y + 1) * st + x + 1;
          if (!(*s & 5))cats_j2k__sig(&m, s, st, orient, p[(size_t)y * pitch + x], mask);
          *s &= (uint8_t)~4u;
        }
      }
  }
  cats_j2k__mq_finish(&m);
  b->data = m.b;
  return m.b.bad ? -1 : 0;
}
/* Integer floor division; no implementation-defined negative shift. */
static inline int32_t cats_j2k__floor(int32_t x, unsigned s)
{
  int32_t d = (int32_t)(1u << s);
  return x >= 0 ? x / d : -1 - (-1 - x) / d;
}
static inline void cats_j2k__dwt1(int32_t *p, unsigned stride, unsigned n, unsigned phase, int32_t *tmp)
{
  if (n < 2) {
    if (n && phase) *p *= 2;
    return;
  }
  unsigned lo = (n + 1 - phase) / 2;
  for (unsigned i = 1 - phase; i < n; i += 2) {
    unsigned l = i ? i - 1 : 1, r = i + 1 < n ? i + 1 : i - 1;
    tmp[lo + i / 2] = p[(size_t)i * stride] -
                       cats_j2k__floor(p[(size_t)l * stride] + p[(size_t)r * stride], 1);
  }
  for (unsigned i = phase; i < n; i += 2) {
    unsigned l = (i ? i - 1 : 1) / 2, r = (i + 1 < n ? i + 1 : i - 1) / 2;
    tmp[i / 2] = p[(size_t)i * stride] + cats_j2k__floor(tmp[lo + l] + tmp[lo + r] + 2, 2);
  }
  for (unsigned i = 0; i < n; i++) p[(size_t)i * stride] = tmp[i];
}
static inline void cats_j2k__dwt(int32_t *p, unsigned w, unsigned h, unsigned levels,
                                 unsigned tx, unsigned ty, int32_t *tmp)
{
  unsigned xw = w, yh = h;
  for (unsigned l = 0; l < levels && xw && yh; l++) {
    unsigned px = tx & 1u, py = ty & 1u;
    for (unsigned x = 0; x < xw; x++) cats_j2k__dwt1(p + x, w, yh, py, tmp);
    for (unsigned y = 0; y < yh; y++) cats_j2k__dwt1(p + (size_t)y * w, 1, xw, px, tmp);
    xw = (xw + 1 - px) / 2;
    yh = (yh + 1 - py) / 2;
    tx = (tx + 1) / 2;
    ty = (ty + 1) / 2;
  }
}
/* Annex F.4.8.2, four lifting steps with symmetric boundaries. */
static inline void cats_j2k__dwt97_1(double *p, unsigned stride, unsigned n, unsigned phase, double *tmp)
{
  static const double lift[4] = {-1.586134342059924, -0.052980118572961, 0.882911075530934, 0.443506852043971};
  const double k = 1.230174104914001;
  if (n < 2) {
    if (n && phase) *p *= 2;
    return;
  }
  for (unsigned z = 0; z < 4; z++) for (unsigned i = phase ^ (1u - (z & 1u)); i < n; i += 2) {
    unsigned l = i ? i - 1 : 1, r = i + 1 < n ? i + 1 : i - 1;
    p[(size_t)i * stride] += lift[z] * (p[(size_t)l * stride] + p[(size_t)r * stride]);
  }
  unsigned lo = (n + 1 - phase) / 2;
  for (unsigned i = 0; i < n; i++) {
    unsigned high = (i & 1u) != phase;
    tmp[(high ? lo : 0) + i / 2] = p[(size_t)i * stride] * (high ? k : 1.0 / k);
  }
  for (unsigned i = 0; i < n; i++) p[(size_t)i * stride] = tmp[i];
}
static inline void cats_j2k__dwt97(double *p, unsigned w, unsigned h, unsigned levels,
                                   unsigned tx, unsigned ty, double *tmp)
{
  unsigned xw = w, yh = h;
  for (unsigned l = 0; l < levels && xw && yh; l++) {
    unsigned px = tx & 1u, py = ty & 1u;
    for (unsigned x = 0; x < xw; x++) cats_j2k__dwt97_1(p + x, w, yh, py, tmp);
    for (unsigned y = 0; y < yh; y++) cats_j2k__dwt97_1(p + (size_t)y * w, 1, xw, px, tmp);
    xw = (xw + 1 - px) / 2;
    yh = (yh + 1 - py) / 2;
    tx = (tx + 1) / 2;
    ty = (ty + 1) / 2;
  }
}
/* Q8 step in source sample units, converted to the normative 11-bit
 * mantissa. Quantization uses the exactly represented step, not the
 * potentially unrepresentable requested value. */
static inline unsigned cats_j2k__qm(unsigned q)
{
  unsigned l = cats_j2k__log2(q), base = 1u << l;
  return (unsigned)(((uint64_t)(q - base) * 2048) / base);
}
static inline unsigned cats_j2k__qe(const cats_j2k_config*c)
{
  return c->bits + 8 - cats_j2k__log2(c->qstep_q8);
}
static inline double cats_j2k__qstep(unsigned q)
{
  return ((double)(1u << cats_j2k__log2(q)) / 256.0) * (1.0 + cats_j2k__qm(q) / 2048.0);
}
/* Packet header bit writer (MSB first, seven bits after 0xff). */
typedef struct {
  cats_j2k__buf*b;
  unsigned acc, left;
} cats_j2k__ph;
static inline void cats_j2k__ph_bit(cats_j2k__ph*p, unsigned v)
{
  p->acc = (p->acc << 1) | (v & 1);
  if (!--p->left) {
    cats_j2k__put(p->b, p->acc, 1);
    p->left = p->acc == 255 ? 7 : 8;
    p->acc = 0;
  }
}
static inline void cats_j2k__ph_bits(cats_j2k__ph*p, unsigned v, unsigned n)
{
  while (n)cats_j2k__ph_bit(p, v >> (--n));
}
static inline void cats_j2k__ph_end(cats_j2k__ph*p)
{
  if (p->left != 8)cats_j2k__put(p->b, p->acc << p->left, 1);
}
/* Tile <=1024; a subband has at most 16x16 blocks. Tag trees store
 * minimum leaf value, and shared lower bound already signalled. */
typedef struct {
  unsigned w[16], h[16], off[16], levels;
  uint8_t *val, *low, *known;
} cats_j2k__tree;

static inline int cats_j2k__tree_init(cats_j2k__tree *t, unsigned w, unsigned h)
{
  memset(t, 0, sizeof *t);
  unsigned count = 0;
  for (;;) {
    unsigned k = t->levels++;
    t->off[k] = count;
    t->w[k] = w;
    t->h[k] = h;
    count += w * h;
    if (w == 1 && h == 1) break;
    w = (w + 1) / 2;
    h = (h + 1) / 2;
  }
  t->val = (uint8_t *)calloc(count, 3);
  if (!t->val) return -1;
  t->low = t->val + count;
  t->known = t->low + count;
  return 0;
}

static inline void cats_j2k__tree_minimum(cats_j2k__tree *t)
{
  for (unsigned k = 1; k < t->levels; k++) {
    unsigned nw = t->w[k], nh = t->h[k];
    unsigned w = t->w[k - 1], h = t->h[k - 1];
    uint8_t *parent = t->val + t->off[k], *child = t->val + t->off[k - 1];
    memset(parent, 255, nw * nh);
    for (unsigned y = 0; y < h; y++) for (unsigned x = 0; x < w; x++) {
      uint8_t *minimum = parent + y / 2 * nw + x / 2;
      if (child[y * w + x] < *minimum) *minimum = child[y * w + x];
    }
  }
}
static inline void cats_j2k__tree_emit(cats_j2k__tree*t, cats_j2k__ph*p, unsigned x, unsigned y, unsigned lim)
{
  unsigned low = 0;
  for (unsigned k = t->levels; k-->0;) {
    unsigned i = t->off[k] + (y >> k) * t->w[k] + (x >> k);
    if (low < t->low[i])low = t->low[i];
    while (low < lim) {
      if (low >= t->val[i]) {
        if (!t->known[i]) {
          cats_j2k__ph_bit(p, 1);
          t->known[i] = 1;
        }
        break;
      }
      cats_j2k__ph_bit(p, 0);
      low++;
    }
    t->low[i] = (uint8_t)low;
  }
}
static inline void cats_j2k__passes(cats_j2k__ph*p, unsigned n)
{
  if (n == 1)cats_j2k__ph_bit(p, 0);
  else if (n == 2)cats_j2k__ph_bits(p, 2, 2);
  else if (n <= 5)cats_j2k__ph_bits(p, 12 + n - 3, 4);
  else if (n <= 36)cats_j2k__ph_bits(p, 0x1e0+n - 6, 9);
  else cats_j2k__ph_bits(p, 0xff80+n - 37, 16);
}
/* One packet per component and resolution in each tile (one layer, LRCP,
 * default single precinct). A band owns all its 64x64 codeblocks. */
typedef struct {
  unsigned w, h, x, y, orient, mb, bw, bh, phase_x, phase_y;
  cats_j2k__block*blocks;
} cats_j2k__band;
static inline int cats_j2k__packet(cats_j2k__buf*out, const int32_t*plane, unsigned pitch, cats_j2k__band*band, unsigned nb, unsigned discard, cats_j2k_stats*stats, unsigned ht, unsigned bw, unsigned bh)
{
  cats_j2k__ph ph = {out, 0, 8};
  int rc = -1, any = 0;
  for (unsigned j = 0; j < nb; j++) {
    cats_j2k__band*a = band + j;
    a->bw = a->w ? (a->w + a->phase_x + bw - 1) / bw : 0;
    a->bh = a->h ? (a->h + a->phase_y + bh - 1) / bh : 0;
    if (!a->bw || !a->bh)continue;
    if ((size_t)a->bw * a->bh > 262144) goto end;
    a->blocks = (cats_j2k__block*)calloc((size_t)a->bw * a->bh, sizeof(*a->blocks));
    if (!a->blocks)goto end;
    for (unsigned y = 0; y < a->bh; y++)for (unsigned x = 0; x < a->bw; x++) {
        cats_j2k__block*b = a->blocks + y * a->bw + x;
        unsigned start_x = x ? bw * x - a->phase_x : 0;
        unsigned start_y = y ? bh * y - a->phase_y : 0;
        unsigned end_x = bw * (x + 1) - a->phase_x;
        unsigned end_y = bh * (y + 1) - a->phase_y;
        if (end_x > a->w) end_x = a->w;
        if (end_y > a->h) end_y = a->h;
        unsigned w = end_x - start_x, h = end_y - start_y;
        const int32_t *samples = plane + (size_t)(a->y + start_y) * pitch + a->x + start_x;
        if (ht) {
          unsigned nonempty = 0;
          for (unsigned r = 0; r < h && !nonempty; r++)
            for (unsigned c = 0; c < w; c++)
              nonempty |= cats_j2k__mag(samples[(size_t)r * pitch + c]) >> discard;
          if (nonempty) {
            if (discard >= a->mb || cats_ht_encode(&b->data, samples, pitch, w, h, discard, a->mb - discard)) goto end;
            b->planes = 1 + discard;
            b->passes = 1;
          }
        } else if (cats_j2k__block_encode(b, samples, pitch, w, h, a->orient, discard) ||
                   b->planes > a->mb) goto end;
        stats->codeblocks++;
        if (b->planes) {
          any = 1;
          stats->coded_blocks++;
          stats->coding_passes += b->passes;
        }
      }
  }
  cats_j2k__ph_bit(&ph, (unsigned)any);
  stats->packets++;
  if (any)for (unsigned j = 0; j < nb; j++) {
      cats_j2k__band*a = band + j;
      unsigned n = a->bw * a->bh;
      if (!n)continue;
      cats_j2k__tree it = {0}, zt = {0};
      if (cats_j2k__tree_init(&it, a->bw, a->bh) || cats_j2k__tree_init(&zt, a->bw, a->bh)) {
        free(it.val);
        free(zt.val);
        goto end;
      }
      for (unsigned k = 0; k < n; k++) {
        cats_j2k__block*b = a->blocks + k;
        it.val[k] = b->planes ? 0 : 1;
        zt.val[k] = (uint8_t)(a->mb - b->planes);
      }
      cats_j2k__tree_minimum(&it);
      cats_j2k__tree_minimum(&zt);
      for (unsigned y = 0; y < a->bh; y++)for (unsigned x = 0; x < a->bw; x++) {
          unsigned k = y * a->bw + x;
          cats_j2k__block*b = a->blocks + k;
          cats_j2k__tree_emit(&it, &ph, x, y, 1);
          if (!b->planes)continue;
          cats_j2k__tree_emit(&zt, &ph, x, y, zt.val[k] + 1);
          cats_j2k__passes(&ph, b->passes);
          if (!b->data.n || b->data.n > UINT32_MAX) {
            free(it.val);
            free(zt.val);
            goto end;
          }
          unsigned lenbits = 3 + cats_j2k__log2(b->passes), need = cats_j2k__log2((unsigned)b->data.n) +1;
          while (lenbits < need) {
            cats_j2k__ph_bit(&ph, 1);
            lenbits++;
          }
          cats_j2k__ph_bit(&ph, 0);
          cats_j2k__ph_bits(&ph, (unsigned)b->data.n, lenbits);
        }
      free(it.val);
      free(zt.val);
    }
  cats_j2k__ph_end(&ph);
  if (any)for (unsigned j = 0; j < nb; j++) {
      cats_j2k__band*a = band + j;
      for (unsigned k = 0; k < a->bw * a->bh; k++)cats_j2k__append(out, a->blocks[k].data.p, a->blocks[k].data.n);
    }
  rc = out->bad ? -1 : 0;
end: for (unsigned j = 0; j < nb; j++) {
    cats_j2k__band*a = band + j;
    if (a->blocks) {
      for (unsigned k = 0; k < a->bw * a->bh; k++)free(a->blocks[k].data.p);
      free(a->blocks);
      a->blocks = NULL;
    }
  }
  return rc;
}
static inline size_t cats_j2k_image_samples(const cats_j2k_config*c)
{
  if (!c || !c->width || !c->height || c->width > 16384 || c->height > 16384 || (c->channels < 1 || c->channels > 4) || c->bits < 1||c->bits>16||c->levels>5||c->discard>16||c->qstep_q8>(1u<<(c->bits+8))||c->tile_size<64 || c->tile_size > 1024 || (c->tile_size & (c->tile_size - 1)))return 0;
  if ((uint64_t)((c->width + c->tile_size - 1) / c->tile_size) * ((c->height + c->tile_size - 1) / c->tile_size) > 65535)return 0;
  if ((size_t)c->width > SIZE_MAX / c->height / c->channels / sizeof(uint16_t))return 0;
  return (size_t)c->width * c->height * c->channels;
}
typedef struct {
  unsigned tile_width, tile_height, block_width, block_height;
  unsigned progression, color_transform;
} cats_htj2k_options;

static inline int cats_j2k__tile(cats_j2k__buf*out, const uint16_t*src, const cats_j2k_config*c, unsigned tx, unsigned ty, unsigned ti, cats_j2k_stats*stats, const cats_htj2k_options *ht)
{
  unsigned w = c->width - tx, h = c->height - ty, depth = c->bits, levels = c->levels;
  unsigned tw = ht ? ht->tile_width : c->tile_size, th = ht ? ht->tile_height : c->tile_size;
  if (w > tw) w = tw;
  if (h > th) h = th;
  unsigned span = w > h ? w : h;
  unsigned mct = ht ? ht->color_transform : c->channels >= 3;
  size_t n = (size_t)w * h, off = out->n;
  int32_t*planes = (int32_t*)malloc(n * c->channels * sizeof(*planes));
  int32_t*tmp = (int32_t*)malloc(span * sizeof(*tmp));
  int rc = -1;
  double *fp = NULL,*ft = NULL;
  int32_t bias = (int32_t)(1u << (depth - 1));
  if (!planes || !tmp)goto end;
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
      const uint16_t*p = src + ((size_t)(ty + y) * c->width + tx + x) * c->channels;
      size_t i = (size_t)y * w + x;
      if (!mct) {
        for (unsigned k = 0; k < c->channels; k++) planes[k * n + i] = (int32_t)p[k] - bias;
      } else {
        int32_t r = p[0], g = p[1], b = p[2];
        planes[i] = (r + 2 * g + b) / 4 - bias;
        planes[n + i] = b - g;
        planes[2 * n + i] = r - g;
        if (c->channels == 4)planes[3 * n + i] = (int32_t)p[3] - bias;
      }
    }
  if (c->qstep_q8) {
    fp = (double*)malloc(n * c->channels * sizeof(*fp));
    ft = (double*)malloc(span * sizeof(*ft));
    if (!fp || !ft)goto end;
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
        const uint16_t*p = src + ((size_t)(ty + y) * c->width + tx + x) * c->channels;
        size_t i = (size_t)y * w + x;
        if (!mct) {
          for (unsigned k = 0; k < c->channels; k++) fp[k * n + i] = (double)p[k] - bias;
        } else {
          double r = (double)p[0] - bias, g = (double)p[1] - bias, b = (double)p[2] - bias;
          fp[i] = 0.299 * r + 0.587 * g + 0.114 * b;
          fp[n + i] = -0.16875 * r - 0.33126 * g + 0.5 * b;
          fp[2 * n + i] = 0.5 * r - 0.41869 * g - 0.08131 * b;
          if (c->channels == 4)fp[3 * n + i] = (double)p[3] - bias;
        }
      }
    double step = cats_j2k__qstep(c->qstep_q8);
    for (unsigned k = 0; k < c->channels; k++) {
      cats_j2k__dwt97(fp + k * n, w, h, levels, ht ? tx : 0, ht ? ty : 0, ft);
      for (size_t i = 0; i < n; i++) {
        double v = fp[k * n + i] / step;
        if (!(v >= -2147483647.0 && v <= 2147483647.0))goto end;
        planes[k * n + i] = (int32_t)v;
      }
    }
  } else for (unsigned k = 0; k < c->channels; k++)cats_j2k__dwt(planes + k * n, w, h, levels, ht ? tx : 0, ht ? ty : 0, tmp);
  cats_j2k__put(out, 0xff90, 2);
  cats_j2k__put(out, 10, 2);
  cats_j2k__put(out, ti, 2);
  cats_j2k__put(out, 0, 4);
  cats_j2k__put(out, 0, 1);
  cats_j2k__put(out, 1, 1);
  cats_j2k__put(out, 0xff93, 2);
  unsigned ws[6], hs[6], xs[6], ys[6];
  ws[0] = w;
  hs[0] = h;
  xs[0] = ht ? tx : 0;
  ys[0] = ht ? ty : 0;
  for (unsigned l = 1; l <= levels; l++) {
    ws[l] = (ws[l - 1] + 1 - (xs[l - 1] & 1u)) / 2;
    hs[l] = (hs[l - 1] + 1 - (ys[l - 1] & 1u)) / 2;
    xs[l] = (xs[l - 1] + 1) / 2;
    ys[l] = (ys[l - 1] + 1) / 2;
  }
  /* QCD + per-chroma QCC, four guard bits for bounded 5/3 coefficient growth. */
  for (unsigned res = 0; res <= levels; res++)for (unsigned k = 0; k < c->channels; k++) {
      unsigned d = levels - res, mb = (c->qstep_q8 ? cats_j2k__qe(c) : depth + (mct && k > 0 && k < 3)) + 3;
      if (ht && (!ws[d] || !hs[d])) continue;
      cats_j2k__band b[3];
      memset(b, 0, sizeof(b));
      unsigned nb = res ? 3 : 1;
      if (!res) {
        b[0].w = ws[d];
        b[0].h = hs[d];
        b[0].mb = mb;
      } else {
        unsigned lw = ws[d + 1], lh = hs[d + 1], hw = ws[d] - lw, hh = hs[d] - lh;
        b[0].x = lw;
        b[0].w = hw;
        b[0].h = lh;
        b[0].orient = 1;
        b[0].mb = mb + 1;
        b[1].y = lh;
        b[1].w = lw;
        b[1].h = hh;
        b[1].orient = 2;
        b[1].mb = mb + 1;
        b[2].x = lw;
        b[2].y = lh;
        b[2].w = hw;
        b[2].h = hh;
        b[2].orient = 3;
        b[2].mb = mb + 2;
      }
      if (ht) for (unsigned j = 0; j < nb; j++) {
        unsigned x = !res ? xs[d] : (b[j].orient & 1) ? xs[d] / 2 : xs[d + 1];
        unsigned y = !res ? ys[d] : (b[j].orient & 2) ? ys[d] / 2 : ys[d + 1];
        b[j].phase_x = x & (ht->block_width - 1);
        b[j].phase_y = y & (ht->block_height - 1);
      }
      if (cats_j2k__packet(out, planes + k * n, w, b, nb, c->discard, stats, ht != NULL, ht ? ht->block_width : 64, ht ? ht->block_height : 64))goto end;
    }
  if (out->bad || out->n - off > UINT32_MAX)goto end;
  cats_j2k__patch(out, off + 6, (uint32_t)(out->n - off));
  stats->tiles++;
  rc = 0;
end: free(planes);
  free(tmp);
  free(fp);
  free(ft);
  return rc;
}
static inline void cats_j2k__quant(cats_j2k__buf*b, const cats_j2k_config*c, unsigned comp)
{
  cats_j2k__put(b, comp ? 0xff5d : 0xff5c, 2);
  if (c->qstep_q8) {
    unsigned d = cats_j2k__qe(c), m = cats_j2k__qm(c->qstep_q8);
    cats_j2k__put(b, 5 + 6 * c->levels + (comp != 0), 2);
    if (comp)cats_j2k__put(b, comp, 1);
    cats_j2k__put(b, 0x82, 1);
    cats_j2k__put(b, (d << 11) | m, 2);
    for (unsigned l = 0; l < c->levels; l++) {
      cats_j2k__put(b, ((d + 1) << 11) | m, 2);
      cats_j2k__put(b, ((d + 1) << 11) | m, 2);
      cats_j2k__put(b, ((d + 2) << 11) | m, 2);
    }
  } else {
    cats_j2k__put(b, 4 + 3 * c->levels + (comp != 0), 2);
    if (comp)cats_j2k__put(b, comp, 1);
    cats_j2k__put(b, 0x80, 1);
    unsigned d = c->bits + (comp != 0);
    cats_j2k__put(b, d << 3, 1);
    for (unsigned l = 0; l < c->levels; l++) {
      cats_j2k__put(b, (d + 1) << 3, 1);
      cats_j2k__put(b, (d + 1) << 3, 1);
      cats_j2k__put(b, (d + 2) << 3, 1);
    }
  }
}
/* Returns malloc-owned codestream; output and stats unchanged on error. */
static inline int cats_j2k__encode(const uint16_t*src, size_t samples, const cats_j2k_config*c, uint8_t**output, size_t*bytes, cats_j2k_stats*stats, const cats_htj2k_options *ht)
{
  size_t n = cats_j2k_image_samples(c);
  if (!n || n != samples || !src || !output || !bytes)return -1;
  unsigned tw = ht ? ht->tile_width : c->tile_size, th = ht ? ht->tile_height : c->tile_size;
  unsigned mct = ht ? ht->color_transform : c->channels >= 3;
  if (ht) {
    unsigned bw = ht->block_width, bh = ht->block_height;
    if (!tw || !th || tw > 16384 || th > 16384 ||
        bw < 4 || bh < 4 || bw > 64 || bh > 64 || (bw & (bw - 1)) || (bh & (bh - 1)) ||
        ht->progression > 2 || mct > 1 || (mct && c->channels < 3) ||
        (uint64_t)((c->width + tw - 1) / tw) * ((c->height + th - 1) / th) > 65535) return -1;
  }
  unsigned max = (1u << c->bits) -1;
  for (size_t i = 0; i < n; i++)if (src[i] > max)return -1;
  cats_j2k__buf b = {NULL, 0, 0, 0};
  cats_j2k_stats st = {0, 0, 0, 0, 0, 0};
  cats_j2k__put(&b, 0xff4f, 2);
  cats_j2k__put(&b, 0xff51, 2);
  cats_j2k__put(&b, 38 + 3 * c->channels, 2);
  cats_j2k__put(&b, ht ? 0x4000 : 0, 2);
  cats_j2k__put(&b, c->width, 4);
  cats_j2k__put(&b, c->height, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, tw, 4);
  cats_j2k__put(&b, th, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, c->channels, 2);
  for (unsigned k = 0; k < c->channels; k++) {
    cats_j2k__put(&b, c->bits - 1, 1);
    cats_j2k__put(&b, 1, 1);
    cats_j2k__put(&b, 1, 1);
  }
  if (ht) {
    unsigned max_bits = (c->qstep_q8 ? cats_j2k__qe(c) : c->bits + mct) + 3 + (c->levels ? 2 : 0);
    unsigned bp = max_bits <= 8 ? 0 : max_bits < 28 ? max_bits - 8 : 13 + (max_bits >> 2);
    cats_j2k__put(&b, 0xff50, 2);
    cats_j2k__put(&b, 8, 2);
    cats_j2k__put(&b, 0x00020000, 4);
    cats_j2k__put(&b, (c->qstep_q8 ? 32 : 0) | bp, 2);
  }
  cats_j2k__put(&b, 0xff52, 2);
  cats_j2k__put(&b, 12, 2);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, ht ? ht->progression : 0, 1);
  cats_j2k__put(&b, 1, 2);
  cats_j2k__put(&b, mct, 1);
  cats_j2k__put(&b, c->levels, 1);
  cats_j2k__put(&b, ht ? cats_j2k__log2(ht->block_width) - 2 : 4, 1);
  cats_j2k__put(&b, ht ? cats_j2k__log2(ht->block_height) - 2 : 4, 1);
  cats_j2k__put(&b, ht ? 0x40 : 0, 1);
  cats_j2k__put(&b, c->qstep_q8 ? 0 : 1, 1);
  cats_j2k__quant(&b, c, 0);
  if (!c->qstep_q8 && mct)for (unsigned k = 1; k < 3; k++)cats_j2k__quant(&b, c, k);
  unsigned ti = 0;
  for (unsigned y = 0; y < c->height; y += th)for (unsigned x = 0; x < c->width; x += tw)if (cats_j2k__tile(&b, src, c, x, y, ti++, &st, ht)) {
        free(b.p);
        return -2;
      }
  cats_j2k__put(&b, 0xffd9, 2);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.bytes = b.n;
  *output = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  return 0;
}
static inline int cats_j2k_encode(const uint16_t *src, size_t samples, const cats_j2k_config *c,
                                   uint8_t **output, size_t *bytes, cats_j2k_stats *stats)
{
  return cats_j2k__encode(src, samples, c, output, bytes, stats, NULL);
}

static inline int cats_htj2k_encode(const uint16_t *src, size_t samples, const cats_j2k_config *c,
                                     const cats_htj2k_options *options, uint8_t **output,
                                     size_t *bytes, cats_j2k_stats *stats)
{
  if (!options) return -1;
  return cats_j2k__encode(src, samples, c, output, bytes, stats, options);
}
/* JP2 signature, File Type, JP2 Header (IHDR, enumerated color), Codestream. */
static inline int cats_j2k_encode_jp2(const uint16_t*src, size_t samples, const cats_j2k_config*c, uint8_t**output, size_t*bytes, cats_j2k_stats*stats)
{
  uint8_t *data = NULL;
  size_t n = 0;
  cats_j2k_stats st;
  cats_j2k__buf b = {NULL, 0, 0, 0};
  if (!output || !bytes)return -1;
  int rc = cats_j2k_encode(src, samples, c, &data, &n, &st);
  if (rc)return rc;
  if (n > UINT32_MAX - 8) {
    free(data);
    return -2;
  }
  cats_j2k__put(&b, 12, 4);
  cats_j2k__put(&b, 0x6a502020, 4);
  cats_j2k__put(&b, 0x0d0a870a, 4);
  cats_j2k__put(&b, 20, 4);
  cats_j2k__put(&b, 0x66747970, 4);
  cats_j2k__put(&b, 0x6a703220, 4);
  cats_j2k__put(&b, 0, 4);
  cats_j2k__put(&b, 0x6a703220, 4);
  unsigned alpha = (c->channels == 2 || c->channels == 4);
  cats_j2k__put(&b, 45 + (alpha ? 10 + 6 * c->channels : 0), 4);
  cats_j2k__put(&b, 0x6a703268, 4);
  cats_j2k__put(&b, 22, 4);
  cats_j2k__put(&b, 0x69686472, 4);
  cats_j2k__put(&b, c->height, 4);
  cats_j2k__put(&b, c->width, 4);
  cats_j2k__put(&b, c->channels, 2);
  cats_j2k__put(&b, c->bits - 1, 1);
  cats_j2k__put(&b, 7, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 15, 4);
  cats_j2k__put(&b, 0x636f6c72, 4);
  cats_j2k__put(&b, 1, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, 0, 1);
  cats_j2k__put(&b, c->channels <= 2 ? 17 : 16, 4);
  if (alpha) {
    cats_j2k__put(&b, 10 + 6 * c->channels, 4);
    cats_j2k__put(&b, 0x63646566, 4);
    cats_j2k__put(&b, c->channels, 2);
    for (unsigned k = 0; k < c->channels; k++) {
      cats_j2k__put(&b, k, 2);
      cats_j2k__put(&b, k == c->channels - 1, 2);
      cats_j2k__put(&b, k == c->channels - 1 ? 0 : k + 1, 2);
    }
  }
  cats_j2k__put(&b, (uint32_t)n + 8, 4);
  cats_j2k__put(&b, 0x6a703263, 4);
  cats_j2k__append(&b, data, n);
  free(data);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.bytes = b.n;
  *output = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  return 0;
}

#ifdef __cplusplus
}
#endif

/* Decoder for the Part 1 MQ bitstream. The interval operations follow
 * T.800 Annex C. The final byte is extended as required for MQ termination. */
typedef struct {
  const uint8_t *p, *end;
  uint32_t a, c;
  unsigned remaining;
  uint8_t state[19], mps[19];
} cats_j2k__mq_reader;

static inline void cats_j2k__mq_read_byte(cats_j2k__mq_reader *m)
{
  unsigned previous = *m->p;
  unsigned next = m->end - m->p > 1 ? m->p[1] : 255;
  if (previous == 255 && next > 0x8f) {
    m->c += 0xff00;
    m->remaining = 8;
  } else if (m->end - m->p == 1) {
    m->c += 0xff00;
    m->remaining = 8;
  } else {
    m->p++;
    m->remaining = previous == 255 ? 7 : 8;
    m->c += next << (16 - m->remaining);
  }
}

static inline unsigned cats_j2k__mq_read(cats_j2k__mq_reader *m, unsigned context)
{
  unsigned current = m->state[context], q = cats_j2k__prob[current].q;
  unsigned likely = m->mps[context], symbol, less_probable;
  m->a -= q;
  if ((m->c >> 16) < q) {
    less_probable = m->a >= q;
    m->a = q;
  } else {
    m->c -= q << 16;
    if (m->a >= 0x8000) return likely;
    less_probable = m->a < q;
  }
  symbol = likely ^ less_probable;
  if (less_probable) {
    m->mps[context] ^= cats_j2k__prob[current].s;
    m->state[context] = cats_j2k__prob[current].l;
  } else {
    m->state[context] = cats_j2k__prob[current].m;
  }
  do {
    if (!m->remaining) cats_j2k__mq_read_byte(m);
    m->a <<= 1;
    m->c <<= 1;
    m->remaining--;
  } while (m->a < 0x8000);
  return symbol;
}

static inline int32_t cats_j2k__read_sign(cats_j2k__mq_reader *m, uint8_t *s,
                                        unsigned stride, int32_t bit)
{
  int h = cats_j2k__clip_sign(cats_j2k__sgn(s[-1]) + cats_j2k__sgn(s[1]));
  int v = cats_j2k__clip_sign(cats_j2k__sgn(s[-(int)stride]) + cats_j2k__sgn(s[stride]));
  unsigned flip = h < 0 || (!h && v < 0);
  if (h < 0) {
    h = -h;
    v = -v;
  }
  unsigned context = h ? (unsigned)(12 + v) : 9u + (v != 0);
  unsigned sign = cats_j2k__mq_read(m, context) ^ flip;
  cats_j2k__significant(s, stride, sign);
  return sign ? -bit : bit;
}

static inline int cats_j2k__block_decode(const uint8_t *p, size_t bytes, unsigned planes,
                                         unsigned passes, unsigned style, unsigned orient,
                                         int32_t *out, uint8_t *precision, unsigned pitch,
                                         unsigned width, unsigned height)
{
  uint8_t state[2 * CATS_J2K__CELLS] = {0};
  unsigned stride = width + 2;
  if (!bytes || !planes || planes > 25 || !passes || passes > 3 * planes - 2 ||
      width > 64 || height > 64) return -1;
  cats_j2k__mq_reader m = {0};
  m.p = p;
  m.end = p + bytes;
  m.a = 0x8000;
  m.c = (uint32_t)*p << 16;
  m.state[0] = 4;
  m.state[17] = 3;
  m.state[18] = 46;
  cats_j2k__mq_read_byte(&m);
  m.c <<= 7;
  m.remaining -= 7;
  for (unsigned pass = 0; pass < passes; pass++) {
    unsigned kind = pass % 3;
    unsigned level = planes - 1 - (pass + 2) / 3;
    int32_t bit = (int32_t)(1u << level);
    for (unsigned stripe = 0; stripe < height; stripe += 4) {
      unsigned end = stripe + 4 < height ? stripe + 4 : height;
      for (unsigned x = 0; x < width; x++) {
        unsigned y = stripe;
        if (kind == 0 && end - stripe == 4) {
          unsigned run = 1;
          for (unsigned row = stripe; row < end; row++) {
            const uint8_t *s = state + (row + 1) * stride + x + 1;
            if ((*s & 5) || cats_j2k__ctx(s, orient)) { run = 0; break; }
          }
          if (run) {
            if (!cats_j2k__mq_read(&m, 17)) continue;
            y += 2 * cats_j2k__mq_read(&m, 18);
            y += cats_j2k__mq_read(&m, 18);
            uint8_t *s = state + (y + 1) * stride + x + 1;
            size_t index = (size_t)y * pitch + x;
            out[index] = cats_j2k__read_sign(&m, s, stride, bit);
            if (precision) precision[index] = (uint8_t)level;
            y++;
          }
        }
        for (; y < end; y++) {
          uint8_t *s = state + (y + 1) * stride + x + 1;
          size_t index = (size_t)y * pitch + x;
          int32_t *v = out + index;
          unsigned context = cats_j2k__ctx(s, orient);
          if (kind == 2) {
            if ((*s & 5) == 1) {
              unsigned refine = (*s & 8) ? 16 : 14 + (context != 0);
              if (cats_j2k__mq_read(&m, refine)) *v += (*s & 2) ? -bit : bit;
              *s |= 8;
              if (precision) precision[index] = (uint8_t)level;
            }
          } else if (kind == 0) {
            if (!(*s & 5) && cats_j2k__mq_read(&m, context)) {
              *v = cats_j2k__read_sign(&m, s, stride, bit);
              if (precision) precision[index] = (uint8_t)level;
            }
            *s &= (uint8_t)~4u;
          } else if (!(*s & 1) && context) {
            if (cats_j2k__mq_read(&m, context)) {
              *v = cats_j2k__read_sign(&m, s, stride, bit);
              if (precision) precision[index] = (uint8_t)level;
            }
            *s |= 4;
          }
        }
      }
    }
    if (kind == 0 && (style & 32)) {
      unsigned marker = 0;
      for (unsigned i = 0; i < 4; i++) marker = 2 * marker + cats_j2k__mq_read(&m, 18);
      if (marker != 10) return -1;
    }
    if (style & 2) {
      memset(m.state, 0, sizeof(m.state));
      memset(m.mps, 0, sizeof(m.mps));
      m.state[0] = 4;
      m.state[17] = 3;
      m.state[18] = 46;
    }
  }
  return 0;
}

typedef struct {
  const uint8_t *p, *end;
  unsigned value, remaining, stuffed, bad;
} cats_j2k__packet_reader;

static inline unsigned cats_j2k__packet_bits(cats_j2k__packet_reader *r, unsigned count)
{
  unsigned value = 0;
  for (unsigned i = 0; i < count; i++) {
    if (!r->remaining) {
      if (r->p == r->end) { r->bad = 1; return 0; }
      r->value = *r->p++;
      if (r->stuffed && r->value > 127) { r->bad = 1; return 0; }
      r->remaining = r->stuffed ? 7 : 8;
      r->stuffed = r->value == 255;
    }
    value = (value << 1) | ((r->value >> --r->remaining) & 1u);
  }
  return value;
}

static inline unsigned cats_j2k__read_passes(cats_j2k__packet_reader *r)
{
  if (!cats_j2k__packet_bits(r, 1)) return 1;
  if (!cats_j2k__packet_bits(r, 1)) return 2;
  unsigned n = cats_j2k__packet_bits(r, 2);
  if (n < 3) return n + 3;
  n = cats_j2k__packet_bits(r, 5);
  if (n < 31) return n + 6;
  return cats_j2k__packet_bits(r, 7) + 37;
}

typedef struct {
  unsigned w[16], off[16], last, count;
  uint8_t *low, *known;
} cats_j2k__read_tree;

static inline int cats_j2k__read_tree_init(cats_j2k__read_tree *t, unsigned w, unsigned h)
{
  t->count = 0;
  for (unsigned i = 0; i < 16; i++) {
    t->w[i] = w;
    t->off[i] = t->count;
    t->count += w * h;
    if (w == 1 && h == 1) {
      t->last = i;
      t->low = (uint8_t*)calloc(t->count, 2);
      if (!t->low) return -1;
      t->known = t->low + t->count;
      return 0;
    }
    w = (w + 1) / 2;
    h = (h + 1) / 2;
  }
  return -1;
}

static inline unsigned cats_j2k__tree_read(cats_j2k__read_tree *t, cats_j2k__packet_reader *r,
                                           unsigned x, unsigned y, unsigned limit)
{
  unsigned low = 0;
  for (unsigned layer = t->last + 1; layer-- > 0;) {
    unsigned index = t->off[layer] + (y >> layer) * t->w[layer] + (x >> layer);
    if (low < t->low[index]) low = t->low[index];
    while (low < limit && !t->known[index]) {
      if (cats_j2k__packet_bits(r, 1)) t->known[index] = 1;
      else low++;
    }
    t->low[index] = (uint8_t)low;
  }
  return low;
}

static inline unsigned cats_j2k__be16(const uint8_t *p)
{
  return ((unsigned)p[0] << 8) | p[1];
}

static inline uint32_t cats_j2k__be32(const uint8_t *p)
{
  return ((uint32_t)cats_j2k__be16(p) << 16) | cats_j2k__be16(p + 2);
}

static inline unsigned cats_j2k__ceil_pow2(unsigned x, unsigned power)
{
  return (x + (1u << power) - 1) >> power;
}

typedef struct {
  unsigned x0, y0, x1, y1, offset_x, offset_y, orient, planes;
} cats_j2k__read_band;

typedef struct {
  unsigned planes, passes;
  size_t bytes;
} cats_j2k__read_block;

typedef struct {
  cats_j2k__read_band band;
  unsigned bx, by, bw, bh;
  cats_j2k__read_block *blocks;
} cats_j2k__read_packet_band;

static inline int cats_j2k__read_packet_header(cats_j2k__packet_reader *r,
                                               cats_j2k__read_packet_band *b,
                                               unsigned block_x, unsigned block_y, unsigned ht)
{
  if (b->band.x0 == b->band.x1 || b->band.y0 == b->band.y1) return 0;
  b->bx = b->band.x0 >> block_x;
  b->by = b->band.y0 >> block_y;
  b->bw = cats_j2k__ceil_pow2(b->band.x1, block_x) - b->bx;
  b->bh = cats_j2k__ceil_pow2(b->band.y1, block_y) - b->by;
  size_t count = (size_t)b->bw * b->bh;
  if (count > 262144) return -1;
  b->blocks = (cats_j2k__read_block*)calloc(count, sizeof(*b->blocks));
  cats_j2k__read_tree inclusion = {0}, missing = {0};
  int ret = -2;
  if (!b->blocks || cats_j2k__read_tree_init(&inclusion, b->bw, b->bh) ||
      cats_j2k__read_tree_init(&missing, b->bw, b->bh)) goto done;
  ret = -1;
  for (unsigned y = 0; y < b->bh; y++) {
    for (unsigned x = 0; x < b->bw; x++) {
      if (cats_j2k__tree_read(&inclusion, r, x, y, 1)) continue;
      unsigned zero = cats_j2k__tree_read(&missing, r, x, y, b->band.planes);
      if (zero >= b->band.planes || r->bad) goto done;
      cats_j2k__read_block *block = b->blocks + (size_t)y * b->bw + x;
      block->planes = b->band.planes - zero;
      block->passes = cats_j2k__read_passes(r);
      unsigned length_bits = 3 + cats_j2k__log2(block->passes);
      while (cats_j2k__packet_bits(r, 1)) {
        if (++length_bits > 31) goto done;
      }
      block->bytes = cats_j2k__packet_bits(r, length_bits);
      if (r->bad || !block->bytes) goto done;
      if (ht ? block->passes != 1 || block->bytes < 2 : block->passes > 3 * block->planes - 2) goto done;
    }
  }
  if (!r->bad) ret = 0;
done:
  free(inclusion.low);
  free(missing.low);
  return ret;
}

static inline int cats_j2k__read_packet(const uint8_t **data, const uint8_t *end, int32_t *plane,
                                        uint8_t *precision, unsigned pitch, unsigned style, unsigned packet_flags,
                                        unsigned block_x, unsigned block_y,
                                        const cats_j2k__read_band *bands, unsigned count)
{
  cats_j2k__packet_reader r = {*data, end, 0, 0, 0, 0};
  if (packet_flags & 2) {
    if (end - r.p < 6 || cats_j2k__be16(r.p) != 0xff91 || cats_j2k__be16(r.p + 2) != 4) return -1;
    r.p += 6;
  }
  cats_j2k__read_packet_band part[3] = {0};
  int ret = -1;
  unsigned present = cats_j2k__packet_bits(&r, 1);
  if (!r.bad && present) {
    for (unsigned i = 0; i < count; i++) {
      part[i].band = bands[i];
      ret = cats_j2k__read_packet_header(&r, &part[i], block_x, block_y, style & 64);
      if (ret) goto done;
    }
  }
  ret = -1;
  if (r.bad) goto done;
  if (r.stuffed) {
    if (r.p == end || *r.p >= 128) goto done;
    r.p++;
  }
  if (packet_flags & 4) {
    if (end - r.p < 2 || cats_j2k__be16(r.p) != 0xff92) goto done;
    r.p += 2;
  }
  for (unsigned i = 0; i < count; i++) {
    const cats_j2k__read_packet_band *b = &part[i];
    for (unsigned y = 0; y < b->bh; y++) {
      for (unsigned x = 0; x < b->bw; x++) {
        const cats_j2k__read_block *block = b->blocks + (size_t)y * b->bw + x;
        if (!block->bytes) continue;
        unsigned x0 = (b->bx + x) << block_x, y0 = (b->by + y) << block_y;
        unsigned x1 = x0 + (1u << block_x), y1 = y0 + (1u << block_y);
        if (x0 < b->band.x0) x0 = b->band.x0;
        if (y0 < b->band.y0) y0 = b->band.y0;
        if (x1 > b->band.x1) x1 = b->band.x1;
        if (y1 > b->band.y1) y1 = b->band.y1;
        size_t at = (size_t)(b->band.offset_y + y0 - b->band.y0) * pitch + b->band.offset_x + x0 - b->band.x0;
        if (block->bytes > (size_t)(end - r.p)) goto done;
        uint8_t *levels = precision ? precision + at : NULL;
        int rc = style & 64 ?
          cats_ht_decode(r.p, block->bytes, plane + at, levels, pitch, x1 - x0, y1 - y0, block->planes - 1) :
          cats_j2k__block_decode(r.p, block->bytes, block->planes, block->passes, style,
                                 b->band.orient, plane + at, levels, pitch, x1 - x0, y1 - y0);
        if (rc) goto done;
        r.p += block->bytes;
      }
    }
  }
  *data = r.p;
  ret = 0;
done:
  for (unsigned i = 0; i < count; i++) free(part[i].blocks);
  return ret;
}

typedef struct {
  unsigned levels, block_x, block_y, style, progression, flags, transform, mct, layers;
  uint8_t precinct[16];
} cats_j2k__coding;

typedef struct {
  unsigned count, guard, style;
  uint16_t steps[46];
} cats_j2k__quantization;

typedef struct {
  unsigned x0, y0, x1, y1, tile_x, tile_y, tile_width, tile_height, channels;
  unsigned depth[4];
  cats_j2k__coding mode;
  cats_j2k__quantization quant[5];
} cats_j2k__picture;

static inline int cats_j2k__read_coding(cats_j2k__coding *c, const uint8_t *p, size_t bytes)
{
  if (bytes < 10 || (p[0] & ~7u) || p[1] > 2 || cats_j2k__be16(p + 2) != 1 ||
      p[4] > 1 || p[5] > 15 || p[6] > 4 || p[7] > 4 || (p[8] & ~98u) || p[9] > 1 ||
      bytes != 10 + ((p[0] & 1) ? 1u + p[5] : 0)) return -1;
  c->flags = p[0];
  c->progression = p[1];
  c->layers = 1;
  c->mct = p[4];
  c->levels = p[5];
  c->block_x = p[6] + 2;
  c->block_y = p[7] + 2;
  c->style = p[8];
  c->transform = p[9];
  for (unsigned i = 0; i <= c->levels; i++)
    c->precinct[i] = p[0] & 1 ? p[10 + i] : 255;
  return 0;
}

static inline int cats_j2k__read_quantization(cats_j2k__quantization *q, const uint8_t *p,
                                               size_t bytes)
{
  if (bytes < 2) return -1;
  q->style = p[0] & 31u;
  q->guard = p[0] >> 5;
  if (!q->style) {
    if (bytes > 47) return -1;
    q->count = (unsigned)bytes - 1;
    for (unsigned i = 0; i < q->count; i++) q->steps[i] = (uint16_t)((p[i + 1] >> 3) << 11);
  } else {
    if (q->style > 2 || ((bytes - 1) & 1) || bytes > 93 || (q->style == 1 && bytes != 3)) return -1;
    q->count = (unsigned)(bytes - 1) / 2;
    for (unsigned i = 0; i < q->count; i++) q->steps[i] = (uint16_t)cats_j2k__be16(p + 1 + i * 2);
    if (q->style == 1) {
      q->count = 46;
      unsigned e = q->steps[0] >> 11, mantissa = q->steps[0] & 2047u;
      for (unsigned i = 1; i < q->count; i++) {
        unsigned reduction = (i - 1) / 3;
        unsigned exp = e > reduction ? e - reduction : 0;
        q->steps[i] = (uint16_t)((exp << 11) | mantissa);
      }
    }
  }
  return 0;
}

static inline int cats_j2k__read_picture(cats_j2k__picture *q, const uint8_t *p, size_t bytes)
{
  if (bytes < 36) return -1;
  q->x1 = cats_j2k__be32(p + 2);
  q->y1 = cats_j2k__be32(p + 6);
  q->x0 = cats_j2k__be32(p + 10);
  q->y0 = cats_j2k__be32(p + 14);
  q->tile_width = cats_j2k__be32(p + 18);
  q->tile_height = cats_j2k__be32(p + 22);
  q->tile_x = cats_j2k__be32(p + 26);
  q->tile_y = cats_j2k__be32(p + 30);
  q->channels = cats_j2k__be16(p + 34);
  if (q->x0 >= q->x1 || q->y0 >= q->y1 || q->x1 > 65535 || q->y1 > 65535 ||
      !q->tile_width || !q->tile_height || q->tile_width > 65535 || q->tile_height > 65535 ||
      q->tile_x > q->x0 || q->tile_y > q->y0 ||
      q->tile_width <= q->x0 - q->tile_x || q->tile_height <= q->y0 - q->tile_y ||
      !q->channels || q->channels > 4 || bytes != 36 + 3 * q->channels) return -1;
  for (unsigned i = 0; i < q->channels; i++) {
    unsigned depth = (p[36 + i * 3] & 127u) + 1;
    if (depth > 16 || p[37 + i * 3] != 1 || p[38 + i * 3] != 1 ||
        (i && depth != q->depth[0])) return -1;
    q->depth[i] = depth;
  }
  return 0;
}

static inline int cats_j2k__idwt1(int32_t *data, unsigned stride, unsigned n,
                                  unsigned parity, int32_t *tmp)
{
  if (n < 2) {
    if (n && parity) *data /= 2;
    return 0;
  }
  unsigned lows = (n + 1 - parity) / 2;
  for (unsigned i = 0; i < n; i++)
    tmp[i] = data[(size_t)(((i & 1u) != parity ? lows : 0) + i / 2) * stride];
  for (unsigned i = parity; i < n; i += 2) {
    int64_t a = (int64_t)tmp[i ? i - 1 : 1] + tmp[i + 1 < n ? i + 1 : i - 1] + 2;
    int64_t v = tmp[i] - (a >= 0 ? a / 4 : -1 - (-1 - a) / 4);
    if (v < INT32_MIN || v > INT32_MAX) return -1;
    tmp[i] = (int32_t)v;
  }
  for (unsigned i = 1u - parity; i < n; i += 2) {
    int64_t a = (int64_t)tmp[i ? i - 1 : 1] + tmp[i + 1 < n ? i + 1 : i - 1];
    int64_t v = tmp[i] + (a >= 0 ? a / 2 : -1 - (-1 - a) / 2);
    if (v < INT32_MIN || v > INT32_MAX) return -1;
    tmp[i] = (int32_t)v;
  }
  for (unsigned i = 0; i < n; i++) data[(size_t)i * stride] = tmp[i];
  return 0;
}

static inline int cats_j2k__idwt(int32_t *data, const unsigned area[4], unsigned levels, int32_t *tmp)
{
  unsigned pitch = area[2] - area[0];
  for (unsigned l = levels; l-- > 0;) {
    unsigned x0 = cats_j2k__ceil_pow2(area[0], l), y0 = cats_j2k__ceil_pow2(area[1], l);
    unsigned w = cats_j2k__ceil_pow2(area[2], l) - x0;
    unsigned h = cats_j2k__ceil_pow2(area[3], l) - y0;
    if (!w || !h) continue;
    for (unsigned y = 0; y < h; y++)
      if (cats_j2k__idwt1(data + (size_t)y * pitch, 1, w, x0 & 1u, tmp)) return -1;
    for (unsigned x = 0; x < w; x++)
      if (cats_j2k__idwt1(data + x, pitch, h, y0 & 1u, tmp)) return -1;
  }
  return 0;
}

static inline void cats_j2k__idwt97_line(double *data, unsigned stride, unsigned n,
                                         unsigned parity, double *tmp)
{
  static const double lift[4] = {-1.586134342059924, -0.052980118572961,
                                 0.882911075530934, 0.443506852043971};
  const double k = 1.230174104914001;
  if (n < 2) {
    if (n && parity) *data *= .5;
    return;
  }
  unsigned low_count = (n + 1 - parity) / 2;
  for (unsigned i = 0; i < n; i++) {
    unsigned high = (i & 1u) != parity;
    tmp[i] = data[(size_t)((high ? low_count : 0) + i / 2) * stride] * (high ? 1 / k : k);
  }
  for (unsigned stage = 4; stage-- > 0;) {
    unsigned phase = parity ^ (1u - (stage & 1u));
    for (unsigned i = phase; i < n; i += 2) {
      unsigned left = i ? i - 1 : 1, right = i + 1 < n ? i + 1 : i - 1;
      tmp[i] -= lift[stage] * (tmp[left] + tmp[right]);
    }
  }
  for (unsigned i = 0; i < n; i++) data[(size_t)i * stride] = tmp[i];
}

static inline void cats_j2k__idwt97(double *data, const unsigned area[4], unsigned levels,
                                     double *tmp)
{
  unsigned pitch = area[2] - area[0];
  for (unsigned l = levels; l-- > 0;) {
    unsigned x0 = cats_j2k__ceil_pow2(area[0], l), y0 = cats_j2k__ceil_pow2(area[1], l);
    unsigned w = cats_j2k__ceil_pow2(area[2], l) - x0;
    unsigned h = cats_j2k__ceil_pow2(area[3], l) - y0;
    if (!w || !h) continue;
    for (unsigned y = 0; y < h; y++) cats_j2k__idwt97_line(data + (size_t)y * pitch, 1, w, x0 & 1u, tmp);
    for (unsigned x = 0; x < w; x++) cats_j2k__idwt97_line(data + x, pitch, h, y0 & 1u, tmp);
  }
}

static inline int cats_j2k__read_tile(const uint8_t *data, const uint8_t *end,
                                     const cats_j2k__picture *q, const unsigned area[4], uint16_t *out)
{
  const cats_j2k__coding *mode = &q->mode;
  unsigned width = area[2] - area[0], height = area[3] - area[1];
  size_t count = (size_t)width * height;
  if (!count || count > 16u * 1024u * 1024u || (mode->mct && q->channels < 3)) return -1;
  unsigned span = width > height ? width : height;
  int32_t *plane = (int32_t*)calloc(count * q->channels, sizeof(*plane));
  int32_t *tmp = (int32_t*)malloc(span * sizeof(*tmp));
  double *real = mode->transform ? NULL : (double*)calloc(count * q->channels, sizeof(*real));
  double *line = mode->transform ? NULL : (double*)malloc(span * sizeof(*line));
  uint8_t *precision = mode->transform ? NULL : (uint8_t*)calloc(count * q->channels, 1);
  uint32_t limit = (1u << q->depth[0]) - 1;
  int64_t bias = INT64_C(1) << (q->depth[0] - 1);
  unsigned pitch = q->x1 - q->x0;
  int ret = -2;
  if (!plane || !tmp || (!mode->transform && (!real || !line || !precision))) goto done;
  ret = -1;
  for (unsigned res = 0; res <= mode->levels; res++) {
    unsigned d = mode->levels - res;
    unsigned px = mode->precinct[res] & 15u, py = mode->precinct[res] >> 4;
    unsigned rx0 = cats_j2k__ceil_pow2(area[0], d), ry0 = cats_j2k__ceil_pow2(area[1], d);
    unsigned rx1 = cats_j2k__ceil_pow2(area[2], d), ry1 = cats_j2k__ceil_pow2(area[3], d);
    if (rx0 == rx1 || ry0 == ry1) continue;
    if (((rx1 - 1) >> px) != (rx0 >> px) || ((ry1 - 1) >> py) != (ry0 >> py) ||
        (res && (!px || !py))) goto done;
    unsigned bx = px - (res != 0), by = py - (res != 0);
    if (bx > mode->block_x) bx = mode->block_x;
    if (by > mode->block_y) by = mode->block_y;
    for (unsigned ch = 0; ch < q->channels; ch++) {
      const cats_j2k__quantization *quant = &q->quant[q->quant[ch + 1].count ? ch + 1 : 0];
      unsigned bands_count = res ? 3 : 1;
      unsigned base = res ? 1 + 3 * (res - 1) : 0;
      if (quant->count < base + bands_count || (mode->transform && quant->style)) goto done;
      cats_j2k__read_band bands[3] = {{0}};
      for (unsigned i = 0; i < bands_count; i++) {
        cats_j2k__read_band *b = &bands[i];
        unsigned exp = (quant->steps[base + i] >> 11) + quant->guard;
        if (!exp || exp > 26) goto done;
        b->planes = exp - 1;
        if (!res) {
          b->x0 = rx0;
          b->y0 = ry0;
          b->x1 = rx1;
          b->y1 = ry1;
        } else {
          unsigned lx0 = cats_j2k__ceil_pow2(rx0, 1), ly0 = cats_j2k__ceil_pow2(ry0, 1);
          unsigned lx1 = cats_j2k__ceil_pow2(rx1, 1), ly1 = cats_j2k__ceil_pow2(ry1, 1);
          unsigned hx0 = rx0 / 2, hy0 = ry0 / 2, hx1 = rx1 / 2, hy1 = ry1 / 2;
          unsigned high_x = (i + 1) & 1u, high_y = (i + 1) >> 1;
          b->orient = i + 1;
          b->x0 = high_x ? hx0 : lx0;
          b->y0 = high_y ? hy0 : ly0;
          b->x1 = high_x ? hx1 : lx1;
          b->y1 = high_y ? hy1 : ly1;
          b->offset_x = high_x ? lx1 - lx0 : 0;
          b->offset_y = high_y ? ly1 - ly0 : 0;
        }
      }
      int rc = cats_j2k__read_packet(&data, end, plane + ch * count,
                                     precision ? precision + ch * count : NULL, width,
                                     mode->style, mode->flags, bx, by, bands, bands_count);
      if (rc) { ret = rc; goto done; }
      if (real) for (unsigned i = 0; i < bands_count; i++) {
        const cats_j2k__read_band *b = &bands[i];
        unsigned word = quant->steps[base + i], exp = word >> 11;
        unsigned gain = (b->orient & 1u) + (b->orient >> 1);
        double scale = ldexp(1.0 + (word & 2047u) / 2048.0, (int)q->depth[ch] + (int)gain - (int)exp);
        for (unsigned y = 0; y < b->y1 - b->y0; y++) {
          size_t start = ch * count + (size_t)(y + b->offset_y) * width + b->offset_x;
          for (unsigned x = 0; x < b->x1 - b->x0; x++) {
            int32_t value = plane[start + x];
            double center = ldexp(.5, precision[start + x]);
            real[start + x] = value ? (value + (value < 0 ? -center : center)) * scale : 0;
          }
        }
      }
    }
  }
  if (data != end) goto done;
  for (unsigned ch = 0; ch < q->channels; ch++) {
    if (real) cats_j2k__idwt97(real + ch * count, area, mode->levels, line);
    else if (cats_j2k__idwt(plane + ch * count, area, mode->levels, tmp)) goto done;
  }
  for (unsigned y = 0; y < height; y++) {
    for (unsigned x = 0; x < width; x++) {
      size_t i = (size_t)y * width + x;
      size_t p = ((size_t)(area[1] - q->y0 + y) * pitch + area[0] - q->x0 + x) * q->channels;
      if (real) {
        double v[4];
        for (unsigned k = 0; k < q->channels; k++) v[k] = real[k * count + i];
        if (mode->mct) {
          double a = v[0], b = v[1], c = v[2];
          v[0] = a + 1.402 * c;
          v[1] = a - 0.344136 * b - 0.714136 * c;
          v[2] = a + 1.772 * b;
        }
        for (unsigned k = 0; k < q->channels; k++) {
          double sample = v[k] + bias;
          out[p + k] = (uint16_t)(sample < 0 ? 0 : sample >= limit ? limit : sample + .5);
        }
        continue;
      }
      int64_t v[4];
      for (unsigned k = 0; k < q->channels; k++) v[k] = plane[k * count + i];
      if (mode->mct) {
        int64_t sum = v[1] + v[2];
        int64_t g = v[0] - (sum >= 0 ? sum / 4 : -1 - (-1 - sum) / 4);
        v[0] = g + v[2];
        v[2] = g + v[1];
        v[1] = g;
      }
      for (unsigned k = 0; k < q->channels; k++) {
        int64_t sample = v[k] + bias;
        out[p + k] = (uint16_t)(sample < 0 ? 0 : sample > limit ? limit : sample);
      }
    }
  }
  ret = 0;
done:
  free(plane);
  free(tmp);
  free(real);
  free(line);
  free(precision);
  return ret;
}

/* Read main and tile header segments. Encoder-specific controls such as
 * progression changes and external packet headers require separate paths. */
static inline int cats_j2k__segment(cats_j2k__picture *q, unsigned marker, const uint8_t *p,
                                     size_t bytes, int tile)
{
  switch (marker) {
    case 0xff51: return tile ? -1 : cats_j2k__read_picture(q, p, bytes);
    case 0xff52: return cats_j2k__read_coding(&q->mode, p, bytes);
    case 0xff5c: return cats_j2k__read_quantization(&q->quant[0], p, bytes);
    case 0xff5d:
      if (bytes < 3 || p[0] >= q->channels) return -1;
      return cats_j2k__read_quantization(&q->quant[p[0] + 1], p + 1, bytes - 1);
    case 0xff53: /* COC */
    case 0xff5e: /* RGN */
    case 0xff5f: /* POC */
    case 0xff60: /* PPM */
    case 0xff61: /* PPT */
      return -1;
    case 0xff50: /* CAP */
      return !tile && bytes == 6 && cats_j2k__be32(p) == 0x00020000 ? 0 : -1;
    default:
      return 0;
  }
}

static inline int cats_j2k__read_header(cats_j2k__picture *q, const uint8_t **p,
                                         const uint8_t *end, unsigned terminator, int tile)
{
  const uint8_t *cur = *p;
  while (end - cur >= 2) {
    unsigned marker = cats_j2k__be16(cur);
    if (marker == terminator) {
      *p = cur + (tile ? 2 : 0);
      return 0;
    }
    if (end - cur < 4 || (marker >> 8) != 255 || marker == 0xff90 ||
        marker == 0xff93 || marker == 0xffd9) return -1;
    unsigned length = cats_j2k__be16(cur + 2);
    if (length < 2 || (size_t)(end - cur - 2) < length ||
        cats_j2k__segment(q, marker, cur + 4, length - 2, tile)) return -1;
    cur += 2 + length;
  }
  return -1;
}

static inline int cats_j2k__codestream(const uint8_t *data, size_t size,
                                        const uint8_t **payload, size_t *length)
{
  static const uint8_t signature[] = {0, 0, 0, 12, 'j', 'P', ' ', ' ', 13, 10, 135, 10};
  if (size >= 4 && cats_j2k__be32(data) == 0xff4fff51u) {
    *payload = data;
    *length = size;
    return 1;
  }
  if (size < sizeof(signature) || memcmp(data, signature, sizeof(signature))) return 0;
  size_t i = sizeof(signature);
  while (size - i >= 8) {
    uint64_t box = cats_j2k__be32(data + i);
    uint32_t type = cats_j2k__be32(data + i + 4);
    unsigned header = 8;
    if (box == 1) {
      if (size - i < 16) return -1;
      box = ((uint64_t)cats_j2k__be32(data + i + 8) << 32) | cats_j2k__be32(data + i + 12);
      header = 16;
    }
    if (!box) box = size - i;
    if (box < header || box > size - i) return -1;
    if (type == 0x6a703263u) {
      *payload = data + i + header;
      *length = (size_t)box - header;
      return 1;
    }
    i += (size_t)box;
  }
  return -1;
}

/* Return malloc-owned, unsigned, right-aligned pixels. max_samples limits
 * the complete interleaved raster, including every component. */
static inline int cats_j2k_decode(const uint8_t *data, size_t bytes, size_t max_samples,
                                  uint16_t **out, size_t *samples, cats_j2k_config *config)
{
  const uint8_t *p;
  size_t size;
  if (!data || !out || !samples || !config || cats_j2k__codestream(data, bytes, &p, &size) != 1 ||
      size < 4 || cats_j2k__be32(p) != 0xff4fff51u) return -1;
  const uint8_t *end = p + size;
  p += 2;
  cats_j2k__picture q = {0};
  if (cats_j2k__read_header(&q, &p, end, 0xff90, 0) || !q.channels || !q.mode.layers || !q.quant[0].count)
    return -1;
  unsigned width = q.x1 - q.x0, height = q.y1 - q.y0;
  if (width > max_samples / height / q.channels || width > SIZE_MAX / height / q.channels / sizeof(uint16_t))
    return -3;
  size_t count = (size_t)width * height * q.channels;
  unsigned cols = (q.x1 - q.tile_x + q.tile_width - 1) / q.tile_width;
  unsigned rows = (q.y1 - q.tile_y + q.tile_height - 1) / q.tile_height;
  if (cols > 65536u / rows) return -1;
  unsigned tiles = cols * rows, complete = 0;
  uint16_t *pixels = (uint16_t*)malloc(count * sizeof(*pixels));
  uint8_t *seen = (uint8_t*)calloc(tiles, 1);
  int ret = -2;
  if (!pixels || !seen) goto done;
  ret = -1;
  while (end - p >= 12 && cats_j2k__be16(p) == 0xff90) {
    unsigned index = cats_j2k__be16(p + 4);
    size_t length = cats_j2k__be32(p + 6);
    if (!length) length = (size_t)(end - p - 2);
    if (cats_j2k__be16(p + 2) != 10 || p[10] || p[11] > 1 ||
        length < 14 || length > (size_t)(end - p) || index >= tiles || seen[index]) goto done;
    const uint8_t *next = p + length;
    p += 12;
    cats_j2k__picture tile = q;
    if (cats_j2k__read_header(&tile, &p, next, 0xff93, 1)) goto done;
    unsigned x = q.tile_x + index % cols * q.tile_width, y = q.tile_y + index / cols * q.tile_height;
    unsigned area[4] = {x < q.x0 ? q.x0 : x, y < q.y0 ? q.y0 : y,
                        x + q.tile_width > q.x1 ? q.x1 : x + q.tile_width,
                        y + q.tile_height > q.y1 ? q.y1 : y + q.tile_height};
    int rc = cats_j2k__read_tile(p, next, &tile, area, pixels);
    if (rc) { ret = rc; goto done; }
    seen[index] = 1;
    complete++;
    p = next;
  }
  if (complete != tiles || end - p != 2 || cats_j2k__be16(p) != 0xffd9) goto done;
  *config = (cats_j2k_config){width, height, q.channels, q.depth[0], q.mode.levels, q.tile_width, 0, 0};
  *out = pixels;
  *samples = count;
  pixels = NULL;
  ret = 0;
done:
  free(pixels);
  free(seen);
  return ret;
}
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

static inline int cats_jpeg2000_image_decode(const uint8_t *data, size_t bytes, cats_image *out)
{
  if (!data || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof(*out));
  const uint8_t *payload;
  size_t length;
  int format = cats_j2k__codestream(data, bytes, &payload, &length);
  if (!format) return CATS_ERR_FORMAT;
  if (format < 0) return CATS_ERR_DECODE;
  cats_j2k_config info;
  uint16_t *pixels = NULL;
  size_t samples;
  int rc = cats_j2k_decode(payload, length, 64u * 1024u * 1024u, &pixels, &samples, &info);
  if (rc) return rc == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  rc = cats__image_alloc(out, info.width, info.height);
  if (!rc) {
    unsigned range = (1u << info.bits) - 1;
    for (size_t i = 0; i < samples / info.channels; i++) {
      const uint16_t *p = pixels + i * info.channels;
      uint8_t *v = out->rgba + i * 4;
      v[0] = (uint8_t)(((unsigned)p[0] * 255 + range / 2) / range);
      if (info.channels <= 2) {
        v[1] = v[2] = v[0];
      } else {
        v[1] = (uint8_t)(((unsigned)p[1] * 255 + range / 2) / range);
        v[2] = (uint8_t)(((unsigned)p[2] * 255 + range / 2) / range);
      }
      v[3] = info.channels == 2 || info.channels == 4 ?
          (uint8_t)(((unsigned)p[info.channels - 1] * 255 + range / 2) / range) : 255;
    }
  }
  free(pixels);
  return rc;
}

static inline int cats_j2k__image_encode(const cats_image *image, const cats_options *options,
                                         uint8_t **data, size_t *size, int jp2)
{
  (void)options;
  if (!image || !image->rgba || !data || !size || !image->width || !image->height ||
      image->width > 16384 || image->height > 16384 ||
      image->height > 16u * 1024u * 1024u / image->width) return CATS_ERR_ARG;
  size_t count = (size_t)image->width * image->height;
  unsigned channels = 3;
  for (size_t i = 0; i < count; i++) {
    if (image->rgba[4 * i + 3] != 255) { channels = 4; break; }
  }
  unsigned smaller = image->width < image->height ? image->width : image->height;
  unsigned levels = cats_j2k__log2(smaller);
  if (levels > 5) levels = 5;
  cats_j2k_config q = {image->width, image->height, channels, 8, levels, 256, 0, 0};
  size_t samples = count * channels;
  uint16_t *pixels = (uint16_t*)malloc(samples * sizeof(*pixels));
  if (!pixels) return CATS_ERR_NOMEM;
  for (size_t i = 0; i < count; i++)
    for (unsigned j = 0; j < channels; j++) pixels[i * channels + j] = image->rgba[i * 4 + j];
  int rc = jp2 ? cats_j2k_encode_jp2(pixels, samples, &q, data, size, NULL) :
                 cats_j2k_encode(pixels, samples, &q, data, size, NULL);
  free(pixels);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

static inline int cats_jpeg2000_image_encode(const cats_image *image, const cats_options *options,
                                             uint8_t **data, size_t *size)
{
  return cats_j2k__image_encode(image, options, data, size, 1);
}

static inline int cats_j2k_image_encode(const cats_image *image, const cats_options *options,
                                        uint8_t **data, size_t *size)
{
  return cats_j2k__image_encode(image, options, data, size, 0);
}

#endif /* CATS_JPEG2000_H */
