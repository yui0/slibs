/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "libavfilter/buffersink.h"
#include "libavfilter/buffersrc.h"
#include "libswresample/swresample.h"
#include "libswscale/swscale.h"

enum FilterId {
  V_SOURCE, A_SOURCE, V_SINK, A_SINK, V_NULL, A_NULL,
  V_SCALE, V_FORMAT, V_CROP, V_HFLIP, V_VFLIP, A_VOLUME, A_FORMAT, A_RESAMPLE
};

static const AVFilter registry[] = {
  [V_SOURCE] = {"buffer", "Video frame input", AVMEDIA_TYPE_VIDEO},
  [A_SOURCE] = {"abuffer", "Audio frame input", AVMEDIA_TYPE_AUDIO},
  [V_SINK] = {"buffersink", "Video frame output", AVMEDIA_TYPE_VIDEO},
  [A_SINK] = {"abuffersink", "Audio frame output", AVMEDIA_TYPE_AUDIO},
  [V_NULL] = {"null", "Pass video through", AVMEDIA_TYPE_VIDEO},
  [A_NULL] = {"anull", "Pass audio through", AVMEDIA_TYPE_AUDIO},
  [V_SCALE] = {"scale", "Scale packed video", AVMEDIA_TYPE_VIDEO},
  [V_FORMAT] = {"format", "Convert the pixel format", AVMEDIA_TYPE_VIDEO},
  [V_CROP] = {"crop", "Crop a video rectangle", AVMEDIA_TYPE_VIDEO},
  [V_HFLIP] = {"hflip", "Flip video horizontally", AVMEDIA_TYPE_VIDEO},
  [V_VFLIP] = {"vflip", "Flip video vertically", AVMEDIA_TYPE_VIDEO},
  [A_VOLUME] = {"volume", "Adjust audio gain", AVMEDIA_TYPE_AUDIO},
  [A_FORMAT] = {"aformat", "Convert the audio format", AVMEDIA_TYPE_AUDIO},
  [A_RESAMPLE] = {"aresample", "Resample audio", AVMEDIA_TYPE_AUDIO}
};
#define FILTER_COUNT (sizeof(registry) / sizeof(*registry))

typedef struct FrameNode {
  AVFrame *frame;
  struct FrameNode *next;
} FrameNode;

typedef struct FilterState {
  enum FilterId id;
  int initialized, x, y, error, eof;
  char *args;
  AVFilterLink *input, *output;
  struct SwsContext *scaler;
  struct SwrContext *resampler;
  double gain;
  int64_t next_pts;
  unsigned failed_requests;
  FrameNode *head, *tail;
} FilterState;

static int is_source(const AVFilterContext *ctx)
{
  return ctx && !ctx->nb_inputs;
}

static int is_sink(const AVFilterContext *ctx)
{
  return ctx && !ctx->nb_outputs;
}

static int filter_index(const AVFilter *filter)
{
  for (unsigned i = 0; i < FILTER_COUNT; i++) {
    if (filter == &registry[i])
      return (int)i;
  }
  return -1;
}

unsigned avfilter_version(void)
{
  return LIBAVFILTER_VERSION_INT;
}

const char *avfilter_configuration(void)
{
  return "cats-codec";
}

const char *avfilter_license(void)
{
  return "MPL-2.0";
}

void avfilter_register_all(void)
{
  /* The registry is statically initialized. */
}

const AVFilter *avfilter_get_by_name(const char *name)
{
  for (unsigned i = 0; name && i < FILTER_COUNT; i++) {
    if (!strcmp(name, registry[i].name))
      return &registry[i];
  }
  return NULL;
}

const AVFilter *avfilter_next(const AVFilter *prev)
{
  int i = prev ? filter_index(prev) + 1 : 0;
  return ((prev && !i) || (unsigned)i >= FILTER_COUNT) ? NULL : &registry[i];
}

const AVFilter *av_filter_iterate(void **opaque)
{
  const AVFilter *filter;
  if (!opaque)
    return NULL;
  filter = avfilter_next(*opaque);
  if (filter)
    *opaque = (void *)filter;
  return filter;
}

AVFilterGraph *avfilter_graph_alloc(void)
{
  return av_mallocz(sizeof(AVFilterGraph));
}

AVFilterContext *avfilter_graph_get_filter(AVFilterGraph *graph, const char *name)
{
  if (graph && name) {
    for (unsigned i = 0; i < graph->nb_filters; i++) {
      if (!strcmp(name, graph->filters[i]->name))
        return graph->filters[i];
    }
  }
  return NULL;
}

AVFilterContext *avfilter_graph_alloc_filter(AVFilterGraph *graph, const AVFilter *filter, const char *name)
{
  int id = filter_index(filter);
  AVFilterContext *ctx, **list;
  FilterState *state;
  if (!graph || graph->configured || id < 0 ||
      (name && avfilter_graph_get_filter(graph, name)) ||
      graph->nb_filters >= INT_MAX / sizeof(*list))
    return NULL;
  ctx = av_mallocz(sizeof *ctx);
  state = av_mallocz(sizeof *state);
  if (!ctx || !state) {
    av_free(ctx);
    av_free(state);
    return NULL;
  }
  ctx->name = av_strdup(name ? name : filter->name);
  if (!ctx->name) {
    av_free(ctx);
    av_free(state);
    return NULL;
  }
  list = av_realloc(graph->filters, (graph->nb_filters + 1) * sizeof(*list));
  if (!list) {
    av_free(ctx->name);
    av_free(ctx);
    av_free(state);
    return NULL;
  }
  state->id = id;
  state->next_pts = AV_NOPTS_VALUE;
  ctx->filter = filter;
  ctx->priv = state;
  ctx->graph = graph;
  ctx->nb_inputs = id != V_SOURCE && id != A_SOURCE;
  ctx->nb_outputs = id != V_SINK && id != A_SINK;
  ctx->inputs = ctx->nb_inputs ? &state->input : NULL;
  ctx->outputs = ctx->nb_outputs ? &state->output : NULL;
  graph->filters = list;
  graph->filters[graph->nb_filters++] = ctx;
  return ctx;
}

int avfilter_init_str(AVFilterContext *ctx, const char *args)
{
  FilterState *state;
  if (!ctx)
    return AVERROR(EINVAL);
  state = ctx->priv;
  if (state->initialized)
    return AVERROR(EINVAL);
  state->args = av_strdup(args ? args : "");
  if (!state->args)
    return AVERROR(ENOMEM);
  state->initialized = 1;
  return 0;
}

int avfilter_graph_create_filter(AVFilterContext **ctx, const AVFilter *filter,
                                 const char *name, const char *args,
                                 void *opaque, AVFilterGraph *graph)
{
  int result;
  if (!ctx)
    return AVERROR(EINVAL);
  *ctx = NULL;
  if (!graph || graph->configured || filter_index(filter) < 0 ||
      (name && avfilter_graph_get_filter(graph, name)))
    return AVERROR(EINVAL);
  if (opaque)
    return AVERROR(ENOSYS);
  *ctx = avfilter_graph_alloc_filter(graph, filter, name);
  if (!*ctx)
    return AVERROR(ENOMEM);
  result = avfilter_init_str(*ctx, args);
  if (result < 0) {
    avfilter_free(*ctx);
    *ctx = NULL;
  }
  return result;
}

static void release_frame_node(FrameNode *node)
{
  av_frame_free(&node->frame);
  av_free(node);
}

static void unlink_inputs_and_outputs(AVFilterContext *ctx)
{
  if (ctx->inputs && ctx->inputs[0]) {
    AVFilterLink *link = ctx->inputs[0];
    link->src->outputs[0] = NULL;
    av_freep(&ctx->inputs[0]);
  }
  if (ctx->outputs && ctx->outputs[0]) {
    AVFilterLink *link = ctx->outputs[0];
    link->dst->inputs[0] = NULL;
    av_freep(&ctx->outputs[0]);
  }
}

void avfilter_free(AVFilterContext *ctx)
{
  AVFilterGraph *graph;
  FilterState *state;
  if (!ctx)
    return;
  graph = ctx->graph;
  state = ctx->priv;
  unlink_inputs_and_outputs(ctx);
  for (unsigned i = 0; i < graph->nb_filters; i++) {
    if (graph->filters[i] == ctx) {
      graph->nb_filters--;
      memmove(graph->filters + i, graph->filters + i + 1,
              (graph->nb_filters - i) * sizeof(*graph->filters));
      break;
    }
  }
  graph->configured = 0;
  while (state->head) {
    FrameNode *node = state->head;
    state->head = node->next;
    release_frame_node(node);
  }
  sws_freeContext(state->scaler);
  swr_free(&state->resampler);
  av_free(state->args);
  av_free(state);
  av_free(ctx->name);
  av_free(ctx);
}

void avfilter_graph_free(AVFilterGraph **graph)
{
  if (graph && *graph) {
    while ((*graph)->nb_filters)
      avfilter_free((*graph)->filters[(*graph)->nb_filters - 1]);
    av_free((*graph)->filters);
    av_freep(graph);
  }
}

int avfilter_link(AVFilterContext *src, unsigned srcpad, AVFilterContext *dst, unsigned dstpad)
{
  AVFilterLink *link;
  if (!src || !dst || src == dst || src->graph != dst->graph ||
      src->graph->configured || srcpad >= src->nb_outputs || dstpad >= dst->nb_inputs ||
      src->outputs[srcpad] || dst->inputs[dstpad] || src->filter->type != dst->filter->type)
    return AVERROR(EINVAL);
  link = av_mallocz(sizeof *link);
  if (!link)
    return AVERROR(ENOMEM);
  link->src = src;
  link->dst = dst;
  link->type = src->filter->type;
  link->format = -1;
  src->outputs[srcpad] = dst->inputs[dstpad] = link;
  return 0;
}

void avfilter_graph_set_auto_convert(AVFilterGraph *graph, unsigned flags)
{
  if (graph && !graph->configured)
    graph->disable_auto_convert = flags == (unsigned)AVFILTER_AUTO_CONVERT_NONE;
}

AVFilterInOut *avfilter_inout_alloc(void)
{
  return av_mallocz(sizeof(AVFilterInOut));
}

void avfilter_inout_free(AVFilterInOut **inout)
{
  if (inout) {
    while (*inout) {
      AVFilterInOut *node = *inout;
      *inout = node->next;
      av_free(node->name);
      av_free(node);
    }
  }
}

static char *split_token(char **rest, const char *delimiters)
{
  char *start = *rest, *end;
  if (!start)
    return NULL;
  end = start + strcspn(start, delimiters);
  *rest = *end ? end + 1 : NULL;
  *end = 0;
  return start;
}

static char *trim(char *s)
{
  char *end;
  while (isspace((unsigned char)*s))
    s++;
  end = s + strlen(s);
  while (end > s && isspace((unsigned char)end[-1]))
    *--end = 0;
  return s;
}

static int parse_endpoint(char **s, char **label)
{
  char *end;
  *s = trim(*s);
  if (**s != '[')
    return 0;
  end = strchr(*s + 1, ']');
  if (!end || end == *s + 1 || (size_t)(end - *s - 1) != strcspn(*s + 1, "[],:; "))
    return AVERROR(EINVAL);
  *end = 0;
  *label = *s + 1;
  *s = trim(end + 1);
  return 0;
}

static int bind_endpoint(AVFilterContext *ctx, const char *name, int input,
                          AVFilterInOut **existing, AVFilterInOut **open_pad)
{
  AVFilterInOut *ext = existing ? *existing : NULL;
  if (input ? !ctx->nb_inputs : !ctx->nb_outputs)
    return ext ? AVERROR(EINVAL) : 0;
  if (ext) {
    if (ext->next || ext->pad_idx != 0 || (ext->name && strcmp(ext->name, name)))
      return AVERROR(EINVAL);
    return input ? avfilter_link(ext->filter_ctx, 0, ctx, 0)
                 : avfilter_link(ctx, 0, ext->filter_ctx, 0);
  }
  *open_pad = avfilter_inout_alloc();
  if (!*open_pad)
    return AVERROR(ENOMEM);
  (*open_pad)->name = av_strdup(name);
  (*open_pad)->filter_ctx = ctx;
  return (*open_pad)->name ? 0 : AVERROR(ENOMEM);
}

int avfilter_graph_parse_ptr(AVFilterGraph *graph, const char *filters, AVFilterInOut **inputs,
                             AVFilterInOut **outputs, void *log_ctx)
{
  AVFilterContext *first = NULL, *last = NULL;
  AVFilterInOut *open_in = NULL, *open_out = NULL;
  char *copy, *rest, *token, *input_label = NULL, *output_label = NULL;
  unsigned initial_count;
  int result = AVERROR(EINVAL);
  (void)log_ctx;
  if (!graph || graph->configured || !filters || (inputs && inputs == outputs))
    return result;
  if (strchr(filters, ';'))
    return AVERROR(ENOSYS);
  copy = av_strdup(filters);
  if (!copy)
    return AVERROR(ENOMEM);
  initial_count = graph->nb_filters;
  rest = copy;
  while ((token = split_token(&rest, ","))) {
    AVFilterContext *ctx;
    const AVFilter *filter;
    char *args, *name, *label;
    token = trim(token);
    if (!first && parse_endpoint(&token, &input_label) < 0)
      goto fail;
    label = strchr(token, '[');
    if (label) {
      char *suffix = label + 1;
      char *end = strchr(suffix, ']');
      if (rest || !end || end == suffix || *trim(end + 1))
        goto fail;
      *label = *end = 0;
      output_label = suffix;
    }
    if (!*token || strchr(token, ']'))
      goto fail;
    args = strchr(token, '=');
    if (args)
      *args++ = 0;
    name = strchr(token, '@');
    if (name)
      *name++ = 0;
    filter = avfilter_get_by_name(trim(token));
    if (!filter) {
      result = AVERROR_FILTER_NOT_FOUND;
      goto fail;
    }
    result = avfilter_graph_create_filter(&ctx, filter, name, args, NULL, graph);
    if (result < 0)
      goto fail;
    if (last && (result = avfilter_link(last, 0, ctx, 0)) < 0)
      goto fail;
    if (!first)
      first = ctx;
    last = ctx;
    result = AVERROR(EINVAL);
  }
  if (!first)
    goto fail;
  result = bind_endpoint(first, input_label ? input_label : "in", 1, outputs, &open_in);
  if (result < 0)
    goto fail;
  result = bind_endpoint(last, output_label ? output_label : "out", 0, inputs, &open_out);
  if (result < 0)
    goto fail;
  if (inputs) {
    avfilter_inout_free(inputs);
    *inputs = open_in;
    open_in = NULL;
  }
  if (outputs) {
    avfilter_inout_free(outputs);
    *outputs = open_out;
    open_out = NULL;
  }
  goto done;

fail:
  while (graph->nb_filters > initial_count)
    avfilter_free(graph->filters[graph->nb_filters - 1]);
done:
  avfilter_inout_free(&open_in);
  avfilter_inout_free(&open_out);
  av_free(copy);
  return result;
}

static AVFilterInOut *copy_endpoint(const AVFilterInOut *pad)
{
  AVFilterInOut *copy;
  if (!pad)
    return NULL;
  copy = avfilter_inout_alloc();
  if (copy) {
    copy->filter_ctx = pad->filter_ctx;
    copy->pad_idx = pad->pad_idx;
    copy->name = av_strdup(pad->name);
    if (pad->name && !copy->name)
      avfilter_inout_free(&copy);
  }
  return copy;
}

int avfilter_graph_parse(AVFilterGraph *graph, const char *filters, AVFilterInOut *inputs,
                         AVFilterInOut *outputs, void *log_ctx)
{
  AVFilterInOut *in, *out;
  int ret;
  if ((inputs && inputs->next) || (outputs && outputs->next))
    return AVERROR(ENOSYS);
  in = copy_endpoint(inputs);
  out = copy_endpoint(outputs);
  ret = (inputs && !in) || (outputs && !out) ? AVERROR(ENOMEM)
        : avfilter_graph_parse_ptr(graph, filters, &in, &out, log_ctx);
  avfilter_inout_free(&in);
  avfilter_inout_free(&out);
  return ret;
}

int avfilter_graph_parse2(AVFilterGraph *graph, const char *filters, AVFilterInOut **inputs,
                          AVFilterInOut **outputs)
{
  if (!inputs || !outputs || inputs == outputs)
    return AVERROR(EINVAL);
  *inputs = *outputs = NULL;
  return avfilter_graph_parse_ptr(graph, filters, inputs, outputs, NULL);
}

static int get_number(const char *s, int min, int *out)
{
  char *end;
  long n;
  if (!s || !*s)
    return AVERROR(EINVAL);
  errno = 0;
  n = strtol(s, &end, 10);
  if (errno || *end || n < min || n > INT_MAX)
    return AVERROR(EINVAL);
  *out = (int)n;
  return 0;
}

static int get_pair(char *s, const char *separator, int min_first, int *a, int *b)
{
  char *first = split_token(&s, separator);
  return get_number(first, min_first, a) < 0 || get_number(s, 1, b) < 0 ? AVERROR(EINVAL) : 0;
}

static int pixel_format(const char *name)
{
  const char *value;
  for (int i = 0; (value = av_get_pix_fmt_name(i)); i++) {
    if (!strcmp(value, name))
      return i;
  }
  int fmt;
  if (get_number(name, 0, &fmt) == 0 && av_pix_fmt_bytes_per_pixel(fmt))
    return fmt;
  return AV_PIX_FMT_NONE;
}

static int sample_format(const char *name)
{
  for (int i = 0; i < AV_SAMPLE_FMT_NB; i++) {
    if (!strcmp(av_get_sample_fmt_name(i), name))
      return i;
  }
  return AV_SAMPLE_FMT_NONE;
}

static uint64_t channel_layout(const char *name)
{
  char *end;
  uint64_t layout;
  if (!strcmp(name, "mono"))
    return AV_CH_LAYOUT_MONO;
  if (!strcmp(name, "stereo"))
    return AV_CH_LAYOUT_STEREO;
  if (!strcmp(name, "5.1"))
    return AV_CH_LAYOUT_5POINT1;
  if (!isdigit((unsigned char)*name))
    return 0;
  errno = 0;
  layout = strtoull(name, &end, 0);
  return !errno && !*end ? layout : 0;
}

static int check_video_size(int w, int h)
{
  return w > 0 && h > 0 && (int64_t)w * h <= (INT_MAX - 64) / 4;
}

static int source_config(AVFilterLink *config, char *args, int audio)
{
  char *key;
  config->format = -1;
  config->sample_aspect_ratio = av_make_q(1, 1);
  while ((key = split_token(&args, ":"))) {
    char *value = strchr(key, '=');
    if (!value || !value[1])
      return AVERROR(EINVAL);
    *value++ = 0;
    if (!strcmp(key, "time_base")) {
      if (get_pair(value, "/", 1, &config->time_base.num, &config->time_base.den) < 0)
        return AVERROR(EINVAL);
    } else if (audio) {
      if (!strcmp(key, "sample_fmt"))
        config->format = sample_format(value);
      else if (!strcmp(key, "channel_layout")) {
        config->channel_layout = channel_layout(value);
        if (!config->channel_layout)
          return AVERROR(EINVAL);
      } else if (!strcmp(key, "sample_rate")) {
        if (get_number(value, 1, &config->sample_rate) < 0)
          return AVERROR(EINVAL);
      } else if (!strcmp(key, "channels")) {
        if (get_number(value, 1, &config->channels) < 0)
          return AVERROR(EINVAL);
      } else
        return AVERROR_OPTION_NOT_FOUND;
    } else if (!strcmp(key, "video_size")) {
      if (get_pair(value, "x", 1, &config->w, &config->h) < 0)
        return AVERROR(EINVAL);
    } else if (!strcmp(key, "pix_fmt"))
      config->format = pixel_format(value);
    else if (!strcmp(key, "pixel_aspect") || !strcmp(key, "sar")) {
      if (get_pair(value, "/", 0, &config->sample_aspect_ratio.num, &config->sample_aspect_ratio.den) < 0)
        return AVERROR(EINVAL);
    } else if (!strcmp(key, "frame_rate")) {
      if (get_pair(value, "/", 1, &config->frame_rate.num, &config->frame_rate.den) < 0)
        return AVERROR(EINVAL);
    } else
      return AVERROR_OPTION_NOT_FOUND;
  }
  if (config->format < 0)
    return AVERROR(EINVAL);
  if (!audio) {
    if (!config->time_base.den)
      config->time_base = config->frame_rate.num ? av_inv_q(config->frame_rate) : av_make_q(1, 25);
    return check_video_size(config->w, config->h) ? 0 : AVERROR(EINVAL);
  }
  if (!config->channel_layout)
    config->channel_layout = av_get_default_channel_layout(config->channels);
  if (config->channel_layout) {
    int channels = av_get_channel_layout_nb_channels(config->channel_layout);
    if (config->channels && channels != config->channels)
      return AVERROR(EINVAL);
    config->channels = channels;
  }
  if (!config->channels || config->channels > AV_NUM_DATA_POINTERS || !config->sample_rate)
    return AVERROR(EINVAL);
  if (!config->time_base.den)
    config->time_base = av_make_q(1, config->sample_rate);
  return 0;
}

static int choose_format(char *list, int (*get_format)(const char *), int current)
{
  char *value;
  int chosen = -1;
  while ((value = split_token(&list, "|"))) {
    int fmt = get_format(value);
    if (fmt >= 0 && (chosen < 0 || fmt == current))
      chosen = fmt;
  }
  return chosen;
}

static void inherit_link(AVFilterLink *link, AVFilterLink config)
{
  config.src = link->src;
  config.dst = link->dst;
  config.type = link->type;
  *link = config;
}

static int64_t proportional_size(int value, int other, int original, int divisor)
{
  int64_t rounded = av_rescale(value, other, (int64_t)original * divisor);
  return (rounded > 0 ? rounded : 1) * divisor;
}

static int configure_video(AVFilterContext *ctx, AVFilterLink *out, char *args)
{
  FilterState *state = ctx->priv;
  AVFilterLink *in = state->input;
  char *key;
  int w = 0, h = 0, x = -1, y = -1, format = in->format, flags = SWS_BILINEAR;
  if (state->id == V_FORMAT) {
    static const char prefix[] = "pix_fmts=";
    format = choose_format(!strncmp(args, prefix, sizeof(prefix) - 1) ? args + sizeof(prefix) - 1 : args,
                           pixel_format, in->format);
    if (format < 0)
      return AVERROR(EINVAL);
    if (ctx->graph->disable_auto_convert && in->format != format)
      return AVERROR(EINVAL);
  } else {
    int position = 0;
    if (!*args)
      args = NULL;
    while ((key = split_token(&args, ":"))) {
      char *value = strchr(key, '=');
      if (value)
        *value++ = 0;
      if ((value && (!strcmp(key, "w") || !strcmp(key, "width") || !strcmp(key, "out_w"))) ||
          (!value && position == 0)) {
        if (get_number(value ? value : key, state->id == V_SCALE ? -2 : 1, &w) < 0)
          return AVERROR(EINVAL);
      } else if ((value && (!strcmp(key, "h") || !strcmp(key, "height") || !strcmp(key, "out_h"))) ||
                 (!value && position == 1)) {
        if (get_number(value ? value : key, state->id == V_SCALE ? -2 : 1, &h) < 0)
          return AVERROR(EINVAL);
      } else if (state->id == V_CROP && ((!value && position == 2) || (value && !strcmp(key, "x")))) {
        if (get_number(value ? value : key, 0, &x) < 0)
          return AVERROR(EINVAL);
      } else if (state->id == V_CROP && ((!value && position == 3) || (value && !strcmp(key, "y")))) {
        if (get_number(value ? value : key, 0, &y) < 0)
          return AVERROR(EINVAL);
      } else if (state->id == V_SCALE && value && !strcmp(key, "flags")) {
        if (!strcmp(value, "neighbor"))
          flags = SWS_POINT;
        else if (!strcmp(value, "area"))
          flags = SWS_AREA;
        else if (strcmp(value, "bilinear"))
          return AVERROR(EINVAL);
      } else
        return AVERROR_OPTION_NOT_FOUND;
      if (!value)
        position++;
    }
  }
  if (state->id == V_SCALE) {
    int64_t width = w ? w : in->w, height = h ? h : in->h;
    if (width < 0 && height < 0) {
      width = in->w;
      height = in->h;
    } else if (width < 0)
      width = proportional_size((int)height, in->w, in->h, -w);
    else if (height < 0)
      height = proportional_size((int)width, in->h, in->w, -h);
    if (width > INT_MAX || height > INT_MAX || !check_video_size((int)width, (int)height))
      return AVERROR(EINVAL);
    out->w = (int)width;
    out->h = (int)height;
  } else if (state->id == V_CROP) {
    if (!w || !h || w > in->w || h > in->h || x > in->w - w || y > in->h - h)
      return AVERROR(EINVAL);
    state->x = x >= 0 ? x : (in->w - w) / 2;
    state->y = y >= 0 ? y : (in->h - h) / 2;
    out->w = w;
    out->h = h;
  }
  out->format = format;
  if (in->format != format || (state->id == V_SCALE && (in->w != out->w || in->h != out->h))) {
    state->scaler = sws_getContext(in->w, in->h, in->format, out->w, out->h, out->format,
                                   flags, NULL, NULL, NULL);
    if (!state->scaler)
      return AVERROR(ENOMEM);
  }
  return 0;
}

static int parse_gain(const char *value, double *gain)
{
  char *end;
  errno = 0;
  *gain = strtod(value, &end);
  if (errno || end == value || !isfinite(*gain))
    return AVERROR(EINVAL);
  if (!strcmp(end, "dB"))
    *gain = pow(10, *gain / 20);
  else if (*end)
    return AVERROR(EINVAL);
  return isfinite(*gain) ? 0 : AVERROR(EINVAL);
}

static int negotiate_audio(AVFilterLink *out, char *args)
{
  char *key;
  while ((key = split_token(&args, ":"))) {
    char *value = strchr(key, '=');
    if (!value)
      return AVERROR(EINVAL);
    *value++ = 0;
    if (!strcmp(key, "sample_fmts")) {
      out->format = choose_format(value, sample_format, out->format);
      if (out->format < 0)
        return AVERROR(EINVAL);
    } else if (!strcmp(key, "sample_rates")) {
      char *rate;
      int chosen = 0;
      while ((rate = split_token(&value, "|"))) {
        int v;
        if (!get_number(rate, 1, &v) && (!chosen || v == out->sample_rate))
          chosen = v;
      }
      if (!chosen)
        return AVERROR(EINVAL);
      out->sample_rate = chosen;
    } else if (!strcmp(key, "channel_layouts")) {
      char *layout;
      uint64_t chosen = 0;
      while ((layout = split_token(&value, "|"))) {
        uint64_t v = channel_layout(layout);
        if (v && (!chosen || v == out->channel_layout))
          chosen = v;
      }
      if (!chosen)
        return AVERROR(EINVAL);
      out->channels = av_get_channel_layout_nb_channels(chosen);
      out->channel_layout = chosen;
    } else
      return AVERROR_OPTION_NOT_FOUND;
  }
  return 0;
}

static int configure_audio(AVFilterContext *ctx, AVFilterLink *out, char *args)
{
  FilterState *state = ctx->priv;
  AVFilterLink *in = state->input;
  int ret;
  if (state->id == A_VOLUME) {
    static const char prefix[] = "volume=";
    return parse_gain(!strncmp(args, prefix, sizeof(prefix) - 1) ? args + sizeof(prefix) - 1 : args,
                      &state->gain);
  }
  if (!*args)
    return 0;
  if (state->id == A_RESAMPLE) {
    static const char prefix[] = "osr=";
    if (get_number(!strncmp(args, prefix, sizeof(prefix) - 1) ? args + sizeof(prefix) - 1 : args,
                   1, &out->sample_rate) < 0)
      return AVERROR(EINVAL);
  } else if ((ret = negotiate_audio(out, args)) < 0)
    return ret;
  if (out->channels > AV_NUM_DATA_POINTERS)
    return AVERROR(EINVAL);
  if (out->sample_rate == in->sample_rate && out->format == in->format &&
      out->channel_layout == in->channel_layout)
    return 0;
  if (state->id == A_FORMAT && ctx->graph->disable_auto_convert)
    return AVERROR(EINVAL);
  out->time_base = av_make_q(1, out->sample_rate);
  state->resampler = swr_alloc_set_opts(NULL, out->channel_layout, out->format, out->sample_rate,
                                        in->channel_layout, in->format, in->sample_rate, 0, NULL);
  return state->resampler ? swr_init(state->resampler) : AVERROR(ENOMEM);
}

static int configure_filter(AVFilterContext *ctx)
{
  FilterState *state = ctx->priv;
  AVFilterLink output = {0};
  char *args = av_strdup(state->args);
  int ret = 0;
  if (!args)
    return AVERROR(ENOMEM);
  if (state->input)
    output = *state->input;
  sws_freeContext(state->scaler);
  state->scaler = NULL;
  swr_free(&state->resampler);
  switch (state->id) {
  case V_SOURCE:
  case A_SOURCE:
    ret = source_config(&output, args, state->id == A_SOURCE);
    break;
  case V_SCALE:
  case V_FORMAT:
  case V_CROP:
    ret = configure_video(ctx, &output, args);
    break;
  case A_VOLUME:
  case A_FORMAT:
  case A_RESAMPLE:
    ret = configure_audio(ctx, &output, args);
    break;
  default:
    if (*args)
      ret = AVERROR_OPTION_NOT_FOUND;
    break;
  }
  if (ret >= 0 && state->output)
    inherit_link(state->output, output);
  av_free(args);
  return ret;
}

int avfilter_graph_config(AVFilterGraph *graph, void *log_ctx)
{
  unsigned count = 0;
  (void)log_ctx;
  if (!graph || !graph->nb_filters)
    return AVERROR(EINVAL);
  if (graph->configured)
    return 0;
  for (unsigned i = 0; i < graph->nb_filters; i++) {
    AVFilterContext *ctx = graph->filters[i];
    FilterState *state = ctx->priv;
    if (!state->initialized || (ctx->nb_inputs && !state->input) || (ctx->nb_outputs && !state->output))
      return AVERROR(EINVAL);
  }
  for (unsigned i = 0; i < graph->nb_filters; i++) {
    AVFilterContext *ctx = graph->filters[i];
    if (!is_source(ctx))
      continue;
    while (ctx) {
      FilterState *state = ctx->priv;
      int ret = configure_filter(ctx);
      if (ret < 0)
        return ret;
      count++;
      ctx = state->output ? state->output->dst : NULL;
    }
  }
  if (count != graph->nb_filters)
    return AVERROR(EINVAL);
  graph->configured = 1;
  return 0;
}

static uint8_t *const *audio_planes(const AVFrame *frame)
{
  return frame->extended_data ? frame->extended_data : frame->data;
}

static void copy_properties(AVFrame *out, const AVFrame *in)
{
  out->pts = in->pts;
  out->key_frame = in->key_frame;
  if (in->sample_aspect_ratio.den)
    out->sample_aspect_ratio = in->sample_aspect_ratio;
}

static int valid_frame(const AVFrame *frame, const AVFilterLink *link)
{
  if (frame->format != link->format)
    return 0;
  if (link->type == AVMEDIA_TYPE_VIDEO) {
    int width = link->w * av_pix_fmt_bytes_per_pixel(link->format);
    int64_t stride = frame->linesize[0];
    if (stride < 0)
      stride = -stride;
    return frame->width == link->w && frame->height == link->h && frame->data[0] &&
           stride >= width && stride * (link->h - 1) <= PTRDIFF_MAX - width;
  } else {
    int planar = av_sample_fmt_is_planar(link->format);
    int nplanes = planar ? link->channels : 1;
    int bytes = av_get_bytes_per_sample(link->format) * (planar ? 1 : link->channels);
    uint8_t *const *data = audio_planes(frame);
    int channels = frame->channels ? frame->channels : av_get_channel_layout_nb_channels(frame->channel_layout);
    if (frame->nb_samples <= 0 || frame->nb_samples > INT_MAX / bytes || channels != link->channels ||
        frame->sample_rate != link->sample_rate ||
        (frame->channel_layout && frame->channel_layout != link->channel_layout) ||
        frame->linesize[0] < frame->nb_samples * bytes)
      return 0;
    for (int i = 0; i < nplanes; i++) {
      if (!data[i])
        return 0;
    }
    return 1;
  }
}

static int new_frame(AVFrame **frame, const AVFilterLink *link, int samples)
{
  AVFrame *f = av_frame_alloc();
  int ret;
  if (!f)
    return AVERROR(ENOMEM);
  f->format = link->format;
  f->width = link->w;
  f->height = link->h;
  f->sample_aspect_ratio = link->sample_aspect_ratio;
  f->sample_rate = link->sample_rate;
  f->channel_layout = link->channel_layout;
  f->channels = link->channels;
  f->nb_samples = samples;
  ret = av_frame_get_buffer(f, 0);
  if (ret < 0)
    av_frame_free(&f);
  *frame = f;
  return ret;
}

static int clone_frame(AVFrame **copy, const AVFrame *frame, const AVFilterLink *link)
{
  int ret = new_frame(copy, link, frame->nb_samples);
  AVFrame *out = *copy;
  if (ret < 0)
    return ret;
  copy_properties(out, frame);
  if (link->type == AVMEDIA_TYPE_VIDEO) {
    int bytes = frame->width * av_pix_fmt_bytes_per_pixel(frame->format);
    for (int y = 0; y < frame->height; y++)
      memcpy(out->data[0] + (ptrdiff_t)y * out->linesize[0],
             frame->data[0] + (ptrdiff_t)y * frame->linesize[0], (size_t)bytes);
  } else {
    int planar = av_sample_fmt_is_planar(frame->format);
    int planes = planar ? out->channels : 1;
    int bytes = av_get_bytes_per_sample(frame->format) * (planar ? 1 : out->channels);
    uint8_t *const *data = audio_planes(frame);
    for (int c = 0; c < planes; c++)
      memcpy(out->data[c], data[c], (size_t)frame->nb_samples * bytes);
  }
  return 0;
}

static int draw_video(FilterState *state, AVFrame **frame)
{
  AVFrame *in = *frame, *out = NULL;
  int bpp = av_pix_fmt_bytes_per_pixel(in->format);
  int ret = new_frame(&out, state->output, 0);
  if (ret < 0)
    return ret;
  copy_properties(out, in);
  if (state->scaler) {
    ret = sws_scale(state->scaler, (const uint8_t *const *)in->data, in->linesize,
                    0, in->height, out->data, out->linesize);
    if (ret < 0) {
      av_frame_free(&out);
      return ret;
    }
  } else {
    for (int y = 0; y < out->height; y++) {
      int sy = state->id == V_VFLIP ? in->height - 1 - y : y + state->y;
      const uint8_t *source = in->data[0] + (ptrdiff_t)sy * in->linesize[0] + state->x * bpp;
      uint8_t *target = out->data[0] + (ptrdiff_t)y * out->linesize[0];
      if (state->id == V_HFLIP) {
        for (int x = 0; x < out->width; x++)
          memcpy(target + x * bpp, source + (out->width - 1 - x) * bpp, (size_t)bpp);
      } else
        memcpy(target, source, (size_t)out->width * bpp);
    }
  }
  av_frame_free(frame);
  *frame = out;
  return 0;
}

static double clip_sample(double value, double low, double high)
{
  if (value < low)
    return low;
  if (value > high)
    return high;
  return value;
}

static void apply_volume(AVFrame *frame, double gain)
{
  int planar = av_sample_fmt_is_planar(frame->format);
  int count = frame->nb_samples * (planar ? 1 : frame->channels);
  for (int c = 0; c < (planar ? frame->channels : 1); c++) {
    uint8_t *data = frame->data[c];
    switch (av_get_packed_sample_fmt(frame->format)) {
    case AV_SAMPLE_FMT_U8:
      for (int i = 0; i < count; i++)
        data[i] = (uint8_t)round(clip_sample((data[i] - 128) * gain + 128, 0, UINT8_MAX));
      break;
    case AV_SAMPLE_FMT_S16: {
      int16_t *p = (int16_t *)data;
      for (int i = 0; i < count; i++)
        p[i] = (int16_t)round(clip_sample(p[i] * gain, INT16_MIN, INT16_MAX));
      break;
    }
    case AV_SAMPLE_FMT_S32: {
      int32_t *p = (int32_t *)data;
      for (int i = 0; i < count; i++)
        p[i] = (int32_t)round(clip_sample(p[i] * gain, INT32_MIN, INT32_MAX));
      break;
    }
    case AV_SAMPLE_FMT_FLT: {
      float *p = (float *)data;
      for (int i = 0; i < count; i++)
        p[i] = (float)(p[i] * gain);
      break;
    }
    case AV_SAMPLE_FMT_DBL: {
      double *p = (double *)data;
      for (int i = 0; i < count; i++)
        p[i] *= gain;
      break;
    }
    default:
      break;
    }
  }
}

static int resample(FilterState *state, AVFrame **frame)
{
  AVFrame *in = *frame, *out = NULL;
  int64_t delay = swr_get_delay(state->resampler, state->input->sample_rate);
  int samples = in ? in->nb_samples : 0;
  int64_t capacity = av_rescale(delay + samples + 2,
                               state->output->sample_rate, state->input->sample_rate) + 1;
  int ret;
  if (capacity <= 0 || capacity > INT_MAX)
    return AVERROR(EINVAL);
  ret = new_frame(&out, state->output, (int)capacity);
  if (ret < 0)
    return ret;
  if (state->next_pts == AV_NOPTS_VALUE && in && in->pts != AV_NOPTS_VALUE)
    state->next_pts = av_rescale_q(in->pts, state->input->time_base, state->output->time_base);
  ret = swr_convert(state->resampler, out->data, (int)capacity,
                    in ? (const uint8_t **)audio_planes(in) : NULL, samples);
  if (ret <= 0) {
    av_frame_free(&out);
    if (ret < 0)
      return ret;
  } else {
    out->nb_samples = ret;
    out->pts = state->next_pts;
    if (state->next_pts != AV_NOPTS_VALUE)
      state->next_pts = state->next_pts <= INT64_MAX - ret ? state->next_pts + ret : AV_NOPTS_VALUE;
  }
  av_frame_free(frame);
  *frame = out;
  return 0;
}

static int enqueue_frame(FilterState *state, AVFrame **frame)
{
  FrameNode *node = av_mallocz(sizeof *node);
  if (!node)
    return AVERROR(ENOMEM);
  node->frame = *frame;
  *frame = NULL;
  if (state->tail)
    state->tail->next = node;
  else
    state->head = node;
  state->tail = node;
  return 0;
}

static int forward_frame(AVFilterLink *link, AVFrame **frame)
{
  while (*frame) {
    FilterState *state = link->dst->priv;
    int ret = 0;
    if (!state->output)
      return enqueue_frame(state, frame);
    if (state->scaler || state->id == V_CROP || state->id == V_HFLIP || state->id == V_VFLIP)
      ret = draw_video(state, frame);
    else if (state->resampler)
      ret = resample(state, frame);
    else if (state->id == A_VOLUME)
      apply_volume(*frame, state->gain);
    if (ret < 0)
      return ret;
    link = state->output;
  }
  return 0;
}

static int finish_source(FilterState *source)
{
  AVFilterLink *link = source->output;
  while (link) {
    FilterState *state = link->dst->priv;
    if (state->resampler) {
      AVFrame *tail = NULL;
      int ret = resample(state, &tail);
      if (ret >= 0 && tail)
        ret = forward_frame(state->output, &tail);
      av_frame_free(&tail);
      if (ret < 0)
        return ret;
    }
    state->eof = 1;
    link = state->output;
  }
  source->eof = 1;
  return 0;
}

static int submit_frame(AVFilterContext *ctx, const AVFrame *frame, unsigned flags)
{
  FilterState *state;
  AVFrame *work = NULL;
  int result;
  if (!is_source(ctx) || !ctx->graph->configured ||
      (flags & ~(AV_BUFFERSRC_FLAG_KEEP_REF | AV_BUFFERSRC_FLAG_PUSH |
                 AV_BUFFERSRC_FLAG_NO_COPY | AV_BUFFERSRC_FLAG_NO_CHECK_FORMAT)))
    return AVERROR(EINVAL);
  state = ctx->priv;
  if (state->error)
    return state->error;
  if (state->eof)
    return frame ? AVERROR_EOF : 0;
  if (!frame) {
    result = finish_source(state);
  } else {
    if (!valid_frame(frame, state->output))
      return AVERROR(EINVAL);
    result = clone_frame(&work, frame, state->output);
    if (result < 0)
      return result;
    result = forward_frame(state->output, &work);
    av_frame_free(&work);
  }
  state->failed_requests = 0;
  if (result < 0) {
    AVFilterLink *link = state->output;
    state->error = result;
    while (link) {
      FilterState *next = link->dst->priv;
      next->error = result;
      link = next->output;
    }
  }
  return result;
}

int av_buffersrc_add_frame_flags(AVFilterContext *ctx, AVFrame *frame, int flags)
{
  int ret = submit_frame(ctx, frame, flags);
  if (ret >= 0 && frame && frame->opaque_buf && !(flags & AV_BUFFERSRC_FLAG_KEEP_REF))
    av_frame_unref(frame);
  return ret;
}

int av_buffersrc_add_frame(AVFilterContext *ctx, AVFrame *frame)
{
  return av_buffersrc_add_frame_flags(ctx, frame, 0);
}

int av_buffersrc_write_frame(AVFilterContext *ctx, const AVFrame *frame)
{
  return submit_frame(ctx, frame, AV_BUFFERSRC_FLAG_KEEP_REF);
}

int av_buffersrc_close(AVFilterContext *ctx, int64_t pts, unsigned flags)
{
  (void)pts;
  return submit_frame(ctx, NULL, flags);
}

unsigned av_buffersrc_get_nb_failed_requests(AVFilterContext *ctx)
{
  return is_source(ctx) ? ((FilterState *)ctx->priv)->failed_requests : 0;
}

int av_buffersink_get_frame_flags(AVFilterContext *ctx, AVFrame *frame, int flags)
{
  FilterState *state;
  FrameNode *node;
  if (!is_sink(ctx) || !ctx->graph->configured || !frame ||
      (flags & ~(AV_BUFFERSINK_FLAG_NO_REQUEST | AV_BUFFERSINK_FLAG_PEEK)))
    return AVERROR(EINVAL);
  state = ctx->priv;
  node = state->head;
  if (!node) {
    if (state->error)
      return state->error;
    if (state->eof)
      return AVERROR_EOF;
    if (!(flags & AV_BUFFERSINK_FLAG_NO_REQUEST)) {
      FilterState *source = state;
      while (source->input)
        source = source->input->src->priv;
      if (source->failed_requests != UINT_MAX)
        source->failed_requests++;
    }
    return AVERROR(EAGAIN);
  }
  if (flags & AV_BUFFERSINK_FLAG_PEEK) {
    AVFrame *copy = NULL;
    int ret = clone_frame(&copy, node->frame, state->input);
    if (ret < 0)
      return ret;
    av_frame_unref(frame);
    *frame = *copy;
    av_free(copy);
  } else {
    state->head = node->next;
    if (!state->head)
      state->tail = NULL;
    av_frame_unref(frame);
    *frame = *node->frame;
    av_free(node->frame);
    av_free(node);
  }
  frame->extended_data = frame->data;
  return 0;
}

int av_buffersink_get_frame(AVFilterContext *ctx, AVFrame *frame)
{
  return av_buffersink_get_frame_flags(ctx, frame, 0);
}

static const AVFilterLink *sink_link(const AVFilterContext *ctx)
{
  return is_sink(ctx) && ctx->graph->configured ? ctx->inputs[0] : NULL;
}

#define SINK_GETTER(type, name, member, fallback) \
  type av_buffersink_get_##name(const AVFilterContext *ctx) \
  { \
    const AVFilterLink *link = sink_link(ctx); \
    return link ? link->member : fallback; \
  }

SINK_GETTER(AVRational, time_base, time_base, av_make_q(0, 1))
SINK_GETTER(AVRational, frame_rate, frame_rate, av_make_q(0, 1))
SINK_GETTER(int, format, format, -1)
SINK_GETTER(int, w, w, 0)
SINK_GETTER(int, h, h, 0)
SINK_GETTER(int, sample_rate, sample_rate, 0)
SINK_GETTER(int, channels, channels, 0)
SINK_GETTER(uint64_t, channel_layout, channel_layout, 0)
#undef SINK_GETTER
