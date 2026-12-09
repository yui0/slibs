/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_AVFORMAT_INTERNAL_H
#define CATS_AVFORMAT_INTERNAL_H
#include "libavformat/avformat.h"

extern const AVInputFormat cats_wav_demuxer;
int cats_wav_open(AVFormatContext *ctx);

extern const AVInputFormat cats_mov_demuxer;
extern const AVOutputFormat cats_mp4_muxer;
int cats_mov_open(AVFormatContext *ctx, uint8_t *data, size_t size);
int cats_mov_open_seekable(AVFormatContext *ctx);

void cats_register_device_formats(const AVInputFormat *input, const AVOutputFormat *output);
#endif
