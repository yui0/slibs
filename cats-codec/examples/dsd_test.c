/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_dsd.h round-trip test: PCM -> DSF/DFF -> PCM, checks alignment, level and SNR.
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <time.h>
#include "cats_dsd.h"

static double now(void)
{
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec * 1e-9;
}

/* least-squares fit of a*sin+b*cos at f, returns residual rms relative to signal rms */
static double fit(const cats_audio *a, unsigned ch, const double *freqs, int nf, size_t from, size_t to, double *amp0)
{
  double sig = 0, res = 0;
  size_t i;
  int k;
  double A[8][8], y[8], coef[8];
  int n = nf * 2;
  memset(A, 0, sizeof A);
  memset(y, 0, sizeof y);
  for (i = from; i < to; i++) {
    double b[8], v = a->pcm[i * a->channels + ch] / 8388608.0;
    int r, c;
    for (k = 0; k < nf; k++) {
      b[2 * k] = sin(2 * 3.14159265358979323846 * freqs[k] * i / a->sample_rate);
      b[2 * k + 1] = cos(2 * 3.14159265358979323846 * freqs[k] * i / a->sample_rate);
    }
    for (r = 0; r < n; r++) {
      y[r] += b[r] * v;
      for (c = 0; c < n; c++) {
        A[r][c] += b[r] * b[c];
      }
    }
  }
  /* gaussian elimination */
  {
    int r, c, p;
    for (p = 0; p < n; p++) {
      double d = A[p][p];
      for (c = p; c < n; c++) A[p][c] /= d;
      y[p] /= d;
      for (r = 0; r < n; r++) {
        if (r != p) {
          double m = A[r][p];
          for (c = p; c < n; c++) A[r][c] -= m * A[p][c];
          y[r] -= m * y[p];
        }
      }
    }
    for (r = 0; r < n; r++) coef[r] = y[r];
  }
  for (i = from; i < to; i++) {
    double v = a->pcm[i * a->channels + ch] / 8388608.0, m = 0;
    for (k = 0; k < nf; k++) {
      m += coef[2 * k] * sin(2 * 3.14159265358979323846 * freqs[k] * i / a->sample_rate) +
           coef[2 * k + 1] * cos(2 * 3.14159265358979323846 * freqs[k] * i / a->sample_rate);
    }
    sig += m * m;
    res += (v - m) * (v - m);
  }
  if (amp0) {
    *amp0 = sqrt(coef[0] * coef[0] + coef[1] * coef[1]);
  }
  return 10 * log10(sig / res);
}

int main(void)
{
  const unsigned rate = 44100;
  const size_t frames = rate * 2;
  const double fr[2] = {1000.0, 3300.0};
  cats_audio in, out, out2;
  uint8_t *dsf, *dff;
  size_t dsf_n, dff_n, i;
  double t0, amp, snr;
  int rc, fails = 0, mode;
  memset(&in, 0, sizeof in);
  in.frames = frames;
  in.channels = 2;
  in.sample_rate = rate;
  in.bits = 24;
  in.pcm = (int32_t *)malloc(frames * 2 * sizeof(int32_t));
  for (i = 0; i < frames; i++) {
    double l = 0.5 * sin(2 * 3.14159265358979323846 * fr[0] * i / rate) + 0.25 * sin(2 * 3.14159265358979323846 * fr[1] * i / rate);
    in.pcm[2 * i] = (int32_t)(l * 8388607.0);
    in.pcm[2 * i + 1] = (int32_t)(-0.4 * sin(2 * 3.14159265358979323846 * fr[0] * i / rate) * 8388607.0);
  }
  for (mode = 0; mode < 2; mode++) {
    cats_options opt;
    memset(&opt, 0, sizeof opt);
    opt.bitrate = mode ? 2 : 1;   /* DSD64, DSD128 */
    t0 = now();
    rc = cats_dsd_audio_encode(&in, &opt, &dsf, &dsf_n);
    if (rc) { printf("encode failed %d\n", rc); return 1; }
    printf("DSD%d encode: %zu bytes, %.2fs for %.1fs audio\n", 64 << mode, dsf_n, now() - t0, (double)frames / rate);
    rc = cats_dsd_dff_audio_encode(&in, &opt, &dff, &dff_n);
    if (rc) { printf("dff encode failed %d\n", rc); return 1; }
    t0 = now();
    rc = cats_dsd_audio_decode_ex(dsf, dsf_n, rate, 0.0, &out);
    if (rc) { printf("decode failed %d\n", rc); return 1; }
    printf("  decode @%u: %zu frames, %.2fs\n", out.sample_rate, out.frames, now() - t0);
    rc = cats_dsd_audio_decode_ex(dff, dff_n, rate, 0.0, &out2);
    if (rc) { printf("dff decode failed %d\n", rc); return 1; }
    if (out.frames != frames || out.channels != 2 || out.sample_rate != rate) {
      printf("  FAIL geometry %zu/%u/%u\n", out.frames, out.channels, out.sample_rate);
      fails++;
    }
    if (out2.frames != out.frames || memcmp(out.pcm, out2.pcm, out.frames * 2 * sizeof(int32_t))) {
      printf("  FAIL DSF and DFF decode differ\n");
      fails++;
    }
    snr = fit(&out, 0, fr, 2, rate / 4, frames - rate / 4, &amp);
    printf("  L: SNR %.1f dB, 1 kHz amplitude %.4f (expect 0.5000)\n", snr, amp);
    if (snr < (mode ? 100.0 : 80.0) || fabs(amp - 0.5) > 0.005) {
      printf("  FAIL L channel\n");
      fails++;
    }
    snr = fit(&out, 1, fr, 1, rate / 4, frames - rate / 4, &amp);
    printf("  R: SNR %.1f dB, amplitude %.4f (expect 0.4000)\n", snr, amp);
    if (snr < (mode ? 100.0 : 80.0) || fabs(amp - 0.4) > 0.005) {
      printf("  FAIL R channel\n");
      fails++;
    }
    cats_audio_free(&out);
    cats_audio_free(&out2);
    cats_free(dsf);
    cats_free(dff);
  }
  /* default decode rate and probe */
  rc = cats_dsd_audio_encode(&in, NULL, &dsf, &dsf_n);
  {
    cats_dsd_info info;
    memset(&info, 0, sizeof info);
    rc |= cats_dsd_probe(dsf, dsf_n, &info);
    t0 = now();
    rc |= cats_dsd_audio_decode(dsf, dsf_n, &out);
    printf("default: %u ch, DSD %u Hz, %llu bits -> %zu frames @ %u Hz in %.2fs\n", info.channels, info.dsd_rate,
           (unsigned long long)info.samples, out.frames, out.sample_rate, now() - t0);
    if (rc || out.sample_rate != 176400 || out.frames != frames * 4) {
      printf("  FAIL default decode\n");
      fails++;
    }
  }
  cats_audio_free(&out);
  cats_free(dsf);
  cats_audio_free(&in);
  printf(fails ? "dsd_test: FAILED\n" : "dsd_test: ok\n");
  return fails != 0;
}
