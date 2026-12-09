/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_SNDFILE_ABI_H
#define CATS_SNDFILE_ABI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int64_t sf_count_t;
typedef struct sf_private_tag SNDFILE;
typedef struct SF_INFO {
  sf_count_t frames;
  int samplerate, channels, format, sections, seekable;
} SF_INFO;

enum {
  SFM_READ = 16,
  SF_ERR_MALFORMED_FILE = 3,
  SF_ERR_NO_ERROR = 0,
  SF_ERR_SYSTEM = 2,
  SF_ERR_UNRECOGNISED_FORMAT = 1,
  SF_ERR_UNSUPPORTED_ENCODING = 4,
  SF_FORMAT_ALAW = 17,
  SF_FORMAT_DOUBLE = 7,
  SF_FORMAT_FLOAT = 6,
  SF_FORMAT_PCM_16 = 2,
  SF_FORMAT_PCM_24 = 3,
  SF_FORMAT_PCM_32 = 4,
  SF_FORMAT_PCM_U8 = 5,
  SF_FORMAT_RF64 = 2228224,
  SF_FORMAT_ULAW = 16,
  SF_FORMAT_WAV = 65536,
};

SNDFILE *sf_open(const char *path, int mode, SF_INFO *info);
int sf_close(SNDFILE *snd);
int sf_error(SNDFILE *snd);
const char *sf_error_number(int error);
const char *sf_strerror(SNDFILE *snd);
sf_count_t sf_seek(SNDFILE *snd, sf_count_t frames, int whence);
sf_count_t sf_readf_float(SNDFILE *snd, float *out, sf_count_t frames);

#ifdef __cplusplus
}
#endif
#endif
