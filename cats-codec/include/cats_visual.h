/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_visual.h - small libvisual-style audio visualisation framework:
 *   VisVideo  -> cats_visual_video   (32-bit 0x00RRGGBB framebuffer)
 *   VisAudio  -> cats_visual_audio   (last 512 samples + 256-bin log spectrum)
 *   VisActor  -> cats_visual_actor   (name + render callback, registry of built-ins)
 * Built-in actors: "oscilloscope", "spectrum", "lissajous", "waterfall".
 * cats_visual_render_y4m() turns any cats_audio into a YUV4MPEG2 4:4:4 stream, so a
 * visualiser clip can be encoded with the video codecs of cats-codec.
 *
 * Basic usage:
 *	cats_visual_video v; cats_visual_audio a; cats_visual_state st;
 *	cats_visual_video_init(&v, 640, 360); cats_visual_audio_init(&a);
 *	cats_visual_state_init(&st);
 *	cats_visual_audio_analyze(&a, samples, n, channels, sample_rate);   // float -1..1
 *	cats_visual_actor_find("spectrum")->render(&v, &a, &st);
 *	... v.pixels ...
 *	cats_visual_state_free(&st); cats_visual_video_free(&v);
 *
 *	// or in one go
 *	uint8_t *y4m; size_t n;
 *	cats_visual_render_y4m(&au, "oscilloscope", 640, 360, 30, &y4m, &n);   // cats_free(y4m)
 */
#ifndef CATS_VISUAL_H
#define CATS_VISUAL_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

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

#define CATS_VISUAL_SAMPLES 512
#define CATS_VISUAL_BINS 256

typedef struct {
  int width, height;
  uint32_t *pixels; /* 0x00RRGGBB, row 0 at the top */
} cats_visual_video;
typedef struct {
  float pcm[2][CATS_VISUAL_SAMPLES];
  float spectrum[2][CATS_VISUAL_BINS]; /* 0..1, log magnitude */
  unsigned sample_rate;
} cats_visual_audio;
typedef struct {
  uint32_t *history; /* waterfall scroll buffer owned by the caller via state_init */
  int hw, hh;
  unsigned long frame;
} cats_visual_state;
typedef struct cats_visual_actor {
  const char *name;
  void (*render)(cats_visual_video *v, const cats_visual_audio *a, cats_visual_state *s);
} cats_visual_actor;

static inline int cats_visual_video_init(cats_visual_video *v, int w, int h)
{
  if (!v || w <= 0 || h <= 0 || (size_t)w > 16384 || (size_t)h > 16384) return CATS_ERR_ARG;
  v->width = w;
  v->height = h;
  v->pixels = (uint32_t *)calloc((size_t)w * (size_t)h, sizeof(uint32_t));
  return v->pixels ? CATS_OK : CATS_ERR_NOMEM;
}
static inline void cats_visual_video_free(cats_visual_video *v)
{
  if (v) {
    free(v->pixels);
    v->pixels = NULL;
  }
}
static inline void cats_visual_audio_init(cats_visual_audio *a) { memset(a, 0, sizeof *a); }
static inline void cats_visual_state_init(cats_visual_state *s) { memset(s, 0, sizeof *s); }
static inline void cats_visual_state_free(cats_visual_state *s)
{
  if (s) free(s->history);
  if (s) memset(s, 0, sizeof *s);
}

/* In-place radix-2 complex FFT, n a power of two. */
static inline void cats_visual__fft(float *re, float *im, unsigned n)
{
  unsigned i, j = 0, k, step;
  for (i = 1; i < n; i++) {
    unsigned bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i];
      re[i] = re[j];
      re[j] = t;
      t = im[i];
      im[i] = im[j];
      im[j] = t;
    }
  }
  for (step = 2; step <= n; step <<= 1) {
    double ang = -6.283185307179586 / step;
    float wr = (float)cos(ang), wi = (float)sin(ang);
    for (i = 0; i < n; i += step) {
      float cr = 1, ci = 0;
      for (k = 0; k < step / 2; k++) {
        unsigned a = i + k, b = a + step / 2;
        float xr = re[b] * cr - im[b] * ci, xi = re[b] * ci + im[b] * cr, nr;
        re[b] = re[a] - xr;
        im[b] = im[a] - xi;
        re[a] += xr;
        im[a] += xi;
        nr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = nr;
      }
    }
  }
}
/* Feed interleaved float samples (-1..1). Keeps the newest 512 samples per channel and
 * recomputes the spectrum. Mono input is mirrored to both channels. */
static inline void cats_visual_audio_analyze(cats_visual_audio *a, const float *x, size_t frames, unsigned channels, unsigned rate)
{
  int c;
  unsigned i;
  a->sample_rate = rate;
  if (!channels) return;
  for (c = 0; c < 2; c++) {
    unsigned src = (unsigned)c < channels ? (unsigned)c : 0;
    for (i = 0; i < CATS_VISUAL_SAMPLES; i++) {
      long idx = (long)frames - CATS_VISUAL_SAMPLES + (long)i;
      a->pcm[c][i] = idx >= 0 ? x[(size_t)idx * channels + src] : 0.0f;
    }
    {
      float re[CATS_VISUAL_SAMPLES], im[CATS_VISUAL_SAMPLES];
      for (i = 0; i < CATS_VISUAL_SAMPLES; i++) {
        float w = 0.5f - 0.5f * (float)cos(6.283185307179586 * i / (CATS_VISUAL_SAMPLES - 1));
        re[i] = a->pcm[c][i] * w;
        im[i] = 0;
      }
      cats_visual__fft(re, im, CATS_VISUAL_SAMPLES);
      for (i = 0; i < CATS_VISUAL_BINS; i++) {
        float m = sqrtf(re[i] * re[i] + im[i] * im[i]) * (4.0f / CATS_VISUAL_SAMPLES);
        float db = 20.0f * log10f(m + 1e-6f);
        float v = (db + 70.0f) / 70.0f;
        a->spectrum[c][i] = v < 0 ? 0 : v > 1 ? 1 : v;
      }
    }
  }
}

static inline void cats_visual__put(cats_visual_video *v, int x, int y, uint32_t c)
{
  if (x >= 0 && y >= 0 && x < v->width && y < v->height) v->pixels[(size_t)y * v->width + x] = c;
}
static inline void cats_visual__line(cats_visual_video *v, int x0, int y0, int x1, int y1, uint32_t c)
{
  int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy, e2;
  /* clip wildly out-of-range endpoints so the loop stays short */
  if (x0 < -32768 || x0 > 32768 || y0 < -32768 || y0 > 32768 || x1 < -32768 || x1 > 32768 || y1 < -32768 || y1 > 32768) return;
  for (;;) {
    cats_visual__put(v, x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}
static inline uint32_t cats_visual__hsv(float h, float s, float val)
{
  float r, g, b, f;
  int i;
  h = h - floorf(h);
  i = (int)(h * 6);
  f = h * 6 - (float)i;
  {
    float p = val * (1 - s), q = val * (1 - f * s), t = val * (1 - (1 - f) * s);
    switch (i % 6) {
    case 0: r = val; g = t; b = p; break;
    case 1: r = q; g = val; b = p; break;
    case 2: r = p; g = val; b = t; break;
    case 3: r = p; g = q; b = val; break;
    case 4: r = t; g = p; b = val; break;
    default: r = val; g = p; b = q; break;
    }
  }
  return ((uint32_t)(r * 255) << 16) | ((uint32_t)(g * 255) << 8) | (uint32_t)(b * 255);
}
static inline void cats_visual__clear(cats_visual_video *v, uint32_t c)
{
  size_t i, n = (size_t)v->width * v->height;
  for (i = 0; i < n; i++) v->pixels[i] = c;
}
static inline void cats_visual_oscilloscope(cats_visual_video *v, const cats_visual_audio *a, cats_visual_state *s)
{
  int c, x, px = 0, py = 0;
  (void)s;
  cats_visual__clear(v, 0x000810);
  cats_visual__line(v, 0, v->height / 2, v->width - 1, v->height / 2, 0x103040);
  for (c = 0; c < 2; c++) {
    uint32_t col = c ? 0xff8040 : 0x40ff90;
    for (x = 0; x < v->width; x++) {
      int i = (int)((long)x * CATS_VISUAL_SAMPLES / v->width), y = (int)((0.5f - 0.45f * a->pcm[c][i]) * (float)(v->height - 1));
      if (x) cats_visual__line(v, px, py, x, y, col);
      px = x;
      py = y;
    }
  }
}
static inline void cats_visual_spectrum(cats_visual_video *v, const cats_visual_audio *a, cats_visual_state *s)
{
  int bars = 64, b, c, i;
  (void)s;
  cats_visual__clear(v, 0x050508);
  for (b = 0; b < bars; b++) {
    float m = 0;
    int lo = (int)(pow((double)b / bars, 2.0) * CATS_VISUAL_BINS), hi = (int)(pow((double)(b + 1) / bars, 2.0) * CATS_VISUAL_BINS);
    if (hi <= lo) hi = lo + 1;
    for (c = 0; c < 2; c++)
      for (i = lo; i < hi && i < CATS_VISUAL_BINS; i++)
        if (a->spectrum[c][i] > m) m = a->spectrum[c][i];
    {
      int x0 = b * v->width / bars, x1 = (b + 1) * v->width / bars - 1, h = (int)(m * (float)(v->height - 2)), x, y;
      uint32_t col = cats_visual__hsv(0.65f - 0.65f * m, 0.85f, 1.0f);
      for (x = x0; x < x1; x++)
        for (y = 0; y < h; y++) cats_visual__put(v, x, v->height - 1 - y, col);
    }
  }
}
static inline void cats_visual_lissajous(cats_visual_video *v, const cats_visual_audio *a, cats_visual_state *s)
{
  int i, px = 0, py = 0, cx = v->width / 2, cy = v->height / 2, r = (v->width < v->height ? v->width : v->height) * 45 / 100;
  (void)s;
  cats_visual__clear(v, 0x000000);
  for (i = 0; i < CATS_VISUAL_SAMPLES; i++) {
    int x = cx + (int)(a->pcm[0][i] * (float)r), y = cy - (int)(a->pcm[1][i] * (float)r);
    if (i) cats_visual__line(v, px, py, x, y, cats_visual__hsv((float)i / CATS_VISUAL_SAMPLES, 0.7f, 1.0f));
    px = x;
    py = y;
  }
}
static inline void cats_visual_waterfall(cats_visual_video *v, const cats_visual_audio *a, cats_visual_state *s)
{
  int x, y;
  if (!s->history || s->hw != v->width || s->hh != v->height) {
    free(s->history);
    s->history = (uint32_t *)calloc((size_t)v->width * v->height, sizeof(uint32_t));
    s->hw = v->width;
    s->hh = v->height;
    if (!s->history) return;
  }
  memmove(s->history + v->width, s->history, (size_t)v->width * (size_t)(v->height - 1) * sizeof(uint32_t));
  for (x = 0; x < v->width; x++) {
    float m = (a->spectrum[0][x * CATS_VISUAL_BINS / v->width] + a->spectrum[1][x * CATS_VISUAL_BINS / v->width]) * 0.5f;
    s->history[x] = cats_visual__hsv(0.7f - 0.7f * m, 1.0f, m);
  }
  for (y = 0; y < v->height; y++) memcpy(v->pixels + (size_t)y * v->width, s->history + (size_t)y * v->width, (size_t)v->width * sizeof(uint32_t));
}

static const cats_visual_actor cats_visual_actors[4] = {
  {"oscilloscope", cats_visual_oscilloscope}, {"spectrum", cats_visual_spectrum}, {"lissajous", cats_visual_lissajous}, {"waterfall", cats_visual_waterfall}};
static inline const cats_visual_actor *cats_visual_actor_find(const char *name)
{
  unsigned i;
  if (!name) return NULL;
  for (i = 0; i < 4; i++)
    if (!strcmp(name, cats_visual_actors[i].name)) return &cats_visual_actors[i];
  return NULL;
}
static inline const char *cats_visual_actor_name(unsigned i) { return i < 4 ? cats_visual_actors[i].name : NULL; }

/* Render a whole cats_audio into a YUV4MPEG2 (4:4:4, full-range BT.601) stream. */
static inline int cats_visual_render_y4m(const cats_audio *au, const char *actor, int w, int h, int fps, uint8_t **out, size_t *out_n)
{
  const cats_visual_actor *act = cats_visual_actor_find(actor ? actor : "spectrum");
  cats_visual_video v;
  cats_visual_audio a;
  cats_visual_state st;
  float *buf;
  size_t nframes, f, plane, cap, pos, hdr;
  uint8_t *o;
  char head[96];
  int rc;
  if (!au || !au->pcm || !out || !out_n || !act || fps <= 0 || !au->channels || !au->sample_rate || au->frames == 0 || au->bits < 1 || au->bits > 32) return CATS_ERR_ARG;
  if ((rc = cats_visual_video_init(&v, w, h)) != CATS_OK) return rc;
  cats_visual_audio_init(&a);
  cats_visual_state_init(&st);
  nframes = (size_t)((double)au->frames * fps / au->sample_rate);
  if (!nframes) nframes = 1;
  plane = (size_t)w * h;
  hdr = (size_t)snprintf(head, sizeof head, "YUV4MPEG2 W%d H%d F%d:1 Ip A1:1 C444\n", w, h, fps);
  if (nframes > (SIZE_MAX - hdr) / (6 + 3 * plane)) {
    cats_visual_video_free(&v);
    return CATS_ERR_ARG;
  }
  cap = hdr + nframes * (6 + 3 * plane);
  o = (uint8_t *)malloc(cap);
  buf = (float *)malloc(CATS_VISUAL_SAMPLES * au->channels * sizeof(float));
  if (!o || !buf) {
    free(o);
    free(buf);
    cats_visual_video_free(&v);
    return CATS_ERR_NOMEM;
  }
  memcpy(o, head, hdr);
  pos = hdr;
  {
    double scale = 1.0 / (au->bits >= 32 ? 2147483648.0 : (double)(1u << (au->bits - 1)));
    for (f = 0; f < nframes; f++) {
      size_t end = (size_t)((double)(f + 1) * au->sample_rate / fps), n, i, k;
      uint8_t *Y, *U, *V;
      if (end > au->frames) end = au->frames;
      n = end < CATS_VISUAL_SAMPLES ? end : CATS_VISUAL_SAMPLES;
      for (i = 0; i < n; i++)
        for (k = 0; k < au->channels; k++) buf[i * au->channels + k] = (float)(au->pcm[(end - n + i) * au->channels + k] * scale);
      cats_visual_audio_analyze(&a, buf, n, au->channels, au->sample_rate);
      act->render(&v, &a, &st);
      memcpy(o + pos, "FRAME\n", 6);
      pos += 6;
      Y = o + pos;
      U = Y + plane;
      V = U + plane;
      for (i = 0; i < plane; i++) {
        uint32_t p = v.pixels[i];
        int r = (int)(p >> 16 & 255), g = (int)(p >> 8 & 255), b = (int)(p & 255);
        int y = (int)(0.299 * r + 0.587 * g + 0.114 * b + 0.5), u = (int)(128 - 0.168736 * r - 0.331264 * g + 0.5 * b + 0.5), vv = (int)(128 + 0.5 * r - 0.418688 * g - 0.081312 * b + 0.5);
        Y[i] = (uint8_t)(y < 0 ? 0 : y > 255 ? 255 : y);
        U[i] = (uint8_t)(u < 0 ? 0 : u > 255 ? 255 : u);
        V[i] = (uint8_t)(vv < 0 ? 0 : vv > 255 ? 255 : vv);
      }
      pos += 3 * plane;
    }
  }
  free(buf);
  cats_visual_state_free(&st);
  cats_visual_video_free(&v);
  *out = o;
  *out_n = pos;
  return CATS_OK;
}
#endif /* CATS_VISUAL_H */
