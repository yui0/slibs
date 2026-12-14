/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Encodes with th_encode_* and with the legacy theora_encode_* API, decodes the result
 * with th_decode_* and theora_decode_*, and checks the picture quality.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <theora/theoradec.h>
#include <theora/theoraenc.h>
#include <theora/theora.h>

#define W 64
#define H 48

static void synth(unsigned char *y, unsigned char *u, unsigned char *v, int f)
{
  int x, yy;
  for (yy = 0; yy < H; yy++)
    for (x = 0; x < W; x++) y[yy * W + x] = (unsigned char)(128 + 70 * sin((x + 2 * f) * 0.2) * cos(yy * 0.15));
  for (yy = 0; yy < H / 2; yy++)
    for (x = 0; x < W / 2; x++) {
      u[yy * (W / 2) + x] = (unsigned char)(128 + 40 * sin(x * 0.3));
      v[yy * (W / 2) + x] = (unsigned char)(128 + 40 * cos(yy * 0.3));
    }
}
static double psnr(const unsigned char *a, int as, const unsigned char *b, int bs, int w, int h)
{
  double e = 0;
  int x, y;
  for (y = 0; y < h; y++)
    for (x = 0; x < w; x++) {
      double d = (double)a[y * as + x] - b[y * bs + x];
      e += d * d;
    }
  return 10 * log10(255.0 * 255.0 * w * h / (e + 1e-9));
}

int main(void)
{
  unsigned char Y[W * H], U[W * H / 4], V[W * H / 4];
  th_info info;
  th_comment tc;
  th_enc_ctx *enc;
  ogg_packet op, pk[8];
  unsigned char *store[8];
  int n = 0, i, f;
  th_info di;
  th_comment dc;
  th_setup_info *ds = NULL;
  th_dec_ctx *dec;

  th_info_init(&info);
  info.frame_width = W;
  info.frame_height = H;
  info.pic_width = W;
  info.pic_height = H;
  info.fps_numerator = 25;
  info.fps_denominator = 1;
  info.quality = 48;
  info.keyframe_granule_shift = 6;
  info.pixel_fmt = TH_PF_420;
  th_comment_init(&tc);
  th_comment_add_tag(&tc, "TITLE", "abi test");
  enc = th_encode_alloc(&info);
  assert(enc);
  for (i = 1; i <= 3; i++) {
    assert(th_encode_flushheader(enc, &tc, &op) == i);
    assert(th_packet_isheader(&op));
    store[n] = (unsigned char *)malloc((size_t)op.bytes);
    memcpy(store[n], op.packet, (size_t)op.bytes);
    pk[n] = op;
    pk[n].packet = store[n];
    n++;
  }
  assert(th_encode_flushheader(enc, &tc, &op) == 0);
  for (f = 0; f < 5; f++) {
    th_ycbcr_buffer yb = {{W, H, W, Y}, {W / 2, H / 2, W / 2, U}, {W / 2, H / 2, W / 2, V}};
    synth(Y, U, V, f);
    assert(th_encode_ycbcr_in(enc, yb) == 0);
    assert(th_encode_packetout(enc, f == 4, &op) == 1);
    assert(th_packet_iskeyframe(&op) == (f == 0)); /* keyframe first, then predicted frames */
    assert(op.granulepos == ((ogg_int64_t)1 << 6) + f);
    store[n] = (unsigned char *)malloc((size_t)op.bytes);
    memcpy(store[n], op.packet, (size_t)op.bytes);
    pk[n] = op;
    pk[n].packet = store[n];
    n++;
  }
  th_encode_free(enc);

  /* decode through the th_* API */
  th_info_init(&di);
  th_comment_init(&dc);
  for (i = 0; i < 3; i++) assert(th_decode_headerin(&di, &dc, &ds, &pk[i]) > 0);
  assert(th_comment_query_count(&dc, "TITLE") == 1 && !strcmp(th_comment_query(&dc, "TITLE", 0), "abi test"));
  dec = th_decode_alloc(&di, ds);
  assert(dec);
  for (i = 3; i < n; i++) {
    th_ycbcr_buffer yb;
    ogg_int64_t g;
    double p;
    assert(th_decode_packetin(dec, &pk[i], &g) == 0);
    assert(th_decode_ycbcr_out(dec, yb) == 0);
    synth(Y, U, V, i - 3);
    p = psnr(Y, W, yb[0].data, yb[0].stride, W, H);
    assert(yb[0].stride > 0);
    assert(p > 33.0);
    assert(psnr(U, W / 2, yb[1].data, yb[1].stride, W / 2, H / 2) > 33.0);
  }
  th_decode_free(dec);
  th_setup_free(ds);
  th_comment_clear(&dc);

  /* decode through the legacy API */
  {
    theora_info li;
    theora_comment lc;
    theora_state ls;
    yuv_buffer yv;
    theora_info_init(&li);
    theora_comment_init(&lc);
    for (i = 0; i < 3; i++) assert(theora_decode_header(&li, &lc, &pk[i]) == 0);
    assert(theora_decode_init(&ls, &li) == 0);
    assert(li.width == W && li.height == H);
    for (i = 3; i < n; i++) {
      assert(theora_decode_packetin(&ls, &pk[i]) == 0);
      assert(theora_decode_YUVout(&ls, &yv) == 0);
      synth(Y, U, V, i - 3);
      assert(psnr(Y, W, yv.y, yv.y_stride, W, H) > 33.0);
      assert(theora_granule_frame(&ls, ls.granulepos) == i - 3);
    }
    theora_clear(&ls);
    theora_comment_clear(&lc);
    theora_info_clear(&li);
  }
  for (i = 0; i < n; i++) free(store[i]);

  /* encode through the legacy API, decode through th_* */
  {
    theora_info li;
    theora_state ls;
    theora_comment lc;
    yuv_buffer yv;
    ogg_packet lp[5];
    int m = 0;
    theora_info_init(&li);
    li.width = W;
    li.height = H;
    li.frame_width = W;
    li.frame_height = H;
    li.fps_numerator = 30;
    li.fps_denominator = 1;
    li.quality = 40;
    li.pixelformat = OC_PF_420;
    li.keyframe_frequency_force = 64;
    assert(theora_encode_init(&ls, &li) == 0);
    theora_comment_init(&lc);
    assert(theora_encode_header(&ls, &op) == 0);
    store[0] = (unsigned char *)malloc((size_t)op.bytes);
    memcpy(store[0], op.packet, (size_t)op.bytes);
    lp[m] = op;
    lp[m++].packet = store[0];
    assert(theora_encode_comment(&lc, &op) == 0);
    store[1] = (unsigned char *)malloc((size_t)op.bytes);
    memcpy(store[1], op.packet, (size_t)op.bytes);
    lp[m] = op;
    lp[m++].packet = store[1];
    free(op.packet);
    assert(theora_encode_tables(&ls, &op) == 0);
    store[2] = (unsigned char *)malloc((size_t)op.bytes);
    memcpy(store[2], op.packet, (size_t)op.bytes);
    lp[m] = op;
    lp[m++].packet = store[2];
    yv.y_width = W;
    yv.y_height = H;
    yv.y_stride = W;
    yv.uv_width = W / 2;
    yv.uv_height = H / 2;
    yv.uv_stride = W / 2;
    yv.y = Y;
    yv.u = U;
    yv.v = V;
    synth(Y, U, V, 5);
    assert(theora_encode_YUVin(&ls, &yv) == 0);
    assert(theora_encode_packetout(&ls, 1, &op) == 1);
    store[3] = (unsigned char *)malloc((size_t)op.bytes);
    memcpy(store[3], op.packet, (size_t)op.bytes);
    lp[m] = op;
    lp[m++].packet = store[3];
    theora_clear(&ls);
    theora_comment_clear(&lc);
    theora_info_clear(&li);
    th_info_init(&di);
    th_comment_init(&dc);
    ds = NULL;
    for (i = 0; i < 3; i++) assert(th_decode_headerin(&di, &dc, &ds, &lp[i]) > 0);
    dec = th_decode_alloc(&di, ds);
    assert(dec);
    {
      th_ycbcr_buffer yb;
      ogg_int64_t g;
      assert(th_decode_packetin(dec, &lp[3], &g) == 0);
      assert(th_decode_ycbcr_out(dec, yb) == 0);
      assert(psnr(Y, W, yb[0].data, yb[0].stride, W, H) > 30.0);
    }
    th_decode_free(dec);
    th_setup_free(ds);
    th_comment_clear(&dc);
    for (i = 0; i < 4; i++) free(store[i]);
  }
  th_comment_clear(&tc);
  puts("theora abi ok");
  return 0;
}
