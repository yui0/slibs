/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_bwe.h - bandwidth extension: pseudo high frequencies for a band limited (lossy) source.
 *
 * The cutoff is found from a running average of the spectrum (the highest bin still within 50 dB of the
 * 1-4 kHz level).  When it lies between 3 and 15.5 kHz, the band just under it (up to 2 kHz wide) is copied
 * above it with a falling level (-6 dB at the cutoff, then 8 dB per kHz, up to 20 kHz), frame by frame
 * (sine window, 2048 samples, hop 1024: a smooth overlap-add).  The original signal is passed on exactly;
 * only the synthetic high band is added to it.  A source without a cutoff in that range gets nothing, and
 * so does silence.
 *
 * Streaming (interleaved double, +-1.0, any channel count up to CATS_BWE_MAXCH):
 *
 *   cats_bwe *b = cats_bwe_new(sample_rate, channels);          // NULL on bad arguments / no memory
 *   cats_bwe_push(b, in, frames);                                // feed decoded frames, any amount
 *   while (cats_bwe_ready(b) >= n) cats_bwe_pull(b, out, n);     // n processed frames, in the same order
 *   cats_bwe_flush(b);                                           // end of stream: the rest becomes ready
 *   cats_bwe_reset(b);                                           // after a seek: drop the signal, keep the
 *                                                                // cutoff statistics (feed ~2048 frames of
 *                                                                // lead-in before the wanted position)
 *   cats_bwe_free(b);
 *
 * Output lags the input by up to CATS_BWE_N frames (what cats_bwe_ready() has not yet released).  One shot:
 *
 *   cats_bwe_process(sample_rate, channels, in, frames, out);    // out[frames * channels], in != out
 *
 * For a source with the stereo image of its own, each channel is treated on its own.
 */
#ifndef CATS_BWE_H
#define CATS_BWE_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CATS_BWE_N 2048
#define CATS_BWE_HOP (CATS_BWE_N / 2)
#define CATS_BWE_MAXCH 16
#define CATS_BWE_DB_PER_KHZ 8.0

typedef struct cats_bwe {
  unsigned rate, channels;
  double *x, *acc;              /* signal and the synthetic band, frame 0 = absolute index `base` */
  size_t cap, cnt;              /* capacity / held frames */
  uint64_t base, nextf;         /* absolute index of x[0]; start of the next frame to analyse */
  double P[CATS_BWE_MAXCH][CATS_BWE_N / 2 + 1];   /* running power spectrum */
  unsigned pn[CATS_BWE_MAXCH];
  double win[CATS_BWE_N], cs[CATS_BWE_N / 2], sn[CATS_BWE_N / 2], re[CATS_BWE_N], im[CATS_BWE_N];
  int flushed;
} cats_bwe;

static inline void cats_bwe__fft(cats_bwe *b, int inv)
{
  const int n = CATS_BWE_N;
  double *re = b->re, *im = b->im;
  int i, j, m, len;
  for (i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (len = 2; len <= n; len <<= 1) {
    int half = len >> 1, step = n / len;
    for (i = 0; i < n; i += len)
      for (m = 0; m < half; m++) {
        double wr = b->cs[m * step], wi = inv ? b->sn[m * step] : -b->sn[m * step];
        double ur = re[i + m], ui = im[i + m];
        double vr = re[i + m + half] * wr - im[i + m + half] * wi;
        double vi = re[i + m + half] * wi + im[i + m + half] * wr;
        re[i + m] = ur + vr; im[i + m] = ui + vi;
        re[i + m + half] = ur - vr; im[i + m + half] = ui - vi;
      }
  }
}

static inline cats_bwe *cats_bwe_new(unsigned sample_rate, unsigned channels)
{
  if (!sample_rate || !channels || channels > CATS_BWE_MAXCH) return NULL;
  cats_bwe *b = (cats_bwe *)calloc(1, sizeof *b);
  if (!b) return NULL;
  b->rate = sample_rate;
  b->channels = channels;
  for (int i = 0; i < CATS_BWE_N; i++) b->win[i] = sin(3.14159265358979323846 * (i + 0.5) / CATS_BWE_N);
  for (int i = 0; i < CATS_BWE_N / 2; i++) {
    b->cs[i] = cos(2.0 * 3.14159265358979323846 * i / CATS_BWE_N);
    b->sn[i] = sin(2.0 * 3.14159265358979323846 * i / CATS_BWE_N);
  }
  return b;
}

static inline void cats_bwe_free(cats_bwe *b)
{
  if (!b) return;
  free(b->x);
  free(b->acc);
  free(b);
}

/* the signal is dropped; the cutoff statistics stay.  The next push starts at absolute index `at` (0 for a new stream). */
static inline void cats_bwe_reset_at(cats_bwe *b, uint64_t at)
{
  b->cnt = 0;
  b->base = at;
  b->nextf = at;
  b->flushed = 0;
}
static inline void cats_bwe_reset(cats_bwe *b) { cats_bwe_reset_at(b, 0); }

/* a new track: also forget the cutoff statistics */
static inline void cats_bwe_restart(cats_bwe *b)
{
  memset(b->P, 0, sizeof b->P);
  memset(b->pn, 0, sizeof b->pn);
  cats_bwe_reset(b);
}

/* one frame of one channel: x / acc point at the frame start (interleaved) */
static inline void cats_bwe__frame(cats_bwe *b, const double *x, double *acc, unsigned c)
{
  const int N = CATS_BWE_N, K = N / 2;
  const unsigned ch = b->channels;
  double *re = b->re, *im = b->im, *P = b->P[c];
  const double hz = (double)b->rate / N;
  int i, k, kc, kmax, lo = (int)(1000.0 / hz) + 1, hi = (int)(4000.0 / hz);
  double a, ref = 0;
  for (i = 0; i < N; i++) { re[i] = x[(size_t)i * ch + c] * b->win[i]; im[i] = 0; }
  cats_bwe__fft(b, 0);
  a = 1.0 / (b->pn[c] + 1.0);
  if (a < 1.0 / 48.0) a = 1.0 / 48.0;   /* about one second of memory */
  if (b->pn[c] < 1000000) b->pn[c]++;
  for (k = 0; k <= K; k++) P[k] += a * (re[k] * re[k] + im[k] * im[k] - P[k]);
  if (hi <= lo) return;
  for (k = lo; k <= hi; k++) ref += P[k];
  ref /= (hi - lo + 1);
  kmax = (int)(20000.0 / hz);
  if (kmax > K - 2) kmax = K - 2;
  if (ref < 1e-9 * N * N || kmax < 8) return;   /* silence */
  for (kc = kmax; kc > hi; kc--) if (P[kc] + P[kc + 1] + P[kc + 2] + P[kc + 3] > 4.0e-5 * ref) break;
  if (kc * hz < 3000.0 || kc * hz > 15500.0 || kc >= kmax - 8) return;   /* no cutoff in the range */
  {
    const int W = (int)(2000.0 / hz) < kc / 2 ? (int)(2000.0 / hz) : kc / 2, k0 = kc + 4;
    double sr[CATS_BWE_N / 2 + 1], si[CATS_BWE_N / 2 + 1];
    if (W < 1) return;
    for (k = k0; k <= kmax; k++) {
      int s = kc - W + (k - k0) % W;
      double g = 0.5 * pow(10.0, -(k - kc) * hz * CATS_BWE_DB_PER_KHZ / 20000.0);
      sr[k] = re[s] * g; si[k] = im[s] * g;
    }
    for (k = 0; k < N; k++) re[k] = im[k] = 0;
    for (k = k0; k <= kmax; k++) { re[k] = sr[k]; im[k] = si[k]; re[N - k] = sr[k]; im[N - k] = -si[k]; }
    cats_bwe__fft(b, 1);
    for (i = 0; i < N; i++) acc[(size_t)i * ch + c] += re[i] / N * b->win[i];
  }
}

static inline void cats_bwe__run(cats_bwe *b)
{
  while (b->nextf + CATS_BWE_N <= b->base + b->cnt) {
    size_t o = (size_t)(b->nextf - b->base) * b->channels;
    for (unsigned c = 0; c < b->channels; c++) cats_bwe__frame(b, b->x + o, b->acc + o, c);
    b->nextf += CATS_BWE_HOP;
  }
}

/* frames that are final: every frame touching them has been analysed (all held frames after a flush) */
static inline size_t cats_bwe_ready(const cats_bwe *b)
{
  return b->flushed ? b->cnt : (size_t)(b->nextf - b->base);
}

/* 0 on success, -1 out of memory */
static inline int cats_bwe_push(cats_bwe *b, const double *in, size_t frames)
{
  size_t want = (b->cnt + frames) * b->channels;
  if (want > b->cap) {
    size_t nc = want * 2;
    double *t = (double *)realloc(b->x, nc * sizeof(double));
    if (!t) return -1;
    b->x = t;
    double *u = (double *)realloc(b->acc, nc * sizeof(double));
    if (!u) return -1;
    b->acc = u;
    b->cap = nc;
  }
  memcpy(b->x + b->cnt * b->channels, in, frames * b->channels * sizeof(double));
  memset(b->acc + b->cnt * b->channels, 0, frames * b->channels * sizeof(double));
  b->cnt += frames;
  b->flushed = 0;
  cats_bwe__run(b);
  return 0;
}

/* end of the stream: the signal is padded with silence so the last frames get analysed too; nothing is added
 * beyond the real end */
static inline int cats_bwe_flush(cats_bwe *b)
{
  size_t real = b->cnt, pad = CATS_BWE_N;
  size_t want = (b->cnt + pad) * b->channels;
  if (want > b->cap) {
    double *t = (double *)realloc(b->x, want * 2 * sizeof(double));
    if (!t) return -1;
    b->x = t;
    double *u = (double *)realloc(b->acc, want * 2 * sizeof(double));
    if (!u) return -1;
    b->acc = u;
    b->cap = want * 2;
  }
  memset(b->x + real * b->channels, 0, pad * b->channels * sizeof(double));
  memset(b->acc + real * b->channels, 0, pad * b->channels * sizeof(double));
  b->cnt += pad;
  cats_bwe__run(b);
  b->cnt = real;
  b->flushed = 1;
  return 0;
}

/* takes the first n ready frames (n <= cats_bwe_ready) */
static inline void cats_bwe_pull(cats_bwe *b, double *out, size_t n)
{
  const size_t ch = b->channels;
  for (size_t i = 0; i < n * ch; i++) out[i] = b->x[i] + b->acc[i];
  memmove(b->x, b->x + n * ch, (b->cnt - n) * ch * sizeof(double));
  memmove(b->acc, b->acc + n * ch, (b->cnt - n) * ch * sizeof(double));
  b->cnt -= n;
  b->base += n;
  if (b->nextf < b->base) b->nextf = b->base;
}

/* the whole signal at once; out is frames * channels, a different buffer.  0 on success. */
static inline int cats_bwe_process(unsigned sample_rate, unsigned channels, const double *in, size_t frames, double *out)
{
  cats_bwe *b = cats_bwe_new(sample_rate, channels);
  if (!b) return -1;
  int rc = cats_bwe_push(b, in, frames) || cats_bwe_flush(b);
  if (!rc) cats_bwe_pull(b, out, frames);
  cats_bwe_free(b);
  return rc;
}

#ifdef __cplusplus
}
#endif
#endif /* CATS_BWE_H */
