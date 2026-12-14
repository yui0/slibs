/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stdio.h>
#include <assert.h>
#include "cats_visual.h"

int main(void)
{
  cats_audio au;
  unsigned i, k;
  uint8_t *y4m;
  size_t n, f;
  const char *names[4] = {"oscilloscope", "spectrum", "lissajous", "waterfall"};
  au.frames = 44100;
  au.channels = 2;
  au.sample_rate = 44100;
  au.bits = 16;
  au.pcm = (int32_t *)malloc(au.frames * 2 * sizeof(int32_t));
  for (i = 0; i < au.frames; i++) {
    au.pcm[2 * i] = (int32_t)(12000 * sin(6.283185307 * 1000.0 * i / 44100));
    au.pcm[2 * i + 1] = (int32_t)(12000 * sin(6.283185307 * 3000.0 * i / 44100));
  }
  for (k = 0; k < 4; k++) {
    size_t lit = 0, plane = 160 * 90;
    assert(cats_visual_render_y4m(&au, names[k], 160, 90, 10, &y4m, &n) == CATS_OK);
    assert(!memcmp(y4m, "YUV4MPEG2 W160 H90 F10:1", 24));
    f = 0;
    for (i = 0; i + 6 < n; i++)
      if (!memcmp(y4m + i, "FRAME\n", 6)) f++;
    assert(f >= 9);
    for (i = 0; i < plane; i++) lit += y4m[n - 3 * plane + i] > 16;
    assert(lit > 50);
    printf("visual %-12s frames %zu lit %zu\n", names[k], f, lit);
    cats_free(y4m);
  }
  /* spectrum of a 1 kHz tone peaks near bin 1000/44100*512 = 11.6 */
  {
    cats_visual_audio a;
    float x[1024];
    int peak = 0;
    for (i = 0; i < 1024; i++) x[i] = (float)sin(6.283185307 * 1000.0 * i / 44100);
    cats_visual_audio_init(&a);
    cats_visual_audio_analyze(&a, x, 1024, 1, 44100);
    for (i = 1; i < CATS_VISUAL_BINS; i++)
      if (a.spectrum[0][i] > a.spectrum[0][peak]) peak = (int)i;
    assert(peak >= 11 && peak <= 12);
  }
  cats_audio_free(&au);
  puts("visual_test: ok");
  return 0;
}
