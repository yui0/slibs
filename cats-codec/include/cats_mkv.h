/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Matroska / WebM (and FLV) demuxer for the streaming decoders: collects the packets of the first H.264
 * (V_MPEG4/ISO/AVC) video track and the first AAC (A_AAC) audio track of a memory-mapped file as pointers
 * into it. cats_m4s_video_open_mkv() (cats_avc.h) and cats_m4s_audio_open_mkv() (cats_aac.h) take the result.
 */
#ifndef CATS_MKV_H
#define CATS_MKV_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t *p; uint32_t n; int64_t ts; } cats_mkv_pkt;

typedef struct {
  const uint8_t *file;
  int64_t vnum, anum;
  const uint8_t *vpriv, *apriv;
  size_t vpriv_n, apriv_n;
  uint64_t vdur;                      /* DefaultDuration, ns (0: unknown) */
  const uint8_t *vstrip;              /* video ContentCompression (header stripping) bytes to prepend to every block */
  size_t vstrip_n;
  uint64_t tscale;                    /* ns per timecode tick */
  cats_mkv_pkt *vp, *ap;
  size_t vn, vcap, an, acap;
  /* TrackEntry being parsed */
  int64_t c_num;
  int c_kind;                         /* 1 AVC, 2 AAC, 3 HEVC */
  int vkind;                          /* video kind to collect: 1 (default) or 3 */
  int ac3;                            /* the audio track is A_AC3 (packets in ap, no CodecPrivate); see cats_mkv_ac3() */
  const uint8_t *c_priv;
  size_t c_priv_n;
  uint64_t c_dur;
  uint64_t c_calgo;                   /* ContentCompAlgo (0 zlib, 3 header stripping) */
  const uint8_t *c_strip;
  size_t c_strip_n;
} cats_mkv;

static inline void cats_mkv_free(cats_mkv *m)
{
  if (!m) return;
  free(m->vp); free(m->ap); free(m);
}

static inline int cats_mkv__vint(const uint8_t *p, size_t n, size_t *len, uint64_t *val, int keep)
{
  int l = 1;
  uint8_t mk = 0x80;
  if (!n) return -1;
  while (l <= 8 && !(p[0] & mk)) { l++; mk >>= 1; }
  if (l > 8 || (size_t)l > n) return -1;
  uint64_t v = keep ? p[0] : (uint64_t)(p[0] & (mk - 1));
  for (int i = 1; i < l; i++) v = (v << 8) | p[i];
  *len = (size_t)l; *val = v;
  return 0;
}

static inline int cats_mkv__add(cats_mkv_pkt **a, size_t *n, size_t *cap, const uint8_t *p, size_t len, int64_t ts)
{
  if (*n == *cap) {
    size_t c = *cap ? *cap * 2 : 4096;
    cats_mkv_pkt *t = (cats_mkv_pkt *)realloc(*a, c * sizeof **a);
    if (!t) return -1;
    *a = t; *cap = c;
  }
  (*a)[*n].p = p; (*a)[*n].n = (uint32_t)len; (*a)[*n].ts = ts;
  (*n)++;
  return 0;
}

static inline uint64_t cats_mkv__uint(const uint8_t *p, size_t n)
{
  uint64_t v = 0;
  for (size_t i = 0; i < n && i < 8; i++) v = v << 8 | p[i];
  return v;
}

static inline int cats_mkv__walk(cats_mkv *m, const uint8_t *p, size_t n, int64_t ctc, int depth)
{
  size_t pos = 0;
  while (pos < n) {
    size_t il, sl;
    uint64_t id, size;
    if (cats_mkv__vint(p + pos, n - pos, &il, &id, 1) || cats_mkv__vint(p + pos + il, n - pos - il, &sl, &size, 0)) return -1;
    size_t body = pos + il + sl, end;
    if (size == ((1ull << (7 * sl)) - 1) || size > n - body) end = n; else end = body + (size_t)size;
    switch (id) {
    case 0x18538067u: case 0x1654AE6Bu: case 0x1549A966u: case 0xAEu: case 0xE0u: case 0xE1u: case 0x1F43B675u: case 0xA0u:
    case 0x6D80u: case 0x6240u: case 0x5034u:
      if (depth > 6) return -1;
      if (id == 0x1F43B675u) ctc = 0;
      if (id == 0xAEu) { m->c_num = -1; m->c_kind = 0; m->c_priv = NULL; m->c_priv_n = 0; m->c_dur = 0; m->c_strip = NULL; m->c_strip_n = 0; }
      if (id == 0x6240u) m->c_calgo = 0;
      if (cats_mkv__walk(m, p + body, end - body, ctc, depth + 1)) return -1;
      if (id == 0xAEu) {
        if (m->c_kind == m->vkind && m->vnum < 0 && m->c_priv) { m->vnum = m->c_num; m->vpriv = m->c_priv; m->vpriv_n = m->c_priv_n; m->vdur = m->c_dur; if (m->c_calgo == 3) { m->vstrip = m->c_strip; m->vstrip_n = m->c_strip_n; } }
        if (m->c_kind == 4 && m->anum < 0) { m->anum = m->c_num; m->ac3 = 1; }
        if (m->c_kind == 2 && m->anum < 0 && m->c_priv) { m->anum = m->c_num; m->apriv = m->c_priv; m->apriv_n = m->c_priv_n; }
      }
      break;
    case 0x2AD7B1u: m->tscale = cats_mkv__uint(p + body, end - body); break;
    case 0xE7u: ctc = (int64_t)cats_mkv__uint(p + body, end - body); break;
    case 0xD7u: m->c_num = (int64_t)cats_mkv__uint(p + body, end - body); break;
    case 0x4254u: m->c_calgo = cats_mkv__uint(p + body, end - body); break;
    case 0x4255u: m->c_strip = p + body; m->c_strip_n = end - body; break;
    case 0x23E383u: m->c_dur = cats_mkv__uint(p + body, end - body); break;
    case 0x86u:
      if (end - body == 15 && !memcmp(p + body, "V_MPEG4/ISO/AVC", 15)) m->c_kind = 1;
      else if (end - body == 16 && !memcmp(p + body, "V_MPEGH/ISO/HEVC", 16)) m->c_kind = 3;
      else if (end - body == 5 && !memcmp(p + body, "A_AAC", 5)) m->c_kind = 2;
      else if (end - body == 5 && !memcmp(p + body, "A_AC3", 5)) m->c_kind = 4;
      break;
    case 0x63A2u: m->c_priv = p + body; m->c_priv_n = end - body; break;
    case 0xA3u: case 0xA1u: {
      size_t tl;
      uint64_t tr;
      if (cats_mkv__vint(p + body, end - body, &tl, &tr, 0) || end - body < tl + 4) break;
      const uint8_t *b = p + body + tl;
      unsigned flags = b[2];
      int64_t ts = ctc + (int16_t)(b[0] << 8 | b[1]);
      size_t plen = end - body - tl - 3;
      int track = (int64_t)tr == m->vnum ? 1 : (int64_t)tr == m->anum ? 2 : 0;
      if (!track) break;
      cats_mkv_pkt **arr = track == 1 ? &m->vp : &m->ap;
      size_t *cn = track == 1 ? &m->vn : &m->an, *cc = track == 1 ? &m->vcap : &m->acap;
      int lace = (flags >> 1) & 3;
      if (!lace) { if (cats_mkv__add(arr, cn, cc, b + 3, plen, ts)) return -1; break; }
      /* laced block: split into frames (1 Xiph, 2 fixed-size, 3 EBML) */
      const uint8_t *q = b + 3, *qe = b + 3 + plen;
      if (q >= qe) break;
      unsigned nf = (unsigned)*q++ + 1;
      size_t sz[256];
      size_t used = 0;
      if (lace == 2) {
        size_t each = (size_t)(qe - q) / nf;
        for (unsigned i = 0; i < nf; i++) sz[i] = each;
        used = each * nf;
      } else {
        for (unsigned i = 0; i + 1 < nf; i++) {
          if (lace == 1) {
            size_t v = 0;
            for (;;) { if (q >= qe) return -1; unsigned c = *q++; v += c; if (c != 255) break; }
            sz[i] = v;
          } else {
            size_t l;
            uint64_t v;
            if (q >= qe || cats_mkv__vint(q, (size_t)(qe - q), &l, &v, 0)) return -1;
            q += l;
            if (i == 0) sz[i] = (size_t)v;
            else {
              int64_t delta = (int64_t)v - (int64_t)((1ull << (7 * l - 1)) - 1);
              int64_t cur = (int64_t)sz[i - 1] + delta;
              if (cur < 0) return -1;
              sz[i] = (size_t)cur;
            }
          }
          used += sz[i];
        }
        if (used > (size_t)(qe - q)) return -1;
        sz[nf - 1] = (size_t)(qe - q) - used;
        used += sz[nf - 1];
      }
      /* frame durations are unknown here; spread the block's frames by the track's DefaultDuration if known */
      for (unsigned i = 0; i < nf; i++) {
        if (sz[i] > (size_t)(qe - q)) return -1;
        if (cats_mkv__add(arr, cn, cc, q, sz[i], ts + (int64_t)i)) return -1;
        q += sz[i];
      }
      break;
    }
    }
    pos = end;
  }
  return 0;
}

/* The AC-3 track as one raw elementary stream (malloc'd, *n bytes), NULL if there is none. */
static inline uint8_t *cats_mkv_ac3(const cats_mkv *m, size_t *n)
{
  if (!m || !m->ac3 || !m->an) return NULL;
  size_t t = 0;
  for (size_t i = 0; i < m->an; i++) t += m->ap[i].n;
  uint8_t *o = (uint8_t *)malloc(t + 1);
  if (!o) return NULL;
  size_t w = 0;
  for (size_t i = 0; i < m->an; i++) { memcpy(o + w, m->ap[i].p, m->ap[i].n); w += m->ap[i].n; }
  *n = w;
  return o;
}

/* NULL if not Matroska or no H.264/AAC track (vkind 3: H.265 instead of H.264). */
static inline cats_mkv *cats_mkv_open_kind(const uint8_t *src, size_t n, int vkind)
{
  if (!src || n < 32 || src[0] != 0x1A || src[1] != 0x45 || src[2] != 0xDF || src[3] != 0xA3) return NULL;
  cats_mkv *m = (cats_mkv *)calloc(1, sizeof *m);
  if (!m) return NULL;
  m->file = src;
  m->vkind = vkind;
  m->vnum = m->anum = -1;
  m->tscale = 1000000;
  if (cats_mkv__walk(m, src, n, 0, 0) || (m->vnum < 0 && m->anum < 0) || (!m->vn && !m->an)) { cats_mkv_free(m); return NULL; }
  return m;
}

static inline cats_mkv *cats_mkv_open(const uint8_t *src, size_t n) { return cats_mkv_open_kind(src, n, 1); }


/* ---- FLV ----
 * The same structure is filled from an FLV file (H.264 = codec 7 video, AAC = format 10 audio; timestamps in ms),
 * so cats_m4s_video_open_mkv() / cats_m4s_audio_open_mkv() also play .flv:
 *   cats_mkv *m = cats_flv_open(file, n);      // NULL if not an FLV with H.264 video; free with cats_mkv_free()
 */
static inline int cats_flv_probe(const uint8_t *p, size_t n)
{
  return n >= 13 && !memcmp(p, "FLV", 3) && p[3] == 1;
}

static inline cats_mkv *cats_flv_open(const uint8_t *src, size_t n)
{
  if (!cats_flv_probe(src, n)) return NULL;
  cats_mkv *m = (cats_mkv *)calloc(1, sizeof *m);
  if (!m) return NULL;
  m->file = src;
  m->vnum = m->anum = -1;
  m->tscale = 1000000u;                                   /* timestamps are milliseconds */
  size_t pos = ((size_t)src[5] << 24 | (size_t)src[6] << 16 | (size_t)src[7] << 8 | src[8]) + 4;
  while (pos + 11 <= n) {
    unsigned type = src[pos] & 31;
    size_t sz = (size_t)src[pos + 1] << 16 | (size_t)src[pos + 2] << 8 | src[pos + 3];
    int64_t ts = (int64_t)(src[pos + 4] << 16 | src[pos + 5] << 8 | src[pos + 6] | (uint32_t)src[pos + 7] << 24);
    const uint8_t *b = src + pos + 11;
    if (pos + 11 + sz > n) break;                         /* truncated tail */
    if (type == 9 && sz > 5 && (b[0] & 15) == 7) {        /* AVC: [frame/codec][packet type][3 byte composition time][data] */
      if (b[1] == 0) {
        if (!m->vpriv) { m->vpriv = b + 5; m->vpriv_n = sz - 5; m->vnum = 0; }
      } else if (b[1] == 1 && m->vpriv) {
        if (cats_mkv__add(&m->vp, &m->vn, &m->vcap, b + 5, sz - 5, ts)) goto fail;
      }
    } else if (type == 8 && sz > 2 && (b[0] >> 4) == 10) {   /* AAC: [flags][packet type][data] */
      if (b[1] == 0) {
        if (!m->apriv) { m->apriv = b + 2; m->apriv_n = sz - 2; m->anum = 0; }
      } else if (b[1] == 1 && m->apriv) {
        if (cats_mkv__add(&m->ap, &m->an, &m->acap, b + 2, sz - 2, ts)) goto fail;
      }
    }
    pos += 11 + sz + 4;
  }
  if (!m->vpriv || m->vn < 2) goto fail;
  return m;
fail:
  cats_mkv_free(m);
  return NULL;
}

#endif /* CATS_MKV_H */
