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
 * library directory. Playback supports native-endian signed 16-bit or float PCM.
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
enum { MPG123_MONO = 1, MPG123_STEREO = 2, MPG123_ENC_SIGNED_16 = 0xd0, MPG123_ENC_FLOAT_32 = 0x200 };
enum { MPG123_FLAGS = 1, MPG123_ADD_FLAGS = 2, MPG123_REMOVE_FLAGS = 13 };
enum {
  MPG123_QUIET = 0x20, MPG123_GAPLESS = 0x40, MPG123_NO_RESYNC = 0x80,
  MPG123_FORCE_FLOAT = 0x400, MPG123_SKIP_ID3V2 = 0x2000,
  MPG123_AUTO_RESAMPLE = 0x8000, MPG123_NO_PEEK_END = 0x20000,
  MPG123_NO_FRANKENSTEIN = 0x1000000
};

struct mpg123_frameinfo2 {
  int version, layer;
  long rate;
  int mode, mode_ext, framesize, flags, emphasis, bitrate, abr_rate, vbr;
};

typedef struct {
  char tag[3], title[30], artist[30], album[30], year[4], comment[30];
  unsigned char genre;
} mpg123_id3v1;
typedef struct mpg123_id3v2 mpg123_id3v2;

int mpg123_init(void);
void mpg123_exit(void);
mpg123_handle *mpg123_new(const char *decoder, int *error);
void mpg123_delete(mpg123_handle *handle);
int mpg123_open(mpg123_handle *handle, const char *path);
int mpg123_close(mpg123_handle *handle);
int mpg123_replace_reader_handle(mpg123_handle *handle, ssize_t (*read_cb)(void *, void *, size_t),
    off_t (*seek_cb)(void *, off_t, int), void (*cleanup)(void *));
int mpg123_open_handle(mpg123_handle *handle, void *io);
int mpg123_param2(mpg123_handle *handle, int type, long value, double fvalue);
int mpg123_format(mpg123_handle *handle, long rate, int channels, int encodings);
int mpg123_info2(mpg123_handle *handle, struct mpg123_frameinfo2 *info);
int mpg123_id3(mpg123_handle *handle, mpg123_id3v1 **v1, mpg123_id3v2 **v2);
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
