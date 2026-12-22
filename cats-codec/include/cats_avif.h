/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_avif.h — AVIF still-image decoder (AV1 intra frames + ISOBMFF/HEIF container).
 * One self-contained C99 header (needs cats_heif.h and cats_av1.h next to it).
 * Supports 8/10/12-bit, 4:0:0/4:2:0/4:2:2/4:4:4, separate alpha item, grid items,
 * clap/irot/imir, matrix coefficients and full/limited range. The AV1 decoder (cats_av1.h) covers
 * intra and inter frames (all prediction tools, IntraBC, film grain); animated AVIF (avis) is decoded
 * with cats_avif_anim_decode(), which returns every frame as RGBA8 plus its delay in milliseconds
 * (cats_avif_image_decode() on an avis returns the first frame). Not supported: frames whose size
 * differs from the first one, and superres/scaled references are untested.
 *
 *	cats_image img;
 *	if (cats_avif_image_decode(data, size, &img) == CATS_OK) { ... img.rgba ... }
 *	cats_image_free(&img);
 * Note: decode only; cats_avif_image_encode returns CATS_ERR_UNSUPPORTED.
 */
#ifndef CATS_AVIF_H
#define CATS_AVIF_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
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
#include "cats_heif.h"
#include "cats_av1.h"

/* ---- colour conversion ---- */
typedef struct { float kr, kb; } cats_avif__kk;

static cats_avif__kk cats_avif__coeffs(unsigned mc)
{
  cats_avif__kk k = {0.299f, 0.114f};
  switch (mc) {
    case 1: k.kr = 0.2126f; k.kb = 0.0722f; break;
    case 4: k.kr = 0.30f; k.kb = 0.11f; break;
    case 7: k.kr = 0.212f; k.kb = 0.087f; break;
    case 9: case 10: k.kr = 0.2627f; k.kb = 0.0593f; break;
    default: break;
  }
  return k;
}

static inline float cats_avif__cl(float v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

/* Fetch chroma sample with bilinear upsampling (libavif-style cell-centred weights). */
static float cats_avif__chroma(const a1dec *d, unsigned plane, unsigned x, unsigned y)
{
  unsigned sx = d->subsampling_x, sy = d->subsampling_y;
  size_t st = d->stride[plane];
  const uint16_t *p = d->plane[plane];
  unsigned cw = (d->UpscaledWidth + sx) >> sx, ch = (d->FrameHeight + sy) >> sy;
  if (!sx && !sy) return (float)p[(size_t)y * st + x];
  int cx = (int)(x >> sx), cy = (int)(y >> sy);
  int nx = sx ? cx + ((x & 1) ? 1 : -1) : cx, ny = sy ? cy + ((y & 1) ? 1 : -1) : cy;
  if (nx < 0) nx = 0;
  if (nx >= (int)cw) nx = (int)cw - 1;
  if (ny < 0) ny = 0;
  if (ny >= (int)ch) ny = (int)ch - 1;
  float a = p[(size_t)cy * st + cx], b = p[(size_t)cy * st + nx], cc = p[(size_t)ny * st + cx], dd = p[(size_t)ny * st + nx];
  if (sx && sy) return (9 * a + 3 * b + 3 * cc + dd) * (1.0f / 16);
  if (sx) return (3 * a + b) * 0.25f;
  return (3 * a + cc) * 0.25f;
}

/* Convert decoded planes into RGBA8 (colour) or an 8-bit plane (alpha / luma only). */
static void cats_avif__convert(const a1dec *d, unsigned matrix, unsigned full, uint8_t *rgba, size_t stride, int alpha_only)
{
  unsigned w = d->UpscaledWidth, h = d->FrameHeight, bd = d->BitDepth, x, y;
  float maxv = (float)((1 << bd) - 1), sh = (float)(1 << (bd - 8));
  float ys = full ? 255.0f / maxv : 255.0f / (219.0f * sh), yo = full ? 0.0f : 16.0f * sh;
  float cs = full ? 255.0f / maxv : 255.0f / (224.0f * sh), co = 128.0f * sh;
  cats_avif__kk k = cats_avif__coeffs(matrix);
  float kg = 1.0f - k.kr - k.kb;
  for (y = 0; y < h; y++) {
    uint8_t *row = rgba + (size_t)y * stride;
    const uint16_t *yp = d->plane[0] + (size_t)y * d->stride[0];
    for (x = 0; x < w; x++) {
      float Y = ((float)yp[x] - yo) * ys;
      if (alpha_only) { row[x] = (uint8_t)(cats_avif__cl(Y) + 0.5f); continue; }
      if (d->NumPlanes == 1) { uint8_t g = (uint8_t)(cats_avif__cl(Y) + 0.5f); row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = g; row[x * 4 + 3] = 255; continue; }
      float U, V, R, G, B;
      if (matrix == 0) { /* identity: GBR */
        G = Y; B = (cats_avif__chroma(d, 1, x, y) - (full ? 0.0f : 16.0f * sh)) * ys; R = (cats_avif__chroma(d, 2, x, y) - (full ? 0.0f : 16.0f * sh)) * ys;
      } else {
        U = (cats_avif__chroma(d, 1, x, y) - co) * cs; V = (cats_avif__chroma(d, 2, x, y) - co) * cs;
        R = Y + 2.0f * (1.0f - k.kr) * V;
        B = Y + 2.0f * (1.0f - k.kb) * U;
        G = (Y - k.kr * R - k.kb * B) / kg;
      }
      row[x * 4] = (uint8_t)(cats_avif__cl(R) + 0.5f); row[x * 4 + 1] = (uint8_t)(cats_avif__cl(G) + 0.5f);
      row[x * 4 + 2] = (uint8_t)(cats_avif__cl(B) + 0.5f); row[x * 4 + 3] = 255;
    }
  }
}

static int cats_avif__av1_item(cats_heif_items_ctx *c, cats_heif_items_item *it, a1dec **dec)
{
  cats_heif_item hi;
  memset(&hi, 0, sizeof hi);
  int r = cats_heif__location(c->iloc, it->id, c->source, c->idat, (size_t)256 << 20, &hi);
  if (r) return r == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  size_t cfgn = it->config_size > 4 ? it->config_size - 4 : 0;
  uint8_t *buf = (uint8_t *)malloc(cfgn + hi.payload_size);
  a1dec *d = (a1dec *)calloc(1, sizeof *d);
  if (!buf || !d) { free(buf); free(d); free(hi.payload); return CATS_ERR_NOMEM; }
  if (cfgn) memcpy(buf, it->config + 4, cfgn);
  memcpy(buf + cfgn, hi.payload, hi.payload_size);
  free(hi.payload);
  r = a1_decode_obus(d, buf, cfgn + hi.payload_size);
  free(buf);
  if (r) { a1_destroy(d); return CATS_ERR_DECODE; }
  *dec = d;
  return CATS_OK;
}

/* Decode an item (an av01 coded image or a grid of them) to planar YUV. Grids are composited in the
 * YUV domain so that chroma upsampling does not show seams at tile borders. */
static int cats_avif__yuv(cats_heif_items_ctx *c, uint32_t id, a1dec **out, unsigned *mc, unsigned *full, unsigned level)
{
  cats_heif_items_item *it = cats_heif_items_find(c, id);
  if (!it || level > 3) return CATS_ERR_DECODE;
  if (it->type == CATS_HEIF__TAG('a','v','0','1')) {
    a1dec *d = NULL;
    int r = cats_avif__av1_item(c, it, &d);
    if (r) return r;
    if ((uint64_t)d->UpscaledWidth * d->FrameHeight > CATS_HEIF_ITEMS_MAX_PIXELS) { a1_destroy(d); return CATS_ERR_DECODE; }
    *mc = it->has_nclx ? it->matrix : d->matrix_coefficients;
    *full = it->has_nclx ? it->full_range : d->color_range;
    *out = d;
    return CATS_OK;
  }
  if (it->type == CATS_HEIF__TAG('g','r','i','d')) {
    unsigned W, H, rows, cols;
    const cats_heif_items_ref *ref;
    int rc = cats_heif_items_grid(c, id, &W, &H, &rows, &cols, &ref);
    if (rc) return rc == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
    a1dec *canvas = (a1dec *)calloc(1, sizeof *canvas);
    if (!canvas) return CATS_ERR_NOMEM;
    unsigned tw = 0, th = 0;
    for (unsigned r = 0; r < rows; r++)
      for (unsigned q = 0; q < cols; q++) {
        a1dec *t = NULL; unsigned tmc, tfull;
        int rc = cats_avif__yuv(c, ref->to[r * cols + q], &t, &tmc, &tfull, level + 1);
        if (rc) { a1_destroy(canvas); return rc; }
        if (!tw) {
          tw = t->UpscaledWidth; th = t->FrameHeight;
          if ((tw & t->subsampling_x) || (th & t->subsampling_y) || (uint64_t)tw * cols < W || (uint64_t)th * rows < H) { a1_destroy(t); a1_destroy(canvas); return CATS_ERR_DECODE; }
          canvas->BitDepth = t->BitDepth; canvas->NumPlanes = t->NumPlanes; canvas->mono_chrome = t->mono_chrome;
          canvas->subsampling_x = t->subsampling_x; canvas->subsampling_y = t->subsampling_y;
          canvas->matrix_coefficients = t->matrix_coefficients; canvas->color_range = t->color_range;
          canvas->UpscaledWidth = W; canvas->FrameHeight = H; canvas->FrameWidth = W;
          *mc = tmc; *full = tfull;
          for (unsigned p = 0; p < canvas->NumPlanes; p++) {
            unsigned sx = p ? t->subsampling_x : 0, sy = p ? t->subsampling_y : 0;
            canvas->stride[p] = (size_t)(tw * cols) >> sx;
            canvas->plane[p] = (uint16_t *)calloc(canvas->stride[p] * ((size_t)(th * rows) >> sy) + 1, 2);
            if (!canvas->plane[p]) { a1_destroy(t); a1_destroy(canvas); return CATS_ERR_NOMEM; }
          }
        }
        if (t->UpscaledWidth != tw || t->FrameHeight != th || t->BitDepth != canvas->BitDepth || t->NumPlanes != canvas->NumPlanes ||
            t->subsampling_x != canvas->subsampling_x || t->subsampling_y != canvas->subsampling_y) { a1_destroy(t); a1_destroy(canvas); return CATS_ERR_DECODE; }
        for (unsigned p = 0; p < canvas->NumPlanes; p++) {
          unsigned sx = p ? t->subsampling_x : 0, sy = p ? t->subsampling_y : 0;
          for (unsigned y = 0; y < (th >> sy); y++)
            memcpy(canvas->plane[p] + ((size_t)((r * th) >> sy) + y) * canvas->stride[p] + ((q * tw) >> sx), t->plane[p] + (size_t)y * t->stride[p], (size_t)(tw >> sx) * 2);
        }
        a1_destroy(t);
      }
    *out = canvas;
    return CATS_OK;
  }
  return CATS_ERR_UNSUPPORTED;
}

/* Render one item into rgba (mode 0) or an 8-bit plane (mode 1). */
static int cats_avif__render(cats_heif_items_ctx *c, uint32_t id, int mode, uint8_t **out, unsigned *ow, unsigned *oh)
{
  a1dec *d = NULL;
  unsigned mc = 0, full = 1, bpp = mode ? 1 : 4;
  int r = cats_avif__yuv(c, id, &d, &mc, &full, 0);
  if (r) return r;
  unsigned w = d->UpscaledWidth, h = d->FrameHeight;
  uint8_t *buf = (uint8_t *)malloc((size_t)w * h * bpp);
  if (!buf) { a1_destroy(d); return CATS_ERR_NOMEM; }
  if (mc == 2) mc = 6;
  cats_avif__convert(d, mc, full, buf, (size_t)w * bpp, mode);
  *out = buf; *ow = w; *oh = h;
  a1_destroy(d);
  return CATS_OK;
}

/* AVIF still image decode. Supports coded and grid primary items, a separate alpha plane
 * (premultiplied alpha is un-premultiplied), clap/irot/imir. Result is RGBA8. */
/* ---- animated AVIF (avis): ISO BMFF 'moov' tracks of av01 samples ---- */
typedef struct {
  unsigned width, height, count;
  uint8_t **rgba;        /* count frames, each width*height*4 RGBA8 */
  unsigned *delay_ms;    /* per-frame display time in milliseconds */
} cats_avif_anim;

typedef struct {
  uint32_t handler, timescale, nsamples;
  uint64_t *offset; uint32_t *size, *dur;
  const uint8_t *config; size_t config_size;
  int has_nclx; unsigned matrix, full_range;
  unsigned alpha_ref;
} cats_avif__trak;

static void cats_avif__trak_free(cats_avif__trak *t) { free(t->offset); free(t->size); free(t->dur); memset(t, 0, sizeof *t); }

static int cats_avif__find_box(cats_heif__span s, uint32_t type, cats_heif__box *out)
{
  cats_heif__box b;
  while (s.n) {
    if (cats_heif__next(&s, &b)) return -1;
    if (b.type == type) { *out = b; return 0; }
  }
  return -1;
}

/* Parse one 'trak' whose first sample entry is fcc_a or fcc_b (config box cfg_fcc). Returns 0 with the sample tables filled,
 * 1 if it is a track of another kind, -1 on error. */
static int cats_avif__parse_trak_ex(cats_heif__span trak, cats_avif__trak *t, uint32_t fcc_a, uint32_t fcc_b, uint32_t cfg_fcc)
{
  cats_heif__box b, mdia, minf, stbl, x;
  uint64_t v, full, cnt;
  uint32_t i;
  uint64_t *chunk = NULL; uint32_t nchunks = 0;
  uint32_t *s2c_first = NULL, *s2c_n = NULL, ns2c = 0;
  int rc = -1;
  memset(t, 0, sizeof *t);
  if (cats_avif__find_box(trak, CATS_HEIF__TAG('m','d','i','a'), &mdia)) return 1;
  if (cats_avif__find_box(mdia.data, CATS_HEIF__TAG('m','d','h','d'), &b)) return -1;
  {
    cats_heif__span s = b.data;
    if (cats_heif__get(&s, 4, &full)) return -1;
    if ((full >> 24) == 1) { if (cats_heif__get(&s, 8, &v) || cats_heif__get(&s, 8, &v)) return -1; }
    else if (cats_heif__get(&s, 4, &v) || cats_heif__get(&s, 4, &v)) return -1;
    if (cats_heif__get(&s, 4, &v)) return -1;
    t->timescale = (uint32_t)v;
  }
  if (!cats_avif__find_box(mdia.data, CATS_HEIF__TAG('h','d','l','r'), &b) && b.data.n >= 12) t->handler = cats_heif__big32(b.data.p + 8);
  if (cats_avif__find_box(mdia.data, CATS_HEIF__TAG('m','i','n','f'), &minf)) return 1;
  if (cats_avif__find_box(minf.data, CATS_HEIF__TAG('s','t','b','l'), &stbl)) return 1;
  /* sample description: first entry must be av01 */
  if (cats_avif__find_box(stbl.data, CATS_HEIF__TAG('s','t','s','d'), &b)) return 1;
  {
    cats_heif__span s = b.data; cats_heif__box e;
    if (cats_heif__get(&s, 4, &full) || cats_heif__get(&s, 4, &cnt) || cnt < 1) return -1;
    if (cats_heif__next(&s, &e)) return -1;
    if (e.type != fcc_a && e.type != fcc_b) return 1;
    if (e.data.n < 78) return -1;
    {
      cats_heif__span cs = {e.data.p + 78, e.data.n - 78}; cats_heif__box cb;
      while (cs.n) {
        if (cats_heif__next(&cs, &cb)) break;
        if (cb.type == cfg_fcc) { t->config = cb.data.p; t->config_size = cb.data.n; }
        else if (cb.type == CATS_HEIF__TAG('c','o','l','r') && cb.data.n >= 11 && cats_heif__big32(cb.data.p) == CATS_HEIF__TAG('n','c','l','x')) {
          t->matrix = ((unsigned)cb.data.p[8] << 8) | cb.data.p[9]; t->full_range = cb.data.p[10] >> 7; t->has_nclx = 1;
        }
      }
    }
  }
  /* stsz */
  if (cats_avif__find_box(stbl.data, CATS_HEIF__TAG('s','t','s','z'), &x)) return -1;
  {
    cats_heif__span s = x.data; uint64_t fixed, n;
    if (cats_heif__get(&s, 4, &full) || cats_heif__get(&s, 4, &fixed) || cats_heif__get(&s, 4, &n)) return -1;
    if (n == 0 || n > 1000000 || (!fixed && n > s.n / 4)) return -1;
    t->nsamples = (uint32_t)n;
    t->size = (uint32_t *)malloc(n * 4); t->offset = (uint64_t *)malloc(n * 8); t->dur = (uint32_t *)calloc(n, 4);
    if (!t->size || !t->offset || !t->dur) goto out;
    for (i = 0; i < n; i++) {
      if (fixed) t->size[i] = (uint32_t)fixed;
      else { if (cats_heif__get(&s, 4, &v)) goto out; t->size[i] = (uint32_t)v; }
    }
  }
  /* stts */
  if (!cats_avif__find_box(stbl.data, CATS_HEIF__TAG('s','t','t','s'), &x)) {
    cats_heif__span s = x.data; uint64_t ne, k, cn, dl; uint32_t pos = 0;
    if (cats_heif__get(&s, 4, &full) || cats_heif__get(&s, 4, &ne) || ne > s.n / 8) goto out;
    for (k = 0; k < ne; k++) {
      if (cats_heif__get(&s, 4, &cn) || cats_heif__get(&s, 4, &dl)) goto out;
      for (i = 0; i < cn && pos < t->nsamples; i++) t->dur[pos++] = (uint32_t)dl;
    }
  }
  /* chunk offsets */
  if (!cats_avif__find_box(stbl.data, CATS_HEIF__TAG('s','t','c','o'), &x) || !cats_avif__find_box(stbl.data, CATS_HEIF__TAG('c','o','6','4'), &x)) {
    int wide = x.type == CATS_HEIF__TAG('c','o','6','4');
    cats_heif__span s = x.data; uint64_t n;
    if (cats_heif__get(&s, 4, &full) || cats_heif__get(&s, 4, &n) || n > s.n / (wide ? 8 : 4) || !n) goto out;
    nchunks = (uint32_t)n; chunk = (uint64_t *)malloc(n * 8);
    if (!chunk) goto out;
    for (i = 0; i < n; i++) { if (cats_heif__get(&s, wide ? 8 : 4, &v)) goto out; chunk[i] = v; }
  } else goto out;
  /* stsc */
  if (cats_avif__find_box(stbl.data, CATS_HEIF__TAG('s','t','s','c'), &x)) goto out;
  {
    cats_heif__span s = x.data; uint64_t n, a, bb, cc;
    if (cats_heif__get(&s, 4, &full) || cats_heif__get(&s, 4, &n) || n == 0 || n > s.n / 12) goto out;
    ns2c = (uint32_t)n; s2c_first = (uint32_t *)malloc(n * 4); s2c_n = (uint32_t *)malloc(n * 4);
    if (!s2c_first || !s2c_n) goto out;
    for (i = 0; i < n; i++) {
      if (cats_heif__get(&s, 4, &a) || cats_heif__get(&s, 4, &bb) || cats_heif__get(&s, 4, &cc)) goto out;
      s2c_first[i] = (uint32_t)a; s2c_n[i] = (uint32_t)bb;
    }
  }
  {
    uint32_t sample = 0, ci, e = 0;
    for (ci = 0; ci < nchunks && sample < t->nsamples; ci++) {
      uint32_t per, k; uint64_t off = chunk[ci];
      while (e + 1 < ns2c && s2c_first[e + 1] <= ci + 1) e++;
      per = s2c_n[e];
      for (k = 0; k < per && sample < t->nsamples; k++) { t->offset[sample] = off; off += t->size[sample]; sample++; }
    }
    if (sample != t->nsamples) goto out;
  }
  rc = 0;
out:
  free(chunk); free(s2c_first); free(s2c_n);
  if (rc) cats_avif__trak_free(t);
  return rc;
}

static int cats_avif__parse_trak(cats_heif__span trak, cats_avif__trak *t)
{
  return cats_avif__parse_trak_ex(trak, t, CATS_HEIF__TAG('a','v','0','1'), CATS_HEIF__TAG('a','v','0','1'), CATS_HEIF__TAG('a','v','1','C'));
}

/* Decode every sample of a track. mode 0 = RGBA frames, 1 = 8-bit luma (alpha) frames. */
static int cats_avif__decode_track(const uint8_t *file, size_t fn, const cats_avif__trak *t, int mode, uint8_t ***frames, unsigned *w, unsigned *h)
{
  a1dec *d = (a1dec *)calloc(1, sizeof *d);
  uint8_t **fr = (uint8_t **)calloc(t->nsamples, sizeof *fr);
  unsigned n = 0, i, bpp = mode ? 1 : 4;
  int r = CATS_OK;
  if (!d || !fr) { free(d); free(fr); return CATS_ERR_NOMEM; }
  *w = *h = 0;
  for (i = 0; i < t->nsamples && r == CATS_OK; i++) {
    size_t cfgn = (i == 0 && t->config_size > 4) ? t->config_size - 4 : 0, used = 0, len = t->size[i];
    uint8_t *buf; int dr;
    if (t->offset[i] > fn || len > fn - t->offset[i]) { r = CATS_ERR_DECODE; break; }
    buf = (uint8_t *)malloc(cfgn + len + 1);
    if (!buf) { r = CATS_ERR_NOMEM; break; }
    if (cfgn) memcpy(buf, t->config + 4, cfgn);
    memcpy(buf + cfgn, file + t->offset[i], len);
    dr = a1_decode_next(d, buf, cfgn + len, &used);
    free(buf);
    if (dr == 1) continue; /* no frame shown by this sample */
    if (dr) { r = CATS_ERR_DECODE; break; }
    if (!*w) {
      *w = d->UpscaledWidth; *h = d->FrameHeight;
      if (!*w || !*h || (uint64_t)*w * *h > CATS_HEIF_ITEMS_MAX_PIXELS || (uint64_t)*w * *h * bpp * t->nsamples > ((uint64_t)1 << 31)) { r = CATS_ERR_DECODE; break; }
    } else if (d->UpscaledWidth != *w || d->FrameHeight != *h) { r = CATS_ERR_UNSUPPORTED; break; }
    fr[n] = (uint8_t *)malloc((size_t)*w * *h * bpp);
    if (!fr[n]) { r = CATS_ERR_NOMEM; break; }
    {
      unsigned mc = t->has_nclx ? t->matrix : d->matrix_coefficients, full = t->has_nclx ? t->full_range : d->color_range;
      if (mc == 2) mc = 6;
      cats_avif__convert(d, mc, full, fr[n], (size_t)*w * bpp, mode);
    }
    n++;
  }
  a1_destroy(d);
  if (r == CATS_OK && n == 0) r = CATS_ERR_DECODE;
  if (r) { for (i = 0; i < n; i++) free(fr[i]); free(fr); return r; }
  /* keep frames in decode order; shown frame count may be below nsamples */
  *frames = fr;
  return (int)n + 1000000 * 0;
}

static inline void cats_avif_anim_free(cats_avif_anim *a)
{
  if (!a) return;
  if (a->rgba) for (unsigned i = 0; i < a->count; i++) free(a->rgba[i]);
  free(a->rgba); free(a->delay_ms);
  memset(a, 0, sizeof *a);
}

/* Decode all frames of an animated AVIF (avis). Returns CATS_OK; frames are RGBA8. A still AVIF returns one
 * frame via cats_avif_image_decode and is reported here as CATS_ERR_FORMAT. */
static inline int cats_avif_anim_decode(const uint8_t *src, size_t n, cats_avif_anim *out)
{
  cats_heif__span file = {src, n}, moov = {NULL, 0};
  cats_avif__trak color, alpha;
  int have_color = 0, have_alpha = 0, r = CATS_ERR_FORMAT;
  uint8_t **cf = NULL, **af = NULL;
  unsigned w = 0, h = 0, aw = 0, ah = 0, i, ncf, naf = 0;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  memset(&color, 0, sizeof color); memset(&alpha, 0, sizeof alpha);
  while (file.n) {
    cats_heif__box b;
    if (cats_heif__next(&file, &b)) return CATS_ERR_FORMAT;
    if (b.type == CATS_HEIF__TAG('m','o','o','v')) moov = b.data;
  }
  if (!moov.p) return CATS_ERR_FORMAT;
  {
    cats_heif__span m = moov;
    while (m.n) {
      cats_heif__box b; cats_avif__trak t; int pr;
      if (cats_heif__next(&m, &b)) break;
      if (b.type != CATS_HEIF__TAG('t','r','a','k')) continue;
      pr = cats_avif__parse_trak(b.data, &t);
      if (pr < 0) { cats_avif__trak_free(&color); cats_avif__trak_free(&alpha); return CATS_ERR_FORMAT; }
      if (pr > 0) continue;
      if (t.handler == CATS_HEIF__TAG('a','u','x','v')) { if (!have_alpha) { alpha = t; have_alpha = 1; } else cats_avif__trak_free(&t); }
      else if (!have_color) { color = t; have_color = 1; }
      else cats_avif__trak_free(&t);
    }
  }
  if (!have_color) { cats_avif__trak_free(&alpha); return CATS_ERR_FORMAT; }
  r = cats_avif__decode_track(src, n, &color, 0, &cf, &w, &h);
  if (r < 0 || r == CATS_OK) { if (r == CATS_OK) r = CATS_ERR_DECODE; goto done; }
  ncf = (unsigned)r; r = CATS_OK;
  if (have_alpha && cats_avif__decode_track(src, n, &alpha, 1, &af, &aw, &ah) > 0 && aw == w && ah == h) {
    naf = 0; while (naf < alpha.nsamples && af[naf]) naf++;
    for (i = 0; i < ncf && i < naf; i++)
      for (size_t k = 0; k < (size_t)w * h; k++) cf[i][k * 4 + 3] = af[i][k];
  }
  out->rgba = cf; cf = NULL;
  out->delay_ms = (unsigned *)calloc(ncf, sizeof(unsigned));
  if (!out->delay_ms) { out->count = ncf; cats_avif_anim_free(out); r = CATS_ERR_NOMEM; goto done; }
  out->width = w; out->height = h; out->count = ncf;
  {
    unsigned pos = 0;
    for (i = 0; i < color.nsamples && pos < ncf; i++)
      out->delay_ms[pos++] = color.timescale ? (unsigned)(((uint64_t)color.dur[i] * 1000 + color.timescale / 2) / color.timescale) : 0;
  }
done:
  if (cf) { for (i = 0; i < color.nsamples; i++) free(cf[i]); free(cf); }
  if (af) { for (i = 0; i < alpha.nsamples; i++) free(af[i]); free(af); }
  cats_avif__trak_free(&color); cats_avif__trak_free(&alpha);
  return r;
}

static inline int cats_avif_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  if (!src || !out) return CATS_ERR_ARG;
  cats_heif_items_ctx *c = (cats_heif_items_ctx *)malloc(sizeof *c);
  if (!c) return CATS_ERR_NOMEM;
  int r = cats_heif_items_parse(c, src, n, 0);
  if (r) {
    cats_avif_anim an;
    free(c);
    if (r == -2) return CATS_ERR_NOMEM;
    if (cats_avif_anim_decode(src, n, &an) != CATS_OK) return CATS_ERR_FORMAT;
    out->width = an.width; out->height = an.height; out->rgba = an.rgba[0]; an.rgba[0] = NULL;
    cats_avif_anim_free(&an);
    return CATS_OK;
  }
  cats_heif_items_item *prim = cats_heif_items_find(c, c->primary);
  if (!prim) { free(c); return CATS_ERR_FORMAT; }
  uint8_t *px = NULL, *al = NULL;
  unsigned w = 0, h = 0, aw = 0, ah = 0;
  r = cats_avif__render(c, c->primary, 0, &px, &w, &h);
  if (r) { free(c); return r; }
  int premul = 0;
  for (unsigned i = 0; i < c->nrefs; i++) {
    cats_heif_items_ref *ref = &c->refs[i];
    if (ref->type == CATS_HEIF__TAG('p','r','e','m') && ref->from == c->primary) premul = 1;
    if (ref->type != CATS_HEIF__TAG('a','u','x','l')) continue;
    int hit = 0;
    for (unsigned j = 0; j < ref->nto; j++) if (ref->to[j] == c->primary) hit = 1;
    cats_heif_items_item *ai = cats_heif_items_find(c, ref->from);
    if (!hit || !ai || !ai->alpha || al) continue;
    if (cats_avif__render(c, ref->from, 1, &al, &aw, &ah) == CATS_OK && (aw != w || ah != h)) { free(al); al = NULL; }
    if (al) {
      /* alpha range: limited-range alpha is expanded by the converter via color_range flag */
      for (size_t k = 0; k < (size_t)w * h; k++) px[k * 4 + 3] = al[k];
    }
  }
  free(al);
  if (premul) for (size_t k = 0; k < (size_t)w * h; k++) {
    unsigned a = px[k * 4 + 3];
    if (a && a < 255) for (int ch = 0; ch < 3; ch++) { unsigned v = (px[k * 4 + ch] * 255u + a / 2) / a; px[k * 4 + ch] = (uint8_t)(v > 255 ? 255 : v); }
  }
  r = cats_heif_items_transform(prim, &px, &w, &h);
  free(c);
  if (r) { free(px); return CATS_ERR_NOMEM; }
  out->width = w; out->height = h; out->rgba = px;
  return CATS_OK;
}

/* quality 100 is lossless (RGB); default 75. Alpha is kept when a pixel is not opaque. */
static inline int cats_avif_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_av1_image_params p;
  int q = opt && opt->quality > 0 ? opt->quality : 75;
  if (!in || !in->rgba || !in->width || !in->height || !out || !out_n) return CATS_ERR_ARG;
  memset(&p, 0, sizeof p);
  p.kind = CATS_AV1_IMAGE_RGB;
  p.width = in->width;
  p.height = in->height;
  p.depth = 8;
  p.output_format = CATS_AV1_OUTPUT_AVIF;
  p.qindex = q >= 100 ? 0 : (unsigned)((100 - q) * 5 / 2 + 1);
  p.packed = in->rgba;
  p.packed_stride = (size_t)in->width * 4;
  p.packed_bytes = p.packed_stride * in->height;
  p.has_alpha = cats__has_alpha(in) ? 1 : 0;
  uint8_t *rgb = NULL;
  if (!p.has_alpha) {
    if (!(rgb = cats__pack_rgb(in))) return CATS_ERR_NOMEM;
    p.packed = rgb;
    p.packed_stride = (size_t)in->width * 3;
    p.packed_bytes = p.packed_stride * in->height;
  }
  int rc = cats_av1_encode_image(&p, out, out_n);
  free(rgb);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

/* AV1 video in IVF. The decoder covers key frames and intra-only frames; inter frames give CATS_ERR_UNSUPPORTED. */
static inline int cats_av1_ivf_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  size_t at, count = 0, shown = 0;
  a1dec *d;
  int rc = CATS_OK;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (n < 32 || memcmp(src, "DKIF", 4) || memcmp(src + 8, "AV01", 4)) return CATS_ERR_FORMAT;
#define CATS__LE32(q) ((uint32_t)(q)[3] << 24 | (uint32_t)(q)[2] << 16 | (uint32_t)(q)[1] << 8 | (q)[0])
  for (at = 32; n - at >= 12; count++) {
    size_t size = CATS__LE32(src + at);
    if (size > n - at - 12) return CATS_ERR_DECODE;
    at += size + 12;
  }
  if (!count) return CATS_ERR_DECODE;
  d = (a1dec *)calloc(1, sizeof *d);
  if (!d) return CATS_ERR_NOMEM;
  at = 32;
  for (size_t f = 0; f < count && !rc; f++) {
    size_t size = CATS__LE32(src + at), used = 0;
    int r = a1_decode_next(d, src + at + 12, size, &used);
    at += size + 12;
    if (r == 1) continue; /* nothing shown */
    if (r) {
      rc = CATS_ERR_UNSUPPORTED;
      break;
    }
    if (!shown) {
      out->width = d->UpscaledWidth;
      out->height = d->FrameHeight;
      uint64_t bytes = (uint64_t)out->width * out->height * 4;
      if (!bytes || bytes > ((uint64_t)1 << 32) / count || !(out->rgba = (uint8_t *)malloc((size_t)bytes * count))) {
        rc = CATS_ERR_NOMEM;
        break;
      }
    } else if (d->UpscaledWidth != out->width || d->FrameHeight != out->height) {
      rc = CATS_ERR_UNSUPPORTED;
      break;
    }
    cats_avif__convert(d, d->matrix_coefficients == 2 ? 6 : d->matrix_coefficients, d->color_range,
                       out->rgba + shown * out->width * out->height * 4, (size_t)out->width * 4, 0);
    shown++;
  }
  a1_destroy(d);
  if (!rc && !shown) rc = CATS_ERR_DECODE;
  if (rc) {
    free(out->rgba);
    memset(out, 0, sizeof *out);
    return rc;
  }
  out->frames = shown;
  out->fps_num = CATS__LE32(src + 16);
  out->fps_den = CATS__LE32(src + 20);
#undef CATS__LE32
  if (!out->fps_num || !out->fps_den) {
    out->fps_num = 25;
    out->fps_den = 1;
  }
  return CATS_OK;
}

/* Every picture is a key frame (4:2:0, BT.601): fast, seekable anywhere, larger than inter coding. */
static inline int cats_av1_ivf_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  int q = opt && opt->quality > 0 ? opt->quality : 75, rc = CATS_OK;
  uint8_t *yuv, *file = NULL;
  size_t used = 32, cap = 0;
  if (!in || !in->rgba || !in->width || !in->height || !in->frames || in->frames > UINT32_MAX || !out || !out_n) return CATS_ERR_ARG;
  if (in->width > 65535 || in->height > 65535 || in->width > 2048 || in->height > 2048) return CATS_ERR_UNSUPPORTED;
  if (q > 100) q = 100;
  size_t w = in->width, h = in->height, cw = (w + 1) / 2, ch = (h + 1) / 2;
  if (!(yuv = (uint8_t *)malloc(w * h + 2 * cw * ch))) return CATS_ERR_NOMEM;
  for (size_t f = 0; f < in->frames && !rc; f++) {
    cats_av1_image_params p;
    uint8_t *one = NULL;
    size_t bytes = 0;
    cats__rgba_to_i420(in->rgba + f * w * h * 4, in->width, in->height, yuv);
    memset(&p, 0, sizeof p);
    p.kind = CATS_AV1_IMAGE_YUV;
    p.width = in->width;
    p.height = in->height;
    p.depth = 8;
    p.output_format = CATS_AV1_OUTPUT_IVF;
    p.qindex = (unsigned)((100 - q) * 5 / 2 + 1);
    p.sampling = 420;
    p.cicp = 0x80010106u; /* limited range, BT.709 primaries and transfer, BT.601 matrix */
    p.planes[0] = yuv;
    p.planes[1] = yuv + w * h;
    p.planes[2] = yuv + w * h + cw * ch;
    p.strides[0] = w;
    p.strides[1] = p.strides[2] = cw;
    p.counts[0] = w * h;
    p.counts[1] = p.counts[2] = cw * ch;
    if (cats_av1_encode_image(&p, &one, &bytes) || bytes < 44) {
      free(one);
      rc = CATS_ERR_ENCODE;
      break;
    }
    if (used + bytes > cap) {
      size_t grown = cap ? cap * 2 : bytes * (in->frames < 16 ? in->frames : 16) + 4096;
      while (grown < used + bytes) grown *= 2;
      uint8_t *t = (uint8_t *)realloc(file, grown);
      if (!t) {
        free(one);
        rc = CATS_ERR_NOMEM;
        break;
      }
      file = t;
      cap = grown;
    }
    if (!f) memcpy(file, one, 32);
    memcpy(file + used, one + 32, bytes - 32); /* one IVF frame: 12-byte header and its temporal unit */
    for (unsigned k = 0; k < 8; k++) file[used + 4 + k] = (uint8_t)((uint64_t)f >> (8 * k));
    used += bytes - 32;
    free(one);
  }
  free(yuv);
  if (rc) {
    free(file);
    return rc;
  }
  uint32_t head[3] = {in->fps_num && in->fps_den ? in->fps_num : 25, in->fps_num && in->fps_den ? in->fps_den : 1, (uint32_t)in->frames};
  for (unsigned k = 0; k < 12; k++) file[16 + k] = (uint8_t)(head[k / 4] >> (8 * (k % 4)));
  *out = file;
  *out_n = used;
  return CATS_OK;
}
#endif /* CATS_AVIF_H */
