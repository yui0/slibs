/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <dlfcn.h>
#include <stdio.h>
#include <unistd.h>
#include "libcats/codec.h"
#include "mpg123.h"

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "Failed: %s\n", #expr); return 1; } } while (0)

static int check_exports(const char *directory, const char *name, void *media)
{
  char path[4096], symbol[100];
  if (snprintf(path, sizeof path, "%s/libcats_%s.so", directory, name) >= (int)sizeof path) {
    return 1;
  }
  void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    fprintf(stderr, "%s\n", dlerror());
    return 1;
  }
  snprintf(symbol, sizeof symbol, "cats_shared_%s_decode", name);
  int ok = lib == media && dlsym(lib, symbol) != NULL;
  snprintf(symbol, sizeof symbol, "cats_shared_%s_encode", name);
  ok = dlsym(lib, symbol) != NULL && ok;
  dlclose(lib);
  return !ok;
}

typedef struct {
  const uint8_t *data;
  size_t remaining;
  int cleaned;
} MemoryReader;

static ssize_t read_mpeg(void *opaque, void *buffer, size_t size)
{
  MemoryReader *reader = opaque;
  if (size > reader->remaining)
    size = reader->remaining;
  if (size > 37)
    size = 37;
  memcpy(buffer, reader->data, size);
  reader->remaining -= size;
  reader->data += size;
  return (ssize_t)size;
}

static void close_mpeg(void *opaque)
{
  MemoryReader *reader = opaque;
  reader->cleaned++;
}

int main(int argc, char **argv)
{
  CHECK(argc == 2);
  void *library = dlopen("libcats_media.so.2", RTLD_NOW | RTLD_LOCAL);
  CHECK(library != NULL);
  void *av = dlopen("libavcodec.so", RTLD_NOW | RTLD_LOCAL);
  CHECK(av == library);
  void *mp3 = dlopen("libmpg123.so", RTLD_NOW | RTLD_LOCAL);
  CHECK(mp3 == library);
#define CATS_CODEC(name, header, media, decoder, encoder) CHECK(check_exports(argv[1], #name, library) == 0);
#include "libcats/codecs.def"
#undef CATS_CODEC

  uint8_t pixels[] = {17, 31, 59, 229, 251, 90, 109, 255};
  int32_t samples[] = {-32768, -1, 0, 32767};
  cats_image image = {2, 1, pixels}, decoded_image = {0};
  cats_audio audio = {4, 1, 44100, 16, samples}, decoded_audio = {0};
  cats_video video = {2, 1, 30000, 1001, 1, pixels}, decoded_video = {0};
  uint8_t *encoded = NULL;
  size_t bytes = 0;

  CHECK(cats_shared_png_encode(&image, NULL, &encoded, &bytes) == CATS_OK);
  CHECK(cats_shared_png_decode(encoded, bytes, &decoded_image) == CATS_OK);
  CHECK(decoded_image.width == 2 && decoded_image.height == 1);
  CHECK(!memcmp(decoded_image.rgba, pixels, sizeof pixels));
  cats_image_free(&decoded_image);
  cats_free(encoded);

  CHECK(cats_shared_wav_encode(&audio, NULL, &encoded, &bytes) == CATS_OK);
  CHECK(cats_shared_wav_decode(encoded, bytes, &decoded_audio) == CATS_OK);
  CHECK(decoded_audio.frames == 4 && decoded_audio.channels == 1 && decoded_audio.bits == 16);
  CHECK(!memcmp(decoded_audio.pcm, samples, sizeof samples));
  cats_audio_free(&decoded_audio);
  cats_free(encoded);

  CHECK(cats_shared_qtrle_encode(&video, NULL, &encoded, &bytes) == CATS_OK);
  CHECK(cats_shared_qtrle_decode(encoded, bytes, &decoded_video) == CATS_OK);
  CHECK(decoded_video.width == 2 && decoded_video.height == 1 && decoded_video.frames == 1);
  CHECK(decoded_video.fps_num == 30000 && decoded_video.fps_den == 1001);
  CHECK(!memcmp(decoded_video.rgba, pixels, sizeof pixels));
  cats_video_free(&decoded_video);
  cats_free(encoded);
  int32_t tone[4096];
  for (size_t i = 0; i < 4096; i++) {
    tone[i] = (int32_t)(i % 101) * 100 - 5000;
  }
  cats_audio mp3_input = {4096, 1, 44100, 16, tone};
  CHECK(cats_shared_mp3_encode(&mp3_input, NULL, &encoded, &bytes) == CATS_OK);
  CHECK(cats_shared_mp3_decode(encoded, bytes, &decoded_audio) == CATS_OK);
  char path[] = "/tmp/cats-shared-mp3-XXXXXX";
  int fd = mkstemp(path);
  CHECK(fd >= 0);
  FILE *f = fdopen(fd, "wb");
  CHECK(f && fwrite(encoded, 1, bytes, f) == bytes && fclose(f) == 0);
  CHECK(mpg123_init() == MPG123_OK);
  mpg123_handle *h = mpg123_new(NULL, NULL);
  int rc = mpg123_open(h, path);
  unlink(path);
  CHECK(h && rc == MPG123_OK);
  int16_t pcm[4];
  size_t done;
  long rate;
  int channels, encoding;
  CHECK(mpg123_read(h, pcm, sizeof pcm, &done) == MPG123_NEW_FORMAT && done == 0);
  CHECK(mpg123_getformat(h, &rate, &channels, &encoding) == MPG123_OK);
  CHECK(rate == 44100 && channels == MPG123_MONO && encoding == MPG123_ENC_SIGNED_16);
  CHECK(mpg123_length(h) == 4096 && mpg123_seek(h, -2, SEEK_END) == 4094);
  CHECK(mpg123_read(h, pcm, sizeof pcm, &done) == MPG123_DONE && done == 2 * sizeof *pcm);
  CHECK(pcm[0] == decoded_audio.pcm[4094] && pcm[1] == decoded_audio.pcm[4095]);
  CHECK(mpg123_tell(h) == 4096);
  mpg123_delete(h);

  h = mpg123_new(NULL, NULL);
  CHECK(h != NULL);
  MemoryReader reader = {encoded, bytes, 0};
  CHECK(mpg123_replace_reader_handle(h, read_mpeg, NULL, close_mpeg) == MPG123_OK);
  CHECK(mpg123_param2(h, MPG123_ADD_FLAGS, MPG123_FORCE_FLOAT, 0) == MPG123_OK);
  CHECK(mpg123_open_handle(h, &reader) == MPG123_OK && !reader.remaining);
  CHECK(mpg123_getformat(h, &rate, &channels, &encoding) == MPG123_OK);
  CHECK(rate == 44100 && channels == MPG123_MONO && encoding == MPG123_ENC_FLOAT_32);
  struct mpg123_frameinfo2 info;
  CHECK(mpg123_info2(h, &info) == MPG123_OK && info.layer == 3 && info.rate == rate);
  CHECK(mpg123_length(h) == 4096 && mpg123_seek(h, 4094, SEEK_SET) == 4094);
  float decoded_pcm[4];
  CHECK(mpg123_read(h, decoded_pcm, sizeof decoded_pcm, &done) == MPG123_DONE && done == 2 * sizeof *decoded_pcm);
  CHECK(abs(decoded_audio.pcm[4094] - (int)(32768 * decoded_pcm[0])) <= 1);
  CHECK(mpg123_close(h) == MPG123_OK && reader.cleaned == 1);
  mpg123_delete(h);
  CHECK(reader.cleaned == 1);
  cats_free(encoded);
  mpg123_exit();
  cats_audio_free(&decoded_audio);
  dlclose(mp3);
  dlclose(av);
  dlclose(library);
  puts("Shared codecs: one loaded library, PNG, WAV, MOV and MPEG audio checks OK");
  return 0;
}
