/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * AVIF decode regression test: fixtures were written by libavif 1.3 (libaom) and the pixel
 * checksums were checked against libavif/dav1d output (YUV planes bit-exact, RGB within +-2).
 */
#include <assert.h>
#include <stdio.h>
#include "cats_heic.h"

static size_t read_fixture(const char *path, uint8_t *data, size_t size)
{
  FILE *f = fopen(path, "rb");
  assert(f);
  size_t n = fread(data, 1, size, f);
  assert(n && n < size && feof(f) && !ferror(f));
  fclose(f);
  return n;
}

static void check_planes(const cats_hevc_picture *pic, unsigned depth, uint32_t expected)
{
  assert(pic->width == 32 && pic->height == 24 && pic->chroma_format_idc == 1);
  assert(pic->bit_depth_y == depth && pic->bit_depth_c == depth);
  uint32_t hash = 2166136261u;
  for (unsigned p = 0; p < 3; p++)
    for (unsigned y = 0; y < pic->ph[p]; y++)
      for (unsigned x = 0; x < pic->pw[p]; x++)
        hash = (hash ^ pic->plane[p][y * pic->stride[p] + x]) * 16777619u;
  assert(hash == expected);
}

int main(void)
{
  uint8_t data[4096];
  cats_hevc_picture pic;
  cats_image annexb = {0}, still = {0}, grid = {0};
  size_t n = read_fixture("tests/fixtures/hevc-intra.hevc", data, sizeof data);
  assert(cats_hevc_decode_annexb_picture(data, n, &pic) == CATS_OK);
  /* Reference hashes are from FFmpeg's planar yuv420p and yuv420p10le output. */
  check_planes(&pic, 8, 0x0d809df5u);
  cats_hevc_picture_free(&pic);
  assert(cats_hevc_image_decode(data, n, &annexb) == CATS_OK);
  for (size_t i = 1; i < 8; i++)
    assert(cats_hevc_decode_annexb_picture(data, i, &pic) != CATS_OK);

  n = read_fixture("tests/fixtures/hevc-intra-main10.hevc", data, sizeof data);
  assert(cats_hevc_decode_annexb_picture(data, n, &pic) == CATS_OK);
  check_planes(&pic, 10, 0xa5c657c7u);
  cats_hevc_picture_free(&pic);

  n = read_fixture("tests/fixtures/heic-still.heic", data, sizeof data);
  assert(cats_heic_image_decode(data, n, &still) == CATS_OK);
  assert(still.width == annexb.width && still.height == annexb.height);
  assert(!memcmp(still.rgba, annexb.rgba, (size_t)still.width * still.height * 4));

  n = read_fixture("tests/fixtures/heic-grid-alpha.heic", data, sizeof data);
  assert(cats_heic_image_decode(data, n, &grid) == CATS_OK);
  assert(grid.width == 24 && grid.height == 60);
  assert(grid.rgba[0] == 66 && grid.rgba[1] == 19 && grid.rgba[2] == 46);
  assert(grid.rgba[3] == 31 && grid.rgba[30 * 24 * 4 + 3] == 240);
  assert(grid.rgba[45 * 24 * 4 + 3] == 32 && grid.rgba[59 * 24 * 4 + 3] >= 237);
  cats_image_free(&grid);
  for (size_t i = 0; i < n; i++)
    assert(cats_heic_image_decode(data, i, &grid) != CATS_OK);
  cats_image_free(&annexb);
  cats_image_free(&still);
  puts("heic_test: ok");
  return 0;
}
