/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for png; source includes preserved.
 *
 * Basic usage:
 *	cats_image img;
 *	if (cats_png_image_decode(data, size, &img) == CATS_OK) {   // img.rgba is RGBA8, img.width x img.height
 *		...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_png_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_image_free(&img);
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_png_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_png_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossless; RGB or RGBA is chosen automatically.
 */
#ifndef CATS_PNG_SINGLE_DISTRIBUTION_V961
#define CATS_PNG_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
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

#ifndef CATS_NATIVE_PNG_H_P4
#define CATS_NATIVE_PNG_H_P4

#define CATS_NATIVE_PNG_HAS_DECODE_CHECKED 1
#endif /* CATS_NATIVE_PNG_H_P4 */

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

#ifndef CATS_NATIVE_PNG_H_P7
#define CATS_NATIVE_PNG_H_P7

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
#endif /* CATS_NATIVE_PNG_H_P7 */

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

#ifndef CATS_NATIVE_PNG_H_P10
#define CATS_NATIVE_PNG_H_P10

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
#endif /* CATS_NATIVE_PNG_H_P10 */

/* v1752: standard APNG rectangles, global indexed palettes, native 8/16-bit
 * direct color and size-measured SOURCE/NONE deltas. Allocating convenience
 * API; older caller-scratch PNG/APNG entry points remain unchanged. */
#include <stdlib.h>

#ifndef CATS_NATIVE_PNG_H_P11
#define CATS_NATIVE_PNG_H_P11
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
#endif /* CATS_NATIVE_PNG_H_P11 */

#ifdef __cplusplus
}
#endif

#endif /* CATS_PNG_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_COMMON_VIDEO_API_V1
#define CATS_COMMON_VIDEO_API_V1
/* frames of RGBA8, back to back: rgba = frames * width * height * 4 bytes (malloc) */
typedef struct {
  uint32_t width, height;
  uint32_t fps_num, fps_den;
  size_t frames;
  uint8_t *rgba;
} cats_video;
static inline void cats_video_free(cats_video *v)
{
  if (v) {
    free(v->rgba);
    memset(v, 0, sizeof *v);
  }
}
/* RGBA8 -> planar I420 (BT.601, limited range); chroma planes are rounded up for odd sizes */
static inline void cats__rgba_to_i420(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *yuv)
{
  uint32_t x, y, cw = (w + 1) / 2, ch = (h + 1) / 2;
  uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      const uint8_t *p = rgba + ((size_t)y * w + x) * 4;
      py[(size_t)y * w + x] = (uint8_t)(16 + ((66 * p[0] + 129 * p[1] + 25 * p[2] + 128) >> 8));
    }
  }
  for (y = 0; y < ch; y++) {
    for (x = 0; x < cw; x++) {
      int r = 0, g = 0, b = 0, n = 0, dy, dx;
      for (dy = 0; dy < 2; dy++) {
        for (dx = 0; dx < 2; dx++) {
          uint32_t sx = x * 2 + dx, sy = y * 2 + dy;
          if (sx < w && sy < h) {
            const uint8_t *p = rgba + ((size_t)sy * w + sx) * 4;
            r += p[0];
            g += p[1];
            b += p[2];
            n++;
          }
        }
      }
      r /= n;
      g /= n;
      b /= n;
      pu[(size_t)y * cw + x] = (uint8_t)(128 + ((-38 * r - 74 * g + 112 * b + 128) >> 8));
      pv[(size_t)y * cw + x] = (uint8_t)(128 + ((112 * r - 94 * g - 18 * b + 128) >> 8));
    }
  }
}
/* planar Y,U,V (8-bit, chroma subsampled by hs x vs) -> RGBA8, BT.601 limited range */
static inline void cats__planar_to_rgba(const uint8_t *yuv, uint32_t w, uint32_t h, unsigned hs, unsigned vs, uint8_t *rgba)
{
  uint32_t x, y, cw = (w + hs - 1) / hs, ch = (h + vs - 1) / vs;
  const uint8_t *py = yuv, *pu = yuv + (size_t)w * h, *pv = pu + (size_t)cw * ch;
  for (y = 0; y < h; y++) {
    for (x = 0; x < w; x++) {
      size_t c = (size_t)(y / vs) * cw + x / hs;
      int Y = py[(size_t)y * w + x] - 16, U = pu[c] - 128, V = pv[c] - 128, r, g, b;
      uint8_t *o = rgba + ((size_t)y * w + x) * 4;
      if (Y < 0) {
        Y = 0;
      }
      r = (298 * Y + 409 * V + 128) >> 8;
      g = (298 * Y - 100 * U - 208 * V + 128) >> 8;
      b = (298 * Y + 516 * U + 128) >> 8;
      o[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
      o[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
      o[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
      o[3] = 255;
    }
  }
}
#endif
#ifndef CATS_PNG_API_V1
#define CATS_PNG_API_V1

static inline int cats_png_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_native_png_info pi;
  uint8_t *work;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (cats_native_png__inspect(src, n, &pi, &n)) {
    return CATS_ERR_FORMAT;
  }
  rc = cats__image_alloc(out, pi.width, pi.height);
  if (rc) {
    return rc;
  }
  work = (uint8_t *)malloc(pi.work_required ? pi.work_required : 1);
  if (!work) {
    cats_image_free(out);
    return CATS_ERR_NOMEM;
  }
#ifdef CATS_NATIVE_PNG_HAS_DECODE_CHECKED
  rc = cats_native_png__decode_checked(src, n, out->rgba, work, pi);
#else
  /* Another single-header codec may have supplied an older PNG core. */
  rc = cats_png_decode(src, n, out->rgba, pi.rgba_required, work, pi.work_required, &pi);
#endif
  free(work);
  if (rc) {
    cats_image_free(out);
    return CATS_ERR_DECODE;
  }
  return CATS_OK;
}

static inline int cats_png_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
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
  rc = cats_png_encode(px, (size_t)w * ch, w, h, ch, dst, cap, &wr);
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

typedef struct {
  cats_video *v;
  size_t cap;
  double seconds;
  unsigned step;
  int nomem;
} cats_apng__frames;

static inline int cats_apng__on_frame(void *user, uint32_t index, const cats_apng_frame_v1752 *f, const uint8_t *px, size_t n)
{
  cats_apng__frames *s = (cats_apng__frames *)user;
  size_t pixels = (size_t)s->v->width * s->v->height, i;
  uint8_t *d;
  (void)index;
  if (!pixels || (n != pixels * 4 && n != pixels * 8)) {
    return -1;
  }
  if (s->v->frames == s->cap) {
    size_t cap = s->cap ? s->cap * 2 : 8;
    d = cap <= SIZE_MAX / 4 / pixels ? (uint8_t *)realloc(s->v->rgba, cap * pixels * 4) : NULL;
    if (!d) {
      s->nomem = 1;
      return -1;
    }
    s->v->rgba = d;
    s->cap = cap;
  }
  d = s->v->rgba + s->v->frames++ * pixels * 4;
  if (n == pixels * 4) {
    memcpy(d, px, n);
  } else {
    for (i = 0; i < pixels * 4; i++) {
      d[i] = px[i * 2]; /* 16-bit big-endian */
    }
  }
  s->seconds += f->delay_num ? (double)f->delay_num / (f->delay_den ? f->delay_den : 100) : 0.01;
  return 0;
}

/* APNG -> composited 8-bit frames at the average frame rate. */
static inline int cats_apng_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_apng__frames s;
  cats_apng_info_v1752 info;
  size_t at;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 33 || memcmp(src, "\x89PNG\r\n\x1a\n", 8)) {
    return CATS_ERR_FORMAT;
  }
  for (at = 8;;) { /* no acTL chunk before the image data: a still PNG */
    size_t len;
    if (n - at < 12 || !memcmp(src + at + 4, "IDAT", 4)) {
      return CATS_ERR_FORMAT;
    }
    if (!memcmp(src + at + 4, "acTL", 4)) {
      break;
    }
    len = (size_t)src[at] << 24 | (size_t)src[at + 1] << 16 | (size_t)src[at + 2] << 8 | src[at + 3];
    if (len > n - at - 12) {
      return CATS_ERR_FORMAT;
    }
    at += len + 12;
  }
  memset(&s, 0, sizeof s);
  s.v = out;
  out->width = (uint32_t)src[16] << 24 | (uint32_t)src[17] << 16 | (uint32_t)src[18] << 8 | src[19];
  out->height = (uint32_t)src[20] << 24 | (uint32_t)src[21] << 16 | (uint32_t)src[22] << 8 | src[23];
  if (cats_apng_decode_v1752(src, n, 0, cats_apng__on_frame, &s, &info) || !out->frames) {
    free(out->rgba);
    memset(out, 0, sizeof *out);
    return s.nomem ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  }
  out->fps_num = (uint32_t)(1000 * out->frames / s.seconds + 0.5);
  out->fps_den = 1000;
  if (!out->fps_num) {
    out->fps_num = 1;
  }
  return CATS_OK;
}

/* Looping lossless RGBA APNG; unchanged borders are cropped. */
static inline int cats_apng_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_apng_config_v1752 c;
  cats_apng_stats_v1752 st;
  uint32_t num, den;
  int rc;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height || !in->frames) {
    return CATS_ERR_ARG;
  }
  memset(&c, 0, sizeof c);
  c.width = in->width;
  c.height = in->height;
  c.color = 6;
  c.depth = 8;
  num = in->fps_num ? in->fps_num : 30;
  den = in->fps_num && in->fps_den ? in->fps_den : 1;
  while (num > 65535 || den > 65535) {
    num = (num + 1) / 2;
    den = (den + 1) / 2;
  }
  rc = cats_apng_encode_packed_v1752(&c, in->rgba, (size_t)in->width * in->height * 4 * in->frames, in->frames, NULL,
                                     (uint16_t)den, (uint16_t)num, 1, 0, 0, out, out_n, &st);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_PNG_API_V1 */

/* ==== cats common API (end) ==== */
