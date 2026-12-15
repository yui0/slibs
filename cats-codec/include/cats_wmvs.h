/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

/* cats_wmvs.h - streaming WMV3 (Windows Media Video 9) source for players: ASF demux + cats_wmv3 decoder,
 * random access by constant-rate frame index (the file's timestamps are mapped onto a fixed frame rate,
 * repeating the previous picture where frames were dropped).
 *
 *   cats_wmvs *w = cats_wmvs_open(file, n);         // NULL if not an ASF file with a decodable WMV3 stream
 *   w->width, w->height, w->fps_num, w->fps_den, cats_wmvs_frames(w)
 *   cats_wmvs_get(w, frame, rgba);                  // 0 on success; rgba = width * height * 4
 *   cats_wmvs_close(w);
 */
#ifndef CATS_WMVS_H
#define CATS_WMVS_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cats_asf.h"
#include "cats_wmv3.h"
#include "cats_wmv2.h"

typedef struct {
  cats_asf *asf;
  cats_wmv3 *dec;
  cats_wmv2 *dec2;                 /* WMV2 (Windows Media Video 8) */
  unsigned width, height, fps_num, fps_den;
  size_t frames;
  int64_t cur;                     /* video object index decoded last, -1 none */
  uint8_t *buf;
  size_t bufcap;
} cats_wmvs;

static inline size_t cats_wmvs_frames(const cats_wmvs *w) { return w ? w->frames : 0; }

static inline void cats_wmvs__rate(cats_wmvs *w)
{
  const cats_asf_stream *s = &w->asf->v;
  int64_t d[256];
  unsigned n = 0;
  for (size_t i = 1; i < s->count && n < 256; ++i) {
    int64_t t = s->pk[i].pts - s->pk[i - 1].pts;
    if (t > 0 && t < 200) d[n++] = t;
  }
  /* median */
  for (unsigned i = 1; i < n; ++i) { int64_t v = d[i]; unsigned j = i; while (j && d[j - 1] > v) { d[j] = d[j - 1]; --j; } d[j] = v; }
  double ms = n ? (double)d[n / 2] : 33.37;
  if (n > 8) {                                  /* mean of the lower half is closer to the true period when frames are dropped */
    double sum = 0;
    unsigned k = n / 2 + 1;
    for (unsigned i = 0; i < k; ++i) sum += (double)d[i];
    ms = sum / k;
  }
  static const struct { unsigned n, d; } cand[] = {{24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30, 1}, {50, 1}, {60000, 1001}, {60, 1}, {15, 1}, {12, 1}, {10, 1}, {20, 1}};
  double fps = 1000.0 / ms, best = 1e9;
  w->fps_num = 30000; w->fps_den = 1001;
  for (unsigned i = 0; i < sizeof cand / sizeof *cand; ++i) {
    double f = (double)cand[i].n / cand[i].d, e = fps > f ? fps / f - 1 : f / fps - 1;
    if (e < best) { best = e; w->fps_num = cand[i].n; w->fps_den = cand[i].d; }
  }
  if (best > 0.03) { w->fps_num = 1000; w->fps_den = (unsigned)(ms + 0.5); if (!w->fps_den) w->fps_den = 33; }
}

static inline void cats_wmvs_close(cats_wmvs *w)
{
  if (!w) return;
  cats_wmv3_free(w->dec);
  cats_wmv2_free(w->dec2);
  cats_asf_close(w->asf);
  free(w->buf);
  free(w);
}

static inline cats_wmvs *cats_wmvs_open(const uint8_t *file, size_t n)
{
  cats_asf *a = cats_asf_open(file, n);
  if (!a) return NULL;
  if (!a->has_video || !a->v.count || (a->vid.fourcc != 0x33564d57u /* 'WMV3' */ && a->vid.fourcc != 0x32564d57u /* 'WMV2' */)) { cats_asf_close(a); return NULL; }
  cats_wmvs *w = (cats_wmvs *)calloc(1, sizeof *w);
  if (!w) { cats_asf_close(a); return NULL; }
  w->asf = a;
  if (a->vid.fourcc == 0x32564d57u) w->dec2 = cats_wmv2_new(a->vid.extra, a->vid.extra_n, a->vid.width, a->vid.height);
  else w->dec = cats_wmv3_new(a->vid.extra, a->vid.extra_n, a->vid.width, a->vid.height);
  if (!w->dec && !w->dec2) { cats_wmvs_close(w); return NULL; }
  w->width = a->vid.width;
  w->height = a->vid.height;
  w->cur = -1;
  cats_wmvs__rate(w);
  int64_t last = a->v.pk[a->v.count - 1].pts;
  if (last < 0) last = 0;
  w->frames = (size_t)((uint64_t)last * w->fps_num / ((uint64_t)w->fps_den * 1000u)) + 1;
  return w;
}

/* decode video object k (0 = ok) */
static inline int cats_wmvs__feed(cats_wmvs *w, size_t k)
{
  const cats_asf_pkt *p = &w->asf->v.pk[k];
  if (p->size + 16u > w->bufcap) {
    size_t nc = (size_t)p->size + 65536;
    uint8_t *nb = (uint8_t *)realloc(w->buf, nc);
    if (!nb) return -2;
    w->buf = nb;
    w->bufcap = nc;
  }
  if (cats_asf_read(w->asf, &w->asf->v, k, w->buf)) return -1;
  return w->dec2 ? cats_wmv2_decode(w->dec2, w->buf, p->size) : cats_wmv3_decode(w->dec, w->buf, p->size);
}

static inline int cats_wmvs_get(cats_wmvs *w, uint64_t frame, uint8_t *rgba)
{
  if (!w || !rgba) return -1;
  const cats_asf_stream *s = &w->asf->v;
  int64_t t = (int64_t)(frame * 1000u * w->fps_den / w->fps_num);
  /* last object with pts <= t */
  size_t lo = 0, hi = s->count;
  while (lo + 1 < hi) {
    size_t mid = (lo + hi) / 2;
    if (s->pk[mid].pts <= t) lo = mid; else hi = mid;
  }
  int64_t k = (int64_t)lo;
  if (k != w->cur) {
    int64_t from = w->cur + 1;
    if (w->cur < 0 || k < w->cur || k - w->cur > 120) {           /* seek: restart from the previous key object */
      int64_t kf = k;
      while (kf > 0 && !s->pk[kf].key) --kf;
      if (w->cur < 0 || k < w->cur || kf > w->cur) from = kf;
    }
    for (int64_t i = from; i <= k; ++i) cats_wmvs__feed(w, (size_t)i);
    w->cur = k;
  }
  if (w->dec2) { if (!cats_wmv2_have(w->dec2)) return -1; cats_wmv2_rgba(w->dec2, rgba); return 0; }
  return cats_wmv3_rgba(w->dec, rgba);
}

#endif
