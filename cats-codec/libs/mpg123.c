/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include "mpg123.h"
#include "libcats/codec.h"
#include <stdio.h>

struct mpg123_handle {
  int16_t *pcm;
  size_t bytes, position, frames;
  long rate;
  int channels, new_format;
  const char *error;
};

static int fail(mpg123_handle *h, const char *message)
{
  if (h) {
    h->error = message;
  }
  return MPG123_ERR;
}

int mpg123_init(void)
{
  return MPG123_OK;
}

void mpg123_exit(void)
{
}

mpg123_handle *mpg123_new(const char *decoder, int *error)
{
  mpg123_handle *h = NULL;
  if (!decoder || !strcmp(decoder, "generic")) {
    h = (mpg123_handle *)calloc(1, sizeof *h);
  }
  if (error) {
    *error = h ? MPG123_OK : MPG123_ERR;
  }
  return h;
}

int mpg123_close(mpg123_handle *h)
{
  if (!h) {
    return MPG123_ERR;
  }
  free(h->pcm);
  memset(h, 0, sizeof *h);
  return MPG123_OK;
}

void mpg123_delete(mpg123_handle *h)
{
  mpg123_close(h);
  free(h);
}

int mpg123_open(mpg123_handle *h, const char *path)
{
  cats_audio audio = {0};
  if (!h || !path) {
    return fail(h, "Missing handle or input path");
  }
  mpg123_close(h);
  FILE *f = fopen(path, "rb");
  if (!f) {
    return fail(h, "Cannot open MPEG audio file");
  }
  off_t length = fseeko(f, 0, SEEK_END) == 0 ? ftello(f) : -1;
  if (length <= 0 || (uintmax_t)length > SIZE_MAX || fseeko(f, 0, SEEK_SET)) {
    fclose(f);
    return fail(h, "Input must be a nonempty, seekable file");
  }
  uint8_t *data = (uint8_t *)malloc((size_t)length);
  if (!data) {
    fclose(f);
    return fail(h, "Out of memory");
  }
  size_t bytes = fread(data, 1, (size_t)length, f);
  fclose(f);
  int rc = bytes == (size_t)length ? cats_shared_mp3_decode(data, bytes, &audio) : CATS_ERR_DECODE;
  free(data);
  if (rc != CATS_OK) {
    return fail(h, rc == CATS_ERR_NOMEM ? "Out of memory" : "Cannot decode MPEG audio file");
  }
  size_t samples = audio.frames * audio.channels;
  h->pcm = (int16_t *)malloc(samples ? samples * sizeof *h->pcm : sizeof *h->pcm);
  if (!h->pcm) {
    cats_audio_free(&audio);
    return fail(h, "Out of memory");
  }
  for (size_t i = 0; i < samples; i++) {
    h->pcm[i] = (int16_t)audio.pcm[i];
  }
  h->bytes = samples * sizeof *h->pcm;
  h->frames = audio.frames;
  h->rate = audio.sample_rate;
  h->channels = (int)audio.channels;
  h->new_format = 1;
  cats_audio_free(&audio);
  return MPG123_OK;
}

int mpg123_getformat(mpg123_handle *h, long *rate, int *channels, int *encoding)
{
  if (!h || !h->pcm) {
    return fail(h, "No MPEG audio file is open");
  }
  if (rate) {
    *rate = h->rate;
  }
  if (channels) {
    *channels = h->channels;
  }
  if (encoding) {
    *encoding = MPG123_ENC_SIGNED_16;
  }
  h->new_format = 0;
  return MPG123_OK;
}

int mpg123_read(mpg123_handle *h, void *output, size_t capacity, size_t *done)
{
  if (done) {
    *done = 0;
  }
  if (!h || !h->pcm || (capacity && !output)) {
    return fail(h, "Invalid MPEG audio read");
  }
  if (h->new_format) {
    h->new_format = 0;
    return MPG123_NEW_FORMAT;
  }
  size_t available = h->bytes - h->position;
  size_t count = capacity < available ? capacity : available;
  if (count) {
    memcpy(output, (const uint8_t *)h->pcm + h->position, count);
    h->position += count;
  }
  if (done) {
    *done = count;
  }
  return count < capacity || !available ? MPG123_DONE : MPG123_OK;
}

off_t mpg123_length(mpg123_handle *h)
{
  return h && h->pcm ? (off_t)h->frames : (off_t)fail(h, "No MPEG audio file is open");
}

off_t mpg123_tell(mpg123_handle *h)
{
  return h && h->pcm ? (off_t)(h->position / (sizeof *h->pcm * h->channels))
         : (off_t)fail(h, "No MPEG audio file is open");
}

off_t mpg123_seek(mpg123_handle *h, off_t offset, int whence)
{
  off_t length = mpg123_length(h);
  if (length < 0) {
    return length;
  }
  off_t base;
  switch (whence) {
  case SEEK_SET:
    base = 0;
    break;
  case SEEK_CUR:
    base = mpg123_tell(h);
    break;
  case SEEK_END:
    base = length;
    break;
  default:
    return (off_t)fail(h, "Invalid seek origin");
  }
  if (offset < -base || offset > length - base) {
    return (off_t)fail(h, "Seek offset is outside the audio file");
  }
  off_t position = base + offset;
  h->position = (size_t)position * h->channels * sizeof *h->pcm;
  return position;
}

int mpg123_scan(mpg123_handle *h)
{
  return mpg123_length(h) < 0 ? MPG123_ERR : MPG123_OK;
}

size_t mpg123_outblock(mpg123_handle *h)
{
  return 1152u * sizeof(int16_t) * (h && h->channels ? (size_t)h->channels : 2u);
}

int mpg123_encsize(int encoding)
{
  return encoding == MPG123_ENC_SIGNED_16 ? (int)sizeof(int16_t) : 0;
}

int mpg123_errcode(mpg123_handle *h)
{
  return !h || h->error ? MPG123_ERR : MPG123_OK;
}

const char *mpg123_plain_strerror(int error)
{
  switch (error) {
  case MPG123_OK:
    return "No error";
  case MPG123_DONE:
    return "End of audio file";
  case MPG123_NEW_FORMAT:
    return "New PCM output format";
  case MPG123_NEED_MORE:
    return "More input required";
  default:
    return "MPEG audio error";
  }
}

const char *mpg123_strerror(mpg123_handle *h)
{
  return h && h->error ? h->error : mpg123_plain_strerror(mpg123_errcode(h));
}
