/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBAVUTIL_DICT_H
#define CATS_LIBAVUTIL_DICT_H
#include "avutil.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AVDictionaryEntry {
  char *key, *value;
} AVDictionaryEntry;

#define AV_DICT_MATCH_CASE 1
#define AV_DICT_IGNORE_SUFFIX 2
#define AV_DICT_DONT_OVERWRITE 16
#define AV_DICT_APPEND 32

AVDictionaryEntry *av_dict_get(const AVDictionary *dict, const char *key,
                               const AVDictionaryEntry *previous, int flags);
int av_dict_set(AVDictionary **dict, const char *key, const char *value, int flags);
int av_dict_set_int(AVDictionary **dict, const char *key, int64_t value, int flags);
int av_dict_count(const AVDictionary *dict);
void av_dict_free(AVDictionary **dict);

#ifdef __cplusplus
}
#endif
#endif
