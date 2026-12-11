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
#include <stdio.h>
#include "cats_avif.h"

static uint8_t *slurp(const char *path, size_t *n)
{
  FILE *f = fopen(path, "rb");
  if (!f) return NULL;
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  fseek(f, 0, SEEK_SET);
  uint8_t *b = (uint8_t *)malloc((size_t)size);
  if (b && fread(b, 1, (size_t)size, f) != (size_t)size) { free(b); b = NULL; }
  fclose(f);
  *n = (size_t)size;
  return b;
}

static uint32_t fnv(const uint8_t *p, size_t n)
{
  uint32_t h = 2166136261u;
  while (n--) h = (h ^ *p++) * 16777619u;
  return h;
}

#define ANIM_HASH 0xc63c8c3bu
typedef struct { const char *file; unsigned w, h; int alpha; uint32_t hash; } Case;

int main(int argc, char **argv)
{
  const char *dir = argc > 1 ? argv[1] : "tests/fixtures";
  static const Case cases[] = {
    {"avif-420-8.avif", 96, 64, 0, 0x71fb7ff5u},
    {"avif-444-10-alpha.avif", 64, 48, 1, 0xdd496dccu},
    {"avif-grid-420.avif", 160, 144, 0, 0x92d60ffbu},
    {"avif-irot-alpha.avif", 48, 80, 1, 0x03c7808eu},
    {"avif-intrabc.avif", 160, 96, 0, 0xf5cb1c79u},
    {"avif-filmgrain.avif", 144, 80, 0, 0x0bc7bcb5u},
  };
  int bad = 0;
  for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++) {
    char path[512];
    size_t n;
    snprintf(path, sizeof path, "%s/%s", dir, cases[i].file);
    uint8_t *data = slurp(path, &n);
    cats_image im;
    if (!data) { printf("%s: cannot read\n", path); bad = 1; continue; }
    int rc = cats_avif_image_decode(data, n, &im);
    free(data);
    if (rc != CATS_OK) { printf("%s: decode error %d\n", cases[i].file, rc); bad = 1; continue; }
    unsigned amin = 255;
    for (size_t k = 0; k < (size_t)im.width * im.height; k++) if (im.rgba[k * 4 + 3] < amin) amin = im.rgba[k * 4 + 3];
    uint32_t h = fnv(im.rgba, (size_t)im.width * im.height * 4);
    if (im.width != cases[i].w || im.height != cases[i].h || (cases[i].alpha ? amin == 255 : amin != 255) || h != cases[i].hash) {
      printf("%s: %ux%u alpha-min %u hash %08x (want %ux%u %08x)\n", cases[i].file, im.width, im.height, amin, h, cases[i].w, cases[i].h, cases[i].hash);
      bad = 1;
    }
    cats_image_free(&im);
  }
  {
    char path[512];
    size_t n;
    snprintf(path, sizeof path, "%s/avif-anim.avif", dir);
    uint8_t *data = slurp(path, &n);
    cats_avif_anim an;
    if (!data) { printf("%s: cannot read\n", path); bad = 1; }
    else {
      int rc = cats_avif_anim_decode(data, n, &an);
      free(data);
      if (rc != CATS_OK) { printf("avif-anim: decode error %d\n", rc); bad = 1; }
      else {
        uint32_t h = 2166136261u;
        for (unsigned f = 0; f < an.count; f++) {
          uint32_t fh = fnv(an.rgba[f], (size_t)an.width * an.height * 4);
          h = (h ^ fh) * 16777619u;
        }
        if (an.width != 96 || an.height != 64 || an.count != 8 || an.delay_ms[0] != 33 || h != ANIM_HASH) {
          printf("avif-anim: %ux%u %u frames delay %u hash %08x\n", an.width, an.height, an.count, an.delay_ms[0], h);
          bad = 1;
        }
        cats_avif_anim_free(&an);
      }
    }
  }
  uint8_t junk[64] = {0};
  cats_image im;
  if (cats_avif_image_decode(junk, sizeof junk, &im) == CATS_OK) { puts("junk accepted"); bad = 1; }
  if (!bad) puts("avif_test: ok");
  return bad;
}
