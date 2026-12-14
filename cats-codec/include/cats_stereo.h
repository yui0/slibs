/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_stereo.h - mono to stereo (pseudo stereo).
 *
 * The left channel is the mono sample unchanged.  The right channel is the same sample passed through two
 * cascaded Schroeder all-pass filters (5.0 ms and 7.7 ms, g = 0.5): the magnitude response is flat, so the
 * right channel keeps the tone of the original and only its phase is spread, which gives width.
 *
 *   cats_stereo p;
 *   cats_stereo_init(&p, sample_rate);                   // also resets the state (new track / after a seek)
 *   cats_stereo_f64(&p, mono, frames, stereo);           // mono[frames] -> interleaved stereo[2 * frames]
 *   cats_stereo_f32(&p, mono, frames, stereo);
 *   cats_stereo_i16(&p, mono, frames, stereo);           // rounded, clipped
 *   double r = cats_stereo_sample(&p, x);                // one sample: the right channel value
 *
 * mono and stereo may be the same buffer (the conversion runs backwards), as long as it holds 2 * frames.
 */
#ifndef CATS_STEREO_H
#define CATS_STEREO_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CATS_STEREO_MAX 4096   /* the longest all-pass delay in samples (7.7 ms up to 384 kHz) */

typedef struct cats_stereo {
  double x[2][CATS_STEREO_MAX], y[2][CATS_STEREO_MAX];
  size_t d[2], p[2];
} cats_stereo;

static inline void cats_stereo_init(cats_stereo *s, unsigned sample_rate)
{
  static const double ms[2] = {0.0050, 0.0077};
  memset(s, 0, sizeof *s);
  for (int i = 0; i < 2; i++) {
    size_t d = (size_t)(sample_rate * ms[i] + 0.5);
    s->d[i] = d < 1 ? 1 : d > CATS_STEREO_MAX ? CATS_STEREO_MAX : d;
  }
}

static inline double cats_stereo_sample(cats_stereo *s, double in)
{
  for (int i = 0; i < 2; i++) {
    size_t p = s->p[i];
    double y = -0.5 * in + s->x[i][p] + 0.5 * s->y[i][p];
    s->x[i][p] = in;
    s->y[i][p] = y;
    s->p[i] = p + 1 == s->d[i] ? 0 : p + 1;
    in = y;
  }
  return in;
}

static inline void cats_stereo_f64(cats_stereo *s, const double *mono, size_t frames, double *stereo)
{
  if (stereo == mono) {   /* in place: widen from the end, then filter forwards */
    for (size_t m = frames; m-- > 0;) stereo[2 * m] = stereo[2 * m + 1] = mono[m];
    for (size_t m = 0; m < frames; m++) stereo[2 * m + 1] = cats_stereo_sample(s, stereo[2 * m]);
    return;
  }
  for (size_t m = 0; m < frames; m++) { stereo[2 * m] = mono[m]; stereo[2 * m + 1] = cats_stereo_sample(s, mono[m]); }
}

static inline void cats_stereo_f32(cats_stereo *s, const float *mono, size_t frames, float *stereo)
{
  if (stereo == mono) {
    for (size_t m = frames; m-- > 0;) stereo[2 * m] = stereo[2 * m + 1] = mono[m];
    for (size_t m = 0; m < frames; m++) stereo[2 * m + 1] = (float)cats_stereo_sample(s, stereo[2 * m]);
    return;
  }
  for (size_t m = 0; m < frames; m++) { stereo[2 * m] = mono[m]; stereo[2 * m + 1] = (float)cats_stereo_sample(s, mono[m]); }
}

static inline void cats_stereo_i16(cats_stereo *s, const int16_t *mono, size_t frames, int16_t *stereo)
{
  if (stereo == mono)
    for (size_t m = frames; m-- > 0;) stereo[2 * m] = stereo[2 * m + 1] = mono[m];
  else
    for (size_t m = 0; m < frames; m++) stereo[2 * m] = mono[m];
  for (size_t m = 0; m < frames; m++) {
    double r = floor(cats_stereo_sample(s, stereo[2 * m]) + 0.5);
    stereo[2 * m + 1] = (int16_t)(r > 32767.0 ? 32767.0 : r < -32768.0 ? -32768.0 : r);
  }
}

#ifdef __cplusplus
}
#endif
#endif /* CATS_STEREO_H */
