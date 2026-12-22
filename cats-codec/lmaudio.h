/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * lmaudio: PCM output stage of lmplayer.
 *   lmo_open()    opens an ALSA PCM at the source rate, without ALSA's resampler, in the widest format it takes
 *   lmr_render()  source -> device samples
 *
 * Integer sources at their own rate and full volume are copied: the device gets the bits of the file, left-justified.
 * Everything else goes through doubles: a Kaiser-windowed sinc resampler (stop band about -120 dB), volume, and TPDF
 * dither when the result has to be rounded to 24 bits or fewer. Digital silence stays digital silence.
 */
#ifndef LMAUDIO_H
#define LMAUDIO_H

#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- render */

typedef enum { LMR_PCM, LMR_RING_I32, LMR_RING_F32 } LMSrcKind;

/* A window on the source. Frames outside [lo, hi) read as silence. */
typedef struct {
  const void *data;
  LMSrcKind kind;                  /* LMR_PCM: right-justified int32, whole file; rings: left-justified int32 / float32 */
  size_t ring;                     /* ring length in frames */
  uint64_t lo, hi;                 /* frames available */
  uint64_t total;                  /* length of the stream */
  int ended;                       /* the decoder delivers nothing after hi */
  unsigned ch, bits;               /* significant bits of an integer source */
  unsigned rate;
} LMSrc;

typedef struct {
  unsigned rate, ch;               /* ch: device channels (2 for a mono source on a stereo-only device) */
  unsigned width, valid;           /* bytes per sample; significant bits, left-justified in the container */
} LMFmt;

typedef struct {
  /* polyphase table for in_rate -> out_rate */
  double *h;
  unsigned in, out, phases, taps;
  int exact;                       /* every output instant falls on a table phase */
  double *win;
  size_t win_cap;
  uint32_t seed;
} LMRender;

static void lmr_free(LMRender *r)
{
  free(r->h);
  free(r->win);
  memset(r, 0, sizeof *r);
}

static double lmr__bessel(double x)
{
  double s = 1, t = 1;
  for (int k = 1; k < 64; k++) {
    t *= x / (2 * k) * (x / (2 * k));
    s += t;
    if (t < s * 1e-17) break;
  }
  return s;
}

static int lmr__table(LMRender *r, unsigned in, unsigned out)
{
  if (r->h && r->in == in && r->out == out) return 0;
  unsigned a = in, b = out;
  while (b) { unsigned t = a % b; a = b; b = t; }
  unsigned phases = out / a, taps = 192;
  int exact = phases <= 1024;
  if (!exact) phases = 1024;
  double ratio = in > out ? (double)out / in : 1.0;   /* going down: band limit to the new rate, longer filter */
  taps = (unsigned)ceil(taps / ratio / 2) * 2;
  if (taps > 4096) taps = 4096;
  double *h = (double *)malloc((size_t)(phases + 1) * taps * sizeof *h);
  if (!h) return -1;
  const double beta = 12.3, half = taps / 2.0, i0 = lmr__bessel(beta);
  const double cut = ratio * (1.0 - 2 * 0.0203);      /* the stop band starts at the lower Nyquist frequency */
  for (unsigned p = 0; p <= phases; p++) {
    double *c = h + (size_t)p * taps, sum = 0;
    for (unsigned k = 0; k < taps; k++) {
      double t = (double)k - (half - 1) - (double)p / phases, u = t / half, x = M_PI * cut * t;
      c[k] = fabs(u) >= 1 ? 0 : (fabs(x) < 1e-12 ? 1 : sin(x) / x) * lmr__bessel(beta * sqrt(1 - u * u)) / i0;
      sum += c[k];
    }
    for (unsigned k = 0; k < taps; k++) c[k] /= sum;
  }
  free(r->h);
  r->h = h; r->in = in; r->out = out; r->phases = phases; r->taps = taps; r->exact = exact;
  return 0;
}

/* Source frames kept behind the play position for the resampler. */
static unsigned lmr_history(unsigned in, unsigned out)
{
  return !out || in == out ? 0 : (unsigned)(96.0 * (in > out ? (double)in / out : 1.0)) + 2;
}

static inline int32_t lmr__i32(const LMSrc *s, uint64_t frame, unsigned c)
{
  if (s->kind == LMR_PCM) return (int32_t)((uint32_t)((const int32_t *)s->data)[(size_t)frame * s->ch + c] << (32 - s->bits));
  return ((const int32_t *)s->data)[(size_t)(frame % s->ring) * s->ch + c];
}

static inline double lmr__f64(const LMSrc *s, uint64_t frame, unsigned c)
{
  if (s->kind == LMR_RING_F32) return ((const float *)s->data)[(size_t)(frame % s->ring) * s->ch + c];
  return lmr__i32(s, frame, c) / 2147483648.0;
}

/* v: left-justified */
static inline uint8_t *lmr__put(uint8_t *p, const LMFmt *f, int32_t v)
{
  if (f->width == 2) { int16_t x = (int16_t)(v >> 16); memcpy(p, &x, 2); }
  else if (f->width == 3) { uint32_t u = (uint32_t)v; p[0] = (uint8_t)(u >> 8); p[1] = (uint8_t)(u >> 16); p[2] = (uint8_t)(u >> 24); }
  else memcpy(p, &v, 4);
  return p + f->width;
}

/* 24-bit words (DoP) of ch channels -> device samples; a mono source goes to both sides of a stereo device. */
static void lmr_words24(const int32_t *in, size_t frames, unsigned ch, const LMFmt *f, void *out)
{
  uint8_t *p = (uint8_t *)out;
  for (size_t i = 0; i < frames; i++)
    for (unsigned c = 0; c < f->ch; c++) p = lmr__put(p, f, (int32_t)((uint32_t)in[i * ch + (c < ch ? c : 0)] << 8));
}

/* Nothing between the file and the device alters a bit. */
static int lmr_exact(const LMSrc *s, const LMFmt *f, double gain)
{
  return s->kind != LMR_RING_F32 && s->bits && s->bits <= f->valid && s->rate == f->rate && gain == 1.0;
}

static double lmr__noise(LMRender *r)          /* triangular, +-1 LSB */
{
  uint32_t v[2];
  uint32_t x = r->seed ? r->seed : 0x9e3779b9u;
  for (int i = 0; i < 2; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; v[i] = x; }
  r->seed = x;
  return ((double)v[0] - (double)v[1]) / 4294967296.0;
}

/* Render up to n frames from *pos (in source frames) and advance it.
 * Returns the frames written: 0 when the decoder has to catch up, at the end, or out of memory. */
static size_t lmr_render(LMRender *r, const LMSrc *s, const LMFmt *f, double gain, double *pos, void *out, size_t n)
{
  uint8_t *p = (uint8_t *)out;
  uint64_t base = (uint64_t)*pos;
  if (base >= s->total || !f->rate || !s->rate) return 0;
  uint64_t have = s->ended || s->hi > s->total ? s->total : s->hi;
  if (s->rate == f->rate) {                                  /* one to one */
    if (base >= have) return 0;
    if (n > have - base) n = (size_t)(have - base);
  }
  if (lmr_exact(s, f, gain)) {
    for (size_t i = 0; i < n; i++)
      for (unsigned c = 0; c < f->ch; c++) {
        uint64_t at = base + i;
        p = lmr__put(p, f, at >= s->lo && at < s->hi ? lmr__i32(s, at, c < s->ch ? c : 0) : 0);
      }
    *pos = (double)(base + n);
    return n;
  }
  const int same = s->rate == f->rate;
  const double ratio = (double)s->rate / f->rate;
  unsigned taps = 1, back = 0;
  if (!same) {
    if (lmr__table(r, s->rate, f->rate)) return 0;
    taps = r->taps;
    back = taps / 2 - 1;
    /* frames whose whole window has been decoded; past the end of the stream it is padded with silence */
    double limit = s->ended || s->hi >= s->total ? (double)s->total : (double)have - taps / 2 - 1;
    if (*pos >= limit) return 0;
    double m = ceil((limit - *pos) / ratio);
    if (m < (double)n) n = (size_t)m;
  }
  size_t span = same ? n : (size_t)((double)n * ratio) + taps + 3;
  if (span * s->ch > r->win_cap) {
    double *w = (double *)realloc(r->win, span * s->ch * sizeof *w);
    if (!w) return 0;
    r->win = w; r->win_cap = span * s->ch;
  }
  /* planar window starting `back` frames before the position */
  for (unsigned c = 0; c < s->ch; c++)
    for (size_t i = 0; i < span; i++) {
      uint64_t at = base + i;
      r->win[c * span + i] = at >= s->lo + back && at < s->hi + back ? lmr__f64(s, at - back, c) : 0;
    }
  const double full = ldexp(1.0, (int)f->valid - 1);
  for (size_t i = 0; i < n; i++) {
    size_t i0 = i;
    const double *h = NULL, *h1 = NULL;
    double mix = 0;
    if (!same) {
      double sp = *pos + (double)i * ratio - (double)base, ph;
      i0 = (size_t)sp;
      ph = (sp - (double)i0) * r->phases;
      unsigned k = (unsigned)(r->exact ? ph + 0.5 : ph);
      h = r->h + (size_t)k * taps;
      if (!r->exact) { mix = ph - k; h1 = h + (k < r->phases ? taps : 0); }
    }
    for (unsigned c = 0; c < f->ch; c++) {
      const double *w = r->win + (c < s->ch ? c : 0) * span + i0;
      double v = 0;
      if (same) v = *w;
      else if (h1) for (unsigned k = 0; k < taps; k++) v += w[k] * (h[k] + (h1[k] - h[k]) * mix);
      else for (unsigned k = 0; k < taps; k++) v += w[k] * h[k];
      v *= gain * full;
      if (v != 0 && f->valid <= 24) v += lmr__noise(r);
      v = floor(v + 0.5);
      v = v >= full ? full - 1 : v < -full ? -full : v == v ? v : 0;
      p = lmr__put(p, f, (int32_t)((uint32_t)(int32_t)v << (32 - f->valid)));
    }
  }
  *pos += (double)n * ratio;
  return n;
}

/* ---------------------------------------------------------------- ALSA */

#ifndef LMAUDIO_NO_ALSA
#include <alsa/asoundlib.h>

typedef struct {
  snd_pcm_t *pcm;
  LMFmt fmt;
  snd_pcm_format_t format;
  int direct;                      /* a hardware PCM: no plug, mixer or sound server in between */
} LMOut;

static void lmo_close(LMOut *o)
{
  if (!o->pcm) return;
  snd_pcm_drain(o->pcm);
  snd_pcm_close(o->pcm);
  o->pcm = NULL;
}

/* 0 on success. The rate may differ from the request; lmr_render() then resamples. */
static int lmo_open(LMOut *o, const char *dev, unsigned rate, unsigned ch)
{
  static const struct { snd_pcm_format_t f; unsigned width, bits; } fm[] = {
    {SND_PCM_FORMAT_S32, 4, 32}, {SND_PCM_FORMAT_S24_3LE, 3, 24}, {SND_PCM_FORMAT_S16, 2, 16}};
  snd_pcm_hw_params_t *hw;
  int rc;
  unsigned k, near = rate, dch = ch;
  memset(o, 0, sizeof *o);
  if ((rc = snd_pcm_open(&o->pcm, dev, SND_PCM_STREAM_PLAYBACK, 0)) < 0) {
    o->pcm = NULL;
    if (rc != -EBUSY) fprintf(stderr, "lmplayer: cannot open '%s' (%s)\n", dev, snd_strerror(rc));
    return -1;
  }
  snd_pcm_hw_params_alloca(&hw);
  if ((rc = snd_pcm_hw_params_any(o->pcm, hw)) < 0) goto fail;
  snd_pcm_hw_params_set_rate_resample(o->pcm, hw, 0);        /* the sinc resampler here replaces ALSA's linear one */
  if ((rc = snd_pcm_hw_params_set_access(o->pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0) goto fail;
  for (k = 0; k < sizeof fm / sizeof *fm; k++)
    if (snd_pcm_hw_params_set_format(o->pcm, hw, fm[k].f) >= 0) break;
  if (k == sizeof fm / sizeof *fm) { rc = -EINVAL; goto fail; }
  rc = snd_pcm_hw_params_set_channels(o->pcm, hw, ch);
  if (rc < 0 && ch == 1) rc = snd_pcm_hw_params_set_channels(o->pcm, hw, dch = 2);
  if (rc < 0) goto fail;
  if ((rc = snd_pcm_hw_params_set_rate_near(o->pcm, hw, &near, NULL)) < 0) goto fail;
  snd_pcm_uframes_t period = near / 50, buffer = near / 5;   /* 20 ms, 200 ms */
  snd_pcm_hw_params_set_period_size_near(o->pcm, hw, &period, NULL);
  snd_pcm_hw_params_set_buffer_size_near(o->pcm, hw, &buffer);
  if ((rc = snd_pcm_hw_params(o->pcm, hw)) < 0) goto fail;
  int sb = snd_pcm_hw_params_get_sbits(hw);                  /* e.g. a 24-bit converter behind an S32 interface */
  o->format = fm[k].f;
  o->fmt.width = fm[k].width;
  o->fmt.valid = sb >= 16 && (unsigned)sb < fm[k].bits ? (unsigned)sb : fm[k].bits;
  o->fmt.rate = near;
  o->fmt.ch = dch;
  o->direct = snd_pcm_type(o->pcm) == SND_PCM_TYPE_HW;
  return 0;
fail:
  fprintf(stderr, "lmplayer: cannot configure '%s' (%s)\n", dev, snd_strerror(rc));
  snd_pcm_close(o->pcm);
  o->pcm = NULL;
  return -1;
}

/* Blocking write; an underrun is recovered without losing samples. */
static int lmo_write(LMOut *o, const void *data, size_t frames)
{
  const char *p = (const char *)data;
  while (frames) {
    snd_pcm_sframes_t k = snd_pcm_writei(o->pcm, p, frames);
    if (k < 0) {
      if (snd_pcm_recover(o->pcm, (int)k, 1) < 0) return -1;
      continue;
    }
    p += (size_t)k * o->fmt.ch * o->fmt.width;
    frames -= (size_t)k;
  }
  return 0;
}
#endif /* LMAUDIO_NO_ALSA */

#endif /* LMAUDIO_H */
