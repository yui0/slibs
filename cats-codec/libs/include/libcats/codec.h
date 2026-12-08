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

#ifdef __cplusplus
}
#endif
#endif
