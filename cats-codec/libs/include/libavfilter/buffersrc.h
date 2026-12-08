/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBAVFILTER_BUFFERSRC_H
#define CATS_LIBAVFILTER_BUFFERSRC_H
#include "avfilter.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
  AV_BUFFERSRC_FLAG_NO_CHECK_FORMAT = 1,
  AV_BUFFERSRC_FLAG_NO_COPY = 2,
  AV_BUFFERSRC_FLAG_PUSH = 4,
  AV_BUFFERSRC_FLAG_KEEP_REF = 8
};
int av_buffersrc_add_frame_flags(AVFilterContext *ctx, AVFrame *frame, int flags);
int av_buffersrc_add_frame(AVFilterContext *ctx, AVFrame *frame);
int av_buffersrc_write_frame(AVFilterContext *ctx, const AVFrame *frame);
int av_buffersrc_close(AVFilterContext *ctx, int64_t pts, unsigned flags);
unsigned av_buffersrc_get_nb_failed_requests(AVFilterContext *ctx);

#ifdef __cplusplus
}
#endif
#endif
