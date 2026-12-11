/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libsharpyuv.so.0 compatible RGB -> YUV 4:2:0 conversion (box-filtered chroma).
 */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include "sharpyuv/sharpyuv.h"
#include "sharpyuv/sharpyuv_csp.h"

int SharpYuvGetVersion(void) { return SHARPYUV_VERSION; }
void SharpYuvInit(void *cpu_info) { (void)cpu_info; }

static int to_fixed16(float f) { return (int)floor(f * (1 << 16) + 0.5f); }

void SharpYuvComputeConversionMatrix(const SharpYuvColorSpace *cs, SharpYuvConversionMatrix *m)
{
  const float kr = cs->kr, kb = cs->kb, kg = 1.0f - kr - kb;
  const float cb = 0.5f / (1.0f - kb), cr = 0.5f / (1.0f - kr);
  const int shift = cs->bit_depth - 8;
  const float denom = (float)((1 << cs->bit_depth) - 1);
  float sy = 1.0f, ay = 0.0f, su = cb, sv = cr, auv = (float)(128 << shift);
  if (cs->range == kSharpYuvRangeLimited) {
    sy *= (219 << shift) / denom;
    su *= (224 << shift) / denom;
    sv *= (224 << shift) / denom;
    ay = (float)(16 << shift);
  }
  m->rgb_to_y[0] = to_fixed16(kr * sy); m->rgb_to_y[1] = to_fixed16(kg * sy); m->rgb_to_y[2] = to_fixed16(kb * sy); m->rgb_to_y[3] = to_fixed16(ay);
  m->rgb_to_u[0] = to_fixed16(-kr * su); m->rgb_to_u[1] = to_fixed16(-kg * su); m->rgb_to_u[2] = to_fixed16((1 - kb) * su); m->rgb_to_u[3] = to_fixed16(auv);
  m->rgb_to_v[0] = to_fixed16((1 - kr) * sv); m->rgb_to_v[1] = to_fixed16(-kg * sv); m->rgb_to_v[2] = to_fixed16(-kb * sv); m->rgb_to_v[3] = to_fixed16(auv);
}

/* WebP's own matrix is not a pure function of kr/kb: keep its published values. */
static const SharpYuvConversionMatrix k_webp = {{16839, 33059, 6420, 16 << 16}, {-9719, -19081, 28800, 128 << 16}, {28800, -24116, -4684, 128 << 16}};
static SharpYuvConversionMatrix k_tab[4];
static int k_tab_init;

const SharpYuvConversionMatrix *SharpYuvGetConversionMatrix(SharpYuvMatrixType t)
{
  if (!k_tab_init) {
    SharpYuvColorSpace c601 = {0.2990f, 0.1140f, 8, kSharpYuvRangeLimited}, c709 = {0.2126f, 0.0722f, 8, kSharpYuvRangeLimited};
    SharpYuvComputeConversionMatrix(&c601, &k_tab[0]);
    c601.range = kSharpYuvRangeFull; SharpYuvComputeConversionMatrix(&c601, &k_tab[1]);
    SharpYuvComputeConversionMatrix(&c709, &k_tab[2]);
    c709.range = kSharpYuvRangeFull; SharpYuvComputeConversionMatrix(&c709, &k_tab[3]);
    k_tab_init = 1;
  }
  switch (t) {
    case kSharpYuvMatrixWebp: return &k_webp;
    case kSharpYuvMatrixRec601Limited: return &k_tab[0];
    case kSharpYuvMatrixRec601Full: return &k_tab[1];
    case kSharpYuvMatrixRec709Limited: return &k_tab[2];
    case kSharpYuvMatrixRec709Full: return &k_tab[3];
    default: return NULL;
  }
}

static int sample(const void *p, ptrdiff_t byte_off, int depth)
{
  if (depth == 8) return ((const uint8_t *)p)[byte_off];
  return ((const uint16_t *)((const uint8_t *)p + byte_off))[0];
}

int SharpYuvConvert(const void *r, const void *g, const void *b, int rgb_step, int rgb_stride, int rgb_bit_depth,
                    void *yp, int y_stride, void *up, int u_stride, void *vp, int v_stride, int yuv_bit_depth,
                    int width, int height, const SharpYuvConversionMatrix *m)
{
  int x, y, maxv;
  size_t ysz = yuv_bit_depth == 8 ? 1 : 2;
  size_t rsz = rgb_bit_depth == 8 ? 1 : 2;
  if (!r || !g || !b || !yp || !up || !vp || !m || width <= 0 || height <= 0) return 0;
  if ((rgb_bit_depth != 8 && rgb_bit_depth != 10 && rgb_bit_depth != 12 && rgb_bit_depth != 16) || (yuv_bit_depth != 8 && yuv_bit_depth != 10 && yuv_bit_depth != 12)) return 0;
  if (rgb_stride < 0 || y_stride < 0) { /* negative strides are not supported by the reference either */ }
  maxv = (1 << yuv_bit_depth) - 1;
  (void)rsz;
  /* RGB is scaled to the YUV bit depth first */
  for (y = 0; y < height; y++) {
    for (x = 0; x < width; x++) {
      int rr = sample(r, (ptrdiff_t)y * rgb_stride + (ptrdiff_t)x * rgb_step, rgb_bit_depth);
      int gg = sample(g, (ptrdiff_t)y * rgb_stride + (ptrdiff_t)x * rgb_step, rgb_bit_depth);
      int bb = sample(b, (ptrdiff_t)y * rgb_stride + (ptrdiff_t)x * rgb_step, rgb_bit_depth);
      int64_t v;
      if (rgb_bit_depth != yuv_bit_depth) {
        if (rgb_bit_depth > yuv_bit_depth) { int s = rgb_bit_depth - yuv_bit_depth; rr >>= s; gg >>= s; bb >>= s; }
        else { int s = yuv_bit_depth - rgb_bit_depth; rr <<= s; gg <<= s; bb <<= s; }
      }
      v = ((int64_t)m->rgb_to_y[0] * rr + (int64_t)m->rgb_to_y[1] * gg + (int64_t)m->rgb_to_y[2] * bb + m->rgb_to_y[3] + (1 << 15)) >> 16;
      v = v < 0 ? 0 : v > maxv ? maxv : v;
      if (ysz == 1) ((uint8_t *)yp)[(size_t)y * y_stride + x] = (uint8_t)v; else ((uint16_t *)((uint8_t *)yp + (size_t)y * y_stride))[x] = (uint16_t)v;
    }
  }
  for (y = 0; y < (height + 1) / 2; y++) {
    for (x = 0; x < (width + 1) / 2; x++) {
      int k;
      int64_t rs = 0, gs = 0, bs = 0, u, v;
      for (k = 0; k < 4; k++) {
        int xx = 2 * x + (k & 1), yy = 2 * y + (k >> 1);
        int rr, gg, bb;
        if (xx >= width) xx = width - 1;
        if (yy >= height) yy = height - 1;
        rr = sample(r, (ptrdiff_t)yy * rgb_stride + (ptrdiff_t)xx * rgb_step, rgb_bit_depth);
        gg = sample(g, (ptrdiff_t)yy * rgb_stride + (ptrdiff_t)xx * rgb_step, rgb_bit_depth);
        bb = sample(b, (ptrdiff_t)yy * rgb_stride + (ptrdiff_t)xx * rgb_step, rgb_bit_depth);
        if (rgb_bit_depth > yuv_bit_depth) { int s = rgb_bit_depth - yuv_bit_depth; rr >>= s; gg >>= s; bb >>= s; }
        else if (rgb_bit_depth < yuv_bit_depth) { int s = yuv_bit_depth - rgb_bit_depth; rr <<= s; gg <<= s; bb <<= s; }
        rs += rr; gs += gg; bs += bb;
      }
      u = (m->rgb_to_u[0] * rs + (int64_t)m->rgb_to_u[1] * gs + (int64_t)m->rgb_to_u[2] * bs + 4 * (int64_t)m->rgb_to_u[3] + (1 << 17)) >> 18;
      v = (m->rgb_to_v[0] * rs + (int64_t)m->rgb_to_v[1] * gs + (int64_t)m->rgb_to_v[2] * bs + 4 * (int64_t)m->rgb_to_v[3] + (1 << 17)) >> 18;
      u = u < 0 ? 0 : u > maxv ? maxv : u;
      v = v < 0 ? 0 : v > maxv ? maxv : v;
      if (ysz == 1) { ((uint8_t *)up)[(size_t)y * u_stride + x] = (uint8_t)u; ((uint8_t *)vp)[(size_t)y * v_stride + x] = (uint8_t)v; }
      else { ((uint16_t *)((uint8_t *)up + (size_t)y * u_stride))[x] = (uint16_t)u; ((uint16_t *)((uint8_t *)vp + (size_t)y * v_stride))[x] = (uint16_t)v; }
    }
  }
  return 1;
}

int SharpYuvOptionsInitInternal(const SharpYuvConversionMatrix *m, SharpYuvOptions *o, int version)
{
  if (!m || !o || (version >> 24) != (SHARPYUV_VERSION >> 24)) return 0;
  o->yuv_matrix = m;
  o->transfer_type = kSharpYuvTransferFunctionSrgb;
  return 1;
}

int SharpYuvConvertWithOptions(const void *r, const void *g, const void *b, int rgb_step, int rgb_stride, int rgb_bit_depth,
                               void *yp, int y_stride, void *up, int u_stride, void *vp, int v_stride, int yuv_bit_depth,
                               int width, int height, const SharpYuvOptions *o)
{
  if (!o) return 0;
  return SharpYuvConvert(r, g, b, rgb_step, rgb_stride, rgb_bit_depth, yp, y_stride, up, u_stride, vp, v_stride, yuv_bit_depth, width, height, o->yuv_matrix);
}
