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
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_BMP_H_P1
#define CATS_NATIVE_BMP_H_P1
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
#endif /* CATS_NATIVE_BMP_H_P1 */

#ifndef CATS_NATIVE_BMP_H_P2
#define CATS_NATIVE_BMP_H_P2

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
#endif /* CATS_NATIVE_BMP_H_P2 */

#ifndef CATS_NATIVE_BMP_H_P3
#define CATS_NATIVE_BMP_H_P3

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
#endif /* CATS_NATIVE_BMP_H_P3 */

#ifndef CATS_NATIVE_BMP_H_P4
#define CATS_NATIVE_BMP_H_P4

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
#endif /* CATS_NATIVE_BMP_H_P4 */

#ifndef CATS_NATIVE_BMP_H_P5
#define CATS_NATIVE_BMP_H_P5

/* v667: BI_JPEG (4) / BI_PNG (5) DIB payloads. Both are *decoded into
 * pixels* by the bundled native codecs, not merely extracted. To compile
 * the JPEG implementation in one C/C++ translation unit, define
 * CATS_BMP_EMBEDDED_IMPLEMENTATION before including this header. Other
 * translation units can include it normally. No libjpeg/libpng dependencies.
 * The original cats_native_bmp_decode_rgba / cats_bmp_decode ABI is unchanged. */
#if defined(CATS_BMP_EMBEDDED_IMPLEMENTATION) && !defined(CATS_JPEG_IMPLEMENTATION)
#define CATS_JPEG_IMPLEMENTATION
#endif
#endif /* CATS_NATIVE_BMP_H_P5 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PNG_H_P1
#define CATS_NATIVE_PNG_H_P1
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
#endif /* CATS_NATIVE_PNG_H_P1 */

#ifndef CATS_NATIVE_PNG_H_P2
#define CATS_NATIVE_PNG_H_P2

static void cats_native_png__put32(uint8_t*p, uint32_t x)
{
  p[0] = (uint8_t)(x >> 24);
  p[1] = (uint8_t)(x >> 16);
  p[2] = (uint8_t)(x >> 8);
  p[3] = (uint8_t)x;
}
#endif /* CATS_NATIVE_PNG_H_P2 */

#ifndef CATS_NATIVE_PNG_H_P3
#define CATS_NATIVE_PNG_H_P3

static uint32_t cats_native_png__crc(const uint8_t*p, size_t n)
{
  uint32_t c = 0xffffffffu;
  size_t i;
  /* Reflected CRC-32 (PNG), one byte per step. */
  static const uint32_t table[256] = {
    0x00000000u, 0x77073096u, 0xee0e612cu, 0x990951bau, 0x076dc419u, 0x706af48fu, 0xe963a535u, 0x9e6495a3u,
    0x0edb8832u, 0x79dcb8a4u, 0xe0d5e91eu, 0x97d2d988u, 0x09b64c2bu, 0x7eb17cbdu, 0xe7b82d07u, 0x90bf1d91u,
    0x1db71064u, 0x6ab020f2u, 0xf3b97148u, 0x84be41deu, 0x1adad47du, 0x6ddde4ebu, 0xf4d4b551u, 0x83d385c7u,
    0x136c9856u, 0x646ba8c0u, 0xfd62f97au, 0x8a65c9ecu, 0x14015c4fu, 0x63066cd9u, 0xfa0f3d63u, 0x8d080df5u,
    0x3b6e20c8u, 0x4c69105eu, 0xd56041e4u, 0xa2677172u, 0x3c03e4d1u, 0x4b04d447u, 0xd20d85fdu, 0xa50ab56bu,
    0x35b5a8fau, 0x42b2986cu, 0xdbbbc9d6u, 0xacbcf940u, 0x32d86ce3u, 0x45df5c75u, 0xdcd60dcfu, 0xabd13d59u,
    0x26d930acu, 0x51de003au, 0xc8d75180u, 0xbfd06116u, 0x21b4f4b5u, 0x56b3c423u, 0xcfba9599u, 0xb8bda50fu,
    0x2802b89eu, 0x5f058808u, 0xc60cd9b2u, 0xb10be924u, 0x2f6f7c87u, 0x58684c11u, 0xc1611dabu, 0xb6662d3du,
    0x76dc4190u, 0x01db7106u, 0x98d220bcu, 0xefd5102au, 0x71b18589u, 0x06b6b51fu, 0x9fbfe4a5u, 0xe8b8d433u,
    0x7807c9a2u, 0x0f00f934u, 0x9609a88eu, 0xe10e9818u, 0x7f6a0dbbu, 0x086d3d2du, 0x91646c97u, 0xe6635c01u,
    0x6b6b51f4u, 0x1c6c6162u, 0x856530d8u, 0xf262004eu, 0x6c0695edu, 0x1b01a57bu, 0x8208f4c1u, 0xf50fc457u,
    0x65b0d9c6u, 0x12b7e950u, 0x8bbeb8eau, 0xfcb9887cu, 0x62dd1ddfu, 0x15da2d49u, 0x8cd37cf3u, 0xfbd44c65u,
    0x4db26158u, 0x3ab551ceu, 0xa3bc0074u, 0xd4bb30e2u, 0x4adfa541u, 0x3dd895d7u, 0xa4d1c46du, 0xd3d6f4fbu,
    0x4369e96au, 0x346ed9fcu, 0xad678846u, 0xda60b8d0u, 0x44042d73u, 0x33031de5u, 0xaa0a4c5fu, 0xdd0d7cc9u,
    0x5005713cu, 0x270241aau, 0xbe0b1010u, 0xc90c2086u, 0x5768b525u, 0x206f85b3u, 0xb966d409u, 0xce61e49fu,
    0x5edef90eu, 0x29d9c998u, 0xb0d09822u, 0xc7d7a8b4u, 0x59b33d17u, 0x2eb40d81u, 0xb7bd5c3bu, 0xc0ba6cadu,
    0xedb88320u, 0x9abfb3b6u, 0x03b6e20cu, 0x74b1d29au, 0xead54739u, 0x9dd277afu, 0x04db2615u, 0x73dc1683u,
    0xe3630b12u, 0x94643b84u, 0x0d6d6a3eu, 0x7a6a5aa8u, 0xe40ecf0bu, 0x9309ff9du, 0x0a00ae27u, 0x7d079eb1u,
    0xf00f9344u, 0x8708a3d2u, 0x1e01f268u, 0x6906c2feu, 0xf762575du, 0x806567cbu, 0x196c3671u, 0x6e6b06e7u,
    0xfed41b76u, 0x89d32be0u, 0x10da7a5au, 0x67dd4accu, 0xf9b9df6fu, 0x8ebeeff9u, 0x17b7be43u, 0x60b08ed5u,
    0xd6d6a3e8u, 0xa1d1937eu, 0x38d8c2c4u, 0x4fdff252u, 0xd1bb67f1u, 0xa6bc5767u, 0x3fb506ddu, 0x48b2364bu,
    0xd80d2bdau, 0xaf0a1b4cu, 0x36034af6u, 0x41047a60u, 0xdf60efc3u, 0xa867df55u, 0x316e8eefu, 0x4669be79u,
    0xcb61b38cu, 0xbc66831au, 0x256fd2a0u, 0x5268e236u, 0xcc0c7795u, 0xbb0b4703u, 0x220216b9u, 0x5505262fu,
    0xc5ba3bbeu, 0xb2bd0b28u, 0x2bb45a92u, 0x5cb36a04u, 0xc2d7ffa7u, 0xb5d0cf31u, 0x2cd99e8bu, 0x5bdeae1du,
    0x9b64c2b0u, 0xec63f226u, 0x756aa39cu, 0x026d930au, 0x9c0906a9u, 0xeb0e363fu, 0x72076785u, 0x05005713u,
    0x95bf4a82u, 0xe2b87a14u, 0x7bb12baeu, 0x0cb61b38u, 0x92d28e9bu, 0xe5d5be0du, 0x7cdcefb7u, 0x0bdbdf21u,
    0x86d3d2d4u, 0xf1d4e242u, 0x68ddb3f8u, 0x1fda836eu, 0x81be16cdu, 0xf6b9265bu, 0x6fb077e1u, 0x18b74777u,
    0x88085ae6u, 0xff0f6a70u, 0x66063bcau, 0x11010b5cu, 0x8f659effu, 0xf862ae69u, 0x616bffd3u, 0x166ccf45u,
    0xa00ae278u, 0xd70dd2eeu, 0x4e048354u, 0x3903b3c2u, 0xa7672661u, 0xd06016f7u, 0x4969474du, 0x3e6e77dbu,
    0xaed16a4au, 0xd9d65adcu, 0x40df0b66u, 0x37d83bf0u, 0xa9bcae53u, 0xdebb9ec5u, 0x47b2cf7fu, 0x30b5ffe9u,
    0xbdbdf21cu, 0xcabac28au, 0x53b39330u, 0x24b4a3a6u, 0xbad03605u, 0xcdd70693u, 0x54de5729u, 0x23d967bfu,
    0xb3667a2eu, 0xc4614ab8u, 0x5d681b02u, 0x2a6f2b94u, 0xb40bbe37u, 0xc30c8ea1u, 0x5a05df1bu, 0x2d02ef8du,
  };
  for (i = 0; i < n; i++)
    c = (c >> 8) ^ table[(c ^ p[i]) & 255u];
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
#endif /* CATS_NATIVE_PNG_H_P3 */

#ifndef CATS_NATIVE_PNG_H_P5
#define CATS_NATIVE_PNG_H_P5
/* Internal only: bytes ends at the IEND validated by __inspect. */
static inline int cats_native_png__decode_checked(const uint8_t *png, size_t bytes,
    uint8_t *rgba, uint8_t *work, cats_native_png_info h)
{
  size_t pos = 8, at = 0, offset = 0, i;
  uint8_t pal[768] = {0}, trns[256] = {0};
  unsigned pn = 0;
  size_t tn = 0;
  int ret;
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
  return CATS_NATIVE_PNG_OK;
}

/* Use cats_native_png_inspect() first to allocate rgba and work buffers. */
static inline int cats_native_png_decode_rgba(const uint8_t *png, size_t bytes, uint8_t *rgba, size_t rgba_cap,
    uint8_t *work, size_t work_cap, cats_native_png_info *info)
{
  cats_native_png_info h;
  int ret;
  if (!rgba || !work)return CATS_NATIVE_PNG_BAD;
  ret = cats_native_png__inspect(png, bytes, &h, &bytes);
  if (ret)return ret;
  if (rgba_cap < h.rgba_required || work_cap < h.work_required)return CATS_NATIVE_PNG_NOSPACE;
  ret = cats_native_png__decode_checked(png, bytes, rgba, work, h);
  if (ret)return ret;
  if (info) * info = h;
  return CATS_NATIVE_PNG_OK;
}
#endif /* CATS_NATIVE_PNG_H_P5 */

#ifndef CATS_NATIVE_PNG_H_P6
#define CATS_NATIVE_PNG_H_P6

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
#endif /* CATS_NATIVE_PNG_H_P6 */

#ifndef CATS_NATIVE_PNG_H_P8
#define CATS_NATIVE_PNG_H_P8

/* Public zero-dependency PNG codec (RGB8/RGBA8 -> PNG, PNG -> RGBA8).
 * Decode: inspect first for caller-owned RGBA/work buffer sizes. */
static inline int cats_png_decode(const uint8_t *src, size_t bytes, uint8_t *rgba, size_t rgba_capacity,
                                  uint8_t *scratch, size_t scratch_capacity, cats_native_png_info *info)
{
  return cats_native_png_decode_rgba(src, bytes, rgba, rgba_capacity, scratch, scratch_capacity, info);
}
#endif /* CATS_NATIVE_PNG_H_P8 */

#ifndef CATS_NATIVE_PNG_H_P9
#define CATS_NATIVE_PNG_H_P9

static inline int cats_png_encode(const uint8_t *pixels, size_t stride, uint32_t width, uint32_t height,
                                  unsigned channels, uint8_t *dst, size_t capacity, size_t *written)
{
  return cats_native_png_encode(pixels, stride, width, height, channels, dst, capacity, written);
}
#endif /* CATS_NATIVE_PNG_H_P9 */

  /* v1752: standard APNG rectangles, global indexed palettes, native 8/16-bit
   * direct color and size-measured SOURCE/NONE deltas. Allocating convenience
   * API; older caller-scratch PNG/APNG entry points remain unchanged. */
#include <stdlib.h>

#ifdef __cplusplus
}
#endif
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_JPEG_H_P1
#define CATS_JPEG_H_P1

typedef struct cats_jpeg_image {
  unsigned width, height, channels; /* output is interleaved RGB or gray */
  unsigned char *pixels;             /* malloc owned; cats_jpeg_free */
} cats_jpeg_image;
#endif /* CATS_JPEG_H_P1 */

#ifndef CATS_JPEG_H_P2
#define CATS_JPEG_H_P2

typedef enum cats_jpeg_status {
  CATS_JPEG_OK = 0,
  CATS_JPEG_INVALID = -1,
  CATS_JPEG_UNSUPPORTED = -2,
  CATS_JPEG_NOMEM = -3
} cats_jpeg_status;
#endif /* CATS_JPEG_H_P2 */

#ifndef CATS_JPEG_H_P3
#define CATS_JPEG_H_P3

static inline int cats_jpeg_decode(const void *data, size_t size, cats_jpeg_image *output);

/* channels may be 1 (gray), 3 (RGB), or 4 (RGBA, alpha ignored).
   quality: 1 to 100. Output is malloc owned; on failure NULL/0. */
static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                   unsigned channels, int quality,
                                   unsigned char **encoded, size_t *encoded_size);
#endif /* CATS_JPEG_H_P3 */

#ifndef CATS_JPEG_H_P9
#define CATS_JPEG_H_P9

static inline void cats_jpeg_free(void *p);
#endif /* CATS_JPEG_H_P9 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_JPEG_H_P11
#define CATS_JPEG_H_P11

/* SOF3 lossless JPEG (a distinct JPEG coding process, not baseline DCT).
 * Enable definitions once with CATS_JPEG_LOSSLESS_IMPLEMENTATION.
 * No libjpeg dependency. For 2..16 bit, 1..4 full-resolution channels.
 */
#if defined(CATS_JPEG_LOSSLESS_IMPLEMENTATION) && !defined(CATS_NATIVE_LJPEG_IMPLEMENTATION)
#define CATS_NATIVE_LJPEG_IMPLEMENTATION
#endif
#endif /* CATS_JPEG_H_P11 */

#ifdef CATS_JPEG_IMPLEMENTATION
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#ifndef CATS_JPEG_IMPLEMENTED_P1
#define CATS_JPEG_IMPLEMENTED_P1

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
#endif /* CATS_JPEG_IMPLEMENTED_P1 */

#ifndef CATS_JPEG_IMPLEMENTED_P2
#define CATS_JPEG_IMPLEMENTED_P2

static int cats_jpg_u16(const unsigned char *p)
{
  return (p[0] << 8) | p[1];
}
#endif /* CATS_JPEG_IMPLEMENTED_P2 */

#ifndef CATS_JPEG_IMPLEMENTED_P3
#define CATS_JPEG_IMPLEMENTED_P3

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

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(__FMA__)
/* Four independent samples per vector. Keep the scalar operation order
   and double precision, including at half-integer rounding boundaries. */
#if !defined(__clang__)
__attribute__((optimize("O3")))
#endif
__attribute__((target("avx")))
static void cats_jpg_idct_avx(const int coef[64], const unsigned short q[64],
                              const double b[8][8], unsigned char out[64])
{
  typedef double vec4 __attribute__((vector_size(32)));
  vec4 deq[8][2], transposed[2][8];
  for (int x = 0; x < 8; x += 4)
    for (int u = 0; u < 8; u++) {
      vec4 basis = {b[x][u], b[x+1][u], b[x+2][u], b[x+3][u]};
      transposed[x / 4][u] = basis;
    }
  for (int v = 0; v < 8; v++) {
    for (int h = 0; h < 2; h++) {
      int i = 8 * v + 4 * h;
      vec4 c = {(double)coef[i], (double)coef[i+1], (double)coef[i+2], (double)coef[i+3]};
      vec4 scale = {(double)q[i], (double)q[i+1], (double)q[i+2], (double)q[i+3]};
      deq[v][h] = c * scale;
    }
  }
  for (int y = 0; y < 8; y++) {
    vec4 lo = {0}, hi = {0};
    for (int v = 0; v < 8; v++) {
      lo += deq[v][0] * b[y][v];
      hi += deq[v][1] * b[y][v];
    }
    double t[8];
    memcpy(t, &lo, sizeof lo);
    memcpy(t + 4, &hi, sizeof hi);
    for (int x = 0; x < 8; x += 4) {
      vec4 sum = {0};
      for (int u = 0; u < 8; u++) {
        sum += transposed[x / 4][u] * t[u];
      }
      sum = sum * 0.25 + 128.5;
      for (int i = 0; i < 4; i++)
        out[y * 8 + x + i] = (unsigned char)cats_jpg_clamp(cats_jpg_floor_int(sum[i]));
    }
  }
}
#endif
static void cats_jpg_idct(const int qcoef[64], const unsigned short q[64],
                          const double b[8][8], unsigned char out[64])
{
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) && !defined(__FMA__)
  if (__builtin_cpu_supports("avx")) {
    cats_jpg_idct_avx(qcoef, q, b, out);
    return;
  }
#endif
  /* Dequantize once. Accumulate independent columns in parallel while
     preserving the summation order of each output sample. */
  double t[8][8] = {{0}}, row[8];
  for (int v = 0; v < 8; v++) {
    for (int u = 0; u < 8; u++)
      row[u] = (double)qcoef[v * 8 + u] * q[v * 8 + u];
    for (int y = 0; y < 8; y++)
      for (int u = 0; u < 8; u++) t[y][u] += b[y][v] * row[u];
  }
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      double a = b[x][0] * t[y][0] + b[x][1] * t[y][1]
               + b[x][2] * t[y][2] + b[x][3] * t[y][3]
               + b[x][4] * t[y][4] + b[x][5] * t[y][5]
               + b[x][6] * t[y][6] + b[x][7] * t[y][7];
      out[y * 8 + x] = (unsigned char)cats_jpg_clamp(cats_jpg_floor_int(a * 0.25 + 128.5));
    }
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
  unsigned short prefix[256]; /* high byte: bit count, low byte: symbol */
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
  memset(h->prefix, 0, sizeof h->prefix);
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
      if (i <= 8) {
        int start = code << (8 - i);
        for (int z = 0; z < (1 << (8 - i)); z++)
          h->prefix[start + z] = (unsigned short)((i << 8) | h->vals[k]);
      }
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

/* Buffer whole entropy bytes only. Never read through a marker, even
   when a Huffman code ends in the last few bits before a restart. */
static inline void cats_jpg_fill(cats_jpg_bits *bs)
{
  if (bs->nbits >= 16) return;
  const unsigned char *p = bs->p;
  if (bs->end - p >= 4) {
    uint32_t w = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
                 ((uint32_t)p[2] << 8) | p[3];
    uint32_t inv = ~w;
    if (!((inv - 0x01010101u) & ~inv & 0x80808080u)) {
      bs->data = (bs->data << 32) | w;
      bs->nbits += 32;
      bs->p += 4;
      return;
    }
  }
  while (bs->nbits < 16 && p < bs->end) {
    unsigned byte = *p;
    if (byte == 255) {
      if (bs->end - p < 2 || p[1]) break;
      p++;
    }
    bs->data = (bs->data << 8) | byte;
    bs->nbits += 8;
    p++;
  }
  bs->p = p;
}

static int cats_jpg_get(cats_jpg_bits *bs, int n)
{
  if (n < 0 || n > 16 || bs->error) {
    bs->error = 1;
    return -1;
  }
  if (bs->nbits < n) cats_jpg_fill(bs);
  if (bs->nbits >= n) {
    bs->nbits -= n;
    return (int)((bs->data >> bs->nbits) & ((1u << n) - 1));
  }
  bs->error = 1;
  return -1;
}

static int cats_jpg_symbol(cats_jpg_bits *bs, const cats_jpg_huff *h)
{
  int i, code = 0, bit, idx;
  if (bs->error) return -1;
  cats_jpg_fill(bs);
  if (bs->nbits >= 8) {
    unsigned entry = h->prefix[(bs->data >> (bs->nbits - 8)) & 255];
    if (entry) {
      bs->nbits -= entry >> 8;
      return entry & 255;
    }
  }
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
#endif /* CATS_JPEG_IMPLEMENTED_P3 */

#ifndef CATS_JPEG_IMPLEMENTED_P4
#define CATS_JPEG_IMPLEMENTED_P4

static int cats_jpg_coefficients(cats_jpg_bits *bs, cats_jpg_decoder *d, cats_jpg_comp *c,
                          int coef[64])
{
  memset(coef, 0, 64 * sizeof(int));
  int s, delta, k = 1, run, sz, v;
  const cats_jpg_huff *dc = &d->huff[0][c->dc],*ac = &d->huff[1][c->ac];
  s = cats_jpg_symbol(bs, dc);
  if (s < 0 || s > 11 || !cats_jpg_receive(bs, s, &delta))return 0;
  if ((delta > 0 && c->pred > INT_MAX - delta) ||
      (delta < 0 && c->pred < INT_MIN - delta)) return 0;
  c->pred += delta;
  coef[0] = c->pred;
  while (k < 64) {
    /* Decode run, magnitude and sign together for common short codes. */
    cats_jpg_fill(bs);
    if (bs->nbits >= 16) {
      unsigned bits = (unsigned)(bs->data >> (bs->nbits - 16));
      unsigned entry = ac->prefix[(bits >> 8) & 255];
      unsigned len = entry >> 8, size = entry & 15;
      if (len && size && size <= 10 && len + size <= 16) {
        unsigned sign = 1u << (size - 1);
        unsigned mask = 2 * sign - 1;
        int value = (int)((bits >> (16 - len - size)) & mask);
        bs->nbits -= len + size;
        k += (entry >> 4) & 15;
        if (k >= 64) return 0;
        coef[cats_jpg_zig[k++]] = value < (int)sign ? value - (int)mask : value;
        continue;
      }
    }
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
  return !bs->error;
}

static int cats_jpg_restart(cats_jpg_bits *bs, int expected)
{
  int marker;
  if (bs->nbits >= 8) return 0;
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
  if (bs.nbits >= 8 || bs.p >= end || *bs.p != 255)return 0;
  *next = bs.p;
  for (i = 0; i < ns; i++)for (j = (int)ss; j <= (int)se; j++)pc[indices[i]].stage[j] = (unsigned char)al;
  return 1;
}
#endif /* CATS_JPEG_IMPLEMENTED_P4 */

#ifndef CATS_JPEG_IMPLEMENTED_P5
#define CATS_JPEG_IMPLEMENTED_P5

/* libjpeg-compatible chroma reconstruction: planes are kept at component resolution, then "fancy" (triangle)
 * upsampling and fixed-point YCbCr->RGB are applied the way libjpeg/libjpeg-turbo do, so pixels match system decoders. */
typedef struct { unsigned char *p; size_t stride; unsigned w, h; } cats_jpg_plane;
#endif /* CATS_JPEG_IMPLEMENTED_P5 */

#ifndef CATS_JPEG_IMPLEMENTED_P6
#define CATS_JPEG_IMPLEMENTED_P6

static void cats_jpg_planes_free(cats_jpg_plane pl[3])
{
  for (int i = 0; i < 3; i++) { free(pl[i].p); pl[i].p = NULL; }
}

static int cats_jpg_planes_alloc(const cats_jpg_decoder *d, unsigned mx, unsigned my, cats_jpg_plane pl[3])
{
  memset(pl, 0, 3 * sizeof(pl[0]));
  for (int i = 0; i < (int)d->nc && i < 3; i++) {
    pl[i].w = mx * (unsigned)d->comp[i].h * 8u;
    pl[i].h = my * (unsigned)d->comp[i].v * 8u;
    pl[i].stride = pl[i].w;
    pl[i].p = (unsigned char *)malloc((size_t)pl[i].w * pl[i].h);
    if (!pl[i].p) { cats_jpg_planes_free(pl); return 0; }
  }
  return 1;
}

static void cats_jpg_plane_put(cats_jpg_plane *pl, const cats_jpg_comp *c, unsigned mcu_x, unsigned mcu_y)
{
  for (unsigned j = 0; j < (unsigned)(c->h * c->v); j++) {
    unsigned bx = mcu_x * (unsigned)c->h + j % (unsigned)c->h, by = mcu_y * (unsigned)c->v + j / (unsigned)c->h;
    for (unsigned y = 0; y < 8; y++)
      memcpy(pl->p + (size_t)(by * 8 + y) * pl->stride + bx * 8, c->blocks[j] + y * 8, 8);
  }
}
#endif /* CATS_JPEG_IMPLEMENTED_P6 */

#ifndef CATS_JPEG_IMPLEMENTED_P7
#define CATS_JPEG_IMPLEMENTED_P7

/* one output row of component plane upsampled to full width; returns pointer into row (length >= w) */
static void cats_jpg_up_row(const cats_jpg_plane *pl, unsigned dw, unsigned dh, unsigned fh, unsigned fv,
                            unsigned oy, unsigned w, unsigned char *out, int *tmp)
{
  unsigned i;
  if (fv == 2 && dh > 0) {
    unsigned r = oy >> 1, nb = (oy & 1) ? r + 1 : (r ? r - 1 : 0);
    const unsigned char *a, *b;
    if (nb >= dh) nb = dh - 1;
    if (r >= dh) r = dh - 1;
    a = pl->p + (size_t)r * pl->stride; b = pl->p + (size_t)nb * pl->stride;
    for (i = 0; i < dw; i++) tmp[i] = 3 * a[i] + b[i];
    if (fh == 2) {
      for (i = 0; i < dw; i++) {
        unsigned x0 = 2 * i, x1 = 2 * i + 1;
        int t = tmp[i];
        if (x0 < w) out[x0] = (unsigned char)(i == 0 ? (t * 4 + 8) >> 4 : (3 * t + tmp[i - 1] + 8) >> 4);
        if (x1 < w) out[x1] = (unsigned char)(i == dw - 1 ? (t * 4 + 7) >> 4 : (3 * t + tmp[i + 1] + 7) >> 4);
      }
    } else {
      int bias = (oy & 1) ? 2 : 1;
      for (i = 0; i < w && i < dw; i++) out[i] = (unsigned char)((tmp[i] + bias) >> 2);
    }
  } else {
    unsigned r = oy / (fv ? fv : 1);
    const unsigned char *a;
    if (r >= dh) r = dh - 1;
    a = pl->p + (size_t)r * pl->stride;
    if (fh == 2) {
      for (i = 0; i < dw; i++) {
        unsigned x0 = 2 * i, x1 = 2 * i + 1;
        int t = a[i];
        if (x0 < w) out[x0] = (unsigned char)(i == 0 ? t : (3 * t + a[i - 1] + 1) >> 2);
        if (x1 < w) out[x1] = (unsigned char)(i == dw - 1 ? t : (3 * t + a[i + 1] + 2) >> 2);
      }
    } else {
      for (i = 0; i < w && i < dw; i++) out[i] = a[i];
    }
  }
}

static int cats_jpg_finish_rows(const cats_jpg_decoder *d, const cats_jpg_plane pl[3], unsigned char *out, unsigned first, unsigned last)
{
  unsigned w = d->w, h = d->h, x, y;
  if (d->nc == 1) {
    for (y = first; y < last; y++) memcpy(out + (size_t)y * w, pl[0].p + (size_t)y * pl[0].stride, w);
    return 1;
  }
  {
    unsigned dw[3], dh[3], fh[3], fv[3];
    unsigned char *row[3];
    int *tmp = (int *)malloc(sizeof(int) * (w + 2));
    int cr_r[256], cb_b[256], cr_g[256], cb_g[256];
    int i;
    for (i = 0; i < 256; i++) {
      int v = i - 128;
      cr_r[i] = (91881 * v + 32768) >> 16;
      cb_b[i] = (116130 * v + 32768) >> 16;
      cr_g[i] = -46802 * v;
      cb_g[i] = -22554 * v + 32768;
    }
    row[0] = row[1] = row[2] = NULL;
    if (!tmp) return 0;
    for (i = 0; i < 3; i++) {
      const cats_jpg_comp *c = &d->comp[i];
      dw[i] = (w * (unsigned)c->h + d->mh - 1) / d->mh;
      dh[i] = (h * (unsigned)c->v + d->mv - 1) / d->mv;
      fh[i] = d->mh / (unsigned)c->h;
      fv[i] = d->mv / (unsigned)c->v;
      if (d->mh % (unsigned)c->h || d->mv % (unsigned)c->v || fh[i] > 2 || fv[i] > 2) fh[i] = fv[i] = 0;
      if (i) { row[i] = (unsigned char *)malloc(w + 2); if (!row[i]) { free(row[1]); free(tmp); return 0; } }
    }
    for (y = first; y < last; y++) {
      const unsigned char *yr = pl[0].p + (size_t)y * pl[0].stride;
      unsigned char *o = out + (size_t)y * w * 3;
      for (i = 1; i < 3; i++) {
        if (fh[i]) cats_jpg_up_row(&pl[i], dw[i], dh[i], fh[i], fv[i], y, w, row[i], tmp);
        else {
          const cats_jpg_comp *c = &d->comp[i];
          unsigned sy = y * (unsigned)c->v / d->mv;
          for (x = 0; x < w; x++) row[i][x] = pl[i].p[(size_t)sy * pl[i].stride + x * (unsigned)c->h / d->mh];
        }
      }
      for (x = 0; x < w; x++) {
        int Y = yr[x], cb = row[1][x], cr = row[2][x];
        o[x * 3] = (unsigned char)cats_jpg_clamp(Y + cr_r[cr]);
        o[x * 3 + 1] = (unsigned char)cats_jpg_clamp(Y + ((cb_g[cb] + cr_g[cr]) >> 16));
        o[x * 3 + 2] = (unsigned char)cats_jpg_clamp(Y + cb_b[cb]);
      }
    }
    free(row[1]); free(row[2]); free(tmp);
  }
  return 1;
}

#ifdef CATS_JPEG_PTHREADS
#include <pthread.h>
/* Entropy decoding is sequential. Double-buffer batches so the previous
   batch can be transformed while the next one is being read. */
typedef struct {
  int coef[64];
  const unsigned short *quant;
  unsigned char *dst;
  size_t stride;
} cats_jpg_work;
typedef struct {
  cats_jpg_work blocks[4096];
  unsigned count;
} cats_jpg_batch;

static void *cats_jpg_transform_batch(void *arg)
{
  cats_jpg_batch *batch = (cats_jpg_batch *)arg;
  for (unsigned i = 0; i < batch->count; i++) {
    cats_jpg_work *w = &batch->blocks[i];
    unsigned char block[64];
    cats_jpg_idct(w->coef, w->quant, cats_jpg_basis, block);
    for (unsigned y = 0; y < 8; y++)
      memcpy(w->dst + y * w->stride, block + y * 8, 8);
  }
  return NULL;
}

typedef struct {
  const cats_jpg_decoder *d;
  const cats_jpg_plane *pl;
  unsigned char *out;
  unsigned first, last;
  int ok;
} cats_jpg_rows;

static void *cats_jpg_convert_rows(void *arg)
{
  cats_jpg_rows *r = (cats_jpg_rows *)arg;
  r->ok = cats_jpg_finish_rows(r->d, r->pl, r->out, r->first, r->last);
  return NULL;
}
#endif
#endif /* CATS_JPEG_IMPLEMENTED_P7 */

#ifndef CATS_JPEG_IMPLEMENTED_P8
#define CATS_JPEG_IMPLEMENTED_P8

static int cats_jpg_planes_finish(const cats_jpg_decoder *d, const cats_jpg_plane pl[3], unsigned char *out)
{
#ifdef CATS_JPEG_PTHREADS
  if (d->nc == 3 && (size_t)d->w * d->h >= 1048576) {
    cats_jpg_rows rows[4];
    pthread_t threads[3];
    int started[3], ok = 1;
    for (unsigned i = 0; i < 4; i++) {
      cats_jpg_rows job = {d, pl, out, d->h * i / 4, d->h * (i + 1) / 4, 0};
      rows[i] = job;
      if (i < 3) {
        started[i] = pthread_create(&threads[i], NULL, cats_jpg_convert_rows, &rows[i]) == 0;
        if (started[i]) continue;
      }
      cats_jpg_convert_rows(&rows[i]);
    }
    for (unsigned i = 0; i < 3; i++)
      if (started[i]) pthread_join(threads[i], NULL);
    for (unsigned i = 0; i < 4; i++) ok &= rows[i].ok;
    return ok;
  }
#endif
  return cats_jpg_finish_rows(d, pl, out, 0, d->h);
}

static int cats_jpg_progressive_decode(const unsigned char *data, size_t size,
                                       cats_jpeg_image *output)
{
  cats_jpg_plane planes[3] = {{0}};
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
  if (!cats_jpg_planes_alloc(d, mx, my, planes)) { status = CATS_JPEG_NOMEM; goto end_progressive; }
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
      for (i = 0; i < d->nc; i++)cats_jpg_plane_put(&planes[i], &d->comp[i], mcu_x, mcu_y);
    }
  if (cats_jpg_planes_finish(d, planes, pixels) != 1) { status = CATS_JPEG_NOMEM; goto end_progressive; }
  output->pixels = pixels;
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  pixels = NULL;
  status = CATS_JPEG_OK;
end_progressive:
  cats_jpg_planes_free(planes);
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
  cats_jpg_plane planes[3] = {{0}};
  size_t result_size;
  int seen_sof = 0, have_scan = 0, status = CATS_JPEG_INVALID;
  int marker, i, j, seglen;
#ifdef CATS_JPEG_PTHREADS
  cats_jpg_batch *batches = NULL, *batch = NULL;
  pthread_t worker;
  int running = 0;
#endif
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
  if (!cats_jpg_planes_alloc(d, mx, my, planes)) { status = CATS_JPEG_NOMEM; goto finish; }
#ifdef CATS_JPEG_PTHREADS
  if ((size_t)d->w * d->h >= 1048576) {
    batch = batches = (cats_jpg_batch *)malloc(2 * sizeof(*batch));
    if (batch) batch->count = 0;
  }
#endif
  for (mcu_y = 0; mcu_y < my; mcu_y++)for (mcu_x = 0; mcu_x < mx; mcu_x++) {
      for (i = 0; i < d->scan_n; i++) {
        cats_jpg_comp *c = &d->comp[d->scan_idx[i]];
        cats_jpg_plane *pl = &planes[d->scan_idx[i]];
        for (j = 0; j < c->h * c->v; j++) {
#ifdef CATS_JPEG_PTHREADS
          if (batch) {
            cats_jpg_work *w = &batch->blocks[batch->count++];
            if (!cats_jpg_coefficients(&bs, d, c, w->coef))goto finish;
            w->quant = d->quant[c->tq];
            w->stride = pl->stride;
            w->dst = pl->p + (size_t)(mcu_y * c->v + j / c->h) * 8 * pl->stride
                            + (mcu_x * c->h + j % c->h) * 8;
            if (batch->count == sizeof(batch->blocks) / sizeof(batch->blocks[0])) {
              if (running) pthread_join(worker, NULL);
              running = pthread_create(&worker, NULL, cats_jpg_transform_batch, batch) == 0;
              if (!running) cats_jpg_transform_batch(batch);
              batch = batch == batches ? batches + 1 : batches;
              batch->count = 0;
            }
            continue;
          }
#endif
          int coef[64];
          if (!cats_jpg_coefficients(&bs, d, c, coef))goto finish;
          cats_jpg_idct(coef, d->quant[c->tq], cats_jpg_basis, c->blocks[j]);
        }
#ifdef CATS_JPEG_PTHREADS
        if (batch) continue;
#endif
        cats_jpg_plane_put(pl, c, mcu_x, mcu_y);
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
    if (bs.nbits >= 8 || tail >= end || *tail != 255)goto finish;
    while (tail < end && *tail == 255)tail++;
    if (tail >= end || *tail != 0xd9)goto finish;
  }
#ifdef CATS_JPEG_PTHREADS
  if (batch) cats_jpg_transform_batch(batch);
  if (running) { pthread_join(worker, NULL); running = 0; }
#endif
  if (cats_jpg_planes_finish(d, planes, result) != 1) { status = CATS_JPEG_NOMEM; goto finish; }
  output->width = d->w;
  output->height = d->h;
  output->channels = d->nc;
  output->pixels = result;
  result = NULL;
  status = CATS_JPEG_OK;
finish:
#ifdef CATS_JPEG_PTHREADS
  if (running) pthread_join(worker, NULL);
  free(batches);
#endif
  cats_jpg_planes_free(planes);
  free(result);
  free(d);
  return status;
}
#endif /* CATS_JPEG_IMPLEMENTED_P8 */

#ifndef CATS_JPEG_IMPLEMENTED_P9
#define CATS_JPEG_IMPLEMENTED_P9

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
#endif /* CATS_JPEG_IMPLEMENTED_P9 */

#ifndef CATS_JPEG_IMPLEMENTED_P10
#define CATS_JPEG_IMPLEMENTED_P10

static inline int cats_jpeg_encode(const unsigned char *pixels, unsigned width, unsigned height,
                                   unsigned channels, int quality,
                                   unsigned char **encoded, size_t *encoded_size)
{
  return cats_jpg_encode_impl(pixels, width, height, channels, quality, encoded, encoded_size, 0, 0, 0, 0);
}
#endif /* CATS_JPEG_IMPLEMENTED_P10 */
#endif /* CATS_JPEG_IMPLEMENTATION */

#ifndef CATS_NATIVE_BMP_H_P6
#define CATS_NATIVE_BMP_H_P6

/* ---- end cats_jpeg.h ---- */

#define CATS_BMP_IMAGE_RGB 0u
#define CATS_BMP_IMAGE_JPEG 4u
#define CATS_BMP_IMAGE_PNG 5u


#endif /* CATS_NATIVE_BMP_H_P6 */

#ifdef __cplusplus
}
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
