/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Decodes a libtheora-produced stream (intra + inter frames) through the
 * libtheoradec ABI and checks every frame against the reference decoder's hash.
 */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <theora/theoradec.h>
#include "theoradec_vector.h"
#include "theoradec_vector2.h"

static unsigned long long fnv(unsigned long long h, const unsigned char *p, size_t n)
{
  while (n--) h = (h ^ *p++) * 0x100000001b3ULL;
  return h;
}

int main(void)
{
  th_info info;
  th_comment tc;
  th_setup_info *setup = NULL;
  th_dec_ctx *dec;
  size_t i;
  int frame = 0, level = -1;
  ogg_int64_t g, last = 0;
  th_info_init(&info);
  th_comment_init(&tc);
  for (i = 0; i < 3; i++) {
    ogg_packet op = {(unsigned char *)packets[i].p, packets[i].n, i == 0, 0, -1, (ogg_int64_t)i};
    assert(th_packet_isheader(&op));
    assert(th_decode_headerin(&info, &tc, &setup, &op) > 0);
  }
  assert(info.frame_width == 48 && info.frame_height == 32 && info.pixel_fmt == TH_PF_420);
  assert(tc.vendor && tc.vendor[0]);
  dec = th_decode_alloc(&info, setup);
  assert(dec);
  assert(th_decode_ctl(dec, TH_DECCTL_GET_PPLEVEL_MAX, &level, sizeof level) == 0 && level == 7);
  for (i = 3; i < sizeof packets / sizeof *packets; i++, frame++) {
    ogg_packet op = {(unsigned char *)packets[i].p, packets[i].n, 0, 0, -1, (ogg_int64_t)i};
    th_ycbcr_buffer yb;
    unsigned long long h = 0xcbf29ce484222325ULL;
    int p, y;
    assert(!th_packet_isheader(&op));
    assert(th_decode_packetin(dec, &op, &g) == 0);
    assert(g > last);
    last = g;
    assert(th_decode_ycbcr_out(dec, yb) == 0);
    for (p = 0; p < 3; p++)
      for (y = 0; y < yb[p].height; y++) h = fnv(h, yb[p].data + (long)y * yb[p].stride, (size_t)yb[p].width);
    if (h != frame_hash[frame]) {
      fprintf(stderr, "frame %d hash mismatch\n", frame);
      return 1;
    }
  }
  th_decode_free(dec);
  th_setup_free(setup);
  th_comment_clear(&tc);
  th_info_clear(&info);

  /* second vector: 4:4:4, keyframes and motion compensated frames, negative DC values */
  setup = NULL;
  th_info_init(&info);
  th_comment_init(&tc);
  {
    ogg_packet h0 = {(unsigned char *)ident, sizeof ident, 1, 0, -1, 0};
    ogg_packet h1 = {(unsigned char *)packets[1].p, packets[1].n, 0, 0, -1, 1};
    ogg_packet h2 = {(unsigned char *)packets[2].p, packets[2].n, 0, 0, -1, 2};
    assert(th_decode_headerin(&info, &tc, &setup, &h0) > 0);
    assert(th_decode_headerin(&info, &tc, &setup, &h1) > 0);
    assert(th_decode_headerin(&info, &tc, &setup, &h2) > 0);
  }
  assert(info.pixel_fmt == TH_PF_444);
  dec = th_decode_alloc(&info, setup);
  assert(dec);
  for (i = 0; i < sizeof vec2_frames / sizeof *vec2_frames; i++) {
    ogg_packet op = {(unsigned char *)vec2_frames[i].p, vec2_frames[i].n, 0, 0, -1, (ogg_int64_t)(10 + i)};
    th_ycbcr_buffer yb;
    unsigned long long h = 0xcbf29ce484222325ULL;
    int p, y;
    assert(th_decode_packetin(dec, &op, &g) == 0);
    assert(th_packet_iskeyframe(&op) == (i == 0 || i == 5));
    assert(th_decode_ycbcr_out(dec, yb) == 0);
    for (p = 0; p < 3; p++)
      for (y = 0; y < yb[p].height; y++) h = fnv(h, yb[p].data + (long)y * yb[p].stride, (size_t)yb[p].width);
    if (h != vec2_hash[i]) {
      fprintf(stderr, "vector 2 frame %d hash mismatch\n", (int)i);
      return 1;
    }
  }
  th_decode_free(dec);
  th_setup_free(setup);
  th_comment_clear(&tc);
  th_info_clear(&info);
  puts("theoradec abi ok");
  return 0;
}
