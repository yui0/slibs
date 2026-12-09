/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_AVRESAMPLE_ABI52_H
#define CATS_AVRESAMPLE_ABI52_H

/* Layout of AVOption and AVClass in Berry Linux's LIBAVUTIL_52. */
enum {
  AV52_OPT_INT = 1, AV52_OPT_INT64 = 2, AV52_OPT_DOUBLE = 3, AV52_OPT_CONST = 128,
  AV52_OPT_AUDIO = 8
};

typedef struct {
  const char *name, *help;
  int offset, type;
  union { int64_t i64; double dbl; const char *str; AVRational q; } default_val;
  double min, max;
  int flags;
  const char *unit;
} Av52Option;

struct Av52OptionRanges;
typedef struct ResampleClass {
  const char *class_name;
  const char *(*item_name)(void *);
  const Av52Option *option;
  int version, log_level_offset_offset, parent_log_context_offset;
  void *(*child_next)(void *, void *);
  const struct ResampleClass *(*child_class_next)(const struct ResampleClass *);
  int category;
  int (*get_category)(void *);
  int (*query_ranges)(struct Av52OptionRanges **, void *, const char *, int);
} ResampleClass;

#endif
