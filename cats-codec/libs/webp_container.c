/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libwebpdemux.so.2 / libwebpmux.so.3 compatible container API:
 * WebPDemux*, WebPAnimDecoder*, WebPMux*, WebPAnimEncoder*.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "webp/decode.h"
#include "webp/encode.h"
#include "webp/demux.h"
#include "webp/mux.h"

int WebPGetDemuxVersion(void) { return 0x010600; }
int WebPGetMuxVersion(void) { return 0x010600; }

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint32_t le24(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16); }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void put24(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); }

/* ======================= demux ======================= */
typedef struct {
  int x, y, w, h, dur, dispose, blend, has_alpha, complete;
  size_t off, size;      /* fragment inside the buffer */
} cframe;
typedef struct {
  char fourcc[4];
  size_t off, size;      /* payload */
} cchunk;
struct WebPDemuxer {
  uint8_t *mem;
  size_t size;
  uint32_t flags, cw, ch, loop, bgcolor;
  int nframes, nchunks;
  cframe *frames;
  cchunk *chunks;
  WebPDemuxState state;
};

/* inspect an image chunk (VP8/VP8L payload) for size and alpha */
static int img_info(const void *tag, const uint8_t *pl, size_t n, int *w, int *h, int *alpha)
{
  if (!memcmp(tag, "VP8L", 4)) {
    if (n < 5 || pl[0] != 0x2f) return 0;
    *w = 1 + (pl[1] | ((pl[2] & 0x3f) << 8));
    *h = 1 + ((pl[2] >> 6) | (pl[3] << 2) | ((pl[4] & 0xf) << 10));
    *alpha = (pl[4] >> 4) & 1;
    return 1;
  }
  if (n < 10 || pl[3] != 0x9d || pl[4] != 1 || pl[5] != 0x2a) return 0;
  *w = (pl[6] | (pl[7] << 8)) & 0x3fff;
  *h = (pl[8] | (pl[9] << 8)) & 0x3fff;
  *alpha = 0;
  return *w && *h;
}

static int add_chunk(WebPDemuxer *d, const char *fourcc, size_t off, size_t size)
{
  cchunk *n = (cchunk *)realloc(d->chunks, (size_t)(d->nchunks + 1) * sizeof *n);
  if (!n) return 0;
  d->chunks = n;
  memcpy(n[d->nchunks].fourcc, fourcc, 4);
  n[d->nchunks].off = off;
  n[d->nchunks].size = size;
  d->nchunks++;
  return 1;
}
static int add_frame(WebPDemuxer *d, const cframe *f)
{
  cframe *n = (cframe *)realloc(d->frames, (size_t)(d->nframes + 1) * sizeof *n);
  if (!n) return 0;
  d->frames = n;
  n[d->nframes++] = *f;
  return 1;
}

/* parse the sub chunks of one frame: [off,end) ; returns 1 ok, 0 error, -1 truncated */
static int parse_frame_chunks(WebPDemuxer *d, size_t off, size_t end, cframe *f, int *got_image)
{
  size_t alpha_off = 0, first = 0;
  int alpha_seen = 0;
  *got_image = 0;
  while (off + 8 <= end) {
    const uint8_t *c = d->mem + off;
    size_t len = le32(c + 4), padded = len + (len & 1);
    if (padded > end - off - 8) return -1;
    if (!memcmp(c, "ALPH", 4)) {
      if (alpha_seen || *got_image) return 0;
      alpha_seen = 1; alpha_off = off; first = off;
    } else if (!memcmp(c, "VP8 ", 4) || !memcmp(c, "VP8L", 4)) {
      int w, h, a;
      if (*got_image) return 0;
      if (!img_info(c, c + 8, len, &w, &h, &a)) return 0;
      if (f->w && (f->w != w || f->h != h)) return 0;
      f->w = w; f->h = h;
      f->has_alpha = alpha_seen || a;
      if (!alpha_seen) first = off;
      (void)alpha_off;
      f->off = first;
      f->size = off + 8 + padded - first;
      f->complete = 1;
      *got_image = 1;
      off += 8 + padded;
      break;
    }
    off += 8 + padded;
  }
  return 1;
}

WebPDemuxer *WebPDemuxInternal(const WebPData *data, int allow_partial, WebPDemuxState *state, int version)
{
  WebPDemuxer *d;
  size_t off, riff_end;
  int have_vp8x = 0, bare_images = 0;
  if (state) *state = WEBP_DEMUX_PARSE_ERROR;
  if ((version >> 8) != (WEBP_DEMUX_ABI_VERSION >> 8) || !data || !data->bytes || data->size < 12) {
    if (state && data && data->bytes && data->size < 12) *state = WEBP_DEMUX_PARSING_HEADER;
    return NULL;
  }
  if (memcmp(data->bytes, "RIFF", 4) || memcmp(data->bytes + 8, "WEBP", 4)) return NULL;
  d = (WebPDemuxer *)calloc(1, sizeof *d);
  if (!d) return NULL;
  d->mem = (uint8_t *)malloc(data->size + 1);
  if (!d->mem) { free(d); return NULL; }
  memcpy(d->mem, data->bytes, data->size);
  d->size = data->size;
  riff_end = (size_t)le32(d->mem + 4) + 8;
  if (riff_end < 12) goto bad;
  if (riff_end > d->size) {
    if (!allow_partial) goto bad;
    riff_end = d->size;
  }
  d->state = WEBP_DEMUX_PARSED_HEADER;
  for (off = 12; off + 8 <= riff_end;) {
    const uint8_t *c = d->mem + off;
    size_t len = le32(c + 4), padded = len + (len & 1);
    if (padded > riff_end - off - 8) {
      if (!allow_partial) goto bad;
      break;
    }
    if (!memcmp(c, "VP8X", 4)) {
      if (have_vp8x || len < 10) goto bad;
      have_vp8x = 1;
      d->flags = c[8];
      d->cw = 1 + le24(c + 12);
      d->ch = 1 + le24(c + 15);
    } else if (!memcmp(c, "ANIM", 4)) {
      if (len < 6) goto bad;
      d->bgcolor = le32(c + 8);
      d->loop = (uint32_t)(c[12] | (c[13] << 8));
    } else if (!memcmp(c, "ANMF", 4)) {
      cframe f;
      int got, rc;
      if (len < 16 || !have_vp8x || !(d->flags & ANIMATION_FLAG)) goto bad;
      memset(&f, 0, sizeof f);
      f.x = (int)(2 * le24(c + 8)); f.y = (int)(2 * le24(c + 11));
      f.w = (int)(1 + le24(c + 14)); f.h = (int)(1 + le24(c + 17));
      f.dur = (int)le24(c + 20);
      f.dispose = (c[23] & 1) ? WEBP_MUX_DISPOSE_BACKGROUND : WEBP_MUX_DISPOSE_NONE;
      f.blend = (c[23] & 2) ? WEBP_MUX_NO_BLEND : WEBP_MUX_BLEND;
      rc = parse_frame_chunks(d, off + 8 + 16, off + 8 + len, &f, &got);
      if (rc == 0 || (rc == 1 && !got)) goto bad;
      if (rc == -1) { if (!allow_partial) goto bad; }
      else {
        if ((uint32_t)(f.x + f.w) > d->cw || (uint32_t)(f.y + f.h) > d->ch) goto bad;
        if (!add_frame(d, &f)) goto bad;
      }
    } else if (!memcmp(c, "ALPH", 4) || !memcmp(c, "VP8 ", 4) || !memcmp(c, "VP8L", 4)) {
      cframe f;
      int got, rc;
      if (d->flags & ANIMATION_FLAG) goto bad;
      if (bare_images) goto bad;
      memset(&f, 0, sizeof f);
      rc = parse_frame_chunks(d, off, riff_end, &f, &got);
      if (rc == 0 || (rc == 1 && !got)) {
        if (rc == 1 && allow_partial) break;
        goto bad;
      }
      if (rc == -1) { if (!allow_partial) goto bad; break; }
      f.dur = 0;
      if (!d->cw) { d->cw = (uint32_t)f.w; d->ch = (uint32_t)f.h; }
      else if (d->cw != (uint32_t)f.w || d->ch != (uint32_t)f.h) goto bad;
      if (!add_frame(d, &f)) goto bad;
      bare_images = 1;
      /* skip all of the image's chunks */
      off = f.off + f.size;
      continue;
    } else {
      if (!add_chunk(d, (const char *)c, off + 8, len)) goto bad;
    }
    off += 8 + padded;
  }
  if (!d->nframes) {
    if (!allow_partial) goto bad;
    d->state = WEBP_DEMUX_PARSED_HEADER;
    if (!have_vp8x) { free(d->mem); free(d->frames); free(d->chunks); free(d); if (state) *state = WEBP_DEMUX_PARSING_HEADER; return NULL; }
  } else {
    d->state = (riff_end == (size_t)le32(d->mem + 4) + 8 && off >= riff_end - 7) ? WEBP_DEMUX_DONE : WEBP_DEMUX_PARSED_HEADER;
    if (!allow_partial) d->state = WEBP_DEMUX_DONE;
  }
  if (!(d->flags & ANIMATION_FLAG) && d->nframes > 1) goto bad;
  if (!d->cw && d->nframes) { d->cw = (uint32_t)d->frames[0].w; d->ch = (uint32_t)d->frames[0].h; }
  if (d->nframes && !(d->flags & ANIMATION_FLAG) && d->frames[0].has_alpha) d->flags |= ALPHA_FLAG;
  if (state) *state = d->state;
  return d;
bad:
  free(d->mem); free(d->frames); free(d->chunks); free(d);
  if (state) *state = WEBP_DEMUX_PARSE_ERROR;
  return NULL;
}

void WebPDemuxDelete(WebPDemuxer *d)
{
  if (!d) return;
  free(d->mem); free(d->frames); free(d->chunks); free(d);
}

uint32_t WebPDemuxGetI(const WebPDemuxer *d, WebPFormatFeature f)
{
  if (!d) return 0;
  switch (f) {
    case WEBP_FF_FORMAT_FLAGS: return d->flags;
    case WEBP_FF_CANVAS_WIDTH: return d->cw;
    case WEBP_FF_CANVAS_HEIGHT: return d->ch;
    case WEBP_FF_LOOP_COUNT: return d->loop;
    case WEBP_FF_BACKGROUND_COLOR: return d->bgcolor;
    case WEBP_FF_FRAME_COUNT: return (uint32_t)d->nframes;
  }
  return 0;
}

static int fill_iter(const WebPDemuxer *d, int n, WebPIterator *it)
{
  const cframe *f;
  if (n < 1 || n > d->nframes) return 0;
  f = &d->frames[n - 1];
  it->frame_num = n;
  it->num_frames = d->nframes;
  it->x_offset = f->x; it->y_offset = f->y;
  it->width = f->w; it->height = f->h;
  it->duration = f->dur;
  it->dispose_method = (WebPMuxAnimDispose)f->dispose;
  it->blend_method = (WebPMuxAnimBlend)f->blend;
  it->complete = f->complete;
  it->has_alpha = f->has_alpha;
  it->fragment.bytes = d->mem + f->off;
  it->fragment.size = f->size;
  it->private_ = (void *)d;
  return 1;
}

int WebPDemuxGetFrame(const WebPDemuxer *d, int n, WebPIterator *it)
{
  if (!d || !it) return 0;
  memset(it, 0, sizeof *it);
  if (n == 0) n = d->nframes;   /* 0 = last frame */
  return fill_iter(d, n, it);
}
int WebPDemuxNextFrame(WebPIterator *it)
{
  const WebPDemuxer *d;
  if (!it || !it->private_) return 0;
  d = (const WebPDemuxer *)it->private_;
  return fill_iter(d, it->frame_num + 1, it);
}
int WebPDemuxPrevFrame(WebPIterator *it)
{
  const WebPDemuxer *d;
  if (!it || !it->private_ || it->frame_num <= 1) return 0;
  d = (const WebPDemuxer *)it->private_;
  return fill_iter(d, it->frame_num - 1, it);
}
void WebPDemuxReleaseIterator(WebPIterator *it) { (void)it; }

static int fill_chunk_iter(const WebPDemuxer *d, const char *fourcc, int n, WebPChunkIterator *it)
{
  int i, count = 0, hit = -1, k = 0;
  for (i = 0; i < d->nchunks; i++) if (!memcmp(d->chunks[i].fourcc, fourcc, 4)) count++;
  if (!count) return 0;
  if (n == 0) n = count;
  if (n < 1 || n > count) return 0;
  for (i = 0; i < d->nchunks; i++) if (!memcmp(d->chunks[i].fourcc, fourcc, 4) && ++k == n) { hit = i; break; }
  it->chunk_num = n;
  it->num_chunks = count;
  it->chunk.bytes = d->mem + d->chunks[hit].off;
  it->chunk.size = d->chunks[hit].size;
  it->private_ = (void *)d;
  memcpy(it->pad, fourcc, 4);   /* remember the tag for Next/Prev */
  return 1;
}
int WebPDemuxGetChunk(const WebPDemuxer *d, const char fourcc[4], int n, WebPChunkIterator *it)
{
  if (!d || !it || !fourcc) return 0;
  memset(it, 0, sizeof *it);
  return fill_chunk_iter(d, fourcc, n, it);
}
int WebPDemuxNextChunk(WebPChunkIterator *it)
{
  char tag[4];
  if (!it || !it->private_) return 0;
  memcpy(tag, it->pad, 4);
  return fill_chunk_iter((const WebPDemuxer *)it->private_, tag, it->chunk_num + 1, it);
}
int WebPDemuxPrevChunk(WebPChunkIterator *it)
{
  char tag[4];
  if (!it || !it->private_ || it->chunk_num <= 1) return 0;
  memcpy(tag, it->pad, 4);
  return fill_chunk_iter((const WebPDemuxer *)it->private_, tag, it->chunk_num - 1, it);
}
void WebPDemuxReleaseChunkIterator(WebPChunkIterator *it) { (void)it; }

/* ======================= anim decoder ======================= */
struct WebPAnimDecoder {
  WebPDemuxer *demux;
  WebPAnimDecoderOptions opt;
  WebPAnimInfo info;
  uint8_t *curr, *prev, *out;     /* canvas RGBA (straight); out is the mode-converted copy */
  WebPIterator prev_iter;
  int prev_valid, prev_key, next_frame;
  int prev_end_ts;
};

int WebPAnimDecoderOptionsInitInternal(WebPAnimDecoderOptions *o, int version)
{
  if ((version >> 8) != (WEBP_DEMUX_ABI_VERSION >> 8) || !o) return 0;
  memset(o, 0, sizeof *o);
  o->color_mode = MODE_RGBA;
  return 1;
}

WebPAnimDecoder *WebPAnimDecoderNewInternal(const WebPData *data, const WebPAnimDecoderOptions *opt, int version)
{
  WebPAnimDecoder *dec;
  WebPAnimDecoderOptions def;
  if ((version >> 8) != (WEBP_DEMUX_ABI_VERSION >> 8) || !data) return NULL;
  if (!opt) { WebPAnimDecoderOptionsInitInternal(&def, version); opt = &def; }
  if (opt->color_mode != MODE_RGBA && opt->color_mode != MODE_BGRA && opt->color_mode != MODE_rgbA && opt->color_mode != MODE_bgrA) return NULL;
  dec = (WebPAnimDecoder *)calloc(1, sizeof *dec);
  if (!dec) return NULL;
  dec->opt = *opt;
  dec->demux = WebPDemux(data);
  if (!dec->demux) { free(dec); return NULL; }
  dec->info.canvas_width = dec->demux->cw;
  dec->info.canvas_height = dec->demux->ch;
  dec->info.loop_count = dec->demux->loop;
  dec->info.bgcolor = dec->demux->bgcolor;
  dec->info.frame_count = (uint32_t)dec->demux->nframes;
  {
    size_t n = (size_t)dec->info.canvas_width * dec->info.canvas_height * 4;
    if (!dec->info.canvas_width || !dec->info.canvas_height || n / 4 / dec->info.canvas_width != dec->info.canvas_height) { WebPDemuxDelete(dec->demux); free(dec); return NULL; }
    dec->curr = (uint8_t *)calloc(n, 1);
    dec->prev = (uint8_t *)calloc(n, 1);
    dec->out = (uint8_t *)calloc(n, 1);
    if (!dec->curr || !dec->prev || !dec->out) { free(dec->curr); free(dec->prev); free(dec->out); WebPDemuxDelete(dec->demux); free(dec); return NULL; }
  }
  dec->next_frame = 1;
  return dec;
}

int WebPAnimDecoderGetInfo(const WebPAnimDecoder *dec, WebPAnimInfo *info)
{
  if (!dec || !info) return 0;
  *info = dec->info;
  return 1;
}
int WebPAnimDecoderHasMoreFrames(const WebPAnimDecoder *dec) { return dec && dec->next_frame <= (int)dec->info.frame_count; }
void WebPAnimDecoderReset(WebPAnimDecoder *dec)
{
  if (!dec) return;
  dec->next_frame = 1;
  dec->prev_valid = 0;
  dec->prev_key = 0;
  dec->prev_end_ts = 0;
  memset(dec->curr, 0, (size_t)dec->info.canvas_width * dec->info.canvas_height * 4);
  memset(dec->prev, 0, (size_t)dec->info.canvas_width * dec->info.canvas_height * 4);
}
const WebPDemuxer *WebPAnimDecoderGetDemuxer(const WebPAnimDecoder *dec) { return dec ? dec->demux : NULL; }
void WebPAnimDecoderDelete(WebPAnimDecoder *dec)
{
  if (!dec) return;
  WebPDemuxDelete(dec->demux);
  free(dec->curr); free(dec->prev); free(dec->out);
  free(dec);
}

static int covers_canvas(const WebPIterator *it, int cw, int ch) { return it->width == cw && it->height == ch; }

static uint8_t blend_chan(uint32_t s, uint32_t sa, uint32_t d, uint32_t da, uint32_t scale)
{
  return (uint8_t)(((s * sa + d * da) * scale) >> 24);
}
static void blend_px(uint8_t *src, const uint8_t *dst)
{
  uint32_t sa = src[3];
  if (sa == 255) return;
  if (sa == 0) { memcpy(src, dst, 4); return; }
  {
    uint32_t da = dst[3], dfa = (da * (256 - sa)) >> 8, ba = sa + dfa, scale = (1u << 24) / ba;
    src[0] = blend_chan(src[0], sa, dst[0], dfa, scale);
    src[1] = blend_chan(src[1], sa, dst[1], dfa, scale);
    src[2] = blend_chan(src[2], sa, dst[2], dfa, scale);
    src[3] = (uint8_t)ba;
  }
}

int WebPAnimDecoderGetNext(WebPAnimDecoder *dec, uint8_t **buf, int *timestamp)
{
  WebPIterator it;
  WebPDecoderConfig cfg;
  int cw, ch, key, x, y, rc = 0;
  size_t stride, total;
  if (!dec || !buf || !timestamp || !WebPAnimDecoderHasMoreFrames(dec)) return 0;
  cw = (int)dec->info.canvas_width; ch = (int)dec->info.canvas_height;
  stride = (size_t)cw * 4; total = stride * ch;
  if (!WebPDemuxGetFrame(dec->demux, dec->next_frame, &it)) return 0;
  if (dec->next_frame == 1) key = 1;
  else if ((!it.has_alpha || it.blend_method == WEBP_MUX_NO_BLEND) && covers_canvas(&it, cw, ch)) key = 1;
  else if (dec->prev_iter.dispose_method == WEBP_MUX_DISPOSE_BACKGROUND && (covers_canvas(&dec->prev_iter, cw, ch) || dec->prev_key)) key = 1;
  else key = 0;
  if (key) memset(dec->curr, 0, total); else memcpy(dec->curr, dec->prev, total);
  if (!WebPInitDecoderConfig(&cfg)) return 0;
  cfg.output.colorspace = MODE_RGBA;
  cfg.output.is_external_memory = 1;
  cfg.output.width = it.width; cfg.output.height = it.height;
  cfg.output.u.RGBA.rgba = dec->curr + (size_t)it.y_offset * stride + (size_t)it.x_offset * 4;
  cfg.output.u.RGBA.stride = (int)stride;
  cfg.output.u.RGBA.size = total - ((size_t)it.y_offset * stride + (size_t)it.x_offset * 4);
  rc = WebPDecode(it.fragment.bytes, it.fragment.size, &cfg);
  WebPFreeDecBuffer(&cfg.output);
  if (rc != VP8_STATUS_OK) return 0;
  if (it.blend_method == WEBP_MUX_BLEND && !key) {
    for (y = 0; y < it.height; y++) {
      int cy = it.y_offset + y;
      for (x = 0; x < it.width; x++) {
        int cx = it.x_offset + x;
        if (dec->prev_iter.dispose_method == WEBP_MUX_DISPOSE_BACKGROUND &&
            cx >= dec->prev_iter.x_offset && cx < dec->prev_iter.x_offset + dec->prev_iter.width &&
            cy >= dec->prev_iter.y_offset && cy < dec->prev_iter.y_offset + dec->prev_iter.height) continue;
        blend_px(dec->curr + (size_t)cy * stride + (size_t)cx * 4, dec->prev + (size_t)cy * stride + (size_t)cx * 4);
      }
    }
  }
  /* state for the next frame */
  memcpy(dec->prev, dec->curr, total);
  if (it.dispose_method == WEBP_MUX_DISPOSE_BACKGROUND) {
    for (y = 0; y < it.height; y++) memset(dec->prev + (size_t)(it.y_offset + y) * stride + (size_t)it.x_offset * 4, 0, (size_t)it.width * 4);
  }
  dec->prev_iter = it;
  dec->prev_key = key;
  dec->prev_valid = 1;
  dec->prev_end_ts += it.duration;
  *timestamp = dec->prev_end_ts;
  dec->next_frame++;
  /* output in the requested colour mode */
  {
    size_t i;
    memcpy(dec->out, dec->curr, total);
    for (i = 0; i < (size_t)cw * ch; i++) {
      uint8_t *p = dec->out + 4 * i;
      if (dec->opt.color_mode == MODE_BGRA || dec->opt.color_mode == MODE_bgrA) { uint8_t t = p[0]; p[0] = p[2]; p[2] = t; }
      if ((dec->opt.color_mode == MODE_rgbA || dec->opt.color_mode == MODE_bgrA) && p[3] != 255) {
        uint32_t a = p[3];
        p[0] = (uint8_t)((p[0] * (a * 32897u)) >> 23); p[1] = (uint8_t)((p[1] * (a * 32897u)) >> 23); p[2] = (uint8_t)((p[2] * (a * 32897u)) >> 23);
      }
    }
  }
  *buf = dec->out;
  return 1;
}

/* ======================= mux ======================= */
typedef struct {
  char fourcc[4];
  uint8_t *data;
  size_t size;
} mchunk;
typedef struct {
  uint8_t *bits;   /* ALPH? + VP8/VP8L chunk bytes (with headers) */
  size_t size;
  int x, y, dur, dispose, blend;
} mframe;
struct WebPMux {
  mframe *frames;
  int nframes, is_anim;
  mchunk *chunks;
  int nchunks;
  mframe image;
  int has_image;
  int cw, ch, has_canvas;
  uint32_t bgcolor;
  int loop;
  int has_anim;
};

WebPMux *WebPNewInternal(int version)
{
  if ((version >> 8) != (WEBP_MUX_ABI_VERSION >> 8)) return NULL;
  return (WebPMux *)calloc(1, sizeof(WebPMux));
}

void WebPMuxDelete(WebPMux *m)
{
  int i;
  if (!m) return;
  for (i = 0; i < m->nframes; i++) free(m->frames[i].bits);
  for (i = 0; i < m->nchunks; i++) free(m->chunks[i].data);
  free(m->frames); free(m->chunks); free(m->image.bits);
  free(m);
}

/* normalize a bitstream into chunk bytes (ALPH?+VP8/VP8L with headers); returns malloc'd, sets w/h/alpha */
static uint8_t *normalize_bitstream(const WebPData *bs, size_t *out_n, int *w, int *h, int *alpha)
{
  const uint8_t *p = bs->bytes;
  size_t n = bs->size, off = 0;
  uint8_t *out;
  if (!p || n < 12) return NULL;
  if (!memcmp(p, "RIFF", 4)) {
    size_t a = 0, an = 0, i = 0, in = 0;
    const uint8_t *tag = NULL;
    for (off = 12; off + 8 <= n;) {
      size_t len = le32(p + off + 4), pad = len + (len & 1);
      if (!memcmp(p + off, "ALPH", 4) && !an) { a = off; an = 8 + pad; }
      else if ((!memcmp(p + off, "VP8 ", 4) || !memcmp(p + off, "VP8L", 4)) && !in) { i = off; in = 8 + pad; tag = p + off; }
      if (pad > n - off - 8) break;
      off += 8 + pad;
    }
    if (!in || i + in > n + 1) return NULL;
    if (i + in > n) in = n - i;
    if (!img_info(tag, p + i + 8, in - 8, w, h, alpha)) return NULL;
    out = (uint8_t *)malloc(an + in + 1);
    if (!out) return NULL;
    if (an) memcpy(out, p + a, an);
    memcpy(out + an, p + i, in);
    if (an) *alpha = 1;
    *out_n = an + in;
    return out;
  }
  if (!memcmp(p, "ALPH", 4) || !memcmp(p, "VP8 ", 4) || !memcmp(p, "VP8L", 4)) {
    cframe f; int got;
    WebPDemuxer tmp;
    memset(&tmp, 0, sizeof tmp);
    memset(&f, 0, sizeof f);
    tmp.mem = (uint8_t *)p; tmp.size = n;
    if (parse_frame_chunks(&tmp, 0, n, &f, &got) != 1 || !got) return NULL;
    out = (uint8_t *)malloc(f.size + 1);
    if (!out) return NULL;
    memcpy(out, p + f.off, f.size);
    *out_n = f.size; *w = f.w; *h = f.h; *alpha = f.has_alpha;
    return out;
  }
  /* raw VP8 / VP8L payload: wrap it */
  {
    int is_l = p[0] == 0x2f, ok;
    size_t padded = n + (n & 1);
    char tag[4];
    memcpy(tag, is_l ? "VP8L" : "VP8 ", 4);
    ok = img_info(tag, p, n, w, h, alpha);
    if (!ok) return NULL;
    out = (uint8_t *)calloc(1, 8 + padded + 1);
    if (!out) return NULL;
    memcpy(out, tag, 4); put32(out + 4, (uint32_t)n); memcpy(out + 8, p, n);
    *out_n = 8 + padded;
    return out;
  }
}

static WebPMuxError set_canvas_from_image(WebPMux *m, int w, int h)
{
  if (!m->has_canvas) { m->cw = w; m->ch = h; m->has_canvas = 1; }
  return WEBP_MUX_OK;
}

WebPMuxError WebPMuxSetImage(WebPMux *m, const WebPData *bs, int copy)
{
  int w, h, a;
  size_t n;
  uint8_t *bits;
  (void)copy;
  if (!m || !bs || !bs->bytes || !bs->size) return WEBP_MUX_INVALID_ARGUMENT;
  if (m->nframes) return WEBP_MUX_INVALID_ARGUMENT;
  bits = normalize_bitstream(bs, &n, &w, &h, &a);
  if (!bits) return WEBP_MUX_BAD_DATA;
  free(m->image.bits);
  m->image.bits = bits; m->image.size = n; m->has_image = 1;
  m->cw = w; m->ch = h; m->has_canvas = 1;
  return WEBP_MUX_OK;
}

WebPMuxError WebPMuxPushFrame(WebPMux *m, const WebPMuxFrameInfo *fi, int copy)
{
  int w, h, a;
  size_t n;
  uint8_t *bits;
  mframe *nf;
  (void)copy;
  if (!m || !fi || !fi->bitstream.bytes) return WEBP_MUX_INVALID_ARGUMENT;
  if (m->has_image) return WEBP_MUX_INVALID_ARGUMENT;
  if (fi->id != WEBP_CHUNK_ANMF && fi->id != WEBP_CHUNK_IMAGE) return WEBP_MUX_INVALID_ARGUMENT;
  if (fi->x_offset < 0 || fi->y_offset < 0 || fi->duration < 0 || fi->duration > 0xffffff) return WEBP_MUX_INVALID_ARGUMENT;
  bits = normalize_bitstream(&fi->bitstream, &n, &w, &h, &a);
  if (!bits) return WEBP_MUX_BAD_DATA;
  if ((fi->x_offset & 1) || (fi->y_offset & 1)) { /* libwebp requires even offsets */
    free(bits); return WEBP_MUX_INVALID_ARGUMENT;
  }
  nf = (mframe *)realloc(m->frames, (size_t)(m->nframes + 1) * sizeof *nf);
  if (!nf) { free(bits); return WEBP_MUX_MEMORY_ERROR; }
  m->frames = nf;
  nf[m->nframes].bits = bits; nf[m->nframes].size = n;
  nf[m->nframes].x = fi->x_offset; nf[m->nframes].y = fi->y_offset;
  nf[m->nframes].dur = fi->duration; nf[m->nframes].dispose = fi->dispose_method; nf[m->nframes].blend = fi->blend_method;
  m->nframes++;
  m->is_anim = 1;
  (void)set_canvas_from_image;
  return WEBP_MUX_OK;
}

static int fourcc_is(const char *f, const char *t) { return !memcmp(f, t, 4); }

WebPMuxError WebPMuxSetChunk(WebPMux *m, const char fourcc[4], const WebPData *cd, int copy)
{
  int i;
  mchunk *nc;
  uint8_t *dup;
  (void)copy;
  if (!m || !fourcc || !cd || (cd->size && !cd->bytes)) return WEBP_MUX_INVALID_ARGUMENT;
  if (fourcc_is(fourcc, "VP8X") || fourcc_is(fourcc, "ANIM") || fourcc_is(fourcc, "ANMF") || fourcc_is(fourcc, "ALPH") || fourcc_is(fourcc, "VP8 ") || fourcc_is(fourcc, "VP8L")) return WEBP_MUX_INVALID_ARGUMENT;
  dup = (uint8_t *)malloc(cd->size + 1);
  if (!dup) return WEBP_MUX_MEMORY_ERROR;
  memcpy(dup, cd->bytes, cd->size);
  /* ICCP / EXIF / XMP are unique: replace; unknown chunks of the same tag replace too (libwebp behaviour) */
  for (i = 0; i < m->nchunks; i++) if (!memcmp(m->chunks[i].fourcc, fourcc, 4)) {
    free(m->chunks[i].data);
    m->chunks[i].data = dup; m->chunks[i].size = cd->size;
    return WEBP_MUX_OK;
  }
  nc = (mchunk *)realloc(m->chunks, (size_t)(m->nchunks + 1) * sizeof *nc);
  if (!nc) { free(dup); return WEBP_MUX_MEMORY_ERROR; }
  m->chunks = nc;
  memcpy(nc[m->nchunks].fourcc, fourcc, 4);
  nc[m->nchunks].data = dup; nc[m->nchunks].size = cd->size;
  m->nchunks++;
  return WEBP_MUX_OK;
}

WebPMuxError WebPMuxGetChunk(const WebPMux *m, const char fourcc[4], WebPData *out)
{
  int i;
  if (!m || !fourcc || !out) return WEBP_MUX_INVALID_ARGUMENT;
  for (i = 0; i < m->nchunks; i++) if (!memcmp(m->chunks[i].fourcc, fourcc, 4)) {
    out->bytes = m->chunks[i].data; out->size = m->chunks[i].size;
    return WEBP_MUX_OK;
  }
  return WEBP_MUX_NOT_FOUND;
}

WebPMuxError WebPMuxDeleteChunk(WebPMux *m, const char fourcc[4])
{
  int i;
  if (!m || !fourcc) return WEBP_MUX_INVALID_ARGUMENT;
  for (i = 0; i < m->nchunks; i++) if (!memcmp(m->chunks[i].fourcc, fourcc, 4)) {
    free(m->chunks[i].data);
    memmove(m->chunks + i, m->chunks + i + 1, (size_t)(m->nchunks - i - 1) * sizeof *m->chunks);
    m->nchunks--;
    return WEBP_MUX_OK;
  }
  return WEBP_MUX_NOT_FOUND;
}

WebPMuxError WebPMuxGetFrame(const WebPMux *m, uint32_t nth, WebPMuxFrameInfo *f)
{
  const mframe *s;
  if (!m || !f) return WEBP_MUX_INVALID_ARGUMENT;
  if (m->has_image) {
    if (nth != 1 && nth != 0) return WEBP_MUX_NOT_FOUND;
    s = &m->image;
    memset(f, 0, sizeof *f);
    f->id = WEBP_CHUNK_IMAGE;
  } else {
    if (nth == 0) nth = (uint32_t)m->nframes;
    if (nth < 1 || nth > (uint32_t)m->nframes) return WEBP_MUX_NOT_FOUND;
    s = &m->frames[nth - 1];
    memset(f, 0, sizeof *f);
    f->id = WEBP_CHUNK_ANMF;
    f->x_offset = s->x; f->y_offset = s->y; f->duration = s->dur;
    f->dispose_method = (WebPMuxAnimDispose)s->dispose; f->blend_method = (WebPMuxAnimBlend)s->blend;
  }
  f->bitstream.bytes = s->bits;
  f->bitstream.size = s->size;
  return WEBP_MUX_OK;
}

WebPMuxError WebPMuxDeleteFrame(WebPMux *m, uint32_t nth)
{
  if (!m) return WEBP_MUX_INVALID_ARGUMENT;
  if (nth < 1 || nth > (uint32_t)m->nframes) return WEBP_MUX_NOT_FOUND;
  free(m->frames[nth - 1].bits);
  memmove(m->frames + nth - 1, m->frames + nth, (size_t)(m->nframes - (int)nth) * sizeof *m->frames);
  m->nframes--;
  return WEBP_MUX_OK;
}

WebPMuxError WebPMuxSetAnimationParams(WebPMux *m, const WebPMuxAnimParams *p)
{
  if (!m || !p || p->loop_count < 0 || p->loop_count >= 65536) return WEBP_MUX_INVALID_ARGUMENT;
  m->bgcolor = p->bgcolor; m->loop = p->loop_count; m->has_anim = 1;
  return WEBP_MUX_OK;
}
WebPMuxError WebPMuxGetAnimationParams(const WebPMux *m, WebPMuxAnimParams *p)
{
  if (!m || !p) return WEBP_MUX_INVALID_ARGUMENT;
  if (!m->has_anim && !m->is_anim) return WEBP_MUX_NOT_FOUND;
  p->bgcolor = m->bgcolor; p->loop_count = m->loop;
  return WEBP_MUX_OK;
}
WebPMuxError WebPMuxSetCanvasSize(WebPMux *m, int w, int h)
{
  if (!m || w < 0 || h < 0 || w > (1 << 24) || h > (1 << 24) || ((w == 0) != (h == 0))) return WEBP_MUX_INVALID_ARGUMENT;
  if (w == 0) { m->has_canvas = 0; m->cw = m->ch = 0; return WEBP_MUX_OK; }
  m->cw = w; m->ch = h; m->has_canvas = 1;
  return WEBP_MUX_OK;
}
WebPMuxError WebPMuxGetCanvasSize(const WebPMux *m, int *w, int *h)
{
  if (!m || !w || !h) return WEBP_MUX_INVALID_ARGUMENT;
  if (!m->has_canvas) {
    /* derive from frames */
    int i, mw = 0, mh = 0;
    for (i = 0; i < m->nframes; i++) {
      int fw, fh, a; size_t n;
      WebPData d; uint8_t *b;
      d.bytes = m->frames[i].bits; d.size = m->frames[i].size;
      b = normalize_bitstream(&d, &n, &fw, &fh, &a);
      if (b) { free(b); if (m->frames[i].x + fw > mw) mw = m->frames[i].x + fw; if (m->frames[i].y + fh > mh) mh = m->frames[i].y + fh; }
    }
    if (!mw) return WEBP_MUX_NOT_FOUND;
    *w = mw; *h = mh;
    return WEBP_MUX_OK;
  }
  *w = m->cw; *h = m->ch;
  return WEBP_MUX_OK;
}

static int bits_have_alpha(const uint8_t *bits, size_t n)
{
  int w, h, a;
  size_t off = 0;
  if (n >= 8 && !memcmp(bits, "ALPH", 4)) return 1;
  (void)off;
  if (n >= 8 && img_info(bits, bits + 8, n - 8 > le32(bits + 4) ? le32(bits + 4) : n - 8, &w, &h, &a)) return a;
  return 0;
}
static int mux_has_alpha(const WebPMux *m)
{
  int i;
  if (m->has_image) return bits_have_alpha(m->image.bits, m->image.size);
  for (i = 0; i < m->nframes; i++) if (bits_have_alpha(m->frames[i].bits, m->frames[i].size)) return 1;
  return 0;
}

WebPMuxError WebPMuxGetFeatures(const WebPMux *m, uint32_t *flags)
{
  int i;
  if (!m || !flags) return WEBP_MUX_INVALID_ARGUMENT;
  *flags = 0;
  if (m->nframes) *flags |= ANIMATION_FLAG;
  if (mux_has_alpha(m)) *flags |= ALPHA_FLAG;
  for (i = 0; i < m->nchunks; i++) {
    if (!memcmp(m->chunks[i].fourcc, "ICCP", 4)) *flags |= ICCP_FLAG;
    else if (!memcmp(m->chunks[i].fourcc, "EXIF", 4)) *flags |= EXIF_FLAG;
    else if (!memcmp(m->chunks[i].fourcc, "XMP ", 4)) *flags |= XMP_FLAG;
  }
  return WEBP_MUX_OK;
}

WebPMuxError WebPMuxNumChunks(const WebPMux *m, WebPChunkId id, int *n)
{
  int i, c = 0;
  if (!m || !n) return WEBP_MUX_INVALID_ARGUMENT;
  switch (id) {
    case WEBP_CHUNK_ANMF: c = m->nframes; break;
    case WEBP_CHUNK_IMAGE: c = m->has_image ? 1 : 0; break;
    case WEBP_CHUNK_ALPHA: c = m->has_image && mux_has_alpha(m) ? 1 : 0; break;
    case WEBP_CHUNK_VP8X: c = (m->nframes || m->nchunks || mux_has_alpha(m)) ? 1 : 0; break;
    case WEBP_CHUNK_ANIM: c = m->has_anim || m->nframes ? 1 : 0; break;
    case WEBP_CHUNK_ICCP: case WEBP_CHUNK_EXIF: case WEBP_CHUNK_XMP: {
      const char *t = id == WEBP_CHUNK_ICCP ? "ICCP" : id == WEBP_CHUNK_EXIF ? "EXIF" : "XMP ";
      for (i = 0; i < m->nchunks; i++) if (!memcmp(m->chunks[i].fourcc, t, 4)) c++;
      break;
    }
    case WEBP_CHUNK_UNKNOWN:
      for (i = 0; i < m->nchunks; i++) if (memcmp(m->chunks[i].fourcc, "ICCP", 4) && memcmp(m->chunks[i].fourcc, "EXIF", 4) && memcmp(m->chunks[i].fourcc, "XMP ", 4)) c++;
      break;
    default: break;
  }
  *n = c;
  return WEBP_MUX_OK;
}

WebPMuxError WebPMuxAssemble(WebPMux *m, WebPData *out)
{
  size_t total = 12, pos, i;
  uint32_t flags = 0;
  uint8_t *buf;
  int k;
  int need_vp8x;
  if (!m || !out) return WEBP_MUX_INVALID_ARGUMENT;
  out->bytes = NULL; out->size = 0;
  if (!m->has_image && !m->nframes) return WEBP_MUX_NOT_FOUND;
  WebPMuxGetFeatures(m, &flags);
  need_vp8x = m->nframes || m->nchunks || (flags & ALPHA_FLAG);
  if (m->has_image && !m->nchunks && !(flags & ALPHA_FLAG) && !m->has_anim) need_vp8x = 0;
  if (need_vp8x) total += 18;
  for (k = 0; k < m->nchunks; k++) if (!memcmp(m->chunks[k].fourcc, "ICCP", 4)) total += 8 + m->chunks[k].size + (m->chunks[k].size & 1);
  if (m->nframes) {
    total += 14;
    for (k = 0; k < m->nframes; k++) total += 8 + 16 + m->frames[k].size;
  } else total += m->image.size;
  for (k = 0; k < m->nchunks; k++) if (memcmp(m->chunks[k].fourcc, "ICCP", 4)) total += 8 + m->chunks[k].size + (m->chunks[k].size & 1);
  buf = (uint8_t *)calloc(1, total + 1);
  if (!buf) return WEBP_MUX_MEMORY_ERROR;
  memcpy(buf, "RIFF", 4); put32(buf + 4, (uint32_t)(total - 8)); memcpy(buf + 8, "WEBP", 4);
  pos = 12;
  if (need_vp8x) {
    int w, h;
    if (WebPMuxGetCanvasSize(m, &w, &h) != WEBP_MUX_OK) { free(buf); return WEBP_MUX_BAD_DATA; }
    memcpy(buf + pos, "VP8X", 4); put32(buf + pos + 4, 10);
    buf[pos + 8] = (uint8_t)flags;
    put24(buf + pos + 12, (uint32_t)(w - 1)); put24(buf + pos + 15, (uint32_t)(h - 1));
    pos += 18;
  }
  for (k = 0; k < m->nchunks; k++) if (!memcmp(m->chunks[k].fourcc, "ICCP", 4)) {
    memcpy(buf + pos, "ICCP", 4); put32(buf + pos + 4, (uint32_t)m->chunks[k].size);
    memcpy(buf + pos + 8, m->chunks[k].data, m->chunks[k].size);
    pos += 8 + m->chunks[k].size + (m->chunks[k].size & 1);
  }
  if (m->nframes) {
    memcpy(buf + pos, "ANIM", 4); put32(buf + pos + 4, 6);
    put32(buf + pos + 8, m->bgcolor); buf[pos + 12] = (uint8_t)m->loop; buf[pos + 13] = (uint8_t)(m->loop >> 8);
    pos += 14;
    for (k = 0; k < m->nframes; k++) {
      const mframe *f = &m->frames[k];
      int fw, fh, a; WebPData d; size_t n; uint8_t *b;
      d.bytes = f->bits; d.size = f->size;
      b = normalize_bitstream(&d, &n, &fw, &fh, &a);
      if (!b) { free(buf); return WEBP_MUX_BAD_DATA; }
      free(b);
      memcpy(buf + pos, "ANMF", 4); put32(buf + pos + 4, (uint32_t)(16 + f->size));
      put24(buf + pos + 8, (uint32_t)(f->x / 2)); put24(buf + pos + 11, (uint32_t)(f->y / 2));
      put24(buf + pos + 14, (uint32_t)(fw - 1)); put24(buf + pos + 17, (uint32_t)(fh - 1));
      put24(buf + pos + 20, (uint32_t)f->dur);
      buf[pos + 23] = (uint8_t)((f->dispose == WEBP_MUX_DISPOSE_BACKGROUND ? 1 : 0) | (f->blend == WEBP_MUX_NO_BLEND ? 2 : 0));
      memcpy(buf + pos + 24, f->bits, f->size);
      pos += 24 + f->size;
    }
  } else {
    memcpy(buf + pos, m->image.bits, m->image.size);
    pos += m->image.size;
  }
  for (k = 0; k < m->nchunks; k++) if (memcmp(m->chunks[k].fourcc, "ICCP", 4)) {
    memcpy(buf + pos, m->chunks[k].fourcc, 4); put32(buf + pos + 4, (uint32_t)m->chunks[k].size);
    memcpy(buf + pos + 8, m->chunks[k].data, m->chunks[k].size);
    pos += 8 + m->chunks[k].size + (m->chunks[k].size & 1);
  }
  (void)i;
  out->bytes = buf; out->size = pos;
  put32(buf + 4, (uint32_t)(pos - 8));
  return WEBP_MUX_OK;
}

WebPMux *WebPMuxCreateInternal(const WebPData *bs, int copy, int version)
{
  WebPDemuxer *d;
  WebPMux *m;
  WebPData dd;
  int i;
  (void)copy;
  if ((version >> 8) != (WEBP_MUX_ABI_VERSION >> 8) || !bs || !bs->bytes) return NULL;
  dd = *bs;
  d = WebPDemuxInternal(&dd, 0, NULL, WEBP_DEMUX_ABI_VERSION);
  if (!d) return NULL;
  m = WebPMuxNew();
  if (!m) { WebPDemuxDelete(d); return NULL; }
  m->cw = (int)d->cw; m->ch = (int)d->ch; m->has_canvas = 1;
  m->bgcolor = d->bgcolor; m->loop = (int)d->loop; m->has_anim = (d->flags & ANIMATION_FLAG) != 0;
  if (d->flags & ANIMATION_FLAG) {
    for (i = 0; i < d->nframes; i++) {
      WebPMuxFrameInfo fi;
      WebPIterator it;
      memset(&fi, 0, sizeof fi);
      if (!WebPDemuxGetFrame(d, i + 1, &it)) goto bad;
      fi.bitstream = it.fragment;
      fi.x_offset = it.x_offset; fi.y_offset = it.y_offset; fi.duration = it.duration;
      fi.dispose_method = it.dispose_method; fi.blend_method = it.blend_method; fi.id = WEBP_CHUNK_ANMF;
      if (WebPMuxPushFrame(m, &fi, 1) != WEBP_MUX_OK) goto bad;
    }
  } else if (d->nframes) {
    WebPIterator it;
    if (!WebPDemuxGetFrame(d, 1, &it) || WebPMuxSetImage(m, &it.fragment, 1) != WEBP_MUX_OK) goto bad;
    m->cw = (int)d->cw; m->ch = (int)d->ch;
  }
  for (i = 0; i < d->nchunks; i++) {
    WebPData cd;
    char tag[4];
    memcpy(tag, d->chunks[i].fourcc, 4);
    cd.bytes = d->mem + d->chunks[i].off; cd.size = d->chunks[i].size;
    if (WebPMuxSetChunk(m, tag, &cd, 1) != WEBP_MUX_OK) goto bad;
  }
  WebPDemuxDelete(d);
  return m;
bad:
  WebPMuxDelete(m);
  WebPDemuxDelete(d);
  return NULL;
}

/* ======================= anim encoder ======================= */
typedef struct {
  uint8_t *bits;  /* ALPH?+VP8/L chunks */
  size_t size;
  uint8_t *rgba;  /* source canvas pixels for duplicate detection */
  int ts;
} eframe;
struct WebPAnimEncoder {
  int w, h;
  WebPAnimEncoderOptions opt;
  eframe *frames;
  int n, final_ts, have_final;
  WebPMux *chunks;     /* user chunks (ICCP/EXIF/XMP) */
  char err[64];
};

int WebPAnimEncoderOptionsInitInternal(WebPAnimEncoderOptions *o, int version)
{
  if ((version >> 8) != (WEBP_MUX_ABI_VERSION >> 8) || !o) return 0;
  memset(o, 0, sizeof *o);
  o->anim_params.loop_count = 0;
  o->anim_params.bgcolor = 0xffffffffu;
  o->minimize_size = 0;
  o->kmin = 3; o->kmax = 30;
  o->allow_mixed = 0;
  o->verbose = 0;
  return 1;
}

WebPAnimEncoder *WebPAnimEncoderNewInternal(int w, int h, const WebPAnimEncoderOptions *opt, int version)
{
  WebPAnimEncoder *e;
  WebPAnimEncoderOptions def;
  if ((version >> 8) != (WEBP_MUX_ABI_VERSION >> 8) || w <= 0 || h <= 0 || w > WEBP_MAX_DIMENSION || h > WEBP_MAX_DIMENSION) return NULL;
  if (!opt) { WebPAnimEncoderOptionsInitInternal(&def, version); opt = &def; }
  e = (WebPAnimEncoder *)calloc(1, sizeof *e);
  if (!e) return NULL;
  e->w = w; e->h = h; e->opt = *opt;
  e->chunks = WebPMuxNew();
  strcpy(e->err, "OK");
  return e;
}

static void enc_fail(WebPAnimEncoder *e, const char *m) { strncpy(e->err, m, sizeof e->err - 1); e->err[sizeof e->err - 1] = 0; }

int WebPAnimEncoderAdd(WebPAnimEncoder *e, struct WebPPicture *pic, int ts, const struct WebPConfig *cfg)
{
  if (!e) return 0;
  if (!pic) {
    if (e->n == 0) { enc_fail(e, "ERROR_NULL_PARAMETER"); return 0; }
    if (ts < e->frames[e->n - 1].ts) { enc_fail(e, "ERROR_INVALID_CONFIGURATION"); return 0; }
    e->final_ts = ts; e->have_final = 1;
    return 1;
  }
  if (pic->width != e->w || pic->height != e->h) { enc_fail(e, "ERROR_BAD_DIMENSION"); return 0; }
  if (e->n && ts <= e->frames[e->n - 1].ts) { enc_fail(e, "ERROR_INVALID_CONFIGURATION"); return 0; }
  if (e->have_final) { enc_fail(e, "ERROR_INVALID_CONFIGURATION"); return 0; }
  {
    WebPConfig defc;
    WebPMemoryWriter wr;
    WebPData d, bd;
    WebPMux *tmp;
    WebPMuxFrameInfo fi;
    eframe *nf;
    uint8_t *bits;
    size_t nb;
    int ok, x, y;
    uint8_t *rgba;
    WebPPicture p2 = *pic;
    if (!cfg) { WebPConfigInit(&defc); cfg = &defc; }
    if (!WebPValidateConfig(cfg)) { enc_fail(e, "ERROR_INVALID_CONFIGURATION"); return 0; }
    /* keep a canvas copy for duplicate detection */
    rgba = (uint8_t *)malloc((size_t)e->w * e->h * 4);
    if (!rgba) { enc_fail(e, "ERROR_OUT_OF_MEMORY"); return 0; }
    for (y = 0; y < e->h; y++) for (x = 0; x < e->w; x++) {
      uint8_t *o = rgba + ((size_t)y * e->w + x) * 4;
      if (pic->use_argb) { uint32_t v = pic->argb[(size_t)y * pic->argb_stride + x]; o[0] = (uint8_t)(v >> 16); o[1] = (uint8_t)(v >> 8); o[2] = (uint8_t)v; o[3] = (uint8_t)(v >> 24); }
      else { o[0] = pic->y[(size_t)y * pic->y_stride + x]; o[1] = pic->u[(size_t)(y >> 1) * pic->uv_stride + (x >> 1)]; o[2] = pic->v[(size_t)(y >> 1) * pic->uv_stride + (x >> 1)]; o[3] = pic->a ? pic->a[(size_t)y * pic->a_stride + x] : 255; }
    }
    if (e->n && !memcmp(e->frames[e->n - 1].rgba, rgba, (size_t)e->w * e->h * 4)) { /* identical frame: only extend the previous duration */
      free(rgba);
      nf = (eframe *)realloc(e->frames, (size_t)(e->n + 1) * sizeof *nf);
      if (!nf) { enc_fail(e, "ERROR_OUT_OF_MEMORY"); return 0; }
      e->frames = nf;
      nf[e->n].bits = NULL; nf[e->n].size = 0; nf[e->n].rgba = NULL; nf[e->n].ts = ts;
      e->n++;
      return 1;
    }
    WebPMemoryWriterInit(&wr);
    p2.writer = WebPMemoryWrite; p2.custom_ptr = &wr; p2.stats = NULL;
    ok = WebPEncode(cfg, &p2);
    if (!ok) { enc_fail(e, "ERROR_ENCODE"); WebPMemoryWriterClear(&wr); free(rgba); return 0; }
    d.bytes = wr.mem; d.size = wr.size;
    tmp = WebPMuxCreate(&d, 1);
    if (!tmp) { WebPMemoryWriterClear(&wr); free(rgba); enc_fail(e, "ERROR_ENCODE"); return 0; }
    memset(&fi, 0, sizeof fi);
    ok = WebPMuxGetFrame(tmp, 1, &fi) == WEBP_MUX_OK;
    bd = fi.bitstream;
    nb = bd.size;
    bits = ok ? (uint8_t *)malloc(nb + 1) : NULL;
    if (bits) memcpy(bits, bd.bytes, nb);
    WebPMuxDelete(tmp);
    WebPMemoryWriterClear(&wr);
    nf = (eframe *)realloc(e->frames, (size_t)(e->n + 1) * sizeof *nf);
    if (!bits || !nf) { free(bits); free(rgba); enc_fail(e, "ERROR_OUT_OF_MEMORY"); return 0; }
    e->frames = nf;
    nf[e->n].bits = bits; nf[e->n].size = nb; nf[e->n].rgba = rgba; nf[e->n].ts = ts;
    e->n++;
  }
  return 1;
}

int WebPAnimEncoderAssemble(WebPAnimEncoder *e, WebPData *out)
{
  WebPMux *m;
  int i, last_real = -1;
  if (!e || !out) return 0;
  if (!e->n) { enc_fail(e, "ERROR_NULL_PARAMETER"); return 0; }
  if (!e->have_final) {
    /* libwebp requires the terminating Add(NULL, ts); tolerate it with a 1-frame-long final duration */
    e->final_ts = e->frames[e->n - 1].ts + 100; e->have_final = 1;
  }
  m = WebPMuxNew();
  if (!m) { enc_fail(e, "ERROR_OUT_OF_MEMORY"); return 0; }
  for (i = 0; i < e->n; i++) {
    if (e->frames[i].bits) last_real = i;
  }
  {
    int pending_start = -1;
    for (i = 0; i < e->n; i++) {
      if (e->frames[i].bits) {
        WebPMuxFrameInfo fi;
        int next_ts, k;
        for (k = i + 1; k < e->n && !e->frames[k].bits; k++) { }
        next_ts = k < e->n ? e->frames[k].ts : e->final_ts;
        memset(&fi, 0, sizeof fi);
        fi.bitstream.bytes = e->frames[i].bits; fi.bitstream.size = e->frames[i].size;
        fi.duration = next_ts - e->frames[i].ts;
        fi.id = WEBP_CHUNK_ANMF;
        fi.dispose_method = WEBP_MUX_DISPOSE_NONE;
        fi.blend_method = WEBP_MUX_NO_BLEND;
        if (WebPMuxPushFrame(m, &fi, 1) != WEBP_MUX_OK) { WebPMuxDelete(m); enc_fail(e, "ERROR_ENCODE"); return 0; }
      }
      (void)pending_start;
    }
  }
  (void)last_real;
  WebPMuxSetCanvasSize(m, e->w, e->h);
  WebPMuxSetAnimationParams(m, &e->opt.anim_params);
  for (i = 0; i < e->chunks->nchunks; i++) {
    WebPData cd; cd.bytes = e->chunks->chunks[i].data; cd.size = e->chunks->chunks[i].size;
    WebPMuxSetChunk(m, e->chunks->chunks[i].fourcc, &cd, 1);
  }
  {
    WebPMuxError er = WebPMuxAssemble(m, out);
    WebPMuxDelete(m);
    if (er != WEBP_MUX_OK) { enc_fail(e, "ERROR_ENCODE"); return 0; }
  }
  return 1;
}

const char *WebPAnimEncoderGetError(WebPAnimEncoder *e) { return e ? e->err : NULL; }

void WebPAnimEncoderDelete(WebPAnimEncoder *e)
{
  int i;
  if (!e) return;
  for (i = 0; i < e->n; i++) { free(e->frames[i].bits); free(e->frames[i].rgba); }
  free(e->frames);
  WebPMuxDelete(e->chunks);
  free(e);
}

WebPMuxError WebPAnimEncoderSetChunk(WebPAnimEncoder *e, const char fourcc[4], const WebPData *cd, int copy)
{
  if (!e) return WEBP_MUX_INVALID_ARGUMENT;
  return WebPMuxSetChunk(e->chunks, fourcc, cd, copy);
}
WebPMuxError WebPAnimEncoderGetChunk(const WebPAnimEncoder *e, const char fourcc[4], WebPData *cd)
{
  if (!e) return WEBP_MUX_INVALID_ARGUMENT;
  return WebPMuxGetChunk(e->chunks, fourcc, cd);
}
WebPMuxError WebPAnimEncoderDeleteChunk(WebPAnimEncoder *e, const char fourcc[4])
{
  if (!e) return WEBP_MUX_INVALID_ARGUMENT;
  return WebPMuxDeleteChunk(e->chunks, fourcc);
}
