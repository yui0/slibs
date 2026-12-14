/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_mpeg4v.h - MPEG-4 Part 2 (ISO/IEC 14496-2) video decoder, Simple Profile subset.
 *
 * The code tables below (VLCs, scans, default matrices, DC scale tables) are the tables normatively defined by
 * ITU-T H.263 and ISO/IEC 14496-2 (standard data). The IDCT, the DC/AC prediction and the motion vector
 * prediction are written from the specification (neighbour availability is decided by video packet membership).
 *
 *   cats_m4v *d = cats_m4v_new(extra, extra_bytes);   // extra: VOL header (esds / extradata), may be NULL
 *   int r = cats_m4v_decode(d, pkt, bytes);           // 0: new picture, 1: no new picture, <0: error / unsupported
 *   cats_m4v_rgba(d, rgba);                           // last picture, d->w * d->h * 4
 *   cats_m4v_free(d);
 *
 * Supported: progressive rectangular I- and P-VOPs, 4 MVs per macroblock, half-pel motion compensation,
 * H.263 and MPEG quantisation (custom matrices), AC/DC prediction, resync markers (video packets).
 * Not supported: B-VOPs (skipped, no picture is produced), sprites / GMC, quarter-pel, interlace, OBMC,
 * data partitioning / RVLC, scalability, non 8-bit.
 */
#ifndef CATS_MPEG4V_H
#define CATS_MPEG4V_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* ---- tables defined by the standard (H.263 / ISO/IEC 14496-2) ---- */
static const uint8_t cats_m4v__mpeg4_DCtab_lum[13][2] =
{
    {3,3}, {3,2}, {2,2}, {2,3}, {1,3}, {1,4}, {1,5}, {1,6}, {1,7},
    {1,8}, {1,9}, {1,10}, {1,11},
};

static const uint8_t cats_m4v__mpeg4_DCtab_chrom[13][2] =
{
    {3,2}, {2,2}, {1,2}, {1,3}, {1,4}, {1,5}, {1,6}, {1,7}, {1,8},
    {1,9}, {1,10}, {1,11}, {1,12},
};

static const uint16_t cats_m4v__mpeg4_intra_vlc[103][2] = {
{ 0x2, 2 },
{ 0x6, 3 },{ 0xf, 4 },{ 0xd, 5 },{ 0xc, 5 },
{ 0x15, 6 },{ 0x13, 6 },{ 0x12, 6 },{ 0x17, 7 },
{ 0x1f, 8 },{ 0x1e, 8 },{ 0x1d, 8 },{ 0x25, 9 },
{ 0x24, 9 },{ 0x23, 9 },{ 0x21, 9 },{ 0x21, 10 },
{ 0x20, 10 },{ 0xf, 10 },{ 0xe, 10 },{ 0x7, 11 },
{ 0x6, 11 },{ 0x20, 11 },{ 0x21, 11 },{ 0x50, 12 },
{ 0x51, 12 },{ 0x52, 12 },{ 0xe, 4 },{ 0x14, 6 },
{ 0x16, 7 },{ 0x1c, 8 },{ 0x20, 9 },{ 0x1f, 9 },
{ 0xd, 10 },{ 0x22, 11 },{ 0x53, 12 },{ 0x55, 12 },
{ 0xb, 5 },{ 0x15, 7 },{ 0x1e, 9 },{ 0xc, 10 },
{ 0x56, 12 },{ 0x11, 6 },{ 0x1b, 8 },{ 0x1d, 9 },
{ 0xb, 10 },{ 0x10, 6 },{ 0x22, 9 },{ 0xa, 10 },
{ 0xd, 6 },{ 0x1c, 9 },{ 0x8, 10 },{ 0x12, 7 },
{ 0x1b, 9 },{ 0x54, 12 },{ 0x14, 7 },{ 0x1a, 9 },
{ 0x57, 12 },{ 0x19, 8 },{ 0x9, 10 },{ 0x18, 8 },
{ 0x23, 11 },{ 0x17, 8 },{ 0x19, 9 },{ 0x18, 9 },
{ 0x7, 10 },{ 0x58, 12 },{ 0x7, 4 },{ 0xc, 6 },
{ 0x16, 8 },{ 0x17, 9 },{ 0x6, 10 },{ 0x5, 11 },
{ 0x4, 11 },{ 0x59, 12 },{ 0xf, 6 },{ 0x16, 9 },
{ 0x5, 10 },{ 0xe, 6 },{ 0x4, 10 },{ 0x11, 7 },
{ 0x24, 11 },{ 0x10, 7 },{ 0x25, 11 },{ 0x13, 7 },
{ 0x5a, 12 },{ 0x15, 8 },{ 0x5b, 12 },{ 0x14, 8 },
{ 0x13, 8 },{ 0x1a, 8 },{ 0x15, 9 },{ 0x14, 9 },
{ 0x13, 9 },{ 0x12, 9 },{ 0x11, 9 },{ 0x26, 11 },
{ 0x27, 11 },{ 0x5c, 12 },{ 0x5d, 12 },{ 0x5e, 12 },
{ 0x5f, 12 },{ 0x3, 7 },
};

static const int8_t cats_m4v__mpeg4_intra_level[102] = {
  1,  2,  3,  4,  5,  6,  7,  8,
  9, 10, 11, 12, 13, 14, 15, 16,
 17, 18, 19, 20, 21, 22, 23, 24,
 25, 26, 27,  1,  2,  3,  4,  5,
  6,  7,  8,  9, 10,  1,  2,  3,
  4,  5,  1,  2,  3,  4,  1,  2,
  3,  1,  2,  3,  1,  2,  3,  1,
  2,  3,  1,  2,  1,  2,  1,  1,
  1,  1,  1,  1,  2,  3,  4,  5,
  6,  7,  8,  1,  2,  3,  1,  2,
  1,  2,  1,  2,  1,  2,  1,  2,
  1,  1,  1,  1,  1,  1,  1,  1,
  1,  1,  1,  1,  1,  1,
};

static const int8_t cats_m4v__mpeg4_intra_run[102] = {
  0,  0,  0,  0,  0,  0,  0,  0,
  0,  0,  0,  0,  0,  0,  0,  0,
  0,  0,  0,  0,  0,  0,  0,  0,
  0,  0,  0,  1,  1,  1,  1,  1,
  1,  1,  1,  1,  1,  2,  2,  2,
  2,  2,  3,  3,  3,  3,  4,  4,
  4,  5,  5,  5,  6,  6,  6,  7,
  7,  7,  8,  8,  9,  9, 10, 11,
 12, 13, 14,  0,  0,  0,  0,  0,
  0,  0,  0,  1,  1,  1,  2,  2,
  3,  3,  4,  4,  5,  5,  6,  6,
  7,  8,  9, 10, 11, 12, 13, 14,
 15, 16, 17, 18, 19, 20,
};

static const int16_t cats_m4v__mpeg4_default_intra_matrix[64] = {
  8, 17, 18, 19, 21, 23, 25, 27,
 17, 18, 19, 21, 23, 25, 27, 28,
 20, 21, 22, 23, 24, 26, 28, 30,
 21, 22, 23, 24, 26, 28, 30, 32,
 22, 23, 24, 26, 28, 30, 32, 35,
 23, 24, 26, 28, 30, 32, 35, 38,
 25, 26, 28, 30, 32, 35, 38, 41,
 27, 28, 30, 32, 35, 38, 41, 45,
};

static const int16_t cats_m4v__mpeg4_default_non_intra_matrix[64] = {
 16, 17, 18, 19, 20, 21, 22, 23,
 17, 18, 19, 20, 21, 22, 23, 24,
 18, 19, 20, 21, 22, 23, 24, 25,
 19, 20, 21, 22, 23, 24, 26, 27,
 20, 21, 22, 23, 25, 26, 27, 28,
 21, 22, 23, 24, 26, 27, 28, 30,
 22, 23, 24, 26, 27, 28, 30, 31,
 23, 24, 25, 27, 28, 30, 31, 33,
};

static const uint8_t cats_m4v__mpeg4_y_dc_scale_table[32]={
//  0  1  2  3  4  5  6  7  8  9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31
    0, 8, 8, 8, 8,10,12,14,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,34,36,38,40,42,44,46
};

static const uint8_t cats_m4v__mpeg4_c_dc_scale_table[32]={
//  0  1  2  3  4  5  6  7  8  9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31
    0, 8, 8, 8, 8, 9, 9,10,10,11,11,12,12,13,13,14,14,15,15,16,16,17,17,18,18,19,20,21,22,23,24,25
};

static const uint16_t cats_m4v__mpeg4_resync_prefix[8]={
    0x7F00, 0x7E00, 0x7C00, 0x7800, 0x7000, 0x6000, 0x4000, 0x0000
};

static const uint8_t cats_m4v__mpeg4_dc_threshold[8]={
    99, 13, 15, 17, 19, 21, 23, 0
};

static const uint8_t cats_m4v__h263_intra_MCBPC_code[9] = { 1, 1, 2, 3, 1, 1, 2, 3, 1 };

static const uint8_t cats_m4v__h263_intra_MCBPC_bits[9] = { 1, 3, 3, 3, 4, 6, 6, 6, 9 };

static const uint8_t cats_m4v__h263_inter_MCBPC_code[28] = {
    1,  3,  2,  5,
    3,  4,  3,  3,
    3,  7,  6,  5,
    4,  4,  3,  2,
    2,  5,  4,  5,
    1,  0,  0,  0,  /* Stuffing */
    2, 12, 14, 15,
};

static const uint8_t cats_m4v__h263_inter_MCBPC_bits[28] = {
     1,  4,  4,  6,  /* inter  */
     5,  8,  8,  7,  /* intra  */
     3,  7,  7,  9,  /* interQ */
     6,  9,  9,  9,  /* intraQ */
     3,  7,  7,  8,  /* inter4 */
     9,  0,  0,  0,  /* Stuffing */
    11, 13, 13, 13,  /* inter4Q */
};

static const uint8_t cats_m4v__h263_cbpy_tab[16][2] = {
    {  3, 4 }, { 5, 5 }, { 4, 5 }, { 9, 4 }, {  3, 5 }, { 7, 4 }, { 2, 6 },
    { 11, 4 }, { 2, 5 }, { 3, 6 }, { 5, 4 }, { 10, 4 }, { 4, 4 }, { 8, 4 },
    {  6, 4 }, { 3, 2 }
};

static const uint8_t cats_m4v__mvtab[33][2] = {
    {  1,  1 }, {  1,  2 }, {  1,  3 }, {  1,  4 }, {  3,  6 }, {  5,  7 },
    {  4,  7 }, {  3,  7 }, { 11,  9 }, { 10,  9 }, {  9,  9 }, { 17, 10 },
    { 16, 10 }, { 15, 10 }, { 14, 10 }, { 13, 10 }, { 12, 10 }, { 11, 10 },
    { 10, 10 }, {  9, 10 }, {  8, 10 }, {  7, 10 }, {  6, 10 }, {  5, 10 },
    {  4, 10 }, {  7, 11 }, {  6, 11 }, {  5, 11 }, {  4, 11 }, {  3, 11 },
    {  2, 11 }, {  3, 12 }, {  2, 12 }
};

static const uint16_t cats_m4v__inter_vlc[103][2] = {
    {  0x2,  2 }, {  0xf,  4 }, { 0x15,  6 }, { 0x17,  7 },
    { 0x1f,  8 }, { 0x25,  9 }, { 0x24,  9 }, { 0x21, 10 },
    { 0x20, 10 }, {  0x7, 11 }, {  0x6, 11 }, { 0x20, 11 },
    {  0x6,  3 }, { 0x14,  6 }, { 0x1e,  8 }, {  0xf, 10 },
    { 0x21, 11 }, { 0x50, 12 }, {  0xe,  4 }, { 0x1d,  8 },
    {  0xe, 10 }, { 0x51, 12 }, {  0xd,  5 }, { 0x23,  9 },
    {  0xd, 10 }, {  0xc,  5 }, { 0x22,  9 }, { 0x52, 12 },
    {  0xb,  5 }, {  0xc, 10 }, { 0x53, 12 }, { 0x13,  6 },
    {  0xb, 10 }, { 0x54, 12 }, { 0x12,  6 }, {  0xa, 10 },
    { 0x11,  6 }, {  0x9, 10 }, { 0x10,  6 }, {  0x8, 10 },
    { 0x16,  7 }, { 0x55, 12 }, { 0x15,  7 }, { 0x14,  7 },
    { 0x1c,  8 }, { 0x1b,  8 }, { 0x21,  9 }, { 0x20,  9 },
    { 0x1f,  9 }, { 0x1e,  9 }, { 0x1d,  9 }, { 0x1c,  9 },
    { 0x1b,  9 }, { 0x1a,  9 }, { 0x22, 11 }, { 0x23, 11 },
    { 0x56, 12 }, { 0x57, 12 }, {  0x7,  4 }, { 0x19,  9 },
    {  0x5, 11 }, {  0xf,  6 }, {  0x4, 11 }, {  0xe,  6 },
    {  0xd,  6 }, {  0xc,  6 }, { 0x13,  7 }, { 0x12,  7 },
    { 0x11,  7 }, { 0x10,  7 }, { 0x1a,  8 }, { 0x19,  8 },
    { 0x18,  8 }, { 0x17,  8 }, { 0x16,  8 }, { 0x15,  8 },
    { 0x14,  8 }, { 0x13,  8 }, { 0x18,  9 }, { 0x17,  9 },
    { 0x16,  9 }, { 0x15,  9 }, { 0x14,  9 }, { 0x13,  9 },
    { 0x12,  9 }, { 0x11,  9 }, {  0x7, 10 }, {  0x6, 10 },
    {  0x5, 10 }, {  0x4, 10 }, { 0x24, 11 }, { 0x25, 11 },
    { 0x26, 11 }, { 0x27, 11 }, { 0x58, 12 }, { 0x59, 12 },
    { 0x5a, 12 }, { 0x5b, 12 }, { 0x5c, 12 }, { 0x5d, 12 },
    { 0x5e, 12 }, { 0x5f, 12 }, {  0x3,  7 },
};

static const int8_t cats_m4v__inter_level[102] = {
    1,  2,  3,  4, 5, 6, 7, 8,
    9, 10, 11, 12, 1, 2, 3, 4,
    5,  6,  1,  2, 3, 4, 1, 2,
    3,  1,  2,  3, 1, 2, 3, 1,
    2,  3,  1,  2, 1, 2, 1, 2,
    1,  2,  1,  1, 1, 1, 1, 1,
    1,  1,  1,  1, 1, 1, 1, 1,
    1,  1,  1,  2, 3, 1, 2, 1,
    1,  1,  1,  1, 1, 1, 1, 1,
    1,  1,  1,  1, 1, 1, 1, 1,
    1,  1,  1,  1, 1, 1, 1, 1,
    1,  1,  1,  1, 1, 1, 1, 1,
    1,  1,  1,  1, 1, 1,
};

static const int8_t cats_m4v__inter_run[102] = {
    0,   0,  0,  0,  0,  0,  0,  0,
    0,   0,  0,  0,  1,  1,  1,  1,
    1,   1,  2,  2,  2,  2,  3,  3,
    3,   4,  4,  4,  5,  5,  5,  6,
    6,   6,  7,  7,  8,  8,  9,  9,
    10, 10, 11, 12, 13, 14, 15, 16,
    17, 18, 19, 20, 21, 22, 23, 24,
    25, 26,  0,  0,  0,  1,  1,  2,
    3,   4,  5,  6,  7,  8,  9, 10,
    11, 12, 13, 14, 15, 16, 17, 18,
    19, 20, 21, 22, 23, 24, 25, 26,
    27, 28, 29, 30, 31, 32, 33, 34,
    35, 36, 37, 38, 39, 40,
};

static const uint8_t cats_m4v__alt_hscan[64] = {
     0,  1,  2,  3,  8,  9, 16, 17,
    10, 11,  4,  5,  6,  7, 15, 14,
    13, 12, 19, 18, 24, 25, 32, 33,
    26, 27, 20, 21, 22, 23, 28, 29,
    30, 31, 34, 35, 40, 41, 48, 49,
    42, 43, 36, 37, 38, 39, 44, 45,
    46, 47, 50, 51, 56, 57, 58, 59,
    52, 53, 54, 55, 60, 61, 62, 63,
};

static const uint8_t cats_m4v__alt_vscan[64] = {
     0,  8, 16, 24,  1,  9,  2, 10,
    17, 25, 32, 40, 48, 56, 57, 49,
    41, 33, 26, 18,  3, 11,  4, 12,
    19, 27, 34, 42, 50, 58, 35, 43,
    51, 59, 20, 28,  5, 13,  6, 14,
    21, 29, 36, 44, 52, 60, 37, 45,
    53, 61, 22, 30,  7, 15, 23, 31,
    38, 46, 54, 62, 39, 47, 55, 63,
};

static const uint8_t cats_m4v__zigzag[64] = {
    0,   1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

/* ---- IDCT: separable, 13-bit fixed point, 2 guard bits between the passes (accurate to IEEE 1180) ---- */
static inline uint8_t cats_m4v__clip8(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* out[x] = sum_u c(u)/2 * cos((2x+1)u*pi/16) * in[u], x = 0..3 (x = 4..7 follow from the symmetry), scaled by 2^13 */
static const int cats_m4v__idct_m[4][8] = {
  {2896, 4017, 3784, 3406, 2896, 2276, 1567, 799},
  {2896, 3406, 1567, -799, -2896, -4017, -3784, -2276},
  {2896, 2276, -1567, -4017, -2896, 799, 3784, 3406},
  {2896, 799, -3784, -2276, 2896, 3406, -1567, -4017}
};

static void cats_m4v__idct(const int16_t *blk, int *out)
{
  int t[64];
  for (int r = 0; r < 8; ++r) {
    const int16_t *in = blk + r * 8;
    int *o = t + r * 8;
    if (!(in[1] | in[2] | in[3] | in[4] | in[5] | in[6] | in[7])) {
      int v = (in[0] * 2896 + (1 << 10)) >> 11;
      for (int x = 0; x < 8; ++x) o[x] = v;
      continue;
    }
    for (int x = 0; x < 4; ++x) {
      const int *m = cats_m4v__idct_m[x];
      int e = in[0] * m[0] + in[2] * m[2] + in[4] * m[4] + in[6] * m[6];
      int od = in[1] * m[1] + in[3] * m[3] + in[5] * m[5] + in[7] * m[7];
      o[x] = (e + od + (1 << 10)) >> 11;
      o[7 - x] = (e - od + (1 << 10)) >> 11;
    }
  }
  for (int c = 0; c < 8; ++c) {
    for (int x = 0; x < 4; ++x) {
      const int *m = cats_m4v__idct_m[x];
      int64_t e = (int64_t)t[c] * m[0] + (int64_t)t[16 + c] * m[2] + (int64_t)t[32 + c] * m[4] + (int64_t)t[48 + c] * m[6];
      int64_t od = (int64_t)t[8 + c] * m[1] + (int64_t)t[24 + c] * m[3] + (int64_t)t[40 + c] * m[5] + (int64_t)t[56 + c] * m[7];
      out[x * 8 + c] = (int)((e + od + (1 << 14)) >> 15);
      out[(7 - x) * 8 + c] = (int)((e - od + (1 << 14)) >> 15);
    }
  }
}
static void cats_m4v__idct_put(uint8_t *dst, int stride, const int16_t *blk)
{
  int o[64];
  cats_m4v__idct(blk, o);
  for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) dst[y * stride + x] = cats_m4v__clip8(o[y * 8 + x]);
}
static void cats_m4v__idct_add(uint8_t *dst, int stride, const int16_t *blk)
{
  int o[64];
  cats_m4v__idct(blk, o);
  for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) dst[y * stride + x] = cats_m4v__clip8(dst[y * stride + x] + o[y * 8 + x]);
}

/* ---- bit reader (MSB first) ---- */
typedef struct { const uint8_t *p; size_t nbits, pos; int err; } cats_m4v__br;

static inline unsigned cats_m4v__peek(const cats_m4v__br *b, int n)
{
  if (!n) return 0;
  uint64_t v = 0;
  size_t by = b->pos >> 3, nb = (b->nbits + 7) >> 3;
  for (int k = 0; k < 5; ++k) v = (v << 8) | (by + (size_t)k < nb ? b->p[by + k] : 0);
  v >>= 40 - (b->pos & 7) - (unsigned)n;
  return (unsigned)(v & (((uint64_t)1 << n) - 1));
}
static inline unsigned cats_m4v__get(cats_m4v__br *b, int n)
{
  unsigned v = cats_m4v__peek(b, n);
  b->pos += (size_t)n;
  if (b->pos > b->nbits) b->err = 1;
  return v;
}
static inline void cats_m4v__skip(cats_m4v__br *b, int n) { b->pos += (size_t)n; if (b->pos > b->nbits) b->err = 1; }
static inline void cats_m4v__align(cats_m4v__br *b) { b->pos = (b->pos + 7) & ~(size_t)7; }
static inline size_t cats_m4v__left(const cats_m4v__br *b) { return b->pos < b->nbits ? b->nbits - b->pos : 0; }

/* n-bit value, two's-complement-like "xbits" code of the intra DC differential */
static inline int cats_m4v__xbits(cats_m4v__br *b, int n)
{
  unsigned v = cats_m4v__get(b, n);
  return (v >> (n - 1)) ? (int)v : (int)v - ((1 << n) - 1);
}

/* ---- VLC: 13-bit lookup, codes are MSB first ---- */
typedef struct { uint8_t sym[8192]; uint8_t len[8192]; } cats_m4v__vlc;

static void cats_m4v__vlc_build(cats_m4v__vlc *t, int n, const void *tab, int stride, int wide)
{
  memset(t->len, 0, sizeof t->len);
  for (int i = 0; i < n; ++i) {
    unsigned code, len;
    if (wide) { const uint16_t *e = (const uint16_t *)tab + (size_t)i * stride; code = e[0]; len = e[1]; }
    else { const uint8_t *e = (const uint8_t *)tab + (size_t)i * stride; code = e[0]; len = e[1]; }
    if (!len || len > 13) continue;
    unsigned base = code << (13 - len), cnt = 1u << (13 - len);
    for (unsigned k = 0; k < cnt; ++k) { t->sym[base + k] = (uint8_t)i; t->len[base + k] = (uint8_t)len; }
  }
}
/* tables whose code and length live in separate arrays (MCBPC) */
static void cats_m4v__vlc_build2(cats_m4v__vlc *t, int n, const uint8_t *codes, const uint8_t *bits)
{
  memset(t->len, 0, sizeof t->len);
  for (int i = 0; i < n; ++i) {
    unsigned len = bits[i], code = codes[i];
    if (!len) continue;
    unsigned base = code << (13 - len), cnt = 1u << (13 - len);
    for (unsigned k = 0; k < cnt; ++k) { t->sym[base + k] = (uint8_t)i; t->len[base + k] = (uint8_t)len; }
  }
}
static inline int cats_m4v__vget(cats_m4v__br *b, const cats_m4v__vlc *t)
{
  unsigned pk = cats_m4v__peek(b, 13), l = t->len[pk];
  if (!l) { b->err = 1; return -1; }
  cats_m4v__skip(b, (int)l);
  return t->sym[pk];
}

/* ---- decoder state ---- */
typedef struct cats_m4v {
  unsigned w, h, mbw, mbh, mbn;
  int have_vol;
  /* VOL */
  int ver_id, time_res, time_bits, quant_prec, mpeg_quant, resync_marker;
  int cplx_i, cplx_p, cplx_b;
  uint8_t intra_m[64], inter_m[64];
  /* VOP */
  int pict_type, no_rounding, f_code, qscale, intra_dc_thr;
  /* pictures */
  int ys, cs;
  uint8_t *fr[3][3];
  int ref_i, old_i, free_i, tgt, show_i, have;
  int decode_b;                  /* opt-in: decode B-VOPs (display order is the caller's business) */
  int b_code, time_base, last_time_base, last_non_b_time, pp_time, pb_time;
  uint8_t *skipt, *is4;          /* per macroblock of the newest reference: not coded / 4 vectors */
  int lastmv[2][2];
  /* per frame prediction state */
  int sY, sC;
  int16_t *dcY, *acY, *dcC[2], *acC[2], *mv;
  int8_t *qtab;
  int *pkt;                      /* per macroblock: video packet number (-1: not decoded yet) */
  /* macroblock state */
  cats_m4v__br gb;
  int mb_x, mb_y, cur_pkt, ac_pred, use_dc_vlc, y_dc_scale, c_dc_scale;
  cats_m4v__vlc v_intra, v_inter, v_dcl, v_dcc, v_mcbpc_i, v_mcbpc_p, v_cbpy, v_mv;
  int vlc_ok;
} cats_m4v;

static inline void cats_m4v_free(cats_m4v *d)
{
  if (!d) return;
  for (int i = 0; i < 3; ++i) for (int c = 0; c < 3; ++c) free(d->fr[i][c]);
  free(d->skipt); free(d->is4);
  free(d->dcY); free(d->acY); free(d->dcC[0]); free(d->dcC[1]); free(d->acC[0]); free(d->acC[1]); free(d->mv); free(d->qtab); free(d->pkt);
  free(d);
}

static int cats_m4v__alloc(cats_m4v *d)
{
  d->mbw = (d->w + 15) >> 4;
  d->mbh = (d->h + 15) >> 4;
  d->mbn = d->mbw * d->mbh;
  d->ys = (int)d->mbw * 16;
  d->cs = (int)d->mbw * 8;
  d->ref_i = 0; d->old_i = 1; d->free_i = 2; d->show_i = 0;
  d->skipt = (uint8_t *)calloc(d->mbn, 1);
  d->is4 = (uint8_t *)calloc(d->mbn, 1);
  if (!d->skipt || !d->is4) return -1;
  for (int i = 0; i < 3; ++i) {
    d->fr[i][0] = (uint8_t *)calloc((size_t)d->ys * d->mbh * 16, 1);
    d->fr[i][1] = (uint8_t *)calloc((size_t)d->cs * d->mbh * 8, 1);
    d->fr[i][2] = (uint8_t *)calloc((size_t)d->cs * d->mbh * 8, 1);
    if (!d->fr[i][0] || !d->fr[i][1] || !d->fr[i][2]) return -1;
    memset(d->fr[i][0], 16, (size_t)d->ys * d->mbh * 16);
    memset(d->fr[i][1], 128, (size_t)d->cs * d->mbh * 8);
    memset(d->fr[i][2], 128, (size_t)d->cs * d->mbh * 8);
  }
  d->sY = (int)d->mbw * 2 + 2;
  d->sC = (int)d->mbw + 2;
  size_t ny = (size_t)d->sY * (d->mbh * 2 + 2), nc = (size_t)d->sC * (d->mbh + 2);
  d->dcY = (int16_t *)malloc(ny * sizeof(int16_t));
  d->acY = (int16_t *)malloc(ny * 16 * sizeof(int16_t));
  d->mv = (int16_t *)malloc(ny * 2 * sizeof(int16_t));
  for (int c = 0; c < 2; ++c) {
    d->dcC[c] = (int16_t *)malloc(nc * sizeof(int16_t));
    d->acC[c] = (int16_t *)malloc(nc * 16 * sizeof(int16_t));
    if (!d->dcC[c] || !d->acC[c]) return -1;
  }
  d->qtab = (int8_t *)calloc(d->mbn, 1);
  d->pkt = (int *)malloc(d->mbn * sizeof(int));
  if (!d->pkt || !d->dcY || !d->acY || !d->mv || !d->qtab) return -1;
  return 0;
}

static void cats_m4v__init_vlcs(cats_m4v *d)
{
  if (d->vlc_ok) return;
  cats_m4v__vlc_build(&d->v_intra, 103, cats_m4v__mpeg4_intra_vlc, 2, 1);
  cats_m4v__vlc_build(&d->v_inter, 103, cats_m4v__inter_vlc, 2, 1);
  cats_m4v__vlc_build(&d->v_dcl, 13, cats_m4v__mpeg4_DCtab_lum, 2, 0);
  cats_m4v__vlc_build(&d->v_dcc, 13, cats_m4v__mpeg4_DCtab_chrom, 2, 0);
  cats_m4v__vlc_build2(&d->v_mcbpc_i, 9, cats_m4v__h263_intra_MCBPC_code, cats_m4v__h263_intra_MCBPC_bits);
  cats_m4v__vlc_build2(&d->v_mcbpc_p, 28, cats_m4v__h263_inter_MCBPC_code, cats_m4v__h263_inter_MCBPC_bits);
  cats_m4v__vlc_build(&d->v_cbpy, 16, cats_m4v__h263_cbpy_tab, 2, 0);
  cats_m4v__vlc_build(&d->v_mv, 33, cats_m4v__mvtab, 2, 0);
  d->vlc_ok = 1;
}

/* ---- headers ---- */
static int cats_m4v__vol(cats_m4v *d, cats_m4v__br *b)
{
  int shape, verid = 1, bits;
  unsigned w, h;
  cats_m4v__skip(b, 1);                                  /* random accessible */
  cats_m4v__skip(b, 8);                                  /* object type */
  if (cats_m4v__get(b, 1)) { verid = (int)cats_m4v__get(b, 4); cats_m4v__skip(b, 3); }
  d->ver_id = verid;
  if (cats_m4v__get(b, 4) == 15) cats_m4v__skip(b, 16);  /* aspect ratio */
  if (cats_m4v__get(b, 1)) {                             /* vol control parameters */
    cats_m4v__skip(b, 3);                                /* chroma format, low delay */
    if (cats_m4v__get(b, 1)) cats_m4v__skip(b, 79);      /* vbv */
  }
  shape = (int)cats_m4v__get(b, 2);
  if (shape != 0) return -2;                             /* only rectangular */
  cats_m4v__skip(b, 1);
  d->time_res = (int)cats_m4v__get(b, 16);
  if (!d->time_res) return -1;
  cats_m4v__skip(b, 1);
  for (bits = 0; (1 << bits) < d->time_res; ++bits) {}   /* av_log2(res - 1) + 1 */
  d->time_bits = bits < 1 ? 1 : bits;
  if (cats_m4v__get(b, 1)) cats_m4v__skip(b, d->time_bits);   /* fixed vop rate */
  cats_m4v__skip(b, 1);
  w = cats_m4v__get(b, 13);
  cats_m4v__skip(b, 1);
  h = cats_m4v__get(b, 13);
  cats_m4v__skip(b, 1);
  if (!w || !h) return -1;
  if (cats_m4v__get(b, 1)) return -2;                    /* interlaced */
  if (!cats_m4v__get(b, 1)) return -2;                   /* OBMC */
  if (cats_m4v__get(b, verid == 1 ? 1 : 2)) return -2;   /* sprites */
  d->quant_prec = 5;
  if (cats_m4v__get(b, 1)) {                             /* not 8 bit */
    d->quant_prec = (int)cats_m4v__get(b, 4);
    if (cats_m4v__get(b, 4) != 8 || d->quant_prec != 5) return -2;
  }
  d->mpeg_quant = (int)cats_m4v__get(b, 1);
  if (d->mpeg_quant) {
    for (int i = 0; i < 64; ++i) { d->intra_m[i] = (uint8_t)cats_m4v__mpeg4_default_intra_matrix[i]; d->inter_m[i] = (uint8_t)cats_m4v__mpeg4_default_non_intra_matrix[i]; }
    for (int pass = 0; pass < 2; ++pass) {
      if (cats_m4v__get(b, 1)) {
        int last = 0, i;
        uint8_t *m = pass ? d->inter_m : d->intra_m;
        for (i = 0; i < 64; ++i) {
          int v = (int)cats_m4v__get(b, 8);
          if (v == 0) break;
          last = v;
          m[cats_m4v__zigzag[i]] = (uint8_t)v;
        }
        for (; i < 64; ++i) m[cats_m4v__zigzag[i]] = (uint8_t)last;
      }
    }
  }
  if (verid != 1 && cats_m4v__get(b, 1)) return -2;      /* quarter sample */
  d->cplx_i = d->cplx_p = d->cplx_b = 0;
  if (!cats_m4v__get(b, 1)) {                            /* complexity estimation */
    size_t pos = b->pos;
    unsigned method = cats_m4v__get(b, 2);
    if (method < 2) {
      if (!cats_m4v__get(b, 1)) { for (int i = 0; i < 6; ++i) d->cplx_i += 8 * (int)cats_m4v__get(b, 1); }
      if (!cats_m4v__get(b, 1)) {
        d->cplx_i += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_p += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_p += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_i += 8 * (int)cats_m4v__get(b, 1);
      }
      if (!cats_m4v__get(b, 1)) { b->pos = pos; d->cplx_i = d->cplx_p = d->cplx_b = 0; return -2; }
      if (!cats_m4v__get(b, 1)) {
        d->cplx_i += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_i += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_i += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_i += 4 * (int)cats_m4v__get(b, 1);
      }
      if (!cats_m4v__get(b, 1)) {
        d->cplx_p += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_p += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_b += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_p += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_p += 8 * (int)cats_m4v__get(b, 1);
        d->cplx_p += 8 * (int)cats_m4v__get(b, 1);
      }
      if (!cats_m4v__get(b, 1)) return -2;
      if (method == 1) { d->cplx_i += 8 * (int)cats_m4v__get(b, 1); d->cplx_p += 8 * (int)cats_m4v__get(b, 1); }
    } else return -2;
  }
  d->resync_marker = !cats_m4v__get(b, 1);
  if (cats_m4v__get(b, 1)) return -2;                    /* data partitioning */
  if (verid != 1) {
    if (cats_m4v__get(b, 1)) return -2;                  /* new pred */
    if (cats_m4v__get(b, 1)) return -2;                  /* reduced resolution */
  }
  if (cats_m4v__get(b, 1)) return -2;                    /* scalability */
  if (b->err) return -1;
  if (d->have_vol && (d->w != w || d->h != h)) return -2;
  if (!d->have_vol) {
    d->w = w;
    d->h = h;
    if (w > 4096 || h > 4096 || cats_m4v__alloc(d)) return -1;
    d->have_vol = 1;
  }
  return 0;
}

/* ---- macroblock helpers ---- */
static inline int cats_m4v__med(int a, int b, int c)
{
  int mx = a > b ? a : b, mn = a < b ? a : b;
  return c > mx ? mx : c < mn ? mn : c;
}
static inline void cats_m4v__setq(cats_m4v *d, int q) { d->qscale = q < 1 ? 1 : q > 31 ? 31 : q; d->y_dc_scale = cats_m4v__mpeg4_y_dc_scale_table[d->qscale]; d->c_dc_scale = cats_m4v__mpeg4_c_dc_scale_table[d->qscale]; }

static inline int16_t *cats_m4v__dcp(cats_m4v *d, int n, int *wrap)
{
  if (n < 4) { *wrap = d->sY; return d->dcY + (size_t)(2 * d->mb_y + 1 + (n >> 1)) * d->sY + 2 * d->mb_x + 1 + (n & 1); }
  *wrap = d->sC;
  return d->dcC[n - 4] + (size_t)(d->mb_y + 1) * d->sC + d->mb_x + 1;
}
static inline int16_t *cats_m4v__acp(cats_m4v *d, int n, int *wrap)
{
  if (n < 4) { *wrap = d->sY; return d->acY + ((size_t)(2 * d->mb_y + 1 + (n >> 1)) * d->sY + 2 * d->mb_x + 1 + (n & 1)) * 16; }
  *wrap = d->sC;
  return d->acC[n - 4] + ((size_t)(d->mb_y + 1) * d->sC + d->mb_x + 1) * 16;
}

/* A neighbouring block is usable for prediction when it lies inside the picture and belongs to the current video
 * packet. gx, gy: luma block grid (n < 4) or macroblock grid (chroma). */
static inline int cats_m4v__usable(const cats_m4v *d, int n, int gx, int gy)
{
  int mx = n < 4 ? gx >> 1 : gx, my = n < 4 ? gy >> 1 : gy;
  if (gx < 0 || gy < 0 || mx >= (int)d->mbw || my >= (int)d->mbh) return 0;
  return d->pkt[my * (int)d->mbw + mx] == d->cur_pkt;
}
static inline void cats_m4v__grid(const cats_m4v *d, int n, int *gx, int *gy)
{
  if (n < 4) { *gx = 2 * d->mb_x + (n & 1); *gy = 2 * d->mb_y + (n >> 1); }
  else { *gx = d->mb_x; *gy = d->mb_y; }
}

/* intra DC prediction: the gradient decides between the block above and the block to the left; unusable
 * neighbours and non-intra macroblocks count as 1024. Returns the unscaled DC; level: coded differential. */
static int cats_m4v__pred_dc(cats_m4v *d, int n, int level, int *dir)
{
  int wrap, v[3], pred, scale = n < 4 ? d->y_dc_scale : d->c_dc_scale, ret, gx, gy;
  static const int dx[3] = {-1, -1, 0}, dy[3] = {0, -1, -1};      /* left, up-left, up */
  int16_t *dc = cats_m4v__dcp(d, n, &wrap);
  cats_m4v__grid(d, n, &gx, &gy);
  for (int k = 0; k < 3; ++k) v[k] = cats_m4v__usable(d, n, gx + dx[k], gy + dy[k]) ? dc[dx[k] + dy[k] * wrap] : 1024;
  if (abs(v[0] - v[1]) < abs(v[1] - v[2])) { pred = v[2]; *dir = 1; }
  else { pred = v[0]; *dir = 0; }
  pred = (pred + (scale >> 1)) / scale;
  level += pred;
  ret = level;
  level *= scale;
  if (level & ~2047) level = level < 0 ? 0 : 2047;
  *dc = (int16_t)level;
  return ret;
}

/* AC prediction from the first column (dir 0, left block) or the first row (dir 1, upper block) of the neighbour,
 * rescaled when its quantiser differs. The own first row / column are stored for later neighbours. */
static void cats_m4v__pred_ac(cats_m4v *d, int16_t *block, int n, int dir)
{
  int wrap, gx, gy;
  int16_t *ac = cats_m4v__acp(d, n, &wrap);
  cats_m4v__grid(d, n, &gx, &gy);
  if (d->ac_pred) {
    int nx = dir ? gx : gx - 1, ny = dir ? gy - 1 : gy;
    if (cats_m4v__usable(d, n, nx, ny)) {
      const int16_t *na = ac - (dir ? 16 * wrap : 16);
      int nmx = n < 4 ? nx >> 1 : nx, nmy = n < 4 ? ny >> 1 : ny, q = d->qscale, nq = q;
      if (nmx != d->mb_x || nmy != d->mb_y) nq = d->qtab[nmy * (int)d->mbw + nmx];
      for (int i = 1; i < 8; ++i) {
        int v = dir ? na[8 + i] : na[i];
        if (nq != q) { v *= nq; v = (v > 0 ? v + (q >> 1) : v - (q >> 1)) / q; }
        block[dir ? i : i << 3] += (int16_t)v;
      }
    }
  }
  for (int i = 1; i < 8; ++i) ac[i] = block[i << 3];
  for (int i = 1; i < 8; ++i) ac[8 + i] = block[i];
}

static int cats_m4v__dc(cats_m4v *d, int n, int *dir)
{
  int code = cats_m4v__vget(&d->gb, n < 4 ? &d->v_dcl : &d->v_dcc), level;
  if (code < 0 || code > 9) return -1;
  if (code == 0) level = 0;
  else {
    level = cats_m4v__xbits(&d->gb, code);
    if (code > 8) cats_m4v__skip(&d->gb, 1);             /* marker */
  }
  return cats_m4v__pred_dc(d, n, level, dir);
}

/* run/level table helpers: entry i < last: not the last coefficient */
typedef struct { const int8_t *run, *level; int n, last; int8_t max_level[2][64], max_run[2][64]; } cats_m4v__rl;
static void cats_m4v__rl_init(cats_m4v__rl *r, const int8_t *run, const int8_t *level, int n, int last)
{
  memset(r->max_level, 0, sizeof r->max_level);
  memset(r->max_run, 0, sizeof r->max_run);
  r->run = run; r->level = level; r->n = n; r->last = last;
  for (int l = 0; l < 2; ++l) {
    int start = l ? last : 0, end = l ? n : last;
    for (int i = start; i < end; ++i) {
      int ru = run[i], lv = level[i];
      if (lv > r->max_level[l][ru]) r->max_level[l][ru] = (int8_t)lv;
      if (ru > r->max_run[l][lv]) r->max_run[l][lv] = (int8_t)ru;
    }
  }
}

/* one block; returns <0 on error */
static int cats_m4v__block(cats_m4v *d, int16_t *block, int n, int coded, int intra)
{
  cats_m4v__br *gb = &d->gb;
  const cats_m4v__vlc *vt;
  const cats_m4v__rl *rl;
  static cats_m4v__rl rl_intra, rl_inter;
  static int rl_ok;
  const uint8_t *scan;
  int i, dir = 0, qmul, qadd;
  if (!rl_ok) {
    cats_m4v__rl_init(&rl_intra, cats_m4v__mpeg4_intra_run, cats_m4v__mpeg4_intra_level, 102, 67);
    cats_m4v__rl_init(&rl_inter, cats_m4v__inter_run, cats_m4v__inter_level, 102, 58);
    rl_ok = 1;
  }
  if (intra) {
    if (d->use_dc_vlc) {
      int level = cats_m4v__dc(d, n, &dir);
      if (level < 0) return -1;
      block[0] = (int16_t)level;
      i = 0;
    } else {
      i = -1;
      cats_m4v__pred_dc(d, n, 0, &dir);
    }
    if (!coded) goto not_coded;
    vt = &d->v_intra;
    rl = &rl_intra;
    scan = d->ac_pred ? (dir == 0 ? cats_m4v__alt_vscan : cats_m4v__alt_hscan) : cats_m4v__zigzag;
    qmul = 1; qadd = 0;
  } else {
    if (!coded) return 0;
    i = -1;
    vt = &d->v_inter;
    rl = &rl_inter;
    scan = cats_m4v__zigzag;
    if (d->mpeg_quant) { qmul = 1; qadd = 0; }
    else { qmul = d->qscale << 1; qadd = (d->qscale - 1) | 1; }
  }
  for (;;) {
    int sym = cats_m4v__vget(gb, vt), run, level, last, sign;
    if (sym < 0 || gb->err) return -1;
    if (sym == rl->n) {                                  /* escape */
      if (!cats_m4v__get(gb, 1)) {                       /* first escape */
        int s2 = cats_m4v__vget(gb, vt);
        if (s2 < 0 || s2 == rl->n) return -1;
        run = rl->run[s2]; last = s2 >= rl->last;
        level = rl->level[s2] + rl->max_level[last][run];
        sign = (int)cats_m4v__get(gb, 1);
        level = sign ? -(level * qmul + qadd) : level * qmul + qadd;
      } else if (!cats_m4v__get(gb, 1)) {                /* second escape */
        int s2 = cats_m4v__vget(gb, vt);
        if (s2 < 0 || s2 == rl->n) return -1;
        last = s2 >= rl->last;
        level = rl->level[s2];
        run = rl->run[s2] + rl->max_run[last][level] + 1;
        sign = (int)cats_m4v__get(gb, 1);
        level = sign ? -(level * qmul + qadd) : level * qmul + qadd;
      } else {                                           /* third escape */
        last = (int)cats_m4v__get(gb, 1);
        run = (int)cats_m4v__get(gb, 6);
        cats_m4v__skip(gb, 1);
        level = (int)cats_m4v__get(gb, 12);
        if (level & 2048) level -= 4096;
        cats_m4v__skip(gb, 1);
        level = level > 0 ? level * qmul + qadd : level * qmul - qadd;
        if ((unsigned)(level + 2048) > 4095) level = level < 0 ? -2048 : 2047;
      }
    } else {
      run = rl->run[sym];
      level = rl->level[sym];
      last = sym >= rl->last;
      sign = (int)cats_m4v__get(gb, 1);
      level = sign ? -(level * qmul + qadd) : level * qmul + qadd;
    }
    i += run + 1;
    if (i > 63) return -1;
    block[scan[i]] = (int16_t)level;
    if (last) break;
    if (i == 63) return -1;
  }
not_coded:
  if (intra) {
    if (!d->use_dc_vlc) block[0] = (int16_t)cats_m4v__pred_dc(d, n, block[0], &dir);
    cats_m4v__pred_ac(d, block, n, dir);
  }
  return gb->err ? -1 : 0;
}

/* ---- dequantisation (intra: always, inter: only with MPEG quant matrices) ---- */
static void cats_m4v__deq_intra(cats_m4v *d, int16_t *blk, int n)
{
  int q = d->qscale;
  blk[0] = (int16_t)(blk[0] * (n < 4 ? d->y_dc_scale : d->c_dc_scale));
  if (!d->mpeg_quant) {
    int qmul = q << 1, qadd = (q - 1) | 1;
    for (int i = 1; i < 64; ++i) {
      int l = blk[i];
      if (l) blk[i] = (int16_t)(l < 0 ? l * qmul - qadd : l * qmul + qadd);
    }
  } else {
    for (int i = 1; i < 64; ++i) {
      int l = blk[i];
      if (l) {
        int a = l < 0 ? -l : l;
        a = (a * (q << 1) * d->intra_m[i]) >> 4;
        blk[i] = (int16_t)(l < 0 ? -a : a);
      }
    }
  }
}
static void cats_m4v__deq_inter_mpeg(cats_m4v *d, int16_t *blk)
{
  int q = d->qscale << 1, sum = -1;
  for (int i = 0; i < 64; ++i) {
    int l = blk[i];
    if (l) {
      int a = l < 0 ? -l : l;
      a = (((a << 1) + 1) * q * d->inter_m[i]) >> 5;
      l = l < 0 ? -a : a;
      blk[i] = (int16_t)l;
      sum += l;
    }
  }
  blk[63] ^= (int16_t)(sum & 1);
}

/* ---- motion compensation ---- */
/* block of bw x bh pixels from (x, y) in the reference with half-pel flags dxy (bit0 x, bit1 y); edges replicate */
static void cats_m4v__mc(const uint8_t *ref, int rs, int ew, int eh, uint8_t *dst, int ds, int x, int y, int dxy, int bw, int bh, int nr)
{
  uint8_t tmp[18 * 18];
  const uint8_t *src = ref + (ptrdiff_t)y * rs + x;
  int sstride = rs;
  if (x < 0 || y < 0 || x + bw + 1 > ew || y + bh + 1 > eh) {
    for (int j = 0; j < bh + 1; ++j) {
      int yy = y + j < 0 ? 0 : y + j >= eh ? eh - 1 : y + j;
      for (int i = 0; i < bw + 1; ++i) {
        int xx = x + i < 0 ? 0 : x + i >= ew ? ew - 1 : x + i;
        tmp[j * 18 + i] = ref[(ptrdiff_t)yy * rs + xx];
      }
    }
    src = tmp;
    sstride = 18;
  }
  for (int j = 0; j < bh; ++j, src += sstride, dst += ds) {
    for (int i = 0; i < bw; ++i) {
      int a = src[i];
      switch (dxy) {
      case 0: dst[i] = (uint8_t)a; break;
      case 1: dst[i] = (uint8_t)((a + src[i + 1] + 1 - nr) >> 1); break;
      case 2: dst[i] = (uint8_t)((a + src[i + sstride] + 1 - nr) >> 1); break;
      default: dst[i] = (uint8_t)((a + src[i + 1] + src[i + sstride] + src[i + sstride + 1] + 2 - nr) >> 2); break;
      }
    }
  }
}

static inline int cats_m4v__round_chroma(int x)
{
  static const uint8_t t[16] = {0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1};
  return t[x & 15] + (x >> 3);
}

/* ---- motion vectors ---- */
static int16_t *cats_m4v__mvp(cats_m4v *d, int blk)
{
  return d->mv + ((size_t)(2 * d->mb_y + 1 + (blk >> 1)) * d->sY + 2 * d->mb_x + 1 + (blk & 1)) * 2;
}

/* Motion vector predictor: median of the vectors of the left, upper and upper-right neighbouring blocks. A
 * neighbour outside the picture or in another video packet counts as (0,0); when only one neighbour is usable
 * its vector is taken as is. */
static void cats_m4v__pred_mv(cats_m4v *d, int blk, int *px, int *py)
{
  int gx = 2 * d->mb_x + (blk & 1), gy = 2 * d->mb_y + (blk >> 1);
  int cx[3] = {gx - 1, gx, blk == 0 ? gx + 2 : blk == 3 ? gx - 1 : gx + 1};
  int cy[3] = {gy, gy - 1, gy - 1};
  int vx[3], vy[3], nu = 0, last = 0;
  for (int k = 0; k < 3; ++k) {
    int mx = cx[k] >> 1, my = cy[k] >> 1;
    int inside = cx[k] >= 0 && cy[k] >= 0 && cx[k] < 2 * (int)d->mbw && my < (int)d->mbh;
    if (inside && d->pkt[my * (int)d->mbw + mx] == d->cur_pkt) {
      const int16_t *m = d->mv + ((size_t)(cy[k] + 1) * d->sY + cx[k] + 1) * 2;
      vx[k] = m[0]; vy[k] = m[1]; ++nu; last = k;
    } else vx[k] = vy[k] = 0;
  }
  if (nu == 1) { *px = vx[last]; *py = vy[last]; }
  else { *px = cats_m4v__med(vx[0], vx[1], vx[2]); *py = cats_m4v__med(vy[0], vy[1], vy[2]); }
}

static int cats_m4v__mvd(cats_m4v *d, int pred)
{
  cats_m4v__br *gb = &d->gb;
  int code = cats_m4v__vget(gb, &d->v_mv), sign, shift, val;
  if (code == 0) return pred;
  if (code < 0) return 0xffff;
  sign = (int)cats_m4v__get(gb, 1);
  shift = d->f_code - 1;
  val = code;
  if (shift) {
    val = (val - 1) << shift;
    val |= (int)cats_m4v__get(gb, shift);
    val++;
  }
  if (sign) val = -val;
  val += pred;
  {                                                       /* modulo decoding: sign_extend(val, 5 + f_code) */
    int bits = 5 + d->f_code;
    val = (int)((unsigned)val << (32 - bits)) >> (32 - bits);
  }
  return val;
}

/* ---- packets ---- */
static int cats_m4v__prefix(const cats_m4v *d)
{
  if (d->pict_type == 0) return 16;
  if (d->pict_type == 2) { int m = d->f_code > d->b_code ? d->f_code : d->b_code; return (m < 2 ? 2 : m) + 15; }
  return d->f_code + 15;
}

static int cats_m4v__is_resync(cats_m4v *d)
{
  cats_m4v__br *gb = &d->gb;
  size_t bits = gb->pos;
  unsigned v = cats_m4v__peek(gb, 16);
  int pt = d->pict_type == 0 ? 1 : 2;                    /* resync marker length base: I = 1, P = 2 */
  while (v <= 0xFF) {
    if ((v >> (8 - pt)) != 1) break;
    cats_m4v__skip(gb, 8 + pt);
    bits += (size_t)(8 + pt);
    v = cats_m4v__peek(gb, 16);
  }
  if (bits + 8 >= gb->nbits) {
    v >>= 8;
    v |= 0x7Fu >> (7 - (bits & 7));
    if (v == 0x7F) return (int)d->mbn;
  } else if (v == cats_m4v__mpeg4_resync_prefix[bits & 7]) {
    cats_m4v__br save = *gb;
    int len, mb_num, nb = 0;
    while ((1u << nb) < d->mbn) ++nb;                    /* av_log2(mb_num - 1) + 1 */
    cats_m4v__skip(gb, 1);
    cats_m4v__align(gb);
    for (len = 0; len < 32; ++len) if (cats_m4v__get(gb, 1)) break;
    mb_num = (int)cats_m4v__get(gb, nb);
    if (!mb_num || mb_num > (int)d->mbn || gb->pos + 6 > gb->nbits) mb_num = -1;
    *gb = save;
    if (len >= cats_m4v__prefix(d)) return mb_num;
  }
  return 0;
}

static int cats_m4v__packet_header(cats_m4v *d)
{
  cats_m4v__br *gb = &d->gb;
  int nb = 0, len, mb_num, header_ext, qs;
  while ((1u << nb) < d->mbn) ++nb;
  if (gb->pos + 20 > gb->nbits) return -1;
  for (len = 0; len < 32; ++len) if (cats_m4v__get(gb, 1)) break;
  if (len != cats_m4v__prefix(d)) return -1;
  mb_num = (int)cats_m4v__get(gb, nb);
  if (mb_num >= (int)d->mbn) return -1;
  d->mb_x = mb_num % (int)d->mbw;
  d->mb_y = mb_num / (int)d->mbw;
  qs = (int)cats_m4v__get(gb, d->quant_prec);
  if (qs) cats_m4v__setq(d, qs);
  header_ext = (int)cats_m4v__get(gb, 1);
  if (header_ext) {
    while (cats_m4v__get(gb, 1)) {}
    cats_m4v__skip(gb, 1 + d->time_bits + 1 + 2);        /* marker, time increment, marker, vop coding type */
    cats_m4v__skip(gb, 3);                               /* intra dc vlc threshold */
    if (d->pict_type != 0) cats_m4v__skip(gb, 3);        /* f_code */
    if (d->pict_type == 2) cats_m4v__skip(gb, 3);        /* b_code */
  }
  return gb->err ? -1 : 0;
}

/* ---- one macroblock ---- */
/* motion compensated prediction of the macroblock at (mb_x, mb_y) from picture buffer `ref` into dy/du/dv */
static void cats_m4v__predict(cats_m4v *d, int ref, int (*mvs)[2], int mv4, uint8_t *dy, uint8_t *du, uint8_t *dv, int ys, int cs, int nr)
{
  const uint8_t *ry = d->fr[ref][0], *ru = d->fr[ref][1], *rv = d->fr[ref][2];
  int ew = d->ys, eh = (int)d->mbh * 16, cw = d->cs, ch = (int)d->mbh * 8;
  if (!mv4) {
    int x = d->mb_x * 16 + (mvs[0][0] >> 1), y = d->mb_y * 16 + (mvs[0][1] >> 1);
    int dxy = ((mvs[0][1] & 1) << 1) | (mvs[0][0] & 1);
    int uvd = dxy | (mvs[0][1] & 2) | ((mvs[0][0] & 2) >> 1);
    cats_m4v__mc(ry, d->ys, ew, eh, dy, ys, x, y, dxy, 16, 16, nr);
    cats_m4v__mc(ru, d->cs, cw, ch, du, cs, x >> 1, y >> 1, uvd, 8, 8, nr);
    cats_m4v__mc(rv, d->cs, cw, ch, dv, cs, x >> 1, y >> 1, uvd, 8, 8, nr);
  } else {
    int sx = 0, sy = 0, cx, cy, cdxy;
    for (int i = 0; i < 4; ++i) {
      int x = d->mb_x * 16 + (i & 1) * 8 + (mvs[i][0] >> 1), y = d->mb_y * 16 + (i >> 1) * 8 + (mvs[i][1] >> 1);
      cats_m4v__mc(ry, d->ys, ew, eh, dy + (i >> 1) * 8 * ys + (i & 1) * 8, ys, x, y,
                   ((mvs[i][1] & 1) << 1) | (mvs[i][0] & 1), 8, 8, nr);
      sx += mvs[i][0]; sy += mvs[i][1];
    }
    sx = cats_m4v__round_chroma(sx);
    sy = cats_m4v__round_chroma(sy);
    cdxy = ((sy & 1) << 1) | (sx & 1);
    cx = d->mb_x * 8 + (sx >> 1);
    cy = d->mb_y * 8 + (sy >> 1);
    cats_m4v__mc(ru, d->cs, cw, ch, du, cs, cx, cy, cdxy, 8, 8, nr);
    cats_m4v__mc(rv, d->cs, cw, ch, dv, cs, cx, cy, cdxy, 8, 8, nr);
  }
}

static int cats_m4v__mb(cats_m4v *d)
{
  static const int8_t quant_tab[4] = {-1, -2, 1, 2};
  cats_m4v__br *gb = &d->gb;
  int16_t block[6][64];
  int cbpc, cbpy, cbp, dquant, intra = 0, mv4 = 0, i;
  int mx = 0, my = 0, mvs[4][2];
  uint8_t *dy = d->fr[d->tgt][0] + (size_t)d->mb_y * 16 * d->ys + d->mb_x * 16;
  uint8_t *du = d->fr[d->tgt][1] + (size_t)d->mb_y * 8 * d->cs + d->mb_x * 8;
  uint8_t *dv = d->fr[d->tgt][2] + (size_t)d->mb_y * 8 * d->cs + d->mb_x * 8;
  int coded_mask = 0, skipped = 0;
  memset(block, 0, sizeof block);
  memset(mvs, 0, sizeof mvs);
  if (d->pict_type == 1) {
    do {
      if (cats_m4v__get(gb, 1)) { skipped = 1; break; }
      cbpc = cats_m4v__vget(gb, &d->v_mcbpc_p);
      if (cbpc < 0) return -1;
    } while (cbpc == 20);
    if (!skipped) {
      dquant = cbpc & 8;
      intra = (cbpc & 4) != 0;
      if (!intra) {
        cbpy = cats_m4v__vget(gb, &d->v_cbpy);
        if (cbpy < 0) return -1;
        cbpy ^= 0x0F;
        cbp = (cbpc & 3) | (cbpy << 2);
        if (dquant) cats_m4v__setq(d, d->qscale + quant_tab[cats_m4v__get(gb, 2)]);
        if (!(cbpc & 16)) {
          int px, py;
          cats_m4v__pred_mv(d, 0, &px, &py);
          mx = cats_m4v__mvd(d, px);
          if (mx >= 0xffff) return -1;
          my = cats_m4v__mvd(d, py);
          if (my >= 0xffff) return -1;
          for (i = 0; i < 4; ++i) { mvs[i][0] = mx; mvs[i][1] = my; }
        } else {
          mv4 = 1;
          for (i = 0; i < 4; ++i) {
            int px, py, ax, ay;
            int16_t *mot = cats_m4v__mvp(d, i);
            cats_m4v__pred_mv(d, i, &px, &py);
            ax = cats_m4v__mvd(d, px);
            if (ax >= 0xffff) return -1;
            ay = cats_m4v__mvd(d, py);
            if (ay >= 0xffff) return -1;
            mvs[i][0] = ax; mvs[i][1] = ay;
            mot[0] = (int16_t)ax; mot[1] = (int16_t)ay;
          }
        }
      }
    }
  } else {
    do {
      cbpc = cats_m4v__vget(gb, &d->v_mcbpc_i);
      if (cbpc < 0) return -1;
    } while (cbpc == 8);
    dquant = cbpc & 4;
    intra = 1;
  }
  if (intra) {
    d->ac_pred = (int)cats_m4v__get(gb, 1);
    cbpy = cats_m4v__vget(gb, &d->v_cbpy);
    if (cbpy < 0) return -1;
    cbp = (cbpc & 3) | (cbpy << 2);
    d->use_dc_vlc = d->qscale < d->intra_dc_thr;
    if (dquant) cats_m4v__setq(d, d->qscale + quant_tab[cats_m4v__get(gb, 2)]);
    for (i = 0; i < 6; ++i) {
      if (cats_m4v__block(d, block[i], i, cbp & 32, 1) < 0) return -1;
      cbp += cbp;
    }
    for (i = 0; i < 6; ++i) cats_m4v__deq_intra(d, block[i], i);
    for (i = 0; i < 4; ++i) cats_m4v__idct_put(dy + (i >> 1) * 8 * d->ys + (i & 1) * 8, d->ys, block[i]);
    cats_m4v__idct_put(du, d->cs, block[4]);
    cats_m4v__idct_put(dv, d->cs, block[5]);
  } else {
    if (!skipped) {
      for (i = 0; i < 6; ++i) {
        int coded = cbp & 32;
        if (cats_m4v__block(d, block[i], i, coded, 0) < 0) return -1;
        if (coded) coded_mask |= 1 << i;
        cbp += cbp;
      }
    }
    cats_m4v__predict(d, d->ref_i, mvs, mv4, dy, du, dv, d->ys, d->cs, d->no_rounding);
    for (i = 0; i < 6; ++i) {
      if (!(coded_mask & (1 << i))) continue;
      if (d->mpeg_quant) cats_m4v__deq_inter_mpeg(d, block[i]);
      if (i < 4) cats_m4v__idct_add(dy + (i >> 1) * 8 * d->ys + (i & 1) * 8, d->ys, block[i]);
      else cats_m4v__idct_add(i == 4 ? du : dv, d->cs, block[i]);
    }
  }
  /* motion vector bookkeeping (4MV vectors were stored while parsing) */
  if (!mv4) {
    for (i = 0; i < 4; ++i) {
      int16_t *mot = cats_m4v__mvp(d, i);
      mot[0] = (int16_t)(intra ? 0 : mvs[0][0]);
      mot[1] = (int16_t)(intra ? 0 : mvs[0][1]);
    }
  }
  d->qtab[d->mb_y * (int)d->mbw + d->mb_x] = (int8_t)d->qscale;
#ifdef CATS_M4V_TRACE
  fprintf(stderr, "mb %d,%d pt %d skip %d intra %d mv4 %d mv %d,%d %d,%d %d,%d %d,%d nr %d q %d\n", d->mb_x, d->mb_y, d->pict_type, skipped, intra, mv4, mvs[0][0], mvs[0][1], mvs[1][0], mvs[1][1], mvs[2][0], mvs[2][1], mvs[3][0], mvs[3][1], d->no_rounding, d->qscale);
#endif
  d->skipt[d->mb_y * (int)d->mbw + d->mb_x] = (uint8_t)skipped;
  d->is4[d->mb_y * (int)d->mbw + d->mb_x] = (uint8_t)mv4;
  return 0;
}

/* B-VOP macroblock (progressive, no GMC / quarter-sample): forward / backward / interpolated / direct */
static int cats_m4v__mb_b(cats_m4v *d)
{
  cats_m4v__br *gb = &d->gb;
  int16_t block[6][64];
  int mbi = d->mb_y * (int)d->mbw + d->mb_x, mode = 3, cbp = 0, i, mv4 = 0, coded_mask = 0;
  int mvf[4][2] = {{0}}, mvb[4][2] = {{0}}, dmx = 0, dmy = 0;
  uint8_t *dy = d->fr[d->tgt][0] + (size_t)d->mb_y * 16 * d->ys + d->mb_x * 16;
  uint8_t *du = d->fr[d->tgt][1] + (size_t)d->mb_y * 8 * d->cs + d->mb_x * 8;
  uint8_t *dv = d->fr[d->tgt][2] + (size_t)d->mb_y * 8 * d->cs + d->mb_x * 8;
  memset(block, 0, sizeof block);
  if (d->mb_x == 0) memset(d->lastmv, 0, sizeof d->lastmv);
  if (d->skipt[mbi]) {
    mode = 3;                                            /* co-located macroblock of the next reference was skipped */
  } else if (cats_m4v__get(gb, 1)) {
    mode = 0;                                            /* direct, no vectors, no texture */
  } else {
    int modb2 = (int)cats_m4v__get(gb, 1);
    mode = 0;
    while (mode < 3 && !cats_m4v__get(gb, 1)) ++mode;    /* 1: direct, 01: interpolate, 001: backward, 0001: forward */
    if (mode == 3) cats_m4v__skip(gb, 1);
    if (gb->err) return -1;
    if (!modb2) cbp = (int)cats_m4v__get(gb, 6);
    if (mode != 0 && cbp && cats_m4v__get(gb, 1)) cats_m4v__setq(d, d->qscale + (int)cats_m4v__get(gb, 1) * 4 - 2);
    if (mode == 1 || mode == 3) {
      int save = d->f_code, mx, my;
      mx = cats_m4v__mvd(d, d->lastmv[0][0]);
      if (mx >= 0xffff) return -1;
      my = cats_m4v__mvd(d, d->lastmv[0][1]);
      if (my >= 0xffff) return -1;
      d->f_code = save;
      d->lastmv[0][0] = mx; d->lastmv[0][1] = my;
      for (i = 0; i < 4; ++i) { mvf[i][0] = mx; mvf[i][1] = my; }
    }
    if (mode == 1 || mode == 2) {
      int save = d->f_code, mx, my;
      d->f_code = d->b_code;
      mx = cats_m4v__mvd(d, d->lastmv[1][0]);
      my = mx >= 0xffff ? 0xffff : cats_m4v__mvd(d, d->lastmv[1][1]);
      d->f_code = save;
      if (mx >= 0xffff || my >= 0xffff) return -1;
      d->lastmv[1][0] = mx; d->lastmv[1][1] = my;
      for (i = 0; i < 4; ++i) { mvb[i][0] = mx; mvb[i][1] = my; }
    }
    if (mode == 0) {
      int save = d->f_code;
      d->f_code = 1;
      dmx = cats_m4v__mvd(d, 0);
      dmy = dmx >= 0xffff ? 0xffff : cats_m4v__mvd(d, 0);
      d->f_code = save;
      if (dmx >= 0xffff || dmy >= 0xffff) return -1;
    }
  }
  if (mode == 0) {
    int pp = d->pp_time > 0 ? d->pp_time : 1, pb = d->pb_time;
    mv4 = d->is4[mbi];
    for (i = 0; i < (mv4 ? 4 : 1); ++i) {
      const int16_t *m = cats_m4v__mvp(d, i);
      int cx = m[0], cy = m[1];
      mvf[i][0] = cx * pb / pp + dmx;
      mvb[i][0] = dmx ? mvf[i][0] - cx : cx * (pb - pp) / pp;
      mvf[i][1] = cy * pb / pp + dmy;
      mvb[i][1] = dmy ? mvf[i][1] - cy : cy * (pb - pp) / pp;
    }
    if (!mv4) for (i = 1; i < 4; ++i) { mvf[i][0] = mvf[0][0]; mvf[i][1] = mvf[0][1]; mvb[i][0] = mvb[0][0]; mvb[i][1] = mvb[0][1]; }
  }
  if (cbp) {
    for (i = 0; i < 6; ++i) {
      int coded = cbp & 32;
      if (cats_m4v__block(d, block[i], i, coded, 0) < 0) return -1;
      if (coded) coded_mask |= 1 << i;
      cbp += cbp;
    }
  }
  if (mode == 3) cats_m4v__predict(d, d->old_i, mvf, 0, dy, du, dv, d->ys, d->cs, 0);
  else if (mode == 2) cats_m4v__predict(d, d->ref_i, mvb, 0, dy, du, dv, d->ys, d->cs, 0);
  else {
    uint8_t ty[256], tu[64], tv[64];
    cats_m4v__predict(d, d->old_i, mvf, mv4, dy, du, dv, d->ys, d->cs, 0);
    cats_m4v__predict(d, d->ref_i, mvb, mv4, ty, tu, tv, 16, 8, 0);
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) dy[(size_t)y * d->ys + x] = (uint8_t)((dy[(size_t)y * d->ys + x] + ty[y * 16 + x] + 1) >> 1);
    for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
      du[(size_t)y * d->cs + x] = (uint8_t)((du[(size_t)y * d->cs + x] + tu[y * 8 + x] + 1) >> 1);
      dv[(size_t)y * d->cs + x] = (uint8_t)((dv[(size_t)y * d->cs + x] + tv[y * 8 + x] + 1) >> 1);
    }
  }
  for (i = 0; i < 6; ++i) {
    if (!(coded_mask & (1 << i))) continue;
    if (d->mpeg_quant) cats_m4v__deq_inter_mpeg(d, block[i]);
    if (i < 4) cats_m4v__idct_add(dy + (i >> 1) * 8 * d->ys + (i & 1) * 8, d->ys, block[i]);
    else cats_m4v__idct_add(i == 4 ? du : dv, d->cs, block[i]);
  }
  return 0;
}

static void cats_m4v__reset_frame(cats_m4v *d)
{
  size_t ny = (size_t)d->sY * (d->mbh * 2 + 2), nc = (size_t)d->sC * (d->mbh + 2);
  for (size_t i = 0; i < ny; ++i) d->dcY[i] = 1024;
  memset(d->acY, 0, ny * 16 * sizeof(int16_t));
  memset(d->mv, 0, ny * 2 * sizeof(int16_t));
  for (int c = 0; c < 2; ++c) {
    for (size_t i = 0; i < nc; ++i) d->dcC[c][i] = 1024;
    memset(d->acC[c], 0, nc * 16 * sizeof(int16_t));
  }
  memset(d->qtab, 0, d->mbn);
  for (size_t i = 0; i < d->mbn; ++i) d->pkt[i] = -1;
  d->cur_pkt = 0;
}

/* ---- picture ---- */
/* walk the start codes of a packet: VOL headers update the stream parameters, the first VOP is decoded */
static inline int cats_m4v_decode(cats_m4v *d, const uint8_t *buf, size_t n)
{
  size_t p = 0;
  if (!d || !buf) return -1;
  while (p + 4 <= n) {
    if (buf[p] || buf[p + 1] || buf[p + 2] != 1) { ++p; continue; }
    unsigned sc = buf[p + 3];
    size_t body = p + 4;
    if (sc >= 0x20 && sc <= 0x2F) {
      cats_m4v__br b;
      int r;
      b.p = buf + body; b.nbits = (n - body) * 8; b.pos = 0; b.err = 0;
      r = cats_m4v__vol(d, &b);
      if (r < 0) return r;
      p = body;
      continue;
    }
    if (sc != 0xB6) { p = body; continue; }
    /* VOP */
    {
      cats_m4v__br *gb = &d->gb;
      int coded, time_inc_ok;
      if (!d->have_vol) return -1;
      cats_m4v__init_vlcs(d);
      gb->p = buf + body; gb->nbits = (n - body) * 8; gb->pos = 0; gb->err = 0;
      d->pict_type = (int)cats_m4v__get(gb, 2);
      if (d->pict_type > 2 || (d->pict_type == 2 && !d->decode_b)) return 1;   /* S VOPs (and B unless enabled): no new picture */
      {
        int inc = 0, tinc;
        while (cats_m4v__get(gb, 1) && !gb->err) ++inc;
        cats_m4v__skip(gb, 1);
        tinc = (int)cats_m4v__get(gb, d->time_bits);
        cats_m4v__skip(gb, 1);
        if (d->pict_type != 2) {
          d->last_time_base = d->time_base;
          d->time_base += inc;
          d->pp_time = d->time_base * d->time_res + tinc - d->last_non_b_time;
          d->last_non_b_time = d->time_base * d->time_res + tinc;
        } else {
          int t = (d->last_time_base + inc) * d->time_res + tinc;
          d->pb_time = d->pp_time - (d->last_non_b_time - t);
        }
      }
      time_inc_ok = !gb->err;
      coded = (int)cats_m4v__get(gb, 1);
      if (!time_inc_ok || gb->err) return -1;
      if (!coded) {
        if (d->decode_b && d->have) {                     /* repeat of the previous picture keeps the reference order */
          int src = d->pict_type == 2 ? d->old_i : d->ref_i, t = d->pict_type == 2 ? d->free_i : d->free_i;
          memcpy(d->fr[t][0], d->fr[src][0], (size_t)d->ys * d->mbh * 16);
          memcpy(d->fr[t][1], d->fr[src][1], (size_t)d->cs * d->mbh * 8);
          memcpy(d->fr[t][2], d->fr[src][2], (size_t)d->cs * d->mbh * 8);
          if (d->pict_type != 2) {
            memset(d->skipt, 1, d->mbn); memset(d->is4, 0, d->mbn);
            memset(d->mv, 0, (size_t)d->sY * (d->mbh * 2 + 2) * 2 * sizeof(int16_t));
            d->free_i = d->old_i; d->old_i = d->ref_i; d->ref_i = t;
          }
          d->show_i = t;
          return 0;
        }
        return 1;
      }
      d->no_rounding = d->pict_type == 1 ? (int)cats_m4v__get(gb, 1) : 0;
      cats_m4v__skip(gb, d->cplx_i);
      if (d->pict_type == 1) cats_m4v__skip(gb, d->cplx_p);
      else if (d->pict_type == 2) cats_m4v__skip(gb, d->cplx_b);
      d->intra_dc_thr = cats_m4v__mpeg4_dc_threshold[cats_m4v__get(gb, 3)];
      cats_m4v__setq(d, (int)cats_m4v__get(gb, d->quant_prec));
      if (gb->err) return -1;
      if (d->pict_type != 0) {
        d->f_code = (int)cats_m4v__get(gb, 3);
        if (!d->f_code) return -1;
        if (d->pict_type == 2) {
          d->b_code = (int)cats_m4v__get(gb, 3);
          if (!d->b_code || gb->err) return -1;
        }
      } else d->f_code = 1;
      /* decode the macroblocks into the free picture buffer, starting from a copy of the reference */
      d->tgt = d->free_i;
      memcpy(d->fr[d->tgt][0], d->fr[d->ref_i][0], (size_t)d->ys * d->mbh * 16);
      memcpy(d->fr[d->tgt][1], d->fr[d->ref_i][1], (size_t)d->cs * d->mbh * 8);
      memcpy(d->fr[d->tgt][2], d->fr[d->ref_i][2], (size_t)d->cs * d->mbh * 8);
      if (d->pict_type != 2) cats_m4v__reset_frame(d);
      else { for (size_t i = 0; i < d->mbn; ++i) d->pkt[i] = -1; d->cur_pkt = 0; }
      d->mb_x = d->mb_y = 0;
      {
        int err = 0, mb = 0;
        while (mb < (int)d->mbn) {
          ++d->cur_pkt;
          memset(d->lastmv, 0, sizeof d->lastmv);
          cats_m4v__setq(d, d->qscale);
          mb = d->mb_y * (int)d->mbw + d->mb_x;
          for (; mb < (int)d->mbn; ++mb) {
            int next;
            d->mb_x = mb % (int)d->mbw;
            d->mb_y = mb / (int)d->mbw;
            d->pkt[mb] = d->cur_pkt;
            if ((d->pict_type == 2 ? cats_m4v__mb_b(d) : cats_m4v__mb(d)) < 0) { err = 1; break; }
            next = cats_m4v__is_resync(d);
            if (next && d->pict_type == 2 && gb->pos + 8 >= gb->nbits) next = 0;   /* B: skipped macroblocks take no bits */
            if (next) { ++mb; break; }
          }
          if (err || mb >= (int)d->mbn) break;
          /* next video packet */
          {
            int ok = 0;
            cats_m4v__skip(gb, 1);
            cats_m4v__align(gb);
            if (cats_m4v__peek(gb, 16) == 0 && cats_m4v__packet_header(d) >= 0) ok = 1;
            if (!ok) { err = 1; break; }
          }
        }
        if (d->pict_type != 2) {                         /* the (possibly partially) decoded picture is the new reference */
          d->free_i = d->old_i; d->old_i = d->ref_i; d->ref_i = d->tgt;
          d->show_i = d->ref_i;
        } else d->show_i = d->tgt;
        d->have = 1;
        return err ? -1 : 0;
      }
    }
  }
  return 1;
}

/* creates the decoder; the VOL header (esds / extradata) is parsed when given */
static inline cats_m4v *cats_m4v_new(const uint8_t *extra, size_t n)
{
  cats_m4v *d = (cats_m4v *)calloc(1, sizeof *d);
  if (!d) return NULL;
  d->qscale = 1;
  if (extra && n) {
    size_t p = 0;
    while (p + 4 <= n) {
      if (!extra[p] && !extra[p + 1] && extra[p + 2] == 1 && extra[p + 3] >= 0x20 && extra[p + 3] <= 0x2F) {
        cats_m4v__br b;
        b.p = extra + p + 4; b.nbits = (n - p - 4) * 8; b.pos = 0; b.err = 0;
        if (cats_m4v__vol(d, &b) < 0) { cats_m4v_free(d); return NULL; }
        break;
      }
      ++p;
    }
  }
  return d;
}

/* 1 when the packet holds an intra VOP */
static inline int cats_m4v_key(const uint8_t *p, size_t n)
{
  for (size_t i = 0; i + 5 <= n; ++i)
    if (!p[i] && !p[i + 1] && p[i + 2] == 1 && p[i + 3] == 0xB6) return (p[i + 4] >> 6) == 0;
  return 0;
}

static inline int cats_m4v_have(const cats_m4v *d) { return d && d->have; }

/* picture `which`: 0 = the one the last cats_m4v_decode() produced, 1 = the reference before the newest one,
 * 2 = the newest reference */
static inline void cats_m4v_rgba_which(const cats_m4v *d, int which, uint8_t *rgba)
{
  int idx = which == 1 ? d->old_i : which == 2 ? d->ref_i : d->show_i;
  const uint8_t *py0 = d->fr[idx][0], *pu0 = d->fr[idx][1], *pv0 = d->fr[idx][2];
  for (unsigned y = 0; y < d->h; ++y) {
    const uint8_t *py = py0 + (size_t)y * d->ys, *pu = pu0 + (size_t)(y >> 1) * d->cs, *pv = pv0 + (size_t)(y >> 1) * d->cs;
    uint8_t *o = rgba + (size_t)y * d->w * 4;
    for (unsigned x = 0; x < d->w; ++x) {
      int c = (py[x] - 16) * 298, u = pu[x >> 1] - 128, v = pv[x >> 1] - 128;
      o[0] = cats_m4v__clip8((c + 409 * v + 128) >> 8);
      o[1] = cats_m4v__clip8((c - 100 * u - 208 * v + 128) >> 8);
      o[2] = cats_m4v__clip8((c + 516 * u + 128) >> 8);
      o[3] = 255;
      o += 4;
    }
  }
}

static inline void cats_m4v_rgba(const cats_m4v *d, uint8_t *rgba) { cats_m4v_rgba_which(d, 0, rgba); }

#endif
