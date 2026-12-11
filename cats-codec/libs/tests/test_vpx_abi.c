/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libvpx ABI test: configuration defaults, image helpers, VP8/VP9 encode -> decode round trips
 * and, when a real libvpx.so.9 is installed, bit-exact comparison of the decoder output.
 */
#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vpx/vpx_decoder.h"
#include "vpx/vpx_encoder.h"
#include "vpx/vp8cx.h"
#include "vpx/vp8dx.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct {
  void *h;
  int (*vpx_codec_version)(void);
  const char *(*vpx_codec_version_str)(void);
  const char *(*vpx_codec_err_to_string)(vpx_codec_err_t);
  vpx_codec_caps_t (*vpx_codec_get_caps)(vpx_codec_iface_t *);
  vpx_codec_err_t (*vpx_codec_enc_config_default)(vpx_codec_iface_t *, vpx_codec_enc_cfg_t *, unsigned);
  vpx_codec_err_t (*vpx_codec_enc_init_ver)(vpx_codec_ctx_t *, vpx_codec_iface_t *, const vpx_codec_enc_cfg_t *, vpx_codec_flags_t, int);
  vpx_codec_err_t (*vpx_codec_dec_init_ver)(vpx_codec_ctx_t *, vpx_codec_iface_t *, const vpx_codec_dec_cfg_t *, vpx_codec_flags_t, int);
  vpx_codec_err_t (*vpx_codec_encode)(vpx_codec_ctx_t *, const vpx_image_t *, vpx_codec_pts_t, unsigned long, vpx_enc_frame_flags_t, vpx_enc_deadline_t);
  const vpx_codec_cx_pkt_t *(*vpx_codec_get_cx_data)(vpx_codec_ctx_t *, vpx_codec_iter_t *);
  vpx_codec_err_t (*vpx_codec_destroy)(vpx_codec_ctx_t *);
  vpx_codec_err_t (*vpx_codec_peek_stream_info)(vpx_codec_iface_t *, const uint8_t *, unsigned, vpx_codec_stream_info_t *);
  vpx_codec_err_t (*vpx_codec_decode)(vpx_codec_ctx_t *, const uint8_t *, unsigned, void *, long);
  vpx_image_t *(*vpx_codec_get_frame)(vpx_codec_ctx_t *, vpx_codec_iter_t *);
  vpx_codec_iface_t *(*vpx_codec_vp8_cx)(void);
  vpx_codec_iface_t *(*vpx_codec_vp8_dx)(void);
  vpx_codec_iface_t *(*vpx_codec_vp9_cx)(void);
  vpx_codec_iface_t *(*vpx_codec_vp9_dx)(void);
  vpx_image_t *(*vpx_img_alloc)(vpx_image_t *, vpx_img_fmt_t, unsigned, unsigned, unsigned);
  vpx_image_t *(*vpx_img_wrap)(vpx_image_t *, vpx_img_fmt_t, unsigned, unsigned, unsigned, unsigned char *);
  int (*vpx_img_set_rect)(vpx_image_t *, unsigned, unsigned, unsigned, unsigned);
  void (*vpx_img_flip)(vpx_image_t *);
  void (*vpx_img_free)(vpx_image_t *);
} api_t;

static int load_api(api_t *a, const char *path)
{
  memset(a, 0, sizeof *a);
  a->h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!a->h) return 0;
  *(void **)&a->vpx_codec_version = dlsym(a->h, "vpx_codec_version");
  if (!a->vpx_codec_version) return 0;
  *(void **)&a->vpx_codec_version_str = dlsym(a->h, "vpx_codec_version_str");
  if (!a->vpx_codec_version_str) return 0;
  *(void **)&a->vpx_codec_err_to_string = dlsym(a->h, "vpx_codec_err_to_string");
  if (!a->vpx_codec_err_to_string) return 0;
  *(void **)&a->vpx_codec_get_caps = dlsym(a->h, "vpx_codec_get_caps");
  if (!a->vpx_codec_get_caps) return 0;
  *(void **)&a->vpx_codec_enc_config_default = dlsym(a->h, "vpx_codec_enc_config_default");
  if (!a->vpx_codec_enc_config_default) return 0;
  *(void **)&a->vpx_codec_enc_init_ver = dlsym(a->h, "vpx_codec_enc_init_ver");
  if (!a->vpx_codec_enc_init_ver) return 0;
  *(void **)&a->vpx_codec_dec_init_ver = dlsym(a->h, "vpx_codec_dec_init_ver");
  if (!a->vpx_codec_dec_init_ver) return 0;
  *(void **)&a->vpx_codec_encode = dlsym(a->h, "vpx_codec_encode");
  if (!a->vpx_codec_encode) return 0;
  *(void **)&a->vpx_codec_get_cx_data = dlsym(a->h, "vpx_codec_get_cx_data");
  if (!a->vpx_codec_get_cx_data) return 0;
  *(void **)&a->vpx_codec_destroy = dlsym(a->h, "vpx_codec_destroy");
  if (!a->vpx_codec_destroy) return 0;
  *(void **)&a->vpx_codec_peek_stream_info = dlsym(a->h, "vpx_codec_peek_stream_info");
  if (!a->vpx_codec_peek_stream_info) return 0;
  *(void **)&a->vpx_codec_decode = dlsym(a->h, "vpx_codec_decode");
  if (!a->vpx_codec_decode) return 0;
  *(void **)&a->vpx_codec_get_frame = dlsym(a->h, "vpx_codec_get_frame");
  if (!a->vpx_codec_get_frame) return 0;
  *(void **)&a->vpx_codec_vp8_cx = dlsym(a->h, "vpx_codec_vp8_cx");
  if (!a->vpx_codec_vp8_cx) return 0;
  *(void **)&a->vpx_codec_vp8_dx = dlsym(a->h, "vpx_codec_vp8_dx");
  if (!a->vpx_codec_vp8_dx) return 0;
  *(void **)&a->vpx_codec_vp9_cx = dlsym(a->h, "vpx_codec_vp9_cx");
  if (!a->vpx_codec_vp9_cx) return 0;
  *(void **)&a->vpx_codec_vp9_dx = dlsym(a->h, "vpx_codec_vp9_dx");
  if (!a->vpx_codec_vp9_dx) return 0;
  *(void **)&a->vpx_img_alloc = dlsym(a->h, "vpx_img_alloc");
  if (!a->vpx_img_alloc) return 0;
  *(void **)&a->vpx_img_wrap = dlsym(a->h, "vpx_img_wrap");
  if (!a->vpx_img_wrap) return 0;
  *(void **)&a->vpx_img_set_rect = dlsym(a->h, "vpx_img_set_rect");
  if (!a->vpx_img_set_rect) return 0;
  *(void **)&a->vpx_img_flip = dlsym(a->h, "vpx_img_flip");
  if (!a->vpx_img_flip) return 0;
  *(void **)&a->vpx_img_free = dlsym(a->h, "vpx_img_free");
  if (!a->vpx_img_free) return 0;
  return 1;
}

static api_t A;

static int load_oracle(api_t *o)
{
  const char *p = getenv("CATS_VPX_ORACLE"); /* a copy of the genuine libvpx.so.9 */
  return p && load_api(o, p);
}

static void make_frame(vpx_image_t *img, int w, int h, int t)
{
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      int v = 128 + (int)(70 * sin((x + 3 * t) * 0.11) * cos(y * 0.09)) + ((x * 7 + y * 13 + t) % 5);
      if (x > 20 + 2 * t && x < 44 + 2 * t && y > 10 && y < 34) v = 220;
      img->planes[0][(size_t)y * img->stride[0] + x] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
  for (int y = 0; y < (h + 1) / 2; y++)
    for (int x = 0; x < (w + 1) / 2; x++) {
      img->planes[1][(size_t)y * img->stride[1] + x] = (uint8_t)(110 + x + t);
      img->planes[2][(size_t)y * img->stride[2] + x] = (uint8_t)(150 - y);
    }
}

static double psnr_y(const vpx_image_t *a, const vpx_image_t *b)
{
  double se = 0;
  for (unsigned y = 0; y < a->d_h; y++)
    for (unsigned x = 0; x < a->d_w; x++) {
      int d = a->planes[0][(size_t)y * a->stride[0] + x] - b->planes[0][(size_t)y * b->stride[0] + x];
      se += d * d;
    }
  se /= (double)a->d_w * a->d_h;
  return se < 1e-9 ? 99 : 10 * log10(255.0 * 255 / se);
}

static int img_same(const vpx_image_t *a, const vpx_image_t *b)
{
  if (a->fmt != b->fmt || a->d_w != b->d_w || a->d_h != b->d_h || a->bit_depth != b->bit_depth) return 0;
  for (int p = 0; p < 3; p++) {
    unsigned pw = p ? (a->d_w + a->x_chroma_shift) >> a->x_chroma_shift : a->d_w;
    unsigned ph = p ? (a->d_h + a->y_chroma_shift) >> a->y_chroma_shift : a->d_h;
    size_t bytes = pw * (a->fmt & VPX_IMG_FMT_HIGHBITDEPTH ? 2 : 1);
    for (unsigned y = 0; y < ph; y++)
      if (memcmp(a->planes[p] + (size_t)y * a->stride[p], b->planes[p] + (size_t)y * b->stride[p], bytes)) return 0;
  }
  return 1;
}

static void roundtrip(const char *name, vpx_codec_iface_t *enc, vpx_codec_iface_t *dec, api_t *o, int use_oracle, int w, int h, int br)
{
  vpx_codec_enc_cfg_t cfg;
  vpx_codec_ctx_t e, d, od;
  vpx_image_t *img = A.vpx_img_alloc(NULL, VPX_IMG_FMT_I420, (unsigned)w, (unsigned)h, 16);
  enum { N = 8 };
  uint8_t *pk[N] = {0};
  size_t pn[N] = {0};
  int npk = 0, keys = 0;
  CHECK(img);
  CHECK(A.vpx_codec_enc_config_default(enc, &cfg, 0) == VPX_CODEC_OK);
  cfg.g_w = (unsigned)w;
  cfg.g_h = (unsigned)h;
  cfg.rc_target_bitrate = (unsigned)br;
  cfg.g_lag_in_frames = 0;
  cfg.kf_max_dist = 5;
  CHECK(A.vpx_codec_enc_init_ver(&e, enc, &cfg, 0, VPX_ENCODER_ABI_VERSION) == VPX_CODEC_OK);
  for (int t = 0; t < N; t++) {
    vpx_codec_iter_t it = NULL;
    const vpx_codec_cx_pkt_t *p;
    make_frame(img, w, h, t);
    CHECK(A.vpx_codec_encode(&e, img, t, 1, t == 3 ? VPX_EFLAG_FORCE_KF : 0, VPX_DL_GOOD_QUALITY) == VPX_CODEC_OK);
    while ((p = A.vpx_codec_get_cx_data(&e, &it))) {
      if (p->kind != VPX_CODEC_CX_FRAME_PKT) continue;
      pk[npk] = (uint8_t *)malloc(p->data.frame.sz);
      memcpy(pk[npk], p->data.frame.buf, p->data.frame.sz);
      pn[npk++] = p->data.frame.sz;
      if (p->data.frame.flags & VPX_FRAME_IS_KEY) keys++;
      CHECK(p->data.frame.pts == t);
      if (t == 0 || t == 3) CHECK(p->data.frame.flags & VPX_FRAME_IS_KEY);
    }
  }
  CHECK(A.vpx_codec_encode(&e, NULL, 0, 0, 0, VPX_DL_GOOD_QUALITY) == VPX_CODEC_OK);
  CHECK(npk == N);
  CHECK(keys >= 2);
  A.vpx_codec_destroy(&e);

  {
    vpx_codec_stream_info_t si;
    memset(&si, 0, sizeof si);
    si.sz = sizeof si;
    CHECK(A.vpx_codec_peek_stream_info(dec, pk[0], (unsigned)pn[0], &si) == VPX_CODEC_OK);
    CHECK(si.is_kf && si.w == (unsigned)w && si.h == (unsigned)h);
  }
  CHECK(A.vpx_codec_dec_init_ver(&d, dec, NULL, 0, VPX_DECODER_ABI_VERSION) == VPX_CODEC_OK);
  if (use_oracle) CHECK(o->vpx_codec_dec_init_ver(&od, dec == A.vpx_codec_vp8_dx() ? o->vpx_codec_vp8_dx() : o->vpx_codec_vp9_dx(), NULL, 0, VPX_DECODER_ABI_VERSION) == VPX_CODEC_OK);
  {
    double worst = 99;
    int same = 1;
    for (int t = 0; t < npk; t++) {
      vpx_codec_iter_t it = NULL;
      vpx_image_t *g, ref;
      CHECK(A.vpx_codec_decode(&d, pk[t], (unsigned)pn[t], NULL, 0) == VPX_CODEC_OK);
      g = A.vpx_codec_get_frame(&d, &it);
      CHECK(g != NULL);
      if (!g) continue;
      CHECK(g->d_w == (unsigned)w && g->d_h == (unsigned)h && g->fmt == VPX_IMG_FMT_I420);
      CHECK(A.vpx_codec_get_frame(&d, &it) == NULL);
      if (A.vpx_img_alloc(&ref, VPX_IMG_FMT_I420, (unsigned)w, (unsigned)h, 16)) {
        double q;
        make_frame(&ref, w, h, t);
        q = psnr_y(g, &ref);
        if (q < worst) worst = q;
        A.vpx_img_free(&ref);
      }
      if (use_oracle) {
        vpx_codec_iter_t oi = NULL;
        vpx_image_t *og;
        CHECK(o->vpx_codec_decode(&od, pk[t], (unsigned)pn[t], NULL, 0) == VPX_CODEC_OK);
        og = o->vpx_codec_get_frame(&od, &oi);
        CHECK(og != NULL);
        if (og && !img_same(g, og)) same = 0;
      }
    }
    printf("%s %dx%d: %d packets, %d keys, worst Y psnr %.1f dB%s\n", name, w, h, npk, keys, worst, use_oracle ? (same ? ", identical to libvpx" : ", DIFFERS from libvpx") : "");
    CHECK(worst > 22);
    CHECK(same);
  }
  A.vpx_codec_destroy(&d);
  if (use_oracle) o->vpx_codec_destroy(&od);
  for (int t = 0; t < npk; t++) free(pk[t]);
  A.vpx_img_free(img);
}

int main(int argc, char **argv)
{
  api_t o;
  int have;
  if (!load_api(&A, argc > 1 ? argv[1] : "build/libvpx.so.9")) {
    printf("cannot load the library under test: %s\n", dlerror());
    return 1;
  }
  have = load_oracle(&o);
  vpx_codec_enc_cfg_t c8, c9;
  vpx_image_t im, *a;
  uint8_t buf[64 * 64 * 4];
  CHECK(A.vpx_codec_version() == 0x010f00);
  CHECK(!strcmp(A.vpx_codec_version_str(), "v1.15.0"));
  CHECK(!strcmp(A.vpx_codec_err_to_string(VPX_CODEC_INVALID_PARAM), "Invalid parameter"));
  CHECK(A.vpx_codec_get_caps(A.vpx_codec_vp9_dx()) & VPX_CODEC_CAP_DECODER);
  CHECK(A.vpx_codec_get_caps(A.vpx_codec_vp8_cx()) & VPX_CODEC_CAP_ENCODER);

  CHECK(A.vpx_codec_enc_config_default(A.vpx_codec_vp8_cx(), &c8, 0) == VPX_CODEC_OK);
  CHECK(A.vpx_codec_enc_config_default(A.vpx_codec_vp9_cx(), &c9, 0) == VPX_CODEC_OK);
  CHECK(c8.g_w == 320 && c8.g_h == 240 && c8.rc_target_bitrate == 256 && c8.rc_min_quantizer == 4 && c8.rc_max_quantizer == 63);
  CHECK(c9.g_threads == 8 && c9.g_lag_in_frames == 25 && c9.rc_2pass_vbr_maxsection_pct == 2000 && c9.kf_max_dist == 128);
  CHECK(sizeof(vpx_codec_enc_cfg_t) == 504);
  CHECK(A.vpx_codec_enc_config_default(A.vpx_codec_vp8_dx(), &c8, 0) == VPX_CODEC_INCAPABLE);

  /* image helpers: compare against libvpx field by field */
  {
    static const vpx_img_fmt_t fmts[] = {VPX_IMG_FMT_I420, VPX_IMG_FMT_YV12, VPX_IMG_FMT_I422, VPX_IMG_FMT_I444, VPX_IMG_FMT_I440, VPX_IMG_FMT_I42016, VPX_IMG_FMT_I44416, VPX_IMG_FMT_NV12};
    for (size_t i = 0; i < sizeof fmts / sizeof *fmts; i++) {
      vpx_image_t *x = A.vpx_img_alloc(NULL, fmts[i], 37, 23, 16);
      CHECK(x && x->d_w == 37 && x->d_h == 23 && x->w >= 37 && x->h >= 23);
      if (x && have) {
        vpx_image_t *y = o.vpx_img_alloc(NULL, fmts[i], 37, 23, 16);
        CHECK(y && x->w == y->w && x->h == y->h && x->bps == y->bps && x->x_chroma_shift == y->x_chroma_shift && x->y_chroma_shift == y->y_chroma_shift &&
              x->bit_depth == y->bit_depth && x->stride[0] == y->stride[0] && x->stride[1] == y->stride[1] && x->stride[2] == y->stride[2]);
        if (y) {
          CHECK(x->planes[1] - x->planes[0] == y->planes[1] - y->planes[0]);
          CHECK(x->planes[2] - x->planes[0] == y->planes[2] - y->planes[0]);
          CHECK(A.vpx_img_set_rect(x, 3, 5, 20, 10) == 0);
          CHECK(x->planes[1] - x->planes[0] > 0);
          o.vpx_img_free(y);
        }
      }
      A.vpx_img_free(x);
    }
  }
  a = A.vpx_img_wrap(&im, VPX_IMG_FMT_I420, 32, 32, 1, buf);
  CHECK(a == &im && im.planes[0] == buf && im.stride[0] == 32 && im.planes[1] == buf + 32 * 32 && im.planes[2] == buf + 32 * 32 + 16 * 16);
  CHECK(A.vpx_img_set_rect(&im, 0, 0, 33, 32) != 0);
  A.vpx_img_flip(&im);
  CHECK(im.stride[0] == -32);
  CHECK(A.vpx_img_alloc(NULL, VPX_IMG_FMT_I420, 16, 16, 3) == NULL); /* non power-of-two alignment */

  roundtrip("vp8", A.vpx_codec_vp8_cx(), A.vpx_codec_vp8_dx(), &o, have, 64, 48, 800);
  roundtrip("vp9", A.vpx_codec_vp9_cx(), A.vpx_codec_vp9_dx(), &o, have, 64, 48, 800);
  roundtrip("vp8", A.vpx_codec_vp8_cx(), A.vpx_codec_vp8_dx(), &o, have, 131, 77, 2000);
  roundtrip("vp9", A.vpx_codec_vp9_cx(), A.vpx_codec_vp9_dx(), &o, have, 131, 77, 2000);

  /* decoder error paths */
  {
    vpx_codec_ctx_t d;
    uint8_t junk[16] = {1, 2, 3, 4};
    CHECK(A.vpx_codec_dec_init_ver(&d, A.vpx_codec_vp9_dx(), NULL, 0, VPX_DECODER_ABI_VERSION) == VPX_CODEC_OK);
    CHECK(A.vpx_codec_decode(&d, junk, sizeof junk, NULL, 0) != VPX_CODEC_OK);
    CHECK(A.vpx_codec_decode(&d, NULL, 5, NULL, 0) == VPX_CODEC_INVALID_PARAM);
    CHECK(A.vpx_codec_decode(&d, NULL, 0, NULL, 0) == VPX_CODEC_OK);
    A.vpx_codec_destroy(&d);
  }
  printf(failures ? "test_vpx_abi: %d FAILURES\n" : "test_vpx_abi: ok (%d failures)%s\n", failures, have ? " [libvpx oracle]" : " [no libvpx oracle]");
  return failures ? 1 : 0;
}
