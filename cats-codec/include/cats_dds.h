/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Native DirectDraw Surface 2D texture codec: BGRA8, BC1/2/3/4/5 and BC7 all modes (UNORM).
 * Independent C99 implementation. Reference: Microsoft DDS Programming Guide
 * and craft-libs/crates/dds codec coverage. No external SDK.
 *
 * Basic usage:
 *	// The common API decodes the base mip level and writes lossless BGRA8.
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_dds_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_dds_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 */
#ifndef CATS_DDS_H
#define CATS_DDS_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Formats: 0=BGRA8 lossless, 1=BC1, 2=BC2, 3=BC3, 4=BC4U, 5=BC5U, 6=BC7 mode 6 (DX10), 7=BC7 best of modes 5/6 (DX10), 8=BC7 all-mode search (DX10). Input/output RGBA8.
 * BC4 retains R; BC5 retains R,G; absent channels are zero and alpha=255.
 * BC1 alpha threshold 128. BC2 alpha 4 bit. BC3 interpolated alpha.
 * Single-level API: 2D textures; separate mip-chain API below. No arrays, cubes or volumes.
 * Return 0 success, -1 malformed/invalid, -2 allocation, -3 unsupported. */
static inline uint32_t cats_dds__get(const uint8_t *p)
{
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline void cats_dds__put(uint8_t *p, uint32_t v)
{
  for (unsigned i = 0; i < 4; i++)p[i] = (uint8_t)(v >> (8u * i));
}
static inline unsigned cats_dds__565(const uint8_t *p)
{
  return ((p[0] * 31u+127u) / 255u << 11) | ((p[1] * 63u+127u) / 255u << 5) | ((p[2] * 31u+127u) / 255u);
}
static inline void cats_dds__rgb(unsigned v, uint8_t p[4])
{
  unsigned r = v >> 11, g = (v >> 5) & 63u, b = v & 31u;
  p[0] = (uint8_t)((r << 3)|(r>>2));
  p[1] = (uint8_t)((g << 2)|(g>>4));
  p[2] = (uint8_t)((b << 3)|(b>>2));
  p[3] = 255;
}
static inline void cats_dds__palette(unsigned a, unsigned b, int four, uint8_t p[4][4])
{
  cats_dds__rgb(a, p[0]);
  cats_dds__rgb(b, p[1]);
  for (unsigned c = 0; c < 3; c++) {
    p[2][c] = (uint8_t)(four ? (2u * p[0][c] + p[1][c]) / 3u : (p[0][c] + p[1][c]) / 2u);
    p[3][c] = (uint8_t)(four ? (p[0][c] + 2u * p[1][c]) / 3u : 0u);
  }
  p[2][3] = 255;
  p[3][3] = four ? 255 : 0;
}
static inline void cats_dds__color_encode(const uint8_t p[16][4], uint8_t *out, unsigned fmt)
{
  unsigned vals[19], n = 0, trans = 0;
  uint8_t lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 255};
  for (unsigned i = 0; i < 16; i++) {
    if (fmt == 1u && p[i][3] < 128u) {
      trans = 1;
      continue;
    }
    unsigned v = cats_dds__565(p[i]);
    unsigned j = 0;
    for (; j < n && vals[j] != v; j++) {} if (j == n)vals[n++] = v;
    for (unsigned c = 0; c < 3; c++) {
      if (p[i][c] < lo[c])lo[c] = p[i][c];
      if (p[i][c] > hi[c])hi[c] = p[i][c];
    }
  }
  if (!n) {
    memset(out, 0, 4);
    memset(out + 4, 255, 4);
    return;
  }
  vals[n++] = cats_dds__565(lo);
  vals[n++] = cats_dds__565(hi);
  if (!trans && n && vals[0] == vals[n - 1])vals[n++] = vals[0] ? vals[0] - 1u : 1u;
  unsigned best = UINT32_MAX, ba = 0, bb = 0;
  uint32_t bi = 0;
  for (unsigned i = 0; i < n; i++)for (unsigned j = 0; j < n; j++) {
      unsigned a = vals[i], b = vals[j];
      if (trans ? a > b : a <= b)continue;
      uint8_t pal[4][4];
      cats_dds__palette(a, b, !trans, pal);
      unsigned err = 0;
      uint32_t bits = 0;
      for (unsigned k = 0; k < 16; k++) {
        unsigned ix = 3, e = UINT32_MAX;
        if (trans && p[k][3] < 128u)e = 0;
        else for (unsigned m = 0; m < (trans ? 3u : 4u); m++) {
            unsigned d = 0;
            for (unsigned c = 0; c < 3; c++) {
              int v = (int)p[k][c] - pal[m][c];
              d += (unsigned)(v * v);
            }
            if (d < e) {
              e = d;
              ix = m;
            }
          }
        err += e;
        bits |= (uint32_t)ix << (2u * k);
      }
      if (err < best) {
        best = err;
        ba = a;
        bb = b;
        bi = bits;
      }
    }
  cats_dds__put(out, ba | (bb << 16));
  cats_dds__put(out + 4, bi);
}
static inline void cats_dds__alpha_palette(unsigned a, unsigned b, uint8_t p[8])
{
  p[0] = (uint8_t)a;
  p[1] = (uint8_t)b;
  if (a > b) {
    for (unsigned i = 1; i <= 6; i++)p[i + 1] = (uint8_t)(((7u-i) * a + i * b) / 7u);
  } else {
    for (unsigned i = 1; i <= 4; i++)p[i + 1] = (uint8_t)(((5u-i) * a + i * b) / 5u);
    p[6] = 0;
    p[7] = 255;
  }
}
static inline void cats_dds__alpha_encode(const uint8_t p[16][4], uint8_t *out, unsigned channel)
{
  unsigned vals[18] = {0, 255}, n = 2, best = UINT32_MAX, ba = 0, bb = 0;
  uint64_t bits = 0;
  for (unsigned k = 0; k < 16; k++) {
    unsigned v = p[k][channel], i = 0;
    for (; i < n && vals[i] != v; i++) {} if (i == n)vals[n++] = v;
  }
  for (unsigned i = 0; i < n; i++)for (unsigned j = 0; j < n; j++) {
      uint8_t pal[8];
      cats_dds__alpha_palette(vals[i], vals[j], pal);
      unsigned err = 0;
      uint64_t code = 0;
      for (unsigned k = 0; k < 16; k++) {
        unsigned e = UINT32_MAX, ix = 0;
        for (unsigned m = 0; m < 8; m++) {
          int v = (int)p[k][channel] - pal[m];
          unsigned d = (unsigned)(v * v);
          if (d < e) {
            e = d;
            ix = m;
          }
        }
        err += e;
        code |= (uint64_t)ix << (3u * k);
      }
      if (err < best) {
        best = err;
        bits = code;
        ba = vals[i];
        bb = vals[j];
      }
    }
  out[0] = (uint8_t)ba;
  out[1] = (uint8_t)bb;
  for (unsigned i = 0; i < 6; i++)out[2 + i] = (uint8_t)(bits >> (8u * i));
}
/* v1148: BC7 mode 6, single subset, RGBA endpoints and 4-bit indices.
 * Mode 6's first texel has a 3-bit anchor index; swap endpoints when
 * necessary. All eight endpoint components share endpoint-specific pbits. */
static inline unsigned cats_dds__bc7_weight(unsigned i)
{
  static const uint8_t w[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
  return w[i];
}
static inline void cats_dds__bc7_put(uint8_t *p, unsigned *pos, unsigned v, unsigned n)
{
  for (unsigned j = 0; j < n; j++, ++*pos)p[*pos / 8u] |= (uint8_t)(((v >> j) & 1u) << (*pos % 8u));
}
static inline unsigned cats_dds__bc7_get(const uint8_t *p, unsigned *pos, unsigned n)
{
  unsigned v = 0;
  for (unsigned j = 0; j < n; j++, ++*pos)v |= (unsigned)((p[*pos / 8u] >> (*pos % 8u)) & 1u) << j;
  return v;
}
static inline unsigned cats_dds__bc7_eval(const uint8_t pixels[16][4], const unsigned ep[2][4], unsigned idx[16])
{
  unsigned err = 0, pal[16][4];
  for (unsigned j = 0; j < 16; j++) {
    unsigned w = cats_dds__bc7_weight(j);
    for (unsigned c = 0; c < 4; c++)pal[j][c] = ((64u-w) * ep[0][c] + w * ep[1][c] + 32u) >> 6u;
  }
  for (unsigned k = 0; k < 16; k++) {
    unsigned best = UINT32_MAX;
    idx[k] = 0;
    for (unsigned j = 0; j < 16; j++) {
      unsigned e = 0;
      for (unsigned c = 0; c < 4; c++) {
        int d = (int)pixels[k][c] - (int)pal[j][c];
        e += (unsigned)(d * d);
      }
      if (e < best) {
        best = e;
        idx[k] = j;
      }
    }
    err += best;
  }
  return err;
}
static inline unsigned cats_dds__bc7_endpoint(double v, unsigned parity)
{
  int q = (int)((v - parity) * .5 + .5);
  if (q < 0)q = 0;
  if (q > 127)q = 127;
  return (unsigned)(2 * q) + parity;
}
static inline void cats_dds__bc7_encode(const uint8_t p[16][4], uint8_t *out)
{
  double lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 0};
  unsigned far = 0, fa = 0, fb = 0, best = UINT32_MAX, be[2][4] = {{0}}, bi[16] = {0};
  for (unsigned i = 0; i < 16; i++) {
    for (unsigned c = 0; c < 4; c++) {
      if (p[i][c] < lo[c])lo[c] = p[i][c];
      if (p[i][c] > hi[c])hi[c] = p[i][c];
    }
    for (unsigned j = 0; j < i; j++) {
      unsigned e = 0;
      for (unsigned c = 0; c < 4; c++) {
        int d = (int)p[i][c] - p[j][c];
        e += (unsigned)(d * d);
      }
      if (e > far) {
        far = e;
        fa = i;
        fb = j;
      }
    }
  }
  for (unsigned seed = 0; seed < 2; seed++) {
    double v[2][4];
    for (unsigned c = 0; c < 4; c++) {
      v[0][c] = seed ? p[fa][c] : lo[c];
      v[1][c] = seed ? p[fb][c] : hi[c];
    }
    for (unsigned iter = 0; iter < 3; iter++) {
      unsigned local = UINT32_MAX, le[2][4] = {{0}}, li[16] = {0};
      for (unsigned bits = 0; bits < 4; bits++) {
        unsigned ep[2][4], ix[16];
        for (unsigned e = 0; e < 2; e++)for (unsigned c = 0; c < 4; c++)ep[e][c]=cats_dds__bc7_endpoint(v[e][c], (bits>>e) & 1u);
        unsigned err = cats_dds__bc7_eval(p, (const unsigned (*)[4])ep, ix);
        if (err < local) {
          local = err;
          memcpy(le, ep, sizeof(le));
          memcpy(li, ix, sizeof(li));
        }
        if (err < best) {
          best = err;
          memcpy(be, ep, sizeof(be));
          memcpy(bi, ix, sizeof(bi));
        }
      }
      if (!local)break;
      /* Least-squares endpoint update from the chosen normative weights. */
      double aa = 0, ab = 0, bb = 0, ap[4] = {0}, bp[4] = {0};
      for (unsigned k = 0; k < 16; k++) {
        double b = cats_dds__bc7_weight(li[k]) / 64.0, a = 1.0 - b;
        aa += a * a;
        ab += a * b;
        bb += b * b;
        for (unsigned c = 0; c < 4; c++) {
          ap[c] += a * p[k][c];
          bp[c] += b * p[k][c];
        }
      }
      double det = aa * bb - ab * ab;
      if (det < 1e-9)break;
      for (unsigned c = 0; c < 4; c++) {
        v[0][c] = (bb * ap[c] - ab * bp[c]) / det;
        v[1][c] = (aa * bp[c] - ab * ap[c]) / det;
        for (unsigned e = 0; e < 2; e++) {
          if (v[e][c] < 0)v[e][c] = 0;
          if (v[e][c] > 255)v[e][c] = 255;
        }
      }
    }
  }
  if (bi[0] >= 8u) {
    for (unsigned c = 0; c < 4; c++) {
      unsigned t = be[0][c];
      be[0][c] = be[1][c];
      be[1][c] = t;
    }
    for (unsigned k = 0; k < 16; k++)bi[k] = 15u-bi[k];
  }
  memset(out, 0, 16);
  unsigned pos = 0;
  cats_dds__bc7_put(out, &pos, 64u, 7u);
  for (unsigned c = 0; c < 4; c++)for (unsigned e = 0; e < 2; e++)cats_dds__bc7_put(out, &pos, be[e][c]>>1u, 7u);
  for (unsigned e = 0; e < 2; e++)cats_dds__bc7_put(out, &pos, be[e][0] & 1u, 1u);
  for (unsigned k = 0; k < 16; k++)cats_dds__bc7_put(out, &pos, bi[k], k ? 4u : 3u);
}
/* Mode 5: separate 2-bit RGB and alpha indices, with optional channel rotation. */
static inline unsigned cats_dds__bc7_w2(unsigned i)
{
  static const uint8_t w[4] = {0, 21, 43, 64};
  return w[i];
}
static inline unsigned cats_dds__bc7_interp2(unsigned a, unsigned b, unsigned i)
{
  unsigned w = cats_dds__bc7_w2(i);
  return ((64u-w) * a + w * b + 32u) >> 6u;
}
static inline unsigned cats_dds__bc7_rgb7(unsigned v)
{
  return (v << 1u)|(v>>6u);
}
static inline int cats_dds__bc7_decode5(const uint8_t *p, uint8_t out[16][4])
{
  unsigned pos = 6u, rotation = cats_dds__bc7_get(p, &pos, 2u), ep[2][4], ix[16];
  for (unsigned c = 0; c < 4; c++)for (unsigned e = 0; e < 2; e++) {
      unsigned q = cats_dds__bc7_get(p, &pos, c == 3u ? 8u : 7u);
      ep[e][c] = c == 3u ? q : cats_dds__bc7_rgb7(q);
    }
  for (unsigned i = 0; i < 16; i++)ix[i] = cats_dds__bc7_get(p, &pos, i ? 2u : 1u);
  for (unsigned i = 0; i < 16; i++) {
    unsigned ai = cats_dds__bc7_get(p, &pos, i ? 2u : 1u);
    for (unsigned c = 0; c < 4; c++)out[i][c] = (uint8_t)cats_dds__bc7_interp2(ep[0][c], ep[1][c], c == 3u ? ai : ix[i]);
    if (rotation) {
      uint8_t t = out[i][3];
      out[i][3] = out[i][rotation - 1u];
      out[i][rotation - 1u] = t;
    }
  }
  return 0;
}
/* Fit the two independent index streams; retain the best of min/max and
 * farthest-pair seeds, followed by least squares and normative rounding. */
static inline unsigned cats_dds__bc7_fit5(const uint8_t p[16][4], unsigned first, unsigned last, unsigned ep[2][4], unsigned idx[16])
{
  unsigned lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 0}, fa = 0, fb = 0, far = 0, best = UINT32_MAX;
  for (unsigned i = 0; i < 16; i++) {
    for (unsigned c = first; c < last; c++) {
      if (p[i][c] < lo[c])lo[c] = p[i][c];
      if (p[i][c] > hi[c])hi[c] = p[i][c];
    }
    for (unsigned j = 0; j < i; j++) {
      unsigned e = 0;
      for (unsigned c = first; c < last; c++) {
        int d = (int)p[i][c] - p[j][c];
        e += (unsigned)(d * d);
      }
      if (e > far) {
        far = e;
        fa = i;
        fb = j;
      }
    }
  }
  for (unsigned seed = 0; seed < 2u; seed++) {
    double v[2][4] = {{0}};
    for (unsigned c = first; c < last; c++) {
      v[0][c] = seed ? p[fa][c] : lo[c];
      v[1][c] = seed ? p[fb][c] : hi[c];
    }
    for (unsigned iter = 0; iter < 4u; iter++) {
      unsigned q[2][4] = {{0}}, deq[2][4] = {{0}}, ix[16], err = 0;
      for (unsigned e = 0; e < 2; e++)for (unsigned c = first; c < last; c++) {
          unsigned limit = c == 3u ? 255u : 127u;
          q[e][c] = (unsigned)(v[e][c] * limit / 255. + .5);
          deq[e][c] = c == 3u ? q[e][c] : cats_dds__bc7_rgb7(q[e][c]);
        }
      for (unsigned i = 0; i < 16; i++) {
        unsigned e = UINT32_MAX;
        ix[i] = 0;
        for (unsigned k = 0; k < 4; k++) {
          unsigned cost = 0;
          for (unsigned c = first; c < last; c++) {
            int d = (int)p[i][c] - (int)cats_dds__bc7_interp2(deq[0][c], deq[1][c], k);
            cost += (unsigned)(d * d);
          }
          if (cost < e) {
            e = cost;
            ix[i] = k;
          }
        }
        err += e;
      }
      if (err < best) {
        best = err;
        for (unsigned e = 0; e < 2; e++)for (unsigned c = first; c < last; c++)ep[e][c] = q[e][c];
        memcpy(idx, ix, sizeof(ix));
      }
      if (!err)break;
      double aa = 0, ab = 0, bb = 0, ap[4] = {0}, bp[4] = {0};
      for (unsigned i = 0; i < 16; i++) {
        double b = cats_dds__bc7_w2(ix[i]) / 64., a = 1. - b;
        aa += a * a;
        ab += a * b;
        bb += b * b;
        for (unsigned c = first; c < last; c++) {
          ap[c] += a * p[i][c];
          bp[c] += b * p[i][c];
        }
      }
      double det = aa * bb - ab * ab;
      if (det < 1e-9)break;
      for (unsigned c = first; c < last; c++) {
        v[0][c] = (bb * ap[c] - ab * bp[c]) / det;
        v[1][c] = (aa * bp[c] - ab * ap[c]) / det;
        for (unsigned e = 0; e < 2; e++) {
          if (v[e][c] < 0)v[e][c] = 0;
          if (v[e][c] > 255)v[e][c] = 255;
        }
      }
    }
  }
  if (idx[0] >= 2u) {
    for (unsigned c = first; c < last; c++) {
      unsigned t = ep[0][c];
      ep[0][c] = ep[1][c];
      ep[1][c] = t;
    }
    for (unsigned i = 0; i < 16; i++)idx[i] = 3u-idx[i];
  }
  return best;
}
static inline unsigned cats_dds__bc7_encode5(const uint8_t p[16][4], unsigned rotation, uint8_t out[16])
{
  uint8_t rotated[16][4];
  memcpy(rotated, p, sizeof(rotated));
  if (rotation)for (unsigned i = 0; i < 16; i++) {
      uint8_t t = rotated[i][3];
      rotated[i][3] = rotated[i][rotation - 1u];
      rotated[i][rotation - 1u] = t;
    }
  unsigned ep[2][4] = {{0}}, ix[16], ai[16], err = cats_dds__bc7_fit5((const uint8_t (*)[4])rotated, 0u, 3u, ep, ix);
  err += cats_dds__bc7_fit5((const uint8_t (*)[4])rotated, 3u, 4u, ep, ai);
  memset(out, 0, 16);
  unsigned pos = 0;
  cats_dds__bc7_put(out, &pos, 32u, 6u);
  cats_dds__bc7_put(out, &pos, rotation, 2u);
  for (unsigned c = 0; c < 4; c++)for (unsigned e = 0; e < 2; e++)cats_dds__bc7_put(out, &pos, ep[e][c], c == 3u ? 8u : 7u);
  for (unsigned i = 0; i < 16; i++)cats_dds__bc7_put(out, &pos, ix[i], i ? 2u : 1u);
  for (unsigned i = 0; i < 16; i++)cats_dds__bc7_put(out, &pos, ai[i], i ? 2u : 1u);
  return err;
}
/* v1712: normative BPTC partitions and anchors, Khronos Tables P2/P3/A2/A3. */
static const uint16_t cats_bc7_p2_v1712[64] = {
  0xccccu, 0x8888u, 0xeeeeu, 0xecc8u, 0xc880u, 0xfeecu, 0xfec8u, 0xec80u,
  0xc800u, 0xffecu, 0xfe80u, 0xe800u, 0xffe8u, 0xff00u, 0xfff0u, 0xf000u,
  0xf710u, 0x8eu, 0x7100u, 0x8ceu, 0x8cu, 0x7310u, 0x3100u, 0x8cceu,
  0x88cu, 0x3110u, 0x6666u, 0x366cu, 0x17e8u, 0xff0u, 0x718eu, 0x399cu,
  0xaaaau, 0xf0f0u, 0x5a5au, 0x33ccu, 0x3c3cu, 0x55aau, 0x9696u, 0xa55au,
  0x73ceu, 0x13c8u, 0x324cu, 0x3bdcu, 0x6996u, 0xc33cu, 0x9966u, 0x660u,
  0x272u, 0x4e4u, 0x4e40u, 0x2720u, 0xc936u, 0x936cu, 0x39c6u, 0x639cu,
  0x9336u, 0x9cc6u, 0x817eu, 0xe718u, 0xccf0u, 0xfccu, 0x7744u, 0xee22u,
};
static const uint32_t cats_bc7_p3_v1712[64] = {
  0xaa685050u, 0x6a5a5040u, 0x5a5a4200u, 0x5450a0a8u, 0xa5a50000u, 0xa0a05050u, 0x5555a0a0u, 0x5a5a5050u,
  0xaa550000u, 0xaa555500u, 0xaaaa5500u, 0x90909090u, 0x94949494u, 0xa4a4a4a4u, 0xa9a59450u, 0x2a0a4250u,
  0xa5945040u, 0xa425054u, 0xa5a5a500u, 0x55a0a0a0u, 0xa8a85454u, 0x6a6a4040u, 0xa4a45000u, 0x1a1a0500u,
  0x50a4a4u, 0xaaa59090u, 0x14696914u, 0x69691400u, 0xa08585a0u, 0xaa821414u, 0x50a4a450u, 0x6a5a0200u,
  0xa9a58000u, 0x5090a0a8u, 0xa8a09050u, 0x24242424u, 0xaa5500u, 0x24924924u, 0x24499224u, 0x50a50a50u,
  0x500aa550u, 0xaaaa4444u, 0x66660000u, 0xa5a0a5a0u, 0x50a050a0u, 0x69286928u, 0x44aaaa44u, 0x66666600u,
  0xaa444444u, 0x54a854a8u, 0x95809580u, 0x96969600u, 0xa85454a8u, 0x80959580u, 0xaa141414u, 0x96960000u,
  0xaaaa1414u, 0xa05050a0u, 0xa0a5a5a0u, 0x96000000u, 0x40804080u, 0xa9a8a9a8u, 0xaaaaaa44u, 0x2a4a5254u,
};
static const uint8_t cats_bc7_a2_v1712[64] = {
  0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu,
  0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu,
  0xfu, 0x2u, 0x8u, 0x2u, 0x2u, 0x8u, 0x8u, 0xfu,
  0x2u, 0x8u, 0x2u, 0x2u, 0x8u, 0x8u, 0x2u, 0x2u,
  0xfu, 0xfu, 0x6u, 0x8u, 0x2u, 0x8u, 0xfu, 0xfu,
  0x2u, 0x8u, 0x2u, 0x2u, 0x2u, 0xfu, 0xfu, 0x6u,
  0x6u, 0x2u, 0x6u, 0x8u, 0xfu, 0xfu, 0x2u, 0x2u,
  0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0x2u, 0x2u, 0xfu,
};
static const uint8_t cats_bc7_a31_v1712[64] = {
  0x3u, 0x3u, 0xfu, 0xfu, 0x8u, 0x3u, 0xfu, 0xfu,
  0x8u, 0x8u, 0x6u, 0x6u, 0x6u, 0x5u, 0x3u, 0x3u,
  0x3u, 0x3u, 0x8u, 0xfu, 0x3u, 0x3u, 0x6u, 0xau,
  0x5u, 0x8u, 0x8u, 0x6u, 0x8u, 0x5u, 0xfu, 0xfu,
  0x8u, 0xfu, 0x3u, 0x5u, 0x6u, 0xau, 0x8u, 0xfu,
  0xfu, 0x3u, 0xfu, 0x5u, 0xfu, 0xfu, 0xfu, 0xfu,
  0x3u, 0xfu, 0x5u, 0x5u, 0x5u, 0x8u, 0x5u, 0xau,
  0x5u, 0xau, 0x8u, 0xdu, 0xfu, 0xcu, 0x3u, 0x3u,
};
static const uint8_t cats_bc7_a32_v1712[64] = {
  0xfu, 0x8u, 0x8u, 0x3u, 0xfu, 0xfu, 0x3u, 0x8u,
  0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0x8u,
  0xfu, 0x8u, 0xfu, 0x3u, 0xfu, 0x8u, 0xfu, 0x8u,
  0x3u, 0xfu, 0x6u, 0xau, 0xfu, 0xfu, 0xau, 0x8u,
  0xfu, 0x3u, 0xfu, 0xau, 0xau, 0x8u, 0x9u, 0xau,
  0x6u, 0xfu, 0x8u, 0xfu, 0x3u, 0x6u, 0x6u, 0x8u,
  0xfu, 0x3u, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu, 0xfu,
  0xfu, 0xfu, 0xfu, 0xfu, 0x3u, 0xfu, 0xfu, 0x8u,
};
/* Mode descriptors: subset count, partition bits, RGB/alpha bits, endpoint or
 * shared pbits, primary and secondary index bits. */
typedef struct {
  unsigned ns, pb, cb, ab, ep, sp, ib, ib2;
} cats_bc7_mode_v1712;
static const cats_bc7_mode_v1712 cats_bc7_modes_v1712[8] = {
  {3, 4, 4, 0, 1, 0, 3, 0}, {2, 6, 6, 0, 0, 1, 3, 0}, {3, 6, 5, 0, 0, 0, 2, 0}, {2, 6, 7, 0, 1, 0, 2, 0},
  {1, 0, 5, 6, 0, 0, 2, 3}, {1, 0, 7, 8, 0, 0, 2, 2}, {1, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 5, 5, 1, 0, 2, 0}
};
static inline unsigned cats_bc7_subset_v1712(unsigned ns, unsigned part, unsigned k)
{
  return ns == 1u ? 0u : ns == 2u ? (cats_bc7_p2_v1712[part] >> k) & 1u : (cats_bc7_p3_v1712[part] >> (2u * k)) & 3u;
}
static inline unsigned cats_bc7_anchor_v1712(unsigned ns, unsigned part, unsigned s)
{
  return !s ? 0u : ns == 2u ? cats_bc7_a2_v1712[part] : s == 1u ? cats_bc7_a31_v1712[part] : cats_bc7_a32_v1712[part];
}
static inline unsigned cats_bc7_weight_v1712(unsigned bits, unsigned ix)
{
  static const uint8_t w[8] = {0, 9, 18, 27, 37, 46, 55, 64};
  return bits == 2u ? cats_dds__bc7_w2(ix) : bits == 3u ? w[ix] : cats_dds__bc7_weight(ix);
}
static inline unsigned cats_bc7_expand_v1712(unsigned v, unsigned bits)
{
  return (v << (8u-bits))|(v>>(2u * bits >= 8u ? 2u * bits - 8u : 0u));
}
/* For BC7 bits are 4..8. Four-bit expansion is v*17. */
static inline unsigned cats_bc7_interp_v1712(unsigned a, unsigned b, unsigned bits, unsigned ix)
{
  unsigned w = cats_bc7_weight_v1712(bits, ix);
  return ((64u-w) * a + w * b + 32u) >> 6u;
}
static inline int cats_bc7_decode_block_v1712(const uint8_t *p, uint8_t out[16][4])
{
  if (!p || !out)return -1;
  unsigned mode = 0, pos = 0;
  while (mode < 8u && !cats_dds__bc7_get(p, &pos, 1u))mode++;
  if (mode == 8u) {
    memset(out, 0, 64);
    return 0;
  }
  const cats_bc7_mode_v1712 *m = cats_bc7_modes_v1712 + mode;
  unsigned part = cats_dds__bc7_get(p, &pos, m->pb), rotation = 0, sel = 0, ep[6][4] = {{0}}, pb[6] = {0}, ix[16];
  if (m->ib2) {
    rotation = cats_dds__bc7_get(p, &pos, 2u);
    if (mode == 4u)sel = cats_dds__bc7_get(p, &pos, 1u);
  }
  for (unsigned c = 0; c < 4; c++)for (unsigned e = 0; e < 2u * m->ns; e++)ep[e][c]=cats_dds__bc7_get(p, &pos, c==3u?m->ab : m->cb);
  if (m->ep)for (unsigned e = 0; e < 2u * m->ns; e++)pb[e] = cats_dds__bc7_get(p, &pos, 1u);
  if (m->sp)for (unsigned s = 0; s < m->ns; s++)pb[2 * s] = pb[2 * s + 1] = cats_dds__bc7_get(p, &pos, 1u);
  for (unsigned e = 0; e < 2u * m->ns; e++)for (unsigned c = 0; c < 4; c++) {
      unsigned bits = c == 3u ? m->ab : m->cb;
      if (!bits)ep[e][c] = 255;
      else {
        unsigned extra = m->ep || m->sp;
        ep[e][c] = cats_bc7_expand_v1712((ep[e][c] << extra) | pb[e], bits + extra);
      }
    }
  for (unsigned k = 0; k < 16; k++) {
    unsigned s = cats_bc7_subset_v1712(m->ns, part, k);
    ix[k] = cats_dds__bc7_get(p, &pos, m->ib - (k == cats_bc7_anchor_v1712(m->ns, part, s)));
  }
  for (unsigned k = 0; k < 16; k++) {
    unsigned s = cats_bc7_subset_v1712(m->ns, part, k), j = m->ib2 ? cats_dds__bc7_get(p, &pos, m->ib2 - (!k)) : 0;
    for (unsigned c = 0; c < 4; c++) {
      unsigned secondary = m->ib2 && ((c == 3u) != sel);
      out[k][c] = (uint8_t)cats_bc7_interp_v1712(ep[2 * s][c], ep[2 * s + 1][c], secondary ? m->ib2 : m->ib, secondary ? j : ix[k]);
    }
    if (rotation) {
      uint8_t t = out[k][3];
      out[k][3] = out[k][rotation - 1u];
      out[k][rotation - 1u] = t;
    }
  }
  return pos == 128u ? 0 : -1;
}
static inline unsigned cats_bc7_error_v1712(const uint8_t p[16][4], const uint8_t *block)
{
  uint8_t r[16][4];
  unsigned cost = 0;
  if (cats_bc7_decode_block_v1712(block, r))return UINT32_MAX;
  for (unsigned k = 0; k < 16; k++)for (unsigned c = 0; c < 4; c++) {
      int d = (int)p[k][c] - r[k][c];
      cost += (unsigned)(d * d);
    }
  return cost;
}
/* Quantize endpoints with exact bit replication, including fixed pbits. */
static inline unsigned cats_bc7_quant_v1712(double v, unsigned bits, unsigned extra, unsigned parity)
{
  unsigned lim = (1u << bits) -1u, full = (1u << (bits + extra)) - 1u;
  int q = (int)((v * full / 255.0 - (double)parity) / (1u << extra) + .5);
  if (q < 0)q = 0;
  if (q > (int)lim)q = (int)lim;
  unsigned best = (unsigned)q;
  double err = 1e30;
  for (int t = q - 1; t <= q + 1; t++)if (t >= 0 && t <= (int)lim) {
      double d = v - cats_bc7_expand_v1712(((unsigned)t << extra) | parity, bits + extra);
      if (d * d < err) {
        err = d * d;
        best = (unsigned)t;
      }
    }
  return best;
}
/* Fit one subset or independent color/alpha stream. Shared/individual pbits
 * are exhaustively considered; exact interpolants drive index selection and
 * least-squares updates. Anchor flips are done before serialization. */
static inline unsigned cats_bc7_fit_v1712(const uint8_t p[16][4], unsigned mask, unsigned anchor, unsigned first, unsigned last, unsigned cb, unsigned ab, unsigned ib, unsigned epb, unsigned spb, unsigned ep[2][4], unsigned pb[2], unsigned ix[16])
{
  unsigned lo[4] = {255, 255, 255, 255}, hi[4] = {0, 0, 0, 0}, fa = anchor, fb = anchor, far = 0, best = UINT32_MAX;
  for (unsigned i = 0; i < 16; i++)if (mask & (1u << i)) {
      for (unsigned c = first; c < last; c++) {
        if (p[i][c] < lo[c])lo[c] = p[i][c];
        if (p[i][c] > hi[c])hi[c] = p[i][c];
      }
      for (unsigned j = 0; j < i; j++)if (mask & (1u << j)) {
          unsigned cost = 0;
          for (unsigned c = first; c < last; c++) {
            int d = (int)p[i][c] - p[j][c];
            cost += (unsigned)(d * d);
          }
          if (cost > far) {
            far = cost;
            fa = i;
            fb = j;
          }
        }
    }
  for (unsigned seed = 0; seed < 2u; seed++) {
    double v[2][4] = {{0}};
    for (unsigned c = first; c < last; c++) {
      v[0][c] = seed ? p[fa][c] : lo[c];
      v[1][c] = seed ? p[fb][c] : hi[c];
    }
    for (unsigned iter = 0; iter < 3u; iter++) {
      unsigned local = UINT32_MAX, li[16] = {0};
      for (unsigned b = 0; b < (epb ? 4u : spb ? 2u : 1u); b++) {
        unsigned par[2] = {b & 1u, spb ? b & 1u : b >> 1u}, q[2][4] = {{0}}, deq[2][4] = {{0}}, ids[16] = {0}, cost = 0, extra = epb || spb;
        for (unsigned e = 0; e < 2; e++)for (unsigned c = first; c < last; c++) {
            unsigned bits = c == 3u ? ab : cb;
            q[e][c] = cats_bc7_quant_v1712(v[e][c], bits, extra, par[e]);
            deq[e][c] = cats_bc7_expand_v1712((q[e][c] << extra) | par[e], bits + extra);
          }
        for (unsigned i = 0; i < 16; i++)if (mask & (1u << i)) {
            unsigned ec = UINT32_MAX;
            for (unsigned j = 0; j < (1u << ib); j++) {
              unsigned e = 0;
              for (unsigned c = first; c < last; c++) {
                int d = (int)p[i][c] - (int)cats_bc7_interp_v1712(deq[0][c], deq[1][c], ib, j);
                e += (unsigned)(d * d);
              }
              if (e < ec) {
                ec = e;
                ids[i] = j;
              }
            }
            cost += ec;
          }
        if (cost < local) {
          local = cost;
          memcpy(li, ids, sizeof(li));
        }
        if (cost < best) {
          best = cost;
          for (unsigned e = 0; e < 2; e++) {
            for (unsigned c = first; c < last; c++)ep[e][c] = q[e][c];
            pb[e] = par[e];
          }
          for (unsigned i = 0; i < 16; i++)if (mask & (1u << i))ix[i] = ids[i];
        }
      }
      if (!local)break;
      double aa = 0, abv = 0, bb = 0, ap[4] = {0}, bp[4] = {0};
      for (unsigned i = 0; i < 16; i++)if (mask & (1u << i)) {
          double b = cats_bc7_weight_v1712(ib, li[i]) / 64.0, a = 1 - b;
          aa += a * a;
          abv += a * b;
          bb += b * b;
          for (unsigned c = first; c < last; c++) {
            ap[c] += a * p[i][c];
            bp[c] += b * p[i][c];
          }
        }
      double det = aa * bb - abv * abv;
      if (det < 1e-9)break;
      for (unsigned c = first; c < last; c++) {
        v[0][c] = (bb * ap[c] - abv * bp[c]) / det;
        v[1][c] = (aa * bp[c] - abv * ap[c]) / det;
        for (unsigned e = 0; e < 2; e++) {
          if (v[e][c] < 0)v[e][c] = 0;
          if (v[e][c] > 255)v[e][c] = 255;
        }
      }
    }
    if (!best)break;
  }
  if (ix[anchor] >= (1u << (ib - 1u))) {
    for (unsigned c = first; c < last; c++) {
      unsigned t = ep[0][c];
      ep[0][c] = ep[1][c];
      ep[1][c] = t;
    }
    unsigned t = pb[0];
    pb[0] = pb[1];
    pb[1] = t;
    for (unsigned i = 0; i < 16; i++)if (mask & (1u << i))ix[i] = ((1u << ib) -1u) - ix[i];
  }
  return best;
}
static inline void cats_bc7_candidate_v1712(const uint8_t p[16][4], unsigned mode, unsigned part, unsigned rotation, unsigned sel, uint8_t out[16])
{
  const cats_bc7_mode_v1712 *m = cats_bc7_modes_v1712 + mode;
  unsigned ep[6][4] = {{0}}, pb[6] = {0}, ix[16] = {0}, ix2[16] = {0}, pos = 0;
  if (m->ib2) {
    uint8_t rot[16][4];
    memcpy(rot, p, 64);
    if (rotation)for (unsigned k = 0; k < 16; k++) {
        uint8_t t = rot[k][3];
        rot[k][3] = rot[k][rotation - 1];
        rot[k][rotation - 1] = t;
      }
    cats_bc7_fit_v1712((const uint8_t (*)[4])rot, 65535u, 0, 0, 3, m->cb, m->ab, sel ? m->ib2 : m->ib, 0, 0, ep, pb, sel ? ix2 : ix);
    cats_bc7_fit_v1712((const uint8_t (*)[4])rot, 65535u, 0, 3, 4, m->cb, m->ab, sel ? m->ib : m->ib2, 0, 0, ep, pb, sel ? ix : ix2);
  } else for (unsigned s = 0; s < m->ns; s++) {
      unsigned mask = 0;
      for (unsigned k = 0; k < 16; k++)if (cats_bc7_subset_v1712(m->ns, part, k) == s)mask |= 1u << k;
      cats_bc7_fit_v1712(p, mask, cats_bc7_anchor_v1712(m->ns, part, s), 0, m->ab ? 4u : 3u, m->cb, m->ab, m->ib, m->ep, m->sp, ep + 2 * s, pb + 2 * s, ix);
    }
  memset(out, 0, 16);
  cats_dds__bc7_put(out, &pos, 1u << mode, mode + 1u);
  cats_dds__bc7_put(out, &pos, part, m->pb);
  if (m->ib2) {
    cats_dds__bc7_put(out, &pos, rotation, 2u);
    if (mode == 4u)cats_dds__bc7_put(out, &pos, sel, 1u);
  }
  for (unsigned c = 0; c < 4; c++)for (unsigned e = 0; e < 2u * m->ns; e++)cats_dds__bc7_put(out, &pos, ep[e][c], c==3u?m->ab : m->cb);
  if (m->ep)for (unsigned e = 0; e < 2u * m->ns; e++)cats_dds__bc7_put(out, &pos, pb[e], 1u);
  if (m->sp)for (unsigned s = 0; s < m->ns; s++)cats_dds__bc7_put(out, &pos, pb[2 * s], 1u);
  for (unsigned k = 0; k < 16; k++) {
    unsigned s = cats_bc7_subset_v1712(m->ns, part, k);
    cats_dds__bc7_put(out, &pos, ix[k], m->ib - (k == cats_bc7_anchor_v1712(m->ns, part, s)));
  }
  if (m->ib2)for (unsigned k = 0; k < 16; k++)cats_dds__bc7_put(out, &pos, ix2[k], m->ib2 - (!k));
}
/* mode_mask bits 0..7 select actual coding modes. Full search includes legacy
 * mode 5/6 candidates, so its full-block RGBA SSE cannot increase. */
static inline int cats_bc7_encode_block_v1712(const uint8_t p[16][4], unsigned mode_mask, uint8_t out[16], unsigned *chosen)
{
  if (!p || !out || !mode_mask || mode_mask > 255u)return -1;
  uint8_t best[16], trial[16];
  unsigned error = UINT32_MAX, bm = 0, alpha = 0;
  for (unsigned k = 0; k < 16; k++) {
    unsigned d = 255u-p[k][3];
    alpha += d * d;
  }
  if (mode_mask & 64u) {
    cats_dds__bc7_encode(p, best);
    error = cats_bc7_error_v1712(p, best);
    bm = 6;
  }
  if (mode_mask & 32u)for (unsigned r = 0; r < 4; r++) {
      cats_dds__bc7_encode5(p, r, trial);
      unsigned e = cats_bc7_error_v1712(p, trial);
      if (e < error) {
        error = e;
        bm = 5;
        memcpy(best, trial, 16);
      }
    }
  for (unsigned mode = 0; mode < 8u && error; mode++)if ((mode_mask & (1u << mode)) && mode != 5u && mode != 6u) {
      const cats_bc7_mode_v1712 *m = cats_bc7_modes_v1712 + mode;
      if (!m->ab && alpha >= error)continue;
      for (unsigned part = 0; part < (1u << m->pb) && error; part++)for (unsigned r = 0; r < (m->ib2 ? 4u : 1u) && error; r++)for (unsigned sel = 0; sel < (mode == 4u ? 2u : 1u) && error; sel++) {
            cats_bc7_candidate_v1712(p, mode, part, r, sel, trial);
            unsigned e = cats_bc7_error_v1712(p, trial);
            if (e < error) {
              error = e;
              bm = mode;
              memcpy(best, trial, 16);
            }
          }
    }
  if (error == UINT32_MAX)return -1;
  memcpy(out, best, 16);
  if (chosen) * chosen = bm;
  return 0;
}

static inline int cats_dds__bc7_decode(const uint8_t *p, uint8_t out[16][4])
{
  return cats_bc7_decode_block_v1712(p, out);
}
static inline void cats_dds__bc7_best(const uint8_t p[16][4], uint8_t out[16])
{
  uint8_t rec[16][4], trial[16];
  unsigned best = 0;
  cats_dds__bc7_encode(p, out);
  cats_dds__bc7_decode(out, rec);
  for (unsigned i = 0; i < 16; i++)for (unsigned c = 0; c < 4; c++) {
      int d = (int)p[i][c] - rec[i][c];
      best += (unsigned)(d * d);
    }
  for (unsigned rot = 0; rot < 4; rot++) {
    unsigned cost = cats_dds__bc7_encode5(p, rot, trial);
    if (cost < best) {
      best = cost;
      memcpy(out, trial, 16);
    }
  }
}
static inline int cats_dds__shape(unsigned w, unsigned h)
{
  return w && h && w <= 16384u && h <= 16384u && (uint64_t)w * h <= 16777216u && (uint64_t)w * h <= SIZE_MAX / 4u;
}
static inline int cats_dds_encode(const uint8_t *rgba, size_t count, unsigned w, unsigned h, size_t stride, unsigned fmt, uint8_t **output, size_t *size)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (!output || !size || !rgba || !cats_dds__shape(w, h) || fmt > 8u || stride < (size_t)w * 4u || (h > 1u && stride > (SIZE_MAX - (size_t)w * 4u) / (h - 1u)) || count < (size_t)(h - 1u) * stride + (size_t)w * 4u)return -1;
  unsigned bw = (w + 3u) / 4u, bh = (h + 3u) / 4u, bs = (fmt == 1u || fmt == 4u) ? 8u : 16u;
  size_t n = fmt ? (size_t)bw * bh * bs : (size_t)w * h * 4u;
  size_t header = fmt >= 6u ? 148u : 128u;
  uint8_t *b = (uint8_t*)calloc(1, n + header);
  if (!b)return -2;
  memcpy(b, "DDS ", 4);
  cats_dds__put(b + 4, 124);
  cats_dds__put(b + 8, fmt ? 0x81007u : 0x100fu);
  cats_dds__put(b + 12, h);
  cats_dds__put(b + 16, w);
  cats_dds__put(b + 20, fmt ? (uint32_t)n : w * 4u);
  cats_dds__put(b + 76, 32);
  cats_dds__put(b + 108, 0x1000u);
  if (fmt >= 6u) {
    cats_dds__put(b + 80, 4);
    memcpy(b + 84, "DX10", 4);
    cats_dds__put(b + 128, 98u);
    cats_dds__put(b + 132, 3u);
    cats_dds__put(b + 140, 1u);
  } else if (fmt) {
    cats_dds__put(b + 80, 4);
    memcpy(b + 84, fmt == 1u ? "DXT1" : fmt == 2u ? "DXT3" : fmt == 3u ? "DXT5" : fmt == 4u ? "BC4U" : "BC5U", 4);
  } else {
    cats_dds__put(b + 80, 0x41);
    cats_dds__put(b + 88, 32);
    cats_dds__put(b + 92, 0xff0000);
    cats_dds__put(b + 96, 0xff00);
    cats_dds__put(b + 100, 0xff);
    cats_dds__put(b + 104, 0xff000000u);
  }
  if (!fmt) {
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
        const uint8_t *p = rgba + (size_t)y * stride + 4u * x;
        uint8_t *q = b + 128u+((size_t)y * w + x) * 4u;
        q[0] = p[2];
        q[1] = p[1];
        q[2] = p[0];
        q[3] = p[3];
      }
  } else for (unsigned by = 0; by < bh; by++)for (unsigned bx = 0; bx < bw; bx++) {
        uint8_t p[16][4],*q = b + header + ((size_t)by * bw + bx) * bs;
        for (unsigned k = 0; k < 16; k++) {
          unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
          if (x >= w)x = w - 1u;
          if (y >= h)y = h - 1u;
          memcpy(p[k], rgba + (size_t)y * stride + 4u * x, 4);
        }
        if (fmt == 2u) {
          for (unsigned k = 0; k < 16; k++)q[k / 2u] |= (uint8_t)(((p[k][3] * 15u+127u) / 255u) << (4u * (k % 2u)));
        }
        if (fmt >= 6u) {
          if (fmt == 8u) {
            if (cats_bc7_encode_block_v1712((const uint8_t (*)[4])p, 255u, q, NULL)) {
              free(b);
              return -1;
            }
          } else if (fmt == 7u)cats_dds__bc7_best((const uint8_t (*)[4])p, q);
          else cats_dds__bc7_encode((const uint8_t (*)[4])p, q);
          continue;
        }
        if (fmt >= 4u) {
          cats_dds__alpha_encode((const uint8_t (*)[4])p, q, 0);
          if (fmt == 5u)cats_dds__alpha_encode((const uint8_t (*)[4])p, q + 8u, 1);
          continue;
        }
        if (fmt == 3u)cats_dds__alpha_encode((const uint8_t (*)[4])p, q, 3);
        cats_dds__color_encode((const uint8_t (*)[4])p, q + (fmt == 1u ? 0u : 8u), fmt);
      }
  *output = b;
  *size = n + header;
  return 0;
}
/* DX10 header for the existing six UNORM payload formats. RGBA input,
 * BGRA8 (87) or BC1..5 (71,74,77,80,83). Stored samples are unchanged. */
static inline int cats_dds_encode_dx10(const uint8_t *rgba, size_t count, unsigned w, unsigned h, size_t stride, unsigned fmt, uint8_t **output, size_t *size)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (!output || !size || fmt > 8u)return -1;
  if (fmt >= 6u)return cats_dds_encode(rgba, count, w, h, stride, fmt, output, size);
  static const unsigned dxgi[6] = {87u, 71u, 74u, 77u, 80u, 83u};
  uint8_t *legacy = NULL;
  size_t n = 0;
  int rc = cats_dds_encode(rgba, count, w, h, stride, fmt, &legacy, &n);
  if (rc)return rc;
  uint8_t *b = (uint8_t*)realloc(legacy, n + 20u);
  if (!b) {
    free(legacy);
    return -2;
  }
  memmove(b + 148u, b + 128u, n - 128u);
  memset(b + 80u, 0, 28u);
  cats_dds__put(b + 80u, 4u);
  memcpy(b + 84u, "DX10", 4);
  memset(b + 128u, 0, 20u);
  cats_dds__put(b + 128u, dxgi[fmt]);
  cats_dds__put(b + 132u, 3u);
  cats_dds__put(b + 140u, 1u);
  *output = b;
  *size = n + 20u;
  return 0;
}
static inline int cats_dds_decode(const uint8_t *b, size_t n, uint8_t **output, unsigned *width, unsigned *height)
{
  if (output) * output = NULL;
  if (width) * width = 0;
  if (height) * height = 0;
  if (!b || !output || !width || !height || n < 128u || memcmp(b, "DDS ", 4) || cats_dds__get(b + 4) != 124u || cats_dds__get(b + 76) != 32u)return -1;
  unsigned w = cats_dds__get(b + 16), h = cats_dds__get(b + 12), fmt = 0, flags = cats_dds__get(b + 80);
  size_t pitch = (size_t)w * 4u, offset = 128u;
  unsigned rgba_order = 0u, has_alpha = cats_dds__get(b + 104) != 0u;
  if (!cats_dds__shape(w, h))return -1;
  if (cats_dds__get(b + 112) || cats_dds__get(b + 24) > 1u || cats_dds__get(b + 28) > 1u)return -3;
  if ((flags & 4u) && !memcmp(b + 84, "DX10", 4)) {
    if (n < 148u)return -1;
    if (cats_dds__get(b + 132) != 3u || cats_dds__get(b + 136) || cats_dds__get(b + 140) != 1u)return -3;
    unsigned dxgi = cats_dds__get(b + 128), alpha_mode = cats_dds__get(b + 144);
    if (alpha_mode > 4u || alpha_mode == 2u || alpha_mode == 4u)return -3; /* no premultiplied/custom interpretation */
    offset = 148u;
    switch (dxgi) {
    case 28u:
    case 29u:
      rgba_order = 1u;
      has_alpha = 1u;
      break;
    case 87u:
    case 91u:
      has_alpha = 1u;
      break;
    case 88u:
    case 93u:
      has_alpha = 0u;
      break;
    case 71u:
    case 72u:
      fmt = 1u;
      break;
    case 74u:
    case 75u:
      fmt = 2u;
      break;
    case 77u:
    case 78u:
      fmt = 3u;
      break;
    case 80u:
      fmt = 4u;
      break;
    case 83u:
      fmt = 5u;
      break;
    case 98u:
    case 99u:
      fmt = 6u;
      break;
    default:
      return -3;
    }
    if (!fmt && (cats_dds__get(b + 8) & 8u)) {
      pitch = cats_dds__get(b + 20);
      if (pitch < (size_t)w * 4u)return -1;
    }
  } else if (flags & 4u) {
    if (!memcmp(b + 84, "DXT1", 4))fmt = 1;
    else if (!memcmp(b + 84, "DXT3", 4))fmt = 2;
    else if (!memcmp(b + 84, "DXT5", 4))fmt = 3;
    else if (!memcmp(b + 84, "BC4U", 4) || !memcmp(b + 84, "ATI1", 4))fmt = 4;
    else if (!memcmp(b + 84, "BC5U", 4) || !memcmp(b + 84, "ATI2", 4))fmt = 5;
    else return -3;
  } else if ((flags & 0x40u) && cats_dds__get(b + 88) == 32u && cats_dds__get(b + 92) == 0xff0000u && cats_dds__get(b + 96) == 0xff00u && cats_dds__get(b + 100) == 0xffu && (cats_dds__get(b + 104) == 0xff000000u || cats_dds__get(b + 104) == 0u)) {
    if (cats_dds__get(b + 8) & 8u) {
      pitch = cats_dds__get(b + 20);
      if (pitch < (size_t)w * 4u)return -1;
    }
  } else return -3;
  unsigned bw = (w + 3u) / 4u, bh = (h + 3u) / 4u, bs = (fmt == 1u || fmt == 4u) ? 8u : 16u;
  if (fmt ? (size_t)bw * bh * bs > n - offset : pitch > (n - offset) / h)return -1;
  uint8_t *out = (uint8_t*)malloc((size_t)w * h * 4u);
  if (!out)return -2;
  if (!fmt) {
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
        const uint8_t *p = b + offset + (size_t)y * pitch + 4u * x;
        uint8_t *q = out + ((size_t)y * w + x) * 4u;
        q[0] = p[rgba_order ? 0 : 2];
        q[1] = p[1];
        q[2] = p[rgba_order ? 2 : 0];
        q[3] = has_alpha ? p[3] : 255;
      }
  } else for (unsigned by = 0; by < bh; by++)for (unsigned bx = 0; bx < bw; bx++) {
        const uint8_t *p = b + offset + ((size_t)by * bw + bx) * bs;
        if (fmt == 6u) {
          uint8_t block[16][4];
          int rc = cats_dds__bc7_decode(p, block);
          if (rc) {
            free(out);
            return rc;
          }
          for (unsigned k = 0; k < 16; k++) {
            unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
            if (x < w && y < h)memcpy(out + ((size_t)y * w + x) * 4u, block[k], 4u);
          }
          continue;
        }
        if (fmt >= 4u) {
          uint8_t pal[2][8] = {{0}};
          uint64_t code[2] = {0};
          for (unsigned ch = 0; ch < fmt - 3u; ch++) {
            const uint8_t *z = p + 8u * ch;
            cats_dds__alpha_palette(z[0], z[1], pal[ch]);
            for (unsigned j = 0; j < 6; j++)code[ch] |= (uint64_t)z[2 + j] << (8u * j);
          }
          for (unsigned k = 0; k < 16; k++) {
            unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
            if (x >= w || y >= h)continue;
            uint8_t *q = out + ((size_t)y * w + x) * 4u;
            q[0] = pal[0][(code[0] >> (3u * k)) & 7u];
            q[1] = fmt == 5u ? pal[1][(code[1] >> (3u * k)) & 7u] : 0;
            q[2] = 0;
            q[3] = 255;
          }
          continue;
        }
        const uint8_t *c = p + (fmt == 1u ? 0u : 8u);
        uint32_t ab = cats_dds__get(c), bits = cats_dds__get(c + 4);
        unsigned a = ab & 65535u, z = ab >> 16;
        uint8_t pal[4][4], ap[8];
        uint64_t alpha = 0;
        cats_dds__palette(a, z, fmt != 1u || a > z, pal);
        if (fmt == 3u) {
          cats_dds__alpha_palette(p[0], p[1], ap);
          for (unsigned i = 0; i < 6; i++)alpha |= (uint64_t)p[2 + i] << (8u * i);
        }
        for (unsigned k = 0; k < 16; k++) {
          unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
          if (x >= w || y >= h)continue;
          uint8_t *q = out + ((size_t)y * w + x) * 4u;
          memcpy(q, pal[(bits >> (2u * k)) & 3u], 4);
          if (fmt == 2u)q[3] = (uint8_t)(17u * ((p[k / 2u] >> (4u * (k % 2u))) & 15u));
          else if (fmt == 3u)q[3] = ap[(alpha >> (3u * k)) & 7u];
        }
      }
  *output = out;
  *width = w;
  *height = h;
  return 0;
}
/* v1147: 2D tightly packed mip chains. Input is the base RGBA8 image;
 * lower levels are area-averaged in stored sample space (not linearized
 * sRGB, not normal-map renormalization). levels=0 generates the full chain.
 * Existing single-level encoder/decoder remain unchanged. */
static inline unsigned cats_dds__mip_count(unsigned w, unsigned h)
{
  unsigned n = 1;
  while (w > 1u || h > 1u) {
    w = w > 1u ? w / 2u : 1u;
    h = h > 1u ? h / 2u : 1u;
    ++n;
  }
  return n;
}
static inline size_t cats_dds__mip_bytes(unsigned w, unsigned h, unsigned fmt)
{
  return fmt ? (size_t)((w + 3u) / 4u) * ((h + 3u) / 4u) * ((fmt == 1u || fmt == 4u) ? 8u : 16u) : (size_t)w * h * 4u;
}
static inline int cats_dds_encode_mipmaps(const uint8_t *rgba, size_t count, unsigned w, unsigned h, size_t stride, unsigned fmt, unsigned dx10, unsigned levels, uint8_t **output, size_t *size)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (!output || !size || !rgba || !cats_dds__shape(w, h) || fmt > 8u || dx10 > 1u || (fmt >= 6u && !dx10) || stride < (size_t)w * 4u || (h > 1u && stride > (SIZE_MAX - (size_t)w * 4u) / (h - 1u)) || count < (size_t)(h - 1u) * stride + (size_t)w * 4u)return -1;
  unsigned maxlevels = cats_dds__mip_count(w, h);
  if (!levels)levels = maxlevels;
  if (levels > maxlevels)return -1;
  size_t header = dx10 ? 148u : 128u, total = header;
  unsigned cw = w, ch = h;
  for (unsigned l = 0; l < levels; l++) {
    size_t n = cats_dds__mip_bytes(cw, ch, fmt);
    if (n > SIZE_MAX - total)return -1;
    total += n;
    cw = cw > 1u ? cw / 2u : 1u;
    ch = ch > 1u ? ch / 2u : 1u;
  }
  uint8_t *b = (uint8_t*)malloc(total),*owned = NULL;
  if (!b)return -2;
  const uint8_t *src = rgba;
  size_t srccount = count, srcstride = stride, off = header;
  cw = w;
  ch = h;
  int rc = 0;
  for (unsigned l = 0; l < levels; l++) {
    uint8_t *part = NULL;
    size_t n = 0;
    rc = (dx10 ? cats_dds_encode_dx10 : cats_dds_encode)(src, srccount, cw, ch, srcstride, fmt, &part, &n);
    if (rc) {
      free(part);
      goto fail;
    }
    if (n != header + cats_dds__mip_bytes(cw, ch, fmt)) {
      free(part);
      rc = -1;
      goto fail;
    }
    if (!l)memcpy(b, part, header);
    memcpy(b + off, part + header, n - header);
    off += n - header;
    free(part);
    if (l + 1u == levels)break;
    unsigned nw = cw > 1u ? cw / 2u : 1u, nh = ch > 1u ? ch / 2u : 1u;
    size_t nb = (size_t)nw * nh * 4u;
    uint8_t *small = (uint8_t*)malloc(nb);
    if (!small) {
      rc = -2;
      goto fail;
    }
    for (unsigned y = 0; y < nh; y++)for (unsigned x = 0; x < nw; x++) {
        unsigned x0 = x * cw / nw, x1 = (x + 1u) * cw / nw, y0 = y * ch / nh, y1 = (y + 1u) * ch / nh, area = (x1 - x0) * (y1 - y0), sums[4] = {0};
        for (unsigned yy = y0; yy < y1; yy++)for (unsigned xx = x0; xx < x1; xx++)for (unsigned c = 0; c < 4u; c++)sums[c] += src[(size_t)yy * srcstride + 4u * xx + c];
        for (unsigned c = 0; c < 4u; c++)small[((size_t)y * nw + x) * 4u+c] = (uint8_t)((sums[c] + area / 2u) / area);
      }
    free(owned);
    owned = small;
    src = small;
    srcstride = (size_t)nw * 4u;
    srccount = nb;
    cw = nw;
    ch = nh;
  }
  if (levels > 1u) {
    cats_dds__put(b + 8, cats_dds__get(b + 8) | 0x20000u);
    cats_dds__put(b + 28, levels);
    cats_dds__put(b + 108, cats_dds__get(b + 108) | 0x400008u);
  }
  free(owned);
  *output = b;
  *size = total;
  return 0;
fail: free(owned);
  free(b);
  return rc;
}
/* Decode a selected level of a tightly packed, supported legacy/DX10 2D
 * texture. Validate all declared levels before allocating the selected one. */
static inline int cats_dds_decode_mip_level(const uint8_t *b, size_t n, unsigned level, uint8_t **output, unsigned *width, unsigned *height)
{
  if (output) * output = NULL;
  if (width) * width = 0;
  if (height) * height = 0;
  if (!b || !output || !width || !height || n < 128u || memcmp(b, "DDS ", 4) || cats_dds__get(b + 4) != 124u || cats_dds__get(b + 76) != 32u)return -1;
  unsigned w = cats_dds__get(b + 16), h = cats_dds__get(b + 12), flags = cats_dds__get(b + 80), levels = cats_dds__get(b + 28), fmt = 0;
  size_t header = 128u;
  if (!cats_dds__shape(w, h))return -1;
  if (cats_dds__get(b + 112) || cats_dds__get(b + 24) > 1u)return -3;
  if (!levels)levels = 1u;
  if (levels > cats_dds__mip_count(w, h) || level >= levels)return -1;
  if (levels == 1u)return cats_dds_decode(b, n, output, width, height);
  if ((flags & 4u) && !memcmp(b + 84, "DX10", 4)) {
    if (n < 148u)return -1;
    header = 148u;
    if (cats_dds__get(b + 132) != 3u || cats_dds__get(b + 136) || cats_dds__get(b + 140) != 1u)return -3;
    switch (cats_dds__get(b + 128)) {
    case 28u:
    case 29u:
    case 87u:
    case 88u:
    case 91u:
    case 93u:
      break;
    case 71u:
    case 72u:
      fmt = 1;
      break;
    case 74u:
    case 75u:
      fmt = 2;
      break;
    case 77u:
    case 78u:
      fmt = 3;
      break;
    case 80u:
      fmt = 4;
      break;
    case 83u:
      fmt = 5;
      break;
    case 98u:
    case 99u:
      fmt = 6;
      break;
    default:
      return -3;
    }
  } else if (flags & 4u) {
    if (!memcmp(b + 84, "DXT1", 4))fmt = 1;
    else if (!memcmp(b + 84, "DXT3", 4))fmt = 2;
    else if (!memcmp(b + 84, "DXT5", 4))fmt = 3;
    else if (!memcmp(b + 84, "BC4U", 4) || !memcmp(b + 84, "ATI1", 4))fmt = 4;
    else if (!memcmp(b + 84, "BC5U", 4) || !memcmp(b + 84, "ATI2", 4))fmt = 5;
    else return -3;
  } else if (!(flags & 0x40u) || cats_dds__get(b + 88) != 32u)return -3;
  if (!fmt && (cats_dds__get(b + 8) & 8u) && cats_dds__get(b + 20) != w * 4u)return -3;
  size_t off = header, chosen = 0, bytes = 0;
  unsigned cw = w, ch = h, sw = 0, sh = 0;
  for (unsigned l = 0; l < levels; l++) {
    size_t k = cats_dds__mip_bytes(cw, ch, fmt);
    if (k > n - off)return -1;
    if (l == level) {
      chosen = off;
      bytes = k;
      sw = cw;
      sh = ch;
    }
    off += k;
    cw = cw > 1u ? cw / 2u : 1u;
    ch = ch > 1u ? ch / 2u : 1u;
  }
  if (bytes > SIZE_MAX - header)return -1;
  uint8_t *part = (uint8_t*)malloc(header + bytes);
  if (!part)return -2;
  memcpy(part, b, header);
  memcpy(part + header, b + chosen, bytes);
  cats_dds__put(part + 8, cats_dds__get(part + 8) & ~0x20000u);
  cats_dds__put(part + 12, sh);
  cats_dds__put(part + 16, sw);
  cats_dds__put(part + 20, fmt ? (uint32_t)bytes : sw * 4u);
  cats_dds__put(part + 28, 0u);
  cats_dds__put(part + 108, 0x1000u);
  int rc = cats_dds_decode(part, header + bytes, output, width, height);
  free(part);
  return rc;
}
/* v1709: BC6H (Khronos ARB_texture_compression_bptc Tables MF/F/P2/A2).
 * Encode/decode all 14 defined modes; quality 3 searches transformed
 * two-subset modes 1..9 as well. Input is tightly packed little-endian
 * IEEE binary16 RGB. No floating-point SDK, GPU or codec dependency. */
typedef struct {
  unsigned code, ep, db[3], count, split, delta;
  uint16_t fields[24];
} cats_bc6h_mode_v1709;
static const cats_bc6h_mode_v1709 cats_bc6h_modes_v1709[14] = {
  {0, 10, {5, 5, 5}, 19, 1, 1, {0x47, 0x48, 0x4b, 0x900, 0x901, 0x902, 0x403, 0x4a, 0x307, 0x404, 0xb, 0x30a, 0x405, 0x1b, 0x308, 0x406, 0x2b, 0x409, 0x3b}},
  {1, 7, {6, 6, 6}, 23, 1, 1, {0x57, 0x4a, 0x5a, 0x600, 0xb, 0x1b, 0x48, 0x601, 0x58, 0x2b, 0x47, 0x602, 0x3b, 0x5b, 0x4b, 0x503, 0x307, 0x504, 0x30a, 0x505, 0x308, 0x506, 0x509}},
  {2, 11, {5, 4, 4}, 18, 1, 1, {0x900, 0x901, 0x902, 0x403, 0xa0, 0x307, 0x304, 0xa1, 0xb, 0x30a, 0x305, 0xa2, 0x1b, 0x308, 0x406, 0x2b, 0x409, 0x3b}},
  {6, 11, {4, 5, 4}, 20, 1, 1, {0x900, 0x901, 0x902, 0x303, 0xa0, 0x4a, 0x307, 0x404, 0xa1, 0x30a, 0x305, 0xa2, 0x1b, 0x308, 0x306, 0xb, 0x2b, 0x309, 0x47, 0x3b}},
  {10, 11, {4, 4, 5}, 20, 1, 1, {0x900, 0x901, 0x902, 0x303, 0xa0, 0x48, 0x307, 0x304, 0xa1, 0xb, 0x30a, 0x405, 0xa2, 0x308, 0x306, 0x1b, 0x2b, 0x309, 0x4b, 0x3b}},
  {14, 9, {5, 5, 5}, 19, 1, 1, {0x800, 0x48, 0x801, 0x47, 0x802, 0x4b, 0x403, 0x4a, 0x307, 0x404, 0xb, 0x30a, 0x405, 0x1b, 0x308, 0x406, 0x2b, 0x409, 0x3b}},
  {18, 8, {6, 5, 5}, 19, 1, 1, {0x700, 0x4a, 0x48, 0x701, 0x2b, 0x47, 0x702, 0x3b, 0x4b, 0x503, 0x307, 0x404, 0xb, 0x30a, 0x405, 0x1b, 0x308, 0x506, 0x509}},
  {22, 8, {5, 6, 5}, 21, 1, 1, {0x700, 0xb, 0x48, 0x701, 0x57, 0x47, 0x702, 0x5a, 0x4b, 0x403, 0x4a, 0x307, 0x504, 0x30a, 0x405, 0x1b, 0x308, 0x406, 0x2b, 0x409, 0x3b}},
  {26, 8, {5, 5, 6}, 21, 1, 1, {0x700, 0x1b, 0x48, 0x701, 0x58, 0x47, 0x702, 0x5b, 0x4b, 0x403, 0x4a, 0x307, 0x404, 0xb, 0x30a, 0x505, 0x308, 0x406, 0x2b, 0x409, 0x3b}},
  {30, 6, {6, 6, 6}, 23, 1, 0, {0x500, 0x4a, 0xb, 0x1b, 0x48, 0x501, 0x57, 0x58, 0x2b, 0x47, 0x502, 0x5a, 0x3b, 0x5b, 0x4b, 0x503, 0x307, 0x504, 0x30a, 0x505, 0x308, 0x506, 0x509}},
  {3, 10, {10, 10, 10}, 6, 0, 0, {0x900, 0x901, 0x902, 0x903, 0x904, 0x905}},
  {7, 11, {9, 9, 9}, 9, 0, 1, {0x900, 0x901, 0x902, 0x803, 0xa0, 0x804, 0xa1, 0x805, 0xa2}},
  {11, 12, {8, 8, 8}, 9, 0, 1, {0x900, 0x901, 0x902, 0x703, 0x11a0, 0x704, 0x11a1, 0x705, 0x11a2}},
  {15, 16, {4, 4, 4}, 9, 0, 1, {0x900, 0x901, 0x902, 0x303, 0x15a0, 0x304, 0x15a1, 0x305, 0x15a2}},
};
static const uint16_t cats_bc6h_partition_v1709[32] = {0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000, 0xf710, 0x8e, 0x7100, 0x8ce, 0x8c, 0x7310, 0x3100, 0x8cce, 0x88c, 0x3110, 0x6666, 0x366c, 0x17e8, 0xff0, 0x718e, 0x399c};
static const uint8_t cats_bc6h_anchor_v1709[32] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2};
static inline int cats_bc6h_sign_v1709(unsigned x, unsigned b)
{
  return (int)x - ((x & (1u << (b - 1u))) ? (int)(1u << b) : 0);
}
static inline unsigned cats_bc6h_reverse_v1709(unsigned v, unsigned n)
{
  unsigned r = 0;
  while (n--) {
    r = (r << 1u) | (v & 1u);
    v >>= 1u;
  }
  return r;
}
static inline int cats_bc6h_unquant_v1709(int x, unsigned p, unsigned sg)
{
  if (!sg) {
    if (p >= 15u || !x)return x;
    if (x == (int)((1u << p) -1u))return 65535;
    return (int)(((unsigned)x * 65536u+32768u) >> p);
  }
  if (p == 16u || !x)return x;
  unsigned a = (unsigned)abs(x);
  int v = a >= ((1u << (p - 1u)) - 1u) ? 32767:(int)((a*32768u+16384u)>>(p - 1u));
  return x < 0 ? -v : v;
}
static inline uint16_t cats_bc6h_finish_v1709(int x, unsigned sg)
{
  unsigned a = (unsigned)abs(x) * 31u >> (sg ? 5u : 6u);
  return (uint16_t)(a | (x < 0 ? 32768u : 0u));
}
static inline int cats_bc6h_interp_v1709(int a, int b, unsigned w)
{
  int t = a * (int)(64u-w) + b * (int)w + 32;
  return t >= 0 ? t / 64 : -((-t + 63) / 64);
}
static inline int cats_bc6h_code_v1709(uint16_t x)
{
  return x & 32768u ? -(int)(x & 32767u) : (int)x;
}
static inline unsigned cats_bc6h_weight_v1709(unsigned i, unsigned split)
{
  static const uint8_t w[8] = {0, 9, 18, 27, 37, 46, 55, 64};
  return split ? w[i] : cats_dds__bc7_weight(i);
}
static inline void cats_bc6h_fields_v1709(const cats_bc6h_mode_v1709 *m, const uint8_t *block, unsigned raw[12], unsigned *pos)
{
  for (unsigned j = 0; j < m->count; j++) {
    unsigned f = m->fields[j], n = ((f >> 8) & 15u) +1u, v = cats_dds__bc7_get(block, pos, n);
    if (f & 4096u)v = cats_bc6h_reverse_v1709(v, n);
    raw[f & 15u] |= v << ((f>>4) & 15u);
  }
}
static inline void cats_bc6h_write_v1709(const cats_bc6h_mode_v1709 *m, const int ep[12], unsigned part, const unsigned ix[16], uint8_t *out)
{
  unsigned raw[12] = {0}, pos = 0, mask = (1u << m->ep) -1u;
  for (unsigned e = 0; e < (m->split ? 4u : 2u); e++)for (unsigned c = 0; c < 3u; c++) {
      unsigned j = 3u * e + c;
      raw[j] = (unsigned)(e && m->delta ? ep[j] - ep[c] : ep[j]) & (e && m->delta ? (1u << m->db[c]) - 1u : mask);
    }
  memset(out, 0, 16);
  cats_dds__bc7_put(out, &pos, m->code, m->code < 2u ? 2u : 5u);
  for (unsigned j = 0; j < m->count; j++) {
    unsigned f = m->fields[j], n = ((f >> 8) & 15u) +1u, v = (raw[f & 15u] >> ((f >> 4) & 15u)) & ((1u << n) -1u);
    if (f & 4096u)v = cats_bc6h_reverse_v1709(v, n);
    cats_dds__bc7_put(out, &pos, v, n);
  }
  if (m->split)cats_dds__bc7_put(out, &pos, part, 5u);
  for (unsigned k = 0; k < 16u; k++)cats_dds__bc7_put(out, &pos, ix[k], (m->split ? 3u : 4u) - (k == 0u || (m->split && k == cats_bc6h_anchor_v1709[part])));
}
/* Public block decoder: reserved encodings decode to black as required. */
static inline int cats_bc6h_decode_block_v1709(const uint8_t *block, unsigned sg, uint16_t rgb[16][3])
{
  if (!block || !rgb || sg > 1u)return -1;
  unsigned pos = 0, code = cats_dds__bc7_get(block, &pos, 2u), raw[12] = {0};
  if (code >= 2u)code |= cats_dds__bc7_get(block, &pos, 3u) << 2u;
  const cats_bc6h_mode_v1709 *m = NULL;
  for (unsigned j = 0; j < 14u; j++)if (cats_bc6h_modes_v1709[j].code == code) {
      m = &cats_bc6h_modes_v1709[j];
      break;
    }
  if (!m) {
    memset(rgb, 0, 96u);
    return 0;
  }
  cats_bc6h_fields_v1709(m, block, raw, &pos);
  int ep[12];
  unsigned mask = (1u << m->ep) -1u;
  for (unsigned e = 0; e < (m->split ? 4u : 2u); e++)for (unsigned c = 0; c < 3u; c++) {
      unsigned j = e * 3u+c, v = raw[j];
      if (e && m->delta)v = (raw[c] + (unsigned)cats_bc6h_sign_v1709(v, m->db[c]))&mask;
      ep[j] = cats_bc6h_unquant_v1709(sg ? cats_bc6h_sign_v1709(v, m->ep) : (int)v, m->ep, sg);
    }
  unsigned part = m->split ? cats_dds__bc7_get(block, &pos, 5u) : 0u;
  for (unsigned k = 0; k < 16u; k++) {
    unsigned e = m->split ? ((cats_bc6h_partition_v1709[part] >> k) & 1u) * 6u : 0u, ix = cats_dds__bc7_get(block, &pos, (m->split ? 3u : 4u) - (k == 0u || (m->split && k == cats_bc6h_anchor_v1709[part]))), w = cats_bc6h_weight_v1709(ix, m->split);
    for (unsigned c = 0; c < 3u; c++)rgb[k][c] = cats_bc6h_finish_v1709(cats_bc6h_interp_v1709(ep[e + c], ep[e + 3u+c], w), sg);
  }
  return pos == 128u ? 0 : -1;
}
/* Sanitize IEEE half input: NaN -> zero, infinities -> finite extrema,
 * unsigned negatives -> zero, signed zero canonicalized. */
static inline int cats_bc6h_sanitize_v1709(uint16_t v, unsigned sg)
{
  unsigned a = v & 32767u;
  if (a > 31744u || (!sg && (v & 32768u)))return 0;
  if (a > 31743u)a = 31743u;
  return v & 32768u ? -(int)a : (int)a;
}
static inline int cats_bc6h_epcode_v1709(int x, unsigned p, unsigned sg)
{
  return cats_bc6h_code_v1709(cats_bc6h_finish_v1709(cats_bc6h_unquant_v1709(x, p, sg), sg));
}
static inline int cats_bc6h_quant_v1709(double v, unsigned p, unsigned sg)
{
  int hi = sg ? (int)((1u << (p - 1u)) - 1u) : (int)((1u << p) -1u), lo = sg ? -hi : 0;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (cats_bc6h_epcode_v1709(mid, p, sg) < v)lo = mid + 1;
    else hi = mid;
  }
  if (lo > (sg ? -(int)((1u << (p - 1u)) - 1u) : 0) && v - cats_bc6h_epcode_v1709(lo - 1, p, sg) <= cats_bc6h_epcode_v1709(lo, p, sg) - v)return lo - 1;
  return lo;
}
static inline uint64_t cats_bc6h_eval_v1709(const int src[16][3], const int ep[6], unsigned p, unsigned sg, unsigned split, unsigned mask, unsigned anchor, unsigned ix[16])
{
  int pal[16][3];
  unsigned n = split ? 8u : 16u;
  uint64_t total = 0;
  for (unsigned c = 0; c < 3u; c++) {
    int a = cats_bc6h_unquant_v1709(ep[c], p, sg), b = cats_bc6h_unquant_v1709(ep[c + 3u], p, sg);
    for (unsigned k = 0; k < n; k++)pal[k][c] = cats_bc6h_code_v1709(cats_bc6h_finish_v1709(cats_bc6h_interp_v1709(a, b, cats_bc6h_weight_v1709(k, split)), sg));
  }
  for (unsigned k = 0; k < 16u; k++)if ((mask >> k) & 1u) {
      uint64_t best = UINT64_MAX;
      unsigned lim = k == anchor ? n / 2u : n;
      for (unsigned j = 0; j < lim; j++) {
        uint64_t err = 0;
        for (unsigned c = 0; c < 3u; c++) {
          int64_t d = (int64_t)src[k][c] - pal[j][c];
          err += (uint64_t)(d * d);
        }
        if (err < best) {
          best = err;
          ix[k] = j;
        }
      }
      total += best;
    }
  return total;
}
/* Fit endpoints in signed half-code space, not linear-light SSE. Search both
 * endpoint orders, retain the exact decoded-code error winner. Delta modes
 * clamp the second endpoint to representable signed differences. */
static inline uint64_t cats_bc6h_fit_v1709(const int src[16][3], const cats_bc6h_mode_v1709 *m, unsigned sg, unsigned mask, unsigned anchor, unsigned seeds, unsigned iters, int dst[6], unsigned indices[16])
{
  int lo[3] = {32767, 32767, 32767}, hi[3] = {-32767, -32767, -32767};
  unsigned fa = anchor, fb = anchor;
  uint64_t far = 0, best = UINT64_MAX;
  for (unsigned i = 0; i < 16u; i++)if ((mask >> i) & 1u) {
      for (unsigned c = 0; c < 3u; c++) {
        if (src[i][c] < lo[c])lo[c] = src[i][c];
        if (src[i][c] > hi[c])hi[c] = src[i][c];
      }
      if (seeds > 1u)for (unsigned j = 0; j < i; j++)if ((mask >> j) & 1u) {
            uint64_t err = 0;
            for (unsigned c = 0; c < 3u; c++) {
              int64_t d = (int64_t)src[i][c] - src[j][c];
              err += (uint64_t)(d * d);
            }
            if (err > far) {
              far = err;
              fa = i;
              fb = j;
            }
          }
    }
  unsigned constant = 1;
  for (unsigned c = 0; c < 3u; c++)if (lo[c] != hi[c])constant = 0;
  for (unsigned seed = 0; seed < (constant ? 1u : seeds); seed++)for (unsigned flip = 0; flip < (constant ? 1u : 2u); flip++) {
      double v[6];
      for (unsigned c = 0; c < 3u; c++) {
        v[c] = seed ? src[flip ? fb : fa][c] : flip ? hi[c] : lo[c];
        v[c + 3u] = seed ? src[flip ? fa : fb][c] : flip ? lo[c] : hi[c];
      }
      for (unsigned it = 0; it < (constant ? 1u : iters); it++) {
        int ep[6];
        unsigned ix[16] = {0};
        for (unsigned c = 0; c < 3u; c++) {
          ep[c] = cats_bc6h_quant_v1709(v[c], m->ep, sg);
          ep[c + 3u] = cats_bc6h_quant_v1709(v[c + 3u], m->ep, sg);
          if (m->delta) {
            int d = ep[c + 3u] - ep[c], l = -(int)(1u << (m->db[c] - 1u)), h = -l - 1;
            if (d < l)d = l;
            if (d > h)d = h;
            ep[c + 3u] = ep[c] + d;
          }
        }
        uint64_t cost = cats_bc6h_eval_v1709(src, ep, m->ep, sg, m->split, mask, anchor, ix);
        if (cost < best) {
          best = cost;
          memcpy(dst, ep, 6u * sizeof(int));
          for (unsigned k = 0; k < 16u; k++)if ((mask >> k) & 1u)indices[k] = ix[k];
        }
        if (!cost)return 0;
        if (it + 1u == iters)break;
        double aa = 0, ab = 0, bb = 0, ap[3] = {0}, bp[3] = {0};
        for (unsigned k = 0; k < 16u; k++)if ((mask >> k) & 1u) {
            double b = cats_bc6h_weight_v1709(ix[k], m->split) / 64.0, a = 1.0 - b;
            aa += a * a;
            ab += a * b;
            bb += b * b;
            for (unsigned c = 0; c < 3u; c++) {
              ap[c] += a * src[k][c];
              bp[c] += b * src[k][c];
            }
          }
        double det = aa * bb - ab * ab;
        if (det < 1e-9)break;
        for (unsigned c = 0; c < 3u; c++) {
          v[c] = (bb * ap[c] - ab * bp[c]) / det;
          v[c + 3u] = (aa * bp[c] - ab * ap[c]) / det;
        }
      }
    }
  return best;
}
/* v1713: transformed two-subset endpoint fitting. For each component solve
 * a convex integer projection onto the common-base signed-delta constraints.
 * Non-wrapping deltas are a legal subset of modular BC6H endpoint coding.
 * All candidates are evaluated using the normative decoded half-code SSE. */
static inline int cats_bc6h_clamp1713(int x, int lo, int hi)
{
  return x < lo ? lo : x > hi ? hi : x;
}
static inline uint64_t cats_bc6h_projection_cost1713(const int q[4], int b, int dl, int dh, unsigned bias)
{
  int64_t d = (int64_t)b - q[0];
  uint64_t cost = (uint64_t)(d * d) * bias;
  for (unsigned i = 1; i < 4u; i++) {
    d = (int64_t)cats_bc6h_clamp1713(q[i], b + dl, b + dh) - q[i];
    cost += (uint64_t)(d * d);
  }
  return cost;
}
static inline void cats_bc6h_project1713(const cats_bc6h_mode_v1709 *m, unsigned sg, const double v[12], unsigned bias, int ep[12])
{
  int high = sg ? (int)((1u << (m->ep - 1u)) - 1u) : (int)((1u << m->ep) -1u), low = sg ? -high : 0;
  for (unsigned c = 0; c < 3u; c++) {
    int q[4], dl = -(int)(1u << (m->db[c] - 1u)), dh = -dl - 1, lo = low, hi = high;
    for (unsigned i = 0; i < 4u; i++)q[i] = cats_bc6h_quant_v1709(v[3u * i + c], m->ep, sg);
    while (lo < hi) {
      int mid = lo + (hi - lo) / 2;
      if (cats_bc6h_projection_cost1713(q, mid, dl, dh, bias) <= cats_bc6h_projection_cost1713(q, mid + 1, dl, dh, bias))hi = mid;
      else lo = mid + 1;
    }
    ep[c] = lo;
    for (unsigned i = 1; i < 4u; i++)ep[3u * i + c] = cats_bc6h_clamp1713(q[i], lo + dl, lo + dh);
  }
}
static inline void cats_bc6h_refit1713(const int src[16][3], unsigned mask, const unsigned ix[16], double v[6])
{
  double aa = 0, ab = 0, bb = 0, ap[3] = {0}, bp[3] = {0};
  for (unsigned k = 0; k < 16u; k++)if ((mask >> k) & 1u) {
      double b = cats_bc6h_weight_v1709(ix[k], 1u) / 64.0, a = 1.0 - b;
      aa += a * a;
      ab += a * b;
      bb += b * b;
      for (unsigned c = 0; c < 3u; c++) {
        ap[c] += a * src[k][c];
        bp[c] += b * src[k][c];
      }
    }
  double det = aa * bb - ab * ab;
  if (det > 1e-9)for (unsigned c = 0; c < 3u; c++) {
      v[c] = (bb * ap[c] - ab * bp[c]) / det;
      v[c + 3u] = (aa * bp[c] - ab * ap[c]) / det;
    }
}
static inline uint64_t cats_bc6h_fit_split1713(const int src[16][3], const cats_bc6h_mode_v1709 *m, unsigned sg, unsigned part, int ep[12], unsigned ix[16])
{
  unsigned mask = cats_bc6h_partition_v1709[part], anchor = cats_bc6h_anchor_v1709[part], tempix[16] = {0};
  int init[12];
  cats_bc6h_mode_v1709 independent = *m;
  independent.delta = 0;
  uint64_t a = cats_bc6h_fit_v1709(src, &independent, sg, mask ^ 65535u, 0u, 1u, 2u, init, tempix), b = cats_bc6h_fit_v1709(src, &independent, sg, mask, anchor, 1u, 2u, init + 6u, tempix);
  if (!m->delta) {
    memcpy(ep, init, sizeof(init));
    memcpy(ix, tempix, sizeof(tempix));
    return a + b;
  }
  uint64_t best = UINT64_MAX;
  /* Both orientations of subset zero affect the common base. Try both, and
   * two base weights; then refit from the actual anchor-limited indices. */
  for (unsigned flip = 0; flip < 2u; flip++)for (unsigned bias = 1; bias <= 3u; bias += 2u) {
      double v[12];
      for (unsigned j = 0; j < 12u; j++)v[j] = cats_bc6h_epcode_v1709(init[(flip && j < 6u) ? (j + 3u) % 6u : j], m->ep, sg);
      for (unsigned it = 0; it < 3u; it++) {
        int cand[12];
        unsigned indices[16] = {0};
        cats_bc6h_project1713(m, sg, v, bias, cand);
        uint64_t err = cats_bc6h_eval_v1709(src, cand, m->ep, sg, 1u, mask ^ 65535u, 0u, indices) + cats_bc6h_eval_v1709(src, cand + 6u, m->ep, sg, 1u, mask, anchor, indices);
        if (err < best) {
          best = err;
          memcpy(ep, cand, sizeof(cand));
          memcpy(ix, indices, sizeof(indices));
        }
        if (!best)return 0;
        if (it < 2u) {
          for (unsigned j = 0; j < 12u; j++)v[j] = cats_bc6h_epcode_v1709(cand[j], m->ep, sg);
          cats_bc6h_refit1713(src, mask ^ 65535u, indices, v);
          cats_bc6h_refit1713(src, mask, indices, v + 6u);
        }
      }
    }
  return best;
}
static inline uint64_t cats_bc6h_candidate1713(const int src[16][3], unsigned sg, unsigned mode, unsigned part, uint8_t out[16])
{
  const cats_bc6h_mode_v1709 *m = &cats_bc6h_modes_v1709[mode];
  int ep[12] = {0};
  unsigned ix[16] = {0};
  uint64_t cost = m->split ? cats_bc6h_fit_split1713(src, m, sg, part, ep, ix) : cats_bc6h_fit_v1709(src, m, sg, 65535u, 0u, 2u, 3u, ep, ix);
  cats_bc6h_write_v1709(m, ep, part, ix, out);
  return cost;
}
/* Public exact-mode/partition encoder: standard one-based mode numbers 1..14.
 * Single-subset modes require partition=0. Failure does not touch output. */
static inline int cats_bc6h_encode_mode_v1713(const uint16_t rgb[16][3], unsigned sg, unsigned mode, unsigned part, uint8_t out[16])
{
  if (!rgb || !out || sg > 1u || mode < 1u || mode > 14u || part >= 32u || (mode > 10u && part))return -1;
  int src[16][3];
  for (unsigned k = 0; k < 16u; k++)for (unsigned c = 0; c < 3u; c++)src[k][c] = cats_bc6h_sanitize_v1709(rgb[k][c], sg);
  (void)cats_bc6h_candidate1713((const int (*)[3])src, sg, mode - 1u, part, out);
  return 0;
}
/* quality 0: mode 11; quality 1: modes 11..14; quality 2: also all
 * 32 partitions of explicit mode 10; quality 3: transformed modes 1..9.
 * Quality levels retain prior candidates. */
static inline int cats_bc6h_encode_block_v1709(const uint16_t rgb[16][3], unsigned sg, unsigned quality, uint8_t *out)
{
  if (!rgb || !out || sg > 1u || quality > 3u)return -1;
  int src[16][3];
  unsigned constant = 1;
  for (unsigned k = 0; k < 16u; k++)for (unsigned c = 0; c < 3u; c++) {
      src[k][c] = cats_bc6h_sanitize_v1709(rgb[k][c], sg);
      if (src[k][c] != src[0][c])constant = 0;
    }
  uint64_t best = UINT64_MAX;
  for (unsigned mi = 10u; mi < (quality ? 14u : 11u); mi++) {
    const cats_bc6h_mode_v1709 *m = &cats_bc6h_modes_v1709[mi];
    int ep[12] = {0};
    unsigned ix[16] = {0};
    uint64_t cost = cats_bc6h_fit_v1709((const int (*)[3])src, m, sg, 65535u, 0u, 2u, 3u, ep, ix);
    if (cost < best) {
      best = cost;
      cats_bc6h_write_v1709(m, ep, 0, ix, out);
    }
    if (!best)return 0;
  }
  if (quality >= 2u && !constant)for (unsigned p = 0; p < 32u; p++) {
      const cats_bc6h_mode_v1709 *m = &cats_bc6h_modes_v1709[9];
      int ep[12] = {0};
      unsigned ix[16] = {0}, mask = cats_bc6h_partition_v1709[p];
      uint64_t a = cats_bc6h_fit_v1709((const int (*)[3])src, m, sg, mask ^ 65535u, 0u, 1u, 2u, ep, ix), b = cats_bc6h_fit_v1709((const int (*)[3])src, m, sg, mask, cats_bc6h_anchor_v1709[p], 1u, 2u, ep + 6u, ix);
      if (a + b < best) {
        best = a + b;
        cats_bc6h_write_v1709(m, ep, p, ix, out);
      }
      if (!best)break;
    }
  if (quality == 3u && best)for (unsigned mi = 0; mi < 9u && best; mi++)for (unsigned p = 0; p < (constant ? 1u : 32u) && best; p++) {
        uint8_t cand[16];
        uint64_t cost = cats_bc6h_candidate1713((const int (*)[3])src, sg, mi, p, cand);
        if (cost < best) {
          best = cost;
          memcpy(out, cand, 16u);
        }
      }
  return 0;
}
static inline size_t cats_bc6h_input_bytes_v1709(unsigned w, unsigned h)
{
  return cats_dds__shape(w, h) && (uint64_t)w * h <= SIZE_MAX / 6u ? (size_t)w * h * 6u : 0u;
}
static inline size_t cats_bc6h_texture_bytes_v1709(unsigned w, unsigned h)
{
  return cats_bc6h_input_bytes_v1709(w, h) ? (size_t)((w + 3u) / 4u) * ((h + 3u) / 4u) * 16u : 0u;
}
static inline int cats_bc6h_encode_v1709(const uint8_t *rgb, size_t n, unsigned w, unsigned h, unsigned sg, unsigned quality, uint8_t **output, size_t *bytes)
{
  size_t need = cats_bc6h_input_bytes_v1709(w, h), tn = cats_bc6h_texture_bytes_v1709(w, h);
  if (!need || !rgb || n != need || sg > 1u || quality > 3u || !output || !bytes)return -1;
  uint8_t *p = (uint8_t*)malloc(tn);
  if (!p)return -2;
  unsigned bw = (w + 3u) / 4u, bh = (h + 3u) / 4u;
  for (unsigned by = 0; by < bh; by++)for (unsigned bx = 0; bx < bw; bx++) {
      uint16_t block[16][3];
      for (unsigned k = 0; k < 16u; k++) {
        unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
        if (x >= w)x = w - 1u;
        if (y >= h)y = h - 1u;
        const uint8_t *q = rgb + ((size_t)y * w + x) * 6u;
        for (unsigned c = 0; c < 3u; c++)block[k][c] = (uint16_t)(q[2u * c] | ((unsigned)q[2u * c + 1u] << 8u));
      }
      cats_bc6h_encode_block_v1709((const uint16_t (*)[3])block, sg, quality, p + ((size_t)by * bw + bx) * 16u);
    }
  *output = p;
  *bytes = tn;
  return 0;
}
static inline int cats_bc6h_decode_v1709(const uint8_t *tex, size_t n, unsigned w, unsigned h, unsigned sg, uint8_t **output, size_t *bytes)
{
  size_t need = cats_bc6h_input_bytes_v1709(w, h), tn = cats_bc6h_texture_bytes_v1709(w, h);
  if (!need || !tex || n != tn || sg > 1u || !output || !bytes)return -1;
  uint8_t *p = (uint8_t*)malloc(need);
  if (!p)return -2;
  unsigned bw = (w + 3u) / 4u, bh = (h + 3u) / 4u;
  for (unsigned by = 0; by < bh; by++)for (unsigned bx = 0; bx < bw; bx++) {
      uint16_t block[16][3];
      int rc = cats_bc6h_decode_block_v1709(tex + ((size_t)by * bw + bx) * 16u, sg, block);
      if (rc) {
        free(p);
        return rc;
      }
      for (unsigned k = 0; k < 16u; k++) {
        unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
        if (x >= w || y >= h)continue;
        uint8_t *q = p + ((size_t)y * w + x) * 6u;
        for (unsigned c = 0; c < 3u; c++) {
          q[2u * c] = (uint8_t)block[k][c];
          q[2u * c + 1u] = (uint8_t)(block[k][c] >> 8u);
        }
      }
    }
  *output = p;
  *bytes = need;
  return 0;
}
/* DDS DX10, DXGI 95 (UF16) or 96 (SF16), a single 2D level. */
static inline int cats_dds_bc6h_encode_v1709(const uint8_t *rgb, size_t n, unsigned w, unsigned h, unsigned sg, unsigned quality, uint8_t **output, size_t *bytes)
{
  if (!output || !bytes)return -1;
  uint8_t *tex = NULL;
  size_t tn = 0;
  int rc = cats_bc6h_encode_v1709(rgb, n, w, h, sg, quality, &tex, &tn);
  if (rc)return rc;
  uint8_t *p = (uint8_t*)calloc(1, 148u+tn);
  if (!p) {
    free(tex);
    return -2;
  }
  memcpy(p, "DDS ", 4);
  cats_dds__put(p + 4, 124);
  cats_dds__put(p + 8, 0x81007u);
  cats_dds__put(p + 12, h);
  cats_dds__put(p + 16, w);
  cats_dds__put(p + 20, (uint32_t)tn);
  cats_dds__put(p + 76, 32);
  cats_dds__put(p + 80, 4);
  memcpy(p + 84, "DX10", 4);
  cats_dds__put(p + 108, 0x1000);
  cats_dds__put(p + 128, 95u+sg);
  cats_dds__put(p + 132, 3);
  cats_dds__put(p + 140, 1);
  memcpy(p + 148u, tex, tn);
  free(tex);
  *output = p;
  *bytes = tn + 148u;
  return 0;
}
static inline int cats_dds_bc6h_decode_v1709(const uint8_t *p, size_t n, uint8_t **output, size_t *bytes, unsigned *w, unsigned *h, unsigned *sg)
{
  if (!p || n < 148u || !output || !bytes || !w || !h || !sg || w == h || w == sg || h == sg || memcmp(p, "DDS ", 4) || cats_dds__get(p + 4) != 124u || cats_dds__get(p + 76) != 32u || !(cats_dds__get(p + 80) & 4u) || memcmp(p + 84, "DX10", 4))return -1;
  unsigned a = cats_dds__get(p + 16), b = cats_dds__get(p + 12), dx = cats_dds__get(p + 128);
  if ((dx != 95u && dx != 96u) || cats_dds__get(p + 132) != 3u || cats_dds__get(p + 136) || cats_dds__get(p + 140) != 1u || cats_dds__get(p + 112) || cats_dds__get(p + 24) > 1u || cats_dds__get(p + 28) > 1u)return -3;
  int rc = cats_bc6h_decode_v1709(p + 148u, n - 148u, a, b, dx - 95u, output, bytes);
  if (!rc) {
    *w = a;
    *h = b;
    *sg = dx - 95u;
  }
  return rc;
}

/* v1708: Hap video shares the DDS BC1/BC3/BC4 block encoders above.
 * References: Vidvox HapVideoDRAFT, Snappy format description, scaled YCoCg-DXT.
 * All memory is caller-owned after success; errors leave public outputs unchanged.
 * Formats: 1 Hap1, 2 Hap5, 3 HapY, 4 HapM, 5 HapA, 6 Hap7. RGBA8 input. v1709: 7/8 HapH BC6U/BC6S, RGB16F LE input/output.
 * Compression: 0 raw, 1 adaptive Snappy, 2 forced Snappy. 1..64 chunks. */
typedef struct {
  unsigned width, height, format, compression, chunks;
} cats_hap_config_v1708;
static inline size_t cats_hap_input_bytes_v1708(const cats_hap_config_v1708 *c)
{
  if (!c || !cats_dds__shape(c->width, c->height) || c->format < 1u || c->format > 8u || c->compression > 2u || !c->chunks || c->chunks > 64u || (!c->compression && c->chunks != 1u))return 0;
  size_t blocks = (size_t)((c->width + 3u) / 4u) * ((c->height + 3u) / 4u);
  return c->chunks <= blocks ? (c->format >= 7u ? cats_bc6h_input_bytes_v1709(c->width, c->height) : (size_t)c->width * c->height * 4u) : 0;
}
static inline unsigned cats_hap__texture(unsigned fmt, unsigned i)
{
  return fmt >= 7u ? fmt - 5u : fmt == 1u ? 11u : fmt == 2u ? 14u : fmt == 5u || i ? 1u : fmt == 6u ? 12u : 15u;
}
static inline size_t cats_hap__texbytes(const cats_hap_config_v1708 *c, unsigned i)
{
  return (size_t)((c->width + 3u) / 4u) * ((c->height + 3u) / 4u) * (cats_hap__texture(c->format, i) == 1u || c->format == 1u ? 8u : 16u);
}
static inline const char *cats_hap_fourcc_v1708(unsigned f)
{
  static const char *const tags[] = {"Hap1", "Hap5", "HapY", "HapM", "HapA", "Hap7", "HapH", "HapH"};
  return f >= 1u && f <= 8u ? tags[f - 1u] : NULL;
}
/* Snappy raw block. Greedy 4-byte hash matching, 64 KiB lookback. */
static inline void cats_hap__literal(uint8_t *out, size_t *p, const uint8_t *s, size_t n)
{
  if (!n)return;
  uint32_t m = (uint32_t)(n - 1u);
  if (n <= 60u)out[(*p)++] = (uint8_t)(m << 2);
  else {
    unsigned bytes = 1;
    for (uint32_t t = m; t > 255u; t >>= 8)bytes++;
    out[(*p)++] = (uint8_t)((59u+bytes) << 2);
    for (unsigned i = 0; i < bytes; i++)out[(*p)++] = (uint8_t)(m >> (8u * i));
  }
  memcpy(out + *p, s, n);
  *p += n;
}
static inline int cats_hap__snappy_encode(const uint8_t *s, size_t n, uint8_t **packet, size_t *size)
{
  if (!s || !n || n > UINT32_MAX || n > (SIZE_MAX - 32u) / 2u)return -1;
  uint8_t *o = (uint8_t*)malloc(n * 2u+32u);
  uint32_t *table = (uint32_t*)calloc(16384u, sizeof(uint32_t));
  if (!o || !table) {
    free(o);
    free(table);
    return -2;
  }
  size_t p = 0, i = 0, start = 0;
  uint32_t z = (uint32_t)n;
  while (z >= 128u) {
    o[p++] = (uint8_t)(z | 128u);
    z >>= 7;
  }
  o[p++] = (uint8_t)z;
  while (n - i >= 4u) {
    unsigned h = (cats_dds__get(s + i) * UINT32_C(2654435761)) >> 18;
    uint32_t last = table[h];
    table[h] = (uint32_t)i + 1u;
    if (!last || i - (size_t)(last - 1u) > 65535u || memcmp(s + i, s + last - 1u, 4)) {
      i++;
      continue;
    }
    size_t j = (size_t)last - 1u, len = 4u, off = i - j;
    while (len < n - i && s[i + len] == s[j + len])len++;
    cats_hap__literal(o, &p, s + start, i - start);
    size_t left = len;
    while (left) {
      unsigned take = left > 64u ? 64u : (unsigned)left;
      if (take >= 4u && take <= 11u && off < 2048u) {
        o[p++] = (uint8_t)(1u | ((take - 4u) << 2)|((off>>8) << 5));
        o[p++] = (uint8_t)off;
      } else {
        o[p++] = (uint8_t)(2u | ((take - 1u) << 2));
        o[p++] = (uint8_t)off;
        o[p++] = (uint8_t)(off >> 8);
      }
      left -= take;
    }
    i += len;
    start = i;
  }
  cats_hap__literal(o, &p, s + start, n - start);
  free(table);
  *packet = o;
  *size = p;
  return 0;
}
/* Decode all four Snappy tags, including long offsets and overlapping copies. */
static inline int cats_hap__snappy_decode(const uint8_t *s, size_t n, uint8_t *o, size_t cap, size_t *used)
{
  size_t p = 0, d = 0;
  uint32_t expected = 0;
  unsigned k = 0;
  for (;;) {
    if (p >= n || k == 5u)return -1;
    unsigned v = s[p++];
    if (k == 4u && (v & 0xf0u))return -1;
    expected |= (uint32_t)(v & 127u) << (7u * k++);
    if (!(v & 128u))break;
  }
  if (expected > cap)return -1;
  while (p < n) {
    unsigned tag = s[p++], type = tag & 3u, len = tag >> 2;
    size_t amount;
    uint32_t off = 0;
    if (!type) {
      uint64_t m = len;
      if (len >= 60u) {
        unsigned b = len - 59u;
        if (b > n - p)return -1;
        m = 0;
        for (unsigned j = 0; j < b; j++)m |= (uint64_t)s[p++] << (8u * j);
      }
      m++;
      if (m > n - p || m > expected - d)return -1;
      amount = (size_t)m;
      memcpy(o + d, s + p, amount);
      p += amount;
      d += amount;
      continue;
    }
    if (type == 1u) {
      if (p >= n)return -1;
      amount = 4u+(len & 7u);
      off = ((uint32_t)(tag & 224u) << 3) | s[p++];
    } else {
      unsigned b = type == 2u ? 2u : 4u;
      if (b > n - p)return -1;
      amount = len + 1u;
      for (unsigned j = 0; j < b; j++)off |= (uint32_t)s[p++] << (8u * j);
    }
    if (!off || off > d || amount > expected - d)return -1;
    for (size_t j = 0; j < amount; j++)o[d + j] = o[d + j - off];
    d += amount;
  }
  if (d != expected)return -1;
  *used = d;
  return 0;
}
/* Section helpers use the mandatory long form for zero or >24-bit size. */
static inline size_t cats_hap__hdrsize(size_t n)
{
  return n && n <= 0xffffffu ? 4u : 8u;
}
static inline size_t cats_hap__header(uint8_t *p, size_t n, unsigned type)
{
  size_t h = cats_hap__hdrsize(n);
  cats_dds__put(p, ((uint32_t)type << 24) | (h == 4u ? (uint32_t)n : 0u));
  if (h == 8u)cats_dds__put(p + 4, (uint32_t)n);
  return h;
}
static inline int cats_hap__section(const uint8_t *p, size_t n, size_t *head, size_t *len, unsigned *type)
{
  if (n < 4u)return -1;
  uint32_t a = cats_dds__get(p);
  *type = a >> 24;
  *len = a & 0xffffffu;
  *head = 4;
  if (!*len) {
    if (n < 8u)return -1;
    *len = cats_dds__get(p + 4);
    *head = 8;
  }
  return *len <= n - *head ? 0 : -1;
}
static inline int cats_hap__wrap(const uint8_t *s, size_t n, unsigned tex, unsigned mode, unsigned chunks, uint8_t **out, size_t *size)
{
  if (!n || n > UINT32_MAX || !chunks || chunks > 64u || chunks > n)return -1;
  uint8_t *z[64] = {NULL};
  size_t lens[64] = {0}, starts[64] = {0};
  uint8_t comp[64] = {0};
  size_t total = 0, body = n;
  unsigned kind = 0xa0u;
  int rc = 0;
  if (mode) {
    for (unsigned i = 0; i < chunks; i++) {
      /* Divide texture bytes into block-aligned chunks. */
      size_t block = tex == 11u || tex == 1u ? 8u : 16u, blocks = n / block, from = (blocks * i / chunks) * block, to = (blocks * (i + 1u) / chunks) * block;
      size_t raw = to - from;
      starts[i] = from;
      if (!raw) {
        rc = -1;
        goto done;
      }
      rc = cats_hap__snappy_encode(s + from, raw, &z[i], &lens[i]);
      if (rc)goto done;
      if (mode == 1u && lens[i] >= raw) {
        free(z[i]);
        z[i] = NULL;
        lens[i] = raw;
        comp[i] = 0x0a;
      } else comp[i] = 0x0b;
      total += lens[i];
    }
    if (chunks == 1u) {
      kind = comp[0] == 0x0b ? 0xb0u : 0xa0u;
      body = lens[0];
    } else {
      body = 12u+5u * chunks + total;
      kind = 0xc0u;
      if (mode == 1u && body >= n) {
        body = n;
        kind = 0xa0u;
      }
    }
  }
  if (body > UINT32_MAX || body > SIZE_MAX - 8u) {
    rc = -1;
    goto done;
  }
  {
    size_t h = cats_hap__hdrsize(body);
    uint8_t *p = (uint8_t*)malloc(h + body);
    if (!p) {
      rc = -2;
      goto done;
    }
    cats_hap__header(p, body, kind | tex);
    if (kind == 0xa0u)memcpy(p + h, s, n);
    else if (kind == 0xb0u)memcpy(p + h, z[0], body);
    else {
      uint8_t *q = p + h;
      size_t at = cats_hap__header(q, 8u+5u * chunks, 1u);
      at += cats_hap__header(q + at, chunks, 2u);
      memcpy(q + at, comp, chunks);
      at += chunks;
      at += cats_hap__header(q + at, 4u * chunks, 3u);
      for (unsigned i = 0; i < chunks; i++) {
        cats_dds__put(q + at, (uint32_t)lens[i]);
        at += 4u;
      }
      for (unsigned i = 0; i < chunks; i++) {
        memcpy(q + at, z[i] ? z[i] : s + starts[i], lens[i]);
        at += lens[i];
      }
    }
    *out = p;
    *size = h + body;
  }
done: for (unsigned i = 0; i < chunks; i++)free(z[i]);
  return rc;
}
static inline int cats_hap__unwrap(const uint8_t *s, size_t n, unsigned tex, uint8_t *out, size_t cap)
{
  size_t h, len, used = 0;
  unsigned type;
  if (cats_hap__section(s, n, &h, &len, &type) || h + len != n || (type & 15u) != tex)return -1;
  s += h;
  n = len;
  if ((type >> 4) == 10u) {
    if (n != cap)return -1;
    memcpy(out, s, n);
    return 0;
  }
  if ((type >> 4) == 11u)return cats_hap__snappy_decode(s, n, out, cap, &used) || used != cap ? -1 : 0;
  if ((type >> 4) != 12u || cats_hap__section(s, n, &h, &len, &type) || type != 1u)return -1;
  const uint8_t *com = NULL,*sizes = NULL,*offs = NULL;
  size_t nc = 0, ns = 0, no = 0, at = h, end = h + len;
  while (at < end) {
    size_t sh, sl;
    if (cats_hap__section(s + at, end - at, &sh, &sl, &type))return -1;
    const uint8_t *p = s + at + sh;
    if (type == 2u) {
      if (com)return -1;
      com = p;
      nc = sl;
    } else if (type == 3u) {
      if (sizes || sl % 4u)return -1;
      sizes = p;
      ns = sl / 4u;
    } else if (type == 4u) {
      if (offs || sl % 4u)return -1;
      offs = p;
      no = sl / 4u;
    }
    at += sh + sl;
  }
  if (!com || !sizes || !nc || nc != ns || (offs && nc != no) || nc > 65536u)return -1;
  s += end;
  n -= end;
  size_t pos = 0;
  for (size_t i = 0; i < nc; i++) {
    size_t sz = cats_dds__get(sizes + 4u * i);
    if (offs)pos = cats_dds__get(offs + 4u * i);
    if (pos > n || sz > n - pos || !sz)return -1;
    size_t got = 0;
    if (com[i] == 0x0a) {
      if (sz > cap - used)return -1;
      memcpy(out + used, s + pos, sz);
      got = sz;
    } else if (com[i] == 0x0b) {
      if (cats_hap__snappy_decode(s + pos, sz, out + used, cap - used, &got))return -1;
    } else return -1;
    if (!got)return -1;
    used += got;
    pos += sz;
  }
  return used == cap && (offs || pos == n) ? 0 : -1;
}
static inline uint8_t cats_hap__clip(int v)
{
  return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}
/* YCoCg scale is fixed for the entire block, including both RGB565 endpoints. */
static inline void cats_hap__ycocg(uint8_t p[16][4], uint8_t *out)
{
  int co[16], cg[16], maximum = 0;
  for (unsigned i = 0; i < 16u; i++) {
    int r = p[i][0], g = p[i][1], b = p[i][2];
    co[i] = (r - b) / 2;
    cg[i] = (2 * g - r - b) / 4;
    int a = abs(co[i]), z = abs(cg[i]);
    if (a > maximum)maximum = a;
    if (z > maximum)maximum = z;
    p[i][3] = (uint8_t)((r + 2 * g + b + 2) / 4);
  }
  unsigned scale = maximum <= 31 ? 4u : maximum <= 63 ? 2u : 1u;
  for (unsigned i = 0; i < 16u; i++) {
    p[i][0] = cats_hap__clip(128 + co[i] * (int)scale);
    p[i][1] = cats_hap__clip(128 + cg[i] * (int)scale);
    p[i][2] = (uint8_t)((scale - 1u) * 8u);
  }
  cats_dds__alpha_encode((const uint8_t (*)[4])p, out, 3);
  cats_dds__color_encode((const uint8_t (*)[4])p, out + 8, 3);
  out[8] = (uint8_t)((out[8] & 224u) | (scale - 1u));
  out[10] = (uint8_t)((out[10] & 224u) | (scale - 1u));
}
/* Expose texture payload wrapping for GPU upload and exact second-stage roundtrip. */
static inline int cats_hap_pack_textures_v1708(const cats_hap_config_v1708 *c, const uint8_t *a, size_t an, const uint8_t *b, size_t bn, uint8_t **output, size_t *bytes)
{
  if (!cats_hap_input_bytes_v1708(c) || !a || !output || !bytes || an != cats_hap__texbytes(c, 0) || (c->format == 4u ? (!b || bn != cats_hap__texbytes(c, 1)) : bn != 0u))return -1;
  uint8_t *x = NULL,*y = NULL;
  size_t xn = 0, yn = 0;
  int rc = cats_hap__wrap(a, an, cats_hap__texture(c->format, 0), c->compression, c->chunks, &x, &xn);
  if (rc)return rc;
  if (c->format != 4u) {
    *output = x;
    *bytes = xn;
    return 0;
  }
  rc = cats_hap__wrap(b, bn, 1u, c->compression, c->chunks, &y, &yn);
  if (rc) {
    free(x);
    return rc;
  }
  size_t body = xn + yn, h = cats_hap__hdrsize(body);
  uint8_t *p = (uint8_t*)malloc(body + h);
  if (!p) {
    free(x);
    free(y);
    return -2;
  }
  cats_hap__header(p, body, 13u);
  memcpy(p + h, x, xn);
  memcpy(p + h + xn, y, yn);
  free(x);
  free(y);
  *output = p;
  *bytes = body + h;
  return 0;
}
static inline int cats_hap_unpack_textures_v1708(const cats_hap_config_v1708 *c, const uint8_t *p, size_t n, uint8_t **a, size_t *an, uint8_t **b, size_t *bn)
{
  if (!cats_hap_input_bytes_v1708(c) || !p || !a || !an || !b || !bn || a == b || an == bn)return -1;
  size_t na = cats_hap__texbytes(c, 0), nb = c->format == 4u ? cats_hap__texbytes(c, 1) : 0;
  uint8_t *x = (uint8_t*)malloc(na),*y = nb ? (uint8_t*)malloc(nb) : NULL;
  if (!x || (nb && !y)) {
    free(x);
    free(y);
    return -2;
  }
  int rc = -1;
  if (!nb)rc = cats_hap__unwrap(p, n, cats_hap__texture(c->format, 0), x, na);
  else {
    size_t h, len, at;
    unsigned type, mask = 0;
    if (cats_hap__section(p, n, &h, &len, &type) || h + len != n || type != 13u)goto done;
    for (at = h; at < n;) {
      size_t sh, sl;
      if (cats_hap__section(p + at, n - at, &sh, &sl, &type))goto done;
      unsigned t = type & 15u;
      if (t == 15u && !(mask & 1u)) {
        if (cats_hap__unwrap(p + at, sh + sl, 15u, x, na))goto done;
        mask |= 1u;
      } else if (t == 1u && !(mask & 2u)) {
        if (cats_hap__unwrap(p + at, sh + sl, 1u, y, nb))goto done;
        mask |= 2u;
      } else goto done;
      at += sh + sl;
    }
    if (mask == 3u)rc = 0;
  }
done: if (rc) {
    free(x);
    free(y);
    return rc;
  }
  *a = x;
  *an = na;
  *b = y;
  *bn = nb;
  return 0;
}
/* HDR quality selection reuses the same BC6H and Hap texture wrappers. */
static inline int cats_hap_encode_hdr_v1709(const uint8_t *rgb, size_t n, const cats_hap_config_v1708 *c, unsigned quality, uint8_t **output, size_t *bytes)
{
  if (!c || c->format < 7u || !cats_hap_input_bytes_v1708(c) || !output || !bytes)return -1;
  uint8_t *t = NULL;
  size_t tn = 0;
  int rc = cats_bc6h_encode_v1709(rgb, n, c->width, c->height, c->format - 7u, quality, &t, &tn);
  if (rc)return rc;
  rc = cats_hap_pack_textures_v1708(c, t, tn, NULL, 0, output, bytes);
  free(t);
  return rc;
}
static inline int cats_hap_encode_quality_v1712(const uint8_t *rgba, size_t n, const cats_hap_config_v1708 *c, unsigned quality, uint8_t **output, size_t *bytes)
{
  size_t need = cats_hap_input_bytes_v1708(c);
  if (!need || !rgba || n != need || !output || !bytes || quality > (c->format >= 7u ? 3u : 2u) || (c->format < 6u && quality != 1u))return -1;
  if (c->format >= 7u)return cats_hap_encode_hdr_v1709(rgba, n, c, quality, output, bytes);
  size_t an = cats_hap__texbytes(c, 0), bn = c->format == 4u ? cats_hap__texbytes(c, 1) : 0;
  uint8_t *a = (uint8_t*)malloc(an),*b = bn ? (uint8_t*)malloc(bn) : NULL;
  if (!a || (bn && !b)) {
    free(a);
    free(b);
    return -2;
  }
  unsigned bw = (c->width + 3u) / 4u, bh = (c->height + 3u) / 4u;
  size_t bs = c->format == 1u || c->format == 5u ? 8u : 16u;
  for (unsigned by = 0; by < bh; by++)for (unsigned bx = 0; bx < bw; bx++) {
      size_t id = (size_t)by * bw + bx;
      uint8_t v[16][4],*q = a + id * bs;
      for (unsigned k = 0; k < 16u; k++) {
        unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
        if (x >= c->width)x = c->width - 1u;
        if (y >= c->height)y = c->height - 1u;
        memcpy(v[k], rgba + ((size_t)y * c->width + x) * 4u, 4);
      }
      if (c->format == 1u) {
        for (unsigned k = 0; k < 16u; k++)v[k][3] = 255;
        cats_dds__color_encode((const uint8_t (*)[4])v, q, 1);
      } else if (c->format == 2u) {
        cats_dds__alpha_encode((const uint8_t (*)[4])v, q, 3);
        cats_dds__color_encode((const uint8_t (*)[4])v, q + 8, 3);
      } else if (c->format == 5u)cats_dds__alpha_encode((const uint8_t (*)[4])v, q, 3);
      else if (c->format == 6u) {
        if (quality == 2u) {
          if (cats_bc7_encode_block_v1712((const uint8_t (*)[4])v, 255u, q, NULL)) {
            free(a);
            free(b);
            return -1;
          }
        } else if (quality == 0u)cats_dds__bc7_encode((const uint8_t (*)[4])v, q);
        else cats_dds__bc7_best((const uint8_t (*)[4])v, q);
      } else {
        if (b)cats_dds__alpha_encode((const uint8_t (*)[4])v, b + id * 8u, 3);
        cats_hap__ycocg(v, q);
      }
    }
  int rc = cats_hap_pack_textures_v1708(c, a, an, b, bn, output, bytes);
  free(a);
  free(b);
  return rc;
}
static inline int cats_hap_encode_v1708(const uint8_t *rgba, size_t n, const cats_hap_config_v1708 *c, uint8_t **output, size_t *bytes)
{
  return cats_hap_encode_quality_v1712(rgba, n, c, 1u, output, bytes);
}
static inline void cats_hap__alpha(const uint8_t *p, uint8_t out[16])
{
  uint8_t pal[8];
  uint64_t bits = 0;
  cats_dds__alpha_palette(p[0], p[1], pal);
  for (unsigned i = 0; i < 6u; i++)bits |= (uint64_t)p[i + 2u] << (8u * i);
  for (unsigned k = 0; k < 16u; k++)out[k] = pal[(bits >> (3u * k)) & 7u];
}
static inline int cats_hap_decode_v1708(const uint8_t *packet, size_t n, const cats_hap_config_v1708 *c, uint8_t **rgba, size_t *bytes)
{
  size_t need = cats_hap_input_bytes_v1708(c), an = 0, bn = 0;
  uint8_t *a = NULL,*b = NULL;
  if (!need || !rgba || !bytes)return -1;
  int rc = cats_hap_unpack_textures_v1708(c, packet, n, &a, &an, &b, &bn);
  if (rc)return rc;
  if (c->format >= 7u) {
    rc = cats_bc6h_decode_v1709(a, an, c->width, c->height, c->format - 7u, rgba, bytes);
    free(a);
    free(b);
    return rc;
  }
  uint8_t *o = (uint8_t*)malloc(need);
  if (!o) {
    free(a);
    free(b);
    return -2;
  }
  unsigned bw = (c->width + 3u) / 4u, bh = (c->height + 3u) / 4u;
  size_t bs = c->format == 1u || c->format == 5u ? 8u : 16u;
  for (unsigned by = 0; by < bh; by++)for (unsigned bx = 0; bx < bw; bx++) {
      size_t id = (size_t)by * bw + bx;
      const uint8_t *q = a + id * bs;
      uint8_t v[16][4], alpha[16];
      memset(v, 0, sizeof(v));
      memset(alpha, 255, sizeof(alpha));
      if (c->format == 5u)cats_hap__alpha(q, alpha);
      else if (c->format == 6u) {
        rc = cats_dds__bc7_decode(q, v);
        if (rc) {
          free(a);
          free(b);
          free(o);
          return rc;
        }
        for (unsigned k = 0; k < 16u; k++)alpha[k] = v[k][3];
      } else {
        const uint8_t *t = q + (c->format == 1u ? 0u : 8u);
        uint32_t ab = cats_dds__get(t), bits = cats_dds__get(t + 4);
        uint8_t pal[4][4], luma[16];
        cats_dds__palette(ab & 65535u, ab >> 16, c->format != 1u || (ab & 65535u) > (ab >> 16), pal);
        if (c->format == 2u)cats_hap__alpha(q, alpha);
        if (c->format == 3u || c->format == 4u)cats_hap__alpha(q, luma);
        if (b)cats_hap__alpha(b + id * 8u, alpha);
        for (unsigned k = 0; k < 16u; k++) {
          const uint8_t *z = pal[(bits >> (2u * k)) & 3u];
          if (c->format == 3u || c->format == 4u) {
            int sc = (z[2] >> 3) +1, co = ((int)z[0] - 128) / sc, cg = ((int)z[1] - 128) / sc, y = luma[k];
            v[k][0] = cats_hap__clip(y + co - cg);
            v[k][1] = cats_hap__clip(y + cg);
            v[k][2] = cats_hap__clip(y - co - cg);
          } else memcpy(v[k], z, 4);
        }
      }
      for (unsigned k = 0; k < 16u; k++) {
        unsigned x = bx * 4u+k % 4u, y = by * 4u+k / 4u;
        if (x >= c->width || y >= c->height)continue;
        v[k][3] = alpha[k];
        memcpy(o + ((size_t)y * c->width + x) * 4u, v[k], 4);
      }
    }
  free(a);
  free(b);
  *rgba = o;
  *bytes = need;
  return 0;
}
/* Decode a single Hap HDR frame, inferring BC6U/BC6S from its section. */
static inline int cats_hap_decode_hdr_auto_v1709(const uint8_t *packet, size_t n, unsigned w, unsigned h, uint8_t **rgb, size_t *bytes, unsigned *sg)
{
  size_t head, len;
  unsigned type;
  if (!packet || !rgb || !bytes || !sg || cats_hap__section(packet, n, &head, &len, &type) || head + len != n || ((type & 15u) != 2u && (type & 15u) != 3u))return -1;
  cats_hap_config_v1708 c = {w, h, (type & 15u) +5u, 0, 1};
  int rc = cats_hap_decode_v1708(packet, n, &c, rgb, bytes);
  if (!rc) * sg = c.format - 7u;
  return rc;
}
/* Single-track fragmented QuickTime writer, adapted from our v1707 native
 * MJPEG box layout. No other header or runtime library is required. */
typedef struct {
  cats_hap_config_v1708 config;
  unsigned fps_num, fps_den, fragmented, finished;
  uint64_t frames, payload_bytes, wire_bytes;
  size_t max_frame_bytes;
} cats_hap_stream_v1708;
typedef struct {
  uint64_t frame_index, dts;
  size_t payload_bytes, wire_bytes, init_bytes;
} cats_hap_packet_v1708;
typedef struct {
  uint8_t *data;
  size_t size, cap;
  int fail;
} cats_hap__writer;
static inline void cats_hap__put(cats_hap__writer *w, unsigned v)
{
  if (w->fail || w->size >= w->cap) {
    w->fail = 1;
    return;
  }
  w->data[w->size++] = (uint8_t)v;
}
static inline void cats_hap__w16(cats_hap__writer *w, unsigned v)
{
  cats_hap__put(w, v >> 8);
  cats_hap__put(w, v);
}
static inline void cats_hap_mov_u32_v1708(cats_hap__writer *w, uint32_t v)
{
  cats_hap__w16(w, v >> 16);
  cats_hap__w16(w, v & 65535u);
}
static inline void cats_hap_mov_zero_v1708(cats_hap__writer *w, unsigned n)
{
  while (n--)cats_hap__put(w, 0);
}
static inline size_t cats_hap_mov_box_v1708(cats_hap__writer *w, uint32_t tag)
{
  size_t p = w->size;
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, tag);
  return p;
}
static inline void cats_hap_mov_close_v1708(cats_hap__writer *w, size_t p)
{
  size_t n = w->size - p;
  if (w->fail || p > w->size || n < 8u || n > UINT32_MAX) {
    w->fail = 1;
    return;
  }
  w->data[p] = (uint8_t)(n >> 24);
  w->data[p + 1] = (uint8_t)(n >> 16);
  w->data[p + 2] = (uint8_t)(n >> 8);
  w->data[p + 3] = (uint8_t)n;
}
static inline void cats_hap_mov_identity_v1708(cats_hap__writer *w)
{
  static const uint32_t m[9] = {65536, 0, 0, 0, 65536, 0, 0, 0, 0x40000000};
  for (unsigned i = 0; i < 9u; i++)cats_hap_mov_u32_v1708(w, m[i]);
}
static inline void cats_hap_mov_init_v1708(cats_hap__writer *w, const cats_hap_stream_v1708 *s)
{
  size_t a, moov, trak, mdia, minf, dinf, dref, stbl, stsd, mvex;
  a = cats_hap_mov_box_v1708(w, 0x66747970);
  cats_hap_mov_u32_v1708(w, 0x71742020);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, 0x71742020);
  cats_hap_mov_close_v1708(w, a);
  moov = cats_hap_mov_box_v1708(w, 0x6d6f6f76);
  a = cats_hap_mov_box_v1708(w, 0x6d766864);
  cats_hap_mov_zero_v1708(w, 12);
  cats_hap_mov_u32_v1708(w, s->fps_num);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, 65536);
  cats_hap__w16(w, 256);
  cats_hap_mov_zero_v1708(w, 10);
  cats_hap_mov_identity_v1708(w);
  cats_hap_mov_zero_v1708(w, 24);
  cats_hap_mov_u32_v1708(w, 2);
  cats_hap_mov_close_v1708(w, a);
  trak = cats_hap_mov_box_v1708(w, 0x7472616b);
  a = cats_hap_mov_box_v1708(w, 0x746b6864);
  cats_hap_mov_u32_v1708(w, 7);
  cats_hap_mov_zero_v1708(w, 8);
  cats_hap_mov_u32_v1708(w, 1);
  cats_hap_mov_zero_v1708(w, 24);
  cats_hap_mov_identity_v1708(w);
  cats_hap_mov_u32_v1708(w, s->config.width << 16u);
  cats_hap_mov_u32_v1708(w, s->config.height << 16u);
  cats_hap_mov_close_v1708(w, a);
  mdia = cats_hap_mov_box_v1708(w, 0x6d646961);
  a = cats_hap_mov_box_v1708(w, 0x6d646864);
  cats_hap_mov_zero_v1708(w, 12);
  cats_hap_mov_u32_v1708(w, s->fps_num);
  cats_hap_mov_zero_v1708(w, 8);
  cats_hap_mov_close_v1708(w, a);
  a = cats_hap_mov_box_v1708(w, 0x68646c72);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, 0x6d686c72);
  cats_hap_mov_u32_v1708(w, 0x76696465);
  cats_hap_mov_zero_v1708(w, 12);
  cats_hap__put(w, 4);
  cats_hap_mov_u32_v1708(w, 0x63617473);
  cats_hap_mov_close_v1708(w, a);
  minf = cats_hap_mov_box_v1708(w, 0x6d696e66);
  a = cats_hap_mov_box_v1708(w, 0x766d6864);
  cats_hap_mov_u32_v1708(w, 1);
  cats_hap_mov_zero_v1708(w, 8);
  cats_hap_mov_close_v1708(w, a);
  dinf = cats_hap_mov_box_v1708(w, 0x64696e66);
  dref = cats_hap_mov_box_v1708(w, 0x64726566);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, 1);
  a = cats_hap_mov_box_v1708(w, 0x75726c20);
  cats_hap_mov_u32_v1708(w, 1);
  cats_hap_mov_close_v1708(w, a);
  cats_hap_mov_close_v1708(w, dref);
  cats_hap_mov_close_v1708(w, dinf);
  stbl = cats_hap_mov_box_v1708(w, 0x7374626c);
  stsd = cats_hap_mov_box_v1708(w, 0x73747364);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, 1);
  {
    const char *tag = cats_hap_fourcc_v1708(s->config.format);
    a = cats_hap_mov_box_v1708(w, ((uint32_t)(uint8_t)tag[0] << 24) | ((uint32_t)(uint8_t)tag[1] << 16) | ((uint32_t)(uint8_t)tag[2] << 8) | (uint8_t)tag[3]);
  }
  cats_hap_mov_zero_v1708(w, 6);
  cats_hap__w16(w, 1);
  cats_hap_mov_zero_v1708(w, 16);
  cats_hap__w16(w, s->config.width);
  cats_hap__w16(w, s->config.height);
  cats_hap_mov_u32_v1708(w, 0x00480000);
  cats_hap_mov_u32_v1708(w, 0x00480000);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap__w16(w, 1);
  {
    const char *name = cats_hap_fourcc_v1708(s->config.format);
    cats_hap__put(w, 4);
    for (unsigned i = 0; i < 4u; i++)cats_hap__put(w, (uint8_t)name[i]);
    cats_hap_mov_zero_v1708(w, 27);
  }
  cats_hap__w16(w, s->config.format == 2u || s->config.format == 4u || s->config.format == 6u ? 32u : s->config.format == 5u ? 40u : 24u);
  cats_hap__w16(w, 65535);
  cats_hap_mov_close_v1708(w, a);
  cats_hap_mov_close_v1708(w, stsd);
  a = cats_hap_mov_box_v1708(w, 0x73747473);
  cats_hap_mov_zero_v1708(w, 8);
  cats_hap_mov_close_v1708(w, a);
  a = cats_hap_mov_box_v1708(w, 0x73747363);
  cats_hap_mov_zero_v1708(w, 8);
  cats_hap_mov_close_v1708(w, a);
  a = cats_hap_mov_box_v1708(w, 0x7374737a);
  cats_hap_mov_zero_v1708(w, 12);
  cats_hap_mov_close_v1708(w, a);
  a = cats_hap_mov_box_v1708(w, 0x7374636f);
  cats_hap_mov_zero_v1708(w, 8);
  cats_hap_mov_close_v1708(w, a);
  cats_hap_mov_close_v1708(w, stbl);
  cats_hap_mov_close_v1708(w, minf);
  cats_hap_mov_close_v1708(w, mdia);
  cats_hap_mov_close_v1708(w, trak);
  mvex = cats_hap_mov_box_v1708(w, 0x6d766578);
  a = cats_hap_mov_box_v1708(w, 0x74726578);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, 1);
  cats_hap_mov_u32_v1708(w, 1);
  cats_hap_mov_u32_v1708(w, s->fps_den);
  cats_hap_mov_u32_v1708(w, 0);
  cats_hap_mov_u32_v1708(w, 0x02000000);
  cats_hap_mov_close_v1708(w, a);
  cats_hap_mov_close_v1708(w, mvex);
  cats_hap_mov_close_v1708(w, moov);
}
static inline int cats_hap_mov_packet_v1708(const cats_hap_stream_v1708 *s, const uint8_t *p, size_t n,
    uint8_t **out, size_t *bytes, size_t *init)
{
  cats_hap__writer w;
  size_t a, moof, traf;
  uint64_t dts = s->frames * (uint64_t)s->fps_den;
  if (n > UINT32_MAX - 108u || s->frames >= UINT32_MAX)return -2;
  memset(&w, 0, sizeof(w));
  w.cap = 1024u;
  w.data = (uint8_t*)malloc(w.cap);
  if (!w.data)return -2;
  if (!s->frames)cats_hap_mov_init_v1708(&w, s);
  *init = w.size;
  moof = cats_hap_mov_box_v1708(&w, 0x6d6f6f66);
  a = cats_hap_mov_box_v1708(&w, 0x6d666864);
  cats_hap_mov_u32_v1708(&w, 0);
  cats_hap_mov_u32_v1708(&w, (uint32_t)s->frames + 1u);
  cats_hap_mov_close_v1708(&w, a);
  traf = cats_hap_mov_box_v1708(&w, 0x74726166);
  a = cats_hap_mov_box_v1708(&w, 0x74666864);
  cats_hap_mov_u32_v1708(&w, 0x00020000);
  cats_hap_mov_u32_v1708(&w, 1);
  cats_hap_mov_close_v1708(&w, a);
  a = cats_hap_mov_box_v1708(&w, 0x74666474);
  cats_hap_mov_u32_v1708(&w, 0x01000000);
  cats_hap_mov_u32_v1708(&w, (uint32_t)(dts >> 32));
  cats_hap_mov_u32_v1708(&w, (uint32_t)dts);
  cats_hap_mov_close_v1708(&w, a);
  a = cats_hap_mov_box_v1708(&w, 0x7472756e);
  cats_hap_mov_u32_v1708(&w, 0x00000701);
  cats_hap_mov_u32_v1708(&w, 1);
  cats_hap_mov_u32_v1708(&w, 108);
  cats_hap_mov_u32_v1708(&w, s->fps_den);
  cats_hap_mov_u32_v1708(&w, (uint32_t)n);
  cats_hap_mov_u32_v1708(&w, 0x02000000);
  cats_hap_mov_close_v1708(&w, a);
  cats_hap_mov_close_v1708(&w, traf);
  cats_hap_mov_close_v1708(&w, moof);
  if (w.fail || w.size - moof != 100u || w.size > SIZE_MAX - 8u-n) {
    free(w.data);
    return -2;
  }
  a = cats_hap_mov_box_v1708(&w, 0x6d646174);
  if (!w.fail) {
    size_t need = w.size + n;
    uint8_t *q = (uint8_t*)realloc(w.data, need);
    if (!q)w.fail = 1;
    else {
      w.data = q;
      w.cap = need;
      memcpy(w.data + w.size, p, n);
      w.size = need;
    }
  }
  cats_hap_mov_close_v1708(&w, a);
  if (w.fail) {
    free(w.data);
    return -2;
  }
  *out = w.data;
  *bytes = w.size;
  return 0;
}
static inline int cats_hap_stream_init_v1708(cats_hap_stream_v1708 *s, const cats_hap_config_v1708 *c, unsigned fps, unsigned den, unsigned mov, size_t cap)
{
  if (!s || !cats_hap_input_bytes_v1708(c) || !fps || fps > 1000000u || !den || den > 1000000u || mov > 1u)return -1;
  cats_hap_stream_v1708 x;
  memset(&x, 0, sizeof(x));
  x.config = *c;
  x.fps_num = fps;
  x.fps_den = den;
  x.fragmented = mov;
  x.max_frame_bytes = cap;
  *s = x;
  return 0;
}
static inline int cats_hap_stream_set_compression_v1708(cats_hap_stream_v1708 *s, unsigned mode, unsigned chunks, size_t cap)
{
  if (!s || s->finished || !s->fps_num)return -1;
  cats_hap_config_v1708 c = s->config;
  c.compression = mode;
  c.chunks = chunks;
  if (!cats_hap_input_bytes_v1708(&c))return -1;
  s->config = c;
  s->max_frame_bytes = cap;
  return 0;
}
static inline int cats_hap_stream_push_impl_v1709(cats_hap_stream_v1708 *s, const uint8_t *rgba, size_t n, unsigned quality, uint8_t **out, size_t *bytes, cats_hap_packet_v1708 *meta)
{
  if (!s || !out || !bytes || s->finished || !s->fps_num || !s->fps_den || s->frames >= UINT32_MAX)return -1;
  uint8_t *p = NULL;
  size_t pn = 0;
  int rc = cats_hap_encode_quality_v1712(rgba, n, &s->config, quality, &p, &pn);
  if (rc)return rc;
  if (s->max_frame_bytes && pn > s->max_frame_bytes) {
    free(p);
    return -4;
  }
  cats_hap_packet_v1708 m;
  memset(&m, 0, sizeof(m));
  m.frame_index = s->frames;
  m.dts = s->frames * (uint64_t)s->fps_den;
  m.payload_bytes = pn;
  m.wire_bytes = pn;
  if (s->fragmented) {
    uint8_t *q = NULL;
    rc = cats_hap_mov_packet_v1708(s, p, pn, &q, &m.wire_bytes, &m.init_bytes);
    free(p);
    if (rc)return rc;
    p = q;
  }
  if (m.payload_bytes > UINT64_MAX - s->payload_bytes || m.wire_bytes > UINT64_MAX - s->wire_bytes) {
    free(p);
    return -1;
  }
  s->frames++;
  s->payload_bytes += m.payload_bytes;
  s->wire_bytes += m.wire_bytes;
  *out = p;
  *bytes = m.wire_bytes;
  if (meta) * meta = m;
  return 0;
}
static inline int cats_hap_stream_push_v1708(cats_hap_stream_v1708 *s, const uint8_t *rgba, size_t n, uint8_t **out, size_t *bytes, cats_hap_packet_v1708 *meta)
{
  return cats_hap_stream_push_impl_v1709(s, rgba, n, 1u, out, bytes, meta);
}
static inline int cats_hap_stream_push_hdr_v1709(cats_hap_stream_v1708 *s, const uint8_t *rgb, size_t n, unsigned quality, uint8_t **out, size_t *bytes, cats_hap_packet_v1708 *meta)
{
  if (!s || s->config.format < 7u || quality > 3u)return -1;
  return cats_hap_stream_push_impl_v1709(s, rgb, n, quality, out, bytes, meta);
}
static inline int cats_hap_stream_push_quality_v1712(cats_hap_stream_v1708 *s, const uint8_t *rgba, size_t n, unsigned quality, uint8_t **out, size_t *bytes, cats_hap_packet_v1708 *meta)
{
  return cats_hap_stream_push_impl_v1709(s, rgba, n, quality, out, bytes, meta);
}
static inline int cats_hap_stream_finish_v1708(cats_hap_stream_v1708 *s)
{
  if (!s || s->finished || !s->frames)return -1;
  s->finished = 1;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif

/* ==== cats common API (begin) ==== */

/* ---- common cats API (identical in every cats_*.h; defined once) ---- */
#ifndef CATS_COMMON_API_V1
#define CATS_COMMON_API_V1
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
enum {
  CATS_OK = 0,
  CATS_ERR_ARG = -1,
  CATS_ERR_FORMAT = -2,      /* input is not this format */
  CATS_ERR_DECODE = -3,      /* corrupt or unsupported stream */
  CATS_ERR_ENCODE = -4,
  CATS_ERR_NOMEM = -5,
  CATS_ERR_UNSUPPORTED = -6  /* this codec has no encoder/decoder */
};
/* RGBA, 8 bits per channel, row-major, no padding. pixels are malloc'd. */
typedef struct cats_image {
  unsigned width, height;
  uint8_t *rgba;
} cats_image;
/* Interleaved signed PCM. bits = significant bits per sample (8..32). */
typedef struct cats_audio {
  size_t frames;
  unsigned channels, sample_rate, bits;
  int32_t *pcm;
} cats_audio;
/* Encoder options; 0 selects the codec default. NULL is accepted. */
typedef struct cats_options {
  int quality;   /* image: JPEG 1-100; audio: Vorbis 0-10 */
  int bitrate;   /* audio, bits per second (MP3) */
} cats_options;
static inline void cats_free(void *p)
{
  free(p);
}
static inline void cats_image_free(cats_image *im)
{
  if (im) {
    free(im->rgba);
    memset(im, 0, sizeof *im);
  }
}
static inline void cats_audio_free(cats_audio *au)
{
  if (au) {
    free(au->pcm);
    memset(au, 0, sizeof *au);
  }
}
static inline int cats__image_alloc(cats_image *im, unsigned w, unsigned h)
{
  memset(im, 0, sizeof *im);
  if (!w || !h || w > 65535u || h > 65535u) {
    return CATS_ERR_FORMAT;
  }
  im->rgba = (uint8_t *)calloc((size_t)w * h, 4);
  if (!im->rgba) {
    return CATS_ERR_NOMEM;
  }
  im->width = w;
  im->height = h;
  return CATS_OK;
}
/* expand 1..4 channel samples to RGBA */
static inline void cats__expand_rgba(cats_image *im, const uint8_t *src, unsigned ch)
{
  size_t i, n = (size_t)im->width * im->height;
  for (i = 0; i < n; i++) {
    uint8_t *d = im->rgba + i * 4;
    const uint8_t *s = src + i * ch;
    if (ch < 3) {
      d[0] = d[1] = d[2] = s[0];
      d[3] = ch == 2 ? s[1] : 255;
    } else {
      d[0] = s[0];
      d[1] = s[1];
      d[2] = s[2];
      d[3] = ch == 4 ? s[3] : 255;
    }
  }
}
static inline int cats__has_alpha(const cats_image *im)
{
  size_t i, n = (size_t)im->width * im->height;
  for (i = 0; i < n; i++) {
    if (im->rgba[i * 4 + 3] != 255) {
      return 1;
    }
  }
  return 0;
}
static inline uint8_t *cats__pack_rgb(const cats_image *im)
{
  size_t i, n = (size_t)im->width * im->height;
  uint8_t *o = (uint8_t *)malloc(n * 3 + 1);
  if (!o) {
    return NULL;
  }
  for (i = 0; i < n; i++) {
    o[i * 3] = im->rgba[i * 4];
    o[i * 3 + 1] = im->rgba[i * 4 + 1];
    o[i * 3 + 2] = im->rgba[i * 4 + 2];
  }
  return o;
}
typedef struct cats__buf {
  uint8_t *b;
  size_t n, cap;
} cats__buf;
static inline int cats__buf_sink(void *u, const uint8_t *p, size_t n)
{
  cats__buf *o = (cats__buf *)u;
  if (o->n + n > o->cap) {
    size_t c = o->cap ? o->cap : 4096;
    uint8_t *t;
    while (c < o->n + n) {
      c *= 2;
    }
    t = (uint8_t *)realloc(o->b, c);
    if (!t) {
      return -1;
    }
    o->b = t;
    o->cap = c;
  }
  memcpy(o->b + o->n, p, n);
  o->n += n;
  return 0;
}
/* interleaved int32 (any bit depth) -> malloc'd int16 */
static inline int16_t *cats__audio_s16(const cats_audio *a)
{
  size_t i, n = a->frames * a->channels;
  int16_t *o = (int16_t *)malloc(n * sizeof *o + 2);
  if (!o) {
    return NULL;
  }
  for (i = 0; i < n; i++) {
    int32_t v = a->pcm[i];
    if (a->bits > 16) {
      v = (int32_t)(((int64_t)v + (1LL << (a->bits - 17))) >> (a->bits - 16));
      if (v > 32767) {
        v = 32767;
      }
    } else if (a->bits < 16) {
      v *= 1 << (16 - a->bits);
    }
    o[i] = (int16_t)v;
  }
  return o;
}
/* malloc'd int16 -> cats_audio (takes a copy) */
static inline int cats__audio_from_s16(cats_audio *a, const int16_t *p, size_t frames, unsigned ch, unsigned rate)
{
  size_t i, n = frames * ch;
  memset(a, 0, sizeof *a);
  a->pcm = (int32_t *)malloc(n * sizeof(int32_t) + 4);
  if (!a->pcm) {
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < n; i++) {
    a->pcm[i] = p[i];
  }
  a->frames = frames;
  a->channels = ch;
  a->sample_rate = rate;
  a->bits = 16;
  return CATS_OK;
}
#endif /* CATS_COMMON_API_V1 */
#ifndef CATS_DDS_API_V1
#define CATS_DDS_API_V1

static inline int cats_dds_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 4 || memcmp(src, "DDS ", 4)) {
    return CATS_ERR_FORMAT;
  }
  int rc = cats_dds_decode_mip_level(src, n, 0, &out->rgba, &out->width, &out->height);
  return rc == -2 ? CATS_ERR_NOMEM : rc == -3 ? CATS_ERR_UNSUPPORTED : rc ? CATS_ERR_DECODE : CATS_OK;
}

static inline int cats_dds_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !cats_dds__shape(in->width, in->height)) {
    return CATS_ERR_ARG;
  }
  size_t stride = (size_t)in->width * 4;
  int rc = cats_dds_encode(in->rgba, stride * in->height, in->width, in->height, stride, 0, out, out_n);
  return rc == -2 ? CATS_ERR_NOMEM : rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_DDS_API_V1 */

/* ==== cats common API (end) ==== */
