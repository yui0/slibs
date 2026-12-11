/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Radiance RGBE (.hdr/.pic), native C99 single header.
 * Scene-linear RGB float samples, top-left origin. No external SDK.
 * Reference: Radiance RGBE format (Greg Ward, Real Pixels); see also
 * https://github.com/storytold/craft-libs/tree/main/crates/hdr
 * No exposure/primaries adjustment. XYZE is not supported.
 *
 * Basic usage:
 *	// Native float API below; the common API tone-maps to 8-bit sRGB:
 *	// cats_hdr_image_decode/encode handle Radiance RGBE; cats_exr_image_decode/encode handle OpenEXR (8-bit sRGB tone mapping).
 *
 * Same API in every cats_*.h image codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_hdr_image_decode(const uint8_t *src, size_t n, cats_image *out);
 *	int cats_hdr_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 */
#ifndef CATS_HDR_H
#define CATS_HDR_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <float.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Limit 16,777,216 pixels, 65536 per axis; input stride/count in floats.
 * Output allocation belongs to caller (free). -1 malformed/invalid,
 * -2 allocation failure, -3 unsupported format or sample range. */
static inline int cats_hdr__shape(unsigned w, unsigned h)
{
  return w && h && w <= 65536u && h <= 65536u && (uint64_t)w * h <= 16777216u && (uint64_t)w * h <= SIZE_MAX / (3u * sizeof(float));
}
static inline int cats_hdr__pixel(const float *p, uint8_t *q)
{
  double m = 0;
  for (unsigned i = 0; i < 3; i++) {
    if (!isfinite(p[i]) || p[i] < 0)return -3;
    if (p[i] > m)m = p[i];
  }
  if (m < 1e-32) {
    memset(q, 0, 4);
    return 0;
  }
  int e = 0;
  frexp(m, &e);
  if (e > 127 || e < -127)return -3;
  double scale = ldexp(1.0, 8 - e);
  for (unsigned c = 0; c < 3; c++) {
    double v = p[c] * scale;
    q[c] = (uint8_t)(v >= 255 ? 255 : v);
  }
  q[3] = (uint8_t)(e + 128);
  return 0;
}
static inline int cats_hdr_encode(const float *rgb, size_t count, unsigned w, unsigned h, size_t stride, uint8_t **output, size_t *size)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (!output || !size || !rgb || !cats_hdr__shape(w, h) || stride < (size_t)w * 3u || (h > 1u && stride > (SIZE_MAX - (size_t)w * 3u) / (h - 1u)) || count < (size_t)(h - 1u) * stride + (size_t)w * 3u)return -1;
  int rle = w >= 8u && w <= 32767u;
  /* Literal-only worst case plus headers; greedy runs never increase this bound
   * by more than one code per literal byte. */
  size_t row = (size_t)w * (rle ? 8u : 4u) +4u;
  if (row > (SIZE_MAX - 128u) / h)return -1;
  uint8_t *b = (uint8_t*)malloc(row * h + 128u),*scan = (uint8_t*)malloc((size_t)w * 4u);
  if (!b || !scan) {
    free(b);
    free(scan);
    return -2;
  }
  int head = snprintf((char*)b, 128, "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %u +X %u\n", h, w);
  if (head < 0 || head >= 128) {
    free(b);
    free(scan);
    return -1;
  }
  size_t n = (size_t)head;
  for (unsigned y = 0; y < h; y++) {
    for (unsigned x = 0; x < w; x++) {
      int rc = cats_hdr__pixel(rgb + (size_t)y * stride + 3u * x, scan + 4u * x);
      if (rc) {
        free(b);
        free(scan);
        return rc;
      }
    }
    if (!rle) {
      memcpy(b + n, scan, (size_t)w * 4u);
      n += (size_t)w * 4u;
      continue;
    }
    b[n++] = 2;
    b[n++] = 2;
    b[n++] = (uint8_t)(w >> 8);
    b[n++] = (uint8_t)w;
    for (unsigned c = 0; c < 4; c++)for (unsigned x = 0; x < w;) {
        unsigned run = 1;
        while (run < 127u && x + run < w && scan[4u * (x + run) + c] == scan[4u * x + c])run++;
        if (run >= 4) {
          b[n++] = (uint8_t)(128u+run);
          b[n++] = scan[4u * x + c];
          x += run;
          continue;
        }
        unsigned start = x++;
        while (x < w && x - start < 128u) {
          unsigned k = 1;
          while (k < 4u && x + k < w && scan[4u * (x + k) + c] == scan[4u * x + c])k++;
          if (k == 4u)break;
          x++;
        }
        b[n++] = (uint8_t)(x - start);
        for (unsigned i = start; i < x; i++)b[n++] = scan[4u * i + c];
      }
  }
  free(scan);
  *output = b;
  *size = n;
  return 0;
}
static inline int cats_hdr__line(const uint8_t *b, size_t size, size_t *pos, const uint8_t **line, size_t *len)
{
  size_t start = *pos, end = start;
  while (end < size && end < 65536u && b[end] != '\n')end++;
  if (end == size || end == 65536u)return -1;
  *pos = end + 1;
  *line = b + start;
  *len = end - start;
  if (*len && b[end - 1] == '\r')--*len;
  return 0;
}
static inline int cats_hdr__scan(const uint8_t *b, size_t size, size_t *pos, uint8_t *line, unsigned n)
{
  size_t p = *pos;
  if (size - p < 4u)return -1;
  if (n >= 8u && n <= 32767u && b[p] == 2 && b[p + 1] == 2 && !(b[p + 2] & 128)) {
    if (((unsigned)b[p + 2] * 256u+b[p + 3]) != n)return -1;
    p += 4;
    for (unsigned c = 0; c < 4; c++)for (unsigned x = 0; x < n;) {
        if (p == size)return -1;
        unsigned k = b[p++];
        if (!k)return -1;
        if (k > 128u) {
          k -= 128u;
          if (k > n - x || p == size)return -1;
          uint8_t v = b[p++];
          while (k--)line[4u * (x++) + c] = v;
        } else {
          if (k > n - x || k > size - p)return -1;
          while (k--)line[4u * (x++) + c] = b[p++];
        }
      }
  } else {
    unsigned shift = 0;
    for (unsigned x = 0; x < n;) {
      if (size - p < 4u)return -1;
      const uint8_t *v = b + p;
      p += 4u;
      if (v[0] == 1 && v[1] == 1 && v[2] == 1) {
        if (!x || shift >= 32u)return -1;
        uint64_t k = (uint64_t)v[3] << shift;
        if (k > n - x)return -1;
        while (k--) {
          memcpy(line + 4u * x, line + 4u * (x - 1u), 4u);
          x++;
        }
        shift += 8u;
      } else {
        memcpy(line + 4u * x, v, 4u);
        x++;
        shift = 0;
      }
    }
  }
  *pos = p;
  return 0;
}
static inline int cats_hdr__axis(const char **p, unsigned *axis, unsigned *positive, unsigned *n)
{
  const char *s = *p;
  while (*s == ' ' || *s == '\t')s++;
  if (*s != '+' && *s != '-')return -1;
  *positive = *s++ == '+';
  if (*s != 'X' && *s != 'Y')return -1;
  *axis = *s++ == 'X';
  if (*s != ' ' && *s != '\t')return -1;
  while (*s == ' ' || *s == '\t')s++;
  unsigned v = 0;
  while (*s >= '0' && *s <= '9') {
    if (v > 65536u / 10u)return -1;
    v = v * 10u+(unsigned)(*s++ -'0');
  }
  if (!v || v > 65536u)return -1;
  *n = v;
  *p = s;
  return 0;
}
/* Decode flat, old RGBE runs and new channel RLE; all eight axis orders.
 * max_pixels=0 uses built-in cap; nonzero can impose a stricter limit. */
static inline int cats_hdr_decode(const uint8_t *b, size_t size, size_t max_pixels, float **rgb, unsigned *w, unsigned *h)
{
  if (rgb) * rgb = NULL;
  if (w) * w = 0;
  if (h) * h = 0;
  if (!b || !rgb || !w || !h)return -1;
  size_t pos = 0, len = 0;
  const uint8_t *line = NULL;
  if (cats_hdr__line(b, size, &pos, &line, &len) || !((len == 10u && !memcmp(line, "#?RADIANCE", 10)) || (len == 6u && !memcmp(line, "#?RGBE", 6))))return -1;
  int format = 0;
  for (;;) {
    if (cats_hdr__line(b, size, &pos, &line, &len))return -1;
    if (!len)break;
    if (len >= 7u && !memcmp(line, "FORMAT=", 7)) {
      if (len != 22u || memcmp(line + 7, "32-bit_rle_rgbe", 15))return -3;
      format = 1;
    }
  }
  if (!format || cats_hdr__line(b, size, &pos, &line, &len) || len >= 128u || memchr(line, 0, len))return -1;
  char res[128];
  memcpy(res, line, len);
  res[len] = 0;
  const char *p = res;
  unsigned a[2], positive[2], n[2];
  if (cats_hdr__axis(&p, a, positive, n) || cats_hdr__axis(&p, a + 1, positive + 1, n + 1) || a[0] == a[1])return -1;
  while (*p == ' ' || *p == '\t')p++;
  if (*p)return -1;
  unsigned width = a[0] ? n[0] : n[1], height = a[0] ? n[1] : n[0];
  size_t pixels = (size_t)width * height;
  if (!cats_hdr__shape(width, height) || (max_pixels && pixels > max_pixels))return -1;
  uint8_t *scan = (uint8_t*)malloc((size_t)n[1] * 4u);
  if (!scan)return -2;
  size_t start = pos;
  for (unsigned j = 0; j < n[0]; j++)if (cats_hdr__scan(b, size, &pos, scan, n[1])) {
      free(scan);
      return -1;
    }
  float *out = (float*)malloc(pixels * 3u * sizeof(float));
  if (!out) {
    free(scan);
    return -2;
  }
  pos = start;
  for (unsigned j = 0; j < n[0]; j++) {
    if (cats_hdr__scan(b, size, &pos, scan, n[1])) {
      free(out);
      free(scan);
      return -1;
    }
    for (unsigned i = 0; i < n[1]; i++) {
      unsigned k[2] = {j, i}, xy[2] = {0, 0};
      for (unsigned t = 0; t < 2; t++)xy[a[t] ? 0 : 1] = (positive[t] == a[t]) ? k[t] : n[t] - 1u-k[t];
      float *d = out + 3u * ((size_t)xy[1] * width + xy[0]);
      const uint8_t *s = scan + 4u * i;
      for (unsigned c = 0; c < 3; c++)d[c] = s[3] ? ldexpf((float)s[c], (int)s[3] - 136) : 0.f;
    }
  }
  free(scan);
  *rgb = out;
  *w = width;
  *h = height;
  return 0;
}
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

/* v1710: lossless DPX and OpenEXR raster formats. All RAW samples are
 * interleaved top-left, little endian. No color/transfer conversion.
 * Output allocated on success; output arguments unchanged on failure. */
static inline uint32_t cats_raster__get32(const uint8_t *p, unsigned le)
{
  return le ? ((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24) : ((uint32_t)p[3] | (uint32_t)p[2] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[0] << 24);
}
static inline unsigned cats_raster__get16(const uint8_t *p, unsigned le)
{
  return le ? (unsigned)p[0] | (unsigned)p[1] << 8 : (unsigned)p[1] | (unsigned)p[0] << 8;
}
static inline void cats_raster__put32(uint8_t *p, uint32_t v, unsigned le)
{
  for (unsigned i = 0; i < 4; i++)p[le ? i : 3 - i] = (uint8_t)(v >> (8 * i));
}
static inline void cats_raster__put16(uint8_t *p, unsigned v, unsigned le)
{
  p[le ? 0 : 1] = (uint8_t)v;
  p[le ? 1 : 0] = (uint8_t)(v >> 8);
}
static inline uint64_t cats_raster__get64(const uint8_t *p)
{
  return cats_raster__get32(p, 1) | (uint64_t)cats_raster__get32(p + 4, 1) << 32;
}
static inline void cats_raster__put64(uint8_t *p, uint64_t v)
{
  cats_raster__put32(p, (uint32_t)v, 1);
  cats_raster__put32(p + 4, (uint32_t)(v >> 32), 1);
}
static inline int64_t cats_raster__signed32(uint32_t v)
{
  return v <= INT32_MAX ? (int64_t)v : (int64_t)v - INT64_C(4294967296);
}
typedef struct cats_dpx_config_v1710 {
  unsigned width, height, channels, depth, little_endian, packing;
} cats_dpx_config_v1710;
/* 8/16 bit: packed (0); 10/12 bit RGB: packed (0), filled A (1) or B (2).
 * Filled B is legacy DPX, not part of the modern core set. */
static inline size_t cats_dpx_input_bytes_v1710(const cats_dpx_config_v1710 *c)
{
  if (!c || !cats_hdr__shape(c->width, c->height) || c->little_endian > 1 || !(c->channels == 1 || c->channels == 3 || c->channels == 4))return 0;
  if (c->depth == 8 || c->depth == 16) {
    if (c->packing)return 0;
  } else if (c->depth == 10 || c->depth == 12) {
    if (c->channels != 3 || c->packing > 2)return 0;
  } else return 0;
  return (size_t)c->width * c->height * c->channels * (c->depth == 8 ? 1u : 2u);
}
static inline size_t cats_dpx__row1710(const cats_dpx_config_v1710 *c)
{
  if (!c->packing && (c->depth == 10 || c->depth == 12))return ((size_t)c->width * c->channels * c->depth + 31u) / 32u * 4u;
  return (size_t)c->width * (c->depth == 10 ? 4u : c->channels * (c->depth == 8 ? 1u : 2u));
}
static inline int cats_dpx_encode_v1710(const uint8_t *raw, size_t n, const cats_dpx_config_v1710 *c, uint8_t **out, size_t *on)
{
  size_t need = cats_dpx_input_bytes_v1710(c);
  if (!need || n != need || !raw || !out || !on)return -1;
  unsigned le = c->little_endian, depth = c->depth, channels = c->channels;
  size_t row = cats_dpx__row1710(c), pad = (4u-row % 4u) % 4u, wire = 1664u+(row + pad) * c->height;
  if (wire > UINT32_MAX)return -1;
  if (depth == 10 || depth == 12)for (size_t i = 0; i < n; i += 2)if (cats_raster__get16(raw + i, 1) >= (1u << depth))return -1;
  uint8_t *b = (uint8_t*)calloc(wire, 1);
  if (!b)return -2;
  memcpy(b, le ? "XPDS" : "SDPX", 4);
  memcpy(b + 8, "V2.0", 4);
  cats_raster__put32(b + 4, 1664, le);
  cats_raster__put32(b + 16, (uint32_t)wire, le);
  cats_raster__put32(b + 20, 1, le);
  cats_raster__put32(b + 24, 1664, le);
  memcpy(b + 160, "cats-codec-lib", 14);
  cats_raster__put32(b + 660, UINT32_MAX, le);
  cats_raster__put16(b + 770, 1, le);
  cats_raster__put32(b + 772, c->width, le);
  cats_raster__put32(b + 776, c->height, le);
  cats_raster__put32(b + 792, (1u << depth) -1u, le);
  cats_raster__put32(b + 796, 0x3f800000u, le);
  b[800] = (uint8_t)(channels == 1 ? 6 : channels == 3 ? 50 : 51);
  b[801] = 2;
  b[802] = 0;
  b[803] = (uint8_t)depth;
  cats_raster__put16(b + 804, c->packing, le);
  cats_raster__put32(b + 808, 1664, le);
  cats_raster__put32(b + 812, (uint32_t)pad, le);
  cats_raster__put32(b + 1424, c->width, le);
  cats_raster__put32(b + 1428, c->height, le);
  memset(b + 1620, 255, 8);
  cats_raster__put32(b + 1628, 1, le);
  cats_raster__put32(b + 1632, 1, le);
  for (unsigned y = 0; y < c->height; y++) {
    uint8_t *d = b + 1664u+(row + pad) * y;
    const uint8_t *s = raw + (size_t)y * c->width * channels * (depth == 8 ? 1u : 2u);
    if (depth == 8)memcpy(d, s, row);
    else if (!c->packing && (depth == 10 || depth == 12)) {
      uint64_t bits = 0;
      unsigned count = 0;
      size_t pos = 0;
      for (size_t i = 0; i < (size_t)c->width * channels; i++) {
        bits |= (uint64_t)cats_raster__get16(s + 2 * i, 1) << count;
        count += depth;
        if (count >= 32) {
          cats_raster__put32(d + pos, (uint32_t)bits, le);
          pos += 4;
          bits >>= 32;
          count -= 32;
        }
      }
      if (count)cats_raster__put32(d + pos, (uint32_t)bits, le);
    } else if (depth == 10) {
      for (unsigned x = 0; x < c->width; x++) {
        uint32_t v = (uint32_t)cats_raster__get16(s + 6u * x, 1) << 20 | (uint32_t)cats_raster__get16(s + 6u * x + 2, 1) << 10 | cats_raster__get16(s + 6u * x + 4, 1);
        cats_raster__put32(d + 4u * x, v << (c->packing == 1 ? 2 : 0), le);
      }
    } else {
      for (size_t i = 0; i < row; i += 2)cats_raster__put16(d + i, cats_raster__get16(s + i, 1) << (depth == 12 && c->packing == 1 ? 4 : 0), le);
    }
  }
  *out = b;
  *on = wire;
  return 0;
}
static inline int cats_dpx_decode_v1710(const uint8_t *b, size_t n, size_t max_pixels, cats_dpx_config_v1710 *info, uint8_t **out, size_t *on)
{
  if (!b || n < 1664 || !info || !out || !on)return -1;
  unsigned le;
  if (!memcmp(b, "XPDS", 4))le = 1;
  else if (!memcmp(b, "SDPX", 4))le = 0;
  else return -1;
  if (memcmp(b + 8, "V1.0", 4) && memcmp(b + 8, "V2.0", 4))return -3;
  unsigned orient = cats_raster__get16(b + 768, le), desc = b[800];
  if (orient > 3 || cats_raster__get16(b + 770, le) != 1 || cats_raster__get32(b + 780, le) != 0 || cats_raster__get16(b + 806, le) != 0 || cats_raster__get32(b + 660, le) != UINT32_MAX)return -3;
  cats_dpx_config_v1710 c = {cats_raster__get32(b + 772, le), cats_raster__get32(b + 776, le), desc == 6 ? 1u : desc == 50 ? 3u : desc == 51 ? 4u : 0u, b[803], le, cats_raster__get16(b + 804, le)};
  size_t need = cats_dpx_input_bytes_v1710(&c);
  if (!need)return -3;
  if (max_pixels && (size_t)c.width * c.height > max_pixels)return -1;
  uint32_t file = cats_raster__get32(b + 16, le), off = cats_raster__get32(b + 808, le), base = cats_raster__get32(b + 4, le), pad = cats_raster__get32(b + 812, le), endpad = cats_raster__get32(b + 816, le);
  if (off == UINT32_MAX || !off)off = base;
  if (pad == UINT32_MAX)pad = 0;
  if (endpad == UINT32_MAX)endpad = 0;
  size_t row = cats_dpx__row1710(&c);
  /* Some writers align each scanline to four bytes but leave EOL padding 0.
   * Accept that layout only when the single-element file size proves it. */
  size_t align = (4u-row % 4u) % 4u;
  uint64_t actual = file != UINT32_MAX && file != 0 ? file : n;
  if (!pad && align && actual == (uint64_t)off + (uint64_t)(row + align) * c.height + endpad)pad = (uint32_t)align;
  size_t stride = (size_t)pad + row;
  if (off < 1664 || off < base || off > n || stride < row || (uint64_t)stride * c.height + endpad > n - off || (file != UINT32_MAX && file != 0 && (file > n || file < (uint64_t)off + (uint64_t)stride * c.height + endpad)))return -1;
  uint8_t *p = (uint8_t*)malloc(need);
  if (!p)return -2;
  unsigned step = c.channels * (c.depth == 8 ? 1u : 2u);
  for (unsigned y = 0; y < c.height; y++) {
    const uint8_t *s = b + off + (size_t)y * stride;
    uint8_t *d = p + (size_t)(orient & 2u ? c.height - 1 - y : y) * c.width * step;
    if (!c.packing && (c.depth == 10 || c.depth == 12)) {
      uint64_t bits = 0;
      unsigned count = 0;
      size_t at = 0;
      unsigned mask = (1u << c.depth) -1u;
      for (unsigned x = 0; x < c.width; x++) {
        uint8_t *t = d + (size_t)(orient & 1u ? c.width - 1 - x : x) * step;
        for (unsigned k = 0; k < c.channels; k++) {
          if (count < c.depth) {
            bits |= (uint64_t)cats_raster__get32(s + at, le) << count;
            at += 4;
            count += 32;
          }
          cats_raster__put16(t + 2 * k, (unsigned)bits & mask, 1);
          bits >>= c.depth;
          count -= c.depth;
        }
      }
      continue;
    }
    for (unsigned x = 0; x < c.width; x++) {
      uint8_t *t = d + (size_t)(orient & 1u ? c.width - 1 - x : x) * step;
      if (c.depth == 8)memcpy(t, s + (size_t)x * step, step);
      else if (c.depth == 10) {
        uint32_t v = cats_raster__get32(s + 4u * x, le) >> (c.packing == 1 ? 2 : 0);
        for (unsigned k = 0; k < 3; k++)cats_raster__put16(t + 2u * k, (v >> (20 - 10 * k)) & 1023u, 1);
      } else for (unsigned k = 0; k < c.channels; k++)cats_raster__put16(t + 2u * k, (cats_raster__get16(s + (size_t)x * step + 2u * k, le) >> (c.depth == 12 && c.packing == 1 ? 4 : 0)) & ((1u << c.depth) -1u), 1);
    }
  }
  *info = c;
  *out = p;
  *on = need;
  return 0;
}

/* v1747: single-element DPX raster and standard scanline RLE.
 * Raw data is in descriptor component order, top-left, LE code values:
 * Y; RGB; RGBA; ABGR; CbY0CrY1; CbY0A0CrY1A1; CbYCr; CbYCrA.
 * 10/12-bit values are right-justified uint16, not scaled. Float32/64
 * are uncompressed IEEE binary data, preserved bitwise. No color conversion.
 * SMPTE 268M-2003 tables 1, 3B/C and annex C; legacy packing 2 read/write.
 * This is a new API; the v1710 DPX functions and wire output are unchanged. */
typedef struct cats_dpx_extended_config_v1747 {
  unsigned width, height, descriptor, depth, little_endian, packing, encoding;
  unsigned transfer, colorimetric; /* ST 268 table 5, 0..12; 0 user-defined */
  size_t max_bytes; /* 0: no user cap; internal raw limit 128 MiB */
} cats_dpx_extended_config_v1747;
typedef struct cats_dpx_extended_info_v1747 {
  cats_dpx_extended_config_v1747 config;
  size_t raw_bytes, encoded_bytes;
  unsigned candidates;
} cats_dpx_extended_info_v1747;
/* One RLE pixel group is two picture elements for 4:2:2. */
static inline unsigned cats_dpx__group1747(unsigned d, unsigned *span)
{
  *span = 1;
  if (d <= 4 || d == 6 || d == 8)return 1;
  if (d == 50 || d == 102)return 3;
  if (d == 51 || d == 52 || d == 103)return 4;
  if (d == 100 || d == 101) {
    *span = 2;
    return d == 100 ? 4u : 6u;
  }
  if (d >= 150 && d <= 156)return d - 148u;
  return 0;
}
static inline size_t cats_dpx_extended_input_bytes_v1747(const cats_dpx_extended_config_v1747 *c)
{
  unsigned span = 0, g;
  if (!c || !cats_hdr__shape(c->width, c->height) || c->little_endian > 1 || c->encoding > 2 || c->transfer > 12 || c->colorimetric > 12)return 0;
  g = cats_dpx__group1747(c->descriptor, &span);
  if (!g || c->width % span)return 0;
  if (c->depth == 10 || c->depth == 12) {
    if (c->packing > 2)return 0;
  } else if (c->depth == 8 || c->depth == 16) {
    if (c->packing)return 0;
  } else if (c->depth == 32 || c->depth == 64) {
    if (c->packing || c->encoding)return 0;
  } else return 0;
  unsigned step = c->depth == 8 ? 1u : c->depth <= 16 ? 2u : c->depth / 8u;
  uint64_t n = (uint64_t)(c->width / span) * c->height * g * step;
  return n <= 128u * 1024u * 1024u && n <= SIZE_MAX ? (size_t)n : 0;
}
/* RLE and raw share the same datum packing. Packed 10/12 use the legacy
 * low-bit-first datum convention; filled 10 uses the common RGB order
 * (first component in the high slot) for descriptors 50..52, and Annex C
 * low slot first for other descriptors. 8/12-filled/16 use sample order. */
typedef struct cats_dpx__writer1747 {
  uint8_t *p;
  size_t n;
  uint64_t acc;
  unsigned bits, slot, depth, packing, le, high;
} cats_dpx__writer1747;
static inline void cats_dpx__put_word1747(cats_dpx__writer1747 *s)
{
  if (s->p)cats_raster__put32(s->p + s->n, (uint32_t)s->acc, s->le);
  s->n += 4;
}
static inline void cats_dpx__write1747(cats_dpx__writer1747 *s, unsigned v)
{
  if (s->depth == 8) {
    if (s->p)s->p[s->n] = (uint8_t)v;
    s->n++;
  } else if (s->depth == 16 || (s->depth == 12 && s->packing)) {
    if (s->p)cats_raster__put16(s->p + s->n, v << (s->depth==12&&s->packing == 1 ? 4 : 0), s->le);
    s->n += 2;
  } else if (s->depth == 10 && s->packing) {
    s->acc |= (uint64_t)v << ((s->high?20u-10u*s->slot:10u*s->slot) + (s->packing == 1 ? 2u : 0u));
    if (++s->slot == 3) {
      cats_dpx__put_word1747(s);
      s->acc = 0;
      s->slot = 0;
    }
  } else {
    s->acc |= (uint64_t)v << s->bits;
    s->bits += s->depth;
    if (s->bits >= 32) {
      cats_dpx__put_word1747(s);
      s->acc >>= 32;
      s->bits -= 32;
    }
  }
}
static inline void cats_dpx__endrow1747(cats_dpx__writer1747 *s)
{
  if (s->slot || s->bits)cats_dpx__put_word1747(s);
  size_t pad = (4u-s->n % 4u) % 4u;
  if (s->p && pad)memset(s->p + s->n, 0, pad);
  s->n += pad;
  s->acc = 0;
  s->bits = 0;
  s->slot = 0;
}
static inline void cats_dpx__pixel1747(cats_dpx__writer1747 *s, const uint8_t *p, unsigned g, unsigned step)
{
  for (unsigned k = 0; k < g; k++)cats_dpx__write1747(s, step == 1 ? p[k] : cats_raster__get16(p + 2u * k, 1));
}
/* Exact minimum datum count per scanline. Every legal literal packet has
 * cost 1+group*count; every repeated packet costs 1+group. A monotone
 * deque minimizes literal cost over the flag-width sliding window. Prefix
 * optimum is nondecreasing (truncate the last packet), so the earliest
 * available equal-run prefix also minimizes repeat cost. O(width) time,
 * O(width) scratch. Wire row size is monotone in datum count. */
static inline unsigned cats_dpx__plan1747(const uint8_t *row, unsigned w, unsigned pixel, unsigned g, unsigned maxrun, uint32_t *dp, uint32_t *choice, uint32_t *q)
{
  unsigned head = 0, tail = 0, start = 0;
  dp[0] = 0;
  for (unsigned i = 1; i <= w; i++) {
    unsigned j = i - 1, lo = i > maxrun ? i - maxrun : 0;
    int32_t v = (int32_t)dp[j] - (int32_t)(j * g);
    while (tail > head) {
      unsigned k = q[tail - 1];
      if ((int32_t)dp[k] - (int32_t)(k * g) < v)break;
      tail--;
    }
    q[tail++] = j;
    while (q[head] < lo)head++;
    j = q[head];
    dp[i] = dp[j] + 1u+(i - j) * g;
    choice[i] = 2u * (i - j);
    if (i == 1 || memcmp(row + (size_t)(i - 1) * pixel, row + (size_t)(i - 2) * pixel, pixel))start = i - 1;
    j = start > lo ? start : lo;
    if (i - j >= 2 && dp[j] + 1u+g < dp[i]) {
      dp[i] = dp[j] + 1u+g;
      choice[i] = 2u * (i - j) +1u;
    }
  }
  unsigned n = 0;
  for (unsigned i = w; i;) {
    unsigned flag = choice[i];
    q[n++] = flag;
    i -= flag >> 1;
  }
  return n;
}
static inline size_t cats_dpx__image1747(const uint8_t *raw, const cats_dpx_extended_config_v1747 *c, unsigned rle, uint8_t *dst, uint32_t *work)
{
  unsigned span, g = cats_dpx__group1747(c->descriptor, &span), w = c->width / span;
  if (c->depth >= 32) {
    unsigned step = c->depth / 8u;
    size_t n = (size_t)w * c->height * g * step;
    if (dst) {
      if (c->little_endian)memcpy(dst, raw, n);
      else for (size_t i = 0; i < n; i += step)for (unsigned j = 0; j < step; j++)dst[i + j] = raw[i + step - 1u-j];
    }
    return n;
  }
  unsigned step = c->depth == 8 ? 1u : 2u, pixel = g * step, maxrun = (1u << (c->depth - 1)) - 1u;
  cats_dpx__writer1747 s = {dst, 0, 0, 0, 0, c->depth, c->packing, c->little_endian, c->descriptor >= 50 && c->descriptor <= 52};
  for (unsigned y = 0; y < c->height; y++) {
    const uint8_t *p = raw + (size_t)y * w * pixel;
    if (!rle) {
      for (unsigned x = 0; x < w; x++)cats_dpx__pixel1747(&s, p + (size_t)x * pixel, g, step);
    } else {
      uint32_t *dp = work,*choice = work + w + 1u,*q = choice + w + 1u;
      unsigned packets = cats_dpx__plan1747(p, w, pixel, g, maxrun, dp, choice, q), x = 0;
      while (packets) {
        unsigned flag = q[--packets], count = flag >> 1;
        cats_dpx__write1747(&s, flag);
        for (unsigned j = 0; j < ((flag & 1u) ? 1u : count); j++)cats_dpx__pixel1747(&s, p + (size_t)(x + j) * pixel, g, step);
        x += count;
      }
    }
    cats_dpx__endrow1747(&s);
  }
  return s.n;
}
/* encoding=0 raw, 1 RLE, 2 exact minimum. Allocation only for winner. */
static inline int cats_dpx_encode_extended_v1747(const uint8_t *raw, size_t n, const cats_dpx_extended_config_v1747 *c, uint8_t **out, size_t *on, cats_dpx_extended_info_v1747 *info)
{
  size_t need = cats_dpx_extended_input_bytes_v1747(c);
  if (!need || !raw || n != need || !out || !on)return -1;
  if (c->depth == 10 || c->depth == 12)for (size_t i = 0; i < n; i += 2)if (cats_raster__get16(raw + i, 1) >= (1u << c->depth))return -1;
  unsigned rle = c->encoding == 1, le = c->little_endian;
  uint32_t *work = NULL;
  if (c->encoding) {
    work = (uint32_t*)malloc(3u * ((size_t)c->width + 1u) * sizeof(*work));
    if (!work)return -2;
  }
  size_t bytes = cats_dpx__image1747(raw, c, rle, NULL, work);
  if (c->encoding == 2) {
    size_t z = cats_dpx__image1747(raw, c, 1, NULL, work);
    if (z < bytes) {
      rle = 1;
      bytes = z;
    }
  }
  if (bytes > UINT32_MAX - 1664u || bytes > SIZE_MAX - 1664u) {
    free(work);
    return -3;
  }
  size_t wire = 1664u+bytes;
  if (c->max_bytes && wire > c->max_bytes) {
    free(work);
    return -3;
  }
  uint8_t *b = (uint8_t*)calloc(wire, 1);
  if (!b) {
    free(work);
    return -2;
  }
  memcpy(b, le ? "XPDS" : "SDPX", 4);
  memcpy(b + 8, "V2.0", 4);
  cats_raster__put32(b + 4, 1664, le);
  cats_raster__put32(b + 16, (uint32_t)wire, le);
  cats_raster__put32(b + 20, 1, le);
  cats_raster__put32(b + 24, 1664, le);
  memcpy(b + 160, "cats-codec-lib", 14);
  cats_raster__put32(b + 660, UINT32_MAX, le);
  cats_raster__put16(b + 770, 1, le);
  cats_raster__put32(b + 772, c->width, le);
  cats_raster__put32(b + 776, c->height, le);
  /* No assumed calibration/range: the four optional reference fields are undefined. */
  memset(b + 784, 255, 16);
  b[800] = (uint8_t)c->descriptor;
  b[801] = (uint8_t)c->transfer;
  b[802] = (uint8_t)c->colorimetric;
  b[803] = (uint8_t)c->depth;
  cats_raster__put16(b + 804, c->packing, le);
  cats_raster__put16(b + 806, rle, le);
  cats_raster__put32(b + 808, 1664, le);
  memset(b + 1416, 255, 8);
  cats_raster__put32(b + 1424, c->width, le);
  cats_raster__put32(b + 1428, c->height, le);
  memset(b + 1620, 255, 8);
  cats_raster__put32(b + 1628, 1, le);
  cats_raster__put32(b + 1632, 1, le);
  memset(b + 1636, 255, 8);
  size_t written = cats_dpx__image1747(raw, c, rle, b + 1664, work);
  free(work);
  if (written != bytes) {
    free(b);
    return -1;
  }
  if (info) {
    cats_dpx_extended_info_v1747 i = {*c, need, wire, c->encoding == 2 ? 2u : 1u};
    i.config.encoding = rle;
    *info = i;
  }
  *out = b;
  *on = wire;
  return 0;
}
typedef struct cats_dpx__reader1747 {
  const uint8_t *p;
  size_t n, pos;
  uint64_t acc;
  unsigned bits, slot, depth, packing, le, high;
} cats_dpx__reader1747;
static inline int cats_dpx__read1747(cats_dpx__reader1747 *s, unsigned *v)
{
  unsigned mask = (1u << s->depth) -1u;
  if (s->depth == 8) {
    if (s->pos >= s->n)return -1;
    *v = s->p[s->pos++];
  } else if (s->depth == 16 || (s->depth == 12 && s->packing)) {
    if (s->n - s->pos < 2)return -1;
    *v = (cats_raster__get16(s->p + s->pos, s->le) >> (s->depth == 12 && s->packing == 1 ? 4 : 0))&mask;
    s->pos += 2;
  } else if (s->depth == 10 && s->packing) {
    if (!s->slot) {
      if (s->n - s->pos < 4)return -1;
      s->acc = cats_raster__get32(s->p + s->pos, s->le);
      s->pos += 4;
    }
    *v = (unsigned)(s->acc >> ((s->high ? 20u-10u * s->slot : 10u * s->slot) + (s->packing == 1 ? 2u : 0u)))&mask;
    s->slot = (s->slot + 1u) % 3u;
  } else {
    if (s->bits < s->depth) {
      if (s->n - s->pos < 4)return -1;
      s->acc |= (uint64_t)cats_raster__get32(s->p + s->pos, s->le) << s->bits;
      s->pos += 4;
      s->bits += 32;
    }
    *v = (unsigned)s->acc & mask;
    s->acc >>= s->depth;
    s->bits -= s->depth;
  }
  return 0;
}
/* Decodes orientation 0 only. For uncompressed legacy v1710 rows, explicit
 * EOL padding may include the alignment to the next 32-bit word. */
static inline int cats_dpx_decode_extended_v1747(const uint8_t *b, size_t n, size_t max_raw, uint8_t **out, size_t *on, cats_dpx_extended_info_v1747 *info)
{
  if (!b || n < 1664 || !out || !on || !info)return -1;
  unsigned le;
  if (!memcmp(b, "XPDS", 4))le = 1;
  else if (!memcmp(b, "SDPX", 4))le = 0;
  else return -1;
  if ((memcmp(b + 8, "V1.0", 4) && memcmp(b + 8, "V2.0", 4)) || cats_raster__get16(b + 768, le) || cats_raster__get16(b + 770, le) != 1 || cats_raster__get32(b + 780, le) || cats_raster__get32(b + 660, le) != UINT32_MAX)return -1;
  cats_dpx_extended_config_v1747 c = {cats_raster__get32(b + 772, le), cats_raster__get32(b + 776, le), b[800], b[803], le, cats_raster__get16(b + 804, le), cats_raster__get16(b + 806, le), b[801], b[802], 0};
  size_t need = cats_dpx_extended_input_bytes_v1747(&c);
  if (!need || c.encoding > 1 || (max_raw && need > max_raw))return -1;
  uint32_t off = cats_raster__get32(b + 808, le), base = cats_raster__get32(b + 4, le), file = cats_raster__get32(b + 16, le), pad = cats_raster__get32(b + 812, le), endpad = cats_raster__get32(b + 816, le);
  if (!off || off == UINT32_MAX)off = base;
  if (pad == UINT32_MAX)pad = 0;
  if (endpad == UINT32_MAX)endpad = 0;
  if (file && file != UINT32_MAX) {
    if (file > n)return -1;
    n = file;
  }
  if (base < 1664 || off < base||off>n || endpad > n - off)return -1;
  unsigned span, g = cats_dpx__group1747(c.descriptor, &span), w = c.width / span;
  unsigned step = c.depth == 8 ? 1u : c.depth <= 16 ? 2u : c.depth / 8u, pixel = g * step;
  size_t limit = n - off - endpad, at = 0;
  if (c.depth >= 32) {
    size_t row = (size_t)w * pixel;
    if (row > limit || pad > limit - row || (uint64_t)(row + (size_t)pad) * c.height != limit)return -1;
    uint8_t *p = (uint8_t*)malloc(need);
    if (!p)return -2;
    for (unsigned y = 0; y < c.height; y++) {
      const uint8_t *src = b + off + (size_t)y * (row + pad);
      uint8_t *dst = p + (size_t)y * row;
      if (le)memcpy(dst, src, row);
      else for (size_t i = 0; i < row; i += step)for (unsigned j = 0; j < step; j++)dst[i + j] = src[i + step - 1u-j];
    }
    cats_dpx_extended_info_v1747 i = {c, need, n, 0};
    *info = i;
    *out = p;
    *on = need;
    return 0;
  }
  /* Resolve the older v1710 convention (alignment recorded as EOL padding)
   * only if exact total data length proves it. Otherwise EOL is additional
   * padding after the already word-aligned scanline. */
  size_t extra_pad = pad;
  if (!c.encoding) {
    size_t datums = (size_t)w * g, row;
    if (c.depth == 10 && c.packing)row = ((datums + 2u) / 3u) * 4u;
    else if (c.depth == 12 && c.packing)row = datums * 2u;
    else if (c.depth == 8 || c.depth == 16)row = datums * step;
    else row = ((datums * c.depth + 31u) / 32u) * 4u;
    size_t align = (4u-row % 4u) % 4u, aligned = row + align;
    if (((uint64_t)aligned + pad) * c.height != limit) {
      if (pad == align && (uint64_t)aligned * c.height == limit)extra_pad = 0;
      else return -1;
    }
  }
  uint8_t *p = (uint8_t*)malloc(need);
  if (!p)return -2;
  for (unsigned y = 0; y < c.height; y++) {
    cats_dpx__reader1747 s = {b + off + at, limit - at, 0, 0, 0, 0, c.depth, c.packing, le, c.descriptor >= 50 && c.descriptor <= 52};
    uint8_t *d = p + (size_t)y * w * pixel;
    for (unsigned x = 0; x < w;) {
      unsigned count = 1, repeat = 0, flag = 0;
      if (c.encoding) {
        if (cats_dpx__read1747(&s, &flag))goto bad;
        count = flag >> 1;
        repeat = flag & 1u;
        if (!count || count > w - x)goto bad;
      }
      for (unsigned j = 0; j < (repeat ? 1u : count); j++)for (unsigned k = 0; k < g; k++) {
          unsigned v;
          if (cats_dpx__read1747(&s, &v))goto bad;
          uint8_t *q = d + (size_t)(x + j) * pixel + k * step;
          if (step == 1) * q = (uint8_t)v;
          else cats_raster__put16(q, v, 1);
        }
      if (repeat)for (unsigned j = 1; j < count; j++)memcpy(d + (size_t)(x + j) * pixel, d + (size_t)x * pixel, pixel);
      x += count;
    }
    size_t align = (4u-s.pos % 4u) % 4u;
    if (align > s.n - s.pos || extra_pad > s.n - s.pos - align)goto bad;
    at += s.pos + align + extra_pad;
  }
  if (at != limit)goto bad;
  {
    cats_dpx_extended_info_v1747 i = {c, need, n, 0};
    *info = i;
    *out = p;
    *on = need;
    return 0;
  }
bad: free(p);
  return -1;
}

/* v1714: PIZ and PXR24 flat scanline/tile compression.
 * Format references: OpenEXR File Layout and Technical Introduction;
 * bitstream details documented in ImfWav, ImfHuf, ImfPizCompressor and
 * ImfPxr24Compressor (OpenEXR public BSD reference). Independent C implementation. */
static inline unsigned cats_exr__lines1714(unsigned c)
{
  return (c == 4 || c == 6 || c == 7) ? 32u : (c == 3 || c == 5) ? 16u : 1u;
}
static inline uint32_t cats_exr__float241714(uint32_t v)
{
  uint32_t mag = v & 0x7fffffffu, sg = v >> 31, q = mag >> 8;
  if (mag > 0x7f800000u) {
    if (q == 0x7f8000u)q++;
  } else if (mag < 0x7f800000u && (mag & 128u) && q + 1 < 0x7f8000u)q++;
  return (sg << 23) | q;
}
/* Per row/channel differences, most-significant byte plane first. */
static inline size_t cats_exr__pxr_pack1714(const uint8_t *src, uint8_t *dst, unsigned w, unsigned rows, unsigned c, const unsigned *types)
{
  size_t in = 0, out = 0;
  for (unsigned r = 0; r < rows; r++)for (unsigned ch = 0; ch < c; ch++) {
      unsigned t = types[ch], step = t == 1 ? 2u : 4u, planes = t == 2 ? 3u : step;
      uint32_t prev = 0;
      for (unsigned x = 0; x < w; x++) {
        uint32_t v = step == 2 ? cats_raster__get16(src + in, 1) : cats_raster__get32(src + in, 1);
        in += step;
        if (t == 2)v = cats_exr__float241714(v);
        uint32_t d = v - prev;
        prev = v;
        for (unsigned k = 0; k < planes; k++)dst[out + (size_t)k * w + x] = (uint8_t)(d >> (8 * (planes - 1 - k)));
      }
      out += (size_t)w * planes;
    }
  return out;
}
static inline void cats_exr__pxr_unpack1714(const uint8_t *src, uint8_t *dst, unsigned w, unsigned rows, unsigned c, const unsigned *types)
{
  size_t in = 0, out = 0;
  for (unsigned r = 0; r < rows; r++)for (unsigned ch = 0; ch < c; ch++) {
      unsigned t = types[ch], step = t == 1 ? 2u : 4u, planes = t == 2 ? 3u : step;
      uint32_t prev = 0;
      for (unsigned x = 0; x < w; x++) {
        uint32_t d = 0;
        for (unsigned k = 0; k < planes; k++)d = (d << 8) | src[in + (size_t)k * w + x];
        prev += d;
        if (step == 2)cats_raster__put16(dst + out, prev, 1);
        else cats_raster__put32(dst + out, t == 2 ? prev << 8 : prev, 1);
        out += step;
      }
      in += (size_t)w * planes;
    }
}
/* PIZ 14-bit signed Haar lifting and 16-bit modular lifting. */
static inline int cats_exr__s16_1714(unsigned v)
{
  return v < 32768u ? (int)v : (int)v - 65536;
}
static inline int cats_exr__floorhalf1714(int v)
{
  return v >= 0 ? v / 2 : -((-v + 1) / 2);
}
static inline void cats_exr__haar1714(uint16_t *a, uint16_t *b, int small, int inverse)
{
  unsigned x = *a, y = *b;
  if (small) {
    int s = cats_exr__s16_1714(x), d = cats_exr__s16_1714(y);
    if (inverse) {
      int v = s + d - cats_exr__floorhalf1714(d);
      *a = (uint16_t)v;
      *b = (uint16_t)(v - d);
    } else {
      *a = (uint16_t)cats_exr__floorhalf1714(s + d);
      *b = (uint16_t)(s - d);
    }
  } else if (inverse) {
    unsigned q = (x - (y >> 1)) & 65535u;
    *b = (uint16_t)q;
    *a = (uint16_t)(y + q - 32768u);
  } else {
    unsigned u = (x + 32768u) & 65535u, d = (u - y) & 65535u, m = (u + y) >> 1;
    *a = (uint16_t)(m + (u < y ? 32768u : 0u));
    *b = (uint16_t)d;
  }
}
static inline void cats_exr__wave1714(uint16_t *a, unsigned w, unsigned h, unsigned stride, unsigned maxv, int inverse)
{
  unsigned min = w < h ? w : h, level = 1;
  while (level <= min / 2)level *= 2;
  for (unsigned p = inverse ? level / 2 : 1; p && p < level; p = inverse ? p / 2 : p * 2) {
    size_t pitch = (size_t)w * stride;
    unsigned twice = 2 * p;
    /* At each level the active lattice includes unpaired boundary rows/cols. */
    for (unsigned pass = 0; pass < 2; pass++) {
      int vertical = (pass != 0)^inverse;
      if (vertical) {
        for (unsigned y = 0; y + twice <= h; y += twice)for (unsigned x = 0; x + p <= w; x += p) {
            uint16_t *q = a + (size_t)y * pitch + (size_t)x * stride;
            cats_exr__haar1714(q, q + (size_t)p * pitch, maxv < 16384u, inverse);
          }
      } else {
        for (unsigned y = 0; y + p <= h; y += p)for (unsigned x = 0; x + twice <= w; x += twice) {
            uint16_t *q = a + (size_t)y * pitch + (size_t)x * stride;
            cats_exr__haar1714(q, q + (size_t)p * stride, maxv < 16384u, inverse);
          }
      }
    }
  }
}
/* Bounded MSB-first bit IO. PIZ canonical codes are assigned from longest
 * length to shortest, then in ascending symbol order within each length. */
typedef struct cats_exr__piz_bits1714 {
  uint8_t *w;
  const uint8_t *r;
  size_t at, limit;
  int err;
} cats_exr__piz_bits1714;
static inline void cats_exr__piz_put1714(cats_exr__piz_bits1714 *b, uint64_t v, unsigned n)
{
  if (b->err || n > b->limit - b->at) {
    b->err = 1;
    return;
  }
  while (n) {
    unsigned off = (unsigned)(b->at & 7), k = 8 - off;
    if (k > n)k = n;
    n -= k;
    unsigned s = 8 - off - k;
    uint8_t *p = b->w + (b->at >> 3);
    if (!off) * p = 0;
    *p |= (uint8_t)(((v >> n) & ((1u << k) -1u)) << s);
    b->at += k;
  }
}
static inline uint64_t cats_exr__piz_get1714(cats_exr__piz_bits1714 *b, unsigned n)
{
  uint64_t v = 0;
  if (b->err || n > b->limit - b->at) {
    b->err = 1;
    return 0;
  }
  while (n) {
    unsigned off = (unsigned)(b->at & 7), k = 8 - off;
    if (k > n)k = n;
    v = (v << k)|((b->r[b->at>>3]>>(8 - off - k)) & ((1u << k) -1u));
    b->at += k;
    n -= k;
  }
  return v;
}
#define CATS_EXR_PIZ_SYMBOLS1714 65537u
static inline int cats_exr__piz_canon1714(const uint8_t *len, unsigned lo, unsigned hi, uint32_t cnt[59], uint64_t first[59])
{
  memset(cnt, 0, 59 * sizeof(*cnt));
  memset(first, 0, 59 * sizeof(*first));
  for (unsigned i = lo; i <= hi; i++) {
    if (len[i] > 58)return -1;
    if (len[i])cnt[len[i]]++;
  }
  uint64_t avail = 1;
  for (unsigned l = 1; l <= 58; l++) {
    avail *= 2;
    if (cnt[l] > avail)return -1;
    avail -= cnt[l];
  }
  if (avail)return -1;
  uint64_t next = 0;
  for (unsigned l = 58; l; l--) {
    first[l] = next;
    next = (next + cnt[l]) >> 1;
  }
  return 0;
}
/* Explicit parent-tree Huffman construction with deterministic min-heap. */
static inline int cats_exr__piz_less1714(const uint32_t *f, unsigned a, unsigned b)
{
  return f[a] < f[b] || (f[a] == f[b] && a < b);
}
static inline void cats_exr__piz_heap_add1714(unsigned *h, unsigned *n, const uint32_t *f, unsigned v)
{
  unsigned i = (*n)++;
  while (i) {
    unsigned p = (i - 1) / 2;
    if (!cats_exr__piz_less1714(f, v, h[p]))break;
    h[i] = h[p];
    i = p;
  }
  h[i] = v;
}
static inline unsigned cats_exr__piz_heap_pop1714(unsigned *h, unsigned *n, const uint32_t *f)
{
  unsigned v = h[0], q = h[--*n], i = 0;
  while (i * 2 + 1 < *n) {
    unsigned j = i * 2 + 1;
    if (j + 1 < *n && cats_exr__piz_less1714(f, h[j + 1], h[j]))j++;
    if (!cats_exr__piz_less1714(f, h[j], q))break;
    h[i] = h[j];
    i = j;
  }
  if (*n)h[i] = q;
  return v;
}
static inline size_t cats_exr__piz_huff_enc1714(const uint16_t *a, size_t n, uint8_t *out, size_t cap)
{
  if (cap < 21 || !n)return 0;
  const unsigned ns = CATS_EXR_PIZ_SYMBOLS1714;
  uint32_t *freq = (uint32_t*)calloc(2u * ns, sizeof(*freq));
  unsigned *parent = (unsigned*)calloc(2u * ns, sizeof(*parent)),*heap = (unsigned*)malloc(ns * sizeof(*heap));
  uint8_t *len = (uint8_t*)calloc(ns, 1);
  uint64_t *codes = (uint64_t*)malloc(ns * sizeof(*codes));
  size_t result = 0;
  if (!freq || !parent || !heap || !len || !codes)goto done;
  {
    unsigned lo = 65535, hi = 0, hn = 0, next = ns;
    for (size_t i = 0; i < n; i++) {
      unsigned v = a[i];
      freq[v]++;
      if (v < lo)lo = v;
      if (v > hi)hi = v;
    }
    hi++;
    freq[hi] = 1;
    for (unsigned i = lo; i <= hi; i++)if (freq[i])cats_exr__piz_heap_add1714(heap, &hn, freq, i);
    while (hn > 1) {
      unsigned x = cats_exr__piz_heap_pop1714(heap, &hn, freq), y = cats_exr__piz_heap_pop1714(heap, &hn, freq);
      freq[next] = freq[x] + freq[y];
      parent[x] = parent[y] = next;
      cats_exr__piz_heap_add1714(heap, &hn, freq, next++);
    }
    for (unsigned i = lo; i <= hi; i++)if (freq[i]) {
        unsigned l = 0;
        for (unsigned j = i; parent[j]; j = parent[j])if (++l > 58)goto done;
        len[i] = (uint8_t)l;
      }
    uint32_t cnt[59];
    uint64_t first[59];
    if (cats_exr__piz_canon1714(len, lo, hi, cnt, first))goto done;
    for (unsigned i = lo; i <= hi; i++)if (len[i])codes[i] = first[len[i]]++;
    cats_exr__piz_bits1714 b = {out + 20, NULL, 0, (cap - 20) * 8, 0};
    for (unsigned i = lo; i <= hi;) {
      unsigned k = 1;
      if (!len[i])while (k < 261 && k <= hi - i && !len[i + k])k++;
      if (k >= 6) {
        cats_exr__piz_put1714(&b, 63, 6);
        cats_exr__piz_put1714(&b, k - 6, 8);
      } else cats_exr__piz_put1714(&b, k == 1 ? len[i] : 57 + k, 6);
      i += k;
      if (b.err)goto done;
    }
    size_t table = (b.at + 7) / 8;
    b.w = out + 20 + table;
    b.at = 0;
    b.limit = (cap - 20 - table) * 8;
    for (size_t i = 0; i < n;) {
      unsigned v = a[i], k = 1;
      while (k < 256 && k < n - i && a[i + k] == v)k++;
      cats_exr__piz_put1714(&b, codes[v], len[v]);
      if ((k - 1) * len[v] > len[hi] + 8u) {
        cats_exr__piz_put1714(&b, codes[hi], len[hi]);
        cats_exr__piz_put1714(&b, k - 1, 8);
      } else for (unsigned j = 1; j < k; j++)cats_exr__piz_put1714(&b, codes[v], len[v]);
      i += k;
      if (b.err)goto done;
    }
    if (b.at > UINT32_MAX)goto done;
    cats_raster__put32(out, lo, 1);
    cats_raster__put32(out + 4, hi, 1);
    cats_raster__put32(out + 8, (uint32_t)table, 1);
    cats_raster__put32(out + 12, (uint32_t)b.at, 1);
    cats_raster__put32(out + 16, 0, 1);
    result = 20 + table + (b.at + 7) / 8;
  }
done: free(freq);
  free(parent);
  free(heap);
  free(len);
  free(codes);
  return result;
}
static inline int cats_exr__piz_huff_dec1714(const uint8_t *in, size_t n, uint16_t *out, size_t count)
{
  if (n < 20)return -1;
  unsigned lo = cats_raster__get32(in, 1), hi = cats_raster__get32(in + 4, 1);
  size_t table = cats_raster__get32(in + 8, 1), bits = cats_raster__get32(in + 12, 1);
  if (lo >= hi || hi >= CATS_EXR_PIZ_SYMBOLS1714 || table > n - 20 || ((uint64_t)bits + 7) / 8 != n - 20 - table)return -1;
  uint8_t *len = (uint8_t*)calloc(CATS_EXR_PIZ_SYMBOLS1714, 1);
  unsigned *symbols = (unsigned*)malloc(CATS_EXR_PIZ_SYMBOLS1714 * sizeof(*symbols));
  int rc = -1;
  if (!len || !symbols)goto done;
  {
    cats_exr__piz_bits1714 b = {NULL, in + 20, 0, table * 8, 0};
    for (unsigned i = lo; i <= hi;) {
      unsigned l = (unsigned)cats_exr__piz_get1714(&b, 6), k = 1;
      if (l == 63)k = (unsigned)cats_exr__piz_get1714(&b, 8) +6;
      else if (l >= 59)k = l - 57;
      else len[i] = (uint8_t)l;
      if (b.err || k > hi - i + 1)goto done;
      i += k;
    }
    if ((b.at + 7) / 8 != table || !len[hi])goto done;
    uint32_t cnt[59], offset[59] = {0}, cursor[59];
    uint64_t first[59];
    if (cats_exr__piz_canon1714(len, lo, hi, cnt, first))goto done;
    for (unsigned l = 1; l <= 58; l++)offset[l] = offset[l - 1] + cnt[l - 1];
    memcpy(cursor, offset, sizeof(offset));
    for (unsigned i = lo; i <= hi; i++)if (len[i])symbols[cursor[len[i]]++] = i;
    b.r = in + 20 + table;
    b.at = 0;
    b.limit = bits;
    size_t o = 0;
    while (b.at < bits) {
      uint64_t v = 0;
      unsigned sym = UINT32_MAX;
      for (unsigned l = 1; l <= 58; l++) {
        v = (v << 1) | cats_exr__piz_get1714(&b, 1);
        if (b.err)goto done;
        if (v >= first[l] && v - first[l] < cnt[l]) {
          sym = symbols[offset[l] + (unsigned)(v - first[l])];
          break;
        }
      }
      if (sym == UINT32_MAX)goto done;
      if (sym == hi) {
        unsigned k = (unsigned)cats_exr__piz_get1714(&b, 8);
        if (b.err || !o || k > count - o)goto done;
        uint16_t prev = out[o - 1];
        while (k--)out[o++] = prev;
      } else {
        if (o == count)goto done;
        out[o++] = (uint16_t)sym;
      }
    }
    if (o == count)rc = 0;
  }
done: free(len);
  free(symbols);
  return rc;
}
/* Convert scanline-major channel rows to channel-major words, each 32-bit
 * sample's low and high 16-bit words are separate wavelet components. */
static inline size_t cats_exr__piz_enc1714(const uint8_t *src, unsigned w, unsigned h, unsigned c, const unsigned *types, uint8_t *out, size_t cap)
{
  if (cap < 30)return 0;
  size_t base[17] = {0};
  for (unsigned ch = 0; ch < c; ch++)base[ch + 1] = base[ch] + (size_t)w * h * (types[ch] == 1 ? 1u : 2u);
  size_t n = base[c];
  uint16_t *a = (uint16_t*)malloc(n * sizeof(*a)),*lut = (uint16_t*)malloc(65536u * sizeof(*lut));
  uint8_t bitmap[8192] = {0};
  size_t result = 0;
  if (!a || !lut || cap < 8)goto done;
  {
    size_t at = 0;
    for (unsigned y = 0; y < h; y++)for (unsigned ch = 0; ch < c; ch++) {
        size_t row = (size_t)w * (types[ch] == 1 ? 1u : 2u);
        for (size_t x = 0; x < row; x++) {
          unsigned v = cats_raster__get16(src + at, 1);
          at += 2;
          a[base[ch] + (size_t)y * row + x] = (uint16_t)v;
          bitmap[v >> 3] |= (uint8_t)(1u << (v & 7));
        }
      }
    bitmap[0] &= 254u;
    unsigned lo = 8191, hi = 0, maxv = 0;
    lut[0] = 0;
    for (unsigned v = 1; v < 65536; v++)if (bitmap[v >> 3] & (1u << (v & 7))) {
        lut[v] = (uint16_t)++maxv;
        if (v / 8 < lo)lo = v / 8;
        if (v / 8 > hi)hi = v / 8;
      }
    size_t nb = lo <= hi ? hi - lo + 1 : 0;
    if (nb > cap - 8)goto done;
    cats_raster__put16(out, lo, 1);
    cats_raster__put16(out + 2, hi, 1);
    memcpy(out + 4, bitmap + lo, nb);
    for (size_t i = 0; i < n; i++)a[i] = lut[a[i]];
    for (unsigned ch = 0; ch < c; ch++) {
      unsigned words = types[ch] == 1 ? 1u : 2u;
      for (unsigned j = 0; j < words; j++)cats_exr__wave1714(a + base[ch] + j, w, h, words, maxv, 0);
    }
    size_t z = cats_exr__piz_huff_enc1714(a, n, out + 8 + nb, cap - 8 - nb);
    if (z) {
      cats_raster__put32(out + 4 + nb, (uint32_t)z, 1);
      result = 8 + nb + z;
    }
  }
done: free(a);
  free(lut);
  return result;
}
static inline int cats_exr__piz_dec1714(const uint8_t *src, size_t size, unsigned w, unsigned h, unsigned c, const unsigned *types, uint8_t *out)
{
  if (size < 8)return -1;
  unsigned lo = cats_raster__get16(src, 1), hi = cats_raster__get16(src + 2, 1);
  if (lo >= 8192 || hi >= 8192)return -1;
  size_t nb = lo <= hi ? hi - lo + 1 : 0;
  if (nb > size - 8 || cats_raster__get32(src + 4 + nb, 1) != size - 8 - nb)return -1;
  uint8_t bitmap[8192] = {0};
  memcpy(bitmap + lo, src + 4, nb);
  if (bitmap[0] & 1u)return -1;
  size_t base[17] = {0};
  for (unsigned ch = 0; ch < c; ch++)base[ch + 1] = base[ch] + (size_t)w * h * (types[ch] == 1 ? 1u : 2u);
  size_t n = base[c];
  uint16_t *a = (uint16_t*)malloc(n * sizeof(*a)),*lut = (uint16_t*)malloc(65536u * sizeof(*lut));
  int rc = -1;
  if (!a || !lut)goto done;
  {
    unsigned maxv = 0;
    lut[0] = 0;
    for (unsigned v = 1; v < 65536; v++)if (bitmap[v >> 3] & (1u << (v & 7)))lut[++maxv] = (uint16_t)v;
    if (cats_exr__piz_huff_dec1714(src + 8 + nb, size - 8 - nb, a, n))goto done;
    for (unsigned ch = 0; ch < c; ch++) {
      unsigned words = types[ch] == 1 ? 1u : 2u;
      for (unsigned j = 0; j < words; j++)cats_exr__wave1714(a + base[ch] + j, w, h, words, maxv, 1);
    }
    for (size_t i = 0; i < n; i++)if (a[i] > maxv)goto done;
    size_t at = 0;
    for (unsigned y = 0; y < h; y++)for (unsigned ch = 0; ch < c; ch++) {
        size_t row = (size_t)w * (types[ch] == 1 ? 1u : 2u);
        for (size_t x = 0; x < row; x++) {
          cats_raster__put16(out + at, lut[a[base[ch] + (size_t)y * row + x]], 1);
          at += 2;
        }
      }
    rc = 0;
  }
done: free(a);
  free(lut);
  return rc;
}
#undef CATS_EXR_PIZ_SYMBOLS1714

/* v1715: OpenEXR B44/B44A. Format per the OpenEXR B44 description;
 * the exp/log tables are computed here from their defining formulas.
 * Independent C implementation using row offsets and bounded block I/O. */
static inline double cats_exr__half_double1715(uint16_t u)
{
  unsigned e = (u >> 10) & 31u, m = u & 1023u;
  double v = e == 31 ? (m ? NAN : INFINITY) : ldexp((double)(m + (e ? 1024u : 0u)), e ? (int)e - 25 : -24);
  return u & 32768u ? -v : v;
}
static inline unsigned cats_exr__rne1715(double v)
{
  unsigned q = (unsigned)v;
  double r = v - q;
  return q + (r > 0.5 || (r == 0.5 && (q & 1u)));
}
static inline uint16_t cats_exr__double_half1715(double x)
{
  unsigned sg = signbit(x) ? 32768u : 0u;
  double v = fabs(x);
  int e;
  if (isnan(v))return (uint16_t)(sg | 0x7e00u);
  if (v >= 65520.0)return (uint16_t)(sg | 0x7c00u);
  if (v < 0.00006103515625)return (uint16_t)(sg | cats_exr__rne1715(ldexp(v, 24)));
  double f = frexp(v, &e);
  unsigned q = cats_exr__rne1715(f * 2048.0);
  return (uint16_t)(sg + ((unsigned)(e + 13) << 10) + q);
}
static inline uint16_t cats_exr__b44_exp1715(uint16_t u)
{
  if ((u & 0x7c00u) == 0x7c00u)return 0;
  double v = cats_exr__half_double1715(u);
  return v >= 8.0 * log(65504.0) ? 0x7bffu : cats_exr__double_half1715((double)expf((float)(v / 8.0)));
}
static inline uint16_t cats_exr__b44_log1715(uint16_t u)
{
  if ((u & 0x7c00u) == 0x7c00u || ((u & 32768u) && (u & 32767u)))return 0;
  if (!(u & 32767u))return 0xfc00u;
  return cats_exr__double_half1715((double)(8.0f * logf((float)cats_exr__half_double1715(u))));
}
static inline unsigned cats_exr__b44_order1715(uint16_t u)
{
  return (u & 0x7c00u) == 0x7c00u ? 32768u : (u & 32768u) ? 65535u-u : u + 32768u;
}
static inline uint16_t cats_exr__b44_unorder1715(uint16_t u)
{
  return (uint16_t)(u & 32768u ? u & 32767u : 65535u-u);
}
static inline unsigned cats_exr__b44_shift1715(unsigned x, unsigned sh)
{
  if (!sh)return x;
  unsigned q = x >> sh, r = x & ((1u << sh) -1u), half = 1u << (sh - 1);
  return q + (r > half || (r == half && (q & 1u)));
}
/* The difference tree traverses the first column, then each next column. */
static inline unsigned cats_exr__b44_parent1715(unsigned i)
{
  return i < 3 ? 4 * i : 4 * ((i - 3) % 4) + (i - 3) / 4;
}
static inline unsigned cats_exr__b44_child1715(unsigned i)
{
  return cats_exr__b44_parent1715(i) + (i < 3 ? 4u : 1u);
}
static inline size_t cats_exr__b44_block_enc1715(const uint16_t s[16], unsigned flat, unsigned linear, uint8_t out[14])
{
  unsigned t[16], top = 0, d[16], delta[15], sh;
  for (unsigned i = 0; i < 16; i++) {
    t[i] = cats_exr__b44_order1715(linear ? cats_exr__b44_exp1715(s[i]) : s[i]);
    if (t[i] > top)top = t[i];
  }
  for (sh = 0; sh <= 12; sh++) {
    int fits = 1;
    for (unsigned i = 0; i < 16; i++)d[i] = cats_exr__b44_shift1715(top - t[i], sh);
    for (unsigned i = 0; i < 15; i++) {
      int v = (int)d[cats_exr__b44_parent1715(i)] - (int)d[cats_exr__b44_child1715(i)] + 32;
      if (v < 0 || v > 63) {
        fits = 0;
        break;
      }
      delta[i] = (unsigned)v;
    }
    if (fits)break;
  }
  if (sh > 12)return 0;
  unsigned same = 1;
  for (unsigned i = 0; i < 15; i++)if (delta[i] != 32u)same = 0;
  unsigned base = t[0];
  if (flat && same) {
    out[0] = (uint8_t)(base >> 8);
    out[1] = (uint8_t)base;
    out[2] = 252;
    return 3;
  }
  if (!linear)base = top - (d[0] << sh);
  out[0] = (uint8_t)(base >> 8);
  out[1] = (uint8_t)base;
  unsigned acc = sh, bits = 6, pos = 2;
  for (unsigned i = 0; i < 15; i++) {
    acc = (acc << 6) | delta[i];
    bits += 6;
    while (bits >= 8) {
      bits -= 8;
      out[pos++] = (uint8_t)(acc >> bits);
    }
    acc &= (1u << bits) -1u;
  }
  return pos;
}
static inline size_t cats_exr__b44_block_dec1715(const uint8_t *in, size_t n, unsigned linear, uint16_t out[16])
{
  if (n < 3)return 0;
  uint16_t t[16];
  t[0] = (uint16_t)(((unsigned)in[0] << 8) | in[1]);
  unsigned sh = in[2] >> 2;
  size_t used = 3;
  if (sh >= 13) {
    for (unsigned i = 1; i < 16; i++)t[i] = t[0];
  } else {
    if (n < 14)return 0;
    used = 14;
    unsigned acc = in[2] & 3u, bits = 2, pos = 3;
    for (unsigned i = 0; i < 15; i++) {
      if (bits < 6) {
        acc = (acc << 8) | in[pos++];
        bits += 8;
      }
      bits -= 6;
      unsigned v = (acc >> bits) & 63u;
      acc &= (1u << bits) -1u;
      t[cats_exr__b44_child1715(i)] = (uint16_t)((int)t[cats_exr__b44_parent1715(i)] + ((int)v - 32) * (1 << sh));
    }
  }
  for (unsigned i = 0; i < 16; i++) {
    uint16_t u = cats_exr__b44_unorder1715(t[i]);
    out[i] = linear ? cats_exr__b44_log1715(u) : u;
  }
  return used;
}
/* In a compressed chunk, channels are grouped rather than interleaved by row.
 * Access row/channel offsets directly, avoiding an additional planar buffer.
 * Return zero if the compressed candidate exceeds the raw chunk capacity. */
static inline size_t cats_exr__b44_enc1715(const uint8_t *src, unsigned w, unsigned h, unsigned c, const unsigned *types, const unsigned *linear, unsigned flat, uint8_t *dst, size_t cap)
{
  size_t stride = 0, off = 0, pos = 0;
  for (unsigned k = 0; k < c; k++)stride += (size_t)w * (types[k] == 1 ? 2u : 4u);
  for (unsigned k = 0; k < c; k++) {
    unsigned step = types[k] == 1 ? 2u : 4u;
    size_t row = (size_t)w * step;
    if (step == 4) {
      for (unsigned y = 0; y < h; y++) {
        if (row > cap - pos)return 0;
        memcpy(dst + pos, src + (size_t)y * stride + off, row);
        pos += row;
      }
    } else for (unsigned y = 0; y < h; y += 4)for (unsigned x = 0; x < w; x += 4) {
          uint16_t s[16];
          uint8_t block[14];
          for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++) {
              unsigned yy = y + j < h ? y + j : h - 1, xx = x + i < w ? x + i : w - 1;
              s[j * 4 + i] = cats_raster__get16(src + (size_t)yy * stride + off + 2u * xx, 1);
            }
          size_t z = cats_exr__b44_block_enc1715(s, flat, linear[k], block);
          if (!z || z > cap - pos)return 0;
          memcpy(dst + pos, block, z);
          pos += z;
        }
    off += row;
  }
  return pos;
}
static inline int cats_exr__b44_dec1715(const uint8_t *src, size_t n, unsigned w, unsigned h, unsigned c, const unsigned *types, const unsigned *linear, uint8_t *dst)
{
  size_t stride = 0, off = 0, pos = 0;
  for (unsigned k = 0; k < c; k++)stride += (size_t)w * (types[k] == 1 ? 2u : 4u);
  for (unsigned k = 0; k < c; k++) {
    unsigned step = types[k] == 1 ? 2u : 4u;
    size_t row = (size_t)w * step;
    if (step == 4) {
      for (unsigned y = 0; y < h; y++) {
        if (row > n - pos)return -1;
        memcpy(dst + (size_t)y * stride + off, src + pos, row);
        pos += row;
      }
    } else for (unsigned y = 0; y < h; y += 4)for (unsigned x = 0; x < w; x += 4) {
          uint16_t s[16];
          size_t z = cats_exr__b44_block_dec1715(src + pos, n - pos, linear[k], s);
          if (!z)return -1;
          pos += z;
          for (unsigned j = 0; j < 4 && y + j < h; j++)for (unsigned i = 0; i < 4 && x + i < w; i++)cats_raster__put16(dst + (size_t)(y + j) * stride + off + 2u * (x + i), s[j * 4 + i], 1);
        }
    off += row;
  }
  return pos == n ? 0 : -1;
}

/* OpenEXR version 2, single-part regular scanline images. Homogeneous
 * UINT/HALF/FLOAT Y, RGB, RGBA, no subsampling. Compression 0..7. */
typedef struct cats_exr_config_v1710 {
  unsigned width, height, channels, pixel_type, compression;
} cats_exr_config_v1710;
static inline size_t cats_exr_input_bytes_v1710(const cats_exr_config_v1710 *c)
{
  if (!c || !cats_hdr__shape(c->width, c->height) || !(c->channels == 1 || c->channels == 3 || c->channels == 4) || c->pixel_type > 2 || c->compression > 7)return 0;
  return (size_t)c->width * c->height * c->channels * (c->pixel_type == 1 ? 2u : 4u);
}
static inline size_t cats_exr__attr1710(uint8_t *p, const char *name, const char *type, const uint8_t *data, unsigned n)
{
  size_t a = strlen(name) +1, b = strlen(type) +1;
  memcpy(p, name, a);
  memcpy(p + a, type, b);
  cats_raster__put32(p + a + b, n, 1);
  memcpy(p + a + b + 4, data, n);
  return a + b + 4 + n;
}
static inline void cats_exr__predict1710(const uint8_t *src, uint8_t *dst, size_t n)
{
  size_t half = (n + 1) / 2;
  for (size_t i = 0; i < n; i++)dst[(i & 1u) ? half + i / 2 : i / 2] = src[i];
  for (size_t i = n - 1; i > 0; i--)dst[i] = (uint8_t)((unsigned)dst[i] + 128u-dst[i - 1]);
}
static inline void cats_exr__unpredict1710(uint8_t *src, uint8_t *dst, size_t n)
{
  for (size_t i = 1; i < n; i++)src[i] = (uint8_t)((unsigned)src[i] + src[i - 1] - 128u);
  size_t half = (n + 1) / 2;
  for (size_t i = 0; i < n; i++)dst[i] = src[(i & 1u) ? half + i / 2 : i / 2];
}
static inline size_t cats_exr__rle1710(const uint8_t *s, size_t n, uint8_t *d, size_t cap)
{
  size_t i = 0, o = 0;
  while (i < n) {
    size_t run = 1;
    while (run < 128 && run < n - i && s[i] == s[i + run])run++;
    if (run >= 3) {
      if (cap - o < 2)return 0;
      d[o++] = (uint8_t)(run - 1);
      d[o++] = s[i];
      i += run;
    } else {
      size_t start = i++;
      while (i < n && i - start < 127) {
        if (n - i >= 3 && s[i] == s[i + 1] && s[i] == s[i + 2])break;
        i++;
      }
      size_t k = i - start;
      if (cap - o < k + 1)return 0;
      d[o++] = (uint8_t)(256u-k);
      memcpy(d + o, s + start, k);
      o += k;
    }
  }
  return o;
}
static inline int cats_exr__unrle1710(const uint8_t *s, size_t n, uint8_t *d, size_t cap)
{
  size_t i = 0, o = 0;
  while (i < n) {
    unsigned v = s[i++];
    size_t k = v >= 128u ? 256u-v : v + 1u;
    if (k > cap - o)return -1;
    if (v >= 128u) {
      if (k > n - i)return -1;
      memcpy(d + o, s + i, k);
      i += k;
    } else {
      if (i == n)return -1;
      memset(d + o, s[i++], k);
    }
    o += k;
  }
  return o == cap ? 0 : -1;
}
static inline int cats_exr_encode_v1710(const uint8_t *raw, size_t n, const cats_exr_config_v1710 *c, uint8_t **out, size_t *on)
{
  size_t need = cats_exr_input_bytes_v1710(c);
  if (!need || n != need || !raw || !out || !on)return -1;
  unsigned step = c->pixel_type == 1 ? 2u : 4u, lines = cats_exr__lines1714(c->compression), blocks = (c->height + lines - 1) / lines;
  unsigned types[4] = {c->pixel_type, c->pixel_type, c->pixel_type, c->pixel_type}, linear[4] = {0};
  size_t row = (size_t)c->width * c->channels * step, block = row * (c->height < lines ? c->height : lines), bound = block + block / 4 + 256;
  uint8_t *b = (uint8_t*)malloc(1024u+16u * blocks + need),*plain = (uint8_t*)malloc(block),*pred = NULL,*comp = NULL;
  int32_t *hash = NULL;
  if (c->compression) {
    pred = (uint8_t*)malloc(block);
    comp = (uint8_t*)malloc(bound);
    if ((c->compression == 2 || c->compression == 3 || c->compression == 5))hash = (int32_t *)malloc(32768u * sizeof(int32_t));
  }
  if (!b || !plain || (c->compression && (!pred || !comp || ((c->compression == 2 || c->compression == 3 || c->compression == 5) && !hash)))) {
    free(b);
    free(plain);
    free(pred);
    free(comp);
    free(hash);
    return -2;
  }
  cats_raster__put32(b, 20000630, 1);
  cats_raster__put32(b + 4, 2, 1);
  size_t pos = 8;
  uint8_t a[80] = {0};
  const char *names = c->channels == 1 ? "Y" : c->channels == 3 ? "BGR" : "ABGR";
  for (unsigned i = 0; i < c->channels; i++) {
    a[18 * i] = (uint8_t)names[i];
    cats_raster__put32(a + 18 * i + 2, c->pixel_type, 1);
    cats_raster__put32(a + 18 * i + 10, 1, 1);
    cats_raster__put32(a + 18 * i + 14, 1, 1);
  }
  pos += cats_exr__attr1710(b + pos, "channels", "chlist", a, 18 * c->channels + 1);
  a[0] = (uint8_t)c->compression;
  pos += cats_exr__attr1710(b + pos, "compression", "compression", a, 1);
  memset(a, 0, 16);
  cats_raster__put32(a + 8, c->width - 1, 1);
  cats_raster__put32(a + 12, c->height - 1, 1);
  pos += cats_exr__attr1710(b + pos, "dataWindow", "box2i", a, 16);
  pos += cats_exr__attr1710(b + pos, "displayWindow", "box2i", a, 16);
  a[0] = 0;
  pos += cats_exr__attr1710(b + pos, "lineOrder", "lineOrder", a, 1);
  cats_raster__put32(a, 0x3f800000u, 1);
  pos += cats_exr__attr1710(b + pos, "pixelAspectRatio", "float", a, 4);
  memset(a, 0, 8);
  pos += cats_exr__attr1710(b + pos, "screenWindowCenter", "v2f", a, 8);
  cats_raster__put32(a, 0x3f800000u, 1);
  pos += cats_exr__attr1710(b + pos, "screenWindowWidth", "float", a, 4);
  b[pos++] = 0;
  size_t table = pos;
  pos += (size_t)blocks * 8u;
  for (unsigned k = 0; k < blocks; k++) {
    unsigned y = k * lines, nlines = c->height - y < lines ? c->height - y : lines;
    size_t bytes = row * nlines, at = 0, z = 0;
    for (unsigned j = 0; j < nlines; j++)for (unsigned ch = 0; ch < c->channels; ch++) {
        unsigned ci = names[ch] == 'R' ? 0u : names[ch] == 'G' ? 1u : names[ch] == 'B' ? 2u : names[ch] == 'A' ? 3u : 0u;
        for (unsigned x = 0; x < c->width; x++) {
          memcpy(plain + at, raw + ((size_t)(y + j)*c->width * c->channels + (size_t)x * c->channels + ci)*step, step);
          at += step;
        }
      }
    if (c->compression >= 6)z = cats_exr__b44_enc1715(plain, c->width, nlines, c->channels, types, linear, c->compression == 7, comp, bytes);
    else if (c->compression == 4)z = cats_exr__piz_enc1714(plain, c->width, nlines, c->channels, types, comp, bytes);
    else if (c->compression) {
      size_t pn = bytes;
      if (c->compression == 5)pn = cats_exr__pxr_pack1714(plain, pred, c->width, nlines, c->channels, types);
      else cats_exr__predict1710(plain, pred, bytes);
      if (c->compression == 1)z = cats_exr__rle1710(pred, bytes, comp, bound);
      else if (!cats_exr_z__deflate_fixed(pred, pn, comp, bound, hash, 32768u, &z))z = 0;
    }
    const uint8_t *src = plain;
    size_t used = bytes;
    if (z && z < bytes) {
      src = comp;
      used = z;
    }
    cats_raster__put64(b + table + 8u * k, pos);
    cats_raster__put32(b + pos, y, 1);
    cats_raster__put32(b + pos + 4, (uint32_t)used, 1);
    memcpy(b + pos + 8, src, used);
    pos += 8 + used;
  }
  free(plain);
  free(pred);
  free(comp);
  free(hash);
  *out = b;
  *on = pos;
  return 0;
}
static inline int cats_exr__cstring1710(const uint8_t *b, size_t n, size_t *p, const char **s)
{
  if (*p >= n)return -1;
  size_t max = n - *p;
  if (max > 256)max = 256;
  const uint8_t *end = (const uint8_t*)memchr(b + *p, 0, max);
  if (!end)return -1;
  *s = (const char*)(b + *p);
  *p = (size_t)(end - b) +1;
  return 0;
}
static inline int cats_exr_decode_v1710(const uint8_t *b, size_t n, size_t max_pixels, cats_exr_config_v1710 *info, uint8_t **out, size_t *on)
{
  if (!b || n < 9 || !info || !out || !on || cats_raster__get32(b, 1) != 20000630)return -1;
  uint32_t version = cats_raster__get32(b + 4, 1);
  if (version != 2 && version != 0x402)return -3;
  cats_exr_config_v1710 c = {0, 0, 0, 0, 0};
  unsigned seen = 0, mask = 0, order = 0, idx[4] = {0}, linear[4] = {0};
  int64_t miny = 0;
  size_t pos = 8;
  const char *name,*type;
  for (;;) {
    if (cats_exr__cstring1710(b, n, &pos, &name))return -1;
    if (!*name)break;
    if (cats_exr__cstring1710(b, n, &pos, &type) || n - pos < 4)return -1;
    uint32_t len = cats_raster__get32(b + pos, 1);
    pos += 4;
    if (len > n - pos || pos + len > 1048576u)return -1;
    const uint8_t *a = b + pos;
    pos += len;
    unsigned flag = 0;
    if (!strcmp(name, "channels")) {
      flag = 1;
      if (strcmp(type, "chlist"))return -1;
      size_t p = 0;
      const char *ch;
      for (;;) {
        if (cats_exr__cstring1710(a, len, &p, &ch))return -1;
        if (!*ch)break;
        if (c.channels == 4 || len - p < 16 || ch[1])return -3;
        unsigned ci = *ch == 'R' ? 0u : *ch == 'G' ? 1u : *ch == 'B' ? 2u : *ch == 'A' ? 3u : *ch == 'Y' ? 4u : 5u;
        uint32_t pt = cats_raster__get32(a + p, 1);
        if (ci > 4 || (mask & (1u << ci)) || pt > 2 || (c.channels && pt != c.pixel_type) || cats_raster__get32(a + p + 8, 1) != 1 || cats_raster__get32(a + p + 12, 1) != 1)return -3;
        if (a[p + 4] > 1)return -3;
        linear[c.channels] = a[p + 4];
        mask |= 1u << ci;
        idx[c.channels++] = ci == 4 ? 0 : ci;
        c.pixel_type = pt;
        p += 16;
      }
      if (p != len || !(mask == 16u || mask == 7u || mask == 15u))return -3;
    } else if (!strcmp(name, "compression")) {
      flag = 2;
      if (strcmp(type, "compression") || len != 1)return -1;
      c.compression = a[0];
      if (c.compression > 7)return -3;
    } else if (!strcmp(name, "dataWindow")) {
      flag = 4;
      if (strcmp(type, "box2i") || len != 16)return -1;
      int64_t minx = cats_raster__signed32(cats_raster__get32(a, 1));
      miny = cats_raster__signed32(cats_raster__get32(a + 4, 1));
      int64_t w = cats_raster__signed32(cats_raster__get32(a + 8, 1)) - minx + 1, h = cats_raster__signed32(cats_raster__get32(a + 12, 1)) - miny + 1;
      if (w < 1 || h < 1||w>65536 || h > 65536)return -1;
      c.width = (unsigned)w;
      c.height = (unsigned)h;
    } else if (!strcmp(name, "lineOrder")) {
      flag = 8;
      if (strcmp(type, "lineOrder") || len != 1 || a[0] > 1)return -3;
      order = a[0];
    } else if (!strcmp(name, "displayWindow")) {
      flag = 16;
      if (strcmp(type, "box2i") || len != 16)return -1;
    } else if (!strcmp(name, "pixelAspectRatio")) {
      flag = 32;
      if (strcmp(type, "float") || len != 4)return -1;
    } else if (!strcmp(name, "screenWindowCenter")) {
      flag = 64;
      if (strcmp(type, "v2f") || len != 8)return -1;
    } else if (!strcmp(name, "screenWindowWidth")) {
      flag = 128;
      if (strcmp(type, "float") || len != 4)return -1;
    }
    if (flag & seen)return -1;
    seen |= flag;
  }
  size_t need = cats_exr_input_bytes_v1710(&c);
  if (seen != 255 || !need || (max_pixels && (size_t)c.width * c.height > max_pixels))return -1;
  unsigned lines = cats_exr__lines1714(c.compression), blocks = (c.height + lines - 1) / lines, step = c.pixel_type == 1 ? 2u : 4u;
  unsigned types[4] = {c.pixel_type, c.pixel_type, c.pixel_type, c.pixel_type};
  size_t row = (size_t)c.width * c.channels * step, block = row * (c.height < lines ? c.height : lines), table = pos;
  if ((size_t)blocks * 8 > n - pos)return -1;
  pos += (size_t)blocks * 8;
  size_t edge = order ? n : pos;
  /* Validate all chunk framing before allocating pixels. */
  for (unsigned k = 0; k < blocks; k++) {
    uint64_t off = cats_raster__get64(b + table + 8u * k);
    unsigned y = k * lines, nlines = c.height - y < lines ? c.height - y : lines;
    size_t bytes = row * nlines;
    if (off < pos || off > n || n - (size_t)off < 8 || cats_raster__signed32(cats_raster__get32(b + (size_t)off, 1)) != miny + y)return -1;
    uint32_t z = cats_raster__get32(b + (size_t)off + 4, 1);
    size_t end = (size_t)off + 8;
    if (!z || z > bytes || z > n - end || (!c.compression && z != bytes))return -1;
    end += z;
    if (order ? end > edge : off < edge)return -1;
    edge = order ? (size_t)off : end;
  }
  uint8_t *p = (uint8_t*)malloc(need),*plain = (uint8_t*)malloc(block),*pred = (uint8_t*)malloc(block);
  if (!p || !plain || !pred) {
    free(p);
    free(plain);
    free(pred);
    return -2;
  }
  for (unsigned k = 0; k < blocks; k++) {
    size_t off = (size_t)cats_raster__get64(b + table + 8u * k);
    unsigned y = k * lines, nlines = c.height - y < lines ? c.height - y : lines;
    size_t bytes = row * nlines, z = cats_raster__get32(b + off + 4, 1);
    const uint8_t *src = b + off + 8;
    if (z < bytes) {
      int bad = 0;
      if (c.compression >= 6)bad = cats_exr__b44_dec1715(src, z, c.width, nlines, c.channels, types, linear, plain);
      else if (c.compression == 4)bad = cats_exr__piz_dec1714(src, z, c.width, nlines, c.channels, types, plain);
      else {
        size_t pn = c.compression == 5 && c.pixel_type == 2 ? bytes / 4 * 3 : bytes;
        bad = c.compression == 1 ? cats_exr__unrle1710(src, z, pred, pn) : cats_exr_z__inflate(src, z, pred, pn);
        if (!bad) {
          if (c.compression == 5)cats_exr__pxr_unpack1714(pred, plain, c.width, nlines, c.channels, types);
          else cats_exr__unpredict1710(pred, plain, bytes);
        }
      }
      if (bad) {
        free(p);
        free(plain);
        free(pred);
        return -1;
      }
      src = plain;
    }
    size_t at = 0;
    for (unsigned j = 0; j < nlines; j++)for (unsigned ch = 0; ch < c.channels; ch++)for (unsigned x = 0; x < c.width; x++) {
          memcpy(p + ((size_t)(y + j)*c.width * c.channels + (size_t)x * c.channels + idx[ch])*step, src + at, step);
          at += step;
        }
  }
  free(plain);
  free(pred);
  *info = c;
  *out = p;
  *on = need;
  return 0;
}

/* General single-part, flat, unit-sampling, one-level scanline/tiled EXR.
 * Packed RAW pixels contain channels in lexicographic name order, each LE.
 * This API permits mixed UINT/HALF/FLOAT and up to sixteen channels.
 * Limits: 31-byte names, 256 MiB raw image, 64 MiB chunk, 1M chunks. */
typedef struct cats_exr_channel_v1714 {
  char name[32];
  unsigned type, p_linear;
} cats_exr_channel_v1714;
typedef struct cats_exr_layout_v1714 {
  unsigned width, height, channels, compression, tile_width, tile_height;
  int32_t x, y;
  cats_exr_channel_v1714 channel[16];
} cats_exr_layout_v1714;
static inline size_t cats_exr_layout_bytes_v1714(const cats_exr_layout_v1714 *c)
{
  if (!c || !cats_hdr__shape(c->width, c->height) || !c->channels || c->channels > 16 || c->compression > 7 || (!c->tile_width != !c->tile_height) || c->tile_width > 65536 || c->tile_height > 65536 || (int64_t)c->x + c->width - 1 > INT32_MAX || (int64_t)c->y + c->height - 1 > INT32_MAX)return 0;
  size_t pixel = 0;
  for (unsigned i = 0; i < c->channels; i++) {
    const cats_exr_channel_v1714 *ch = &c->channel[i];
    if (!ch->name[0] || !memchr(ch->name, 0, 32) || ch->type > 2 || ch->p_linear > 1 || (i && strcmp(c->channel[i - 1].name, ch->name) >= 0))return 0;
    for (const char *p = ch->name; *p; p++)if ((unsigned char) * p < 33 || (unsigned char) * p > 126)return 0;
    pixel += ch->type == 1 ? 2u : 4u;
  }
  uint64_t need = (uint64_t)c->width * c->height * pixel;
  unsigned cw = c->tile_width ? c->tile_width : c->width, ch = c->tile_height ? c->tile_height : cats_exr__lines1714(c->compression);
  uint64_t chunks = (uint64_t)((c->width + cw - 1) / cw) * ((c->height + ch - 1) / ch);
  if (need > 256u * 1024u * 1024u || chunks > 1048576u || (uint64_t)(cw < c->width ? cw : c->width) * (ch < c->height?ch:c->height) * pixel > 64u * 1024u * 1024u)return 0;
  return (size_t)need;
}
static inline void cats_exr__layout_rect1714(const cats_exr_layout_v1714 *c, unsigned k, unsigned *x, unsigned *y, unsigned *w, unsigned *h)
{
  unsigned cw = c->tile_width ? c->tile_width : c->width, ch = c->tile_height ? c->tile_height : cats_exr__lines1714(c->compression), nx = (c->width + cw - 1) / cw;
  *x = (k % nx) * cw;
  *y = (k / nx) * ch;
  *w = c->width - *x < cw ? c->width - *x : cw;
  *h = c->height - *y < ch ? c->height - *y : ch;
}
static inline unsigned cats_exr__layout_chunks1714(const cats_exr_layout_v1714 *c)
{
  unsigned cw = c->tile_width ? c->tile_width : c->width, ch = c->tile_height ? c->tile_height : cats_exr__lines1714(c->compression);
  return ((c->width + cw - 1) / cw) * ((c->height + ch - 1) / ch);
}
static inline void cats_exr__layout_copy1714(const cats_exr_layout_v1714 *c, unsigned x, unsigned y, unsigned w, unsigned h, const unsigned types[16], size_t pixel, const uint8_t *src, uint8_t *dst, int inverse)
{
  size_t at = 0;
  for (unsigned j = 0; j < h; j++) {
    size_t channel = 0;
    for (unsigned k = 0; k < c->channels; k++) {
      unsigned step = types[k] == 1 ? 2u : 4u;
      for (unsigned i = 0; i < w; i++) {
        size_t off = ((size_t)(y + j) * c->width + x + i) * pixel + channel;
        if (inverse)memcpy(dst + off, src + at, step);
        else memcpy(dst + at, src + off, step);
        at += step;
      }
      channel += step;
    }
  }
}
/* v1748: standard tiled OpenEXR ONE_LEVEL/MIPMAP/RIPMAP.
 * Raw levels are concatenated in offset-table order (x level varies first);
 * each level is packed exactly as v1714 (sorted channels, little-endian).
 * Explicit levels preserve sample bits and let the caller choose filtering.
 * No implicit averaging of UINT identifiers, depth, or alpha.
 * Total raw <=256 MiB; <=1M tiles; <=289 levels; <=64 MiB per tile.
 * New APIs publish outputs only on success. -1 malformed, -2 allocation,
 * -3 unsupported or cap exceeded. No external codec SDK. */
typedef struct cats_exr_pyramid_config_v1748 {
  cats_exr_layout_v1714 layout;
  unsigned level_mode, rounding;
} cats_exr_pyramid_config_v1748;
typedef struct cats_exr_level_v1748 {
  unsigned lx, ly, width, height, first_chunk, chunks;
  size_t offset, bytes;
} cats_exr_level_v1748;
static inline unsigned cats_exr__level_size1748(unsigned n, unsigned l, unsigned round)
{
  unsigned d = 1u << l;
  unsigned v = (n + (round ? d - 1u : 0u)) / d;
  return v ? v : 1u;
}
static inline unsigned cats_exr__level_count1748(unsigned n, unsigned round)
{
  unsigned count = 1;
  while (n > 1) {
    n = (n + round) / 2u;
    count++;
  }
  return count;
}
static inline int cats_exr__plan1748(const cats_exr_pyramid_config_v1748 *c, cats_exr_level_v1748 levels[289], unsigned *count, unsigned *chunks, size_t *bytes)
{
  if (!c || !count || !chunks || !bytes || c->level_mode > 2 || c->rounding > 1 || (!c->layout.tile_width && (c->level_mode || c->rounding)))return -1;
  size_t base = cats_exr_layout_bytes_v1714(&c->layout);
  if (!base)return -1;
  unsigned w = c->layout.width, h = c->layout.height, nx = 1, ny = 1, n = 0, k = 0;
  size_t pixel = base / ((size_t)w * h), total = 0;
  if (c->level_mode == 1)nx = ny = cats_exr__level_count1748(w > h ? w : h, c->rounding);
  else if (c->level_mode == 2) {
    nx = cats_exr__level_count1748(w, c->rounding);
    ny = cats_exr__level_count1748(h, c->rounding);
  }
  for (unsigned ly = 0; ly < ny; ly++)for (unsigned lx = 0; lx < nx; lx++) {
      if (c->level_mode == 1 && lx != ly)continue;
      cats_exr_layout_v1714 q = c->layout;
      q.width = cats_exr__level_size1748(w, lx, c->rounding);
      q.height = cats_exr__level_size1748(h, ly, c->rounding);
      size_t z = (size_t)q.width * q.height * pixel;
      unsigned b = cats_exr__layout_chunks1714(&q);
      if (z > 256u * 1024u * 1024u-total || b > 1048576u-k || n >= 289u)return -3;
      if (levels) {
        cats_exr_level_v1748 *v = &levels[n];
        v->lx = lx;
        v->ly = ly;
        v->width = q.width;
        v->height = q.height;
        v->first_chunk = k;
        v->chunks = b;
        v->offset = total;
        v->bytes = z;
      }
      n++;
      k += b;
      total += z;
    }
  *count = n;
  *chunks = k;
  *bytes = total;
  return 0;
}
static inline size_t cats_exr_pyramid_bytes_v1748(const cats_exr_pyramid_config_v1748 *c, unsigned *level_count)
{
  unsigned n, k;
  size_t bytes;
  if (cats_exr__plan1748(c, NULL, &n, &k, &bytes))return 0;
  if (level_count) * level_count = n;
  return bytes;
}
static inline int cats_exr_pyramid_level_v1748(const cats_exr_pyramid_config_v1748 *c, unsigned index, cats_exr_level_v1748 *info)
{
  cats_exr_level_v1748 levels[289];
  unsigned n, k;
  size_t bytes;
  if (!info || cats_exr__plan1748(c, levels, &n, &k, &bytes) || index >= n)return -1;
  *info = levels[index];
  return 0;
}
static inline int cats_exr_encode_pyramid_v1748(const uint8_t *raw, size_t n, const cats_exr_pyramid_config_v1748 *cfg, size_t max_bytes, uint8_t **out, size_t *on)
{
  cats_exr_level_v1748 levels[289];
  unsigned count, blocks;
  size_t need;
  int status = cats_exr__plan1748(cfg, levels, &count, &blocks, &need);
  if (status)return status;
  if (n != need || !raw || !out || !on)return -1;
  const cats_exr_layout_v1714 *c = &cfg->layout;
  unsigned types[16] = {0}, linear[16] = {0}, x, y, w, h, tile = c->tile_width != 0;
  size_t pixel = levels[0].bytes / ((size_t)c->width * c->height);
  for (unsigned i = 0; i < c->channels; i++) {
    types[i] = c->channel[i].type;
    linear[i] = c->channel[i].p_linear;
  }
  cats_exr__layout_rect1714(c, 0, &x, &y, &w, &h);
  size_t block = (size_t)w * h * pixel, bound = block + block / 4 + 256;
  size_t allocation = 2048u+(size_t)(tile ? 28u : 16u) * blocks + need;
  if (max_bytes && max_bytes < allocation)allocation = max_bytes;
  /* Header is assembled in a separate fixed bound only if a tiny cap is given. */
  if (allocation < 2048u)allocation = 2048u;
  uint8_t *b = (uint8_t*)malloc(allocation),*plain = (uint8_t*)malloc(block),*pred = NULL,*comp = NULL;
  int32_t *hash = NULL;
  if (c->compression) {
    pred = (uint8_t*)malloc(block);
    comp = (uint8_t*)malloc(bound);
    if ((c->compression == 2 || c->compression == 3 || c->compression == 5))hash = (int32_t *)malloc(32768u * sizeof(*hash));
  }
  if (!b || !plain || (c->compression && (!pred || !comp || ((c->compression == 2 || c->compression == 3 || c->compression == 5) && !hash)))) {
    free(b);
    free(plain);
    free(pred);
    free(comp);
    free(hash);
    return -2;
  }
  cats_raster__put32(b, 20000630, 1);
  cats_raster__put32(b + 4, 2u | (tile ? 512u : 0u), 1);
  uint8_t a[800] = {0};
  size_t pos = 8, at = 0;
  for (unsigned i = 0; i < c->channels; i++) {
    size_t l = strlen(c->channel[i].name) +1;
    memcpy(a + at, c->channel[i].name, l);
    at += l;
    cats_raster__put32(a + at, types[i], 1);
    a[at + 4] = (uint8_t)c->channel[i].p_linear;
    cats_raster__put32(a + at + 8, 1, 1);
    cats_raster__put32(a + at + 12, 1, 1);
    at += 16;
  }
  pos += cats_exr__attr1710(b + pos, "channels", "chlist", a, (unsigned)at + 1);
  a[0] = (uint8_t)c->compression;
  pos += cats_exr__attr1710(b + pos, "compression", "compression", a, 1);
  cats_raster__put32(a, (uint32_t)c->x, 1);
  cats_raster__put32(a + 4, (uint32_t)c->y, 1);
  cats_raster__put32(a + 8, (uint32_t)((int64_t)c->x + c->width - 1), 1);
  cats_raster__put32(a + 12, (uint32_t)((int64_t)c->y + c->height - 1), 1);
  pos += cats_exr__attr1710(b + pos, "dataWindow", "box2i", a, 16);
  pos += cats_exr__attr1710(b + pos, "displayWindow", "box2i", a, 16);
  a[0] = 0;
  pos += cats_exr__attr1710(b + pos, "lineOrder", "lineOrder", a, 1);
  cats_raster__put32(a, 0x3f800000u, 1);
  pos += cats_exr__attr1710(b + pos, "pixelAspectRatio", "float", a, 4);
  memset(a, 0, 8);
  pos += cats_exr__attr1710(b + pos, "screenWindowCenter", "v2f", a, 8);
  cats_raster__put32(a, 0x3f800000u, 1);
  pos += cats_exr__attr1710(b + pos, "screenWindowWidth", "float", a, 4);
  if (tile) {
    cats_raster__put32(a, c->tile_width, 1);
    cats_raster__put32(a + 4, c->tile_height, 1);
    a[8] = (uint8_t)(cfg->level_mode + 16u * cfg->rounding);
    pos += cats_exr__attr1710(b + pos, "tiles", "tiledesc", a, 9);
  }
  b[pos++] = 0;
  size_t table = pos;
  pos += (size_t)blocks * 8;
  if (pos > allocation || (max_bytes && pos > max_bytes)) {
    free(b);
    free(plain);
    free(pred);
    free(comp);
    free(hash);
    return -3;
  }
  for (unsigned l = 0; l < count; l++) {
    const cats_exr_level_v1748 *v = &levels[l];
    cats_exr_layout_v1714 q = *c;
    q.width = v->width;
    q.height = v->height;
    for (unsigned k = 0; k < v->chunks; k++) {
      cats_exr__layout_rect1714(&q, k, &x, &y, &w, &h);
      size_t bytes = (size_t)w * h * pixel, z = 0;
      cats_exr__layout_copy1714(&q, x, y, w, h, types, pixel, raw + v->offset, plain, 0);
      if (c->compression >= 6)z = cats_exr__b44_enc1715(plain, w, h, c->channels, types, linear, c->compression == 7, comp, bytes);
      else if (c->compression == 4)z = cats_exr__piz_enc1714(plain, w, h, c->channels, types, comp, bytes);
      else if (c->compression) {
        size_t pn = bytes;
        if (c->compression == 5)pn = cats_exr__pxr_pack1714(plain, pred, w, h, c->channels, types);
        else cats_exr__predict1710(plain, pred, bytes);
        if (c->compression == 1)z = cats_exr__rle1710(pred, bytes, comp, bound);
        else if (!cats_exr_z__deflate_fixed(pred, pn, comp, bound, hash, 32768u, &z))z = 0;
      }
      const uint8_t *src = plain;
      size_t used = bytes;
      if (z && z < bytes) {
        src = comp;
        used = z;
      }
      size_t chunkhead = tile ? 20u : 8u;
      if (chunkhead + used > allocation - pos || (max_bytes && chunkhead + used > max_bytes - pos)) {
        free(b);
        free(plain);
        free(pred);
        free(comp);
        free(hash);
        return -3;
      }
      cats_raster__put64(b + table + 8u * (v->first_chunk + k), pos);
      if (tile) {
        cats_raster__put32(b + pos, x / c->tile_width, 1);
        cats_raster__put32(b + pos + 4, y / c->tile_height, 1);
        cats_raster__put32(b + pos + 8, v->lx, 1);
        cats_raster__put32(b + pos + 12, v->ly, 1);
        pos += 16;
      } else {
        cats_raster__put32(b + pos, (uint32_t)((int64_t)c->y + y), 1);
        pos += 4;
      }
      cats_raster__put32(b + pos, (uint32_t)used, 1);
      pos += 4;
      memcpy(b + pos, src, used);
      pos += used;
    }
  }
  free(plain);
  free(pred);
  free(comp);
  free(hash);
  if (max_bytes && pos > max_bytes) {
    free(b);
    return -3;
  }
  *out = b;
  *on = pos;
  return 0;
}
/* Lossless-only whole-file selection: mask bits 0..4 correspond to
 * NONE/RLE/ZIPS/ZIP/PIZ. Ties choose lower compression enum. */
static inline int cats_exr_encode_pyramid_auto_v1748(const uint8_t *raw, size_t n, const cats_exr_pyramid_config_v1748 *cfg, unsigned mask, size_t max_bytes, uint8_t **out, size_t *on, unsigned *chosen)
{
  if (!cfg || !out || !on || !chosen || !mask || (mask & ~31u))return -1;
  cats_exr_pyramid_config_v1748 q = *cfg;
  uint8_t *best = NULL;
  size_t bn = 0;
  unsigned bc = 0;
  int last = -3;
  for (unsigned m = 0; m <= 4; m++)if (mask & (1u << m)) {
      q.layout.compression = m;
      uint8_t *b = NULL;
      size_t z = 0;
      size_t cap = best ? bn : max_bytes;
      int rc = cats_exr_encode_pyramid_v1748(raw, n, &q, cap, &b, &z);
      if (rc == -2) {
        free(best);
        return rc;
      }
      if (rc) {
        last = rc;
        continue;
      }
      if (!best || z < bn) {
        free(best);
        best = b;
        bn = z;
        bc = m;
      } else free(b);
    }
  if (!best)return last;
  *out = best;
  *on = bn;
  *chosen = bc;
  return 0;
}
static inline int cats_exr_encode_layout_v1714(const uint8_t *raw, size_t n, const cats_exr_layout_v1714 *c, uint8_t **out, size_t *on)
{
  if (!c)return -1;
  cats_exr_pyramid_config_v1748 cfg;
  cfg.layout = *c;
  cfg.level_mode = 0;
  cfg.rounding = 0;
  return cats_exr_encode_pyramid_v1748(raw, n, &cfg, 0, out, on);
}
typedef struct cats_exr__range1714 {
  size_t a, b;
} cats_exr__range1714;
static inline int cats_exr__range_cmp1714(const void *aa, const void *bb)
{
  const cats_exr__range1714 *a = (const cats_exr__range1714*)aa,*b = (const cats_exr__range1714*)bb;
  return a->a < b->a ? -1 : a->a > b->a ? 1 : 0;
}
static inline int cats_exr__flat_header1749(const uint8_t *b, size_t n, size_t *position, unsigned tile, int old_only, cats_exr_pyramid_config_v1748 *cfg_out, unsigned *order_out)
{
  cats_exr_layout_v1714 c;
  memset(&c, 0, sizeof(c));
  size_t pos = *position;
  const char *name,*type;
  unsigned seen = 0, order = 0, mode = 0, round = 0;
  for (;;) {
    if (cats_exr__cstring1710(b, n, &pos, &name))return -1;
    if (!*name)break;
    if (cats_exr__cstring1710(b, n, &pos, &type) || n - pos < 4)return -1;
    uint32_t len = cats_raster__get32(b + pos, 1);
    pos += 4;
    if (len > n - pos || pos + len > 1048576u)return -1;
    const uint8_t *a = b + pos;
    pos += len;
    unsigned flag = 0;
    if (!strcmp(name, "channels")) {
      flag = 1;
      if (strcmp(type, "chlist"))return -1;
      size_t q = 0;
      const char *ch;
      for (;;) {
        if (cats_exr__cstring1710(a, len, &q, &ch))return -1;
        if (!*ch)break;
        if (c.channels == 16 || len - q < 16 || strlen(ch) > 31)return -3;
        cats_exr_channel_v1714 *v = &c.channel[c.channels++];
        memcpy(v->name, ch, strlen(ch) +1);
        v->type = cats_raster__get32(a + q, 1);
        v->p_linear = a[q + 4];
        if (cats_raster__get32(a + q + 8, 1) != 1 || cats_raster__get32(a + q + 12, 1) != 1)return -3;
        q += 16;
      }
      if (q != len)return -1;
    } else if (!strcmp(name, "compression")) {
      flag = 2;
      if (strcmp(type, "compression") || len != 1)return -1;
      c.compression = a[0];
      if (c.compression > 7)return -3;
    } else if (!strcmp(name, "dataWindow")) {
      flag = 4;
      if (strcmp(type, "box2i") || len != 16)return -1;
      int64_t xx = cats_raster__signed32(cats_raster__get32(a, 1)), yy = cats_raster__signed32(cats_raster__get32(a + 4, 1)), w = cats_raster__signed32(cats_raster__get32(a + 8, 1)) - xx + 1, h = cats_raster__signed32(cats_raster__get32(a + 12, 1)) - yy + 1;
      if (w < 1 || h < 1||w>65536 || h > 65536)return -1;
      c.x = (int32_t)xx;
      c.y = (int32_t)yy;
      c.width = (unsigned)w;
      c.height = (unsigned)h;
    } else if (!strcmp(name, "lineOrder")) {
      flag = 8;
      if (strcmp(type, "lineOrder") || len != 1 || a[0] > (tile ? 2 : 1))return -3;
      order = a[0];
    } else if (!strcmp(name, "displayWindow")) {
      flag = 16;
      if (strcmp(type, "box2i") || len != 16)return -1;
    } else if (!strcmp(name, "pixelAspectRatio")) {
      flag = 32;
      if (strcmp(type, "float") || len != 4)return -1;
    } else if (!strcmp(name, "screenWindowCenter")) {
      flag = 64;
      if (strcmp(type, "v2f") || len != 8)return -1;
    } else if (!strcmp(name, "screenWindowWidth")) {
      flag = 128;
      if (strcmp(type, "float") || len != 4)return -1;
    } else if (!strcmp(name, "tiles")) {
      if (!tile)continue;
      flag = 256;
      if (strcmp(type, "tiledesc") || len != 9 || (a[8] & ~19u) || (a[8] & 3u) > 2 || (old_only && a[8]))return -3;
      mode = a[8] & 3u;
      round = (a[8] >> 4) & 1u;
      c.tile_width = cats_raster__get32(a, 1);
      c.tile_height = cats_raster__get32(a + 4, 1);
      if (!c.tile_width || !c.tile_height)return -1;
    }
    if (seen & flag)return -1;
    seen |= flag;
  }
  if (seen != (tile ? 511u : 255u))return -1;
  cats_exr_pyramid_config_v1748 cfg;
  cfg.layout = c;
  cfg.level_mode = mode;
  cfg.rounding = round;
  *position = pos;
  *cfg_out = cfg;
  *order_out = order;
  return 0;
}
static inline int cats_exr__validate_chunks1749(const uint8_t *b, size_t n, const cats_exr_pyramid_config_v1748 *cfg, unsigned order, size_t table, size_t pos, int part, cats_exr__range1714 *ranges)
{
  cats_exr_level_v1748 levels[289];
  unsigned count, blocks;
  size_t need;
  int status = cats_exr__plan1748(cfg, levels, &count, &blocks, &need);
  if (status)return status;
  const cats_exr_layout_v1714 c = cfg->layout;
  unsigned tile = c.tile_width != 0, head = tile ? 20u : 8u, prefix = part >= 0 ? 4u : 0u, x, y, w, h;
  size_t pixel = levels[0].bytes / ((size_t)c.width * c.height);
  int bad = 0;
  if (table > n || (size_t)blocks * 8 > n - table || pos < table + (size_t)blocks * 8 || pos > n)return -1;
  for (unsigned l = 0; l < count && !bad; l++) {
    const cats_exr_level_v1748 *v = &levels[l];
    cats_exr_layout_v1714 qlayout = c;
    qlayout.width = v->width;
    qlayout.height = v->height;
    for (unsigned j = 0; j < v->chunks; j++) {
      unsigned k = v->first_chunk + j;
      cats_exr__layout_rect1714(&qlayout, j, &x, &y, &w, &h);
      uint64_t off = cats_raster__get64(b + table + 8u * k);
      if (off < pos || off > n || n - (size_t)off < head + prefix) {
        bad = 1;
        break;
      }
      if (prefix && cats_raster__get32(b + (size_t)off, 1) != (unsigned)part) {
        bad = 1;
        break;
      }
      const uint8_t *q = b + (size_t)off + prefix;
      if (tile ? (cats_raster__get32(q, 1) != x / c.tile_width || cats_raster__get32(q + 4, 1) != y / c.tile_height || cats_raster__get32(q + 8, 1) != v->lx || cats_raster__get32(q + 12, 1) != v->ly) : (cats_raster__signed32(cats_raster__get32(q, 1)) != (int64_t)c.y + y)) {
        bad = 1;
        break;
      }
      size_t z = cats_raster__get32(q + head - 4, 1), bytes = (size_t)w * h * pixel;
      if (!z || z > bytes || z > n - (size_t)off - head - prefix || (!c.compression && z != bytes)) {
        bad = 1;
        break;
      }
      ranges[k].a = (size_t)off;
      ranges[k].b = (size_t)off + head + prefix + z;
      if (!tile && k && (order ? ranges[k].b > ranges[k - 1].a : ranges[k].a < ranges[k - 1].b)) {
        bad = 1;
        break;
      }
    }
  }
  return bad ? -1 : 0;
}
static inline int cats_exr__decode_chunks1749(const uint8_t *b, const cats_exr_pyramid_config_v1748 *cfg, size_t table, unsigned prefix, size_t max_raw, int lx, int ly, uint8_t **out, size_t *on)
{
  const cats_exr_layout_v1714 c = cfg->layout;
  unsigned tile = c.tile_width != 0;
  int bad = 0;
  cats_exr_level_v1748 levels[289];
  unsigned count, blocks;
  size_t need;
  int status = cats_exr__plan1748(cfg, levels, &count, &blocks, &need);
  if (status)return status;
  int selected = -1;
  if (lx >= 0 || ly >= 0) {
    if (lx < 0 || ly < 0)return -1;
    for (unsigned l = 0; l < count; l++)if (levels[l].lx == (unsigned)lx && levels[l].ly == (unsigned)ly)selected = (int)l;
    if (selected < 0)return -1;
  }
  size_t output_bytes = selected < 0 ? need : levels[selected].bytes;
  if (max_raw && output_bytes > max_raw)return -3;
  unsigned x, y, w, h, types[16] = {0}, linear[16] = {0}, head = tile ? 20u : 8u;
  size_t pixel = levels[0].bytes / ((size_t)c.width * c.height), pxr_pixel = 0;
  for (unsigned i = 0; i < c.channels; i++) {
    types[i] = c.channel[i].type;
    linear[i] = c.channel[i].p_linear;
    pxr_pixel += types[i] == 1 ? 2u : types[i] == 2 ? 3u : 4u;
  }
  cats_exr_layout_v1714 work = c;
  if (selected >= 0) {
    work.width = levels[selected].width;
    work.height = levels[selected].height;
  }
  cats_exr__layout_rect1714(&work, 0, &x, &y, &w, &h);
  size_t block = (size_t)w * h * pixel;
  uint8_t *p = (uint8_t*)malloc(output_bytes),*plain = (uint8_t*)malloc(block),*pred = (uint8_t*)malloc(block);
  if (!p || !plain || !pred) {
    free(p);
    free(plain);
    free(pred);
    return -2;
  }
  for (unsigned l = 0; l < count && !bad; l++) {
    if (selected >= 0 && (unsigned)selected != l)continue;
    const cats_exr_level_v1748 *v = &levels[l];
    cats_exr_layout_v1714 q = c;
    q.width = v->width;
    q.height = v->height;
    for (unsigned j = 0; j < v->chunks; j++) {
      unsigned k = v->first_chunk + j;
      cats_exr__layout_rect1714(&q, j, &x, &y, &w, &h);
      size_t off = (size_t)cats_raster__get64(b + table + 8u * k) + prefix, bytes = (size_t)w * h * pixel, z = cats_raster__get32(b + off + head - 4, 1);
      const uint8_t *src = b + off + head;
      if (z < bytes) {
        if (c.compression >= 6)bad = cats_exr__b44_dec1715(src, z, w, h, c.channels, types, linear, plain);
        else if (c.compression == 4)bad = cats_exr__piz_dec1714(src, z, w, h, c.channels, types, plain);
        else {
          size_t pn = c.compression == 5 ? (size_t)w * h * pxr_pixel : bytes;
          bad = c.compression == 1 ? cats_exr__unrle1710(src, z, pred, pn) : cats_exr_z__inflate(src, z, pred, pn);
          if (!bad) {
            if (c.compression == 5)cats_exr__pxr_unpack1714(pred, plain, w, h, c.channels, types);
            else cats_exr__unpredict1710(pred, plain, bytes);
          }
        }
        if (bad)break;
        src = plain;
      }
      cats_exr__layout_copy1714(&q, x, y, w, h, types, pixel, src, p + (selected < 0 ? v->offset : 0), 1);
    }
  }
  free(plain);
  free(pred);
  if (bad) {
    free(p);
    return -1;
  }
  *out = p;
  *on = output_bytes;
  return 0;
}

static inline int cats_exr__decode_pyramid1748(const uint8_t *b, size_t n, size_t max_pixels, size_t max_raw, int lx, int ly, int old_only, cats_exr_pyramid_config_v1748 *info, uint8_t **out, size_t *on)
{
  if (!b || n < 9 || !info || !out || !on || cats_raster__get32(b, 1) != 20000630)return -1;
  uint32_t version = cats_raster__get32(b + 4, 1);
  if ((version & ~1536u) != 2)return -3;
  unsigned tile = (version & 512u) != 0;
  cats_exr_pyramid_config_v1748 cfg;
  size_t pos = 8, need;
  unsigned order, count, blocks;
  int rc = cats_exr__flat_header1749(b, n, &pos, tile, old_only, &cfg, &order);
  if (rc)return rc;
  if (max_pixels && (uint64_t)cfg.layout.width * cfg.layout.height > max_pixels)return -1;
  rc = cats_exr__plan1748(&cfg, NULL, &count, &blocks, &need);
  if (rc)return rc;
  if ((size_t)blocks * 8 > n - pos)return -1;
  cats_exr__range1714 *ranges = (cats_exr__range1714*)malloc((size_t)blocks * sizeof(*ranges));
  if (!ranges)return -2;
  rc = cats_exr__validate_chunks1749(b, n, &cfg, order, pos, pos + (size_t)blocks * 8, -1, ranges);
  if (!rc && tile) {
    qsort(ranges, blocks, sizeof(*ranges), cats_exr__range_cmp1714);
    for (unsigned k = 1; k < blocks; k++)if (ranges[k].a < ranges[k - 1].b) {
        rc = -1;
        break;
      }
  }
  free(ranges);
  if (rc)return rc;
  rc = cats_exr__decode_chunks1749(b, &cfg, pos, 0, max_raw, lx, ly, out, on);
  if (!rc) * info = cfg;
  return rc;
}

static inline int cats_exr_decode_pyramid_v1748(const uint8_t *b, size_t n, size_t max_raw, cats_exr_pyramid_config_v1748 *info, uint8_t **out, size_t *on)
{
  return cats_exr__decode_pyramid1748(b, n, 0, max_raw, -1, -1, 0, info, out, on);
}
/* Validate all chunk headers/ranges but decompress only the selected level. */
static inline int cats_exr_decode_pyramid_level_v1748(const uint8_t *b, size_t n, unsigned lx, unsigned ly, size_t max_raw, cats_exr_pyramid_config_v1748 *info, uint8_t **out, size_t *on)
{
  if (lx > 16 || ly > 16)return -1;
  return cats_exr__decode_pyramid1748(b, n, 0, max_raw, (int)lx, (int)ly, 0, info, out, on);
}
static inline int cats_exr_decode_layout_v1714(const uint8_t *b, size_t n, size_t max_pixels, cats_exr_layout_v1714 *info, uint8_t **out, size_t *on)
{
  if (!info)return -1;
  cats_exr_pyramid_config_v1748 cfg;
  int rc = cats_exr__decode_pyramid1748(b, n, max_pixels, 0, -1, -1, 1, &cfg, out, on);
  if (!rc) * info = cfg.layout;
  return rc;
}

/* v1749: standard flat multipart OpenEXR. A part reuses the existing
 * scanline/tile/pyramid codec; chunks add a 32-bit part number. Independent
 * part compression and a shared display window. Up to 64 parts, 1M chunks,
 * 256 MiB aggregate raw, 320 MiB file, 1 MiB headers. Deep parts excluded.
 * Only requested pixels are decoded; all part headers/chunk framing checked.
 * -1 malformed, -2 allocation, -3 unsupported or limit. Caller owns outputs. */
#define CATS_EXR_MULTIPART_MAX_V1749 64u
#define CATS_EXR_MULTIPART_FILE_MAX_V1749 (320u*1024u*1024u)
typedef struct cats_exr_multipart_info_v1749 {
  char name[256];
  cats_exr_pyramid_config_v1748 config;
  unsigned level_count, chunk_count;
  size_t raw_bytes;
} cats_exr_multipart_info_v1749;
typedef struct cats_exr_multipart_encoded_v1749 {
  const char *name;
  const uint8_t *file;
  size_t bytes;
} cats_exr_multipart_encoded_v1749;
typedef struct cats_exr_multipart_input_v1749 {
  const char *name;
  cats_exr_pyramid_config_v1748 config;
  const uint8_t *raw;
  size_t bytes;
  unsigned lossless_mask;
} cats_exr_multipart_input_v1749;
typedef struct cats_exr__part1749 {
  cats_exr_multipart_info_v1749 info;
  size_t start, header_end, table, display;
  unsigned order, tile, declared;
  uint32_t aspect;
  int32_t window[4];
  const uint8_t *timecode,*chromaticities;
} cats_exr__part1749;
static inline int cats_exr__part_name1749(const char *s, size_t n)
{
  if (!s || !n || n > 255)return -1;
  for (size_t i = 0; i < n; i++)if ((unsigned char)s[i] < 32 || (unsigned char)s[i] > 126)return -1;
  return 0;
}
/* Metadata scan first: type determines the flat header parser's tile mode.
 * Unknown attributes are retained by pack, not interpreted by pixel decode. */
static inline int cats_exr__part_header1749(const uint8_t *b, size_t n, size_t start, int multi, unsigned tile, cats_exr__part1749 *p)
{
  size_t pos = start;
  unsigned seen = 0;
  const char *name,*type;
  memset(p, 0, sizeof(*p));
  p->start = start;
  p->tile = tile;
  if (start >= n || !b[start])return -1;
  for (;;) {
    if (cats_exr__cstring1710(b, n, &pos, &name))return -1;
    if (!*name)break;
    if (cats_exr__cstring1710(b, n, &pos, &type) || !*type || n - pos < 4)return -1;
    uint32_t z = cats_raster__get32(b + pos, 1);
    pos += 4;
    if (z > n - pos || pos + z > 1048576u)return -1;
    const uint8_t *a = b + pos;
    unsigned flag = 0;
    if (!strcmp(name, "name")) {
      flag = 1;
      if (!multi || strcmp(type, "string") || cats_exr__part_name1749((const char *)a, z))return -3;
      memcpy(p->info.name, a, z);
    } else if (!strcmp(name, "type")) {
      flag = 2;
      if (!multi || strcmp(type, "string"))return -3;
      if (z == 13 && !memcmp(a, "scanlineimage", 13))p->tile = 0;
      else if (z == 10 && !memcmp(a, "tiledimage", 10))p->tile = 1;
      else return -3;
    } else if (!strcmp(name, "version")) {
      flag = 4;
      if (!multi || strcmp(type, "int") || z != 4 || cats_raster__get32(a, 1) != 1)return -3;
    } else if (!strcmp(name, "chunkCount")) {
      flag = 8;
      if (!multi || strcmp(type, "int") || z != 4)return -3;
      p->declared = cats_raster__get32(a, 1);
    } else if (!strcmp(name, "displayWindow")) {
      flag = 16;
      if (strcmp(type, "box2i") || z != 16)return -1;
      p->display = pos;
      for (unsigned i = 0; i < 4; i++)p->window[i] = (int32_t)cats_raster__signed32(cats_raster__get32(a + 4 * i, 1));
      if (p->window[2] < p->window[0] || p->window[3] < p->window[1])return -1;
    } else if (!strcmp(name, "pixelAspectRatio")) {
      flag = 32;
      if (strcmp(type, "float") || z != 4)return -1;
      p->aspect = cats_raster__get32(a, 1);
      if (!p->aspect || p->aspect >= 0x7f800000u)return -1;
    } else if (!strcmp(name, "timeCode")) {
      flag = 64;
      if (strcmp(type, "timecode") || z != 8)return -1;
      p->timecode = a;
    } else if (!strcmp(name, "chromaticities")) {
      flag = 128;
      if (strcmp(type, "chromaticities") || z != 32)return -1;
      p->chromaticities = a;
    }
    if (seen & flag)return -1;
    seen |= flag;
    pos += z;
  }
  if (pos > 1048576u || (seen & 48u) != 48u || (multi && (seen & 11u) != 11u))return -1;
  p->header_end = pos;
  size_t q = start;
  int rc = cats_exr__flat_header1749(b, n, &q, p->tile, 0, &p->info.config, &p->order);
  if (rc)return rc;
  if (q != pos)return -1;
  rc = cats_exr__plan1748(&p->info.config, NULL, &p->info.level_count, &p->info.chunk_count, &p->info.raw_bytes);
  if (rc)return rc;
  if (multi && p->declared != p->info.chunk_count)return -1;
  return 0;
}
static inline int cats_exr__shared1749(const cats_exr__part1749 *p, unsigned n, int same_window, int32_t window[4])
{
  const uint8_t *tc = NULL,*ch = NULL;
  memcpy(window, p[0].window, 4 * sizeof(int32_t));
  for (unsigned i = 0; i < n; i++) {
    if (p[i].aspect != p[0].aspect)return -1;
    if (same_window && memcmp(window, p[i].window, 4 * sizeof(int32_t)))return -1;
    for (unsigned j = 0; j < 4; j++) {
      if (j < 2 ? window[j] > p[i].window[j] : window[j] < p[i].window[j])window[j] = p[i].window[j];
    }
    if (p[i].timecode) {
      if (tc && memcmp(tc, p[i].timecode, 8))return -1;
      tc = p[i].timecode;
    }
    if (p[i].chromaticities) {
      if (ch && memcmp(ch, p[i].chromaticities, 32))return -1;
      ch = p[i].chromaticities;
    }
    for (unsigned j = 0; j < i; j++)if (!strcmp(p[i].info.name, p[j].info.name))return -1;
  }
  if ((int64_t)window[2] - window[0] + 1 > INT32_MAX || (int64_t)window[3] - window[1] + 1 > INT32_MAX)return -3;
  return 0;
}
/* Pack supported standalone EXR files without changing their compressed
 * chunks. Input part metadata (other than displayWindow) is preserved.
 * Common displayWindow is their union; common aspect/shared attrs must agree.
 * Name/type/version/chunkCount are created here, not taken from sources. */
static inline int cats_exr_pack_multipart_v1749(const cats_exr_multipart_encoded_v1749 *parts, unsigned count, size_t max_bytes, uint8_t **out, size_t *on)
{
  if (!parts || !out || !on || count < 2 || count > CATS_EXR_MULTIPART_MAX_V1749)return -1;
  cats_exr__part1749 *p = (cats_exr__part1749*)calloc(count, sizeof(*p));
  if (!p)return -2;
  size_t total = 9, headers = 9, raw = 0;
  unsigned chunks = 0, flags = 0;
  int rc = 0;
  int32_t window[4];
  uint8_t *result = NULL;
  for (unsigned i = 0; i < count && !rc; i++) {
    const uint8_t *b = parts[i].file;
    size_t n = parts[i].bytes;
    const char *name = parts[i].name;
    if (!b || n < 9 || !name || cats_exr__part_name1749(name, strlen(name)) || cats_raster__get32(b, 1) != 20000630) {
      rc = -1;
      break;
    }
    uint32_t v = cats_raster__get32(b + 4, 1);
    if ((v & ~1536u) != 2) {
      rc = -3;
      break;
    }
    flags |= v & 1024u;
    rc = cats_exr__part_header1749(b, n, 8, 0, (v & 512u) != 0, p + i);
    if (rc)break;
    memcpy(p[i].info.name, name, strlen(name) +1);
    p[i].table = p[i].header_end;
    unsigned k = p[i].info.chunk_count;
    size_t add = p[i].header_end - 8 + 128 + strlen(name);
    if (add > 1048576u-headers || k > 1048576u-chunks || p[i].info.raw_bytes > 256u * 1024u * 1024u-raw) {
      rc = -3;
      break;
    }
    headers += add;
    chunks += k;
    raw += p[i].info.raw_bytes;
    cats_exr__range1714 *ranges = (cats_exr__range1714*)malloc((size_t)k * sizeof(*ranges));
    if (!ranges) {
      rc = -2;
      break;
    }
    if ((size_t)k * 8 > n - p[i].table)rc = -1;
    else rc = cats_exr__validate_chunks1749(b, n, &p[i].info.config, p[i].order, p[i].table, p[i].table + (size_t)k * 8, -1, ranges);
    if (!rc) {
      qsort(ranges, k, sizeof(*ranges), cats_exr__range_cmp1714);
      for (unsigned j = 1; j < k; j++)if (ranges[j].a < ranges[j - 1].b) {
          rc = -1;
          break;
        }
    }
    if (!rc) { /* Exact header additions: name,type,version,chunkCount. */
      size_t extra = (5 + 7 + 4 + strlen(name)) + (5 + 7 + 4 + (p[i].tile ? 10u : 13u)) + (8 + 4 + 4 + 4) + (11 + 4 + 4 + 4);
      size_t head = p[i].header_end - 8 + extra;
      if (head > CATS_EXR_MULTIPART_FILE_MAX_V1749 - total || (size_t)k * 12 > CATS_EXR_MULTIPART_FILE_MAX_V1749 - total - head)rc = -3;
      else {
        total += head + (size_t)k * 12;
        for (unsigned j = 0; j < k; j++) {
          size_t z = ranges[j].b - ranges[j].a;
          if (z > CATS_EXR_MULTIPART_FILE_MAX_V1749 - total) {
            rc = -3;
            break;
          }
          total += z;
        }
      }
    }
    free(ranges);
  }
  if (!rc)rc = cats_exr__shared1749(p, count, 0, window);
  if (!rc && max_bytes && total > max_bytes)rc = -3;
  if (!rc) {
    result = (uint8_t*)malloc(total);
    if (!result)rc = -2;
  }
  if (!rc) {
    cats_raster__put32(result, 20000630, 1);
    cats_raster__put32(result + 4, 0x1002u | flags, 1);
    size_t pos = 8;
    for (unsigned i = 0; i < count; i++) {
      const uint8_t *b = parts[i].file;
      size_t h = p[i].header_end - 9;
      memcpy(result + pos, b + 8, h);
      for (unsigned j = 0; j < 4; j++)cats_raster__put32(result + pos + p[i].display - 8 + 4 * j, (uint32_t)window[j], 1);
      pos += h;
      const char *name = p[i].info.name,*kind = p[i].tile ? "tiledimage" : "scanlineimage";
      uint8_t a[4];
      pos += cats_exr__attr1710(result + pos, "name", "string", (const uint8_t*)name, (unsigned)strlen(name));
      pos += cats_exr__attr1710(result + pos, "type", "string", (const uint8_t*)kind, (unsigned)strlen(kind));
      cats_raster__put32(a, 1, 1);
      pos += cats_exr__attr1710(result + pos, "version", "int", a, 4);
      cats_raster__put32(a, p[i].info.chunk_count, 1);
      pos += cats_exr__attr1710(result + pos, "chunkCount", "int", a, 4);
      result[pos++] = 0;
    }
    result[pos++] = 0;
    size_t table = pos;
    pos += (size_t)chunks * 8;
    for (unsigned i = 0; i < count; i++) {
      const uint8_t *b = parts[i].file;
      unsigned head = p[i].tile ? 20u : 8u, k = p[i].info.chunk_count;
      /* Preserve physical scanline order when lineOrder is DECREASING_Y. */
      for (unsigned j = 0; j < k; j++) {
        unsigned q = !p[i].tile && p[i].order ? k - 1 - j : j;
        size_t off = (size_t)cats_raster__get64(b + p[i].table + 8u * q), z = head + cats_raster__get32(b + off + head - 4, 1);
        cats_raster__put64(result + table + 8u * q, pos);
        cats_raster__put32(result + pos, i, 1);
        memcpy(result + pos + 4, b + off, z);
        pos += 4 + z;
      }
      table += (size_t)k * 8;
    }
    if (pos != total) {
      free(result);
      result = NULL;
      rc = -1;
    }
  }
  free(p);
  if (rc)return rc;
  *out = result;
  *on = total;
  return 0;
}
/* Select by actual multipart contribution: a single-file size plus four
 * bytes per chunk (the part number). For scanline compression the chunk
 * count can change, unlike tiled compression. The other added attributes
 * have the same sizes for every candidate. Tie: lower compression enum. */
static inline int cats_exr__encode_part1749(const cats_exr_multipart_input_v1749 *part, size_t max_bytes, uint8_t **out, size_t *on)
{
  if (!part->lossless_mask)return cats_exr_encode_pyramid_v1748(part->raw, part->bytes, &part->config, max_bytes, out, on);
  if (part->lossless_mask & ~31u)return -1;
  cats_exr_pyramid_config_v1748 cfg = part->config;
  uint8_t *best = NULL;
  size_t bn = 0, score = SIZE_MAX;
  int last = -3;
  for (unsigned c = 0; c < 5; c++)if (part->lossless_mask & (1u << c)) {
      cfg.layout.compression = c;
      size_t need = 0, n = 0;
      unsigned k = 0, l = 0;
      uint8_t *b = NULL;
      int rc = cats_exr__plan1748(&cfg, NULL, &l, &k, &need);
      if (rc) {
        last = rc;
        continue;
      }
      size_t cap = best && score < max_bytes ? score : max_bytes;
      if (best && !max_bytes)cap = score;
      rc = cats_exr_encode_pyramid_v1748(part->raw, part->bytes, &cfg, cap, &b, &n);
      if (rc == -2) {
        free(best);
        return rc;
      }
      if (rc) {
        last = rc;
        continue;
      }
      size_t cost = n + (size_t)4 * k;
      if (cost < score) {
        free(best);
        best = b;
        bn = n;
        score = cost;
      } else free(b);
    }
  if (!best)return last;
  *out = best;
  *on = bn;
  return 0;
}
/* Raw encoder: each part has its own compression and explicit pyramid data.
 * A nonzero lossless_mask compares all enabled lossless multipart sizes. */
static inline int cats_exr_encode_multipart_v1749(const cats_exr_multipart_input_v1749 *parts, unsigned count, size_t max_bytes, uint8_t **out, size_t *on)
{
  if (!parts || !out || !on || count < 2 || count > CATS_EXR_MULTIPART_MAX_V1749)return -1;
  cats_exr_multipart_encoded_v1749 enc[64];
  uint8_t *owned[64] = {0};
  memset(enc, 0, sizeof(enc));
  size_t raw = 0;
  unsigned chunks = 0;
  int rc = 0;
  for (unsigned i = 0; i < count && !rc; i++) {
    size_t z = 0;
    unsigned k = 0, l = 0;
    rc = cats_exr__plan1748(&parts[i].config, NULL, &l, &k, &z);
    if (rc)break;
    if (!parts[i].raw || z != parts[i].bytes || !parts[i].name || cats_exr__part_name1749(parts[i].name, strlen(parts[i].name))) {
      rc = -1;
      break;
    }
    if (z > 256u * 1024u * 1024u-raw || k > 1048576u-chunks) {
      rc = -3;
      break;
    }
    raw += z;
    chunks += k;
    enc[i].name = parts[i].name;
    rc = cats_exr__encode_part1749(parts + i, max_bytes, &owned[i], &enc[i].bytes);
    enc[i].file = owned[i];
  }
  if (!rc)rc = cats_exr_pack_multipart_v1749(enc, count, max_bytes, out, on);
  for (unsigned i = 0; i < count; i++)free(owned[i]);
  return rc;
}
/* Parse all headers and global directory ranges before exposing a part.
 * Selected decode uses the same chunk core directly (no standalone rewrite). */
static inline int cats_exr__multipart_parse1749(const uint8_t *b, size_t n, cats_exr__part1749 p[64], unsigned *count)
{
  if (!b || n < 10 || n > CATS_EXR_MULTIPART_FILE_MAX_V1749 || cats_raster__get32(b, 1) != 20000630)return -1;
  uint32_t version = cats_raster__get32(b + 4, 1);
  if ((version & ~1024u) != 0x1002u)return -3;
  size_t pos = 8, raw = 0;
  unsigned k = 0, total = 0;
  int rc = 0;
  int32_t window[4];
  while (pos < n && b[pos]) {
    if (k == 64)return -3;
    rc = cats_exr__part_header1749(b, n, pos, 1, 0, p + k);
    if (rc)return rc;
    pos = p[k].header_end;
    if (p[k].info.chunk_count > 1048576u-total || p[k].info.raw_bytes > 256u * 1024u * 1024u-raw)return -3;
    total += p[k].info.chunk_count;
    raw += p[k].info.raw_bytes;
    k++;
  }
  if (k < 2 || pos >= n || pos >= 1048576u)return -1;
  pos++;
  rc = cats_exr__shared1749(p, k, 1, window);
  if (rc)return rc;
  if ((size_t)total * 8 > n - pos)return -1;
  for (unsigned i = 0; i < k; i++) {
    p[i].table = pos;
    pos += (size_t)p[i].info.chunk_count * 8;
  }
  cats_exr__range1714 *ranges = (cats_exr__range1714*)malloc((size_t)total * sizeof(*ranges));
  if (!ranges)return -2;
  unsigned at = 0;
  for (unsigned i = 0; i < k && !rc; i++) {
    rc = cats_exr__validate_chunks1749(b, n, &p[i].info.config, p[i].order, p[i].table, pos, (int)i, ranges + at);
    at += p[i].info.chunk_count;
  }
  if (!rc) {
    qsort(ranges, total, sizeof(*ranges), cats_exr__range_cmp1714);
    for (unsigned i = 1; i < total; i++)if (ranges[i].a < ranges[i - 1].b) {
        rc = -1;
        break;
      }
  }
  free(ranges);
  if (rc)return rc;
  *count = k;
  return 0;
}
static inline int cats_exr_multipart_read_info_v1749(const uint8_t *b, size_t n, cats_exr_multipart_info_v1749 *info, unsigned capacity, unsigned *count)
{
  if (!count || (!info && capacity))return -1;
  cats_exr__part1749 *p = (cats_exr__part1749*)calloc(64, sizeof(*p));
  if (!p)return -2;
  unsigned k = 0;
  int rc = cats_exr__multipart_parse1749(b, n, p, &k);
  if (!rc && info && capacity < k)rc = -3;
  if (!rc) {
    if (info)for (unsigned i = 0; i < k; i++)info[i] = p[i].info;
    *count = k;
  }
  free(p);
  return rc;
}
static inline int cats_exr__multipart_decode1749(const uint8_t *b, size_t n, unsigned part, int lx, int ly, size_t max_raw, cats_exr_multipart_info_v1749 *info, uint8_t **out, size_t *on)
{
  if (!out || !on || part >= 64)return -1;
  cats_exr__part1749 *p = (cats_exr__part1749*)calloc(64, sizeof(*p));
  if (!p)return -2;
  unsigned k = 0;
  int rc = cats_exr__multipart_parse1749(b, n, p, &k);
  if (!rc && part >= k)rc = -1;
  if (!rc)rc = cats_exr__decode_chunks1749(b, &p[part].info.config, p[part].table, 4, max_raw, lx, ly, out, on);
  if (!rc && info) * info = p[part].info;
  free(p);
  return rc;
}
static inline int cats_exr_decode_multipart_part_v1749(const uint8_t *b, size_t n, unsigned part, size_t max_raw, cats_exr_multipart_info_v1749 *info, uint8_t **out, size_t *on)
{
  return cats_exr__multipart_decode1749(b, n, part, -1, -1, max_raw, info, out, on);
}
static inline int cats_exr_decode_multipart_level_v1749(const uint8_t *b, size_t n, unsigned part, unsigned lx, unsigned ly, size_t max_raw, cats_exr_multipart_info_v1749 *info, uint8_t **out, size_t *on)
{
  if (lx > 16 || ly > 16)return -1;
  return cats_exr__multipart_decode1749(b, n, part, (int)lx, (int)ly, max_raw, info, out, on);
}

/* v1750: single-part, one-level Deep OpenEXR (scanline or tiled).
 * Counts are native uint32_t, in row-major pixel order. Samples are packed
 * little-endian tuples in sorted channel order, pixel then sample order.
 * Zero samples are valid. No depth sorting, compositing or float arithmetic.
 * NONE/RLE/ZIPS, independent cumulative count and sample chunks; raw fallback.
 * Limits: combined counts+samples <=256 MiB; each sample chunk <=64 MiB;
 * <=1,048,576 chunks; file <=320 MiB. Outputs unchanged on failure. */
#define CATS_EXR_DEEP_RAW_MAX_V1750 (256u*1024u*1024u)
#define CATS_EXR_DEEP_CHUNK_MAX_V1750 (64u*1024u*1024u)
typedef struct cats_exr_deep_info_v1750 {
  cats_exr_layout_v1714 layout;
  unsigned chunk_count, max_samples_per_pixel;
  size_t sample_bytes;
  char name[256];
} cats_exr_deep_info_v1750;
static inline size_t cats_exr__deep_pixel1750(const cats_exr_layout_v1714 *c)
{
  if (!c || c->compression > 2 || !cats_exr_layout_bytes_v1714(c))return 0;
  size_t p = 0;
  for (unsigned i = 0; i < c->channels; i++)p += c->channel[i].type == 1 ? 2u : 4u;
  return p;
}
static inline int cats_exr__deep_index1750(const uint32_t *counts, size_t n, size_t pixel, size_t limit, uint32_t *idx, size_t *bytes, unsigned *max_count)
{
  if (!counts || !pixel || n > CATS_EXR_DEEP_RAW_MAX_V1750 / 4u || n * 4u > limit)return -3;
  size_t max_total = (limit - n * 4u) / pixel, total = 0;
  unsigned largest = 0;
  for (size_t i = 0; i < n; i++) {
    if (idx)idx[i] = (uint32_t)total;
    uint32_t v = counts[i];
    if (v > max_total - total)return -3;
    total += v;
    if (v > largest)largest = v;
  }
  if (idx)idx[n] = (uint32_t)total;
  *bytes = total * pixel;
  *max_count = largest;
  return 0;
}
static inline int cats_exr_deep_sample_bytes_v1750(const cats_exr_layout_v1714 *c, const uint32_t *counts, size_t n, size_t *bytes)
{
  size_t pixel = cats_exr__deep_pixel1750(c);
  unsigned m;
  if (!pixel || !bytes || !counts || n != (size_t)c->width * c->height)return -1;
  return cats_exr__deep_index1750(counts, n, pixel, CATS_EXR_DEEP_RAW_MAX_V1750, NULL, bytes, &m);
}
static inline size_t cats_exr__deep_chunk_samples1750(const cats_exr_layout_v1714 *c, const uint32_t *idx, unsigned x, unsigned y, unsigned w, unsigned h)
{
  size_t t = 0;
  for (unsigned j = 0; j < h; j++) {
    size_t p = (size_t)(y + j) * c->width + x;
    t += idx[p + w] - idx[p];
  }
  return t;
}
static inline void cats_exr__deep_copy1750(const cats_exr_layout_v1714 *c, const uint32_t *idx, size_t pixel, unsigned x, unsigned y, unsigned w, unsigned h, uint8_t *tuples, uint8_t *plain, int inverse)
{
  size_t pos = 0;
  for (unsigned j = 0; j < h; j++) {
    size_t start = (size_t)(y + j) * c->width + x, channel = 0;
    for (unsigned k = 0; k < c->channels; k++) {
      size_t step = c->channel[k].type == 1 ? 2u : 4u;
      for (uint32_t s = idx[start]; s < idx[start + w]; s++) {
        size_t off = (size_t)s * pixel + channel;
        if (inverse)memcpy(tuples + off, plain + pos, step);
        else memcpy(plain + pos, tuples + off, step);
        pos += step;
      }
      channel += step;
    }
  }
}
/* Pack each independent deep sub-block; raw fallback if not strictly smaller. */
static inline size_t cats_exr__deep_pack1750(unsigned comp, const uint8_t *plain, size_t n, uint8_t *pred, uint8_t *packed, int32_t *hash)
{
  if (!comp || !n)return 0;
  cats_exr__predict1710(plain, pred, n);
  size_t z = 0;
  if (comp == 1)z = cats_exr__rle1710(pred, n, packed, n);
  else if (!cats_exr_z__deflate_fixed(pred, n, packed, n, hash, 32768u, &z))z = 0;
  return z < n ? z : 0;
}
static inline int cats_exr__deep_unpack1750(unsigned comp, const uint8_t *packed, size_t z, uint8_t *plain, size_t n, uint8_t *pred)
{
  if (z == n) {
    if (n)memcpy(plain, packed, n);
    return 0;
  }
  if (!comp || !z || z > n)return -1;
  int rc = comp == 1 ? cats_exr__unrle1710(packed, z, pred, n) : cats_exr_z__inflate(packed, z, pred, n);
  if (!rc)cats_exr__unpredict1710(pred, plain, n);
  return rc ? -1 : 0;
}
static inline int cats_exr__deep_name1750(const char *s)
{
  if (!s)return 0;
  size_t n = strlen(s);
  if (!n || n > 255)return 0;
  for (size_t i = 0; i < n; i++)if ((unsigned char)s[i] < 32 || (unsigned char)s[i] > 126)return 0;
  return 1;
}
static inline int cats_exr_encode_deep_v1750(const cats_exr_layout_v1714 *c, const char *name, const uint32_t *counts, size_t count_n, const uint8_t *samples, size_t sample_n, size_t max_bytes, uint8_t **out, size_t *on)
{
  size_t pixel = cats_exr__deep_pixel1750(c), need = 0;
  if (!pixel || !cats_exr__deep_name1750(name) || !out || !on || !counts || count_n != (size_t)c->width * c->height || (!samples && sample_n))return -1;
  unsigned max_count = 0;
  int rc = cats_exr__deep_index1750(counts, count_n, pixel, CATS_EXR_DEEP_RAW_MAX_V1750, NULL, &need, &max_count);
  if (rc)return rc;
  if (need != sample_n)return -1;
  unsigned blocks = cats_exr__layout_chunks1714(c), tile = c->tile_width != 0, head = tile ? 40u : 28u, x, y, w, h;
  size_t allocation = 2048u+(size_t)(head + 8u) * blocks + count_n * 4u+sample_n;
  if (allocation > CATS_EXR_MULTIPART_FILE_MAX_V1749)allocation = CATS_EXR_MULTIPART_FILE_MAX_V1749;
  if (max_bytes && max_bytes < allocation)allocation = max_bytes;
  if (allocation < 2048u)allocation = 2048u;
  uint32_t *idx = (uint32_t*)malloc((count_n + 1) * sizeof(*idx));
  if (!idx)return -2;
  rc = cats_exr__deep_index1750(counts, count_n, pixel, CATS_EXR_DEEP_RAW_MAX_V1750, idx, &need, &max_count);
  if (rc) {
    free(idx);
    return rc;
  }
  size_t cb = 0, sb = 0;
  for (unsigned k = 0; k < blocks; k++) {
    cats_exr__layout_rect1714(c, k, &x, &y, &w, &h);
    size_t b = (size_t)w * h * 4u, s = cats_exr__deep_chunk_samples1750(c, idx, x, y, w, h) * pixel;
    if (b > cb)cb = b;
    if (s > sb)sb = s;
  }
  if (cb > CATS_EXR_DEEP_CHUNK_MAX_V1750 || sb > CATS_EXR_DEEP_CHUNK_MAX_V1750) {
    free(idx);
    return -3;
  }
  size_t work = cb > sb ? cb : sb;
  uint8_t *b = (uint8_t*)malloc(allocation),*plain = (uint8_t*)malloc(work),*pred = c->compression ? (uint8_t*)malloc(work) : NULL,*packed = c->compression ? (uint8_t*)malloc(work) : NULL;
  int32_t *hash = c->compression == 2 ? (int32_t*)malloc(32768u * sizeof(*hash)) : NULL;
  if (!b || !plain || (c->compression && (!pred || !packed || (c->compression == 2 && !hash)))) {
    rc = -2;
    goto done;
  }
  {
    uint8_t a[800] = {0};
    size_t pos = 8, at = 0, table;
    cats_raster__put32(b, 20000630, 1);
    cats_raster__put32(b + 4, 0x802, 1);
    for (unsigned i = 0; i < c->channels; i++) {
      size_t l = strlen(c->channel[i].name) +1;
      memcpy(a + at, c->channel[i].name, l);
      at += l;
      cats_raster__put32(a + at, c->channel[i].type, 1);
      a[at + 4] = (uint8_t)c->channel[i].p_linear;
      cats_raster__put32(a + at + 8, 1, 1);
      cats_raster__put32(a + at + 12, 1, 1);
      at += 16;
    }
    pos += cats_exr__attr1710(b + pos, "channels", "chlist", a, (unsigned)at + 1);
    a[0] = (uint8_t)c->compression;
    pos += cats_exr__attr1710(b + pos, "compression", "compression", a, 1);
    cats_raster__put32(a, (uint32_t)c->x, 1);
    cats_raster__put32(a + 4, (uint32_t)c->y, 1);
    cats_raster__put32(a + 8, (uint32_t)((int64_t)c->x + c->width - 1), 1);
    cats_raster__put32(a + 12, (uint32_t)((int64_t)c->y + c->height - 1), 1);
    pos += cats_exr__attr1710(b + pos, "dataWindow", "box2i", a, 16);
    pos += cats_exr__attr1710(b + pos, "displayWindow", "box2i", a, 16);
    a[0] = 0;
    pos += cats_exr__attr1710(b + pos, "lineOrder", "lineOrder", a, 1);
    cats_raster__put32(a, 0x3f800000u, 1);
    pos += cats_exr__attr1710(b + pos, "pixelAspectRatio", "float", a, 4);
    memset(a, 0, 8);
    pos += cats_exr__attr1710(b + pos, "screenWindowCenter", "v2f", a, 8);
    cats_raster__put32(a, 0x3f800000u, 1);
    pos += cats_exr__attr1710(b + pos, "screenWindowWidth", "float", a, 4);
    if (tile) {
      cats_raster__put32(a, c->tile_width, 1);
      cats_raster__put32(a + 4, c->tile_height, 1);
      a[8] = 0;
      pos += cats_exr__attr1710(b + pos, "tiles", "tiledesc", a, 9);
    }
    pos += cats_exr__attr1710(b + pos, "name", "string", (const uint8_t*)name, (unsigned)strlen(name));
    const char *kind = tile ? "deeptile" : "deepscanline";
    pos += cats_exr__attr1710(b + pos, "type", "string", (const uint8_t*)kind, (unsigned)strlen(kind));
    cats_raster__put32(a, 1, 1);
    pos += cats_exr__attr1710(b + pos, "version", "int", a, 4);
    cats_raster__put32(a, blocks, 1);
    pos += cats_exr__attr1710(b + pos, "chunkCount", "int", a, 4);
    cats_raster__put32(a, max_count, 1);
    pos += cats_exr__attr1710(b + pos, "maxSamplesPerPixel", "int", a, 4);
    b[pos++] = 0;
    table = pos;
    pos += (size_t)blocks * 8u;
    if (pos > allocation || (max_bytes && pos > max_bytes)) {
      rc = -3;
      goto done;
    }
    for (unsigned k = 0; k < blocks; k++) {
      cats_exr__layout_rect1714(c, k, &x, &y, &w, &h);
      size_t cn = (size_t)w * h * 4u, sn = cats_exr__deep_chunk_samples1750(c, idx, x, y, w, h) * pixel;
      if (head > allocation - pos || (max_bytes && head > max_bytes - pos)) {
        rc = -3;
        goto done;
      }
      cats_raster__put64(b + table + 8u * k, pos);
      size_t start = pos;
      if (tile) {
        cats_raster__put32(b + pos, x / c->tile_width, 1);
        cats_raster__put32(b + pos + 4, y / c->tile_height, 1);
        cats_raster__put64(b + pos + 8, 0);
        pos += 16;
      } else {
        cats_raster__put32(b + pos, (uint32_t)((int64_t)c->y + y), 1);
        pos += 4;
      }
      size_t sizes = pos;
      pos = start + head;
      for (unsigned j = 0; j < h; j++) {
        uint32_t sum = 0;
        for (unsigned i = 0; i < w; i++) {
          sum += counts[(size_t)(y + j) * c->width + x + i];
          cats_raster__put32(plain + 4u * ((size_t)j * w + i), sum, 1);
        }
      }
      size_t z = cats_exr__deep_pack1750(c->compression, plain, cn, pred, packed, hash), use = z ? z : cn;
      if (use > allocation - pos || (max_bytes && use > max_bytes - pos)) {
        rc = -3;
        goto done;
      }
      cats_raster__put64(b + sizes, use);
      memcpy(b + pos, z ? packed : plain, use);
      pos += use;
      if (sn)cats_exr__deep_copy1750(c, idx, pixel, x, y, w, h, (uint8_t *)samples, plain, 0);
      z = cats_exr__deep_pack1750(c->compression, plain, sn, pred, packed, hash);
      use = z ? z : sn;
      if (use > allocation - pos || (max_bytes && use > max_bytes - pos)) {
        rc = -3;
        goto done;
      }
      cats_raster__put64(b + sizes + 8, use);
      cats_raster__put64(b + sizes + 16, sn);
      if (use)memcpy(b + pos, z ? packed : plain, use);
      pos += use;
    }
    *out = b;
    *on = pos;
    b = NULL;
    rc = 0;
  }
done: free(idx);
  free(b);
  free(plain);
  free(pred);
  free(packed);
  free(hash);
  return rc;
}
static inline int cats_exr_encode_deep_auto_v1750(const cats_exr_layout_v1714 *c, const char *name, const uint32_t *counts, size_t count_n, const uint8_t *samples, size_t sample_n, unsigned mask, size_t max_bytes, uint8_t **out, size_t *on, unsigned *chosen)
{
  if (!c || !out || !on || !mask || (mask & ~7u))return -1;
  cats_exr_layout_v1714 q = *c;
  uint8_t *best = NULL;
  size_t bn = 0;
  unsigned bc = 0;
  int last = -3;
  for (unsigned i = 0; i < 3; i++)if (mask & (1u << i)) {
      q.compression = i;
      uint8_t *p = NULL;
      size_t n = 0;
      int rc = cats_exr_encode_deep_v1750(&q, name, counts, count_n, samples, sample_n, max_bytes, &p, &n);
      if (rc) {
        if (rc != -3) {
          free(best);
          return rc;
        }
        last = rc;
        continue;
      }
      if (!best || n < bn) {
        free(best);
        best = p;
        bn = n;
        bc = i;
      } else free(p);
    }
  if (!best)return last;
  *out = best;
  *on = bn;
  if (chosen) * chosen = bc;
  return 0;
}
/* Read only supported single deep headers. Unknown metadata is skipped. */
static inline int cats_exr__deep_header1750(const uint8_t *b, size_t n, cats_exr_deep_info_v1750 *info, size_t *table, unsigned *order)
{
  if (!b || n < 10 || n > CATS_EXR_MULTIPART_FILE_MAX_V1749 || cats_raster__get32(b, 1) != 20000630 || (cats_raster__get32(b + 4, 1) & ~0x400u) != 0x802u)return -1;
  size_t pos = 8;
  unsigned flags = 0, tile = 0, blocks = 0;
  const char *name,*type;
  memset(info, 0, sizeof(*info));
  for (;;) {
    if (cats_exr__cstring1710(b, n, &pos, &name))return -1;
    if (!*name)break;
    if (cats_exr__cstring1710(b, n, &pos, &type) || n - pos < 4)return -1;
    unsigned len = cats_raster__get32(b + pos, 1);
    pos += 4;
    if (len > n - pos || pos + len > 1048576u)return -1;
    const uint8_t *a = b + pos;
    pos += len;
    unsigned flag = 0;
    if (!strcmp(name, "type")) {
      flag = 1;
      if (strcmp(type, "string"))return -1;
      if (len == 8 && !memcmp(a, "deeptile", 8))tile = 1;
      else if (len != 12 || memcmp(a, "deepscanline", 12))return -3;
    } else if (!strcmp(name, "name")) {
      flag = 2;
      if (strcmp(type, "string") || !len || len > 255 || memchr(a, 0, len))return -1;
      memcpy(info->name, a, len);
      if (!cats_exr__deep_name1750(info->name))return -1;
    } else if (!strcmp(name, "version")) {
      flag = 4;
      if (strcmp(type, "int") || len != 4 || cats_raster__get32(a, 1) != 1)return -3;
    } else if (!strcmp(name, "chunkCount")) {
      flag = 8;
      if (strcmp(type, "int") || len != 4)return -1;
      blocks = cats_raster__get32(a, 1);
    } else if (!strcmp(name, "maxSamplesPerPixel")) {
      flag = 16;
      if (strcmp(type, "int") || len != 4)return -1;
    } else if (!strcmp(name, "tiles"))flag = 32;
    if (flags & flag)return -1;
    flags |= flag;
  }
  if ((flags & 15u) != 15u || tile != ((flags & 32u) != 0))return -1;
  cats_exr_pyramid_config_v1748 cfg;
  size_t q = 8;
  int rc = cats_exr__flat_header1749(b, n, &q, tile, 1, &cfg, order);
  if (rc)return rc;
  if (q != pos || cfg.level_mode || cfg.rounding || !cats_exr__deep_pixel1750(&cfg.layout))return -3;
  if (blocks != cats_exr__layout_chunks1714(&cfg.layout) || (size_t)blocks > (n - pos) / 8u)return -1;
  info->layout = cfg.layout;
  info->chunk_count = blocks;
  *table = pos;
  return 0;
}
static inline int cats_exr_decode_deep_v1750(const uint8_t *b, size_t n, size_t max_raw, cats_exr_deep_info_v1750 *out_info, uint32_t **out_counts, size_t *out_count_n, uint8_t **out_samples, size_t *out_sample_n)
{
  if (!out_counts || !out_count_n || !out_samples || !out_sample_n)return -1;
  cats_exr_deep_info_v1750 info;
  size_t table = 0;
  unsigned order = 0;
  int rc = cats_exr__deep_header1750(b, n, &info, &table, &order);
  if (rc)return rc;
  const cats_exr_layout_v1714 *c = &info.layout;
  size_t pixels = (size_t)c->width * c->height, pixel = cats_exr__deep_pixel1750(c), limit = CATS_EXR_DEEP_RAW_MAX_V1750;
  if (max_raw && max_raw < limit)limit = max_raw;
  if (pixels * 4u > limit)return -3;
  unsigned tile = c->tile_width != 0, coord = tile ? 16u : 4u, head = coord + 24u, x, y, w, h, blocks = info.chunk_count;
  size_t data_start = table + (size_t)blocks * 8u, cb = 0, sb = 0, total = 0;
  cats_exr__range1714 *ranges = (cats_exr__range1714*)malloc((size_t)blocks * sizeof(*ranges));
  if (!ranges)return -2;
  uint32_t *counts = NULL,*idx = NULL;
  uint8_t *plain = NULL,*pred = NULL,*samples = NULL;
  for (unsigned k = 0; k < blocks; k++) {
    cats_exr__layout_rect1714(c, k, &x, &y, &w, &h);
    uint64_t off = cats_raster__get64(b + table + 8u * k);
    if (off < data_start || off > n || n - (size_t)off < head) {
      rc = -1;
      goto done;
    }
    const uint8_t *p = b + (size_t)off;
    if (tile ? (cats_raster__get32(p, 1) != x / c->tile_width || cats_raster__get32(p + 4, 1) != y / c->tile_height || cats_raster__get64(p + 8) != 0) : (cats_raster__signed32(cats_raster__get32(p, 1)) != (int64_t)c->y + y)) {
      rc = -1;
      goto done;
    }
    uint64_t zc = cats_raster__get64(p + coord), zs = cats_raster__get64(p + coord + 8), sn = cats_raster__get64(p + coord + 16);
    size_t cn = (size_t)w * h * 4u;
    if (!zc || zc > cn || zs > sn || (sn && !zs) || (!c->compression && (zc != cn || zs != sn)) || zc > n - (size_t)off - head || zs > n - (size_t)off - head - (size_t)zc || sn % pixel) {
      rc = -1;
      goto done;
    }
    if (cn > CATS_EXR_DEEP_CHUNK_MAX_V1750 || sn > CATS_EXR_DEEP_CHUNK_MAX_V1750 || sn > limit - pixels * 4u-total) {
      rc = -3;
      goto done;
    }
    total += (size_t)sn;
    if (cn > cb)cb = cn;
    if (sn > sb)sb = (size_t)sn;
    ranges[k].a = (size_t)off;
    ranges[k].b = (size_t)off + head + (size_t)zc + (size_t)zs;
    if (!tile && k && ((order == 0 && ranges[k].a <= ranges[k - 1].a) || (order == 1 && ranges[k].a >= ranges[k - 1].a))) {
      rc = -1;
      goto done;
    }
  }
  qsort(ranges, blocks, sizeof(*ranges), cats_exr__range_cmp1714);
  for (unsigned k = 1; k < blocks; k++)if (ranges[k].a < ranges[k - 1].b) {
      rc = -1;
      goto done;
    }
  {
    size_t work = cb > sb ? cb : sb;
    counts = (uint32_t*)malloc(pixels * sizeof(*counts));
    idx = (uint32_t*)malloc((pixels + 1) * sizeof(*idx));
    plain = (uint8_t*)malloc(work);
    pred = c->compression ? (uint8_t*)malloc(work) : NULL;
    if (!counts || !idx || !plain || (c->compression && !pred)) {
      rc = -2;
      goto done;
    }
    for (unsigned k = 0; k < blocks; k++) {
      cats_exr__layout_rect1714(c, k, &x, &y, &w, &h);
      const uint8_t *p = b + (size_t)cats_raster__get64(b + table + 8u * k);
      size_t zc = (size_t)cats_raster__get64(p + coord), sn = (size_t)cats_raster__get64(p + coord + 16), sum = 0;
      rc = cats_exr__deep_unpack1750(c->compression, p + head, zc, plain, (size_t)w * h * 4u, pred);
      if (rc)goto done;
      for (unsigned j = 0; j < h; j++) {
        uint32_t prev = 0;
        for (unsigned i = 0; i < w; i++) {
          uint32_t v = cats_raster__get32(plain + 4u * ((size_t)j * w + i), 1);
          if (v < prev || v > INT32_MAX) {
            rc = -1;
            goto done;
          }
          counts[(size_t)(y + j)*c->width + x + i] = v - prev;
          prev = v;
        }
        if (prev > sn / pixel - sum) {
          rc = -1;
          goto done;
        }
        sum += prev;
      }
      if (sum != sn / pixel) {
        rc = -1;
        goto done;
      }
    }
    rc = cats_exr__deep_index1750(counts, pixels, pixel, limit, idx, &info.sample_bytes, &info.max_samples_per_pixel);
    if (rc)goto done;
    if (info.sample_bytes != total) {
      rc = -1;
      goto done;
    }
    samples = (uint8_t*)malloc(total ? total : 1u);
    if (!samples) {
      rc = -2;
      goto done;
    }
    for (unsigned k = 0; k < blocks; k++) {
      cats_exr__layout_rect1714(c, k, &x, &y, &w, &h);
      const uint8_t *p = b + (size_t)cats_raster__get64(b + table + 8u * k);
      size_t zc = (size_t)cats_raster__get64(p + coord), zs = (size_t)cats_raster__get64(p + coord + 8), sn = (size_t)cats_raster__get64(p + coord + 16);
      rc = cats_exr__deep_unpack1750(c->compression, p + head + zc, zs, plain, sn, pred);
      if (rc)goto done;
      if (sn)cats_exr__deep_copy1750(c, idx, pixel, x, y, w, h, samples, plain, 1);
    }
    if (out_info) * out_info = info;
    *out_counts = counts;
    *out_count_n = pixels;
    *out_samples = samples;
    *out_sample_n = total;
    counts = NULL;
    samples = NULL;
    rc = 0;
  }
done: free(ranges);
  free(counts);
  free(idx);
  free(plain);
  free(pred);
  free(samples);
  return rc;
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
#ifndef CATS_HDR_API_V1
#define CATS_HDR_API_V1

/* Float (HDR) pictures are mapped to 8-bit sRGB: clamp to [0,1], apply the sRGB transfer function. */
static inline uint8_t cats_hdr__to8(float v)
{
  if (!(v > 0.0f)) {
    return 0;
  }
  if (v >= 1.0f) {
    return 255;
  }
  v = v <= 0.0031308f ? 12.92f * v : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
  return (uint8_t)(v * 255.0f + 0.5f);
}

static inline float cats_hdr__from8(uint8_t b)
{
  float v = (float)b / 255.0f;
  return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}

static inline float cats_exr__sample(const uint8_t *p, unsigned type)
{
  if (type == 1) {
    return (float)cats_exr__half_double1715((uint16_t)(p[0] | (p[1] << 8)));
  }
  uint32_t u = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
  if (type == 2) {
    float f;
    memcpy(&f, &u, 4);
    return f;
  }
  return (float)u / 4294967295.0f;
}

static inline int cats_hdr_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  if (out) {
    memset(out, 0, sizeof *out);
  }
  if (!src || !out || n < 10 || memcmp(src, "#?", 2)) {
    return CATS_ERR_FORMAT;
  }
  float *rgb = NULL;
  unsigned w = 0, h = 0;
  if (cats_hdr_decode(src, n, (size_t)1 << 28, &rgb, &w, &h) || !rgb) {
    return CATS_ERR_DECODE;
  }
  uint8_t *px = (uint8_t *)malloc((size_t)w * h * 4);
  if (!px) {
    free(rgb);
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < (size_t)w * h; i++) {
    for (int k = 0; k < 3; k++) {
      px[i * 4 + k] = cats_hdr__to8(rgb[i * 3 + k]);
    }
    px[i * 4 + 3] = 255;
  }
  free(rgb);
  out->width = w;
  out->height = h;
  out->rgba = px;
  return CATS_OK;
}

static inline int cats_hdr_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)opt;
  if (!in || !in->rgba || !in->width || !in->height || !out || !out_n) {
    return CATS_ERR_ARG;
  }
  size_t count = (size_t)in->width * in->height;
  float *rgb = (float *)malloc(count * 3 * sizeof(float));
  if (!rgb) {
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < count; i++) {
    for (int k = 0; k < 3; k++) {
      rgb[i * 3 + k] = cats_hdr__from8(in->rgba[i * 4 + k]);
    }
  }
  int rc = cats_hdr_encode(rgb, count * 3, in->width, in->height, (size_t)in->width * 3, out, out_n);
  free(rgb);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

/* OpenEXR: R, G, B (and A) or a single Y channel of any pixel type; scanline or tiled, one level. */
static inline int cats_exr_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  if (out) {
    memset(out, 0, sizeof *out);
  }
  if (!src || !out || n < 8 || src[0] != 0x76 || src[1] != 0x2f || src[2] != 0x31 || src[3] != 0x01) {
    return CATS_ERR_FORMAT;
  }
  cats_exr_layout_v1714 lay;
  uint8_t *raw = NULL;
  size_t rn = 0;
  if (cats_exr_decode_layout_v1714(src, n, (size_t)1 << 28, &lay, &raw, &rn) || !raw) {
    return CATS_ERR_DECODE;
  }
  int off[5] = {-1, -1, -1, -1, -1}; /* R G B A Y */
  unsigned ty[5] = {0};
  size_t pos = 0;
  for (unsigned i = 0; i < lay.channels; i++) {
    const char *nm = lay.channel[i].name;
    const char *base = strrchr(nm, '.');
    base = base ? base + 1 : nm; /* layer.R */
    int k = !strcmp(base, "R") ? 0 : !strcmp(base, "G") ? 1 : !strcmp(base, "B") ? 2 : !strcmp(base, "A") ? 3 : !strcmp(base, "Y") ? 4 : -1;
    if (k >= 0 && off[k] < 0) {
      off[k] = (int)pos;
      ty[k] = lay.channel[i].type;
    }
    pos += lay.channel[i].type == 1 ? 2u : 4u;
  }
  size_t stride = pos;
  if (!((off[0] >= 0 && off[1] >= 0 && off[2] >= 0) || off[4] >= 0)) {
    free(raw);
    return CATS_ERR_UNSUPPORTED;
  }
  uint8_t *px = (uint8_t *)malloc((size_t)lay.width * lay.height * 4);
  if (!px) {
    free(raw);
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < (size_t)lay.width * lay.height; i++) {
    const uint8_t *p = raw + i * stride;
    float c[3];
    if (off[0] >= 0 && off[1] >= 0 && off[2] >= 0) {
      for (int k = 0; k < 3; k++) {
        c[k] = cats_exr__sample(p + off[k], ty[k]);
      }
    } else {
      c[0] = c[1] = c[2] = cats_exr__sample(p + off[4], ty[4]);
    }
    for (int k = 0; k < 3; k++) {
      px[i * 4 + k] = cats_hdr__to8(c[k]);
    }
    float a = off[3] >= 0 ? cats_exr__sample(p + off[3], ty[3]) : 1.0f;
    px[i * 4 + 3] = a <= 0.0f ? 0 : a >= 1.0f ? 255 : (uint8_t)(a * 255.0f + 0.5f);
  }
  free(raw);
  out->width = lay.width;
  out->height = lay.height;
  out->rgba = px;
  return CATS_OK;
}

static inline int cats_exr_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)opt;
  if (!in || !in->rgba || !in->width || !in->height || !out || !out_n) {
    return CATS_ERR_ARG;
  }
  size_t count = (size_t)in->width * in->height;
  float *f = (float *)malloc(count * 4 * sizeof(float));
  if (!f) {
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < count; i++) {
    for (int k = 0; k < 3; k++) {
      f[i * 4 + k] = cats_hdr__from8(in->rgba[i * 4 + k]);
    }
    f[i * 4 + 3] = (float)in->rgba[i * 4 + 3] / 255.0f;
  }
  cats_exr_config_v1710 c = {in->width, in->height, 4, 2, 3};
  int rc = cats_exr_encode_v1710((const uint8_t *)f, count * 16, &c, out, out_n);
  free(f);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_HDR_API_V1 */

/* ==== cats common API (end) ==== */
