/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libswscale-compatible subset: scale + packed pixel-format conversion.
 * Path: source -> RGBA8 -> scaled RGBA8 -> destination format.
 *
 * Basic usage:
 *	cc -c libs/swscale.c -Ilibs/include         // or: make -C libs
 *	cc app.c libs/libswscale.a libs/libavutil.a -Ilibs/include -lm
 */
#include <stdlib.h>
#include <string.h>
#include "libswscale/swscale.h"

struct SwsContext {
  int sw, sh, dw, dh;
  enum AVPixelFormat sf, df;
  int flags;
};

int sws_isSupportedInput(enum AVPixelFormat f)
{
  return av_pix_fmt_bytes_per_pixel(f) != 0;
}
int sws_isSupportedOutput(enum AVPixelFormat f)
{
  return av_pix_fmt_bytes_per_pixel(f) != 0;
}

static void to_rgba(uint8_t *d, const uint8_t *r, enum AVPixelFormat f)
{
  switch (f) {
  case AV_PIX_FMT_RGBA:
    memcpy(d, r, 4);
    break;
  case AV_PIX_FMT_BGRA:
    d[0] = r[2];
    d[1] = r[1];
    d[2] = r[0];
    d[3] = r[3];
    break;
  case AV_PIX_FMT_RGB24:
    d[0] = r[0];
    d[1] = r[1];
    d[2] = r[2];
    d[3] = 255;
    break;
  case AV_PIX_FMT_BGR24:
    d[0] = r[2];
    d[1] = r[1];
    d[2] = r[0];
    d[3] = 255;
    break;
  default:
    d[0] = d[1] = d[2] = r[0];
    d[3] = 255;
    break;
  }
}
static void from_rgba(uint8_t *d, const uint8_t *r, enum AVPixelFormat f)
{
  switch (f) {
  case AV_PIX_FMT_RGBA:
    memcpy(d, r, 4);
    break;
  case AV_PIX_FMT_BGRA:
    d[0] = r[2];
    d[1] = r[1];
    d[2] = r[0];
    d[3] = r[3];
    break;
  case AV_PIX_FMT_RGB24:
    d[0] = r[0];
    d[1] = r[1];
    d[2] = r[2];
    break;
  case AV_PIX_FMT_BGR24:
    d[0] = r[2];
    d[1] = r[1];
    d[2] = r[0];
    break;
  default:
    /* Rec.601 luma, integer */
    d[0] = (uint8_t)((r[0] * 77 + r[1] * 150 + r[2] * 29 + 128) >> 8);
    break;
  }
}

/* nearest neighbour */
static void scale_point(uint8_t *d, int dw, int dh, const uint8_t *s, int sw, int sh)
{
  int x, y;
  for (y = 0; y < dh; y++) {
    const uint8_t *row = s + (size_t)((int64_t)y * sh / dh) * sw * 4;
    for (x = 0; x < dw; x++) {
      memcpy(d + ((size_t)y * dw + x) * 4, row + (size_t)((int64_t)x * sw / dw) * 4, 4);
    }
  }
}
/* box average over the source footprint of each output pixel (exact for integer ratios) */
static void scale_area(uint8_t *d, int dw, int dh, const uint8_t *s, int sw, int sh)
{
  int x, y, c;
  for (y = 0; y < dh; y++) {
    int y0 = (int)((int64_t)y * sh / dh), y1 = (int)(((int64_t)(y + 1) * sh + dh - 1) / dh);
    if (y1 <= y0) {
      y1 = y0 + 1;
    }
    if (y1 > sh) {
      y1 = sh;
    }
    for (x = 0; x < dw; x++) {
      int x0 = (int)((int64_t)x * sw / dw), x1 = (int)(((int64_t)(x + 1) * sw + dw - 1) / dw), xx, yy;
      uint64_t acc[4] = {0, 0, 0, 0}, n;
      if (x1 <= x0) {
        x1 = x0 + 1;
      }
      if (x1 > sw) {
        x1 = sw;
      }
      for (yy = y0; yy < y1; yy++) {
        for (xx = x0; xx < x1; xx++) {
          const uint8_t *p = s + ((size_t)yy * sw + xx) * 4;
          for (c = 0; c < 4; c++) {
            acc[c] += p[c];
          }
        }
      }
      n = (uint64_t)(y1 - y0) * (uint64_t)(x1 - x0);
      for (c = 0; c < 4; c++) {
        d[((size_t)y * dw + x) * 4 + c] = (uint8_t)((acc[c] + n / 2) / n);
      }
    }
  }
}
/* bilinear with pixel-centre alignment, 8-bit fixed-point weights */
static void scale_bilinear(uint8_t *d, int dw, int dh, const uint8_t *s, int sw, int sh)
{
  int x, y, c;
  for (y = 0; y < dh; y++) {
    double fy = ((double)y + 0.5) * sh / dh - 0.5;
    int y0, y1, wy;
    if (fy < 0) {
      fy = 0;
    }
    y0 = (int)fy;
    y1 = y0 + 1 < sh ? y0 + 1 : y0;
    wy = (int)((fy - y0) * 256.0);
    for (x = 0; x < dw; x++) {
      double fx = ((double)x + 0.5) * sw / dw - 0.5;
      int x0, x1, wx;
      if (fx < 0) {
        fx = 0;
      }
      x0 = (int)fx;
      x1 = x0 + 1 < sw ? x0 + 1 : x0;
      wx = (int)((fx - x0) * 256.0);
      for (c = 0; c < 4; c++) {
        int a = s[((size_t)y0 * sw + x0) * 4 + c], b = s[((size_t)y0 * sw + x1) * 4 + c];
        int e = s[((size_t)y1 * sw + x0) * 4 + c], f = s[((size_t)y1 * sw + x1) * 4 + c];
        int top = a * (256 - wx) + b * wx, bot = e * (256 - wx) + f * wx;
        d[((size_t)y * dw + x) * 4 + c] = (uint8_t)((top * (256 - wy) + bot * wy + 32768) >> 16);
      }
    }
  }
}

struct SwsContext *sws_getContext(int sw, int sh, enum AVPixelFormat sf, int dw, int dh, enum AVPixelFormat df,
                                  int flags, SwsFilter *a, SwsFilter *b, const double *param)
{
  struct SwsContext *c;
  (void)a;
  (void)b;
  (void)param;
  if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || !sws_isSupportedInput(sf) || !sws_isSupportedOutput(df)) {
    return NULL;
  }
  c = (struct SwsContext *)calloc(1, sizeof *c);
  if (!c) {
    return NULL;
  }
  c->sw = sw;
  c->sh = sh;
  c->dw = dw;
  c->dh = dh;
  c->sf = sf;
  c->df = df;
  c->flags = flags;
  return c;
}
void sws_freeContext(struct SwsContext *c)
{
  free(c);
}
struct SwsContext *sws_getCachedContext(struct SwsContext *c, int sw, int sh, enum AVPixelFormat sf, int dw, int dh,
                                        enum AVPixelFormat df, int flags, SwsFilter *a, SwsFilter *b, const double *param)
{
  if (c && c->sw == sw && c->sh == sh && c->sf == sf && c->dw == dw && c->dh == dh && c->df == df && c->flags == flags) {
    return c;
  }
  sws_freeContext(c);
  return sws_getContext(sw, sh, sf, dw, dh, df, flags, a, b, param);
}
int sws_scale(struct SwsContext *c, const uint8_t *const src[], const int sstride[], int y0, int h,
              uint8_t *const dst[], const int dstride[])
{
  int sbpp, dbpp, x, y;
  uint8_t *rgba, *scaled;
  if (!c || !src || !dst || !src[0] || !dst[0] || y0 != 0 || h != c->sh) {
    return AVERROR(EINVAL);
  }
  sbpp = av_pix_fmt_bytes_per_pixel(c->sf);
  dbpp = av_pix_fmt_bytes_per_pixel(c->df);
  rgba = (uint8_t *)malloc((size_t)c->sw * c->sh * 4 + 4);
  scaled = c->sw == c->dw && c->sh == c->dh ? rgba : (uint8_t *)malloc((size_t)c->dw * c->dh * 4 + 4);
  if (!rgba || !scaled) {
    free(rgba);
    if (scaled != rgba) {
      free(scaled);
    }
    return AVERROR(ENOMEM);
  }
  for (y = 0; y < c->sh; y++) {
    for (x = 0; x < c->sw; x++) {
      to_rgba(rgba + ((size_t)y * c->sw + x) * 4, src[0] + (size_t)y * sstride[0] + (size_t)x * sbpp, c->sf);
    }
  }
  if (scaled != rgba) {
    if (c->flags & SWS_POINT) {
      scale_point(scaled, c->dw, c->dh, rgba, c->sw, c->sh);
    } else if ((c->flags & SWS_AREA) && c->dw <= c->sw && c->dh <= c->sh) {
      scale_area(scaled, c->dw, c->dh, rgba, c->sw, c->sh);
    } else {
      scale_bilinear(scaled, c->dw, c->dh, rgba, c->sw, c->sh);
    }
  }
  for (y = 0; y < c->dh; y++) {
    for (x = 0; x < c->dw; x++) {
      from_rgba(dst[0] + (size_t)y * dstride[0] + (size_t)x * dbpp, scaled + ((size_t)y * c->dw + x) * 4, c->df);
    }
  }
  if (scaled != rgba) {
    free(scaled);
  }
  free(rgba);
  return c->dh;
}
unsigned swscale_version(void)
{
  return 8u << 16;
}
