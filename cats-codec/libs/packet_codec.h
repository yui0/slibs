/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_PACKET_CODEC_H
#define CATS_PACKET_CODEC_H
#include "libcats/codec.h"

struct cats_aac_decoder;
int cats_packet_aac_open(struct cats_aac_decoder **decoder, const uint8_t *config,
                         size_t config_size, int *rate, int *channels);
void cats_packet_aac_close(struct cats_aac_decoder *decoder);
int cats_packet_aac_decode(struct cats_aac_decoder *decoder, const uint8_t *data,
                           size_t size, cats_audio *audio);

typedef struct CatsAvcPacketDecoder CatsAvcPacketDecoder;
int cats_packet_avc_open(CatsAvcPacketDecoder **decoder, const uint8_t *avcc, size_t length);
int cats_packet_avc_push(CatsAvcPacketDecoder *decoder, const uint8_t *data, size_t size, int first);
int cats_packet_avc_decode(CatsAvcPacketDecoder *decoder, size_t frames, cats_video *video);
void cats_packet_avc_reset(CatsAvcPacketDecoder *decoder);
void cats_packet_avc_close(CatsAvcPacketDecoder *decoder);
#endif
