/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Source-level compatible subset of libswscale (written from scratch): size and packed
 * pixel-format conversion between RGBA, BGRA, RGB24, BGR24 and GRAY8.
 * Scalers: SWS_POINT = nearest, SWS_AREA = box average, everything else = bilinear.
 * Only whole frames are accepted (srcSliceY = 0, srcSliceH = source height).
 *
 * Basic usage:
 *	#include <libswscale/swscale.h>
 *	struct SwsContext *sws = sws_getContext(w, h, AV_PIX_FMT_RGBA, 320, 240, AV_PIX_FMT_RGB24, SWS_BILINEAR, NULL, NULL, NULL);
 *	sws_scale(sws, (const uint8_t *const *)src->data, src->linesize, 0, h, dst->data, dst->linesize);
 *	sws_freeContext(sws);
 *	// link: cc app.c -Llibs -lswscale -lavutil -lm
 */
#ifndef CATS_LIBSWSCALE_H
#define CATS_LIBSWSCALE_H
#include "../libavutil/avutil.h"
#ifdef __cplusplus
extern "C" {
#endif

#define SWS_FAST_BILINEAR 1
#define SWS_BILINEAR 2
#define SWS_BICUBIC 4
#define SWS_POINT 0x10
#define SWS_AREA 0x20
#define SWS_LANCZOS 0x200

struct SwsContext;
typedef struct SwsFilter SwsFilter;

struct SwsContext *sws_getContext(int srcW, int srcH, enum AVPixelFormat srcFormat,
                                  int dstW, int dstH, enum AVPixelFormat dstFormat,
                                  int flags, SwsFilter *srcFilter, SwsFilter *dstFilter, const double *param);
struct SwsContext *sws_getCachedContext(struct SwsContext *context, int srcW, int srcH, enum AVPixelFormat srcFormat,
                                        int dstW, int dstH, enum AVPixelFormat dstFormat,
                                        int flags, SwsFilter *srcFilter, SwsFilter *dstFilter, const double *param);
int sws_scale(struct SwsContext *c, const uint8_t *const srcSlice[], const int srcStride[], int srcSliceY, int srcSliceH,
              uint8_t *const dst[], const int dstStride[]);
void sws_freeContext(struct SwsContext *swsContext);
int sws_isSupportedInput(enum AVPixelFormat pix_fmt);
int sws_isSupportedOutput(enum AVPixelFormat pix_fmt);
unsigned swscale_version(void);

#ifdef __cplusplus
}
#endif
#endif
