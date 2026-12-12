/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Native H.264/AVC Annex B, 8-bit 4:2:0 Baseline I_PCM / zero-residual I16x16 DC/H/V/plane IDR encode/decode; I/P video encoder.
 * Independent implementation of ITU-T H.264 SPS/PPS, slice header, I_PCM
 * macroblock and RBSP escaping syntax. No external SDK.
 * v1374 adds quarter-sample luma / eighth-sample chroma motion compensation
 * limited nonzero luma DC CAVLC and native I/P video decoding.
 * v1375 adds all luma 4x4 CAVLC coefficient positions and counts.
 * v1376 adds 4:2:0 chroma DC and AC CAVLC residuals.
 * v1377 adds per-P-slice QP selection and chroma QP mapping.
 * v1378 adds I4x4 DC intra residuals and reconstructed IDR references.
 * v1379 adds directional I4x4 and chroma prediction modes.
 * v1380 adds I16x16 DC Hadamard and AC residuals with mixed intra selection.
 * v1381 adds P-slice intra candidates and mixed inter/intra decoding.
 * v1382 adds P-slice variable motion partitions and residuals.
 * v1383 adds the normative 8-bit 4:2:0 progressive in-loop deblocking process.
 * v1473 adds a native Main-profile I/P/B encoder and matching display-order decoder.
 * v1474 adds native fast-start MP4 encoding with composition timestamps.
 * v1475 adds native fragmented MP4 with bounded closed-GOP push encoding.
 * v1488 combines weighted P and weighted B prediction in one PPS.
 * v1487 adds explicit and implicit weighted B prediction.
 * v1486 adds explicit weighted P prediction after subpixel interpolation.
 * v1484 adds mixed B_Direct_8x8/explicit sub-MB CABAC coding.
 * v1479 adds CABAC I4x4 and an Annex B entropy portfolio.
 * v1477 adds spatial and temporal direct prediction with 8x8 inference.
 * v1476 adds zero-MV spatial B_Direct_16x16 and B_Skip with CAVLC.
 * v1723 adds independent chroma QP offsets and CICP VUI/nclx signalling.
 * v1722 adds native transform-bypass lossless multi-reference I/P encoding.
 * v1721 adds adaptive signed weighted P prediction and per-AU RD selection.
 * v1720 adds explicit weighted P prediction to the full-depth multiple-ref I/P encoder.
 * This remains a constrained AVC subset, not a general AVC codec.
 *
 * Basic usage:
 *	#include "cats_h264.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_h264_encode()
 *	//   cats_h264_encode_dc()
 *	//   cats_h264_encode_intra()
 *	//   cats_h264_encode_plane()
 *	//   cats_h264_decode()
 */
#ifndef CATS_H264_H
#define CATS_H264_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* v1723: immutable per-stream options. All-zero preserves legacy syntax.
 * CICP values are H.273 identifiers, not a pixel conversion. */
typedef struct {
  int cb_qp_offset, cr_qp_offset;
  unsigned color_present, primaries, transfer, matrix, full_range;
} cats_h264_color_options_v1723;
typedef struct cats_h264__mv1373 {
  int x, y, ref;
} cats_h264__mv1373;
#ifdef __cplusplus
extern "C" {
#endif
static inline void cats_h264__deblock1383(uint8_t *, unsigned, unsigned, unsigned, unsigned, const cats_h264__mv1373 *, const uint8_t *, const uint8_t *, const uint8_t *, int, int);
/* Internal bounded bit writer, MSB first. */
typedef struct {
  uint8_t *p;
  size_t cap, pos;
  int bad;
} cats_h264__bits;
static inline void cats_h264__put(cats_h264__bits *b, unsigned n, uint32_t v)
{
  for (unsigned i = n; i; i--) {
    if (b->pos / 8u >= b->cap) {
      b->bad = 1;
      return;
    }
    if (!(b->pos & 7u))b->p[b->pos / 8u] = 0;
    b->p[b->pos / 8u] |= (uint8_t)(((v >> (i - 1u)) & 1u) << (7u-(b->pos & 7u)));
    b->pos++;
  }
}
static inline void cats_h264__ue(cats_h264__bits *b, unsigned v)
{
  unsigned x = v + 1u, n = 0;
  for (unsigned t = x; t > 1u; t >>= 1u)n++;
  cats_h264__put(b, n, 0);
  cats_h264__put(b, n + 1u, x);
}
static inline void cats_h264__align(cats_h264__bits *b)
{
  if (b->pos & 7u)cats_h264__put(b, 8u-(unsigned)(b->pos & 7u), 0);
}
static inline void cats_h264__end(cats_h264__bits *b)
{
  cats_h264__put(b, 1, 1);
  cats_h264__align(b);
}
static inline int cats_h264__nal(uint8_t *out, size_t cap, size_t *used, unsigned type, const uint8_t *rbsp, size_t n)
{
  size_t at = *used;
  unsigned zeros = 0;
  if (at > cap || cap - at < 5u)return -2;
  out[at++] = 0;
  out[at++] = 0;
  out[at++] = 0;
  out[at++] = 1;
  out[at++] = (uint8_t)(0x60u | type);
  for (size_t i = 0; i < n; i++) {
    uint8_t v = rbsp[i];
    if (zeros == 2u && v <= 3u) {
      if (at == cap)return -2;
      out[at++] = 3;
      zeros = 0;
    }
    if (at == cap)return -2;
    out[at++] = v;
    zeros = v == 0 ? zeros + 1u : 0u;
  }
  *used = at;
  return 0;
}
/* v1163: normative I16x16 luma DC and 4:2:0 chroma DC prediction.
 * Encoder samples the edge-extended source; decoder samples the padded
 * reconstructed picture. All selected DC blocks have zero residual. */
static inline unsigned cats_h264__sample(const uint8_t *p, size_t stride, unsigned w, unsigned h, unsigned x, unsigned y)
{
  return p[(size_t)(y < h ? y : h - 1u) * stride + (x < w ? x : w - 1u)];
}
static inline void cats_h264__dc_predict(const uint8_t *p, size_t stride, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned chroma, uint8_t pred[4])
{
  unsigned b = chroma ? 8u : 16u, x = bx * b, y = by * b, top[2] = {0}, left[2] = {0};
  unsigned count = chroma ? 4u : 16u;
  for (unsigned k = 0; k < b; k++) {
    unsigned i = chroma ? k / 4u : 0u;
    if (by)top[i] += cats_h264__sample(p, stride, w, h, x + k, y - 1u);
    if (bx)left[i] += cats_h264__sample(p, stride, w, h, x - 1u, y + k);
  }
  for (unsigned j = 0; j < (chroma ? 4u : 1u); j++) {
    unsigned a = j & 1u, d = j >> 1u, ut = by != 0u, ul = bx != 0u;
    if (chroma && ut && ul) {
      if (j == 1u)ul = 0u;
      else if (j == 2u)ut = 0u;
    }
    unsigned n = count * (ut + ul), v = ut * top[a] + ul * left[d];
    pred[j] = (uint8_t)(n ? (v + n / 2u) / n : 128u);
  }
}
static inline unsigned cats_h264__dc_match(const uint8_t *const planes[3], const size_t strides[3], unsigned width, unsigned height, unsigned bx, unsigned by)
{
  for (unsigned c = 0; c < 3u; c++) {
    unsigned b = c ? 8u : 16u, w = c ? width / 2u : width, h = c ? height / 2u : height;
    uint8_t pred[4];
    cats_h264__dc_predict(planes[c], strides[c], w, h, bx, by, c != 0u, pred);
    for (unsigned y = 0; y < b; y++)for (unsigned x = 0; x < b; x++)if (cats_h264__sample(planes[c], strides[c], w, h, bx * b + x, by * b + y) != pred[c ? (y / 4u) * 2u+x / 4u : 0u])return 0u;
  }
  return 1u;
}
/* v1164: exact horizontal/vertical prediction, independently for luma
 * and the two chroma planes (which share one chroma mode). */
static inline unsigned cats_h264__direction_sample(const uint8_t *p, size_t stride, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned b, unsigned x, unsigned y, unsigned vertical)
{
  return vertical ? cats_h264__sample(p, stride, w, h, bx * b + x, by * b - 1u) : cats_h264__sample(p, stride, w, h, bx * b - 1u, by * b + y);
}
static inline unsigned cats_h264__direction_match(const uint8_t *p, size_t stride, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned b, unsigned vertical)
{
  if (vertical ? !by : !bx)return 0u;
  for (unsigned y = 0; y < b; y++)for (unsigned x = 0; x < b; x++)if (cats_h264__sample(p, stride, w, h, bx * b + x, by * b + y) != cats_h264__direction_sample(p, stride, w, h, bx, by, b, x, y, vertical))return 0u;
  return 1u;
}
/* v1165: standard H.264 I16x16 / 4:2:0 chroma plane prediction.
 * Explicit signed floor division avoids implementation-defined shifts. */
static inline int cats_h264__floor_shift(int x, unsigned n)
{
  return x >= 0 ? x / (1 << n) : -((-x + (1 << n) -1) / (1 << n));
}
static inline void cats_h264__plane_params(const uint8_t *p, size_t st, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned b, int out[3])
{
  unsigned x = bx * b, y = by * b, mid = b / 2u-1u;
  int H = 0, V = 0;
  for (unsigned i = 1; i <= b / 2u; i++) {
    unsigned xm = x + mid + 1u-i, ym = y + mid + 1u-i;
    int tp = (int)cats_h264__sample(p, st, w, h, x + mid + i, y - 1u), tm = (int)cats_h264__sample(p, st, w, h, xm - 1u, y - 1u);
    int lp = (int)cats_h264__sample(p, st, w, h, x - 1u, y + mid + i), lm = (int)cats_h264__sample(p, st, w, h, x - 1u, ym - 1u);
    H += (int)i * (tp - tm);
    V += (int)i * (lp - lm);
  }
  out[0] = 16 * ((int)cats_h264__sample(p, st, w, h, x + b - 1u, y - 1u) + (int)cats_h264__sample(p, st, w, h, x - 1u, y + b - 1u));
  out[1] = b == 16u ? cats_h264__floor_shift(5 * H + 32, 6u) : cats_h264__floor_shift(17 * H + 16, 5u);
  out[2] = b == 16u ? cats_h264__floor_shift(5 * V + 32, 6u) : cats_h264__floor_shift(17 * V + 16, 5u);
}
static inline unsigned cats_h264__plane_sample(const int a[3], unsigned b, unsigned x, unsigned y)
{
  int mid = (int)(b / 2u) -1, v = cats_h264__floor_shift(a[0] + a[1] * ((int)x - mid) + a[2] * ((int)y - mid) +16, 5u);
  return v < 0 ? 0u : v > 255 ? 255u : (unsigned)v;
}
static inline unsigned cats_h264__plane_match(const uint8_t *p, size_t st, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned b)
{
  if (!bx || !by)return 0u;
  int a[3];
  cats_h264__plane_params(p, st, w, h, bx, by, b, a);
  for (unsigned y = 0; y < b; y++)for (unsigned x = 0; x < b; x++)if (cats_h264__sample(p, st, w, h, bx * b + x, by * b + y) != cats_h264__plane_sample(a, b, x, y))return 0u;
  return 1u;
}
static inline unsigned cats_h264__intra_match_v1164(const uint8_t *const p[3], const size_t st[3], unsigned w, unsigned h, unsigned bx, unsigned by, unsigned *ym, unsigned *cm, unsigned plane)
{
  unsigned valid[3] = {0, 0, 0};
  *ym = 2u;
  *cm = 0u;
  for (unsigned c = 0; c < 3u; c++) {
    unsigned b = c ? 8u : 16u, cw = c ? w / 2u : w, ch = c ? h / 2u : h;
    uint8_t pred[4];
    unsigned match = 1u;
    cats_h264__dc_predict(p[c], st[c], cw, ch, bx, by, c != 0u, pred);
    for (unsigned y = 0; y < b; y++)for (unsigned x = 0; x < b; x++)if (cats_h264__sample(p[c], st[c], cw, ch, bx * b + x, by * b + y) != pred[c ? (y / 4u) * 2u+x / 4u : 0u])match = 0u;
    valid[c] = match | (cats_h264__direction_match(p[c], st[c], cw, ch, bx, by, b, 0u) << 1u) | (cats_h264__direction_match(p[c], st[c], cw, ch, bx, by, b, 1u) << 2u) | (plane ? cats_h264__plane_match(p[c], st[c], cw, ch, bx, by, b) << 3u : 0u);
  }
  unsigned chroma = valid[1] & valid[2];
  if (!valid[0] || !chroma)return 0u;
  /* Prefer short Exp-Golomb macroblock and chroma mode codes. */
  *ym = valid[0] & 4u ? 0u : valid[0] & 2u ? 1u : valid[0] & 1u ? 2u : 3u;
  *cm = chroma & 1u ? 0u : chroma & 2u ? 1u : chroma & 4u ? 2u : 3u;
  return 1u;
}
/* I_PCM contributes nC=16; our zero-residual neighbours contribute 0.
 * Averaging available neighbours therefore produces only 0,8,16. */
static inline unsigned cats_h264__dc_nc(const uint8_t *pcm, unsigned mw, unsigned bx, unsigned by)
{
  unsigned sum = 0, n = 0;
  if (bx) {
    sum += 16u * pcm[(size_t)by * mw + bx - 1u];
    n++;
  }
  if (by) {
    sum += 16u * pcm[(size_t)(by - 1u) * mw + bx];
    n++;
  }
  return n ? (sum + n / 2u) / n : 0u;
}
/* Single displayed IDR picture; planar Y,U,V sample strides/counts in bytes.
 * Even visible dimensions, max 3840x2160, edge replication and SPS cropping.
 * Allocated Annex B result is caller-owned (free). 0 success, -1 invalid,
 * -2 allocation or capacity. maximum_bytes=0 means no caller size limit.
 * No timing/VUI, inter prediction, transform compression, or container. */
static inline int cats_h264__encode_idr_v1373(const uint8_t *const planes[3], const size_t strides[3], const size_t counts[3], unsigned width, unsigned height, size_t maximum_bytes, uint8_t **output, size_t *size, unsigned dc, unsigned idr_id)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (!output || !size || !planes || !strides || !counts || !width || !height || width > 3840u || height > 2160u || (width & 1u) || (height & 1u))return -1;
  for (unsigned c = 0; c < 3; c++) {
    unsigned w = c ? width / 2u : width, h = c ? height / 2u : height;
    if (!planes[c] || strides[c] < w || (h > 1u && strides[c] > (SIZE_MAX - w) / (h - 1u)) || counts[c] < (size_t)(h - 1u) * strides[c] + w)return -1;
  }
  unsigned mw = (width + 15u) / 16u, mh = (height + 15u) / 16u;
  size_t n = (size_t)mw * mh * 386u+64u, cap = n + n / 2u+256u, used = 0;
  uint8_t hdr[64],*rbsp = (uint8_t*)malloc(n),*out = (uint8_t*)malloc(cap);
  int rc = -2;
  uint8_t *pcm = dc ? (uint8_t*)calloc((size_t)mw * mh, 1) : NULL;
  if (!rbsp || !out || (dc && !pcm)) {
    free(rbsp);
    free(out);
    free(pcm);
    return -2;
  }
  cats_h264__bits b = {hdr, sizeof(hdr), 0, 0};
  /* SPS: Baseline profile, level 5.2, POC type 2, frame-only 4:2:0. */
  cats_h264__put(&b, 8, 66);
  cats_h264__put(&b, 8, 0x80);
  cats_h264__put(&b, 8, 52);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 2);
  cats_h264__ue(&b, 1);
  cats_h264__put(&b, 1, 0);
  cats_h264__ue(&b, mw - 1u);
  cats_h264__ue(&b, mh - 1u);
  cats_h264__put(&b, 1, 1);
  cats_h264__put(&b, 1, 1);
  unsigned cx = (mw * 16u-width) / 2u, cy = (mh * 16u-height) / 2u;
  cats_h264__put(&b, 1, cx || cy);
  if (cx || cy) {
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cx);
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cy);
  }
  cats_h264__put(&b, 1, 0);
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, &used, 7, hdr, b.pos / 8u))goto done;
  /* PPS: CAVLC, one slice group, default QP, explicit deblock control. */
  b.pos = 0;
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 2, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 3, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 3, 4);
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, &used, 8, hdr, b.pos / 8u))goto done;
  /* IDR I-slice, frame_num=0, explicit idr_pic_id, disable_deblocking_filter_idc=1. */
  b.p = rbsp;
  b.cap = n;
  b.pos = 0;
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 2);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 4, 0);
  cats_h264__ue(&b, idr_id);
  cats_h264__put(&b, 2, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 1);
  for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
      unsigned ym = 2u, cm = 0u;
      if (dc && (dc >= 2u ? cats_h264__intra_match_v1164(planes, strides, width, height, bx, by, &ym, &cm, dc == 3u) : cats_h264__dc_match(planes, strides, width, height, bx, by))) {
        cats_h264__ue(&b, ym + 1u);
        cats_h264__ue(&b, cm);
        cats_h264__ue(&b, 0);
        if (cats_h264__dc_nc(pcm, mw, bx, by) >= 8u)cats_h264__put(&b, 6, 3u);
        else cats_h264__put(&b, 1, 1u);
        continue;
      }
      if (dc)pcm[(size_t)by * mw + bx] = 1u;
      cats_h264__ue(&b, 25);
      cats_h264__align(&b);
      if (b.bad || n - b.pos / 8u < 384u)goto done;
      for (unsigned c = 0; c < 3; c++) {
        unsigned block = c ? 8u : 16u, w = c ? width / 2u : width, h = c ? height / 2u : height;
        for (unsigned y = 0; y < block; y++) {
          unsigned yy = by * block + y;
          if (yy >= h)yy = h - 1u;
          for (unsigned x = 0; x < block; x++) {
            unsigned xx = bx * block + x;
            if (xx >= w)xx = w - 1u;
            b.p[b.pos / 8u] = planes[c][(size_t)yy * strides[c] + xx];
            b.pos += 8u;
          }
        }
      }
    }
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, &used, 5, rbsp, b.pos / 8u))goto done;
  if (maximum_bytes && used > maximum_bytes)goto done;
  *output = out;
  *size = used;
  out = NULL;
  rc = 0;
done: free(rbsp);
  free(out);
  free(pcm);
  return rc;
}
static inline int cats_h264__encode_v1163(const uint8_t *const planes[3], const size_t strides[3], const size_t counts[3], unsigned width, unsigned height, size_t maximum_bytes, uint8_t **output, size_t *size, unsigned dc)
{
  return cats_h264__encode_idr_v1373(planes, strides, counts, width, height, maximum_bytes, output, size, dc, 0u);
}
static inline int cats_h264_encode(const uint8_t *const planes[3], const size_t strides[3], const size_t counts[3], unsigned width, unsigned height, size_t maximum_bytes, uint8_t **output, size_t *size)
{
  return cats_h264__encode_v1163(planes, strides, counts, width, height, maximum_bytes, output, size, 0u);
}
/* Exact prediction blocks use I16x16 DC+CAVLC TotalCoeff=0; all other
 * blocks fall back to I_PCM. No lossy transform or nonzero CAVLC yet. */
static inline int cats_h264_encode_dc(const uint8_t *const planes[3], const size_t strides[3], const size_t counts[3], unsigned width, unsigned height, size_t maximum_bytes, uint8_t **output, size_t *size)
{
  return cats_h264__encode_v1163(planes, strides, counts, width, height, maximum_bytes, output, size, 1u);
}
/* Lossless I16x16 DC/horizontal/vertical or PCM, same Annex B subset. */
static inline int cats_h264_encode_intra(const uint8_t *const planes[3], const size_t strides[3], const size_t counts[3], unsigned width, unsigned height, size_t maximum_bytes, uint8_t **output, size_t *size)
{
  return cats_h264__encode_v1163(planes, strides, counts, width, height, maximum_bytes, output, size, 2u);
}
/* Exact DC/H/V/plane I16x16 prediction; PCM fallback. */
static inline int cats_h264_encode_plane(const uint8_t *const planes[3], const size_t strides[3], const size_t counts[3], unsigned width, unsigned height, size_t maximum_bytes, uint8_t **output, size_t *size)
{
  return cats_h264__encode_v1163(planes, strides, counts, width, height, maximum_bytes, output, size, 3u);
}
/* Strict native decoder for one Baseline IDR: PCM, I16x16 or directional I4x4 CAVLC, no external SDK.
 * Annex B SPS/PPS/IDR only, same fixed syntax subset as encoder. Tight YUV420.
 * Rejects other NAL units, profiles, slices, unsupported modes and inter prediction.
 * max_output_bytes=0 uses intrinsic 3840x2160 dimension bound. */
typedef struct {
  const uint8_t *p;
  size_t n, pos;
  int bad;
} cats_h264__reader;
static inline unsigned cats_h264__get(cats_h264__reader *b, unsigned n)
{
  unsigned v = 0;
  for (unsigned i = 0; i < n; i++) {
    if (b->pos / 8u >= b->n) {
      b->bad = 1;
      return 0;
    }
    v = (v << 1u)|((b->p[b->pos/8u]>>(7u-(b->pos & 7u))) & 1u);
    b->pos++;
  }
  return v;
}
static inline unsigned cats_h264__read_ue(cats_h264__reader *b)
{
  unsigned n = 0;
  while (!cats_h264__get(b, 1)) {
    if (b->bad || ++n > 30u) {
      b->bad = 1;
      return 0;
    }
  }
  return ((1u << n) -1u) + cats_h264__get(b, n);
}
static inline int cats_h264__trailing(cats_h264__reader *b)
{
  if (cats_h264__get(b, 1) != 1u)return 0;
  while (b->pos & 7u)if (cats_h264__get(b, 1))return 0;
  return !b->bad && b->pos / 8u == b->n;
}
static inline unsigned cats_h264__start(const uint8_t *p, size_t n)
{
  if (n >= 4u && !p[0] && !p[1] && !p[2] && p[3] == 1u)return 4u;
  if (n >= 3u && !p[0] && !p[1] && p[2] == 1u)return 3u;
  return 0u;
}
/* I4x4 subset; defined with the shared CAVLC helpers below. */
static inline int cats_h264__read_i4_1378(cats_h264__reader *, uint8_t *, uint8_t *, unsigned, unsigned, unsigned, unsigned, unsigned *);
static inline int cats_h264__read_i16_1380(cats_h264__reader *, uint8_t *, uint8_t *, unsigned, unsigned, unsigned, unsigned, unsigned *, unsigned);
static inline void cats_h264__nz_i1378(uint8_t *, unsigned, unsigned, unsigned, unsigned, unsigned);
static inline int cats_h264__read_se1374(cats_h264__reader *);
static inline int cats_h264__decode_idr1473(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, uint8_t **output, size_t *size, unsigned *width, unsigned *height, uint8_t **padded, unsigned main_profile)
{
  if (padded) * padded = NULL;
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (!input || !input_bytes || !output || !size || !width || !height || input_bytes > 24000000u)return -1;
  size_t off = 0, n = 0;
  unsigned mw = 0, mh = 0, w = 0, h = 0, filter_idc = 1u;
  int filter_a = 0, filter_b = 0;
  uint8_t *rbsp = NULL,*out = NULL,*full = NULL,*pcm = NULL,*nz = NULL,*dbqp = NULL,*dbtype = NULL;
  int rc = -1;
  for (unsigned nal = 0; nal < 3u; nal++) {
    unsigned sc = cats_h264__start(input + off, input_bytes - off);
    if (!sc || input_bytes - off <= sc)goto done;
    off += sc;
    unsigned nh = input[off++];
    if ((nh & 0x80u) || !(nh & 0x60u) || (nh & 31u) != (nal == 0u ? 7u : nal == 1u ? 8u : 5u))goto done;
    size_t end = off;
    while (end < input_bytes && !cats_h264__start(input + end, input_bytes - end))end++;
    /* Annex B trailing_zero_8bits may precede the next start code. */
    size_t last = end;
    while (last > off && !input[last - 1u])last--;
    if (last == off || (nal < 2u && last - off > 128u))goto done;
    rbsp = (uint8_t*)malloc(last - off);
    if (!rbsp) {
      rc = -2;
      goto done;
    }
    size_t len = 0;
    unsigned zeros = 0;
    for (size_t i = off; i < last; i++) {
      unsigned v = input[i];
      if (zeros == 2u) {
        if (v == 3u) {
          if (i + 1u >= last || input[i + 1u] > 3u)goto done;
          zeros = 0;
          continue;
        }
        if (v <= 2u)goto done;
      }
      rbsp[len++] = (uint8_t)v;
      zeros = v == 0u ? zeros + 1u : 0u;
    }
    cats_h264__reader b = {rbsp, len, 0, 0};
    if (nal == 0u) {
      if (cats_h264__get(&b, 8) != (main_profile ? 77u : 66u) || cats_h264__get(&b, 8) != (main_profile ? 0u : 128u) || cats_h264__get(&b, 8) != 52u || cats_h264__read_ue(&b) != 0u || cats_h264__read_ue(&b) != 0u || cats_h264__read_ue(&b) != (main_profile ? 0u : 2u) || (main_profile && cats_h264__read_ue(&b) != 2u) || cats_h264__read_ue(&b) != (main_profile ? 2u : 1u) || cats_h264__get(&b, 1))goto done;
      mw = cats_h264__read_ue(&b) +1u;
      mh = cats_h264__read_ue(&b) +1u;
      if (!mw || mw > 240u || !mh || mh > 135u || cats_h264__get(&b, 1) != 1u || cats_h264__get(&b, 1) != 1u)goto done;
      w = mw * 16u;
      h = mh * 16u;
      if (cats_h264__get(&b, 1)) {
        if (cats_h264__read_ue(&b))goto done;
        unsigned x = cats_h264__read_ue(&b);
        if (cats_h264__read_ue(&b))goto done;
        unsigned y = cats_h264__read_ue(&b);
        if (x > 7u || y > 7u)goto done;
        w -= 2u * x;
        h -= 2u * y;
      }
      if (cats_h264__get(&b, 1) || !cats_h264__trailing(&b))goto done;
      n = (size_t)w * h * 3u / 2u;
      if (max_output_bytes && n > max_output_bytes) {
        rc = -2;
        goto done;
      }
    } else if (nal == 1u) {
      if (cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__get(&b, 2) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__get(&b, 3) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__get(&b, 3) != 4u || !cats_h264__trailing(&b))goto done;
    } else {
      if (cats_h264__read_ue(&b) || cats_h264__read_ue(&b) != 2u || cats_h264__read_ue(&b) || cats_h264__get(&b, 4) || cats_h264__read_ue(&b) > 65535u || (main_profile && cats_h264__get(&b, 6)) || cats_h264__get(&b, 2))goto done;
      unsigned qd = cats_h264__read_ue(&b);
      int qi = 26 + (qd & 1u ? (int)((qd + 1u) / 2u) : -(int)(qd / 2u));
      if (qi < 0 || qi > 51)goto done;
      filter_idc = cats_h264__read_ue(&b);
      if (filter_idc > 2u || b.bad)goto done;
      if (filter_idc != 1u) {
        int fa = cats_h264__read_se1374(&b), fb = cats_h264__read_se1374(&b);
        if (b.bad || fa < -6 || fa > 6 || fb < -6 || fb > 6)goto done;
        filter_a = fa * 2;
        filter_b = fb * 2;
        dbqp = (uint8_t*)malloc((size_t)mw * mh);
        dbtype = (uint8_t*)malloc((size_t)mw * mh);
        if (!dbqp || !dbtype) {
          rc = -2;
          goto done;
        }
      }
      unsigned qp = (unsigned)qi;
      unsigned fw = mw * 16u, fh = mh * 16u;
      size_t fy = (size_t)fw * fh;
      /* Minimum supported MB syntax is 6 bits. Allocate full reconstruction
       * for cropped edge neighbours, then copy the visible planes. */
      if ((uint64_t)len * 8u < (uint64_t)mw * mh * 6u)goto done;
      full = (uint8_t*)malloc(fy + fy / 2u);
      pcm = (uint8_t*)calloc((size_t)mw * mh, 1);
      nz = (uint8_t*)calloc((size_t)mw * mh, 40u);
      if (!full || !pcm || !nz) {
        rc = -2;
        goto done;
      }
      memset(nz + (size_t)mw * mh * 24u, 2, (size_t)mw * mh * 16u);

      for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
          unsigned type = cats_h264__read_ue(&b);
          if (type == 0u) {

            if (cats_h264__read_i4_1378(&b, full, nz, mw, mh, bx, by, &qp))goto done;
          } else if (type >= 1u && type <= 24u) {
            if (cats_h264__read_i16_1380(&b, full, nz, mw, mh, bx, by, &qp, type))goto done;
          } else if (type == 25u) {
            while (b.pos & 7u)if (cats_h264__get(&b, 1))goto done;
            if (b.bad || b.pos / 8u > b.n || b.n - b.pos / 8u < 384u)goto done;
            pcm[(size_t)by * mw + bx] = 1u;
            cats_h264__nz_i1378(nz, mw, mh, bx, by, 16u);
            for (unsigned c = 0; c < 3u; c++) {
              unsigned block = c ? 8u : 16u, sw = c ? fw / 2u : fw;
              size_t base = c ? fy + (c - 1u) * fy / 4u : 0u;
              for (unsigned y = 0; y < block; y++)for (unsigned x = 0; x < block; x++) {
                  full[base + (size_t)(by * block + y)*sw + bx * block + x] = b.p[b.pos / 8u];
                  b.pos += 8u;
                }
            }
          } else goto done;
          if (dbqp) {
            size_t mi = (size_t)by * mw + bx;
            if (type == 25u) {
              dbtype[mi] = 2u;
              dbqp[mi] = 0u;
            } else {
              dbtype[mi] = 1u;
              dbqp[mi] = (uint8_t)qp;
            }
          }
        }
      if (dbqp)cats_h264__deblock1383(full, mw * 16u, mh * 16u, mw, mh, NULL, nz, dbqp, dbtype, filter_a, filter_b);
      out = (uint8_t*)malloc(n);
      if (!out) {
        rc = -2;
        goto done;
      }
      for (unsigned c = 0; c < 3u; c++) {
        unsigned sw = c ? w / 2u : w, sh = c ? h / 2u : h, ps = c ? fw / 2u : fw;
        size_t db = c ? (size_t)w * h + (c - 1u) * (size_t)w * h / 4u : 0u, sb = c ? fy + (c - 1u) * fy / 4u : 0u;
        for (unsigned y = 0; y < sh; y++)memcpy(out + db + (size_t)y * sw, full + sb + (size_t)y * ps, sw);
      }
      if (!cats_h264__trailing(&b) || end != input_bytes)goto done;
    }
    free(rbsp);
    rbsp = NULL;
    off = end;
  }
  *output = out;
  out = NULL;
  *size = n;
  *width = w;
  *height = h;
  rc = 0;
  if (padded) {
    *padded = full;
    full = NULL;
  }
done: free(rbsp);
  free(out);
  free(full);
  free(pcm);
  free(nz);
  free(dbqp);
  free(dbtype);
  return rc;
}
static inline int cats_h264__decode_idr1374(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, uint8_t **output, size_t *size, unsigned *width, unsigned *height, uint8_t **padded)
{
  return cats_h264__decode_idr1473(input, input_bytes, max_output_bytes, output, size, width, height, padded, 0);
}
static inline int cats_h264_decode(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, uint8_t **output, size_t *size, unsigned *width, unsigned *height)
{
  return cats_h264__decode_idr1374(input, input_bytes, max_output_bytes, output, size, width, height, NULL);
}
/* v1373: native exact or bounded-error I/P video, Baseline 8-bit 4:2:0.
 * Inter blocks use P_SKIP or P_L0_16x16 with coded_block_pattern=0.
 * Other blocks are P-slice I_PCM. No transform residuals or B pictures.
 * One reference, one slice per picture, IDR every 1..16 frames. Legacy API disables deblocking; v1383 enables it. */
typedef struct cats_h264_video_stats {
  size_t idr_frames, p_frames, skip_blocks, motion_blocks, pcm_blocks;
  unsigned max_sample_error;
  size_t residual_blocks; /* v1374: subset of motion_blocks; v1378 PCM count includes IDR PCM. */
} cats_h264_video_stats;

static inline int cats_h264__median1373(int a, int b, int c)
{
  return a + b + c - (a < b ? (a < c?a:c):(b<c?b:c))-(a>b ? (a > c ? a : c) : (b > c ? b : c));
}
static inline cats_h264__mv1373 cats_h264__mvp1373(const cats_h264__mv1373 *m, unsigned mw, unsigned x, unsigned y, int skip)
{
  cats_h264__mv1373 a = {0, 0, -1}, b = a, c = a, z = {0, 0, 0};
  if (x)a = m[(size_t)y * mw + x - 1u];
  if (y)b = m[(size_t)(y - 1u) * mw + x];
  if (y && x + 1u < mw)c = m[(size_t)(y - 1u) * mw + x + 1u];
  else if (y && x)c = m[(size_t)(y - 1u) * mw + x - 1u];
  if (skip && (!x || !y || (a.ref == 0 && !a.x && !a.y) || (b.ref == 0 && !b.x && !b.y)))return z;
  if (!y) {
    b = a;
    c = a;
  }
  if ((a.ref == 0) + (b.ref == 0) + (c.ref == 0) == 1)return a.ref == 0 ? a : b.ref == 0 ? b : c;
  z.x = cats_h264__median1373(a.x, b.x, c.x);
  z.y = cats_h264__median1373(a.y, b.y, c.y);
  return z;
}
static inline void cats_h264__se1373(cats_h264__bits *b, int v)
{
  cats_h264__ue(b, (unsigned)(v <= 0 ? -2 * v : 2 * v - 1));
}
/* The reference includes actual reconstructed cropped margins. It must not
 * be regenerated from source samples when approximate prediction is enabled. */
static inline unsigned cats_h264__pred1373(const uint8_t *ref, unsigned fw, unsigned fh, unsigned c, int x, int y)
{
  unsigned cw = c ? fw / 2u : fw, ch = c ? fh / 2u : fh;
  size_t off = c ? (size_t)fw * fh + (c - 1u) * (size_t)fw * fh / 4u : 0u;
  unsigned ix = x < 0 ? 0u : (unsigned)x >= cw ? cw - 1u : (unsigned)x;
  unsigned iy = y < 0 ? 0u : (unsigned)y >= ch ? ch - 1u : (unsigned)y;
  return ref[off + (size_t)iy * cw + ix];
}
/* H.264 8.4.2.2 fractional sample interpolation: 6-tap luma,
 * unrounded intermediate diagonal half-pel, then rounded quarter averages;
 * 4:2:0 chroma is bilinear at 1/8 sample. Coordinates are signed qpel luma
 * (or eighth-pel chroma) units, clamped only when reading integer taps. */
static inline unsigned cats_h264__clip1374(int x)
{
  return x < 0 ? 0u : x > 255 ? 255u : (unsigned)x;
}
static inline int cats_h264__tap1374(const uint8_t *r, unsigned fw, unsigned fh, int x, int y, int vertical)
{
  static const int k[6] = {1, -5, 20, 20, -5, 1};
  int sum = 0;
  for (int i = 0; i < 6; i++)sum += k[i] * (int)cats_h264__pred1373(r, fw, fh, 0, x + (vertical ? 0 : i - 2), y + (vertical ? i - 2 : 0));
  return sum;
}
static inline unsigned cats_h264__half1374(const uint8_t *r, unsigned fw, unsigned fh, int x, int y, unsigned hx, unsigned hy)
{
  if (!hx && !hy)return cats_h264__pred1373(r, fw, fh, 0, x, y);
  if (!hx || !hy)return cats_h264__clip1374(cats_h264__floor_shift(cats_h264__tap1374(r, fw, fh, x, y, hy != 0u) +16, 5));
  static const int k[6] = {1, -5, 20, 20, -5, 1};
  int sum = 0;
  for (int i = 0; i < 6; i++)sum += k[i] * cats_h264__tap1374(r, fw, fh, x, y + i - 2, 0);
  return cats_h264__clip1374(cats_h264__floor_shift(sum + 512, 10));
}
static inline unsigned cats_h264__qpel1374(const uint8_t *r, unsigned fw, unsigned fh, unsigned c, int qx, int qy)
{
  unsigned shift = c ? 3u : 2u, scale = 1u << shift;
  int x = cats_h264__floor_shift(qx, shift), y = cats_h264__floor_shift(qy, shift);
  unsigned dx = (unsigned)(qx - x * (int)scale), dy = (unsigned)(qy - y * (int)scale);
  if (!dx && !dy)return cats_h264__pred1373(r, fw, fh, c, x, y);
  if (c) {
    unsigned a = cats_h264__pred1373(r, fw, fh, c, x, y), b = cats_h264__pred1373(r, fw, fh, c, x + 1, y), d = cats_h264__pred1373(r, fw, fh, c, x, y + 1), e = cats_h264__pred1373(r, fw, fh, c, x + 1, y + 1);
    return ((8u-dx) * (8u-dy) * a + dx * (8u-dy) * b + (8u-dx) * dy * d + dx * dy * e + 32u) >> 6;
  }
  if (!(dx & 1u) && !(dy & 1u))return cats_h264__half1374(r, fw, fh, x, y, dx, dy);
  unsigned a, b;
  if ((dx & 1u) && (dy & 1u)) {
    a = cats_h264__half1374(r, fw, fh, x, y + (dy == 3u), 2, 0);
    b = cats_h264__half1374(r, fw, fh, x + (dx == 3u), y, 0, 2);
  } else if (dx & 1u) {
    a = cats_h264__half1374(r, fw, fh, x, y, dx - 1u, dy);
    b = cats_h264__half1374(r, fw, fh, x + (dx == 3u), y, dx == 3u ? 0u : 2u, dy);
  } else {
    a = cats_h264__half1374(r, fw, fh, x, y, dx, dy - 1u);
    b = cats_h264__half1374(r, fw, fh, x, y + (dy == 3u), dx, dy == 3u ? 0u : 2u);
  }
  return (a + b + 1u) >> 1;
}
/* v1486: explicit P prediction weights. NULL is the old unweighted path.
 * Apply the affine transform after the normative luma/chroma interpolation. */
typedef struct {
  unsigned denom[3];
  int weight[3], offset[3];
} cats_h264__weight1486;
static inline unsigned cats_h264__weight_sample1486(unsigned v, unsigned c, const cats_h264__weight1486 *wt)
{
  if (!wt)return v;
  unsigned d = wt->denom[c];
  int x = (int)v * wt->weight[c];
  if (d)x = cats_h264__floor_shift(x + (1 << (d - 1)), d);
  return cats_h264__clip1374(x + wt->offset[c]);
}
static inline unsigned cats_h264__qpel1374_w1486(const uint8_t *r, unsigned fw, unsigned fh, unsigned c, int qx, int qy, const cats_h264__weight1486 *wt)
{
  return cats_h264__weight_sample1486(cats_h264__qpel1374(r, fw, fh, c, qx, qy), c, wt);
}
static inline unsigned cats_h264__pred1373_w1486(const uint8_t *r, unsigned fw, unsigned fh, unsigned c, int x, int y, const cats_h264__weight1486 *wt)
{
  return cats_h264__weight_sample1486(cats_h264__pred1373(r, fw, fh, c, x, y), c, wt);
}
static inline int cats_h264__match1374_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, int dx, int dy, unsigned error, const cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  for (unsigned c = 0; c < 3u; c++) {
    unsigned cw = c ? w / 2u : w, ch = c ? h / 2u : h, bs = c ? 8u : 16u, scale = c ? 8u : 4u;
    size_t off = c ? (size_t)w * h + (c - 1u) * (size_t)w * h / 4u : 0u;
    for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++) {
        unsigned xx = bx * bs + x, yy = by * bs + y;
        int a = (int)cats_h264__sample(cur + off, cw, cw, ch, xx, yy), b = (int)cats_h264__qpel1374_w1486(ref, fw, fh, c, (int)(xx * scale) + dx, (int)(yy * scale) + dy, wt);
        if ((unsigned)abs(a - b) > error)return 0;
      }
  }
  return 1;
}
static inline int cats_h264__match1374(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, int dx, int dy, unsigned error)
{
  return cats_h264__match1374_w1486(cur, ref, w, h, bx, by, dx, dy, error, NULL);
}
/* Cheap integer luma search selects a seed, then exact all-plane bounded
 * comparison at up to 7x7 quarter-sample offsets. No exhaustive subpel RD. */
static inline cats_h264__mv1373 cats_h264__search1374_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned error, const cats_h264__weight1486 *wt)
{
  cats_h264__mv1373 v = {0, 0, -1};
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, best = ~0u;
  int sx = 0, sy = 0;
  for (int r = 0; r <= (int)radius; r++)for (int dy = -r; dy <= r; dy++)for (int dx = -r; dx <= r; dx++) {
        if (dx != -r && dx != r && dy != -r && dy != r)continue;
        /* Even integer offsets were already tested by the legacy search. */
        if ((dx % 2 || dy % 2) && cats_h264__match1374_w1486(cur, ref, w, h, bx, by, dx * 4, dy * 4, error, wt)) {
          v.x = dx * 4;
          v.y = dy * 4;
          v.ref = 0;
          return v;
        }
        unsigned cost = 0;
        for (unsigned y = 1; y < 16; y += 4)for (unsigned x = 1; x < 16; x += 4) {
            unsigned a = cats_h264__sample(cur, w, w, h, bx * 16u+x, by * 16u+y), b = cats_h264__pred1373_w1486(ref, fw, fh, 0, (int)(bx * 16u+x) + dx, (int)(by * 16u+y) + dy, wt);
            cost += (unsigned)abs((int)a - (int)b);
          }
        if (cost < best) {
          best = cost;
          sx = dx * 4;
          sy = dy * 4;
        }
      }
  for (int r = 1; r <= 3; r++)for (int dy = -r; dy <= r; dy++)for (int dx = -r; dx <= r; dx++) {
        if (dx != -r && dx != r && dy != -r && dy != r)continue;
        int x = sx + dx, y = sy + dy;
        if (abs(x) > (int)radius * 4 || abs(y) > (int)radius * 4)continue;
        if (cats_h264__match1374_w1486(cur, ref, w, h, bx, by, x, y, error, wt)) {
          v.x = x;
          v.y = y;
          v.ref = 0;
          return v;
        }
      }
  return v;
}
static inline cats_h264__mv1373 cats_h264__search1374(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned error)
{
  return cats_h264__search1374_w1486(cur, ref, w, h, bx, by, radius, error, NULL);
}
static inline int cats_h264__match1373(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, int dx, int dy, unsigned error)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  if (dx % 2 || dy % 2)return 0;
  for (unsigned c = 0; c < 3u; c++) {
    unsigned cw = c ? w / 2u : w, ch = c ? h / 2u : h, bs = c ? 8u : 16u;
    size_t off = c ? (size_t)w * h + (c - 1u) * (size_t)w * h / 4u : 0u;
    int sx = (int)(bx * bs) + dx / (c ? 2 : 1), sy = (int)(by * bs) + dy / (c ? 2 : 1);
    for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++) {
        int a = (int)cats_h264__sample(cur + off, cw, cw, ch, bx * bs + x, by * bs + y), b = (int)cats_h264__pred1373(ref, fw, fh, c, sx + (int)x, sy + (int)y);
        if ((unsigned)abs(a - b) > error)return 0;
      }
  }
  return 1;
}
static inline void cats_h264__recon1373(uint8_t *dst, const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 v, cats_h264_video_stats *st)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  for (unsigned c = 0; c < 3u; c++) {
    unsigned cw = c ? w / 2u : w, ch = c ? h / 2u : h, bs = c ? 8u : 16u, sw = c ? fw / 2u : fw;
    size_t so = c ? (size_t)w * h + (c - 1u) * (size_t)w * h / 4u : 0u, doff = c ? (size_t)fw * fh + (c - 1u) * (size_t)fw * fh / 4u : 0u;
    for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++) {
        unsigned xx = bx * bs + x, yy = by * bs + y, a = cats_h264__sample(cur + so, cw, cw, ch, xx, yy), b = a;
        if (v.ref == 0)b = cats_h264__qpel1374(ref, fw, fh, c, (int)(xx * (c ? 8u : 4u)) + v.x, (int)(yy * (c ? 8u : 4u)) + v.y);
        dst[doff + (size_t)yy * sw + xx] = (uint8_t)b;
        unsigned e = (unsigned)abs((int)a - (int)b);
        if (xx < cw && yy < ch&&e>st->max_sample_error)st->max_sample_error = e;
      }
  }
}
/* Restricted nonzero luma residual: one DC coefficient per 4x4 block,
 * level -8..8, QP=26 (dequant scale 13*16), CBP luma=15, chroma=0.
 * The CAVLC tokens below are the normative H.264 table 9-5 entries for
 * TotalCoeff=0 or 1 and TrailingOnes=0 or 1. No full CAVLC tables required. */
static inline int cats_h264__dc_delta1374(int level)
{
  return cats_h264__floor_shift(level * 208 + 32, 6);
}
static inline unsigned cats_h264__nc1374(const uint8_t *nz, unsigned stride, unsigned x, unsigned y)
{
  unsigned a = 0, n = 0;
  if (x) {
    a += nz[(size_t)y * stride + x - 1u];
    n++;
  }
  if (y) {
    a += nz[(size_t)(y - 1u) * stride + x];
    n++;
  }
  unsigned v = n ? (a + n / 2u) / n : 0u;
  return v < 2u ? 0u : v < 4u ? 1u : v < 8u ? 2u : 3u;
}
static inline void cats_h264__nzmb1374(uint8_t *nz, unsigned stride, unsigned bx, unsigned by, unsigned value)
{
  for (unsigned y = 0; y < 4; y++)memset(nz + (size_t)(by * 4u+y) * stride + bx * 4u, (int)value, 4);
}
static inline unsigned cats_h264__dc_x1374(unsigned i)
{
  return (i & 1u) + ((i >> 2u) & 1u) * 2u;
}
static inline unsigned cats_h264__dc_y1374(unsigned i)
{
  return ((i >> 1u) & 1u) + ((i >> 3u) & 1u) * 2u;
}
static inline void cats_h264__token1374(unsigned nc, unsigned type, unsigned *len, unsigned *code)
{
  /* type 0 = no coeff, 1 = one trailing one, 2 = one non-trailing level */
  static const uint8_t lens[4][3] = {{1, 2, 6}, {2, 2, 6}, {4, 4, 6}, {6, 6, 6}};
  static const uint8_t codes[4][3] = {{1, 1, 5}, {3, 2, 11}, {15, 14, 15}, {3, 1, 0}};
  *len = lens[nc][type];
  *code = codes[nc][type];
}
static inline void cats_h264__write_dc1374(cats_h264__bits *b, uint8_t *nz, unsigned stride, unsigned bx, unsigned by, const int levels[16])
{
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4u+cats_h264__dc_x1374(i), y = by * 4u+cats_h264__dc_y1374(i), nc = cats_h264__nc1374(nz, stride, x, y), len, code;
    int v = levels[i];
    unsigned a = (unsigned)abs(v);
    cats_h264__token1374(nc, a == 0u ? 0u : a == 1u ? 1u : 2u, &len, &code);
    cats_h264__put(b, len, code);
    if (a) {
      if (a == 1u)cats_h264__put(b, 1, v < 0);
      else {
        unsigned prefix = 2u * a - 4u+(v < 0);
        cats_h264__put(b, prefix, 0);
        cats_h264__put(b, 1, 1);
      }
      cats_h264__put(b, 1, 1); /* total_zeros=0 */
    }
    nz[(size_t)y * stride + x] = (uint8_t)(a != 0u);
  }
}
static inline int cats_h264__read_dc1374(cats_h264__reader *b, uint8_t *nz, unsigned stride, unsigned bx, unsigned by, int levels[16])
{
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4u+cats_h264__dc_x1374(i), y = by * 4u+cats_h264__dc_y1374(i), nc = cats_h264__nc1374(nz, stride, x, y), code = 0, type = 3;
    for (unsigned n = 1; n <= 6u && type == 3u; n++) {
      code = (code << 1u) | cats_h264__get(b, 1);
      if (b->bad)return -1;
      for (unsigned t = 0; t < 3; t++) {
        unsigned l, v;
        cats_h264__token1374(nc, t, &l, &v);
        if (l == n && v == code) {
          type = t;
          break;
        }
      }
    }
    if (type == 3u)return -1;
    int level = 0;
    if (type == 1u)level = cats_h264__get(b, 1) ? -1 : 1;
    if (type == 2u) {
      unsigned prefix = 0;
      while (!cats_h264__get(b, 1)) {
        if (b->bad || ++prefix > 13u)return -1;
      }
      unsigned code2 = prefix + 2u;
      level = code2 & 1u ? -(int)((code2 + 1u) / 2u) : (int)((code2 + 2u) / 2u);
    }
    if (type && cats_h264__get(b, 1) != 1u)return -1;
    if (b->bad)return -1;
    levels[i] = level;
    nz[(size_t)y * stride + x] = (uint8_t)(level != 0);
  }
  return 0;
}
static inline void cats_h264__add_dc1374(uint8_t *dst, unsigned fw, unsigned bx, unsigned by, const int levels[16])
{
  for (unsigned i = 0; i < 16; i++) {
    int d = cats_h264__dc_delta1374(levels[i]);
    unsigned xx = bx * 16u+cats_h264__dc_x1374(i) * 4u, yy = by * 16u+cats_h264__dc_y1374(i) * 4u;
    for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
        size_t k = (size_t)(yy + y) * fw + xx + x;
        dst[k] = (uint8_t)cats_h264__clip1374((int)dst[k] + d);
      }
  }
}
/* Test existing motion predictor (or zero MV), then choose one quantized
 * DC per 4x4 using exact clipped reconstruction and a hard error bound. */
static inline int cats_h264__try_dc1374(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned error, int levels[16])
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  size_t vy = (size_t)w * h;
  for (unsigned c = 1; c < 3; c++) {
    unsigned cw = w / 2, ch = h / 2;
    size_t off = vy + (c - 1u) * vy / 4;
    for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
        unsigned xx = bx * 8u+x, yy = by * 8u+y;
        int a = (int)cats_h264__sample(cur + off, cw, cw, ch, xx, yy), b = (int)cats_h264__qpel1374(ref, fw, fh, c, (int)(xx * 8u) + mv.x, (int)(yy * 8u) + mv.y);
        if ((unsigned)abs(a - b) > error)return 0;
      }
  }
  unsigned active = 0;
  for (unsigned i = 0; i < 16; i++) {
    unsigned xx = bx * 16u+cats_h264__dc_x1374(i) * 4u, yy = by * 16u+cats_h264__dc_y1374(i) * 4u;
    int src[16], pred[16], best = 0;
    unsigned cost = ~0u;
    for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
        unsigned k = y * 4u+x;
        src[k] = (int)cats_h264__sample(cur, w, w, h, xx + x, yy + y);
        pred[k] = (int)cats_h264__qpel1374(ref, fw, fh, 0, (int)((xx + x) * 4u) + mv.x, (int)((yy + y) * 4u) + mv.y);
      }
    for (int level = -8; level <= 8; level++) {
      int delta = cats_h264__dc_delta1374(level);
      unsigned sse = 0;
      for (unsigned k = 0; k < 16; k++) {
        int e = src[k] - (int)cats_h264__clip1374(pred[k] + delta);
        if ((unsigned)abs(e) > error) {
          sse = ~0u;
          break;
        }
        sse += (unsigned)(e * e);
      }
      if (sse < cost || (sse == cost && abs(level) < abs(best))) {
        cost = sse;
        best = level;
      }
    }
    if (cost == ~0u)return 0;
    levels[i] = best;
    active += (best != 0);
  }
  return active != 0u;
}
/* v1375: H.264 normative VLC tables (9-5, 9-7, 9-10); entries are
 * bit length and codeword, not decoder lookup implementation. 4x4 luma. */
static const uint8_t cats_h264__tl1375[3][68] = {
  {1, 0, 0, 0, 6, 2, 0, 0, 8, 6, 3, 0, 9, 8, 7, 5, 10, 9, 8, 6, 11, 10, 9, 7, 13, 11, 10, 8, 13, 13, 11, 9, 13, 13, 13, 10, 14, 14, 13, 11, 14, 14, 14, 13, 15, 15, 14, 14, 15, 15, 15, 14, 16, 15, 15, 15, 16, 16, 16, 15, 16, 16, 16, 16, 16, 16, 16, 16},
  {2, 0, 0, 0, 6, 2, 0, 0, 6, 5, 3, 0, 7, 6, 6, 4, 8, 6, 6, 4, 8, 7, 7, 5, 9, 8, 8, 6, 11, 9, 9, 6, 11, 11, 11, 7, 12, 11, 11, 9, 12, 12, 12, 11, 12, 12, 12, 11, 13, 13, 13, 12, 13, 13, 13, 13, 13, 14, 13, 13, 14, 14, 14, 13, 14, 14, 14, 14},
  {4, 0, 0, 0, 6, 4, 0, 0, 6, 5, 4, 0, 6, 5, 5, 4, 7, 5, 5, 4, 7, 5, 5, 4, 7, 6, 6, 4, 7, 6, 6, 4, 8, 7, 7, 5, 8, 8, 7, 6, 9, 8, 8, 7, 9, 9, 8, 8, 9, 9, 9, 8, 10, 9, 9, 9, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10}
};
static const uint8_t cats_h264__tb1375[3][68] = {
  {1, 0, 0, 0, 5, 1, 0, 0, 7, 4, 1, 0, 7, 6, 5, 3, 7, 6, 5, 3, 7, 6, 5, 4, 15, 6, 5, 4, 11, 14, 5, 4, 8, 10, 13, 4, 15, 14, 9, 4, 11, 10, 13, 12, 15, 14, 9, 12, 11, 10, 13, 8, 15, 1, 9, 12, 11, 14, 13, 8, 7, 10, 9, 12, 4, 6, 5, 8},
  {3, 0, 0, 0, 11, 2, 0, 0, 7, 7, 3, 0, 7, 10, 9, 5, 7, 6, 5, 4, 4, 6, 5, 6, 7, 6, 5, 8, 15, 6, 5, 4, 11, 14, 13, 4, 15, 10, 9, 4, 11, 14, 13, 12, 8, 10, 9, 8, 15, 14, 13, 12, 11, 10, 9, 12, 7, 11, 6, 8, 9, 8, 10, 1, 7, 6, 5, 4},
  {15, 0, 0, 0, 15, 14, 0, 0, 11, 15, 13, 0, 8, 12, 14, 12, 15, 10, 11, 11, 11, 8, 9, 10, 9, 14, 13, 9, 8, 10, 9, 8, 15, 14, 13, 13, 11, 14, 10, 12, 15, 10, 13, 12, 11, 14, 9, 12, 8, 10, 13, 8, 13, 7, 9, 12, 9, 12, 11, 10, 5, 8, 7, 6, 1, 4, 3, 2}
};
static const uint8_t cats_h264__zl1375[15][16] = {
  {1, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 9}, {3, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 6, 6, 6, 6}, {4, 3, 3, 3, 4, 4, 3, 3, 4, 5, 5, 6, 5, 6}, {5, 3, 4, 4, 3, 3, 3, 4, 3, 4, 5, 5, 5}, {4, 4, 4, 3, 3, 3, 3, 3, 4, 5, 4, 5}, {6, 5, 3, 3, 3, 3, 3, 3, 4, 3, 6}, {6, 5, 3, 3, 3, 2, 3, 4, 3, 6}, {6, 4, 5, 3, 2, 2, 3, 3, 6}, {6, 6, 4, 2, 2, 3, 2, 5}, {5, 5, 3, 2, 2, 2, 4}, {4, 4, 3, 3, 1, 3}, {4, 4, 2, 1, 3}, {3, 3, 1, 2}, {2, 2, 1}, {1, 1}
};
static const uint8_t cats_h264__zb1375[15][16] = {
  {1, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 3, 2, 1}, {7, 6, 5, 4, 3, 5, 4, 3, 2, 3, 2, 3, 2, 1, 0}, {5, 7, 6, 5, 4, 3, 4, 3, 2, 3, 2, 1, 1, 0}, {3, 7, 5, 4, 6, 5, 4, 3, 3, 2, 2, 1, 0}, {5, 4, 3, 7, 6, 5, 4, 3, 2, 1, 1, 0}, {1, 1, 7, 6, 5, 4, 3, 2, 1, 1, 0}, {1, 1, 5, 4, 3, 3, 2, 1, 1, 0}, {1, 1, 1, 3, 3, 2, 2, 1, 0}, {1, 0, 1, 3, 2, 1, 1, 1}, {1, 0, 1, 3, 2, 1, 1}, {0, 1, 1, 2, 1, 3}, {0, 1, 1, 1, 1}, {0, 1, 1, 1}, {0, 1, 1}, {0, 1}
};
static const uint8_t cats_h264__rl1375[7][16] = {{1, 1}, {1, 2, 2}, {2, 2, 2, 2}, {2, 2, 2, 3, 3}, {2, 2, 3, 3, 3, 3}, {2, 3, 3, 3, 3, 3, 3}, {3, 3, 3, 3, 3, 3, 3, 4, 5, 6, 7, 8, 9, 10, 11}};
static const uint8_t cats_h264__rb1375[7][16] = {{1, 0}, {1, 1, 0}, {3, 2, 1, 0}, {3, 2, 1, 1, 0}, {3, 2, 3, 2, 1, 0}, {3, 0, 1, 3, 2, 5, 4}, {7, 6, 5, 4, 3, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1}};
static const uint8_t cats_h264__scan1375[16] = {0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15};
static inline int cats_h264__vlc1375(cats_h264__reader *b, const uint8_t *len, const uint8_t *code, unsigned count, unsigned maxlen)
{
  unsigned v = 0;
  for (unsigned l = 1; l <= maxlen; l++) {
    v = 2u * v + cats_h264__get(b, 1);
    if (b->bad)return -1;
    for (unsigned j = 0; j < count; j++)if (len[j] == l && code[j] == v)return (int)j;
  }
  return -1;
}
/* Map level_prefix to the first representable levelCode and suffix width. */
static inline unsigned cats_h264__levelbase1375(unsigned p, unsigned s, unsigned *bits)
{
  *bits = (p == 14u && !s) ? 4u : p >= 15u ? p - 3u : s;
  return ((p < 15u ? p : 15u) << s) + ((p >= 15u && !s) ? 15u : 0u) + (p >= 16u ? (1u << (p - 3u)) - 4096u : 0u);
}
static inline unsigned cats_h264__suffix1375(unsigned s, int level)
{
  if (!s)s = 1;
  if (s < 6u && (unsigned)abs(level) > (3u << (s - 1u)))s++;
  return s;
}
/* H.264 4:2:0 chroma DC coeff_token and total_zeros tables. */
static const uint8_t cats_h264__cdl1376[20] = {2, 0, 0, 0, 6, 1, 0, 0, 6, 6, 3, 0, 6, 7, 7, 6, 6, 8, 8, 7};
static const uint8_t cats_h264__cdb1376[20] = {1, 0, 0, 0, 7, 1, 0, 0, 4, 6, 1, 0, 3, 3, 2, 5, 2, 3, 2, 0};
static const uint8_t cats_h264__czl1376[3][4] = {{1, 2, 3, 3}, {1, 2, 2}, {1, 1}};
static const uint8_t cats_h264__czb1376[3][4] = {{1, 1, 1, 0}, {1, 1, 0}, {1, 0}};
static inline void cats_h264__write_coeff1376(cats_h264__bits *b, unsigned nc, const int coeff[16], uint8_t *nz, unsigned count)
{
  unsigned pos[16], n = 0, t = 0;
  int lev[16];
  for (unsigned j = 0; j < count; j++) {
    unsigned at = count == 4u ? j : cats_h264__scan1375[j + (count == 15u)];
    if (coeff[at]) {
      pos[n] = j;
      lev[n++] = coeff[at];
    }
  }
  while (t < n && t < 3u && abs(lev[n - 1u-t]) == 1)t++;
  *nz = (uint8_t)n;
  unsigned k = 4u * n + t;
  if (count == 4u)cats_h264__put(b, cats_h264__cdl1376[k], cats_h264__cdb1376[k]);
  else if (nc == 3u)cats_h264__put(b, 6, n ? k - 4u : 3u);
  else cats_h264__put(b, cats_h264__tl1375[nc][k], cats_h264__tb1375[nc][k]);
  if (!n)return;
  for (unsigned j = 0; j < t; j++)cats_h264__put(b, 1, lev[n - 1u-j] < 0);
  unsigned s = n > 10u && t < 3u;
  for (unsigned j = t; j < n; j++) {
    int v = lev[n - 1u-j];
    unsigned code = 2u * (unsigned)abs(v) -2u+(v < 0);
    if (j == t && t < 3u)code -= 2u;
    for (unsigned p = 0; p <= 15u; p++) {
      unsigned bits, base = cats_h264__levelbase1375(p, s, &bits);
      if (code >= base && code - base < (1u << bits)) {
        cats_h264__put(b, p, 0);
        cats_h264__put(b, 1, 1);
        cats_h264__put(b, bits, code - base);
        break;
      }
      if (p == 15u)b->bad = 1;
    }
    s = cats_h264__suffix1375(s, v);
  }
  unsigned z = pos[n - 1u] + 1u-n;
  if (n < count) {
    if (count == 4u)cats_h264__put(b, cats_h264__czl1376[n - 1u][z], cats_h264__czb1376[n - 1u][z]);
    else cats_h264__put(b, cats_h264__zl1375[n - 1u][z], cats_h264__zb1375[n - 1u][z]);
  }
  for (unsigned j = n - 1u; j && z; j--) {
    unsigned r = pos[j] - pos[j - 1u] - 1u, k2 = z > 6u ? 6u : z - 1u;
    cats_h264__put(b, cats_h264__rl1375[k2][r], cats_h264__rb1375[k2][r]);
    z -= r;
  }
}
static inline int cats_h264__read_coeff1376(cats_h264__reader *b, unsigned nc, int coeff[16], uint8_t *nz, unsigned count)
{
  int k;
  if (count == 4u)k = cats_h264__vlc1375(b, cats_h264__cdl1376, cats_h264__cdb1376, 20, 8);
  else if (nc == 3u) {
    unsigned v = cats_h264__get(b, 6);
    k = v == 3u ? 0 : (int)v + 4;
  } else k = cats_h264__vlc1375(b, cats_h264__tl1375[nc], cats_h264__tb1375[nc], 68, 16);
  if (k < 0 || b->bad)return -1;
  unsigned n = (unsigned)k / 4u, t = (unsigned)k % 4u;
  if (n > count || t > n)return -1;
  memset(coeff, 0, 16 * sizeof(*coeff));
  *nz = (uint8_t)n;
  if (!n)return 0;
  int lev[16];
  for (unsigned j = 0; j < t; j++)lev[j] = cats_h264__get(b, 1) ? -1 : 1;
  unsigned s = n > 10u && t < 3u;
  for (unsigned j = t; j < n; j++) {
    unsigned p = 0;
    while (!cats_h264__get(b, 1)) {
      if (b->bad || ++p > 15u)return -1;
    }
    unsigned bits, base = cats_h264__levelbase1375(p, s, &bits), code = base;
    code += cats_h264__get(b, bits);
    if (j == t && t < 3u)code += 2u;
    if (b->bad || code > 127u)return -1;
    lev[j] = code & 1u ? -(int)((code + 1u) / 2u) : (int)((code + 2u) / 2u);
    s = cats_h264__suffix1375(s, lev[j]);
  }
  int z = n == count ? 0 : count == 4u ? cats_h264__vlc1375(b, cats_h264__czl1376[n - 1u], cats_h264__czb1376[n - 1u], 5u-n, 3) : cats_h264__vlc1375(b, cats_h264__zl1375[n - 1u], cats_h264__zb1375[n - 1u], count + 1u-n, 9);
  if (z < 0)return -1;
  int p = (int)n + z - 1;
  for (unsigned j = 0; j < n; j++) {
    if (p < 0 || p >= (int)count)return -1;
    coeff[count == 4u ? (unsigned)p : cats_h264__scan1375[p + (count == 15u)]] = lev[j];
    if (j + 1u < n) {
      int r = 0;
      if (z) {
        unsigned row = z > 6 ? 6u : (unsigned)z - 1u;
        r = cats_h264__vlc1375(b, cats_h264__rl1375[row], cats_h264__rb1375[row], (unsigned)z + 1u, 11);
        if (r < 0 || r > z)return -1;
        z -= r;
      }
      p -= r + 1;
    }
  }
  return b->bad ? -1 : 0;
}
static inline void cats_h264__write4x4_1375(cats_h264__bits *b, unsigned nc, const int coeff[16], uint8_t *nz)
{
  cats_h264__write_coeff1376(b, nc, coeff, nz, 16);
}
static inline int cats_h264__read4x4_1375(cats_h264__reader *b, unsigned nc, int coeff[16], uint8_t *nz)
{
  return cats_h264__read_coeff1376(b, nc, coeff, nz, 16);
}
/* QP26, default scaling matrix: dequant factors 13/16/20 times 16. */
static inline int cats_h264__dq1375(unsigned i)
{
  return ((i & 1u) + ((i >> 2u) & 1u) == 0u ? 13 : ((i & 1u) && ((i >> 2u) & 1u)) ? 20 : 16) * 16;
}
/* Conservative bound on the sum of absolute dequantized coefficients:
 * keeps every inverse-transform intermediate in signed 16-bit range,
 * including final rounding. Unsupported extreme blocks are never emitted. */
static inline int cats_h264__safe1375(const int c[16])
{
  unsigned sum = 0;
  for (unsigned j = 0; j < 16; j++)sum += (unsigned)abs(c[j]) * (unsigned)cats_h264__dq1375(j);
  return sum <= 32735u;
}
static inline void cats_h264__inv1d1375(const int a[4], int r[4])
{
  int x = a[0] + a[2], y = a[0] - a[2], z = cats_h264__floor_shift(a[1], 1) - a[3], w = a[1] + cats_h264__floor_shift(a[3], 1);
  r[0] = x + w;
  r[1] = y + z;
  r[2] = y - z;
  r[3] = x - w;
}
static inline void cats_h264__inverse_raw1376(const int c[16], int r[16])
{
  int tmp[16];
  for (unsigned y = 0; y < 4; y++) {
    int a[4];
    for (unsigned x = 0; x < 4; x++)a[x] = c[y * 4 + x];
    cats_h264__inv1d1375(a, tmp + y * 4);
  }
  for (unsigned x = 0; x < 4; x++) {
    int a[4], v[4];
    for (unsigned y = 0; y < 4; y++)a[y] = tmp[y * 4 + x];
    cats_h264__inv1d1375(a, v);
    for (unsigned y = 0; y < 4; y++)r[y * 4 + x] = cats_h264__floor_shift(v[y] + 32, 6);
  }
}
static inline void cats_h264__inverse1375(const int c[16], int r[16])
{
  int d[16];
  for (unsigned i = 0; i < 16; i++)d[i] = c[i] * cats_h264__dq1375(i);
  cats_h264__inverse_raw1376(d, r);
}
/* Inter coded_block_pattern, luma-only subset of table 9-4. */
static const uint8_t cats_h264__cbpcode1375[16] = {0, 2, 3, 7, 4, 8, 17, 13, 5, 18, 9, 14, 10, 15, 16, 11};
static inline unsigned cats_h264__mask1375(const int c[256])
{
  unsigned m = 0;
  for (unsigned i = 0; i < 256; i++)if (c[i])m |= 1u << (i / 64u);
  return m;
}
static inline int cats_h264__cbpmask1375(unsigned code)
{
  for (unsigned m = 0; m < 16; m++)if (cats_h264__cbpcode1375[m] == code)return (int)m;
  return -1;
}
static inline void cats_h264__write_mb1375(cats_h264__bits *b, uint8_t *nz, unsigned stride, unsigned bx, unsigned by, const int levels[256], unsigned mask)
{
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4u+cats_h264__dc_x1374(i), y = by * 4u+cats_h264__dc_y1374(i);
    uint8_t *n = nz + (size_t)y * stride + x;
    if (mask & (1u << (i / 4u)))cats_h264__write4x4_1375(b, cats_h264__nc1374(nz, stride, x, y), levels + i * 16, n);
    else *n = 0;
  }
}
static inline int cats_h264__read_mb1375(cats_h264__reader *b, uint8_t *nz, unsigned stride, unsigned bx, unsigned by, int levels[256], unsigned mask)
{
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4u+cats_h264__dc_x1374(i), y = by * 4u+cats_h264__dc_y1374(i);
    uint8_t *n = nz + (size_t)y * stride + x;
    if (mask & (1u << (i / 4u))) {
      if (cats_h264__read4x4_1375(b, cats_h264__nc1374(nz, stride, x, y), levels + i * 16, n) || !cats_h264__safe1375(levels + i * 16))return -1;
    } else {
      *n = 0;
      memset(levels + i * 16, 0, 16 * sizeof(int));
    }
  }
  return 0;
}
static inline void cats_h264__add_mb1375(uint8_t *dst, unsigned fw, unsigned bx, unsigned by, const int levels[256])
{
  for (unsigned i = 0; i < 16; i++) {
    unsigned xx = bx * 16u+cats_h264__dc_x1374(i) * 4u, yy = by * 16u+cats_h264__dc_y1374(i) * 4u;
    int r[16];
    cats_h264__inverse1375(levels + 16 * i, r);
    for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
        size_t k = (size_t)(yy + y) * fw + xx + x;
        dst[k] = (uint8_t)cats_h264__clip1374((int)dst[k] + r[y * 4 + x]);
      }
  }
}
/* Squared error plus hard-bound violation penalty; exact inverse transform. */
static inline unsigned cats_h264__cost1375(const int src[16], const int pred[16], const int c[16], unsigned bound, unsigned *peak)
{
  int r[16];
  unsigned cost = 0, m = 0;
  cats_h264__inverse1375(c, r);
  for (unsigned k = 0; k < 16; k++) {
    unsigned e = (unsigned)abs(src[k] - (int)cats_h264__clip1374(pred[k] + r[k]));
    if (e > m)m = e;
    cost += e * e + (e > bound ? 4096u * (e - bound) : 0u);
  }
  *peak = m;
  return cost;
}
static inline int cats_h264__quant1375(const int src[16], const int pred[16], unsigned error, int c[16])
{
  static const int basis[4][4] = {{2, 2, 2, 2}, {2, 1, -1, -2}, {2, -2, -2, 2}, {1, -2, 2, -1}};
  static const int norm[4] = {16, 10, 16, 10};
  for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
      int dot = 0;
      for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)dot += (src[j * 4 + i] - pred[j * 4 + i]) * basis[x][i] * basis[y][j];
      int den = norm[x] * norm[y] * cats_h264__dq1375(y * 4 + x);
      int v = (abs(dot) * 256 + den / 2) / den;
      if (v > 64)v = 64;
      c[y * 4 + x] = dot < 0 ? -v : v;
    }
  unsigned peak, best = cats_h264__cost1375(src, pred, c, error, &peak);
  for (unsigned pass = 0; pass < 3u && peak > error; pass++) {
    unsigned changed = 0;
    for (unsigned j = 0; j < 16; j++) {
      int orig = c[j], choice = orig;
      unsigned bestpeak = peak;
      for (int d = -1; d <= 1; d += 2) {
        if (abs(orig + d) > 64)continue;
        c[j] = orig + d;
        unsigned m, cost = cats_h264__cost1375(src, pred, c, error, &m);
        if (cost < best) {
          best = cost;
          choice = c[j];
          bestpeak = m;
        }
      }
      c[j] = choice;
      peak = bestpeak;
      changed += (choice != orig);
    }
    if (!changed)break;
  }
  return peak <= error && cats_h264__safe1375(c);
}
static inline int cats_h264__try_luma1376(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned error, int levels[256])
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  for (unsigned i = 0; i < 16; i++) {
    unsigned xx = bx * 16u+cats_h264__dc_x1374(i) * 4u, yy = by * 16u+cats_h264__dc_y1374(i) * 4u;
    int src[16], pred[16];
    for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
        unsigned k = y * 4u+x;
        src[k] = (int)cats_h264__sample(cur, w, w, h, xx + x, yy + y);
        pred[k] = (int)cats_h264__qpel1374(ref, fw, fh, 0, (int)((xx + x) * 4u) + mv.x, (int)((yy + y) * 4u) + mv.y);
      }
    if (!cats_h264__quant1375(src, pred, error, levels + 16 * i))return 0;
  }
  return 1;
}
static inline int cats_h264__try_ac1375(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned error, int levels[256])
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  size_t vy = (size_t)w * h;
  for (unsigned c = 1; c < 3; c++) {
    unsigned cw = w / 2, ch = h / 2;
    size_t off = vy + (c - 1u) * vy / 4;
    for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
        unsigned xx = bx * 8u+x, yy = by * 8u+y;
        int a = (int)cats_h264__sample(cur + off, cw, cw, ch, xx, yy), b = (int)cats_h264__qpel1374(ref, fw, fh, c, (int)(xx * 8u) + mv.x, (int)(yy * 8u) + mv.y);
        if ((unsigned)abs(a - b) > error)return 0;
      }
  }
  return cats_h264__try_luma1376(cur, ref, w, h, bx, by, mv, error, levels) && cats_h264__mask1375(levels);
}

/* Chroma residual: two 2x2 DC Hadamard blocks and eight 15-coefficient AC blocks. */
typedef struct cats_h264__chroma1376 {
  int dc[2][16], ac[2][4][16];
} cats_h264__chroma1376;
static const uint8_t cats_h264__cbp1376[48] = {0, 16, 1, 2, 4, 8, 32, 3, 5, 10, 12, 15, 47, 7, 11, 13, 14, 6, 9, 31, 35, 37, 42, 44, 33, 34, 36, 40, 39, 43, 45, 46, 17, 18, 20, 24, 19, 21, 26, 28, 23, 27, 29, 30, 22, 25, 38, 41};
static inline unsigned cats_h264__cbpenc1376(unsigned mask)
{
  for (unsigned i = 0; i < 48; i++)if (cats_h264__cbp1376[i] == mask)return i;
  return 48;
}
static inline void cats_h264__had1376(const int a[4], int d[4])
{
  d[0] = a[0] + a[1] + a[2] + a[3];
  d[1] = a[0] - a[1] + a[2] - a[3];
  d[2] = a[0] + a[1] - a[2] - a[3];
  d[3] = a[0] - a[1] - a[2] + a[3];
}
static inline int cats_h264__chroma_inv1376(const int dc[16], const int ac[16], unsigned i, int r[16])
{
  int h[4], d[16];
  cats_h264__had1376(dc, h);
  d[0] = h[i] * 104;
  unsigned sum = (unsigned)abs(d[0]);
  for (unsigned k = 1; k < 16; k++) {
    d[k] = ac[k] * cats_h264__dq1375(k);
    sum += (unsigned)abs(d[k]);
  }
  if (sum > 32735u)return -1;
  cats_h264__inverse_raw1376(d, r);
  return 0;
}
static inline unsigned cats_h264__cmask1376(const cats_h264__chroma1376 *c)
{
  unsigned mask = 0;
  for (unsigned p = 0; p < 2; p++) {
    for (unsigned k = 0; k < 4; k++)if (c->dc[p][k])mask |= 16u;
    for (unsigned i = 0; i < 4; i++)for (unsigned k = 1; k < 16; k++)if (c->ac[p][i][k])return 32u;
  }
  return mask;
}
static inline void cats_h264__cnz1376(uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, unsigned v)
{
  for (unsigned p = 0; p < 2; p++) {
    uint8_t *z = nz + (size_t)mw * mh * (16u+4u * p);
    for (unsigned y = 0; y < 2; y++)memset(z + (size_t)(by * 2u+y) * mw * 2u+bx * 2u, (int)v, 2);
  }
}
static inline void cats_h264__write_chroma1376(cats_h264__bits *b, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, const cats_h264__chroma1376 *c, unsigned mask)
{
  uint8_t dummy;
  if (mask >= 16u)for (unsigned p = 0; p < 2; p++)cats_h264__write_coeff1376(b, 0, c->dc[p], &dummy, 4);
  if (mask >= 32u) {
    for (unsigned p = 0; p < 2; p++) {
      uint8_t *z = nz + (size_t)mw * mh * (16u+4u * p);
      for (unsigned i = 0; i < 4; i++) {
        unsigned x = bx * 2u+(i & 1u), y = by * 2u+i / 2u;
        cats_h264__write_coeff1376(b, cats_h264__nc1374(z, mw * 2u, x, y), c->ac[p][i], z + (size_t)y * mw * 2u+x, 15);
      }
    }
  } else cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
}
static inline int cats_h264__read_chroma1376(cats_h264__reader *b, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, cats_h264__chroma1376 *c, unsigned mask)
{
  uint8_t dummy;
  memset(c, 0, sizeof(*c));
  if (mask >= 16u)for (unsigned p = 0; p < 2; p++)if (cats_h264__read_coeff1376(b, 0, c->dc[p], &dummy, 4))return -1;
  if (mask >= 32u) {
    for (unsigned p = 0; p < 2; p++) {
      uint8_t *z = nz + (size_t)mw * mh * (16u+4u * p);
      for (unsigned i = 0; i < 4; i++) {
        unsigned x = bx * 2u+(i & 1u), y = by * 2u+i / 2u;
        if (cats_h264__read_coeff1376(b, cats_h264__nc1374(z, mw * 2u, x, y), c->ac[p][i], z + (size_t)y * mw * 2u+x, 15))return -1;
      }
    }
  } else cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
  return 0;
}
static inline int cats_h264__add_chroma1376(uint8_t *dst, unsigned fw, unsigned fh, unsigned bx, unsigned by, const cats_h264__chroma1376 *c)
{
  size_t fy = (size_t)fw * fh;
  for (unsigned p = 0; p < 2; p++)for (unsigned i = 0; i < 4; i++) {
      int r[16];
      if (cats_h264__chroma_inv1376(c->dc[p], c->ac[p][i], i, r))return -1;
      unsigned xx = bx * 8u+(i & 1u) * 4u, yy = by * 8u+(i / 2u) * 4u;
      for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
          size_t k = fy + p * fy / 4u+(size_t)(yy + y) * (fw / 2u) + xx + x;
          dst[k] = (uint8_t)cats_h264__clip1374(dst[k] + r[y * 4 + x]);
        }
    }
  return 0;
}
static inline unsigned cats_h264__ccost1376(const int src[4][16], const int pred[4][16], const int dc[16], const int ac[4][16], unsigned bound, unsigned *peak)
{
  unsigned cost = 0;
  *peak = 0;
  for (unsigned i = 0; i < 4; i++) {
    int r[16];
    if (cats_h264__chroma_inv1376(dc, ac[i], i, r)) {
      *peak = 256;
      return ~0u;
    }
    for (unsigned k = 0; k < 16; k++) {
      unsigned e = (unsigned)abs(src[i][k] - (int)cats_h264__clip1374(pred[i][k] + r[k]));
      if (e > *peak) * peak = e;
      cost += e * e + (e > bound ? 4096u * (e - bound) : 0u);
    }
  }
  return cost;
}
static inline int cats_h264__try_chroma1376(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned err, cats_h264__chroma1376 *c)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, cw = w / 2u, ch = h / 2u;
  size_t vy = (size_t)w * h;
  memset(c, 0, sizeof(*c));
  for (unsigned p = 0; p < 2; p++) {
    int src[4][16], pred[4][16], dc[4], hh[4];
    unsigned peak = 0;
    for (unsigned i = 0; i < 4; i++) {
      unsigned xx = bx * 8u+(i & 1u) * 4u, yy = by * 8u+(i / 2u) * 4u;
      for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
          unsigned k = y * 4u+x;
          src[i][k] = (int)cats_h264__sample(cur + vy + p * vy / 4u, cw, cw, ch, xx + x, yy + y);
          pred[i][k] = (int)cats_h264__qpel1374(ref, fw, fh, p + 1u, (int)((xx + x) * 8u) + mv.x, (int)((yy + y) * 8u) + mv.y);
          unsigned e = (unsigned)abs(src[i][k] - pred[i][k]);
          if (e > peak)peak = e;
        }
    }
    if (peak <= err)continue;
    for (unsigned i = 0; i < 4; i++) {
      (void)cats_h264__quant1375(src[i], pred[i], err, c->ac[p][i]);
      dc[i] = c->ac[p][i][0];
      c->ac[p][i][0] = 0;
    }
    cats_h264__had1376(dc, hh);
    for (unsigned k = 0; k < 4; k++) {
      int v = hh[k] / 2;
      c->dc[p][k] = v > 64 ? 64 : v < -64 ? -64 : v;
    }
    unsigned best = cats_h264__ccost1376(src, pred, c->dc[p], c->ac[p], err, &peak);
    for (unsigned pass = 0; pass < 4u && peak > err; pass++) {
      unsigned changed = 0;
      for (unsigned j = 0; j < 64; j++) {
        int *q = j < 4 ? &c->dc[p][j] : &c->ac[p][(j - 4) / 15][1 + (j - 4) % 15];
        int orig = *q, choice = orig;
        unsigned bp = peak;
        for (int d = -1; d <= 1; d += 2) {
          if (abs(orig + d) > 64)continue;
          *q = orig + d;
          unsigned m, cost = cats_h264__ccost1376(src, pred, c->dc[p], c->ac[p], err, &m);
          if (cost < best) {
            best = cost;
            choice = *q;
            bp = m;
          }
        }
        *q = choice;
        peak = bp;
        changed += (choice != orig);
      }
      if (!changed)break;
    }
    if (peak > err)return 0;
  }
  return 1;
}

/* v1377: standard 4x4 scaling for all 8-bit QPs, default scaling matrix.
 * qpc mapping assumes chroma_qp_index_offset == 0 (native PPS). */
static inline unsigned cats_h264__qpc1377(unsigned qp)
{
  static const uint8_t tail[22] = {29, 30, 31, 32, 32, 33, 34, 34, 35, 35, 36, 36, 37, 37, 37, 38, 38, 38, 39, 39, 39, 39};
  return qp < 30u ? qp : tail[qp - 30u];
}
static inline int cats_h264__dq1377(unsigned i, unsigned qp)
{
  static const uint8_t v[6][3] = {{10, 13, 16}, {11, 14, 18}, {13, 16, 20}, {14, 18, 23}, {16, 20, 25}, {18, 23, 29}};
  return (int)v[qp % 6u][(i & 1u) + ((i >> 2u) & 1u)] * (1 << (qp / 6u));
}
static inline int cats_h264__safe1377(const int c[16], unsigned qp)
{
  unsigned sum = 0;
  for (unsigned j = 0; j < 16; j++)sum += (unsigned)abs(c[j]) * (unsigned)cats_h264__dq1377(j, qp);
  return sum <= 32735u;
}
static inline void cats_h264__inverse1377(const int c[16], int r[16], unsigned qp)
{
  int d[16];
  for (unsigned i = 0; i < 16; i++)d[i] = c[i] * cats_h264__dq1377(i, qp);
  cats_h264__inverse_raw1376(d, r);
}
static inline int cats_h264__read_mb1377(cats_h264__reader *b, uint8_t *nz, unsigned stride, unsigned bx, unsigned by, int levels[256], unsigned mask, unsigned qp)
{
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4u+cats_h264__dc_x1374(i), y = by * 4u+cats_h264__dc_y1374(i);
    uint8_t *n = nz + (size_t)y * stride + x;
    if (mask & (1u << (i / 4u))) {
      if (cats_h264__read4x4_1375(b, cats_h264__nc1374(nz, stride, x, y), levels + i * 16, n) || !cats_h264__safe1377(levels + i * 16, qp))return -1;
    } else {
      *n = 0;
      memset(levels + i * 16, 0, 16 * sizeof(int));
    }
  }
  return 0;
}
static inline void cats_h264__add_mb1377(uint8_t *dst, unsigned fw, unsigned bx, unsigned by, const int levels[256], unsigned qp)
{
  for (unsigned i = 0; i < 16; i++) {
    unsigned xx = bx * 16u+cats_h264__dc_x1374(i) * 4u, yy = by * 16u+cats_h264__dc_y1374(i) * 4u;
    int r[16];
    cats_h264__inverse1377(levels + 16 * i, r, qp);
    for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
        size_t k = (size_t)(yy + y) * fw + xx + x;
        dst[k] = (uint8_t)cats_h264__clip1374((int)dst[k] + r[y * 4 + x]);
      }
  }
}
static inline unsigned cats_h264__cost1377(const int src[16], const int pred[16], const int c[16], unsigned bound, unsigned *peak, unsigned qp)
{
  int r[16];
  unsigned cost = 0, m = 0;
  cats_h264__inverse1377(c, r, qp);
  for (unsigned k = 0; k < 16; k++) {
    unsigned e = (unsigned)abs(src[k] - (int)cats_h264__clip1374(pred[k] + r[k]));
    if (e > m)m = e;
    cost += e * e + (e > bound ? 4096u * (e - bound) : 0u);
  }
  *peak = m;
  return cost;
}
static inline int cats_h264__quant1377(const int src[16], const int pred[16], unsigned error, int c[16], unsigned qp)
{
  static const int basis[4][4] = {{2, 2, 2, 2}, {2, 1, -1, -2}, {2, -2, -2, 2}, {1, -2, 2, -1}};
  static const int norm[4] = {16, 10, 16, 10};
  for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
      int dot = 0;
      for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)dot += (src[j * 4 + i] - pred[j * 4 + i]) * basis[x][i] * basis[y][j];
      int den = norm[x] * norm[y] * cats_h264__dq1377(y * 4 + x, qp);
      int v = (abs(dot) * 256 + den / 2) / den;
      if (v > 64)v = 64;
      c[y * 4 + x] = dot < 0 ? -v : v;
    }
  unsigned peak, best = cats_h264__cost1377(src, pred, c, error, &peak, qp);
  for (unsigned pass = 0; pass < 3u && peak > error; pass++) {
    unsigned changed = 0;
    for (unsigned j = 0; j < 16; j++) {
      int orig = c[j], choice = orig;
      unsigned bestpeak = peak;
      for (int d = -1; d <= 1; d += 2) {
        if (abs(orig + d) > 64)continue;
        c[j] = orig + d;
        unsigned m, cost = cats_h264__cost1377(src, pred, c, error, &m, qp);
        if (cost < best) {
          best = cost;
          choice = c[j];
          bestpeak = m;
        }
      }
      c[j] = choice;
      peak = bestpeak;
      changed += (choice != orig);
    }
    if (!changed)break;
  }
  return peak <= error && cats_h264__safe1377(c, qp);
}
static inline int cats_h264__try_luma1377_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned error, int levels[256], unsigned qp, const cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  for (unsigned i = 0; i < 16; i++) {
    unsigned xx = bx * 16u+cats_h264__dc_x1374(i) * 4u, yy = by * 16u+cats_h264__dc_y1374(i) * 4u;
    int src[16], pred[16];
    for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
        unsigned k = y * 4u+x;
        src[k] = (int)cats_h264__sample(cur, w, w, h, xx + x, yy + y);
        pred[k] = (int)cats_h264__qpel1374_w1486(ref, fw, fh, 0, (int)((xx + x) * 4u) + mv.x, (int)((yy + y) * 4u) + mv.y, wt);
      }
    if (!cats_h264__quant1377(src, pred, error, levels + 16 * i, qp))return 0;
  }
  return 1;
}
static inline int cats_h264__try_luma1377(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned error, int levels[256], unsigned qp)
{
  return cats_h264__try_luma1377_w1486(cur, ref, w, h, bx, by, mv, error, levels, qp, NULL);
}
static inline int cats_h264__chroma_inv1377(const int dc[16], const int ac[16], unsigned i, int r[16], unsigned qp)
{
  int h[4], d[16];
  cats_h264__had1376(dc, h);
  d[0] = cats_h264__floor_shift(h[i] * cats_h264__dq1377(0, qp), 1);
  unsigned sum = (unsigned)abs(d[0]);
  for (unsigned k = 1; k < 16; k++) {
    d[k] = ac[k] * cats_h264__dq1377(k, qp);
    sum += (unsigned)abs(d[k]);
  }
  if (sum > 32735u)return -1;
  cats_h264__inverse_raw1376(d, r);
  return 0;
}
static inline int cats_h264__add_chroma1377(uint8_t *dst, unsigned fw, unsigned fh, unsigned bx, unsigned by, const cats_h264__chroma1376 *c, unsigned qp)
{
  size_t fy = (size_t)fw * fh;
  for (unsigned p = 0; p < 2; p++)for (unsigned i = 0; i < 4; i++) {
      int r[16];
      if (cats_h264__chroma_inv1377(c->dc[p], c->ac[p][i], i, r, qp))return -1;
      unsigned xx = bx * 8u+(i & 1u) * 4u, yy = by * 8u+(i / 2u) * 4u;
      for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
          size_t k = fy + p * fy / 4u+(size_t)(yy + y) * (fw / 2u) + xx + x;
          dst[k] = (uint8_t)cats_h264__clip1374(dst[k] + r[y * 4 + x]);
        }
    }
  return 0;
}
static inline unsigned cats_h264__ccost1377(const int src[4][16], const int pred[4][16], const int dc[16], const int ac[4][16], unsigned bound, unsigned *peak, unsigned qp)
{
  unsigned cost = 0;
  *peak = 0;
  for (unsigned i = 0; i < 4; i++) {
    int r[16];
    if (cats_h264__chroma_inv1377(dc, ac[i], i, r, qp)) {
      *peak = 256;
      return ~0u;
    }
    for (unsigned k = 0; k < 16; k++) {
      unsigned e = (unsigned)abs(src[i][k] - (int)cats_h264__clip1374(pred[i][k] + r[k]));
      if (e > *peak) * peak = e;
      cost += e * e + (e > bound ? 4096u * (e - bound) : 0u);
    }
  }
  return cost;
}
static inline int cats_h264__try_chroma1377_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned err, cats_h264__chroma1376 *c, unsigned qp, const cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, cw = w / 2u, ch = h / 2u;
  size_t vy = (size_t)w * h;
  memset(c, 0, sizeof(*c));
  for (unsigned p = 0; p < 2; p++) {
    int src[4][16], pred[4][16], dc[4], hh[4];
    unsigned peak = 0;
    for (unsigned i = 0; i < 4; i++) {
      unsigned xx = bx * 8u+(i & 1u) * 4u, yy = by * 8u+(i / 2u) * 4u;
      for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
          unsigned k = y * 4u+x;
          src[i][k] = (int)cats_h264__sample(cur + vy + p * vy / 4u, cw, cw, ch, xx + x, yy + y);
          pred[i][k] = (int)cats_h264__qpel1374_w1486(ref, fw, fh, p + 1u, (int)((xx + x) * 8u) + mv.x, (int)((yy + y) * 8u) + mv.y, wt);
          unsigned e = (unsigned)abs(src[i][k] - pred[i][k]);
          if (e > peak)peak = e;
        }
    }
    if (peak <= err)continue;
    for (unsigned i = 0; i < 4; i++) {
      (void)cats_h264__quant1377(src[i], pred[i], err, c->ac[p][i], qp);
      dc[i] = c->ac[p][i][0];
      c->ac[p][i][0] = 0;
    }
    cats_h264__had1376(dc, hh);
    for (unsigned k = 0; k < 4; k++) {
      int v = hh[k] / 2;
      c->dc[p][k] = v > 64 ? 64 : v < -64 ? -64 : v;
    }
    unsigned best = cats_h264__ccost1377(src, pred, c->dc[p], c->ac[p], err, &peak, qp);
    for (unsigned pass = 0; pass < 4u && peak > err; pass++) {
      unsigned changed = 0;
      for (unsigned j = 0; j < 64; j++) {
        int *q = j < 4 ? &c->dc[p][j] : &c->ac[p][(j - 4) / 15][1 + (j - 4) % 15];
        int orig = *q, choice = orig;
        unsigned bp = peak;
        for (int d = -1; d <= 1; d += 2) {
          if (abs(orig + d) > 64)continue;
          *q = orig + d;
          unsigned m, cost = cats_h264__ccost1377(src, pred, c->dc[p], c->ac[p], err, &m, qp);
          if (cost < best) {
            best = cost;
            choice = *q;
            bp = m;
          }
        }
        *q = choice;
        peak = bp;
        changed += (choice != orig);
      }
      if (!changed)break;
    }
    if (peak > err)return 0;
  }
  return 1;
}
static inline int cats_h264__try_chroma1377(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 mv, unsigned err, cats_h264__chroma1376 *c, unsigned qp)
{
  return cats_h264__try_chroma1377_w1486(cur, ref, w, h, bx, by, mv, err, c, qp, NULL);
}

static inline void cats_h264__error1374(const uint8_t *dst, const uint8_t *src, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264_video_stats *st)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u;
  size_t fy = (size_t)fw * fh, vy = (size_t)w * h;
  for (unsigned c = 0; c < 3; c++) {
    unsigned cw = c ? w / 2 : w, ch = c ? h / 2 : h, sw = c ? fw / 2 : fw, bs = c ? 8 : 16;
    size_t d = c ? fy + (c - 1u) * fy / 4 : 0, s = c ? vy + (c - 1u) * vy / 4 : 0;
    for (unsigned y = by * bs; y < (by + 1u) * bs && y < ch; y++)for (unsigned x = bx * bs; x < (bx + 1u) * bs && x < cw; x++) {
        unsigned e = (unsigned)abs((int)dst[d + (size_t)y * sw + x] - src[s + (size_t)y * cw + x]);
        if (e > st->max_sample_error)st->max_sample_error = e;
      }
  }
}
static inline int cats_h264__append1373(uint8_t **p, size_t *n, size_t *cap, const uint8_t *src, size_t len, size_t max)
{
  if (len > SIZE_MAX - *n || (max && len > max - *n))return -2;
  size_t need = *n + len;
  if (need > *cap) {
    size_t nc = *cap ? *cap : 4096u;
    if (nc > SIZE_MAX / 2u)nc = need;
    else if (nc < need) {
      nc *= 2u;
      if (nc < need)nc = need;
    }
    if (max && nc > max)nc = max;
    uint8_t *q = (uint8_t*)realloc(*p, nc);
    if (!q)return -2;
    *p = q;
    *cap = nc;
  }
  memcpy(*p + *n, src, len);
  *n = need;
  return 0;
}

/* v1378: I_NxN with all Intra4x4 DC modes, chroma DC prediction, full
 * luma/chroma CAVLC. No external codec. PCM fallback is exact. */
static const uint8_t cats_h264__icbp1378[48] = {47, 31, 15, 0, 23, 27, 29, 30, 7, 11, 13, 14, 39, 43, 45, 46, 16, 3, 5, 10, 12, 19, 21, 26, 28, 35, 37, 42, 44, 1, 2, 4, 8, 17, 18, 20, 24, 6, 9, 22, 25, 32, 33, 34, 36, 40, 38, 41};
static inline void cats_h264__nz_i1378(uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, unsigned v)
{
  cats_h264__nzmb1374(nz, mw * 4u, bx, by, v);
  cats_h264__cnz1376(nz, mw, mh, bx, by, v);
}
static inline int cats_h264__i4dc1378(const uint8_t *p, unsigned stride, unsigned x, unsigned y)
{
  unsigned sum = 0, n = 0;
  if (x) {
    for (unsigned k = 0; k < 4; k++)sum += p[(size_t)(y + k) * stride + x - 1u];
    n += 4;
  }
  if (y) {
    for (unsigned k = 0; k < 4; k++)sum += p[(size_t)(y - 1u) * stride + x + k];
    n += 4;
  }
  return n ? (int)((sum + n / 2u) / n) : 128;
}
static inline void cats_h264__i4recon1378(uint8_t *p, unsigned fw, unsigned x, unsigned y, const int c[16], unsigned qp)
{
  int dc = cats_h264__i4dc1378(p, fw, x, y), r[16];
  cats_h264__inverse1377(c, r, qp);
  for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)p[(size_t)(y + j) * fw + x + i] = (uint8_t)cats_h264__clip1374(dc + r[j * 4u+i]);
}
static inline void cats_h264__icpred1378(uint8_t *p, unsigned fw, unsigned fh, unsigned bx, unsigned by)
{
  size_t fy = (size_t)fw * fh;
  for (unsigned c = 0; c < 2; c++) {
    uint8_t *q = p + fy + c * fy / 4u, dc[4];
    unsigned sw = fw / 2u;
    cats_h264__dc_predict(q, sw, sw, fh / 2u, bx, by, 1u, dc);
    for (unsigned j = 0; j < 8; j++)for (unsigned i = 0; i < 8; i++)q[(size_t)(by * 8u+j) * sw + bx * 8u+i] = dc[(j / 4u) * 2u+i / 4u];
  }
}
/* v1379 directional intra prediction, single raster-order slice. */
static inline unsigned cats_h264__mpm1379(const uint8_t *m, unsigned stride, unsigned x, unsigned y)
{
  if (!x || !y)return 2;
  unsigned a = m[(size_t)y * stride + x - 1], b = m[(size_t)(y - 1) * stride + x];
  return a < b ? a : b;
}
static inline int cats_h264__i4pred1379(const uint8_t *p, unsigned fw, unsigned x, unsigned y, unsigned i, unsigned mode, int v[16])
{
  if (mode > 8 || ((mode == 0 || mode == 3 || mode == 7) && !y) || ((mode == 1 || mode == 8) && !x) || ((mode == 4 || mode == 5 || mode == 6) && (!x || !y)))return 0;
  int t[8] = {0}, l[8] = {0}, r[9] = {0}, tl = 0;
  if (y) {
    for (unsigned k = 0; k < 4; k++)t[k] = p[(size_t)(y - 1) * fw + x + k];
    int ar = x + 4 < fw && (!(y & 15u) || (i != 3 && i != 7 && i != 11 && i != 13 && i != 15));
    for (unsigned k = 4; k < 8; k++)t[k] = ar ? p[(size_t)(y - 1) * fw + x + k] : t[3];
  }
  if (x)for (unsigned k = 0; k < 8; k++)l[k] = p[(size_t)(y + (k < 4 ? k : 3)) * fw + x - 1];
  if (x && y)tl = p[(size_t)(y - 1) * fw + x - 1];
  for (unsigned k = 0; k < 4; k++) {
    r[5 + k] = mode == 6 ? l[k] : t[k];
    r[3 - k] = mode == 6 ? t[k] : l[k];
  }
  r[4] = tl;
  for (int j = 0; j < 4; j++)for (int k = 0; k < 4; k++) {
      int a = k, b = j, z, q;
      switch (mode) {
      case 0:
        q = t[k];
        break;
      case 1:
        q = l[j];
        break;
      case 2:
        q = cats_h264__i4dc1378(p, fw, x, y);
        break;
      case 3:
        z = k + j;
        q = (t[z] + 2 * t[z + 1] + t[z + 2 < 8 ? z + 2 : 7] + 2) / 4;
        break;
      case 4:
        z = 4 + k - j;
        q = (r[z - 1] + 2 * r[z] + r[z + 1] + 2) / 4;
        break;
      case 6:
        a = j;
        b = k; /* fall through */
      case 5:
        z = 2 * a - b;
        if (z >= 0 && !(z & 1)) {
          z = 4 + z / 2;
          q = (r[z] + r[z + 1] + 1) / 2;
        } else {
          z = z >= 0 ? 4 + (z + 1) / 2 : z == -1 ? 4 : 5 + z;
          q = (r[z - 1] + 2 * r[z] + r[z + 1] + 2) / 4;
        }
        break;
      case 7:
        z = 2 * k + j;
        q = z & 1 ? (t[z / 2] + 2 * t[z / 2 + 1] + t[z / 2 + 2] + 2) / 4 : (t[z / 2] + t[z / 2 + 1] + 1) / 2;
        break;
      default:
        z = 2 * j + k;
        q = z & 1 ? (l[z / 2] + 2 * l[z / 2 + 1] + l[z / 2 + 2] + 2) / 4 : (l[z / 2] + l[z / 2 + 1] + 1) / 2;
        break;
      }
      v[j * 4 + k] = q;
    }
  return 1;
}
static inline void cats_h264__i4put1379(uint8_t *p, unsigned fw, unsigned x, unsigned y, const int pred[16], const int c[16], unsigned qp)
{
  int r[16];
  cats_h264__inverse1377(c, r, qp);
  for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)p[(size_t)(y + j) * fw + x + i] = (uint8_t)cats_h264__clip1374(pred[j * 4 + i] + r[j * 4 + i]);
}
static inline int cats_h264__cpred1379(uint8_t *p, unsigned fw, unsigned fh, unsigned bx, unsigned by, unsigned mode)
{
  if (mode > 3 || (mode == 1 && !bx) || (mode == 2 && !by) || (mode == 3 && (!bx || !by)))return 0;
  if (!mode) {
    cats_h264__icpred1378(p, fw, fh, bx, by);
    return 1;
  }
  size_t fy = (size_t)fw * fh;
  unsigned sw = fw / 2u;
  for (unsigned c = 0; c < 2; c++) {
    uint8_t *q = p + fy + c * fy / 4u;
    int a[3] = {0};
    if (mode == 3)cats_h264__plane_params(q, sw, sw, fh / 2u, bx, by, 8, a);
    for (unsigned j = 0; j < 8; j++)for (unsigned i = 0; i < 8; i++)q[(size_t)(by * 8u+j) * sw + bx * 8u+i] = (uint8_t)(mode == 3 ? cats_h264__plane_sample(a, 8, i, j) : cats_h264__direction_sample(q, sw, sw, fh / 2u, bx, by, 8, i, j, mode == 2));
  }
  return 1;
}
static inline int cats_h264__read_i4_1378(cats_h264__reader *b, uint8_t *p, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, unsigned *qp)
{
  uint8_t *m = nz + (size_t)mw * mh * 24u;
  unsigned stride = mw * 4u;
  unsigned modes[16];
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4u+cats_h264__dc_x1374(i), y = by * 4u+cats_h264__dc_y1374(i), mp = cats_h264__mpm1379(m, stride, x, y);
    unsigned mode = mp;
    if (!cats_h264__get(b, 1)) {
      mode = cats_h264__get(b, 3);
      if (mode >= mp)mode++;
    }
    m[(size_t)y * stride + x] = (uint8_t)mode;
    modes[i] = mode;
  }
  unsigned cm = cats_h264__read_ue(b);
  if (cm > 3)return -1;
  unsigned cb = cats_h264__read_ue(b);
  if (cb >= 48u || b->bad)return -1;
  unsigned mask = cats_h264__icbp1378[cb];
  if (mask) {
    unsigned d = cats_h264__read_ue(b);
    if (d > 52u)return -1;
    int delta = d & 1u ? (int)((d + 1u) / 2u) : -(int)(d / 2u);
    if (delta < -26 || delta > 25)return -1;
    *qp = (unsigned)((int) * qp + delta + 52) % 52u;
  }
  int levels[256];
  cats_h264__chroma1376 ch;
  if (cats_h264__read_mb1377(b, nz, mw * 4u, bx, by, levels, mask & 15u, *qp) || cats_h264__read_chroma1376(b, nz, mw, mh, bx, by, &ch, mask & 48u))return -1;
  unsigned fw = mw * 16u, fh = mh * 16u;
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 16u+cats_h264__dc_x1374(i) * 4u, y = by * 16u+cats_h264__dc_y1374(i) * 4u;
    int pred[16];
    if (!cats_h264__i4pred1379(p, fw, x, y, i, modes[i], pred))return -1;
    cats_h264__i4put1379(p, fw, x, y, pred, levels + 16u * i, *qp);
  }
  if (!cats_h264__cpred1379(p, fw, fh, bx, by, cm))return -1;
  return cats_h264__add_chroma1377(p, fw, fh, bx, by, &ch, cats_h264__qpc1377(*qp));
}
static inline int cats_h264__try_i4_1378(cats_h264__bits *b, uint8_t *p, uint8_t *nz, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, mw = fw / 16u, mh = fh / 16u;
  int levels[256];
  cats_h264__chroma1376 ch;
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 16u+cats_h264__dc_x1374(i) * 4u, y = by * 16u+cats_h264__dc_y1374(i) * 4u;
    int pred[16], src[16], dc = cats_h264__i4dc1378(p, fw, x, y);
    for (unsigned j = 0; j < 16; j++) {
      pred[j] = dc;
      src[j] = (int)cats_h264__sample(cur, w, w, h, x + j % 4u, y + j / 4u);
    }
    if (!cats_h264__quant1377(src, pred, err, levels + 16u * i, qp))return 0;
    cats_h264__i4recon1378(p, fw, x, y, levels + 16u * i, qp);
  }
  cats_h264__icpred1378(p, fw, fh, bx, by);
  cats_h264__mv1373 zero = {0, 0, 0};
  if (!cats_h264__try_chroma1377(cur, p, w, h, bx, by, zero, err, &ch, cats_h264__qpc1377(qp)))return 0;
  unsigned mask = cats_h264__mask1375(levels) | cats_h264__cmask1376(&ch), cb = 0;
  while (cb < 48u && cats_h264__icbp1378[cb] != mask)cb++;
  if (cb == 48u)return 0;
  uint8_t tmp[512];
  cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
  cats_h264__ue(&t, 0);
  cats_h264__put(&t, 16, 65535u);
  cats_h264__ue(&t, 0);
  cats_h264__ue(&t, cb);
  if (mask)cats_h264__ue(&t, 0);
  cats_h264__write_mb1375(&t, nz, mw * 4u, bx, by, levels, mask & 15u);
  cats_h264__write_chroma1376(&t, nz, mw, mh, bx, by, &ch, mask & 48u);
  if (t.bad || t.pos >= 3000u || cats_h264__add_chroma1377(p, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))return 0;
  for (size_t k = 0; k < t.pos; k++)cats_h264__put(b, 1, (tmp[k / 8u] >> (7u-(k & 7u))) & 1u);
  return 1;
}
static inline int cats_h264__try_i4_1379(cats_h264__bits *b, uint8_t *p, uint8_t *nz, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, mw = fw / 16u, mh = fh / 16u;
  int levels[256];
  cats_h264__chroma1376 ch;
  uint8_t *m = nz + (size_t)mw * mh * 24u;
  unsigned stride = mw * 4u, modes[16], mpms[16];
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 16u+cats_h264__dc_x1374(i) * 4u, y = by * 16u+cats_h264__dc_y1374(i) * 4u, mp = cats_h264__mpm1379(m, stride, x / 4, y / 4);
    int src[16], bestpred[16];
    unsigned best = ~0u, choice = 2;
    for (unsigned j = 0; j < 16; j++)src[j] = (int)cats_h264__sample(cur, w, w, h, x + j % 4u, y + j / 4u);
    for (unsigned k = 0; k < 9u; k++) {
      unsigned mode = k ? k <= 2 ? k - 1 : k : 2;
      int pred[16], c[16];
      if (!cats_h264__i4pred1379(p, fw, x, y, i, mode, pred) || !cats_h264__quant1377(src, pred, err, c, qp))continue;
      uint8_t tmp[256], nn;
      cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
      cats_h264__write4x4_1375(&t, 0, c, &nn);
      unsigned peak, dist = cats_h264__cost1377(src, pred, c, err, &peak, qp);
      unsigned score = (unsigned)(t.pos + (mode == mp ? 1 : 4)) * 256u+dist;
      if (!t.bad && score < best) {
        best = score;
        choice = mode;
        memcpy(levels + 16 * i, c, sizeof(c));
        memcpy(bestpred, pred, sizeof(pred));
      }
    }
    if (best == ~0u)return 0;
    modes[i] = choice;
    mpms[i] = mp;
    m[(size_t)(y / 4)*stride + x / 4] = (uint8_t)choice;
    cats_h264__i4put1379(p, fw, x, y, bestpred, levels + 16 * i, qp);
  }
  unsigned cm = 0, best = ~0u;
  cats_h264__mv1373 zero = {0, 0, 0};
  for (unsigned mode = 0; mode < 4u; mode++) {
    cats_h264__chroma1376 cc;
    if (!cats_h264__cpred1379(p, fw, fh, bx, by, mode) || !cats_h264__try_chroma1377(cur, p, w, h, bx, by, zero, err, &cc, cats_h264__qpc1377(qp)))continue;
    unsigned score = mode ? 3 : 1;
    for (unsigned c = 0; c < 2; c++) {
      for (unsigned j = 0; j < 4; j++)score += (unsigned)abs(cc.dc[c][j]) * 2u;
      for (unsigned i = 0; i < 4; i++)for (unsigned j = 1; j < 16; j++)score += (unsigned)abs(cc.ac[c][i][j]) * 2u;
    }
    if (score < best) {
      best = score;
      cm = mode;
      ch = cc;
    }
  }
  if (best == ~0u || !cats_h264__cpred1379(p, fw, fh, bx, by, cm))return 0;
  unsigned mask = cats_h264__mask1375(levels) | cats_h264__cmask1376(&ch), cb = 0;
  while (cb < 48u && cats_h264__icbp1378[cb] != mask)cb++;
  if (cb == 48u)return 0;
  uint8_t tmp[512];
  cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
  cats_h264__ue(&t, 0);
  for (unsigned i = 0; i < 16; i++) {
    unsigned mode = modes[i], mp = mpms[i];
    cats_h264__put(&t, 1, mode == mp);
    if (mode != mp)cats_h264__put(&t, 3, mode - (mode > mp));
  }
  cats_h264__ue(&t, cm);
  cats_h264__ue(&t, cb);
  if (mask)cats_h264__ue(&t, 0);
  cats_h264__write_mb1375(&t, nz, mw * 4u, bx, by, levels, mask & 15u);
  cats_h264__write_chroma1376(&t, nz, mw, mh, bx, by, &ch, mask & 48u);
  if (t.bad || t.pos >= 3000u || cats_h264__add_chroma1377(p, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))return 0;
  for (size_t k = 0; k < t.pos; k++)cats_h264__put(b, 1, (tmp[k / 8u] >> (7u-(k & 7u))) & 1u);
  return 1;
}
/* v1380: I16x16 Hadamard DC + 15-position AC, mixed with I4x4. */
static inline void cats_h264__had16_1380(const int a[16], int d[16])
{
  int t[16];
  for (unsigned y = 0; y < 4; y++) {
    const int *p = a + 4 * y;
    int s = p[0] + p[3], u = p[1] + p[2], v = p[1] - p[2], w = p[0] - p[3];
    t[4 * y] = s + u;
    t[4 * y + 1] = w + v;
    t[4 * y + 2] = s - u;
    t[4 * y + 3] = w - v;
  }
  for (unsigned x = 0; x < 4; x++) {
    int s = t[x] + t[12 + x], u = t[4 + x] + t[8 + x], v = t[4 + x] - t[8 + x], w = t[x] - t[12 + x];
    d[x] = s + u;
    d[4 + x] = w + v;
    d[8 + x] = s - u;
    d[12 + x] = w - v;
  }
}
static inline int cats_h264__i16pred1380(uint8_t *p, unsigned fw, unsigned fh, unsigned bx, unsigned by, unsigned ym)
{
  if (ym > 3u || (ym == 0 && !by) || (ym == 1 && !bx) || (ym == 3 && (!bx || !by)))return 0;
  uint8_t dc[4];
  int a[3] = {0};
  cats_h264__dc_predict(p, fw, fw, fh, bx, by, 0, dc);
  if (ym == 3)cats_h264__plane_params(p, fw, fw, fh, bx, by, 16, a);
  for (unsigned y = 0; y < 16; y++)for (unsigned x = 0; x < 16; x++)p[(size_t)(by * 16 + y) * fw + bx * 16 + x] = (uint8_t)(ym == 2 ? dc[0] : ym == 3 ? cats_h264__plane_sample(a, 16, x, y) : cats_h264__direction_sample(p, fw, fw, fh, bx, by, 16, x, y, ym == 0));
  return 1;
}
static inline int cats_h264__i16inv1380(const int dc[16], const int ac[16], unsigned i, unsigned qp, int r[16])
{
  unsigned x = cats_h264__dc_x1374(i), y = cats_h264__dc_y1374(i);
  int d[16];
  d[0] = cats_h264__floor_shift(dc[y * 4 + x] * cats_h264__dq1377(0, qp) +2, 2);
  unsigned sum = (unsigned)abs(d[0]);
  for (unsigned k = 1; k < 16; k++) {
    d[k] = ac[k] * cats_h264__dq1377(k, qp);
    sum += (unsigned)abs(d[k]);
  }
  if (sum > 32735u)return -1;
  cats_h264__inverse_raw1376(d, r);
  return 0;
}
static inline int cats_h264__i16add1380(uint8_t *p, unsigned fw, unsigned bx, unsigned by, const int dc[16], const int ac[256], unsigned qp)
{
  int d[16];
  cats_h264__had16_1380(dc, d);
  for (unsigned i = 0; i < 16; i++) {
    int r[16];
    if (cats_h264__i16inv1380(d, ac + 16 * i, i, qp, r))return -1;
    unsigned x = bx * 16 + 4 * cats_h264__dc_x1374(i), y = by * 16 + 4 * cats_h264__dc_y1374(i);
    for (unsigned j = 0; j < 16; j++) {
      size_t k = (size_t)(y + j / 4) * fw + x + j % 4;
      p[k] = (uint8_t)cats_h264__clip1374(p[k] + r[j]);
    }
  }
  return 0;
}
static inline void cats_h264__i16mode1380(uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by)
{
  for (unsigned y = 0; y < 4; y++)memset(nz + (size_t)mw * mh * 24u+(size_t)(by * 4 + y) * mw * 4 + bx * 4, 2, 4);
}
static inline void cats_h264__i16write1380(cats_h264__bits *b, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, unsigned ym, unsigned cm, const int dc[16], const int ac[256], const cats_h264__chroma1376 *ch)
{
  unsigned mask = cats_h264__cmask1376(ch), has = cats_h264__mask1375(ac) != 0, stride = mw * 4;
  uint8_t dummy;
  cats_h264__ue(b, 1 + ym + 4 * (mask / 16) +12 * has);
  cats_h264__ue(b, cm);
  cats_h264__ue(b, 0);
  cats_h264__write_coeff1376(b, cats_h264__nc1374(nz, stride, bx * 4, by * 4), dc, &dummy, 16);
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4 + cats_h264__dc_x1374(i), y = by * 4 + cats_h264__dc_y1374(i);
    uint8_t *n = nz + (size_t)y * stride + x;
    if (has)cats_h264__write_coeff1376(b, cats_h264__nc1374(nz, stride, x, y), ac + 16 * i, n, 15);
    else *n = 0;
  }
  cats_h264__write_chroma1376(b, nz, mw, mh, bx, by, ch, mask);
  cats_h264__i16mode1380(nz, mw, mh, bx, by);
}
static inline int cats_h264__read_i16_1380(cats_h264__reader *b, uint8_t *p, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, unsigned *qp, unsigned type)
{
  unsigned ym = (type - 1) % 4, mask = ((type - 1) / 4 % 3) * 16, has = (type - 1) >= 12, cm = cats_h264__read_ue(b), delta = cats_h264__read_ue(b), stride = mw * 4;
  int dc[16], ac[256] = {0};
  uint8_t dummy;
  cats_h264__chroma1376 ch;
  if (b->bad || delta > 52)return -1;
  int d = delta & 1 ? (int)((delta + 1) / 2) : -(int)(delta / 2);
  if (d > 25 || d < -26)return -1;
  *qp = (unsigned)((int) * qp + d + 52) % 52;
  if (cats_h264__read_coeff1376(b, cats_h264__nc1374(nz, stride, bx * 4, by * 4), dc, &dummy, 16))return -1;
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4 + cats_h264__dc_x1374(i), y = by * 4 + cats_h264__dc_y1374(i);
    uint8_t *n = nz + (size_t)y * stride + x;
    if (has) {
      if (cats_h264__read_coeff1376(b, cats_h264__nc1374(nz, stride, x, y), ac + 16 * i, n, 15))return -1;
    } else *n = 0;
  }
  if (cats_h264__read_chroma1376(b, nz, mw, mh, bx, by, &ch, mask) || !cats_h264__i16pred1380(p, mw * 16, mh * 16, bx, by, ym) || cats_h264__i16add1380(p, mw * 16, bx, by, dc, ac, *qp) || !cats_h264__cpred1379(p, mw * 16, mh * 16, bx, by, cm) || cats_h264__add_chroma1377(p, mw * 16, mh * 16, bx, by, &ch, cats_h264__qpc1377(*qp)))return -1;
  cats_h264__i16mode1380(nz, mw, mh, bx, by);
  return 0;
}
/* Snapshot only current MB reconstruction and entropy/mode state, not the frame. */
static inline void cats_h264__mbstate1380(uint8_t *p, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, uint8_t state[424], int restore)
{
  size_t fy = (size_t)mw * mh * 256u, at = 0;
  for (unsigned c = 0; c < 3; c++) {
    unsigned bs = c ? 8 : 16, sw = mw * bs;
    size_t base = c ? fy + (c - 1) * fy / 4 : 0;
    for (unsigned y = 0; y < bs; y++) {
      uint8_t *v = p + base + (size_t)(by * bs + y) * sw + bx * bs;
      if (restore)memcpy(v, state + at, bs);
      else memcpy(state + at, v, bs);
      at += bs;
    }
  }
  for (unsigned c = 0; c < 4; c++) {
    unsigned bs = (c == 1 || c == 2) ? 2 : 4, sw = mw * bs;
    size_t base = c == 0 ? 0 : (size_t)mw * mh * (c == 1 ? 16 : c == 2 ? 20 : 24);
    for (unsigned y = 0; y < bs; y++) {
      uint8_t *v = nz + base + (size_t)(by * bs + y) * sw + bx * bs;
      if (restore)memcpy(v, state + at, bs);
      else memcpy(state + at, v, bs);
      at += bs;
    }
  }
}
static inline int cats_h264__try_i16_1380(cats_h264__bits *b, uint8_t *p, uint8_t *nz, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, mw = fw / 16, mh = fh / 16;
  size_t best = 3000;
  uint8_t saved[424], bestbits[512];
  for (unsigned ym = 0; ym < 4; ym++) {
    if (!cats_h264__i16pred1380(p, fw, fh, bx, by, ym))continue;
    int means[16], dc[16], ac[256];
    unsigned dq = (unsigned)cats_h264__dq1377(0, qp);
    for (unsigned i = 0; i < 16; i++) {
      unsigned xx = 4 * cats_h264__dc_x1374(i), yy = 4 * cats_h264__dc_y1374(i), x = bx * 16 + xx, y = by * 16 + yy;
      int src[16], pred[16], sum = 0;
      for (unsigned j = 0; j < 16; j++) {
        src[j] = (int)cats_h264__sample(cur, w, w, h, x + j % 4, y + j / 4);
        pred[j] = p[(size_t)(y + j / 4) * fw + x + j % 4];
        sum += src[j] - pred[j];
      }
      means[yy + xx / 4] = sum * 4;
      (void)cats_h264__quant1377(src, pred, err, ac + 16 * i, qp);
      ac[16 * i] = 0;
    }
    cats_h264__had16_1380(means, dc);
    for (unsigned i = 0; i < 16; i++) {
      int v = (abs(dc[i]) + (int)(2 * dq)) / (int)(4 * dq);
      if (v > 64)v = 64;
      dc[i] = dc[i] < 0 ? -v : v;
    }
    if (cats_h264__i16add1380(p, fw, bx, by, dc, ac, qp))continue;
    unsigned peak = 0;
    for (unsigned y = 0; y < 16; y++)for (unsigned x = 0; x < 16; x++) {
        unsigned xx = bx * 16 + x, yy = by * 16 + y, e = (unsigned)abs((int)cats_h264__sample(cur, w, w, h, xx, yy) - p[(size_t)yy * fw + xx]);
        if (e > peak)peak = e;
      }
    if (peak > err)continue;
    for (unsigned cm = 0; cm < 4; cm++) {
      cats_h264__chroma1376 ch;
      cats_h264__mv1373 zero = {0, 0, 0};
      unsigned qc = cats_h264__qpc1377(qp);
      if (!cats_h264__cpred1379(p, fw, fh, bx, by, cm) || !cats_h264__try_chroma1377(cur, p, w, h, bx, by, zero, err, &ch, qc))continue;
      uint8_t tmp[512];
      cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
      cats_h264__i16write1380(&t, nz, mw, mh, bx, by, ym, cm, dc, ac, &ch);
      if (t.bad || t.pos >= best || cats_h264__add_chroma1377(p, fw, fh, bx, by, &ch, qc))continue;
      best = t.pos;
      memcpy(bestbits, tmp, (best + 7) / 8);
      cats_h264__mbstate1380(p, nz, mw, mh, bx, by, saved, 0);
    }
  }
  if (best == 3000)return 0;
  cats_h264__mbstate1380(p, nz, mw, mh, bx, by, saved, 1);
  for (size_t k = 0; k < best; k++)cats_h264__put(b, 1, (bestbits[k / 8] >> (7 - (k & 7))) & 1);
  return 1;
}
static inline int cats_h264__try_mixed1380(cats_h264__bits *b, uint8_t *p, uint8_t *nz, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err)
{
  uint8_t a[512], z[512], saved[424];
  cats_h264__bits t = {a, sizeof(a), 0, 0}, u = {z, sizeof(z), 0, 0};
  unsigned mw = (w + 15) / 16, mh = (h + 15) / 16;
  int ok = cats_h264__try_i16_1380(&t, p, nz, cur, w, h, bx, by, qp, err) && !t.bad;
  if (ok)cats_h264__mbstate1380(p, nz, mw, mh, bx, by, saved, 0);
  int other = cats_h264__try_i4_1379(&u, p, nz, cur, w, h, bx, by, qp, err) && !u.bad;
  if (ok && (!other || t.pos <= u.pos)) {
    cats_h264__mbstate1380(p, nz, mw, mh, bx, by, saved, 1);
    for (size_t k = 0; k < t.pos; k++)cats_h264__put(b, 1, (a[k / 8] >> (7 - (k & 7))) & 1);
    return 1;
  }
  if (other) {
    for (size_t k = 0; k < u.pos; k++)cats_h264__put(b, 1, (z[k / 8] >> (7 - (k & 7))) & 1);
    return 1;
  }
  return 0;
}

/* I_NxN / I_16x16 syntax in a P slice uses I-slice mb_type + 5. */
static inline int cats_h264__try_p_intra1381(cats_h264__bits *b, uint8_t *p, uint8_t *nz, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err, size_t limit)
{
  unsigned mw = (w + 15) / 16, mh = (h + 15) / 16;
  uint8_t initial[424], saved[424], bestbits[512];
  size_t best = limit;
  cats_h264__mbstate1380(p, nz, mw, mh, bx, by, initial, 0);
  for (unsigned mode = 0; mode < 2; mode++) {
    uint8_t tmp[512], out[512];
    cats_h264__bits t = {tmp, sizeof(tmp), 0, 0}, u = {out, sizeof(out), 0, 0};
    cats_h264__mbstate1380(p, nz, mw, mh, bx, by, initial, 1);
    if (!(mode ? cats_h264__try_i4_1379(&t, p, nz, cur, w, h, bx, by, qp, err) : cats_h264__try_i16_1380(&t, p, nz, cur, w, h, bx, by, qp, err)) || t.bad)continue;
    cats_h264__reader r = {tmp, (t.pos + 7) / 8, 0, 0};
    unsigned type = cats_h264__read_ue(&r);
    if (r.bad || type > 24u || r.pos > t.pos)continue;
    cats_h264__ue(&u, type + 5u);
    for (size_t k = r.pos; k < t.pos; k++)cats_h264__put(&u, 1, (tmp[k / 8] >> (7 - (k & 7))) & 1);
    if (!u.bad && u.pos < best) {
      best = u.pos;
      memcpy(bestbits, out, (best + 7) / 8);
      cats_h264__mbstate1380(p, nz, mw, mh, bx, by, saved, 0);
    }
  }
  if (best == limit) {
    cats_h264__mbstate1380(p, nz, mw, mh, bx, by, initial, 1);
    return 0;
  }
  cats_h264__mbstate1380(p, nz, mw, mh, bx, by, saved, 1);
  for (size_t k = 0; k < best; k++)cats_h264__put(b, 1, (bestbits[k / 8] >> (7 - (k & 7))) & 1);
  return 1;
}
/* H.264 clause 8.7.2, Tables 8-16/8-17 and equations 8-453..8-489:
 * 8-bit progressive 4:2:0 deblocking. The caller
 * supplies per-macroblock QPy/type, the luma 4x4 nonzero map, and the
 * reconstructed 4x4 motion/reference map.  type: 0=inter, 1=intra, 2=PCM. */
static const uint8_t cats_h264__alpha1383[52] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 4, 4, 5, 6, 7, 8, 9, 10, 12, 13,
  15, 17, 20, 22, 25, 28, 32, 36, 40, 45, 50, 56, 63,
  71, 80, 90, 101, 113, 127, 144, 162, 182, 203, 226, 255, 255
};
static const uint8_t cats_h264__beta1383[52] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4,
  6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12,
  12, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18
};
/* H.264 tC0 for bS 1..3, indexed by indexA. v1501 fixes entries at
 * (bS,indexA)=(2,20),(3,15),(3,16); shared CAVLC/CABAC filter. */
static const uint8_t cats_h264__tc01383[3][52] = {
  {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3,
    3, 4, 4, 4, 5, 6, 6, 7, 8, 9, 10, 11, 13
  },
  {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4,
    4, 5, 5, 6, 7, 8, 8, 10, 11, 12, 13, 15, 17
  },
  {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 6,
    6, 7, 8, 9, 10, 11, 13, 14, 16, 18, 20, 23, 25
  }
};
static inline int cats_h264__clip3i1383(int lo, int hi, int v)
{
  return v < lo ? lo : v > hi ? hi : v;
}
static inline unsigned cats_h264__bs1383(unsigned mw, const uint8_t *mbtype, const uint8_t *nz, const cats_h264__mv1373 *mv, unsigned px, unsigned py, unsigned qx, unsigned qy, unsigned mb_edge)
{
  size_t pm = (size_t)(py / 4u) * mw + px / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
  if (mb_edge) {
    if (mbtype[pm] || mbtype[qm])return 4u;
  } else if (mbtype[qm])return 3u;
  if (nz[(size_t)py * (mw * 4u) + px] || nz[(size_t)qy * (mw * 4u) + qx])return 2u;
  if (mv) {
    const cats_h264__mv1373 *a = mv + (size_t)py * (mw * 4u) + px,*b = mv + (size_t)qy * (mw * 4u) + qx;
    if (a->ref != b->ref || abs(a->x - b->x) >= 4 || abs(a->y - b->y) >= 4)return 1u;
  }
  return 0u;
}
static inline void cats_h264__filter_line1383(uint8_t *pic, size_t qidx, int across, int along, unsigned bs, unsigned qpp, unsigned qpq, unsigned chroma, int offa, int offb)
{
  if (!bs)return;
  int p0 = pic[qidx - (size_t)across], p1 = pic[qidx - (size_t)2 * across], p2 = pic[qidx - (size_t)3 * across], p3 = pic[qidx - (size_t)4 * across];
  int q0 = pic[qidx], q1 = pic[qidx + (size_t)across], q2 = pic[qidx + (size_t)2 * across], q3 = pic[qidx + (size_t)3 * across];
  unsigned qpav = (qpp + qpq + 1u) >> 1;
  int ia = cats_h264__clip3i1383(0, 51, (int)qpav + offa), ib = cats_h264__clip3i1383(0, 51, (int)qpav + offb);
  int alpha = cats_h264__alpha1383[ia], beta = cats_h264__beta1383[ib];
  if (abs(p0 - q0) >= alpha || abs(p1 - p0) >= beta || abs(q1 - q0) >= beta)return;
  int ap = abs(p2 - p0) < beta, aq = abs(q2 - q0) < beta;
  if (bs == 4u) {
    int pn0 = (2 * p1 + p0 + q1 + 2) >> 2, qn0 = (2 * q1 + q0 + p1 + 2) >> 2, pn1 = p1, pn2 = p2, qn1 = q1, qn2 = q2;
    if (!chroma && abs(p0 - q0) < ((alpha >> 2) +2)) {
      if (ap) {
        pn0 = (p2 + 2 * p1 + 2 * p0 + 2 * q0 + q1 + 4) >> 3;
        pn1 = (p2 + p1 + p0 + q0 + 2) >> 2;
        pn2 = (2 * p3 + 3 * p2 + p1 + p0 + q0 + 4) >> 3;
      }
      if (aq) {
        qn0 = (q2 + 2 * q1 + 2 * q0 + 2 * p0 + p1 + 4) >> 3;
        qn1 = (q2 + q1 + q0 + p0 + 2) >> 2;
        qn2 = (2 * q3 + 3 * q2 + q1 + q0 + p0 + 4) >> 3;
      }
    }
    pic[qidx - (size_t)across] = (uint8_t)cats_h264__clip1374(pn0);
    pic[qidx] = (uint8_t)cats_h264__clip1374(qn0);
    if (!chroma) {
      pic[qidx - (size_t)2 * across] = (uint8_t)cats_h264__clip1374(pn1);
      pic[qidx - (size_t)3 * across] = (uint8_t)cats_h264__clip1374(pn2);
      pic[qidx + (size_t)across] = (uint8_t)cats_h264__clip1374(qn1);
      pic[qidx + (size_t)2 * across] = (uint8_t)cats_h264__clip1374(qn2);
    }
    return;
  }
  unsigned tc0 = cats_h264__tc01383[bs - 1u][ia];
  int tc = (int)tc0 + (chroma ? 1 : (ap ? 1 : 0) + (aq ? 1 : 0));
  int delta = cats_h264__floor_shift(4 * (q0 - p0) + (p1 - q1) +4, 3);
  delta = cats_h264__clip3i1383(-tc, tc, delta);
  int pn0 = cats_h264__clip1374(p0 + delta), qn0 = cats_h264__clip1374(q0 - delta);
  pic[qidx - (size_t)across] = (uint8_t)pn0;
  pic[qidx] = (uint8_t)qn0;
  if (!chroma) {
    if (ap) {
      int d = cats_h264__floor_shift(p2 + ((p0 + q0 + 1) >> 1) -2 * p1, 1);
      pic[qidx - (size_t)2 * across] = (uint8_t)cats_h264__clip1374(p1 + cats_h264__clip3i1383(-(int)tc0, (int)tc0, d));
    }
    if (aq) {
      int d = cats_h264__floor_shift(q2 + ((p0 + q0 + 1) >> 1) -2 * q1, 1);
      pic[qidx + (size_t)across] = (uint8_t)cats_h264__clip1374(q1 + cats_h264__clip3i1383(-(int)tc0, (int)tc0, d));
    }
  }
  (void)along;
}
static inline void cats_h264__deblock1383(uint8_t *pic, unsigned fw, unsigned fh, unsigned mw, unsigned mh, const cats_h264__mv1373 *mv, const uint8_t *nz, const uint8_t *mbqp, const uint8_t *mbtype, int offa, int offb)
{
  size_t fy = (size_t)fw * fh;
  for (unsigned my = 0; my < mh; my++)for (unsigned mx = 0; mx < mw; mx++) {
      for (unsigned e = 0; e < 4; e++) {
        unsigned x = mx * 16u+e * 4u;
        if (!x)continue;
        for (unsigned k = 0; k < 16; k++) {
          unsigned y = my * 16u+k, qx = x / 4u, qy = y / 4u, bs = cats_h264__bs1383(mw, mbtype, nz, mv, qx - 1u, qy, qx, qy, e == 0u);
          if (bs) {
            size_t pm = (size_t)(qy / 4u) * mw + (qx - 1u) / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
            cats_h264__filter_line1383(pic, (size_t)y * fw + x, 1, (int)fw, bs, mbqp[pm], mbqp[qm], 0u, offa, offb);
          }
        }
      }
      for (unsigned e = 0; e < 4; e++) {
        unsigned y = my * 16u+e * 4u;
        if (!y)continue;
        for (unsigned k = 0; k < 16; k++) {
          unsigned x = mx * 16u+k, qx = x / 4u, qy = y / 4u, bs = cats_h264__bs1383(mw, mbtype, nz, mv, qx, qy - 1u, qx, qy, e == 0u);
          if (bs) {
            size_t pm = (size_t)((qy - 1u) / 4u) * mw + qx / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
            cats_h264__filter_line1383(pic, (size_t)y * fw + x, fw, 1, bs, mbqp[pm], mbqp[qm], 0u, offa, offb);
          }
        }
      }
      for (unsigned c = 1; c < 3; c++) {
        unsigned sw = fw / 2u, base = (unsigned)(fy + (c - 1u) * fy / 4u);
        for (unsigned e = 0; e < 2; e++) {
          unsigned x = mx * 8u+e * 4u;
          if (!x)continue;
          for (unsigned k = 0; k < 8; k++) {
            unsigned y = my * 8u+k, qx = x / 2u, qy = y / 2u, bs = cats_h264__bs1383(mw, mbtype, nz, mv, qx - 1u, qy, qx, qy, e == 0u);
            if (bs) {
              size_t pm = (size_t)(qy / 4u) * mw + (qx - 1u) / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
              cats_h264__filter_line1383(pic, (size_t)base + (size_t)y * sw + x, 1, (int)sw, bs, cats_h264__qpc1377(mbqp[pm]), cats_h264__qpc1377(mbqp[qm]), 1u, offa, offb);
            }
          }
        }
        for (unsigned e = 0; e < 2; e++) {
          unsigned y = my * 8u+e * 4u;
          if (!y)continue;
          for (unsigned k = 0; k < 8; k++) {
            unsigned x = mx * 8u+k, qx = x / 2u, qy = y / 2u, bs = cats_h264__bs1383(mw, mbtype, nz, mv, qx, qy - 1u, qx, qy, e == 0u);
            if (bs) {
              size_t pm = (size_t)((qy - 1u) / 4u) * mw + qx / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
              cats_h264__filter_line1383(pic, (size_t)base + (size_t)y * sw + x, (int)sw, 1, bs, cats_h264__qpc1377(mbqp[pm]), cats_h264__qpc1377(mbqp[qm]), 1u, offa, offb);
            }
          }
        }
      }
    }
}
static inline unsigned cats_h264__frame_error1383(const uint8_t *cur, const uint8_t *rec, unsigned w, unsigned h, unsigned fw, unsigned fh)
{
  unsigned peak = 0;
  size_t vy = (size_t)w * h, fy = (size_t)fw * fh;
  for (unsigned c = 0; c < 3; c++) {
    unsigned cw = c ? w / 2u : w, ch = c ? h / 2u : h, sw = c ? fw / 2u : fw;
    size_t so = c ? vy + (c - 1u) * vy / 4u : 0u, ro = c ? fy + (c - 1u) * fy / 4u : 0u;
    for (unsigned y = 0; y < ch; y++)for (unsigned x = 0; x < cw; x++) {
        unsigned e = (unsigned)abs((int)cur[so + (size_t)y * cw + x] - (int)rec[ro + (size_t)y * sw + x]);
        if (e > peak)peak = e;
      }
  }
  return peak;
}
static inline int cats_h264__encode_idr1378(const uint8_t *cur, unsigned width, unsigned height, unsigned qp, unsigned err, unsigned idr_id, uint8_t *full, uint8_t *nz, uint8_t *rbsp, size_t n, uint8_t *out, size_t cap, size_t *size, cats_h264_video_stats *st, unsigned directional, unsigned deblock, unsigned main_profile)
{
  unsigned mw = (width + 15u) / 16u, mh = (height + 15u) / 16u, cx = 0, cy = 0;
  size_t used = 0, blocks = (size_t)mw * mh;
  uint8_t hdr[64],*dbqp = deblock ? (uint8_t*)malloc(blocks) : NULL,*dbtype = deblock ? (uint8_t*)malloc(blocks) : NULL;
  cats_h264__bits b = {hdr, sizeof(hdr), 0, 0};
  if (deblock && (!dbqp || !dbtype))goto done;
  memset(nz, 0, blocks * 24u);
  memset(nz + blocks * 24u, 2, blocks * 16u);
  /* SPS: Baseline profile, level 5.2, POC type 2, frame-only 4:2:0. */
  cats_h264__put(&b, 8, main_profile ? 77u : 66u);
  cats_h264__put(&b, 8, main_profile ? 0u : 0x80u);
  cats_h264__put(&b, 8, 52);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, main_profile ? 0u : 2u);
  if (main_profile)cats_h264__ue(&b, 2);
  cats_h264__ue(&b, main_profile ? 2u : 1u);
  cats_h264__put(&b, 1, 0);
  cats_h264__ue(&b, mw - 1u);
  cats_h264__ue(&b, mh - 1u);
  cats_h264__put(&b, 1, 1);
  cats_h264__put(&b, 1, 1);
  cx = (mw * 16u-width) / 2u;
  cy = (mh * 16u-height) / 2u;
  cats_h264__put(&b, 1, cx || cy);
  if (cx || cy) {
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cx);
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cy);
  }
  cats_h264__put(&b, 1, 0);
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, &used, 7, hdr, b.pos / 8u))goto done;
  /* PPS: CAVLC, one slice group, default QP, explicit deblock control. */
  b.pos = 0;
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 2, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 3, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 3, 4);
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, &used, 8, hdr, b.pos / 8u))goto done;
  /* IDR I-slice; optional normative deblocking control. */
  b.p = rbsp;
  b.cap = n;
  b.pos = 0;
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 2);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 4, 0);
  cats_h264__ue(&b, idr_id);
  if (main_profile)cats_h264__put(&b, 6, 0);
  cats_h264__put(&b, 2, 0);
  cats_h264__se1373(&b, (int)qp - 26);
  cats_h264__ue(&b, deblock ? 0u : 1u);
  if (deblock) {
    cats_h264__se1373(&b, 0);
    cats_h264__se1373(&b, 0);
  }
  for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
      size_t mi = (size_t)by * mw + bx;
      int intra = 0;
      if (!(deblock && err == 0u))intra = directional & 8u ? cats_h264__try_mixed1380(&b, full, nz, cur, width, height, bx, by, qp, err) : directional ? cats_h264__try_i4_1379(&b, full, nz, cur, width, height, bx, by, qp, err) : cats_h264__try_i4_1378(&b, full, nz, cur, width, height, bx, by, qp, err);
      if (intra) {
        if (deblock) {
          dbtype[mi] = 1u;
          dbqp[mi] = (uint8_t)qp;
        }
        cats_h264__error1374(full, cur, width, height, bx, by, st);
        continue;
      }
      cats_h264__ue(&b, 25);
      cats_h264__align(&b);
      if (b.bad || n - b.pos / 8u < 384u)goto done;
      size_t vy = (size_t)width * height;
      for (unsigned c = 0; c < 3; c++) {
        unsigned bs = c ? 8u : 16u, w = c ? width / 2u : width, h = c ? height / 2u : height;
        size_t base = c ? vy + (c - 1u) * vy / 4u : 0u;
        for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++) {
            b.p[b.pos / 8u] = (uint8_t)cats_h264__sample(cur + base, w, w, h, bx * bs + x, by * bs + y);
            b.pos += 8u;
          }
      }
      cats_h264__mv1373 pcm = {0, 0, -1};
      cats_h264__recon1373(full, cur, NULL, width, height, bx, by, pcm, st);
      cats_h264__nz_i1378(nz, mw, mh, bx, by, 16u);
      for (unsigned y = 0; y < 4; y++)memset(nz + blocks * 24u+(size_t)(by * 4u+y) * mw * 4u+bx * 4u, 2, 4);
      if (deblock) {
        dbtype[mi] = 2u;
        dbqp[mi] = 0u;
      }
      st->pcm_blocks++;
    }
  if (deblock)cats_h264__deblock1383(full, mw * 16u, mh * 16u, mw, mh, NULL, nz, dbqp, dbtype, 0, 0);
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, &used, 5, rbsp, b.pos / 8u))goto done;
  *size = used;
  free(dbqp);
  free(dbtype);
  return 0;
done: free(dbqp);
  free(dbtype);
  return -2;
}
/* v1382: 4x4 motion grid, rectangular and sub-macroblock partitions.
 * ref=-2 denotes unavailable, ref=-1 denotes an intra neighbour. */
static inline void cats_h264__mvfill1382(cats_h264__mv1373 *m, unsigned stride, unsigned x, unsigned y, unsigned w, unsigned h, cats_h264__mv1373 v)
{
  for (unsigned j = 0; j < h; j++)for (unsigned i = 0; i < w; i++)m[(size_t)(y + j) * stride + x + i] = v;
}
static inline cats_h264__mv1373 cats_h264__mvp1382(const cats_h264__mv1373 *m, unsigned stride, unsigned x, unsigned y, unsigned w, unsigned h, int skip)
{
  cats_h264__mv1373 a = {0, 0, -2}, b = a, c = a, z = {0, 0, 0};
  if (x)a = m[(size_t)y * stride + x - 1];
  if (y)b = m[(size_t)(y - 1) * stride + x];
  if (y && x + w < stride)c = m[(size_t)(y - 1) * stride + x + w];
  if (c.ref == -2 && x && y)c = m[(size_t)(y - 1) * stride + x - 1];
  if (skip && (a.ref == -2 || b.ref == -2 || (a.ref == 0 && !a.x && !a.y) || (b.ref == 0 && !b.x && !b.y)))return z;
  if (w == 4 && h == 2) {
    if ((y & 3u) == 0 && b.ref == 0)return b;
    if ((y & 3u) == 2 && a.ref == 0)return a;
  }
  if (w == 2 && h == 4) {
    if ((x & 3u) == 0 && a.ref == 0)return a;
    if ((x & 3u) == 2 && c.ref == 0)return c;
  }
  if (b.ref == -2 && c.ref == -2) {
    b = a;
    c = a;
  }
  if ((a.ref == 0) + (b.ref == 0) + (c.ref == 0) == 1)return a.ref == 0 ? a : b.ref == 0 ? b : c;
  z.x = cats_h264__median1373(a.x, b.x, c.x);
  z.y = cats_h264__median1373(a.y, b.y, c.y);
  return z;
}
static inline void cats_h264__mvreset1382(cats_h264__mv1373 *m, size_t n)
{
  cats_h264__mv1373 v = {0, 0, -2};
  for (size_t i = 0; i < n; i++)m[i] = v;
}
typedef struct {
  unsigned x, y, w, h;
} cats_h264__part1382;
/* type=1/2 for 16x8/8x16, type=3 for P_8x8. sub[] in raster order. */
static inline unsigned cats_h264__layout1382(unsigned type, const unsigned sub[4], cats_h264__part1382 p[16])
{
  unsigned n = 0;
  if (type == 0) {
    p[0].x = p[0].y = 0;
    p[0].w = p[0].h = 4;
    return 1;
  }
  if (type == 1 || type == 2) {
    for (unsigned k = 0; k < 2; k++) {
      p[k].x = type == 2 ? 2 * k : 0;
      p[k].y = type == 1 ? 2 * k : 0;
      p[k].w = type == 2 ? 2 : 4;
      p[k].h = type == 1 ? 2 : 4;
    }
    return 2;
  }
  for (unsigned k = 0; k < 4; k++) {
    unsigned sw = sub[k] == 2 || sub[k] == 3 ? 1 : 2, sh = sub[k] == 1 || sub[k] == 3 ? 1 : 2;
    for (unsigned y = 0; y < 2; y += sh)for (unsigned x = 0; x < 2; x += sw) {
        p[n].x = 2 * (k & 1u) + x;
        p[n].y = 2 * (k / 2u) + y;
        p[n].w = sw;
        p[n].h = sh;
        n++;
      }
  }
  return n;
}
static inline void cats_h264__partpred1382_w1486(uint8_t *dst, const uint8_t *ref, unsigned fw, unsigned fh, unsigned x, unsigned y, unsigned w, unsigned h, cats_h264__mv1373 mv, const cats_h264__weight1486 *wt)
{
  size_t fy = (size_t)fw * fh;
  for (unsigned c = 0; c < 3; c++) {
    unsigned unit = c ? 2 : 4, sw = c ? fw / 2 : fw, scale = c ? 8 : 4;
    size_t off = c ? fy + (c - 1u) * fy / 4u : 0;
    for (unsigned j = y * unit; j < (y + h) * unit; j++)for (unsigned i = x * unit; i < (x + w) * unit; i++)dst[off + (size_t)j * sw + i] = (uint8_t)cats_h264__qpel1374_w1486(ref, fw, fh, c, (int)(i * scale) + mv.x, (int)(j * scale) + mv.y, wt);
  }
}
static inline void cats_h264__partpred1382(uint8_t *dst, const uint8_t *ref, unsigned fw, unsigned fh, unsigned x, unsigned y, unsigned w, unsigned h, cats_h264__mv1373 mv)
{
  cats_h264__partpred1382_w1486(dst, ref, fw, fh, x, y, w, h, mv, NULL);
}
/* All-plane SAD for final selection, with explicit peak error. */
static inline unsigned cats_h264__partcost1382_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned x, unsigned y, unsigned pw, unsigned ph, int dx, int dy, unsigned *peak, const cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, cost = 0;
  *peak = 0;
  size_t vy = (size_t)w * h;
  for (unsigned c = 0; c < 3; c++) {
    unsigned unit = c ? 2 : 4, cw = c ? w / 2 : w, ch = c ? h / 2 : h, scale = c ? 8 : 4;
    size_t off = c ? vy + (c - 1u) * vy / 4u : 0;
    for (unsigned j = y * unit; j < (y + ph) * unit; j++)for (unsigned i = x * unit; i < (x + pw) * unit; i++) {
        unsigned e = (unsigned)abs((int)cats_h264__sample(cur + off, cw, cw, ch, i, j) - (int)cats_h264__qpel1374_w1486(ref, fw, fh, c, (int)(i * scale) + dx, (int)(j * scale) + dy, wt));
        cost += e;
        if (e > *peak) * peak = e;
      }
  }
  return cost;
}
static inline unsigned cats_h264__partcost1382(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned x, unsigned y, unsigned pw, unsigned ph, int dx, int dy, unsigned *peak)
{
  return cats_h264__partcost1382_w1486(cur, ref, w, h, x, y, pw, ph, dx, dy, peak, NULL);
}
static inline cats_h264__mv1373 cats_h264__partsearch1382_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned x, unsigned y, unsigned pw, unsigned ph, unsigned radius, unsigned err, cats_h264__mv1373 p, const cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, peak = 0, best = ~0u;
  int sx = 0, sy = 0;
  cats_h264__mv1373 v = p;
  v.ref = 0;
  unsigned cost = cats_h264__partcost1382_w1486(cur, ref, w, h, x, y, pw, ph, p.x, p.y, &peak, wt);
  if (peak <= err)return v;
  unsigned fullbest = cost;
  for (int dy = -(int)radius; dy <= (int)radius; dy++)for (int dx = -(int)radius; dx <= (int)radius; dx++) {
      unsigned sad = 0;
      for (unsigned j = y * 4; j < (y + ph) * 4; j += 2)for (unsigned i = x * 4; i < (x + pw) * 4; i += 2)sad += (unsigned)abs((int)cats_h264__sample(cur, w, w, h, i, j) - (int)cats_h264__pred1373_w1486(ref, fw, fh, 0, (int)i + dx, (int)j + dy, wt));
      if (sad < best || (sad == best && abs(dx) + abs(dy) < abs(sx / 4) + abs(sy / 4))) {
        best = sad;
        sx = dx * 4;
        sy = dy * 4;
      }
    }
  for (int dy = -3; dy <= 3; dy++)for (int dx = -3; dx <= 3; dx++) {
      int xx = sx + dx, yy = sy + dy;
      if (abs(xx) > (int)radius * 4 || abs(yy) > (int)radius * 4)continue;
      cost = cats_h264__partcost1382_w1486(cur, ref, w, h, x, y, pw, ph, xx, yy, &peak, wt);
      if (cost < fullbest || (cost == fullbest && abs(xx - p.x) + abs(yy - p.y) < abs(v.x - p.x) + abs(v.y - p.y))) {
        fullbest = cost;
        v.x = xx;
        v.y = yy;
      }
    }
  return v;
}
static inline cats_h264__mv1373 cats_h264__partsearch1382(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned x, unsigned y, unsigned pw, unsigned ph, unsigned radius, unsigned err, cats_h264__mv1373 p)
{
  return cats_h264__partsearch1382_w1486(cur, ref, w, h, x, y, pw, ph, radius, err, p, NULL);
}
typedef struct {
  size_t bits;
  uint8_t data[512], state[424];
  cats_h264__mv1373 mv[16];
  unsigned residual, type, sub;
} cats_h264__candidate1382;
static inline void cats_h264__gridmb1382(cats_h264__mv1373 *m, unsigned stride, unsigned bx, unsigned by, cats_h264__mv1373 v[16], int restore)
{
  for (unsigned y = 0; y < 4; y++) {
    cats_h264__mv1373 *p = m + (size_t)(by * 4 + y) * stride + bx * 4;
    if (restore)memcpy(p, v + 4 * y, 4 * sizeof(*p));
    else memcpy(v + 4 * y, p, 4 * sizeof(*p));
  }
}
/* Candidate selection uses real CAVLC bits, including partition MVD and CBP.
 * P_8x8 tests uniform sub_mb_type=0..3 plus a locally ranked mixed candidate. */
static inline void cats_h264__try_parts1382(cats_h264__candidate1382 *best, uint8_t *rec, uint8_t *nz, cats_h264__mv1373 *m, const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err, unsigned radius, size_t limit)
{
  unsigned mw = (w + 15) / 16, mh = (h + 15) / 16, fw = mw * 16, fh = mh * 16, stride = mw * 4;
  uint8_t initial[424];
  cats_h264__mv1373 unknown = {0, 0, -2}, zero = {0, 0, 0};
  best->bits = limit;
  cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, initial, 0);
  unsigned mixed[4] = {0, 0, 0, 0}, score[4] = {~0u, ~0u, ~0u, ~0u};
  for (unsigned shape = 0; shape < 7; shape++) {
    unsigned type = shape < 2 ? shape + 1 : 3, subtype = shape < 2 ? 0 : shape - 2, sub[4] = {subtype, subtype, subtype, subtype};
    if (shape == 6) {
      memcpy(sub, mixed, sizeof(sub));
      if (sub[0] == sub[1] && sub[0] == sub[2] && sub[0] == sub[3])continue;
    }
    unsigned local[4] = {0, 0, 0, 0};
    cats_h264__part1382 parts[16];
    unsigned count = cats_h264__layout1382(type, sub, parts);
    uint8_t tmp[512];
    cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
    cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, initial, 1);
    cats_h264__mvfill1382(m, stride, bx * 4, by * 4, 4, 4, unknown);
    cats_h264__ue(&t, type);
    if (type == 3)for (unsigned k = 0; k < 4; k++)cats_h264__ue(&t, sub[k]);
    for (unsigned k = 0; k < count; k++) {
      cats_h264__part1382 a = parts[k];
      unsigned x = bx * 4 + a.x, y = by * 4 + a.y;
      cats_h264__mv1373 p = cats_h264__mvp1382(m, stride, x, y, a.w, a.h, 0), v = cats_h264__partsearch1382(cur, ref, w, h, x, y, a.w, a.h, radius, err, p);
      size_t before = t.pos;
      cats_h264__se1373(&t, v.x - p.x);
      cats_h264__se1373(&t, v.y - p.y);
      cats_h264__mvfill1382(m, stride, x, y, a.w, a.h, v);
      cats_h264__partpred1382(rec, ref, fw, fh, x, y, a.w, a.h, v);
      if (shape >= 2 && shape < 6) {
        unsigned peak = 0, quad = 2 * (a.y / 2) + a.x / 2;
        local[quad] += 8u * cats_h264__partcost1382(cur, ref, w, h, x, y, a.w, a.h, v.x, v.y, &peak) + (unsigned)(t.pos - before);
      }
    }
    if (shape >= 2 && shape < 6)for (unsigned k = 0; k < 4; k++) {
        unsigned v = local[k] + (subtype ? 3u+(subtype == 3 ? 2u : 0u) : 1u);
        if (v < score[k]) {
          score[k] = v;
          mixed[k] = subtype;
        }
      }
    int ac[256];
    cats_h264__chroma1376 ch;
    unsigned qc = cats_h264__qpc1377(qp), mask = 0;
    if (!cats_h264__match1374(cur, rec, w, h, bx, by, 0, 0, err)) {
      if (!cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, ac, qp) || !cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &ch, qc))continue;
      mask = cats_h264__mask1375(ac) | cats_h264__cmask1376(&ch);
    }
    cats_h264__ue(&t, cats_h264__cbpenc1376(mask));
    if (mask) {
      cats_h264__se1373(&t, 0);
      cats_h264__write_mb1375(&t, nz, stride, bx, by, ac, mask & 15u);
      cats_h264__write_chroma1376(&t, nz, mw, mh, bx, by, &ch, mask & 48u);
      cats_h264__add_mb1377(rec, fw, bx, by, ac, qp);
      if (cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, qc))continue;
    } else {
      cats_h264__nzmb1374(nz, stride, bx, by, 0);
      cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
    }
    cats_h264__i16mode1380(nz, mw, mh, bx, by);
    if (!t.bad && t.pos < best->bits) {
      best->bits = t.pos;
      best->residual = mask != 0;
      best->type = type;
      best->sub = subtype;
      memcpy(best->data, tmp, (t.pos + 7) / 8);
      cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, best->state, 0);
      cats_h264__gridmb1382(m, stride, bx, by, best->mv, 0);
    }
  }
  cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, initial, 1);
  cats_h264__mvfill1382(m, stride, bx * 4, by * 4, 4, 4, unknown);
}

/* v1473: non-reference Main-profile B pictures; one active reference per
 * list, unweighted quarter-sample prediction, CAVLC residuals, intra/PCM.
 * Coding order: future P anchor before its intervening B pictures. */
typedef struct cats_h264_b_stats {
  cats_h264_video_stats anchors; /* I/P only; B stats below are disjoint. */
  size_t b_frames, b_l0_blocks, b_l1_blocks, b_bi_blocks, b_intra_blocks, b_pcm_blocks, b_residual_blocks;
  size_t b_nonzero_mv_blocks, b_fractional_mv_blocks;
  size_t gops_by_bframes[4]; /* requested/selected B count for each closed GOP */
  unsigned max_sample_error; /* across all visible I/P/B samples */
  size_t b_skip_blocks, b_direct_blocks; /* subsets of L0/L1/Bi counts; direct excludes skip */
  size_t b_spatial_nonzero_blocks, b_temporal_direct_blocks, b_temporal_slices; /* direct includes skip */
} cats_h264_b_stats;
/* H.264 8.4.1.2.2: derive the active spatial direct lists from A/B/C
 * (D if C unavailable). In this restricted path all matching neighbouring
 * MVs are zero, so colZeroFlag cannot alter any predicted vector. Ref=-1
 * is available but unused; ref=-2 means unavailable. Return 0 when the
 * full spatial-direct process would need colocated motion information. */
static inline unsigned cats_h264__direct1476(const cats_h264__mv1373 *m0, const cats_h264__mv1373 *m1, unsigned stride, unsigned x, unsigned y, cats_h264__mv1373 v[2])
{
  const cats_h264__mv1373 *maps[2] = {m0, m1};
  unsigned mode = 0;
  for (unsigned l = 0; l < 2; l++) {
    const cats_h264__mv1373 *m = maps[l];
    cats_h264__mv1373 a = {0, 0, -2}, b = a, c = a;
    if (x)a = m[(size_t)y * stride + x - 1];
    if (y)b = m[(size_t)(y - 1) * stride + x];
    if (y && x + 4u < stride)c = m[(size_t)(y - 1) * stride + x + 4u];
    if (c.ref == -2 && x && y)c = m[(size_t)(y - 1) * stride + x - 1];
    if (a.x || a.y || b.x || b.y || c.x || c.y || a.ref > 0 || b.ref > 0 || c.ref > 0)return 0;
    if (a.ref == 0 || b.ref == 0 || c.ref == 0)mode |= 1u << l;
  }
  if (!mode)mode = 3u; /* directZeroPredictionFlag: both reference index 0 */
  for (unsigned l = 0; l < 2; l++) {
    v[l].x = 0;
    v[l].y = 0;
    v[l].ref = (mode & (1u << l)) ? 0 : -1;
  }
  return mode;
}
/* Progressive, short-term references, one active index per list. SPS
 * direct_8x8_inference_flag=1: use the outer 4x4 corner of each 8x8.
 * v[2*q+l] is the inferred vector for quadrant q, list l. */
static inline unsigned cats_h264__direct1477(const cats_h264__mv1373 *m0, const cats_h264__mv1373 *m1, const cats_h264__mv1373 *col, unsigned stride, unsigned x, unsigned y, unsigned spatial, unsigned tb, unsigned td, cats_h264__mv1373 v[8])
{
  unsigned mode = 0;
  cats_h264__mv1373 base[2] = {{0, 0, -1}, {0, 0, -1}};
  if (!col) {
    if (!spatial)return 0;
    mode = cats_h264__direct1476(m0, m1, stride, x, y, base);
    if (!mode)return 0;
    for (unsigned q = 0; q < 4; q++) {
      v[2 * q] = base[0];
      v[2 * q + 1] = base[1];
    }
    return mode;
  }
  if (spatial) {
    const cats_h264__mv1373 *maps[2] = {m0, m1};
    for (unsigned l = 0; l < 2; l++) {
      const cats_h264__mv1373 *m = maps[l];
      cats_h264__mv1373 a = {0, 0, -2}, b = a, c = a;
      if (x)a = m[(size_t)y * stride + x - 1];
      if (y)b = m[(size_t)(y - 1) * stride + x];
      if (y && x + 4u < stride)c = m[(size_t)(y - 1) * stride + x + 4u];
      if (c.ref == -2 && x && y)c = m[(size_t)(y - 1) * stride + x - 1];
      if (a.ref > 0 || b.ref > 0 || c.ref > 0)return 0;
      if (a.ref == 0 || b.ref == 0 || c.ref == 0) {
        mode |= 1u << l;
        base[l] = cats_h264__mvp1382(m, stride, x, y, 4, 4, 0);
      }
    }
    if (!mode) {
      mode = 3;
      for (unsigned l = 0; l < 2; l++)base[l].ref = 0;
    }
  } else {
    if (!tb || tb >= td || td > 8u)return 0;
    mode = 3;
  }
  for (unsigned q = 0; q < 4; q++) {
    cats_h264__mv1373 cv = col[(size_t)(y + 3u * (q / 2u)) * stride + x + 3u * (q & 1u)];
    /* Spatial direct does not remap the colocated reference: a nonzero
     * short-term ref index simply makes colZeroFlag false. Temporal direct
     * still requires ref index zero in this single-active-B subset. */
    if (cv.ref < -1 || cv.ref > 3 || (!spatial && cv.ref > 0) || cv.x < -128||cv.x>128 || cv.y < -128 || cv.y > 128)return 0;
    if (spatial) {
      unsigned cz = cv.ref == 0 && abs(cv.x) <= 1 && abs(cv.y) <= 1;
      for (unsigned l = 0; l < 2; l++) {
        v[2 * q + l] = base[l];
        if (cz)v[2 * q + l].x = v[2 * q + l].y = 0;
      }
    } else {
      if (cv.ref < 0)cv.x = cv.y = 0;
      int tx = (16384 + (int)(td / 2u)) / (int)td;
      int ds = cats_h264__clip3i1383(-1024, 1023, cats_h264__floor_shift((int)tb * tx + 32, 6));
      cats_h264__mv1373 a = {cats_h264__floor_shift(ds * cv.x + 128, 8), cats_h264__floor_shift(ds * cv.y + 128, 8), 0};
      cats_h264__mv1373 b = {a.x - cv.x, a.y - cv.y, 0};
      v[2 * q] = a;
      v[2 * q + 1] = b;
    }
    for (unsigned l = 0; l < 2; l++)if (v[2 * q + l].x < -128||v[2*q+l].x>128 || v[2 * q + l].y < -128 || v[2 * q + l].y > 128)return 0;
  }
  return mode;
}
static inline void cats_h264__direct_fill1477(cats_h264__mv1373 *m0, cats_h264__mv1373 *m1, unsigned stride, unsigned x, unsigned y, const cats_h264__mv1373 v[8])
{
  for (unsigned q = 0; q < 4; q++) {
    unsigned xx = x + 2u * (q & 1u), yy = y + 2u * (q / 2u);
    cats_h264__mvfill1382(m0, stride, xx, yy, 2, 2, v[2 * q]);
    cats_h264__mvfill1382(m1, stride, xx, yy, 2, 2, v[2 * q + 1]);
  }
}
static inline void cats_h264__direct_stats1477(cats_h264_b_stats *st, const cats_h264__mv1373 v[8], unsigned spatial)
{
  unsigned nonzero = 0;
  for (unsigned i = 0; i < 8; i++)if (v[i].x || v[i].y)nonzero = 1;
  if (spatial)st->b_spatial_nonzero_blocks += nonzero;
  else st->b_temporal_direct_blocks++;
}
static inline void cats_h264__bcount1476(cats_h264_b_stats *st, unsigned mode)
{
  if (mode == 1)st->b_l0_blocks++;
  else if (mode == 2)st->b_l1_blocks++;
  else st->b_bi_blocks++;
}
/* v1487: both lists share the syntax denominators. Implicit weighting
 * affects only bidirectional prediction; single-list prediction is unchanged. */
typedef struct {
  unsigned mode;
  cats_h264__weight1486 list[2];
  int implicit0;
} cats_h264__bweight1487;
static inline unsigned cats_h264__bweight_sample1487(unsigned a, unsigned b, unsigned c, unsigned dir, const cats_h264__bweight1487 *wt)
{
  if (!wt || !wt->mode)return dir == 3 ? (a + b + 1) / 2 : dir == 1 ? a : b;
  if (wt->mode == 2) {
    if (dir != 3)return dir == 1 ? a : b;
    return cats_h264__clip1374(cats_h264__floor_shift(wt->implicit0 * (int)a + (64 - wt->implicit0) * (int)b + 32, 6));
  }
  if (dir != 3)return cats_h264__weight_sample1486(dir == 1 ? a : b, c, &wt->list[dir == 1 ? 0 : 1]);
  unsigned d = wt->list[0].denom[c];
  int z = wt->list[0].weight[c] * (int)a + wt->list[1].weight[c] * (int)b + (1 << d);
  return cats_h264__clip1374(cats_h264__floor_shift(z, d + 1) + cats_h264__floor_shift(wt->list[0].offset[c] + wt->list[1].offset[c] + 1, 1));
}
static inline int cats_h264__implicit1487(int tb, int td)
{
  if (!td)return 32;
  if (td > 127)td = 127;
  if (td < -128)td = -128;
  if (tb > 127)tb = 127;
  if (tb < -128)tb = -128;
  int tx = (16384 + abs(td) / 2) / td;
  int scale = cats_h264__floor_shift(tb * tx + 32, 6);
  if (scale < -1024)scale = -1024;
  if (scale > 1023)scale = 1023;
  int w1 = cats_h264__floor_shift(scale, 2);
  return w1 < -64 || w1 > 128 ? 32 : 64 - w1;
}
static inline unsigned cats_h264__bpred1487(uint8_t *dst, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned mode, cats_h264__mv1373 v0, cats_h264__mv1373 v1, const cats_h264__mv1373 *direct, unsigned *peak, const cats_h264__bweight1487 *wt)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, sad = 0;
  size_t fy = (size_t)fw * fh, vy = (size_t)w * h;
  *peak = 0;
  for (unsigned c = 0; c < 3; c++) {
    unsigned cw = c ? w / 2 : w, ch = c ? h / 2 : h, sw = c ? fw / 2 : fw, bs = c ? 8 : 16, scale = c ? 8 : 4;
    size_t so = c ? vy + (c - 1u) * vy / 4u : 0, dd = c ? fy + (c - 1u) * fy / 4u : 0;
    for (unsigned y = by * bs; y < (by + 1u) * bs; y++)for (unsigned x = bx * bs; x < (bx + 1u) * bs; x++) {
        unsigned a = 0, b = 0, p;
        int qx = (int)(x * scale), qy = (int)(y * scale);
        if (direct) {
          unsigned q = 2u * ((y % bs) / (bs / 2u)) + (x % bs) / (bs / 2u);
          v0 = direct[2 * q];
          v1 = direct[2 * q + 1];
        }
        if (mode & 1u)a = cats_h264__qpel1374(r0, fw, fh, c, qx + v0.x, qy + v0.y);
        if (mode & 2u)b = cats_h264__qpel1374(r1, fw, fh, c, qx + v1.x, qy + v1.y);
        p = cats_h264__bweight_sample1487(a, b, c, mode, wt);
        if (dst)dst[dd + (size_t)y * sw + x] = (uint8_t)p;
        unsigned e = (unsigned)abs((int)cats_h264__sample(cur + so, cw, cw, ch, x, y) - (int)p);
        sad += e;
        if (e > *peak) * peak = e;
      }
  }
  return sad;
}
static inline unsigned cats_h264__bpred1477(uint8_t *dst, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned mode, cats_h264__mv1373 v0, cats_h264__mv1373 v1, const cats_h264__mv1373 *direct, unsigned *peak)
{
  return cats_h264__bpred1487(dst, cur, r0, r1, w, h, bx, by, mode, v0, v1, direct, peak, NULL);
}
static inline unsigned cats_h264__bpred1473(uint8_t *dst, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned mode, cats_h264__mv1373 v0, cats_h264__mv1373 v1, unsigned *peak)
{
  return cats_h264__bpred1477(dst, cur, r0, r1, w, h, bx, by, mode, v0, v1, NULL, peak);
}
static inline void cats_h264__bmvd1473(cats_h264__bits *b, unsigned mode, cats_h264__mv1373 v0, cats_h264__mv1373 v1, cats_h264__mv1373 p0, cats_h264__mv1373 p1)
{
  cats_h264__ue(b, mode);
  if (mode & 1u) {
    cats_h264__se1373(b, v0.x - p0.x);
    cats_h264__se1373(b, v0.y - p0.y);
  }
  if (mode & 2u) {
    cats_h264__se1373(b, v1.x - p1.x);
    cats_h264__se1373(b, v1.y - p1.y);
  }
}
static inline int cats_h264__encode_b1477(const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, unsigned spatial, unsigned tb, unsigned td, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned radius, unsigned err, unsigned qp, uint8_t *rb, size_t rbcap, uint8_t *nal, size_t nalcap, size_t *nn, cats_h264_b_stats *st)
{
  unsigned mw = (w + 15u) / 16u, mh = (h + 15u) / 16u, fw = mw * 16u, fh = mh * 16u, stride = mw * 4u, qc = cats_h264__qpc1377(qp);
  size_t blocks = (size_t)mw * mh;
  uint8_t *rec = (uint8_t*)calloc(blocks, 384u),*nz = (uint8_t*)calloc(blocks, 40u);
  cats_h264__mv1373 *m0 = (cats_h264__mv1373*)malloc(blocks * 16u * sizeof(*m0)),*m1 = (cats_h264__mv1373*)malloc(blocks * 16u * sizeof(*m1));
  int rc = -2;
  cats_h264__bits b = {rb, rbcap, 0, 0};
  unsigned run = 0;
  if (!rec || !nz || !m0 || !m1)goto done;
  memset(nz + blocks * 24u, 2, blocks * 16u);
  cats_h264__mvreset1382(m0, blocks * 16u);
  cats_h264__mvreset1382(m1, blocks * 16u);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 1);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 4, fn);
  cats_h264__put(&b, 6, poc);
  /* Spatial/temporal direct, default one reference per list, no list
   * modification, weighted prediction or reference marking. */
  cats_h264__put(&b, 4, spatial ? 8u : 0u);
  cats_h264__se1373(&b, (int)qp - 26);
  cats_h264__ue(&b, 1);
  for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
      unsigned x = bx * 4u, y = by * 4u;
      cats_h264__mv1373 zero = {0, 0, 0}, unused = {0, 0, -1};
      cats_h264__mv1373 dv[8];
      unsigned dm = cats_h264__direct1477(m0, m1, col, stride, x, y, spatial, tb, td, dv), dp = 0;
      if (dm) {
        cats_h264__bpred1477(NULL, cur, r0, r1, w, h, bx, by, dm, dv[0], dv[1], dv, &dp);
        if (dp <= err) {
          cats_h264__bpred1477(rec, cur, r0, r1, w, h, bx, by, dm, dv[0], dv[1], dv, &dp);
          cats_h264__nzmb1374(nz, stride, bx, by, 0);
          cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
          cats_h264__i16mode1380(nz, mw, mh, bx, by);
          cats_h264__direct_fill1477(m0, m1, stride, x, y, dv);
          cats_h264__direct_stats1477(st, dv, spatial);
          run++;
          st->b_skip_blocks++;
          cats_h264__bcount1476(st, dm);
          continue;
        }
      }
      cats_h264__mv1373 p0 = cats_h264__mvp1382(m0, stride, x, y, 4, 4, 0), p1 = cats_h264__mvp1382(m1, stride, x, y, 4, 4, 0);
      cats_h264__mv1373 s0 = cats_h264__partsearch1382(cur, r0, w, h, x, y, 4, 4, radius, err, p0), s1 = cats_h264__partsearch1382(cur, r1, w, h, x, y, 4, 4, radius, err, p1);
      cats_h264__mv1373 neg0 = {-s1.x, -s1.y, 0}, neg1 = {-s0.x, -s0.y, 0};
      cats_h264__mv1373 v0[4] = {zero, p0, s0, neg0}, v1[4] = {zero, p1, s1, neg1}, best0 = unused, best1 = unused;
      uint8_t initial[424], saved[424], bestbits[512];
      size_t best = 3072u;
      unsigned bestmode = 0, bestres = 0;
      cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, initial, 0);
      for (unsigned kind = 0; kind <= 3; kind++) {
        if (!kind && !dm)continue;
        unsigned mode = kind ? kind : dm;
        /* Rank a small portfolio by bound, then actual MVD size or all-plane SAD.
         * The selected prediction is tested with the existing native CAVLC path. */
        unsigned sel0 = 0, sel1 = 0, score = ~0u, fit = 0;
        size_t bits = SIZE_MAX;
        if (kind)for (unsigned i = 0; i < ((mode & 1u) ? 4u : 1u); i++)for (unsigned j = 0; j < ((mode & 2u) ? 4u : 1u); j++) {
              unsigned peak = 0, cost = cats_h264__bpred1473(NULL, cur, r0, r1, w, h, bx, by, mode, v0[i], v1[j], &peak);
              uint8_t tmp[32];
              cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
              cats_h264__bmvd1473(&t, mode, v0[i], v1[j], p0, p1);
              unsigned good = peak <= err;
              if (good > fit || (good == fit && (good ? (t.pos < bits || (t.pos == bits && cost < score)) : (cost < score || (cost == score && t.pos < bits))))) {
                fit = good;
                score = cost;
                bits = t.pos;
                sel0 = i;
                sel1 = j;
              }
            }
        cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, initial, 1);
        unsigned peak = 0;
        cats_h264__mv1373 a = kind ? v0[sel0] : dv[0], z = kind ? v1[sel1] : dv[1];
        cats_h264__bpred1477(rec, cur, r0, r1, w, h, bx, by, mode, a, z, kind ? NULL : dv, &peak);
        uint8_t tmp[512];
        cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
        unsigned mask = 0;
        int ac[256];
        cats_h264__chroma1376 ch;
        if (kind)cats_h264__bmvd1473(&t, mode, a, z, p0, p1);
        else cats_h264__ue(&t, 0);
        if (peak > err) {
          if (!cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, ac, qp) || !cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &ch, qc))continue;
          mask = cats_h264__mask1375(ac) | cats_h264__cmask1376(&ch);
        }
        cats_h264__ue(&t, cats_h264__cbpenc1376(mask));
        if (mask) {
          cats_h264__se1373(&t, 0);
          cats_h264__write_mb1375(&t, nz, stride, bx, by, ac, mask & 15u);
          cats_h264__write_chroma1376(&t, nz, mw, mh, bx, by, &ch, mask & 48u);
          cats_h264__add_mb1377(rec, fw, bx, by, ac, qp);
          if (cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, qc))continue;
        } else {
          cats_h264__nzmb1374(nz, stride, bx, by, 0);
          cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
        }
        cats_h264__i16mode1380(nz, mw, mh, bx, by);
        if (!t.bad && t.pos < best) {
          best = t.pos;
          bestmode = kind ? mode : 5u;
          bestres = mask != 0;
          best0 = (mode & 1u) ? a : unused;
          best1 = (mode & 2u) ? z : unused;
          memcpy(bestbits, tmp, (best + 7) / 8);
          cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, saved, 0);
        }
      }
      /* Intra macroblock syntax is I mb_type + 23, using the same CAVLC state. */
      for (unsigned mode = 0; mode < 2; mode++) {
        cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, initial, 1);
        uint8_t tmp[512], buf[512];
        cats_h264__bits t = {tmp, sizeof(tmp), 0, 0}, u = {buf, sizeof(buf), 0, 0};
        if (!(mode ? cats_h264__try_i4_1379(&t, rec, nz, cur, w, h, bx, by, qp, err) : cats_h264__try_i16_1380(&t, rec, nz, cur, w, h, bx, by, qp, err)) || t.bad)continue;
        cats_h264__reader r = {tmp, (t.pos + 7) / 8, 0, 0};
        unsigned type = cats_h264__read_ue(&r);
        if (r.bad || type > 24 || r.pos > t.pos)continue;
        cats_h264__ue(&u, type + 23u);
        for (size_t k = r.pos; k < t.pos; k++)cats_h264__put(&u, 1, (tmp[k / 8] >> (7 - (k & 7))) & 1);
        if (!u.bad && u.pos < best) {
          best = u.pos;
          bestmode = 4;
          bestres = 0;
          best0 = best1 = unused;
          memcpy(bestbits, buf, (best + 7) / 8);
          cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, saved, 0);
        }
      }
      cats_h264__ue(&b, run);
      run = 0;
      if (bestmode) {
        cats_h264__mbstate1380(rec, nz, mw, mh, bx, by, saved, 1);
        for (size_t k = 0; k < best; k++)cats_h264__put(&b, 1, (bestbits[k / 8] >> (7 - (k & 7))) & 1);
        if (bestmode == 1)st->b_l0_blocks++;
        else if (bestmode == 2)st->b_l1_blocks++;
        else if (bestmode == 3)st->b_bi_blocks++;
        else if (bestmode == 5) {
          st->b_direct_blocks++;
          cats_h264__bcount1476(st, dm);
          cats_h264__direct_stats1477(st, dv, spatial);
        } else st->b_intra_blocks++;
        st->b_residual_blocks += bestres;
        if (bestmode <= 3u) {
          if (best0.x || best0.y || best1.x || best1.y)st->b_nonzero_mv_blocks++;
          if (best0.x % 4 || best0.y % 4 || best1.x % 4 || best1.y % 4)st->b_fractional_mv_blocks++;
        }
      } else {
        cats_h264__ue(&b, 48);
        cats_h264__align(&b);
        if (b.bad || rbcap - b.pos / 8u < 384u)goto done;
        size_t vy = (size_t)w * h;
        for (unsigned c = 0; c < 3; c++) {
          unsigned bs = c ? 8 : 16, cw = c ? w / 2 : w, ch = c ? h / 2 : h;
          size_t so = c ? vy + (c - 1u) * vy / 4u : 0;
          for (unsigned yy = 0; yy < bs; yy++)for (unsigned xx = 0; xx < bs; xx++) {
              b.p[b.pos / 8u] = (uint8_t)cats_h264__sample(cur + so, cw, cw, ch, bx * bs + xx, by * bs + yy);
              b.pos += 8u;
            }
        }
        cats_h264_video_stats dummy = {0, 0, 0, 0, 0, 0, 0};
        cats_h264__recon1373(rec, cur, NULL, w, h, bx, by, unused, &dummy);
        cats_h264__nz_i1378(nz, mw, mh, bx, by, 16u);
        cats_h264__i16mode1380(nz, mw, mh, bx, by);
        st->b_pcm_blocks++;
      }
      if (bestmode == 5u)cats_h264__direct_fill1477(m0, m1, stride, x, y, dv);
      else {
        cats_h264__mvfill1382(m0, stride, x, y, 4, 4, best0);
        cats_h264__mvfill1382(m1, stride, x, y, 4, 4, best1);
      }
    }
  if (run)cats_h264__ue(&b, run);
  {
    unsigned peak = cats_h264__frame_error1383(cur, rec, w, h, fw, fh);
    if (peak > err) {
      rc = -3;
      goto done;
    }
    if (peak > st->max_sample_error)st->max_sample_error = peak;
  }
  cats_h264__end(&b);
  *nn = 0;
  if (b.bad || cats_h264__nal(nal, nalcap, nn, 1, rb, b.pos / 8u))goto done;
  nal[4] = 1; /* non-reference B picture */
  st->b_frames++;
  st->b_temporal_slices += !spatial;
  rc = 0;
done: free(rec);
  free(nz);
  free(m0);
  free(m1);
  return rc;
}

/* Compare complete escaped NAL sizes. B pictures are non-reference, so
 * changing the slice direct flag cannot alter any later picture reference. */
static inline int cats_h264__encode_bselect1477(const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, unsigned tb, unsigned td, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned radius, unsigned err, unsigned qp, uint8_t *rb, size_t rbcap, uint8_t *nal, size_t nalcap, size_t *nn, cats_h264_b_stats *st)
{
  cats_h264_b_stats a = *st, b = *st;
  size_t n = 0, m = 0;
  uint8_t *alt = (uint8_t*)malloc(nalcap);
  if (!alt)return -2;
  int rc = cats_h264__encode_b1477(cur, r0, r1, col, 1, tb, td, w, h, fn, poc, radius, err, qp, rb, rbcap, nal, nalcap, &n, &a);
  if (!rc)rc = cats_h264__encode_b1477(cur, r0, r1, col, 0, tb, td, w, h, fn, poc, radius, err, qp, rb, rbcap, alt, nalcap, &m, &b);
  if (!rc) {
    if (m < n) {
      memcpy(nal, alt, m);
      *nn = m;
      *st = b;
    } else {
      *nn = n;
      *st = a;
    }
  }
  free(alt);
  return rc;
}

/* Packed planar YUV420 frames. frame_stride may include trailing padding.
 * input_bytes bounds all reads. search_radius even 0..32 luma samples.
 * max_error is a per-visible-sample absolute error limit (0..255).
 * maximum_bytes=0 permits unrestricted allocation. Output is caller-owned;
 * failures leave output NULL, size=0, stats zero. */
static inline int cats_h264__encode_video1473(const uint8_t *input, size_t input_bytes, size_t frame_stride,
    unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, size_t maximum_bytes,
    uint8_t **output, size_t *size, cats_h264_video_stats *stats, unsigned fractional, const uint8_t *frame_qp, unsigned adaptive_qp, unsigned main_profile, unsigned bframes, cats_h264_b_stats *bstats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (bstats)memset(bstats, 0, sizeof(*bstats));
  if (!input || !output || !size || !frames || !w || !h || w > 3840u || h > 2160u || (w & 1u) || (h & 1u) || !gop || gop > 16u || search_radius > 32u || (search_radius & 1u) || max_error > 255u)return -1;
  size_t ybytes = (size_t)w * h, fb = ybytes + ybytes / 2u;
  if (frame_stride < fb || input_bytes < fb || frames - 1u > (input_bytes - fb) / frame_stride)return -1;
  if (frame_qp)for (size_t f = 0; f < frames; f++)if (frame_qp[f] > 51u)return -1;
  unsigned mw = (w + 15u) / 16u, mh = (h + 15u) / 16u;
  size_t blocks = (size_t)mw * mh, rbcap = blocks * 400u+128u, nalcap = rbcap + rbcap / 2u+16u, used = 0, cap = 0;
  uint8_t *out = NULL,*rb = (uint8_t*)malloc(rbcap),*nal = (uint8_t*)malloc(nalcap);
  cats_h264__mv1373 *mv = (cats_h264__mv1373*)malloc(blocks * 16u * sizeof(*mv));
  size_t padded = blocks * 384u;
  uint8_t *prev = (uint8_t*)malloc(padded),*recon = (uint8_t*)malloc(padded);
  uint8_t *nz = (uint8_t*)malloc(blocks * 40u);
  int deblock = (adaptive_qp & 64u) != 0u;
  uint8_t *dbqp = deblock ? (uint8_t*)malloc(blocks) : NULL,*dbtype = deblock ? (uint8_t*)malloc(blocks) : NULL;
  cats_h264_video_stats st = {0, 0, 0, 0, 0, 0, 0};
  cats_h264_b_stats bs;
  memset(&bs, 0, sizeof(bs));
  unsigned anchor_num = 0;
  int rc = -2;
  if (!rb || !nal || !mv || !prev || !recon || !nz || (deblock && (!dbqp || !dbtype)))goto done;
  for (size_t f = 0; f < frames; f++) {
    size_t anchor = f;
    if (bframes && f % gop) {
      size_t ahead = gop - 1u-f % gop;
      if (ahead > bframes)ahead = bframes;
      if (ahead > frames - 1u-f)ahead = frames - 1u-f;
      anchor = f + ahead;
    }
    unsigned fn = (unsigned)(f % gop);
    if (main_profile) {
      if (!fn) {
        anchor_num = 0;
        bs.gops_by_bframes[bframes]++;
      } else fn = ++anchor_num;
    }
    const uint8_t *cur = input + anchor * frame_stride;
    unsigned qp = frame_qp ? frame_qp[anchor] : 26u, qpc = cats_h264__qpc1377(qp), prior_peak = st.max_sample_error;
    if (deblock)st.max_sample_error = 0;
    if (!fn && (adaptive_qp & 2u)) {
      size_t nn = 0;
      static const uint8_t aud_i[] = {0, 0, 0, 1, 9, 0x10};
      if (cats_h264__encode_idr1378(cur, w, h, qp, max_error, (unsigned)(st.idr_frames & 1u), prev, nz, rb, rbcap, nal, nalcap, &nn, &st, adaptive_qp & 12u, (unsigned)deblock, main_profile) || cats_h264__append1373(&out, &used, &cap, aud_i, sizeof(aud_i), maximum_bytes) || cats_h264__append1373(&out, &used, &cap, nal, nn, maximum_bytes))goto done;
      if (deblock) {
        unsigned peak = cats_h264__frame_error1383(cur, prev, w, h, mw * 16u, mh * 16u);
        if (peak > max_error) {
          rc = -3;
          goto done;
        }
        st.max_sample_error = peak > prior_peak ? peak : prior_peak;
      }
      st.idr_frames++;
      continue;
    }
    if (!fn) {
      const uint8_t *p[3] = {cur, cur + ybytes, cur + ybytes + ybytes / 4u};
      size_t s[3] = {w, w / 2u, w / 2u}, cnt[3] = {ybytes, ybytes / 4u, ybytes / 4u};
      uint8_t *idr = NULL;
      size_t n = 0;
      if (cats_h264__encode_idr_v1373(p, s, cnt, w, h, maximum_bytes ? maximum_bytes - used : 0u, &idr, &n, 3u, (unsigned)(st.idr_frames & 1u)))goto done;
      static const uint8_t aud_i[] = {0, 0, 0, 1, 9, 0x10};
      int e = cats_h264__append1373(&out, &used, &cap, aud_i, sizeof(aud_i), maximum_bytes);
      if (!e)e = cats_h264__append1373(&out, &used, &cap, idr, n, maximum_bytes);
      free(idr);
      if (e)goto done;
      cats_h264__mv1373 pcm = {0, 0, -1};
      for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++)cats_h264__recon1373(prev, cur, NULL, w, h, bx, by, pcm, &st);
      st.idr_frames++;
      continue;
    }
    const uint8_t *ref = prev;
    cats_h264__mvreset1382(mv, blocks * 16u);
    cats_h264__bits b = {rb, rbcap, 0, 0};
    unsigned run = 0;
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, 0);
    cats_h264__put(&b, 4, fn);
    if (main_profile)cats_h264__put(&b, 6, (unsigned)(2u * (anchor % gop)));
    cats_h264__put(&b, 3, 0);
    cats_h264__se1373(&b, (int)qp - 26);
    cats_h264__ue(&b, deblock ? 0u : 1u);
    if (deblock) {
      cats_h264__se1373(&b, 0);
      cats_h264__se1373(&b, 0);
    }
    for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
        size_t mi = (size_t)by * mw + bx;
        if (deblock && max_error == 0u) {
          cats_h264__ue(&b, run);
          run = 0;
          cats_h264__ue(&b, 30);
          cats_h264__align(&b);
          if (b.bad || rbcap - b.pos / 8u < 384u)goto done;
          for (unsigned c = 0; c < 3u; c++) {
            unsigned bs = c ? 8u : 16u, cw = c ? w / 2u : w, ch = c ? h / 2u : h;
            size_t off = c ? ybytes + (c - 1u) * ybytes / 4u : 0u;
            for (unsigned yy = 0; yy < bs; yy++)for (unsigned xx = 0; xx < bs; xx++) {
                rb[b.pos / 8u] = (uint8_t)cats_h264__sample(cur + off, cw, cw, ch, bx * bs + xx, by * bs + yy);
                b.pos += 8u;
              }
          }
          cats_h264__mv1373 iv = {0, 0, -1};
          cats_h264__mvfill1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, iv);
          cats_h264__recon1373(recon, cur, NULL, w, h, bx, by, iv, &st);
          cats_h264__nzmb1374(nz, mw * 4u, bx, by, 16u);
          cats_h264__cnz1376(nz, mw, mh, bx, by, 16u);
          dbtype[mi] = 2u;
          dbqp[mi] = 0u;
          st.pcm_blocks++;
          continue;
        }
        cats_h264__mv1373 p = cats_h264__mvp1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, 0), sk = cats_h264__mvp1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, 1), v = {0, 0, -1};
        if ((fractional ? cats_h264__match1374(cur, ref, w, h, bx, by, sk.x, sk.y, max_error) : cats_h264__match1373(cur, ref, w, h, bx, by, sk.x / 4, sk.y / 4, max_error))) {
          cats_h264__mvfill1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, sk);
          cats_h264__recon1373(recon, cur, ref, w, h, bx, by, sk, &st);
          cats_h264__nzmb1374(nz, mw * 4u, bx, by, 0u);
          cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
          if (adaptive_qp & 16u)cats_h264__i16mode1380(nz, mw, mh, bx, by);
          if (deblock) {
            dbtype[mi] = 0u;
            dbqp[mi] = (uint8_t)qp;
          }
          run++;
          st.skip_blocks++;
          continue;
        }
        if ((fractional ? cats_h264__match1374(cur, ref, w, h, bx, by, p.x, p.y, max_error) : cats_h264__match1373(cur, ref, w, h, bx, by, p.x / 4, p.y / 4, max_error)))v = p;
        else if (cats_h264__match1373(cur, ref, w, h, bx, by, 0, 0, max_error))v.ref = 0;
        else for (int r = 2; r <= (int)search_radius && v.ref < 0; r += 2)for (int dy = -r; dy <= r && v.ref < 0; dy += 2)for (int dx = -r; dx <= r; dx += 2) {
                if (dx != -r && dx != r && dy != -r && dy != r)continue;
                if (cats_h264__match1373(cur, ref, w, h, bx, by, dx, dy, max_error)) {
                  v.x = dx * 4;
                  v.y = dy * 4;
                  v.ref = 0;
                  break;
                }
              }
        if (fractional && v.ref < 0 && search_radius)v = cats_h264__search1374(cur, ref, w, h, bx, by, search_radius, max_error);
        int levels[16], ac[256], residual = 0;
        cats_h264__chroma1376 chroma;
        unsigned mask = 15u, mbqp = qp;
        if (fractional && v.ref < 0 && qp == 26u) {
          cats_h264__mv1373 zero = {0, 0, 0};
          if (cats_h264__try_dc1374(cur, ref, w, h, bx, by, p, max_error, levels)) {
            v = p;
            residual = 1;
          } else if ((p.x || p.y) && cats_h264__try_dc1374(cur, ref, w, h, bx, by, zero, max_error, levels)) {
            v = zero;
            residual = 1;
          } else if (fractional > 1u) {
            if (cats_h264__try_ac1375(cur, ref, w, h, bx, by, p, max_error, ac)) {
              v = p;
              residual = 2;
            } else if ((p.x || p.y) && cats_h264__try_ac1375(cur, ref, w, h, bx, by, zero, max_error, ac)) {
              v = zero;
              residual = 2;
            }
          }
        }
        if (fractional > 2u && v.ref < 0) {
          cats_h264__mv1373 zero = {0, 0, 0};
          if (cats_h264__try_luma1377(cur, ref, w, h, bx, by, p, max_error, ac, qp) && cats_h264__try_chroma1377(cur, ref, w, h, bx, by, p, max_error, &chroma, qpc)) {
            v = p;
            residual = 3;
          } else if ((p.x || p.y) && cats_h264__try_luma1377(cur, ref, w, h, bx, by, zero, max_error, ac, qp) && cats_h264__try_chroma1377(cur, ref, w, h, bx, by, zero, max_error, &chroma, qpc)) {
            v = zero;
            residual = 3;
          }
        }
        if (residual >= 2) {
          uint8_t tmp[512];
          cats_h264__bits trial = {tmp, sizeof(tmp), 0, 0};
          mask = cats_h264__mask1375(ac);
          cats_h264__write_mb1375(&trial, nz, mw * 4u, bx, by, ac, mask);
          if (residual == 3) {
            mask |= cats_h264__cmask1376(&chroma);
            cats_h264__write_chroma1376(&trial, nz, mw, mh, bx, by, &chroma, mask & 48u);
          }
          if (trial.bad || trial.pos >= 3000u) {
            residual = 0;
            v.ref = -1;
            v.x = v.y = 0;
          }
        }
        /* If the current QP cannot encode a bounded-error residual economically,
         * try nearby quantizers before falling back to PCM. QP changes are only
         * committed when a nonzero CBP is emitted. */
        if ((adaptive_qp & 1u) && v.ref < 0) {
          static const int offsets[] = {-6, 6, -12, 12, -18, 18, -24, 24};
          size_t best = 3000u;
          int trial_ac[256];
          cats_h264__chroma1376 trial_ch;
          cats_h264__mv1373 zero = {0, 0, 0};
          for (unsigned j = 0; j < sizeof(offsets) / sizeof(offsets[0]); j++) {
            int cq = (int)qp + offsets[j];
            if (cq < 0 || cq > 51)continue;
            unsigned qc = cats_h264__qpc1377((unsigned)cq);
            for (unsigned k = 0; k < ((p.x || p.y) ? 2u : 1u); k++) {
              cats_h264__mv1373 cand = k ? zero : p;
              if (!cats_h264__try_luma1377(cur, ref, w, h, bx, by, cand, max_error, trial_ac, (unsigned)cq) || !cats_h264__try_chroma1377(cur, ref, w, h, bx, by, cand, max_error, &trial_ch, qc))continue;
              unsigned cm = cats_h264__mask1375(trial_ac) | cats_h264__cmask1376(&trial_ch);
              if (!cm)continue;
              uint8_t tmp[512];
              cats_h264__bits trial = {tmp, sizeof(tmp), 0, 0};
              int d = cq - (int)qp;
              if (d > 25)d -= 52;
              if (d < -26)d += 52;
              cats_h264__se1373(&trial, cand.x - p.x);
              cats_h264__se1373(&trial, cand.y - p.y);
              cats_h264__ue(&trial, cats_h264__cbpenc1376(cm));
              cats_h264__se1373(&trial, d);
              cats_h264__write_mb1375(&trial, nz, mw * 4u, bx, by, trial_ac, cm & 15u);
              cats_h264__write_chroma1376(&trial, nz, mw, mh, bx, by, &trial_ch, cm & 48u);
              if (!trial.bad && trial.pos < best) {
                best = trial.pos;
                memcpy(ac, trial_ac, sizeof(ac));
                chroma = trial_ch;
                mask = cm;
                mbqp = (unsigned)cq;
                v = cand;
                residual = 3;
              }
            }
          }
        }
        int mb_delta = (int)mbqp - (int)qp;
        if (mb_delta > 25)mb_delta -= 52;
        if (mb_delta < -26)mb_delta += 52;
        /* Compare nonzero residual inter and PCM against P-intra syntax. */
        if ((adaptive_qp & 16u) && (v.ref < 0 || residual)) {
          size_t limit = 3072u;
          uint8_t tmp[512];
          cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
          if (v.ref == 0) {
            cats_h264__ue(&t, 0);
            cats_h264__se1373(&t, v.x - p.x);
            cats_h264__se1373(&t, v.y - p.y);
            cats_h264__ue(&t, cats_h264__cbpenc1376(mask));
            if (mask) {
              cats_h264__se1373(&t, mb_delta);
              if (residual >= 2)cats_h264__write_mb1375(&t, nz, mw * 4u, bx, by, ac, mask & 15u);
              else cats_h264__write_dc1374(&t, nz, mw * 4u, bx, by, levels);
              if (residual == 3)cats_h264__write_chroma1376(&t, nz, mw, mh, bx, by, &chroma, mask & 48u);
            }
            if (!t.bad)limit = t.pos;
          }
          cats_h264__candidate1382 part;
          part.bits = limit;
          size_t prior_limit = limit;
          if ((adaptive_qp & 32u) && search_radius) {
            cats_h264__try_parts1382(&part, recon, nz, mv, cur, ref, w, h, bx, by, qp, max_error, search_radius, limit);
            limit = part.bits;
          }
          uint8_t intra[512];
          cats_h264__bits ib = {intra, sizeof(intra), 0, 0};
          if (cats_h264__try_p_intra1381(&ib, recon, nz, cur, w, h, bx, by, qp, max_error, limit)) {
            cats_h264__ue(&b, run);
            run = 0;
            for (size_t k = 0; k < ib.pos; k++)cats_h264__put(&b, 1, (intra[k / 8] >> (7 - (k & 7))) & 1);
            cats_h264__mv1373 intra_mv = {0, 0, -1};
            cats_h264__mvfill1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, intra_mv);
            if (deblock) {
              dbtype[mi] = 1u;
              dbqp[mi] = (uint8_t)qp;
            }
            cats_h264__error1374(recon, cur, w, h, bx, by, &st);
            continue;
          }
          if (part.bits < prior_limit) {
            cats_h264__ue(&b, run);
            run = 0;
            for (size_t k = 0; k < part.bits; k++)cats_h264__put(&b, 1, (part.data[k / 8] >> (7 - (k & 7))) & 1);
            cats_h264__mbstate1380(recon, nz, mw, mh, bx, by, part.state, 1);
            cats_h264__gridmb1382(mv, mw * 4u, bx, by, part.mv, 1);
            if (deblock) {
              dbtype[mi] = 0u;
              dbqp[mi] = (uint8_t)qp;
            }
            cats_h264__error1374(recon, cur, w, h, bx, by, &st);
            st.motion_blocks++;
            st.residual_blocks += part.residual;
            continue;
          }
        }
        if (adaptive_qp & 16u)cats_h264__i16mode1380(nz, mw, mh, bx, by);
        if (residual && mask) {
          qp = mbqp;
          qpc = cats_h264__qpc1377(qp);
        }
        cats_h264__ue(&b, run);
        run = 0;
        cats_h264__mvfill1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, v);
        if (residual) {
          cats_h264_video_stats ignored = {0, 0, 0, 0, 0, 0, 0};
          cats_h264__recon1373(recon, cur, ref, w, h, bx, by, v, &ignored);
          if (residual >= 2) {
            cats_h264__add_mb1377(recon, mw * 16u, bx, by, ac, qp);
            if (residual == 3 && cats_h264__add_chroma1377(recon, mw * 16u, mh * 16u, bx, by, &chroma, qpc))goto done;
          } else cats_h264__add_dc1374(recon, mw * 16u, bx, by, levels);
          cats_h264__error1374(recon, cur, w, h, bx, by, &st);
        } else cats_h264__recon1373(recon, cur, ref, w, h, bx, by, v, &st);
        if (deblock) {
          dbtype[mi] = (uint8_t)(v.ref == 0 ? 0u : 2u);
          dbqp[mi] = (uint8_t)(v.ref == 0 ? qp : 0u);
        }
        if (v.ref == 0) {
          cats_h264__ue(&b, 0);
          cats_h264__se1373(&b, v.x - p.x);
          cats_h264__se1373(&b, v.y - p.y);
          if (residual) {
            cats_h264__ue(&b, cats_h264__cbpenc1376(mask));
            if (mask) {
              cats_h264__se1373(&b, mb_delta);
              if (residual >= 2)cats_h264__write_mb1375(&b, nz, mw * 4u, bx, by, ac, mask & 15u);
              else cats_h264__write_dc1374(&b, nz, mw * 4u, bx, by, levels);
              if (residual == 3)cats_h264__write_chroma1376(&b, nz, mw, mh, bx, by, &chroma, mask & 48u);
              st.residual_blocks++;
            }
            if (residual != 3)cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
          } else {
            cats_h264__ue(&b, 0);
            cats_h264__nzmb1374(nz, mw * 4u, bx, by, 0u);
            cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
          }
          st.motion_blocks++;
        } else {
          cats_h264__ue(&b, 30);
          cats_h264__align(&b);
          if (b.bad || rbcap - b.pos / 8u < 384u)goto done;
          for (unsigned c = 0; c < 3u; c++) {
            unsigned bs = c ? 8u : 16u, cw = c ? w / 2u : w, ch = c ? h / 2u : h;
            size_t off = c ? ybytes + (c - 1u) * ybytes / 4u : 0u;
            for (unsigned yy = 0; yy < bs; yy++)for (unsigned xx = 0; xx < bs; xx++) {
                rb[b.pos / 8u] = (uint8_t)cats_h264__sample(cur + off, cw, cw, ch, bx * bs + xx, by * bs + yy);
                b.pos += 8u;
              }
          }
          cats_h264__nzmb1374(nz, mw * 4u, bx, by, 16u);
          cats_h264__cnz1376(nz, mw, mh, bx, by, 16);
          st.pcm_blocks++;
        }
      }
    if (run)cats_h264__ue(&b, run);
    cats_h264__end(&b);
    size_t nn = 0;
    static const uint8_t aud_p[] = {0, 0, 0, 1, 9, 0x30};
    if (b.bad || cats_h264__nal(nal, nalcap, &nn, 1, rb, b.pos / 8u) || cats_h264__append1373(&out, &used, &cap, aud_p, sizeof(aud_p), maximum_bytes) || cats_h264__append1373(&out, &used, &cap, nal, nn, maximum_bytes))goto done;
    if (deblock) {
      cats_h264__deblock1383(recon, mw * 16u, mh * 16u, mw, mh, mv, nz, dbqp, dbtype, 0, 0);
      unsigned peak = cats_h264__frame_error1383(cur, recon, w, h, mw * 16u, mh * 16u);
      if (peak > max_error) {
        rc = -3;
        goto done;
      }
      st.max_sample_error = peak > prior_peak ? peak : prior_peak;
    }
    if (bframes) {
      static const uint8_t aud_b[] = {0, 0, 0, 1, 9, 0x50};
      for (size_t k = f; k < anchor; k++) {
        size_t bn = 0;
        int e = cats_h264__encode_bselect1477(input + k * frame_stride, prev, recon, mv, (unsigned)(2u * (k - f + 1u)), (unsigned)(2u * (anchor - f + 1u)), w, h, (fn + 1u) & 15u, (unsigned)(2u * (k % gop)), search_radius, max_error, frame_qp ? frame_qp[k] : 26u, rb, rbcap, nal, nalcap, &bn, &bs);
        if (e) {
          rc = e;
          goto done;
        }
        if (cats_h264__append1373(&out, &used, &cap, aud_b, sizeof(aud_b), maximum_bytes) || cats_h264__append1373(&out, &used, &cap, nal, bn, maximum_bytes))goto done;
      }
      f = anchor;
    }
    uint8_t *swap = prev;
    prev = recon;
    recon = swap;
    st.p_frames++;
  }
  *output = out;
  out = NULL;
  *size = used;
  if (stats) * stats = st;
  if (bstats) {
    bs.anchors = st;
    if (st.max_sample_error > bs.max_sample_error)bs.max_sample_error = st.max_sample_error;
    *bstats = bs;
  }
  rc = 0;
done: free(out);
  free(rb);
  free(nal);
  free(mv);
  free(prev);
  free(recon);
  free(nz);
  free(dbqp);
  free(dbtype);
  return rc;
}
static inline int cats_h264__encode_video1377(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats, unsigned fractional, const uint8_t *frame_qp, unsigned adaptive_qp)
{
  return cats_h264__encode_video1473(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, fractional, frame_qp, adaptive_qp, 0, 0, NULL);
}
/* B count 1..3, closed GOP 3..16 (display order input), one nonreference
 * B layer, progressive 8-bit 4:2:0, Main profile, Annex B. QP array optional.
 * The existing Baseline encoder and decoder APIs are unchanged. */
static inline int cats_h264_encode_video_b_v1473(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_b_stats *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!bframes || bframes > 3u || gop < 3u || gop > 16u || bframes >= gop - 1u || (frame_qp && qp_count < frames) || (!frame_qp && qp_count))return -1;
  return cats_h264__encode_video1473(input, input_bytes, frame_stride, w, h, frames, gop, radius, max_error, maximum_bytes, output, size, NULL, 3u, frame_qp, 63u, 1, bframes, stats);
}
/* Adaptive closed GOP selection. Compare the actual complete Annex B byte
 * counts of Main I/P and each allowed B schedule; keep the smaller one.
 * Each trial uses identical per-picture QP and error limits. No external SDK.
 * More CPU, but only one GOP's candidates are retained at a time. */
static inline int cats_h264_encode_video_b_auto_v1473(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_b_stats *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || !frames || !w || !h || w > 3840u || h > 2160u || (w & 1u) || (h & 1u) || gop < 3u || gop > 16u || max_bframes > 3u || max_bframes >= gop - 1u || radius > 32u || (radius & 1u) || max_error > 255u || (frame_qp && qp_count < frames) || (!frame_qp && qp_count))return -1;
  size_t fb = (size_t)w * h * 3u / 2u;
  if (frame_stride < fb || input_bytes < fb || frames - 1u > (input_bytes - fb) / frame_stride)return -1;
  if (frame_qp)for (size_t f = 0; f < frames; f++)if (frame_qp[f] > 51u)return -1;
  size_t used = 0, cap = 0;
  uint8_t *out = NULL,*winner = NULL,*candidate = NULL;
  cats_h264_b_stats total;
  memset(&total, 0, sizeof(total));
  int rc = -2;
  for (size_t f = 0; f < frames;) {
    size_t count = frames - f;
    if (count > gop)count = gop;
    unsigned maxb = max_bframes;
    if (count < 3u)maxb = 0;
    else if (maxb > count - 2u)maxb = (unsigned)(count - 2u);
    cats_h264_b_stats win, trial;
    size_t best = SIZE_MAX;
    unsigned chosen = 0;
    for (unsigned b = 0; b <= maxb; b++) {
      size_t n = 0;
      int e = cats_h264__encode_video1473(input + f * frame_stride, input_bytes - f * frame_stride, frame_stride, w, h, count, gop, radius, max_error, 0, &candidate, &n, NULL, 3u, frame_qp ? frame_qp + f : NULL, 63u, 1, b, &trial);
      if (e) {
        rc = e;
        goto done;
      }
      if (n < best) {
        free(winner);
        winner = candidate;
        candidate = NULL;
        best = n;
        win = trial;
        chosen = b;
      }
      free(candidate);
      candidate = NULL;
    }
    if (cats_h264__append1373(&out, &used, &cap, winner, best, maximum_bytes))goto done;
    free(winner);
    winner = NULL;
    total.anchors.idr_frames += win.anchors.idr_frames;
    total.anchors.p_frames += win.anchors.p_frames;
    total.anchors.skip_blocks += win.anchors.skip_blocks;
    total.anchors.motion_blocks += win.anchors.motion_blocks;
    total.anchors.pcm_blocks += win.anchors.pcm_blocks;
    total.anchors.residual_blocks += win.anchors.residual_blocks;
    if (win.anchors.max_sample_error > total.anchors.max_sample_error)total.anchors.max_sample_error = win.anchors.max_sample_error;
    total.b_spatial_nonzero_blocks += win.b_spatial_nonzero_blocks;
    total.b_temporal_direct_blocks += win.b_temporal_direct_blocks;
    total.b_temporal_slices += win.b_temporal_slices;
    total.b_skip_blocks += win.b_skip_blocks;
    total.b_direct_blocks += win.b_direct_blocks;
    total.b_frames += win.b_frames;
    total.b_l0_blocks += win.b_l0_blocks;
    total.b_l1_blocks += win.b_l1_blocks;
    total.b_bi_blocks += win.b_bi_blocks;
    total.b_intra_blocks += win.b_intra_blocks;
    total.b_pcm_blocks += win.b_pcm_blocks;
    total.b_residual_blocks += win.b_residual_blocks;
    total.b_nonzero_mv_blocks += win.b_nonzero_mv_blocks;
    total.b_fractional_mv_blocks += win.b_fractional_mv_blocks;
    total.gops_by_bframes[chosen]++;
    if (win.max_sample_error > total.max_sample_error)total.max_sample_error = win.max_sample_error;
    f += count;
  }
  *output = out;
  *size = used;
  out = NULL;
  if (stats) * stats = total;
  rc = 0;
done: free(out);
  free(winner);
  free(candidate);
  return rc;
}
static inline int cats_h264__encode_video1374(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats, unsigned fractional)
{
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, fractional, NULL, 0u);
}
/* Optional array of one QP (0..51) per input frame. IDR remains exact QP26.
 * qp_count must cover every frame; NULL/0 selects QP26. */
static inline int cats_h264_encode_video_qp_v1377(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 0u);
}
/* Like the frame-QP API, additionally trying local QP changes before PCM. */
static inline int cats_h264_encode_video_adaptive_qp_v1377(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 1u);
}
/* I4x4 DC IDR + adaptive P residual. Same hard per-sample error bound. */
static inline int cats_h264_encode_video_intra_v1378(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 3u);
}
static inline int cats_h264_encode_video_directional_v1379(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 7u);
}
static inline int cats_h264_encode_video_mixed_intra_v1380(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 15u);
}
static inline int cats_h264_encode_video_mixed_p_v1381(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 31u);
}
static inline int cats_h264_encode_video_partitions_v1382(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  return cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 63u);
}
/* v1383: standards-based 8-bit 4:2:0 deblocking on both encoder and reference frames.
 * max_error is checked after filtering; if filtering exceeds it, the encoder
 * retries with exact PCM macroblocks (QP=0), preserving the requested bound. */
static inline int cats_h264_encode_video_deblock_v1383(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  if ((frame_qp && qp_count < frames) || (!frame_qp && qp_count)) {
    if (output) * output = NULL;
    if (size) * size = 0;
    if (stats)memset(stats, 0, sizeof(*stats));
    return -1;
  }
  int rc = cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u, frame_qp, 127u);
  if (rc == -3)rc = cats_h264__encode_video1377(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, 0u, maximum_bytes, output, size, stats, 3u, frame_qp, 127u);
  return rc;
}
/* Legacy even-integer search API, byte-compatible. */
static inline int cats_h264_encode_video_bounded_v1373(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  return cats_h264__encode_video1374(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 0u);
}
/* v1374: same bounded-error contract, with odd integer/fractional MVs
 * and limited nonzero luma DC residuals. Recompile clients for expanded stats. */
static inline int cats_h264_encode_video_qpel_v1374(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  return cats_h264__encode_video1374(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 1u);
}
/* Full luma 4x4 coefficient syntax, fixed QP26 and bounded levels. */
static inline int cats_h264_encode_video_cavlc_v1375(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  return cats_h264__encode_video1374(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 2u);
}
/* v1376: native luma and chroma CAVLC residual, QP26. */
static inline int cats_h264_encode_video_cavlc_v1376(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, unsigned max_error, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  return cats_h264__encode_video1374(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, max_error, maximum_bytes, output, size, stats, 3u);
}
/* Lossless convenience wrapper. */
static inline int cats_h264_encode_video_v1373(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned search_radius, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_video_stats *stats)
{
  return cats_h264_encode_video_bounded_v1373(input, input_bytes, frame_stride, w, h, frames, gop, search_radius, 0u, maximum_bytes, output, size, stats);
}
/* Strict decoder for the native Annex B I/P subset, including fractional MV.
 * Requires the native encoder's AUD, periodic SPS/PPS/IDR and single P slice.
 * Does not accept arbitrary AVC streams. Padded reference samples are retained. */
static inline int cats_h264__read_se1374(cats_h264__reader *b)
{
  unsigned u = cats_h264__read_ue(b);
  return u & 1u ? (int)((u + 1u) / 2u) : -(int)(u / 2u);
}
static inline size_t cats_h264__nal_end1374(const uint8_t *p, size_t n, size_t off)
{
  while (off < n && !cats_h264__start(p + off, n - off))off++;
  return off;
}
static inline int cats_h264__unescape1374(const uint8_t *p, size_t n, uint8_t *rb, size_t *len)
{
  unsigned zeros = 0;
  *len = 0;
  while (n && !p[n - 1u])n--;
  if (!n)return -1;
  for (size_t i = 0; i < n; i++) {
    unsigned v = p[i];
    if (zeros == 2u) {
      if (v == 3u) {
        if (i + 1u >= n || p[i + 1u] > 3u)return -1;
        zeros = 0;
        continue;
      }
      if (v <= 2u)return -1;
    }
    rb[(*len)++] = (uint8_t)v;
    zeros = v ? 0u : zeros + 1u;
  }
  return 0;
}
static inline void cats_h264__pred_block1374_w1486(uint8_t *dst, const uint8_t *ref, unsigned fw, unsigned fh, unsigned bx, unsigned by, cats_h264__mv1373 v, const cats_h264__weight1486 *wt)
{
  size_t fy = (size_t)fw * fh;
  for (unsigned c = 0; c < 3; c++) {
    unsigned bs = c ? 8u : 16u, sw = c ? fw / 2u : fw, scale = c ? 8u : 4u;
    size_t off = c ? fy + (c - 1u) * fy / 4u : 0u;
    for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++) {
        unsigned xx = bx * bs + x, yy = by * bs + y;
        dst[off + (size_t)yy * sw + xx] = (uint8_t)cats_h264__qpel1374_w1486(ref, fw, fh, c, (int)(xx * scale) + v.x, (int)(yy * scale) + v.y, wt);
      }
  }
}
static inline void cats_h264__pred_block1374(uint8_t *dst, const uint8_t *ref, unsigned fw, unsigned fh, unsigned bx, unsigned by, cats_h264__mv1373 v)
{
  cats_h264__pred_block1374_w1486(dst, ref, fw, fh, bx, by, v, NULL);
}
static inline int cats_h264__decode_p1473(const uint8_t *rb, size_t len, const uint8_t *ref, uint8_t *recon, cats_h264__mv1373 *mv, uint8_t *nz, uint8_t *mbqp, uint8_t *mbtype, unsigned fw, unsigned fh, unsigned fn, unsigned main_profile, unsigned poc)
{
  cats_h264__reader b = {rb, len, 0, 0};
  unsigned mw = fw / 16u, mh = fh / 16u;
  size_t blocks = (size_t)mw * mh, idx = 0, fy = (size_t)fw * fh;
  if (cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__get(&b, 4) != fn || (main_profile && cats_h264__get(&b, 6) != poc) || cats_h264__get(&b, 3) || b.bad)return -1;
  int delta = cats_h264__read_se1374(&b);
  if (b.bad || delta < -26 || delta > 25)return -1;
  unsigned disable = cats_h264__read_ue(&b);
  if (b.bad || disable > 2u)return -1;
  int offa = 0, offb = 0;
  if (disable != 1u) {
    int a = cats_h264__read_se1374(&b), z = cats_h264__read_se1374(&b);
    if (b.bad || a < -6 || a > 6 || z < -6 || z > 6)return -1;
    offa = a * 2;
    offb = z * 2;
  }
  unsigned qp = (unsigned)(26 + delta), qpc = cats_h264__qpc1377(qp);
  cats_h264__mvreset1382(mv, blocks * 16u);
  while (idx < blocks) {
    unsigned run = cats_h264__read_ue(&b);
    if (b.bad || run > blocks - idx)return -1;
    while (run--) {
      unsigned bx = (unsigned)(idx % mw), by = (unsigned)(idx / mw);
      cats_h264__mv1373 v = cats_h264__mvp1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, 1);
      cats_h264__mvfill1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, v);
      if (mbqp) {
        mbqp[idx] = (uint8_t)qp;
        mbtype[idx] = 0u;
      }
      idx++;
      cats_h264__pred_block1374(recon, ref, fw, fh, bx, by, v);
      {
        cats_h264__nzmb1374(nz, mw * 4u, bx, by, 0u);
        cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
        cats_h264__i16mode1380(nz, mw, mh, bx, by);
      }
    }
    if (idx == blocks)break;
    unsigned bx = (unsigned)(idx % mw), by = (unsigned)(idx / mw), type = cats_h264__read_ue(&b);
    if (b.bad)return -1;
    if (type <= 4u) {
      unsigned sub[4] = {0, 0, 0, 0};
      if (type >= 3u)for (unsigned k = 0; k < 4; k++) {
          sub[k] = cats_h264__read_ue(&b);
          if (b.bad || sub[k] > 3)return -1;
        }
      cats_h264__part1382 parts[16];
      unsigned n = cats_h264__layout1382(type, sub, parts);
      for (unsigned k = 0; k < n; k++) {
        cats_h264__part1382 a = parts[k];
        unsigned x = bx * 4 + a.x, y = by * 4 + a.y;
        cats_h264__mv1373 v = cats_h264__mvp1382(mv, mw * 4u, x, y, a.w, a.h, 0);
        int dx = cats_h264__read_se1374(&b), dy = cats_h264__read_se1374(&b);
        if (b.bad || dx < -256 || dx > 256 || dy < -256 || dy > 256)return -1;
        v.x += dx;
        v.y += dy;
        if (v.x < -128 || v.x > 128 || v.y < -128 || v.y > 128)return -1;
        cats_h264__mvfill1382(mv, mw * 4u, x, y, a.w, a.h, v);
        cats_h264__partpred1382(recon, ref, fw, fh, x, y, a.w, a.h, v);
      }
      unsigned code = cats_h264__read_ue(&b);
      if (b.bad || code >= 48u)return -1;
      unsigned cbp = cats_h264__cbp1376[code];
      if (cbp) {
        int levels[256];
        int md = cats_h264__read_se1374(&b);
        if (b.bad || md < -26 || md > 25)return -1;
        qp = (unsigned)(((int)qp + md + 52) % 52);
        qpc = cats_h264__qpc1377(qp);
        if (cats_h264__read_mb1377(&b, nz, mw * 4u, bx, by, levels, cbp & 15u, qp))return -1;
        cats_h264__add_mb1377(recon, fw, bx, by, levels, qp);
        cats_h264__chroma1376 ch;
        if (cats_h264__read_chroma1376(&b, nz, mw, mh, bx, by, &ch, cbp & 48u) || cats_h264__add_chroma1377(recon, fw, fh, bx, by, &ch, qpc))return -1;
      } else {
        cats_h264__nzmb1374(nz, mw * 4u, bx, by, 0u);
        cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
      }
      cats_h264__i16mode1380(nz, mw, mh, bx, by);
    } else if (type >= 5u && type <= 29u) {
      cats_h264__mv1373 iv = {0, 0, -1};
      cats_h264__mvfill1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, iv);
      if (type == 5u) {
        if (cats_h264__read_i4_1378(&b, recon, nz, mw, mh, bx, by, &qp))return -1;
      } else if (cats_h264__read_i16_1380(&b, recon, nz, mw, mh, bx, by, &qp, type - 5u))return -1;
      qpc = cats_h264__qpc1377(qp);
    } else if (type == 30u) {
      cats_h264__i16mode1380(nz, mw, mh, bx, by);
      while (b.pos & 7u)if (cats_h264__get(&b, 1))return -1;
      if (b.bad || b.pos / 8u > b.n || b.n - b.pos / 8u < 384u)return -1;
      cats_h264__mv1373 iv = {0, 0, -1};
      cats_h264__mvfill1382(mv, mw * 4u, bx * 4u, by * 4u, 4, 4, iv);
      cats_h264__nzmb1374(nz, mw * 4u, bx, by, 16u);
      cats_h264__cnz1376(nz, mw, mh, bx, by, 16);
      for (unsigned c = 0; c < 3; c++) {
        unsigned bs = c ? 8u : 16u, sw = c ? fw / 2u : fw;
        size_t off = c ? fy + (c - 1u) * fy / 4u : 0u;
        for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++) {
            recon[off + (size_t)(by * bs + y)*sw + bx * bs + x] = rb[b.pos / 8u];
            b.pos += 8u;
          }
      }
    } else return -1;
    if (mbqp) {
      size_t mi = (size_t)by * mw + bx;
      if (type <= 4u) {
        mbtype[mi] = 0u;
        mbqp[mi] = (uint8_t)qp;
      } else if (type <= 29u) {
        mbtype[mi] = 1u;
        mbqp[mi] = (uint8_t)qp;
      } else {
        mbtype[mi] = 2u;
        mbqp[mi] = 0u;
      }
    }
    idx++;
  }
  if (!cats_h264__trailing(&b))return -1;
  if (disable != 1u)cats_h264__deblock1383(recon, fw, fh, mw, mh, mv, nz, mbqp, mbtype, offa, offb);
  return 0;
}
static inline int cats_h264__decode_p1374(const uint8_t *rb, size_t len, const uint8_t *ref, uint8_t *recon, cats_h264__mv1373 *mv, uint8_t *nz, uint8_t *mbqp, uint8_t *mbtype, unsigned fw, unsigned fh, unsigned fn)
{
  return cats_h264__decode_p1473(rb, len, ref, recon, mv, nz, mbqp, mbtype, fw, fh, fn, 0, 0);
}
/* Decode the v1373/v1374/v1375 native video subset to tightly packed YUV420.
 * Caller owns output; 0=success, -1=unsupported/malformed, -2=allocation/cap.
 * max_output_bytes and max_frames are independent (0=unlimited). Failure is atomic. */
static inline int cats_h264_decode_video_v1374(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !input_bytes || !output || !size || !width || !height || !frames)return -1;
  uint8_t *out = NULL,*ref = NULL,*recon = NULL,*visible = NULL,*rb = NULL,*idrpad = NULL,*idrvis = NULL,*nz = NULL,*mbqp = NULL,*mbtype = NULL;
  cats_h264__mv1373 *mv = NULL;
  size_t off = 0, used = 0, cap = 0, nframes = 0, fb = 0;
  unsigned w = 0, h = 0, fw = 0, fh = 0, fn = 0;
  int rc = -1;
  while (off < input_bytes) {
    if (max_frames && nframes >= max_frames) {
      rc = -2;
      goto done;
    }
    unsigned sc = cats_h264__start(input + off, input_bytes - off);
    if (!sc || input_bytes - off - sc < 2u || input[off + sc] != 9u)goto done;
    unsigned aud = input[off + sc + 1u];
    if (aud != 0x10u && aud != 0x30u)goto done;
    off += sc + 2u;
    size_t end = off;
    /* Locate the next AUD, not embedded start codes (escaped by encoder). */
    while (end < input_bytes) {
      unsigned ns = cats_h264__start(input + end, input_bytes - end);
      if (!ns || input_bytes - end <= ns)goto done;
      if (input[end + ns] == 9u)break;
      end = cats_h264__nal_end1374(input, input_bytes, end + ns + 1u);
    }
    if (end == off)goto done;
    if (aud == 0x10u) {
      unsigned iw = 0, ih = 0;
      size_t is = 0;
      if (max_output_bytes && used == max_output_bytes) {
        rc = -2;
        goto done;
      }
      int e = cats_h264__decode_idr1374(input + off, end - off, max_output_bytes ? max_output_bytes - used : 0, &idrvis, &is, &iw, &ih, &idrpad);
      if (e) {
        rc = e;
        goto done;
      }
      if (!nframes) {
        w = iw;
        h = ih;
        fb = is;
        fw = (w + 15u) & ~15u;
        fh = (h + 15u) & ~15u;
        recon = (uint8_t*)malloc((size_t)fw * fh * 3u / 2u);
        visible = (uint8_t*)malloc(fb);
        mv = (cats_h264__mv1373*)malloc((size_t)(fw / 4u) * (fh / 4u) * sizeof(*mv));
        nz = (uint8_t*)malloc((size_t)fw * fh * 40u / 256u);
        mbqp = (uint8_t*)malloc((size_t)(fw / 16u) * (fh / 16u));
        mbtype = (uint8_t*)malloc((size_t)(fw / 16u) * (fh / 16u));
        if (!recon || !visible || !mv || !nz || !mbqp || !mbtype) {
          rc = -2;
          goto done;
        }
      } else if (iw != w || ih != h || is != fb)goto done;
      if (cats_h264__append1373(&out, &used, &cap, idrvis, is, max_output_bytes)) {
        rc = -2;
        goto done;
      }
      free(idrvis);
      idrvis = NULL;
      free(ref);
      ref = idrpad;
      idrpad = NULL;
      fn = 0;
    } else {
      if (!nframes || fn >= 15u)goto done;
      fn++;
      unsigned ns = cats_h264__start(input + off, end - off);
      if (!ns || end - off <= ns || input[off + ns] != 0x61u)goto done;
      size_t from = off + ns + 1u, len = 0;
      if (cats_h264__nal_end1374(input, end, from) != end || end == from || end - from > (size_t)fw * fh * 3u+1024u)goto done;
      if (max_output_bytes && fb > max_output_bytes - used) {
        rc = -2;
        goto done;
      }
      rb = (uint8_t*)malloc(end - from);
      if (!rb) {
        rc = -2;
        goto done;
      }
      if (cats_h264__unescape1374(input + from, end - from, rb, &len) || cats_h264__decode_p1374(rb, len, ref, recon, mv, nz, mbqp, mbtype, fw, fh, fn))goto done;
      free(rb);
      rb = NULL;
      size_t fy = (size_t)fw * fh, vy = (size_t)w * h;
      for (unsigned c = 0; c < 3; c++) {
        unsigned cw = c ? w / 2u : w, ch = c ? h / 2u : h, sw = c ? fw / 2u : fw;
        size_t so = c ? fy + (c - 1u) * fy / 4u : 0u, dd = c ? vy + (c - 1u) * vy / 4u : 0u;
        for (unsigned y = 0; y < ch; y++)memcpy(visible + dd + (size_t)y * cw, recon + so + (size_t)y * sw, cw);
      }
      if (cats_h264__append1373(&out, &used, &cap, visible, fb, max_output_bytes)) {
        rc = -2;
        goto done;
      }
      uint8_t *swap = ref;
      ref = recon;
      recon = swap;
    }
    nframes++;
    off = end;
  }
  *output = out;
  out = NULL;
  *size = used;
  *width = w;
  *height = h;
  *frames = nframes;
  rc = 0;
done: free(out);
  free(ref);
  free(recon);
  free(visible);
  free(rb);
  free(idrpad);
  free(idrvis);
  free(mv);
  free(nz);
  free(mbqp);
  free(mbtype);
  return rc;
}
static inline int cats_h264_decode_video_v1375(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}

static inline int cats_h264_decode_video_v1376(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
static inline int cats_h264_decode_video_v1377(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
static inline int cats_h264_decode_video_v1378(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
static inline int cats_h264_decode_video_v1379(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
static inline int cats_h264_decode_video_v1380(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
static inline int cats_h264_decode_video_v1381(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
static inline int cats_h264_decode_video_v1382(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
static inline int cats_h264_decode_video_v1383(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264_decode_video_v1374(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}
/* Strict decoder for the v1473 Main-profile subset. Non-reference B
 * pictures use explicit L0/L1/Bi 16x16, spatial/temporal direct/skip, CAVLC or intra/PCM. */
static inline int cats_h264__decode_b1477(const uint8_t *rb, size_t len, const uint8_t *r0, const uint8_t *r1, uint8_t *rec, cats_h264__mv1373 *m0, cats_h264__mv1373 *m1, const cats_h264__mv1373 *col, unsigned tb, unsigned td, uint8_t *nz, unsigned fw, unsigned fh, unsigned fn, unsigned poc)
{
  cats_h264__reader b = {rb, len, 0, 0};
  unsigned mw = fw / 16u, mh = fh / 16u, stride = mw * 4u;
  size_t blocks = (size_t)mw * mh, fy = (size_t)fw * fh;
  if (cats_h264__read_ue(&b) || cats_h264__read_ue(&b) != 1u || cats_h264__read_ue(&b) || cats_h264__get(&b, 4) != fn || cats_h264__get(&b, 6) != poc)return -1;
  unsigned spatial = cats_h264__get(&b, 1);
  if (cats_h264__get(&b, 3) || (!spatial && (!col || !tb || tb >= td || td > 8u)))return -1;
  int delta = cats_h264__read_se1374(&b);
  if (b.bad || delta < -26 || delta > 25 || cats_h264__read_ue(&b) != 1u)return -1;
  unsigned qp = (unsigned)(26 + delta);
  cats_h264__mvreset1382(m0, blocks * 16u);
  cats_h264__mvreset1382(m1, blocks * 16u);
  memset(nz, 0, blocks * 24u);
  memset(nz + blocks * 24u, 2, blocks * 16u);
  size_t idx = 0;
  while (idx < blocks) {
    unsigned run = cats_h264__read_ue(&b);
    if (b.bad || run > blocks - idx)return -1;
    while (run--) {
      unsigned bx = (unsigned)(idx % mw), by = (unsigned)(idx / mw), peak = 0;
      cats_h264__mv1373 v[8];
      unsigned dm = cats_h264__direct1477(m0, m1, col, stride, bx * 4u, by * 4u, spatial, tb, td, v);
      if (!dm)return -1;
      cats_h264__bpred1477(rec, r0, r0, r1, fw, fh, bx, by, dm, v[0], v[1], v, &peak);
      cats_h264__direct_fill1477(m0, m1, stride, bx * 4u, by * 4u, v);
      cats_h264__nzmb1374(nz, stride, bx, by, 0);
      cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
      cats_h264__i16mode1380(nz, mw, mh, bx, by);
      idx++;
    }
    if (idx == blocks)break;
    unsigned bx = (unsigned)(idx % mw), by = (unsigned)(idx / mw), mode = cats_h264__read_ue(&b);
    if (b.bad)return -1;
    unsigned x = bx * 4u, y = by * 4u;
    cats_h264__mv1373 v[2] = {{0, 0, -1}, {0, 0, -1}}, dv[8];
    cats_h264__mv1373 *maps[2] = {m0, m1};
    unsigned direct = mode == 0u;
    if (mode <= 3u) {
      if (!mode) {
        mode = cats_h264__direct1477(m0, m1, col, stride, x, y, spatial, tb, td, dv);
        if (!mode)return -1;
      } else for (unsigned list = 0; list < 2; list++)if (mode & (1u << list)) {
            v[list] = cats_h264__mvp1382(maps[list], stride, x, y, 4, 4, 0);
            int dx = cats_h264__read_se1374(&b), dy = cats_h264__read_se1374(&b);
            if (b.bad || dx < -256 || dx > 256 || dy < -256 || dy > 256)return -1;
            v[list].x += dx;
            v[list].y += dy;
            if (v[list].x < -128 || v[list].x > 128 || v[list].y < -128 || v[list].y > 128)return -1;
          }
      {
        unsigned peak = 0;
        cats_h264__bpred1477(rec, r0, r0, r1, fw, fh, bx, by, mode, v[0], v[1], direct ? dv : NULL, &peak);
      }
      unsigned code = cats_h264__read_ue(&b);
      if (b.bad || code >= 48u)return -1;
      unsigned cbp = cats_h264__cbp1376[code];
      if (cbp) {
        int md = cats_h264__read_se1374(&b), levels[256];
        if (b.bad || md < -26 || md > 25)return -1;
        qp = (unsigned)(((int)qp + md + 52) % 52);
        if (cats_h264__read_mb1377(&b, nz, stride, bx, by, levels, cbp & 15u, qp))return -1;
        cats_h264__add_mb1377(rec, fw, bx, by, levels, qp);
        cats_h264__chroma1376 ch;
        if (cats_h264__read_chroma1376(&b, nz, mw, mh, bx, by, &ch, cbp & 48u) || cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))return -1;
      } else {
        cats_h264__nzmb1374(nz, stride, bx, by, 0);
        cats_h264__cnz1376(nz, mw, mh, bx, by, 0);
      }
      cats_h264__i16mode1380(nz, mw, mh, bx, by);
    } else if (mode >= 23u && mode <= 47u) {
      if (mode == 23u) {
        if (cats_h264__read_i4_1378(&b, rec, nz, mw, mh, bx, by, &qp))return -1;
      } else if (cats_h264__read_i16_1380(&b, rec, nz, mw, mh, bx, by, &qp, mode - 23u))return -1;
    } else if (mode == 48u) {
      while (b.pos & 7u)if (cats_h264__get(&b, 1))return -1;
      if (b.bad || b.pos / 8u > b.n || b.n - b.pos / 8u < 384u)return -1;
      for (unsigned c = 0; c < 3; c++) {
        unsigned bs = c ? 8u : 16u, sw = c ? fw / 2u : fw;
        size_t off = c ? fy + (c - 1u) * fy / 4u : 0u;
        for (unsigned yy = 0; yy < bs; yy++)for (unsigned xx = 0; xx < bs; xx++) {
            rec[off + (size_t)(by * bs + yy)*sw + bx * bs + xx] = rb[b.pos / 8u];
            b.pos += 8u;
          }
      }
      cats_h264__nz_i1378(nz, mw, mh, bx, by, 16u);
      cats_h264__i16mode1380(nz, mw, mh, bx, by);
    } else return -1;
    if (direct)cats_h264__direct_fill1477(m0, m1, stride, x, y, dv);
    else {
      cats_h264__mvfill1382(m0, stride, x, y, 4, 4, v[0]);
      cats_h264__mvfill1382(m1, stride, x, y, 4, 4, v[1]);
    }
    idx++;
  }
  return cats_h264__trailing(&b) ? 0 : -1;
}
static inline int cats_h264__decode_b1473(const uint8_t *rb, size_t len, const uint8_t *r0, const uint8_t *r1, uint8_t *rec, cats_h264__mv1373 *m0, cats_h264__mv1373 *m1, uint8_t *nz, unsigned fw, unsigned fh, unsigned fn, unsigned poc)
{
  return cats_h264__decode_b1477(rb, len, r0, r1, rec, m0, m1, NULL, 0, 0, nz, fw, fh, fn, poc);
}
static inline int cats_h264__append_visible1473(uint8_t **out, size_t *used, size_t *cap, const uint8_t *pic, unsigned w, unsigned h, unsigned fw, unsigned fh, uint8_t *visible, size_t limit)
{
  size_t fy = (size_t)fw * fh, vy = (size_t)w * h;
  for (unsigned c = 0; c < 3; c++) {
    unsigned cw = c ? w / 2u : w, ch = c ? h / 2u : h, sw = c ? fw / 2u : fw;
    size_t so = c ? fy + (c - 1u) * fy / 4u : 0, dd = c ? vy + (c - 1u) * vy / 4u : 0;
    for (unsigned y = 0; y < ch; y++)memcpy(visible + dd + (size_t)y * cw, pic + so + (size_t)y * sw, cw);
  }
  return cats_h264__append1373(out, used, cap, visible, vy + vy / 2u, limit);
}
/* Reorders the bounded one-layer B schedule into display order. The input
 * must use the exact SPS/PPS/AUD and picture subset emitted by v1473.
 * Independent caps are enforced before any published output. */
static inline int cats_h264_decode_video_b_v1473(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !input_bytes || !output || !size || !width || !height || !frames)return -1;
  uint8_t *out = NULL,*r0 = NULL,*r1 = NULL,*rec = NULL,*visible = NULL,*rb = NULL,*idrvis = NULL,*idrpad = NULL,*nz = NULL,*dbqp = NULL,*dbtype = NULL;
  cats_h264__mv1373 *m0 = NULL,*m1 = NULL,*col = NULL;
  size_t off = 0, used = 0, cap = 0, nframes = 0, fb = 0;
  unsigned w = 0, h = 0, fw = 0, fh = 0, fn = 0, poc0 = 0, poc1 = 0, next = 0, pending = 0;
  int rc = -1;
  while (off < input_bytes) {
    if (max_frames && nframes >= max_frames) {
      rc = -2;
      goto done;
    }
    unsigned sc = cats_h264__start(input + off, input_bytes - off);
    if (!sc || input_bytes - off - sc < 2u || input[off + sc] != 9u)goto done;
    unsigned aud = input[off + sc + 1u];
    if (aud != 0x10u && aud != 0x30u && aud != 0x50u)goto done;
    off += sc + 2u;
    size_t end = off;
    while (end < input_bytes) {
      unsigned ns = cats_h264__start(input + end, input_bytes - end);
      if (!ns || input_bytes - end <= ns)goto done;
      if (input[end + ns] == 9u)break;
      end = cats_h264__nal_end1374(input, input_bytes, end + ns + 1u);
    }
    if (end == off)goto done;
    if (aud != 0x50u && pending) {
      if (next != poc1)goto done;
      if (cats_h264__append_visible1473(&out, &used, &cap, r1, w, h, fw, fh, visible, max_output_bytes)) {
        rc = -2;
        goto done;
      }
      uint8_t *sw = r0;
      r0 = r1;
      r1 = sw;
      poc0 = poc1;
      pending = 0;
    }
    if (aud == 0x10u) {
      unsigned iw = 0, ih = 0;
      size_t is = 0;
      if (max_output_bytes && used == max_output_bytes) {
        rc = -2;
        goto done;
      }
      int e = cats_h264__decode_idr1473(input + off, end - off, max_output_bytes ? max_output_bytes - used : 0, &idrvis, &is, &iw, &ih, &idrpad, 1);
      if (e) {
        rc = e;
        goto done;
      }
      if (!nframes) {
        w = iw;
        h = ih;
        fb = is;
        fw = (w + 15u) & ~15u;
        fh = (h + 15u) & ~15u;
        size_t blocks = (size_t)(fw / 16u) * (fh / 16u);
        r1 = (uint8_t*)malloc(blocks * 384u);
        rec = (uint8_t*)malloc(blocks * 384u);
        visible = (uint8_t*)malloc(fb);
        m0 = (cats_h264__mv1373*)malloc(blocks * 16u * sizeof(*m0));
        m1 = (cats_h264__mv1373*)malloc(blocks * 16u * sizeof(*m1));
        col = (cats_h264__mv1373*)malloc(blocks * 16u * sizeof(*col));
        nz = (uint8_t*)malloc(blocks * 40u);
        dbqp = (uint8_t*)malloc(blocks);
        dbtype = (uint8_t*)malloc(blocks);
        if (!r1 || !rec || !visible || !m0 || !m1 || !col || !nz || !dbqp || !dbtype) {
          rc = -2;
          goto done;
        }
      } else if (iw != w || ih != h || is != fb)goto done;
      if (cats_h264__append1373(&out, &used, &cap, idrvis, is, max_output_bytes)) {
        rc = -2;
        goto done;
      }
      free(idrvis);
      idrvis = NULL;
      free(r0);
      r0 = idrpad;
      idrpad = NULL;
      fn = poc0 = 0;
    } else {
      if (!nframes)goto done;
      unsigned ns = cats_h264__start(input + off, end - off);
      if (!ns || end - off <= ns || input[off + ns] != (aud == 0x30u ? 0x61u : 0x01u))goto done;
      size_t from = off + ns + 1u, len = 0;
      if (cats_h264__nal_end1374(input, end, from) != end || end == from || end - from > (size_t)fw * fh * 3u+1024u)goto done;
      if (max_output_bytes && (fb > max_output_bytes - used || (aud == 0x50u && fb > max_output_bytes - used - fb))) {
        rc = -2;
        goto done;
      }
      rb = (uint8_t*)malloc(end - from);
      if (!rb) {
        rc = -2;
        goto done;
      }
      if (cats_h264__unescape1374(input + from, end - from, rb, &len))goto done;
      if (aud == 0x30u) {
        if (fn >= 15u)goto done;
        fn++;
        cats_h264__reader b = {rb, len, 0, 0};
        if (cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__get(&b, 4) != fn)goto done;
        poc1 = cats_h264__get(&b, 6);
        if (b.bad || poc1 > 30u || (poc1 & 1u) || poc1 <= poc0 || poc1 - poc0 > 8u)goto done;
        if (cats_h264__decode_p1473(rb, len, r0, r1, col, nz, dbqp, dbtype, fw, fh, fn, 1, poc1))goto done;
        next = poc0 + 2u;
        pending = 1;
      } else {
        if (!pending || next >= poc1 || cats_h264__decode_b1477(rb, len, r0, r1, rec, m0, m1, col, next - poc0, poc1 - poc0, nz, fw, fh, (fn + 1u) & 15u, next))goto done;
        if (cats_h264__append_visible1473(&out, &used, &cap, rec, w, h, fw, fh, visible, max_output_bytes)) {
          rc = -2;
          goto done;
        }
        next += 2u;
      }
      free(rb);
      rb = NULL;
    }
    nframes++;
    off = end;
  }
  if (pending) {
    if (next != poc1)goto done;
    if (cats_h264__append_visible1473(&out, &used, &cap, r1, w, h, fw, fh, visible, max_output_bytes)) {
      rc = -2;
      goto done;
    }
  }
  *output = out;
  out = NULL;
  *size = used;
  *width = w;
  *height = h;
  *frames = nframes;
  rc = 0;
done: free(out);
  free(r0);
  free(r1);
  free(rec);
  free(visible);
  free(rb);
  free(idrvis);
  free(idrpad);
  free(nz);
  free(dbqp);
  free(dbtype);
  free(m0);
  free(m1);
  free(col);
  return rc;
}

/* v1474: native ISO BMFF/AVC file encoder for the v1473 closed-GOP subset.
 * One access unit per sample; avc1 parameter sets are out of band. The
 * composition clock is derived from actual slice POC, not a guessed schedule.
 * Unsigned ctts plus a single edit keep first displayed PTS at zero. */
typedef struct cats_h264__mp4_sample1474 {
  const uint8_t *nal;
  uint32_t len, display;
  uint8_t aud;
} cats_h264__mp4_sample1474;
typedef struct cats_h264__mp4_buf1474 {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_h264__mp4_buf1474;
static inline void cats_h264__mp4_put1474(cats_h264__mp4_buf1474 *b, const void *p, size_t n)
{
  if (b->bad || n > SIZE_MAX - b->n || (b->p && n > b->cap - b->n)) {
    b->bad = 1;
    return;
  }
  if (b->p && n) {
    if (p)memcpy(b->p + b->n, p, n);
    else memset(b->p + b->n, 0, n);
  }
  b->n += n;
}
static inline void cats_h264__mp4_be1474(cats_h264__mp4_buf1474 *b, uint64_t v, unsigned n)
{
  uint8_t a[8];
  for (unsigned i = 0; i < n; i++)a[i] = (uint8_t)(v >> (8u * (n - 1u-i)));
  cats_h264__mp4_put1474(b, a, n);
}
static inline size_t cats_h264__mp4_box1474(cats_h264__mp4_buf1474 *b, const char *type)
{
  size_t at = b->n;
  cats_h264__mp4_be1474(b, 0, 4);
  cats_h264__mp4_put1474(b, type, 4);
  return at;
}
static inline void cats_h264__mp4_end1474(cats_h264__mp4_buf1474 *b, size_t at)
{
  if (b->bad || at > b->n || b->n - at > UINT32_MAX || b->n - at < 8u) {
    b->bad = 1;
    return;
  }
  if (b->p) {
    uint32_t n = (uint32_t)(b->n - at);
    for (unsigned i = 0; i < 4; i++)b->p[at + i] = (uint8_t)(n >> (24u-8u * i));
  }
}
static inline void cats_h264__mp4_matrix1474(cats_h264__mp4_buf1474 *b)
{
  for (unsigned i = 0; i < 9u; i++)cats_h264__mp4_be1474(b, i == 0 || i == 4 ? 0x10000u : i == 8 ? 0x40000000u : 0u, 4);
}
/* Parse a short RBSP prefix, without allocating or reading the whole slice. */
/* Generated PPS has ue(0), ue(0), entropy_coding_mode_flag as its first three bits. */
static inline unsigned cats_h264__mp4_cabac1480(const uint8_t *pps, size_t pn)
{
  return pn >= 2u && (pps[1] & 0xe0u) == 0xe0u;
}
static inline unsigned cats_h264__mp4_poc2_1481(const uint8_t *sps, size_t sn, const uint8_t *pps, size_t pn)
{
  if (!cats_h264__mp4_cabac1480(pps, pn) || sn < 4)return 0;
  if (sps[1] != 100)return sps[2] == 64;
  /* Generated High SPS: parse its actual pic_order_cnt_type. */
  uint8_t rb[32];
  size_t n = 0;
  unsigned z = 0;
  for (size_t j = 1; j < sn && n < sizeof(rb); j++) {
    unsigned v = sps[j];
    if (z == 2 && v == 3) {
      if (j + 1 >= sn || sps[j + 1] > 3)return 0;
      z = 0;
      continue;
    }
    rb[n++] = (uint8_t)v;
    z = v ? 0 : z + 1;
  }
  cats_h264__reader r = {rb, n, 0, 0};
  (void)cats_h264__get(&r, 24);
  if (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) != 1 || cats_h264__read_ue(&r) || cats_h264__read_ue(&r) || cats_h264__get(&r, 2) || cats_h264__read_ue(&r))return 0;
  unsigned poc = cats_h264__read_ue(&r);
  return !r.bad && poc == 2;
}
static inline int cats_h264__mp4_poc1480(const uint8_t *p, size_t n, unsigned aud, unsigned cabac, unsigned *poc)
{
  uint8_t rb[16];
  size_t k = 0;
  unsigned zeros = 0;
  if (n < 2 || (p[0] != (aud == 0x10u ? 0x65u : aud == 0x30u ? 0x61u : 0x01u) && !(aud == 0x50u && p[0] == 0x61u)))return -1;
  for (size_t i = 1; i < n && k < sizeof(rb); i++) {
    unsigned v = p[i];
    if (zeros == 2u && v == 3u) {
      if (i + 1u >= n || p[i + 1u] > 3u)return -1;
      zeros = 0;
      continue;
    }
    rb[k++] = (uint8_t)v;
    zeros = v ? 0u : zeros + 1u;
  }
  cats_h264__reader r = {rb, k, 0, 0};
  if (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) != (aud == 0x10u ? 2u : aud == 0x30u ? 0u : 1u) || cats_h264__read_ue(&r))return -1;
  unsigned fn = cats_h264__get(&r, 4);
  if (aud == 0x10u && (fn || cats_h264__read_ue(&r) > 65535u))return -1;
  if (cabac) {
    if (aud == 0x50u || r.bad)return -1;
    *poc = fn * 2u;
    return aud == 0x10u && fn ? -1 : 0;
  }
  *poc = cats_h264__get(&r, 6);
  return r.bad || (*poc & 1u) || *poc > 30u || (aud == 0x10u && *poc) ? -1 : 0;
}
static inline int cats_h264__mp4_index_flat1498(const uint8_t *p, size_t n, cats_h264__mp4_sample1474 *s, size_t frames, unsigned gop, const uint8_t **sps, size_t *sn, const uint8_t **pps, size_t *pn, unsigned *delay, uint64_t *payload)
{
  size_t off = 0, found = 0, base = 0;
  unsigned anchor = 0, next_b = 0, pending = 0;
  *sps = *pps = NULL;
  *sn = *pn = 0;
  *delay = 0;
  *payload = 0;
  while (off < n) {
    unsigned sc = cats_h264__start(p + off, n - off);
    if (!sc || n - off - sc < 2u || p[off + sc] != 9u || found >= frames)return -1;
    unsigned aud = p[off + sc + 1u];
    if (aud != 0x10u && aud != 0x30u && aud != 0x50u)return -1;
    off += sc + 2u;
    if (aud == 0x10u) {
      if (pending && next_b != anchor)return -1;
      if (found % gop || (!found && base))return -1;
      base = found;
      anchor = next_b = pending = 0;
      for (unsigned k = 0; k < 2u; k++) {
        sc = cats_h264__start(p + off, n - off);
        if (!sc || n - off <= sc || p[off + sc] != (k ? 0x68u : 0x67u))return -1;
        off += sc;
        size_t end = cats_h264__nal_end1374(p, n, off + 1u), len = end - off;
        const uint8_t **param = k ? pps : sps;
        size_t *plen = k ? pn : sn;
        if (len < (k ? 2u : 4u) || len > 65535u)return -1;
        if (*param) {
          if (*plen != len || memcmp(*param, p + off, len))return -1;
        } else {
          *param = p + off;
          *plen = len;
        }
        off = end;
      }
    } else if (!found || found % gop == 0)return -1;
    sc = cats_h264__start(p + off, n - off);
    if (!sc || n - off <= sc)return -1;
    off += sc;
    size_t end = cats_h264__nal_end1374(p, n, off + 1u), len = end - off;
    unsigned poc = 0;
    if ((aud == 0x50u && p[off] != 1u) || len > UINT32_MAX - 10u || cats_h264__mp4_poc1480(p + off, len, aud, cats_h264__mp4_poc2_1481(*sps, *sn, *pps, *pn), &poc))return -1;
    poc /= 2u;
    if (poc >= gop || poc >= frames - base || (cats_h264__mp4_poc2_1481(*sps, *sn, *pps, *pn) && poc != found - base))return -1;
    if (aud == 0x30u) {
      if ((pending && next_b != anchor) || poc <= anchor || poc - anchor > 4u)return -1;
      next_b = anchor + 1u;
      anchor = poc;
      pending = 1;
    } else if (aud == 0x50u) {
      if (!pending || poc != next_b || poc >= anchor)return -1;
      next_b++;
    }
    size_t display = base + poc;
    if (found > display) {
      size_t d = found - display;
      if (d > 1u)return -1;
      if (d > *delay) * delay = (unsigned)d;
    } else if (display - found > 3u)return -1;
    s[found].nal = p + off;
    s[found].len = (uint32_t)len;
    s[found].display = (uint32_t)display;
    s[found].aud = (uint8_t)aud;
    if (*payload > UINT64_MAX - len - 10u)return -1;
    *payload += len + 10u;
    found++;
    off = end;
  }
  return found != frames || !(*sps) || !(*pps) || ((*sps)[1] != 77u && (*sps)[1] != 100u) || (pending && next_b != anchor) || base + anchor + 1u != frames ? -1 : 0;
}
/* Closed GOPs up to five pictures; one reference B, decoded before leaves. */
static inline int cats_h264__mp4_index1474(const uint8_t *p, size_t n, cats_h264__mp4_sample1474 *s, size_t frames, unsigned gop, const uint8_t **sps, size_t *sn, const uint8_t **pps, size_t *pn, unsigned *delay, uint64_t *payload)
{
  if (!cats_h264__mp4_index_flat1498(p, n, s, frames, gop, sps, sn, pps, pn, delay, payload))return 0;
  size_t off = 0, found = 0, base = 0;
  unsigned any = 0;
  *sps = *pps = NULL;
  *sn = *pn = 0;
  *delay = 0;
  *payload = 0;
  while (off < n && found < frames) {
    size_t count = frames - base;
    if (count > gop)count = gop;
    if (!count || count > 5)return -1;
    unsigned seen = 0, refb = 0;
    for (size_t i = 0; i < count; i++) {
      if (n - off < 6 || cats_h264__start(p + off, n - off) != 4 || p[off + 4] != 9)return -1;
      unsigned aud = p[off + 5];
      off += 6;
      if (!i) {
        if (aud != 0x10)return -1;
        for (unsigned k = 0; k < 2; k++) {
          if (n - off < 6 || cats_h264__start(p + off, n - off) != 4 || p[off + 4] != (k ? 0x68 : 0x67))return -1;
          off += 4;
          size_t end = cats_h264__nal_end1374(p, n, off + 1), len = end - off;
          const uint8_t **q = k ? pps : sps;
          size_t *z = k ? pn : sn;
          if (len < (k ? 2u : 4u) || len > 65535)return -1;
          if (*q) {
            if (*z != len || memcmp(*q, p + off, len))return -1;
          } else {
            *q = p + off;
            *z = len;
          }
          off = end;
        }
      } else if (aud != (i == 1 ? 0x30u : 0x50u))return -1;
      if (n - off < 6 || cats_h264__start(p + off, n - off) != 4)return -1;
      off += 4;
      size_t end = cats_h264__nal_end1374(p, n, off + 1), len = end - off;
      unsigned poc = 0;
      if (len > UINT32_MAX - 10u || cats_h264__mp4_poc1480(p + off, len, aud, 0, &poc))return -1;
      poc /= 2;
      if (i == 2 && p[off] == 0x61) {
        if (count < 4)return -1;
        refb = 1;
        any = 1;
      }
      if (aud == 0x50 && p[off] != (i == 2 && refb ? 0x61 : 0x01))return -1;
      unsigned want = i == 0 ? 0 : i == 1 ? (unsigned)count - 1 : refb ? (i == 2 ? (unsigned)(count - 1) / 2 : i == 3 ? (count == 4 ? 2u : 1u) : 3u) : (unsigned)i - 1;
      if (poc != want || poc >= count || (seen & (1u << poc)))return -1;
      seen |= 1u << poc;
      size_t display = base + poc;
      if (found > display && found - display > *delay) * delay = (unsigned)(found - display);
      s[found].nal = p + off;
      s[found].len = (uint32_t)len;
      s[found].display = (uint32_t)display;
      s[found].aud = (uint8_t)aud;
      if (*payload > UINT64_MAX - len - 10u)return -1;
      *payload += len + 10u;
      found++;
      off = end;
    }
    base += count;
  }
  return off == n && found == frames && any && *sps && (*sps)[1] == 77 && cats_h264__mp4_cabac1480(*pps, *pn) && !cats_h264__mp4_poc2_1481(*sps, *sn, *pps, *pn) ? 0 : -1;
}
static inline void cats_h264__mp4_header_color1723(cats_h264__mp4_buf1474 *b, const cats_h264__mp4_sample1474 *s, size_t frames, unsigned w, unsigned h, unsigned gop, uint32_t fps_num, uint32_t fps_den, const uint8_t *sps, size_t sn, const uint8_t *pps, size_t pn, unsigned delay, uint64_t chunk, unsigned chroma, unsigned depth, unsigned sar_num, unsigned sar_den, const cats_h264_color_options_v1723 *color)
{
  uint64_t duration = (uint64_t)frames * fps_den, shift = (uint64_t)delay * fps_den;
  size_t box, moov, trak, mdia, minf, stbl, sub, entry;
  const uint8_t name[32] = {9, 'c', 'a', 't', 's', ' ', 'H', '2', '6', '4'};
#define CATS_H264_M1474_BE(v,n) cats_h264__mp4_be1474(b,(v),(n))
#define CATS_H264_M1474_P(p,n) cats_h264__mp4_put1474(b,(p),(n))
#define CATS_H264_M1474_Z(n) cats_h264__mp4_put1474(b,NULL,(n))
#define CATS_H264_M1474_BOX(t) cats_h264__mp4_box1474(b,(t))
#define CATS_H264_M1474_END(x) cats_h264__mp4_end1474(b,(x))
  box = CATS_H264_M1474_BOX("ftyp");
  CATS_H264_M1474_P(frames ? "isom" : "iso6", 4);
  CATS_H264_M1474_BE(0x200, 4);
  CATS_H264_M1474_P(frames ? "isomiso2avc1mp41" : "iso6isomavc1mp41", 16);
  CATS_H264_M1474_END(box);
  moov = CATS_H264_M1474_BOX("moov");
  box = CATS_H264_M1474_BOX("mvhd");
  CATS_H264_M1474_BE(0x01000000, 4);
  CATS_H264_M1474_Z(16);
  CATS_H264_M1474_BE(fps_num, 4);
  CATS_H264_M1474_BE(duration, 8);
  CATS_H264_M1474_BE(0x10000, 4);
  CATS_H264_M1474_BE(0x100, 2);
  CATS_H264_M1474_Z(10);
  cats_h264__mp4_matrix1474(b);
  CATS_H264_M1474_Z(24);
  CATS_H264_M1474_BE(2, 4);
  CATS_H264_M1474_END(box);
  trak = CATS_H264_M1474_BOX("trak");
  box = CATS_H264_M1474_BOX("tkhd");
  CATS_H264_M1474_BE(0x01000007, 4);
  CATS_H264_M1474_Z(16);
  CATS_H264_M1474_BE(1, 4);
  CATS_H264_M1474_Z(4);
  CATS_H264_M1474_BE(duration, 8);
  CATS_H264_M1474_Z(16);
  cats_h264__mp4_matrix1474(b);
  CATS_H264_M1474_BE((uint32_t)w << 16, 4);
  CATS_H264_M1474_BE((uint32_t)h << 16, 4);
  CATS_H264_M1474_END(box);
  if (delay) {
    box = CATS_H264_M1474_BOX("edts");
    sub = CATS_H264_M1474_BOX("elst");
    CATS_H264_M1474_BE(0x01000000, 4);
    CATS_H264_M1474_BE(1, 4);
    CATS_H264_M1474_BE(duration, 8);
    CATS_H264_M1474_BE(shift, 8);
    CATS_H264_M1474_BE(0x10000, 4);
    CATS_H264_M1474_END(sub);
    CATS_H264_M1474_END(box);
  }
  mdia = CATS_H264_M1474_BOX("mdia");
  box = CATS_H264_M1474_BOX("mdhd");
  CATS_H264_M1474_BE(0x01000000, 4);
  CATS_H264_M1474_Z(16);
  CATS_H264_M1474_BE(fps_num, 4);
  CATS_H264_M1474_BE(duration, 8);
  CATS_H264_M1474_BE(0x55c4, 2);
  CATS_H264_M1474_Z(2);
  CATS_H264_M1474_END(box);
  box = CATS_H264_M1474_BOX("hdlr");
  CATS_H264_M1474_Z(8);
  CATS_H264_M1474_P("vide", 4);
  CATS_H264_M1474_Z(12);
  CATS_H264_M1474_P("cats H264", 10);
  CATS_H264_M1474_END(box);
  minf = CATS_H264_M1474_BOX("minf");
  box = CATS_H264_M1474_BOX("vmhd");
  CATS_H264_M1474_BE(1, 4);
  CATS_H264_M1474_Z(8);
  CATS_H264_M1474_END(box);
  box = CATS_H264_M1474_BOX("dinf");
  sub = CATS_H264_M1474_BOX("dref");
  CATS_H264_M1474_Z(4);
  CATS_H264_M1474_BE(1, 4);
  entry = CATS_H264_M1474_BOX("url ");
  CATS_H264_M1474_BE(1, 4);
  CATS_H264_M1474_END(entry);
  CATS_H264_M1474_END(sub);
  CATS_H264_M1474_END(box);
  stbl = CATS_H264_M1474_BOX("stbl");
  box = CATS_H264_M1474_BOX("stsd");
  CATS_H264_M1474_Z(4);
  CATS_H264_M1474_BE(1, 4);
  sub = CATS_H264_M1474_BOX("avc1");
  CATS_H264_M1474_Z(6);
  CATS_H264_M1474_BE(1, 2);
  CATS_H264_M1474_Z(16);
  CATS_H264_M1474_BE(w, 2);
  CATS_H264_M1474_BE(h, 2);
  CATS_H264_M1474_BE(0x480000, 4);
  CATS_H264_M1474_BE(0x480000, 4);
  CATS_H264_M1474_Z(4);
  CATS_H264_M1474_BE(1, 2);
  CATS_H264_M1474_P(name, 32);
  CATS_H264_M1474_BE(24, 2);
  CATS_H264_M1474_BE(65535, 2);
  entry = CATS_H264_M1474_BOX("avcC");
  CATS_H264_M1474_BE(1, 1);
  CATS_H264_M1474_P(sps + 1, 3);
  CATS_H264_M1474_BE(0xff, 1);
  CATS_H264_M1474_BE(0xe1, 1);
  CATS_H264_M1474_BE(sn, 2);
  CATS_H264_M1474_P(sps, sn);
  CATS_H264_M1474_BE(1, 1);
  CATS_H264_M1474_BE(pn, 2);
  CATS_H264_M1474_P(pps, pn);
  if (depth || sps[1] == 100) {
    unsigned d = depth ? depth - 8 : 0, ch = depth ? chroma : 1;
    CATS_H264_M1474_BE(0xfcu | ch, 1);
    CATS_H264_M1474_BE(0xf8u | d, 1);
    CATS_H264_M1474_BE(0xf8u | d, 1);
    CATS_H264_M1474_BE(0, 1);
  }
  CATS_H264_M1474_END(entry);
  if (sar_num) {
    entry = CATS_H264_M1474_BOX("pasp");
    CATS_H264_M1474_BE(sar_num, 4);
    CATS_H264_M1474_BE(sar_den, 4);
    CATS_H264_M1474_END(entry);
  }
  if (color && color->color_present) {
    entry = CATS_H264_M1474_BOX("colr");
    CATS_H264_M1474_P("nclx", 4);
    CATS_H264_M1474_BE(color->primaries, 2);
    CATS_H264_M1474_BE(color->transfer, 2);
    CATS_H264_M1474_BE(color->matrix, 2);
    CATS_H264_M1474_BE(color->full_range ? 128 : 0, 1);
    CATS_H264_M1474_END(entry);
  }
  CATS_H264_M1474_END(sub);
  CATS_H264_M1474_END(box);
  /* Fragmented initialization: empty sample tables and a track-extends
   * box. A zero-duration edit applies to the subsequent fragments. */
  if (!frames) {
    const char *empty[] = {"stts", "stsc", "stsz", "stco"};
    for (unsigned i = 0; i < 4u; i++) {
      box = CATS_H264_M1474_BOX(empty[i]);
      CATS_H264_M1474_Z(i == 2u ? 12u : 8u);
      CATS_H264_M1474_END(box);
    }
    CATS_H264_M1474_END(stbl);
    CATS_H264_M1474_END(minf);
    CATS_H264_M1474_END(mdia);
    CATS_H264_M1474_END(trak);
    box = CATS_H264_M1474_BOX("mvex");
    sub = CATS_H264_M1474_BOX("trex");
    CATS_H264_M1474_Z(4);
    CATS_H264_M1474_BE(1, 4);
    CATS_H264_M1474_BE(1, 4);
    CATS_H264_M1474_BE(fps_den, 4);
    CATS_H264_M1474_Z(8);
    CATS_H264_M1474_END(sub);
    CATS_H264_M1474_END(box);
    CATS_H264_M1474_END(moov);
    return;
  }
  box = CATS_H264_M1474_BOX("stts");
  CATS_H264_M1474_Z(4);
  CATS_H264_M1474_BE(1, 4);
  CATS_H264_M1474_BE(frames, 4);
  CATS_H264_M1474_BE(fps_den, 4);
  CATS_H264_M1474_END(box);
  if (delay) {
    box = CATS_H264_M1474_BOX("ctts");
    CATS_H264_M1474_Z(4);
    size_t count_at = b->n;
    CATS_H264_M1474_Z(4);
    uint32_t runs = 0;
    for (size_t i = 0; i < frames;) {
      int64_t delta = (int64_t)s[i].display - (int64_t)i;
      size_t j = i + 1;
      while (j < frames && (int64_t)s[j].display - (int64_t)j == delta)j++;
      CATS_H264_M1474_BE(j - i, 4);
      CATS_H264_M1474_BE((uint64_t)(delta + delay)*fps_den, 4);
      runs++;
      i = j;
    }
    if (b->p && !b->bad)for (unsigned i = 0; i < 4; i++)b->p[count_at + i] = (uint8_t)(runs >> (24u-8u * i));
    CATS_H264_M1474_END(box);
  }
  box = CATS_H264_M1474_BOX("stss");
  CATS_H264_M1474_Z(4);
  size_t chunks = (frames - 1u) / gop + 1u;
  CATS_H264_M1474_BE(chunks, 4);
  for (size_t i = 0; i < frames;) {
    CATS_H264_M1474_BE(i + 1u, 4);
    if (frames - i <= gop)break;
    i += gop;
  }
  CATS_H264_M1474_END(box);
  /* A chunk per closed GOP; final short GOP has its own stsc run. */
  box = CATS_H264_M1474_BOX("stsc");
  CATS_H264_M1474_Z(4);
  unsigned tail = (unsigned)(frames % gop);
  CATS_H264_M1474_BE(chunks > 1u && tail ? 2 : 1, 4);
  CATS_H264_M1474_BE(1, 4);
  CATS_H264_M1474_BE(frames < gop ? frames : gop, 4);
  CATS_H264_M1474_BE(1, 4);
  if (chunks > 1u && tail) {
    CATS_H264_M1474_BE(chunks, 4);
    CATS_H264_M1474_BE(tail, 4);
    CATS_H264_M1474_BE(1, 4);
  }
  CATS_H264_M1474_END(box);
  box = CATS_H264_M1474_BOX("stsz");
  CATS_H264_M1474_Z(8);
  CATS_H264_M1474_BE(frames, 4);
  for (size_t i = 0; i < frames; i++)CATS_H264_M1474_BE(s[i].len + 10u, 4);
  CATS_H264_M1474_END(box);
  box = CATS_H264_M1474_BOX("co64");
  CATS_H264_M1474_Z(4);
  CATS_H264_M1474_BE(chunks, 4);
  for (size_t i = 0; i < frames; i++) {
    if (i % gop == 0)CATS_H264_M1474_BE(chunk, 8);
    chunk += s[i].len + 10u;
  }
  CATS_H264_M1474_END(box);
  box = CATS_H264_M1474_BOX("sdtp");
  CATS_H264_M1474_Z(4);
  for (size_t i = 0; i < frames; i++)CATS_H264_M1474_BE(s[i].aud == 0x10u ? 0x24u : s[i].aud == 0x30u || (s[i].nal[0] & 0x60u) ? 0x14u : 0x18u, 1);
  CATS_H264_M1474_END(box);
  CATS_H264_M1474_END(stbl);
  CATS_H264_M1474_END(minf);
  CATS_H264_M1474_END(mdia);
  CATS_H264_M1474_END(trak);
  CATS_H264_M1474_END(moov);
#undef CATS_H264_M1474_BE
#undef CATS_H264_M1474_P
#undef CATS_H264_M1474_Z
#undef CATS_H264_M1474_BOX
#undef CATS_H264_M1474_END
}
static inline void cats_h264__mp4_header_impl1694(cats_h264__mp4_buf1474 *b, const cats_h264__mp4_sample1474 *s, size_t frames, unsigned w, unsigned h, unsigned gop, uint32_t fps_num, uint32_t fps_den, const uint8_t *sps, size_t sn, const uint8_t *pps, size_t pn, unsigned delay, uint64_t chunk, unsigned chroma, unsigned depth, unsigned sar_num, unsigned sar_den)
{
  cats_h264__mp4_header_color1723(b, s, frames, w, h, gop, fps_num, fps_den, sps, sn, pps, pn, delay, chunk, chroma, depth, sar_num, sar_den, NULL);
}
static inline void cats_h264__mp4_header1474(cats_h264__mp4_buf1474 *b, const cats_h264__mp4_sample1474 *s, size_t frames, unsigned w, unsigned h, unsigned gop, uint32_t fps_num, uint32_t fps_den, const uint8_t *sps, size_t sn, const uint8_t *pps, size_t pn, unsigned delay, uint64_t chunk)
{
  cats_h264__mp4_header_impl1694(b, s, frames, w, h, gop, fps_num, fps_den, sps, sn, pps, pn, delay, chunk, 0, 0, 0, 0);
}
static inline int cats_h264__mp4_config1474(unsigned w, unsigned h, size_t frames, unsigned gop, uint32_t fps_num, uint32_t fps_den)
{
  return w && h && w <= 3840u && h <= 2160u && !(w & 1u) && !(h & 1u) && frames && frames <= UINT32_MAX && frames <= SIZE_MAX / sizeof(cats_h264__mp4_sample1474) && gop >= 1u && gop <= 16u && fps_num && fps_num <= INT32_MAX && fps_den && fps_den <= INT32_MAX / 4u && (uint64_t)((w + 15u) / 16u) * ((h + 15u) / 16u) * fps_num <= UINT64_C(2073600) * fps_den;
}
static inline int cats_h264__mp4_mux1474(const uint8_t *es, size_t en, unsigned w, unsigned h, size_t frames, unsigned gop, uint32_t fps_num, uint32_t fps_den, size_t limit, uint8_t **out, size_t *n)
{
  const uint8_t *sps = NULL,*pps = NULL;
  size_t sn = 0, pn = 0, header = 0;
  unsigned delay = 0;
  uint64_t payload = 0;
  int rc = -1;
  cats_h264__mp4_buf1474 b = {NULL, 0, 0, 0};
  cats_h264__mp4_sample1474 *s = NULL;
  if (out) * out = NULL;
  if (n) * n = 0;
  if (!out || !n || !es || !en || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den))return -1;
  s = (cats_h264__mp4_sample1474*)malloc(frames * sizeof(*s));
  if (!s)return -2;
  if (cats_h264__mp4_index1474(es, en, s, frames, gop, &sps, &sn, &pps, &pn, &delay, &payload))goto done;
  cats_h264__mp4_header1474(&b, s, frames, w, h, gop, fps_num, fps_den, sps, sn, pps, pn, delay, 0);
  header = b.n;
  rc = -2;
  if (b.bad || header > SIZE_MAX - 16u || payload > SIZE_MAX - header - 16u)goto done;
  if (limit && header + 16u+payload > limit) {
    rc = -3;
    goto done;
  }
  b.cap = header + 16u+(size_t)payload;
  b.p = (uint8_t*)malloc(b.cap);
  if (!b.p)goto done;
  b.n = 0;
  cats_h264__mp4_header1474(&b, s, frames, w, h, gop, fps_num, fps_den, sps, sn, pps, pn, delay, header + 16u);
  cats_h264__mp4_be1474(&b, 1, 4);
  cats_h264__mp4_put1474(&b, "mdat", 4);
  cats_h264__mp4_be1474(&b, payload + 16u, 8);
  for (size_t i = 0; i < frames; i++) {
    cats_h264__mp4_be1474(&b, 2, 4);
    cats_h264__mp4_be1474(&b, 9, 1);
    cats_h264__mp4_be1474(&b, s[i].aud, 1);
    cats_h264__mp4_be1474(&b, s[i].len, 4);
    cats_h264__mp4_put1474(&b, s[i].nal, s[i].len);
  }
  if (b.bad || b.n != b.cap)goto done;
  *out = b.p;
  *n = b.n;
  b.p = NULL;
  rc = 0;
done: free(s);
  free(b.p);
  return rc;
}
/* Public encoder: fixed B or per-GOP actual-byte selection, rational fps,
 * caller-owned complete MP4, hard output byte limit (0 = no explicit cap).
 * The new path does not alter the existing Annex B output or APIs. */
static inline int cats_h264_encode_mp4_b_v1474(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, unsigned automatic, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_b_stats *stats)
{
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_b_stats st;
  int rc;
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || automatic > 1u || gop < 3u || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den))return -1;
  rc = (automatic ? cats_h264_encode_video_b_auto_v1473 : cats_h264_encode_video_b_v1473)(input, input_bytes, frame_stride, w, h, frames, gop, bframes, radius, max_error, frame_qp, qp_count, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, maximum_bytes, output, size);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}

/* Whole-file byte-budget encoder. Try exact native encoding at a bounded
 * ascending error-ceiling portfolio (0,1,2,4,...,max_error). Return the
 * first feasible file, including all MP4 overhead; never relax max_error.
 * This is measured constrained-quality search, not HRD/VBV or CBR. -3
 * means no tested ceiling fits; invalid and allocation errors propagate. */
static inline int cats_h264_encode_mp4_budget_v1474(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned max_error, const uint8_t *frame_qp, size_t qp_count, uint32_t fps_num, uint32_t fps_den, size_t target_bytes, uint8_t **output, size_t *size, cats_h264_b_stats *stats, unsigned *selected_error, unsigned *attempts)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (selected_error) * selected_error = 0;
  if (attempts) * attempts = 0;
  if (!output || !size || !target_bytes || max_error > 255u)return -1;
  unsigned e = 0, tries = 0;
  for (;;) {
    int rc = cats_h264_encode_mp4_b_v1474(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, e, frame_qp, qp_count, 1, fps_num, fps_den, target_bytes, output, size, stats);
    tries++;
    if (rc != -3) {
      if (!rc) {
        if (selected_error) * selected_error = e;
        if (attempts) * attempts = tries;
      }
      return rc;
    }
    if (e == max_error)return -3;
    e = e ? e * 2u : 1u;
    if (e > max_error)e = max_error;
  }
}

/* Strict decoder for the generated fast-start single-track MP4 subset.
 * Read only bounded boxes, rebuild the original access units, validate the
 * full canonical sample metadata against the actual slice POC, then reuse
 * the native display-order decoder. This is not a generic MP4 demuxer. */
static inline uint64_t cats_h264__mp4_read1474(const uint8_t *p, unsigned n)
{
  uint64_t v = 0;
  for (unsigned i = 0; i < n; i++)v = (v << 8) | p[i];
  return v;
}
typedef struct cats_h264__mp4_span1474 {
  const uint8_t *p;
  size_t n;
} cats_h264__mp4_span1474;
static inline int cats_h264__mp4_box_next(cats_h264__mp4_span1474 parent, size_t *offset,
    cats_h264__mp4_span1474 *box, const uint8_t **type)
{
  if (*offset > parent.n || parent.n - *offset < 8) {
    return -1;
  }
  const uint8_t *p = parent.p + *offset;
  uint64_t length = cats_h264__mp4_read1474(p, 4);
  size_t head = 8;
  if (length == 1) {
    if (parent.n - *offset < 16) {
      return -1;
    }
    length = cats_h264__mp4_read1474(p + 8, 8);
    head = 16;
  } else if (!length) {
    length = parent.n - *offset;
  }
  if (length < head || length > parent.n - *offset) {
    return -1;
  }
  *type = p + 4;
  *box = (cats_h264__mp4_span1474) {
    p + head, (size_t)length - head
  };
  *offset += (size_t)length;
  return 0;
}
static inline int cats_h264__mp4_child1474(cats_h264__mp4_span1474 parent, const char *type, cats_h264__mp4_span1474 *child)
{
  child->p = NULL;
  child->n = 0;
  size_t off = 0;
  while (off < parent.n) {
    const uint8_t *tag;
    cats_h264__mp4_span1474 box;
    if (parent.n - off < 8 || !cats_h264__mp4_read1474(parent.p + off, 4) ||
        cats_h264__mp4_box_next(parent, &off, &box, &tag)) {
      return -1;
    }
    if (!memcmp(tag, type, 4)) {
      if (child->p) {
        return -1;
      }
      *child = box;
    }
  }
  return child->p ? 0 : -1;
}
static inline int cats_h264_decode_video_cabac_v1478(const uint8_t *, size_t, size_t, size_t, uint8_t **, size_t *, unsigned *, unsigned *, size_t *);
static inline int cats_h264__decode_mp4_rate(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames, uint32_t *rate_num, uint32_t *rate_den)
{
  cats_h264__mp4_span1474 root = {input, input_bytes}, ftyp = {NULL, 0}, moov = {NULL, 0}, mdat = {NULL, 0}, trak = {NULL, 0}, mdia = {NULL, 0}, mdhd = {NULL, 0}, minf = {NULL, 0}, stbl = {NULL, 0}, stsz = {NULL, 0}, stsd = {NULL, 0}, stts = {NULL, 0}, stss = {NULL, 0}, avc1 = {NULL, 0}, avcc = {NULL, 0};
  uint8_t *es = NULL,*header = NULL;
  cats_h264__mp4_sample1474 *idx = NULL;
  size_t nf = 0, esn = 0, cap = 0, off = 0, sn = 0, pn = 0, fsn = 0, fpn = 0, head = 0;
  const uint8_t *sps = NULL,*pps = NULL,*fsps = NULL,*fpps = NULL;
  unsigned w = 0, h = 0, gop = 0, delay = 0;
  uint32_t fps_num = 0, fps_den = 0;
  uint64_t payload = 0;
  int rc = -1;
  cats_h264__mp4_buf1474 b = {NULL, 0, 0, 0};
  static const uint8_t sc[] = {0, 0, 0, 1};
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !output || !size || !width || !height || !frames || input_bytes < 32u)return -1;
  if (cats_h264__mp4_child1474(root, "ftyp", &ftyp) || cats_h264__mp4_child1474(root, "moov", &moov) || cats_h264__mp4_child1474(root, "mdat", &mdat) || cats_h264__mp4_child1474(moov, "trak", &trak) || cats_h264__mp4_child1474(trak, "mdia", &mdia) || cats_h264__mp4_child1474(mdia, "mdhd", &mdhd) || cats_h264__mp4_child1474(mdia, "minf", &minf) || cats_h264__mp4_child1474(minf, "stbl", &stbl) || cats_h264__mp4_child1474(stbl, "stsd", &stsd) || cats_h264__mp4_child1474(stbl, "stsz", &stsz) || cats_h264__mp4_child1474(stbl, "stts", &stts) || cats_h264__mp4_child1474(stbl, "stss", &stss))return -1;
  if (ftyp.p != input + 8u || mdat.p + mdat.n != input + input_bytes || mdat.p - input < 16 || mdhd.n != 36u || stsd.n < 8u || stsz.n < 12u || stts.n != 16u || stss.n < 12u)return -1;
  if (cats_h264__mp4_read1474(stsd.p, 4) || cats_h264__mp4_read1474(stsd.p + 4, 4) != 1u || cats_h264__mp4_read1474(stsz.p, 8) || cats_h264__mp4_read1474(stts.p, 4) || cats_h264__mp4_read1474(stts.p + 4, 4) != 1u || cats_h264__mp4_read1474(stss.p, 4))return -1;
  nf = (size_t)cats_h264__mp4_read1474(stsz.p + 8, 4);
  if (!nf || nf > (stsz.n - 12u) / 4u || stsz.n != 12u+nf * 4u || cats_h264__mp4_read1474(stts.p + 8, 4) != nf || nf > mdat.n / 12u)return -1;
  size_t nk = (size_t)cats_h264__mp4_read1474(stss.p + 4, 4);
  if (!nk || nk > (stss.n - 8u) / 4u || stss.n != 8u+nk * 4u || cats_h264__mp4_read1474(stss.p + 8, 4) != 1u)return -1;
  if (nk > 1u) {
    uint64_t v = cats_h264__mp4_read1474(stss.p + 12, 4);
    if (v < 2u || v > 17u)return -1;
    gop = (unsigned)v - 1u;
  } else {
    if (nf > 16u)return -1;
    gop = (unsigned)nf;
  }
  if (nk != (nf - 1u) / gop + 1u)return -1;
  fps_num = (uint32_t)cats_h264__mp4_read1474(mdhd.p + 20, 4);
  fps_den = (uint32_t)cats_h264__mp4_read1474(stts.p + 12, 4);
  root.p = stsd.p + 8;
  root.n = stsd.n - 8u;
  if (cats_h264__mp4_child1474(root, "avc1", &avc1) || avc1.n < 78u)return -1;
  w = (unsigned)cats_h264__mp4_read1474(avc1.p + 24, 2);
  h = (unsigned)cats_h264__mp4_read1474(avc1.p + 26, 2);
  if (!cats_h264__mp4_config1474(w, h, nf, gop, fps_num, fps_den))return -1;
  size_t fb = (size_t)w * h * 3u / 2u;
  if ((max_frames && nf > max_frames) || nf > SIZE_MAX / fb || (max_output_bytes && nf > max_output_bytes / fb))return -2;
  root.p = avc1.p + 78;
  root.n = avc1.n - 78u;
  if (cats_h264__mp4_child1474(root, "avcC", &avcc) || avcc.n < 13u || avcc.p[0] != 1u || avcc.p[4] != 255u || avcc.p[5] != 225u)return -1;
  sn = (size_t)cats_h264__mp4_read1474(avcc.p + 6u, 2);
  if (sn < 4u || sn > avcc.n - 11u)return -1;
  sps = avcc.p + 8u;
  if (sps[0] != 0x67u || (sps[1] != 77u && sps[1] != 100u) || memcmp(sps + 1, avcc.p + 1, 3) || sps[sn] != 1u)return -1;
  pn = (size_t)cats_h264__mp4_read1474(sps + sn + 1u, 2);
  pps = sps + sn + 3u;
  if (pn < 2u || pn > avcc.n - 11u-sn || avcc.n - 11u-sn - pn != (sps[1] == 100 ? 4u : 0u) || pps[0] != 0x68u || (sps[1] == 100 && memcmp(pps + pn, "\xfd\xf8\xf8\x00", 4)))return -1;
  /* Actual sample extents must exactly cover the one media-data box. */
  for (size_t i = 0; i < nf; i++) {
    size_t z = (size_t)cats_h264__mp4_read1474(stsz.p + 12u+4u * i, 4);
    if (z < 12u || z > mdat.n - off)goto done;
    const uint8_t *p = mdat.p + off;
    unsigned aud = p[5];
    if (cats_h264__mp4_read1474(p, 4) != 2u || p[4] != 9u || (aud != 0x10u && aud != 0x30u && aud != 0x50u) || cats_h264__mp4_read1474(p + 6, 4) != z - 10u || (i % gop == 0) != (aud == 0x10u))goto done;
    uint8_t a[6] = {0, 0, 0, 1, 9, (uint8_t)aud};
    rc = -2;
    if (cats_h264__append1373(&es, &esn, &cap, a, sizeof(a), 0))goto done;
    if (aud == 0x10u && (cats_h264__append1373(&es, &esn, &cap, sc, 4, 0) || cats_h264__append1373(&es, &esn, &cap, sps, sn, 0) || cats_h264__append1373(&es, &esn, &cap, sc, 4, 0) || cats_h264__append1373(&es, &esn, &cap, pps, pn, 0)))goto done;
    if (cats_h264__append1373(&es, &esn, &cap, sc, 4, 0) || cats_h264__append1373(&es, &esn, &cap, p + 10u, z - 10u, 0))goto done;
    off += z;
    rc = -1;
  }
  if (off != mdat.n)goto done;
  idx = (cats_h264__mp4_sample1474*)malloc(nf * sizeof(*idx));
  if (!idx) {
    rc = -2;
    goto done;
  }
  if (cats_h264__mp4_index1474(es, esn, idx, nf, gop, &fsps, &fsn, &fpps, &fpn, &delay, &payload) || payload != mdat.n || fsn != sn || fpn != pn)goto done;
  /* Re-serialize only metadata (not media data) and compare byte-for-byte.
   * Reject inconsistent ctts, edits, offsets, durations, sizes, sync tables,
   * hidden tracks, changed parameter sets and noncanonical box layouts. */
  cats_h264__mp4_header1474(&b, idx, nf, w, h, gop, fps_num, fps_den, sps, sn, pps, pn, delay, 0);
  head = (size_t)(mdat.p - input) -16u;
  if (b.bad || b.n != head || cats_h264__mp4_read1474(input + head, 4) != 1u || memcmp(input + head + 4, "mdat", 4) || cats_h264__mp4_read1474(input + head + 8, 8) != mdat.n + 16u)goto done;
  header = (uint8_t*)malloc(head);
  if (!header) {
    rc = -2;
    goto done;
  }
  b.p = header;
  b.cap = head;
  b.n = 0;
  cats_h264__mp4_header1474(&b, idx, nf, w, h, gop, fps_num, fps_den, sps, sn, pps, pn, delay, head + 16u);
  if (b.bad || b.n != head || memcmp(header, input, head))goto done;
  rc = (cats_h264__mp4_cabac1480(pps, pn) ? cats_h264_decode_video_cabac_v1478 : cats_h264_decode_video_b_v1473)(es, esn, max_output_bytes, max_frames, output, size, width, height, frames);
  if (!rc && (*width != w || *height != h || *frames != nf || *size != nf * fb)) {
    free(*output);
    *output = NULL;
    *size = 0;
    *width = *height = 0;
    *frames = 0;
    rc = -1;
  }
done: free(es);
  free(header);
  free(idx);
  if (!rc) {
    if (rate_num) * rate_num = fps_num;
    if (rate_den) * rate_den = fps_den;
  }
  return rc;
}
static inline int cats_h264_decode_mp4_b_v1474(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  return cats_h264__decode_mp4_rate(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames, NULL, NULL);
}

/* v1475: fragmented ISO BMFF. One independently decodable closed GOP per
 * moof/mdat. Absolute 64-bit decode clock; nonnegative composition
 * offsets plus one-frame zero-duration edit preserve display order.
 * All required codec work is performed by the existing native encoder. */
typedef int (*cats_h264_fmp4_sink_v1475)(void *ctx, const uint8_t *bytes, size_t n);
typedef struct cats_h264_fmp4_stream_v1475 {
  cats_h264_fmp4_sink_v1475 sink;
  void *ctx;
  unsigned width, height, gop, bframes, radius, max_error, automatic, state;
  uint32_t fps_num, fps_den, sequence;
  uint64_t decode_time, bytes, byte_limit, frames;
  size_t sn, pn;
  uint8_t sps[128], pps[128];
} cats_h264_fmp4_stream_v1475;
/* state: 1 open, 2 short final GOP accepted, 3 finished, 4 sink failure.
 * No heap ownership in state; do not copy a live stream or re-enter its
 * callback. Nonzero sink result poisons stream because bytes may have been
 * partially written. Other push errors do not change stream or sink. */
static inline int cats_h264_fmp4_init_v1475(cats_h264_fmp4_stream_v1475 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned max_error, unsigned automatic, uint32_t fps_num, uint32_t fps_den, uint64_t byte_limit)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (!sink || gop < 3u || !cats_h264__mp4_config1474(w, h, 1, gop, fps_num, fps_den) || automatic > 1u || (!automatic && !bframes) || bframes > 3u || bframes >= gop - 1u || radius > 32u || (radius & 1u) || max_error > 255u)return -1;
  s->sink = sink;
  s->ctx = ctx;
  s->width = w;
  s->height = h;
  s->gop = gop;
  s->bframes = bframes;
  s->radius = radius;
  s->max_error = max_error;
  s->automatic = automatic;
  s->fps_num = fps_num;
  s->fps_den = fps_den;
  s->byte_limit = byte_limit;
  s->state = 1u;
  return 0;
}
static inline uint32_t cats_h264__fmp4_flags1475(unsigned aud)
{
  return aud == 0x10u ? UINT32_C(0x02400000) : aud == 0x30u ? UINT32_C(0x01410000) : UINT32_C(0x01810000);
}
static inline void cats_h264__fmp4_moof1480(cats_h264__mp4_buf1474 *b, const cats_h264__mp4_sample1474 *s, size_t frames, uint32_t seq, uint64_t time, uint32_t dur, unsigned shift)
{
  size_t moof = cats_h264__mp4_box1474(b, "moof"), box = cats_h264__mp4_box1474(b, "mfhd");
  cats_h264__mp4_be1474(b, 0, 4);
  cats_h264__mp4_be1474(b, seq, 4);
  cats_h264__mp4_end1474(b, box);
  size_t traf = cats_h264__mp4_box1474(b, "traf");
  box = cats_h264__mp4_box1474(b, "tfhd");
  cats_h264__mp4_be1474(b, 0x020000u, 4);
  cats_h264__mp4_be1474(b, 1, 4);
  cats_h264__mp4_end1474(b, box);
  box = cats_h264__mp4_box1474(b, "tfdt");
  cats_h264__mp4_be1474(b, 0x01000000u, 4);
  cats_h264__mp4_be1474(b, time, 8);
  cats_h264__mp4_end1474(b, box);
  box = cats_h264__mp4_box1474(b, "trun");
  cats_h264__mp4_be1474(b, 0x00000f01u, 4);
  cats_h264__mp4_be1474(b, frames, 4);
  size_t at = b->n;
  cats_h264__mp4_be1474(b, 0, 4);
  for (size_t i = 0; i < frames; i++) {
    int64_t cts = ((int64_t)s[i].display - (int64_t)i + shift) * (int64_t)dur;
    if (cts < 0 || cts > UINT32_MAX) {
      b->bad = 1;
      return;
    }
    cats_h264__mp4_be1474(b, dur, 4);
    cats_h264__mp4_be1474(b, s[i].len + 10u, 4);
    cats_h264__mp4_be1474(b, cats_h264__fmp4_flags1475(s[i].aud == 0x50u && (s[i].nal[0] & 0x60u) ? 0x30u : s[i].aud), 4);
    cats_h264__mp4_be1474(b, (uint32_t)cts, 4);
  }
  cats_h264__mp4_end1474(b, box);
  cats_h264__mp4_end1474(b, traf);
  cats_h264__mp4_end1474(b, moof);
  /* mdat uses a normal 8-byte header. Data offset is relative to moof. */
  if (b->bad || b->n - moof > INT32_MAX - 8u) {
    b->bad = 1;
    return;
  }
  if (b->p) {
    uint32_t delta = (uint32_t)(b->n - moof + 8u);
    for (unsigned i = 0; i < 4u; i++)b->p[at + i] = (uint8_t)(delta >> (24u-8u * i));
  }
}
/* Push exactly one configured GOP, or a nonempty shorter *final* GOP.
 * On success, reports statistics of just this GOP. Input is borrowed only
 * during the call. Header and fragment are prebuilt before the first sink
 * invocation; no seek or whole-video buffering. -1 invalid/state, -2
 * allocation/codec failure, -3 byte limit, -4 sink failure. */
static inline int cats_h264__fmp4_push_es1498(cats_h264_fmp4_stream_v1475 *s, const uint8_t *es, size_t en, size_t frames, unsigned force_shift)
{
  uint8_t *fragment = NULL,*init = NULL;
  size_t initn = 0, fragn = 0, sn = 0, pn = 0;
  const uint8_t *sps = NULL,*pps = NULL;
  unsigned delay = 0, shift = 0;
  uint64_t payload = 0, delta = 0;
  cats_h264__mp4_sample1474 idx[16];
  cats_h264__mp4_buf1474 b = {NULL, 0, 0, 0};
  int rc = -1;
  if (!s || s->state != 1u || !es || !en || !frames || frames > s->gop || s->sequence == UINT32_MAX)return -1;
  delta = (uint64_t)frames * s->fps_den;
  if (s->decode_time > UINT64_MAX - delta || s->frames > UINT64_MAX - frames)return -1;
  rc = -1;
  if (cats_h264__mp4_index1474(es, en, idx, frames, s->gop, &sps, &sn, &pps, &pn, &delay, &payload) || sn > sizeof(s->sps) || pn > sizeof(s->pps))goto done;
  if (s->sequence && (sn != s->sn || pn != s->pn || memcmp(sps, s->sps, sn) || memcmp(pps, s->pps, pn)))goto done;
  shift = force_shift ? force_shift : cats_h264__mp4_poc2_1481(sps, sn, pps, pn) ? 0u : 1u;
  if (delay > shift)goto done;
  rc = -2;
  cats_h264__fmp4_moof1480(&b, idx, frames, s->sequence + 1u, s->decode_time, s->fps_den, shift);
  if (b.bad || payload > UINT32_MAX - 8u || payload > SIZE_MAX - 8u || b.n > SIZE_MAX - 8u-(size_t)payload)goto done;
  fragn = b.n + 8u+(size_t)payload;
  if (!s->sequence) {
    b.n = 0;
    cats_h264__mp4_header1474(&b, NULL, 0, s->width, s->height, s->gop, s->fps_num, s->fps_den, sps, sn, pps, pn, shift, 0);
    if (b.bad)goto done;
    initn = b.n;
  }
  if ((uint64_t)fragn > UINT64_MAX - initn || s->bytes > UINT64_MAX - (uint64_t)fragn - initn)goto done;
  if (s->byte_limit && s->bytes + (uint64_t)fragn + initn > s->byte_limit) {
    rc = -3;
    goto done;
  }
  if (initn) {
    init = (uint8_t*)malloc(initn);
    if (!init)goto done;
    b.p = init;
    b.cap = initn;
    b.n = 0;
    cats_h264__mp4_header1474(&b, NULL, 0, s->width, s->height, s->gop, s->fps_num, s->fps_den, sps, sn, pps, pn, shift, 0);
    if (b.bad || b.n != initn)goto done;
  }
  fragment = (uint8_t*)malloc(fragn);
  if (!fragment)goto done;
  b.p = fragment;
  b.cap = fragn;
  b.n = 0;
  cats_h264__fmp4_moof1480(&b, idx, frames, s->sequence + 1u, s->decode_time, s->fps_den, shift);
  cats_h264__mp4_be1474(&b, payload + 8u, 4);
  cats_h264__mp4_put1474(&b, "mdat", 4);
  for (size_t i = 0; i < frames; i++) {
    cats_h264__mp4_be1474(&b, 2, 4);
    cats_h264__mp4_be1474(&b, 9, 1);
    cats_h264__mp4_be1474(&b, idx[i].aud, 1);
    cats_h264__mp4_be1474(&b, idx[i].len, 4);
    cats_h264__mp4_put1474(&b, idx[i].nal, idx[i].len);
  }
  if (b.bad || b.n != fragn)goto done;
  if ((initn && s->sink(s->ctx, init, initn)) || s->sink(s->ctx, fragment, fragn)) {
    s->state = 4u;
    rc = -4;
    goto done;
  }
  if (!s->sequence) {
    s->sn = sn;
    s->pn = pn;
    memcpy(s->sps, sps, sn);
    memcpy(s->pps, pps, pn);
  }
  s->sequence++;
  s->decode_time += delta;
  s->frames += frames;
  s->bytes += (uint64_t)fragn + initn;
  if (frames < s->gop)s->state = 2u;
  rc = 0;
done: free(init);
  free(fragment);
  return rc;
}
static inline int cats_h264__fmp4_push_es1480(cats_h264_fmp4_stream_v1475 *s, const uint8_t *es, size_t en, size_t frames)
{
  return cats_h264__fmp4_push_es1498(s, es, en, frames, 0);
}

static inline int cats_h264_fmp4_push_v1475(cats_h264_fmp4_stream_v1475 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, const uint8_t *frame_qp, size_t qp_count, cats_h264_b_stats *stats)
{
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_b_stats st;
  int rc;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->state != 1u || !input || !frames || frames > s->gop || s->sequence == UINT32_MAX || s->decode_time > UINT64_MAX - (uint64_t)frames * s->fps_den || s->frames > UINT64_MAX - frames)return -1;
  rc = (s->automatic ? cats_h264_encode_video_b_auto_v1473 : cats_h264_encode_video_b_v1473)(input, input_bytes, frame_stride, s->width, s->height, frames, s->gop, s->bframes, s->radius, s->max_error, frame_qp, qp_count, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(s, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
/* No trailer needed; all completed fragments already form a valid file. */
static inline int cats_h264_fmp4_finish_v1475(cats_h264_fmp4_stream_v1475 *s)
{
  if (!s || (s->state != 1u && s->state != 2u) || !s->sequence)return -1;
  s->state = 3u;
  return 0;
}
/* Strict native decoder for the generated fMP4 profile. Read only bounded
 * boxes; validate canonical init, fragment sequence, clock, sizes, flags,
 * and actual POC. Reconstruct only one GOP's Annex B at a time. Output
 * is memory-owned and atomic on failure; this is not generic MP4 demux. */
static inline int cats_h264__fmp4_next1475(const uint8_t *p, size_t n, const char *tag, cats_h264__mp4_span1474 *box, size_t *total)
{
  if (n < 8u || memcmp(p + 4, tag, 4))return -1;
  size_t z = (size_t)cats_h264__mp4_read1474(p, 4);
  if (z < 8u || z > n)return -1;
  box->p = p + 8;
  box->n = z - 8;
  *total = z;
  return 0;
}
static inline int cats_h264_decode_fmp4_v1475(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  cats_h264__mp4_span1474 ftyp = {NULL, 0}, moov = {NULL, 0}, trak = {NULL, 0}, mdia = {NULL, 0}, mdhd = {NULL, 0}, minf = {NULL, 0}, stbl = {NULL, 0}, stsd = {NULL, 0}, avc1 = {NULL, 0}, avcc = {NULL, 0}, mvex = {NULL, 0}, trex = {NULL, 0}, root = {NULL, 0};
  uint8_t init[2048], mh[512],*es = NULL,*dec = NULL,*out = NULL;
  size_t off = 0, z = 0, initn = 0, sn = 0, pn = 0, esn = 0, escap = 0, dn = 0, df = 0, used = 0, cap = 0, total_frames = 0, fb = 0;
  unsigned w = 0, h = 0, dw = 0, dh = 0, prior_count = 0;
  uint32_t fps_num = 0, fps_den = 0, seq = 0;
  uint64_t clock = 0;
  const uint8_t *sps = NULL,*pps = NULL;
  int rc = -1;
  static const uint8_t sc[] = {0, 0, 0, 1};
  cats_h264__mp4_buf1474 b = {init, 0, sizeof(init), 0};
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !output || !size || !width || !height || !frames)return -1;
  if (cats_h264__fmp4_next1475(input, input_bytes, "ftyp", &ftyp, &z))return -1;
  off = z;
  if (cats_h264__fmp4_next1475(input + off, input_bytes - off, "moov", &moov, &z))return -1;
  off += z;
  initn = off;
  if (cats_h264__mp4_child1474(moov, "trak", &trak) || cats_h264__mp4_child1474(trak, "mdia", &mdia) || cats_h264__mp4_child1474(mdia, "mdhd", &mdhd) || cats_h264__mp4_child1474(mdia, "minf", &minf) || cats_h264__mp4_child1474(minf, "stbl", &stbl) || cats_h264__mp4_child1474(stbl, "stsd", &stsd) || cats_h264__mp4_child1474(moov, "mvex", &mvex) || cats_h264__mp4_child1474(mvex, "trex", &trex))return -1;
  if (mdhd.n != 36u || trex.n != 24u || stsd.n < 8u)return -1;
  fps_num = (uint32_t)cats_h264__mp4_read1474(mdhd.p + 20, 4);
  fps_den = (uint32_t)cats_h264__mp4_read1474(trex.p + 12, 4);
  root.p = stsd.p + 8;
  root.n = stsd.n - 8;
  if (cats_h264__mp4_child1474(root, "avc1", &avc1) || avc1.n < 78u)return -1;
  w = (unsigned)cats_h264__mp4_read1474(avc1.p + 24, 2);
  h = (unsigned)cats_h264__mp4_read1474(avc1.p + 26, 2);
  if (!cats_h264__mp4_config1474(w, h, 1, 16, fps_num, fps_den))return -1;
  fb = (size_t)w * h * 3u / 2u;
  root.p = avc1.p + 78;
  root.n = avc1.n - 78;
  if (cats_h264__mp4_child1474(root, "avcC", &avcc) || avcc.n < 13u)return -1;
  sn = (size_t)cats_h264__mp4_read1474(avcc.p + 6, 2);
  if (sn < 4u || sn > 128u || sn > avcc.n - 11u)return -1;
  sps = avcc.p + 8;
  pn = (size_t)cats_h264__mp4_read1474(sps + sn + 1, 2);
  pps = sps + sn + 3;
  if (pn < 2u || pn > 128u || pn > avcc.n - 11u-sn || avcc.n - 11u-sn - pn != (sps[1] == 100 ? 4u : 0u) || sps[0] != 0x67u || (sps[1] != 77u && sps[1] != 100u) || pps[0] != 0x68u || (sps[1] == 100 && memcmp(pps + pn, "\xfd\xf8\xf8\x00", 4)))return -1;
  unsigned shift = cats_h264__mp4_poc2_1481(sps, sn, pps, pn) ? 0u : 1u;
  cats_h264__mp4_header1474(&b, NULL, 0, w, h, 16, fps_num, fps_den, sps, sn, pps, pn, shift, 0);
  if (b.bad || b.n != initn || memcmp(init, input, initn)) {
    if (shift != 1)return -1;
    shift = 2;
    b.n = 0;
    b.bad = 0;
    cats_h264__mp4_header1474(&b, NULL, 0, w, h, 16, fps_num, fps_den, sps, sn, pps, pn, shift, 0);
    if (b.bad || b.n != initn || memcmp(init, input, initn))return -1;
  }
  while (off < input_bytes) {
    cats_h264__mp4_span1474 moof = {NULL, 0}, traf = {NULL, 0}, trun = {NULL, 0}, mdat = {NULL, 0};
    size_t moofn = 0, mdatn = 0, media = 0, nf = 0;
    const uint8_t *moofp = input + off,*isps = NULL,*ipps = NULL;
    size_t isn = 0, ipn = 0;
    uint64_t payload = 0;
    unsigned delay = 0;
    cats_h264__mp4_sample1474 idx[16];
    rc = -1;
    if (seq == UINT32_MAX || cats_h264__fmp4_next1475(input + off, input_bytes - off, "moof", &moof, &moofn))goto done;
    off += moofn;
    if (cats_h264__fmp4_next1475(input + off, input_bytes - off, "mdat", &mdat, &mdatn))goto done;
    off += mdatn;
    if (cats_h264__mp4_child1474(moof, "traf", &traf) || cats_h264__mp4_child1474(traf, "trun", &trun) || trun.n < 12u)goto done;
    nf = (size_t)cats_h264__mp4_read1474(trun.p + 4, 4);
    if (!nf || nf > 16u || trun.n != 12u+nf * 16u || nf > mdat.n / 12u)goto done;
    /* A constant full GOP size is inferable from the first non-final fragment. */
    if (prior_count && (nf > prior_count || (nf != prior_count && off != input_bytes)))goto done;
    if (shift && off != input_bytes && nf < 3u)goto done;
    prior_count = (unsigned)nf;
    if (total_frames > SIZE_MAX - nf || total_frames + nf > SIZE_MAX / fb || clock > UINT64_MAX - (uint64_t)nf * fps_den) {
      rc = -2;
      goto done;
    }
    if ((max_frames && total_frames + nf > max_frames) || (max_output_bytes && (total_frames + nf) * fb > max_output_bytes)) {
      rc = -2;
      goto done;
    }
    esn = 0;
    for (size_t i = 0; i < nf; i++) {
      size_t n = (size_t)cats_h264__mp4_read1474(trun.p + 12u+i * 16u+4u, 4);
      if (n < 12u || n > mdat.n - media)goto done;
      const uint8_t *p = mdat.p + media;
      unsigned aud = p[5];
      if (cats_h264__mp4_read1474(p, 4) != 2u || p[4] != 9u || (i == 0 ? aud != 0x10u : (aud != 0x30u && aud != 0x50u)) || cats_h264__mp4_read1474(p + 6, 4) != n - 10u)goto done;
      uint8_t a[6] = {0, 0, 0, 1, 9, (uint8_t)aud};
      rc = -2;
      if (cats_h264__append1373(&es, &esn, &escap, a, 6, 0))goto done;
      if (!i && (cats_h264__append1373(&es, &esn, &escap, sc, 4, 0) || cats_h264__append1373(&es, &esn, &escap, sps, sn, 0) || cats_h264__append1373(&es, &esn, &escap, sc, 4, 0) || cats_h264__append1373(&es, &esn, &escap, pps, pn, 0)))goto done;
      if (cats_h264__append1373(&es, &esn, &escap, sc, 4, 0) || cats_h264__append1373(&es, &esn, &escap, p + 10, n - 10u, 0))goto done;
      media += n;
      rc = -1;
    }
    if (media != mdat.n || cats_h264__mp4_index1474(es, esn, idx, nf, 16, &isps, &isn, &ipps, &ipn, &delay, &payload) || payload != mdat.n)goto done;
    b.p = mh;
    b.cap = sizeof(mh);
    b.n = 0;
    b.bad = 0;
    cats_h264__fmp4_moof1480(&b, idx, nf, seq + 1u, clock, fps_den, shift);
    if (b.bad || b.n != moofn || memcmp(mh, moofp, moofn))goto done;
    rc = (cats_h264__mp4_cabac1480(pps, pn) ? cats_h264_decode_video_cabac_v1478 : cats_h264_decode_video_b_v1473)(es, esn, nf * fb, nf, &dec, &dn, &dw, &dh, &df);
    if (rc)goto done;
    rc = -1;
    if (dw != w || dh != h || df != nf || dn != nf * fb)goto done;
    rc = -2;
    if (cats_h264__append1373(&out, &used, &cap, dec, dn, max_output_bytes))goto done;
    free(dec);
    dec = NULL;
    total_frames += nf;
    seq++;
    clock += (uint64_t)nf * fps_den;
  }
  rc = -1;
  if (!seq)goto done;
  *output = out;
  out = NULL;
  *size = used;
  *width = w;
  *height = h;
  *frames = total_frames;
  rc = 0;
done: free(es);
  free(dec);
  free(out);
  return rc;
}

/* v1478: Main-profile native CABAC I/P path. Normative range/state tables
 * (H.264 9.3; shared numeric values with the existing native HEVC engine).
 * No runtime dependency or imported reference codec implementation. */
static const uint8_t cats_h264__cabac1478_lps[64][4] = {
  {128, 176, 208, 240}, {128, 167, 197, 227}, {128, 158, 187, 216}, {123, 150, 178, 205},
  {116, 142, 169, 195}, {111, 135, 160, 185}, {105, 128, 152, 175}, {100, 122, 144, 166},
  {95, 116, 137, 158}, {90, 110, 130, 150}, {85, 104, 123, 142}, {81, 99, 117, 135},
  {77, 94, 111, 128}, {73, 89, 105, 122}, {69, 85, 100, 116}, {66, 80, 95, 110},
  {62, 76, 90, 104}, {59, 72, 86, 99}, {56, 69, 81, 94}, {53, 65, 77, 89},
  {51, 62, 73, 85}, {48, 59, 69, 80}, {46, 56, 66, 76}, {43, 53, 63, 72},
  {41, 50, 59, 69}, {39, 48, 56, 65}, {37, 45, 54, 62}, {35, 43, 51, 59},
  {33, 41, 48, 56}, {32, 39, 46, 53}, {30, 37, 43, 50}, {29, 35, 41, 48},
  {27, 33, 39, 45}, {26, 31, 37, 43}, {24, 30, 35, 41}, {23, 28, 33, 39},
  {22, 27, 32, 37}, {21, 26, 30, 35}, {20, 24, 29, 33}, {19, 23, 27, 31},
  {18, 22, 26, 30}, {17, 21, 25, 28}, {16, 20, 23, 27}, {15, 19, 22, 25},
  {14, 18, 21, 24}, {14, 17, 20, 23}, {13, 16, 19, 22}, {12, 15, 18, 21},
  {12, 14, 17, 20}, {11, 14, 16, 19}, {11, 13, 15, 18}, {10, 12, 15, 17},
  {10, 12, 14, 16}, {9, 11, 13, 15}, {9, 11, 12, 14}, {8, 10, 12, 14},
  {8, 9, 11, 13}, {7, 9, 11, 12}, {7, 9, 10, 12}, {7, 8, 10, 11},
  {6, 8, 9, 11}, {6, 7, 9, 10}, {6, 7, 8, 9}, {2, 2, 2, 2}
};
static const uint8_t cats_h264__cabac1478_next_lps[64] = {
  0, 0, 1, 2, 2, 4, 4, 5, 6, 7, 8, 9, 9, 11, 11, 12,
  13, 13, 15, 15, 16, 16, 18, 18, 19, 19, 21, 21, 22, 22, 23, 24,
  24, 25, 26, 26, 27, 27, 28, 29, 29, 30, 30, 30, 31, 32, 32, 33,
  33, 33, 34, 34, 35, 35, 35, 36, 36, 36, 37, 37, 37, 38, 38, 63
};

typedef struct {
  cats_h264__bits *w;
  cats_h264__reader *r;
  unsigned low, range, first;
  size_t pending, bins;
  uint8_t ctx[1024];
} cats_h264__cab1478;
static inline void cats_h264__cabinit1478(cats_h264__cab1478 *c, unsigned inter, unsigned qp)
{
  /* H.264 Tables 9-12..9-33, (m,n), I and cabac_init_idc=0. Only used ranges. */
  static const int8_t i3[][2] = {{20, -15}, {2, 54}, {3, 74}, {-28, 127}, {-23, 104}, {-6, 53}, {-1, 54}, {7, 51}};
  static const int8_t p11[][2] = {{23, 33}, {23, 2}, {21, 0}, {1, 9}, {0, 49}, {-37, 118}, {5, 57}, {-13, 78}, {-11, 65}, {1, 62}, {12, 49}, {-4, 73}, {17, 50}};
  static const int8_t p24[][2] = {{18, 64}, {9, 43}, {29, 0}, {26, 67}, {16, 90}, {9, 104}, {-46, 127}, {-20, 104}, {1, 67}, {-13, 78}, {-11, 65}, {1, 62}, {-6, 86}, {-17, 95}, {-6, 61}, {9, 45}};
  static const int8_t p40[][2] = {{-3, 69}, {-6, 81}, {-11, 96}, {6, 55}, {7, 67}, {-5, 86}, {2, 88}, {0, 58}, {-3, 76}, {-10, 94}, {5, 54}, {4, 69}, {-3, 81}, {0, 88}};
  static const int8_t p54[][2] = {{-7, 67}, {-5, 74}, {-4, 74}, {-5, 80}, {-7, 72}, {1, 58}};
  static const int8_t common60[][2] = {{0, 41}, {0, 63}, {0, 63}, {0, 63}, {-9, 83}, {4, 86}, {0, 97}, {-7, 72}, {13, 41}, {3, 62}};
  static const int8_t i73[][2] = {{-17, 127}, {-13, 102}, {0, 82}, {-7, 74}, {-21, 107}, {-27, 127}, {-31, 127}, {-24, 127}, {-18, 95}, {-27, 127}, {-21, 114}, {-30, 127}};
  static const int8_t i85[][2] = {{-17, 123}, {-12, 115}, {-16, 122}, {-11, 115}, {-12, 63}, {-2, 68}, {-15, 84}, {-13, 104}, {-3, 70}, {-8, 93}, {-10, 90}, {-30, 127}, {-1, 74}, {-6, 97}, {-7, 91}, {-20, 127}, {-4, 56}, {-5, 82}, {-7, 76}, {-22, 125}};
  static const int8_t i105[][2] = {{-7, 93}, {-11, 87}, {-3, 77}, {-5, 71}, {-4, 63}, {-4, 68}, {-12, 84}, {-7, 62}, {-7, 65}, {8, 61}, {5, 56}, {-2, 66}, {1, 64}, {0, 61}, {-2, 78}, {1, 50}, {7, 52}, {10, 35}, {0, 44}, {11, 38}, {1, 45}, {0, 46}, {5, 44}, {31, 17}, {1, 51}, {7, 50}, {28, 19}, {16, 33}, {14, 62}, {-13, 108}, {-15, 100}, {-13, 101}, {-13, 91}, {-12, 94}, {-10, 88}, {-16, 84}, {-10, 86}, {-7, 83}, {-13, 87}, {-19, 94}, {1, 70}, {0, 72}, {-5, 74}, {18, 59}, {-8, 102}, {-15, 100}, {0, 95}, {-4, 75}, {2, 72}, {-11, 75}, {-3, 71}, {15, 46}, {-13, 69}, {0, 62}, {0, 65}, {21, 37}, {-15, 72}, {9, 57}, {16, 54}, {0, 62}, {12, 72}};
  static const int8_t i166[][2] = {{24, 0}, {15, 9}, {8, 25}, {13, 18}, {15, 9}, {13, 19}, {10, 37}, {12, 18}, {6, 29}, {20, 33}, {15, 30}, {4, 45}, {1, 58}, {0, 62}, {7, 61}, {12, 38}, {11, 45}, {15, 39}, {11, 42}, {13, 44}, {16, 45}, {12, 41}, {10, 49}, {30, 34}, {18, 42}, {10, 55}, {17, 51}, {17, 46}, {0, 89}, {26, -19}, {22, -17}, {26, -17}, {30, -25}, {28, -20}, {33, -23}, {37, -27}, {33, -23}, {40, -28}, {38, -17}, {33, -11}, {40, -15}, {41, -6}, {38, 1}, {41, 17}, {30, -6}, {27, 3}, {26, 22}, {37, -16}, {35, -4}, {38, -8}, {38, -3}, {37, 3}, {38, 5}, {42, 0}, {35, 16}, {39, 22}, {14, 48}, {27, 37}, {21, 60}, {12, 68}, {2, 97}};
  static const int8_t i227[][2] = {{-3, 71}, {-6, 42}, {-5, 50}, {-3, 54}, {-2, 62}, {0, 58}, {1, 63}, {-2, 72}, {-1, 74}, {-9, 91}, {-5, 67}, {-5, 27}, {-3, 39}, {-2, 44}, {0, 46}, {-16, 64}, {-8, 68}, {-10, 78}, {-6, 77}, {-10, 86}, {-12, 92}, {-15, 55}, {-10, 60}, {-6, 62}, {-4, 65}, {-12, 73}, {-8, 76}, {-7, 80}, {-9, 88}, {-17, 110}, {-11, 97}, {-20, 84}, {-11, 79}, {-6, 73}, {-4, 74}, {-13, 86}, {-13, 96}, {-11, 97}, {-19, 117}, {-8, 78}, {-5, 33}, {-4, 48}, {-2, 53}, {-3, 62}, {-13, 71}, {-10, 79}, {-12, 86}, {-13, 90}, {-14, 97}};
  static const int8_t p105[][2] = {{-2, 85}, {-6, 78}, {-1, 75}, {-7, 77}, {2, 54}, {5, 50}, {-3, 68}, {1, 50}, {6, 42}, {-4, 81}, {1, 63}, {-4, 70}, {0, 67}, {2, 57}, {-2, 76}, {11, 35}, {4, 64}, {1, 61}, {11, 35}, {18, 25}, {12, 24}, {13, 29}, {13, 36}, {-10, 93}, {-7, 73}, {-2, 73}, {13, 46}, {9, 49}, {-7, 100}};
  static const int8_t p166[][2] = {{11, 28}, {2, 40}, {3, 44}, {0, 49}, {0, 46}, {2, 44}, {2, 51}, {0, 47}, {4, 39}, {2, 62}, {6, 46}, {0, 54}, {3, 54}, {2, 58}, {4, 63}, {6, 51}, {6, 57}, {7, 53}, {6, 52}, {6, 55}, {11, 45}, {14, 36}, {8, 53}, {-1, 82}, {7, 55}, {-3, 78}, {15, 46}, {22, 31}, {-1, 84}};
  static const int8_t p227[][2] = {{-6, 76}, {-2, 44}, {0, 45}, {0, 52}, {-3, 64}, {-2, 59}, {-4, 70}, {-4, 75}, {-8, 82}, {-17, 102}, {-9, 77}, {3, 24}, {0, 42}, {0, 48}, {0, 55}, {-6, 59}, {-7, 71}, {-12, 83}, {-11, 87}, {-30, 119}};
  static const int8_t p73[][2] = {{-27, 126}, {-28, 98}, {-25, 101}, {-23, 67}, {-28, 82}, {-20, 94}, {-16, 83}, {-22, 110}, {-21, 91}, {-18, 102}, {-13, 93}, {-29, 127}, {-7, 92}, {-5, 89}, {-7, 96}, {-13, 108}, {-3, 46}, {-1, 65}, {-1, 57}, {-9, 93}, {-3, 74}, {-9, 92}, {-8, 87}, {-23, 126}, {5, 54}, {6, 60}, {6, 59}, {6, 69}, {-1, 48}, {0, 68}, {-4, 69}, {-8, 88}};
  static const int8_t p134[][2] = {{9, 53}, {2, 53}, {5, 53}, {-2, 61}, {0, 56}, {0, 56}, {-13, 63}, {-5, 60}, {-1, 62}, {4, 57}, {-6, 69}, {4, 57}, {14, 39}, {4, 51}, {13, 68}, {3, 64}, {1, 61}, {9, 63}, {7, 50}, {16, 39}, {5, 44}, {4, 52}, {11, 48}, {-5, 60}, {-1, 59}, {0, 59}, {22, 33}, {5, 44}, {14, 43}, {-1, 78}, {0, 60}, {9, 69}};
  static const int8_t p195[][2] = {{25, 7}, {30, -7}, {28, 3}, {28, 4}, {32, 0}, {34, -1}, {30, 6}, {30, 6}, {32, 9}, {31, 19}, {26, 27}, {26, 30}, {37, 20}, {28, 34}, {17, 70}, {1, 67}, {5, 59}, {9, 67}, {16, 30}, {18, 32}, {18, 35}, {22, 29}, {24, 31}, {23, 38}, {18, 43}, {20, 41}, {11, 63}, {9, 59}, {9, 64}, {-1, 94}, {-2, 89}, {-9, 108}};
  static const int8_t p247[][2] = {{1, 58}, {-3, 29}, {-1, 36}, {1, 38}, {2, 43}, {-6, 55}, {0, 58}, {0, 64}, {-3, 74}, {-10, 90}, {0, 70}, {-4, 29}, {5, 31}, {7, 42}, {1, 59}, {-2, 58}, {-3, 72}, {-3, 81}, {-11, 97}, {0, 58}, {8, 5}, {10, 14}, {14, 18}, {13, 27}, {2, 40}, {0, 58}, {-3, 70}, {-6, 79}, {-8, 85}};
  memset(c->ctx, 0, sizeof(c->ctx));
  for (unsigned k = 0; k < 276; k++) {
    const int8_t *v = NULL;
    if (k >= 3 && k <= 10)v = i3[k - 3];
    if (k >= 60 && k <= 69)v = common60[k - 60];
    if (!inter) {
      if (k >= 73 && k <= 84)v = i73[k - 73];
      if (k >= 85 && k <= 104)v = i85[k - 85];
      if (k >= 105 && k <= 165)v = i105[k - 105];
      if (k >= 166 && k <= 226)v = i166[k - 166];
      if (k >= 227 && k <= 275)v = i227[k - 227];
    } else {
      if (k >= 11 && k <= 23)v = p11[k - 11];
      if (k >= 24 && k <= 39)v = p24[k - 24];
      if (k >= 40 && k <= 53)v = p40[k - 40];
      if (k >= 54 && k <= 59)v = p54[k - 54];
      if (k >= 73 && k <= 104)v = p73[k - 73];
      if (k >= 105 && k <= 133)v = p105[k - 105];
      if (k >= 134 && k <= 165)v = p134[k - 134];
      if (k >= 166 && k <= 194)v = p166[k - 166];
      if (k >= 195 && k <= 226)v = p195[k - 195];
      if (k >= 227 && k <= 246)v = p227[k - 227];
      if (k >= 247 && k <= 275)v = p247[k - 247];
    }
    if (v) {
      int n = cats_h264__floor_shift(v[0] * (int)qp, 4) + v[1];
      if (n < 1)n = 1;
      if (n > 126)n = 126;
      c->ctx[k] = (uint8_t)(n < 64 ? 2 * (63 - n) : 2 * (n - 64) +1);
    }
  }
}
static inline void cats_h264__cabrestart1478(cats_h264__cab1478 *c)
{
  c->range = 510;
  c->low = c->r ? cats_h264__get(c->r, 9) : 0;
  c->pending = 0;
  c->first = 1;
  if (c->r && c->low >= 510)c->r->bad = 1;
}
static inline void cats_h264__cabput1478(cats_h264__cab1478 *c, unsigned v)
{
  if (c->first)c->first = 0;
  else cats_h264__put(c->w, 1, v);
  while (c->pending) {
    cats_h264__put(c->w, 1, v ^ 1u);
    --c->pending;
  }
}
static inline void cats_h264__cabnorm1478(cats_h264__cab1478 *c)
{
  while (c->range < 256) {
    if (c->r)c->low = 2 * c->low + cats_h264__get(c->r, 1);
    else {
      if (c->low < 256)cats_h264__cabput1478(c, 0);
      else if (c->low >= 512) {
        c->low -= 512;
        cats_h264__cabput1478(c, 1);
      } else {
        c->low -= 256;
        c->pending++;
      }
      c->low *= 2;
    }
    c->range *= 2;
  }
}
static inline unsigned cats_h264__cabbin1478(cats_h264__cab1478 *c, unsigned ix, unsigned bit)
{
  unsigned state = c->ctx[ix] >> 1, mps = c->ctx[ix] & 1u, lps = cats_h264__cabac1478_lps[state][(c->range >> 6) & 3u];
  c->range -= lps;
  if (c->r)bit = c->low >= c->range ? mps ^ 1u : mps;
  if (bit != mps) {
    if (c->r)c->low -= c->range;
    else c->low += c->range;
    c->range = lps;
    if (!state)mps ^= 1u;
    state = cats_h264__cabac1478_next_lps[state];
  } else if (state < 62)state++;
  c->ctx[ix] = (uint8_t)(state * 2 + mps);
  cats_h264__cabnorm1478(c);
  c->bins++;
  return bit;
}
static inline unsigned cats_h264__cabep1478(cats_h264__cab1478 *c, unsigned v)
{
  if (c->r) {
    c->low = 2 * c->low + cats_h264__get(c->r, 1);
    v = c->low >= c->range;
    if (v)c->low -= c->range;
  } else {
    c->low = 2 * c->low + (v ? c->range : 0);
    if (c->low >= 1024) {
      c->low -= 1024;
      cats_h264__cabput1478(c, 1);
    } else if (c->low < 512)cats_h264__cabput1478(c, 0);
    else {
      c->low -= 512;
      c->pending++;
    }
  }
  c->bins++;
  return v;
}
static inline unsigned cats_h264__cabterm1478(cats_h264__cab1478 *c, unsigned v)
{
  c->range -= 2;
  c->bins++;
  if (c->r) {
    v = c->low >= c->range;
    if (!v)cats_h264__cabnorm1478(c);
    return v;
  }
  if (v) {
    c->low += c->range;
    c->range = 2;
    cats_h264__cabnorm1478(c);
    cats_h264__cabput1478(c, (c->low >> 9) & 1u);
    cats_h264__put(c->w, 2, ((c->low >> 7) & 3u) | 1u);
    cats_h264__align(c->w);
  } else cats_h264__cabnorm1478(c);
  return v;
}
/* Bypass unsigned exp-Golomb order k with leading ones, used by MVD and levels. */
static inline unsigned cats_h264__cabeg1478(cats_h264__cab1478 *c, unsigned v, unsigned k)
{
  if (c->r) {
    v = 0;
    while (cats_h264__cabep1478(c, 0)) {
      if (k >= 12) {
        c->r->bad = 1;
        return 0;
      }
      v += 1u << k++;
    }
    for (unsigned i = k; i; i--)v += cats_h264__cabep1478(c, 0) << (i - 1);
    return v;
  }
  while (v >= (1u << k)) {
    cats_h264__cabep1478(c, 1);
    v -= 1u << k++;
  }
  cats_h264__cabep1478(c, 0);
  for (unsigned i = k; i; i--)cats_h264__cabep1478(c, (v >> (i - 1)) & 1u);
  return 0;
}
static inline int cats_h264__cabmvd1478(cats_h264__cab1478 *c, unsigned base, unsigned neighbors, int delta)
{
  unsigned a = (unsigned)abs(delta);
  if (!cats_h264__cabbin1478(c, base + (neighbors > 2) + (neighbors > 32), a != 0))return 0;
  unsigned n = 1;
  while (n < 9 && cats_h264__cabbin1478(c, base + 3 + (n < 4 ? n - 1 : 3), a > n))n++;
  if (n == 9)n += cats_h264__cabeg1478(c, a >= 9 ? a - 9 : 0, 3);
  if (!c->r)n = a;
  return cats_h264__cabep1478(c, delta < 0) ? -(int)n : (int)n;
}
/* Context-coded significant/last flags, reverse-level order, bypass sign.
 * category 2=luma 4x4, 3=chroma DC, 4=chroma AC. */
static inline unsigned cats_h264__cabcoeff1478(cats_h264__cab1478 *c, unsigned cat, unsigned ctx, int a[16], unsigned count)
{
  static const unsigned sig[13] = {105, 120, 134, 149, 152, 0, 0, 0, 513, 0, 0, 0, 557}, last[13] = {166, 181, 195, 210, 213, 0, 0, 0, 601, 0, 0, 0, 645}, level[13] = {227, 237, 247, 257, 266, 0, 0, 0, 972, 0, 0, 0, 1002}, flag[13] = {85, 89, 93, 97, 101, 0, 0, 0, 468, 0, 0, 0, 480};
  static const uint8_t scan8[8] = {0, 2, 1, 4, 6, 3, 5, 7}, ctx8[8] = {0, 0, 1, 1, 2, 2, 2, 2};
  unsigned dc422 = cat == 3 && count == 8, lim = dc422 ? 3u : 4u;
  int v[16] = {0};
  unsigned n = 0, pos[16], end = 0;
  if (!c->r) {
    for (unsigned k = 0; k < count; k++) {
      v[k] = a[count == 4 ? k : dc422 ? scan8[k] : cats_h264__scan1375[k + (count == 15)]];
      if (v[k])end = k + 1;
    }
  }
  if (!cats_h264__cabbin1478(c, flag[cat] + ctx, end != 0))return 0;
  for (unsigned k = 0; k < count; k++) {
    unsigned has = k + 1 == count ? 1 : cats_h264__cabbin1478(c, sig[cat] + (dc422 ? ctx8[k] : k), v[k] != 0);
    if (has) {
      pos[n++] = k;
      if (k + 1 == count || cats_h264__cabbin1478(c, last[cat] + (dc422 ? ctx8[k] : k), k + 1 == end))break;
    }
  }
  unsigned ones = 0, large = 0;
  for (unsigned i = n; i; i--) {
    unsigned k = pos[i - 1], mag = (unsigned)abs(v[k]), a1 = 1;
    if (cats_h264__cabbin1478(c, level[cat] + (large ? 0 : 1 + (ones > 3 ? 3 : ones)), mag > 1)) {
      unsigned lx = level[cat] + 5 + (large > lim ? lim : large);
      a1 = 2;
      while (a1 < 15 && cats_h264__cabbin1478(c, lx, mag > a1))a1++;
      if (a1 == 15)a1 += cats_h264__cabeg1478(c, mag >= 15 ? mag - 15 : 0, 0);
      large++;
    } else ones++;
    if (!c->r)a1 = mag;
    unsigned sign = cats_h264__cabep1478(c, v[k] < 0);
    if (c->r) {
      if (a1 > 64) {
        c->r->bad = 1;
        return 0;
      }
      a[count == 4 ? k : dc422 ? scan8[k] : cats_h264__scan1375[k + (count == 15)]] = sign ? -(int)a1 : (int)a1;
    }
  }
  return n;
}
/* High-profile 8x8 luma transform (H.264 8.5.7, 8.5.13 and 9.3).
 * The flat scaling lists are implicit; no transform bypass or custom matrices.
 * All arithmetic is bounded before the inverse transform. The encoder projects
 * residuals onto the inverse-transform basis, then verifies reconstructed pixels. */
static inline void cats_h264__tx8init1499(cats_h264__cab1478 *c, unsigned inter, unsigned qp)
{
  static const int8_t i[37][2] = {{31, 21}, {31, 31}, {25, 50}, {-17, 120}, {-20, 112}, {-18, 114}, {-11, 85}, {-15, 92}, {-14, 89}, {-26, 71}, {-15, 81}, {-14, 80}, {0, 68}, {-14, 70}, {-24, 56}, {-23, 68}, {-24, 50}, {-11, 74}, {23, -13}, {26, -13}, {40, -15}, {49, -14}, {44, 3}, {45, 6}, {44, 34}, {33, 54}, {19, 82}, {-3, 75}, {-1, 23}, {1, 34}, {1, 43}, {0, 54}, {-2, 55}, {0, 61}, {1, 64}, {0, 68}, {-9, 92}};
  static const int8_t p[37][2] = {{12, 40}, {11, 51}, {14, 59}, {-4, 79}, {-7, 71}, {-5, 69}, {-9, 70}, {-8, 66}, {-10, 68}, {-19, 73}, {-12, 69}, {-16, 70}, {-15, 67}, {-20, 62}, {-19, 70}, {-16, 66}, {-22, 65}, {-20, 63}, {9, -2}, {26, -9}, {33, -9}, {39, -7}, {41, -2}, {45, 3}, {49, 9}, {45, 27}, {36, 59}, {-6, 66}, {-7, 35}, {-7, 42}, {-8, 45}, {-5, 48}, {-12, 56}, {-6, 60}, {-5, 62}, {-8, 66}, {-8, 76}};
  for (unsigned k = 0; k < 37u; k++) {
    const int8_t *v = inter ? p[k] : i[k];
    int x = cats_h264__floor_shift(v[0] * (int)qp, 4) + v[1];
    if (x < 1)x = 1;
    if (x > 126)x = 126;
    c->ctx[399 + k] = (uint8_t)(x < 64 ? 2 * (63 - x) : 2 * (x - 64) +1);
  }
}
static inline void cats_h264__tx8line1499(const int d[8], int g[8])
{
  int e0 = d[0] + d[4], e2 = d[0] - d[4], e4 = cats_h264__floor_shift(d[2], 1) - d[6], e6 = d[2] + cats_h264__floor_shift(d[6], 1);
  int e1 = -d[3] + d[5] - d[7] - cats_h264__floor_shift(d[7], 1), e3 = d[1] + d[7] - d[3] - cats_h264__floor_shift(d[3], 1), e5 = -d[1] + d[7] + d[5] + cats_h264__floor_shift(d[5], 1), e7 = d[3] + d[5] + d[1] + cats_h264__floor_shift(d[1], 1);
  int f0 = e0 + e6, f2 = e2 + e4, f4 = e2 - e4, f6 = e0 - e6, f1 = e1 + cats_h264__floor_shift(e7, 2), f3 = e3 + cats_h264__floor_shift(e5, 2), f5 = cats_h264__floor_shift(e3, 2) - e5, f7 = e7 - cats_h264__floor_shift(e1, 2);
  g[0] = f0 + f7;
  g[1] = f2 + f5;
  g[2] = f4 + f3;
  g[3] = f6 + f1;
  g[4] = f6 - f1;
  g[5] = f4 - f3;
  g[6] = f2 - f5;
  g[7] = f0 - f7;
}
static inline unsigned cats_h264__tx8scale1499(unsigned i, unsigned qp)
{
  static const uint8_t map[16] = {0, 3, 4, 3, 3, 1, 5, 1, 4, 5, 2, 5, 3, 1, 5, 1};
  static const uint8_t s[6][6] = {{20, 18, 32, 19, 25, 24}, {22, 19, 35, 21, 28, 26}, {26, 23, 42, 24, 33, 31}, {28, 25, 45, 26, 35, 33}, {32, 28, 51, 30, 40, 38}, {36, 32, 58, 34, 46, 43}};
  return (unsigned)s[qp % 6][map[((i / 8) % 4) * 4 + i % 4]] << (qp / 6);
}
static inline int cats_h264__tx8inverse1499(const int a[64], unsigned qp, int r[64])
{
  int t[64], d[8], g[8];
  for (unsigned y = 0; y < 8; y++) {
    for (unsigned x = 0; x < 8; x++) {
      unsigned i = y * 8 + x;
      if (a[i] < -4095 || a[i] > 4095)return -1;
      d[x] = cats_h264__floor_shift(a[i] * (int)cats_h264__tx8scale1499(i, qp) +2, 2);
      if (d[x] < -32768 || d[x] > 32767)return -1;
    }
    cats_h264__tx8line1499(d, t + y * 8);
  }
  for (unsigned x = 0; x < 8; x++) {
    for (unsigned y = 0; y < 8; y++)d[y] = t[y * 8 + x];
    cats_h264__tx8line1499(d, g);
    for (unsigned y = 0; y < 8; y++)r[y * 8 + x] = cats_h264__floor_shift(g[y] + 32, 6);
  }
  return 0;
}
static inline int cats_h264__tx8quant1499(const int src[64], const int pred[64], unsigned qp, unsigned error, int a[64])
{
  int basis[8][8], norm[8], tmp[8][8], r[64];
  for (unsigned u = 0; u < 8; u++) {
    int v[8] = {0};
    v[u] = 8;
    cats_h264__tx8line1499(v, basis[u]);
    norm[u] = 0;
    for (unsigned x = 0; x < 8; x++)norm[u] += basis[u][x] * basis[u][x];
  }
  for (unsigned y = 0; y < 8; y++)for (unsigned u = 0; u < 8; u++) {
      int t = 0;
      for (unsigned x = 0; x < 8; x++)t += (src[y * 8 + x] - pred[y * 8 + x]) * basis[u][x];
      tmp[y][u] = t;
    }
  for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
      int64_t t = 0;
      unsigned i = v * 8 + u;
      for (unsigned y = 0; y < 8; y++)t += (int64_t)tmp[y][u] * basis[v][y];
      int64_t den = (int64_t)norm[u] * norm[v] * cats_h264__tx8scale1499(i, qp);
      int64_t mag = ((t < 0 ? -t : t) * 16384 + den / 2) / den;
      if (mag > 4095)return 0;
      a[i] = (int)(t < 0 ? -mag : mag);
    }
  if (cats_h264__tx8inverse1499(a, qp, r))return 0;
  for (unsigned i = 0; i < 64; i++)if ((unsigned)abs(src[i] - (int)cats_h264__clip1374(pred[i] + r[i])) > error)return 0;
  return 1;
}
static inline unsigned cats_h264__tx8mask1499(const int a[256])
{
  unsigned mask = 0;
  for (unsigned b = 0; b < 4; b++)for (unsigned i = 0; i < 64; i++)if (a[b * 64 + i]) {
        mask |= 1u << b;
        break;
      }
  return mask;
}
static inline int cats_h264__tx8add1499(uint8_t *rec, unsigned fw, unsigned bx, unsigned by, const int a[256], unsigned qp)
{
  for (unsigned b = 0; b < 4; b++) {
    int r[64];
    if (cats_h264__tx8inverse1499(a + b * 64, qp, r))return -1;
    unsigned x = bx * 16 + (b % 2) * 8, y = by * 16 + (b / 2) * 8;
    for (unsigned k = 0; k < 64; k++) {
      size_t at = (size_t)(y + k / 8) * fw + x + k % 8;
      rec[at] = (uint8_t)cats_h264__clip1374(rec[at] + r[k]);
    }
  }
  return 0;
}
static inline unsigned cats_h264__tx8coeff1499(cats_h264__cab1478 *c, int a[64])
{
  static const uint8_t scan[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
  static const uint8_t sig[63] = {0, 1, 2, 3, 4, 5, 5, 4, 4, 3, 3, 4, 4, 4, 5, 5, 4, 4, 4, 4, 3, 3, 6, 7, 7, 7, 8, 9, 10, 9, 8, 7, 7, 6, 11, 12, 13, 11, 6, 7, 8, 9, 14, 10, 9, 8, 6, 11, 12, 13, 11, 6, 9, 14, 10, 9, 11, 12, 13, 11, 14, 10, 12};
  unsigned n = 0, pos[64], end = 0;
  if (!c->r)for (unsigned i = 0; i < 64; i++)if (a[scan[i]])end = i + 1;
  for (unsigned k = 0; k < 64; k++) {
    unsigned has = k == 63 ? 1 : cats_h264__cabbin1478(c, 402 + sig[k], a[scan[k]] != 0);
    if (has) {
      pos[n++] = k;
      unsigned last = k == 0 ? 0 : k < 16 ? 1 : k < 32 ? 2 : k < 40 ? 3 : k < 48 ? 4 : k < 52 ? 5 : k < 56 ? 6 : k < 60 ? 7 : 8;
      if (k == 63 || cats_h264__cabbin1478(c, 417 + last, k + 1 == end))break;
    }
  }
  unsigned ones = 0, large = 0;
  for (unsigned i = n; i; i--) {
    unsigned k = scan[pos[i - 1]], mag = (unsigned)abs(a[k]), v = 1;
    if (cats_h264__cabbin1478(c, 426 + (large ? 0 : 1 + (ones > 3 ? 3 : ones)), mag > 1)) {
      unsigned ix = 431 + (large > 4 ? 4 : large);
      v = 2;
      while (v < 15 && cats_h264__cabbin1478(c, ix, mag > v))v++;
      if (v == 15)v += cats_h264__cabeg1478(c, mag >= 15 ? mag - 15 : 0, 0);
      large++;
    } else ones++;
    if (!c->r)v = mag;
    unsigned sign = cats_h264__cabep1478(c, a[k] < 0);
    if (c->r) {
      if (v > 4095) {
        c->r->bad = 1;
        return 0;
      }
      a[k] = sign ? -(int)v : (int)v;
    }
  }
  return n;
}

typedef struct {
  uint8_t type, cbp, cm, dc;
  uint16_t dx, dy;
  uint16_t mx[16], my[16];
} cats_h264__cabmb1478;
/* type: 0 skip, 1 inter, 2 I16, 3 PCM, 4 I4. dc bits: Y=1, U=2, V=4; bit 3=8x8 luma transform. */
/* Normative sample filter with CABAC MB metadata and both short-term
 * reference lists. v1497 compares physical picture identities and swapped
 * motion vectors when L0/L1 overlap; legacy distinct-list path is retained. */
static inline unsigned cats_h264__cab_type1485(const void *mb, size_t stride, size_t i)
{
  return ((const cats_h264__cabmb1478*)((const uint8_t*)mb + i * stride))->type;
}
static inline unsigned cats_h264__cab_qp1485(const void *mb, size_t stride, size_t i, unsigned qp)
{
  return cats_h264__cab_type1485(mb, stride, i) == 3 ? 0 : qp;
}
static inline unsigned cats_h264__cab_intra1485(unsigned t)
{
  return t >= 2 && t <= 4;
}
static inline unsigned cats_h264__cab_bs1497(unsigned mw, const void *mb, size_t stride, const uint8_t *nz, const cats_h264__mv1373 *mv, const cats_h264__mv1373 *mv1, unsigned px, unsigned py, unsigned qx, unsigned qy, unsigned edge, unsigned overlap)
{
  size_t pm = (size_t)(py / 4) * mw + px / 4, qm = (size_t)(qy / 4) * mw + qx / 4, p = (size_t)py * mw * 4 + px, q = (size_t)qy * mw * 4 + qx;
  if (cats_h264__cab_intra1485(cats_h264__cab_type1485(mb, stride, pm)) || cats_h264__cab_intra1485(cats_h264__cab_type1485(mb, stride, qm)))return edge ? 4 : 3;
  if (nz[p] || nz[q])return 2;
  if (overlap && mv1) {
    cats_h264__mv1373 a[2] = {mv[p], mv1[p]}, b[2] = {mv[q], mv1[q]};
    if (a[1].ref >= 0)a[1].ref = a[1].ref ? a[1].ref - 1 : 3;
    if (b[1].ref >= 0)b[1].ref = b[1].ref ? b[1].ref - 1 : 3;
    for (unsigned swap = 0; swap < 2; swap++) {
      unsigned same = 1;
      for (unsigned l = 0; l < 2; l++) {
        cats_h264__mv1373 x = a[l], y = b[l ^ swap];
        if (x.ref != y.ref || (x.ref >= 0 && (abs(x.x - y.x) >= 4 || abs(x.y - y.y) >= 4)))same = 0;
      }
      if (same)return 0;
    }
    return 1;
  }
  const cats_h264__mv1373 *maps[2] = {mv, mv1};
  for (unsigned l = 0; l < 2; l++)if (maps[l]) {
      const cats_h264__mv1373 *a = maps[l] + p,*b = maps[l] + q;
      if (a->ref != b->ref || (a->ref >= 0 && (abs(a->x - b->x) >= 4 || abs(a->y - b->y) >= 4)))return 1;
    }
  return 0;
}
static inline unsigned cats_h264__cab_bs1485(unsigned mw, const void *mb, size_t stride, const uint8_t *nz, const cats_h264__mv1373 *mv, const cats_h264__mv1373 *mv1, unsigned px, unsigned py, unsigned qx, unsigned qy, unsigned edge)
{
  return cats_h264__cab_bs1497(mw, mb, stride, nz, mv, mv1, px, py, qx, qy, edge, 0);
}
static inline int cats_h264__cab_filter_header1485(cats_h264__reader *r, unsigned *enabled, int *a, int *b)
{
  unsigned idc = cats_h264__read_ue(r);
  if (r->bad || idc > 2)return -1;
  *enabled = idc != 1;
  *a = *b = 0;
  if (*enabled) {
    int x = cats_h264__read_se1374(r), y = cats_h264__read_se1374(r);
    if (r->bad || x < -6 || x > 6 || y < -6 || y > 6)return -1;
    *a = 2 * x;
    *b = 2 * y;
  }
  return 0;
}
static inline void cats_h264__cab_filter_write1485(cats_h264__bits *w, unsigned enabled)
{
  cats_h264__ue(w, enabled ? 0 : 1);
  if (enabled) {
    cats_h264__se1373(w, 0);
    cats_h264__se1373(w, 0);
  }
}
static inline void cats_h264__cab_deblock1497(uint8_t *pic, unsigned fw, unsigned fh, unsigned mw, unsigned mh, const cats_h264__mv1373 *mv, const cats_h264__mv1373 *mv1, const uint8_t *nz, const void *mb, size_t mbstride, unsigned qp, int offa, int offb, unsigned overlap)
{
  size_t fy = (size_t)fw * fh;
  for (unsigned my = 0; my < mh; my++)for (unsigned mx = 0; mx < mw; mx++) {
      for (unsigned e = 0; e < 4; e++) {
        if ((e & 1) && (((const cats_h264__cabmb1478*)((const uint8_t *)mb + ((size_t)my * mw + mx) * mbstride))->dc & 8))continue;
        unsigned x = mx * 16u+e * 4u;
        if (!x)continue;
        for (unsigned k = 0; k < 16; k++) {
          unsigned y = my * 16u+k, qx = x / 4u, qy = y / 4u, bs = cats_h264__cab_bs1497(mw, mb, mbstride, nz, mv, mv1, qx - 1u, qy, qx, qy, e == 0u, overlap);
          if (bs) {
            size_t pm = (size_t)(qy / 4u) * mw + (qx - 1u) / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
            cats_h264__filter_line1383(pic, (size_t)y * fw + x, 1, (int)fw, bs, cats_h264__cab_qp1485(mb, mbstride, pm, qp), cats_h264__cab_qp1485(mb, mbstride, qm, qp), 0u, offa, offb);
          }
        }
      }
      for (unsigned e = 0; e < 4; e++) {
        if ((e & 1) && (((const cats_h264__cabmb1478*)((const uint8_t *)mb + ((size_t)my * mw + mx) * mbstride))->dc & 8))continue;
        unsigned y = my * 16u+e * 4u;
        if (!y)continue;
        for (unsigned k = 0; k < 16; k++) {
          unsigned x = mx * 16u+k, qx = x / 4u, qy = y / 4u, bs = cats_h264__cab_bs1497(mw, mb, mbstride, nz, mv, mv1, qx, qy - 1u, qx, qy, e == 0u, overlap);
          if (bs) {
            size_t pm = (size_t)((qy - 1u) / 4u) * mw + qx / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
            cats_h264__filter_line1383(pic, (size_t)y * fw + x, fw, 1, bs, cats_h264__cab_qp1485(mb, mbstride, pm, qp), cats_h264__cab_qp1485(mb, mbstride, qm, qp), 0u, offa, offb);
          }
        }
      }
      for (unsigned c = 1; c < 3; c++) {
        unsigned sw = fw / 2u;
        size_t base = fy + (c - 1u) * fy / 4u;
        for (unsigned e = 0; e < 2; e++) {
          unsigned x = mx * 8u+e * 4u;
          if (!x)continue;
          for (unsigned k = 0; k < 8; k++) {
            unsigned y = my * 8u+k, qx = x / 2u, qy = y / 2u, bs = cats_h264__cab_bs1497(mw, mb, mbstride, nz, mv, mv1, qx - 1u, qy, qx, qy, e == 0u, overlap);
            if (bs) {
              size_t pm = (size_t)(qy / 4u) * mw + (qx - 1u) / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
              cats_h264__filter_line1383(pic, (size_t)base + (size_t)y * sw + x, 1, (int)sw, bs, cats_h264__qpc1377(cats_h264__cab_qp1485(mb, mbstride, pm, qp)), cats_h264__qpc1377(cats_h264__cab_qp1485(mb, mbstride, qm, qp)), 1u, offa, offb);
            }
          }
        }
        for (unsigned e = 0; e < 2; e++) {
          unsigned y = my * 8u+e * 4u;
          if (!y)continue;
          for (unsigned k = 0; k < 8; k++) {
            unsigned x = mx * 8u+k, qx = x / 2u, qy = y / 2u, bs = cats_h264__cab_bs1497(mw, mb, mbstride, nz, mv, mv1, qx, qy - 1u, qx, qy, e == 0u, overlap);
            if (bs) {
              size_t pm = (size_t)((qy - 1u) / 4u) * mw + qx / 4u, qm = (size_t)(qy / 4u) * mw + qx / 4u;
              cats_h264__filter_line1383(pic, (size_t)base + (size_t)y * sw + x, (int)sw, 1, bs, cats_h264__qpc1377(cats_h264__cab_qp1485(mb, mbstride, pm, qp)), cats_h264__qpc1377(cats_h264__cab_qp1485(mb, mbstride, qm, qp)), 1u, offa, offb);
            }
          }
        }
      }
    }
}
static inline void cats_h264__cab_deblock1485(uint8_t *pic, unsigned fw, unsigned fh, unsigned mw, unsigned mh, const cats_h264__mv1373 *mv, const cats_h264__mv1373 *mv1, const uint8_t *nz, const void *mb, size_t mbstride, unsigned qp, int offa, int offb)
{
  cats_h264__cab_deblock1497(pic, fw, fh, mw, mh, mv, mv1, nz, mb, mbstride, qp, offa, offb, 0);
}
static inline unsigned cats_h264__cabcbp1478(cats_h264__cab1478 *c, unsigned a, unsigned b, unsigned v)
{
  unsigned cb = 0;
  for (unsigned k = 0; k < 4; k++) {
    unsigned l = k & 1u ? ((cb >> (k - 1)) & 1u) : ((a >> (k + 1)) & 1u), t = k & 2u ? ((cb >> (k - 2)) & 1u) : ((b >> (k + 2)) & 1u);
    cb |= cats_h264__cabbin1478(c, 73 + !l + 2 * !t, (v >> k) & 1u) << k;
  }
  a = (a >> 4) & 3;
  b = (b >> 4) & 3;
  if (cats_h264__cabbin1478(c, 77 + (a > 0) +2 * (b > 0), v >= 16))cb |= (1 + cats_h264__cabbin1478(c, 81 + (a == 2) +2 * (b == 2), v >= 32)) << 4;
  return cb;
}
static inline unsigned cats_h264__cabnzctx1478(const uint8_t *z, unsigned stride, unsigned x, unsigned y, unsigned intra)
{
  return (x ? z[(size_t)y * stride + x - 1] != 0 : intra) +2 * (y ? z[(size_t)(y - 1) * stride + x] != 0 : intra);
}
static inline void cats_h264__cabres1478(cats_h264__cab1478 *c, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, cats_h264__cabmb1478 *m, cats_h264__cabmb1478 a, cats_h264__cabmb1478 b, int dc[16], int ac[256], cats_h264__chroma1376 *ch)
{
  unsigned i16 = m->type == 2, intra = i16 || m->type == 4;
  if (i16 && cats_h264__cabcoeff1478(c, 0, (!bx || ((a.dc & 1) != 0)) + 2 * (!by || ((b.dc & 1) != 0)), dc, 16))m->dc |= 1;
  if (m->dc & 8) {
    for (unsigned b8 = 0; b8 < 4; b8++) {
      unsigned n = (m->cbp & (1u << b8)) ? cats_h264__tx8coeff1499(c, ac + b8 * 64) : 0;
      for (unsigned i = 0; i < 4; i++) {
        unsigned x = 4 * bx + 2 * (b8 % 2) + i % 2, y = 4 * by + 2 * (b8 / 2) + i / 2;
        nz[(size_t)y * mw * 4 + x] = (uint8_t)n;
      }
    }
  } else for (unsigned i = 0; i < 16; i++) {
      unsigned x = 4 * bx + cats_h264__dc_x1374(i), y = 4 * by + cats_h264__dc_y1374(i);
      uint8_t *z = nz + (size_t)y * mw * 4 + x;
      *z = (uint8_t)((m->cbp & (1u << (i / 4))) ? cats_h264__cabcoeff1478(c, i16 ? 1 : 2, cats_h264__cabnzctx1478(nz, mw * 4, x, y, intra), ac + 16 * i, i16 ? 15 : 16) : 0);
    }
  if (m->cbp >= 16)for (unsigned p = 0; p < 2; p++) {
      unsigned bit = 2u << p;
      if (cats_h264__cabcoeff1478(c, 3, ((bx ? (a.dc & bit) != 0 : intra)) + 2 * (by ? (b.dc & bit) != 0 : intra), ch->dc[p], 4))m->dc |= (uint8_t)bit;
    }
  for (unsigned p = 0; p < 2; p++) {
    uint8_t *z = nz + (size_t)mw * mh * (16 + 4 * p);
    for (unsigned i = 0; i < 4; i++) {
      unsigned x = bx * 2 + (i & 1), y = by * 2 + i / 2;
      z[(size_t)y * mw * 2 + x] = (uint8_t)(m->cbp >= 32 ? cats_h264__cabcoeff1478(c, 4, cats_h264__cabnzctx1478(z, mw * 2, x, y, intra), ch->ac[p][i], 15) : 0);
    }
  }
}
static inline unsigned cats_h264__caberror1478(const uint8_t *p, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by)
{
  cats_h264_video_stats st = {0, 0, 0, 0, 0, 0, 0};
  cats_h264__error1374(p, cur, w, h, bx, by, &st);
  return st.max_sample_error;
}
static inline int cats_h264__cab_intra1478(uint8_t *p, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned error, unsigned *ym, unsigned *cm)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u;
  for (unsigned y = 0; y < 4; y++) {
    if (!cats_h264__i16pred1380(p, fw, fh, bx, by, y))continue;
    for (unsigned z = 0; z < 4; z++) {
      if (cats_h264__cpred1379(p, fw, fh, bx, by, z) && cats_h264__caberror1478(p, cur, w, h, bx, by) <= error) {
        *ym = y;
        *cm = z;
        return 1;
      }
    }
  }
  return 0;
}
static inline int cats_h264__cab_intra_res1478(uint8_t *p, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned error, unsigned qp, unsigned *ym, unsigned *cm, int dc[16], int ac[256], cats_h264__chroma1376 *ch)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, dq = (unsigned)cats_h264__dq1377(0, qp);
  cats_h264__mv1373 zero = {0, 0, 0};
  for (unsigned y = 0; y < 4; y++) {
    if (!cats_h264__i16pred1380(p, fw, fh, bx, by, y))continue;
    int means[16];
    for (unsigned i = 0; i < 16; i++) {
      unsigned xx = 4 * cats_h264__dc_x1374(i), yy = 4 * cats_h264__dc_y1374(i), x = bx * 16 + xx, z = by * 16 + yy;
      int src[16], pred[16], sum = 0;
      for (unsigned j = 0; j < 16; j++) {
        src[j] = (int)cats_h264__sample(cur, w, w, h, x + j % 4, z + j / 4);
        pred[j] = p[(size_t)(z + j / 4) * fw + x + j % 4];
        sum += src[j] - pred[j];
      }
      means[yy + xx / 4] = sum * 4;
      (void)cats_h264__quant1377(src, pred, error, ac + 16 * i, qp);
      ac[16 * i] = 0;
    }
    cats_h264__had16_1380(means, dc);
    for (unsigned i = 0; i < 16; i++) {
      int v = (abs(dc[i]) + (int)(2 * dq)) / (int)(4 * dq);
      if (v > 64)v = 64;
      dc[i] = dc[i] < 0 ? -v : v;
    }
    if (cats_h264__i16add1380(p, fw, bx, by, dc, ac, qp))continue;
    unsigned peak = 0;
    for (unsigned j = 0; j < 16; j++)for (unsigned i = 0; i < 16; i++) {
        unsigned x = bx * 16 + i, z = by * 16 + j, e = (unsigned)abs((int)cats_h264__sample(cur, w, w, h, x, z) - p[(size_t)z * fw + x]);
        if (e > peak)peak = e;
      }
    if (peak > error)continue;
    for (unsigned z = 0; z < 4; z++) {
      unsigned qc = cats_h264__qpc1377(qp);
      if (!cats_h264__cpred1379(p, fw, fh, bx, by, z) || !cats_h264__try_chroma1377(cur, p, w, h, bx, by, zero, error, ch, qc) || cats_h264__add_chroma1377(p, fw, fh, bx, by, ch, qc))continue;
      if (cats_h264__caberror1478(p, cur, w, h, bx, by) <= error) {
        *ym = y;
        *cm = z;
        return 1;
      }
    }
  }
  return 0;
}
/* v1479: I_NxN with 4x4 transform, using the shared native prediction and
 * quantization engine. Mode syntax 68/69 is context-coded (LSB first). */
static inline unsigned cats_h264__cab_i4mode1479(cats_h264__cab1478 *c, unsigned mp, unsigned mode)
{
  if (cats_h264__cabbin1478(c, 68, mode == mp))return mp;
  unsigned rem = mode - (mode > mp), v = 0;
  for (unsigned k = 0; k < 3; k++)v |= cats_h264__cabbin1478(c, 69, (rem >> k) & 1u) << k;
  return v + (v >= mp);
}
static inline unsigned cats_h264__cab_chromamode1479(cats_h264__cab1478 *c, cats_h264__cabmb1478 a, cats_h264__cabmb1478 b, unsigned mode)
{
  if (!cats_h264__cabbin1478(c, 64 + (a.cm != 0) + (b.cm != 0), mode != 0))return 0;
  if (!cats_h264__cabbin1478(c, 67, mode > 1))return 1;
  return 2 + cats_h264__cabbin1478(c, 67, mode > 2);
}
static inline int cats_h264__cab_try_i41479(uint8_t *p, uint8_t *nz, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err, unsigned modes[16], unsigned mpms[16], unsigned *cm, int ac[256], cats_h264__chroma1376 *ch)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, mw = fw / 16, mh = fh / 16, stride = mw * 4;
  uint8_t *m = nz + (size_t)mw * mh * 24;
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 16 + 4 * cats_h264__dc_x1374(i), y = by * 16 + 4 * cats_h264__dc_y1374(i), mp = cats_h264__mpm1379(m, stride, x / 4, y / 4), best = ~0u, choice = 2;
    int src[16], bestpred[16];
    for (unsigned j = 0; j < 16; j++)src[j] = (int)cats_h264__sample(cur, w, w, h, x + j % 4, y + j / 4);
    for (unsigned k = 0; k < 9; k++) {
      unsigned mode = k == 0 ? 2 : k <= 2 ? k - 1 : k;
      int pred[16], c[16];
      if (!cats_h264__i4pred1379(p, fw, x, y, i, mode, pred) || !cats_h264__quant1377(src, pred, err, c, qp))continue;
      unsigned peak, dist = cats_h264__cost1377(src, pred, c, err, &peak, qp), score = (mode == mp ? 1u : 4u) * 256u+dist;
      /* CAVLC proxy ranks coefficients; actual CABAC syntax is emitted below. */
      uint8_t tmp[256], nn;
      cats_h264__bits t = {tmp, sizeof(tmp), 0, 0};
      cats_h264__write4x4_1375(&t, 0, c, &nn);
      if (t.bad)continue;
      score += (unsigned)t.pos * 256u;
      if (score < best) {
        best = score;
        choice = mode;
        memcpy(ac + 16 * i, c, sizeof(c));
        memcpy(bestpred, pred, sizeof(pred));
      }
    }
    if (best == ~0u)return 0;
    modes[i] = choice;
    mpms[i] = mp;
    m[(size_t)(y / 4)*stride + x / 4] = (uint8_t)choice;
    cats_h264__i4put1379(p, fw, x, y, bestpred, ac + 16 * i, qp);
  }
  unsigned best = ~0u, choice = 0, qc = cats_h264__qpc1377(qp);
  cats_h264__mv1373 zero = {0, 0, 0};
  for (unsigned mode = 0; mode < 4; mode++) {
    cats_h264__chroma1376 cc;
    if (!cats_h264__cpred1379(p, fw, fh, bx, by, mode) || !cats_h264__try_chroma1377(cur, p, w, h, bx, by, zero, err, &cc, qc))continue;
    unsigned score = mode ? 3 : 1;
    for (unsigned z = 0; z < 2; z++) {
      for (unsigned j = 0; j < 4; j++)score += (unsigned)abs(cc.dc[z][j]) * 2u;
      for (unsigned k = 0; k < 4; k++)for (unsigned j = 1; j < 16; j++)score += (unsigned)abs(cc.ac[z][k][j]) * 2u;
    }
    if (score < best) {
      best = score;
      choice = mode;
      *ch = cc;
    }
  }
  if (best == ~0u || !cats_h264__cpred1379(p, fw, fh, bx, by, choice) || cats_h264__add_chroma1377(p, fw, fh, bx, by, ch, qc))return 0;
  *cm = choice;
  return cats_h264__caberror1478(p, cur, w, h, bx, by) <= err;
}
static inline int cats_h264__cab_read_i41479(cats_h264__cab1478 *c, uint8_t *rec, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, unsigned qp, cats_h264__cabmb1478 *m, cats_h264__cabmb1478 a, cats_h264__cabmb1478 b)
{
  unsigned modes[16], stride = mw * 4, fw = mw * 16, fh = mh * 16;
  uint8_t *p = nz + (size_t)mw * mh * 24;
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 4 + cats_h264__dc_x1374(i), y = by * 4 + cats_h264__dc_y1374(i), mp = cats_h264__mpm1379(p, stride, x, y);
    modes[i] = cats_h264__cab_i4mode1479(c, mp, mp);
    p[(size_t)y * stride + x] = (uint8_t)modes[i];
  }
  m->cm = (uint8_t)cats_h264__cab_chromamode1479(c, a, b, 0);
  m->cbp = (uint8_t)cats_h264__cabcbp1478(c, bx ? a.cbp : 15, by ? b.cbp : 15, 0);
  int dc[16] = {0}, ac[256] = {0};
  cats_h264__chroma1376 ch;
  memset(&ch, 0, sizeof(ch));
  if (m->cbp) {
    if (cats_h264__cabbin1478(c, 60, 0))return -1;
    cats_h264__cabres1478(c, nz, mw, mh, bx, by, m, a, b, dc, ac, &ch);
  }
  if (c->r->bad)return -1;
  for (unsigned i = 0; i < 16; i++) {
    unsigned x = bx * 16 + 4 * cats_h264__dc_x1374(i), y = by * 16 + 4 * cats_h264__dc_y1374(i);
    int pred[16];
    if (!cats_h264__safe1377(ac + 16 * i, qp) || !cats_h264__i4pred1379(rec, fw, x, y, i, modes[i], pred))return -1;
    cats_h264__i4put1379(rec, fw, x, y, pred, ac + 16 * i, qp);
  }
  return !cats_h264__cpred1379(rec, fw, fh, bx, by, m->cm) || cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)) ? -1 : 0;
}
/* Native Intra_8x8 prediction: one raster-order progressive slice.
 * Extend unavailable top-right samples before filtering (8.3.2.2.1).
 * The 4x4 mode grid is shared with I4; each I8 mode occupies four cells. */
static inline int cats_h264__i8pred1500(const uint8_t *p, unsigned fw, unsigned x, unsigned y, unsigned b, unsigned mode, int v[64])
{
  if (mode > 8 || ((mode == 0 || mode == 3 || mode == 7) && !y) || ((mode == 1 || mode == 8) && !x) || ((mode == 4 || mode == 5 || mode == 6) && (!x || !y)))return 0;
  int top[16] = {0}, left[8] = {0}, t[16] = {0}, l[16] = {0}, r[17] = {0}, tl = 0, f = 0, dc = 128;
  if (x && y)tl = p[(size_t)(y - 1) * fw + x - 1];
  if (y) {
    for (unsigned k = 0; k < 8; k++)top[k] = p[(size_t)(y - 1) * fw + x + k];
    unsigned ar = x + 8 < fw && b != 3;
    for (unsigned k = 8; k < 16; k++)top[k] = ar ? p[(size_t)(y - 1) * fw + x + k] : top[7];
    t[0] = ((x ? tl : top[0]) + 2 * top[0] + top[1] + 2) / 4;
    for (unsigned k = 1; k < 15; k++)t[k] = (top[k - 1] + 2 * top[k] + top[k + 1] + 2) / 4;
    t[15] = (top[14] + 3 * top[15] + 2) / 4;
  }
  if (x) {
    for (unsigned k = 0; k < 8; k++)left[k] = p[(size_t)(y + k) * fw + x - 1];
    l[0] = ((y ? tl : left[0]) + 2 * left[0] + left[1] + 2) / 4;
    for (unsigned k = 1; k < 7; k++)l[k] = (left[k - 1] + 2 * left[k] + left[k + 1] + 2) / 4;
    l[7] = (left[6] + 3 * left[7] + 2) / 4;
    for (unsigned k = 8; k < 16; k++)l[k] = l[7];
  }
  if (x && y)f = (left[0] + 2 * tl + top[0] + 2) / 4;
  if (mode == 2 && (x || y)) {
    unsigned sum = 0, n = 0;
    for (unsigned k = 0; k < 8; k++) {
      if (x)sum += (unsigned)l[k];
      if (y)sum += (unsigned)t[k];
    }
    n = (x ? 8u : 0) + (y ? 8u : 0);
    dc = (int)((sum + n / 2) / n);
  }
  for (unsigned k = 0; k < 8; k++) {
    r[9 + k] = mode == 6 ? l[k] : t[k];
    r[7 - k] = mode == 6 ? t[k] : l[k];
  }
  r[8] = f;
  for (int j = 0; j < 8; j++)for (int i = 0; i < 8; i++) {
      int a = i, b1 = j, z, q;
      switch (mode) {
      case 0:
        q = t[i];
        break;
      case 1:
        q = l[j];
        break;
      case 2:
        q = dc;
        break;
      case 3:
        z = i + j;
        q = (t[z] + 2 * t[z + 1] + t[z + 2 < 16 ? z + 2 : 15] + 2) / 4;
        break;
      case 4:
        z = 8 + i - j;
        q = (r[z - 1] + 2 * r[z] + r[z + 1] + 2) / 4;
        break;
      case 6:
        a = j;
        b1 = i; /* fall through */
      case 5:
        z = 2 * a - b1;
        if (z >= 0 && !(z & 1)) {
          z = 8 + z / 2;
          q = (r[z] + r[z + 1] + 1) / 2;
        } else {
          z = z >= 0 ? 8 + (z + 1) / 2 : z == -1 ? 8 : 9 + z;
          q = (r[z - 1] + 2 * r[z] + r[z + 1] + 2) / 4;
        }
        break;
      case 7:
        z = 2 * i + j;
        q = z & 1 ? (t[z / 2] + 2 * t[z / 2 + 1] + t[z / 2 + 2] + 2) / 4 : (t[z / 2] + t[z / 2 + 1] + 1) / 2;
        break;
      default:
        z = 2 * j + i;
        q = z & 1 ? (l[z / 2] + 2 * l[z / 2 + 1] + l[z / 2 + 2] + 2) / 4 : (l[z / 2] + l[z / 2 + 1] + 1) / 2;
        break;
      }
      v[j * 8 + i] = q;
    }
  return 1;
}
static inline void cats_h264__i8mode_store1500(uint8_t *m, unsigned stride, unsigned x, unsigned y, unsigned mode)
{
  m[(size_t)y * stride + x] = m[(size_t)y * stride + x + 1] = m[(size_t)(y + 1) * stride + x] = m[(size_t)(y + 1) * stride + x + 1] = (uint8_t)mode;
}
static inline int cats_h264__i8put1500(uint8_t *p, unsigned fw, unsigned x, unsigned y, const int pred[64], const int a[64], unsigned qp)
{
  int r[64];
  if (cats_h264__tx8inverse1499(a, qp, r))return -1;
  for (unsigned k = 0; k < 64; k++)p[(size_t)(y + k / 8) * fw + x + k % 8] = (uint8_t)cats_h264__clip1374(pred[k] + r[k]);
  return 0;
}
static inline int cats_h264__cab_try_i81500(uint8_t *p, uint8_t *nz, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err, unsigned modes[16], unsigned mpms[16], unsigned *cm, int ac[256], cats_h264__chroma1376 *ch)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, mw = fw / 16, mh = fh / 16, stride = mw * 4;
  uint8_t *m = nz + (size_t)mw * mh * 24;
  for (unsigned b = 0; b < 4; b++) {
    unsigned x = bx * 16 + (b % 2) * 8, y = by * 16 + (b / 2) * 8, mp = cats_h264__mpm1379(m, stride, x / 4, y / 4), choice = 2;
    uint64_t best = UINT64_MAX;
    int src[64], bestpred[64];
    for (unsigned j = 0; j < 64; j++)src[j] = (int)cats_h264__sample(cur, w, w, h, x + j % 8, y + j / 8);
    for (unsigned mode = 0; mode < 9; mode++) {
      int pred[64], a[64] = {0}, r[64];
      if (!cats_h264__i8pred1500(p, fw, x, y, b, mode, pred))continue;
      unsigned peak = 0;
      for (unsigned j = 0; j < 64; j++) {
        unsigned e = (unsigned)abs(src[j] - pred[j]);
        if (e > peak)peak = e;
      }
      if (peak > err && !cats_h264__tx8quant1499(src, pred, qp, err, a))continue;
      if (cats_h264__tx8inverse1499(a, qp, r))continue;
      uint64_t score = (mode == mp ? 1u : 4u) * 256u;
      for (unsigned j = 0; j < 64; j++) {
        int e = src[j] - (int)cats_h264__clip1374(pred[j] + r[j]);
        score += (unsigned)(e * e);
        if (a[j])score += 256u * (4u+2u * (unsigned)abs(a[j]));
      }
      if (score < best) {
        best = score;
        choice = mode;
        memcpy(ac + 64 * b, a, sizeof(a));
        memcpy(bestpred, pred, sizeof(pred));
      }
    }
    if (best == UINT64_MAX)return 0;
    modes[b] = choice;
    mpms[b] = mp;
    cats_h264__i8mode_store1500(m, stride, x / 4, y / 4, choice);
    if (cats_h264__i8put1500(p, fw, x, y, bestpred, ac + 64 * b, qp))return 0;
  }
  unsigned best = ~0u, choice = 0, qc = cats_h264__qpc1377(qp);
  cats_h264__mv1373 zero = {0, 0, 0};
  for (unsigned mode = 0; mode < 4; mode++) {
    cats_h264__chroma1376 cc;
    if (!cats_h264__cpred1379(p, fw, fh, bx, by, mode) || !cats_h264__try_chroma1377(cur, p, w, h, bx, by, zero, err, &cc, qc))continue;
    unsigned score = mode ? 3 : 1;
    for (unsigned z = 0; z < 2; z++) {
      for (unsigned j = 0; j < 4; j++)score += (unsigned)abs(cc.dc[z][j]) * 2u;
      for (unsigned k = 0; k < 4; k++)for (unsigned j = 1; j < 16; j++)score += (unsigned)abs(cc.ac[z][k][j]) * 2u;
    }
    if (score < best) {
      best = score;
      choice = mode;
      *ch = cc;
    }
  }
  if (best == ~0u || !cats_h264__cpred1379(p, fw, fh, bx, by, choice) || cats_h264__add_chroma1377(p, fw, fh, bx, by, ch, qc))return 0;
  *cm = choice;
  return cats_h264__caberror1478(p, cur, w, h, bx, by) <= err;
}
static inline int cats_h264__cab_read_i81500(cats_h264__cab1478 *c, uint8_t *rec, uint8_t *nz, unsigned mw, unsigned mh, unsigned bx, unsigned by, unsigned qp, cats_h264__cabmb1478 *m, cats_h264__cabmb1478 a, cats_h264__cabmb1478 b)
{
  unsigned modes[4], stride = mw * 4, fw = mw * 16, fh = mh * 16;
  uint8_t *p = nz + (size_t)mw * mh * 24;
  m->dc = 8;
  for (unsigned i = 0; i < 4; i++) {
    unsigned x = bx * 4 + 2 * (i % 2), y = by * 4 + 2 * (i / 2), mp = cats_h264__mpm1379(p, stride, x, y);
    modes[i] = cats_h264__cab_i4mode1479(c, mp, mp);
    cats_h264__i8mode_store1500(p, stride, x, y, modes[i]);
  }
  m->cm = (uint8_t)cats_h264__cab_chromamode1479(c, a, b, 0);
  m->cbp = (uint8_t)cats_h264__cabcbp1478(c, bx ? a.cbp : 15, by ? b.cbp : 15, 0);
  int dc[16] = {0}, ac[256] = {0};
  cats_h264__chroma1376 ch;
  memset(&ch, 0, sizeof(ch));
  if (m->cbp) {
    if (cats_h264__cabbin1478(c, 60, 0))return -1;
    cats_h264__cabres1478(c, nz, mw, mh, bx, by, m, a, b, dc, ac, &ch);
  }
  if (c->r->bad)return -1;
  for (unsigned i = 0; i < 4; i++) {
    unsigned x = bx * 16 + 8 * (i % 2), y = by * 16 + 8 * (i / 2);
    int pred[64];
    if (!cats_h264__i8pred1500(rec, fw, x, y, i, modes[i], pred) || cats_h264__i8put1500(rec, fw, x, y, pred, ac + 64 * i, qp))return -1;
  }
  return !cats_h264__cpred1379(rec, fw, fh, bx, by, m->cm) || cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)) ? -1 : 0;
}
static inline int cats_h264__cab_param1499(unsigned w, unsigned h, uint8_t *out, size_t cap, size_t *used, unsigned main_b, unsigned weighted, unsigned refs, unsigned high)
{
  unsigned mw = (w + 15) / 16, mh = (h + 15) / 16, cx = (mw * 16 - w) / 2, cy = (mh * 16 - h) / 2;
  uint8_t hdr[64];
  cats_h264__bits b = {hdr, sizeof(hdr), 0, 0};
  cats_h264__put(&b, 8, high ? 100 : 77);
  cats_h264__put(&b, 8, high ? 0 : main_b ? 0 : 0x40);
  cats_h264__put(&b, 8, 52);
  cats_h264__ue(&b, 0);
  if (high) {
    cats_h264__ue(&b, 1);
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, 0);
    cats_h264__put(&b, 2, 0);
  }
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, main_b ? 0 : 2);
  if (main_b)cats_h264__ue(&b, 2);
  cats_h264__ue(&b, refs);
  cats_h264__put(&b, 1, 0);
  cats_h264__ue(&b, mw - 1);
  cats_h264__ue(&b, mh - 1);
  cats_h264__put(&b, 2, 3);
  cats_h264__put(&b, 1, cx || cy);
  if (cx || cy) {
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cx);
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cy);
  }
  cats_h264__put(&b, 1, 0);
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, used, 7, hdr, b.pos / 8))return -2;
  b.pos = 0;
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 2, 2);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 3, weighted == 1 ? 4 : weighted == 2 ? 1 : weighted == 3 ? 2 : weighted == 4 ? 5 : weighted == 5 ? 6 : 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 3, 4);
  if (high) {
    cats_h264__put(&b, 2, 2);
    cats_h264__ue(&b, 0);
  }
  cats_h264__end(&b);
  return b.bad ? -2 : cats_h264__nal(out, cap, used, 8, hdr, b.pos / 8);
}
static inline int cats_h264__cab_param1489(unsigned w, unsigned h, uint8_t *out, size_t cap, size_t *used, unsigned main_b, unsigned weighted, unsigned refs)
{
  return cats_h264__cab_param1499(w, h, out, cap, used, main_b, weighted, refs, 0);
}
static inline int cats_h264__cab_param1481_w1486(unsigned w, unsigned h, uint8_t *out, size_t cap, size_t *used, unsigned main_b, unsigned weighted)
{
  return cats_h264__cab_param1489(w, h, out, cap, used, main_b, weighted, main_b ? 2u : 1u);
}
static inline int cats_h264__cab_param1481(unsigned w, unsigned h, uint8_t *out, size_t cap, size_t *used, unsigned main_b)
{
  return cats_h264__cab_param1481_w1486(w, h, out, cap, used, main_b, 0);
}
static inline int cats_h264__cab_param1478(unsigned w, unsigned h, uint8_t *out, size_t cap, size_t *used)
{
  return cats_h264__cab_param1481(w, h, out, cap, used, 0);
}
/* Explicit weight table syntax, single reference in list 0. */
static inline unsigned cats_h264__weight_active1486(const cats_h264__weight1486 *wt, unsigned c)
{
  return wt->weight[c] != (1 << (wt->denom[c])) || wt->offset[c] != 0;
}
static inline void cats_h264__weight_list_write1487(cats_h264__bits *b, const cats_h264__weight1486 *wt)
{
  unsigned l = cats_h264__weight_active1486(wt, 0), ch = cats_h264__weight_active1486(wt, 1) || cats_h264__weight_active1486(wt, 2);
  cats_h264__put(b, 1, l);
  if (l) {
    cats_h264__se1373(b, wt->weight[0]);
    cats_h264__se1373(b, wt->offset[0]);
  }
  cats_h264__put(b, 1, ch);
  if (ch)for (unsigned c = 1; c < 3; c++) {
      cats_h264__se1373(b, wt->weight[c]);
      cats_h264__se1373(b, wt->offset[c]);
    }
}
static inline void cats_h264__weight_write1486(cats_h264__bits *b, const cats_h264__weight1486 *wt)
{
  cats_h264__ue(b, wt->denom[0]);
  cats_h264__ue(b, wt->denom[1]);
  cats_h264__weight_list_write1487(b, wt);
}
static inline int cats_h264__weight_list_read1487(cats_h264__reader *b, cats_h264__weight1486 *wt)
{
  if (b->bad || wt->denom[0] > 7 || wt->denom[1] > 7)return -1;
  for (unsigned c = 0; c < 3; c++) {
    wt->weight[c] = 1 << wt->denom[c];
    wt->offset[c] = 0;
  }
  for (unsigned p = 0; p < 2; p++) {
    if (cats_h264__get(b, 1))for (unsigned c = p; c < (p ? 3u : 1u); c++) {
        int w = cats_h264__read_se1374(b), o = cats_h264__read_se1374(b);
        if (b->bad || w < -128 || w > 127 || o < -128 || o > 127)return -1;
        wt->weight[c] = w;
        wt->offset[c] = o;
      }
  }
  return b->bad ? -1 : 0;
}
static inline int cats_h264__weight_read1486(cats_h264__reader *b, cats_h264__weight1486 *wt)
{
  wt->denom[0] = cats_h264__read_ue(b);
  wt->denom[1] = wt->denom[2] = cats_h264__read_ue(b);
  return cats_h264__weight_list_read1487(b, wt);
}
static inline int cats_h264__bweight_read1487(cats_h264__reader *b, cats_h264__bweight1487 *wt)
{
  if (cats_h264__weight_read1486(b, &wt->list[0]))return -1;
  for (unsigned c = 0; c < 3; c++)wt->list[1].denom[c] = wt->list[0].denom[c];
  return cats_h264__weight_list_read1487(b, &wt->list[1]);
}
static inline int cats_h264__weight_clip1486(int64_t x, int lo, int hi)
{
  return x < lo ? lo : x > hi ? hi : (int)x;
}
static inline int64_t cats_h264__round_ratio1486(int64_t a, int64_t b)
{
  return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b);
}
/* Fit co-located samples of the original current and reconstructed previous
 * picture. Estimate affine gain/offset and rank nearby quantized models by
 * clipped robust SAD. Fixed 1/32 gain grid, with a small syntax cost penalty.
 * Sampling is bounded for HD/UHD; motion search still uses all samples. */
static inline void cats_h264__weight_fit1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u;
  size_t fy = (size_t)fw * fh, vy = (size_t)w * h;
  for (unsigned c = 0; c < 3; c++) {
    unsigned cw = c ? w / 2 : w, ch = c ? h / 2 : h, rw = c ? fw / 2 : fw;
    const uint8_t *a = cur + (c ? vy + (c - 1) * vy / 4 : 0),*b = ref + (c ? fy + (c - 1) * fy / 4 : 0);
    unsigned step = (cw > 128 || ch > 128) ? 4 : 1;
    int64_t n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    uint64_t best = 0;
    wt->denom[c] = 5;
    wt->weight[c] = 32;
    wt->offset[c] = 0;
    for (unsigned y = 0; y < ch; y += step)for (unsigned x = 0; x < cw; x += step) {
        int u = b[(size_t)y * rw + x], v = a[(size_t)y * cw + x];
        n++;
        sx += u;
        sy += v;
        sxx += u * u;
        sxy += u * v;
        unsigned e = (unsigned)abs(u - v);
        best += e > 24 ? 24 : e;
      }
    int64_t var = n * sxx - sx * sx, cov = n * sxy - sx * sy;
    int g = var ? cats_h264__weight_clip1486(cats_h264__round_ratio1486(32 * cov, var), -128, 127) : 32;
    /* A median offset is resistant to moving objects and clipping; include
     * least-squares and unity gain candidates, plus nearby coarse gain values. */
    int gains[13] = {g - 2, g - 1, g, g + 1, g + 2, 32, 16, 24, 28, 36, 40, 48, -16};
    for (unsigned k = 0; k < 13; k++) {
      int gain = cats_h264__weight_clip1486(gains[k], -128, 127);
      unsigned duplicate = 0;
      for (unsigned j = 0; j < k; j++)duplicate |= gain == cats_h264__weight_clip1486(gains[j], -128, 127);
      if (duplicate)continue;
      unsigned hist[511] = {0};
      for (unsigned y = 0; y < ch; y += step)for (unsigned x = 0; x < cw; x += step) {
          int q = (int)b[(size_t)y * rw + x] * gain;
          int delta = (int)a[(size_t)y * cw + x] - cats_h264__floor_shift(q + 16, 5);
          delta = cats_h264__weight_clip1486(delta, -255, 255);
          hist[delta + 255]++;
        }
      int med = -255;
      int64_t count = 0;
      for (unsigned j = 0; j < 511; j++) {
        count += hist[j];
        if (count * 2 >= n) {
          med = (int)j - 255;
          break;
        }
      }
      int64_t diff = 32 * sy - gain * sx;
      int mean = cats_h264__weight_clip1486(cats_h264__round_ratio1486(diff, 32 * n), -128, 127);
      int offsets[6] = {med - 2, med - 1, med, med + 1, med + 2, mean};
      for (unsigned j = 0; j < 6; j++) {
        int o = cats_h264__weight_clip1486(offsets[j], -128, 127);
        uint64_t cost = 12u+(unsigned)abs(gain - 32) / 4u+(unsigned)abs(o) / 8u;
        for (unsigned y = 0; y < ch; y += step)for (unsigned x = 0; x < cw; x += step) {
            int q = (int)b[(size_t)y * rw + x] * gain;
            int v = (int)cats_h264__clip1374(cats_h264__floor_shift(q + 16, 5) + o);
            unsigned e = (unsigned)abs(v - a[(size_t)y * cw + x]);
            cost += e > 24 ? 24 : e;
          }
        if (cost < best) {
          best = cost;
          wt->weight[c] = gain;
          wt->offset[c] = o;
        }
      }
    }
  }
}
/* v1480: rank integer and quarter-sample residual motion candidates using
 * sampled luma SAD. Only a small shortlist reaches the exact three-plane
 * bounded-error transform. Legacy first-success search remains unchanged. */
static inline unsigned cats_h264__cab_sad1480_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, int dx, int dy, const cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15u) & ~15u, fh = (h + 15u) & ~15u, score = 0;
  for (unsigned y = 1; y < 16; y += 4)for (unsigned x = 1; x < 16; x += 4) {
      unsigned xx = bx * 16 + x, yy = by * 16 + y;
      int a = (int)cats_h264__sample(cur, w, w, h, xx, yy), b = (int)cats_h264__qpel1374_w1486(ref, fw, fh, 0, (int)xx * 4 + dx, (int)yy * 4 + dy, wt);
      score += (unsigned)abs(a - b);
    }
  return score;
}
static inline unsigned cats_h264__cab_sad1480(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, int dx, int dy)
{
  return cats_h264__cab_sad1480_w1486(cur, ref, w, h, bx, by, dx, dy, NULL);
}
static inline void cats_h264__cab_rank1480(cats_h264__mv1373 v, unsigned score, cats_h264__mv1373 list[4], unsigned scores[4])
{
  for (unsigned i = 0; i < 4; i++)if (list[i].ref == 0 && list[i].x == v.x && list[i].y == v.y)return;
  for (unsigned i = 0; i < 4; i++)if (score < scores[i]) {
      for (unsigned j = 3; j > i; j--) {
        scores[j] = scores[j - 1];
        list[j] = list[j - 1];
      }
      scores[i] = score;
      list[i] = v;
      return;
    }
}
static inline int cats_h264__cab_motion_res1480_w1486(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned error, unsigned qp, cats_h264__mv1373 pred, cats_h264__mv1373 *v, int ac[256], cats_h264__chroma1376 *ch, const cats_h264__weight1486 *wt)
{
  cats_h264__mv1373 seeds[4], list[4];
  unsigned ss[4], ls[4], best = ~0u;
  int lim = (int)radius * 4;
  for (unsigned k = 0; k < 4; k++) {
    seeds[k].x = seeds[k].y = list[k].x = list[k].y = 0;
    seeds[k].ref = list[k].ref = -1;
    ss[k] = ls[k] = ~0u;
  }
  for (int dy = -lim; dy <= lim; dy += 4)for (int dx = -lim; dx <= lim; dx += 4) {
      cats_h264__mv1373 z = {dx, dy, 0};
      unsigned sad = cats_h264__cab_sad1480_w1486(cur, ref, w, h, bx, by, dx, dy, wt);
      cats_h264__cab_rank1480(z, sad, seeds, ss);
    }
  for (unsigned k = 0; k < 4 && seeds[k].ref == 0; k++)for (int dy = -2; dy <= 2; dy++)for (int dx = -2; dx <= 2; dx++) {
        cats_h264__mv1373 z = {seeds[k].x + dx, seeds[k].y + dy, 0};
        if (abs(z.x) > lim || abs(z.y) > lim || (!z.x && !z.y) || (z.x == pred.x && z.y == pred.y))continue;
        unsigned sad = cats_h264__cab_sad1480_w1486(cur, ref, w, h, bx, by, z.x, z.y, wt);
        cats_h264__cab_rank1480(z, sad, list, ls);
      }
  for (unsigned k = 0; k < 4 && list[k].ref == 0; k++) {
    int tmp[256];
    cats_h264__chroma1376 tc;
    cats_h264__mv1373 z = list[k];
    if (!cats_h264__try_luma1377_w1486(cur, ref, w, h, bx, by, z, error, tmp, qp, wt) || !cats_h264__try_chroma1377_w1486(cur, ref, w, h, bx, by, z, error, &tc, cats_h264__qpc1377(qp), wt))continue;
    unsigned score = (unsigned)(abs(z.x - pred.x) + abs(z.y - pred.y));
    for (unsigned j = 0; j < 256; j++)if (tmp[j])score += 4u+2u * (unsigned)abs(tmp[j]);
    for (unsigned p = 0; p < 2; p++)for (unsigned i = 0; i < 4; i++) {
        if (tc.dc[p][i])score += 4u+2u * (unsigned)abs(tc.dc[p][i]);
        for (unsigned j = 1; j < 16; j++)if (tc.ac[p][i][j])score += 4u+2u * (unsigned)abs(tc.ac[p][i][j]);
      }
    if (score < best) {
      best = score;
      *v = z;
      memcpy(ac, tmp, sizeof(tmp));
      *ch = tc;
    }
  }
  return best != ~0u;
}
static inline int cats_h264__cab_motion_res1480(const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned error, unsigned qp, cats_h264__mv1373 pred, cats_h264__mv1373 *v, int ac[256], cats_h264__chroma1376 *ch)
{
  return cats_h264__cab_motion_res1480_w1486(cur, ref, w, h, bx, by, radius, error, qp, pred, v, ac, ch, NULL);
}
/* v1482: P partitions, standard CABAC macroblock/submacroblock trees.
 * Per-4x4 MVD context state is distinct from the predicted motion map.
 * Reuse the native quarter-pel search, prediction and residual fitting.
 */
static inline unsigned cats_h264__cab_ptype1482(cats_h264__cab1478 *c, unsigned type)
{
  if (cats_h264__cabbin1478(c, 15, type == 1 || type == 2))return 2 - cats_h264__cabbin1478(c, 17, type == 1);
  return 3 * cats_h264__cabbin1478(c, 16, type == 3);
}
static inline unsigned cats_h264__cab_psub1482(cats_h264__cab1478 *c, unsigned type)
{
  if (cats_h264__cabbin1478(c, 21, type == 0))return 0;
  if (!cats_h264__cabbin1478(c, 22, type != 1))return 1;
  return 3 - cats_h264__cabbin1478(c, 23, type == 2);
}
static inline unsigned cats_h264__cab_mvdneighbor1482(const uint16_t *m, const uint16_t *a, const uint16_t *b, unsigned x, unsigned y)
{
  return (x ? m[4 * y + x - 1] : a[4 * y + 3]) + (y ? m[4 * (y - 1) + x] : b[12 + x]);
}
static inline void cats_h264__cab_mvdstore1482(cats_h264__cabmb1478 *m, cats_h264__part1382 q, int dx, int dy)
{
  for (unsigned y = q.y; y < q.y + q.h; y++)for (unsigned x = q.x; x < q.x + q.w; x++) {
      m->mx[y * 4 + x] = (uint16_t)abs(dx);
      m->my[y * 4 + x] = (uint16_t)abs(dy);
    }
}
/* In encoder mode use the chosen vectors. In decoder mode derive them
 * from the same partition geometry and bounded decoded motion differences. */
static inline int cats_h264__cab_parts1482_w1486(cats_h264__cab1478 *c, cats_h264__cabmb1478 *m, const cats_h264__cabmb1478 *a, const cats_h264__cabmb1478 *b, cats_h264__mv1373 *mv, uint8_t *rec, const uint8_t *ref, unsigned fw, unsigned fh, unsigned bx, unsigned by, unsigned type, unsigned sub[4], const cats_h264__mv1373 vectors[16], const cats_h264__weight1486 *wt)
{
  unsigned stride = fw / 4;
  cats_h264__part1382 q[16];
  if (type == 3)for (unsigned k = 0; k < 4; k++)sub[k] = cats_h264__cab_psub1482(c, sub[k]);
  unsigned n = cats_h264__layout1382(type, sub, q);
  for (unsigned k = 0; k < n; k++) {
    unsigned x = bx * 4 + q[k].x, y = by * 4 + q[k].y;
    cats_h264__mv1373 p = cats_h264__mvp1382(mv, stride, x, y, q[k].w, q[k].h, 0), v = p;
    int dx = cats_h264__cabmvd1478(c, 40, cats_h264__cab_mvdneighbor1482(m->mx, a->mx, b->mx, q[k].x, q[k].y), c->r ? 0 : vectors[k].x - p.x);
    int dy = cats_h264__cabmvd1478(c, 47, cats_h264__cab_mvdneighbor1482(m->my, a->my, b->my, q[k].x, q[k].y), c->r ? 0 : vectors[k].y - p.y);
    if ((c->r && c->r->bad) || abs(dx) > 256 || abs(dy) > 256)return -1;
    v.x += dx;
    v.y += dy;
    if (abs(v.x) > 128 || abs(v.y) > 128)return -1;
    cats_h264__cab_mvdstore1482(m, q[k], dx, dy);
    cats_h264__mvfill1382(mv, stride, x, y, q[k].w, q[k].h, v);
    cats_h264__partpred1382_w1486(rec, ref, fw, fh, x, y, q[k].w, q[k].h, v, wt);
  }
  m->dx = m->mx[0];
  m->dy = m->my[0];
  return 0;
}
static inline int cats_h264__cab_parts1482(cats_h264__cab1478 *c, cats_h264__cabmb1478 *m, const cats_h264__cabmb1478 *a, const cats_h264__cabmb1478 *b, cats_h264__mv1373 *mv, uint8_t *rec, const uint8_t *ref, unsigned fw, unsigned fh, unsigned bx, unsigned by, unsigned type, unsigned sub[4], const cats_h264__mv1373 vectors[16])
{
  return cats_h264__cab_parts1482_w1486(c, m, a, b, mv, rec, ref, fw, fh, bx, by, type, sub, vectors, NULL);
}
static inline unsigned cats_h264__cab_levelscore1482(const int ac[256], const cats_h264__chroma1376 *ch)
{
  unsigned n = 0;
  for (unsigned i = 0; i < 256; i++)if (ac[i])n += 4 + 2 * (unsigned)abs(ac[i]);
  for (unsigned p = 0; p < 2; p++) {
    for (unsigned i = 0; i < 4; i++) {
      if (ch->dc[p][i])n += 4 + 2 * (unsigned)abs(ch->dc[p][i]);
      for (unsigned j = 1; j < 16; j++)if (ch->ac[p][i][j])n += 4 + 2 * (unsigned)abs(ch->ac[p][i][j]);
    }
  }
  return n;
}
typedef struct {
  unsigned type, sub[4], mask;
  cats_h264__mv1373 mv[16];
  int ac[256];
  cats_h264__chroma1376 ch;
} cats_h264__pcandidate1482;
/* Trial partitions use a bounded coefficient/MVD score, not a CABAC size
 * guarantee. Whole-stream selection below compares actual escaped sizes. */
static inline int cats_h264__cab_searchparts1482_w1486(cats_h264__pcandidate1482 *best, uint8_t *rec, cats_h264__mv1373 *mv, const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned err, unsigned qp, unsigned limit, const cats_h264__weight1486 *wt)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, stride = fw / 4;
  cats_h264__mv1373 unknown = {0, 0, -2}, zero = {0, 0, 0};
  unsigned found = 0;
  unsigned mixed[4] = {0, 0, 0, 0}, scores[4] = {~0u, ~0u, ~0u, ~0u};
  for (unsigned shape = 0; shape < 7; shape++) {
    cats_h264__pcandidate1482 t;
    memset(&t, 0, sizeof(t));
    t.type = shape < 2 ? shape + 1 : 3;
    if (shape == 6) {
      memcpy(t.sub, mixed, sizeof(mixed));
      if (t.sub[0] == t.sub[1] && t.sub[0] == t.sub[2] && t.sub[0] == t.sub[3])continue;
    } else if (shape >= 2)for (unsigned k = 0; k < 4; k++)t.sub[k] = shape - 2;
    cats_h264__mvfill1382(mv, stride, bx * 4, by * 4, 4, 4, unknown);
    cats_h264__part1382 q[16];
    unsigned n = cats_h264__layout1382(t.type, t.sub, q), cost = 3 + (t.type == 3 ? 4 : 0), local[4] = {0, 0, 0, 0};
    for (unsigned k = 0; k < n; k++) {
      unsigned x = bx * 4 + q[k].x, y = by * 4 + q[k].y;
      cats_h264__mv1373 p = cats_h264__mvp1382(mv, stride, x, y, q[k].w, q[k].h, 0), v = cats_h264__partsearch1382_w1486(cur, ref, w, h, x, y, q[k].w, q[k].h, radius, err, p, wt);
      t.mv[k] = v;
      unsigned mvd = 2 + (unsigned)(abs(v.x - p.x) + abs(v.y - p.y));
      cost += mvd;
      if (shape >= 2 && shape < 6) {
        unsigned peak = 0;
        local[2 * (q[k].y / 2) + q[k].x / 2] += 8 * cats_h264__partcost1382_w1486(cur, ref, w, h, x, y, q[k].w, q[k].h, v.x, v.y, &peak, wt) + mvd;
      }
      cats_h264__mvfill1382(mv, stride, x, y, q[k].w, q[k].h, v);
      cats_h264__partpred1382_w1486(rec, ref, fw, fh, x, y, q[k].w, q[k].h, v, wt);
    }
    if (shape >= 2 && shape < 6)for (unsigned k = 0; k < 4; k++)if (local[k] + t.sub[k] < scores[k]) {
          scores[k] = local[k] + t.sub[k];
          mixed[k] = t.sub[k];
        }
    if (cost >= limit)continue;
    if (!cats_h264__match1374(cur, rec, w, h, bx, by, 0, 0, err)) {
      if (!cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, t.ac, qp) || !cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &t.ch, cats_h264__qpc1377(qp)))continue;
      t.mask = cats_h264__mask1375(t.ac) | cats_h264__cmask1376(&t.ch);
      cost += cats_h264__cab_levelscore1482(t.ac, &t.ch);
    }
    if (cost < limit) {
      limit = cost;
      *best = t;
      found = 1;
    }
  }
  cats_h264__mvfill1382(mv, stride, bx * 4, by * 4, 4, 4, unknown);
  return (int)found;
}
static inline int cats_h264__cab_searchparts1482(cats_h264__pcandidate1482 *best, uint8_t *rec, cats_h264__mv1373 *mv, const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned err, unsigned qp, unsigned limit)
{
  return cats_h264__cab_searchparts1482_w1486(best, rec, mv, cur, ref, w, h, bx, by, radius, err, qp, limit, NULL);
}
/* v1490: multiple active L0 short-term references. Reference index bins
 * precede all MVDs; one reference per macroblock partition or 8x8 group.
 * The motion grid is reset between reference and MVD passes so unavailable
 * future subpartitions never become motion predictors. */
static inline cats_h264__mv1373 cats_h264__mvp_ref1490(const cats_h264__mv1373 *m, unsigned stride, unsigned x, unsigned y, unsigned w, unsigned h, int ref)
{
  cats_h264__mv1373 a = {0, 0, -2}, b = a, c = a, z = {0, 0, ref};
  if (x)a = m[(size_t)y * stride + x - 1];
  if (y)b = m[(size_t)(y - 1) * stride + x];
  if (y && x + w < stride)c = m[(size_t)(y - 1) * stride + x + w];
  if (c.ref == -2 && x && y)c = m[(size_t)(y - 1) * stride + x - 1];
  if (w == 4 && h == 2) {
    if (!(y & 3u) && b.ref == ref)return b;
    if ((y & 3u) == 2 && a.ref == ref)return a;
  }
  if (w == 2 && h == 4) {
    if (!(x & 3u) && a.ref == ref)return a;
    if ((x & 3u) == 2 && c.ref == ref)return c;
  }
  if (b.ref == -2 && c.ref == -2) {
    b = a;
    c = a;
  }
  if ((a.ref == ref) + (b.ref == ref) + (c.ref == ref) == 1)return a.ref == ref ? a : b.ref == ref ? b : c;
  z.x = cats_h264__median1373(a.x, b.x, c.x);
  z.y = cats_h264__median1373(a.y, b.y, c.y);
  return z;
}
static inline int cats_h264__cab_ref1490(cats_h264__cab1478 *c, const cats_h264__mv1373 *m, unsigned stride, unsigned x, unsigned y, unsigned active, unsigned value)
{
  if (active == 1)return 0;
  unsigned ctx = (x && m[(size_t)y * stride + x - 1].ref > 0) +2u * (y && m[(size_t)(y - 1) * stride + x].ref > 0), ref = 0;
  while (cats_h264__cabbin1478(c, 54 + ctx, ref < value)) {
    if (++ref >= active) {
      if (c->r)c->r->bad = 1;
      return -1;
    }
    ctx = ref == 1 ? 4 : 5;
  }
  return (int)ref;
}
static inline unsigned cats_h264__refgroup1490(unsigned type, cats_h264__part1382 p)
{
  return type == 0 ? 0 : type == 1 ? p.y / 2 : type == 2 ? p.x / 2 : 2 * (p.y / 2) + p.x / 2;
}
static inline int cats_h264__cab_parts1490(cats_h264__cab1478 *c, cats_h264__cabmb1478 *m, const cats_h264__cabmb1478 *a, const cats_h264__cabmb1478 *b, cats_h264__mv1373 *mv, uint8_t *rec, const uint8_t *const *refs, unsigned active, const cats_h264__weight1486 *weights, unsigned fw, unsigned fh, unsigned bx, unsigned by, unsigned type, unsigned sub[4], const cats_h264__mv1373 *vectors)
{
  unsigned stride = fw / 4, zero_sub[4] = {0, 0, 0, 0};
  cats_h264__part1382 q[16], groups[16];
  unsigned rid[4] = {0, 0, 0, 0};
  cats_h264__mv1373 unknown = {0, 0, -2};
  if (type == 3)for (unsigned k = 0; k < 4; k++)sub[k] = cats_h264__cab_psub1482(c, sub[k]);
  unsigned n = cats_h264__layout1382(type, sub, q), ng = cats_h264__layout1382(type, zero_sub, groups);
  for (unsigned g = 0, k = 0; g < ng; g++) {
    while (k < n && cats_h264__refgroup1490(type, q[k]) != g)k++;
    if (k == n)return -1;
    unsigned x = bx * 4 + groups[g].x, y = by * 4 + groups[g].y;
    int ref = cats_h264__cab_ref1490(c, mv, stride, x, y, active, c->r ? 0u : (unsigned)vectors[k].ref);
    if (ref < 0 || (unsigned)ref >= active)return -1;
    rid[g] = (unsigned)ref;
    cats_h264__mv1373 rv = {0, 0, ref};
    cats_h264__mvfill1382(mv, stride, x, y, groups[g].w, groups[g].h, rv);
  }
  cats_h264__mvfill1382(mv, stride, bx * 4, by * 4, 4, 4, unknown);
  for (unsigned k = 0; k < n; k++) {
    unsigned x = bx * 4 + q[k].x, y = by * 4 + q[k].y, ref = rid[cats_h264__refgroup1490(type, q[k])];
    cats_h264__mv1373 p = cats_h264__mvp_ref1490(mv, stride, x, y, q[k].w, q[k].h, (int)ref), v = p;
    int dx = cats_h264__cabmvd1478(c, 40, cats_h264__cab_mvdneighbor1482(m->mx, a->mx, b->mx, q[k].x, q[k].y), c->r ? 0 : vectors[k].x - p.x);
    int dy = cats_h264__cabmvd1478(c, 47, cats_h264__cab_mvdneighbor1482(m->my, a->my, b->my, q[k].x, q[k].y), c->r ? 0 : vectors[k].y - p.y);
    if ((c->r && c->r->bad) || abs(dx) > 256 || abs(dy) > 256)return -1;
    v.x += dx;
    v.y += dy;
    v.ref = (int)ref;
    if (abs(v.x) > 128 || abs(v.y) > 128)return -1;
    cats_h264__cab_mvdstore1482(m, q[k], dx, dy);
    cats_h264__mvfill1382(mv, stride, x, y, q[k].w, q[k].h, v);
    cats_h264__partpred1382_w1486(rec, refs[ref], fw, fh, x, y, q[k].w, q[k].h, v, weights ? weights + ref : NULL);
  }
  m->dx = m->mx[0];
  m->dy = m->my[0];
  return 0;
}
static inline int cats_h264__tx8predquant1499(const uint8_t *rec, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned error, int a[256])
{
  unsigned fw = (w + 15) & ~15u;
  for (unsigned b = 0; b < 4; b++) {
    int src[64], pred[64];
    unsigned x = bx * 16 + (b % 2) * 8, y = by * 16 + (b / 2) * 8;
    for (unsigned i = 0; i < 64; i++) {
      src[i] = (int)cats_h264__sample(cur, w, w, h, x + i % 8, y + i / 8);
      pred[i] = rec[(size_t)(y + i / 8) * fw + x + i % 8];
    }
    if (!cats_h264__tx8quant1499(src, pred, qp, error, a + b * 64))return 0;
  }
  return cats_h264__tx8mask1499(a) != 0;
}
/* Inter transform_size_8x8_flag is present only when all partitions
 * are at least 8x8. The four sub_mb_type values are zero for P_L0_8x8. */
static inline unsigned cats_h264__tx8allowed1499(unsigned type, const unsigned sub[4])
{
  return type != 3 || !(sub[0] | sub[1] | sub[2] | sub[3]);
}

/* For each shape, choose a reference per partition group by sample SAD and
 * motion syntax estimate; then evaluate the full MB residual/error bound.
 * Ref selection is heuristic, while public auto mode compares actual files. */
static inline int cats_h264__cab_searchrefs1500(cats_h264__pcandidate1482 *best, uint8_t *rec, cats_h264__mv1373 *mv, const uint8_t *cur, const uint8_t *const *refs, unsigned active, const cats_h264__weight1486 *weights, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned err, unsigned qp, size_t *trials, unsigned allow8, unsigned *best_tx, size_t *txtrials)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, stride = fw / 4, limit = ~0u, found = 0;
  cats_h264__mv1373 unknown = {0, 0, -2}, zero = {0, 0, 0};
  if (best_tx) * best_tx = 0;
  unsigned mixed[4] = {0, 0, 0, 0}, local_best[4] = {~0u, ~0u, ~0u, ~0u};
  for (unsigned shape = 0; shape < 8; shape++) {
    cats_h264__pcandidate1482 t;
    memset(&t, 0, sizeof(t));
    t.type = shape < 3 ? shape : 3;
    if (shape == 7) {
      memcpy(t.sub, mixed, sizeof(mixed));
      if (mixed[0] == mixed[1] && mixed[0] == mixed[2] && mixed[0] == mixed[3])continue;
    } else if (shape >= 3)for (unsigned k = 0; k < 4; k++)t.sub[k] = shape - 3;
    cats_h264__mvfill1382(mv, stride, bx * 4, by * 4, 4, 4, unknown);
    cats_h264__part1382 q[16], groups[16];
    unsigned zs[4] = {0, 0, 0, 0};
    unsigned n = cats_h264__layout1382(t.type, t.sub, q), ng = cats_h264__layout1382(t.type, zs, groups), cost = 3 + (t.type == 3 ? 4 : 0);
    for (unsigned g = 0, first = 0; g < ng; g++) {
      unsigned end = first;
      while (end < n && cats_h264__refgroup1490(t.type, q[end]) == g)end++;
      unsigned bestcost = ~0u, bestmotion = 0;
      cats_h264__mv1373 bv[16];
      for (unsigned ri = 0; ri < active; ri++) {
        cats_h264__mvfill1382(mv, stride, bx * 4 + groups[g].x, by * 4 + groups[g].y, groups[g].w, groups[g].h, unknown);
        cats_h264__mv1373 temp[16];
        unsigned sad = 0, mc = active > 1 ? 1 + ri : 0;
        for (unsigned k = first; k < end; k++) {
          unsigned x = bx * 4 + q[k].x, y = by * 4 + q[k].y, peak = 0;
          cats_h264__mv1373 p = cats_h264__mvp_ref1490(mv, stride, x, y, q[k].w, q[k].h, (int)ri);
          cats_h264__mv1373 v = cats_h264__partsearch1382_w1486(cur, refs[ri], w, h, x, y, q[k].w, q[k].h, radius, err, p, weights ? weights + ri : NULL);
          v.ref = (int)ri;
          temp[k] = v;
          mc += 2 + (unsigned)(abs(v.x - p.x) + abs(v.y - p.y));
          sad += cats_h264__partcost1382_w1486(cur, refs[ri], w, h, x, y, q[k].w, q[k].h, v.x, v.y, &peak, weights ? weights + ri : NULL);
          cats_h264__mvfill1382(mv, stride, x, y, q[k].w, q[k].h, v);
        }
        if (trials)++*trials;
        unsigned score = 8 * sad + mc;
        if (score < bestcost) {
          bestcost = score;
          bestmotion = mc;
          for (unsigned k = first; k < end; k++)bv[k] = temp[k];
        }
      }
      for (unsigned k = first; k < end; k++) {
        unsigned x = bx * 4 + q[k].x, y = by * 4 + q[k].y;
        cats_h264__mv1373 v = bv[k];
        t.mv[k] = v;
        cats_h264__mvfill1382(mv, stride, x, y, q[k].w, q[k].h, v);
        cats_h264__partpred1382_w1486(rec, refs[v.ref], fw, fh, x, y, q[k].w, q[k].h, v, weights ? weights + v.ref : NULL);
      }
      if (shape >= 3 && shape < 7 && bestcost + t.sub[g] < local_best[g]) {
        local_best[g] = bestcost + t.sub[g];
        mixed[g] = t.sub[g];
      }
      cost += bestmotion;
      first = end;
    }
    if (cost >= limit)continue;
    unsigned use8 = 0;
    if (!cats_h264__match1374(cur, rec, w, h, bx, by, 0, 0, err)) {
      if (!allow8) {
        if (!cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, t.ac, qp) || !cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &t.ch, cats_h264__qpc1377(qp)))continue;
        t.mask = cats_h264__mask1375(t.ac) | cats_h264__cmask1376(&t.ch);
        cost += cats_h264__cab_levelscore1482(t.ac, &t.ch);
      } else {
        if (!cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &t.ch, cats_h264__qpc1377(qp)))continue;
        unsigned valid = cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, t.ac, qp), score = valid ? cats_h264__cab_levelscore1482(t.ac, &t.ch) : ~0u;
        if (valid)t.mask = cats_h264__mask1375(t.ac) | cats_h264__cmask1376(&t.ch);
        if (cats_h264__tx8allowed1499(t.type, t.sub)) {
          int ta[256];
          if (txtrials)++*txtrials;
          if (cats_h264__tx8predquant1499(rec, cur, w, h, bx, by, qp, err, ta)) {
            unsigned score8 = cats_h264__cab_levelscore1482(ta, &t.ch);
            if (score8 < score) {
              score = score8;
              use8 = 1;
              memcpy(t.ac, ta, sizeof(ta));
              t.mask = cats_h264__tx8mask1499(ta) | cats_h264__cmask1376(&t.ch);
            }
          }
        }
        if (!valid && !use8)continue;
        cost += score;
      }
    }
    if (cost < limit) {
      limit = cost;
      *best = t;
      found = 1;
      if (best_tx) * best_tx = use8;
    }
    if (!shape && found && !t.mask && limit <= 8)break;
  }
  cats_h264__mvfill1382(mv, stride, bx * 4, by * 4, 4, 4, unknown);
  return (int)found;
}
static inline int cats_h264__cab_searchrefs1490(cats_h264__pcandidate1482 *best, uint8_t *rec, cats_h264__mv1373 *mv, const uint8_t *cur, const uint8_t *const *refs, unsigned active, const cats_h264__weight1486 *weights, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned err, unsigned qp, size_t *trials)
{
  return cats_h264__cab_searchrefs1500(best, rec, mv, cur, refs, active, weights, w, h, bx, by, radius, err, qp, trials, 0, NULL, NULL);
}
/* Native CABAC I/P encoder. 8-bit YUV420, one short-term reference, bounded
 * error, one slice per picture. Legacy paths disable deblocking; v1485
 * adds opt-in closed-loop filtering and post-filter error checks. */
typedef struct {
  size_t idr_frames, p_frames, skip_blocks, motion_blocks, intra_blocks, pcm_blocks, residual_blocks, cabac_bins, intra_residual_blocks;
  unsigned max_sample_error;
  size_t i4_blocks, i4_residual_blocks, i4_p_blocks;
  unsigned i4_mode_mask;
  size_t p_partition_blocks[3], p_subpartition_blocks[4], p_partition_residual_blocks, p_mixed_subpartition_blocks;
} cats_h264_cabac_stats;
/* v1481: non-reference CABAC B pictures, one short-term reference per list.
 * Uses the existing arithmetic, transform, interpolation and direct engines.
 * v1483 adds explicit B partitions; v1484 adds mixed B_Direct_8x8. */
typedef struct {
  cats_h264_cabac_stats anchors;
  size_t b_frames, skip, direct, l0, l1, bi, pcm, residual, bins, nonzero_mv, i16, i4, intra_residual, temporal_slices, temporal_blocks, spatial_nonzero;
  unsigned max_sample_error;
  size_t b_partition_blocks[3], b_subpartition_types[13], b_partition_residual_blocks, b_partition_directions[3], b_mixed_directions;
} cats_h264_cabac_b_stats_v1481;
typedef struct {
  cats_h264__cabmb1478 m;
  uint16_t dx1, dy1, mx1[16], my1[16];
  uint8_t direct8;
} cats_h264__cab_bmb1481;
static inline unsigned cats_h264__cab_btype1481(cats_h264__cab1478 *c, unsigned ctx, unsigned type)
{
  /* 0=direct, 1=L0, 2=L1, 3=Bi, 4..22=partitions, 23=I4, 24=I16, 48=PCM. */
  if (!cats_h264__cabbin1478(c, 27 + ctx, type != 0))return 0;
  if (!cats_h264__cabbin1478(c, 30, type >= 3))return 1 + cats_h264__cabbin1478(c, 32, type == 2);
  unsigned v = type >= 23 ? 13 : type == 22 ? 15 : type == 11 ? 14 : type >= 12 ? (type + 4) / 2 : type >= 3 ? type - 3 : 0;
  unsigned bits = cats_h264__cabbin1478(c, 31, v >> 3) * 8;
  for (unsigned i = 3; i; i--)bits |= cats_h264__cabbin1478(c, 32, (v >> (i - 1)) & 1) << (i - 1);
  if (bits < 8)return bits + 3;
  if (bits == 14)return 11;
  if (bits == 15)return 22;
  if (bits == 13) {
    if (!cats_h264__cabbin1478(c, 32, type != 23))return 23;
    return cats_h264__cabterm1478(c, type == 48) ? 48 : 24;
  }
  return 2 * bits + cats_h264__cabbin1478(c, 32, type & 1) -4;
}

/* v1483: explicit B macroblock partitions and 12 non-direct subtypes.
 * Directions are bit masks L0=1, L1=2, Bi=3. 4x4 maps track motion and
 * MVD independently for each list. v1484: direction 0 denotes direct. */
static inline unsigned cats_h264__cab_bsub1483(cats_h264__cab1478 *c, unsigned type)
{
  if (!cats_h264__cabbin1478(c, 36, type != 0))return 0;
  if (!cats_h264__cabbin1478(c, 37, type >= 3))return 1 + cats_h264__cabbin1478(c, 39, type == 2);
  if (cats_h264__cabbin1478(c, 38, type >= 7)) {
    if (cats_h264__cabbin1478(c, 39, type >= 11))return 11 + cats_h264__cabbin1478(c, 39, type == 12);
    unsigned hi = cats_h264__cabbin1478(c, 39, ((type - 7) >> 1) & 1);
    return 7 + 2 * hi + cats_h264__cabbin1478(c, 39, (type - 7) & 1);
  }
  /* Do not put multiple CABAC calls in an expression: C evaluation order. */
  unsigned hi = cats_h264__cabbin1478(c, 39, ((type - 3) >> 1) & 1);
  return 3 + 2 * hi + cats_h264__cabbin1478(c, 39, (type - 3) & 1);
}
static const uint8_t cats_h264__b_dirs1483[9][2] = {{1, 1}, {2, 2}, {1, 2}, {2, 1}, {1, 3}, {2, 3}, {3, 1}, {3, 2}, {3, 3}};
static const uint8_t cats_h264__b_submode1483[4][3] = {{1, 2, 3}, {4, 6, 8}, {5, 7, 9}, {10, 11, 12}};
static inline unsigned cats_h264__b_type1483(unsigned shape, unsigned a, unsigned b)
{
  if (shape >= 3)return 22;
  for (unsigned k = 0; k < 9; k++)if (cats_h264__b_dirs1483[k][0] == a && cats_h264__b_dirs1483[k][1] == b)return 4 + 2 * k + (shape == 2);
  return 99;
}
/* Expand explicit partitions in normative sub-MB raster order. */
static inline unsigned cats_h264__b_layout1483(unsigned type, const unsigned sub[4], cats_h264__part1382 q[16], unsigned dirs[16])
{
  unsigned geom[4] = {0, 0, 0, 0}, mode[4] = {0, 0, 0, 0}, shape = type == 22 ? 3 : 1 + (type & 1);
  if (type < 4 || type > 22)return 0;
  if (type == 22) {
    for (unsigned k = 0; k < 4; k++) {
      for (unsigned g = 0; g < 4; g++)for (unsigned d = 0; d < 3; d++)if (sub[k] == cats_h264__b_submode1483[g][d]) {
            geom[k] = g;
            mode[k] = d + 1;
          }
      if (!mode[k] && sub[k] != 0)return 0;
    }
  } else {
    mode[0] = cats_h264__b_dirs1483[(type - 4) / 2][0];
    mode[1] = cats_h264__b_dirs1483[(type - 4) / 2][1];
  }
  unsigned n = cats_h264__layout1382(shape, geom, q);
  for (unsigned k = 0; k < n; k++)dirs[k] = mode[shape == 3 ? 2 * (q[k].y / 2) + q[k].x / 2 : k];
  return n;
}
static inline unsigned cats_h264__b_partpred1483(uint8_t *dst, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, unsigned w, unsigned h, unsigned x, unsigned y, unsigned pw, unsigned ph, unsigned mode, cats_h264__mv1373 a, cats_h264__mv1373 b, unsigned *peak, const cats_h264__bweight1487 *wt)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u, sad = 0;
  size_t fy = (size_t)fw * fh, vy = (size_t)w * h;
  *peak = 0;
  for (unsigned c = 0; c < 3; c++) {
    unsigned unit = c ? 2 : 4, scale = c ? 8 : 4, cw = c ? w / 2 : w, ch = c ? h / 2 : h, sw = c ? fw / 2 : fw;
    size_t so = c ? vy + (c - 1) * vy / 4 : 0, dd = c ? fy + (c - 1) * fy / 4 : 0;
    for (unsigned j = y * unit; j < (y + ph) * unit; j++)for (unsigned i = x * unit; i < (x + pw) * unit; i++) {
        unsigned u = 0, v = 0;
        if (mode & 1)u = cats_h264__qpel1374(r0, fw, fh, c, (int)(i * scale) + a.x, (int)(j * scale) + a.y);
        if (mode & 2)v = cats_h264__qpel1374(r1, fw, fh, c, (int)(i * scale) + b.x, (int)(j * scale) + b.y);
        unsigned z = cats_h264__bweight_sample1487(u, v, c, mode, wt);
        if (dst)dst[dd + (size_t)j * sw + i] = (uint8_t)z;
        if (cur) {
          unsigned e = (unsigned)abs((int)cats_h264__sample(cur + so, cw, cw, ch, i, j) - (int)z);
          sad += e;
          if (e > *peak) * peak = e;
        }
      }
  }
  return sad;
}
typedef struct {
  unsigned type, sub[4], mask;
  cats_h264__mv1373 v[2][16];
  int ac[256];
  cats_h264__chroma1376 ch;
} cats_h264__bcandidate1483;
/* Standard syntax sends subtypes first, then all list-0 MVDs, then list-1.
 * Unused partitions have no MVD and use the unavailable-reference marker. */
static inline int cats_h264__cab_bparts1483(cats_h264__cab1478 *c, cats_h264__cab_bmb1481 *m, const cats_h264__cab_bmb1481 *a, const cats_h264__cab_bmb1481 *b, cats_h264__mv1373 *m0, cats_h264__mv1373 *m1, uint8_t *rec, const uint8_t *r0, const uint8_t *r1, unsigned fw, unsigned fh, unsigned bx, unsigned by, unsigned type, cats_h264__bcandidate1483 *bc, const cats_h264__mv1373 dv[8], unsigned dm, cats_h264_cabac_b_stats_v1481 *st, const cats_h264__bweight1487 *wt)
{
  unsigned stride = fw / 4, dirs[16];
  cats_h264__part1382 q[16];
  cats_h264__mv1373 *maps[2] = {m0, m1}, unused = {0, 0, -1};
  if (type == 22)for (unsigned k = 0; k < 4; k++)bc->sub[k] = cats_h264__cab_bsub1483(c, bc->sub[k]);
  unsigned n = cats_h264__b_layout1483(type, bc->sub, q, dirs);
  if (!n)return -1;
  for (unsigned l = 0; l < 2; l++)for (unsigned k = 0; k < n; k++) {
      cats_h264__part1382 t = q[k];
      unsigned x = bx * 4 + t.x, y = by * 4 + t.y;
      cats_h264__mv1373 v = unused;
      if (!dirs[k]) {
        if (!dm)return -1;
        v = dv[2 * (2 * (t.y / 2) + t.x / 2) + l];
      } else if (dirs[k] & (1u << l)) {
        uint16_t *mx = l ? m->mx1 : m->m.mx,*my = l ? m->my1 : m->m.my;
        const uint16_t *ax = l ? a->mx1 : a->m.mx,*ay = l ? a->my1 : a->m.my,*bxv = l ? b->mx1 : b->m.mx,*byv = l ? b->my1 : b->m.my;
        v = cats_h264__mvp1382(maps[l], stride, x, y, t.w, t.h, 0);
        int dx = cats_h264__cabmvd1478(c, 40, cats_h264__cab_mvdneighbor1482(mx, ax, bxv, t.x, t.y), c->r ? 0 : bc->v[l][k].x - v.x), dy = cats_h264__cabmvd1478(c, 47, cats_h264__cab_mvdneighbor1482(my, ay, byv, t.x, t.y), c->r ? 0 : bc->v[l][k].y - v.y);
        if ((c->r && c->r->bad) || abs(dx) > 256 || abs(dy) > 256)return -1;
        v.x += dx;
        v.y += dy;
        if (abs(v.x) > 128 || abs(v.y) > 128)return -1;
        for (unsigned j = t.y; j < t.y + t.h; j++)for (unsigned i = t.x; i < t.x + t.w; i++) {
            mx[j * 4 + i] = (uint16_t)abs(dx);
            my[j * 4 + i] = (uint16_t)abs(dy);
          }
      }
      bc->v[l][k] = v;
      cats_h264__mvfill1382(maps[l], stride, x, y, t.w, t.h, v);
    }
  for (unsigned k = 0; k < n; k++) {
    unsigned peak;
    cats_h264__b_partpred1483(rec, NULL, r0, r1, fw, fh, bx * 4 + q[k].x, by * 4 + q[k].y, q[k].w, q[k].h, dirs[k] ? dirs[k] : dm, bc->v[0][k], bc->v[1][k], &peak, wt);
    if (st && dirs[k])st->b_partition_directions[dirs[k] - 1]++;
  }
  if (st) {
    st->b_partition_blocks[type == 22 ? 2 : type & 1]++;
    if (type == 22)for (unsigned k = 0; k < 4; k++)st->b_subpartition_types[bc->sub[k]]++;
    for (unsigned k = 1; k < n; k++)if (dirs[k] != dirs[0]) {
        st->b_mixed_directions++;
        break;
      }
  }
  return 0;
}
/* Each group chooses a common reference direction, while its subpartitions
 * keep independent quarter-pel vectors. Local heuristic + actual residual
 * reconstruction under the caller's sample-error bound. */
static inline int cats_h264__cab_bsearch1483(cats_h264__bcandidate1483 *best, uint8_t *rec, cats_h264__mv1373 *m0, cats_h264__mv1373 *m1, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned err, unsigned qp, unsigned limit, const cats_h264__mv1373 dv[8], unsigned dm, const cats_h264__bweight1487 *wt)
{
  unsigned fw = (w + 15) & ~15u, stride = fw / 4, found = 0, mixed[4] = {0, 0, 0, 0}, localbest[4] = {~0u, ~0u, ~0u, ~0u};
  cats_h264__mv1373 *maps[2] = {m0, m1}, unknown = {0, 0, -2}, unused = {0, 0, -1}, zero = {0, 0, 0};
  const uint8_t *refs[2] = {r0, r1};
  for (unsigned sh = 0; sh < 7; sh++) {
    cats_h264__bcandidate1483 t;
    memset(&t, 0, sizeof(t));
    unsigned geom[4] = {0, 0, 0, 0}, mode[4] = {0, 0, 0, 0}, shape = sh < 2 ? sh + 1 : 3, groups = sh < 2 ? 2 : 4, cost = 8;
    if (sh == 6) {
      memcpy(geom, mixed, sizeof(geom));
      if (geom[0] == geom[1] && geom[0] == geom[2] && geom[0] == geom[3])continue;
    } else if (sh >= 2)for (unsigned g = 0; g < 4; g++)geom[g] = sh - 2;
    cats_h264__part1382 q[16];
    unsigned n = cats_h264__layout1382(shape, geom, q), k = 0;
    for (unsigned l = 0; l < 2; l++)cats_h264__mvfill1382(maps[l], stride, bx * 4, by * 4, 4, 4, unknown);
    for (unsigned g = 0; g < groups; g++) {
      unsigned count = shape == 3 ? (geom[g] == 3 ? 4 : geom[g] ? 2 : 1) : 1, winning = ~0u, wincost = 0;
      cats_h264__mv1373 win[2][4];
      for (unsigned dir = 1; dir <= 3; dir++) {
        unsigned score = 0, rate = 2;
        cats_h264__mv1373 trial[2][4];
        memset(trial, 0, sizeof(trial));
        for (unsigned l = 0; l < 2; l++)for (unsigned j = 0; j < count; j++) {
            cats_h264__part1382 z = q[k + j];
            cats_h264__mvfill1382(maps[l], stride, bx * 4 + z.x, by * 4 + z.y, z.w, z.h, unknown);
          }
        for (unsigned j = 0; j < count; j++) {
          cats_h264__part1382 z = q[k + j];
          unsigned x = bx * 4 + z.x, y = by * 4 + z.y;
          cats_h264__mv1373 p[2], s[2], cand[2][4];
          for (unsigned l = 0; l < 2; l++) {
            p[l] = cats_h264__mvp1382(maps[l], stride, x, y, z.w, z.h, 0);
            s[l] = cats_h264__partsearch1382_w1486(cur, refs[l], w, h, x, y, z.w, z.h, radius, err, p[l], wt && wt->mode == 1 ? &wt->list[l] : NULL);
          }
          for (unsigned l = 0; l < 2; l++) {
            cand[l][0] = p[l];
            cand[l][1] = zero;
            cand[l][2] = s[l];
            cats_h264__mv1373 neg = {-s[1 - l].x, -s[1 - l].y, 0};
            cand[l][3] = neg;
          }
          unsigned bestscore = ~0u, bestmvd = 0;
          cats_h264__mv1373 pick[2] = {unused, unused};
          for (unsigned i = 0; i < (dir & 1 ? 4u : 1u); i++)for (unsigned j1 = 0; j1 < (dir & 2 ? 4u : 1u); j1++) {
              cats_h264__mv1373 a = cand[0][i], b = cand[1][j1];
              unsigned pk = 0, sad = cats_h264__b_partpred1483(NULL, cur, r0, r1, w, h, x, y, z.w, z.h, dir, a, b, &pk, wt), mvd = 0;
              if (dir & 1)mvd += 2 + (unsigned)(abs(a.x - p[0].x) + abs(a.y - p[0].y));
              if (dir & 2)mvd += 2 + (unsigned)(abs(b.x - p[1].x) + abs(b.y - p[1].y));
              unsigned v = 8 * sad + mvd + (pk > err ? 100000u : 0u);
              if (v < bestscore) {
                bestscore = v;
                bestmvd = mvd;
                pick[0] = dir & 1 ? a : unused;
                pick[1] = dir & 2 ? b : unused;
              }
            }
          score += bestscore;
          rate += bestmvd;
          for (unsigned l = 0; l < 2; l++) {
            trial[l][j] = pick[l];
            cats_h264__mvfill1382(maps[l], stride, x, y, z.w, z.h, pick[l]);
          }
        }
        if (score + rate < winning) {
          winning = score + rate;
          wincost = rate;
          mode[g] = dir;
          memcpy(win, trial, sizeof(win));
        }
      }
      /* Direct inference is derived from the macroblock's external neighbours,
       * before any explicit subpartition MVD. Direct has no transmitted MVD. */
      if (dm && shape == 3 && !geom[g]) {
        unsigned pk = 0, sad = cats_h264__b_partpred1483(NULL, cur, r0, r1, w, h, bx * 4 + q[k].x, by * 4 + q[k].y, 2, 2, dm, dv[2 * g], dv[2 * g + 1], &pk, wt);
        unsigned score = 8 * sad + (pk > err ? 100000u : 0u) +1;
        if (score < winning) {
          winning = score;
          wincost = 1;
          mode[g] = 0;
          win[0][0] = dv[2 * g];
          win[1][0] = dv[2 * g + 1];
        }
      }
      if (sh >= 2 && sh < 6 && winning + geom[g] < localbest[g]) {
        localbest[g] = winning + geom[g];
        mixed[g] = geom[g];
      }
      cost += wincost;
      for (unsigned j = 0; j < count; j++) {
        cats_h264__part1382 z = q[k + j];
        unsigned x = bx * 4 + z.x, y = by * 4 + z.y, peak;
        for (unsigned l = 0; l < 2; l++) {
          t.v[l][k + j] = win[l][j];
          cats_h264__mvfill1382(maps[l], stride, x, y, z.w, z.h, win[l][j]);
        }
        cats_h264__b_partpred1483(rec, NULL, r0, r1, w, h, x, y, z.w, z.h, mode[g] ? mode[g] : dm, win[0][j], win[1][j], &peak, wt);
      }
      k += count;
    }
    if (k != n || cost >= limit)continue;
    t.type = cats_h264__b_type1483(shape, mode[0], mode[1]);
    if (shape == 3)for (unsigned g = 0; g < 4; g++)t.sub[g] = mode[g] ? cats_h264__b_submode1483[geom[g]][mode[g] - 1] : 0;
    if (!cats_h264__match1374(cur, rec, w, h, bx, by, 0, 0, err)) {
      if (!cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, t.ac, qp) || !cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &t.ch, cats_h264__qpc1377(qp)))continue;
      t.mask = cats_h264__mask1375(t.ac) | cats_h264__cmask1376(&t.ch);
      cost += cats_h264__cab_levelscore1482(t.ac, &t.ch);
    }
    if (cost < limit) {
      limit = cost;
      *best = t;
      found = 1;
    }
  }
  for (unsigned l = 0; l < 2; l++)cats_h264__mvfill1382(maps[l], stride, bx * 4, by * 4, 4, 4, unknown);
  return (int)found;
}

/* v1494: spatial direct with multiple short-term L0 references. The
 * minimum available neighboring reference is used, not necessarily zero.
 * Ref-index CABAC contexts exclude neighboring direct and skip blocks. */
static inline unsigned cats_h264__direct_spatial1497(const cats_h264__mv1373 *m0, const cats_h264__mv1373 *m1, const cats_h264__mv1373 *col, unsigned stride, unsigned x, unsigned y, unsigned active, unsigned active1, cats_h264__mv1373 v[8])
{
  const cats_h264__mv1373 *maps[2] = {m0, m1};
  cats_h264__mv1373 base[2] = {{0, 0, -1}, {0, 0, -1}};
  unsigned mode = 0;
  if (!col)return 0;
  for (unsigned l = 0; l < 2; l++) {
    const cats_h264__mv1373 *m = maps[l];
    cats_h264__mv1373 a = {0, 0, -2}, b = a, c = a;
    if (x)a = m[(size_t)y * stride + x - 1];
    if (y)b = m[(size_t)(y - 1) * stride + x];
    if (y && x + 4 < stride)c = m[(size_t)(y - 1) * stride + x + 4];
    if (c.ref == -2 && x && y)c = m[(size_t)(y - 1) * stride + x - 1];
    int ri = -1;
    int ar[3] = {a.ref, b.ref, c.ref};
    for (unsigned i = 0; i < 3; i++)if (ar[i] >= 0 && (ri < 0 || ar[i] < ri))ri = ar[i];
    if (ri >= 0) {
      if ((unsigned)ri >= (l ? active1 : active))return 0;
      mode |= 1u << l;
      base[l] = cats_h264__mvp_ref1490(m, stride, x, y, 4, 4, ri);
    }
  }
  if (!mode) {
    mode = 3;
    base[0].ref = base[1].ref = 0;
  }
  for (unsigned q = 0; q < 4; q++) {
    cats_h264__mv1373 cv = col[(size_t)(y + 3u * (q / 2u)) * stride + x + 3u * (q & 1u)];
    if (cv.ref < -1 || cv.ref > 3 || abs(cv.x) > 128 || abs(cv.y) > 128)return 0;
    for (unsigned l = 0; l < 2; l++) {
      v[2 * q + l] = base[l];
      if (base[l].ref == 0 && cv.ref == 0 && abs(cv.x) <= 1 && abs(cv.y) <= 1)v[2 * q + l].x = v[2 * q + l].y = 0;
    }
  }
  return mode;
}
static inline unsigned cats_h264__direct1494(const cats_h264__mv1373 *m0, const cats_h264__mv1373 *m1, const cats_h264__mv1373 *col, unsigned stride, unsigned x, unsigned y, unsigned active, cats_h264__mv1373 v[8])
{
  return cats_h264__direct_spatial1497(m0, m1, col, stride, x, y, active, 1, v);
}
/* v1496: progressive short-term temporal direct with default P and B
 * reference lists. The future P list and the earlier part of B L0 are in
 * identical descending POC order. Each 8x8 group maps its own colocated
 * reference. Reject candidates whose referenced picture is no longer active. */
static inline unsigned cats_h264__direct1496(const cats_h264__mv1373 *col, unsigned stride, unsigned x, unsigned y, unsigned active, unsigned poc, unsigned future, const unsigned *past_pocs, cats_h264__mv1373 v[8])
{
  if (!col || !past_pocs || !active || active > 3 || poc >= future)return 0;
  for (unsigned q = 0; q < 4; q++) {
    cats_h264__mv1373 cv = col[(size_t)(y + 3u * (q / 2u)) * stride + x + 3u * (q & 1u)];
    if (cv.ref < -1 || cv.ref >= (int)active || cv.x < -128||cv.x>128 || cv.y < -128 || cv.y > 128)return 0;
    if (cv.ref < 0) {
      cv.ref = 0;
      cv.x = cv.y = 0;
    }
    unsigned pp = past_pocs[cv.ref];
    if (pp >= poc)return 0;
    int td = cats_h264__clip3i1383(-128, 127, (int)future - (int)pp), tb = cats_h264__clip3i1383(-128, 127, (int)poc - (int)pp);
    if (!td)return 0;
    int tx = (16384 + abs(td / 2)) / td, ds = cats_h264__clip3i1383(-1024, 1023, cats_h264__floor_shift(tb * tx + 32, 6));
    cats_h264__mv1373 a = {cats_h264__floor_shift(ds * cv.x + 128, 8), cats_h264__floor_shift(ds * cv.y + 128, 8), cv.ref}, b = {a.x - cv.x, a.y - cv.y, 0};
    if (a.x < -128 || a.x > 128 || a.y < -128||a.y>128||b.x < -128 || b.x > 128 || b.y < -128 || b.y > 128)return 0;
    v[2 * q] = a;
    v[2 * q + 1] = b;
  }
  return 3;
}
/* Unlike the old spatial-only whole-MB predictor, each group may use a
 * different L0 image and its corresponding explicit/implicit weights. */
static inline unsigned cats_h264__direct_pred1496(uint8_t *dst, const uint8_t *cur, const uint8_t *const *refs, const uint8_t *r1, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned mode, const cats_h264__mv1373 v[8], unsigned *peak, const cats_h264__bweight1487 *weights)
{
  unsigned sad = 0;
  *peak = 0;
  for (unsigned q = 0; q < 4; q++) {
    unsigned ri = (mode & 1) ? (unsigned)v[2 * q].ref : 0, pk = 0;
    sad += cats_h264__b_partpred1483(dst, cur, refs[ri], r1, w, h, bx * 4 + 2 * (q & 1u), by * 4 + 2 * (q / 2u), 2, 2, mode, v[2 * q], v[2 * q + 1], &pk, weights ? weights + ri : NULL);
    if (pk > *peak) * peak = pk;
  }
  return sad;
}
static inline unsigned cats_h264__direct_pred1497(uint8_t *dst, const uint8_t *cur, const uint8_t *const *refs, const uint8_t *const *list1, unsigned active1, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned mode, const cats_h264__mv1373 v[8], unsigned *peak, const cats_h264__bweight1487 *weights)
{
  unsigned sad = 0;
  *peak = 0;
  for (unsigned q = 0; q < 4; q++) {
    unsigned i = (mode & 1) ? (unsigned)v[2 * q].ref : 0, j = (mode & 2) ? (unsigned)v[2 * q + 1].ref : 0, pk = 0;
    sad += cats_h264__b_partpred1483(dst, cur, refs[i], list1[j], w, h, bx * 4 + 2 * (q & 1u), by * 4 + 2 * (q / 2u), 2, 2, mode, v[2 * q], v[2 * q + 1], &pk, weights ? weights + i * active1 + j : NULL);
    if (pk > *peak) * peak = pk;
  }
  return sad;
}
static inline int cats_h264__cab_bref1494(cats_h264__cab1478 *c, const cats_h264__mv1373 *m, unsigned stride, unsigned x, unsigned y, unsigned active, unsigned value, const cats_h264__cab_bmb1481 *a, const cats_h264__cab_bmb1481 *b, unsigned direct8)
{
  if (active == 1)return 0;
  unsigned ax = (x + 3u) & 3u, ay = y & 3u, bx = x & 3u, by = (y + 3u) & 3u;
  unsigned ad = (x & 3u) ? direct8 : a->direct8, bd = (y & 3u) ? direct8 : b->direct8;
  unsigned ctx = (x && m[(size_t)y * stride + x - 1].ref > 0 && !(ad & (1u << (2*(ay/2)+ax/2)))&&((x&3u)||(a->m.type!=0&&a->m.type!=5)))+2u*(y&&m[(size_t)(y-1)*stride+x].ref>0&&!(bd&(1u<<(2 * (by / 2) + bx / 2))) && ((y & 3u) || (b->m.type != 0 && b->m.type != 5))), ref = 0;
  while (cats_h264__cabbin1478(c, 54 + ctx, ref < value)) {
    if (++ref >= active) {
      if (c->r)c->r->bad = 1;
      return -1;
    }
    ctx = ref == 1 ? 4 : 5;
  }
  return (int)ref;
}
/* Explicit multi-active B partitions. Each 16x8/8x16 partition or 8x8
 * group signals each used list's reference index before either MVD pass.
 * v1497 permits overlapping L0/L1 references; spatial/temporal direct
 * groups have no explicit ref_idx or MVD, with direct-aware contexts. */
static inline int cats_h264__cab_bparts1493(cats_h264__cab1478 *c, cats_h264__cab_bmb1481 *m, const cats_h264__cab_bmb1481 *a, const cats_h264__cab_bmb1481 *b, cats_h264__mv1373 *m0, cats_h264__mv1373 *m1, uint8_t *rec, const uint8_t *const *refs, unsigned active, const uint8_t *const *list1, unsigned active1, unsigned fw, unsigned fh, unsigned bx, unsigned by, unsigned type, cats_h264__bcandidate1483 *bc, cats_h264_cabac_b_stats_v1481 *st, size_t *counts, const cats_h264__bweight1487 *weights, const cats_h264__mv1373 dv[8], unsigned dm, size_t *counts1)
{
  unsigned stride = fw / 4, dirs[16], rid[2][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}}, shape = type == 22 ? 3 : 1 + (type & 1), zs[4] = {0, 0, 0, 0};
  cats_h264__part1382 q[16], groups[16];
  cats_h264__mv1373 *maps[2] = {m0, m1}, unknown = {0, 0, -2}, unused = {0, 0, -1};
  if (type == 22)for (unsigned k = 0; k < 4; k++) {
      bc->sub[k] = cats_h264__cab_bsub1483(c, bc->sub[k]);
      if (!bc->sub[k]) {
        if (!dm)return -1;
        m->direct8 |= (uint8_t)(1u << k);
      }
    }
  unsigned n = cats_h264__b_layout1483(type, bc->sub, q, dirs), ng = cats_h264__layout1382(shape, zs, groups);
  if (!n)return -1;
  for (unsigned l = 0; l < 2; l++) {
    unsigned na = l ? active1 : active;
    size_t *ct = l ? counts1 : counts;
    for (unsigned g = 0, k = 0; g < ng; g++) {
      while (k < n && cats_h264__refgroup1490(shape, q[k]) != g)k++;
      if (k == n)return -1;
      unsigned x = bx * 4 + groups[g].x, y = by * 4 + groups[g].y;
      cats_h264__mv1373 rv = unused;
      if (!dirs[k]) {
        rv = dv[2 * g + l];
        if (dm & (1u << l)) {
          if (rv.ref < 0 || (unsigned)rv.ref >= na)return -1;
          if (ct)ct[rv.ref]++;
        }
      } else if (dirs[k] & (1u << l)) {
        int ref = cats_h264__cab_bref1494(c, maps[l], stride, x, y, na, c->r ? 0u : (unsigned)bc->v[l][k].ref, a, b, m->direct8);
        if (ref < 0 || (unsigned)ref >= na)return -1;
        rid[l][g] = (unsigned)ref;
        rv.ref = ref;
        if (ct)ct[ref]++;
      }
      cats_h264__mvfill1382(maps[l], stride, x, y, groups[g].w, groups[g].h, rv);
    }
    cats_h264__mvfill1382(maps[l], stride, bx * 4, by * 4, 4, 4, unknown);
  }
  for (unsigned l = 0; l < 2; l++)for (unsigned k = 0; k < n; k++) {
      cats_h264__part1382 t = q[k];
      unsigned x = bx * 4 + t.x, y = by * 4 + t.y;
      cats_h264__mv1373 v = unused;
      if (!dirs[k])v = dv[2 * cats_h264__refgroup1490(shape, t) + l];
      else if (dirs[k] & (1u << l)) {
        int ref = (int)rid[l][cats_h264__refgroup1490(shape, t)];
        uint16_t *mx = l ? m->mx1 : m->m.mx,*my = l ? m->my1 : m->m.my;
        const uint16_t *ax = l ? a->mx1 : a->m.mx,*ay = l ? a->my1 : a->m.my,*bxv = l ? b->mx1 : b->m.mx,*byv = l ? b->my1 : b->m.my;
        v = cats_h264__mvp_ref1490(maps[l], stride, x, y, t.w, t.h, ref);
        int dx = cats_h264__cabmvd1478(c, 40, cats_h264__cab_mvdneighbor1482(mx, ax, bxv, t.x, t.y), c->r ? 0 : bc->v[l][k].x - v.x), dy = cats_h264__cabmvd1478(c, 47, cats_h264__cab_mvdneighbor1482(my, ay, byv, t.x, t.y), c->r ? 0 : bc->v[l][k].y - v.y);
        if ((c->r && c->r->bad) || abs(dx) > 256 || abs(dy) > 256)return -1;
        v.x += dx;
        v.y += dy;
        v.ref = ref;
        if (abs(v.x) > 128 || abs(v.y) > 128)return -1;
        for (unsigned j = t.y; j < t.y + t.h; j++)for (unsigned i = t.x; i < t.x + t.w; i++) {
            mx[j * 4 + i] = (uint16_t)abs(dx);
            my[j * 4 + i] = (uint16_t)abs(dy);
          }
      }
      bc->v[l][k] = v;
      cats_h264__mvfill1382(maps[l], stride, x, y, t.w, t.h, v);
    }
  for (unsigned k = 0; k < n; k++) {
    unsigned peak, dir = dirs[k] ? dirs[k] : dm, ri = (dir & 1) ? (unsigned)bc->v[0][k].ref : 0;
    unsigned rj = (dir & 2) ? (unsigned)bc->v[1][k].ref : 0;
    if (ri >= active || rj >= active1)return -1;
    cats_h264__b_partpred1483(rec, NULL, refs[ri], list1[rj], fw, fh, bx * 4 + q[k].x, by * 4 + q[k].y, q[k].w, q[k].h, dir, bc->v[0][k], bc->v[1][k], &peak, weights ? weights + ri * active1 + rj : NULL);
    if (st && dirs[k])st->b_partition_directions[dirs[k] - 1]++;
  }
  if (st) {
    st->b_partition_blocks[type == 22 ? 2 : type & 1]++;
    if (type == 22)for (unsigned k = 0; k < 4; k++)st->b_subpartition_types[bc->sub[k]]++;
    for (unsigned k = 1; k < n; k++)if (dirs[k] != dirs[0]) {
        st->b_mixed_directions++;
        break;
      }
  }
  return 0;
}
/* Local group search, including radius zero: different references alone
 * can explain an otherwise incompressible macroblock. All subpartitions in
 * one 8x8 group share ref_idx and prediction direction. */
static inline int cats_h264__cab_bsearch1493(cats_h264__bcandidate1483 *best, uint8_t *rec, cats_h264__mv1373 *m0, cats_h264__mv1373 *m1, const uint8_t *cur, const uint8_t *const *refs, unsigned active, const uint8_t *const *list1, unsigned active1, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned radius, unsigned err, unsigned qp, unsigned limit, const cats_h264__bweight1487 *weights, const cats_h264__mv1373 dv[8], unsigned dm)
{
  unsigned fw = (w + 15) & ~15u, stride = fw / 4, found = 0, mixed[4] = {0, 0, 0, 0}, localbest[4] = {~0u, ~0u, ~0u, ~0u};
  cats_h264__mv1373 *maps[2] = {m0, m1}, unknown = {0, 0, -2}, unused = {0, 0, -1}, zero = {0, 0, 0};
  for (unsigned sh = 0; sh < (dm ? 9u : 7u); sh++) {
    cats_h264__bcandidate1483 t;
    memset(&t, 0, sizeof(t));
    unsigned geom[4] = {0, 0, 0, 0}, mode[4] = {0, 0, 0, 0}, shape = sh < 2 ? sh + 1 : 3, groups = sh < 2 ? 2 : 4, cost = 8;
    if (sh == 6 || sh == 8) {
      memcpy(geom, mixed, sizeof(geom));
      if (geom[0] == geom[1] && geom[0] == geom[2] && geom[0] == geom[3])continue;
    } else if (sh >= 2 && sh < 6)for (unsigned g = 0; g < 4; g++)geom[g] = sh - 2;
    cats_h264__part1382 q[16];
    unsigned n = cats_h264__layout1382(shape, geom, q), k = 0;
    for (unsigned l = 0; l < 2; l++)cats_h264__mvfill1382(maps[l], stride, bx * 4, by * 4, 4, 4, unknown);
    for (unsigned g = 0; g < groups; g++) {
      unsigned count = shape == 3 ? (geom[g] == 3 ? 4 : geom[g] ? 2 : 1) : 1, winning = ~0u, wincost = 0;
      cats_h264__mv1373 win[2][4];
      memset(win, 0, sizeof(win));
      for (unsigned dir = 1; dir <= 3; dir++)for (unsigned ri = 0; ri < (dir & 1 ? active : 1u); ri++)for (unsigned rj = 0; rj < (dir & 2 ? active1 : 1u); rj++) {
            const cats_h264__bweight1487 *wt = weights ? weights + ri * active1 + rj : NULL;
            unsigned score = 0, rate = 2 + ((dir & 1) ? 1 + ri : 0) + (active1 > 1 && (dir & 2) ? 1 + rj : 0);
            cats_h264__mv1373 trial[2][4];
            memset(trial, 0, sizeof(trial));
            for (unsigned l = 0; l < 2; l++)for (unsigned j = 0; j < count; j++) {
                cats_h264__part1382 z = q[k + j];
                cats_h264__mvfill1382(maps[l], stride, bx * 4 + z.x, by * 4 + z.y, z.w, z.h, unknown);
              }
            for (unsigned j = 0; j < count; j++) {
              cats_h264__part1382 z = q[k + j];
              unsigned x = bx * 4 + z.x, y = by * 4 + z.y;
              cats_h264__mv1373 p[2], s[2], cand[2][4];
              p[0] = cats_h264__mvp_ref1490(m0, stride, x, y, z.w, z.h, (int)ri);
              p[1] = cats_h264__mvp_ref1490(m1, stride, x, y, z.w, z.h, (int)rj);
              s[0] = cats_h264__partsearch1382_w1486(cur, refs[ri], w, h, x, y, z.w, z.h, radius, err, p[0], wt && wt->mode == 1 ? &wt->list[0] : NULL);
              s[1] = cats_h264__partsearch1382_w1486(cur, list1[rj], w, h, x, y, z.w, z.h, radius, err, p[1], wt && wt->mode == 1 ? &wt->list[1] : NULL);
              for (unsigned l = 0; l < 2; l++) {
                int ref = l ? (int)rj : (int)ri;
                cand[l][0] = p[l];
                cand[l][1] = zero;
                cand[l][2] = s[l];
                cats_h264__mv1373 neg = {-s[1 - l].x, -s[1 - l].y, ref};
                cand[l][3] = neg;
                for (unsigned i = 0; i < 4; i++)cand[l][i].ref = ref;
              }
              unsigned bestscore = ~0u, bestmvd = 0;
              cats_h264__mv1373 pick[2] = {unused, unused};
              for (unsigned i = 0; i < (dir & 1 ? 4u : 1u); i++)for (unsigned j1 = 0; j1 < (dir & 2 ? 4u : 1u); j1++) {
                  cats_h264__mv1373 a = cand[0][i], b = cand[1][j1];
                  unsigned pk = 0, sad = cats_h264__b_partpred1483(NULL, cur, refs[ri], list1[rj], w, h, x, y, z.w, z.h, dir, a, b, &pk, wt), mvd = 0;
                  if (dir & 1)mvd += 2 + (unsigned)(abs(a.x - p[0].x) + abs(a.y - p[0].y));
                  if (dir & 2)mvd += 2 + (unsigned)(abs(b.x - p[1].x) + abs(b.y - p[1].y));
                  unsigned v = 8 * sad + mvd + (pk > err ? 100000u : 0u);
                  if (v < bestscore) {
                    bestscore = v;
                    bestmvd = mvd;
                    pick[0] = dir & 1 ? a : unused;
                    pick[1] = dir & 2 ? b : unused;
                  }
                }
              score += bestscore;
              rate += bestmvd;
              for (unsigned l = 0; l < 2; l++) {
                trial[l][j] = pick[l];
                cats_h264__mvfill1382(maps[l], stride, x, y, z.w, z.h, pick[l]);
              }
            }
            if (score + rate < winning) {
              winning = score + rate;
              wincost = rate;
              mode[g] = dir;
              memcpy(win, trial, sizeof(win));
            }
          }
      if (sh >= 7 && count == 1 && geom[g] == 0) {
        cats_h264__part1382 z = q[k];
        unsigned x = bx * 4 + z.x, y = by * 4 + z.y, pk = 0, ri = (dm & 1) ? (unsigned)dv[2 * g].ref : 0, rj = (dm & 2) ? (unsigned)dv[2 * g + 1].ref : 0;
        unsigned sad = cats_h264__b_partpred1483(NULL, cur, refs[ri], list1[rj], w, h, x, y, z.w, z.h, dm, dv[2 * g], dv[2 * g + 1], &pk, weights ? weights + ri * active1 + rj : NULL);
        unsigned score = 8 * sad + (pk > err ? 100000u : 0u) +1u;
        if (score < winning) {
          winning = score;
          wincost = 1;
          mode[g] = 0;
          win[0][0] = dv[2 * g];
          win[1][0] = dv[2 * g + 1];
        }
      }
      if (sh >= 2 && sh < 6 && winning + geom[g] < localbest[g]) {
        localbest[g] = winning + geom[g];
        mixed[g] = geom[g];
      }
      cost += wincost;
      for (unsigned j = 0; j < count; j++) {
        cats_h264__part1382 z = q[k + j];
        unsigned x = bx * 4 + z.x, y = by * 4 + z.y, peak;
        for (unsigned l = 0; l < 2; l++) {
          t.v[l][k + j] = win[l][j];
          cats_h264__mvfill1382(maps[l], stride, x, y, z.w, z.h, win[l][j]);
        }
        unsigned dir = mode[g] ? mode[g] : dm, ri = (dir & 1) ? (unsigned)win[0][j].ref : 0, rj = (dir & 2) ? (unsigned)win[1][j].ref : 0;
        cats_h264__b_partpred1483(rec, NULL, refs[ri], list1[rj], w, h, x, y, z.w, z.h, dir, win[0][j], win[1][j], &peak, weights ? weights + ri * active1 + rj : NULL);
      }
      k += count;
    }
    if (sh >= 7) {
      unsigned nd = 0;
      for (unsigned g = 0; g < 4; g++)nd += mode[g] == 0;
      if (!nd || nd == 4)continue;
    }
    if (k != n || cost >= limit)continue;
    t.type = cats_h264__b_type1483(shape, mode[0], mode[1]);
    if (shape == 3)for (unsigned g = 0; g < 4; g++)t.sub[g] = mode[g] ? cats_h264__b_submode1483[geom[g]][mode[g] - 1] : 0;
    if (!cats_h264__match1374(cur, rec, w, h, bx, by, 0, 0, err)) {
      if (!cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, t.ac, qp) || !cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &t.ch, cats_h264__qpc1377(qp)))continue;
      t.mask = cats_h264__mask1375(t.ac) | cats_h264__cmask1376(&t.ch);
      cost += cats_h264__cab_levelscore1482(t.ac, &t.ch);
    }
    if (cost < limit) {
      limit = cost;
      *best = t;
      found = 1;
    }
  }
  for (unsigned l = 0; l < 2; l++)cats_h264__mvfill1382(maps[l], stride, bx * 4, by * 4, 4, 4, unknown);
  return (int)found;
}
/* All explicit L0 weights precede the single L1 table. The common
 * denominators are shared; implicit weights derive from each reference POC. */
static inline int cats_h264__bweights1493(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *const *refs, const uint8_t *r1, unsigned active, unsigned w, unsigned h, unsigned bweight, unsigned poc, unsigned future, const unsigned *past_pocs, cats_h264__bweight1487 weights[3])
{
  for (unsigned k = 0; k < active; k++) {
    memset(weights + k, 0, sizeof(weights[k]));
    weights[k].mode = bweight;
    if (bweight == 2) {
      if (!past_pocs || past_pocs[k] >= poc || future <= poc)return -1;
      weights[k].implicit0 = cats_h264__implicit1487((int)poc - (int)past_pocs[k], (int)future - (int)past_pocs[k]);
    }
  }
  if (bweight != 1)return 0;
  if (br) {
    if (cats_h264__weight_read1486(br, &weights[0].list[0]))return -1;
    for (unsigned k = 1; k < active; k++) {
      for (unsigned c = 0; c < 3; c++)weights[k].list[0].denom[c] = weights[0].list[0].denom[c];
      if (cats_h264__weight_list_read1487(br, &weights[k].list[0]))return -1;
    }
    for (unsigned c = 0; c < 3; c++)weights[0].list[1].denom[c] = weights[0].list[0].denom[c];
    if (cats_h264__weight_list_read1487(br, &weights[0].list[1]))return -1;
  } else {
    for (unsigned k = 0; k < active; k++)cats_h264__weight_fit1486(cur, refs[k], w, h, &weights[k].list[0]);
    cats_h264__weight_fit1486(cur, r1, w, h, &weights[0].list[1]);
    cats_h264__weight_write1486(bw, &weights[0].list[0]);
    for (unsigned k = 1; k < active; k++)cats_h264__weight_list_write1487(bw, &weights[k].list[0]);
    cats_h264__weight_list_write1487(bw, &weights[0].list[1]);
  }
  for (unsigned k = 1; k < active; k++)weights[k].list[1] = weights[0].list[1];
  return 0;
}
/* v1497: default B L1 order is future, then the earlier anchors in
 * descending POC order. Both lists can contain the same short-term picture. */
static inline int cats_h264__bweights1498(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *const *refs, const uint8_t *const *list1, unsigned active, unsigned active1, unsigned w, unsigned h, unsigned mode, unsigned poc, unsigned future, const unsigned *past_pocs, cats_h264__bweight1487 weights[12], unsigned identity, unsigned future2_poc)
{
  cats_h264__weight1486 a[3], b[4];
  memset(a, 0, sizeof(a));
  memset(b, 0, sizeof(b));
  if (mode == 1) {
    if (br) {
      if (cats_h264__weight_read1486(br, a))return -1;
      for (unsigned k = 1; k < active; k++) {
        memcpy(a[k].denom, a[0].denom, sizeof(a[k].denom));
        if (cats_h264__weight_list_read1487(br, a + k))return -1;
      }
      for (unsigned k = 0; k < active1; k++) {
        memcpy(b[k].denom, a[0].denom, sizeof(b[k].denom));
        if (cats_h264__weight_list_read1487(br, b + k))return -1;
      }
    } else {
      if (identity) {
        for (unsigned k = 0; k < active; k++)for (unsigned c = 0; c < 3; c++)a[k].weight[c] = 1;
        for (unsigned k = 0; k < active1; k++)for (unsigned c = 0; c < 3; c++)b[k].weight[c] = 1;
      } else {
        for (unsigned k = 0; k < active; k++)cats_h264__weight_fit1486(cur, refs[k], w, h, a + k);
        for (unsigned k = 0; k < active1; k++)cats_h264__weight_fit1486(cur, list1[k], w, h, b + k);
      }
      cats_h264__weight_write1486(bw, a);
      for (unsigned k = 1; k < active; k++)cats_h264__weight_list_write1487(bw, a + k);
      for (unsigned k = 0; k < active1; k++)cats_h264__weight_list_write1487(bw, b + k);
    }
  }
  for (unsigned i = 0; i < active; i++)for (unsigned j = 0; j < active1; j++) {
      cats_h264__bweight1487 *v = weights + i * active1 + j;
      memset(v, 0, sizeof(*v));
      v->mode = mode;
      v->list[0] = a[i];
      v->list[1] = b[j];
      if (mode == 2) {
        if (!past_pocs || past_pocs[i] >= poc || future <= poc)return -1;
        int pp = (int)past_pocs[i], p1 = j ? (future2_poc ? (int)future2_poc : (int)past_pocs[j - 1]) : (int)future;
        v->implicit0 = cats_h264__implicit1487((int)poc - pp, p1 - pp);
      }
    }
  return 0;
}
static inline int cats_h264__bweights1497(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *const *refs, const uint8_t *const *list1, unsigned active, unsigned active1, unsigned w, unsigned h, unsigned mode, unsigned poc, unsigned future, const unsigned *past_pocs, cats_h264__bweight1487 weights[12], unsigned identity)
{
  return cats_h264__bweights1498(bw, br, cur, refs, list1, active, active1, w, h, mode, poc, future, past_pocs, weights, identity, 0);
}
/* High-profile B residual on the selected motion predictor. The complete
 * clip portfolio additionally compares real serialized bytes. */
static inline void cats_h264__btx1523(cats_h264__cab1478 *c, cats_h264__cabmb1478 *m, const uint8_t *rec, const uint8_t *cur, unsigned w, unsigned h, unsigned bx, unsigned by, unsigned qp, unsigned err, unsigned high, unsigned allowed, unsigned *mask, int ac[256], const cats_h264__chroma1376 *ch, size_t *st)
{
  if (!high || !allowed)return;
  if (!c->r && high >= 2 && (*mask & 15)) {
    int t[256];
    if (st)st[2]++;
    if (cats_h264__tx8predquant1499(rec, cur, w, h, bx, by, qp, err, t) && cats_h264__cab_levelscore1482(t, ch) < cats_h264__cab_levelscore1482(ac, ch)) {
      m->dc = 8;
      memcpy(ac, t, sizeof(t));
      *mask = cats_h264__tx8mask1499(t) | cats_h264__cmask1376(ch);
    }
  }
}
static inline int cats_h264__cab_bslice1523(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, uint8_t *rec, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned tb, unsigned td, unsigned radius, unsigned err, unsigned qp, unsigned spatial, unsigned enable_parts, cats_h264_cabac_b_stats_v1481 *st, unsigned bweight, unsigned dist, const uint8_t *const *past_list, unsigned active, size_t *local_counts, unsigned multi_parts, const unsigned *past_pocs, unsigned active1, size_t *local_counts1, unsigned identity, unsigned isref, cats_h264__mv1373 *out_col, const uint8_t *future2, unsigned future2_poc, unsigned high, size_t *btx)
{
  if (!active || active > 3 || (active > 1 && (!past_list || dist != 1 || (bweight == 2 && !past_pocs))))return -1;
  if (!active1 || active1 > active + 1 || (active1 > 1 && (!past_list || dist != 1 || (!future2 && active < 2))))return -1;
  if (future2 && (active != 1 || active1 != 2 || !past_pocs || future2_poc <= poc + td - tb || isref))return -1;
  unsigned multi = active > 1 || active1 > 1;
  const uint8_t *list1[4] = {r1, NULL, NULL, NULL};
  for (unsigned j = 1; j < active1; j++)list1[j] = future2 ? future2 : past_list[j - 1];
  if (local_counts1)memset(local_counts1, 0, 4 * sizeof(*local_counts1));
  if (local_counts)memset(local_counts, 0, 3 * sizeof(*local_counts));
  unsigned mw = (w + 15) / 16, mh = (h + 15) / 16, fw = mw * 16, fh = mh * 16, stride = mw * 4;
  size_t blocks = (size_t)mw * mh, full = blocks * 384;
  uint8_t *nz = (uint8_t*)calloc(blocks, 40);
  cats_h264__cab_bmb1481 *mb = (cats_h264__cab_bmb1481*)calloc(blocks, sizeof(*mb));
  cats_h264__mv1373 *m0 = (cats_h264__mv1373*)malloc(blocks * 16 * sizeof(*m0)),*m1 = (cats_h264__mv1373*)malloc(blocks * 16 * sizeof(*m1));
  cats_h264__cab1478 c;
  memset(&c, 0, sizeof(c));
  c.w = bw;
  c.r = br;
  int rc = -2;
  unsigned deblock = enable_parts >= 3;
  int offa = 0, offb = 0;
  cats_h264__bweight1487 weights;
  memset(&weights, 0, sizeof(weights));
  weights.mode = bweight;
  weights.implicit0 = cats_h264__implicit1487((int)tb, (int)td);
  const cats_h264__bweight1487 *wt = bweight ? &weights : NULL;
  cats_h264__bweight1487 multi_weights[12];
  const cats_h264__bweight1487 *mwt = multi && bweight ? multi_weights : NULL;
  if (!nz || !mb || !m0 || !m1)goto done;
  rc = -1;
  if (br) {
    if (cats_h264__read_ue(br) || cats_h264__read_ue(br) != 1 || cats_h264__read_ue(br) || cats_h264__get(br, 4) != fn || cats_h264__get(br, 6) != poc)goto done;
    spatial = cats_h264__get(br, 1);
    if (future2 && !spatial)goto done;
    if (cats_h264__get(br, 1) != (multi))goto done;
    if (multi && (cats_h264__read_ue(br) != active - 1 || cats_h264__read_ue(br) != active1 - 1))goto done;
    if (cats_h264__get(br, 1) != (dist > 1))goto done;
    if (dist > 1 && (cats_h264__read_ue(br) || cats_h264__read_ue(br) != dist || cats_h264__read_ue(br) != 3 || !spatial))goto done;
    if (cats_h264__get(br, 1))goto done;
    if (multi) {
      if ((active1 > 1 ? cats_h264__bweights1498(NULL, br, NULL, past_list, list1, active, active1, w, h, bweight, poc, poc + td - tb, past_pocs, multi_weights, identity, future2_poc) : cats_h264__bweights1493(NULL, br, NULL, past_list, r1, active, w, h, bweight, poc, poc + td - tb, past_pocs, multi_weights)))goto done;
    } else if (bweight == 1 && cats_h264__bweight_read1487(br, &weights))goto done;
    if (isref && cats_h264__get(br, 1))goto done;
    if (cats_h264__read_ue(br))goto done;
    int q = cats_h264__read_se1374(br);
    if (q < -26 || q > 25 || cats_h264__cab_filter_header1485(br, &deblock, &offa, &offb) || br->bad)goto done;
    qp = (unsigned)(q + 26);
    while (br->pos & 7)if (!cats_h264__get(br, 1))goto done;
  } else {
    cats_h264__ue(bw, 0);
    cats_h264__ue(bw, 1);
    cats_h264__ue(bw, 0);
    cats_h264__put(bw, 4, fn);
    cats_h264__put(bw, 6, poc);
    cats_h264__put(bw, 1, spatial);
    cats_h264__put(bw, 1, multi);
    if (multi) {
      cats_h264__ue(bw, active - 1);
      cats_h264__ue(bw, active1 - 1);
    }
    cats_h264__put(bw, 1, dist > 1);
    if (dist > 1) {
      cats_h264__ue(bw, 0);
      cats_h264__ue(bw, dist);
      cats_h264__ue(bw, 3);
    }
    cats_h264__put(bw, 1, 0);
    if (multi) {
      if ((active1 > 1 ? cats_h264__bweights1498(bw, NULL, cur, past_list, list1, active, active1, w, h, bweight, poc, poc + td - tb, past_pocs, multi_weights, identity, future2_poc) : cats_h264__bweights1493(bw, NULL, cur, past_list, r1, active, w, h, bweight, poc, poc + td - tb, past_pocs, multi_weights)))goto done;
    } else if (bweight == 1) {
      cats_h264__weight_fit1486(cur, r0, w, h, &weights.list[0]);
      cats_h264__weight_fit1486(cur, r1, w, h, &weights.list[1]);
      cats_h264__weight_write1486(bw, &weights.list[0]);
      cats_h264__weight_list_write1487(bw, &weights.list[1]);
    }
    if (isref)cats_h264__put(bw, 1, 0);
    cats_h264__ue(bw, 0);
    cats_h264__se1373(bw, (int)qp - 26);
    cats_h264__cab_filter_write1485(bw, deblock);
    while (bw->pos & 7)cats_h264__put(bw, 1, 1);
  }
  cats_h264__mvreset1382(m0, blocks * 16);
  cats_h264__mvreset1382(m1, blocks * 16);
  cats_h264__cabinit1478(&c, 1, qp);
  if (high)cats_h264__tx8init1499(&c, 1, qp);
  cats_h264__cabrestart1478(&c);
  for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
      size_t at = (size_t)by * mw + bx;
      unsigned x = bx * 4, y = by * 4;
      cats_h264__cab_bmb1481 empty = {{0, 0, 0, 0, 0, 0, {0}, {0}}, 0, 0, {0}, {0}, 0}, a = bx ? mb[at - 1] : empty, b = by ? mb[at - mw] : empty, m = empty;
      cats_h264__mv1373 zero = {0, 0, 0}, unused = {0, 0, -1}, dv[8], v[2] = {unused, unused}, p[2] = {cats_h264__mvp1382(m0, stride, x, y, 4, 4, 0), cats_h264__mvp1382(m1, stride, x, y, 4, 4, 0)};
      unsigned ref_id = 0, ref_id1 = 0;
      const uint8_t *block_r0 = r0,*block_r1 = r1;
      unsigned dm = multi ? ((br || multi_parts >= 2) ? (spatial ? cats_h264__direct_spatial1497(m0, m1, col, stride, x, y, active, active1, dv) : cats_h264__direct1496(col, stride, x, y, active, poc, poc + td - tb, past_pocs, dv)) : 0) : cats_h264__direct1477(m0, m1, col, stride, x, y, spatial, tb, td, dv), type = 48, skip = 0, mask = 0, peak = 0, ym = 2, cm = 0, modes[16] = {0}, mpms[16] = {0};
      int dc[16] = {0}, ac[256] = {0};
      cats_h264__chroma1376 ch;
      cats_h264__bcandidate1483 bc;
      memset(&bc, 0, sizeof(bc));
      memset(&ch, 0, sizeof(ch));
      unsigned direct_ref = dm && (dm & 1) ? (unsigned)dv[0].ref : 0;
      const uint8_t *direct_r0 = multi ? past_list[direct_ref] : r0;
      const cats_h264__bweight1487 *direct_wt = multi ? (mwt ? mwt + direct_ref : NULL) : wt;
      if (!br) {
        if (dm) {
          if (active1 > 1)cats_h264__direct_pred1497(NULL, cur, past_list, list1, active1, w, h, bx, by, dm, dv, &peak, mwt);
          else if (multi && !spatial)cats_h264__direct_pred1496(NULL, cur, past_list, r1, w, h, bx, by, dm, dv, &peak, mwt);
          else cats_h264__bpred1487(NULL, cur, direct_r0, r1, w, h, bx, by, dm, dv[0], dv[1], dv, &peak, direct_wt);
          if (peak <= err) {
            type = 0;
            skip = 1;
          }
        }
        if (!skip) {
          if (multi) {
            /* Search explicit 16x16 modes; reference indices precede MVDs.
             * Direct/skip and smaller partitions are considered separately.
             * Both lists use reference-aware prediction in the dual-list path. */
            unsigned best = ~0u;
            for (unsigned ri = 0; ri < active; ri++)for (unsigned rj = 0; rj < active1; rj++) {
                const cats_h264__bweight1487 *pair = mwt ? mwt + ri * active1 + rj : NULL;
                cats_h264__mv1373 p1 = active1 == 1 ? p[1] : cats_h264__mvp_ref1490(m1, stride, x, y, 4, 4, (int)rj), s1 = cats_h264__partsearch1382_w1486(cur, list1[rj], w, h, x, y, 4, 4, radius, err, p1, pair && bweight == 1 ? &pair->list[1] : NULL);
                cats_h264__mv1373 p0 = cats_h264__mvp_ref1490(m0, stride, x, y, 4, 4, (int)ri);
                cats_h264__mv1373 s0 = cats_h264__partsearch1382_w1486(cur, past_list[ri], w, h, x, y, 4, 4, radius, err, p0, pair && bweight == 1 ? &pair->list[0] : NULL), neg0 = {-s1.x, -s1.y, (int)ri}, neg1 = {-s0.x, -s0.y, (int)rj};
                cats_h264__mv1373 z0 = {0, 0, (int)ri}, v0[4] = {z0, p0, s0, neg0}, v1[4] = {{0, 0, (int)rj}, p1, s1, neg1};
                for (unsigned mode = 1; mode <= 3; mode++) {
                  if ((mode == 2 && ri) || (mode == 1 && rj))continue;
                  for (unsigned i = 0; i < (mode & 1 ? 4u : 1u); i++)for (unsigned j = 0; j < (mode & 2 ? 4u : 1u); j++) {
                      unsigned pk = 0, score = cats_h264__bpred1487(NULL, cur, past_list[ri], list1[rj], w, h, bx, by, mode, v0[i], v1[j], NULL, &pk, pair);
                      score += (pk > err ? 1000000u : 0u) +8u+(mode & 1 ? 1 + ri + (unsigned)(abs(v0[i].x - p0.x) + abs(v0[i].y - p0.y)) : 0u) + (mode & 2 ? (unsigned)(abs(v1[j].x - p1.x) + abs(v1[j].y - p1.y)) + (active1 > 1 ? 1 + rj : 0) : 0u);
                      if (score < best) {
                        best = score;
                        type = mode;
                        ref_id = ri;
                        ref_id1 = rj;
                        v[0] = v0[i];
                        v[0].ref = (int)ri;
                        v[1] = v1[j];
                        v[1].ref = (int)rj;
                      }
                    }
                }
              }
            block_r0 = past_list[ref_id];
            p[0] = cats_h264__mvp_ref1490(m0, stride, x, y, 4, 4, (int)ref_id);
            block_r1 = list1[ref_id1];
            if (active1 > 1)p[1] = cats_h264__mvp_ref1490(m1, stride, x, y, 4, 4, (int)ref_id1);
          } else {
            cats_h264__mv1373 s0 = cats_h264__partsearch1382_w1486(cur, r0, w, h, x, y, 4, 4, radius, err, p[0], wt && wt->mode == 1 ? &wt->list[0] : NULL), s1 = cats_h264__partsearch1382_w1486(cur, r1, w, h, x, y, 4, 4, radius, err, p[1], wt && wt->mode == 1 ? &wt->list[1] : NULL);
            cats_h264__mv1373 neg0 = {-s1.x, -s1.y, 0}, neg1 = {-s0.x, -s0.y, 0}, v0[4] = {zero, p[0], s0, neg0}, v1[4] = {zero, p[1], s1, neg1};
            unsigned best = ~0u;
            for (unsigned k = 0; k < 4; k++) {
              unsigned mode = k ? k : dm;
              if (!mode)continue;
              for (unsigned i = 0; i < (k && (mode & 1) ? 4u : 1u); i++)for (unsigned j = 0; j < (k && (mode & 2) ? 4u : 1u); j++) {
                  unsigned pk = 0, score = cats_h264__bpred1487(NULL, cur, r0, r1, w, h, bx, by, mode, v0[i], v1[j], k ? NULL : dv, &pk, wt);
                  /* Prefer predictions within the error bound, then sampled SAD and MVD. */
                  score += (pk > err ? 1000000u : 0u) + (k ? 8u : 0u) + (k && (mode & 1) ? (unsigned)(abs(v0[i].x - p[0].x) + abs(v0[i].y - p[0].y)) : 0u) + (k && (mode & 2) ? (unsigned)(abs(v1[j].x - p[1].x) + abs(v1[j].y - p[1].y)) : 0u);
                  if (score < best) {
                    best = score;
                    type = k;
                    v[0] = v0[i];
                    v[1] = v1[j];
                  }
                }
            }
          }
          unsigned mode = type ? type : dm;
          cats_h264__bpred1487(rec, cur, block_r0, block_r1, w, h, bx, by, mode, v[0], v[1], type ? NULL : dv, &peak, multi ? (mwt ? mwt + ref_id * active1 + ref_id1 : NULL) : wt);
          if (peak > err) {
            if (cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, ac, qp) && cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &ch, cats_h264__qpc1377(qp)))mask = cats_h264__mask1375(ac) | cats_h264__cmask1376(&ch);
            else type = 48;
          }
          if (!multi && enable_parts && radius && (type == 48 || mask)) {
            unsigned limit = type == 48 ? ~0u : 8 + cats_h264__cab_levelscore1482(ac, &ch);
            if (type && type < 4)for (unsigned l = 0; l < 2; l++)if (type & (1u << l))limit += 2 + (unsigned)(abs(v[l].x - p[l].x) + abs(v[l].y - p[l].y));
            if (cats_h264__cab_bsearch1483(&bc, rec, m0, m1, cur, r0, r1, w, h, bx, by, radius, err, qp, limit, dv, enable_parts >= 2 ? dm : 0, wt)) {
              type = bc.type;
              mask = bc.mask;
              memcpy(ac, bc.ac, sizeof(ac));
              ch = bc.ch;
            }
          }
          if (multi && multi_parts && (type == 48 || mask)) {
            unsigned limit = type == 48 ? ~0u : 8 + cats_h264__cab_levelscore1482(ac, &ch);
            if (type < 4)for (unsigned l = 0; l < 2; l++)if (type & (1u << l))limit += 2 + (unsigned)(abs(v[l].x - p[l].x) + abs(v[l].y - p[l].y));
            if (cats_h264__cab_bsearch1493(&bc, rec, m0, m1, cur, past_list, active, list1, active1, w, h, bx, by, radius, err, qp, limit, mwt, dv, multi_parts >= 3 ? dm : 0)) {
              type = bc.type;
              mask = bc.mask;
              memcpy(ac, bc.ac, sizeof(ac));
              ch = bc.ch;
            }
          }
          if (multi && multi_parts >= 2 && dm && (type == 48 || mask)) {
            int dac[256] = {0};
            cats_h264__chroma1376 dch;
            memset(&dch, 0, sizeof(dch));
            unsigned pk;
            if (active1 > 1)cats_h264__direct_pred1497(rec, cur, past_list, list1, active1, w, h, bx, by, dm, dv, &pk, mwt);
            else if (!spatial)cats_h264__direct_pred1496(rec, cur, past_list, r1, w, h, bx, by, dm, dv, &pk, mwt);
            else cats_h264__bpred1487(rec, cur, direct_r0, r1, w, h, bx, by, dm, dv[0], dv[1], dv, &pk, direct_wt);
            if (cats_h264__try_luma1377(cur, rec, w, h, bx, by, zero, err, dac, qp) && cats_h264__try_chroma1377(cur, rec, w, h, bx, by, zero, err, &dch, cats_h264__qpc1377(qp))) {
              unsigned cost = cats_h264__cab_levelscore1482(dac, &dch), old = type == 48 ? ~0u : 8 + cats_h264__cab_levelscore1482(ac, &ch);
              if (cost < old) {
                type = 0;
                mask = cats_h264__mask1375(dac) | cats_h264__cmask1376(&dch);
                memcpy(ac, dac, sizeof(ac));
                ch = dch;
              }
            }
          }
          if (type == 48) {
            mask = 0;
            memset(ac, 0, sizeof(ac));
            memset(&ch, 0, sizeof(ch));
            if (cats_h264__cab_intra1478(rec, cur, w, h, bx, by, err, &ym, &cm))type = 24;
            else if (high >= 3 && (btx ? ++btx[2] : 0, cats_h264__cab_try_i81500(rec, nz, cur, w, h, bx, by, qp, err, modes, mpms, &cm, ac, &ch))) {
              type = 23;
              m.m.dc = 8;
              mask = cats_h264__tx8mask1499(ac) | cats_h264__cmask1376(&ch);
              if (st && mask)st->intra_residual++;
            } else if (cats_h264__cab_intra_res1478(rec, cur, w, h, bx, by, err, qp, &ym, &cm, dc, ac, &ch)) {
              type = 24;
              mask = (cats_h264__mask1375(ac) ? 15u : 0u) | cats_h264__cmask1376(&ch);
              if (st)st->intra_residual++;
            } else if (cats_h264__cab_try_i41479(rec, nz, cur, w, h, bx, by, qp, err, modes, mpms, &cm, ac, &ch)) {
              type = 23;
              mask = cats_h264__mask1375(ac) | cats_h264__cmask1376(&ch);
              if (st && mask)st->intra_residual++;
            }
          }
        }
      }
      skip = cats_h264__cabbin1478(&c, 24 + (bx && a.m.type != 0) + (by && b.m.type != 0), skip);
      if (skip)type = 0;
      else type = cats_h264__cab_btype1481(&c, (bx && a.m.type != 0 && a.m.type != 5) + (by && b.m.type != 0 && b.m.type != 5), type);
      if (type == 23) {
        m.m.type = 4;
        v[0] = v[1] = unused;
        unsigned i8 = high ? cats_h264__cabbin1478(&c, 399 + ((a.m.dc & 8) != 0) + ((b.m.dc & 8) != 0), (m.m.dc & 8) != 0) : 0;
        if (br) {
          if (i8 ? cats_h264__cab_read_i81500(&c, rec, nz, mw, mh, bx, by, qp, &m.m, a.m, b.m) : cats_h264__cab_read_i41479(&c, rec, nz, mw, mh, bx, by, qp, &m.m, a.m, b.m))goto done;
        } else {
          for (unsigned i = 0; i < (i8 ? 4u : 16u); i++)cats_h264__cab_i4mode1479(&c, mpms[i], modes[i]);
          m.m.cm = (uint8_t)cats_h264__cab_chromamode1479(&c, a.m, b.m, cm);
          m.m.cbp = (uint8_t)cats_h264__cabcbp1478(&c, bx ? a.m.cbp : 15, by ? b.m.cbp : 15, mask);
          if (mask) {
            cats_h264__cabbin1478(&c, 60, 0);
            cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m.m, a.m, b.m, dc, ac, &ch);
          }
          if (i8) {
            if (btx)btx[1]++;
          } else if (st)st->i4++;
        }
      } else if (type == 24) {
        m.m.type = 2;
        v[0] = v[1] = unused;
        m.m.cbp = (uint8_t)(cats_h264__cabbin1478(&c, 33, (mask & 15) != 0) ? 15 : 0);
        if (cats_h264__cabbin1478(&c, 34, mask >= 16))m.m.cbp |= (uint8_t)((1 + cats_h264__cabbin1478(&c, 34, mask >= 32)) * 16);
        unsigned lo = ym & 1;
        ym = 2 * cats_h264__cabbin1478(&c, 35, ym >> 1);
        ym += cats_h264__cabbin1478(&c, 35, lo);
        m.m.cm = (uint8_t)cats_h264__cab_chromamode1479(&c, a.m, b.m, cm);
        if (cats_h264__cabbin1478(&c, 60, 0))goto done;
        cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m.m, a.m, b.m, dc, ac, &ch);
        if (br) {
          if (br->bad || !cats_h264__i16pred1380(rec, fw, fh, bx, by, ym) || cats_h264__i16add1380(rec, fw, bx, by, dc, ac, qp) || !cats_h264__cpred1379(rec, fw, fh, bx, by, m.m.cm) || cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))goto done;
        }
        if (st)st->i16++;
      } else if (type == 48) {
        m.m.type = 3;
        m.m.cbp = 47;
        m.m.dc = 7;
        cats_h264__nz_i1378(nz, mw, mh, bx, by, 16);
        if (br) {
          br->pos = (br->pos + 7) & ~(size_t)7;
          if (br->bad || br->pos / 8 > br->n || br->n - br->pos / 8 < 384)goto done;
        } else {
          cats_h264_video_stats ignored = {0, 0, 0, 0, 0, 0, 0};
          cats_h264__recon1373(rec, cur, NULL, w, h, bx, by, unused, &ignored);
        }
        for (unsigned z = 0; z < 3; z++) {
          unsigned bs = z ? 8 : 16, sw = fw / (z ? 2 : 1);
          size_t off = z ? (size_t)fw * fh + (z - 1) * (size_t)fw * fh / 4 : 0;
          for (unsigned yy = 0; yy < bs; yy++)for (unsigned xx = 0; xx < bs; xx++) {
              uint8_t *d = rec + off + (size_t)(by * bs + yy) * sw + bx * bs + xx;
              if (br) * d = (uint8_t)cats_h264__get(br, 8);
              else cats_h264__put(bw, 8, *d);
            }
        }
        cats_h264__cabrestart1478(&c);
        v[0] = v[1] = unused;
        if (st)st->pcm++;
      } else if (type <= 3) {
        unsigned mode = type ? type : dm;
        if (!mode)goto done;
        m.m.type = skip ? 0 : type ? 1 : 5;
        if (multi) {
          if (!type) {
            ref_id = direct_ref;
            block_r0 = direct_r0;
            if ((mode & 1) && local_counts) {
              if (spatial)local_counts[ref_id]++;
              else for (unsigned q = 0; q < 4; q++)local_counts[dv[2 * q].ref]++;
            }
          } else if (type & 1) {
            int ri = cats_h264__cab_bref1494(&c, m0, stride, x, y, active, br ? 0 : ref_id, &a, &b, 0);
            if (ri < 0 || (unsigned)ri >= active)goto done;
            ref_id = (unsigned)ri;
            block_r0 = past_list[ref_id];
            p[0] = cats_h264__mvp_ref1490(m0, stride, x, y, 4, 4, ri);
            if (local_counts)local_counts[ref_id]++;
          }
        }
        if (active1 > 1 && !type && (mode & 2) && local_counts1) {
          if (spatial)local_counts1[dv[1].ref]++;
          else for (unsigned q = 0; q < 4; q++)local_counts1[dv[2 * q + 1].ref]++;
        }
        if (active1 > 1 && type && (type & 2)) {
          int rj = cats_h264__cab_bref1494(&c, m1, stride, x, y, active1, br ? 0 : ref_id1, &a, &b, 0);
          if (rj < 0 || (unsigned)rj >= active1)goto done;
          ref_id1 = (unsigned)rj;
          block_r1 = list1[ref_id1];
          p[1] = cats_h264__mvp_ref1490(m1, stride, x, y, 4, 4, rj);
          if (local_counts1)local_counts1[ref_id1]++;
        }
        if (type)for (unsigned list = 0; list < 2; list++) {
            if (type & (1u << list)) {
              unsigned nx = list ? a.mx1[3] + b.mx1[12] : a.m.mx[3] + b.m.mx[12], ny = list ? a.my1[3] + b.my1[12] : a.m.my[3] + b.m.my[12];
              int dx = cats_h264__cabmvd1478(&c, 40, nx, br ? 0 : v[list].x - p[list].x), dy = cats_h264__cabmvd1478(&c, 47, ny, br ? 0 : v[list].y - p[list].y);
              if (abs(dx) > 256 || abs(dy) > 256)goto done;
              v[list] = p[list];
              v[list].x += dx;
              v[list].y += dy;
              if (abs(v[list].x) > 128 || abs(v[list].y) > 128)goto done;
              if (list) {
                m.dx1 = (uint16_t)abs(dx);
                m.dy1 = (uint16_t)abs(dy);
                for (unsigned i = 0; i < 16; i++) {
                  m.mx1[i] = m.dx1;
                  m.my1[i] = m.dy1;
                }
              } else {
                m.m.dx = (uint16_t)abs(dx);
                m.m.dy = (uint16_t)abs(dy);
                for (unsigned i = 0; i < 16; i++) {
                  m.m.mx[i] = m.m.dx;
                  m.m.my[i] = m.m.dy;
                }
              }
            } else v[list] = unused;
          }
        if (active1 > 1 && !type)cats_h264__direct_pred1497(rec, br ? NULL : cur, past_list, list1, active1, br ? fw : w, br ? fh : h, bx, by, mode, dv, &peak, mwt);
        else if (multi && !spatial && !type)cats_h264__direct_pred1496(rec, br ? NULL : cur, past_list, r1, br ? fw : w, br ? fh : h, bx, by, mode, dv, &peak, mwt);
        else cats_h264__bpred1487(rec, br ? block_r0 : cur, block_r0, block_r1, br ? fw : w, br ? fh : h, bx, by, mode, v[0], v[1], type ? NULL : dv, &peak, multi ? (mwt ? mwt + ref_id * active1 + ref_id1 : NULL) : wt);
        if (!skip) {
          cats_h264__btx1523(&c, &m.m, rec, cur, w, h, bx, by, qp, err, high, 1, &mask, ac, &ch, btx);
          m.m.cbp = (uint8_t)cats_h264__cabcbp1478(&c, bx ? a.m.cbp : 15, by ? b.m.cbp : 15, mask);
          if (high && (m.m.cbp & 15))m.m.dc = (uint8_t)(8 * cats_h264__cabbin1478(&c, 399 + ((a.m.dc & 8) != 0) + ((b.m.dc & 8) != 0), (m.m.dc & 8) != 0));
          if (m.m.cbp) {
            if (cats_h264__cabbin1478(&c, 60, 0))goto done;
            cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m.m, a.m, b.m, dc, ac, &ch);
            if (m.m.dc & 8) {
              if (cats_h264__tx8add1499(rec, fw, bx, by, ac, qp))goto done;
              if (btx)btx[0]++;
            } else {
              if (br)for (unsigned i = 0; i < 16; i++)if (!cats_h264__safe1377(ac + i * 16, qp))goto done;
              cats_h264__add_mb1377(rec, fw, bx, by, ac, qp);
            }
            if (cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))goto done;
            if (st)st->residual++;
          }
        }
        if (st) {
          if (skip)st->skip++;
          else if (!type)st->direct++;
          else if (type == 1)st->l0++;
          else if (type == 2)st->l1++;
          else st->bi++;
          if (type && (v[0].x || v[0].y || v[1].x || v[1].y))st->nonzero_mv++;
        }
      } else if (type >= 4 && type <= 22) {
        m.m.type = 1;
        if (multi) {
          if (!br && !multi_parts)goto done;
          if (cats_h264__cab_bparts1493(&c, &m, &a, &b, m0, m1, rec, past_list, active, list1, active1, fw, fh, bx, by, type, &bc, st, local_counts, mwt, dv, dm, local_counts1))goto done;
        } else if (cats_h264__cab_bparts1483(&c, &m, &a, &b, m0, m1, rec, r0, r1, fw, fh, bx, by, type, &bc, dv, dm, st, wt))goto done;
        unsigned allow8 = type != 22 || (bc.sub[0] <= 3 && bc.sub[1] <= 3 && bc.sub[2] <= 3 && bc.sub[3] <= 3);
        cats_h264__btx1523(&c, &m.m, rec, cur, w, h, bx, by, qp, err, high, allow8, &mask, ac, &ch, btx);
        m.m.cbp = (uint8_t)cats_h264__cabcbp1478(&c, bx ? a.m.cbp : 15, by ? b.m.cbp : 15, mask);
        if (high && allow8 && (m.m.cbp & 15))m.m.dc = (uint8_t)(8 * cats_h264__cabbin1478(&c, 399 + ((a.m.dc & 8) != 0) + ((b.m.dc & 8) != 0), (m.m.dc & 8) != 0));
        if (m.m.cbp) {
          if (cats_h264__cabbin1478(&c, 60, 0))goto done;
          cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m.m, a.m, b.m, dc, ac, &ch);
          if (m.m.dc & 8) {
            if (cats_h264__tx8add1499(rec, fw, bx, by, ac, qp))goto done;
            if (btx)btx[0]++;
          } else {
            if (br)for (unsigned i = 0; i < 16; i++)if (!cats_h264__safe1377(ac + i * 16, qp))goto done;
            cats_h264__add_mb1377(rec, fw, bx, by, ac, qp);
          }
          if (cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))goto done;
          if (st) {
            st->residual++;
            st->b_partition_residual_blocks++;
          }
        }
      } else goto done;
      if (type == 0) {
        cats_h264__direct_fill1477(m0, m1, stride, x, y, dv);
        if (st) {
          if (!spatial)st->temporal_blocks++;
          else {
            unsigned nonzero = 0;
            for (unsigned i = 0; i < 8; i++)if (dv[i].x || dv[i].y)nonzero = 1;
            st->spatial_nonzero += nonzero;
          }
        }
      } else if (type < 4 || type > 22) {
        cats_h264__mvfill1382(m0, stride, x, y, 4, 4, v[0]);
        cats_h264__mvfill1382(m1, stride, x, y, 4, 4, v[1]);
      }
      mb[at] = m;
      if (m.m.type != 4)cats_h264__i16mode1380(nz, mw, mh, bx, by);
      if (st) {
        unsigned e = cats_h264__caberror1478(rec, cur, w, h, bx, by);
        if (e > err) {
          rc = -3;
          goto done;
        }
        if (!deblock && e > st->max_sample_error)st->max_sample_error = e;
      }
      if (cats_h264__cabterm1478(&c, at + 1 == blocks) != (at + 1 == blocks) || (br ? br->bad : bw->bad))goto done;
    }
  if (deblock) {
    cats_h264__cab_deblock1497(rec, fw, fh, mw, mh, m0, m1, nz, mb, sizeof(*mb), qp, offa, offb, active1 > 1 && !future2);
    if (st) {
      unsigned e = cats_h264__frame_error1383(cur, rec, w, h, fw, fh);
      if (e > err) {
        rc = -3;
        goto done;
      }
      if (e > st->max_sample_error)st->max_sample_error = e;
    }
  }
  if (br) {
    for (size_t i = (br->pos + 7) / 8; i < br->n; i++)if (br->p[i])goto done;
  } else {
    while (c.bins > 32 * (bw->pos / 8) / 3 + full * 8 / 32) {
      cats_h264__put(bw, 16, 0);
      if (bw->bad)goto done;
    }
    if (st) {
      st->b_frames++;
      st->bins += c.bins;
      st->temporal_slices += !spatial;
    }
  }
  if (out_col)for (size_t i = 0; i < blocks * 16; i++)out_col[i] = m0[i].ref >= 0 ? m0[i] : m1[i];
  rc = 0;
done: free(nz);
  free(mb);
  free(m0);
  free(m1);
  return rc;
}
static inline int cats_h264__cab_bslice1498(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, uint8_t *rec, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned tb, unsigned td, unsigned radius, unsigned err, unsigned qp, unsigned spatial, unsigned enable_parts, cats_h264_cabac_b_stats_v1481 *st, unsigned bweight, unsigned dist, const uint8_t *const *past_list, unsigned active, size_t *local_counts, unsigned multi_parts, const unsigned *past_pocs, unsigned active1, size_t *local_counts1, unsigned identity, unsigned isref, cats_h264__mv1373 *out_col, const uint8_t *future2, unsigned future2_poc)
{
  return cats_h264__cab_bslice1523(bw, br, cur, r0, r1, col, rec, w, h, fn, poc, tb, td, radius, err, qp, spatial, enable_parts, st, bweight, dist, past_list, active, local_counts, multi_parts, past_pocs, active1, local_counts1, identity, isref, out_col, future2, future2_poc, 0, NULL);
}
static inline int cats_h264__cab_bslice1497(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, uint8_t *rec, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned tb, unsigned td, unsigned radius, unsigned err, unsigned qp, unsigned spatial, unsigned enable_parts, cats_h264_cabac_b_stats_v1481 *st, unsigned bweight, unsigned dist, const uint8_t *const *past_list, unsigned active, size_t *local_counts, unsigned multi_parts, const unsigned *past_pocs, unsigned active1, size_t *local_counts1, unsigned identity)
{
  return cats_h264__cab_bslice1498(bw, br, cur, r0, r1, col, rec, w, h, fn, poc, tb, td, radius, err, qp, spatial, enable_parts, st, bweight, dist, past_list, active, local_counts, multi_parts, past_pocs, active1, local_counts1, identity, 0, NULL, NULL, 0);
}
static inline int cats_h264__cab_bslice1493(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, uint8_t *rec, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned tb, unsigned td, unsigned radius, unsigned err, unsigned qp, unsigned spatial, unsigned enable_parts, cats_h264_cabac_b_stats_v1481 *st, unsigned bweight, unsigned dist, const uint8_t *const *past_list, unsigned active, size_t *local_counts, unsigned multi_parts, const unsigned *past_pocs)
{
  return cats_h264__cab_bslice1497(bw, br, cur, r0, r1, col, rec, w, h, fn, poc, tb, td, radius, err, qp, spatial, enable_parts, st, bweight, dist, past_list, active, local_counts, multi_parts, past_pocs, 1, NULL, 0);
}
static inline int cats_h264__cab_bslice1492(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, uint8_t *rec, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned tb, unsigned td, unsigned radius, unsigned err, unsigned qp, unsigned spatial, unsigned enable_parts, cats_h264_cabac_b_stats_v1481 *st, unsigned bweight, unsigned dist, const uint8_t *const *past_list, unsigned active, size_t *local_counts)
{
  return cats_h264__cab_bslice1493(bw, br, cur, r0, r1, col, rec, w, h, fn, poc, tb, td, radius, err, qp, spatial, enable_parts, st, bweight, dist, past_list, active, local_counts, 0, NULL);
}
static inline int cats_h264__cab_bslice1491(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, uint8_t *rec, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned tb, unsigned td, unsigned radius, unsigned err, unsigned qp, unsigned spatial, unsigned enable_parts, cats_h264_cabac_b_stats_v1481 *st, unsigned bweight, unsigned dist)
{
  return cats_h264__cab_bslice1492(bw, br, cur, r0, r1, col, rec, w, h, fn, poc, tb, td, radius, err, qp, spatial, enable_parts, st, bweight, dist, NULL, 1, NULL);
}
static inline int cats_h264__cab_bslice1481(cats_h264__bits *bw, cats_h264__reader *br, const uint8_t *cur, const uint8_t *r0, const uint8_t *r1, const cats_h264__mv1373 *col, uint8_t *rec, unsigned w, unsigned h, unsigned fn, unsigned poc, unsigned tb, unsigned td, unsigned radius, unsigned err, unsigned qp, unsigned spatial, unsigned enable_parts, cats_h264_cabac_b_stats_v1481 *st, unsigned bweight)
{
  return cats_h264__cab_bslice1491(bw, br, cur, r0, r1, col, rec, w, h, fn, poc, tb, td, radius, err, qp, spatial, enable_parts, st, bweight, 1);
}

/* Try a whole-MB 8x8 luma residual against the same inter predictor.
 * Chroma uses the existing 4:2:0 transform and its own mapped QP. */
static inline int cats_h264__tx8try1499(uint8_t *rec, const uint8_t *cur, const uint8_t *ref, unsigned w, unsigned h, unsigned bx, unsigned by, cats_h264__mv1373 v, unsigned qp, unsigned error, const cats_h264__weight1486 *wt, int a[256], cats_h264__chroma1376 *ch)
{
  unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u;
  cats_h264__pred_block1374_w1486(rec, ref, fw, fh, bx, by, v, wt);
  return cats_h264__tx8predquant1499(rec, cur, w, h, bx, by, qp, error, a) && cats_h264__try_chroma1377_w1486(cur, ref, w, h, bx, by, v, error, ch, cats_h264__qpc1377(qp), wt);
}

typedef struct {
  cats_h264_cabac_stats coding;
  size_t weighted_frames, weighted_planes[3], gain_planes, offset_planes, weighted_inter_blocks, weighted_fractional_4x4, weighted_partition_blocks;
} cats_h264_weight_stats_v1486;
static inline int cats_h264__encode_cabac1501(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4, unsigned bframes, unsigned main_b, cats_h264_cabac_b_stats_v1481 *bstats, cats_h264_weight_stats_v1486 *wstats, unsigned refs, size_t *ref_counts, size_t *ref_trials, unsigned local_refs, size_t *mixed_blocks, size_t *bcounts, size_t *b_multi, unsigned high, size_t *txstats, const uint8_t *frame_qp, unsigned idr_parity, uint64_t *sse)
{
  if (sse) * sse = 0;
  if ((frame_qp || sse || idr_parity) && (!high || idr_parity > 1 || (sse && main_b)))return -1;
  uint64_t sum_sse = 0;
  if (txstats)memset(txstats, 0, (high && main_b ? 14u : (high == 3 || (high && local_refs)) ? 11u : 5u) * sizeof(*txstats));
  if (high && (high > 3 || local_refs > 2 || (main_b && (refs != 1 || local_refs)) || (refs > 1 && !local_refs)))return -1;
  size_t tx[14] = {0};
  if (b_multi)memset(b_multi, 0, (local_refs == 7 ? 9u : 4u) * sizeof(*b_multi));
  if (bcounts)memset(bcounts, 0, 3 * sizeof(*bcounts));
  if (mixed_blocks) * mixed_blocks = 0;
  if (ref_counts)memset(ref_counts, 0, 4 * sizeof(*ref_counts));
  if (ref_trials) * ref_trials = 0;
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (bstats)memset(bstats, 0, sizeof(*bstats));
  if (local_refs > 7 || (local_refs >= 3 && (!main_b || !b_multi)) || (local_refs && (!main_b && (bframes || (enable_i4 != 3 && enable_i4 != 7)))) || (local_refs && main_b && (refs < 2 || enable_i4 < 5))||!refs||refs>4||(refs>1&&!main_b&&(bframes||(enable_i4!=3u&&enable_i4!=7u)))||!input||!output||!size||!w||!h||w>3840||h>2160||(w&1)||(h&1)||!frames||!gop||gop>16||radius>32||error>255||qp>51 || bframes > 3 || (main_b && gop < 3) || (!main_b && bframes))return -1;
  size_t fb = (size_t)w * h * 3 / 2;
  if (frame_stride < fb || input_bytes < fb || (frames - 1) > (input_bytes - fb) / frame_stride)return -1;
  if (frame_qp)for (size_t f = 0; f < frames; f++)if (frame_qp[f] > 51)return -1;
  if (sse && frames > UINT64_MAX / 65025u / fb)return -1;
  /* v1488 paths 15..20: P weighting combined with B ordinary/explicit/implicit. */
  unsigned combined = enable_i4 >= 15 && enable_i4 <= 20;
  unsigned weighted = (enable_i4 >= 7 && enable_i4 <= 10) || combined;
  unsigned bweight = combined ? (enable_i4 - 15) / 2 : enable_i4 >= 11 ? (enable_i4 <= 12 ? 1u : 2u) : 0;
  unsigned deblock = combined ? (enable_i4 - 15) % 2 : enable_i4 == 6 || enable_i4 == 8 || enable_i4 == 10 || enable_i4 == 12 || enable_i4 == 14;
  if (local_refs == 2)deblock = 1;
  if ((weighted && !combined && (bframes || main_b)) || ((bweight || combined) && !main_b) || enable_i4 > 20)return -1;
  cats_h264_weight_stats_v1486 ws;
  memset(&ws, 0, sizeof(ws));
  if (wstats)memset(wstats, 0, sizeof(*wstats));
  unsigned mw = (w + 15) / 16, mh = (h + 15) / 16, fw = mw * 16, fh = mh * 16;
  size_t blocks = (size_t)mw * mh, full = blocks * 384, rbcap = blocks * 1024 + 128, nalcap = rbcap + rbcap / 2 + 128, used = 0, cap = 0;
  uint8_t *out = NULL,*rb = (uint8_t*)malloc(rbcap),*nal = (uint8_t*)malloc(nalcap),*prev = (uint8_t*)malloc(full),*rec = (uint8_t*)malloc(full),*nz = (uint8_t*)malloc(blocks * 40);
  cats_h264__cabmb1478 *mb = (cats_h264__cabmb1478*)malloc(blocks * sizeof(*mb));
  cats_h264__mv1373 *mv = (cats_h264__mv1373*)malloc(blocks * 16 * sizeof(*mv));
  cats_h264_cabac_stats st = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, {0}, {0}, 0, 0};
  int rc = -2;
  unsigned anchor_num = 0;
  cats_h264_cabac_b_stats_v1481 bs;
  memset(&bs, 0, sizeof(bs));
  uint8_t *brec = bframes ? (uint8_t*)malloc(full) : NULL,*alt = bframes ? (uint8_t*)malloc(nalcap) : NULL;
  uint8_t *history = refs > 1 ? (uint8_t*)malloc(full * refs) : NULL,*bestrec = refs > 1 ? (uint8_t*)malloc(full) : NULL,*bestnal = refs > 1 ? (uint8_t*)malloc(nalcap) : NULL;
  size_t hist_counts[4] = {0, 0, 0, 0}, trials = 0, mixed = 0;
  unsigned hpoc[4] = {0, 0, 0, 0};
  if (!rb || !nal || !prev || !rec || !nz || !mb || !mv || (bframes && (!brec || !alt)) || (refs > 1 && (!history || !bestrec || !bestnal)))goto done;
  for (size_t f = 0; f < frames; f++) {
    size_t anchor = f;
    if (bframes && f % gop) {
      size_t ahead = gop - 1 - f % gop;
      if (ahead > bframes)ahead = bframes;
      if (ahead > frames - 1 - f)ahead = frames - 1 - f;
      anchor = f + ahead;
    }
    if (frame_qp)qp = frame_qp[anchor];
    unsigned fn = (unsigned)(f % gop), inter = fn != 0;
    if (main_b) {
      if (!inter)anchor_num = 0;
      else fn = ++anchor_num;
    }
    const uint8_t *cur = input + anchor * frame_stride;
    uint8_t aud[6] = {0, 0, 0, 1, 9, (uint8_t)(inter ? 0x30 : 0x10)};
    if (cats_h264__append1373(&out, &used, &cap, aud, 6, maximum_bytes))goto done;
    if (!inter) {
      size_t n = 0;
      if (cats_h264__cab_param1499(w, h, nal, nalcap, &n, main_b, bweight ? (weighted ? bweight + 3 : bweight + 1) : weighted, (main_b && refs < 2 ? 2u : refs), high) || cats_h264__append1373(&out, &used, &cap, nal, n, maximum_bytes))goto done;
    }
    unsigned available = refs > 1 && inter && (!main_b || local_refs) ? (fn < refs ? fn : refs) : 1u, bestdist = 1;
    size_t bestn = 0;
    cats_h264_cabac_stats before = st, chosen = st;
    cats_h264_weight_stats_v1486 beforew = ws, chosenw = ws;
    for (unsigned dist = 1; dist <= (local_refs ? 1u : available); dist++) {
      if (refs > 1) {
        st = before;
        ws = beforew;
        if (inter)memcpy(prev, history + (size_t)((fn - dist) % refs) * full, full);
      }
      cats_h264__bits bw = {rb, rbcap, 0, 0};
      cats_h264__cab1478 c;
      memset(&c, 0, sizeof(c));
      c.w = &bw;
      cats_h264__ue(&bw, 0);
      cats_h264__ue(&bw, inter ? 0 : 2);
      cats_h264__ue(&bw, 0);
      cats_h264__put(&bw, 4, fn);
      cats_h264__weight1486 weights, list_weights[4];
      const cats_h264__weight1486 *wt = NULL;
      const uint8_t *list[4] = {prev, NULL, NULL, NULL};
      if (local_refs && inter && refs > 1)for (unsigned k = 0; k < available; k++)list[k] = history + (size_t)((fn - 1 - k) % refs) * full;
      if (inter) {
        if (main_b)cats_h264__put(&bw, 6, (unsigned)(2 * (anchor % gop)));
        cats_h264__put(&bw, 1, local_refs && available > 1);
        if (local_refs && available > 1)cats_h264__ue(&bw, available - 1);
        cats_h264__put(&bw, 1, dist > 1);
        if (dist > 1) {
          cats_h264__ue(&bw, 0);
          cats_h264__ue(&bw, dist - 1);
          cats_h264__ue(&bw, 3);
        }
        if (weighted && local_refs) {
          cats_h264__ue(&bw, 5);
          cats_h264__ue(&bw, 5);
          unsigned active_weight = 0;
          for (unsigned k = 0; k < available; k++) {
            cats_h264__weight_fit1486(cur, list[k], w, h, &list_weights[k]);
            cats_h264__weight_list_write1487(&bw, &list_weights[k]);
            for (unsigned plane = 0; plane < 3; plane++) {
              unsigned a = cats_h264__weight_active1486(&list_weights[k], plane);
              ws.weighted_planes[plane] += a;
              active_weight |= a;
              ws.gain_planes += list_weights[k].weight[plane] != 32;
              ws.offset_planes += list_weights[k].offset[plane] != 0;
            }
          }
          ws.weighted_frames += active_weight;
          wt = list_weights;
        } else if (weighted) {
          if (enable_i4 == 9 || enable_i4 == 10) {
            for (unsigned c = 0; c < 3; c++) {
              weights.denom[c] = 0;
              weights.weight[c] = 1;
              weights.offset[c] = 0;
            }
          } else {
            cats_h264__weight_fit1486(cur, prev, w, h, &weights);
            if (!cats_h264__weight_active1486(&weights, 0)) {
              weights.denom[0] = 0;
              weights.weight[0] = 1;
            }
            if (!cats_h264__weight_active1486(&weights, 1) && !cats_h264__weight_active1486(&weights, 2)) {
              weights.denom[1] = weights.denom[2] = 0;
              weights.weight[1] = weights.weight[2] = 1;
            }
          }
          wt = &weights;
          cats_h264__weight_write1486(&bw, wt);
          unsigned active = 0;
          for (unsigned c = 0; c < 3; c++) {
            unsigned a = cats_h264__weight_active1486(wt, c);
            ws.weighted_planes[c] += a;
            active |= a;
            ws.gain_planes += wt->weight[c] != (1 << wt->denom[c]);
            ws.offset_planes += wt->offset[c] != 0;
          }
          ws.weighted_frames += active;
        }
        cats_h264__put(&bw, 1, 0);
        cats_h264__ue(&bw, 0);
      } else {
        cats_h264__ue(&bw, (unsigned)((st.idr_frames + idr_parity) & 1));
        if (main_b)cats_h264__put(&bw, 6, 0);
        cats_h264__put(&bw, 2, 0);
      }
      cats_h264__se1373(&bw, (int)qp - 26);
      cats_h264__cab_filter_write1485(&bw, deblock);
      while (bw.pos & 7)cats_h264__put(&bw, 1, 1);
      cats_h264__cabinit1478(&c, inter, qp);
      if (high)cats_h264__tx8init1499(&c, inter, qp);
      cats_h264__cabrestart1478(&c);
      memset(nz, 0, blocks * 40);
      cats_h264__mvreset1382(mv, blocks * 16);
      for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
          size_t at = (size_t)by * mw + bx;
          cats_h264__cabmb1478 zero = {0, 0, 0, 0, 0, 0, {0}, {0}}, a = bx ? mb[at - 1] : zero, b = by ? mb[at - mw] : zero, m = zero;
          cats_h264__mv1373 v = {0, 0, -1}, p = v, sk = v;
          unsigned ym = 2, cm = 0, mask = 0, modes[16] = {0}, mpms[16] = {0}, ptype = 0;
          cats_h264__pcandidate1482 pc;
          int dc[16] = {0}, ac[256] = {0};
          cats_h264__chroma1376 ch;
          memset(&ch, 0, sizeof(ch));
          if (inter && local_refs) {
            sk = cats_h264__mvp1382(mv, mw * 4, bx * 4, by * 4, 4, 4, 1);
            if (cats_h264__match1374_w1486(cur, list[0], w, h, bx, by, sk.x, sk.y, error, wt)) {
              m.type = 0;
              v = sk;
            } else {
              unsigned transform8 = 0;
              if (cats_h264__cab_searchrefs1500(&pc, rec, mv, cur, list, available, wt, w, h, bx, by, radius, error, qp, &trials, high >= 2, &transform8, &tx[3])) {
                m.type = 1;
                m.dc = (uint8_t)(transform8 ? 8 : 0);
                ptype = pc.type;
                mask = pc.mask;
                memcpy(ac, pc.ac, sizeof(ac));
                ch = pc.ch;
                v = pc.mv[0];
              } else m.type = 3;
            }
          } else if (inter) {
            p = cats_h264__mvp1382(mv, mw * 4, bx * 4, by * 4, 4, 4, 0);
            sk = cats_h264__mvp1382(mv, mw * 4, bx * 4, by * 4, 4, 4, 1);
            if (cats_h264__match1374_w1486(cur, prev, w, h, bx, by, sk.x, sk.y, error, wt)) {
              m.type = 0;
              v = sk;
            } else {
              m.type = 1;
              if (cats_h264__match1374_w1486(cur, prev, w, h, bx, by, p.x, p.y, error, wt))v = p;
              else if (cats_h264__match1374_w1486(cur, prev, w, h, bx, by, 0, 0, error, wt)) {
                v.x = v.y = 0;
                v.ref = 0;
              } else {
                for (int r = 1; r <= (int)radius && v.ref < 0; r++)for (int dy = -r; dy <= r && v.ref < 0; dy++)for (int dx = -r; dx <= r; dx++) {
                      if (dx != -r && dx != r && dy != -r && dy != r)continue;
                      if (cats_h264__match1374_w1486(cur, prev, w, h, bx, by, dx * 4, dy * 4, error, wt)) {
                        v.x = dx * 4;
                        v.y = dy * 4;
                        v.ref = 0;
                        break;
                      }
                    }
                if (v.ref < 0 && radius)v = cats_h264__search1374_w1486(cur, prev, w, h, bx, by, radius, error, wt);
              }
              if (v.ref < 0) {
                for (unsigned k = 0; k < 2; k++) {
                  cats_h264__mv1373 z = p;
                  if (k) {
                    z.x = z.y = 0;
                  }
                  if (cats_h264__try_luma1377_w1486(cur, prev, w, h, bx, by, z, error, ac, qp, wt) && cats_h264__try_chroma1377_w1486(cur, prev, w, h, bx, by, z, error, &ch, cats_h264__qpc1377(qp), wt)) {
                    v = z;
                    mask = cats_h264__mask1375(ac) | cats_h264__cmask1376(&ch);
                    break;
                  }
                }
              }
              if (v.ref < 0 && enable_i4 >= 2u && radius && cats_h264__cab_motion_res1480_w1486(cur, prev, w, h, bx, by, radius, error, qp, p, &v, ac, &ch, wt))mask = cats_h264__mask1375(ac) | cats_h264__cmask1376(&ch);
              if (v.ref < 0)m.type = 3;
              if (!high && enable_i4 >= 3u && radius && (m.type == 3 || mask)) {
                unsigned limit = m.type == 3 ? ~0u : 3 + (unsigned)(abs(v.x - p.x) + abs(v.y - p.y)) + cats_h264__cab_levelscore1482(ac, &ch);
                if (cats_h264__cab_searchparts1482_w1486(&pc, rec, mv, cur, prev, w, h, bx, by, radius, error, qp, limit, wt)) {
                  ptype = pc.type;
                  m.type = 1;
                  mask = pc.mask;
                  memcpy(ac, pc.ac, sizeof(ac));
                  ch = pc.ch;
                }
              }
            }
          } else m.type = 3;
          if (high >= 2 && !local_refs && inter && m.type != 0 && (m.type == 3 || mask)) {
            cats_h264__mv1373 choices[3] = {v, p, {0, 0, 0}};
            unsigned best = m.type == 3 ? ~0u : 3u+(unsigned)(abs(v.x - p.x) + abs(v.y - p.y)) + cats_h264__cab_levelscore1482(ac, &ch);
            for (unsigned k = 0; k < 3; k++) {
              cats_h264__mv1373 q = choices[k];
              if (q.ref < 0)continue;
              int duplicate = 0;
              for (unsigned j = 0; j < k; j++)if (choices[j].ref >= 0 && q.x == choices[j].x && q.y == choices[j].y)duplicate = 1;
              if (duplicate)continue;
              int ta[256];
              cats_h264__chroma1376 tc;
              tx[3]++;
              if (cats_h264__tx8try1499(rec, cur, prev, w, h, bx, by, q, qp, error, wt, ta, &tc)) {
                unsigned score = 3u+(unsigned)(abs(q.x - p.x) + abs(q.y - p.y)) + cats_h264__cab_levelscore1482(ta, &tc);
                if (score < best) {
                  best = score;
                  v = q;
                  mask = cats_h264__tx8mask1499(ta) | cats_h264__cmask1376(&tc);
                  memcpy(ac, ta, sizeof(ac));
                  ch = tc;
                  m.type = 1;
                  m.dc = 8;
                }
              }
            }
          }
          if (high && !local_refs && inter && radius && m.type != 0 && (m.type == 3 || mask)) {
            unsigned best = m.type == 3 ? ~0u : 3u+(unsigned)(abs(v.x - p.x) + abs(v.y - p.y)) + cats_h264__cab_levelscore1482(ac, &ch);
            if (cats_h264__cab_searchparts1482_w1486(&pc, rec, mv, cur, prev, w, h, bx, by, radius, error, qp, ~0u, wt)) {
              cats_h264__part1382 parts[16];
              unsigned n = cats_h264__layout1382(pc.type, pc.sub, parts), cost = 3 + (pc.type == 3 ? 4 : 0);
              cats_h264__mv1373 unknown = {0, 0, -2};
              for (unsigned k = 0; k < n; k++) {
                unsigned x = bx * 4 + parts[k].x, y = by * 4 + parts[k].y;
                cats_h264__mv1373 q = cats_h264__mvp1382(mv, mw * 4, x, y, parts[k].w, parts[k].h, 0);
                cost += 2 + (unsigned)(abs(pc.mv[k].x - q.x) + abs(pc.mv[k].y - q.y));
                cats_h264__mvfill1382(mv, mw * 4, x, y, parts[k].w, parts[k].h, pc.mv[k]);
                cats_h264__partpred1382_w1486(rec, prev, fw, fh, x, y, parts[k].w, parts[k].h, pc.mv[k], wt);
              }
              cats_h264__mvfill1382(mv, mw * 4, bx * 4, by * 4, 4, 4, unknown);
              unsigned score = cost + cats_h264__cab_levelscore1482(pc.ac, &pc.ch);
              if (score < best) {
                best = score;
                ptype = pc.type;
                m.type = 1;
                m.dc = 0;
                mask = pc.mask;
                memcpy(ac, pc.ac, sizeof(ac));
                ch = pc.ch;
              }
              if (high >= 2 && (pc.mask & 15) && cats_h264__tx8allowed1499(pc.type, pc.sub)) {
                int ta[256];
                tx[3]++;
                if (cats_h264__tx8predquant1499(rec, cur, w, h, bx, by, qp, error, ta) && cost + cats_h264__cab_levelscore1482(ta, &pc.ch) < best) {
                  ptype = pc.type;
                  m.type = 1;
                  m.dc = 8;
                  mask = cats_h264__tx8mask1499(ta) | cats_h264__cmask1376(&pc.ch);
                  memcpy(ac, ta, sizeof(ac));
                  ch = pc.ch;
                }
              }
            }
          }
          if (m.type == 3) {
            memset(ac, 0, sizeof(ac));
            memset(&ch, 0, sizeof(ch));
            mask = 0;
            if (cats_h264__cab_intra1478(rec, cur, w, h, bx, by, error, &ym, &cm))m.type = 2;
            else if (high == 3 && (tx[7]++, cats_h264__cab_try_i81500(rec, nz, cur, w, h, bx, by, qp, error, modes, mpms, &cm, ac, &ch))) {
              m.type = 4;
              m.dc = 8;
              mask = cats_h264__tx8mask1499(ac) | cats_h264__cmask1376(&ch);
            } else if (cats_h264__cab_intra_res1478(rec, cur, w, h, bx, by, error, qp, &ym, &cm, dc, ac, &ch)) {
              m.type = 2;
              mask = (cats_h264__mask1375(ac) ? 15u : 0u) | cats_h264__cmask1376(&ch);
              st.intra_residual_blocks++;
            } else if (enable_i4 && cats_h264__cab_try_i41479(rec, nz, cur, w, h, bx, by, qp, error, modes, mpms, &cm, ac, &ch)) {
              m.type = 4;
              mask = cats_h264__mask1375(ac) | cats_h264__cmask1376(&ch);
            }
          }
          if (inter)cats_h264__cabbin1478(&c, 11 + (bx && a.type != 0) + (by && b.type != 0), m.type == 0);
          if (m.type < 2) {
            if (m.type == 1) {
              cats_h264__cabbin1478(&c, 14, 0);
              (void)cats_h264__cab_ptype1482(&c, ptype);
              if (local_refs) {
                if (cats_h264__cab_parts1490(&c, &m, &a, &b, mv, rec, list, available, wt, fw, fh, bx, by, ptype, pc.sub, pc.mv))goto done;
                cats_h264__part1382 q[16];
                unsigned n = cats_h264__layout1382(ptype, pc.sub, q), seen = 0, groups = 0;
                for (unsigned k = 0; k < n; k++) {
                  unsigned group = cats_h264__refgroup1490(ptype, q[k]), ref = (unsigned)pc.mv[k].ref;
                  if (!(groups & (1u << group))) {
                    hist_counts[ref]++;
                    groups |= 1u << group;
                  }
                  seen |= 1u << ref;
                }
                mixed += (seen & (seen - 1)) != 0;
                tx[10] += (m.dc & 8) && (seen & (seen - 1));
                if (ptype) {
                  st.p_partition_blocks[ptype - 1]++;
                  if (ptype == 3) {
                    for (unsigned k = 0; k < 4; k++)st.p_subpartition_blocks[pc.sub[k]]++;
                    st.p_mixed_subpartition_blocks += pc.sub[0] != pc.sub[1] || pc.sub[0] != pc.sub[2] || pc.sub[0] != pc.sub[3];
                  }
                  st.p_partition_residual_blocks += mask != 0;
                }
              } else if (ptype) {
                if (cats_h264__cab_parts1482_w1486(&c, &m, &a, &b, mv, rec, prev, fw, fh, bx, by, ptype, pc.sub, pc.mv, wt))goto done;
                st.p_partition_blocks[ptype - 1]++;
                if (ptype == 3) {
                  for (unsigned k = 0; k < 4; k++)st.p_subpartition_blocks[pc.sub[k]]++;
                  st.p_mixed_subpartition_blocks += pc.sub[0] != pc.sub[1] || pc.sub[0] != pc.sub[2] || pc.sub[0] != pc.sub[3];
                }
                st.p_partition_residual_blocks += mask != 0;
              } else {
                int dx = v.x - p.x, dy = v.y - p.y;
                (void)cats_h264__cabmvd1478(&c, 40, a.mx[3] + b.mx[12], dx);
                (void)cats_h264__cabmvd1478(&c, 47, a.my[3] + b.my[12], dy);
                m.dx = (uint16_t)abs(dx);
                m.dy = (uint16_t)abs(dy);
                cats_h264__part1382 q = {0, 0, 4, 4};
                cats_h264__cab_mvdstore1482(&m, q, dx, dy);
              }
              m.cbp = (uint8_t)cats_h264__cabcbp1478(&c, bx ? a.cbp : 15, by ? b.cbp : 15, mask);
              if (high && (mask & 15) && (!ptype || cats_h264__tx8allowed1499(ptype, pc.sub)))cats_h264__cabbin1478(&c, 399 + ((a.dc & 8) != 0) + ((b.dc & 8) != 0), (m.dc & 8) != 0);
              if (mask) {
                cats_h264__cabbin1478(&c, 60, 0);
                cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m, a, b, dc, ac, &ch);
                st.residual_blocks++;
              }
              st.motion_blocks++;
            } else {
              st.skip_blocks++;
              if (local_refs)hist_counts[0]++;
            }
            if (local_refs) {
              if (m.type == 0)cats_h264__pred_block1374_w1486(rec, list[0], fw, fh, bx, by, v, wt);
            } else if (!ptype)cats_h264__pred_block1374_w1486(rec, prev, fw, fh, bx, by, v, wt);
            if (mask) {
              if (m.dc & 8) {
                if (cats_h264__tx8add1499(rec, fw, bx, by, ac, qp))goto done;
                tx[0]++;
                tx[4] += ptype != 0;
                for (unsigned i = 0; i < 4; i++)tx[1] += (mask >> i) & 1u;
                for (unsigned i = 0; i < 256; i++)tx[2] += ac[i] != 0;
              } else cats_h264__add_mb1377(rec, fw, bx, by, ac, qp);
              if (cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))goto done;
            }
          } else {
            v.x = v.y = 0;
            v.ref = -1;
            if (inter)cats_h264__cabbin1478(&c, 14, 1);
            cats_h264__cabbin1478(&c, inter ? 17 : 3 + (bx && a.type != 4) + (by && b.type != 4), m.type != 4);
            if (m.type == 4) {
              unsigned i8 = (m.dc & 8) != 0, count = i8 ? 4u : 16u;
              if (high)cats_h264__cabbin1478(&c, 399 + ((a.dc & 8) != 0) + ((b.dc & 8) != 0), i8);
              for (unsigned i = 0; i < count; i++)cats_h264__cab_i4mode1479(&c, mpms[i], modes[i]);
              m.cm = (uint8_t)cats_h264__cab_chromamode1479(&c, a, b, cm);
              m.cbp = (uint8_t)cats_h264__cabcbp1478(&c, bx ? a.cbp : 15, by ? b.cbp : 15, mask);
              if (mask) {
                cats_h264__cabbin1478(&c, 60, 0);
                cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m, a, b, dc, ac, &ch);
                st.i4_residual_blocks += !i8;
              }
              st.intra_blocks++;
              if (i8) {
                tx[0]++;
                tx[5]++;
                tx[8] += (mask & 15) != 0;
                tx[9] += inter;
                for (unsigned i = 0; i < 4; i++) {
                  tx[1] += (mask >> i) & 1u;
                  tx[6] |= (size_t)1u << modes[i];
                }
                for (unsigned i = 0; i < 256; i++)tx[2] += ac[i] != 0;
              } else {
                st.i4_blocks++;
                st.i4_p_blocks += inter;
                for (unsigned i = 0; i < 16; i++)st.i4_mode_mask |= 1u << modes[i];
              }
            } else if (m.type == 3) {
              cats_h264__cabterm1478(&c, 1);
              cats_h264_video_stats ignored = {0, 0, 0, 0, 0, 0, 0};
              cats_h264__recon1373(rec, cur, NULL, w, h, bx, by, v, &ignored);
              for (unsigned z = 0; z < 3; z++) {
                unsigned bs = z ? 8 : 16, sw = fw / (z ? 2 : 1);
                size_t off = z ? (size_t)fw * fh + (z - 1) * (size_t)fw * fh / 4 : 0;
                for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++)cats_h264__put(&bw, 8, rec[off + (size_t)(by * bs + y) * sw + bx * bs + x]);
              }
              cats_h264__cabrestart1478(&c);
              m.cbp = 47;
              m.dc = 7;
              cats_h264__nz_i1378(nz, mw, mh, bx, by, 16);
              st.pcm_blocks++;
            } else {
              cats_h264__cabterm1478(&c, 0);
              cats_h264__cabbin1478(&c, inter ? 18 : 6, (mask & 15) != 0);
              cats_h264__cabbin1478(&c, inter ? 19 : 7, mask >= 16);
              if (mask >= 16)cats_h264__cabbin1478(&c, inter ? 19 : 8, mask >= 32);
              cats_h264__cabbin1478(&c, inter ? 20 : 9, ym >> 1);
              cats_h264__cabbin1478(&c, inter ? 20 : 10, ym & 1);
              cats_h264__cabbin1478(&c, 64 + (a.cm != 0) + (b.cm != 0), cm != 0);
              if (cm) {
                cats_h264__cabbin1478(&c, 67, cm > 1);
                if (cm > 1)cats_h264__cabbin1478(&c, 67, cm > 2);
              }
              cats_h264__cabbin1478(&c, 60, 0);
              m.cbp = (uint8_t)mask;
              cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m, a, b, dc, ac, &ch);
              m.cm = (uint8_t)cm;
              st.intra_blocks++;
            }
          }
          if (m.type != 4)cats_h264__i16mode1380(nz, mw, mh, bx, by);
          if (!ptype && (!local_refs || m.type != 1))cats_h264__mvfill1382(mv, mw * 4, bx * 4, by * 4, 4, 4, v);
          if (!local_refs && wt && m.type < 2 && (cats_h264__weight_active1486(wt, 0) || cats_h264__weight_active1486(wt, 1) || cats_h264__weight_active1486(wt, 2))) {
            ws.weighted_inter_blocks++;
            ws.weighted_partition_blocks += ptype != 0;
            for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
                cats_h264__mv1373 q = mv[(size_t)(by * 4 + y) * mw * 4 + bx * 4 + x];
                ws.weighted_fractional_4x4 += (q.x % 8 || q.y % 8);
              }
          }
          if (local_refs && wt && m.type < 2) {
            unsigned any = 0;
            for (unsigned yy = 0; yy < 4; yy++)for (unsigned xx = 0; xx < 4; xx++) {
                cats_h264__mv1373 q = mv[(size_t)(by * 4 + yy) * mw * 4 + bx * 4 + xx];
                const cats_h264__weight1486 *weight = wt + q.ref;
                if (cats_h264__weight_active1486(weight, 0) || cats_h264__weight_active1486(weight, 1) || cats_h264__weight_active1486(weight, 2)) {
                  any = 1;
                  ws.weighted_fractional_4x4 += (q.x % 8 || q.y % 8);
                }
              }
            ws.weighted_inter_blocks += any;
            ws.weighted_partition_blocks += any && ptype != 0;
          }
          mb[at] = m;
          unsigned e = cats_h264__caberror1478(rec, cur, w, h, bx, by);
          if (e > error) {
            rc = -3;
            goto done;
          }
          if (!deblock && e > st.max_sample_error)st.max_sample_error = e;
          cats_h264__cabterm1478(&c, at + 1 == blocks);
          if (bw.bad)goto done;
        }
      if (deblock) {
        cats_h264__cab_deblock1485(rec, fw, fh, mw, mh, mv, NULL, nz, mb, sizeof(*mb), qp, 0, 0);
        unsigned e = cats_h264__frame_error1383(cur, rec, w, h, fw, fh);
        if (e > error) {
          rc = -3;
          goto done;
        }
        if (e > st.max_sample_error)st.max_sample_error = e;
      }
      /* H.264 7.4.2.10 CABAC bin-count bound; cabac_zero_word as needed. */
      while (c.bins > 32 * (bw.pos / 8) / 3 + full * 8 / 32) {
        cats_h264__put(&bw, 16, 0);
        if (bw.bad)goto done;
      }
      size_t n = 0;
      if (cats_h264__nal(nal, nalcap, &n, inter ? 1 : 5, rb, bw.pos / 8))goto done;
      st.cabac_bins += c.bins;
      if (inter)st.p_frames++;
      else st.idr_frames++;
      if (refs > 1) {
        if (inter && !local_refs && !main_b)trials++;
        if (!bestn || n < bestn) {
          bestn = n;
          bestdist = dist;
          chosen = st;
          chosenw = ws;
          memcpy(bestrec, rec, full);
          memcpy(bestnal, nal, n);
        }
      } else bestn = n;
    }
    if (refs > 1) {
      st = chosen;
      ws = chosenw;
      memcpy(rec, bestrec, full);
      memcpy(nal, bestnal, bestn);
      memcpy(history + (size_t)(fn % refs)*full, rec, full);
      hpoc[fn % refs] = (unsigned)(2 * (anchor % gop));
      if (inter && !local_refs && !main_b)hist_counts[bestdist - 1]++;
    } else if (inter && !local_refs) {
      hist_counts[0]++;
      trials++;
    }
    if (sse) {
      size_t vy = (size_t)w * h, fy = (size_t)fw * fh;
      for (unsigned z = 0; z < 3; z++) {
        unsigned cw = z ? w / 2 : w, ch = z ? h / 2 : h, sw = z ? fw / 2 : fw;
        size_t so = z ? vy + (z - 1) * vy / 4 : 0, ro = z ? fy + (z - 1) * fy / 4 : 0;
        for (unsigned y = 0; y < ch; y++)for (unsigned x = 0; x < cw; x++) {
            int d = (int)cur[so + (size_t)y * cw + x] - (int)rec[ro + (size_t)y * sw + x];
            sum_sse += (uint64_t)(d * d);
          }
      }
    }
    if (cats_h264__append1373(&out, &used, &cap, nal, bestn, maximum_bytes))goto done;
    if (bframes && inter) {
      static const uint8_t aud_b[6] = {0, 0, 0, 1, 9, 0x50};
      for (size_t k = f; k < anchor; k++) {
        size_t bn = 0, multi_counts[3] = {0, 0, 0}, multi1_counts[4] = {0, 0, 0, 0}, best_btx[3] = {0, 0, 0};
        unsigned chosen1 = 1, bd = 1, limit = refs > 1 ? (fn < refs - 1 ? fn : refs - 1) : 1;
        cats_h264_cabac_b_stats_v1481 chosen = bs;
        for (unsigned dist = 1; dist <= limit; dist++) {
          const uint8_t *past = dist == 1 ? prev : history + (size_t)((fn - dist) % refs) * full;
          unsigned pp = dist == 1 ? (unsigned)(2 * (f % gop) -2) : hpoc[(fn - dist) % refs];
          unsigned tb = (unsigned)(2 * (k % gop)) - pp, td = (unsigned)(2 * (anchor % gop)) - pp;
          if (refs > 1)trials++;
          for (unsigned spatial = 1;; spatial--) {
            cats_h264_cabac_b_stats_v1481 trial = bs;
            cats_h264__bits bwb = {rb, rbcap, 0, 0};
            size_t bt[3] = {0, 0, 0};
            unsigned bqp = frame_qp ? frame_qp[k] : qp;
            int e = cats_h264__cab_bslice1523(&bwb, NULL, input + k * frame_stride, past, rec, mv, brec, w, h, (fn + 1) & 15, (unsigned)(2 * (k % gop)), tb, td, radius, error, bqp, spatial, deblock ? 3u : enable_i4 >= 5 ? 2u : enable_i4 >= 4, &trial, bweight, dist, NULL, 1, NULL, 0, NULL, 1, NULL, 0, 0, NULL, NULL, 0, high, high ? bt : NULL);
            if (e) {
              if (deblock && e == -3) {
                if (spatial && dist == 1 && !local_refs)continue;
                break;
              }
              rc = e;
              goto done;
            }
            size_t tn = 0;
            if (cats_h264__nal(alt, nalcap, &tn, 1, rb, bwb.pos / 8))goto done;
            if (!bn || tn < bn) {
              bn = tn;
              bd = dist;
              memcpy(nal, alt, tn);
              chosen = trial;
              memcpy(best_btx, bt, sizeof(bt));
            }
            if (!spatial || dist > 1 || local_refs)break;
          }
        }
        if (local_refs && b_multi && limit > 1 && (!bweight || local_refs >= 3)) {
          /* The future anchor is already inserted into the DPB; retain only
           * earlier anchors in L0. Try every active depth 2..limit, no reordering. */
          const uint8_t *past_list[3] = {prev, NULL, NULL};
          unsigned past_pocs[3] = {(unsigned)(2 * (f % gop) -2), 0, 0};
          for (unsigned k1 = 1; k1 < limit; k1++) {
            past_list[k1] = history + (size_t)((fn - 1 - k1) % refs) * full;
            past_pocs[k1] = hpoc[(fn - 1 - k1) % refs];
          }
          for (unsigned active = 2; active <= limit; active++)for (unsigned parts = bweight ? 1u : 0u; parts <= (local_refs>=6 ? 4 : local_refs >= 3 ? local_refs - 2 : 0); parts++) {
              unsigned spatial = parts != 4, part_mode = spatial ? parts : 3;
              cats_h264_cabac_b_stats_v1481 trial = bs;
              cats_h264__bits bwb = {rb, rbcap, 0, 0};
              size_t lc[3];
              trials++;
              int e = cats_h264__cab_bslice1493(&bwb, NULL, input + k * frame_stride, prev, rec, mv, brec, w, h, (fn + 1) & 15, (unsigned)(2 * (k % gop)), (unsigned)(2 * (k % gop) -2 * (f % gop) +2), (unsigned)(2 * (anchor % gop) -2 * (f % gop) +2), radius, error, qp, spatial, deblock ? 3u : 2u, &trial, bweight, 1, past_list, active, lc, part_mode, past_pocs);
              if (e) {
                if (deblock && e == -3)continue;
                rc = e;
                goto done;
              }
              size_t tn = 0;
              if (cats_h264__nal(alt, nalcap, &tn, 1, rb, bwb.pos / 8))goto done;
              if (!bn || tn < bn) {
                bn = tn;
                bd = 0;
                memcpy(nal, alt, tn);
                chosen = trial;
                memcpy(multi_counts, lc, sizeof(lc));
              }
            }
          if (local_refs == 7)for (unsigned active = 2; active <= limit; active++)for (unsigned active1 = 2; active1 <= active + 1; active1++)for (unsigned identity = 0; identity <= (bweight == 1); identity++)for (unsigned dmode = 0; dmode < 3; dmode++) {
                    cats_h264_cabac_b_stats_v1481 trial = bs;
                    cats_h264__bits bwb = {rb, rbcap, 0, 0};
                    size_t lc[3], lc1[4];
                    trials++;
                    int e = cats_h264__cab_bslice1497(&bwb, NULL, input + k * frame_stride, prev, rec, mv, brec, w, h, (fn + 1) & 15, (unsigned)(2 * (k % gop)), (unsigned)(2 * (k % gop) -2 * (f % gop) +2), (unsigned)(2 * (anchor % gop) -2 * (f % gop) +2), radius, error, qp, dmode != 2, deblock ? 3u : 2u, &trial, bweight, 1, past_list, active, lc, dmode ? 3 : 1, past_pocs, active1, lc1, identity);
                    if (e) {
                      if (deblock && e == -3)continue;
                      rc = e;
                      goto done;
                    }
                    size_t tn = 0;
                    if (cats_h264__nal(alt, nalcap, &tn, 1, rb, bwb.pos / 8))goto done;
                    if (!bn || tn < bn) {
                      bn = tn;
                      bd = 0;
                      chosen1 = active1;
                      memcpy(nal, alt, tn);
                      chosen = trial;
                      memcpy(multi_counts, lc, sizeof(lc));
                      memcpy(multi1_counts, lc1, sizeof(lc1));
                    }
                  }
        }
        if (local_refs == 7 && chosen1 > 1) {
          b_multi[4]++;
          for (unsigned j = 0; j < 4; j++)b_multi[5 + j] += multi1_counts[j];
        }
        if (!bn) {
          rc = -3;
          goto done;
        }
        if (high)for (unsigned q = 0; q < 3; q++)tx[11 + q] += best_btx[q];
        if (refs > 1) {
          if (!bd) {
            b_multi[0]++;
            for (unsigned k1 = 0; k1 < 3; k1++)b_multi[k1 + 1] += multi_counts[k1];
          } else if (bcounts)bcounts[bd - 1]++;
          else hist_counts[bd - 1]++;
        }
        bs = chosen;
        nal[4] = 1;
        if (cats_h264__append1373(&out, &used, &cap, aud_b, 6, maximum_bytes) || cats_h264__append1373(&out, &used, &cap, nal, bn, maximum_bytes))goto done;
      }
      f = anchor;
    }
    uint8_t *sw = prev;
    prev = rec;
    rec = sw;
  }
  *output = out;
  out = NULL;
  *size = used;
  if (stats) * stats = st;
  if (wstats) {
    ws.coding = st;
    *wstats = ws;
  }
  if (bstats) {
    bs.anchors = st;
    if (st.max_sample_error > bs.max_sample_error)bs.max_sample_error = st.max_sample_error;
    *bstats = bs;
  }
  if (ref_counts)memcpy(ref_counts, hist_counts, sizeof(hist_counts));
  if (ref_trials) * ref_trials = trials;
  if (mixed_blocks) * mixed_blocks = mixed;
  if (txstats)memcpy(txstats, tx, (high && main_b ? 14u : (high == 3 || (high && local_refs)) ? 11u : 5u) * sizeof(*txstats));
  if (sse) * sse = sum_sse;
  rc = 0;
done: free(history);
  free(bestrec);
  free(bestnal);
  free(out);
  free(rb);
  free(nal);
  free(prev);
  free(rec);
  free(nz);
  free(mb);
  free(mv);
  free(brec);
  free(alt);
  return rc;
}
static inline int cats_h264__encode_cabac1499(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4, unsigned bframes, unsigned main_b, cats_h264_cabac_b_stats_v1481 *bstats, cats_h264_weight_stats_v1486 *wstats, unsigned refs, size_t *ref_counts, size_t *ref_trials, unsigned local_refs, size_t *mixed_blocks, size_t *bcounts, size_t *b_multi, unsigned high, size_t *txstats)
{
  return cats_h264__encode_cabac1501(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, enable_i4, bframes, main_b, bstats, wstats, refs, ref_counts, ref_trials, local_refs, mixed_blocks, bcounts, b_multi, high, txstats, NULL, 0, NULL);
}
static inline int cats_h264__encode_cabac1492(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4, unsigned bframes, unsigned main_b, cats_h264_cabac_b_stats_v1481 *bstats, cats_h264_weight_stats_v1486 *wstats, unsigned refs, size_t *ref_counts, size_t *ref_trials, unsigned local_refs, size_t *mixed_blocks, size_t *bcounts, size_t *b_multi)
{
  return cats_h264__encode_cabac1499(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, enable_i4, bframes, main_b, bstats, wstats, refs, ref_counts, ref_trials, local_refs, mixed_blocks, bcounts, b_multi, 0, NULL);
}
static inline int cats_h264__encode_cabac1490(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4, unsigned bframes, unsigned main_b, cats_h264_cabac_b_stats_v1481 *bstats, cats_h264_weight_stats_v1486 *wstats, unsigned refs, size_t *ref_counts, size_t *ref_trials, unsigned local_refs, size_t *mixed_blocks)
{
  return cats_h264__encode_cabac1492(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, enable_i4, bframes, main_b, bstats, wstats, refs, ref_counts, ref_trials, local_refs, mixed_blocks, NULL, NULL);
}
static inline int cats_h264__encode_cabac1489(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4, unsigned bframes, unsigned main_b, cats_h264_cabac_b_stats_v1481 *bstats, cats_h264_weight_stats_v1486 *wstats, unsigned refs, size_t *ref_counts, size_t *ref_trials)
{
  return cats_h264__encode_cabac1490(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, enable_i4, bframes, main_b, bstats, wstats, refs, ref_counts, ref_trials, 0, NULL);
}
static inline int cats_h264__encode_cabac1486(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4, unsigned bframes, unsigned main_b, cats_h264_cabac_b_stats_v1481 *bstats, cats_h264_weight_stats_v1486 *wstats)
{
  return cats_h264__encode_cabac1489(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, enable_i4, bframes, main_b, bstats, wstats, 1, NULL, NULL);
}
static inline int cats_h264__encode_cabac1481(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4, unsigned bframes, unsigned main_b, cats_h264_cabac_b_stats_v1481 *bstats)
{
  return cats_h264__encode_cabac1486(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, enable_i4, bframes, main_b, bstats, NULL);
}

static inline int cats_h264__encode_cabac1479(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats, unsigned enable_i4)
{
  return cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, enable_i4, 0, 0, NULL);
}
static inline int cats_h264_encode_video_cabac_b_v1481(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  return cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, NULL, 2, bframes, 1, stats);
}
static inline int cats_h264_encode_video_cabac_v1478(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats)
{
  return cats_h264__encode_cabac1479(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, 0);
}
static inline int cats_h264_encode_video_cabac_v1479(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats)
{
  return cats_h264__encode_cabac1479(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, 1);
}

/* Matching bounded native decoder for the generated CABAC I/P subset. */
static inline int cats_h264__cab_unescape1478(const uint8_t *p, size_t n, uint8_t *rb, size_t *len)
{
  unsigned z = 0;
  *len = 0;
  for (size_t i = 0; i < n; i++) {
    unsigned v = p[i];
    if (z == 2) {
      if (v == 3) {
        if (i + 1 >= n || p[i + 1] > 3)return -1;
        z = 0;
        continue;
      }
      if (v <= 2)return -1;
    }
    rb[(*len)++] = (uint8_t)v;
    z = v == 0 ? z + 1 : 0;
  }
  return *len ? 0 : -1;
}
static inline int cats_h264__cab_dims1499(const uint8_t *rb, size_t n, unsigned *w, unsigned *h, unsigned main_b, unsigned *refs, unsigned high)
{
  cats_h264__reader b = {rb, n, 0, 0};
  if (cats_h264__get(&b, 8) != (high ? 100u : 77u) || cats_h264__get(&b, 8) != (high ? 0u : main_b ? 0u : 64u) || cats_h264__get(&b, 8) != 52 || cats_h264__read_ue(&b) || (high && (cats_h264__read_ue(&b) != 1 || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__get(&b, 2))) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) != (main_b ? 0u : 2u) || (main_b && cats_h264__read_ue(&b) != 2))return -1;
  unsigned nr = cats_h264__read_ue(&b);
  if (!nr || nr > 4 || (main_b && nr < 2) || cats_h264__get(&b, 1))return -1;
  unsigned mw = cats_h264__read_ue(&b) +1, mh = cats_h264__read_ue(&b) +1, cx = 0, cy = 0;
  if (b.bad || !mw || !mh || mw > 240 || mh > 135 || cats_h264__get(&b, 2) != 3)return -1;
  if (cats_h264__get(&b, 1)) {
    if (cats_h264__read_ue(&b))return -1;
    cx = cats_h264__read_ue(&b);
    if (cats_h264__read_ue(&b))return -1;
    cy = cats_h264__read_ue(&b);
  }
  if (cx > 7 || cy > 7 || cats_h264__get(&b, 1) || !cats_h264__trailing(&b))return -1;
  *w = mw * 16 - 2 * cx;
  *h = mh * 16 - 2 * cy;
  *refs = nr;
  return 0;
}
static inline int cats_h264__cab_dims1489(const uint8_t *rb, size_t n, unsigned *w, unsigned *h, unsigned main_b, unsigned *refs)
{
  return cats_h264__cab_dims1499(rb, n, w, h, main_b, refs, 0);
}
static inline int cats_h264__cab_dims1481(const uint8_t *rb, size_t n, unsigned *w, unsigned *h, unsigned main_b)
{
  unsigned refs = 0;
  return cats_h264__cab_dims1489(rb, n, w, h, main_b, &refs) || refs != (main_b ? 2u : 1u) ? -1 : 0;
}
static inline int cats_h264__cab_slice1499(const uint8_t *rb, size_t n, unsigned inter, unsigned fn, unsigned id, const uint8_t *prev, uint8_t *rec, unsigned w, unsigned h, uint8_t *nz, cats_h264__cabmb1478 *mb, cats_h264__mv1373 *mv, unsigned main_b, unsigned poc, unsigned weighted, unsigned dist, const uint8_t *const *list, unsigned active, unsigned high)
{
  cats_h264__reader r = {rb, n, 0, 0};
  cats_h264__cab1478 c;
  memset(&c, 0, sizeof(c));
  c.r = &r;
  if (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) != (inter ? 0u : 2u) || cats_h264__read_ue(&r) || cats_h264__get(&r, 4) != fn)return -1;
  cats_h264__weight1486 weights, list_weights[4];
  const cats_h264__weight1486 *wt = NULL;
  if (inter) {
    if ((main_b && cats_h264__get(&r, 6) != poc) || cats_h264__get(&r, 1) != (active > 1))return -1;
    if (active > 1 && cats_h264__read_ue(&r) != active - 1)return -1;
    if (cats_h264__get(&r, 1) != (dist > 1))return -1;
    if (dist > 1 && (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) != dist - 1 || cats_h264__read_ue(&r) != 3))return -1;
    if (weighted) {
      if (active > 1) {
        unsigned yd = cats_h264__read_ue(&r), cd = cats_h264__read_ue(&r);
        if (r.bad || yd > 7 || cd > 7)return -1;
        for (unsigned k = 0; k < active; k++) {
          list_weights[k].denom[0] = yd;
          list_weights[k].denom[1] = list_weights[k].denom[2] = cd;
          if (cats_h264__weight_list_read1487(&r, &list_weights[k]))return -1;
        }
        wt = list_weights;
      } else {
        if (cats_h264__weight_read1486(&r, &weights))return -1;
        wt = &weights;
      }
    }
    if (cats_h264__get(&r, 1) || cats_h264__read_ue(&r))return -1;
  } else {
    unsigned picid = cats_h264__read_ue(&r);/* High IDR can begin an independently decoded fragment with any legal id. */if ((high ? picid > 65535u : picid != id) || (main_b && cats_h264__get(&r, 6)) || cats_h264__get(&r, 2))return -1;
  }
  unsigned deblock = 0;
  int offa = 0, offb = 0;
  int delta_qp = cats_h264__read_se1374(&r);
  if (delta_qp < -26 || delta_qp > 25 || cats_h264__cab_filter_header1485(&r, &deblock, &offa, &offb) || r.bad)return -1;
  int qi = delta_qp + 26;
  while (r.pos & 7)if (!cats_h264__get(&r, 1))return -1;
  unsigned qp = (unsigned)qi, mw = (w + 15) / 16, mh = (h + 15) / 16, fw = mw * 16, fh = mh * 16;
  size_t blocks = (size_t)mw * mh;
  memset(nz, 0, blocks * 40);
  cats_h264__mvreset1382(mv, blocks * 16);
  cats_h264__cabinit1478(&c, inter, qp);
  if (high)cats_h264__tx8init1499(&c, inter, qp);
  cats_h264__cabrestart1478(&c);
  for (unsigned by = 0; by < mh; by++)for (unsigned bx = 0; bx < mw; bx++) {
      size_t at = (size_t)by * mw + bx;
      cats_h264__cabmb1478 zero = {0, 0, 0, 0, 0, 0, {0}, {0}}, a = bx ? mb[at - 1] : zero, b = by ? mb[at - mw] : zero, m = zero;
      cats_h264__mv1373 v = {0, 0, -1};
      unsigned ptype = 0, txallowed = 1;
      if (r.bad)return -1;
      if (inter && cats_h264__cabbin1478(&c, 11 + (bx && a.type != 0) + (by && b.type != 0), 0)) {
        v = cats_h264__mvp1382(mv, mw * 4, bx * 4, by * 4, 4, 4, 1);
        cats_h264__pred_block1374_w1486(rec, prev, fw, fh, bx, by, v, wt);
      } else if (inter && !cats_h264__cabbin1478(&c, 14, 0)) {
        ptype = cats_h264__cab_ptype1482(&c, 0);
        m.type = 1;
        if (active > 1) {
          unsigned sub[4] = {0, 0, 0, 0};
          if (cats_h264__cab_parts1490(&c, &m, &a, &b, mv, rec, list, active, wt, fw, fh, bx, by, ptype, sub, NULL))return -1;
          txallowed = cats_h264__tx8allowed1499(ptype, sub);
        } else if (ptype) {
          unsigned sub[4] = {0, 0, 0, 0};
          if (cats_h264__cab_parts1482_w1486(&c, &m, &a, &b, mv, rec, prev, fw, fh, bx, by, ptype, sub, NULL, wt))return -1;
          txallowed = cats_h264__tx8allowed1499(ptype, sub);
        } else {
          v = cats_h264__mvp1382(mv, mw * 4, bx * 4, by * 4, 4, 4, 0);
          int dx = cats_h264__cabmvd1478(&c, 40, a.mx[3] + b.mx[12], 0), dy = cats_h264__cabmvd1478(&c, 47, a.my[3] + b.my[12], 0);
          if (r.bad || abs(dx) > 256 || abs(dy) > 256)return -1;
          v.x += dx;
          v.y += dy;
          if (abs(v.x) > 128 || abs(v.y) > 128)return -1;
          m.dx = (uint16_t)abs(dx);
          m.dy = (uint16_t)abs(dy);
          cats_h264__part1382 q = {0, 0, 4, 4};
          cats_h264__cab_mvdstore1482(&m, q, dx, dy);
          cats_h264__pred_block1374_w1486(rec, prev, fw, fh, bx, by, v, wt);
        }
        m.cbp = (uint8_t)cats_h264__cabcbp1478(&c, bx ? a.cbp : 15, by ? b.cbp : 15, 0);
        if (high && txallowed && (m.cbp & 15) && cats_h264__cabbin1478(&c, 399 + ((a.dc & 8) != 0) + ((b.dc & 8) != 0), 0))m.dc = 8;
        if (m.cbp) {
          if (cats_h264__cabbin1478(&c, 60, 0))return -1;
          int dc[16] = {0}, ac[256] = {0};
          cats_h264__chroma1376 ch;
          memset(&ch, 0, sizeof(ch));
          cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m, a, b, dc, ac, &ch);
          if (r.bad)return -1;
          if (m.dc & 8) {
            if (cats_h264__tx8add1499(rec, fw, bx, by, ac, qp))return -1;
          } else {
            for (unsigned i = 0; i < 16; i++)if (!cats_h264__safe1377(ac + i * 16, qp))return -1;
            cats_h264__add_mb1377(rec, fw, bx, by, ac, qp);
          }
          if (cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))return -1;
        }
      } else {
        if (!cats_h264__cabbin1478(&c, inter ? 17 : 3 + (bx && a.type != 4) + (by && b.type != 4), 0)) {
          m.type = 4;
          if (high && cats_h264__cabbin1478(&c, 399 + ((a.dc & 8) != 0) + ((b.dc & 8) != 0), 0)) {
            if (cats_h264__cab_read_i81500(&c, rec, nz, mw, mh, bx, by, qp, &m, a, b))return -1;
          } else if (cats_h264__cab_read_i41479(&c, rec, nz, mw, mh, bx, by, qp, &m, a, b))return -1;
        } else if (cats_h264__cabterm1478(&c, 0)) {
          m.type = 3;
          m.cbp = 47;
          m.dc = 7;
          cats_h264__nz_i1378(nz, mw, mh, bx, by, 16);
          r.pos = (r.pos + 7) & ~(size_t)7;
          if (r.pos / 8 > r.n || r.n - r.pos / 8 < 384)return -1;
          for (unsigned z = 0; z < 3; z++) {
            unsigned bs = z ? 8 : 16, sw = fw / (z ? 2 : 1);
            size_t off = z ? (size_t)fw * fh + (z - 1) * (size_t)fw * fh / 4 : 0;
            for (unsigned y = 0; y < bs; y++)for (unsigned x = 0; x < bs; x++)rec[off + (size_t)(by * bs + y) * sw + bx * bs + x] = (uint8_t)cats_h264__get(&r, 8);
          }
          cats_h264__cabrestart1478(&c);
        } else {
          m.type = 2;
          m.cbp = (uint8_t)(cats_h264__cabbin1478(&c, inter ? 18 : 6, 0) ? 15 : 0);
          if (cats_h264__cabbin1478(&c, inter ? 19 : 7, 0))m.cbp |= (uint8_t)((1 + cats_h264__cabbin1478(&c, inter ? 19 : 8, 0)) * 16);
          unsigned ym = 2 * cats_h264__cabbin1478(&c, inter ? 20 : 9, 0);
          ym += cats_h264__cabbin1478(&c, inter ? 20 : 10, 0);
          unsigned cm = 0;
          if (cats_h264__cabbin1478(&c, 64 + (a.cm != 0) + (b.cm != 0), 0)) {
            cm = 1;
            if (cats_h264__cabbin1478(&c, 67, 0)) {
              cm = 2;
              cm += cats_h264__cabbin1478(&c, 67, 0);
            }
          }
          m.cm = (uint8_t)cm;
          if (cats_h264__cabbin1478(&c, 60, 0))return -1;
          int dc[16] = {0}, ac[256] = {0};
          cats_h264__chroma1376 ch;
          memset(&ch, 0, sizeof(ch));
          cats_h264__cabres1478(&c, nz, mw, mh, bx, by, &m, a, b, dc, ac, &ch);
          if (r.bad || !cats_h264__i16pred1380(rec, fw, fh, bx, by, ym) || cats_h264__i16add1380(rec, fw, bx, by, dc, ac, qp) || !cats_h264__cpred1379(rec, fw, fh, bx, by, cm) || cats_h264__add_chroma1377(rec, fw, fh, bx, by, &ch, cats_h264__qpc1377(qp)))return -1;
        }
      }
      if (m.type != 4)cats_h264__i16mode1380(nz, mw, mh, bx, by);
      if (!ptype && (active <= 1 || m.type != 1))cats_h264__mvfill1382(mv, mw * 4, bx * 4, by * 4, 4, 4, v);
      mb[at] = m;
      if (cats_h264__cabterm1478(&c, 0) != (at + 1 == blocks) || r.bad)return -1;
    }
  /* The arithmetic engine may have already read the stop bit; after the
   * containing byte only zero-word padding is permitted. */
  size_t end = (r.pos + 7) / 8;
  for (size_t i = end; i < n; i++)if (rb[i])return -1;
  if (deblock)cats_h264__cab_deblock1485(rec, fw, fh, mw, mh, mv, NULL, nz, mb, sizeof(*mb), qp, offa, offb);
  return 0;
}
static inline int cats_h264__cab_slice1490(const uint8_t *rb, size_t n, unsigned inter, unsigned fn, unsigned id, const uint8_t *prev, uint8_t *rec, unsigned w, unsigned h, uint8_t *nz, cats_h264__cabmb1478 *mb, cats_h264__mv1373 *mv, unsigned main_b, unsigned poc, unsigned weighted, unsigned dist, const uint8_t *const *list, unsigned active)
{
  return cats_h264__cab_slice1499(rb, n, inter, fn, id, prev, rec, w, h, nz, mb, mv, main_b, poc, weighted, dist, list, active, 0);
}
static inline int cats_h264__cab_slice1489(const uint8_t *rb, size_t n, unsigned inter, unsigned fn, unsigned id, const uint8_t *prev, uint8_t *rec, unsigned w, unsigned h, uint8_t *nz, cats_h264__cabmb1478 *mb, cats_h264__mv1373 *mv, unsigned main_b, unsigned poc, unsigned weighted, unsigned dist)
{
  return cats_h264__cab_slice1490(rb, n, inter, fn, id, prev, rec, w, h, nz, mb, mv, main_b, poc, weighted, dist, NULL, 1);
}
static inline int cats_h264__cab_slice1481_w1486(const uint8_t *rb, size_t n, unsigned inter, unsigned fn, unsigned id, const uint8_t *prev, uint8_t *rec, unsigned w, unsigned h, uint8_t *nz, cats_h264__cabmb1478 *mb, cats_h264__mv1373 *mv, unsigned main_b, unsigned poc, unsigned weighted)
{
  return cats_h264__cab_slice1489(rb, n, inter, fn, id, prev, rec, w, h, nz, mb, mv, main_b, poc, weighted, 1);
}
static inline int cats_h264__cab_slice1481(const uint8_t *rb, size_t n, unsigned inter, unsigned fn, unsigned id, const uint8_t *prev, uint8_t *rec, unsigned w, unsigned h, uint8_t *nz, cats_h264__cabmb1478 *mb, cats_h264__mv1373 *mv, unsigned main_b, unsigned poc)
{
  return cats_h264__cab_slice1481_w1486(rb, n, inter, fn, id, prev, rec, w, h, nz, mb, mv, main_b, poc, 0);
}
/* Decode the exact generated CABAC POC-0 subset, reorder non-reference B
 * pictures before their future anchor, and reject missing/duplicate POCs. */
static inline int cats_h264_decode_video_cabac_b_v1481(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !input_bytes || !output || !size || !width || !height || !frames)return -1;
  uint8_t *out = NULL,*rb = NULL,*r0 = NULL,*r1 = NULL,*rec = NULL,*nz = NULL,*visible = NULL,*history = NULL;
  cats_h264__cabmb1478 *mb = NULL;
  cats_h264__mv1373 *col = NULL;
  size_t off = 0, used = 0, cap = 0, total = 0, ids = 0, fb = 0, blocks = 0;
  unsigned w = 0, h = 0, fw = 0, fh = 0, fn = 0, poc0 = 0, poc1 = 0, next = 0, pending = 0, bweight = 0, pweight = 0, refs = 0, high = 0, hpoc[4] = {0, 0, 0, 0};
  int rc = -1;
  while (off < input_bytes) {
    if (max_frames && total >= max_frames) {
      rc = -2;
      goto done;
    }
    if (input_bytes - off < 6 || cats_h264__start(input + off, input_bytes - off) != 4 || input[off + 4] != 9)goto done;
    unsigned aud = input[off + 5];
    if (aud != 0x10 && aud != 0x30 && aud != 0x50)goto done;
    off += 6;
    if (aud != 0x50 && pending) {
      if (next != poc1)goto done;
      if (cats_h264__append_visible1473(&out, &used, &cap, r1, w, h, fw, fh, visible, max_output_bytes)) {
        rc = -2;
        goto done;
      }
      uint8_t *sw = r0;
      r0 = r1;
      r1 = sw;
      poc0 = poc1;
      pending = 0;
    }
    if (aud == 0x10) {
      size_t begin = off;
      unsigned ww = 0, hh = 0, nr = 0, hp = 0;
      for (unsigned k = 0; k < 2; k++) {
        if (input_bytes - off < 6 || cats_h264__start(input + off, input_bytes - off) != 4 || input[off + 4] != (k ? 0x68 : 0x67))goto done;
        size_t start = off + 5, end = cats_h264__nal_end1374(input, input_bytes, start), len = 0;
        uint8_t tmp[128];
        if (end - start > sizeof(tmp) || cats_h264__cab_unescape1478(input + start, end - start, tmp, &len))goto done;
        if (!k) {
          hp = tmp[0] == 100;
          if (cats_h264__cab_dims1499(tmp, len, &ww, &hh, 1, &nr, hp))goto done;
        }
        off = end;
      }
      uint8_t hdr[256];
      size_t hn = 0;
      unsigned bm = 0;
      for (; bm < 6; bm++) {
        unsigned code = bm < 3 ? (bm ? bm + 1 : 0) : (bm == 3 ? 1 : bm);
        hn = 0;
        if (!cats_h264__cab_param1499(ww, hh, hdr, sizeof(hdr), &hn, 1, code, nr, hp) && hn == off - begin && !memcmp(hdr, input + begin, hn))break;
      }
      if (bm == 6 || (total && (bm % 3 != bweight || bm / 3 != pweight || nr != refs || hp != high)))goto done;
      bweight = bm % 3;
      pweight = bm / 3;
      refs = nr;
      high = hp;
      if (total && (ww != w || hh != h))goto done;
      if (!total) {
        w = ww;
        h = hh;
        fw = (w + 15) & ~15u;
        fh = (h + 15) & ~15u;
        blocks = (size_t)(fw / 16) * (fh / 16);
        fb = (size_t)w * h * 3 / 2;
        r0 = (uint8_t*)malloc(blocks * 384);
        r1 = (uint8_t*)malloc(blocks * 384);
        rec = (uint8_t*)malloc(blocks * 384);
        nz = (uint8_t*)malloc(blocks * 40);
        visible = (uint8_t*)malloc(fb);
        mb = (cats_h264__cabmb1478*)malloc(blocks * sizeof(*mb));
        col = (cats_h264__mv1373*)malloc(blocks * 16 * sizeof(*col));
        if (refs >= 2)history = (uint8_t *)malloc(blocks * 384 * refs);
        if (!r0 || !r1 || !rec || !nz || !visible || !mb || !col || (refs >= 2 && !history)) {
          rc = -2;
          goto done;
        }
      }
      ids++;
      fn = poc0 = 0;
    } else if (!ids)goto done;
    if (max_output_bytes && (fb > max_output_bytes - used || (aud == 0x50 && fb > max_output_bytes - used - fb))) {
      rc = -2;
      goto done;
    }
    if (input_bytes - off < 6 || cats_h264__start(input + off, input_bytes - off) != 4 || input[off + 4] != (aud == 0x10 ? 0x65 : aud == 0x30 ? 0x61 : 0x01))goto done;
    size_t start = off + 5, end = cats_h264__nal_end1374(input, input_bytes, start), len = 0;
    if (end <= start || end - start > blocks * 1536 + 320)goto done;
    rb = (uint8_t*)malloc(end - start);
    if (!rb) {
      rc = -2;
      goto done;
    }
    if (cats_h264__cab_unescape1478(input + start, end - start, rb, &len))goto done;
    if (aud == 0x10) {
      if (cats_h264__cab_slice1499(rb, len, 0, 0, (unsigned)((ids - 1) & 1), NULL, r0, w, h, nz, mb, col, 1, 0, 0, 1, NULL, 1, high))goto done;
      if (history) {
        memcpy(history, r0, blocks * 384);
        hpoc[0] = 0;
      }
      if (cats_h264__append_visible1473(&out, &used, &cap, r0, w, h, fw, fh, visible, max_output_bytes)) {
        rc = -2;
        goto done;
      }
    } else if (aud == 0x30) {
      if (fn == 15)goto done;
      fn++;
      cats_h264__reader b = {rb, len, 0, 0};
      if (cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__read_ue(&b) || cats_h264__get(&b, 4) != fn)goto done;
      poc1 = cats_h264__get(&b, 6);
      if (b.bad || (poc1 & 1) || poc1 > 30 || poc1 <= poc0 || poc1 - poc0 > 8)goto done;
      unsigned active = 1;
      const uint8_t *list[4] = {r0, NULL, NULL, NULL};
      if (cats_h264__get(&b, 1)) {
        unsigned count = cats_h264__read_ue(&b);
        if (!count || count >= refs || count >= fn || b.bad || !history)goto done;
        active = count + 1;
        for (unsigned k = 0; k < active; k++)list[k] = history + (size_t)((fn - 1 - k) % refs) * blocks * 384;
      }
      if (cats_h264__cab_slice1499(rb, len, 1, fn, 0, r0, r1, w, h, nz, mb, col, 1, poc1, pweight, 1, list, active, high))goto done;
      if (history) {
        memcpy(history + (size_t)(fn % refs)*blocks * 384, r1, blocks * 384);
        hpoc[fn % refs] = poc1;
      }
      next = poc0 + 2;
      pending = 1;
    } else {
      if (!pending || next >= poc1)goto done;
      cats_h264__reader b = {rb, len, 0, 0}, r = b;
      unsigned dist = 1, pp = poc0, active = 1, active1 = 1;
      const uint8_t *past = r0,*past_list[3] = {r0, NULL, NULL};
      unsigned past_pocs[3] = {poc0, 0, 0};
      if (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) != 1 || cats_h264__read_ue(&r) || cats_h264__get(&r, 4) != ((fn + 1) & 15) || cats_h264__get(&r, 6) != next)goto done;
      unsigned spatial = cats_h264__get(&r, 1);
      if (cats_h264__get(&r, 1)) {
        unsigned count = cats_h264__read_ue(&r), count1 = cats_h264__read_ue(&r);
        if (!count || count >= 3 || count >= refs - 1 || count >= fn || count1 > count + 1 || r.bad || !history)goto done;
        active = count + 1;
        active1 = count1 + 1;
        for (unsigned k = 1; k < active; k++) {
          past_list[k] = history + (size_t)((fn - 1 - k) % refs) * blocks * 384;
          past_pocs[k] = hpoc[(fn - 1 - k) % refs];
        }
      }
      if (cats_h264__get(&r, 1)) {
        if (active > 1 || !spatial || !history || cats_h264__read_ue(&r))goto done;
        dist = cats_h264__read_ue(&r);
        if (dist < 2 || dist >= refs || dist > fn || cats_h264__read_ue(&r) != 3)goto done;
        past = history + (size_t)((fn - dist) % refs) * blocks * 384;
        pp = hpoc[(fn - dist) % refs];
        if (pp >= poc0)goto done;
      }
      if (cats_h264__get(&r, 1) || r.bad)goto done;
      int e = cats_h264__cab_bslice1523(NULL, &b, NULL, past, r1, col, rec, w, h, (fn + 1) & 15, next, next - pp, poc1 - pp, 0, 0, 0, 0, 0, NULL, bweight, dist, past_list, active, NULL, 1, past_pocs, active1, NULL, 0, 0, NULL, NULL, 0, high, NULL);
      if (e) {
        rc = e;
        goto done;
      }
      if (cats_h264__append_visible1473(&out, &used, &cap, rec, w, h, fw, fh, visible, max_output_bytes)) {
        rc = -2;
        goto done;
      }
      next += 2;
    }
    free(rb);
    rb = NULL;
    off = end;
    total++;
  }
  if (pending) {
    if (next != poc1)goto done;
    if (cats_h264__append_visible1473(&out, &used, &cap, r1, w, h, fw, fh, visible, max_output_bytes)) {
      rc = -2;
      goto done;
    }
  }
  if (!total)goto done;
  *output = out;
  out = NULL;
  *size = used;
  *width = w;
  *height = h;
  *frames = total;
  rc = 0;
done: free(history);
  free(out);
  free(rb);
  free(r0);
  free(r1);
  free(rec);
  free(nz);
  free(visible);
  free(mb);
  free(col);
  return rc;
}
static inline int cats_h264_decode_video_cabac_hier_v1498(const uint8_t *, size_t, size_t, size_t, uint8_t **, size_t *, unsigned *, unsigned *, size_t *);
static inline unsigned cats_h264__has_refb1498(const uint8_t *p, size_t n)
{
  for (size_t i = 0; i + 11 < n; i++)if (p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 0 && p[i + 3] == 1 && p[i + 4] == 9 && p[i + 5] == 0x50 && p[i + 6] == 0 && p[i + 7] == 0 && p[i + 8] == 0 && p[i + 9] == 1 && p[i + 10] == 0x61)return 1;
  return 0;
}
static inline int cats_h264_decode_video_cabac_v1478(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !input_bytes || !output || !size || !width || !height || !frames)return -1;
  if (cats_h264__has_refb1498(input, input_bytes))return cats_h264_decode_video_cabac_hier_v1498(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
  /* Generated POC-0 CABAC carries Main profile constraint byte 0. */
  if (input_bytes >= 13 && cats_h264__start(input, input_bytes) == 4 && input[4] == 9 && input[5] == 0x10 && cats_h264__start(input + 6, input_bytes - 6) == 4 && input[10] == 0x67 && input[11] == 77 && input[12] == 0)return cats_h264_decode_video_cabac_b_v1481(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
  if (input_bytes >= 13 && cats_h264__start(input, input_bytes) == 4 && input[4] == 9 && input[5] == 0x10 && cats_h264__start(input + 6, input_bytes - 6) == 4 && input[10] == 0x67 && input[11] == 100) {
    size_t end = cats_h264__nal_end1374(input, input_bytes, 11);
    uint8_t rb[128];
    size_t n = 0;
    unsigned w = 0, h = 0, refs = 0;
    if (end > 11 && end - 11 <= sizeof(rb) && !cats_h264__cab_unescape1478(input + 11, end - 11, rb, &n) && !cats_h264__cab_dims1499(rb, n, &w, &h, 1, &refs, 1))return cats_h264_decode_video_cabac_b_v1481(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
  }
  uint8_t *out = NULL,*rb = NULL,*prev = NULL,*rec = NULL,*nz = NULL,*history = NULL;
  cats_h264__cabmb1478 *mb = NULL;
  cats_h264__mv1373 *mv = NULL;
  size_t off = 0, used = 0, cap = 0, total = 0, ids = 0;
  unsigned w = 0, h = 0, fn = 0, weighted = 0, refs = 0, high = 0;
  int rc = -1;
  while (off < input_bytes) {
    unsigned sc = cats_h264__start(input + off, input_bytes - off);
    if (sc != 4 || input_bytes - off < 6 || input[off + 4] != 9 || (input[off + 5] != 0x10 && input[off + 5] != 0x30))goto done;
    unsigned inter = input[off + 5] == 0x30;
    off += 6;
    if (max_frames && total >= max_frames) {
      rc = -2;
      goto done;
    }
    if (inter) {
      if (!ids || fn == 15)goto done;
      fn++;
    } else {
      fn = 0;
      size_t begin = off;
      unsigned ww = 0, hh = 0, nr = 0, hp = 0;
      for (unsigned k = 0; k < 2; k++) {
        if (input_bytes - off < 6 || cats_h264__start(input + off, input_bytes - off) != 4 || input[off + 4] != (k ? 0x68 : 0x67))goto done;
        size_t start = off + 5, end = cats_h264__nal_end1374(input, input_bytes, start), len = 0;
        uint8_t tmp[128];
        if (end - start > sizeof(tmp) || cats_h264__cab_unescape1478(input + start, end - start, tmp, &len))goto done;
        if (!k) {
          hp = len && tmp[0] == 100;
          if (cats_h264__cab_dims1499(tmp, len, &ww, &hh, 0, &nr, hp))goto done;
        }
        off = end;
      }
      uint8_t hdr[256];
      size_t hn = 0;
      unsigned wp = 0;
      if (cats_h264__cab_param1499(ww, hh, hdr, sizeof(hdr), &hn, 0, 0, nr, hp) || hn != off - begin || memcmp(hdr, input + begin, hn)) {
        wp = 1;
        hn = 0;
        if (cats_h264__cab_param1499(ww, hh, hdr, sizeof(hdr), &hn, 0, 1, nr, hp) || hn != off - begin || memcmp(hdr, input + begin, hn))goto done;
      }
      if (total && (wp != weighted || nr != refs || hp != high))goto done;
      weighted = wp;
      refs = nr;
      high = hp;
      if (total && (w != ww || h != hh))goto done;
      if (!total) {
        w = ww;
        h = hh;
        size_t blocks = (size_t)((w + 15) / 16) * ((h + 15) / 16);
        if (max_output_bytes && ((size_t)w * h * 3 / 2) > max_output_bytes) {
          rc = -2;
          goto done;
        }
        prev = (uint8_t*)malloc(blocks * 384);
        rec = (uint8_t*)malloc(blocks * 384);
        nz = (uint8_t*)malloc(blocks * 40);
        mb = (cats_h264__cabmb1478*)malloc(blocks * sizeof(*mb));
        mv = (cats_h264__mv1373*)malloc(blocks * 16 * sizeof(*mv));
        if (refs > 1)history = (uint8_t *)malloc(blocks * 384 * refs);
        if (!prev || !rec || !nz || !mb || !mv || (refs > 1 && !history)) {
          rc = -2;
          goto done;
        }
      }
      ids++;
    }
    if (input_bytes - off < 6 || cats_h264__start(input + off, input_bytes - off) != 4 || input[off + 4] != (inter ? 0x61 : 0x65))goto done;
    size_t start = off + 5, end = cats_h264__nal_end1374(input, input_bytes, start), len = 0;
    size_t blocks = (size_t)((w + 15) / 16) * ((h + 15) / 16);
    if (end - start > blocks * 1536 + 320)goto done;
    rb = (uint8_t*)malloc(end - start);
    if (!rb) {
      rc = -2;
      goto done;
    }
    if (cats_h264__cab_unescape1478(input + start, end - start, rb, &len))goto done;
    unsigned dist = 1, active = 1;
    const uint8_t *list[4] = {NULL, NULL, NULL, NULL};
    if (inter && refs > 1) {
      cats_h264__reader r = {rb, len, 0, 0};
      if (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) || cats_h264__read_ue(&r) || cats_h264__get(&r, 4) != fn)goto done;
      if (cats_h264__get(&r, 1)) {
        unsigned count = cats_h264__read_ue(&r);
        if (!count || count >= refs || count >= fn || r.bad)goto done;
        active = count + 1;
      }
      if (cats_h264__get(&r, 1)) {
        if (active > 1 || cats_h264__read_ue(&r))goto done;
        unsigned diff = cats_h264__read_ue(&r);
        if (!diff || diff >= refs || diff >= fn || cats_h264__read_ue(&r) != 3)goto done;
        dist = diff + 1;
      }
      if (r.bad)goto done;
      memcpy(prev, history + (size_t)((fn - dist) % refs)*blocks * 384, blocks * 384);
      if (active > 1)for (unsigned k = 0; k < active; k++)list[k] = history + (size_t)((fn - 1 - k) % refs) * blocks * 384;
    }
    if (cats_h264__cab_slice1499(rb, len, inter, fn, (unsigned)((ids - 1) & 1), prev, rec, w, h, nz, mb, mv, 0, 0, weighted, dist, list, active, high))goto done;
    if (refs > 1)memcpy(history + (size_t)(fn % refs) * blocks * 384, rec, blocks * 384);
    free(rb);
    rb = NULL;
    off = end;
    unsigned fw = (w + 15) & ~15u, fh = (h + 15) & ~15u;
    size_t fy = (size_t)fw * fh;
    for (unsigned z = 0; z < 3; z++) {
      unsigned cw = z ? w / 2 : w, ch = z ? h / 2 : h, sw = z ? fw / 2 : fw;
      size_t o = z ? fy + (z - 1) * fy / 4 : 0;
      for (unsigned y = 0; y < ch; y++)if (cats_h264__append1373(&out, &used, &cap, rec + o + (size_t)y * sw, cw, max_output_bytes)) {
          rc = -2;
          goto done;
        }
    }
    total++;
    uint8_t *swap = prev;
    prev = rec;
    rec = swap;
  }
  if (!total)goto done;
  *output = out;
  out = NULL;
  *size = used;
  *width = w;
  *height = h;
  *frames = total;
  rc = 0;
done: free(history);
  free(out);
  free(rb);
  free(prev);
  free(rec);
  free(nz);
  free(mb);
  free(mv);
  return rc;
}

/* v1479: whole-clip entropy portfolio. All three candidates are independently
 * decodable standard Annex B. No private wrapper or mixed parameter sets.
 * 0=legacy CABAC I/P, 1=CABAC I/P with I4, 2=Main CAVLC I/P/(B).
 * A tie prefers the legacy CABAC result. More CPU and output memory are
 * required; every candidate must succeed, even if another would fit. */
typedef struct {
  size_t candidate_bytes[3];
  unsigned selected, max_sample_error;
  cats_h264_cabac_stats cabac;
  cats_h264_b_stats cavlc;
} cats_h264_entropy_stats;
static inline int cats_h264_encode_video_entropy_auto_v1479(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_entropy_stats *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || !w || !h || w > 3840 || h > 2160 || (w & 1) || (h & 1) || !frames || !gop || gop > 16 || max_bframes > 3 || (max_bframes && gop <= max_bframes + 1) || radius > 32 || (radius & 1) || error > 255 || qp > 51)return -1;
  size_t fb = (size_t)w * h * 3 / 2;
  if (frame_stride < fb || input_bytes < fb || (frames - 1) > (input_bytes - fb) / frame_stride)return -1;
  uint8_t *best = NULL,*trial = NULL,*q = (uint8_t*)malloc(frames);
  size_t bestn = SIZE_MAX, n = 0;
  int rc = -2;
  cats_h264_entropy_stats st;
  memset(&st, 0, sizeof(st));
  if (!q)goto done;
  memset(q, qp, frames);
  for (unsigned k = 0; k < 3; k++) {
    unsigned peak = 0;
    cats_h264_cabac_stats cab;
    cats_h264_b_stats cav;
    if (k < 2) {
      rc = cats_h264__encode_cabac1479(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, 0, &trial, &n, &cab, k);
      if (rc)goto done;
      peak = cab.max_sample_error;
    } else {
      rc = gop >= 3 ? cats_h264_encode_video_b_auto_v1473(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, q, frames, 0, &trial, &n, &cav) : cats_h264__encode_video1473(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, 0, &trial, &n, NULL, 3, q, 63, 1, 0, &cav);
      if (rc)goto done;
      peak = cav.max_sample_error;
    }
    st.candidate_bytes[k] = n;
    if (n < bestn) {
      free(best);
      best = trial;
      trial = NULL;
      bestn = n;
      st.selected = k;
      st.max_sample_error = peak;
      if (k < 2)st.cabac = cab;
      else {
        memset(&st.cabac, 0, sizeof(st.cabac));
        st.cavlc = cav;
      }
    }
    free(trial);
    trial = NULL;
  }
  if (maximum_bytes && bestn > maximum_bytes) {
    rc = -2;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bestn;
  if (stats) * stats = st;
  rc = 0;
done: free(q);
  free(best);
  free(trial);
  return rc;
}
/* Dispatch by the actual PPS entropy_coding_mode_flag, not by file extension.
 * This covers the library's generated streams, not arbitrary external AVC. */
static inline int cats_h264_decode_video_entropy_auto_v1479(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !input_bytes || !output || !size || !width || !height || !frames)return -1;
  unsigned sc = cats_h264__start(input, input_bytes);
  if (!sc || input_bytes - sc < 2 || input[sc] != 9 || input[sc + 1] != 0x10)return -1;
  size_t off = sc + 2;
  sc = cats_h264__start(input + off, input_bytes - off);
  if (!sc || input_bytes - off - sc < 2 || input[off + sc] != 0x67)return -1;
  off = cats_h264__nal_end1374(input, input_bytes, off + sc + 1);
  sc = cats_h264__start(input + off, input_bytes - off);
  if (!sc || input_bytes - off - sc < 2 || input[off + sc] != 0x68)return -1;
  size_t begin = off + sc + 1, end = cats_h264__nal_end1374(input, input_bytes, begin), n = 0;
  uint8_t rb[128];
  if (end - begin > sizeof(rb) || cats_h264__cab_unescape1478(input + begin, end - begin, rb, &n))return -1;
  cats_h264__reader r = {rb, n, 0, 0};
  if (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) || r.bad)return -1;
  unsigned cabac = cats_h264__get(&r, 1);
  if (r.bad)return -1;
  return (cabac ? cats_h264_decode_video_cabac_v1478 : cats_h264_decode_video_b_v1473)(input, input_bytes, max_output_bytes, max_frames, output, size, width, height, frames);
}

/* v1480: opt-in residual-motion CABAC and entropy-aware native containers. */
static inline int cats_h264_encode_video_cabac_motion_v1480(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats)
{
  return cats_h264__encode_cabac1479(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, 2);
}
static inline int cats_h264_encode_video_cabac_parts_v1482(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_stats *stats)
{
  return cats_h264__encode_cabac1479(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, stats, 3);
}
typedef struct {
  size_t candidate_bytes[4];
  unsigned selected, max_sample_error;
} cats_h264_entropy_stats_v1480;
/* mode 0=legacy CABAC, 1=I4 CABAC, 2=motion CABAC, 3=Main CAVLC, 4=auto.
 * Compare complete MP4 sizes, including tables and edit list, not just ES.
 * Fixed candidate modes preserve their bitstream; ties prefer lower mode. */
static inline int cats_h264_encode_mp4_entropy_v1480(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_entropy_stats_v1480 *stats)
{
  uint8_t *es = NULL,*trial = NULL,*best = NULL,*qs = NULL;
  size_t en = 0, tn = 0, bn = SIZE_MAX;
  int rc = -1;
  cats_h264_entropy_stats_v1480 st = {{0, 0, 0, 0}, 0, 0};
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !input || mode > 4u || qp > 51u || error > 255u || radius > 32u || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den) || ((mode >= 3u) && (radius & 1u || max_bframes > 3u || (max_bframes && gop <= max_bframes + 1u))))return -1;
  size_t fb = (size_t)w * h * 3u / 2u;
  if (frame_stride < fb || input_bytes < fb || (frames - 1u) > (input_bytes - fb) / frame_stride)return -1;
  if (mode >= 3u) {
    qs = (uint8_t*)malloc(frames);
    if (!qs)return -2;
    memset(qs, qp, frames);
  }
  for (unsigned k = 0; k < 4; k++) {
    if (mode != 4u && mode != k)continue;
    unsigned peak = 0;
    if (k < 3) {
      cats_h264_cabac_stats cs;
      rc = cats_h264__encode_cabac1479(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, &cs, k);
      if (rc)goto done;
      peak = cs.max_sample_error;
    } else {
      cats_h264_b_stats bs;
      rc = gop >= 3u ? cats_h264_encode_video_b_auto_v1473(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qs, frames, 0, &es, &en, &bs) : cats_h264__encode_video1473(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, 0, &es, &en, NULL, 3, qs, 63, 1, 0, &bs);
      if (rc)goto done;
      peak = bs.max_sample_error;
    }
    rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
    free(es);
    es = NULL;
    if (rc)goto done;
    st.candidate_bytes[k] = tn;
    if (tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      st.selected = k;
      st.max_sample_error = peak;
    }
    free(trial);
    trial = NULL;
  }
  if (maximum_bytes && bn > maximum_bytes) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(qs);
  free(es);
  free(trial);
  free(best);
  return rc;
}
/* Streaming CABAC uses one common avcC per stream. All CABAC modes have
 * identical parameter sets; auto chooses within CABAC only per closed GOP.
 * CAVLC and CABAC are NOT mixed under one avc1 sample description. */
typedef struct {
  cats_h264_fmp4_stream_v1475 base;
  unsigned mode, qp;
} cats_h264_fmp4_cabac_stream_v1480;
static inline int cats_h264_fmp4_cabac_init_v1480(cats_h264_fmp4_cabac_stream_v1480 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (qp > 51u || mode > 3u || radius > 32u)return -1;
  if (!sink || error > 255u || !cats_h264__mp4_config1474(w, h, 1, gop, fps_num, fps_den))return -1;
  s->base.sink = sink;
  s->base.ctx = ctx;
  s->base.width = w;
  s->base.height = h;
  s->base.gop = gop;
  s->base.radius = radius;
  s->base.max_error = error;
  s->base.fps_num = fps_num;
  s->base.fps_den = fps_den;
  s->base.byte_limit = maximum_bytes;
  s->base.state = 1u;
  s->mode = mode;
  s->qp = qp;
  return 0;
}
static inline int cats_h264_fmp4_cabac_push_v1480(cats_h264_fmp4_cabac_stream_v1480 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_entropy_stats_v1480 *stats)
{
  uint8_t *best = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, tn = 0;
  int rc = -1;
  cats_h264_entropy_stats_v1480 st = {{0, 0, 0, 0}, 0, 0};
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1u || !input || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  for (unsigned k = 0; k < 3; k++) {
    if (s->mode != 3u && s->mode != k)continue;
    cats_h264_cabac_stats cs;
    rc = cats_h264__encode_cabac1479(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, 0, &trial, &tn, &cs, k);
    if (rc)goto done;
    st.candidate_bytes[k] = tn;
    if (tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      st.selected = k;
      st.max_sample_error = cs.max_sample_error;
    }
    free(trial);
    trial = NULL;
  }
  rc = cats_h264__fmp4_push_es1480(&s->base, best, bn, frames);
  if (!rc && stats) * stats = st;
done: free(best);
  free(trial);
  return rc;
}
static inline int cats_h264_fmp4_cabac_finish_v1480(cats_h264_fmp4_cabac_stream_v1480 *s)
{
  return s ? cats_h264_fmp4_finish_v1475(&s->base) : -1;
}

/* Fixed CABAC B schedule in native MP4 / fMP4. No external muxer. */
static inline int cats_h264_encode_mp4_cabac_b_v1481(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den))return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264_encode_video_cabac_b_v1481(input, input_bytes, frame_stride, w, h, frames, gop, bframes, radius, error, qp, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__mp4_mux1474(es, n, w, h, frames, gop, fps_num, fps_den, maximum_bytes, output, size);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
typedef struct {
  cats_h264_fmp4_stream_v1475 base;
  unsigned qp;
} cats_h264_fmp4_cabac_b_stream_v1481;
static inline int cats_h264_fmp4_cabac_b_init_v1481(cats_h264_fmp4_cabac_b_stream_v1481 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (!sink || bframes > 3 || gop < 3 || radius > 32 || error > 255 || qp > 51 || !cats_h264__mp4_config1474(w, h, 1, gop, fps_num, fps_den))return -1;
  s->base.sink = sink;
  s->base.ctx = ctx;
  s->base.width = w;
  s->base.height = h;
  s->base.gop = gop;
  s->base.bframes = bframes;
  s->base.radius = radius;
  s->base.max_error = error;
  s->base.fps_num = fps_num;
  s->base.fps_den = fps_den;
  s->base.byte_limit = maximum_bytes;
  s->base.state = 1;
  s->qp = qp;
  return 0;
}
static inline int cats_h264_fmp4_cabac_b_push_v1481(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264_encode_video_cabac_b_v1481(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.bframes, s->base.radius, s->base.max_error, s->qp, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_b_finish_v1481(cats_h264_fmp4_cabac_b_stream_v1481 *s)
{
  return s ? cats_h264_fmp4_finish_v1475(&s->base) : -1;
}

/* Try all B counts, including zero. For ordinary files the zero candidate
 * uses the original POC-2 I/P syntax; streaming requires common POC-0 SPS.
 * Compare complete escaped Annex B or complete MP4 bytes. */
typedef struct {
  size_t candidate_bytes[4];
  unsigned selected;
  cats_h264_cabac_b_stats_v1481 coding;
} cats_h264_cabac_b_auto_stats_v1481;
static inline int cats_h264__cabac_b_auto1481(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, unsigned mux, unsigned common_poc, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_auto_stats_v1481 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !input || max_bframes > 3 || gop < 3 || gop > 16 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -2;
  cats_h264_cabac_b_auto_stats_v1481 st;
  memset(&st, 0, sizeof(st));
  for (unsigned k = 0; k <= max_bframes; k++) {
    cats_h264_cabac_b_stats_v1481 cs;
    rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, 2, k, common_poc || k != 0, &cs);
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
      free(es);
      es = NULL;
      if (rc)goto done;
    } else {
      trial = es;
      es = NULL;
      tn = en;
    }
    st.candidate_bytes[k] = tn;
    if (tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      st.selected = k;
      st.coding = cs;
    }
    free(trial);
    trial = NULL;
  }
  if (maximum_bytes && bn > maximum_bytes) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_b_auto_v1481(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_auto_stats_v1481 *stats)
{
  return cats_h264__cabac_b_auto1481(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_b_auto_v1481(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_auto_stats_v1481 *stats)
{
  return cats_h264__cabac_b_auto1481(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 1, 0, fps_num, fps_den, maximum_bytes, output, size, stats);
}
static inline int cats_h264_fmp4_cabac_b_auto_push_v1481(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_b_auto_stats_v1481 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_auto_stats_v1481 st;
  int rc = cats_h264__cabac_b_auto1481(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.bframes, s->base.radius, s->base.max_error, s->qp, 0, 1, 0, 0, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}

/* v1482: fixed partition-aware I/P/B and complete-output portfolio.
 * Row 0 of candidate_bytes is v1481, row 1 is partition-aware; columns
 * are B counts. Ties preserve the older path, then fewer B pictures.
 * Streaming must keep a common POC-0 SPS; ordinary files may use POC-2
 * for I/P. The stream compares escaped ES bytes, not final fragment bytes.
 */
typedef struct {
  size_t candidate_bytes[2][4];
  unsigned selected_parts, selected_b;
  cats_h264_cabac_b_stats_v1481 coding;
} cats_h264_cabac_parts_auto_stats_v1482;
static inline int cats_h264_encode_video_cabac_parts_b_v1482(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  return cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, NULL, 3, bframes, bframes != 0, stats);
}
static inline int cats_h264_encode_mp4_cabac_parts_v1482(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den))return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264_encode_video_cabac_parts_b_v1482(input, input_bytes, frame_stride, w, h, frames, gop, bframes, radius, error, qp, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__mp4_mux1474(es, n, w, h, frames, gop, fps_num, fps_den, maximum_bytes, output, size);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264__cabac_parts_auto1482(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, unsigned mux, unsigned common_poc, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_parts_auto_stats_v1482 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !input || max_bframes > 3 || !gop || gop > 16 || ((max_bframes || common_poc) && gop < 3) || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -2;
  cats_h264_cabac_parts_auto_stats_v1482 st;
  memset(&st, 0, sizeof(st));
  for (unsigned parts = 0; parts < 2; parts++)for (unsigned k = 0; k <= max_bframes; k++) {
      cats_h264_cabac_b_stats_v1481 cs;
      rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, 2 + parts, k, common_poc || k != 0, &cs);
      if (rc)goto done;
      if (mux) {
        rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
        free(es);
        es = NULL;
        if (rc)goto done;
      } else {
        trial = es;
        es = NULL;
        tn = en;
      }
      st.candidate_bytes[parts][k] = tn;
      if (tn < bn) {
        free(best);
        best = trial;
        trial = NULL;
        bn = tn;
        st.selected_parts = parts;
        st.selected_b = k;
        st.coding = cs;
      }
      free(trial);
      trial = NULL;
    }
  if (maximum_bytes && bn > maximum_bytes) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_parts_auto_v1482(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_parts_auto_stats_v1482 *stats)
{
  return cats_h264__cabac_parts_auto1482(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_parts_auto_v1482(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_parts_auto_stats_v1482 *stats)
{
  return cats_h264__cabac_parts_auto1482(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 1, 0, fps_num, fps_den, maximum_bytes, output, size, stats);
}
/* Reuse the v1481 stream init/finish and state; both fixed and portfolio
 * pushes share the same parameter sets and never require a seek. */
static inline int cats_h264_fmp4_cabac_parts_push_v1482(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, 0, &es, &n, NULL, 3, s->base.bframes, 1, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_parts_auto_push_v1482(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_parts_auto_stats_v1482 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_parts_auto_stats_v1482 st;
  int rc = cats_h264__cabac_parts_auto1482(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.bframes, s->base.radius, s->base.max_error, s->qp, 0, 1, 0, 0, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}

/* v1483: fixed partition-aware I/P/B and complete-output portfolio.
 * Rows: v1481, v1482 P partitions, v1483 P+B partitions; columns
 * are B counts. Ties preserve the older path, then fewer B pictures.
 * Streaming must keep a common POC-0 SPS; ordinary files may use POC-2
 * for I/P. The stream compares escaped ES bytes, not final fragment bytes.
 */
typedef struct {
  size_t candidate_bytes[3][4];
  unsigned selected_parts, selected_b;
  cats_h264_cabac_b_stats_v1481 coding;
} cats_h264_cabac_allparts_auto_stats_v1483;
static inline int cats_h264_encode_video_cabac_allparts_b_v1483(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  return cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, NULL, 4, bframes, bframes != 0, stats);
}
static inline int cats_h264_encode_mp4_cabac_allparts_v1483(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den))return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264_encode_video_cabac_allparts_b_v1483(input, input_bytes, frame_stride, w, h, frames, gop, bframes, radius, error, qp, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__mp4_mux1474(es, n, w, h, frames, gop, fps_num, fps_den, maximum_bytes, output, size);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264__cabac_allparts_auto1483(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, unsigned mux, unsigned common_poc, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_allparts_auto_stats_v1483 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !input || max_bframes > 3 || !gop || gop > 16 || ((max_bframes || common_poc) && gop < 3) || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -2;
  cats_h264_cabac_allparts_auto_stats_v1483 st;
  memset(&st, 0, sizeof(st));
  for (unsigned parts = 0; parts < 3; parts++)for (unsigned k = 0; k <= max_bframes; k++) {
      cats_h264_cabac_b_stats_v1481 cs;
      rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, 2 + parts, k, common_poc || k != 0, &cs);
      if (rc)goto done;
      if (mux) {
        rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
        free(es);
        es = NULL;
        if (rc)goto done;
      } else {
        trial = es;
        es = NULL;
        tn = en;
      }
      st.candidate_bytes[parts][k] = tn;
      if (tn < bn) {
        free(best);
        best = trial;
        trial = NULL;
        bn = tn;
        st.selected_parts = parts;
        st.selected_b = k;
        st.coding = cs;
      }
      free(trial);
      trial = NULL;
    }
  if (maximum_bytes && bn > maximum_bytes) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_allparts_auto_v1483(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_allparts_auto_stats_v1483 *stats)
{
  return cats_h264__cabac_allparts_auto1483(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_allparts_auto_v1483(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_allparts_auto_stats_v1483 *stats)
{
  return cats_h264__cabac_allparts_auto1483(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 1, 0, fps_num, fps_den, maximum_bytes, output, size, stats);
}
/* Reuse the v1481 stream init/finish and state; both fixed and portfolio
 * pushes share the same parameter sets and never require a seek. */
static inline int cats_h264_fmp4_cabac_allparts_push_v1483(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, 0, &es, &n, NULL, 4, s->base.bframes, 1, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_allparts_auto_push_v1483(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_allparts_auto_stats_v1483 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_allparts_auto_stats_v1483 st;
  int rc = cats_h264__cabac_allparts_auto1483(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.bframes, s->base.radius, s->base.max_error, s->qp, 0, 1, 0, 0, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}

/* v1484: mixed direct/explicit B sub-MBs and complete-output portfolio.
 * Rows: v1481, v1482 P partitions, v1483 P+B, v1484 mixed direct; columns
 * are B counts. Ties preserve the older path, then fewer B pictures.
 * Streaming must keep a common POC-0 SPS; ordinary files may use POC-2
 * for I/P. The stream compares escaped ES bytes, not final fragment bytes.
 */
typedef struct {
  size_t candidate_bytes[4][4];
  unsigned selected_parts, selected_b;
  cats_h264_cabac_b_stats_v1481 coding;
} cats_h264_cabac_directparts_auto_stats_v1484;
static inline int cats_h264_encode_video_cabac_directparts_b_v1484(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  return cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, NULL, 5, bframes, bframes != 0, stats);
}
static inline int cats_h264_encode_mp4_cabac_directparts_v1484(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den))return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264_encode_video_cabac_directparts_b_v1484(input, input_bytes, frame_stride, w, h, frames, gop, bframes, radius, error, qp, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__mp4_mux1474(es, n, w, h, frames, gop, fps_num, fps_den, maximum_bytes, output, size);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264__cabac_directparts_auto1484(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, unsigned mux, unsigned common_poc, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_directparts_auto_stats_v1484 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !input || max_bframes > 3 || !gop || gop > 16 || ((max_bframes || common_poc) && gop < 3) || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -2;
  cats_h264_cabac_directparts_auto_stats_v1484 st;
  memset(&st, 0, sizeof(st));
  for (unsigned parts = 0; parts < 4; parts++)for (unsigned k = 0; k <= max_bframes; k++) {
      cats_h264_cabac_b_stats_v1481 cs;
      rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, 2 + parts, k, common_poc || k != 0, &cs);
      if (rc)goto done;
      if (mux) {
        rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
        free(es);
        es = NULL;
        if (rc)goto done;
      } else {
        trial = es;
        es = NULL;
        tn = en;
      }
      st.candidate_bytes[parts][k] = tn;
      if (tn < bn) {
        free(best);
        best = trial;
        trial = NULL;
        bn = tn;
        st.selected_parts = parts;
        st.selected_b = k;
        st.coding = cs;
      }
      free(trial);
      trial = NULL;
    }
  if (maximum_bytes && bn > maximum_bytes) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_directparts_auto_v1484(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_directparts_auto_stats_v1484 *stats)
{
  return cats_h264__cabac_directparts_auto1484(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_directparts_auto_v1484(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_directparts_auto_stats_v1484 *stats)
{
  return cats_h264__cabac_directparts_auto1484(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 1, 0, fps_num, fps_den, maximum_bytes, output, size, stats);
}
/* Reuse the v1481 stream init/finish and state; both fixed and portfolio
 * pushes share the same parameter sets and never require a seek. */
static inline int cats_h264_fmp4_cabac_directparts_push_v1484(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, 0, &es, &n, NULL, 5, s->base.bframes, 1, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_directparts_auto_push_v1484(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_directparts_auto_stats_v1484 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_directparts_auto_stats_v1484 st;
  int rc = cats_h264__cabac_directparts_auto1484(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.bframes, s->base.radius, s->base.max_error, s->qp, 0, 1, 0, 0, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}

/* v1485: opt-in CABAC in-loop filter for I/P/B, retaining old byte streams. */
static inline int cats_h264_encode_video_cabac_deblock_b_v1485(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  return cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, maximum_bytes, output, size, NULL, 6, bframes, bframes != 0, stats);
}
static inline int cats_h264_encode_mp4_cabac_deblock_v1485(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den))return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264_encode_video_cabac_deblock_b_v1485(input, input_bytes, frame_stride, w, h, frames, gop, bframes, radius, error, qp, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__mp4_mux1474(es, n, w, h, frames, gop, fps_num, fps_den, maximum_bytes, output, size);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_deblock_push_v1485(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_b_stats_v1481 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_b_stats_v1481 st;
  int rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, 0, &es, &n, NULL, 6, s->base.bframes, 1, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
/* v1485 portfolio: full v1484 candidate set plus filtered B counts.
 * A filtered trial exceeding the final quality bound is skipped, not emitted.
 * Allocation/format failures remain fatal. Ties retain the legacy path. */
typedef struct {
  cats_h264_cabac_directparts_auto_stats_v1484 legacy;
  size_t filtered_bytes[4];
  unsigned selected_filter, selected_b;
  cats_h264_cabac_b_stats_v1481 coding;
} cats_h264_cabac_deblock_auto_stats_v1485;
static inline int cats_h264__cabac_deblock_auto1485(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, unsigned mux, unsigned common_poc, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_deblock_auto_stats_v1485 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size)return -1;
  cats_h264_cabac_deblock_auto_stats_v1485 st;
  memset(&st, 0, sizeof(st));
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = 0, en = 0, tn = 0;
  int rc = cats_h264__cabac_directparts_auto1484(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, mux, common_poc, fps_num, fps_den, 0, &best, &bn, &st.legacy);
  if (rc)goto done;
  st.coding = st.legacy.coding;
  st.selected_b = st.legacy.selected_b;
  for (unsigned k = 0; k <= max_bframes; k++) {
    cats_h264_cabac_b_stats_v1481 cs;
    rc = cats_h264__encode_cabac1481(input, input_bytes, frame_stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, 6, k, common_poc || k != 0, &cs);
    if (rc == -3)continue;
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
      free(es);
      es = NULL;
      if (rc)goto done;
    } else {
      trial = es;
      es = NULL;
      tn = en;
    }
    st.filtered_bytes[k] = tn;
    if (tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      st.selected_filter = 1;
      st.selected_b = k;
      st.coding = cs;
    }
    free(trial);
    trial = NULL;
  }
  if (maximum_bytes && bn > maximum_bytes) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_deblock_auto_v1485(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_deblock_auto_stats_v1485 *stats)
{
  return cats_h264__cabac_deblock_auto1485(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_deblock_auto_v1485(const uint8_t *input, size_t input_bytes, size_t frame_stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_bframes, unsigned radius, unsigned error, unsigned qp, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_cabac_deblock_auto_stats_v1485 *stats)
{
  return cats_h264__cabac_deblock_auto1485(input, input_bytes, frame_stride, w, h, frames, gop, max_bframes, radius, error, qp, 1, 0, fps_num, fps_den, maximum_bytes, output, size, stats);
}
static inline int cats_h264_fmp4_cabac_deblock_auto_push_v1485(cats_h264_fmp4_cabac_b_stream_v1481 *s, const uint8_t *input, size_t input_bytes, size_t frame_stride, size_t frames, cats_h264_cabac_deblock_auto_stats_v1485 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_cabac_deblock_auto_stats_v1485 st;
  int rc = cats_h264__cabac_deblock_auto1485(input, input_bytes, frame_stride, s->base.width, s->base.height, frames, s->base.gop, s->base.bframes, s->base.radius, s->base.max_error, s->qp, 0, 1, 0, 0, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}

/* v1486: explicit weighted P prediction with native CABAC and fractional
 * luma/chroma motion compensation. Four-way portfolio: old P parts, old
 * P parts with deblock, weighted P parts, weighted P parts with deblock.
 * Streaming uses a constant weighted PPS, including identity-weight trials.
 * mode 0=fixed weighted, 1=fixed weighted+deblock, 2=auto. */
typedef struct {
  size_t candidate_bytes[4];
  unsigned selected;
  cats_h264_weight_stats_v1486 coding;
} cats_h264_weight_auto_stats_v1486;
static inline int cats_h264__weight_encode1486(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned mux, unsigned common_pps, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_weight_auto_stats_v1486 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || mode > 2 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_weight_auto_stats_v1486 st;
  memset(&st, 0, sizeof(st));
  for (unsigned k = 0; k < 4; k++) {
    if (mode != 2 && k != mode + 2)continue;
    unsigned path = k < 2 ? (common_pps ? k + 9 : (k ? 6u : 3u)) : k + 5;
    cats_h264_weight_stats_v1486 cs;
    rc = cats_h264__encode_cabac1486(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, 0, 0, NULL, &cs);
    if (rc == -3 && mode == 2 && k % 2)continue;
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
      free(es);
      es = NULL;
      if (rc)goto done;
    } else {
      trial = es;
      es = NULL;
      tn = en;
    }
    st.candidate_bytes[k] = tn;
    if (tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      st.selected = k;
      st.coding = cs;
    }
    free(trial);
    trial = NULL;
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_weight_v1486(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_weight_auto_stats_v1486 *stats)
{
  return cats_h264__weight_encode1486(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, mode, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_weight_v1486(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_weight_auto_stats_v1486 *stats)
{
  return cats_h264__weight_encode1486(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, mode, 1, 0, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_stream_v1475 base;
  unsigned qp, mode;
} cats_h264_fmp4_cabac_weight_stream_v1486;
static inline int cats_h264_fmp4_cabac_weight_init_v1486(cats_h264_fmp4_cabac_weight_stream_v1486 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (!sink || mode > 2 || radius > 32 || error > 255 || qp > 51 || !cats_h264__mp4_config1474(w, h, 1, gop, fps_num, fps_den))return -1;
  s->base.sink = sink;
  s->base.ctx = ctx;
  s->base.width = w;
  s->base.height = h;
  s->base.gop = gop;
  s->base.radius = radius;
  s->base.max_error = error;
  s->base.fps_num = fps_num;
  s->base.fps_den = fps_den;
  s->base.byte_limit = maximum_bytes;
  s->base.state = 1;
  s->qp = qp;
  s->mode = mode;
  return 0;
}
static inline int cats_h264_fmp4_cabac_weight_push_v1486(cats_h264_fmp4_cabac_weight_stream_v1486 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_weight_auto_stats_v1486 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_weight_auto_stats_v1486 st;
  int rc = cats_h264__weight_encode1486(input, input_bytes, stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, s->mode, 0, 1, 0, 0, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_weight_finish_v1486(cats_h264_fmp4_cabac_weight_stream_v1486 *s)
{
  return s ? cats_h264_fmp4_finish_v1475(&s->base) : -1;
}

/* v1487: native weighted B prediction. mode 0=ordinary, 1=explicit,
 * 2=implicit, 3=minimum complete file size (Annex B/MP4 only).
 * filter=1 enables in-loop filtering for the fixed mode; auto also tries
 * unfiltered variants to preserve the requested sample-error bound. */
typedef struct {
  size_t candidate_bytes[3][2];
  unsigned selected_mode, selected_filter;
  cats_h264_cabac_b_stats_v1481 coding;
} cats_h264_bweight_stats_v1487;
static inline int cats_h264__bweight_encode1487(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_bweight_stats_v1487 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || mode > 3 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_bweight_stats_v1487 st;
  memset(&st, 0, sizeof(st));
  for (unsigned m = 0; m < 3; m++) {
    if (mode != 3 && mode != m)continue;
    for (unsigned f = 0; f <= filter; f++) {
      if (mode != 3 && f != filter)continue;
      cats_h264_cabac_b_stats_v1481 cs;
      unsigned path = m ? 9 + 2 * m + f : 5 + f;
      rc = cats_h264__encode_cabac1481(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs);
      if (rc == -3 && mode == 3)continue;
      if (rc)goto done;
      if (mux) {
        rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
        free(es);
        es = NULL;
        if (rc)goto done;
      } else {
        trial = es;
        es = NULL;
        tn = en;
      }
      st.candidate_bytes[m][f] = tn;
      if (tn < bn) {
        free(best);
        best = trial;
        trial = NULL;
        bn = tn;
        st.selected_mode = m;
        st.selected_filter = f;
        st.coding = cs;
      }
      free(trial);
      trial = NULL;
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_bweight_v1487(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_bweight_stats_v1487 *stats)
{
  return cats_h264__bweight_encode1487(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_bweight_v1487(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_bweight_stats_v1487 *stats)
{
  return cats_h264__bweight_encode1487(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned mode, filter;
} cats_h264_fmp4_cabac_bweight_stream_v1487;
static inline int cats_h264_fmp4_cabac_bweight_init_v1487(cats_h264_fmp4_cabac_bweight_stream_v1487 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (mode > 2 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_bweight_push_v1487(cats_h264_fmp4_cabac_bweight_stream_v1487 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_bweight_stats_v1487 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_bweight_stats_v1487 st;
  int rc = cats_h264_encode_video_cabac_bweight_v1487(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_bweight_finish_v1487(cats_h264_fmp4_cabac_bweight_stream_v1487 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1488: combined P/B weighting. Modes 0..2 keep unweighted P with
 * ordinary/explicit/implicit B; 3..5 enable explicit P with the same B modes.
 * Mode 6 selects the minimum complete file (Annex B/MP4 only).
 * filter=1 enables in-loop filtering for the fixed mode; auto also tries
 * unfiltered variants to preserve the requested sample-error bound. */
typedef struct {
  size_t candidate_bytes[6][2];
  unsigned selected_mode, selected_filter;
  cats_h264_cabac_b_stats_v1481 coding;
  cats_h264_weight_stats_v1486 p_coding;
} cats_h264_pbweight_stats_v1488;
static inline int cats_h264__pbweight_encode1488(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbweight_stats_v1488 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_pbweight_stats_v1488 st;
  memset(&st, 0, sizeof(st));
  for (unsigned m = 0; m < 6; m++) {
    if (mode != 6 && mode != m)continue;
    for (unsigned f = 0; f <= filter; f++) {
      if (mode != 6 && f != filter)continue;
      cats_h264_cabac_b_stats_v1481 cs;
      cats_h264_weight_stats_v1486 ps;
      unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
      rc = cats_h264__encode_cabac1486(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps);
      if (rc == -3 && mode == 6)continue;
      if (rc)goto done;
      if (mux) {
        rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
        free(es);
        es = NULL;
        if (rc)goto done;
      } else {
        trial = es;
        es = NULL;
        tn = en;
      }
      st.candidate_bytes[m][f] = tn;
      if (tn < bn) {
        free(best);
        best = trial;
        trial = NULL;
        bn = tn;
        st.selected_mode = m;
        st.selected_filter = f;
        st.coding = cs;
        st.p_coding = ps;
      }
      free(trial);
      trial = NULL;
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_pbweight_v1488(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbweight_stats_v1488 *stats)
{
  return cats_h264__pbweight_encode1488(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_pbweight_v1488(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbweight_stats_v1488 *stats)
{
  return cats_h264__pbweight_encode1488(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned mode, filter;
} cats_h264_fmp4_cabac_pbweight_stream_v1488;
static inline int cats_h264_fmp4_cabac_pbweight_init_v1488(cats_h264_fmp4_cabac_pbweight_stream_v1488 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbweight_push_v1488(cats_h264_fmp4_cabac_pbweight_stream_v1488 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_pbweight_stats_v1488 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_pbweight_stats_v1488 st;
  int rc = cats_h264_encode_video_cabac_pbweight_v1488(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbweight_finish_v1488(cats_h264_fmp4_cabac_pbweight_stream_v1488 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1489: multiple short-term pictures in the sliding-window DPB, with one
 * active L0 entry per P slice. Trial each available reconstructed reference
 * at the requested QP/error limit; choose the smallest escaped slice NAL.
 * refs=0: whole-file comparison of DPB sizes 1..4; weight=2: compare PPS
 * weighting off/on. fMP4 requires fixed SPS/PPS (refs=1..4, weight=0..1).
 * This is not macroblock-level multi-reference prediction or hierarchical B. */
typedef struct {
  size_t candidate_bytes[4][2], reference_frames[4], reference_trials;
  unsigned selected_refs, selected_weight;
  cats_h264_cabac_stats coding;
  cats_h264_weight_stats_v1486 weighting;
} cats_h264_multiref_stats_v1489;
static inline int cats_h264__multiref_encode1489(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned weight, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_multiref_stats_v1489 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs > 4 || weight > 2 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_multiref_stats_v1489 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 1; nr <= 4; nr++) {
    if (refs && refs != nr)continue;
    for (unsigned wt = 0; wt < 2; wt++) {
      if (weight < 2 && weight != wt)continue;
      cats_h264_cabac_stats cs;
      cats_h264_weight_stats_v1486 ws;
      size_t counts[4], trials = 0;
      rc = cats_h264__encode_cabac1489(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, &cs, wt ? 7u : 3u, 0, 0, NULL, &ws, nr, counts, &trials);
      if (rc)goto done;
      if (mux) {
        rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
        free(es);
        es = NULL;
        if (rc)goto done;
      } else {
        trial = es;
        es = NULL;
        tn = en;
      }
      st.candidate_bytes[nr - 1][wt] = tn;
      if (tn < bn) {
        free(best);
        best = trial;
        trial = NULL;
        bn = tn;
        st.selected_refs = nr;
        st.selected_weight = wt;
        st.coding = cs;
        st.weighting = ws;
        memcpy(st.reference_frames, counts, sizeof(counts));
        st.reference_trials = trials;
      }
      free(trial);
      trial = NULL;
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_multiref_v1489(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned weight, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_multiref_stats_v1489 *stats)
{
  return cats_h264__multiref_encode1489(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, refs, weight, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_multiref_v1489(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned weight, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_multiref_stats_v1489 *stats)
{
  return cats_h264__multiref_encode1489(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, refs, weight, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_stream_v1475 base;
  unsigned qp, refs, weight;
} cats_h264_fmp4_cabac_multiref_stream_v1489;
static inline int cats_h264_fmp4_cabac_multiref_init_v1489(cats_h264_fmp4_cabac_multiref_stream_v1489 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned weight, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (!sink || !refs || refs > 4 || weight > 1 || radius > 32 || error > 255 || qp > 51 || !cats_h264__mp4_config1474(w, h, 1, gop, fps_num, fps_den))return -1;
  s->base.sink = sink;
  s->base.ctx = ctx;
  s->base.width = w;
  s->base.height = h;
  s->base.gop = gop;
  s->base.radius = radius;
  s->base.max_error = error;
  s->base.fps_num = fps_num;
  s->base.fps_den = fps_den;
  s->base.byte_limit = maximum_bytes;
  s->base.state = 1;
  s->qp = qp;
  s->refs = refs;
  s->weight = weight;
  return 0;
}
static inline int cats_h264_fmp4_cabac_multiref_push_v1489(cats_h264_fmp4_cabac_multiref_stream_v1489 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_multiref_stats_v1489 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_multiref_stats_v1489 st;
  int rc = cats_h264_encode_video_cabac_multiref_v1489(input, input_bytes, stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, s->refs, s->weight, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_multiref_finish_v1489(cats_h264_fmp4_cabac_multiref_stream_v1489 *s)
{
  return s ? cats_h264_fmp4_finish_v1475(&s->base) : -1;
}

/* v1490: multiple simultaneously active short-term L0 pictures, standard
 * ref_idx_l0 for every macroblock partition/8x8 group. Fixed modes:
 * 0=unweighted, 1=weighted, 3=unweighted+filter, 4=weighted+filter.
 * mode 2 compares fixed modes and v1489 slice-reference candidates;
 * refs=0 compares DPB depths 1..4. fMP4 requires fixed mode and depth. */
typedef struct {
  size_t candidate_bytes[4][5], legacy_bytes[4][2];
  size_t reference_partitions[4], reference_frames[4], reference_trials, mixed_reference_blocks;
  unsigned selected_refs, selected_mode, selected_legacy;
  cats_h264_cabac_stats coding;
  cats_h264_weight_stats_v1486 weighting;
} cats_h264_localref_stats_v1490;
static inline int cats_h264__localrefs_encode1490(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_localref_stats_v1490 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs > 4 || mode > 4 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_localref_stats_v1490 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 1; nr <= 4; nr++) {
    if (refs && refs != nr)continue;
    /* Include legacy candidates in mode 2, preserving the best old output. */
    for (unsigned candidate = 0; candidate < 6; candidate++) {
      unsigned legacy = candidate < 2, m = candidate < 2 ? candidate : candidate < 4 ? candidate - 2 : candidate - 1;
      if (mode != 2 && (legacy || m != mode))continue;
      unsigned weighted = m == 1 || m == 4, filter = m >= 3;
      cats_h264_cabac_stats cs;
      cats_h264_weight_stats_v1486 ws;
      size_t counts[4], trials = 0, mixed = 0;
      rc = cats_h264__encode_cabac1490(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, &cs, weighted ? 7u : 3u, 0, 0, NULL, &ws, nr, counts, &trials, legacy ? 0u : filter ? 2u : 1u, &mixed);
      if (rc == -3 && filter && (mode == 2 || !refs))continue;
      if (rc)goto done;
      if (mux) {
        rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
        free(es);
        es = NULL;
        if (rc)goto done;
      } else {
        trial = es;
        es = NULL;
        tn = en;
      }
      if (legacy)st.legacy_bytes[nr - 1][m] = tn;
      else st.candidate_bytes[nr - 1][m] = tn;
      if (tn < bn) {
        free(best);
        best = trial;
        trial = NULL;
        bn = tn;
        st.selected_refs = nr;
        st.selected_mode = m;
        st.selected_legacy = legacy;
        st.coding = cs;
        st.weighting = ws;
        st.reference_trials = trials;
        st.mixed_reference_blocks = mixed;
        memset(st.reference_frames, 0, sizeof(st.reference_frames));
        memset(st.reference_partitions, 0, sizeof(st.reference_partitions));
        memcpy(legacy ? st.reference_frames : st.reference_partitions, counts, sizeof(counts));
      }
      free(trial);
      trial = NULL;
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_localrefs_v1490(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_localref_stats_v1490 *stats)
{
  return cats_h264__localrefs_encode1490(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, refs, mode, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_localrefs_v1490(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_localref_stats_v1490 *stats)
{
  return cats_h264__localrefs_encode1490(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, refs, mode, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_stream_v1475 base;
  unsigned qp, refs, mode;
} cats_h264_fmp4_cabac_localrefs_stream_v1490;
static inline int cats_h264_fmp4_cabac_localrefs_init_v1490(cats_h264_fmp4_cabac_localrefs_stream_v1490 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (!sink || !refs || refs > 4 || mode > 4 || mode == 2 || radius > 32 || error > 255 || qp > 51 || !cats_h264__mp4_config1474(w, h, 1, gop, fps_num, fps_den))return -1;
  s->base.sink = sink;
  s->base.ctx = ctx;
  s->base.width = w;
  s->base.height = h;
  s->base.gop = gop;
  s->base.radius = radius;
  s->base.max_error = error;
  s->base.fps_num = fps_num;
  s->base.fps_den = fps_den;
  s->base.byte_limit = maximum_bytes;
  s->base.state = 1;
  s->qp = qp;
  s->refs = refs;
  s->mode = mode;
  return 0;
}
static inline int cats_h264_fmp4_cabac_localrefs_push_v1490(cats_h264_fmp4_cabac_localrefs_stream_v1490 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_localref_stats_v1490 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den || s->base.frames > UINT64_MAX - frames)return -1;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_localref_stats_v1490 st;
  int rc = cats_h264_encode_video_cabac_localrefs_v1490(input, input_bytes, stride, s->base.width, s->base.height, frames, s->base.gop, s->base.radius, s->base.max_error, s->qp, s->refs, s->mode, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(&s->base, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_localrefs_finish_v1490(cats_h264_fmp4_cabac_localrefs_stream_v1490 *s)
{
  return s ? cats_h264_fmp4_finish_v1475(&s->base) : -1;
}

/* v1491: B-slice selection of one active L0 picture from a sliding-window
 * DPB of 2..4 anchors (including the future L1 anchor). Trial every retained
 * past anchor; the smallest escaped NAL wins. P anchors reference the nearest
 * previous anchor. Older L0 selection uses spatial direct only: the future
 * P picture's co-located motion references the nearest past anchor, not the
 * reordered older anchor. No private syntax. Modes match v1488 (0..5 fixed,
 * 6 auto); refs=0 compares 2..4; filter=1 enables filtered candidates. */
typedef struct {
  size_t candidate_bytes[3][6][2], b_reference_frames[3], b_reference_trials;
  unsigned selected_refs, selected_mode, selected_filter;
  cats_h264_cabac_b_stats_v1481 coding;
  cats_h264_weight_stats_v1486 p_coding;
} cats_h264_bref_stats_v1491;
static inline int cats_h264__brefs_encode1491(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_bref_stats_v1491 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs == 1 || refs > 4 || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_bref_stats_v1491 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 2; nr <= 4; nr++) {
    if (refs && nr != refs)continue;
    for (unsigned m = 0; m < 6; m++) {
      if (mode != 6 && m != mode)continue;
      for (unsigned f = 0; f <= filter; f++) {
        if (mode != 6 && f != filter)continue;
        cats_h264_cabac_b_stats_v1481 cs;
        cats_h264_weight_stats_v1486 ps;
        size_t counts[4], trials = 0;
        unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
        rc = cats_h264__encode_cabac1490(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps, nr, counts, &trials, 0, NULL);
        if (rc == -3 && (mode == 6 || !refs))continue;
        if (rc)goto done;
        if (mux) {
          rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
          free(es);
          es = NULL;
          if (rc)goto done;
        } else {
          trial = es;
          es = NULL;
          tn = en;
        }
        st.candidate_bytes[nr - 2][m][f] = tn;
        if (tn < bn) {
          free(best);
          best = trial;
          trial = NULL;
          bn = tn;
          st.selected_refs = nr;
          st.selected_mode = m;
          st.selected_filter = f;
          st.coding = cs;
          st.p_coding = ps;
          memcpy(st.b_reference_frames, counts, sizeof(st.b_reference_frames));
          st.b_reference_trials = trials;
        }
        free(trial);
        trial = NULL;
      }
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_brefs_v1491(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_bref_stats_v1491 *stats)
{
  return cats_h264__brefs_encode1491(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_brefs_v1491(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_bref_stats_v1491 *stats)
{
  return cats_h264__brefs_encode1491(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned refs, mode, filter;
} cats_h264_fmp4_cabac_brefs_stream_v1491;
static inline int cats_h264_fmp4_cabac_brefs_init_v1491(cats_h264_fmp4_cabac_brefs_stream_v1491 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 2 || refs > 4 || mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->refs = refs;
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_brefs_push_v1491(cats_h264_fmp4_cabac_brefs_stream_v1491 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_bref_stats_v1491 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_bref_stats_v1491 st;
  int rc = cats_h264_encode_video_cabac_brefs_v1491(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_brefs_finish_v1491(cats_h264_fmp4_cabac_brefs_stream_v1491 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1492: one Main Profile GOP with P partition-level L0 references and B
 * slice-level past reference selection plus optional multiple-active L0
 * explicit 16x16 B prediction when B weights are off. B spatial direct only in local-P
 * path, including colocated nonzero reference indices.
 * Fixed configurations use local P; auto retains legacy candidates. */
typedef struct {
  size_t candidate_bytes[3][6][2][2], b_reference_frames[3], p_reference_uses[4], reference_trials, mixed_p_blocks, b_multi_frames, b_multi_reference_uses[3];
  unsigned selected_refs, selected_mode, selected_filter, selected_local;
  cats_h264_cabac_b_stats_v1481 coding;
  cats_h264_weight_stats_v1486 p_coding;
} cats_h264_pbref_stats_v1492;
static inline int cats_h264__pbrefs_encode1492(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs == 1 || refs > 4 || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_pbref_stats_v1492 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 2; nr <= 4; nr++) {
    if (refs && nr != refs)continue;
    for (unsigned m = 0; m < 6; m++) {
      if (mode != 6 && m != mode)continue;
      for (unsigned f = 0; f <= filter; f++) {
        if (mode != 6 && f != filter)continue;
        for (unsigned local = 0; local <= 1; local++) {
          if (!local && mode != 6 && refs)continue;
          cats_h264_cabac_b_stats_v1481 cs;
          cats_h264_weight_stats_v1486 ps;
          size_t counts[4], bc[3], bm[4], trials = 0, mixed = 0;
          unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
          rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps, nr, counts, &trials, local, &mixed, bc, bm);
          if (rc == -3 && (mode == 6 || !refs))continue;
          if (rc)goto done;
          if (mux) {
            rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
            free(es);
            es = NULL;
            if (rc)goto done;
          } else {
            trial = es;
            es = NULL;
            tn = en;
          }
          st.candidate_bytes[nr - 2][m][f][local] = tn;
          if (tn < bn) {
            free(best);
            best = trial;
            trial = NULL;
            bn = tn;
            st.selected_refs = nr;
            st.selected_mode = m;
            st.selected_filter = f;
            st.coding = cs;
            st.p_coding = ps;
            st.selected_local = local;
            memcpy(st.b_reference_frames, bc, sizeof(st.b_reference_frames));
            memcpy(st.p_reference_uses, counts, sizeof(st.p_reference_uses));
            st.reference_trials = trials;
            st.mixed_p_blocks = mixed;
            st.b_multi_frames = bm[0];
            memcpy(st.b_multi_reference_uses, bm + 1, sizeof(st.b_multi_reference_uses));
          }
          free(trial);
          trial = NULL;
        }
      }
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_pbrefs_v1492(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1492(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_pbrefs_v1492(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1492(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned refs, mode, filter;
} cats_h264_fmp4_cabac_pbrefs_stream_v1492;
static inline int cats_h264_fmp4_cabac_pbrefs_init_v1492(cats_h264_fmp4_cabac_pbrefs_stream_v1492 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 2 || refs > 4 || mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->refs = refs;
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_push_v1492(cats_h264_fmp4_cabac_pbrefs_stream_v1492 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_pbref_stats_v1492 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_pbref_stats_v1492 st;
  int rc = cats_h264_encode_video_cabac_pbrefs_v1492(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_finish_v1492(cats_h264_fmp4_cabac_pbrefs_stream_v1492 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1493 opt-in: multi-active B partition candidates; legacy API unchanged. */
typedef cats_h264_pbref_stats_v1492 cats_h264_pbref_stats_v1493;
static inline int cats_h264__pbrefs_encode1493(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs == 1 || refs > 4 || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_pbref_stats_v1492 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 2; nr <= 4; nr++) {
    if (refs && nr != refs)continue;
    for (unsigned m = 0; m < 6; m++) {
      if (mode != 6 && m != mode)continue;
      for (unsigned f = 0; f <= filter; f++) {
        if (mode != 6 && f != filter)continue;
        for (unsigned local = 0; local <= 1; local++) {
          if (!local && mode != 6 && refs)continue;
          cats_h264_cabac_b_stats_v1481 cs;
          cats_h264_weight_stats_v1486 ps;
          size_t counts[4], bc[3], bm[4], trials = 0, mixed = 0;
          unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
          rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps, nr, counts, &trials, local ? 3u : 0u, &mixed, bc, bm);
          if (rc == -3 && (mode == 6 || !refs))continue;
          if (rc)goto done;
          if (mux) {
            rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
            free(es);
            es = NULL;
            if (rc)goto done;
          } else {
            trial = es;
            es = NULL;
            tn = en;
          }
          st.candidate_bytes[nr - 2][m][f][local] = tn;
          if (tn < bn) {
            free(best);
            best = trial;
            trial = NULL;
            bn = tn;
            st.selected_refs = nr;
            st.selected_mode = m;
            st.selected_filter = f;
            st.coding = cs;
            st.p_coding = ps;
            st.selected_local = local;
            memcpy(st.b_reference_frames, bc, sizeof(st.b_reference_frames));
            memcpy(st.p_reference_uses, counts, sizeof(st.p_reference_uses));
            st.reference_trials = trials;
            st.mixed_p_blocks = mixed;
            st.b_multi_frames = bm[0];
            memcpy(st.b_multi_reference_uses, bm + 1, sizeof(st.b_multi_reference_uses));
          }
          free(trial);
          trial = NULL;
        }
      }
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_pbrefs_v1493(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1493(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_pbrefs_v1493(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1493(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned refs, mode, filter;
} cats_h264_fmp4_cabac_pbrefs_stream_v1493;
static inline int cats_h264_fmp4_cabac_pbrefs_init_v1493(cats_h264_fmp4_cabac_pbrefs_stream_v1493 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 2 || refs > 4 || mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->refs = refs;
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_push_v1493(cats_h264_fmp4_cabac_pbrefs_stream_v1493 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_pbref_stats_v1492 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_pbref_stats_v1492 st;
  int rc = cats_h264_encode_video_cabac_pbrefs_v1493(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_finish_v1493(cats_h264_fmp4_cabac_pbrefs_stream_v1493 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1494 opt-in: multi-active B spatial direct/skip candidates; legacy API unchanged. */
typedef cats_h264_pbref_stats_v1492 cats_h264_pbref_stats_v1494;
static inline int cats_h264__pbrefs_encode1494(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs == 1 || refs > 4 || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_pbref_stats_v1492 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 2; nr <= 4; nr++) {
    if (refs && nr != refs)continue;
    for (unsigned m = 0; m < 6; m++) {
      if (mode != 6 && m != mode)continue;
      for (unsigned f = 0; f <= filter; f++) {
        if (mode != 6 && f != filter)continue;
        for (unsigned local = 0; local <= 1; local++) {
          if (!local && mode != 6 && refs)continue;
          cats_h264_cabac_b_stats_v1481 cs;
          cats_h264_weight_stats_v1486 ps;
          size_t counts[4], bc[3], bm[4], trials = 0, mixed = 0;
          unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
          rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps, nr, counts, &trials, local ? 4u : 0u, &mixed, bc, bm);
          if (rc == -3 && (mode == 6 || !refs))continue;
          if (rc)goto done;
          if (mux) {
            rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
            free(es);
            es = NULL;
            if (rc)goto done;
          } else {
            trial = es;
            es = NULL;
            tn = en;
          }
          st.candidate_bytes[nr - 2][m][f][local] = tn;
          if (tn < bn) {
            free(best);
            best = trial;
            trial = NULL;
            bn = tn;
            st.selected_refs = nr;
            st.selected_mode = m;
            st.selected_filter = f;
            st.coding = cs;
            st.p_coding = ps;
            st.selected_local = local;
            memcpy(st.b_reference_frames, bc, sizeof(st.b_reference_frames));
            memcpy(st.p_reference_uses, counts, sizeof(st.p_reference_uses));
            st.reference_trials = trials;
            st.mixed_p_blocks = mixed;
            st.b_multi_frames = bm[0];
            memcpy(st.b_multi_reference_uses, bm + 1, sizeof(st.b_multi_reference_uses));
          }
          free(trial);
          trial = NULL;
        }
      }
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_pbrefs_v1494(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1494(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_pbrefs_v1494(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1494(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned refs, mode, filter;
} cats_h264_fmp4_cabac_pbrefs_stream_v1494;
static inline int cats_h264_fmp4_cabac_pbrefs_init_v1494(cats_h264_fmp4_cabac_pbrefs_stream_v1494 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 2 || refs > 4 || mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->refs = refs;
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_push_v1494(cats_h264_fmp4_cabac_pbrefs_stream_v1494 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_pbref_stats_v1492 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_pbref_stats_v1492 st;
  int rc = cats_h264_encode_video_cabac_pbrefs_v1494(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_finish_v1494(cats_h264_fmp4_cabac_pbrefs_stream_v1494 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1495 opt-in: multi-active B mixed direct 8x8 candidates; legacy API unchanged. */
typedef cats_h264_pbref_stats_v1492 cats_h264_pbref_stats_v1495;
static inline int cats_h264__pbrefs_encode1495(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs == 1 || refs > 4 || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_pbref_stats_v1492 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 2; nr <= 4; nr++) {
    if (refs && nr != refs)continue;
    for (unsigned m = 0; m < 6; m++) {
      if (mode != 6 && m != mode)continue;
      for (unsigned f = 0; f <= filter; f++) {
        if (mode != 6 && f != filter)continue;
        for (unsigned local = 0; local <= 1; local++) {
          if (!local && mode != 6 && refs)continue;
          cats_h264_cabac_b_stats_v1481 cs;
          cats_h264_weight_stats_v1486 ps;
          size_t counts[4], bc[3], bm[4], trials = 0, mixed = 0;
          unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
          rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps, nr, counts, &trials, local ? 5u : 0u, &mixed, bc, bm);
          if (rc == -3 && (mode == 6 || !refs))continue;
          if (rc)goto done;
          if (mux) {
            rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
            free(es);
            es = NULL;
            if (rc)goto done;
          } else {
            trial = es;
            es = NULL;
            tn = en;
          }
          st.candidate_bytes[nr - 2][m][f][local] = tn;
          if (tn < bn) {
            free(best);
            best = trial;
            trial = NULL;
            bn = tn;
            st.selected_refs = nr;
            st.selected_mode = m;
            st.selected_filter = f;
            st.coding = cs;
            st.p_coding = ps;
            st.selected_local = local;
            memcpy(st.b_reference_frames, bc, sizeof(st.b_reference_frames));
            memcpy(st.p_reference_uses, counts, sizeof(st.p_reference_uses));
            st.reference_trials = trials;
            st.mixed_p_blocks = mixed;
            st.b_multi_frames = bm[0];
            memcpy(st.b_multi_reference_uses, bm + 1, sizeof(st.b_multi_reference_uses));
          }
          free(trial);
          trial = NULL;
        }
      }
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_pbrefs_v1495(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1495(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_pbrefs_v1495(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1495(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned refs, mode, filter;
} cats_h264_fmp4_cabac_pbrefs_stream_v1495;
static inline int cats_h264_fmp4_cabac_pbrefs_init_v1495(cats_h264_fmp4_cabac_pbrefs_stream_v1495 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 2 || refs > 4 || mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->refs = refs;
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_push_v1495(cats_h264_fmp4_cabac_pbrefs_stream_v1495 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_pbref_stats_v1492 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_pbref_stats_v1492 st;
  int rc = cats_h264_encode_video_cabac_pbrefs_v1495(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_finish_v1495(cats_h264_fmp4_cabac_pbrefs_stream_v1495 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1496 opt-in: multi-active B temporal direct candidates; legacy API unchanged. */
typedef cats_h264_pbref_stats_v1492 cats_h264_pbref_stats_v1496;
static inline int cats_h264__pbrefs_encode1496(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs == 1 || refs > 4 || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_pbref_stats_v1492 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 2; nr <= 4; nr++) {
    if (refs && nr != refs)continue;
    for (unsigned m = 0; m < 6; m++) {
      if (mode != 6 && m != mode)continue;
      for (unsigned f = 0; f <= filter; f++) {
        if (mode != 6 && f != filter)continue;
        for (unsigned local = 0; local <= 1; local++) {
          if (!local && mode != 6 && refs)continue;
          cats_h264_cabac_b_stats_v1481 cs;
          cats_h264_weight_stats_v1486 ps;
          size_t counts[4], bc[3], bm[4], trials = 0, mixed = 0;
          unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
          rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps, nr, counts, &trials, local ? 6u : 0u, &mixed, bc, bm);
          if (rc == -3 && (mode == 6 || !refs))continue;
          if (rc)goto done;
          if (mux) {
            rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
            free(es);
            es = NULL;
            if (rc)goto done;
          } else {
            trial = es;
            es = NULL;
            tn = en;
          }
          st.candidate_bytes[nr - 2][m][f][local] = tn;
          if (tn < bn) {
            free(best);
            best = trial;
            trial = NULL;
            bn = tn;
            st.selected_refs = nr;
            st.selected_mode = m;
            st.selected_filter = f;
            st.coding = cs;
            st.p_coding = ps;
            st.selected_local = local;
            memcpy(st.b_reference_frames, bc, sizeof(st.b_reference_frames));
            memcpy(st.p_reference_uses, counts, sizeof(st.p_reference_uses));
            st.reference_trials = trials;
            st.mixed_p_blocks = mixed;
            st.b_multi_frames = bm[0];
            memcpy(st.b_multi_reference_uses, bm + 1, sizeof(st.b_multi_reference_uses));
          }
          free(trial);
          trial = NULL;
        }
      }
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_pbrefs_v1496(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1496(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_pbrefs_v1496(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1492 *stats)
{
  return cats_h264__pbrefs_encode1496(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned refs, mode, filter;
} cats_h264_fmp4_cabac_pbrefs_stream_v1496;
static inline int cats_h264_fmp4_cabac_pbrefs_init_v1496(cats_h264_fmp4_cabac_pbrefs_stream_v1496 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 2 || refs > 4 || mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->refs = refs;
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_push_v1496(cats_h264_fmp4_cabac_pbrefs_stream_v1496 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_pbref_stats_v1492 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_pbref_stats_v1492 st;
  int rc = cats_h264_encode_video_cabac_pbrefs_v1496(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_finish_v1496(cats_h264_fmp4_cabac_pbrefs_stream_v1496 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1497 opt-in: multi-active B L0/L1 explicit candidates; legacy API unchanged. */
typedef struct {
  cats_h264_pbref_stats_v1492 base;
  size_t l1_multi_frames, l1_reference_uses[4];
} cats_h264_pbref_stats_v1497;
static inline int cats_h264__pbrefs_encode1497(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1497 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || refs == 1 || refs > 4 || mode > 6 || filter > 1 || gop < 3 || gop > 16 || bframes > 3 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = SIZE_MAX, en = 0, tn = 0;
  int rc = -3;
  cats_h264_pbref_stats_v1497 result;
  memset(&result, 0, sizeof(result));
  cats_h264_pbref_stats_v1492 st;
  memset(&st, 0, sizeof(st));
  for (unsigned nr = 2; nr <= 4; nr++) {
    if (refs && nr != refs)continue;
    for (unsigned m = 0; m < 6; m++) {
      if (mode != 6 && m != mode)continue;
      for (unsigned f = 0; f <= filter; f++) {
        if (mode != 6 && f != filter)continue;
        for (unsigned local = 0; local <= 1; local++) {
          if (!local && mode != 6 && refs)continue;
          cats_h264_cabac_b_stats_v1481 cs;
          cats_h264_weight_stats_v1486 ps;
          size_t counts[4], bc[3], bm[9] = {0}, trials = 0, mixed = 0;
          unsigned path = m >= 3 ? 15 + 2 * (m - 3) + f : m ? 9 + 2 * m + f : 5 + f;
          rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, NULL, path, bframes, 1, &cs, &ps, nr, counts, &trials, local ? 7u : 0u, &mixed, bc, bm);
          if (rc == -3 && (mode == 6 || !refs))continue;
          if (rc)goto done;
          if (mux) {
            rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
            free(es);
            es = NULL;
            if (rc)goto done;
          } else {
            trial = es;
            es = NULL;
            tn = en;
          }
          st.candidate_bytes[nr - 2][m][f][local] = tn;
          if (tn < bn) {
            free(best);
            best = trial;
            trial = NULL;
            bn = tn;
            st.selected_refs = nr;
            st.selected_mode = m;
            st.selected_filter = f;
            st.coding = cs;
            st.p_coding = ps;
            st.selected_local = local;
            memcpy(st.b_reference_frames, bc, sizeof(st.b_reference_frames));
            memcpy(st.p_reference_uses, counts, sizeof(st.p_reference_uses));
            st.reference_trials = trials;
            st.mixed_p_blocks = mixed;
            st.b_multi_frames = bm[0];
            memcpy(st.b_multi_reference_uses, bm + 1, sizeof(st.b_multi_reference_uses));
            result.l1_multi_frames = bm[4];
            memcpy(result.l1_reference_uses, bm + 5, sizeof(result.l1_reference_uses));
          }
          free(trial);
          trial = NULL;
        }
      }
    }
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  result.base = st;
  if (stats) * stats = result;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_pbrefs_v1497(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1497 *stats)
{
  return cats_h264__pbrefs_encode1497(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_pbrefs_v1497(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_pbref_stats_v1497 *stats)
{
  return cats_h264__pbrefs_encode1497(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, refs, mode, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned refs, mode, filter;
} cats_h264_fmp4_cabac_pbrefs_stream_v1497;
static inline int cats_h264_fmp4_cabac_pbrefs_init_v1497(cats_h264_fmp4_cabac_pbrefs_stream_v1497 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 2 || refs > 4 || mode > 5 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, gop, bframes, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->refs = refs;
    s->mode = mode;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_push_v1497(cats_h264_fmp4_cabac_pbrefs_stream_v1497 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_pbref_stats_v1497 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop || s->base.base.sequence == UINT32_MAX || s->base.base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.base.fps_den || s->base.base.frames > UINT64_MAX - frames)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t en = 0;
  cats_h264_pbref_stats_v1497 st;
  int rc = cats_h264_encode_video_cabac_pbrefs_v1497(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->filter, 0, &es, &en, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, en, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_pbrefs_finish_v1497(cats_h264_fmp4_cabac_pbrefs_stream_v1497 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}

/* v1498: bounded closed-GOP hierarchical B. I0, P(last), B(mid, ref),
 * remaining B leaves. Reuse the native CABAC anchor and B slice engines.
 * The reference B is retained in a three-picture DPB until the next IDR. */
typedef struct {
  size_t hierarchical_gops, flat_gops, reference_b_frames, leaf_b_frames, flat_bytes, selected_bytes, future_multi_slices, future_second_uses, future_partition_blocks;
} cats_h264_hier_stats_v1498;
static inline int cats_h264__hier_rb1498(const cats_h264__mp4_sample1474 *s, uint8_t *rb, size_t cap, size_t *n)
{
  return s->len < 2 || s->len - 1 > cap || cats_h264__cab_unescape1478(s->nal + 1, s->len - 1, rb, n) ? -1 : 0;
}
static inline int cats_h264__hier_mode1498(unsigned mode, unsigned filter)
{
  return mode >= 3 ? (int)(15 + 2 * (mode - 3) + filter) : mode ? (int)(9 + 2 * mode + filter) : (int)(5 + filter);
}
static inline int cats_h264_encode_video_cabac_hier_v1498(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, unsigned automatic, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_hier_stats_v1498 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !input || !frames || frames > UINT32_MAX || frames > SIZE_MAX / sizeof(cats_h264__mp4_sample1474) || !w || !h || w > 3840 || h > 2160 || (w & 1) || (h & 1) || radius > 32 || error > 255 || qp > 51 || mode > 5 || filter > 1 || automatic > 1)return -1;
  size_t fb = (size_t)w * h * 3 / 2;
  if (stride < fb || input_bytes < fb || frames - 1 > (input_bytes - fb) / stride)return -1;
  size_t blocks = (size_t)((w + 15) / 16) * ((h + 15) / 16), full = blocks * 384, rbcap = blocks * 1536 + 512, nalcap = rbcap + rbcap / 2 + 128;
  uint8_t *flat = NULL,*out = NULL,*group = NULL,*pic = NULL,*rb = NULL,*nal = NULL,*nz = NULL;
  cats_h264__cabmb1478 *mb = NULL;
  cats_h264__mv1373 *col = NULL;
  cats_h264__mp4_sample1474 *idx = NULL;
  size_t fn = 0, used = 0, cap = 0, gcap = 0;
  int rc;
  cats_h264_hier_stats_v1498 result = {0, 0, 0, 0, 0, 0, 0, 0, 0};
  const uint8_t *sps = NULL,*pps = NULL,*begin = NULL;
  size_t sn = 0, pn = 0;
  unsigned delay = 0;
  uint64_t payload = 0;
  rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, 5, radius, error, qp, 0, &flat, &fn, NULL, (unsigned)cats_h264__hier_mode1498(mode, filter), 3, 1, NULL, NULL, 3, NULL, NULL, 0, NULL, NULL, NULL);
  if (rc)goto done;
  result.flat_bytes = fn;
  rc = -2;
  idx = (cats_h264__mp4_sample1474*)malloc(frames * sizeof(*idx));
  pic = (uint8_t*)malloc(4 * full);
  rb = (uint8_t*)malloc(rbcap);
  nal = (uint8_t*)malloc(nalcap);
  nz = (uint8_t*)malloc(blocks * 40);
  mb = (cats_h264__cabmb1478*)malloc(blocks * sizeof(*mb));
  col = (cats_h264__mv1373*)malloc(blocks * 32 * sizeof(*col));
  if (!idx || !pic || !rb || !nal || !nz || !mb || !col)goto done;
  if (cats_h264__mp4_index_flat1498(flat, fn, idx, frames, 5, &sps, &sn, &pps, &pn, &delay, &payload)) {
    rc = -1;
    goto done;
  }
  begin = flat;
  for (size_t base = 0; base < frames;) {
    size_t count = frames - base;
    if (count > 5)count = 5;
    const uint8_t *end = idx[base + count - 1].nal + idx[base + count - 1].len;
    size_t oldn = (size_t)(end - begin), gn = 0;
    unsigned accepted = 0;
    size_t future_slices = 0, future_uses = 0, future_parts = 0;
    rc = 0;
    if (count >= 4) {
      unsigned last = (unsigned)count - 1, mid = last / 2;
      size_t rn = 0;
      uint8_t *i0 = pic,*p1 = pic + full,*br = pic + 2 * full,*leaf = pic + 3 * full;
      cats_h264__mv1373 *bc = col + blocks * 16;
      rc = -1;
      if (cats_h264__hier_rb1498(idx + base, rb, rbcap, &rn) || cats_h264__cab_slice1490(rb, rn, 0, 0, (unsigned)((base / 5) & 1), NULL, i0, w, h, nz, mb, col, 1, 0, 0, 1, NULL, 1) || cats_h264__hier_rb1498(idx + base + 1, rb, rbcap, &rn) || cats_h264__cab_slice1490(rb, rn, 1, 1, 0, i0, p1, w, h, nz, mb, col, 1, last * 2, mode / 3, 1, NULL, 1))goto done;
      rc = -2;
      if (cats_h264__append1373(&group, &gn, &gcap, begin, (size_t)(idx[base + 2].nal - 10 - begin), 0))goto done;
      cats_h264_cabac_b_stats_v1481 st;
      memset(&st, 0, sizeof(st));
      for (unsigned step = 0; step < last - 1; step++) {
        unsigned t = step == 0 ? mid : step == 1 ? (count == 4 ? 2u : 1u) : 3u, isref = step == 0, lo = t < mid || isref ? 0 : mid, hi = t > mid || isref ? last : mid;
        const uint8_t *l = lo ? br : i0,*r = hi == last ? p1 : br;
        const cats_h264__mv1373 *cv = hi == last ? col : bc;
        uint8_t *dest = isref ? br : leaf;
        cats_h264__bits bw = {rb, rbcap, 0, 0};
        size_t leaf_begin = gn;
        cats_h264_cabac_b_stats_v1481 before = st;
        rc = cats_h264__cab_bslice1498(&bw, NULL, input + (base + t) * stride, l, r, cv, dest, w, h, isref ? 2u : 3u, t * 2, (t - lo) * 2, (hi - lo) * 2, radius, error, qp, 1, filter ? 3u : 2u, &st, mode % 3, 1, NULL, 1, NULL, 0, NULL, 1, NULL, 0, isref, isref ? bc : NULL, NULL, 0);
        if (rc)break;
        size_t nn = 0;
        if (cats_h264__nal(nal, nalcap, &nn, 1, rb, bw.pos / 8)) {
          rc = -2;
          break;
        }
        nal[4] = (uint8_t)(isref ? 0x61 : 1);
        static const uint8_t aud[] = {0, 0, 0, 1, 9, 0x50};
        if (cats_h264__append1373(&group, &gn, &gcap, aud, sizeof(aud), 0) || cats_h264__append1373(&group, &gn, &gcap, nal, nn, 0)) {
          rc = -2;
          break;
        }
        if (!isref && t < mid) { /* L1[0]=mid B, L1[1]=last P; both are future pictures. */
          const uint8_t *pl[1] = {l};
          unsigned pp[1] = {lo * 2};
          size_t lc1[4];
          cats_h264__bits wb = {rb, rbcap, 0, 0};
          cats_h264_cabac_b_stats_v1481 trial = before;
          int e = cats_h264__cab_bslice1498(&wb, NULL, input + (base + t) * stride, l, r, cv, dest, w, h, 3, t * 2, (t - lo) * 2, (hi - lo) * 2, radius, error, qp, 1, filter ? 3u : 2u, &trial, mode % 3, 1, pl, 1, NULL, 3, pp, 2, lc1, 0, 0, NULL, p1, last * 2);
          if (e && e != -3) {
            rc = e;
            break;
          }
          if (!e) {
            size_t tn = 0;
            if (cats_h264__nal(nal, nalcap, &tn, 1, rb, wb.pos / 8)) {
              rc = -2;
              break;
            }
            if (tn < nn) {
              nal[4] = 1;
              gn = leaf_begin;
              if (cats_h264__append1373(&group, &gn, &gcap, aud, sizeof(aud), 0) || cats_h264__append1373(&group, &gn, &gcap, nal, tn, 0)) {
                rc = -2;
                break;
              }
              st = trial;
              future_slices++;
              future_uses += lc1[1];
              future_parts += trial.b_partition_blocks[0] + trial.b_partition_blocks[1] + trial.b_partition_blocks[2] - before.b_partition_blocks[0] - before.b_partition_blocks[1] - before.b_partition_blocks[2];
            }
          }
        }
      }
      if (rc && (!automatic || rc != -3))goto done;
      accepted = !rc && (!automatic || gn < oldn);
    }
    const uint8_t *src = accepted ? group : begin;
    size_t nn = accepted ? gn : oldn;
    if (maximum_bytes && (used > maximum_bytes || nn > maximum_bytes - used)) {
      rc = -3;
      goto done;
    }
    if (cats_h264__append1373(&out, &used, &cap, src, nn, 0)) {
      rc = -2;
      goto done;
    }
    if (accepted) {
      result.hierarchical_gops++;
      result.reference_b_frames++;
      result.leaf_b_frames += count - 3;
      result.future_multi_slices += future_slices;
      result.future_second_uses += future_uses;
      result.future_partition_blocks += future_parts;
    } else result.flat_gops++;
    base += count;
    begin = end;
  }
  result.selected_bytes = used;
  *output = out;
  out = NULL;
  *size = used;
  if (stats) * stats = result;
  rc = 0;
done: free(flat);
  free(out);
  free(group);
  free(pic);
  free(rb);
  free(nal);
  free(nz);
  free(mb);
  free(col);
  free(idx);
  return rc;
}
static inline int cats_h264_encode_mp4_cabac_hier_v1498(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, unsigned automatic, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_hier_stats_v1498 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !cats_h264__mp4_config1474(w, h, frames, 5, fps_num, fps_den))return -1;
  uint8_t *es = NULL,*best = NULL,*flat = NULL;
  size_t n = 0, bn = 0, fn = 0;
  cats_h264_hier_stats_v1498 st;
  int rc = cats_h264_encode_video_cabac_hier_v1498(input, input_bytes, stride, w, h, frames, radius, error, qp, mode, filter, automatic, 0, &es, &n, &st);
  if (rc)goto done;
  rc = cats_h264__mp4_mux1474(es, n, w, h, frames, 5, fps_num, fps_den, 0, &best, &bn);
  free(es);
  es = NULL;
  if (rc)goto done;
  if (automatic && st.hierarchical_gops) {
    rc = cats_h264__encode_cabac1492(input, input_bytes, stride, w, h, frames, 5, radius, error, qp, 0, &es, &n, NULL, (unsigned)cats_h264__hier_mode1498(mode, filter), 3, 1, NULL, NULL, 3, NULL, NULL, 0, NULL, NULL, NULL);
    if (rc)goto done;
    rc = cats_h264__mp4_mux1474(es, n, w, h, frames, 5, fps_num, fps_den, 0, &flat, &fn);
    if (rc)goto done;
    if (fn <= bn) {
      free(best);
      best = flat;
      flat = NULL;
      bn = fn;
      st.hierarchical_gops = st.reference_b_frames = st.leaf_b_frames = st.future_multi_slices = st.future_second_uses = st.future_partition_blocks = 0;
      st.flat_gops = (frames - 1) / 5 + 1;
      st.selected_bytes = n;
    }
  }
  if (maximum_bytes && bn > maximum_bytes) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(es);
  free(best);
  free(flat);
  return rc;
}
typedef struct {
  cats_h264_fmp4_cabac_b_stream_v1481 base;
  unsigned mode, filter, automatic;
} cats_h264_fmp4_hier_stream_v1498;
static inline int cats_h264_fmp4_cabac_hier_init_v1498(cats_h264_fmp4_hier_stream_v1498 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned filter, unsigned automatic, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (mode > 5 || filter > 1 || automatic > 1)return -1;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&s->base, sink, ctx, w, h, 5, 3, radius, error, qp, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->mode = mode;
    s->filter = filter;
    s->automatic = automatic;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_hier_push_v1498(cats_h264_fmp4_hier_stream_v1498 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_hier_stats_v1498 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > 5)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_hier_stats_v1498 st;
  int rc = cats_h264_encode_video_cabac_hier_v1498(input, input_bytes, stride, b->width, b->height, frames, b->radius, b->max_error, s->base.qp, s->mode, s->filter, s->automatic, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1498(b, es, n, frames, 2);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_hier_finish_v1498(cats_h264_fmp4_hier_stream_v1498 *s)
{
  return s ? cats_h264_fmp4_cabac_b_finish_v1481(&s->base) : -1;
}
/* Decode only the closed schedule emitted above, including ordinary flat
 * groups selected by the size comparison. Never infer missing pictures. */
static inline int cats_h264_decode_video_cabac_hier_v1498(const uint8_t *input, size_t input_bytes, size_t max_output_bytes, size_t max_frames, uint8_t **output, size_t *size, unsigned *width, unsigned *height, size_t *frames)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (width) * width = 0;
  if (height) * height = 0;
  if (frames) * frames = 0;
  if (!input || !input_bytes || !output || !size || !width || !height || !frames)return -1;
  uint8_t *out = NULL,*pic = NULL,*rb = NULL,*nz = NULL,*visible = NULL;
  cats_h264__cabmb1478 *mb = NULL;
  cats_h264__mv1373 *col = NULL;
  size_t used = 0, cap = 0, total = 0, off = 0, ids = 0, blocks = 0, full = 0, rbcap = 0, fb = 0;
  unsigned w = 0, h = 0, mode = 0;
  int rc = -1;
  while (off < input_bytes) {
    size_t end = off, count = 0;
    while (end < input_bytes) {
      if (input_bytes - end < 6 || cats_h264__start(input + end, input_bytes - end) != 4 || input[end + 4] != 9)goto done;
      unsigned aud = input[end + 5];
      if (count && aud == 0x10)break;
      if (!count && aud != 0x10)goto done;
      if (++count > 5)goto done;
      end += 6;
      if (aud == 0x10) {
        for (unsigned k = 0; k < 2; k++) {
          if (input_bytes - end < 6 || cats_h264__start(input + end, input_bytes - end) != 4 || input[end + 4] != (k ? 0x68 : 0x67))goto done;
          end = cats_h264__nal_end1374(input, input_bytes, end + 5);
        }
      }
      if (input_bytes - end < 6 || cats_h264__start(input + end, input_bytes - end) != 4)goto done;
      end = cats_h264__nal_end1374(input, input_bytes, end + 5);
    }
    cats_h264__mp4_sample1474 idx[5];
    const uint8_t *sps = NULL,*pps = NULL;
    size_t sn = 0, pn = 0;
    unsigned delay = 0;
    uint64_t payload = 0;
    if (cats_h264__mp4_index1474(input + off, end - off, idx, count, 5, &sps, &sn, &pps, &pn, &delay, &payload))goto done;
    uint8_t tmp[256], hdr[256];
    size_t rn = 0, hn = 0;
    unsigned ww = 0, hh = 0, nr = 0;
    if (sn < 2 || sn - 1 > sizeof(tmp) || cats_h264__cab_unescape1478(sps + 1, sn - 1, tmp, &rn) || cats_h264__cab_dims1489(tmp, rn, &ww, &hh, 1, &nr) || nr != 3)goto done;
    unsigned m = 0;
    for (; m < 6; m++) {
      unsigned code = m < 3 ? (m ? m + 1 : 0) : (m == 3 ? 1 : m);
      hn = 0;
      if (!cats_h264__cab_param1489(ww, hh, hdr, sizeof(hdr), &hn, 1, code, 3) && hn == sn + pn + 8 && !memcmp(hdr, input + off + 6, hn))break;
    }
    if (m == 6 || (ids && (ww != w || hh != h || m != mode)))goto done;
    if (!ids) {
      w = ww;
      h = hh;
      mode = m;
      blocks = (size_t)((w + 15) / 16) * ((h + 15) / 16);
      full = blocks * 384;
      rbcap = blocks * 1536 + 512;
      fb = (size_t)w * h * 3 / 2;
    }
    if ((max_frames && (total > max_frames || count > max_frames - total)) || (max_output_bytes && (used > max_output_bytes || count > (max_output_bytes - used) / fb))) {
      rc = -2;
      goto done;
    }
    if (!ids) {
      pic = (uint8_t*)malloc(5 * full);
      rb = (uint8_t*)malloc(rbcap);
      nz = (uint8_t*)malloc(blocks * 40);
      visible = (uint8_t*)malloc(fb);
      mb = (cats_h264__cabmb1478*)malloc(blocks * sizeof(*mb));
      col = (cats_h264__mv1373*)malloc(blocks * 32 * sizeof(*col));
      if (!pic || !rb || !nz || !visible || !mb || !col) {
        rc = -2;
        goto done;
      }
    }
    unsigned last = (unsigned)count - 1, mid = last / 2, hier = count >= 4 && idx[2].nal[0] == 0x61;
    for (unsigned i = 0; i < count; i++) {
      unsigned t = idx[i].display;
      if (cats_h264__hier_rb1498(idx + i, rb, rbcap, &rn))goto done;
      if (i < 2) {
        if (cats_h264__cab_slice1490(rb, rn, i, i, (unsigned)(ids & 1), i ? pic : NULL, pic + t * full, w, h, nz, mb, col, 1, t * 2, mode / 3, 1, NULL, 1))goto done;
      } else {
        unsigned isref = hier && i == 2, lo = hier && t > mid ? mid : 0, hi = hier && t < mid ? mid : last, fn = hier && !isref ? 3 : 2;
        cats_h264__reader b = {rb, rn, 0, 0};
        const cats_h264__mv1373 *cv = hi == last ? col : col + blocks * 16;
        unsigned active1 = 1;
        const uint8_t *pl[1] = {pic + lo * full};
        unsigned pp[1] = {lo * 2};
        if (hier) {
          cats_h264__reader r = b;
          if (cats_h264__read_ue(&r) || cats_h264__read_ue(&r) != 1 || cats_h264__read_ue(&r) || cats_h264__get(&r, 4) != fn || cats_h264__get(&r, 6) != t * 2 || !cats_h264__get(&r, 1) || r.bad)goto done;
          if (cats_h264__get(&r, 1)) {
            if (isref || t >= mid || cats_h264__read_ue(&r) || cats_h264__read_ue(&r) != 1 || r.bad)goto done;
            active1 = 2;
          }
        }
        int e = cats_h264__cab_bslice1498(NULL, &b, NULL, pic + lo * full, pic + hi * full, cv, pic + t * full, w, h, fn, t * 2, (t - lo) * 2, (hi - lo) * 2, 0, 0, 0, 0, 0, NULL, mode % 3, 1, active1 == 2 ? pl : NULL, 1, NULL, 3, active1 == 2 ? pp : NULL, active1, NULL, 0, isref, isref ? col + blocks * 16 : NULL, active1 == 2 ? pic + last*full : NULL, active1 == 2 ? last * 2 : 0);
        if (e) {
          rc = e;
          goto done;
        }
      }
    }
    for (unsigned t = 0; t < count; t++)if (cats_h264__append_visible1473(&out, &used, &cap, pic + t * full, w, h, (w + 15) & ~15u, (h + 15) & ~15u, visible, max_output_bytes)) {
        rc = -2;
        goto done;
      }
    total += count;
    ids++;
    off = end;
  }
  if (!total)goto done;
  *output = out;
  out = NULL;
  *size = used;
  *width = w;
  *height = h;
  *frames = total;
  rc = 0;
done: free(out);
  free(pic);
  free(rb);
  free(nz);
  free(visible);
  free(mb);
  free(col);
  return rc;
}

/* High-profile I/P encoder. Mode 0: only 4x4, 1: per-MB transform search,
 * 2: compare the actual complete outputs of modes 0 and 1. All modes share
 * the same SPS/PPS, so mode 2 also works per closed GOP in streaming MP4. */
typedef struct {
  cats_h264_cabac_stats coding;
  size_t candidate_bytes[2], transform8_macroblocks, transform8_blocks, transform8_nonzero, transform8_trials, transform8_partition_macroblocks;
  unsigned selected;
} cats_h264_high_stats_v1499;
static inline int cats_h264__high1499(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned weighted, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_stats_v1499 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || mode > 2 || weighted > 1 || filter > 1 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *es = NULL,*trial = NULL,*best = NULL;
  size_t en = 0, tn = 0, bn = 0;
  int rc = -3;
  cats_h264_high_stats_v1499 result;
  memset(&result, 0, sizeof(result));
  for (unsigned k = 0; k < 2; k++) {
    if (mode != 2 && mode != k)continue;
    size_t tx[5];
    cats_h264_cabac_stats st;
    rc = cats_h264__encode_cabac1499(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, &st, weighted ? 7 + filter : filter ? 6 : 2, 0, 0, NULL, NULL, 1, NULL, NULL, 0, NULL, NULL, NULL, k + 1, tx);
    if (rc == -3 && mode == 2)continue;
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
      free(es);
      es = NULL;
      if (rc)goto done;
    } else {
      trial = es;
      es = NULL;
      tn = en;
    }
    result.candidate_bytes[k] = tn;
    if (!best || tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      result.coding = st;
      result.selected = k;
      result.transform8_macroblocks = tx[0];
      result.transform8_blocks = tx[1];
      result.transform8_nonzero = tx[2];
      result.transform8_trials = tx[3];
      result.transform8_partition_macroblocks = tx[4];
    }
    free(trial);
    trial = NULL;
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = result;
  rc = 0;
done: free(es);
  free(trial);
  free(best);
  return rc;
}
static inline int cats_h264_encode_video_cabac_high_v1499(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned weighted, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_stats_v1499 *stats)
{
  return cats_h264__high1499(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, mode, weighted, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_high_v1499(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned weighted, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_stats_v1499 *stats)
{
  return cats_h264__high1499(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, mode, weighted, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_stream_v1480 base;
  unsigned weighted, filter;
} cats_h264_fmp4_high_stream_v1499;
static inline int cats_h264_fmp4_cabac_high_init_v1499(cats_h264_fmp4_high_stream_v1499 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned weighted, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (mode > 2 || weighted > 1 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_init_v1480(&s->base, sink, ctx, w, h, gop, radius, error, qp, mode, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->weighted = weighted;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_high_push_v1499(cats_h264_fmp4_high_stream_v1499 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_high_stats_v1499 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_high_stats_v1499 st;
  int rc = cats_h264_encode_video_cabac_high_v1499(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->radius, b->max_error, s->base.qp, s->base.mode, s->weighted, s->filter, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_high_finish_v1499(cats_h264_fmp4_high_stream_v1499 *s)
{
  return s ? cats_h264_fmp4_cabac_finish_v1480(&s->base) : -1;
}

/* v1500: three real-output candidates, including filtered Intra_8x8. */
typedef struct {
  cats_h264_cabac_stats coding;
  size_t candidate_bytes[3], transform8_macroblocks, transform8_blocks, transform8_nonzero, transform8_trials, transform8_partition_macroblocks, intra8_macroblocks, intra8_trials, intra8_residual_macroblocks, intra8_p_macroblocks, reference_groups[4], reference_trials, mixed_reference_macroblocks, transform8_mixed_reference_macroblocks;
  unsigned intra8_mode_mask, selected, references;
} cats_h264_high_i8_stats_v1500;
static inline int cats_h264__high1500(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_i8_stats_v1500 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || refs < 1 || refs > 4 || mode > 3 || weighted > 1 || filter > 1 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  uint8_t *es = NULL,*trial = NULL,*best = NULL;
  size_t en = 0, tn = 0, bn = 0;
  int rc = -3;
  cats_h264_high_i8_stats_v1500 result;
  memset(&result, 0, sizeof(result));
  for (unsigned k = 0; k < 3; k++) {
    if (mode != 3 && mode != k)continue;
    size_t tx[11] = {0}, groups[4] = {0}, trials = 0, mixed = 0;
    cats_h264_cabac_stats st;
    rc = cats_h264__encode_cabac1499(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, &es, &en, &st, refs > 1 ? (weighted ? 7u : 3u) : (weighted ? 7 + filter : filter ? 6 : 2), 0, 0, NULL, NULL, refs, groups, &trials, refs > 1 ? 1 + filter : 0, &mixed, NULL, NULL, k + 1, tx);
    if (rc == -3 && mode == 3)continue;
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
      free(es);
      es = NULL;
      if (rc)goto done;
    } else {
      trial = es;
      es = NULL;
      tn = en;
    }
    result.candidate_bytes[k] = tn;
    if (!best || tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      result.coding = st;
      result.selected = k;
      result.transform8_macroblocks = tx[0];
      result.transform8_blocks = tx[1];
      result.transform8_nonzero = tx[2];
      result.transform8_trials = tx[3];
      result.transform8_partition_macroblocks = tx[4];
      result.intra8_macroblocks = tx[5];
      result.intra8_mode_mask = (unsigned)tx[6];
      result.intra8_trials = tx[7];
      result.intra8_residual_macroblocks = tx[8];
      result.intra8_p_macroblocks = tx[9];
      result.references = refs;
      result.reference_trials = trials;
      result.mixed_reference_macroblocks = mixed;
      result.transform8_mixed_reference_macroblocks = tx[10];
      memcpy(result.reference_groups, groups, sizeof(groups));
    }
    free(trial);
    trial = NULL;
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = result;
  rc = 0;
done: free(es);
  free(trial);
  free(best);
  return rc;
}
static inline int cats_h264_encode_video_cabac_high_i8_v1500(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned weighted, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_i8_stats_v1500 *stats)
{
  return cats_h264__high1500(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 1, mode, weighted, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_high_i8_v1500(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned weighted, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_i8_stats_v1500 *stats)
{
  return cats_h264__high1500(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 1, mode, weighted, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_video_cabac_high_refs_v1500(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_i8_stats_v1500 *stats)
{
  return cats_h264__high1500(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, refs, mode, weighted, filter, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_high_refs_v1500(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_i8_stats_v1500 *stats)
{
  return cats_h264__high1500(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, refs, mode, weighted, filter, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
typedef struct {
  cats_h264_fmp4_cabac_stream_v1480 base;
  unsigned weighted, filter, mode, refs;
} cats_h264_fmp4_high_i8_stream_v1500;
typedef cats_h264_fmp4_high_i8_stream_v1500 cats_h264_fmp4_high_refs_stream_v1500;
static inline int cats_h264_fmp4_cabac_high_refs_init_v1500(cats_h264_fmp4_high_i8_stream_v1500 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (refs < 1 || refs > 4 || mode > 3 || weighted > 1 || filter > 1)return -1;
  int rc = cats_h264_fmp4_cabac_init_v1480(&s->base, sink, ctx, w, h, gop, radius, error, qp, 0, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->weighted = weighted;
    s->filter = filter;
    s->mode = mode;
    s->refs = refs;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_high_i8_init_v1500(cats_h264_fmp4_high_i8_stream_v1500 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, unsigned qp, unsigned mode, unsigned weighted, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  return cats_h264_fmp4_cabac_high_refs_init_v1500(s, sink, ctx, w, h, gop, radius, error, qp, 1, mode, weighted, filter, fps_num, fps_den, maximum_bytes);
}
static inline int cats_h264_fmp4_cabac_high_i8_push_v1500(cats_h264_fmp4_high_i8_stream_v1500 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_high_i8_stats_v1500 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_high_i8_stats_v1500 st;
  int rc = cats_h264_encode_video_cabac_high_refs_v1500(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->radius, b->max_error, s->base.qp, s->refs, s->mode, s->weighted, s->filter, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_high_i8_finish_v1500(cats_h264_fmp4_high_i8_stream_v1500 *s)
{
  return s ? cats_h264_fmp4_cabac_finish_v1480(&s->base) : -1;
}

static inline int cats_h264_fmp4_cabac_high_refs_push_v1500(cats_h264_fmp4_high_refs_stream_v1500 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_high_i8_stats_v1500 *stats)
{
  return cats_h264_fmp4_cabac_high_i8_push_v1500(s, input, input_bytes, stride, frames, stats);
}
static inline int cats_h264_fmp4_cabac_high_refs_finish_v1500(cats_h264_fmp4_high_refs_stream_v1500 *s)
{
  return cats_h264_fmp4_cabac_high_i8_finish_v1500(s);
}

/* v1501: native High I/P per-picture QP and exact-byte rate/distortion search.
 * No codec dependency. Error is a hard visible sample bound, SSE is measured
 * after the in-loop filter on all three visible planes (not padded pixels).
 * A closed GOP has independent references and fixed SPS/PPS. */
typedef struct {
  uint64_t sse;
  size_t candidate_bytes[3];
  unsigned selected, max_sample_error;
} cats_h264_high_qp_stats_v1501;
typedef struct {
  unsigned qp_min, qp_max, qp_step, refs, mode, weighted, filter;
} cats_h264_rate_options_v1501;
typedef struct {
  uint64_t sse, minimum_bytes, output_bytes, budget_bytes;
  size_t frames, gops, trials, valid_trials, qp_gops[52], mode_gops[3];
  unsigned max_sample_error;
} cats_h264_rate_stats_v1501;
static inline int cats_h264__high_trial1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, unsigned qp, const uint8_t *frame_qp, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, unsigned parity, uint8_t **output, size_t *size, uint64_t *sse, unsigned *peak)
{
  cats_h264_cabac_stats st;
  int rc = cats_h264__encode_cabac1501(input, input_bytes, stride, w, h, frames, gop, radius, error, qp, 0, output, size, &st, refs > 1 ? (weighted ? 7u : 3u) : (weighted ? 7 + filter : filter ? 6 : 2), 0, 0, NULL, NULL, refs, NULL, NULL, refs > 1 ? 1 + filter : 0, NULL, NULL, NULL, mode + 1, NULL, frame_qp, parity, sse);
  if (!rc && peak) * peak = st.max_sample_error;
  return rc;
}
static inline int cats_h264__rate_input1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error)
{
  if (!input || !w || !h || w > 3840 || h > 2160 || (w & 1) || (h & 1) || !frames || !gop || gop > 16 || radius > 32 || error > 255)return -1;
  size_t fb = (size_t)w * h * 3 / 2;
  return stride < fb || input_bytes < fb || (frames-1)>(input_bytes - fb) / stride || frames > UINT64_MAX / 65025u / fb ? -1 : 0;
}
/* mode 3 retains the v1500 minimum-byte portfolio (tie lower SSE). */
static inline int cats_h264__high_qp1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, const uint8_t *frame_qp, size_t qp_count, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, unsigned parity, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_qp_stats_v1501 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !frame_qp || qp_count != frames || refs < 1 || refs > 4 || mode > 3 || weighted > 1 || filter > 1 || cats_h264__rate_input1501(input, input_bytes, stride, w, h, frames, gop, radius, error) || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  for (size_t i = 0; i < frames; i++)if (frame_qp[i] > 51)return -1;
  cats_h264_high_qp_stats_v1501 st;
  memset(&st, 0, sizeof(st));
  uint8_t *best = NULL,*es = NULL,*trial = NULL;
  size_t bn = 0, en = 0, tn = 0;
  int rc = -3;
  for (unsigned k = 0; k < 3; k++) {
    if (mode != 3 && k != mode)continue;
    uint64_t sse = 0;
    unsigned peak = 0;
    rc = cats_h264__high_trial1501(input, input_bytes, stride, w, h, frames, gop, radius, error, frame_qp[0], frame_qp, refs, k, weighted, filter, parity, &es, &en, &sse, &peak);
    if (rc == -3 && mode == 3)continue;
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
      free(es);
      es = NULL;
      if (rc)goto done;
    } else {
      trial = es;
      es = NULL;
      tn = en;
    }
    st.candidate_bytes[k] = tn;
    if (!best || tn < bn || (tn == bn && sse < st.sse)) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      st.selected = k;
      st.sse = sse;
      st.max_sample_error = peak;
    }
    free(trial);
    trial = NULL;
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(best);
  free(es);
  free(trial);
  return rc;
}
static inline int cats_h264_encode_video_cabac_high_qp_v1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, const uint8_t *frame_qp, size_t qp_count, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_qp_stats_v1501 *stats)
{
  return cats_h264__high_qp1501(input, input_bytes, stride, w, h, frames, gop, radius, error, frame_qp, qp_count, refs, mode, weighted, filter, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_high_qp_v1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, const uint8_t *frame_qp, size_t qp_count, unsigned refs, unsigned mode, unsigned weighted, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_qp_stats_v1501 *stats)
{
  return cats_h264__high_qp1501(input, input_bytes, stride, w, h, frames, gop, radius, error, frame_qp, qp_count, refs, mode, weighted, filter, 1, fps_num, fps_den, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_fmp4_cabac_high_qp_push_v1501(cats_h264_fmp4_high_refs_stream_v1500 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, const uint8_t *frame_qp, size_t qp_count, cats_h264_high_qp_stats_v1501 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.base.state != 1 || !frames || frames > s->base.base.gop)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_high_qp_stats_v1501 st;
  int rc = cats_h264__high_qp1501(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->radius, b->max_error, frame_qp, qp_count, s->refs, s->mode, s->weighted, s->filter, 0, 0, 0, b->gop == 1 ? (b->sequence & 1u) : 0, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
/* Convert a rational duration to a byte ceiling. Reject overflow, never
 * round up. Zero is a valid calculated ceiling, not an unlimited budget. */
static inline int cats_h264_rate_bytes_v1501(uint32_t bps, uint64_t frames, uint32_t fps_num, uint32_t fps_den, uint64_t *bytes)
{
  if (bytes) * bytes = 0;
  if (!bytes || !bps || !fps_num || !fps_den)return -1;
  uint64_t num = (uint64_t)bps * fps_den, den = (uint64_t)8 * fps_num;
  if (frames > UINT64_MAX / num)return -1;
  *bytes = num * frames / den;
  return 0;
}
static inline int cats_h264__rate_options1501(const cats_h264_rate_options_v1501 *o)
{
  return !o || o->qp_min > o->qp_max || o->qp_max > 51 || !o->qp_step || o->qp_step > 51 || o->refs < 1 || o->refs > 4 || o->mode > 3 || o->weighted > 1 || o->filter > 1 ? -1 : 0;
}
typedef struct {
  size_t bytes, cost;
  uint64_t sse;
  unsigned qp, mode, peak;
} cats_h264__rate_candidate1501;
static inline unsigned cats_h264__rate_grid1501(const cats_h264_rate_options_v1501 *o, cats_h264__rate_candidate1501 *c)
{
  unsigned n = 0;
  for (unsigned q = o->qp_min;;) {
    for (unsigned m = 0; m < 3; m++)if (o->mode == 3 || o->mode == m) {
        memset(&c[n], 0, sizeof(c[n]));
        c[n].qp = q;
        c[n++].mode = m;
      }
    if (q == o->qp_max)break;
    unsigned step = o->qp_max - q;
    q += step < o->qp_step ? step : o->qp_step;
  }
  return n;
}
static inline unsigned cats_h264__rate_min1501(const cats_h264__rate_candidate1501 *c, unsigned n)
{
  unsigned k = n;
  for (unsigned i = 0; i < n; i++)if (c[i].bytes && (k == n || c[i].cost < c[k].cost || (c[i].cost == c[k].cost && c[i].sse < c[k].sse)))k = i;
  return k;
}
static inline unsigned cats_h264__rate_best1501(const cats_h264__rate_candidate1501 *c, unsigned n, size_t cap)
{
  unsigned k = n;
  for (unsigned i = 0; i < n; i++)if (c[i].bytes && c[i].cost <= cap && (k == n || c[i].sse < c[k].sse || (c[i].sse == c[k].sse && c[i].cost < c[k].cost)))k = i;
  return k;
}
static inline void cats_h264__rate_add1501(cats_h264_rate_stats_v1501 *s, const cats_h264__rate_candidate1501 *c)
{
  s->sse += c->sse;
  s->qp_gops[c->qp]++;
  s->mode_gops[c->mode]++;
  if (c->peak > s->max_sample_error)s->max_sample_error = c->peak;
}
/* MP4 stores every I/P AU without its repeated SPS/PPS; all other sizes
 * are identical to the generated 4-byte-start-code Annex B. Measure fixed
 * metadata via the real mux serializer. The dummy index supplies only lengths
 * and AUD values; no encoded payload is read. */
static inline int cats_h264__rate_mp4_overhead1501(unsigned w, unsigned h, size_t frames, unsigned gop, const cats_h264_rate_options_v1501 *o, uint32_t fps_num, uint32_t fps_den, size_t *param, size_t *overhead)
{
  uint8_t ps[256];
  size_t n = 0;
  if (cats_h264__cab_param1499(w, h, ps, sizeof(ps), &n, 0, o->weighted, o->refs, 1) || n < 10)return -1;
  size_t end = cats_h264__nal_end1374(ps, n, 5);
  if (end < 8 || end + 5 > n)return -1;
  cats_h264__mp4_sample1474 *idx = (cats_h264__mp4_sample1474*)calloc(frames, sizeof(*idx));
  if (!idx)return -2;
  for (size_t i = 0; i < frames; i++)idx[i].aud = 0x30;
  cats_h264__mp4_buf1474 b = {NULL, 0, 0, 0};
  cats_h264__mp4_header1474(&b, idx, frames, w, h, gop, fps_num, fps_den, ps + 4, end - 4, ps + end + 4, n - end - 4, 0, 0);
  free(idx);
  if (b.bad || b.n > SIZE_MAX - 16)return -2;
  *param = n;
  *overhead = b.n + 16;
  return 0;
}
/* Offline two-pass, bounded candidate metadata per GOP, exact whole-file
 * byte limit. First reserve minimum measured sizes for all GOPs. Distribute
 * spare bytes by remaining frame count, then spend any leftover on quality
 * upgrades in display order. Deterministic heuristic, not global RD optimum.
 * Pass 2 re-encodes only selected GOPs with alternating actual IDR IDs. */
static inline int cats_h264__rate_encode1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, const cats_h264_rate_options_v1501 *o, unsigned mux, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_rate_stats_v1501 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!output || !size || !maximum_bytes || cats_h264__rate_options1501(o) || cats_h264__rate_input1501(input, input_bytes, stride, w, h, frames, gop, radius, error) || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  size_t param = 0, overhead = 0, ng = (frames - 1) / gop + 1;
  int rc = -2;
  if (mux) {
    rc = cats_h264__rate_mp4_overhead1501(w, h, frames, gop, o, fps_num, fps_den, &param, &overhead);
    if (rc)return rc;
  }
  if (overhead >= maximum_bytes)return -3;
  cats_h264__rate_candidate1501 grid[156],*all = NULL;
  unsigned nc = cats_h264__rate_grid1501(o, grid);
  uint8_t *selected = NULL,*es = NULL,*out = NULL;
  size_t used = 0, cap = 0, en = 0, minsum = 0, extra = 0;
  cats_h264_rate_stats_v1501 st;
  memset(&st, 0, sizeof(st));
  st.frames = frames;
  st.gops = ng;
  st.budget_bytes = maximum_bytes;
  if (ng > SIZE_MAX / nc / sizeof(*all))return -2;
  all = (cats_h264__rate_candidate1501*)malloc(ng * nc * sizeof(*all));
  selected = (uint8_t*)malloc(ng);
  rc = -2;
  if (!all || !selected)goto done;
  for (size_t j = 0; j < ng; j++) {
    size_t f = j * gop, count = frames - f;
    if (count > gop)count = gop;
    cats_h264__rate_candidate1501 *c = all + j * nc;
    memcpy(c, grid, nc * sizeof(*c));
    for (unsigned i = 0; i < nc; i++) {
      st.trials++;
      rc = cats_h264__high_trial1501(input + f * stride, input_bytes - f * stride, stride, w, h, count, gop, radius, error, c[i].qp, NULL, o->refs, c[i].mode, o->weighted, o->filter, (unsigned)(j & 1), &es, &en, &c[i].sse, &c[i].peak);
      if (rc == -3)continue;
      if (rc)goto done;
      if (en <= param) {
        rc = -2;
        goto done;
      }
      c[i].bytes = en;
      c[i].cost = en - param;
      free(es);
      es = NULL;
      st.valid_trials++;
    }
    unsigned k = cats_h264__rate_min1501(c, nc);
    if (k == nc || c[k].cost > maximum_bytes - overhead - minsum) {
      rc = -3;
      goto done;
    }
    selected[j] = (uint8_t)k;
    minsum += c[k].cost;
  }
  st.minimum_bytes = minsum + overhead;
  extra = maximum_bytes - overhead - minsum;
  for (size_t j = 0; j < ng; j++) {
    size_t remain = frames - j * gop, count = remain < gop ? remain : gop;
    size_t share = (extra / remain) * count + (size_t)(((uint64_t)(extra % remain) * count) / remain);
    cats_h264__rate_candidate1501 *c = all + j * nc;
    size_t base = c[selected[j]].cost;
    unsigned k = cats_h264__rate_best1501(c, nc, base + share);
    if (k == nc) {
      rc = -2;
      goto done;
    }
    extra -= c[k].cost - base;
    selected[j] = (uint8_t)k;
  }
  for (size_t j = 0; j < ng; j++) {
    cats_h264__rate_candidate1501 *c = all + j * nc;
    size_t base = c[selected[j]].cost;
    unsigned k = cats_h264__rate_best1501(c, nc, base + extra);
    if (k == nc) {
      rc = -2;
      goto done;
    }
    extra -= c[k].cost - base;
    selected[j] = (uint8_t)k;
  }
  for (size_t j = 0; j < ng; j++) {
    size_t f = j * gop, count = frames - f;
    if (count > gop)count = gop;
    cats_h264__rate_candidate1501 *c = all + j * nc + selected[j];
    uint64_t sse = 0;
    unsigned peak = 0;
    rc = cats_h264__high_trial1501(input + f * stride, input_bytes - f * stride, stride, w, h, count, gop, radius, error, c->qp, NULL, o->refs, c->mode, o->weighted, o->filter, (unsigned)(j & 1), &es, &en, &sse, &peak);
    if (rc)goto done;
    if (en != c->bytes || sse != c->sse || peak != c->peak || cats_h264__append1373(&out, &used, &cap, es, en, 0)) {
      rc = -2;
      goto done;
    }
    free(es);
    es = NULL;
    cats_h264__rate_add1501(&st, c);
  }
  if (mux) {
    size_t n = 0;
    rc = cats_h264__mp4_mux1474(out, used, w, h, frames, gop, fps_num, fps_den, maximum_bytes, &es, &n);
    if (rc)goto done;
    free(out);
    out = es;
    es = NULL;
    used = n;
  }
  if (used != maximum_bytes - extra) {
    rc = -2;
    goto done;
  }
  *output = out;
  out = NULL;
  *size = used;
  st.output_bytes = used;
  if (stats) * stats = st;
  rc = 0;
done: free(es);
  free(out);
  free(all);
  free(selected);
  return rc;
}
static inline int cats_h264_encode_video_cabac_high_rate_v1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, const cats_h264_rate_options_v1501 *options, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_rate_stats_v1501 *stats)
{
  return cats_h264__rate_encode1501(input, input_bytes, stride, w, h, frames, gop, radius, error, options, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_high_rate_v1501(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned radius, unsigned error, const cats_h264_rate_options_v1501 *options, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_rate_stats_v1501 *stats)
{
  return cats_h264__rate_encode1501(input, input_bytes, stride, w, h, frames, gop, radius, error, options, 1, fps_num, fps_den, maximum_bytes, output, size, stats);
}
/* Streaming uses the exact cumulative budget floor(bps*duration/8) plus
 * optional startup credit. Count init, moof, mdat and media bytes. A failed
 * budget check must not call the sink or mutate stream state. This is capped
 * average bitrate, not HRD/VBV or fixed-size CBR. */
typedef struct {
  cats_h264_fmp4_cabac_stream_v1480 base;
  cats_h264_rate_options_v1501 options;
  uint32_t target_bps;
  uint64_t startup_bytes;
} cats_h264_fmp4_rate_stream_v1501;
static inline int cats_h264_fmp4_cabac_high_rate_init_v1501(cats_h264_fmp4_rate_stream_v1501 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned radius, unsigned error, const cats_h264_rate_options_v1501 *o, uint32_t fps_num, uint32_t fps_den, uint32_t target_bps, uint64_t startup_bytes, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (!target_bps || cats_h264__rate_options1501(o))return -1;
  int rc = cats_h264_fmp4_cabac_init_v1480(&s->base, sink, ctx, w, h, gop, radius, error, o->qp_min, 0, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->options = *o;
    s->target_bps = target_bps;
    s->startup_bytes = startup_bytes;
  }
  return rc;
}
static inline int cats_h264__rate_frag_cost1501(const cats_h264_fmp4_stream_v1475 *b, const uint8_t *es, size_t en, size_t frames, size_t *cost)
{
  cats_h264__mp4_sample1474 idx[16];
  const uint8_t *sps = NULL,*pps = NULL;
  size_t sn = 0, pn = 0;
  unsigned delay = 0;
  uint64_t payload = 0;
  cats_h264__mp4_buf1474 x = {NULL, 0, 0, 0};
  if (cats_h264__mp4_index1474(es, en, idx, frames, b->gop, &sps, &sn, &pps, &pn, &delay, &payload) || delay || sn > sizeof(b->sps) || pn > sizeof(b->pps) || (b->sequence && (sn != b->sn || pn != b->pn || memcmp(sps, b->sps, sn) || memcmp(pps, b->pps, pn))))return -1;
  cats_h264__fmp4_moof1480(&x, idx, frames, b->sequence + 1, b->decode_time, b->fps_den, 0);
  if (x.bad || payload > UINT32_MAX - 8 || payload > SIZE_MAX - 8 || x.n > SIZE_MAX - 8 - (size_t)payload)return -2;
  size_t n = x.n + 8 + (size_t)payload;
  if (!b->sequence) {
    x.n = 0;
    cats_h264__mp4_header1474(&x, NULL, 0, b->width, b->height, b->gop, b->fps_num, b->fps_den, sps, sn, pps, pn, 0, 0);
    if (x.bad || x.n > SIZE_MAX - n)return -2;
    n += x.n;
  }
  *cost = n;
  return 0;
}
static inline int cats_h264_fmp4_cabac_high_rate_push_v1501(cats_h264_fmp4_rate_stream_v1501 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, cats_h264_rate_stats_v1501 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base.base;
  if (b->state != 1 || !frames || frames > b->gop || b->sequence == UINT32_MAX || b->frames > UINT64_MAX - frames || b->decode_time > UINT64_MAX - (uint64_t)frames * b->fps_den || cats_h264__rate_options1501(&s->options) || cats_h264__rate_input1501(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->radius, b->max_error))return -1;
  uint64_t budget = 0;
  if (cats_h264_rate_bytes_v1501(s->target_bps, b->frames + frames, b->fps_num, b->fps_den, &budget) || budget > UINT64_MAX - s->startup_bytes)return -1;
  budget += s->startup_bytes;
  if (b->byte_limit && budget > b->byte_limit)budget = b->byte_limit;
  if (budget <= b->bytes)return -3;
  uint64_t remaining = budget - b->bytes;
  size_t cap = remaining > SIZE_MAX ? SIZE_MAX : (size_t)remaining;
  cats_h264_rate_stats_v1501 st;
  memset(&st, 0, sizeof(st));
  st.frames = frames;
  st.gops = 1;
  st.budget_bytes = budget;
  cats_h264__rate_candidate1501 grid[156];
  unsigned nc = cats_h264__rate_grid1501(&s->options, grid), k = nc, min = nc;
  uint8_t *best = NULL,*es = NULL;
  size_t en = 0;
  uint64_t before = b->bytes;
  int rc = -3;
  for (unsigned i = 0; i < nc; i++) {
    cats_h264__rate_candidate1501 *c = &grid[i];
    st.trials++;
    rc = cats_h264__high_trial1501(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->radius, b->max_error, c->qp, NULL, s->options.refs, c->mode, s->options.weighted, s->options.filter, b->gop == 1 ? (b->sequence & 1u) : 0, &es, &en, &c->sse, &c->peak);
    if (rc == -3)continue;
    if (rc)goto done;
    c->bytes = en;
    rc = cats_h264__rate_frag_cost1501(b, es, en, frames, &c->cost);
    if (rc)goto done;
    st.valid_trials++;
    if (c->cost <= cap && (k == nc || c->sse < grid[k].sse||(c->sse == grid[k].sse && c->cost < grid[k].cost))) {
      free(best);
      best = es;
      es = NULL;
      k = i;
    }
    free(es);
    es = NULL;
  }
  if (k == nc) {
    rc = -3;
    goto done;
  }
  min = cats_h264__rate_min1501(grid, nc);
  st.minimum_bytes = grid[min].cost;
  rc = cats_h264__fmp4_push_es1480(b, best, grid[k].bytes, frames);
  if (rc)goto done;
  st.output_bytes = b->bytes - before;
  cats_h264__rate_add1501(&st, &grid[k]);
  if (stats) * stats = st;
done: free(best);
  free(es);
  return rc;
}
static inline int cats_h264_fmp4_cabac_high_rate_finish_v1501(cats_h264_fmp4_rate_stream_v1501 *s)
{
  return s ? cats_h264_fmp4_cabac_finish_v1480(&s->base) : -1;
}

/* v1523: native High Profile flat I/P/B, display-order QP schedule.
 * mode 0: 4x4 only, 1: adaptive inter 8x8, 2: inter and intra 8x8,
 * 3: smallest serialized result among the three. Single active reference
 * per list; up to three non-reference B pictures between anchors. */
typedef struct {
  cats_h264_cabac_b_stats_v1481 coding;
  size_t candidate_bytes[3], anchor_8x8, anchor_i8, b_inter8, b_intra8, b_transform_trials;
  unsigned selected;
} cats_h264_high_b_stats_v1523;
static inline int cats_h264__high_b_impl1763(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, const uint8_t *qp, size_t qp_count, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, unsigned parity, unsigned allow_zero, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_b_stats_v1523 *stats)
{
  if (output) * output = NULL;
  if (size) * size = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!input || !output || !size || !qp || qp_count != frames || !frames || !w || !h || w > 3840 || h > 2160 || (w & 1) || (h & 1) || radius > 32 || error > 255 || gop < 3 || gop > 16 || (!allow_zero && !bframes) || bframes > 3 || mode > 3 || weighted > 1 || bweight > 2 || filter > 1 || parity > 1 || (mux && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  size_t fb = (size_t)w * h * 3 / 2;
  if (stride < fb || input_bytes < fb || frames - 1 > (input_bytes - fb) / stride)return -1;
  for (size_t i = 0; i < frames; i++)if (qp[i] > 51)return -1;
  unsigned enc = weighted ? 15 + 2 * bweight + filter : bweight ? 11 + 2 * (bweight - 1) + filter : 5 + filter;
  uint8_t *es = NULL,*trial = NULL,*best = NULL;
  size_t en = 0, tn = 0, bn = 0;
  int rc = -3;
  cats_h264_high_b_stats_v1523 st;
  memset(&st, 0, sizeof(st));
  for (unsigned k = 0; k < 3; k++) {
    if (mode != 3 && mode != k)continue;
    size_t tx[14] = {0};
    cats_h264_cabac_b_stats_v1481 bs;
    rc = cats_h264__encode_cabac1501(input, input_bytes, stride, w, h, frames, gop, radius, error, qp[0], 0, &es, &en, NULL, enc, bframes, 1, &bs, NULL, 1, NULL, NULL, 0, NULL, NULL, NULL, k + 1, tx, qp, parity, NULL);
    if (rc == -3 && mode == 3)continue;
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__mp4_mux1474(es, en, w, h, frames, gop, fps_num, fps_den, 0, &trial, &tn);
      free(es);
      es = NULL;
      if (rc)goto done;
    } else {
      trial = es;
      es = NULL;
      tn = en;
    }
    st.candidate_bytes[k] = tn;
    if (!best || tn < bn) {
      free(best);
      best = trial;
      trial = NULL;
      bn = tn;
      st.coding = bs;
      st.selected = k;
      st.anchor_8x8 = tx[0];
      st.anchor_i8 = tx[5];
      st.b_inter8 = tx[11];
      st.b_intra8 = tx[12];
      st.b_transform_trials = tx[13];
    }
    free(trial);
    trial = NULL;
  }
  if (!best || (maximum_bytes && bn > maximum_bytes)) {
    rc = -3;
    goto done;
  }
  *output = best;
  best = NULL;
  *size = bn;
  if (stats) * stats = st;
  rc = 0;
done: free(es);
  free(trial);
  free(best);
  return rc;
}
static inline int cats_h264__high_b1523(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, const uint8_t *qp, size_t qp_count, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, unsigned mux, uint32_t fps_num, uint32_t fps_den, unsigned parity, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_b_stats_v1523 *stats)
{
  return cats_h264__high_b_impl1763(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, qp_count, mode, weighted, bweight, filter, mux, fps_num, fps_den, parity, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_video_cabac_high_b_v1523(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, const uint8_t *qp, size_t qp_count, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_b_stats_v1523 *stats)
{
  return cats_h264__high_b1523(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, qp_count, mode, weighted, bweight, filter, 0, 0, 0, 0, maximum_bytes, output, size, stats);
}
static inline int cats_h264_encode_mp4_cabac_high_b_v1523(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned bframes, unsigned radius, unsigned error, const uint8_t *qp, size_t qp_count, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **output, size_t *size, cats_h264_high_b_stats_v1523 *stats)
{
  return cats_h264__high_b1523(input, input_bytes, stride, w, h, frames, gop, bframes, radius, error, qp, qp_count, mode, weighted, bweight, filter, 1, fps_num, fps_den, 0, maximum_bytes, output, size, stats);
}

typedef struct {
  cats_h264_fmp4_stream_v1475 base;
  unsigned mode, weighted, bweight, filter;
} cats_h264_fmp4_high_b_stream_v1523;
static inline int cats_h264_fmp4_cabac_high_b_init_v1523(cats_h264_fmp4_high_b_stream_v1523 *s, cats_h264_fmp4_sink_v1475 sink, void *ctx, unsigned w, unsigned h, unsigned gop, unsigned bframes, unsigned radius, unsigned error, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, uint32_t fps_num, uint32_t fps_den, uint64_t maximum_bytes)
{
  if (!s)return -1;
  memset(s, 0, sizeof(*s));
  if (!bframes || bframes > 3 || mode > 3 || weighted > 1 || bweight > 2 || filter > 1)return -1;
  cats_h264_fmp4_cabac_b_stream_v1481 tmp;
  int rc = cats_h264_fmp4_cabac_b_init_v1481(&tmp, sink, ctx, w, h, gop, bframes, radius, error, 26, fps_num, fps_den, maximum_bytes);
  if (!rc) {
    s->base = tmp.base;
    s->mode = mode;
    s->weighted = weighted;
    s->bweight = bweight;
    s->filter = filter;
  }
  return rc;
}
static inline int cats_h264_fmp4_cabac_high_b_push_v1523(cats_h264_fmp4_high_b_stream_v1523 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, const uint8_t *qp, size_t qp_count, cats_h264_high_b_stats_v1523 *stats)
{
  if (stats)memset(stats, 0, sizeof(*stats));
  if (!s || s->base.state != 1 || !frames || frames > s->base.gop || s->base.sequence == UINT32_MAX || s->base.frames > UINT64_MAX - frames || s->base.decode_time > UINT64_MAX - (uint64_t)frames * s->base.fps_den)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_high_b_stats_v1523 st;
  int rc = cats_h264__high_b1523(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, qp, qp_count, s->mode, s->weighted, s->bweight, s->filter, 0, 0, 0, b->sequence & 1, 0, &es, &n, &st);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, n, frames);
  free(es);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_h264_fmp4_cabac_high_b_finish_v1523(cats_h264_fmp4_high_b_stream_v1523 *s)
{
  return s ? cats_h264_fmp4_finish_v1475(&s->base) : -1;
}

/* v1693: bounded native FRExt exact I/P encoder. Integer motion only,
 * optional transform-bypass residuals; unmatched blocks use normative I_PCM.
 * 400/420/422/444.
 * One reference, progressive frame pictures, CAVLC, POC type 2, no deblock.
 * Input planar uint16 samples, right-aligned; output allocated Annex B AU.
 * H.264 (08/2021), clauses 7.3, 8.3, 8.4, 9.2 and Annexes A/B. */
typedef struct {
  unsigned width, height, chroma, depth, gop, radius;
  uint32_t fps_num, fps_den;
  size_t max_au_bytes;
  unsigned residual; /* 1: High 4:4:4 Predictive transform bypass */
  unsigned full_range_present, full_range, sar_num, sar_den, chroma_loc_present, chroma_loc;
} cats_h264_exact_config_v1693;
typedef struct {
  cats_h264_exact_config_v1693 config;
  unsigned mw, mh, profile, level, frame_num;
  size_t samples, padded_samples, offset[3], stride[3];
  uint16_t *reference;
  uint64_t frames, bytes;
  unsigned entropy_cabac; /* set only by the matching v1717 initializer */
  cats_h264_color_options_v1723 color; /* initialized to zero by legacy API */
  unsigned flexible_gop, force_idr, idr_parity;
  uint64_t last_idr_frame;
} cats_h264_exact_stream_v1693;
typedef struct {
  size_t bytes, pcm_blocks, intra_blocks, skip_blocks, motion_blocks, intra_residual_blocks, inter_residual_blocks;
  uint64_t frame_index, total_bytes;
  unsigned idr, profile, level;
} cats_h264_exact_packet_v1693;
static inline unsigned cats_h264__sx1693(unsigned ch, unsigned c)
{
  return c && (ch == 1 || ch == 2) ? 2u : 1u;
}
static inline unsigned cats_h264__sy1693(unsigned ch, unsigned c)
{
  return c && ch == 1 ? 2u : 1u;
}
static inline int cats_h264_exact_init_v1693(cats_h264_exact_stream_v1693 *s, const cats_h264_exact_config_v1693 *c)
{
  cats_h264_exact_stream_v1693 t;
  unsigned sx, sy, planes;
  if (!s || !c || c->chroma > 3 || (c->depth != 8 && c->depth != 9 && c->depth != 10 && c->depth != 12 && c->depth != 14) || !c->width || !c->height || c->width > 4096 || c->height > 2160 || !c->gop || c->gop > 256 || c->radius > 16 || c->residual > 1 || !c->fps_num || !c->fps_den || c->fps_num > UINT32_MAX / 2u || (uint64_t)c->fps_num > 60ull * c->fps_den)return -1;
  if (c->full_range_present > 1 || c->full_range > 1 || c->chroma_loc_present > 1 || c->chroma_loc > 5 || (c->chroma_loc_present && c->chroma != 1) || c->sar_num > 65535 || c->sar_den > 65535 || (!c->sar_num != !c->sar_den))return -1;
  sx = cats_h264__sx1693(c->chroma, 1);
  sy = cats_h264__sy1693(c->chroma, 1);
  if (c->width % sx || c->height % sy)return -1;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.mw = (c->width + 15u) / 16;
  t.mh = (c->height + 15u) / 16;
  if ((uint64_t)t.mw * t.mh * c->fps_num > 2073600ull * c->fps_den)return -1;
  t.profile = c->residual || c->depth > 10 || c->chroma == 3 ? 244u : c->chroma == 2 ? 122u : c->depth > 8 ? 110u : 100u;
  t.level = 52;
  planes = c->chroma ? 3u : 1u;
  for (unsigned p = 0; p < planes; p++) {
    sx = cats_h264__sx1693(c->chroma, p);
    sy = cats_h264__sy1693(c->chroma, p);
    t.offset[p] = t.padded_samples;
    t.stride[p] = t.mw * 16u / sx;
    t.padded_samples += t.stride[p] * (t.mh * 16u / sy);
    t.samples += (size_t)(c->width / sx) * (c->height / sy);
  }
  *s = t;
  return 0;
}
static inline void cats_h264_exact_destroy_v1693(cats_h264_exact_stream_v1693 *s)
{
  if (s) {
    free(s->reference);
    memset(s, 0, sizeof(*s));
  }
}
static inline size_t cats_h264_exact_samples_v1693(const cats_h264_exact_stream_v1693 *s)
{
  return s ? s->samples : 0;
}
static inline int cats_h264__headers1719(const cats_h264_exact_stream_v1693 *s, uint8_t *out, size_t cap, size_t *used, unsigned cabac, unsigned maxrefs, unsigned weighted)
{
  uint8_t rb[128];
  cats_h264__bits b = {rb, sizeof(rb), 0, 0};
  const cats_h264_exact_config_v1693 *c = &s->config;
  unsigned cx = (s->mw * 16u-c->width) / cats_h264__sx1693(c->chroma, 1), cy = (s->mh * 16u-c->height) / cats_h264__sy1693(c->chroma, 1);
  cats_h264__put(&b, 8, s->profile);
  cats_h264__put(&b, 8, s->profile == 66 ? 0xe0 : 0);
  cats_h264__put(&b, 8, s->level);
  cats_h264__ue(&b, 0);
  if (s->profile >= 100) {
    cats_h264__ue(&b, c->chroma);
    if (c->chroma == 3)cats_h264__put(&b, 1, 0);
    cats_h264__ue(&b, c->depth - 8);
    cats_h264__ue(&b, c->depth - 8);
    cats_h264__put(&b, 1, c->residual);
    cats_h264__put(&b, 1, 0); /* default scaling lists */
  }
  cats_h264__ue(&b, 4); /* log2_max_frame_num_minus4: 8 bits */
  cats_h264__ue(&b, 2);
  cats_h264__ue(&b, maxrefs);
  cats_h264__put(&b, 1, 0);
  cats_h264__ue(&b, s->mw - 1);
  cats_h264__ue(&b, s->mh - 1);
  cats_h264__put(&b, 2, 3); /* frame only, direct 8x8 inference */
  cats_h264__put(&b, 1, cx || cy);
  if (cx || cy) {
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cx);
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, cy);
  }
  cats_h264__put(&b, 1, 1); /* VUI */
  cats_h264__put(&b, 1, c->sar_num != 0);
  if (c->sar_num) {
    cats_h264__put(&b, 8, 255);
    cats_h264__put(&b, 16, c->sar_num);
    cats_h264__put(&b, 16, c->sar_den);
  }
  cats_h264__put(&b, 1, 0);
  cats_h264__put(&b, 1, c->full_range_present || s->color.color_present);
  if (c->full_range_present || s->color.color_present) {
    cats_h264__put(&b, 3, 5);
    cats_h264__put(&b, 1, s->color.color_present ? s->color.full_range : c->full_range);
    cats_h264__put(&b, 1, s->color.color_present);
    if (s->color.color_present) {
      cats_h264__put(&b, 8, s->color.primaries);
      cats_h264__put(&b, 8, s->color.transfer);
      cats_h264__put(&b, 8, s->color.matrix);
    }
  }
  cats_h264__put(&b, 1, c->chroma_loc_present);
  if (c->chroma_loc_present) {
    cats_h264__ue(&b, c->chroma_loc);
    cats_h264__ue(&b, c->chroma_loc);
  }
  cats_h264__put(&b, 1, 1);
  cats_h264__put(&b, 32, c->fps_den);
  cats_h264__put(&b, 32, c->fps_num * 2u);
  cats_h264__put(&b, 1, 1);
  cats_h264__put(&b, 4, 0); /* nal/vcl HRD, pic_struct, bitstream restriction absent */
  cats_h264__end(&b);
  if (b.bad || cats_h264__nal(out, cap, used, 7, rb, b.pos / 8))return -2;
  b.pos = 0;
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 2, 2 * cabac);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__ue(&b, 0);
  cats_h264__put(&b, 1, weighted);
  cats_h264__put(&b, 2, 0);
  cats_h264__se1373(&b, c->residual ? -26 - 6 * ((int)c->depth - 8) : 0);
  cats_h264__ue(&b, 0);
  cats_h264__se1373(&b, s->color.cb_qp_offset);
  cats_h264__put(&b, 3, 4);
  if (s->color.cb_qp_offset != s->color.cr_qp_offset) {
    cats_h264__put(&b, 2, 0); /* transform_8x8_mode and scaling matrix absent */ cats_h264__se1373(&b, s->color.cr_qp_offset);
  }
  cats_h264__end(&b);
  return b.bad || cats_h264__nal(out, cap, used, 8, rb, b.pos / 8) ? -2 : 0;
}
static inline int cats_h264__headers1717(const cats_h264_exact_stream_v1693 *s, uint8_t *out, size_t cap, size_t *used, unsigned cabac)
{
  return cats_h264__headers1719(s, out, cap, used, cabac, 1, 0);
}
static inline int cats_h264__headers1693(const cats_h264_exact_stream_v1693 *s, uint8_t *out, size_t cap, size_t *used)
{
  return cats_h264__headers1717(s, out, cap, used, 0);
}
static inline int cats_h264__match1693(const cats_h264_exact_stream_v1693 *s, const uint16_t *cur, unsigned bx, unsigned by, cats_h264__mv1373 mv)
{
  unsigned planes = s->config.chroma ? 3u : 1u;
  if (mv.x % 4 || mv.y % 4)return 0;
  for (unsigned p = 0; p < planes; p++) {
    unsigned sx = cats_h264__sx1693(s->config.chroma, p), sy = cats_h264__sy1693(s->config.chroma, p), w = 16 / sx, h = 16 / sy;
    int x = (int)(bx * w) + mv.x / (4 * (int)sx), y = (int)(by * h) + mv.y / (4 * (int)sy);
    if (mv.x % (4 * (int)sx) || mv.y % (4 * (int)sy) || x < 0 || y < 0||x+(int)w>(int)s->stride[p]||y+(int)h>(int)(s->mh * h))return 0;
    const uint16_t *a = cur + s->offset[p] + (size_t)by * h * s->stride[p] + bx * w,*b = s->reference + s->offset[p] + (size_t)y * s->stride[p] + x;
    for (unsigned j = 0; j < h; j++)if (memcmp(a + j * s->stride[p], b + j * s->stride[p], w * sizeof(*a)))return 0;
  }
  return 1;
}
static inline unsigned cats_h264__mv_cost1693(int d)
{
  unsigned v = (unsigned)(d <= 0 ? -2 * d : 2 * d - 1) +1, n = 1;
  while (v > 1) {
    v >>= 1;
    n += 2;
  }
  return n;
}
/* Exact zero-residual I16x16 modes. For chroma subsampling use normative
 * horizontal/vertical chroma modes; chroma DC is tested per 4x4 block. */
static inline int cats_h264__intra1693(const cats_h264_exact_stream_v1693 *s, const uint16_t *cur, unsigned bx, unsigned by, unsigned *ym, unsigned *cm)
{
  unsigned valid[3] = {0, 0, 0}, planes = s->config.chroma ? 3u : 1u;
  for (unsigned p = 0; p < planes; p++) {
    unsigned sx = cats_h264__sx1693(s->config.chroma, p), sy = cats_h264__sy1693(s->config.chroma, p), w = 16 / sx, h = 16 / sy;
    size_t st = s->stride[p];
    const uint16_t *a = cur + s->offset[p] + (size_t)by * h * st + bx * w;
    unsigned vert = by != 0, horiz = bx != 0, dc = 1;
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
        unsigned v = a[y * st + x];
        if (vert && v != a[(ptrdiff_t)x - (ptrdiff_t)st])vert = 0;
        if (horiz && v != a[(ptrdiff_t)(y * st) -1])horiz = 0;
      }
    if (!p || s->config.chroma == 3) {
      unsigned sum = 0, n = 0;
      if (by) {
        for (unsigned x = 0; x < 16; x++)sum += a[(ptrdiff_t)x - (ptrdiff_t)st];
        n += 16;
      }
      if (bx) {
        for (unsigned y = 0; y < 16; y++)sum += a[(ptrdiff_t)(y * st) -1];
        n += 16;
      }
      unsigned pred = n ? (sum + n / 2) / n : 1u << (s->config.depth - 1);
      for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++)if (a[y * st + x] != pred)dc = 0;
    } else {
      for (unsigned j = 0; j < h / 4; j++)for (unsigned i = 0; i < w / 4; i++) {
          unsigned ut = by != 0, ul = bx != 0, sum = 0, n = 0;
          if (ut && ul) {
            if (j == 0 && i == 1)ul = 0;
            else if (j > 0 && i == 0)ut = 0;
          }
          if (ut) {
            for (unsigned x = 0; x < 4; x++)sum += a[(ptrdiff_t)(i * 4 + x) - (ptrdiff_t)st];
            n += 4;
          }
          if (ul) {
            for (unsigned y = 0; y < 4; y++)sum += a[(ptrdiff_t)((j * 4 + y) * st) -1];
            n += 4;
          }
          unsigned pred = n ? (sum + n / 2) / n : 1u << (s->config.depth - 1);
          for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++)if (a[(j * 4 + y) * st + i * 4 + x] != pred)dc = 0;
        }
    }
    valid[p] = vert | (horiz << 1) | (dc << 2);
  }
  if (s->config.chroma == 3)valid[0] &= valid[1] & valid[2];
  if (!valid[0])return 0;
  *ym = valid[0] & 1u ? 0u : valid[0] & 2u ? 1u : 2u;
  *cm = 0;
  if (s->config.chroma == 1 || s->config.chroma == 2) {
    unsigned c = valid[1] & valid[2];
    if (!c)return 0;
    *cm = c & 4u ? 0u : c & 2u ? 1u : 2u;
  }
  return 1;
}
/* Extended CAVLC level prefixes are required for high-depth exact residuals.
 * Keep the legacy constrained coefficient encoder unchanged. */
static inline void cats_h264__coeff1693(cats_h264__bits *b, unsigned nc, const int coeff[16], uint8_t *nz, unsigned count)
{
  static const uint8_t scan8[8] = {0, 2, 1, 4, 6, 3, 5, 7};
  static const uint8_t tl8[36] = {1, 0, 0, 0, 7, 2, 0, 0, 7, 7, 3, 0, 9, 7, 7, 5, 9, 9, 7, 6, 10, 10, 9, 7, 11, 11, 10, 7, 12, 12, 11, 10, 13, 12, 12, 11};
  static const uint8_t tb8[36] = {1, 0, 0, 0, 15, 1, 0, 0, 14, 13, 1, 0, 7, 12, 11, 1, 6, 5, 10, 1, 7, 6, 4, 9, 7, 6, 5, 8, 7, 6, 5, 4, 7, 5, 4, 4};
  static const uint8_t zl8[7][8] = {{1, 3, 3, 4, 4, 4, 5, 5}, {3, 2, 3, 3, 3, 3, 3}, {3, 3, 2, 2, 3, 3}, {3, 2, 2, 2, 3}, {2, 2, 2, 2}, {2, 2, 1}, {1, 1}};
  static const uint8_t zb8[7][8] = {{1, 2, 3, 2, 3, 1, 1, 0}, {0, 1, 1, 4, 5, 6, 7}, {0, 1, 1, 2, 6, 7}, {6, 0, 1, 2, 7}, {0, 1, 2, 3}, {0, 1, 1}, {0, 1}};
  unsigned pos[16], n = 0, t = 0;
  int lev[16];
  for (unsigned j = 0; j < count; j++) {
    unsigned at = count == 4 ? j : count == 8 ? scan8[j] : cats_h264__scan1375[j + (count == 15)];
    if (coeff[at]) {
      pos[n] = j;
      lev[n++] = coeff[at];
    }
  }
  while (t < n && t < 3 && abs(lev[n - 1 - t]) == 1)t++;
  *nz = (uint8_t)n;
  unsigned k = 4 * n + t;
  if (count == 4)cats_h264__put(b, cats_h264__cdl1376[k], cats_h264__cdb1376[k]);
  else if (count == 8)cats_h264__put(b, tl8[k], tb8[k]);
  else if (nc == 3)cats_h264__put(b, 6, n ? k - 4 : 3);
  else cats_h264__put(b, cats_h264__tl1375[nc][k], cats_h264__tb1375[nc][k]);
  if (!n)return;
  for (unsigned j = 0; j < t; j++)cats_h264__put(b, 1, lev[n - 1 - j] < 0);
  unsigned s = n > 10 && t < 3;
  for (unsigned j = t; j < n; j++) {
    int v = lev[n - 1 - j];
    unsigned code = 2u * (unsigned)abs(v) -2u+(v < 0);
    if (j == t && t < 3)code -= 2;
    for (unsigned p = 0; p <= 22; p++) {
      unsigned bits, base = cats_h264__levelbase1375(p, s, &bits);
      if (code >= base && code - base < (1u << bits)) {
        cats_h264__put(b, p, 0);
        cats_h264__put(b, 1, 1);
        cats_h264__put(b, bits, code - base);
        break;
      }
      if (p == 22)b->bad = 1;
    }
    s = cats_h264__suffix1375(s, v);
  }
  unsigned z = pos[n - 1] + 1 - n;
  if (n < count) {
    if (count == 4)cats_h264__put(b, cats_h264__czl1376[n - 1][z], cats_h264__czb1376[n - 1][z]);
    else if (count == 8)cats_h264__put(b, zl8[n - 1][z], zb8[n - 1][z]);
    else cats_h264__put(b, cats_h264__zl1375[n - 1][z], cats_h264__zb1375[n - 1][z]);
  }
  for (unsigned j = n - 1; j && z; j--) {
    unsigned r = pos[j] - pos[j - 1] - 1, k2 = z > 6 ? 6 : z - 1;
    cats_h264__put(b, cats_h264__rl1375[k2][r], cats_h264__rb1375[k2][r]);
    z -= r;
  }
}
static inline uint8_t *cats_h264__nzplane1693(const cats_h264_exact_stream_v1693 *s, uint8_t *nz, unsigned p)
{
  return nz + s->offset[p] / 16;
}
static inline void cats_h264__nzfill1693(const cats_h264_exact_stream_v1693 *s, uint8_t *nz, unsigned bx, unsigned by, unsigned val)
{
  for (unsigned p = 0; p < (s->config.chroma ? 3u : 1u); p++) {
    unsigned w = 4 / cats_h264__sx1693(s->config.chroma, p), h = 4 / cats_h264__sy1693(s->config.chroma, p);
    size_t st = s->stride[p] / 4;
    uint8_t *a = cats_h264__nzplane1693(s, nz, p) + (size_t)by * h * st + bx * w;
    for (unsigned y = 0; y < h; y++)memset(a + y * st, (int)val, w);
  }
}
static inline void cats_h264__nzcopy1693(const cats_h264_exact_stream_v1693 *s, uint8_t *nz, unsigned bx, unsigned by, uint8_t local[48], unsigned restore)
{
  for (unsigned p = 0; p < (s->config.chroma ? 3u : 1u); p++) {
    unsigned w = 4 / cats_h264__sx1693(s->config.chroma, p), h = 4 / cats_h264__sy1693(s->config.chroma, p);
    size_t st = s->stride[p] / 4;
    uint8_t *a = cats_h264__nzplane1693(s, nz, p) + (size_t)by * h * st + bx * w;
    for (unsigned y = 0; y < h; y++) {
      if (restore)memcpy(a + y * st, local + 16 * p + y * w, w);
      else memcpy(local + 16 * p + y * w, a + y * st, w);
    }
  }
}
static inline unsigned cats_h264__dc4pred1693(const uint16_t *a, size_t st, unsigned top, unsigned left, unsigned depth)
{
  unsigned sum = 0, n = 0;
  if (top) {
    for (unsigned x = 0; x < 4; x++)sum += a[(ptrdiff_t)x - (ptrdiff_t)st];
    n += 4;
  }
  if (left) {
    for (unsigned y = 0; y < 4; y++)sum += a[(ptrdiff_t)(y * st) -1];
    n += 4;
  }
  return n ? (sum + n / 2) / n : 1u << (depth - 1);
}
/* v1694: high-bit-depth normative fractional inter prediction. For 4:4:4,
 * chroma uses the luma filter; subsampled chroma is bilinear. All taps
 * clamp to the coded (padded) picture, and the diagonal is rounded once. */
static inline unsigned cats_h264__sample1694(const uint16_t *r, int w, int h, int x, int y)
{
  x = x < 0 ? 0 : x >= w ? w - 1 : x;
  y = y < 0 ? 0 : y >= h ? h - 1 : y;
  return r[(size_t)y * w + x];
}
static inline int cats_h264__tap1694(const uint16_t *r, int w, int h, int x, int y, unsigned vert)
{
  static const int k[6] = {1, -5, 20, 20, -5, 1};
  int v = 0;
  for (int i = 0; i < 6; i++)v += k[i] * (int)cats_h264__sample1694(r, w, h, x + (vert ? 0 : i - 2), y + (vert ? i - 2 : 0));
  return v;
}
static inline unsigned cats_h264__half1694(const uint16_t *r, int w, int h, int x, int y, unsigned hx, unsigned hy, unsigned depth)
{
  if (!hx && !hy)return cats_h264__sample1694(r, w, h, x, y);
  int v;
  if (!hx || !hy)v = cats_h264__floor_shift(cats_h264__tap1694(r, w, h, x, y, hy != 0) +16, 5);
  else {
    static const int k[6] = {1, -5, 20, 20, -5, 1};
    int sum = 0;
    for (int i = 0; i < 6; i++)sum += k[i] * cats_h264__tap1694(r, w, h, x, y + i - 2, 0);
    v = cats_h264__floor_shift(sum + 512, 10);
  }
  int hi = (1 << depth) -1;
  return (unsigned)(v < 0 ? 0 : v > hi ? hi : v);
}
static inline unsigned cats_h264__predict1694(const cats_h264_exact_stream_v1693 *s, unsigned p, unsigned xx, unsigned yy, cats_h264__mv1373 mv)
{
  unsigned sx = cats_h264__sx1693(s->config.chroma, p), sy = cats_h264__sy1693(s->config.chroma, p), depth = s->config.depth;
  const uint16_t *r = s->reference + s->offset[p];
  int w = (int)s->stride[p], h = (int)(s->mh * 16 / sy), qx = (int)xx * 4 * (int)sx + mv.x, qy = (int)yy * 4 * (int)sy + mv.y;
  unsigned xs = sx == 2 ? 3u : 2u, ys = sy == 2 ? 3u : 2u;
  int x = cats_h264__floor_shift(qx, xs), y = cats_h264__floor_shift(qy, ys);
  unsigned dx = (unsigned)(qx - x * (1 << xs)), dy = (unsigned)(qy - y * (1 << ys));
  if (!dx && !dy)return cats_h264__sample1694(r, w, h, x, y);
  if (sx == 2) {
    unsigned a = cats_h264__sample1694(r, w, h, x, y), b = cats_h264__sample1694(r, w, h, x + 1, y), c = cats_h264__sample1694(r, w, h, x, y + 1), d = cats_h264__sample1694(r, w, h, x + 1, y + 1), v = 1u << ys;
    return ((8 - dx) * (v - dy) * a + dx * (v - dy) * b + (8 - dx) * dy * c + dx * dy * d + 4 * v) >> (3 + ys);
  }
  if (!(dx & 1u) && !(dy & 1u))return cats_h264__half1694(r, w, h, x, y, dx, dy, depth);
  unsigned a, b;
  if ((dx & 1u) && (dy & 1u)) {
    a = cats_h264__half1694(r, w, h, x, y + (dy == 3), 2, 0, depth);
    b = cats_h264__half1694(r, w, h, x + (dx == 3), y, 0, 2, depth);
  } else if (dx & 1u) {
    a = cats_h264__half1694(r, w, h, x, y, dx - 1, dy, depth);
    b = cats_h264__half1694(r, w, h, x + (dx == 3), y, dx == 3 ? 0 : 2, dy, depth);
  } else {
    a = cats_h264__half1694(r, w, h, x, y, dx, dy - 1, depth);
    b = cats_h264__half1694(r, w, h, x, y + (dy == 3), dx, dy == 3 ? 0 : 2, depth);
  }
  return (a + b + 1) >> 1;
}
/* v1720: explicit P-slice weighted prediction. Fixed log2 denominator 5.
 * Offsets are syntax values in [-128,127], scaled to the coded bit depth.
 * Prediction is rounded and clipped after interpolation (8.4.2.3.2). */
typedef struct {
  int weight[3], offset[3];
  unsigned denom[3];
} cats_h264_weight_v1720;
static inline unsigned cats_h264__weighted_sample1721(unsigned v, unsigned depth, int weight, int offset, unsigned denom)
{
  int z = (int)v * weight;
  if (denom)z = cats_h264__floor_shift(z + (1 << (denom - 1)), denom);
  z += offset * (1 << (depth - 8));
  int hi = (1 << depth) -1;
  return (unsigned)(z < 0 ? 0 : z > hi ? hi : z);
}
static inline unsigned cats_h264__weighted_sample1720(unsigned v, unsigned depth, int weight, int offset)
{
  return cats_h264__weighted_sample1721(v, depth, weight, offset, 5);
}
static inline unsigned cats_h264__predict1720(const cats_h264_exact_stream_v1693 *s, unsigned p, unsigned x, unsigned y, cats_h264__mv1373 mv, const cats_h264_weight_v1720 *wp)
{
  unsigned v = cats_h264__predict1694(s, p, x, y, mv);
  return wp ? cats_h264__weighted_sample1721(v, s->config.depth, wp->weight[p], wp->offset[p], wp->denom[p]) : v;
}
static inline int cats_h264__round_ratio1720(int64_t a, int64_t b)
{
  return a >= 0 ? (int)((a + b / 2) / b) : -(int)((-a + b / 2) / b);
}
static inline int cats_h264__clamp1720(int x, int lo, int hi)
{
  return x < lo ? lo : x > hi ? hi : x;
}
/* Bounded deterministic regression on colocated visible samples. Compare
 * identity, pure offset and affine prediction by sampled reconstruction SSE.
 * Sampling is capped at 16384 per plane to bound 64-bit covariance products.
 * Fit never uses the uncommitted reconstruction, and no reference is changed. */
static inline void cats_h264__fit_weight1720(const cats_h264_exact_stream_v1693 *s, const uint16_t *src, const uint16_t *ref, cats_h264_weight_v1720 *wp)
{
  for (unsigned p = 0; p < 3; p++) {
    wp->weight[p] = 32;
    wp->offset[p] = 0;
    wp->denom[p] = 5;
  }
  for (unsigned p = 0; p < (s->config.chroma ? 3u : 1u); p++) {
    unsigned w = s->config.width / cats_h264__sx1693(s->config.chroma, p), h = s->config.height / cats_h264__sy1693(s->config.chroma, p), step = 1;
    while ((uint64_t)((w + step - 1) / step) * ((h + step - 1) / step) > 16384u)step *= 2;
    const uint16_t *a = src + s->offset[p],*r = ref + s->offset[p];
    size_t st = s->stride[p];
    int64_t n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
    int scale = 1 << (s->config.depth - 8);
    for (unsigned y = 0; y < h; y += step)for (unsigned x = 0; x < w; x += step) {
        int64_t u = r[(size_t)y * st + x], v = a[(size_t)y * st + x];
        n++;
        sx += u;
        sy += v;
        sxx += u * u;
        sxy += u * v;
      }
    int64_t var = n * sxx - sx * sx, cov = n * sxy - sx * sy;
    int gain = 32;
    if (var > 0) { /* Clip before division to bound the returned int. */
      if (cov <= 0)gain = 0;
      else if (cov * 32 >= var * 127)gain = 127;
      else gain = cats_h264__round_ratio1720(cov * 32, var);
    }
    int weights[3] = {32, 32, gain}, offsets[3] = {0, cats_h264__clamp1720(cats_h264__round_ratio1720(sy - sx, n * scale), -128, 127), cats_h264__clamp1720(cats_h264__round_ratio1720(32 * sy - gain * sx, 32 * n * scale), -128, 127)};
    uint64_t best = UINT64_MAX;
    for (unsigned i = 0; i < 3; i++) {
      uint64_t cost = i ? (uint64_t)scale * scale * 16u : 0; /* discourage tiny gains */
      for (unsigned y = 0; y < h; y += step)for (unsigned x = 0; x < w; x += step) {
          size_t j = (size_t)y * st + x;
          int d = (int)a[j] - (int)cats_h264__weighted_sample1720(r[j], s->config.depth, weights[i], offsets[i]);
          cost += (uint64_t)((int64_t)d * d);
        }
      if (cost < best) {
        best = cost;
        wp->weight[p] = weights[i];
        wp->offset[p] = offsets[i];
      }
    }
  }
}
/* v1721: signed weights and shared per-slice luma/chroma denominators.
 * Restrict denom to 0..6: identity is always representable explicitly even
 * when the joint chroma flag is set for only one component. */
typedef struct {
  int weight, offset;
  uint64_t cost;
} cats_h264__fit1721;
static inline unsigned cats_h264__se_bits1721(int x)
{
  return cats_h264__mv_cost1693(x);
}
static inline void cats_h264__fit_plane1721(const cats_h264_exact_stream_v1693 *s, const uint16_t *src, const uint16_t *ref, unsigned p, cats_h264__fit1721 out[7])
{
  unsigned w = s->config.width / cats_h264__sx1693(s->config.chroma, p), h = s->config.height / cats_h264__sy1693(s->config.chroma, p), step = 1;
  while ((uint64_t)((w + step - 1) / step) * ((h + step - 1) / step) > 16384u)step *= 2;
  const uint16_t *a = src + s->offset[p],*r = ref + s->offset[p];
  size_t st = s->stride[p];
  int64_t n = 0, sx = 0, sy = 0, sxx = 0, sxy = 0;
  int scale = 1 << (s->config.depth - 8);
  for (unsigned y = 0; y < h; y += step)for (unsigned x = 0; x < w; x += step) {
      int64_t u = r[(size_t)y * st + x], v = a[(size_t)y * st + x];
      n++;
      sx += u;
      sy += v;
      sxx += u * u;
      sxy += u * v;
    }
  int64_t var = n * sxx - sx * sx, cov = n * sxy - sx * sy;
  /* |cov| <= n*n*max_sample^2/4; multiplying by 128 fits int64. */
  uint64_t penalty = (uint64_t)scale * scale * 2u;
  for (unsigned den = 0; den <= 6; den++) {
    int unit = 1 << den, gain = unit;
    if (var > 0) {
      int64_t num = cov * unit;
      if (num <= -128 * var)gain = -128;
      else if (num >= 127 * var)gain = 127;
      else gain = cats_h264__round_ratio1720(num, var);
    }
    /* Search near the rounded regression and two exact identity-gain cases.
     * Refit a syntax offset for each candidate, try its immediate neighbours,
     * and score clipped, integer-rounded prediction, not floating-point fit. */
    out[den].cost = UINT64_MAX;
    for (unsigned k = 0; k < 7; k++) {
      int g = k < 2 ? unit : cats_h264__clamp1720(gain + (int)k - 4, -128, 127);
      int off = k == 0 ? 0 : cats_h264__clamp1720(cats_h264__round_ratio1720(unit * sy - g * sx, (int64_t)unit * n * scale), -128, 127);
      for (int delta = k == 0 ? 0 : -1; delta <= (k == 0 ? 0 : 1); delta++) {
        int o = cats_h264__clamp1720(off + delta, -128, 127);
        uint64_t cost = (g == unit && !o) ? 0 : penalty * (cats_h264__se_bits1721(g) + cats_h264__se_bits1721(o));
        for (unsigned y = 0; y < h && cost < out[den].cost; y += step)for (unsigned x = 0; x < w && cost < out[den].cost; x += step) {
            size_t j = (size_t)y * st + x;
            int e = (int)a[j] - (int)cats_h264__weighted_sample1721(r[j], s->config.depth, g, o, den);
            cost += (uint64_t)((int64_t)e * e);
          }
        if (cost < out[den].cost) {
          out[den].cost = cost;
          out[den].weight = g;
          out[den].offset = o;
        }
      }
    }
  }
}
static inline void cats_h264__fit_slice1721(const cats_h264_exact_stream_v1693 *s, const uint16_t *src, const uint16_t *const *refs, unsigned active, cats_h264_weight_v1720 *wp)
{
  cats_h264__fit1721 fit[4][3][7];
  unsigned planes = s->config.chroma ? 3u : 1u, den[3] = {0, 0, 0};
  uint64_t best[2] = {UINT64_MAX, UINT64_MAX};
  for (unsigned i = 0; i < active; i++)for (unsigned p = 0; p < planes; p++)cats_h264__fit_plane1721(s, src, refs[i], p, fit[i][p]);
  for (unsigned d = 0; d <= 6; d++) {
    uint64_t cost[2] = {0, 0};
    for (unsigned i = 0; i < active; i++)for (unsigned p = 0; p < planes; p++)cost[p != 0] += fit[i][p][d].cost;
    for (unsigned k = 0; k < 2; k++)if (cost[k] < best[k]) {
        best[k] = cost[k];
        den[k] = d;
      }
  }
  den[2] = den[1];
  for (unsigned i = 0; i < active; i++)for (unsigned p = 0; p < 3; p++) {
      wp[i].denom[p] = den[p];
      wp[i].weight[p] = p < planes ? fit[i][p][den[p]].weight : 1 << den[p];
      wp[i].offset[p] = p < planes ? fit[i][p][den[p]].offset : 0;
    }
}
/* Lossless interoperability: use unit gains and integer syntax offsets only.
 * Fit by sampled mean difference, then evaluate exact clipped SSE. Keeping
 * unit gains avoids known decoder SIMD/scalar differences for fractional
 * signed gains in high-depth streams. */
static inline void cats_h264__fit_offset1722(const cats_h264_exact_stream_v1693 *s, const uint16_t *src, const uint16_t *ref, cats_h264_weight_v1720 *wp)
{
  unsigned depth = s->config.depth, planes = s->config.chroma ? 3u : 1u;
  int scale = 1 << (depth - 8);
  for (unsigned p = 0; p < 3; p++) {
    wp->denom[p] = 0;
    wp->weight[p] = 1;
    wp->offset[p] = 0;
  }
  for (unsigned p = 0; p < planes; p++) {
    unsigned w = s->config.width / cats_h264__sx1693(s->config.chroma, p), h = s->config.height / cats_h264__sy1693(s->config.chroma, p), step = 1;
    while ((uint64_t)((w + step - 1) / step) * ((h + step - 1) / step) > 16384u)step *= 2;
    size_t st = s->stride[p];
    const uint16_t *a = src + s->offset[p],*r = ref + s->offset[p];
    int64_t sum = 0, n = 0;
    for (unsigned y = 0; y < h; y += step)for (unsigned x = 0; x < w; x += step) {
        size_t j = (size_t)y * st + x;
        sum += (int)a[j] - (int)r[j];
        n++;
      }
    int fit = cats_h264__clamp1720(cats_h264__round_ratio1720(sum, n * scale), -128, 127);
    uint64_t best = UINT64_MAX;
    for (int k = -3; k <= 2; k++) {
      int off = k == -3 ? 0 : cats_h264__clamp1720(fit + k, -128, 127);
      uint64_t cost = off ? (uint64_t)scale * scale * (cats_h264__se_bits1721(off) +2) : 0;
      for (unsigned y = 0; y < h && cost < best; y += step)for (unsigned x = 0; x < w && cost < best; x += step) {
          size_t j = (size_t)y * st + x;
          int d = (int)a[j] - (int)cats_h264__weighted_sample1721(r[j], depth, 1, off, 0);
          cost += (uint64_t)((int64_t)d * d);
        }
      if (cost < best) {
        best = cost;
        wp->offset[p] = off;
      }
    }
  }
}
static inline void cats_h264__weight_table1720(cats_h264__bits *b, unsigned ch, const cats_h264_weight_v1720 *wp, unsigned active)
{
  unsigned dy = wp[0].denom[0], dc = wp[0].denom[1];
  int yunit = 1 << dy, cunit = 1 << dc;
  cats_h264__ue(b, dy);
  if (ch)cats_h264__ue(b, dc);
  for (unsigned i = 0; i < active; i++) {
    unsigned y = wp[i].weight[0] != yunit || wp[i].offset[0] != 0;
    cats_h264__put(b, 1, y);
    if (y) {
      cats_h264__se1373(b, wp[i].weight[0]);
      cats_h264__se1373(b, wp[i].offset[0]);
    }
    if (ch) {
      unsigned c = wp[i].weight[1] != cunit || wp[i].offset[1] != 0 || wp[i].weight[2] != cunit || wp[i].offset[2] != 0;
      cats_h264__put(b, 1, c);
      if (c)for (unsigned p = 1; p < 3; p++) {
          cats_h264__se1373(b, wp[i].weight[p]);
          cats_h264__se1373(b, wp[i].offset[p]);
        }
    }
  }
}
static inline unsigned cats_h264__subpel1694(const cats_h264_exact_stream_v1693 *s, cats_h264__mv1373 v)
{
  return v.x % (4 * (int)cats_h264__sx1693(s->config.chroma, 1)) != 0 || v.y % (4 * (int)cats_h264__sy1693(s->config.chroma, 1)) != 0;
}
static inline int cats_h264__match1694(const cats_h264_exact_stream_v1693 *s, const uint16_t *cur, unsigned bx, unsigned by, cats_h264__mv1373 v, unsigned quarter)
{
  if (!quarter)return cats_h264__match1693(s, cur, bx, by, v);
  for (unsigned p = 0; p < (s->config.chroma ? 3u : 1u); p++) {
    unsigned w = 16 / cats_h264__sx1693(s->config.chroma, p), h = 16 / cats_h264__sy1693(s->config.chroma, p);
    size_t st = s->stride[p];
    const uint16_t *a = cur + s->offset[p] + (size_t)by * h * st + bx * w;
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++)if (a[y * st + x] != cats_h264__predict1694(s, p, bx * w + x, by * h + y, v))return 0;
  }
  return 1;
}
/* Bounded coarse integer search then quarter refinement, sparse luma and
 * chroma SAD with an MV-bit tie break. Exact matches / residual bit costs
 * are checked on every sample before coding. */
static inline unsigned cats_h264__sad1720(const cats_h264_exact_stream_v1693 *s, const uint16_t *cur, unsigned bx, unsigned by, cats_h264__mv1373 v, unsigned limit, const cats_h264_weight_v1720 *wp)
{
  unsigned sad = 0;
  for (unsigned p = 0; p < (s->config.chroma ? 3u : 1u); p++) {
    unsigned w = 16 / cats_h264__sx1693(s->config.chroma, p), h = 16 / cats_h264__sy1693(s->config.chroma, p);
    size_t st = s->stride[p];
    const uint16_t *a = cur + s->offset[p] + (size_t)by * h * st + bx * w;
    for (unsigned y = 0; y < h; y += 4)for (unsigned x = 0; x < w; x += 4) {
        sad += (unsigned)abs((int)a[y * st + x] - (int)cats_h264__predict1720(s, p, bx * w + x, by * h + y, v, wp));
        if (sad > limit)return sad;
      }
  }
  return sad;
}
static inline cats_h264__mv1373 cats_h264__search1720(const cats_h264_exact_stream_v1693 *s, const uint16_t *cur, unsigned bx, unsigned by, cats_h264__mv1373 pred, const cats_h264_weight_v1720 *wp)
{
  cats_h264__mv1373 best = {0, 0, 0};
  int r = (int)s->config.radius * 4;
  unsigned sad = UINT32_MAX, cost = UINT32_MAX;
  for (int y = -r; y <= r; y += 4)for (int x = -r; x <= r; x += 4) {
      cats_h264__mv1373 v = {x, y, 0};
      unsigned z = cats_h264__sad1720(s, cur, bx, by, v, sad, wp), c = cats_h264__mv_cost1693(x - pred.x) + cats_h264__mv_cost1693(y - pred.y);
      if (z < sad || (z == sad && c < cost)) {
        best = v;
        sad = z;
        cost = c;
      }
    }
  cats_h264__mv1373 center = best;
  for (int y = center.y - 3; y <= center.y + 3; y++)for (int x = center.x - 3; x <= center.x + 3; x++) {
      if (x < -r || x > r || y < -r || y > r || (!(x % 4) && !(y % 4)))continue;
      cats_h264__mv1373 v = {x, y, 0};
      unsigned z = cats_h264__sad1720(s, cur, bx, by, v, sad, wp), c = cats_h264__mv_cost1693(x - pred.x) + cats_h264__mv_cost1693(y - pred.y);
      if (z < sad || (z == sad && c < cost)) {
        best = v;
        sad = z;
        cost = c;
      }
    }
  return best;
}

static inline cats_h264__mv1373 cats_h264__search1694(const cats_h264_exact_stream_v1693 *s, const uint16_t *cur, unsigned bx, unsigned by, cats_h264__mv1373 pred)
{
  return cats_h264__search1720(s, cur, bx, by, pred, NULL);
}

/* Predict the entire macroblock exactly, then code raster residuals using
 * transform bypass at QP'Y=0, including 2x2/2x4 chroma DC CAVLC. */
static inline int cats_h264__residual1694(const cats_h264_exact_stream_v1693 *s, const uint16_t *cur, uint8_t *nz, unsigned bx, unsigned by, unsigned idr, unsigned intra, cats_h264__mv1373 v, cats_h264__mv1373 pred, uint8_t *out, size_t cap, size_t *bits, unsigned quarter)
{
  int coeff[3][16][16], dc[2][16];
  unsigned mask = 0, chmask = 0, ch = s->config.chroma, planes = ch ? 3u : 1u;
  cats_h264__bits b = {out, cap, 0, 0};
  memset(coeff, 0, sizeof(coeff));
  memset(dc, 0, sizeof(dc));
  for (unsigned p = 0; p < planes; p++) {
    unsigned sx = cats_h264__sx1693(ch, p), sy = cats_h264__sy1693(ch, p), w = 16 / sx, h = 16 / sy, small = p && (ch == 1 || ch == 2);
    size_t st = s->stride[p];
    const uint16_t *a = cur + s->offset[p] + (size_t)by * h * st + bx * w,*r = NULL;
    if (!intra && !quarter) {
      int x = (int)(bx * w) + v.x / (4 * (int)sx), y = (int)(by * h) + v.y / (4 * (int)sy);
      if (v.x % (4 * (int)sx) || v.y % (4 * (int)sy) || x < 0 || y < 0||x+(int)w>(int)st||y+(int)h>(int)(s->mh * h))return 0;
      r = s->reference + s->offset[p] + (size_t)y * st + x;
    }
    for (unsigned k = 0; k < w * h / 16; k++) {
      unsigned ix = small ? k % (w / 4) : cats_h264__dc_x1374(k), iy = small ? k / (w / 4) : cats_h264__dc_y1374(k), px = 4 * ix, py = 4 * iy, mid = 0;
      if (intra) {
        unsigned top, left;
        const uint16_t *at;
        if (small) {
          top = by != 0;
          left = bx != 0;
          if (top && left) {
            if (iy == 0 && ix == 1)left = 0;
            else if (iy > 0 && ix == 0)top = 0;
          }
          at = a + px + (size_t)py * st;
          /* Chroma DC uses the outside macroblock edges, not earlier subblocks. */
          unsigned sum = 0, n = 0;
          if (top) {
            for (unsigned x = 0; x < 4; x++)sum += a[(ptrdiff_t)(px + x) - (ptrdiff_t)st];
            n += 4;
          }
          if (left) {
            for (unsigned y = 0; y < 4; y++)sum += a[(ptrdiff_t)((py + y) * st) -1];
            n += 4;
          }
          mid = n ? (sum + n / 2) / n : 1u << (s->config.depth - 1);
          (void)at;
        } else {
          top = by || iy;
          left = bx || ix;
          at = a + px + (size_t)py * st;
          mid = cats_h264__dc4pred1693(at, st, top, left, s->config.depth);
        }
      }
      for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
          size_t j = (size_t)(py + y) * st + px + x;
          int d = (int)a[j] - (int)(intra ? mid : quarter ? cats_h264__predict1694(s, p, bx * w + px + x, by * h + py + y, v) : r[j]);
          coeff[p][k][y * 4 + x] = d;
          if (d) {
            if (small) {
              if (x || y)chmask = 32;
              else if (chmask < 16)chmask = 16;
            } else mask |= 1u << (k / 4);
          }
        }
      if (small)dc[p - 1][k] = coeff[p][k][0];
    }
  }
  if (!intra && !mask && !chmask)return 0;
  if (intra) {
    cats_h264__ue(&b, idr ? 0u : 5u);
    for (unsigned k = 0; k < 16; k++)cats_h264__put(&b, 1, 1);
    if (ch == 1 || ch == 2)cats_h264__ue(&b, 0);
  } else {
    cats_h264__ue(&b, 0);
    cats_h264__se1373(&b, v.x - pred.x);
    cats_h264__se1373(&b, v.y - pred.y);
  }
  if (ch == 1 || ch == 2) {
    unsigned cb = mask | chmask, code = 0;
    if (intra) {
      while (code < 48 && cats_h264__icbp1378[code] != cb)code++;
    } else code = cats_h264__cbpenc1376(cb);
    if (code >= 48)return 0;
    cats_h264__ue(&b, code);
  } else {
    static const uint8_t ic[16] = {15, 0, 7, 11, 13, 14, 3, 5, 10, 12, 1, 2, 4, 8, 6, 9}, pc[16] = {0, 1, 2, 4, 8, 3, 5, 10, 12, 15, 7, 11, 13, 14, 6, 9};
    const uint8_t *tab = intra ? ic : pc;
    unsigned code = 0;
    while (code < 16 && tab[code] != mask)code++;
    if (code >= 16)return 0;
    cats_h264__ue(&b, code);
  }
  if (mask || chmask)cats_h264__se1373(&b, 0);
  for (unsigned p = 0; p < (ch == 3 ? 3u : 1u); p++) {
    uint8_t *z = cats_h264__nzplane1693(s, nz, p);
    unsigned st = (unsigned)s->stride[p] / 4;
    for (unsigned k = 0; k < 16; k++) {
      unsigned x = bx * 4 + cats_h264__dc_x1374(k), y = by * 4 + cats_h264__dc_y1374(k);
      uint8_t *dst = z + (size_t)y * st + x;
      if (mask & (1u << (k / 4)))cats_h264__coeff1693(&b, cats_h264__nc1374(z, st, x, y), coeff[p][k], dst, 16);
      else *dst = 0;
    }
  }
  if (ch == 1 || ch == 2) {
    uint8_t dummy;
    unsigned n = ch == 1 ? 4u : 8u;
    if (chmask)for (unsigned p = 0; p < 2; p++)cats_h264__coeff1693(&b, 0, dc[p], &dummy, n);
    for (unsigned p = 1; p < 3; p++) {
      uint8_t *z = cats_h264__nzplane1693(s, nz, p);
      unsigned st = (unsigned)s->stride[p] / 4;
      for (unsigned k = 0; k < n; k++) {
        unsigned x = bx * 2 + k % 2, y = by * (n / 2) + k / 2;
        uint8_t *dst = z + (size_t)y * st + x;
        if (chmask == 32)cats_h264__coeff1693(&b, cats_h264__nc1374(z, st, x, y), coeff[p][k], dst, 15);
        else *dst = 0;
      }
    }
  }
  if (b.bad)return 0;
  *bits = b.pos;
  return 1;
}
static inline void cats_h264__copybits1693(cats_h264__bits *b, const uint8_t *p, size_t n)
{
  size_t i = 0;
  while (n >= 8) {
    cats_h264__put(b, 8, p[i++]);
    n -= 8;
  }
  if (n)cats_h264__put(b, (unsigned)n, p[i] >> (8 - n));
}
static inline int cats_h264__exact_push1694(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_exact_packet_v1693 *meta, unsigned quarter, size_t *subpel)
{
  size_t sp = 0;
  cats_h264_exact_packet_v1693 m;
  uint16_t *cur = NULL;
  uint8_t *rb = NULL,*out = NULL,*nz = NULL;
  cats_h264__mv1373 *mv = NULL;
  size_t used = 0, off = 0, rbcap, outcap, mbs;
  int rc = -2;
  if (!s || !s->samples || s->entropy_cabac || !input || samples != s->samples || !output || !meta || s->frames == UINT64_MAX)return -1;
  for (size_t i = 0; i < samples; i++)if (input[i] >= (1u << s->config.depth))return -1;
  memset(&m, 0, sizeof(m));
  m.idr = (s->frames % s->config.gop) == 0;
  m.frame_index = s->frames;
  m.profile = s->profile;
  m.level = s->level;
  unsigned planes = s->config.chroma ? 3u : 1u;
  mbs = (size_t)s->mw * s->mh;
  rbcap = (s->padded_samples * s->config.depth + 7) / 8 + mbs * 16 + 128;
  outcap = rbcap + rbcap / 2 + 512;
  cur = (uint16_t*)malloc(s->padded_samples * sizeof(*cur));
  rb = (uint8_t*)malloc(rbcap);
  out = (uint8_t*)malloc(outcap);
  nz = (uint8_t*)calloc(s->padded_samples / 16, 1);
  mv = (cats_h264__mv1373*)malloc(mbs * sizeof(*mv));
  if (!cur || !rb || !out || !nz || !mv)goto done;
  for (unsigned p = 0; p < planes; p++) {
    unsigned sx = cats_h264__sx1693(s->config.chroma, p), sy = cats_h264__sy1693(s->config.chroma, p), w = s->config.width / sx, h = s->config.height / sy;
    size_t st = s->stride[p];
    uint16_t *a = cur + s->offset[p];
    for (unsigned y = 0; y < s->mh * 16u / sy; y++) {
      const uint16_t *row = input + off + (size_t)(y < h ? y : h - 1) * w;
      memcpy(a + y * st, row, w * sizeof(*row));
      for (size_t x = w; x < st; x++)a[y * st + x] = row[w - 1];
    }
    off += (size_t)w * h;
  }
  if (m.idr && cats_h264__headers1693(s, out, outcap, &used))goto done;
  {
    cats_h264__bits b = {rb, rbcap, 0, 0};
    unsigned skiprun = 0, fn = m.idr ? 0 : s->frame_num;
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, m.idr ? 2u : 0u);
    cats_h264__ue(&b, 0);
    cats_h264__put(&b, 8, fn);
    if (m.idr) {
      cats_h264__ue(&b, (unsigned)((s->frames / s->config.gop) & 1u)); /* ref override, list mod, adaptive marking */
      cats_h264__put(&b, 2, 0);
    } else {
      cats_h264__put(&b, 3, 0);
    }
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, 1); /* slice QP delta, disable deblock */
    for (unsigned by = 0; by < s->mh; by++)for (unsigned bx = 0; bx < s->mw; bx++) {
        size_t ix = (size_t)by * s->mw + bx;
        cats_h264__mv1373 intra = {0, 0, -1}, pred = {0, 0, 0}, refined = {0, 0, 0};
        mv[ix] = intra;
        if (!m.idr) {
          cats_h264__mv1373 sk = cats_h264__mvp1373(mv, s->mw, bx, by, 1), best = {0, 0, -1};
          pred = cats_h264__mvp1373(mv, s->mw, bx, by, 0);
          unsigned cost = UINT32_MAX;
          int rad = (int)s->config.radius, sx = (int)cats_h264__sx1693(s->config.chroma, 1), sy = (int)cats_h264__sy1693(s->config.chroma, 1);
          if (cats_h264__match1694(s, cur, bx, by, sk, quarter)) {
            mv[ix] = sk;
            skiprun++;
            m.skip_blocks++;
            sp += cats_h264__subpel1694(s, sk);
            continue;
          }
          if (cats_h264__match1694(s, cur, bx, by, pred, quarter)) {
            best = pred;
            cost = 2;
          }
          for (int y = -(rad / sy) * sy; y <= rad && cost > 2; y += sy)for (int x = -(rad / sx) * sx; x <= rad && cost > 2; x += sx) {
              cats_h264__mv1373 v = {x * 4, y * 4, 0};
              unsigned c = cats_h264__mv_cost1693(v.x - pred.x) + cats_h264__mv_cost1693(v.y - pred.y);
              if (c < cost && cats_h264__match1694(s, cur, bx, by, v, quarter)) {
                best = v;
                cost = c;
              }
            }
          if (quarter && best.ref != 0) {
            refined = cats_h264__search1694(s, cur, bx, by, pred);
            if (cats_h264__match1694(s, cur, bx, by, refined, 1))best = refined;
          }
          cats_h264__ue(&b, skiprun);
          skiprun = 0;
          if (best.ref == 0) {
            cats_h264__ue(&b, 0);
            cats_h264__se1373(&b, best.x - pred.x);
            cats_h264__se1373(&b, best.y - pred.y);
            cats_h264__ue(&b, 0);
            mv[ix] = best;
            m.motion_blocks++;
            sp += cats_h264__subpel1694(s, best);
            continue;
          }
        }
        {
          unsigned ym, cm;
          if (cats_h264__intra1693(s, cur, bx, by, &ym, &cm)) {
            cats_h264__ue(&b, ym + 1u+(m.idr ? 0u : 5u));
            if (s->config.chroma == 1 || s->config.chroma == 2)cats_h264__ue(&b, cm);
            cats_h264__ue(&b, 0);
            for (unsigned p = 0; p < (s->config.chroma == 3 ? 3u : 1u); p++) {
              unsigned nc = cats_h264__nc1374(cats_h264__nzplane1693(s, nz, p), (unsigned)s->stride[p] / 4, bx * 4, by * 4);
              unsigned len, code;
              cats_h264__token1374(nc, 0, &len, &code);
              cats_h264__put(&b, len, code);
            }
            m.intra_blocks++;
            continue;
          }
        }
        if (s->config.residual) {
          uint8_t trial[4096], bestbuf[4096], bestnz[48] = {0};
          size_t bestbits = 0, bits = 0, pcmbits = (s->padded_samples / mbs) * s->config.depth + 9u;
          unsigned bestintra = 1;
          cats_h264__mv1373 bestmv = {0, 0, -1}, zero = {0, 0, 0};
          pcmbits += ((8 - (b.pos + 9u) % 8) % 8);
          for (unsigned k = 0; k < (m.idr ? 1u : quarter ? 4u : 3u); k++) {
            cats_h264__mv1373 v = k == 1 ? pred : k == 3 ? refined : zero;
            unsigned in = k == 0;
            if (k == 2 && !pred.x && !pred.y)continue;
            if (k == 3 && ((v.x == pred.x && v.y == pred.y) || (!v.x && !v.y)))continue;
            cats_h264__nzfill1693(s, nz, bx, by, 0);
            if (cats_h264__residual1694(s, cur, nz, bx, by, m.idr, in, v, pred, trial, sizeof(trial), &bits, quarter) && bits < pcmbits && (!bestbits || bits < bestbits)) {
              bestbits = bits;
              bestintra = in;
              bestmv = v;
              memcpy(bestbuf, trial, (bits + 7) / 8);
              cats_h264__nzcopy1693(s, nz, bx, by, bestnz, 0);
            }
          }
          cats_h264__nzfill1693(s, nz, bx, by, 0);
          if (bestbits) {
            cats_h264__nzcopy1693(s, nz, bx, by, bestnz, 1);
            cats_h264__copybits1693(&b, bestbuf, bestbits);
            if (bestintra)m.intra_residual_blocks++;
            else {
              mv[ix] = bestmv;
              m.inter_residual_blocks++;
              sp += cats_h264__subpel1694(s, bestmv);
            }
            continue;
          }
        }
        cats_h264__ue(&b, m.idr ? 25u : 30u);
        cats_h264__align(&b);
        cats_h264__nzfill1693(s, nz, bx, by, 16);
        m.pcm_blocks++;
        for (unsigned p = 0; p < planes; p++) {
          unsigned w = 16 / cats_h264__sx1693(s->config.chroma, p), h = 16 / cats_h264__sy1693(s->config.chroma, p);
          size_t st = s->stride[p];
          const uint16_t *a = cur + s->offset[p] + (size_t)by * h * st + bx * w;
          for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++)cats_h264__put(&b, s->config.depth, a[y * st + x]);
        }
      }
    if (!m.idr && skiprun)cats_h264__ue(&b, skiprun);
    cats_h264__end(&b);
    if (b.bad || cats_h264__nal(out, outcap, &used, m.idr ? 5u : 1u, rb, b.pos / 8))goto done;
  }
  /* Conservative per-picture cap at Level 5.2 profile bitrate, including
   * Annex B overhead. Not a full HRD/CPB conformance implementation. */
  {
    uint64_t br = s->profile == 100 ? 300000000ull : s->profile == 110 ? 720000000ull : 960000000ull;
    if ((s->config.max_au_bytes && used > s->config.max_au_bytes) || (uint64_t)used * 8u * s->config.fps_num > br * s->config.fps_den || used > UINT64_MAX - s->bytes) {
      rc = -3;
      goto done;
    }
  }
  free(s->reference);
  s->reference = cur;
  cur = NULL;
  s->frame_num = m.idr ? 1u : (s->frame_num + 1u) & 255u;
  s->frames++;
  s->bytes += used;
  m.bytes = used;
  m.total_bytes = s->bytes;
  *output = out;
  out = NULL;
  *meta = m;
  if (subpel) * subpel = sp;
  rc = 0;
done: free(cur);
  free(rb);
  free(out);
  free(nz);
  free(mv);
  return rc;
}

/* Legacy API retains its integer-only search and byte output. */
static inline int cats_h264_exact_push_v1693(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_exact_packet_v1693 *meta)
{
  return cats_h264__exact_push1694(s, input, samples, output, meta, 0, NULL);
}
static inline int cats_h264_exact_qpel_push_v1694(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel)
{
  if (!subpel)return -1;
  return cats_h264__exact_push1694(s, input, samples, output, meta, 1, subpel);
}

/* v1695: progressive FRExt lossy I4x4/P16x16 encoder. Standard 4x4
 * transform quantization and reconstructed-reference prediction; one active
 * reference, CAVLC, default scaling matrices, no loop filter or B pictures.
 * QP is signed QPY, not QP'Y. Legacy APIs still accept only 0..51.
 * v1718 adds the full signed range. No source-depth truncation. */
static inline int cats_h264__round1695(int64_t a, int64_t b)
{
  return (int)(a < 0 ? -((-a + b / 2) / b) : (a + b / 2) / b);
}
static inline unsigned cats_h264__clip1695(int a, unsigned depth)
{
  int hi = (1 << depth) -1;
  return (unsigned)(a < 0 ? 0 : a > hi ? hi : a);
}
static inline void cats_h264__quant1695(const int src[16], const int pred[16], unsigned qp, int c[16])
{
  static const int basis[4][4] = {{2, 2, 2, 2}, {2, 1, -1, -2}, {2, -2, -2, 2}, {1, -2, 2, -1}}, norm[4] = {16, 10, 16, 10};
  for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
      int dot = 0;
      for (unsigned j = 0; j < 4; j++)for (unsigned i = 0; i < 4; i++)dot += (src[4 * j + i] - pred[4 * j + i]) * basis[x][i] * basis[y][j];
      c[4 * y + x] = cats_h264__round1695((int64_t)dot * 256, (int64_t)norm[x] * norm[y] * cats_h264__dq1377(4 * y + x, qp));
    }
}
static inline int cats_h264__hadcoef1695(unsigned n, unsigned k, unsigned i)
{
  static const int h4[4][4] = {{1, 1, 1, 1}, {1, 1, -1, -1}, {1, -1, -1, 1}, {1, -1, 1, -1}};
  unsigned y = k / 2, j = i / 2;
  return (n == 4 ? (y && j ? -1 : 1) : h4[y][j]) * ((k & 1) && (i & 1) ? -1 : 1);
}
static inline void cats_h264__chroma_dc1695(const int sum[8], unsigned n, unsigned qp, int levels[16], int scaled[8])
{
  unsigned q = qp + (n == 8 ? 3 : 0);
  int dq = cats_h264__dq1377(0, q);
  for (unsigned k = 0; k < n; k++) {
    int v = 0;
    for (unsigned i = 0; i < n; i++)v += sum[i] * cats_h264__hadcoef1695(n, k, i);
    levels[k] = cats_h264__round1695((int64_t)v * 2, dq);
  }
  for (unsigned i = 0; i < n; i++) {
    int v = 0;
    for (unsigned k = 0; k < n; k++)v += levels[k] * cats_h264__hadcoef1695(n, k, i);
    scaled[i] = cats_h264__floor_shift(v * dq + (n == 8 ? 2 : 0), n == 8 ? 2 : 1);
  }
}
static inline void cats_h264__mbcopy1695(const cats_h264_exact_stream_v1693 *s, uint16_t *rec, unsigned bx, unsigned by, uint16_t mb[768], unsigned restore)
{
  unsigned k = 0;
  for (unsigned p = 0; p < (s->config.chroma ? 3u : 1u); p++) {
    unsigned w = 16 / cats_h264__sx1693(s->config.chroma, p), h = 16 / cats_h264__sy1693(s->config.chroma, p);
    size_t st = s->stride[p];
    uint16_t *a = rec + s->offset[p] + (size_t)by * h * st + bx * w;
    for (unsigned y = 0; y < h; y++) {
      if (restore)memcpy(a + y * st, mb + k, w * sizeof(*a));
      else memcpy(mb + k, a + y * st, w * sizeof(*a));
      k += w;
    }
  }
}
/* v1697: full-depth directional I4x4 and chroma prediction. Single slice,
 * all neighboring macroblocks available in raster order; inter modes map to DC.
 * H.264 8.3.1 and 8.3.4. No downconversion or external codec. */
typedef struct {
  size_t luma[9], chroma[4];
} cats_h264_intra_stats_v1697;
static inline int cats_h264__i4pred1697(const uint16_t *p, unsigned fw, unsigned x, unsigned y, unsigned i, unsigned mode, unsigned depth, int v[16])
{
  if (mode > 8 || ((mode == 0 || mode == 3 || mode == 7) && !y) || ((mode == 1 || mode == 8) && !x) || ((mode == 4 || mode == 5 || mode == 6) && (!x || !y)))return 0;
  int t[8] = {0}, l[8] = {0}, r[9] = {0}, tl = 0;
  if (y) {
    for (unsigned k = 0; k < 4; k++)t[k] = p[(size_t)(y - 1) * fw + x + k];
    int ar = x + 4 < fw && (!(y & 15u) || (i != 3 && i != 7 && i != 11 && i != 13 && i != 15));
    for (unsigned k = 4; k < 8; k++)t[k] = ar ? p[(size_t)(y - 1) * fw + x + k] : t[3];
  }
  if (x)for (unsigned k = 0; k < 8; k++)l[k] = p[(size_t)(y + (k < 4 ? k : 3)) * fw + x - 1];
  if (x && y)tl = p[(size_t)(y - 1) * fw + x - 1];
  for (unsigned k = 0; k < 4; k++) {
    r[5 + k] = mode == 6 ? l[k] : t[k];
    r[3 - k] = mode == 6 ? t[k] : l[k];
  }
  r[4] = tl;
  for (int j = 0; j < 4; j++)for (int k = 0; k < 4; k++) {
      int a = k, b = j, z, q;
      switch (mode) {
      case 0:
        q = t[k];
        break;
      case 1:
        q = l[j];
        break;
      case 2:
        q = (int)cats_h264__dc4pred1693(p + (size_t)y * fw + x, fw, y != 0, x != 0, depth);
        break;
      case 3:
        z = k + j;
        q = (t[z] + 2 * t[z + 1] + t[z + 2 < 8 ? z + 2 : 7] + 2) / 4;
        break;
      case 4:
        z = 4 + k - j;
        q = (r[z - 1] + 2 * r[z] + r[z + 1] + 2) / 4;
        break;
      case 6:
        a = j;
        b = k; /* fall through */
      case 5:
        z = 2 * a - b;
        if (z >= 0 && !(z & 1)) {
          z = 4 + z / 2;
          q = (r[z] + r[z + 1] + 1) / 2;
        } else {
          z = z >= 0 ? 4 + (z + 1) / 2 : z == -1 ? 4 : 5 + z;
          q = (r[z - 1] + 2 * r[z] + r[z + 1] + 2) / 4;
        }
        break;
      case 7:
        z = 2 * k + j;
        q = z & 1 ? (t[z / 2] + 2 * t[z / 2 + 1] + t[z / 2 + 2] + 2) / 4 : (t[z / 2] + t[z / 2 + 1] + 1) / 2;
        break;
      default:
        z = 2 * j + k;
        q = z & 1 ? (l[z / 2] + 2 * l[z / 2 + 1] + l[z / 2 + 2] + 2) / 4 : (l[z / 2] + l[z / 2 + 1] + 1) / 2;
        break;
      }
      v[j * 4 + k] = q;
    }
  return 1;
}
/* Chroma plane prediction for 8x8 (420) and 8x16 (422).
 * Horizontal and vertical modes read only the external MB boundary. */
static inline void cats_h264__cpred1697(const uint16_t *r, size_t st, unsigned w, unsigned h, unsigned mode, unsigned bd, int pred[128])
{
  int a = 0, b = 0, c = 0;
  if (mode == 3) {
    int hh = 0, vv = 0;
    unsigned mx = w / 2, my = h / 2;
    for (unsigned i = 1; i <= mx; i++)hh += (int)i * ((int)r[(ptrdiff_t)(mx - 1 + i) - (ptrdiff_t)st] - (int)r[(ptrdiff_t)mx - 1 - (ptrdiff_t)i - (ptrdiff_t)st]);
    for (unsigned i = 1; i <= my; i++)vv += (int)i * ((int)r[(ptrdiff_t)((my - 1 + i) * st) -1] - (int)r[((ptrdiff_t)my - 1 - (ptrdiff_t)i) * (ptrdiff_t)st - 1]);
    a = 16 * ((int)r[(ptrdiff_t)(w - 1) - (ptrdiff_t)st] + (int)r[(ptrdiff_t)((h - 1) * st) -1]);
    b = cats_h264__floor_shift(34 * hh + 32, 6);
    c = cats_h264__floor_shift((h == 8 ? 34 : 5) * vv + 32, 6);
  }
  for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++)pred[y * w + x] = mode == 1 ? r[(ptrdiff_t)(y * st) -1] : mode == 2 ? r[(ptrdiff_t)x - (ptrdiff_t)st] : (int)cats_h264__clip1695(cats_h264__floor_shift(a + b * ((int)x - (int)w / 2 + 1) + c * ((int)y - (int)h / 2 + 1) +16, 5), bd);
}
static inline unsigned cats_h264__chroma_mode1697(const cats_h264_exact_stream_v1693 *s, const uint16_t *src, const uint16_t *rec, unsigned bx, unsigned by, int qp)
{
  unsigned h = 16 / cats_h264__sy1693(s->config.chroma, 1), bd = s->config.depth, best = 0;
  uint64_t min = UINT64_MAX;
  for (unsigned mode = 0; mode < 4; mode++) {
    if ((mode == 1 && !bx) || (mode == 2 && !by) || (mode == 3 && (!bx || !by)))continue;
    uint64_t cost = (uint64_t)(mode ? 2 : 0) * (unsigned)cats_h264__dq1377(0, (unsigned)(qp + 6 * ((int)bd - 8))) / 16;
    for (unsigned p = 1; p <= 2; p++) {
      size_t st = s->stride[p];
      const uint16_t *a = src + s->offset[p] + (size_t)by * h * st + bx * 8,*r = rec + s->offset[p] + (size_t)by * h * st + bx * 8;
      int pred[128];
      if (mode)cats_h264__cpred1697(r, st, 8, h, mode, bd, pred);
      else for (unsigned iy = 0; iy < h / 4; iy++)for (unsigned ix = 0; ix < 2; ix++) {
            unsigned top = by != 0, left = bx != 0, sum = 0, n = 0;
            if (top && left) {
              if (!iy && ix)left = 0;
              else if (iy && !ix)top = 0;
            }
            if (top) {
              for (unsigned x = 0; x < 4; x++)sum += r[(ptrdiff_t)(4 * ix + x) - (ptrdiff_t)st];
              n += 4;
            }
            if (left) {
              for (unsigned y = 0; y < 4; y++)sum += r[(ptrdiff_t)((4 * iy + y) * st) -1];
              n += 4;
            }
            int dc = n ? (int)((sum + n / 2) / n) : 1 << (bd - 1);
            for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++)pred[(4 * iy + y) * 8 + 4 * ix + x] = dc;
          }
      for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < 8; x++)cost += (unsigned)abs((int)a[y * st + x] - pred[y * 8 + x]);
    }
    if (cost < min) {
      min = cost;
      best = mode;
    }
  }
  return best;
}
static inline unsigned cats_h264__i4choose1697(const uint16_t *r, unsigned st, unsigned x, unsigned y, unsigned k, unsigned bd, unsigned q, unsigned mp, const int src[16])
{
  uint64_t scale = (uint64_t)cats_h264__dq1377(0, q), lambda = 1 + scale * scale / 256, best = UINT64_MAX;
  unsigned chosen = 2;
  for (unsigned mode = 0; mode < 9; mode++) {
    int pred[16], lev[16], res[16];
    if (!cats_h264__i4pred1697(r, st, x, y, k, mode, bd, pred))continue;
    cats_h264__quant1695(src, pred, q, lev);
    cats_h264__inverse1377(lev, res, q);
    uint8_t tmp[256], nn;
    cats_h264__bits b = {tmp, sizeof(tmp), 0, 0};
    cats_h264__coeff1693(&b, 0, lev, &nn, 16);
    if (b.bad)continue;
    uint64_t cost = lambda * (b.pos + (mode == mp ? 1u : 4u));
    for (unsigned j = 0; j < 16; j++) {
      int d = src[j] - (int)cats_h264__clip1695(pred[j] + res[j], bd);
      cost += (uint64_t)((int64_t)d * d);
    }
    if (cost < best) {
      best = cost;
      chosen = mode;
    }
  }
  return chosen;
}
/* v1722: at QP'Y=0 the FRExt bypass path codes sample residuals directly.
 * Intra vertical/horizontal residual DPCM is local to the 4x4 block.
 * Other intra modes and inter prediction use the untransformed difference. */
static inline void cats_h264__bypass4_v1722(const int src[16], const int pred[16], unsigned intra, unsigned mode, int coeff[16])
{
  for (unsigned i = 0; i < 16; i++)coeff[i] = src[i] - pred[i];
  if (intra && mode == 0)for (int i = 15; i >= 4; i--)coeff[i] -= coeff[i - 4];
  if (intra && mode == 1)for (int i = 15; i >= 0; i--)if (i % 4)coeff[i] -= coeff[i - 1];
}
static inline unsigned cats_h264__i4choose1722(const uint16_t *r, unsigned st, unsigned x, unsigned y, unsigned k, unsigned bd, unsigned mp, const int src[16])
{
  size_t best = SIZE_MAX;
  unsigned chosen = 2;
  for (unsigned mode = 0; mode < 9; mode++) {
    int pred[16], lev[16];
    if (!cats_h264__i4pred1697(r, st, x, y, k, mode, bd, pred))continue;
    cats_h264__bypass4_v1722(src, pred, 1, mode, lev);
    uint8_t tmp[256], nn;
    cats_h264__bits b = {tmp, sizeof(tmp), 0, 0};
    cats_h264__coeff1693(&b, 0, lev, &nn, 16);
    if (b.bad)continue;
    size_t cost = b.pos + (mode == mp ? 1u : 4u);
    if (cost < best) {
      best = cost;
      chosen = mode;
    }
  }
  return chosen;
}
/* 8.5.8: clip QPi before the nonlinear chroma table and add QpBdOffset. */
static inline unsigned cats_h264__plane_qp1723(const cats_h264_exact_stream_v1693 *s, int qp, unsigned p)
{
  int offset = 6 * ((int)s->config.depth - 8), q = qp;
  if (p) {
    q += p == 1 ? s->color.cb_qp_offset : s->color.cr_qp_offset;
    if (q < -offset)q = -offset;
    if (q > 51)q = 51;
    if (q >= 0)q = (int)cats_h264__qpc1377((unsigned)q);
  }
  return (unsigned)(q + offset);
}
/* Shared legacy and directional MB coding; modes==NULL preserves the DC-only path. */
typedef struct {
  int coeff[3][16][16], dc[2][16];
  unsigned ym[16], mpm[16], cm, mask;
} cats_h264__mbsyntax1717;
static inline int cats_h264__lossy_mb_impl1717(const cats_h264_exact_stream_v1693 *s, const uint16_t *src, uint16_t *rec, uint8_t *nz, unsigned bx, unsigned by, unsigned idr, unsigned intra, cats_h264__mv1373 v, cats_h264__mv1373 pred, int qp, uint8_t *out, size_t cap, size_t *bits, uint64_t *sse, unsigned *coded, uint8_t *modes, unsigned directional, unsigned *cm_out, cats_h264__mbsyntax1717 *syntax, unsigned active, const cats_h264_weight_v1720 *wp)
{
  int coeff[3][16][16] = {{{0}}}, dc[2][16] = {{0}};
  unsigned mask = 0, chmask = 0, ch = s->config.chroma, planes = ch ? 3u : 1u, bd = s->config.depth;
  cats_h264__bits b = {out, cap, 0, 0};
  *sse = 0;
  unsigned ym[16] = {0}, mpm[16] = {0}, bypass = s->config.residual, cm = (intra && directional && (ch == 1 || ch == 2)) ? cats_h264__chroma_mode1697(s, src, rec, bx, by, qp) : 0;
  *cm_out = cm;
  for (unsigned p = 0; p < planes; p++) {
    unsigned small = p && (ch == 1 || ch == 2), w = 16 / cats_h264__sx1693(ch, p), h = 16 / cats_h264__sy1693(ch, p), n = w * h / 16, q = cats_h264__plane_qp1723(s, qp, p);
    size_t st = s->stride[p];
    const uint16_t *a = src + s->offset[p] + (size_t)by * h * st + bx * w;
    uint16_t *r = rec + s->offset[p] + (size_t)by * h * st + bx * w;
    int cp[8][16], sum[8] = {0}, scaled[8] = {0}, cpred[128];
    if (intra && small && cm)cats_h264__cpred1697(r, st, w, h, cm, bd, cpred);
    for (unsigned k = 0; k < n; k++) {
      unsigned ix = small ? k % 2 : cats_h264__dc_x1374(k), iy = small ? k / 2 : cats_h264__dc_y1374(k), px = 4 * ix, py = 4 * iy, mid = 0;
      int xsrc[16], xp[16], res[16];
      if (intra) {
        if (small && !cm) {
          unsigned top = by != 0, left = bx != 0, total = 0, count = 0;
          if (top && left) {
            if (!iy && ix)left = 0;
            else if (iy && !ix)top = 0;
          }
          if (top) {
            for (unsigned x = 0; x < 4; x++)total += r[(ptrdiff_t)(px + x) - (ptrdiff_t)st];
            count += 4;
          }
          if (left) {
            for (unsigned y = 0; y < 4; y++)total += r[(ptrdiff_t)((py + y) * st) -1];
            count += 4;
          }
          mid = count ? (total + count / 2) / count : 1u << (bd - 1);
        } else if (!small && !modes)mid = cats_h264__dc4pred1693(r + py * st + px, st, by || iy, bx || ix, bd);
      }
      for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++)xsrc[y * 4 + x] = a[(py + y) * st + px + x];
      if (intra && modes && !small) {
        unsigned gx = bx * 4 + ix, gy = by * 4 + iy, ms = s->mw * 4;
        if (!p) {
          mpm[k] = cats_h264__mpm1379(modes, ms, gx, gy);
          ym[k] = directional ? (bypass ? cats_h264__i4choose1722(rec + s->offset[p], (unsigned)st, gx * 4, gy * 4, k, bd, mpm[k], xsrc) : cats_h264__i4choose1697(rec + s->offset[p], (unsigned)st, gx * 4, gy * 4, k, bd, q, mpm[k], xsrc)) : 2;
          modes[(size_t)gy * ms + gx] = (uint8_t)ym[k];
        }
        if (!cats_h264__i4pred1697(rec + s->offset[p], (unsigned)st, gx * 4, gy * 4, k, ym[k], bd, xp))return -1;
      } else for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
            unsigned i = y * 4 + x;
            xp[i] = intra ? (small && cm ? cpred[(py + y) * w + px + x] : (int)mid) : (int)cats_h264__predict1720(s, p, bx * w + px + x, by * h + py + y, v, wp);
          }
      if (bypass) {
        if (small) {
          /* Chroma residual DPCM spans the full 8x8/8x16 prediction unit. */
          for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
              unsigned xx = px + x, yy = py + y, i = y * 4 + x;
              int d = xsrc[i] - xp[i];
              if (intra && cm == 1 && xx)d -= (int)a[(size_t)yy * st + xx - 1] - cpred[yy * w + xx - 1];
              if (intra && cm == 2 && yy)d -= (int)a[(size_t)(yy - 1) * st + xx] - cpred[(yy - 1) * w + xx];
              coeff[p][k][i] = d;
            }
          dc[p - 1][k] = coeff[p][k][0];
          if (dc[p - 1][k] && chmask < 16)chmask = 16;
          for (unsigned i = 1; i < 16; i++)if (coeff[p][k][i])chmask = 32;
        } else {
          cats_h264__bypass4_v1722(xsrc, xp, intra, modes ? ym[k] : 2, coeff[p][k]);
          for (unsigned i = 0; i < 16; i++)if (coeff[p][k][i])mask |= 1u << (k / 4);
        }
        for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++)r[(py + y) * st + px + x] = (uint16_t)xsrc[y * 4 + x];
        continue;
      }
      if (small)for (unsigned i = 0; i < 16; i++)sum[k] += xsrc[i] - xp[i];
      cats_h264__quant1695(xsrc, xp, q, coeff[p][k]);
      if (small) {
        coeff[p][k][0] = 0;
        memcpy(cp[k], xp, sizeof(xp));
        for (unsigned i = 1; i < 16; i++)if (coeff[p][k][i])chmask = 32;
      } else {
        for (unsigned i = 0; i < 16; i++)if (coeff[p][k][i])mask |= 1u << (k / 4);
        cats_h264__inverse1377(coeff[p][k], res, q);
        for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
            unsigned i = y * 4 + x;
            unsigned z = cats_h264__clip1695(xp[i] + res[i], bd);
            int d = xsrc[i] - (int)z;
            r[(py + y)*st + px + x] = (uint16_t)z;
            *sse += (uint64_t)((int64_t)d * d);
          }
      }
    }
    if (small && !bypass) {
      cats_h264__chroma_dc1695(sum, n, q, dc[p - 1], scaled);
      for (unsigned k = 0; k < n; k++) {
        if (dc[p - 1][k] && chmask < 16)chmask = 16;
        int d[16], res[16];
        d[0] = scaled[k];
        for (unsigned i = 1; i < 16; i++)d[i] = coeff[p][k][i] * cats_h264__dq1377(i, q);
        cats_h264__inverse_raw1376(d, res);
        unsigned px = 4 * (k % 2), py = 4 * (k / 2);
        for (unsigned y = 0; y < 4; y++)for (unsigned x = 0; x < 4; x++) {
            unsigned i = y * 4 + x, z = cats_h264__clip1695(cp[k][i] + res[i], bd);
            int e = (int)a[(py + y) * st + px + x] - (int)z;
            r[(py + y)*st + px + x] = (uint16_t)z;
            *sse += (uint64_t)((int64_t)e * e);
          }
      }
    }
  }
  if (intra) {
    cats_h264__ue(&b, idr ? 0u : 5u);
    for (unsigned k = 0; k < 16; k++) {
      unsigned same = !modes || ym[k] == mpm[k];
      cats_h264__put(&b, 1, same);
      if (!same)cats_h264__put(&b, 3, ym[k] - (ym[k] > mpm[k]));
    }
    if (ch == 1 || ch == 2)cats_h264__ue(&b, cm);
  } else {
    cats_h264__ue(&b, 0);
    if (active == 2)cats_h264__put(&b, 1, 1u-(unsigned)v.ref);
    else if (active > 2)cats_h264__ue(&b, (unsigned)v.ref);
    cats_h264__se1373(&b, v.x - pred.x);
    cats_h264__se1373(&b, v.y - pred.y);
  }
  if (ch == 1 || ch == 2) {
    unsigned cb = mask | chmask, code = 0;
    if (intra) {
      while (code < 48 && cats_h264__icbp1378[code] != cb)code++;
    } else code = cats_h264__cbpenc1376(cb);
    if (code >= 48)return -1;
    cats_h264__ue(&b, code);
  } else {
    static const uint8_t ic[16] = {15, 0, 7, 11, 13, 14, 3, 5, 10, 12, 1, 2, 4, 8, 6, 9}, pc[16] = {0, 1, 2, 4, 8, 3, 5, 10, 12, 15, 7, 11, 13, 14, 6, 9};
    const uint8_t *tab = intra ? ic : pc;
    unsigned code = 0;
    while (code < 16 && tab[code] != mask)code++;
    if (code >= 16)return -1;
    cats_h264__ue(&b, code);
  }
  if (mask || chmask)cats_h264__se1373(&b, 0);
  for (unsigned p = 0; p < (ch == 3 ? 3u : 1u); p++) {
    uint8_t *z = cats_h264__nzplane1693(s, nz, p);
    unsigned st = (unsigned)s->stride[p] / 4;
    for (unsigned k = 0; k < 16; k++) {
      unsigned x = bx * 4 + cats_h264__dc_x1374(k), y = by * 4 + cats_h264__dc_y1374(k);
      uint8_t *dst = z + (size_t)y * st + x;
      if (mask & (1u << (k / 4)))cats_h264__coeff1693(&b, cats_h264__nc1374(z, st, x, y), coeff[p][k], dst, 16);
      else *dst = 0;
    }
  }
  if (ch == 1 || ch == 2) {
    uint8_t dummy;
    unsigned n = ch == 1 ? 4u : 8u;
    if (chmask)for (unsigned p = 0; p < 2; p++)cats_h264__coeff1693(&b, 0, dc[p], &dummy, n);
    for (unsigned p = 1; p < 3; p++) {
      uint8_t *z = cats_h264__nzplane1693(s, nz, p);
      unsigned st = (unsigned)s->stride[p] / 4;
      for (unsigned k = 0; k < n; k++) {
        unsigned x = bx * 2 + k % 2, y = by * (n / 2) + k / 2;
        uint8_t *dst = z + (size_t)y * st + x;
        if (chmask == 32)cats_h264__coeff1693(&b, cats_h264__nc1374(z, st, x, y), coeff[p][k], dst, 15);
        else *dst = 0;
      }
    }
  }
  if (b.bad)return -1;
  *bits = b.pos;
  *coded = mask | chmask;
  if (syntax) {
    memcpy(syntax->coeff, coeff, sizeof coeff);
    memcpy(syntax->dc, dc, sizeof dc);
    memcpy(syntax->ym, ym, sizeof ym);
    memcpy(syntax->mpm, mpm, sizeof mpm);
    syntax->cm = cm;
    syntax->mask = mask | chmask;
  }
  return 0;
}
/* FRExt CABAC: one progressive slice, I4x4/P16x16/P-skip, 4x4 transforms.
 * The existing CAVLC rate proxy is retained for identical mode decisions.
 * Actual coefficients and contexts are serialized with the shared CABAC core. */
/* The Cb/Cr 4x4 categories have the same initial (m,n) pairs as Y,
 * but independent context state, per the normative 4:4:4 tables. */
static inline void cats_h264__cab444init1717(cats_h264__cab1478 *c)
{
  for (unsigned p = 0; p < 2; p++) {
    unsigned flag = p ? 480 : 468, sig = p ? 557 : 513, last = p ? 645 : 601, level = p ? 1002 : 972;
    memcpy(c->ctx + flag, c->ctx + 93, 4);
    memcpy(c->ctx + sig, c->ctx + 134, 15);
    memcpy(c->ctx + last, c->ctx + 195, 15);
    memcpy(c->ctx + level, c->ctx + 247, 10);
  }
}
static inline void cats_h264__cabmb1717(cats_h264__cab1478 *c, const cats_h264_exact_stream_v1693 *s, uint8_t *nz, cats_h264__cabmb1478 *mb, unsigned bx, unsigned by, unsigned inter, unsigned intra, unsigned skip, cats_h264__mv1373 v, cats_h264__mv1373 pred, cats_h264__mbsyntax1717 *t, const cats_h264__mv1373 *mv, unsigned active)
{
  size_t at = (size_t)by * s->mw + bx;
  cats_h264__cabmb1478 a, b, m;
  memset(&m, 0, sizeof m);
  a = m;
  b = m;
  if (bx)a = mb[at - 1];
  if (by)b = mb[at - s->mw];
  m.type = (uint8_t)(intra ? 4 : skip ? 0 : 1);
  if (inter)cats_h264__cabbin1478(c, 11 + (bx && a.type != 0) + (by && b.type != 0), skip);
  if (!skip) {
    if (intra) {
      if (inter)cats_h264__cabbin1478(c, 14, 1);
      cats_h264__cabbin1478(c, inter ? 17 : 3 + (bx && a.type != 4) + (by && b.type != 4), 0);
      for (unsigned k = 0; k < 16; k++)cats_h264__cab_i4mode1479(c, t->mpm[k], t->ym[k]);
      if (s->config.chroma == 1 || s->config.chroma == 2)m.cm = (uint8_t)cats_h264__cab_chromamode1479(c, a, b, t->cm);
    } else {
      cats_h264__cabbin1478(c, 14, 0);
      cats_h264__cab_ptype1482(c, 0);
      if (active > 1)cats_h264__cab_ref1490(c, mv, s->mw, bx, by, active, (unsigned)v.ref);
      int dx = v.x - pred.x, dy = v.y - pred.y;
      cats_h264__cabmvd1478(c, 40, a.dx + b.dx, dx);
      cats_h264__cabmvd1478(c, 47, a.dy + b.dy, dy);
      m.dx = (uint16_t)abs(dx);
      m.dy = (uint16_t)abs(dy);
    }
    /* For monochrome, only the four luma coded-block-pattern bins exist. */
    if (s->config.chroma == 1 || s->config.chroma == 2)m.cbp = (uint8_t)cats_h264__cabcbp1478(c, bx ? a.cbp : 15, by ? b.cbp : 15, t->mask);
    else {
      unsigned left = bx ? a.cbp : 15, top = by ? b.cbp : 15, cb = 0;
      for (unsigned k = 0; k < 4; k++) {
        unsigned l = k & 1 ? (cb >> (k - 1)) & 1 : (left >> (k + 1)) & 1, u = k & 2 ? (cb >> (k - 2)) & 1 : (top >> (k + 2)) & 1;
        cb |= cats_h264__cabbin1478(c, 73 + !l + 2 * !u, (t->mask >> k) & 1) << k;
      }
      m.cbp = (uint8_t)cb;
    }
    if (t->mask) {
      cats_h264__cabbin1478(c, 60, 0);
      uint8_t *z;
      unsigned st = s->mw * 4;
      for (unsigned p = 0; p < (s->config.chroma == 3 ? 3u : 1u); p++) {
        z = cats_h264__nzplane1693(s, nz, p);
        unsigned cat = p == 0 ? 2 : p == 1 ? 8 : 12;
        for (unsigned k = 0; k < 16; k++) {
          unsigned x = 4 * bx + cats_h264__dc_x1374(k), y = 4 * by + cats_h264__dc_y1374(k);
          if (t->mask & (1u << (k / 4)))z[(size_t)y * st + x] = (uint8_t)cats_h264__cabcoeff1478(c, cat, cats_h264__cabnzctx1478(z, st, x, y, intra), t->coeff[p][k], 16);
        }
      }
      if (s->config.chroma == 1 || s->config.chroma == 2) {
        unsigned n = s->config.chroma == 1 ? 4u : 8u;
        if (t->mask >= 16)for (unsigned p = 0; p < 2; p++) {
            unsigned bit = 2u << p;
            if (cats_h264__cabcoeff1478(c, 3, (bx ? (a.dc & bit) != 0 : intra) +2 * (by ? (b.dc & bit) != 0 : intra), t->dc[p], n))m.dc |= (uint8_t)bit;
          }
        if (t->mask >= 32)for (unsigned p = 1; p < 3; p++) {
            z = cats_h264__nzplane1693(s, nz, p);
            st = (unsigned)s->stride[p] / 4;
            for (unsigned k = 0; k < n; k++) {
              unsigned x = bx * 2 + k % 2, y = by * (n / 2) + k / 2;
              z[(size_t)y * st + x] = (uint8_t)cats_h264__cabcoeff1478(c, 4, cats_h264__cabnzctx1478(z, st, x, y, intra), t->coeff[p][k], 15);
            }
          }
      }
    }
  }
  mb[at] = m;
}
static inline int cats_h264_lossy_init_v1695(cats_h264_exact_stream_v1693 *s, const cats_h264_exact_config_v1693 *c)
{
  if (!c)return -1;
  cats_h264_exact_config_v1693 t = *c;
  t.residual = 0;
  return cats_h264_exact_init_v1693(s, &t);
}
/* v1723: application-controlled random access. Legacy scheduling unchanged. */
static inline unsigned cats_h264__idr1723(const cats_h264_exact_stream_v1693 *s)
{
  return s->flexible_gop ? (!s->frames || s->force_idr || s->frames - s->last_idr_frame >= s->config.gop) : s->frames % s->config.gop == 0;
}
/* Optional borrowed DPB for v1719. Legacy callers use NULL/1/1. */
static inline int cats_h264__lossy_push_impl1779(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, int qp, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel, unsigned directional, cats_h264_intra_stats_v1697 *stats, const uint16_t *const *refs, unsigned active, unsigned maxrefs, size_t *refcounts, cats_h264_weight_v1720 *wp, unsigned weight_mode, unsigned list_offset)
{
  unsigned cabac = directional == 2;
  directional = !!directional;
  cats_h264__cabmb1478 *mb = NULL;
  cats_h264_exact_packet_v1693 m;
  cats_h264_intra_stats_v1697 counts;
  memset(&counts, 0, sizeof(counts));
  uint16_t *src = NULL,*rec = NULL;
  uint8_t *rb = NULL,*out = NULL,*nz = NULL,*modes = NULL;
  cats_h264__mv1373 *mv = NULL;
  size_t used = 0, off = 0, sp = 0, rbcap, outcap, mbs;
  int rc = -2;
  if (!s || !s->samples || s->entropy_cabac != cabac || !input || samples != s->samples || !output || !meta || qp > 51 || qp < -6 * ((int)s->config.depth - 8) || s->frames == UINT64_MAX)return -1;
  if (s->config.residual && (!refs || qp != -6 * ((int)s->config.depth - 8)))return -1;
  if (list_offset && (!refs || active != 1 || list_offset >= maxrefs || cats_h264__idr1723(s)))return -1;
  for (size_t i = 0; i < samples; i++)if (input[i] >= (1u << s->config.depth))return -1;
  memset(&m, 0, sizeof(m));
  m.idr = cats_h264__idr1723(s);
  m.frame_index = s->frames;
  m.profile = s->profile;
  m.level = s->level;
  unsigned planes = s->config.chroma ? 3u : 1u;
  mbs = (size_t)s->mw * s->mh;
  rbcap = s->padded_samples * ((qp < 0 || s->config.residual || s->color.cb_qp_offset < 0 || s->color.cr_qp_offset < 0) ? 6u : 3u) + mbs * 32 + 128;
  outcap = rbcap + rbcap / 2 + 512;
  src = (uint16_t*)malloc(s->padded_samples * sizeof(*src));
  rec = (uint16_t*)calloc(s->padded_samples, sizeof(*rec));
  rb = (uint8_t*)malloc(rbcap);
  out = (uint8_t*)malloc(outcap);
  nz = (uint8_t*)calloc(s->padded_samples / 16, 1);
  mv = (cats_h264__mv1373*)malloc(mbs * sizeof(*mv));
  if (directional) {
    modes = (uint8_t*)malloc(mbs * 16);
    if (!modes)goto done;
    memset(modes, 2, mbs * 16);
  }
  if (!src || !rec || !rb || !out || !nz || !mv)goto done;
  if (cabac) {
    mb = (cats_h264__cabmb1478*)calloc(mbs, sizeof(*mb));
    if (!mb)goto done;
  }
  for (unsigned p = 0; p < planes; p++) {
    unsigned sx = cats_h264__sx1693(s->config.chroma, p), sy = cats_h264__sy1693(s->config.chroma, p), w = s->config.width / sx, h = s->config.height / sy;
    size_t st = s->stride[p];
    uint16_t *a = src + s->offset[p];
    for (unsigned y = 0; y < s->mh * 16u / sy; y++) {
      const uint16_t *row = input + off + (size_t)(y < h ? y : h - 1) * w;
      memcpy(a + y * st, row, w * sizeof(*row));
      for (size_t x = w; x < st; x++)a[y * st + x] = row[w - 1];
    }
    off += (size_t)w * h;
  }
  if (wp && !m.idr) {
    if (!refs || active > 4)goto done;
    for (unsigned i = 0; i < active; i++)if (!refs[i])goto done;
    if (s->config.residual && weight_mode != 3) {
      for (unsigned i = 0; i < active; i++)cats_h264__fit_offset1722(s, src, refs[i], wp + i);
    } else if (weight_mode == 2)cats_h264__fit_slice1721(s, src, refs, active, wp);
    else if (weight_mode == 3) {
      for (unsigned i = 0; i < active; i++)for (unsigned p = 0; p < 3; p++) {
          wp[i].denom[p] = 0;
          wp[i].weight[p] = 1;
          wp[i].offset[p] = 0;
        }
    } else for (unsigned i = 0; i < active; i++)cats_h264__fit_weight1720(s, src, refs[i], wp + i);
  }
  if (m.idr && cats_h264__headers1719(s, out, outcap, &used, cabac, maxrefs, wp != NULL))goto done;
  {
    cats_h264__bits b = {rb, rbcap, 0, 0};
    cats_h264__cab1478 cc;
    memset(&cc, 0, sizeof cc);
    cc.w = &b;
    unsigned skiprun = 0, fn = m.idr ? 0 : s->frame_num;
    cats_h264__ue(&b, 0);
    cats_h264__ue(&b, m.idr ? 2u : 0u);
    cats_h264__ue(&b, 0);
    cats_h264__put(&b, 8, fn);
    if (m.idr) {
      cats_h264__ue(&b, s->flexible_gop ? s->idr_parity : (unsigned)((s->frames / s->config.gop) & 1u));
      cats_h264__put(&b, 2, 0);
    } else {
      cats_h264__put(&b, 1, active > 1);
      if (active > 1)cats_h264__ue(&b, active - 1);
      /* ref_pic_list_modification: subtract list_offset+1 from CurrPicNum,
       * followed by idc=3. Only one active short-term reference is needed. */
      cats_h264__put(&b, 1, list_offset != 0);
      if (list_offset) {
        cats_h264__ue(&b, 0);
        cats_h264__ue(&b, list_offset);
        cats_h264__ue(&b, 3);
      }
      if (wp)cats_h264__weight_table1720(&b, s->config.chroma, wp, active);
      cats_h264__put(&b, 1, 0);
    }
    if (cabac && !m.idr)cats_h264__ue(&b, 0);
    cats_h264__se1373(&b, s->config.residual ? 0 : (int)qp - 26);
    cats_h264__ue(&b, 1);
    if (cabac) {
      while (b.pos & 7)cats_h264__put(&b, 1, 1);
      cats_h264__cabinit1478(&cc, !m.idr, (unsigned)(qp < 0 ? 0 : qp));
      if (s->config.chroma == 3)cats_h264__cab444init1717(&cc);
      cats_h264__cabrestart1478(&cc);
    }
    /* SSE + heuristic lambda*serialized MB bits, in full-depth sample units. */
    uint64_t scale = (uint64_t)cats_h264__dq1377(0, (unsigned)(qp + 6 * ((int)s->config.depth - 8))), lambda = 1 + scale * scale / 256;
    for (unsigned by = 0; by < s->mh; by++)for (unsigned bx = 0; bx < s->mw; bx++) {
        size_t ix = (size_t)by * s->mw + bx, bestbits = 0;
        uint64_t bestcost = UINT64_MAX;
        unsigned bestin = 1, bestcoded = 0, bestskip = 0, bestcm = 0;
        cats_h264__mbsyntax1717 syntax, bestsyntax;
        uint8_t bestmodes[16] = {0};
        uint8_t trial[4096], bestbuf[4096], bestnz[48] = {0};
        uint16_t bestrec[768];
        cats_h264__mv1373 bestmv = {0, 0, -1}, pred = {0, 0, 0}, sk = {0, 0, 0}, search = {0, 0, 0}, bestpred = {0, 0, 0};
        mv[ix] = bestmv;
        cats_h264_exact_stream_v1693 trialstate = *s;
        if (!m.idr) {
          if (refs)trialstate.reference = (uint16_t *)refs[0];
          pred = cats_h264__mvp1373(mv, s->mw, bx, by, 0);
          sk = cats_h264__mvp1373(mv, s->mw, bx, by, 1);
          search = cats_h264__search1720(&trialstate, src, bx, by, pred, wp);
        }
        for (unsigned j = 0; j < (m.idr ? 1u : 4u+2u * (active - 1)) + directional; j++) {
          unsigned k = j ? j - directional : 0, in = k == 0, coded = 0, skip = 0, cm = 0, ri = k < 4 ? 0 : 1 + (k - 4) / 2;
          cats_h264__mv1373 v = k == 1 ? sk : k == 2 ? pred : search, pr = pred;
          size_t bits = 0;
          uint64_t sse = 0;
          if (k == 2 && v.x == sk.x && v.y == sk.y)continue;
          if (k == 3 && ((v.x == sk.x && v.y == sk.y) || (v.x == pred.x && v.y == pred.y)))continue;
          if (!m.idr && refs)trialstate.reference = (uint16_t *)refs[ri];
          if (ri) {
            pr = cats_h264__mvp_ref1490(mv, s->mw, bx, by, 1, 1, (int)ri);
            v = pr;
            if (k & 1) {
              v = cats_h264__search1720(&trialstate, src, bx, by, pr, wp ? wp + ri : NULL);
              if (v.x == pr.x && v.y == pr.y)continue;
            }
            v.ref = (int)ri;
          }
          cats_h264__nzfill1693(s, nz, bx, by, 0);
          if (cats_h264__lossy_mb_impl1717(&trialstate, src, rec, nz, bx, by, m.idr, in, v, pr, qp, trial, sizeof(trial), &bits, &sse, &coded, modes, directional && j == 1, &cm, cabac ? &syntax : NULL, active, wp ? wp + ri : NULL))continue;
          if (!in && !coded && !ri && v.x == sk.x && v.y == sk.y)skip = 1;
          uint64_t cost = sse + lambda * (skip ? 1 : bits);
          if (cost < bestcost) {
            if (cabac)bestsyntax = syntax;
            bestcost = cost;
            bestbits = bits;
            bestin = in;
            bestcoded = coded;
            bestskip = skip;
            bestmv = v;
            bestpred = pr;
            memcpy(bestbuf, trial, (bits + 7) / 8);
            cats_h264__nzcopy1693(s, nz, bx, by, bestnz, 0);
            cats_h264__mbcopy1695(s, rec, bx, by, bestrec, 0);
            bestcm = cm;
            if (in && modes)for (unsigned y = 0; y < 4; y++)memcpy(bestmodes + 4 * y, modes + (size_t)(4 * by + y) * s->mw * 4 + 4 * bx, 4);
          }
        }
        if (!bestbits)goto done;
        cats_h264__mbcopy1695(s, rec, bx, by, bestrec, 1);
        cats_h264__nzcopy1693(s, nz, bx, by, bestnz, 1);
        if (modes) {
          for (unsigned y = 0; y < 4; y++) {
            uint8_t *z = modes + (size_t)(4 * by + y) * s->mw * 4 + 4 * bx;
            if (bestin)memcpy(z, bestmodes + 4 * y, 4);
            else memset(z, 2, 4);
          }
          if (bestin) {
            for (unsigned i = 0; i < 16; i++)counts.luma[bestmodes[i]]++;
            if (s->config.chroma == 1 || s->config.chroma == 2)counts.chroma[bestcm]++;
          }
        }
        if (cabac) {
          cats_h264__nzfill1693(s, nz, bx, by, 0);
          cats_h264__cabmb1717(&cc, s, nz, mb, bx, by, !m.idr, bestin, bestskip, bestmv, bestpred, &bestsyntax, mv, active);
          cats_h264__cabterm1478(&cc, ix + 1 == mbs);
          if (b.bad)goto done;
        }
        if (bestin) {
          if (!cabac) {
            if (!m.idr) {
              cats_h264__ue(&b, skiprun);
              skiprun = 0;
            }
            cats_h264__copybits1693(&b, bestbuf, bestbits);
          }
          if (bestcoded)m.intra_residual_blocks++;
          else m.intra_blocks++;
        } else {
          mv[ix] = bestmv;
          if (refcounts)refcounts[bestmv.ref]++;
          sp += cats_h264__subpel1694(s, bestmv);
          if (bestskip) {
            if (!cabac)skiprun++;
            m.skip_blocks++;
          } else {
            if (!cabac) {
              cats_h264__ue(&b, skiprun);
              skiprun = 0;
              cats_h264__copybits1693(&b, bestbuf, bestbits);
            }
            if (bestcoded)m.inter_residual_blocks++;
            else m.motion_blocks++;
          }
        }
      }
    if (cabac) {
      while (cc.bins > 32 * (b.pos / 8) / 3 + s->padded_samples * s->config.depth / 32) {
        cats_h264__put(&b, 16, 0);
        if (b.bad)goto done;
      }
    } else {
      if (!m.idr && skiprun)cats_h264__ue(&b, skiprun);
      cats_h264__end(&b);
    }
    if (b.bad || cats_h264__nal(out, outcap, &used, m.idr ? 5u : 1u, rb, b.pos / 8))goto done;
  }
  {
    uint64_t br = s->profile == 100 ? 300000000ull : s->profile == 110 ? 720000000ull : 960000000ull;
    if ((s->config.max_au_bytes && used > s->config.max_au_bytes) || (uint64_t)used * 8u * s->config.fps_num > br * s->config.fps_den || used > UINT64_MAX - s->bytes) {
      rc = -3;
      goto done;
    }
  }
  free(s->reference);
  s->reference = rec;
  rec = NULL;
  s->frame_num = m.idr ? 1u : (s->frame_num + 1u) & 255u;
  if (s->flexible_gop && m.idr) {
    s->last_idr_frame = s->frames;
    s->idr_parity ^= 1u;
  }
  s->force_idr = 0;
  s->frames++;
  s->bytes += used;
  m.bytes = used;
  m.total_bytes = s->bytes;
  *output = out;
  out = NULL;
  *meta = m;
  if (subpel) * subpel = sp;
  if (stats) * stats = counts;
  rc = 0;
done: free(src);
  free(rec);
  free(rb);
  free(out);
  free(nz);
  free(mv);
  free(modes);
  free(mb);
  return rc;
}

static inline int cats_h264__lossy_push_impl1719(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, int qp, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel, unsigned directional, cats_h264_intra_stats_v1697 *stats, const uint16_t *const *refs, unsigned active, unsigned maxrefs, size_t *refcounts, cats_h264_weight_v1720 *wp, unsigned weight_mode)
{
  return cats_h264__lossy_push_impl1779(s, input, samples, qp, output, meta, subpel, directional, stats, refs, active, maxrefs, refcounts, wp, weight_mode, 0);
}
static inline int cats_h264__lossy_push_impl1697(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, int qp, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel, unsigned directional, cats_h264_intra_stats_v1697 *stats)
{
  return cats_h264__lossy_push_impl1719(s, input, samples, qp, output, meta, subpel, directional, stats, NULL, 1, 1, NULL, NULL, 0);
}
/* Existing API keeps the legacy DC-only output byte-for-byte. */
static inline int cats_h264_lossy_push_v1695(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, unsigned qp, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel)
{
  if (qp > 51)return -1;
  return cats_h264__lossy_push_impl1697(s, input, samples, (int)qp, output, meta, subpel, 0, NULL);
}
static inline int cats_h264_directional_push_v1697(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, unsigned qp, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel, cats_h264_intra_stats_v1697 *stats)
{
  if (qp > 51)return -1;
  return cats_h264__lossy_push_impl1697(s, input, samples, (int)qp, output, meta, subpel, 1, stats);
}

/* v1694: exact high-depth AVC in fragmented ISO BMFF. A call emits one
 * moof/mdat (and ftyp/moov on the first call); no recording-sized buffer.
 * SPS/PPS are out of band in avcC, and sample payload includes AUD+VCL.
 * One reference, no reordering, rational timestamps, 64-bit tfdt. */
typedef struct {
  cats_h264_exact_stream_v1693 encoder;
  unsigned quarter;
  uint64_t bytes, max_bytes;
} cats_h264_exact_fmp4_stream_v1694;
typedef struct {
  cats_h264_exact_packet_v1693 video;
  size_t bytes, subpel_blocks, init_bytes;
  uint64_t total_bytes, decode_time;
  uint32_t sequence;
} cats_h264_exact_fmp4_packet_v1694;
static inline int cats_h264_exact_fmp4_init_v1694(cats_h264_exact_fmp4_stream_v1694 *s, const cats_h264_exact_config_v1693 *c, unsigned quarter, uint64_t max_bytes)
{
  cats_h264_exact_fmp4_stream_v1694 t;
  memset(&t, 0, sizeof(t));
  if (!s || quarter > 1 || cats_h264_exact_init_v1693(&t.encoder, c))return -1;
  t.quarter = quarter;
  t.max_bytes = max_bytes;
  *s = t;
  return 0;
}
static inline void cats_h264_exact_fmp4_destroy_v1694(cats_h264_exact_fmp4_stream_v1694 *s)
{
  if (s) {
    cats_h264_exact_destroy_v1693(&s->encoder);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_h264__exact_avc1694(const uint8_t *es, size_t n, unsigned idr, const uint8_t **sps, size_t *sn, const uint8_t **pps, size_t *pn, cats_h264__mp4_sample1474 *sample)
{
  size_t off = 0;
  *sps = *pps = NULL;
  *sn = *pn = 0;
  if (idr)for (unsigned k = 0; k < 2; k++) {
      if (n - off < 6 || cats_h264__start(es + off, n - off) != 4 || es[off + 4] != (k ? 0x68u : 0x67u))return -1;
      off += 4;
      size_t end = cats_h264__nal_end1374(es, n, off + 1), len = end - off;
      if (len < (k ? 2u : 4u) || len > 65535)return -1;
      if (k) {
        *pps = es + off;
        *pn = len;
      } else {
        *sps = es + off;
        *sn = len;
      }
      off = end;
    }
  if (n - off < 6 || cats_h264__start(es + off, n - off) != 4 || es[off + 4] != (idr ? 0x65u : 0x61u))return -1;
  off += 4;
  if (n - off > UINT32_MAX - 18u || cats_h264__nal_end1374(es, n, off + 1) != n)return -1;
  sample->nal = es + off;
  sample->len = (uint32_t)(n - off);
  sample->display = 0;
  sample->aud = (uint8_t)(idr ? 0x10 : 0x30);
  return 0;
}
static inline void cats_h264__exact_fragment1694(cats_h264__mp4_buf1474 *b, const cats_h264__mp4_sample1474 *sample, uint32_t seq, uint64_t time, uint32_t dur)
{
  cats_h264__fmp4_moof1480(b, sample, 1, seq, time, dur, 0);
  size_t box = cats_h264__mp4_box1474(b, "mdat");
  cats_h264__mp4_be1474(b, 2, 4);
  cats_h264__mp4_be1474(b, 9, 1);
  cats_h264__mp4_be1474(b, sample->aud, 1);
  cats_h264__mp4_be1474(b, sample->len, 4);
  cats_h264__mp4_put1474(b, sample->nal, sample->len);
  cats_h264__mp4_end1474(b, box);
}
static inline int cats_h264__fmp4_push_impl1697(cats_h264_exact_fmp4_stream_v1694 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_exact_fmp4_packet_v1694 *meta, int qp, unsigned directional, cats_h264_intra_stats_v1697 *stats)
{
  cats_h264_exact_stream_v1693 t;
  cats_h264_exact_fmp4_packet_v1694 m;
  cats_h264_intra_stats_v1697 counts;
  cats_h264__mp4_sample1474 sample;
  cats_h264__mp4_buf1474 b = {NULL, 0, 0, 0};
  const uint8_t *sps,*pps;
  size_t sn, pn, n;
  uint8_t *es = NULL,*out = NULL;
  int rc;
  if (!s || !output || !meta || !input || !s->encoder.samples || samples != s->encoder.samples || s->encoder.frames >= UINT32_MAX || s->encoder.frames > UINT64_MAX / s->encoder.config.fps_den)return -1;
  t = s->encoder;
  memset(&m, 0, sizeof(m));
  const cats_h264_exact_config_v1693 *c = &t.config;
  /* A trial state preserves the old reference if mux allocation/limit fails. */
  if (t.reference) {
    size_t z = t.padded_samples * sizeof(*t.reference);
    t.reference = (uint16_t*)malloc(z);
    if (!t.reference)return -2;
    memcpy(t.reference, s->encoder.reference, z);
  }
  /* -100 is internal exact-mode sentinel, outside the legal signed QPY range. */
  rc = qp == -100 ? cats_h264__exact_push1694(&t, input, samples, &es, &m.video, s->quarter, &m.subpel_blocks) : cats_h264__lossy_push_impl1697(&t, input, samples, qp, &es, &m.video, &m.subpel_blocks, directional, &counts);
  if (rc)goto done;
  if (cats_h264__exact_avc1694(es, m.video.bytes, m.video.idr, &sps, &sn, &pps, &pn, &sample)) {
    rc = -2;
    goto done;
  }
  m.sequence = (uint32_t)t.frames;
  m.decode_time = m.video.frame_index * c->fps_den;
  if (m.sequence == 1) {
    cats_h264__mp4_header_impl1694(&b, NULL, 0, c->width, c->height, c->gop, c->fps_num, c->fps_den, sps, sn, pps, pn, 0, 0, c->chroma, c->depth, c->sar_num, c->sar_den);
    m.init_bytes = b.n;
  }
  cats_h264__exact_fragment1694(&b, &sample, m.sequence, m.decode_time, c->fps_den);
  if (b.bad) {
    rc = -2;
    goto done;
  }
  n = b.n;
  if (n > UINT64_MAX - s->bytes || (s->max_bytes && s->bytes + n > s->max_bytes)) {
    rc = -3;
    goto done;
  }
  out = (uint8_t*)malloc(n);
  if (!out) {
    rc = -2;
    goto done;
  }
  b.p = out;
  b.n = 0;
  b.cap = n;
  if (m.sequence == 1)cats_h264__mp4_header_impl1694(&b, NULL, 0, c->width, c->height, c->gop, c->fps_num, c->fps_den, sps, sn, pps, pn, 0, 0, c->chroma, c->depth, c->sar_num, c->sar_den);
  cats_h264__exact_fragment1694(&b, &sample, m.sequence, m.decode_time, c->fps_den);
  if (b.bad || b.n != n) {
    rc = -2;
    goto done;
  }
  free(s->encoder.reference);
  s->encoder = t;
  t.reference = NULL;
  s->bytes += n;
  m.bytes = n;
  m.total_bytes = s->bytes;
  *output = out;
  out = NULL;
  *meta = m;
  if (stats && qp != -100) * stats = counts;
  rc = 0;
done: free(t.reference);
  free(es);
  free(out);
  return rc;
}

static inline int cats_h264_exact_fmp4_push_v1694(cats_h264_exact_fmp4_stream_v1694 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_exact_fmp4_packet_v1694 *meta)
{
  return cats_h264__fmp4_push_impl1697(s, input, samples, output, meta, -100, 0, NULL);
}
static inline int cats_h264_lossy_fmp4_init_v1695(cats_h264_exact_fmp4_stream_v1694 *s, const cats_h264_exact_config_v1693 *c, uint64_t max_bytes)
{
  if (!c)return -1;
  cats_h264_exact_config_v1693 t = *c;
  t.residual = 0;
  return cats_h264_exact_fmp4_init_v1694(s, &t, 1, max_bytes);
}
static inline int cats_h264_lossy_fmp4_push_v1695(cats_h264_exact_fmp4_stream_v1694 *s, const uint16_t *input, size_t samples, unsigned qp, uint8_t **output, cats_h264_exact_fmp4_packet_v1694 *meta)
{
  if (qp > 51)return -1;
  return cats_h264__fmp4_push_impl1697(s, input, samples, output, meta, (int)qp, 0, NULL);
}

static inline int cats_h264_directional_fmp4_push_v1697(cats_h264_exact_fmp4_stream_v1694 *s, const uint16_t *input, size_t samples, unsigned qp, uint8_t **output, cats_h264_exact_fmp4_packet_v1694 *meta, cats_h264_intra_stats_v1697 *stats)
{
  if (qp > 51)return -1;
  return cats_h264__fmp4_push_impl1697(s, input, samples, output, meta, (int)qp, 1, stats);
}

/* v1696: bounded, measured-size ABR for the high-depth native I/P encoder.
 * Rate accounting is for Annex B access units (including repeated SPS/PPS),
 * independent of transport. fMP4 overhead is reported separately. Not HRD/VBV.
 * All trial pictures start at the same previous reconstruction; only the
 * selected candidate and its reference are committed. */
typedef struct {
  uint32_t target_bps;
  unsigned qp_min, qp_max, initial_qp, max_trials;
} cats_h264_abr_options_v1696;
typedef struct {
  cats_h264_exact_fmp4_stream_v1694 base;
  cats_h264_abr_options_v1696 options;
  uint64_t remainder, over_budget_frames;
  int64_t credit_bits;
  unsigned fmp4, last_qp;
} cats_h264_abr_stream_v1696;
typedef struct {
  cats_h264_exact_fmp4_packet_v1694 media;
  uint64_t nominal_bits, budget_bits, actual_bits;
  int64_t credit_bits;
  unsigned qp, trials, valid_trials, over_budget;
} cats_h264_abr_packet_v1696;
static inline int cats_h264_abr_init_v1696(cats_h264_abr_stream_v1696 *s, const cats_h264_exact_config_v1693 *c, const cats_h264_abr_options_v1696 *o, unsigned fmp4, uint64_t max_bytes)
{
  cats_h264_abr_stream_v1696 t;
  if (!s || !c || !o || !o->target_bps || o->target_bps > 960000000u || o->qp_max > 51 || o->qp_min > o->initial_qp || o->initial_qp > o->qp_max || !o->max_trials || o->max_trials > 8 || fmp4 > 1)return -1;
  memset(&t, 0, sizeof(t));
  if (cats_h264_lossy_fmp4_init_v1695(&t.base, c, max_bytes))return -1;
  t.options = *o;
  t.fmp4 = fmp4;
  t.last_qp = o->initial_qp;
  *s = t;
  return 0;
}
static inline void cats_h264_abr_destroy_v1696(cats_h264_abr_stream_v1696 *s)
{
  if (s) {
    cats_h264_exact_fmp4_destroy_v1694(&s->base);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_h264__abr_push_biased1718(cats_h264_abr_stream_v1696 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_abr_packet_v1696 *meta, unsigned directional, cats_h264_intra_stats_v1697 *stats, int bias)
{
  cats_h264_intra_stats_v1697 beststats;
  memset(&beststats, 0, sizeof(beststats));
  cats_h264_exact_fmp4_stream_v1694 best;
  cats_h264_abr_packet_v1696 m;
  uint8_t *bestout = NULL;
  uint64_t bestbits = 0;
  unsigned bestqp = 0, have = 0, fit = 0;
  int rc = -3;
  if (!s || !s->base.encoder.samples || !input || samples != s->base.encoder.samples || !output || !meta || !s->options.target_bps || s->base.encoder.frames > UINT64_MAX / s->base.encoder.config.fps_den)return -1;
  for (size_t i = 0; i < samples; i++)if (input[i] >= (1u << s->base.encoder.config.depth))return -1;
  memset(&m, 0, sizeof(m));
  memset(&best, 0, sizeof(best));
  const cats_h264_exact_config_v1693 *c = &s->base.encoder.config;
  uint64_t ticks = (uint64_t)s->options.target_bps * c->fps_den + s->remainder;
  m.nominal_bits = ticks / c->fps_num;
  /* A quarter of the bounded one-second credit is applied each picture. */
  int64_t budget = (int64_t)m.nominal_bits + s->credit_bits / 4;
  if (budget < (int64_t)(m.nominal_bits / 4))budget = (int64_t)(m.nominal_bits / 4);
  m.budget_bits = (uint64_t)budget;
  int lo = (int)s->options.qp_min, hi = (int)s->options.qp_max, q = (int)s->last_qp;
  for (unsigned i = 0; i < s->options.max_trials && lo <= hi; i++) {
    cats_h264_exact_fmp4_stream_v1694 t = s->base;
    cats_h264_exact_fmp4_packet_v1694 z;
    cats_h264_intra_stats_v1697 counts;
    uint8_t *out = NULL;
    memset(&z, 0, sizeof(z));
    m.trials++;
    if (t.encoder.reference) {
      size_t n = t.encoder.padded_samples * sizeof(*t.encoder.reference);
      t.encoder.reference = (uint16_t*)malloc(n);
      if (!t.encoder.reference) {
        rc = -2;
        goto done;
      }
      memcpy(t.encoder.reference, s->base.encoder.reference, n);
    }
    int e;
    if (s->fmp4)e = cats_h264__fmp4_push_impl1697(&t, input, samples, &out, &z, q - bias, directional, &counts);
    else {
      e = cats_h264__lossy_push_impl1697(&t.encoder, input, samples, q - bias, &out, &z.video, &z.subpel_blocks, directional, &counts);
      if (!e) {
        z.bytes = z.video.bytes;
        z.total_bytes = t.encoder.bytes;
        z.decode_time = z.video.frame_index * c->fps_den;
        if (t.max_bytes && z.total_bytes > t.max_bytes)e = -3;
        else t.bytes = z.total_bytes;
      }
    }
    if (e) {
      free(out);
      cats_h264_exact_fmp4_destroy_v1694(&t);
      if (e != -3) {
        rc = e;
        goto done;
      }
      lo = q + 1;
    } else {
      uint64_t bits = (uint64_t)z.video.bytes * 8u;
      unsigned ok = bits <= m.budget_bits;
      m.valid_trials++;
      /* Among measured candidates, prefer the lowest QP that fits. If none
       * fits, keep the smallest actual AU, with lower QP as a tie breaker. */
      if (!have || (ok && !fit) || (ok && fit && (unsigned)q < bestqp) || (!ok && !fit && (bits < bestbits || (bits == bestbits && (unsigned)q < bestqp)))) {
        free(bestout);
        cats_h264_exact_fmp4_destroy_v1694(&best);
        best = t;
        t.encoder.reference = NULL;
        bestout = out;
        out = NULL;
        bestbits = bits;
        bestqp = (unsigned)q;
        fit = ok;
        have = 1;
        m.media = z;
        beststats = counts;
      }
      free(out);
      cats_h264_exact_fmp4_destroy_v1694(&t);
      if (ok)hi = q - 1;
      else lo = q + 1;
    }
    if (lo <= hi)q = lo + (hi - lo) / 2;
  }
  if (!have)goto done;
  m.actual_bits = bestbits;
  m.qp = bestqp;
  m.over_budget = !fit;
  m.credit_bits = s->credit_bits + (int64_t)m.nominal_bits - (int64_t)bestbits;
  if (m.credit_bits > (int64_t)s->options.target_bps)m.credit_bits = s->options.target_bps;
  if (m.credit_bits < -(int64_t)s->options.target_bps)m.credit_bits = -(int64_t)s->options.target_bps;
  free(s->base.encoder.reference);
  s->base = best;
  best.encoder.reference = NULL;
  s->last_qp = bestqp;
  s->credit_bits = m.credit_bits;
  s->remainder = ticks % c->fps_num;
  s->over_budget_frames += m.over_budget;
  *output = bestout;
  bestout = NULL;
  *meta = m;
  if (stats) * stats = beststats;
  rc = 0;
done: free(bestout);
  cats_h264_exact_fmp4_destroy_v1694(&best);
  return rc;
}

static inline int cats_h264__abr_push_impl1697(cats_h264_abr_stream_v1696 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_abr_packet_v1696 *meta, unsigned directional, cats_h264_intra_stats_v1697 *stats)
{
  return cats_h264__abr_push_biased1718(s, input, samples, output, meta, directional, stats, 0);
}
static inline int cats_h264_abr_push_v1696(cats_h264_abr_stream_v1696 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_abr_packet_v1696 *meta)
{
  return cats_h264__abr_push_impl1697(s, input, samples, output, meta, 0, NULL);
}
static inline int cats_h264_directional_abr_push_v1697(cats_h264_abr_stream_v1696 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_abr_packet_v1696 *meta, cats_h264_intra_stats_v1697 *stats)
{
  return cats_h264__abr_push_impl1697(s, input, samples, output, meta, 1, stats);
}

/* v1717 high-depth CABAC directional I/P; use these matching init/push APIs. */
static inline int cats_h264_cabac_depth_init_v1717(cats_h264_exact_stream_v1693 *s, const cats_h264_exact_config_v1693 *c)
{
  if (!c || c->residual)return -1;
  int rc = cats_h264_lossy_init_v1695(s, c);
  if (!rc)s->entropy_cabac = 1;
  return rc;
}
static inline int cats_h264_cabac_depth_push_v1717(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, unsigned qp, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel, cats_h264_intra_stats_v1697 *stats)
{
  if (qp > 51)return -1;
  return cats_h264__lossy_push_impl1697(s, input, samples, (int)qp, output, meta, subpel, 2, stats);
}
static inline int cats_h264_cabac_depth_fmp4_init_v1717(cats_h264_exact_fmp4_stream_v1694 *s, const cats_h264_exact_config_v1693 *c, uint64_t max_bytes)
{
  if (!c || c->residual)return -1;
  int rc = cats_h264_lossy_fmp4_init_v1695(s, c, max_bytes);
  if (!rc)s->encoder.entropy_cabac = 1;
  return rc;
}
static inline int cats_h264_cabac_depth_fmp4_push_v1717(cats_h264_exact_fmp4_stream_v1694 *s, const uint16_t *input, size_t samples, unsigned qp, uint8_t **output, cats_h264_exact_fmp4_packet_v1694 *meta, cats_h264_intra_stats_v1697 *stats)
{
  if (qp > 51)return -1;
  return cats_h264__fmp4_push_impl1697(s, input, samples, output, meta, (int)qp, 2, stats);
}
static inline int cats_h264_cabac_depth_abr_init_v1717(cats_h264_abr_stream_v1696 *s, const cats_h264_exact_config_v1693 *c, const cats_h264_abr_options_v1696 *o, unsigned fmp4, uint64_t max_bytes)
{
  if (!c || c->residual)return -1;
  int rc = cats_h264_abr_init_v1696(s, c, o, fmp4, max_bytes);
  if (!rc)s->base.encoder.entropy_cabac = 1;
  return rc;
}
static inline int cats_h264_cabac_depth_abr_push_v1717(cats_h264_abr_stream_v1696 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_abr_packet_v1696 *meta, cats_h264_intra_stats_v1697 *stats)
{
  return cats_h264__abr_push_impl1697(s, input, samples, output, meta, 2, stats);
}

/* v1718: full signed QPY range, with no transform bypass. Reuse the same
 * reconstruction, entropy coding, fragment writer and measured ABR engine. */
static inline int cats_h264_signed_init_v1718(cats_h264_exact_stream_v1693 *s, const cats_h264_exact_config_v1693 *c, unsigned cabac)
{
  if (!c || c->residual || cabac > 1)return -1;
  return cabac ? cats_h264_cabac_depth_init_v1717(s, c) : cats_h264_lossy_init_v1695(s, c);
}
static inline int cats_h264_signed_push_v1718(cats_h264_exact_stream_v1693 *s, const uint16_t *input, size_t samples, int qp, uint8_t **output, cats_h264_exact_packet_v1693 *meta, size_t *subpel, cats_h264_intra_stats_v1697 *stats)
{
  if (!s)return -1;
  return cats_h264__lossy_push_impl1697(s, input, samples, qp, output, meta, subpel, 1u+s->entropy_cabac, stats);
}
static inline int cats_h264_signed_fmp4_init_v1718(cats_h264_exact_fmp4_stream_v1694 *s, const cats_h264_exact_config_v1693 *c, unsigned cabac, uint64_t max_bytes)
{
  if (!c || c->residual || cabac > 1)return -1;
  return cabac ? cats_h264_cabac_depth_fmp4_init_v1717(s, c, max_bytes) : cats_h264_lossy_fmp4_init_v1695(s, c, max_bytes);
}
static inline int cats_h264_signed_fmp4_push_v1718(cats_h264_exact_fmp4_stream_v1694 *s, const uint16_t *input, size_t samples, int qp, uint8_t **output, cats_h264_exact_fmp4_packet_v1694 *meta, cats_h264_intra_stats_v1697 *stats)
{
  if (!s || !s->encoder.samples || qp > 51 || qp < -6 * ((int)s->encoder.config.depth - 8))return -1;
  return cats_h264__fmp4_push_impl1697(s, input, samples, output, meta, qp, 1u+s->encoder.entropy_cabac, stats);
}
typedef struct {
  uint32_t target_bps;
  int qp_min, qp_max, initial_qp;
  unsigned max_trials;
} cats_h264_signed_abr_options_v1718;
typedef struct {
  cats_h264_abr_stream_v1696 base;
  int bias;
  unsigned directional;
} cats_h264_signed_abr_stream_v1718;
typedef struct {
  cats_h264_exact_fmp4_packet_v1694 media;
  uint64_t nominal_bits, budget_bits, actual_bits;
  int64_t credit_bits;
  int qp;
  unsigned trials, valid_trials, over_budget;
} cats_h264_signed_abr_packet_v1718;
static inline int cats_h264_signed_abr_init_v1718(cats_h264_signed_abr_stream_v1718 *s, const cats_h264_exact_config_v1693 *c, const cats_h264_signed_abr_options_v1718 *o, unsigned cabac, unsigned fmp4, uint64_t max_bytes)
{
  cats_h264_signed_abr_stream_v1718 t;
  cats_h264_abr_options_v1696 u;
  if (!s || !c || !o || c->residual || cabac > 1 || c->depth < 8 || c->depth > 14)return -1;
  /* Store nonnegative trial indexes in the shared legacy ABR state. */
  int bias = 6 * ((int)c->depth - 8);
  if (o->qp_min < -bias || o->qp_max > 51 || o->qp_min > o->initial_qp || o->initial_qp > o->qp_max)return -1;
  memset(&t, 0, sizeof(t));
  memset(&u, 0, sizeof(u));
  u.target_bps = o->target_bps;
  u.max_trials = o->max_trials;
  if (cats_h264_abr_init_v1696(&t.base, c, &u, fmp4, max_bytes))return -1;
  t.bias = bias;
  t.directional = 1u+cabac;
  t.base.base.encoder.entropy_cabac = cabac;
  t.base.options.qp_min = (unsigned)(o->qp_min + bias);
  t.base.options.qp_max = (unsigned)(o->qp_max + bias);
  t.base.options.initial_qp = (unsigned)(o->initial_qp + bias);
  t.base.last_qp = t.base.options.initial_qp;
  *s = t;
  return 0;
}
static inline void cats_h264_signed_abr_destroy_v1718(cats_h264_signed_abr_stream_v1718 *s)
{
  if (s) {
    cats_h264_abr_destroy_v1696(&s->base);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_h264_signed_abr_push_v1718(cats_h264_signed_abr_stream_v1718 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_signed_abr_packet_v1718 *meta, cats_h264_intra_stats_v1697 *stats)
{
  cats_h264_abr_packet_v1696 m;
  cats_h264_signed_abr_packet_v1718 z;
  int rc;
  if (!s || !meta || s->directional < 1 || s->directional > 2)return -1;
  rc = cats_h264__abr_push_biased1718(&s->base, input, samples, output, &m, s->directional, stats, s->bias);
  if (rc)return rc;
  memset(&z, 0, sizeof(z));
  z.media = m.media;
  z.nominal_bits = m.nominal_bits;
  z.budget_bits = m.budget_bits;
  z.actual_bits = m.actual_bits;
  z.credit_bits = m.credit_bits;
  z.qp = (int)m.qp - s->bias;
  z.trials = m.trials;
  z.valid_trials = m.valid_trials;
  z.over_budget = m.over_budget;
  *meta = z;
  return 0;
}

/* v1719: full-depth progressive I/P encoder with 1..4 simultaneously
 * active short-term L0 references. Borrowed DPB during trials, sliding
 * window on successful commit; no reference allocation/copy on retry.
 * P16x16 reference index precedes MVD in both CAVLC and CABAC. */
typedef struct {
  cats_h264_exact_stream_v1693 encoder;
  uint16_t *older[3];
  unsigned max_refs, retained, fmp4, abr;
  uint64_t bytes, max_bytes, remainder, over_budget_frames;
  int64_t credit_bits;
  int last_qp;
  cats_h264_signed_abr_options_v1718 options;
  unsigned weighted; /* 0 off, 1 legacy v1720, 2 adaptive selection v1721 */
  unsigned ref_policy_v1779, ref_mask_v1779;
} cats_h264_multi_stream_v1719;
typedef struct {
  cats_h264_exact_fmp4_packet_v1694 media;
  cats_h264_intra_stats_v1697 intra;
  size_t reference_blocks[4];
  unsigned active_refs, trials, valid_trials, over_budget;
  int qp;
  uint64_t nominal_bits, budget_bits, actual_bits;
  int64_t credit_bits;
  cats_h264_weight_v1720 weights[4]; /* valid for active refs in weighted mode */
  unsigned weight_mode, weight_trials, weight_valid_trials; /* 1 legacy, 2 adaptive, 3 identity; 0 IDR/off */
  uint64_t weight_sse, weight_rd_cost; /* visible reconstruction, v1721 only */
  /* v1779: list indices in reference_blocks/weights are actual signalled L0. */
  unsigned ref_selected_v1779, ref_offset_v1779, ref_trials_v1779, ref_valid_v1779, ref_baseline_valid_v1779;
  uint64_t ref_baseline_bits_v1779, ref_baseline_sse_v1779, ref_sse_v1779;
  size_t ref_baseline_bytes_v1779;
} cats_h264_multi_packet_v1719;
static inline int cats_h264_multi_init_v1719(cats_h264_multi_stream_v1719 *s, const cats_h264_exact_config_v1693 *c, unsigned cabac, unsigned refs, unsigned fmp4, uint64_t max_bytes, const cats_h264_signed_abr_options_v1718 *o)
{
  cats_h264_multi_stream_v1719 t;
  memset(&t, 0, sizeof t);
  if (!s || !c || !refs || refs > 4 || fmp4 > 1 || cats_h264_signed_init_v1718(&t.encoder, c, cabac))return -1;
  if ((uint64_t)t.encoder.mw * t.encoder.mh * refs > 184320u)return -1; /* Level 5.2 MaxDpbMbs */
  if (o) {
    int low = -6 * ((int)c->depth - 8);
    if (!o->target_bps || o->target_bps > 960000000u || !o->max_trials || o->max_trials > 8 || o->qp_min < low || o->qp_max > 51 || o->qp_min > o->initial_qp || o->initial_qp > o->qp_max)return -1;
    t.options = *o;
    t.last_qp = o->initial_qp;
    t.abr = 1;
  }
  t.max_refs = refs;
  t.fmp4 = fmp4;
  t.max_bytes = max_bytes;
  *s = t;
  return 0;
}
/* v1720: identical lifecycle and push APIs, with weighted_pred_flag fixed
 * at initialization. Do not toggle the mode in a live stream. */
static inline int cats_h264_multi_weighted_init_v1720(cats_h264_multi_stream_v1719 *s, const cats_h264_exact_config_v1693 *c, unsigned cabac, unsigned refs, unsigned fmp4, uint64_t max_bytes, const cats_h264_signed_abr_options_v1718 *o)
{
  int rc = cats_h264_multi_init_v1719(s, c, cabac, refs, fmp4, max_bytes, o);
  if (!rc)s->weighted = 1;
  return rc;
}
/* Opt-in: evaluate legacy, adaptive and identity weights at the same QPY
 * against the same borrowed DPB. PPS is unchanged throughout the stream. */
static inline int cats_h264_multi_adaptive_weighted_init_v1721(cats_h264_multi_stream_v1719 *s, const cats_h264_exact_config_v1693 *c, unsigned cabac, unsigned refs, unsigned fmp4, uint64_t max_bytes, const cats_h264_signed_abr_options_v1718 *o)
{
  int rc = cats_h264_multi_init_v1719(s, c, cabac, refs, fmp4, max_bytes, o);
  if (!rc)s->weighted = 2;
  return rc;
}
/* Lossless streaming; no ABR because changing QPY would break exactness.
 * weighted: 0 off, 1 unit-gain offset fit, 2 actual-byte adaptive choice. */
static inline int cats_h264_multi_lossless_init_v1722(cats_h264_multi_stream_v1719 *s, const cats_h264_exact_config_v1693 *c, unsigned cabac, unsigned refs, unsigned fmp4, uint64_t max_bytes, unsigned weighted)
{
  cats_h264_multi_stream_v1719 t;
  cats_h264_exact_config_v1693 cfg;
  if (!s || !c || c->residual > 1 || weighted > 2)return -1;
  cfg = *c;
  cfg.residual = 0;
  if (cats_h264_multi_init_v1719(&t, &cfg, cabac, refs, fmp4, max_bytes, NULL))return -1;
  t.encoder.config.residual = 1;
  t.encoder.profile = 244;
  t.weighted = weighted;
  *s = t;
  return 0;
}
/* Fixed per-stream options: no midstream PPS/SPS changes for avc1.
 * Lossless mode permits color metadata but not nonzero quantizer offsets.
 * Color IDs accepted are assigned H.273 values in the supported set. */
static inline int cats_h264__color_valid1723(const cats_h264_exact_config_v1693 *c, const cats_h264_color_options_v1723 *o, unsigned lossless)
{
  if (!c || !o || o->cb_qp_offset < -12 || o->cb_qp_offset > 12 || o->cr_qp_offset < -12||o->cr_qp_offset>12||o->color_present>1||o->full_range > 1)return 0;
  if ((lossless || !c->chroma) && (o->cb_qp_offset || o->cr_qp_offset))return 0;
  if (!o->color_present)return !o->primaries && !o->transfer && !o->matrix && !o->full_range;
  if (!(o->primaries == 1 || o->primaries == 2 || (o->primaries >= 4 && o->primaries <= 12) || o->primaries == 22))return 0;
  if (!(o->transfer == 1 || o->transfer == 2 || (o->transfer >= 4 && o->transfer <= 18)))return 0;
  if (!(o->matrix <= 2 || (o->matrix >= 4 && o->matrix <= 14))||(!o->matrix && c->chroma != 3))return 0;
  return !c->full_range_present || c->full_range == o->full_range;
}
static inline int cats_h264_multi_color_init_v1723(cats_h264_multi_stream_v1719 *s, const cats_h264_exact_config_v1693 *c, unsigned cabac, unsigned refs, unsigned fmp4, uint64_t max_bytes, unsigned weighted, unsigned lossless, const cats_h264_signed_abr_options_v1718 *abr, const cats_h264_color_options_v1723 *color)
{
  cats_h264_multi_stream_v1719 t;
  int rc;
  if (!s || weighted > 2 || lossless > 1 || (lossless && abr) || !cats_h264__color_valid1723(c, color, lossless))return -1;
  if (lossless)rc = cats_h264_multi_lossless_init_v1722(&t, c, cabac, refs, fmp4, max_bytes, weighted);
  else {
    rc = cats_h264_multi_init_v1719(&t, c, cabac, refs, fmp4, max_bytes, abr);
    if (!rc)t.weighted = weighted;
  }
  if (rc)return rc;
  t.encoder.color = *color;
  t.encoder.flexible_gop = 1;
  *s = t;
  return 0;
}
static inline void cats_h264_multi_destroy_v1719(cats_h264_multi_stream_v1719 *s)
{
  if (s) {
    cats_h264_exact_destroy_v1693(&s->encoder);
    for (unsigned i = 0; i < 3; i++)free(s->older[i]);
    memset(s, 0, sizeof *s);
  }
}
/* Returns a new reconstruction and output without consuming any DPB entry. */
static inline int cats_h264__multi_trial_mode1779(const cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, cats_h264_exact_stream_v1693 *next, uint8_t **output, cats_h264_multi_packet_v1719 *meta, unsigned mode, unsigned first, unsigned count)
{
  cats_h264_exact_stream_v1693 t = s->encoder;
  cats_h264_multi_packet_v1719 m;
  cats_h264__mp4_sample1474 sample;
  cats_h264__mp4_buf1474 b = {NULL, 0, 0, 0};
  const uint8_t *sps,*pps;
  size_t sn, pn, n;
  uint8_t *es = NULL,*out = NULL;
  int rc;
  const uint16_t *refs[4] = {t.reference, s->older[0], s->older[1], s->older[2]};
  const cats_h264_exact_config_v1693 *c = &t.config;
  t.reference = NULL;
  memset(&m, 0, sizeof m);
  m.qp = qp;
  if (first > 3 || count > 4 || first + count > s->retained || (!count && first))return -1;
  m.active_refs = cats_h264__idr1723(&t) ? 0 : count;
  if (first && (!m.active_refs || count != 1))return -1;
  m.ref_offset_v1779 = first;
  if (!cats_h264__idr1723(&t) && !m.active_refs)return -1;
  if (s->fmp4 && (t.frames >= UINT32_MAX || t.frames > UINT64_MAX / c->fps_den))return -1;
  rc = cats_h264__lossy_push_impl1779(&t, input, samples, qp, &es, &m.media.video, &m.media.subpel_blocks, 1 + t.entropy_cabac, &m.intra, refs + first, m.active_refs ? m.active_refs : 1, s->max_refs, m.reference_blocks, mode ? m.weights : NULL, mode, first);
  if (rc)goto done;
  m.actual_bits = (uint64_t)m.media.video.bytes * 8u;
  m.media.decode_time = m.media.video.frame_index * c->fps_den;
  if (s->fmp4) {
    if (cats_h264__exact_avc1694(es, m.media.video.bytes, m.media.video.idr, &sps, &sn, &pps, &pn, &sample)) {
      rc = -2;
      goto done;
    }
    m.media.sequence = (uint32_t)t.frames;
    if (m.media.sequence == 1) {
      cats_h264__mp4_header_color1723(&b, NULL, 0, c->width, c->height, c->gop, c->fps_num, c->fps_den, sps, sn, pps, pn, 0, 0, c->chroma, c->depth, c->sar_num, c->sar_den, &t.color);
      m.media.init_bytes = b.n;
    }
    cats_h264__exact_fragment1694(&b, &sample, m.media.sequence, m.media.decode_time, c->fps_den);
    if (b.bad) {
      rc = -2;
      goto done;
    }
    n = b.n;
    if (n > UINT64_MAX - s->bytes || (s->max_bytes && s->bytes + n > s->max_bytes)) {
      rc = -3;
      goto done;
    }
    out = (uint8_t*)malloc(n);
    if (!out) {
      rc = -2;
      goto done;
    }
    b.p = out;
    b.n = 0;
    b.cap = n;
    if (m.media.sequence == 1)cats_h264__mp4_header_color1723(&b, NULL, 0, c->width, c->height, c->gop, c->fps_num, c->fps_den, sps, sn, pps, pn, 0, 0, c->chroma, c->depth, c->sar_num, c->sar_den, &t.color);
    cats_h264__exact_fragment1694(&b, &sample, m.media.sequence, m.media.decode_time, c->fps_den);
    if (b.bad || b.n != n) {
      rc = -2;
      goto done;
    }
  } else {
    n = m.media.video.bytes;
    if (n > UINT64_MAX - s->bytes || (s->max_bytes && s->bytes + n > s->max_bytes)) {
      rc = -3;
      goto done;
    }
    out = es;
    es = NULL;
  }
  m.media.bytes = n;
  m.media.total_bytes = s->bytes + n;
  *next = t;
  t.reference = NULL;
  *output = out;
  out = NULL;
  *meta = m;
  rc = 0;
done: free(t.reference);
  free(es);
  free(out);
  return rc;
}
static inline int cats_h264__multi_trial_mode1721(const cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, cats_h264_exact_stream_v1693 *next, uint8_t **output, cats_h264_multi_packet_v1719 *meta, unsigned mode)
{
  return cats_h264__multi_trial_mode1779(s, input, samples, qp, next, output, meta, mode, 0, s->retained);
}
/* Measure visible pixels (not edge padding) and actual elementary bits.
 * Max sample count and QPY are bounded by exact_init; products fit uint64. */
static inline uint64_t cats_h264__visible_sse1721(const cats_h264_exact_stream_v1693 *t, const uint16_t *input)
{
  uint64_t sum = 0;
  size_t pos = 0;
  for (unsigned p = 0; p < (t->config.chroma ? 3u : 1u); p++) {
    unsigned w = t->config.width / cats_h264__sx1693(t->config.chroma, p), h = t->config.height / cats_h264__sy1693(t->config.chroma, p);
    const uint16_t *r = t->reference + t->offset[p];
    for (unsigned y = 0; y < h; y++)for (unsigned x = 0; x < w; x++) {
        int e = (int)input[pos++] - (int)r[(size_t)y * t->stride[p] + x];
        sum += (uint64_t)((int64_t)e * e);
      }
  }
  return sum;
}
static inline int cats_h264__multi_trial_refs1779(const cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, cats_h264_exact_stream_v1693 *next, uint8_t **output, cats_h264_multi_packet_v1719 *meta, unsigned first, unsigned active)
{
  if (s->weighted != 2)return cats_h264__multi_trial_mode1779(s, input, samples, qp, next, output, meta, s->weighted, first, active);
  if (qp > 51 || qp < -6 * ((int)s->encoder.config.depth - 8))return -1;
  unsigned count = cats_h264__idr1723(&s->encoder) ? 1 : 3, valid = 0;
  cats_h264_exact_stream_v1693 best;
  cats_h264_multi_packet_v1719 bm;
  uint8_t *bo = NULL;
  memset(&best, 0, sizeof best);
  memset(&bm, 0, sizeof bm);
  uint64_t scale = (uint64_t)cats_h264__dq1377(0, (unsigned)(qp + 6 * ((int)s->encoder.config.depth - 8))), lambda = 1 + scale * scale / 256;
  for (unsigned mode = 1; mode <= count; mode++) {
    if (s->encoder.config.residual && mode == 2)continue; /* same offset fit as mode 1 */
    cats_h264_exact_stream_v1693 t;
    cats_h264_multi_packet_v1719 m;
    uint8_t *o = NULL;
    int rc = cats_h264__multi_trial_mode1779(s, input, samples, qp, &t, &o, &m, mode, first, active);
    if (rc) {
      if (rc == -3)continue;
      free(bo);
      free(best.reference);
      return rc;
    }
    valid++;
    m.weight_mode = m.active_refs ? mode : 0;
    m.weight_sse = cats_h264__visible_sse1721(&t, input);
    m.weight_rd_cost = m.weight_sse + lambda * m.actual_bits;
    if (!bo || m.weight_rd_cost < bm.weight_rd_cost || (m.weight_rd_cost == bm.weight_rd_cost && m.actual_bits < bm.actual_bits)) {
      free(bo);
      free(best.reference);
      best = t;
      bm = m;
      bo = o;
    } else {
      free(o);
      free(t.reference);
    }
  }
  if (!bo)return -3;
  bm.weight_trials = count - (s->encoder.config.residual && count == 3);
  bm.weight_valid_trials = valid;
  *next = best;
  *output = bo;
  *meta = bm;
  return 0;
}
/* v1779: policy 0 legacy; 1 non-increasing SSE, ES and wire size;
 * 2 same-QP rate/distortion with ABR budget preference and cap rescue.
 * Each bit of mask enables a single-reference candidate, newest first.
 * All retained short-term references remain in the DPB. */
static inline int cats_h264_multi_set_ref_policy_v1779(cats_h264_multi_stream_v1719 *s, unsigned policy, unsigned mask)
{
  if (!s || !s->max_refs || policy > 2 || mask > 15)return -1;
  s->ref_policy_v1779 = policy;
  s->ref_mask_v1779 = mask;
  return 0;
}
static inline uint64_t cats_h264__ref_cost1779(uint64_t sse, uint64_t bits, uint64_t lambda)
{
  if (lambda && bits > (UINT64_MAX - sse) / lambda)return UINT64_MAX;
  return sse + lambda * bits;
}
static inline int cats_h264__multi_select1779(const cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, uint64_t budget, cats_h264_exact_stream_v1693 *next, uint8_t **output, cats_h264_multi_packet_v1719 *meta)
{
  unsigned policy = s->ref_policy_v1779, mask = s->ref_mask_v1779;
  if (policy > 2 || mask > 15)return -1;
  if (!policy || !mask || s->retained <= 1 || cats_h264__idr1723(&s->encoder))return cats_h264__multi_trial_refs1779(s, input, samples, qp, next, output, meta, 0, s->retained);
  cats_h264_exact_stream_v1693 best;
  cats_h264_multi_packet_v1719 bm;
  uint8_t *bo = NULL;
  memset(&best, 0, sizeof best);
  memset(&bm, 0, sizeof bm);
  int rc = cats_h264__multi_trial_refs1779(s, input, samples, qp, &best, &bo, &bm, 0, s->retained);
  if (rc && (rc != -3 || policy == 1))return rc;
  unsigned baseline_valid = !rc, trials = 0, valid = 0, selected = 0;
  uint64_t base_sse = baseline_valid ? cats_h264__visible_sse1721(&best, input) : 0, base_bits = bm.actual_bits, bsse = base_sse;
  size_t base_bytes = bm.media.bytes;
  uint64_t scale = (uint64_t)cats_h264__dq1377(0, (unsigned)(qp + 6 * ((int)s->encoder.config.depth - 8))), lambda = 1 + scale * scale / 256;
  for (unsigned first = 0; first < s->retained; first++)if (mask & (1u << first)) {
      cats_h264_exact_stream_v1693 t;
      cats_h264_multi_packet_v1719 m;
      uint8_t *o = NULL;
      trials++;
      rc = cats_h264__multi_trial_refs1779(s, input, samples, qp, &t, &o, &m, first, 1);
      if (rc) {
        if (rc == -3)continue;
        free(bo);
        free(best.reference);
        return rc;
      }
      valid++;
      uint64_t e = cats_h264__visible_sse1721(&t, input);
      unsigned take = 0;
      if (policy == 1) {
        if (e <= base_sse && m.actual_bits <= base_bits && m.media.bytes <= base_bytes)
          take = m.actual_bits < bm.actual_bits || (m.actual_bits == bm.actual_bits && (e < bsse || (e == bsse && m.media.bytes < bm.media.bytes)));
      } else if (!bo)take = 1;
      else {
        unsigned fit = m.actual_bits <= budget, bfit = bm.actual_bits <= budget;
        uint64_t cost = cats_h264__ref_cost1779(e, m.actual_bits, lambda), bcost = cats_h264__ref_cost1779(bsse, bm.actual_bits, lambda);
        if (fit != bfit)take = fit;
        else if (!fit && m.actual_bits != bm.actual_bits)take = m.actual_bits < bm.actual_bits;
        else take = cost < bcost || (cost == bcost && (m.actual_bits < bm.actual_bits || (m.actual_bits == bm.actual_bits && m.media.bytes < bm.media.bytes)));
      }
      if (take) {
        free(bo);
        free(best.reference);
        best = t;
        bm = m;
        bo = o;
        bsse = e;
        selected = first + 1;
      } else {
        free(o);
        free(t.reference);
      }
    }
  if (!bo)return -3;
  bm.ref_selected_v1779 = selected;
  bm.ref_trials_v1779 = trials;
  bm.ref_valid_v1779 = valid;
  bm.ref_baseline_valid_v1779 = baseline_valid;
  bm.ref_baseline_bits_v1779 = base_bits;
  bm.ref_baseline_sse_v1779 = base_sse;
  bm.ref_baseline_bytes_v1779 = base_bytes;
  bm.ref_sse_v1779 = bsse;
  *next = best;
  *output = bo;
  *meta = bm;
  return 0;
}
static inline int cats_h264__multi_trial1719(const cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, cats_h264_exact_stream_v1693 *next, uint8_t **output, cats_h264_multi_packet_v1719 *meta)
{
  return cats_h264__multi_select1779(s, input, samples, qp, UINT64_MAX, next, output, meta);
}
/* v1756: opt-in closed-GOP scene adaptation using actual native P/IDR
 * trials. No source lookahead, no changes to SPS/PPS or legacy state layout.
 * min_gop=0 disables adaptation; otherwise 1..configured maximum GOP.
 * gain_percent=0..100: minimum integer percentage improvement (strictly
 * better, ties keep P unless a cut is detected). Optional cut_percent=1..100
 * detects mean luma change and allows max_penalty_percent additional RD cost
 * for a random-access point. ABR first prioritizes fitting the current budget.
 * On an optional IDR, only the winning reconstruction enters the DPB. */
typedef struct {
  unsigned min_gop, gain_percent, cut_percent, max_penalty_percent;
} cats_h264_scene_options_v1756;
typedef struct {
  unsigned tested, selected, p_valid, idr_valid, change_percent, cut;
  uint64_t p_bits, idr_bits, p_sse, idr_sse, p_cost, idr_cost;
} cats_h264_scene_stats_v1756;
static inline int cats_h264__scene_valid1756(const cats_h264_multi_stream_v1719 *s, const cats_h264_scene_options_v1756 *o)
{
  return s && s->max_refs && s->encoder.flexible_gop && o && o->min_gop <= s->encoder.config.gop && o->gain_percent <= 100&&o->cut_percent<=100&&o->max_penalty_percent<=100&& (o->cut_percent||!o->max_penalty_percent) && (o->min_gop || (!o->gain_percent && !o->cut_percent));
}
static inline uint64_t cats_h264__scene_cost1756(uint64_t sse, uint64_t bits, uint64_t lambda)
{
  return bits > (UINT64_MAX - sse) / lambda ? UINT64_MAX : sse + bits * lambda;
}
static inline int cats_h264__scene_gain1756(uint64_t old, uint64_t newer, unsigned pct)
{
  uint64_t gain = (old / 100) * pct + ((old % 100) * pct + 99) / 100;
  return newer < old && old - newer >= gain;
}
/* Luma mean absolute change against the last accepted reconstruction,
 * normalized to percent of the full sample range. Only visible pixels. */
static inline unsigned cats_h264__scene_change1756(const cats_h264_exact_stream_v1693 *s, const uint16_t *input)
{
  uint64_t sad = 0, den = (uint64_t)s->config.width * s->config.height * ((1u << s->config.depth) -1u);
  for (unsigned y = 0; y < s->config.height; y++)for (unsigned x = 0; x < s->config.width; x++) {
      int e = (int)input[(size_t)y * s->config.width + x] - (int)s->reference[(size_t)y * s->stride[0] + x];
      sad += (uint64_t)(e < 0 ? -e : e);
    }
  return (unsigned)(sad * 100 / den);
}
static inline int cats_h264__scene_penalty1756(uint64_t old, uint64_t newer, unsigned pct)
{
  uint64_t extra = (old / 100) * pct + ((old % 100) * pct) / 100;
  return newer <= old || newer - old <= extra;
}
static inline int cats_h264__scene_trial1756(const cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, uint64_t budget, const cats_h264_scene_options_v1756 *o, cats_h264_exact_stream_v1693 *next, uint8_t **output, cats_h264_multi_packet_v1719 *meta, cats_h264_scene_stats_v1756 *stats)
{
  cats_h264_scene_stats_v1756 z;
  memset(&z, 0, sizeof z);
  if (!o || !o->min_gop || cats_h264__idr1723(&s->encoder) || s->encoder.frames - s->encoder.last_idr_frame < o->min_gop) {
    int rc = cats_h264__multi_select1779(s, input, samples, qp, budget, next, output, meta);
    if (!rc && stats) * stats = z;
    return rc;
  }
  cats_h264_exact_stream_v1693 p, i;
  cats_h264_multi_packet_v1719 pm, im;
  cats_h264_multi_stream_v1719 forced = *s;
  uint8_t *po = NULL,*io = NULL;
  int pr = cats_h264__multi_select1779(s, input, samples, qp, budget, &p, &po, &pm);
  if (pr && pr != -3)return pr;
  forced.encoder.force_idr = 1;
  int ir = cats_h264__multi_trial1719(&forced, input, samples, qp, &i, &io, &im);
  if (ir && ir != -3) {
    if (po) {
      free(po);
      free(p.reference);
    }
    return ir;
  }
  if (pr && ir)return -3;
  z.tested = 1;
  z.p_valid = !pr;
  z.idr_valid = !ir;
  z.change_percent = cats_h264__scene_change1756(&s->encoder, input);
  z.cut = o->cut_percent && z.change_percent >= o->cut_percent;
  uint64_t scale = (uint64_t)cats_h264__dq1377(0, (unsigned)(qp + 6 * ((int)s->encoder.config.depth - 8))), lambda = 1 + scale * scale / 256;
  if (!pr) {
    z.p_bits = pm.actual_bits;
    z.p_sse = cats_h264__visible_sse1721(&p, input);
    z.p_cost = cats_h264__scene_cost1756(z.p_sse, z.p_bits, lambda);
  }
  if (!ir) {
    z.idr_bits = im.actual_bits;
    z.idr_sse = cats_h264__visible_sse1721(&i, input);
    z.idr_cost = cats_h264__scene_cost1756(z.idr_sse, z.idr_bits, lambda);
  }
  if (!ir) {
    if (pr)z.selected = 1;
    else if (z.p_bits > budget && z.idr_bits <= budget)z.selected = 1;
    else if (z.p_bits <= budget && z.idr_bits > budget)z.selected = 0;
    else if (z.p_bits > budget && z.idr_bits > budget)z.selected = cats_h264__scene_gain1756(z.p_bits, z.idr_bits, o->gain_percent);
    else z.selected = cats_h264__scene_gain1756(z.p_cost, z.idr_cost, o->gain_percent) || (z.cut && cats_h264__scene_penalty1756(z.p_cost, z.idr_cost, o->max_penalty_percent));
  }
  if (z.selected) {
    if (po) {
      free(po);
      free(p.reference);
    }
    *next = i;
    *output = io;
    *meta = im;
  } else {
    if (io) {
      free(io);
      free(i.reference);
    }
    *next = p;
    *output = po;
    *meta = pm;
  }
  if (stats) * stats = z;
  return 0;
}
static inline void cats_h264__multi_commit1719(cats_h264_multi_stream_v1719 *s, const cats_h264_exact_stream_v1693 *next, const cats_h264_multi_packet_v1719 *m)
{
  uint16_t *old[4] = {s->encoder.reference, s->older[0], s->older[1], s->older[2]};
  unsigned keep = m->media.video.idr ? 0 : s->retained < s->max_refs ? s->retained : s->max_refs - 1;
  for (unsigned i = 0; i < 3; i++)s->older[i] = i < keep ? old[i] : NULL;
  for (unsigned i = keep; i < 4; i++)free(old[i]);
  s->encoder = *next;
  s->retained = keep + 1;
  s->bytes = m->media.total_bytes;
}
static inline int cats_h264_multi_push_v1719(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, uint8_t **output, cats_h264_multi_packet_v1719 *meta)
{
  cats_h264_exact_stream_v1693 next;
  cats_h264_multi_packet_v1719 m;
  uint8_t *out = NULL;
  int rc;
  if (!s || !s->max_refs || s->abr || !output || !meta || s->encoder.frames > UINT64_MAX / s->encoder.config.fps_den)return -1;
  rc = cats_h264__multi_trial1719(s, input, samples, qp, &next, &out, &m);
  if (rc)return rc;
  m.trials = m.valid_trials = 1;
  cats_h264__multi_commit1719(s, &next, &m);
  *output = out;
  *meta = m;
  return 0;
}
static inline int cats_h264_multi_lossless_push_v1722(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_multi_packet_v1719 *meta)
{
  if (!s || !s->encoder.config.residual)return -1;
  return cats_h264_multi_push_v1719(s, input, samples, -6 * ((int)s->encoder.config.depth - 8), output, meta);
}
static inline int cats_h264__multi_abr_push1756(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_multi_packet_v1719 *meta, const cats_h264_scene_options_v1756 *scene, cats_h264_scene_stats_v1756 *scene_stats)
{
  cats_h264_exact_stream_v1693 best;
  cats_h264_multi_packet_v1719 m;
  uint8_t *bestout = NULL;
  unsigned trials = 0, valid = 0, fit = 0;
  int rc = -3;
  cats_h264_scene_stats_v1756 best_scene;
  memset(&best_scene, 0, sizeof best_scene);
  if (!s || !s->max_refs || !s->abr || !input || samples != s->encoder.samples || !output || !meta || s->encoder.frames > UINT64_MAX / s->encoder.config.fps_den)return -1;
  memset(&best, 0, sizeof best);
  memset(&m, 0, sizeof m);
  const cats_h264_exact_config_v1693 *c = &s->encoder.config;
  const cats_h264_signed_abr_options_v1718 *o = &s->options;
  uint64_t ticks = (uint64_t)o->target_bps * c->fps_den + s->remainder, nominal = ticks / c->fps_num;
  int64_t budget = (int64_t)nominal + s->credit_bits / 4;
  if (budget < (int64_t)(nominal / 4))budget = (int64_t)(nominal / 4);
  int lo = o->qp_min, hi = o->qp_max, q = s->last_qp;
  for (unsigned i = 0; i < o->max_trials && lo <= hi; i++) {
    cats_h264_exact_stream_v1693 t;
    cats_h264_multi_packet_v1719 z;
    uint8_t *out = NULL;
    trials++;
    cats_h264_scene_stats_v1756 trial_scene;
    int e = cats_h264__scene_trial1756(s, input, samples, q, (uint64_t)budget, scene, &t, &out, &z, &trial_scene);
    if (e) {
      if (e != -3) {
        rc = e;
        goto done;
      }
      lo = q + 1;
    } else {
      unsigned ok = z.actual_bits <= (uint64_t)budget;
      valid++;
      if (!bestout || (ok && !fit) || (ok && fit && q < m.qp) || (!ok && !fit && (z.actual_bits < m.actual_bits || (z.actual_bits == m.actual_bits && q < m.qp)))) {
        free(bestout);
        free(best.reference);
        best = t;
        t.reference = NULL;
        bestout = out;
        out = NULL;
        m = z;
        fit = ok;
        best_scene = trial_scene;
      }
      free(out);
      free(t.reference);
      if (ok)hi = q - 1;
      else lo = q + 1;
    }
    if (lo <= hi)q = lo + (hi - lo) / 2;
  }
  if (!bestout)goto done;
  m.nominal_bits = nominal;
  m.budget_bits = (uint64_t)budget;
  m.trials = trials;
  m.valid_trials = valid;
  m.over_budget = !fit;
  m.credit_bits = s->credit_bits + (int64_t)nominal - (int64_t)m.actual_bits;
  if (m.credit_bits > (int64_t)o->target_bps)m.credit_bits = o->target_bps;
  if (m.credit_bits < -(int64_t)o->target_bps)m.credit_bits = -(int64_t)o->target_bps;
  cats_h264__multi_commit1719(s, &best, &m);
  best.reference = NULL;
  s->last_qp = m.qp;
  s->credit_bits = m.credit_bits;
  s->remainder = ticks % c->fps_num;
  s->over_budget_frames += m.over_budget;
  *output = bestout;
  bestout = NULL;
  *meta = m;
  if (scene_stats) * scene_stats = best_scene;
  rc = 0;
done: free(bestout);
  free(best.reference);
  return rc;
}

static inline int cats_h264_multi_abr_push_v1719(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, uint8_t **output, cats_h264_multi_packet_v1719 *meta)
{
  return cats_h264__multi_abr_push1756(s, input, samples, output, meta, NULL, NULL);
}
/* Use a stream initialized via cats_h264_multi_color_init_v1723. Lossless
 * uses the same entry with QPY=-6*(depth-8). Optional stats describe the
 * selected QPY, not every ABR trial. All outputs and state are transactional. */
static inline int cats_h264_multi_scene_push_v1756(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, const cats_h264_scene_options_v1756 *scene, uint8_t **output, cats_h264_multi_packet_v1719 *meta, cats_h264_scene_stats_v1756 *stats)
{
  cats_h264_exact_stream_v1693 next;
  cats_h264_multi_packet_v1719 m;
  cats_h264_scene_stats_v1756 z;
  uint8_t *out = NULL;
  if (!cats_h264__scene_valid1756(s, scene) || s->abr || !output || !meta || s->encoder.frames > UINT64_MAX / s->encoder.config.fps_den)return -1;
  int rc = cats_h264__scene_trial1756(s, input, samples, qp, UINT64_MAX, scene, &next, &out, &m, &z);
  if (rc)return rc;
  m.trials = m.valid_trials = 1;
  cats_h264__multi_commit1719(s, &next, &m);
  *output = out;
  *meta = m;
  if (stats) * stats = z;
  return 0;
}
static inline int cats_h264_multi_scene_lossless_push_v1756(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, const cats_h264_scene_options_v1756 *scene, uint8_t **output, cats_h264_multi_packet_v1719 *meta, cats_h264_scene_stats_v1756 *stats)
{
  if (!s || !s->encoder.config.residual)return -1;
  return cats_h264_multi_scene_push_v1756(s, input, samples, -6 * ((int)s->encoder.config.depth - 8), scene, output, meta, stats);
}
static inline int cats_h264_multi_scene_abr_push_v1756(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, const cats_h264_scene_options_v1756 *scene, uint8_t **output, cats_h264_multi_packet_v1719 *meta, cats_h264_scene_stats_v1756 *stats)
{
  if (!cats_h264__scene_valid1756(s, scene))return -1;
  return cats_h264__multi_abr_push1756(s, input, samples, output, meta, scene, stats);
}

/* Force an IDR without changing SPS/PPS, timing or ABR credit. After the
 * accepted IDR the next automatic IDR is at most gop frames later.
 * Borrowed DPB and all output arguments remain unchanged on failure. */
static inline int cats_h264_multi_key_push_v1723(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, int qp, unsigned force_idr, uint8_t **out, cats_h264_multi_packet_v1719 *meta)
{
  cats_h264_multi_stream_v1719 t;
  int rc;
  if (!s || !s->encoder.flexible_gop || force_idr > 1)return -1;
  t = *s;
  t.encoder.force_idr = force_idr;
  rc = cats_h264_multi_push_v1719(&t, input, samples, qp, out, meta);
  if (!rc) * s = t;
  return rc;
}
static inline int cats_h264_multi_key_lossless_push_v1723(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, unsigned force_idr, uint8_t **out, cats_h264_multi_packet_v1719 *meta)
{
  if (!s || !s->encoder.config.residual)return -1;
  return cats_h264_multi_key_push_v1723(s, input, samples, -6 * ((int)s->encoder.config.depth - 8), force_idr, out, meta);
}
static inline int cats_h264_multi_key_abr_push_v1723(cats_h264_multi_stream_v1719 *s, const uint16_t *input, size_t samples, unsigned force_idr, uint8_t **out, cats_h264_multi_packet_v1719 *meta)
{
  cats_h264_multi_stream_v1719 t;
  int rc;
  if (!s || !s->encoder.flexible_gop || force_idr > 1)return -1;
  t = *s;
  t.encoder.force_idr = force_idr;
  rc = cats_h264_multi_abr_push_v1719(&t, input, samples, out, meta);
  if (!rc) * s = t;
  return rc;
}


/* v1763: per-closed-GOP High Profile B-depth selection using actual decoded
 * visible sample SSE and escaped Annex B bytes. Shared POC-0 SPS/PPS even
 * with zero B pictures. Existing fixed-depth and transform APIs unchanged.
 * Policy 1: minimize bytes without increasing baseline SSE or bytes.
 * Policy 2: minimize SSE + lambda_per_byte * escaped bytes, subject to cap.
 * Both compare against the configured max-B candidate at the SAME GOP.
 * With mode 3 each B depth uses the existing shortest transform portfolio.
 * Output/state/report are committed only on success (except poisoned sink).
 */
typedef struct {
  unsigned policy;       /* 1 Pareto, 2 rate/distortion */
  unsigned lambda_per_byte; /* 0..1000000; must be 0 for policy 1 */
} cats_h264_high_b_policy_v1763;
typedef struct {
  size_t candidate_bytes[4];
  uint64_t candidate_sse[4], candidate_wire_bytes[4];
  unsigned evaluated_mask, feasible_mask, selected_b, baseline_b;
  cats_h264_high_b_stats_v1523 coding;
} cats_h264_high_b_report_v1763;
typedef struct {
  uint64_t gops, selected_gops[4], baseline_bytes, selected_bytes, baseline_sse, selected_sse;
  uint64_t evaluated_candidates, changed_gops;
} cats_h264_high_b_summary_v1763;
static inline int cats_h264__high_b_policy1763(const cats_h264_high_b_policy_v1763 *p)
{
  return p && (p->policy == 1 || p->policy == 2) && p->lambda_per_byte <= 1000000u && (p->policy != 1 || !p->lambda_per_byte);
}
/* Count the real mux output without invoking a caller's sink or allocating
 * a fragment. Same index, moof, header and 64-bit budget as the actual mux. */
static inline int cats_h264__high_b_wire1763(const cats_h264_fmp4_stream_v1475 *s, const uint8_t *es, size_t n, size_t frames, uint64_t *wire)
{
  const uint8_t *sps = NULL,*pps = NULL;
  size_t sn = 0, pn = 0;
  unsigned delay = 0;
  uint64_t payload = 0;
  cats_h264__mp4_sample1474 idx[16];
  cats_h264__mp4_buf1474 b = {NULL, 0, 0, 0};
  if (!s || s->state != 1 || !frames || frames > s->gop || s->sequence == UINT32_MAX || s->frames > UINT64_MAX - frames || s->decode_time > UINT64_MAX - (uint64_t)frames * s->fps_den)return -1;
  if (cats_h264__mp4_index1474(es, n, idx, frames, s->gop, &sps, &sn, &pps, &pn, &delay, &payload) || delay > 1 || sn > sizeof(s->sps) || pn > sizeof(s->pps))return -1;
  if (s->sequence && (sn != s->sn || pn != s->pn || memcmp(sps, s->sps, sn) || memcmp(pps, s->pps, pn)))return -1;
  cats_h264__fmp4_moof1480(&b, idx, frames, s->sequence + 1, s->decode_time, s->fps_den, 1);
  if (b.bad || payload > UINT32_MAX - 8u || payload > SIZE_MAX - 8u || b.n > SIZE_MAX - 8u-(size_t)payload)return -2;
  uint64_t total = (uint64_t)b.n + 8u+payload;
  if (!s->sequence) {
    b.n = 0;
    cats_h264__mp4_header1474(&b, NULL, 0, s->width, s->height, s->gop, s->fps_num, s->fps_den, sps, sn, pps, pn, 1, 0);
    if (b.bad || total > UINT64_MAX - b.n)return -2;
    total += b.n;
  }
  if (total > UINT64_MAX - s->bytes)return -2;
  *wire = total;
  return 0;
}
static inline int cats_h264__high_b_measure1763(const uint8_t *input, size_t stride, unsigned w, unsigned h, size_t frames, const uint8_t *es, size_t n, uint64_t *sse)
{
  uint8_t *dec = NULL;
  size_t dn = 0, df = 0, fb = (size_t)w * h * 3u / 2u;
  unsigned dw = 0, dh = 0;
  int rc = cats_h264_decode_video_cabac_v1478(es, n, frames * fb, frames, &dec, &dn, &dw, &dh, &df);
  if (rc)return rc;
  if (dn != frames * fb || df != frames || dw != w || dh != h) {
    free(dec);
    return -2;
  }
  uint64_t d = 0;
  for (size_t f = 0; f < frames; f++)for (size_t i = 0; i < fb; i++) {
      int v = (int)input[f * stride + i] - dec[f * fb + i];
      d += (uint64_t)(v * v);
    }
  free(dec);
  *sse = d;
  return 0;
}
/* One GOP, borrowed source, no side effects before selection. The optional
 * mux state is read-only and used for the exact wire cap. */
static inline int cats_h264__high_b_select1763(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_b, unsigned radius, unsigned error, const uint8_t *qp, size_t qp_count, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, unsigned parity, const cats_h264_high_b_policy_v1763 *policy, size_t maximum_bytes, const cats_h264_fmp4_stream_v1475 *mux, uint8_t **out, size_t *bytes, cats_h264_high_b_report_v1763 *report)
{
  if (!out || !bytes || !input || !qp || !frames || frames > gop || gop < 3 || gop > 16 || max_b > 3 || !cats_h264__high_b_policy1763(policy) || !w || !h || w > 3840 || h > 2160 || (w & 1) || (h & 1))return -1;
  size_t fb = (size_t)w * h * 3u / 2u;
  if (stride < fb || input_bytes < fb || frames - 1 > (input_bytes - fb) / stride || qp_count != frames)return -1;
  cats_h264_high_b_report_v1763 r;
  memset(&r, 0, sizeof(r));
  r.baseline_b = max_b;
  uint8_t *best = NULL,*trial = NULL;
  size_t n = 0, bn = 0;
  uint64_t bestcost = 0;
  int rc = -3;
  /* Start at configured baseline, then decreasing B counts. A tie preserves
   * the baseline (then the first encountered depth). */
  for (unsigned j = 0; j <= max_b; j++) {
    unsigned k = max_b - j;
    cats_h264_high_b_stats_v1523 coding;
    uint64_t d = 0, wire = 0;
    rc = cats_h264__high_b_impl1763(input, input_bytes, stride, w, h, frames, gop, k, radius, error, qp, qp_count, mode, weighted, bweight, filter, 0, 0, 0, parity, 1, 0, &trial, &n, &coding);
    if (rc == -3 && j)continue;
    if (rc)goto done;
    rc = cats_h264__high_b_measure1763(input, stride, w, h, frames, trial, n, &d);
    if (rc)goto done;
    if (mux) {
      rc = cats_h264__high_b_wire1763(mux, trial, n, frames, &wire);
      if (rc)goto done;
    } else wire = n;
    r.candidate_bytes[k] = n;
    r.candidate_sse[k] = d;
    r.candidate_wire_bytes[k] = wire;
    r.evaluated_mask |= 1u << k;
    if ((!maximum_bytes || n <= maximum_bytes) && (!mux || !mux->byte_limit || (mux->bytes <= mux->byte_limit&&wire<=mux->byte_limit - mux->bytes)) &&
        (policy->policy != 1 || (d <= r.candidate_sse[max_b] && n <= r.candidate_bytes[max_b]))) {
      uint64_t cost = d;
      if (policy->policy == 2) {
        if (policy->lambda_per_byte && n > (UINT64_MAX - d) / policy->lambda_per_byte) {
          rc = -2;
          goto done;
        }
        cost += (uint64_t)n * policy->lambda_per_byte;
      }
      r.feasible_mask |= 1u << k;
      if (!best || (policy->policy == 1 ? (n < bn || (n == bn && d < bestcost)) : (cost < bestcost || (cost == bestcost && n < bn)))) {
        free(best);
        best = trial;
        trial = NULL;
        bn = n;
        bestcost = cost;
        r.selected_b = k;
        r.coding = coding;
      }
    }
    free(trial);
    trial = NULL;
  }
  if (!best) {
    rc = -3;
    goto done;
  }
  *out = best;
  best = NULL;
  *bytes = bn;
  if (report) * report = r;
  rc = 0;
done: free(best);
  free(trial);
  return rc;
}
/* Encode a single independently decodable closed GOP. max_b may be zero.
 * Report and caller's output variables are unchanged on failure. */
static inline int cats_h264_encode_high_b_gop_v1763(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_b, unsigned radius, unsigned error, const uint8_t *qp, size_t qp_count, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, const cats_h264_high_b_policy_v1763 *policy, size_t maximum_bytes, uint8_t **out, size_t *bytes, cats_h264_high_b_report_v1763 *report)
{
  return cats_h264__high_b_select1763(input, input_bytes, stride, w, h, frames, gop, max_b, radius, error, qp, qp_count, mode, weighted, bweight, filter, 0, policy, maximum_bytes, NULL, out, bytes, report);
}
/* Use existing v1523 stream init (max_b 1..3). Select each GOP with its
 * own QP schedule and actual remaining fMP4 byte cap. */
static inline int cats_h264_fmp4_high_b_push_adaptive_v1763(cats_h264_fmp4_high_b_stream_v1523 *s, const uint8_t *input, size_t input_bytes, size_t stride, size_t frames, const uint8_t *qp, size_t qp_count, const cats_h264_high_b_policy_v1763 *policy, cats_h264_high_b_report_v1763 *report)
{
  if (!s || s->base.state != 1 || s->base.sequence == UINT32_MAX || !frames || frames > s->base.gop)return -1;
  cats_h264_fmp4_stream_v1475 *b = &s->base;
  uint8_t *es = NULL;
  size_t n = 0;
  cats_h264_high_b_report_v1763 r;
  int rc = cats_h264__high_b_select1763(input, input_bytes, stride, b->width, b->height, frames, b->gop, b->bframes, b->radius, b->max_error, qp, qp_count, s->mode, s->weighted, s->bweight, s->filter, b->sequence & 1, policy, 0, b, &es, &n, &r);
  if (!rc)rc = cats_h264__fmp4_push_es1480(b, es, n, frames);
  free(es);
  if (!rc && report) * report = r;
  return rc;
}
/* Whole-video convenience: bounded search per fixed-length closed GOP.
 * Raw cap filters individual candidates against the remaining bytes; MP4
 * cap is applied to the final mux (no global backtracking). */
static inline int cats_h264_encode_high_b_adaptive_v1763(const uint8_t *input, size_t input_bytes, size_t stride, unsigned w, unsigned h, size_t frames, unsigned gop, unsigned max_b, unsigned radius, unsigned error, const uint8_t *qp, size_t qp_count, unsigned mode, unsigned weighted, unsigned bweight, unsigned filter, const cats_h264_high_b_policy_v1763 *policy, unsigned mp4, uint32_t fps_num, uint32_t fps_den, size_t maximum_bytes, uint8_t **out, size_t *bytes, cats_h264_high_b_summary_v1763 *report)
{
  if (!out || !bytes || !input || !qp || !frames || gop < 3 || gop > 16 || max_b > 3 || mp4 > 1 || qp_count != frames || !cats_h264__high_b_policy1763(policy) || !w || !h || w > 3840 || h > 2160 || (w & 1) || (h & 1) || (mp4 && !cats_h264__mp4_config1474(w, h, frames, gop, fps_num, fps_den)))return -1;
  size_t fb = (size_t)w * h * 3u / 2u;
  if (stride < fb || input_bytes < fb || frames-1>(input_bytes - fb) / stride || frames > UINT64_MAX / 65025u / fb)return -1;
  uint8_t *es = NULL,*group = NULL,*file = NULL;
  size_t used = 0, cap = 0, n = 0, fn = 0;
  int rc = -1;
  cats_h264_high_b_summary_v1763 sum;
  memset(&sum, 0, sizeof(sum));
  for (size_t at = 0; at < frames;) {
    size_t count = frames - at;
    if (count > gop)count = gop;
    if (!mp4 && maximum_bytes && used >= maximum_bytes) {
      rc = -3;
      goto done;
    }
    cats_h264_high_b_report_v1763 r;
    rc = cats_h264__high_b_select1763(input + at * stride, input_bytes - at * stride, stride, w, h, count, gop, max_b, radius, error, qp + at, count, mode, weighted, bweight, filter, (unsigned)(sum.gops & 1), policy, mp4 || !maximum_bytes ? 0 : maximum_bytes - used, NULL, &group, &n, &r);
    if (rc)goto done;
    if (cats_h264__append1373(&es, &used, &cap, group, n, 0)) {
      rc = -2;
      goto done;
    }
    free(group);
    group = NULL;
    if (sum.baseline_bytes > UINT64_MAX - r.candidate_bytes[max_b]) {
      rc = -2;
      goto done;
    }
    sum.gops++;
    sum.selected_gops[r.selected_b]++;
    sum.changed_gops += r.selected_b != max_b;
    sum.baseline_bytes += r.candidate_bytes[max_b];
    sum.selected_bytes += n;
    sum.baseline_sse += r.candidate_sse[max_b];
    sum.selected_sse += r.candidate_sse[r.selected_b];
    for (unsigned k = 0; k < 4; k++)sum.evaluated_candidates += (r.evaluated_mask >> k) & 1u;
    at += count;
  }
  if (mp4) {
    rc = cats_h264__mp4_mux1474(es, used, w, h, frames, gop, fps_num, fps_den, maximum_bytes, &file, &fn);
    if (rc)goto done;
  } else {
    file = es;
    es = NULL;
    fn = used;
  }
  *out = file;
  file = NULL;
  *bytes = fn;
  if (report) * report = sum;
  rc = 0;
done: free(es);
  free(group);
  free(file);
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
#ifndef CATS_H264_API_V1
#define CATS_H264_API_V1

/* Sample tables describe decode order. The AVC decoder reconstructs display
 * order from the slice POCs. The public cats_video API represents CFR clips. */
typedef struct {
  cats_h264__mp4_span1474 offsets, sizes, chunks, sps, pps;
  uint32_t count, fixed, chunk_count, runs, rate, delta, width, height;
  int64_t origin;
  unsigned offset_bytes, nal_bytes;
  int lenient;                  /* streaming player: accept VFR timing / non-CFR composition (delta = mean) */
} cats_h264__mp4_track;

static inline uint32_t cats_h264__mp4_word(const uint8_t *p)
{
  return (uint32_t)cats_h264__mp4_read1474(p, 4);
}

static inline int cats_h264__mp4_timing(cats_h264__mp4_span1474 table, cats_h264__mp4_track *video)
{
  cats_h264__mp4_span1474 stts = {0};
  if (cats_h264__mp4_child1474(table, "stts", &stts) || stts.n < 16 || cats_h264__mp4_word(stts.p)) {
    return -1;
  }
  uint32_t entries = cats_h264__mp4_word(stts.p + 4);
  video->delta = cats_h264__mp4_word(stts.p + 12);
  if (!entries || entries > (stts.n - 8) / 8 || !video->delta) {
    return -1;
  }
  uint32_t count = 0;
  uint64_t total = 0;
  for (uint32_t i = 0; i < entries; ++i) {
    const uint8_t *entry = stts.p + 8 + (size_t)i * 8;
    uint32_t n = cats_h264__mp4_word(entry), delta = cats_h264__mp4_word(entry + 4);
    if (!n || n > video->count - count || (!video->lenient && delta != video->delta)) {
      return -1;
    }
    total += (uint64_t)n * delta;
    count += n;
  }
  if (count != video->count) {
    return -1;
  }
  if (video->lenient) {
    uint64_t mean = (total + count / 2) / count;
    if (mean) video->delta = (uint32_t)mean;
  }
  return 0;
}

static inline int cats_h264__mp4_composition(cats_h264__mp4_span1474 table, cats_h264__mp4_track *video)
{
  cats_h264__mp4_span1474 ctts = {0};
  if (video->lenient || cats_h264__mp4_child1474(table, "ctts", &ctts)) {
    video->origin = 0;
    return 0;
  }
  if (ctts.n < 8 || ctts.p[0] > 1 || (cats_h264__mp4_word(ctts.p) & 0xffffff) ||
      (uint64_t)video->count * video->delta > INT64_MAX - UINT32_MAX) {
    return -1;
  }
  uint32_t entries = cats_h264__mp4_word(ctts.p + 4);
  if (!entries || entries > (ctts.n - 8) / 8) {
    return -1;
  }
  /* The POC-based decoder emits each frame in display order. Check that
   * the file's composition times also describe one continuous CFR clip. */
  int64_t origin = INT64_MAX;
  uint32_t frames = 0;
  for (uint32_t i = 0; i < entries; ++i) {
    const uint8_t *entry = ctts.p + 8 + (size_t)i * 8;
    uint32_t count = cats_h264__mp4_word(entry), raw = cats_h264__mp4_word(entry + 4);
    int64_t offset = ctts.p[0] && raw > INT32_MAX ? (int64_t)raw - ((int64_t)1 << 32) : raw;
    int64_t pts = (int64_t)frames * video->delta + offset;
    if (!count || count > video->count - frames) {
      return -1;
    }
    if (pts < origin) {
      origin = pts;
    }
    frames += count;
  }
  if (frames != video->count) {
    return -1;
  }
  unsigned char *seen = (unsigned char *)calloc(video->count, 1);
  if (!seen) {
    return -2;
  }
  frames = 0;
  int rc = -1;
  for (uint32_t i = 0; i < entries; ++i) {
    const uint8_t *entry = ctts.p + 8 + (size_t)i * 8;
    uint32_t count = cats_h264__mp4_word(entry), raw = cats_h264__mp4_word(entry + 4);
    int64_t offset = ctts.p[0] && raw > INT32_MAX ? (int64_t)raw - ((int64_t)1 << 32) : raw;
    uint64_t distance = (uint64_t)((int64_t)frames * video->delta + offset) - (uint64_t)origin;
    uint64_t first = distance / video->delta;
    if (distance % video->delta || first >= video->count || count > video->count - first) {
      goto done;
    }
    for (uint32_t j = 0; j < count; ++j) {
      if (seen[first + j]) {
        goto done;
      }
      seen[first + j] = 1;
    }
    frames += count;
  }
  video->origin = origin;
  rc = 0;
done:
  free(seen);
  return rc;
}

static inline int cats_h264__mp4_edit_window(cats_h264__mp4_span1474 movie, cats_h264__mp4_span1474 track,
    const cats_h264__mp4_track *video, size_t *first, size_t *frames)
{
  cats_h264__mp4_span1474 edts = {0}, elst = {0}, mvhd = {0};
  *first = 0;
  *frames = video->count;
  if (cats_h264__mp4_child1474(track, "edts", &edts)) {
    return 0;
  }
  if (cats_h264__mp4_child1474(edts, "elst", &elst) || elst.n < 20 || elst.p[0] > 1 ||
      cats_h264__mp4_word(elst.p + 4) != 1 || (elst.p[0] && elst.n < 28) ||
      cats_h264__mp4_child1474(movie, "mvhd", &mvhd) || mvhd.n < 20 || mvhd.p[0] > 1 ||
      (mvhd.p[0] && mvhd.n < 24)) {
    return -1;
  }
  unsigned field = elst.p[0] ? 8 : 4;
  uint64_t duration = cats_h264__mp4_read1474(elst.p + 8, field);
  uint64_t start = cats_h264__mp4_read1474(elst.p + 8 + field, field);
  uint32_t clock = cats_h264__mp4_word(mvhd.p + (mvhd.p[0] ? 20 : 12));
  if ((elst.p[8 + field] & 128) || (int64_t)start < video->origin || !duration || !clock ||
      duration > (UINT64_MAX - clock / 2) / video->rate ||
      cats_h264__mp4_word(elst.p + 8 + field * 2) != 65536) {
    return -1;
  }
  uint64_t skip = start - (uint64_t)video->origin;
  uint64_t time = (duration * video->rate + clock / 2) / clock;
  uint64_t frame = skip / video->delta;
  uint64_t count = time / video->delta + (time % video->delta >= (video->delta + (uint64_t)1) / 2);
  if (frame >= video->count || skip % video->delta || !count || count > video->count - frame) {
    return -1;
  }
  *first = (size_t)frame;
  *frames = (size_t)count;
  return 0;
}

static inline int cats_h264__mp4_sample_tables(cats_h264__mp4_span1474 table, cats_h264__mp4_track *video)
{
  if (cats_h264__mp4_child1474(table, "stsz", &video->sizes) || video->sizes.n < 12 ||
      cats_h264__mp4_child1474(table, "stsc", &video->chunks) || video->chunks.n < 8) {
    return -1;
  }
  video->offset_bytes = 4;
  if (cats_h264__mp4_child1474(table, "stco", &video->offsets)) {
    if (cats_h264__mp4_child1474(table, "co64", &video->offsets)) {
      return -1;
    }
    video->offset_bytes = 8;
  }
  if (video->offsets.n < 8 || cats_h264__mp4_word(video->offsets.p) ||
      cats_h264__mp4_word(video->sizes.p) || cats_h264__mp4_word(video->chunks.p)) {
    return -1;
  }
  video->fixed = cats_h264__mp4_word(video->sizes.p + 4);
  video->count = cats_h264__mp4_word(video->sizes.p + 8);
  video->runs = cats_h264__mp4_word(video->chunks.p + 4);
  video->chunk_count = cats_h264__mp4_word(video->offsets.p + 4);
  if (!video->count || !video->runs || !video->chunk_count ||
      (!video->fixed && video->count > (video->sizes.n - 12) / 4) ||
      video->runs > (video->chunks.n - 8) / 12 || video->chunk_count > (video->offsets.n - 8) / video->offset_bytes) {
    return -1;
  }
  uint32_t previous = 0;
  for (uint32_t i = 0; i < video->runs; ++i) {
    const uint8_t *entry = video->chunks.p + 8 + (size_t)i * 12;
    uint32_t first = cats_h264__mp4_word(entry);
    if (first <= previous || first > video->chunk_count || (!i && first != 1) ||
        !cats_h264__mp4_word(entry + 4) || cats_h264__mp4_word(entry + 8) != 1) {
      return -1;
    }
    previous = first;
  }
  return cats_h264__mp4_timing(table, video);
}

static inline int cats_h264__mp4_parse_avcc(cats_h264__mp4_span1474 config, cats_h264__mp4_track *video)
{
  if (config.n < 12 || config.p[0] != 1 || !(config.p[5] & 31)) {
    return -1;
  }
  video->nal_bytes = (config.p[4] & 3) + 1;
  if (video->nal_bytes == 3) return -1;
  /* several parameter sets may be listed (often duplicates): the first SPS and the first PPS are used */
  cats_h264__mp4_span1474 sps = {0}, pps = {0};
  size_t at = 6;
  for (unsigned k = 0, ns = config.p[5] & 31u; k < ns; ++k) {
    if (at + 2 > config.n) return -1;
    size_t l = (size_t)cats_h264__mp4_read1474(config.p + at, 2);
    if (!l || l > config.n - at - 2) return -1;
    if (!k) sps = (cats_h264__mp4_span1474) {config.p + at + 2, l};
    at += 2 + l;
  }
  if (at + 1 > config.n || !config.p[at]) return -1;
  for (unsigned k = 0, np = config.p[at++]; k < np; ++k) {
    if (at + 2 > config.n) return -1;
    size_t l = (size_t)cats_h264__mp4_read1474(config.p + at, 2);
    if (!l || l > config.n - at - 2) return -1;
    if (!k) pps = (cats_h264__mp4_span1474) {config.p + at + 2, l};
    at += 2 + l;
  }
  if ((sps.p[0] & 31) != 7 || (pps.p[0] & 31) != 8) return -1;
  video->sps = sps;
  video->pps = pps;
  return 0;
}

static inline int cats_h264__mp4_avc_config(cats_h264__mp4_span1474 entry, cats_h264__mp4_track *video)
{
  if (entry.n < 78 || cats_h264__mp4_read1474(entry.p + 6, 2) != 1)
    return -1;
  video->width = (uint32_t)cats_h264__mp4_read1474(entry.p + 24, 2);
  video->height = (uint32_t)cats_h264__mp4_read1474(entry.p + 26, 2);
  if (!video->width || !video->height || (video->width & 1) || (video->height & 1))
    return -1;
  cats_h264__mp4_span1474 children = {entry.p + 78, entry.n - 78}, config = {0};
  return cats_h264__mp4_child1474(children, "avcC", &config) ? -1
         : cats_h264__mp4_parse_avcc(config, video);
}

static inline int cats_h264__mp4_video_track(cats_h264__mp4_span1474 movie, size_t limit, cats_h264__mp4_track *video,
    cats_h264__mp4_span1474 *selected)
{
  size_t offset = 0;
  while (offset < movie.n) {
    cats_h264__mp4_span1474 track, media = {0}, handler = {0}, mdhd = {0}, minf = {0}, table = {0}, stsd = {0}, entry = {0};
    const uint8_t *tag;
    if (cats_h264__mp4_box_next(movie, &offset, &track, &tag)) {
      return -1;
    }
    if (memcmp(tag, "trak", 4) || cats_h264__mp4_child1474(track, "mdia", &media) ||
        cats_h264__mp4_child1474(media, "hdlr", &handler) || handler.n < 12 || memcmp(handler.p + 8, "vide", 4)) {
      continue;
    }
    if (cats_h264__mp4_child1474(media, "mdhd", &mdhd) || mdhd.n < 20 || mdhd.p[0] > 1 ||
        (mdhd.p[0] == 1 && mdhd.n < 24) || cats_h264__mp4_child1474(media, "minf", &minf) ||
        cats_h264__mp4_child1474(minf, "stbl", &table) || cats_h264__mp4_child1474(table, "stsd", &stsd) ||
        stsd.n < 8 || cats_h264__mp4_word(stsd.p) || cats_h264__mp4_word(stsd.p + 4) != 1) {
      continue;
    }
    cats_h264__mp4_span1474 entries = {stsd.p + 8, stsd.n - 8};
    video->rate = cats_h264__mp4_word(mdhd.p + (mdhd.p[0] ? 20 : 12));
    if (video->rate && !cats_h264__mp4_child1474(entries, "avc1", &entry) &&
        !cats_h264__mp4_avc_config(entry, video) && !cats_h264__mp4_sample_tables(table, video)) {
      if (video->width > limit / video->height ||
          video->count > limit / ((size_t)video->width * video->height * 3 / 2)) {
        return -2;
      }
      int rc = cats_h264__mp4_composition(table, video);
      if (rc) {
        return rc;
      }
      *selected = track;
      return 0;
    }
  }
  return -1;
}

static inline int cats_h264__mp4_append_nal(cats_h264__mp4_buf1474 *buffer, const uint8_t *nal, size_t size)
{
  static const uint8_t prefix[] = {0, 0, 0, 1};
  const size_t limit = (size_t)1 << 28;
  return cats_h264__append1373(&buffer->p, &buffer->n, &buffer->cap, prefix, sizeof(prefix), limit) ||
         cats_h264__append1373(&buffer->p, &buffer->n, &buffer->cap, nal, size, limit);
}

static inline int cats_h264__mp4_read_nal(cats_h264__mp4_span1474 sample, unsigned prefix, size_t *offset,
    cats_h264__mp4_span1474 *nal)
{
  if (sample.n - *offset < prefix) {
    return -1;
  }
  size_t size = (size_t)cats_h264__mp4_read1474(sample.p + *offset, prefix);
  *offset += prefix;
  if (!size || size > sample.n - *offset) {
    return -1;
  }
  *nal = (cats_h264__mp4_span1474) {
    sample.p + *offset, size
  };
  *offset += size;
  return 0;
}

static inline int cats_h264__mp4_append_sample(cats_h264__mp4_buf1474 *es, const cats_h264__mp4_track *video,
    cats_h264__mp4_span1474 sample, int first)
{
  cats_h264__mp4_span1474 picture = {0}, nal;
  size_t offset = 0;
  while (offset < sample.n) {
    if (cats_h264__mp4_read_nal(sample, video->nal_bytes, &offset, &nal) || (nal.p[0] & 0x80)) {
      return -1;
    }
    unsigned type = nal.p[0] & 31;
    if (type == 1 || type == 5) {
      if (picture.p || nal.n < 2) {
        return -1;
      }
      picture = nal;
    }
  }
  if (!picture.p) {
    return -1;
  }
  unsigned idr = (picture.p[0] & 31) == 5;
  if (first && !idr) {
    return -1;
  }
  uint8_t aud[] = {9, 0x10};
  if (!idr) {
    uint8_t rb[24];
    size_t bytes = picture.n - 1 < sizeof(rb) ? picture.n - 1 : sizeof(rb), used = 0;
    if (cats_h264__unescape1374(picture.p + 1, bytes, rb, &used)) {
      return -1;
    }
    cats_h264__reader reader = {rb, used, 0, 0};
    unsigned first_mb = cats_h264__read_ue(&reader), type = cats_h264__read_ue(&reader);
    if (reader.bad || first_mb || type > 9 || type % 5 > 2) {
      return -1;
    }
    aud[1] = type % 5 == 1 ? 0x50 : type % 5 == 2 ? 0x10 : 0x30;
  }
  if (cats_h264__mp4_append_nal(es, aud, sizeof(aud)) ||
      (idr && (cats_h264__mp4_append_nal(es, video->sps.p, video->sps.n) ||
               cats_h264__mp4_append_nal(es, video->pps.p, video->pps.n)))) {
    return -1;
  }
  return cats_h264__mp4_append_nal(es, picture.p, picture.n) ? -1 : 0;
}

static inline int cats_h264__mp4_collect(const uint8_t *input, const cats_h264__mp4_track *video,
    const cats_h264__mp4_span1474 *data, size_t data_count,
    cats_h264__mp4_buf1474 *es)
{
  uint32_t sample = 0, run = 0;
  for (uint32_t chunk = 0; chunk < video->chunk_count; ++chunk) {
    const uint8_t *mapping = video->chunks.p + 8 + (size_t)run * 12;
    if (run + 1 < video->runs && cats_h264__mp4_word(mapping + 12) == chunk + 1) {
      ++run;
      mapping += 12;
    }
    uint32_t count = cats_h264__mp4_word(mapping + 4);
    if (count > video->count - sample) {
      return -1;
    }
    uint64_t offset = cats_h264__mp4_read1474(video->offsets.p + 8 + (size_t)chunk * video->offset_bytes,
                      video->offset_bytes);
    size_t m = 0, pos = 0;
    for (; m < data_count; ++m) {
      size_t begin = (size_t)(data[m].p - input);
      if (offset >= begin && offset - begin < data[m].n) {
        pos = (size_t)(offset - begin);
        break;
      }
    }
    if (m == data_count) {
      return -1;
    }
    for (uint32_t i = 0; i < count; ++i, ++sample) {
      size_t size = video->fixed ? video->fixed : cats_h264__mp4_word(video->sizes.p + 12 + (size_t)sample * 4);
      if (!size || size > data[m].n - pos ||
      cats_h264__mp4_append_sample(es, video, (cats_h264__mp4_span1474) {
      data[m].p + pos, size
      }, !sample)) {
        return -1;
      }
      pos += size;
    }
  }
  return sample == video->count ? 0 : -1;
}

/* Decode regular non-fragmented AVC sample tables, including interleaved
 * audio chunks. Unsupported AVC syntax is still rejected by the decoder. */
static inline int cats_h264__mp4_local(const uint8_t *input, size_t length, size_t limit,
                                       uint8_t **output, size_t *bytes, unsigned *width, unsigned *height,
                                       size_t *frames, uint32_t *rate, uint32_t *delta)
{
  cats_h264__mp4_span1474 file = {input, length}, movie = {0}, data[64], track = {0};
  size_t position = 0, data_count = 0;
  while (position < length) {
    cats_h264__mp4_span1474 box;
    const uint8_t *tag;
    if (cats_h264__mp4_box_next(file, &position, &box, &tag)) {
      return -1;
    }
    if (!memcmp(tag, "moov", 4)) {
      if (movie.p) {
        return -1;
      }
      movie = box;
    } else if (!memcmp(tag, "mdat", 4)) {
      if (data_count == sizeof(data) / sizeof(*data)) {
        return -1;
      }
      data[data_count++] = box;
    } else if (!memcmp(tag, "moof", 4)) {
      return -1;
    }
  }
  cats_h264__mp4_track video = {0};
  if (!movie.p || !data_count) {
    return -1;
  }
  int track_result = cats_h264__mp4_video_track(movie, limit, &video, &track);
  if (track_result) {
    return track_result;
  }
  size_t first, display_frames;
  if (cats_h264__mp4_edit_window(movie, track, &video, &first, &display_frames)) {
    return -1;
  }
  cats_h264__mp4_buf1474 es = {0};
  int rc = cats_h264__mp4_collect(input, &video, data, data_count, &es);
  if (!rc) {
    rc = cats_h264_decode_video_entropy_auto_v1479(es.p, es.n, limit, video.count, output, bytes, width, height, frames);
    if (rc == -1) {
      rc = cats_h264_decode_video_v1383(es.p, es.n, limit, video.count, output, bytes, width, height, frames);
    }
  }
  free(es.p);
  if (!rc && (*frames != video.count || *width != video.width || *height != video.height)) {
    free(*output);
    *output = NULL;
    return -1;
  }
  if (!rc) {
    size_t stride = (size_t)video.width * video.height * 3 / 2;
    if (first) {
      memmove(*output, *output + first * stride, display_frames * stride);
    }
    *frames = display_frames;
    *bytes = display_frames * stride;
    *rate = video.rate;
    *delta = video.delta;
  }
  return rc;
}

/* Annex B and local MP4 using the supported AVC syntax. */
static inline int cats_h264_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  uint8_t *yuv = NULL, *rgba;
  size_t bytes = 0, frames = 0, i;
  unsigned w = 0, h = 0;
  uint32_t fps_num = 25, fps_den = 1;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n >= 8 && !memcmp(src + 4, "ftyp", 4)) {
    rc = cats_h264__decode_mp4_rate(src, n, (size_t)1 << 27, 0, &yuv, &bytes, &w, &h, &frames, &fps_num, &fps_den);
    if (rc == -1) {
      rc = cats_h264__mp4_local(src, n, (size_t)1 << 27, &yuv, &bytes, &w, &h, &frames, &fps_num, &fps_den);
    }
  } else {
    unsigned start = cats_h264__start(src, n);
    if (!start || n <= start || (src[start] != 9 && src[start] != 0x67)) {
      return CATS_ERR_FORMAT;
    }
    rc = cats_h264_decode_video_entropy_auto_v1479(src, n, (size_t)1 << 27, 0, &yuv, &bytes, &w, &h, &frames);
    if (rc == -1) {
      rc = cats_h264_decode_video_v1383(src, n, (size_t)1 << 27, 0, &yuv, &bytes, &w, &h, &frames);
    }
    if (rc == -1 && src[start] == 0x67) {
      rc = cats_h264_decode(src, n, (size_t)1 << 27, &yuv, &bytes, &w, &h);
      frames = rc ? 0 : 1;
    }
  }
  if (rc) {
    return CATS_ERR_DECODE;
  }
  if (!frames || !w || !h || (w & 1) || (h & 1)) {
    free(yuv);
    return CATS_ERR_DECODE;
  }
  size_t pixels = (size_t)w * h;
  size_t frame_bytes = pixels * 3 / 2;
  if (bytes % frame_bytes || bytes / frame_bytes != frames || frames > SIZE_MAX / 4 / pixels) {
    free(yuv);
    return CATS_ERR_DECODE;
  }
  rgba = (uint8_t *)malloc(pixels * 4 * frames);
  if (!rgba) {
    free(yuv);
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < frames; i++) {
    cats__planar_to_rgba(yuv + i * frame_bytes, w, h, 2, 2, rgba + i * pixels * 4);
  }
  free(yuv);
  out->width = w;
  out->height = h;
  out->frames = frames;
  out->fps_num = fps_num;
  out->fps_den = fps_den;
  out->rgba = rgba;
  return CATS_OK;
}

static inline int cats_h264__video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n, int mp4)
{
  (void)opt;
  if (!in || !in->rgba || !in->frames || !out || !out_n ||
      !in->width || !in->height || in->width > 3840 || in->height > 2160 ||
      (in->width & 1) || (in->height & 1)) {
    return CATS_ERR_ARG;
  }
  size_t pixels = (size_t)in->width * in->height;
  size_t stride = pixels * 3 / 2;
  const size_t limit = (size_t)1 << 27;
  if (in->frames > limit / stride) {
    return CATS_ERR_ARG;
  }
  size_t size = stride * in->frames;
  uint8_t *yuv = (uint8_t *)malloc(size);
  if (!yuv) {
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < in->frames; i++) {
    cats__rgba_to_i420(in->rgba + i * pixels * 4, in->width, in->height, yuv + i * stride);
  }
  uint32_t fps_num = in->fps_num && in->fps_den ? in->fps_num : 25;
  uint32_t fps_den = in->fps_num && in->fps_den ? in->fps_den : 1;
  const unsigned gop = 12;
  int rc;
  if (mp4) {
    rc = cats_h264_encode_mp4_b_v1474(yuv, size, stride, in->width, in->height, in->frames,
                                      gop, 0, 4, 3, NULL, 0, 1, fps_num, fps_den, limit, out, out_n, NULL);
  } else {
    rc = cats_h264_encode_video_b_auto_v1473(yuv, size, stride, in->width, in->height, in->frames,
         gop, 0, 4, 3, NULL, 0, limit, out, out_n, NULL);
  }
  free(yuv);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

static inline int cats_h264_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  return cats_h264__video_encode(in, opt, out, out_n, 0);
}

static inline int cats_h264_mp4_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  return cats_h264__video_encode(in, opt, out, out_n, 1);
}
#endif /* CATS_H264_API_V1 */

/* ==== cats common API (end) ==== */
