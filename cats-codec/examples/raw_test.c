/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * RAW preview test: synthetic CR2 / NEF (SubIFD) / RAF containers around one JPEG preview.
 */
#include <assert.h>
#include <stdio.h>
#include "cats_raw.h"

static size_t read_fixture(const char *path, uint8_t *data, size_t size)
{
  FILE *f = fopen(path, "rb");
  assert(f);
  size_t n = fread(data, 1, size, f);
  assert(n && n < size && feof(f) && !ferror(f));
  fclose(f);
  return n;
}

int main(void)
{
  static const char *const files[] = {"tests/fixtures/raw-cr2-like.cr2", "tests/fixtures/raw-nef-like.nef", "tests/fixtures/raw-raf-like.raf"};
  static uint8_t data[1 << 16];
  uint32_t first = 0;
  for (unsigned i = 0; i < 3; i++) {
    cats_image im = {0};
    size_t n = read_fixture(files[i], data, sizeof data);
    assert(cats_raw_detect(data, n));
    assert(!cats_dng_detect(data, n));
    assert(cats_raw_image_decode(data, n, &im) == CATS_OK);
    assert(im.width == 160 && im.height == 120);
    uint32_t h = 2166136261u;
    for (size_t k = 0; k < (size_t)im.width * im.height * 4; k++) h = (h ^ im.rgba[k]) * 16777619u;
    if (!i) first = h; else assert(h == first); /* same preview JPEG in every container */
    /* the gradient preview: red grows with x, green with y */
    assert(im.rgba[(60 * 160 + 150) * 4] > 200 && im.rgba[(60 * 160 + 5) * 4] < 40);
    assert(im.rgba[(110 * 160 + 80) * 4 + 1] > 200 && im.rgba[(5 * 160 + 80) * 4 + 1] < 40);
    cats_image_free(&im);
    assert(cats_raw_image_decode(data, 40, &im) != CATS_OK); /* truncated */
  }
  puts("raw_test: ok");
  return 0;
}
