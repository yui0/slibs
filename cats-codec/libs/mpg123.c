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
#include "cats_mpeg_audio.h"
#include <stdio.h>

struct mpg123_handle {
  float *pcm;
  size_t position, frames;
  int channels, new_format, encoding;
  long flags, format_rate;
  int format_channels, format_encodings;
  struct mpg123_frameinfo2 info;
  mpg123_id3v1 id3v1;
  int has_id3v1, reader_open;
  ssize_t (*reader)(void *, void *, size_t);
  void (*cleanup)(void *);
  void *io;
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
    h = calloc(1, sizeof *h);
    if (h)
      h->flags = MPG123_GAPLESS;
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
  h->pcm = NULL;
  h->position = h->frames = 0;
  h->channels = h->new_format = h->encoding = 0;
  h->has_id3v1 = 0;
  if (h->reader_open && h->cleanup)
    h->cleanup(h->io);
  h->reader_open = 0;
  h->io = NULL;
  h->error = NULL;
  return MPG123_OK;
}

void mpg123_delete(mpg123_handle *h)
{
  mpg123_close(h);
  free(h);
}

static int output_encoding(const mpg123_handle *h, int encodings)
{
  if (encodings & MPG123_ENC_FLOAT_32 &&
      ((h->flags & MPG123_FORCE_FLOAT) || !(encodings & MPG123_ENC_SIGNED_16)))
    return MPG123_ENC_FLOAT_32;
  if ((encodings & MPG123_ENC_SIGNED_16) == MPG123_ENC_SIGNED_16)
    return MPG123_ENC_SIGNED_16;
  return 0;
}

int mpg123_format(mpg123_handle *h, long rate, int channels, int encodings)
{
  if (!h || rate <= 0 || !(channels & (MPG123_MONO | MPG123_STEREO)) || !output_encoding(h, encodings))
    return fail(h, "Unsupported MPEG audio output format");
  if (h->pcm) {
    if (h->position || h->info.rate != rate || !(channels & h->channels))
      return fail(h, "Cannot change MPEG audio format at this position");
    h->encoding = output_encoding(h, encodings);
  }
  h->format_rate = rate;
  h->format_channels = channels;
  h->format_encodings = encodings;
  return MPG123_OK;
}

int mpg123_param2(mpg123_handle *h, int type, long value, double fvalue)
{
  (void)fvalue;
  const long supported = MPG123_QUIET | MPG123_GAPLESS | MPG123_NO_RESYNC |
      MPG123_FORCE_FLOAT | MPG123_SKIP_ID3V2 | MPG123_NO_PEEK_END | MPG123_NO_FRANKENSTEIN;
  if (!h || ((type == MPG123_FLAGS || type == MPG123_ADD_FLAGS) && (value & ~supported)))
    return fail(h, "Unsupported MPEG audio flag");
  switch (type) {
  case MPG123_FLAGS: h->flags = value; break;
  case MPG123_ADD_FLAGS: h->flags |= value; break;
  case MPG123_REMOVE_FLAGS: h->flags &= ~value; break;
  default: return fail(h, "Unsupported MPEG audio parameter");
  }
  return MPG123_OK;
}

static void read_frameinfo(mpg123_handle *h, const uint8_t *data, size_t n)
{
  size_t start, end;
  if (cats_mpeg_audio__mp3_tag_bounds(data, n, &start, &end) || end - start < 4)
    return;
  const uint8_t *p = data + start;
  unsigned version = (p[1] >> 3) & 3;
  struct mpg123_frameinfo2 *info = &h->info;
  info->version = version == 3 ? 0 : version == 2 ? 1 : 2;
  info->layer = 4 - ((p[1] >> 1) & 3);
  info->mode = p[3] >> 6;
  info->mode_ext = (p[3] >> 4) & 3;
  info->emphasis = p[3] & 3;
  info->flags = (!(p[1] & 1) ? 1 : 0) | ((p[2] & 1) ? 4 : 0) |
      ((p[3] & 8) ? 2 : 0) | ((p[3] & 4) ? 8 : 0);
  cats_mpeg_audio_mp3_info mp3;
  cats_mpeg_audio_l12_info l12;
  if (!cats_mpeg_audio_mp3_header(p, end - start, &mp3)) {
    info->bitrate = mp3.bitrate / 1000;
    info->framesize = mp3.frame_bytes;
    cats_mpeg_audio_mp3_gapless_info tag;
    if (!cats_mpeg_audio_mp3_gapless_metadata(data, n, &tag) && tag.tag_bytes) {
      size_t offset = 4 + 2 * mp3.crc + (mp3.version == 3 ?
          (mp3.channels == 1 ? 17 : 32) : (mp3.channels == 1 ? 9 : 17));
      info->vbr = !memcmp(p + offset, "Xing", 4);
    }
  } else if (!cats_mpeg_audio_l12_header(p, end - start, &l12)) {
    info->bitrate = l12.bitrate / 1000;
    info->framesize = l12.frame_bytes;
  }
  if (!(h->flags & MPG123_NO_PEEK_END) && n - end == sizeof h->id3v1) {
    memcpy(&h->id3v1, data + end, sizeof h->id3v1);
    h->has_id3v1 = 1;
  }
}

int mpg123_info2(mpg123_handle *h, struct mpg123_frameinfo2 *info)
{
  if (!h || !h->pcm || !info)
    return fail(h, "No MPEG audio file is open");
  *info = h->info;
  return MPG123_OK;
}

int mpg123_id3(mpg123_handle *h, mpg123_id3v1 **v1, mpg123_id3v2 **v2)
{
  if (!h || !h->pcm)
    return fail(h, "No MPEG audio file is open");
  if (v1)
    *v1 = h->has_id3v1 ? &h->id3v1 : NULL;
  if (v2)
    *v2 = NULL;
  return MPG123_OK;
}

static int decode_input(mpg123_handle *h, ssize_t (*reader)(void *, void *, size_t), void *io)
{
  const size_t max_bytes = (size_t)1 << 28;
  size_t size = 0, capacity = 0;
  uint8_t *data = NULL;
  const char *error = NULL;
  uint8_t chunk[16384];
  for (;;) {
    ssize_t got = reader(io, chunk, sizeof chunk);
    if (!got)
      break;
    if (got < 0 || (size_t)got > sizeof chunk) {
      error = "Cannot read MPEG audio input";
      break;
    }
    if ((size_t)got > max_bytes - size) {
      error = "MPEG audio input exceeds 256 MiB";
      break;
    }
    if (size + (size_t)got > capacity) {
      size_t next = capacity ? capacity * 2 : sizeof chunk;
      uint8_t *resized = realloc(data, next);
      if (!resized) {
        error = "Out of memory";
        break;
      }
      data = resized;
      capacity = next;
    }
    memcpy(data + size, chunk, (size_t)got);
    size += (size_t)got;
  }
  size_t values;
  unsigned rate, channels;
  if (!error && cats_mpeg_audio_decode_float(data, size, (size_t)1 << 28,
      !!(h->flags & MPG123_GAPLESS), &h->pcm, &values, &rate, &channels))
    error = "Cannot decode MPEG audio input";
  if (!error && h->format_rate && (h->format_rate != (long)rate || !(h->format_channels & channels))) {
    free(h->pcm);
    h->pcm = NULL;
    error = "MPEG audio input does not match the requested format";
  }
  if (!error) {
    h->frames = values / channels;
    h->channels = (int)channels;
    h->info = (struct mpg123_frameinfo2){ .rate = rate };
    read_frameinfo(h, data, size);
    h->encoding = output_encoding(h, h->format_encodings ? h->format_encodings :
        MPG123_ENC_SIGNED_16 | MPG123_ENC_FLOAT_32);
    h->new_format = 1;
  }
  free(data);
  return error ? fail(h, error) : MPG123_OK;
}

static ssize_t read_file(void *io, void *buffer, size_t bytes)
{
  FILE *file = io;
  size_t got = fread(buffer, 1, bytes, file);
  return ferror(file) ? -1 : (ssize_t)got;
}

int mpg123_open(mpg123_handle *h, const char *path)
{
  if (!h || !path)
    return fail(h, "Missing handle or input path");
  mpg123_close(h);
  FILE *file = fopen(path, "rb");
  if (!file)
    return fail(h, "Cannot open MPEG audio file");
  int rc = decode_input(h, read_file, file);
  fclose(file);
  return rc;
}

int mpg123_replace_reader_handle(mpg123_handle *h, ssize_t (*reader)(void *, void *, size_t),
    off_t (*seek_cb)(void *, off_t, int), void (*cleanup)(void *))
{
  /* Input is buffered and PCM seeking is independent of the reader. */
  (void)seek_cb;
  if (!h)
    return MPG123_ERR;
  mpg123_close(h);
  h->reader = reader;
  h->cleanup = cleanup;
  return MPG123_OK;
}

int mpg123_open_handle(mpg123_handle *h, void *io)
{
  if (!h || !h->reader)
    return fail(h, "Missing MPEG audio reader");
  mpg123_close(h);
  h->io = io;
  h->reader_open = 1;
  int rc = decode_input(h, h->reader, io);
  if (rc != MPG123_OK) {
    const char *error = h->error;
    mpg123_close(h);
    return fail(h, error);
  }
  return MPG123_OK;
}

int mpg123_getformat(mpg123_handle *h, long *rate, int *channels, int *encoding)
{
  if (!h || !h->pcm) {
    return fail(h, "No MPEG audio file is open");
  }
  if (rate) {
    *rate = h->info.rate;
  }
  if (channels) {
    *channels = h->channels;
  }
  if (encoding) {
    *encoding = h->encoding;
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
  size_t width = (size_t)mpg123_encsize(h->encoding);
  size_t available = h->frames * h->channels * width - h->position;
  size_t count = capacity < available ? capacity : available;
  if (count) {
    if (h->encoding == MPG123_ENC_FLOAT_32) {
      memcpy(output, (const uint8_t *)h->pcm + h->position, count);
    } else {
      uint8_t *dst = output;
      size_t at = h->position;
      for (size_t left = count; left;) {
        int16_t sample = cats_mpeg_audio_float_to_s16(h->pcm[at / width]);
        size_t skip = at % width;
        size_t copy = width - skip < left ? width - skip : left;
        memcpy(dst, (const uint8_t *)&sample + skip, copy);
        dst += copy;
        at += copy;
        left -= copy;
      }
    }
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
  return h && h->pcm ? (off_t)(h->position / (mpg123_encsize(h->encoding) * h->channels))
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
  h->position = (size_t)position * h->channels * mpg123_encsize(h->encoding);
  return position;
}

int mpg123_scan(mpg123_handle *h)
{
  return mpg123_length(h) < 0 ? MPG123_ERR : MPG123_OK;
}

size_t mpg123_outblock(mpg123_handle *h)
{
  size_t width = h && h->encoding ? (size_t)mpg123_encsize(h->encoding) : sizeof(int16_t);
  return 1152u * width * (h && h->channels ? (size_t)h->channels : 2u);
}

int mpg123_encsize(int encoding)
{
  if (encoding == MPG123_ENC_FLOAT_32)
    return sizeof(float);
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
