/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

/* cats_wmv2.h - Windows Media Video 8 (WMV2) decoder: I and P pictures with the MS-MPEG4 v5 tools (skip maps, per-macroblock
 * run/level tables, 8x4 / 4x8 adaptive block transforms, "mspel" interpolation, WMV2 IDCT). It builds on the Huffman and
 * run/level tables of cats_msmpeg4.h. Not supported: J pictures (the IntraX8 intra coder, flagged per picture).
 *
 *   cats_wmv2 *d = cats_wmv2_new(extradata, extradata_bytes, width, height);   // 4-byte extension header
 *   cats_wmv2_decode(d, packet, packet_bytes);                                  // 0 = ok, <0 = unusable
 *   cats_wmv2_rgba(d, rgba);                                                    // last picture, width*height*4
 *   cats_wmv2_free(d);
 */
#ifndef CATS_WMV2_H
#define CATS_WMV2_H

#include "cats_msmpeg4.h"

/* WMV2 tables extracted from the format's reference tables (inter CBP tables 2-4, WMV1 scans) */
static const uint32_t cats_w2_mbn2[256] = {
0x0000A7,14,0x01B2B8,18,0x01B28E,18,0x036575,19,0x006CAC,16,0x000A69,18,0x002934,20,0x00526B,21,0x006CA1,16,0x01B2B9,18,0x0029AD,20,0x029353,24,0x006CA7,16,0x006CAB,16,0x01B2BB,18,0x00029B,16,0x00D944,17,0x000A6A,18,0x0149A8,23,0x03651F,19,0x006CAF,16,0x000A4C,18,0x03651E,19,0x000A48,18,0x00299C,20,0x00299F,20,0x029352,24,0x0029AC,20,0x000296,16,0x00D946,17,0x000A68,18,0x000298,16,0x000527,17,0x00D94D,17,0x0014D7,19,0x036574,19,0x000A5C,18,0x01B299,18,0x00299D,20,0x00299E,20,0x000525,17,0x000A66,18,0x00A4D5,22,0x00149B,19,0x000295,16,0x006CAD,16,0x000A49,18,0x000521,17,0x006CAA,16,0x00D945,17,0x01B298,18,0x00052F,17,0x003654,15,0x006CA0,16,0x000532,17,0x000291,16,0x003652,15,0x000520,17,0x000A5D,18,0x000294,16,0x00009B,11,0x0006E2,12,0x000028,12,0x0001B0,10,0x000001,3,0x000010,8,0x00002F,6,0x00004C,10,0x00000D,4,0x000000,10,0x000006,9,0x000134,12,0x00000C,4,0x000007,10,0x000007,9,0x0006E1,12,0x00000E,5,0x0000DA,9,0x000022,9,0x000364,11,0x00000F,4,0x000006,10,0x00000F,9,0x000135,12,0x000014,5,0x0000DD,9,0x000004,9,0x000015,11,0x00001A,6,0x0001B3,10,0x000005,10,0x0006E3,12,0x00000C,5,0x0000B9,8,0x000004,8,0x0000DB,9,0x00000E,4,0x00000B,10,0x000023,9,0x0006CB,12,0x000005,6,0x0001B1,10,0x000001,10,0x0006E0,12,0x000011,5,0x0000DF,9,0x00000E,9,0x000373,11,0x000003,5,0x0000B8,8,0x000006,8,0x000175,9,0x000015,5,0x000174,9,0x000027,9,0x000372,11,0x000010,5,0x0000BB,8,0x000005,8,0x0000DE,9,0x00000F,5,0x000001,9,0x000012,8,0x000004,10,0x000002,3,0x000016,5,0x000009,4,0x000001,5};
static const uint32_t cats_w2_mbn3[256] = {
0x0002A1,10,0x005740,15,0x01A0BF,18,0x015D19,17,0x001514,13,0x00461E,15,0x015176,17,0x015177,17,0x0011AD,13,0x00682E,16,0x0682F9,20,0x03417D,19,0x001A36,14,0x002A2D,14,0x00D05E,17,0x006824,16,0x001515,13,0x00545C,15,0x0230E9,18,0x011AFA,17,0x0015D7,13,0x005747,15,0x008D79,16,0x006825,16,0x002BA2,14,0x00A8BA,16,0x0235F6,18,0x015D18,17,0x0011AE,13,0x00346F,15,0x008C3B,16,0x00346E,15,0x000D1A,13,0x00461F,15,0x0682F8,20,0x011875,17,0x002BA1,14,0x008D61,16,0x0235F7,18,0x0230E8,18,0x001513,13,0x008D7B,16,0x011AF4,17,0x011AF5,17,0x001185,13,0x0046BF,15,0x008D60,16,0x008D7C,16,0x001512,13,0x00461C,15,0x00AE8D,16,0x008D78,16,0x000D0E,13,0x003413,15,0x0046B1,15,0x003416,15,0x000AEA,12,0x002A2C,14,0x005741,15,0x002A2F,14,0x000158,9,0x0008D2,12,0x00054C,11,0x000686,12,0x000000,2,0x000069,8,0x00006B,8,0x00068C,12,0x000007,3,0x00015E,9,0x0002A3,10,0x000AE9,12,0x000006,3,0x000231,10,0x0002B8,10,0x001A08,14,0x000010,5,0x0001A9,10,0x000342,11,0x000A88,12,0x000004,4,0x0001A2,10,0x0002A4,10,0x001184,13,0x000012,5,0x000232,10,0x0002B2,10,0x000680,12,0x00001B,6,0x00046A,11,0x00068E,12,0x002359,14,0x000016,5,0x00015F,9,0x0002A0,10,0x00054D,11,0x000005,4,0x000233,10,0x0002B9,10,0x0015D6,13,0x000022,6,0x000468,11,0x000683,12,0x001A0A,14,0x000013,5,0x000236,10,0x0002BB,10,0x001186,13,0x000017,5,0x0001AB,10,0x0002A7,10,0x0008D3,12,0x000014,5,0x000237,10,0x000460,11,0x000D0F,13,0x000019,6,0x0001AA,10,0x0002B3,10,0x000681,12,0x000018,6,0x0001A8,10,0x0002A5,10,0x00068F,12,0x000007,4,0x000055,7,0x000047,7,0x0000AD,8};
static const uint32_t cats_w2_mbn4[256] = {
0x0000D4,8,0x0021C5,14,0x00F18A,16,0x00D5BC,16,0x000879,12,0x00354D,14,0x010E3F,17,0x010F54,17,0x000866,12,0x00356E,14,0x010F55,17,0x010E3E,17,0x0010CE,13,0x003C84,14,0x00D5BD,16,0x00F18B,16,0x000868,12,0x00438C,15,0x0087AB,16,0x00790B,15,0x000F10,12,0x00433D,15,0x006AD3,15,0x00790A,15,0x001AA7,13,0x0043D4,15,0x00871E,16,0x006ADF,15,0x000D7C,12,0x003C94,14,0x00438D,15,0x006AD2,15,0x0006BC,11,0x0021E9,14,0x006ADA,15,0x006A99,15,0x0010F7,13,0x004389,15,0x006ADB,15,0x0078C4,15,0x000D56,12,0x0035F7,14,0x00438E,15,0x006A98,15,0x000D52,12,0x003C95,14,0x004388,15,0x00433C,15,0x000D54,12,0x001E4B,13,0x003C63,14,0x003C83,14,0x000861,12,0x0021EB,14,0x00356C,14,0x0035F6,14,0x000863,12,0x00219F,14,0x003568,14,0x003C82,14,0x0001AE,9,0x0010C0,13,0x000F11,12,0x001AFA,13,0x000000,1,0x0000F0,8,0x0001AD,9,0x0010C1,13,0x00000A,4,0x0003C5,10,0x000789,11,0x001AB5,13,0x000009,4,0x000435,11,0x000793,11,0x001E40,13,0x00001D,5,0x0003CB,10,0x000878,12,0x001AAF,13,0x00000B,4,0x0003C7,10,0x000791,11,0x001AAB,13,0x00001F,5,0x000436,11,0x0006BF,11,0x000F19,12,0x00003D,6,0x000D51,12,0x0010C4,13,0x0021E8,14,0x000036,6,0x000437,11,0x0006AF,11,0x0010C5,13,0x00000C,4,0x000432,11,0x000794,11,0x001E30,13,0x000042,7,0x000870,12,0x000F24,12,0x001E43,13,0x000020,6,0x00043E,11,0x000795,11,0x001AAA,13,0x000037,6,0x0006AC,11,0x0006AE,11,0x0010F6,13,0x000034,6,0x00043A,11,0x000D50,12,0x001AAE,13,0x000039,6,0x00043F,11,0x00078D,11,0x0010D2,13,0x000038,6,0x00043B,11,0x0006BD,11,0x0010D3,13,0x000011,5,0x0001AC,9,0x0000F3,8,0x000439,11};
static const uint8_t cats_w2_scan[4][64] = {
0x00,0x08,0x01,0x02,0x09,0x10,0x18,0x11,0x0A,0x03,0x04,0x0B,0x12,0x19,0x20,0x28,0x30,0x38,0x29,0x21,0x1A,0x13,0x0C,0x05,0x06,0x0D,0x14,0x1B,0x22,0x31,0x39,0x3A,0x32,0x2A,0x23,0x1C,0x15,0x0E,0x07,0x0F,0x16,0x1D,0x24,0x2B,0x33,0x3B,0x3C,0x34,0x2C,0x25,0x1E,0x17,0x1F,0x26,0x2D,0x35,0x3D,0x3E,0x36,0x2E,0x27,0x2F,0x37,0x3F,0x00,0x08,0x01,0x02,0x09,0x10,0x18,0x11,0x0A,0x03,0x04,0x0B,0x12,0x19,0x20,0x28,0x21,0x30,0x1A,0x13,0x0C,0x05,0x06,0x0D,0x14,0x1B,0x22,0x29,0x38,0x31,0x39,0x2A,0x23,0x1C,0x15,0x0E,0x07,0x0F,0x16,0x1D,0x24,0x2B,0x32,0x3A,0x33,0x3B,0x2C,0x25,0x1E,0x17,0x1F,0x26,0x2D,0x34,0x3C,0x35,0x3D,0x2E,0x27,0x2F,0x36,0x3E,0x37,0x3F,0x00,0x01,0x08,0x02,0x03,0x09,0x10,0x18,0x11,0x0A,0x04,0x05,0x0B,0x12,0x19,0x20,0x28,0x30,0x21,0x1A,0x13,0x0C,0x06,0x07,0x0D,0x14,0x1B,0x22,0x29,0x38,0x31,0x39,0x2A,0x23,0x1C,0x15,0x0E,0x0F,0x16,0x1D,0x24,0x2B,0x32,0x3A,0x33,0x2C,0x25,0x1E,0x17,0x1F,0x26,0x2D,0x34,0x3B,0x3C,0x35,0x2E,0x27,0x2F,0x36,0x3D,0x3E,0x37,0x3F,0x00,0x08,0x10,0x01,0x18,0x20,0x28,0x09,0x02,0x03,0x0A,0x11,0x19,0x30,0x38,0x29,0x21,0x1A,0x12,0x0B,0x04,0x05,0x0C,0x13,0x1B,0x22,0x31,0x39,0x32,0x2A,0x23,0x1C,0x14,0x0D,0x06,0x07,0x0E,0x15,0x1D,0x24,0x2B,0x33,0x3A,0x3B,0x34,0x2C,0x25,0x1E,0x16,0x0F,0x17,0x1F,0x26,0x2D,0x3C,0x35,0x2E,0x27,0x2F,0x36,0x3D,0x3E,0x37,0x3F};

static const uint8_t cats_w2_scan_a[32] = {0x00, 0x01, 0x02, 0x08, 0x03, 0x09, 0x0A, 0x10, 0x04, 0x0B, 0x11, 0x18, 0x12, 0x0C, 0x05, 0x13,
                                           0x19, 0x0D, 0x14, 0x1A, 0x1B, 0x06, 0x15, 0x1C, 0x0E, 0x16, 0x1D, 0x07, 0x1E, 0x0F, 0x17, 0x1F};
static const uint8_t cats_w2_scan_b[32] = {0x00, 0x08, 0x01, 0x10, 0x09, 0x18, 0x11, 0x02, 0x20, 0x0A, 0x19, 0x28, 0x12, 0x30, 0x21, 0x1A,
                                           0x38, 0x29, 0x22, 0x03, 0x31, 0x39, 0x0B, 0x2A, 0x13, 0x32, 0x1B, 0x3A, 0x23, 0x2B, 0x33, 0x3B};
static const uint8_t cats_w2_ydc[32] = {0, 8, 8, 8, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18, 19, 19, 20, 20, 21, 21};
static const uint8_t cats_w2_cdc[32] = {0, 8, 8, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18, 19, 19, 20, 20, 21, 21, 22};

typedef struct {
  cats_msmp4 *b;
  cats_msv__vlc t_cbp[4];
  int mspel_bit, abt_flag, j_type_bit, tl_mv_flag, per_mb_rl_bit;      /* extension header */
  int mspel, per_mb_abt, abt_type, per_block_abt, per_mb_rl, cbp_idx, hshift;
  int esc3_ll, esc3_rl, first_pic;
  uint8_t *skip;
} cats_wmv2;

static void cats_wmv2_free(cats_wmv2 *w)
{
  if (!w) return;
  for (int i = 0; i < 4; ++i) free(w->t_cbp[i].n);
  cats_msmp4_free(w->b);
  free(w->skip);
  free(w);
}

static cats_wmv2 *cats_wmv2_new(const uint8_t *extra, unsigned extra_n, unsigned width, unsigned height)
{
  if (!extra || extra_n < 4) return NULL;
  cats_wmv2 *w = (cats_wmv2 *)calloc(1, sizeof *w);
  if (!w) return NULL;
  w->b = cats_msmp4_new_ver(width, height, 5);
  if (!w->b) { cats_wmv2_free(w); return NULL; }
  {
    cats_msv__br e = {extra, 32, 0};
    cats_msv__bits(&e, 5); cats_msv__bits(&e, 11);
    w->mspel_bit = (int)cats_msv__bit(&e);
    cats_msv__bit(&e);                                      /* loop filter (not applied) */
    w->abt_flag = (int)cats_msv__bit(&e);
    w->j_type_bit = (int)cats_msv__bit(&e);
    w->tl_mv_flag = (int)cats_msv__bit(&e);
    w->per_mb_rl_bit = (int)cats_msv__bit(&e);
    if (!cats_msv__bits(&e, 3)) { cats_wmv2_free(w); return NULL; }
  }
  w->skip = (uint8_t *)calloc((size_t)w->b->mbw * w->b->mbh, 1);
  if (!w->skip || cats_msv__vlc_build32(&w->t_cbp[0], cats_w2_mbn2, 128) || cats_msv__vlc_build32(&w->t_cbp[1], cats_w2_mbn3, 128) ||
      cats_msv__vlc_build32(&w->t_cbp[2], cats_w2_mbn4, 128) || cats_msv__vlc_build32(&w->t_cbp[3], cats_msv_mbn, 128)) {
    cats_wmv2_free(w);
    return NULL;
  }
  return w;
}

/* ---- WMV2 IDCT (2048*sqrt(2)*cos(k*pi/16) constants) ---- */
#define CATS_W2_W1 2841
#define CATS_W2_W2 2676
#define CATS_W2_W3 2408
#define CATS_W2_W5 1609
#define CATS_W2_W6 1108
#define CATS_W2_W7 565

static void cats_w2__idct_row(int16_t *b)
{
  int s1, s2, a0, a1, a2, a3, a4, a5, a6, a7;
  a1 = CATS_W2_W1 * b[1] + CATS_W2_W7 * b[7];
  a7 = CATS_W2_W7 * b[1] - CATS_W2_W1 * b[7];
  a5 = CATS_W2_W5 * b[5] + CATS_W2_W3 * b[3];
  a3 = CATS_W2_W3 * b[5] - CATS_W2_W5 * b[3];
  a2 = CATS_W2_W2 * b[2] + CATS_W2_W6 * b[6];
  a6 = CATS_W2_W6 * b[2] - CATS_W2_W2 * b[6];
  a0 = 2048 * b[0] + 2048 * b[4];
  a4 = 2048 * b[0] - 2048 * b[4];
  s1 = (181 * (a1 - a5 + a7 - a3) + 128) >> 8;
  s2 = (181 * (a1 - a5 - a7 + a3) + 128) >> 8;
  b[0] = (int16_t)((a0 + a2 + a1 + a5 + (1 << 7)) >> 8);
  b[1] = (int16_t)((a4 + a6 + s1 + (1 << 7)) >> 8);
  b[2] = (int16_t)((a4 - a6 + s2 + (1 << 7)) >> 8);
  b[3] = (int16_t)((a0 - a2 + a7 + a3 + (1 << 7)) >> 8);
  b[4] = (int16_t)((a0 - a2 - a7 - a3 + (1 << 7)) >> 8);
  b[5] = (int16_t)((a4 - a6 - s2 + (1 << 7)) >> 8);
  b[6] = (int16_t)((a4 + a6 - s1 + (1 << 7)) >> 8);
  b[7] = (int16_t)((a0 + a2 - a1 - a5 + (1 << 7)) >> 8);
}

static void cats_w2__idct_col(int16_t *b)
{
  int s1, s2, a0, a1, a2, a3, a4, a5, a6, a7;
  a1 = (CATS_W2_W1 * b[8 * 1] + CATS_W2_W7 * b[8 * 7] + 4) >> 3;
  a7 = (CATS_W2_W7 * b[8 * 1] - CATS_W2_W1 * b[8 * 7] + 4) >> 3;
  a5 = (CATS_W2_W5 * b[8 * 5] + CATS_W2_W3 * b[8 * 3] + 4) >> 3;
  a3 = (CATS_W2_W3 * b[8 * 5] - CATS_W2_W5 * b[8 * 3] + 4) >> 3;
  a2 = (CATS_W2_W2 * b[8 * 2] + CATS_W2_W6 * b[8 * 6] + 4) >> 3;
  a6 = (CATS_W2_W6 * b[8 * 2] - CATS_W2_W2 * b[8 * 6] + 4) >> 3;
  a0 = (2048 * b[8 * 0] + 2048 * b[8 * 4]) >> 3;
  a4 = (2048 * b[8 * 0] - 2048 * b[8 * 4]) >> 3;
  s1 = (181 * (a1 - a5 + a7 - a3) + 128) >> 8;
  s2 = (181 * (a1 - a5 - a7 + a3) + 128) >> 8;
  b[8 * 0] = (int16_t)((a0 + a2 + a1 + a5 + (1 << 13)) >> 14);
  b[8 * 1] = (int16_t)((a4 + a6 + s1 + (1 << 13)) >> 14);
  b[8 * 2] = (int16_t)((a4 - a6 + s2 + (1 << 13)) >> 14);
  b[8 * 3] = (int16_t)((a0 - a2 + a7 + a3 + (1 << 13)) >> 14);
  b[8 * 4] = (int16_t)((a0 - a2 - a7 - a3 + (1 << 13)) >> 14);
  b[8 * 5] = (int16_t)((a4 - a6 - s2 + (1 << 13)) >> 14);
  b[8 * 6] = (int16_t)((a4 + a6 - s1 + (1 << 13)) >> 14);
  b[8 * 7] = (int16_t)((a0 + a2 - a1 - a5 + (1 << 13)) >> 14);
}

static void cats_w2__idct(int16_t *blk)
{
  for (int i = 0; i < 64; i += 8) cats_w2__idct_row(blk + i);
  for (int i = 0; i < 8; ++i) cats_w2__idct_col(blk + i);
}

static void cats_w2__put(uint8_t *dst, unsigned stride, int16_t *blk)
{
  cats_w2__idct(blk);
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x) dst[(size_t)y * stride + x] = cats_msv__clip(blk[y * 8 + x]);
}

static void cats_w2__add(uint8_t *dst, unsigned stride, int16_t *blk)
{
  cats_w2__idct(blk);
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x) dst[(size_t)y * stride + x] = cats_msv__clip(dst[(size_t)y * stride + x] + blk[y * 8 + x]);
}

/* 8-point row transform of the simple IDCT (as cats_msv__idct) */
static void cats_w2__row8(int16_t *row)
{
  int a0, a1, a2, a3, b0, b1, b2, b3;
  if (!(row[1] | row[2] | row[3] | row[4] | row[5] | row[6] | row[7])) {
    int v = row[0] * 8;
    for (int k = 0; k < 8; ++k) row[k] = (int16_t)v;
    return;
  }
  a0 = CATS_MSV_W4 * row[0] + (1 << 10);
  a1 = a0; a2 = a0; a3 = a0;
  a0 += CATS_MSV_W2 * row[2]; a1 += CATS_MSV_W6 * row[2];
  a2 -= CATS_MSV_W6 * row[2]; a3 -= CATS_MSV_W2 * row[2];
  b0 = CATS_MSV_W1 * row[1] + CATS_MSV_W3 * row[3];
  b1 = CATS_MSV_W3 * row[1] - CATS_MSV_W7 * row[3];
  b2 = CATS_MSV_W5 * row[1] - CATS_MSV_W1 * row[3];
  b3 = CATS_MSV_W7 * row[1] - CATS_MSV_W5 * row[3];
  if (row[4] | row[5] | row[6] | row[7]) {
    a0 += CATS_MSV_W4 * row[4] + CATS_MSV_W6 * row[6];
    a1 += -CATS_MSV_W4 * row[4] - CATS_MSV_W2 * row[6];
    a2 += -CATS_MSV_W4 * row[4] + CATS_MSV_W2 * row[6];
    a3 += CATS_MSV_W4 * row[4] - CATS_MSV_W6 * row[6];
    b0 += CATS_MSV_W5 * row[5] + CATS_MSV_W7 * row[7];
    b1 += -CATS_MSV_W1 * row[5] - CATS_MSV_W5 * row[7];
    b2 += CATS_MSV_W7 * row[5] + CATS_MSV_W3 * row[7];
    b3 += CATS_MSV_W3 * row[5] - CATS_MSV_W1 * row[7];
  }
  row[0] = (int16_t)((a0 + b0) >> 11); row[7] = (int16_t)((a0 - b0) >> 11);
  row[1] = (int16_t)((a1 + b1) >> 11); row[6] = (int16_t)((a1 - b1) >> 11);
  row[2] = (int16_t)((a2 + b2) >> 11); row[5] = (int16_t)((a2 - b2) >> 11);
  row[3] = (int16_t)((a3 + b3) >> 11); row[4] = (int16_t)((a3 - b3) >> 11);
}

/* one column of the 8-point transform, added to dst */
static void cats_w2__col8_add(uint8_t *dst, unsigned stride, const int16_t *col)
{
  int a0, a1, a2, a3, b0, b1, b2, b3, o[8];
  a0 = CATS_MSV_W4 * (col[0] + ((1 << 19) / CATS_MSV_W4));
  a1 = a0; a2 = a0; a3 = a0;
  a0 += CATS_MSV_W2 * col[16]; a1 += CATS_MSV_W6 * col[16];
  a2 += -CATS_MSV_W6 * col[16]; a3 += -CATS_MSV_W2 * col[16];
  b0 = CATS_MSV_W1 * col[8] + CATS_MSV_W3 * col[24];
  b1 = CATS_MSV_W3 * col[8] - CATS_MSV_W7 * col[24];
  b2 = CATS_MSV_W5 * col[8] - CATS_MSV_W1 * col[24];
  b3 = CATS_MSV_W7 * col[8] - CATS_MSV_W5 * col[24];
  if (col[32]) { a0 += CATS_MSV_W4 * col[32]; a1 -= CATS_MSV_W4 * col[32]; a2 -= CATS_MSV_W4 * col[32]; a3 += CATS_MSV_W4 * col[32]; }
  if (col[40]) { b0 += CATS_MSV_W5 * col[40]; b1 -= CATS_MSV_W1 * col[40]; b2 += CATS_MSV_W7 * col[40]; b3 += CATS_MSV_W3 * col[40]; }
  if (col[48]) { a0 += CATS_MSV_W6 * col[48]; a1 -= CATS_MSV_W2 * col[48]; a2 += CATS_MSV_W2 * col[48]; a3 -= CATS_MSV_W6 * col[48]; }
  if (col[56]) { b0 += CATS_MSV_W7 * col[56]; b1 -= CATS_MSV_W5 * col[56]; b2 += CATS_MSV_W3 * col[56]; b3 -= CATS_MSV_W1 * col[56]; }
  o[0] = (a0 + b0) >> 20; o[1] = (a1 + b1) >> 20; o[2] = (a2 + b2) >> 20; o[3] = (a3 + b3) >> 20;
  o[4] = (a3 - b3) >> 20; o[5] = (a2 - b2) >> 20; o[6] = (a1 - b1) >> 20; o[7] = (a0 - b0) >> 20;
  for (int k = 0; k < 8; ++k) dst[(size_t)k * stride] = cats_msv__clip(dst[(size_t)k * stride] + o[k]);
}

#define CATS_W2_R1 21407      /* R_FIX(0.6532814824) = 0.6532814824 * sqrt(2) * 32768 + 0.5 */
#define CATS_W2_R2 8867
#define CATS_W2_R3 23170
#define CATS_W2_C1 3784       /* C_FIX(...) = x * sqrt(2) * 4096 + 0.5 */
#define CATS_W2_C2 1567
#define CATS_W2_C3 2896

static void cats_w2__row4(int16_t *row)
{
  int a0 = row[0], a1 = row[1], a2 = row[2], a3 = row[3];
  int c0 = (a0 + a2) * CATS_W2_R3 + (1 << 10), c2 = (a0 - a2) * CATS_W2_R3 + (1 << 10);
  int c1 = a1 * CATS_W2_R1 + a3 * CATS_W2_R2, c3 = a1 * CATS_W2_R2 - a3 * CATS_W2_R1;
  row[0] = (int16_t)((c0 + c1) >> 11); row[1] = (int16_t)((c2 + c3) >> 11);
  row[2] = (int16_t)((c2 - c3) >> 11); row[3] = (int16_t)((c0 - c1) >> 11);
}

static void cats_w2__col4_add(uint8_t *dst, unsigned stride, const int16_t *col)
{
  int a0 = col[0], a1 = col[8], a2 = col[16], a3 = col[24];
  int c0 = (a0 + a2) * CATS_W2_C3 + (1 << 16), c2 = (a0 - a2) * CATS_W2_C3 + (1 << 16);
  int c1 = a1 * CATS_W2_C1 + a3 * CATS_W2_C2, c3 = a1 * CATS_W2_C2 - a3 * CATS_W2_C1;
  dst[0] = cats_msv__clip(dst[0] + ((c0 + c1) >> 17));
  dst[stride] = cats_msv__clip(dst[stride] + ((c2 + c3) >> 17));
  dst[2 * stride] = cats_msv__clip(dst[2 * stride] + ((c2 - c3) >> 17));
  dst[3 * stride] = cats_msv__clip(dst[3 * stride] + ((c0 - c1) >> 17));
}

/* 8x4 transform: 4 rows of 8 coefficients -> 8 wide, 4 high */
static void cats_w2__add84(uint8_t *dst, unsigned stride, int16_t *blk)
{
  for (int i = 0; i < 4; ++i) cats_w2__row8(blk + i * 8);
  for (int i = 0; i < 8; ++i) cats_w2__col4_add(dst + i, stride, blk + i);
}

/* 4x8 transform: 8 rows of 4 coefficients -> 4 wide, 8 high */
static void cats_w2__add48(uint8_t *dst, unsigned stride, int16_t *blk)
{
  for (int i = 0; i < 8; ++i) cats_w2__row4(blk + i * 8);
  for (int i = 0; i < 4; ++i) cats_w2__col8_add(dst + i, stride, blk + i);
}

/* ---- "mspel" motion compensation of the luma blocks ---- */
static inline uint8_t cats_w2__q(int v) { return cats_msv__clip(v); }

static void cats_w2__hlow(uint8_t *dst, int ds, const uint8_t *src, int ss, int h)
{
  for (int j = 0; j < h; ++j, dst += ds, src += ss)
    for (int i = 0; i < 8; ++i) dst[i] = cats_w2__q((9 * (src[i] + src[i + 1]) - (src[i - 1] + src[i + 2]) + 8) >> 4);
}

static void cats_w2__vlow(uint8_t *dst, int ds, const uint8_t *src, int ss)
{
  for (int i = 0; i < 8; ++i)
    for (int j = 0; j < 8; ++j) {
      const uint8_t *s = src + i + j * ss;
      dst[j * ds + i] = cats_w2__q((9 * (s[0] + s[ss]) - (s[-ss] + s[2 * ss]) + 8) >> 4);
    }
}

static void cats_w2__l2(uint8_t *dst, int ds, const uint8_t *a, int as, const uint8_t *b, int bs)
{
  for (int j = 0; j < 8; ++j)
    for (int i = 0; i < 8; ++i) dst[j * ds + i] = (uint8_t)((a[j * as + i] + b[j * bs + i] + 1) >> 1);
}

/* 8x8 block at integer position (x, y) of the reference, interpolation index `idx` (0..7, see the mc table of WMV2) */
static void cats_w2__mspel8(uint8_t *dst, unsigned ds, const uint8_t *ref, unsigned rs, int pw, int ph, int x, int y, int idx)
{
  enum { S = 12 };
  uint8_t p[S * S], hh[11 * 8], hv[64], vv[64], t[64];
  const uint8_t *s;
  for (int j = 0; j < 11; ++j) {
    int yy = y - 1 + j; yy = yy < 0 ? 0 : yy >= ph ? ph - 1 : yy;
    for (int i = 0; i < 12; ++i) {
      int xx = x - 1 + i; xx = xx < 0 ? 0 : xx >= pw ? pw - 1 : xx;
      p[j * S + i] = ref[(size_t)yy * rs + xx];
    }
  }
  s = p + S + 1;                                           /* sample (0, 0) of the block */
  switch (idx) {
  case 0: for (int j = 0; j < 8; ++j) memcpy(dst + (size_t)j * ds, s + j * S, 8); break;
  case 1: cats_w2__hlow(t, 8, s, S, 8); cats_w2__l2(dst, (int)ds, s, S, t, 8); break;
  case 2: cats_w2__hlow(dst, (int)ds, s, S, 8); break;
  case 3: cats_w2__hlow(t, 8, s, S, 8); cats_w2__l2(dst, (int)ds, s + 1, S, t, 8); break;
  case 4: cats_w2__vlow(dst, (int)ds, s, S); break;
  case 5: case 7:
    cats_w2__hlow(hh, 8, s - S, S, 11);
    cats_w2__vlow(vv, 8, s + (idx == 7), S);
    cats_w2__vlow(hv, 8, hh + 8, 8);
    cats_w2__l2(dst, (int)ds, vv, 8, hv, 8);
    break;
  default:                                                 /* 6 */
    cats_w2__hlow(hh, 8, s - S, S, 11);
    cats_w2__vlow(dst, (int)ds, hh + 8, 8);
    break;
  }
}

/* prediction of the macroblock from the reference picture with vector (mx, my) in half-pel units */
static void cats_w2__mc(cats_wmv2 *w, int mbx, int mby, int mx, int my)
{
  cats_msmp4 *d = w->b;
  int pw = (int)d->ys, ph = (int)(d->mbh * 16), cw = pw >> 1, ch = ph >> 1;
  int dxy = (((my & 1) << 1) | (mx & 1)) * 2 + w->hshift;
  int sx = mbx * 16 + (mx >> 1), sy = mby * 16 + (my >> 1);
  sx = sx < -16 ? -16 : sx > (int)d->w ? (int)d->w : sx;
  sy = sy < -16 ? -16 : sy > (int)d->h ? (int)d->h : sy;
  if (sx <= -16 || sx >= (int)d->w) dxy &= ~3;
  if (sy <= -16 || sy >= (int)d->h) dxy &= ~4;
  for (int k = 0; k < 4; ++k)
    cats_w2__mspel8(d->pl[0][0] + (size_t)(mby * 16 + (k >> 1) * 8) * d->ys + mbx * 16 + (k & 1) * 8, d->ys, d->pl[1][0], d->ys, pw, ph,
                    sx + (k & 1) * 8, sy + (k >> 1) * 8, dxy);
  {
    int cdxy = (((my & 3) != 0) << 1) | ((mx & 3) != 0);
    int cx = mbx * 8 + (mx >> 2), cy = mby * 8 + (my >> 2);
    cx = cx < -8 ? -8 : cx > (int)(d->w >> 1) ? (int)(d->w >> 1) : cx;
    cy = cy < -8 ? -8 : cy > (int)(d->h >> 1) ? (int)(d->h >> 1) : cy;
    if (cx == (int)(d->w >> 1)) cdxy &= ~1;
    if (cy == (int)(d->h >> 1)) cdxy &= ~2;
    for (int c = 1; c < 3; ++c)
      cats_msv__mc(d->pl[0][c] + (size_t)mby * 8 * d->cs + mbx * 8, d->cs, d->pl[1][c], d->cs, cw, ch, cx, cy, cdxy, 8, d->no_rounding);
  }
}

/* ---- coefficients ---- */
/* inter: dequantised; intra: raw levels. scan: coefficient positions. nscan: number of usable scan entries. */
static int cats_w2__coefs(cats_wmv2 *w, cats_msv__br *br, int16_t *blk, const cats_msv__rl *rl, const uint8_t *scan, int nscan, int intra)
{
  cats_msmp4 *d = w->b;
  int i = intra ? 0 : -1;
  int qmul = intra ? 1 : d->qscale * 2, qadd = intra ? 0 : (d->qscale - 1) | 1;
  for (;;) {
    int sym = cats_msv__vlc_get(&rl->t, br);
    int run, level, last, sign = 0, raw3 = 0;
    if (sym < 0) return -1;
    if (sym < rl->n) {
      run = rl->run[sym] + 1; level = rl->level[sym]; last = sym >= rl->last;
      sign = (int)cats_msv__bit(br);
    } else if (cats_msv__bit(br)) {                        /* escape 1 */
      int s2 = cats_msv__vlc_get(&rl->t, br);
      if (s2 < 0 || s2 >= rl->n) return -1;
      last = s2 >= rl->last;
      run = rl->run[s2] + 1;
      level = rl->level[s2] + rl->max_level[last][rl->run[s2]];
      sign = (int)cats_msv__bit(br);
    } else if (cats_msv__bit(br)) {                        /* escape 2 */
      int s2 = cats_msv__vlc_get(&rl->t, br);
      if (s2 < 0 || s2 >= rl->n) return -1;
      last = s2 >= rl->last;
      level = rl->level[s2];
      run = rl->run[s2] + 1 + rl->max_run[last][level] + 1;
      sign = (int)cats_msv__bit(br);
    } else {                                               /* escape 3 */
      last = (int)cats_msv__bit(br);
      if (!w->esc3_ll) {
        int ll;
        if (d->qscale < 8) {
          ll = (int)cats_msv__bits(br, 3);
          if (!ll) ll = 8 + (int)cats_msv__bit(br);
        } else {
          ll = 2;
          while (ll < 8) { if (cats_msv__bit(br)) break; ++ll; }
        }
        w->esc3_ll = ll;
        w->esc3_rl = (int)cats_msv__bits(br, 2) + 3;
      }
      run = (int)cats_msv__bits(br, (unsigned)w->esc3_rl) + 1;
      sign = (int)cats_msv__bit(br);
      level = (int)cats_msv__bits(br, (unsigned)w->esc3_ll);
      if (sign) level = -level;
      raw3 = 1;
    }
    if (raw3) level = level > 0 ? level * qmul + qadd : level * qmul - qadd;
    else {
      level = level * qmul + qadd;
      if (sign) level = -level;
    }
    i += run;
    if (last) {
      if (i >= nscan) return 0;
      blk[scan[i]] = (int16_t)level;
      return 0;
    }
    if (i >= nscan - 1) return 0;
    blk[scan[i]] = (int16_t)level;
  }
}

/* DC predictor of an intra block: WMV2 compares the gradients strictly and has no slice-line special case */
static int cats_w2__pred_dc(cats_msmp4 *d, int mbx, int mby, int n, int16_t **dcp, int *dir)
{
  int16_t *dc;
  unsigned wrap;
  int scale = n < 4 ? cats_w2_ydc[d->qscale] : cats_w2_cdc[d->qscale];
  if (n < 4) {
    wrap = d->lw;
    dc = d->dcy + (size_t)(mby * 2 + (n >> 1) + 1) * wrap + (mbx * 2 + (n & 1) + 1);
  } else {
    wrap = d->cw;
    dc = d->dcc[n - 4] + (size_t)(mby + 1) * wrap + (mbx + 1);
  }
  int a = dc[-1], b = dc[-1 - (int)wrap], c = dc[-(int)wrap];
  a = (a + (scale >> 1)) / scale;
  b = (b + (scale >> 1)) / scale;
  c = (c + (scale >> 1)) / scale;
  *dcp = dc;
  if (abs(a - b) < abs(b - c)) { *dir = 1; return c; }
  *dir = 0;
  return a;
}

static int cats_w2__intra_block(cats_wmv2 *w, cats_msv__br *br, int mbx, int mby, int ac_pred, int n, int coded, int16_t *blk, uint8_t *dst, unsigned stride)
{
  cats_msmp4 *d = w->b;
  int16_t *dcp;
  int dir, level, scale = n < 4 ? cats_w2_ydc[d->qscale] : cats_w2_cdc[d->qscale];
  memset(blk, 0, 64 * sizeof *blk);
  {
    const cats_msv__vlc *t = n < 4 ? &d->t_dcl[d->dc_idx] : &d->t_dcc[d->dc_idx];
    level = cats_msv__vlc_get(t, br);
    if (level < 0) return -1;
    if (level == 119) {
      level = (int)cats_msv__bits(br, 8);
      if (cats_msv__bit(br)) level = -level;
    } else if (level && cats_msv__bit(br)) level = -level;
  }
  level += cats_w2__pred_dc(d, mbx, mby, n, &dcp, &dir);
  *dcp = (int16_t)(level * scale);
  if (level > 256 * scale) return -1;
  blk[0] = (int16_t)level;
  if (coded) {
    const cats_msv__rl *rl = n < 4 ? &d->rl[d->rl_idx] : &d->rl[3 + d->rlc_idx];
    const uint8_t *scan = ac_pred ? (dir == 0 ? cats_w2_scan[3] : cats_w2_scan[2]) : cats_w2_scan[1];
    if (cats_w2__coefs(w, br, blk, rl, scan, 64, 1) < 0) return -1;
  }
  {
    int16_t *ac, *nb;
    if (n < 4) ac = d->acy + ((size_t)(mby * 2 + (n >> 1) + 1) * d->lw + (mbx * 2 + (n & 1) + 1)) * 16;
    else ac = d->acc[n - 4] + ((size_t)(mby + 1) * d->cw + (mbx + 1)) * 16;
    if (ac_pred) {
      if (dir == 0) { nb = ac - 16; for (int i = 1; i < 8; ++i) blk[i << 3] = (int16_t)(blk[i << 3] + nb[i]); }
      else { nb = ac - 16 * (n < 4 ? (int)d->lw : (int)d->cw); for (int i = 1; i < 8; ++i) blk[i] = (int16_t)(blk[i] + nb[8 + i]); }
    }
    for (int i = 1; i < 8; ++i) { ac[i] = blk[i << 3]; ac[8 + i] = blk[i]; }
  }
  {
    int qmul = d->qscale * 2, qadd = (d->qscale - 1) | 1;
    for (int i = 1; i < 64; ++i)
      if (blk[i]) blk[i] = (int16_t)(blk[i] > 0 ? blk[i] * qmul + qadd : blk[i] * qmul - qadd);
    blk[0] = (int16_t)(blk[0] * scale);
  }
  cats_w2__put(dst, stride, blk);
  return 0;
}

static int cats_w2__inter_block(cats_wmv2 *w, cats_msv__br *br, int n, uint8_t *dst, unsigned stride, int16_t *blk, int16_t *blk2)
{
  cats_msmp4 *d = w->b;
  const cats_msv__rl *rl = &d->rl[3 + d->rl_idx];
  int abt = w->abt_type;
  memset(blk, 0, 64 * sizeof *blk);
  (void)n;
  if (w->per_block_abt) abt = w->abt_type = cats_msv__dec012(br);
  if (abt) {
    static const int sub[3] = {2, 3, 1};
    const uint8_t *scan = abt == 1 ? cats_w2_scan_a : cats_w2_scan_b;
    int sc = sub[cats_msv__dec012(br)];
    memset(blk2, 0, 64 * sizeof *blk2);
    if ((sc & 1) && cats_w2__coefs(w, br, blk, rl, scan, 32, 0) < 0) return -1;
    if ((sc & 2) && cats_w2__coefs(w, br, blk2, rl, scan, 32, 0) < 0) return -1;
    if (abt == 1) { cats_w2__add84(dst, stride, blk); cats_w2__add84(dst + 4 * stride, stride, blk2); }
    else { cats_w2__add48(dst, stride, blk); cats_w2__add48(dst + 4, stride, blk2); }
    return 0;
  }
  if (cats_w2__coefs(w, br, blk, rl, cats_w2_scan[0], 64, 0) < 0) return -1;
  cats_w2__add(dst, stride, blk);
  return 0;
}

/* ---- picture ---- */
static void cats_w2__parse_skip(cats_wmv2 *w, cats_msv__br *br)
{
  cats_msmp4 *d = w->b;
  int mbw = (int)d->mbw, mbh = (int)d->mbh, type = (int)cats_msv__bits(br, 2);
  uint8_t *s = w->skip;
  switch (type) {
  case 0: memset(s, 0, (size_t)mbw * mbh); break;
  case 1: for (int i = 0; i < mbw * mbh; ++i) s[i] = (uint8_t)cats_msv__bit(br); break;
  case 2:
    for (int y = 0; y < mbh; ++y) {
      if (cats_msv__bit(br)) memset(s + y * mbw, 1, (size_t)mbw);
      else for (int x = 0; x < mbw; ++x) s[y * mbw + x] = (uint8_t)cats_msv__bit(br);
    }
    break;
  default:
    for (int x = 0; x < mbw; ++x) {
      if (cats_msv__bit(br)) for (int y = 0; y < mbh; ++y) s[y * mbw + x] = 1;
      else for (int y = 0; y < mbh; ++y) s[y * mbw + x] = (uint8_t)cats_msv__bit(br);
    }
    break;
  }
}

static int cats_w2__header(cats_wmv2 *w, cats_msv__br *br)
{
  cats_msmp4 *d = w->b;
  d->pict_i = cats_msv__bit(br) == 0;
  if (d->pict_i) cats_msv__bits(br, 7);
  d->qscale = (int)cats_msv__bits(br, 5);
  if (!d->qscale) return -1;
  if (d->pict_i) {
    int j_type = w->j_type_bit ? (int)cats_msv__bit(br) : 0;
    if (j_type) return -2;                                 /* IntraX8 picture: not supported */
    w->per_mb_rl = w->per_mb_rl_bit ? (int)cats_msv__bit(br) : 0;
    if (!w->per_mb_rl) { d->rlc_idx = cats_msv__dec012(br); d->rl_idx = cats_msv__dec012(br); }
    d->dc_idx = (int)cats_msv__bit(br);
    d->no_rounding = 1;
  } else {
    static const uint8_t map[3][3] = {{0, 2, 1}, {1, 0, 2}, {2, 1, 0}};
    int ci;
    cats_w2__parse_skip(w, br);
    ci = cats_msv__dec012(br);
    w->cbp_idx = map[(d->qscale > 10) + (d->qscale > 20)][ci];
    w->mspel = w->mspel_bit ? (int)cats_msv__bit(br) : 0;
    w->per_mb_abt = 0;
    if (w->abt_flag) {
      w->per_mb_abt = (int)cats_msv__bit(br) ^ 1;
      if (!w->per_mb_abt) w->abt_type = cats_msv__dec012(br);
    }
    w->per_mb_rl = w->per_mb_rl_bit ? (int)cats_msv__bit(br) : 0;
    if (!w->per_mb_rl) { d->rl_idx = cats_msv__dec012(br); d->rlc_idx = d->rl_idx; }
    d->dc_idx = (int)cats_msv__bit(br);
    d->mv_idx = (int)cats_msv__bit(br);
    d->no_rounding ^= 1;
  }
  w->esc3_ll = w->esc3_rl = 0;
  return br->pos > br->nbits ? -1 : 0;
}

static int cats_wmv2_decode(cats_wmv2 *w, const uint8_t *p, size_t n)
{
  cats_msmp4 *d;
  cats_msv__br br;
  int16_t blk[64], blk2[64];
  int bad = 0, rc;
  unsigned err_x = 0, err_y = 0;
  if (!w || !p || n < 2) return -1;
  d = w->b;
  br.p = p; br.nbits = n * 8; br.pos = 0;
  if ((rc = cats_w2__header(w, &br))) return rc;
  if (!d->pict_i && !d->have_ref) return -1;
  {
    size_t ln = (size_t)d->lw * (d->mbh * 2 + 1), cn = (size_t)d->cw * (d->mbh + 1);
    for (size_t i = 0; i < ln; ++i) d->dcy[i] = 1024;
    for (size_t i = 0; i < cn; ++i) d->dcc[0][i] = d->dcc[1][i] = 1024;
    memset(d->acy, 0, ln * 16 * sizeof(int16_t));
    memset(d->acc[0], 0, cn * 16 * sizeof(int16_t));
    memset(d->acc[1], 0, cn * 16 * sizeof(int16_t));
    memset(d->cbk, 0, ln);
    memset(d->mvx, 0, (size_t)d->mvs * (d->mbh + 1) * sizeof(int16_t));
    memset(d->mvy, 0, (size_t)d->mvs * (d->mbh + 1) * sizeof(int16_t));
  }
  for (int mby = 0; mby < (int)d->mbh && !bad; ++mby) {
    for (int mbx = 0; mbx < (int)d->mbw; ++mbx) {
      size_t mvi = (size_t)(mby + 1) * d->mvs + mbx + 1;
      int cbp = 0, intra, ac_pred = 0;
      err_x = (unsigned)mbx; err_y = (unsigned)mby;
      if (br.pos > br.nbits + 16) { bad = 1; break; }
      w->hshift = 0;
      w->per_block_abt = 0;
      if (!d->pict_i) {
        int code;
        if (w->skip[mby * (int)d->mbw + mbx]) {
          d->mvx[mvi] = d->mvy[mvi] = 0;
          cats_w2__mc(w, mbx, mby, 0, 0);
          continue;
        }
        code = cats_msv__vlc_get(&w->t_cbp[w->cbp_idx], &br);
        if (code < 0) { bad = 1; break; }
        intra = (~code & 0x40) >> 6;
        cbp = code & 0x3f;
      } else {
        int code = cats_msv__vlc_get(&d->t_mbi, &br);
        if (code < 0) { bad = 1; break; }
        intra = 1;
        for (int i = 0; i < 6; ++i) {
          int val = (code >> (5 - i)) & 1;
          if (i < 4) {
            size_t xy = (size_t)(mby * 2 + (i >> 1) + 1) * d->lw + (mbx * 2 + (i & 1) + 1);
            int a = d->cbk[xy - 1], b = d->cbk[xy - 1 - d->lw], c = d->cbk[xy - d->lw];
            val ^= (b == c) ? a : c;
            d->cbk[xy] = (uint8_t)val;
          }
          cbp |= val << (5 - i);
        }
      }
      if (!intra) {
        int A[2], B[2], C[2], mx, my, diff = 0, type = 2;
        A[0] = d->mvx[mvi - 1]; A[1] = d->mvy[mvi - 1];
        B[0] = d->mvx[mvi - d->mvs]; B[1] = d->mvy[mvi - d->mvs];
        C[0] = d->mvx[mvi - d->mvs + 1]; C[1] = d->mvy[mvi - d->mvs + 1];
        if (mbx && mby && !w->mspel && w->tl_mv_flag) {
          int dx = abs(A[0] - B[0]), dy = abs(A[1] - B[1]);
          diff = dx > dy ? dx : dy;
        }
        if (diff >= 8) type = (int)cats_msv__bit(&br);
        if (type == 0) { mx = A[0]; my = A[1]; }
        else if (type == 1) { mx = B[0]; my = B[1]; }
        else if (mby == 0) { mx = A[0]; my = A[1]; }
        else { mx = cats_msv__median(A[0], B[0], C[0]); my = cats_msv__median(A[1], B[1], C[1]); }
        if (cbp) {
          if (w->per_mb_rl) { d->rl_idx = cats_msv__dec012(&br); d->rlc_idx = d->rl_idx; }
          if (w->abt_flag && w->per_mb_abt) {
            w->per_block_abt = (int)cats_msv__bit(&br);
            if (!w->per_block_abt) w->abt_type = cats_msv__dec012(&br);
          }
        }
        if (cats_msv__mv_decode(d, &br, &mx, &my)) { bad = 1; break; }
        if (((mx | my) & 1) && w->mspel) w->hshift = (int)cats_msv__bit(&br);
        d->mvx[mvi] = (int16_t)mx; d->mvy[mvi] = (int16_t)my;
        cats_w2__mc(w, mbx, mby, mx, my);
        for (int i = 0; i < 6; ++i) {
          uint8_t *dst;
          unsigned stride;
          if (i < 4) { stride = d->ys; dst = d->pl[0][0] + (size_t)(mby * 16 + (i >> 1) * 8) * stride + mbx * 16 + (i & 1) * 8; }
          else { stride = d->cs; dst = d->pl[0][i - 3] + (size_t)mby * 8 * stride + mbx * 8; }
          if (!((cbp >> (5 - i)) & 1)) continue;
          if (cats_w2__inter_block(w, &br, i, dst, stride, blk, blk2)) { bad = 1; break; }
        }
      } else {
        ac_pred = (int)cats_msv__bit(&br);
        d->mvx[mvi] = d->mvy[mvi] = 0;
        if (w->per_mb_rl && cbp) { d->rl_idx = cats_msv__dec012(&br); d->rlc_idx = d->rl_idx; }
        for (int i = 0; i < 6; ++i) {
          uint8_t *dst;
          unsigned stride;
          if (i < 4) { stride = d->ys; dst = d->pl[0][0] + (size_t)(mby * 16 + (i >> 1) * 8) * stride + mbx * 16 + (i & 1) * 8; }
          else { stride = d->cs; dst = d->pl[0][i - 3] + (size_t)mby * 8 * stride + mbx * 8; }
          if (cats_w2__intra_block(w, &br, mbx, mby, ac_pred, i, (cbp >> (5 - i)) & 1, blk, dst, stride)) { bad = 1; break; }
        }
      }
      if (bad) break;
    }
  }
  d->bad_mb = bad ? (int)(err_y * d->mbw + err_x) : -1;
  if (bad && !d->pict_i) {                                 /* damaged P picture: take the rest from the reference */
    for (int c = 0; c < 3; ++c) {
      unsigned st = c ? d->cs : d->ys, rows = c ? d->mbh * 8 : d->mbh * 16, mb = c ? 8 : 16;
      size_t from = (size_t)err_y * mb * st + (size_t)err_x * mb;
      for (unsigned y = err_y * mb; y < rows; ++y) {
        size_t o = (size_t)y * st, s0 = y == err_y * mb ? from : o;
        memcpy(d->pl[0][c] + s0, d->pl[1][c] + s0, o + st - s0);
      }
    }
  }
  {
    uint8_t *t[3] = {d->pl[0][0], d->pl[0][1], d->pl[0][2]};
    for (int c = 0; c < 3; ++c) { d->pl[0][c] = d->pl[1][c]; d->pl[1][c] = t[c]; }
  }
  d->have_ref = 1;
  return 0;
}

static inline void cats_wmv2_rgba(const cats_wmv2 *w, uint8_t *rgba) { cats_msmp4_rgba(w->b, rgba); }
static inline int cats_wmv2_have(const cats_wmv2 *w) { return w && w->b->have_ref; }

#endif
