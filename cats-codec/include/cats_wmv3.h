/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

/* cats_wmv3.h - WMV3 (Windows Media Video 9, VC-1 Simple / Main profile) decoder.
 *
 *   cats_wmv3 *d = cats_wmv3_new(extradata, extradata_bytes, width, height);   // 4-byte STRUCT_C
 *   cats_wmv3_decode(d, packet, packet_bytes);          // 0 = a picture was decoded, <0 = error
 *   cats_wmv3_rgba(d, rgba);                            // latest decoded picture, width*height*4
 *   cats_wmv3_free(d);
 *
 * Progressive I and P pictures with 1MV / mixed 4MV motion (quarter-pel bicubic, half-pel bicubic and
 * bilinear), intensity compensation, all eight AC coding sets, intra DC/AC prediction, hybrid motion
 * vector prediction and bit-plane coded skip / mixed-MV flags.
 * Not handled (the picture is rejected): B pictures, DQUANT, variable-size transforms, range
 * reduction, multi-resolution, interlace. The in-loop deblocking filter and overlap smoothing are parsed but
 * not applied (streams that enable them decode with slight blocking / drift).
 * The VLC code assignments are the numeric tables of SMPTE 421M (cats_vc1_tables.h). */
#ifndef CATS_WMV3_H
#define CATS_WMV3_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef CATS_WMV3_DEBUG
#include <stdio.h>
#endif
#include "cats_vc1_tables.h"
#include "cats_msmpeg4_tables.h"

/* ---- bit reader (MSB first, buffer padded with zeros) ---- */
typedef struct {
  const uint8_t *p;
  size_t pos, nbits;
} cats_wmv3__br;

static inline uint32_t cats_wmv3__peek(const cats_wmv3__br *b, unsigned n)   /* n <= 24 */
{
  size_t byte = b->pos >> 3;
  uint32_t v = (uint32_t)b->p[byte] << 24 | (uint32_t)b->p[byte + 1] << 16 | (uint32_t)b->p[byte + 2] << 8 | b->p[byte + 3];
  v <<= (b->pos & 7);
  v |= (uint32_t)b->p[byte + 4] >> (8 - (b->pos & 7));
  return v >> (32 - n);
}
static inline uint32_t cats_wmv3__get(cats_wmv3__br *b, unsigned n)
{
  uint32_t v = 0;
  if (n > 24) {
    v = cats_wmv3__peek(b, n - 24 > 24 ? 24 : 24);
    b->pos += 24;
    n -= 24;
    v = v << n | cats_wmv3__peek(b, n);
    b->pos += n;
    return v;
  }
  if (!n) return 0;
  v = cats_wmv3__peek(b, n);
  b->pos += n;
  return v;
}
static inline unsigned cats_wmv3__get1(cats_wmv3__br *b)
{
  unsigned v = (b->p[b->pos >> 3] >> (7 - (b->pos & 7))) & 1;
  b->pos++;
  return v;
}
static inline int cats_wmv3__dec012(cats_wmv3__br *b)
{
  if (!cats_wmv3__get1(b)) return 0;
  return 1 + (int)cats_wmv3__get1(b);
}
static inline int cats_wmv3__dec210(cats_wmv3__br *b)
{
  if (cats_wmv3__get1(b)) return 0;
  return 2 - (int)cats_wmv3__get1(b);
}
static inline int cats_wmv3__unary(cats_wmv3__br *b, int stop, int max)
{
  int n = 0;
  while (n < max && (int)cats_wmv3__get1(b) != stop) n++;
  return n;
}

/* ---- VLC trie ---- */
typedef struct {
  int32_t *n;            /* [node*2+bit]: >0 child, <0 -(symbol+1), 0 none */
  unsigned cnt, cap;
} cats_wmv3__vlc;

static inline int cats_wmv3__vlc_add(cats_wmv3__vlc *t, uint32_t code, unsigned len, int sym)
{
  unsigned cur = 0;
  if (!t->n) {
    t->cap = 64;
    t->n = (int32_t *)calloc((size_t)t->cap * 2, sizeof(int32_t));
    if (!t->n) return -1;
    t->cnt = 1;
  }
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
static inline int cats_wmv3__vlc_build(cats_wmv3__vlc *t, const cats_vc1t_vlc *v, int n)
{
  memset(t, 0, sizeof *t);
  for (int i = 0; i < n; ++i)
    if (cats_wmv3__vlc_add(t, v[i].code, v[i].bits, i)) return -1;
  return t->n ? 0 : -1;
}
static inline int cats_wmv3__vlc_get(const cats_wmv3__vlc *t, cats_wmv3__br *b)
{
  unsigned cur = 0;
  for (int k = 0; k < 32; ++k) {
    int32_t v = t->n[cur * 2 + cats_wmv3__get1(b)];
    if (v < 0) return -v - 1;
    if (!v) return -1;
    cur = (unsigned)v;
  }
  return -1;
}
static inline void cats_wmv3__vlc_free(cats_wmv3__vlc *t) { free(t->n); t->n = NULL; }

/* ---- decoder state ---- */
enum { CATS_WMV3_I = 0, CATS_WMV3_P = 1, CATS_WMV3_B = 2, CATS_WMV3_BI = 3 };
enum { CATS_WMV3_MV_1MV = 0, CATS_WMV3_MV_HPEL = 1, CATS_WMV3_MV_HPEL_BILIN = 2, CATS_WMV3_MV_MIXED = 3, CATS_WMV3_MV_IC = 4 };

typedef struct {
  unsigned w, h, mbw, mbh, ys, cs;           /* display size, MB grid, plane strides */
  /* sequence header */
  int profile, loopfilter, multires, fastuvmc, extended_mv, dquant, vstransform, overlap, resync, rangered;
  int maxb, quantmode, finterp, res_rtm, ttmbf, ttfrm, tt_index, last_mb;
  long end_pos;
  /* picture header */
  int dquantfrm, dqprofile, dqsbedge, dqbilevel, altpq, fpq, fhalfpq;   /* DQUANT: per-macroblock quantizer */
  int ptype, pqindex, pq, halfpq, pquantizer, mvmode, mvmode2, mvrange, k_x, k_y, range_x, range_y;
  int lumscale, lumshift, rnd, mv_table, cbpcy_table, c_ac, y_ac, dc_table, quarter, mspel_bilin, esc3_len, esc3_run;
  int codingset[3];
  int use_ic;
  int have;                                   /* a picture has been decoded */
  /* planes: [0] current, [1] reference */
  uint8_t *pl[2][3];
  uint8_t *ic[3];                             /* intensity-compensated copy of the reference */
  uint8_t lutY[256], lutUV[256];
  /* per-picture MB data */
  uint8_t *skip, *mixed;                      /* bit-planes, mbw*mbh */
  int16_t *mvx, *mvy;                         /* 8x8 block grid with a 1-block border */
  uint8_t *cintra;                            /* per MB: chroma intra flag (4MV neighbour test) */
  uint8_t *intra;                             /* per 8x8 block: 1 if intra (same grid) */
  int16_t *dcy, *dcc[2];
  int16_t *acy, *acc[2];                      /* 14 saved ACs per block: [0..6] first row, [7..13] first column */
  uint8_t *cbk;                               /* coded-block flags (I pictures) */
  int bw;                                     /* block grid stride (2*mbw+2) */
  cats_wmv3__vlc t_ac[8], t_mbi, t_dcl[2], t_dcc[2], t_mvd[4], t_cbp[4], t_4mv[4], t_ttmb[3], t_ttblk[3], t_subblk[3], t_norm6, t_imode, t_norm2;
  int ready;
  uint8_t *buf;
  size_t bufcap;
} cats_wmv3;

static inline void cats_wmv3_free(cats_wmv3 *d)
{
  if (!d) return;
  for (int i = 0; i < 2; ++i) for (int j = 0; j < 3; ++j) free(d->pl[i][j]);
  for (int j = 0; j < 3; ++j) free(d->ic[j]);
  free(d->skip); free(d->mixed); free(d->mvx); free(d->mvy); free(d->intra); free(d->cintra);
  free(d->dcy); free(d->dcc[0]); free(d->dcc[1]); free(d->acy); free(d->acc[0]); free(d->acc[1]); free(d->cbk);
  for (int i = 0; i < 8; ++i) cats_wmv3__vlc_free(&d->t_ac[i]);
  for (int i = 0; i < 2; ++i) { cats_wmv3__vlc_free(&d->t_dcl[i]); cats_wmv3__vlc_free(&d->t_dcc[i]); }
  for (int i = 0; i < 4; ++i) { cats_wmv3__vlc_free(&d->t_mvd[i]); cats_wmv3__vlc_free(&d->t_cbp[i]); cats_wmv3__vlc_free(&d->t_4mv[i]); }
  for (int i = 0; i < 3; ++i) { cats_wmv3__vlc_free(&d->t_ttmb[i]); cats_wmv3__vlc_free(&d->t_ttblk[i]); cats_wmv3__vlc_free(&d->t_subblk[i]); }
  cats_wmv3__vlc_free(&d->t_mbi); cats_wmv3__vlc_free(&d->t_norm6); cats_wmv3__vlc_free(&d->t_imode); cats_wmv3__vlc_free(&d->t_norm2);
  free(d->buf);
  free(d);
}

/* STRUCT_C (4 bytes) of a WMV3 stream */
static inline int cats_wmv3__seq(cats_wmv3 *d, const uint8_t *e, unsigned n)
{
  if (n < 4) return -1;
  cats_wmv3__br b = {e, 0, 32};
  uint8_t tmp[16] = {0};
  memcpy(tmp, e, 4);
  b.p = tmp;
  d->profile = (int)cats_wmv3__get(&b, 2);
  if (d->profile > 1) return -1;                     /* advanced / reserved: not WMV3 */
  if (cats_wmv3__get(&b, 2)) return -1;              /* res_sm */
  cats_wmv3__get(&b, 3);                             /* frmrtq_postproc */
  cats_wmv3__get(&b, 5);                             /* bitrtq_postproc */
  d->loopfilter = (int)cats_wmv3__get1(&b);
  if (cats_wmv3__get1(&b)) return -1;                /* res_x8 */
  d->multires = (int)cats_wmv3__get1(&b);
  cats_wmv3__get1(&b);                               /* res_fasttx */
  d->fastuvmc = (int)cats_wmv3__get1(&b);
  d->extended_mv = (int)cats_wmv3__get1(&b);
  d->dquant = (int)cats_wmv3__get(&b, 2);
  d->vstransform = (int)cats_wmv3__get1(&b);
  cats_wmv3__get1(&b);                               /* res_transtab */
  d->overlap = (int)cats_wmv3__get1(&b);
  d->resync = (int)cats_wmv3__get1(&b);
  d->rangered = (int)cats_wmv3__get1(&b);
  d->maxb = (int)cats_wmv3__get(&b, 3);
  d->quantmode = (int)cats_wmv3__get(&b, 2);
  d->finterp = (int)cats_wmv3__get1(&b);
  d->res_rtm = (int)cats_wmv3__get1(&b);
  return 0;
}

static inline cats_wmv3 *cats_wmv3_new(const uint8_t *extra, unsigned extra_n, unsigned w, unsigned h)
{
  if (!w || !h || w > 8192 || h > 8192) return NULL;
  cats_wmv3 *d = (cats_wmv3 *)calloc(1, sizeof *d);
  if (!d) return NULL;
  if (cats_wmv3__seq(d, extra, extra_n)) goto fail;
  d->w = w; d->h = h;
  d->mbw = (w + 15) / 16; d->mbh = (h + 15) / 16;
  d->ys = d->mbw * 16; d->cs = d->mbw * 8;
  size_t ysz = (size_t)d->ys * d->mbh * 16, csz = (size_t)d->cs * d->mbh * 8;
  for (int i = 0; i < 2; ++i) {
    d->pl[i][0] = (uint8_t *)calloc(ysz, 1);
    d->pl[i][1] = (uint8_t *)calloc(csz, 1);
    d->pl[i][2] = (uint8_t *)calloc(csz, 1);
    if (!d->pl[i][0] || !d->pl[i][1] || !d->pl[i][2]) goto fail;
  }
  d->ic[0] = (uint8_t *)calloc(ysz, 1);
  d->ic[1] = (uint8_t *)calloc(csz, 1);
  d->ic[2] = (uint8_t *)calloc(csz, 1);
  if (!d->ic[0] || !d->ic[1] || !d->ic[2]) goto fail;
  d->bw = (int)d->mbw * 2 + 2;
  size_t bn = (size_t)d->bw * (d->mbh * 2 + 2), mn = (size_t)d->mbw * d->mbh, cn = (size_t)(d->mbw + 2) * (d->mbh + 2);
  d->skip = (uint8_t *)calloc(mn, 1);
  d->mixed = (uint8_t *)calloc(mn, 1);
  d->mvx = (int16_t *)calloc(bn, sizeof(int16_t));
  d->mvy = (int16_t *)calloc(bn, sizeof(int16_t));
  d->intra = (uint8_t *)calloc(bn, 1);
  d->cintra = (uint8_t *)calloc((size_t)d->mbw * d->mbh + 1, 1);
  d->dcy = (int16_t *)calloc(bn, sizeof(int16_t));
  d->dcc[0] = (int16_t *)calloc(cn, sizeof(int16_t));
  d->dcc[1] = (int16_t *)calloc(cn, sizeof(int16_t));
  d->acy = (int16_t *)calloc(bn * 14, sizeof(int16_t));
  d->acc[0] = (int16_t *)calloc(cn * 14, sizeof(int16_t));
  d->acc[1] = (int16_t *)calloc(cn * 14, sizeof(int16_t));
  d->cbk = (uint8_t *)calloc(bn, 1);
  if (!d->skip || !d->mixed || !d->mvx || !d->mvy || !d->intra || !d->cintra || !d->dcy || !d->dcc[0] || !d->dcc[1] || !d->acy || !d->acc[0] || !d->acc[1] || !d->cbk) goto fail;
  for (int i = 0; i < 8; ++i)
    if (cats_wmv3__vlc_build(&d->t_ac[i], i == 0 ? cats_vc1t_ac0 : i == 1 ? cats_vc1t_ac1 : i == 2 ? cats_vc1t_ac2 : i == 3 ? cats_vc1t_ac3 :
                             i == 4 ? cats_vc1t_ac4 : i == 5 ? cats_vc1t_ac5 : i == 6 ? cats_vc1t_ac6 : cats_vc1t_ac7, cats_vc1t_ac_n[i])) goto fail;
  for (int i = 0; i < 4; ++i)
    if (cats_wmv3__vlc_build(&d->t_mvd[i], cats_vc1t_mvdiff[i], 73) || cats_wmv3__vlc_build(&d->t_cbp[i], cats_vc1t_cbpcy[i], 64) ||
        cats_wmv3__vlc_build(&d->t_4mv[i], cats_vc1t_mv4bp[i], 16)) goto fail;
  for (int i = 0; i < 3; ++i)
    if (cats_wmv3__vlc_build(&d->t_ttmb[i], cats_vc1t_ttmb[i], 16) || cats_wmv3__vlc_build(&d->t_ttblk[i], cats_vc1t_ttblk[i], 8) ||
        cats_wmv3__vlc_build(&d->t_subblk[i], cats_vc1t_subblk[i], 15)) goto fail;
  if (cats_wmv3__vlc_build(&d->t_norm6, cats_vc1t_norm6, 64) || cats_wmv3__vlc_build(&d->t_imode, cats_vc1t_imode, 7)) goto fail;
  {
    static const cats_vc1t_vlc n2[4] = {{0, 1}, {4, 3}, {5, 3}, {3, 2}};
    if (cats_wmv3__vlc_build(&d->t_norm2, n2, 4)) goto fail;
  }
  for (unsigned i = 0; i < 64; ++i) cats_wmv3__vlc_add(&d->t_mbi, cats_msv_mbi[2 * i], cats_msv_mbi[2 * i + 1], (int)i);
  for (int i = 0; i < 2; ++i) {
    const uint32_t *lum = i ? cats_msv_1_dc_lum : cats_msv_0_dc_lum, *chr = i ? cats_msv_1_dc_chroma : cats_msv_0_dc_chroma;
    for (int s = 0; s < 120; ++s) {
      if (cats_wmv3__vlc_add(&d->t_dcl[i], lum[2 * s], lum[2 * s + 1], s)) goto fail;
      if (cats_wmv3__vlc_add(&d->t_dcc[i], chr[2 * s], chr[2 * s + 1], s)) goto fail;
    }
  }
  d->ready = 1;
  return d;
fail:
  cats_wmv3_free(d);
  return NULL;
}

/* ---- transforms ---- */
static inline uint8_t cats_wmv3__clip(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void cats_wmv3__idct8(int16_t *blk)
{
  int16_t tmp[64];
  for (int i = 0; i < 8; ++i) {
    const int16_t *s = blk + i * 8;
    int t1 = 12 * (s[0] + s[4]) + 4, t2 = 12 * (s[0] - s[4]) + 4, t3 = 16 * s[2] + 6 * s[6], t4 = 6 * s[2] - 16 * s[6];
    int t5 = t1 + t3, t6 = t2 + t4, t7 = t2 - t4, t8 = t1 - t3;
    t1 = 16 * s[1] + 15 * s[3] + 9 * s[5] + 4 * s[7];
    t2 = 15 * s[1] - 4 * s[3] - 16 * s[5] - 9 * s[7];
    t3 = 9 * s[1] - 16 * s[3] + 4 * s[5] + 15 * s[7];
    t4 = 4 * s[1] - 9 * s[3] + 15 * s[5] - 16 * s[7];
    int16_t *o = tmp + i * 8;
    o[0] = (int16_t)((t5 + t1) >> 3); o[1] = (int16_t)((t6 + t2) >> 3); o[2] = (int16_t)((t7 + t3) >> 3); o[3] = (int16_t)((t8 + t4) >> 3);
    o[4] = (int16_t)((t8 - t4) >> 3); o[5] = (int16_t)((t7 - t3) >> 3); o[6] = (int16_t)((t6 - t2) >> 3); o[7] = (int16_t)((t5 - t1) >> 3);
  }
  for (int i = 0; i < 8; ++i) {
    const int16_t *s = tmp + i;
    int t1 = 12 * (s[0] + s[32]) + 64, t2 = 12 * (s[0] - s[32]) + 64, t3 = 16 * s[16] + 6 * s[48], t4 = 6 * s[16] - 16 * s[48];
    int t5 = t1 + t3, t6 = t2 + t4, t7 = t2 - t4, t8 = t1 - t3;
    t1 = 16 * s[8] + 15 * s[24] + 9 * s[40] + 4 * s[56];
    t2 = 15 * s[8] - 4 * s[24] - 16 * s[40] - 9 * s[56];
    t3 = 9 * s[8] - 16 * s[24] + 4 * s[40] + 15 * s[56];
    t4 = 4 * s[8] - 9 * s[24] + 15 * s[40] - 16 * s[56];
    int16_t *o = blk + i;
    o[0] = (int16_t)((t5 + t1) >> 7); o[8] = (int16_t)((t6 + t2) >> 7); o[16] = (int16_t)((t7 + t3) >> 7); o[24] = (int16_t)((t8 + t4) >> 7);
    o[32] = (int16_t)((t8 - t4 + 1) >> 7); o[40] = (int16_t)((t7 - t3 + 1) >> 7); o[48] = (int16_t)((t6 - t2 + 1) >> 7); o[56] = (int16_t)((t5 - t1 + 1) >> 7);
  }
}

static const uint8_t cats_wmv3__dcscale[32] = {0, 2, 4, 8, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18, 19, 19, 20, 20, 21, 21};

/* ---- AC coefficient (run, level, last) decoding ---- */
typedef struct { uint8_t run, level; } cats_wmv3__rl;
static uint8_t cats_wmv3__idx_run[8][190], cats_wmv3__idx_level[8][190];
static uint8_t cats_wmv3__dl_level[8][2][44], cats_wmv3__dl_run[8][2][64];   /* [set][last][run] max level / [set][last][level] max run */
static int cats_wmv3__rl_ready;

static void cats_wmv3__rl_init(void)
{
  if (cats_wmv3__rl_ready) return;
  for (int t = 0; t < 8; ++t) {
    unsigned i = 0;
    for (int last = 0; last < 2; ++last) {
      unsigned nr = last ? 44 : 31;
      for (unsigned run = 0; run < nr; ++run) {
        unsigned nl = last ? cats_vc1t_ac_last[t][run] : cats_vc1t_ac_nl[t][run];
        for (unsigned lv = 1; lv <= nl; ++lv, ++i) {
          cats_wmv3__idx_run[t][i] = (uint8_t)run;
          cats_wmv3__idx_level[t][i] = (uint8_t)lv;
          cats_wmv3__dl_level[t][last][run] = (uint8_t)lv;
          if (run > cats_wmv3__dl_run[t][last][lv]) cats_wmv3__dl_run[t][last][lv] = (uint8_t)run;
        }
      }
    }
  }
  cats_wmv3__rl_ready = 1;
}

static unsigned cats_wmv3__nonlast_count(int t)
{
  unsigned n = 0;
  for (int r = 0; r < 31; ++r) n += cats_vc1t_ac_nl[t][r];
  return n;
}

/* returns 0 on success, run/level/last through pointers */
static int cats_wmv3__ac(cats_wmv3 *d, cats_wmv3__br *b, int set, int *run, int *level, int *last)
{
  int idx = cats_wmv3__vlc_get(&d->t_ac[set], b);
  unsigned nl = cats_wmv3__nonlast_count(set), esc = cats_vc1t_ac_n[set] - 1u;
  if (idx < 0) return -1;
  if ((unsigned)idx != esc) {
    *run = cats_wmv3__idx_run[set][idx];
    *level = cats_wmv3__idx_level[set][idx];
    *last = (unsigned)idx >= nl;
    if (cats_wmv3__get1(b)) *level = -*level;
    return 0;
  }
  int mode = cats_wmv3__dec210(b);
  if (mode != 2) {
    idx = cats_wmv3__vlc_get(&d->t_ac[set], b);
    if (idx < 0 || (unsigned)idx == esc) return -1;
    int r = cats_wmv3__idx_run[set][idx], l = cats_wmv3__idx_level[set][idx], ls = (unsigned)idx >= nl;
    if (mode == 0) l += cats_wmv3__dl_level[set][ls][r];
    else r += cats_wmv3__dl_run[set][ls][l] + 1;
    if (cats_wmv3__get1(b)) l = -l;
    *run = r; *level = l; *last = ls;
    return 0;
  }
  *last = (int)cats_wmv3__get1(b);
  if (!d->esc3_len) {
    if (d->pq < 8) {
      d->esc3_len = (int)cats_wmv3__get(b, 3);
      if (!d->esc3_len) d->esc3_len = (int)cats_wmv3__get(b, 2) + 8;
    } else d->esc3_len = cats_wmv3__unary(b, 1, 6) + 2;
    d->esc3_run = 3 + (int)cats_wmv3__get(b, 2);
  }
  *run = (int)cats_wmv3__get(b, (unsigned)d->esc3_run);
  int sign = (int)cats_wmv3__get1(b);
  *level = (int)cats_wmv3__get(b, (unsigned)d->esc3_len);
  if (sign) *level = -*level;
  return 0;
}

/* ---- bit-planes ---- */
/* row-skip / column-skip coding of a sub-rectangle at (x0,0) */
static void cats_wmv3__rowskip(uint8_t *plane, unsigned stride, unsigned x0, unsigned w, unsigned h, cats_wmv3__br *b)
{
  for (unsigned y = 0; y < h; ++y)
    if (cats_wmv3__get1(b)) for (unsigned x = 0; x < w; ++x) plane[y * stride + x0 + x] = (uint8_t)cats_wmv3__get1(b);
}
static void cats_wmv3__colskip(uint8_t *plane, unsigned stride, unsigned x0, unsigned w, unsigned h, cats_wmv3__br *b)
{
  for (unsigned x = 0; x < w; ++x)
    if (cats_wmv3__get1(b)) for (unsigned y = 0; y < h; ++y) plane[y * stride + x0 + x] = (uint8_t)cats_wmv3__get1(b);
}

static int cats_wmv3__bitplane(cats_wmv3 *d, cats_wmv3__br *b, uint8_t *plane, int *raw)
{
  unsigned w = d->mbw, h = d->mbh;
  int invert = (int)cats_wmv3__get1(b);
  int imode = cats_wmv3__vlc_get(&d->t_imode, b);   /* 0 raw, 1 norm2, 2 diff2, 3 norm6, 4 diff6, 5 rowskip, 6 colskip */
  *raw = 0;
  if (imode < 0) return -1;
  memset(plane, 0, (size_t)w * h);
  switch (imode) {
  case 0:
    *raw = 1;
    return 0;
  case 1: case 2: {
    size_t i = 0, n = (size_t)w * h;
    if (n & 1) plane[i++] = (uint8_t)cats_wmv3__get1(b);
    for (; i < n; i += 2) {
      int s = cats_wmv3__vlc_get(&d->t_norm2, b);
      if (s < 0) return -1;
      plane[i] = (uint8_t)(s & 1);
      plane[i + 1] = (uint8_t)(s >> 1);
    }
    break;
  }
  case 3: case 4: {
    unsigned x, y;
    if (!(h % 3) && (w % 3)) {                       /* 2 wide x 3 high tiles */
      for (y = 0; y < h; y += 3)
        for (x = w & 1; x < w; x += 2) {
          int c = cats_wmv3__vlc_get(&d->t_norm6, b);
          if (c < 0) return -1;
          plane[y * w + x] = (uint8_t)(c & 1); plane[y * w + x + 1] = (uint8_t)((c >> 1) & 1);
          plane[(y + 1) * w + x] = (uint8_t)((c >> 2) & 1); plane[(y + 1) * w + x + 1] = (uint8_t)((c >> 3) & 1);
          plane[(y + 2) * w + x] = (uint8_t)((c >> 4) & 1); plane[(y + 2) * w + x + 1] = (uint8_t)((c >> 5) & 1);
        }
      if (w & 1) cats_wmv3__colskip(plane, w, 0, 1, h, b);
    } else {                                         /* 3 wide x 2 high tiles */
      for (y = h & 1; y < h; y += 2)
        for (x = w % 3; x < w; x += 3) {
          int c = cats_wmv3__vlc_get(&d->t_norm6, b);
          if (c < 0) return -1;
          plane[y * w + x] = (uint8_t)(c & 1); plane[y * w + x + 1] = (uint8_t)((c >> 1) & 1); plane[y * w + x + 2] = (uint8_t)((c >> 2) & 1);
          plane[(y + 1) * w + x] = (uint8_t)((c >> 3) & 1); plane[(y + 1) * w + x + 1] = (uint8_t)((c >> 4) & 1); plane[(y + 1) * w + x + 2] = (uint8_t)((c >> 5) & 1);
        }
      if (w % 3) cats_wmv3__colskip(plane, w, 0, w % 3, h, b);
      if (h & 1) cats_wmv3__rowskip(plane, w, w % 3, w - w % 3, 1, b);
    }
    break;
  }
  case 5:
    for (unsigned y = 0; y < h; ++y)
      if (cats_wmv3__get1(b)) for (unsigned x = 0; x < w; ++x) plane[y * w + x] = (uint8_t)cats_wmv3__get1(b);
    break;
  case 6:
    for (unsigned x = 0; x < w; ++x)
      if (cats_wmv3__get1(b)) for (unsigned y = 0; y < h; ++y) plane[y * w + x] = (uint8_t)cats_wmv3__get1(b);
    break;
  }
  if (imode == 2 || imode == 4) {
    plane[0] ^= (uint8_t)invert;
    for (unsigned x = 1; x < w; ++x) plane[x] ^= plane[x - 1];
    for (unsigned y = 1; y < h; ++y) {
      uint8_t *p = plane + (size_t)y * w;
      p[0] ^= p[-(ptrdiff_t)w];
      for (unsigned x = 1; x < w; ++x) {
        if (p[x - 1] != p[x - (ptrdiff_t)w]) p[x] ^= (uint8_t)invert;
        else p[x] ^= p[x - 1];
      }
    }
  } else if (invert) {
    for (size_t i = 0; i < (size_t)w * h; ++i) plane[i] ^= 1;
  }
  return 0;
}


/* ---- motion compensation ---- */
static const int8_t cats_wmv3__qf[4][4] = {{0, 1, 0, 0}, {-4, 53, 18, -3}, {-1, 9, 9, -1}, {-3, 18, 53, -4}};

/* gather a (w+3)x(h+3) window with its origin at (x-1,y-1), clamped to the plane */
static void cats_wmv3__window(uint8_t *win, const uint8_t *pl, int stride, int pw, int ph, int x, int y, int w, int h)
{
  for (int j = 0; j < h + 3; ++j) {
    int yy = y - 1 + j;
    yy = yy < 0 ? 0 : yy >= ph ? ph - 1 : yy;
    const uint8_t *r = pl + (size_t)yy * (unsigned)stride;
    uint8_t *o = win + j * 19;
    if (x - 1 >= 0 && x + w + 2 <= pw) memcpy(o, r + x - 1, (size_t)w + 3);
    else for (int i = 0; i < w + 3; ++i) {
        int xx = x - 1 + i;
        o[i] = r[xx < 0 ? 0 : xx >= pw ? pw - 1 : xx];
      }
  }
}

/* luma prediction of a w x h block; mv in quarter samples; bil: half-sample bilinear */
static void cats_wmv3__mc_luma(uint8_t *dst, int dstride, const uint8_t *pl, int stride, int pw, int ph, int x, int y, int w, int h, int mvx, int mvy, int bil, int rnd)
{
  uint8_t win[19 * 19];
  int ix = mvx >> 2, iy = mvy >> 2, fx = mvx & 3, fy = mvy & 3;
  cats_wmv3__window(win, pl, stride, pw, ph, x + ix, y + iy, w, h);
  for (int j = 0; j < h; ++j) {
    uint8_t *o = dst + (size_t)j * (unsigned)dstride;
    const uint8_t *c = win + (j + 1) * 19 + 1;
    if (!fx && !fy) { memcpy(o, c, (size_t)w); continue; }
    if (bil) {
      for (int i = 0; i < w; ++i) {
        int a = c[i], b = c[i + 1], cc = c[i + 19], dd = c[i + 20];
        if (fx && fy) o[i] = (uint8_t)((a + b + cc + dd + 2 - rnd) >> 2);
        else if (fx) o[i] = (uint8_t)((a + b + 1 - rnd) >> 1);
        else o[i] = (uint8_t)((a + cc + 1 - rnd) >> 1);
      }
    } else if (fx && fy) {
      int sh = ((fx == 2 ? 1 : 5) + (fy == 2 ? 1 : 5)) / 2;
      for (int i = 0; i < w; ++i) {
        int v = 0;
        for (int k = 0; k < 4; ++k) {
          const uint8_t *s = c + i + k - 1;
          int a = cats_wmv3__qf[fy][0] * s[-19] + cats_wmv3__qf[fy][1] * s[0] + cats_wmv3__qf[fy][2] * s[19] + cats_wmv3__qf[fy][3] * s[38];
          v += cats_wmv3__qf[fx][k] * ((a + (1 << (sh - 1)) + rnd - 1) >> sh);
        }
        o[i] = cats_wmv3__clip((v + 64 - rnd) >> 7);
      }
    } else {
      int f = fx ? fx : fy, sh = f == 2 ? 4 : 6, st = fx ? 1 : 19, r = (1 << (sh - 1)) - (fx ? rnd : 1 - rnd);
      for (int i = 0; i < w; ++i) {
        const uint8_t *s = c + i;
        int v = cats_wmv3__qf[f][0] * s[-st] + cats_wmv3__qf[f][1] * s[0] + cats_wmv3__qf[f][2] * s[st] + cats_wmv3__qf[f][3] * s[2 * st];
        o[i] = cats_wmv3__clip((v + r) >> sh);
      }
    }
  }
}

/* chroma prediction: bilinear, mv in quarter chroma samples */
static void cats_wmv3__mc_chroma(uint8_t *dst, int dstride, const uint8_t *pl, int stride, int pw, int ph, int x, int y, int w, int h, int mvx, int mvy, int rnd)
{
  uint8_t win[19 * 19];
  int ix = mvx >> 2, iy = mvy >> 2, fx = mvx & 3, fy = mvy & 3;
  cats_wmv3__window(win, pl, stride, pw, ph, x + ix, y + iy, w, h);
  for (int j = 0; j < h; ++j) {
    const uint8_t *c = win + (j + 1) * 19 + 1;
    uint8_t *o = dst + (size_t)j * (unsigned)dstride;
    for (int i = 0; i < w; ++i)
      o[i] = (uint8_t)(((4 - fx) * (4 - fy) * c[i] + fx * (4 - fy) * c[i + 1] + (4 - fx) * fy * c[i + 19] + fx * fy * c[i + 20] + 8 - rnd) >> 4);
  }
}

static int cats_wmv3__uvmv(const cats_wmv3 *d, int m)
{
  int q = (m + ((m & 3) == 3)) >> 1;
  if (d->fastuvmc) q = q + (q < 0 ? (q & 1) : -(q & 1));
  return q;
}

/* ---- block-grid helpers ---- */
#define CATS_WMV3_G(d, bx, by) ((size_t)((by) + 1) * (size_t)(d)->bw + (size_t)((bx) + 1))
#define CATS_WMV3_C(d, mx, my) ((size_t)((my) + 1) * (d)->mbw + 2 * (size_t)((my) + 1) + (size_t)(mx) + 1)

/* returns 0 ok. out: pixel residual/pixels in blk (raster, after dequant); mode 0 = intra */
static int cats_wmv3__block_intra(cats_wmv3 *d, cats_wmv3__br *b, int n, int mbx, int mby, int ac_pred, int coded, int16_t *blk)
{
  int16_t q[64];
  memset(q, 0, sizeof q);
  int luma = n < 4, pq = d->pq;
  int16_t *dcb, *acb;
  size_t pos;
  if (luma) {
    int bx = 2 * mbx + (n & 1), by = 2 * mby + (n >> 1);
    pos = CATS_WMV3_G(d, bx, by);
    dcb = d->dcy; acb = d->acy;
  } else {
    pos = CATS_WMV3_C(d, mbx, mby);
    dcb = d->dcc[n - 4]; acb = d->acc[n - 4];
  }
  size_t up = pos - (luma ? (size_t)d->bw : (size_t)d->mbw + 2), lf = pos - 1, ul = up - 1;
  /* differential DC */
  const cats_wmv3__vlc *dt = luma ? &d->t_dcl[d->dc_table] : &d->t_dcc[d->dc_table];
  int sym = cats_wmv3__vlc_get(dt, b);
  if (sym < 0) return -1;
  int dcdiff = sym;
  if (dcdiff) {
    if (dcdiff == 119) dcdiff = (int)cats_wmv3__get(b, pq == 1 ? 10 : pq == 2 ? 9 : 8);
    else if (pq == 1) dcdiff = (dcdiff << 2) + (int)cats_wmv3__get(b, 2) - 3;
    else if (pq == 2) dcdiff = (dcdiff << 1) + (int)cats_wmv3__get1(b) - 1;
    if (cats_wmv3__get1(b)) dcdiff = -dcdiff;
  }
  int a = dcb[up], bb = dcb[ul], c = dcb[lf], pred, dir;
  int pm = d->ptype != CATS_WMV3_I, a_av = 1, c_av = 1;
  if (pm) {   /* P picture: neighbours are used only when they are intra; predictor 0 otherwise */
    if (luma) {
      size_t gg = pos;
      a_av = (mby > 0 || n >= 2) && d->intra[gg - d->bw];
      c_av = (mbx > 0 || (n & 1)) && d->intra[gg - 1];
    } else {
      size_t mi = (size_t)mby * d->mbw + mbx;
      a_av = mby > 0 && d->cintra[mi - d->mbw];
      c_av = mbx > 0 && d->cintra[mi - 1];
    }
    if (c_av && (!a_av || abs(a - bb) <= abs(bb - c))) { pred = c; dir = 1; }
    else if (a_av) { pred = a; dir = 0; }
    else { pred = 0; dir = 1; }
    if (!a_av) dir = 1;
    if (!c_av) dir = 0;
    if (!a_av && !c_av) ac_pred = 0;
  } else if (abs(a - bb) <= abs(bb - c)) { pred = c; dir = 1; } else { pred = a; dir = 0; }
  int dc = pred + dcdiff;
#ifdef CATS_WMV3_TRACE
  fprintf(stderr, "  intra n=%d pm=%d a_av=%d c_av=%d dir=%d ac_pred=%d pred=%d dcdiff=%d a=%d b=%d c=%d\n", n, pm, a_av, c_av, dir, ac_pred, pred, dcdiff, a, bb, c);
#endif
  dcb[pos] = (int16_t)dc;
  q[0] = (int16_t)dc;
  /* AC */
  const uint8_t *scan = cats_vc1t_zz8[pm ? 0 : ac_pred ? (dir ? 3 : 2) : 1];
  if (coded) {
    int set = n < 4 ? d->codingset[0] : d->codingset[1];
    int i = 1;
    for (;;) {
      int run, level, last;
      if (cats_wmv3__ac(d, b, set, &run, &level, &last)) return -1;
      i += run;
      if (i > 63) return -1;
      q[scan[i]] = (int16_t)level;
      i++;
      if (last) break;
      if (i > 63) return -1;
    }
  }
  if (ac_pred) {
    const int16_t *nb = acb + (dir ? lf : up) * 14;
    if (dir) for (int k = 1; k < 8; ++k) q[k * 8] = (int16_t)(q[k * 8] + nb[7 + k - 1]);
    else for (int k = 1; k < 8; ++k) q[k] = (int16_t)(q[k] + nb[k - 1]);
  }
  int16_t *sv = acb + pos * 14;
  for (int k = 1; k < 8; ++k) { sv[k - 1] = q[k]; sv[7 + k - 1] = q[k * 8]; }
  /* dequantise */
  int scale = pq * 2 + d->halfpq;
  for (int k = 1; k < 64; ++k) if (q[k]) q[k] = (int16_t)(q[k] * scale + (d->pquantizer ? 0 : (q[k] < 0 ? -pq : pq)));
  q[0] = (int16_t)(q[0] * cats_wmv3__dcscale[pq]);
  memcpy(blk, q, sizeof q);
  cats_wmv3__idct8(blk);
  if (pm) for (int k = 0; k < 64; ++k) blk[k] = (int16_t)(blk[k] + 128);
  return 0;
}

/* partial transforms on a sub-block inside an 8x8 coefficient array (stride 8); the residual replaces the coefficients */
static void cats_wmv3__idct_4pt_rows(int16_t *c, int rows)   /* 4-point row pass: c[r*8 + 0..3] */
{
  for (int r = 0; r < rows; ++r) {
    int16_t *s = c + r * 8;
    int t1 = 17 * (s[0] + s[2]) + 4, t2 = 17 * (s[0] - s[2]) + 4, t3 = 22 * s[1] + 10 * s[3], t4 = 22 * s[3] - 10 * s[1];
    s[0] = (int16_t)((t1 + t3) >> 3); s[1] = (int16_t)((t2 - t4) >> 3); s[2] = (int16_t)((t2 + t4) >> 3); s[3] = (int16_t)((t1 - t3) >> 3);
  }
}
static void cats_wmv3__idct_4pt_cols(int16_t *c, int cols)   /* 4-point column pass: c[0,8,16,24 + x] */
{
  for (int x = 0; x < cols; ++x) {
    int16_t *s = c + x;
    int t1 = 17 * (s[0] + s[16]) + 64, t2 = 17 * (s[0] - s[16]) + 64, t3 = 22 * s[8] + 10 * s[24], t4 = 22 * s[24] - 10 * s[8];
    s[0] = (int16_t)((t1 + t3) >> 7); s[8] = (int16_t)((t2 - t4) >> 7); s[16] = (int16_t)((t2 + t4) >> 7); s[24] = (int16_t)((t1 - t3) >> 7);
  }
}
static void cats_wmv3__idct_8pt_rows(int16_t *c, int rows)
{
  for (int r = 0; r < rows; ++r) {
    int16_t *s = c + r * 8;
    int t1 = 12 * (s[0] + s[4]) + 4, t2 = 12 * (s[0] - s[4]) + 4, t3 = 16 * s[2] + 6 * s[6], t4 = 6 * s[2] - 16 * s[6];
    int t5 = t1 + t3, t6 = t2 + t4, t7 = t2 - t4, t8 = t1 - t3;
    t1 = 16 * s[1] + 15 * s[3] + 9 * s[5] + 4 * s[7];
    t2 = 15 * s[1] - 4 * s[3] - 16 * s[5] - 9 * s[7];
    t3 = 9 * s[1] - 16 * s[3] + 4 * s[5] + 15 * s[7];
    t4 = 4 * s[1] - 9 * s[3] + 15 * s[5] - 16 * s[7];
    s[0] = (int16_t)((t5 + t1) >> 3); s[1] = (int16_t)((t6 + t2) >> 3); s[2] = (int16_t)((t7 + t3) >> 3); s[3] = (int16_t)((t8 + t4) >> 3);
    s[4] = (int16_t)((t8 - t4) >> 3); s[5] = (int16_t)((t7 - t3) >> 3); s[6] = (int16_t)((t6 - t2) >> 3); s[7] = (int16_t)((t5 - t1) >> 3);
  }
}
static void cats_wmv3__idct_8pt_cols(int16_t *c, int cols)
{
  for (int x = 0; x < cols; ++x) {
    int16_t *s = c + x;
    int t1 = 12 * (s[0] + s[32]) + 64, t2 = 12 * (s[0] - s[32]) + 64, t3 = 16 * s[16] + 6 * s[48], t4 = 6 * s[16] - 16 * s[48];
    int t5 = t1 + t3, t6 = t2 + t4, t7 = t2 - t4, t8 = t1 - t3;
    t1 = 16 * s[8] + 15 * s[24] + 9 * s[40] + 4 * s[56];
    t2 = 15 * s[8] - 4 * s[24] - 16 * s[40] - 9 * s[56];
    t3 = 9 * s[8] - 16 * s[24] + 4 * s[40] + 15 * s[56];
    t4 = 4 * s[8] - 9 * s[24] + 15 * s[40] - 16 * s[56];
    s[0] = (int16_t)((t5 + t1) >> 7); s[8] = (int16_t)((t6 + t2) >> 7); s[16] = (int16_t)((t7 + t3) >> 7); s[24] = (int16_t)((t8 + t4) >> 7);
    s[32] = (int16_t)((t8 - t4 + 1) >> 7); s[40] = (int16_t)((t7 - t3 + 1) >> 7); s[48] = (int16_t)((t6 - t2 + 1) >> 7); s[56] = (int16_t)((t5 - t1 + 1) >> 7);
  }
}

static uint8_t cats_wmv3__symtt[8] = {0, 1, 2, 3, 4, 5, 6, 7};   /* TTMB symbol & 7 -> transform type */
static const uint8_t cats_wmv3__ttblk_to_tt[3][8] = {{3, 6, 0, 7, 2, 1, 4, 5}, {0, 4, 5, 7, 3, 6, 1, 2}, {0, 6, 7, 1, 4, 5, 3, 2}};

/* inter block with a variable-size transform (vstransform streams). ttmb: transform type (bits 0-2, TT_8X8 0,
 * 8X4_BOTTOM 1, 8X4_TOP 2, 8X4 3, 4X8_RIGHT 4, 4X8_LEFT 5, 4X8 6, 4X4 7), bit 3: per-block sub-block patterns. */
static int cats_wmv3__block_inter_tt(cats_wmv3 *d, cats_wmv3__br *b, int16_t *blk, int ttmb, int first_block)
{
  int ttblk = ttmb < 0 ? 0 : cats_wmv3__symtt[ttmb & 7], subblkpat = 0;
  if (ttmb == -1) {
    int v = cats_wmv3__vlc_get(&d->t_ttblk[d->tt_index], b);
    if (v < 0) return -1;
    ttblk = cats_wmv3__ttblk_to_tt[d->tt_index][v];
  }
#ifdef CATS_WMV3_TRACE
  fprintf(stderr, "  blk ttmb=%d first=%d pos=%zu\n", ttmb, first_block, b->pos);
#endif
  if (ttblk == 7) {
    int v = cats_wmv3__vlc_get(&d->t_subblk[d->tt_index], b);
    if (v < 0) return -1;
    subblkpat = ~(v + 1);
  }
  if (ttblk != 0 && ttblk != 7 && ((d->ttmbf || (ttmb != -1 && (ttmb & 8) && !first_block)) || (!d->res_rtm && !first_block))) {
    subblkpat = cats_wmv3__dec012(b);
    if (subblkpat) subblkpat ^= 3;
    if (ttblk == 1 || ttblk == 2) ttblk = 3;
    if (ttblk == 4 || ttblk == 5) ttblk = 6;
  }
  if (ttblk == 1 || ttblk == 2) { subblkpat = 2 - (ttblk == 2); ttblk = 3; }
  if (ttblk == 4 || ttblk == 5) { subblkpat = 2 - (ttblk == 5); ttblk = 6; }
  memset(blk, 0, 64 * sizeof(int16_t));
  int set = d->codingset[2], scale = d->pq * 2 + d->halfpq;
  int nsub = ttblk == 0 ? 1 : ttblk == 7 ? 4 : 2;
  for (int j = 0; j < nsub; ++j) {
    int last = 0, i = 0, off, maxi;
    const uint8_t *zz;
    if (ttblk == 0) { off = 0; maxi = 64; zz = cats_vc1t_zz8[0]; }
    else if (ttblk == 7) { last = subblkpat & (1 << (3 - j)); off = (j & 1) * 4 + (j & 2) * 16; maxi = 16; zz = cats_vc1t_zz44[1]; }
    else if (ttblk == 3) { last = subblkpat & (1 << (1 - j)); off = j * 32; maxi = 32; zz = cats_vc1t_zz84[0]; }
    else { last = subblkpat & (1 << (1 - j)); off = j * 4; maxi = 32; zz = cats_vc1t_zz48[0]; }
    int coded = !last;
#ifdef CATS_WMV3_TRACE
    fprintf(stderr, "   sub %d tt=%d pat=%x coded=%d pos=%zu\n", j, ttblk, subblkpat & 15, coded, b->pos);
#endif
    while (!last) {
      int run, level;
      if (cats_wmv3__ac(d, b, set, &run, &level, &last)) return -1;
#ifdef CATS_WMV3_TRACE
      fprintf(stderr, "    run %d lvl %d last %d\n", run, level, last);
#endif
      i += run;
      if (i >= maxi) return -1;
      blk[zz[i] + off] = (int16_t)(level * scale + (d->pquantizer ? 0 : (level < 0 ? -d->pq : d->pq)));
      i++;
    }
    if (!coded) continue;
    if (ttblk == 7) { cats_wmv3__idct_4pt_rows(blk + off, 4); cats_wmv3__idct_4pt_cols(blk + off, 4); }
    else if (ttblk == 3) { cats_wmv3__idct_8pt_rows(blk + off, 4); cats_wmv3__idct_4pt_cols(blk + off, 8); }
    else if (ttblk == 6) { cats_wmv3__idct_4pt_rows(blk + off, 8); cats_wmv3__idct_8pt_cols(blk + off, 4); }
    else cats_wmv3__idct8(blk);
  }
  return 0;
}

static int cats_wmv3__block_inter(cats_wmv3 *d, cats_wmv3__br *b, int16_t *blk)
{
  memset(blk, 0, 64 * sizeof(int16_t));
  int set = d->codingset[2], i = 0, scale = d->pq * 2 + d->halfpq;
  const uint8_t *scan = cats_vc1t_zz8[0];
  for (;;) {
    int run, level, last;
    if (cats_wmv3__ac(d, b, set, &run, &level, &last)) return -1;
    i += run;
    if (i > 63) return -1;
    blk[scan[i]] = (int16_t)(level * scale + (d->pquantizer ? 0 : (level < 0 ? -d->pq : d->pq)));
    i++;
    if (last) break;
    if (i > 63) return -1;
  }
  cats_wmv3__idct8(blk);
  return 0;
}

static void cats_wmv3__put_intra(cats_wmv3 *d, int n, int mbx, int mby, const int16_t *blk)
{
  uint8_t *dst;
  unsigned st;
  if (n < 4) { st = d->ys; dst = d->pl[0][0] + (size_t)(mby * 16 + (n >> 1) * 8) * st + (unsigned)(mbx * 16 + (n & 1) * 8); }
  else { st = d->cs; dst = d->pl[0][n - 3] + (size_t)(mby * 8) * st + (unsigned)(mbx * 8); }
  for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) dst[(size_t)y * st + (unsigned)x] = cats_wmv3__clip(blk[y * 8 + x]);
}
static void cats_wmv3__add_inter(cats_wmv3 *d, int n, int mbx, int mby, const int16_t *blk)
{
  uint8_t *dst;
  unsigned st;
  if (n < 4) { st = d->ys; dst = d->pl[0][0] + (size_t)(mby * 16 + (n >> 1) * 8) * st + (unsigned)(mbx * 16 + (n & 1) * 8); }
  else { st = d->cs; dst = d->pl[0][n - 3] + (size_t)(mby * 8) * st + (unsigned)(mbx * 8); }
  for (int y = 0; y < 8; ++y) for (int x = 0; x < 8; ++x) {
      uint8_t *p = dst + (size_t)y * st + (unsigned)x;
      *p = cats_wmv3__clip(*p + blk[y * 8 + x]);
    }
}

/* ---- picture level ---- */
static void cats_wmv3__reset_pred(cats_wmv3 *d)
{
  size_t bn = (size_t)d->bw * (d->mbh * 2 + 2), cn = (size_t)(d->mbw + 2) * (d->mbh + 2);
  int sc = cats_wmv3__dcscale[d->pq] ? cats_wmv3__dcscale[d->pq] : 1;
  int16_t init = d->ptype == CATS_WMV3_I ? (int16_t)((1024 + sc / 2) / sc) : 0;   /* P: inter blocks predict as 0 */
  for (size_t i = 0; i < bn; ++i) d->dcy[i] = init;
  for (size_t i = 0; i < cn; ++i) d->dcc[0][i] = d->dcc[1][i] = init;
  memset(d->acy, 0, bn * 14 * sizeof(int16_t));
  memset(d->acc[0], 0, cn * 14 * sizeof(int16_t));
  memset(d->acc[1], 0, cn * 14 * sizeof(int16_t));
  memset(d->cbk, 0, bn);
  memset(d->intra, 0, bn); memset(d->cintra, 0, (size_t)d->mbw * d->mbh);
  memset(d->mvx, 0, bn * sizeof(int16_t));
  memset(d->mvy, 0, bn * sizeof(int16_t));
}

static int cats_wmv3__i_picture(cats_wmv3 *d, cats_wmv3__br *b)
{
  for (unsigned my = 0; my < d->mbh; ++my)
    for (unsigned mx = 0; mx < d->mbw; ++mx) {
      int code = cats_wmv3__vlc_get(&d->t_mbi, b);
#ifdef CATS_WMV3_DEBUG
      if (code < 0) fprintf(stderr, "mbi fail at mb %u,%u pos %zu\n", mx, my, b->pos);
#endif
      if (code < 0) return -1;
      int cbp = 0;
      for (int i = 0; i < 6; ++i) {
        int val = (code >> (5 - i)) & 1;
        if (i < 4) {
          int bx = 2 * (int)mx + (i & 1), by = 2 * (int)my + (i >> 1);
          size_t g = CATS_WMV3_G(d, bx, by);
          int pa = d->cbk[g - 1], pb = d->cbk[g - d->bw - 1], pc = d->cbk[g - d->bw];
          val ^= (pb == pc) ? pa : pc;
          d->cbk[g] = (uint8_t)val;
        }
        cbp |= val << (5 - i);
      }
      int ac_pred = (int)cats_wmv3__get1(b);
      for (int i = 0; i < 6; ++i) {
        int16_t blk[64];
        if (cats_wmv3__block_intra(d, b, i, (int)mx, (int)my, ac_pred, (cbp >> (5 - i)) & 1, blk)) {
#ifdef CATS_WMV3_DEBUG
          fprintf(stderr, "block fail mb %u,%u blk %d cbp %x acpred %d pos %zu\n", mx, my, i, cbp, ac_pred, b->pos);
#endif
          return -1;
        }
        cats_wmv3__put_intra(d, i, (int)mx, (int)my, blk);
      }
    }
  return 0;
}

/* GET_MVDATA: returns -1 on error; *intra, *coef set */
static int cats_wmv3__mvdata(cats_wmv3 *d, cats_wmv3__br *b, int *dx, int *dy, int *intra, int *coef)
{
  static const uint8_t size_table[6] = {0, 2, 3, 4, 5, 8}, offset_table[6] = {0, 1, 3, 7, 15, 31};
  int s = cats_wmv3__vlc_get(&d->t_mvd[d->mv_table], b);
  if (s < 0) return -1;
  int index = 1 + s;
  *coef = 0; *intra = 0;
  if (index > 36) { *coef = 1; index -= 37; }
  if (!index) { *dx = *dy = 0; }
  else if (index == 35) {
    *dx = (int)cats_wmv3__get(b, (unsigned)(d->k_x - 1 + d->quarter));
    *dy = (int)cats_wmv3__get(b, (unsigned)(d->k_y - 1 + d->quarter));
  } else if (index == 36) { *dx = *dy = 0; *intra = 1; }
  else {
    int i1 = index % 6, val = (!d->quarter && i1 == 5) ? 1 : 0;
    val = size_table[i1] - val > 0 ? (int)cats_wmv3__get(b, (unsigned)(size_table[i1] - val)) : 0;
    int sign = 0 - (val & 1);
    *dx = (sign ^ ((val >> 1) + offset_table[i1])) - sign;
    i1 = index / 6;
    val = (!d->quarter && i1 == 5) ? 1 : 0;
    val = size_table[i1] - val > 0 ? (int)cats_wmv3__get(b, (unsigned)(size_table[i1] - val)) : 0;
    sign = 0 - (val & 1);
    *dy = (sign ^ ((val >> 1) + offset_table[i1])) - sign;
  }
  return 0;
}

static int cats_wmv3__med(int a, int b, int c)
{
  int mx = a > b ? a : b, mn = a < b ? a : b;
  return c > mx ? mx : c < mn ? mn : c;
}

/* predict the MV of luma block n in MB (mx,my), add dmv, store in all blocks it covers (mv1) or block n */
static int cats_wmv3__predmv(cats_wmv3 *d, cats_wmv3__br *b, int n, int mx, int my, int dmx, int dmy, int mv1)
{
  int bx = 2 * mx + (n & 1), by = 2 * my + (n >> 1);
  if (mv1) { bx = 2 * mx; by = 2 * my; n = 0; }
  size_t g = CATS_WMV3_G(d, bx, by), ga = g - d->bw, gc = g - 1, gb;
  int a_valid = by > 0, c_valid = bx > 0, last = mx == (int)d->mbw - 1;
  int off;
  if (mv1) off = last ? -1 : 2;
  else off = n == 0 ? (mx > 0 ? -1 : 1) : n == 1 ? (last ? -1 : 1) : n == 2 ? 1 : -1;
  gb = (size_t)((ptrdiff_t)ga + off);
  int ax = d->mvx[ga], ay = d->mvy[ga], bxv = d->mvx[gb], byv = d->mvy[gb], cx = d->mvx[gc], cy = d->mvy[gc];
  int px, py;
  if (a_valid) {
    if (d->mbw == 1) { px = ax; py = ay; }
    else { px = cats_wmv3__med(ax, bxv, cx); py = cats_wmv3__med(ay, byv, cy); }
  } else if (c_valid) { px = cx; py = cy; }
  else px = py = 0;
  /* pullback */
  int qx = (mx << 6) + ((!mv1 && (n & 1)) ? 32 : 0), qy = (my << 6) + ((!mv1 && (n >> 1)) ? 32 : 0);
  int X = ((int)d->mbw << 6) - 4, Y = ((int)d->mbh << 6) - 4, lo = mv1 ? -60 : -28;
  if (qx + px < lo) px = lo - qx; else if (qx + px > X) px = X - qx;
  if (qy + py < lo) py = lo - qy; else if (qy + py > Y) py = Y - qy;
  /* hybrid prediction */
  if (a_valid && c_valid) {
    int s;
    if (d->intra[ga]) s = abs(px) + abs(py); else s = abs(px - ax) + abs(py - ay);
    if (s > 32) {
      if (cats_wmv3__get1(b)) { px = ax; py = ay; } else { px = cx; py = cy; }
    } else {
      if (d->intra[gc]) s = abs(px) + abs(py); else s = abs(px - cx) + abs(py - cy);
      if (s > 32) {
        if (cats_wmv3__get1(b)) { px = ax; py = ay; } else { px = cx; py = cy; }
      }
    }
  }
  int rx = d->range_x, ry = d->range_y;
  if (!d->quarter) { dmx *= 2; dmy *= 2; }
  int mvx = ((px + dmx + rx) & (2 * rx - 1)) - rx, mvy = ((py + dmy + ry) & (2 * ry - 1)) - ry;
  if (mv1) {
    size_t gg[4] = {g, g + 1, g + d->bw, g + d->bw + 1};
    for (int k = 0; k < 4; ++k) { d->mvx[gg[k]] = (int16_t)mvx; d->mvy[gg[k]] = (int16_t)mvy; }
  } else { d->mvx[g] = (int16_t)mvx; d->mvy[g] = (int16_t)mvy; }
  return 0;
}

static void cats_wmv3__mc_mb(cats_wmv3 *d, int mx, int my, int fourmv, const uint8_t *const *ref)
{
  int pw = (int)d->ys, ph = (int)d->mbh * 16, cw = (int)d->cs, ch = (int)d->mbh * 8;
  int bil = d->mvmode == CATS_WMV3_MV_HPEL_BILIN;
  uint8_t *dy = d->pl[0][0] + (size_t)(my * 16) * d->ys + (unsigned)(mx * 16);
  size_t g = CATS_WMV3_G(d, 2 * mx, 2 * my);
  int ux, uy;
  if (!fourmv) {
    int vx = d->mvx[g], vy = d->mvy[g];
    cats_wmv3__mc_luma(dy, (int)d->ys, ref[0], pw, pw, ph, mx * 16, my * 16, 16, 16, vx, vy, bil, d->rnd);
    ux = cats_wmv3__uvmv(d, vx); uy = cats_wmv3__uvmv(d, vy);
  } else {
    size_t gg[4] = {g, g + 1, g + d->bw, g + d->bw + 1};
    int tx[4], ty[4], cnt = 0, ix[4];
    for (int k = 0; k < 4; ++k) {
      if (d->intra[gg[k]]) continue;
      tx[k] = d->mvx[gg[k]]; ty[k] = d->mvy[gg[k]];
      ix[cnt++] = k;
      cats_wmv3__mc_luma(dy + (size_t)(k >> 1) * 8 * d->ys + (k & 1) * 8, (int)d->ys, ref[0], pw, pw, ph, mx * 16 + (k & 1) * 8, my * 16 + (k >> 1) * 8, 8, 8, tx[k], ty[k], bil, d->rnd);
    }
    if (cnt < 2) return;                                   /* chroma is intra-coded */
    int cx, cy;
    if (cnt == 4) {
      int mxm = tx[0], mnm = tx[0], mym = ty[0], mny = ty[0], sx = 0, sy = 0;
      for (int k = 0; k < 4; ++k) { sx += tx[k]; sy += ty[k]; if (tx[k] > mxm) mxm = tx[k]; if (tx[k] < mnm) mnm = tx[k]; if (ty[k] > mym) mym = ty[k]; if (ty[k] < mny) mny = ty[k]; }
      cx = (sx - mxm - mnm) / 2; cy = (sy - mym - mny) / 2;
    } else if (cnt == 3) {
      cx = cats_wmv3__med(tx[ix[0]], tx[ix[1]], tx[ix[2]]); cy = cats_wmv3__med(ty[ix[0]], ty[ix[1]], ty[ix[2]]);
    } else { cx = (tx[ix[0]] + tx[ix[1]]) / 2; cy = (ty[ix[0]] + ty[ix[1]]) / 2; }
    ux = cats_wmv3__uvmv(d, cx); uy = cats_wmv3__uvmv(d, cy);
  }
  for (int c = 0; c < 2; ++c)
    cats_wmv3__mc_chroma(d->pl[0][1 + c] + (size_t)(my * 8) * d->cs + (unsigned)(mx * 8), (int)d->cs, ref[1 + c], cw, cw, ch, mx * 8, my * 8, 8, 8, ux, uy, d->rnd);
}

/* macroblock quantizer of a DQUANT frame (GET_MQUANT): sets d->pq / d->halfpq for the blocks of this macroblock */
static void cats_wmv3__getmq(cats_wmv3 *d, cats_wmv3__br *b, int mx, int my)
{
  int mq = d->fpq, edges = 0;
  if (!d->dquantfrm) return;
  if (d->dqprofile == 3) {
    if (d->dqbilevel) mq = cats_wmv3__get1(b) ? d->altpq : d->fpq;
    else {
      int diff = (int)cats_wmv3__get(b, 3);
      mq = diff != 7 ? d->fpq + diff : (int)cats_wmv3__get(b, 5);
    }
  } else if (d->dqprofile == 2) edges = 1 << d->dqsbedge;
  else if (d->dqprofile == 1) edges = (3 << d->dqsbedge) % 15;
  else edges = 15;
  if (((edges & 1) && !mx) || ((edges & 2) && !my) || ((edges & 4) && mx == (int)d->mbw - 1) || ((edges & 8) && my == (int)d->mbh - 1)) mq = d->altpq;
  if (mq < 1 || mq > 31) mq = 1;
  d->pq = mq;
  d->halfpq = mq == d->fpq ? d->fhalfpq : 0;
}

static int cats_wmv3__p_picture(cats_wmv3 *d, cats_wmv3__br *b)
{
  d->fpq = d->pq; d->fhalfpq = d->halfpq;
  const uint8_t *ref[3];
  for (int i = 0; i < 3; ++i) ref[i] = d->use_ic ? d->ic[i] : d->pl[1][i];
  int mixed_mode = d->mvmode == CATS_WMV3_MV_MIXED;
  for (int my = 0; my < (int)d->mbh; ++my)
    for (int mx = 0; mx < (int)d->mbw; ++mx) {
#ifdef CATS_WMV3_TRACE
      fprintf(stderr, "mb %d,%d pos=%zu\n", mx, my, b->pos);
#endif
      int mb = my * (int)d->mbw + mx, fourmv = 0, skipped;
      d->pq = d->fpq; d->halfpq = d->fhalfpq;
      d->last_mb = mb;
      int16_t blk[64];
      if (mixed_mode) fourmv = d->mixed[mb] == 2 ? (int)cats_wmv3__get1(b) : d->mixed[mb];
      skipped = d->skip[mb] == 2 ? (int)cats_wmv3__get1(b) : d->skip[mb];
      size_t g0 = CATS_WMV3_G(d, 2 * mx, 2 * my);
      if (!fourmv) {
        int dmx = 0, dmy = 0, intra = 0, coef = 0, cbp = 0, ac_pred = 0;
        if (!skipped) {
          if (cats_wmv3__mvdata(d, b, &dmx, &dmy, &intra, &coef)) return -1;
          if (!intra) cats_wmv3__predmv(d, b, 0, mx, my, dmx, dmy, 1);
          if (intra && !coef) { cats_wmv3__getmq(d, b, mx, my); ac_pred = (int)cats_wmv3__get1(b); }
          else if (coef) {
            if (intra) ac_pred = (int)cats_wmv3__get1(b);
            cbp = cats_wmv3__vlc_get(&d->t_cbp[d->cbpcy_table], b);
            if (cbp < 0) return -1;
            cats_wmv3__getmq(d, b, mx, my);
          }
        } else cats_wmv3__predmv(d, b, 0, mx, my, 0, 0, 1);
        if (intra) {
          size_t gg[4] = {g0, g0 + 1, g0 + d->bw, g0 + d->bw + 1};
          for (int k = 0; k < 4; ++k) d->intra[gg[k]] = 1;
          d->cintra[(size_t)my * d->mbw + mx] = 1;
          for (int i = 0; i < 6; ++i) {
            if (cats_wmv3__block_intra(d, b, i, mx, my, ac_pred, (cbp >> (5 - i)) & 1, blk)) return -1;
            cats_wmv3__put_intra(d, i, mx, my, blk);
          }
          continue;
        }
        cats_wmv3__mc_mb(d, mx, my, 0, ref);
#ifdef CATS_WMV3_TRACE
        fprintf(stderr, " mv %d,%d cbp=%d pos=%zu\n", dmx, dmy, cbp, b->pos);
#endif
        {
          int ttmb = d->ttfrm, first = 1;
          if (d->vstransform && !d->ttmbf && cbp) {
            ttmb = cats_wmv3__vlc_get(&d->t_ttmb[d->tt_index], b);
            if (ttmb < 0) return -1;
          }
          for (int i = 0; i < 6; ++i)
            if ((cbp >> (5 - i)) & 1) {
              if (d->vstransform ? cats_wmv3__block_inter_tt(d, b, blk, ttmb, first) : cats_wmv3__block_inter(d, b, blk)) return -1;
              if (!d->ttmbf && ttmb < 8) ttmb = -1;
              first = 0;
              cats_wmv3__add_inter(d, i, mx, my, blk);
            }
        }
      } else {
        int cbp = 0, is_intra[6] = {0}, coded[6] = {0}, intra_count = 0, ac_pred = 0;
        if (!skipped) {
          cbp = cats_wmv3__vlc_get(&d->t_cbp[d->cbpcy_table], b);
          if (cbp < 0) return -1;
        }
        for (int i = 0; i < 4; ++i) {
          int dmx = 0, dmy = 0, intra = 0, coef = 0;
          if (!skipped && ((cbp >> (5 - i)) & 1)) {
            if (cats_wmv3__mvdata(d, b, &dmx, &dmy, &intra, &coef)) return -1;
          }
          if (!intra) cats_wmv3__predmv(d, b, i, mx, my, dmx, dmy, 0);
          size_t g = CATS_WMV3_G(d, 2 * mx + (i & 1), 2 * my + (i >> 1));
          d->intra[g] = (uint8_t)intra;
          is_intra[i] = intra; coded[i] = coef; intra_count += intra;
        }
        for (int i = 4; i < 6; ++i) { is_intra[i] = intra_count >= 3; coded[i] = (cbp >> (5 - i)) & 1; }
        cats_wmv3__mc_mb(d, mx, my, 1, ref);
        int coded_inter = 0;
        for (int i = 0; i < 6; ++i) if (!is_intra[i] && coded[i]) coded_inter = 1;
        if (!intra_count && !coded_inter) continue;
        cats_wmv3__getmq(d, b, mx, my);
        {
          int ip = 0;
          size_t mbi = (size_t)my * d->mbw + mx;
          d->cintra[mbi] = intra_count >= 3;
          for (int i = 0; i < 6 && !ip; ++i) if (is_intra[i]) {
            int av, cv;
            if (i < 4) {
              size_t gi = CATS_WMV3_G(d, 2 * mx + (i & 1), 2 * my + (i >> 1));
              av = (my > 0 || i >= 2) && d->intra[gi - d->bw];
              cv = (mx > 0 || (i & 1)) && d->intra[gi - 1];
            } else {
              av = my > 0 && d->cintra[mbi - d->mbw];
              cv = mx > 0 && d->cintra[mbi - 1];
            }
            if (av || cv) ip = 1;
          }
          if (ip) ac_pred = (int)cats_wmv3__get1(b);
        }
        int ttmb = d->ttfrm, first = 1;
        if (d->vstransform && !d->ttmbf && coded_inter) {
          ttmb = cats_wmv3__vlc_get(&d->t_ttmb[d->tt_index], b);
          if (ttmb < 0) return -1;
        }
        for (int i = 0; i < 6; ++i) {
          if (is_intra[i]) {
            if (cats_wmv3__block_intra(d, b, i, mx, my, ac_pred, coded[i], blk)) return -1;
            cats_wmv3__put_intra(d, i, mx, my, blk);
          } else if (coded[i]) {
            if (d->vstransform ? cats_wmv3__block_inter_tt(d, b, blk, ttmb, first) : cats_wmv3__block_inter(d, b, blk)) return -1;
            if (!d->ttmbf && ttmb < 8) ttmb = -1;
            first = 0;
            cats_wmv3__add_inter(d, i, mx, my, blk);
          }
        }
      }
    }
  d->pq = d->fpq; d->halfpq = d->fhalfpq;
  return 0;
}

static const uint8_t cats_wmv3__mvmode_tab[2][5] = {
  {CATS_WMV3_MV_HPEL_BILIN, CATS_WMV3_MV_1MV, CATS_WMV3_MV_HPEL, CATS_WMV3_MV_IC, CATS_WMV3_MV_MIXED},
  {CATS_WMV3_MV_1MV, CATS_WMV3_MV_MIXED, CATS_WMV3_MV_HPEL, CATS_WMV3_MV_IC, CATS_WMV3_MV_HPEL_BILIN}};
static const uint8_t cats_wmv3__mvmode2_tab[2][4] = {
  {CATS_WMV3_MV_HPEL_BILIN, CATS_WMV3_MV_1MV, CATS_WMV3_MV_HPEL, CATS_WMV3_MV_MIXED},
  {CATS_WMV3_MV_1MV, CATS_WMV3_MV_MIXED, CATS_WMV3_MV_HPEL, CATS_WMV3_MV_HPEL_BILIN}};

static void cats_wmv3__set_ic(cats_wmv3 *d)
{
  int scale, shift;
  if (!d->lumscale) {
    scale = -64;
    shift = (255 - d->lumshift * 2) << 6;
    if (d->lumshift > 31) shift += 128 << 6;
  } else {
    scale = d->lumscale + 32;
    shift = (d->lumshift <= 31 ? d->lumshift : d->lumshift - 64) << 6;
  }
  for (int i = 0; i < 256; ++i) {
    d->lutY[i] = cats_wmv3__clip((scale * i + shift + 32) >> 6);
    d->lutUV[i] = cats_wmv3__clip((scale * (i - 128) + 128 * 64 + 32) >> 6);
  }
  size_t ysz = (size_t)d->ys * d->mbh * 16, csz = (size_t)d->cs * d->mbh * 8;
  for (size_t i = 0; i < ysz; ++i) d->ic[0][i] = d->lutY[d->pl[1][0][i]];
  for (size_t i = 0; i < csz; ++i) { d->ic[1][i] = d->lutUV[d->pl[1][1][i]]; d->ic[2][i] = d->lutUV[d->pl[1][2][i]]; }
}

/* 1 when the packet holds an I picture (WMV3 simple / main profile) */
static inline int cats_wmv3_key(const cats_wmv3 *d, const uint8_t *pkt, size_t n)
{
  if (!d || !pkt || n < 2) return 0;
  cats_wmv3__br b = {pkt, 0, n * 8};
  if (d->finterp) cats_wmv3__get1(&b);
  cats_wmv3__get(&b, 2);
  if (d->rangered) cats_wmv3__get1(&b);
  if (d->maxb) return !cats_wmv3__get1(&b) && cats_wmv3__get1(&b);
  return !cats_wmv3__get1(&b);
}

/* decode one picture; 0 = new picture available through cats_wmv3_rgba, <0 = error */
static inline int cats_wmv3_decode(cats_wmv3 *d, const uint8_t *pkt, size_t n)
{
  if (!d || !d->ready || !pkt) return -1;
  if (n <= 1) return d->have ? 0 : -1;                       /* dropped frame: repeat */
  if (n + 16 > d->bufcap) {
    uint8_t *nb = (uint8_t *)realloc(d->buf, n + 16);
    if (!nb) return -2;
    d->buf = nb; d->bufcap = n + 16;
  }
  memcpy(d->buf, pkt, n);
  memset(d->buf + n, 0, 16);
  cats_wmv3__br b = {d->buf, 0, n * 8};
  cats_wmv3__rl_init();
  if (d->finterp) cats_wmv3__get1(&b);
  cats_wmv3__get(&b, 2);                                     /* frame counter */
  if (d->rangered && cats_wmv3__get1(&b)) return -3;
  int ptype;
  if (d->maxb) {
    if (cats_wmv3__get1(&b)) ptype = CATS_WMV3_P;
    else ptype = cats_wmv3__get1(&b) ? CATS_WMV3_I : CATS_WMV3_B;
    if (ptype == CATS_WMV3_B) return -3;
  } else ptype = cats_wmv3__get1(&b) ? CATS_WMV3_P : CATS_WMV3_I;
  d->ptype = ptype;
  if (ptype == CATS_WMV3_I) cats_wmv3__get(&b, 7);           /* buffer fullness */
  d->pqindex = (int)cats_wmv3__get(&b, 5);
  d->pq = cats_vc1t_pquant[d->quantmode == 0 ? 0 : 1][d->pqindex];
  d->halfpq = d->pqindex < 9 ? (int)cats_wmv3__get1(&b) : 0;
  d->pquantizer = d->quantmode == 0 ? d->pqindex < 9 : d->quantmode == 1 ? (int)cats_wmv3__get1(&b) : d->quantmode == 3;
  if (d->extended_mv) return -3;
  if (d->multires) return -3;
  d->dquantfrm = 0;
  d->tt_index = d->pq < 5 ? 0 : d->pq < 13 ? 1 : 2;
  d->ttmbf = 0; d->ttfrm = 0;
  d->mvrange = 0;
  d->k_x = 9; d->k_y = 8; d->range_x = 256; d->range_y = 128;
  d->esc3_len = 0;
  if (ptype == CATS_WMV3_P) {
    if (!d->have) return -4;
    int low = d->pq > 12 ? 0 : 1;
    d->mvmode = cats_wmv3__mvmode_tab[low][cats_wmv3__unary(&b, 1, 4)];
    d->mvmode2 = d->mvmode;
    d->use_ic = d->mvmode == CATS_WMV3_MV_IC;
    if (d->mvmode == CATS_WMV3_MV_IC) {
      d->mvmode2 = cats_wmv3__mvmode2_tab[low][cats_wmv3__unary(&b, 1, 3)];
      d->lumscale = (int)cats_wmv3__get(&b, 6);
      d->lumshift = (int)cats_wmv3__get(&b, 6);
      cats_wmv3__set_ic(d);
    }
    int eff = d->mvmode == CATS_WMV3_MV_IC ? d->mvmode2 : d->mvmode;
    d->quarter = eff == CATS_WMV3_MV_1MV || eff == CATS_WMV3_MV_MIXED;
    int raw;
    if (eff == CATS_WMV3_MV_MIXED) {
      if (cats_wmv3__bitplane(d, &b, d->mixed, &raw)) return -5;
      if (raw) memset(d->mixed, 2, (size_t)d->mbw * d->mbh);
    }
    if (cats_wmv3__bitplane(d, &b, d->skip, &raw)) return -5;
    if (raw) memset(d->skip, 2, (size_t)d->mbw * d->mbh);
    d->mv_table = (int)cats_wmv3__get(&b, 2);
    d->cbpcy_table = (int)cats_wmv3__get(&b, 2);
    if (d->dquant == 2) {                                      /* header carries only ALTPQ; per-MB quantizers are not used */
      int pqdiff = (int)cats_wmv3__get(&b, 3);
      if (pqdiff == 7) cats_wmv3__get(&b, 5);
    } else if (d->dquant) {                                    /* VOP DQuant */
      d->dquantfrm = (int)cats_wmv3__get1(&b);
      if (d->dquantfrm) {
        int more = 1;
        d->dqprofile = (int)cats_wmv3__get(&b, 2);
        d->dqbilevel = 0;
        if (d->dqprofile == 1 || d->dqprofile == 2) d->dqsbedge = (int)cats_wmv3__get(&b, 2);   /* profile: 0 four edges, 1 double edges, 2 single edge, 3 all MBs */
        else if (d->dqprofile == 3) {
          d->dqbilevel = (int)cats_wmv3__get1(&b);
          if (!d->dqbilevel) { d->halfpq = 0; more = 0; }
        }
        if (more) {
          int pqdiff = (int)cats_wmv3__get(&b, 3);
          d->altpq = pqdiff == 7 ? (int)cats_wmv3__get(&b, 5) : d->pq + pqdiff + 1;
        }
      }
    }
    if (d->vstransform) {
      static const uint8_t ttfrm_tt[4] = {0, 3, 6, 7};
      d->ttmbf = (int)cats_wmv3__get1(&b);
      if (d->ttmbf) d->ttfrm = ttfrm_tt[cats_wmv3__get(&b, 2)];
    }
    d->rnd ^= 1;
    /* effective mode for MC */
    d->mvmode = eff;
  } else d->rnd = 1;
  d->c_ac = cats_wmv3__dec012(&b);
  if (ptype == CATS_WMV3_I) d->y_ac = cats_wmv3__dec012(&b);
  d->dc_table = (int)cats_wmv3__get1(&b);
  {
    static const uint8_t intra_set[3] = {0, 0, 4}, inter_set[3] = {0, 1, 5};
    int hi = d->pqindex <= 8;
    int ci = d->c_ac, yi = ptype == CATS_WMV3_I ? d->y_ac : d->c_ac;
    d->codingset[0] = yi == 0 ? (hi ? 6 : 2) : yi == 1 ? 0 : 4;
    d->codingset[1] = ci == 0 ? (hi ? 7 : 3) : ci == 1 ? 1 : 5;   /* chroma uses the inter sets */
    d->codingset[2] = ci == 0 ? (hi ? 7 : 3) : ci == 1 ? 1 : 5;
    (void)intra_set; (void)inter_set;
  }
#ifdef CATS_WMV3_DEBUG
  fprintf(stderr, "mvmode=%d use_ic=%d quarter=%d mvt=%d cbpt=%d ttmbf=%d ttfrm=%d ", d->mvmode, d->use_ic, d->quarter, d->mv_table, d->cbpcy_table, d->ttmbf, d->ttfrm);
  fprintf(stderr, "ptype=%d pqindex=%d pq=%d halfpq=%d pquantizer=%d c_ac=%d y_ac=%d dc=%d bitpos=%zu rnd=%d\n", ptype, d->pqindex, d->pq, d->halfpq, d->pquantizer, d->c_ac, d->y_ac, d->dc_table, b.pos, d->rnd);
#endif
  cats_wmv3__reset_pred(d);
  int rc = ptype == CATS_WMV3_I ? cats_wmv3__i_picture(d, &b) : cats_wmv3__p_picture(d, &b);
  d->end_pos = (long)b.pos;
  if (rc) return rc - 10;
  for (int i = 0; i < 3; ++i) { uint8_t *t = d->pl[0][i]; d->pl[0][i] = d->pl[1][i]; d->pl[1][i] = t; }
  d->have = 1;
  return 0;
}

static inline int cats_wmv3_rgba(const cats_wmv3 *d, uint8_t *rgba)
{
  if (!d || !d->have || !rgba) return -1;
  for (unsigned y = 0; y < d->h; ++y)
    for (unsigned x = 0; x < d->w; ++x) {
      int Y = d->pl[1][0][(size_t)y * d->ys + x] - 16, U = d->pl[1][1][(size_t)(y >> 1) * d->cs + (x >> 1)] - 128, V = d->pl[1][2][(size_t)(y >> 1) * d->cs + (x >> 1)] - 128;
      int c = 298 * Y;
      uint8_t *o = rgba + ((size_t)y * d->w + x) * 4;
      o[0] = cats_wmv3__clip((c + 409 * V + 128) >> 8);
      o[1] = cats_wmv3__clip((c - 100 * U - 208 * V + 128) >> 8);
      o[2] = cats_wmv3__clip((c + 516 * U + 128) >> 8);
      o[3] = 255;
    }
  return 0;
}

#endif
