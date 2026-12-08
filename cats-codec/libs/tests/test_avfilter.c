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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libavfilter/buffersink.h"
#include "libavfilter/buffersrc.h"

#define CHECK(test) do { \
  if (!(test)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); \
    exit(1); \
  } \
} while (0)

static AVFilterContext *make_filter(AVFilterGraph *graph, const char *type,
                                   const char *name, const char *args)
{
  AVFilterContext *ctx = NULL;
  CHECK(avfilter_graph_create_filter(&ctx, avfilter_get_by_name(type), name, args, NULL, graph) == 0);
  return ctx;
}

static AVFilterInOut *make_endpoint(AVFilterContext *ctx, const char *name)
{
  AVFilterInOut *pad = avfilter_inout_alloc();
  CHECK(pad);
  pad->name = av_strdup(name);
  CHECK(pad->name);
  pad->filter_ctx = ctx;
  return pad;
}

static void test_video(void)
{
  AVFilterGraph *graph = avfilter_graph_alloc();
  AVFilterContext *source, *sink;
  AVFilterInOut *input, *output;
  AVFrame *frame = av_frame_alloc(), *result = av_frame_alloc();
  uint8_t pixels[] = {10, 20, 30, 40, 50, 60};
  CHECK(graph && frame && result);
  source = make_filter(graph, "buffer", "source", "video_size=3x2:pix_fmt=gray:time_base=1/30:frame_rate=30/1");
  sink = make_filter(graph, "buffersink", "sink", NULL);
  CHECK(avfilter_graph_get_filter(graph, "sink") == sink);
  input = make_endpoint(sink, "out");
  output = make_endpoint(source, "in");
  CHECK(avfilter_graph_parse_ptr(graph, "[in]hflip,unknown[out]", &input, &output, NULL) == AVERROR_FILTER_NOT_FOUND);
  CHECK(graph->nb_filters == 2 && input && output && !source->outputs[0] && !sink->inputs[0]);
  CHECK(!avfilter_graph_parse_ptr(graph, "[in]crop=2:2:1:0,hflip,vflip,scale=4:2:flags=neighbor,format=rgb24[out]",
                                 &input, &output, NULL));
  CHECK(!input && !output && !avfilter_graph_config(graph, NULL));
  CHECK(av_buffersink_get_w(sink) == 4 && av_buffersink_get_h(sink) == 2 &&
        av_buffersink_get_format(sink) == AV_PIX_FMT_RGB24 &&
        av_buffersink_get_time_base(sink).den == 30 && av_buffersink_get_frame_rate(sink).num == 30);
  CHECK(av_buffersink_get_frame_flags(sink, result, AV_BUFFERSINK_FLAG_NO_REQUEST) == AVERROR(EAGAIN));
  CHECK(!av_buffersrc_get_nb_failed_requests(source));
  CHECK(av_buffersink_get_frame(sink, result) == AVERROR(EAGAIN) && av_buffersrc_get_nb_failed_requests(source) == 1);

  frame->width = 3;
  frame->height = 2;
  frame->format = AV_PIX_FMT_GRAY8;
  frame->pts = 20;
  CHECK(!av_frame_get_buffer(frame, 0));
  memcpy(frame->data[0], pixels, sizeof pixels);
  CHECK(!av_buffersrc_write_frame(source, frame) && frame->data[0] && !av_buffersrc_get_nb_failed_requests(source));
  frame->pts++;
  CHECK(!av_buffersrc_add_frame(source, frame) && !frame->data[0]);
  CHECK(!av_buffersrc_close(source, AV_NOPTS_VALUE, 0));

  CHECK(!av_buffersink_get_frame_flags(sink, result, AV_BUFFERSINK_FLAG_PEEK));
  CHECK(result->pts == 20 && result->data[0][0] == 60 && result->data[0][5] == 60 &&
        result->data[0][6] == 50 && result->data[0][11] == 50 &&
        result->data[0][result->linesize[0]] == 30 && result->data[0][result->linesize[0] + 6] == 20);
  result->data[0][0] = 0;
  CHECK(!av_buffersink_get_frame(sink, result) && result->pts == 20 && result->data[0][0] == 60);
  CHECK(!av_buffersink_get_frame(sink, result) && result->pts == 21);
  CHECK(av_buffersink_get_frame(sink, result) == AVERROR_EOF);
  av_frame_free(&frame);
  av_frame_free(&result);
  avfilter_graph_free(&graph);
}

static void test_audio(void)
{
  AVFilterGraph *graph = avfilter_graph_alloc();
  AVFilterContext *source, *sink;
  AVFilterInOut *input = NULL, *output = NULL;
  AVFrame *frame = av_frame_alloc(), *result = av_frame_alloc();
  const int16_t expected[] = {200, 300, 400, 500, 600, 600};
  int offset = 0;
  CHECK(graph && frame && result);
  CHECK(!avfilter_graph_parse2(graph,
        "abuffer@source=sample_rate=24000:sample_fmt=s16p:channel_layout=stereo,"
        "volume=2,aresample=48000,aformat=sample_fmts=s16:channel_layouts=mono,abuffersink@sink",
        &input, &output));
  CHECK(!input && !output && !avfilter_graph_config(graph, NULL));
  source = avfilter_graph_get_filter(graph, "source");
  sink = avfilter_graph_get_filter(graph, "sink");
  CHECK(av_buffersink_get_format(sink) == AV_SAMPLE_FMT_S16 &&
        av_buffersink_get_sample_rate(sink) == 48000 &&
        av_buffersink_get_channel_layout(sink) == AV_CH_LAYOUT_MONO);
  for (int i = 0; i < 3; i++) {
    int16_t left = (int16_t)(200 + i * 200), right = 0;
    frame->format = AV_SAMPLE_FMT_S16P;
    frame->channel_layout = AV_CH_LAYOUT_STEREO;
    frame->sample_rate = 24000;
    frame->nb_samples = 1;
    frame->pts = 3 + i;
    CHECK(!av_frame_get_buffer(frame, 0) && frame->channels == 2);
    memcpy(frame->data[0], &left, sizeof left);
    memcpy(frame->data[1], &right, sizeof right);
    CHECK(!av_buffersrc_add_frame(source, frame));
  }
  CHECK(!av_buffersrc_add_frame(source, NULL));
  CHECK(av_buffersrc_write_frame(source, frame) == AVERROR_EOF);
  int ret;
  while ((ret = av_buffersink_get_frame(sink, result)) >= 0) {
    CHECK(result->pts == 6 + offset && result->sample_rate == 48000 && result->channels == 1);
    CHECK(result->nb_samples <= 6 - offset);
    CHECK(!memcmp(result->data[0], expected + offset, (size_t)result->nb_samples * sizeof(*expected)));
    offset += result->nb_samples;
  }
  CHECK(ret == AVERROR_EOF && offset == 6);
  av_frame_free(&frame);
  av_frame_free(&result);
  avfilter_graph_free(&graph);
}

static void test_invalid_scale(void)
{
  AVFilterGraph *graph = avfilter_graph_alloc();
  AVFilterInOut *input = NULL, *output = NULL;
  AVFrame *frame = av_frame_alloc();
  CHECK(graph && frame);
  CHECK(!avfilter_graph_parse2(graph,
        "buffer=video_size=2x2:pix_fmt=rgba,scale=2147483647:2147483647,buffersink",
        &input, &output));
  CHECK(avfilter_graph_config(graph, NULL) == AVERROR(EINVAL));
  CHECK(av_image_get_buffer_size(AV_PIX_FMT_RGBA, INT_MAX, INT_MAX, 32) == AVERROR(EINVAL));
  av_frame_free(&frame);
  avfilter_graph_free(&graph);
}

int main(void)
{
  test_video();
  test_audio();
  test_invalid_scale();
  puts("libavfilter video, audio and graph validation OK");
  return 0;
}
