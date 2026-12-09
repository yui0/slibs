/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Opus custom (CELT) modes. The CATS library links these entry points so that
 * programs using them load, but creating a mode reports OPUS_UNIMPLEMENTED.
 */
#ifndef CATS_OPUS_CUSTOM_H
#define CATS_OPUS_CUSTOM_H

#include "opus.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpusCustomEncoder OpusCustomEncoder;
typedef struct OpusCustomDecoder OpusCustomDecoder;
typedef struct OpusCustomMode OpusCustomMode;

OpusCustomMode *opus_custom_mode_create(opus_int32 Fs, int frame_size, int *error);
void opus_custom_mode_destroy(OpusCustomMode *mode);
OpusCustomEncoder *opus_custom_encoder_create(const OpusCustomMode *mode, int channels, int *error);
void opus_custom_encoder_destroy(OpusCustomEncoder *st);
int opus_custom_encode_float(OpusCustomEncoder *st, const float *pcm, int frame_size,
                             unsigned char *compressed, int max_compressed_bytes);
int opus_custom_encoder_ctl(OpusCustomEncoder *st, int request, ...);
OpusCustomDecoder *opus_custom_decoder_create(const OpusCustomMode *mode, int channels, int *error);
void opus_custom_decoder_destroy(OpusCustomDecoder *st);
int opus_custom_decode_float(OpusCustomDecoder *st, const unsigned char *data, int len, float *pcm,
                             int frame_size);

#ifdef __cplusplus
}
#endif

#endif
