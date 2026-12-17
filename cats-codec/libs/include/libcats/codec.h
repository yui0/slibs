/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_SHARED_CODEC_H
#define CATS_SHARED_CODEC_H

/* The header-only API provides the same media types and ownership helpers. */
#include <cats_y4m.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Functions return CATS_OK or CATS_ERR_*. Release output with the corresponding
 * cats_image_free, cats_audio_free, cats_video_free or cats_free helper.
 * Each libcats_<name>.so alias resolves to libcats_media.so.2. */
#define CATS_CODEC(name, header, media, decoder, encoder) \
  int cats_shared_##name##_decode(const uint8_t *src, size_t n, cats_##media *out); \
  int cats_shared_##name##_encode(const cats_##media *in, const cats_options *opt, uint8_t **out, size_t *out_n);
#include "codecs.def"
#undef CATS_CODEC

/* Packed RGB8 or gray8, without an intermediate alpha channel. Free with cats_free. */
int cats_shared_jpeg_decode_native(const uint8_t *src, size_t n, unsigned *width, unsigned *height,
                                   unsigned *channels, uint8_t **pixels);

/* Constant-rate, intra HEVC from the first HEVC track in an MP4 file. */
int cats_shared_hevc_mov_decode(const uint8_t *src, size_t n, cats_video *out);

/* Animated AVIF (avis): all frames as one contiguous RGBA8 block of count*width*height*4 bytes plus a per-frame
 * delay in milliseconds. Release both with cats_free. */
int cats_shared_avif_anim_decode(const uint8_t *src, size_t n, unsigned *width, unsigned *height, unsigned *count,
                                 uint8_t **rgba, unsigned **delay_ms);

/* Animated JPEG XL: the callback receives an owned-by-decoder image, a millisecond delay and the loop count.
 * The image is valid until the callback returns. Still images return CATS_ERR_FORMAT. */
int cats_shared_jxl_anim_decode(const uint8_t *src, size_t n,
                                 int (*frame)(void *, const cats_image *, unsigned, unsigned), void *user);

/* Returns the embedded profile for the original sample encoding. Free it with cats_free. */
int cats_shared_jxl_read_icc(const uint8_t *src, size_t n, uint8_t **icc, size_t *icc_size, int *xyb);

#ifdef __cplusplus
}
#endif
#endif
