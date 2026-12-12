/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_av1s.h - streaming AV1 video (mp4/avis, WebM/Matroska, IVF) on top of the a1dec decoder.
 * Only the packet table is built at open; frames are decoded on demand, restarting at the previous key
 * frame for backward / far seeks (same contract as cats_vpxs in cats_vpx.h).
 *   cats_av1s *v = cats_av1s_open(file, n);          // NULL if there is no AV1 track
 *   cats_av1s_get(v, display_frame, rgba);           // RGBA, width*height*4
 * Each temporal unit is one display frame.
 */
#ifndef CATS_AV1S_H
#define CATS_AV1S_H
#include "cats_avif.h"

typedef struct {
  const uint8_t *p;
  size_t n;
  uint8_t key;
} cats_av1s__pkt;

typedef struct {
  cats_av1s__pkt *pk;
  size_t count, cap;
  uint8_t *cfg;                 /* configOBUs of av1C / Matroska CodecPrivate (sequence header) */
  size_t cfgn;
  unsigned width, height;
  uint32_t fps_num, fps_den;
  unsigned matrix, full, has_nclx;
  a1dec *d;
  size_t next;                  /* next packet to decode */
  int64_t have;                 /* display index of the frame held by the decoder, -1 none */
  int64_t pts0, pts1, vtrack, cur_track;
  uint8_t *buf;
  size_t bufcap;
} cats_av1s;

static inline void cats_av1s_close(cats_av1s *v)
{
  if (!v) return;
  a1_destroy(v->d);
  free(v->pk); free(v->cfg); free(v->buf);
  free(v);
}

static inline uint64_t cats_av1s_frames(const cats_av1s *v) { return v->count; }

/* is the temporal unit a key frame (a shown or hidden KEY_FRAME header, not show_existing_frame)? */
static inline int cats_av1s__is_key(const uint8_t *p, size_t n)
{
  size_t pos = 0;
  while (pos < n) {
    unsigned type = (p[pos] >> 3) & 15, ext = (p[pos] >> 2) & 1, has = (p[pos] >> 1) & 1;
    size_t hdr = 1 + ext, sz = 0;
    if (pos + hdr > n) return 0;
    if (has) {
      unsigned sh = 0;
      for (;;) {
        if (pos + hdr >= n) return 0;
        uint8_t b = p[pos + hdr++];
        sz |= (size_t)(b & 0x7f) << sh; sh += 7;
        if (!(b & 0x80) || sh > 28) break;
      }
    } else sz = n - pos - hdr;
    if (sz > n - pos - hdr) return 0;
    if ((type == 3 || type == 6) && sz >= 1) {
      unsigned b = p[pos + hdr];
      if (b & 0x80) return 0;              /* show_existing_frame */
      return ((b >> 5) & 3) == 0;          /* frame_type == KEY_FRAME */
    }
    pos += hdr + sz;
  }
  return 0;
}

static inline int cats_av1s__add(cats_av1s *v, const uint8_t *p, size_t n, int64_t pts)
{
  if (!n) return 0;
  if (v->count == v->cap) {
    size_t nc = v->cap ? v->cap * 2 : 256;
    cats_av1s__pkt *np = (cats_av1s__pkt *)realloc(v->pk, nc * sizeof *np);
    if (!np) return -1;
    v->pk = np; v->cap = nc;
  }
  cats_av1s__pkt *k = &v->pk[v->count++];
  k->p = p; k->n = n;
  k->key = (uint8_t)cats_av1s__is_key(p, n);
  if (v->pts0 < 0 || pts < v->pts0) v->pts0 = pts;
  if (pts > v->pts1) v->pts1 = pts;
  return 0;
}

static inline int cats_av1s__set_cfg(cats_av1s *v, const uint8_t *av1c, size_t n)
{
  if (n <= 4) return 0;
  free(v->cfg);
  v->cfg = (uint8_t *)malloc(n - 4);
  if (!v->cfg) return -1;
  memcpy(v->cfg, av1c + 4, n - 4);
  v->cfgn = n - 4;
  return 0;
}

/* ---- Matroska / WebM ---- */
static inline int cats_av1s__vint(const uint8_t *p, size_t n, size_t *len, uint64_t *val, int keep)
{
  if (!n) return -1;
  unsigned b = p[0], l = 1;
  while (l <= 8 && !(b & (0x80u >> (l - 1)))) l++;
  if (l > 8 || l > n) return -1;
  uint64_t x = keep ? b : (b & (0xffu >> l));
  for (unsigned i = 1; i < l; i++) x = (x << 8) | p[i];
  *len = l; *val = x;
  return 0;
}

static inline int cats_av1s__walk(cats_av1s *v, const uint8_t *p, size_t n, int64_t cluster_tc, int depth, int *found)
{
  size_t pos = 0;
  while (pos < n) {
    size_t il, sl;
    uint64_t id, size;
    size_t body, end;
    if (cats_av1s__vint(p + pos, n - pos, &il, &id, 1)) return -1;
    if (cats_av1s__vint(p + pos + il, n - pos - il, &sl, &size, 0)) return -1;
    body = pos + il + sl;
    if (size == ((1ull << (7 * sl)) - 1) || size > n - body) end = n;
    else end = body + (size_t)size;
    if (id == 0x18538067u || id == 0x1F43B675u || id == 0xA0u || id == 0x1654AE6Bu || id == 0xAEu) {
      if (depth > 6) return -1;
      if (id == 0x1F43B675u) cluster_tc = 0;
      if (id == 0xAEu) v->cur_track = -1;
      if (cats_av1s__walk(v, p + body, end - body, cluster_tc, depth + 1, found)) return -1;
    } else if (id == 0xE7u) {
      uint64_t t = 0;
      for (size_t i = body; i < end; i++) t = (t << 8) | p[i];
      cluster_tc = (int64_t)t;
    } else if (id == 0xD7u) {
      uint64_t t = 0;
      for (size_t i = body; i < end; i++) t = (t << 8) | p[i];
      v->cur_track = (int64_t)t;
    } else if (id == 0x86u) {
      if (end - body >= 5 && !memcmp(p + body, "V_AV1", 5) && !*found) { *found = 1; v->vtrack = v->cur_track; }
    } else if (id == 0x63A2u) {
      if (*found && v->cur_track == v->vtrack && cats_av1s__set_cfg(v, p + body, end - body)) return -1;
    } else if (id == 0xA3u || id == 0xA1u) {
      size_t tl;
      uint64_t tr;
      if (cats_av1s__vint(p + body, end - body, &tl, &tr, 0) == 0 && end - body >= tl + 3) {
        int16_t rel = (int16_t)(((unsigned)p[body + tl] << 8) | p[body + tl + 1]);
        uint8_t flags = p[body + tl + 2];
        if (*found && !(flags & 0x06) && (v->vtrack < 0 || (int64_t)tr == v->vtrack) &&
            cats_av1s__add(v, p + body + tl + 3, end - body - tl - 3, cluster_tc + rel))
          return -1;
      }
    }
    pos = end;
  }
  return 0;
}

/* ---- ISO BMFF: first av01 track (sample tables from cats_avif.h) ---- */
static inline int cats_av1s__open_mp4(cats_av1s *v, const uint8_t *src, size_t n)
{
  cats_heif__span file = {src, n}, moov = {NULL, 0};
  cats_avif__trak t;
  int have = 0;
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
    pr = cats_avif__parse_trak(b.data, &t);
    if (pr < 0) return -1;
    if (pr > 0) continue;
    if (t.handler == CATS_HEIF__TAG('a','u','x','v')) { cats_avif__trak_free(&t); continue; }
    have = 1;
  }
  if (!have) return -1;
  if (t.config && cats_av1s__set_cfg(v, t.config, t.config_size)) { cats_avif__trak_free(&t); return -1; }
  v->has_nclx = (unsigned)t.has_nclx; v->matrix = t.matrix; v->full = t.full_range;
  uint64_t total = 0;
  for (uint32_t i = 0; i < t.nsamples; i++) {
    if (t.offset[i] > n || t.size[i] > n - t.offset[i] || cats_av1s__add(v, src + t.offset[i], t.size[i], (int64_t)total)) {
      cats_avif__trak_free(&t);
      return -1;
    }
    total += t.dur[i];
  }
  if (total && t.nsamples && t.timescale) {
    v->fps_num = (uint32_t)((uint64_t)t.nsamples * t.timescale);
    v->fps_den = (uint32_t)total;
  }
  cats_avif__trak_free(&t);
  return v->count ? 0 : -1;
}

/* Decode the next packet; 1 if it produced a shown frame, 0 if not, -1 at the end. */
static inline int cats_av1s__step(cats_av1s *v, int want_pixels)
{
  if (v->next >= v->count) return -1;
  const cats_av1s__pkt *k = &v->pk[v->next];
  size_t cfgn = v->next == 0 ? v->cfgn : 0, used = 0;
  v->next++;
  if (cfgn + k->n > v->bufcap) {
    uint8_t *nb = (uint8_t *)realloc(v->buf, cfgn + k->n + 64);
    if (!nb) return 0;
    v->buf = nb; v->bufcap = cfgn + k->n + 64;
  }
  if (cfgn) memcpy(v->buf, v->cfg, cfgn);
  memcpy(v->buf + cfgn, k->p, k->n);
  v->d->skip_grain = want_pixels ? 0 : 1;
  int r = a1_decode_next(v->d, v->buf, cfgn + k->n, &used);
  v->have++;                         /* one display frame per temporal unit, even if it showed nothing */
  return r == 0;
}

static inline int cats_av1s__reset(cats_av1s *v, size_t k)
{
  a1_destroy(v->d);
  v->d = (a1dec *)calloc(1, sizeof *v->d);
  if (!v->d) return -1;
  /* the sequence header normally travels in the key frame TU as well; feed the configOBUs first anyway */
  if (v->cfgn && k) {
    size_t used = 0;
    v->d->skip_grain = 1;
    a1_decode_next(v->d, v->cfg, v->cfgn, &used);
  }
  v->next = k;
  v->have = (int64_t)k - 1;
  return 0;
}

/* colour conversion of the held picture, nearest-neighbour scaled to width x height */
static inline int cats_av1s__rgba(cats_av1s *v, uint8_t *rgba)
{
  const a1dec *d = v->d;
  unsigned w = d->UpscaledWidth, h = d->FrameHeight, bd = d->BitDepth, x, y;
  if (!w || !h || !d->plane[0]) return -1;
  unsigned mc = v->has_nclx ? v->matrix : d->matrix_coefficients, full = v->has_nclx ? v->full : d->color_range;
  if (mc == 2) mc = 6;
  float maxv = (float)((1 << bd) - 1), sh = (float)(1 << (bd - 8));
  float ys = full ? 255.0f / maxv : 255.0f / (219.0f * sh), yo = full ? 0.0f : 16.0f * sh;
  float cs = full ? 255.0f / maxv : 255.0f / (224.0f * sh), co = 128.0f * sh;
  cats_avif__kk k = cats_avif__coeffs(mc);
  float kg = 1.0f - k.kr - k.kb;
  unsigned sx = d->subsampling_x, sy = d->subsampling_y;
  for (y = 0; y < v->height; y++) {
    unsigned syy = h == v->height ? y : (unsigned)((uint64_t)y * h / v->height);
    const uint16_t *yp = d->plane[0] + (size_t)syy * d->stride[0];
    const uint16_t *up = d->NumPlanes > 1 ? d->plane[1] + (size_t)(syy >> sy) * d->stride[1] : NULL;
    const uint16_t *vp = d->NumPlanes > 1 ? d->plane[2] + (size_t)(syy >> sy) * d->stride[2] : NULL;
    uint8_t *row = rgba + (size_t)y * v->width * 4;
    for (x = 0; x < v->width; x++) {
      unsigned sxx = w == v->width ? x : (unsigned)((uint64_t)x * w / v->width);
      float Y = ((float)yp[sxx] - yo) * ys, R, G, B;
      if (!up) { R = G = B = Y; }
      else if (mc == 0) {
        G = Y;
        B = ((float)up[sxx >> sx] - (full ? 0.0f : 16.0f * sh)) * ys;
        R = ((float)vp[sxx >> sx] - (full ? 0.0f : 16.0f * sh)) * ys;
      } else {
        float U = ((float)up[sxx >> sx] - co) * cs, V = ((float)vp[sxx >> sx] - co) * cs;
        R = Y + 2.0f * (1.0f - k.kr) * V;
        B = Y + 2.0f * (1.0f - k.kb) * U;
        G = (Y - k.kr * R - k.kb * B) / kg;
      }
      row[x * 4] = (uint8_t)(cats_avif__cl(R) + 0.5f); row[x * 4 + 1] = (uint8_t)(cats_avif__cl(G) + 0.5f);
      row[x * 4 + 2] = (uint8_t)(cats_avif__cl(B) + 0.5f); row[x * 4 + 3] = 255;
    }
  }
  return 0;
}

static inline int cats_av1s_get(cats_av1s *v, uint64_t frame, uint8_t *rgba)
{
  if (frame >= v->count) return -1;
  int64_t want = (int64_t)frame;
  if (!v->d && cats_av1s__reset(v, 0)) return -1;
  if (want != v->have) {
    size_t k = (size_t)want;
    while (k > 0 && !v->pk[k].key) k--;
    if (want < v->have || (int64_t)v->next < (int64_t)k) {
      if (cats_av1s__reset(v, k)) return -1;
    }
    while (v->have < want) {
      if (cats_av1s__step(v, v->have + 1 == want) < 0) return -1;
    }
  }
  return cats_av1s__rgba(v, rgba);
}

static inline cats_av1s *cats_av1s_open(const uint8_t *src, size_t n)
{
  if (!src || n < 32) return NULL;
  cats_av1s *v = (cats_av1s *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->vtrack = -1; v->cur_track = -1; v->pts0 = -1; v->pts1 = 0;
  if (src[0] == 0x1A && src[1] == 0x45 && src[2] == 0xDF && src[3] == 0xA3) {
    int found = 0;
    if (cats_av1s__walk(v, src, n, 0, 0, &found) || !found || !v->count) goto fail;
    if (v->pts1 > v->pts0 && v->count > 1) {
      v->fps_num = (uint32_t)((v->count - 1) * 1000);
      v->fps_den = (uint32_t)(v->pts1 - v->pts0);
    }
  } else if (!memcmp(src, "DKIF", 4)) {
    size_t hl = (size_t)src[6] | ((size_t)src[7] << 8), pos = hl < 32 ? 32 : hl;
    uint32_t den = (uint32_t)src[16] | ((uint32_t)src[17] << 8) | ((uint32_t)src[18] << 16) | ((uint32_t)src[19] << 24);
    uint32_t num = (uint32_t)src[20] | ((uint32_t)src[21] << 8) | ((uint32_t)src[22] << 16) | ((uint32_t)src[23] << 24);
    if (memcmp(src + 8, "AV01", 4)) goto fail;
    while (pos + 12 <= n) {
      size_t fs = (size_t)src[pos] | ((size_t)src[pos + 1] << 8) | ((size_t)src[pos + 2] << 16) | ((size_t)src[pos + 3] << 24);
      if (fs > n - pos - 12) break;
      if (cats_av1s__add(v, src + pos + 12, fs, 0)) goto fail;
      pos += 12 + fs;
    }
    v->fps_num = den && num ? den : 30;
    v->fps_den = den && num ? num : 1;
  } else if (!memcmp(src + 4, "ftyp", 4)) {
    if (cats_av1s__open_mp4(v, src, n)) goto fail;
  } else goto fail;
  if (!v->count) goto fail;
  if (!v->fps_num || !v->fps_den) { v->fps_num = 30; v->fps_den = 1; }
  v->pk[0].key = 1;
  /* the first decoded frame fixes the output size */
  if (cats_av1s__reset(v, 0)) goto fail;
  while (v->have < 0) {
    if (cats_av1s__step(v, 1) < 0) goto fail;
  }
  v->width = v->d->UpscaledWidth; v->height = v->d->FrameHeight;
  if (!v->width || !v->height || !v->d->plane[0]) goto fail;
  return v;
fail:
  cats_av1s_close(v);
  return NULL;
}

#endif /* CATS_AV1S_H */
