/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_FDK_AUDIO_ABI_H
#define CATS_FDK_AUDIO_ABI_H

/* Public types shared by the FDK AAC 2.0.3 adapter and its callers. */
typedef int INT;
typedef unsigned int UINT;
typedef signed char SCHAR;
typedef unsigned char UCHAR;
typedef short INT_PCM;
typedef long long INT64;

typedef int TRANSPORT_TYPE;
enum { TT_MP4_RAW = 0, TT_MP4_ADTS = 2, TT_MP4_LATM_MCP1 = 6, TT_MP4_LOAS = 10 };
typedef int AUDIO_OBJECT_TYPE;
enum { AOT_AAC_LC = 2 };
typedef int AUDIO_CHANNEL_TYPE;
enum { ACT_FRONT = 1 };
enum { MODE_2 = 2, CAPF_AAC_LC = 1 };
typedef int FDK_MODULE_ID;
enum { FDK_NONE = 0, FDK_AACDEC = 3, FDK_AACENC = 4, FDK_MODULE_LAST = 39 };

typedef struct LIB_INFO {
  const char *title, *build_date, *build_time;
  FDK_MODULE_ID module_id;
  INT version;
  UINT flags;
  char versionStr[32];
} LIB_INFO;

#endif
