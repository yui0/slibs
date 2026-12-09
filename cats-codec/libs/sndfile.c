/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <sndfile.h>
#include "cats_wav.h"

struct sf_private_tag {
  FILE *file;
  cats_wav_stream_info_v909 wav;
  sf_count_t position;
  int error;
};

static __thread int last_error;

static const char *error_message(int error)
{
  switch (error) {
    case SF_ERR_NO_ERROR: return "No Error.";
    case SF_ERR_UNRECOGNISED_FORMAT: return "Format not recognised.";
    case SF_ERR_SYSTEM: return "Audio file I/O error.";
    case SF_ERR_MALFORMED_FILE: return "Malformed audio file.";
    default: return "Unsupported operation or encoding.";
  }
}

const char *sf_strerror(SNDFILE *snd)
{
  return error_message(snd ? snd->error : last_error);
}

int sf_error(SNDFILE *snd)
{
  return snd ? snd->error : last_error;
}

const char *sf_error_number(int error)
{
  return error_message(error);
}

static int subtype(unsigned format)
{
  switch (format) {
    case CATS_PCM_FMT_U8: return SF_FORMAT_PCM_U8;
    case CATS_PCM_FMT_S16LE: return SF_FORMAT_PCM_16;
    case CATS_PCM_FMT_S24LE: return SF_FORMAT_PCM_24;
    case CATS_PCM_FMT_S32LE: return SF_FORMAT_PCM_32;
    case CATS_PCM_FMT_F32LE: return SF_FORMAT_FLOAT;
    case CATS_PCM_FMT_F64LE: return SF_FORMAT_DOUBLE;
    case CATS_PCM_FMT_G711_ALAW: return SF_FORMAT_ALAW;
    case CATS_PCM_FMT_G711_MULAW: return SF_FORMAT_ULAW;
    default: return 0;
  }
}

SNDFILE *sf_open(const char *path, int mode, SF_INFO *info)
{
  if (!path || !info || mode != SFM_READ) {
    last_error = SF_ERR_UNSUPPORTED_ENCODING;
    return NULL;
  }
  *info = (SF_INFO){0};
  FILE *file = fopen(path, "rb");
  if (!file) {
    last_error = SF_ERR_SYSTEM;
    return NULL;
  }
  uint8_t header[12];
  int error = SF_ERR_UNRECOGNISED_FORMAT;
  if (fread(header, 1, sizeof header, file) == sizeof header &&
      !memcmp(header + 8, "WAVE", 4) &&
      (!memcmp(header, "RIFF", 4) || !memcmp(header, "RF64", 4))) {
    cats_wav_stream_info_v909 wav;
    error = SF_ERR_MALFORMED_FILE;
    if (!cats_wav_stream_scan_v911(file, UINT64_C(1073741824), &wav) && subtype(wav.format)) {
      error = SF_ERR_SYSTEM;
      if (!fseeko(file, wav.data_offset, SEEK_SET)) {
        SNDFILE *snd = calloc(1, sizeof *snd);
        if (snd) {
          snd->file = file;
          snd->wav = wav;
          *info = (SF_INFO){
            .frames = wav.frames, .samplerate = wav.rate, .channels = wav.channels,
            .format = (!memcmp(header, "RF64", 4) ? SF_FORMAT_RF64 : SF_FORMAT_WAV) |
                      subtype(wav.format),
            .sections = 1, .seekable = 1
          };
          last_error = SF_ERR_NO_ERROR;
          return snd;
        }
      }
    }
  }
  if (ferror(file))
    error = SF_ERR_SYSTEM;
  fclose(file);
  last_error = error;
  return NULL;
}

sf_count_t sf_seek(SNDFILE *snd, sf_count_t frames, int whence)
{
  if (!snd)
    return -1;
  sf_count_t end = snd->wav.frames, base;
  switch (whence & ~SFM_READ) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = snd->position; break;
    case SEEK_END: base = end; break;
    default: snd->error = SF_ERR_UNSUPPORTED_ENCODING; return -1;
  }
  if (frames < -base || frames > end - base) {
    snd->error = SF_ERR_UNSUPPORTED_ENCODING;
    return -1;
  }
  sf_count_t target = base + frames;
  unsigned stride = snd->wav.channels * cats_pcm_sample_bytes(snd->wav.format);
  if (fseeko(snd->file, snd->wav.data_offset + target * stride, SEEK_SET)) {
    snd->error = SF_ERR_SYSTEM;
    return -1;
  }
  snd->error = SF_ERR_NO_ERROR;
  return snd->position = target;
}

sf_count_t sf_readf_float(SNDFILE *snd, float *out, sf_count_t frames)
{
  if (!snd || frames < 0 || (!out && frames))
    return 0;
  unsigned step = cats_pcm_sample_bytes(snd->wav.format);
  unsigned channels = snd->wav.channels, stride = step * channels;
  if ((uint64_t)frames > SIZE_MAX / sizeof *out / channels) {
    snd->error = SF_ERR_UNSUPPORTED_ENCODING;
    return 0;
  }
  unsigned char data[8192];
  sf_count_t available = (sf_count_t)snd->wav.frames - snd->position;
  sf_count_t count = frames < available ? frames : available;
  sf_count_t read = 0;
  snd->error = SF_ERR_NO_ERROR;
  while (read < count) {
    size_t batch = sizeof data / stride;
    if (count - read < (sf_count_t)batch)
      batch = (size_t)(count - read);
    size_t got = fread(data, stride, batch, snd->file);
    for (size_t i = 0; i < got * channels; i++) {
      if (cats_pcm_sample_read_f32(data + i * step, snd->wav.format,
                                   out + read * channels + i))
        out[read * channels + i] = 0.0f;
    }
    read += got;
    if (got != batch) {
      snd->error = ferror(snd->file) ? SF_ERR_SYSTEM : SF_ERR_MALFORMED_FILE;
      break;
    }
  }
  snd->position += read;
  if (frames > read)
    memset(out + read * channels, 0, (size_t)(frames - read) * channels * sizeof *out);
  return read;
}

int sf_close(SNDFILE *snd)
{
  if (!snd)
    return SF_ERR_SYSTEM;
  int result = fclose(snd->file);
  free(snd);
  return result ? SF_ERR_SYSTEM : SF_ERR_NO_ERROR;
}
