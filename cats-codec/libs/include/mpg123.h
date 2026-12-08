/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * File decoding subset of the mpg123 API. Link with -lmpg123 using the CATS
 * library directory. Playback output is signed 16-bit native-endian PCM.
 */
#ifndef CATS_MPG123_H
#define CATS_MPG123_H

#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct mpg123_handle mpg123_handle;
enum {
  MPG123_DONE = -12, MPG123_NEW_FORMAT = -11, MPG123_NEED_MORE = -10,
  MPG123_ERR = -1, MPG123_OK = 0
};
enum { MPG123_MONO = 1, MPG123_STEREO = 2, MPG123_ENC_SIGNED_16 = 0xd0 };

int mpg123_init(void);
void mpg123_exit(void);
mpg123_handle *mpg123_new(const char *decoder, int *error);
void mpg123_delete(mpg123_handle *handle);
int mpg123_open(mpg123_handle *handle, const char *path);
int mpg123_close(mpg123_handle *handle);
int mpg123_getformat(mpg123_handle *handle, long *rate, int *channels, int *encoding);
int mpg123_read(mpg123_handle *handle, void *output, size_t capacity, size_t *done);
off_t mpg123_length(mpg123_handle *handle);
off_t mpg123_tell(mpg123_handle *handle);
off_t mpg123_seek(mpg123_handle *handle, off_t offset, int whence);
int mpg123_scan(mpg123_handle *handle);
size_t mpg123_outblock(mpg123_handle *handle);
int mpg123_encsize(int encoding);
int mpg123_errcode(mpg123_handle *handle);
const char *mpg123_strerror(mpg123_handle *handle);
const char *mpg123_plain_strerror(int error);

#ifdef __cplusplus
}
#endif
#endif
