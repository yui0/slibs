/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LAME_ABI_H
#define CATS_LAME_ABI_H

#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct lame_global_struct lame_global_flags;
typedef lame_global_flags *lame_t;
typedef enum { STEREO, JOINT_STEREO, DUAL_CHANNEL, MONO, NOT_SET, MAX_INDICATOR } MPEG_mode;
typedef enum { vbr_off, vbr_mt, vbr_rh, vbr_abr, vbr_mtrh, vbr_max_indicator,
               vbr_default = vbr_mtrh } vbr_mode;

lame_t lame_init(void);
int lame_init_params(lame_t);
int lame_close(lame_t);
const char *get_lame_version(void);
int lame_set_in_samplerate(lame_t, int);
int lame_get_in_samplerate(const lame_global_flags *);
int lame_set_out_samplerate(lame_t, int);
int lame_get_out_samplerate(const lame_global_flags *);
int lame_set_num_channels(lame_t, int);
int lame_get_num_channels(const lame_global_flags *);
int lame_set_brate(lame_t, int);
int lame_get_brate(const lame_global_flags *);
int lame_set_quality(lame_t, int);
int lame_get_quality(const lame_global_flags *);
int lame_set_mode(lame_t, MPEG_mode);
MPEG_mode lame_get_mode(const lame_global_flags *);
int lame_set_VBR(lame_t, vbr_mode);
vbr_mode lame_get_VBR(const lame_global_flags *);
int lame_set_VBR_q(lame_t, int);
int lame_get_VBR_q(const lame_global_flags *);
int lame_set_VBR_quality(lame_t, float);
float lame_get_VBR_quality(const lame_global_flags *);
int lame_set_VBR_mean_bitrate_kbps(lame_t, int);
int lame_get_VBR_mean_bitrate_kbps(const lame_global_flags *);
int lame_set_bWriteVbrTag(lame_t, int);
int lame_get_bWriteVbrTag(const lame_global_flags *);
int lame_set_disable_reservoir(lame_t, int);
int lame_get_disable_reservoir(const lame_global_flags *);
void lame_set_write_id3tag_automatic(lame_t, int);
int lame_get_write_id3tag_automatic(const lame_global_flags *);
int lame_get_version(const lame_global_flags *);
int lame_get_framesize(const lame_global_flags *);
int lame_get_encoder_delay(const lame_global_flags *);
int lame_get_encoder_padding(const lame_global_flags *);

int lame_encode_buffer(lame_t, const short *, const short *, int, unsigned char *, int);
int lame_encode_buffer_int(lame_t, const int *, const int *, int, unsigned char *, int);
int lame_encode_buffer_float(lame_t, const float *, const float *, int, unsigned char *, int);
int lame_encode_buffer_ieee_float(lame_t, const float *, const float *, int, unsigned char *, int);
int lame_encode_buffer_ieee_double(lame_t, const double *, const double *, int, unsigned char *, int);
int lame_encode_buffer_interleaved(lame_t, short *, int, unsigned char *, int);
int lame_encode_buffer_interleaved_int(lame_t, const int *, int, unsigned char *, int);
int lame_encode_buffer_interleaved_ieee_float(lame_t, const float *, int, unsigned char *, int);
int lame_encode_buffer_interleaved_ieee_double(lame_t, const double *, int, unsigned char *, int);
int lame_encode_flush(lame_t, unsigned char *, int);
size_t lame_get_lametag_frame(const lame_global_flags *, unsigned char *, size_t);
void lame_mp3_tags_fid(lame_t, FILE *);

void id3tag_init(lame_t);
void id3tag_genre_list(void (*handler)(int, const char *, void *), void *);
void id3tag_set_title(lame_t, const char *);
void id3tag_set_artist(lame_t, const char *);
void id3tag_set_album(lame_t, const char *);
void id3tag_set_year(lame_t, const char *);
void id3tag_set_comment(lame_t, const char *);
int id3tag_set_track(lame_t, const char *);
int id3tag_set_genre(lame_t, const char *);
size_t lame_get_id3v1_tag(lame_t, unsigned char *, size_t);
size_t lame_get_id3v2_tag(lame_t, unsigned char *, size_t);

#ifdef __cplusplus
}
#endif
#endif
