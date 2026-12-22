/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * FFV1 v3 (RFC 9043), adaptive range coding, slice CRC, Matroska/AVI.
 * Normative default probability transitions: RFC 9043 Figure 24.
 * Original encoder, range decoder and containers. C99/C++11; libc only.
 *
 * Basic usage:
 *	#include "cats_ffv1.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_ffv1_encode_frame()
 *	//   cats_ffv1_encode_frame_adaptive()
 *	//   cats_ffv1_decode_frame()
 *	//   cats_ffv1_decode_mkv()
 *	//   cats_ffv1_decode_avi()
 *	//   cats_ffv1_decode_mkv_stream()
 */
#ifndef CATS_FFV1_H
#define CATS_FFV1_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <float.h>
#ifdef __cplusplus
extern "C" {
#endif
/* format: 400=gray, 410/411/420/422/440/444=planar Y,Cb,Cr, 4204/4224/4444=Y,Cb,Cr,A,
 * 24=packed RGB, 32=packed RGBA. All input values are right-aligned uint16_t.
 * Each frame is a keyframe, preserving every sample. */
typedef struct {
  unsigned width, height, depth, format, fps_num, fps_den;
} cats_ffv1_config;
typedef struct {
  size_t frames, slices, packet_bytes, bytes;
  unsigned slices_x, slices_y;
} cats_ffv1_stats;
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_ffv1__buf;
static inline void cats_ffv1__append(cats_ffv1__buf *b, const void *p, size_t n)
{
  if (b->bad || !n)return;
  if (n > SIZE_MAX - b->n) {
    b->bad = 1;
    return;
  }
  size_t need = b->n + n;
  if (need > b->cap) {
    size_t cap = b->cap ? b->cap : 256;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        cap = need;
        break;
      }
      cap *= 2;
    }
    uint8_t *q = (uint8_t*)realloc(b->p, cap);
    if (!q) {
      b->bad = 1;
      return;
    }
    b->p = q;
    b->cap = cap;
  }
  memcpy(b->p + b->n, p, n);
  b->n = need;
}
static inline void cats_ffv1__u8(cats_ffv1__buf*b, unsigned v)
{
  uint8_t x = (uint8_t)v;
  cats_ffv1__append(b, &x, 1);
}
static inline void cats_ffv1__be(cats_ffv1__buf*b, uint64_t v, unsigned n)
{
  uint8_t p[8];
  for (unsigned i = 0; i < n; i++)p[n - 1 - i] = (uint8_t)(v >> (8 * i));
  cats_ffv1__append(b, p, n);
}

static inline uint32_t cats_ffv1__crc(const uint8_t*p, size_t n)
{
  uint32_t c = 0;
  for (size_t i = 0; i < n; i++) {
    c ^= (uint32_t)p[i] << 24;
    for (unsigned j = 0; j < 8; j++)c = (c << 1) ^ ((c >> 31) ? UINT32_C(0x04c11db7) : 0);
  }
  return c;
}
static const uint8_t cats_ffv1__one[256] = {
  0, 0, 0, 0, 0, 0, 0, 0, 20, 21, 22, 23, 24, 25, 26, 27,
  28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 37, 38, 39, 40, 41, 42,
  43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 56, 57,
  58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73,
  74, 75, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88,
  89, 90, 91, 92, 93, 94, 94, 95, 96, 97, 98, 99, 100, 101, 102, 103,
  104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 114, 115, 116, 117, 118,
  119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 133,
  134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149,
  150, 151, 152, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164,
  165, 166, 167, 168, 169, 170, 171, 171, 172, 173, 174, 175, 176, 177, 178, 179,
  180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 190, 191, 192, 194, 194,
  195, 196, 197, 198, 199, 200, 201, 202, 202, 204, 205, 206, 207, 208, 209, 209,
  210, 211, 212, 213, 215, 215, 216, 217, 218, 219, 220, 220, 222, 223, 224, 225,
  226, 227, 227, 229, 229, 230, 231, 232, 234, 234, 235, 236, 237, 238, 239, 240,
  241, 242, 243, 244, 245, 246, 247, 248, 248, 0, 0, 0, 0, 0, 0, 0
};
/* Byte-normalized interval. Delay ambiguous output bytes until a carry
 * can be determined; then commit the whole pending prefix. */
typedef struct {
  cats_ffv1__buf *b;
  uint32_t lo, range;
  int lead;
  size_t pending;
} cats_ffv1__rc;
static inline void cats_ffv1__rcinit(cats_ffv1__rc*r, cats_ffv1__buf*b)
{
  r->b = b;
  r->lo = 0;
  r->range = 0xff00;
  r->lead = -1;
  r->pending = 0;
}
static inline void cats_ffv1__shift(cats_ffv1__rc*r)
{
  if (r->lo <= 0xff00 || r->lo >= 0x10000) {
    unsigned carry = r->lo >= 0x10000;
    if (r->lead >= 0)cats_ffv1__u8(r->b, (unsigned)r->lead + carry);
    while (r->pending) {
      cats_ffv1__u8(r->b, carry ? 0 : 255);
      r->pending--;
    }
    r->lead = (int)((r->lo >> 8) & 255);
  } else r->pending++;
  r->lo = (r->lo & 255) << 8;
  r->range <<= 8;
}
static inline void cats_ffv1__bit(cats_ffv1__rc*r, uint8_t*s, unsigned bit)
{
  uint32_t hi = (r->range * (*s)) >> 8;
  if (bit) {
    r->lo += r->range - hi;
    r->range = hi;
    *s = cats_ffv1__one[*s];
  } else {
    r->range -= hi;
    *s = (uint8_t)(256 - cats_ffv1__one[256 - *s]);
  }
  if (r->range < 256)cats_ffv1__shift(r);
}
static inline void cats_ffv1__sym(cats_ffv1__rc*r, uint8_t*s, int value, int sign)
{
  unsigned a = (unsigned)(value < 0 ? -value : value), e = 0, t = a;
  cats_ffv1__bit(r, s, a == 0);
  if (!a)return;
  while (t >>= 1)e++;
  for (unsigned i = 0; i < e; i++)cats_ffv1__bit(r, s + 1 + (i < 9 ? i : 9), 1);
  cats_ffv1__bit(r, s + 1 + (e < 9 ? e : 9), 0);
  for (unsigned i = e; i > 0; i--) {
    unsigned j = i - 1;
    cats_ffv1__bit(r, s + 22 + (j < 9 ? j : 9), (a >> j) & 1);
  }
  if (sign)cats_ffv1__bit(r, s + 11 + (e < 10 ? e : 10), value < 0);
}
static inline void cats_ffv1__end(cats_ffv1__rc*r, int sentinel)
{
  if (sentinel) {
    uint8_t p = 129;
    cats_ffv1__bit(r, &p, 0);
  }
  /* Select a final representable prefix inside the interval. */
  r->lo += 255;
  r->range = 255;
  cats_ffv1__shift(r);
  r->range = 255;
  cats_ffv1__shift(r);
}
/* Three 7-level gradient tables (172 contexts), two disabled tables. */
static inline void cats_ffv1__tables(cats_ffv1__rc*r, unsigned model)
{
  for (unsigned j = 0; j < 5; j++) {
    uint8_t s[32];
    memset(s, 128, 32);
    if (j < 3) {
      cats_ffv1__sym(r, s, 0, 0);
      cats_ffv1__sym(r, s, 1, 0);
      cats_ffv1__sym(r, s, 3, 0);
      cats_ffv1__sym(r, s, 120, 0);
    } else if (model) {
      cats_ffv1__sym(r, s, 0, 0);
      cats_ffv1__sym(r, s, 1, 0);
      cats_ffv1__sym(r, s, 124, 0);
    } else cats_ffv1__sym(r, s, 127, 0);
  }
}
static inline int cats_ffv1__q(int d)
{
  unsigned v = (unsigned)d & 255;
  int a = v >= 128 ? 256 - (int)v : (int)v;
  int k = a == 0 ? 0 : a < 3 ? 1 : a < 7 ? 2 : 3;
  return v >= 128 ? -k : k;
}
static inline int cats_ffv1__signed16(int a)
{
  return a >= 32768 ? a - 65536 : a;
}
static inline int cats_ffv1__pred(int l, int t, int tl)
{
  int a = l < t ? l : t, b = l > t ? l : t, p = l + t - tl;
  return p < a ? a : p > b ? b : p;
}
static inline int cats_ffv1__alpha(const cats_ffv1_config*c)
{
  return c->format == 32 || c->format == 4204 || c->format == 4224 || c->format == 4444;
}
static inline unsigned cats_ffv1__hs(const cats_ffv1_config*c)
{
  return c->format == 410 || c->format == 411 ? 2u : (unsigned)(c->format == 420 || c->format == 422 || c->format == 4204 || c->format == 4224);
}
static inline unsigned cats_ffv1__vs(const cats_ffv1_config*c)
{
  return c->format == 410 ? 2u : (unsigned)(c->format == 420 || c->format == 4204 || c->format == 440);
}
static inline int cats_ffv1__rgb(const cats_ffv1_config*c)
{
  return c->format == 24 || c->format == 32;
}
static inline size_t cats_ffv1_frame_samples(const cats_ffv1_config*c)
{
  if (!c || !c->width || !c->height || c->width > 8192 || c->height > 8192)return 0;
  if (c->depth != 8 && c->depth != 9 && c->depth != 10 && c->depth != 12 && c->depth != 14 && c->depth != 16)return 0;
  size_t y = (size_t)c->width * c->height;
  if (cats_ffv1__rgb(c)) {
    if (c->format == 32 && c->depth == 9)return 0;
    return y * (c->format == 32 ? 4 : 3);
  }
  if (c->format == 400)return y;
  if (c->format == 410 || c->format == 411) {
    if (c->depth != 8)return 0;
  } else if (c->format == 440) {
    if (c->depth != 8 && c->depth != 10 && c->depth != 12)return 0;
  } else if (c->format != 420 && c->format != 422 && c->format != 444 && !cats_ffv1__alpha(c))return 0;
  if (cats_ffv1__alpha(c) && (c->depth == 14 || (c->format == 4204 && c->depth == 12)))return 0;
  return y * (cats_ffv1__alpha(c) ? 2 : 1) +2 * ((c->width + ((1u << cats_ffv1__hs(c))-1))>>cats_ffv1__hs(c))*((c->height+((1u<<cats_ffv1__vs(c)) - 1)) >> cats_ffv1__vs(c));
}
static inline int cats_ffv1__axis(unsigned dim, unsigned shift, unsigned count)
{
  if (count > dim)return 0;
  for (unsigned i = 1; i < count; i++)if (((dim * i / count) & ((1u << shift) -1)))return 0;
  return 1;
}
static inline int cats_ffv1__grid(const cats_ffv1_config*c, unsigned*nx, unsigned*ny)
{
  if ((size_t)c->width * c->height <= 101376) {
    *nx = *ny = 1;
    return 0;
  }
  unsigned best = 0, score = 0xffffffffu;
  for (unsigned y = 1; y <= 8; y++)for (unsigned x = 1; x <= 8; x++)if (x * y>=4&&cats_ffv1__axis(c->width, cats_ffv1__hs(c), x) && cats_ffv1__axis(c->height, cats_ffv1__vs(c), y)) {
        unsigned a = c->width / x, b = c->height / y;
        if ((size_t)(a + 1) * (b + 1) > 2000000u)continue;
        unsigned s = x * y * 100000u+(a > b ? a - b : b - a);
        if (s < score) {
          score = s;
          best = x * y;
          *nx = x;
          *ny = y;
        }
      }
  return best ? 0 : -1;
}
static inline void cats_ffv1__conf(cats_ffv1__buf*b, const cats_ffv1_config*c, unsigned nx, unsigned ny, unsigned adaptive)
{
  cats_ffv1__rc r;
  uint8_t s[32];
  memset(s, 128, 32);
  cats_ffv1__rcinit(&r, b);
  cats_ffv1__sym(&r, s, 3, 0);
  cats_ffv1__sym(&r, s, 4, 0);
  cats_ffv1__sym(&r, s, (adaptive & 2) ? 0 : 1, 0);
  cats_ffv1__sym(&r, s, cats_ffv1__rgb(c), 0);
  cats_ffv1__sym(&r, s, (int)c->depth, 0);
  cats_ffv1__bit(&r, s, c->format != 400);
  cats_ffv1__sym(&r, s, (int)cats_ffv1__hs(c), 0);
  cats_ffv1__sym(&r, s, (int)cats_ffv1__vs(c), 0);
  cats_ffv1__bit(&r, s, cats_ffv1__alpha(c));
  cats_ffv1__sym(&r, s, (int)nx - 1, 0);
  cats_ffv1__sym(&r, s, (int)ny - 1, 0);
  cats_ffv1__sym(&r, s, (adaptive & 1) ? 2 : 1, 0);
  cats_ffv1__tables(&r, 0);
  if (adaptive & 1)cats_ffv1__tables(&r, 1);
  cats_ffv1__bit(&r, s, 0);
  if (adaptive & 1)cats_ffv1__bit(&r, s, 0);
  cats_ffv1__sym(&r, s, 1, 0);
  cats_ffv1__sym(&r, s, (adaptive & 4) ? 0 : 1, 0);
  cats_ffv1__end(&r, 0);
  if (!b->bad)cats_ffv1__be(b, cats_ffv1__crc(b->p, b->n), 4);
}
/* Predict a line from the original (hence exactly reconstructed) plane.
 * Two chroma components share entropy state. Slice edges use RFC borders. */
static inline int cats_ffv1__get(const void*p, size_t i, int wide)
{
  return wide ? (int)((const uint32_t*)p)[i] : (int)((const uint16_t*)p)[i];
}
static inline void cats_ffv1__line(cats_ffv1__rc*r, uint8_t (*ctx)[32], const void*p, size_t stride, unsigned w, unsigned y, unsigned bits, int signed16, int wide, unsigned model)
{
  size_t base = (size_t)y * stride;
  for (unsigned x = 0; x < w; x++) {
    int l = x ? cats_ffv1__get(p, base + x - 1, wide) : y ? cats_ffv1__get(p, base - stride, wide) : 0;
    int t = y ? cats_ffv1__get(p, base - stride + x, wide) : 0;
    int tl = x ? (y ? cats_ffv1__get(p, base - stride + x - 1, wide) : 0) : y > 1 ? cats_ffv1__get(p, base - 2 * stride, wide) : 0;
    int tr = y ? cats_ffv1__get(p, base - stride + (x + 1 < w ? x + 1 : x), wide) : 0;
    int k = cats_ffv1__q(l - tl) +7 * cats_ffv1__q(tl - t) +49 * cats_ffv1__q(t - tr);
    if (model) {
      int ll = x > 1 ? cats_ffv1__get(p, base + x - 2, wide) : x && y ? cats_ffv1__get(p, base - stride, wide) : 0;
      int tt = y > 1 ? cats_ffv1__get(p, base - 2 * stride + x, wide) : 0;
      unsigned a = (unsigned)(ll - l) & 255, b = (unsigned)(tt - t) & 255;
      unsigned av = a >= 128 ? 256 - a : a, bv = b >= 128 ? 256 - b : b;
      int qa = av == 0 ? 0 : av < 3 ? 1 : 2, qb = bv == 0 ? 0 : bv < 3 ? 1 : 2;
      k += 343 * (a >= 128 ? -qa : qa) +1715 * (b >= 128 ? -qb : qb);
    }
    int pred = signed16 ? cats_ffv1__pred(cats_ffv1__signed16(l), cats_ffv1__signed16(t), cats_ffv1__signed16(tl)) : cats_ffv1__pred(l, t, tl);
    int d = cats_ffv1__get(p, base + x, wide) - pred;
    if (k < 0) {
      k = -k;
      d = -d;
    }
    unsigned m = 1u << bits, v = (unsigned)d & (m - 1);
    d = v >= m / 2 ? (int)v - (int)m : (int)v;
    cats_ffv1__sym(r, ctx[k], d, 1);
  }
}
/* v1408: RFC 9043 section 3.8.2. Coder 0 uses adaptive signed
 * Golomb-Rice symbols, bounded escape codes, and context-zero run lengths.
 * The bit reader never reads past the slice payload. */
typedef struct {
  int count, drift, bias, error;
} cats_ffv1__vlc;
typedef struct {
  cats_ffv1__buf *b;
  unsigned byte, used;
} cats_ffv1__bw;
typedef struct {
  const uint8_t *p;
  size_t n, pos;
  unsigned bit;
  int bad;
} cats_ffv1__br;
static const uint8_t cats_ffv1__runlog[41] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24};
static inline void cats_ffv1__wb(cats_ffv1__bw *w, unsigned v, unsigned n)
{
  while (n) {
    w->byte = (w->byte << 1)|((v>>--n) & 1u);
    if (++w->used == 8) {
      cats_ffv1__u8(w->b, w->byte);
      w->byte = w->used = 0;
    }
  }
}
static inline void cats_ffv1__wbend(cats_ffv1__bw*w)
{
  if (w->used)cats_ffv1__wb(w, 0, 8 - w->used);
}
static inline unsigned cats_ffv1__rb(cats_ffv1__br*r, unsigned n)
{
  unsigned v = 0;
  while (n--) {
    if (r->pos >= r->n) {
      r->bad = 1;
      return 0;
    }
    v = (v << 1)|((r->p[r->pos]>>(7 - r->bit)) & 1u);
    if (++r->bit == 8) {
      r->bit = 0;
      r->pos++;
    }
  }
  return v;
}
static inline int cats_ffv1__fold(int x, unsigned bits)
{
  unsigned m = 1u << bits, v = (unsigned)x & (m - 1);
  return v >= m / 2 ? (int)v - (int)m : (int)v;
}
static inline void cats_ffv1__vlcinit(cats_ffv1__vlc*v, size_t n)
{
  for (size_t i = 0; i < n; i++) {
    v[i].count = 1;
    v[i].error = 4;
    v[i].bias = v[i].drift = 0;
  }
}
static inline unsigned cats_ffv1__ricek(const cats_ffv1__vlc*v)
{
  unsigned k = 0;
  int n = v->count;
  while (n < v->error) {
    n *= 2;
    k++;
  }
  return k;
}
static inline void cats_ffv1__vlcupdate(cats_ffv1__vlc*v, int d)
{
  v->error += d < 0 ? -d : d;
  v->drift += d;
  if (v->count == 128) {
    v->count /= 2;
    v->error /= 2;
    v->drift = v->drift >= 0 ? v->drift / 2 : -((-v->drift + 1) / 2);
  }
  ++v->count;
  if (v->drift <= -v->count) {
    if (v->bias > -128)--v->bias;
    v->drift += v->count;
    if (v->drift < 1 - v->count)v->drift = 1 - v->count;
  } else if (v->drift > 0) {
    if (v->bias < 127)++v->bias;
    v->drift -= v->count;
    if (v->drift > 0)v->drift = 0;
  }
}
static inline void cats_ffv1__riceput(cats_ffv1__bw*w, cats_ffv1__vlc*v, int diff, unsigned bits)
{
  int d = cats_ffv1__fold(diff - v->bias, bits), a = 2 * v->drift < -v->count ? -1 - d : d;
  unsigned u = (unsigned)(a < 0 ? -2 * a - 1 : 2 * a), k = cats_ffv1__ricek(v), q = u >> k;
  if (q < 12) {
    cats_ffv1__wb(w, 0, q);
    cats_ffv1__wb(w, 1, 1);
    cats_ffv1__wb(w, u, k);
  } else {
    cats_ffv1__wb(w, 0, 12);
    cats_ffv1__wb(w, u - 11, bits);
  }
  cats_ffv1__vlcupdate(v, d);
}
static inline int cats_ffv1__riceget(cats_ffv1__br*r, cats_ffv1__vlc*v, unsigned bits)
{
  unsigned k = cats_ffv1__ricek(v), q = 0;
  while (q < 12 && !cats_ffv1__rb(r, 1)) {
    if (r->bad)return 0;
    q++;
  }
  unsigned u = q == 12 ? cats_ffv1__rb(r, bits) +11 : (q << k) | cats_ffv1__rb(r, k);
  if (u >= (1u << bits)||(q==12&&(u>>k) < 12)) {
    r->bad = 1;
    return 0;
  }
  int a = (u & 1) ? -1 - (int)(u >> 1) : (int)(u >> 1), d = 2 * v->drift < -v->count ? -1 - a : a, ret = cats_ffv1__fold(d + v->bias, bits);
  cats_ffv1__vlcupdate(v, d);
  return ret;
}
/* Encoder uses exactly the same borders, prediction and table assignments
 * as range coding. A run is accumulated until the first nonzero residual. */
static inline void cats_ffv1__riceline(cats_ffv1__bw*b, cats_ffv1__vlc*ctx, const void*p, size_t stride, unsigned w, unsigned y, unsigned bits, int wide, unsigned model, unsigned*index)
{
  size_t base = (size_t)y * stride;
  unsigned run = 0;
  int inrun = 0;
  for (unsigned x = 0; x < w; x++) {
    int l = x ? cats_ffv1__get(p, base + x - 1, wide) : y ? cats_ffv1__get(p, base - stride, wide) : 0, t = y ? cats_ffv1__get(p, base - stride + x, wide) : 0;
    int tl = x ? (y ? cats_ffv1__get(p, base - stride + x - 1, wide) : 0) : y > 1 ? cats_ffv1__get(p, base - 2 * stride, wide) : 0, tr = y ? cats_ffv1__get(p, base - stride + (x + 1 < w ? x + 1 : x), wide) : 0;
    int k = cats_ffv1__q(l - tl) +7 * cats_ffv1__q(tl - t) +49 * cats_ffv1__q(t - tr);
    if (model) {
      int ll = x > 1 ? cats_ffv1__get(p, base + x - 2, wide) : x && y ? cats_ffv1__get(p, base - stride, wide) : 0, tt = y > 1 ? cats_ffv1__get(p, base - 2 * stride + x, wide) : 0;
      unsigned a = (unsigned)(ll - l) & 255, bv = (unsigned)(tt - t) & 255, av = a >= 128 ? 256 - a : a, bb = bv >= 128 ? 256 - bv : bv;
      int qa = av == 0 ? 0 : av < 3 ? 1 : 2, qb = bb == 0 ? 0 : bb < 3 ? 1 : 2;
      k += 343 * (a >= 128 ? -qa : qa) +1715 * (bv >= 128 ? -qb : qb);
    }
    int diff = cats_ffv1__get(p, base + x, wide) - cats_ffv1__pred(l, t, tl);
    if (k < 0) {
      k = -k;
      diff = -diff;
    }
    diff = cats_ffv1__fold(diff, bits);
    if (!k)inrun = 1;
    if (inrun && !diff) {
      ++run;
      continue;
    }
    if (inrun) {
      while (run >= (1u << cats_ffv1__runlog[*index])) {
        run -= 1u << cats_ffv1__runlog[*index];
        cats_ffv1__wb(b, 1, 1);
        if (*index < 40)++*index;
      }
      cats_ffv1__wb(b, run, 1 + cats_ffv1__runlog[*index]);
      if (*index)--*index;
      run = 0;
      inrun = 0;
      if (diff > 0)--diff;
    }
    cats_ffv1__riceput(b, ctx + k, diff, bits);
  }
  if (inrun) {
    while (run >= (1u << cats_ffv1__runlog[*index])) {
      run -= 1u << cats_ffv1__runlog[*index];
      cats_ffv1__wb(b, 1, 1);
      if (*index < 40)++*index;
    }
    if (run)cats_ffv1__wb(b, 1, 1);
  }
}
static inline int cats_ffv1__slice(cats_ffv1__buf*b, const cats_ffv1_config*c, const uint16_t*p, unsigned nx, unsigned ny, unsigned sx, unsigned sy, unsigned model, unsigned rice, void **persist, unsigned keyframe)
{
  size_t start = b->n;
  cats_ffv1__rc r;
  uint8_t s[32], small[3 * 172][32];
  unsigned count = model ? 4288 : 172;
  uint8_t (*ctx)[32] = small;
  cats_ffv1__vlc *vlc = NULL;
  if (persist) {
    if (!*persist) {
      *persist = malloc((size_t)3 * count * (rice ? sizeof(cats_ffv1__vlc) : 32));
      if (!*persist)return -1;
      keyframe = 1;
    }
    if (rice)vlc = (cats_ffv1__vlc *) * persist;
    else ctx = (uint8_t (*)[32]) * persist;
  } else if (rice) {
    vlc = (cats_ffv1__vlc*)malloc((size_t)3 * count * sizeof(*vlc));
    if (!vlc)return -1;
  } else if (model) {
    ctx = (uint8_t (*)[32])malloc((size_t)3 * count * 32);
    if (!ctx)return -1;
  }
  cats_ffv1__bw bw = {b, 0, 0};
  unsigned run_index = 0;
  if (!persist || keyframe) {
    if (rice)cats_ffv1__vlcinit(vlc, (size_t)3 * count);
    else memset(ctx, 128, (size_t)3 * count * 32);
  }
  memset(s, 128, 32);
  cats_ffv1__rcinit(&r, b);
  if (!sx && !sy) {
    uint8_t k = 128;
    cats_ffv1__bit(&r, &k, keyframe);
  }
  cats_ffv1__sym(&r, s, (int)sx, 0);
  cats_ffv1__sym(&r, s, (int)sy, 0);
  cats_ffv1__sym(&r, s, 0, 0);
  cats_ffv1__sym(&r, s, 0, 0);
  cats_ffv1__sym(&r, s, (int)model, 0);
  cats_ffv1__sym(&r, s, (int)model, 0);
  if (cats_ffv1__alpha(c))cats_ffv1__sym(&r, s, (int)model, 0);
  cats_ffv1__sym(&r, s, 3, 0);
  cats_ffv1__sym(&r, s, 1, 0);
  cats_ffv1__sym(&r, s, 1, 0);
  if (rice)cats_ffv1__end(&r, 1);
  unsigned x = c->width * sx / nx, y = c->height * sy / ny, w = c->width * (sx + 1) / nx - x, h = c->height * (sy + 1) / ny - y;
  if (cats_ffv1__rgb(c)) {
    unsigned ch = c->format == 32 ? 4 : 3;
    size_t area = (size_t)w * h;
    if (area > SIZE_MAX / (ch * sizeof(uint32_t))) {
      if (!persist) {
        if (model && !rice)free(ctx);
        free(vlc);
      }
      return -1;
    }
    uint32_t *tmp = (uint32_t*)malloc(area * ch * sizeof(uint32_t));
    if (!tmp) {
      if (!persist) {
        if (model && !rice)free(ctx);
        free(vlc);
      }
      return -1;
    }
    for (unsigned j = 0; j < h; j++)for (unsigned i = 0; i < w; i++) {
        const uint16_t*v = p + ((size_t)(y + j) * c->width + x + i) * ch;
        size_t pos = (size_t)j * w + i;
        unsigned center = (c->depth > 8 && c->depth < 16 && ch == 3) ? 2 : 1, other = 3 - center;
        int m = (int)(1u << c->depth);
        tmp[pos] = (v[0] + 2u * v[center] + v[other]) / 4;
        tmp[area + pos] = (uint32_t)(m + (int)v[other] - (int)v[center]);
        tmp[2 * area + pos] = (uint32_t)(m + (int)v[0] - (int)v[center]);
        if (ch == 4)tmp[3 * area + pos] = v[3];
      }
    for (unsigned j = 0; j < h; j++)for (unsigned i = 0; i < ch; i++) {
        unsigned id = i == 0 ? 0 : i == 3 ? 2 : 1;
        if (rice)cats_ffv1__riceline(&bw, vlc + id * count, tmp + area * i, w, w, j, c->depth + 1, 1, model, &run_index);
        else cats_ffv1__line(&r, ctx + id * count, tmp + area * i, w, w, j, c->depth + 1, 0, 1, model);
      }
    free(tmp);
  } else {
    const uint16_t *v = p + (size_t)y * c->width + x;
    for (unsigned j = 0; j < h; j++) {
      if (rice)cats_ffv1__riceline(&bw, vlc, v, c->width, w, j, c->depth, 0, model, &run_index);
      else cats_ffv1__line(&r, ctx, v, c->width, w, j, c->depth, c->depth == 16, 0, model);
    }
    if (c->format != 400) {
      unsigned hs = cats_ffv1__hs(c), vs = cats_ffv1__vs(c), cw = (c->width + ((1u << hs)-1))>>hs, ch=(c->height+((1u<<vs)-1))>>vs, sw=(w+((1u<<hs) -1)) >> hs, sh = (h + ((1u << vs) -1)) >> vs;
      size_t area = (size_t)c->width * c->height, ca = (size_t)cw * ch;
      for (unsigned i = 0; i < 2; i++) {
        v = p + area + i * ca + (size_t)(y >> vs) * cw + (x >> hs);
        run_index = 0;
        for (unsigned j = 0; j < sh; j++) {
          if (rice)cats_ffv1__riceline(&bw, vlc + count, v, cw, sw, j, c->depth, 0, model, &run_index);
          else cats_ffv1__line(&r, ctx + count, v, cw, sw, j, c->depth, c->depth == 16, 0, model);
        }
      }
      if (cats_ffv1__alpha(c)) {
        v = p + area + 2 * ca + (size_t)y * c->width + x;
        run_index = 0;
        for (unsigned j = 0; j < h; j++) {
          if (rice)cats_ffv1__riceline(&bw, vlc + 2 * count, v, c->width, w, j, c->depth, 0, model, &run_index);
          else cats_ffv1__line(&r, ctx + 2 * count, v, c->width, w, j, c->depth, c->depth == 16, 0, model);
        }
      }
    }
  }
  if (!persist) {
    if (model && !rice)free(ctx);
    free(vlc);
  }
  if (rice)cats_ffv1__wbend(&bw);
  else cats_ffv1__end(&r, 1);
  if (b->bad || b->n - start > 0xffffffu)return -1;
  cats_ffv1__be(b, b->n - start, 3);
  cats_ffv1__u8(b, 0);
  if (!b->bad)cats_ffv1__be(b, cats_ffv1__crc(b->p + start, b->n - start), 4);
  return b->bad ? -1 : 0;
}
/* Exact bitstream-size selection per slice. The candidate with more contexts
 * is not forced on noisy data. Both quantization sets are in the config. */
static inline int cats_ffv1__packet(cats_ffv1__buf*b, const cats_ffv1_config*c, const uint16_t*p, unsigned nx, unsigned ny, unsigned adaptive, size_t*selected)
{
  for (unsigned y = 0; y < ny; y++)for (unsigned x = 0; x < nx; x++) {
      if (!(adaptive & 1)) {
        if (cats_ffv1__slice(b, c, p, nx, ny, x, y, 0, adaptive & 2, NULL, 1))return -1;
      } else {
        cats_ffv1__buf a = {NULL, 0, 0, 0}, z = {NULL, 0, 0, 0};
        int ra = cats_ffv1__slice(&a, c, p, nx, ny, x, y, 0, adaptive & 2, NULL, 1), rz = cats_ffv1__slice(&z, c, p, nx, ny, x, y, 1, adaptive & 2, NULL, 1);
        if (ra && rz) {
          free(a.p);
          free(z.p);
          return -1;
        }
        if (!rz && (ra || z.n < a.n)) {
          cats_ffv1__append(b, z.p, z.n);
          if (selected)(*selected)++;
        } else cats_ffv1__append(b, a.p, a.n);
        free(a.p);
        free(z.p);
        if (b->bad)return -1;
      }
    }
  return 0;
}
/* GOP coding changes only entropy state; all pixels are still intra predicted.
 * The fixed quantization set per slice avoids ambiguity on state reuse. */
static inline void cats_ffv1__encstate_free(void **state, unsigned n)
{
  for (unsigned i = 0; i < n; i++)free(state[i]);
}
static inline int cats_ffv1__gop_packet(cats_ffv1__buf*b, const cats_ffv1_config*c, const uint16_t*p, unsigned nx, unsigned ny, unsigned mode, void **state, unsigned key)
{
  for (unsigned y = 0; y < ny; y++)for (unsigned x = 0; x < nx; x++)if (cats_ffv1__slice(b, c, p, nx, ny, x, y, mode & 1, mode & 2, state + y * nx + x, key))return -1;
  return 0;
}
/* Direct packet + configuration API, output ownership transferred on success. */
static inline int cats_ffv1__encode_frame(const uint16_t *p, size_t samples, const cats_ffv1_config*c, uint8_t **packet, size_t *packet_size, uint8_t **config, size_t *config_size, unsigned adaptive, size_t *selected)
{
  size_t fs = cats_ffv1_frame_samples(c);
  unsigned nx = 0, ny = 0;
  cats_ffv1__buf b = {NULL, 0, 0, 0}, a = {NULL, 0, 0, 0};
  if (!fs || ((adaptive & 2) && c->depth != 8) || !p || samples != fs || !packet || !packet_size || !config || !config_size || packet == config || packet_size == config_size || cats_ffv1__grid(c, &nx, &ny))return -1;
  for (size_t i = 0; i < fs; i++)if (p[i] >= (1u << c->depth))return -1;
  size_t chosen = 0;
  cats_ffv1__conf(&a, c, nx, ny, adaptive);
  if (a.bad || cats_ffv1__packet(&b, c, p, nx, ny, adaptive, &chosen)) {
    free(a.p);
    free(b.p);
    return -1;
  }
  *packet = b.p;
  *packet_size = b.n;
  *config = a.p;
  *config_size = a.n;
  if (selected) * selected = chosen;
  return 0;
}
static inline int cats_ffv1_encode_frame(const uint16_t*p, size_t samples, const cats_ffv1_config*c, uint8_t**pkt, size_t*pn, uint8_t**cfg, size_t*cn)
{
  return cats_ffv1__encode_frame(p, samples, c, pkt, pn, cfg, cn, 0, NULL);
}
static inline int cats_ffv1_encode_frame_adaptive(const uint16_t*p, size_t samples, const cats_ffv1_config*c, uint8_t**pkt, size_t*pn, uint8_t**cfg, size_t*cn, size_t*selected)
{
  return cats_ffv1__encode_frame(p, samples, c, pkt, pn, cfg, cn, 1, selected);
}
/* v1407: bounded RFC 9043 v3 range decoder. No container or encoder-side
 * reconstruction is needed. Supports keyframes with default/custom state
 * transitions, arbitrary coded quantization sets, and slice CRC (or ec=0).
 * Output uses the existing encoder's planar/packed uint16 layout. */
typedef struct {
  const uint8_t *p,*one;
  size_t n, pos;
  uint32_t low, range;
  int bad;
} cats_ffv1__rd;
static inline void cats_ffv1__rdinit(cats_ffv1__rd*r, const uint8_t*p, size_t n, const uint8_t*one)
{
  r->p = p;
  r->n = n;
  r->pos = 2;
  r->one = one;
  r->range = 0xff00;
  r->low = n >= 2 ? ((uint32_t)p[0] << 8) | p[1] : 0;
  r->bad = n < 2 || r->low >= r->range;
}
static inline unsigned cats_ffv1__rbit(cats_ffv1__rd*r, uint8_t*s)
{
  if (r->bad || !*s) {
    r->bad = 1;
    return 0;
  }
  unsigned hi = (r->range * (*s)) >> 8;
  if (!hi || hi >= r->range) {
    r->bad = 1;
    return 0;
  }
  r->range -= hi;
  unsigned bit = r->low >= r->range;
  if (bit) {
    r->low -= r->range;
    r->range = hi;
    *s = r->one[*s];
  } else {
    *s = (uint8_t)(256 - r->one[256 - *s]);
  }
  if (r->range < 256) {
    r->range <<= 8;
    r->low <<= 8;
    if (r->pos < r->n)r->low += r->p[r->pos];
    else if (r->pos - r->n >= 2) {
      r->bad = 1;
      return 0;
    }
    r->pos++;
  }
  if (r->low >= r->range)r->bad = 1;
  return bit;
}
static inline int cats_ffv1__rsym(cats_ffv1__rd*r, uint8_t*s, int sign)
{
  if (cats_ffv1__rbit(r, s))return 0;
  unsigned e = 0, v = 1;
  while (cats_ffv1__rbit(r, s + 1 + (e < 9 ? e : 9))) {
    if (++e > 24) {
      r->bad = 1;
      return 0;
    }
  }
  for (unsigned i = e; i; i--) {
    unsigned j = i - 1;
    v = (v << 1) | cats_ffv1__rbit(r, s + 22 + (j < 9 ? j : 9));
  }
  return sign && cats_ffv1__rbit(r, s + 11 + (e < 10 ? e : 10)) ? -(int)v : (int)v;
}
typedef struct {
  int q[5][256];
  unsigned count;
  uint8_t *initial;
} cats_ffv1__qset;
typedef struct {
  uint8_t one[256];
  unsigned nx, ny, sets, ec, coder;
  cats_ffv1__qset q[8];
} cats_ffv1__dc;
static inline void cats_ffv1__dcfree(cats_ffv1__dc*d)
{
  for (unsigned i = 0; i < 8; i++)free(d->q[i].initial);
}
static inline int cats_ffv1__dconf(cats_ffv1__dc*d, const cats_ffv1_config*c, const uint8_t*p, size_t n)
{
  if (n < 6 || n > 16u * 1024u * 1024u || cats_ffv1__crc(p, n))return -1;
  cats_ffv1__rd r;
  uint8_t s[32];
  memset(s, 128, 32);
  cats_ffv1__rdinit(&r, p, n - 4, cats_ffv1__one);
  if (cats_ffv1__rsym(&r, s, 0) != 3 || cats_ffv1__rsym(&r, s, 0) < 4)return -1;
  int coder = cats_ffv1__rsym(&r, s, 0);
  if (coder < 0 || coder > 2 || (!coder && c->depth != 8))return -1;
  d->coder = (unsigned)coder;
  memcpy(d->one, cats_ffv1__one, 256);
  if (coder == 2)for (unsigned i = 1; i < 256; i++) {
      int v = (int)cats_ffv1__one[i] + cats_ffv1__rsym(&r, s, 1);
      if (v < 0 || v > 255)return -1;
      d->one[i] = (uint8_t)v;
    }
  int rgb = cats_ffv1__rsym(&r, s, 0), depth = cats_ffv1__rsym(&r, s, 0);
  if (!depth)depth = 8;
  if (rgb != cats_ffv1__rgb(c) || depth != (int)c->depth || cats_ffv1__rbit(&r, s) != (unsigned)(c->format != 400))return -1;
  if (cats_ffv1__rsym(&r, s, 0) != (int)cats_ffv1__hs(c) || cats_ffv1__rsym(&r, s, 0) != (int)cats_ffv1__vs(c) || cats_ffv1__rbit(&r, s) != (unsigned)cats_ffv1__alpha(c))return -1;
  d->nx = (unsigned)cats_ffv1__rsym(&r, s, 0) +1;
  d->ny = (unsigned)cats_ffv1__rsym(&r, s, 0) +1;
  d->sets = (unsigned)cats_ffv1__rsym(&r, s, 0);
  if (r.bad || d->nx > 64 || d->ny > 64 || d->nx * d->ny > 1024 || d->nx > c->width || d->ny > c->height || !d->sets || d->sets > 8)return -1;
  for (unsigned i = 0; i < d->sets; i++) {
    unsigned scale = 1;
    for (unsigned j = 0; j < 5; j++) {
      uint8_t qstate[32];
      memset(qstate, 128, 32);
      unsigned k = 0, v = 0;
      while (k < 128) {
        unsigned len = (unsigned)cats_ffv1__rsym(&r, qstate, 0) +1;
        if (r.bad || len > 128 - k || scale * v > 32767)return -1;
        for (unsigned z = 0; z < len; z++) {
          d->q[i].q[j][k++] = (int)(scale * v);
        }
        v++;
      }
      for (unsigned z = 1; z < 128; z++) {
        d->q[i].q[j][256 - z] = -d->q[i].q[j][z];
      }
      d->q[i].q[j][128] = -d->q[i].q[j][127];
      if (scale > 65535u / (2 * v - 1))return -1;
      scale *= 2 * v - 1;
    }
    d->q[i].count = (scale + 1) / 2;
  }
  /* Initial probability state coding is deliberately not accepted yet. */
  for (unsigned i = 0; i < d->sets; i++)if (cats_ffv1__rbit(&r, s))return -1;
  d->ec = (unsigned)cats_ffv1__rsym(&r, s, 0);
  unsigned intra = (unsigned)cats_ffv1__rsym(&r, s, 0);
  return r.bad || d->ec > 1 || intra > 1 ? -1 : 0;
}
static inline int cats_ffv1__dline(cats_ffv1__rd*r, const cats_ffv1__qset*q, uint8_t*states, uint32_t*p, unsigned w, unsigned y, unsigned bits, int signed16, cats_ffv1__br*br, cats_ffv1__vlc*vlc, unsigned*index)
{
  size_t base = (size_t)y * w;
  unsigned mask = (1u << bits) -1, run = 0, mode = 0;
  for (unsigned x = 0; x < w; x++) {
    int l = x ? (int)p[base + x - 1] : y ? (int)p[base - w] : 0;
    int t = y ? (int)p[base - w + x] : 0;
    int tl = x ? (y ? (int)p[base - w + x - 1] : 0) : y > 1 ? (int)p[base - 2 * w] : 0;
    int tr = y ? (int)p[base - w + (x + 1 < w ? x + 1 : x)] : 0;
    int ll = x > 1 ? (int)p[base + x - 2] : x && y ? (int)p[base - w] : 0;
    int tt = y > 1 ? (int)p[base - 2 * w + x] : 0;
    int k = q->q[0][(unsigned)(l - tl) & 255] + q->q[1][(unsigned)(tl - t) & 255] + q->q[2][(unsigned)(t - tr) & 255] + q->q[3][(unsigned)(ll - l) & 255] + q->q[4][(unsigned)(tt - t) & 255];
    unsigned a = (unsigned)(k < 0 ? -k : k);
    if (a >= q->count)return -1;
    int pred = signed16 ? cats_ffv1__pred(cats_ffv1__signed16(l), cats_ffv1__signed16(t), cats_ffv1__signed16(tl)) : cats_ffv1__pred(l, t, tl);
    int v = 0;
    if (br) {
      if (!a && !mode)mode = 1;
      if (mode == 1 && !run) {
        unsigned len = cats_ffv1__runlog[*index];
        if (cats_ffv1__rb(br, 1)) {
          run = 1u << len;
          if (run <= w - x && *index < 40)++*index;
        } else {
          run = cats_ffv1__rb(br, len);
          if (run >= w - x)return -1;
          if (*index)--*index;
          mode = 2;
        }
      }
      if (mode && run)--run;
      else {
        unsigned interrupted = mode == 2;
        mode = 0;
        v = cats_ffv1__riceget(br, vlc + a, bits);
        if (interrupted && v >= 0)++v;
      }
      if (br->bad)return -1;
    } else {
      v = cats_ffv1__rsym(r, states + (size_t)a * 32, 1);
      if (r->bad || v < -(int)(1u << (bits - 1)) || v > (int)(1u << (bits - 1)) - 1)return -1;
    }
    p[base + x] = (unsigned)(pred + (k < 0 ? -v : v))&mask;
  }
  return 0;
}
typedef struct {
  void *plane[3];
  unsigned qi[3], gx, gy;
} cats_ffv1__saved_slice;
typedef struct {
  cats_ffv1__saved_slice *slice;
  size_t used, limit;
  unsigned count, valid;
} cats_ffv1__saved;
static inline void cats_ffv1__saved_reset(cats_ffv1__saved*v)
{
  if (!v)return;
  for (unsigned i = 0; i < v->count; i++)for (unsigned j = 0; j < 3; j++) {
      free(v->slice[i].plane[j]);
      v->slice[i].plane[j] = NULL;
    }
  v->used = 0;
  v->valid = 0;
}
static inline int cats_ffv1__dslice(const cats_ffv1__dc*d, const cats_ffv1_config*c, const uint8_t*p, size_t n, int first, uint8_t*coverage, uint16_t*out, cats_ffv1__saved*saved, unsigned keyframe)
{
  cats_ffv1__rd r;
  uint8_t s[32], key = 128,*states[3] = {NULL, NULL, NULL};
  uint32_t *tmp = NULL;
  cats_ffv1__vlc *vlc[3] = {NULL, NULL, NULL};
  cats_ffv1__br br = {NULL, 0, 0, 0, 0};
  cats_ffv1__saved_slice *slot = NULL;
  unsigned run_index = 0;
  int result = -1;
  unsigned qi[3] = {0, 0, 0};
  memset(s, 128, 32);
  cats_ffv1__rdinit(&r, p, n, d->one);
  if (first && cats_ffv1__rbit(&r, &key) != keyframe)return -1;
  unsigned sx = (unsigned)cats_ffv1__rsym(&r, s, 0), sy = (unsigned)cats_ffv1__rsym(&r, s, 0), gx = (unsigned)cats_ffv1__rsym(&r, s, 0) +1, gy = (unsigned)cats_ffv1__rsym(&r, s, 0) +1;
  if (r.bad || sx >= d->nx || sy >= d->ny || gx > d->nx - sx || gy > d->ny - sy)return -1;
  for (unsigned j = sy; j < sy + gy; j++)for (unsigned i = sx; i < sx + gx; i++) {
      if (coverage[j * d->nx + i])return -1;
      coverage[j * d->nx + i] = 1;
    }
  unsigned alpha = (unsigned)cats_ffv1__alpha(c), rgb = (unsigned)cats_ffv1__rgb(c), chroma = c->format != 400, hs = cats_ffv1__hs(c), vs = cats_ffv1__vs(c);
  for (unsigned j = 0; j < 2 + alpha; j++) {
    qi[j] = (unsigned)cats_ffv1__rsym(&r, s, 0);
    if (qi[j] >= d->sets)return -1;
  }
  if (cats_ffv1__rsym(&r, s, 0) > 3)return -1;
  (void)cats_ffv1__rsym(&r, s, 0);
  (void)cats_ffv1__rsym(&r, s, 0);
  if (r.bad)return -1;
  if (!d->coder) {
    uint8_t stop = 129;
    (void)cats_ffv1__rbit(&r, &stop);
    if (r.bad || !r.pos || r.pos - 1 >= n)return -1;
    br.p = p + r.pos - 1;
    br.n = n - (r.pos - 1);
  }
  unsigned x = c->width * sx / d->nx, y = c->height * sy / d->ny, w = c->width * (sx + gx) / d->nx - x, h = c->height * (sy + gy) / d->ny - y;
  unsigned sw = (w + ((1u << hs)-1))>>hs, sh=(h+((1u<<vs)-1))>>vs, cw=(c->width+((1u<<hs) -1)) >> hs, ch = (c->height + ((1u << vs) -1)) >> vs;
  /* Reject unaligned internal chroma boundaries to avoid ambiguous coverage. */
  if ((x & ((1u << hs) -1)) || (y & ((1u << vs) -1)) || (x + w < c->width && ((x + w) & ((1u << hs) -1))) || (y + h < c->height && ((y + h) & ((1u << vs) -1))))return -1;
  size_t area = (size_t)w * h, ca = (size_t)sw * sh, full = (size_t)c->width * c->height, fullca = (size_t)cw * ch, total = area * (1 + alpha) + (chroma ? 2 * ca : 0);
  if (!w || !h || total > SIZE_MAX / sizeof(uint32_t))return -1;
  tmp = (uint32_t*)malloc(total * sizeof(uint32_t));
  if (!tmp)goto done;
  slot = saved ? saved->slice + sy * d->nx + sx : NULL;
  if (slot) {
    if (!keyframe && (slot->gx != gx || slot->gy != gy))goto done;
    slot->gx = gx;
    slot->gy = gy;
  }
  for (unsigned i = 0; i < 2 + alpha; i++) {
    size_t count = d->q[qi[i]].count, sz = count * (d->coder ? 32 : sizeof(cats_ffv1__vlc));
    void *mem = NULL;
    if (slot) {
      if (!keyframe) {
        if (!slot->plane[i] || slot->qi[i] != qi[i])goto done;
        mem = slot->plane[i];
      } else {
        if (sz > saved->limit - saved->used)goto done;
        mem = malloc(sz);
        if (!mem)goto done;
        slot->plane[i] = mem;
        slot->qi[i] = qi[i];
        saved->used += sz;
      }
    } else {
      mem = malloc(sz);
      if (!mem)goto done;
    }
    if (!d->coder) {
      vlc[i] = (cats_ffv1__vlc*)mem;
      if (!slot || keyframe)cats_ffv1__vlcinit(vlc[i], count);
    } else {
      states[i] = (uint8_t*)mem;
      if (!slot || keyframe)memset(states[i], 128, sz);
    }
  }
  if (rgb) {
    unsigned channels = 3 + alpha;
    for (unsigned j = 0; j < h; j++)for (unsigned i = 0; i < channels; i++) {
        unsigned id = i == 0 ? 0 : i == 3 ? 2 : 1;
        if (cats_ffv1__dline(&r, &d->q[qi[id]], states[id], tmp + area * i, w, j, c->depth + 1, 0, d->coder ? NULL : &br, vlc[id], &run_index))goto done;
      }
    int m = (int)(1u << c->depth);
    unsigned center = (c->depth > 8 && c->depth < 16 && !alpha) ? 2 : 1, other = 3 - center;
    for (unsigned j = 0; j < h; j++)for (unsigned i = 0; i < w; i++) {
        size_t a = (size_t)j * w + i;
        int b = (int)tmp[area + a] - m, rr = (int)tmp[2 * area + a] - m, sum = b + rr;
        int g = (int)tmp[a] - (sum >= 0 ? sum / 4 : -((-sum + 3) / 4));
        int red = g + rr, blue = g + b;
        if (red < 0 || red >= m || blue < 0||blue>=m||g<0 || g >= m || (alpha && tmp[3 * area + a] >= (unsigned)m))goto done;
        uint16_t*v = out + ((size_t)(y + j) * c->width + x + i) * channels;
        v[0] = (uint16_t)red;
        v[center] = (uint16_t)g;
        v[other] = (uint16_t)blue;
        if (alpha)v[3] = (uint16_t)tmp[3 * area + a];
      }
  } else {
    unsigned planes = 1 + 2 * chroma + alpha;
    for (unsigned i = 0; i < planes; i++) {
      unsigned uv = i == 1 || i == 2, id = i == 0 ? 0 : i == 3 ? 2 : 1, pw = uv ? sw : w, ph = uv ? sh : h, stride = uv ? cw : c->width, xx = uv ? x >> hs : x, yy = uv ? y >> vs : y;
      run_index = 0;
      size_t off = i == 0 ? 0 : i == 3 ? area + 2 * ca : area + (i - 1) * ca, full_off = i == 0 ? 0 : i == 3 ? full + 2 * fullca : full + (i - 1) * fullca;
      for (unsigned j = 0; j < ph; j++) {
        if (cats_ffv1__dline(&r, &d->q[qi[id]], states[id], tmp + off, pw, j, c->depth, c->depth == 16, d->coder ? NULL : &br, vlc[id], &run_index))goto done;
        for (unsigned k = 0; k < pw; k++)out[full_off + (size_t)(yy + j) * stride + xx + k] = (uint16_t)tmp[off + (size_t)j * pw + k];
      }
    }
  }
  if (!d->coder) {
    if (br.bit && (cats_ffv1__rb(&br, 8 - br.bit) != 0))goto done;
    if (br.bad || br.pos != br.n)goto done;
  } else {
    uint8_t end = 129;
    if (cats_ffv1__rbit(&r, &end) || r.bad || r.pos < n || r.pos - n > 2)goto done;
  }
  result = 0;
done: free(tmp);
  if (!saved)for (unsigned i = 0; i < 3; i++) {
      free(states[i]);
      free(vlc[i]);
    }
  return result;
}
/* Stateless keyframe API. Output untouched on error, malloc/free ownership.
 * max_samples is an explicit allocation limit in uint16 samples. */
static inline int cats_ffv1__decode_packet(const uint8_t *packet, size_t packet_size, const cats_ffv1__dc*d, const cats_ffv1_config*c, size_t max_samples, uint16_t **out, size_t *samples, cats_ffv1__saved*saved)
{
  size_t fs = cats_ffv1_frame_samples(c);
  if (!fs || fs > max_samples || fs > SIZE_MAX / sizeof(uint16_t) || !packet || !packet_size || !d || !out || !samples) {
    cats_ffv1__saved_reset(saved);
    return -1;
  }
  uint16_t *dst = NULL;
  int result = -1;
  uint8_t coverage[1024] = {0};
  size_t offsets[1024], lengths[1024];
  unsigned count = 0, keyframe = 0;
  size_t end = packet_size, footer = d->ec ? 8 : 3;
  while (end) {
    if (count >= d->nx * d->ny || end < footer + 2)goto done;
    const uint8_t*p = packet + end - footer;
    size_t n = ((size_t)p[0] << 16) | ((size_t)p[1] << 8) | p[2];
    if (n < 2 || n > end - footer)goto done;
    size_t off = end - footer - n;
    if (d->ec && (p[3] != 0 || cats_ffv1__crc(packet + off, n + footer)))goto done;
    offsets[count] = off;
    lengths[count++] = n;
    end = off;
  }
  {
    cats_ffv1__rd r;
    uint8_t k = 128;
    cats_ffv1__rdinit(&r, packet + offsets[count - 1], lengths[count - 1], d->one);
    keyframe = cats_ffv1__rbit(&r, &k);
    if (r.bad)goto done;
  }
  if (keyframe)cats_ffv1__saved_reset(saved);
  else if (!saved || !saved->valid)goto done;
  dst = (uint16_t*)malloc(fs * sizeof(uint16_t));
  if (!dst)goto done;
  for (unsigned i = count; i; i--)if (cats_ffv1__dslice(d, c, packet + offsets[i - 1], lengths[i - 1], i == count, coverage, dst, saved, keyframe))goto done;
  for (unsigned i = 0; i < d->nx * d->ny; i++)if (!coverage[i])goto done;
  *out = dst;
  *samples = fs;
  dst = NULL;
  result = 0;
  if (saved)saved->valid = 1;
done: free(dst);
  if (result)cats_ffv1__saved_reset(saved);
  return result;
}
static inline int cats_ffv1_decode_frame(const uint8_t *packet, size_t packet_size, const uint8_t *config, size_t config_size, const cats_ffv1_config*c, size_t max_samples, uint16_t **out, size_t *samples)
{
  size_t fs = cats_ffv1_frame_samples(c);
  if (!fs || fs > max_samples || !config || !out || !samples)return -1;
  cats_ffv1__dc *d = (cats_ffv1__dc*)calloc(1, sizeof(*d));
  if (!d)return -1;
  int rc = cats_ffv1__dconf(d, c, config, config_size) ? -1 : cats_ffv1__decode_packet(packet, packet_size, d, c, max_samples, out, samples, NULL);
  cats_ffv1__dcfree(d);
  free(d);
  return rc;
}
/* Opaque-by-convention stream decoder; open parses the config once. A failed
 * packet invalidates all carried states; the next keyframe resynchronizes.
 * max_state_bytes independently bounds entropy-state heap allocation. */
typedef struct {
  cats_ffv1__dc dc;
  cats_ffv1_config config;
  cats_ffv1__saved saved;
} cats_ffv1_stream_decoder;
static inline void cats_ffv1_stream_decoder_close(cats_ffv1_stream_decoder*v)
{
  if (v) {
    cats_ffv1__saved_reset(&v->saved);
    free(v->saved.slice);
    cats_ffv1__dcfree(&v->dc);
    free(v);
  }
}
static inline cats_ffv1_stream_decoder* cats_ffv1_stream_decoder_open(const cats_ffv1_config*c, const uint8_t*config, size_t config_size, size_t max_state_bytes)
{
  if (!cats_ffv1_frame_samples(c) || !config || !max_state_bytes)return NULL;
  cats_ffv1_stream_decoder*v = (cats_ffv1_stream_decoder*)calloc(1, sizeof(*v));
  if (!v)return NULL;
  v->config = *c;
  if (cats_ffv1__dconf(&v->dc, c, config, config_size)) {
    cats_ffv1_stream_decoder_close(v);
    return NULL;
  }
  unsigned count = v->dc.nx * v->dc.ny;
  v->saved.slice = (cats_ffv1__saved_slice*)calloc(count, sizeof(*v->saved.slice));
  if (!v->saved.slice) {
    cats_ffv1_stream_decoder_close(v);
    return NULL;
  }
  v->saved.count = count;
  v->saved.limit = max_state_bytes;
  return v;
}
static inline int cats_ffv1_stream_decode(cats_ffv1_stream_decoder*v, const uint8_t*p, size_t n, size_t max_samples, uint16_t**out, size_t*samples)
{
  return v ? cats_ffv1__decode_packet(p, n, &v->dc, &v->config, max_samples, out, samples, &v->saved) : -1;
}
/* Native demux for finite-size Matroska and RIFF AVI, one selected FFV1
 * video track, unlaced blocks, independent v3 keyframes. No external demuxer.
 * The explicit config selects the API sample layout; the coded config is
 * validated by decode_frame. Total max_samples bounds accumulated output. */
typedef struct {
  const uint8_t*p;
  size_t n, pos;
} cats_ffv1__in;
static inline int cats_ffv1__vint(cats_ffv1__in*i, uint64_t*v, int id)
{
  if (i->pos >= i->n)return -1;
  unsigned a = i->p[i->pos++], mask = 128, len = 1;
  while (mask && !(a & mask)) {
    mask >>= 1;
    len++;
  }
  if (!mask || len > (id ? 4u : 8u) || len - 1 > i->n - i->pos)return -1;
  uint64_t z = id ? a : a & (mask - 1);
  for (unsigned j = 1; j < len; j++)z = (z << 8) | i->p[i->pos++];
  if (!id && z == ((UINT64_C(1) << (7 * len)) - 1))return -1;
  *v = z;
  return 0;
}
static inline int cats_ffv1__eb(cats_ffv1__in*i, uint64_t*id, cats_ffv1__in*body)
{
  uint64_t n;
  if (cats_ffv1__vint(i, id, 1) || cats_ffv1__vint(i, &n, 0) || n > i->n - i->pos)return -1;
  body->p = i->p + i->pos;
  body->n = (size_t)n;
  body->pos = 0;
  i->pos += (size_t)n;
  return 0;
}
static inline int cats_ffv1__eu_read(cats_ffv1__in i, uint64_t*v)
{
  if (!i.n || i.n > 8)return -1;
  uint64_t z = 0;
  for (size_t j = 0; j < i.n; j++)z = (z << 8) | i.p[j];
  *v = z;
  return 0;
}
typedef struct {
  const cats_ffv1_config*c;
  const uint8_t*cfg;
  size_t cn, max, frames;
  uint64_t track;
  cats_ffv1__buf out;
  size_t state_limit;
  cats_ffv1_stream_decoder*stream;
} cats_ffv1__demux;
static inline int cats_ffv1__add_frame(cats_ffv1__demux*d, const uint8_t*p, size_t n)
{
  uint16_t*frame = NULL;
  size_t count = 0, used = d->out.n / 2;
  if (used > d->max || d->frames == SIZE_MAX)return -1;
  if (d->state_limit) {
    if (!d->stream)d->stream = cats_ffv1_stream_decoder_open(d->c, d->cfg, d->cn, d->state_limit);
    if (!d->stream || cats_ffv1_stream_decode(d->stream, p, n, d->max - used, &frame, &count))return -1;
  } else if (cats_ffv1_decode_frame(p, n, d->cfg, d->cn, d->c, d->max - used, &frame, &count))return -1;
  cats_ffv1__append(&d->out, frame, count * sizeof(uint16_t));
  free(frame);
  if (d->out.bad)return -1;
  d->frames++;
  return 0;
}
static inline int cats_ffv1__mkv_track(cats_ffv1__demux*d, cats_ffv1__in tracks)
{
  while (tracks.pos < tracks.n) {
    uint64_t id;
    cats_ffv1__in entry;
    if (cats_ffv1__eb(&tracks, &id, &entry))return -1;
    if (id != 0xae)continue;
    uint64_t track = 0, type = 0, w = 0, h = 0;
    const uint8_t*cfg = NULL;
    size_t cn = 0;
    int codec = 0;
    while (entry.pos < entry.n) {
      cats_ffv1__in b;
      if (cats_ffv1__eb(&entry, &id, &b))return -1;
      if (id == 0xd7) {
        if (cats_ffv1__eu_read(b, &track))return -1;
      } else if (id == 0x83) {
        if (cats_ffv1__eu_read(b, &type))return -1;
      } else if (id == 0x86)codec = b.n == 6 && !memcmp(b.p, "V_FFV1", 6) ? 1 : b.n == 15 && !memcmp(b.p, "V_MS/VFW/FOURCC", 15) ? 2 : 0;
      else if (id == 0x63a2) {
        cfg = b.p;
        cn = b.n;
      } else if (id == 0xe0) {
        while (b.pos < b.n) {
          cats_ffv1__in v;
          uint64_t vid;
          if (cats_ffv1__eb(&b, &vid, &v))return -1;
          if (vid == 0xb0 && cats_ffv1__eu_read(v, &w))return -1;
          if (vid == 0xba && cats_ffv1__eu_read(v, &h))return -1;
        }
      }
    }
    if (codec == 2) {
      if (!cfg || cn <= 40 || memcmp(cfg + 16, "FFV1", 4))continue;
      cfg += 40;
      cn -= 40;
    }
    if (codec) {
      if (type != 1 || !track || !cfg || !cn || w != d->c->width || h != d->c->height || d->track)return -1;
      d->track = track;
      d->cfg = cfg;
      d->cn = cn;
    }
  }
  return 0;
}
static inline int cats_ffv1__mkv_block(cats_ffv1__demux*d, cats_ffv1__in b)
{
  uint64_t track;
  if (cats_ffv1__vint(&b, &track, 0) || b.n - b.pos < 3)return -1;
  if (track != d->track)return 0;
  if (b.p[b.pos + 2] & 6)return -1;
  b.pos += 3;
  return cats_ffv1__add_frame(d, b.p + b.pos, b.n - b.pos);
}
static inline int cats_ffv1__mkv_cluster(cats_ffv1__demux*d, cats_ffv1__in cl)
{
  while (cl.pos < cl.n) {
    uint64_t id;
    cats_ffv1__in b;
    if (cats_ffv1__eb(&cl, &id, &b))return -1;
    if (id == 0xa3) {
      if (cats_ffv1__mkv_block(d, b))return -1;
    } else if (id == 0xa0) {
      while (b.pos < b.n) {
        cats_ffv1__in v;
        if (cats_ffv1__eb(&b, &id, &v))return -1;
        if (id == 0xa1 && cats_ffv1__mkv_block(d, v))return -1;
      }
    }
  }
  return 0;
}
static inline int cats_ffv1__demux_finish(cats_ffv1__demux*d, uint16_t**out, size_t*samples, size_t*frames)
{
  cats_ffv1_stream_decoder_close(d->stream);
  if (!d->frames || d->out.bad) {
    free(d->out.p);
    return -1;
  }
  *out = (uint16_t*)d->out.p;
  *samples = d->out.n / 2;
  if (frames) * frames = d->frames;
  return 0;
}
static inline int cats_ffv1__decode_mkv(const uint8_t*p, size_t n, const cats_ffv1_config*c, size_t max_samples, uint16_t**out, size_t*samples, size_t*frames, size_t state_limit)
{
  size_t fs = cats_ffv1_frame_samples(c);
  if (!p || !n || !out || !samples || !fs || fs > max_samples || max_samples > SIZE_MAX / 2 || frames == samples)return -1;
  cats_ffv1__demux d = {c, NULL, 0, max_samples, 0, 0, {NULL, 0, 0, 0}, state_limit, NULL};
  cats_ffv1__in root = {p, n, 0}, seg = {NULL, 0, 0};
  uint64_t id;
  while (root.pos < root.n) {
    cats_ffv1__in b;
    if (cats_ffv1__eb(&root, &id, &b))goto fail;
    if (id == 0x18538067) {
      if (seg.p)goto fail;
      seg = b;
    }
  }
  if (!seg.p)goto fail;
  while (seg.pos < seg.n) {
    cats_ffv1__in b;
    if (cats_ffv1__eb(&seg, &id, &b))goto fail;
    if (id == 0x1654ae6b && cats_ffv1__mkv_track(&d, b))goto fail;
  }
  if (!d.track)goto fail;
  seg.pos = 0;
  while (seg.pos < seg.n) {
    cats_ffv1__in b;
    if (cats_ffv1__eb(&seg, &id, &b))goto fail;
    if (id == 0x1f43b675 && cats_ffv1__mkv_cluster(&d, b))goto fail;
  }
  return cats_ffv1__demux_finish(&d, out, samples, frames);
fail: cats_ffv1_stream_decoder_close(d.stream);
  free(d.out.p);
  return -1;
}
static inline uint32_t cats_ffv1__u32le(const uint8_t*p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline int cats_ffv1__riff_read(cats_ffv1__in*i, const uint8_t**id, cats_ffv1__in*b)
{
  if (i->n - i->pos < 8)return -1;
  const uint8_t*p = i->p + i->pos;
  uint32_t z = cats_ffv1__u32le(p + 4);
  i->pos += 8;
  if (z > i->n - i->pos || ((z & 1u) && z == i->n - i->pos))return -1;
  *id = p;
  b->p = i->p + i->pos;
  b->n = z;
  b->pos = 0;
  i->pos += (size_t)z + (z & 1u);
  return 0;
}
static inline int cats_ffv1__fourcc(const uint8_t*p, const char*s)
{
  return !memcmp(p, s, 4);
}
static inline int cats_ffv1__avi_tracks(cats_ffv1__demux*d, cats_ffv1__in hd)
{
  unsigned index = 0;
  while (hd.pos < hd.n) {
    const uint8_t*id;
    cats_ffv1__in st;
    if (cats_ffv1__riff_read(&hd, &id, &st))return -1;
    if (!cats_ffv1__fourcc(id, "LIST") || st.n < 4 || !cats_ffv1__fourcc(st.p, "strl"))continue;
    st.pos = 4;
    int video = 0;
    cats_ffv1__in fmt = {NULL, 0, 0};
    while (st.pos < st.n) {
      cats_ffv1__in b;
      if (cats_ffv1__riff_read(&st, &id, &b))return -1;
      if (cats_ffv1__fourcc(id, "strh")) {
        if (b.n < 8)return -1;
        video = cats_ffv1__fourcc(b.p, "vids");
      } else if (cats_ffv1__fourcc(id, "strf"))fmt = b;
    }
    if (video && fmt.n >= 40 && cats_ffv1__fourcc(fmt.p + 16, "FFV1")) {
      if (d->track || index >= 100 || fmt.n <= 40 || cats_ffv1__u32le(fmt.p + 4) != d->c->width || cats_ffv1__u32le(fmt.p + 8) != d->c->height)return -1;
      d->track = index + 1;
      d->cfg = fmt.p + 40;
      d->cn = fmt.n - 40;
    }
    index++;
  }
  return 0;
}
static inline int cats_ffv1__avi_movi(cats_ffv1__demux*d, cats_ffv1__in mov, unsigned depth)
{
  if (depth > 8)return -1;
  while (mov.pos < mov.n) {
    const uint8_t*id;
    cats_ffv1__in b;
    if (cats_ffv1__riff_read(&mov, &id, &b))return -1;
    if (cats_ffv1__fourcc(id, "LIST")) {
      if (b.n < 4)return -1;
      if (cats_ffv1__fourcc(b.p, "rec ")) {
        b.pos = 4;
        if (cats_ffv1__avi_movi(d, b, depth + 1))return -1;
      }
    } else if (id[0] >= '0' && id[0] <= '9' && id[1] >= '0' && id[1] <= '9' && (uint64_t)((id[0] - '0') * 10 + id[1] - '0' + 1) == d->track && id[2] == 'd' && (id[3] == 'c' || id[3] == 'b')) {
      if (cats_ffv1__add_frame(d, b.p, b.n))return -1;
    }
  }
  return 0;
}
static inline int cats_ffv1__decode_avi(const uint8_t*p, size_t n, const cats_ffv1_config*c, size_t max_samples, uint16_t**out, size_t*samples, size_t*frames, size_t state_limit)
{
  size_t fs = cats_ffv1_frame_samples(c);
  if (!p || !n || !out || !samples || !fs || fs > max_samples || max_samples > SIZE_MAX / 2 || frames == samples)return -1;
  cats_ffv1__demux d = {c, NULL, 0, max_samples, 0, 0, {NULL, 0, 0, 0}, state_limit, NULL};
  cats_ffv1__in root = {p, n, 0}, riff;
  const uint8_t*id;
  if (cats_ffv1__riff_read(&root, &id, &riff) || !cats_ffv1__fourcc(id, "RIFF") || riff.n < 4 || !cats_ffv1__fourcc(riff.p, "AVI ") || root.pos != root.n)return -1;
  riff.pos = 4;
  while (riff.pos < riff.n) {
    cats_ffv1__in b;
    if (cats_ffv1__riff_read(&riff, &id, &b))goto fail;
    if (cats_ffv1__fourcc(id, "LIST") && b.n >= 4 && cats_ffv1__fourcc(b.p, "hdrl")) {
      b.pos = 4;
      if (cats_ffv1__avi_tracks(&d, b))goto fail;
    }
  }
  if (!d.track)goto fail;
  riff.pos = 4;
  while (riff.pos < riff.n) {
    cats_ffv1__in b;
    if (cats_ffv1__riff_read(&riff, &id, &b))goto fail;
    if (cats_ffv1__fourcc(id, "LIST") && b.n >= 4 && cats_ffv1__fourcc(b.p, "movi")) {
      b.pos = 4;
      if (cats_ffv1__avi_movi(&d, b, 0))goto fail;
    }
  }
  return cats_ffv1__demux_finish(&d, out, samples, frames);
fail: cats_ffv1_stream_decoder_close(d.stream);
  free(d.out.p);
  return -1;
}
static inline int cats_ffv1_decode_mkv(const uint8_t*p, size_t n, const cats_ffv1_config*c, size_t max, uint16_t**out, size_t*samples, size_t*frames)
{
  return cats_ffv1__decode_mkv(p, n, c, max, out, samples, frames, 0);
}
static inline int cats_ffv1_decode_avi(const uint8_t*p, size_t n, const cats_ffv1_config*c, size_t max, uint16_t**out, size_t*samples, size_t*frames)
{
  return cats_ffv1__decode_avi(p, n, c, max, out, samples, frames, 0);
}
static inline int cats_ffv1_decode_mkv_stream(const uint8_t*p, size_t n, const cats_ffv1_config*c, size_t max, size_t state_limit, uint16_t**out, size_t*samples, size_t*frames)
{
  return state_limit ? cats_ffv1__decode_mkv(p, n, c, max, out, samples, frames, state_limit) : -1;
}
static inline int cats_ffv1_decode_avi_stream(const uint8_t*p, size_t n, const cats_ffv1_config*c, size_t max, size_t state_limit, uint16_t**out, size_t*samples, size_t*frames)
{
  return state_limit ? cats_ffv1__decode_avi(p, n, c, max, out, samples, frames, state_limit) : -1;
}
/* Matroska EBML elements, finite sizes and one cluster per frame. */
static inline void cats_ffv1__eid(cats_ffv1__buf*b, uint32_t id)
{
  unsigned n = id > 0xffffff ? 4 : id > 0xffff ? 3 : id > 255 ? 2 : 1;
  cats_ffv1__be(b, id, n);
}
static inline void cats_ffv1__esz(cats_ffv1__buf*b, size_t z)
{
  unsigned n = 1;
  while (n < 8 && (uint64_t)z >= ((UINT64_C(1) << (7 * n)) - 1))n++;
  if ((uint64_t)z >= ((UINT64_C(1) << (7 * n)) - 1)) {
    b->bad = 1;
    return;
  }
  cats_ffv1__be(b, (uint64_t)z | (UINT64_C(1) << (7 * n)), n);
}
static inline void cats_ffv1__element(cats_ffv1__buf*b, uint32_t id, const void*p, size_t n)
{
  cats_ffv1__eid(b, id);
  cats_ffv1__esz(b, n);
  cats_ffv1__append(b, p, n);
}
static inline void cats_ffv1__eu(cats_ffv1__buf*b, uint32_t id, uint64_t v)
{
  unsigned n = 1;
  while (n < 8 && (v >> (8 * n)))n++;
  cats_ffv1__eid(b, id);
  cats_ffv1__esz(b, n);
  cats_ffv1__be(b, v, n);
}
static inline void cats_ffv1__master(cats_ffv1__buf*b, uint32_t id, cats_ffv1__buf*a)
{
  if (a->bad)b->bad = 1;
  else cats_ffv1__element(b, id, a->p, a->n);
  free(a->p);
  a->p = NULL;
  a->cap = a->n = 0;
  a->bad = 0;
}
static inline void cats_ffv1__str(cats_ffv1__buf*b, uint32_t id, const char*s)
{
  cats_ffv1__element(b, id, s, strlen(s));
}
static inline void cats_ffv1__duration(cats_ffv1__buf*b, double v)
{
#if FLT_RADIX == 2 && DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024
  if (sizeof(double) == 8) {
    uint64_t u;
    memcpy(&u, &v, 8);
    cats_ffv1__eid(b, 0x4489);
    cats_ffv1__esz(b, 8);
    cats_ffv1__be(b, u, 8);
  }
#else
  (void)b;
  (void)v;
#endif
}
static inline int cats_ffv1__encode_mkv(const uint16_t*p, size_t samples, const cats_ffv1_config*c, uint8_t**out, size_t*bytes, cats_ffv1_stats*stats, unsigned adaptive, size_t*selected, unsigned gop)
{
  size_t chosen = 0, fs = cats_ffv1_frame_samples(c);
  unsigned nx = 0, ny = 0;
  void *state[64] = {NULL};
  cats_ffv1__buf b = {NULL, 0, 0, 0}, seg = {NULL, 0, 0, 0}, tmp = {NULL, 0, 0, 0}, tr = {NULL, 0, 0, 0}, vid = {NULL, 0, 0, 0}, cfg = {NULL, 0, 0, 0}, cues = {NULL, 0, 0, 0}, point = {NULL, 0, 0, 0};
  cats_ffv1_stats st = {0, 0, 0, 0, 0, 0};
  if (!gop || !fs || ((adaptive & 2) && c->depth != 8) || !p || !out || !bytes || !samples || samples > SIZE_MAX / sizeof(uint16_t) || samples % fs || !c->fps_num || !c->fps_den || c->fps_num > 1000000 || c->fps_den > 1000000 || (uint64_t)c->fps_num > 240ull * c->fps_den || cats_ffv1__grid(c, &nx, &ny))return -1;
  size_t frames = samples / fs;
  if (frames > 1000000)return -1;
  for (size_t i = 0; i < samples; i++)if (p[i] >= (1u << c->depth))return -1;
  st.frames = frames;
  st.slices = frames * nx * ny;
  st.slices_x = nx;
  st.slices_y = ny;
  cats_ffv1__conf(&cfg, c, nx, ny, adaptive | (gop > 1 ? 4u : 0u));
  if (cfg.bad)goto fail;
  cats_ffv1__eu(&tmp, 0x4286, 1);
  cats_ffv1__eu(&tmp, 0x42f7, 1);
  cats_ffv1__eu(&tmp, 0x42f2, 4);
  cats_ffv1__eu(&tmp, 0x42f3, 8);
  cats_ffv1__str(&tmp, 0x4282, "matroska");
  cats_ffv1__eu(&tmp, 0x4287, 4);
  cats_ffv1__eu(&tmp, 0x4285, 2);
  cats_ffv1__master(&b, 0x1a45dfa3, &tmp);
  cats_ffv1__eu(&tmp, 0x2ad7b1, 1000000);
  cats_ffv1__duration(&tmp, (double)frames * 1000 * c->fps_den / c->fps_num);
  cats_ffv1__str(&tmp, 0x4d80, "cats_ffv1");
  cats_ffv1__str(&tmp, 0x5741, "cats_ffv1");
  cats_ffv1__master(&seg, 0x1549a966, &tmp);
  cats_ffv1__eu(&tr, 0xd7, 1);
  cats_ffv1__eu(&tr, 0x73c5, 1);
  cats_ffv1__eu(&tr, 0x83, 1);
  cats_ffv1__eu(&tr, 0x9c, 0);
  cats_ffv1__str(&tr, 0x86, "V_FFV1");
  cats_ffv1__element(&tr, 0x63a2, cfg.p, cfg.n);
  cats_ffv1__eu(&tr, 0x23e383, (UINT64_C(1000000000)*c->fps_den + c->fps_num / 2) / c->fps_num);
  cats_ffv1__eu(&vid, 0xb0, c->width);
  cats_ffv1__eu(&vid, 0xba, c->height);
  cats_ffv1__master(&tr, 0xe0, &vid);
  cats_ffv1__master(&tmp, 0xae, &tr);
  cats_ffv1__master(&seg, 0x1654ae6b, &tmp);
  for (size_t i = 0; i < frames; i++) {
    unsigned key = i % gop == 0;
    cats_ffv1__buf pkt = {NULL, 0, 0, 0};
    uint8_t header[4] = {0x81, 0, 0, (uint8_t)(key ? 0x80 : 0)};
    cats_ffv1__append(&pkt, header, 4);
    if (gop > 1 ? cats_ffv1__gop_packet(&pkt, c, p + i * fs, nx, ny, adaptive, state, key) : cats_ffv1__packet(&pkt, c, p + i * fs, nx, ny, adaptive, &chosen)) {
      free(pkt.p);
      goto fail;
    }
    st.packet_bytes += pkt.n - 4;
    uint64_t time = ((uint64_t)i * 1000 * c->fps_den + c->fps_num / 2) / c->fps_num;
    if (key) {
      cats_ffv1__eu(&point, 0xb3, time);
      cats_ffv1__eu(&tmp, 0xf7, 1);
      cats_ffv1__eu(&tmp, 0xf1, seg.n);
      cats_ffv1__master(&point, 0xb7, &tmp);
      cats_ffv1__master(&cues, 0xbb, &point);
    }
    cats_ffv1__eu(&tmp, 0xe7, time);
    cats_ffv1__master(&tmp, 0xa3, &pkt);
    cats_ffv1__master(&seg, 0x1f43b675, &tmp);
    if (seg.bad || cues.bad)goto fail;
  }
  cats_ffv1__master(&seg, 0x1c53bb6b, &cues);
  cats_ffv1__master(&b, 0x18538067, &seg);
  if (b.bad)goto fail;
  free(cfg.p);
  cats_ffv1__encstate_free(state, nx * ny);
  st.bytes = b.n;
  *out = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  if (selected) * selected = chosen;
  return 0;
fail: cats_ffv1__encstate_free(state, nx * ny);
  free(b.p);
  free(seg.p);
  free(tmp.p);
  free(tr.p);
  free(vid.p);
  free(cfg.p);
  free(cues.p);
  free(point.p);
  return -1;
}


/* Old encoders keep identical config and frame syntax. Adaptive variants
 * return the number of slices selecting the five-gradient context model. */
static inline int cats_ffv1_encode_mkv(const uint16_t*p, size_t n, const cats_ffv1_config*c, uint8_t**out, size_t*bytes, cats_ffv1_stats*stats)
{
  return cats_ffv1__encode_mkv(p, n, c, out, bytes, stats, 0, NULL, 1);
}


/* coder_type=0; 8-bit source samples, including RGB(A) RCT planes.
 * adaptive_model selects between the two gradient models per slice. */
static inline int cats_ffv1_encode_frame_rice(const uint16_t*p, size_t n, const cats_ffv1_config*c, uint8_t**pkt, size_t*pn, uint8_t**cfg, size_t*cn, unsigned adaptive_model, size_t*selected)
{
  return cats_ffv1__encode_frame(p, n, c, pkt, pn, cfg, cn, 2 + (adaptive_model != 0), selected);
}


/* Incremental packet encoder: caller owns the returned configuration and
 * packets, the encoder owns only bounded per-slice entropy state. A failure
 * discards state so the next successful packet is an independent keyframe. */
typedef struct {
  cats_ffv1_config config;
  unsigned nx, ny, mode, gop, since_key;
  void *state[64];
} cats_ffv1_stream_encoder;
static inline void cats_ffv1__stream_encoder_reset(cats_ffv1_stream_encoder*v)
{
  cats_ffv1__encstate_free(v->state, v->nx * v->ny);
  memset(v->state, 0, sizeof(v->state));
  v->since_key = v->gop;
}
static inline void cats_ffv1_stream_encoder_close(cats_ffv1_stream_encoder*v)
{
  if (v) {
    cats_ffv1__stream_encoder_reset(v);
    free(v);
  }
}
static inline cats_ffv1_stream_encoder* cats_ffv1_stream_encoder_open(const cats_ffv1_config*c, unsigned gop, unsigned rice, unsigned model, uint8_t**cfg, size_t*cn)
{
  if (!cats_ffv1_frame_samples(c) || !gop || rice > 1 || model > 1 || (rice && c->depth != 8) || !cfg || !cn)return NULL;
  cats_ffv1_stream_encoder*v = (cats_ffv1_stream_encoder*)calloc(1, sizeof(*v));
  if (!v)return NULL;
  v->config = *c;
  v->mode = 2 * rice + model;
  v->gop = v->since_key = gop;
  if (cats_ffv1__grid(c, &v->nx, &v->ny)) {
    free(v);
    return NULL;
  }
  cats_ffv1__buf b = {NULL, 0, 0, 0};
  cats_ffv1__conf(&b, c, v->nx, v->ny, v->mode | (gop > 1 ? 4u : 0u));
  if (b.bad) {
    free(b.p);
    free(v);
    return NULL;
  }
  *cfg = b.p;
  *cn = b.n;
  return v;
}
static inline int cats_ffv1_stream_encode(cats_ffv1_stream_encoder*v, const uint16_t*p, size_t n, unsigned force_keyframe, uint8_t**pkt, size_t*pn, unsigned*keyframe)
{
  if (!v)return -1;
  if (!p || !pkt || !pn || n != cats_ffv1_frame_samples(&v->config)) {
    cats_ffv1__stream_encoder_reset(v);
    return -1;
  }
  for (size_t i = 0; i < n; i++)if (p[i] >= (1u << v->config.depth)) {
      cats_ffv1__stream_encoder_reset(v);
      return -1;
    }
  unsigned key = force_keyframe || v->since_key >= v->gop;
  cats_ffv1__buf b = {NULL, 0, 0, 0};
  if (cats_ffv1__gop_packet(&b, &v->config, p, v->nx, v->ny, v->mode, v->state, key)) {
    free(b.p);
    cats_ffv1__stream_encoder_reset(v);
    return -1;
  }
  v->since_key = key ? 1 : v->since_key + 1;
  *pkt = b.p;
  *pn = b.n;
  if (keyframe) * keyframe = key;
  return 0;
}
/* Exact total-byte selection, including config and container overhead.
 * mode reports 0=range/3 gradient, 1=range/adaptive, 2=Rice/3 gradient,
 * 3=Rice/adaptive. Only modes feasible at the source bit depth are tried.
 * A losing candidate is freed immediately; no third full output is kept. */
static inline int cats_ffv1_encode_frame_auto(const uint16_t*p, size_t n, const cats_ffv1_config*c, uint8_t**pkt, size_t*pn, uint8_t**cfg, size_t*cn, unsigned*mode)
{
  if (!c || !pkt || !pn || !cfg || !cn || pkt == cfg || pn == cn)return -1;
  uint8_t *bp = NULL,*bc = NULL;
  size_t bpn = 0, bcn = 0;
  unsigned bm = 0;
  for (unsigned i = 0; i < (c->depth == 8 ? 4u : 2u); i++) {
    uint8_t *a = NULL,*b = NULL;
    size_t an = 0, bn = 0;
    if (cats_ffv1__encode_frame(p, n, c, &a, &an, &b, &bn, i, NULL)) {
      free(bp);
      free(bc);
      return -1;
    }
    if (an > SIZE_MAX - bn) {
      free(a);
      free(b);
      free(bp);
      free(bc);
      return -1;
    }
    if (!bp || an + bn < bpn + bcn) {
      free(bp);
      free(bc);
      bp = a;
      bc = b;
      bpn = an;
      bcn = bn;
      bm = i;
    } else {
      free(a);
      free(b);
    }
  }
  if (!bp)return -1;
  *pkt = bp;
  *pn = bpn;
  *cfg = bc;
  *cn = bcn;
  if (mode) * mode = bm;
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
#ifndef CATS_FFV1_API_V1
#define CATS_FFV1_API_V1

/* Size, frame duration and FFV1 configuration of the first FFV1 track of a Matroska file. */
static inline int cats_ffv1__fit(cats_ffv1_config *c, const uint8_t *cfg, size_t cn)
{
  static const unsigned formats[] = {24, 32, 420, 422, 444, 400, 4204, 4224, 4444, 440, 411, 410}, depths[] = {8, 10, 12, 16, 9, 14};
  cats_ffv1__dc *d = (cats_ffv1__dc *)malloc(sizeof *d);
  if (!d) return CATS_ERR_NOMEM;
  /* The decoder checks a configuration record against an expected layout: find the one that fits. */
  for (unsigned i = 0; i < sizeof formats / sizeof *formats; i++) {
    for (unsigned j = 0; j < sizeof depths / sizeof *depths; j++) {
      c->format = formats[i];
      c->depth = depths[j];
      if (!cats_ffv1_frame_samples(c)) continue;
      memset(d, 0, sizeof *d);
      int bad = cats_ffv1__dconf(d, c, cfg, cn);
      cats_ffv1__dcfree(d);
      if (!bad) {
        free(d);
        return CATS_OK;
      }
    }
  }
  free(d);
  return CATS_ERR_DECODE;
}
static inline int cats_ffv1__mkv_probe(const uint8_t *p, size_t n, cats_ffv1_config *c)
{
  cats_ffv1__in root = {p, n, 0}, seg, tracks, entry, b, v;
  uint64_t id, x;
  while (root.pos < root.n && !cats_ffv1__eb(&root, &id, &seg)) {
    if (id != 0x18538067) continue;
    while (seg.pos < seg.n && !cats_ffv1__eb(&seg, &id, &tracks)) {
      if (id != 0x1654ae6b) continue;
      while (tracks.pos < tracks.n && !cats_ffv1__eb(&tracks, &id, &entry)) {
        const uint8_t *cfg = NULL;
        size_t cn = 0;
        uint64_t w = 0, h = 0, ns = 0;
        int codec = 0;
        if (id != 0xae) continue;
        while (entry.pos < entry.n && !cats_ffv1__eb(&entry, &id, &b)) {
          if (id == 0x86) codec = b.n == 6 && !memcmp(b.p, "V_FFV1", 6) ? 1 : b.n == 15 && !memcmp(b.p, "V_MS/VFW/FOURCC", 15) ? 2 : 0;
          else if (id == 0x23e383) (void)cats_ffv1__eu_read(b, &ns);
          else if (id == 0x63a2) {
            cfg = b.p;
            cn = b.n;
          } else if (id == 0xe0) {
            while (b.pos < b.n && !cats_ffv1__eb(&b, &x, &v)) {
              if (x == 0xb0) (void)cats_ffv1__eu_read(v, &w);
              if (x == 0xba) (void)cats_ffv1__eu_read(v, &h);
            }
          }
        }
        if (codec == 2) {
          if (!cfg || cn <= 40 || memcmp(cfg + 16, "FFV1", 4)) continue;
          cfg += 40;
          cn -= 40;
        }
        if (!codec || !cfg || !w || !h || w > 8192 || h > 8192) continue;
        c->width = (unsigned)w;
        c->height = (unsigned)h;
        c->fps_num = 25;
        c->fps_den = 1;
        if (ns && ns <= 1000000000u) { /* Matroska rounds to ns: recover n/1001 and whole rates */
          double fps = 1e9 / (double)ns, ntsc = floor(fps * 1.001 + 0.5);
          c->fps_num = (unsigned)floor(fps + 0.5);
          if (fabs(fps - c->fps_num) > 1e-3) {
            c->fps_num = fabs(fps * 1.001 - ntsc) < 1e-3 ? (unsigned)ntsc * 1000 : (unsigned)(fps * 1000 + 0.5);
            c->fps_den = fabs(fps * 1.001 - ntsc) < 1e-3 ? 1001 : 1000;
          }
        }
        return cats_ffv1__fit(c, cfg, cn);
      }
    }
  }
  return CATS_ERR_FORMAT;
}
static inline int cats_ffv1__avi_probe(const uint8_t *p, size_t n, cats_ffv1_config *c)
{
#define CATS__LE32(q) ((uint32_t)(q)[3] << 24 | (uint32_t)(q)[2] << 16 | (uint32_t)(q)[1] << 8 | (q)[0])
  size_t at = 12;
  uint32_t scale = 0, rate = 0;
  if (n < 12 || memcmp(p + 8, "AVI ", 4)) return CATS_ERR_FORMAT;
  while (n - at >= 12) {
    const uint8_t *b = p + at + 8;
    uint32_t len = CATS__LE32(p + at + 4);
    if (!memcmp(p + at, "LIST", 4)) { /* walk into hdrl and strl, stop at the frames */
      if (!memcmp(b, "movi", 4)) break;
      at += !memcmp(b, "hdrl", 4) || !memcmp(b, "strl", 4) ? 12 : 8 + (size_t)len + (len & 1);
    } else {
      if (len > n - at - 8) break;
      if (!memcmp(p + at, "strh", 4) && len >= 28) {
        scale = !memcmp(b, "vids", 4) ? CATS__LE32(b + 20) : 0;
        rate = CATS__LE32(b + 24);
      } else if (!memcmp(p + at, "strf", 4) && len > 40 && scale && !memcmp(b + 16, "FFV1", 4)) {
        uint32_t w = CATS__LE32(b + 4), h = CATS__LE32(b + 8);
        if (!w || !h || w > 8192 || h > 8192) return CATS_ERR_DECODE;
        c->width = w;
        c->height = h;
        c->fps_num = rate ? rate : 25;
        c->fps_den = rate ? scale : 1;
        return cats_ffv1__fit(c, b + 40, len - 40);
      }
      at += 8 + (size_t)len + (len & 1);
    }
    if (at > n) break;
  }
  return CATS_ERR_FORMAT;
#undef CATS__LE32
}

/* FFV1 in Matroska. */
static inline int cats_ffv1_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_ffv1_config c;
  uint16_t *pix = NULL;
  size_t samples = 0, frames = 0;
  int rc;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  int avi = n >= 4 && !memcmp(src, "RIFF", 4);
  if (n < 4 || (!avi && memcmp(src, "\x1a\x45\xdf\xa3", 4))) return CATS_ERR_FORMAT;
  memset(&c, 0, sizeof c);
  if ((rc = avi ? cats_ffv1__avi_probe(src, n, &c) : cats_ffv1__mkv_probe(src, n, &c))) return rc;
  if (avi ? cats_ffv1_decode_avi_stream(src, n, &c, (size_t)1 << 32, (size_t)1 << 30, &pix, &samples, &frames)
          : cats_ffv1_decode_mkv_stream(src, n, &c, (size_t)1 << 32, (size_t)1 << 30, &pix, &samples, &frames)) return CATS_ERR_DECODE;
  rc = frames ? cats__video_alloc(out, c.width, c.height, frames, c.fps_num, c.fps_den) : CATS_ERR_DECODE;
  if (!rc) {
    size_t px = (size_t)c.width * c.height, one = cats_ffv1_frame_samples(&c);
    unsigned shift = c.depth - 8;
    for (size_t f = 0; f < frames; f++) {
      const uint16_t *p = pix + f * one;
      uint8_t *q = out->rgba + f * px * 4;
      if (cats_ffv1__rgb(&c)) {
        size_t step = c.format == 32 ? 4 : 3;
        for (size_t i = 0; i < px; i++) {
          for (unsigned k = 0; k < 3; k++) q[i * 4 + k] = (uint8_t)(p[i * step + k] >> shift);
          q[i * 4 + 3] = c.format == 32 ? (uint8_t)(p[i * 4 + 3] >> shift) : 255;
        }
      } else if (c.format == 400) {
        for (size_t i = 0; i < px; i++) {
          int v = ((int)p[i] - (16 << shift)) * 255 / (219 << shift);
          q[i * 4] = q[i * 4 + 1] = q[i * 4 + 2] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
          q[i * 4 + 3] = 255;
        }
      } else {
        cats__yuv16_to_rgba(p, c.width, c.height, 1u << cats_ffv1__hs(&c), 1u << cats_ffv1__vs(&c), c.depth, c.height >= 720 ? 1 : 6, 0,
                            cats_ffv1__alpha(&c) ? p + one - px : NULL, c.depth, q);
      }
    }
  }
  free(pix);
  return rc;
}

/* Lossless RGB, or RGBA when a pixel is not opaque, in Matroska. */
static inline int cats_ffv1_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_ffv1_config c;
  cats_ffv1_stats st;
  (void)opt;
  if (!cats__video_ok(in, out, out_n)) return CATS_ERR_ARG;
  size_t px = (size_t)in->width * in->height, total = px * in->frames;
  memset(&c, 0, sizeof c);
  c.width = in->width;
  c.height = in->height;
  c.depth = 8;
  c.format = 24;
  for (size_t i = 0; i < total && c.format == 24; i++) if (in->rgba[i * 4 + 3] != 255) c.format = 32;
  cats__video_fps(in, &c.fps_num, &c.fps_den);
  size_t one = cats_ffv1_frame_samples(&c), planes = c.format == 32 ? 4 : 3;
  if (!one) return CATS_ERR_UNSUPPORTED;
  uint16_t *pix = in->frames > (SIZE_MAX / 2) / one ? NULL : (uint16_t *)malloc(one * in->frames * sizeof *pix);
  if (!pix) return CATS_ERR_NOMEM;
  for (size_t i = 0; i < total; i++)
    for (size_t k = 0; k < planes; k++) pix[i * planes + k] = in->rgba[i * 4 + k];
  int rc = cats_ffv1_encode_mkv(pix, one * in->frames, &c, out, out_n, &st);
  free(pix);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_FFV1_API_V1 */

/* ==== cats common API (end) ==== */
