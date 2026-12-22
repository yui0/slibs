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

/* DoP words must give back the exact DSD bits, whatever the container; seeking must be exact. */
static int check_dop_and_seek(const uint8_t *dsf, size_t dsf_n, const uint8_t *dff, size_t dff_n)
{
  const uint8_t *file[2] = { dsf, dff };
  const size_t size[2] = { dsf_n, dff_n };
  int bad = 0, k;
  for (k = 0; k < 2; k++) {
    cats_dsd_info in;
    cats_dsd_stream *s = NULL;
    cats_audio all;
    int32_t w[2 * 777], pcm[2 * 500];
    uint64_t at = 0, i, frames;
    size_t n;
    int phase = 0, marker = 0x05;
    unsigned c;
    if (cats_dsd_probe(file[k], size[k], &in) || in.channels != 2) return 1;
    frames = cats_dsd_dop_frames(&in);
    while ((n = cats_dsd_dop_read(file[k], &in, at, 777, 0, w, &phase)) != 0) {
      for (i = 0; i < n; i++, marker ^= 0xFF) {
        for (c = 0; c < 2; c++) {
          unsigned bit, v = (unsigned)w[i * 2 + c];
          bad += (v >> 16) != (unsigned)marker;
          for (bit = 0; bit < 16; bit++) {   /* read the file bit by bit, independently of the library */
            uint64_t b = (at + i) * 16 + bit, by = b / 8;
            const uint8_t *d = file[k] + in.data_off;
            unsigned want;
            if (b >= in.samples) break;
            want = k ? (d[by * 2 + c] >> (7 - b % 8)) & 1u
                     : (d[(by / 4096 * 2 + c) * 4096 + by % 4096] >> (b % 8)) & 1u;
            bad += ((v >> (15 - bit)) & 1u) != want;
          }
        }
      }
      at += n;
    }
    bad += at != frames;
    phase = 0;
    bad += cats_dsd_dop_read(file[k], &in, 5, 2, 1, w, &phase) != 2 || w[0] != 0x056969 || w[2] != 0xFA6969;
    if (cats_dsd_audio_decode(file[k], size[k], &all) || cats_dsd_stream_open(file[k], size[k], 0, 0, &s)) return 1;
    for (i = 0; i < 12; i++) {
      uint64_t pos = i == 11 ? all.frames - 100 : all.frames * i / 11;
      size_t want = all.frames - pos < 500 ? (size_t)(all.frames - pos) : 500;
      cats_dsd_stream_seek(s, pos);
      n = cats_dsd_stream_read(s, 500, pcm);
      bad += n != want || memcmp(pcm, all.pcm + pos * 2, n * 2 * sizeof *pcm) != 0;
    }
    cats_dsd_stream_close(s);
    cats_audio_free(&all);
  }
  printf("DoP and seek: %s\n", bad ? "FAIL" : "exact");
  return bad != 0;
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
    fails += check_dop_and_seek(dsf, dsf_n, dff, dff_n);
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
