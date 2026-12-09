/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_OPUS_ABI_H
#define CATS_OPUS_ABI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int16_t opus_int16;
typedef int32_t opus_int32;
typedef uint32_t opus_uint32;
typedef struct OpusEncoder OpusEncoder;
typedef struct OpusDecoder OpusDecoder;

#define OPUS_OK 0
#define OPUS_BAD_ARG -1
#define OPUS_BUFFER_TOO_SMALL -2
#define OPUS_INTERNAL_ERROR -3
#define OPUS_INVALID_PACKET -4
#define OPUS_UNIMPLEMENTED -5
#define OPUS_INVALID_STATE -6
#define OPUS_ALLOC_FAIL -7
#define OPUS_AUTO -1000
#define OPUS_BITRATE_MAX -1
#define OPUS_APPLICATION_VOIP 2048
#define OPUS_APPLICATION_AUDIO 2049
#define OPUS_APPLICATION_RESTRICTED_LOWDELAY 2051

#define OPUS_SET_BITRATE_REQUEST 4002
#define OPUS_GET_BITRATE_REQUEST 4003
#define OPUS_GET_LOOKAHEAD_REQUEST 4027
#define OPUS_RESET_STATE 4028
#define OPUS_GET_SAMPLE_RATE_REQUEST 4029
#define OPUS_SET_GAIN_REQUEST 4034
#define OPUS_GET_LAST_PACKET_DURATION_REQUEST 4039
#define OPUS_GET_GAIN_REQUEST 4045
#define OPUS_SET_BITRATE(x) OPUS_SET_BITRATE_REQUEST, (x)
#define OPUS_GET_BITRATE(x) OPUS_GET_BITRATE_REQUEST, (x)
#define OPUS_GET_LOOKAHEAD(x) OPUS_GET_LOOKAHEAD_REQUEST, (x)
#define OPUS_GET_SAMPLE_RATE(x) OPUS_GET_SAMPLE_RATE_REQUEST, (x)
#define OPUS_SET_GAIN(x) OPUS_SET_GAIN_REQUEST, (x)
#define OPUS_GET_GAIN(x) OPUS_GET_GAIN_REQUEST, (x)
#define OPUS_GET_LAST_PACKET_DURATION(x) OPUS_GET_LAST_PACKET_DURATION_REQUEST, (x)

const char *opus_get_version_string(void);
const char *opus_strerror(int error);

int opus_encoder_get_size(int channels);
int opus_encoder_init(OpusEncoder *, opus_int32 rate, int channels, int application);
OpusEncoder *opus_encoder_create(opus_int32 rate, int channels, int application, int *error);
void opus_encoder_destroy(OpusEncoder *);
int opus_encoder_ctl(OpusEncoder *, int request, ...);
opus_int32 opus_encode(OpusEncoder *, const opus_int16 *, int frames, unsigned char *, opus_int32 capacity);
opus_int32 opus_encode_float(OpusEncoder *, const float *, int frames, unsigned char *, opus_int32 capacity);

int opus_decoder_get_size(int channels);
int opus_decoder_init(OpusDecoder *, opus_int32 rate, int channels);
OpusDecoder *opus_decoder_create(opus_int32 rate, int channels, int *error);
void opus_decoder_destroy(OpusDecoder *);
int opus_decoder_ctl(OpusDecoder *, int request, ...);
int opus_decode(OpusDecoder *, const unsigned char *, opus_int32 bytes, opus_int16 *, int capacity, int fec);
int opus_decode_float(OpusDecoder *, const unsigned char *, opus_int32 bytes, float *, int capacity, int fec);
int opus_decoder_get_nb_samples(const OpusDecoder *, const unsigned char *, opus_int32 bytes);
int opus_packet_get_nb_samples(const unsigned char *, opus_int32 bytes, opus_int32 rate);
int opus_packet_get_nb_frames(const unsigned char *, opus_int32 bytes);
int opus_packet_get_nb_channels(const unsigned char *);
int opus_packet_get_samples_per_frame(const unsigned char *, opus_int32 rate);

#ifdef __cplusplus
}
#endif
#endif
