/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_huffyuv.h - standalone HuffYUV v2 (HFYU) and FFVHUFF v2/v3 (FFVH).
 * v1411. New C99 implementation; wire-format interoperability checked against
 * the public HuffYUV description.
 *
 * Basic usage:
 *	#include "cats_huffyuv.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_huffyuv_encode_packet()
 *	//   cats_huffyuv_decode_packet()
 *	//   cats_huffyuv_encode_avi()
 *	//   cats_huffyuv_decode_avi()
 */
#ifndef CATS_HUFFYUV_H
#define CATS_HUFFYUV_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { CATS_HUFFYUV_RGB = 0, CATS_HUFFYUV_RGBA = 1, CATS_HUFFYUV_YUV422 = 2,
       CATS_HUFFYUV_YUV420 = 3, CATS_HUFFYUV_YUV444 = 4, CATS_HUFFYUV_YUV411 = 5,
       CATS_HUFFYUV_YUV410 = 6, CATS_HUFFYUV_YUV440 = 7, CATS_HUFFYUV_GRAY = 8,
       CATS_HUFFYUV_GBR = 9, CATS_HUFFYUV_GBRA = 10, CATS_HUFFYUV_YUVA420 = 11,
       CATS_HUFFYUV_YUVA422 = 12, CATS_HUFFYUV_YUVA444 = 13
     };
enum { CATS_HUFFYUV_LEFT = 0, CATS_HUFFYUV_PLANE = 1, CATS_HUFFYUV_MEDIAN = 2, CATS_HUFFYUV_AUTO = 3 };
/* RGB(A) packed, GBR(A) planar in G/B/R/A order, other planar in Y/U/V/A order.
 * >8 bit: right-aligned unsigned little-endian words. HFYU variant=0, FFVH=1.
 * AVI-only options: predictor=3, decorrelate=2, context=2 select by exact size.
 * interlaced=1 uses a two-row reference distance (not field reordering).
 * Allocated outputs are malloc-owned. On error no output parameter is changed.
 */
typedef struct {
  unsigned width, height, format, depth, variant, predictor, decorrelate, context, interlaced, fps_num, fps_den;
} cats_huffyuv_config;
typedef struct {
  size_t frames, bytes, candidates;
  unsigned predictor, decorrelate, context;
} cats_huffyuv_stats;
#define CATS_HUFFYUV_RAW_LIMIT ((size_t)128*1024*1024)
#define CATS_HUFFYUV_MAX_SYMS 16384u
#define CATS_HUFFYUV_FILE_LIMIT ((size_t)512*1024*1024)
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_hyuv__buf;
static inline uint32_t cats_hyuv__r32(const uint8_t*p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline unsigned cats_hyuv__r16(const uint8_t*p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8);
}
static inline void cats_hyuv__w32(uint8_t*p, uint32_t v)
{
  for (unsigned i = 0; i < 4; i++)p[i] = (uint8_t)(v >> (8 * i));
}
static inline int cats_hyuv__reserve(cats_hyuv__buf*b, size_t n)
{
  if (b->bad || b->n > CATS_HUFFYUV_FILE_LIMIT || n > CATS_HUFFYUV_FILE_LIMIT - b->n) {
    b->bad = 1;
    return -1;
  }
  size_t need = b->n + n;
  if (need > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    while (cap < need) {
      if (cap > CATS_HUFFYUV_FILE_LIMIT / 2) {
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
static inline void cats_hyuv__bytes(cats_hyuv__buf*b, const void*p, size_t n)
{
  if (cats_hyuv__reserve(b, n))return;
  if (n)memcpy(b->p + b->n, p, n);
  b->n += n;
}
static inline void cats_hyuv__zero(cats_hyuv__buf*b, size_t n)
{
  if (cats_hyuv__reserve(b, n))return;
  if (n)memset(b->p + b->n, 0, n);
  b->n += n;
}
static inline void cats_hyuv__le(cats_hyuv__buf*b, uint32_t v, unsigned n)
{
  uint8_t a[4];
  cats_hyuv__w32(a, v);
  cats_hyuv__bytes(b, a, n);
}
static inline unsigned cats_hyuv__alpha(unsigned f)
{
  return f == 1 || f == 10 || f >= 11;
}
static inline unsigned cats_hyuv__planes(unsigned f)
{
  return f == 8 ? 1 : 3 + cats_hyuv__alpha(f);
}
static inline unsigned cats_hyuv__hs(unsigned f)
{
  return f == 5 || f == 6 ? 2 : f == 2 || f == 3 || f == 11 || f == 12 ? 1 : 0;
}
static inline unsigned cats_hyuv__vs(unsigned f)
{
  return f == 6 ? 2 : f == 3 || f == 7 || f == 11 ? 1 : 0;
}
static inline unsigned cats_hyuv__v3(const cats_huffyuv_config*c)
{
  return c->format >= 4 || c->depth > 8;
}
static inline unsigned cats_hyuv__ns(const cats_huffyuv_config*c)
{
  return 1u << (c->depth == 16 ? 14 : c->depth);
}
static inline unsigned cats_hyuv__nt(const cats_huffyuv_config*c)
{
  return cats_hyuv__v3(c) ? cats_hyuv__planes(c->format) : 3;
}
static inline unsigned cats_hyuv__bpp(const cats_huffyuv_config*c)
{
  return cats_hyuv__v3(c) ? 24 : c->format == 0 ? 24 : c->format == 1 ? 32 : c->format == 2 ? 16 : 12;
}
static inline void cats_hyuv__shape(const cats_huffyuv_config*c, unsigned k, unsigned*w, unsigned*h)
{
  *w = c->width;
  *h = c->height;
  if (k == 1 || k == 2) {
    *w >>= cats_hyuv__hs(c->format);
    *h >>= cats_hyuv__vs(c->format);
  }
}
static inline size_t cats_huffyuv_frame_bytes(const cats_huffyuv_config*c)
{
  if (!c || !c->width || !c->height || c->width > 16384 || c->height > 16384 || c->format > 13 || c->variant > 1 ||
      (c->depth != 8 && c->depth != 9 && c->depth != 10 && c->depth != 12 && c->depth != 14 && c->depth != 16) ||
      (!c->variant && (c->format > 2 || c->depth != 8)) || (c->format < 2 && c->depth != 8) ||
      ((c->format == 5 || c->format == 6 || c->format == 7 || c->format == 10) && c->depth != 8) ||
      (c->format == 8 && c->depth != 8 && c->depth != 16) || (c->format >= 11 && c->depth != 8 && c->depth != 9 && c->depth != 10 && c->depth != 16) ||
      (c->width & ((1u << cats_hyuv__hs(c->format))-1))||(c->height & ((1u << cats_hyuv__vs(c->format)) - 1)))return 0;
  size_t n = 0;
  for (unsigned k = 0; k < cats_hyuv__planes(c->format); k++) {
    unsigned w, h;
    cats_hyuv__shape(c, k, &w, &h);
    n += (size_t)w * h;
  }
  unsigned b = c->depth == 8 ? 1 : 2;
  if (n > CATS_HUFFYUV_RAW_LIMIT / b)return 0;
  return n * b;
}
static inline int cats_hyuv__fixed(const cats_huffyuv_config*c)
{
  if (!cats_huffyuv_frame_bytes(c) || c->predictor > 2 || c->decorrelate > 1 || c->context > 1 || c->interlaced > 1 ||
      (c->decorrelate && c->format > 1) || (c->context && !c->variant))return 0;
  if (!cats_hyuv__v3(c)) {
    if (c->format < 2 && c->predictor == 2)return 0;
    if (c->format == 2 && c->predictor == 2 && (c->width < 4 || c->height < 2 + c->interlaced))return 0;
    if (c->format == 3 && (c->predictor == 2 || c->interlaced))return 0;
  }
  return 1;
}
/* Reverse canonical prefix codes: longer words are assigned first. */
typedef struct {
  uint8_t *len;
  uint32_t *code;
  uint16_t *sym;
  uint32_t first[32], count[32], offset[32];
  uint16_t fast[1024];
  uint8_t fastlen[1024];
} cats_hyuv__table;
typedef struct {
  cats_hyuv__table t[4];
  unsigned nt, ns;
} cats_hyuv__tables;
static inline void cats_hyuv__tables_free(cats_hyuv__tables*t)
{
  for (unsigned k = 0; k < 4; k++) {
    free(t->t[k].len);
    free(t->t[k].code);
    free(t->t[k].sym);
  }
  memset(t, 0, sizeof(*t));
}
static inline int cats_hyuv__tables_init(cats_hyuv__tables*t, const cats_huffyuv_config*c)
{
  memset(t, 0, sizeof(*t));
  t->nt = cats_hyuv__nt(c);
  t->ns = cats_hyuv__ns(c);
  for (unsigned k = 0; k < t->nt; k++) {
    cats_hyuv__table*a = t->t + k;
    a->len = (uint8_t*)malloc(t->ns);
    a->code = (uint32_t*)malloc(t->ns * sizeof(uint32_t));
    a->sym = (uint16_t*)malloc(t->ns * sizeof(uint16_t));
    if (!a->len || !a->code || !a->sym) {
      cats_hyuv__tables_free(t);
      return -2;
    }
  }
  return 0;
}
static inline int cats_hyuv__canonical(cats_hyuv__table*t, unsigned n)
{
  uint32_t next[32] = {0}, pos[32] = {0};
  memset(t->count, 0, sizeof(t->count));
  memset(t->fastlen, 0, sizeof(t->fastlen));
  for (unsigned i = 0; i < n; i++) {
    if (t->len[i] > 31)return -1;
    if (t->len[i])t->count[t->len[i]]++;
  }
  uint64_t end = 0;
  for (int l = 31; l >= 1; l--) {
    t->first[l] = (uint32_t)end;
    end += t->count[l];
    if ((end & 1) || end > (UINT64_C(1) << l))return -1;
    end /= 2;
  }
  if (end != 1)return -1;
  unsigned off = 0;
  for (unsigned l = 1; l < 32; l++) {
    next[l] = t->first[l];
    t->offset[l] = off;
    pos[l] = off;
    off += t->count[l];
  }
  for (unsigned i = 0; i < n; i++) {
    unsigned l = t->len[i];
    if (!l) {
      t->code[i] = 0;
      continue;
    }
    uint32_t c = next[l]++;
    t->code[i] = c;
    t->sym[pos[l]++] = (uint16_t)i;
    if (l <= 10) {
      unsigned a = c << (10 - l), z = a + (1u << (10 - l));
      for (; a < z; a++) {
        t->fast[a] = (uint16_t)i;
        t->fastlen[a] = (uint8_t)l;
      }
    }
  }
  return 0;
}
/* Deterministic full-alphabet Huffman tree with one-count smoothing. A bounded
 * fallback to equal lengths handles pathological trees deeper than 31 bits. */
typedef struct {
  uint64_t weight;
  unsigned parent;
} cats_hyuv__node;
static inline int cats_hyuv__less(const cats_hyuv__node*n, unsigned a, unsigned b)
{
  return n[a].weight < n[b].weight || (n[a].weight == n[b].weight && a < b);
}
static inline void cats_hyuv__push(unsigned*h, unsigned*sz, const cats_hyuv__node*n, unsigned a)
{
  unsigned i = (*sz)++;
  while (i) {
    unsigned p = (i - 1) / 2;
    if (!cats_hyuv__less(n, a, h[p]))break;
    h[i] = h[p];
    i = p;
  }
  h[i] = a;
}
static inline unsigned cats_hyuv__pop(unsigned*h, unsigned*sz, const cats_hyuv__node*n)
{
  unsigned out = h[0], a = h[--*sz], i = 0;
  while (2 * i + 1 < *sz) {
    unsigned k = 2 * i + 1;
    if (k + 1 < *sz && cats_hyuv__less(n, h[k + 1], h[k]))k++;
    if (!cats_hyuv__less(n, h[k], a))break;
    h[i] = h[k];
    i = k;
  }
  if (*sz)h[i] = a;
  return out;
}
static inline int cats_hyuv__train(cats_hyuv__table*t, const uint32_t*hist, unsigned n)
{
  cats_hyuv__node*nodes = (cats_hyuv__node*)calloc(2 * n - 1, sizeof(*nodes));
  unsigned*h = (unsigned*)malloc(n * sizeof(unsigned));
  if (!nodes || !h) {
    free(nodes);
    free(h);
    return -2;
  }
  unsigned sz = 0;
  for (unsigned i = 0; i < n; i++) {
    nodes[i].weight = (uint64_t)hist[i] + 1;
    cats_hyuv__push(h, &sz, nodes, i);
  }
  for (unsigned i = n; i < 2 * n - 1; i++) {
    unsigned a = cats_hyuv__pop(h, &sz, nodes), b = cats_hyuv__pop(h, &sz, nodes);
    nodes[i].weight = nodes[a].weight + nodes[b].weight;
    nodes[a].parent = nodes[b].parent = i;
    cats_hyuv__push(h, &sz, nodes, i);
  }
  unsigned max = 0;
  for (unsigned i = 0; i < n; i++) {
    unsigned l = 0, j = i;
    while (nodes[j].parent) {
      j = nodes[j].parent;
      l++;
    }
    t->len[i] = (uint8_t)l;
    if (l > max)max = l;
  }
  free(nodes);
  free(h);
  if (max > 31) {
    unsigned l = 0;
    for (unsigned i = n; i > 1; i >>= 1)l++;
    memset(t->len, (int)l, n);
  }
  return cats_hyuv__canonical(t, n);
}
static inline void cats_hyuv__write_tables(cats_hyuv__buf*b, const cats_hyuv__tables*t)
{
  for (unsigned k = 0; k < t->nt; k++)for (unsigned i = 0; i < t->ns;) {
      unsigned l = t->t[k].len[i], r = 1;
      while (i + r < t->ns && r < 255 && t->t[k].len[i + r] == l)r++;
      if (r <= 7)cats_hyuv__le(b, l | (r << 5), 1);
      else {
        cats_hyuv__le(b, l, 1);
        cats_hyuv__le(b, r, 1);
      }
      i += r;
    }
}
static inline int cats_hyuv__read_tables(cats_hyuv__tables*t, const uint8_t*p, size_t n, size_t*used)
{
  size_t off = 0;
  for (unsigned k = 0; k < t->nt; k++) {
    for (unsigned i = 0; i < t->ns;) {
      if (off == n)return -1;
      unsigned a = p[off++], l = a & 31, r = a >> 5;
      if (!r) {
        if (off == n)return -1;
        r = p[off++];
      }
      if (!r || r > t->ns - i)return -1;
      memset(t->t[k].len + i, (int)l, r);
      i += r;
    }
    if (cats_hyuv__canonical(t->t + k, t->ns))return -1;
  }
  *used = off;
  return 0;
}
/* Bitstream is MSB first inside 32-bit words, stored little-endian on disk. */
typedef struct {
  cats_hyuv__buf*b;
  uint64_t acc;
  unsigned bits;
} cats_hyuv__bw;
static inline void cats_hyuv__put(cats_hyuv__bw*w, unsigned n, uint32_t v)
{
  w->acc = (w->acc << n) | v;
  w->bits += n;
  while (w->bits >= 8) {
    w->bits -= 8;
    cats_hyuv__le(w->b, (uint32_t)(w->acc >> w->bits), 1);
  }
  if (w->bits)w->acc &= (UINT64_C(1) << w->bits) -1;
  else w->acc = 0;
}
typedef struct {
  const uint8_t*p;
  size_t n, pos;
  int bad;
} cats_hyuv__br;
static inline unsigned cats_hyuv__peek(const cats_hyuv__br*r, unsigned n)
{
  size_t i = r->pos >> 3;
  unsigned s = (unsigned)(r->pos & 7);
  uint32_t a = 0;
  for (unsigned j = 0; j < 3; j++)a = (a << 8) | (i + j < r->n ? r->p[i + j] : 0);
  return (a >> (24 - s - n)) & ((1u << n) -1);
}
static inline unsigned cats_hyuv__get(cats_hyuv__br*r, unsigned n)
{
  if (r->bad || r->pos > r->n * 8 || n > r->n * 8 - r->pos) {
    r->bad = 1;
    return 0;
  }
  unsigned a = cats_hyuv__peek(r, n);
  r->pos += n;
  return a;
}
static inline unsigned cats_hyuv__symbol_get(cats_hyuv__br*r, const cats_hyuv__table*t)
{
  unsigned a = cats_hyuv__peek(r, 10), l = t->fastlen[a];
  if (l && r->pos + l <= r->n * 8) {
    r->pos += l;
    return t->fast[a];
  }
  uint32_t v = 0;
  for (l = 1; l <= 31 && !r->bad; l++) {
    v = (v << 1) | cats_hyuv__get(r, 1);
    if (!r->bad && v >= t->first[l] && v - t->first[l] < t->count[l])return t->sym[t->offset[l] + v - t->first[l]];
  }
  r->bad = 1;
  return 0;
}
static inline void cats_hyuv__swap(uint8_t*p, size_t n)
{
  for (size_t i = 0; i < n; i += 4) {
    uint8_t a = p[i], b = p[i + 1];
    p[i] = p[i + 3];
    p[i + 1] = p[i + 2];
    p[i + 2] = b;
    p[i + 3] = a;
  }
}
/* Unified residual traversal for statistical training, bitstream writing and
 * reconstruction. Per-plane state is carried across row boundaries. */
typedef struct {
  const cats_huffyuv_config*c;
  const uint8_t*src;
  uint8_t*dst;
  uint32_t*hist;
  cats_hyuv__tables*t;
  cats_hyuv__bw*w;
  cats_hyuv__br*r;
  unsigned mask, low, mode;
  int bad;
} cats_hyuv__io;
static inline unsigned cats_hyuv__load(cats_hyuv__io*s, size_t i)
{
  const uint8_t*p = s->mode == 2 ? s->dst : s->src;
  unsigned a = s->c->depth == 8 ? p[i] : cats_hyuv__r16(p + 2 * i);
  if (a > s->mask)s->bad = 1;
  return a & s->mask;
}
static inline void cats_hyuv__store(cats_hyuv__io*s, size_t i, unsigned v)
{
  if (s->mode != 2)return;
  if (s->c->depth == 8)s->dst[i] = (uint8_t)v;
  else {
    s->dst[2 * i] = (uint8_t)v;
    s->dst[2 * i + 1] = (uint8_t)(v >> 8);
  }
}
static inline unsigned cats_hyuv__sym(cats_hyuv__io*s, unsigned k, unsigned v)
{
  unsigned a = v >> s->low;
  if (s->mode == 0)s->hist[(size_t)k * cats_hyuv__ns(s->c) + a]++;
  else if (s->mode == 1) {
    cats_hyuv__table*t = s->t->t + k;
    if (!t->len[a]) {
      s->bad = 1;
      return v;
    }
    cats_hyuv__put(s->w, t->len[a], t->code[a]);
    if (s->low)cats_hyuv__put(s->w, s->low, v & 3);
  } else {
    a = cats_hyuv__symbol_get(s->r, s->t->t + k);
    v = a << s->low;
    if (s->low)v |= cats_hyuv__get(s->r, s->low);
  }
  return v;
}
static inline unsigned cats_hyuv__seed(cats_hyuv__io*s, size_t i)
{
  unsigned v = s->mode == 2 ? cats_hyuv__get(s->r, 8) : cats_hyuv__load(s, i);
  if (s->mode == 1)cats_hyuv__put(s->w, 8, v);
  cats_hyuv__store(s, i, v);
  return v;
}
static inline unsigned cats_hyuv__mid(unsigned a, unsigned b, unsigned c)
{
  if (a > b) {
    unsigned t = a;
    a = b;
    b = t;
  }
  return c < a ? a : c > b ? b : c;
}
typedef struct {
  unsigned left, top_left;
} cats_hyuv__pred;
static inline unsigned cats_hyuv__predval(cats_hyuv__io*s, cats_hyuv__pred*p, unsigned above, unsigned kind)
{
  return kind == 2 ? cats_hyuv__mid(p->left, above, (p->left + above - p->top_left)&s->mask) : kind == 1 ? (p->left + above)&s->mask : p->left;
}
static inline void cats_hyuv__advance(cats_hyuv__io*s, cats_hyuv__pred*p, unsigned value, unsigned above, unsigned kind)
{
  p->left = kind == 1 ? (value - above)&s->mask : value;
  if (kind == 2)p->top_left = above;
}
static inline void cats_hyuv__one(cats_hyuv__io*s, cats_hyuv__pred*p, size_t i, size_t above_i, unsigned kind, unsigned tab)
{
  unsigned above = kind ? cats_hyuv__load(s, above_i) : 0, pred = cats_hyuv__predval(s, p, above, kind), v = 0;
  if (s->mode != 2)v = (cats_hyuv__load(s, i) - pred)&s->mask;
  v = (cats_hyuv__sym(s, tab, v) + pred)&s->mask;
  cats_hyuv__store(s, i, v);
  cats_hyuv__advance(s, p, v, above, kind);
}
static inline int cats_hyuv__walk(cats_hyuv__io*s)
{
  const cats_huffyuv_config*c = s->c;
  unsigned w = c->width, h = c->height, step = 1 + c->interlaced;
  if (cats_hyuv__v3(c)) {
    size_t off = 0;
    for (unsigned k = 0; k < cats_hyuv__planes(c->format); k++) {
      unsigned pw, ph;
      cats_hyuv__shape(c, k, &pw, &ph);
      cats_hyuv__pred p = {0, 0};
      for (unsigned y = 0; y < ph; y++) {
        unsigned kind = y < step ? 0 : c->predictor;
        size_t row = off + (size_t)y * pw, above = kind ? row - (size_t)step * pw : 0;
        /* FFVH v3 initializes median top-left from the first byte, even for LE16. */
        if (y == step && kind == 2)p.top_left = cats_hyuv__load(s, off) & 255;
        for (unsigned x = 0; x < pw; x++)cats_hyuv__one(s, &p, row + x, above + x, kind, k);
        if (s->bad || (s->r && s->r->bad) || (s->w && s->w->b->bad))return -1;
      }
      off += (size_t)pw * ph;
    }
  } else if (c->format < 2) {
    unsigned ch = 3 + c->format;
    cats_hyuv__pred p[4] = {{0, 0}, {0, 0}, {0, 0}, {0, 0}};
    size_t first = (size_t)(h - 1) * w * ch;
    if (ch == 4)p[3].left = cats_hyuv__seed(s, first + 3);
    for (unsigned k = 0; k < 3; k++)p[k].left = cats_hyuv__seed(s, first + k);
    if (ch == 3) {
      if (s->mode == 1)cats_hyuv__put(s->w, 8, 0);
      else if (s->mode == 2)(void)cats_hyuv__get(s->r, 8);
    }
    for (unsigned y = 0; y < h; y++) {
      unsigned kind = y < step ? 0 : c->predictor;
      size_t row = (size_t)(h - 1 - y) * w * ch;
      for (unsigned x = y ? 0 : 1; x < w; x++) {
        size_t i = row + (size_t)x * ch;
        unsigned a[4] = {0, 0, 0, 0}, d[4] = {0, 0, 0, 0}, pred[4];
        for (unsigned k = 0; k < ch; k++) {
          a[k] = kind ? cats_hyuv__load(s, i + (size_t)step * w * ch + k) : 0;
          pred[k] = cats_hyuv__predval(s, p + k, a[k], kind);
          if (s->mode != 2)d[k] = (cats_hyuv__load(s, i + k) - pred[k]) & 255;
        }
        if (c->decorrelate) {
          unsigned g = cats_hyuv__sym(s, 1, d[1]);
          d[2] = (cats_hyuv__sym(s, 0, (d[2] - d[1]) & 255) + g) & 255;
          d[0] = (cats_hyuv__sym(s, 2, (d[0] - d[1]) & 255) + g) & 255;
          d[1] = g;
        } else {
          d[2] = cats_hyuv__sym(s, 0, d[2]);
          d[1] = cats_hyuv__sym(s, 1, d[1]);
          d[0] = cats_hyuv__sym(s, 2, d[0]);
        }
        if (ch == 4)d[3] = cats_hyuv__sym(s, 2, d[3]);
        for (unsigned k = 0; k < ch; k++) {
          unsigned v = (pred[k] + d[k]) & 255;
          cats_hyuv__store(s, i + k, v);
          cats_hyuv__advance(s, p + k, v, a[k], kind);
        }
      }
      if (s->bad || (s->r && s->r->bad) || (s->w && s->w->b->bad))return -1;
    }
  } else {
    unsigned cw = w / 2, ch = c->format == 3 ? h / 2 : h;
    size_t u = (size_t)w * h, v = u + (size_t)cw * ch;
    cats_hyuv__pred p[3] = {{0, 0}, {0, 0}, {0, 0}};
    p[2].left = cats_hyuv__seed(s, v);
    p[0].left = cats_hyuv__seed(s, 1);
    p[1].left = cats_hyuv__seed(s, u);
    (void)cats_hyuv__seed(s, 0);
    for (unsigned y = 0; y < h; y++) {
      unsigned cy = c->format == 3 ? y / 2 : y, kind = y < step ? 0 : c->predictor, has_chroma = c->format == 2 || !(y & 1);
      unsigned ck = cy < step ? 0 : c->predictor;
      size_t yr = (size_t)y * w, ur = u + (size_t)cy * cw, vr = v + (size_t)cy * cw;
      for (unsigned x = y ? 0 : 2; x < w; x += 2) {
        unsigned k = kind, cc = ck;
        if (kind == 2 && y == step && x < 4)k = cc = 0;
        if (kind == 2 && y == step && x == 4) {
          p[0].top_left = cats_hyuv__load(s, yr - (size_t)step * w + 3);
          p[1].top_left = cats_hyuv__load(s, ur - (size_t)step * cw + 1);
          p[2].top_left = cats_hyuv__load(s, vr - (size_t)step * cw + 1);
        }
        cats_hyuv__one(s, p, yr + x, k ? yr - (size_t)step * w + x : 0, k, 0);
        if (has_chroma)cats_hyuv__one(s, p + 1, ur + x / 2, cc ? ur - (size_t)step * cw + x / 2 : 0, cc, 1);
        cats_hyuv__one(s, p, yr + x + 1, k ? yr - (size_t)step * w + x + 1 : 0, k, 0);
        if (has_chroma)cats_hyuv__one(s, p + 2, vr + x / 2, cc ? vr - (size_t)step * cw + x / 2 : 0, cc, 2);
      }
      if (kind == 2 && y == step && w == 4) {
        p[0].top_left = cats_hyuv__load(s, yr - (size_t)step * w + 3);
        p[1].top_left = cats_hyuv__load(s, ur - (size_t)step * cw + 1);
        p[2].top_left = cats_hyuv__load(s, vr - (size_t)step * cw + 1);
      }
      if (s->bad || (s->r && s->r->bad) || (s->w && s->w->b->bad))return -1;
    }
  }
  return 0;
}
static inline int cats_hyuv__fit(cats_hyuv__tables*t, const uint8_t*p, size_t n, const cats_huffyuv_config*c)
{
  size_t raw = cats_huffyuv_frame_bytes(c);
  uint32_t*hist = (uint32_t*)calloc((size_t)t->nt * t->ns, sizeof(uint32_t));
  if (!hist)return -2;
  for (size_t f = 0; f < n; f += raw) {
    cats_hyuv__io s = {c, p + f, NULL, hist, NULL, NULL, NULL, (1u << c->depth) -1, c->depth == 16 ? 2u : 0u, 0, 0};
    if (cats_hyuv__walk(&s)) {
      free(hist);
      return -1;
    }
  }
  int rc = 0;
  for (unsigned k = 0; k < t->nt; k++)if ((rc = cats_hyuv__train(t->t + k, hist + (size_t)k * t->ns, t->ns)))break;
  free(hist);
  return rc;
}
/* Train a stream-level table on one or more complete input frames. Extradata
 * can subsequently be reused to encode/decode any frame of that stream. */
static inline int cats_huffyuv_prepare(const uint8_t*p, size_t n, const cats_huffyuv_config*c, uint8_t**extra, size_t*bytes)
{
  if (!p || !extra || !bytes || !cats_hyuv__fixed(c))return -1;
  size_t raw = cats_huffyuv_frame_bytes(c);
  if (!n || n % raw || n > CATS_HUFFYUV_RAW_LIMIT)return -1;
  cats_hyuv__tables t;
  int rc = cats_hyuv__tables_init(&t, c);
  if (rc)return rc;
  rc = cats_hyuv__fit(&t, p, n, c);
  if (rc) {
    cats_hyuv__tables_free(&t);
    return rc;
  }
  uint8_t hdr[4] = {(uint8_t)(c->predictor | (c->decorrelate << 6)), (uint8_t)cats_hyuv__bpp(c), (uint8_t)((c->interlaced ? 0x10 : 0x20) | (c->context ? 0x40 : 0)), 0};
  if (cats_hyuv__v3(c)) {
    hdr[1] = (uint8_t)(((c->depth - 1) << 4) | cats_hyuv__hs(c->format) | (cats_hyuv__vs(c->format) << 2));
    hdr[2] |= (uint8_t)((c->format == 8 ? 0 : c->format == 9 || c->format == 10 ? 2 : 1) | (cats_hyuv__alpha(c->format) ? 4 : 0));
    hdr[3] = 1;
  }
  cats_hyuv__buf b = {NULL, 0, 0, 0};
  cats_hyuv__bytes(&b, hdr, 4);
  cats_hyuv__write_tables(&b, &t);
  cats_hyuv__tables_free(&t);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  *extra = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_huffyuv_config_from_extra(unsigned w, unsigned h, unsigned variant, const uint8_t*e, size_t n, cats_huffyuv_config*out)
{
  if (!e || n < 4 || !out || variant > 1 || e[3] > 1 || (e[0] & 0x3f) > 2 || (e[0] & 0x80) || (e[2] & 0x88))return -1;
  cats_huffyuv_config c;
  memset(&c, 0, sizeof(c));
  c.width = w;
  c.height = h;
  c.variant = variant;
  c.predictor = e[0] & 63;
  c.decorrelate = (e[0] >> 6) & 1;
  c.context = (e[2] >> 6) & 1;
  c.interlaced = (e[2] & 0x30) == 0x10 ? 1 : (e[2] & 0x30) == 0x20 ? 0 : h > 288;
  if (!e[3]) {
    c.depth = 8;
    switch (e[1]) {
    case 24:
      c.format = 0;
      break;
    case 32:
      c.format = 1;
      break;
    case 16:
      c.format = 2;
      break;
    case 12:
      c.format = 3;
      break;
    default:
      return -1;
    }
  } else {
    if (!variant)return -1;
    c.depth = (e[1] >> 4) +1;
    unsigned flag = e[2] & 7, sub = e[1] & 15;
    if (!flag && !sub)c.format = 8;
    else if (flag == 2 && !sub)c.format = 9;
    else if (flag == 6 && !sub)c.format = 10;
    else if (flag == 1) {
      switch (sub) {
      case 0:
        c.format = 4;
        break;
      case 1:
        c.format = 2;
        break;
      case 5:
        c.format = 3;
        break;
      case 2:
        c.format = 5;
        break;
      case 10:
        c.format = 6;
        break;
      case 4:
        c.format = 7;
        break;
      default:
        return -1;
      }
    } else if (flag == 5) {
      if (sub == 0)c.format = 13;
      else if (sub == 1)c.format = 12;
      else if (sub == 5)c.format = 11;
      else return -1;
    } else return -1;
    /* 8-bit v3 420/422 is decodable by other implementations, but this API
     * deliberately uses the conventional v2 syntax for those configurations. */
    if (!cats_hyuv__v3(&c))return -1;
  }
  if (!cats_hyuv__fixed(&c))return -1;
  cats_hyuv__tables t;
  int rc = cats_hyuv__tables_init(&t, &c);
  if (rc)return rc;
  size_t used = 0;
  rc = cats_hyuv__read_tables(&t, e + 4, n - 4, &used);
  cats_hyuv__tables_free(&t);
  if (rc || used != n - 4)return -1;
  *out = c;
  return 0;
}
static inline int cats_hyuv__same(const cats_huffyuv_config*a, const cats_huffyuv_config*b)
{
  return a->width == b->width && a->height == b->height && a->format == b->format && a->depth == b->depth && a->variant == b->variant && a->predictor == b->predictor && a->decorrelate == b->decorrelate && a->context == b->context && a->interlaced == b->interlaced;
}
static inline int cats_huffyuv_encode_packet(const uint8_t*p, size_t n, const cats_huffyuv_config*c, const uint8_t*e, size_t en, uint8_t**out, size_t*bytes)
{
  if (!p || !out || !bytes || !cats_hyuv__fixed(c) || n != cats_huffyuv_frame_bytes(c))return -1;
  cats_huffyuv_config cfg;
  int rc = cats_huffyuv_config_from_extra(c->width, c->height, c->variant, e, en, &cfg);
  if (rc || !cats_hyuv__same(c, &cfg))return -1;
  cats_hyuv__tables t;
  rc = cats_hyuv__tables_init(&t, c);
  if (rc)return rc;
  size_t used = 0;
  rc = c->context ? cats_hyuv__fit(&t, p, n, c) : cats_hyuv__read_tables(&t, e + 4, en - 4, &used);
  if (rc) {
    cats_hyuv__tables_free(&t);
    return rc;
  }
  cats_hyuv__buf b = {NULL, 0, 0, 0};
  if (c->context)cats_hyuv__write_tables(&b, &t);
  cats_hyuv__bw w = {&b, 0, 0};
  cats_hyuv__io s = {c, p, NULL, NULL, &t, &w, NULL, (1u << c->depth) -1, c->depth == 16 ? 2u : 0u, 1, 0};
  rc = cats_hyuv__walk(&s);
  cats_hyuv__tables_free(&t);
  if (w.bits)cats_hyuv__put(&w, 8 - w.bits, 0);
  cats_hyuv__zero(&b, (4 - b.n % 4) % 4);
  if (rc || b.bad) {
    free(b.p);
    return b.bad ? -2 : -1;
  }
  cats_hyuv__swap(b.p, b.n);
  *out = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_huffyuv_decode_packet(const uint8_t*p, size_t n, const cats_huffyuv_config*c, const uint8_t*e, size_t en, uint8_t**out, size_t*bytes)
{
  if (!p || !out || !bytes || !cats_hyuv__fixed(c) || !n || (n & 3) || n > CATS_HUFFYUV_FILE_LIMIT || n > SIZE_MAX / 8)return -1;
  cats_huffyuv_config cfg;
  int rc = cats_huffyuv_config_from_extra(c->width, c->height, c->variant, e, en, &cfg);
  if (rc || !cats_hyuv__same(c, &cfg))return -1;
  size_t raw = cats_huffyuv_frame_bytes(c);
  uint8_t*in = (uint8_t*)malloc(n),*q = (uint8_t*)malloc(raw);
  if (!in || !q) {
    free(in);
    free(q);
    return -2;
  }
  memcpy(in, p, n);
  cats_hyuv__swap(in, n);
  cats_hyuv__tables t;
  rc = cats_hyuv__tables_init(&t, c);
  if (rc) {
    free(in);
    free(q);
    return rc;
  }
  size_t used = 0;
  rc = c->context ? cats_hyuv__read_tables(&t, in, n, &used) : cats_hyuv__read_tables(&t, e + 4, en - 4, &used);
  if (rc) {
    cats_hyuv__tables_free(&t);
    free(in);
    free(q);
    return rc;
  }
  if (!c->context)used = 0;
  cats_hyuv__br r = {in + used, n - used, 0, 0};
  cats_hyuv__io s = {c, NULL, q, NULL, &t, NULL, &r, (1u << c->depth) -1, c->depth == 16 ? 2u : 0u, 2, 0};
  rc = cats_hyuv__walk(&s);
  cats_hyuv__tables_free(&t);
  free(in);
  if (rc || r.bad || r.pos > r.n * 8 || r.n * 8 - r.pos > 31) {
    free(q);
    return -1;
  }
  *out = q;
  *bytes = raw;
  return 0;
}
/* Single-RIFF, one video stream, indexed AVI writer. No OpenDML >4GB. */
static inline size_t cats_hyuv__chunk(cats_hyuv__buf*b, const char*id)
{
  cats_hyuv__bytes(b, id, 4);
  size_t at = b->n;
  cats_hyuv__zero(b, 4);
  return at;
}
static inline size_t cats_hyuv__list(cats_hyuv__buf*b, const char*id)
{
  size_t at = cats_hyuv__chunk(b, "LIST");
  cats_hyuv__bytes(b, id, 4);
  return at;
}
static inline void cats_hyuv__close(cats_hyuv__buf*b, size_t at)
{
  if (b->bad)return;
  size_t n = b->n - at - 4;
  if (n > UINT32_MAX) {
    b->bad = 1;
    return;
  }
  cats_hyuv__w32(b->p + at, (uint32_t)n);
  if (n & 1)cats_hyuv__zero(b, 1);
}
static inline void cats_hyuv__patch(cats_hyuv__buf*b, size_t at, uint32_t v)
{
  if (!b->bad)cats_hyuv__w32(b->p + at, v);
}
static inline int cats_hyuv__encode_avi_fixed(const uint8_t*p, size_t n, const cats_huffyuv_config*c, uint8_t**out, size_t*bytes, cats_huffyuv_stats*stats)
{
  if (!p || !out || !bytes || !cats_hyuv__fixed(c) || !c->fps_num || !c->fps_den)return -1;
  size_t raw = cats_huffyuv_frame_bytes(c);
  if (!n || n % raw || n > CATS_HUFFYUV_RAW_LIMIT)return -1;
  uint32_t frames = (uint32_t)(n / raw);
  uint64_t us = (UINT64_C(1000000) * c->fps_den + c->fps_num / 2) / c->fps_num;
  if (!us || us > UINT32_MAX)return -1;
  const char*tag = c->variant ? "FFVH" : "HFYU";
  uint8_t*extra = NULL;
  size_t en;
  int tr = cats_huffyuv_prepare(p, n, c, &extra, &en);
  if (tr)return tr;
  cats_hyuv__buf b = {NULL, 0, 0, 0}, idx = {NULL, 0, 0, 0};
  cats_huffyuv_stats st;
  memset(&st, 0, sizeof(st));
  uint32_t largest = 0;
  size_t riff = cats_hyuv__chunk(&b, "RIFF");
  cats_hyuv__bytes(&b, "AVI ", 4);
  size_t hd = cats_hyuv__list(&b, "hdrl"), avih = cats_hyuv__chunk(&b, "avih");
  cats_hyuv__le(&b, (uint32_t)us, 4);
  cats_hyuv__zero(&b, 8);
  cats_hyuv__le(&b, 0x10, 4);
  cats_hyuv__le(&b, frames, 4);
  cats_hyuv__zero(&b, 4);
  cats_hyuv__le(&b, 1, 4);
  size_t ab = b.n;
  cats_hyuv__zero(&b, 4);
  cats_hyuv__le(&b, c->width, 4);
  cats_hyuv__le(&b, c->height, 4);
  cats_hyuv__zero(&b, 16);
  cats_hyuv__close(&b, avih);
  size_t sl = cats_hyuv__list(&b, "strl"), sh = cats_hyuv__chunk(&b, "strh");
  cats_hyuv__bytes(&b, "vids", 4);
  cats_hyuv__bytes(&b, tag, 4);
  cats_hyuv__zero(&b, 12);
  cats_hyuv__le(&b, c->fps_den, 4);
  cats_hyuv__le(&b, c->fps_num, 4);
  cats_hyuv__zero(&b, 4);
  cats_hyuv__le(&b, frames, 4);
  size_t sb = b.n;
  cats_hyuv__zero(&b, 4);
  cats_hyuv__le(&b, UINT32_MAX, 4);
  cats_hyuv__zero(&b, 8);
  cats_hyuv__le(&b, c->width, 2);
  cats_hyuv__le(&b, c->height, 2);
  cats_hyuv__close(&b, sh);
  size_t sf = cats_hyuv__chunk(&b, "strf");
  cats_hyuv__le(&b, (uint32_t)(40 + en), 4);
  cats_hyuv__le(&b, c->width, 4);
  cats_hyuv__le(&b, c->height, 4);
  cats_hyuv__le(&b, 1, 2);
  cats_hyuv__le(&b, cats_hyuv__bpp(c), 2);
  cats_hyuv__bytes(&b, tag, 4);
  cats_hyuv__le(&b, (uint32_t)raw, 4);
  cats_hyuv__zero(&b, 16);
  cats_hyuv__bytes(&b, extra, en);
  cats_hyuv__close(&b, sf);
  cats_hyuv__close(&b, sl);
  cats_hyuv__close(&b, hd);
  size_t movi = cats_hyuv__list(&b, "movi");
  for (unsigned f = 0; f < frames && !b.bad && !idx.bad; f++) {
    uint8_t*q = NULL;
    size_t qn;
    int rc = cats_huffyuv_encode_packet(p + (size_t)f * raw, raw, c, extra, en, &q, &qn);
    if (rc) {
      free(extra);
      free(b.p);
      free(idx.p);
      return rc;
    }
    uint32_t rel = (uint32_t)(b.n - movi - 4);
    size_t ck = cats_hyuv__chunk(&b, "00dc");
    cats_hyuv__bytes(&b, q, qn);
    free(q);
    cats_hyuv__close(&b, ck);
    cats_hyuv__bytes(&idx, "00dc", 4);
    cats_hyuv__le(&idx, 0x10, 4);
    cats_hyuv__le(&idx, rel, 4);
    cats_hyuv__le(&idx, (uint32_t)qn, 4);
    if (qn > largest)largest = (uint32_t)qn;
  }
  cats_hyuv__close(&b, movi);
  size_t ix = cats_hyuv__chunk(&b, "idx1");
  cats_hyuv__bytes(&b, idx.p, idx.n);
  cats_hyuv__close(&b, ix);
  cats_hyuv__close(&b, riff);
  cats_hyuv__patch(&b, ab, largest);
  cats_hyuv__patch(&b, sb, largest);
  free(idx.p);
  free(extra);
  if (b.bad || idx.bad) {
    free(b.p);
    return -2;
  }
  st.frames = frames;
  st.bytes = b.n;
  st.candidates = 1;
  st.predictor = c->predictor;
  st.decorrelate = c->decorrelate;
  st.context = c->context;
  *out = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  return 0;
}
/* Exact complete-file selection across predictor, decorrelation and table modes. */
static inline int cats_huffyuv_encode_avi(const uint8_t*p, size_t n, const cats_huffyuv_config*c, uint8_t**out, size_t*bytes, cats_huffyuv_stats*stats)
{
  if (!p || !out || !bytes || !cats_huffyuv_frame_bytes(c) || c->predictor > 3 || c->decorrelate > 2 || c->context > 2 || c->interlaced > 1 || !c->fps_num || !c->fps_den)return -1;
  uint8_t*best = NULL;
  size_t bn = 0, nc = 0;
  cats_huffyuv_stats st;
  for (unsigned pred = 0; pred < 3; pred++) {
    for (unsigned dec = 0; dec < 2; dec++) {
      for (unsigned ctx = 0; ctx < 2; ctx++) {
        if ((c->predictor != 3 && pred != c->predictor) || (c->decorrelate != 2 && dec != c->decorrelate) || (c->context != 2 && ctx != c->context))continue;
        cats_huffyuv_config a = *c;
        a.predictor = pred;
        a.decorrelate = dec;
        a.context = ctx;
        if (!cats_hyuv__fixed(&a))continue;
        uint8_t*q = NULL;
        size_t qn = 0;
        cats_huffyuv_stats z;
        int rc = cats_hyuv__encode_avi_fixed(p, n, &a, &q, &qn, &z);
        if (rc) {
          free(best);
          return rc;
        }
        nc++;
        if (!best || qn < bn) {
          free(best);
          best = q;
          bn = qn;
          st = z;
        } else free(q);
      }
    }
  }
  if (!best)return -1;
  st.candidates = nc;
  *out = best;
  *bytes = bn;
  if (stats) * stats = st;
  return 0;
}
/* Native single-RIFF AVI reader. One HuffYUV-family stream, other tracks ignored. */
typedef struct {
  const uint8_t*p;
  size_t n, pos;
} cats_hyuv__in;
static inline int cats_hyuv__id(const uint8_t*p, const char*s)
{
  return !memcmp(p, s, 4);
}
static inline int cats_hyuv__read(cats_hyuv__in*r, const uint8_t**id, cats_hyuv__in*chunk)
{
  if (r->pos > r->n || r->n - r->pos < 8)return -1;
  const uint8_t*q = r->p + r->pos;
  size_t n = cats_hyuv__r32(q + 4);
  if (n > r->n - r->pos - 8 || (n & 1) > r->n - r->pos - 8 - n)return -1;
  *id = q;
  chunk->p = q + 8;
  chunk->n = n;
  chunk->pos = 0;
  r->pos += 8 + n + (n & 1);
  return 0;
}
static inline int cats_hyuv__track(cats_hyuv__in r, cats_huffyuv_config*c, const uint8_t**extra, size_t*en)
{
  const uint8_t*id,*sf = NULL,*sh = NULL;
  size_t sn = 0;
  while (r.pos < r.n) {
    cats_hyuv__in b;
    if (cats_hyuv__read(&r, &id, &b))return -1;
    if (cats_hyuv__id(id, "strh") && b.n >= 56)sh = b.p;
    else if (cats_hyuv__id(id, "strf")) {
      sf = b.p;
      sn = b.n;
    }
  }
  if (!sh || !cats_hyuv__id(sh, "vids"))return 1;
  if (!sf || sn < 40 || cats_hyuv__r32(sf) < 40 || cats_hyuv__r32(sf) > sn)return -1;
  unsigned variant;
  if (cats_hyuv__id(sf + 16, "HFYU"))variant = 0;
  else if (cats_hyuv__id(sf + 16, "FFVH"))variant = 1;
  else return 1;
  size_t used = cats_hyuv__r32(sf);
  if (used == 40)used = sn;
  if (cats_huffyuv_config_from_extra(cats_hyuv__r32(sf + 4), cats_hyuv__r32(sf + 8), variant, sf + 40, used - 40, c))return -1;
  *extra = sf + 40;
  *en = used - 40;
  c->fps_num = cats_hyuv__r32(sh + 24);
  c->fps_den = cats_hyuv__r32(sh + 20);
  return 0;
}
static inline int cats_hyuv__avi_tracks(cats_hyuv__in r, cats_huffyuv_config*c, unsigned*stream, const uint8_t**extra, size_t*en)
{
  const uint8_t*id;
  unsigned tracks = 0, found = 0;
  while (r.pos < r.n) {
    cats_hyuv__in b;
    if (cats_hyuv__read(&r, &id, &b))return -1;
    if (cats_hyuv__id(id, "LIST") && b.n >= 4 && cats_hyuv__id(b.p, "strl")) {
      cats_huffyuv_config a;
      const uint8_t*e = NULL;
      size_t z = 0;
      b.pos = 4;
      int rc = cats_hyuv__track(b, &a, &e, &z);
      if (rc < 0)return -1;
      if (!rc) {
        if (found || tracks > 99)return -1;
        *c = a;
        *stream = tracks;
        *extra = e;
        *en = z;
        found = 1;
      }
      tracks++;
    }
  }
  return found ? 0 : -1;
}
static inline int cats_hyuv__avi_frames(cats_hyuv__in r, const cats_huffyuv_config*c, const uint8_t*extra, size_t en, unsigned stream, size_t max, cats_hyuv__buf*out, size_t*frames, unsigned depth)
{
  if (depth > 8)return -1;
  const uint8_t*id;
  size_t raw = cats_huffyuv_frame_bytes(c);
  while (r.pos < r.n) {
    cats_hyuv__in b;
    if (cats_hyuv__read(&r, &id, &b))return -1;
    if (cats_hyuv__id(id, "LIST") && b.n >= 4 && cats_hyuv__id(b.p, "rec ")) {
      b.pos = 4;
      int rc = cats_hyuv__avi_frames(b, c, extra, en, stream, max, out, frames, depth + 1);
      if (rc)return rc;
    } else if (id[0] == '0' + stream / 10 && id[1] == '0' + stream % 10 && id[2] == 'd' && (id[3] == 'c' || id[3] == 'b')) {
      if (out->n > max || raw > max - out->n)return -3;
      uint8_t*q = NULL;
      size_t qn;
      int rc = cats_huffyuv_decode_packet(b.p, b.n, c, extra, en, &q, &qn);
      if (rc)return rc;
      cats_hyuv__bytes(out, q, qn);
      free(q);
      if (out->bad)return -2;
      (*frames)++;
    }
  }
  return 0;
}
static inline int cats_huffyuv_decode_avi(const uint8_t*p, size_t n, size_t max, uint8_t**out, size_t*bytes, size_t*frames, cats_huffyuv_config*config)
{
  if (!p || !out || !bytes || !frames || !max || n < 12 || !cats_hyuv__id(p, "RIFF") || !cats_hyuv__id(p + 8, "AVI "))return -1;
  size_t rn = cats_hyuv__r32(p + 4);
  if (rn < 4 || rn != n - 8)return -1;
  cats_hyuv__in r = {p + 8, rn, 4};
  const uint8_t*id;
  cats_huffyuv_config c;
  unsigned stream = 0, found = 0;
  const uint8_t*extra = NULL;
  size_t en = 0;
  while (r.pos < r.n) {
    cats_hyuv__in b;
    if (cats_hyuv__read(&r, &id, &b))return -1;
    if (cats_hyuv__id(id, "LIST") && b.n >= 4 && cats_hyuv__id(b.p, "hdrl")) {
      b.pos = 4;
      if (found || cats_hyuv__avi_tracks(b, &c, &stream, &extra, &en))return -1;
      found = 1;
    }
  }
  if (!found)return -1;
  cats_hyuv__buf raw = {NULL, 0, 0, 0};
  size_t nf = 0;
  r.pos = 4;
  while (r.pos < r.n) {
    cats_hyuv__in b;
    if (cats_hyuv__read(&r, &id, &b)) {
      free(raw.p);
      return -1;
    }
    if (cats_hyuv__id(id, "LIST") && b.n >= 4 && cats_hyuv__id(b.p, "movi")) {
      b.pos = 4;
      int rc = cats_hyuv__avi_frames(b, &c, extra, en, stream, max, &raw, &nf, 0);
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
#ifndef CATS_HUFFYUV_API_V1
#define CATS_HUFFYUV_API_V1

/* HuffYUV (HFYU) in AVI, lossless. The native AVI API returns packed RGB(A) pixels. */
static inline int cats_huffyuv_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_huffyuv_config c;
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
  if (cats_huffyuv_decode_avi(src, n, (size_t)1 << 20, &raw, &bytes, &frames, &c) || !frames || c.depth != 8) {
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
    if (c.format == CATS_HUFFYUV_RGB || c.format == CATS_HUFFYUV_RGBA) {
      unsigned bpp = c.format == CATS_HUFFYUV_RGBA ? 4 : 3;
      for (k = 0; k < (size_t)c.width * c.height; k++) {
        o[k * 4] = f[k * bpp];
        o[k * 4 + 1] = f[k * bpp + 1];
        o[k * 4 + 2] = f[k * bpp + 2];
        o[k * 4 + 3] = bpp == 4 ? f[k * bpp + 3] : 255;
      }
    } else if (c.format == CATS_HUFFYUV_YUV422 || c.format == CATS_HUFFYUV_YUV420 || c.format == CATS_HUFFYUV_YUV444) {
      cats__planar_to_rgba(f, c.width, c.height, c.format == CATS_HUFFYUV_YUV444 ? 1 : 2, c.format == CATS_HUFFYUV_YUV420 ? 2 : 1, o);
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
static inline int cats_huffyuv_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_huffyuv_config c;
  cats_huffyuv_stats st;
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
  c.format = alpha ? CATS_HUFFYUV_RGBA : CATS_HUFFYUV_RGB;
  c.depth = 8;
  c.predictor = 3;
  c.decorrelate = 2;
  c.context = 2;
  c.fps_num = in->fps_num ? in->fps_num : 30;
  c.fps_den = in->fps_den ? in->fps_den : 1;
  rc = cats_huffyuv_encode_avi(raw, in->frames * px * bpp, &c, out, out_n, &st);
  free(raw);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_HUFFYUV_API_V1 */

/* ==== cats common API (end) ==== */
