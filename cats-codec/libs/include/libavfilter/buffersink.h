/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBAVFILTER_BUFFERSINK_H
#define CATS_LIBAVFILTER_BUFFERSINK_H
#include "avfilter.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AV_BUFFERSINK_FLAG_PEEK 1
#define AV_BUFFERSINK_FLAG_NO_REQUEST 2
int av_buffersink_get_frame_flags(AVFilterContext *ctx, AVFrame *frame, int flags);
int av_buffersink_get_frame(AVFilterContext *ctx, AVFrame *frame);
AVRational av_buffersink_get_time_base(const AVFilterContext *ctx);
AVRational av_buffersink_get_frame_rate(const AVFilterContext *ctx);
int av_buffersink_get_format(const AVFilterContext *ctx);
int av_buffersink_get_w(const AVFilterContext *ctx);
int av_buffersink_get_h(const AVFilterContext *ctx);
int av_buffersink_get_sample_rate(const AVFilterContext *ctx);
int av_buffersink_get_channels(const AVFilterContext *ctx);
uint64_t av_buffersink_get_channel_layout(const AVFilterContext *ctx);

#ifdef __cplusplus
}
#endif
#endif
