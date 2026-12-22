/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Ogg Theora on top of cats_theoradec.h and cats_theoraenc.h.
 *
 * Basic usage:
 *	#include "cats_theora.h"   // include only, link with -lm
 *	cats_video v;
 *	if (cats_theora_video_decode(data, size, &v) == CATS_OK) {   // v.rgba: v.frames pictures of v.width x v.height RGBA8
 *		uint8_t *out; size_t out_size;
 *		if (cats_theora_video_encode(&v, NULL, &out, &out_size) == CATS_OK) cats_free(out);
 *		cats_free(v.rgba);
 *	}
 */
#ifndef CATS_THEORA_H
#define CATS_THEORA_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "cats_theoraenc.h"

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

/* ---- common video API (identical in every video header; defined once) ---- */
#ifndef CATS_COMMON_VIDEO_API_V1
#define CATS_COMMON_VIDEO_API_V1
/* frames of RGBA8, back to back: rgba = frames * width * height * 4 bytes (malloc) */
typedef struct {
  uint32_t width, height;
  uint32_t fps_num, fps_den;
  size_t frames;
  uint8_t *rgba;
} cats_video;
static inline void cats_video_free(cats_video *v)
{
  if (v) {
    free(v->rgba);
    memset(v, 0, sizeof *v);
  }
}
/* RGBA8 -> planar I420 (BT.601, limited range); chroma planes are rounded up for odd sizes */
static inline void cats__rgba_to_i420(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *yuv)
{
  uint32_t x, y, cw = (w + 1) / 2, ch = (h + 1) / 2;
  uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      const uint8_t *p = rgba + ((size_t)y * w + x) * 4;
      py[(size_t)y * w + x] = (uint8_t)(16 + ((66 * p[0] + 129 * p[1] + 25 * p[2] + 128) >> 8));
    }
  }
  for (y = 0; y < ch; y++) {
    for (x = 0; x < cw; x++) {
      int r = 0, g = 0, b = 0, n = 0, dy, dx;
      for (dy = 0; dy < 2; dy++) {
        for (dx = 0; dx < 2; dx++) {
          uint32_t sx = x * 2 + dx, sy = y * 2 + dy;
          if (sx < w && sy < h) {
            const uint8_t *p = rgba + ((size_t)sy * w + sx) * 4;
            r += p[0];
            g += p[1];
            b += p[2];
            n++;
          }
        }
      }
      r /= n;
      g /= n;
      b /= n;
      pu[(size_t)y * cw + x] = (uint8_t)(128 + ((-38 * r - 74 * g + 112 * b + 128) >> 8));
      pv[(size_t)y * cw + x] = (uint8_t)(128 + ((112 * r - 94 * g - 18 * b + 128) >> 8));
    }
  }
}
/* planar Y,U,V (8-bit, chroma subsampled by hs x vs) -> RGBA8, BT.601 limited range */
static inline void cats__planar_to_rgba(const uint8_t *yuv, uint32_t w, uint32_t h, unsigned hs, unsigned vs, uint8_t *rgba)
{
  uint32_t x, y, cw = (w + hs - 1) / hs, ch = (h + vs - 1) / vs;
  const uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      size_t c = (size_t)(y / vs) * cw + x / hs;
      int Y = py[(size_t)y * w + x] - 16, U = pu[c] - 128, V = pv[c] - 128, r, g, b;
      uint8_t *o = rgba + ((size_t)y * w + x) * 4;
      if (Y < 0) {
        Y = 0;
      }
      r = (298 * Y + 409 * V + 128) >> 8;
      g = (298 * Y - 100 * U - 208 * V + 128) >> 8;
      b = (298 * Y + 516 * U + 128) >> 8;
      o[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
      o[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
      o[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
      o[3] = 255;
    }
  }
}
#endif
#ifndef CATS_THEORA_API_V1
#define CATS_THEORA_API_V1

/* ---- the little of Ogg that one logical stream needs ---- */
static inline uint32_t cats_theora__crc(const uint8_t *p, size_t n)
{
  uint32_t table[256], crc = 0;
  for (uint32_t i = 0; i < 256; i++) {
    uint32_t r = i << 24;
    for (int k = 0; k < 8; k++) r = r << 1 ^ (r >> 31 ? 0x04c11db7u : 0);
    table[i] = r;
  }
  for (size_t i = 0; i < n; i++) crc = crc << 8 ^ table[(crc >> 24 ^ p[i]) & 255];
  return crc;
}
typedef struct {
  uint8_t *p;
  size_t n, cap;
  uint32_t page;
} cats_theora__ogg;
/* One packet on pages of its own. flags: 2 = first page of the stream, 4 = last. */
static inline int cats_theora__ogg_put(cats_theora__ogg *o, const uint8_t *data, size_t n, int64_t granule, unsigned flags)
{
  size_t left = n;
  int more = 1, continued = 0;
  while (more) {
    size_t segs = left / 255 + 1, body = left;
    if (segs > 255) {
      segs = 255;
      body = 255 * 255;
    } else more = 0;
    size_t need = o->n + 27 + segs + body;
    if (need > o->cap) {
      size_t cap = o->cap ? o->cap : 65536;
      while (cap < need) cap *= 2;
      uint8_t *t = (uint8_t *)realloc(o->p, cap);
      if (!t) return CATS_ERR_NOMEM;
      o->p = t;
      o->cap = cap;
    }
    uint8_t *h = o->p + o->n;
    int64_t gp = more ? -1 : granule;
    memset(h, 0, 27);
    memcpy(h, "OggS", 4);
    h[5] = (uint8_t)((continued ? 1 : 0) | (flags & 2 && !continued ? 2 : 0) | (flags & 4 && !more ? 4 : 0));
    for (int k = 0; k < 8; k++) h[6 + k] = (uint8_t)((uint64_t)gp >> (8 * k));
    h[14] = 1; /* serial number */
    for (int k = 0; k < 4; k++) h[18 + k] = (uint8_t)(o->page >> (8 * k));
    h[26] = (uint8_t)segs;
    for (size_t k = 0; k < segs; k++) h[27 + k] = k + 1 == segs && !more ? (uint8_t)(body % 255) : 255;
    memcpy(h + 27 + segs, data + (n - left), body);
    uint32_t crc = cats_theora__crc(h, 27 + segs + body);
    for (int k = 0; k < 4; k++) h[22 + k] = (uint8_t)(crc >> (8 * k));
    o->n = need;
    o->page++;
    left -= body;
    continued = 1;
  }
  return CATS_OK;
}

/* First Theora stream of an Ogg file; audio and other streams are skipped. */
static inline int cats_theora_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_thdec_info info;
  cats_thdec_setup *setup = NULL;
  cats_thdec *dec = NULL;
  uint8_t *packet = NULL, *pic = NULL;
  size_t have = 0, cap = 0, headers = 0, room = 0, px = 0;
  uint32_t serial = 0;
  int found = 0, rc = CATS_OK;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (n < 27 || memcmp(src, "OggS", 4)) return CATS_ERR_FORMAT;
  cats_thdec_info_init(&info);
  for (size_t at = 0; !rc && n - at >= 27;) {
    const uint8_t *h = src + at;
    size_t segs = h[26], body = 0;
    if (memcmp(h, "OggS", 4)) { /* damaged: look for the next page */
      at++;
      continue;
    }
    if (n - at < 27 + segs) break;
    for (size_t k = 0; k < segs; k++) body += h[27 + k];
    if (n - at < 27 + segs + body) break;
    const uint8_t *p = h + 27 + segs;
    uint32_t id = (uint32_t)h[14] | (uint32_t)h[15] << 8 | (uint32_t)h[16] << 16 | (uint32_t)h[17] << 24;
    at += 27 + segs + body;
    if (!found) {
      if (!(h[5] & 2)) break; /* no more stream beginnings */
      if (body < 7 || memcmp(p, "\x80theora", 7)) continue;
      found = 1;
      serial = id;
    }
    if (id != serial) continue;
    if (!(h[5] & 1)) have = 0;
    for (size_t k = 0; k < segs && !rc; k++) {
      size_t len = h[27 + k];
      if (have + len > cap) {
        size_t grown = (have + len) * 2 + 4096;
        uint8_t *t = (uint8_t *)realloc(packet, grown);
        if (!t) {
          rc = CATS_ERR_NOMEM;
          break;
        }
        packet = t;
        cap = grown;
      }
      if (len) memcpy(packet + have, p, len);
      have += len;
      p += len;
      if (len == 255) continue;
      size_t size = have;
      have = 0;
      if (headers < 3) {
        if (cats_thdec_headerin(&info, NULL, &setup, packet, size) < 0) rc = CATS_ERR_DECODE;
        else if (++headers == 3) {
          px = (size_t)info.pic_width * info.pic_height;
          if (!px || !setup || !(dec = cats_thdec_new(&info, setup))) rc = CATS_ERR_DECODE;
          else if (!(pic = (uint8_t *)malloc(px * 3 + 16))) rc = CATS_ERR_NOMEM;
        }
        continue;
      }
      int64_t gp = 0;
      int r = cats_thdec_packetin(dec, packet, size, &gp, -1);
      if (r < 0) {
        if (out->frames) continue; /* keep the previous picture for a damaged one */
        rc = CATS_ERR_DECODE;
        break;
      }
      if (out->frames == room) {
        size_t grown = room ? room * 2 : 16;
        uint8_t *t = grown > ((size_t)1 << 32) / px / 4 ? NULL : (uint8_t *)realloc(out->rgba, grown * px * 4);
        if (!t) {
          rc = CATS_ERR_NOMEM;
          break;
        }
        out->rgba = t;
        room = grown;
      }
      uint8_t *planes[3], *q = pic;
      int widths[3], heights[3], strides[3];
      unsigned hs = info.pixel_fmt == 3 ? 1 : 2, vs = info.pixel_fmt == 0 ? 2 : 1;
      unsigned top = info.frame_height - info.pic_height - info.pic_y;
      cats_thdec_frame(dec, planes, widths, heights, strides);
      for (unsigned pl = 0; pl < 3; pl++) {
        unsigned sx = pl ? hs : 1, sy = pl ? vs : 1, w = (info.pic_width + sx - 1) / sx, rows = (info.pic_height + sy - 1) / sy;
        for (unsigned y = 0; y < rows; y++, q += w) {
          int row = (int)(top / sy + y);
          if (row >= heights[pl]) row = heights[pl] - 1;
          const uint8_t *line = planes[pl] + (ptrdiff_t)row * strides[pl] + info.pic_x / sx;
          size_t avail = (size_t)widths[pl] - info.pic_x / sx;
          memcpy(q, line, w < avail ? w : avail);
        }
      }
      cats__planar_to_rgba(pic, info.pic_width, info.pic_height, hs, vs, out->rgba + out->frames * px * 4);
      out->frames++;
    }
  }
  cats_thdec_free(dec);
  cats_thdec_setup_free(setup);
  free(packet);
  free(pic);
  if (!found) return CATS_ERR_FORMAT;
  if (!rc && !out->frames) rc = CATS_ERR_DECODE;
  if (rc) {
    free(out->rgba);
    memset(out, 0, sizeof *out);
    return rc;
  }
  uint8_t *fit = (uint8_t *)realloc(out->rgba, out->frames * px * 4);
  if (fit) out->rgba = fit;
  out->width = info.pic_width;
  out->height = info.pic_height;
  out->fps_num = info.fps_numerator && info.fps_denominator ? info.fps_numerator : 25;
  out->fps_den = info.fps_numerator && info.fps_denominator ? info.fps_denominator : 1;
  return CATS_OK;
}

/* Ogg Theora, 4:2:0 (BT.601), a key frame every 64 pictures or at a scene change. */
static inline int cats_theora_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  int q = opt && opt->quality > 0 ? opt->quality : 75, rc = CATS_OK;
  cats_thdec_info info;
  cats_theora__ogg ogg = {NULL, 0, 0, 0};
  if (!in || !in->rgba || !in->width || !in->height || !in->frames || !out || !out_n) return CATS_ERR_ARG;
  if (in->width > 16384 || in->height > 16384) return CATS_ERR_UNSUPPORTED;
  if (q > 100) q = 100;
  unsigned w = in->width, h = in->height, fw = (w + 15) & ~15u, fh = (h + 15) & ~15u;
  cats_thdec_info_init(&info);
  info.frame_width = fw;
  info.frame_height = fh;
  info.pic_width = w;
  info.pic_height = h;
  info.pic_y = fh - h; /* counted from the bottom: the picture starts at the top left corner */
  info.fps_numerator = in->fps_num && in->fps_den ? in->fps_num : 25;
  info.fps_denominator = in->fps_num && in->fps_den ? in->fps_den : 1;
  info.aspect_numerator = info.aspect_denominator = 1;
  info.quality = q * 63 / 100;
  cats_thenc *enc = cats_thenc_new(&info);
  size_t px = (size_t)w * h, fp = (size_t)fw * fh;
  uint8_t *rgba = (uint8_t *)malloc(fp * 4), *yuv = (uint8_t *)malloc(fp * 3 / 2);
  if (!enc || !rgba || !yuv) rc = CATS_ERR_NOMEM;
  for (int k = 0; k < 3 && !rc; k++) {
    uint8_t *p = NULL;
    size_t bytes = 0;
    rc = cats_thenc_header(enc, k, NULL, &p, &bytes) ? CATS_ERR_ENCODE : cats_theora__ogg_put(&ogg, p, bytes, 0, k ? 0 : 2);
    free(p);
  }
  for (size_t f = 0; f < in->frames && !rc; f++) {
    const uint8_t *src = in->rgba + f * px * 4, *planes[3] = {yuv, yuv + fp, yuv + fp + fp / 4};
    const int strides[3] = {(int)fw, (int)fw / 2, (int)fw / 2};
    uint8_t *p = NULL;
    size_t bytes = 0;
    int64_t granule = 0;
    for (unsigned y = 0; y < fh; y++) { /* repeat the last column and row up to whole macroblocks */
      uint8_t *line = rgba + (size_t)y * fw * 4;
      memcpy(line, src + (size_t)(y < h ? y : h - 1) * w * 4, (size_t)w * 4);
      for (unsigned x = w; x < fw; x++) memcpy(line + (size_t)x * 4, line + (size_t)(w - 1) * 4, 4);
    }
    cats__rgba_to_i420(rgba, fw, fh, yuv);
    rc = cats_thenc_frame(enc, planes, strides, &p, &bytes, &granule) ? CATS_ERR_ENCODE
         : cats_theora__ogg_put(&ogg, p, bytes, granule, f + 1 == in->frames ? 4 : 0);
    free(p);
  }
  if (enc) cats_thenc_free(enc);
  free(rgba);
  free(yuv);
  if (rc) {
    free(ogg.p);
    return rc;
  }
  *out = ogg.p;
  *out_n = ogg.n;
  return CATS_OK;
}
#endif /* CATS_THEORA_API_V1 */
#endif /* CATS_THEORA_H */
