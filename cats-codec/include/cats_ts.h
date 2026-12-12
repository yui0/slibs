/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * MPEG-2 transport stream (.ts / .m2ts) demuxer for the streaming decoders.
 * One pass over a memory-mapped file collects
 *   - the H.264 video (stream_type 0x1b) as a list of access units, each a run of
 *     payload segments pointing into the file (no copy of the video), and
 *   - the ADTS AAC audio (stream_type 0x0f) copied into one small buffer.
 * cats_m4s_video_open_ts() (cats_avc.h) and cats_m4s_audio_open_ts() (cats_aac.h) take the result.
 */
#ifndef CATS_TS_H
#define CATS_TS_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint64_t off; uint32_t len; } cats_ts_seg;

typedef struct {
  const uint8_t *file;
  cats_ts_seg *seg;             /* video payload pieces */
  size_t nseg, cseg;
  uint32_t *au;                 /* first segment of each video access unit; au[count] == nseg */
  int64_t *pts;                 /* per video AU, -1 if absent */
  size_t count, cau;
  uint8_t *aes;                 /* audio elementary stream (ADTS) */
  size_t an, acap;
} cats_ts;

static inline void cats_ts_free(cats_ts *t)
{
  if (!t) return;
  free(t->seg); free(t->au); free(t->pts); free(t->aes);
  free(t);
}

/* Packet layout: returns the stride (188/192/204) or 0. *head = bytes before the sync byte's 188-byte packet. */
static inline unsigned cats_ts__layout(const uint8_t *p, size_t n, unsigned *head)
{
  static const unsigned strides[3] = {188, 192, 204};
  for (int s = 0; s < 3; ++s) {
    unsigned st = strides[s], h = st == 192 ? 4 : 0;
    if (n < (size_t)st * 6) continue;
    int ok = 1;
    for (int i = 0; i < 6 && ok; ++i) ok = p[h + (size_t)i * st] == 0x47;
    if (ok) { *head = h; return st; }
  }
  return 0;
}

static inline int cats_ts_probe(const uint8_t *p, size_t n)
{
  unsigned h;
  return p && cats_ts__layout(p, n, &h) != 0;
}

static inline int64_t cats_ts__pts(const uint8_t *p)
{
  return ((int64_t)(p[0] >> 1 & 7) << 30) | ((int64_t)p[1] << 22) | ((int64_t)(p[2] >> 1) << 15) |
         ((int64_t)p[3] << 7) | (p[4] >> 1);
}

static inline int cats_ts__add_seg(cats_ts *t, uint64_t off, uint32_t len)
{
  if (t->nseg == t->cseg) {
    size_t c = t->cseg ? t->cseg * 2 : 65536;
    cats_ts_seg *s = (cats_ts_seg *)realloc(t->seg, c * sizeof *s);
    if (!s) return -1;
    t->seg = s; t->cseg = c;
  }
  t->seg[t->nseg].off = off;
  t->seg[t->nseg].len = len;
  t->nseg++;
  return 0;
}

static inline int cats_ts__new_au(cats_ts *t, int64_t pts)
{
  if (t->count + 2 > t->cau) {
    size_t c = t->cau ? t->cau * 2 : 8192;
    uint32_t *a = (uint32_t *)realloc(t->au, c * sizeof *a);
    if (!a) return -1;
    t->au = a;
    int64_t *q = (int64_t *)realloc(t->pts, c * sizeof *q);
    if (!q) return -1;
    t->pts = q;
    t->cau = c;
  }
  t->au[t->count] = (uint32_t)t->nseg;
  t->pts[t->count] = pts;
  t->count++;
  return 0;
}

static inline int cats_ts__add_audio(cats_ts *t, const uint8_t *p, size_t n)
{
  if (t->an + n > t->acap) {
    size_t c = t->acap ? t->acap * 2 : (size_t)1 << 20;
    while (c < t->an + n) c *= 2;
    uint8_t *b = (uint8_t *)realloc(t->aes, c);
    if (!b) return -1;
    t->aes = b; t->acap = c;
  }
  memcpy(t->aes + t->an, p, n);
  t->an += n;
  return 0;
}

/* Walks the whole file. Returns NULL if it is not a TS or has neither H.264 nor ADTS AAC. */
/* vtype: PMT stream_type of the video elementary stream to collect (0x1b H.264, 0x24 H.265) */
static inline cats_ts *cats_ts_open_vtype(const uint8_t *file, size_t n, unsigned vtype)
{
  unsigned head;
  unsigned stride = cats_ts__layout(file, n, &head);
  if (!stride) return NULL;
  size_t total = n / stride;
  int vpid = -1, apid = -1, pmt = -1;
  /* PAT, then PMT: both appear within the first moments of a broadcast capture */
  for (size_t i = 0; i < total && i < 20000 && (vpid < 0 && apid < 0); ++i) {
    const uint8_t *k = file + i * stride + head;
    if (k[0] != 0x47 || !(k[1] & 0x40)) continue;
    int pid = (k[1] & 0x1f) << 8 | k[2];
    unsigned afc = k[3] >> 4 & 3;
    if (!(afc & 1)) continue;
    const uint8_t *q = k + 4;
    if (afc & 2) q += 1 + k[4];
    if (q >= k + 188) continue;
    q += 1 + q[0];                                  /* pointer_field */
    if (q + 12 > k + 188) continue;
    if (pid == 0 && q[0] == 0 && pmt < 0) {
      size_t sl = (size_t)(q[1] & 15) << 8 | q[2];
      for (size_t o = 8; o + 4 <= sl - 1 + 3 && q + o + 4 <= k + 188; o += 4)
        if ((q[o] << 8 | q[o + 1]) != 0) { pmt = (q[o + 2] & 0x1f) << 8 | q[o + 3]; break; }
    } else if (pid == pmt && q[0] == 2) {
      size_t sl = (size_t)(q[1] & 15) << 8 | q[2];
      size_t pil = (size_t)(q[10] & 15) << 8 | q[11], o = 12 + pil;
      while (o + 5 <= sl - 1 + 3 && q + o + 5 <= k + 188) {
        unsigned ty = q[o];
        int sp = (q[o + 1] & 0x1f) << 8 | q[o + 2];
        size_t el = (size_t)(q[o + 3] & 15) << 8 | q[o + 4];
        if (ty == vtype && vpid < 0) vpid = sp;
        if (ty == 0x0f && apid < 0) apid = sp;
        o += 5 + el;
      }
    }
  }
  if (vpid < 0 && apid < 0) return NULL;
  cats_ts *t = (cats_ts *)calloc(1, sizeof *t);
  if (!t) return NULL;
  t->file = file;
  int vstarted = 0, astarted = 0;
  for (size_t i = 0; i < total; ++i) {
    const uint8_t *k = file + i * stride + head;
    if (k[0] != 0x47) continue;
    int pid = (k[1] & 0x1f) << 8 | k[2];
    if (pid != vpid && pid != apid) continue;
    if (k[1] & 0x80) continue;                      /* transport error */
    unsigned afc = k[3] >> 4 & 3;
    if (!(afc & 1)) continue;
    size_t po = 4;
    if (afc & 2) po += 1 + k[4];
    if (po >= 188) continue;
    const uint8_t *q = k + po;
    size_t len = 188 - po;
    int pusi = k[1] & 0x40;
    int64_t pts = -1;
    if (pusi) {
      if (len < 9 || q[0] || q[1] || q[2] != 1) continue;
      size_t hl = 9 + q[8];
      if (hl > len) continue;
      if ((q[7] & 0x80) && q[8] >= 5) pts = cats_ts__pts(q + 9);
      q += hl; len -= hl;
    }
    if (pid == vpid) {
      if (pusi) { if (cats_ts__new_au(t, pts)) goto fail; vstarted = 1; }
      if (!vstarted || !len) continue;
      if (cats_ts__add_seg(t, (uint64_t)(q - file), (uint32_t)len)) goto fail;
    } else {
      if (pusi) astarted = 1;
      if (!astarted || !len) continue;
      if (cats_ts__add_audio(t, q, len)) goto fail;
    }
  }
  if (t->count) t->au[t->count] = (uint32_t)t->nseg;   /* sentinel; capacity is guaranteed by new_au */
  return t;
fail:
  cats_ts_free(t);
  return NULL;
}

static inline cats_ts *cats_ts_open(const uint8_t *file, size_t n) { return cats_ts_open_vtype(file, n, 0x1b); }

#endif /* CATS_TS_H */
