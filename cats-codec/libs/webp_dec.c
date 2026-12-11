/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libwebp.so.7 / libwebpdecoder.so.3 compatible decoding API on top of cats_vpx.h (VP8, VP8L, ALPH).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cats_vpx.h"
#include "webp/decode.h"

/* ---------------- container parsing ---------------- */
typedef struct {
  int format;            /* 1 lossy, 2 lossless */
  int has_alpha, has_anim;
  int width, height;
  const uint8_t *vp8;    /* VP8 / VP8L payload */
  size_t vp8_n;
  const uint8_t *alph;
  size_t alph_n;
  int riff;
  size_t riff_size;      /* total bytes the RIFF claims (incl. 8 byte header), 0 if bare */
} webp_info;

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* returns VP8StatusCode; NOT_ENOUGH_DATA when the header is not fully available */
static int webp_parse(const uint8_t *data, size_t n, webp_info *wi)
{
  size_t off;
  int canvas_w = 0, canvas_h = 0, vp8x = 0;
  memset(wi, 0, sizeof *wi);
  if (!data || n < 12) return n < 12 && data ? VP8_STATUS_NOT_ENOUGH_DATA : VP8_STATUS_INVALID_PARAM;
  if (!memcmp(data, "RIFF", 4) || !memcmp(data, "ALPH", 4) || !memcmp(data, "VP8 ", 4) || !memcmp(data, "VP8L", 4)) {
    if (data[0] == 'R') {
      uint32_t sz;
      if (memcmp(data + 8, "WEBP", 4)) return VP8_STATUS_BITSTREAM_ERROR;
      sz = rd32(data + 4);
      if (sz < 12 || sz > 0xfffffff6u) return VP8_STATUS_BITSTREAM_ERROR;
      wi->riff = 1;
      wi->riff_size = (size_t)sz + 8;
      off = 12;
    } else off = 0;
    for (; off + 8 <= n;) {
      const uint8_t *c = data + off;
      size_t len = rd32(c + 4), avail;
      off += 8;
      avail = n - off;
      if (!memcmp(c, "VP8X", 4)) {
        if (len < 10) return VP8_STATUS_BITSTREAM_ERROR;
        if (avail < 10) return VP8_STATUS_NOT_ENOUGH_DATA;
        vp8x = 1;
        wi->has_alpha = (c[8] & 0x10) != 0;
        wi->has_anim = (c[8] & 0x02) != 0;
        canvas_w = 1 + (c[12] | (c[13] << 8) | (c[14] << 16));
        canvas_h = 1 + (c[15] | (c[16] << 8) | (c[17] << 16));
      } else if (!memcmp(c, "ALPH", 4)) {
        if (!wi->alph) { wi->alph = data + off; wi->alph_n = len < avail ? len : avail; }
        if (len > avail) return VP8_STATUS_NOT_ENOUGH_DATA;
      } else if (!memcmp(c, "VP8 ", 4) || !memcmp(c, "VP8L", 4)) {
        int lossless = c[3] == 'L';
        if (avail < (lossless ? 5u : 10u)) return VP8_STATUS_NOT_ENOUGH_DATA;
        wi->format = lossless ? 2 : 1;
        wi->vp8 = data + off;
        wi->vp8_n = len < avail ? len : avail;
        if (lossless) {
          const uint8_t *p = wi->vp8;
          if (p[0] != 0x2f) return VP8_STATUS_BITSTREAM_ERROR;
          wi->width = 1 + (p[1] | ((p[2] & 0x3f) << 8));
          wi->height = 1 + ((p[2] >> 6) | (p[3] << 2) | ((p[4] & 0xf) << 10));
          if (p[4] & 0x10) wi->has_alpha = 1;
        } else {
          const uint8_t *p = wi->vp8;
          if (p[3] != 0x9d || p[4] != 1 || p[5] != 0x2a || (p[0] & 1)) return VP8_STATUS_BITSTREAM_ERROR;
          wi->width = (p[6] | (p[7] << 8)) & 0x3fff;
          wi->height = (p[8] | (p[9] << 8)) & 0x3fff;
        }
        if (!wi->width || !wi->height) return VP8_STATUS_BITSTREAM_ERROR;
        if (vp8x && !wi->has_anim && (canvas_w != wi->width || canvas_h != wi->height)) return VP8_STATUS_BITSTREAM_ERROR;
        if (len > avail) wi->vp8_n = avail;
        return VP8_STATUS_OK;
      } else if (!memcmp(c, "ANMF", 4) || !memcmp(c, "ANIM", 4)) {
        wi->has_anim = 1;
      }
      if (len + (len & 1) > avail) { if (wi->has_anim) break; return VP8_STATUS_NOT_ENOUGH_DATA; }
      off += len + (len & 1);
    }
    if (wi->has_anim) { wi->width = canvas_w; wi->height = canvas_h; return VP8_STATUS_OK; }
    return VP8_STATUS_NOT_ENOUGH_DATA;
  }
  if (data[0] == 0x2f && n >= 5) {
    wi->format = 2;
    wi->vp8 = data; wi->vp8_n = n;
    wi->width = 1 + (data[1] | ((data[2] & 0x3f) << 8));
    wi->height = 1 + ((data[2] >> 6) | (data[3] << 2) | ((data[4] & 0xf) << 10));
    wi->has_alpha = (data[4] & 0x10) != 0;
    return VP8_STATUS_OK;
  }
  if (n >= 10 && data[3] == 0x9d && data[4] == 1 && data[5] == 0x2a && !(data[0] & 1)) {
    wi->format = 1;
    wi->vp8 = data; wi->vp8_n = n;
    wi->width = (data[6] | (data[7] << 8)) & 0x3fff;
    wi->height = (data[8] | (data[9] << 8)) & 0x3fff;
    return wi->width && wi->height ? VP8_STATUS_OK : VP8_STATUS_BITSTREAM_ERROR;
  }
  return VP8_STATUS_BITSTREAM_ERROR;
}

/* ---------------- version / info ---------------- */
int WebPGetDecoderVersion(void) { return 0x010600; }

int WebPGetInfo(const uint8_t *data, size_t size, int *w, int *h)
{
  webp_info wi;
  if (webp_parse(data, size, &wi) != VP8_STATUS_OK) return 0;
  if (wi.has_anim && !wi.format) { if (w) *w = wi.width; if (h) *h = wi.height; return 1; }
  if (w) *w = wi.width;
  if (h) *h = wi.height;
  return 1;
}

VP8StatusCode WebPGetFeaturesInternal(const uint8_t *data, size_t size, WebPBitstreamFeatures *f, int version)
{
  webp_info wi;
  int st;
  if ((version >> 8) != (WEBP_DECODER_ABI_VERSION >> 8)) return VP8_STATUS_INVALID_PARAM;
  if (!f || !data) return VP8_STATUS_INVALID_PARAM;
  memset(f, 0, sizeof *f);
  st = webp_parse(data, size, &wi);
  if (st != VP8_STATUS_OK) return (VP8StatusCode)st;
  f->width = wi.width;
  f->height = wi.height;
  f->has_alpha = wi.has_alpha || wi.alph != NULL;
  f->has_animation = wi.has_anim;
  f->format = wi.has_anim && !wi.format ? 0 : wi.format;
  return VP8_STATUS_OK;
}

int VP8CheckSignature(const uint8_t *data, size_t n) { return n >= 6 && data[3] == 0x9d && data[4] == 1 && data[5] == 0x2a; }
int VP8GetInfo(const uint8_t *data, size_t n, size_t chunk_size, int *w, int *h)
{
  unsigned bits, key, profile, show, part;
  if (!data || n < 10 || !VP8CheckSignature(data, n)) return 0;
  bits = data[0] | (data[1] << 8) | (data[2] << 16);
  key = !(bits & 1);
  profile = (bits >> 1) & 7;
  show = (bits >> 4) & 1;
  part = bits >> 5;
  if (!key || profile > 3 || !show || part >= chunk_size) return 0;
  if (w) *w = ((data[7] << 8) | data[6]) & 0x3fff;
  if (h) *h = ((data[9] << 8) | data[8]) & 0x3fff;
  return 1;
}
int VP8LCheckSignature(const uint8_t *data, size_t n) { return n >= 5 && data[0] == 0x2f && (data[4] >> 5) == 0; }
int VP8LGetInfo(const uint8_t *data, size_t n, int *w, int *h, int *has_alpha)
{
  if (!data || n < 5 || !VP8LCheckSignature(data, n)) return 0;
  if (w) *w = 1 + (data[1] | ((data[2] & 0x3f) << 8));
  if (h) *h = 1 + ((data[2] >> 6) | (data[3] << 2) | ((data[4] & 0xf) << 10));
  if (has_alpha) *has_alpha = (data[4] >> 4) & 1;
  return 1;
}

/* ---------------- memory ---------------- */
void *WebPMalloc(size_t size) { return malloc(size); }
void WebPFree(void *p) { free(p); }
void *WebPSafeMalloc(uint64_t nmemb, size_t size)
{
  uint64_t total;
  if (!nmemb || !size || nmemb > (1ull << 34) / size) return NULL;
  total = nmemb * size;
  return malloc((size_t)total);
}
void *WebPSafeCalloc(uint64_t nmemb, size_t size)
{
  if (!nmemb || !size || nmemb > (1ull << 34) / size) return NULL;
  return calloc((size_t)nmemb, size);
}
void WebPSafeFree(void *p) { free(p); }

void WebPCopyPlane(const uint8_t *src, int src_stride, uint8_t *dst, int dst_stride, int width, int height)
{
  while (height-- > 0) { memcpy(dst, src, (size_t)width); src += src_stride; dst += dst_stride; }
}

/* ---------------- worker interface (synchronous) ---------------- */
#include "webp/decode.h"
typedef enum { WEBP_W_NOT_OK = 0, WEBP_W_OK, WEBP_W_WORK } webp_wstatus;
typedef int (*webp_wh)(void *, void *);
typedef struct {
  void *impl_;
  webp_wstatus status_;
  webp_wh hook;
  void *data1, *data2;
  int had_error;
} webp_worker;
typedef struct {
  void (*Init)(webp_worker *);
  int (*Reset)(webp_worker *);
  int (*Sync)(webp_worker *);
  void (*Launch)(webp_worker *);
  void (*Execute)(webp_worker *);
  void (*End)(webp_worker *);
} webp_winterface;
static void ww_init(webp_worker *w) { memset(w, 0, sizeof *w); w->status_ = WEBP_W_NOT_OK; }
static int ww_sync(webp_worker *w) { return !w->had_error; }
static int ww_reset(webp_worker *w) { if (w->status_ == WEBP_W_NOT_OK) { w->status_ = WEBP_W_OK; w->had_error = 0; } return 1; }
static void ww_execute(webp_worker *w) { if (w->hook) w->had_error |= !w->hook(w->data1, w->data2); }
static void ww_launch(webp_worker *w) { ww_execute(w); }
static void ww_end(webp_worker *w) { w->status_ = WEBP_W_NOT_OK; }
static webp_winterface g_winterface = {ww_init, ww_reset, ww_sync, ww_launch, ww_execute, ww_end};
int WebPSetWorkerInterface(const webp_winterface *iface)
{
  if (!iface || !iface->Init || !iface->Reset || !iface->Sync || !iface->Launch || !iface->Execute || !iface->End) return 0;
  g_winterface = *iface;
  return 1;
}
const webp_winterface *WebPGetWorkerInterface(void) { return &g_winterface; }

/* ---------------- decode buffers ---------------- */
static int csp_is_rgb(int m) { return m < MODE_YUV; }
static int csp_bpp(int m)
{
  switch (m) {
    case MODE_RGB: case MODE_BGR: return 3;
    case MODE_RGBA: case MODE_BGRA: case MODE_ARGB: case MODE_rgbA: case MODE_bgrA: case MODE_Argb: return 4;
    case MODE_RGBA_4444: case MODE_rgbA_4444: case MODE_RGB_565: return 2;
    default: return 0;
  }
}

int WebPInitDecBufferInternal(WebPDecBuffer *b, int version)
{
  if ((version >> 8) != (WEBP_DECODER_ABI_VERSION >> 8) || !b) return 0;
  memset(b, 0, sizeof *b);
  return 1;
}

void WebPFreeDecBuffer(WebPDecBuffer *b)
{
  if (b) {
    if (!b->is_external_memory) free(b->private_memory);
    b->private_memory = NULL;
  }
}

int WebPInitDecoderConfigInternal(WebPDecoderConfig *c, int version)
{
  if ((version >> 8) != (WEBP_DECODER_ABI_VERSION >> 8) || !c) return 0;
  memset(c, 0, sizeof *c);
  return WebPInitDecBufferInternal(&c->output, version);
}

/* allocate pixel storage for a buffer of w x h unless external */
static VP8StatusCode webp_alloc_buffer(WebPDecBuffer *b, int w, int h)
{
  int m = b->colorspace;
  if (w <= 0 || h <= 0 || m < 0 || m >= MODE_LAST) return VP8_STATUS_INVALID_PARAM;
  if (b->width != w || b->height != h) {
    if (b->is_external_memory && (b->width || b->height)) return VP8_STATUS_INVALID_PARAM;
  }
  if (!b->width && !b->height) { b->width = w; b->height = h; }
  if (csp_is_rgb(m)) {
    int stride = w * csp_bpp(m);
    size_t size = (size_t)stride * h;
    if (b->is_external_memory) {
      WebPRGBABuffer *r = &b->u.RGBA;
      if (!r->rgba || r->size < (size_t)(r->stride < 0 ? -r->stride : r->stride) * (h - 1) + (size_t)stride) return VP8_STATUS_INVALID_PARAM;
      if ((r->stride < 0 ? -r->stride : r->stride) < stride) return VP8_STATUS_INVALID_PARAM;
    } else {
      free(b->private_memory);
      b->private_memory = (uint8_t *)malloc(size ? size : 1);
      if (!b->private_memory) return VP8_STATUS_OUT_OF_MEMORY;
      b->u.RGBA.rgba = b->private_memory;
      b->u.RGBA.stride = stride;
      b->u.RGBA.size = size;
    }
  } else {
    int cw = (w + 1) / 2, ch = (h + 1) / 2;
    if (b->is_external_memory) {
      WebPYUVABuffer *y = &b->u.YUVA;
      if (!y->y || !y->u || !y->v || y->y_stride < w || y->u_stride < cw || y->v_stride < cw) return VP8_STATUS_INVALID_PARAM;
      if (y->y_size < (size_t)y->y_stride * (h - 1) + w || y->u_size < (size_t)y->u_stride * (ch - 1) + cw || y->v_size < (size_t)y->v_stride * (ch - 1) + cw) return VP8_STATUS_INVALID_PARAM;
      if (m == MODE_YUVA && (!y->a || y->a_stride < w)) return VP8_STATUS_INVALID_PARAM;
    } else {
      size_t ys = (size_t)w * h, cs = (size_t)cw * ch, as = m == MODE_YUVA ? ys : 0;
      uint8_t *mem;
      free(b->private_memory);
      mem = (uint8_t *)malloc(ys + 2 * cs + as + 1);
      if (!mem) return VP8_STATUS_OUT_OF_MEMORY;
      b->private_memory = mem;
      b->u.YUVA.y = mem; b->u.YUVA.y_stride = w; b->u.YUVA.y_size = ys;
      b->u.YUVA.u = mem + ys; b->u.YUVA.u_stride = cw; b->u.YUVA.u_size = cs;
      b->u.YUVA.v = mem + ys + cs; b->u.YUVA.v_stride = cw; b->u.YUVA.v_size = cs;
      b->u.YUVA.a = as ? mem + ys + 2 * cs : NULL; b->u.YUVA.a_stride = as ? w : 0; b->u.YUVA.a_size = as;
    }
  }
  return VP8_STATUS_OK;
}

/* ---------------- pixel conversion ---------------- */
static uint8_t mul23(int x, int a) { return (uint8_t)(((uint32_t)x * ((uint32_t)a * 32897u)) >> 23); }

static void store_px(int mode, uint8_t *o, int r, int g, int b, int a, int lossy_premult)
{
  switch (mode) {
    case MODE_RGB: o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)b; break;
    case MODE_BGR: o[0] = (uint8_t)b; o[1] = (uint8_t)g; o[2] = (uint8_t)r; break;
    case MODE_RGBA: o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)b; o[3] = (uint8_t)a; break;
    case MODE_BGRA: o[0] = (uint8_t)b; o[1] = (uint8_t)g; o[2] = (uint8_t)r; o[3] = (uint8_t)a; break;
    case MODE_ARGB: o[0] = (uint8_t)a; o[1] = (uint8_t)r; o[2] = (uint8_t)g; o[3] = (uint8_t)b; break;
    case MODE_RGB_565: o[0] = (uint8_t)((r & 0xf8) | (g >> 5)); o[1] = (uint8_t)(((g << 3) & 0xe0) | (b >> 3)); break;
    case MODE_RGBA_4444: o[0] = (uint8_t)((r & 0xf0) | (g >> 4)); o[1] = (uint8_t)((b & 0xf0) | (a >> 4)); break;
    default: {
      int pr = r, pg = g, pb = b;
      if (a != 255) {
        pr = mul23(r, a); pg = mul23(g, a); pb = mul23(b, a);
      }
      if (mode == MODE_rgbA) { o[0] = (uint8_t)pr; o[1] = (uint8_t)pg; o[2] = (uint8_t)pb; o[3] = (uint8_t)a; }
      else if (mode == MODE_bgrA) { o[0] = (uint8_t)pb; o[1] = (uint8_t)pg; o[2] = (uint8_t)pr; o[3] = (uint8_t)a; }
      else if (mode == MODE_Argb) { o[0] = (uint8_t)a; o[1] = (uint8_t)pr; o[2] = (uint8_t)pg; o[3] = (uint8_t)pb; }
      else { o[0] = (uint8_t)((pr & 0xf0) | (pg >> 4)); o[1] = (uint8_t)((pb & 0xf0) | (a >> 4)); }
    }
  }
}

/* simple (non-fancy) 4:2:0 upsampling to RGBA */
static void vp8d_to_rgba_point(const cats_vp8d *d, uint8_t *rgba)
{
  const cats_vp8d_frame *f = d->fr[0];
  unsigned r, i;
  for (r = 0; r < d->height; r++) {
    const uint8_t *y = f->plane[0] + (size_t)r * f->stride[0];
    const uint8_t *u = f->plane[1] + (size_t)(r >> 1) * f->stride[1], *v = f->plane[2] + (size_t)(r >> 1) * f->stride[2];
    for (i = 0; i < d->width; i++) cats_vp8d_yuv_px(y[i], u[i >> 1], v[i >> 1], rgba + ((size_t)r * d->width + i) * 4);
  }
}

typedef struct {
  int w, h, has_alpha, lossy;
  uint8_t *rgba;           /* straight RGBA (always allocated) */
  cats_vp8d *vp8;          /* kept for YUV output (lossy) */
  uint8_t *alpha;          /* decoded alpha plane for lossy+ALPH, or NULL */
} webp_image;

static void webp_image_free(webp_image *im) { free(im->rgba); free(im->alpha); cats_vp8d_free(im->vp8); memset(im, 0, sizeof *im); }

static VP8StatusCode webp_decode_image(const uint8_t *data, size_t size, int fancy, webp_image *im)
{
  webp_info wi;
  int st;
  memset(im, 0, sizeof *im);
  st = webp_parse(data, size, &wi);
  if (st != VP8_STATUS_OK) return (VP8StatusCode)st;
  if (wi.has_anim && !wi.format) return VP8_STATUS_UNSUPPORTED_FEATURE;
  if (wi.riff && wi.riff_size > size) {
    /* truncated RIFF: libwebp can't finish a non-incremental decode */
    return VP8_STATUS_NOT_ENOUGH_DATA;
  }
  if (wi.format == 2) {
    uint8_t *rgba = NULL;
    size_t rb = 0;
    cats_webp_info info;
    uint8_t *buf;
    size_t bn = wi.vp8_n;
    int rc;
    /* hand the bare VP8L payload to the RIFF-based decoder */
    buf = (uint8_t *)malloc(20 + bn + 1);
    if (!buf) return VP8_STATUS_OUT_OF_MEMORY;
    memcpy(buf, "RIFF", 4);
    { uint32_t v = (uint32_t)(12 + bn + (bn & 1) - 8 + 8); buf[4] = (uint8_t)v; buf[5] = (uint8_t)(v >> 8); buf[6] = (uint8_t)(v >> 16); buf[7] = (uint8_t)(v >> 24); }
    memcpy(buf + 8, "WEBPVP8L", 8);
    { uint32_t v = (uint32_t)bn; buf[16] = (uint8_t)v; buf[17] = (uint8_t)(v >> 8); buf[18] = (uint8_t)(v >> 16); buf[19] = (uint8_t)(v >> 24); }
    memcpy(buf + 20, wi.vp8, bn);
    if (bn & 1) buf[20 + bn] = 0;
    rc = cats_webp_decode(buf, 20 + bn + (bn & 1), &rgba, &rb, &info);
    free(buf);
    if (rc) { free(rgba); return rc == -2 ? VP8_STATUS_OUT_OF_MEMORY : rc == -3 ? VP8_STATUS_UNSUPPORTED_FEATURE : VP8_STATUS_BITSTREAM_ERROR; }
    im->w = (int)info.width; im->h = (int)info.height; im->rgba = rgba;
    im->has_alpha = wi.has_alpha;
    if (!im->has_alpha) for (size_t i = 0; i < (size_t)im->w * im->h; i++) rgba[4 * i + 3] = 255;
    return VP8_STATUS_OK;
  }
  if (wi.format == 1) {
    cats_vp8d *d = cats_vp8d_create();
    int rc;
    size_t px;
    if (!d) return VP8_STATUS_OUT_OF_MEMORY;
    rc = cats_vp8d_decode(d, wi.vp8, wi.vp8_n);
    if (rc || !d->key_frame) { cats_vp8d_free(d); return rc == -5 ? VP8_STATUS_OUT_OF_MEMORY : VP8_STATUS_BITSTREAM_ERROR; }
    im->w = (int)d->width; im->h = (int)d->height; im->lossy = 1;
    px = (size_t)im->w * im->h;
    im->rgba = (uint8_t *)malloc(px * 4);
    if (!im->rgba) { cats_vp8d_free(d); return VP8_STATUS_OUT_OF_MEMORY; }
    if (fancy) cats_vp8d_to_rgba(d, im->rgba); else vp8d_to_rgba_point(d, im->rgba);
    im->vp8 = d;
    if (wi.alph) {
      im->alpha = (uint8_t *)malloc(px);
      if (im->alpha && !cats_webp__alph(wi.alph, wi.alph_n, (unsigned)im->w, (unsigned)im->h, im->alpha)) {
        for (size_t i = 0; i < px; i++) im->rgba[4 * i + 3] = im->alpha[i];
        im->has_alpha = 1;
      } else { free(im->alpha); im->alpha = NULL; }
    }
    return VP8_STATUS_OK;
  }
  return VP8_STATUS_BITSTREAM_ERROR;
}

uint8_t *cats_webp_scale_rgba(const uint8_t *src, int sw, int sh, int dw, int dh)
{
  uint8_t *dst = (uint8_t *)malloc((size_t)dw * dh * 4);
  int x, y, c;
  if (!dst) return NULL;
  for (y = 0; y < dh; y++) {
    int y0 = (int)((int64_t)y * sh / dh), y1 = (int)(((int64_t)(y + 1) * sh + dh - 1) / dh);
    if (y1 <= y0) y1 = y0 + 1;
    if (y1 > sh) y1 = sh;
    for (x = 0; x < dw; x++) {
      int x0 = (int)((int64_t)x * sw / dw), x1 = (int)(((int64_t)(x + 1) * sw + dw - 1) / dw);
      int xx, yy, n;
      uint32_t sum[4] = {0, 0, 0, 0};
      if (x1 <= x0) x1 = x0 + 1;
      if (x1 > sw) x1 = sw;
      n = (x1 - x0) * (y1 - y0);
      for (yy = y0; yy < y1; yy++) for (xx = x0; xx < x1; xx++) for (c = 0; c < 4; c++) sum[c] += src[((size_t)yy * sw + xx) * 4 + c];
      for (c = 0; c < 4; c++) dst[((size_t)y * dw + x) * 4 + c] = (uint8_t)((sum[c] + (uint32_t)n / 2) / (uint32_t)n);
    }
  }
  return dst;
}

/* produce the requested output into config->output (allocating if needed) */
static VP8StatusCode webp_decode_to_buffer(const uint8_t *data, size_t size, const WebPDecoderOptions *opt, WebPDecBuffer *out)
{
  webp_image im;
  VP8StatusCode st;
  int fancy = !(opt && opt->no_fancy_upsampling);
  int w, h, x0 = 0, y0 = 0, cw, ch, y;
  uint8_t *rgba, *owned = NULL;
  int mode = out->colorspace;
  st = webp_decode_image(data, size, fancy, &im);
  if (st != VP8_STATUS_OK) return st;
  w = im.w; h = im.h;
  cw = w; ch = h;
  if (opt && opt->use_cropping) {
    if (opt->crop_left < 0 || opt->crop_top < 0 || opt->crop_width <= 0 || opt->crop_height <= 0 ||
        opt->crop_left + opt->crop_width > w || opt->crop_top + opt->crop_height > h) { webp_image_free(&im); return VP8_STATUS_INVALID_PARAM; }
    x0 = opt->crop_left; y0 = opt->crop_top;
    if (im.lossy) { x0 &= ~1; y0 &= ~1; } /* libwebp snaps only 4:2:0 sources to even coordinates */
    cw = opt->crop_width; ch = opt->crop_height;
    if (x0 + cw > w || y0 + ch > h) { webp_image_free(&im); return VP8_STATUS_INVALID_PARAM; }
  }
  rgba = im.rgba + ((size_t)y0 * w + x0) * 4;
  if (x0 || y0 || cw != w || ch != h) {
    owned = (uint8_t *)malloc((size_t)cw * ch * 4);
    if (!owned) { webp_image_free(&im); return VP8_STATUS_OUT_OF_MEMORY; }
    if (im.lossy && fancy && im.vp8) {
      /* libwebp upsamples chroma inside the crop window, mirroring at the window edges */
      cats_vp8d_to_rgba_win(im.vp8, owned, (unsigned)x0, (unsigned)y0, (unsigned)cw, (unsigned)ch);
      for (y = 0; y < ch; y++) {
        int x;
        for (x = 0; x < cw; x++) owned[((size_t)y * cw + x) * 4 + 3] = im.rgba[((size_t)(y0 + y) * w + x0 + x) * 4 + 3];
      }
    } else {
      for (y = 0; y < ch; y++) memcpy(owned + (size_t)y * cw * 4, rgba + (size_t)y * w * 4, (size_t)cw * 4);
    }
    rgba = owned;
  }
  if (opt && opt->use_scaling) {
    int sw = opt->scaled_width, sh = opt->scaled_height;
    if (sw <= 0 && sh <= 0) { free(owned); webp_image_free(&im); return VP8_STATUS_INVALID_PARAM; }
    if (sw <= 0) sw = (int)(((int64_t)cw * sh + ch / 2) / ch);
    if (sh <= 0) sh = (int)(((int64_t)ch * sw + cw / 2) / cw);
    if (sw <= 0) sw = 1;
    if (sh <= 0) sh = 1;
    if (sw != cw || sh != ch) {
      uint8_t *sc = cats_webp_scale_rgba(rgba, cw, ch, sw, sh);
      free(owned);
      if (!sc) { webp_image_free(&im); return VP8_STATUS_OUT_OF_MEMORY; }
      owned = sc; rgba = sc; cw = sw; ch = sh;
    }
  }
  if (out->width && out->height && (out->width != cw || out->height != ch) && out->is_external_memory) {
    free(owned); webp_image_free(&im); return VP8_STATUS_INVALID_PARAM;
  }
  if (!out->is_external_memory) { out->width = 0; out->height = 0; }
  st = webp_alloc_buffer(out, cw, ch);
  if (st != VP8_STATUS_OK) { free(owned); webp_image_free(&im); return st; }
  out->width = cw; out->height = ch;
  if (csp_is_rgb(mode)) {
    int bpp = csp_bpp(mode);
    WebPRGBABuffer *r = &out->u.RGBA;
    int flip = opt && opt->flip;
    for (y = 0; y < ch; y++) {
      int dy = flip ? ch - 1 - y : y, x;
      uint8_t *o = r->rgba + (ptrdiff_t)dy * r->stride;
      const uint8_t *s = rgba + (size_t)y * cw * 4;
      for (x = 0; x < cw; x++) store_px(mode, o + (size_t)x * bpp, s[4 * x], s[4 * x + 1], s[4 * x + 2], s[4 * x + 3], im.lossy);
    }
  } else {
    /* YUV(A) output */
    WebPYUVABuffer *yb = &out->u.YUVA;
    int flip = opt && opt->flip, cw2 = (cw + 1) / 2, ch2 = (ch + 1) / 2;
    if (!im.lossy || !im.vp8 || x0 || y0 || cw != im.w || ch != im.h) {
      /* convert from RGB with the BT.601 studio-swing matrix */
      for (y = 0; y < ch; y++) {
        int dy = flip ? ch - 1 - y : y, x;
        for (x = 0; x < cw; x++) {
          const uint8_t *s = rgba + ((size_t)y * cw + x) * 4;
          int yy = ((16839 * s[0] + 33059 * s[1] + 6420 * s[2] + (16 << 16) + (1 << 15)) >> 16);
          yb->y[(size_t)dy * yb->y_stride + x] = (uint8_t)(yy < 0 ? 0 : yy > 255 ? 255 : yy);
          if (yb->a) yb->a[(size_t)dy * yb->a_stride + x] = s[3];
        }
      }
      /* libwebp: even rows store, odd rows average with the stored value */
      for (y = 0; y < ch; y++) {
        int dy = flip ? ch2 - 1 - (y >> 1) : (y >> 1), x;
        for (x = 0; x < cw2; x++) {
          int r, g, b, u, v;
          const uint8_t *s0 = rgba + ((size_t)y * cw + 2 * x) * 4, *s1 = (2 * x + 1 < cw) ? s0 + 4 : s0;
          r = 2 * (s0[0] + s1[0]); g = 2 * (s0[1] + s1[1]); b = 2 * (s0[2] + s1[2]);
          u = (-9719 * r - 19081 * g + 28800 * b + (128 << 18) + (1 << 17)) >> 18;
          v = (28800 * r - 24116 * g - 4684 * b + (128 << 18) + (1 << 17)) >> 18;
          u = u < 0 ? 0 : u > 255 ? 255 : u;
          v = v < 0 ? 0 : v > 255 ? 255 : v;
          if (!(y & 1)) { yb->u[(size_t)dy * yb->u_stride + x] = (uint8_t)u; yb->v[(size_t)dy * yb->v_stride + x] = (uint8_t)v; }
          else {
            uint8_t *pu = yb->u + (size_t)dy * yb->u_stride + x, *pv = yb->v + (size_t)dy * yb->v_stride + x;
            *pu = (uint8_t)((*pu + u + 1) >> 1); *pv = (uint8_t)((*pv + v + 1) >> 1);
          }
        }
      }
    } else {
      const cats_vp8d_frame *f = im.vp8->fr[0];
      for (y = 0; y < ch; y++) { int dy = flip ? ch - 1 - y : y; memcpy(yb->y + (size_t)dy * yb->y_stride, f->plane[0] + (size_t)y * f->stride[0], (size_t)cw); if (yb->a) { if (im.alpha) memcpy(yb->a + (size_t)dy * yb->a_stride, im.alpha + (size_t)y * cw, (size_t)cw); else memset(yb->a + (size_t)dy * yb->a_stride, 255, (size_t)cw); } }
      for (y = 0; y < ch2; y++) {
        int dy = flip ? ch2 - 1 - y : y;
        memcpy(yb->u + (size_t)dy * yb->u_stride, f->plane[1] + (size_t)y * f->stride[1], (size_t)cw2);
        memcpy(yb->v + (size_t)dy * yb->v_stride, f->plane[2] + (size_t)y * f->stride[2], (size_t)cw2);
      }
    }
  }
  free(owned);
  webp_image_free(&im);
  return VP8_STATUS_OK;
}

VP8StatusCode WebPDecode(const uint8_t *data, size_t size, WebPDecoderConfig *config)
{
  if (!config) return VP8_STATUS_INVALID_PARAM;
  if (!WebPValidateDecoderConfig(config)) return VP8_STATUS_INVALID_PARAM;
  return webp_decode_to_buffer(data, size, &config->options, &config->output);
}

int WebPValidateDecoderConfig(const WebPDecoderConfig *c)
{
  const WebPDecoderOptions *o;
  if (!c) return 0;
  o = &c->options;
  if (c->output.colorspace < 0 || c->output.colorspace >= MODE_LAST) return 0;
  if (o->bypass_filtering < 0 || o->bypass_filtering > 1 || o->no_fancy_upsampling < 0 || o->no_fancy_upsampling > 1 ||
      o->use_cropping < 0 || o->use_cropping > 1 || o->use_scaling < 0 || o->use_scaling > 1 || o->use_threads < 0 || o->dithering_strength < 0 ||
      o->dithering_strength > 100 || o->flip < 0 || o->flip > 1 || o->alpha_dithering_strength < 0 || o->alpha_dithering_strength > 100)
    return 0;
  if (o->use_cropping && (o->crop_left < 0 || o->crop_top < 0 || o->crop_width <= 0 || o->crop_height <= 0)) return 0;
  return 1;
}

/* ---------------- simple API ---------------- */
static uint8_t *decode_simple(const uint8_t *data, size_t size, int *w, int *h, int mode)
{
  WebPDecBuffer buf;
  VP8StatusCode st;
  WebPDecoderOptions opt;
  memset(&opt, 0, sizeof opt);
  if (!WebPInitDecBufferInternal(&buf, WEBP_DECODER_ABI_VERSION)) return NULL;
  buf.colorspace = (WEBP_CSP_MODE)mode;
  st = webp_decode_to_buffer(data, size, &opt, &buf);
  if (st != VP8_STATUS_OK) { WebPFreeDecBuffer(&buf); return NULL; }
  if (w) *w = buf.width;
  if (h) *h = buf.height;
  { uint8_t *p = buf.u.RGBA.rgba; buf.private_memory = NULL; return p; }
}

uint8_t *WebPDecodeRGBA(const uint8_t *d, size_t n, int *w, int *h) { return decode_simple(d, n, w, h, MODE_RGBA); }
uint8_t *WebPDecodeARGB(const uint8_t *d, size_t n, int *w, int *h) { return decode_simple(d, n, w, h, MODE_ARGB); }
uint8_t *WebPDecodeBGRA(const uint8_t *d, size_t n, int *w, int *h) { return decode_simple(d, n, w, h, MODE_BGRA); }
uint8_t *WebPDecodeRGB(const uint8_t *d, size_t n, int *w, int *h) { return decode_simple(d, n, w, h, MODE_RGB); }
uint8_t *WebPDecodeBGR(const uint8_t *d, size_t n, int *w, int *h) { return decode_simple(d, n, w, h, MODE_BGR); }

uint8_t *WebPDecodeYUV(const uint8_t *data, size_t size, int *width, int *height, uint8_t **u, uint8_t **v, int *stride, int *uv_stride)
{
  WebPDecBuffer buf;
  WebPDecoderOptions opt;
  memset(&opt, 0, sizeof opt);
  WebPInitDecBufferInternal(&buf, WEBP_DECODER_ABI_VERSION);
  buf.colorspace = MODE_YUV;
  if (webp_decode_to_buffer(data, size, &opt, &buf) != VP8_STATUS_OK) { WebPFreeDecBuffer(&buf); return NULL; }
  if (width) *width = buf.width;
  if (height) *height = buf.height;
  if (u) *u = buf.u.YUVA.u;
  if (v) *v = buf.u.YUVA.v;
  if (stride) *stride = buf.u.YUVA.y_stride;
  if (uv_stride) *uv_stride = buf.u.YUVA.u_stride;
  { uint8_t *p = buf.u.YUVA.y; buf.private_memory = NULL; return p; }
}

static uint8_t *decode_into(const uint8_t *data, size_t size, uint8_t *out, size_t out_size, int stride, int mode)
{
  WebPDecBuffer buf;
  WebPDecoderOptions opt;
  webp_info wi;
  memset(&opt, 0, sizeof opt);
  if (!out || webp_parse(data, size, &wi) != VP8_STATUS_OK) return NULL;
  WebPInitDecBufferInternal(&buf, WEBP_DECODER_ABI_VERSION);
  buf.colorspace = (WEBP_CSP_MODE)mode;
  buf.is_external_memory = 1;
  buf.width = wi.width; buf.height = wi.height;
  buf.u.RGBA.rgba = out; buf.u.RGBA.stride = stride; buf.u.RGBA.size = out_size;
  if (webp_decode_to_buffer(data, size, &opt, &buf) != VP8_STATUS_OK) return NULL;
  return out;
}
uint8_t *WebPDecodeRGBAInto(const uint8_t *d, size_t n, uint8_t *o, size_t os, int st) { return decode_into(d, n, o, os, st, MODE_RGBA); }
uint8_t *WebPDecodeARGBInto(const uint8_t *d, size_t n, uint8_t *o, size_t os, int st) { return decode_into(d, n, o, os, st, MODE_ARGB); }
uint8_t *WebPDecodeBGRAInto(const uint8_t *d, size_t n, uint8_t *o, size_t os, int st) { return decode_into(d, n, o, os, st, MODE_BGRA); }
uint8_t *WebPDecodeRGBInto(const uint8_t *d, size_t n, uint8_t *o, size_t os, int st) { return decode_into(d, n, o, os, st, MODE_RGB); }
uint8_t *WebPDecodeBGRInto(const uint8_t *d, size_t n, uint8_t *o, size_t os, int st) { return decode_into(d, n, o, os, st, MODE_BGR); }

uint8_t *WebPDecodeYUVInto(const uint8_t *data, size_t size, uint8_t *luma, size_t luma_size, int luma_stride,
                           uint8_t *u, size_t u_size, int u_stride, uint8_t *v, size_t v_size, int v_stride)
{
  WebPDecBuffer buf;
  WebPDecoderOptions opt;
  webp_info wi;
  memset(&opt, 0, sizeof opt);
  if (!luma || !u || !v || webp_parse(data, size, &wi) != VP8_STATUS_OK) return NULL;
  WebPInitDecBufferInternal(&buf, WEBP_DECODER_ABI_VERSION);
  buf.colorspace = MODE_YUV;
  buf.is_external_memory = 1;
  buf.width = wi.width; buf.height = wi.height;
  buf.u.YUVA.y = luma; buf.u.YUVA.y_size = luma_size; buf.u.YUVA.y_stride = luma_stride;
  buf.u.YUVA.u = u; buf.u.YUVA.u_size = u_size; buf.u.YUVA.u_stride = u_stride;
  buf.u.YUVA.v = v; buf.u.YUVA.v_size = v_size; buf.u.YUVA.v_stride = v_stride;
  if (webp_decode_to_buffer(data, size, &opt, &buf) != VP8_STATUS_OK) return NULL;
  return luma;
}

/* ---------------- incremental decoding (buffers until complete) ---------------- */
struct WebPIDecoder {
  uint8_t *data;
  size_t size, cap;
  WebPDecBuffer *external;   /* caller supplied output, or &own */
  WebPDecBuffer own;
  int has_external;
  WebPDecoderOptions *opt;
  int done, last_y, w, h;
};

WebPIDecoder *WebPINewDecoder(WebPDecBuffer *output_buffer)
{
  WebPIDecoder *idec = (WebPIDecoder *)calloc(1, sizeof *idec);
  if (!idec) return NULL;
  WebPInitDecBufferInternal(&idec->own, WEBP_DECODER_ABI_VERSION);
  idec->external = output_buffer ? output_buffer : &idec->own;
  idec->has_external = output_buffer != NULL;
  return idec;
}

WebPIDecoder *WebPIDecode(const uint8_t *data, size_t data_size, WebPDecoderConfig *config)
{
  WebPIDecoder *idec;
  if (config && !WebPValidateDecoderConfig(config)) return NULL;
  idec = WebPINewDecoder(config ? &config->output : NULL);
  if (!idec) return NULL;
  if (config) idec->opt = &config->options;
  if (data && data_size) WebPIUpdate(idec, data, data_size);
  return idec;
}

WebPIDecoder *WebPINewRGB(WEBP_CSP_MODE csp, uint8_t *output_buffer, size_t output_buffer_size, int output_stride)
{
  WebPIDecoder *idec;
  if (csp >= MODE_YUV) return NULL;
  if (!output_buffer && (output_buffer_size || output_stride)) return NULL;
  idec = WebPINewDecoder(NULL);
  if (!idec) return NULL;
  idec->own.colorspace = csp;
  if (output_buffer) {
    idec->own.is_external_memory = 1;
    idec->own.u.RGBA.rgba = output_buffer;
    idec->own.u.RGBA.stride = output_stride;
    idec->own.u.RGBA.size = output_buffer_size;
  }
  return idec;
}

WebPIDecoder *WebPINewYUVA(uint8_t *luma, size_t luma_size, int luma_stride, uint8_t *u, size_t u_size, int u_stride,
                           uint8_t *v, size_t v_size, int v_stride, uint8_t *a, size_t a_size, int a_stride)
{
  WebPIDecoder *idec = WebPINewDecoder(NULL);
  if (!idec) return NULL;
  idec->own.colorspace = a ? MODE_YUVA : MODE_YUV;
  if (luma) {
    idec->own.is_external_memory = 1;
    idec->own.u.YUVA.y = luma; idec->own.u.YUVA.y_size = luma_size; idec->own.u.YUVA.y_stride = luma_stride;
    idec->own.u.YUVA.u = u; idec->own.u.YUVA.u_size = u_size; idec->own.u.YUVA.u_stride = u_stride;
    idec->own.u.YUVA.v = v; idec->own.u.YUVA.v_size = v_size; idec->own.u.YUVA.v_stride = v_stride;
    idec->own.u.YUVA.a = a; idec->own.u.YUVA.a_size = a_size; idec->own.u.YUVA.a_stride = a_stride;
  }
  return idec;
}

WebPIDecoder *WebPINewYUV(uint8_t *luma, size_t luma_size, int luma_stride, uint8_t *u, size_t u_size, int u_stride,
                          uint8_t *v, size_t v_size, int v_stride)
{
  return WebPINewYUVA(luma, luma_size, luma_stride, u, u_size, u_stride, v, v_size, v_stride, NULL, 0, 0);
}

void WebPIDelete(WebPIDecoder *idec)
{
  if (!idec) return;
  if (!idec->has_external) WebPFreeDecBuffer(&idec->own);
  free(idec->data);
  free(idec);
}

static VP8StatusCode idec_try(WebPIDecoder *idec)
{
  webp_info wi;
  VP8StatusCode st;
  if (idec->done) return VP8_STATUS_OK;
  st = (VP8StatusCode)webp_parse(idec->data, idec->size, &wi);
  if (st != VP8_STATUS_OK) return st == VP8_STATUS_NOT_ENOUGH_DATA || st == VP8_STATUS_INVALID_PARAM ? VP8_STATUS_SUSPENDED : st;
  if (wi.has_anim && !wi.format) return VP8_STATUS_UNSUPPORTED_FEATURE;
  idec->w = wi.width; idec->h = wi.height;
  if (wi.riff && idec->size < wi.riff_size) return VP8_STATUS_SUSPENDED;
  if (!wi.riff && wi.format == 1 && idec->size < wi.vp8_n) return VP8_STATUS_SUSPENDED;
  {
    WebPDecBuffer *out = idec->external;
    if (!idec->has_external) { out = &idec->own; }
    st = webp_decode_to_buffer(idec->data, idec->size, idec->opt, out);
    if (st == VP8_STATUS_OK) { idec->done = 1; idec->last_y = out->height; }
    else if (st == VP8_STATUS_NOT_ENOUGH_DATA || st == VP8_STATUS_BITSTREAM_ERROR) {
      if (wi.riff && idec->size >= wi.riff_size) return st;
      return VP8_STATUS_SUSPENDED;
    }
  }
  return st;
}

VP8StatusCode WebPIAppend(WebPIDecoder *idec, const uint8_t *data, size_t data_size)
{
  if (!idec || !data) return VP8_STATUS_INVALID_PARAM;
  if (idec->done) return VP8_STATUS_OK;
  if (idec->size + data_size > idec->cap) {
    size_t nc = (idec->size + data_size) * 2 + 64;
    uint8_t *p = (uint8_t *)realloc(idec->data, nc);
    if (!p) return VP8_STATUS_OUT_OF_MEMORY;
    idec->data = p; idec->cap = nc;
  }
  memcpy(idec->data + idec->size, data, data_size);
  idec->size += data_size;
  return idec_try(idec);
}

VP8StatusCode WebPIUpdate(WebPIDecoder *idec, const uint8_t *data, size_t data_size)
{
  if (!idec || !data) return VP8_STATUS_INVALID_PARAM;
  if (idec->done) return VP8_STATUS_OK;
  if (data_size > idec->cap) {
    uint8_t *p = (uint8_t *)realloc(idec->data, data_size + 64);
    if (!p) return VP8_STATUS_OUT_OF_MEMORY;
    idec->data = p; idec->cap = data_size + 64;
  }
  memcpy(idec->data, data, data_size);
  idec->size = data_size;
  return idec_try(idec);
}

static const WebPDecBuffer *idec_buffer(const WebPIDecoder *idec, int *last_y, int *w, int *h)
{
  if (!idec || !idec->done) return NULL;
  { const WebPDecBuffer *b = idec->has_external ? idec->external : &idec->own;
    if (last_y) *last_y = idec->last_y;
    if (w) *w = b->width;
    if (h) *h = b->height;
    return b; }
}

uint8_t *WebPIDecGetRGB(const WebPIDecoder *idec, int *last_y, int *width, int *height, int *stride)
{
  const WebPDecBuffer *b = idec_buffer(idec, last_y, width, height);
  if (!b || b->colorspace >= MODE_YUV) return NULL;
  if (stride) *stride = b->u.RGBA.stride;
  return b->u.RGBA.rgba;
}

uint8_t *WebPIDecGetYUVA(const WebPIDecoder *idec, int *last_y, uint8_t **u, uint8_t **v, uint8_t **a, int *width, int *height, int *stride, int *uv_stride, int *a_stride)
{
  const WebPDecBuffer *b = idec_buffer(idec, last_y, width, height);
  if (!b || b->colorspace < MODE_YUV) return NULL;
  if (u) *u = b->u.YUVA.u;
  if (v) *v = b->u.YUVA.v;
  if (a) *a = b->u.YUVA.a;
  if (stride) *stride = b->u.YUVA.y_stride;
  if (uv_stride) *uv_stride = b->u.YUVA.u_stride;
  if (a_stride) *a_stride = b->u.YUVA.a_stride;
  return b->u.YUVA.y;
}

const WebPDecBuffer *WebPIDecodedArea(const WebPIDecoder *idec, int *left, int *top, int *width, int *height)
{
  const WebPDecBuffer *b = idec_buffer(idec, NULL, width, height);
  if (left) *left = 0;
  if (top) *top = 0;
  if (!b) { if (width) *width = 0; if (height) *height = 0; return NULL; }
  return b;
}
