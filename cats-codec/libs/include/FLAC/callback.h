/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libFLAC / libFLAC++ compatible declarations: FLAC/callback.h
 * Only the interface (types, constants, prototypes) is declared here.
 */

#ifndef FLAC__CALLBACK_H
#define FLAC__CALLBACK_H

#include "ordinals.h"
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void* FLAC__IOHandle;

typedef size_t (*FLAC__IOCallback_Read) (void *ptr, size_t size, size_t nmemb, FLAC__IOHandle handle);

typedef size_t (*FLAC__IOCallback_Write) (const void *ptr, size_t size, size_t nmemb, FLAC__IOHandle handle);

typedef int (*FLAC__IOCallback_Seek) (FLAC__IOHandle handle, FLAC__int64 offset, int whence);

typedef FLAC__int64 (*FLAC__IOCallback_Tell) (FLAC__IOHandle handle);

typedef int (*FLAC__IOCallback_Eof) (FLAC__IOHandle handle);

typedef int (*FLAC__IOCallback_Close) (FLAC__IOHandle handle);

typedef struct {
	FLAC__IOCallback_Read read;
	FLAC__IOCallback_Write write;
	FLAC__IOCallback_Seek seek;
	FLAC__IOCallback_Tell tell;
	FLAC__IOCallback_Eof eof;
	FLAC__IOCallback_Close close;
} FLAC__IOCallbacks;

#ifdef __cplusplus
}
#endif

#endif
