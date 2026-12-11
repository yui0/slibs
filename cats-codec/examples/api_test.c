/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Exercises the common image/audio API of every codec header and checks the
 * round trips (bit exact for lossless codecs).
 *
 * Basic usage:
 *	cc -std=c99 -O2 -Iinclude examples/api_test.c -lm -o api_test && ./api_test
 */
#include <stdio.h>
#include "cats_png.h"
#include "cats_jpeg.h"
#include "cats_gif.h"
#include "cats_bmp.h"
#include "cats_tga.h"
#include "cats_tiff.h"
#include "cats_pnm.h"
#include "cats_qoi.h"
#include "cats_wav.h"
#include "cats_flac.h"
#include "cats_caf.h"
#include "cats_qoa.h"
#include "cats_tta.h"
#include "cats_wavpack.h"
#include "cats_mpeg_audio.h"
#include "cats_vorbis.h"
#include "cats_aac.h"
#include "cats_alac.h"
#include "cats_ac3.h"
#include "cats_wma.h"
#include "cats_webp.h"
#include "cats_jxl.h"
#include "cats_dds.h"

static int failures;
#define CHECK(c, what)                                                 \
  do {                                                                 \
    if (!(c)) {                                                        \
      printf("FAIL: %s\n", what);                                      \
      failures++;                                                      \
    }                                                                  \
  } while (0)

typedef int (*idec_t)(const uint8_t *, size_t, cats_image *);
typedef int (*ienc_t)(const cats_image *, const cats_options *, uint8_t **, size_t *);
typedef int (*adec_t)(const uint8_t *, size_t, cats_audio *);
typedef int (*aenc_t)(const cats_audio *, const cats_options *, uint8_t **, size_t *);

static void test_image(const char *name, idec_t dec, ienc_t enc, int exact, int can_decode)
{
  cats_image a, b;
  uint8_t *buf = NULL;
  size_t n = 0, i;
  int rc;
  if (cats__image_alloc(&a, 37, 23)) {
    CHECK(0, "alloc");
    return;
  }
  for (i = 0; i < 37u * 23u; i++) {
    a.rgba[i * 4] = (uint8_t)((i % 37) * 6);
    a.rgba[i * 4 + 1] = (uint8_t)((i / 37) * 11);
    a.rgba[i * 4 + 2] = (uint8_t)(i * 5);
    a.rgba[i * 4 + 3] = 255;
  }
  rc = enc(&a, NULL, &buf, &n);
  CHECK(rc == CATS_OK && n > 0, "image encode");
  if (rc == CATS_OK && !can_decode) {
    CHECK(dec(buf, n, &b) == CATS_ERR_UNSUPPORTED, "unsupported decode is reported");
    cats_free(buf);
  } else if (rc == CATS_OK) {
    rc = dec(buf, n, &b);
    CHECK(rc == CATS_OK, "image decode");
    if (rc == CATS_OK) {
      CHECK(b.width == a.width && b.height == a.height, "image size");
      if (exact) {
        CHECK(!memcmp(a.rgba, b.rgba, (size_t)a.width * a.height * 4), "image lossless");
      } else if (b.width == a.width && b.height == a.height) {
        /* lossy codecs: mean absolute error stays small */
        unsigned long long err = 0;
        size_t k;
        for (k = 0; k < (size_t)a.width * a.height * 4; k++) err += (unsigned long long)abs((int)a.rgba[k] - (int)b.rgba[k]);
        CHECK(err / ((size_t)a.width * a.height * 4) < 24, "image lossy error");
      }
      cats_image_free(&b);
    }
    cats_free(buf);
  }
  cats_image_free(&a);
  printf("image %-5s %s\n", name, failures ? "(failures so far)" : "ok");
}

static void test_png_tail(void)
{
  static const unsigned char tail[] = {0, 0, 0, 32, 'I', 'D', 'A', 'T', 1, 2, 3, 4};
  unsigned char rgba[] = {235, 195, 218, 255};
  cats_image src = {1, 1, rgba}, decoded;
  uint8_t *png = NULL;
  size_t n = 0;
  int rc = cats_png_image_encode(&src, NULL, &png, &n);
  CHECK(rc == CATS_OK, "encode PNG with trailing-data test");
  if (rc != CATS_OK) return;
  uint8_t *with_tail = (uint8_t *)realloc(png, n + sizeof tail);
  CHECK(with_tail != NULL, "allocate PNG with trailing data");
  if (!with_tail) { free(png); return; }
  memcpy(with_tail + n, tail, sizeof tail);
  rc = cats_png_image_decode(with_tail, n + sizeof tail, &decoded);
  CHECK(rc == CATS_OK, "PNG stops at a valid IEND before appended data");
  if (rc == CATS_OK) {
    CHECK(decoded.width == 1 && decoded.height == 1 && !memcmp(decoded.rgba, rgba, 4),
          "appended data does not change PNG pixels");
    cats_image_free(&decoded);
  }
  with_tail[n - 1] ^= 1;
  CHECK(cats_png_image_decode(with_tail, n + sizeof tail, &decoded) != CATS_OK,
        "bad IEND CRC still fails with appended data");
  free(with_tail);
}

static int encode_lossless_webp(const cats_image *im, const cats_options *opt, uint8_t **out, size_t *n)
{
  (void)opt;
  return cats_webp_encode(im->rgba, (size_t)im->width * im->height * 4, im->width, im->height,
                          4, (size_t)im->width * 4, out, n);
}

static void test_audio(const char *name, adec_t dec, aenc_t enc, int exact, int can_decode)
{
  cats_audio a, b;
  uint8_t *buf = NULL;
  size_t n = 0, i;
  int rc;
  memset(&a, 0, sizeof a);
  a.frames = 22050;
  a.channels = 2;
  a.sample_rate = 44100;
  a.bits = 16;
  a.pcm = (int32_t *)malloc(a.frames * 2 * sizeof(int32_t));
  for (i = 0; i < a.frames; i++) {
    a.pcm[i * 2] = (int32_t)(9000 * sin(i * 0.05));
    a.pcm[i * 2 + 1] = (int32_t)(7000 * sin(i * 0.031 + 1));
  }
  rc = enc(&a, NULL, &buf, &n);
  CHECK(rc == CATS_OK && n > 0, "audio encode");
  if (rc == CATS_OK && can_decode) {
    rc = dec(buf, n, &b);
    CHECK(rc == CATS_OK, "audio decode");
    if (rc == CATS_OK) {
      CHECK(b.channels == 2 && b.sample_rate == 44100, "audio format");
      CHECK(b.frames >= a.frames && b.frames <= a.frames + 4096, "audio length (codec delay allowed)");
      if (exact) {
        CHECK(b.bits == 16 && !memcmp(a.pcm, b.pcm, a.frames * 2 * sizeof(int32_t)), "audio lossless");
      }
      cats_audio_free(&b);
    }
  }
  if (rc == CATS_OK) {
    cats_free(buf);
  }
  cats_audio_free(&a);
  printf("audio %-10s %s\n", name, failures ? "(failures so far)" : "ok");
}

int main(void)
{
  test_image("png", cats_png_image_decode, cats_png_image_encode, 1, 1);
  test_png_tail();
  test_image("bmp", cats_bmp_image_decode, cats_bmp_image_encode, 1, 1);
  test_image("tga", cats_tga_image_decode, cats_tga_image_encode, 1, 1);
  test_image("tiff", cats_tiff_image_decode, cats_tiff_image_encode, 1, 1);
  test_image("pnm", cats_pnm_image_decode, cats_pnm_image_encode, 1, 1);
  test_image("qoi", cats_qoi_image_decode, cats_qoi_image_encode, 1, 1);
  test_image("jpeg", cats_jpeg_image_decode, cats_jpeg_image_encode, 0, 1);
  test_image("gif", cats_gif_image_decode, cats_gif_image_encode, 0, 1);
  test_image("webp", cats_webp_image_decode, cats_webp_image_encode, 0, 1);
  test_image("webp lossless", cats_webp_image_decode, encode_lossless_webp, 1, 1);
  test_image("dds", cats_dds_image_decode, cats_dds_image_encode, 1, 1);
  test_image("jxl", cats_jxl_image_decode, cats_jxl_image_encode, 1, 1);
  test_audio("wav", cats_wav_audio_decode, cats_wav_audio_encode, 1, 1);
  test_audio("flac", cats_flac_audio_decode, cats_flac_audio_encode, 1, 1);
  test_audio("caf", cats_caf_audio_decode, cats_caf_audio_encode, 1, 1);
  test_audio("tta", cats_tta_audio_decode, cats_tta_audio_encode, 1, 1);
  test_audio("wavpack", cats_wavpack_audio_decode, cats_wavpack_audio_encode, 1, 1);
  test_audio("alac", cats_alac_audio_decode, cats_alac_audio_encode, 1, 1);
  test_audio("aac", cats_aac_audio_decode, cats_aac_audio_encode, 0, 1);
  test_audio("aac m4a", cats_aac_audio_decode, cats_aac_m4a_audio_encode, 0, 1);
  test_audio("ac3", cats_ac3_audio_decode, cats_ac3_audio_encode, 0, 1);
  test_audio("eac3", cats_eac3_audio_decode, cats_eac3_audio_encode, 0, 1);
  test_audio("wma", cats_wma_audio_decode, cats_wma_audio_encode, 0, 0);
  test_audio("qoa", cats_qoa_audio_decode, cats_qoa_audio_encode, 0, 1);
  test_audio("mpeg_audio", cats_mpeg_audio_audio_decode, cats_mpeg_audio_audio_encode, 0, 1);
  test_audio("vorbis", cats_vorbis_audio_decode, cats_vorbis_audio_encode, 0, 1);
  {
    cats_image im;
    CHECK(cats_png_image_decode((const uint8_t *)"not a png", 9, &im) == CATS_ERR_FORMAT, "wrong format is reported");
    CHECK(cats_mpeg_audio_audio_decode(NULL, 0, NULL) == CATS_ERR_ARG, "missing input is reported");
  }
  puts(failures ? "FAILED" : "all ok");
  return failures != 0;
}
