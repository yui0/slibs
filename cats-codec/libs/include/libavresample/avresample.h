/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBAVRESAMPLE_H
#define CATS_LIBAVRESAMPLE_H
#include "../libavutil/opt.h"
#include "version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define AVRESAMPLE_MAX_CHANNELS 32

typedef struct AVAudioResampleContext AVAudioResampleContext;

enum AVMatrixEncoding {
  AV_MATRIX_ENCODING_NONE, AV_MATRIX_ENCODING_DOLBY, AV_MATRIX_ENCODING_DPLII,
  AV_MATRIX_ENCODING_DPLIIX, AV_MATRIX_ENCODING_DPLIIZ, AV_MATRIX_ENCODING_DOLBYEX,
  AV_MATRIX_ENCODING_DOLBYHEADPHONE, AV_MATRIX_ENCODING_NB
};

unsigned avresample_version(void);
const char *avresample_configuration(void);
const char *avresample_license(void);
const AVClass *avresample_get_class(void);
AVAudioResampleContext *avresample_alloc_context(void);
int avresample_open(AVAudioResampleContext *avr);
int avresample_is_open(AVAudioResampleContext *avr);
void avresample_close(AVAudioResampleContext *avr);
void avresample_free(AVAudioResampleContext **avr);
int avresample_convert(AVAudioResampleContext *avr, uint8_t **output, int out_plane_size,
                       int out_samples, uint8_t **input, int in_plane_size, int in_samples);
int avresample_build_matrix(uint64_t in_layout, uint64_t out_layout,
                            double center, double surround, double lfe, int normalize,
                            double *matrix, int stride, enum AVMatrixEncoding encoding);
int avresample_get_matrix(AVAudioResampleContext *avr, double *matrix, int stride);
int avresample_set_matrix(AVAudioResampleContext *avr, const double *matrix, int stride);
int avresample_set_channel_mapping(AVAudioResampleContext *avr, const int *map);
int avresample_set_compensation(AVAudioResampleContext *avr, int sample_delta, int distance);
int avresample_get_delay(AVAudioResampleContext *avr);
int avresample_available(AVAudioResampleContext *avr);
int avresample_read(AVAudioResampleContext *avr, uint8_t **output, int nb_samples);

#ifdef __cplusplus
}
#endif
#endif
