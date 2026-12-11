/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Exercises the common video API (cats_video): lossless codecs must round trip
 * bit for bit, Y4M within colour-conversion error, VP8 must at least produce a stream.
 *
 * Basic usage:
 *	cc -std=c99 -O2 -Iinclude examples/video_test.c -lm -o video_test && ./video_test
 */
#include <stdio.h>
#include "cats_y4m.h"
#include "cats_huffyuv.h"
#include "cats_utvideo.h"
#include "cats_vpx.h"
#include "cats_h264.h"
#include "cats_qtrle.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failed++; return; } } while (0)

static cats_video make_video(uint32_t w, uint32_t h, size_t frames, int alpha)
{
  cats_video v;
  size_t i, f, px = (size_t)w * h;
  memset(&v, 0, sizeof v);
  v.width = w;
  v.height = h;
  v.fps_num = 25;
  v.fps_den = 1;
  v.frames = frames;
  v.rgba = (uint8_t *)malloc(frames * px * 4);
  for (f = 0; f < frames; f++) {
    for (i = 0; i < px; i++) {
      uint8_t *p = v.rgba + (f * px + i) * 4;
      uint32_t x = (uint32_t)(i % w), y = (uint32_t)(i / w);
      p[0] = (uint8_t)(x * 5 + f * 9);
      p[1] = (uint8_t)(y * 7 + f * 3);
      p[2] = (uint8_t)((x ^ y) + f * 17);
      p[3] = alpha ? (uint8_t)(255 - x * 3) : 255;
    }
  }
  return v;
}
typedef int (*vdec_t)(const uint8_t *, size_t, cats_video *);
typedef int (*venc_t)(const cats_video *, const cats_options *, uint8_t **, size_t *);

static void test_video(const char *name, vdec_t dec, venc_t enc, int exact, int alpha)
{
  cats_video a = make_video(34, 22, 5, alpha), b;
  uint8_t *buf = NULL;
  size_t n = 0, i;
  int rc;
  long maxd = 0;
  if (enc == cats_h264_mp4_video_encode || enc == cats_qtrle_video_encode) {
    a.fps_num = 30000;
    a.fps_den = 1001;
  }
  rc = enc(&a, NULL, &buf, &n);
  CHECK(rc == CATS_OK && n > 0, "%s encode: %d", name, rc);
  rc = dec(buf, n, &b);
  CHECK(rc == CATS_OK, "%s decode: %d", name, rc);
  CHECK(b.width == a.width && b.height == a.height && b.frames == a.frames, "%s shape %ux%u x%zu", name, b.width, b.height, b.frames);
  CHECK(b.fps_num == a.fps_num && b.fps_den == a.fps_den, "%s fps %u/%u", name, b.fps_num, b.fps_den);
  if (enc == cats_h264_mp4_video_encode) {
    /* An ordinary MP4 may place another box after the media data. */
    static const uint8_t extra[8] = {0, 0, 0, 8, 'f', 'r', 'e', 'e'};
    uint8_t *repacked = (uint8_t *)malloc(n + sizeof(extra));
    CHECK(repacked, "h264 mp4 test buffer");
    memcpy(repacked, buf, n);
    memcpy(repacked + n, extra, sizeof(extra));
    cats_video decoded = {0};
    CHECK(dec(repacked, n + sizeof(extra), &decoded) == CATS_OK, "h264 mp4 with trailing box");
    CHECK(decoded.width == b.width && decoded.height == b.height && decoded.frames == b.frames &&
          decoded.fps_num == b.fps_num && decoded.fps_den == b.fps_den &&
          !memcmp(decoded.rgba, b.rgba, b.frames * (size_t)b.width * b.height * 4), "remux preserves decoded video");
    cats_video_free(&decoded);

    cats_h264__mp4_span1474 file = {repacked, n + sizeof(extra)}, movie = {0}, track = {0};
    cats_h264__mp4_track indexed = {0};
    CHECK(!cats_h264__mp4_child1474(file, "moov", &movie) && !cats_h264__mp4_video_track(movie, (size_t)1 << 27, &indexed, &track),
          "remux video sample table");
    memset(repacked + (indexed.offsets.p - repacked) + 8, 0xff, indexed.offset_bytes);
    CHECK(dec(repacked, n + sizeof(extra), &decoded) == CATS_ERR_DECODE, "remux rejects an invalid chunk offset");
    cats_video_free(&decoded);
    free(repacked);
  }
  for (i = 0; i < a.frames * a.width * a.height * 4; i++) {
    long d = (long)a.rgba[i] - b.rgba[i];
    maxd = d < 0 ? (d < -maxd ? -d : maxd) : (d > maxd ? d : maxd);
  }
  if (exact) {
    CHECK(maxd == 0, "%s not bit exact (max diff %ld)", name, maxd);
  } else {
    CHECK(maxd < 90, "%s too lossy (max diff %ld)", name, maxd);
  }
  printf("video %-8s ok (%zu bytes, max diff %ld)\n", name, n, maxd);
  cats_free(buf);
  cats_video_free(&a);
  cats_video_free(&b);
}
static void test_errors(void)
{
  cats_video v;
  uint8_t junk[64] = {1, 2, 3}, *out = NULL;
  size_t n = 0;
  CHECK(cats_y4m_video_decode(junk, sizeof junk, &v) == CATS_ERR_FORMAT, "y4m rejects junk");
  CHECK(cats_huffyuv_video_decode(junk, sizeof junk, &v) == CATS_ERR_FORMAT, "huffyuv rejects junk");
  CHECK(cats_utvideo_video_decode(junk, sizeof junk, &v) == CATS_ERR_FORMAT, "utvideo rejects junk");
  CHECK(cats_vpx_video_decode(junk, sizeof junk, &v) != CATS_OK, "vpx decode rejects junk");
  CHECK(cats_h264_video_decode(junk, sizeof junk, &v) == CATS_ERR_FORMAT, "h264 rejects junk");
  CHECK(cats_qtrle_video_decode(junk, sizeof junk, &v) == CATS_ERR_FORMAT, "qtrle rejects junk");
  CHECK(cats_y4m_video_encode(NULL, NULL, &out, &n) == CATS_ERR_ARG, "null input is ARG");
  printf("video errors ok\n");
}
int main(void)
{
  cats_video a = make_video(34, 22, 3, 0);
  uint8_t *buf = NULL;
  size_t n = 0;
  test_video("qtrle", cats_qtrle_video_decode, cats_qtrle_video_encode, 1, 1);
  test_video("h264", cats_h264_video_decode, cats_h264_video_encode, 0, 0);
  test_video("h264 mp4", cats_h264_video_decode, cats_h264_mp4_video_encode, 0, 0);
  test_video("y4m", cats_y4m_video_decode, cats_y4m_video_encode, 0, 0);
  test_video("huffyuv", cats_huffyuv_video_decode, cats_huffyuv_video_encode, 1, 0);
  test_video("huffyuv+a", cats_huffyuv_video_decode, cats_huffyuv_video_encode, 1, 1);
  test_video("utvideo", cats_utvideo_video_decode, cats_utvideo_video_encode, 1, 0);
  test_video("utvideo+a", cats_utvideo_video_decode, cats_utvideo_video_encode, 1, 1);
  if (cats_vpx_video_encode(&a, NULL, &buf, &n) == CATS_OK && n > 32 && !memcmp(buf, "DKIF", 4)) {
    cats_video b = {0};
    int rc = cats_vpx_video_decode(buf, n, &b);
    if (rc == CATS_OK && b.width == a.width && b.height == a.height && b.frames == a.frames) printf("video vpx      ok (%zu bytes, IVF, decoded %zu frames)\n", n, b.frames);
    else {
      printf("FAIL: vpx decode rc=%d %ux%u x%zu\n", rc, b.width, b.height, b.frames);
      failed++;
    }
    cats_video_free(&b);
  } else {
    printf("FAIL: vpx encode\n");
    failed++;
  }
  cats_free(buf);
  cats_video_free(&a);
  test_errors();
  printf(failed ? "FAILED (%d)\n" : "all ok\n", failed);
  return failed != 0;
}
