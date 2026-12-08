/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Source-level compatible subset of libswresample: planar and interleaved
 * sample-format conversion (U8/S16/S32/FLT/DBL), channel remix (mono <-> stereo and
 * general down/up-mix by averaging/duplicating) and linear-interpolation resampling,
 * with state kept across swr_convert() calls.
 *
 * Basic usage:
 *	#include <libswresample/swresample.h>
 *	struct SwrContext *swr = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_MONO, AV_SAMPLE_FMT_S16, 22050,
 *	                                            AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100, 0, NULL);
 *	swr_init(swr);
 *	int n = swr_convert(swr, &out, out_capacity, (const uint8_t **)&in, in_samples);
 *	n += swr_convert(swr, &out_tail, capacity_left, NULL, 0);   // flush
 *	swr_free(&swr);
 *	// link: cc app.c -Llibs -lswresample -lavutil -lm
 */
#ifndef CATS_LIBSWRESAMPLE_H
#define CATS_LIBSWRESAMPLE_H
#include "../libavutil/avutil.h"
#ifdef __cplusplus
extern "C" {
#endif

struct SwrContext;

struct SwrContext *swr_alloc(void);
struct SwrContext *swr_alloc_set_opts(struct SwrContext *s, int64_t out_ch_layout, enum AVSampleFormat out_sample_fmt,
                                      int out_sample_rate, int64_t in_ch_layout, enum AVSampleFormat in_sample_fmt,
                                      int in_sample_rate, int log_offset, void *log_ctx);
int swr_init(struct SwrContext *s);
int swr_is_initialized(struct SwrContext *s);
/* Packed audio uses plane 0. Planar audio uses one plane per channel. NULL input flushes. */
int swr_convert(struct SwrContext *s, uint8_t **out, int out_count, const uint8_t **in, int in_count);
int64_t swr_get_delay(struct SwrContext *s, int64_t base);
void swr_close(struct SwrContext *s);
void swr_free(struct SwrContext **s);
unsigned swresample_version(void);

#ifdef __cplusplus
}
#endif
#endif
