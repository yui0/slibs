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
 * Video: Indeo 5 (IV50), see cats_indeo5.h. MS-MPEG4 v1 (MPG4 / DIV1 / MP41), v2 (MP42 / DIV2), v3 (DIV3 / DIV4 / DIV5 / DIV6 / MP43 / MPG3 / COL1), see cats_msmpeg4.h.
 * Audio: mp3, ac3, AAC, PCM and IMA ADPCM (decoded to PCM).
 * The whole file is walked once (the 'idx1' index is not needed, so truncated files still play).
 * `file` must stay mapped for the lifetime of the reader. */
#ifndef CATS_AVI_H
#define CATS_AVI_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "cats_msmpeg4.h"
#include "cats_indeo5.h"
#include "cats_wmv3.h"
#include "cats_ts.h"

typedef struct {
  uint32_t off, size;
  uint8_t key;
} cats_avis__pkt;

typedef struct {
  const uint8_t *src;
  size_t n;
  unsigned width, height, fps_num, fps_den;
  int ver;                      /* MS-MPEG4 version of the video stream (1, 2, 3), or 5: Indeo 5 */
  cats_avis__pkt *pk;
  size_t count, cap;
  uint64_t frames;
  /* audio chunks */
  uint32_t *ao;                 /* offset, size pairs */
  size_t acount, acap, abytes;
  unsigned atag, arate, ach, abits, ablock;
  unsigned asc_n, asc[2];       /* AAC AudioSpecificConfig (first two bytes) from the wave format extra data */
  cats_msmp4 *dec;
  cats_ivi5 *ivi;
  cats_wmv3 *w3;                /* WMV3 (Windows Media Video 9) in avi */
  uint8_t w3x[8];
  unsigned w3x_n;
  int64_t last;                 /* last decoded frame index, -1 if none */
} cats_avis;

static inline uint32_t cats_avis__u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static inline unsigned cats_avis__u16(const uint8_t *p) { return p[0] | p[1] << 8; }

static inline void cats_avis_close(cats_avis *v)
{
  if (!v) return;
  cats_msmp4_free(v->dec);
  cats_ivi5_free(v->ivi);
  cats_wmv3_free(v->w3);
  free(v->pk);
  free(v->ao);
  free(v);
}

static inline uint64_t cats_avis_frames(const cats_avis *v) { return v->frames; }

/* FourCC -> MS-MPEG4 version (1, 2, 3), 5 for Indeo 5, 0 if not one of ours */
static int cats_avis__is_v3(const uint8_t *cc)
{
  static const struct { const char *t; int v; } tags[] = {
    {"MPG4", 1}, {"mpg4", 1}, {"DIV1", 1}, {"div1", 1}, {"MP41", 1}, {"mp41", 1},
    {"MP42", 2}, {"mp42", 2}, {"DIV2", 2}, {"div2", 2},
    {"DIV3", 3}, {"DIV4", 3}, {"DIV5", 3}, {"DIV6", 3}, {"div3", 3}, {"div4", 3}, {"MP43", 3}, {"mp43", 3}, {"MPG3", 3}, {"COL1", 3}, {"COL0", 3}, {"AP41", 3}, {"IV50", 5}, {"iv50", 5},
    {"WMV3", 33}, {"wmv3", 33}, {"DX50", 4}, {"XVID", 4}, {"xvid", 4}, {"DIVX", 4}, {"divx", 4}, {"FMP4", 4}, {"MP4V", 4}, {"mp4v", 4}, {"M4S2", 4}, {"3IV2", 4}, {"RMP4", 4}, {"H264", 264}, {"h264", 264}, {"X264", 264}, {"x264", 264}, {"AVC1", 264}, {"avc1", 264}, {"DAVC", 264}};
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
  k->key = v->ver == 264 || size >= 2 && (v->ver == 5 ? cats_ivi5_key(v->src + off, size) : v->ver == 1 ? size >= 5 && ((v->src[off + 4] >> 1) & 3) == 0 : (v->src[off] >> 6) == 0);       /* picture type 0 = I */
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
        if (c->v3 == 33 && sz >= 44 && !v->width) { memcpy(v->w3x, s + body + 40, 4); v->w3x_n = 4; }
        if (c->v3 && !v->width) { v->ver = c->v3; v->width = (unsigned)w; v->height = (unsigned)(h < 0 ? -h : h); }
      } else if (c->type == 2 && sz >= 16 && !v->atag) {
        v->atag = cats_avis__u16(s + body);
        v->ach = cats_avis__u16(s + body + 2);
        v->arate = cats_avis__u32(s + body + 4);
        v->abits = cats_avis__u16(s + body + 14);
        v->ablock = cats_avis__u16(s + body + 12);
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
  if (v->ver == 264 || v->ver == 4) { /* H.264 / MPEG-4 ASP: see cats_avis_h264() / cats_avis_mpeg4() */ }
  else if (0) { /* H.264 (Annex B): see cats_avis_h264() */ }
  else if (v->ver == 5) v->ivi = cats_ivi5_new(v->width, v->height);
  else if (v->ver == 33) {
    v->w3 = v->w3x_n ? cats_wmv3_new(v->w3x, v->w3x_n, v->width, v->height) : NULL;
    if (v->w3) for (size_t i = 0; i < v->count; ++i) v->pk[i].key = (uint8_t)cats_wmv3_key(v->w3, v->src + v->pk[i].off, v->pk[i].size);
    if (v->w3 && v->count) v->pk[0].key = 1;
  }
  else v->dec = cats_msmp4_new_ver(v->width, v->height, v->ver);
  if (!v->dec && !v->ivi && !v->w3 && v->ver != 264 && v->ver != 4) { cats_avis_close(v); return NULL; }
  return v;
}

/* MS IMA ADPCM (WAVE tag 0x11): blocks of ablock bytes, each starting with a 4 byte header per channel
 * (int16 predictor, step index, reserved); then 4-bit codes, low nibble first, in groups of 4 bytes per channel. */
static const int16_t cats_avis__ima_step[89] = {
  7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143,
  157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552,
  1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
  12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

static inline int cats_avis__ima_nibble(int n, int *pred, int *idx)
{
  static const int8_t it[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
  int step = cats_avis__ima_step[*idx], diff = ((2 * (n & 7) + 1) * step) >> 3;
  *pred += (n & 8) ? -diff : diff;
  if (*pred > 32767) *pred = 32767;
  if (*pred < -32768) *pred = -32768;
  *idx += it[n];
  if (*idx < 0) *idx = 0;
  if (*idx > 88) *idx = 88;
  return *pred;
}

/* the whole stream as a 16-bit PCM WAV file */
static uint8_t *cats_avis__ima_wav(const cats_avis *v, size_t *bytes)
{
  unsigned ch = v->ach, ba = v->ablock;
  if ((ch != 1 && ch != 2) || ba < 4 * ch + 4 || ba > 65536 || !v->arate) return NULL;
  size_t total = v->abytes, nb = total / ba, spb = (size_t)(ba - 4 * ch) * 2 / ch + 1;
  if (!nb) return NULL;
  uint8_t *cat = (uint8_t *)malloc(total), *o = (uint8_t *)malloc(44 + nb * spb * ch * 2);
  if (!cat || !o) { free(cat); free(o); return NULL; }
  size_t w = 0;
  for (size_t i = 0; i < v->acount; ++i) { memcpy(cat + w, v->src + v->ao[i * 2], v->ao[i * 2 + 1]); w += v->ao[i * 2 + 1]; }
  int16_t *pcm = (int16_t *)(o + 44);
  for (size_t b = 0; b < nb; ++b) {
    const uint8_t *blk = cat + b * ba;
    int pred[2], idx[2];
    int16_t *out = pcm + b * spb * ch;
    for (unsigned c = 0; c < ch; ++c) {
      pred[c] = (int16_t)(blk[c * 4] | blk[c * 4 + 1] << 8);
      idx[c] = blk[c * 4 + 2] > 88 ? 88 : blk[c * 4 + 2];
      out[c] = (int16_t)pred[c];
    }
    size_t n = 1;
    const uint8_t *q = blk + 4 * ch, *qe = blk + ba;
    while (q + 4 * ch <= qe) {
      for (unsigned c = 0; c < ch; ++c)
        for (int k = 0; k < 4; ++k) {
          unsigned by = q[c * 4 + k];
          out[(n + (size_t)k * 2) * ch + c] = (int16_t)cats_avis__ima_nibble((int)(by & 15), &pred[c], &idx[c]);
          out[(n + (size_t)k * 2 + 1) * ch + c] = (int16_t)cats_avis__ima_nibble((int)(by >> 4), &pred[c], &idx[c]);
        }
      n += 8;
      q += 4 * ch;
    }
  }
  free(cat);
  {
    uint32_t ds = (uint32_t)(nb * spb * ch * 2), rs = ds + 36, fl = 16, rate = v->arate, br = rate * ch * 2;
    uint16_t t1 = 1, c16 = (uint16_t)ch, bl = (uint16_t)(ch * 2), bt = 16;
    memcpy(o, "RIFF", 4); memcpy(o + 4, &rs, 4); memcpy(o + 8, "WAVEfmt ", 8); memcpy(o + 16, &fl, 4);
    memcpy(o + 20, &t1, 2); memcpy(o + 22, &c16, 2); memcpy(o + 24, &rate, 4); memcpy(o + 28, &br, 4);
    memcpy(o + 32, &bl, 2); memcpy(o + 34, &bt, 2); memcpy(o + 36, "data", 4); memcpy(o + 40, &ds, 4);
    *bytes = 44 + ds;
  }
  return o;
}

/* Concatenated audio of the first audio stream (the whole elementary stream, ready for an mp3/ac3/wav reader).
 * *fmt: 'm' mp3 (tag 0x55), 'a' ac3 (0x2000), 'c' AAC as ADTS (0xFF / 0x706D / 0x1600: raw frames get an ADTS header),
 * 'w' wav (PCM or IMA ADPCM decoded to PCM, a RIFF header is added); NULL when there is no usable audio. */
static inline uint8_t *cats_avis_audio(const cats_avis *v, size_t *bytes, int *fmt)
{
  if (!v->acount || !v->abytes) return NULL;
  if (v->atag == 0x11) { uint8_t *w = cats_avis__ima_wav(v, bytes); if (w) *fmt = 'w'; return w; }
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

/* H.264 (Annex B) AVI: the video chunks as a cats_ts access-unit list for cats_m4s_video_open_ts(); NULL otherwise.
 * Free with cats_ts_free() (or hand it to cats_m4s_video_open_ts(), which takes the lists). */
static inline cats_ts *cats_avis_h264(const cats_avis *v)
{
  if (!v || v->ver != 264 || !v->count) return NULL;
  cats_ts *t = (cats_ts *)calloc(1, sizeof *t);
  if (!t) return NULL;
  t->file = v->src;
  t->seg = (cats_ts_seg *)malloc(v->count * sizeof *t->seg);
  t->au = (uint32_t *)malloc((v->count + 1) * sizeof *t->au);
  t->pts = (int64_t *)malloc(v->count * sizeof *t->pts);
  if (!t->seg || !t->au || !t->pts) { cats_ts_free(t); return NULL; }
  for (size_t k = 0; k < v->count; k++) {
    t->seg[k].off = v->pk[k].off;
    t->seg[k].len = v->pk[k].size;
    t->au[k] = (uint32_t)k;
    t->pts[k] = (int64_t)((double)k * 90000.0 * v->fps_den / v->fps_num + 0.5);
  }
  t->au[v->count] = (uint32_t)v->count;
  t->nseg = t->cseg = t->count = t->cau = v->count;
  return t;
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
    if (k->size >= 2) {                                                         /* size 0/1: dropped frame, repeat */
      if (v->ivi) cats_ivi5_decode(v->ivi, v->src + k->off, k->size);
      else if (v->w3) cats_wmv3_decode(v->w3, v->src + k->off, k->size);
      else cats_msmp4_decode(v->dec, v->src + k->off, k->size);
    }
    v->last = i;
  }
  if (v->ivi) {
    if (!cats_ivi5_have(v->ivi)) return -1;
    cats_ivi5_rgba(v->ivi, rgba);
    return 0;
  }
  if (v->w3) return cats_wmv3_rgba(v->w3, rgba);
  if (!v->dec->have_ref) return -1;
  cats_msmp4_rgba(v->dec, rgba);
  return 0;
}

#endif
