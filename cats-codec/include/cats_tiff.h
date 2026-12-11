/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for tiff; source includes preserved.
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_tiff_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_tiff_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_tiff_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_tiff_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: uncompressed RGB/RGBA.
 */
#ifndef CATS_TIFF_SINGLE_DISTRIBUTION_V961
#define CATS_TIFF_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_tiff.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats_tiff.h — single-header baseline TIFF codec, ISO C99, SDK-free.
 * Encode/decode baseline uncompressed or PackBits TIFF 8-bit gray, RGB,
 * RGBA without libtiff. Decode multiple strips and both endian orders.
 * v1744 adds high-depth integer/IEEE float, LZW/Deflate, predictors and
 * multiple strips. v1745 adds tiles/planes/half; v1746 adds BigTIFF and pages.
 * No JPEG, palette or CMYK support.
 */
#ifndef CATS_TIFF_H
#define CATS_TIFF_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct cats_tiff_info {
  uint32_t width, height;
  unsigned channels;
  size_t output_bytes;
} cats_tiff_info;
static inline uint16_t cats_tiff__r16(const uint8_t*p, int be)
{
  return be ? (uint16_t)((unsigned)p[0] << 8 | p[1]) : (uint16_t)((unsigned)p[1] << 8 | p[0]);
}
static inline uint32_t cats_tiff__r32(const uint8_t*p, int be)
{
  return be ? ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3] :
         ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}
static inline void cats_tiff__w16(uint8_t*p, uint16_t x)
{
  p[0] = (uint8_t)x;
  p[1] = (uint8_t)(x >> 8);
}
static inline void cats_tiff__w32(uint8_t*p, uint32_t x)
{
  p[0] = (uint8_t)x;
  p[1] = (uint8_t)(x >> 8);
  p[2] = (uint8_t)(x >> 16);
  p[3] = (uint8_t)(x >> 24);
}
static inline void cats_tiff__entry(uint8_t*p, uint16_t tag, uint16_t type,
                                    uint32_t count, uint32_t value)
{
  cats_tiff__w16(p, tag);
  cats_tiff__w16(p + 2, type);
  cats_tiff__w32(p + 4, count);
  cats_tiff__w32(p + 8, value);
}

/* ---- inlined from cats_tiff_lzw_v956.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * TIFF Compression=5 / LZW (MSB-first, early code-width change).
 * 8-bit grayscale, RGB or RGBA, contiguous strips, no libtiff/zlib.
 * Dictionary capped at 4096 entries; no heap or source mutation.
 */
#ifndef CATS_TIFF_LZW_V956_H
#define CATS_TIFF_LZW_V956_H
/* Defined inside cats_tiff.h, after common little-endian TIFF writers. */
static inline int cats_tiff__lzw_code_v956(uint8_t *dst, size_t cap,
    size_t *bits, unsigned code, unsigned width)
{
  unsigned j;
  if (!bits || width < 9u || width > 12u || code >= (1u << width) ||
      *bits > (SIZE_MAX - width))return -1;
  for (j = 0u; j < width; j++) {
    size_t at = (*bits)++;
    unsigned shift = 7u-(unsigned)(at & 7u);
    if (dst) {
      if (at / 8u >= cap)return -1;
      if ((code >> (width - 1u-j)) & 1u)dst[at / 8u] |= (uint8_t)(1u << shift);
    }
  }
  return 0;
}
/* Return required bytes (out==NULL), or encode src rows without staging. */
static inline int cats_tiff__lzw_encode_v956(const uint8_t *src,
    size_t stride, size_t rowbytes, size_t rows, uint8_t *dst, size_t cap,
    size_t *used)
{
  int16_t hash[8192];
  uint16_t pref[4096];
  uint8_t tails[4096];
  size_t bits = 0u, index, total;
  unsigned width = 9u, next = 258u, current;
  if (used) * used = 0u;
  if (!used || !src || !rowbytes || !rows || rowbytes > SIZE_MAX / rows)return -1;
  total = rowbytes * rows;
  if (dst)memset(dst, 0, cap);
  memset(hash, 0xff, sizeof(hash));
  if (cats_tiff__lzw_code_v956(dst, cap, &bits, 256u, width))return -1;
  current = src[0];
  for (index = 1u; index < total; index++) {
    unsigned c = src[(index / rowbytes) * stride + index % rowbytes];
    size_t h = ((size_t)current * 257u+(size_t)c * 17u) & 8191u;
    while (hash[h] >= 0) {
      unsigned id = (unsigned)hash[h];
      if (pref[id] == current && tails[id] == c)break;
      h = (h + 1u) & 8191u;
    }
    if (hash[h] >= 0) {
      current = (unsigned)hash[h];
      continue;
    }
    if (cats_tiff__lzw_code_v956(dst, cap, &bits, current, width))return -1;
    if (next < 4096u) {
      pref[next] = (uint16_t)current;
      tails[next] = (uint8_t)c;
      hash[h] = (int16_t)next;
      next++;
      if (next == (1u << width) && width < 12u)width++;
    } else {
      if (cats_tiff__lzw_code_v956(dst, cap, &bits, 256u, width))return -1;
      memset(hash, 0xff, sizeof(hash));
      next = 258u;
      width = 9u;
    }
    current = c;
  }
  if (cats_tiff__lzw_code_v956(dst, cap, &bits, current, width))return -1;
  /* At EOI the decoder has caught up with the dictionary. */
  if (width < 12u && next == (1u << width) -1u)width++;
  if (cats_tiff__lzw_code_v956(dst, cap, &bits, 257u, width))return -1;
  *used = (bits + 7u) / 8u;
  return 0;
}
static inline int cats_tiff__lzw_decode_v956(const uint8_t*src, size_t n,
    uint8_t *dst, size_t output_bytes, size_t stride, size_t rowbytes, size_t first_row)
{
  uint16_t prefix[4096];
  uint8_t suffix[4096], stack[4096];
  size_t bit = 0u, produced = 0u;
  unsigned width = 9u, next = 258u, previous = 0u, have_prev = 0u, seen_end = 0u;
  if (!src || !rowbytes || !output_bytes)return -1;
  while (bit + width <= n * 8u) {
    unsigned code = 0u, j, first = 0u;
    size_t depth = 0u, k;
    for (j = 0u; j < width; j++) {
      size_t at = bit++;
      code = (code << 1u)|((src[at/8u]>>(7u-(at & 7u))) & 1u);
    }
    if (code == 256u) {
      width = 9u;
      next = 258u;
      have_prev = 0u;
      continue;
    }
    if (code == 257u) {
      seen_end = 1u;
      break;
    }
    if (code >= next && !(have_prev && code == next))return -1;
    if (code == next) {
      unsigned p = previous;
      if (!have_prev)return -1;
      while (p >= 256u) {
        if (p >= next || depth >= 4095u)return -1;
        stack[depth++] = suffix[p];
        p = prefix[p];
      }
      first = p;
      if (depth >= 4095u)return -1;
      stack[depth++] = (uint8_t)first;
      /* Current phrase is previous phrase + its first byte.
       * Stack stores bytes in reverse order for the final pop. */
      for (k = depth; k > 0u; k--)stack[k] = stack[k - 1u];
      stack[0] = (uint8_t)first;
      depth++;

    } else {
      unsigned p = code;
      while (p >= 256u) {
        if (p >= next || depth >= 4095u)return -1;
        stack[depth++] = suffix[p];
        p = prefix[p];
      }
      first = p;
      stack[depth++] = (uint8_t)first;
    }
    if (depth > output_bytes - produced)return -1;
    for (k = 0u; k < depth; k++) {
      uint8_t v = stack[depth - 1u-k];
      size_t pos = produced + k;
      if (dst)dst[(first_row + pos / rowbytes) * stride + pos % rowbytes] = v;
    }
    produced += depth;
    if (have_prev && next < 4096u) {
      prefix[next] = (uint16_t)previous;
      suffix[next] = (uint8_t)first;
      next++;
      if (next == (1u << width) -1u && width < 12u)width++;
    }
    previous = code;
    have_prev = 1u;
  }
  return seen_end && produced == output_bytes ? 0 : -1;
}
#endif


/* ---- end cats_tiff_lzw_v956.h ---- */

/* On success reports exact bytes. The source may have row padding.
 * Failure resets *written to 0 and never changes dst when preflight fails. */
static inline int cats_tiff_encode(const uint8_t*src, size_t src_capacity,
                                   uint32_t width, uint32_t height, unsigned channels, size_t stride,
                                   uint8_t*dst, size_t capacity, size_t*written)
{
  size_t row, raw, ifd, bits, pix, total, i, tag = 0;
  unsigned n;
  if (written) * written = 0;
  if (!written || !src || !dst || !width || !height || width > 65535u || height > 65535u ||
      (channels != 1u && channels != 3u && channels != 4u) ||
      width > SIZE_MAX / channels)return -1;
  row = (size_t)width * channels;
  if (stride < row || height - 1u > (SIZE_MAX - row) / stride)return -1;
  if (src_capacity < (size_t)(height - 1u) * stride + row || height > SIZE_MAX / row)return -1;
  raw = (size_t)height * row;
  n = (channels == 4u) ? 11u : 10u;
  ifd = 8u+2u+(size_t)n * 12u+4u;
  bits = channels == 1u ? 0u : ifd;
  pix = (ifd + (channels == 1u ? 0u : (size_t)channels * 2u) +3u) & ~(size_t)3u;
  if (raw > SIZE_MAX - pix)return -1;
  total = pix + raw;
  if (total > capacity || total > UINT32_MAX)return -1;
  memset(dst, 0, pix);
  dst[0] = 'I';
  dst[1] = 'I';
  cats_tiff__w16(dst + 2, 42u);
  cats_tiff__w32(dst + 4, 8u);
  cats_tiff__w16(dst + 8, (uint16_t)n);
#define CATS_TIFF__ADD(TAG,TYP,CNT,VAL) do { \
  cats_tiff__entry(dst+10u+12u*tag,(TAG),(TYP),(CNT),(VAL));tag++; \
 } while(0)
  CATS_TIFF__ADD(256u, 4u, 1u, width);
  CATS_TIFF__ADD(257u, 4u, 1u, height);
  CATS_TIFF__ADD(258u, 3u, channels, channels == 1u ? 8u : (uint32_t)bits);
  CATS_TIFF__ADD(259u, 3u, 1u, 1u);
  CATS_TIFF__ADD(262u, 3u, 1u, channels == 1u ? 1u : 2u);
  CATS_TIFF__ADD(273u, 4u, 1u, (uint32_t)pix);
  CATS_TIFF__ADD(277u, 3u, 1u, channels);
  CATS_TIFF__ADD(278u, 4u, 1u, height);
  CATS_TIFF__ADD(279u, 4u, 1u, (uint32_t)raw);
  CATS_TIFF__ADD(284u, 3u, 1u, 1u);
  if (channels == 4u)CATS_TIFF__ADD(338u, 3u, 1u, 2u);
#undef CATS_TIFF__ADD
  if (tag != (size_t)n)return -1;
  if (channels > 1u)for (i = 0u; i < channels; i++)cats_tiff__w16(dst + bits + i * 2u, 8u);
  for (i = 0u; i < height; i++)memcpy(dst + pix + i * row, src + i * stride, row);
  *written = total;
  return 0;
}
/* TIFF PackBits RLE: a negative control repeats one byte, a nonnegative
 * control copies literal bytes, and 0x80 is a NOP. Decode a whole strip
 * into its row-strided destination, preflight-safe with dst==NULL. */
static inline int cats_tiff__packbits_strip_v955(const uint8_t *src,
    size_t length, uint8_t *dst, size_t raw_bytes, size_t stride, size_t rowbytes,
    size_t first_row)
{
  size_t at = 0u, produced = 0u;
  if (!src || !rowbytes)return -1;
  while (at < length) {
    uint8_t c = src[at++];
    size_t n, i;
    if (c == 128u)continue;
    if (c <= 127u) {
      n = (size_t)c + 1u;
      if (n > length - at || n > raw_bytes - produced)return -1;
      if (dst)for (i = 0u; i < n; i++) {
          size_t p = produced + i;
          dst[(first_row + p / rowbytes)*stride + p % rowbytes] = src[at + i];
        }
      at += n;
    } else {
      n = 257u-(size_t)c;
      if (at >= length || n > raw_bytes - produced)return -1;
      if (dst)for (i = 0u; i < n; i++) {
          size_t p = produced + i;
          dst[(first_row + p / rowbytes)*stride + p % rowbytes] = src[at];
        }
      at++;
    }
    produced += n;
  }
  return produced == raw_bytes ? 0 : -1;
}
/* PackBits encoder: deterministic row-scoped RLE. If dst==NULL, reports
 * required bytes and does not modify input. */
static inline int cats_tiff__packbits_row_v955(const uint8_t*src, size_t bytes,
    uint8_t*dst, size_t capacity, size_t*produced)
{
  size_t i = 0u, at = 0u;
  if (!src || !produced)return -1;
  while (i < bytes) {
    size_t run = 1u, j;
    while (i + run < bytes && run < 128u && src[i + run] == src[i])run++;
    if (run >= 3u) {
      if (dst) {
        if (at > capacity || capacity - at < 2u)return -1;
        dst[at] = (uint8_t)(257u-run);
        dst[at + 1u] = src[i];
      }
      if (at > SIZE_MAX - 2u)return -1;
      at += 2u;
      i += run;
    } else {
      size_t begin = i;
      while (i < bytes && i - begin < 128u) {
        run = 1u;
        while (i + run < bytes && run < 128u && src[i + run] == src[i])run++;
        if (run >= 3u)break;
        j = run;
        if (j > 128u-(i - begin))j = 128u-(i - begin);
        i += j;
      }
      if (dst) {
        if (at > capacity || capacity - at < 1u+i - begin)return -1;
        dst[at] = (uint8_t)(i - begin - 1u);
        memcpy(dst + at + 1u, src + begin, i - begin);
      }
      if (at > SIZE_MAX - (1u+i - begin))return -1;
      at += 1u+i - begin;
    }
  }
  *produced = at;
  return 0;
}
static inline int cats_tiff_encode_packbits_v955(const uint8_t *src, size_t src_capacity,
    uint32_t width, uint32_t height, unsigned channels, size_t stride,
    uint8_t *dst, size_t capacity, size_t *written)
{
  size_t row, ifd, bits, pix, compressed = 0u, total, i, tag = 0u;
  unsigned n;
  if (written) * written = 0u;
  if (!src || !written || !width || !height || width > 65535u || height > 65535u ||
      (channels != 1u && channels != 3u && channels != 4u) ||
      width > SIZE_MAX / channels)return -1;
  row = (size_t)width * channels;
  if (stride < row || (height - 1u) > (SIZE_MAX - row) / stride ||
      src_capacity < (size_t)(height - 1u) * stride + row)return -1;
  for (i = 0; i < height; i++) {
    size_t need = 0;
    if (cats_tiff__packbits_row_v955(src + i * stride, row, NULL, 0u, &need) ||
        need > UINT32_MAX - compressed)return -1;
    compressed += need;
  }
  n = channels == 4u ? 11u : 10u;
  ifd = 8u+2u+(size_t)n * 12u+4u;
  bits = channels == 1u ? 0u : ifd;
  pix = (ifd + (channels == 1u ? 0u : (size_t)channels * 2u) +3u) & ~(size_t)3u;
  if (compressed > UINT32_MAX - pix || compressed > SIZE_MAX - pix)return -1;
  total = pix + compressed;
  if (!dst) {
    *written = total;
    return 0;
  }
  if (total > capacity)return -2;
  {
    uintptr_t a = (uintptr_t)src, b = (uintptr_t)dst;
    size_t source_used = (size_t)(height - 1u) * stride + row;
    if ((a <= b && b - a < source_used) || (b < a && a - b < total))return -1;
  }
  memset(dst, 0, pix);
  dst[0] = 'I';
  dst[1] = 'I';
  cats_tiff__w16(dst + 2, 42u);
  cats_tiff__w32(dst + 4, 8u);
  cats_tiff__w16(dst + 8, (uint16_t)n);
#define CATS_TIFF__PBADD(TAG,TYP,CNT,VAL) do { \
  cats_tiff__entry(dst+10u+12u*tag,(TAG),(TYP),(CNT),(VAL));tag++; \
 } while(0)
  CATS_TIFF__PBADD(256u, 4u, 1u, width);
  CATS_TIFF__PBADD(257u, 4u, 1u, height);
  CATS_TIFF__PBADD(258u, 3u, channels, channels == 1u ? 8u : (uint32_t)bits);
  CATS_TIFF__PBADD(259u, 3u, 1u, 32773u);
  CATS_TIFF__PBADD(262u, 3u, 1u, channels == 1u ? 1u : 2u);
  CATS_TIFF__PBADD(273u, 4u, 1u, (uint32_t)pix);
  CATS_TIFF__PBADD(277u, 3u, 1u, channels);
  CATS_TIFF__PBADD(278u, 4u, 1u, height);
  CATS_TIFF__PBADD(279u, 4u, 1u, (uint32_t)compressed);
  CATS_TIFF__PBADD(284u, 3u, 1u, 1u);
  if (channels == 4u)CATS_TIFF__PBADD(338u, 3u, 1u, 2u);
#undef CATS_TIFF__PBADD
  if (tag != (size_t)n)return -1;
  if (channels > 1u)for (i = 0u; i < channels; i++)cats_tiff__w16(dst + bits + i * 2u, 8u);
  {
    size_t at = pix;
    for (i = 0; i < height; i++) {
      size_t used = 0;
      if (cats_tiff__packbits_row_v955(src + i * stride, row, dst + at, total - at, &used))return -1;
      at += used;
    }
    if (at != total)return -1;
  }
  *written = total;
  return 0;
}

/* Native TIFF LZW encoder, one strip; compatible with TIFF early-change. */
static inline int cats_tiff_encode_lzw_v956(const uint8_t *src, size_t src_capacity,
    uint32_t width, uint32_t height, unsigned channels, size_t stride,
    uint8_t *dst, size_t capacity, size_t *written)
{
  size_t row, ifd, bits, pix, compressed = 0u, total, i, tag = 0u;
  unsigned n;
  if (written) * written = 0u;
  if (!src || !written || !width || !height || width > 65535u || height > 65535u ||
      (channels != 1u && channels != 3u && channels != 4u) ||
      width > SIZE_MAX / channels)return -1;
  row = (size_t)width * channels;
  if (stride < row || (height - 1u) > (SIZE_MAX - row) / stride ||
      src_capacity < (size_t)(height - 1u) * stride + row)return -1;
  if (cats_tiff__lzw_encode_v956(src, stride, row, height, NULL, 0u, &compressed))return -1;
  n = channels == 4u ? 11u : 10u;
  ifd = 8u+2u+(size_t)n * 12u+4u;
  bits = channels == 1u ? 0u : ifd;
  pix = (ifd + (channels == 1u ? 0u : (size_t)channels * 2u) +3u) & ~(size_t)3u;
  if (compressed > UINT32_MAX - pix || compressed > SIZE_MAX - pix)return -1;
  total = pix + compressed;
  if (!dst) {
    *written = total;
    return 0;
  }
  if (total > capacity)return -2;
  {
    uintptr_t a = (uintptr_t)src, b = (uintptr_t)dst;
    size_t source_used = (size_t)(height - 1u) * stride + row;
    if ((a <= b && b - a < source_used) || (b < a && a - b < total))return -1;
  }
  memset(dst, 0, pix);
  dst[0] = 'I';
  dst[1] = 'I';
  cats_tiff__w16(dst + 2, 42u);
  cats_tiff__w32(dst + 4, 8u);
  cats_tiff__w16(dst + 8, (uint16_t)n);
#define CATS_TIFF__PBADD(TAG,TYP,CNT,VAL) do { \
  cats_tiff__entry(dst+10u+12u*tag,(TAG),(TYP),(CNT),(VAL));tag++; \
 } while(0)
  CATS_TIFF__PBADD(256u, 4u, 1u, width);
  CATS_TIFF__PBADD(257u, 4u, 1u, height);
  CATS_TIFF__PBADD(258u, 3u, channels, channels == 1u ? 8u : (uint32_t)bits);
  CATS_TIFF__PBADD(259u, 3u, 1u, 5u);
  CATS_TIFF__PBADD(262u, 3u, 1u, channels == 1u ? 1u : 2u);
  CATS_TIFF__PBADD(273u, 4u, 1u, (uint32_t)pix);
  CATS_TIFF__PBADD(277u, 3u, 1u, channels);
  CATS_TIFF__PBADD(278u, 4u, 1u, height);
  CATS_TIFF__PBADD(279u, 4u, 1u, (uint32_t)compressed);
  CATS_TIFF__PBADD(284u, 3u, 1u, 1u);
  if (channels == 4u)CATS_TIFF__PBADD(338u, 3u, 1u, 2u);
#undef CATS_TIFF__PBADD
  if (tag != (size_t)n)return -1;
  if (channels > 1u)for (i = 0u; i < channels; i++)cats_tiff__w16(dst + bits + i * 2u, 8u);
  {
    size_t used = 0u;
    if (cats_tiff__lzw_encode_v956(src, stride, row, height,
                                   dst + pix, compressed, &used) || used != compressed)return -1;
  }

  *written = total;
  return 0;
}


typedef struct cats_tiff__tag {
  uint16_t type;
  uint32_t count, value;
  size_t where;
} cats_tiff__tag;
static inline int cats_tiff__get_scalar(const uint8_t*src, size_t bytes, int be,
                                        cats_tiff__tag tag, uint32_t*value)
{
  if (tag.count != 1u || !value)return -1;
  if (tag.type == 3u) {
    if (tag.where > bytes || 12u > bytes - tag.where)return -1;
    *value = cats_tiff__r16(src + tag.where + 8u, be);
    return 0;
  }
  if (tag.type == 4u) {
    *value = tag.value;
    return 0;
  }
  return -1;
}
static inline int cats_tiff__array32(const uint8_t *src, size_t bytes, int be,
                                     cats_tiff__tag tag, uint32_t index, uint32_t*value)
{
  size_t off, sz;
  uint32_t count = tag.count;
  if (!value || index >= count || (tag.type != 3u && tag.type != 4u))return -1;
  sz = tag.type == 3u ? 2u : 4u;
  if (count <= 4u / sz)off = tag.where + 8u+(size_t)index * sz;
  else {
    off = tag.value;
    if (index > (SIZE_MAX - off) / sz)return -1;
    off += (size_t)index * sz;
  }
  if (off > bytes || sz > bytes - off)return -1;
  *value = sz == 2u ? cats_tiff__r16(src + off, be) : cats_tiff__r32(src + off, be);
  return 0;
}
/* Caller owns output buffer, which may include row padding; no allocation.
 * Invalid/truncated files are rejected before writing any pixel output. */
#ifndef CATS_NATIVE_RFC1950_CORE_V1744
#define CATS_NATIVE_RFC1950_CORE_V1744
/* Embedded native RFC1950/1951 core from cats_png.h (same project, MPL-2.0).
 * Kept here for standalone HDR header; no runtime zlib or PNG header needed. */
static inline uint32_t cats_exr_z__u32(const uint8_t*p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline void cats_exr_z__put32(uint8_t*p, uint32_t x)
{
  p[0] = (uint8_t)(x >> 24);
  p[1] = (uint8_t)(x >> 16);
  p[2] = (uint8_t)(x >> 8);
  p[3] = (uint8_t)x;
}
typedef struct cats_exr_z__bit {
  const uint8_t*p;
  size_t bytes, bit;
} cats_exr_z__bit;
static inline int cats_exr_z__get(cats_exr_z__bit*b, unsigned n, uint32_t*out)
{
  uint32_t v = 0;
  unsigned j;
  if (n > 24 || b->bit > b->bytes * 8 || n > b->bytes * 8 - b->bit)return 0;
  for (j = 0; j < n; j++)v |= ((uint32_t)((b->p[(b->bit + j) >> 3] >> ((b->bit + j) & 7)) & 1u)) << j;
  b->bit += n;
  *out = v;
  return 1;
}
typedef struct cats_exr_z__node {
  int16_t child[2], symbol;
} cats_exr_z__node;
typedef struct cats_exr_z__huff {
  cats_exr_z__node node[576];
  uint16_t fast[512];
  unsigned used;
} cats_exr_z__huff;
static inline void cats_exr_z__hinit(cats_exr_z__huff*h)
{
  h->used = 1;
  h->node[0].child[0] = h->node[0].child[1] = h->node[0].symbol = -1;
  memset(h->fast, 0, sizeof(h->fast));
}
static inline int cats_exr_z__hbuild(cats_exr_z__huff*h, const uint8_t*lens, unsigned count)
{
  unsigned sizes[16] = {0}, next[16] = {0}, i, k, c, max = 0;
  int left = 1;
  if (count > 288)return 0;
  cats_exr_z__hinit(h);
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
static inline int cats_exr_z__hread(cats_exr_z__bit*b, const cats_exr_z__huff*h, unsigned *v)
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
    if (!cats_exr_z__get(b, 1, &bit))return 0;
    at = h->node[at].child[bit];
    if (at < 0)return 0;
  }
  return 0;
}
static inline uint32_t cats_exr_z__adler(const uint8_t*p, size_t n)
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
static inline int cats_exr_z__inflate(const uint8_t*src, size_t sn, uint8_t*dst, size_t cap)
{
  static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  static const uint16_t lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const uint8_t le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const uint16_t db[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static const uint8_t de[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  cats_exr_z__bit b;
  cats_exr_z__huff lit, dist, code;
  size_t n = 0;
  uint32_t tmp, final = 0;
  if (sn < 6 || sn - 6 > SIZE_MAX / 8 || src[0] % 16 != 8 || (src[0] >> 4) > 7 || (((unsigned)src[0] << 8) | src[1]) % 31 || src[1] & 32)return (-1);
  b.p = src + 2;
  b.bytes = sn - 6;
  b.bit = 0;
  while (!final) {
    unsigned typ, sym;
    if (!cats_exr_z__get(&b, 1, &final) || !cats_exr_z__get(&b, 2, &tmp))return (-1);
    typ = (unsigned)tmp;
    if (typ == 0) {
      unsigned len, nlen;
      b.bit = (b.bit + 7u) & ~(size_t)7u;
      if (!cats_exr_z__get(&b, 16, &tmp))return (-1);
      len = (unsigned)tmp;
      if (!cats_exr_z__get(&b, 16, &tmp))return (-1);
      nlen = (unsigned)tmp;
      if (((len ^ nlen) & 65535u) != 65535u || len > cap - n)return (-1);
      while (len--) {
        if (!cats_exr_z__get(&b, 8, &tmp))return (-1);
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
        if (!cats_exr_z__get(&b, 5, &tmp))return (-1);
        hlit = (unsigned)tmp + 257;
        if (!cats_exr_z__get(&b, 5, &tmp))return (-1);
        hdist = (unsigned)tmp + 1;
        if (!cats_exr_z__get(&b, 4, &tmp))return (-1);
        hclen = (unsigned)tmp + 4;
        if (hlit > 286 || hdist > 32)return (-1);
        for (i = 0; i < hclen; i++) {
          if (!cats_exr_z__get(&b, 3, &tmp))return (-1);
          cl[order[i]] = (uint8_t)tmp;
        }
        if (!cats_exr_z__hbuild(&code, cl, 19))return (-1);
        while (j < hlit + hdist) {
          unsigned sym2, count, value;
          if (!cats_exr_z__hread(&b, &code, &sym2))return (-1);
          if (sym2 <= 15) {
            all[j++] = (uint8_t)sym2;
            continue;
          }
          if (sym2 == 16) {
            if (j == 0 || !cats_exr_z__get(&b, 2, &tmp))return (-1);
            count = (unsigned)tmp + 3;
            value = all[j - 1];
          } else if (sym2 == 17) {
            if (!cats_exr_z__get(&b, 3, &tmp))return (-1);
            count = (unsigned)tmp + 3;
            value = 0;
          } else if (sym2 == 18) {
            if (!cats_exr_z__get(&b, 7, &tmp))return (-1);
            count = (unsigned)tmp + 11;
            value = 0;
          } else return (-1);
          if (count > hlit + hdist - j)return (-1);
          while (count--)all[j++] = (uint8_t)value;
        }
        memcpy(ls, all, hlit);
        memcpy(ds, all + hlit, hdist);
      }
      if (!ls[256] || !cats_exr_z__hbuild(&lit, ls, hlit) || !cats_exr_z__hbuild(&dist, ds, hdist))return (-1);
      for (;;) {
        if (!cats_exr_z__hread(&b, &lit, &sym))return (-1);
        if (sym < 256) {
          if (n >= cap)return (-1);
          dst[n++] = (uint8_t)sym;
        } else if (sym == 256)break;
        else {
          unsigned len, dis, j, symd;
          uint32_t ext;
          if (sym < 257 || sym > 285)return (-1);
          sym -= 257;
          len = lb[sym];
          if (le[sym]) {
            if (!cats_exr_z__get(&b, le[sym], &ext))return (-1);
            len += ext;
          }
          if (!cats_exr_z__hread(&b, &dist, &symd) || symd >= 30)return (-1);
          dis = db[symd];
          if (de[symd]) {
            if (!cats_exr_z__get(&b, de[symd], &ext))return (-1);
            dis += ext;
          }
          if (dis > n || len > cap - n)return (-1);
          for (j = 0; j < len; j++) {
            dst[n] = dst[n - dis];
            n++;
          }
        }
      }
    } else return (-1);
  }
  if (n != cap || cats_exr_z__adler(dst, n) != cats_exr_z__u32(src + sn - 4))return (-1);
  /* ensure deflate stream doesn't trail extra unconsumed bytes */
  if (((b.bit + 7u) / 8u) != b.bytes)return (-1);
  return 0;
}
typedef struct cats_exr_z__bw {
  uint8_t *p;
  size_t n, cap;
  uint64_t bits;
  unsigned pending;
} cats_exr_z__bw;
static inline int cats_exr_z__bw_write(cats_exr_z__bw*w, unsigned value, unsigned count)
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
static inline unsigned cats_exr_z__reverse(unsigned c, unsigned len)
{
  unsigned r = 0, i;
  for (i = 0; i < len; i++) {
    r = (r << 1) | (c & 1u);
    c >>= 1;
  }
  return r;
}
static inline int cats_exr_z__lit(cats_exr_z__bw*w, unsigned s)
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
  return cats_exr_z__bw_write(w, cats_exr_z__reverse(code, n), n);
}
static inline int cats_exr_z__match(cats_exr_z__bw*w, unsigned length, unsigned distance)
{
  static const uint16_t lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const uint8_t le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const uint16_t db[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  static const uint8_t de[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
  unsigned l = 0, d = 0;
  if (length < 3 || length > 258 || distance < 1 || distance > 32768)return 0;
  while (l < 28u && length >= lb[l + 1u])l++;
  while (d < 29u && distance >= db[d + 1u])d++;
  return cats_exr_z__lit(w, 257u+l) &&
         cats_exr_z__bw_write(w, length - lb[l], le[l]) &&
         cats_exr_z__bw_write(w, cats_exr_z__reverse(d, 5u), 5u) &&
         cats_exr_z__bw_write(w, distance - db[d], de[d]);
}
static inline unsigned cats_exr_z__hash3(const uint8_t*p)
{
  return ((unsigned)p[0] * 251u+(unsigned)p[1] * 139u+(unsigned)p[2] * 317u) & 32767u;
}
static inline int cats_exr_z__deflate_fixed(const uint8_t*raw, size_t n, uint8_t*out, size_t cap,
    int32_t *last, size_t hash_count, size_t *used)
{
  cats_exr_z__bw w;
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
  if (!cats_exr_z__bw_write(&w, 3u, 3u))return 0; /* BFINAL=1 BTYPE=fixed */
  for (i = 0; i < n;) {
    size_t best = 0, j;
    unsigned dist = 0;
    if (n - i >= 3) {
      unsigned hash = cats_exr_z__hash3(raw + i);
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
      if (!cats_exr_z__match(&w, (unsigned)best, dist))return 0;
      for (j = 1; j < best; j++)if (n - i - j >= 3) {
          last[cats_exr_z__hash3(raw + i + j)] = (int32_t)(i + j);
        }
      i += best;
    } else {
      if (!cats_exr_z__lit(&w, raw[i]))return 0;
      i++;
    }
  }
  if (!cats_exr_z__lit(&w, 256u))return 0;
  if (w.pending) {
    if (w.n >= cap)return 0;
    out[w.n++] = (uint8_t)w.bits;
  }
  if (cap - w.n < 4u)return 0;
  cats_exr_z__put32(out + w.n, (b << 16) | a);
  w.n += 4u;
  *used = w.n;
  return 1;
}

#endif /* CATS_NATIVE_RFC1950_CORE_V1744 */
/* Deflate strip (compression 8 / 32946) with optional horizontal predictor (tag 317 = 2, 8-bit samples). */
static inline int cats_tiff__deflate_strip(const uint8_t*src, size_t length, uint8_t*dst, size_t required,
    size_t stride, size_t rowbytes, uint32_t first_row, unsigned channels, unsigned predictor)
{
  uint8_t*tmp = (uint8_t*)malloc(required + 16u);
  size_t k, x, rows = rowbytes ? required / rowbytes : 0;
  if (!tmp)return -1;
  if (cats_exr_z__inflate(src, length, tmp, required)) {
    free(tmp);
    return -1;
  }
  if (predictor == 2u)for (k = 0; k < rows; k++)
      for (x = channels; x < rowbytes; x++)tmp[k * rowbytes + x] = (uint8_t)(tmp[k * rowbytes + x] + tmp[k * rowbytes + x - channels]);
  if (dst)for (k = 0; k < rows; k++)memcpy(dst + (size_t)(first_row + k) * stride, tmp + k * rowbytes, rowbytes);
  free(tmp);
  return 0;
}
static inline int cats_tiff_decode(const uint8_t *src, size_t bytes,
                                   uint8_t*dst, size_t dst_capacity, size_t stride, cats_tiff_info*info)
{
  cats_tiff__tag tags[339];
  uint32_t values[12] = {0}, ifdoff, entry_count;
  size_t entryoff;
  uint32_t width, height, channels, photometric, compression, planar, predictor, rows_per_strip;
  uint32_t strips_expected, strip_count, rowbytes, strip_i, i;
  size_t output_bytes;
  int be;
  unsigned found[339] = {0};
  if (info)memset(info, 0, sizeof(*info));
  if (!src || !info || bytes < 8u || !dst)return -1;
  if (src[0] == 'I' && src[1] == 'I')be = 0;
  else if (src[0] == 'M' && src[1] == 'M')be = 1;
  else return -1;
  if (cats_tiff__r16(src + 2, be) != 42u)return -1;
  ifdoff = cats_tiff__r32(src + 4, be);
  if (ifdoff > bytes || bytes - ifdoff < 2u)return -1;
  entry_count = cats_tiff__r16(src + ifdoff, be);
  if (entry_count > 1024u || entry_count > (bytes - ifdoff - 2u) / 12u ||
      4u > bytes - ifdoff - 2u-(size_t)entry_count * 12u)return -1;
  memset(tags, 0, sizeof(tags));
  for (i = 0u; i < entry_count; i++) {
    uint32_t name;
    entryoff = ifdoff + 2u+i * 12u;
    name = cats_tiff__r16(src + entryoff, be);
    if (name < 339u) {
      if (found[name])return -1;
      found[name] = 1u;
      tags[name].where = entryoff;
      tags[name].type = cats_tiff__r16(src + entryoff + 2u, be);
      tags[name].count = cats_tiff__r32(src + entryoff + 4u, be);
      tags[name].value = cats_tiff__r32(src + entryoff + 8u, be);
    }
  }
  if (!found[256] || !found[257] || !found[258] || !found[259] ||
      !found[262] || !found[273] || !found[277] || !found[278] ||
      !found[279])return -1;
  if (cats_tiff__get_scalar(src, bytes, be, tags[256], &width) ||
      cats_tiff__get_scalar(src, bytes, be, tags[257], &height) ||
      cats_tiff__get_scalar(src, bytes, be, tags[277], &channels) ||
      cats_tiff__get_scalar(src, bytes, be, tags[259], &compression) ||
      cats_tiff__get_scalar(src, bytes, be, tags[262], &photometric) ||
      cats_tiff__get_scalar(src, bytes, be, tags[278], &rows_per_strip))return -1;
  /* PlanarConfiguration (284) is optional; the TIFF default is 1 (chunky). */
  planar = 1u;
  predictor = 1u;
  if (found[317] && cats_tiff__get_scalar(src, bytes, be, tags[317], &predictor))return -1;
  if (predictor != 1u && predictor != 2u)return -1;
  if (found[284] && cats_tiff__get_scalar(src, bytes, be, tags[284], &planar))return -1;
  if (!width || !height || width > 65535u || height > 65535u ||
      (channels != 1u && channels != 3u && channels != 4u) ||
      (compression != 1u && compression != 32773u && compression != 5u && compression != 8u && compression != 32946u) || planar != 1u ||
      (channels == 1u ? photometric != 1u : photometric != 2u) ||
      !rows_per_strip || width > UINT32_MAX / channels || width > SIZE_MAX / channels)return -1;
  if (tags[258].type != 3u || tags[258].count != channels)return -1;
  for (i = 0u; i < channels; i++) {
    if (cats_tiff__array32(src, bytes, be, tags[258], i, &values[i]) || values[i] != 8u)return -1;
  }
  if (channels == 4u && found[338]) {
    uint32_t extra;
    if (cats_tiff__array32(src, bytes, be, tags[338], 0u, &extra) || extra > 2u)return -1;
  }
  rowbytes = width * channels;
  if (stride < rowbytes || height - 1u > (SIZE_MAX - rowbytes) / stride)return -1;
  output_bytes = (size_t)(height - 1u) * stride + rowbytes;
  if (output_bytes > dst_capacity)return -1;
  {
    uintptr_t a = (uintptr_t)src, b = (uintptr_t)dst;
    if ((a <= b && b - a < bytes) || (b < a && a - b < output_bytes))return -1;
  }
  strips_expected = 1u+(height - 1u) / rows_per_strip;
  strip_count = tags[273].count;
  if (strips_expected != strip_count || tags[279].count != strip_count ||
      (tags[273].type != 3u && tags[273].type != 4u) ||
      (tags[279].type != 3u && tags[279].type != 4u))return -1;
  /* Full pass first: malformed final strip never publishes earlier rows. */
  for (strip_i = 0u; strip_i < strip_count; strip_i++) {
    uint32_t offset, length, first_row, rows;
    size_t required;
    if (cats_tiff__array32(src, bytes, be, tags[273], strip_i, &offset) ||
        cats_tiff__array32(src, bytes, be, tags[279], strip_i, &length))return -1;
    first_row = strip_i * rows_per_strip;
    rows = height - first_row;
    if (rows > rows_per_strip)rows = rows_per_strip;
    required = (size_t)rows * rowbytes;
    if (offset > bytes || length > bytes - offset)return -1;
    if (compression == 1u) {
      if (required > length)return -1;
    } else if (compression == 32773u) {
      if (cats_tiff__packbits_strip_v955(src + offset, length, NULL,
                                         required, stride, rowbytes, first_row))return -1;
    } else if (compression == 8u || compression == 32946u) {
      if (cats_tiff__deflate_strip(src + offset, length, NULL, required, stride, rowbytes, first_row, channels, predictor))return -1;
    } else if (cats_tiff__lzw_decode_v956(src + offset, length, NULL,
                                          required, stride, rowbytes, first_row))return -1;
  }
  for (strip_i = 0u; strip_i < strip_count; strip_i++) {
    uint32_t offset, first_row, rows, k, unused;
    (void)cats_tiff__array32(src, bytes, be, tags[273], strip_i, &offset);
    (void)cats_tiff__array32(src, bytes, be, tags[279], strip_i, &unused);
    first_row = strip_i * rows_per_strip;
    rows = height - first_row;
    if (rows > rows_per_strip)rows = rows_per_strip;
    if (compression == 32773u) {
      uint32_t length = 0u;
      (void)cats_tiff__array32(src, bytes, be, tags[279], strip_i, &length);
      if (cats_tiff__packbits_strip_v955(src + offset, length, dst,
                                         (size_t)rows * rowbytes, stride, rowbytes, first_row))return -1;
    } else if (compression == 8u || compression == 32946u) {
      uint32_t length = 0u;
      (void)cats_tiff__array32(src, bytes, be, tags[279], strip_i, &length);
      if (cats_tiff__deflate_strip(src + offset, length, dst, (size_t)rows * rowbytes, stride, rowbytes, first_row, channels, predictor))return -1;
    } else if (compression == 5u) {
      uint32_t length = 0u;
      (void)cats_tiff__array32(src, bytes, be, tags[279], strip_i, &length);
      if (cats_tiff__lzw_decode_v956(src + offset, length, dst,
                                     (size_t)rows * rowbytes, stride, rowbytes, first_row))return -1;
    } else for (k = 0u; k < rows; k++)memcpy(dst + (size_t)(first_row + k) * stride,
          src + (size_t)offset + (size_t)k * rowbytes, rowbytes);
  }
  info->width = width;
  info->height = height;
  info->channels = channels;
  info->output_bytes = output_bytes;
  return 0;
}

/* v1744: high-depth TIFF, bit-exact unsigned/signed/IEEE samples, multi-strip.
 * Input/output pixels are interleaved little-endian bytes, no color transform.
 * No external dependencies. Classic TIFF, one IFD, contiguous planes.
 * Allocated results are published only on success; caller uses free(). */
#ifndef CATS_TIFF_EXTENDED_V1744
#define CATS_TIFF_EXTENDED_V1744
#include <stdlib.h>
#define CATS_TIFF_MAX_RAW_V1744 ((size_t)134217728u)
typedef struct cats_tiff_config_v1744 {
  uint32_t width, height, rows_per_strip;
  unsigned channels, bits, sample_format, compression, predictor;
  size_t max_bytes;
} cats_tiff_config_v1744;
typedef struct cats_tiff_extended_info_v1744 {
  uint32_t width, height, rows_per_strip, strips;
  unsigned channels, bits, sample_format, compression, predictor, big_endian;
  size_t raw_bytes, encoded_bytes;
  unsigned candidates;
} cats_tiff_extended_info_v1744;
static inline int cats_tiff_shape_v1744(uint32_t w, uint32_t h, unsigned ch, unsigned bits, unsigned fmt, size_t *row, size_t *raw)
{
  if (!w || !h || w > 65535u || h > 65535u || ch < 1u || ch > 4u || fmt < 1u || fmt > 3u ||
      (fmt == 3u ? (bits != 32u && bits != 64u) : (bits != 8u && bits != 16u && bits != 32u)))return -1;
  *row = (size_t)w * ch * (bits / 8u);
  if (*row > CATS_TIFF_MAX_RAW_V1744 / h)return -1;
  *raw = *row * h;
  return 0;
}
static inline int cats_tiff_policy_v1744(unsigned fmt, unsigned comp, unsigned pred)
{
  if (comp != 1u && comp != 5u && comp != 8u && comp != 32773u && comp != 32946u)return 0;
  if (pred == 1u)return 1;
  return (comp == 5u || comp == 8u || comp == 32946u) && pred == (fmt == 3u ? 3u : 2u);
}
static inline uint32_t cats_tiff_sample_v1744(const uint8_t*p, unsigned b, int be)
{
  uint32_t v = 0;
  unsigned j;
  for (j = 0; j < b; j++)v |= (uint32_t)p[be ? b - 1u-j : j] << (8u * j);
  return v;
}
static inline void cats_tiff_put_sample_v1744(uint8_t*p, unsigned b, uint32_t v)
{
  unsigned j;
  for (j = 0; j < b; j++)p[j] = (uint8_t)(v >> (8u * j));
}
/* Horizontal integer differencing modulo sample size; floating-point bytes
 * are transposed into significance planes (MSB first), then differenced
 * across the complete row with a channel stride. No FP arithmetic. */
static inline void cats_tiff_forward_v1744(const uint8_t*src, uint8_t*dst, size_t ns, unsigned ch, unsigned b, unsigned pred)
{
  size_t i;
  unsigned j;
  if (pred == 1u) {
    memcpy(dst, src, ns * b);
    return;
  }
  if (pred == 2u) {
    for (i = 0; i < ns; i++) {
      uint32_t v = cats_tiff_sample_v1744(src + i * b, b, 0);
      if (i >= ch)v -= cats_tiff_sample_v1744(src + (i - ch) * b, b, 0);
      cats_tiff_put_sample_v1744(dst + i * b, b, v);
    }
  } else {
    for (j = 0; j < b; j++)for (i = 0; i < ns; i++)dst[(size_t)j * ns + i] = src[i * b + b - 1u-j];
    for (i = ns * b; i > ch;) {
      i--;
      dst[i] = (uint8_t)(dst[i] - dst[i - ch]);
    }
  }
}
static inline void cats_tiff_inverse_v1744(uint8_t*row, uint8_t*scratch, size_t ns, unsigned ch, unsigned b, unsigned pred, int be)
{
  size_t i;
  unsigned j;
  if (pred == 3u) {
    for (i = ch; i < ns * b; i++)row[i] = (uint8_t)(row[i] + row[i - ch]);
    for (j = 0; j < b; j++)for (i = 0; i < ns; i++)scratch[i * b + b - 1u-j] = row[(size_t)j * ns + i];
    memcpy(row, scratch, ns * b);
    return;
  }
  if (be && b > 1u)for (i = 0; i < ns; i++)for (j = 0; j < b / 2u; j++) {
        uint8_t v = row[i * b + j];
        row[i * b + j] = row[i * b + b - 1u-j];
        row[i * b + b - 1u-j] = v;
      }
  if (pred == 2u)for (i = ch; i < ns; i++) {
      uint32_t v = cats_tiff_sample_v1744(row + i * b, b, 0) + cats_tiff_sample_v1744(row + (i - ch) * b, b, 0);
      cats_tiff_put_sample_v1744(row + i * b, b, v);
    }
}
static inline uint32_t cats_tiff_short_array_v1744(uint8_t*dst, size_t*pos, unsigned n, unsigned value)
{
  uint32_t result = value;
  unsigned j;
  if (n == 2u)return result | ((uint32_t)value << 16u);
  if (n > 2u) {
    result = (uint32_t) * pos;
    for (j = 0; j < n; j++) {
      cats_tiff__w16(dst + *pos, (uint16_t)value);
      *pos += 2u;
    }
  }
  return result;
}
static inline int cats_tiff_encode_one_v1744(const uint8_t*src, size_t stride, const cats_tiff_config_v1744*c,
    size_t row, size_t raw, unsigned comp, unsigned pred, uint8_t**out, size_t*bytes, cats_tiff_extended_info_v1744*info)
{
  uint8_t *dst = NULL,*stage = NULL;
  int32_t*hash = NULL;
  size_t cap, pos, arr, offsets = 0, counts = 0, idx = 0;
  unsigned i, rps = c->rows_per_strip ? c->rows_per_strip : 64u, ns, entries, extra = (c->channels == 2u || c->channels == 4u);
  uint32_t bitval, fmtval, offval = 0, countval = 0;
  int rc = -1;
  if (rps > c->height)rps = c->height;
  ns = 1u+(c->height - 1u) / rps;
  entries = 11u+extra + (pred != 1u);
  /* 11 baseline fields including SampleFormat, plus ExtraSamples/Predictor. */
  arr = 8u+2u+(size_t)entries * 12u+4u;
  pos = arr + (c->channels > 2u ? 4u * c->channels : 0u) + (ns > 1u ? 8u * ns : 0u);
  pos = (pos + 1u) & ~(size_t)1u;
  if (raw > (SIZE_MAX - pos - (size_t)ns * 17u) / 2u)return -1;
  cap = pos + 2u * raw + (size_t)ns * 17u;
  if (cap > UINT32_MAX)return -1;
  dst = (uint8_t*)malloc(cap);
  if (!dst) {
    rc = -2;
    goto cleanup;
  }
  stage = (uint8_t*)malloc(row * rps);
  if (!stage) {
    rc = -2;
    goto cleanup;
  }
  if (comp == 8u) {
    hash = (int32_t*)malloc(32768u * sizeof(*hash));
    if (!hash) {
      rc = -2;
      goto cleanup;
    }
  }
  memset(dst, 0, pos);
  dst[0] = 'I';
  dst[1] = 'I';
  cats_tiff__w16(dst + 2, 42u);
  cats_tiff__w32(dst + 4, 8u);
  cats_tiff__w16(dst + 8, (uint16_t)entries);
  bitval = cats_tiff_short_array_v1744(dst, &arr, c->channels, c->bits);
  fmtval = cats_tiff_short_array_v1744(dst, &arr, c->channels, c->sample_format);
  if (ns > 1u) {
    offsets = arr;
    counts = arr + 4u * ns;
    offval = (uint32_t)offsets;
    countval = (uint32_t)counts;
  }
  for (i = 0; i < ns; i++) {
    unsigned y = i * rps, rows = c->height - y, j;
    size_t n = 0, start;
    if (rows > rps)rows = rps;
    if (pos & 1u)dst[pos++] = 0;
    start = pos;
    for (j = 0; j < rows; j++)cats_tiff_forward_v1744(src + (size_t)(y + j) * stride, stage + (size_t)j * row,
        (size_t)c->width * c->channels, c->channels, c->bits / 8u, pred);
    if (comp == 1u) {
      n = row * rows;
      memcpy(dst + pos, stage, n);
    } else if (comp == 32773u) {
      for (j = 0; j < rows; j++) {
        size_t z = 0;
        if (cats_tiff__packbits_row_v955(stage + (size_t)j * row, row, dst + pos + n, cap - pos - n, &z))goto cleanup;
        n += z;
      }
    } else if (comp == 5u) {
      size_t z = 0;
      if (cats_tiff__lzw_encode_v956(stage, row, row, rows, NULL, 0, &z) || z > cap - pos || cats_tiff__lzw_encode_v956(stage, row, row, rows, dst + pos, z, &n) || z != n)goto cleanup;
    } else if (!cats_exr_z__deflate_fixed(stage, row * rows, dst + pos, cap - pos, hash, 32768u, &n))goto cleanup;
    if (!n || n > cap - pos)goto cleanup;
    pos += n;
    if (ns == 1u) {
      offval = (uint32_t)start;
      countval = (uint32_t)n;
    } else {
      cats_tiff__w32(dst + offsets + 4u * i, (uint32_t)start);
      cats_tiff__w32(dst + counts + 4u * i, (uint32_t)n);
    }
  }
#define CATS_TIFF_ADD1744(T,Y,N,V) do{cats_tiff__entry(dst+10u+12u*idx,(T),(Y),(N),(V));idx++;}while(0)
  CATS_TIFF_ADD1744(256u, 4u, 1u, c->width);
  CATS_TIFF_ADD1744(257u, 4u, 1u, c->height);
  CATS_TIFF_ADD1744(258u, 3u, c->channels, bitval);
  CATS_TIFF_ADD1744(259u, 3u, 1u, comp);
  CATS_TIFF_ADD1744(262u, 3u, 1u, c->channels <= 2u ? 1u : 2u);
  CATS_TIFF_ADD1744(273u, 4u, ns, offval);
  CATS_TIFF_ADD1744(277u, 3u, 1u, c->channels);
  CATS_TIFF_ADD1744(278u, 4u, 1u, rps);
  CATS_TIFF_ADD1744(279u, 4u, ns, countval);
  CATS_TIFF_ADD1744(284u, 3u, 1u, 1u);
  if (pred != 1u)CATS_TIFF_ADD1744(317u, 3u, 1u, pred);
  if (extra)CATS_TIFF_ADD1744(338u, 3u, 1u, 2u);
  CATS_TIFF_ADD1744(339u, 3u, c->channels, fmtval);
#undef CATS_TIFF_ADD1744
  if (idx != entries)goto cleanup;
  {
    uint8_t*smaller = (uint8_t*)realloc(dst, pos);
    if (smaller)dst = smaller;
  }
  memset(info, 0, sizeof(*info));
  info->width = c->width;
  info->height = c->height;
  info->channels = c->channels;
  info->bits = c->bits;
  info->sample_format = c->sample_format;
  info->compression = comp;
  info->predictor = pred;
  info->rows_per_strip = rps;
  info->strips = ns;
  info->raw_bytes = raw;
  info->encoded_bytes = pos;
  *out = dst;
  *bytes = pos;
  dst = NULL;
  rc = 0;
cleanup: free(dst);
  free(stage);
  free(hash);
  return rc;
}
/* compression=0: compare raw, PackBits, LZW, Deflate. predictor=0:
 * compare 1 and the applicable 2/3. Nonzero predictor forces that predictor.
 * Ties follow candidate order (raw, PackBits, LZW, Deflate; none first). */
static inline int cats_tiff_encode_extended_v1744(const uint8_t*src, size_t src_bytes, size_t stride,
    const cats_tiff_config_v1744*c, uint8_t**out, size_t*bytes, cats_tiff_extended_info_v1744*report)
{
  static const unsigned comps[4] = {1u, 32773u, 5u, 8u};
  cats_tiff_extended_info_v1744 best_info, tmp;
  uint8_t*best = NULL;
  size_t row, raw, best_n = 0;
  unsigned a, b, tries = 0;
  int rc = -1;
  if (!src || !c || !out || !bytes || cats_tiff_shape_v1744(c->width, c->height, c->channels, c->bits, c->sample_format, &row, &raw) ||
      stride < row || (size_t)(c->height - 1u) > (SIZE_MAX - row) / stride || src_bytes < (size_t)(c->height - 1u) * stride + row ||
      c->predictor > 3u || (c->compression && c->compression != 1u && c->compression != 32773u && c->compression != 5u && c->compression != 8u))return -1;
  for (a = 0; a < 4; a++)for (b = 0; b < 2; b++) {
      unsigned comp = comps[a], pred = b ? (c->sample_format == 3u ? 3u : 2u) : 1u;
      uint8_t*p = NULL;
      size_t n = 0;
      if ((c->compression && c->compression != comp) || (c->predictor && c->predictor != pred) || !cats_tiff_policy_v1744(c->sample_format, comp, pred))continue;
      rc = cats_tiff_encode_one_v1744(src, stride, c, row, raw, comp, pred, &p, &n, &tmp);
      if (rc) {
        free(best);
        return rc;
      }
      tries++;
      if (!best || n < best_n) {
        free(best);
        best = p;
        best_n = n;
        best_info = tmp;
      } else free(p);
    }
  if (!best)return -1;
  if (c->max_bytes && best_n > c->max_bytes) {
    free(best);
    return -3;
  }
  best_info.candidates = tries;
  *out = best;
  *bytes = best_n;
  if (report) * report = best_info;
  return 0;
}
/* Decoder accepts classic TIFF strip images of the supported sample types,
 * both byte orders, Compression 1/5/8/32946/32773. Unknown metadata ignored;
 * no tiles, planar-separated, mixed depths, extra non-alpha channels or
 * photometric conversion. Returns packed LE bytes, preserves all FP bits. */
static inline int cats_tiff_decode_extended_v1744(const uint8_t*src, size_t len, size_t max_raw, uint8_t**out, size_t*bytes, cats_tiff_extended_info_v1744*report)
{
  cats_tiff__tag t[340];
  uint8_t seen[340] = {0},*dst = NULL,*scratch = NULL;
  cats_tiff_extended_info_v1744 info;
  uint32_t ifd, n, i, w, h, ch = 1u, bits = 1u, fmt = 1u, comp = 1u, photo, planar = 1u, rps = UINT32_MAX, pred = 1u, fill = 1u, ns, v;
  size_t row, raw;
  int be, rc = -1;
  if (!src || !out || !bytes || len < 8u || len > UINT32_MAX || len > SIZE_MAX / 8u)return -1;
  if (src[0] == 'I' && src[1] == 'I')be = 0;
  else if (src[0] == 'M' && src[1] == 'M')be = 1;
  else return -1;
  if (cats_tiff__r16(src + 2, be) != 42u)return -1;
  ifd = cats_tiff__r32(src + 4, be);
  if (ifd < 8u || ifd > len || len - ifd < 6u)return -1;
  n = cats_tiff__r16(src + ifd, be);
  if (n > 1024u || (size_t)n > (len - ifd - 6u) / 12u)return -1;
  memset(t, 0, sizeof(t));
  for (i = 0; i < n; i++) {
    size_t at = (size_t)ifd + 2u+12u * i;
    unsigned tag = cats_tiff__r16(src + at, be);
    if (tag >= 340u)continue;
    if (seen[tag])return -1;
    seen[tag] = 1;
    t[tag].where = at;
    t[tag].type = cats_tiff__r16(src + at + 2u, be);
    t[tag].count = cats_tiff__r32(src + at + 4u, be);
    t[tag].value = cats_tiff__r32(src + at + 8u, be);
  }
  if (!seen[256] || !seen[257] || !seen[262] || !seen[273] || !seen[279] || seen[322] || seen[323] || seen[324] || seen[325])return -1;
#define CATS_TIFF_GET1744(T,V) do{if(seen[T]&&cats_tiff__get_scalar(src,len,be,t[T],&(V)))return -1;}while(0)
  CATS_TIFF_GET1744(256, w);
  CATS_TIFF_GET1744(257, h);
  CATS_TIFF_GET1744(259, comp);
  CATS_TIFF_GET1744(262, photo);
  CATS_TIFF_GET1744(266, fill);
  CATS_TIFF_GET1744(277, ch);
  CATS_TIFF_GET1744(278, rps);
  CATS_TIFF_GET1744(284, planar);
  CATS_TIFF_GET1744(317, pred);
#undef CATS_TIFF_GET1744
  if (ch < 1u || ch > 4u || !rps || fill != 1u || planar != 1u || photo != (ch <= 2u ? 1u : 2u))return -1;
  if (!seen[258] || t[258].type != 3u || t[258].count != ch || cats_tiff__array32(src, len, be, t[258], 0, &bits))return -1;
  for (i = 1; i < ch; i++)if (cats_tiff__array32(src, len, be, t[258], i, &v) || v != bits)return -1;
  if (seen[339]) {
    if (t[339].type != 3u || t[339].count != ch || cats_tiff__array32(src, len, be, t[339], 0, &fmt))return -1;
    for (i = 1; i < ch; i++)if (cats_tiff__array32(src, len, be, t[339], i, &v) || v != fmt)return -1;
  }
  if (seen[338] && ((ch != 2u && ch != 4u) || t[338].count != 1u || cats_tiff__array32(src, len, be, t[338], 0, &v) || v > 2u))return -1;
  if (cats_tiff_shape_v1744(w, h, ch, bits, fmt, &row, &raw) || !cats_tiff_policy_v1744(fmt, comp, pred) || (max_raw && raw > max_raw))return -1;
  if (rps > h)rps = h;
  ns = 1u+(h - 1u) / rps;
  if (t[273].count != ns || t[279].count != ns)return -1;
  for (i = 0; i < ns; i++) {
    uint32_t off, z, rows = h - i * rps;
    if (rows > rps)rows = rps;
    if (cats_tiff__array32(src, len, be, t[273], i, &off) || cats_tiff__array32(src, len, be, t[279], i, &z) ||
        !z || off > len || z > len - off || (comp == 1u && z != (size_t)rows * row))return -1;
  }
  dst = (uint8_t*)malloc(raw);
  if (!dst) {
    rc = -2;
    goto cleanup;
  }
  if (pred == 3u) {
    scratch = (uint8_t*)malloc(row);
    if (!scratch) {
      rc = -2;
      goto cleanup;
    }
  }
  for (i = 0; i < ns; i++) {
    uint32_t off = 0, z = 0, y = i * rps, rows = h - y, j;
    uint8_t*p = dst + (size_t)y * row;
    size_t need;
    if (rows > rps)rows = rps;
    need = (size_t)rows * row;
    if (cats_tiff__array32(src, len, be, t[273], i, &off) || cats_tiff__array32(src, len, be, t[279], i, &z))goto cleanup;
    if (comp == 1u)memcpy(p, src + off, need);
    else if (comp == 32773u) {
      if (cats_tiff__packbits_strip_v955(src + off, z, p, need, row, row, 0))goto cleanup;
    } else if (comp == 5u) {
      if (cats_tiff__lzw_decode_v956(src + off, z, p, need, row, row, 0))goto cleanup;
    } else if (cats_exr_z__inflate(src + off, z, p, need))goto cleanup;
    for (j = 0; j < rows; j++)cats_tiff_inverse_v1744(p + (size_t)j * row, scratch, (size_t)w * ch, ch, bits / 8u, pred, be);
  }
  memset(&info, 0, sizeof(info));
  info.width = w;
  info.height = h;
  info.channels = ch;
  info.bits = bits;
  info.sample_format = fmt;
  info.compression = comp;
  info.predictor = pred;
  info.rows_per_strip = rps;
  info.strips = ns;
  info.big_endian = (unsigned)be;
  info.raw_bytes = raw;
  info.encoded_bytes = len;
  *out = dst;
  *bytes = raw;
  if (report) * report = info;
  dst = NULL;
  rc = 0;
cleanup: free(dst);
  free(scratch);
  return rc;
}
#endif /* CATS_TIFF_EXTENDED_V1744 */

/* v1745: classic TIFF tile/strip and contiguous/separate planes.
 * Interleaved little-endian sample bytes at the API boundary. Tile padding
 * is zero, predictions restart each stored row. No floating point arithmetic. */
#ifndef CATS_TIFF_STORAGE_V1745
#define CATS_TIFF_STORAGE_V1745
typedef struct cats_tiff_storage_config_v1745 {
  cats_tiff_config_v1744 image;
  uint32_t tile_width, tile_height;
  unsigned storage, planar; /* storage: 0 strips, 1 tiles, 2 auto; planar: 0 auto, 1 chunky, 2 separate */
} cats_tiff_storage_config_v1745;
typedef struct cats_tiff_storage_info_v1745 {
  cats_tiff_extended_info_v1744 image;
  uint32_t tile_width, tile_height, blocks;
  unsigned storage, planar;
  size_t stored_raw_bytes;
} cats_tiff_storage_info_v1745;
typedef struct cats_tiff_geometry_v1745 {
  uint32_t w, h, bw, bh, nx, ny, per_plane, blocks;
  unsigned ch, b, pc, planes, tiled;
  size_t row, raw, block_row, block_max, stored;
} cats_tiff_geometry_v1745;
static inline int cats_tiff_shape_v1745(uint32_t w, uint32_t h, unsigned ch, unsigned bits, unsigned fmt, size_t*row, size_t*raw)
{
  return cats_tiff_shape_v1744(w, h, ch, bits, (fmt == 3u && bits == 16u) ? 1u : fmt, row, raw);
}
static inline int cats_tiff_geometry_make_v1745(cats_tiff_geometry_v1745*g, uint32_t w, uint32_t h, unsigned ch, unsigned bits, unsigned fmt, unsigned tiled, unsigned planar, uint32_t bw, uint32_t bh)
{
  size_t rows, cols;
  if (cats_tiff_shape_v1745(w, h, ch, bits, fmt, &g->row, &g->raw) || tiled > 1u || (planar != 1u && planar != 2u))return -1;
  if (tiled) {
    if (!bw || !bh || (bw & 15u) || (bh & 15u) || bw > 65520u || bh > 65520u)return -1;
  } else {
    bw = w;
    if (!bh)bh = 64u;
    if (bh > h)bh = h;
  }
  g->w = w;
  g->h = h;
  g->ch = ch;
  g->b = bits / 8u;
  g->pc = planar == 2u ? 1u : ch;
  g->planes = planar == 2u ? ch : 1u;
  g->tiled = tiled;
  g->bw = bw;
  g->bh = bh;
  g->nx = 1u+(w - 1u) / bw;
  g->ny = 1u+(h - 1u) / bh;
  cols = (size_t)g->nx * bw;
  rows = tiled ? (size_t)g->ny * bh : h;
  if (cols > CATS_TIFF_MAX_RAW_V1744 / (ch * g->b) || rows > CATS_TIFF_MAX_RAW_V1744 / (cols * ch * g->b))return -1;
  g->stored = cols * rows * ch * g->b;
  g->block_row = (size_t)bw * g->pc * g->b;
  g->block_max = g->block_row * bh;
  if (g->nx > UINT32_MAX / g->ny)return -1;
  g->per_plane = g->nx * g->ny;
  if (g->per_plane > UINT32_MAX / g->planes)return -1;
  g->blocks = g->per_plane * g->planes;
  return 0;
}
static inline void cats_tiff_block_v1745(const cats_tiff_geometry_v1745*g, uint32_t i, uint32_t*x, uint32_t*y, unsigned*plane, uint32_t*rows)
{
  uint32_t k = i % g->per_plane;
  *plane = i / g->per_plane;
  *x = k % g->nx * g->bw;
  *y = k / g->nx * g->bh;
  *rows = g->tiled ? g->bh : ((g->h - *y < g->bh) ? g->h - *y : g->bh);
}
/* Shared classic/BigTIFF serialization. All emitted data is LE. */
static inline uint64_t cats_tiff_r64_v1746(const uint8_t*p, int be)
{
  return be ? ((uint64_t)cats_tiff__r32(p, 1) << 32) | cats_tiff__r32(p + 4, 1) : ((uint64_t)cats_tiff__r32(p + 4, 0) << 32) | cats_tiff__r32(p, 0);
}
static inline void cats_tiff_w64_v1746(uint8_t*p, uint64_t v)
{
  cats_tiff__w32(p, (uint32_t)v);
  cats_tiff__w32(p + 4, (uint32_t)(v >> 32));
}
static inline void cats_tiff_write_offset_v1746(uint8_t*p, unsigned big, uint64_t v)
{
  if (big)cats_tiff_w64_v1746(p, v);
  else cats_tiff__w32(p, (uint32_t)v);
}
static inline void cats_tiff_entry_v1746(uint8_t*p, unsigned big, uint16_t tag, uint16_t type, uint64_t count, uint64_t value)
{
  if (!big) {
    cats_tiff__entry(p, tag, type, (uint32_t)count, (uint32_t)value);
    return;
  }
  cats_tiff__w16(p, tag);
  cats_tiff__w16(p + 2, type);
  cats_tiff_w64_v1746(p + 4, count);
  cats_tiff_w64_v1746(p + 12, value);
}
static inline int cats_tiff_encode_storage_one_fmt_v1746(const uint8_t*src, size_t stride, const cats_tiff_storage_config_v1745*c, const cats_tiff_geometry_v1745*g, unsigned planar, unsigned comp, unsigned pred, unsigned big, uint8_t**out, size_t*bytes, cats_tiff_storage_info_v1745*info)
{
  uint8_t *dst = NULL,*stage = NULL,*line = NULL;
  int32_t*hash = NULL;
  size_t pos, arr, cap, offsets = 0, counts = 0, idx = 0, hs = big ? 16u : 8u, cs = big ? 8u : 2u, es = big ? 20u : 12u, os = big ? 8u : 4u, align = big ? 8u : 2u, over = big ? 24u : 17u;
  uint32_t i, ns = g->blocks;
  uint64_t bitval, fmtval, offval = 0, countval = 0;
  unsigned extra = (g->ch == 2u || g->ch == 4u), entries = 11u+extra + (pred != 1u) + g->tiled;
  int rc = -1;
  arr = hs + cs + (size_t)entries * es + os;
  if (big)arr = (arr + 7u) & ~(size_t)7u;
  if ((size_t)ns > (SIZE_MAX - arr - 16u) / (2u * os))return -1;
  pos = arr + (!big && g->ch > 2u ? 4u * g->ch : 0u) + (ns > 1u ? 2u * os * (size_t)ns : 0u);
  pos = (pos + align - 1u) & ~(align - 1u);
  if ((size_t)ns > (SIZE_MAX - pos) / over || g->stored > (SIZE_MAX - pos - (size_t)ns * over) / 2u)return -1;
  cap = pos + 2u * g->stored + (size_t)ns * over;
  if (!big && cap > UINT32_MAX)return -1;
  dst = (uint8_t*)malloc(cap);
  stage = (uint8_t*)malloc(g->block_max);
  line = (uint8_t*)malloc(g->block_row);
  if (!dst || !stage || !line) {
    rc = -2;
    goto cleanup;
  }
  if (comp == 8u) {
    hash = (int32_t*)malloc(32768u * sizeof(*hash));
    if (!hash) {
      rc = -2;
      goto cleanup;
    }
  }
  memset(dst, 0, pos);
  dst[0] = 'I';
  dst[1] = 'I';
  cats_tiff__w16(dst + 2, (uint16_t)(big ? 43u : 42u));
  if (big) {
    cats_tiff__w16(dst + 4, 8u);
    cats_tiff_w64_v1746(dst + 8, 16u);
    cats_tiff_w64_v1746(dst + 16, entries);
    bitval = fmtval = 0;
    for (i = 0; i < g->ch; i++) {
      bitval |= (uint64_t)c->image.bits << (16u * i);
      fmtval |= (uint64_t)c->image.sample_format << (16u * i);
    }
  } else {
    cats_tiff__w32(dst + 4, 8u);
    cats_tiff__w16(dst + 8, (uint16_t)entries);
    bitval = cats_tiff_short_array_v1744(dst, &arr, g->ch, c->image.bits);
    fmtval = cats_tiff_short_array_v1744(dst, &arr, g->ch, c->image.sample_format);
  }
  if (ns > 1u) {
    offsets = arr;
    counts = arr + os * (size_t)ns;
    offval = offsets;
    countval = counts;
  }
  for (i = 0; i < ns; i++) {
    uint32_t x, y, rows, j, vw;
    unsigned plane;
    size_t n = 0, start;
    cats_tiff_block_v1745(g, i, &x, &y, &plane, &rows);
    vw = g->w - x < g->bw ? g->w - x : g->bw;
    while (pos & (align - 1u))dst[pos++] = 0;
    start = pos;
    for (j = 0; j < rows; j++) {
      const uint8_t*s = NULL;
      memset(line, 0, g->block_row);
      if (y + j < g->h) {
        s = src + (size_t)(y + j) * stride + (size_t)x * g->ch * g->b;
        if (planar == 1u)memcpy(line, s, (size_t)vw * g->ch * g->b);
        else for (uint32_t k = 0; k < vw; k++)memcpy(line + (size_t)k * g->b, s + ((size_t)k * g->ch + plane) * g->b, g->b);
      }
      cats_tiff_forward_v1744(line, stage + (size_t)j * g->block_row, (size_t)g->bw * g->pc, g->pc, g->b, pred);
    }
    if (comp == 1u) {
      n = g->block_row * rows;
      memcpy(dst + pos, stage, n);
    } else if (comp == 32773u) {
      for (j = 0; j < rows; j++) {
        size_t z = 0;
        if (cats_tiff__packbits_row_v955(stage + (size_t)j * g->block_row, g->block_row, dst + pos + n, cap - pos - n, &z))goto cleanup;
        n += z;
      }
    } else if (comp == 5u) {
      size_t z = 0;
      if (cats_tiff__lzw_encode_v956(stage, g->block_row, g->block_row, rows, NULL, 0, &z) || z > cap - pos || cats_tiff__lzw_encode_v956(stage, g->block_row, g->block_row, rows, dst + pos, z, &n) || z != n)goto cleanup;
    } else if (!cats_exr_z__deflate_fixed(stage, g->block_row * rows, dst + pos, cap - pos, hash, 32768u, &n))goto cleanup;
    if (!n || n > cap - pos)goto cleanup;
    pos += n;
    if (ns == 1u) {
      offval = start;
      countval = n;
    } else {
      cats_tiff_write_offset_v1746(dst + offsets + os * (size_t)i, big, start);
      cats_tiff_write_offset_v1746(dst + counts + os * (size_t)i, big, n);
    }
  }
#define CATS_TIFF_ADD1745(T,Y,N,V) do{cats_tiff_entry_v1746(dst+hs+cs+es*idx,big,(T),(Y),(N),(V));idx++;}while(0)
  CATS_TIFF_ADD1745(256u, 4u, 1u, g->w);
  CATS_TIFF_ADD1745(257u, 4u, 1u, g->h);
  CATS_TIFF_ADD1745(258u, 3u, g->ch, bitval);
  CATS_TIFF_ADD1745(259u, 3u, 1u, comp);
  CATS_TIFF_ADD1745(262u, 3u, 1u, g->ch <= 2u ? 1u : 2u);
  if (!g->tiled)CATS_TIFF_ADD1745(273u, big ? 16u : 4u, ns, offval);
  CATS_TIFF_ADD1745(277u, 3u, 1u, g->ch);
  if (!g->tiled) {
    CATS_TIFF_ADD1745(278u, 4u, 1u, g->bh);
    CATS_TIFF_ADD1745(279u, big ? 16u : 4u, ns, countval);
  }
  CATS_TIFF_ADD1745(284u, 3u, 1u, planar);
  if (pred != 1u)CATS_TIFF_ADD1745(317u, 3u, 1u, pred);
  if (g->tiled) {
    CATS_TIFF_ADD1745(322u, 4u, 1u, g->bw);
    CATS_TIFF_ADD1745(323u, 4u, 1u, g->bh);
    CATS_TIFF_ADD1745(324u, big ? 16u : 4u, ns, offval);
    CATS_TIFF_ADD1745(325u, big ? 16u : 4u, ns, countval);
  }
  if (extra)CATS_TIFF_ADD1745(338u, 3u, 1u, 2u);
  CATS_TIFF_ADD1745(339u, 3u, g->ch, fmtval);
#undef CATS_TIFF_ADD1745
  if (idx != entries)goto cleanup;
  {
    uint8_t*p = (uint8_t*)realloc(dst, pos);
    if (p)dst = p;
  }
  memset(info, 0, sizeof(*info));
  info->image.width = g->w;
  info->image.height = g->h;
  info->image.channels = g->ch;
  info->image.bits = c->image.bits;
  info->image.sample_format = c->image.sample_format;
  info->image.compression = comp;
  info->image.predictor = pred;
  info->image.rows_per_strip = g->tiled ? 0u : g->bh;
  info->image.strips = g->tiled ? 0u : ns;
  info->image.raw_bytes = g->raw;
  info->image.encoded_bytes = pos;
  info->storage = g->tiled;
  info->planar = planar;
  info->tile_width = g->tiled ? g->bw : 0u;
  info->tile_height = g->tiled ? g->bh : 0u;
  info->blocks = ns;
  info->stored_raw_bytes = g->stored;
  *out = dst;
  *bytes = pos;
  dst = NULL;
  rc = 0;
cleanup: free(dst);
  free(stage);
  free(line);
  free(hash);
  return rc;
}
static inline int cats_tiff_encode_storage_fmt_v1746(const uint8_t*src, size_t src_bytes, size_t stride, const cats_tiff_storage_config_v1745*c, unsigned big, uint8_t**out, size_t*bytes, cats_tiff_storage_info_v1745*report)
{
  static const unsigned comps[4] = {1u, 32773u, 5u, 8u};
  cats_tiff_storage_info_v1745 best_info, tmp;
  uint8_t*best = NULL;
  size_t row, raw, best_n = 0;
  unsigned a, b, s, p, tries = 0;
  int rc;
  if (!src || !c || !out || !bytes || cats_tiff_shape_v1745(c->image.width, c->image.height, c->image.channels, c->image.bits, c->image.sample_format, &row, &raw) || stride < row || (size_t)(c->image.height - 1u) > (SIZE_MAX - row) / stride || src_bytes < (size_t)(c->image.height-1u) * stride+row||c->storage>2u||c->planar>2u||c->image.predictor>3u||(c->image.compression&&c->image.compression!=1u&&c->image.compression!=32773u&&c->image.compression != 5u && c->image.compression != 8u))return -1;
  if (c->storage && (!c->tile_width || !c->tile_height || (c->tile_width & 15u) || (c->tile_height & 15u) || c->tile_width > 65520u || c->tile_height > 65520u))return -1;
  for (s = 0; s < 2u; s++)for (p = 1; p <= 2u; p++) {
      cats_tiff_geometry_v1745 g;
      if ((c->storage != 2u && c->storage != s) || (c->planar && c->planar != p) || (!c->planar && p == 2u && c->image.channels == 1u))continue;
      if (cats_tiff_geometry_make_v1745(&g, c->image.width, c->image.height, c->image.channels, c->image.bits, c->image.sample_format, s, p, s ? c->tile_width : 0u, s ? c->tile_height : c->image.rows_per_strip)) {
        if (c->storage == 2u && s)continue;
        free(best);
        return -1;
      }
      for (a = 0; a < 4u; a++)for (b = 0; b < 2u; b++) {
          unsigned comp = comps[a], pred = b ? (c->image.sample_format == 3u ? 3u : 2u) : 1u;
          uint8_t*f = NULL;
          size_t n = 0;
          if ((c->image.compression && c->image.compression != comp) || (c->image.predictor && c->image.predictor != pred) || !cats_tiff_policy_v1744(c->image.sample_format, comp, pred))continue;
          rc = cats_tiff_encode_storage_one_fmt_v1746(src, stride, c, &g, p, comp, pred, big, &f, &n, &tmp);
          if (rc) {
            free(best);
            return rc;
          }
          tries++;
          if (!best || n < best_n) {
            free(best);
            best = f;
            best_n = n;
            best_info = tmp;
          } else free(f);
        }
    }
  if (!best)return -1;
  if (c->image.max_bytes && best_n > c->image.max_bytes) {
    free(best);
    return -3;
  }
  best_info.image.candidates = tries;
  *out = best;
  *bytes = best_n;
  if (report) * report = best_info;
  return 0;
}
static inline int cats_tiff_encode_storage_one_v1745(const uint8_t*src, size_t stride, const cats_tiff_storage_config_v1745*c, const cats_tiff_geometry_v1745*g, unsigned planar, unsigned comp, unsigned pred, uint8_t**out, size_t*bytes, cats_tiff_storage_info_v1745*info)
{
  return cats_tiff_encode_storage_one_fmt_v1746(src, stride, c, g, planar, comp, pred, 0u, out, bytes, info);
}
static inline int cats_tiff_encode_storage_v1745(const uint8_t*src, size_t src_bytes, size_t stride, const cats_tiff_storage_config_v1745*c, uint8_t**out, size_t*bytes, cats_tiff_storage_info_v1745*report)
{
  return cats_tiff_encode_storage_fmt_v1746(src, src_bytes, stride, c, 0u, out, bytes, report);
}
/* Bounded 64-bit directory reader, with SHORT/LONG/LONG8 numeric fields. */
typedef struct cats_tiff_tag_v1746 {
  uint16_t type;
  uint64_t count, value;
  size_t where;
} cats_tiff_tag_v1746;
static inline int cats_tiff_header_v1746(const uint8_t*s, size_t n, unsigned*big, int*be, uint64_t*first)
{
  unsigned magic;
  if (!s || n < 8u)return -1;
  if (s[0] == 'I' && s[1] == 'I') * be = 0;
  else if (s[0] == 'M' && s[1] == 'M') * be = 1;
  else return -1;
  magic = cats_tiff__r16(s + 2, *be);
  if (magic == 42u) {
    *big = 0;
    *first = cats_tiff__r32(s + 4, *be);
  } else if (magic == 43u && n >= 16u && cats_tiff__r16(s + 4, *be) == 8u && cats_tiff__r16(s + 6, *be) == 0u) {
    *big = 1;
    *first = cats_tiff_r64_v1746(s + 8, *be);
  } else return -1;
  return *first < (*big ? 16u : 8u) ? -1 : 0;
}
static inline int cats_tiff_dir_v1746(const uint8_t*s, size_t len, uint64_t off, unsigned big, int be, uint64_t*count, uint64_t*next)
{
  size_t cs = big ? 8u : 2u, es = big ? 20u : 12u, os = big ? 8u : 4u, at;
  if (off < (big ? 16u : 8u) || off > len || len - (size_t)off < cs + os)return -1;
  *count = big ? cats_tiff_r64_v1746(s + (size_t)off, be) : cats_tiff__r16(s + (size_t)off, be);
  if (*count > 1024u || *count > (len - (size_t)off - cs - os) / es)return -1;
  at = (size_t)off + cs + (size_t) * count * es;
  *next = big ? cats_tiff_r64_v1746(s + at, be) : cats_tiff__r32(s + at, be);
  return 0;
}
static inline int cats_tiff_array_v1746(const uint8_t*s, size_t len, unsigned big, int be, cats_tiff_tag_v1746 tag, uint32_t index, uint64_t*v)
{
  size_t sz = tag.type == 3u ? 2u : tag.type == 4u ? 4u : (big && tag.type == 16u ? 8u : 0u), off, inline_n = big ? 8u : 4u;
  if (!sz || index >= tag.count || tag.count > SIZE_MAX / sz)return -1;
  if (tag.count <= inline_n / sz)off = tag.where + (big ? 12u : 8u);
  else {
    if (tag.value > len)return -1;
    off = (size_t)tag.value;
  }
  if (off > len || (size_t)tag.count * sz > len - off)return -1;
  off += (size_t)index * sz;
  *v = sz == 2u ? cats_tiff__r16(s + off, be) : sz == 4u ? cats_tiff__r32(s + off, be) : cats_tiff_r64_v1746(s + off, be);
  return 0;
}
static inline int cats_tiff_array32_v1746(const uint8_t*s, size_t len, unsigned big, int be, cats_tiff_tag_v1746 tag, uint32_t index, uint32_t*v)
{
  uint64_t z;
  if (cats_tiff_array_v1746(s, len, big, be, tag, index, &z) || z > UINT32_MAX)return -1;
  *v = (uint32_t)z;
  return 0;
}
static inline int cats_tiff_scalar_v1746(const uint8_t*s, size_t len, unsigned big, int be, cats_tiff_tag_v1746 tag, uint32_t*v)
{
  return tag.count != 1u ? -1 : cats_tiff_array32_v1746(s, len, big, be, tag, 0u, v);
}
typedef int (*cats_tiff__raw_jpeg_fn)(const uint8_t *, size_t, uint16_t *, size_t, unsigned);

static inline int cats_tiff__decode_ifd_photo(const uint8_t*src, size_t len, size_t ifd, unsigned big, int be, size_t max_raw, unsigned raw_photo, cats_tiff__raw_jpeg_fn raw_jpeg, uint8_t**out, size_t*bytes, cats_tiff_storage_info_v1745*report)
{
  cats_tiff_tag_v1746 t[340];
  uint8_t seen[340] = {0},*dst = NULL,*stage = NULL,*scratch = NULL;
  cats_tiff_storage_info_v1745 info;
  cats_tiff_geometry_v1745 g;
  uint32_t n, i, w = 0, h = 0, ch = 1u, bits = 1u, fmt = 1u, comp = 1u, photo = 0, planar = 1u, rps = UINT32_MAX, pred = 1u, fill = 1u, v, tw = 0, th = 0;
  unsigned tiled, ot, ct;
  size_t cs = big ? 8u : 2u, es = big ? 20u : 12u;
  int rc = -1;
  uint64_t count64, next;
  unsigned packed, jpeg;
  size_t stage_row;
  if (!src || !out || !bytes || cats_tiff_dir_v1746(src, len, ifd, big, be, &count64, &next))return -1;
  n = (uint32_t)count64;
  memset(t, 0, sizeof(t));
  for (i = 0; i < n; i++) {
    size_t at = ifd + cs + es * i;
    unsigned tag = cats_tiff__r16(src + at, be);
    if (tag >= 340u)continue;
    if (seen[tag])return -1;
    seen[tag] = 1;
    t[tag].where = at;
    t[tag].type = cats_tiff__r16(src + at + 2u, be);
    t[tag].count = big ? cats_tiff_r64_v1746(src + at + 4u, be) : cats_tiff__r32(src + at + 4u, be);
    t[tag].value = big ? cats_tiff_r64_v1746(src + at + 12u, be) : cats_tiff__r32(src + at + 8u, be);
  }
  if (!seen[256] || !seen[257] || !seen[262])return -1;
  tiled = seen[322] || seen[323] || seen[324] || seen[325];
  ot = tiled ? 324u : 273u;
  ct = tiled ? 325u : 279u;
  if (!seen[ot] || !seen[ct] || (tiled && (!seen[322] || !seen[323] || seen[273] || seen[279])))return -1;
#define CATS_TIFF_GET1745(T,V) do{if(seen[T]&&cats_tiff_scalar_v1746(src,len,big,be,t[T],&(V)))return -1;}while(0)
  CATS_TIFF_GET1745(256, w);
  CATS_TIFF_GET1745(257, h);
  CATS_TIFF_GET1745(259, comp);
  CATS_TIFF_GET1745(262, photo);
  CATS_TIFF_GET1745(266, fill);
  CATS_TIFF_GET1745(277, ch);
  CATS_TIFF_GET1745(278, rps);
  CATS_TIFF_GET1745(284, planar);
  CATS_TIFF_GET1745(317, pred);
  CATS_TIFF_GET1745(322, tw);
  CATS_TIFF_GET1745(323, th);
#undef CATS_TIFF_GET1745
  if (ch < 1u || ch > 4u || !rps || fill != 1u || photo != (raw_photo ? raw_photo : ch <= 2u ? 1u : 2u) || !seen[258] || t[258].type != 3u || t[258].count != ch || cats_tiff_array32_v1746(src, len, big, be, t[258], 0, &bits))return -1;
  for (i = 1; i < ch; i++)if (cats_tiff_array32_v1746(src, len, big, be, t[258], i, &v) || v != bits)return -1;
  if (seen[339]) {
    if (t[339].type != 3u || t[339].count != ch || cats_tiff_array32_v1746(src, len, big, be, t[339], 0, &fmt))return -1;
    for (i = 1; i < ch; i++)if (cats_tiff_array32_v1746(src, len, big, be, t[339], i, &v) || v != fmt)return -1;
  }
  if (seen[338] && ((ch != 2u && ch != 4u) || t[338].count != 1u || cats_tiff_array32_v1746(src, len, big, be, t[338], 0, &v) || v > 2u))return -1;
  if (raw_photo && (ch != 1 || fmt != 1 || bits < 8 || bits > 16)) return -1;
  jpeg = raw_photo && raw_jpeg && comp == 7;
  packed = raw_photo && !jpeg && bits != 8 && bits != 16;
  if ((packed || jpeg) && pred != 1) return -1;
  if (cats_tiff_geometry_make_v1745(&g, w, h, ch, packed || jpeg ? 16 : bits, fmt, tiled, planar, tw, tiled ? th : rps) || (!jpeg && !cats_tiff_policy_v1744(fmt, comp, pred)) || (max_raw && g.raw > max_raw) || t[ot].count != g.blocks || t[ct].count != g.blocks)return -1;
  stage_row = packed ? ((size_t)g.bw * bits + 7) / 8 : g.block_row;
  for (i = 0; i < g.blocks; i++) {
    uint64_t off, z;
    uint32_t x, y, rows;
    unsigned plane;
    cats_tiff_block_v1745(&g, i, &x, &y, &plane, &rows);
    if (cats_tiff_array_v1746(src, len, big, be, t[ot], i, &off) || cats_tiff_array_v1746(src, len, big, be, t[ct], i, &z) || !z || off > len || z > len - off || z > SIZE_MAX / 8u || (comp == 1u && z != stage_row * rows))return -1;
  }
  dst = (uint8_t*)malloc(g.raw);
  stage = (uint8_t*)malloc(g.block_max);
  if (!dst || !stage) {
    rc = -2;
    goto cleanup;
  }
  if (pred == 3u) {
    scratch = (uint8_t*)malloc(g.block_row);
    if (!scratch) {
      rc = -2;
      goto cleanup;
    }
  }
  for (i = 0; i < g.blocks; i++) {
    uint64_t off = 0, z = 0;
    uint32_t x, y, rows, j, vw;
    unsigned plane;
    size_t need;
    cats_tiff_block_v1745(&g, i, &x, &y, &plane, &rows);
    need = stage_row * rows;
    vw = w - x < g.bw ? w - x : g.bw;
    if (cats_tiff_array_v1746(src, len, big, be, t[ot], i, &off) || cats_tiff_array_v1746(src, len, big, be, t[ct], i, &z))goto cleanup;
    if (jpeg) {
      if (raw_jpeg(src + off, z, (uint16_t *)stage, need / 2, bits)) goto cleanup;
    } else if (comp == 1u)memcpy(stage, src + off, need);
    else if (comp == 32773u) {
      if (cats_tiff__packbits_strip_v955(src + off, z, stage, need, stage_row, stage_row, 0))goto cleanup;
    } else if (comp == 5u) {
      if (cats_tiff__lzw_decode_v956(src + off, z, stage, need, stage_row, stage_row, 0))goto cleanup;
    } else if (cats_exr_z__inflate(src + off, z, stage, need))goto cleanup;
    for (j = 0; j < rows; j++) {
      uint8_t*p = stage + (size_t)j * stage_row,*d;
      if (y + j >= h)continue;
      d = dst + (size_t)(y + j) * g.row + (size_t)x * ch * g.b;
      if (jpeg) {
        const uint16_t *samples = (const uint16_t *)p;
        for (uint32_t k = 0; k < vw; k++)
          cats_tiff_put_sample_v1744(d + 2u * k, 2, samples[k]);
      } else if (packed) {
        uint32_t val = 0, mask = (1u << bits) - 1;
        unsigned avail = 0;
        for (uint32_t k = 0; k < vw; k++) {
          while (avail < bits) { val = (val << 8) | *p++; avail += 8; }
          avail -= bits;
          cats_tiff_put_sample_v1744(d + 2u * k, 2, (val >> avail) & mask);
        }
      } else {
        cats_tiff_inverse_v1744(p, scratch, (size_t)g.bw * g.pc, g.pc, g.b, pred, be);
        if (planar == 1u)memcpy(d, p, (size_t)vw * ch * g.b);
        else for (uint32_t k = 0; k < vw; k++)memcpy(d + ((size_t)k * ch + plane) * g.b, p + (size_t)k * g.b, g.b);
      }
    }
  }
  memset(&info, 0, sizeof(info));
  info.image.width = w;
  info.image.height = h;
  info.image.channels = ch;
  info.image.bits = bits;
  info.image.sample_format = fmt;
  info.image.compression = comp;
  info.image.predictor = pred;
  info.image.big_endian = (unsigned)be;
  info.image.rows_per_strip = tiled ? 0u : g.bh;
  info.image.strips = tiled ? 0u : g.blocks;
  info.image.raw_bytes = g.raw;
  info.image.encoded_bytes = len;
  info.storage = tiled;
  info.planar = planar;
  info.tile_width = tiled ? tw : 0u;
  info.tile_height = tiled ? th : 0u;
  info.blocks = g.blocks;
  info.stored_raw_bytes = g.stored;
  *out = dst;
  *bytes = g.raw;
  if (report) * report = info;
  dst = NULL;
  rc = 0;
cleanup: free(dst);
  free(stage);
  free(scratch);
  return rc;
}
static inline int cats_tiff_decode_ifd_v1746(const uint8_t *src, size_t len, size_t ifd, unsigned big,
                                             int be, size_t max_raw, uint8_t **out, size_t *bytes,
                                             cats_tiff_storage_info_v1745 *report)
{
  return cats_tiff__decode_ifd_photo(src, len, ifd, big, be, max_raw, 0, NULL, out, bytes, report);
}
static inline int cats_tiff_decode_storage_v1745(const uint8_t*src, size_t len, size_t max_raw, uint8_t**out, size_t*bytes, cats_tiff_storage_info_v1745*report)
{
  unsigned big;
  int be;
  uint64_t first;
  if (len > UINT32_MAX || len > SIZE_MAX / 8u || cats_tiff_header_v1746(src, len, &big, &be, &first) || big || first > len)return -1;
  return cats_tiff_decode_ifd_v1746(src, len, (size_t)first, big, be, max_raw, out, bytes, report);
}
/* v1746: main-IFD multi-image TIFF / BigTIFF. Pages may have independent
 * dimensions, sample formats, compression and layouts. All output offsets
 * are absolute, including arrays of tile/strip offsets. No SDK dependency. */
#define CATS_TIFF_MAX_PAGES_V1746 65536u
typedef struct cats_tiff_page_input_v1746 {
  const uint8_t *pixels;
  size_t bytes, stride;
  cats_tiff_storage_config_v1745 config;
} cats_tiff_page_input_v1746;
typedef struct cats_tiff_document_info_v1746 {
  uint32_t pages;
  unsigned bigtiff, big_endian;
  size_t encoded_bytes;
} cats_tiff_document_info_v1746;
/* Scan the complete main chain with a fixed upper bound. A cyclic chain
 * cannot terminate and is rejected; reject obvious self-links immediately. */
static inline int cats_tiff_walk_v1746(const uint8_t*s, size_t len, uint32_t index, uint64_t*selected, cats_tiff_document_info_v1746*info)
{
  unsigned big;
  int be;
  uint64_t off, count, next, chosen = 0;
  uint32_t pages = 0;
  if (cats_tiff_header_v1746(s, len, &big, &be, &off) || (!big && len > UINT32_MAX))return -1;
  while (off) {
    if (pages >= CATS_TIFF_MAX_PAGES_V1746 || cats_tiff_dir_v1746(s, len, off, big, be, &count, &next) || !count || next == off)return -1;
    if (pages == index)chosen = off;
    pages++;
    off = next;
  }
  if (selected && !chosen)return -1;
  if (selected) * selected = chosen;
  if (info) {
    memset(info, 0, sizeof(*info));
    info->pages = pages;
    info->bigtiff = big;
    info->big_endian = (unsigned)be;
    info->encoded_bytes = len;
  }
  return 0;
}
static inline int cats_tiff_document_info_read_v1746(const uint8_t*s, size_t len, cats_tiff_document_info_v1746*info)
{
  if (!info)return -1;
  return cats_tiff_walk_v1746(s, len, 0u, NULL, info);
}
static inline int cats_tiff_decode_page_v1746(const uint8_t*s, size_t len, uint32_t page, size_t max_raw, uint8_t**out, size_t*bytes, cats_tiff_storage_info_v1745*report)
{
  cats_tiff_document_info_v1746 info;
  uint64_t selected;
  if (!out || !bytes || cats_tiff_walk_v1746(s, len, page, &selected, &info))return -1;
  return cats_tiff_decode_ifd_v1746(s, len, (size_t)selected, info.bigtiff, (int)info.big_endian, max_raw, out, bytes, report);
}
/* Relocate an internally encoded standalone LE page, already copied into
 * its final location. No recompression, no 32-bit narrowing in BigTIFF.
 * 'page' points to the IFD, not the standalone TIFF header. */
static inline int cats_tiff_rebase_page_v1746(uint8_t*page, size_t span, uint64_t base, unsigned big, uint64_t*link)
{
  size_t hs = big ? 16u : 8u, cs = big ? 8u : 2u, es = big ? 20u : 12u, os = big ? 8u : 4u;
  uint64_t delta = base - hs;
  uint64_t count = big ? cats_tiff_r64_v1746(page, 0) : cats_tiff__r16(page, 0), i;
  if (count > 1024u || span < cs + os || count > (span - cs - os) / es)return -1;
  for (i = 0; i < count; i++) {
    uint8_t*e = page + cs + (size_t)i * es,*v = e + (big ? 12u : 8u),*array = v;
    unsigned tag = cats_tiff__r16(e, 0), type = cats_tiff__r16(e + 2, 0), sz = type == 3u ? 2u : type == 4u ? 4u : type == 16u && big ? 8u : 0u;
    uint64_t n = big ? cats_tiff_r64_v1746(e + 4, 0) : cats_tiff__r32(e + 4, 0), j;
    if (!sz || !n || n > SIZE_MAX / sz)return -1;
    if (n > os / sz) {
      uint64_t p = big ? cats_tiff_r64_v1746(v, 0) : cats_tiff__r32(v, 0);
      if (p < hs || p - hs > span || n * sz > span - (size_t)(p - hs))return -1;
      array = page + (size_t)(p - hs);
      cats_tiff_write_offset_v1746(v, big, p + delta);
    }
    if (tag == 273u || tag == 324u) {
      if (sz != os)return -1;
      for (j = 0; j < n; j++) {
        uint8_t*q = array + (size_t)j * sz;
        uint64_t p = big ? cats_tiff_r64_v1746(q, 0) : cats_tiff__r32(q, 0);
        if (p < hs || p - hs >= span)return -1;
        cats_tiff_write_offset_v1746(q, big, p + delta);
      }
    }
  }
  *link = base + cs + (size_t)count * es;
  return 0;
}
/* Seekable sink API: one page at a time, true 64-bit absolute positions.
 * Sink returns 0 on success. A failed I/O poisons the writer; the caller
 * owns the sink and must discard/repair an incomplete file. Validation and
 * cap failures before I/O leave the writer and sink unchanged. */
typedef int (*cats_tiff_write_at_v1746)(void*, uint64_t, const uint8_t*, size_t);
typedef struct cats_tiff_document_writer_v1746 {
  cats_tiff_write_at_v1746 write_at;
  void *ctx;
  uint64_t bytes, link, max_bytes;
  uint32_t pages;
  unsigned bigtiff, failed;
} cats_tiff_document_writer_v1746;
static inline int cats_tiff_document_writer_init_v1746(cats_tiff_document_writer_v1746*w, unsigned big, uint64_t max_bytes, cats_tiff_write_at_v1746 write_at, void*ctx)
{
  if (!w || big > 1u || !write_at)return -1;
  memset(w, 0, sizeof(*w));
  w->bigtiff = big;
  w->max_bytes = max_bytes;
  w->write_at = write_at;
  w->ctx = ctx;
  return 0;
}
static inline int cats_tiff_document_writer_push_v1746(cats_tiff_document_writer_v1746*w, const cats_tiff_page_input_v1746*page, cats_tiff_storage_info_v1745*report)
{
  uint8_t*p = NULL, buf[8] = {0};
  size_t n = 0, hs, align;
  uint64_t base, end, link = 0;
  cats_tiff_storage_info_v1745 st;
  int rc;
  if (!w || !page || !w->write_at || w->failed || w->bigtiff > 1u || w->pages >= CATS_TIFF_MAX_PAGES_V1746)return -1;
  hs = w->bigtiff ? 16u : 8u;
  align = w->bigtiff ? 8u : 2u;
  rc = cats_tiff_encode_storage_fmt_v1746(page->pixels, page->bytes, page->stride, &page->config, w->bigtiff, &p, &n, &st);
  if (rc)return rc;
  if (!w->pages) {
    end = n;
    link = hs + (w->bigtiff ? 8u : 2u) + (w->bigtiff ? 20u : 12u) * (w->bigtiff ? cats_tiff_r64_v1746(p + hs, 0) : cats_tiff__r16(p + hs, 0));
    base = 0;
  } else {
    if (w->bytes > UINT64_MAX - (align - 1u)) {
      rc = -3;
      goto done;
    }
    base = (w->bytes + align - 1u) & ~(uint64_t)(align - 1u);
    if (n < hs || n - hs > UINT64_MAX - base) {
      rc = -3;
      goto done;
    }
    end = base + n - hs;
  }
  if ((!w->bigtiff && end > UINT32_MAX) || (w->max_bytes && end > w->max_bytes)) {
    rc = -3;
    goto done;
  }
  if (w->pages && cats_tiff_rebase_page_v1746(p + hs, n - hs, base, w->bigtiff, &link)) {
    rc = -1;
    goto done;
  }
  if (!w->pages) {
    if (w->write_at(w->ctx, 0, p, n))goto io_fail;
  } else {
    if (base > w->bytes && w->write_at(w->ctx, w->bytes, buf, (size_t)(base - w->bytes)))goto io_fail;
    if (w->write_at(w->ctx, base, p + hs, n - hs))goto io_fail;
    cats_tiff_write_offset_v1746(buf, w->bigtiff, base);
    if (w->write_at(w->ctx, w->link, buf, w->bigtiff ? 8u : 4u))goto io_fail;
  }
  w->bytes = end;
  w->link = link;
  w->pages++;
  if (report) * report = st;
  rc = 0;
  goto done;
io_fail: w->failed = 1;
  rc = -4;
done: free(p);
  return rc;
}
/* Whole-document memory API uses the same writer and a bounded sink. */
typedef struct cats_tiff_memory_sink_v1746 {
  uint8_t*p;
  size_t cap, max;
  int alloc_failed;
} cats_tiff_memory_sink_v1746;
static inline int cats_tiff_memory_write_v1746(void*ctx, uint64_t off, const uint8_t*p, size_t n)
{
  cats_tiff_memory_sink_v1746*m = (cats_tiff_memory_sink_v1746*)ctx;
  size_t end, cap;
  uint8_t*q;
  if (off > SIZE_MAX || n > SIZE_MAX - (size_t)off)return -1;
  end = (size_t)off + n;
  if (m->max && end > m->max)return -1;
  if (end > m->cap) {
    cap = end;
    if (m->cap <= SIZE_MAX - m->cap / 2u && m->cap + m->cap / 2u > cap)cap = m->cap + m->cap / 2u;
    if (m->max && cap > m->max)cap = end;
    q = (uint8_t*)realloc(m->p, cap);
    if (!q) {
      m->alloc_failed = 1;
      return -1;
    }
    m->p = q;
    m->cap = cap;
  }
  memcpy(m->p + (size_t)off, p, n);
  return 0;
}
static inline int cats_tiff_encode_document_v1746(const cats_tiff_page_input_v1746*pages, uint32_t count, unsigned big, size_t max_bytes, uint8_t**out, size_t*bytes, cats_tiff_document_info_v1746*report)
{
  cats_tiff_memory_sink_v1746 m;
  cats_tiff_document_writer_v1746 w;
  uint32_t i;
  int rc;
  if (!pages || !count || count > CATS_TIFF_MAX_PAGES_V1746 || big > 1u || !out || !bytes)return -1;
  memset(&m, 0, sizeof(m));
  m.max = max_bytes ? max_bytes : SIZE_MAX;
  if (!big && m.max > UINT32_MAX)m.max = UINT32_MAX;
  if (cats_tiff_document_writer_init_v1746(&w, big, m.max, cats_tiff_memory_write_v1746, &m))return -1;
  for (i = 0; i < count; i++) {
    rc = cats_tiff_document_writer_push_v1746(&w, pages + i, NULL);
    if (rc) {
      free(m.p);
      return m.alloc_failed ? -2 : rc;
    }
  }
  if (m.cap > (size_t)w.bytes) {
    uint8_t*q = (uint8_t*)realloc(m.p, (size_t)w.bytes);
    if (q)m.p = q;
  }
  if (report) {
    memset(report, 0, sizeof(*report));
    report->pages = count;
    report->bigtiff = big;
    report->encoded_bytes = (size_t)w.bytes;
  }
  *out = m.p;
  *bytes = (size_t)w.bytes;
  return 0;
}
#endif /* CATS_TIFF_STORAGE_V1745 */

#ifdef __cplusplus
}
#endif
#endif


#endif /* CATS_TIFF_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_TIFF_API_V1
#define CATS_TIFF_API_V1

/* width/height from the first IFD (tags 256 / 257) */
static inline int cats_tiff__dims(const uint8_t *s, size_t n, unsigned *w, unsigned *h)
{
  int be;
  uint32_t ifd, cnt, i;
#define CATS_T16(p) (be ? (unsigned)((p)[0] << 8 | (p)[1]) : (unsigned)((p)[0] | (p)[1] << 8))
#define CATS_T32(p) (be ? ((uint32_t)(p)[0] << 24 | (uint32_t)(p)[1] << 16 | (uint32_t)(p)[2] << 8 | (p)[3]) : ((uint32_t)(p)[0] | (uint32_t)(p)[1] << 8 | (uint32_t)(p)[2] << 16 | (uint32_t)(p)[3] << 24))
  if (n < 8) {
    return -1;
  }
  if (s[0] == 'I' && s[1] == 'I') {
    be = 0;
  } else if (s[0] == 'M' && s[1] == 'M') {
    be = 1;
  } else {
    return -1;
  }
  ifd = CATS_T32(s + 4);
  if (ifd > n || n - ifd < 2) {
    return -1;
  }
  cnt = CATS_T16(s + ifd);
  *w = *h = 0;
  for (i = 0; i < cnt && (size_t)ifd + 2 + (size_t)(i + 1) * 12 <= n; i++) {
    const uint8_t *e = s + ifd + 2 + (size_t)i * 12;
    unsigned tag = CATS_T16(e), type = CATS_T16(e + 2);
    uint32_t v = type == 3 ? CATS_T16(e + 8) : CATS_T32(e + 8);
    if (tag == 256) {
      *w = v;
    } else if (tag == 257) {
      *h = v;
    }
  }
#undef CATS_T16
#undef CATS_T32
  return *w && *h ? 0 : -1;
}
static inline int cats_tiff_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  unsigned w, h;
  cats_tiff_info ti;
  uint8_t *px;
  size_t stride;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (cats_tiff__dims(src, n, &w, &h)) {
    return CATS_ERR_FORMAT;
  }
  if (w > 65535u || h > 65535u) {
    return CATS_ERR_DECODE;
  }
  stride = (size_t)w * 4;
  px = (uint8_t *)malloc(stride * h + 64);
  if (!px) {
    return CATS_ERR_NOMEM;
  }
  memset(&ti, 0, sizeof ti);
  if (cats_tiff_decode(src, n, px, stride * h, stride, &ti) || !ti.channels || ti.channels > 4) {
    free(px);
    return CATS_ERR_DECODE;
  }
  stride = (size_t)ti.width * ti.channels;
  /* the decoder wrote rows with the stride we gave (w*4); repack to ch samples */
  {
    size_t y, x;
    uint8_t *packed = (uint8_t *)malloc((size_t)ti.width * ti.height * ti.channels + 4);
    if (!packed) {
      free(px);
      return CATS_ERR_NOMEM;
    }
    for (y = 0; y < ti.height; y++) {
      for (x = 0; x < (size_t)ti.width * ti.channels; x++) {
        packed[y * stride + x] = px[y * (size_t)w * 4 + x];
      }
    }
    free(px);
    px = packed;
  }
  rc = cats__image_alloc(out, ti.width, ti.height);
  if (!rc) {
    cats__expand_rgba(out, px, ti.channels);
  }
  free(px);
  return rc;
}

static inline int cats_tiff_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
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
  rc = cats_tiff_encode(px, (size_t)w * h * ch, w, h, ch, (size_t)w * ch, dst, cap, &wr);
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
#endif /* CATS_TIFF_API_V1 */

/* ==== cats common API (end) ==== */
