/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libwebp.so.7 compatible encoding API (WebPConfig / WebPPicture / WebPEncode / simple API)
 * on top of the cats_vpx.h VP8 key-frame encoder and the cats_webp.h VP8L encoder.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cats_vpx.h"
#include "webp/encode.h"

extern uint8_t *cats_webp_scale_rgba(const uint8_t *src, int sw, int sh, int dw, int dh);

int WebPGetEncoderVersion(void) { return 0x010600; }

/* ---------------- config ---------------- */
int WebPConfigInitInternal(WebPConfig *c, WebPPreset preset, float quality, int version)
{
  if ((version >> 8) != (WEBP_ENCODER_ABI_VERSION >> 8) || !c) return 0;
  memset(c, 0, sizeof *c);
  c->quality = quality;
  c->target_size = 0;
  c->target_PSNR = 0.f;
  c->method = 4;
  c->sns_strength = 50;
  c->filter_strength = 60;
  c->filter_sharpness = 0;
  c->filter_type = 1;
  c->partitions = 0;
  c->segments = 4;
  c->pass = 1;
  c->qmin = 0;
  c->qmax = 100;
  c->show_compressed = 0;
  c->preprocessing = 0;
  c->autofilter = 0;
  c->partition_limit = 0;
  c->alpha_compression = 1;
  c->alpha_filtering = 1;
  c->alpha_quality = 100;
  c->lossless = 0;
  c->exact = 0;
  c->image_hint = WEBP_HINT_DEFAULT;
  c->emulate_jpeg_size = 0;
  c->thread_level = 0;
  c->low_memory = 0;
  c->near_lossless = 100;
  c->use_delta_palette = 0;
  c->use_sharp_yuv = 0;
  switch (preset) {
    case WEBP_PRESET_PICTURE: c->sns_strength = 80; c->filter_sharpness = 4; c->filter_strength = 35; c->preprocessing &= ~2; break;
    case WEBP_PRESET_PHOTO: c->sns_strength = 80; c->filter_sharpness = 3; c->filter_strength = 30; c->preprocessing |= 2; break;
    case WEBP_PRESET_DRAWING: c->sns_strength = 25; c->filter_sharpness = 6; c->filter_strength = 10; break;
    case WEBP_PRESET_ICON: c->sns_strength = 0; c->filter_strength = 0; c->preprocessing &= ~2; break;
    case WEBP_PRESET_TEXT: c->sns_strength = 0; c->filter_strength = 0; c->preprocessing &= ~2; c->segments = 2; break;
    default: break;
  }
  return WebPValidateConfig(c);
}

int WebPConfigLosslessPreset(WebPConfig *c, int level)
{
  if (!c || level < 0 || level > 9) return 0;
  c->lossless = 1;
  c->method = level;
  c->quality = 100.f * level / 9.f;
  return 1;
}

int WebPValidateConfig(const WebPConfig *c)
{
  if (!c) return 0;
  if (c->quality < 0 || c->quality > 100) return 0;
  if (c->target_size < 0) return 0;
  if (c->target_PSNR < 0) return 0;
  if (c->method < 0 || c->method > 6) return 0;
  if (c->segments < 1 || c->segments > 4) return 0;
  if (c->sns_strength < 0 || c->sns_strength > 100) return 0;
  if (c->filter_strength < 0 || c->filter_strength > 100) return 0;
  if (c->filter_sharpness < 0 || c->filter_sharpness > 7) return 0;
  if (c->filter_type < 0 || c->filter_type > 1) return 0;
  if (c->autofilter < 0 || c->autofilter > 1) return 0;
  if (c->pass < 1 || c->pass > 10) return 0;
  if (c->qmin < 0 || c->qmax > 100 || c->qmin > c->qmax) return 0;
  if (c->show_compressed < 0 || c->show_compressed > 1) return 0;
  if (c->preprocessing < 0 || c->preprocessing > 7) return 0;
  if (c->partitions < 0 || c->partitions > 3) return 0;
  if (c->partition_limit < 0 || c->partition_limit > 100) return 0;
  if (c->alpha_compression < 0) return 0;
  if (c->alpha_filtering < 0) return 0;
  if (c->alpha_quality < 0 || c->alpha_quality > 100) return 0;
  if (c->lossless < 0 || c->lossless > 1) return 0;
  if (c->near_lossless < 0 || c->near_lossless > 100) return 0;
  if (c->image_hint >= WEBP_HINT_LAST) return 0;
  if (c->emulate_jpeg_size < 0 || c->emulate_jpeg_size > 1) return 0;
  if (c->thread_level < 0 || c->thread_level > 1) return 0;
  if (c->low_memory < 0 || c->low_memory > 1) return 0;
  if (c->exact < 0 || c->exact > 1) return 0;
  if (c->use_sharp_yuv < 0 || c->use_sharp_yuv > 1) return 0;
  return 1;
}

/* ---------------- memory writer ---------------- */
void WebPMemoryWriterInit(WebPMemoryWriter *w)
{
  w->mem = NULL;
  w->size = 0;
  w->max_size = 0;
  w->pad[0] = 0;
}

int WebPMemoryWrite(const uint8_t *data, size_t size, const WebPPicture *pic)
{
  WebPMemoryWriter *w = (WebPMemoryWriter *)pic->custom_ptr;
  uint64_t next;
  if (!w) return 1;
  next = (uint64_t)w->size + size;
  if (next > w->max_size) {
    uint8_t *nm;
    uint64_t nsz = 2 * (uint64_t)w->max_size;
    if (nsz < next) nsz = next;
    if (nsz < 8192) nsz = 8192;
    nsz = (nsz + 8191) & ~8191ull;
    if (nsz != (size_t)nsz) return 0;
    nm = (uint8_t *)malloc((size_t)nsz);
    if (!nm) return 0;
    if (w->size > 0) memcpy(nm, w->mem, w->size);
    free(w->mem);
    w->mem = nm;
    w->max_size = (size_t)nsz;
  }
  if (size > 0) memcpy(w->mem + w->size, data, size);
  w->size = (size_t)next;
  return 1;
}

void WebPMemoryWriterClear(WebPMemoryWriter *w)
{
  if (w) {
    free(w->mem);
    w->mem = NULL;
    w->size = 0;
    w->max_size = 0;
  }
}

/* ---------------- picture ---------------- */
int WebPPictureInitInternal(WebPPicture *p, int version)
{
  if ((version >> 8) != (WEBP_ENCODER_ABI_VERSION >> 8) || !p) return 0;
  memset(p, 0, sizeof *p);
  p->colorspace = WEBP_YUV420;
  return 1;
}

int WebPPictureIsView(const WebPPicture *p)
{
  if (!p) return 0;
  return (p->use_argb ? p->memory_argb_ : p->memory_) == NULL;
}

void WebPPictureFree(WebPPicture *p)
{
  if (!p) return;
  free(p->memory_);
  free(p->memory_argb_);
  p->memory_ = NULL;
  p->memory_argb_ = NULL;
  p->y = p->u = p->v = p->a = NULL;
  p->argb = NULL;
}

static int pic_dims_ok(const WebPPicture *p) { return p->width > 0 && p->height > 0 && p->width <= WEBP_MAX_DIMENSION && p->height <= WEBP_MAX_DIMENSION; }

int WebPPictureAlloc(WebPPicture *p)
{
  if (!p) return 0;
  {
    WebPEncCSP csp = p->colorspace;
    int use_argb = p->use_argb, w = p->width, h = p->height;
    WebPPictureFree(p);
    p->colorspace = csp;
    p->use_argb = use_argb;
    p->width = w;
    p->height = h;
    if (!pic_dims_ok(p)) { p->error_code = VP8_ENC_ERROR_BAD_DIMENSION; return 0; }
    if (use_argb) {
      p->memory_argb_ = calloc((size_t)w * h + 1, 4);
      if (!p->memory_argb_) { p->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
      p->argb = (uint32_t *)p->memory_argb_;
      p->argb_stride = w;
    } else {
      int cw = (w + 1) / 2, ch = (h + 1) / 2, has_a = (csp & WEBP_CSP_ALPHA_BIT) != 0;
      size_t ys = (size_t)w * h, cs = (size_t)cw * ch, as = has_a ? ys : 0;
      uint8_t *m = (uint8_t *)calloc(ys + 2 * cs + as + 1, 1);
      if (!m) { p->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
      p->memory_ = m;
      p->y = m; p->y_stride = w;
      p->u = m + ys; p->v = m + ys + cs; p->uv_stride = cw;
      p->a = has_a ? m + ys + 2 * cs : NULL; p->a_stride = has_a ? w : 0;
    }
  }
  return 1;
}

int WebPPictureCopy(const WebPPicture *src, WebPPicture *dst)
{
  int y;
  if (!src || !dst) return 0;
  if (src == dst) return 1;
  *dst = *src;
  dst->memory_ = NULL; dst->memory_argb_ = NULL;
  dst->y = dst->u = dst->v = dst->a = NULL; dst->argb = NULL;
  if (!WebPPictureAlloc(dst)) return 0;
  if (src->use_argb) {
    for (y = 0; y < src->height; y++) memcpy(dst->argb + (size_t)y * dst->argb_stride, src->argb + (size_t)y * src->argb_stride, (size_t)src->width * 4);
  } else {
    int ch = (src->height + 1) / 2, cw = (src->width + 1) / 2;
    for (y = 0; y < src->height; y++) memcpy(dst->y + (size_t)y * dst->y_stride, src->y + (size_t)y * src->y_stride, (size_t)src->width);
    for (y = 0; y < ch; y++) { memcpy(dst->u + (size_t)y * dst->uv_stride, src->u + (size_t)y * src->uv_stride, (size_t)cw); memcpy(dst->v + (size_t)y * dst->uv_stride, src->v + (size_t)y * src->uv_stride, (size_t)cw); }
    if (src->a && dst->a) for (y = 0; y < src->height; y++) memcpy(dst->a + (size_t)y * dst->a_stride, src->a + (size_t)y * src->a_stride, (size_t)src->width);
  }
  return 1;
}

int WebPPictureView(const WebPPicture *src, int left, int top, int width, int height, WebPPicture *dst)
{
  if (!src || !dst) return 0;
  if (left < 0 || top < 0 || width <= 0 || height <= 0 || left + width > src->width || top + height > src->height) return 0;
  if (!src->use_argb && ((left | top) & 1)) { /* chroma must stay aligned */ }
  *dst = *src;
  dst->memory_ = NULL; dst->memory_argb_ = NULL;
  dst->width = width; dst->height = height;
  if (src->use_argb) dst->argb = src->argb + (size_t)top * src->argb_stride + left;
  else {
    dst->y = src->y + (size_t)top * src->y_stride + left;
    dst->u = src->u + (size_t)(top >> 1) * src->uv_stride + (left >> 1);
    dst->v = src->v + (size_t)(top >> 1) * src->uv_stride + (left >> 1);
    if (src->a) dst->a = src->a + (size_t)top * src->a_stride + left;
  }
  return 1;
}

int WebPPictureCrop(WebPPicture *p, int left, int top, int width, int height)
{
  WebPPicture tmp, v;
  if (!p || left < 0 || top < 0 || width <= 0 || height <= 0 || left + width > p->width || top + height > p->height) return 0;
  if (!p->use_argb) { left &= ~1; top &= ~1; }
  if (!WebPPictureView(p, left, top, width, height, &v)) return 0;
  tmp = v;
  tmp.memory_ = NULL; tmp.memory_argb_ = NULL;
  if (!WebPPictureCopy(&v, &tmp)) return 0;
  WebPPictureFree(p);
  *p = tmp;
  return 1;
}

/* RGBA8 snapshot of a picture (YUV treated with libwebp's studio-swing BT.601 inverse) */
static uint8_t *pic_to_rgba(const WebPPicture *p, int *has_alpha)
{
  uint8_t *rgba = (uint8_t *)malloc((size_t)p->width * p->height * 4 + 1);
  int x, y, alpha = 0;
  if (!rgba) return NULL;
  for (y = 0; y < p->height; y++) {
    for (x = 0; x < p->width; x++) {
      uint8_t *o = rgba + ((size_t)y * p->width + x) * 4;
      if (p->use_argb) {
        uint32_t v = p->argb[(size_t)y * p->argb_stride + x];
        o[0] = (uint8_t)(v >> 16); o[1] = (uint8_t)(v >> 8); o[2] = (uint8_t)v; o[3] = (uint8_t)(v >> 24);
      } else {
        cats_vp8d_yuv_px(p->y[(size_t)y * p->y_stride + x], p->u[(size_t)(y >> 1) * p->uv_stride + (x >> 1)], p->v[(size_t)(y >> 1) * p->uv_stride + (x >> 1)], o);
        if (p->a) o[3] = p->a[(size_t)y * p->a_stride + x];
      }
      if (o[3] != 255) alpha = 1;
    }
  }
  *has_alpha = alpha;
  return rgba;
}

static int pic_from_rgba(WebPPicture *p, const uint8_t *rgba, int stride_bytes, int w, int h)
{
  int x, y;
  if (!p->use_argb && p->colorspace != WEBP_YUV420A) { /* keep caller's choice; alpha plane only if requested or needed */ }
  p->width = w; p->height = h;
  if (p->use_argb) {
    if (!WebPPictureAlloc(p)) return 0;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
      const uint8_t *s = rgba + (size_t)y * stride_bytes + (size_t)x * 4;
      p->argb[(size_t)y * p->argb_stride + x] = ((uint32_t)s[3] << 24) | ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
    }
  } else {
    int any_alpha = 0, cw = (w + 1) / 2, ch = (h + 1) / 2;
    for (y = 0; y < h && !any_alpha; y++) for (x = 0; x < w; x++) if (rgba[(size_t)y * stride_bytes + (size_t)x * 4 + 3] != 255) { any_alpha = 1; break; }
    p->colorspace = any_alpha ? WEBP_YUV420A : WEBP_YUV420;
    if (!WebPPictureAlloc(p)) return 0;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
      const uint8_t *s = rgba + (size_t)y * stride_bytes + (size_t)x * 4;
      int yy = (16839 * s[0] + 33059 * s[1] + 6420 * s[2] + (16 << 16) + (1 << 15)) >> 16;
      p->y[(size_t)y * p->y_stride + x] = (uint8_t)(yy < 0 ? 0 : yy > 255 ? 255 : yy);
      if (p->a) p->a[(size_t)y * p->a_stride + x] = s[3];
    }
    for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) {
      int r = 0, g = 0, b = 0, k, u, v;
      for (k = 0; k < 4; k++) {
        int xx = 2 * x + (k & 1), yy = 2 * y + (k >> 1);
        const uint8_t *s;
        if (xx >= w) xx = w - 1;
        if (yy >= h) yy = h - 1;
        s = rgba + (size_t)yy * stride_bytes + (size_t)xx * 4; r += s[0]; g += s[1]; b += s[2];
      }
      u = (-9719 * r - 19081 * g + 28800 * b + (128 << 18) + (1 << 17)) >> 18;
      v = (28800 * r - 24116 * g - 4684 * b + (128 << 18) + (1 << 17)) >> 18;
      p->u[(size_t)y * p->uv_stride + x] = (uint8_t)(u < 0 ? 0 : u > 255 ? 255 : u);
      p->v[(size_t)y * p->uv_stride + x] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
    }
  }
  return 1;
}

/* generic import: order selects channel layout, step is bytes per pixel */
static int pic_import(WebPPicture *p, const uint8_t *src, int stride, int step, int ri, int gi, int bi, int ai)
{
  uint8_t *rgba;
  int x, y, rc;
  if (!p || !src) return 0;
  if (!pic_dims_ok(p)) { p->error_code = VP8_ENC_ERROR_BAD_DIMENSION; return 0; }
  rgba = (uint8_t *)malloc((size_t)p->width * p->height * 4 + 1);
  if (!rgba) { p->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
  for (y = 0; y < p->height; y++) for (x = 0; x < p->width; x++) {
    const uint8_t *s = src + (ptrdiff_t)y * stride + (size_t)x * step;
    uint8_t *o = rgba + ((size_t)y * p->width + x) * 4;
    o[0] = s[ri]; o[1] = s[gi]; o[2] = s[bi]; o[3] = ai >= 0 ? s[ai] : 255;
  }
  rc = pic_from_rgba(p, rgba, p->width * 4, p->width, p->height);
  free(rgba);
  return rc;
}
int WebPPictureImportRGB(WebPPicture *p, const uint8_t *s, int st) { return pic_import(p, s, st, 3, 0, 1, 2, -1); }
int WebPPictureImportBGR(WebPPicture *p, const uint8_t *s, int st) { return pic_import(p, s, st, 3, 2, 1, 0, -1); }
int WebPPictureImportRGBA(WebPPicture *p, const uint8_t *s, int st) { return pic_import(p, s, st, 4, 0, 1, 2, 3); }
int WebPPictureImportBGRA(WebPPicture *p, const uint8_t *s, int st) { return pic_import(p, s, st, 4, 2, 1, 0, 3); }
int WebPPictureImportRGBX(WebPPicture *p, const uint8_t *s, int st) { return pic_import(p, s, st, 4, 0, 1, 2, -1); }
int WebPPictureImportBGRX(WebPPicture *p, const uint8_t *s, int st) { return pic_import(p, s, st, 4, 2, 1, 0, -1); }

int WebPPictureARGBToYUVA(WebPPicture *p, WebPEncCSP csp)
{
  uint8_t *rgba;
  int has_alpha, rc;
  if (!p || !p->use_argb || !p->argb) return 0;
  if ((csp & WEBP_CSP_UV_MASK) != WEBP_YUV420) { p->error_code = VP8_ENC_ERROR_INVALID_CONFIGURATION; return 0; }
  rgba = pic_to_rgba(p, &has_alpha);
  if (!rgba) { p->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
  {
    int w = p->width, h = p->height;
    WebPPictureFree(p);
    p->use_argb = 0;
    p->colorspace = (csp & WEBP_CSP_ALPHA_BIT) ? WEBP_YUV420A : WEBP_YUV420;
    rc = pic_from_rgba(p, rgba, w * 4, w, h);
    if (rc && !(csp & WEBP_CSP_ALPHA_BIT) && !has_alpha) p->colorspace = WEBP_YUV420;
  }
  free(rgba);
  return rc;
}
int WebPPictureARGBToYUVADithered(WebPPicture *p, WebPEncCSP csp, float dithering) { (void)dithering; return WebPPictureARGBToYUVA(p, csp); }
int WebPPictureSharpARGBToYUVA(WebPPicture *p) { return WebPPictureARGBToYUVA(p, WEBP_YUV420); }
int WebPPictureSmartARGBToYUVA(WebPPicture *p) { return WebPPictureARGBToYUVA(p, WEBP_YUV420); }

int WebPPictureYUVAToARGB(WebPPicture *p)
{
  uint8_t *rgba;
  int has_alpha, w, h, x, y;
  if (!p || p->use_argb || !p->y) return 0;
  rgba = pic_to_rgba(p, &has_alpha);
  if (!rgba) { p->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
  w = p->width; h = p->height;
  WebPPictureFree(p);
  p->use_argb = 1;
  p->width = w; p->height = h;
  if (!WebPPictureAlloc(p)) { free(rgba); return 0; }
  for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
    const uint8_t *s = rgba + ((size_t)y * w + x) * 4;
    p->argb[(size_t)y * p->argb_stride + x] = ((uint32_t)s[3] << 24) | ((uint32_t)s[0] << 16) | ((uint32_t)s[1] << 8) | s[2];
  }
  free(rgba);
  return 1;
}

int WebPPictureRescale(WebPPicture *p, int width, int height)
{
  uint8_t *rgba, *sc;
  int has_alpha, rc, use_argb;
  WebPEncCSP csp;
  if (!p || (!p->use_argb && !p->y)) return 0;
  if (width <= 0 && height <= 0) return 0;
  if (width <= 0) width = (int)(((int64_t)p->width * height + p->height / 2) / p->height);
  if (height <= 0) height = (int)(((int64_t)p->height * width + p->width / 2) / p->width);
  if (width <= 0) width = 1;
  if (height <= 0) height = 1;
  if (width > WEBP_MAX_DIMENSION || height > WEBP_MAX_DIMENSION) return 0;
  rgba = pic_to_rgba(p, &has_alpha);
  if (!rgba) { p->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
  sc = cats_webp_scale_rgba(rgba, p->width, p->height, width, height);
  free(rgba);
  if (!sc) { p->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
  use_argb = p->use_argb; csp = p->colorspace;
  WebPPictureFree(p);
  p->use_argb = use_argb; p->colorspace = csp;
  rc = pic_from_rgba(p, sc, width * 4, width, height);
  free(sc);
  return rc;
}

int WebPPictureHasTransparency(const WebPPicture *p)
{
  int x, y;
  if (!p) return 0;
  if (p->use_argb) {
    for (y = 0; y < p->height; y++) for (x = 0; x < p->width; x++) if ((p->argb[(size_t)y * p->argb_stride + x] >> 24) != 0xff) return 1;
    return 0;
  }
  if (!p->a) return 0;
  for (y = 0; y < p->height; y++) for (x = 0; x < p->width; x++) if (p->a[(size_t)y * p->a_stride + x] != 0xff) return 1;
  return 0;
}

void WebPCleanupTransparentArea(WebPPicture *p)
{
  int x, y;
  if (!p || !p->use_argb) return;
  for (y = 0; y < p->height; y++) for (x = 0; x < p->width; x++) {
    uint32_t *px = p->argb + (size_t)y * p->argb_stride + x;
    if ((*px >> 24) == 0) *px = 0;
  }
}

void WebPBlendAlpha(WebPPicture *p, uint32_t bg)
{
  int x, y;
  if (!p || !p->use_argb) return;
  {
    uint32_t br = (bg >> 16) & 0xff, bgc = (bg >> 8) & 0xff, bb = bg & 0xff;
    for (y = 0; y < p->height; y++) for (x = 0; x < p->width; x++) {
      uint32_t *px = p->argb + (size_t)y * p->argb_stride + x, a = *px >> 24, r = (*px >> 16) & 0xff, g = (*px >> 8) & 0xff, b = *px & 0xff;
      r = (r * a + br * (255 - a) + 127) / 255; g = (g * a + bgc * (255 - a) + 127) / 255; b = (b * a + bb * (255 - a) + 127) / 255;
      *px = 0xff000000u | (r << 16) | (g << 8) | b;
    }
  }
}

/* ---------------- distortion ---------------- */
static float psnr_from_sse(double sse, double count)
{
  if (sse <= 0 || count <= 0) return 99.f;
  { double v = 10. * log10(255. * 255. * count / sse); return (float)(v > 99. ? 99. : v); }
}

int WebPPlaneDistortion(const uint8_t *src, size_t sstride, const uint8_t *ref, size_t rstride, int width, int height, size_t x_step, int type, float *result, float *result_max)
{
  double sse = 0;
  int x, y;
  (void)result_max;
  if (!src || !ref || !result || width <= 0 || height <= 0 || type != 0) return 0;
  for (y = 0; y < height; y++) for (x = 0; x < width; x++) {
    int d = (int)src[y * sstride + x * x_step] - (int)ref[y * rstride + x * x_step];
    sse += (double)d * d;
  }
  *result = psnr_from_sse(sse, (double)width * height);
  return 1;
}

int WebPPictureDistortion(const WebPPicture *src, const WebPPicture *ref, int metric, float result[5])
{
  uint8_t *a, *b;
  int ha, hb, x, y, c;
  double sse[4] = {0, 0, 0, 0};
  if (!src || !ref || !result || src->width != ref->width || src->height != ref->height || metric != 0) return 0;
  if (src->use_argb != ref->use_argb) return 0;
  a = pic_to_rgba(src, &ha); b = pic_to_rgba(ref, &hb);
  if (!a || !b) { free(a); free(b); return 0; }
  for (y = 0; y < src->height; y++) for (x = 0; x < src->width; x++) for (c = 0; c < 4; c++) {
    int d = (int)a[((size_t)y * src->width + x) * 4 + c] - (int)b[((size_t)y * src->width + x) * 4 + c];
    sse[c] += (double)d * d;
  }
  {
    double n = (double)src->width * src->height;
    result[0] = psnr_from_sse(sse[2], n);   /* B */
    result[1] = psnr_from_sse(sse[1], n);   /* G */
    result[2] = psnr_from_sse(sse[0], n);   /* R */
    result[3] = psnr_from_sse(sse[3], n);   /* A */
    result[4] = psnr_from_sse(sse[0] + sse[1] + sse[2] + sse[3], 4. * n);
  }
  free(a); free(b);
  return 1;
}

/* ---------------- encode ---------------- */
static int emit(WebPPicture *pic, const uint8_t *data, size_t n)
{
  if (!pic->writer) { pic->error_code = VP8_ENC_ERROR_NULL_PARAMETER; return 0; }
  if (!pic->writer(data, n, pic)) { pic->error_code = VP8_ENC_ERROR_BAD_WRITE; return 0; }
  return 1;
}

/* encode RGBA to a malloc'd WebP; returns 0 on success */
static int enc_rgba(const uint8_t *rgba, int w, int h, size_t stride, int alpha, int lossless, float quality, uint8_t **out, size_t *n)
{
  uint8_t *packed = NULL;
  const uint8_t *src = rgba;
  unsigned ch = alpha ? 4 : 3;
  size_t row = (size_t)w * ch;
  int rc;
  if (!alpha) {
    int x, y;
    packed = (uint8_t *)malloc((size_t)w * h * 3 + 1);
    if (!packed) return -5;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) memcpy(packed + (size_t)y * row + (size_t)x * 3, rgba + y * stride + (size_t)x * 4, 3);
    src = packed;
    stride = row;
  }
  if (lossless) {
    rc = cats_webp_encode(src, stride * (size_t)(h - 1) + row, (unsigned)w, (unsigned)h, ch, stride, out, n);
  } else {
    cats_vpx_webp_config_v1734 c;
    cats_vpx_webp_stats_v1734 st;
    unsigned q = (unsigned)((100.f - quality) * 127.f / 100.f + 0.5f);
    memset(&c, 0, sizeof c);
    c.width = (unsigned)w; c.height = (unsigned)h; c.channels = ch;
    c.q_min = c.q_max = q > 127 ? 127 : q;
    c.q_trials = 1;
    rc = cats_vpx_webp_encode_rgb_v1734(src, stride * (size_t)(h - 1) + row, stride, &c, out, n, &st);
  }
  free(packed);
  return rc;
}

int WebPEncode(const WebPConfig *config, WebPPicture *pic)
{
  uint8_t *rgba, *out = NULL;
  size_t n = 0;
  int has_alpha, rc;
  if (!pic) return 0;
  pic->error_code = VP8_ENC_OK;
  if (!config) { pic->error_code = VP8_ENC_ERROR_NULL_PARAMETER; return 0; }
  if (!WebPValidateConfig(config)) { pic->error_code = VP8_ENC_ERROR_INVALID_CONFIGURATION; return 0; }
  if (!pic_dims_ok(pic)) { pic->error_code = VP8_ENC_ERROR_BAD_DIMENSION; return 0; }
  if ((pic->use_argb && !pic->argb) || (!pic->use_argb && (!pic->y || !pic->u || !pic->v))) { pic->error_code = VP8_ENC_ERROR_NULL_PARAMETER; return 0; }
  if (!config->lossless && pic->use_argb && 0) return 0;
  rgba = pic_to_rgba(pic, &has_alpha);
  if (!rgba) { pic->error_code = VP8_ENC_ERROR_OUT_OF_MEMORY; return 0; }
  rc = enc_rgba(rgba, pic->width, pic->height, (size_t)pic->width * 4, has_alpha, config->lossless, config->quality, &out, &n);
  free(rgba);
  if (rc) { pic->error_code = rc == -5 ? VP8_ENC_ERROR_OUT_OF_MEMORY : VP8_ENC_ERROR_BAD_DIMENSION; free(out); return 0; }
  rc = emit(pic, out, n);
  if (rc && pic->stats) { memset(pic->stats, 0, sizeof *pic->stats); pic->stats->coded_size = (int)n; }
  free(out);
  return rc;
}

/* ---------------- simple API ---------------- */
static size_t simple_enc(const uint8_t *src, int w, int h, int stride, int ri, int gi, int bi, int ai, int step, int lossless, float q, uint8_t **output)
{
  uint8_t *rgba, *out = NULL;
  size_t n = 0;
  int x, y, alpha = 0, rc;
  if (output) *output = NULL;
  if (!src || !output || w <= 0 || h <= 0 || w > WEBP_MAX_DIMENSION || h > WEBP_MAX_DIMENSION || stride < w * step) return 0;
  rgba = (uint8_t *)malloc((size_t)w * h * 4 + 1);
  if (!rgba) return 0;
  for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
    const uint8_t *s = src + (ptrdiff_t)y * stride + (size_t)x * step;
    uint8_t *o = rgba + ((size_t)y * w + x) * 4;
    o[0] = s[ri]; o[1] = s[gi]; o[2] = s[bi]; o[3] = ai >= 0 ? s[ai] : 255;
    if (o[3] != 255) alpha = 1;
  }
  if (q < 0) q = 0;
  if (q > 100) q = 100;
  rc = enc_rgba(rgba, w, h, (size_t)w * 4, alpha, lossless, q, &out, &n);
  free(rgba);
  if (rc) { free(out); return 0; }
  *output = out;
  return n;
}
size_t WebPEncodeRGB(const uint8_t *s, int w, int h, int st, float q, uint8_t **o) { return simple_enc(s, w, h, st, 0, 1, 2, -1, 3, 0, q, o); }
size_t WebPEncodeBGR(const uint8_t *s, int w, int h, int st, float q, uint8_t **o) { return simple_enc(s, w, h, st, 2, 1, 0, -1, 3, 0, q, o); }
size_t WebPEncodeRGBA(const uint8_t *s, int w, int h, int st, float q, uint8_t **o) { return simple_enc(s, w, h, st, 0, 1, 2, 3, 4, 0, q, o); }
size_t WebPEncodeBGRA(const uint8_t *s, int w, int h, int st, float q, uint8_t **o) { return simple_enc(s, w, h, st, 2, 1, 0, 3, 4, 0, q, o); }
size_t WebPEncodeLosslessRGB(const uint8_t *s, int w, int h, int st, uint8_t **o) { return simple_enc(s, w, h, st, 0, 1, 2, -1, 3, 1, 100, o); }
size_t WebPEncodeLosslessBGR(const uint8_t *s, int w, int h, int st, uint8_t **o) { return simple_enc(s, w, h, st, 2, 1, 0, -1, 3, 1, 100, o); }
size_t WebPEncodeLosslessRGBA(const uint8_t *s, int w, int h, int st, uint8_t **o) { return simple_enc(s, w, h, st, 0, 1, 2, 3, 4, 1, 100, o); }
size_t WebPEncodeLosslessBGRA(const uint8_t *s, int w, int h, int st, uint8_t **o) { return simple_enc(s, w, h, st, 2, 1, 0, 3, 4, 1, 100, o); }

int WebPGetColorPalette(const WebPPicture *pic, uint32_t *palette) { (void)pic; (void)palette; return 0; }
