/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for tga; source includes preserved.
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_tga_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_tga_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_tga_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_tga_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: RLE 24/32 bit; has no magic number, select it by file name.
 */
#ifndef CATS_TGA_SINGLE_DISTRIBUTION_V961
#define CATS_TGA_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_tga.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats_tga.h — SDK-free ISO C99 TGA 24/32-bit BGR(A) encoder/decoder.
 * Supports true-color types 2 (uncompressed) and 10 (RLE), both image
 * origin bits, 24/32 bits, non-paletted. Input/output pixels are RGBA8,
 * memory row order top-to-bottom. Encoding supports exact size query with
 * dst=NULL and transactional capacity preflight. Decode verifies packets
 * before writing anything. No heap, no file I/O, no external SDK.
 */
#ifndef CATS_TGA_H
#define CATS_TGA_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_TGA_OK 0
#define CATS_TGA_INVALID (-1)
#define CATS_TGA_CAPACITY (-2)
static inline unsigned cats_tga__u16(const uint8_t*p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8u);
}
static inline void cats_tga__put16(uint8_t*p, unsigned v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8u);
}
static inline int cats_tga__rgba_same(const uint8_t*a, const uint8_t*b, unsigned bpp)
{
  return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] &&
         (bpp == 24u || a[3] == b[3]);
}
static inline const uint8_t *cats_tga__pixel(const uint8_t*rgba, size_t stride,
    unsigned w, size_t i)
{
  return rgba + (i / w) * stride + 4u * (i % w);
}
static inline int cats_tga__encode_pass(const uint8_t*rgba, size_t stride,
                                        unsigned w, unsigned h, unsigned bpp, unsigned rle, uint8_t*dst,
                                        size_t capacity, size_t*size)
{
  size_t total = (size_t)w * h, pos = 18u, i = 0u;
  unsigned pixel_bytes = bpp / 8u;
  if (!rle) {
    if (total > (SIZE_MAX - 18u) / pixel_bytes)return -1;
    pos = 18u+total * pixel_bytes;
    if (dst) {
      size_t t;
      if (capacity < pos)return -2;
      for (t = 0u; t < total; t++) {
        const uint8_t*p = cats_tga__pixel(rgba, stride, w, t);
        uint8_t*q = dst + 18u+t * pixel_bytes;
        q[0] = p[2];
        q[1] = p[1];
        q[2] = p[0];
        if (pixel_bytes == 4u)q[3] = p[3];
      }
    }
  } else while (i < total) {
      size_t count = 1u, j, chunk;
      int run = 0;
      const uint8_t *start = cats_tga__pixel(rgba, stride, w, i);
      while (i + count < total && count < 128u &&
             cats_tga__rgba_same(start, cats_tga__pixel(rgba, stride, w, i + count), bpp))count++;
      if (count >= 2u) {
        run = 1;
        chunk = count;
      } else {
        chunk = 1u;
        while (i + chunk < total && chunk < 128u) {
          const uint8_t*a = cats_tga__pixel(rgba, stride, w, i + chunk);
          if (i + chunk + 1u < total && cats_tga__rgba_same(a,
              cats_tga__pixel(rgba, stride, w, i + chunk + 1u), bpp))break;
          chunk++;
        }
      }
      if (pos >= SIZE_MAX || chunk > (SIZE_MAX - pos - 1u) / pixel_bytes)return -1;
      if (dst) {
        if (capacity < pos + 1u+pixel_bytes * (run ? 1u : chunk))return -2;
        dst[pos] = (uint8_t)((chunk - 1u) | (run ? 0x80u : 0u));
        for (j = 0u; j < (run ? 1u : chunk); j++) {
          const uint8_t*p = cats_tga__pixel(rgba, stride, w, i + j);
          uint8_t*q = dst + pos + 1u+j * pixel_bytes;
          q[0] = p[2];
          q[1] = p[1];
          q[2] = p[0];
          if (pixel_bytes == 4u)q[3] = p[3];
        }
      }
      pos += 1u+pixel_bytes * (run ? 1u : chunk);
      i += chunk;
    }
  *size = pos;
  return 0;
}
static inline int cats_tga_encode_rgba(const uint8_t *rgba, size_t stride,
                                       unsigned width, unsigned height, unsigned bpp, unsigned rle,
                                       uint8_t *dst, size_t capacity, size_t *written)
{
  size_t need, minimum;
  int rc;
  if (written) * written = 0u;
  if (!written || !rgba || !width || !height || width > 65535u || height > 65535u ||
      (bpp != 24u && bpp != 32u) || rle > 1u ||
      stride < (size_t)width * 4u ||
      (size_t)(height - 1u) > (SIZE_MAX - (size_t)width * 4u) / stride)return -1;
  minimum = (size_t)(height - 1u) * stride + (size_t)width * 4u;
  (void)minimum; /* caller provides valid backing storage for rows */
  rc = cats_tga__encode_pass(rgba, stride, width, height, bpp, rle, NULL, 0u, &need);
  if (rc)return rc;
  *written = need;
  if (!dst)return 0;
  if (capacity < need)return CATS_TGA_CAPACITY;
  /* Reject overlap to preserve input through the second pass. */
  {
    uintptr_t a = (uintptr_t)rgba, b = (uintptr_t)dst;
    if ((a <= b && b - a < minimum) || (b < a && a - b < need))return CATS_TGA_INVALID;
  }
  memset(dst, 0, 18u);
  dst[2] = rle ? 10u : 2u;
  cats_tga__put16(dst + 12u, width);
  cats_tga__put16(dst + 14u, height);
  dst[16] = (uint8_t)bpp;
  dst[17] = (uint8_t)(0x20u | (bpp == 32u ? 8u : 0u));
  return cats_tga__encode_pass(rgba, stride, width, height, bpp, rle, dst, capacity, &need);
}
/* First pass scans all RLE packets with no output. Second pass writes RGBA.
 * Capacity error and malformed streams cannot partially modify dst. */
static inline int cats_tga__decode_pass(const uint8_t*src, size_t bytes,
                                        size_t start, unsigned w, unsigned h, unsigned pixel_bytes, unsigned rle,
                                        unsigned flip_x, unsigned flip_y, uint8_t*dst, size_t stride)
{
  size_t i = 0u, pos = start, total = (size_t)w * h;
  while (i < total) {
    size_t count = 1u, payload;
    unsigned run = 0u;
    if (rle) {
      uint8_t tag;
      if (pos >= bytes)return CATS_TGA_INVALID;
      tag = src[pos++];
      run = !!(tag & 128u);
      count = (size_t)(tag & 127u) +1u;
    }
    if (count > total - i)return CATS_TGA_INVALID;
    if (count > (SIZE_MAX / pixel_bytes))return CATS_TGA_INVALID;
    payload = (run ? 1u : count) * pixel_bytes;
    if (payload > bytes - pos)return CATS_TGA_INVALID;
    if (dst) {
      size_t j;
      for (j = 0u; j < count; j++) {
        const uint8_t*p = src + pos + (run ? 0u : j * pixel_bytes);
        size_t index = i + j;
        unsigned x = (unsigned)(index % w), y = (unsigned)(index / w);
        if (flip_x)x = w - 1u-x;
        if (flip_y)y = h - 1u-y;
        {
          uint8_t*q = dst + (size_t)y * stride + 4u * x;
          q[0] = p[2];
          q[1] = p[1];
          q[2] = p[0];
          q[3] = pixel_bytes == 4u ? p[3] : 255u;
        }
      }
    }
    i += count;
    pos += payload;
  }
  return 0;
}
static inline int cats_tga_decode_rgba(const uint8_t*src, size_t bytes,
                                       uint8_t*dst, size_t stride, size_t capacity, unsigned*width, unsigned*height)
{
  unsigned w, h, bpp, flip_x, flip_y;
  size_t first, row, minsize;
  int rc;
  if (!src || bytes < 18u || !width || !height || src[1] != 0u ||
      (src[2] != 2u && src[2] != 10u) ||
      (src[16] != 24u && src[16] != 32u) || (src[17] & 0xc0u))return -1;
  /* Exactly 0 or 8 alpha bits in descriptor for basic true-color formats. */
  bpp = src[16];
  if ((src[17] & 15u) != (bpp == 32u ? 8u : 0u))return -1;
  w = cats_tga__u16(src + 12u);
  h = cats_tga__u16(src + 14u);
  if (!w || !h)return -1;
  first = 18u+src[0];
  if (first > bytes)return -1;
  row = (size_t)w * 4u;
  flip_x = (src[17] >> 4u) & 1u;
  flip_y = ((src[17] >> 5u) & 1u) ^ 1u;
  rc = cats_tga__decode_pass(src, bytes, first, w, h, bpp / 8u,
                             src[2] == 10u, flip_x, flip_y, NULL, 0u);
  if (rc)return rc;
  if (dst) {
    if (stride < row || (size_t)(h - 1u) > (SIZE_MAX - row) / stride)return -1;
    minsize = (size_t)(h - 1u) * stride + row;
    if (capacity < minsize)return CATS_TGA_CAPACITY;
    {
      uintptr_t a = (uintptr_t)src, b = (uintptr_t)dst;
      if ((a <= b && b - a < bytes) || (b < a && a - b < minsize))return -1;
    }
    rc = cats_tga__decode_pass(src, bytes, first, w, h, bpp / 8u,
                               src[2] == 10u, flip_x, flip_y, dst, stride);
    if (rc)return rc;
  }
  *width = w;
  *height = h;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif


/* v1753: standard TGA image types 1/2/3/9/10/11, native stored samples,
 * exact RGBA8 layout selection, optimal row-bounded RLE packets. */
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_TGA_MAX_V1753 ((size_t)128u*1024u*1024u)
typedef struct cats_tga_config_v1753 {
  unsigned width, height, type, depth, attribute_bits, origin, compression, footer;
  unsigned palette_first, palette_count, palette_depth, x_origin, y_origin;
  const uint8_t *palette,*id;
  size_t palette_bytes, id_bytes;
} cats_tga_config_v1753;
typedef struct cats_tga_info_v1753 {
  unsigned width, height, type, depth, attribute_bits, origin, compression, footer;
  unsigned palette_first, palette_count, palette_depth, x_origin, y_origin, attribute_type;
  size_t id_bytes, palette_offset, palette_bytes, image_offset, image_end;
} cats_tga_info_v1753;
static inline unsigned cats_tga__bytes_v1753(unsigned bits)
{
  return (bits + 7u) / 8u;
}
static inline int cats_tga__color_depth_v1753(unsigned d)
{
  return d == 15u || d == 16u || d == 24u || d == 32u;
}
static inline int cats_tga__shape_v1753(unsigned w, unsigned h, unsigned b, size_t *n)
{
  if (!w || !h || w > 65535u || h > 65535u || !b || (size_t)w * b > CATS_TGA_MAX_V1753 / h)return -1;
  *n = (size_t)w * h * b;
  return 0;
}
static inline int cats_tga__format_v1753(unsigned type, unsigned depth, unsigned attr, unsigned first, unsigned count, unsigned pd)
{
  if (type == 1u) {
    if ((depth != 8u && depth != 16u) || !count || count > 65535u || first > 65535u || count > 65536u-first ||
        (depth == 8u && first + count > 256u) || !cats_tga__color_depth_v1753(pd))return -1;
    return attr == 0u || (pd == 16u && attr == 1u) || (pd == 32u && attr == 8u) ? 0 : -1;
  }
  if (first || count || pd)return -1;
  if (type == 2u)return cats_tga__color_depth_v1753(depth) &&
                          (attr == 0u || (depth == 16u && attr == 1u) || (depth == 32u && attr == 8u)) ? 0 : -1;
  if (type == 3u)return (depth == 8u && attr == 0u) || (depth == 16u && attr == 8u) ? 0 : -1;
  return -1;
}
static inline uint32_t cats_tga__u32_v1753(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void cats_tga__put32_v1753(uint8_t *p, uint32_t x)
{
  p[0] = (uint8_t)x;
  p[1] = (uint8_t)(x >> 8);
  p[2] = (uint8_t)(x >> 16);
  p[3] = (uint8_t)(x >> 24);
}
static inline int cats_tga__index_v1753(const uint8_t *p, unsigned b, unsigned first, unsigned count)
{
  unsigned v = b == 1u ? p[0] : cats_tga__u16(p);
  return v >= first && v - first < count;
}
/* Exact minimum byte cost for a scanline: raw and repeated runs of 1..128.
 * A one-pixel repeat is equivalent in cost to a literal and is omitted. */
static inline size_t cats_tga__rle_row_v1753(const uint8_t *row, unsigned w, unsigned b, uint32_t *dp, uint8_t *choice, uint8_t *out)
{
  unsigned i = w;
  size_t pos = 0;
  dp[w] = 0;
  while (i) {
    unsigned j, m, run = 1;
    uint32_t best = UINT32_MAX;
    uint8_t tag = 0;
    --i;
    m = w - i < 128u ? w - i : 128u;
    while (run < m && !memcmp(row + (size_t)i * b, row + (size_t)(i + run) * b, b))run++;
    for (j = 1; j <= m; j++) {
      uint32_t cost = 1u+j * b + dp[i + j];
      if (cost <= best) {
        best = cost;
        tag = (uint8_t)(j - 1u);
      }
    }
    for (j = 2; j <= run; j++) {
      uint32_t cost = 1u+b + dp[i + j];
      if (cost <= best) {
        best = cost;
        tag = (uint8_t)(128u+j - 1u);
      }
    }
    dp[i] = best;
    choice[i] = tag;
  }
  if (!out)return dp[0];
  for (i = 0; i < w;) {
    unsigned tag = choice[i], n = (tag & 127u) +1u;
    size_t k = (size_t)((tag & 128u) ? 1u : n) * b;
    out[pos++] = (uint8_t)tag;
    memcpy(out + pos, row + (size_t)i * b, k);
    pos += k;
    i += n;
  }
  return pos;
}
static inline size_t cats_tga__rows_v1753(const cats_tga_config_v1753 *c, const uint8_t *pixels, size_t stride, unsigned b, unsigned rle, uint8_t *row, uint32_t *dp, uint8_t *choice, uint8_t *out)
{
  unsigned y, x;
  size_t pos = 0, rb = (size_t)c->width * b;
  for (y = 0; y < c->height; y++) {
    const uint8_t *p = pixels + (size_t)((c->origin & 2u) ? y : c->height - 1u-y) * stride;
    if (c->origin & 1u) {
      for (x = 0; x < c->width; x++)memcpy(row + (size_t)x * b, p + (size_t)(c->width - 1u-x) * b, b);
      p = row;
    }
    if (rle)pos += cats_tga__rle_row_v1753(p, c->width, b, dp, choice, out ? out + pos : NULL);
    else {
      if (out)memcpy(out + pos, p, rb);
      pos += rb;
    }
  }
  return pos;
}
/* Native input is top-down, left-to-right, TGA pixel bytes (BGR/BGRA,
 * LE packed 555/5551, G/GA, or LE 8/16-bit index). Palette is wire order.
 * origin=0 bottom-left,1 bottom-right,2 top-left,3 top-right.
 * compression=0 raw,1 RLE,2 compare; footer=0 none,1 signature,2 extension.
 * On failure no output variables are changed. Caller frees successful output. */
static inline int cats_tga_encode_extended_v1753(const cats_tga_config_v1753 *c, const uint8_t *pixels, size_t stride, size_t bytes, size_t max_bytes, uint8_t **out, size_t *written)
{
  static const char sig[18] = "TRUEVISION-XFILE.";
  unsigned b, rle, y, x;
  size_t raw, rb, pb, head, tail, body, n, pos;
  uint8_t *row = NULL,*choice = NULL,*file = NULL;
  uint32_t *dp = NULL;
  int rc = -1;
  if (!c || !pixels || !out || !written || c->compression > 2u || c->origin > 3u || c->footer > 2u || c->id_bytes > 255u ||
      (c->id_bytes && !c->id) || c->x_origin > 65535u || c->y_origin > 65535u ||
      cats_tga__format_v1753(c->type, c->depth, c->attribute_bits, c->palette_first, c->palette_count, c->palette_depth))return -1;
  b = cats_tga__bytes_v1753(c->depth);
  if (cats_tga__shape_v1753(c->width, c->height, b, &raw))return -1;
  rb = (size_t)c->width * b;
  if (stride < rb || (size_t)(c->height - 1u) > (SIZE_MAX - rb) / stride || bytes < (size_t)(c->height - 1u) * stride + rb)return -1;
  pb = (size_t)c->palette_count * cats_tga__bytes_v1753(c->palette_depth);
  if (c->palette_bytes != pb || (pb && !c->palette))return -1;
  if (c->type == 1u)for (y = 0; y < c->height; y++)for (x = 0; x < c->width; x++)if (!cats_tga__index_v1753(pixels+(size_t)y * stride+(size_t)x * b, b, c->palette_first, c->palette_count))return -1;
  head = 18u+c->id_bytes + pb;
  tail = c->footer == 2u ? 521u : c->footer ? 26u : 0u;
  if (!max_bytes || max_bytes > CATS_TGA_MAX_V1753)max_bytes = CATS_TGA_MAX_V1753;
  if (head + tail > max_bytes)return -2;
  if (c->origin & 1u) {
    row = (uint8_t*)malloc(rb);
    if (!row) {
      rc = -3;
      goto done;
    }
  }
  rle = c->compression != 0u;
  body = raw;
  if (rle) {
    dp = (uint32_t*)malloc(((size_t)c->width + 1u) * sizeof(*dp));
    choice = (uint8_t*)malloc(c->width);
    if (!dp || !choice) {
      rc = -3;
      goto done;
    }
    body = cats_tga__rows_v1753(c, pixels, stride, b, 1u, row, dp, choice, NULL);
    if (c->compression == 2u && body >= raw) {
      body = raw;
      rle = 0u;
    }
  }
  if (body > max_bytes - head - tail) {
    rc = -2;
    goto done;
  }
  n = head + body + tail;
  file = (uint8_t*)malloc(n);
  if (!file) {
    rc = -3;
    goto done;
  }
  memset(file, 0, 18u);
  file[0] = (uint8_t)c->id_bytes;
  file[1] = (uint8_t)(c->type == 1u);
  file[2] = (uint8_t)(c->type + 8u * rle);
  cats_tga__put16(file + 3, c->palette_first);
  cats_tga__put16(file + 5, c->palette_count);
  file[7] = (uint8_t)c->palette_depth;
  cats_tga__put16(file + 8, c->x_origin);
  cats_tga__put16(file + 10, c->y_origin);
  cats_tga__put16(file + 12, c->width);
  cats_tga__put16(file + 14, c->height);
  file[16] = (uint8_t)c->depth;
  file[17] = (uint8_t)(c->attribute_bits | (c->origin << 4));
  if (c->id_bytes)memcpy(file + 18, c->id, c->id_bytes);
  if (pb)memcpy(file + 18 + c->id_bytes, c->palette, pb);
  if (cats_tga__rows_v1753(c, pixels, stride, b, rle, row, dp, choice, file + head) != body)goto done;
  pos = head + body;
  if (c->footer) {
    memset(file + pos, 0, tail);
    if (c->footer == 2u) {
      cats_tga__put16(file + pos, 495u);
      memcpy(file + pos + 426, "cats-codec-lib", 14u);
      file[pos + 494] = (uint8_t)((c->attribute_bits || c->palette_depth == 32u) ? 3u : 0u);
      cats_tga__put32_v1753(file + pos + 495, (uint32_t)pos);
      pos += 495u;
    }
    memcpy(file + pos + 8, sig, sizeof(sig));
  }
  *out = file;
  *written = n;
  file = NULL;
  rc = 0;
done: free(file);
  free(row);
  free(dp);
  free(choice);
  return rc;
}
static inline uint8_t cats_tga__expand5_v1753(unsigned v)
{
  v &= 31u;
  return (uint8_t)((v << 3)|(v>>2));
}
static inline void cats_tga__rgba_v1753(const uint8_t *p, unsigned type, unsigned d, unsigned attr, unsigned at, uint8_t *q)
{
  unsigned alpha = attr;
  if (type == 3u) {
    q[0] = q[1] = q[2] = p[0];
    q[3] = (uint8_t)(d == 16u && alpha && at != 0u && at != 1u ? p[1] : 255u);
    return;
  }
  if (d <= 16u) {
    unsigned v = cats_tga__u16(p);
    q[0] = cats_tga__expand5_v1753(v >> 10);
    q[1] = cats_tga__expand5_v1753(v >> 5);
    q[2] = cats_tga__expand5_v1753(v);
    q[3] = (uint8_t)(d == 16u && alpha && at != 0u && at != 1u ? ((v & 32768u) ? 255u : 0u) : 255u);
  } else {
    q[0] = p[2];
    q[1] = p[1];
    q[2] = p[0];
    q[3] = (uint8_t)(d == 32u && alpha && at != 0u && at != 1u ? p[3] : 255u);
  }
}
/* Decode native storage or RGBA8 (mode 0=RGBA,1=native). Native output
 * preserves all sample bits and indices. RGBA expands RGB555 by replication;
 * 32-bit palette entries carry alpha unless extension says ignore. Extension
 * type 4 retains premultiplied sample values (reported, not unpremultiplied).
 * Missing footer is legal. RLE decoder accepts legacy cross-row packets.
 * If out==NULL, validate all packets without allocating pixel output. */
static inline int cats_tga_decode_extended_v1753(const uint8_t *src, size_t bytes, unsigned mode, size_t max_raw, uint8_t **out, size_t *written, cats_tga_info_v1753 *info)
{
  static const char sig[18] = "TRUEVISION-XFILE.";
  cats_tga_info_v1753 t;
  unsigned b, ob, pbd, pa;
  size_t pos, limit, n, idx = 0, total;
  uint8_t *dst = NULL;
  int rc = -1;
  if (!src || !written || mode > 1u || bytes < 18u || bytes > CATS_TGA_MAX_V1753)return -1;
  memset(&t, 0, sizeof(t));
  t.attribute_type = 255u;
  t.type = src[2];
  if (t.type >= 9u && t.type <= 11u) {
    t.compression = 1u;
    t.type -= 8u;
  }
  t.width = cats_tga__u16(src + 12);
  t.height = cats_tga__u16(src + 14);
  t.depth = src[16];
  t.attribute_bits = src[17] & 15u;
  t.origin = (src[17] >> 4) & 3u;
  t.palette_first = cats_tga__u16(src + 3);
  t.palette_count = cats_tga__u16(src + 5);
  t.palette_depth = src[7];
  t.x_origin = cats_tga__u16(src + 8);
  t.y_origin = cats_tga__u16(src + 10);
  t.id_bytes = src[0];
  if ((src[17] & 192u) || src[1] != (unsigned)(t.type == 1u) || cats_tga__format_v1753(t.type, t.depth, t.attribute_bits, t.palette_first, t.palette_count, t.palette_depth))return -1;
  b = cats_tga__bytes_v1753(t.depth);
  ob = mode ? b : 4u;
  pbd = cats_tga__bytes_v1753(t.palette_depth);
  if (cats_tga__shape_v1753(t.width, t.height, ob, &n))return -1;
  if (max_raw && n > max_raw)return -2;
  t.palette_offset = 18u+t.id_bytes;
  t.palette_bytes = (size_t)t.palette_count * pbd;
  t.image_offset = t.palette_offset + t.palette_bytes;
  pos = t.image_offset;
  limit = bytes;
  if (pos > limit)return -1;
  if (bytes >= 26u && !memcmp(src + bytes - 18u, sig, sizeof(sig))) {
    size_t e = cats_tga__u32_v1753(src + bytes - 26u), d = cats_tga__u32_v1753(src + bytes - 22u), f = bytes - 26u;
    t.footer = 1u;
    limit = f;
    if (pos > f)return -1;
    if (e) {
      size_t z;
      if (e < pos || e > f || f - e < 495u)return -1;
      z = cats_tga__u16(src + e);
      if (z < 495u || z > f - e)return -1;
      t.footer = 2u;
      t.attribute_type = src[e + 494];
      if (t.attribute_type > 4u)return -1;
      limit = e;
    }
    if (d) {
      if (d < pos || d >= f)return -1;
      if (d < limit)limit = d;
    }
  }
  if (out) {
    dst = (uint8_t*)malloc(n);
    if (!dst)return -3;
  }
  total = (size_t)t.width * t.height;
  pa = t.palette_depth == 32u ? 8u : t.attribute_bits;
  while (idx < total) {
    size_t cnt = 1, payload, j;
    unsigned run = 0;
    if (t.compression) {
      unsigned tag;
      if (pos >= limit)goto done;
      tag = src[pos++];
      run = tag >> 7;
      cnt = (tag & 127u) +1u;
    } else cnt = total - idx;
    if (cnt > total - idx)goto done;
    payload = (run ? 1u : cnt) * b;
    if (payload > limit - pos)goto done;
    for (j = 0; j < cnt; j++) {
      const uint8_t *p = src + pos + (run ? 0u : j * b);
      const uint8_t *color = p;
      if (t.type == 1u) {
        unsigned index;
        if (!cats_tga__index_v1753(p, b, t.palette_first, t.palette_count))goto done;
        index = b == 1u ? p[0] : cats_tga__u16(p);
        color = src + t.palette_offset + (size_t)(index - t.palette_first) * pbd;
      }
      if (dst) {
        size_t k = idx + j, x = k % t.width, y = k / t.width;
        uint8_t *q;
        if (t.origin & 1u)x = t.width - 1u-x;
        if (!(t.origin & 2u))y = t.height - 1u-y;
        q = dst + (y * t.width + x) * ob;
        if (mode)memcpy(q, p, b);
        else if (t.type == 1u)cats_tga__rgba_v1753(color, 2u, t.palette_depth, pa, t.attribute_type, q);
        else cats_tga__rgba_v1753(p, t.type, t.depth, t.attribute_bits, t.attribute_type, q);
      }
    }
    idx += cnt;
    pos += payload;
  }
  t.image_end = pos;
  if (out) {
    *out = dst;
    dst = NULL;
  }
  *written = n;
  if (info) * info = t;
  rc = 0;
done: free(dst);
  return rc;
}
static inline void cats_tga__consider_v1753(cats_tga_config_v1753 *c, const uint8_t *p, size_t n, size_t cap, uint8_t **best, size_t *best_n)
{
  uint8_t *f = NULL;
  size_t k = 0;
  if (!cats_tga_encode_extended_v1753(c, p, (size_t)c->width * cats_tga__bytes_v1753(c->depth), n, cap, &f, &k)) {
    if (!*best || k < *best_n) {
      free(*best);
      *best = f;
      *best_n = k;
      return;
    }
    free(f);
  }
}
/* Exact RGBA8 storage selection: opaque BGR24 or BGRA32, grayscale/GA,
 * optional <=256 exact colors (BGR24/BGRA32 map). Layout policy: 0 direct/gray,
 * 1 also exact palette, 2 truecolor only for broader reader compatibility.
 * No quantization, including
 * hidden RGB under alpha=0. Full-file byte comparison and row-bounded RLE. */
static inline int cats_tga_encode_rgba_auto_v1753(const uint8_t *rgba, size_t bytes, unsigned w, unsigned h, unsigned compression, unsigned layout_policy, unsigned footer, size_t max_bytes, uint8_t **out, size_t *written)
{
  cats_tga_config_v1753 c;
  size_t raw, total, i, best_n = 0;
  unsigned opaque = 1u, gray = 1u, colors = 0u;
  uint8_t *buf = NULL,*best = NULL, palette[1024];
  uint32_t keys[256];
  uint16_t hash[512];
  if (!rgba || !out || !written || compression > 2u || layout_policy > 2u || footer > 2u || cats_tga__shape_v1753(w, h, 4u, &raw) || bytes != raw)return -1;
  total = raw / 4u;
  buf = (uint8_t*)malloc(raw);
  if (!buf)return -3;
  for (i = 0; i < total; i++) {
    const uint8_t *p = rgba + i * 4u;
    if (p[3] != 255u)opaque = 0u;
    if (p[0] != p[1] || p[0] != p[2])gray = 0u;
  }
  memset(&c, 0, sizeof(c));
  c.width = w;
  c.height = h;
  c.type = 2u;
  c.depth = opaque ? 24u : 32u;
  c.attribute_bits = opaque ? 0u : 8u;
  c.origin = 2u;
  c.compression = compression;
  c.footer = footer;
  for (i = 0; i < total; i++) {
    const uint8_t *p = rgba + i * 4u;
    uint8_t *q = buf + i * (opaque ? 3u : 4u);
    q[0] = p[2];
    q[1] = p[1];
    q[2] = p[0];
    if (!opaque)q[3] = p[3];
  }
  cats_tga__consider_v1753(&c, buf, total * (opaque ? 3u : 4u), max_bytes, &best, &best_n);
  if (gray && layout_policy != 2u) {
    c.type = 3u;
    c.depth = opaque ? 8u : 16u;
    for (i = 0; i < total; i++) {
      buf[i * (opaque ? 1u : 2u)] = rgba[i * 4u];
      if (!opaque)buf[i * 2u+1u] = rgba[i * 4u+3u];
    }
    cats_tga__consider_v1753(&c, buf, total * (opaque ? 1u : 2u), max_bytes, &best, &best_n);
  }
  if (layout_policy == 1u) {
    memset(hash, 0, sizeof(hash));
    for (i = 0; i < total; i++) {
      const uint8_t *p = rgba + i * 4u;
      uint32_t key = cats_tga__u32_v1753(p);
      unsigned slot = (unsigned)((key * UINT32_C(2654435761)) >> 23), j;
      while (hash[slot] && keys[hash[slot] - 1u] != key)slot = (slot + 1u) & 511u;
      if (!hash[slot]) {
        uint8_t *q;
        if (colors == 256u)break;
        j = colors++;
        keys[j] = key;
        hash[slot] = (uint16_t)(j + 1u);
        q = palette + (size_t)j * (opaque ? 3u : 4u);
        q[0] = p[2];
        q[1] = p[1];
        q[2] = p[0];
        if (!opaque)q[3] = p[3];
      }
      buf[i] = (uint8_t)(hash[slot] - 1u);
    }
    if (i == total) {
      c.type = 1u;
      c.depth = 8u;
      c.palette_depth = opaque ? 24u : 32u;
      c.palette_count = colors;
      c.palette = palette;
      c.palette_bytes = (size_t)colors * (opaque ? 3u : 4u);
      cats_tga__consider_v1753(&c, buf, total, max_bytes, &best, &best_n);
    }
  }
  free(buf);
  if (!best)return -2;
  *out = best;
  *written = best_n;
  return 0;
}
#ifdef __cplusplus
}
#endif

#endif /* CATS_TGA_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_TGA_API_V1
#define CATS_TGA_API_V1

static inline int cats_tga_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  unsigned w, h, rw = 0, rh = 0;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 18) {
    return CATS_ERR_FORMAT;
  }
  w = src[12] | src[13] << 8;
  h = src[14] | src[15] << 8;
  rc = cats__image_alloc(out, w, h);
  if (rc) {
    return rc;
  }
  if (cats_tga_decode_rgba(src, n, out->rgba, (size_t)w * 4, (size_t)w * h * 4, &rw, &rh)) {
    cats_image_free(out);
    return CATS_ERR_DECODE;
  }
  return CATS_OK;
}
static inline int cats_tga_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  size_t cap, wr = 0;
  uint8_t *dst;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height) {
    return CATS_ERR_ARG;
  }
  cap = (size_t)in->width * in->height * 4 + 65536;
  dst = (uint8_t *)malloc(cap);
  if (!dst) {
    return CATS_ERR_NOMEM;
  }
  if (cats_tga_encode_rgba(in->rgba, (size_t)in->width * 4, in->width, in->height,
                           cats__has_alpha(in) ? 32 : 24, 1, dst, cap, &wr)) {
    free(dst);
    return CATS_ERR_ENCODE;
  }
  *out = dst;
  *out_n = wr;
  return CATS_OK;
}
#endif /* CATS_TGA_API_V1 */

/* ==== cats common API (end) ==== */
