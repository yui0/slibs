/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Native QuickTime Animation ('rle ') codec and MOV, v1409.
 * Original C99/C++11 implementation, libc only.
 *
 * Basic usage:
 *	#include "cats_qtrle.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_qtrle_encode_packet()
 *	//   cats_qtrle_decode_packet()
 *	//   cats_qtrle_encode_mov()
 *	//   cats_qtrle_decode_mov()
 */
#ifndef CATS_QTRLE_H
#define CATS_QTRLE_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Input/output: depth 16 = RGB555 big endian (high bit zero), 24 = RGB,
 * 32 = RGBA (wire is ARGB), 40 = gray8 (width multiple of 4; wire inverted).
 * Packet API: previous frame NULL for keyframes, same-size buffer otherwise.
 * Output buffers are malloc-owned and output arguments are atomic on error. */
typedef struct {
  unsigned width, height, depth, fps_num, fps_den, gop;
} cats_qtrle_config;
typedef struct {
  size_t frames, keyframes, delta_frames, duplicate_frames, bytes;
} cats_qtrle_stats;
#define CATS_QTRLE_RAW_LIMIT ((size_t)128*1024*1024)
static inline unsigned cats_qtrle__unit(const cats_qtrle_config*c)
{
  return c->depth == 16 ? 2 : c->depth == 24 ? 3 : 4;
}
static inline unsigned cats_qtrle__width(const cats_qtrle_config*c)
{
  return c->depth == 40 ? c->width / 4 : c->width;
}
static inline size_t cats_qtrle_frame_bytes(const cats_qtrle_config*c)
{
  if (!c || !c->width || !c->height || c->width > 16384 || c->height > 16384 ||
      (c->depth != 16 && c->depth != 24 && c->depth != 32 && c->depth != 40) || (c->depth == 40 && c->width % 4))return 0;
  size_t n = (size_t)cats_qtrle__width(c) * cats_qtrle__unit(c) * c->height;
  return n <= CATS_QTRLE_RAW_LIMIT ? n : 0;
}
typedef struct {
  uint8_t*p;
  size_t n, cap;
  int bad;
} cats_qtrle__buf;
static inline unsigned cats_qtrle__r16(const uint8_t*p)
{
  return (unsigned)p[0] * 256 + p[1];
}
static inline uint32_t cats_qtrle__r32(const uint8_t*p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t cats_qtrle__r64(const uint8_t*p)
{
  return ((uint64_t)cats_qtrle__r32(p) << 32) | cats_qtrle__r32(p + 4);
}
static inline void cats_qtrle__w32(uint8_t*p, uint32_t v)
{
  for (unsigned i = 0; i < 4; i++)p[i] = (uint8_t)(v >> (24 - 8 * i));
}
static inline int cats_qtrle__reserve(cats_qtrle__buf*b, size_t add)
{
  if (b->bad || add > UINT32_MAX - b->n) {
    b->bad = 1;
    return -1;
  }
  size_t need = b->n + add;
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
static inline void cats_qtrle__bytes(cats_qtrle__buf*b, const void*p, size_t n)
{
  if (cats_qtrle__reserve(b, n))return;
  if (n)memcpy(b->p + b->n, p, n);
  b->n += n;
}
static inline void cats_qtrle__zero(cats_qtrle__buf*b, size_t n)
{
  if (cats_qtrle__reserve(b, n))return;
  if (n)memset(b->p + b->n, 0, n);
  b->n += n;
}
static inline void cats_qtrle__be(cats_qtrle__buf*b, uint32_t v, unsigned n)
{
  uint8_t a[4];
  cats_qtrle__w32(a, v);
  cats_qtrle__bytes(b, a + 4 - n, n);
}
static inline void cats_qtrle__wire(cats_qtrle__buf*b, const uint8_t*p, unsigned depth, unsigned count)
{
  unsigned unit = depth == 16 ? 2 : depth == 24 ? 3 : 4;
  size_t bytes = (size_t)unit * count;
  if (cats_qtrle__reserve(b, bytes))return;
  uint8_t*q = b->p + b->n;
  if (depth == 32) {
    for (unsigned i = 0; i < count; i++, p += 4, q += 4) {
      q[0] = p[3];
      q[1] = p[0];
      q[2] = p[1];
      q[3] = p[2];
    }
  } else if (depth == 40) {
    for (size_t i = 0; i < bytes; i++)q[i] = p[i] ^ 255;
  } else memcpy(q, p, bytes);
  b->n += bytes;
}
static inline void cats_qtrle__unwire(uint8_t*q, const uint8_t*p, unsigned depth)
{
  if (depth == 32) {
    q[0] = p[1];
    q[1] = p[2];
    q[2] = p[3];
    q[3] = p[0];
  } else if (depth == 40) {
    for (unsigned i = 0; i < 4; i++)q[i] = p[i] ^ 255;
  } else memcpy(q, p, depth == 16 ? 2 : 3);
}
/* Exact row-cost minimizer. Two segment trees hold suffix cost and suffix
 * cost + j*unit; range minima evaluate all legal literal/repeat/skip lengths
 * in O(width log width) per line. End-of-line can omit unchanged suffix. */
typedef struct {
  uint32_t cost;
  unsigned index;
} cats_qtrle__min;
static inline cats_qtrle__min cats_qtrle__best(cats_qtrle__min a, cats_qtrle__min b)
{
  return a.cost < b.cost || (a.cost == b.cost && a.index > b.index) ? a : b;
}
static inline void cats_qtrle__set(cats_qtrle__min*t, unsigned base, unsigned x, uint32_t cost)
{
  unsigned j = base + x;
  t[j].cost = cost;
  t[j].index = x;
  while (j > 1) {
    j /= 2;
    t[j] = cats_qtrle__best(t[j * 2], t[j * 2 + 1]);
  }
}
static inline cats_qtrle__min cats_qtrle__query(const cats_qtrle__min*t, unsigned base, unsigned a, unsigned b)
{
  cats_qtrle__min v = {UINT32_MAX, 0};
  a += base;
  b += base + 1;
  while (a < b) {
    if (a & 1)v = cats_qtrle__best(v, t[a++]);
    if (b & 1)v = cats_qtrle__best(v, t[--b]);
    a /= 2;
    b /= 2;
  }
  return v;
}
typedef struct {
  cats_qtrle__min *plain,*weighted;
  uint16_t*advance;
  uint8_t*op;
  unsigned base;
} cats_qtrle__dp;
static inline void cats_qtrle__dp_free(cats_qtrle__dp*d)
{
  free(d->plain);
  free(d->weighted);
  free(d->advance);
  free(d->op);
}
static inline int cats_qtrle__dp_init(cats_qtrle__dp*d, unsigned w)
{
  d->base = 1;
  while (d->base <= w)d->base *= 2;
  d->plain = (cats_qtrle__min*)malloc(2 * d->base * sizeof(*d->plain));
  d->weighted = (cats_qtrle__min*)malloc(2 * d->base * sizeof(*d->weighted));
  d->advance = (uint16_t*)malloc(w * sizeof(*d->advance));
  d->op = (uint8_t*)malloc(w);
  if (!d->plain || !d->weighted || !d->advance || !d->op) {
    cats_qtrle__dp_free(d);
    return -1;
  }
  return 0;
}
static inline void cats_qtrle__line(cats_qtrle__buf*b, cats_qtrle__dp*d, const uint8_t*p, const uint8_t*prev, unsigned w, unsigned unit, unsigned depth)
{
  unsigned base = d->base;
  for (unsigned i = 0; i < 2 * base; i++) {
    d->plain[i].cost = d->weighted[i].cost = UINT32_MAX;
    d->plain[i].index = d->weighted[i].index = 0;
  }
  cats_qtrle__set(d->plain, base, w, 1);
  cats_qtrle__set(d->weighted, base, w, 1 + w * unit);
  unsigned repeat = 0, skip = 0;
  for (unsigned ii = w; ii; ii--) {
    unsigned i = ii - 1;
    const uint8_t*q = p + (size_t)i * unit;
    repeat = i + 1 < w && !memcmp(q, q + unit, unit) ? repeat + 1 : 1;
    skip = prev && !memcmp(q, prev + (size_t)i * unit, unit) ? skip + 1 : 0;
    unsigned end = i + 127 < w ? i + 127 : w;
    cats_qtrle__min a = cats_qtrle__query(d->weighted, base, i + 1, end);
    uint32_t cost = a.cost - i * unit + 1;
    unsigned next = a.index, op = 1;
    if (repeat >= 2) {
      end = i + (repeat < 128 ? repeat : 128);
      a = cats_qtrle__query(d->plain, base, i + 2, end);
      uint32_t v = a.cost + 1 + unit;
      if (v < cost) {
        cost = v;
        next = a.index;
        op = 2;
      }
    }
    if (skip) {
      end = i + (skip < 254 ? skip : 254);
      a = cats_qtrle__query(d->plain, base, i + 1, end);
      uint32_t v = a.cost + 2;
      if (v < cost) {
        cost = v;
        next = a.index;
        op = 3;
      }
    }
    if (skip == w - i) {
      cost = 1;
      next = w;
      op = 4;
    }
    d->op[i] = (uint8_t)op;
    d->advance[i] = (uint16_t)(next - i);
    cats_qtrle__set(d->plain, base, i, cost);
    cats_qtrle__set(d->weighted, base, i, cost + i * unit);
  }
  unsigned first = skip < 254 ? skip : 254;
  cats_qtrle__min a = cats_qtrle__query(d->plain, base, 0, first);
  unsigned x = a.index;
  cats_qtrle__be(b, x + 1, 1);
  while (x < w && !b->bad) {
    unsigned n = d->advance[x], op = d->op[x];
    if (op == 4)break;
    if (op == 1) {
      cats_qtrle__be(b, n, 1);
      cats_qtrle__wire(b, p + (size_t)x * unit, depth, n);
    } else if (op == 2) {
      cats_qtrle__be(b, 256 - n, 1);
      cats_qtrle__wire(b, p + (size_t)x * unit, depth, 1);
    } else {
      cats_qtrle__be(b, 0, 1);
      cats_qtrle__be(b, n + 1, 1);
    }
    x += n;
  }
  cats_qtrle__be(b, 255, 1);
}
static inline int cats_qtrle_encode_packet(const uint8_t*p, size_t n, const uint8_t*prev, size_t pn, const cats_qtrle_config*c, uint8_t**out, size_t*bytes)
{
  size_t raw = cats_qtrle_frame_bytes(c);
  if (!p || !out || !bytes || !raw || n != raw || (prev ? pn != raw : pn != 0))return -1;
  if (c->depth == 16)for (size_t i = 0; i < n; i += 2)if (p[i] & 128)return -1;
  unsigned unit = cats_qtrle__unit(c), w = cats_qtrle__width(c), start = 0, end = c->height;
  size_t row = (size_t)unit * w;
  cats_qtrle__buf b = {NULL, 0, 0, 0};
  cats_qtrle__zero(&b, 4);
  if (prev) {
    while (start < end && !memcmp(p + (size_t)start * row, prev + (size_t)start * row, row))start++;
    while (end > start && !memcmp(p + (size_t)(end - 1) * row, prev + (size_t)(end - 1) * row, row))end--;
  }
  if (start == end) {
    cats_qtrle__be(&b, 0, 2);
    cats_qtrle__be(&b, 0, 1);
  } else {
    /* A range header costs eight bytes. Each unchanged full line costs two. */
    if (start + c->height - end > 4) {
      cats_qtrle__be(&b, 8, 2);
      cats_qtrle__be(&b, start, 2);
      cats_qtrle__zero(&b, 2);
      cats_qtrle__be(&b, end - start, 2);
      cats_qtrle__zero(&b, 2);
    } else {
      cats_qtrle__be(&b, 0, 2);
      start = 0;
      end = c->height;
    }
    cats_qtrle__dp d;
    if (cats_qtrle__dp_init(&d, w)) {
      free(b.p);
      return -2;
    }
    for (unsigned y = start; y < end && !b.bad; y++)cats_qtrle__line(&b, &d, p + (size_t)y * row, prev ? prev + (size_t)y * row : NULL, w, unit, c->depth);
    cats_qtrle__dp_free(&d);
    cats_qtrle__be(&b, 0, 1);
  }
  if (b.bad || b.n >= UINT32_C(0x40000000)) {
    free(b.p);
    return -2;
  }
  cats_qtrle__w32(b.p, (uint32_t)b.n);
  *out = b.p;
  *bytes = b.n;
  return 0;
}
static inline int cats_qtrle_decode_packet(const uint8_t*p, size_t n, const uint8_t*prev, size_t pn, const cats_qtrle_config*c, uint8_t**out, size_t*bytes)
{
  size_t raw = cats_qtrle_frame_bytes(c);
  if (!p || !out || !bytes || !raw || n < 4 || (prev ? pn != raw : pn != 0))return -1;
  size_t size = cats_qtrle__r32(p)&UINT32_C(0x3fffffff);
  if (size != n)return -1;
  uint8_t*q = (uint8_t*)malloc(raw);
  if (!q)return -2;
  if (prev)memcpy(q, prev, raw);
  if (n < 8) {
    if (!prev) {
      free(q);
      return -1;
    }
    *out = q;
    *bytes = raw;
    return 0;
  }
  unsigned flags = cats_qtrle__r16(p + 4), start = 0, lines = c->height, unit = cats_qtrle__unit(c), w = cats_qtrle__width(c);
  size_t pos = 6;
  if (flags == 8) {
    if (n < 14 || !prev) {
      free(q);
      return -1;
    }
    start = cats_qtrle__r16(p + 6);
    lines = cats_qtrle__r16(p + 10);
    pos = 14;
    if (start > c->height || lines > c->height - start) {
      free(q);
      return -1;
    }
  } else if (flags != 0) {
    free(q);
    return -1;
  }
  for (unsigned y = start; y < start + lines; y++) {
    if (pos >= n) {
      free(q);
      return -1;
    }
    unsigned sk = p[pos++];
    if (!sk) {
      if (!prev) {
        free(q);
        return -1;
      }
      goto finish;
    }
    unsigned x = sk - 1;
    if (x > w || (!prev && x)) {
      free(q);
      return -1;
    }
    uint8_t*row = q + (size_t)y * w * unit;
    for (;;) {
      if (pos >= n) {
        free(q);
        return -1;
      }
      unsigned op = p[pos++];
      if (op == 255) {
        if (!prev && x != w) {
          free(q);
          return -1;
        }
        break;
      }
      if (!op) {
        if (pos >= n || !prev || !p[pos]) {
          free(q);
          return -1;
        }
        unsigned k = p[pos++] - 1;
        if (k > w - x) {
          free(q);
          return -1;
        }
        x += k;
        continue;
      }
      unsigned repeat = op >= 128, count = repeat ? 256 - op : op;
      size_t need = (size_t)(repeat ? 1 : count) * unit;
      if (count > w - x || need > n - pos) {
        free(q);
        return -1;
      }
      for (unsigned j = 0; j < count; j++) {
        const uint8_t*v = p + pos + (repeat ? 0 : (size_t)j * unit);
        if (c->depth == 16 && (v[0] & 128)) {
          free(q);
          return -1;
        }
        cats_qtrle__unwire(row + (size_t)(x + j)*unit, v, c->depth);
      }
      pos += need;
      x += count;
    }
  }
  if (pos < n && p[pos] == 0)pos++;
finish:
  /* A few legacy files align the packet with zero bytes. */
  if (n - pos > 3) {
    free(q);
    return -1;
  }
  while (pos < n)if (p[pos++]) {
      free(q);
      return -1;
    }
  *out = q;
  *bytes = raw;
  return 0;
}
/* MOV writer: version-zero headers, one constant-rate video track, one sample
 * per chunk, 32-bit offsets. Keyframe table reflects configured GOP. */
static inline size_t cats_qtrle__atom(cats_qtrle__buf*b, const char*tag)
{
  size_t at = b->n;
  cats_qtrle__zero(b, 4);
  cats_qtrle__bytes(b, tag, 4);
  return at;
}
static inline void cats_qtrle__close(cats_qtrle__buf*b, size_t at)
{
  if (!b->bad)cats_qtrle__w32(b->p + at, (uint32_t)(b->n - at));
}
static inline void cats_qtrle__matrix(cats_qtrle__buf*b)
{
  for (unsigned i = 0; i < 9; i++)cats_qtrle__be(b, i == 0 || i == 4 ? 0x10000 : i == 8 ? 0x40000000 : 0, 4);
}
static inline int cats_qtrle_encode_mov(const uint8_t*p, size_t n, const cats_qtrle_config*c, uint8_t**out, size_t*bytes, cats_qtrle_stats*stats)
{
  size_t raw = cats_qtrle_frame_bytes(c);
  if (!p || !out || !bytes || !raw || !n || n % raw || n > CATS_QTRLE_RAW_LIMIT || !c->fps_num || !c->fps_den || !c->gop)return -1;
  unsigned frames = (unsigned)(n / raw);
  uint64_t duration = (uint64_t)frames * c->fps_den;
  if (duration > UINT32_MAX)return -1;
  uint32_t*offset = (uint32_t*)malloc((size_t)frames * sizeof(*offset)),*length = (uint32_t*)malloc((size_t)frames * sizeof(*length));
  if (!offset || !length) {
    free(offset);
    free(length);
    return -2;
  }
  cats_qtrle__buf b = {NULL, 0, 0, 0};
  cats_qtrle_stats st;
  memset(&st, 0, sizeof(st));
  size_t a = cats_qtrle__atom(&b, "ftyp");
  cats_qtrle__bytes(&b, "qt  ", 4);
  cats_qtrle__zero(&b, 4);
  cats_qtrle__bytes(&b, "qt  ", 4);
  cats_qtrle__close(&b, a);
  size_t mdat = cats_qtrle__atom(&b, "mdat");
  for (unsigned f = 0; f < frames && !b.bad; f++) {
    int key = f % c->gop == 0;
    const uint8_t*cur = p + (size_t)f * raw,*prev = key ? NULL : cur - raw;
    uint8_t*q = NULL;
    size_t qn;
    int rc = cats_qtrle_encode_packet(cur, raw, prev, prev ? raw : 0, c, &q, &qn);
    if (rc) {
      free(b.p);
      free(offset);
      free(length);
      return rc;
    }
    offset[f] = (uint32_t)b.n;
    length[f] = (uint32_t)qn;
    cats_qtrle__bytes(&b, q, qn);
    free(q);
    if (key)st.keyframes++;
    else {
      st.delta_frames++;
      if (qn < 8)st.duplicate_frames++;
    }
  }
  cats_qtrle__close(&b, mdat);
  if (b.bad) {
    free(b.p);
    free(offset);
    free(length);
    return -2;
  }
  size_t moov = cats_qtrle__atom(&b, "moov"), mvhd = cats_qtrle__atom(&b, "mvhd");
  cats_qtrle__zero(&b, 12);
  cats_qtrle__be(&b, c->fps_num, 4);
  cats_qtrle__be(&b, (uint32_t)duration, 4);
  cats_qtrle__be(&b, 0x10000, 4);
  cats_qtrle__be(&b, 0x100, 2);
  cats_qtrle__zero(&b, 10);
  cats_qtrle__matrix(&b);
  cats_qtrle__zero(&b, 24);
  cats_qtrle__be(&b, 2, 4);
  cats_qtrle__close(&b, mvhd);
  size_t trak = cats_qtrle__atom(&b, "trak"), tkhd = cats_qtrle__atom(&b, "tkhd");
  cats_qtrle__be(&b, 7, 4);
  cats_qtrle__zero(&b, 8);
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, (uint32_t)duration, 4);
  cats_qtrle__zero(&b, 16);
  cats_qtrle__matrix(&b);
  cats_qtrle__be(&b, c->width << 16, 4);
  cats_qtrle__be(&b, c->height << 16, 4);
  cats_qtrle__close(&b, tkhd);
  size_t mdia = cats_qtrle__atom(&b, "mdia"), mdhd = cats_qtrle__atom(&b, "mdhd");
  cats_qtrle__zero(&b, 12);
  cats_qtrle__be(&b, c->fps_num, 4);
  cats_qtrle__be(&b, (uint32_t)duration, 4);
  cats_qtrle__zero(&b, 4);
  cats_qtrle__close(&b, mdhd);
  size_t hdlr = cats_qtrle__atom(&b, "hdlr");
  cats_qtrle__zero(&b, 4);
  cats_qtrle__bytes(&b, "mhlrvide", 8);
  cats_qtrle__zero(&b, 12);
  cats_qtrle__be(&b, 0, 1);
  cats_qtrle__close(&b, hdlr);
  size_t minf = cats_qtrle__atom(&b, "minf"), vmhd = cats_qtrle__atom(&b, "vmhd");
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__zero(&b, 8);
  cats_qtrle__close(&b, vmhd);
  size_t dinf = cats_qtrle__atom(&b, "dinf"), dref = cats_qtrle__atom(&b, "dref");
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, 1, 4);
  size_t url = cats_qtrle__atom(&b, "url ");
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__close(&b, url);
  cats_qtrle__close(&b, dref);
  cats_qtrle__close(&b, dinf);
  size_t stbl = cats_qtrle__atom(&b, "stbl"), stsd = cats_qtrle__atom(&b, "stsd");
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, 1, 4);
  size_t entry = cats_qtrle__atom(&b, "rle ");
  cats_qtrle__zero(&b, 6);
  cats_qtrle__be(&b, 1, 2);
  cats_qtrle__zero(&b, 16);
  cats_qtrle__be(&b, c->width, 2);
  cats_qtrle__be(&b, c->height, 2);
  cats_qtrle__be(&b, 0x480000, 4);
  cats_qtrle__be(&b, 0x480000, 4);
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, 1, 2);
  cats_qtrle__be(&b, 9, 1);
  cats_qtrle__bytes(&b, "Animation", 9);
  cats_qtrle__zero(&b, 22);
  cats_qtrle__be(&b, c->depth, 2);
  cats_qtrle__be(&b, 65535, 2);
  cats_qtrle__close(&b, entry);
  cats_qtrle__close(&b, stsd);
  size_t stts = cats_qtrle__atom(&b, "stts");
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__be(&b, frames, 4);
  cats_qtrle__be(&b, c->fps_den, 4);
  cats_qtrle__close(&b, stts);
  size_t stsc = cats_qtrle__atom(&b, "stsc");
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__be(&b, 1, 4);
  cats_qtrle__close(&b, stsc);
  size_t stsz = cats_qtrle__atom(&b, "stsz");
  cats_qtrle__zero(&b, 8);
  cats_qtrle__be(&b, frames, 4);
  for (unsigned f = 0; f < frames; f++)cats_qtrle__be(&b, length[f], 4);
  cats_qtrle__close(&b, stsz);
  size_t stco = cats_qtrle__atom(&b, "stco");
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, frames, 4);
  for (unsigned f = 0; f < frames; f++)cats_qtrle__be(&b, offset[f], 4);
  cats_qtrle__close(&b, stco);
  size_t stss = cats_qtrle__atom(&b, "stss");
  cats_qtrle__zero(&b, 4);
  cats_qtrle__be(&b, (uint32_t)st.keyframes, 4);
  for (unsigned f = 0; f < frames; f++)if (f % c->gop == 0)cats_qtrle__be(&b, f + 1, 4);
  cats_qtrle__close(&b, stss);
  cats_qtrle__close(&b, stbl);
  cats_qtrle__close(&b, minf);
  cats_qtrle__close(&b, mdia);
  cats_qtrle__close(&b, trak);
  cats_qtrle__close(&b, moov);
  free(offset);
  free(length);
  if (b.bad) {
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
/* Bounded MOV reader. One rle track; standard stsz/stsc/stco or co64 and
 * stss. Returns samples in decoding order (no edit-list timeline processing).
 * Requires self-contained data references, no fragmented movies. */
typedef struct {
  const uint8_t*p;
  size_t n, pos;
} cats_qtrle__in;
static inline int cats_qtrle__id(const uint8_t*p, const char*s)
{
  return !memcmp(p, s, 4);
}
static inline int cats_qtrle__read(cats_qtrle__in*r, const uint8_t**tag, cats_qtrle__in*b)
{
  if (r->pos > r->n || r->n - r->pos < 8)return -1;
  const uint8_t*p = r->p + r->pos;
  uint64_t n = cats_qtrle__r32(p);
  unsigned head = 8;
  if (n == 1) {
    if (r->n - r->pos < 16)return -1;
    n = cats_qtrle__r64(p + 8);
    head = 16;
  } else if (!n)n = r->n - r->pos;
  if (n < head || n > r->n - r->pos)return -1;
  *tag = p + 4;
  b->p = p + head;
  b->n = (size_t)n - head;
  b->pos = 0;
  r->pos += (size_t)n;
  return 0;
}
static inline int cats_qtrle__find(cats_qtrle__in r, const char*tag, cats_qtrle__in*out)
{
  const uint8_t*t;
  unsigned seen = 0;
  while (r.pos < r.n) {
    cats_qtrle__in b;
    if (cats_qtrle__read(&r, &t, &b))return -1;
    if (cats_qtrle__id(t, tag)) {
      if (seen++)return -1;
      *out = b;
    }
  }
  return seen ? 0 : 1;
}
static inline int cats_qtrle__inside_mdat(cats_qtrle__in r, size_t off, size_t n)
{
  const uint8_t*tag;
  while (r.pos < r.n) {
    cats_qtrle__in b;
    if (cats_qtrle__read(&r, &tag, &b))return 0;
    if (cats_qtrle__id(tag, "mdat")) {
      size_t a = (size_t)(b.p - r.p);
      if (off >= a && off - a <= b.n && n <= b.n - (off - a))return 1;
    }
  }
  return 0;
}
static inline int cats_qtrle__table(cats_qtrle__in b, unsigned width, uint32_t*count)
{
  if (b.n < 8 || cats_qtrle__r32(b.p))return -1;
  *count = cats_qtrle__r32(b.p + 4);
  return (size_t) * count > (b.n - 8) / width || b.n != 8 + (size_t) * count * width ? -1 : 0;
}
static inline int cats_qtrle__track(cats_qtrle__in tr, cats_qtrle_config*c, cats_qtrle__in*stbl)
{
  cats_qtrle__in mdia, minf, stsd, mdhd, hdlr, entry, dinf, dref, ref;
  const uint8_t*id;
  if (cats_qtrle__find(tr, "mdia", &mdia) || cats_qtrle__find(mdia, "hdlr", &hdlr) || hdlr.n < 12)return -1;
  if (!cats_qtrle__id(hdlr.p + 8, "vide"))return 1;
  if (cats_qtrle__find(mdia, "minf", &minf) || cats_qtrle__find(minf, "stbl", stbl) || cats_qtrle__find(*stbl, "stsd", &stsd) || stsd.n < 8)return -1;
  if (cats_qtrle__r32(stsd.p) || cats_qtrle__r32(stsd.p + 4) != 1)return -1;
  stsd.pos = 8;
  if (cats_qtrle__read(&stsd, &id, &entry))return -1;
  if (!cats_qtrle__id(id, "rle "))return 1;
  if (entry.n < 78 || cats_qtrle__r16(entry.p + 6) != 1)return -1;
  memset(c, 0, sizeof(*c));
  c->width = cats_qtrle__r16(entry.p + 24);
  c->height = cats_qtrle__r16(entry.p + 26);
  c->depth = cats_qtrle__r16(entry.p + 74);
  if (!cats_qtrle_frame_bytes(c) || (c->depth == 40 && cats_qtrle__r16(entry.p + 76) != 65535))return -1;
  if (cats_qtrle__find(minf, "dinf", &dinf) || cats_qtrle__find(dinf, "dref", &dref) || dref.n < 8 || cats_qtrle__r32(dref.p + 4) < 1)return -1;
  dref.pos = 8;
  if (cats_qtrle__read(&dref, &id, &ref) || ref.n < 4 || !(cats_qtrle__r32(ref.p) & 1))return -1;
  if (cats_qtrle__find(mdia, "mdhd", &mdhd) == 0 && mdhd.n >= 20) {
    if (mdhd.p[0] == 0)c->fps_num = cats_qtrle__r32(mdhd.p + 12);
    else if (mdhd.p[0] == 1 && mdhd.n >= 32)c->fps_num = cats_qtrle__r32(mdhd.p + 20);
  }
  return 0;
}
static inline int cats_qtrle_decode_mov(const uint8_t*p, size_t n, size_t max, uint8_t**out, size_t*bytes, size_t*frames, cats_qtrle_config*config)
{
  if (!p || !out || !bytes || !frames || !max || n < 8)return -1;
  cats_qtrle__in file = {p, n, 0}, moov, stbl, tr, stsz, stsc, stco, stss, stts;
  const uint8_t*id;
  cats_qtrle_config c;
  if (cats_qtrle__find(file, "moov", &moov))return -1;
  unsigned found = 0;
  while (moov.pos < moov.n) {
    if (cats_qtrle__read(&moov, &id, &tr))return -1;
    if (cats_qtrle__id(id, "trak")) {
      cats_qtrle_config cc;
      cats_qtrle__in b;
      int rc = cats_qtrle__track(tr, &cc, &b);
      if (rc < 0)return -1;
      if (!rc) {
        if (found++)return -1;
        c = cc;
        stbl = b;
      }
    }
  }
  if (!found || cats_qtrle__find(stbl, "stsz", &stsz) || cats_qtrle__find(stbl, "stsc", &stsc) || stsz.n < 12 || cats_qtrle__r32(stsz.p))return -1;
  uint32_t fixed = cats_qtrle__r32(stsz.p + 4), nf = cats_qtrle__r32(stsz.p + 8), chunks = 0, sc = 0, keys = 0;
  size_t raw = cats_qtrle_frame_bytes(&c);
  if (!nf || nf > max / raw || nf > SIZE_MAX / raw || (!fixed && (nf > (stsz.n - 12) / 4 || stsz.n != 12 + (size_t)nf * 4)) || (fixed && stsz.n != 12))return -1;
  int co64 = cats_qtrle__find(stbl, "stco", &stco);
  if (co64 < 0)return -1;
  if (co64 && cats_qtrle__find(stbl, "co64", &stco))return -1;
  if (cats_qtrle__table(stco, co64 ? 8 : 4, &chunks) || !chunks || cats_qtrle__table(stsc, 12, &sc) || !sc)return -1;
  int haskeys = cats_qtrle__find(stbl, "stss", &stss);
  if (haskeys < 0)return -1;
  haskeys = !haskeys;
  if (haskeys) {
    if (cats_qtrle__table(stss, 4, &keys) || !keys || cats_qtrle__r32(stss.p + 8) != 1)return -1;
    uint32_t last = 0;
    for (unsigned i = 0; i < keys; i++) {
      uint32_t k = cats_qtrle__r32(stss.p + 8 + (size_t)i * 4);
      if (k <= last || k > nf)return -1;
      last = k;
    }
  }
  if (cats_qtrle__find(stbl, "stts", &stts) == 0 && stts.n == 16 && cats_qtrle__r32(stts.p + 4) == 1)c.fps_den = cats_qtrle__r32(stts.p + 12);
  uint32_t last = 0;
  for (unsigned i = 0; i < sc; i++) {
    const uint8_t*a = stsc.p + 8 + (size_t)i * 12;
    uint32_t first = cats_qtrle__r32(a);
    if (first <= last || first > chunks || (!i && first != 1) || !cats_qtrle__r32(a + 4) || cats_qtrle__r32(a + 8) != 1)return -1;
    last = first;
  }
  uint8_t*q = (uint8_t*)malloc((size_t)nf * raw);
  if (!q)return -2;
  unsigned f = 0, si = 0, ki = 0;
  for (unsigned j = 0; j < chunks; j++) {
    if (si + 1 < sc && cats_qtrle__r32(stsc.p + 8 + (size_t)(si + 1) * 12) == j + 1)si++;
    uint32_t per = cats_qtrle__r32(stsc.p + 12 + (size_t)si * 12);
    if (per > nf - f) {
      free(q);
      return -1;
    }
    uint64_t off = co64 ? cats_qtrle__r64(stco.p + 8 + (size_t)j * 8) : cats_qtrle__r32(stco.p + 8 + (size_t)j * 4);
    for (unsigned k = 0; k < per; k++, f++) {
      uint32_t sz = fixed ? fixed : cats_qtrle__r32(stsz.p + 12 + (size_t)f * 4);
      if (off > n || sz > n - (size_t)off || !cats_qtrle__inside_mdat(file, (size_t)off, sz)) {
        free(q);
        return -1;
      }
      int key = !haskeys || (ki < keys && cats_qtrle__r32(stss.p + 8 + (size_t)ki * 4) == f + 1);
      if (haskeys && key)ki++;
      uint8_t*a = NULL;
      size_t an;
      const uint8_t*prev = key || !f ? NULL : q + (size_t)(f - 1) * raw;
      int rc = cats_qtrle_decode_packet(p + (size_t)off, sz, prev, prev ? raw : 0, &c, &a, &an);
      if (rc) {
        free(q);
        return rc;
      }
      memcpy(q + (size_t)f * raw, a, an);
      free(a);
      off += sz;
    }
  }
  if (f != nf || (haskeys && ki != keys)) {
    free(q);
    return -1;
  }
  *out = q;
  *bytes = (size_t)nf * raw;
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
#ifndef CATS_QTRLE_API_V1
#define CATS_QTRLE_API_V1

static inline int cats_qtrle_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_qtrle_config c;
  uint8_t *pixels = NULL;
  size_t bytes = 0, frames = 0, i;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 8 || (memcmp(src + 4, "ftyp", 4) && memcmp(src + 4, "moov", 4) &&
                memcmp(src + 4, "mdat", 4) && memcmp(src + 4, "wide", 4) &&
                memcmp(src + 4, "free", 4) && memcmp(src + 4, "skip", 4))) {
    return CATS_ERR_FORMAT;
  }
  int rc = cats_qtrle_decode_mov(src, n, CATS_QTRLE_RAW_LIMIT, &pixels, &bytes, &frames, &c);
  if (rc) {
    return rc == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  }
  if (c.depth != 32) {
    size_t count = (size_t)c.width * c.height * frames;
    uint8_t *rgba = (uint8_t *)malloc(count * 4);
    if (!rgba) {
      free(pixels);
      return CATS_ERR_NOMEM;
    }
    for (i = 0; i < count; i++) {
      uint8_t *d = rgba + i * 4;
      if (c.depth == 24) {
        memcpy(d, pixels + i * 3, 3);
      } else if (c.depth == 40) {
        d[0] = d[1] = d[2] = pixels[i];
      } else {
        unsigned v = cats_qtrle__r16(pixels + i * 2);
        unsigned r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
        d[0] = (uint8_t)((r << 3) | (r >> 2));
        d[1] = (uint8_t)((g << 3) | (g >> 2));
        d[2] = (uint8_t)((b << 3) | (b >> 2));
      }
      d[3] = 255;
    }
    free(pixels);
    pixels = rgba;
  }
  out->width = c.width;
  out->height = c.height;
  out->frames = frames;
  out->fps_num = c.fps_num && c.fps_den ? c.fps_num : 25;
  out->fps_den = c.fps_num && c.fps_den ? c.fps_den : 1;
  out->rgba = pixels;
  return CATS_OK;
}

static inline int cats_qtrle_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)opt;
  if (!in || !in->rgba || !in->frames || !out || !out_n) {
    return CATS_ERR_ARG;
  }
  cats_qtrle_config c = {in->width, in->height, 32, in->fps_num, in->fps_den, 12};
  if (!c.fps_num || !c.fps_den) {
    c.fps_num = 25;
    c.fps_den = 1;
  }
  size_t bytes = cats_qtrle_frame_bytes(&c);
  if (!bytes || in->frames > CATS_QTRLE_RAW_LIMIT / bytes) {
    return CATS_ERR_ARG;
  }
  int rc = cats_qtrle_encode_mov(in->rgba, bytes * in->frames, &c, out, out_n, NULL);
  return rc == -2 ? CATS_ERR_NOMEM : rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_QTRLE_API_V1 */

/* ==== cats common API (end) ==== */
