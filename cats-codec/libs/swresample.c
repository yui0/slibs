/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libswresample-compatible subset. Internally everything is double precision:
 * input -> remix to the output channel count -> resampler -> output format.
 * Same rate and same layout therefore round-trips S16 exactly.
 *
 * Basic usage:
 *	cc -c libs/swresample.c -Ilibs/include         // or: make -C libs
 *	cc app.c libs/libswresample.a libs/libavutil.a -Ilibs/include -lm
 */
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "libswresample/swresample.h"

struct SwrContext {
  int64_t ol, il;
  enum AVSampleFormat of, inf;
  int orate, irate, och, ich;
  int init;
  double *q;               /* resampler input queue, och channels interleaved */
  size_t nq, capq;
  uint64_t phase;           /* input position, in units of 1/orate samples */
  int flushing, force_resampling;
  int compensation_left, compensation_distance;
  uint64_t step, step_remainder, step_carry;
  double *matrix, *filter_bank;
  int radius, filter_phases, interpolate_filter;
  int channel_map[64], mapped_channels;
};

struct SwrContext *swr_alloc(void)
{
  return (struct SwrContext *)calloc(1, sizeof(struct SwrContext));
}
struct SwrContext *swr_alloc_set_opts(struct SwrContext *s, int64_t ol, enum AVSampleFormat of, int orate,
                                      int64_t il, enum AVSampleFormat inf, int irate, int log_offset, void *log_ctx)
{
  (void)log_offset;
  (void)log_ctx;
  if (!s) {
    s = swr_alloc();
  }
  if (!s) {
    return NULL;
  }
  s->ol = ol;
  s->of = of;
  s->orate = orate;
  s->il = il;
  s->inf = inf;
  s->irate = irate;
  s->init = 0;
  return s;
}
int swr_is_initialized(struct SwrContext *s)
{
  return s && s->init;
}
int swr_init(struct SwrContext *s)
{
  if (!s) {
    return AVERROR(EINVAL);
  }
  s->och = av_get_channel_layout_nb_channels((uint64_t)s->ol);
  s->ich = av_get_channel_layout_nb_channels((uint64_t)s->il);
  if (s->och <= 0 || s->ich <= 0 || s->orate <= 0 || s->irate <= 0 || !av_get_bytes_per_sample(s->of) ||
      !av_get_bytes_per_sample(s->inf)) {
    return AVERROR(EINVAL);
  }
  swr_close(s);
  s->init = 1;
  return 0;
}
void swr_close(struct SwrContext *s)
{
  if (s) {
    free(s->q);
    s->q = NULL;
    s->nq = s->capq = 0;
    s->phase = 0;
    s->flushing = 0;
    s->compensation_left = 0;
    free(s->matrix);
    s->matrix = NULL;
    s->mapped_channels = 0;
    free(s->filter_bank);
    s->filter_bank = NULL;
    s->radius = 0;
    s->init = 0;
  }
}
void swr_free(struct SwrContext **s)
{
  if (!s || !*s) {
    return;
  }
  swr_close(*s);
  free(*s);
  *s = NULL;
}
void cats_swr_force_resampling(struct SwrContext *s, int force)
{
  s->force_resampling = force;
}

int cats_swr_set_compensation(struct SwrContext *s, int delta, int distance)
{
  if (!s || !s->init || (s->irate == s->orate && !s->force_resampling) ||
      distance < 0 || (!distance && delta) || (distance && (delta >= distance || delta < -distance)))
    return AVERROR(EINVAL);
  s->compensation_left = delta ? distance : 0;
  if (s->compensation_left) {
    uint64_t numerator = (uint64_t)s->irate * ((int64_t)distance - delta);
    s->compensation_distance = distance;
    s->step = numerator / distance;
    s->step_remainder = numerator % distance;
    s->step_carry = 0;
  }
  return 0;
}

int cats_swr_set_matrix(struct SwrContext *s, const double *matrix, int stride)
{
  if (!s || !s->init || !matrix || stride < s->ich)
    return AVERROR(EINVAL);
  double *copy = malloc((size_t)s->ich * s->och * sizeof *copy);
  if (!copy)
    return AVERROR(ENOMEM);
  for (int c = 0; c < s->och; c++)
    memcpy(copy + (size_t)c * s->ich, matrix + (size_t)c * stride,
           (size_t)s->ich * sizeof *copy);
  free(s->matrix);
  s->matrix = copy;
  return 0;
}

int cats_swr_set_channel_map(struct SwrContext *s, const int *map)
{
  if (!s || !s->init || !map)
    return AVERROR(EINVAL);
  memcpy(s->channel_map, map, (size_t)s->ich * sizeof *map);
  s->mapped_channels = s->ich;
  return 0;
}

/* Modified Bessel function I0 for the Kaiser window. */
static double bessel_i0(double x)
{
  double term = 1, sum = 1, square = x * x / 4;
  for (unsigned k = 1; ; k++) {
    term *= square / (k * k);
    sum += term;
    if (term <= sum * 1e-16)
      return sum;
  }
}

int cats_swr_set_filter(struct SwrContext *s, int size, int shift, int interpolate,
                        double cutoff, int type, int beta)
{
  const double pi = 3.14159265358979323846;
  if (!s || !s->init || s->nq || s->phase || size < 0 || size > 32 ||
      shift < 0 || shift > 12 || !isfinite(cutoff) || cutoff < 0 || cutoff > 1 ||
      type < 0 || type > 2 || beta < 2 || beta > 16)
    return AVERROR(EINVAL);
  if (!size || (s->irate == s->orate && !s->force_resampling))
    return 0;
  double scale = fmin(1, (cutoff ? cutoff : 0.8) * s->orate / s->irate);
  double support = (type == 0 ? 2 : size / 2.0) / scale;
  if (support > 512)
    return AVERROR(EINVAL);
  int radius = (int)ceil(support), taps = radius * 2;
  int phases = 1 << shift;
  double *bank = malloc((size_t)(phases + 1) * taps * sizeof *bank);
  if (!bank)
    return AVERROR(ENOMEM);
  double kaiser_scale = type == 2 ? bessel_i0(beta) : 1;
  for (int p = 0; p <= phases; p++) {
    double fraction = (double)p / phases;
    double *row = bank + (size_t)p * taps;
    double sum = 0;
    for (int tap = 0; tap < taps; tap++) {
      double distance = fabs(tap - radius + 1 - fraction);
      double weight = 0;
      if (distance < support) {
        double x = distance * scale;
        if (type == 0) {
          /* Keys cubic convolution with a = -0.5. */
          weight = x < 1 ? (1.5 * x - 2.5) * x * x + 1 :
                           ((-0.5 * x + 2.5) * x - 4) * x + 2;
        } else {
          double a = distance / support;
          double window;
          if (type == 1) {
            window = 0.3635819 + 0.4891775 * cos(pi * a) +
                     0.1365995 * cos(2 * pi * a) + 0.0106411 * cos(3 * pi * a);
          } else {
            window = bessel_i0(beta * sqrt(1 - a * a)) / kaiser_scale;
          }
          weight = window * (x ? sin(pi * x) / (pi * x) : 1);
        }
      }
      row[tap] = weight;
      sum += weight;
    }
    /* A one-tap support at half a phase can fall exactly between samples. */
    if (!sum) {
      row[radius - 1] = 1 - fraction;
      row[radius] = fraction;
      sum = 1;
    }
    for (int tap = 0; tap < taps; tap++)
      row[tap] /= sum;
  }
  free(s->filter_bank);
  s->filter_bank = bank;
  s->radius = radius;
  s->filter_phases = phases;
  s->interpolate_filter = interpolate;
  return 0;
}

static void filter_samples(const struct SwrContext *s, uint64_t phase, double *samples)
{
  int taps = s->radius * 2;
  uint64_t position = (phase % s->orate) * s->filter_phases;
  unsigned row_index;
  double fraction = 0;
  if (s->interpolate_filter) {
    row_index = (unsigned)(position / s->orate);
    fraction = (position % s->orate) / (double)s->orate;
  } else {
    row_index = (unsigned)((position + s->orate / 2) / s->orate);
  }
  const double *row = s->filter_bank + (size_t)row_index * taps;
  int64_t first = (int64_t)(phase / s->orate) - s->radius + 1;
  memset(samples, 0, (size_t)s->och * sizeof *samples);
  for (int tap = 0; tap < taps; tap++) {
    int64_t i = first + tap;
    size_t index = i < 0 ? 0 : (uint64_t)i >= s->nq ? s->nq - 1 : (size_t)i;
    const double *input = s->q + index * s->och;
    double weight = row[tap];
    if (fraction)
      weight += (row[tap + taps] - weight) * fraction;
    if (weight) {
      for (int c = 0; c < s->och; c++)
        samples[c] += input[c] * weight;
    }
  }
}

static uint64_t compensated_advance(const struct SwrContext *s, unsigned count)
{
  return s->step * count + (s->step_carry + s->step_remainder * count) / s->compensation_distance;
}

static uint64_t output_advance(const struct SwrContext *s, unsigned count)
{
  unsigned compensated = count < (unsigned)s->compensation_left ? count : (unsigned)s->compensation_left;
  return (compensated ? compensated_advance(s, compensated) : 0) +
         (uint64_t)(count - compensated) * s->irate;
}

int cats_swr_available(const struct SwrContext *s)
{
  uint64_t end, count;
  if (!s || !s->init || !s->nq)
    return 0;
  if (s->irate == s->orate && !s->force_resampling)
    return (int)s->nq;
  size_t lookahead = s->flushing ? 0 : s->radius ? (size_t)s->radius : 1;
  if (s->nq <= lookahead)
    return 0;
  end = (s->nq - lookahead) * (uint64_t)s->orate;
  if (s->phase >= end)
    return 0;
  uint64_t remaining = end - s->phase;
  count = 0;
  if (s->compensation_left) {
    unsigned low = 0, high = (unsigned)s->compensation_left;
    uint64_t full = compensated_advance(s, high);
    if (full >= remaining) {
      while (high - low > 1) {
        unsigned middle = low + (high - low) / 2;
        if (compensated_advance(s, middle) < remaining)
          low = middle;
        else
          high = middle;
      }
      return (int)high;
    }
    count = high;
    remaining -= full;
  }
  count += (remaining + s->irate - 1) / s->irate;
  return count > INT_MAX ? INT_MAX : (int)count;
}

int64_t swr_get_delay(struct SwrContext *s, int64_t base)
{
  if (!s || !s->init) {
    return 0;
  }
  if (s->flushing)
    return av_rescale(cats_swr_available(s), base, s->orate);
  if (s->phase >= s->nq * (uint64_t)s->orate)
    return 0;
  return av_rescale((int64_t)(s->nq * (uint64_t)s->orate - s->phase),
                    base, (int64_t)s->orate * s->irate);
}

static double read_sample(const uint8_t *p, enum AVSampleFormat f)
{
  union { int16_t s16; int32_t s32; float flt; double dbl; } value;
  if (f == AV_SAMPLE_FMT_U8)
    return ((int)*p - 128) / 128.0;
  memcpy(&value, p, (size_t)av_get_bytes_per_sample(f));
  switch (f) {
  case AV_SAMPLE_FMT_S16: return value.s16 / 32768.0;
  case AV_SAMPLE_FMT_S32: return value.s32 / 2147483648.0;
  case AV_SAMPLE_FMT_FLT: return value.flt;
  default: return value.dbl;
  }
}

static void write_sample(uint8_t *p, enum AVSampleFormat f, double v)
{
  union { int16_t s16; int32_t s32; float flt; double dbl; } value;
  double r;
  if (isnan(v) && f <= AV_SAMPLE_FMT_S32)
    v = 0;
  switch (f) {
  case AV_SAMPLE_FMT_U8:
    r = floor(v * 128.0 + 0.5) + 128;
    *p = (uint8_t)(r > 255 ? 255 : r < 0 ? 0 : r);
    return;
  case AV_SAMPLE_FMT_S16:
    r = floor(v * 32768.0 + 0.5);
    value.s16 = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    break;
  case AV_SAMPLE_FMT_S32:
    r = floor(v * 2147483648.0 + 0.5);
    value.s32 = (int32_t)(r > 2147483647.0 ? 2147483647.0 : r < -2147483648.0 ? -2147483648.0 : r);
    break;
  case AV_SAMPLE_FMT_FLT:
    value.flt = (float)v;
    break;
  default:
    value.dbl = v;
    break;
  }
  memcpy(p, &value, (size_t)av_get_bytes_per_sample(f));
}
/* one input frame (ich samples) -> och samples */
static void remix(double *o, int och, const double *in, int ich)
{
  int c;
  double sum = 0;
  if (och == ich) {
    memcpy(o, in, (size_t)och * sizeof *o);
  } else if (ich == 1) {
    for (c = 0; c < och; c++) {
      o[c] = in[0];
    }
  } else if (och == 1) {
    for (c = 0; c < ich; c++) {
      sum += in[c];
    }
    o[0] = sum / ich;
  } else {
    for (c = 0; c < och; c++) {
      o[c] = c < ich ? in[c] : 0.0;
    }
  }
}
static int reserve_input(struct SwrContext *s, int count)
{
  size_t limit = SIZE_MAX / sizeof(*s->q) / s->och;
  size_t size;
  double *queue;
  if (limit > INT_MAX)
    limit = INT_MAX;
  if ((size_t)count > limit - s->nq)
    return AVERROR(ENOMEM);
  size = s->nq + count;
  if (size <= s->capq)
    return 0;
  if (s->capq <= limit / 2 && size < s->capq * 2)
    size = s->capq * 2;
  queue = realloc(s->q, size * s->och * sizeof(*s->q));
  if (!queue)
    return AVERROR(ENOMEM);
  s->q = queue;
  s->capq = size;
  return 0;
}

static int valid_planes(const uint8_t *const *data, int planar, int channels)
{
  if (!data)
    return 0;
  for (int c = 0; c < (planar ? channels : 1); c++) {
    if (!data[c])
      return 0;
  }
  return 1;
}

int cats_swr_input_delay(const struct SwrContext *s)
{
  if (!s || !s->init || (s->irate == s->orate && !s->force_resampling) || s->flushing || !s->nq)
    return 0;
  size_t remaining = s->phase / s->orate >= s->nq ? 0 : s->nq - s->phase / s->orate;
  size_t lookahead = s->radius ? (size_t)s->radius : 1;
  return (int)(remaining < lookahead ? remaining : lookahead);
}

int cats_swr_read(struct SwrContext *s, uint8_t **out, int count)
{
  int available, planar, bytes;
  enum AVSampleFormat format;
  size_t drop;
  if (!s || !s->init || count < 0)
    return AVERROR(EINVAL);
  planar = av_sample_fmt_is_planar(s->of);
  if (count && out && !valid_planes((const uint8_t *const *)out, planar, s->och))
    return AVERROR(EINVAL);
  available = cats_swr_available(s);
  if (count > available)
    count = available;
  format = av_get_packed_sample_fmt(s->of);
  bytes = av_get_bytes_per_sample(format);
  for (int i = 0; out && i < count; i++) {
    uint64_t phase = s->phase + output_advance(s, (unsigned)i);
    size_t index = phase / s->orate;
    double fraction = (phase % s->orate) / (double)s->orate;
    const double *current = s->q + index * s->och;
    const double *next = index + 1 < s->nq ? current + s->och : current;
    double filtered[64];
    if (s->radius)
      filter_samples(s, phase, filtered);
    for (int c = 0; c < s->och; c++) {
      uint8_t *p = planar ? out[c] + (size_t)i * bytes
                          : out[0] + ((size_t)i * s->och + c) * bytes;
      double sample = s->radius ? filtered[c] : current[c];
      if (!s->radius && fraction && next != current)
        sample += (next[c] - sample) * fraction;
      write_sample(p, format, sample);
    }
  }
  s->phase += output_advance(s, (unsigned)count);
  if (s->compensation_left) {
    int used = count < s->compensation_left ? count : s->compensation_left;
    s->step_carry = (s->step_carry + s->step_remainder * used) % s->compensation_distance;
    s->compensation_left -= used;
  }
  drop = s->phase / s->orate;
  if (!s->flushing || drop < s->nq)
    drop = drop > (size_t)s->radius ? drop - s->radius : 0;
  if (drop > s->nq)
    drop = s->nq;
  if (drop) {
    s->nq -= drop;
    if (s->nq)
      memmove(s->q, s->q + drop * s->och, s->nq * s->och * sizeof(*s->q));
    s->phase -= (uint64_t)drop * s->orate;
  }
  if (s->flushing && !s->nq)
    s->phase = 0;
  return count;
}

int swr_convert(struct SwrContext *s, uint8_t **out, int out_count, const uint8_t **in, int in_count)
{
  int planar, bytes, ret;
  enum AVSampleFormat format;
  double samples[64];
  if (!s || !s->init || out_count < 0 || in_count < 0)
    return AVERROR(EINVAL);
  if (out_count && !valid_planes((const uint8_t *const *)out, av_sample_fmt_is_planar(s->of), s->och))
    return AVERROR(EINVAL);
  planar = av_sample_fmt_is_planar(s->inf);
  if (in_count && (!valid_planes(in, planar, s->ich) || (s->flushing && s->nq)))
    return AVERROR(EINVAL);

  if (in_count) {
    ret = reserve_input(s, in_count);
    if (ret < 0)
      return ret;
    format = av_get_packed_sample_fmt(s->inf);
    bytes = av_get_bytes_per_sample(format);
    for (int i = 0; i < in_count; i++) {
      for (int c = 0; c < s->ich; c++) {
        int source = s->mapped_channels ? s->channel_map[c] : c;
        if (source < 0) {
          samples[c] = 0;
          continue;
        }
        const uint8_t *p = planar ? in[source] + (size_t)i * bytes
                                 : in[0] + ((size_t)i * s->ich + source) * bytes;
        samples[c] = read_sample(p, format);
      }
      double *dst = s->q + (s->nq + i) * s->och;
      if (s->matrix) {
        for (int o = 0; o < s->och; o++) {
          const double *row = s->matrix + (size_t)o * s->ich;
          double value = 0;
          for (int c = 0; c < s->ich; c++) {
            if (row[c])
              value += row[c] * samples[c];
          }
          dst[o] = value;
        }
      } else {
        remix(dst, s->och, samples, s->ich);
      }
    }
    s->nq += in_count;
    s->flushing = 0;
  } else if (!in) {
    s->flushing = 1;
  }
  return cats_swr_read(s, out, out_count);
}
unsigned swresample_version(void)
{
  return 5u << 16;
}
