/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_SWRESAMPLE_INTERNAL_H
#define CATS_SWRESAMPLE_INTERNAL_H
#include "libswresample/swresample.h"

int cats_swr_available(const struct SwrContext *s);
int cats_swr_read(struct SwrContext *s, uint8_t **out, int count);
int cats_swr_input_delay(const struct SwrContext *s);

int cats_swr_set_matrix(struct SwrContext *s, const double *matrix, int stride);
int cats_swr_set_channel_map(struct SwrContext *s, const int *map);
void cats_swr_force_resampling(struct SwrContext *s, int force);
int cats_swr_set_filter(struct SwrContext *s, int size, int shift, int interpolate,
                        double cutoff, int type, int beta);
int cats_swr_set_compensation(struct SwrContext *s, int delta, int distance);

#endif
