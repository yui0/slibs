/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for bmp; source includes preserved.
 *
 * include-only: implementation is enabled automatically
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_bmp_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_bmp_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_bmp_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_bmp_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: uncompressed 24/32 bit.
 */
#ifndef CATS_BMP_EMBEDDED_IMPLEMENTATION
#define CATS_BMP_EMBEDDED_IMPLEMENTATION
#endif
#ifndef CATS_JPEG_IMPLEMENTATION
#define CATS_JPEG_IMPLEMENTATION
#endif
#ifndef CATS_JPEG_LOSSLESS_IMPLEMENTATION
#define CATS_JPEG_LOSSLESS_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_LJPEG_IMPLEMENTATION
#define CATS_NATIVE_LJPEG_IMPLEMENTATION
#endif
#ifndef CATS_BMP_SINGLE_DISTRIBUTION_V961
#define CATS_BMP_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_bmp.h */
/* cats_bmp.h - BMP/DIB RGB, RLE4/RLE8 and 16/32-bit bitfields codec; independent C99.
 * SPDX-License-Identifier: MPL-2.0
 * No heap, I/O, or external dependencies. Output always RGB24 or RGBA32.
 * Supports Windows BITMAPINFOHEADER (>=40 bytes), 1/4/8 paletted RGB,
 * 16/24/32bpp BI_RGB, 8bpp BI_RLE8, 4bpp BI_RLE4,
 * 16/32bpp BI_BITFIELDS (RGB565/RGB555/BGRA8888 and contiguous masks).
 * Does not support JPEG/PNG embedded images or OS/2 DIBs.
 */
#ifndef CATS_NATIVE_BMP_H
#define CATS_NATIVE_BMP_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum cats_native_bmp_status {CATS_NATIVE_BMP_OK = 0, CATS_NATIVE_BMP_INVALID = -1, CATS_NATIVE_BMP_TRUNCATED = -2,
                                     CATS_NATIVE_BMP_NOSPACE = -3, CATS_NATIVE_BMP_UNSUPPORTED = -4
                                    } cats_native_bmp_status;
typedef struct cats_native_bmp_info {
  unsigned width, height, bits, compression;
  int top_down;
} cats_native_bmp_info;
static inline uint16_t cats_native_bmp__u16(const uint8_t *p)
{
  return (uint16_t)(p[0] | (unsigned)p[1] << 8);
}
static inline uint32_t cats_native_bmp__u32(const uint8_t *p)
{
  return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline void cats_native_bmp__w16(uint8_t *p, unsigned x)
{
  p[0] = (uint8_t)x;
  p[1] = (uint8_t)(x >> 8);
}
static inline void cats_native_bmp__w32(uint8_t *p, uint32_t x)
{
  p[0] = (uint8_t)x;
  p[1] = (uint8_t)(x >> 8);
  p[2] = (uint8_t)(x >> 16);
  p[3] = (uint8_t)(x >> 24);
}
/* Contiguous, non-overlapping channel bit masks; no undefined shifts. */
static inline int cats_native_bmp__valid_masks(uint32_t r, uint32_t g, uint32_t b, uint32_t a, unsigned bits)
{
  uint32_t m[4] = {r, g, b, a};
  unsigned i;
  if (!r || !g || !b || (r & g) || (r & b) || (g & b) || (a & (r | g | b)))return 0;
  if (bits == 16u && ((r | g | b | a) & 0xffff0000u))return 0;
  for (i = 0; i < 4; i++)if (m[i]) {
      uint32_t q = m[i];
      while (!(q & 1u))q >>= 1;
      if (q & (q + 1u))return 0;
    }
  return 1;
}
static inline uint8_t cats_native_bmp__channel(uint32_t pixel, uint32_t mask)
{
  unsigned shift = 0;
  uint32_t max, v;
  if (!mask)return 255;
  while (!(mask & 1u)) {
    mask >>= 1;
    shift++;
  }
  max = mask;
  v = (pixel >> shift)&mask;
  /* Match ordinary BMP decoder bit expansion for RGB555/RGB565. */
  if (max == 31u)return (uint8_t)((v << 3)|(v>>2));
  if (max == 63u)return (uint8_t)((v << 2)|(v>>4));
  if (max == 15u)return (uint8_t)(v * 17u);
  return (uint8_t)(((uint64_t)v * 255u+(uint64_t)max / 2u) / max);
}
static inline cats_native_bmp_status cats_native_bmp_peek(const uint8_t *buf, size_t len, cats_native_bmp_info *info)
{
  uint32_t width, height, comp, bits;
  int32_t hs;
  if (!buf || !info)return CATS_NATIVE_BMP_INVALID;
  if (len < 54)return CATS_NATIVE_BMP_TRUNCATED;
  if (buf[0] != 'B' || buf[1] != 'M')return CATS_NATIVE_BMP_INVALID;
  if (cats_native_bmp__u32(buf + 14) < 40)return CATS_NATIVE_BMP_UNSUPPORTED;
  if (cats_native_bmp__u32(buf + 14) > len - 14)return CATS_NATIVE_BMP_TRUNCATED;
  width = cats_native_bmp__u32(buf + 18);
  hs = (int32_t)cats_native_bmp__u32(buf + 22);
  if (!width || width > 1048576u || hs == 0 || hs == INT32_MIN)return CATS_NATIVE_BMP_INVALID;
  height = hs < 0 ? (uint32_t)(-hs) : (uint32_t)hs;
  if (height > 1048576u || cats_native_bmp__u16(buf + 26) != 1)return CATS_NATIVE_BMP_INVALID;
  bits = cats_native_bmp__u16(buf + 28);
  comp = cats_native_bmp__u32(buf + 30);
  if (!((bits == 1 || bits == 4 || bits == 8 || bits == 16 || bits == 24 || bits == 32) && comp == 0) &&
      !(bits == 8 && comp == 1) && !(bits == 4 && comp == 2) &&
      !((bits == 16 || bits == 32) && (comp == 3 || comp == 6)))return CATS_NATIVE_BMP_UNSUPPORTED;
  if (hs < 0 && (comp == 1 || comp == 2))return CATS_NATIVE_BMP_UNSUPPORTED;
  info->width = width;
  info->height = height;
  info->bits = bits;
  info->compression = comp;
  info->top_down = (hs < 0);
  return CATS_NATIVE_BMP_OK;
}
static inline cats_native_bmp_status cats_native_bmp_decode_rgba(const uint8_t *src, size_t len,
    uint8_t *rgba, size_t cap, cats_native_bmp_info *info)
{
  cats_native_bmp_info h;
  size_t off, palette_at, palette_end, filesize = 0, x, y, rowbytes;
  unsigned colors = 0;
  uint32_t mr = 0, mg = 0, mb = 0, ma = 0;
  cats_native_bmp_status status = cats_native_bmp_peek(src, len, &h);
  if (status != CATS_NATIVE_BMP_OK)return status;
  if (!rgba)return CATS_NATIVE_BMP_INVALID;
  if ((size_t)h.width > SIZE_MAX / (size_t)h.height)return CATS_NATIVE_BMP_INVALID;
  filesize = (size_t)h.width * h.height;
  if (filesize > SIZE_MAX / 4)return CATS_NATIVE_BMP_INVALID;
  if (cap < filesize * 4)return CATS_NATIVE_BMP_NOSPACE;
  off = cats_native_bmp__u32(src + 10);
  if (off < 14 + (size_t)cats_native_bmp__u32(src + 14) || off > len)return CATS_NATIVE_BMP_INVALID;
  palette_at = 14 + (size_t)cats_native_bmp__u32(src + 14);
  palette_end = palette_at;
  if (h.bits <= 8) {
    colors = cats_native_bmp__u32(src + 46);
    if (!colors)colors = 1u << h.bits;
    if (colors > 256)return CATS_NATIVE_BMP_INVALID;
    if (colors > (off - palette_at) / 4)return CATS_NATIVE_BMP_TRUNCATED;
    palette_end = palette_at + 4u * colors;
  }
  (void)palette_end;
  if (h.bits == 16 || ((h.bits == 32) && (h.compression == 3 || h.compression == 6))) {
    if (h.compression == 0) {
      mr = 0x7c00u;
      mg = 0x03e0u;
      mb = 0x001fu;
    } else {
      uint32_t dib = cats_native_bmp__u32(src + 14);
      size_t maskpos = 54;
      if (dib >= 52u)maskpos = 14u+40u;
      if (maskpos > len || len - maskpos < 12u || off - maskpos < 12u)return CATS_NATIVE_BMP_TRUNCATED;
      mr = cats_native_bmp__u32(src + maskpos);
      mg = cats_native_bmp__u32(src + maskpos + 4);
      mb = cats_native_bmp__u32(src + maskpos + 8);
      if (dib >= 56u || (h.compression == 6)) {
        if (len - maskpos < 16u || off - maskpos < 16u)return CATS_NATIVE_BMP_TRUNCATED;
        ma = cats_native_bmp__u32(src + maskpos + 12);
      }
      if (!cats_native_bmp__valid_masks(mr, mg, mb, ma, h.bits))return CATS_NATIVE_BMP_INVALID;
    }
  }
  for (y = 0; y < filesize; y++) {
    rgba[y * 4] = 0;
    rgba[y * 4 + 1] = 0;
    rgba[y * 4 + 2] = 0;
    rgba[y * 4 + 3] = 255;
  }
  if (h.compression == 0 || h.compression == 3 || h.compression == 6) {
    if ((size_t)h.width > SIZE_MAX / (size_t)h.bits)return CATS_NATIVE_BMP_INVALID;
    rowbytes = (((size_t)h.width * h.bits + 31u) / 32u) * 4u;
    if (rowbytes > SIZE_MAX / h.height || len - off < rowbytes * h.height)return CATS_NATIVE_BMP_TRUNCATED;
    for (y = 0; y < h.height; y++) {
      const uint8_t *row = src + off + y * rowbytes;
      size_t desty = h.top_down ? y : (h.height - 1u-y);
      for (x = 0; x < h.width; x++) {
        uint8_t *pix = rgba + 4 * (desty * (size_t)h.width + x);
        if (h.bits == 16 || (h.bits == 32 && h.compression != 0)) {
          uint32_t px = h.bits == 16 ? (uint32_t)cats_native_bmp__u16(row + 2 * x) : cats_native_bmp__u32(row + 4 * x);
          pix[0] = cats_native_bmp__channel(px, mr);
          pix[1] = cats_native_bmp__channel(px, mg);
          pix[2] = cats_native_bmp__channel(px, mb);
          pix[3] = ma ? cats_native_bmp__channel(px, ma) : 255;
        } else if (h.bits == 24 || h.bits == 32) {
          const uint8_t *in = row + x * (h.bits / 8u);
          pix[0] = in[2];
          pix[1] = in[1];
          pix[2] = in[0];
          if (h.bits == 32)pix[3] = 255; /* BI_RGB alpha is not specified */
        } else {
          unsigned ix = h.bits == 8 ? row[x] : h.bits == 4 ? (row[x / 2] >> ((1u-(x & 1u)) * 4u)) & 15u :
                        (row[x / 8] >> (7u-(x & 7u))) & 1u;
          if (ix >= colors)return CATS_NATIVE_BMP_INVALID;
          pix[0] = src[palette_at + 4 * ix + 2];
          pix[1] = src[palette_at + 4 * ix + 1];
          pix[2] = src[palette_at + 4 * ix];
        }
      }
    }
  } else {
    size_t pos = off;
    unsigned row = 0, col = 0, done = 0;
    while (!done) {
      unsigned a, b, k, n;
      if (len - pos < 2)return CATS_NATIVE_BMP_TRUNCATED;
      a = src[pos++];
      b = src[pos++];
      if (a) {
        if (row >= h.height || a > h.width - col)return CATS_NATIVE_BMP_INVALID;
        for (k = 0; k < a; k++) {
          unsigned idx = h.bits == 8 ? b : ((k & 1u) ? b & 15u : b >> 4);
          uint8_t *pix;
          if (idx >= colors)return CATS_NATIVE_BMP_INVALID;
          pix = rgba + 4 * ((h.height - 1u-row) * (size_t)h.width + col++);
          pix[0] = src[palette_at + 4u * idx + 2];
          pix[1] = src[palette_at + 4u * idx + 1];
          pix[2] = src[palette_at + 4u * idx];
        }
        continue;
      }
      if (b == 0) {
        col = 0;
        row++;
        if (row > h.height)return CATS_NATIVE_BMP_INVALID;
        continue;
      }
      if (b == 1) {
        done = 1;
        break;
      }
      if (b == 2) {
        unsigned dx, dy;
        if (len - pos < 2)return CATS_NATIVE_BMP_TRUNCATED;
        dx = src[pos++];
        dy = src[pos++];
        if (dx > h.width - col || dy > h.height - row)return CATS_NATIVE_BMP_INVALID;
        col += dx;
        row += dy;
        continue;
      }
      n = b;
      if (row >= h.height || n > h.width - col)return CATS_NATIVE_BMP_INVALID;
      {
        size_t data_bytes = h.bits == 8 ? n : (n + 1u) / 2u;
        if (data_bytes > len - pos)return CATS_NATIVE_BMP_TRUNCATED;
        for (k = 0; k < n; k++) {
          unsigned idx = h.bits == 8 ? src[pos + k] : ((k & 1u) ? src[pos + k / 2] & 15u : src[pos + k / 2] >> 4);
          uint8_t *pix;
          if (idx >= colors)return CATS_NATIVE_BMP_INVALID;
          pix = rgba + 4 * ((h.height - 1u-row) * (size_t)h.width + col++);
          pix[0] = src[palette_at + 4u * idx + 2];
          pix[1] = src[palette_at + 4u * idx + 1];
          pix[2] = src[palette_at + 4u * idx];
        }
        pos += data_bytes;
        if (data_bytes & 1u) {
          if (pos >= len)return CATS_NATIVE_BMP_TRUNCATED;
          pos++;
        }
      }
    }
  }
  if (info) * info = h;
  return CATS_NATIVE_BMP_OK;
}
/* Encode BGR24 or BGRA32 image from caller-provided RGB24 or RGBA32. */
static inline cats_native_bmp_status cats_native_bmp_encode_rgb(const uint8_t *rgb, unsigned width,
    unsigned height, unsigned channels, uint8_t *out, size_t cap, size_t *written)
{
  size_t rowbytes, needed, pos, x, y;
  if (written) * written = 0;
  if (!rgb || !out || !written || !width || !height || width > 1048576u || height > 1048576u ||
      (channels != 3 && channels != 4))return CATS_NATIVE_BMP_INVALID;
  if (width > (SIZE_MAX / ((size_t)channels)))return CATS_NATIVE_BMP_INVALID;
  rowbytes = (((size_t)width * channels) +3u) & ~(size_t)3u;
  if (rowbytes > (SIZE_MAX - 54u) / height)return CATS_NATIVE_BMP_INVALID;
  needed = 54u+rowbytes * height;
  if (needed > UINT32_MAX)return CATS_NATIVE_BMP_UNSUPPORTED;
  if (cap < needed)return CATS_NATIVE_BMP_NOSPACE;
  memset(out, 0, 54);
  out[0] = 'B';
  out[1] = 'M';
  cats_native_bmp__w32(out + 2, (uint32_t)needed);
  cats_native_bmp__w32(out + 10, 54);
  cats_native_bmp__w32(out + 14, 40);
  cats_native_bmp__w32(out + 18, width);
  cats_native_bmp__w32(out + 22, height);
  cats_native_bmp__w16(out + 26, 1);
  cats_native_bmp__w16(out + 28, channels * 8u);
  cats_native_bmp__w32(out + 34, (uint32_t)(rowbytes * height));
  pos = 54;
  for (y = 0; y < height; y++) {
    const uint8_t *in = rgb + (height - 1u-y) * (size_t)width * channels;
    memset(out + pos, 0, rowbytes);
    for (x = 0; x < width; x++) {
      out[pos + x * channels] = in[x * channels + 2];
      out[pos + x * channels + 1] = in[x * channels + 1];
      out[pos + x * channels + 2] = in[x * channels];
      if (channels == 4)out[pos + x * channels + 3] = in[x * channels + 3];
    }
    pos += rowbytes;
  }
  *written = pos;
  return CATS_NATIVE_BMP_OK;
}
/* RGB24/RGBA32 -> Windows BMP RGB565 (16 bits per pixel, BI_BITFIELDS).
 * Default channel scaling uses rounded 8->5/6 quantization; no allocations. */
static inline cats_native_bmp_status cats_native_bmp_encode_rgb565(const uint8_t *rgb,
    unsigned width, unsigned height, unsigned channels, uint8_t *out, size_t cap, size_t *written)
{
  size_t stride, need, pos, x, y;
  if (written) * written = 0;
  if (!rgb || !out || !written || !width || !height || width > 1048576u ||
      height > 1048576u || (channels != 3 && channels != 4))return CATS_NATIVE_BMP_INVALID;
  stride = ((size_t)width * 2u+3u) & ~(size_t)3u;
  if (stride > (SIZE_MAX - 66u) / height)return CATS_NATIVE_BMP_INVALID;
  need = 66u+stride * height;
  if (need > UINT32_MAX)return CATS_NATIVE_BMP_UNSUPPORTED;
  if (cap < need)return CATS_NATIVE_BMP_NOSPACE;
  memset(out, 0, 66u);
  out[0] = 'B';
  out[1] = 'M';
  cats_native_bmp__w32(out + 2, (uint32_t)need);
  cats_native_bmp__w32(out + 10, 66);
  cats_native_bmp__w32(out + 14, 40);
  cats_native_bmp__w32(out + 18, width);
  cats_native_bmp__w32(out + 22, height);
  cats_native_bmp__w16(out + 26, 1);
  cats_native_bmp__w16(out + 28, 16);
  cats_native_bmp__w32(out + 30, 3);
  cats_native_bmp__w32(out + 34, (uint32_t)(stride * height));
  cats_native_bmp__w32(out + 54, 0xf800);
  cats_native_bmp__w32(out + 58, 0x07e0);
  cats_native_bmp__w32(out + 62, 0x001f);
  pos = 66;
  for (y = 0; y < height; y++) {
    const uint8_t *line = rgb + (height - 1u-y) * (size_t)width * channels;
    memset(out + pos, 0, stride);
    for (x = 0; x < width; x++) {
      const uint8_t *p = line + x * channels;
      unsigned r = ((unsigned)p[0] * 31u+127u) / 255u;
      unsigned g = ((unsigned)p[1] * 63u+127u) / 255u;
      unsigned b = ((unsigned)p[2] * 31u+127u) / 255u;
      cats_native_bmp__w16(out + pos + 2 * x, (r << 11) | (g << 5) | b);
    }
    pos += stride;
  }
  *written = pos;
  return CATS_NATIVE_BMP_OK;
}
/* RGBA32 -> 32-bit BI_BITFIELDS with RGBA masks in the 56-byte DIB. */
static inline cats_native_bmp_status cats_native_bmp_encode_rgba_bitfields(const uint8_t *rgba,
    unsigned width, unsigned height, uint8_t *out, size_t cap, size_t *written)
{
  size_t stride, need, pos, x, y;
  if (written) * written = 0;
  if (!rgba || !out || !written || !width || !height || width > 1048576u || height > 1048576u)return CATS_NATIVE_BMP_INVALID;
  stride = (size_t)width * 4u;
  if (stride > (SIZE_MAX - 70u) / height)return CATS_NATIVE_BMP_INVALID;
  need = 70u+stride * height;
  if (need > UINT32_MAX)return CATS_NATIVE_BMP_UNSUPPORTED;
  if (cap < need)return CATS_NATIVE_BMP_NOSPACE;
  memset(out, 0, 70u);
  out[0] = 'B';
  out[1] = 'M';
  cats_native_bmp__w32(out + 2, (uint32_t)need);
  cats_native_bmp__w32(out + 10, 70);
  cats_native_bmp__w32(out + 14, 56);
  cats_native_bmp__w32(out + 18, width);
  cats_native_bmp__w32(out + 22, height);
  cats_native_bmp__w16(out + 26, 1);
  cats_native_bmp__w16(out + 28, 32);
  cats_native_bmp__w32(out + 30, 3);
  cats_native_bmp__w32(out + 34, (uint32_t)(stride * height));
  cats_native_bmp__w32(out + 54, 0x00ff0000);
  cats_native_bmp__w32(out + 58, 0x0000ff00);
  cats_native_bmp__w32(out + 62, 0x000000ff);
  cats_native_bmp__w32(out + 66, 0xff000000);
  pos = 70;
  for (y = 0; y < height; y++) {
    const uint8_t *line = rgba + (height - 1u-y) * stride;
    for (x = 0; x < width; x++) {
      const uint8_t *p = line + 4 * x;
      out[pos + 4 * x] = p[2];
      out[pos + 4 * x + 1] = p[1];
      out[pos + 4 * x + 2] = p[0];
      out[pos + 4 * x + 3] = p[3];
    }
    pos += stride;
  }
  *written = pos;
  return CATS_NATIVE_BMP_OK;
}
/* Encode 8-bit paletted RLE8 BMP. Input index plane is top-down with no stride.
 * RGB palette has 256*3 bytes; RLE runs are always legal (1..255).
 */
static inline cats_native_bmp_status cats_native_bmp_encode_rle8(const uint8_t *indices,
    unsigned width, unsigned height, const uint8_t *palette_rgb,
    uint8_t *out, size_t cap, size_t *written)
{
  size_t pos, y, x, k;
  if (written) * written = 0;
  if (!indices || !palette_rgb || !out || !written || !width || !height ||
      width > 1048576u || height > 1048576u ||
      (size_t)width > SIZE_MAX / (size_t)height)return CATS_NATIVE_BMP_INVALID;
  if (cap < 1078u)return CATS_NATIVE_BMP_NOSPACE;
  memset(out, 0, 1078);
  out[0] = 'B';
  out[1] = 'M';
  cats_native_bmp__w32(out + 10, 1078);
  cats_native_bmp__w32(out + 14, 40);
  cats_native_bmp__w32(out + 18, width);
  cats_native_bmp__w32(out + 22, height);
  cats_native_bmp__w16(out + 26, 1);
  cats_native_bmp__w16(out + 28, 8);
  cats_native_bmp__w32(out + 30, 1);
  cats_native_bmp__w32(out + 46, 256);
  for (k = 0; k < 256; k++) {
    out[54 + 4 * k] = palette_rgb[3 * k + 2];
    out[54 + 4 * k + 1] = palette_rgb[3 * k + 1];
    out[54 + 4 * k + 2] = palette_rgb[3 * k];
  }
  pos = 1078;
  for (y = 0; y < height; y++) {
    const uint8_t *in = indices + (height - 1u-y) * (size_t)width;
    for (x = 0; x < width;) {
      size_t count = 1;
      while (x + count < width && count < 255 && in[x + count] == in[x])count++;
      if (count >= 3) {
        if (pos > cap || cap - pos < 2)return CATS_NATIVE_BMP_NOSPACE;
        out[pos++] = (uint8_t)count;
        out[pos++] = in[x];
        x += count;
      } else {
        size_t start = x, run;
        x += count;
        while (x < width && x - start < 254) {
          run = 1;
          while (x + run < width && run < 255 && in[x + run] == in[x])run++;
          if (run >= 3)break;
          if (x + run - start > 254)break;
          x += run;
        }
        run = x - start;
        if (run >= 3) {
          size_t bytes = 2u+run + (run & 1u);
          if (pos > cap || bytes > cap - pos)return CATS_NATIVE_BMP_NOSPACE;
          out[pos++] = 0;
          out[pos++] = (uint8_t)run;
          memcpy(out + pos, in + start, run);
          pos += run;
          if (run & 1u)out[pos++] = 0;
        } else {
          while (start < x) {
            if (pos > cap || cap - pos < 2)return CATS_NATIVE_BMP_NOSPACE;
            out[pos++] = 1;
            out[pos++] = in[start++];
          }
        }
      }
    }
    if (pos > cap || cap - pos < 2)return CATS_NATIVE_BMP_NOSPACE;
    out[pos++] = 0;
    out[pos++] = 0;
  }
  if (pos > cap || cap - pos < 2)return CATS_NATIVE_BMP_NOSPACE;
  out[pos++] = 0;
  out[pos++] = 1;
  if (pos > UINT32_MAX)return CATS_NATIVE_BMP_UNSUPPORTED;
  cats_native_bmp__w32(out + 2, (uint32_t)pos);
  cats_native_bmp__w32(out + 34, (uint32_t)(pos - 1078u));
  *written = pos;
  return CATS_NATIVE_BMP_OK;
}
/* v193: real Windows BI_RLE4 encoding (16-color indexed BMP). Supports both
 * encoded pairs (including alternating A/B patterns) and absolute runs.
 * Paletted source indices are top-to-bottom, one index per input byte.
 * Palette is 16 RGB triplets, 48 bytes total. No heap or other codecs.
 */
static inline size_t cats_native_bmp_rle4_bound(unsigned width, unsigned height)
{
  size_t pixels, extra;
  if (!width || !height || width > 1048576u || height > 1048576u ||
      (size_t)width > SIZE_MAX / height)return 0;
  pixels = (size_t)width * height;
  if (pixels > (SIZE_MAX - 122u) / 2u || height > (SIZE_MAX - 122u-pixels * 2u) / 2u)return 0;
  extra = 122u+pixels * 2u+height * 2u;
  if (extra > UINT32_MAX)return 0;
  return extra;
}
static inline cats_native_bmp_status cats_native_bmp_encode_rle4(const uint8_t *indices,
    unsigned width, unsigned height, const uint8_t *palette_rgb,
    uint8_t *out, size_t cap, size_t *written)
{
  size_t pos, y, x, k;
  if (written) * written = 0;
  if (!indices || !palette_rgb || !out || !written ||
      !cats_native_bmp_rle4_bound(width, height))return CATS_NATIVE_BMP_INVALID;
  if (cap < 118u)return CATS_NATIVE_BMP_NOSPACE;
  memset(out, 0, 118u);
  out[0] = 'B';
  out[1] = 'M';
  cats_native_bmp__w32(out + 10, 118u);
  cats_native_bmp__w32(out + 14, 40u);
  cats_native_bmp__w32(out + 18, width);
  cats_native_bmp__w32(out + 22, height);
  cats_native_bmp__w16(out + 26, 1u);
  cats_native_bmp__w16(out + 28, 4u);
  cats_native_bmp__w32(out + 30, 2u);
  cats_native_bmp__w32(out + 46, 16u);
  for (k = 0; k < 16u; k++) {
    out[54u+4u * k] = palette_rgb[3u * k + 2u];
    out[54u+4u * k + 1u] = palette_rgb[3u * k + 1u];
    out[54u+4u * k + 2u] = palette_rgb[3u * k];
  }
  pos = 118u;
  for (y = 0; y < height; y++) {
    const uint8_t *in = indices + (height - 1u-y) * (size_t)width;
    for (x = 0; x < width;) {
      size_t count = 1;
      unsigned a = in[x], b = x + 1u < width ? in[x + 1u] : a;
      if (a > 15u || b > 15u)return CATS_NATIVE_BMP_INVALID;
      while (x + count < width && count < 255u && in[x + count] == (count & 1u ? b : a))count++;
      if (count >= 3u) {
        if (cap - pos < 2u)return CATS_NATIVE_BMP_NOSPACE;
        out[pos++] = (uint8_t)count;
        out[pos++] = (uint8_t)((a << 4) | b);
        x += count;
      } else {
        size_t start = x, run, bytes;
        x += count;
        while (x < width && x - start < 254u) {
          size_t n = 1;
          unsigned c = in[x], d = x + 1u < width ? in[x + 1u] : c;
          if (c > 15u || d > 15u)return CATS_NATIVE_BMP_INVALID;
          while (x + n < width && n < 255u && in[x + n] == (n & 1u ? d : c))n++;
          if (n >= 3u || x + n - start > 254u)break;
          x += n;
        }
        run = x - start;
        if (run >= 3u) {
          bytes = (run + 1u) / 2u;
          if (cap - pos < 2u+bytes + (bytes & 1u))return CATS_NATIVE_BMP_NOSPACE;
          out[pos++] = 0;
          out[pos++] = (uint8_t)run;
          for (k = 0; k < run; k++) {
            unsigned v = in[start + k];
            if (v > 15u)return CATS_NATIVE_BMP_INVALID;
            if ((k & 1u) == 0)out[pos] = (uint8_t)(v << 4);
            else {
              out[pos] = (uint8_t)(out[pos] | v);
              pos++;
            }
          }
          if (run & 1u)pos++; /* final high nibble byte */
          if (bytes & 1u)out[pos++] = 0;
        } else {
          while (start < x) {
            unsigned v = in[start++];
            if (v > 15u)return CATS_NATIVE_BMP_INVALID;
            if (cap - pos < 2u)return CATS_NATIVE_BMP_NOSPACE;
            out[pos++] = 1;
            out[pos++] = (uint8_t)((v << 4) | v);
          }
        }
      }
    }
    if (cap - pos < 2u)return CATS_NATIVE_BMP_NOSPACE;
    out[pos++] = 0;
    out[pos++] = 0; /* EOL */
  }
  if (cap - pos < 2u)return CATS_NATIVE_BMP_NOSPACE;
  out[pos++] = 0;
  out[pos++] = 1; /* EOB */
  if (pos > UINT32_MAX)return CATS_NATIVE_BMP_UNSUPPORTED;
  cats_native_bmp__w32(out + 2, (uint32_t)pos);
  cats_native_bmp__w32(out + 34, (uint32_t)(pos - 118u));
  *written = pos;
  return CATS_NATIVE_BMP_OK;
}


/* BMP 24/32-bit RGB/RGBA public codec. Decode produces RGBA8. */
static inline int cats_bmp_decode(const uint8_t *src, size_t bytes, uint8_t *rgba, size_t cap, cats_native_bmp_info *info)
{
  return cats_native_bmp_decode_rgba(src, bytes, rgba, cap, info);
}
static inline int cats_bmp_encode(const uint8_t *pixels, unsigned width, unsigned height, unsigned channels,
                                  uint8_t *dst, size_t cap, size_t *written)
{
  return cats_native_bmp_encode_rgb(pixels, width, height, channels, dst, cap, written);
}


/* v667: BI_JPEG (4) / BI_PNG (5) DIB payloads. Both are *decoded into
 * pixels* by the bundled native codecs, not merely extracted. To compile
 * the JPEG implementation in one C/C++ translation unit, define
 * CATS_BMP_EMBEDDED_IMPLEMENTATION before including this header. Other
 * translation units can include it normally. No libjpeg/libpng dependencies.
 * The original cats_native_bmp_decode_rgba / cats_bmp_decode ABI is unchanged. */
#if defined(CATS_BMP_EMBEDDED_IMPLEMENTATION) && !defined(CATS_JPEG_IMPLEMENTATION)
#define CATS_JPEG_IMPLEMENTATION
#endif

/* ---- inlined from cats_png.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_png.h - independent C99 PNG codec with built-in zlib/DEFLATE decoder.
 * Legacy caller-scratch APIs use no malloc. v1752 allocating convenience
 * APIs use standard C allocation only. No external zlib, libm, I/O or global mutable state.
 * Decode: PNG color types 0,2,3,4,6; depths 1/2/4/8/16 as permitted;
 *          tRNS, PLTE, all five filters and Adam7 interlacing.
 * Encode: RGB8/RGBA8 stored blocks (fast), v193 compact DEFLATE, and
 *         v205 indexed palette PNG (1/2/4/8-bit, PLTE, tRNS, Adam7);
 *         v210 true 16-bit gray/gray-alpha/RGB/RGBA with Adam7.
 * v211: exact 16-bit native-color decoder and animated PNG (APNG) encoder.
 * v212: APNG cropped subframes, SOURCE/OVER alpha, NONE/BACKGROUND/PREVIOUS disposal.
 * Scratch for decoding: sum(IDAT lengths) + sum(pass_height*(pass_rowbytes+1)).
 * Encoder and decoder are available directly after #include.
 */
#ifndef CATS_NATIVE_PNG_H
#define CATS_NATIVE_PNG_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_PNG_OK 0
#define CATS_NATIVE_PNG_BAD -1
#define CATS_NATIVE_PNG_NOSPACE -2
#define CATS_NATIVE_PNG_UNSUPPORTED -3
#define CATS_NATIVE_PNG_CRC -4
#define CATS_NATIVE_PNG_ZLIB -5

  typedef struct cats_native_png_info {
    uint32_t width, height;
    uint8_t depth, color, interlace;
    size_t compressed, raw, work_required, rgba_required;
  } cats_native_png_info;
  static uint32_t cats_native_png__u32(const uint8_t*p)
  {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
  }
  static void cats_native_png__put32(uint8_t*p, uint32_t x)
  {
    p[0] = (uint8_t)(x >> 24);
    p[1] = (uint8_t)(x >> 16);
    p[2] = (uint8_t)(x >> 8);
    p[3] = (uint8_t)x;
  }
  static uint32_t cats_native_png__crc(const uint8_t*p, size_t n)
  {
    uint32_t c = 0xffffffffu;
    size_t i;
    int k;
    for (i = 0; i < n; i++) {
      c ^= p[i];
      for (k = 0; k < 8; k++)c = (c >> 1) ^ ((0u-(c & 1u)) & 0xedb88320u);
    }
    return ~c;
  }
  static int cats_native_png__add(size_t a, size_t b, size_t *out)
  {
    if (b > SIZE_MAX - a)return 0;
    *out = a + b;
    return 1;
  }
  static int cats_native_png__mul(size_t a, size_t b, size_t *out)
  {
    if (a && b > SIZE_MAX / a)return 0;
    *out = a * b;
    return 1;
  }
  static uint32_t cats_native_png__pw(uint32_t w, unsigned start, unsigned step)
  {
    return w <= start ? 0 : 1u+(w - 1u-start) / step;
  }
  static const uint8_t cats_native_png__x0[7] = {0, 4, 0, 2, 0, 1, 0}, cats_native_png__y0[7] = {0, 0, 4, 0, 2, 0, 1};
  static const uint8_t cats_native_png__xs[7] = {8, 8, 4, 4, 2, 2, 1}, cats_native_png__ys[7] = {8, 8, 8, 4, 4, 2, 2};
  static unsigned cats_native_png__channels(unsigned color)
  {
    return color == 0 ? 1 : color == 2 ? 3 : color == 3 ? 1 : color == 4 ? 2 : color == 6 ? 4 : 0;
  }
  static int cats_native_png__layout(const cats_native_png_info *h, size_t *raw)
  {
    size_t total = 0, rowbits, rowbytes, pass, add;
    unsigned n = (h->interlace ? 7u : 1u), i, ch = cats_native_png__channels(h->color);
    if (!ch)return 0;
    for (i = 0; i < n; i++) {
      size_t w = h->interlace ? cats_native_png__pw(h->width, cats_native_png__x0[i], cats_native_png__xs[i]) : h->width;
      size_t height = h->interlace ? cats_native_png__pw(h->height, cats_native_png__y0[i], cats_native_png__ys[i]) : h->height;
      if (!w || !height)continue;
      if (!cats_native_png__mul(w, ch * h->depth, &rowbits) || !cats_native_png__add(rowbits, 7, &rowbits))return 0;
      rowbytes = rowbits / 8;
      if (!cats_native_png__add(rowbytes, 1, &rowbytes) || !cats_native_png__mul(height, rowbytes, &pass) || !cats_native_png__add(total, pass, &add))return 0;
      total = add;
    }
    *raw = total;
    return 1;
  }
  /* Validate PNG framing, chunk CRCs and layout. No input allocation. */
  static int cats_native_png__inspect(const uint8_t*png, size_t bytes, cats_native_png_info *info,
                                     size_t *stream_bytes)
  {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    size_t pos = 8, raw, comp = 0, rgba, need;
    unsigned color, depth;
    int seen_ihdr = 0, seen_iend = 0, seen_idat = 0, done_idat = 0, seen_plte = 0, seen_trns = 0;
    cats_native_png_info h;
    if (!png || !info || bytes < 8 || memcmp(png, sig, 8))return CATS_NATIVE_PNG_BAD;
    memset(&h, 0, sizeof(h));
    while (pos + 12 <= bytes) {
      uint32_t n = cats_native_png__u32(png + pos);
      const uint8_t *typ = png + pos + 4,*data = png + pos + 8;
      size_t next;
      if (!cats_native_png__add(pos, 12, &next) || !cats_native_png__add(next, n, &next) || next > bytes)return CATS_NATIVE_PNG_BAD;
      if (cats_native_png__crc(typ, (size_t)n + 4) != cats_native_png__u32(data + n))return CATS_NATIVE_PNG_CRC;
      if (!seen_ihdr && memcmp(typ, "IHDR", 4))return CATS_NATIVE_PNG_BAD;
      if (!memcmp(typ, "IHDR", 4)) {
        if (seen_ihdr || n != 13)return CATS_NATIVE_PNG_BAD;
        h.width = cats_native_png__u32(data);
        h.height = cats_native_png__u32(data + 4);
        depth = data[8];
        color = data[9];
        if (!h.width || !h.height || h.width > 65535u || h.height > 65535u || data[10] != 0 || data[11] != 0 || data[12] > 1)return CATS_NATIVE_PNG_UNSUPPORTED;
        if (!((color == 0 && (depth == 1 || depth == 2 || depth == 4 || depth == 8 || depth == 16)) ||
              (color == 3 && (depth == 1 || depth == 2 || depth == 4 || depth == 8)) ||
              ((color == 2 || color == 4 || color == 6) && (depth == 8 || depth == 16))))return CATS_NATIVE_PNG_UNSUPPORTED;
        h.color = (uint8_t)color;
        h.depth = (uint8_t)depth;
        h.interlace = data[12];
        seen_ihdr = 1;
      } else if (!memcmp(typ, "IDAT", 4)) {
        if (done_idat || !cats_native_png__add(comp, n, &comp))return CATS_NATIVE_PNG_BAD;
        seen_idat = 1;
      } else if (!memcmp(typ, "PLTE", 4)) {
        if (seen_plte || seen_idat || n == 0 || n > 768 || n % 3)return CATS_NATIVE_PNG_BAD;
        seen_plte = 1;
      } else if (!memcmp(typ, "tRNS", 4)) {
        if (seen_trns || seen_idat || ((h.color == 3) && !seen_plte))return CATS_NATIVE_PNG_BAD;
        if ((h.color == 0 && n != 2) || (h.color == 2 && n != 6) || (h.color == 3 && (n == 0 || n > 256)) || (h.color != 0 && h.color != 2 && h.color != 3))return CATS_NATIVE_PNG_BAD;
        seen_trns = 1;
      } else if (!memcmp(typ, "IEND", 4)) {
        if (n || !seen_idat)return CATS_NATIVE_PNG_BAD;
        if (stream_bytes) *stream_bytes = next;
        seen_iend = 1;
        break;
      } else {
        if (seen_idat)done_idat = 1;
        if (!(typ[0] & 32))return CATS_NATIVE_PNG_UNSUPPORTED; /* unknown critical chunk */
      }
      pos = next;
    }
    if (!seen_iend || (h.color == 3 && !seen_plte) || !comp)return CATS_NATIVE_PNG_BAD;
    if (!cats_native_png__layout(&h, &raw) || !cats_native_png__mul(h.width, h.height, &rgba) || !cats_native_png__mul(rgba, 4, &rgba) || !cats_native_png__add(comp, raw, &need))return CATS_NATIVE_PNG_NOSPACE;
    h.raw = raw;
    h.compressed = comp;
    h.work_required = need;
    h.rgba_required = rgba;
    *info = h;
    return 0;
  }

    static int cats_native_png_inspect(const uint8_t*png, size_t bytes, cats_native_png_info *info)
  {
    return cats_native_png__inspect(png, bytes, info, NULL);
  }

  typedef struct cats_native_png__bit {
    const uint8_t*p;
    size_t bytes, bit;
  } cats_native_png__bit;
  static int cats_native_png__get(cats_native_png__bit*b, unsigned n, uint32_t*out)
  {
    uint32_t v = 0;
    unsigned j;
    if (n > 24 || b->bit > b->bytes * 8 || n > b->bytes * 8 - b->bit)return 0;
    for (j = 0; j < n; j++)v |= ((uint32_t)((b->p[(b->bit + j) >> 3] >> ((b->bit + j) & 7)) & 1u)) << j;
    b->bit += n;
    *out = v;
    return 1;
  }
  typedef struct cats_native_png__node {
    int16_t child[2], symbol;
  } cats_native_png__node;
  typedef struct cats_native_png__huff {
    cats_native_png__node node[576];
    uint16_t fast[512];
    unsigned used;
  } cats_native_png__huff;
  static void cats_native_png__hinit(cats_native_png__huff*h)
  {
    h->used = 1;
    h->node[0].child[0] = h->node[0].child[1] = h->node[0].symbol = -1;
    memset(h->fast, 0, sizeof(h->fast));
  }
  static int cats_native_png__hbuild(cats_native_png__huff*h, const uint8_t*lens, unsigned count)
  {
    unsigned sizes[16] = {0}, next[16] = {0}, i, k, c, max = 0;
    int left = 1;
    if (count > 288)return 0;
    cats_native_png__hinit(h);
    for (i = 0; i < count; i++) {
      if (lens[i] > 15)return 0;
      sizes[lens[i]]++;
      if (lens[i] > max)max = lens[i];
    }
    if (!max)return 1;
    sizes[0] = 0;
    for (k = 1; k <= 15; k++) {
      left = left * 2 - (int)sizes[k];
      if (left < 0)return 0;
    }
    c = 0;
    for (k = 1; k <= 15; k++) {
      c = (c + sizes[k - 1]) * 2;
      next[k] = c;
    }
    for (i = 0; i < count; i++)if (lens[i]) {
        int at = 0;
        unsigned n = lens[i], v = next[n]++;
        if (n <= 9) {
          unsigned j, key = 0;
          for (j = 0; j < n; j++)key |= ((v >> (n - 1 - j)) & 1u) << j;
          for (j = key; j < 512; j += (1u << n))h->fast[j] = (uint16_t)((n << 9) | i);
        }

        for (k = 0; k < n; k++) {
          unsigned bit = (v >> (n - 1 - k)) & 1u;
          int16_t sub = h->node[at].child[bit];
          if (sub == -1) {
            if (h->used >= 576)return 0;
            sub = (int16_t)h->used++;
            h->node[at].child[bit] = sub;
            h->node[sub].child[0] = h->node[sub].child[1] = h->node[sub].symbol = -1;
          }
          at = sub;
        }
        if (h->node[at].symbol != -1)return 0;
        h->node[at].symbol = (int16_t)i;
      }
    return 1;
  }
  static int cats_native_png__hread(cats_native_png__bit*b, const cats_native_png__huff*h, unsigned *v)
  {
    unsigned i;
    int at = 0;
    uint32_t bit;
    if (b->bytes >= 2 && b->bit <= b->bytes * 8 - 9) {
      size_t bp = b->bit >> 3;
      unsigned word = (unsigned)b->p[bp] | ((unsigned)b->p[bp + 1] << 8);
      unsigned ix = (word >> (b->bit & 7)) & 511u;
      uint16_t entry = h->fast[ix];
      if (entry) {
        b->bit += entry >> 9;
        *v = entry & 511u;
        return 1;
      }
    }
    for (i = 0; i < 16; i++) {
      if (h->node[at].symbol >= 0) {
        *v = (unsigned)h->node[at].symbol;
        return 1;
      }
      if (!cats_native_png__get(b, 1, &bit))return 0;
      at = h->node[at].child[bit];
      if (at < 0)return 0;
    }
    return 0;
  }
  static uint32_t cats_native_png__adler(const uint8_t*p, size_t n)
  {
    uint32_t s1 = 1, s2 = 0;
    size_t i;
    for (i = 0; i < n; i++) {
      s1 += p[i];
      s2 += s1;
      if ((i & 4095u) == 4095u) {
        s1 %= 65521u;
        s2 %= 65521u;
      }
    }
    s1 %= 65521u;
    s2 %= 65521u;
    return s2 << 16 | s1;
  }
  static int cats_native_png__inflate(const uint8_t*src, size_t sn, uint8_t*dst, size_t cap)
  {
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    static const uint16_t lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t db[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t de[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    cats_native_png__bit b;
    cats_native_png__huff lit, dist, code;
    size_t n = 0;
    uint32_t tmp, final = 0;
    if (sn < 6 || sn - 6 > SIZE_MAX / 8 || src[0] % 16 != 8 || (src[0] >> 4) > 7 || (((unsigned)src[0] << 8) | src[1]) % 31 || src[1] & 32)return CATS_NATIVE_PNG_ZLIB;
    b.p = src + 2;
    b.bytes = sn - 6;
    b.bit = 0;
    while (!final) {
      unsigned typ, sym;
      if (!cats_native_png__get(&b, 1, &final) || !cats_native_png__get(&b, 2, &tmp))return CATS_NATIVE_PNG_ZLIB;
      typ = (unsigned)tmp;
      if (typ == 0) {
        unsigned len, nlen;
        b.bit = (b.bit + 7u) & ~(size_t)7u;
        if (!cats_native_png__get(&b, 16, &tmp))return CATS_NATIVE_PNG_ZLIB;
        len = (unsigned)tmp;
        if (!cats_native_png__get(&b, 16, &tmp))return CATS_NATIVE_PNG_ZLIB;
        nlen = (unsigned)tmp;
        if (((len ^ nlen) & 65535u) != 65535u || len > cap - n)return CATS_NATIVE_PNG_ZLIB;
        while (len--) {
          if (!cats_native_png__get(&b, 8, &tmp))return CATS_NATIVE_PNG_ZLIB;
          dst[n++] = (uint8_t)tmp;
        }
      } else if (typ == 1 || typ == 2) {
        uint8_t ls[288] = {0}, ds[32] = {0};
        unsigned i, hlit = 288, hdist = 32;
        if (typ == 1) {
          for (i = 0; i < 144; i++)ls[i] = 8;
          for (; i < 256; i++)ls[i] = 9;
          for (; i < 280; i++)ls[i] = 7;
          for (; i < 288; i++)ls[i] = 8;
          for (i = 0; i < 32; i++)ds[i] = 5;
        } else {
          uint8_t cl[19] = {0}, all[320] = {0};
          unsigned hclen, j = 0;
          if (!cats_native_png__get(&b, 5, &tmp))return CATS_NATIVE_PNG_ZLIB;
          hlit = (unsigned)tmp + 257;
          if (!cats_native_png__get(&b, 5, &tmp))return CATS_NATIVE_PNG_ZLIB;
          hdist = (unsigned)tmp + 1;
          if (!cats_native_png__get(&b, 4, &tmp))return CATS_NATIVE_PNG_ZLIB;
          hclen = (unsigned)tmp + 4;
          if (hlit > 286 || hdist > 32)return CATS_NATIVE_PNG_ZLIB;
          for (i = 0; i < hclen; i++) {
            if (!cats_native_png__get(&b, 3, &tmp))return CATS_NATIVE_PNG_ZLIB;
            cl[order[i]] = (uint8_t)tmp;
          }
          if (!cats_native_png__hbuild(&code, cl, 19))return CATS_NATIVE_PNG_ZLIB;
          while (j < hlit + hdist) {
            unsigned sym2, count, value;
            if (!cats_native_png__hread(&b, &code, &sym2))return CATS_NATIVE_PNG_ZLIB;
            if (sym2 <= 15) {
              all[j++] = (uint8_t)sym2;
              continue;
            }
            if (sym2 == 16) {
              if (j == 0 || !cats_native_png__get(&b, 2, &tmp))return CATS_NATIVE_PNG_ZLIB;
              count = (unsigned)tmp + 3;
              value = all[j - 1];
            } else if (sym2 == 17) {
              if (!cats_native_png__get(&b, 3, &tmp))return CATS_NATIVE_PNG_ZLIB;
              count = (unsigned)tmp + 3;
              value = 0;
            } else if (sym2 == 18) {
              if (!cats_native_png__get(&b, 7, &tmp))return CATS_NATIVE_PNG_ZLIB;
              count = (unsigned)tmp + 11;
              value = 0;
            } else return CATS_NATIVE_PNG_ZLIB;
            if (count > hlit + hdist - j)return CATS_NATIVE_PNG_ZLIB;
            while (count--)all[j++] = (uint8_t)value;
          }
          memcpy(ls, all, hlit);
          memcpy(ds, all + hlit, hdist);
        }
        if (!ls[256] || !cats_native_png__hbuild(&lit, ls, hlit) || !cats_native_png__hbuild(&dist, ds, hdist))return CATS_NATIVE_PNG_ZLIB;
        for (;;) {
          if (!cats_native_png__hread(&b, &lit, &sym))return CATS_NATIVE_PNG_ZLIB;
          if (sym < 256) {
            if (n >= cap)return CATS_NATIVE_PNG_ZLIB;
            dst[n++] = (uint8_t)sym;
          } else if (sym == 256)break;
          else {
            unsigned len, dis, j, symd;
            uint32_t ext;
            if (sym < 257 || sym > 285)return CATS_NATIVE_PNG_ZLIB;
            sym -= 257;
            len = lb[sym];
            if (le[sym]) {
              if (!cats_native_png__get(&b, le[sym], &ext))return CATS_NATIVE_PNG_ZLIB;
              len += ext;
            }
            if (!cats_native_png__hread(&b, &dist, &symd) || symd >= 30)return CATS_NATIVE_PNG_ZLIB;
            dis = db[symd];
            if (de[symd]) {
              if (!cats_native_png__get(&b, de[symd], &ext))return CATS_NATIVE_PNG_ZLIB;
              dis += ext;
            }
            if (dis > n || len > cap - n)return CATS_NATIVE_PNG_ZLIB;
            for (j = 0; j < len; j++) {
              dst[n] = dst[n - dis];
              n++;
            }
          }
        }
      } else return CATS_NATIVE_PNG_ZLIB;
    }
    if (n != cap || cats_native_png__adler(dst, n) != cats_native_png__u32(src + sn - 4))return CATS_NATIVE_PNG_ZLIB;
    /* ensure deflate stream doesn't trail extra unconsumed bytes */
    if (((b.bit + 7u) / 8u) != b.bytes)return CATS_NATIVE_PNG_ZLIB;
    return CATS_NATIVE_PNG_OK;
  }
  static int cats_native_png__paeth(int a, int b, int c)
  {
    int p = a + b - c, da = p - a, db = p - b, dc = p - c;
    if (da < 0)da = -da;
    if (db < 0)db = -db;
    if (dc < 0)dc = -dc;
    return da <= db && da <= dc ? a : db <= dc ? b : c;
  }
  static int cats_native_png__unfilter(uint8_t *row, const uint8_t *prev, size_t n, unsigned bpp, unsigned type)
  {
    size_t i;
    int x, a, b, c, p;
    if (type > 4)return 0;
    for (i = 0; i < n; i++) {
      a = i >= bpp ? row[i - bpp] : 0;
      b = prev ? prev[i] : 0;
      c = prev && i >= bpp ? prev[i - bpp] : 0;
      p = type == 0 ? 0 : type == 1 ? a : type == 2 ? b : type == 3 ? (a + b) / 2 : cats_native_png__paeth(a, b, c);
      x = (int)row[i] + p;
      row[i] = (uint8_t)x;
    }
    return 1;
  }
  static unsigned cats_native_png__sample(const uint8_t *row, size_t i, unsigned depth)
  {
    if (depth == 8)return row[i];
    if (depth == 16)return ((unsigned)row[2 * i] << 8) | row[2 * i + 1];
    return (row[i * depth / 8] >> (8 - depth - (unsigned)(i * depth % 8))) & ((1u << depth) -1u);
  }
  static uint8_t cats_native_png__u8(unsigned x, unsigned depth)
  {
    return depth == 16 ? (uint8_t)(x >> 8) : depth == 8 ? (uint8_t)x : (uint8_t)((x * 255u+((1u << depth) -1u) / 2) / ((1u << depth) -1u));
  }
  static void cats_native_png__pixel(const cats_native_png_info*h, const uint8_t *row, size_t col, const uint8_t *pal, unsigned pn, const uint8_t *trns, size_t tn, uint8_t *dst)
  {
    unsigned a = 255, x, y, z, depth = h->depth;
    if (h->color == 0) {
      x = cats_native_png__sample(row, col, depth);
      dst[0] = dst[1] = dst[2] = cats_native_png__u8(x, depth);
      if (tn == 2 && x == ((unsigned)trns[0] << 8 | trns[1]))a = 0;
    } else if (h->color == 3) {
      x = cats_native_png__sample(row, col, depth);
      if (x >= pn) {
        dst[0] = dst[1] = dst[2] = 0;
        a = 0;
      } else {
        dst[0] = pal[x * 3];
        dst[1] = pal[x * 3 + 1];
        dst[2] = pal[x * 3 + 2];
        if (x < tn)a = trns[x];
      }
    } else {
      unsigned ch = cats_native_png__channels(h->color);
      x = cats_native_png__sample(row, col * ch, depth);
      if (h->color == 4) {
        a = cats_native_png__u8(cats_native_png__sample(row, col * 2 + 1, depth), depth);
        dst[0] = dst[1] = dst[2] = cats_native_png__u8(x, depth);
      } else {
        y = cats_native_png__sample(row, col * ch + 1, depth);
        z = cats_native_png__sample(row, col * ch + 2, depth);
        dst[0] = cats_native_png__u8(x, depth);
        dst[1] = cats_native_png__u8(y, depth);
        dst[2] = cats_native_png__u8(z, depth);
        if (h->color == 6)a = cats_native_png__u8(cats_native_png__sample(row, col * 4 + 3, depth), depth);
        else if (tn == 6 && x == ((unsigned)trns[0] << 8 | trns[1]) && y == ((unsigned)trns[2] << 8 | trns[3]) && z == ((unsigned)trns[4] << 8 | trns[5]))a = 0;
      }
    }
    dst[3] = (uint8_t)a;
  }
  /* Use cats_native_png_inspect() first to allocate `rgba` and `work` buffers. */
  static inline int cats_native_png_decode_rgba(const uint8_t*png, size_t bytes, uint8_t *rgba, size_t rgba_cap,
      uint8_t *work, size_t work_cap, cats_native_png_info *info)
  {
    cats_native_png_info h;
    size_t pos = 8, at = 0, offset = 0, i;
    uint8_t pal[768] = {0}, trns[256] = {0};
    unsigned pn = 0;
    size_t tn = 0;
    int ret;
    if (!rgba || !work)return CATS_NATIVE_PNG_BAD;
    ret = cats_native_png__inspect(png, bytes, &h, &bytes);
    if (ret)return ret;
    if (rgba_cap < h.rgba_required || work_cap < h.work_required)return CATS_NATIVE_PNG_NOSPACE;
    memset(rgba, 0, h.rgba_required);
    while (pos + 12 <= bytes) {
      size_t n = cats_native_png__u32(png + pos);
      const uint8_t *t = png + pos + 4,*v = png + pos + 8;
      if (!memcmp(t, "IDAT", 4)) {
        memcpy(work + at, v, n);
        at += n;
      } else if (!memcmp(t, "PLTE", 4)) {
        pn = (unsigned)n / 3;
        memcpy(pal, v, n);
      } else if (!memcmp(t, "tRNS", 4)) {
        if (n > 256)return CATS_NATIVE_PNG_BAD;
        tn = n;
        memcpy(trns, v, n);
      }
      pos += 12 + n;
    }
    if (h.color == 3 && tn > pn)return CATS_NATIVE_PNG_BAD;
    if ((h.color == 0 && tn != 0 && tn != 2) || (h.color == 2 && tn != 0 && tn != 6) || ((h.color == 4 || h.color == 6) && tn))return CATS_NATIVE_PNG_BAD;
    ret = cats_native_png__inflate(work, h.compressed, work + h.compressed, h.raw);
    if (ret)return ret;
    for (i = 0; i < (h.interlace ? 7u : 1u); i++) {
      uint32_t w = h.interlace ? cats_native_png__pw(h.width, cats_native_png__x0[i], cats_native_png__xs[i]) : h.width;
      uint32_t height = h.interlace ? cats_native_png__pw(h.height, cats_native_png__y0[i], cats_native_png__ys[i]) : h.height;
      unsigned ch = cats_native_png__channels(h.color), bpp = (ch * h.depth + 7) / 8, ys = h.interlace ? cats_native_png__ys[i] : 1, xs = h.interlace ? cats_native_png__xs[i] : 1;
      size_t rowbytes = ((size_t)w * ch * h.depth + 7) / 8;
      const uint8_t *prev = NULL;
      uint32_t y, x;
      if (!w || !height)continue;
      if (!bpp)bpp = 1;
      for (y = 0; y < height; y++) {
        uint8_t *r = work + h.compressed + offset + 1;
        unsigned filter = work[h.compressed + offset];
        uint32_t dy = (h.interlace ? cats_native_png__y0[i] : 0) + y * ys;
        if (!cats_native_png__unfilter(r, prev, rowbytes, bpp, filter))return CATS_NATIVE_PNG_BAD;
        for (x = 0; x < w; x++) {
          uint32_t dx = (h.interlace ? cats_native_png__x0[i] : 0) + x * xs;
          cats_native_png__pixel(&h, r, x, pal, pn, trns, tn, rgba + 4 * ((size_t)dy * h.width + dx));
        }
        prev = r;
        offset += rowbytes + 1;
      }
    }
    if (offset != h.raw)return CATS_NATIVE_PNG_BAD;
    if (info) * info = h;
    return CATS_NATIVE_PNG_OK;
  }
  /* Bounds-safe RGB8/RGBA8 writer; `stride` is bytes per source row.
   * Uses no-compression stored DEFLATE to favor speed and remove all zlib dependencies.
   * Caller supplies output capacity; returns required size with cats_native_png_encode_bound(). */
  static size_t cats_native_png_encode_bound(uint32_t w, uint32_t h, unsigned channels)
  {
    size_t row, raw, blocks, idat, cap;
    if (!w || !h || (channels != 3 && channels != 4) || !cats_native_png__mul(w, channels, &row) ||
        !cats_native_png__add(row, 1, &row) || !cats_native_png__mul(row, h, &raw) || raw > UINT32_MAX ||
        !cats_native_png__add(raw, 65534, &blocks))return 0;
    blocks /= 65535;
    if (!cats_native_png__mul(blocks, 5, &blocks) || !cats_native_png__add(raw, blocks, &idat) || !cats_native_png__add(idat, 6, &idat) || idat > UINT32_MAX ||
        !cats_native_png__add(idat, 57, &cap))return 0;
    return cap;
  }
  static int cats_native_png_encode(const uint8_t*rgb, size_t stride, uint32_t w, uint32_t h, unsigned channels,
                                    uint8_t*out, size_t cap, size_t*written)
  {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    size_t need, rowsz, raw, ptr = 0, at = 0, block, idat_pos, idat_start, rem, j;
    uint32_t ad1 = 1, ad2 = 0;
    if (!rgb || !out || !written)return CATS_NATIVE_PNG_BAD;
    need = cats_native_png_encode_bound(w, h, channels);
    if (!need)return CATS_NATIVE_PNG_UNSUPPORTED;
    if (cap < need)return CATS_NATIVE_PNG_NOSPACE;
    rowsz = (size_t)w * channels;
    raw = (rowsz + 1) * h;
    if (stride < rowsz)return CATS_NATIVE_PNG_BAD;
    memcpy(out, sig, 8);
    ptr = 8;
    cats_native_png__put32(out + ptr, 13);
    memcpy(out + ptr + 4, "IHDR", 4);
    cats_native_png__put32(out + ptr + 8, w);
    cats_native_png__put32(out + ptr + 12, h);
    out[ptr + 16] = 8;
    out[ptr + 17] = channels == 3 ? 2 : 6;
    out[ptr + 18] = out[ptr + 19] = out[ptr + 20] = 0;
    cats_native_png__put32(out + ptr + 21, cats_native_png__crc(out + ptr + 4, 17));
    ptr += 25;
    idat_pos = ptr;
    ptr += 8;
    idat_start = ptr;
    out[ptr++] = 0x78;
    out[ptr++] = 0x01;
    rem = raw;
    while (rem) {
      block = rem > 65535 ? 65535 : rem;
      out[ptr++] = (uint8_t)(rem == block);
      out[ptr++] = (uint8_t)block;
      out[ptr++] = (uint8_t)(block >> 8);
      out[ptr++] = (uint8_t)~block;
      out[ptr++] = (uint8_t)(~block >> 8);
      for (j = 0; j < block; j++) {
        size_t py = at / (rowsz + 1), px = at % (rowsz + 1);
        uint8_t v = px ? rgb[py * stride + px - 1] : 0;
        out[ptr++] = v;
        at++;
        ad1 += v;
        ad2 += ad1;
        if ((at & 4095u) == 0) {
          ad1 %= 65521;
          ad2 %= 65521;
        }
      }
      rem -= block;
    }
    ad1 %= 65521;
    ad2 %= 65521;
    cats_native_png__put32(out + ptr, (ad2 << 16) | ad1);
    ptr += 4;
    cats_native_png__put32(out + idat_pos, (uint32_t)(ptr - idat_start));
    memcpy(out + idat_pos + 4, "IDAT", 4);
    cats_native_png__put32(out + ptr, cats_native_png__crc(out + idat_pos + 4, ptr - idat_pos - 4));
    ptr += 4;
    cats_native_png__put32(out + ptr, 0);
    memcpy(out + ptr + 4, "IEND", 4);
    cats_native_png__put32(out + ptr + 8, cats_native_png__crc(out + ptr + 4, 4));
    ptr += 12;
    if (ptr != need)return CATS_NATIVE_PNG_BAD;
    *written = ptr;
    return CATS_NATIVE_PNG_OK;
  }
  /* v193: compact, independent PNG encoder: adaptive PNG scanline filtering plus
   * zlib/DEFLATE fixed Huffman and 32 KiB LZ77. No malloc or external zlib.
   * Caller supplies a filtered-scanline byte buffer and a 32768-slot hash table.
   * Existing cats_native_png_encode() remains the original fast stored-block encoder.
   * RFC 1950, RFC 1951, PNG filtering (ISO/IEC 15948).
   */
#define CATS_NATIVE_PNG_DEFLATE_HASH_SIZE 32768u
  static inline size_t cats_native_png_deflate_scratch_bound(uint32_t w, uint32_t h, unsigned channels)
  {
    size_t row, raw;
    if (!w || !h || (channels != 3 && channels != 4) ||
        !cats_native_png__mul((size_t)w, (size_t)channels, &row) ||
        !cats_native_png__add(row, 1u, &row) || !cats_native_png__mul(row, (size_t)h, &raw) ||
        raw > (size_t)INT32_MAX)return 0;
    return raw;
  }
  /* Conservative worst-case: 9 bits/literal, fixed block overhead and PNG chunks. */
  static inline size_t cats_native_png_deflate_bound(uint32_t w, uint32_t h, unsigned channels)
  {
    size_t raw = cats_native_png_deflate_scratch_bound(w, h, channels), extra;
    if (!raw || !cats_native_png__add(raw / 4u, 256u, &extra) || !cats_native_png__add(raw, extra, &extra) ||
        extra > UINT32_MAX || !cats_native_png__add(extra, 57u, &extra))return 0;
    return extra;
  }
  typedef struct cats_native_png__bw {
    uint8_t *p;
    size_t n, cap;
    uint64_t bits;
    unsigned pending;
  } cats_native_png__bw;
  static inline int cats_native_png__bw_write(cats_native_png__bw*w, unsigned value, unsigned count)
  {
    if (count > 16 || w->pending > 48)return 0;
    w->bits |= (uint64_t)value << w->pending;
    w->pending += count;
    while (w->pending >= 8) {
      if (w->n >= w->cap)return 0;
      w->p[w->n++] = (uint8_t)w->bits;
      w->bits >>= 8;
      w->pending -= 8;
    }
    return 1;
  }
  static inline unsigned cats_native_png__reverse(unsigned c, unsigned len)
  {
    unsigned r = 0, i;
    for (i = 0; i < len; i++) {
      r = (r << 1) | (c & 1u);
      c >>= 1;
    }
    return r;
  }
  static inline int cats_native_png__lit(cats_native_png__bw*w, unsigned s)
  {
    unsigned code, n;
    if (s <= 143u) {
      code = 48u+s;
      n = 8;
    } else if (s <= 255u) {
      code = 400u+(s - 144u);
      n = 9;
    } else if (s <= 279u) {
      code = s - 256u;
      n = 7;
    } else if (s <= 287u) {
      code = 192u+(s - 280u);
      n = 8;
    } else return 0;
    return cats_native_png__bw_write(w, cats_native_png__reverse(code, n), n);
  }
  static inline int cats_native_png__match(cats_native_png__bw*w, unsigned length, unsigned distance)
  {
    static const uint16_t lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const uint8_t le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const uint16_t db[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const uint8_t de[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    unsigned l = 0, d = 0;
    if (length < 3 || length > 258 || distance < 1 || distance > 32768)return 0;
    while (l < 28u && length >= lb[l + 1u])l++;
    while (d < 29u && distance >= db[d + 1u])d++;
    return cats_native_png__lit(w, 257u+l) &&
           cats_native_png__bw_write(w, length - lb[l], le[l]) &&
           cats_native_png__bw_write(w, cats_native_png__reverse(d, 5u), 5u) &&
           cats_native_png__bw_write(w, distance - db[d], de[d]);
  }
  static inline unsigned cats_native_png__hash3(const uint8_t*p)
  {
    return ((unsigned)p[0] * 251u+(unsigned)p[1] * 139u+(unsigned)p[2] * 317u) & 32767u;
  }
  static inline int cats_native_png__deflate_fixed(const uint8_t*raw, size_t n, uint8_t*out, size_t cap,
      int32_t *last, size_t hash_count, size_t *used)
  {
    cats_native_png__bw w;
    size_t i;
    uint32_t a = 1, b = 0;
    if (!raw || !out || !last || !used || hash_count < 32768u || n > (size_t)INT32_MAX || cap < 8)return 0;
    out[0] = 0x78;
    out[1] = 0x01;
    w.p = out;
    w.cap = cap;
    w.n = 2;
    w.pending = 0;
    w.bits = 0;
    for (i = 0; i < 32768u; i++)last[i] = -1;
    for (i = 0; i < n; i++) {
      a += raw[i];
      b += a;
      if ((i & 4095u) == 4095u) {
        a %= 65521u;
        b %= 65521u;
      }
    }
    a %= 65521u;
    b %= 65521u;
    if (!cats_native_png__bw_write(&w, 3u, 3u))return 0; /* BFINAL=1 BTYPE=fixed */
    for (i = 0; i < n;) {
      size_t best = 0, j;
      unsigned dist = 0;
      if (n - i >= 3) {
        unsigned hash = cats_native_png__hash3(raw + i);
        int32_t at = last[hash];
        last[hash] = (int32_t)i;
        if (at >= 0 && (size_t)at < i && i - (size_t)at <= 32768u) {
          size_t lim = n - i;
          if (lim > 258u)lim = 258u;
          for (j = 0; j < lim && raw[(size_t)at + j] == raw[i + j]; j++) {}
          if (j >= 3) {
            best = j;
            dist = (unsigned)(i - (size_t)at);
          }
        }
      }
      if (best) {
        if (!cats_native_png__match(&w, (unsigned)best, dist))return 0;
        for (j = 1; j < best; j++)if (n - i - j >= 3) {
            last[cats_native_png__hash3(raw + i + j)] = (int32_t)(i + j);
          }
        i += best;
      } else {
        if (!cats_native_png__lit(&w, raw[i]))return 0;
        i++;
      }
    }
    if (!cats_native_png__lit(&w, 256u))return 0;
    if (w.pending) {
      if (w.n >= cap)return 0;
      out[w.n++] = (uint8_t)w.bits;
    }
    if (cap - w.n < 4u)return 0;
    cats_native_png__put32(out + w.n, (b << 16) | a);
    w.n += 4u;
    *used = w.n;
    return 1;
  }
  /* Filter each scanline independently. The caller-owned filtered buffer has
   * exactly cats_native_png_deflate_scratch_bound() bytes; hash has >=32768 int32_t slots.
   * Output capacity cats_native_png_deflate_bound() is always sufficient for supported images.
   */
  static inline int cats_native_png_encode_deflate(const uint8_t *rgb, size_t stride, uint32_t w, uint32_t h,
      unsigned channels, uint8_t *out, size_t cap, size_t *written,
      uint8_t *filtered, size_t filtered_cap, int32_t *hash, size_t hash_count)
  {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    size_t raw = cats_native_png_deflate_scratch_bound(w, h, channels), bound = cats_native_png_deflate_bound(w, h, channels);
    size_t rowbytes, y, ptr = 0, idat_pos, zbytes;
    if (written) * written = 0;
    if (!rgb || !out || !written || !filtered || !hash || !raw || !bound ||
        filtered_cap < raw || hash_count < 32768u)return CATS_NATIVE_PNG_BAD;
    rowbytes = (size_t)w * channels;
    if (stride < rowbytes)return CATS_NATIVE_PNG_BAD;
    if (cap < bound)return CATS_NATIVE_PNG_NOSPACE;
    for (y = 0; y < h; y++) {
      const uint8_t *r = rgb + y * stride,*p = y ? rgb + (y - 1u) * stride : NULL;
      uint64_t counts[5] = {0, 0, 0, 0, 0};
      size_t x;
      unsigned choice = 0, f;
      uint8_t *dst = filtered + y * (rowbytes + 1u);
      for (x = 0; x < rowbytes; x++) {
        unsigned a = x >= channels ? r[x - channels] : 0u, b = p ? p[x] : 0u, c = p && x >= channels ? p[x - channels] : 0u;
        unsigned pred[5] = {0u, a, b, (a + b) / 2u, (unsigned)cats_native_png__paeth((int)a, (int)b, (int)c)};
        for (f = 0; f < 5; f++) {
          unsigned delta = ((unsigned)r[x] - pred[f]) & 255u;
          counts[f] += delta < 128u ? delta : 256u-delta;
        }
      }
      for (f = 1; f < 5; f++)if (counts[f] < counts[choice])choice = f;
      dst[0] = (uint8_t)choice;
      for (x = 0; x < rowbytes; x++) {
        unsigned a = x >= channels ? r[x - channels] : 0u, b = p ? p[x] : 0u, c = p && x >= channels ? p[x - channels] : 0u;
        unsigned pred = choice == 0 ? 0u : choice == 1 ? a : choice == 2 ? b : choice == 3 ? (a + b) / 2u : (unsigned)cats_native_png__paeth((int)a, (int)b, (int)c);
        dst[1u+x] = (uint8_t)((unsigned)r[x] - pred);
      }
    }
    memcpy(out, sig, 8);
    ptr = 8;
    cats_native_png__put32(out + ptr, 13);
    memcpy(out + ptr + 4, "IHDR", 4);
    cats_native_png__put32(out + ptr + 8, w);
    cats_native_png__put32(out + ptr + 12, h);
    out[ptr + 16] = 8;
    out[ptr + 17] = channels == 3 ? 2 : 6;
    out[ptr + 18] = out[ptr + 19] = out[ptr + 20] = 0;
    cats_native_png__put32(out + ptr + 21, cats_native_png__crc(out + ptr + 4, 17));
    ptr += 25;
    idat_pos = ptr;
    ptr += 8;
    if (!cats_native_png__deflate_fixed(filtered, raw, out + ptr, cap - ptr - 16u, hash, hash_count, &zbytes))return CATS_NATIVE_PNG_NOSPACE;
    ptr += zbytes;
    cats_native_png__put32(out + idat_pos, (uint32_t)zbytes);
    memcpy(out + idat_pos + 4, "IDAT", 4);
    cats_native_png__put32(out + ptr, cats_native_png__crc(out + idat_pos + 4, zbytes + 4u));
    ptr += 4;
    cats_native_png__put32(out + ptr, 0);
    memcpy(out + ptr + 4, "IEND", 4);
    cats_native_png__put32(out + ptr + 8, cats_native_png__crc(out + ptr + 4, 4));
    ptr += 12;
    /* Random/noisy scanlines: fall back to the original stored-block encoder
     * when fixed Huffman is no smaller. This bounds output growth. */
    if (ptr >= cats_native_png_encode_bound(w, h, channels))
      return cats_native_png_encode(rgb, stride, w, h, channels, out, cap, written);
    *written = ptr;
    return CATS_NATIVE_PNG_OK;
  }

  /* v205: native indexed PNG encoder. MSB-first packed indices (1/2/4/8 bits),
   * optional PLTE/tRNS and Adam7, adaptive filters and RFC1951 fixed Huffman.
   * The caller owns scratch and hash: no heap, external zlib, or global state.
   * Input indices are unpacked (one uint8_t per pixel, even at depth <8).
   */
  static inline size_t cats_native_png_indexed_scratch_bound(uint32_t w, uint32_t h,
      unsigned bit_depth, unsigned interlace)
  {
    cats_native_png_info info;
    size_t raw, rowbits, row, tworow, result;
    if (!w || !h || w > 65535u || h > 65535u ||
        (bit_depth != 1u && bit_depth != 2u && bit_depth != 4u && bit_depth != 8u) || interlace > 1u)return 0;
    memset(&info, 0, sizeof(info));
    info.width = w;
    info.height = h;
    info.depth = (uint8_t)bit_depth;
    info.color = 3;
    info.interlace = (uint8_t)interlace;
    if (!cats_native_png__layout(&info, &raw) || raw > (size_t)INT32_MAX)return 0;
    if (!cats_native_png__mul((size_t)w, bit_depth, &rowbits) ||
        !cats_native_png__add(rowbits, 7u, &rowbits))return 0;
    row = rowbits / 8u;
    if (!cats_native_png__mul(row, 2u, &tworow) || !cats_native_png__add(raw, tworow, &result))return 0;
    return result;
  }
  /* Conservatively accommodates fixed Huffman worst-case and all PNG chunks. */
  static inline size_t cats_native_png_indexed_bound(uint32_t w, uint32_t h,
      unsigned bit_depth, unsigned interlace)
  {
    cats_native_png_info info;
    size_t raw, estimate;
    if (!cats_native_png_indexed_scratch_bound(w, h, bit_depth, interlace))return 0;
    memset(&info, 0, sizeof(info));
    info.width = w;
    info.height = h;
    info.depth = (uint8_t)bit_depth;
    info.color = 3;
    info.interlace = (uint8_t)interlace;
    if (!cats_native_png__layout(&info, &raw) || raw > (size_t)INT32_MAX ||
        !cats_native_png__add(raw, raw / 4u+2048u+768u+256u+96u, &estimate) ||
        estimate > UINT32_MAX)return 0;
    return estimate;
  }
  /* Automatic choice of smallest depth sufficient for palette size. */
  static inline unsigned cats_native_png_indexed_depth(unsigned colors)
  {
    if (colors < 1u || colors > 256u)return 0u;
    return colors <= 2u ? 1u : colors <= 4u ? 2u :
           colors <= 16u ? 4u : colors <= 256u ? 8u : 0u;
  }
  /* `palette` holds 3*colors bytes; `alpha` holds `alpha_count` bytes or NULL.
   * When `bit_depth` is zero, selects 1/2/4/8 from colors automatically.
   * `scratch_cap >= cats_native_png_indexed_scratch_bound()`,
   * `hash_count >= CATS_NATIVE_PNG_DEFLATE_HASH_SIZE`, `cap >= cats_native_png_indexed_bound()`.
   */
  static inline int cats_native_png_encode_indexed(const uint8_t *indices, size_t stride,
      uint32_t w, uint32_t h, const uint8_t *palette, unsigned colors,
      const uint8_t *alpha, unsigned alpha_count, unsigned bit_depth, unsigned interlace,
      uint8_t *out, size_t cap, size_t *written,
      uint8_t *scratch, size_t scratch_cap, int32_t *hash, size_t hash_count)
  {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    cats_native_png_info info;
    size_t raw, bound, ptr = 8, zbytes, idat_pos, rawpos = 0, maxrow;
    size_t y, x;
    unsigned passes, p;
    uint8_t *rowbuf,*prevbuf;
    if (written) * written = 0;
    if (bit_depth == 0)bit_depth = cats_native_png_indexed_depth(colors);
    bound = cats_native_png_indexed_bound(w, h, bit_depth, interlace);
    if (!indices || !palette || !out || !written || !scratch || !hash ||
        !bound || colors < 1u || colors > 256u || colors > (1u << bit_depth) ||
        alpha_count > colors || (alpha_count && !alpha) || interlace > 1u ||
        stride < (size_t)w || hash_count < CATS_NATIVE_PNG_DEFLATE_HASH_SIZE)return CATS_NATIVE_PNG_BAD;
    if (cap < bound)return CATS_NATIVE_PNG_NOSPACE;
    memset(&info, 0, sizeof(info));
    info.width = w;
    info.height = h;
    info.depth = (uint8_t)bit_depth;
    info.color = 3;
    info.interlace = (uint8_t)interlace;
    if (!cats_native_png__layout(&info, &raw) ||
        scratch_cap < cats_native_png_indexed_scratch_bound(w, h, bit_depth, interlace))return CATS_NATIVE_PNG_NOSPACE;
    maxrow = ((size_t)w * bit_depth + 7u) / 8u;
    rowbuf = scratch + raw;
    prevbuf = rowbuf + maxrow;
    passes = interlace ? 7u : 1u;
    for (p = 0; p < passes; p++) {
      uint32_t pw = interlace ? cats_native_png__pw(w, cats_native_png__x0[p], cats_native_png__xs[p]) : w;
      uint32_t ph = interlace ? cats_native_png__pw(h, cats_native_png__y0[p], cats_native_png__ys[p]) : h;
      unsigned xstep = interlace ? cats_native_png__xs[p] : 1u;
      unsigned ystep = interlace ? cats_native_png__ys[p] : 1u;
      unsigned xstart = interlace ? cats_native_png__x0[p] : 0u;
      unsigned ystart = interlace ? cats_native_png__y0[p] : 0u;
      size_t rowbytes = ((size_t)pw * bit_depth + 7u) / 8u;
      if (!pw || !ph)continue;
      memset(prevbuf, 0, rowbytes);
      for (y = 0; y < ph; y++) {
        uint8_t *dst = scratch + rawpos;
        unsigned choice = 0, f;
        uint64_t scores[5] = {0, 0, 0, 0, 0};
        memset(rowbuf, 0, rowbytes);
        for (x = 0; x < pw; x++) {
          unsigned idx = indices[((size_t)ystart + y * ystep) * stride + (size_t)xstart + x * xstep];
          size_t bp = x * bit_depth;
          unsigned sh = 8u-bit_depth - (unsigned)(bp & 7u);
          if (idx >= colors)return CATS_NATIVE_PNG_BAD;
          rowbuf[bp >> 3] |= (uint8_t)(idx << sh);
        }
        for (x = 0; x < rowbytes; x++) {
          unsigned a = x ? rowbuf[x - 1u] : 0u, b = y ? prevbuf[x] : 0u, c = y && x ? prevbuf[x - 1u] : 0u;
          unsigned pred[5] = {0u, a, b, (a + b) >> 1, (unsigned)cats_native_png__paeth((int)a, (int)b, (int)c)};
          for (f = 0; f < 5u; f++) {
            unsigned delta = ((unsigned)rowbuf[x] - pred[f]) & 255u;
            scores[f] += delta < 128u ? delta : 256u-delta;
          }
        }
        for (f = 1; f < 5u; f++)if (scores[f] < scores[choice])choice = f;
        dst[0] = (uint8_t)choice;
        for (x = 0; x < rowbytes; x++) {
          unsigned a = x ? rowbuf[x - 1u] : 0u, b = y ? prevbuf[x] : 0u, c = y && x ? prevbuf[x - 1u] : 0u;
          unsigned pred = choice == 0u ? 0u : choice == 1u ? a : choice == 2u ? b :
                          choice == 3u ? (a + b) >> 1 : (unsigned)cats_native_png__paeth((int)a, (int)b, (int)c);
          dst[1u+x] = (uint8_t)((unsigned)rowbuf[x] - pred);
        }
        /* Swap packed row buffers; don't overwrite the just-written scanline. */
        {
          uint8_t *t = rowbuf;
          rowbuf = prevbuf;
          prevbuf = t;
        }
        rawpos += rowbytes + 1u;
      }
    }
    if (rawpos != raw)return CATS_NATIVE_PNG_BAD;
    memcpy(out, sig, 8);
    cats_native_png__put32(out + ptr, 13);
    memcpy(out + ptr + 4, "IHDR", 4);
    cats_native_png__put32(out + ptr + 8, w);
    cats_native_png__put32(out + ptr + 12, h);
    out[ptr + 16] = (uint8_t)bit_depth;
    out[ptr + 17] = 3;
    out[ptr + 18] = out[ptr + 19] = 0;
    out[ptr + 20] = (uint8_t)interlace;
    cats_native_png__put32(out + ptr + 21, cats_native_png__crc(out + ptr + 4, 17));
    ptr += 25;
    cats_native_png__put32(out + ptr, (uint32_t)(colors * 3u));
    memcpy(out + ptr + 4, "PLTE", 4);
    memcpy(out + ptr + 8, palette, colors * 3u);
    cats_native_png__put32(out + ptr + 8u+colors * 3u, cats_native_png__crc(out + ptr + 4, colors * 3u+4u));
    ptr += 12u+colors * 3u;
    if (alpha_count) {
      cats_native_png__put32(out + ptr, (uint32_t)alpha_count);
      memcpy(out + ptr + 4, "tRNS", 4);
      memcpy(out + ptr + 8, alpha, alpha_count);
      cats_native_png__put32(out + ptr + 8u+alpha_count, cats_native_png__crc(out + ptr + 4, alpha_count + 4u));
      ptr += 12u+alpha_count;
    }
    idat_pos = ptr;
    ptr += 8;
    if (!cats_native_png__deflate_fixed(scratch, raw, out + ptr, cap - ptr - 16u,
                                        hash, hash_count, &zbytes))return CATS_NATIVE_PNG_NOSPACE;
    ptr += zbytes;
    cats_native_png__put32(out + idat_pos, (uint32_t)zbytes);
    memcpy(out + idat_pos + 4, "IDAT", 4);
    cats_native_png__put32(out + ptr, cats_native_png__crc(out + idat_pos + 4, zbytes + 4u));
    ptr += 4;
    cats_native_png__put32(out + ptr, 0);
    memcpy(out + ptr + 4, "IEND", 4);
    cats_native_png__put32(out + ptr + 8, cats_native_png__crc(out + ptr + 4, 4));
    ptr += 12;
    *written = ptr;
    return CATS_NATIVE_PNG_OK;
  }

  /* v210: lossless 16-bit PNG encoder, grayscale/gray-alpha/RGB/RGBA.
   * Caller input uses PNG-native big-endian 16-bit samples, interleaved.
   * Supports adaptive row filters, fixed-Huffman DEFLATE and Adam7.
   * This does not downsample to 8 bits, unlike the RGBA8 decoder API.
   */
  static inline size_t cats_native_png__direct_scratch(uint32_t w, uint32_t h,
      unsigned channels, unsigned depth, unsigned interlace)
  {
    cats_native_png_info q;
    size_t raw, bytes, extra, total;
    if (!w || !h || w > 65535u || h > 65535u || interlace > 1u || (depth != 8u && depth != 16u) ||
        !(channels == 1u || channels == 2u || channels == 3u || channels == 4u))return 0;
    memset(&q, 0, sizeof(q));
    q.width = w;
    q.height = h;
    q.depth = (uint8_t)depth;
    q.color = channels == 1u ? 0u : channels == 2u ? 4u : channels == 3u ? 2u : 6u;
    q.interlace = (uint8_t)interlace;
    if (!cats_native_png__layout(&q, &raw) || raw > (size_t)INT32_MAX ||
        !cats_native_png__mul((size_t)w, (size_t)channels * (depth / 8u), &bytes) ||
        !cats_native_png__mul(bytes, 2u, &extra) || !cats_native_png__add(raw, extra, &total))return 0;
    return total;
  }
  static inline size_t cats_native_png__direct_bound(uint32_t w, uint32_t h,
      unsigned channels, unsigned depth, unsigned interlace)
  {
    cats_native_png_info q;
    size_t raw, bytes;
    if (!cats_native_png__direct_scratch(w, h, channels, depth, interlace))return 0;
    memset(&q, 0, sizeof(q));
    q.width = w;
    q.height = h;
    q.depth = (uint8_t)depth;
    q.color = channels == 1u ? 0u : channels == 2u ? 4u : channels == 3u ? 2u : 6u;
    q.interlace = (uint8_t)interlace;
    if (!cats_native_png__layout(&q, &raw) || !cats_native_png__add(raw, raw / 4u+2048u+64u, &bytes) || bytes > UINT32_MAX)return 0;
    return bytes;
  }
  static inline int cats_native_png__encode_direct(const uint8_t *samples, size_t stride,
      uint32_t w, uint32_t h, unsigned channels, unsigned depth, unsigned interlace,
      uint8_t *out, size_t cap, size_t *written,
      uint8_t *scratch, size_t scratch_cap, int32_t *hash, size_t hash_count)
  {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    size_t raw, rawpos = 0, ptr = 8, idat_pos, zbytes, maxrow, step, minimum, bound;
    unsigned passes, p;
    uint8_t *rowbuf,*prevbuf;
    if (written) * written = 0;
    bound = cats_native_png__direct_bound(w, h, channels, depth, interlace);
    if (!samples || !out || !written || !scratch || !hash || !bound ||
        hash_count < CATS_NATIVE_PNG_DEFLATE_HASH_SIZE)return CATS_NATIVE_PNG_BAD;
    if (!cats_native_png__mul((size_t)channels, depth / 8u, &step) ||
        !cats_native_png__mul((size_t)w, step, &minimum) || stride < minimum)return CATS_NATIVE_PNG_BAD;
    if (cap < bound || scratch_cap < cats_native_png__direct_scratch(w, h, channels, depth, interlace))return CATS_NATIVE_PNG_NOSPACE;
    {
      cats_native_png_info q;
      memset(&q, 0, sizeof(q));
      q.width = w;
      q.height = h;
      q.depth = (uint8_t)depth;
      q.color = channels == 1u ? 0u : channels == 2u ? 4u : channels == 3u ? 2u : 6u;
      q.interlace = (uint8_t)interlace;
      if (!cats_native_png__layout(&q, &raw))return CATS_NATIVE_PNG_BAD;
    }
    maxrow = minimum;
    rowbuf = scratch + raw;
    prevbuf = rowbuf + maxrow;
    passes = interlace ? 7u : 1u;
    for (p = 0; p < passes; p++) {
      uint32_t pw = interlace ? cats_native_png__pw(w, cats_native_png__x0[p], cats_native_png__xs[p]) : w;
      uint32_t ph = interlace ? cats_native_png__pw(h, cats_native_png__y0[p], cats_native_png__ys[p]) : h;
      unsigned xstep = interlace ? cats_native_png__xs[p] : 1u;
      unsigned ystep = interlace ? cats_native_png__ys[p] : 1u;
      unsigned xstart = interlace ? cats_native_png__x0[p] : 0u;
      unsigned ystart = interlace ? cats_native_png__y0[p] : 0u;
      size_t rowbytes = (size_t)pw * step, y, x;
      if (!pw || !ph)continue;
      memset(prevbuf, 0, rowbytes);
      for (y = 0; y < ph; y++) {
        uint8_t *dst = scratch + rawpos;
        unsigned choice = 0, f;
        uint64_t scores[5] = {0, 0, 0, 0, 0};
        for (x = 0; x < pw; x++) {
          size_t xx = (size_t)xstart + x * xstep, yy = (size_t)ystart + y * ystep;
          memcpy(rowbuf + x * step, samples + yy * stride + xx * step, step);
        }
        for (x = 0; x < rowbytes; x++) {
          unsigned a = x >= step ? rowbuf[x - step] : 0u, b = y ? prevbuf[x] : 0u;
          unsigned c = y && x >= step ? prevbuf[x - step] : 0u;
          unsigned pred[5] = {0u, a, b, (a + b) >> 1, (unsigned)cats_native_png__paeth((int)a, (int)b, (int)c)};
          for (f = 0; f < 5; f++) {
            unsigned delta = ((unsigned)rowbuf[x] - pred[f]) & 255u;
            scores[f] += delta < 128u ? delta : 256u-delta;
          }
        }
        for (f = 1; f < 5u; f++)if (scores[f] < scores[choice])choice = f;
        dst[0] = (uint8_t)choice;
        for (x = 0; x < rowbytes; x++) {
          unsigned a = x >= step ? rowbuf[x - step] : 0u, b = y ? prevbuf[x] : 0u;
          unsigned c = y && x >= step ? prevbuf[x - step] : 0u;
          unsigned pred = choice == 0u ? 0u : choice == 1u ? a : choice == 2u ? b :
                          choice == 3u ? (a + b) >> 1 : (unsigned)cats_native_png__paeth((int)a, (int)b, (int)c);
          dst[x + 1u] = (uint8_t)((unsigned)rowbuf[x] - pred);
        }
        {
          uint8_t*t = rowbuf;
          rowbuf = prevbuf;
          prevbuf = t;
        }
        rawpos += rowbytes + 1u;
      }
    }
    if (rawpos != raw)return CATS_NATIVE_PNG_BAD;
    memcpy(out, sig, 8);
    cats_native_png__put32(out + ptr, 13u);
    memcpy(out + ptr + 4, "IHDR", 4);
    cats_native_png__put32(out + ptr + 8, w);
    cats_native_png__put32(out + ptr + 12, h);
    out[ptr + 16] = (uint8_t)depth;
    out[ptr + 17] = channels == 1u ? 0u : channels == 2u ? 4u : channels == 3u ? 2u : 6u;
    out[ptr + 18] = out[ptr + 19] = 0;
    out[ptr + 20] = (uint8_t)interlace;
    cats_native_png__put32(out + ptr + 21, cats_native_png__crc(out + ptr + 4, 17u));
    ptr += 25u;
    idat_pos = ptr;
    ptr += 8u;
    if (!cats_native_png__deflate_fixed(scratch, raw, out + ptr, cap - ptr - 16u, hash, hash_count, &zbytes))return CATS_NATIVE_PNG_NOSPACE;
    ptr += zbytes;
    cats_native_png__put32(out + idat_pos, (uint32_t)zbytes);
    memcpy(out + idat_pos + 4, "IDAT", 4);
    cats_native_png__put32(out + ptr, cats_native_png__crc(out + idat_pos + 4, zbytes + 4u));
    ptr += 4u;
    cats_native_png__put32(out + ptr, 0u);
    memcpy(out + ptr + 4, "IEND", 4);
    cats_native_png__put32(out + ptr + 8, cats_native_png__crc(out + ptr + 4, 4u));
    ptr += 12u;
    *written = ptr;
    return CATS_NATIVE_PNG_OK;
  }


  /* Original native-16 entry points retain their bitstream and scratch layout. */
  static inline size_t cats_native_png_16_scratch_bound(uint32_t w, uint32_t h, unsigned channels, unsigned interlace)
  {
    return cats_native_png__direct_scratch(w, h, channels, 16u, interlace);
  }
  static inline size_t cats_native_png_16_bound(uint32_t w, uint32_t h, unsigned channels, unsigned interlace)
  {
    return cats_native_png__direct_bound(w, h, channels, 16u, interlace);
  }
  static inline int cats_native_png_encode_16(const uint8_t *samples, size_t stride, uint32_t w, uint32_t h, unsigned channels, unsigned interlace, uint8_t *out, size_t cap, size_t *written, uint8_t *scratch, size_t scratch_cap, int32_t *hash, size_t hash_count)
  {
    return cats_native_png__encode_direct(samples, stride, w, h, channels, 16u, interlace, out, cap, written, scratch, scratch_cap, hash, hash_count);
  }

  /* v211: lossless native 16-bit sample decoder. No RGB conversion, downsampling,
   * endian conversion, or alpha expansion. The output bytes have PNG 16-bit BE
   * channel order: color 0=G, 2=RGB, 4=GA, 6=RGBA. The entire destination
   * rectangle is caller-owned with `stride` bytes per row (>= width*ch*2).
   * Scratch requirement: cats_native_png_inspect().work_required. */
  static inline int cats_native_png_decode_native16(const uint8_t *png, size_t bytes,
      uint8_t *samples, size_t stride, size_t cap,
      uint8_t *work, size_t work_cap, cats_native_png_info *info)
  {
    cats_native_png_info h;
    size_t pos = 8, at = 0, offset = 0, row_min, end;
    unsigned ch;
    int ret;
    unsigned p;
    if (!png || !samples || !work)return CATS_NATIVE_PNG_BAD;
    ret = cats_native_png__inspect(png, bytes, &h, &bytes);
    if (ret)return ret;
    if (h.depth != 16u || (h.color != 0u && h.color != 2u && h.color != 4u && h.color != 6u))return CATS_NATIVE_PNG_UNSUPPORTED;
    ch = cats_native_png__channels(h.color);
    if (!cats_native_png__mul((size_t)h.width, ch * 2u, &row_min) || stride < row_min ||
        !cats_native_png__mul((size_t)h.height - 1u, stride, &end) ||
        !cats_native_png__add(end, row_min, &end))return CATS_NATIVE_PNG_NOSPACE;
    if (cap < end || work_cap < h.work_required)return CATS_NATIVE_PNG_NOSPACE;
    while (pos + 12u <= bytes) {
      size_t n = cats_native_png__u32(png + pos);
      const uint8_t *t = png + pos + 4;
      if (!memcmp(t, "IDAT", 4)) {
        memcpy(work + at, png + pos + 8, n);
        at += n;
      }
      pos += 12u+n;
    }
    ret = cats_native_png__inflate(work, h.compressed, work + h.compressed, h.raw);
    if (ret)return ret;
    for (p = 0; p < (h.interlace ? 7u : 1u); p++) {
      uint32_t pw = h.interlace ? cats_native_png__pw(h.width, cats_native_png__x0[p], cats_native_png__xs[p]) : h.width;
      uint32_t ph = h.interlace ? cats_native_png__pw(h.height, cats_native_png__y0[p], cats_native_png__ys[p]) : h.height;
      uint32_t xs = h.interlace ? cats_native_png__xs[p] : 1u, ys = h.interlace ? cats_native_png__ys[p] : 1u;
      uint32_t x0 = h.interlace ? cats_native_png__x0[p] : 0u, y0 = h.interlace ? cats_native_png__y0[p] : 0u;
      size_t rowbytes = (size_t)pw * ch * 2u;
      const uint8_t *prev = NULL;
      uint32_t x, y;
      if (!pw || !ph)continue;
      for (y = 0; y < ph; y++) {
        uint8_t *row = work + h.compressed + offset + 1u;
        if (!cats_native_png__unfilter(row, prev, rowbytes, ch * 2u, work[h.compressed + offset]))return CATS_NATIVE_PNG_BAD;
        for (x = 0; x < pw; x++) {
          size_t ix = (size_t)x0 + (size_t)x * xs, iy = (size_t)y0 + (size_t)y * ys;
          memcpy(samples + iy * stride + ix * ch * 2u, row + (size_t)x * ch * 2u, ch * 2u);
        }
        prev = row;
        offset += rowbytes + 1u;
      }
    }
    if (offset != h.raw)return CATS_NATIVE_PNG_BAD;
    if (info) * info = h;
    return CATS_NATIVE_PNG_OK;
  }

  /* v211 APNG encoder (PNG Specification, animation extension):
   * - RGBA8, full-canvas, source replacement, dispose NONE;
   * - one fcTL per frame, first frame via IDAT, next frames via fdAT;
   * - acTL/sequence numbers/CRC and IDAT compatible with static PNG readers;
   * - no malloc, I/O, zlib, or global state.
   * The caller owns temporary single-frame PNG, filtered scratch, and LZ77 hash.
   * Frame pitch may contain padding, stride may contain padding. */
  static inline size_t cats_native_png_apng_bound(uint32_t w, uint32_t h, uint32_t frames)
  {
    size_t single, total, bytes;
    if (!frames || frames > 65535u)return 0;
    single = cats_native_png_deflate_bound(w, h, 4);
    if (!single || !cats_native_png__add(single, 63u, &bytes) ||
        !cats_native_png__mul(bytes, (size_t)frames, &total) ||
        !cats_native_png__add(total, 57u, &total))return 0;
    return total;
  }
  static inline int cats_native_png__apng_chunk(uint8_t*out, size_t cap, size_t *at,
      const char type[4], const uint8_t *src, size_t n,
      int prefix, uint32_t sequence)
  {
    size_t data = n + (prefix ? 4u : 0u), need;
    if (n > UINT32_MAX - 4u || !cats_native_png__add(data, 12u, &need) ||
        *at > cap || need > cap - *at)return 0;
    cats_native_png__put32(out + *at, (uint32_t)data);
    memcpy(out + *at + 4u, type, 4u);
    if (prefix)cats_native_png__put32(out + *at + 8u, sequence);
    if (n)memcpy(out + *at + 8u+(prefix ? 4u : 0u), src, n);
    cats_native_png__put32(out + *at + 8u+data, cats_native_png__crc(out + *at + 4u, data + 4u));
    *at += need;
    return 1;
  }
  static inline int cats_native_png_apng_encode_rgba(const uint8_t *frames_data,
      size_t frame_pitch, size_t stride, uint32_t w, uint32_t h,
      uint32_t count, uint16_t delay_num, uint16_t delay_den, uint32_t loops,
      uint8_t *out, size_t out_cap, size_t *written,
      uint8_t *temp, size_t temp_cap,
      uint8_t *filtered, size_t filtered_cap, int32_t *hash, size_t hash_count)
  {
    static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    uint8_t ctl[26], act[8];
    size_t bound, one, frame_min, at = 8, ix, sz;
    uint32_t seq = 0, k;
    int ret;
    if (written) * written = 0;
    bound = cats_native_png_apng_bound(w, h, count);
    one = cats_native_png_deflate_bound(w, h, 4);
    if (!frames_data || !out || !written || !temp || !filtered || !hash || !bound ||
        hash_count < CATS_NATIVE_PNG_DEFLATE_HASH_SIZE)return CATS_NATIVE_PNG_BAD;
    if (!cats_native_png__mul((size_t)w, 4u, &frame_min) || stride < frame_min ||
        !cats_native_png__mul((size_t)h - 1u, stride, &ix) ||
        !cats_native_png__add(ix, frame_min, &ix) || frame_pitch < ix)return CATS_NATIVE_PNG_BAD;
    if (temp_cap < one || filtered_cap < cats_native_png_deflate_scratch_bound(w, h, 4) || out_cap < bound)return CATS_NATIVE_PNG_NOSPACE;
    memcpy(out, sig, 8);
    /* First IHDR is generated by the native PNG encoder and copied unchanged. */
    for (k = 0; k < count; k++) {
      const uint8_t *rgba = frames_data + (size_t)k * frame_pitch;
      size_t idat_len, idat_pos = 33u;
      ret = cats_native_png_encode_deflate(rgba, stride, w, h, 4, temp, temp_cap, &sz,
                                           filtered, filtered_cap, hash, hash_count);
      if (ret)return ret;
      if (sz < 57u || memcmp(temp, sig, 8u) || memcmp(temp + 12u, "IHDR", 4u) ||
          memcmp(temp + idat_pos + 4u, "IDAT", 4u))return CATS_NATIVE_PNG_BAD;
      idat_len = cats_native_png__u32(temp + idat_pos);
      if (idat_len > sz - 57u)return CATS_NATIVE_PNG_BAD;
      if (k == 0u) {
        if (at > out_cap - 25u)return CATS_NATIVE_PNG_NOSPACE;
        memcpy(out + at, temp + 8u, 25u);
        at += 25u;
        cats_native_png__put32(act, count);
        cats_native_png__put32(act + 4u, loops);
        if (!cats_native_png__apng_chunk(out, out_cap, &at, "acTL", act, 8u, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
      }
      cats_native_png__put32(ctl, seq++);
      cats_native_png__put32(ctl + 4u, w);
      cats_native_png__put32(ctl + 8u, h);
      cats_native_png__put32(ctl + 12u, 0u);
      cats_native_png__put32(ctl + 16u, 0u);
      ctl[20] = (uint8_t)(delay_num >> 8);
      ctl[21] = (uint8_t)delay_num;
      ctl[22] = (uint8_t)(delay_den >> 8);
      ctl[23] = (uint8_t)delay_den;
      ctl[24] = 0;
      ctl[25] = 0;
      if (!cats_native_png__apng_chunk(out, out_cap, &at, "fcTL", ctl, 26u, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
      if (k == 0u) {
        if (!cats_native_png__apng_chunk(out, out_cap, &at, "IDAT", temp + 41u, idat_len, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
      } else {
        if (!cats_native_png__apng_chunk(out, out_cap, &at, "fdAT", temp + 41u, idat_len, 1, seq++))return CATS_NATIVE_PNG_NOSPACE;
      }
    }
    if (!cats_native_png__apng_chunk(out, out_cap, &at, "IEND", NULL, 0u, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
    *written = at;
    return CATS_NATIVE_PNG_OK;
  }

  /* v211 APNG frame extraction decoder. Full-canvas RGBA8, SOURCE blend, NONE
   * dispose, no hidden default image. Handles multiple IDAT/fdAT per frame.
   * Outputs one chosen frame, without allocating memory. For arbitrary cropped
   * APNG subframes or OVER/PREVIOUS disposal use a full compositor instead.
   * Caller provides a temporary reconstructed PNG of >= 57 + compressed bytes;
   * the standard decoder work requirement is returned on NOSPACE via normal
   * cats_native_png_inspect(temp,...). */
  static inline int cats_native_png_apng_decode_full_rgba(const uint8_t *png, size_t bytes,
      uint32_t frame_index, uint8_t *rgba, size_t rgba_cap,
      uint8_t *tmp, size_t tmp_cap, uint8_t *work, size_t work_cap,
      uint32_t *frame_count)
  {
    cats_native_png_info inf;
    size_t pos = 8u, total = 0, at = 0, needed;
    unsigned seen_act = 0, frames = 0, active = UINT_MAX, got = 0;
    uint32_t seq = 0, declared = 0;
    int status;
    if (!png || !rgba || !tmp || !work)return CATS_NATIVE_PNG_BAD;
    status = cats_native_png__inspect(png, bytes, &inf, &bytes);
    if (status)return status;
    if (inf.depth != 8u || inf.color != 6u || inf.interlace > 1u)return CATS_NATIVE_PNG_UNSUPPORTED;
    for (pos = 8u; pos + 12u <= bytes;) {
      size_t n = cats_native_png__u32(png + pos);
      const uint8_t *type = png + pos + 4u,*p = png + pos + 8u;
      if (!memcmp(type, "acTL", 4)) {
        if (n != 8u || seen_act || frames)return CATS_NATIVE_PNG_BAD;
        seen_act = 1u;
        declared = cats_native_png__u32(p);
        if (!declared || declared > 65535u)return CATS_NATIVE_PNG_BAD;
      } else if (!memcmp(type, "fcTL", 4)) {
        if (!seen_act || n != 26u || cats_native_png__u32(p) != seq++)return CATS_NATIVE_PNG_BAD;
        if (cats_native_png__u32(p + 4) != inf.width || cats_native_png__u32(p + 8) != inf.height ||
            cats_native_png__u32(p + 12) != 0u || cats_native_png__u32(p + 16) != 0u || p[24] != 0u || p[25] != 0u)return CATS_NATIVE_PNG_UNSUPPORTED;
        active = frames++;
      } else if (!memcmp(type, "IDAT", 4)) {
        if (active != 0u)return CATS_NATIVE_PNG_UNSUPPORTED;
        if (active == frame_index) {
          if (!cats_native_png__add(total, n, &total))return CATS_NATIVE_PNG_NOSPACE;
          got = 1u;
        }
      } else if (!memcmp(type, "fdAT", 4)) {
        if (active == UINT_MAX || active == 0u || n < 4u || cats_native_png__u32(p) != seq++)return CATS_NATIVE_PNG_BAD;
        if (active == frame_index) {
          if (!cats_native_png__add(total, n - 4u, &total))return CATS_NATIVE_PNG_NOSPACE;
          got = 1u;
        }
      }
      pos += 12u+n;
    }
    if (!seen_act || !frames || frames != declared || frame_index >= declared || !got)return CATS_NATIVE_PNG_BAD;
    if (frame_count) * frame_count = declared;
    if (total > UINT32_MAX || !cats_native_png__add(total, 57u, &needed))return CATS_NATIVE_PNG_NOSPACE;
    if (tmp_cap < needed)return CATS_NATIVE_PNG_NOSPACE;
    memcpy(tmp, png, 33u); /* signature + IHDR including its original CRC */
    cats_native_png__put32(tmp + 33u, (uint32_t)total);
    memcpy(tmp + 37u, "IDAT", 4u);
    active = UINT_MAX;
    frames = 0u;
    at = 0u;
    for (pos = 8u; pos + 12u <= bytes;) {
      size_t n = cats_native_png__u32(png + pos);
      const uint8_t*t = png + pos + 4u,*p = png + pos + 8u;
      if (!memcmp(t, "fcTL", 4))active = frames++;
      else if (active == frame_index) {
        if (!memcmp(t, "IDAT", 4)) {
          memcpy(tmp + 41u+at, p, n);
          at += n;
        } else if (!memcmp(t, "fdAT", 4)) {
          memcpy(tmp + 41u+at, p + 4u, n - 4u);
          at += n - 4u;
        }
      }
      pos += 12u+n;
    }
    if (at != total)return CATS_NATIVE_PNG_BAD;
    cats_native_png__put32(tmp + 41u+total, cats_native_png__crc(tmp + 37u, 4u+total));
    cats_native_png__put32(tmp + 45u+total, 0u);
    memcpy(tmp + 49u+total, "IEND", 4u);
    cats_native_png__put32(tmp + 53u+total, cats_native_png__crc(tmp + 49u+total, 4u));
    return cats_native_png_decode_rgba(tmp, needed, rgba, rgba_cap, work, work_cap, NULL);
  }


  /* v212: APNG composited RGBA8 decoder. Reconstructs a normal PNG for each
   * animation subframe using the PNG core above, then applies APNG blend and
   * disposal semantics to a caller-owned full-canvas buffer.
   *
   * Supports RGBA8/RGB8/gray/indexed PNG accepted by cats_native_png_decode_rgba,
   * including PLTE/tRNS and Adam7. Supports either an animated first IDAT
   * frame or a hidden default IDAT image followed by animated fdAT frames.
   * All of rgba, sub_rgba, previous, tmp, work must be distinct allocations.
   * Required sizes: canvas = width*height*4 for rgba/sub_rgba/previous;
   * tmp >= original file size+1100 (for reconstructed PNG with palette);
   * work >= original file size+cats_native_png_info.raw (conservative; each subframe
   * has dimensions no larger than the full canvas).
   * The requested output is the DISPLAYED frame, BEFORE its disposal.
   * Unsupported/invalid control chunks are not silently treated as NONE.
   */
  typedef struct cats_native_png_apng_frame {
    uint32_t width, height, x, y;
    uint8_t dispose, blend;
    uint8_t has_data;
  } cats_native_png_apng_frame;

  static inline int cats_native_png__apng_finish_frame(const cats_native_png_info *info,
      const cats_native_png_apng_frame *f, uint8_t *canvas, uint8_t *pixels, uint8_t *previous,
      uint8_t *tmp, size_t tmp_cap, size_t prefix, size_t compressed,
      uint8_t *work, size_t work_cap)
  {
    size_t idat = prefix, n, need, y, x, i;
    int ret;
    if (!f->has_data || !compressed || compressed > UINT32_MAX ||
        !cats_native_png__add(idat, compressed, &n) || !cats_native_png__add(n, 24u, &need) || need > tmp_cap)
      return CATS_NATIVE_PNG_BAD;
    /* IDAT chunk is at prefix, with compressed bytes pre-collected at +8. */
    cats_native_png__put32(tmp + 16u, f->width);
    cats_native_png__put32(tmp + 20u, f->height);
    cats_native_png__put32(tmp + 29u, cats_native_png__crc(tmp + 12u, 17u));
    cats_native_png__put32(tmp + idat, (uint32_t)compressed);
    memcpy(tmp + idat + 4u, "IDAT", 4u);
    cats_native_png__put32(tmp + idat + 8u+compressed, cats_native_png__crc(tmp + idat + 4u, compressed + 4u));
    cats_native_png__put32(tmp + idat + 12u+compressed, 0u);
    memcpy(tmp + idat + 16u+compressed, "IEND", 4u);
    cats_native_png__put32(tmp + idat + 20u+compressed, cats_native_png__crc(tmp + idat + 16u+compressed, 4u));
    ret = cats_native_png_decode_rgba(tmp, need, pixels, (size_t)f->width * f->height * 4u,
                                      work, work_cap, NULL);
    if (ret)return ret;
    if (f->dispose == 2u)memcpy(previous, canvas, info->rgba_required);
    for (y = 0; y < f->height; y++)for (x = 0; x < f->width; x++) {
        uint8_t *d = canvas + 4u * ((size_t)(f->y + (uint32_t)y) * info->width + f->x + (uint32_t)x);
        const uint8_t *src = pixels + 4u * (y * f->width + x);
        if (f->blend == 0u || src[3] == 255u) {
          memcpy(d, src, 4u);
          continue;
        }
        if (src[3]) {
          uint32_t as = src[3], ad = d[3], an = as * 255u+ad * (255u-as);
          if (!an) {
            memset(d, 0, 4u);
            continue;
          }
          for (i = 0; i < 3; i++) {
            uint32_t value = (uint32_t)src[i] * as * 255u+(uint32_t)d[i] * ad * (255u-as);
            d[i] = (uint8_t)((value + an / 2u) / an);
          }
          d[3] = (uint8_t)((an + 127u) / 255u);
        }
      }
    return CATS_NATIVE_PNG_OK;
  }

  static inline void cats_native_png__apng_dispose_frame(const cats_native_png_info *info,
      const cats_native_png_apng_frame *f, uint8_t *canvas, const uint8_t *previous)
  {
    size_t y;
    if (f->dispose == 2u) {
      memcpy(canvas, previous, info->rgba_required);
      return;
    }
    if (f->dispose == 1u)for (y = 0; y < f->height; y++)
        memset(canvas + 4u * ((size_t)(f->y + (uint32_t)y) * info->width + f->x), 0, (size_t)f->width * 4u);
  }

  static inline int cats_native_png_apng_decode_composited_rgba(const uint8_t *png, size_t bytes,
      uint32_t frame_index, uint8_t *canvas, size_t canvas_cap,
      uint8_t *sub_rgba, size_t sub_cap, uint8_t *previous, size_t prev_cap,
      uint8_t *tmp, size_t tmp_cap, uint8_t *work, size_t work_cap,
      uint32_t *frame_count)
  {
    cats_native_png_info info;
    cats_native_png_apng_frame f;
    size_t pos = 8u, prefix = 33u, zbytes = 0, added;
    uint32_t expected_seq = 0, frames = 0, declared = 0;
    unsigned has_act = 0, seen_idat = 0,
                          default_hidden = 0, first_ctl_before_idat = 0;
    int ret, active = 0;
    if (frame_count) * frame_count = 0u;
    if (!png || !canvas || !sub_rgba || !previous || !tmp || !work)return CATS_NATIVE_PNG_BAD;
    ret = cats_native_png__inspect(png, bytes, &info, &bytes);
    if (ret)return ret;
    if (info.rgba_required > canvas_cap || info.rgba_required > sub_cap ||
        info.rgba_required > prev_cap)return CATS_NATIVE_PNG_NOSPACE;
    if (tmp_cap < 33u || bytes < 33u)return CATS_NATIVE_PNG_NOSPACE;
    memcpy(tmp, png, 33u);
    memset(&f, 0, sizeof(f));
    memset(canvas, 0, info.rgba_required);
    while (pos + 12u <= bytes) {
      size_t n = cats_native_png__u32(png + pos);
      const uint8_t *type = png + pos + 4u,*p = png + pos + 8u;
      if (!memcmp(type, "PLTE", 4u) || !memcmp(type, "tRNS", 4u)) {
        if (seen_idat || active || !cats_native_png__add(prefix, n + 12u, &added) || added > tmp_cap)
          return CATS_NATIVE_PNG_BAD;
        memcpy(tmp + prefix, png + pos, n + 12u);
        prefix = added;
      } else if (!memcmp(type, "acTL", 4u)) {
        if (has_act || seen_idat || active || n != 8u)return CATS_NATIVE_PNG_BAD;
        declared = cats_native_png__u32(p);
        if (!declared || declared > 65535u)return CATS_NATIVE_PNG_BAD;
        has_act = 1;
      } else if (!memcmp(type, "fcTL", 4u)) {
        if (!has_act || n != 26u || cats_native_png__u32(p) != expected_seq++)return CATS_NATIVE_PNG_BAD;
        if (active) {
          if (!f.has_data)return CATS_NATIVE_PNG_BAD;
          ret = cats_native_png__apng_finish_frame(&info, &f, canvas, sub_rgba, previous,
                tmp, tmp_cap, prefix, zbytes, work, work_cap);
          if (ret)return ret;
          if (frames - 1u == frame_index) {
            if (frame_count) * frame_count = declared;
            return CATS_NATIVE_PNG_OK;
          }
          cats_native_png__apng_dispose_frame(&info, &f, canvas, previous);
        }
        if (frames >= declared)return CATS_NATIVE_PNG_BAD;
        memset(&f, 0, sizeof(f));
        f.width = cats_native_png__u32(p + 4u);
        f.height = cats_native_png__u32(p + 8u);
        f.x = cats_native_png__u32(p + 12u);
        f.y = cats_native_png__u32(p + 16u);
        f.dispose = p[24];
        f.blend = p[25];
        if (!f.width || !f.height || f.width > info.width || f.height > info.height ||
            f.x > info.width - f.width || f.y > info.height - f.height ||
            f.dispose > 2u || f.blend > 1u)return CATS_NATIVE_PNG_BAD;
        if (!seen_idat && frames == 0u) {
          if (f.width != info.width || f.height != info.height || f.x || f.y)return CATS_NATIVE_PNG_BAD;
          first_ctl_before_idat = 1u;
        }
        frames++;
        active = 1;
        zbytes = 0u;
      } else if (!memcmp(type, "IDAT", 4u)) {
        seen_idat = 1u;
        if (!has_act)return CATS_NATIVE_PNG_BAD;
        if (!active) {
          default_hidden = 1u;
        } else {
          if (!first_ctl_before_idat || frames != 1u || default_hidden)return CATS_NATIVE_PNG_BAD;
          if (!cats_native_png__add(zbytes, n, &added) || added > UINT32_MAX ||
              prefix > tmp_cap || tmp_cap - prefix < 32u || added > tmp_cap - prefix - 32u)return CATS_NATIVE_PNG_NOSPACE;
          memcpy(tmp + prefix + 8u+zbytes, p, n);
          zbytes = added;
          f.has_data = 1u;
        }
      } else if (!memcmp(type, "fdAT", 4u)) {
        if (!active || !seen_idat || n < 4u || cats_native_png__u32(p) != expected_seq++ ||
            (first_ctl_before_idat && frames == 1u))return CATS_NATIVE_PNG_BAD;
        if (!cats_native_png__add(zbytes, n - 4u, &added) || added > UINT32_MAX ||
            prefix > tmp_cap || tmp_cap - prefix < 32u || added > tmp_cap - prefix - 32u)
          return CATS_NATIVE_PNG_NOSPACE;
        memcpy(tmp + prefix + 8u+zbytes, p + 4u, n - 4u);
        zbytes = added;
        f.has_data = 1u;
      } else if (!memcmp(type, "IEND", 4u)) {
        if (!active || !f.has_data || frames != declared)return CATS_NATIVE_PNG_BAD;
        ret = cats_native_png__apng_finish_frame(&info, &f, canvas, sub_rgba, previous,
              tmp, tmp_cap, prefix, zbytes, work, work_cap);
        if (ret)return ret;
        if (frame_count) * frame_count = declared;
        return frame_index == frames - 1u ? CATS_NATIVE_PNG_OK : CATS_NATIVE_PNG_BAD;
      }
      pos += 12u+n;
    }
    return CATS_NATIVE_PNG_BAD;
  }


  /* Public zero-dependency PNG codec (RGB8/RGBA8 -> PNG, PNG -> RGBA8).
   * Decode: inspect first for caller-owned RGBA/work buffer sizes. */
  static inline int cats_png_decode(const uint8_t *src, size_t bytes, uint8_t *rgba, size_t rgba_capacity,
                                    uint8_t *scratch, size_t scratch_capacity, cats_native_png_info *info)
  {
    return cats_native_png_decode_rgba(src, bytes, rgba, rgba_capacity, scratch, scratch_capacity, info);
  }
  static inline int cats_png_encode(const uint8_t *pixels, size_t stride, uint32_t width, uint32_t height,
                                    unsigned channels, uint8_t *dst, size_t capacity, size_t *written)
  {
    return cats_native_png_encode(pixels, stride, width, height, channels, dst, capacity, written);
  }

  /* Animated PNG is part of PNG, not a separate codec public header.
   * Caller owns scratch; no libpng/zlib or heap allocation inside the codec.
   * frame_pitch >= (height-1)*stride+4*width. */
  static inline size_t cats_png_apng_encode_bound(uint32_t width, uint32_t height, uint32_t frames)
  {
    return cats_native_png_apng_bound(width, height, frames);
  }
  static inline int cats_png_apng_encode(const uint8_t *rgba_frames,
                                         size_t frame_pitch, size_t stride, uint32_t width, uint32_t height, uint32_t count,
                                         uint16_t delay_num, uint16_t delay_den, uint32_t loops,
                                         uint8_t *out, size_t out_capacity, size_t *written,
                                         uint8_t *frame_png, size_t frame_png_capacity,
                                         uint8_t *filtered, size_t filtered_capacity, int32_t *hash, size_t hash_count)
  {
    return cats_native_png_apng_encode_rgba(rgba_frames, frame_pitch, stride, width, height, count,
                                            delay_num, delay_den, loops, out, out_capacity, written, frame_png, frame_png_capacity,
                                            filtered, filtered_capacity, hash, hash_count);
  }
  /* Return composited frame_index in RGBA8; caller-supplied scratch buffers.
   * All sizes in bytes; *frame_count is the animation frame count. */
  static inline int cats_png_apng_decode(const uint8_t *src, size_t bytes,
                                         uint32_t frame_index, uint8_t *rgba, size_t capacity,
                                         uint8_t *sub, size_t sub_cap, uint8_t *prev, size_t prev_cap,
                                         uint8_t *png_tmp, size_t tmp_cap, uint8_t *work, size_t work_cap,
                                         uint32_t *frame_count)
  {
    return cats_native_png_apng_decode_composited_rgba(src, bytes, frame_index,
           rgba, capacity, sub, sub_cap, prev, prev_cap, png_tmp, tmp_cap, work, work_cap, frame_count);
  }


  /* v669: native high-depth APNG. Each source frame is PNG-native (big-endian)
   * 16-bit grayscale, gray-alpha, RGB or RGBA; unlike the older APNG API this
   * never reduces samples to 8 bits. Encoder emits full-canvas SOURCE/NONE
   * frames, optionally Adam7 interlaced, using the existing DEFLATE encoder.
   * Decoder also supports cropped rectangles, OVER, BACKGROUND and PREVIOUS.
   * The caller supplies every buffer; no libpng, system zlib or heap needed.
   * The PNG samples are byte arrays in big-endian channel order.
   */
  typedef struct cats_png_apng16_frame {
    uint32_t w, h, x, y;
    unsigned dispose, blend, has_data;
  } cats_png_apng16_frame;
  static inline size_t cats_png_apng16_bound(uint32_t w, uint32_t h,
      unsigned channels, unsigned count, unsigned interlace)
  {
    size_t single = cats_native_png_16_bound(w, h, channels, interlace), a;
    if (!single || !count || count > 65535u || single > SIZE_MAX - 96u)return 0;
    a = single + 96u;
    if ((size_t)count > (SIZE_MAX - 96u) / a)return 0;
    return 96u+(size_t)count * a;
  }
  static inline int cats_png_apng16_encode(const uint8_t *frames,
      size_t frame_pitch, size_t stride, uint32_t w, uint32_t h,
      unsigned channels, unsigned count, unsigned interlace,
      uint16_t delay_num, uint16_t delay_den, uint32_t loops,
      uint8_t *out, size_t out_cap, size_t *written,
      uint8_t *png_tmp, size_t png_tmp_cap,
      uint8_t *scratch, size_t scratch_cap, int32_t *hash, size_t hash_count)
  {
    static const uint8_t sig[8] = {137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
    uint8_t act[8], ctl[26];
    size_t at = 8u, src_min, single, k, sz, compressed;
    uint32_t seq = 0;
    int rc;
    if (written) * written = 0;
    single = cats_native_png_16_bound(w, h, channels, interlace);
    if (!frames || !out || !written || !png_tmp || !scratch || !hash || !single ||
        !count || count > 65535u ||
        hash_count < CATS_NATIVE_PNG_DEFLATE_HASH_SIZE)return CATS_NATIVE_PNG_BAD;
    if ((size_t)w > SIZE_MAX / ((size_t)channels * 2u))return CATS_NATIVE_PNG_BAD;
    src_min = (size_t)w * channels * 2u;
    if (stride < src_min || (h - 1u) > (SIZE_MAX - src_min) / stride ||
        frame_pitch < (size_t)(h - 1u) * stride + src_min ||
        (size_t)(count - 1u) > SIZE_MAX / frame_pitch)return CATS_NATIVE_PNG_BAD;
    if (png_tmp_cap < single ||
        scratch_cap < cats_native_png_16_scratch_bound(w, h, channels, interlace))return CATS_NATIVE_PNG_NOSPACE;
    if (out_cap < 8u)return CATS_NATIVE_PNG_NOSPACE;
    memcpy(out, sig, 8u);
    cats_native_png__put32(act, count);
    cats_native_png__put32(act + 4u, loops);
    for (k = 0; k < count; k++) {
      const uint8_t *frame = frames + k * frame_pitch;
      rc = cats_native_png_encode_16(frame, stride, w, h, channels, interlace,
                                     png_tmp, png_tmp_cap, &sz, scratch, scratch_cap, hash, hash_count);
      if (rc)return rc;
      if (sz < 57u || memcmp(png_tmp, sig, 8u) ||
          memcmp(png_tmp + 12u, "IHDR", 4u) || memcmp(png_tmp + 37u, "IDAT", 4u))return CATS_NATIVE_PNG_BAD;
      compressed = cats_native_png__u32(png_tmp + 33u);
      if (compressed > sz - 57u)return CATS_NATIVE_PNG_BAD;
      if (k == 0) {
        if (out_cap - at < 25u)return CATS_NATIVE_PNG_NOSPACE;
        memcpy(out + at, png_tmp + 8u, 25u);
        at += 25u;
        if (!cats_native_png__apng_chunk(out, out_cap, &at, "acTL", act, 8u, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
      }
      cats_native_png__put32(ctl, seq++);
      cats_native_png__put32(ctl + 4u, w);
      cats_native_png__put32(ctl + 8u, h);
      cats_native_png__put32(ctl + 12u, 0);
      cats_native_png__put32(ctl + 16u, 0);
      ctl[20] = (uint8_t)(delay_num >> 8);
      ctl[21] = (uint8_t)delay_num;
      ctl[22] = (uint8_t)(delay_den >> 8);
      ctl[23] = (uint8_t)delay_den;
      ctl[24] = 0;
      ctl[25] = 0;
      if (!cats_native_png__apng_chunk(out, out_cap, &at, "fcTL", ctl, 26u, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
      if (k == 0) {
        if (!cats_native_png__apng_chunk(out, out_cap, &at, "IDAT", png_tmp + 41u, compressed, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
      } else {
        if (!cats_native_png__apng_chunk(out, out_cap, &at, "fdAT", png_tmp + 41u, compressed, 1, seq++))return CATS_NATIVE_PNG_NOSPACE;
      }
    }
    if (!cats_native_png__apng_chunk(out, out_cap, &at, "IEND", NULL, 0u, 0, 0u))return CATS_NATIVE_PNG_NOSPACE;
    *written = at;
    return CATS_NATIVE_PNG_OK;
  }
  static inline unsigned cats_png_apng16__u16(const uint8_t *p)
  {
    return (unsigned)(((unsigned)p[0] << 8) | p[1]);
  }
  static inline void cats_png_apng16__put16(uint8_t *p, unsigned v)
  {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
  }
  static inline int cats_png_apng16__finish(const cats_png_apng16_frame *f,
      uint32_t canvas_w, uint32_t canvas_h, unsigned channels,
      uint8_t *canvas, uint8_t *sub, uint8_t *previous,
      uint8_t *tmp, size_t tmp_cap, size_t compressed,
      uint8_t *work, size_t work_cap)
  {
    size_t pix, stride, required, y, x;
    cats_native_png_info info;
    int rc;
    if (!f->has_data || !f->w || !f->h || f->x > canvas_w - f->w || f->y > canvas_h - f->h)
      return CATS_NATIVE_PNG_BAD;
    if (compressed > UINT32_MAX || compressed > SIZE_MAX - 57u || compressed + 57u > tmp_cap)
      return CATS_NATIVE_PNG_NOSPACE;
    cats_native_png__put32(tmp + 16u, f->w);
    cats_native_png__put32(tmp + 20u, f->h);
    cats_native_png__put32(tmp + 29u, cats_native_png__crc(tmp + 12u, 17u));
    cats_native_png__put32(tmp + 33u, (uint32_t)compressed);
    memcpy(tmp + 37u, "IDAT", 4u);
    cats_native_png__put32(tmp + 41u+compressed, cats_native_png__crc(tmp + 37u, compressed + 4u));
    cats_native_png__put32(tmp + 45u+compressed, 0u);
    memcpy(tmp + 49u+compressed, "IEND", 4u);
    cats_native_png__put32(tmp + 53u+compressed, cats_native_png__crc(tmp + 49u+compressed, 4u));
    stride = (size_t)f->w * channels * 2u;
    if ((size_t)f->h > SIZE_MAX / stride)return CATS_NATIVE_PNG_BAD;
    required = (size_t)f->h * stride;
    rc = cats_native_png_decode_native16(tmp, compressed + 57u, sub, stride, required,
                                         work, work_cap, &info);
    if (rc)return rc;
    pix = (size_t)canvas_w * channels * 2u;
    if (f->dispose == 2u)memcpy(previous, canvas, pix * canvas_h);
    for (y = 0; y < f->h; y++)for (x = 0; x < f->w; x++) {
        uint8_t *dst = canvas + ((size_t)(y + f->y) * canvas_w + x + f->x) * channels * 2u;
        const uint8_t *src = sub + (y * f->w + x) * channels * 2u;
        if (!f->blend || channels == 1u || channels == 3u) {
          memcpy(dst, src, channels * 2u);
        } else {
          unsigned a = cats_png_apng16__u16(src + (channels - 1u) * 2u);
          unsigned b = cats_png_apng16__u16(dst + (channels - 1u) * 2u);
          uint64_t alpha = (uint64_t)a * 65535u+(uint64_t)b * (65535u-a);
          unsigned c;
          if (!alpha) {
            memset(dst, 0, channels * 2u);
            continue;
          }
          for (c = 0; c < channels - 1u; c++) {
            uint64_t color = (uint64_t)cats_png_apng16__u16(src + c * 2u) * a * 65535u+
                             (uint64_t)cats_png_apng16__u16(dst + c * 2u) * b * (65535u-a);
            cats_png_apng16__put16(dst + c * 2u, (unsigned)((color + alpha / 2u) / alpha));
          }
          cats_png_apng16__put16(dst + (channels - 1u) * 2u, (unsigned)((alpha + 32767u) / 65535u));
        }
      }
    return CATS_NATIVE_PNG_OK;
  }
  static inline void cats_png_apng16__dispose(const cats_png_apng16_frame *f,
      uint32_t w, unsigned channels, uint8_t *canvas, const uint8_t *previous,
      size_t all_bytes)
  {
    size_t y;
    if (f->dispose == 2u) {
      memcpy(canvas, previous, all_bytes);
      return;
    }
    if (f->dispose == 1u)for (y = 0; y < f->h; y++)
        memset(canvas + ((size_t)(f->y + y) * w + f->x) * channels * 2u, 0,
               (size_t)f->w * channels * 2u);
  }
  /* `canvas`, `sub` and `previous` must each hold width*height*channels*2
   * bytes. `tmp` must hold 57 + all compressed bytes of the largest frame;
   * `work` must hold cats_native_png_inspect()'s work_required for that frame.
   * Returned canvas uses PNG-native big-endian 16-bit samples, no downsample.
   * Handles default/poster IDAT not included in animation and fdAT split chunks.
   */
  static inline int cats_png_apng16_decode(const uint8_t *png, size_t bytes,
      uint32_t index, uint8_t *canvas, size_t canvas_cap,
      uint8_t *sub, size_t sub_cap, uint8_t *previous, size_t previous_cap,
      uint8_t *tmp, size_t tmp_cap, uint8_t *work, size_t work_cap,
      uint32_t *frame_count, unsigned *channels_out)
  {
    static const uint8_t sig[8] = {137u, 80u, 78u, 71u, 13u, 10u, 26u, 10u};
    cats_png_apng16_frame f;
    size_t pos = 8u, compressed = 0, need;
    uint32_t w, h, frames = 0, declared = 0, sequence = 0;
    unsigned channels, color, have_act = 0, seen_idat = 0, active = 0, first_before_idat = 0;
    int rc;
    if (frame_count) * frame_count = 0;
    if (channels_out) * channels_out = 0;
    if (!png || !canvas || !sub || !previous || !tmp || !work || bytes < 57u ||
        memcmp(png, sig, 8u))return CATS_NATIVE_PNG_BAD;
    if (cats_native_png__u32(png + 8u) != 13u || memcmp(png + 12u, "IHDR", 4u) ||
        png[24u] != 16u || png[26u] != 0u || png[27u] != 0u || png[28u] > 1u)return CATS_NATIVE_PNG_UNSUPPORTED;
    color = png[25u];
    channels = color == 0u ? 1u : color == 4u ? 2u : color == 2u ? 3u : color == 6u ? 4u : 0u;
    w = cats_native_png__u32(png + 16u);
    h = cats_native_png__u32(png + 20u);
    if (!channels || !w || !h || w > 65535u || h > 65535u ||
        (size_t)w > SIZE_MAX / ((size_t)channels * 2u) ||
        (size_t)h > SIZE_MAX / ((size_t)w * channels * 2u))return CATS_NATIVE_PNG_BAD;
    need = (size_t)w * h * channels * 2u;
    if (canvas_cap < need || sub_cap < need || previous_cap < need || tmp_cap < 57u)return CATS_NATIVE_PNG_NOSPACE;
    memcpy(tmp, png, 33u);
    memset(&f, 0, sizeof f);
    memset(canvas, 0, need);
    while (pos <= bytes && bytes - pos >= 12u) {
      size_t n = cats_native_png__u32(png + pos), payload;
      const uint8_t *t,*d;
      if (n > bytes - pos - 12u)return CATS_NATIVE_PNG_BAD;
      t = png + pos + 4u;
      d = png + pos + 8u;
      if (cats_native_png__u32(d + n) != cats_native_png__crc(t, n + 4u))return CATS_NATIVE_PNG_CRC;
      if (!memcmp(t, "IHDR", 4u)) {
        if (pos != 8u || n != 13u)return CATS_NATIVE_PNG_BAD;
      } else if (!memcmp(t, "acTL", 4u)) {
        if (have_act || active || seen_idat || n != 8u)return CATS_NATIVE_PNG_BAD;
        declared = cats_native_png__u32(d);
        if (!declared || declared > 65535u)return CATS_NATIVE_PNG_BAD;
        have_act = 1;
      } else if (!memcmp(t, "fcTL", 4u)) {
        if (!have_act || n != 26u || cats_native_png__u32(d) != sequence++)return CATS_NATIVE_PNG_BAD;
        if (active) {
          rc = cats_png_apng16__finish(&f, w, h, channels, canvas, sub, previous,
                                       tmp, tmp_cap, compressed, work, work_cap);
          if (rc)return rc;
          if (frames - 1u == index) {
            if (frame_count) * frame_count = declared;
            if (channels_out) * channels_out = channels;
            return CATS_NATIVE_PNG_OK;
          }
          cats_png_apng16__dispose(&f, w, channels, canvas, previous, need);
        }
        if (frames >= declared)return CATS_NATIVE_PNG_BAD;
        memset(&f, 0, sizeof f);
        f.w = cats_native_png__u32(d + 4u);
        f.h = cats_native_png__u32(d + 8u);
        f.x = cats_native_png__u32(d + 12u);
        f.y = cats_native_png__u32(d + 16u);
        f.dispose = d[24u];
        f.blend = d[25u];
        if (!f.w || !f.h || f.w > w || f.h > h || f.x > w - f.w || f.y > h - f.h ||
            f.dispose > 2u || f.blend > 1u)return CATS_NATIVE_PNG_BAD;
        if (!seen_idat && frames == 0) {
          if (f.w != w || f.h != h || f.x || f.y)return CATS_NATIVE_PNG_BAD;
          first_before_idat = 1;
        }
        frames++;
        active = 1;
        compressed = 0;
      } else if (!memcmp(t, "IDAT", 4u)) {
        if (!have_act || (!seen_idat && frames > 1u))return CATS_NATIVE_PNG_BAD;
        seen_idat = 1;
        if (active) {
          if (!first_before_idat || frames != 1u)return CATS_NATIVE_PNG_BAD;
          payload = n;
          if (payload > UINT32_MAX - compressed || payload > tmp_cap - 57u-compressed)return CATS_NATIVE_PNG_NOSPACE;
          memcpy(tmp + 41u+compressed, d, payload);
          compressed += payload;
          f.has_data = 1;
        }
      } else if (!memcmp(t, "fdAT", 4u)) {
        if (!seen_idat || !active || n < 4u || cats_native_png__u32(d) != sequence++ ||
            (first_before_idat && frames == 1u))return CATS_NATIVE_PNG_BAD;
        payload = n - 4u;
        if (payload > UINT32_MAX - compressed || payload > tmp_cap - 57u-compressed)return CATS_NATIVE_PNG_NOSPACE;
        memcpy(tmp + 41u+compressed, d + 4u, payload);
        compressed += payload;
        f.has_data = 1;
      } else if (!memcmp(t, "IEND", 4u)) {
        if (n || !active || !f.has_data || frames != declared || pos + 12u != bytes)return CATS_NATIVE_PNG_BAD;
        rc = cats_png_apng16__finish(&f, w, h, channels, canvas, sub, previous,
                                     tmp, tmp_cap, compressed, work, work_cap);
        if (rc)return rc;
        if (index != frames - 1u)return CATS_NATIVE_PNG_BAD;
        if (frame_count) * frame_count = declared;
        if (channels_out) * channels_out = channels;
        return CATS_NATIVE_PNG_OK;
      } else if (!(t[0] & 32u))return CATS_NATIVE_PNG_UNSUPPORTED;
      pos += 12u+n;
    }
    return CATS_NATIVE_PNG_BAD;
  }

  /* v1752: standard APNG rectangles, global indexed palettes, native 8/16-bit
   * direct color and size-measured SOURCE/NONE deltas. Allocating convenience
   * API; older caller-scratch PNG/APNG entry points remain unchanged. */
#include <stdlib.h>
#define CATS_APNG_MAX_BYTES_V1752 ((size_t)128u*1024u*1024u)
  typedef struct cats_apng_config_v1752 {
    uint32_t width, height, plays;
    unsigned color, depth, interlace; /* PNG color type; indexed input unpacked */
    const uint8_t *palette,*alpha;
    unsigned colors, alpha_count;
  } cats_apng_config_v1752;
  typedef struct cats_apng_frame_v1752 {
    uint32_t x, y, width, height;
    uint16_t delay_num, delay_den;
    unsigned dispose, blend;
    const uint8_t *pixels;
    size_t stride, bytes;
  } cats_apng_frame_v1752;
  typedef struct cats_apng_stats_v1752 {
    size_t frames, cropped_frames, rectangle_pixels;
  } cats_apng_stats_v1752;
  typedef struct cats_apng_info_v1752 {
    uint32_t width, height, frames, plays;
    unsigned color, depth, interlace, rgba_depth, poster;
  } cats_apng_info_v1752;
  typedef int (*cats_apng_callback_v1752)(void*, uint32_t, const cats_apng_frame_v1752*, const uint8_t*, size_t);
  typedef struct cats_apng__buf_v1752 {
    uint8_t *p;
    size_t n, cap, limit;
  } cats_apng__buf_v1752;
  static inline int cats_apng__reserve_v1752(cats_apng__buf_v1752 *b, size_t add)
  {
    size_t need, cap;
    uint8_t *p;
    if (!cats_native_png__add(b->n, add, &need) || need > b->limit)return 0;
    if (need <= b->cap)return 1;
    cap = b->cap ? b->cap : 256u;
    while (cap < need) {
      if (cap > b->limit / 2u) {
        cap = b->limit;
        break;
      }
      cap *= 2u;
    }
    if (cap > b->limit)cap = b->limit;
    p = (uint8_t*)realloc(b->p, cap);
    if (!p)return 0;
    b->p = p;
    b->cap = cap;
    return 1;
  }
  static inline int cats_apng__append_v1752(cats_apng__buf_v1752 *b, const uint8_t *p, size_t n)
  {
    if (!cats_apng__reserve_v1752(b, n))return 0;
    if (n)memcpy(b->p + b->n, p, n);
    b->n += n;
    return 1;
  }
  static inline int cats_apng__chunk_v1752(cats_apng__buf_v1752*b, const char*t, const uint8_t*p, size_t n, int prefix, uint32_t seq)
  {
    size_t a;
    if (!cats_native_png__add(n, prefix ? 16u : 12u, &a) || !cats_apng__reserve_v1752(b, a))return 0;
    return cats_native_png__apng_chunk(b->p, b->cap, &b->n, t, p, n, prefix, seq);
  }
  static inline unsigned cats_apng__step_v1752(const cats_apng_config_v1752 *c)
  {
    unsigned ch;
    if (!c || !c->width || !c->height || c->width > 65535u || c->height > 65535u || c->interlace > 1u)return 0;
    ch = cats_native_png__channels(c->color);
    if (c->color == 3u) {
      if (!c->palette || !c->colors || c->colors > 256u || c->alpha_count > c->colors || (c->alpha_count && !c->alpha) ||
          (c->depth != 1u && c->depth != 2u && c->depth != 4u && c->depth != 8u) || c->colors > (1u << c->depth))return 0;
      return 1;
    }
    if (!ch || (c->depth != 8u && c->depth != 16u) || c->colors || c->alpha_count)return 0;
    return ch * (c->depth / 8u);
  }
  static inline int cats_apng__rect_v1752(const cats_apng_config_v1752 *c, const cats_apng_frame_v1752 *f, unsigned step)
  {
    size_t row, need;
    return f->pixels && f->width && f->height && f->width <= c->width && f->height <= c->height &&
           f->x <= c->width - f->width && f->y <= c->height-f->height&&f->dispose <= 2u && f->blend <= 1u &&
           cats_native_png__mul(f->width, step, &row) && f->stride >= row &&
           cats_native_png__mul(f->height - 1u, f->stride, &need) && cats_native_png__add(need, row, &need) && need <= f->bytes;
  }
  /* Preserve old fixed-Huffman core, but use stored DEFLATE when shorter in
   * the new path, including indexed and high-depth images. Filtered scratch
   * already contains the complete PNG pass stream. */
  static inline int cats_apng__frame_png_v1752(const cats_apng_config_v1752*c, const cats_apng_frame_v1752*f, uint8_t*tmp, size_t cap, size_t*used, uint8_t*scratch, size_t sc, int32_t*hash)
  {
    cats_native_png_info q;
    size_t pos = 33u, raw, zsize, blocks, at, off = 0, rem;
    int rc;
    if (c->color == 3u)rc = cats_native_png_encode_indexed(f->pixels, f->stride, f->width, f->height, c->palette, c->colors, c->alpha, c->alpha_count, c->depth, c->interlace, tmp, cap, used, scratch, sc, hash, 32768u);
    else rc = cats_native_png__encode_direct(f->pixels, f->stride, f->width, f->height, cats_native_png__channels(c->color), c->depth, c->interlace, tmp, cap, used, scratch, sc, hash, 32768u);
    if (rc)return rc;
    memset(&q, 0, sizeof(q));
    q.width = f->width;
    q.height = f->height;
    q.color = (uint8_t)c->color;
    q.depth = (uint8_t)c->depth;
    q.interlace = (uint8_t)c->interlace;
    if (!cats_native_png__layout(&q, &raw))return CATS_NATIVE_PNG_BAD;
    while (pos + 12u <= *used && memcmp(tmp + pos + 4u, "IDAT", 4))pos += 12u+cats_native_png__u32(tmp + pos);
    if (pos + 12u > *used)return CATS_NATIVE_PNG_BAD;
    blocks = (raw + 65534u) / 65535u;
    zsize = raw + blocks * 5u+6u;
    if (zsize >= cats_native_png__u32(tmp + pos))return 0;
    if (zsize + pos + 24u > cap)return CATS_NATIVE_PNG_NOSPACE;
    cats_native_png__put32(tmp + pos, (uint32_t)zsize);
    at = pos + 8u;
    tmp[at++] = 0x78;
    tmp[at++] = 0x01;
    for (rem = raw; rem;) {
      size_t n = rem > 65535u ? 65535u : rem;
      tmp[at++] = (uint8_t)(rem == n);
      tmp[at++] = (uint8_t)n;
      tmp[at++] = (uint8_t)(n >> 8);
      tmp[at++] = (uint8_t)~n;
      tmp[at++] = (uint8_t)(~n >> 8);
      memcpy(tmp + at, scratch + off, n);
      at += n;
      off += n;
      rem -= n;
    }
    cats_native_png__put32(tmp + at, cats_native_png__adler(scratch, raw));
    at += 4u;
    cats_native_png__put32(tmp + at, cats_native_png__crc(tmp + pos + 4u, zsize + 4u));
    at += 4u;
    cats_native_png__put32(tmp + at, 0);
    memcpy(tmp + at + 4u, "IEND", 4u);
    cats_native_png__put32(tmp + at + 8u, cats_native_png__crc(tmp + at + 4u, 4u));
    *used = at + 12u;
    return 0;
  }
  static inline int cats_apng__idat_v1752(const uint8_t*p, size_t n, const uint8_t**z, size_t*zn)
  {
    size_t pos = 33u;
    while (pos + 12u <= n) {
      size_t sz = cats_native_png__u32(p + pos);
      if (sz > n - pos - 12u)return 0;
      if (!memcmp(p + pos + 4u, "IDAT", 4)) {
        *z = p + pos + 8u;
        *zn = sz;
        return 1;
      }
      pos += sz + 12u;
    }
    return 0;
  }
  /* adaptive=1 requires full SOURCE/NONE frames; losslessly compares the full
   * frame with the changed bounding rectangle (including an identical 1x1).
   * Explicit mode accepts any legal rectangle, blend, disposal and delays.
   * First frame is the static PNG image; output/stats unchanged on error. */
  static inline int cats_apng_encode_v1752(const cats_apng_config_v1752*c, const cats_apng_frame_v1752*frames, size_t count, unsigned adaptive, size_t max_bytes, uint8_t**out, size_t*written, cats_apng_stats_v1752*stats)
  {
    cats_apng__buf_v1752 b = {NULL, 0, 0, CATS_APNG_MAX_BYTES_V1752};
    cats_apng_stats_v1752 st = {0, 0, 0};
    unsigned step = cats_apng__step_v1752(c);
    size_t cap, sc, k, total = 0, used, zn, z2n;
    uint8_t *tmp = NULL,*alt = NULL,*scratch = NULL, ctl[26], act[8];
    int32_t *hash = NULL;
    const uint8_t *z = NULL,*z2 = NULL;
    uint32_t seq = 0;
    int rc = CATS_NATIVE_PNG_BAD;
    if (!step || !frames || !count || count > 4096u || adaptive > 1u || !out || !written)return rc;
    if (max_bytes && max_bytes < b.limit)b.limit = max_bytes;
    for (k = 0; k < count; k++) {
      const cats_apng_frame_v1752*f = frames + k;
      size_t raw;
      if (!cats_apng__rect_v1752(c, f, step) || ((!k || adaptive) && (f->x || f->y || f->width != c->width || f->height != c->height)) ||
          (adaptive && (f->dispose || f->blend)) || !cats_native_png__mul((size_t)f->width * f->height, step, &raw) ||
          !cats_native_png__add(total, raw, &total) || total > CATS_APNG_MAX_BYTES_V1752)return rc;
    }
    if (c->color == 3u) {
      cap = cats_native_png_indexed_bound(c->width, c->height, c->depth, c->interlace);
      sc = cats_native_png_indexed_scratch_bound(c->width, c->height, c->depth, c->interlace);
    } else {
      cap = cats_native_png__direct_bound(c->width, c->height, cats_native_png__channels(c->color), c->depth, c->interlace);
      sc = cats_native_png__direct_scratch(c->width, c->height, cats_native_png__channels(c->color), c->depth, c->interlace);
    }
    if (!cap || !sc || cap > CATS_APNG_MAX_BYTES_V1752 || sc > CATS_APNG_MAX_BYTES_V1752)return CATS_NATIVE_PNG_NOSPACE;
    tmp = (uint8_t*)malloc(cap);
    alt = adaptive ? (uint8_t*)malloc(cap) : NULL;
    scratch = (uint8_t*)malloc(sc);
    hash = (int32_t*)malloc(32768u * sizeof(*hash));
    if (!tmp || (adaptive && !alt) || !scratch || !hash) {
      rc = CATS_NATIVE_PNG_NOSPACE;
      goto done;
    }
    cats_native_png__put32(act, (uint32_t)count);
    cats_native_png__put32(act + 4, c->plays);
    for (k = 0; k < count; k++) {
      cats_apng_frame_v1752 f = frames[k];
      uint32_t x, y, minx = f.width, miny = f.height, maxx = 0, maxy = 0;
      rc = cats_apng__frame_png_v1752(c, &f, tmp, cap, &used, scratch, sc, hash);
      if (rc)goto done;
      rc = CATS_NATIVE_PNG_BAD;
      if (!cats_apng__idat_v1752(tmp, used, &z, &zn))goto done;
      if (adaptive && k) {
        const cats_apng_frame_v1752 *p = frames + k - 1u;
        for (y = 0; y < f.height; y++)for (x = 0; x < f.width; x++)if (memcmp(f.pixels+(size_t)y * f.stride+(size_t)x * step, p->pixels + (size_t)y * p->stride + (size_t)x * step, step)) {
              if (x < minx)minx = x;
              if (y < miny)miny = y;
              if (x > maxx)maxx = x;
              if (y > maxy)maxy = y;
            }
        if (minx == f.width)minx = miny = maxx = maxy = 0;
        if (minx || miny || maxx + 1u < f.width || maxy + 1u < f.height) {
          cats_apng_frame_v1752 crop = f;
          size_t off;
          crop.x = minx;
          crop.y = miny;
          crop.width = maxx - minx + 1u;
          crop.height = maxy - miny + 1u;
          off = (size_t)miny * f.stride + (size_t)minx * step;
          crop.pixels += off;
          crop.bytes -= off;
          rc = cats_apng__frame_png_v1752(c, &crop, alt, cap, &used, scratch, sc, hash);
          if (rc)goto done;
          rc = CATS_NATIVE_PNG_BAD;
          if (!cats_apng__idat_v1752(alt, used, &z2, &z2n))goto done;
          if (z2n < zn) {
            f = crop;
            z = z2;
            zn = z2n;
            st.cropped_frames++;
          }
        }
      }
      rc = CATS_NATIVE_PNG_NOSPACE;
      if (!k) {
        if (!cats_apng__append_v1752(&b, tmp, 33u) || !cats_apng__chunk_v1752(&b, "acTL", act, 8u, 0, 0))goto done;
        if (c->color == 3u && (!cats_apng__chunk_v1752(&b, "PLTE", c->palette, c->colors * 3u, 0, 0) || (c->alpha_count && !cats_apng__chunk_v1752(&b, "tRNS", c->alpha, c->alpha_count, 0, 0))))goto done;
      }
      cats_native_png__put32(ctl, seq++);
      cats_native_png__put32(ctl + 4, f.width);
      cats_native_png__put32(ctl + 8, f.height);
      cats_native_png__put32(ctl + 12, f.x);
      cats_native_png__put32(ctl + 16, f.y);
      cats_png_apng16__put16(ctl + 20, f.delay_num);
      cats_png_apng16__put16(ctl + 22, f.delay_den);
      ctl[24] = (uint8_t)f.dispose;
      ctl[25] = (uint8_t)f.blend;
      if (!cats_apng__chunk_v1752(&b, "fcTL", ctl, 26u, 0, 0) || !cats_apng__chunk_v1752(&b, k ? "fdAT" : "IDAT", z, zn, k != 0, k ? seq++ : 0))goto done;
      st.frames++;
      st.rectangle_pixels += (size_t)f.width * f.height;
    }
    if (!cats_apng__chunk_v1752(&b, "IEND", NULL, 0, 0, 0))goto done;
    *out = b.p;
    *written = b.n;
    if (stats) * stats = st;
    b.p = NULL;
    rc = 0;
done: free(b.p);
    free(tmp);
    free(alt);
    free(scratch);
    free(hash);
    return rc;
  }
  /* Packed full frame input with exact RGBA color preservation. If requested,
   * compare an exact global indexed palette (<=256 distinct RGBA tuples) with
   * the direct RGBA8 stream. No quantization. Palette order is first use. */
  static inline int cats_apng_encode_packed_v1752(const cats_apng_config_v1752*c, const uint8_t*raw, size_t bytes, size_t count, const uint16_t*delays, uint16_t delay_num, uint16_t delay_den, unsigned adaptive, unsigned palette_auto, size_t max_bytes, uint8_t**out, size_t*written, cats_apng_stats_v1752*stats)
  {
    unsigned step = cats_apng__step_v1752(c);
    size_t pitch, need, k, n = 0, pn = 0;
    cats_apng_frame_v1752 *f;
    uint8_t *a = NULL,*b = NULL,*idx = NULL;
    cats_apng_stats_v1752 as, bs;
    int rc, br = CATS_NATIVE_PNG_BAD;
    if (!step || !raw || !count || count > 4096u || !out || !written || palette_auto > 1u || (palette_auto && (c->color != 6u || c->depth != 8u)) ||
        !cats_native_png__mul((size_t)c->width * c->height, step, &pitch) || !cats_native_png__mul(pitch, count, &need) || need != bytes || need > CATS_APNG_MAX_BYTES_V1752)return CATS_NATIVE_PNG_BAD;
    f = (cats_apng_frame_v1752*)calloc(count, sizeof(*f));
    if (!f)return CATS_NATIVE_PNG_NOSPACE;
    for (k = 0; k < count; k++) {
      f[k].width = c->width;
      f[k].height = c->height;
      f[k].pixels = raw + k * pitch;
      f[k].stride = (size_t)c->width * step;
      f[k].bytes = pitch;
      f[k].delay_num = delays ? delays[2 * k] : delay_num;
      f[k].delay_den = delays ? delays[2 * k + 1] : delay_den;
    }
    rc = cats_apng_encode_v1752(c, f, count, adaptive, max_bytes, &a, &n, &as);
    if (palette_auto) {
      uint8_t pal[768], alpha[256];
      uint32_t key[256];
      uint16_t slots[512] = {0};
      unsigned colors = 0;
      size_t i, px = need / 4u;
      unsigned j;
      idx = (uint8_t*)malloc(px);
      if (idx) {
        for (i = 0; i < px; i++) {
          uint32_t v = cats_native_png__u32(raw + 4 * i);
          unsigned h = (unsigned)((v * UINT32_C(2654435761)) >> 23);
          while (slots[h] && key[slots[h] - 1u] != v)h = (h + 1u) & 511u;
          if (!slots[h]) {
            if (colors == 256u)break;
            slots[h] = (uint16_t)(colors + 1u);
            key[colors] = v;
            memcpy(pal + 3u * colors, raw + 4 * i, 3u);
            alpha[colors] = raw[4 * i + 3u];
            colors++;
          }
          j = slots[h] - 1u;
          idx[i] = (uint8_t)j;
        }
        if (i == px) {
          cats_apng_config_v1752 pc = *c;
          pc.color = 3u;
          pc.depth = cats_native_png_indexed_depth(colors);
          pc.colors = colors;
          pc.palette = pal;
          pc.alpha = alpha;
          pc.alpha_count = colors;
          while (pc.alpha_count && alpha[pc.alpha_count - 1u] == 255u)pc.alpha_count--;
          for (k = 0; k < count; k++) {
            f[k].pixels = idx + k * pitch / 4u;
            f[k].stride = c->width;
            f[k].bytes = pitch / 4u;
          }
          br = cats_apng_encode_v1752(&pc, f, count, adaptive, max_bytes, &b, &pn, &bs);
        }
      }
    }
    if (!br && (rc || pn < n)) {
      free(a);
      a = b;
      b = NULL;
      n = pn;
      as = bs;
      rc = 0;
    }
    if (!rc) {
      *out = a;
      *written = n;
      if (stats) * stats = as;
      a = NULL;
    }
    free(a);
    free(b);
    free(idx);
    free(f);
    return rc;
  }

  /* Inflate one animation rectangle into RGBA8 or big-endian RGBA16, including
   * native PNG low-depth gray/indexed and tRNS. Share the PNG filter/Adam7 core. */
  static inline int cats_apng__rgba_v1752(cats_native_png_info q, const uint8_t*z, size_t zn, uint8_t*filtered, size_t fc, uint8_t*rgba, const uint8_t*pal, unsigned pn, const uint8_t*alpha, size_t an)
  {
    size_t raw, offset = 0;
    unsigned p, ch = cats_native_png__channels(q.color);
    unsigned step = q.depth == 16u ? 8u : 4u;
    int rc;
    if (!cats_native_png__layout(&q, &raw) || raw > fc)return CATS_NATIVE_PNG_NOSPACE;
    rc = cats_native_png__inflate(z, zn, filtered, raw);
    if (rc)return rc;
    for (p = 0; p < (q.interlace ? 7u : 1u); p++) {
      uint32_t w = q.interlace ? cats_native_png__pw(q.width, cats_native_png__x0[p], cats_native_png__xs[p]) : q.width;
      uint32_t h = q.interlace ? cats_native_png__pw(q.height, cats_native_png__y0[p], cats_native_png__ys[p]) : q.height;
      unsigned xs = q.interlace ? cats_native_png__xs[p] : 1u, ys = q.interlace ? cats_native_png__ys[p] : 1u;
      unsigned x0 = q.interlace ? cats_native_png__x0[p] : 0u, y0 = q.interlace ? cats_native_png__y0[p] : 0u;
      unsigned bpp = (ch * q.depth + 7u) / 8u;
      size_t rowbytes = ((size_t)w * ch * q.depth + 7u) / 8u;
      uint8_t*prev = NULL;
      uint32_t x, y;
      if (!w || !h)continue;
      for (y = 0; y < h; y++) {
        uint8_t *row = filtered + offset + 1u;
        if (!cats_native_png__unfilter(row, prev, rowbytes, bpp, filtered[offset]))return CATS_NATIVE_PNG_BAD;
        for (x = 0; x < w; x++) {
          uint8_t*d = rgba + ((size_t)(y0 + y * ys) * q.width + x0 + x * xs) * step;
          if (step == 4u) {
            if (q.color == 3u && cats_native_png__sample(row, x, q.depth) >= pn)return CATS_NATIVE_PNG_BAD;
            cats_native_png__pixel(&q, row, x, pal, pn, alpha, an, d);
          } else {
            const uint8_t*s = row + (size_t)x * ch * 2u;
            unsigned a = 65535u;
            if (q.color == 0u || q.color == 4u) {
              memcpy(d, s, 2u);
              memcpy(d + 2, s, 2u);
              memcpy(d + 4, s, 2u);
              if (q.color == 4u)a = cats_png_apng16__u16(s + 2);
              else if (an == 2u && !memcmp(s, alpha, 2u))a = 0;
            } else {
              memcpy(d, s, 6u);
              if (q.color == 6u)a = cats_png_apng16__u16(s + 6);
              else if (an == 6u && !memcmp(s, alpha, 6u))a = 0;
            }
            cats_png_apng16__put16(d + 6, a);
          }
        }
        prev = row;
        offset += rowbytes + 1u;
      }
    }
    return offset == raw ? 0 : CATS_NATIVE_PNG_BAD;
  }
  static inline void cats_apng__composite_v1752(uint8_t*dst, const uint8_t*src, unsigned step, unsigned blend)
  {
    unsigned b = step / 4u, a, da, max = b == 2u ? 65535u : 255u, c;
    uint64_t alpha;
    if (!blend) {
      memcpy(dst, src, step);
      return;
    }
    a = b == 2u ? cats_png_apng16__u16(src + 3u * b) : src[3];
    da = b == 2u ? cats_png_apng16__u16(dst + 3u * b) : dst[3];
    if (!a)return;
    if (a == max || !da) {
      memcpy(dst, src, step);
      return;
    }
    alpha = (uint64_t)a * max + (uint64_t)da * (max - a);
    for (c = 0; c < 3u; c++) {
      unsigned v = b == 2u ? cats_png_apng16__u16(src + 2u * c) : src[c], d = b == 2u ? cats_png_apng16__u16(dst + 2u * c) : dst[c];
      unsigned r = (unsigned)(((uint64_t)v * a * max + (uint64_t)d * da * (max - a) + alpha / 2u) / alpha);
      if (b == 2u)cats_png_apng16__put16(dst + 2u * c, r);
      else dst[c] = (uint8_t)r;
    }
    a = (unsigned)((alpha + max / 2u) / max);
    if (b == 2u)cats_png_apng16__put16(dst + 6u, a);
    else dst[3] = (uint8_t)a;
  }
  static inline int cats_apng__finish_v1752(const cats_native_png_info*ih, const cats_apng_frame_v1752*f, const cats_apng__buf_v1752*z, uint8_t*filtered, size_t fc, uint8_t*sub, uint8_t*canvas, uint8_t*previous, size_t canvas_bytes, const uint8_t*pal, unsigned pn, const uint8_t*alpha, size_t an, uint32_t index, cats_apng_callback_v1752 cb, void*user, int poster)
  {
    cats_native_png_info q = *ih;
    unsigned step = ih->depth == 16u ? 8u : 4u;
    uint32_t x, y;
    int rc;
    if (!poster) {
      q.width = f->width;
      q.height = f->height;
    }
    if (!z->n)return CATS_NATIVE_PNG_BAD;
    rc = cats_apng__rgba_v1752(q, z->p, z->n, filtered, fc, sub, pal, pn, alpha, an);
    if (rc || poster)return rc;
    if (f->dispose == 2u)memcpy(previous, canvas, canvas_bytes);
    for (y = 0; y < f->height; y++)for (x = 0; x < f->width; x++)cats_apng__composite_v1752(canvas+((size_t)(f->y+y) * ih->width+f->x+x) * step, sub+((size_t)y * f->width + x) * step, step, f->blend);
    if (cb && cb(user, index, f, canvas, canvas_bytes))return CATS_NATIVE_PNG_BAD;
    if (f->dispose == 2u)memcpy(canvas, previous, canvas_bytes);
    else if (f->dispose == 1u)for (y = 0; y < f->height; y++)memset(canvas + ((size_t)(f->y + y) * ih->width + f->x) * step, 0, (size_t)f->width * step);
    return 0;
  }
  /* All-frame decoder with strict CRC/sequence/count validation. Callback canvas
   * is ephemeral; earlier callbacks may occur before a later error. Poster PNG
   * is validated but not returned. Native 16-bit data remains RGBA16 BE. */
  static inline int cats_apng_decode_v1752(const uint8_t*p, size_t bytes, size_t max_raw, cats_apng_callback_v1752 cb, void*user, cats_apng_info_v1752*out)
  {
    cats_native_png_info ih;
    cats_apng_info_v1752 info;
    cats_apng_frame_v1752 f;
    cats_apng__buf_v1752 z = {NULL, 0, 0, CATS_APNG_MAX_BYTES_V1752};
    size_t pos = 8u, canvas_bytes, an = 0;
    uint32_t seq = 0, seen = 0;
    unsigned pn = 0, act = 0, idat = 0, active = 0, first = 0;
    uint8_t *canvas = NULL,*sub = NULL,*previous = NULL,*filtered = NULL;
    const uint8_t *pal = NULL,*alpha = NULL;
    int rc;
    if (!p || bytes > CATS_APNG_MAX_BYTES_V1752)return CATS_NATIVE_PNG_BAD;
    rc = cats_native_png__inspect(p, bytes, &ih, &bytes);
    if (rc)return rc;
    memset(&info, 0, sizeof(info));
    memset(&f, 0, sizeof(f));
    info.width = ih.width;
    info.height = ih.height;
    info.color = ih.color;
    info.depth = ih.depth;
    info.interlace = ih.interlace;
    info.rgba_depth = ih.depth == 16u ? 16u : 8u;
    if (!cats_native_png__mul(ih.rgba_required, info.rgba_depth / 8u, &canvas_bytes) || canvas_bytes > CATS_APNG_MAX_BYTES_V1752 || ih.raw > CATS_APNG_MAX_BYTES_V1752)return CATS_NATIVE_PNG_NOSPACE;
    if (!max_raw || max_raw > CATS_APNG_MAX_BYTES_V1752)max_raw = CATS_APNG_MAX_BYTES_V1752;
    while (pos + 12u <= bytes) {
      size_t n = cats_native_png__u32(p + pos);
      const uint8_t*t = p + pos + 4u,*d = t + 4u;
      rc = CATS_NATIVE_PNG_BAD;
      if (!memcmp(t, "acTL", 4)) {
        if (act || idat || active || n != 8u)goto done;
        info.frames = cats_native_png__u32(d);
        info.plays = cats_native_png__u32(d + 4u);
        if (!info.frames || info.frames > 4096u)goto done;
        rc = CATS_NATIVE_PNG_NOSPACE;
        if (canvas_bytes > max_raw / info.frames)goto done;
        canvas = (uint8_t*)calloc(1, canvas_bytes);
        previous = (uint8_t*)malloc(canvas_bytes);
        sub = (uint8_t*)malloc(canvas_bytes);
        filtered = (uint8_t*)malloc(ih.raw);
        if (!canvas || !previous || !sub || !filtered)goto done;
        act = 1;
      } else if (!memcmp(t, "PLTE", 4)) {
        pal = d;
        pn = (unsigned)n / 3u;
        if (ih.color == 3u && pn > (1u << ih.depth))goto done;
      } else if (!memcmp(t, "tRNS", 4)) {
        alpha = d;
        an = n;
        if (ih.color == 3u && an > pn)goto done;
      } else if (!memcmp(t, "fcTL", 4)) {
        if (!act || n != 26u || cats_native_png__u32(d) != seq++ || seen >= info.frames)goto done;
        if (active || (idat && !seen)) {
          rc = cats_apng__finish_v1752(&ih, &f, &z, filtered, ih.raw, sub, canvas, previous, canvas_bytes, pal, pn, alpha, an, seen ? seen - 1u : 0u, cb, user, !active);
          if (rc)goto done;
          if (!active)info.poster = 1;
        }
        rc = CATS_NATIVE_PNG_BAD;
        z.n = 0;
        memset(&f, 0, sizeof(f));
        f.width = cats_native_png__u32(d + 4u);
        f.height = cats_native_png__u32(d + 8u);
        f.x = cats_native_png__u32(d + 12u);
        f.y = cats_native_png__u32(d + 16u);
        f.delay_num = (uint16_t)cats_png_apng16__u16(d + 20u);
        f.delay_den = (uint16_t)cats_png_apng16__u16(d + 22u);
        f.dispose = d[24];
        f.blend = d[25];
        if (!f.width || !f.height || f.width > ih.width || f.height > ih.height || f.x > ih.width - f.width || f.y > ih.height - f.height || f.dispose > 2u || f.blend > 1u)goto done;
        if (!idat) {
          if (seen || f.x || f.y || f.width != ih.width || f.height != ih.height)goto done;
          first = 1;
        }
        seen++;
        active = 1;
      } else if (!memcmp(t, "IDAT", 4)) {
        if (!act || (active && (!first || seen != 1u)))goto done;
        idat = 1;
        rc = CATS_NATIVE_PNG_NOSPACE;
        if (!cats_apng__append_v1752(&z, d, n))goto done;
      } else if (!memcmp(t, "fdAT", 4)) {
        if (!idat || !active || n < 4u || (first && seen == 1u) || cats_native_png__u32(d) != seq++)goto done;
        rc = CATS_NATIVE_PNG_NOSPACE;
        if (!cats_apng__append_v1752(&z, d + 4u, n - 4u))goto done;
      } else if (!memcmp(t, "IEND", 4)) {
        if (!act || !idat || !active || seen != info.frames)goto done;
        rc = cats_apng__finish_v1752(&ih, &f, &z, filtered, ih.raw, sub, canvas, previous, canvas_bytes, pal, pn, alpha, an, seen - 1u, cb, user, 0);
        if (!rc && out) * out = info;
        goto done;
      }
      pos += 12u+n;
    }
    rc = CATS_NATIVE_PNG_BAD;
done: free(z.p);
    free(canvas);
    free(sub);
    free(previous);
    free(filtered);
    return rc;
  }

#ifdef __cplusplus
}
#endif
#endif


/* ---- end cats_png.h ---- */


/* ---- inlined from cats_jpeg.h ---- */
/* cats_jpeg.h - C99 single-header, standalone baseline and progressive JPEG codec.
 * Copyright (c) 2026. MIT license. No external codec or runtime dependency.
 * Public API: cats_jpeg_decode / cats_jpeg_encode / cats_jpeg_free.
 * Define CATS_JPEG_IMPLEMENTATION in exactly one translation unit.
 * 8-bit Huffman JPEG: baseline scan or progressive spectral/successive scans;
 * 1 or 3 components (gray, YCbCr), including common 4:2:0/4:2:2/4:4:4.
 */
#ifndef CATS_JPEG_H
#define CATS_JPEG_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

  typedef struct cats_jpeg_image {
    unsigned width, height, channels; /* output is interleaved RGB or gray */
    unsigned char *pixels;             /* malloc owned; cats_jpeg_free */
  } cats_jpeg_image;

  typedef enum cats_jpeg_status {
    CATS_JPEG_OK = 0,
    CATS_JPEG_INVALID = -1,
    CATS_JPEG_UNSUPPORTED = -2,
    CATS_JPEG_NOMEM = -3
  } cats_jpeg_status;

  static inline int cats_jpeg_decode(const void *data, size_t size, cats_jpeg_image *output);
  /* channels may be 1 (gray), 3 (RGB), or 4 (RGBA, alpha ignored).
     quality: 1 to 100. Output is malloc owned; on failure NULL/0. */
  static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                     unsigned channels, int quality,
                                     unsigned char **encoded, size_t *encoded_size);
  /* Encode sequential JPEG by default, or an SOF2 progressive JPEG using
   * DC scan followed by one AC scan per component (no refinement scans).
   * Both are native C99; no libjpeg dependency. */
  static inline int cats_jpeg_encode_progressive(const unsigned char *pixels,
      unsigned width, unsigned height, unsigned channels, int quality,
      unsigned char **encoded, size_t *encoded_size);
  /* v1707: checked 8-bit DCT JPEG and frame-at-a-time MJPEG encoder.
   * Full-range planar Y,Cb,Cr input has ceil-divided chroma dimensions, no strides.
   * RGB/RGBA uses JFIF conversion and box-filtered, centered subsampling.
   * Restart interval counts MCUs in each scan; zero disables it. */
#define CATS_JPEG_GRAY_V1707 0u
#define CATS_JPEG_RGB_V1707 1u
#define CATS_JPEG_RGBA_V1707 2u
#define CATS_JPEG_YCBCR_V1707 3u
#define CATS_JPEG_444_V1707 0u
#define CATS_JPEG_422_V1707 1u
#define CATS_JPEG_420_V1707 2u
  typedef struct cats_jpeg_config_v1707 {
    unsigned width, height, format, sampling, quality, progressive, restart_interval;
  } cats_jpeg_config_v1707;
  static inline size_t cats_jpeg_input_bytes_v1707(const cats_jpeg_config_v1707 *c);
  /* On failure output and size are unchanged; successful output is malloc-owned. */
  static inline int cats_jpeg_encode_ex_v1707(const uint8_t *src, size_t src_bytes,
      const cats_jpeg_config_v1707 *c, uint8_t **out, size_t *bytes);
  typedef struct cats_mjpeg_control_v1707 {
    unsigned quality_min, quality_max, target_bps;
    size_t max_frame_bytes;
  } cats_mjpeg_control_v1707;
  typedef struct cats_mjpeg_stream_v1707 {
    cats_jpeg_config_v1707 config;
    cats_mjpeg_control_v1707 control;
    size_t frame_bytes;
    unsigned fps_num, fps_den, last_quality, finished, fragmented;
    uint64_t frames, total_bytes, phase, total_wire_bytes;
    int64_t balance_bytes;
  } cats_mjpeg_stream_v1707;
  typedef struct cats_mjpeg_packet_v1707 {
    uint64_t frame_index, total_bytes, grant_bytes, budget_bytes;
    int64_t balance_bytes;
    size_t bytes, payload_bytes, init_bytes;
    unsigned quality, trials, over_budget;
  } cats_mjpeg_packet_v1707;
  /* Baseline MJPEG, concatenated independently decodable JFIF images,
   * or single-track fragmented MOV (jpeg sample entry). Rate/cap count only
   * JPEG payload; total_wire_bytes includes all emitted container bytes.
   * No timing metadata in elementary output. Target zero
   * uses fixed quality; nonzero uses measured quality search. Hard cap failure
   * returns -4. All rejected operations preserve state and outputs. */
  static inline int cats_mjpeg_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
      const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den,
      const cats_mjpeg_control_v1707 *r);
  /* Initialize direct Photo-JPEG fragmented MOV output. The first packet also
   * contains ftyp/moov; subsequent packets contain one moof/mdat pair. */
  static inline int cats_mjpeg_mov_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
      const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den,
      const cats_mjpeg_control_v1707 *r);
  static inline int cats_mjpeg_stream_set_control_v1707(cats_mjpeg_stream_v1707 *s,
      const cats_mjpeg_control_v1707 *r);
  static inline int cats_mjpeg_stream_push_v1707(cats_mjpeg_stream_v1707 *s,
      const uint8_t *src, size_t src_bytes, uint8_t **out, size_t *bytes,
      cats_mjpeg_packet_v1707 *meta);
  static inline int cats_mjpeg_stream_finish_v1707(cats_mjpeg_stream_v1707 *s);
  static inline void cats_jpeg_free(void *p);
  /* Extended sequential DCT (SOF1) at 12-bit precision; grayscale / RGB.
   * Input/output are uint16_t samples in the range 0..4095. JPEG is lossy.
   * Output is malloc owned; free with cats_jpeg_free(). This is separate
   * from SOF3 lossless JPEG and 8-bit baseline/progressive JPEG. */
  typedef struct cats_jpeg12_image {
    unsigned width, height, channels; /* 1 = gray, 3 = RGB interleaved */
    uint16_t *pixels;
  } cats_jpeg12_image;
  static inline int cats_jpeg12_encode(const uint16_t *pixels, unsigned width, unsigned height,
                                       unsigned channels, int quality, unsigned char **encoded, size_t *encoded_size);
  /* 12-bit interleaved SOF1. Sampling: 0=4:4:4, 1=4:2:2, 2=4:2:0.
   * Only RGB accepts nonzero sampling. Chroma is box-filtered and decoded with
   * nearest-neighbor expansion. All operations are native, no JPEG SDK. */
  static inline int cats_jpeg12_encode_subsampled(const uint16_t *pixels, unsigned width,
      unsigned height, unsigned channels, int quality, unsigned sampling,
      unsigned char **encoded, size_t *encoded_size);
  static inline int cats_jpeg12_encode_gray(const uint16_t *pixels, unsigned width, unsigned height,
      int quality, unsigned char **encoded, size_t *encoded_size);
  static inline int cats_jpeg12_decode(const void *source, size_t bytes, cats_jpeg12_image *result);
  /* Decode into 12-bit interleaved Y, Cb, Cr instead of RGB.
   * Subsampled chroma is nearest-neighbor expanded; preserve source colorspace. */
  static inline int cats_jpeg12_decode_ycbcr(const void *source, size_t bytes, cats_jpeg12_image *result);
  static inline int cats_jpeg12_decode_gray(const void *source, size_t bytes, cats_jpeg12_image *result);


#ifdef __cplusplus
}
#endif

/* SOF3 lossless JPEG (a distinct JPEG coding process, not baseline DCT).
 * Enable definitions once with CATS_JPEG_LOSSLESS_IMPLEMENTATION.
 * No libjpeg dependency. For 2..16 bit, 1..4 full-resolution channels.
 */
#if defined(CATS_JPEG_LOSSLESS_IMPLEMENTATION) && !defined(CATS_NATIVE_LJPEG_IMPLEMENTATION)
#define CATS_NATIVE_LJPEG_IMPLEMENTATION
#endif

/* ---- inlined from cats_native_ljpeg.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_ljpeg.h - baseline Lossless JPEG (SOF3, JPEG process 14) decoder.
 * Original C99 single-header implementation, no external libraries, no heap.
 * Supports 2..16-bit precision, 1..4 full-resolution interleaved components,
 * Huffman DC, Ss predictors 1..7, Al point transforms and row-aligned RST.
 * No arithmetic coding, subsampling, multi-scan or JPEG-DCT support.
 * Output is uint16_t interleaved pixels; caller owns storage.
 * Define CATS_NATIVE_LJPEG_IMPLEMENTATION in one translation unit. */
#ifndef CATS_NATIVE_LJPEG_H
#define CATS_NATIVE_LJPEG_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_LJPEG_OK 0
#define CATS_NATIVE_LJPEG_INVALID -1
#define CATS_NATIVE_LJPEG_TRUNCATED -2
#define CATS_NATIVE_LJPEG_NOSPACE -3
#define CATS_NATIVE_LJPEG_UNSUPPORTED -4
#define CATS_NATIVE_LJPEG_OVERFLOW -5
  typedef struct cats_native_ljpeg_info {
    unsigned width, height, components, precision, predictor, point_transform, restart_interval;
  } cats_native_ljpeg_info;
  /* Inspect headers without reading the entropy data. */
  static inline int cats_native_ljpeg_parse(const uint8_t *jpeg, size_t length, cats_native_ljpeg_info *info);
  /* Encode an SOF3 stream with fixed canonical DC Huffman categories 0..16.
   * The stream is lossless; compressed size is not optimal. Writes one scan.
   * restart_interval = 0 or a positive multiple of width (in pixels).
   * Input samples are uint16_t interleaved, in frame/component order.
   * Destination capacity is in bytes. */
  static inline int cats_native_ljpeg_encode(const uint16_t *samples, unsigned width, unsigned height,
      unsigned components, unsigned precision, unsigned predictor,
      unsigned point_transform, unsigned restart_interval,
      uint8_t *dest, size_t cap, size_t *written);
  /* v1741: predictor 0 searches 1..7; table_policy 0=fixed, 1=also
   * shared adaptive, 2=also per-component adaptive. Point transform is exact
   * (discarded bits must be zero). Restart interval is row-aligned or zero.
   * max_bytes=0 means unlimited. Output malloc-owned, unchanged on failure. */
  typedef struct cats_jpeg_lossless_config_v1741 {
    unsigned width, height, components, precision, predictor, point_transform, restart_interval, table_policy;
    size_t max_bytes;
  } cats_jpeg_lossless_config_v1741;
  typedef struct cats_jpeg_lossless_stats_v1741 {
    size_t baseline_bytes, selected_bytes;
    unsigned predictor, table_mode, tables, trials;
  } cats_jpeg_lossless_stats_v1741;
  static inline int cats_jpeg_lossless_encode_adaptive_v1741(const uint16_t *samples, size_t count,
      const cats_jpeg_lossless_config_v1741 *config, uint8_t **out, size_t *bytes, cats_jpeg_lossless_stats_v1741 *stats);
  /* Decode an SOF3 image. output_elems counts u16 elements, NOT bytes. */
  static inline int cats_native_ljpeg_decode(const uint8_t *jpeg, size_t length, uint16_t *output, size_t output_elems, cats_native_ljpeg_info *info);
#ifdef __cplusplus
}
#endif
#endif
#ifdef CATS_NATIVE_LJPEG_IMPLEMENTATION
#ifndef CATS_NATIVE_LJPEG_IMPLEMENTED
#define CATS_NATIVE_LJPEG_IMPLEMENTED
#include <string.h>
#include <limits.h>
#include <stdlib.h>
typedef struct cats_native_lj_huff {
  int32_t mincode[17], maxcode[17];
  unsigned base[17];
  uint8_t vals[256];
  unsigned count;
  int valid;
} cats_native_lj_huff;
typedef struct cats_native_lj_ctx {
  cats_native_ljpeg_info info;
  cats_native_lj_huff tables[4];
  uint8_t ids[4], scan_ids[4], scan_tables[4];
  size_t entropy;
} cats_native_lj_ctx;
typedef struct cats_native_lj_bits {
  const uint8_t *src;
  size_t length, pos;
  unsigned cur, left;
} cats_native_lj_bits;
static unsigned cats_native_lj_be16(const uint8_t *p)
{
  return (unsigned)((p[0] << 8) | p[1]);
}
static int cats_native_lj_huff_init(cats_native_lj_huff*h, const uint8_t*p, size_t n)
{
  unsigned i, j, k = 0, code = 0;
  int32_t left = 1;
  if (n < 16)return CATS_NATIVE_LJPEG_TRUNCATED;
  memset(h, 0, sizeof(*h));
  for (i = 1; i <= 16; i++) {
    unsigned cnt = p[i - 1];
    left = (left << 1) - (int32_t)cnt;
    if (left < 0 || k + cnt > 256)return CATS_NATIVE_LJPEG_INVALID;
    if (cnt) {
      h->mincode[i] = (int32_t)code;
      h->maxcode[i] = (int32_t)(code + cnt - 1);
      h->base[i] = k;
    } else h->maxcode[i] = -1;
    code = (code + cnt) << 1;
    k += cnt;
  }
  if (k == 0 || n < 16 + k)return CATS_NATIVE_LJPEG_INVALID;
  h->count = k;
  for (j = 0; j < k; j++) {
    if (p[16 + j] > 16)return CATS_NATIVE_LJPEG_UNSUPPORTED;
    h->vals[j] = p[16 + j];
  }
  h->valid = 1;
  return 0;
}
static int cats_native_lj_headers(const uint8_t*s, size_t n, cats_native_lj_ctx*ctx)
{
  size_t pos = 2;
  unsigned got_sof = 0, ns = 0, i;
  if (!s || !ctx || n < 2)return CATS_NATIVE_LJPEG_INVALID;
  if (s[0] != 255 || s[1] != 0xd8)return CATS_NATIVE_LJPEG_INVALID;
  memset(ctx, 0, sizeof(*ctx));
  while (pos < n) {
    unsigned m, seglen;
    const uint8_t*p;
    size_t k;
    if (s[pos++] != 255)return CATS_NATIVE_LJPEG_INVALID;
    while (pos < n && s[pos] == 255)pos++;
    if (pos == n)return CATS_NATIVE_LJPEG_TRUNCATED;
    m = s[pos++];
    if (m == 0 || m == 0xd8 || m == 0xd9 || (m >= 0xd0 && m <= 0xd7))return CATS_NATIVE_LJPEG_INVALID;
    if (n - pos < 2)return CATS_NATIVE_LJPEG_TRUNCATED;
    seglen = cats_native_lj_be16(s + pos);
    if (seglen < 2 || seglen > n - pos)return CATS_NATIVE_LJPEG_TRUNCATED;
    p = s + pos + 2;
    k = seglen - 2;
    if (m == 0xc3) {
      unsigned c;
      if (got_sof || k < 6)return CATS_NATIVE_LJPEG_INVALID;
      ctx->info.precision = p[0];
      ctx->info.height = cats_native_lj_be16(p + 1);
      ctx->info.width = cats_native_lj_be16(p + 3);
      c = ctx->info.components = p[5];
      if (ctx->info.precision < 2 || ctx->info.precision > 16 || !ctx->info.width || !ctx->info.height || c < 1 || c > 4 || k < 6 + c * 3)return CATS_NATIVE_LJPEG_UNSUPPORTED;
      for (i = 0; i < c; i++) {
        unsigned j;
        if (p[6 + 3 * i + 1] != 0x11)return CATS_NATIVE_LJPEG_UNSUPPORTED;
        for (j = 0; j < i; j++)if (ctx->ids[j] == p[6 + 3 * i])return CATS_NATIVE_LJPEG_INVALID;
        ctx->ids[i] = p[6 + 3 * i];
      }
      got_sof = 1;
    } else if (m == 0xc4) {
      while (k) {
        unsigned t, c = 0;
        int rc;
        if (k < 17)return CATS_NATIVE_LJPEG_TRUNCATED;
        t = *p++;
        if ((t & 0xe0) != 0 || (t & 0x0f) > 3)return CATS_NATIVE_LJPEG_UNSUPPORTED;
        for (i = 0; i < 16; i++)c += p[i];
        if (c > 256 || k < 17 + c)return CATS_NATIVE_LJPEG_TRUNCATED;
        if ((t >> 4) == 0) {
          rc = cats_native_lj_huff_init(&ctx->tables[t & 15], p, k - 1);
          if (rc)return rc;
        }
        p += 16 + c;
        k -= 17 + c;
      }
    } else if (m == 0xdd) {
      if (k != 2)return CATS_NATIVE_LJPEG_INVALID;
      ctx->info.restart_interval = cats_native_lj_be16(p);
    } else if (m == 0xda) {
      unsigned used = 0;
      if (!got_sof || k < 4)return CATS_NATIVE_LJPEG_INVALID;
      ns = p[0];
      if (ns != ctx->info.components || k < 1 + ns * 2 + 3)return CATS_NATIVE_LJPEG_UNSUPPORTED;
      for (i = 0; i < ns; i++) {
        unsigned j, id = p[1 + 2 * i], table = p[2 + 2 * i] >> 4;
        if ((p[2 + 2 * i] & 15) != 0 || table > 3 || !ctx->tables[table].valid)return CATS_NATIVE_LJPEG_UNSUPPORTED;
        for (j = 0; j < ns; j++)if (ctx->ids[j] == id)break;
        if (j == ns || (used & (1u << j)))return CATS_NATIVE_LJPEG_INVALID;
        used |= 1u << j;
        /* Output channels retain the frame's declared ordering. */
        ctx->scan_ids[i] = (uint8_t)j;
        ctx->scan_tables[i] = (uint8_t)table;
      }
      ctx->info.predictor = p[1 + ns * 2];
      ctx->info.point_transform = p[3 + ns * 2] & 15;
      if (p[2 + ns * 2] != 0 || ctx->info.predictor < 1 || ctx->info.predictor > 7 || ctx->info.point_transform >= ctx->info.precision)return CATS_NATIVE_LJPEG_UNSUPPORTED;
      ctx->entropy = pos + seglen;
      return 0;
    } else if (m == 0xc0 || m == 0xc1 || m == 0xc2 || m == 0xc5 || m == 0xc6 || m == 0xc7 || m == 0xc9 || m == 0xca || m == 0xcb || m == 0xcd || m == 0xce || m == 0xcf) {
      return CATS_NATIVE_LJPEG_UNSUPPORTED;
    }
    pos += seglen;
  }
  return CATS_NATIVE_LJPEG_TRUNCATED;
}
static int cats_native_lj_getbit(cats_native_lj_bits*b, unsigned *value)
{
  if (!b->left) {
    unsigned v;
    if (b->pos >= b->length)return CATS_NATIVE_LJPEG_TRUNCATED;
    v = b->src[b->pos++];
    if (v == 255) {
      if (b->pos >= b->length)return CATS_NATIVE_LJPEG_TRUNCATED;
      if (b->src[b->pos++] != 0)return CATS_NATIVE_LJPEG_INVALID;
    }
    b->cur = v;
    b->left = 8;
  }
  *value = (b->cur >> (--b->left)) & 1u;
  return 0;
}
static int cats_native_lj_getbits(cats_native_lj_bits*b, unsigned n, unsigned *v)
{
  unsigned x = 0, bit;
  int rc;
  while (n--) {
    rc = cats_native_lj_getbit(b, &bit);
    if (rc)return rc;
    x = (x << 1) | bit;
  }
  *v = x;
  return 0;
}
static int cats_native_lj_symbol(cats_native_lj_bits*b, const cats_native_lj_huff*h, unsigned*symbol)
{
  unsigned code = 0, i, bit;
  int rc;
  for (i = 1; i <= 16; i++) {
    rc = cats_native_lj_getbit(b, &bit);
    if (rc)return rc;
    code = (code << 1) | bit;
    if (h->maxcode[i] >= 0 && (int32_t)code >= h->mincode[i] && (int32_t)code <= h->maxcode[i]) {
      unsigned idx = h->base[i] + code - (unsigned)h->mincode[i];
      if (idx >= h->count)return CATS_NATIVE_LJPEG_INVALID;
      *symbol = h->vals[idx];
      return 0;
    }
  }
  return CATS_NATIVE_LJPEG_INVALID;
}
static int cats_native_lj_half_floor(int v)
{
  return v >= 0 ? v / 2 : -((1 - v) / 2);
}
static int cats_native_lj_predict(unsigned pred, int a, int b, int c)
{
  switch (pred) {
  case 1:
    return a;
  case 2:
    return b;
  case 3:
    return c;
  case 4:
    return a + b - c;
  case 5:
    return a + cats_native_lj_half_floor(b - c);
  case 6:
    return b + cats_native_lj_half_floor(a - c);
  default:
    return (a + b) / 2;
  }
}
static int cats_native_lj_restart(cats_native_lj_bits*b, unsigned rst)
{
  /* Only restart intervals aligned to whole rows are accepted. */
  b->left = 0;
  if (b->pos + 2 > b->length)return CATS_NATIVE_LJPEG_TRUNCATED;
  if (b->src[b->pos] != 255 || b->src[b->pos + 1] != (uint8_t)(0xd0+rst))return CATS_NATIVE_LJPEG_INVALID;
  b->pos += 2;
  return 0;
}
static inline int cats_native_ljpeg_parse(const uint8_t*s, size_t n, cats_native_ljpeg_info*info)
{
  cats_native_lj_ctx c;
  int rc;
  if (!info)return CATS_NATIVE_LJPEG_INVALID;
  rc = cats_native_lj_headers(s, n, &c);
  if (rc)return rc;
  *info = c.info;
  return 0;
}
static inline int cats_native_ljpeg_decode(const uint8_t*s, size_t n, uint16_t*out, size_t count, cats_native_ljpeg_info*info)
{
  cats_native_lj_ctx ctx;
  cats_native_lj_bits b;
  size_t w, h, nc, y, x, needed;
  unsigned line_since_rst = 0, rst = 0, lines_per_restart = 0, pt, prec;
  int rc;
  if (!s || !out)return CATS_NATIVE_LJPEG_INVALID;
  rc = cats_native_lj_headers(s, n, &ctx);
  if (rc)return rc;
  w = ctx.info.width;
  h = ctx.info.height;
  nc = ctx.info.components;
  prec = ctx.info.precision;
  pt = ctx.info.point_transform;
  if (w > SIZE_MAX / h || w * h > SIZE_MAX / nc)return CATS_NATIVE_LJPEG_OVERFLOW;
  needed = w * h * nc;
  if (count < needed)return CATS_NATIVE_LJPEG_NOSPACE;
  if (ctx.info.restart_interval) {
    if (ctx.info.restart_interval % w)return CATS_NATIVE_LJPEG_UNSUPPORTED;
    lines_per_restart = ctx.info.restart_interval / (unsigned)w;
  }
  b.src = s;
  b.length = n;
  b.pos = ctx.entropy;
  b.left = 0;
  b.cur = 0;
  for (y = 0; y < h; y++) {
    if (lines_per_restart && line_since_rst == lines_per_restart) {
      rc = cats_native_lj_restart(&b, rst);
      if (rc)return rc;
      rst = (rst + 1) & 7;
      line_since_rst = 0;
    }
    for (x = 0; x < w; x++) {
      unsigned c;
      for (c = 0; c < nc; c++) {
        unsigned ci = ctx.scan_ids[c], cat, raw = 0;
        int diff, pr;
        size_t at = (y * w + x) * nc + ci;
        rc = cats_native_lj_symbol(&b, &ctx.tables[ctx.scan_tables[c]], &cat);
        if (rc)return rc;
        if (cat == 16)diff = 32768;
        else if (cat == 0)diff = 0;
        else {
          rc = cats_native_lj_getbits(&b, cat, &raw);
          if (rc)return rc;
          diff = (int)raw;
          if (raw < (1u << (cat - 1)))diff -= (1 << cat) -1;
        }
        if (line_since_rst == 0 && x == 0)pr = 1 << (prec - pt - 1);
        else if (line_since_rst == 0)pr = out[at - nc];
        else if (x == 0)pr = out[at - w * nc];
        else pr = cats_native_lj_predict(ctx.info.predictor, out[at - nc], out[at - w * nc], out[at - (w + 1) * nc]);
        out[at] = (uint16_t)((pr + diff) & 0xffff);
      }
    }
    line_since_rst++;
  }
  /* Require an EOI rather than silently accepting a cut-off entropy stream. */
  b.left = 0;
  if (b.pos + 2 > n)return CATS_NATIVE_LJPEG_TRUNCATED;
  if (s[b.pos] != 255 || s[b.pos + 1] != 0xd9)return CATS_NATIVE_LJPEG_INVALID;
  if (pt) {
    size_t i;
    for (i = 0; i < needed; i++)out[i] = (uint16_t)((uint32_t)out[i] << pt);
  }
  if (info) * info = ctx.info;
  return 0;
}

typedef struct cats_native_lj_writer {
  uint8_t *dst;
  size_t cap, pos;
  unsigned bit_acc, bits;
} cats_native_lj_writer;
static int cats_native_lj_emit(cats_native_lj_writer*w, unsigned b)
{
  if (w->pos >= w->cap)return CATS_NATIVE_LJPEG_NOSPACE;
  if (w->dst)w->dst[w->pos] = (uint8_t)b;
  w->pos++;
  return 0;
}
static int cats_native_lj_data_byte(cats_native_lj_writer*w, unsigned b)
{
  int rc = cats_native_lj_emit(w, b);
  if (rc)return rc;
  if (b == 255)return cats_native_lj_emit(w, 0);
  return 0;
}
static int cats_native_lj_write_bits(cats_native_lj_writer*w, unsigned n, unsigned v)
{
  unsigned i;
  int rc;
  for (i = n; i > 0; i--) {
    w->bit_acc = (w->bit_acc << 1)|((v>>(i - 1)) & 1u);
    w->bits++;
    if (w->bits == 8) {
      rc = cats_native_lj_data_byte(w, w->bit_acc);
      if (rc)return rc;
      w->bits = 0;
      w->bit_acc = 0;
    }
  }
  return 0;
}
static int cats_native_lj_byte_align(cats_native_lj_writer*w)
{
  if (w->bits)return cats_native_lj_write_bits(w, 8 - w->bits, (1u << (8 - w->bits)) - 1u);
  return 0;
}
static int cats_native_lj_seg(cats_native_lj_writer*w, unsigned marker, const uint8_t*s, size_t n)
{
  size_t i;
  int rc;
  if (n > 65533)return CATS_NATIVE_LJPEG_OVERFLOW;
  if ((rc = cats_native_lj_emit(w, 255)))return rc;
  if ((rc = cats_native_lj_emit(w, marker)))return rc;
  if ((rc = cats_native_lj_emit(w, (n + 2) >> 8)))return rc;
  if ((rc = cats_native_lj_emit(w, (n + 2) & 255)))return rc;
  for (i = 0; i < n; i++)if ((rc = cats_native_lj_emit(w, s[i])))return rc;
  return 0;
}
static inline int cats_native_ljpeg_encode(const uint16_t*pcm, unsigned width, unsigned height, unsigned nc, unsigned precision, unsigned predictor,
    unsigned pt, unsigned restart_interval, uint8_t*dst, size_t cap, size_t*written)
{
  cats_native_lj_writer wr;
  uint8_t frame[6 + 12], dht[34], scan[1 + 8 + 3];
  unsigned y, x, c, row_rst = 0, rst = 0, limit, init;
  size_t i, size;
  int rc;
  if (!pcm || !dst || !written || !width || !height || width > 65535 || height > 65535 || nc < 1 || nc > 4 ||
      precision < 2 || precision > 16 || predictor < 1||predictor>7 || pt >= precision ||
      (restart_interval && (restart_interval % width || restart_interval > 65535)))return CATS_NATIVE_LJPEG_INVALID;
  if (width > SIZE_MAX / height || (size_t)width * height > SIZE_MAX / nc)return CATS_NATIVE_LJPEG_OVERFLOW;
  size = (size_t)width * height * nc;
  limit = precision == 16 ? 65535u : (1u << precision) -1u;
  for (i = 0; i < size; i++)if (pcm[i] > limit || (pcm[i] & ((1u << pt) -1)))return CATS_NATIVE_LJPEG_INVALID;
  wr.dst = dst;
  wr.cap = cap;
  wr.pos = wr.bit_acc = wr.bits = 0;
  if ((rc = cats_native_lj_emit(&wr, 255)))return rc;
  if ((rc = cats_native_lj_emit(&wr, 0xd8)))return rc;
  frame[0] = (uint8_t)precision;
  frame[1] = (uint8_t)(height >> 8);
  frame[2] = (uint8_t)height;
  frame[3] = (uint8_t)(width >> 8);
  frame[4] = (uint8_t)width;
  frame[5] = (uint8_t)nc;
  for (c = 0; c < nc; c++) {
    frame[6 + c * 3] = (uint8_t)(c + 1);
    frame[7 + c * 3] = 0x11;
    frame[8 + c * 3] = 0;
  }
  if ((rc = cats_native_lj_seg(&wr, 0xc3, frame, 6 + nc * 3)))return rc;
  memset(dht, 0, sizeof(dht));
  dht[0] = 0;
  dht[5] = 17;
  for (i = 0; i <= 16; i++)dht[17 + i] = (uint8_t)i;
  if ((rc = cats_native_lj_seg(&wr, 0xc4, dht, sizeof(dht))))return rc;
  if (restart_interval) {
    uint8_t dri[2] = {(uint8_t)(restart_interval >> 8), (uint8_t)restart_interval};
    if ((rc = cats_native_lj_seg(&wr, 0xdd, dri, 2)))return rc;
  }
  scan[0] = (uint8_t)nc;
  for (c = 0; c < nc; c++) {
    scan[1 + c * 2] = (uint8_t)(c + 1);
    scan[2 + c * 2] = 0;
  }
  scan[1 + nc * 2] = (uint8_t)predictor;
  scan[2 + nc * 2] = 0;
  scan[3 + nc * 2] = (uint8_t)pt;
  if ((rc = cats_native_lj_seg(&wr, 0xda, scan, 4 + nc * 2)))return rc;
  init = 1u << (precision - pt - 1);
  for (y = 0; y < height; y++) {
    if (restart_interval && row_rst * width == restart_interval) {
      if ((rc = cats_native_lj_byte_align(&wr)))return rc;
      if ((rc = cats_native_lj_emit(&wr, 255)))return rc;
      if ((rc = cats_native_lj_emit(&wr, 0xd0+rst)))return rc;
      rst = (rst + 1) & 7;
      row_rst = 0;
    }
    for (x = 0; x < width; x++)for (c = 0; c < nc; c++) {
        size_t k = ((size_t)y * width + x) * nc + c;
        unsigned v = pcm[k] >> pt, category;
        int left = 0, above = 0, diag = 0, diff, pred;
        if (x)left = pcm[k - nc] >> pt;
        if (y)above = pcm[k - (size_t)width * nc] >> pt;
        if (x && y)diag = pcm[k - ((size_t)width + 1) * nc] >> pt;
        if (row_rst == 0)pred = x ? left : (int)init;
        else if (x == 0)pred = above;
        else pred = cats_native_lj_predict(predictor, left, above, diag);
        diff = (int)v - pred;
        /* JPEG 16-bit lossless differences are modulo 2^16; category 16 encodes +32768. */
        diff = (int)((unsigned)diff & 65535u);
        if (diff >= 32768)diff -= 65536;
        if (diff == -32768)diff = 32768;
        {
          unsigned mag = (unsigned)(diff < 0 ? -diff : diff);
          category = 0;
          while (mag) {
            mag >>= 1;
            category++;
          }
        }
        if ((rc = cats_native_lj_write_bits(&wr, 5, category)))return rc;
        if (category && category < 16) {
          unsigned bits = diff > 0 ? (unsigned)diff : (unsigned)(diff + ((1 << category) -1));
          if ((rc = cats_native_lj_write_bits(&wr, category, bits)))return rc;
        }
      }
    row_rst++;
  }
  if ((rc = cats_native_lj_byte_align(&wr)))return rc;
  if ((rc = cats_native_lj_emit(&wr, 255)))return rc;
  if ((rc = cats_native_lj_emit(&wr, 0xd9)))return rc;
  *written = wr.pos;
  return 0;
}

/* v1741: count the exact stuffed SOF3 bytes for each candidate, then emit
 * only the winner. The Huffman tree includes a pseudo-symbol to reserve the
 * forbidden all-ones code. JPEG's length redistribution caps codes at 16. */
typedef struct cats_lj_table_v1741 {
  uint8_t len[17], counts[16], symbols[17];
  uint16_t code[17];
  unsigned n;
} cats_lj_table_v1741;
static int cats_lj_make_table_v1741(const uint64_t freq[17], cats_lj_table_v1741*t, int fixed)
{
  uint64_t weight[35] = {0};
  int parent[35], bits[18] = {0};
  unsigned order[17], n = 0, end = 18, i, j, k, code = 0;
  memset(t, 0, sizeof(*t));
  if (fixed) {
    t->n = 17;
    t->counts[4] = 17;
    for (i = 0; i < 17; i++) {
      t->len[i] = 5;
      t->symbols[i] = (uint8_t)i;
      t->code[i] = (uint16_t)i;
    }
    return 0;
  }
  for (i = 0; i < 35; i++)parent[i] = -1;
  for (i = 0; i < 17; i++)if (freq[i]) {
      weight[i] = freq[i];
      order[n++] = i;
    }
  if (!n)return CATS_NATIVE_LJPEG_INVALID;
  weight[17] = 1;
  for (;;) {
    int a = -1, b = -1;
    for (i = 0; i < end; i++)if (weight[i] && parent[i] < 0) {
        if (a < 0 || weight[i] < weight[a] || (weight[i] == weight[a] && i > (unsigned)a)) {
          b = a;
          a = (int)i;
        } else if (b < 0 || weight[i] < weight[b] || (weight[i] == weight[b] && i > (unsigned)b))b = (int)i;
      }
    if (b < 0)break;
    if (end >= 35)return CATS_NATIVE_LJPEG_OVERFLOW;
    parent[a] = parent[b] = (int)end;
    weight[end++] = weight[a] + weight[b];
  }
  for (i = 0; i < 18; i++)if (weight[i]) {
      unsigned depth = 0;
      int p = (int)i;
      while (parent[p] >= 0) {
        depth++;
        p = parent[p];
      }
      if (!depth || depth > 17)return CATS_NATIVE_LJPEG_INVALID;
      bits[depth]++;
    }
  for (i = 17; i > 16; i--)while (bits[i]) {
      j = i - 2;
      while (j && !bits[j])j--;
      if (!j || bits[i] < 2)return CATS_NATIVE_LJPEG_INVALID;
      bits[i] -= 2;
      bits[i - 1]++;
      bits[j]--;
      bits[j + 1] += 2;
    }
  /* Drop the pseudo-symbol from the longest length, then assign the shortest
   * lengths to the most frequent actual categories, ties by category. */
  for (i = 16; i && !bits[i]; i--) {} if (!i)return CATS_NATIVE_LJPEG_INVALID;
  bits[i]--;
  for (i = 1; i < n; i++) {
    unsigned sym = order[i];
    j = i;
    while (j && (freq[order[j - 1]] < freq[sym] || (freq[order[j - 1]] == freq[sym] && order[j - 1] > sym))) {
      order[j] = order[j - 1];
      j--;
    }
    order[j] = sym;
  }
  k = 0;
  for (i = 1; i <= 16; i++) {
    t->counts[i - 1] = (uint8_t)bits[i];
    for (j = 0; j < (unsigned)bits[i]; j++) {
      unsigned sym;
      if (k >= n || code >= (1u << i) -1u)return CATS_NATIVE_LJPEG_INVALID;
      sym = order[k];
      t->symbols[k++] = (uint8_t)sym;
      t->len[sym] = (uint8_t)i;
      t->code[sym] = (uint16_t)code++;
    }
    code <<= 1;
  }
  t->n = k;
  return k == n ? 0 : CATS_NATIVE_LJPEG_INVALID;
}
static int cats_lj_residual_v1741(const uint16_t*p, const cats_jpeg_lossless_config_v1741*c, unsigned x, unsigned y, unsigned ch, unsigned pred, unsigned row, unsigned*cat)
{
  size_t stride = (size_t)c->width * c->components, k = (size_t)y * stride + (size_t)x * c->components + ch;
  int a = x ? p[k - c->components] >> c->point_transform : 0, b = y ? p[k - stride] >> c->point_transform : 0, d = x && y ? p[k - stride - c->components] >> c->point_transform : 0;
  int pr = row == 0 ? (x ? a : 1 << (c->precision - c->point_transform - 1)) : x ? cats_native_lj_predict(pred, a, b, d) : b;
  int diff = (int)(((unsigned)((int)(p[k] >> c->point_transform) - pr)) & 65535u);
  unsigned mag;
  if (diff > 32768)diff -= 65536;
  mag = (unsigned)(diff < 0 ? -diff : diff);
  *cat = 0;
  while (mag) {
    mag >>= 1;
    (*cat)++;
  }
  return diff;
}
static int cats_lj_candidate_v1741(const uint16_t*p, const cats_jpeg_lossless_config_v1741*c, unsigned pred, unsigned mode, const cats_lj_table_v1741*t, uint8_t*dst, size_t cap, size_t*size)
{
  cats_native_lj_writer w;
  uint8_t frame[18], dht[4 * 34], scan[12];
  unsigned x, y, ch, i, row = 0, rst = 0, nt = mode == 2 ? c->components : 1;
  size_t n = 0;
  int rc;
  w.dst = dst;
  w.cap = cap;
  w.pos = w.bit_acc = w.bits = 0;
  if ((rc = cats_native_lj_emit(&w, 255)) || (rc = cats_native_lj_emit(&w, 0xd8)))return rc;
  frame[0] = (uint8_t)c->precision;
  frame[1] = (uint8_t)(c->height >> 8);
  frame[2] = (uint8_t)c->height;
  frame[3] = (uint8_t)(c->width >> 8);
  frame[4] = (uint8_t)c->width;
  frame[5] = (uint8_t)c->components;
  for (i = 0; i < c->components; i++) {
    frame[6 + 3 * i] = (uint8_t)(i + 1);
    frame[7 + 3 * i] = 0x11;
    frame[8 + 3 * i] = 0;
  }
  if ((rc = cats_native_lj_seg(&w, 0xc3, frame, 6 + 3 * c->components)))return rc;
  for (i = 0; i < nt; i++) {
    dht[n++] = (uint8_t)i;
    memcpy(dht + n, t[i].counts, 16);
    n += 16;
    memcpy(dht + n, t[i].symbols, t[i].n);
    n += t[i].n;
  }
  if ((rc = cats_native_lj_seg(&w, 0xc4, dht, n)))return rc;
  if (c->restart_interval) {
    uint8_t dri[2] = {(uint8_t)(c->restart_interval >> 8), (uint8_t)c->restart_interval};
    if ((rc = cats_native_lj_seg(&w, 0xdd, dri, 2)))return rc;
  }
  scan[0] = (uint8_t)c->components;
  for (i = 0; i < c->components; i++) {
    scan[1 + 2 * i] = (uint8_t)(i + 1);
    scan[2 + 2 * i] = (uint8_t)(mode == 2 ? i << 4 : 0);
  }
  scan[1 + 2 * c->components] = (uint8_t)pred;
  scan[2 + 2 * c->components] = 0;
  scan[3 + 2 * c->components] = (uint8_t)c->point_transform;
  if ((rc = cats_native_lj_seg(&w, 0xda, scan, 4 + 2 * c->components)))return rc;
  for (y = 0; y < c->height; y++) {
    if (c->restart_interval && row * c->width == c->restart_interval) {
      if ((rc = cats_native_lj_byte_align(&w)) || (rc = cats_native_lj_emit(&w, 255)) || (rc = cats_native_lj_emit(&w, 0xd0+rst)))return rc;
      rst = (rst + 1) & 7;
      row = 0;
    }
    for (x = 0; x < c->width; x++)for (ch = 0; ch < c->components; ch++) {
        unsigned cat;
        int diff = cats_lj_residual_v1741(p, c, x, y, ch, pred, row, &cat);
        const cats_lj_table_v1741*h = t + (mode == 2 ? ch : 0);
        if (!h->len[cat])return CATS_NATIVE_LJPEG_INVALID;
        if ((rc = cats_native_lj_write_bits(&w, h->len[cat], h->code[cat])))return rc;
        if (cat && cat < 16) {
          unsigned raw = diff > 0 ? (unsigned)diff : (unsigned)(diff + ((1 << cat) -1));
          if ((rc = cats_native_lj_write_bits(&w, cat, raw)))return rc;
        }
      }
    row++;
  }
  if ((rc = cats_native_lj_byte_align(&w)) || (rc = cats_native_lj_emit(&w, 255)) || (rc = cats_native_lj_emit(&w, 0xd9)))return rc;
  *size = w.pos;
  return 0;
}
static inline int cats_jpeg_lossless_encode_adaptive_v1741(const uint16_t*p, size_t samples, const cats_jpeg_lossless_config_v1741*c, uint8_t**out, size_t*bytes, cats_jpeg_lossless_stats_v1741*stats)
{
  cats_lj_table_v1741 t[4], best[4];
  cats_jpeg_lossless_stats_v1741 st;
  size_t need, i, n, bestn = 0;
  unsigned lo, hi, pred, mode, maxmode, y, x, ch, row;
  int rc;
  uint8_t*dst;
  if (!p || !c || !out || !bytes || !c->width || !c->height || c->width > 65535 || c->height > 65535 || !c->components || c->components > 4 || c->precision < 2 || c->precision > 16 || c->point_transform >= c->precision || c->predictor > 7 || c->table_policy > 2 || c->restart_interval > 65535 || (c->restart_interval % c->width))return CATS_NATIVE_LJPEG_INVALID;
  if (c->width > SIZE_MAX / c->height || (size_t)c->width * c->height > SIZE_MAX / c->components)return CATS_NATIVE_LJPEG_OVERFLOW;
  need = (size_t)c->width * c->height * c->components;
  if (need != samples || need > SIZE_MAX / 2)return CATS_NATIVE_LJPEG_INVALID;
  for (i = 0; i < need; i++)if (p[i] >= (1u << c->precision) || (p[i] & ((1u << c->point_transform) -1)))return CATS_NATIVE_LJPEG_INVALID;
  memset(&st, 0, sizeof(st));
  lo = c->predictor ? c->predictor : 1;
  hi = c->predictor ? c->predictor : 7;
  maxmode = c->table_policy;
  if (c->components == 1 && maxmode == 2)maxmode = 1;
  for (pred = lo; pred <= hi; pred++) {
    uint64_t freq[4][17] = {{0}}, sum[17] = {0};
    row = 0;
    if (maxmode)for (y = 0; y < c->height; y++) {
        if (c->restart_interval && row * c->width == c->restart_interval)row = 0;
        for (x = 0; x < c->width; x++)for (ch = 0; ch < c->components; ch++) {
            unsigned cat;
            (void)cats_lj_residual_v1741(p, c, x, y, ch, pred, row, &cat);
            freq[ch][cat]++;
            sum[cat]++;
          }
        row++;
      }
    for (mode = 0; mode <= maxmode; mode++) {
      unsigned nt = mode == 2 ? c->components : 1;
      memset(t, 0, sizeof(t));
      for (ch = 0; ch < nt; ch++) {
        rc = cats_lj_make_table_v1741(mode == 2 ? freq[ch] : sum, &t[ch], mode == 0);
        if (rc)return rc;
      }
      rc = cats_lj_candidate_v1741(p, c, pred, mode, t, NULL, SIZE_MAX, &n);
      if (rc)return rc;
      st.trials++;
      if (pred == lo && mode == 0)st.baseline_bytes = n;
      if (!bestn || n < bestn) {
        bestn = n;
        memcpy(best, t, sizeof(best));
        st.predictor = pred;
        st.table_mode = mode;
        st.tables = nt;
      }
    }
  }
  if (c->max_bytes && bestn > c->max_bytes)return CATS_NATIVE_LJPEG_NOSPACE;
  dst = (uint8_t*)malloc(bestn);
  if (!dst)return CATS_NATIVE_LJPEG_NOSPACE;
  rc = cats_lj_candidate_v1741(p, c, st.predictor, st.table_mode, best, dst, bestn, &n);
  if (rc || n != bestn) {
    free(dst);
    return rc ? rc : CATS_NATIVE_LJPEG_INVALID;
  }
  st.selected_bytes = n;
  *out = dst;
  *bytes = n;
  if (stats) * stats = st;
  return 0;
}

#endif
#endif


/* ---- end cats_native_ljpeg.h ---- */

typedef cats_native_ljpeg_info cats_jpeg_lossless_info;
static inline int cats_jpeg_lossless_encode(const uint16_t *samples,
    unsigned width, unsigned height, unsigned channels, unsigned precision,
    unsigned predictor, unsigned point_transform, unsigned restart_interval,
    uint8_t *dst, size_t capacity, size_t *written)
{
  return cats_native_ljpeg_encode(samples, width, height, channels, precision, predictor,
                                  point_transform, restart_interval, dst, capacity, written);
}
static inline int cats_jpeg_lossless_decode(const uint8_t *src, size_t bytes,
    uint16_t *dst, size_t capacity_samples, cats_jpeg_lossless_info *info)
{
  return cats_native_ljpeg_decode(src, bytes, dst, capacity_samples, info);
}

#endif /* CATS_JPEG_H */

#ifdef CATS_JPEG_IMPLEMENTATION
#ifndef CATS_JPEG_IMPLEMENTED
#define CATS_JPEG_IMPLEMENTED
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

/* Header-only helpers have a private prefix to avoid colliding with apps. */
static const unsigned char cats_jpg_zig[64] = {
  0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35,
  42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58,
  59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63
};
static const unsigned char cats_jpg_qy[64] = {
  16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55,
  14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
  18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92,
  49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99
};
static const unsigned char cats_jpg_qc[64] = {
  17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99,
  24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
  99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99
};

static int cats_jpg_u16(const unsigned char *p)
{
  return (p[0] << 8) | p[1];
}
static int cats_jpg_clamp(int x)
{
  return x < 0 ? 0 : x > 255 ? 255 : x;
}
static const double cats_jpg_basis[8][8] = {
  { 0.70710678118654746, 0.98078528040323043, 0.92387953251128674, 0.83146961230254524, 0.70710678118654757, 0.55557023301960229, 0.38268343236508984, 0.19509032201612833 },
  { 0.70710678118654746, 0.83146961230254524, 0.38268343236508984, -0.19509032201612819, -0.70710678118654746, -0.98078528040323043, -0.92387953251128685, -0.55557023301960218 },
  { 0.70710678118654746, 0.55557023301960229, -0.38268343236508973, -0.98078528040323043, -0.70710678118654768, 0.1950903220161283, 0.92387953251128652, 0.83146961230254546 },
  { 0.70710678118654746, 0.19509032201612833, -0.92387953251128674, -0.55557023301960218, 0.70710678118654735, 0.83146961230254546, -0.38268343236508989, -0.98078528040323065 },
  { 0.70710678118654746, -0.19509032201612819, -0.92387953251128685, 0.55557023301960184, 0.70710678118654768, -0.83146961230254512, -0.38268343236509056, 0.98078528040323043 },
  { 0.70710678118654746, -0.55557023301960196, -0.38268343236509034, 0.98078528040323043, -0.70710678118654668, -0.19509032201612803, 0.92387953251128674, -0.83146961230254501 },
  { 0.70710678118654746, -0.83146961230254535, 0.38268343236509, 0.19509032201612878, -0.70710678118654713, 0.98078528040323065, -0.92387953251128641, 0.55557023301960151 },
  { 0.70710678118654746, -0.98078528040323043, 0.92387953251128652, -0.83146961230254512, 0.70710678118654657, -0.55557023301960151, 0.38268343236508956, -0.19509032201612858 }
};
static int cats_jpg_floor_int(double v)
{
  int n = (int)v;
  return (v < (double)n) ? n - 1 : n;
}
static int cats_jpg_round_int(double v)
{
  return v < 0 ? -cats_jpg_floor_int(-v + 0.5) : cats_jpg_floor_int(v + 0.5);
}
static void cats_jpg_idct(const int qcoef[64], const unsigned short q[64],
                          const double b[8][8], unsigned char out[64])
{
  double t[8][8];
  int y, x, u, v;
  for (y = 0; y < 8; y++) for (u = 0; u < 8; u++) {
      double a = 0;
      for (v = 0; v < 8; v++) a += b[y][v] * ((double)qcoef[v * 8 + u] * q[v * 8 + u]);
      t[y][u] = a;
    }
  for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) {
      double a = 0;
      for (u = 0; u < 8; u++) a += b[x][u] * t[y][u];
      out[y * 8 + x] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(a * 0.25 + 128.5));
    }
}
static void cats_jpg_fdct(const unsigned char input[64], const unsigned char q[64],
                          const double b[8][8], int output[64])
{
  double t[8][8];
  int y, x, u, v;
  for (v = 0; v < 8; v++) for (x = 0; x < 8; x++) {
      double a = 0;
      for (y = 0; y < 8; y++) a += b[y][v] * ((int)input[y * 8 + x] - 128);
      t[v][x] = a;
    }
  for (v = 0; v < 8; v++) for (u = 0; u < 8; u++) {
      double a = 0;
      for (x = 0; x < 8; x++) a += b[x][u] * t[v][x];
      a = a / (4.0 * q[v * 8 + u]);
      output[v * 8 + u] = (int)(cats_jpg_round_int(a));
    }
}

typedef struct cats_jpg_huff {
  unsigned char counts[16], vals[256];
  unsigned short codes[256];
  unsigned char sizes[256];
  int mincode[17], maxcode[17], valptr[17], n;
} cats_jpg_huff;
static int cats_jpg_huff_init(cats_jpg_huff *h)
{
  int i, j, k = 0, code = 0, n = 0;
  for (i = 0; i < 16; i++) n += h->counts[i];
  if (n < 1 || n > 256) return 0;
  h->n = n;
  for (i = 1; i <= 16; i++) {
    if (h->counts[i - 1]) {
      h->mincode[i] = code;
      h->valptr[i] = k;
    } else {
      h->mincode[i] = -1;
      h->valptr[i] = -1;
    }
    for (j = 0; j < h->counts[i - 1]; j++) {
      if (code >= (1 << i)) return 0;
      h->codes[h->vals[k]] = (unsigned short)code;
      h->sizes[h->vals[k]] = (unsigned char)i;
      ++code;
      ++k;
    }
    h->maxcode[i] = code - 1;
    code <<= 1;
  }
  return k == n;
}
typedef struct cats_jpg_bits {
  const unsigned char *p,*end;
  uint64_t data;
  int nbits, error;
} cats_jpg_bits;
static int cats_jpg_bit(cats_jpg_bits *bs)
{
  int x;
  if (bs->error) return -1;
  if (!bs->nbits) {
    unsigned c;
    if (bs->p >= bs->end) {
      bs->error = 1;
      return -1;
    }
    c = *bs->p++;
    if (c == 255) {
      if (bs->p >= bs->end || *bs->p++ != 0) {
        bs->error = 1;
        return -1;
      }
    }
    bs->data = c;
    bs->nbits = 8;
  }
  x = (int)((bs->data >> (--bs->nbits)) & 1u);
  return x;
}
static int cats_jpg_get(cats_jpg_bits *bs, int n)
{
  int x = 0, i, bit;
  if (n < 0 || n > 16) {
    bs->error = 1;
    return -1;
  }
  for (i = 0; i < n; i++) {
    bit = cats_jpg_bit(bs);
    if (bit < 0)return -1;
    x = (x << 1) | bit;
  }
  return x;
}
static int cats_jpg_symbol(cats_jpg_bits *bs, const cats_jpg_huff *h)
{
  int i, code = 0, bit, idx;
  for (i = 1; i <= 16; i++) {
    bit = cats_jpg_bit(bs);
    if (bit < 0)return -1;
    code = (code << 1) | bit;
    if (h->mincode[i] >= 0 && code <= h->maxcode[i]) {
      idx = h->valptr[i] + code - h->mincode[i];
      if (idx < 0 || idx >= h->n) {
        bs->error = 1;
        return -1;
      }
      return h->vals[idx];
    }
  }
  bs->error = 1;
  return -1;
}
static int cats_jpg_receive(cats_jpg_bits *bs, int n, int *out)
{
  int v;
  if (n == 0) {
    *out = 0;
    return 1;
  }
  v = cats_jpg_get(bs, n);
  if (v < 0)return 0;
  *out = (v < (1 << (n - 1))) ? v + 1 - (1 << n) : v;
  return 1;
}

typedef struct cats_jpg_comp {
  int id, h, v, tq, dc, ac, pred;
  unsigned char blocks[16][64];
} cats_jpg_comp;
typedef struct cats_jpg_decoder {
  unsigned w, h, nc, mh, mv, ri;
  int scan_n;
  int scan_idx[3];
  unsigned short quant[4][64];
  unsigned char qpresent[4], hpresent[2][4];
  cats_jpg_huff huff[2][4];
  cats_jpg_comp comp[3];
} cats_jpg_decoder;
static int cats_jpg_block(cats_jpg_bits *bs, cats_jpg_decoder *d, cats_jpg_comp *c,
                          unsigned char out[64])
{
  int coef[64] = {0};
  int s, delta, k = 1, run, sz, v;
  const cats_jpg_huff *dc = &d->huff[0][c->dc],*ac = &d->huff[1][c->ac];
  s = cats_jpg_symbol(bs, dc);
  if (s < 0 || s > 11 || !cats_jpg_receive(bs, s, &delta))return 0;
  if ((delta > 0 && c->pred > INT_MAX - delta) ||
      (delta < 0 && c->pred < INT_MIN - delta)) return 0;
  c->pred += delta;
  coef[0] = c->pred;
  while (k < 64) {
    s = cats_jpg_symbol(bs, ac);
    if (s < 0)return 0;
    if (s == 0)break;
    run = s >> 4;
    sz = s & 15;
    if (sz == 0) {
      if (run != 15)return 0;
      k += 16;
      if (k > 64)return 0;
      continue;
    }
    k += run;
    if (k >= 64 || sz > 10 || !cats_jpg_receive(bs, sz, &v))return 0;
    coef[cats_jpg_zig[k++]] = v;
  }
  cats_jpg_idct(coef, d->quant[c->tq], cats_jpg_basis, out);
  return !bs->error;
}
static int cats_jpg_restart(cats_jpg_bits *bs, int expected)
{
  int marker;
  bs->nbits = 0;
  if (bs->end - bs->p < 2 || *bs->p++ != 255)return 0;
  do {
    if (bs->p >= bs->end)return 0;
    marker = *bs->p++;
  } while (marker == 255);
  return marker == (0xd0+expected);
}
static int cats_jpg_parse_dqt(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  size_t k = 0;
  int t, i, j;
  while (k < n) {
    t = p[k++];
    if ((t >> 4) != 0 || (t & 15) > 3 || n - k < 64)return 0;
    t &= 15;
    for (i = 0; i < 64; i++) {
      j = p[k++];
      if (!j)return 0;
      d->quant[t][cats_jpg_zig[i]] = (unsigned short)j;
    }
    d->qpresent[t] = 1;
  }
  return k == n;
}
static int cats_jpg_parse_dht(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  size_t k = 0;
  int t, c, i, sum;
  while (k < n) {
    t = p[k++];
    if ((t >> 4) > 1 || (t & 15) > 3 || n - k < 16)return 0;
    c = t >> 4;
    t &= 15;
    memset(&d->huff[c][t], 0, sizeof(d->huff[c][t]));
    sum = 0;
    for (i = 0; i < 16; i++)sum += d->huff[c][t].counts[i] = p[k++];
    if (sum < 1 || sum > 256 || n - k < (size_t)sum)return 0;
    memcpy(d->huff[c][t].vals, p + k, (size_t)sum);
    k += (size_t)sum;
    if (!cats_jpg_huff_init(&d->huff[c][t]))return 0;
    d->hpresent[c][t] = 1;
  }
  return k == n;
}
static int cats_jpg_parse_sof(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  int i, mh = 0, mv = 0;
  if (n < 6 || p[0] != 8)return 0;
  d->h = (unsigned)cats_jpg_u16(p + 1);
  d->w = (unsigned)cats_jpg_u16(p + 3);
  d->nc = p[5];
  if (!d->w || !d->h || (d->nc != 1 && d->nc != 3) || n != 6 + 3 * d->nc)return 0;
  for (i = 0; i < (int)d->nc; i++) {
    cats_jpg_comp *c = &d->comp[i];
    c->id = p[6 + 3 * i];
    c->h = p[7 + 3 * i] >> 4;
    c->v = p[7 + 3 * i] & 15;
    c->tq = p[8 + 3 * i];
    if (!c->h || !c->v || c->h > 4 || c->v > 4 || c->h * c->v > 16 || c->tq > 3)return 0;
    if (c->h > mh)mh = c->h;
    if (c->v > mv)mv = c->v;
    if (i && c->id == d->comp[0].id)return 0;
    if (i == 2 && c->id == d->comp[1].id)return 0;
  }
  d->mh = (unsigned)mh;
  d->mv = (unsigned)mv;
  if (d->nc == 3)for (i = 0; i < 3; i++) {
      if (mh % d->comp[i].h || mv % d->comp[i].v)return 0;
    }
  return 1;
}
static int cats_jpg_parse_sos(cats_jpg_decoder *d, const unsigned char *p, size_t n)
{
  int i, j, id, sel, found;
  if (n < 1 || p[0] != d->nc || n != 1 + 2 * d->nc + 3)return 0;
  d->scan_n = (int)d->nc;
  for (i = 0; i < (int)d->nc; i++) {
    id = p[1 + 2 * i];
    sel = p[2 + 2 * i];
    found = -1;
    for (j = 0; j < (int)d->nc; j++)if (d->comp[j].id == id)found = j;
    if (found < 0 || (sel >> 4) > 3 || (sel & 15) > 3)return 0;
    for (j = 0; j < i; j++)if (d->scan_idx[j] == found)return 0;
    d->scan_idx[i] = found;
    d->comp[found].dc = sel >> 4;
    d->comp[found].ac = sel & 15;
    if (!d->qpresent[d->comp[found].tq] ||
        !d->hpresent[0][sel >> 4] || !d->hpresent[1][sel & 15])return 0;
  }
  /* Baseline sequential Huffman, full spectral scan. */
  return p[n - 3] == 0 && p[n - 2] == 63 && p[n - 1] == 0;
}
static unsigned char cats_jpg_sample(const cats_jpg_comp *c, unsigned x, unsigned y,
                                     unsigned mh, unsigned mv)
{
  unsigned sx = x * (unsigned)c->h / mh, sy = y * (unsigned)c->v / mv;
  return c->blocks[(sy >> 3) * (unsigned)c->h + (sx >> 3)][(sy & 7u) * 8 + (sx & 7u)];
}

/* Progressive JPEG decoder: multiple DC/AC spectral scans with refinement.
 * Kept in the existing cats_jpeg.h to avoid a second JPEG codec or SDK.
 * Coefficients are held until all entropy scans complete, then a single IDCT
 * pass is performed. The 384 MiB coefficient cap bounds untrusted input.
 */
typedef struct cats_jpg_prog_comp {
  int *coeff;
  unsigned bw, bh, stride, rows;
  unsigned char stage[64]; /* 255 before first scan, otherwise current Al */
} cats_jpg_prog_comp;

static int cats_jpg_prog_entropy_block(cats_jpg_bits *bs, cats_jpg_decoder *d,
                                       cats_jpg_comp *c, int *co, unsigned ss, unsigned se, unsigned ah,
                                       unsigned al, unsigned *eobrun)
{
  unsigned k;
  int s, r, v, delta;
  int bit;
  const int p1 = (int)(1u << al);
  if (ss == 0) {
    if (ah == 0) {
      s = cats_jpg_symbol(bs, &d->huff[0][c->dc]);
      if (s < 0 || s > 11 || !cats_jpg_receive(bs, s, &delta))return 0;
      if ((delta > 0 && c->pred > INT_MAX - delta) || (delta < 0 && c->pred < INT_MIN - delta))return 0;
      c->pred += delta;
      if (c->pred > INT_MAX / p1 || c->pred < INT_MIN / p1)return 0;
      co[0] = c->pred * p1;
    } else {
      bit = cats_jpg_bit(bs);
      if (bit < 0)return 0;
      if (bit)co[0] |= p1;
    }
    return !bs->error;
  }
  if (ah == 0) {
    if (*eobrun) {
      --*eobrun;
      return 1;
    }
    for (k = ss; k <= se;) {
      s = cats_jpg_symbol(bs, &d->huff[1][c->ac]);
      if (s < 0)return 0;
      r = s >> 4;
      s &= 15;
      if (!s) {
        if (r == 15) {
          if (k + 16u > se + 1u)return 0;
          k += 16u;
          continue;
        }
        *eobrun = 1u << r;
        if (r) {
          v = cats_jpg_get(bs, r);
          if (v < 0)return 0;
          *eobrun += (unsigned)v;
        }
        --*eobrun;
        break;
      }
      if (s > 10 || k + (unsigned)r > se)return 0;
      k += (unsigned)r;
      if (!cats_jpg_receive(bs, s, &delta))return 0;
      co[cats_jpg_zig[k++]] = delta * p1;
    }
  } else {
    /* Refine existing nonzero coefficients and optionally introduce one.
     * EOBRUN covers whole blocks, but their nonzeros still have refinement
     * bits in the entropy stream. */
    k = ss;
    if (!*eobrun) {
      while (k <= se) {
        unsigned char z;
        int newcoef = 0;
        s = cats_jpg_symbol(bs, &d->huff[1][c->ac]);
        if (s < 0)return 0;
        r = s >> 4;
        s &= 15;
        if (s == 1) {
          bit = cats_jpg_bit(bs);
          if (bit < 0)return 0;
          newcoef = bit ? p1 : -p1;
        } else if (s != 0)return 0;
        if (s == 0 && r != 15) {
          *eobrun = 1u << r;
          if (r) {
            v = cats_jpg_get(bs, r);
            if (v < 0)return 0;
            *eobrun += (unsigned)v;
          }
          break;
        }
        /* r counts only zero-valued coefficients, not refinements. */
        while (k <= se) {
          z = cats_jpg_zig[k];
          if (co[z] != 0) {
            bit = cats_jpg_bit(bs);
            if (bit < 0)return 0;
            if (bit && !(co[z]&p1))co[z] += co[z] > 0 ? p1 : -p1;
          } else {
            if (r == 0)break;
            --r;
          }
          ++k;
        }
        if (s == 1) {
          if (k > se || co[cats_jpg_zig[k]] != 0)return 0;
          co[cats_jpg_zig[k++]] = newcoef;
        } else {
          /* A ZRL consumes sixteen zero slots, including the
           * final slot at k; a new huffman symbol follows it. */
          if (r || k > se)return 0;
          ++k;
        }
      }
    }
    if (*eobrun) {
      while (k <= se) {
        const unsigned z = cats_jpg_zig[k++];
        if (co[z] != 0) {
          bit = cats_jpg_bit(bs);
          if (bit < 0)return 0;
          if (bit && !(co[z]&p1))co[z] += co[z] > 0 ? p1 : -p1;
        }
      }
      --*eobrun;
    }
  }
  return !bs->error;
}

static int cats_jpg_prog_scan(cats_jpg_decoder *d, cats_jpg_prog_comp pc[3],
                              const unsigned char *s, size_t n, const unsigned char *end,
                              const unsigned char **next)
{
  int indices[3], ns, i, j, sel, found;
  unsigned ss, se, ah, al, mx, my, units, unit, rest = 0, eobrun = 0;
  cats_jpg_bits bs;
  if (n < 6)return 0;
  ns = s[0];
  if (ns < 1 || ns > (int)d->nc || n != (size_t)(4 + 2 * ns))return 0;
  for (i = 0; i < ns; i++) {
    found = -1;
    sel = s[2 + 2 * i];
    for (j = 0; j < (int)d->nc; j++)if (d->comp[j].id == s[1 + 2 * i])found = j;
    if (found < 0 || (sel >> 4) > 3 || (sel & 15) > 3)return 0;
    for (j = 0; j < i; j++)if (indices[j] == found)return 0;
    indices[i] = found;
    d->comp[found].dc = sel >> 4;
    d->comp[found].ac = sel & 15;
  }
  ss = s[n - 3];
  se = s[n - 2];
  ah = s[n - 1] >> 4;
  al = s[n - 1] & 15;
  if (ss > se || se > 63 || al > 13 || ah > 13 || (ah && ah != al + 1) ||
      (ss == 0 && se != 0) || (ss != 0 && ns != 1))return 0;
  for (i = 0; i < ns; i++) {
    cats_jpg_comp *c = &d->comp[indices[i]];
    if (!d->qpresent[c->tq])return 0;
    if (ss == 0 && ah == 0 && !d->hpresent[0][c->dc])return 0;
    if (ss != 0 && !d->hpresent[1][c->ac])return 0;
    for (j = (int)ss; j <= (int)se; j++) {
      if (ah == 0 ? pc[indices[i]].stage[j] != 255 : pc[indices[i]].stage[j] != ah)return 0;
    }
  }
  memset(&bs, 0, sizeof(bs));
  bs.p = *next;
  bs.end = end;
  for (i = 0; i < (int)d->nc; i++)d->comp[i].pred = 0;
  if (ns > 1) {
    mx = (d->w + d->mh * 8u-1u) / (d->mh * 8u);
    my = (d->h + d->mv * 8u-1u) / (d->mv * 8u);
  } else {
    mx = pc[indices[0]].bw;
    my = pc[indices[0]].bh;
  }
  if (mx == 0 || my == 0 || mx > UINT_MAX / my)return 0;
  units = mx * my;
  for (unit = 0; unit < units; unit++) {
    for (i = 0; i < ns; i++) {
      cats_jpg_comp *c = &d->comp[indices[i]];
      cats_jpg_prog_comp *q = &pc[indices[i]];
      unsigned ix, iy, xcount = ns == 1 ? 1u : (unsigned)c->h;
      unsigned ycount = ns == 1 ? 1u : (unsigned)c->v;
      for (iy = 0; iy < ycount; iy++)for (ix = 0; ix < xcount; ix++) {
          unsigned bx = ns == 1 ? unit % mx : unit % mx * (unsigned)c->h + ix;
          unsigned by = ns == 1 ? unit / mx : unit / mx * (unsigned)c->v + iy;
          int *co;
          if (bx >= q->stride || by >= q->rows)return 0;
          co = q->coeff + ((size_t)by * q->stride + bx) * 64u;
          if (!cats_jpg_prog_entropy_block(&bs, d, c, co, ss, se, ah, al, &eobrun))return 0;
        }
    }
    if (d->ri && (unit + 1u) % d->ri == 0u && unit + 1u != units) {
      if (eobrun || !cats_jpg_restart(&bs, (int)(rest++ & 7u)))return 0;
      for (i = 0; i < (int)d->nc; i++)d->comp[i].pred = 0;
    }
  }
  if (eobrun)return 0;
  if (bs.p >= end || *bs.p != 255)return 0;
  *next = bs.p;
  for (i = 0; i < ns; i++)for (j = (int)ss; j <= (int)se; j++)pc[indices[i]].stage[j] = (unsigned char)al;
  return 1;
}

static int cats_jpg_progressive_decode(const unsigned char *data, size_t size,
                                       cats_jpeg_image *output)
{
  cats_jpg_decoder *d = NULL;
  cats_jpg_prog_comp pc[3];
  const unsigned char *p = data + 2,*end = data + size;
  unsigned char *pixels = NULL;
  size_t output_size = 0, coeff_bytes = 0;
  int status = CATS_JPEG_INVALID, seen_sof = 0, seen_scan = 0, seen_eoi = 0;
  unsigned i, mx, my, mcu_x, mcu_y, mcu_w, mcu_h;
  int marker, seglen;
  memset(pc, 0, sizeof(pc));
  d = (cats_jpg_decoder*)calloc(1, sizeof(*d));
  if (!d)return CATS_JPEG_NOMEM;
  while (p < end) {
    const unsigned char *s;
    size_t n;
    if (*p++ != 255)goto end_progressive;
    do {
      if (p >= end)goto end_progressive;
      marker = *p++;
    } while (marker == 255);
    if (marker == 0xd9) {
      seen_eoi = 1;
      break;
    }
    if (marker == 0 || marker == 0xd8 || marker == 0x01 ||
        (marker >= 0xd0 && marker <= 0xd7) || end - p < 2)goto end_progressive;
    seglen = cats_jpg_u16(p);
    p += 2;
    if (seglen < 2 || (size_t)(end - p) < (size_t)seglen - 2u)goto end_progressive;
    s = p;
    n = (size_t)seglen - 2u;
    p += n;
    if (marker == 0xdb) {
      if (!cats_jpg_parse_dqt(d, s, n))goto end_progressive;
    } else if (marker == 0xc4) {
      if (!cats_jpg_parse_dht(d, s, n))goto end_progressive;
    } else if (marker == 0xc2) {
      if (seen_sof++ || !cats_jpg_parse_sof(d, s, n))goto end_progressive;
      if ((size_t)d->w * d->h * d->nc > 268435456u) {
        status = CATS_JPEG_UNSUPPORTED;
        goto end_progressive;
      }
      output_size = (size_t)d->w * d->h * d->nc;
      mx = (d->w + d->mh * 8u-1u) / (d->mh * 8u);
      my = (d->h + d->mv * 8u-1u) / (d->mv * 8u);
      for (i = 0; i < d->nc; i++) {
        cats_jpg_prog_comp *q = &pc[i];
        cats_jpg_comp *c = &d->comp[i];
        size_t blocks, bytes;
        q->stride = mx * (unsigned)c->h;
        q->rows = my * (unsigned)c->v;
        q->bw = (d->w * (unsigned)c->h + (d->mh * 8u-1u)) / (d->mh * 8u);
        q->bh = (d->h * (unsigned)c->v + (d->mv * 8u-1u)) / (d->mv * 8u);
        blocks = (size_t)q->stride * q->rows;
        if (blocks > SIZE_MAX / (64u * sizeof(int)))goto end_progressive;
        bytes = blocks * 64u * sizeof(int);
        if (bytes > 402653184u-coeff_bytes) {
          status = CATS_JPEG_UNSUPPORTED;
          goto end_progressive;
        }
        coeff_bytes += bytes;
        q->coeff = (int*)calloc(blocks * 64u, sizeof(int));
        if (!q->coeff) {
          status = CATS_JPEG_NOMEM;
          goto end_progressive;
        }
        memset(q->stage, 255, sizeof(q->stage));
      }
    } else if (marker == 0xdd) {
      if (n != 2)goto end_progressive;
      d->ri = (unsigned)cats_jpg_u16(s);
    } else if (marker == 0xda) {
      if (!seen_sof || !cats_jpg_prog_scan(d, pc, s, n, end, &p))goto end_progressive;
      ++seen_scan;
    } else if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4) {
      status = CATS_JPEG_UNSUPPORTED;
      goto end_progressive;
    }
  }
  if (!seen_sof || !seen_scan || !seen_eoi)goto end_progressive;
  for (i = 0; i < d->nc; i++) {
    unsigned k;
    for (k = 0; k < 64; k++)if (pc[i].stage[k] == 255)goto end_progressive;
  }
  pixels = (unsigned char*)malloc(output_size);
  if (!pixels) {
    status = CATS_JPEG_NOMEM;
    goto end_progressive;
  }
  mcu_w = d->mh * 8u;
  mcu_h = d->mv * 8u;
  mx = (d->w + mcu_w - 1u) / mcu_w;
  my = (d->h + mcu_h - 1u) / mcu_h;
  for (mcu_y = 0; mcu_y < my; mcu_y++)for (mcu_x = 0; mcu_x < mx; mcu_x++) {
      for (i = 0; i < d->nc; i++) {
        cats_jpg_comp *c = &d->comp[i];
        cats_jpg_prog_comp *q = &pc[i];
        unsigned j;
        for (j = 0; j < (unsigned)(c->h * c->v); j++) {
          unsigned bx = mcu_x * (unsigned)c->h + j % (unsigned)c->h;
          unsigned by = mcu_y * (unsigned)c->v + j / (unsigned)c->h;
          cats_jpg_idct(q->coeff + ((size_t)by * q->stride + bx) * 64u,
                        d->quant[c->tq], cats_jpg_basis, c->blocks[j]);
        }
      }
      for (unsigned y = 0; y < mcu_h && mcu_y * mcu_h + y < d->h; y++)
        for (unsigned x = 0; x < mcu_w && mcu_x * mcu_w + x < d->w; x++) {
          unsigned oy = mcu_y * mcu_h + y, ox = mcu_x * mcu_w + x;
          size_t off = ((size_t)oy * d->w + ox) * d->nc;
          if (d->nc == 1)pixels[off] = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
          else {
            int yy = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
            int cb = (int)cats_jpg_sample(&d->comp[1], x, y, d->mh, d->mv) -128;
            int cr = (int)cats_jpg_sample(&d->comp[2], x, y, d->mh, d->mv) -128;
            pixels[off] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(yy + 1.402 * cr + 0.5));
            pixels[off + 1] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(yy - 0.344136 * cb - 0.714136 * cr + 0.5));
            pixels[off + 2] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(yy + 1.772 * cb + 0.5));
          }
        }
    }
  output->pixels = pixels;
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  pixels = NULL;
  status = CATS_JPEG_OK;
end_progressive:
  for (i = 0; i < 3; i++)free(pc[i].coeff);
  free(pixels);
  free(d);
  return status;
}

static inline void cats_jpeg_free(void *p)
{
  free(p);
}
static inline int cats_jpeg_decode(const void *src, size_t size, cats_jpeg_image *output)
{
  const unsigned char *data = (const unsigned char*)src, *p,*end;
  cats_jpg_decoder *d = NULL;
  cats_jpg_bits bs;
  unsigned char *result = NULL;
  size_t result_size;
  int seen_sof = 0, have_scan = 0, status = CATS_JPEG_INVALID;
  int marker, i, j, seglen;
  unsigned mx, my, mcu_w, mcu_h, mcu_x, mcu_y, mcu_idx = 0, total_mcus;
  if (!output)return CATS_JPEG_INVALID;
  memset(output, 0, sizeof(*output));
  if (!data || size < 4 || data[0] != 255 || data[1] != 0xd8)return CATS_JPEG_INVALID;
  d = (cats_jpg_decoder*)calloc(1, sizeof(*d));
  if (!d)return CATS_JPEG_NOMEM;
  p = data + 2;
  end = data + size;
  while (p < end) {
    if (*p++ != 255)goto finish;
    do {
      if (p >= end)goto finish;
      marker = *p++;
    } while (marker == 255);
    if (marker == 0xd9)break;
    if (marker == 0xd8 || marker == 0 || marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7))goto finish;
    if (end - p < 2)goto finish;
    seglen = cats_jpg_u16(p);
    p += 2;
    if (seglen < 2 || (size_t)(end - p) < (size_t)seglen - 2)goto finish;
    {
      const unsigned char *s = p;
      size_t n = (size_t)seglen - 2;
      if (marker == 0xdb) {
        if (!cats_jpg_parse_dqt(d, s, n))goto finish;
      } else if (marker == 0xc4) {
        if (!cats_jpg_parse_dht(d, s, n))goto finish;
      } else if (marker == 0xc0) {
        if (seen_sof++ || !cats_jpg_parse_sof(d, s, n))goto finish;
      } else if (marker == 0xc2) {
        free(d);
        return cats_jpg_progressive_decode(data, size, output);
      } else if (marker == 0xdd) {
        if (n != 2)goto finish;
        d->ri = (unsigned)cats_jpg_u16(s);
      } else if (marker == 0xda) {
        if (!seen_sof || have_scan++ || !cats_jpg_parse_sos(d, s, n))goto finish;
        p += n;
        break;
      } else if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4) {
        status = CATS_JPEG_UNSUPPORTED;
        goto finish;
      }
    }
    p += (size_t)seglen - 2;
  }
  if (!have_scan)goto finish;
  if ((size_t)d->w > SIZE_MAX / (size_t)d->h / d->nc)goto finish;
  result_size = (size_t)d->w * d->h * d->nc;
  if (result_size > 268435456u) {
    status = CATS_JPEG_UNSUPPORTED;
    goto finish;
  }
  result = (unsigned char*)malloc(result_size);
  if (!result) {
    status = CATS_JPEG_NOMEM;
    goto finish;
  }
  memset(&bs, 0, sizeof(bs));
  bs.p = p;
  bs.end = end;
  mcu_w = d->mh * 8;
  mcu_h = d->mv * 8;
  mx = (d->w + mcu_w - 1) / mcu_w;
  my = (d->h + mcu_h - 1) / mcu_h;
  if ((size_t)mx * my > UINT_MAX)goto finish;
  total_mcus = mx * my;
  for (mcu_y = 0; mcu_y < my; mcu_y++)for (mcu_x = 0; mcu_x < mx; mcu_x++) {
      for (i = 0; i < d->scan_n; i++) {
        cats_jpg_comp *c = &d->comp[d->scan_idx[i]];
        for (j = 0; j < c->h * c->v; j++)
          if (!cats_jpg_block(&bs, d, c, c->blocks[j]))goto finish;
      }
      /* Emit the decoded MCU; clamp at image boundary. */
      for (unsigned y = 0; y < mcu_h && mcu_y * mcu_h + y < d->h; y++) {
        for (unsigned x = 0; x < mcu_w && mcu_x * mcu_w + x < d->w; x++) {
          unsigned iy = mcu_y * mcu_h + y, ix = mcu_x * mcu_w + x;
          size_t ofs = ((size_t)iy * d->w + ix) * d->nc;
          if (d->nc == 1)result[ofs] = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
          else {
            int Y = cats_jpg_sample(&d->comp[0], x, y, d->mh, d->mv);
            int Cb = (int)cats_jpg_sample(&d->comp[1], x, y, d->mh, d->mv) -128;
            int Cr = (int)cats_jpg_sample(&d->comp[2], x, y, d->mh, d->mv) -128;
            result[ofs] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(Y + 1.402 * Cr + 0.5));
            result[ofs + 1] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(Y - 0.344136 * Cb - 0.714136 * Cr + 0.5));
            result[ofs + 2] = (unsigned char)cats_jpg_clamp((int)cats_jpg_floor_int(Y + 1.772 * Cb + 0.5));
          }
        }
      }
      ++mcu_idx;
      if (d->ri && (mcu_idx % d->ri) == 0 && mcu_idx != total_mcus) {
        if (!cats_jpg_restart(&bs, (int)(mcu_idx / d->ri - 1) % 8))goto finish;
        for (i = 0; i < (int)d->nc; i++)d->comp[i].pred = 0;
      }
    }
  /* A completed baseline scan must terminate with EOI. Reject truncation. */
  {
    const unsigned char *tail = bs.p;
    if (tail >= end || *tail != 255)goto finish;
    while (tail < end && *tail == 255)tail++;
    if (tail >= end || *tail != 0xd9)goto finish;
  }
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  output->pixels = result;
  result = NULL;
  status = CATS_JPEG_OK;
finish:
  free(result);
  free(d);
  return status;
}

static const unsigned char cats_jpg_dc_y_counts[16] = {
  0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0
};
static const unsigned char cats_jpg_dc_c_counts[16] = {
  0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0
};
static const unsigned char cats_jpg_ac_y_counts[16] = {
  0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 125
};
static const unsigned char cats_jpg_ac_c_counts[16] = {
  0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 119
};
static const unsigned char cats_jpg_dc_values[12] = {
  0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11
};
static const unsigned char cats_jpg_ac_y_values[162] = {
  0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41,
  0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1,
  0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62,
  0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27,
  0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44,
  0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
  0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74,
  0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88,
  0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2,
  0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5,
  0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8,
  0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1,
  0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3,
  0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa
};
static const unsigned char cats_jpg_ac_c_values[162] = {
  0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12,
  0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14,
  0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15,
  0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17,
  0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37,
  0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a,
  0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65,
  0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78,
  0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a,
  0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3,
  0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5,
  0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7,
  0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9,
  0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2,
  0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa
};

typedef struct cats_jpg_writer {
  unsigned char *data;
  size_t size, cap;
  unsigned bits;
  int nbits, fail;
} cats_jpg_writer;
static int cats_jpg_put(cats_jpg_writer *w, unsigned char c)
{
  unsigned char *p;
  size_t next;
  if (w->fail)return 0;
  if (w->size == w->cap) {
    if (w->cap > SIZE_MAX / 2) {
      w->fail = 1;
      return 0;
    }
    next = w->cap ? w->cap * 2 : 512;
    p = (unsigned char*)realloc(w->data, next);
    if (!p) {
      w->fail = 1;
      return 0;
    }
    w->data = p;
    w->cap = next;
  }
  w->data[w->size++] = c;
  return 1;
}
static void cats_jpg_w16(cats_jpg_writer *w, unsigned x)
{
  cats_jpg_put(w, (unsigned char)(x >> 8));
  cats_jpg_put(w, (unsigned char)x);
}
static void cats_jpg_marker(cats_jpg_writer *w, unsigned char c)
{
  cats_jpg_put(w, 255);
  cats_jpg_put(w, c);
}
static void cats_jpg_bits_write(cats_jpg_writer *w, unsigned v, int count)
{
  if (w->fail || count < 0 || count > 16) {
    w->fail = 1;
    return;
  }
  v &= (count ? ((1u << count) -1u) : 0u);
  w->bits = (w->bits << count) | v;
  w->nbits += count;
  while (w->nbits >= 8) {
    unsigned char c = (unsigned char)(w->bits >> (w->nbits - 8));
    cats_jpg_put(w, c);
    if (c == 255)cats_jpg_put(w, 0);
    w->nbits -= 8;
  }
}
static int cats_jpg_category(int x)
{
  unsigned v = (unsigned)(x < 0 ? -x : x);
  int count = 0;
  while (v) {
    v >>= 1;
    count++;
  }
  return count;
}
static void cats_jpg_write_symbol(cats_jpg_writer *w, const cats_jpg_huff *h, int s)
{
  if (s < 0 || s > 255 || !h->sizes[s]) {
    w->fail = 1;
    return;
  }
  cats_jpg_bits_write(w, h->codes[s], h->sizes[s]);
}
static void cats_jpg_write_value(cats_jpg_writer *w, int v, int n)
{
  if (n)cats_jpg_bits_write(w, (unsigned)(v < 0 ? v + (1 << n) -1 : v), n);
}
static void cats_jpg_write_dc(cats_jpg_writer *w, const cats_jpg_huff *dc,
                              int first, int *pred)
{
  int delta = first - *pred, cat = cats_jpg_category(delta);
  *pred = first;
  if (cat > 11) {
    w->fail = 1;
    return;
  }
  cats_jpg_write_symbol(w, dc, cat);
  cats_jpg_write_value(w, delta, cat);
}
static void cats_jpg_write_ac(cats_jpg_writer *w, const cats_jpg_huff *ac,
                              const int coef[64])
{
  int i, run = 0, v, cat;
  for (i = 1; i < 64; i++) {
    v = coef[cats_jpg_zig[i]];
    if (!v) {
      ++run;
      continue;
    }
    while (run >= 16) {
      cats_jpg_write_symbol(w, ac, 0xf0);
      run -= 16;
    }
    cat = cats_jpg_category(v);
    if (cat > 10) {
      w->fail = 1;
      return;
    }
    cats_jpg_write_symbol(w, ac, (run << 4) | cat);
    cats_jpg_write_value(w, v, cat);
    run = 0;
  }
  if (run)cats_jpg_write_symbol(w, ac, 0);
}
static void cats_jpg_write_block(cats_jpg_writer *w, const cats_jpg_huff *dc,
                                 const cats_jpg_huff *ac, const int coef[64], int *pred)
{
  cats_jpg_write_dc(w, dc, coef[0], pred);
  cats_jpg_write_ac(w, ac, coef);
}
static void cats_jpg_flush_bits(cats_jpg_writer *w)
{
  if (w->nbits)cats_jpg_bits_write(w, (1u << (8-w->nbits)) - 1u, 8 - w->nbits);
}
static int cats_jpg_make_huff(cats_jpg_huff *h, const unsigned char cnt[16],
                              const unsigned char *vals, int n)
{
  memset(h, 0, sizeof(*h));
  memcpy(h->counts, cnt, 16);
  memcpy(h->vals, vals, (size_t)n);
  return cats_jpg_huff_init(h) && h->n == n;
}
static void cats_jpg_write_dht(cats_jpg_writer *w, int cls, int table,
                               const cats_jpg_huff *h)
{
  int i;
  cats_jpg_marker(w, 0xc4);
  cats_jpg_w16(w, 19 + (unsigned)h->n);
  cats_jpg_put(w, (unsigned char)((cls << 4) | table));
  for (i = 0; i < 16; i++)cats_jpg_put(w, h->counts[i]);
  for (i = 0; i < h->n; i++)cats_jpg_put(w, h->vals[i]);
}
static void cats_jpg_write_dqt(cats_jpg_writer *w, int table, const unsigned char q[64])
{
  int i;
  cats_jpg_marker(w, 0xdb);
  cats_jpg_w16(w, 67);
  cats_jpg_put(w, (unsigned char)table);
  for (i = 0; i < 64; i++)cats_jpg_put(w, q[cats_jpg_zig[i]]);
}
static unsigned cats_jpg_sample_v1707(const unsigned char *p, unsigned channels, unsigned plane)
{
  int value;
  if (channels == 1) value = p[0];
  else if (plane == 0) value = cats_jpg_floor_int(0.299 * p[0] + 0.587 * p[1] + 0.114 * p[2] + 0.5);
  else if (plane == 1) value = cats_jpg_floor_int(-0.168736 * p[0] - 0.331264 * p[1] + 0.5 * p[2] + 128.5);
  else value = cats_jpg_floor_int(0.5 * p[0] - 0.418688 * p[1] - 0.081312 * p[2] + 128.5);
  return (unsigned)cats_jpg_clamp(value);
}
static void cats_jpg_fill_block_v1707(const unsigned char *pixels, unsigned w, unsigned h,
                                      unsigned channels, unsigned sx, unsigned sy, unsigned plane, unsigned hs, unsigned vs,
                                      int planar, unsigned char block[64])
{
  unsigned x, y, dx = plane ? hs : 1u, dy = plane ? vs : 1u;
  unsigned pw = (w + dx - 1u) / dx, ph = (h + dy - 1u) / dy;
  if (planar && plane) {
    size_t cn = (size_t)pw * ph;
    pixels += (size_t)w * h + (plane - 1u) * cn;
  }
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      unsigned ix = sx + x < pw ? sx + x : pw - 1u, iy = sy + y < ph ? sy + y : ph - 1u;
      unsigned sum = 0, ax, ay;
      if (planar) {
        block[y * 8u+x] = pixels[(size_t)iy * pw + ix];
        continue;
      }
      for (ay = 0; ay < dy; ay++)for (ax = 0; ax < dx; ax++) {
          unsigned px = ix * dx + ax, py = iy * dy + ay;
          if (px >= w)px = w - 1u;
          if (py >= h)py = h - 1u;
          sum += cats_jpg_sample_v1707(pixels + ((size_t)py * w + px) * channels, channels, plane);
        }
      block[y * 8u+x] = (unsigned char)((sum + dx * dy / 2u) / (dx * dy));
    }
}
static void cats_jpg_rst_v1707(cats_jpg_writer *w, unsigned *rst, int pred[3])
{
  cats_jpg_flush_bits(w);
  cats_jpg_marker(w, (unsigned char)(0xd0u+(*rst & 7u)));
  ++*rst;
  pred[0] = pred[1] = pred[2] = 0;
}
static int cats_jpg_encode_impl(const unsigned char *pixels, unsigned width, unsigned height,
                                unsigned channels, int quality,
                                unsigned char **encoded, size_t *encoded_size, int progressive,
                                unsigned sampling, unsigned ri, int planar)
{
  cats_jpg_writer w;
  cats_jpg_huff *h = NULL;
  unsigned char q[2][64], block[64];
  int coef[64], pred[3] = {0, 0, 0};
  unsigned x, y, i, j, plane, nc, hs, vs, mx, my, unit = 0, rst = 0;
  int scale, status = CATS_JPEG_INVALID;
  if (!encoded || !encoded_size)return CATS_JPEG_INVALID;
  *encoded = NULL;
  *encoded_size = 0;
  if (!pixels || !width || !height || width > 65535 || height > 65535 ||
      (channels != 1 && channels != 3 && channels != 4) || quality < 1 || quality > 100)
    return CATS_JPEG_INVALID;
  if ((size_t)width > SIZE_MAX / (size_t)height / channels)return CATS_JPEG_INVALID;
  nc = channels == 1 ? 1 : 3;
  if (sampling > 2u || ri > 65535u || (nc == 1 && sampling))return CATS_JPEG_INVALID;
  hs = sampling ? 2u : 1u;
  vs = sampling == 2u ? 2u : 1u;
  mx = (width + 8u * hs - 1u) / (8u * hs);
  my = (height + 8u * vs - 1u) / (8u * vs);
  memset(&w, 0, sizeof(w));
  h = (cats_jpg_huff*)calloc(4, sizeof(*h));
  if (!h)return CATS_JPEG_NOMEM;
  if (!cats_jpg_make_huff(&h[0], cats_jpg_dc_y_counts, cats_jpg_dc_values, 12) ||
      !cats_jpg_make_huff(&h[1], cats_jpg_ac_y_counts, cats_jpg_ac_y_values, 162) ||
      !cats_jpg_make_huff(&h[2], cats_jpg_dc_c_counts, cats_jpg_dc_values, 12) ||
      !cats_jpg_make_huff(&h[3], cats_jpg_ac_c_counts, cats_jpg_ac_c_values, 162)) goto finish;
  scale = quality < 50 ? 5000 / quality : 200 - 2 * quality;
  for (i = 0; i < 64; i++) {
    j = (unsigned)((cats_jpg_qy[i] * scale + 50) / 100);
    q[0][i] = (unsigned char)(j < 1 ? 1 : j > 255 ? 255 : j);
    j = (unsigned)((cats_jpg_qc[i] * scale + 50) / 100);
    q[1][i] = (unsigned char)(j < 1 ? 1 : j > 255 ? 255 : j);
  }
  cats_jpg_marker(&w, 0xd8);
  cats_jpg_marker(&w, 0xe0);
  cats_jpg_w16(&w, 16);
  {
    static const unsigned char jfif[14] = {
      'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0
    };
    for (i = 0; i < 14; i++)cats_jpg_put(&w, jfif[i]);
  }
  cats_jpg_write_dqt(&w, 0, q[0]);
  if (nc == 3)cats_jpg_write_dqt(&w, 1, q[1]);
  cats_jpg_marker(&w, progressive ? 0xc2 : 0xc0);
  cats_jpg_w16(&w, 8 + 3 * nc);
  cats_jpg_put(&w, 8);
  cats_jpg_w16(&w, height);
  cats_jpg_w16(&w, width);
  cats_jpg_put(&w, (unsigned char)nc);
  for (i = 0; i < nc; i++) {
    cats_jpg_put(&w, (unsigned char)(i + 1));
    cats_jpg_put(&w, (unsigned char)(i ? 0x11u : (hs << 4u) | vs));
    cats_jpg_put(&w, (unsigned char)(i ? 1 : 0));
  }
  cats_jpg_write_dht(&w, 0, 0, &h[0]);
  cats_jpg_write_dht(&w, 1, 0, &h[1]);
  if (nc == 3) {
    cats_jpg_write_dht(&w, 0, 1, &h[2]);
    cats_jpg_write_dht(&w, 1, 1, &h[3]);
  }
  if (ri) {
    cats_jpg_marker(&w, 0xdd);
    cats_jpg_w16(&w, 4);
    cats_jpg_w16(&w, ri);
  }
  /* DC scan first. Progressive mode defers the AC bands to a separate
   * non-interleaved scan for each channel. No EOBRUN optimization is needed. */
  cats_jpg_marker(&w, 0xda);
  cats_jpg_w16(&w, 6 + 2 * nc);
  cats_jpg_put(&w, (unsigned char)nc);
  for (i = 0; i < nc; i++) {
    cats_jpg_put(&w, (unsigned char)(i + 1));
    cats_jpg_put(&w, (unsigned char)(i ? 0x11 : 0x00));
  }
  cats_jpg_put(&w, 0);
  cats_jpg_put(&w, progressive ? 0 : 63);
  cats_jpg_put(&w, 0);
  for (y = 0; y < my; y++)for (x = 0; x < mx; x++) {
      for (plane = 0; plane < nc; plane++) {
        unsigned bx, by, nx = plane ? 1u : hs, ny = plane ? 1u : vs;
        for (by = 0; by < ny; by++)for (bx = 0; bx < nx; bx++) {
            cats_jpg_fill_block_v1707(pixels, width, height, channels, (x * nx + bx) * 8u,
                                      (y * ny + by) * 8u, plane, hs, vs, planar, block);
            cats_jpg_fdct(block, q[plane ? 1 : 0], cats_jpg_basis, coef);
            if (progressive)cats_jpg_write_dc(&w, &h[plane ? 2 : 0], coef[0], &pred[plane]);
            else cats_jpg_write_block(&w, &h[plane ? 2 : 0], &h[plane ? 3 : 1], coef, &pred[plane]);
          }
      }
      ++unit;
      if (ri && unit % ri == 0u && unit != mx * my)cats_jpg_rst_v1707(&w, &rst, pred);
    }
  cats_jpg_flush_bits(&w);
  if (progressive)for (plane = 0; plane < nc; plane++) {
      unsigned dx = plane ? hs : 1u, dy = plane ? vs : 1u;
      unsigned bw = (width + 8u * dx - 1u) / (8u * dx), bh = (height + 8u * dy - 1u) / (8u * dy);
      unit = rst = 0;
      cats_jpg_marker(&w, 0xda);
      cats_jpg_w16(&w, 8);
      cats_jpg_put(&w, 1);
      cats_jpg_put(&w, (unsigned char)(plane + 1));
      cats_jpg_put(&w, (unsigned char)(plane ? 0x11 : 0x00));
      cats_jpg_put(&w, 1);
      cats_jpg_put(&w, 63);
      cats_jpg_put(&w, 0);
      for (y = 0; y < bh; y++)for (x = 0; x < bw; x++) {
          cats_jpg_fill_block_v1707(pixels, width, height, channels, x * 8u, y * 8u, plane, hs, vs, planar, block);
          cats_jpg_fdct(block, q[plane ? 1 : 0], cats_jpg_basis, coef);
          cats_jpg_write_ac(&w, &h[plane ? 3 : 1], coef);
          ++unit;
          if (ri && unit % ri == 0u && unit != bw * bh)cats_jpg_rst_v1707(&w, &rst, pred);
        }
      cats_jpg_flush_bits(&w);
    }
  cats_jpg_marker(&w, 0xd9);
  if (w.fail) {
    status = CATS_JPEG_NOMEM;
    goto finish;
  }
  *encoded = w.data;
  *encoded_size = w.size;
  w.data = NULL;
  status = CATS_JPEG_OK;
finish:
  free(w.data);
  free(h);
  return status;
}
static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                   unsigned channels, int quality,
                                   unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpg_encode_impl(pixels, width, height, channels, quality, encoded, encoded_size, 0, 0, 0, 0);
}
static inline int cats_jpeg_encode_progressive(const unsigned char *pixels, unsigned width, unsigned height,
    unsigned channels, int quality,
    unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpg_encode_impl(pixels, width, height, channels, quality, encoded, encoded_size, 1, 0, 0, 0);
}
static inline size_t cats_jpeg_input_bytes_v1707(const cats_jpeg_config_v1707 *c)
{
  size_t y, n, cn;
  unsigned dx, dy, k;
  if (!c || !c->width || !c->height || c->width > 65535u || c->height > 65535u ||
      c->format > 3u || c->sampling > 2u || (!c->format && c->sampling) ||
      !c->quality || c->quality > 100u || c->progressive > 1u || c->restart_interval > 65535u)return 0;
  if ((size_t)c->width > SIZE_MAX / c->height)return 0;
  y = (size_t)c->width * c->height;
  if (c->format == CATS_JPEG_YCBCR_V1707) {
    dx = c->sampling ? 2u : 1u;
    dy = c->sampling == 2u ? 2u : 1u;
    cn = (size_t)((c->width + dx - 1u) / dx) * ((c->height + dy - 1u) / dy);
    if (cn > (SIZE_MAX - y) / 2u)return 0;
    n = y + 2u * cn;
  } else {
    k = c->format == 0u ? 1u : c->format == 1u ? 3u : 4u;
    if (y > SIZE_MAX / k)return 0;
    n = y * k;
  }
  return n;
}
static inline int cats_jpeg_encode_ex_v1707(const uint8_t *src, size_t src_bytes,
    const cats_jpeg_config_v1707 *c, uint8_t **out, size_t *bytes)
{
  size_t need = cats_jpeg_input_bytes_v1707(c), n = 0;
  uint8_t *p = NULL;
  int rc;
  if (!need || src_bytes != need || !src || !out || !bytes)return CATS_JPEG_INVALID;
  rc = cats_jpg_encode_impl(src, c->width, c->height, c->format == 0u ? 1u : c->format == 2u ? 4u : 3u,
                            (int)c->quality, &p, &n, (int)c->progressive, c->sampling, c->restart_interval, c->format == 3u);
  if (rc)return rc;
  *out = p;
  *bytes = n;
  return 0;
}
static int cats_mjpeg_control_ok_v1707(const cats_mjpeg_control_v1707 *r)
{
  return r && r->quality_min >= 1u && r->quality_min <= r->quality_max && r->quality_max <= 100u;
}
static inline int cats_mjpeg_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
    const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den, const cats_mjpeg_control_v1707 *r)
{
  cats_mjpeg_stream_v1707 t;
  size_t n = cats_jpeg_input_bytes_v1707(c);
  if (!s || !n || c->progressive || !fps_num || !fps_den || fps_num > 1000000u || fps_den > 1000000u ||
      !cats_mjpeg_control_ok_v1707(r))return CATS_JPEG_INVALID;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.control = *r;
  t.frame_bytes = n;
  t.fps_num = fps_num;
  t.fps_den = fps_den;
  t.last_quality = c->quality;
  *s = t;
  return 0;
}
static inline int cats_mjpeg_mov_stream_init_v1707(cats_mjpeg_stream_v1707 *s,
    const cats_jpeg_config_v1707 *c, unsigned fps_num, unsigned fps_den, const cats_mjpeg_control_v1707 *r)
{
  int rc = cats_mjpeg_stream_init_v1707(s, c, fps_num, fps_den, r);
  if (!rc)s->fragmented = 1;
  return rc;
}
/* Small native single-track ISO BMFF/QuickTime writer, using the same byte
 * buffer as the JPEG coder, not its stuffed entropy bit writer. */
static void cats_jpg_mov_u32_v1707(cats_jpg_writer *w, uint32_t v)
{
  cats_jpg_w16(w, v >> 16);
  cats_jpg_w16(w, v & 65535u);
}
static void cats_jpg_mov_zero_v1707(cats_jpg_writer *w, unsigned n)
{
  while (n--)cats_jpg_put(w, 0);
}
static size_t cats_jpg_mov_box_v1707(cats_jpg_writer *w, uint32_t tag)
{
  size_t p = w->size;
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, tag);
  return p;
}
static void cats_jpg_mov_close_v1707(cats_jpg_writer *w, size_t p)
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
static void cats_jpg_mov_identity_v1707(cats_jpg_writer *w)
{
  static const uint32_t m[9] = {65536, 0, 0, 0, 65536, 0, 0, 0, 0x40000000};
  for (unsigned i = 0; i < 9u; i++)cats_jpg_mov_u32_v1707(w, m[i]);
}
static void cats_jpg_mov_init_v1707(cats_jpg_writer *w, const cats_mjpeg_stream_v1707 *s)
{
  size_t a, moov, trak, mdia, minf, dinf, dref, stbl, stsd, mvex;
  a = cats_jpg_mov_box_v1707(w, 0x66747970);
  cats_jpg_mov_u32_v1707(w, 0x71742020);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 0x71742020);
  cats_jpg_mov_close_v1707(w, a);
  moov = cats_jpg_mov_box_v1707(w, 0x6d6f6f76);
  a = cats_jpg_mov_box_v1707(w, 0x6d766864);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_mov_u32_v1707(w, s->fps_num);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 65536);
  cats_jpg_w16(w, 256);
  cats_jpg_mov_zero_v1707(w, 10);
  cats_jpg_mov_identity_v1707(w);
  cats_jpg_mov_zero_v1707(w, 24);
  cats_jpg_mov_u32_v1707(w, 2);
  cats_jpg_mov_close_v1707(w, a);
  trak = cats_jpg_mov_box_v1707(w, 0x7472616b);
  a = cats_jpg_mov_box_v1707(w, 0x746b6864);
  cats_jpg_mov_u32_v1707(w, 7);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_zero_v1707(w, 24);
  cats_jpg_mov_identity_v1707(w);
  cats_jpg_mov_u32_v1707(w, s->config.width << 16u);
  cats_jpg_mov_u32_v1707(w, s->config.height << 16u);
  cats_jpg_mov_close_v1707(w, a);
  mdia = cats_jpg_mov_box_v1707(w, 0x6d646961);
  a = cats_jpg_mov_box_v1707(w, 0x6d646864);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_mov_u32_v1707(w, s->fps_num);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x68646c72);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 0x6d686c72);
  cats_jpg_mov_u32_v1707(w, 0x76696465);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_put(w, 4);
  cats_jpg_mov_u32_v1707(w, 0x63617473);
  cats_jpg_mov_close_v1707(w, a);
  minf = cats_jpg_mov_box_v1707(w, 0x6d696e66);
  a = cats_jpg_mov_box_v1707(w, 0x766d6864);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  dinf = cats_jpg_mov_box_v1707(w, 0x64696e66);
  dref = cats_jpg_mov_box_v1707(w, 0x64726566);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 1);
  a = cats_jpg_mov_box_v1707(w, 0x75726c20);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, dref);
  cats_jpg_mov_close_v1707(w, dinf);
  stbl = cats_jpg_mov_box_v1707(w, 0x7374626c);
  stsd = cats_jpg_mov_box_v1707(w, 0x73747364);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 1);
  a = cats_jpg_mov_box_v1707(w, 0x6a706567);
  cats_jpg_mov_zero_v1707(w, 6);
  cats_jpg_w16(w, 1);
  cats_jpg_mov_zero_v1707(w, 16);
  cats_jpg_w16(w, s->config.width);
  cats_jpg_w16(w, s->config.height);
  cats_jpg_mov_u32_v1707(w, 0x00480000);
  cats_jpg_mov_u32_v1707(w, 0x00480000);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_w16(w, 1);
  {
    static const char name[] = "Photo-JPEG";
    cats_jpg_put(w, 10);
    for (unsigned i = 0; i < 10u; i++)cats_jpg_put(w, (uint8_t)name[i]);
    cats_jpg_mov_zero_v1707(w, 21);
  }
  cats_jpg_w16(w, s->config.format ? 24u : 40u);
  cats_jpg_w16(w, 65535);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, stsd);
  a = cats_jpg_mov_box_v1707(w, 0x73747473);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x73747363);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x7374737a);
  cats_jpg_mov_zero_v1707(w, 12);
  cats_jpg_mov_close_v1707(w, a);
  a = cats_jpg_mov_box_v1707(w, 0x7374636f);
  cats_jpg_mov_zero_v1707(w, 8);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, stbl);
  cats_jpg_mov_close_v1707(w, minf);
  cats_jpg_mov_close_v1707(w, mdia);
  cats_jpg_mov_close_v1707(w, trak);
  mvex = cats_jpg_mov_box_v1707(w, 0x6d766578);
  a = cats_jpg_mov_box_v1707(w, 0x74726578);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_u32_v1707(w, 1);
  cats_jpg_mov_u32_v1707(w, s->fps_den);
  cats_jpg_mov_u32_v1707(w, 0);
  cats_jpg_mov_u32_v1707(w, 0x02000000);
  cats_jpg_mov_close_v1707(w, a);
  cats_jpg_mov_close_v1707(w, mvex);
  cats_jpg_mov_close_v1707(w, moov);
}
static int cats_jpg_mov_packet_v1707(const cats_mjpeg_stream_v1707 *s, const uint8_t *p, size_t n,
                                     uint8_t **out, size_t *bytes, size_t *init)
{
  cats_jpg_writer w;
  size_t a, moof, traf;
  uint64_t dts = s->frames * (uint64_t)s->fps_den;
  if (n > UINT32_MAX - 108u || s->frames >= UINT32_MAX)return CATS_JPEG_NOMEM;
  memset(&w, 0, sizeof(w));
  if (!s->frames)cats_jpg_mov_init_v1707(&w, s);
  *init = w.size;
  moof = cats_jpg_mov_box_v1707(&w, 0x6d6f6f66);
  a = cats_jpg_mov_box_v1707(&w, 0x6d666864);
  cats_jpg_mov_u32_v1707(&w, 0);
  cats_jpg_mov_u32_v1707(&w, (uint32_t)s->frames + 1u);
  cats_jpg_mov_close_v1707(&w, a);
  traf = cats_jpg_mov_box_v1707(&w, 0x74726166);
  a = cats_jpg_mov_box_v1707(&w, 0x74666864);
  cats_jpg_mov_u32_v1707(&w, 0x00020000);
  cats_jpg_mov_u32_v1707(&w, 1);
  cats_jpg_mov_close_v1707(&w, a);
  a = cats_jpg_mov_box_v1707(&w, 0x74666474);
  cats_jpg_mov_u32_v1707(&w, 0x01000000);
  cats_jpg_mov_u32_v1707(&w, (uint32_t)(dts >> 32));
  cats_jpg_mov_u32_v1707(&w, (uint32_t)dts);
  cats_jpg_mov_close_v1707(&w, a);
  a = cats_jpg_mov_box_v1707(&w, 0x7472756e);
  cats_jpg_mov_u32_v1707(&w, 0x00000701);
  cats_jpg_mov_u32_v1707(&w, 1);
  cats_jpg_mov_u32_v1707(&w, 108);
  cats_jpg_mov_u32_v1707(&w, s->fps_den);
  cats_jpg_mov_u32_v1707(&w, (uint32_t)n);
  cats_jpg_mov_u32_v1707(&w, 0x02000000);
  cats_jpg_mov_close_v1707(&w, a);
  cats_jpg_mov_close_v1707(&w, traf);
  cats_jpg_mov_close_v1707(&w, moof);
  if (w.fail || w.size - moof != 100u || w.size > SIZE_MAX - 8u-n) {
    free(w.data);
    return CATS_JPEG_NOMEM;
  }
  a = cats_jpg_mov_box_v1707(&w, 0x6d646174);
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
  cats_jpg_mov_close_v1707(&w, a);
  if (w.fail) {
    free(w.data);
    return CATS_JPEG_NOMEM;
  }
  *out = w.data;
  *bytes = w.size;
  return 0;
}
static inline int cats_mjpeg_stream_set_control_v1707(cats_mjpeg_stream_v1707 *s, const cats_mjpeg_control_v1707 *r)
{
  if (!s || !s->frame_bytes || s->finished || !cats_mjpeg_control_ok_v1707(r))return CATS_JPEG_INVALID;
  if (s->control.target_bps != r->target_bps) {
    s->phase = 0;
    s->balance_bytes = 0;
  }
  s->control = *r;
  return 0;
}
static inline int cats_mjpeg_stream_push_v1707(cats_mjpeg_stream_v1707 *s, const uint8_t *src, size_t src_bytes,
    uint8_t **out, size_t *bytes, cats_mjpeg_packet_v1707 *meta)
{
  cats_jpeg_config_v1707 c;
  cats_mjpeg_packet_v1707 m;
  uint64_t phase = 0, grant = 0, budget = 0, den, amount;
  int64_t balance = 0, limit = 0;
  unsigned lo, hi, q, trial = 0, bestq = 0;
  uint8_t *best = NULL;
  size_t bestn = 0;
  int bestfit = 0;
  if (!s || !s->frame_bytes || s->finished || !src || src_bytes != s->frame_bytes || !out || !bytes || s->frames == UINT64_MAX || (s->fragmented && s->frames >= UINT32_MAX))return CATS_JPEG_INVALID;
  c = s->config;
  lo = s->control.quality_min;
  hi = s->control.quality_max;
  if (s->control.target_bps) {
    den = 8u * (uint64_t)s->fps_num;
    amount = (uint64_t)s->control.target_bps * s->fps_den + s->phase;
    grant = amount / den;
    phase = amount % den;
    balance = s->balance_bytes;
    budget = (int64_t)grant + balance > 0 ? (uint64_t)((int64_t)grant + balance) : 0;
    limit = (int64_t)s->control.target_bps / 8;
    if (limit < 1)limit = 1;
  } else {
    /* With no target, try the requested fixed quality only. */
    q = c.quality;
    if (q < lo)q = lo;
    if (q > hi)q = hi;
    lo = hi = q;
  }
  /* Endpoint checks followed by bounded binary search. Quality/file size is
   * not guaranteed monotone; best measured fitting candidate is retained. */
  {
    unsigned seen[101] = {0}, a = lo, b = hi;
    while (trial < 9u && a <= b) {
      uint8_t *p = NULL;
      size_t n = 0;
      int rc, hard, fit;
      q = trial == 0u ? hi : trial == 1u ? lo : a + (b - a) / 2u;
      if (seen[q]) {
        if (q == a) {
          a++;
          continue;
        }
        if (q == b) {
          b--;
          continue;
        }
        break;
      }
      seen[q] = 1;
      c.quality = q;
      trial++;
      rc = cats_jpeg_encode_ex_v1707(src, src_bytes, &c, &p, &n);
      if (rc) {
        free(best);
        return rc;
      }
      hard = !s->control.max_frame_bytes || n <= s->control.max_frame_bytes;
      fit = hard && (!s->control.target_bps || n <= budget);
      if (hard && (!best || (fit && !bestfit) || (fit && bestfit && q > bestq) ||
                   (!fit && !bestfit && (n < bestn || (n == bestn && q > bestq))))) {
        free(best);
        best = p;
        bestn = n;
        bestq = q;
        bestfit = fit;
        p = NULL;
      }
      free(p);
      if (trial == 1u) {
        if (fit || lo == hi)break;
        continue;
      }
      if (fit) {
        if (q >= b)break;
        a = q + 1u;
      } else {
        if (q == 0u)break;
        b = q - 1u;
      }
    }
  }
  if (!best)return -4;
  if (bestn > UINT64_MAX - s->total_bytes) {
    free(best);
    return CATS_JPEG_NOMEM;
  }
  if (s->control.target_bps) {
    int64_t avail = (int64_t)grant + balance;
    if (bestn > (uint64_t)INT64_MAX || avail < INT64_MIN + (int64_t)bestn)balance = -limit;
    else balance = avail - (int64_t)bestn;
    if (balance > limit)balance = limit;
    if (balance < -limit)balance = -limit;
  }
  memset(&m, 0, sizeof(m));
  m.frame_index = s->frames;
  m.total_bytes = s->total_bytes + bestn;
  m.grant_bytes = grant;
  m.budget_bytes = budget;
  m.balance_bytes = balance;
  m.bytes = m.payload_bytes = bestn;
  m.quality = bestq;
  m.trials = trial;
  m.over_budget = s->control.target_bps && !bestfit;
  if (s->fragmented) {
    uint8_t *p = NULL;
    int rc = cats_jpg_mov_packet_v1707(s, best, bestn, &p, &m.bytes, &m.init_bytes);
    free(best);
    if (rc)return rc;
    best = p;
  }
  if (m.bytes > UINT64_MAX - s->total_wire_bytes) {
    free(best);
    return CATS_JPEG_NOMEM;
  }
  s->frames++;
  s->total_bytes = m.total_bytes;
  s->total_wire_bytes += m.bytes;
  s->phase = phase;
  s->balance_bytes = balance;
  s->last_quality = bestq;
  *out = best;
  *bytes = m.bytes;
  if (meta) * meta = m;
  return 0;
}
static inline int cats_mjpeg_stream_finish_v1707(cats_mjpeg_stream_v1707 *s)
{
  if (!s || !s->frames || s->finished)return CATS_JPEG_INVALID;
  s->finished = 1;
  return 0;
}
/* Extended sequential DCT JPEG (SOF1), 12-bit grayscale. The 12-bit
 * coefficient path is independent of the baseline 8-bit output buffer.
 * Shared entropy, DCT basis, and canonical Huffman helpers remain canonical.
 * No libjpeg, libjpeg-turbo or other native runtime dependency. */
static void cats_jpg12_fdct(const uint16_t in[64], const uint8_t q[64], int coef[64])
{
  double tmp[8][8];
  unsigned x, y, u, v;
  for (v = 0; v < 8; v++)for (x = 0; x < 8; x++) {
      double a = 0;
      for (y = 0; y < 8; y++)a += cats_jpg_basis[y][v] * ((double)in[y * 8 + x] - 2048.0);
      tmp[v][x] = a;
    }
  for (v = 0; v < 8; v++)for (u = 0; u < 8; u++) {
      double a = 0;
      for (x = 0; x < 8; x++)a += cats_jpg_basis[x][u] * tmp[v][x];
      coef[v * 8 + u] = cats_jpg_round_int(a / (4.0 * q[v * 8 + u]));
    }
}
static void cats_jpg12_idct(const int coef[64], const uint16_t q[64], uint16_t out[64])
{
  double tmp[8][8];
  unsigned x, y, u, v;
  for (y = 0; y < 8; y++)for (u = 0; u < 8; u++) {
      double a = 0;
      for (v = 0; v < 8; v++)a += cats_jpg_basis[y][v] * ((double)coef[v * 8 + u] * (double)q[v * 8 + u]);
      tmp[y][u] = a;
    }
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      double a = 0;
      int val;
      for (u = 0; u < 8; u++)a += cats_jpg_basis[x][u] * tmp[y][u];
      val = cats_jpg_round_int(a * .25 + 2048.0);
      out[y * 8 + x] = (uint16_t)(val < 0 ? 0 : val > 4095 ? 4095 : val);
    }
}
static int cats_jpg12_dqt(cats_jpg_decoder *d, const uint8_t *p, size_t n)
{
  size_t pos = 0;
  unsigned i, t, prec, q;
  while (pos < n) {
    uint8_t b = p[pos++];
    t = b & 15u;
    prec = b >> 4;
    if (t > 3u || prec > 1u || n - pos < 64u * (size_t)(prec + 1u))return 0;
    for (i = 0; i < 64u; i++) {
      if (prec) {
        q = (unsigned)p[pos] << 8 | p[pos + 1];
        pos += 2;
      } else q = p[pos++];
      if (!q)return 0;
      d->quant[t][cats_jpg_zig[i]] = (uint16_t)q;
    }
    d->qpresent[t] = 1;
  }
  return pos == n;
}
static int cats_jpg12_block(cats_jpg_bits *bs, cats_jpg_decoder *d, cats_jpg_comp *c, uint16_t out[64])
{
  int coef[64] = {0}, s, v, k = 1, run, sz;
  s = cats_jpg_symbol(bs, &d->huff[0][c->dc]);
  if (s < 0 || s > 15 || !cats_jpg_receive(bs, s, &v))return 0;
  if ((v > 0 && c->pred > INT_MAX - v) || (v < 0 && c->pred < INT_MIN - v))return 0;
  c->pred += v;
  coef[0] = c->pred;
  while (k < 64) {
    s = cats_jpg_symbol(bs, &d->huff[1][c->ac]);
    if (s < 0)return 0;
    if (!s)break;
    run = s >> 4;
    sz = s & 15;
    if (!sz) {
      if (run != 15)return 0;
      k += 16;
      if (k > 64)return 0;
      continue;
    }
    k += run;
    if (k >= 64 || !cats_jpg_receive(bs, sz, &v))return 0;
    coef[cats_jpg_zig[k++]] = v;
  }
  cats_jpg12_idct(coef, d->quant[c->tq], out);
  return !bs->error;
}
static int cats_jpg12_huff_tables(cats_jpg_huff *dc, cats_jpg_huff *ac)
{
  unsigned i, r, s, k = 0;
  /* Fixed canonical tables cover JPEG 12-bit's complete category range.
   * DC: 16 codes of length 5; AC: 242 codes of length 8. Both leave
   * unused tail codes so that the all-ones marker pad is unambiguous. */
  memset(dc, 0, sizeof *dc);
  memset(ac, 0, sizeof *ac);
  dc->counts[4] = 16u;
  ac->counts[7] = 242u;
  for (i = 0; i < 16u; i++)dc->vals[i] = (uint8_t)i;
  ac->vals[k++] = 0;
  ac->vals[k++] = 0xf0;
  for (r = 0; r < 16u; r++)for (s = 1u; s <= 15u; s++)ac->vals[k++] = (uint8_t)((r << 4) | s);
  return k == 242u && cats_jpg_huff_init(dc) && cats_jpg_huff_init(ac);
}
static uint16_t cats_jpg12_clamp(double v)
{
  int x = cats_jpg_round_int(v);
  return (uint16_t)(x < 0 ? 0 : x > 4095 ? 4095 : x);
}
static uint16_t cats_jpg12_component(const uint16_t *p, unsigned channels, unsigned plane)
{
  if (channels == 1)return p[0];
  if (plane == 0)return cats_jpg12_clamp(.299 * p[0] + .587 * p[1] + .114 * p[2]);
  if (plane == 1)return cats_jpg12_clamp(2048.0 - .168736 * p[0] - .331264 * p[1] + .5 * p[2]);
  return cats_jpg12_clamp(2048.0 + .5 * p[0] - .418688 * p[1] - .081312 * p[2]);
}
static inline int cats_jpeg12_encode_subsampled(const uint16_t *pixels, unsigned width, unsigned height,
    unsigned channels, int quality, unsigned sampling, unsigned char **encoded, size_t *encoded_size)
{
  cats_jpg_writer w;
  cats_jpg_huff *h = NULL;
  uint8_t q[64];
  uint16_t block[64];
  int coef[64], pred[3] = {0, 0, 0}, scale, status = CATS_JPEG_INVALID;
  unsigned x, y, i, j, plane, hs = (sampling ? 2u : 1u), vs = (sampling == 2u ? 2u : 1u);
  if (!encoded || !encoded_size)return CATS_JPEG_INVALID;
  *encoded = NULL;
  *encoded_size = 0;
  if (!pixels || !width || !height || (channels != 1u && channels != 3u) ||
      width > 16384u || height > 16384u || sampling > 2u || (channels == 1u && sampling != 0u) ||
      width > SIZE_MAX / height / channels / sizeof(uint16_t) ||
      (size_t)width * height > 64000000u || quality < 1 || quality > 100)
    return CATS_JPEG_INVALID;
  for (i = 0; i < (size_t)width * height * channels; i++)if (pixels[i] > 4095u)return CATS_JPEG_INVALID;
  memset(&w, 0, sizeof w);
  h = (cats_jpg_huff*)calloc(2, sizeof *h);
  if (!h)return CATS_JPEG_NOMEM;
  if (!cats_jpg12_huff_tables(h, h + 1))goto finish;
  scale = quality < 50 ? 5000 / quality : 200 - 2 * quality;
  for (i = 0; i < 64; i++) {
    j = (unsigned)((cats_jpg_qy[i] * scale + 50) / 100);
    q[i] = (uint8_t)(j < 4u ? 4u : j > 255u ? 255u : j);
  }
  cats_jpg_marker(&w, 0xd8);
  cats_jpg_write_dqt(&w, 0, q);
  cats_jpg_marker(&w, 0xc1);
  cats_jpg_w16(&w, 8u+3u * channels);
  cats_jpg_put(&w, 12);
  cats_jpg_w16(&w, height);
  cats_jpg_w16(&w, width);
  cats_jpg_put(&w, (uint8_t)channels);
  for (i = 0; i < channels; i++) {
    cats_jpg_put(&w, (uint8_t)(i + 1u));
    cats_jpg_put(&w, (uint8_t)(!i ? ((hs << 4u) | vs) : 0x11u));
    cats_jpg_put(&w, 0);
  }
  cats_jpg_write_dht(&w, 0, 0, h);
  cats_jpg_write_dht(&w, 1, 0, h + 1);
  cats_jpg_marker(&w, 0xda);
  cats_jpg_w16(&w, 6u+2u * channels);
  cats_jpg_put(&w, (uint8_t)channels);
  for (i = 0; i < channels; i++) {
    cats_jpg_put(&w, (uint8_t)(i + 1u));
    cats_jpg_put(&w, 0);
  }
  cats_jpg_put(&w, 0);
  cats_jpg_put(&w, 63);
  cats_jpg_put(&w, 0);
  /* Each interleaved MCU holds hs*vs Y blocks and one block per Cb/Cr. */
  for (y = 0; y < height; y += 8u * vs)for (x = 0; x < width; x += 8u * hs)
      for (plane = 0; plane < channels; plane++) {
        unsigned bx, by, nx = plane ? 1u : hs, ny = plane ? 1u : vs;
        for (by = 0; by < ny; by++)for (bx = 0; bx < nx; bx++) {
            unsigned xx, yy, k = 0, stepx = plane ? hs : 1u, stepy = plane ? vs : 1u;
            int delta, cat, run = 0, v;
            for (yy = 0; yy < 8u; yy++)for (xx = 0; xx < 8u; xx++) {
                unsigned px = x + (bx * 8u+xx) * stepx, py = y + (by * 8u+yy) * stepy;
                unsigned ax, ay, sum = 0, number = stepx * stepy;
                for (ay = 0; ay < stepy; ay++)for (ax = 0; ax < stepx; ax++) {
                    unsigned ix = px + ax < width ? px + ax : width - 1u;
                    unsigned iy = py + ay < height ? py + ay : height - 1u;
                    sum += cats_jpg12_component(pixels + ((size_t)iy * width + ix) * channels, channels, plane);
                  }
                block[k++] = (uint16_t)((sum + number / 2u) / number);
              }
            cats_jpg12_fdct(block, q, coef);
            delta = coef[0] - pred[plane];
            pred[plane] = coef[0];
            cat = cats_jpg_category(delta);
            if (cat > 15) {
              status = CATS_JPEG_UNSUPPORTED;
              goto finish;
            }
            cats_jpg_write_symbol(&w, h, cat);
            cats_jpg_write_value(&w, delta, cat);
            for (k = 1; k < 64; k++) {
              v = coef[cats_jpg_zig[k]];
              if (!v) {
                run++;
                continue;
              }
              while (run >= 16) {
                cats_jpg_write_symbol(&w, h + 1, 0xf0);
                run -= 16;
              }
              cat = cats_jpg_category(v);
              if (cat > 15) {
                status = CATS_JPEG_UNSUPPORTED;
                goto finish;
              }
              cats_jpg_write_symbol(&w, h + 1, (run << 4) | cat);
              cats_jpg_write_value(&w, v, cat);
              run = 0;
            }
            if (run)cats_jpg_write_symbol(&w, h + 1, 0);
          }
      }
  cats_jpg_flush_bits(&w);
  cats_jpg_marker(&w, 0xd9);
  if (w.fail) {
    status = CATS_JPEG_NOMEM;
    goto finish;
  }
  *encoded = w.data;
  *encoded_size = w.size;
  w.data = NULL;
  status = CATS_JPEG_OK;
finish:
  free(w.data);
  free(h);
  return status;
}
static inline int cats_jpeg12_encode(const uint16_t *pixels, unsigned width, unsigned height,
                                     unsigned channels, int quality, unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpeg12_encode_subsampled(pixels, width, height, channels, quality, 0u, encoded, encoded_size);
}
static inline int cats_jpeg12_encode_gray(const uint16_t *pixels, unsigned width, unsigned height,
    int quality, unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpeg12_encode(pixels, width, height, 1u, quality, encoded, encoded_size);
}
static int cats_jpeg12__decode_impl(const void *source, size_t bytes, cats_jpeg12_image *result, unsigned ycbcr)
{
  const uint8_t *src = (const uint8_t*)source,*p,*end;
  cats_jpg_decoder *d = NULL;
  cats_jpg_bits bs;
  uint16_t *pixels = NULL;
  int status = CATS_JPEG_INVALID, seen_sof = 0, seen_scan = 0, marker;
  if (!result)return CATS_JPEG_INVALID;
  memset(result, 0, sizeof *result);
  if (!src || bytes < 4u || src[0] != 255 || src[1] != 0xd8)return status;
  d = (cats_jpg_decoder*)calloc(1, sizeof *d);
  if (!d)return CATS_JPEG_NOMEM;
  p = src + 2;
  end = src + bytes;
  while (p < end) {
    size_t seglen;
    const uint8_t *s;
    size_t n;
    if (*p++ != 255u)goto done;
    do {
      if (p == end)goto done;
      marker = *p++;
    } while (marker == 255);
    if (marker == 0xd9)break;
    if (marker == 0xd8 || marker == 0 || (marker >= 0xd0 && marker <= 0xd7) || marker == 1)goto done;
    if ((size_t)(end - p) < 2u)goto done;
    seglen = cats_jpg_u16(p);
    p += 2;
    if (seglen < 2u || seglen - 2u > (size_t)(end - p))goto done;
    s = p;
    n = seglen - 2u;
    p += n;
    if (marker == 0xdb) {
      if (!cats_jpg12_dqt(d, s, n))goto done;
    } else if (marker == 0xc4) {
      if (!cats_jpg_parse_dht(d, s, n))goto done;
    } else if (marker == 0xc1) {
      uint8_t sof[15];
      unsigned j;
      if (seen_sof++ || (n != 9u && n != 15u) || s[0] != 12u ||
          (s[5] != 1u && s[5] != 3u) || n != 6u+3u * s[5])goto done;
      for (j = 0; j < s[5]; j++) {
        unsigned hv = s[7u+3u * j];
        if (s[6u+3u * j] != j + 1u || s[8u+3u * j] > 3u ||
            (j ? hv != 0x11u : (hv != 0x11u && hv != 0x21u && hv != 0x22u)))goto done;
      }
      memcpy(sof, s, n);
      sof[0] = 8; /* same dimensions/component parser */
      if (!cats_jpg_parse_sof(d, sof, n))goto done;
    } else if (marker == 0xdd) {
      if (n != 2u)goto done;
      d->ri = (unsigned)cats_jpg_u16(s);
    } else if (marker == 0xda) {
      unsigned x, y, idx = 0, rst = 0, bx, by, plane, hs, vs;
      uint16_t blocks[3][4][64];
      if (!seen_sof || seen_scan++ || !cats_jpg_parse_sos(d, s, n))goto done;
      if (d->w > SIZE_MAX / d->h / d->nc / sizeof(uint16_t) ||
          d->w > 16384u || d->h > 16384u || (size_t)d->w * d->h > 64000000u)goto done;
      pixels = (uint16_t*)malloc((size_t)d->w * d->h * d->nc * sizeof(uint16_t));
      if (!pixels) {
        status = CATS_JPEG_NOMEM;
        goto done;
      }
      memset(&bs, 0, sizeof bs);
      bs.p = p;
      bs.end = end;
      hs = d->mh;
      vs = d->mv;
      if ((hs != 1u && hs != 2u) || (vs != 1u && vs != 2u) ||
          (hs == 1u && vs != 1u) || (d->nc == 1u && (hs != 1u || vs != 1u)))goto done;
      bx = (d->w + 8u * hs - 1u) / (8u * hs);
      by = (d->h + 8u * vs - 1u) / (8u * vs);
      for (y = 0; y < by; y++)for (x = 0; x < bx; x++) {
          unsigned ix, iy;
          if (d->ri && idx && idx % d->ri == 0u) {
            if (!cats_jpg_restart(&bs, (int)(rst & 7u)))goto done;
            rst++;
            for (plane = 0; plane < d->nc; plane++)d->comp[plane].pred = 0;
          }
          for (plane = 0; plane < d->nc; plane++) {
            unsigned ci = (unsigned)d->scan_idx[plane], b, blocks_n = ci ? 1u : hs * vs;
            for (b = 0; b < blocks_n; b++)
              if (!cats_jpg12_block(&bs, d, &d->comp[ci], blocks[ci][b]))goto done;
          }
          for (iy = 0; iy < 8u * vs && y * 8u * vs + iy < d->h; iy++)
            for (ix = 0; ix < 8u * hs && x * 8u * hs + ix < d->w; ix++) {
              size_t pidx = ((size_t)(y * 8u * vs + iy) * d->w + x * 8u * hs + ix) * d->nc;
              unsigned yc = (iy / 8u) * hs + (ix / 8u), yi = (iy % 8u) * 8u+(ix % 8u);
              if (d->nc == 1)pixels[pidx] = blocks[0][0][yi];
              else {
                unsigned ci = (iy / vs) * 8u+(ix / hs);
                double yv = blocks[0][yc][yi], cb = (double)blocks[1][0][ci] - 2048.0;
                double cr = (double)blocks[2][0][ci] - 2048.0;
                if (ycbcr) {
                  pixels[pidx] = (uint16_t)yv;
                  pixels[pidx + 1] = (uint16_t)(cb + 2048.0);
                  pixels[pidx + 2] = (uint16_t)(cr + 2048.0);
                } else {
                  pixels[pidx] = cats_jpg12_clamp(yv + 1.402 * cr);
                  pixels[pidx + 1] = cats_jpg12_clamp(yv - .344136 * cb - .714136 * cr);
                  pixels[pidx + 2] = cats_jpg12_clamp(yv + 1.772 * cb);
                }
              }
            }
          idx++;
        }
      p = bs.p; /* entropy bits may end with a pad in the current byte */
      if ((size_t)(end - p) < 2u || p[0] != 255u || p[1] != 0xd9 || p + 2 != end)goto done;
      result->width = d->w;
      result->height = d->h;
      result->channels = d->nc;
      result->pixels = pixels;
      pixels = NULL;
      status = CATS_JPEG_OK;
      goto done;
    } else if (marker == 0xc0 || marker == 0xc2 || marker == 0xc3 ||
               (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4))goto done;
  }
done:
  free(pixels);
  free(d);
  return status;
}

static inline int cats_jpeg12_decode(const void *source, size_t bytes, cats_jpeg12_image *result)
{
  return cats_jpeg12__decode_impl(source, bytes, result, 0u);
}
static inline int cats_jpeg12_decode_ycbcr(const void *source, size_t bytes, cats_jpeg12_image *result)
{
  return cats_jpeg12__decode_impl(source, bytes, result, 1u);
}
static inline int cats_jpeg12_decode_gray(const void *source, size_t bytes, cats_jpeg12_image *result)
{
  cats_jpeg12_image image;
  int rc;
  if (!result)return CATS_JPEG_INVALID;
  memset(result, 0, sizeof *result);
  rc = cats_jpeg12_decode(source, bytes, &image);
  if (rc)return rc;
  if (image.channels != 1u) {
    cats_jpeg_free(image.pixels);
    return CATS_JPEG_UNSUPPORTED;
  }
  *result = image;
  return CATS_JPEG_OK;
}

#endif /* CATS_JPEG_IMPLEMENTED */
#endif /* CATS_JPEG_IMPLEMENTATION */


/* ---- end cats_jpeg.h ---- */


#define CATS_BMP_IMAGE_RGB 0u
#define CATS_BMP_IMAGE_JPEG 4u
#define CATS_BMP_IMAGE_PNG 5u
/* On failure `info` is not modified. `rgba` is top-down RGBA8; JPEG alpha
 * is 255. For BI_PNG, caller supplies cats_native_png_inspect().work_required
 * scratch bytes; for BI_JPEG scratch may be NULL. JPEG decoding currently
 * allocates an intermediate image with the native cats_jpeg decoder.
 * BI_RGB/RLE/BITFIELDS continue to work via the legacy native BMP path. */
static inline int cats_bmp_decode_image(const uint8_t *src, size_t bytes,
                                        uint8_t *rgba, size_t cap, uint8_t *scratch, size_t scratch_cap,
                                        cats_native_bmp_info *info)
{
  cats_native_bmp_info h;
  size_t off, used, pixels;
  uint32_t comp, declared;
  int status;
  if (!src || !rgba || bytes < 54u || src[0] != 'B' || src[1] != 'M')return CATS_NATIVE_BMP_INVALID;
  if (cats_native_bmp__u32(src + 14) < 40u || cats_native_bmp__u32(src + 14) > bytes - 14u)return CATS_NATIVE_BMP_UNSUPPORTED;
  comp = cats_native_bmp__u32(src + 30);
  if (comp != CATS_BMP_IMAGE_JPEG && comp != CATS_BMP_IMAGE_PNG)
    return cats_native_bmp_decode_rgba(src, bytes, rgba, cap, info);
  h.width = cats_native_bmp__u32(src + 18);
  h.height = cats_native_bmp__u32(src + 22);
  h.bits = cats_native_bmp__u16(src + 28);
  h.compression = comp;
  h.top_down = 0;
  if (!h.width || !h.height || h.width > 65535u || h.height > 65535u ||
      cats_native_bmp__u16(src + 26) != 1u ||
      (h.bits != 0u && h.bits != 24u && h.bits != 32u))return CATS_NATIVE_BMP_UNSUPPORTED;
  if ((size_t)h.width > SIZE_MAX / (size_t)h.height)return CATS_NATIVE_BMP_INVALID;
  pixels = (size_t)h.width * h.height;
  if (pixels > SIZE_MAX / 4u || cap < pixels * 4u)return CATS_NATIVE_BMP_NOSPACE;
  off = cats_native_bmp__u32(src + 10);
  if (off < 14u+(size_t)cats_native_bmp__u32(src + 14) || off >= bytes)return CATS_NATIVE_BMP_INVALID;
  declared = cats_native_bmp__u32(src + 34);
  if (declared) {
    if (declared > bytes - off)return CATS_NATIVE_BMP_TRUNCATED;
    used = declared;
  } else used = bytes - off;
  if (comp == CATS_BMP_IMAGE_PNG) {
    cats_native_png_info png;
    status = cats_native_png_inspect(src + off, used, &png);
    if (status || png.width != h.width || png.height != h.height)return CATS_NATIVE_BMP_INVALID;
    if (scratch_cap < png.work_required || (!scratch && png.work_required))return CATS_NATIVE_BMP_NOSPACE;
    status = cats_png_decode(src + off, used, rgba, cap, scratch, scratch_cap, NULL);
    if (status)return CATS_NATIVE_BMP_INVALID;
  } else {
    cats_jpeg_image jpeg;
    size_t i;
    memset(&jpeg, 0, sizeof(jpeg));
    status = cats_jpeg_decode(src + off, used, &jpeg);
    if (status) {
      cats_jpeg_free(jpeg.pixels);
      return CATS_NATIVE_BMP_INVALID;
    }
    if (jpeg.width != h.width || jpeg.height != h.height ||
        (jpeg.channels != 1u && jpeg.channels != 3u)) {
      cats_jpeg_free(jpeg.pixels);
      return CATS_NATIVE_BMP_INVALID;
    }
    for (i = 0; i < pixels; i++) {
      if (jpeg.channels == 1) {
        rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = jpeg.pixels[i];
      } else {
        rgba[i * 4] = jpeg.pixels[i * 3];
        rgba[i * 4 + 1] = jpeg.pixels[i * 3 + 1];
        rgba[i * 4 + 2] = jpeg.pixels[i * 3 + 2];
      }
      rgba[i * 4 + 3] = 255u;
    }
    cats_jpeg_free(jpeg.pixels);
  }
  if (info) * info = h;
  return CATS_NATIVE_BMP_OK;
}
/* Encode actual pixels into ordinary BI_RGB or embedded BI_JPEG / BI_PNG.
 * width/height are limited by the embedded JPEG/PNG formats. `channels`
 * is 3 (RGB) or 4 (RGBA); JPEG discards alpha (documented lossy).
 * Output includes a standard BITMAPFILEHEADER + 40-byte BITMAPINFOHEADER.
 * Unlike pixel compression in some BMP wrappers, this is interoperable with
 * generic JPEG/PNG decoders extracted from the BMP payload. */
static inline int cats_bmp_encode_image(const uint8_t *pixels,
                                        unsigned width, unsigned height, unsigned channels, unsigned compression,
                                        unsigned quality, uint8_t *dst, size_t cap, size_t *written)
{
  size_t payload = 0;
  int rc;
  if (written) * written = 0;
  if (!pixels || !dst || !written || !width || !height ||
      width > 65535u || height > 65535u || (channels != 3u && channels != 4u))return CATS_NATIVE_BMP_INVALID;
  if (compression == CATS_BMP_IMAGE_RGB)
    return cats_bmp_encode(pixels, width, height, channels, dst, cap, written);
  if (compression != CATS_BMP_IMAGE_PNG && compression != CATS_BMP_IMAGE_JPEG)
    return CATS_NATIVE_BMP_UNSUPPORTED;
  if (width > SIZE_MAX / height || (size_t)width * height > SIZE_MAX / channels)
    return CATS_NATIVE_BMP_INVALID;
  if (cap < 54u)return CATS_NATIVE_BMP_NOSPACE;
  if (compression == CATS_BMP_IMAGE_PNG) {
    rc = cats_png_encode(pixels, (size_t)width * channels, width, height, channels,
                         dst + 54u, cap - 54u, &payload);
    if (rc)return rc == CATS_NATIVE_PNG_NOSPACE ? CATS_NATIVE_BMP_NOSPACE : CATS_NATIVE_BMP_INVALID;
  } else {
    unsigned char *jpeg = NULL;
    size_t size = 0;
    if (quality < 1u || quality > 100u)return CATS_NATIVE_BMP_INVALID;
    rc = cats_jpeg_encode(pixels, width, height, channels, (int)quality, &jpeg, &size);
    if (rc)return CATS_NATIVE_BMP_INVALID;
    if (size > cap - 54u || size > UINT32_MAX - 54u) {
      cats_jpeg_free(jpeg);
      return CATS_NATIVE_BMP_NOSPACE;
    }
    memcpy(dst + 54u, jpeg, size);
    payload = size;
    cats_jpeg_free(jpeg);
  }
  if (payload > UINT32_MAX - 54u)return CATS_NATIVE_BMP_UNSUPPORTED;
  memset(dst, 0, 54u);
  dst[0] = 'B';
  dst[1] = 'M';
  cats_native_bmp__w32(dst + 2, (uint32_t)(54u+payload));
  cats_native_bmp__w32(dst + 10, 54u);
  cats_native_bmp__w32(dst + 14, 40u);
  cats_native_bmp__w32(dst + 18, width);
  cats_native_bmp__w32(dst + 22, height);
  cats_native_bmp__w16(dst + 26, 1u);
  cats_native_bmp__w16(dst + 28, 0u);
  cats_native_bmp__w32(dst + 30, compression);
  cats_native_bmp__w32(dst + 34, (uint32_t)payload);
  *written = 54u+payload;
  return CATS_NATIVE_BMP_OK;
}

#ifdef __cplusplus
}
#endif
#endif


#endif /* CATS_BMP_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_BMP_API_V1
#define CATS_BMP_API_V1

static inline int cats_bmp_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_native_bmp_info bi;
  unsigned w, h;
  int hs, rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 26 || src[0] != 'B' || src[1] != 'M') {
    return CATS_ERR_FORMAT;
  }
  w = (unsigned)(src[18] | src[19] << 8 | src[20] << 16 | (unsigned)src[21] << 24);
  hs = (int)(src[22] | src[23] << 8 | src[24] << 16 | (unsigned)src[25] << 24);
  h = (unsigned)(hs < 0 ? -hs : hs);
  rc = cats__image_alloc(out, w, h);
  if (rc) {
    return rc;
  }
  if (cats_bmp_decode(src, n, out->rgba, (size_t)w * h * 4, &bi)) {
    cats_image_free(out);
    return CATS_ERR_DECODE;
  }
  return CATS_OK;
}

static inline int cats_bmp_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  unsigned w, h, ch;
  int alpha, rc;
  uint8_t *px, *dst;
  size_t cap, wr = 0;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  w = in->width;
  h = in->height;
  alpha = cats__has_alpha(in);
  ch = alpha ? 4 : 3;
  px = alpha ? in->rgba : cats__pack_rgb(in);
  cap = (size_t)w * h * 4 + (size_t)w * h / 2 + 65536;
  dst = (uint8_t *)malloc(cap);
  if (!px || !dst) {
    if (px != in->rgba) {
      free(px);
    }
    free(dst);
    return CATS_ERR_NOMEM;
  }
  rc = cats_bmp_encode(px, w, h, ch, dst, cap, &wr);
  if (px != in->rgba) {
    free(px);
  }
  if (rc) {
    free(dst);
    return CATS_ERR_ENCODE;
  }
  *out = dst;
  *out_n = wr;
  return CATS_OK;
}
#endif /* CATS_BMP_API_V1 */

/* ==== cats common API (end) ==== */
