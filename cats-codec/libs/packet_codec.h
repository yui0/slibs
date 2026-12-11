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

/* AV1: packets are temporal units (OBUs); the av1C record, when present, is passed as config. cats_packet_av1_decode
 * returns CATS_OK with a picture, 1 when the packet shows no frame, or an error. */
struct cats_av1_decoder;
int cats_packet_av1_open(struct cats_av1_decoder **decoder, const uint8_t *av1c, size_t length);
void cats_packet_av1_close(struct cats_av1_decoder *decoder);
int cats_packet_av1_decode(struct cats_av1_decoder *decoder, const uint8_t *data, size_t size, cats_image *image);

/* Length-prefixed intra access unit and its hvcC configuration record. */
int cats_packet_hevc_decode(const uint8_t *hvcc, size_t config_size, const uint8_t *data, size_t size,
                            cats_image *image);

typedef struct CatsAvcPacketDecoder CatsAvcPacketDecoder;
int cats_packet_avc_open(CatsAvcPacketDecoder **decoder, const uint8_t *avcc, size_t length);
int cats_packet_avc_send(CatsAvcPacketDecoder *decoder, const uint8_t *data, size_t size);
int cats_packet_avc_flush(CatsAvcPacketDecoder *decoder);
size_t cats_packet_avc_pending(const CatsAvcPacketDecoder *decoder);
int cats_packet_avc_take(CatsAvcPacketDecoder *decoder, uint8_t *dst, unsigned *width, unsigned *height);
void cats_packet_avc_dimensions(const CatsAvcPacketDecoder *decoder, unsigned *width, unsigned *height);
void cats_packet_avc_reset(CatsAvcPacketDecoder *decoder);
void cats_packet_avc_close(CatsAvcPacketDecoder *decoder);
#endif
