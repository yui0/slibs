/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_OPUS_MULTISTREAM_ABI_H
#define CATS_OPUS_MULTISTREAM_ABI_H
#include "opus.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct OpusMSEncoder OpusMSEncoder;
typedef struct OpusMSDecoder OpusMSDecoder;

OpusMSEncoder *opus_multistream_encoder_create(opus_int32 rate, int channels, int streams,
    int coupled, const unsigned char *mapping, int application, int *error);
OpusMSEncoder *opus_multistream_surround_encoder_create(opus_int32 rate, int channels, int family,
    int *streams, int *coupled, unsigned char *mapping, int application, int *error);
void opus_multistream_encoder_destroy(OpusMSEncoder *);
int opus_multistream_encoder_ctl(OpusMSEncoder *, int request, ...);
opus_int32 opus_multistream_encode_float(OpusMSEncoder *, const float *, int frames,
    unsigned char *, opus_int32 capacity);
opus_int32 opus_multistream_encode(OpusMSEncoder *, const opus_int16 *, int frames,
    unsigned char *, opus_int32 capacity);

OpusMSDecoder *opus_multistream_decoder_create(opus_int32 rate, int channels, int streams,
    int coupled, const unsigned char *mapping, int *error);
void opus_multistream_decoder_destroy(OpusMSDecoder *);
int opus_multistream_decoder_ctl(OpusMSDecoder *, int request, ...);
int opus_multistream_decode_float(OpusMSDecoder *, const unsigned char *, opus_int32 bytes,
    float *, int capacity, int fec);
int opus_multistream_decode(OpusMSDecoder *, const unsigned char *, opus_int32 bytes,
    opus_int16 *, int capacity, int fec);

#ifdef __cplusplus
}
#endif
#endif
