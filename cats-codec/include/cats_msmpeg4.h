/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

/* cats_msmpeg4.h - MS-MPEG4 v3 video decoder (DivX ;-) 3, FourCC DIV3 / DIV4 / DIV5 / DIV6 / MP43 / MPG3 / COL1).
 *
 * I and P pictures, 16x16 motion vectors, half-pel motion compensation, AC/DC prediction,
 * the three escape modes. There are no B pictures in this format. Header only, no dependencies.
 *
 *   cats_msmp4 *d = cats_msmp4_new(width, height);
 *   cats_msmp4_decode(d, packet, packet_bytes);            // 0 = ok, -1 = unusable packet
 *   cats_msmp4_rgba(d, rgba);                              // last decoded picture, width*height*4
 *   cats_msmp4_free(d);
 *
 * The Huffman tables are in cats_msmpeg4_tables.h (extracted from FFmpeg: the format is not
 * documented anywhere else). The bitstream syntax follows the same layout as FFmpeg's
 * msmpeg4 decoder, which is the behavioural reference for this file. */
#ifndef CATS_MSMPEG4_H
#define CATS_MSMPEG4_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "cats_msmpeg4_tables.h"

/* ---- bit reader (MSB first) ---- */
typedef struct {
  const uint8_t *p;
  size_t nbits, pos;
} cats_msv__br;

static inline unsigned cats_msv__bit(cats_msv__br *b)
{
  size_t q = b->pos++;
  if (q >= b->nbits) return 0;
  return (b->p[q >> 3] >> (7 - (q & 7))) & 1;
}

static inline unsigned cats_msv__bits(cats_msv__br *b, unsigned n)
{
  unsigned v = 0;
  while (n--) v = v << 1 | cats_msv__bit(b);
  return v;
}

static inline int cats_msv__dec012(cats_msv__br *b)
{
  if (!cats_msv__bit(b)) return 0;
  return 1 + (int)cats_msv__bit(b);
}

/* ---- prefix-code tries ---- */
typedef struct {
  int32_t *n;           /* [node*2 + bit]: >0 child node, <0 -(symbol+1), 0 none */
  unsigned cnt, cap;
} cats_msv__vlc;

static int cats_msv__vlc_init(cats_msv__vlc *t)
{
  t->cap = 256;
  t->n = (int32_t *)calloc((size_t)t->cap * 2, sizeof(int32_t));
  t->cnt = 1;
  return t->n ? 0 : -1;
}

static int cats_msv__vlc_add(cats_msv__vlc *t, uint32_t code, unsigned len, int sym)
{
  unsigned cur = 0;
  if (!len) return 0;
  for (int i = (int)len - 1; i >= 0; --i) {
    unsigned bit = (code >> i) & 1;
    int32_t nx = t->n[cur * 2 + bit];
    if (i == 0) { t->n[cur * 2 + bit] = -(sym + 1); break; }
    if (nx < 0) return -1;
    if (nx == 0) {
      if (t->cnt == t->cap) {
        unsigned nc = t->cap * 2;
        int32_t *np = (int32_t *)realloc(t->n, (size_t)nc * 2 * sizeof(int32_t));
        if (!np) return -1;
        memset(np + (size_t)t->cap * 2, 0, (size_t)t->cap * 2 * sizeof(int32_t));
        t->n = np;
        t->cap = nc;
      }
      nx = (int32_t)t->cnt++;
      t->n[cur * 2 + bit] = nx;
    }
    cur = (unsigned)nx;
  }
  return 0;
}

/* codes[2*i] = code, codes[2*i+1] = length; symbol i */
static int cats_msv__vlc_build32(cats_msv__vlc *t, const uint32_t *codes, int n)
{
  if (cats_msv__vlc_init(t)) return -1;
  for (int i = 0; i < n; ++i)
    if (cats_msv__vlc_add(t, codes[2 * i], codes[2 * i + 1], i)) return -1;
  return 0;
}

static int cats_msv__vlc_build16(cats_msv__vlc *t, const uint16_t *codes, int n)
{
  if (cats_msv__vlc_init(t)) return -1;
  for (int i = 0; i < n; ++i)
    if (cats_msv__vlc_add(t, codes[2 * i], codes[2 * i + 1], i)) return -1;
  return 0;
}

static inline int cats_msv__vlc_get(const cats_msv__vlc *t, cats_msv__br *b)
{
  unsigned cur = 0;
  for (int k = 0; k < 32; ++k) {
    int32_t v = t->n[cur * 2 + cats_msv__bit(b)];
    if (v < 0) return -v - 1;
    if (v == 0) return -1;
    cur = (unsigned)v;
  }
  return -1;
}

/* ---- run/level tables ---- */
typedef struct {
  int n, last;                       /* n symbols (the next code is the escape), codes >= last are "last" coefficients */
  const int8_t *run, *level;
  cats_msv__vlc t;
  int8_t max_level[2][64], max_run[2][64];
} cats_msv__rl;

/* ---- decoder ---- */
typedef struct {
  unsigned w, h, mbw, mbh;
  unsigned ys, cs;                   /* plane strides */
  uint8_t *pl[2][3];                 /* [0] = being decoded, [1] = reference (last picture) */
  int have_ref;
  cats_msv__vlc t_mbi, t_mbn, t_dcl[2], t_dcc[2], t_mv[2];
  cats_msv__vlc t_v2dcl, t_v2dcc, t_v2mb, t_v2cbpc, t_mvtab, t_cbpy, t_imcbpc, t_pmcbpc;   /* v1 / v2 */
  int ver;                           /* 1, 2 or 3 */
  int last_dc[3];                    /* v1 DC predictors */
  cats_msv__rl rl[6];
  int ready;
  /* per-picture state */
  int16_t *dcy, *dcc[2], *acy, *acc[2];
  uint8_t *cbk;
  int16_t *mvx, *mvy;
  unsigned lw, cw, mvs;
  /* header */
  int pict_i, qscale, slice_height, rl_idx, rlc_idx, dc_idx, mv_idx, use_skip, no_rounding;
  int ydc, cdc;
  int err_why;                       /* debug: code of the last bitstream error */
  int flipflop;                      /* from the I picture trailer: P pictures alternate the rounding type */
  int bad_mb;                        /* macroblock index where the last picture stopped decoding, -1 if complete */
} cats_msmp4;

static const uint8_t cats_msv__zigzag[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
/* DC scalers of the msmpeg4 v3 decoder in its default configuration */
static const uint8_t cats_msv__ydc_scale[32] = {0, 8, 8, 8, 8, 10, 12, 14, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39};
static const uint8_t cats_msv__cdc_scale[32] = {0, 8, 8, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18, 19, 19, 20, 20, 21, 21, 22};

static void cats_msv__rl_init(cats_msv__rl *r, int n, int last, const uint16_t *vlc, const int8_t *run, const int8_t *level)
{
  r->n = n; r->last = last; r->run = run; r->level = level;
  memset(r->max_level, 0, sizeof r->max_level);
  memset(r->max_run, 0, sizeof r->max_run);
  for (int l = 0; l < 2; ++l) {
    int s = l ? last : 0, e = l ? n : last;
    for (int i = s; i < e; ++i) {
      int ru = run[i], lv = level[i];
      if (lv > r->max_level[l][ru]) r->max_level[l][ru] = (int8_t)lv;
      if (ru > r->max_run[l][lv]) r->max_run[l][lv] = (int8_t)ru;
    }
  }
  cats_msv__vlc_build16(&r->t, vlc, n + 1);
}

static void cats_msmp4_free(cats_msmp4 *d)
{
  if (!d) return;
  free(d->t_mbi.n); free(d->t_mbn.n);
  free(d->t_v2dcl.n); free(d->t_v2dcc.n); free(d->t_v2mb.n); free(d->t_v2cbpc.n); free(d->t_mvtab.n); free(d->t_cbpy.n); free(d->t_imcbpc.n); free(d->t_pmcbpc.n);
  for (int i = 0; i < 2; ++i) { free(d->t_dcl[i].n); free(d->t_dcc[i].n); free(d->t_mv[i].n); }
  for (int i = 0; i < 6; ++i) free(d->rl[i].t.n);
  for (int i = 0; i < 2; ++i) for (int j = 0; j < 3; ++j) free(d->pl[i][j]);
  free(d->dcy); free(d->dcc[0]); free(d->dcc[1]); free(d->acy); free(d->acc[0]); free(d->acc[1]);
  free(d->cbk); free(d->mvx); free(d->mvy);
  free(d);
}

static cats_msmp4 *cats_msmp4_new_ver(unsigned w, unsigned h, int ver)
{
  if (!w || !h || w > 8192 || h > 8192 || ver < 1 || (ver > 3 && ver != 5)) return NULL;
  cats_msmp4 *d = (cats_msmp4 *)calloc(1, sizeof *d);
  if (!d) return NULL;
  d->w = w; d->h = h; d->ver = ver;
  d->mbw = (w + 15) / 16; d->mbh = (h + 15) / 16;
  d->ys = d->mbw * 16; d->cs = d->mbw * 8;
  size_t ysz = (size_t)d->ys * d->mbh * 16, csz = (size_t)d->cs * d->mbh * 8;
  for (int i = 0; i < 2; ++i) {
    d->pl[i][0] = (uint8_t *)calloc(ysz, 1);
    d->pl[i][1] = (uint8_t *)calloc(csz, 1);
    d->pl[i][2] = (uint8_t *)calloc(csz, 1);
    if (!d->pl[i][0] || !d->pl[i][1] || !d->pl[i][2]) goto fail;
    memset(d->pl[i][1], 128, csz);
    memset(d->pl[i][2], 128, csz);
  }
  d->lw = d->mbw * 2 + 1;
  d->cw = d->mbw + 1;
  d->mvs = d->mbw + 2;
  size_t ln = (size_t)d->lw * (d->mbh * 2 + 1), cn = (size_t)d->cw * (d->mbh + 1);
  d->dcy = (int16_t *)malloc(ln * sizeof(int16_t));
  d->dcc[0] = (int16_t *)malloc(cn * sizeof(int16_t));
  d->dcc[1] = (int16_t *)malloc(cn * sizeof(int16_t));
  d->acy = (int16_t *)malloc(ln * 16 * sizeof(int16_t));
  d->acc[0] = (int16_t *)malloc(cn * 16 * sizeof(int16_t));
  d->acc[1] = (int16_t *)malloc(cn * 16 * sizeof(int16_t));
  d->cbk = (uint8_t *)malloc(ln);
  d->mvx = (int16_t *)malloc((size_t)d->mvs * (d->mbh + 1) * sizeof(int16_t));
  d->mvy = (int16_t *)malloc((size_t)d->mvs * (d->mbh + 1) * sizeof(int16_t));
  if (!d->dcy || !d->dcc[0] || !d->dcc[1] || !d->acy || !d->acc[0] || !d->acc[1] || !d->cbk || !d->mvx || !d->mvy) goto fail;
  if (cats_msv__vlc_build16(&d->t_mbi, cats_msv_mbi, 64)) goto fail;
  if (cats_msv__vlc_build32(&d->t_mbn, cats_msv_mbn + 2 * 0, 128)) goto fail;
  if (cats_msv__vlc_build32(&d->t_dcl[0], cats_msv_0_dc_lum, 120) || cats_msv__vlc_build32(&d->t_dcc[0], cats_msv_0_dc_chroma, 120)) goto fail;
  if (cats_msv__vlc_build32(&d->t_dcl[1], cats_msv_1_dc_lum, 120) || cats_msv__vlc_build32(&d->t_dcc[1], cats_msv_1_dc_chroma, 120)) goto fail;
  {
    if (cats_msv__vlc_init(&d->t_mv[0]) || cats_msv__vlc_init(&d->t_mv[1])) goto fail;
    for (int i = 0; i < 1100; ++i) {
      if (cats_msv__vlc_add(&d->t_mv[0], cats_msv_mv0_code[i], cats_msv_mv0_bits[i], i)) goto fail;
      if (cats_msv__vlc_add(&d->t_mv[1], cats_msv_mv1_code[i], cats_msv_mv1_bits[i], i)) goto fail;
    }
  }
  cats_msv__rl_init(&d->rl[0], 132, 85, cats_msv_rl0_vlc, cats_msv_rl0_run, cats_msv_rl0_level);
  cats_msv__rl_init(&d->rl[1], 185, 119, cats_msv_rl1_vlc, cats_msv_rl1_run, cats_msv_rl1_level);
  cats_msv__rl_init(&d->rl[2], 102, 67, cats_msv_rl2_vlc, cats_msv_rl2_run, cats_msv_rl2_level);
  cats_msv__rl_init(&d->rl[3], 148, 81, cats_msv_rl3_vlc, cats_msv_rl3_run, cats_msv_rl3_level);
  cats_msv__rl_init(&d->rl[4], 168, 99, cats_msv_rl4_vlc, cats_msv_rl4_run, cats_msv_rl4_level);
  cats_msv__rl_init(&d->rl[5], 102, 58, cats_msv_rl5_vlc, cats_msv_rl5_run, cats_msv_rl5_level);
  for (int i = 0; i < 6; ++i) if (!d->rl[i].t.n) goto fail;
  if (ver < 3) {
    /* v1/v2 DC: the H.263 DC size codes with inverted prefix, one code per level -256..255 */
    cats_msv__vlc *dt[2] = {&d->t_v2dcl, &d->t_v2dcc};
    for (int c = 0; c < 2; ++c) {
      const uint8_t *tab = c ? cats_msv_dctab_chr : cats_msv_dctab_lum;
      if (cats_msv__vlc_init(dt[c])) goto fail;
      for (int level = -256; level < 256; ++level) {
        unsigned size = 0, v = (unsigned)abs(level);
        while (v) { v >>= 1; size++; }
        unsigned l = level < 0 ? (unsigned)(-level) ^ ((1u << size) - 1) : (unsigned)level;
        unsigned len = tab[size * 2 + 1], code = tab[size * 2] ^ ((1u << len) - 1);
        if (size > 0) { code = code << size | l; len += size; if (size > 8) { code = code << 1 | 1; len++; } }
        if (cats_msv__vlc_add(dt[c], code, len, level + 256)) goto fail;
      }
    }
    if (cats_msv__vlc_init(&d->t_v2mb) || cats_msv__vlc_init(&d->t_v2cbpc) || cats_msv__vlc_init(&d->t_mvtab) || cats_msv__vlc_init(&d->t_cbpy) ||
        cats_msv__vlc_init(&d->t_imcbpc) || cats_msv__vlc_init(&d->t_pmcbpc)) goto fail;
    for (int i = 0; i < 8; ++i) cats_msv__vlc_add(&d->t_v2mb, cats_msv_v2_mbtype[i * 2], cats_msv_v2_mbtype[i * 2 + 1], i);
    for (int i = 0; i < 4; ++i) cats_msv__vlc_add(&d->t_v2cbpc, cats_msv_v2_cbpc[i * 2], cats_msv_v2_cbpc[i * 2 + 1], i);
    for (int i = 0; i < 33; ++i) cats_msv__vlc_add(&d->t_mvtab, cats_msv_mvtab[i * 2], cats_msv_mvtab[i * 2 + 1], i);
    for (int i = 0; i < 16; ++i) cats_msv__vlc_add(&d->t_cbpy, cats_msv_cbpy[i * 2], cats_msv_cbpy[i * 2 + 1], i);
    for (int i = 0; i < 9; ++i) cats_msv__vlc_add(&d->t_imcbpc, cats_msv_imcbpc_code[i], cats_msv_imcbpc_bits[i], i);
    for (int i = 0; i < 28; ++i) cats_msv__vlc_add(&d->t_pmcbpc, cats_msv_pmcbpc_code[i], cats_msv_pmcbpc_bits[i], i);
  }
  d->ready = 1;
  return d;
fail:
  cats_msmp4_free(d);
  return NULL;
}

/* MS-MPEG4 v3 (DIV3 / DIV4 / MP43) */
static inline cats_msmp4 *cats_msmp4_new(unsigned w, unsigned h) { return cats_msmp4_new_ver(w, h, 3); }

/* ---- inverse DCT (8x8, integer, 11-bit row / 20-bit column fixed point) ---- */
#define CATS_MSV_W1 22725
#define CATS_MSV_W2 21407
#define CATS_MSV_W3 19266
#define CATS_MSV_W4 16383
#define CATS_MSV_W5 12873
#define CATS_MSV_W6 8867
#define CATS_MSV_W7 4520

static inline uint8_t cats_msv__clip(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void cats_msv__idct(int16_t *blk, int *out)
{
  int16_t *row;
  for (int i = 0; i < 8; ++i) {
    row = blk + i * 8;
    int a0, a1, a2, a3, b0, b1, b2, b3;
    if (!(row[1] | row[2] | row[3] | row[4] | row[5] | row[6] | row[7])) {
      int v = row[0] * 8;
      row[0] = row[1] = row[2] = row[3] = row[4] = row[5] = row[6] = row[7] = (int16_t)v;
      continue;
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
  for (int i = 0; i < 8; ++i) {
    const int16_t *col = blk + i;
    int a0, a1, a2, a3, b0, b1, b2, b3;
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
    out[0 * 8 + i] = (a0 + b0) >> 20; out[1 * 8 + i] = (a1 + b1) >> 20;
    out[2 * 8 + i] = (a2 + b2) >> 20; out[3 * 8 + i] = (a3 + b3) >> 20;
    out[4 * 8 + i] = (a3 - b3) >> 20; out[5 * 8 + i] = (a2 - b2) >> 20;
    out[6 * 8 + i] = (a1 - b1) >> 20; out[7 * 8 + i] = (a0 - b0) >> 20;
  }
}

static void cats_msv__put(uint8_t *dst, unsigned stride, int16_t *blk)
{
  int o[64];
  cats_msv__idct(blk, o);
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x) dst[y * stride + x] = cats_msv__clip(o[y * 8 + x]);
}

static void cats_msv__add(uint8_t *dst, unsigned stride, int16_t *blk)
{
  int o[64];
  cats_msv__idct(blk, o);
  for (int y = 0; y < 8; ++y)
    for (int x = 0; x < 8; ++x) dst[y * stride + x] = cats_msv__clip(dst[y * stride + x] + o[y * 8 + x]);
}

/* ---- motion compensation (half-pel, edges replicated) ---- */
static void cats_msv__mc(uint8_t *dst, unsigned ds, const uint8_t *ref, unsigned rs, int pw, int ph, int x0, int y0, int dxy, int size, int nr)
{
  uint8_t tmp[17 * 17];
  const uint8_t *s;
  unsigned ss;
  if (x0 >= 0 && y0 >= 0 && x0 + size + 1 <= pw && y0 + size + 1 <= ph) {
    s = ref + (size_t)y0 * rs + x0;
    ss = rs;
  } else {
    for (int y = 0; y <= size; ++y) {
      int yy = y0 + y;
      yy = yy < 0 ? 0 : yy >= ph ? ph - 1 : yy;
      for (int x = 0; x <= size; ++x) {
        int xx = x0 + x;
        xx = xx < 0 ? 0 : xx >= pw ? pw - 1 : xx;
        tmp[y * 17 + x] = ref[(size_t)yy * rs + xx];
      }
    }
    s = tmp;
    ss = 17;
  }
  switch (dxy) {
    case 0:
      for (int y = 0; y < size; ++y) memcpy(dst + (size_t)y * ds, s + (size_t)y * ss, (size_t)size);
      break;
    case 1:
      for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) dst[y * ds + x] = (uint8_t)((s[y * ss + x] + s[y * ss + x + 1] + 1 - nr) >> 1);
      break;
    case 2:
      for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) dst[y * ds + x] = (uint8_t)((s[y * ss + x] + s[(y + 1) * ss + x] + 1 - nr) >> 1);
      break;
    default:
      for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
          dst[y * ds + x] = (uint8_t)((s[y * ss + x] + s[y * ss + x + 1] + s[(y + 1) * ss + x] + s[(y + 1) * ss + x + 1] + 2 - nr) >> 2);
      break;
  }
}

static inline int cats_msv__median(int a, int b, int c)
{
  int mx = a > b ? a : b, mn = a > b ? b : a;
  return c > mx ? mx : c < mn ? mn : c;
}

/* ---- macroblock layer ---- */
typedef struct {
  cats_msmp4 *d;
  cats_msv__br *br;
  int mbx, mby, first_line, ac_pred, intra;
} cats_msv__mb;

static int cats_msv__pred_dc(cats_msv__mb *m, int n, int16_t **dcp, int *dir)
{
  cats_msmp4 *d = m->d;
  int16_t *dc;
  unsigned wrap;
  int scale = n < 4 ? d->ydc : d->cdc;
  if (n < 4) {
    wrap = d->lw;
    dc = d->dcy + (size_t)(m->mby * 2 + (n >> 1) + 1) * wrap + (m->mbx * 2 + (n & 1) + 1);
  } else {
    wrap = d->cw;
    dc = d->dcc[n - 4] + (size_t)(m->mby + 1) * wrap + (m->mbx + 1);
  }
  int a = dc[-1], b = dc[-1 - (int)wrap], c = dc[-(int)wrap];
  if (m->first_line && (n & 2) == 0) b = c = 1024;
  a = (a + (scale >> 1)) / scale;
  b = (b + (scale >> 1)) / scale;
  c = (c + (scale >> 1)) / scale;
  *dcp = dc;
  if (abs(a - b) <= abs(b - c)) { *dir = 1; return c; }
  *dir = 0;
  return a;
}

/* Decode the coefficients of one block into blk[] (raw levels for intra, dequantised for inter).
 * Returns -1 on a damaged stream. */
static int cats_msv__coefs(cats_msmp4 *d, cats_msv__br *br, int16_t *blk, const cats_msv__rl *rl, const uint8_t *scan, int intra)
{
  int i = intra ? 0 : -1;
  int qmul = intra ? 1 : d->qscale * 2, qadd = intra ? 0 : (d->qscale - 1) | 1;
  int run_diff = intra || d->ver == 2 ? 0 : 1;
  for (;;) {
    int sym = cats_msv__vlc_get(&rl->t, br);
    int run, level, last, sign = 0, raw3 = 0;
    if (sym < 0) { d->err_why = 1; return -1; }
    if (sym < rl->n) {
      run = rl->run[sym] + 1; level = rl->level[sym]; last = sym >= rl->last;
      sign = (int)cats_msv__bit(br);
    } else if (d->ver > 1 && cats_msv__bit(br)) {            /* escape 1: level += max_level */
      int s2 = cats_msv__vlc_get(&rl->t, br);
      if (s2 < 0 || s2 >= rl->n) { d->err_why = 2; return -1; }
      last = s2 >= rl->last;
      run = rl->run[s2] + 1;
      level = rl->level[s2] + rl->max_level[last][rl->run[s2]];
      sign = (int)cats_msv__bit(br);
    } else if (d->ver > 1 && cats_msv__bit(br)) {            /* escape 2: run += max_run + 1 */
      int s2 = cats_msv__vlc_get(&rl->t, br);
      if (s2 < 0 || s2 >= rl->n) { d->err_why = 3; return -1; }
      last = s2 >= rl->last;
      level = rl->level[s2];
      run = rl->run[s2] + 1 + rl->max_run[last][level] + run_diff;
      sign = (int)cats_msv__bit(br);
    } else {                                                 /* escape 3: fixed length */
      last = (int)cats_msv__bit(br);
      run = (int)cats_msv__bits(br, 6) + 1;
      level = (int8_t)cats_msv__bits(br, 8);
      raw3 = 1;
    }
    if (raw3) level = level > 0 ? level * qmul + qadd : level * qmul - qadd;
    else {
      level = level * qmul + qadd;
      if (sign) level = -level;
    }
    i += run;
    if (last) {
      if ((unsigned)i > 63) return 0;
      blk[scan[i]] = (int16_t)level;
      return 0;
    }
    if (i > 62) return 0;
    blk[scan[i]] = (int16_t)level;
  }
}

static int cats_msv__block(cats_msv__mb *m, int n, int coded, int16_t *blk, uint8_t *dst, unsigned stride)
{
  cats_msmp4 *d = m->d;
  cats_msv__br *br = m->br;
  memset(blk, 0, 64 * sizeof *blk);
  if (m->intra) {
    int16_t *dcp;
    int dir, level, scale = n < 4 ? d->ydc : d->cdc;
    if (d->ver < 3) {
      level = cats_msv__vlc_get(n < 4 ? &d->t_v2dcl : &d->t_v2dcc, br);
      if (level < 0) { d->err_why = 4; return -1; }
      level -= 256;
    } else {
      const cats_msv__vlc *t = n < 4 ? &d->t_dcl[d->dc_idx] : &d->t_dcc[d->dc_idx];
      level = cats_msv__vlc_get(t, br);
      if (level < 0) { d->err_why = 4; return -1; }
      if (level == 119) {
        level = (int)cats_msv__bits(br, 8);
        if (cats_msv__bit(br)) level = -level;
      } else if (level && cats_msv__bit(br)) level = -level;
    }
    if (d->ver == 1) {
      int *ld = &d->last_dc[n < 4 ? 0 : n - 3];
      level += *ld;
      *ld = level;
      dir = 0;
    } else {
      level += cats_msv__pred_dc(m, n, &dcp, &dir);
      *dcp = (int16_t)(level * scale);
    }
    if (level > 256 * scale) { d->err_why = 5; return -1; }
    blk[0] = (int16_t)level;
    if (coded) {
      const cats_msv__rl *rl = n < 4 ? &d->rl[d->rl_idx] : &d->rl[3 + d->rlc_idx];
      const uint8_t *scan = m->ac_pred ? (dir == 0 ? cats_msv_scan_v : cats_msv_scan_h) : cats_msv__zigzag;
      if (cats_msv__coefs(d, br, blk, rl, scan, 1) < 0) { d->err_why = 6; return -1; }
    }
    /* AC prediction: raw levels are stored per block (first column, then first row) */
    {
      int16_t *ac, *nb;
      if (n < 4) ac = d->acy + ((size_t)(m->mby * 2 + (n >> 1) + 1) * d->lw + (m->mbx * 2 + (n & 1) + 1)) * 16;
      else ac = d->acc[n - 4] + ((size_t)(m->mby + 1) * d->cw + (m->mbx + 1)) * 16;
      if (m->ac_pred) {
        if (dir == 0) { nb = ac - 16; for (int i = 1; i < 8; ++i) blk[i << 3] = (int16_t)(blk[i << 3] + nb[i]); }
        else { nb = ac - 16 * (n < 4 ? (int)d->lw : (int)d->cw); for (int i = 1; i < 8; ++i) blk[i] = (int16_t)(blk[i] + nb[8 + i]); }
      }
      for (int i = 1; i < 8; ++i) { ac[i] = blk[i << 3]; ac[8 + i] = blk[i]; }
    }
    /* dequantise */
    {
      int qmul = d->qscale * 2, qadd = (d->qscale - 1) | 1;
      for (int i = 1; i < 64; ++i)
        if (blk[i]) blk[i] = (int16_t)(blk[i] > 0 ? blk[i] * qmul + qadd : blk[i] * qmul - qadd);
      blk[0] = (int16_t)(blk[0] * scale);
    }
    cats_msv__put(dst, stride, blk);
    return 0;
  }
  if (!coded) return 0;
  if (cats_msv__coefs(d, br, blk, &d->rl[3 + d->rl_idx], cats_msv__zigzag, 0) < 0) { d->err_why = 7; return -1; }
  cats_msv__add(dst, stride, blk);
  return 0;
}

static int cats_msv__mv_decode(cats_msmp4 *d, cats_msv__br *br, int *mx, int *my)
{
  int code = cats_msv__vlc_get(&d->t_mv[d->mv_idx], br), x, y;
  if (code < 0) return -1;
  if (code == 1099) {
    x = (int)cats_msv__bits(br, 6);
    y = (int)cats_msv__bits(br, 6);
  } else if (d->mv_idx) { x = cats_msv_mv1_x[code]; y = cats_msv_mv1_y[code]; }
  else { x = cats_msv_mv0_x[code]; y = cats_msv_mv0_y[code]; }
  x += *mx - 32;
  y += *my - 32;
  if (x <= -64) x += 64; else if (x >= 64) x -= 64;
  if (y <= -64) y += 64; else if (y >= 64) y -= 64;
  *mx = x; *my = y;
  return 0;
}

/* v1 / v2 motion vector component: H.263 code with the range doubled */
static int cats_msv__mv2_decode(cats_msmp4 *d, cats_msv__br *br, int pred, int *out)
{
  int code = cats_msv__vlc_get(&d->t_mvtab, br), val;
  if (code < 0) return -1;
  if (code == 0) { *out = pred; return 0; }
  val = code;
  if (cats_msv__bit(br)) val = -val;
  val += pred;
  if (val <= -64) val += 64; else if (val >= 64) val -= 64;
  *out = val;
  return 0;
}

static void cats_msv__mc_mb(cats_msmp4 *d, int mbx, int mby, int mx, int my)
{
  int pw = (int)d->ys, ph = (int)(d->mbh * 16), cw = pw >> 1, ch = ph >> 1;
  int dxy = ((my & 1) << 1) | (mx & 1);
  int cx = mbx * 8 + (mx >> 2), cy = mby * 8 + (my >> 2);
  int cdxy = (((my & 3) != 0) << 1) | ((mx & 3) != 0);
  cats_msv__mc(d->pl[0][0] + (size_t)mby * 16 * d->ys + mbx * 16, d->ys, d->pl[1][0], d->ys, pw, ph, mbx * 16 + (mx >> 1), mby * 16 + (my >> 1), dxy, 16, d->no_rounding);
  for (int c = 1; c < 3; ++c)
    cats_msv__mc(d->pl[0][c] + (size_t)mby * 8 * d->cs + mbx * 8, d->cs, d->pl[1][c], d->cs, cw, ch, cx, cy, cdxy, 8, d->no_rounding);
}

static int cats_msv__header(cats_msmp4 *d, cats_msv__br *br)
{
  if (d->ver == 1) {
    if (cats_msv__bits(br, 32) != 0x100) return -1;
    cats_msv__bits(br, 5);                                 /* frame number */
  }
  int t = (int)cats_msv__bits(br, 2);
  if (t > 1) return -1;
  d->pict_i = t == 0;
  d->qscale = (int)cats_msv__bits(br, 5);
  if (!d->qscale) return -1;
  if (d->pict_i) {
    int code = (int)cats_msv__bits(br, 5);
    if (d->ver == 1) {
      if (code == 0 || code > (int)d->mbh) return -1;
      d->slice_height = code;
    } else {
      if (code < 0x17) return -1;
      d->slice_height = (int)d->mbh / (code - 0x16);
    }
    if (d->ver == 3) {
      d->rlc_idx = cats_msv__dec012(br);
      d->rl_idx = cats_msv__dec012(br);
      d->dc_idx = (int)cats_msv__bit(br);
    } else { d->rlc_idx = d->rl_idx = 2; d->dc_idx = 0; }
    d->no_rounding = 1;
    d->flipflop = 0;
    d->use_skip = 0;
    d->mv_idx = 0;
  } else {
    d->use_skip = d->ver == 1 ? 1 : (int)cats_msv__bit(br);
    if (d->ver == 3) {
      d->rl_idx = cats_msv__dec012(br);
      d->rlc_idx = d->rl_idx;
      d->dc_idx = (int)cats_msv__bit(br);
      d->mv_idx = (int)cats_msv__bit(br);
    } else { d->rl_idx = d->rlc_idx = 2; d->dc_idx = d->mv_idx = 0; }
    d->no_rounding = d->flipflop ? d->no_rounding ^ 1 : 0;
    d->slice_height = (int)d->mbh;
  }
  if (d->slice_height < 1) return -1;
  d->ydc = d->ver == 3 ? cats_msv__ydc_scale[d->qscale] : 8;
  d->cdc = d->ver == 3 ? cats_msv__cdc_scale[d->qscale] : 8;
  return 0;
}

/* Returns 0 on success (also when the picture was only partly decodable), -1 if the packet is unusable. */
static int cats_msmp4_decode(cats_msmp4 *d, const uint8_t *p, size_t n)
{
  cats_msv__br br;
  cats_msv__mb m;
  int16_t blk[64];
  if (!d || !d->ready || n < 2) return -1;
  br.p = p; br.nbits = n * 8; br.pos = 0;
  if (cats_msv__header(d, &br)) return -1;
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
  m.d = d; m.br = &br;
  int bad = 0, slice_y = 0;
  unsigned err_x = 0, err_y = 0;
  for (int mby = 0; mby < (int)d->mbh && !bad; ++mby) {
    if (mby - slice_y == d->slice_height) {
      slice_y = mby;
      if (d->ver < 4) {                                   /* a new slice drops the AC predictors of the row above */
        size_t r = (size_t)(mby * 2) * d->lw, c = (size_t)mby * d->cw;
        memset(d->acy + r * 16, 0, (size_t)d->lw * 16 * sizeof(int16_t));
        for (int k = 0; k < 2; ++k) memset(d->acc[k] + c * 16, 0, (size_t)d->cw * 16 * sizeof(int16_t));
      }
    }
    if (d->ver == 1) d->last_dc[0] = d->last_dc[1] = d->last_dc[2] = 128;
    for (int mbx = 0; mbx < (int)d->mbw; ++mbx) {
      size_t mvi = (size_t)(mby + 1) * d->mvs + mbx + 1;
      int cbp = 0, mx = 0, my = 0;
      m.mbx = mbx; m.mby = mby;
      err_x = (unsigned)mbx; err_y = (unsigned)mby;
      m.first_line = mby == slice_y;
      m.ac_pred = 0;
      if (br.pos > br.nbits + 16) { bad = 1; break; }
      if (d->ver < 3) {
        if (!d->pict_i) {
          if (d->use_skip && cats_msv__bit(&br)) {
            d->mvx[mvi] = d->mvy[mvi] = 0;
            cats_msv__mc_mb(d, mbx, mby, 0, 0);
            continue;
          }
          int code = cats_msv__vlc_get(d->ver == 2 ? &d->t_v2mb : &d->t_pmcbpc, &br);
          if (code < 0 || code > 7) { bad = 1; break; }
          m.intra = code >> 2;
          cbp = code & 3;
        } else {
          cbp = cats_msv__vlc_get(d->ver == 2 ? &d->t_v2cbpc : &d->t_imcbpc, &br);
          if (cbp < 0 || cbp > 3) { bad = 1; break; }
          m.intra = 1;
        }
        if (m.intra && d->ver == 2) m.ac_pred = (int)cats_msv__bit(&br);     /* v2: ac_pred precedes cbpy */
        int cy = cats_msv__vlc_get(&d->t_cbpy, &br);
        if (cy < 0) { bad = 1; break; }
        cbp |= cy << 2;
        if (!m.intra) { if (d->ver == 1 || (cbp & 3) != 3) cbp ^= 0x3c; }
        else if (d->ver == 1 && !d->pict_i) cbp ^= 0x3c;
      } else if (!d->pict_i) {
        if (d->use_skip && cats_msv__bit(&br)) {          /* skipped: copy */
          d->mvx[mvi] = d->mvy[mvi] = 0;
          cats_msv__mc_mb(d, mbx, mby, 0, 0);
          continue;
        }
        int code = cats_msv__vlc_get(&d->t_mbn, &br);
        if (code < 0) { bad = 1; break; }
        m.intra = (~code & 0x40) >> 6;
        cbp = code & 0x3f;
      } else {
        int code = cats_msv__vlc_get(&d->t_mbi, &br);
        if (code < 0) { bad = 1; break; }
        m.intra = 1;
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
      if (!m.intra) {
        int A[2], B[2], C[2];
        A[0] = d->mvx[mvi - 1]; A[1] = d->mvy[mvi - 1];
        B[0] = d->mvx[mvi - d->mvs]; B[1] = d->mvy[mvi - d->mvs];
        C[0] = d->mvx[mvi - d->mvs + 1]; C[1] = d->mvy[mvi - d->mvs + 1];
        if (m.first_line) {
          mx = mbx ? A[0] : 0;
          my = mbx ? A[1] : 0;
        } else {
          mx = cats_msv__median(A[0], B[0], C[0]);
          my = cats_msv__median(A[1], B[1], C[1]);
        }
        if (d->ver < 3) {
          if (cats_msv__mv2_decode(d, &br, mx, &mx) || cats_msv__mv2_decode(d, &br, my, &my)) { bad = 1; break; }
        } else if (cats_msv__mv_decode(d, &br, &mx, &my)) { bad = 1; break; }
        d->mvx[mvi] = (int16_t)mx; d->mvy[mvi] = (int16_t)my;
        cats_msv__mc_mb(d, mbx, mby, mx, my);
      } else {
        if (d->ver == 3) m.ac_pred = (int)cats_msv__bit(&br);
        d->mvx[mvi] = d->mvy[mvi] = 0;
      }
      for (int i = 0; i < 6; ++i) {
        uint8_t *dst;
        unsigned stride;
        if (i < 4) { stride = d->ys; dst = d->pl[0][0] + (size_t)(mby * 16 + (i >> 1) * 8) * stride + mbx * 16 + (i & 1) * 8; }
        else { stride = d->cs; dst = d->pl[0][i - 3] + (size_t)mby * 8 * stride + mbx * 8; }
        if (cats_msv__block(&m, i, (cbp >> (5 - i)) & 1, blk, dst, stride)) { bad = 1; break; }
      }
      if (bad) break;
    }
  }
  if (!bad && d->pict_i && d->ver == 3) {                                /* extension trailer: fps(5) bitrate(11) flipflop-rounding(1) */
    long left = (long)(br.nbits - br.pos);
    if (left >= 17 && left < 25) {
      cats_msv__bits(&br, 16);
      d->flipflop = (int)cats_msv__bit(&br);
    }
  }
  d->bad_mb = bad ? (int)(err_y * d->mbw + err_x) : -1;
  if (bad && !d->pict_i) {
    /* damaged P picture: the macroblocks that were not reached are taken from the reference */
    for (int c = 0; c < 3; ++c) {
      unsigned st = c ? d->cs : d->ys, rows = c ? d->mbh * 8 : d->mbh * 16, mb = c ? 8 : 16;
      size_t from = (size_t)err_y * mb * st + (size_t)err_x * mb;
      for (unsigned y = err_y * mb; y < rows; ++y) {
        size_t o = (size_t)y * st, s0 = y == err_y * mb ? from : o;
        memcpy(d->pl[0][c] + s0, d->pl[1][c] + s0, o + st - s0);
      }
    }
  }
  {                                                       /* the new picture becomes the reference */
    uint8_t *t[3] = {d->pl[0][0], d->pl[0][1], d->pl[0][2]};
    for (int c = 0; c < 3; ++c) { d->pl[0][c] = d->pl[1][c]; d->pl[1][c] = t[c]; }
  }
  d->have_ref = 1;
  return 0;
}

/* BT.601 limited range YUV 4:2:0 -> RGBA of the last decoded picture (width*height*4 bytes) */
static void cats_msmp4_rgba(const cats_msmp4 *d, uint8_t *rgba)
{
  for (unsigned y = 0; y < d->h; ++y) {
    const uint8_t *py = d->pl[1][0] + (size_t)y * d->ys;
    const uint8_t *pu = d->pl[1][1] + (size_t)(y >> 1) * d->cs;
    const uint8_t *pv = d->pl[1][2] + (size_t)(y >> 1) * d->cs;
    uint8_t *o = rgba + (size_t)y * d->w * 4;
    for (unsigned x = 0; x < d->w; ++x) {
      int c = (py[x] - 16) * 298, u = pu[x >> 1] - 128, v = pv[x >> 1] - 128;
      o[0] = cats_msv__clip((c + 409 * v + 128) >> 8);
      o[1] = cats_msv__clip((c - 100 * u - 208 * v + 128) >> 8);
      o[2] = cats_msv__clip((c + 516 * u + 128) >> 8);
      o[3] = 255;
      o += 4;
    }
  }
}

/* planar output of the last picture (no copy): plane 0..2, stride in bytes */
static inline const uint8_t *cats_msmp4_plane(const cats_msmp4 *d, int c, unsigned *stride)
{
  if (stride) *stride = c ? d->cs : d->ys;
  return d->pl[1][c];
}

#endif
