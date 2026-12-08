/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBAVFILTER_H
#define CATS_LIBAVFILTER_H
#include "../libavutil/opt.h"
#include "version.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AVFilter {
  const char *name;
  const char *description;
  enum AVMediaType type;
} AVFilter;

typedef struct AVFilterContext AVFilterContext;
typedef struct AVFilterGraph AVFilterGraph;

typedef struct AVFilterLink {
  AVFilterContext *src, *dst;
  enum AVMediaType type;
  int w, h, format;
  AVRational time_base, sample_aspect_ratio, frame_rate;
  int sample_rate, channels;
  uint64_t channel_layout;
} AVFilterLink;

struct AVFilterContext {
  const AVClass *av_class;
  const AVFilter *filter;
  char *name;
  AVFilterGraph *graph;
  AVFilterLink **inputs, **outputs;
  unsigned nb_inputs, nb_outputs;
  void *priv;
};

struct AVFilterGraph {
  const AVClass *av_class;
  AVFilterContext **filters;
  unsigned nb_filters;
  int configured, disable_auto_convert;
};

typedef struct AVFilterInOut {
  char *name;
  AVFilterContext *filter_ctx;
  int pad_idx;
  struct AVFilterInOut *next;
} AVFilterInOut;

enum { AVFILTER_AUTO_CONVERT_ALL = 0, AVFILTER_AUTO_CONVERT_NONE = -1 };

unsigned avfilter_version(void);
const char *avfilter_configuration(void);
const char *avfilter_license(void);
void avfilter_register_all(void);
const AVFilter *avfilter_get_by_name(const char *name);
const AVFilter *avfilter_next(const AVFilter *prev);
const AVFilter *av_filter_iterate(void **opaque);

AVFilterGraph *avfilter_graph_alloc(void);
void avfilter_graph_free(AVFilterGraph **graph);
AVFilterContext *avfilter_graph_alloc_filter(AVFilterGraph *graph, const AVFilter *filter, const char *name);
AVFilterContext *avfilter_graph_get_filter(AVFilterGraph *graph, const char *name);
int avfilter_graph_create_filter(AVFilterContext **ctx, const AVFilter *filter, const char *name,
                                 const char *args, void *opaque, AVFilterGraph *graph);
int avfilter_init_str(AVFilterContext *ctx, const char *args);
void avfilter_free(AVFilterContext *ctx);
int avfilter_link(AVFilterContext *src, unsigned srcpad, AVFilterContext *dst, unsigned dstpad);
void avfilter_graph_set_auto_convert(AVFilterGraph *graph, unsigned flags);
int avfilter_graph_config(AVFilterGraph *graph, void *log_ctx);
AVFilterInOut *avfilter_inout_alloc(void);
void avfilter_inout_free(AVFilterInOut **inout);
int avfilter_graph_parse_ptr(AVFilterGraph *graph, const char *filters, AVFilterInOut **inputs,
                             AVFilterInOut **outputs, void *log_ctx);
int avfilter_graph_parse(AVFilterGraph *graph, const char *filters, AVFilterInOut *inputs,
                         AVFilterInOut *outputs, void *log_ctx);
int avfilter_graph_parse2(AVFilterGraph *graph, const char *filters, AVFilterInOut **inputs,
                          AVFilterInOut **outputs);

#ifdef __cplusplus
}
#endif
#endif
