/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

/* cats_avi.h - AVI (RIFF) demuxer plus a streaming MS-MPEG4 v3 video reader.
 *
 *   cats_avis *v = cats_avis_open(file, n);          // NULL if there is no supported video stream
 *   cats_avis_get(v, display_frame, rgba);           // RGBA, width*height*4
 *   uint8_t *a = cats_avis_audio(v, &bytes, &fmt);   // MP3 / AC-3 / PCM(as WAV) stream, malloc'd, or NULL
 *   cats_avis_close(v);
 *
 * Video: MS-MPEG4 v1 (MPG4 / DIV1 / MP41), v2 (MP42 / DIV2), v3 (DIV3 / DIV4 / DIV5 / DIV6 / MP43 / MPG3 / COL1), see cats_msmpeg4.h.
 * The whole file is walked once (the 'idx1' index is not needed, so truncated files still play).
 * `file` must stay mapped for the lifetime of the reader. */
#ifndef CATS_AVI_H
#define CATS_AVI_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "cats_msmpeg4.h"

typedef struct {
  uint32_t off, size;
  uint8_t key;
} cats_avis__pkt;

typedef struct {
  const uint8_t *src;
  size_t n;
  unsigned width, height, fps_num, fps_den;
  int ver;                      /* MS-MPEG4 version of the video stream */
  cats_avis__pkt *pk;
  size_t count, cap;
  uint64_t frames;
  /* audio chunks */
  uint32_t *ao;                 /* offset, size pairs */
  size_t acount, acap, abytes;
  unsigned atag, arate, ach, abits;
  unsigned asc_n, asc[2];       /* AAC AudioSpecificConfig (first two bytes) from the wave format extra data */
  cats_msmp4 *dec;
  int64_t last;                 /* last decoded frame index, -1 if none */
} cats_avis;

static inline uint32_t cats_avis__u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static inline unsigned cats_avis__u16(const uint8_t *p) { return p[0] | p[1] << 8; }

static inline void cats_avis_close(cats_avis *v)
{
  if (!v) return;
  cats_msmp4_free(v->dec);
  free(v->pk);
  free(v->ao);
  free(v);
}

static inline uint64_t cats_avis_frames(const cats_avis *v) { return v->frames; }

/* FourCC -> MS-MPEG4 version (1, 2, 3), 0 if not one of ours */
static int cats_avis__is_v3(const uint8_t *cc)
{
  static const struct { const char *t; int v; } tags[] = {
    {"MPG4", 1}, {"mpg4", 1}, {"DIV1", 1}, {"div1", 1}, {"MP41", 1}, {"mp41", 1},
    {"MP42", 2}, {"mp42", 2}, {"DIV2", 2}, {"div2", 2},
    {"DIV3", 3}, {"DIV4", 3}, {"DIV5", 3}, {"DIV6", 3}, {"div3", 3}, {"div4", 3}, {"MP43", 3}, {"mp43", 3}, {"MPG3", 3}, {"COL1", 3}, {"COL0", 3}, {"AP41", 3}};
  for (size_t i = 0; i < sizeof tags / sizeof *tags; ++i)
    if (!memcmp(cc, tags[i].t, 4)) return tags[i].v;
  return 0;
}

static int cats_avis__add_video(cats_avis *v, uint32_t off, uint32_t size)
{
  if (v->count == v->cap) {
    size_t nc = v->cap ? v->cap * 2 : 4096;
    cats_avis__pkt *np = (cats_avis__pkt *)realloc(v->pk, nc * sizeof *np);
    if (!np) return -1;
    v->pk = np;
    v->cap = nc;
  }
  cats_avis__pkt *k = &v->pk[v->count++];
  k->off = off;
  k->size = size;
  k->key = size >= 2 && (v->ver == 1 ? size >= 5 && ((v->src[off + 4] >> 1) & 3) == 0 : (v->src[off] >> 6) == 0);       /* picture type 0 = I */
  return 0;
}

static int cats_avis__add_audio(cats_avis *v, uint32_t off, uint32_t size)
{
  if (v->acount == v->acap) {
    size_t nc = v->acap ? v->acap * 2 : 4096;
    uint32_t *np = (uint32_t *)realloc(v->ao, nc * 2 * sizeof *np);
    if (!np) return -1;
    v->ao = np;
    v->acap = nc;
  }
  v->ao[v->acount * 2] = off;
  v->ao[v->acount * 2 + 1] = size;
  v->acount++;
  v->abytes += size;
  return 0;
}

typedef struct {
  int type;                     /* 0 other, 1 video, 2 audio */
  int v3;
} cats_avis__stream;

#define CATS_AVIS_MAX_STREAMS 16

/* walk a chunk list; streams[] is filled by the header list and used by 'movi' */
/* vs/as < 0: not inside 'movi'; 99 inside it (any supported video / audio stream) */
static int cats_avis__walk(cats_avis *v, size_t pos, size_t end, int *cur, cats_avis__stream *st, int *nst, int vs, int as, int depth)
{
  const uint8_t *s = v->src;
  while (pos + 8 <= end) {
    uint32_t sz = cats_avis__u32(s + pos + 4);
    size_t body = pos + 8, next = body + sz + (sz & 1);
    if (body + sz > end) { sz = (uint32_t)(end - body); next = end; }       /* truncated tail */
    if (!memcmp(s + pos, "LIST", 4) || !memcmp(s + pos, "RIFF", 4)) {
      if (sz < 4) { pos = next; continue; }
      if (depth > 6) return -1;
      if (!memcmp(s + body, "strl", 4)) {
        if (*nst < CATS_AVIS_MAX_STREAMS) { cats_avis__stream *c = &st[*nst]; memset(c, 0, sizeof *c); *cur = (*nst)++; }
        else *cur = -1;
        if (cats_avis__walk(v, body + 4, body + sz, cur, st, nst, vs, as, depth + 1)) return -1;
      } else {
        int is_movi = !memcmp(s + body, "movi", 4);
        if (cats_avis__walk(v, body + 4, body + sz, cur, st, nst, is_movi ? 99 : vs, is_movi ? 99 : as, depth + 1)) return -1;
      }
    } else if (!memcmp(s + pos, "avih", 4) && sz >= 40) {
      /* dwMicroSecPerFrame as fallback frame rate */
      uint32_t us = cats_avis__u32(s + body);
      if (us && !v->fps_num) { v->fps_num = 1000000; v->fps_den = us; }
    } else if (!memcmp(s + pos, "strh", 4) && sz >= 28 && *cur >= 0) {
      cats_avis__stream *c = &st[*cur];
      if (!memcmp(s + body, "vids", 4)) {
        c->type = 1;
        c->v3 = cats_avis__is_v3(s + body + 4);
        if (vs < 0 && c->v3) {
          uint32_t sc = cats_avis__u32(s + body + 20), rt = cats_avis__u32(s + body + 24);
          if (sc && rt) { v->fps_num = rt; v->fps_den = sc; }
        }
      } else if (!memcmp(s + body, "auds", 4)) c->type = 2;
    } else if (!memcmp(s + pos, "strf", 4) && *cur >= 0) {
      cats_avis__stream *c = &st[*cur];
      if (c->type == 1 && sz >= 20) {
        int32_t w = (int32_t)cats_avis__u32(s + body + 4), h = (int32_t)cats_avis__u32(s + body + 8);
        c->v3 = cats_avis__is_v3(s + body + 16);
        if (c->v3 && !v->width) { v->ver = c->v3; v->width = (unsigned)w; v->height = (unsigned)(h < 0 ? -h : h); }
      } else if (c->type == 2 && sz >= 16 && !v->atag) {
        v->atag = cats_avis__u16(s + body);
        v->ach = cats_avis__u16(s + body + 2);
        v->arate = cats_avis__u32(s + body + 4);
        v->abits = cats_avis__u16(s + body + 14);
        if (sz >= 20 && cats_avis__u16(s + body + 16) >= 2) { v->asc_n = 2; v->asc[0] = s[body + 18]; v->asc[1] = s[body + 19]; }
      }
    } else if (vs >= 0 && depth >= 1) {
      /* movi chunk: ##dc / ##db / ##wb (a zero-size video chunk is a dropped frame: the previous picture is shown again) */
      int a = s[pos] - '0', b = s[pos + 1] - '0';
      if (a >= 0 && a <= 9 && b >= 0 && b <= 9) {
        int idx = a * 10 + b;
        if (idx < *nst) {
          if (st[idx].type == 1 && st[idx].v3 && (s[pos + 2] == 'd') && (s[pos + 3] == 'c' || s[pos + 3] == 'b')) {
            if (idx == vs || vs == 99) { if (cats_avis__add_video(v, (uint32_t)body, sz)) return -1; }
          } else if (sz && st[idx].type == 2 && s[pos + 2] == 'w' && s[pos + 3] == 'b') {
            if (idx == as || as == 99) { if (cats_avis__add_audio(v, (uint32_t)body, sz)) return -1; }
          }
        }
      }
    }
    pos = next;
  }
  return 0;
}

static inline cats_avis *cats_avis_open(const uint8_t *src, size_t n)
{
  if (n < 64 || memcmp(src, "RIFF", 4) || memcmp(src + 8, "AVI ", 4) || n > 0xfffffff0u) return NULL;
  cats_avis *v = (cats_avis *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->src = src;
  v->n = n;
  v->last = -1;
  cats_avis__stream st[CATS_AVIS_MAX_STREAMS];
  int nst = 0, cur = -1;
  if (cats_avis__walk(v, 0, n, &cur, st, &nst, -1, -1, 0) || !v->count || !v->width || !v->height || v->width > 8192 || v->height > 8192) {
    cats_avis_close(v);
    return NULL;
  }
  if (!v->fps_num || !v->fps_den) { v->fps_num = 30; v->fps_den = 1; }
  v->frames = v->count;
  v->dec = cats_msmp4_new_ver(v->width, v->height, v->ver);
  if (!v->dec) { cats_avis_close(v); return NULL; }
  return v;
}

/* Concatenated audio of the first audio stream (the whole elementary stream, ready for an mp3/ac3/wav reader).
 * *fmt: 'm' mp3 (tag 0x55), 'a' ac3 (0x2000), 'c' AAC as ADTS (0xFF / 0x706D / 0x1600: raw frames get an ADTS header),
 * 'w' wav (PCM, a RIFF header is added); NULL when there is no usable audio. */
static inline uint8_t *cats_avis_audio(const cats_avis *v, size_t *bytes, int *fmt)
{
  if (!v->acount || !v->abytes) return NULL;
  int aac = v->atag == 0xff || v->atag == 0x706d || v->atag == 0x1600 || v->atag == 0x1601;
  int f = aac ? 'c' : v->atag == 0x55 ? 'm' : v->atag == 0x2000 ? 'a' : v->atag == 1 && v->ach && v->arate && (v->abits == 16 || v->abits == 8) ? 'w' : 0;
  if (!f) return NULL;
  size_t hdr = f == 'w' ? 44 : 0;
  uint8_t *o = (uint8_t *)malloc(hdr + v->abytes + (aac ? v->acount * 7 : 0));
  if (!o) return NULL;
  size_t w = hdr;
  for (size_t i = 0; i < v->acount; ++i) {
    const uint8_t *c = v->src + v->ao[i * 2];
    size_t cn = v->ao[i * 2 + 1];
    if (aac && !(cn >= 2 && c[0] == 0xff && (c[1] & 0xf6) == 0xf0)) {        /* raw AAC frame: prepend an ADTS header */
      unsigned aot = v->asc_n ? v->asc[0] >> 3 : 2, fi = v->asc_n ? ((v->asc[0] & 7) << 1 | v->asc[1] >> 7) : 4, ch = v->asc_n ? (v->asc[1] >> 3 & 15) : v->ach;
      size_t fl = cn + 7;
      o[w] = 0xff; o[w + 1] = 0xf1;
      o[w + 2] = (uint8_t)((aot - 1) << 6 | fi << 2 | ch >> 2);
      o[w + 3] = (uint8_t)((ch & 3) << 6 | (fl >> 11 & 3));
      o[w + 4] = (uint8_t)(fl >> 3 & 255);
      o[w + 5] = (uint8_t)((fl & 7) << 5 | 0x1f);
      o[w + 6] = 0xfc;
      w += 7;
    }
    memcpy(o + w, c, cn);
    w += cn;
  }
  if (f == 'w') {
    uint32_t ba = v->ach * v->abits / 8, br = v->arate * ba, ds = (uint32_t)v->abytes, rs = ds + 36;
    memcpy(o, "RIFF", 4); memcpy(o + 4, &rs, 4); memcpy(o + 8, "WAVEfmt ", 8);
    uint32_t fl = 16; memcpy(o + 16, &fl, 4);
    uint16_t t1 = 1, ch = (uint16_t)v->ach, bl = (uint16_t)ba, bt = (uint16_t)v->abits;
    memcpy(o + 20, &t1, 2); memcpy(o + 22, &ch, 2); memcpy(o + 24, &v->arate, 4); memcpy(o + 28, &br, 4);
    memcpy(o + 32, &bl, 2); memcpy(o + 34, &bt, 2); memcpy(o + 36, "data", 4); memcpy(o + 40, &ds, 4);
  }
  *bytes = w;
  *fmt = f;
  return o;
}

static inline int cats_avis_get(cats_avis *v, uint64_t frame, uint8_t *rgba)
{
  if (!v || frame >= v->frames) return -1;
  int64_t f = (int64_t)frame, from;
  if (v->last >= 0 && v->last <= f) {
    int64_t k = f;
    while (k > 0 && !v->pk[k].key) --k;
    from = v->last >= k ? v->last + 1 : k;               /* continue when the running decode is already past the key frame */
  } else {
    from = f;
    while (from > 0 && !v->pk[from].key) --from;
  }
  for (int64_t i = from; i <= f; ++i) {
    const cats_avis__pkt *k = &v->pk[i];
    if (k->size >= 2) cats_msmp4_decode(v->dec, v->src + k->off, k->size);     /* size 0/1: dropped frame, repeat */
    v->last = i;
  }
  if (!v->dec->have_ref) return -1;
  cats_msmp4_rgba(v->dec, rgba);
  return 0;
}

#endif
