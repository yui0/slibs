/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libvpx.so.9 compatible codec API (vpx_codec_*, vpx_img_*, vp8/vp9 encoder + decoder interfaces)
 * on top of the cats_vpx.h VP8/VP9 decoders and the cats_vpx.h VP8/VP9 stream encoders.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cats_vpx.h"
#include "vpx/vpx_decoder.h"
#include "vpx/vpx_encoder.h"
#include "vpx/vpx_image.h"
#include "vpx/vp8cx.h"
#include "vpx/vp8dx.h"

#define CVPX_VERSION_STR "v1.15.0"

struct vpx_codec_iface {
  const char *name;
  int abi_version;
  vpx_codec_caps_t caps;
  int is_vp9, is_enc;
};

#define IFACE(var, nm, caps_, vp9, enc) \
  const struct vpx_codec_iface var = {nm, VPX_CODEC_INTERNAL_ABI_VERSION, caps_, vp9, enc}

#ifndef VPX_CODEC_INTERNAL_ABI_VERSION
#define VPX_CODEC_INTERNAL_ABI_VERSION 5
#endif

IFACE(vpx_codec_vp8_cx_algo, "WebM Project VP8 Encoder " CVPX_VERSION_STR, 0x30002, 0, 1);
IFACE(vpx_codec_vp8_dx_algo, "WebM Project VP8 Decoder " CVPX_VERSION_STR, 0x140001, 0, 0);
IFACE(vpx_codec_vp9_cx_algo, "WebM Project VP9 Encoder " CVPX_VERSION_STR, 0x10006, 1, 1);
IFACE(vpx_codec_vp9_dx_algo, "WebM Project VP9 Decoder " CVPX_VERSION_STR, 0x400005, 1, 0);

vpx_codec_iface_t *vpx_codec_vp8_cx(void) { return &vpx_codec_vp8_cx_algo; }
vpx_codec_iface_t *vpx_codec_vp8_dx(void) { return &vpx_codec_vp8_dx_algo; }
vpx_codec_iface_t *vpx_codec_vp9_cx(void) { return &vpx_codec_vp9_cx_algo; }
vpx_codec_iface_t *vpx_codec_vp9_dx(void) { return &vpx_codec_vp9_dx_algo; }

/* ---------------------------------------------------------------- generic */
int vpx_codec_version(void) { return (1 << 16) | (15 << 8); }
const char *vpx_codec_version_str(void) { return CVPX_VERSION_STR; }
const char *vpx_codec_version_extra_str(void) { return ""; }
const char *vpx_codec_build_config(void) { return "--enable-cats-codec"; }

const char *vpx_codec_iface_name(vpx_codec_iface_t *iface) { return iface ? iface->name : "<invalid interface>"; }

const char *vpx_codec_err_to_string(vpx_codec_err_t err)
{
  switch (err) {
  case VPX_CODEC_OK: return "Success";
  case VPX_CODEC_ERROR: return "Unspecified internal error";
  case VPX_CODEC_MEM_ERROR: return "Memory allocation error";
  case VPX_CODEC_ABI_MISMATCH: return "ABI version mismatch";
  case VPX_CODEC_INCAPABLE: return "Codec does not implement requested capability";
  case VPX_CODEC_UNSUP_BITSTREAM: return "Bitstream not supported by this decoder";
  case VPX_CODEC_UNSUP_FEATURE: return "Bitstream required feature not supported by this decoder";
  case VPX_CODEC_CORRUPT_FRAME: return "Corrupt frame detected";
  case VPX_CODEC_INVALID_PARAM: return "Invalid parameter";
  case VPX_CODEC_LIST_END: return "End of iterated list";
  }
  return "Unrecognized error code";
}

const char *vpx_codec_error(const vpx_codec_ctx_t *ctx) { return ctx ? vpx_codec_err_to_string(ctx->err) : vpx_codec_err_to_string(VPX_CODEC_INVALID_PARAM); }

const char *vpx_codec_error_detail(const vpx_codec_ctx_t *ctx)
{
  if (ctx && ctx->err) return ctx->priv ? ctx->err_detail : NULL;
  return NULL;
}

vpx_codec_caps_t vpx_codec_get_caps(vpx_codec_iface_t *iface) { return iface ? iface->caps : 0; }

/* ---------------------------------------------------------------- private state */
typedef struct cvpx_priv {
  int is_vp9, is_enc;
  /* decoder */
  cats_vp8d *d8;
  cats_vp9d *d9;
  vpx_image_t img;
  uint8_t *dbuf;
  size_t dbuf_n;
  int img_ready, img_taken;
  unsigned si_w, si_h;
  int si_kf, corrupted;
  /* encoder */
  vpx_codec_enc_cfg_t cfg;
  cats_vpx_vp8_stream_v1646 s8;
  int s8_ok;
  cats_vpx_vp9_stream_v1611 *s9;
  uint8_t *obuf;
  size_t obuf_n;
  uint8_t *yuv;
  size_t yuv_n;
  vpx_codec_cx_pkt_t pkt;
  int pkt_ready, pkt_taken;
  int cq_level, last_q, force_next_key;
  uint64_t frames;
} cvpx_priv;

static vpx_codec_err_t cvpx_err(vpx_codec_ctx_t *ctx, vpx_codec_err_t e, const char *detail)
{
  if (ctx) {
    ctx->err = e;
    ctx->err_detail = e ? detail : NULL;
  }
  return e;
}

vpx_codec_err_t vpx_codec_destroy(vpx_codec_ctx_t *ctx)
{
  if (!ctx) return VPX_CODEC_INVALID_PARAM;
  if (!ctx->iface || !ctx->priv) return cvpx_err(ctx, VPX_CODEC_ERROR, NULL);
  {
    cvpx_priv *p = (cvpx_priv *)ctx->priv;
    cats_vp8d_free(p->d8);
    cats_vp9d_free(p->d9);
    cats_vpx_vp8_stream_destroy_v1646(&p->s8);
    cats_vpx_vp9_stream_destroy_v1611(p->s9);
    free(p->dbuf);
    free(p->obuf);
    free(p->yuv);
    free(p);
  }
  ctx->iface = NULL;
  ctx->name = NULL;
  ctx->priv = NULL;
  return cvpx_err(ctx, VPX_CODEC_OK, NULL);
}

/* ---------------------------------------------------------------- vpx_image */
static unsigned cvpx_align_dim(unsigned d, unsigned ss, unsigned size_align)
{
  unsigned align = (1u << ss) - 1;
  align = (size_align - 1 > align) ? (size_align - 1) : align;
  return (d + align) & ~align;
}

static vpx_image_t *cvpx_img_helper(vpx_image_t *img, vpx_img_fmt_t fmt, unsigned d_w, unsigned d_h, unsigned buf_align, unsigned stride_align,
                                    unsigned char *img_data)
{
  unsigned h, w, s, xcs, ycs, bps, bit_depth, stride_in_bytes;
  if (!buf_align) buf_align = 1;
  if (buf_align & (buf_align - 1)) goto fail;
  if (!stride_align) stride_align = 1;
  if (stride_align & (stride_align - 1)) goto fail;
  switch (fmt) {
  case VPX_IMG_FMT_I420:
  case VPX_IMG_FMT_YV12:
  case VPX_IMG_FMT_NV12: bps = 12; break;
  case VPX_IMG_FMT_I422:
  case VPX_IMG_FMT_I440: bps = 16; break;
  case VPX_IMG_FMT_I444: bps = 24; break;
  case VPX_IMG_FMT_I42016: bps = 24; break;
  case VPX_IMG_FMT_I42216:
  case VPX_IMG_FMT_I44016: bps = 32; break;
  case VPX_IMG_FMT_I44416: bps = 48; break;
  default: bps = 16; break;
  }
  bit_depth = (fmt & VPX_IMG_FMT_HIGHBITDEPTH) ? 16 : 8;
  switch (fmt) {
  case VPX_IMG_FMT_I420:
  case VPX_IMG_FMT_YV12:
  case VPX_IMG_FMT_I422:
  case VPX_IMG_FMT_I42016:
  case VPX_IMG_FMT_I42216: xcs = 1; break;
  default: xcs = 0; break;
  }
  switch (fmt) {
  case VPX_IMG_FMT_I420:
  case VPX_IMG_FMT_NV12:
  case VPX_IMG_FMT_I440:
  case VPX_IMG_FMT_YV12:
  case VPX_IMG_FMT_I42016:
  case VPX_IMG_FMT_I44016: ycs = 1; break;
  default: ycs = 0; break;
  }
  w = cvpx_align_dim(d_w, xcs, 1);
  h = cvpx_align_dim(d_h, ycs, 1);
  s = (fmt & VPX_IMG_FMT_PLANAR) ? w : bps * w / 8;
  if (fmt & VPX_IMG_FMT_HIGHBITDEPTH) s *= 2;
  stride_in_bytes = (s + stride_align - 1) & ~(stride_align - 1);
  if (!img) {
    img = (vpx_image_t *)calloc(1, sizeof(vpx_image_t));
    if (!img) goto fail;
    img->self_allocd = 1;
  } else memset(img, 0, sizeof(vpx_image_t));
  img->img_data = img_data;
  if (!img_data) {
    uint64_t alloc_size = (fmt & VPX_IMG_FMT_PLANAR) ? (uint64_t)h * stride_in_bytes * bps / ((fmt & VPX_IMG_FMT_HIGHBITDEPTH) ? 16 : 8) : (uint64_t)h * stride_in_bytes;
    void *m = NULL;
    if (alloc_size != (size_t)alloc_size) goto fail;
    if (posix_memalign(&m, buf_align < sizeof(void *) ? sizeof(void *) : buf_align, (size_t)alloc_size)) m = NULL;
    img->img_data = (uint8_t *)m;
    img->img_data_owner = 1;
  }
  if (!img->img_data) goto fail;
  img->fmt = fmt;
  img->bit_depth = bit_depth;
  img->w = w;
  img->h = h;
  img->x_chroma_shift = xcs;
  img->y_chroma_shift = ycs;
  img->bps = (int)bps;
  img->stride[VPX_PLANE_Y] = img->stride[VPX_PLANE_ALPHA] = (int)stride_in_bytes;
  img->stride[VPX_PLANE_U] = img->stride[VPX_PLANE_V] = (int)(stride_in_bytes >> xcs);
  if (!vpx_img_set_rect(img, 0, 0, d_w, d_h)) return img;
fail:
  vpx_img_free(img);
  return NULL;
}

vpx_image_t *vpx_img_alloc(vpx_image_t *img, vpx_img_fmt_t fmt, unsigned int d_w, unsigned int d_h, unsigned int align)
{
  return cvpx_img_helper(img, fmt, d_w, d_h, align, align, NULL);
}

vpx_image_t *vpx_img_wrap(vpx_image_t *img, vpx_img_fmt_t fmt, unsigned int d_w, unsigned int d_h, unsigned int stride_align, unsigned char *img_data)
{
  return cvpx_img_helper(img, fmt, d_w, d_h, 1, stride_align, img_data);
}

int vpx_img_set_rect(vpx_image_t *img, unsigned int x, unsigned int y, unsigned int w, unsigned int h)
{
  if (x + w <= img->w && y + h <= img->h) {
    img->d_w = w;
    img->d_h = h;
    if (!(img->fmt & VPX_IMG_FMT_PLANAR)) {
      img->planes[VPX_PLANE_PACKED] = img->img_data + x * img->bps / 8 + y * img->stride[VPX_PLANE_PACKED];
    } else {
      const int bps = (img->fmt & VPX_IMG_FMT_HIGHBITDEPTH) ? 2 : 1;
      uint8_t *data = img->img_data;
      if (img->fmt & VPX_IMG_FMT_HAS_ALPHA) {
        img->planes[VPX_PLANE_ALPHA] = data + x * bps + y * img->stride[VPX_PLANE_ALPHA];
        data += (size_t)img->h * img->stride[VPX_PLANE_ALPHA];
      }
      img->planes[VPX_PLANE_Y] = data + x * bps + y * img->stride[VPX_PLANE_Y];
      data += (size_t)img->h * img->stride[VPX_PLANE_Y];
      if (img->fmt == VPX_IMG_FMT_NV12) {
        img->planes[VPX_PLANE_U] = data + (x >> img->x_chroma_shift) + (y >> img->y_chroma_shift) * img->stride[VPX_PLANE_U];
        img->planes[VPX_PLANE_V] = img->planes[VPX_PLANE_U] + 1;
      } else if (!(img->fmt & VPX_IMG_FMT_UV_FLIP)) {
        img->planes[VPX_PLANE_U] = data + (x >> img->x_chroma_shift) * bps + (y >> img->y_chroma_shift) * img->stride[VPX_PLANE_U];
        data += (size_t)(img->h >> img->y_chroma_shift) * img->stride[VPX_PLANE_U];
        img->planes[VPX_PLANE_V] = data + (x >> img->x_chroma_shift) * bps + (y >> img->y_chroma_shift) * img->stride[VPX_PLANE_V];
      } else {
        img->planes[VPX_PLANE_V] = data + (x >> img->x_chroma_shift) * bps + (y >> img->y_chroma_shift) * img->stride[VPX_PLANE_V];
        data += (size_t)(img->h >> img->y_chroma_shift) * img->stride[VPX_PLANE_V];
        img->planes[VPX_PLANE_U] = data + (x >> img->x_chroma_shift) * bps + (y >> img->y_chroma_shift) * img->stride[VPX_PLANE_U];
      }
    }
    return 0;
  }
  return -1;
}

void vpx_img_flip(vpx_image_t *img)
{
  img->planes[VPX_PLANE_Y] += (signed)(img->d_h - 1) * img->stride[VPX_PLANE_Y];
  img->stride[VPX_PLANE_Y] = -img->stride[VPX_PLANE_Y];
  img->planes[VPX_PLANE_U] += (signed)((img->d_h >> img->y_chroma_shift) - 1) * img->stride[VPX_PLANE_U];
  img->stride[VPX_PLANE_U] = -img->stride[VPX_PLANE_U];
  img->planes[VPX_PLANE_V] += (signed)((img->d_h >> img->y_chroma_shift) - 1) * img->stride[VPX_PLANE_V];
  img->stride[VPX_PLANE_V] = -img->stride[VPX_PLANE_V];
  img->planes[VPX_PLANE_ALPHA] += (signed)(img->d_h - 1) * img->stride[VPX_PLANE_ALPHA];
  img->stride[VPX_PLANE_ALPHA] = -img->stride[VPX_PLANE_ALPHA];
}

void vpx_img_free(vpx_image_t *img)
{
  if (img) {
    if (img->img_data && img->img_data_owner) free(img->img_data);
    if (img->self_allocd) free(img);
  }
}

/* ---------------------------------------------------------------- decoder */
static int cvpx_vp8_peek(const uint8_t *d, size_t n, vpx_codec_stream_info_t *si)
{
  si->is_kf = 0;
  si->w = si->h = 0;
  if (n < 3) return VPX_CODEC_UNSUP_BITSTREAM;
  si->is_kf = !(d[0] & 1);
  if (si->is_kf) {
    if (n < 10) return VPX_CODEC_UNSUP_BITSTREAM;
    if (d[3] != 0x9d || d[4] != 0x01 || d[5] != 0x2a) return VPX_CODEC_UNSUP_BITSTREAM;
    si->w = ((d[7] << 8) | d[6]) & 0x3fff;
    si->h = ((d[9] << 8) | d[8]) & 0x3fff;
    if (!(si->h && si->w)) return VPX_CODEC_CORRUPT_FRAME;
  }
  return VPX_CODEC_OK;
}

static int cvpx_vp9_peek_frame(const uint8_t *d, size_t n, vpx_codec_stream_info_t *si)
{
  unsigned profile, pos = 0;
  int kf, intra_only = 0;
  uint64_t bits = 0;
  (void)bits;
  si->is_kf = 0;
  si->w = si->h = 0;
  if (n < 1 || (d[0] >> 6) != 2) return VPX_CODEC_UNSUP_BITSTREAM;
#define RB(nb, out)                                                       \
  do {                                                                    \
    unsigned v_ = 0;                                                      \
    for (int k_ = 0; k_ < (nb); k_++, pos++) {                            \
      if ((pos >> 3) >= n) return VPX_CODEC_UNSUP_BITSTREAM;              \
      v_ = (v_ << 1) | ((d[pos >> 3] >> (7 - (pos & 7))) & 1);            \
    }                                                                     \
    (out) = v_;                                                           \
  } while (0)
  {
    unsigned lo, hi, se, ft, sf, er, v;
    RB(2, v);
    RB(1, lo);
    RB(1, hi);
    profile = (hi << 1) + lo;
    if (profile == 3) RB(1, v);
    RB(1, se);
    if (se) return VPX_CODEC_OK;
    RB(1, ft);
    RB(1, sf);
    RB(1, er);
    kf = ft == 0;
    if (kf) {
      unsigned s0, s1, s2;
      RB(8, s0);
      RB(8, s1);
      RB(8, s2);
      if (s0 != 0x49 || s1 != 0x83 || s2 != 0x42) return VPX_CODEC_UNSUP_BITSTREAM;
    } else {
      if (!sf) RB(1, intra_only);
      if (!er) RB(2, v);
      if (intra_only) {
        unsigned s0, s1, s2;
        RB(8, s0);
        RB(8, s1);
        RB(8, s2);
        if (s0 != 0x49 || s1 != 0x83 || s2 != 0x42) return VPX_CODEC_UNSUP_BITSTREAM;
      }
    }
    if (kf || intra_only) {
      unsigned w, h, cs;
      if (kf || profile > 0) {
        if (profile >= 2) RB(1, v);
        RB(3, cs);
        if (cs != 7) {
          RB(1, v);
          if (profile == 1 || profile == 3) RB(3, v);
        } else if (profile == 1 || profile == 3) RB(1, v);
      }
      if (intra_only) RB(8, v); /* refresh_frame_flags */
      RB(16, w);
      RB(16, h);
      si->w = w + 1;
      si->h = h + 1;
    }
    si->is_kf = kf;
  }
#undef RB
  return VPX_CODEC_OK;
}

static int cvpx_vp9_peek(const uint8_t *d, size_t n, vpx_codec_stream_info_t *si)
{
  size_t first = n;
  if (n && (d[n - 1] & 0xe0) == 0xc0) {
    int cnt = (d[n - 1] & 7) + 1, mag = ((d[n - 1] >> 3) & 3) + 1;
    size_t idx = 2 + (size_t)mag * cnt;
    if (n >= idx && d[n - idx] == d[n - 1]) {
      size_t s = 0;
      for (int j = 0; j < mag; j++) s |= (size_t)d[n - idx + 1 + j] << (j * 8);
      first = s;
      if (first > n - idx) return VPX_CODEC_UNSUP_BITSTREAM;
    }
  }
  return cvpx_vp9_peek_frame(d, first, si);
}

vpx_codec_err_t vpx_codec_peek_stream_info(vpx_codec_iface_t *iface, const uint8_t *data, unsigned int data_sz, vpx_codec_stream_info_t *si)
{
  vpx_codec_err_t res;
  if (!iface || !data || !data_sz || !si || si->sz < sizeof(vpx_codec_stream_info_t)) return VPX_CODEC_INVALID_PARAM;
  if (iface->is_enc) return VPX_CODEC_INCAPABLE;
  res = (vpx_codec_err_t)(iface->is_vp9 ? cvpx_vp9_peek(data, data_sz, si) : cvpx_vp8_peek(data, data_sz, si));
  return res;
}

vpx_codec_err_t vpx_codec_get_stream_info(vpx_codec_ctx_t *ctx, vpx_codec_stream_info_t *si)
{
  vpx_codec_err_t res;
  if (!ctx || !si || si->sz < sizeof(vpx_codec_stream_info_t)) res = VPX_CODEC_INVALID_PARAM;
  else if (!ctx->iface || !ctx->priv) res = VPX_CODEC_ERROR;
  else if (ctx->iface->is_enc) res = VPX_CODEC_INCAPABLE;
  else {
    cvpx_priv *p = (cvpx_priv *)ctx->priv;
    si->w = p->si_w;
    si->h = p->si_h;
    si->is_kf = (unsigned)p->si_kf;
    res = VPX_CODEC_OK;
  }
  return cvpx_err(ctx, res, NULL);
}

vpx_codec_err_t vpx_codec_dec_init_ver(vpx_codec_ctx_t *ctx, vpx_codec_iface_t *iface, const vpx_codec_dec_cfg_t *cfg, vpx_codec_flags_t flags, int ver)
{
  cvpx_priv *p;
  vpx_codec_err_t res;
  if (ver != VPX_DECODER_ABI_VERSION) res = VPX_CODEC_ABI_MISMATCH;
  else if (!ctx || !iface) res = VPX_CODEC_INVALID_PARAM;
  else if (iface->abi_version != VPX_CODEC_INTERNAL_ABI_VERSION) res = VPX_CODEC_ABI_MISMATCH;
  else if (!(iface->caps & VPX_CODEC_CAP_DECODER)) res = VPX_CODEC_INCAPABLE;
  else if ((flags & VPX_CODEC_USE_POSTPROC) && !(iface->caps & VPX_CODEC_CAP_POSTPROC)) res = VPX_CODEC_INCAPABLE;
  else if ((flags & VPX_CODEC_USE_ERROR_CONCEALMENT) && !(iface->caps & VPX_CODEC_CAP_ERROR_CONCEALMENT)) res = VPX_CODEC_INCAPABLE;
  else if ((flags & VPX_CODEC_USE_INPUT_FRAGMENTS) && !(iface->caps & VPX_CODEC_CAP_INPUT_FRAGMENTS)) res = VPX_CODEC_INCAPABLE;
  else {
    memset(ctx, 0, sizeof(*ctx));
    ctx->iface = iface;
    ctx->name = iface->name;
    ctx->init_flags = flags;
    ctx->config.dec = cfg;
    p = (cvpx_priv *)calloc(1, sizeof *p);
    if (!p) return cvpx_err(ctx, VPX_CODEC_MEM_ERROR, NULL);
    p->is_vp9 = iface->is_vp9;
    if (p->is_vp9) p->d9 = cats_vp9d_create();
    else p->d8 = cats_vp8d_create();
    if (!p->d8 && !p->d9) {
      free(p);
      return cvpx_err(ctx, VPX_CODEC_MEM_ERROR, NULL);
    }
    ctx->priv = (vpx_codec_priv_t *)p;
    return cvpx_err(ctx, VPX_CODEC_OK, NULL);
  }
  if (ctx) ctx->err = res;
  return res;
}

static void cvpx_fill_img(vpx_image_t *img, vpx_img_fmt_t fmt, unsigned w, unsigned h, int xcs, int ycs, int bps, int bd)
{
  memset(img, 0, sizeof *img);
  img->fmt = fmt;
  img->cs = VPX_CS_UNKNOWN;
  img->range = VPX_CR_STUDIO_RANGE;
  img->w = (w + 7) & ~7u;
  img->h = (h + 7) & ~7u;
  img->bit_depth = (unsigned)bd;
  img->d_w = w;
  img->d_h = h;
  img->r_w = w;
  img->r_h = h;
  img->x_chroma_shift = (unsigned)xcs;
  img->y_chroma_shift = (unsigned)ycs;
  img->bps = bps;
}

static int cvpx_make_image(cvpx_priv *p)
{
  vpx_image_t *img = &p->img;
  if (!p->is_vp9) {
    cats_vp8d *d = p->d8;
    cvpx_fill_img(img, VPX_IMG_FMT_I420, d->width, d->height, 1, 1, 12, 8);
    for (int i = 0; i < 3; i++) {
      img->planes[i] = d->fr[0]->plane[i];
      img->stride[i] = (int)d->fr[0]->stride[i];
    }
    return 0;
  }
  {
    const cats_vp9d_frame *f = p->d9->out;
    unsigned w = (unsigned)f->w, h = (unsigned)f->h;
    unsigned cw = f->ssx ? (w + 1) >> 1 : w, chh = f->ssy ? (h + 1) >> 1 : h;
    vpx_img_fmt_t fmt;
    if (f->bd > 8) {
      fmt = f->ssx && f->ssy ? VPX_IMG_FMT_I42016 : f->ssx ? VPX_IMG_FMT_I42216 : f->ssy ? VPX_IMG_FMT_I44016 : VPX_IMG_FMT_I44416;
      cvpx_fill_img(img, fmt, w, h, f->ssx, f->ssy, f->ssx && f->ssy ? 24 : (f->ssx || f->ssy) ? 32 : 48, f->bd);
      for (int i = 0; i < 3; i++) {
        img->planes[i] = (uint8_t *)f->p[i];
        img->stride[i] = f->stride[i] * 2;
      }
      return 0;
    }
    fmt = f->ssx && f->ssy ? VPX_IMG_FMT_I420 : f->ssx ? VPX_IMG_FMT_I422 : f->ssy ? VPX_IMG_FMT_I440 : VPX_IMG_FMT_I444;
    cvpx_fill_img(img, fmt, w, h, f->ssx, f->ssy, f->ssx && f->ssy ? 12 : (f->ssx || f->ssy) ? 16 : 24, 8);
    {
      size_t ys = (w + 31u) & ~31u, cs = (cw + 31u) & ~31u;
      size_t need = ys * h + 2 * cs * chh;
      if (need > p->dbuf_n) {
        uint8_t *nb = (uint8_t *)realloc(p->dbuf, need);
        if (!nb) return -1;
        p->dbuf = nb;
        p->dbuf_n = need;
      }
      img->planes[0] = p->dbuf;
      img->planes[1] = p->dbuf + ys * h;
      img->planes[2] = p->dbuf + ys * h + cs * chh;
      img->stride[0] = (int)ys;
      img->stride[1] = img->stride[2] = (int)cs;
      for (int pl = 0; pl < 3; pl++) {
        unsigned pw = pl ? cw : w, ph = pl ? chh : h;
        for (unsigned y = 0; y < ph; y++) {
          uint8_t *dst = img->planes[pl] + (size_t)y * img->stride[pl];
          const uint16_t *src = f->p[pl] + (size_t)y * f->stride[pl];
          for (unsigned x = 0; x < pw; x++) dst[x] = (uint8_t)src[x];
        }
      }
    }
  }
  return 0;
}

vpx_codec_err_t vpx_codec_decode(vpx_codec_ctx_t *ctx, const uint8_t *data, unsigned int data_sz, void *user_priv, long deadline)
{
  vpx_codec_err_t res;
  cvpx_priv *p;
  (void)user_priv;
  (void)deadline;
  if (!ctx || (!data && data_sz) || (data && !data_sz)) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, NULL);
  if (!ctx->iface || !ctx->priv) return cvpx_err(ctx, VPX_CODEC_ERROR, NULL);
  if (!(ctx->iface->caps & VPX_CODEC_CAP_DECODER)) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, NULL);
  p = (cvpx_priv *)ctx->priv;
  p->img_ready = 0;
  p->img_taken = 0;
  if (!data) return cvpx_err(ctx, VPX_CODEC_OK, NULL); /* flush */
  {
    vpx_codec_stream_info_t si;
    memset(&si, 0, sizeof si);
    si.sz = sizeof si;
    if (!p->si_w) {
      /* the first frame must be a key frame (or VP9 intra-only) */
      res = (vpx_codec_err_t)(p->is_vp9 ? cvpx_vp9_peek(data, data_sz, &si) : cvpx_vp8_peek(data, data_sz, &si));
      if (res != VPX_CODEC_OK) return cvpx_err(ctx, res, "Failed to parse bitstream");
      if (!si.is_kf && !(p->is_vp9 && si.w)) return cvpx_err(ctx, VPX_CODEC_ERROR, "Bitstream does not start with a key frame");
    }
  }
  if (p->is_vp9) {
    int rc = cats_vp9d_decode(p->d9, data, data_sz);
    if (rc) {
      p->corrupted = 1;
      return cvpx_err(ctx, rc == -5 ? VPX_CODEC_MEM_ERROR : VPX_CODEC_CORRUPT_FRAME, "Failed to decode frame");
    }
    if (p->d9->out) {
      p->si_w = (unsigned)p->d9->out->w;
      p->si_h = (unsigned)p->d9->out->h;
    } else if (p->d9->width) {
      p->si_w = (unsigned)p->d9->width;
      p->si_h = (unsigned)p->d9->height;
    }
    p->si_kf = p->d9->frame_type == 0;
    if (p->d9->out) {
      if (cvpx_make_image(p)) return cvpx_err(ctx, VPX_CODEC_MEM_ERROR, NULL);
      p->img_ready = 1;
    }
  } else {
    int rc = cats_vp8d_decode(p->d8, data, data_sz);
    if (rc) {
      p->corrupted = 1;
      return cvpx_err(ctx, rc == -5 ? VPX_CODEC_MEM_ERROR : VPX_CODEC_CORRUPT_FRAME, "Failed to decode frame");
    }
    p->si_w = p->d8->width;
    p->si_h = p->d8->height;
    p->si_kf = p->d8->key_frame;
    if (p->d8->show_frame) {
      cvpx_make_image(p);
      p->img_ready = 1;
    }
  }
  p->corrupted = 0;
  return cvpx_err(ctx, VPX_CODEC_OK, NULL);
}

vpx_image_t *vpx_codec_get_frame(vpx_codec_ctx_t *ctx, vpx_codec_iter_t *iter)
{
  cvpx_priv *p;
  if (!ctx || !iter || !ctx->iface || !ctx->priv) return NULL;
  if (!(ctx->iface->caps & VPX_CODEC_CAP_DECODER)) return NULL;
  p = (cvpx_priv *)ctx->priv;
  if (*iter || !p->img_ready) return NULL;
  *iter = (vpx_codec_iter_t)&p->img;
  p->img_taken = 1;
  return &p->img;
}

vpx_codec_err_t vpx_codec_register_put_frame_cb(vpx_codec_ctx_t *ctx, vpx_codec_put_frame_cb_fn_t cb, void *user_priv)
{
  (void)cb;
  (void)user_priv;
  return cvpx_err(ctx, ctx ? VPX_CODEC_INCAPABLE : VPX_CODEC_INVALID_PARAM, NULL);
}

vpx_codec_err_t vpx_codec_register_put_slice_cb(vpx_codec_ctx_t *ctx, vpx_codec_put_slice_cb_fn_t cb, void *user_priv)
{
  (void)cb;
  (void)user_priv;
  return cvpx_err(ctx, ctx ? VPX_CODEC_INCAPABLE : VPX_CODEC_INVALID_PARAM, NULL);
}

vpx_codec_err_t vpx_codec_set_frame_buffer_functions(vpx_codec_ctx_t *ctx, vpx_get_frame_buffer_cb_fn_t cb_get, vpx_release_frame_buffer_cb_fn_t cb_release,
                                                     void *cb_priv)
{
  (void)cb_priv;
  if (!ctx || !cb_get || !cb_release) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, NULL);
  if (!ctx->iface || !ctx->priv) return cvpx_err(ctx, VPX_CODEC_ERROR, NULL);
  if (!ctx->iface->is_vp9 || ctx->iface->is_enc) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, NULL);
  return cvpx_err(ctx, VPX_CODEC_OK, NULL); /* frames are owned by the decoder; the callbacks are not needed */
}

/* ---------------------------------------------------------------- encoder */
static void cvpx_cfg_defaults(const vpx_codec_iface_t *iface, vpx_codec_enc_cfg_t *c)
{
  int vp9 = iface->is_vp9;
  memset(c, 0, sizeof *c);
  c->g_usage = 0;
  c->g_threads = vp9 ? 8 : 0;
  c->g_profile = 0;
  c->g_w = 320;
  c->g_h = 240;
  c->g_bit_depth = VPX_BITS_8;
  c->g_input_bit_depth = 8;
  c->g_timebase.num = 1;
  c->g_timebase.den = 30;
  c->g_error_resilient = 0;
  c->g_pass = VPX_RC_ONE_PASS;
  c->g_lag_in_frames = vp9 ? 25 : 0;
  c->rc_dropframe_thresh = 0;
  c->rc_resize_allowed = 0;
  c->rc_scaled_width = vp9 ? 0 : 1;
  c->rc_scaled_height = vp9 ? 0 : 1;
  c->rc_resize_up_thresh = 60;
  c->rc_resize_down_thresh = 30;
  c->rc_end_usage = VPX_VBR;
  c->rc_target_bitrate = 256;
  c->rc_min_quantizer = vp9 ? 0 : 4;
  c->rc_max_quantizer = 63;
  c->rc_undershoot_pct = vp9 ? 25 : 100;
  c->rc_overshoot_pct = vp9 ? 25 : 100;
  c->rc_buf_sz = 6000;
  c->rc_buf_initial_sz = 4000;
  c->rc_buf_optimal_sz = 5000;
  c->rc_2pass_vbr_bias_pct = 50;
  c->rc_2pass_vbr_minsection_pct = 0;
  c->rc_2pass_vbr_maxsection_pct = vp9 ? 2000 : 400;
  c->rc_2pass_vbr_corpus_complexity = 0;
  c->kf_mode = VPX_KF_AUTO;
  c->kf_min_dist = 0;
  c->kf_max_dist = 128;
  c->ss_number_layers = 1;
  c->ts_number_layers = 1;
  c->temporal_layering_mode = 0;
  c->use_vizier_rc_params = 0;
  {
    vpx_rational_t *r = &c->active_wq_factor;
    for (int i = 0; i < 14; i++) {
      r[i].num = 1;
      r[i].den = 1;
    }
  }
}

vpx_codec_err_t vpx_codec_enc_config_default(vpx_codec_iface_t *iface, vpx_codec_enc_cfg_t *cfg, unsigned int usage)
{
  if (!iface || !cfg) return VPX_CODEC_INVALID_PARAM;
  if (!(iface->caps & VPX_CODEC_CAP_ENCODER)) return VPX_CODEC_INCAPABLE;
  if (usage != 0) return VPX_CODEC_INVALID_PARAM;
  cvpx_cfg_defaults(iface, cfg);
  return VPX_CODEC_OK;
}

static unsigned cvpx_q63_to(unsigned q, unsigned top)
{
  if (q >= 63) return top;
  return (q * top + 31) / 63;
}

static int cvpx_start_encoder(cvpx_priv *p)
{
  const vpx_codec_enc_cfg_t *c = &p->cfg;
  unsigned key_int = c->kf_mode == VPX_KF_DISABLED || c->kf_max_dist == 0 ? (c->kf_max_dist == 0 && c->kf_mode != VPX_KF_DISABLED ? 1u : 0x7fffffffu) : c->kf_max_dist;
  unsigned fps_num = (unsigned)c->g_timebase.den, fps_den = (unsigned)c->g_timebase.num;
  unsigned qmin = c->rc_min_quantizer, qmax = c->rc_max_quantizer;
  uint64_t bps = (uint64_t)c->rc_target_bitrate * 1000u;
  if (!fps_num || !fps_den || c->g_w < 1 || c->g_h < 1 || c->g_w > 4096 || c->g_h > 4096) return -1;
  if (qmin > 63) qmin = 63;
  if (qmax > 63) qmax = 63;
  if (qmin > qmax) qmin = qmax;
  if (c->rc_end_usage == VPX_Q) {
    unsigned cq = (unsigned)p->cq_level > 63 ? 63 : (unsigned)p->cq_level;
    qmin = qmax = cq;
    bps = 0;
  } else if (c->rc_end_usage == VPX_CQ) {
    unsigned cq = (unsigned)p->cq_level > 63 ? 63 : (unsigned)p->cq_level;
    if (qmin < cq) qmin = cq;
    if (qmax < qmin) qmax = qmin;
  }
  cats_vpx_vp8_stream_destroy_v1646(&p->s8);
  cats_vpx_vp9_stream_destroy_v1611(p->s9);
  p->s9 = NULL;
  p->s8_ok = 0;
  if (!p->is_vp9) {
    cats_vpx_vp8_config_v1646 cc;
    memset(&cc, 0, sizeof cc);
    cc.width = c->g_w;
    cc.height = c->g_h;
    cc.fps_num = fps_num;
    cc.fps_den = fps_den;
    cc.key_interval = key_int;
    cc.range = 8;
    cc.webm = 0;
    cc.control.q_min = cvpx_q63_to(qmin, 127);
    cc.control.q_max = cvpx_q63_to(qmax, 127);
    cc.control.q_step = 4;
    if (bps) {
      uint64_t per_frame = bps * fps_den / (8ull * fps_num);
      uint64_t bucket = bps / 8 * (c->rc_buf_sz ? c->rc_buf_sz : 1000) / 1000;
      if (bucket < per_frame * 4) bucket = per_frame * 4;
      if (bucket < 4096) bucket = 4096;
      cc.control.bitrate = bps > 1000000000ull ? 1000000000u : (unsigned)bps;
      cc.control.bucket_bytes = (size_t)bucket;
      cc.initial_credit = (size_t)(bps / 8 * c->rc_buf_initial_sz / 1000);
      if (cc.initial_credit > cc.control.bucket_bytes) cc.initial_credit = cc.control.bucket_bytes;
    }
    if (cats_vpx_vp8_stream_init_v1646(&p->s8, &cc)) return -1;
    p->s8_ok = 1;
  } else {
    cats_vpx_vp9_stream_config_v1611 cc;
    memset(&cc, 0, sizeof cc);
    cc.picture.width = c->g_w;
    cc.picture.height = c->g_h;
    cc.picture.quant_index = cvpx_q63_to(qmin, 255);
    cc.fps_num = fps_num;
    cc.fps_den = fps_den;
    cc.key_interval = key_int;
    cc.range = 8;
    cc.depth = 8;
    cc.chroma = CATS_VPX_420;
    cc.sharpness_mask = 1;
    cc.step = 1;
    cc.rate.q_min = cvpx_q63_to(qmin, 255);
    cc.rate.q_max = cvpx_q63_to(qmax, 255);
    if (bps) {
      unsigned win = (unsigned)((uint64_t)fps_num / fps_den);
      if (win < 1) win = 1;
      if (win > 60) win = 60;
      cc.rate.window_frames = win;
      cc.rate.max_window_bytes = (size_t)(bps / 8 * win * fps_den / fps_num) + 1024;
    }
    if (cats_vpx_vp9_stream_create_v1611(&cc, &p->s9)) return -1;
  }
  p->force_next_key = 0;
  return 0;
}

vpx_codec_err_t vpx_codec_enc_init_ver(vpx_codec_ctx_t *ctx, vpx_codec_iface_t *iface, const vpx_codec_enc_cfg_t *cfg, vpx_codec_flags_t flags, int ver)
{
  cvpx_priv *p;
  if (ver != VPX_ENCODER_ABI_VERSION) return cvpx_err(ctx, VPX_CODEC_ABI_MISMATCH, NULL);
  if (!ctx || !iface || !cfg) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, NULL);
  if (iface->abi_version != VPX_CODEC_INTERNAL_ABI_VERSION) return cvpx_err(ctx, VPX_CODEC_ABI_MISMATCH, NULL);
  if (!(iface->caps & VPX_CODEC_CAP_ENCODER)) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, NULL);
  if ((flags & VPX_CODEC_USE_PSNR) && !(iface->caps & VPX_CODEC_CAP_PSNR)) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, NULL);
  if ((flags & VPX_CODEC_USE_OUTPUT_PARTITION) && !(iface->caps & VPX_CODEC_CAP_OUTPUT_PARTITION)) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, NULL);
  memset(ctx, 0, sizeof(*ctx));
  ctx->iface = iface;
  ctx->name = iface->name;
  ctx->init_flags = flags;
  ctx->config.enc = cfg;
  p = (cvpx_priv *)calloc(1, sizeof *p);
  if (!p) return cvpx_err(ctx, VPX_CODEC_MEM_ERROR, NULL);
  p->is_enc = 1;
  p->is_vp9 = iface->is_vp9;
  p->cfg = *cfg;
  p->cq_level = 10;
  if (cfg->g_w < 1 || cfg->g_h < 1 || cfg->g_w > 4096 || cfg->g_h > 4096) {
    free(p);
    ctx->iface = NULL;
    return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, "Invalid frame width or height");
  }
  if (cfg->g_pass != VPX_RC_ONE_PASS && cfg->g_pass != VPX_RC_LAST_PASS && cfg->g_pass != VPX_RC_FIRST_PASS) {
    free(p);
    ctx->iface = NULL;
    return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, "Invalid pass");
  }
  if (cvpx_start_encoder(p)) {
    free(p);
    ctx->iface = NULL;
    return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, "Invalid configuration");
  }
  ctx->priv = (vpx_codec_priv_t *)p;
  ctx->config.enc = &p->cfg;
  return cvpx_err(ctx, VPX_CODEC_OK, NULL);
}

vpx_codec_err_t vpx_codec_enc_init_multi_ver(vpx_codec_ctx_t *ctx, vpx_codec_iface_t *iface, vpx_codec_enc_cfg_t *cfg, int num_enc, vpx_codec_flags_t flags,
                                             vpx_rational_t *dsf, int ver)
{
  (void)dsf;
  if (num_enc != 1 || !cfg) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, "Multi-resolution encoding is not supported");
  return vpx_codec_enc_init_ver(ctx, iface, cfg, flags, ver);
}

vpx_codec_err_t vpx_codec_enc_config_set(vpx_codec_ctx_t *ctx, const vpx_codec_enc_cfg_t *cfg)
{
  cvpx_priv *p;
  int changed;
  if (!ctx || !cfg) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, NULL);
  if (!ctx->iface || !ctx->priv) return cvpx_err(ctx, VPX_CODEC_ERROR, NULL);
  if (!(ctx->iface->caps & VPX_CODEC_CAP_ENCODER)) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, NULL);
  p = (cvpx_priv *)ctx->priv;
  if (cfg->g_w < 1 || cfg->g_h < 1 || cfg->g_w > 4096 || cfg->g_h > 4096) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, "Invalid frame width or height");
  changed = cfg->g_w != p->cfg.g_w || cfg->g_h != p->cfg.g_h;
  p->cfg = *cfg;
  if (cvpx_start_encoder(p)) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, "Invalid configuration");
  if (changed) p->force_next_key = 1;
  return cvpx_err(ctx, VPX_CODEC_OK, NULL);
}

static int cvpx_to_i420(cvpx_priv *p, const vpx_image_t *img)
{
  unsigned w = img->d_w, h = img->d_h, cw = (w + 1) / 2, ch = (h + 1) / 2;
  size_t need = (size_t)w * h + 2 * (size_t)cw * ch;
  int hb = (img->fmt & VPX_IMG_FMT_HIGHBITDEPTH) != 0, sh = hb ? (int)img->bit_depth - 8 : 0;
  int xs = (int)img->x_chroma_shift, ys = (int)img->y_chroma_shift;
  int nv12 = img->fmt == VPX_IMG_FMT_NV12;
  const uint8_t *pl[3] = {img->planes[0], img->planes[1], img->planes[2]};
  if (need > p->yuv_n) {
    uint8_t *nb = (uint8_t *)realloc(p->yuv, need);
    if (!nb) return -1;
    p->yuv = nb;
    p->yuv_n = need;
  }
  if (!pl[0] || !pl[1] || !pl[2]) return -1;
  if (hb && sh < 0) sh = 0;
#define SAMPLE(plane, x, y) (hb ? (int)(((const uint16_t *)(pl[plane] + (ptrdiff_t)(y) * img->stride[plane]))[x] >> sh) : (int)pl[plane][(ptrdiff_t)(y) * img->stride[plane] + (x)])
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++) p->yuv[(size_t)y * w + x] = (uint8_t)SAMPLE(0, x, y);
  for (int c = 1; c <= 2; c++) {
    uint8_t *dst = p->yuv + (size_t)w * h + (c == 2 ? (size_t)cw * ch : 0);
    int src_plane = (img->fmt == VPX_IMG_FMT_YV12) ? 3 - c : c;
    for (unsigned y = 0; y < ch; y++)
      for (unsigned x = 0; x < cw; x++) {
        int v;
        if (nv12) v = pl[1][(ptrdiff_t)y * img->stride[1] + x * 2 + (c - 1)];
        else {
          int sx = xs ? 1 : 2, sy = ys ? 1 : 2, acc = 0, cnt = 0;
          for (int dy = 0; dy < sy; dy++)
            for (int dx = 0; dx < sx; dx++) {
              unsigned xx = xs ? x : x * 2 + (unsigned)dx, yy = ys ? y : y * 2 + (unsigned)dy;
              unsigned pw = xs ? cw : w, ph = ys ? ch : h;
              if (xx >= pw) xx = pw - 1;
              if (yy >= ph) yy = ph - 1;
              acc += SAMPLE(src_plane, xx, yy);
              cnt++;
            }
          v = (acc + cnt / 2) / cnt;
        }
        dst[(size_t)y * cw + x] = (uint8_t)v;
      }
  }
#undef SAMPLE
  return 0;
}

static unsigned cvpx_vp9_is_key(const uint8_t *d, size_t n)
{
  unsigned lo, hi;
  if (n < 2) return 0;
  lo = (d[0] >> 5) & 1;
  hi = (d[0] >> 4) & 1;
  if (((hi << 1) | lo) == 3) return !((d[0] >> 2) & 1) ? 0 : 0; /* profile 3: handled below */
  if ((d[0] >> 3) & 1) return 0; /* show_existing_frame */
  return !((d[0] >> 2) & 1);
}

vpx_codec_err_t vpx_codec_encode(vpx_codec_ctx_t *ctx, const vpx_image_t *img, vpx_codec_pts_t pts, unsigned long duration, vpx_enc_frame_flags_t flags,
                                 vpx_enc_deadline_t deadline)
{
  cvpx_priv *p;
  uint8_t *raw = NULL;
  size_t raw_n = 0;
  int key = 0, rc;
  (void)deadline;
  if (!ctx || (!img && (pts || duration)) ) {
    if (!ctx || img || pts < 0) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, NULL);
  }
  if (!ctx->iface || !ctx->priv) return cvpx_err(ctx, VPX_CODEC_ERROR, NULL);
  if (!(ctx->iface->caps & VPX_CODEC_CAP_ENCODER)) return cvpx_err(ctx, VPX_CODEC_INCAPABLE, NULL);
  p = (cvpx_priv *)ctx->priv;
  p->pkt_ready = 0;
  p->pkt_taken = 0;
  if (!img) return cvpx_err(ctx, VPX_CODEC_OK, NULL); /* flush: nothing is delayed */
  if (img->d_w != p->cfg.g_w || img->d_h != p->cfg.g_h) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, "Invalid image size");
  if (!(img->fmt == VPX_IMG_FMT_I420 || img->fmt == VPX_IMG_FMT_YV12 || img->fmt == VPX_IMG_FMT_NV12 || img->fmt == VPX_IMG_FMT_I422 ||
        img->fmt == VPX_IMG_FMT_I440 || img->fmt == VPX_IMG_FMT_I444 || img->fmt == VPX_IMG_FMT_I42016 || img->fmt == VPX_IMG_FMT_I42216 ||
        img->fmt == VPX_IMG_FMT_I44016 || img->fmt == VPX_IMG_FMT_I44416))
    return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, "Invalid image format");
  if (cvpx_to_i420(p, img)) return cvpx_err(ctx, VPX_CODEC_MEM_ERROR, NULL);
  key = (flags & VPX_EFLAG_FORCE_KF) != 0 || p->force_next_key;
  if (!p->is_vp9) {
    cats_vpx_vp8_packet_v1646 meta;
    uint8_t *out = NULL;
    rc = cats_vpx_vp8_stream_push_v1646(&p->s8, p->yuv, p->yuv_n, (unsigned)key, &out, &meta);
    if (rc == -4) {
      cats_vpx_vp8_control_v1646 ctl = p->s8.cfg.control, relaxed = ctl;
      relaxed.bitrate = 0;
      relaxed.bucket_bytes = 0;
      relaxed.max_payload_bytes = 0;
      relaxed.max_wire_bytes = 0;
      relaxed.q_max = 127;
      cats_vpx_vp8_stream_set_control_v1646(&p->s8, &relaxed);
      rc = cats_vpx_vp8_stream_push_v1646(&p->s8, p->yuv, p->yuv_n, (unsigned)key, &out, &meta);
      cats_vpx_vp8_stream_set_control_v1646(&p->s8, &ctl);
    }
    if (rc) return cvpx_err(ctx, VPX_CODEC_ERROR, "Failed to encode frame");
    free(p->obuf);
    p->obuf = out;
    p->obuf_n = meta.bytes;
    raw = out + meta.bytes - meta.payload_bytes;
    raw_n = meta.payload_bytes;
    key = (int)meta.key;
    p->last_q = (int)meta.q;
  } else {
    uint8_t *out = NULL;
    size_t on = 0;
    rc = cats_vpx_vp9_stream_push_v1611(p->s9, p->yuv, p->yuv_n, NULL, key, &out, &on, NULL, NULL);
    if (rc == -4) {
      size_t mp = p->s9->cfg.rate.max_packet_bytes, mw = p->s9->cfg.rate.max_window_bytes;
      unsigned wf = p->s9->cfg.rate.window_frames, qmin = p->s9->cfg.rate.q_min, qmax = p->s9->cfg.rate.q_max;
      p->s9->cfg.rate.max_packet_bytes = 0;
      p->s9->cfg.rate.max_window_bytes = 0;
      p->s9->cfg.rate.window_frames = 0;
      p->s9->cfg.rate.q_max = 255;
      rc = cats_vpx_vp9_stream_push_v1611(p->s9, p->yuv, p->yuv_n, NULL, key, &out, &on, NULL, NULL);
      p->s9->cfg.rate.max_packet_bytes = mp;
      p->s9->cfg.rate.max_window_bytes = mw;
      p->s9->cfg.rate.window_frames = wf;
      p->s9->cfg.rate.q_min = qmin;
      p->s9->cfg.rate.q_max = qmax;
    }
    if (rc) return cvpx_err(ctx, VPX_CODEC_ERROR, "Failed to encode frame");
    free(p->obuf);
    p->obuf = out;
    p->obuf_n = on;
    raw = out;
    raw_n = on;
    key = (int)cvpx_vp9_is_key(out, on);
  }
  p->force_next_key = 0;
  memset(&p->pkt, 0, sizeof p->pkt);
  p->pkt.kind = VPX_CODEC_CX_FRAME_PKT;
  p->pkt.data.frame.buf = raw;
  p->pkt.data.frame.sz = raw_n;
  p->pkt.data.frame.pts = pts;
  p->pkt.data.frame.duration = duration;
  p->pkt.data.frame.flags = key ? VPX_FRAME_IS_KEY : 0;
  p->pkt.data.frame.partition_id = -1;
  p->pkt.data.frame.width[0] = p->cfg.g_w;
  p->pkt.data.frame.height[0] = p->cfg.g_h;
  p->pkt_ready = 1;
  p->frames++;
  return cvpx_err(ctx, VPX_CODEC_OK, NULL);
}

const vpx_codec_cx_pkt_t *vpx_codec_get_cx_data(vpx_codec_ctx_t *ctx, vpx_codec_iter_t *iter)
{
  cvpx_priv *p;
  if (!ctx || !iter || !ctx->iface || !ctx->priv) return NULL;
  if (!(ctx->iface->caps & VPX_CODEC_CAP_ENCODER)) return NULL;
  p = (cvpx_priv *)ctx->priv;
  if (*iter || !p->pkt_ready) return NULL;
  *iter = (vpx_codec_iter_t)&p->pkt;
  return &p->pkt;
}

const vpx_image_t *vpx_codec_get_preview_frame(vpx_codec_ctx_t *ctx)
{
  (void)ctx;
  return NULL;
}

vpx_fixed_buf_t *vpx_codec_get_global_headers(vpx_codec_ctx_t *ctx)
{
  (void)ctx;
  return NULL;
}

vpx_codec_err_t vpx_codec_set_cx_data_buf(vpx_codec_ctx_t *ctx, const vpx_fixed_buf_t *buf, unsigned int pad_before, unsigned int pad_after)
{
  (void)buf;
  (void)pad_before;
  (void)pad_after;
  if (!ctx) return VPX_CODEC_INVALID_PARAM;
  if (!ctx->iface || !ctx->priv) return cvpx_err(ctx, VPX_CODEC_ERROR, NULL);
  return cvpx_err(ctx, VPX_CODEC_OK, NULL);
}

/* ---------------------------------------------------------------- controls */
vpx_codec_err_t vpx_codec_control_(vpx_codec_ctx_t *ctx, int ctrl_id, ...)
{
  va_list ap;
  vpx_codec_err_t res = VPX_CODEC_OK;
  cvpx_priv *p;
  if (!ctx || !ctrl_id) return cvpx_err(ctx, VPX_CODEC_INVALID_PARAM, NULL);
  if (!ctx->iface || !ctx->priv) return cvpx_err(ctx, VPX_CODEC_ERROR, NULL);
  p = (cvpx_priv *)ctx->priv;
  va_start(ap, ctrl_id);
  if (p->is_enc) {
    switch (ctrl_id) {
    case VP8E_SET_CQ_LEVEL: {
      int v = va_arg(ap, int);
      if (v < 0 || v > 63) res = VPX_CODEC_INVALID_PARAM;
      else {
        p->cq_level = v;
        if (cvpx_start_encoder(p)) res = VPX_CODEC_INVALID_PARAM;
      }
      break;
    }
    case VP8E_GET_LAST_QUANTIZER: {
      int *q = va_arg(ap, int *);
      if (!q) res = VPX_CODEC_INVALID_PARAM;
      else *q = p->is_vp9 ? p->last_q * 63 / 255 : p->last_q * 63 / 127;
      break;
    }
    case VP8E_GET_LAST_QUANTIZER_64: {
      int *q = va_arg(ap, int *);
      if (!q) res = VPX_CODEC_INVALID_PARAM;
      else *q = p->is_vp9 ? p->last_q * 63 / 255 : p->last_q * 63 / 127;
      break;
    }
    case VP9E_GET_LEVEL: {
      int *l = va_arg(ap, int *);
      if (!l) res = VPX_CODEC_INVALID_PARAM;
      else *l = 0;
      break;
    }
    case VP9E_GET_SVC_LAYER_ID: {
      vpx_svc_layer_id_t *s = va_arg(ap, vpx_svc_layer_id_t *);
      if (!s) res = VPX_CODEC_INVALID_PARAM;
      else memset(s, 0, sizeof *s);
      break;
    }
    case VP8E_SET_ROI_MAP:
    case VP8E_SET_ACTIVEMAP:
    case VP8E_SET_SCALEMODE:
    case VP9E_SET_SVC:
    case VP9E_SET_SVC_PARAMETERS:
    case VP9E_SET_SVC_REF_FRAME_CONFIG:
    case VP9E_SET_SVC_LAYER_ID:
    case VP9E_SET_SVC_INTER_LAYER_PRED:
    case VP9E_SET_SVC_FRAME_DROP_LAYER:
      res = VPX_CODEC_INCAPABLE;
      break;
    default:
      /* the remaining encoder tuning controls (cpu-used, noise sensitivity, tiling, AQ, ...) do not change the bitstream syntax and are accepted */
      res = VPX_CODEC_OK;
      break;
    }
  } else {
    switch (ctrl_id) {
    case VP8D_GET_FRAME_CORRUPTED:
    case VP8D_GET_LAST_REF_UPDATES:
    case VP8D_GET_LAST_REF_USED: {
      int *v = va_arg(ap, int *);
      if (!v) res = VPX_CODEC_INVALID_PARAM;
      else *v = ctrl_id == VP8D_GET_FRAME_CORRUPTED ? p->corrupted : 0;
      break;
    }
    case VP9D_GET_DISPLAY_SIZE:
    case VP9D_GET_FRAME_SIZE: {
      int *v = va_arg(ap, int *);
      if (!v) res = VPX_CODEC_INVALID_PARAM;
      else if (!p->si_w) res = VPX_CODEC_ERROR;
      else {
        v[0] = (int)p->si_w;
        v[1] = (int)p->si_h;
      }
      break;
    }
    case VP9D_GET_BIT_DEPTH: {
      unsigned *v = va_arg(ap, unsigned *);
      if (!v) res = VPX_CODEC_INVALID_PARAM;
      else *v = p->is_vp9 && p->d9->bd ? (unsigned)p->d9->bd : 8;
      break;
    }
    case VP8_COPY_REFERENCE:
    case VP8_SET_REFERENCE:
    case VP9_GET_REFERENCE:
      res = VPX_CODEC_INCAPABLE;
      break;
    default:
      res = VPX_CODEC_OK; /* postprocessing, decryptor, threading, byte alignment, ... */
      break;
    }
  }
  va_end(ap);
  return cvpx_err(ctx, res, NULL);
}
