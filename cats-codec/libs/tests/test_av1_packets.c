/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * AV1 through the libavcodec API: packets of an animated AVIF (av1C extradata + 8 temporal units,
 * inter frames included) must decode to the same colour as cats_avif_anim_decode() (alpha lives in a separate track, so it is opaque here).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "libavcodec/avcodec.h"

static uint32_t fnv(const uint8_t *p, size_t n)
{
  uint32_t h = 2166136261u;
  while (n--) h = (h ^ *p++) * 16777619u;
  return h;
}

int main(int argc, char **argv)
{
  FILE *f = fopen(argc > 1 ? argv[1] : "../tests/fixtures/av1-packets.bin", "rb");
  uint32_t cl, np, i, h = 2166136261u;
  uint8_t *cfg;
  const AVCodec *c = avcodec_find_decoder(AV_CODEC_ID_AV1);
  AVCodecContext *x;
  AVFrame *fr = av_frame_alloc();
  AVPacket *pkt = av_packet_alloc();
  int frames = 0, rc;
  if (!f || !c || !fr || !pkt) { puts("setup failed"); return 1; }
  if (fread(&cl, 4, 1, f) != 1) return 1;
  cfg = (uint8_t *)malloc(cl);
  if (fread(cfg, 1, cl, f) != cl || fread(&np, 4, 1, f) != 1) return 1;
  x = avcodec_alloc_context3(c);
  x->extradata = (uint8_t *)av_mallocz(cl + 64); memcpy(x->extradata, cfg, cl); x->extradata_size = (int)cl;
  if (avcodec_open2(x, c, NULL) < 0) { puts("open failed"); return 1; }
  for (i = 0; i < np; i++) {
    uint32_t n;
    uint8_t *d;
    if (fread(&n, 4, 1, f) != 1) return 1;
    d = (uint8_t *)malloc(n);
    if (fread(d, 1, n, f) != n) return 1;
    av_new_packet(pkt, (int)n); memcpy(pkt->data, d, n); free(d);
    rc = avcodec_send_packet(x, pkt);
    av_packet_unref(pkt);
    if (rc < 0) { printf("send_packet %d failed: %d\n", i, rc); return 1; }
    while ((rc = avcodec_receive_frame(x, fr)) == 0) {
      uint32_t fh = fnv(fr->data[0], (size_t)fr->linesize[0] * fr->height);
      if (fr->linesize[0] != fr->width * 4) { puts("unexpected stride"); return 1; }
      h = (h ^ fh) * 16777619u;
      frames++;
    }
  }
  printf("av1 packets: %d frames, hash %08x\n", frames, h);
  if (frames != 8 || h != 0xe70152e2u) { puts("FAIL"); return 1; }
  puts("av1 packets ok");
  return 0;
}
