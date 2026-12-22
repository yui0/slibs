/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for y4m; source includes preserved.
 *
 * Basic usage:
 *	#include "cats_y4m.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_y4m_decode()
 *	//   cats_y4m_encode_header()
 *	//   cats_y4m_encode()
 *	//   cats_y4m_decode_rgba()
 *	//   cats_y4m_decode_planar_u16()
 */
#ifndef CATS_Y4M_SINGLE_DISTRIBUTION_V961
#define CATS_Y4M_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_Y4M_H_P1
#define CATS_NATIVE_Y4M_H_P1
#define CATS_NATIVE_Y4M_OK 0
#define CATS_NATIVE_Y4M_BAD -1
#endif /* CATS_NATIVE_Y4M_H_P1 */

#ifndef CATS_NATIVE_Y4M_H_P2
#define CATS_NATIVE_Y4M_H_P2
#define CATS_NATIVE_Y4M_TRUNCATED -2
#endif /* CATS_NATIVE_Y4M_H_P2 */

#ifndef CATS_NATIVE_Y4M_H_P3
#define CATS_NATIVE_Y4M_H_P3
#define CATS_NATIVE_Y4M_SPACE -3
#define CATS_NATIVE_Y4M_UNSUPPORTED -4
#endif /* CATS_NATIVE_Y4M_H_P3 */

#ifndef CATS_NATIVE_Y4M_H_P4
#define CATS_NATIVE_Y4M_H_P4
#define CATS_NATIVE_Y4M_420 0
#define CATS_NATIVE_Y4M_422 1
#define CATS_NATIVE_Y4M_444 2
#define CATS_NATIVE_Y4M_MONO 3
#endif /* CATS_NATIVE_Y4M_H_P4 */

#ifndef CATS_NATIVE_Y4M_H_P5
#define CATS_NATIVE_Y4M_H_P5

typedef struct {
  unsigned width, height, fps_num, fps_den, sar_num, sar_den;
  unsigned chroma, bits, bytes_per_sample, subsample_x, subsample_y;
  unsigned full_range; /* 1 if XCOLORRANGE=FULL (often gray Y4M); default 0 */
  size_t plane_size[3], frame_bytes, header_bytes;
} cats_native_y4m_info;
#endif /* CATS_NATIVE_Y4M_H_P5 */

#ifndef CATS_NATIVE_Y4M_H_P6
#define CATS_NATIVE_Y4M_H_P6

static inline int cats_native_y4m_num(const unsigned char *p, size_t n, unsigned *out)
{
  size_t i;
  unsigned v = 0;
  if (!n)return CATS_NATIVE_Y4M_BAD;
  for (i = 0; i < n; i++) {
    unsigned c = p[i];
    if (c < '0' || c > '9')return CATS_NATIVE_Y4M_BAD;
    if (v > (UINT32_MAX - (c - '0')) / 10u)return CATS_NATIVE_Y4M_BAD;
    v = v * 10u+c - '0';
  }
  *out = v;
  return CATS_NATIVE_Y4M_OK;
}

static inline int cats_native_y4m_ratio(const unsigned char *p, size_t n, unsigned *a, unsigned *b)
{
  size_t i;
  for (i = 0; i < n && p[i] != ':'; i++) {} if (i == n)return CATS_NATIVE_Y4M_BAD;
  if (cats_native_y4m_num(p, i, a) || cats_native_y4m_num(p + i + 1, n - i - 1, b) || !*b)return CATS_NATIVE_Y4M_BAD;
  return CATS_NATIVE_Y4M_OK;
}

static inline int cats_native_y4m_chroma(const unsigned char *p, size_t n, unsigned *ch, unsigned *bits)
{
  /* Chroma-location suffixes 420jpeg, 420mpeg2 and 420paldv have the same plane sizes. */
  *bits = 8;
  if (n >= 3 && !memcmp(p, "420", 3)) {
    *ch = CATS_NATIVE_Y4M_420;
    p += 3;
    n -= 3;
  } else if (n >= 3 && !memcmp(p, "422", 3)) {
    *ch = CATS_NATIVE_Y4M_422;
    p += 3;
    n -= 3;
  } else if (n >= 3 && !memcmp(p, "444", 3)) {
    *ch = CATS_NATIVE_Y4M_444;
    p += 3;
    n -= 3;
  } else if (n >= 4 && !memcmp(p, "mono", 4)) {
    *ch = CATS_NATIVE_Y4M_MONO;
    p += 4;
    n -= 4;
  } else return CATS_NATIVE_Y4M_UNSUPPORTED;
  if (n == 0)return CATS_NATIVE_Y4M_OK;
  if (n == 4 && !memcmp(p, "jpeg", 4) && *ch == CATS_NATIVE_Y4M_420)return CATS_NATIVE_Y4M_OK;
  if (n == 5 && !memcmp(p, "mpeg2", 5) && *ch == CATS_NATIVE_Y4M_420)return CATS_NATIVE_Y4M_OK;
  if (n == 5 && !memcmp(p, "paldv", 5) && *ch == CATS_NATIVE_Y4M_420)return CATS_NATIVE_Y4M_OK;
  if (n == 3 && !memcmp(p, "p10", 3) && *ch != CATS_NATIVE_Y4M_MONO) {
    *bits = 10;
    return CATS_NATIVE_Y4M_OK;
  }
  if (n == 3 && !memcmp(p, "p12", 3) && *ch != CATS_NATIVE_Y4M_MONO) {
    *bits = 12;
    return CATS_NATIVE_Y4M_OK;
  }
  if (n == 3 && !memcmp(p, "p14", 3) && *ch != CATS_NATIVE_Y4M_MONO) {
    *bits = 14;
    return CATS_NATIVE_Y4M_OK;
  }
  if (n == 3 && !memcmp(p, "p16", 3) && *ch != CATS_NATIVE_Y4M_MONO) {
    *bits = 16;
    return CATS_NATIVE_Y4M_OK;
  }
  if (n == 2 && !memcmp(p, "10", 2) && *ch == CATS_NATIVE_Y4M_MONO) {
    *bits = 10;
    return CATS_NATIVE_Y4M_OK;
  }
  if (n == 2 && !memcmp(p, "12", 2) && *ch == CATS_NATIVE_Y4M_MONO) {
    *bits = 12;
    return CATS_NATIVE_Y4M_OK;
  }
  if (n == 2 && !memcmp(p, "14", 2) && *ch == CATS_NATIVE_Y4M_MONO) {
    *bits = 14;
    return CATS_NATIVE_Y4M_OK;
  }
  if (n == 2 && !memcmp(p, "16", 2) && *ch == CATS_NATIVE_Y4M_MONO) {
    *bits = 16;
    return CATS_NATIVE_Y4M_OK;
  }
  return CATS_NATIVE_Y4M_UNSUPPORTED;
}
#endif /* CATS_NATIVE_Y4M_H_P6 */

#ifndef CATS_NATIVE_Y4M_H_P7
#define CATS_NATIVE_Y4M_H_P7

static inline int cats_native_y4m_layout(cats_native_y4m_info *q)
{
  size_t cw, ch, a, b, c;
  unsigned xs, ys;
  if (!q || !q->width || !q->height || q->width > 32768 || q->height > 32768)return CATS_NATIVE_Y4M_BAD;
  if (q->bits != 8 && q->bits != 10 && q->bits != 12 && q->bits != 14 && q->bits != 16)return CATS_NATIVE_Y4M_UNSUPPORTED;
  if (q->chroma > 3)return CATS_NATIVE_Y4M_UNSUPPORTED;
  xs = q->chroma == CATS_NATIVE_Y4M_444 || q->chroma == CATS_NATIVE_Y4M_MONO ? 1 : 2;
  ys = q->chroma == CATS_NATIVE_Y4M_420 ? 2 : 1;
  q->subsample_x = xs;
  q->subsample_y = ys;
  q->bytes_per_sample = q->bits > 8 ? 2 : 1;
  /* In Y4M, chroma planes are rounded up for odd dimensions. */
  cw = (q->width + xs - 1) / xs;
  ch = (q->height + ys - 1) / ys;
  a = (size_t)q->width * q->height * q->bytes_per_sample;
  b = q->chroma == CATS_NATIVE_Y4M_MONO ? 0 : cw * ch * q->bytes_per_sample;
  c = b;
  if (a > SIZE_MAX - b || a + b > SIZE_MAX - c || a + b + c > 268435456u)return CATS_NATIVE_Y4M_SPACE;
  q->plane_size[0] = a;
  q->plane_size[1] = b;
  q->plane_size[2] = c;
  q->frame_bytes = a + b + c;
  return CATS_NATIVE_Y4M_OK;
}
#endif /* CATS_NATIVE_Y4M_H_P7 */

#ifndef CATS_NATIVE_Y4M_H_P8
#define CATS_NATIVE_Y4M_H_P8

static inline int cats_native_y4m_parse(const uint8_t *p, size_t n, cats_native_y4m_info *out)
{
  size_t end = 0, start, i;
  cats_native_y4m_info q;
  int rc;
  if (!p || !out)return CATS_NATIVE_Y4M_BAD;
  if (n < 10)return CATS_NATIVE_Y4M_TRUNCATED;
  if (memcmp(p, "YUV4MPEG2", 9) != 0 || (p[9] != '\n' && p[9] != ' '))return CATS_NATIVE_Y4M_BAD;
  while (end < n && end < 4096 && p[end] != '\n')end++;
  if (end == n || end == 4096)return CATS_NATIVE_Y4M_TRUNCATED;
  memset(&q, 0, sizeof(q));
  q.fps_num = 25;
  q.fps_den = 1;
  q.sar_num = 1;
  q.sar_den = 1;
  q.bits = 8;
  q.chroma = CATS_NATIVE_Y4M_420;
  start = 9;
  while (start < end) {
    while (start < end && p[start] == ' ')start++;
    if (start == end)break;
    i = start;
    while (i < end && p[i] != ' ')i++;
    if (i - start < 2)return CATS_NATIVE_Y4M_BAD;
    switch (p[start]) {
    case 'W':
      rc = cats_native_y4m_num(p + start + 1, i - start - 1, &q.width);
      if (rc)return rc;
      break;
    case 'H':
      rc = cats_native_y4m_num(p + start + 1, i - start - 1, &q.height);
      if (rc)return rc;
      break;
    case 'F':
      rc = cats_native_y4m_ratio(p + start + 1, i - start - 1, &q.fps_num, &q.fps_den);
      if (rc)return rc;
      break;
    case 'A':
      rc = cats_native_y4m_ratio(p + start + 1, i - start - 1, &q.sar_num, &q.sar_den);
      if (rc)return rc;
      break;
    case 'C':
      rc = cats_native_y4m_chroma(p + start + 1, i - start - 1, &q.chroma, &q.bits);
      if (rc)return rc;
      break;
    case 'I':
      if (i - start != 2 || p[start + 1] != 'p')return CATS_NATIVE_Y4M_UNSUPPORTED;
      break;
    case 'X':
      if (i - start == 16 && !memcmp(p + start, "XCOLORRANGE=FULL", 16))q.full_range = 1;
      else if (i - start == 19 && !memcmp(p + start, "XCOLORRANGE=LIMITED", 19))q.full_range = 0;
      break;
    default:
      return CATS_NATIVE_Y4M_BAD;
    }
    start = i;
  }
  rc = cats_native_y4m_layout(&q);
  if (rc)return rc;
  q.header_bytes = end + 1;
  *out = q;
  return CATS_NATIVE_Y4M_OK;
}

/* Scan a FRAME record. *offset is positioned after global header / prior frame. */
static inline int cats_native_y4m_next(const uint8_t *p, size_t n, const cats_native_y4m_info *q,
                                       size_t *offset, const uint8_t **frame)
{
  size_t i, end;
  if (!p || !q || !offset || !frame)return CATS_NATIVE_Y4M_BAD;
  i = *offset;
  if (i > n)return CATS_NATIVE_Y4M_TRUNCATED;
  if (n - i < 6)return CATS_NATIVE_Y4M_TRUNCATED;
  if (memcmp(p + i, "FRAME", 5) != 0)return CATS_NATIVE_Y4M_BAD;
  end = i + 5;
  if (p[end] != ' ' && p[end] != '\n')return CATS_NATIVE_Y4M_BAD;
  while (end < n && end - i < 1024 && p[end] != '\n')end++;
  if (end == n || end - i >= 1024)return CATS_NATIVE_Y4M_TRUNCATED;
  end++;
  if (q->frame_bytes > n - end)return CATS_NATIVE_Y4M_TRUNCATED;
  *frame = p + end;
  *offset = end + q->frame_bytes;
  return CATS_NATIVE_Y4M_OK;
}

/* Writers return exact encoded length through *written, caller supplies buffer. */
static inline int cats_native_y4m_format_header(char *out, size_t cap, const cats_native_y4m_info *q, const char *chroma)
{
  int n = snprintf(out, cap, "YUV4MPEG2 W%u H%u F%u:%u Ip A%u:%u C%s%s\n", q->width, q->height, q->fps_num, q->fps_den, q->sar_num, q->sar_den, chroma, q->full_range ? " XCOLORRANGE=FULL" : "");
  return n < 0 || (size_t)n >= cap ? -1 : n;
}

static inline int cats_native_y4m_write_header(const cats_native_y4m_info *q, uint8_t *out, size_t cap, size_t *written)
{
  char buf[160];
  const char *cs;
  int count;
  if (!q || !out || !written)return CATS_NATIVE_Y4M_BAD;
  if (q->chroma == CATS_NATIVE_Y4M_MONO)cs = "mono";
  else if (q->chroma == CATS_NATIVE_Y4M_420)cs = "420";
  else if (q->chroma == CATS_NATIVE_Y4M_422)cs = "422";
  else if (q->chroma == CATS_NATIVE_Y4M_444)cs = "444";
  else return CATS_NATIVE_Y4M_UNSUPPORTED;
  if (q->bits != 8 && q->bits != 10 && q->bits != 12 && q->bits != 14 && q->bits != 16)return CATS_NATIVE_Y4M_UNSUPPORTED;
  /* snprintf is C99; formatting is limited to known single-letter Y4M properties. */
  {
    char chroma[24];
    size_t j = 0;
    const char *z = cs;
    while (*z)chroma[j++] = *z++;
    if (q->bits != 8) {
      if (q->chroma != CATS_NATIVE_Y4M_MONO)chroma[j++] = 'p';
      chroma[j++] = (char)('0' + q->bits / 10);
      chroma[j++] = (char)('0' + q->bits % 10);
    }
    chroma[j] = 0;
    /* The actual formatting function is included below with stdio.h. */
    count = cats_native_y4m_format_header(buf, sizeof(buf), q, chroma);
  }
  if (count < 0)return CATS_NATIVE_Y4M_BAD;
  if ((size_t)count > cap)return CATS_NATIVE_Y4M_SPACE;
  memcpy(out, buf, (size_t)count);
  *written = (size_t)count;
  return CATS_NATIVE_Y4M_OK;
}

static inline int cats_native_y4m_write_frame(const cats_native_y4m_info *q, const uint8_t *src, size_t size,
    uint8_t *out, size_t cap, size_t *written)
{
  if (!q || !src || !out || !written)return CATS_NATIVE_Y4M_BAD;
  if (size < q->frame_bytes)return CATS_NATIVE_Y4M_TRUNCATED;
  if (cap < 6 || q->frame_bytes > cap - 6)return CATS_NATIVE_Y4M_SPACE;
  memcpy(out, "FRAME\n", 6);
  memcpy(out + 6, src, q->frame_bytes);
  *written = 6 + q->frame_bytes;
  return CATS_NATIVE_Y4M_OK;
}
#endif /* CATS_NATIVE_Y4M_H_P8 */

#ifndef CATS_NATIVE_Y4M_H_P9
#define CATS_NATIVE_Y4M_H_P9

static inline unsigned cats_native_y4m_sample(const uint8_t *p, size_t i, unsigned bytes)
{
  return bytes == 1 ? p[i] : (unsigned)p[i * 2] | ((unsigned)p[i * 2 + 1] << 8);
}
#endif /* CATS_NATIVE_Y4M_H_P9 */

#ifndef CATS_NATIVE_Y4M_H_P10
#define CATS_NATIVE_Y4M_H_P10

static inline uint8_t cats_native_y4m_clip(int a)
{
  return (uint8_t)(a < 0 ? 0 : a > 255 ? 255 : a);
}

/* Limited-range BT.601 studio-range YCbCr to RGBA8, subsampling by nearest pixel.
 * Scaling uses the same integer coefficients as common video DSP implementations.
 */
static inline int cats_native_y4m_to_rgba(const cats_native_y4m_info *q, const uint8_t *p, size_t size,
    uint8_t *out, size_t capacity)
{
  size_t y, x, uv_width;
  unsigned shift, bytes;
  const uint8_t *u,*v;
  if (!q || !p || !out)return CATS_NATIVE_Y4M_BAD;
  if (size < q->frame_bytes)return CATS_NATIVE_Y4M_TRUNCATED;
  if (!q->height || !q->subsample_y || !q->subsample_x)return CATS_NATIVE_Y4M_BAD;
  if (q->width > SIZE_MAX / 4u / q->height || capacity < (size_t)q->width * q->height * 4)return CATS_NATIVE_Y4M_SPACE;
  bytes = q->bytes_per_sample;
  shift = q->bits - 8;
  uv_width = (q->width + q->subsample_x - 1) / q->subsample_x;
  u = p + q->plane_size[0];
  v = u + q->plane_size[1];
  for (y = 0; y < q->height; y++)for (x = 0; x < q->width; x++) {
      size_t at = y * q->width + x, uv = (y / q->subsample_y) * uv_width + x / q->subsample_x;
      int Y = (int)(cats_native_y4m_sample(p, at, bytes) >> shift);
      int U = q->chroma == CATS_NATIVE_Y4M_MONO ? 128 : (int)(cats_native_y4m_sample(u, uv, bytes) >> shift);
      int V = q->chroma == CATS_NATIVE_Y4M_MONO ? 128 : (int)(cats_native_y4m_sample(v, uv, bytes) >> shift);
      int c = Y - 16, d = U - 128, e = V - 128;
      if (q->full_range) {
        out[at * 4 + 0] = cats_native_y4m_clip(Y + ((359 * e + 128) >> 8));
        out[at * 4 + 1] = cats_native_y4m_clip(Y - ((88 * d + 183 * e + 128) >> 8));
        out[at * 4 + 2] = cats_native_y4m_clip(Y + ((454 * d + 128) >> 8));
      } else {
        if (c < 0)c = 0;
        out[at * 4 + 0] = cats_native_y4m_clip((298 * c + 409 * e + 128) >> 8);
        out[at * 4 + 1] = cats_native_y4m_clip((298 * c - 100 * d - 208 * e + 128) >> 8);
        out[at * 4 + 2] = cats_native_y4m_clip((298 * c + 516 * d + 128) >> 8);
      }
      out[at * 4 + 3] = 255;
    }
  return CATS_NATIVE_Y4M_OK;
}
#endif /* CATS_NATIVE_Y4M_H_P10 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_y4m.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_Y4M_H_P1
#define CATS_Y4M_H_P1
typedef cats_native_y4m_info cats_y4m_info;
#endif /* CATS_Y4M_H_P1 */

#ifndef CATS_Y4M_H_P2
#define CATS_Y4M_H_P2

enum { CATS_Y4M_420 = CATS_NATIVE_Y4M_420, CATS_Y4M_422 = CATS_NATIVE_Y4M_422,
       CATS_Y4M_444 = CATS_NATIVE_Y4M_444, CATS_Y4M_MONO = CATS_NATIVE_Y4M_MONO
     };
#endif /* CATS_Y4M_H_P2 */

#ifndef CATS_Y4M_H_P3
#define CATS_Y4M_H_P3

static inline int cats_y4m_layout(cats_y4m_info *q)
{
  return cats_native_y4m_layout(q);
}
#endif /* CATS_Y4M_H_P3 */

#ifndef CATS_Y4M_H_P4
#define CATS_Y4M_H_P4

static inline int cats_y4m_probe(const uint8_t *data, size_t len, cats_y4m_info *q)
{
  return cats_native_y4m_parse(data, len, q);
}

/* Decode next raw YUV frame at *position, advance only upon success. */
static inline int cats_y4m_decode(const uint8_t *data, size_t len, const cats_y4m_info *q,
                                  size_t *position, const uint8_t **planes)
{
  return cats_native_y4m_next(data, len, q, position, planes);
}

static inline int cats_y4m_encode_header(const cats_y4m_info *q,
    uint8_t *dst, size_t cap, size_t *written)
{
  return cats_native_y4m_write_header(q, dst, cap, written);
}

static inline int cats_y4m_encode(const cats_y4m_info *q, const uint8_t *planes,
                                  size_t size, uint8_t *dst, size_t cap, size_t *written)
{
  return cats_native_y4m_write_frame(q, planes, size, dst, cap, written);
}

static inline int cats_y4m_decode_rgba(const cats_y4m_info *q, const uint8_t *planes,
                                       size_t size, uint8_t *rgba, size_t rgba_bytes)
{
  return cats_native_y4m_to_rgba(q, planes, size, rgba, rgba_bytes);
}
#endif /* CATS_Y4M_H_P4 */

#ifndef CATS_Y4M_H_P5
#define CATS_Y4M_H_P5

/* v854: decode a complete raw high-depth Y4M frame into native planar u16
 * sample buffers. 8-bit source samples stay 0..255; high-depth samples are
 * little-endian in Y4M regardless of host endianness. All output strides,
 * capacities and samples are preflighted before any destination is modified.
 * Rejects values with nonzero unused high bits for 10/12/14-bit input.
 * This is a real, standards-compatible raw video input stage for native
 * Theora (8-bit preprocessing), AV1 (8/10/12-bit) and JXL (8..16-bit)
 * encoder research; it does not emit a compressed video codestream. */
static inline int cats_y4m_decode_planar_u16(const cats_y4m_info *info,
    const uint8_t *src, size_t src_bytes, uint16_t *const out[3],
    const size_t strides[3], const size_t capacities[3])
{
  cats_y4m_info q;
  unsigned p;
  size_t pos = 0u;
  if (!info || !src || !out || !strides || !capacities)return CATS_NATIVE_Y4M_BAD;
  q = *info;
  if (cats_native_y4m_layout(&q) || q.frame_bytes != info->frame_bytes ||
      src_bytes < q.frame_bytes)return CATS_NATIVE_Y4M_BAD;
  for (p = 0u; p < 3u; p++) {
    size_t w, h, i;
    unsigned mask;
    const uint8_t *plane;
    if (!q.plane_size[p])continue;
    w = p ? (q.width + q.subsample_x - 1u) / q.subsample_x : q.width;
    h = p ? (q.height + q.subsample_y - 1u) / q.subsample_y : q.height;
    if (!out[p] || strides[p] < w ||
        (h - 1u) > (SIZE_MAX - w) / strides[p] ||
        capacities[p] < (h - 1u) * strides[p] + w)return CATS_NATIVE_Y4M_SPACE;
    plane = src + pos;
    mask = q.bits == 16u ? 65535u : (1u << q.bits) -1u;
    for (i = 0u; i < w * h; i++)if (cats_native_y4m_sample(plane, i, q.bytes_per_sample) > mask)
        return CATS_NATIVE_Y4M_BAD;
    pos += q.plane_size[p];
  }
  pos = 0u;
  for (p = 0u; p < 3u; p++) {
    size_t w, h, x, y;
    const uint8_t *plane;
    if (!q.plane_size[p])continue;
    w = p ? (q.width + q.subsample_x - 1u) / q.subsample_x : q.width;
    h = p ? (q.height + q.subsample_y - 1u) / q.subsample_y : q.height;
    plane = src + pos;
    for (y = 0u; y < h; y++)for (x = 0u; x < w; x++)
        out[p][y * strides[p] + x] = (uint16_t)cats_native_y4m_sample(
                                       plane, y * w + x, q.bytes_per_sample);
    pos += q.plane_size[p];
  }
  return CATS_NATIVE_Y4M_OK;
}
#endif /* CATS_Y4M_H_P5 */

#ifdef __cplusplus
}
#endif

#endif /* CATS_Y4M_SINGLE_DISTRIBUTION_V961 */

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

/* ---- common video API (identical in every video header; defined once) ---- */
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
#ifndef CATS_Y4M_API_V1
#define CATS_Y4M_API_V1

/* Y4M 4:2:0 8-bit. Decode converts YUV (BT.601) to RGBA; encode converts back, so RGB is not bit exact. */
static inline int cats_y4m_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  cats_y4m_info q;
  size_t pos, count = 0, i, fb;
  const uint8_t *planes;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 10 || memcmp(src, "YUV4MPEG2", 9)) {
    return CATS_ERR_FORMAT;
  }
  memset(&q, 0, sizeof q);
  if (cats_y4m_probe(src, n, &q) || cats_y4m_layout(&q)) {
    return CATS_ERR_DECODE;
  }
  pos = q.header_bytes;
  while (cats_y4m_decode(src, n, &q, &pos, &planes) == 0) {
    count++;
  }
  if (!count) {
    return CATS_ERR_DECODE;
  }
  fb = (size_t)q.width * q.height * 4;
  out->rgba = (uint8_t *)malloc(count * fb + 4);
  if (!out->rgba) {
    return CATS_ERR_NOMEM;
  }
  pos = q.header_bytes;
  for (i = 0; i < count; i++) {
    if (cats_y4m_decode(src, n, &q, &pos, &planes) || cats_y4m_decode_rgba(&q, planes, q.frame_bytes, out->rgba + i * fb, fb)) {
      cats_video_free(out);
      return CATS_ERR_DECODE;
    }
  }
  out->width = q.width;
  out->height = q.height;
  out->fps_num = q.fps_num ? q.fps_num : 30;
  out->fps_den = q.fps_den ? q.fps_den : 1;
  out->frames = count;
  return CATS_OK;
}
static inline int cats_y4m_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_y4m_info q;
  size_t hn = 0, pos, i, fb;
  uint8_t *buf, *yuv;
  (void)opt;
  if (!in || !in->rgba || !out || !out_n || !in->width || !in->height || !in->frames) {
    return CATS_ERR_ARG;
  }
  memset(&q, 0, sizeof q);
  q.width = in->width;
  q.height = in->height;
  q.fps_num = in->fps_num ? in->fps_num : 30;
  q.fps_den = in->fps_den ? in->fps_den : 1;
  q.sar_num = 1;
  q.sar_den = 1;
  q.chroma = CATS_Y4M_420;
  q.bits = 8;
  if (cats_y4m_layout(&q)) {
    return CATS_ERR_ENCODE;
  }
  fb = (size_t)in->width * in->height * 4;
  buf = (uint8_t *)malloc(256 + in->frames * (q.frame_bytes + 16));
  yuv = (uint8_t *)malloc(q.frame_bytes + 16);
  if (!buf || !yuv) {
    free(buf);
    free(yuv);
    return CATS_ERR_NOMEM;
  }
  if (cats_y4m_encode_header(&q, buf, 256, &hn)) {
    free(buf);
    free(yuv);
    return CATS_ERR_ENCODE;
  }
  pos = hn;
  for (i = 0; i < in->frames; i++) {
    size_t w = 0;
    cats__rgba_to_i420(in->rgba + i * fb, in->width, in->height, yuv);
    if (cats_y4m_encode(&q, yuv, q.frame_bytes, buf + pos, q.frame_bytes + 16, &w)) {
      free(buf);
      free(yuv);
      return CATS_ERR_ENCODE;
    }
    pos += w;
  }
  free(yuv);
  *out = buf;
  *out_n = pos;
  return CATS_OK;
}
#endif /* CATS_Y4M_API_V1 */

/* ==== cats common API (end) ==== */
