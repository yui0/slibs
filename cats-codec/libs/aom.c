/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libaom.so.3 compatible AV1 decoder API (aom_codec_dec_init_ver / aom_codec_decode / aom_codec_get_frame,
 * aom_img_*) on top of the cats_av1.h AV1 decoder. Encoder entry points exist so that callers link, but
 * report AOM_CODEC_UNSUP_FEATURE. aom_codec_control accepts and ignores every control.
 * Structures follow libaom 3.13 (aom_codec_ctx_t, aom_image_t, aom_codec_dec_cfg_t).
 */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cats_av1.h"

#define AOM_API __attribute__((visibility("default")))

enum { AOM_CODEC_OK, AOM_CODEC_ERROR, AOM_CODEC_MEM_ERROR, AOM_CODEC_ABI_MISMATCH, AOM_CODEC_INCAPABLE,
       AOM_CODEC_UNSUP_BITSTREAM, AOM_CODEC_UNSUP_FEATURE, AOM_CODEC_CORRUPT_FRAME, AOM_CODEC_INVALID_PARAM, AOM_CODEC_LIST_END };

#define AOM_IMG_FMT_PLANAR 0x100
#define AOM_IMG_FMT_UV_FLIP 0x200
#define AOM_IMG_FMT_HIGHBITDEPTH 0x800
#define AOM_IMG_FMT_I420 (AOM_IMG_FMT_PLANAR | 2)
#define AOM_IMG_FMT_I422 (AOM_IMG_FMT_PLANAR | 5)
#define AOM_IMG_FMT_I444 (AOM_IMG_FMT_PLANAR | 6)
#define AOM_DECODER_ABI_VERSION 22      /* 3 + AOM_CODEC_ABI_VERSION (3 + AOM_IMAGE_ABI_VERSION 16) */
#define AOM_CODEC_CAP_DECODER 1

typedef struct aom_image {
  int fmt, cp, tc, mc, monochrome, csp, range;
  unsigned int w, h, bit_depth, d_w, d_h, r_w, r_h;
  unsigned int x_chroma_shift, y_chroma_shift;
  unsigned char *planes[3];
  int stride[3];
  size_t sz;
  int bps, temporal_id, spatial_id;
  void *user_priv;
  unsigned char *img_data;
  int img_data_owner, self_allocd;
  void *fb_priv;
} aom_image_t;

typedef struct aom_codec_iface {
  const char *name;
  int abi_version;
  long caps;
  int is_enc;
} aom_codec_iface_t;

typedef struct aom_codec_dec_cfg { unsigned int threads, w, h, allow_lowbitdepth; } aom_codec_dec_cfg_t;
typedef struct aom_codec_stream_info { unsigned int w, h, is_kf, number_spatial_layers, number_temporal_layers, is_annexb; } aom_codec_stream_info_t;

typedef struct aom_codec_priv {
  a1dec *d;
  aom_image_t img;
  uint8_t *buf;
  size_t bufcap;
  int have;
  unsigned allow_low;
  unsigned last_w, last_h, last_kf;
} aom_codec_priv_t;

typedef struct aom_codec_ctx {
  const char *name;
  const aom_codec_iface_t *iface;
  int err;
  const char *err_detail;
  long init_flags;
  const void *config;
  aom_codec_priv_t *priv;
} aom_codec_ctx_t;

#define CAOM_VERSION_STR "v3.13.3"
static const aom_codec_iface_t dx_algo = {"AOMedia Project AV1 Decoder " CAOM_VERSION_STR, AOM_DECODER_ABI_VERSION, AOM_CODEC_CAP_DECODER, 0};
static const aom_codec_iface_t cx_algo = {"AOMedia Project AV1 Encoder " CAOM_VERSION_STR, 0, 2, 1};
AOM_API aom_codec_iface_t *aom_codec_av1_dx(void) { return (aom_codec_iface_t *)&dx_algo; }
AOM_API aom_codec_iface_t *aom_codec_av1_cx(void) { return (aom_codec_iface_t *)&cx_algo; }
AOM_API const aom_codec_iface_t aom_codec_av1_dx_algo = {"AOMedia Project AV1 Decoder " CAOM_VERSION_STR, AOM_DECODER_ABI_VERSION, AOM_CODEC_CAP_DECODER, 0};
AOM_API const aom_codec_iface_t aom_codec_av1_cx_algo = {"AOMedia Project AV1 Encoder " CAOM_VERSION_STR, 0, 2, 1};

/* ---------------------------------------------------------------- generic */
AOM_API int aom_codec_version(void) { return (3 << 16) | (13 << 8) | 3; }
AOM_API const char *aom_codec_version_str(void) { return CAOM_VERSION_STR; }
AOM_API const char *aom_codec_version_extra_str(void) { return ""; }
AOM_API const char *aom_codec_build_config(void) { return "--enable-cats-codec"; }

AOM_API const char *aom_codec_iface_name(aom_codec_iface_t *iface) { return iface ? iface->name : "<invalid interface>"; }

AOM_API const char *aom_codec_err_to_string(int err)
{
  switch (err) {
  case AOM_CODEC_OK: return "Success";
  case AOM_CODEC_ERROR: return "Unspecified internal error";
  case AOM_CODEC_MEM_ERROR: return "Memory allocation error";
  case AOM_CODEC_ABI_MISMATCH: return "ABI version mismatch";
  case AOM_CODEC_INCAPABLE: return "Codec does not implement requested capability";
  case AOM_CODEC_UNSUP_BITSTREAM: return "Bitstream not supported by this decoder";
  case AOM_CODEC_UNSUP_FEATURE: return "Bitstream required feature not supported by this decoder";
  case AOM_CODEC_CORRUPT_FRAME: return "Corrupt frame detected";
  case AOM_CODEC_INVALID_PARAM: return "Invalid parameter";
  case AOM_CODEC_LIST_END: return "End of iterated list";
  }
  return "Unrecognized error code";
}

AOM_API const char *aom_codec_error(const aom_codec_ctx_t *ctx) { return aom_codec_err_to_string(ctx ? ctx->err : AOM_CODEC_INVALID_PARAM); }
AOM_API const char *aom_codec_error_detail(const aom_codec_ctx_t *ctx)
{
  if (ctx && ctx->err) return ctx->err_detail ? ctx->err_detail : aom_codec_err_to_string(ctx->err);
  return NULL;
}

static int set_err(aom_codec_ctx_t *ctx, int err, const char *detail)
{
  if (ctx) { ctx->err = err; ctx->err_detail = detail; }
  return err;
}

AOM_API long aom_codec_get_caps(aom_codec_iface_t *iface) { return iface ? iface->caps : 0; }

/* ---------------------------------------------------------------- decoder */
AOM_API int aom_codec_dec_init_ver(aom_codec_ctx_t *ctx, aom_codec_iface_t *iface, const aom_codec_dec_cfg_t *cfg, long flags, int ver)
{
  aom_codec_priv_t *p;
  if (!ctx || !iface) return AOM_CODEC_INVALID_PARAM;
  if (ver != AOM_DECODER_ABI_VERSION) return AOM_CODEC_ABI_MISMATCH;
  if (iface->is_enc || !(iface->caps & AOM_CODEC_CAP_DECODER)) return AOM_CODEC_INCAPABLE;
  memset(ctx, 0, sizeof *ctx);
  p = (aom_codec_priv_t *)calloc(1, sizeof *p);
  if (!p) return AOM_CODEC_MEM_ERROR;
  p->d = (a1dec *)calloc(1, sizeof *p->d);
  if (!p->d) { free(p); return AOM_CODEC_MEM_ERROR; }
  p->allow_low = cfg ? cfg->allow_lowbitdepth : 0;
  ctx->name = iface->name;
  ctx->iface = iface;
  ctx->init_flags = flags;
  ctx->priv = p;
  return AOM_CODEC_OK;
}

AOM_API int aom_codec_destroy(aom_codec_ctx_t *ctx)
{
  if (!ctx) return AOM_CODEC_INVALID_PARAM;
  if (!ctx->iface || !ctx->priv) return AOM_CODEC_ERROR;
  a1_destroy(ctx->priv->d);
  free(ctx->priv->buf);
  free(ctx->priv);
  memset(ctx, 0, sizeof *ctx);
  return AOM_CODEC_OK;
}

static int fmt_of(const a1dec *d, unsigned hbd)
{
  int f = !d->subsampling_x ? AOM_IMG_FMT_I444 : d->subsampling_y ? AOM_IMG_FMT_I420 : AOM_IMG_FMT_I422;
  return hbd ? f | AOM_IMG_FMT_HIGHBITDEPTH : f;
}

/* Convert the held picture into the context's output image. */
static int make_image(aom_codec_priv_t *p, void *user_priv)
{
  const a1dec *d = p->d;
  unsigned dw = d->UpscaledWidth, dh = d->FrameHeight, bd = d->BitDepth, hbd = bd > 8 || !p->allow_low;
  unsigned bytes = hbd ? 2 : 1, aw = (dw + 7) & ~7u, ah = (dh + 7) & ~7u, pl, x, y;
  unsigned sx = d->subsampling_x, sy = d->subsampling_y;
  size_t ys = ((size_t)aw * bytes + 31) & ~(size_t)31, cs = (((size_t)(aw >> sx) * bytes) + 31) & ~(size_t)31, total;
  size_t chh = ah >> sy;
  aom_image_t *im = &p->img;
  uint8_t *m;
  if (!dw || !dh || !d->plane[0]) return AOM_CODEC_CORRUPT_FRAME;
  total = ys * ah + 2 * cs * chh;
  if (total > p->bufcap) {
    uint8_t *nb = (uint8_t *)realloc(p->buf, total);
    if (!nb) return AOM_CODEC_MEM_ERROR;
    p->buf = nb; p->bufcap = total;
  }
  m = p->buf;
  memset(im, 0, sizeof *im);
  im->fmt = fmt_of(d, hbd);
  im->cp = (int)d->color_primaries; im->tc = (int)d->transfer_characteristics; im->mc = (int)d->matrix_coefficients;
  im->monochrome = d->NumPlanes < 3;
  im->csp = 0;
  im->range = (int)d->color_range;
  im->w = aw; im->h = ah; im->bit_depth = bd;
  im->d_w = dw; im->d_h = dh; im->r_w = d->RenderWidth ? d->RenderWidth : dw; im->r_h = d->RenderHeight ? d->RenderHeight : dh;
  im->x_chroma_shift = sx; im->y_chroma_shift = sy;
  im->planes[0] = m; im->planes[1] = m + ys * ah; im->planes[2] = m + ys * ah + cs * chh;
  im->stride[0] = (int)ys; im->stride[1] = im->stride[2] = (int)cs;
  im->sz = total;
  im->bps = (sx ? (sy ? 12 : 16) : 24) * (hbd ? 2 : 1);
  im->user_priv = user_priv;
  for (pl = 0; pl < 3; pl++) {
    unsigned pw = pl ? (dw + sx) >> sx : dw, ph = pl ? (dh + sy) >> sy : dh;
    unsigned ew = pl ? aw >> sx : aw, eh = pl ? ah >> sy : ah;
    size_t st = pl ? cs : ys;
    uint8_t *dst = im->planes[pl];
    for (y = 0; y < eh; y++) {
      uint8_t *row = dst + y * st;
      if (pl && d->NumPlanes < 3) {                       /* monochrome: mid grey chroma */
        for (x = 0; x < ew; x++) { if (hbd) ((uint16_t *)row)[x] = (uint16_t)(1u << (bd - 1)); else row[x] = 128; }
      } else {
        unsigned sy_ = y < ph ? y : ph - 1;
        const uint16_t *sr = d->plane[pl] + (size_t)sy_ * d->stride[pl];
        for (x = 0; x < ew; x++) {
          uint16_t v = sr[x < pw ? x : pw - 1];
          if (hbd) ((uint16_t *)row)[x] = v; else row[x] = (uint8_t)v;
        }
      }
    }
  }
  p->last_w = dw; p->last_h = dh; p->last_kf = d->frame_type == 0;
  p->have = 1;
  return AOM_CODEC_OK;
}

AOM_API int aom_codec_decode(aom_codec_ctx_t *ctx, const uint8_t *data, size_t size, void *user_priv)
{
  aom_codec_priv_t *p;
  size_t off = 0;
  int ret = AOM_CODEC_OK;
  if (!ctx) return AOM_CODEC_INVALID_PARAM;
  if (!ctx->iface || !ctx->priv) return set_err(ctx, AOM_CODEC_ERROR, NULL);
  if (!data && !size) return set_err(ctx, AOM_CODEC_OK, NULL);       /* flush */
  if (!data || !size) return set_err(ctx, AOM_CODEC_INVALID_PARAM, NULL);
  p = ctx->priv;
  p->have = 0;
  p->d->skip_grain = 0;
  while (off < size) {
    size_t used = 0;
    int r = a1_decode_next(p->d, data + off, size - off, &used);
    if (r == 0) {
      int e = make_image(p, user_priv);
      if (e) { ret = e; break; }
      off += used ? used : size - off;
    } else if (r == 1) break;
    else { ret = r == -2 ? AOM_CODEC_UNSUP_FEATURE : AOM_CODEC_CORRUPT_FRAME; break; }
  }
  return set_err(ctx, ret, NULL);
}

AOM_API aom_image_t *aom_codec_get_frame(aom_codec_ctx_t *ctx, const void **iter)
{
  if (!ctx || !ctx->priv || !iter) return NULL;
  if (*iter || !ctx->priv->have) return NULL;
  *iter = ctx->priv;
  return &ctx->priv->img;
}

AOM_API int aom_codec_peek_stream_info(aom_codec_iface_t *iface, const uint8_t *data, unsigned int size, aom_codec_stream_info_t *si)
{
  a1dec *d;
  size_t used = 0;
  int r;
  if (!iface || !data || !size || !si) return AOM_CODEC_INVALID_PARAM;
  d = (a1dec *)calloc(1, sizeof *d);
  if (!d) return AOM_CODEC_MEM_ERROR;
  d->skip_grain = 1;
  r = a1_decode_next(d, data, size, &used);
  memset(si, 0, sizeof *si);
  if (!d->have_seq) { a1_destroy(d); return r == -2 ? AOM_CODEC_UNSUP_FEATURE : AOM_CODEC_UNSUP_BITSTREAM; }
  si->w = d->max_frame_width;
  si->h = d->max_frame_height;
  si->is_kf = r == 0 && d->frame_type == 0;
  si->number_spatial_layers = 1;
  si->number_temporal_layers = 1;
  a1_destroy(d);
  return AOM_CODEC_OK;
}

AOM_API int aom_codec_get_stream_info(aom_codec_ctx_t *ctx, aom_codec_stream_info_t *si)
{
  if (!ctx || !si || !ctx->priv) return AOM_CODEC_INVALID_PARAM;
  memset(si, 0, sizeof *si);
  si->w = ctx->priv->last_w; si->h = ctx->priv->last_h; si->is_kf = ctx->priv->last_kf;
  si->number_spatial_layers = si->number_temporal_layers = 1;
  return AOM_CODEC_OK;
}

AOM_API int aom_codec_control(aom_codec_ctx_t *ctx, int ctrl_id, ...)
{
  (void)ctrl_id;
  if (!ctx) return AOM_CODEC_INVALID_PARAM;
  if (!ctx->iface || !ctx->priv) return set_err(ctx, AOM_CODEC_ERROR, NULL);
  return set_err(ctx, AOM_CODEC_OK, NULL);
}

AOM_API int aom_codec_set_option(aom_codec_ctx_t *ctx, const char *name, const char *value)
{
  (void)name; (void)value;
  return ctx ? set_err(ctx, AOM_CODEC_UNSUP_FEATURE, NULL) : AOM_CODEC_INVALID_PARAM;
}

AOM_API int aom_codec_set_frame_buffer_functions(aom_codec_ctx_t *ctx, void *get_fb, void *release_fb, void *priv)
{
  (void)get_fb; (void)release_fb; (void)priv;
  return ctx ? AOM_CODEC_OK : AOM_CODEC_INVALID_PARAM;
}

/* ---------------------------------------------------------------- encoder (not provided) */
AOM_API int aom_codec_enc_init_ver(aom_codec_ctx_t *ctx, aom_codec_iface_t *iface, const void *cfg, long flags, int ver)
{
  (void)iface; (void)cfg; (void)flags; (void)ver;
  return ctx ? set_err(ctx, AOM_CODEC_UNSUP_FEATURE, "encoding is not supported") : AOM_CODEC_INVALID_PARAM;
}
AOM_API int aom_codec_enc_config_default(aom_codec_iface_t *iface, void *cfg, unsigned int usage) { (void)iface; (void)cfg; (void)usage; return AOM_CODEC_UNSUP_FEATURE; }
AOM_API int aom_codec_enc_config_set(aom_codec_ctx_t *ctx, const void *cfg) { (void)cfg; return ctx ? set_err(ctx, AOM_CODEC_UNSUP_FEATURE, NULL) : AOM_CODEC_INVALID_PARAM; }
AOM_API int aom_codec_encode(aom_codec_ctx_t *ctx, const aom_image_t *img, int64_t pts, unsigned long duration, long flags)
{
  (void)img; (void)pts; (void)duration; (void)flags;
  return ctx ? set_err(ctx, AOM_CODEC_UNSUP_FEATURE, NULL) : AOM_CODEC_INVALID_PARAM;
}
AOM_API const void *aom_codec_get_cx_data(aom_codec_ctx_t *ctx, const void **iter) { (void)ctx; (void)iter; return NULL; }
AOM_API int aom_codec_set_cx_data_buf(aom_codec_ctx_t *ctx, const void *buf, unsigned int pad_before, unsigned int pad_after)
{
  (void)buf; (void)pad_before; (void)pad_after;
  return ctx ? AOM_CODEC_UNSUP_FEATURE : AOM_CODEC_INVALID_PARAM;
}
AOM_API void *aom_codec_get_global_headers(aom_codec_ctx_t *ctx) { (void)ctx; return NULL; }
AOM_API const aom_image_t *aom_codec_get_preview_frame(aom_codec_ctx_t *ctx) { (void)ctx; return NULL; }

/* ---------------------------------------------------------------- images */
static int img_xshift(int fmt) { int f = fmt & ~AOM_IMG_FMT_HIGHBITDEPTH & 0xff; return f == 5 || f == 2 || f == 1 || f == 3 || f == 4; }
static int img_yshift(int fmt) { int f = fmt & ~AOM_IMG_FMT_HIGHBITDEPTH & 0xff; return f == 2 || f == 1 || f == 3 || f == 4; }

static aom_image_t *img_setup(aom_image_t *img, int fmt, unsigned d_w, unsigned d_h, unsigned stride_align, unsigned char *data, int own)
{
  unsigned bytes = (fmt & AOM_IMG_FMT_HIGHBITDEPTH) ? 2 : 1, xs, ys, aw = (d_w + 7) & ~7u, ah = (d_h + 7) & ~7u;
  size_t st, cst, csz, ysz;
  int self = 0;
  int base = fmt & ~AOM_IMG_FMT_HIGHBITDEPTH;
  if (!(base & AOM_IMG_FMT_PLANAR) || (stride_align & (stride_align - 1))) return NULL;
  if (!stride_align) stride_align = 1;
  if (!img) { img = (aom_image_t *)calloc(1, sizeof *img); if (!img) return NULL; self = 1; }
  else memset(img, 0, sizeof *img);
  xs = (unsigned)img_xshift(fmt); ys = (unsigned)img_yshift(fmt);
  st = ((size_t)aw * bytes + stride_align - 1) & ~(size_t)(stride_align - 1);
  cst = (((size_t)(aw >> xs) * bytes) + stride_align - 1) & ~(size_t)(stride_align - 1);
  ysz = st * ah; csz = cst * (ah >> ys);
  if (!data) {
    data = (unsigned char *)malloc(ysz + 2 * csz + 32);
    if (!data) { if (self) free(img); return NULL; }
    own = 1;
  }
  img->fmt = fmt; img->w = aw; img->h = ah; img->d_w = d_w; img->d_h = d_h; img->r_w = d_w; img->r_h = d_h;
  img->x_chroma_shift = xs; img->y_chroma_shift = ys;
  img->bit_depth = bytes == 2 ? 16 : 8;
  img->planes[0] = data; img->planes[1] = data + ysz; img->planes[2] = data + ysz + csz;
  img->stride[0] = (int)st; img->stride[1] = img->stride[2] = (int)cst;
  img->sz = ysz + 2 * csz;
  img->bps = (xs ? (ys ? 12 : 16) : 24) * (int)bytes;
  img->img_data = data; img->img_data_owner = own; img->self_allocd = self;
  return img;
}

AOM_API aom_image_t *aom_img_alloc(aom_image_t *img, int fmt, unsigned int d_w, unsigned int d_h, unsigned int align)
{
  return img_setup(img, fmt, d_w, d_h, align, NULL, 1);
}

AOM_API aom_image_t *aom_img_alloc_with_border(aom_image_t *img, int fmt, unsigned int d_w, unsigned int d_h, unsigned int align, unsigned int size_align, unsigned int border)
{
  (void)size_align; (void)border;
  return img_setup(img, fmt, d_w, d_h, align, NULL, 1);
}

AOM_API aom_image_t *aom_img_wrap(aom_image_t *img, int fmt, unsigned int d_w, unsigned int d_h, unsigned int align, unsigned char *img_data)
{
  return img_setup(img, fmt, d_w, d_h, align, img_data, 0);
}

AOM_API void aom_img_free(aom_image_t *img)
{
  if (!img) return;
  if (img->img_data && img->img_data_owner) free(img->img_data);
  if (img->self_allocd) free(img);
}

AOM_API int aom_img_plane_width(const aom_image_t *img, int plane)
{
  return plane > 0 && img->x_chroma_shift > 0 ? (int)((img->d_w + 1) >> img->x_chroma_shift) : (int)img->d_w;
}

AOM_API int aom_img_plane_height(const aom_image_t *img, int plane)
{
  return plane > 0 && img->y_chroma_shift > 0 ? (int)((img->d_h + 1) >> img->y_chroma_shift) : (int)img->d_h;
}

AOM_API int aom_img_set_rect(aom_image_t *img, unsigned int x, unsigned int y, unsigned int w, unsigned int h, unsigned int border)
{
  unsigned bytes;
  (void)border;
  if (!img || x > img->w || y > img->h || w > img->w - x || h > img->h - y) return -1;
  bytes = (img->fmt & AOM_IMG_FMT_HIGHBITDEPTH) ? 2 : 1;
  img->d_w = w; img->d_h = h;
  if (img->img_data) {
    size_t ysz = (size_t)img->stride[0] * img->h, csz = (size_t)img->stride[1] * (img->h >> img->y_chroma_shift);
    img->planes[0] = img->img_data + (size_t)y * img->stride[0] + (size_t)x * bytes;
    img->planes[1] = img->img_data + ysz + (size_t)(y >> img->y_chroma_shift) * img->stride[1] + (size_t)(x >> img->x_chroma_shift) * bytes;
    img->planes[2] = img->img_data + ysz + csz + (size_t)(y >> img->y_chroma_shift) * img->stride[2] + (size_t)(x >> img->x_chroma_shift) * bytes;
  }
  return 0;
}

AOM_API void aom_img_flip(aom_image_t *img)
{
  int i;
  if (!img) return;
  img->planes[0] += (ptrdiff_t)(img->d_h - 1) * img->stride[0];
  img->stride[0] = -img->stride[0];
  for (i = 1; i < 3; i++) {
    img->planes[i] += (ptrdiff_t)(((img->d_h + img->y_chroma_shift) >> img->y_chroma_shift) - 1) * img->stride[i];
    img->stride[i] = -img->stride[i];
  }
}

/* metadata is not carried by this decoder */
AOM_API void *aom_img_metadata_alloc(uint32_t type, const uint8_t *data, size_t sz, int insert_flag) { (void)type; (void)data; (void)sz; (void)insert_flag; return NULL; }
AOM_API void aom_img_metadata_free(void *metadata) { (void)metadata; }
AOM_API int aom_img_add_metadata(aom_image_t *img, uint32_t type, const uint8_t *data, size_t sz, int insert_flag)
{
  (void)img; (void)type; (void)data; (void)sz; (void)insert_flag;
  return -1;
}
AOM_API const void *aom_img_get_metadata(const aom_image_t *img, size_t index) { (void)img; (void)index; return NULL; }
AOM_API size_t aom_img_num_metadata(const aom_image_t *img) { (void)img; return 0; }
AOM_API void aom_img_remove_metadata(aom_image_t *img) { (void)img; }

/* ---------------------------------------------------------------- OBU helpers */
AOM_API int aom_uleb_decode(const uint8_t *buffer, size_t available, uint64_t *value, size_t *length)
{
  size_t i;
  uint64_t v = 0;
  if (!buffer || !value) return -1;
  for (i = 0; i < 8 && i < available; i++) {
    v |= (uint64_t)(buffer[i] & 0x7f) << (i * 7);
    if (!(buffer[i] & 0x80)) {
      if (length) *length = i + 1;
      if (v > 0xffffffffu) return -1;
      *value = v;
      return 0;
    }
  }
  return -1;
}

AOM_API size_t aom_uleb_size_in_bytes(uint64_t value)
{
  size_t n = 0;
  do { ++n; } while ((value >>= 7) != 0);
  return n;
}

AOM_API int aom_uleb_encode(uint64_t value, size_t available, uint8_t *coded_value, size_t *coded_size)
{
  size_t need = aom_uleb_size_in_bytes(value), i;
  if (!coded_value || !coded_size || available < need) return -1;
  for (i = 0; i < need; i++) {
    uint8_t b = (uint8_t)(value & 0x7f);
    value >>= 7;
    if (value) b |= 0x80;
    coded_value[i] = b;
  }
  *coded_size = need;
  return 0;
}

AOM_API int aom_uleb_encode_fixed_size(uint64_t value, size_t available, size_t pad_to_size, uint8_t *coded_value, size_t *coded_size)
{
  size_t i;
  if (!coded_value || !coded_size || available < pad_to_size || pad_to_size < aom_uleb_size_in_bytes(value)) return -1;
  for (i = 0; i < pad_to_size; i++) {
    uint8_t b = (uint8_t)(value & 0x7f);
    value >>= 7;
    if (i + 1 < pad_to_size) b |= 0x80;
    coded_value[i] = b;
  }
  *coded_size = pad_to_size;
  return 0;
}

AOM_API const char *aom_obu_type_to_string(int type)
{
  switch (type) {
  case 1: return "OBU_SEQUENCE_HEADER";
  case 2: return "OBU_TEMPORAL_DELIMITER";
  case 3: return "OBU_FRAME_HEADER";
  case 4: return "OBU_TILE_GROUP";
  case 5: return "OBU_METADATA";
  case 6: return "OBU_FRAME";
  case 7: return "OBU_REDUNDANT_FRAME_HEADER";
  case 8: return "OBU_TILE_LIST";
  case 15: return "OBU_PADDING";
  }
  return "<Invalid OBU Type>";
}
