/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBAVUTIL_OPT_H
#define CATS_LIBAVUTIL_OPT_H
#include "avutil.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AVOption {
  const char *name;
  size_t offset;
  int64_t min, max;
} AVOption;

typedef struct AVClass {
  const char *class_name;
  const AVOption *option;
} AVClass;

int av_opt_set_int(void *obj, const char *name, int64_t value, int search_flags);
int av_opt_get_int(void *obj, const char *name, int search_flags, int64_t *value);
int av_opt_set_sample_fmt(void *obj, const char *name, enum AVSampleFormat fmt, int search_flags);

#ifdef __cplusplus
}
#endif
#endif
