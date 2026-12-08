/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBPOSTPROC_H
#define CATS_LIBPOSTPROC_H
#include <stdint.h>
#include "version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PP_QUALITY_MAX 6
#define QP_STORE_T int8_t
#define PP_FORMAT 0x08
#define PP_FORMAT_420 0x19
#define PP_FORMAT_422 0x09
#define PP_FORMAT_411 0x0a
#define PP_FORMAT_444 0x08
#define PP_CPU_CAPS_AUTO 0x00080000
#define PP_CPU_CAPS_3DNOW 0x40000000u
#define PP_CPU_CAPS_MMX 0x80000000u
#define PP_CPU_CAPS_MMX2 0x20000000u
#define PP_CPU_CAPS_ALTIVEC 0x10000000u
#define PP_PICT_TYPE_QP2 0x10

typedef void pp_context;
typedef void pp_mode;

extern const char pp_help[];
unsigned postproc_version(void);
const char *postproc_configuration(void);
const char *postproc_license(void);
pp_mode *pp_get_mode_by_name_and_quality(const char *name, int quality);
void pp_free_mode(pp_mode *mode);
pp_context *pp_get_context(int width, int height, int flags);
void pp_free_context(pp_context *context);
void pp_postprocess(const uint8_t *src[3], const int src_stride[3],
                    uint8_t *dst[3], const int dst_stride[3], int width, int height,
                    const QP_STORE_T *qp, int qp_stride, pp_mode *mode,
                    pp_context *context, int pict_type);

#ifdef __cplusplus
}
#endif
#endif
