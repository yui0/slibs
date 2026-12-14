/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

/* cats_asf.h - ASF (Advanced Systems Format, .wmv / .wma / .asf) demuxer.
 *
 *   cats_asf *a = cats_asf_open(file, n);          // NULL if not ASF / no stream found
 *   a->vid / a->aud                                // stream descriptions (valid when has_video / has_audio)
 *   cats_asf_read(a, &a->v, i, buf)                // copy the i-th media object of a stream (buf: size bytes)
 *   cats_asf_close(a);
 *
 * Media objects are reassembled from the (possibly fragmented, multi-payload and "compressed") payloads
 * of the data packets. The whole data object is walked once at open; only (offset, length) fragment
 * references are kept, so `file` must stay mapped for the lifetime of the reader.
 * Timestamps are in milliseconds, minus the file preroll. */
#ifndef CATS_ASF_H
#define CATS_ASF_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  uint64_t off;                 /* file offset of this fragment */
  uint32_t len;
} cats_asf_frag;

typedef struct {
  int64_t pts;                  /* ms */
  uint32_t size;                /* total bytes of the media object */
  uint32_t f0, nf;              /* first fragment index, fragment count */
  uint8_t key;
} cats_asf_pkt;

typedef struct {
  int num;                      /* ASF stream number, 0 = unused */
  cats_asf_pkt *pk;
  size_t count, cap;
  /* object being assembled */
  int cur_obj;
  uint32_t cur_got;
  cats_asf_pkt cur;
  int have_cur;
  cats_asf_frag *fr;            /* fragment pool of this stream */
  size_t nfr, capfr;
} cats_asf_stream;

typedef struct {
  unsigned width, height;
  uint32_t fourcc;
  uint8_t *extra;               /* BITMAPINFOHEADER extra data (WMV3: 4 bytes sequence header) */
  unsigned extra_n;
} cats_asf_video;

typedef struct {
  unsigned tag, channels, rate, avg_bytes, block_align, bits;
  uint8_t *extra;               /* WAVEFORMATEX extra data */
  unsigned extra_n;
} cats_asf_audio;

typedef struct {
  const uint8_t *src;
  size_t n;
  unsigned packet_size;         /* fixed data packet size */
  uint64_t play_ms, preroll_ms;
  int has_video, has_audio;
  cats_asf_video vid;
  cats_asf_audio aud;
  cats_asf_stream v, a;
} cats_asf;

static inline unsigned cats_asf__u16(const uint8_t *p) { return p[0] | p[1] << 8; }
static inline uint32_t cats_asf__u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static inline uint64_t cats_asf__u64(const uint8_t *p) { return cats_asf__u32(p) | (uint64_t)cats_asf__u32(p + 4) << 32; }

static inline void cats_asf_close(cats_asf *a)
{
  if (!a) return;
  free(a->vid.extra);
  free(a->aud.extra);
  free(a->v.pk);
  free(a->a.pk);
  free(a->v.fr);
  free(a->a.fr);
  free(a);
}

/* GUIDs in file (mixed-endian) byte order */
static const uint8_t cats_asf__g_header[16] = {0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11, 0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c};
static const uint8_t cats_asf__g_data[16] = {0x36, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11, 0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c};
static const uint8_t cats_asf__g_fprop[16] = {0xa1, 0xdc, 0xab, 0x8c, 0x47, 0xa9, 0xcf, 0x11, 0x8e, 0xe4, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t cats_asf__g_sprop[16] = {0x91, 0x07, 0xdc, 0xb7, 0xb7, 0xa9, 0xcf, 0x11, 0x8e, 0xe6, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t cats_asf__g_video[16] = {0xc0, 0xef, 0x19, 0xbc, 0x4d, 0x5b, 0xcf, 0x11, 0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};
static const uint8_t cats_asf__g_audio[16] = {0x40, 0x9e, 0x69, 0xf8, 0x4d, 0x5b, 0xcf, 0x11, 0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};

static inline int cats_asf__frag_add(cats_asf_stream *s, uint64_t off, uint32_t len)
{
  if (s->nfr == s->capfr) {
    size_t nc = s->capfr ? s->capfr * 2 : 16384;
    cats_asf_frag *np = (cats_asf_frag *)realloc(s->fr, nc * sizeof *np);
    if (!np) return -1;
    s->fr = np;
    s->capfr = nc;
  }
  s->fr[s->nfr].off = off;
  s->fr[s->nfr].len = len;
  s->nfr++;
  return 0;
}

static inline int cats_asf__pkt_push(cats_asf_stream *s, const cats_asf_pkt *p)
{
  if (s->count == s->cap) {
    size_t nc = s->cap ? s->cap * 2 : 4096;
    cats_asf_pkt *np = (cats_asf_pkt *)realloc(s->pk, nc * sizeof *np);
    if (!np) return -1;
    s->pk = np;
    s->cap = nc;
  }
  s->pk[s->count++] = *p;
  return 0;
}

/* finish the object being assembled: kept when it is complete */
static inline void cats_asf__flush(cats_asf_stream *s)
{
  if (s->have_cur && s->cur_got == s->cur.size && s->cur.size) cats_asf__pkt_push(s, &s->cur);
  s->have_cur = 0;
}

static inline int cats_asf__payload(cats_asf *a, cats_asf_stream *s, int obj, uint32_t offset, uint32_t objsize, int64_t pts, int key, uint64_t foff, uint32_t len)
{
  if (!len) return 0;
  if (!s->have_cur || s->cur_obj != obj || offset == 0) {
    if (s->have_cur && offset != 0 && s->cur_obj == obj) return 0;
    cats_asf__flush(s);
    if (offset != 0) return 0;                        /* a middle fragment whose head was lost */
    memset(&s->cur, 0, sizeof s->cur);
    s->cur.pts = pts;
    s->cur.size = objsize;
    s->cur.key = (uint8_t)key;
    s->cur.f0 = (uint32_t)s->nfr;
    s->cur_obj = obj;
    s->cur_got = 0;
    s->have_cur = 1;
  }
  if (offset != s->cur_got) { s->have_cur = 0; return 0; }            /* gap: drop the object */
  if (cats_asf__frag_add(s, foff, len)) return -1;
  s->cur.nf++;
  s->cur_got += len;
  if (s->cur_got >= s->cur.size) cats_asf__flush(s);
  return 0;
}

static inline unsigned cats_asf__fld(const uint8_t *p, unsigned type)
{
  return type == 1 ? p[0] : type == 2 ? cats_asf__u16(p) : type == 3 ? cats_asf__u32(p) : 0;
}
static const uint8_t cats_asf__fsz[4] = {0, 1, 2, 4};

static inline void cats_asf__packet(cats_asf *a, size_t at, size_t end)
{
  const uint8_t *s = a->src;
  size_t p = at;
  if (p >= end) return;
  if (s[p] & 0x80) p += 1 + (s[p] & 0x0f);                 /* error correction data */
  if (p + 2 > end) return;
  unsigned lf = s[p++], pf = s[p++];
  unsigned multi = lf & 1, seqt = (lf >> 1) & 3, padt = (lf >> 3) & 3, pkt = (lf >> 5) & 3;
  unsigned rept = pf & 3, offt = (pf >> 2) & 3, objt = (pf >> 4) & 3, strt = (pf >> 6) & 3;
  (void)strt;
  if (p + cats_asf__fsz[pkt] + cats_asf__fsz[seqt] + cats_asf__fsz[padt] + 6 > end) return;
  unsigned plen = cats_asf__fld(s + p, pkt);
  p += cats_asf__fsz[pkt];
  p += cats_asf__fsz[seqt];
  unsigned pad = cats_asf__fld(s + p, padt);
  p += cats_asf__fsz[padt];
  int64_t send = (int64_t)cats_asf__u32(s + p);
  p += 6;                                                  /* send time + duration */
  size_t pend = at + a->packet_size;
  if (pend > end) pend = end;
  if (plen && at + plen < pend) pend = at + plen;
  unsigned count = 1, lent = 0;
  if (multi) {
    if (p >= pend) return;
    count = s[p] & 0x3f;
    lent = s[p] >> 6;
    p++;
  }
  size_t data_end = pend > pad ? pend - pad : pend;
  (void)send;
  for (unsigned i = 0; i < count; ++i) {
    if (p + 1 + cats_asf__fsz[objt] + cats_asf__fsz[offt] + cats_asf__fsz[rept] > pend) return;
    unsigned sn = s[p] & 0x7f, key = s[p] >> 7;
    p++;
    int obj = (int)cats_asf__fld(s + p, objt);
    p += cats_asf__fsz[objt];
    uint32_t off = cats_asf__fld(s + p, offt);
    p += cats_asf__fsz[offt];
    unsigned rl = cats_asf__fld(s + p, rept);
    p += cats_asf__fsz[rept];
    uint32_t objsize = 0;
    int64_t pts = 0;
    int compressed = 0;
    unsigned delta = 0;
    if (rl >= 8) {
      if (p + rl > pend) return;
      objsize = cats_asf__u32(s + p);
      pts = (int64_t)cats_asf__u32(s + p + 4);
      p += rl;
    } else if (rl == 1) {                                   /* compressed payload: off is the presentation time */
      if (p + 1 > pend) return;
      compressed = 1;
      pts = (int64_t)off;
      delta = s[p];
      p += 1;
    } else p += rl;
    size_t plen2;
    if (multi) {
      if (p + cats_asf__fsz[lent] > pend) return;
      plen2 = cats_asf__fld(s + p, lent);
      p += cats_asf__fsz[lent];
    } else plen2 = data_end > p ? data_end - p : 0;
    if (p + plen2 > pend) plen2 = pend - p;
    cats_asf_stream *st = sn == (unsigned)a->v.num ? &a->v : sn == (unsigned)a->a.num ? &a->a : NULL;
    if (st) {
      if (compressed) {
        size_t q = p, e = p + plen2;
        int64_t t = pts;
        while (q < e) {
          unsigned l = s[q++];
          if (q + l > e) break;
          cats_asf_pkt k;
          memset(&k, 0, sizeof k);
          k.pts = t;
          k.size = l;
          k.key = (uint8_t)key;
          k.f0 = (uint32_t)st->nfr;
          k.nf = 1;
          if (cats_asf__frag_add(st, q, l)) return;
          cats_asf__pkt_push(st, &k);
          q += l;
          t += delta;
        }
      } else {
        cats_asf__payload(a, st, obj, off, objsize, pts, key, p, (uint32_t)plen2);
      }
    }
    p += plen2;
  }
}

static inline int cats_asf__stream_props(cats_asf *a, const uint8_t *b, size_t n)
{
  if (n < 54) return 0;
  const uint8_t *type = b;
  uint32_t tlen = cats_asf__u32(b + 40), elen = cats_asf__u32(b + 44);
  unsigned num = cats_asf__u16(b + 48) & 0x7f;
  size_t at = 54;
  if (at + tlen > n || (uint64_t)elen + tlen + at > n) return 0;
  const uint8_t *t = b + at;
  if (!memcmp(type, cats_asf__g_video, 16) && !a->has_video && tlen >= 11 + 40) {
    unsigned fl = cats_asf__u16(t + 9);
    const uint8_t *bi = t + 11;
    uint32_t bisz = cats_asf__u32(bi);
    if (fl < 40 || 11 + fl > tlen) fl = tlen - 11;
    a->vid.width = cats_asf__u32(bi + 4);
    a->vid.height = cats_asf__u32(bi + 8);
    a->vid.fourcc = cats_asf__u32(bi + 16);
    (void)bisz;
    a->vid.extra_n = fl > 40 ? fl - 40 : 0;
    if (a->vid.extra_n) {
      a->vid.extra = (uint8_t *)malloc(a->vid.extra_n);
      if (!a->vid.extra) return -1;
      memcpy(a->vid.extra, bi + 40, a->vid.extra_n);
    }
    a->has_video = 1;
    a->v.num = (int)num;
  } else if (!memcmp(type, cats_asf__g_audio, 16) && !a->has_audio && tlen >= 18) {
    a->aud.tag = cats_asf__u16(t);
    a->aud.channels = cats_asf__u16(t + 2);
    a->aud.rate = cats_asf__u32(t + 4);
    a->aud.avg_bytes = cats_asf__u32(t + 8);
    a->aud.block_align = cats_asf__u16(t + 12);
    a->aud.bits = cats_asf__u16(t + 14);
    unsigned cb = cats_asf__u16(t + 16);
    if (cb > tlen - 18) cb = tlen - 18;
    a->aud.extra_n = cb;
    if (cb) {
      a->aud.extra = (uint8_t *)malloc(cb);
      if (!a->aud.extra) return -1;
      memcpy(a->aud.extra, t + 18, cb);
    }
    a->has_audio = 1;
    a->a.num = (int)num;
  }
  return 0;
}

static inline cats_asf *cats_asf_open(const uint8_t *file, size_t n)
{
  if (!file || n < 30 || memcmp(file, cats_asf__g_header, 16)) return NULL;
  cats_asf *a = (cats_asf *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->src = file;
  a->n = n;
  uint64_t hsz = cats_asf__u64(file + 16);
  uint32_t nobj = cats_asf__u32(file + 24);
  if (hsz < 30 || hsz > n) goto fail;
  size_t at = 30;
  for (uint32_t i = 0; i < nobj && at + 24 <= hsz; ++i) {
    uint64_t sz = cats_asf__u64(file + at + 16);
    if (sz < 24 || at + sz > hsz) break;
    const uint8_t *b = file + at + 24;
    size_t bn = (size_t)sz - 24;
    if (!memcmp(file + at, cats_asf__g_fprop, 16) && bn >= 80) {
      a->play_ms = cats_asf__u64(b + 40) / 10000u;
      a->preroll_ms = cats_asf__u64(b + 56);
      a->packet_size = cats_asf__u32(b + 68);              /* min data packet size (== max: ASF packets are fixed size) */
      if (!a->packet_size) a->packet_size = cats_asf__u32(b + 72);
    } else if (!memcmp(file + at, cats_asf__g_sprop, 16)) {
      if (cats_asf__stream_props(a, b, bn)) goto fail;
    }
    at += (size_t)sz;
  }
  if (!a->has_video && !a->has_audio) goto fail;
  if (!a->packet_size) goto fail;
  /* the data object follows the header */
  size_t d = (size_t)hsz;
  if (d + 50 > n || memcmp(file + d, cats_asf__g_data, 16)) goto fail;
  uint64_t dsz = cats_asf__u64(file + d + 16);
  uint64_t npk = cats_asf__u64(file + d + 40);
  size_t pos = d + 50, end = dsz >= 50 && d + dsz <= n ? d + (size_t)dsz : n;
  (void)npk;
  while (pos + 16 <= end) {
    size_t pe = pos + a->packet_size;
    if (pe > end) pe = end;
    cats_asf__packet(a, pos, pe);
    pos += a->packet_size;
  }
  cats_asf__flush(&a->v);
  cats_asf__flush(&a->a);
  /* timestamps relative to the stream start */
  for (int k = 0; k < 2; ++k) {
    cats_asf_stream *s = k ? &a->a : &a->v;
    for (size_t i = 0; i < s->count; ++i) s->pk[i].pts -= (int64_t)a->preroll_ms;
  }
  if ((a->has_video && !a->v.count) && (a->has_audio && !a->a.count)) goto fail;
  return a;
fail:
  cats_asf_close(a);
  return NULL;
}

/* copy media object `i` of stream `s` into dst (cats_asf_pkt.size bytes) */
static inline int cats_asf_read(const cats_asf *a, const cats_asf_stream *s, size_t i, uint8_t *dst)
{
  if (i >= s->count) return -1;
  const cats_asf_pkt *p = &s->pk[i];
  size_t o = 0;
  for (uint32_t f = 0; f < p->nf; ++f) {
    const cats_asf_frag *fr = &s->fr[p->f0 + f];
    if (o + fr->len > p->size) return -1;
    memcpy(dst + o, a->src + fr->off, fr->len);
    o += fr->len;
  }
  return o == p->size ? 0 : -1;
}

#endif
