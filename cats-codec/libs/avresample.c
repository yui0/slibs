/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <limits.h>
#include <math.h>
#include <string.h>
#include "libavresample/avresample.h"
#include "libswresample/swresample.h"

/* Hooks implemented in swresample.c (shared, not part of the public swresample API). */
int cats_swr_available(const struct SwrContext *s);
int cats_swr_read(struct SwrContext *s, uint8_t **out, int count);
int cats_swr_input_delay(const struct SwrContext *s);
int cats_swr_set_matrix(struct SwrContext *s, const double *matrix, int stride);
int cats_swr_set_channel_map(struct SwrContext *s, const int *map);
void cats_swr_force_resampling(struct SwrContext *s, int force);
int cats_swr_set_filter(struct SwrContext *s, int size, int shift, int interpolate,
                        double cutoff, int type, int beta);
int cats_swr_set_compensation(struct SwrContext *s, int delta, int distance);

#ifdef CATS_AVRESAMPLE_ABI_52
/* Layout of AVOption and AVClass in Berry Linux's LIBAVUTIL_52. */
enum {
  AV52_OPT_INT = 1, AV52_OPT_INT64 = 2, AV52_OPT_DOUBLE = 3, AV52_OPT_CONST = 128,
  AV52_OPT_AUDIO = 8
};

typedef struct {
  const char *name, *help;
  int offset, type;
  union { int64_t i64; double dbl; const char *str; AVRational q; } default_val;
  double min, max;
  int flags;
  const char *unit;
} Av52Option;

struct Av52OptionRanges;
typedef struct ResampleClass {
  const char *class_name;
  const char *(*item_name)(void *);
  const Av52Option *option;
  int version, log_level_offset_offset, parent_log_context_offset;
  void *(*child_next)(void *, void *);
  const struct ResampleClass *(*child_class_next)(const struct ResampleClass *);
  int category;
  int (*get_category)(void *);
  int (*query_ranges)(struct Av52OptionRanges **, void *, const char *, int);
} ResampleClass;
typedef int OptionInt;
#else
typedef AVClass ResampleClass;
typedef int64_t OptionInt;
#endif

struct AVAudioResampleContext {
  const ResampleClass *class;
  int64_t in_channel_layout, out_channel_layout;
  OptionInt in_sample_rate, out_sample_rate, in_sample_fmt, out_sample_fmt;
  OptionInt force_resampling, normalize_mix_level, matrix_encoding;
  OptionInt filter_size, phase_shift, linear_interp, filter_type, kaiser_beta;
  double center_mix_level, surround_mix_level, lfe_mix_level, cutoff;
  struct SwrContext *swr;
  int in_stride, out_stride;
  uint64_t open_in, open_out, matrix_in, matrix_out, map_layout;
  double *matrix;
  int channel_map[AVRESAMPLE_MAX_CHANNELS];
};

#define MIX_LEVEL 0.7071067811865476

#ifdef CATS_AVRESAMPLE_ABI_52
#define OPTION_I(field, type, value, low, high, unit_name) \
  {#field, NULL, offsetof(AVAudioResampleContext, field), type, {.i64 = value}, low, high, AV52_OPT_AUDIO, unit_name}
#define OPTION_D(field, value) \
  {#field, NULL, offsetof(AVAudioResampleContext, field), AV52_OPT_DOUBLE, {.dbl = value}, -32, 32, AV52_OPT_AUDIO, NULL}
#define FILTER_TYPE(name, value) \
  {name, NULL, 0, AV52_OPT_CONST, {.i64 = value}, INT_MIN, INT_MAX, AV52_OPT_AUDIO, "filter_type"}
static const Av52Option options[] = {
  OPTION_I(in_channel_layout, AV52_OPT_INT64, 0, INT64_MIN, INT64_MAX, NULL),
  OPTION_I(in_sample_fmt, AV52_OPT_INT, AV_SAMPLE_FMT_S16, 0, AV_SAMPLE_FMT_NB - 1, NULL),
  OPTION_I(in_sample_rate, AV52_OPT_INT, 48000, 1, INT_MAX, NULL),
  OPTION_I(out_channel_layout, AV52_OPT_INT64, 0, INT64_MIN, INT64_MAX, NULL),
  OPTION_I(out_sample_fmt, AV52_OPT_INT, AV_SAMPLE_FMT_S16, 0, AV_SAMPLE_FMT_NB - 1, NULL),
  OPTION_I(out_sample_rate, AV52_OPT_INT, 48000, 1, INT_MAX, NULL),
  OPTION_D(center_mix_level, MIX_LEVEL),
  OPTION_D(surround_mix_level, MIX_LEVEL),
  OPTION_D(lfe_mix_level, 0),
  OPTION_I(normalize_mix_level, AV52_OPT_INT, 1, 0, 1, NULL),
  OPTION_I(force_resampling, AV52_OPT_INT, 0, 0, 1, NULL),
  OPTION_I(filter_size, AV52_OPT_INT, 16, 0, 32, NULL),
  OPTION_I(phase_shift, AV52_OPT_INT, 10, 0, 12, NULL),
  OPTION_I(linear_interp, AV52_OPT_INT, 0, 0, 1, NULL),
  {"cutoff", NULL, offsetof(AVAudioResampleContext, cutoff), AV52_OPT_DOUBLE, {.dbl = 0.8}, 0, 1, AV52_OPT_AUDIO, NULL},
  {"resample_cutoff", NULL, offsetof(AVAudioResampleContext, cutoff), AV52_OPT_DOUBLE, {.dbl = 0.8}, 0, 1, AV52_OPT_AUDIO, NULL},
  OPTION_I(filter_type, AV52_OPT_INT, 2, 0, 2, "filter_type"),
  FILTER_TYPE("cubic", 0),
  FILTER_TYPE("blackman_nuttall", 1),
  FILTER_TYPE("kaiser", 2),
  OPTION_I(kaiser_beta, AV52_OPT_INT, 9, 2, 16, NULL),
  OPTION_I(matrix_encoding, AV52_OPT_INT, 0, 0, AV_MATRIX_ENCODING_DPLII, "matrix_encoding"),
  {"none", NULL, 0, AV52_OPT_CONST, {.i64 = AV_MATRIX_ENCODING_NONE}, INT_MIN, INT_MAX, AV52_OPT_AUDIO, "matrix_encoding"},
  {"dolby", NULL, 0, AV52_OPT_CONST, {.i64 = AV_MATRIX_ENCODING_DOLBY}, INT_MIN, INT_MAX, AV52_OPT_AUDIO, "matrix_encoding"},
  {"dplii", NULL, 0, AV52_OPT_CONST, {.i64 = AV_MATRIX_ENCODING_DPLII}, INT_MIN, INT_MAX, AV52_OPT_AUDIO, "matrix_encoding"},
  {0}
};
#undef OPTION_I
#undef OPTION_D
#undef FILTER_TYPE

static const char *resample_name(void *context)
{
  (void)context;
  return "AVAudioResampleContext";
}

static const ResampleClass resample_class = {
  .class_name = "AVAudioResampleContext", .item_name = resample_name, .option = options,
  .version = (52 << 16) | (66 << 8) | 100
};
#else
#define OPTION(field, min, max) {#field, offsetof(AVAudioResampleContext, field), min, max}
static const AVOption options[] = {
  OPTION(in_channel_layout, INT64_MIN, INT64_MAX),
  OPTION(out_channel_layout, INT64_MIN, INT64_MAX),
  OPTION(in_sample_rate, 1, INT_MAX),
  OPTION(out_sample_rate, 1, INT_MAX),
  OPTION(in_sample_fmt, 0, AV_SAMPLE_FMT_NB - 1),
  OPTION(out_sample_fmt, 0, AV_SAMPLE_FMT_NB - 1),
  OPTION(force_resampling, 0, 1),
  OPTION(normalize_mix_level, 0, 1),
  OPTION(matrix_encoding, AV_MATRIX_ENCODING_NONE, AV_MATRIX_ENCODING_DPLII),
  OPTION(filter_size, 0, 32),
  OPTION(phase_shift, 0, 12),
  OPTION(linear_interp, 0, 1),
  OPTION(filter_type, 0, 2),
  OPTION(kaiser_beta, 2, 16),
  {0}
};
#undef OPTION

static const ResampleClass resample_class = {"AVAudioResampleContext", options};
#endif

unsigned avresample_version(void)
{
  return LIBAVRESAMPLE_VERSION_INT;
}

const char *avresample_configuration(void)
{
  return "cats-codec";
}

const char *avresample_license(void)
{
  return "MPL-2.0";
}

const AVClass *avresample_get_class(void)
{
  return (const AVClass *)&resample_class;
}

AVAudioResampleContext *avresample_alloc_context(void)
{
  AVAudioResampleContext *avr = av_mallocz(sizeof *avr);
  if (avr) {
    avr->class = &resample_class;
    avr->in_sample_rate = avr->out_sample_rate = 48000;
    avr->in_sample_fmt = avr->out_sample_fmt = AV_SAMPLE_FMT_S16;
    avr->normalize_mix_level = 1;
#ifdef CATS_AVRESAMPLE_ABI_52
    avr->filter_size = 16;
#endif
    avr->phase_shift = 10;
    avr->filter_type = 2;
    avr->kaiser_beta = 9;
    avr->cutoff = 0.8;
    avr->center_mix_level = avr->surround_mix_level = MIX_LEVEL;
  }
  return avr;
}

enum {
  FRONT_LEFT = 0, FRONT_RIGHT, FRONT_CENTER, LFE, BACK_LEFT, BACK_RIGHT,
  FRONT_LEFT_CENTER, FRONT_RIGHT_CENTER, BACK_CENTER, SIDE_LEFT, SIDE_RIGHT
};

static int channel_index(uint64_t layout, unsigned channel)
{
  return av_get_channel_layout_nb_channels(layout & ((UINT64_C(1) << channel) - 1));
}

static void route_channel(double *column, int stride, uint64_t layout, unsigned channel, double gain)
{
  if (layout & (UINT64_C(1) << channel))
    column[(size_t)channel_index(layout, channel) * stride] += gain;
}

static void route_surround(double *column, int stride, uint64_t out_layout, unsigned channel,
                           double gain, enum AVMatrixEncoding encoding)
{
  int left = channel == BACK_LEFT || channel == SIDE_LEFT;
  int right = channel == BACK_RIGHT || channel == SIDE_RIGHT;
  unsigned pair = channel == BACK_LEFT ? SIDE_LEFT : channel == SIDE_LEFT ? BACK_LEFT :
                  channel == BACK_RIGHT ? SIDE_RIGHT : BACK_RIGHT;
  if ((left || right) && (out_layout & (UINT64_C(1) << pair))) {
    route_channel(column, stride, out_layout, pair, 1);
  } else if (out_layout & (UINT64_C(1) << BACK_CENTER)) {
    route_channel(column, stride, out_layout, BACK_CENTER, MIX_LEVEL);
  } else if (out_layout & AV_CH_LAYOUT_STEREO) {
    double l = left ? gain : 0, r = right ? gain : 0;
    if (encoding == AV_MATRIX_ENCODING_DOLBY || (!left && !right)) {
      r = gain * MIX_LEVEL;
      l = encoding ? -r : r;
    } else if (encoding == AV_MATRIX_ENCODING_DPLII) {
      l = -gain * (left ? 1.224744871391589 : MIX_LEVEL);
      r = gain * (right ? 1.224744871391589 : MIX_LEVEL);
    }
    route_channel(column, stride, out_layout, FRONT_LEFT, l);
    route_channel(column, stride, out_layout, FRONT_RIGHT, r);
  } else {
    route_channel(column, stride, out_layout, FRONT_CENTER, gain * MIX_LEVEL);
  }
}

static int valid_matrix_size(int inputs, int outputs, int stride)
{
  return inputs > 0 && inputs <= AVRESAMPLE_MAX_CHANNELS && outputs > 0 &&
         outputs <= AVRESAMPLE_MAX_CHANNELS && stride >= inputs &&
         (size_t)stride <= PTRDIFF_MAX / sizeof(double) / (size_t)outputs;
}

int avresample_build_matrix(uint64_t in_layout, uint64_t out_layout,
                            double center, double surround, double lfe, int normalize,
                            double *matrix, int stride, enum AVMatrixEncoding encoding)
{
  int inputs = av_get_channel_layout_nb_channels(in_layout);
  int outputs = av_get_channel_layout_nb_channels(out_layout);
  const uint64_t supported = (UINT64_C(1) << (SIDE_RIGHT + 1)) - 1;
  if (!matrix || !valid_matrix_size(inputs, outputs, stride) ||
      !isfinite(center) || !isfinite(surround) || !isfinite(lfe) ||
      encoding < AV_MATRIX_ENCODING_NONE || encoding >= AV_MATRIX_ENCODING_NB)
    return AVERROR(EINVAL);
  if (encoding > AV_MATRIX_ENCODING_DPLII || ((in_layout | out_layout) & ~supported))
    return AVERROR(ENOSYS);

  for (int o = 0; o < outputs; o++)
    memset(matrix + (size_t)o * stride, 0, (size_t)inputs * sizeof *matrix);
  for (unsigned ch = 0; ch <= SIDE_RIGHT; ch++) {
    uint64_t mask = UINT64_C(1) << ch;
    if (!(in_layout & mask))
      continue;
    double *column = matrix + channel_index(in_layout, ch);
    if (out_layout & mask) {
      route_channel(column, stride, out_layout, ch, 1);
      continue;
    }
    switch (ch) {
    case FRONT_LEFT:
    case FRONT_RIGHT:
      route_channel(column, stride, out_layout, FRONT_CENTER, MIX_LEVEL);
      break;
    case FRONT_CENTER:
    case LFE: {
      double gain = ch == LFE ? lfe : in_layout == AV_CH_LAYOUT_MONO ? MIX_LEVEL : center;
      if (out_layout & AV_CH_LAYOUT_STEREO) {
        route_channel(column, stride, out_layout, FRONT_LEFT, gain * (ch == LFE ? MIX_LEVEL : 1));
        route_channel(column, stride, out_layout, FRONT_RIGHT, gain * (ch == LFE ? MIX_LEVEL : 1));
      } else {
        route_channel(column, stride, out_layout, FRONT_CENTER, gain);
      }
      break;
    }
    case FRONT_LEFT_CENTER:
    case FRONT_RIGHT_CENTER:
      route_channel(column, stride, out_layout,
                    ch == FRONT_LEFT_CENTER ? FRONT_LEFT : FRONT_RIGHT, 1);
      break;
    default:
      route_surround(column, stride, out_layout, ch, surround, encoding);
      break;
    }
  }
  if (normalize) {
    double peak = 1;
    for (int o = 0; o < outputs; o++) {
      const double *row = matrix + (size_t)o * stride;
      double gain = 0;
      for (int c = 0; c < inputs; c++)
        gain += fabs(row[c]);
      if (gain > peak)
        peak = gain;
    }
    for (int o = 0; o < outputs; o++) {
      double *row = matrix + (size_t)o * stride;
      for (int c = 0; c < inputs; c++)
        row[c] /= peak;
    }
  }
  return 0;
}

int avresample_set_matrix(AVAudioResampleContext *avr, const double *matrix, int stride)
{
  if (!avr || !matrix)
    return AVERROR(EINVAL);
  uint64_t in = avr->swr ? avr->open_in : (uint64_t)avr->in_channel_layout;
  uint64_t out = avr->swr ? avr->open_out : (uint64_t)avr->out_channel_layout;
  int inputs = av_get_channel_layout_nb_channels(in), outputs = av_get_channel_layout_nb_channels(out);
  if (!valid_matrix_size(inputs, outputs, stride))
    return AVERROR(EINVAL);
  double *copy = av_malloc((size_t)inputs * outputs * sizeof *copy);
  if (!copy)
    return AVERROR(ENOMEM);
  for (int o = 0; o < outputs; o++) {
    for (int c = 0; c < inputs; c++) {
      double gain = matrix[(size_t)o * stride + c];
      if (!isfinite(gain)) {
        av_free(copy);
        return AVERROR(EINVAL);
      }
      copy[o * inputs + c] = gain;
    }
  }
  if (avr->swr) {
    int ret = cats_swr_set_matrix(avr->swr, copy, inputs);
    if (ret < 0) {
      av_free(copy);
      return ret;
    }
  }
  av_free(avr->matrix);
  avr->matrix = copy;
  avr->matrix_in = in;
  avr->matrix_out = out;
  return 0;
}

int avresample_get_matrix(AVAudioResampleContext *avr, double *matrix, int stride)
{
  if (!avr || !avr->swr || !avr->matrix || !matrix)
    return AVERROR(EINVAL);
  int inputs = av_get_channel_layout_nb_channels(avr->matrix_in);
  int outputs = av_get_channel_layout_nb_channels(avr->matrix_out);
  if (!valid_matrix_size(inputs, outputs, stride))
    return AVERROR(EINVAL);
  for (int o = 0; o < outputs; o++)
    memcpy(matrix + (size_t)o * stride, avr->matrix + o * inputs, (size_t)inputs * sizeof *matrix);
  return 0;
}

int avresample_set_channel_mapping(AVAudioResampleContext *avr, const int *map)
{
  if (!avr || avr->swr || !map)
    return AVERROR(EINVAL);
  int inputs = av_get_channel_layout_nb_channels(avr->in_channel_layout);
  if (!inputs || inputs > AVRESAMPLE_MAX_CHANNELS)
    return AVERROR(EINVAL);
  for (int c = 0; c < inputs; c++) {
    if (map[c] < -1 || map[c] >= inputs)
      return AVERROR(EINVAL);
  }
  memcpy(avr->channel_map, map, (size_t)inputs * sizeof *map);
  avr->map_layout = avr->in_channel_layout;
  return 0;
}

int avresample_set_compensation(AVAudioResampleContext *avr, int delta, int distance)
{
  return avr ? cats_swr_set_compensation(avr->swr, delta, distance) : AVERROR(EINVAL);
}

int avresample_open(AVAudioResampleContext *avr)
{
  int in_channels, out_channels, ret;
  double defaults[AVRESAMPLE_MAX_CHANNELS * AVRESAMPLE_MAX_CHANNELS];
  if (!avr || avr->swr)
    return AVERROR(EINVAL);
  in_channels = av_get_channel_layout_nb_channels(avr->in_channel_layout);
  out_channels = av_get_channel_layout_nb_channels(avr->out_channel_layout);
  if (!in_channels || !out_channels || in_channels > AVRESAMPLE_MAX_CHANNELS ||
      out_channels > AVRESAMPLE_MAX_CHANNELS ||
      (avr->map_layout && avr->map_layout != (uint64_t)avr->in_channel_layout) ||
      (avr->matrix && (avr->matrix_in != (uint64_t)avr->in_channel_layout ||
                       avr->matrix_out != (uint64_t)avr->out_channel_layout)))
    return AVERROR(EINVAL);
  avr->swr = swr_alloc_set_opts(NULL, avr->out_channel_layout, avr->out_sample_fmt,
                               avr->out_sample_rate, avr->in_channel_layout,
                               avr->in_sample_fmt, avr->in_sample_rate, 0, NULL);
  if (!avr->swr)
    return AVERROR(ENOMEM);
  ret = swr_init(avr->swr);
  if (ret < 0)
    goto fail;
  cats_swr_force_resampling(avr->swr, avr->force_resampling);
  ret = cats_swr_set_filter(avr->swr, avr->filter_size, avr->phase_shift, avr->linear_interp,
                            avr->cutoff, avr->filter_type, avr->kaiser_beta);
  if (ret < 0)
    goto fail;
  if (avr->map_layout) {
    ret = cats_swr_set_channel_map(avr->swr, avr->channel_map);
    if (ret < 0)
      goto fail;
  }
  if (avr->matrix || avr->in_channel_layout != avr->out_channel_layout) {
    if (!avr->matrix) {
      ret = avresample_build_matrix(avr->in_channel_layout, avr->out_channel_layout,
                                    avr->center_mix_level, avr->surround_mix_level, avr->lfe_mix_level,
                                    avr->normalize_mix_level, defaults, in_channels, avr->matrix_encoding);
      if (ret < 0)
        goto fail;
    }
    ret = cats_swr_set_matrix(avr->swr, avr->matrix ? avr->matrix : defaults, in_channels);
    if (ret < 0)
      goto fail;
  }
  avr->open_in = avr->in_channel_layout;
  avr->open_out = avr->out_channel_layout;
  avr->in_stride = av_get_bytes_per_sample(avr->in_sample_fmt) *
                   (av_sample_fmt_is_planar(avr->in_sample_fmt) ? 1 : in_channels);
  avr->out_stride = av_get_bytes_per_sample(avr->out_sample_fmt) *
                    (av_sample_fmt_is_planar(avr->out_sample_fmt) ? 1 : out_channels);
  return 0;

fail:
  swr_free(&avr->swr);
  return ret;
}

int avresample_is_open(AVAudioResampleContext *avr)
{
  return avr && avr->swr;
}

void avresample_close(AVAudioResampleContext *avr)
{
  if (avr) {
    swr_free(&avr->swr);
    av_freep(&avr->matrix);
    avr->map_layout = 0;
  }
}

void avresample_free(AVAudioResampleContext **avr)
{
  if (avr && *avr) {
    avresample_close(*avr);
    av_freep(avr);
  }
}

int avresample_convert(AVAudioResampleContext *avr, uint8_t **output, int out_plane_size,
                       int out_samples, uint8_t **input, int in_plane_size, int in_samples)
{
  if (!avresample_is_open(avr) || in_samples < 0 || out_samples < 0 ||
      in_plane_size < 0 || out_plane_size < 0)
    return AVERROR(EINVAL);
  if (!input)
    in_samples = 0;
  if (!output)
    out_samples = 0;
  if ((in_plane_size && in_samples > in_plane_size / avr->in_stride) ||
      (out_plane_size && out_samples > out_plane_size / avr->out_stride))
    return AVERROR(EINVAL);
  return swr_convert(avr->swr, output, out_samples, (const uint8_t **)input, in_samples);
}

int avresample_get_delay(AVAudioResampleContext *avr)
{
  return avr ? cats_swr_input_delay(avr->swr) : 0;
}

int avresample_available(AVAudioResampleContext *avr)
{
  return avr ? cats_swr_available(avr->swr) : 0;
}

int avresample_read(AVAudioResampleContext *avr, uint8_t **output, int nb_samples)
{
  return avresample_is_open(avr) ? cats_swr_read(avr->swr, output, nb_samples) : AVERROR(EINVAL);
}
