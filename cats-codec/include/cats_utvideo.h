/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Native Ut Video (UL 8-bit, UQ 10-bit, UM/T2 intra) codec, v1425.
 * Original C99/C++11 implementation of documented wire syntax, no external SDK.
 *
 * Basic usage:
 *	#include "cats_utvideo.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_utvideo_encode_packet()
 *	//   cats_utvideo_decode_packet()
 *	//   cats_utvideo_encode_avi()
 *	//   cats_utvideo_decode_avi()
 */
#ifndef CATS_UTVIDEO_H
#define CATS_UTVIDEO_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Packed RGB(A), or tightly packed planar Y/U/V; 10-bit is right-aligned LE16.
 * Result buffers are malloc-owned, untouched on failure. Return 0 or negative.
 * Decode uses packet prediction; config.prediction selects UM or interlaced UL
 * from codec private data. No color conversion.
 */
enum { CATS_UTVIDEO_RGB = 0, CATS_UTVIDEO_RGBA = 1, CATS_UTVIDEO_YUV420 = 2,
       CATS_UTVIDEO_YUV422 = 3, CATS_UTVIDEO_YUV444 = 4
     };
enum { CATS_UTVIDEO_NONE = 0, CATS_UTVIDEO_LEFT = 1, CATS_UTVIDEO_GRADIENT = 2,
       CATS_UTVIDEO_MEDIAN = 3, CATS_UTVIDEO_AUTO = 4, CATS_UTVIDEO_T2 = 5,
       CATS_UTVIDEO_IL_NONE = 8, CATS_UTVIDEO_IL_LEFT = 9, CATS_UTVIDEO_IL_GRADIENT = 10,
       CATS_UTVIDEO_IL_MEDIAN = 11, CATS_UTVIDEO_IL_AUTO = 12
     };
typedef struct {
  unsigned width, height, format, depth, matrix, slices, prediction, fps_num, fps_den;
} cats_utvideo_config;
typedef struct {
  size_t frames, bytes;
  size_t prediction_frames[4];
} cats_utvideo_stats;
#define CATS_UTVIDEO_RAW_LIMIT ((size_t)128*1024*1024)
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_utvideo__buf;
static inline uint32_t cats_utvideo__r32(const uint8_t*p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline unsigned cats_utvideo__r16(const uint8_t*p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8);
}
static inline void cats_utvideo__w32(uint8_t*p, uint32_t v)
{
  for (unsigned i = 0; i < 4; i++)p[i] = (uint8_t)(v >> (8 * i));
}
static inline int cats_utvideo__reserve(cats_utvideo__buf*b, size_t n)
{
  if (b->bad || n > UINT32_MAX - b->n) {
    b->bad = 1;
    return -1;
  }
  size_t need = b->n + n;
  if (need > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    while (cap < need) {
      if (cap > UINT32_MAX / 2u) {
        cap = need;
        break;
      }
      cap *= 2;
    }
    uint8_t*p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return -1;
    }
    b->p = p;
    b->cap = cap;
  }
  return 0;
}
static inline void cats_utvideo__bytes(cats_utvideo__buf*b, const void*p, size_t n)
{
  if (cats_utvideo__reserve(b, n))return;
  if (n)memcpy(b->p + b->n, p, n);
  b->n += n;
}
static inline void cats_utvideo__zero(cats_utvideo__buf*b, size_t n)
{
  if (cats_utvideo__reserve(b, n))return;
  if (n)memset(b->p + b->n, 0, n);
  b->n += n;
}
static inline void cats_utvideo__le(cats_utvideo__buf*b, uint32_t v, unsigned n)
{
  uint8_t a[4];
  cats_utvideo__w32(a, v);
  cats_utvideo__bytes(b, a, n);
}
static inline unsigned cats_utvideo__planes(const cats_utvideo_config*c)
{
  return c->format == CATS_UTVIDEO_RGBA ? 4 : 3;
}
static inline void cats_utvideo__shape(const cats_utvideo_config*c, unsigned plane, unsigned*w, unsigned*h)
{
  *w = c->width;
  *h = c->height;
  if (plane && (c->format == CATS_UTVIDEO_YUV420 || c->format == CATS_UTVIDEO_YUV422)) * w /= 2;
  if (plane && c->format == CATS_UTVIDEO_YUV420) * h /= 2;
}
static inline size_t cats_utvideo_frame_bytes(const cats_utvideo_config*c)
{
  if (!c || !c->width || !c->height || c->width > 16384 || c->height > 16384 || c->format > 4 ||
      (c->depth != 8 && c->depth != 10) || c->matrix > 1 || (c->format < 2 && c->matrix) || (c->depth == 10 && (c->format == 4 || c->matrix)) ||
      ((c->format == 2 || c->format == 3) && (c->width & 1)) || (c->format == 2 && (c->height & 1)))return 0;
  size_t total = 0;
  for (unsigned k = 0; k < cats_utvideo__planes(c); k++) {
    unsigned w, h;
    cats_utvideo__shape(c, k, &w, &h);
    total += (size_t)w * h;
  }
  if (total > CATS_UTVIDEO_RAW_LIMIT / (c->depth == 8 ? 1 : 2))return 0;
  return total * (c->depth == 8 ? 1 : 2);
}
static inline int cats_utvideo__il(const cats_utvideo_config*c)
{
  return c->prediction >= 8 && c->prediction <= 12;
}
static inline int cats_utvideo__slices(const cats_utvideo_config*c, unsigned slices)
{
  unsigned step = c->format == 2 ? 2 : 1;
  if (cats_utvideo__il(c))step *= 2;
  return slices && slices <= 256 && !(c->height % step) && slices <= c->height / step;
}
/* Conservative interoperability profile: no row padding for 64-byte aligned
 * decoder planes; 4:2:2 chroma must also be naturally aligned. */
static inline int cats_utvideo__t2_valid(const cats_utvideo_config*c)
{
  return cats_utvideo_frame_bytes(c) && c->depth == 8 && c->format != 2 && cats_utvideo__slices(c, c->slices) && !(c->width % (c->format == 3 ? 128u : 64u));
}
static inline int cats_utvideo__enc_valid(const cats_utvideo_config*c)
{
  if (!cats_utvideo_frame_bytes(c) || !cats_utvideo__slices(c, c->slices))return 0;
  if (c->prediction == CATS_UTVIDEO_T2)return cats_utvideo__t2_valid(c);
  if (cats_utvideo__il(c))return c->depth == 8;
  return c->prediction <= 4 && !(c->depth == 10 && (c->prediction == 2 || c->prediction == 3));
}
static inline void cats_utvideo__tag(const cats_utvideo_config*c, uint8_t tag[4])
{
  tag[0] = 'U';
  tag[1] = (uint8_t)(c->prediction == CATS_UTVIDEO_T2 ? 'M' : c->depth == 10 ? 'Q' : 'L');
  tag[2] = (uint8_t)(c->format < 2 ? 'R' : (c->matrix ? 'H' : 'Y'));
  tag[3] = (uint8_t)(c->format == 0 ? 'G' : c->format == 1 ? 'A' : c->format == 2 ? '0' : c->format == 3 ? '2' : '4');
}
/* CodecPrivate/strf payload, exactly 16 bytes UL or 8 bytes UQ. The version
 * implementation ID is deliberately unspecified (0), not the FFmpeg ID. */
static inline int cats_utvideo_extradata(const cats_utvideo_config*c, uint8_t tag[4], uint8_t extra[16], size_t*n)
{
  if (!tag || !extra || !n || !cats_utvideo__enc_valid(c))return -1;
  cats_utvideo__tag(c, tag);
  memset(extra, 0, 16);
  extra[3] = 1;
  if (c->format < 2) {
    extra[6] = (uint8_t)(c->format + 1);
    extra[7] = 24;
  } else memcpy(extra + 4, c->format == 2 ? "YV12" : c->format == 3 ? "YUY2" : "YV24", 4);
  if (c->prediction == CATS_UTVIDEO_T2) {
    extra[8] = 2;
    extra[9] = (uint8_t)(c->slices - 1);
    *n = 16;
  } else if (c->depth == 8) {
    cats_utvideo__w32(extra + 8, 4);
    cats_utvideo__w32(extra + 12, 1u | (cats_utvideo__il(c) ? 0x800u : 0u) | ((c->slices - 1u) << 24));
    *n = 16;
  } else *n = 8;
  return 0;
}
static inline int cats_utvideo_config_from_extra(unsigned w, unsigned h, const uint8_t tag[4], const uint8_t*e, size_t n, cats_utvideo_config*out)
{
  if (!tag || !e || !out || tag[0] != 'U' || (tag[1] != 'L' && tag[1] != 'Q' && tag[1] != 'M'))return -1;
  cats_utvideo_config c;
  memset(&c, 0, sizeof(c));
  c.width = w;
  c.height = h;
  c.depth = tag[1] == 'Q' ? 10 : 8;
  if (tag[2] == 'R' && (tag[3] == 'G' || tag[3] == 'A'))c.format = tag[3] == 'A' ? 1 : 0;
  else if ((tag[2] == 'Y' || tag[2] == 'H') && (tag[3] == '0' || tag[3] == '2' || tag[3] == '4')) {
    c.format = tag[3] == '0' ? 2 : tag[3] == '2' ? 3 : 4;
    c.matrix = tag[2] == 'H';
  } else return -1;
  if (tag[1] == 'M') {
    if (n != 16 || e[8] != 2)return -1;
    c.prediction = CATS_UTVIDEO_T2;
    c.slices = (unsigned)e[9] + 1;
    if (!cats_utvideo__t2_valid(&c))return -1;
  } else if (c.depth == 8) {
    if (n != 16 || cats_utvideo__r32(e + 8) != 4)return -1;
    uint32_t f = cats_utvideo__r32(e + 12);
    if ((f & 0xfff7ffu) != 1u)return -1;
    c.slices = (f >> 24) +1;
    if (f & 0x800u)c.prediction = CATS_UTVIDEO_IL_AUTO;
  } else {
    if (n != 8)return -1;
    c.slices = 1;
  }
  if (!cats_utvideo_frame_bytes(&c) || !cats_utvideo__slices(&c, c.slices))return -1;
  *out = c;
  return 0;
}
static inline unsigned cats_utvideo__end(const cats_utvideo_config*c, unsigned plane, unsigned h, unsigned s, unsigned slices)
{
  unsigned y = (unsigned)((uint64_t)h * s / slices);
  unsigned step = c->depth == 8 && c->format == 2 && !plane ? 2u : 1u;
  if (cats_utvideo__il(c))step *= 2;
  return y & ~(step - 1u);
}
static inline unsigned cats_utvideo__sample(const uint8_t*p, size_t i, unsigned depth)
{
  return depth == 8 ? p[i] : cats_utvideo__r16(p + 2 * i);
}
static inline void cats_utvideo__sample_write(uint8_t*p, size_t i, unsigned depth, unsigned v)
{
  if (depth == 8)p[i] = (uint8_t)v;
  else {
    p[2 * i] = (uint8_t)v;
    p[2 * i + 1] = (uint8_t)(v >> 8);
  }
}
static inline size_t cats_utvideo__plane_offset(const cats_utvideo_config*c, unsigned k)
{
  size_t n = 0;
  for (unsigned i = 0; i < k; i++) {
    unsigned w, h;
    cats_utvideo__shape(c, i, &w, &h);
    n += (size_t)w * h;
  }
  return n;
}
static inline int cats_utvideo__load_plane(const uint8_t*p, const cats_utvideo_config*c, unsigned k, uint16_t*dst, size_t n)
{
  unsigned mask = (1u << c->depth) - 1, half = 1u << (c->depth - 1), d = c->depth;
  if (c->format < 2) {
    unsigned ch = cats_utvideo__planes(c), idx = k == 0 ? 1 : k == 1 ? 2 : k == 2 ? 0 : 3;
    for (size_t i = 0; i < n; i++) {
      unsigned a = cats_utvideo__sample(p, i * ch + idx, d), g = cats_utvideo__sample(p, i * ch + 1, d);
      if (a > mask || g > mask)return -1;
      dst[i] = (uint16_t)(k == 1 || k == 2 ? (a - g - half)&mask : a);
    }
  } else {
    size_t off = cats_utvideo__plane_offset(c, k);
    for (size_t i = 0; i < n; i++) {
      unsigned a = cats_utvideo__sample(p, off + i, d);
      if (a > mask)return -1;
      dst[i] = (uint16_t)a;
    }
  }
  return 0;
}
static inline void cats_utvideo__store_plane(uint8_t*p, const cats_utvideo_config*c, unsigned k, const uint16_t*src, size_t n)
{
  unsigned mask = (1u << c->depth) - 1, half = 1u << (c->depth - 1), d = c->depth;
  if (c->format < 2) {
    unsigned ch = cats_utvideo__planes(c), idx = k == 0 ? 1 : k == 1 ? 2 : k == 2 ? 0 : 3;
    for (size_t i = 0; i < n; i++) {
      unsigned a = src[i];
      if (k == 1 || k == 2)a = (a + cats_utvideo__sample(p, i * ch + 1, d) + half)&mask;
      cats_utvideo__sample_write(p, i * ch + idx, d, a);
    }
  } else {
    size_t off = cats_utvideo__plane_offset(c, k);
    for (size_t i = 0; i < n; i++)cats_utvideo__sample_write(p, off + i, d, src[i]);
  }
}
static inline unsigned cats_utvideo__median(unsigned a, unsigned b, unsigned c)
{
  unsigned lo = a < b ? a : b, hi = a > b ? a : b;
  return c < lo ? lo : c > hi ? hi : c;
}
/* Prediction is identical in analysis and reconstruction. Row starts in the
 * median mode follow the continuous left/top-left history after row 2. */
static inline unsigned cats_utvideo__predict(const uint16_t*p, unsigned w, unsigned y, unsigned x, unsigned y0, unsigned mode, unsigned half, unsigned mask)
{
  size_t pos = (size_t)y * w + x;
  if (!mode)return 0;
  if (y == y0 || mode == 1)return pos == (size_t)y0 * w ? half : p[pos - 1];
  unsigned top = p[pos - w];
  if (mode == 2) {
    if (!x)return top;
    return (p[pos - 1] + top - p[pos - w - 1])&mask;
  }
  if (y == y0 + 1 && !x)return top;
  unsigned left = p[pos - 1], tl = p[pos - w - 1];
  return cats_utvideo__median(left, top, (left + top - tl)&mask);
}
/* Interlaced UL treats adjacent row pairs as one logical row, preserving
 * the actual raster order and the continuous predictor across the pair. */
static inline unsigned cats_utvideo__predict_config(const cats_utvideo_config*c, const uint16_t*p, unsigned w, unsigned y, unsigned x, unsigned y0, unsigned mode, unsigned half, unsigned mask)
{
  if (cats_utvideo__il(c))return cats_utvideo__predict(p, 2 * w, y / 2, x + (y % 2) * w, y0 / 2, mode, half, mask);
  return cats_utvideo__predict(p, w, y, x, y0, mode, half, mask);
}
/* Huffman length generation: independent min-heap tree, frequency then node
 * index as deterministic tie-break. For extremely deep trees use a complete
 * balanced active-symbol tree (still valid and bounded by ceil(log2 N)). */
static inline int cats_utvideo__less(const uint64_t*f, unsigned a, unsigned b)
{
  return f[a] < f[b] || (f[a] == f[b] && a < b);
}
static inline void cats_utvideo__push(unsigned*h, unsigned*n, const uint64_t*f, unsigned v)
{
  unsigned j = ++*n;
  while (j > 1 && cats_utvideo__less(f, v, h[j / 2])) {
    h[j] = h[j / 2];
    j /= 2;
  }
  h[j] = v;
}
static inline unsigned cats_utvideo__pop(unsigned*h, unsigned*n, const uint64_t*f)
{
  unsigned v = h[1], z = h[(*n)--], j = 1;
  while (2 * j <= *n) {
    unsigned k = 2 * j;
    if (k + 1 <= *n && cats_utvideo__less(f, h[k + 1], h[k]))k++;
    if (!cats_utvideo__less(f, h[k], z))break;
    h[j] = h[k];
    j = k;
  }
  if (*n)h[j] = z;
  return v;
}
static inline int cats_utvideo__lengths(const uint64_t*counts, unsigned n, uint8_t*len)
{
  uint64_t f[2048];
  unsigned parent[2048], heap[1025], hn = 0, nodes = n, active = 0, last = 0, max = 0;
  memset(parent, 0xff, sizeof(parent));
  memset(len, 255, n);
  for (unsigned i = 0; i < n; i++) {
    f[i] = counts[i];
    if (f[i]) {
      cats_utvideo__push(heap, &hn, f, i);
      active++;
      last = i;
    }
  }
  if (!active)return -1;
  if (active == 1) {
    len[last] = 0;
    return 0;
  }
  while (hn > 1) {
    unsigned a = cats_utvideo__pop(heap, &hn, f), b = cats_utvideo__pop(heap, &hn, f);
    f[nodes] = f[a] + f[b];
    parent[a] = parent[b] = nodes;
    cats_utvideo__push(heap, &hn, f, nodes++);
  }
  for (unsigned i = 0; i < n; i++)if (counts[i]) {
      unsigned k = 0, j = i;
      while (parent[j] != UINT32_MAX) {
        j = parent[j];
        k++;
      }
      if (k > max)max = k;
      len[i] = (uint8_t)(k > 32 ? 32 : k);
    }
  if (max > 32) {
    unsigned lg = 0;
    while ((1u << lg) < active)lg++;
    unsigned shorter = (1u << lg) - active;
    for (unsigned i = 0; i < n; i++)if (counts[i]) {
        len[i] = (uint8_t)(shorter ? lg - 1 : lg);
        if (shorter)shorter--;
      }
  }
  return 0;
}
/* Ut Video canonical ordering: descending code length, descending symbol,
 * increasing left-aligned code. Enforce a complete, non-overlapping tree. */
static inline int cats_utvideo__codes(const uint8_t*len, unsigned n, uint32_t*code, int*single)
{
  unsigned used = 0, zeros = 0;
  *single = -1;
  uint64_t v = 0;
  for (unsigned i = 0; i < n; i++) {
    if (len[i] == 255)continue;
    if (len[i] > 32)return -1;
    used++;
    if (!len[i]) {
      zeros++;
      *single = (int)i;
    }
  }
  if (zeros)return zeros == 1 && used == 1 ? 0 : -1;
  if (used < 2)return -1;
  for (unsigned bits = 32; bits; bits--)for (unsigned j = n; j; j--) {
      unsigned i = j - 1;
      if (len[i] != bits)continue;
      uint64_t step = UINT64_C(1) << (32 - bits);
      if ((v & (step - 1)) || v + step > UINT64_C(0x100000000))return -1;
      code[i] = (uint32_t)(v >> (32 - bits));
      v += step;
    }
  return v == UINT64_C(0x100000000) ? 0 : -1;
}
typedef struct {
  cats_utvideo__buf*b;
  uint32_t word;
  unsigned fill;
} cats_utvideo__bw;
static inline void cats_utvideo__put(cats_utvideo__bw*b, unsigned n, uint32_t v)
{
  /* Pack a MSB-first word; stored little endian (also on big-endian hosts). */
  while (n) {
    unsigned space = 32 - b->fill, k = n < space ? n : space;
    uint32_t x = v >> (n - k);
    if (k < 32)x &= (UINT32_C(1) << k) -1;
    if (k == 32)b->word = x;
    else b->word |= x << (space - k);
    b->fill += k;
    n -= k;
    if (b->fill == 32) {
      cats_utvideo__le(b->b, b->word, 4);
      b->fill = 0;
      b->word = 0;
    }
  }
}
static inline void cats_utvideo__flush(cats_utvideo__bw*b)
{
  if (b->fill)cats_utvideo__le(b->b, b->word, 4);
  b->fill = 0;
  b->word = 0;
}
static inline int cats_utvideo__encode_plane(cats_utvideo__buf*b, const uint8_t*raw, const cats_utvideo_config*c, unsigned plane, unsigned pred)
{
  unsigned w, h;
  cats_utvideo__shape(c, plane, &w, &h);
  size_t n = (size_t)w * h;
  unsigned symbols = 1u << c->depth, mask = symbols - 1;
  uint16_t*p = (uint16_t*)malloc(n * sizeof(*p)),*r = (uint16_t*)malloc(n * sizeof(*r));
  if (!p || !r) {
    free(p);
    free(r);
    return -2;
  }
  if (cats_utvideo__load_plane(raw, c, plane, p, n)) {
    free(p);
    free(r);
    return -1;
  }
  uint64_t counts[1024] = {0};
  unsigned y0 = 0;
  for (unsigned s = 1; s <= c->slices; s++) {
    unsigned y1 = cats_utvideo__end(c, plane, h, s, c->slices);
    for (unsigned y = y0; y < y1; y++)for (unsigned x = 0; x < w; x++) {
        size_t i = (size_t)y * w + x;
        unsigned v = (p[i] - cats_utvideo__predict_config(c, p, w, y, x, y0, pred, symbols / 2, mask))&mask;
        r[i] = (uint16_t)v;
        counts[v]++;
      }
    y0 = y1;
  }
  free(p);
  uint8_t len[1024];
  uint32_t code[1024];
  int single;
  if (cats_utvideo__lengths(counts, symbols, len) || cats_utvideo__codes(len, symbols, code, &single)) {
    free(r);
    return -1;
  }
  if (c->depth == 8)cats_utvideo__bytes(b, len, symbols);
  size_t tab = b->n;
  cats_utvideo__zero(b, 4 * c->slices);
  size_t start = b->n;
  y0 = 0;
  for (unsigned s = 1; s <= c->slices && !b->bad; s++) {
    unsigned y1 = cats_utvideo__end(c, plane, h, s, c->slices);
    if (single < 0) {
      cats_utvideo__bw bw = {b, 0, 0};
      for (size_t i = (size_t)y0 * w; i < (size_t)y1 * w && !b->bad; i++)cats_utvideo__put(&bw, len[r[i]], code[r[i]]);
      cats_utvideo__flush(&bw);
    }
    if (!b->bad)cats_utvideo__w32(b->p + tab + 4 * (s - 1), (uint32_t)(b->n - start));
    y0 = y1;
  }
  if (c->depth == 10)cats_utvideo__bytes(b, len, symbols);
  free(r);
  return b->bad ? -2 : 0;
}
static inline int cats_utvideo__packet(const uint8_t*p, const cats_utvideo_config*c, unsigned pred, uint8_t**out, size_t*bytes)
{
  cats_utvideo__buf b = {NULL, 0, 0, 0};
  uint32_t info = pred << 8;
  if (c->depth == 10)info |= (c->slices - 1u) << 16;
  if (c->depth == 10)cats_utvideo__le(&b, info, 4);
  for (unsigned k = 0; k < cats_utvideo__planes(c); k++) {
    int rc = cats_utvideo__encode_plane(&b, p, c, k, pred);
    if (rc) {
      free(b.p);
      return rc;
    }
  }
  if (c->depth == 8)cats_utvideo__le(&b, info, 4);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  *out = b.p;
  *bytes = b.n;
  return 0;
}
/* T2/UM intra, compression type 2: separate little-endian 3-bit control
 * and packed residual streams. A group of eight zero differences has no
 * payload; otherwise the smallest signed width in 2..8 bits is used.
 * This profile uses naturally aligned rows, so no decoder-specific padding
 * is included. The public legacy config and statistics layouts are intact. */
static inline void cats_utvideo__t2_put(cats_utvideo__buf*b, size_t*bit, unsigned n, unsigned v)
{
  for (unsigned j = 0; j < n && !b->bad; j++) {
    if (!(*bit & 7u))cats_utvideo__zero(b, 1);
    if (b->bad)return;
    b->p[b->n - 1] |= (uint8_t)(((v >> j) & 1u) << (*bit & 7u));
    ++*bit;
  }
}
static inline int cats_utvideo__t2_get(const uint8_t*p, size_t n, size_t*bit, unsigned width, unsigned*v)
{
  unsigned a = 0;
  for (unsigned j = 0; j < width; j++) {
    if (*bit / 8 >= n)return -1;
    a |= ((unsigned)(p[*bit / 8] >> (*bit & 7u)) & 1u) << j;
    ++*bit;
  }
  *v = a;
  return 0;
}
static inline int cats_utvideo__t2_encode(const uint8_t*src, const cats_utvideo_config*c, uint8_t**out, size_t*bytes)
{
  cats_utvideo__buf data = {NULL, 0, 0, 0}, ctl = {NULL, 0, 0, 0}, b = {NULL, 0, 0, 0};
  uint32_t ds[1024], cs[1024];
  unsigned idx = 0;
  int rc = -2;
  for (unsigned k = 0; k < cats_utvideo__planes(c); k++) {
    unsigned w, h;
    cats_utvideo__shape(c, k, &w, &h);
    size_t count = (size_t)w * h;
    uint16_t*p = (uint16_t*)malloc(count * sizeof(*p));
    if (!p)goto done;
    if (cats_utvideo__load_plane(src, c, k, p, count)) {
      free(p);
      rc = -1;
      goto done;
    }
    unsigned y0 = 0;
    for (unsigned s = 1; s <= c->slices; s++) {
      unsigned y1 = cats_utvideo__end(c, k, h, s, c->slices);
      size_t d0 = data.n, c0 = ctl.n, db = 0, cb = 0;
      for (unsigned y = y0; y < y1; y++)for (unsigned x = 0; x < w; x += 8) {
          int diff[8];
          unsigned width = 0;
          for (unsigned i = 0; i < 8; i++) {
            unsigned z = (p[(size_t)y * w + x + i] - cats_utvideo__predict(p, w, y, x + i, y0, 2, 128, 255)) & 255u;
            diff[i] = z >= 128 ? (int)z - 256 : (int)z;
            if (diff[i]) {
              unsigned m = 2;
              while (diff[i] < -(1 << (m - 1)) || diff[i] >= (1 << (m - 1)))m++;
              if (m > width)width = m;
            }
          }
          cats_utvideo__t2_put(&ctl, &cb, 3, width ? width - 1 : 0);
          if (width)for (unsigned i = 0; i < 8; i++)cats_utvideo__t2_put(&data, &db, width, (unsigned)(diff[i] + (1 << (width - 1))));
        }
      if (data.bad || ctl.bad) {
        free(p);
        goto done;
      }
      ds[idx] = (uint32_t)(data.n - d0);
      cs[idx] = (uint32_t)(ctl.n - c0);
      idx++;
      y0 = y1;
    }
    free(p);
  }
  if (data.n > UINT32_MAX - ctl.n)goto done;
  cats_utvideo__le(&b, 1, 4);
  cats_utvideo__le(&b, (uint32_t)(data.n + ctl.n), 4);
  cats_utvideo__bytes(&b, data.p, data.n);
  cats_utvideo__bytes(&b, ctl.p, ctl.n);
  cats_utvideo__le(&b, (uint32_t)ctl.n, 4);
  for (unsigned i = 0; i < idx; i++)cats_utvideo__le(&b, ds[i], 4);
  for (unsigned i = 0; i < idx; i++)cats_utvideo__le(&b, cs[i], 4);
  if (b.bad)goto done;
  *out = b.p;
  *bytes = b.n;
  b.p = NULL;
  rc = 0;
done: free(b.p);
  free(data.p);
  free(ctl.p);
  return rc;
}
static inline int cats_utvideo__t2_decode(const uint8_t*src, size_t n, const cats_utvideo_config*c, uint8_t**out, size_t*bytes)
{
  size_t raw = cats_utvideo_frame_bytes(c);
  unsigned entries = cats_utvideo__planes(c) * c->slices;
  if (!cats_utvideo__t2_valid(c) || n < 12 || cats_utvideo__r32(src) != 1)return -1;
  size_t off = cats_utvideo__r32(src + 4), table = 4 + 8 * (size_t)entries;
  if (off > n - 8 || n - 8 - off != table)return -1;
  const uint8_t*t = src + 8 + off;
  size_t cn = cats_utvideo__r32(t);
  if (cn > off)return -1;
  size_t dn = off - cn, dp = 0, cp = 0;
  const uint8_t*d = src + 8,*ctrl = d + dn;
  uint8_t*q = (uint8_t*)malloc(raw);
  if (!q)return -2;
  int rc = -1;
  unsigned idx = 0;
  for (unsigned k = 0; k < cats_utvideo__planes(c); k++) {
    unsigned w, h;
    cats_utvideo__shape(c, k, &w, &h);
    size_t count = (size_t)w * h;
    uint16_t*p = (uint16_t*)malloc(count * sizeof(*p));
    if (!p) {
      rc = -2;
      goto fail;
    }
    unsigned y0 = 0;
    for (unsigned s = 1; s <= c->slices; s++, idx++) {
      size_t nb = cats_utvideo__r32(t + 4 + 4 * idx), nc = cats_utvideo__r32(t + 4 + 4 * (entries + idx));
      if (nb > dn - dp || nc > cn - cp) {
        free(p);
        goto fail;
      }
      unsigned y1 = cats_utvideo__end(c, k, h, s, c->slices);
      size_t db = 0, cb = 0, groups = (size_t)(y1 - y0) * w / 8;
      if (nc != (groups * 3 + 7) / 8) {
        free(p);
        goto fail;
      }
      for (unsigned y = y0; y < y1; y++)for (unsigned x = 0; x < w; x += 8) {
          unsigned mode;
          if (cats_utvideo__t2_get(ctrl + cp, nc, &cb, 3, &mode)) {
            free(p);
            goto fail;
          }
          for (unsigned i = 0; i < 8; i++) {
            unsigned v = 0;
            if (mode) {
              if (cats_utvideo__t2_get(d + dp, nb, &db, mode + 1, &v)) {
                free(p);
                goto fail;
              }
              v -= 1u << mode;
            }
            p[(size_t)y * w + x + i] = (uint16_t)((v + cats_utvideo__predict(p, w, y, x + i, y0, 2, 128, 255)) & 255u);
          }
        }
      if ((db + 7) / 8 != nb) {
        free(p);
        goto fail;
      }
      dp += nb;
      cp += nc;
      y0 = y1;
    }
    cats_utvideo__store_plane(q, c, k, p, count);
    free(p);
  }
  if (dp != dn || cp != cn)goto fail;
  *out = q;
  *bytes = raw;
  return 0;
fail: free(q);
  return rc;
}

static inline int cats_utvideo_encode_packet(const uint8_t*p, size_t n, const cats_utvideo_config*c, uint8_t**out, size_t*bytes, unsigned*selected)
{
  if (!p || !out || !bytes || !cats_utvideo__enc_valid(c) || n != cats_utvideo_frame_bytes(c))return -1;
  if (c->prediction == CATS_UTVIDEO_T2) {
    int rc = cats_utvideo__t2_encode(p, c, out, bytes);
    if (!rc && selected) * selected = CATS_UTVIDEO_GRADIENT;
    return rc;
  }
  uint8_t*best = NULL;
  size_t bn = 0;
  unsigned mode = cats_utvideo__il(c) ? c->prediction - 8 : c->prediction;
  unsigned bp = 0, first = mode == 4 ? 0 : mode, last = mode == 4 ? (c->depth == 10 ? 1 : 3) : mode;
  for (unsigned pred = first; pred <= last; pred++) {
    uint8_t*a = NULL;
    size_t an = 0;
    int rc = cats_utvideo__packet(p, c, pred, &a, &an);
    if (rc) {
      free(best);
      return rc;
    }
    if (!best || an < bn) {
      free(best);
      best = a;
      bn = an;
      bp = pred;
    } else free(a);
  }
  *out = best;
  *bytes = bn;
  if (selected) * selected = bp;
  return 0;
}
/* Decoder builds a bounded binary prefix tree. Internal nodes 0..1022,
 * leaves represented by 1024+symbol. Missing child = -1. */
typedef struct {
  int child[1024][2];
  unsigned nodes;
} cats_utvideo__tree;
static inline int cats_utvideo__tree_build(cats_utvideo__tree*t, const uint8_t*len, unsigned n, int*single)
{
  uint32_t code[1024];
  if (cats_utvideo__codes(len, n, code, single))return -1;
  memset(t->child, 0xff, sizeof(t->child));
  t->nodes = 1;
  if (*single >= 0)return 0;
  for (unsigned i = 0; i < n; i++)if (len[i] != 255) {
      unsigned node = 0;
      for (unsigned j = len[i]; j; j--) {
        unsigned bit = (code[i] >> (j - 1)) & 1;
        int *v = &t->child[node][bit];
        if (j == 1) {
          if (*v != -1)return -1;
          *v = (int)(1024 + i);
        } else {
          if (*v < 0) {
            if (t->nodes >= 1024)return -1;
            *v = (int)t->nodes++;
          }
          if (*v >= 1024)return -1;
          node = (unsigned) * v;
        }
      }
    }
  return 0;
}
static inline int cats_utvideo__get_symbol(const cats_utvideo__tree*t, const uint8_t*p, size_t n, size_t*pos, unsigned*sym)
{
  unsigned node = 0;
  for (unsigned j = 0; j < 32; j++) {
    if (*pos / 8 >= n)return -1;
    size_t i = *pos;
    unsigned bit = (p[(i / 32) * 4 + 3 - (i / 8) % 4] >> (7 - i % 8)) & 1;
    (*pos)++;
    int a = t->child[node][bit];
    if (a < 0)return -1;
    if (a >= 1024) {
      *sym = (unsigned)(a - 1024);
      return 0;
    }
    node = (unsigned)a;
  }
  return -1;
}
static inline int cats_utvideo__decode_plane(const uint8_t*data, size_t size, size_t*pos, const cats_utvideo_config*c, unsigned plane, unsigned slices, unsigned pred, uint8_t*out)
{
  unsigned w, h;
  cats_utvideo__shape(c, plane, &w, &h);
  unsigned symbols = 1u << c->depth, mask = symbols - 1;
  size_t off = *pos, head = 4 * slices + (c->depth == 8 ? symbols : 0), tail = c->depth == 10 ? symbols : 0;
  if (off > size || head + tail > size - off)return -1;
  const uint8_t*tab = data + off + (c->depth == 8 ? symbols : 0),*bits = data + off + head;
  uint32_t end = cats_utvideo__r32(tab + 4 * (slices - 1));
  if (end > size - off - head - tail)return -1;
  const uint8_t*len = c->depth == 8 ? data + off : bits + end;
  cats_utvideo__tree t;
  int single;
  if (cats_utvideo__tree_build(&t, len, symbols, &single))return -1;
  size_t count = (size_t)w * h;
  uint16_t*p = (uint16_t*)malloc(count * sizeof(*p));
  if (!p)return -2;
  uint32_t prev = 0;
  unsigned y0 = 0;
  for (unsigned s = 1; s <= slices; s++) {
    uint32_t next = cats_utvideo__r32(tab + 4 * (s - 1));
    if (next < prev || next > end || ((next - prev) & 3) || (single >= 0 && next != prev)) {
      free(p);
      return -1;
    }
    unsigned y1 = cats_utvideo__end(c, plane, h, s, slices);
    size_t bitpos = 0;
    size_t nb = next - prev;
    for (unsigned y = y0; y < y1; y++)for (unsigned x = 0; x < w; x++) {
        unsigned sym;
        if (single >= 0)sym = (unsigned)single;
        else if (cats_utvideo__get_symbol(&t, bits + prev, nb, &bitpos, &sym)) {
          free(p);
          return -1;
        }
        p[(size_t)y * w + x] = (uint16_t)((sym + cats_utvideo__predict_config(c, p, w, y, x, y0, pred, symbols / 2, mask))&mask);
      }
    if (single < 0 && nb - (bitpos / 8) > 4) {
      free(p);
      return -1;
    }
    prev = next;
    y0 = y1;
  }
  cats_utvideo__store_plane(out, c, plane, p, count);
  free(p);
  *pos = off + head + end + tail;
  return 0;
}
static inline int cats_utvideo_decode_packet(const uint8_t*p, size_t n, const cats_utvideo_config*c, uint8_t**out, size_t*bytes)
{
  size_t raw = cats_utvideo_frame_bytes(c);
  if (!p || !out || !bytes || !raw || n < 4 || n > SIZE_MAX / 8)return -1;
  if (c->prediction == CATS_UTVIDEO_T2)return cats_utvideo__t2_decode(p, n, c, out, bytes);
  if (cats_utvideo__il(c) && c->depth != 8)return -1;
  unsigned slices = c->slices, pred;
  uint32_t info = cats_utvideo__r32(c->depth == 8 ? p + n - 4 : p);
  pred = (info >> 8) & 3;
  if (c->depth == 10) {
    slices = ((info >> 16) & 255) +1;
    if (pred > 1)return -1;
  }
  if (!cats_utvideo__slices(c, slices))return -1;
  size_t pos = c->depth == 10 ? 4 : 0, limit = c->depth == 10 ? n : n - 4;
  uint8_t*q = (uint8_t*)malloc(raw);
  if (!q)return -2;
  for (unsigned k = 0; k < cats_utvideo__planes(c); k++) {
    int rc = cats_utvideo__decode_plane(p, limit, &pos, c, k, slices, pred, q);
    if (rc) {
      free(q);
      return rc;
    }
  }
  if (pos != limit) {
    free(q);
    return -1;
  }
  *out = q;
  *bytes = raw;
  return 0;
}
/* Single-RIFF, one video stream, indexed AVI writer. No OpenDML >4GB. */
static inline size_t cats_utvideo__chunk(cats_utvideo__buf*b, const char*id)
{
  cats_utvideo__bytes(b, id, 4);
  size_t at = b->n;
  cats_utvideo__zero(b, 4);
  return at;
}
static inline size_t cats_utvideo__list(cats_utvideo__buf*b, const char*id)
{
  size_t at = cats_utvideo__chunk(b, "LIST");
  cats_utvideo__bytes(b, id, 4);
  return at;
}
static inline void cats_utvideo__close(cats_utvideo__buf*b, size_t at)
{
  if (b->bad)return;
  size_t n = b->n - at - 4;
  if (n > UINT32_MAX) {
    b->bad = 1;
    return;
  }
  cats_utvideo__w32(b->p + at, (uint32_t)n);
  if (n & 1)cats_utvideo__zero(b, 1);
}
static inline void cats_utvideo__patch(cats_utvideo__buf*b, size_t at, uint32_t v)
{
  if (!b->bad)cats_utvideo__w32(b->p + at, v);
}
static inline int cats_utvideo_encode_avi(const uint8_t*p, size_t n, const cats_utvideo_config*c, uint8_t**out, size_t*bytes, cats_utvideo_stats*stats)
{
  if (!p || !out || !bytes || !cats_utvideo__enc_valid(c) || !c->fps_num || !c->fps_den)return -1;
  size_t raw = cats_utvideo_frame_bytes(c);
  if (!n || n % raw || n > CATS_UTVIDEO_RAW_LIMIT)return -1;
  uint32_t frames = (uint32_t)(n / raw);
  uint64_t us = (UINT64_C(1000000) * c->fps_den + c->fps_num / 2) / c->fps_num;
  if (!us || us > UINT32_MAX)return -1;
  uint8_t tag[4], extra[16];
  size_t en;
  if (cats_utvideo_extradata(c, tag, extra, &en))return -1;
  cats_utvideo__buf b = {NULL, 0, 0, 0}, idx = {NULL, 0, 0, 0};
  cats_utvideo_stats st;
  memset(&st, 0, sizeof(st));
  uint32_t largest = 0;
  size_t riff = cats_utvideo__chunk(&b, "RIFF");
  cats_utvideo__bytes(&b, "AVI ", 4);
  size_t hd = cats_utvideo__list(&b, "hdrl"), avih = cats_utvideo__chunk(&b, "avih");
  cats_utvideo__le(&b, (uint32_t)us, 4);
  cats_utvideo__zero(&b, 8);
  cats_utvideo__le(&b, 0x10, 4);
  cats_utvideo__le(&b, frames, 4);
  cats_utvideo__zero(&b, 4);
  cats_utvideo__le(&b, 1, 4);
  size_t ab = b.n;
  cats_utvideo__zero(&b, 4);
  cats_utvideo__le(&b, c->width, 4);
  cats_utvideo__le(&b, c->height, 4);
  cats_utvideo__zero(&b, 16);
  cats_utvideo__close(&b, avih);
  size_t sl = cats_utvideo__list(&b, "strl"), sh = cats_utvideo__chunk(&b, "strh");
  cats_utvideo__bytes(&b, "vids", 4);
  cats_utvideo__bytes(&b, tag, 4);
  cats_utvideo__zero(&b, 12);
  cats_utvideo__le(&b, c->fps_den, 4);
  cats_utvideo__le(&b, c->fps_num, 4);
  cats_utvideo__zero(&b, 4);
  cats_utvideo__le(&b, frames, 4);
  size_t sb = b.n;
  cats_utvideo__zero(&b, 4);
  cats_utvideo__le(&b, UINT32_MAX, 4);
  cats_utvideo__zero(&b, 8);
  cats_utvideo__le(&b, c->width, 2);
  cats_utvideo__le(&b, c->height, 2);
  cats_utvideo__close(&b, sh);
  size_t sf = cats_utvideo__chunk(&b, "strf");
  cats_utvideo__le(&b, (uint32_t)(40 + en), 4);
  cats_utvideo__le(&b, c->width, 4);
  cats_utvideo__le(&b, c->height, 4);
  cats_utvideo__le(&b, 1, 2);
  cats_utvideo__le(&b, c->format == 1 ? 32 : 24, 2);
  cats_utvideo__bytes(&b, tag, 4);
  cats_utvideo__le(&b, (uint32_t)raw, 4);
  cats_utvideo__zero(&b, 16);
  cats_utvideo__bytes(&b, extra, en);
  cats_utvideo__close(&b, sf);
  cats_utvideo__close(&b, sl);
  cats_utvideo__close(&b, hd);
  size_t movi = cats_utvideo__list(&b, "movi");
  for (unsigned f = 0; f < frames && !b.bad && !idx.bad; f++) {
    uint8_t*q = NULL;
    size_t qn;
    unsigned sel;
    int rc = cats_utvideo_encode_packet(p + (size_t)f * raw, raw, c, &q, &qn, &sel);
    if (rc) {
      free(b.p);
      free(idx.p);
      return rc;
    }
    uint32_t rel = (uint32_t)(b.n - movi - 4);
    size_t ck = cats_utvideo__chunk(&b, "00dc");
    cats_utvideo__bytes(&b, q, qn);
    free(q);
    cats_utvideo__close(&b, ck);
    cats_utvideo__bytes(&idx, "00dc", 4);
    cats_utvideo__le(&idx, 0x10, 4);
    cats_utvideo__le(&idx, rel, 4);
    cats_utvideo__le(&idx, (uint32_t)qn, 4);
    if (qn > largest)largest = (uint32_t)qn;
    st.prediction_frames[sel]++;
  }
  cats_utvideo__close(&b, movi);
  size_t ix = cats_utvideo__chunk(&b, "idx1");
  cats_utvideo__bytes(&b, idx.p, idx.n);
  cats_utvideo__close(&b, ix);
  cats_utvideo__close(&b, riff);
  cats_utvideo__patch(&b, ab, largest);
  cats_utvideo__patch(&b, sb, largest);
  free(idx.p);
  if (b.bad || idx.bad) {
    free(b.p);
    return -2;
  }
  st.frames = frames;
  st.bytes = b.n;
  *out = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  return 0;
}
/* Native AVI reader: one Ut Video track, other streams ignored. LIST rec
 * is supported, bounded depth; no OpenDML, interlace, packed UM or audio.
 */
typedef struct {
  const uint8_t*p;
  size_t n, pos;
} cats_utvideo__in;
static inline int cats_utvideo__id(const uint8_t*p, const char*s)
{
  return !memcmp(p, s, 4);
}
static inline int cats_utvideo__read(cats_utvideo__in*r, const uint8_t**id, cats_utvideo__in*chunk)
{
  if (r->pos > r->n || r->n - r->pos < 8)return -1;
  const uint8_t*q = r->p + r->pos;
  size_t n = cats_utvideo__r32(q + 4);
  if (n > r->n - r->pos - 8 || (n & 1) > r->n - r->pos - 8 - n)return -1;
  *id = q;
  chunk->p = q + 8;
  chunk->n = n;
  chunk->pos = 0;
  r->pos += 8 + n + (n & 1);
  return 0;
}
static inline int cats_utvideo__track(cats_utvideo__in r, cats_utvideo_config*c)
{
  const uint8_t*id,*sf = NULL,*sh = NULL;
  size_t sn = 0;
  while (r.pos < r.n) {
    cats_utvideo__in b;
    if (cats_utvideo__read(&r, &id, &b))return -1;
    if (cats_utvideo__id(id, "strh") && b.n >= 56)sh = b.p;
    else if (cats_utvideo__id(id, "strf")) {
      sf = b.p;
      sn = b.n;
    }
  }
  if (!sh || !cats_utvideo__id(sh, "vids"))return 1;
  if (!sf || sn < 40 || cats_utvideo__r32(sf) < 40 || cats_utvideo__r32(sf) > sn)return -1;
  if (sf[16] != 'U' || (sf[17] != 'L' && sf[17] != 'Q' && sf[17] != 'M'))return 1;
  if (cats_utvideo_config_from_extra(cats_utvideo__r32(sf + 4), cats_utvideo__r32(sf + 8), sf + 16, sf + 40, sn - 40, c))return -1;
  c->fps_num = cats_utvideo__r32(sh + 24);
  c->fps_den = cats_utvideo__r32(sh + 20);
  return 0;
}
static inline int cats_utvideo__avi_tracks(cats_utvideo__in r, cats_utvideo_config*c, unsigned*stream)
{
  const uint8_t*id;
  unsigned tracks = 0, found = 0;
  while (r.pos < r.n) {
    cats_utvideo__in b;
    if (cats_utvideo__read(&r, &id, &b))return -1;
    if (cats_utvideo__id(id, "LIST") && b.n >= 4 && cats_utvideo__id(b.p, "strl")) {
      cats_utvideo_config a;
      b.pos = 4;
      int rc = cats_utvideo__track(b, &a);
      if (rc < 0)return -1;
      if (!rc) {
        if (found || tracks > 99)return -1;
        *c = a;
        *stream = tracks;
        found = 1;
      }
      tracks++;
    }
  }
  return found ? 0 : -1;
}
static inline int cats_utvideo__avi_frames(cats_utvideo__in r, const cats_utvideo_config*c, unsigned stream, size_t max, cats_utvideo__buf*out, size_t*frames, unsigned depth)
{
  if (depth > 8)return -1;
  const uint8_t*id;
  size_t raw = cats_utvideo_frame_bytes(c);
  while (r.pos < r.n) {
    cats_utvideo__in b;
    if (cats_utvideo__read(&r, &id, &b))return -1;
    if (cats_utvideo__id(id, "LIST") && b.n >= 4 && cats_utvideo__id(b.p, "rec ")) {
      b.pos = 4;
      int rc = cats_utvideo__avi_frames(b, c, stream, max, out, frames, depth + 1);
      if (rc)return rc;
    } else if (id[0] == '0' + stream / 10 && id[1] == '0' + stream % 10 && id[2] == 'd' && (id[3] == 'c' || id[3] == 'b')) {
      if (out->n > max || raw > max - out->n)return -3;
      uint8_t*q = NULL;
      size_t qn;
      int rc = cats_utvideo_decode_packet(b.p, b.n, c, &q, &qn);
      if (rc)return rc;
      cats_utvideo__bytes(out, q, qn);
      free(q);
      if (out->bad)return -2;
      (*frames)++;
    }
  }
  return 0;
}
static inline int cats_utvideo_decode_avi(const uint8_t*p, size_t n, size_t max, uint8_t**out, size_t*bytes, size_t*frames, cats_utvideo_config*config)
{
  if (!p || !out || !bytes || !frames || !max || n < 12 || !cats_utvideo__id(p, "RIFF") || !cats_utvideo__id(p + 8, "AVI "))return -1;
  size_t rn = cats_utvideo__r32(p + 4);
  if (rn < 4 || rn != n - 8)return -1;
  cats_utvideo__in r = {p + 8, rn, 4};
  const uint8_t*id;
  cats_utvideo_config c;
  unsigned stream = 0, found = 0;
  while (r.pos < r.n) {
    cats_utvideo__in b;
    if (cats_utvideo__read(&r, &id, &b))return -1;
    if (cats_utvideo__id(id, "LIST") && b.n >= 4 && cats_utvideo__id(b.p, "hdrl")) {
      b.pos = 4;
      if (found || cats_utvideo__avi_tracks(b, &c, &stream))return -1;
      found = 1;
    }
  }
  if (!found)return -1;
  cats_utvideo__buf raw = {NULL, 0, 0, 0};
  size_t nf = 0;
  r.pos = 4;
  while (r.pos < r.n) {
    cats_utvideo__in b;
    if (cats_utvideo__read(&r, &id, &b)) {
      free(raw.p);
      return -1;
    }
    if (cats_utvideo__id(id, "LIST") && b.n >= 4 && cats_utvideo__id(b.p, "movi")) {
      b.pos = 4;
      int rc = cats_utvideo__avi_frames(b, &c, stream, max, &raw, &nf, 0);
      if (rc) {
        free(raw.p);
        return rc;
      }
    }
  }
  if (!nf) {
    free(raw.p);
    return -1;
  }
  *out = raw.p;
  *bytes = raw.n;
  *frames = nf;
  if (config) * config = c;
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
#ifndef CATS_UTVIDEO_API_V1
#define CATS_UTVIDEO_API_V1

/* Ut Video in AVI, lossless. The native AVI API returns packed RGB(A) pixels. */
static inline int cats_utvideo_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_utvideo_config c;
  uint8_t *raw = NULL;
  size_t bytes = 0, frames = 0, i, fb, rb;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 12 || memcmp(src, "RIFF", 4) || memcmp(src + 8, "AVI ", 4)) {
    return CATS_ERR_FORMAT;
  }
  memset(&c, 0, sizeof c);
  if (cats_utvideo_decode_avi(src, n, (size_t)1 << 20, &raw, &bytes, &frames, &c) || !frames) {
    free(raw);
    return CATS_ERR_DECODE;
  }
  rb = bytes / frames;
  fb = (size_t)c.width * c.height * 4;
  out->rgba = (uint8_t *)malloc(frames * fb + 4);
  if (!out->rgba) {
    free(raw);
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < frames; i++) {
    const uint8_t *f = raw + i * rb;
    uint8_t *o = out->rgba + i * fb;
    size_t k;
    if (c.format == CATS_UTVIDEO_RGB || c.format == CATS_UTVIDEO_RGBA) {
      unsigned bpp = c.format == CATS_UTVIDEO_RGBA ? 4 : 3;
      for (k = 0; k < (size_t)c.width * c.height; k++) {
        o[k * 4] = f[k * bpp];
        o[k * 4 + 1] = f[k * bpp + 1];
        o[k * 4 + 2] = f[k * bpp + 2];
        o[k * 4 + 3] = bpp == 4 ? f[k * bpp + 3] : 255;
      }
    } else if (c.format == CATS_UTVIDEO_YUV422 || c.format == CATS_UTVIDEO_YUV420 || c.format == CATS_UTVIDEO_YUV444) {
      cats__planar_to_rgba(f, c.width, c.height, c.format == CATS_UTVIDEO_YUV444 ? 1 : 2, c.format == CATS_UTVIDEO_YUV420 ? 2 : 1, o);
    } else {
      free(raw);
      cats_video_free(out);
      return CATS_ERR_UNSUPPORTED;
    }
  }
  free(raw);
  out->width = c.width;
  out->height = c.height;
  out->fps_num = c.fps_num ? c.fps_num : 30;
  out->fps_den = c.fps_den ? c.fps_den : 1;
  out->frames = frames;
  return CATS_OK;
}
static inline int cats_utvideo_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_utvideo_config c;
  cats_utvideo_stats st;
  size_t i, k, px, bpp = 3, fb;
  int alpha = 0, rc;
  uint8_t *raw;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height || !in->frames) {
    return CATS_ERR_ARG;
  }
  px = (size_t)in->width * in->height;
  fb = px * 4;
  for (i = 0; i < in->frames * px && !alpha; i++) {
    alpha = in->rgba[i * 4 + 3] != 255;
  }
  bpp = alpha ? 4 : 3;
  raw = (uint8_t *)malloc(in->frames * px * bpp + 4);
  if (!raw) {
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < in->frames; i++) {
    for (k = 0; k < px; k++) {
      const uint8_t *p = in->rgba + i * fb + k * 4;
      uint8_t *o = raw + (i * px + k) * bpp;
      o[0] = p[0];
      o[1] = p[1];
      o[2] = p[2];
      if (alpha) {
        o[3] = p[3];
      }
    }
  }
  memset(&c, 0, sizeof c);
  c.width = in->width;
  c.height = in->height;
  c.format = alpha ? CATS_UTVIDEO_RGBA : CATS_UTVIDEO_RGB;
  c.depth = 8;
  c.slices = 1;
  c.prediction = CATS_UTVIDEO_AUTO;
  c.fps_num = in->fps_num ? in->fps_num : 30;
  c.fps_den = in->fps_den ? in->fps_den : 1;
  rc = cats_utvideo_encode_avi(raw, in->frames * px * bpp, &c, out, out_n, &st);
  free(raw);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_UTVIDEO_API_V1 */

/* ==== cats common API (end) ==== */
