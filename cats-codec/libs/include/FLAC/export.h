/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libFLAC / libFLAC++ compatible declarations: FLAC/export.h
 * Only the interface (types, constants, prototypes) is declared here.
 */

#ifndef FLAC__EXPORT_H
#define FLAC__EXPORT_H

#if defined(_WIN32)

#if defined(FLAC__NO_DLL) && !(defined(DLL_EXPORT))
#define FLAC_API
#else
#ifdef FLAC_API_EXPORTS
#define	FLAC_API __declspec(dllexport)
#else
#define FLAC_API __declspec(dllimport)
#endif
#endif

#elif defined(FLAC__USE_VISIBILITY_ATTR)
#define FLAC_API __attribute__ ((visibility ("default")))

#else
#define FLAC_API

#endif

#define FLAC_API_VERSION_CURRENT 14
#define FLAC_API_VERSION_REVISION 0
#define FLAC_API_VERSION_AGE 0

#ifdef __cplusplus
extern "C" {
#endif

extern FLAC_API int FLAC_API_SUPPORTS_OGG_FLAC;

#ifdef __cplusplus
}
#endif

#endif
