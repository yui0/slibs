/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_hevcs.h - streaming HEVC/H.265 video (mp4 hvc1/hev1, Matroska, MPEG-TS, raw Annex B) on top of the chd_* decoder
 * in cats_hevc.h, including P and B pictures. Only a packet table (with each picture's POC) is built at open;
 * pictures are decoded on demand and restarted at the previous IRAP picture for backward / far seeks.
 *   cats_hevcs *v = cats_hevcs_open(file, n);        // NULL if there is no HEVC video
 *   cats_hevcs_get(v, display_frame, rgba);          // RGBA, width*height*4, frames in output (POC) order
 */
#ifndef CATS_HEVCS_H
#define CATS_HEVCS_H
#include "cats_hevc.h"
#include "cats_avif.h"
#include "cats_ts.h"
#include "cats_mkv.h"

typedef struct {
  const uint8_t *p;             /* contiguous access unit, NULL for transport streams */
  uint32_t n;
  int32_t poc;
  uint32_t cvs;                 /* coded video sequence (display order is cvs, poc) */
  uint32_t assoc;               /* RASL: decode index of the associated IRAP */
  uint8_t irap, rasl, out, ps;
} cats_hevcs__pkt;

typedef struct {
  cats_hevcs__pkt *pk;
  size_t count, cap;
  uint8_t *hvcc; size_t hvcc_n;
  unsigned nlen;                /* NAL length field size, 0 = Annex B */
  uint32_t *disp;               /* display index -> decode index */
  uint32_t *fidx;               /* decode index -> display index (UINT32_MAX: not output) */
  uint32_t *irap_at;            /* decode index -> last IRAP at or before it */
  size_t nframes;
  unsigned width, height;
  uint32_t fps_num, fps_den;
  cats_ts *ts;
  uint8_t *gbuf; size_t gcap;
  chd_dstate D; int dec;        /* decoder state valid */
  size_t next;                  /* next access unit to feed */
  int64_t have;                 /* display index of the last picture taken from the decoder */
  uint8_t *rgba; size_t rgba_n; /* RGBA of display frame `have` */
  int rgba_ok;
  uint8_t *buf; size_t bufcap;
} cats_hevcs;

static inline void cats_hevcs__dec_close(cats_hevcs *v)
{
  if (v->dec) { chd_reset_picture(&v->D); chd_dec_free(&v->D); }
  v->dec = 0;
}

static inline void cats_hevcs_close(cats_hevcs *v)
{
  if (!v) return;
  cats_hevcs__dec_close(v);
  cats_ts_free(v->ts);
  free(v->pk); free(v->hvcc); free(v->disp); free(v->fidx); free(v->irap_at); free(v->gbuf); free(v->rgba); free(v->buf);
  free(v);
}

static inline uint64_t cats_hevcs_frames(const cats_hevcs *v) { return v->nframes; }

static inline int cats_hevcs__add_any(cats_hevcs *v, const uint8_t *p, size_t n)
{
  cats_hevcs__pkt *k;
  if (n > 0x7fffffffu) return 0;
  if (v->count == v->cap) {
    size_t nc = v->cap ? v->cap * 2 : 256;
    cats_hevcs__pkt *np = (cats_hevcs__pkt *)realloc(v->pk, nc * sizeof *np);
    if (!np) return -1;
    v->pk = np; v->cap = nc;
  }
  k = &v->pk[v->count++];
  memset(k, 0, sizeof *k);
  k->p = p; k->n = (uint32_t)n;
  return 0;
}

static inline int cats_hevcs__add(cats_hevcs *v, const uint8_t *p, size_t n) { return n ? cats_hevcs__add_any(v, p, n) : 0; }

/* access unit k of a transport stream, joined into one buffer (at most `limit` bytes if non-zero) */
static inline const uint8_t *cats_hevcs__au(cats_hevcs *v, size_t k, size_t *n, size_t limit)
{
  const cats_ts *t;
  size_t total = 0, o = 0;
  uint32_t s;
  if (v->pk[k].p) { *n = v->pk[k].n; return v->pk[k].p; }
  t = v->ts;
  for (s = t->au[k]; s < t->au[k + 1]; s++) total += t->seg[s].len;
  if (limit && total > limit) total = limit;
  if (total > v->gcap) {
    uint8_t *b = (uint8_t *)realloc(v->gbuf, total + total / 2 + 16);
    if (!b) return NULL;
    v->gbuf = b; v->gcap = total + total / 2 + 16;
  }
  for (s = t->au[k]; s < t->au[k + 1] && o < total; s++) {
    size_t l = t->seg[s].len;
    if (l > total - o) l = total - o;
    memcpy(v->gbuf + o, t->file + t->seg[s].off, l);
    o += l;
  }
  *n = total;
  return v->gbuf;
}

/* NAL iterator over one access unit */
typedef struct { const uint8_t *p; size_t n, pos, cur; unsigned nlen; } cats_hevcs__it;

static inline int cats_hevcs__nal(cats_hevcs__it *it, const uint8_t **nal, size_t *len)
{
  if (it->nlen) {
    size_t l = 0, i;
    if (it->pos + it->nlen > it->n) return 0;
    for (i = 0; i < it->nlen; i++) l = (l << 8) | it->p[it->pos + i];
    it->pos += it->nlen;
    if (!l || l > it->n - it->pos) return 0;
    *nal = it->p + it->pos; *len = l;
    it->pos += l;
    return 1;
  }
  return chd_annexb_next(it->p, it->n, &it->cur, nal, len);
}

static inline void cats_hevcs__it_init(cats_hevcs__it *it, const uint8_t *p, size_t n, unsigned nlen)
{
  it->p = p; it->n = n; it->pos = 0; it->nlen = nlen;
  it->cur = nlen ? 0 : chd_annexb_start(p, n);
  if (!nlen && it->cur == SIZE_MAX) {
    /* a unit that does not begin with a start code: look for the first one */
    size_t i = 0;
    while (i + 3 <= n && !(p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1)) i++;
    it->cur = i + 3 <= n ? i + 3 : SIZE_MAX;
  }
}

/* ---- pre-scan: POC and output order of every access unit ---- */
static inline int cats_hevcs__cmp(const void *a, const void *b, void *ctx)
{
  const cats_hevcs *v = (const cats_hevcs *)ctx;
  const cats_hevcs__pkt *x = &v->pk[*(const uint32_t *)a], *y = &v->pk[*(const uint32_t *)b];
  if (x->cvs != y->cvs) return x->cvs < y->cvs ? -1 : 1;
  if (x->poc != y->poc) return x->poc < y->poc ? -1 : 1;
  return *(const uint32_t *)a < *(const uint32_t *)b ? -1 : 1;
}

/* stable merge sort of display order (qsort_r is not portable) */
static inline void cats_hevcs__sort(cats_hevcs *v, uint32_t *a, uint32_t *tmp, size_t n)
{
  size_t w, i;
  for (w = 1; w < n; w <<= 1) {
    for (i = 0; i < n; i += 2 * w) {
      size_t l = i, m = i + w < n ? i + w : n, r = i + 2 * w < n ? i + 2 * w : n, a0 = l, b0 = m, o = l;
      while (a0 < m && b0 < r) tmp[o++] = cats_hevcs__cmp(&a[a0], &a[b0], v) <= 0 ? a[a0++] : a[b0++];
      while (a0 < m) tmp[o++] = a[a0++];
      while (b0 < r) tmp[o++] = a[b0++];
    }
    memcpy(a, tmp, n * sizeof *a);
  }
}

static inline int cats_hevcs__scan(cats_hevcs *v)
{
  chd_dstate P;
  size_t k;
  int prev_lsb = 0, prev_msb = 0, first = 1, after_eos = 0, no_rasl = 0, started = 0;
  uint32_t cvs = 0, last_irap = 0;
  uint8_t *rbsp = (uint8_t *)malloc(1100);
  if (!rbsp || chd_dec_init(&P)) { free(rbsp); return -1; }
  if (v->hvcc && chd_hvcc_config(&P, v->hvcc, v->hvcc_n, &(unsigned){0})) { chd_dec_free(&P); free(rbsp); return -1; }
  for (k = 0; k < v->count; k++) {
    size_t n = 0, len;
    const uint8_t *p = cats_hevcs__au(v, k, &n, 1 << 17), *nal;
    cats_hevcs__it it;
    cats_hevcs__pkt *pk = &v->pk[k];
    int got = 0;
    if (!p) { chd_dec_free(&P); free(rbsp); return -1; }
    cats_hevcs__it_init(&it, p, n, v->nlen);
    while (!got && cats_hevcs__nal(&it, &nal, &len)) {
      unsigned type, layer, tid;
      if (len < 3 || (nal[0] & 0x80)) continue;
      type = (nal[0] >> 1) & 0x3f; layer = ((nal[0] & 1u) << 5) | (nal[1] >> 3); tid = (nal[1] & 7u) - 1u;
      if (layer) continue;
      if (type >= 32 && type <= 34) pk->ps = 1;
      if (type == 33 || type == 34) { chd_nal(&P, nal, len); P.started = 0; P.finished = 0; continue; }
      if (type == 36 || type == 37) { after_eos = 1; continue; }
      if (type > 21 || (type > 9 && type < 16)) continue;
      if (!(nal[2] & 0x80)) continue;                         /* not the first slice of a picture */
      {
        chd_br b;
        chd_slice sl;
        const chd_sps *sps = NULL; const chd_pps *pps = NULL;
        size_t rn = chd_unescape(nal + 2, len - 2 < 1024 ? len - 2 : 1024, rbsp);
        int irap = type >= 16 && type <= 23, idr = type == 19 || type == 20, poc, lsb, msb, maxlsb;
        b.p = rbsp; b.n = rn; b.pos = 0; b.err = 0;
        memset(&sl, 0, sizeof sl);
        if (chd_parse_slice_header(&b, type, P.sps, P.pps, NULL, &sl, &sps, &pps)) { got = 1; break; }
        maxlsb = 1 << sps->log2_max_poc_lsb;
        lsb = idr ? 0 : (int)sl.poc_lsb;
        if (irap) { no_rasl = idr || (type >= 16 && type <= 18) || first || after_eos; if (no_rasl) cvs++; started = 1; }
        if (!started) { got = 1; break; }                     /* before the first IRAP */
        if (irap && no_rasl) msb = 0;
        else if (lsb < prev_lsb && prev_lsb - lsb >= maxlsb / 2) msb = prev_msb + maxlsb;
        else if (lsb > prev_lsb && lsb - prev_lsb > maxlsb / 2) msb = prev_msb - maxlsb;
        else msb = prev_msb;
        poc = msb + lsb;
        if (tid == 0 && !(type >= 6 && type <= 9) && !(type < 16 && !(type & 1))) { prev_lsb = lsb; prev_msb = msb; }
        first = 0; after_eos = 0;
        if (irap) last_irap = (uint32_t)k;
        pk->poc = poc; pk->cvs = cvs; pk->irap = (uint8_t)irap;
        pk->rasl = (uint8_t)(type == 8 || type == 9);
        pk->assoc = last_irap;
        pk->out = (uint8_t)(sl.pic_output && !(pk->rasl && no_rasl));
        if (!v->width) { v->width = sps->width - sps->crop_l - sps->crop_r; v->height = sps->height - sps->crop_t - sps->crop_b; }
        got = 1;
      }
    }
  }
  chd_dec_free(&P);
  free(rbsp);
  {
    uint32_t *tmp;
    size_t i, nf = 0;
    v->disp = (uint32_t *)malloc(v->count * sizeof *v->disp);
    v->fidx = (uint32_t *)malloc(v->count * sizeof *v->fidx);
    v->irap_at = (uint32_t *)malloc(v->count * sizeof *v->irap_at);
    tmp = (uint32_t *)malloc(v->count * sizeof *tmp);
    if (!v->disp || !v->fidx || !v->irap_at || !tmp) { free(tmp); return -1; }
    for (i = 0; i < v->count; i++) {
      v->fidx[i] = UINT32_MAX;
      if (v->pk[i].out) v->disp[nf++] = (uint32_t)i;
    }
    cats_hevcs__sort(v, v->disp, tmp, nf);
    free(tmp);
    for (i = 0; i < nf; i++) v->fidx[v->disp[i]] = (uint32_t)i;
    v->nframes = nf;
    {
      uint32_t cur = UINT32_MAX;
      for (i = 0; i < v->count; i++) { if (v->pk[i].irap) cur = (uint32_t)i; v->irap_at[i] = cur; }
    }
  }
  return v->nframes ? 0 : -1;
}

/* ---- decoding ---- */
static inline int cats_hevcs__reset(cats_hevcs *v, size_t k)
{
  unsigned nl = 0;
  cats_hevcs__dec_close(v);
  if (chd_dec_init(&v->D)) { chd_dec_free(&v->D); return -1; }
  v->dec = 1;
  if (v->hvcc && chd_hvcc_config(&v->D, v->hvcc, v->hvcc_n, &nl)) return -1;
  v->next = k;
  if (!v->hvcc && !v->pk[k].ps) {
    /* in-band parameter sets: replay those of the nearest earlier access unit that carries them */
    size_t j = k;
    while (j > 0 && !v->pk[j - 1].ps) j--;
    if (j > 0) {
      size_t n = 0, len;
      const uint8_t *p = cats_hevcs__au(v, j - 1, &n, 0), *nal;
      cats_hevcs__it it;
      if (!p) return -1;
      cats_hevcs__it_init(&it, p, n, v->nlen);
      while (cats_hevcs__nal(&it, &nal, &len)) {
        unsigned type = len >= 2 ? (nal[0] >> 1) & 0x3f : 0;
        if (type >= 32 && type <= 34) { chd_nal(&v->D, nal, len); v->D.started = 0; v->D.finished = 0; }
      }
    }
  }
  /* the first picture that the decoder will output after starting at k */
  {
    int64_t f;
    for (f = 0; f < (int64_t)v->nframes; f++) {
      const cats_hevcs__pkt *q = &v->pk[v->disp[f]];
      if (v->disp[f] < k) continue;
      if (q->rasl && q->assoc == k) continue;
      break;
    }
    v->have = f - 1;
  }
  v->rgba_ok = 0;
  return 0;
}

static inline int cats_hevcs__feed(cats_hevcs *v, size_t k)
{
  size_t n = 0, len;
  const uint8_t *p = cats_hevcs__au(v, k, &n, 0), *nal;
  cats_hevcs__it it;
  chd_dstate *D = &v->D;
  int r = 0;
  if (!p) return -1;
  cats_hevcs__it_init(&it, p, n, v->nlen);
  while (cats_hevcs__nal(&it, &nal, &len)) {
    r = chd_nal(D, nal, len);
    if (r == CATS_HEVC_DEC_NOMEM) return -1;
    if (r) { chd_reset_picture(D); r = 0; continue; }   /* damaged picture: drop it */
    if (D->finished) {
      if (chd_finish_pic(D)) { /* lost picture */ }
      chd_reset_picture(D);
      r = chd_nal(D, nal, len);
      if (r) { chd_reset_picture(D); r = 0; }
    }
  }
  if (D->started) {
    if (chd_finish_pic(D)) { /* lost picture */ }
    chd_reset_picture(D);
  }
  return 0;
}

/* next picture in output order; 0 on success */
static inline int cats_hevcs__next_pic(cats_hevcs *v, cats_hevc_picture *pic)
{
  for (;;) {
    int r = chd_pop(&v->D, pic, 0);
    if (r > 0) return 0;
    if (r < 0) return -1;
    if (v->next >= v->count) {
      r = chd_pop(&v->D, pic, 1);
      return r > 0 ? 0 : -1;
    }
    if (cats_hevcs__feed(v, v->next++)) return -1;
  }
}

static inline int cats_hevcs__to_rgba(cats_hevcs *v, const cats_hevc_picture *pic)
{
  cats_image im = {0};
  size_t need = (size_t)v->width * v->height * 4;
  int r;
  if (pic->width != v->width || pic->height != v->height) return -1;
  r = cats_hevc_picture_to_rgba(pic, pic->has_colour ? pic->matrix : 6, (int)pic->full_range, &im);
  if (r) return -1;
  if (need > v->rgba_n) {
    uint8_t *nb = (uint8_t *)realloc(v->rgba, need);
    if (!nb) { cats_image_free(&im); return -1; }
    v->rgba = nb; v->rgba_n = need;
  }
  memcpy(v->rgba, im.rgba, need);
  cats_image_free(&im);
  v->rgba_ok = 1;
  return 0;
}

static inline int cats_hevcs_get(cats_hevcs *v, uint64_t frame, uint8_t *rgba)
{
  int64_t want;
  size_t kt, ks;
  if (frame >= v->nframes) return -1;
  want = (int64_t)frame;
  if (v->dec && want == v->have && v->rgba_ok) goto done;
  kt = v->disp[want];
  ks = v->irap_at[kt];
  if (v->pk[kt].rasl && v->pk[kt].assoc == ks) ks = ks ? v->irap_at[ks - 1] : UINT32_MAX;
  if (ks == UINT32_MAX) ks = v->pk[kt].assoc;                 /* nothing earlier: best effort */
  if (!v->dec || want <= v->have || ks >= v->next) {
    if (cats_hevcs__reset(v, ks)) return -1;
  }
  while (v->have < want) {
    cats_hevc_picture pic;
    int64_t idx;
    if (cats_hevcs__next_pic(v, &pic)) return -1;
    idx = v->have + 1;
    {
      /* resynchronise on the picture order count if a picture was lost */
      int64_t f;
      for (f = idx; f < idx + 8 && f < (int64_t)v->nframes; f++)
        if (v->pk[v->disp[f]].poc == pic.poc) { idx = f; break; }
    }
    v->have = idx;
    v->rgba_ok = 0;
    if (v->have >= want) {
      int r = cats_hevcs__to_rgba(v, &pic);
      cats_hevc_picture_free(&pic);
      if (r) return -1;
    } else cats_hevc_picture_free(&pic);
  }
  if (v->have != want || !v->rgba_ok) return -1;
done:
  memcpy(rgba, v->rgba, (size_t)v->width * v->height * 4);
  return 0;
}

/* ---- containers ---- */
static inline int cats_hevcs__set_hvcc(cats_hevcs *v, const uint8_t *p, size_t n)
{
  if (n < 23 || p[0] != 1) return -1;
  free(v->hvcc);
  v->hvcc = (uint8_t *)malloc(n);
  if (!v->hvcc) return -1;
  memcpy(v->hvcc, p, n);
  v->hvcc_n = n;
  v->nlen = (p[21] & 3u) + 1;
  return 0;
}

static inline int cats_hevcs__open_mp4(cats_hevcs *v, const uint8_t *src, size_t n)
{
  cats_heif__span file = {src, n}, moov = {NULL, 0};
  cats_avif__trak t;
  int have = 0;
  uint32_t i;
  uint64_t total = 0;
  while (file.n) {
    cats_heif__box b;
    if (cats_heif__next(&file, &b)) return -1;
    if (b.type == CATS_HEIF__TAG('m','o','o','v')) moov = b.data;
  }
  if (!moov.p) return -1;
  while (moov.n && !have) {
    cats_heif__box b;
    int pr;
    if (cats_heif__next(&moov, &b)) break;
    if (b.type != CATS_HEIF__TAG('t','r','a','k')) continue;
    pr = cats_avif__parse_trak_ex(b.data, &t, CATS_HEIF__TAG('h','v','c','1'), CATS_HEIF__TAG('h','e','v','1'), CATS_HEIF__TAG('h','v','c','C'));
    if (pr < 0) return -1;
    if (pr > 0) continue;
    have = 1;
  }
  if (!have) return -1;
  if (!t.config || cats_hevcs__set_hvcc(v, t.config, t.config_size)) { cats_avif__trak_free(&t); return -1; }
  for (i = 0; i < t.nsamples; i++) {
    if (t.offset[i] > n || t.size[i] > n - t.offset[i] || cats_hevcs__add(v, src + t.offset[i], t.size[i])) { cats_avif__trak_free(&t); return -1; }
    total += t.dur[i];
  }
  if (total && t.nsamples && t.timescale) { v->fps_num = (uint32_t)((uint64_t)t.nsamples * t.timescale); v->fps_den = (uint32_t)total; }
  cats_avif__trak_free(&t);
  return v->count ? 0 : -1;
}

static inline int cats_hevcs__open_mkv(cats_hevcs *v, const uint8_t *src, size_t n)
{
  cats_mkv *m = cats_mkv_open_kind(src, n, 3);
  size_t i;
  if (!m) return -1;
  if (m->vnum < 0 || !m->vn || !m->vpriv || cats_hevcs__set_hvcc(v, m->vpriv, m->vpriv_n)) { cats_mkv_free(m); return -1; }
  for (i = 0; i < m->vn; i++) if (cats_hevcs__add(v, m->vp[i].p, m->vp[i].n)) { cats_mkv_free(m); return -1; }
  /* Matroska stores packets in decode order; the frame rate comes from DefaultDuration or the timecode span */
  if (m->vdur) { v->fps_num = 1000000000u; v->fps_den = (uint32_t)m->vdur; }
  else if (m->vn > 1) {
    int64_t lo = m->vp[0].ts, hi = m->vp[0].ts;
    for (i = 1; i < m->vn; i++) { if (m->vp[i].ts < lo) lo = m->vp[i].ts; if (m->vp[i].ts > hi) hi = m->vp[i].ts; }
    if (hi > lo) { v->fps_num = (uint32_t)((m->vn - 1) * 1000u); v->fps_den = (uint32_t)((uint64_t)(hi - lo) * m->tscale / 1000000u); }
  }
  cats_mkv_free(m);
  return 0;
}

static inline int cats_hevcs__open_ts(cats_hevcs *v, const uint8_t *src, size_t n)
{
  size_t i;
  v->ts = cats_ts_open_vtype(src, n, 0x24);
  if (!v->ts || !v->ts->count) return -1;
  for (i = 0; i < v->ts->count; i++) if (cats_hevcs__add_any(v, NULL, 0)) return -1;
  return 0;
}

static inline int cats_hevcs__open_annexb(cats_hevcs *v, const uint8_t *src, size_t n)
{
  size_t cursor = chd_annexb_start(src, n), au = SIZE_MAX, len;
  const uint8_t *nal;
  int has_vcl = 0;
  if (cursor == SIZE_MAX) return -1;
  /* an access unit starts at a parameter set / AUD / SEI, or at a first slice, that follows a slice */
  while (chd_annexb_next(src, n, &cursor, &nal, &len)) {
    unsigned type;
    size_t start = (size_t)(nal - src);
    int vcl, starts = 0;
    if (len < 3) continue;
    start = start >= 3 ? start - 3 : 0;
    type = (nal[0] >> 1) & 0x3f;
    vcl = type < 22 && !(type > 9 && type < 16);
    if (vcl) starts = (nal[2] & 0x80) && has_vcl;
    else starts = has_vcl && ((type >= 32 && type <= 35) || type == 39 || (type >= 41 && type <= 44) || (type >= 48 && type <= 55));
    if (starts) {
      if (au != SIZE_MAX && cats_hevcs__add(v, src + au, start - au)) return -1;
      au = start; has_vcl = 0;
    }
    if (au == SIZE_MAX) au = start;
    if (vcl) has_vcl = 1;
  }
  if (au != SIZE_MAX && has_vcl && cats_hevcs__add(v, src + au, n - au)) return -1;
  v->fps_num = 25; v->fps_den = 1;
  return v->count ? 0 : -1;
}

static inline cats_hevcs *cats_hevcs_open(const uint8_t *src, size_t n)
{
  cats_hevcs *v;
  if (!src || n < 64) return NULL;
  v = (cats_hevcs *)calloc(1, sizeof *v);
  if (!v) return NULL;
  if (src[0] == 0x1A && src[1] == 0x45 && src[2] == 0xDF && src[3] == 0xA3) { if (cats_hevcs__open_mkv(v, src, n)) goto fail; }
  else if (!memcmp(src + 4, "ftyp", 4)) { if (cats_hevcs__open_mp4(v, src, n)) goto fail; }
  else if (cats_ts_probe(src, n)) { if (cats_hevcs__open_ts(v, src, n)) goto fail; }
  else if (cats_hevcs__open_annexb(v, src, n)) goto fail;
  if (!v->count || cats_hevcs__scan(v)) goto fail;
  if (!v->fps_num || !v->fps_den) {
    v->fps_num = 30000; v->fps_den = 1001;
    if (v->ts && v->ts->count > 8) {
      /* median of the sorted presentation time stamps (90 kHz) */
      size_t i, m = v->ts->count < 512 ? v->ts->count : 512;
      int64_t *a = (int64_t *)malloc(m * sizeof *a), lo = 0, hi = 0;
      if (a) {
        size_t c = 0;
        for (i = 0; i < m; i++) if (v->ts->pts[i] >= 0) a[c++] = v->ts->pts[i];
        if (c > 3) {
          size_t x, y;
          for (x = 1; x < c; x++) { int64_t t = a[x]; for (y = x; y > 0 && a[y - 1] > t; y--) a[y] = a[y - 1]; a[y] = t; }
          lo = a[0]; hi = a[c - 1];
          if (hi > lo) { v->fps_num = (uint32_t)((c - 1) * 90000); v->fps_den = (uint32_t)(hi - lo); }
        }
        free(a);
      }
    }
  }
  if (!v->width || !v->height) goto fail;
  v->have = -1;
  return v;
fail:
  cats_hevcs_close(v);
  return NULL;
}

#endif /* CATS_HEVCS_H */
