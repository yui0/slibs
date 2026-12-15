/*
 * cats_m4vs.h - streaming MPEG-4 Part 2 video (mp4v) from an ISO-BMFF / mp4 file.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 *   cats_m4vs *v = cats_m4vs_open(file, n);    // NULL if there is no mp4v track (or it needs unsupported tools)
 *   cats_m4vs_get(v, frame, rgba);             // width*height*4; sequential access is incremental,
 *                                              // a seek restarts at the previous keyframe
 */
#ifndef CATS_M4VS_H
#define CATS_M4VS_H

#include "cats_avc.h"        /* mp4 box helpers (cats_h264.h) */
#include "cats_mpeg4v.h"
#include "cats_ogm.h"
#include "cats_mpgs.h"

typedef struct {
  const uint8_t **sp;
  uint32_t *sn;
  uint8_t *key;
  uint32_t count, next;
  size_t first, shown;
  unsigned width, height, fps_num, fps_den;
  cats_m4v *d;
  uint8_t *extra;
  size_t extra_n;
  uint64_t out_idx;
  /* ogm (MPEG-4 ASP with B-VOPs): display frame -> decode step that completes it */
  cats_ogm_video *ogm;
  uint32_t *avail;
  uint8_t *which;
  uint8_t *ptype;
  cats_mpgs *mpg;               /* MPEG-1 video (program stream / elementary stream) */
} cats_m4vs;

static inline uint64_t cats_m4vs_frames(const cats_m4vs *v) { return v->shown; }

static inline void cats_m4vs_close(cats_m4vs *v)
{
  if (!v) return;
  cats_m4v_free(v->d);
  cats_mpgs_close(v->mpg);
  free(v->sp); free(v->sn); free(v->key); free(v->extra);
  free(v->avail); free(v->which); free(v->ptype);
  if (v->ogm) { cats_ogm_video_free(v->ogm); free(v->ogm); }
  free(v);
}

static inline cats_m4vs *cats_m4vs_open(const uint8_t *src, size_t n)
{
  if (!src || n < 16 || memcmp(src + 4, "ftyp", 4)) return NULL;
  cats_h264__mp4_span1474 file = {src, n}, movie = {0}, data[64];
  size_t position = 0, dc = 0;
  while (position < n) {
    cats_h264__mp4_span1474 box;
    const uint8_t *tag;
    if (cats_h264__mp4_box_next(file, &position, &box, &tag)) { if (movie.p && dc) break; return NULL; }
    if (!memcmp(tag, "moov", 4)) { if (movie.p) return NULL; movie = box; }
    else if (!memcmp(tag, "mdat", 4)) {
      if (dc && data[dc-1].p + data[dc-1].n < box.p && box.p - (data[dc-1].p + data[dc-1].n) <= 16) data[dc-1].n = (size_t)(box.p - data[dc-1].p) + box.n;
      else { if (dc >= 64) return NULL; data[dc++] = box; }
    } else if (!memcmp(tag, "moof", 4)) return NULL;
  }
  if (!movie.p || !dc) return NULL;

  cats_h264__mp4_track tr;
  cats_h264__mp4_span1474 track = {0}, esds = {0};
  memset(&tr, 0, sizeof tr);
  tr.lenient = 1;
  size_t off = 0;
  int found = 0;
  while (off < movie.n && !found) {
    cats_h264__mp4_span1474 t, media = {0}, handler = {0}, mdhd = {0}, minf = {0}, table = {0}, stsd = {0}, entry = {0};
    const uint8_t *tag;
    if (cats_h264__mp4_box_next(movie, &off, &t, &tag)) return NULL;
    if (memcmp(tag, "trak", 4) || cats_h264__mp4_child1474(t, "mdia", &media) ||
        cats_h264__mp4_child1474(media, "hdlr", &handler) || handler.n < 12 || memcmp(handler.p + 8, "vide", 4)) continue;
    if (cats_h264__mp4_child1474(media, "mdhd", &mdhd) || mdhd.n < 20 || mdhd.p[0] > 1 || (mdhd.p[0] == 1 && mdhd.n < 24) ||
        cats_h264__mp4_child1474(media, "minf", &minf) || cats_h264__mp4_child1474(minf, "stbl", &table) ||
        cats_h264__mp4_child1474(table, "stsd", &stsd) || stsd.n < 8 || cats_h264__mp4_word(stsd.p + 4) != 1) continue;
    cats_h264__mp4_span1474 entries = {stsd.p + 8, stsd.n - 8};
    if (cats_h264__mp4_child1474(entries, "mp4v", &entry) || entry.n < 78) continue;
    cats_h264__mp4_span1474 children = {entry.p + 78, entry.n - 78};
    if (cats_h264__mp4_child1474(children, "esds", &esds)) continue;
    tr.rate = cats_h264__mp4_word(mdhd.p + (mdhd.p[0] ? 20 : 12));
    tr.width = (uint32_t)cats_h264__mp4_read1474(entry.p + 24, 2);
    tr.height = (uint32_t)cats_h264__mp4_read1474(entry.p + 26, 2);
    if (!tr.rate || cats_h264__mp4_sample_tables(table, &tr)) continue;
    track = t;
    found = 1;
  }
  if (!found) return NULL;

  cats_m4vs *v = (cats_m4vs *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->extra = (uint8_t *)malloc(esds.n);
  if (!v->extra) goto fail;
  memcpy(v->extra, esds.p, esds.n);
  v->extra_n = esds.n;
  v->d = cats_m4v_new(v->extra, v->extra_n);
  if (!v->d || !v->d->have_vol) goto fail;
  v->width = v->d->w;
  v->height = v->d->h;
  v->count = tr.count;
  v->sp = (const uint8_t **)malloc((size_t)v->count * sizeof *v->sp);
  v->sn = (uint32_t *)malloc((size_t)v->count * sizeof *v->sn);
  v->key = (uint8_t *)calloc(v->count, 1);
  if (!v->sp || !v->sn || !v->key) goto fail;
  uint32_t sample = 0, run = 0;
  for (uint32_t chunk = 0; chunk < tr.chunk_count; ++chunk) {
    const uint8_t *mapping = tr.chunks.p + 8 + (size_t)run * 12;
    if (run + 1 < tr.runs && cats_h264__mp4_word(mapping + 12) == chunk + 1) { ++run; mapping += 12; }
    uint32_t cnt = cats_h264__mp4_word(mapping + 4);
    if (cnt > tr.count - sample) goto fail;
    uint64_t offset = cats_h264__mp4_read1474(tr.offsets.p + 8 + (size_t)chunk * tr.offset_bytes, tr.offset_bytes);
    size_t m = 0, pos = 0;
    for (; m < dc; ++m) {
      size_t begin = (size_t)(data[m].p - src);
      if (offset >= begin && offset - begin < data[m].n) { pos = (size_t)(offset - begin); break; }
    }
    if (m == dc) goto fail;
    for (uint32_t i = 0; i < cnt; ++i, ++sample) {
      size_t size = tr.fixed ? tr.fixed : cats_h264__mp4_word(tr.sizes.p + 12 + (size_t)sample * 4);
      if (size > data[m].n - pos) goto fail;
      v->sp[sample] = data[m].p + pos;
      v->sn[sample] = (uint32_t)size;
      v->key[sample] = size ? (uint8_t)cats_m4v_key(v->sp[sample], size) : 0;
      pos += size;
    }
  }
  if (sample != tr.count) goto fail;
  v->key[0] = 1;
  v->fps_num = tr.rate;
  v->fps_den = tr.delta ? tr.delta : 1;
  v->first = 0;
  v->shown = v->count;
  {
    size_t first = 0, shown = 0;
    if (!cats_h264__mp4_edit_window(movie, track, &tr, &first, &shown) && shown && first < v->count && first + shown <= v->count) {
      v->first = first;
      v->shown = shown;
    }
  }
  cats_m4v_free(v->d);
  v->d = NULL;
  return v;
fail:
  cats_m4vs_close(v);
  return NULL;
}


/* ---- ogm: MPEG-4 Part 2 video in an Ogg file, B-VOPs decoded and reordered ---- */
static inline int cats_m4vs__ogm_fourcc(const char *f)
{
  static const char *ok[] = {"DIVX", "divx", "DX50", "XVID", "xvid", "FMP4", "MP4V", "mp4v", "M4S2", "3IV2", "DIV5x"};
  for (unsigned i = 0; i + 1 < sizeof ok / sizeof *ok; i++) if (!memcmp(f, ok[i], 4)) return 1;
  return 0;
}

static inline cats_m4vs *cats_m4vs__from_pk(cats_m4vs *v);

static inline cats_m4vs *cats_m4vs_open_ogm(const uint8_t *src, size_t n)
{
  if (!src || n < 64 || memcmp(src, "OggS", 4)) return NULL;
  cats_m4vs *v = (cats_m4vs *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->ogm = (cats_ogm_video *)calloc(1, sizeof *v->ogm);
  if (!v->ogm || cats_ogm_video_open(src, n, v->ogm) || !cats_m4vs__ogm_fourcc(v->ogm->fourcc)) { cats_m4vs_close(v); return NULL; }
  return cats_m4vs__from_pk(v);
}

/* MPEG-4 Part 2 video chunks (e.g. from an avi): off/size into src, one VOP per chunk, frame rate fps_num/fps_den */
static inline cats_m4vs *cats_m4vs_open_chunks(const uint8_t *src, const uint32_t *off, const uint32_t *size, size_t count, unsigned fps_num, unsigned fps_den)
{
  if (!src || !count || !fps_num || !fps_den) return NULL;
  cats_m4vs *v = (cats_m4vs *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->ogm = (cats_ogm_video *)calloc(1, sizeof *v->ogm);
  if (!v->ogm) { cats_m4vs_close(v); return NULL; }
  v->ogm->pk = (cats_ogm_pkt *)calloc(count, sizeof *v->ogm->pk);
  if (!v->ogm->pk) { cats_m4vs_close(v); return NULL; }
  for (size_t i = 0; i < count; i++) { v->ogm->pk[i].p = src + off[i]; v->ogm->pk[i].n = size[i]; }
  v->ogm->count = v->ogm->cap = count;
  v->ogm->time_unit = fps_den * 10000000ull;
  v->ogm->samples_per_unit = fps_num;
  return cats_m4vs__from_pk(v);
}

static inline cats_m4vs *cats_m4vs__from_pk(cats_m4vs *v)
{
  cats_ogm_video *o = v->ogm;
  v->count = (uint32_t)o->count;
  v->sp = (const uint8_t **)malloc((size_t)v->count * sizeof *v->sp);
  v->sn = (uint32_t *)malloc((size_t)v->count * sizeof *v->sn);
  v->key = (uint8_t *)calloc(v->count, 1);
  v->ptype = (uint8_t *)malloc(v->count);
  v->avail = (uint32_t *)malloc((size_t)v->count * sizeof *v->avail);
  v->which = (uint8_t *)malloc(v->count);
  if (!v->sp || !v->sn || !v->key || !v->ptype || !v->avail || !v->which) goto fail;
  for (uint32_t i = 0; i < v->count; i++) {
    const uint8_t *p = o->pk[i].p;
    uint32_t len = o->pk[i].n;
    v->sp[i] = p; v->sn[i] = len;
    v->ptype[i] = 255;
    for (uint32_t k = 0; k + 5 <= len; k++)
      if (!p[k] && !p[k + 1] && p[k + 2] == 1 && p[k + 3] == 0xB6) { v->ptype[i] = (uint8_t)(p[k + 4] >> 6); if (v->ptype[i] == 3) v->ptype[i] = 1; break; }
    v->key[i] = v->ptype[i] == 0;
  }
  /* decoder from the first intra packet (the VOL header travels in-band) */
  {
    uint32_t first = 0;
    while (first < v->count && !v->key[first]) first++;
    if (first >= v->count) goto fail;
    size_t en = v->sn[first] < 512 ? v->sn[first] : 512;
    v->extra = (uint8_t *)malloc(en);
    if (!v->extra) goto fail;
    memcpy(v->extra, v->sp[first], en);
    v->extra_n = en;
    v->d = cats_m4v_new(v->extra, v->extra_n);
    if (!v->d || !v->d->have_vol) goto fail;
    v->width = v->d->w; v->height = v->d->h;
    cats_m4v_free(v->d);
    v->d = NULL;
  }
  /* display order: an I/P picture is shown after the B pictures that follow it in the stream */
  {
    uint32_t nd = 0;
    int pend = -1;
    for (uint32_t i = 0; i < v->count; i++) {
      if (v->ptype[i] == 255 || v->ptype[i] > 2) continue;
      if (v->ptype[i] == 2) { v->avail[nd] = i; v->which[nd++] = 0; }
      else {
        if (pend >= 0) { v->avail[nd] = i; v->which[nd++] = 1; }
        pend = (int)i;
      }
    }
    if (pend >= 0) { v->avail[nd] = v->count - 1; v->which[nd++] = 2; }
    v->shown = nd;
    v->first = 0;
  }
  if (!v->shown || !o->time_unit || !o->samples_per_unit) goto fail;
  {
    uint64_t a = o->samples_per_unit * 10000000ull, b = o->time_unit, x = a, y = b;
    while (y) { uint64_t t = x % y; x = y; y = t; }
    v->fps_num = (unsigned)(a / x); v->fps_den = (unsigned)(b / x);
  }
  return v;
fail:
  cats_m4vs_close(v);
  return NULL;
}

static inline int cats_m4vs__get_b(cats_m4vs *v, uint64_t frame, uint8_t *rgba)
{
  uint32_t j = v->avail[frame];
  int wh = v->which[frame];
  if (!v->d || j + 1 < v->next || (j >= v->next + 600)) {
    /* restart at the last intra packet <= j */
    uint32_t kf = j ? j - 1 : 0;
    while (kf > 0 && !v->key[kf]) kf--;
    cats_m4v_free(v->d);
    v->d = cats_m4v_new(v->extra, v->extra_n);
    if (!v->d) return -1;
    v->d->decode_b = 1;
    v->next = kf;
  }
  if (v->next > j + 1) return -1;
  while (v->next <= j) {
    uint32_t k = v->next++;
    if (v->sn[k] && v->ptype[k] != 255) cats_m4v_decode(v->d, v->sp[k], v->sn[k]);
  }
  if (!cats_m4v_have(v->d)) return -1;
  cats_m4v_rgba_which(v->d, wh, rgba);
  return 0;
}

/* MPEG-1 video in an MPEG program stream: *audio receives the malloc'd MPEG audio elementary stream (or NULL) */
static inline cats_m4vs *cats_m4vs_open_mpg(const uint8_t *src, size_t n, uint8_t **audio, size_t *an)
{
  cats_mpgs *g = cats_mpgs_open(src, n, audio, an);
  if (!g) return NULL;
  cats_m4vs *v = (cats_m4vs *)calloc(1, sizeof *v);
  if (!v) { cats_mpgs_close(g); if (audio) { free(*audio); *audio = NULL; } return NULL; }
  v->mpg = g; v->width = g->width; v->height = g->height; v->fps_num = g->fps_num; v->fps_den = g->fps_den; v->shown = g->shown;
  return v;
}

/* display frame `frame` (0-based, within the edit window) as RGBA; 0 on success */
static inline int cats_m4vs_get(cats_m4vs *v, uint64_t frame, uint8_t *rgba)
{
  if (v->mpg) return cats_mpgs_get(v->mpg, frame, rgba);
  if (frame >= v->shown) return -1;
  if (v->ogm) return cats_m4vs__get_b(v, frame, rgba);
  uint64_t want = frame + v->first;
  uint32_t kf = (uint32_t)(want < v->count ? want : v->count - 1);
  while (kf > 0 && !v->key[kf]) kf--;
  if (!v->d || want < v->out_idx || kf > v->out_idx) {
    cats_m4v_free(v->d);
    v->d = cats_m4v_new(v->extra, v->extra_n);
    if (!v->d) return -1;
    v->next = kf;
    v->out_idx = kf;
  }
  while (v->out_idx <= want && v->next < v->count) {
    uint32_t k = v->next++;
    if (v->sn[k]) cats_m4v_decode(v->d, v->sp[k], v->sn[k]);
    v->out_idx = (uint64_t)k + 1;
  }
  if (v->out_idx <= want || !cats_m4v_have(v->d)) return -1;
  cats_m4v_rgba(v->d, rgba);
  return 0;
}

#endif
