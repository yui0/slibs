/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * General H.264/AVC decoder (ITU-T H.264 clauses 7, 8, 9) written from the
 * specification: Baseline, Main and High profile streams, CAVLC and CABAC,
 * progressive 8-bit 4:2:0 frames, I, P and B slices, multiple reference frames,
 * 8x8 transform, scaling matrices, weighted prediction, in-loop deblocking.
 * Interlace, FMO/ASO and other chroma formats report CATS_ERR_UNSUPPORTED.
 *
 * Basic usage:
 *	#include "cats_avc.h"   // include only, link with -lm
 *	cats_avc *d = cats_avc_new();
 *	cats_avc_decode(d, annexb_bytes, n, 0, on_frame, user);  // 0: Annex B
 *	cats_avc_flush(d, on_frame, user);
 *	cats_avc_free(d);
 * For MP4 samples call cats_avc_extradata() with the avcC box, then pass each
 * sample with its length-prefix size.
 */

#ifndef CATS_AVC_H
#define CATS_AVC_H

#include "cats_h264.h"
#include "cats_ts.h"
#include "cats_mkv.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "cats_simd128.h"
#if defined(CATS_SIMD128)
#define CATS_AVC_SIMD 1
#endif

typedef struct {
  unsigned width, height;       /* cropped size */
  const uint8_t *plane[3];      /* Y, U, V (4:2:0) */
  size_t stride[3];
  int64_t poc;
  uint64_t timestamp;
  uint8_t matrix, full_range;   /* VUI matrix_coefficients (2: unspecified) and video_full_range_flag */
} cats_avc_frame;
typedef void (*cats_avc_frame_fn)(void *user, const cats_avc_frame *frame);

/* ---- bit reader over an unescaped RBSP ---- */
typedef struct {
  const uint8_t *p;
  size_t bits, pos;
  int bad;
} cats_avc__br;

static inline unsigned cats_avc__get1(cats_avc__br *b)
{
  if (b->pos >= b->bits) { b->bad = 1; return 0; }
  unsigned v = (b->p[b->pos >> 3] >> (7 - (b->pos & 7))) & 1;
  b->pos++;
  return v;
}
static inline int cats_avc__lz64(uint64_t v)      /* leading zeros, 64 for 0 */
{
#if defined(__GNUC__) || defined(__clang__)
  return v ? __builtin_clzll(v) : 64;
#else
  int n = 0;
  while (n < 64 && !(v >> 63)) { v <<= 1; n++; }
  return n;
#endif
}
/* the next 57 or more bits, left aligned; zeros after the end */
static inline uint64_t cats_avc__peek(const cats_avc__br *b)
{
  const size_t at = b->pos >> 3, n = (b->bits + 7) >> 3;
  uint64_t v = 0;
  if (at + 8 <= n) {
    const uint8_t *p = b->p + at;
    v = (uint64_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]) << 32 | ((uint32_t)p[4] << 24 | (uint32_t)p[5] << 16 | (uint32_t)p[6] << 8 | p[7]);
  } else for (size_t i = 0; i < 8; i++) v = v << 8 | (at + i < n ? b->p[at + i] : 0u);
  return v << (b->pos & 7);
}
static inline void cats_avc__skip(cats_avc__br *b, unsigned n)
{
  if (n > b->bits - b->pos) { b->pos = b->bits; b->bad = 1; }
  else b->pos += n;
}
static inline unsigned cats_avc__getn(cats_avc__br *b, unsigned n)     /* n <= 32 */
{
  unsigned v = n ? (unsigned)(cats_avc__peek(b) >> (64 - n)) : 0;
  cats_avc__skip(b, n);
  return b->bad ? 0 : v;
}
static inline unsigned cats_avc__ue(cats_avc__br *b)
{
  uint64_t w = cats_avc__peek(b);
  const unsigned z = (unsigned)cats_avc__lz64(w);
  unsigned v;
  if (z > 31) { b->bad = 1; return 0; }
  if (z < 28) { v = (unsigned)(w >> (63 - 2 * z)) - 1; cats_avc__skip(b, 2 * z + 1); }
  else { cats_avc__skip(b, z + 1); v = (1u << z) - 1 + cats_avc__getn(b, z); }
  return b->bad ? 0 : v;
}
static inline int cats_avc__se(cats_avc__br *b)
{
  unsigned k = cats_avc__ue(b);
  return (k & 1) ? (int)((k + 1) >> 1) : -(int)(k >> 1);
}
static inline unsigned cats_avc__te(cats_avc__br *b, unsigned max)
{
  return max > 1 ? cats_avc__ue(b) : !cats_avc__get1(b);
}
static inline int cats_avc__more_data(const cats_avc__br *b)
{
  if (b->pos >= b->bits) return 0;
  /* the last set bit is rbsp_stop_one_bit */
  size_t last = b->bits;
  while (last > b->pos) {
    last--;
    if ((b->p[last >> 3] >> (7 - (last & 7))) & 1) break;
    if (last == b->pos) return 0;
  }
  return b->pos < last;
}

typedef struct { int ready; uint16_t token[4][128], zeros[15][128], czeros[3][128], run[7][128]; } cats_avc__cavlc;

/* ---- parameter sets ---- */
typedef struct {
  int valid;
  unsigned profile, constraint, level, id;
  unsigned chroma_format, log2_max_frame_num, poc_type, log2_max_poc_lsb;
  int delta_pic_order_always_zero, offset_for_non_ref, offset_for_top_to_bottom;
  unsigned num_ref_in_poc_cycle;
  int offset_for_ref[256];
  unsigned max_num_ref_frames, mb_w, mb_h, frame_mbs_only, direct_8x8;
  unsigned crop_l, crop_r, crop_t, crop_b;
  unsigned max_reorder;
  int has_reorder_limit;
  uint8_t matrix, full_range;
  uint8_t scale4[6][16], scale8[2][64];   /* zig-zag order */
  int has_matrix;
} cats_avc__sps;

typedef struct {
  int valid;
  unsigned id, sps_id, cabac, bottom_field_pic_order, slice_groups;
  unsigned num_ref_default[2], weighted_pred, weighted_bipred;
  int init_qp, init_qs, chroma_qp_offset[2];
  unsigned deblock_control, constrained_intra, redundant_pic_cnt, transform8x8;
  uint8_t scale4[6][16], scale8[2][64];
  int has_matrix;
} cats_avc__pps;

static const uint8_t cats_avc__zz4[16] = {0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15};
static const uint8_t cats_avc__zz8[64] = {
  0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
  35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static const uint8_t cats_avc__def4i[16] = {6, 13, 13, 20, 20, 20, 28, 28, 28, 28, 32, 32, 32, 37, 37, 42};
static const uint8_t cats_avc__def4p[16] = {10, 14, 14, 20, 20, 20, 24, 24, 24, 24, 27, 27, 27, 30, 30, 34};
static const uint8_t cats_avc__def8i[64] = {
  6, 10, 10, 13, 11, 13, 16, 16, 16, 16, 18, 18, 18, 18, 18, 23, 23, 23, 23, 23, 23, 25, 25, 25, 25, 25, 25, 25, 27, 27, 27, 27,
  27, 27, 27, 27, 29, 29, 29, 29, 29, 29, 29, 31, 31, 31, 31, 31, 31, 33, 33, 33, 33, 33, 36, 36, 36, 36, 38, 38, 38, 40, 40, 42};
static const uint8_t cats_avc__def8p[64] = {
  9, 13, 13, 15, 13, 15, 17, 17, 17, 17, 19, 19, 19, 19, 19, 21, 21, 21, 21, 21, 21, 22, 22, 22, 22, 22, 22, 22, 24, 24, 24, 24,
  24, 24, 24, 24, 25, 25, 25, 25, 25, 25, 25, 27, 27, 27, 27, 27, 27, 28, 28, 28, 28, 28, 30, 30, 30, 30, 32, 32, 32, 33, 33, 35};

/* One scaling list; returns 1 when the "use default" flag was signalled. */
static inline int cats_avc__list(cats_avc__br *b, uint8_t *out, unsigned n)
{
  int last = 8, next = 8, use_default = 0;
  for (unsigned j = 0; j < n; j++) {
    if (next) {
      next = (last + cats_avc__se(b) + 256) & 255;
      use_default = !j && !next;
    }
    out[j] = (uint8_t)(next ? next : last);
    last = out[j];
  }
  return use_default;
}

/* Parses a matrix set. fb4/fb8 give the fall-back rule A (sps default) or B (sps lists). */
static inline void cats_avc__matrix(cats_avc__br *b, unsigned lists, uint8_t s4[6][16], uint8_t s8[2][64],
                                    const uint8_t fb4[6][16], const uint8_t fb8[2][64])
{
  for (unsigned i = 0; i < lists; i++) {
    unsigned n = i < 6 ? 16 : 64;
    uint8_t *out = i < 6 ? s4[i] : s8[i - 6];
    const uint8_t *def = i < 6 ? (i < 3 ? cats_avc__def4i : cats_avc__def4p) : ((i - 6) & 1 ? cats_avc__def8p : cats_avc__def8i);
    const uint8_t *prev = i < 6 ? (i % 3 ? s4[i - 1] : fb4[i]) : (i >= 8 ? s8[i - 8] : fb8[i - 6]);
    if (cats_avc__get1(b)) {
      if (cats_avc__list(b, out, n)) memcpy(out, def, n);
    } else {
      memcpy(out, i % 3 == 0 && i < 6 ? fb4[i] : prev, n);
    }
  }
}

static inline void cats_avc__flat(uint8_t s4[6][16], uint8_t s8[2][64])
{
  memset(s4, 16, 6 * 16);
  memset(s8, 16, 2 * 64);
}

static inline void cats_avc__default_set(uint8_t s4[6][16], uint8_t s8[2][64])
{
  for (int i = 0; i < 6; i++) memcpy(s4[i], i < 3 ? cats_avc__def4i : cats_avc__def4p, 16);
  memcpy(s8[0], cats_avc__def8i, 64);
  memcpy(s8[1], cats_avc__def8p, 64);
}

static inline void cats_avc__skip_hrd(cats_avc__br *b)
{
  unsigned count = cats_avc__ue(b);
  if (count > 31) { b->bad = 1; return; }
  cats_avc__getn(b, 8);
  for (unsigned i = 0; i <= count; i++) {
    cats_avc__ue(b);
    cats_avc__ue(b);
    cats_avc__get1(b);
  }
  cats_avc__getn(b, 20);
}

static inline void cats_avc__parse_vui(cats_avc__br *b, cats_avc__sps *s)
{
  if (cats_avc__get1(b) && cats_avc__getn(b, 8) == 255) cats_avc__getn(b, 32);
  if (cats_avc__get1(b)) cats_avc__get1(b); /* overscan */
  if (cats_avc__get1(b)) {
    cats_avc__getn(b, 3);
    unsigned full = cats_avc__get1(b);
    if (cats_avc__get1(b)) {
      unsigned m = cats_avc__getn(b, 24) & 255;
      if (!b->bad) s->matrix = (uint8_t)m;
    }
    if (!b->bad) s->full_range = (uint8_t)full;
  }
  if (cats_avc__get1(b)) {
    cats_avc__ue(b);
    cats_avc__ue(b);
  }
  if (cats_avc__get1(b)) {
    cats_avc__getn(b, 32);
    cats_avc__getn(b, 32);
    cats_avc__get1(b);
  }
  int nal_hrd = (int)cats_avc__get1(b);
  if (nal_hrd) cats_avc__skip_hrd(b);
  int vcl_hrd = (int)cats_avc__get1(b);
  if (vcl_hrd) cats_avc__skip_hrd(b);
  if (nal_hrd || vcl_hrd) cats_avc__get1(b);
  cats_avc__get1(b); /* pic_struct_present_flag */
  if (cats_avc__get1(b)) {
    cats_avc__get1(b);
    for (int i = 0; i < 4; i++) cats_avc__ue(b);
    unsigned reorder = cats_avc__ue(b);
    unsigned buffering = cats_avc__ue(b);
    if (!b->bad && reorder <= buffering && buffering <= 16) {
      s->max_reorder = reorder;
      s->has_reorder_limit = 1;
    }
  }
}

static inline int cats_avc__parse_sps(cats_avc__br *b, cats_avc__sps *s)
{
  memset(s, 0, sizeof *s);
  s->profile = cats_avc__getn(b, 8);
  s->constraint = cats_avc__getn(b, 8);
  s->level = cats_avc__getn(b, 8);
  s->id = cats_avc__ue(b);
  s->chroma_format = 1;
  s->matrix = 2;
  cats_avc__flat(s->scale4, s->scale8);
  if (s->id > 31) return CATS_ERR_FORMAT;
  switch (s->profile) {
    case 100: case 110: case 122: case 244: case 44: case 83: case 86: case 118: case 128: case 138: case 139: case 134: case 135: {
      s->chroma_format = cats_avc__ue(b);
      if (s->chroma_format == 3 && cats_avc__get1(b)) return CATS_ERR_UNSUPPORTED;
      unsigned bl = cats_avc__ue(b), bc = cats_avc__ue(b);
      cats_avc__get1(b); /* qpprime_y_zero_transform_bypass */
      if (s->chroma_format != 1 || bl || bc) return CATS_ERR_UNSUPPORTED;
      if (cats_avc__get1(b)) {
        uint8_t d4[6][16], d8[2][64];
        cats_avc__default_set(d4, d8);
        cats_avc__matrix(b, 8, s->scale4, s->scale8, d4, d8);
        s->has_matrix = 1;
      }
      break;
    }
    default: break;
  }
  s->log2_max_frame_num = cats_avc__ue(b) + 4;
  s->poc_type = cats_avc__ue(b);
  if (s->log2_max_frame_num > 16 || s->poc_type > 2) return CATS_ERR_FORMAT;
  if (s->poc_type == 0) {
    s->log2_max_poc_lsb = cats_avc__ue(b) + 4;
    if (s->log2_max_poc_lsb > 16) return CATS_ERR_FORMAT;
  } else if (s->poc_type == 1) {
    s->delta_pic_order_always_zero = (int)cats_avc__get1(b);
    s->offset_for_non_ref = cats_avc__se(b);
    s->offset_for_top_to_bottom = cats_avc__se(b);
    s->num_ref_in_poc_cycle = cats_avc__ue(b);
    if (s->num_ref_in_poc_cycle > 255) return CATS_ERR_FORMAT;
    for (unsigned i = 0; i < s->num_ref_in_poc_cycle; i++) s->offset_for_ref[i] = cats_avc__se(b);
  }
  s->max_num_ref_frames = cats_avc__ue(b);
  cats_avc__get1(b); /* gaps_in_frame_num_allowed */
  s->mb_w = cats_avc__ue(b) + 1;
  s->mb_h = cats_avc__ue(b) + 1;
  s->frame_mbs_only = cats_avc__get1(b);
  if (!s->frame_mbs_only) return CATS_ERR_UNSUPPORTED;
  s->direct_8x8 = cats_avc__get1(b);
  if (cats_avc__get1(b)) {
    s->crop_l = cats_avc__ue(b);
    s->crop_r = cats_avc__ue(b);
    s->crop_t = cats_avc__ue(b);
    s->crop_b = cats_avc__ue(b);
  }
  if (b->bad || s->mb_w > 1024 || s->mb_h > 1024 || s->max_num_ref_frames > 16) return CATS_ERR_FORMAT;
  if (s->crop_l >= s->mb_w * 8 || s->crop_r >= s->mb_w * 8 - s->crop_l ||
      s->crop_t >= s->mb_h * 8 || s->crop_b >= s->mb_h * 8 - s->crop_t) return CATS_ERR_FORMAT;
  /* Some encoders omit or truncate optional VUI. Keep their SPS usable. */
  cats_avc__br vui = *b;
  if (cats_avc__get1(&vui)) cats_avc__parse_vui(&vui, s);
  s->valid = 1;
  return CATS_OK;
}

static inline int cats_avc__parse_pps(cats_avc__br *b, cats_avc__pps *p, const cats_avc__sps *sps_table)
{
  memset(p, 0, sizeof *p);
  p->id = cats_avc__ue(b);
  p->sps_id = cats_avc__ue(b);
  if (p->id > 255 || p->sps_id > 31 || !sps_table[p->sps_id].valid) return CATS_ERR_FORMAT;
  const cats_avc__sps *s = &sps_table[p->sps_id];
  p->cabac = cats_avc__get1(b);
  p->bottom_field_pic_order = cats_avc__get1(b);
  p->slice_groups = cats_avc__ue(b);
  if (p->slice_groups) return CATS_ERR_UNSUPPORTED;
  p->num_ref_default[0] = cats_avc__ue(b) + 1;
  p->num_ref_default[1] = cats_avc__ue(b) + 1;
  p->weighted_pred = cats_avc__get1(b);
  p->weighted_bipred = cats_avc__getn(b, 2);
  p->init_qp = 26 + cats_avc__se(b);
  p->init_qs = 26 + cats_avc__se(b);
  p->chroma_qp_offset[0] = cats_avc__se(b);
  p->chroma_qp_offset[1] = p->chroma_qp_offset[0];
  p->deblock_control = cats_avc__get1(b);
  p->constrained_intra = cats_avc__get1(b);
  p->redundant_pic_cnt = cats_avc__get1(b);
  memcpy(p->scale4, s->scale4, sizeof p->scale4);
  memcpy(p->scale8, s->scale8, sizeof p->scale8);
  if (cats_avc__more_data(b)) {
    p->transform8x8 = cats_avc__get1(b);
    if (cats_avc__get1(b)) {
      uint8_t d4[6][16], d8[2][64];
      if (s->has_matrix) {
        memcpy(d4, s->scale4, sizeof d4);
        memcpy(d8, s->scale8, sizeof d8);
      } else {
        cats_avc__default_set(d4, d8);
      }
      cats_avc__matrix(b, 6 + (p->transform8x8 ? 2 : 0), p->scale4, p->scale8, d4, d8);
      p->has_matrix = 1;
    }
    p->chroma_qp_offset[1] = cats_avc__se(b);
  }
  if (b->bad || p->init_qp < 0 || p->init_qp > 51) return CATS_ERR_FORMAT;
  p->valid = 1;
  return CATS_OK;
}

/* ---- slice header ---- */
typedef struct {
  unsigned first_mb, type, pps_id, frame_num, idr, idr_pic_id, nal_ref_idc;
  unsigned poc_lsb;
  int delta_poc_bottom, delta_poc[2];
  unsigned redundant_pic_cnt, num_ref[2], direct_spatial, cabac_init_idc;
  unsigned mod_count[2];
  struct { unsigned idc, val; } mod[2][34];
  unsigned luma_log2, chroma_log2;
  int wl[2][32][2], wc[2][32][2][2];   /* [list][ref][weight, offset]; chroma [list][ref][cb/cr][weight, offset] */
  int wl_flag[2][32], wc_flag[2][32];
  unsigned no_output_of_prior, long_term_ref, adaptive;
  unsigned mmco_count;
  struct { unsigned op, a, b; } mmco[34];
  int qp_delta;
  unsigned disable_deblock;
  int alpha_off, beta_off;
} cats_avc__sh;

static inline int cats_avc__parse_slice_header(cats_avc__br *b, cats_avc__sh *h, unsigned nal_type, unsigned nal_ref_idc,
                                               const cats_avc__sps *sps, const cats_avc__pps *pps_tab, const cats_avc__pps **pps_out)
{
  memset(h, 0, sizeof *h);
  h->idr = nal_type == 5;
  h->nal_ref_idc = nal_ref_idc;
  h->first_mb = cats_avc__ue(b);
  h->type = cats_avc__ue(b) % 5;
  h->pps_id = cats_avc__ue(b);
  if (h->pps_id > 255 || !pps_tab[h->pps_id].valid) return CATS_ERR_FORMAT;
  const cats_avc__pps *pps = &pps_tab[h->pps_id];
  *pps_out = pps;
  if (h->type == 3 || h->type == 4) return CATS_ERR_UNSUPPORTED;
  h->frame_num = cats_avc__getn(b, sps->log2_max_frame_num);
  if (h->idr) h->idr_pic_id = cats_avc__ue(b);
  if (sps->poc_type == 0) {
    h->poc_lsb = cats_avc__getn(b, sps->log2_max_poc_lsb);
    if (pps->bottom_field_pic_order) h->delta_poc_bottom = cats_avc__se(b);
  } else if (sps->poc_type == 1 && !sps->delta_pic_order_always_zero) {
    h->delta_poc[0] = cats_avc__se(b);
    if (pps->bottom_field_pic_order) h->delta_poc[1] = cats_avc__se(b);
  }
  if (pps->redundant_pic_cnt) h->redundant_pic_cnt = cats_avc__ue(b);
  if (h->type == 1) h->direct_spatial = cats_avc__get1(b);
  h->num_ref[0] = pps->num_ref_default[0];
  h->num_ref[1] = pps->num_ref_default[1];
  if (h->type != 2) {
    if (cats_avc__get1(b)) {
      h->num_ref[0] = cats_avc__ue(b) + 1;
      if (h->type == 1) h->num_ref[1] = cats_avc__ue(b) + 1;
    }
    if (h->num_ref[0] > 16 || h->num_ref[1] > 16) return CATS_ERR_FORMAT;
    for (int l = 0; l < (h->type == 1 ? 2 : 1); l++) {
      if (!cats_avc__get1(b)) continue;
      for (;;) {
        unsigned idc = cats_avc__ue(b);
        if (idc == 3 || b->bad) break;
        if (idc > 2 || h->mod_count[l] >= 33) return CATS_ERR_FORMAT;
        h->mod[l][h->mod_count[l]].idc = idc;
        h->mod[l][h->mod_count[l]++].val = cats_avc__ue(b);
      }
    }
    if ((pps->weighted_pred && h->type == 0) || (pps->weighted_bipred == 1 && h->type == 1)) {
      h->luma_log2 = cats_avc__ue(b);
      h->chroma_log2 = cats_avc__ue(b);
      if (h->luma_log2 > 7 || h->chroma_log2 > 7) return CATS_ERR_FORMAT;
      for (int l = 0; l < (h->type == 1 ? 2 : 1); l++)
        for (unsigned i = 0; i < h->num_ref[l]; i++) {
          h->wl[l][i][0] = 1 << h->luma_log2;
          if ((h->wl_flag[l][i] = (int)cats_avc__get1(b))) {
            h->wl[l][i][0] = cats_avc__se(b);
            h->wl[l][i][1] = cats_avc__se(b);
          }
          for (int c = 0; c < 2; c++) h->wc[l][i][c][0] = 1 << h->chroma_log2;
          if ((h->wc_flag[l][i] = (int)cats_avc__get1(b)))
            for (int c = 0; c < 2; c++) {
              h->wc[l][i][c][0] = cats_avc__se(b);
              h->wc[l][i][c][1] = cats_avc__se(b);
            }
        }
    }
  }
  if (nal_ref_idc) {
    if (h->idr) {
      h->no_output_of_prior = cats_avc__get1(b);
      h->long_term_ref = cats_avc__get1(b);
    } else if ((h->adaptive = cats_avc__get1(b))) {
      for (;;) {
        unsigned op = cats_avc__ue(b);
        if (!op || b->bad) break;
        if (op > 6 || h->mmco_count >= 33) return CATS_ERR_FORMAT;
        h->mmco[h->mmco_count].op = op;
        if (op == 1 || op == 3 || op == 2 || op == 4) h->mmco[h->mmco_count].a = cats_avc__ue(b);
        if (op == 3 || op == 6) h->mmco[h->mmco_count].b = cats_avc__ue(b);
        h->mmco_count++;
      }
    }
  }
  if (pps->cabac && h->type != 2) {
    h->cabac_init_idc = cats_avc__ue(b);
    if (h->cabac_init_idc > 2) return CATS_ERR_FORMAT;
  }
  h->qp_delta = cats_avc__se(b);
  if (pps->deblock_control) {
    h->disable_deblock = cats_avc__ue(b);
    if (h->disable_deblock > 2) return CATS_ERR_FORMAT;
    if (h->disable_deblock != 1) {
      h->alpha_off = 2 * cats_avc__se(b);
      h->beta_off = 2 * cats_avc__se(b);
    }
  }
  if (b->bad) return CATS_ERR_FORMAT;
  return CATS_OK;
}

/* ---- decoder state ---- */
#define CATS_AVC_POOL 36
typedef struct {
  uint8_t *buf;
  uint8_t *p[3];
  int stride[3];
  int id;
  int64_t poc;
  uint64_t timestamp;
  unsigned width, height, crop_l, crop_t;
  int frame_num, frame_num_wrap;
  int is_ref, is_long, long_idx;
  int used, pending;
  int16_t *mv[2];     /* mbs*32: 16 blocks x (x,y) */
  int8_t *ref[2];     /* mbs*4 reference indices (-1 unused) */
  int *refpic[2];     /* mbs*4 ids of the referenced pictures (0 none) */
  uint8_t *kind;      /* mbs: 0 inter, >0 intra */
  uint8_t matrix, full_range;
} cats_avc__pic;

typedef struct {
  uint8_t disable, pad;
  int8_t alpha, beta;
} cats_avc__sparam;

typedef struct cats_avc {
  cats_avc__sps sps[32];
  cats_avc__pps pps[256];
  const cats_avc__sps *as;
  unsigned nal_len;
  unsigned mb_w, mb_h, mbs;
  cats_avc__pic pics[CATS_AVC_POOL];
  cats_avc__pic *cur;
  int pic_counter;
  cats_avc__sh sh, prev_sh;
  int have_pic;
  cats_avc__pic *refs[2][34];
  int nrefs[2];
  int slice_num;
  cats_avc__sparam *sparam;
  size_t sparam_cap;
  int prev_poc_msb, prev_poc_lsb, prev_fn_offset, prev_fn, prev_mmco5;
  int max_long_idx;
  int flush_next;
  uint64_t input_timestamp;
  int use_vui_reorder;
  /* per macroblock, current picture */
  int *mb_slice;
  uint8_t *mb_kind, *mb_t8, *mb_flags, *mb_cm, *mb_dc, *mb_direct8, *mb_cbp;
  int8_t *mb_qp, *mb_qpc;
  uint8_t *mb_nz, *mb_ipm;
  uint16_t *mb_cbf;
  uint8_t *mb_mvd[2];
  int16_t *mb_mv[2];
  int8_t *mb_ref[2];
  int *mb_refpic[2];
  cats_avc_frame_fn cb;
  void *user;
  int error, stop;
  cats_avc__cavlc cavlc;
} cats_avc;

static inline void cats_avc__free_pics(cats_avc *d)
{
  for (int i = 0; i < CATS_AVC_POOL; i++) {
    cats_avc__pic *p = &d->pics[i];
    free(p->buf); free(p->mv[0]); free(p->mv[1]); free(p->ref[0]); free(p->ref[1]);
    free(p->refpic[0]); free(p->refpic[1]); free(p->kind);
    memset(p, 0, sizeof *p);
  }
  d->cur = NULL;
  memset(d->refs, 0, sizeof d->refs);
}

static inline void cats_avc__free_mb(cats_avc *d)
{
  free(d->mb_slice); free(d->mb_t8); free(d->mb_flags); free(d->mb_cm); free(d->mb_dc);
  free(d->mb_direct8); free(d->mb_cbp); free(d->mb_qp); free(d->mb_qpc); free(d->mb_nz); free(d->mb_ipm); free(d->mb_cbf);
  free(d->mb_mvd[0]); free(d->mb_mvd[1]);
  d->mb_slice = NULL; d->mb_kind = NULL; d->mb_t8 = d->mb_flags = d->mb_cm = d->mb_dc = d->mb_direct8 = d->mb_cbp = NULL;
  d->mb_qp = d->mb_qpc = NULL; d->mb_nz = d->mb_ipm = NULL; d->mb_cbf = NULL; d->mb_mvd[0] = d->mb_mvd[1] = NULL;
}

static inline cats_avc *cats_avc_new(void)
{
  return (cats_avc *)calloc(1, sizeof(cats_avc));
}

static inline void cats_avc_free(cats_avc *d)
{
  if (!d) return;
  cats_avc__free_pics(d);
  cats_avc__free_mb(d);
  free(d->sparam);
  free(d);
}

static inline int cats_avc__alloc(cats_avc *d, const cats_avc__sps *s)
{
  if (d->mb_slice && d->mb_w == s->mb_w && d->mb_h == s->mb_h) { d->as = s; return CATS_OK; }
  cats_avc__free_pics(d);
  cats_avc__free_mb(d);
  d->as = s;
  d->mb_w = s->mb_w;
  d->mb_h = s->mb_h;
  d->mbs = d->mb_w * d->mb_h;
  size_t n = d->mbs;
  d->mb_slice = (int *)calloc(n, sizeof(int));
  d->mb_t8 = (uint8_t *)calloc(n, 1);
  d->mb_flags = (uint8_t *)calloc(n, 1);
  d->mb_cm = (uint8_t *)calloc(n, 1);
  d->mb_dc = (uint8_t *)calloc(n, 1);
  d->mb_direct8 = (uint8_t *)calloc(n, 1);
  d->mb_cbp = (uint8_t *)calloc(n, 1);
  d->mb_qp = (int8_t *)calloc(n, 1);
  d->mb_qpc = (int8_t *)calloc(n * 2, 1);
  d->mb_nz = (uint8_t *)calloc(n * 24, 1);
  d->mb_ipm = (uint8_t *)calloc(n * 16, 1);
  d->mb_cbf = (uint16_t *)calloc(n, sizeof(uint16_t));
  d->mb_mvd[0] = (uint8_t *)calloc(n * 32, 1);
  d->mb_mvd[1] = (uint8_t *)calloc(n * 32, 1);
  if (!d->mb_slice || !d->mb_t8 || !d->mb_flags || !d->mb_cm || !d->mb_dc || !d->mb_direct8 || !d->mb_cbp || !d->mb_qp ||
      !d->mb_qpc || !d->mb_nz || !d->mb_ipm || !d->mb_cbf || !d->mb_mvd[0] || !d->mb_mvd[1]) {
    cats_avc__free_mb(d);
    return CATS_ERR_NOMEM;
  }
  return CATS_OK;
}

static inline void cats_avc__emit(cats_avc *d, cats_avc__pic *p)
{
  if (!d->cb) return;
  cats_avc_frame f;
  f.width = p->width;
  f.height = p->height;
  f.plane[0] = p->p[0] + (size_t)2 * p->crop_t * p->stride[0] + 2 * p->crop_l;
  f.plane[1] = p->p[1] + (size_t)p->crop_t * p->stride[1] + p->crop_l;
  f.plane[2] = p->p[2] + (size_t)p->crop_t * p->stride[2] + p->crop_l;
  f.stride[0] = (size_t)p->stride[0];
  f.stride[1] = f.stride[2] = (size_t)p->stride[1];
  f.poc = p->poc;
  f.timestamp = p->timestamp;
  f.matrix = p->matrix; f.full_range = p->full_range;
  d->cb(d->user, &f);
}

/* Output the pending picture with the smallest POC. */
static inline int cats_avc__bump(cats_avc *d)
{
  cats_avc__pic *best = NULL;
  for (int i = 0; i < CATS_AVC_POOL; i++)
    if (d->pics[i].pending && (!best || d->pics[i].poc < best->poc)) best = &d->pics[i];
  if (!best) return 0;
  best->pending = 0;
  cats_avc__emit(d, best);
  return 1;
}

static inline int cats_avc__npending(const cats_avc *d)
{
  int n = 0;
  for (int i = 0; i < CATS_AVC_POOL; i++) n += d->pics[i].pending;
  return n;
}

static inline cats_avc__pic *cats_avc__new_pic(cats_avc *d)
{
  for (int tries = 0; tries < 2; tries++) {
    for (int i = 0; i < CATS_AVC_POOL; i++) {
      cats_avc__pic *p = &d->pics[i];
      if (p->used || p->is_ref || p->pending) continue;
      size_t w = (size_t)d->mb_w * 16, h = (size_t)d->mb_h * 16, n = d->mbs;
      if (!p->buf) {
        p->buf = (uint8_t *)malloc(w * h * 3 / 2);
        for (int l = 0; l < 2; l++) {
          p->mv[l] = (int16_t *)calloc(n * 32, sizeof(int16_t));
          p->ref[l] = (int8_t *)calloc(n * 4, 1);
          p->refpic[l] = (int *)calloc(n * 4, sizeof(int));
        }
        p->kind = (uint8_t *)calloc(n, 1);
        if (!p->buf || !p->mv[0] || !p->mv[1] || !p->ref[0] || !p->ref[1] || !p->refpic[0] || !p->refpic[1] || !p->kind) return NULL;
      }
      p->p[0] = p->buf;
      p->p[1] = p->buf + w * h;
      p->p[2] = p->p[1] + w * h / 4;
      p->stride[0] = (int)w;
      p->stride[1] = p->stride[2] = (int)w / 2;
      p->used = 1;
      p->is_ref = p->is_long = 0;
      p->id = ++d->pic_counter;
      return p;
    }
    if (!cats_avc__bump(d)) break;
  }
  return NULL;
}

/* 8.2.1: picture order count (frames only). */
static inline int64_t cats_avc__poc(cats_avc *d, const cats_avc__sh *h)
{
  const cats_avc__sps *s = d->as;
  if (s->poc_type == 0) {
    int max_lsb = 1 << s->log2_max_poc_lsb;
    int pm = h->idr ? 0 : d->prev_poc_msb, pl = h->idr ? 0 : d->prev_poc_lsb;
    int msb;
    if ((int)h->poc_lsb < pl && pl - (int)h->poc_lsb >= max_lsb / 2) msb = pm + max_lsb;
    else if ((int)h->poc_lsb > pl && (int)h->poc_lsb - pl > max_lsb / 2) msb = pm - max_lsb;
    else msb = pm;
    int top = msb + (int)h->poc_lsb;
    int bottom = top + h->delta_poc_bottom;
    if (h->nal_ref_idc) { d->prev_poc_msb = msb; d->prev_poc_lsb = (int)h->poc_lsb; }
    return top < bottom ? top : bottom;
  }
  int max_fn = 1 << s->log2_max_frame_num;
  int off;
  if (h->idr) off = 0;
  else if (d->prev_fn > (int)h->frame_num) off = d->prev_fn_offset + max_fn;
  else off = d->prev_fn_offset;
  int64_t poc;
  if (s->poc_type == 1) {
    int abs_fn = s->num_ref_in_poc_cycle ? off + (int)h->frame_num : 0;
    if (!h->nal_ref_idc && abs_fn > 0) abs_fn--;
    int expected = 0;
    if (abs_fn > 0) {
      int cycle = (abs_fn - 1) / (int)s->num_ref_in_poc_cycle, in = (abs_fn - 1) % (int)s->num_ref_in_poc_cycle;
      int delta = 0;
      for (unsigned i = 0; i < s->num_ref_in_poc_cycle; i++) delta += s->offset_for_ref[i];
      expected = cycle * delta;
      for (int i = 0; i <= in; i++) expected += s->offset_for_ref[i];
    }
    if (!h->nal_ref_idc) expected += s->offset_for_non_ref;
    int top = expected + h->delta_poc[0];
    int bottom = top + s->offset_for_top_to_bottom + h->delta_poc[1];
    poc = top < bottom ? top : bottom;
  } else {
    poc = h->idr ? 0 : (h->nal_ref_idc ? 2 * (off + (int)h->frame_num) : 2 * (off + (int)h->frame_num) - 1);
  }
  d->prev_fn_offset = off;
  d->prev_fn = (int)h->frame_num;
  return poc;
}

/* 8.2.4: reference picture lists for P and B slices. */
static inline int cats_avc__build_lists(cats_avc *d, const cats_avc__sh *h)
{
  const cats_avc__sps *s = d->as;
  int max_fn = 1 << s->log2_max_frame_num;
  cats_avc__pic *st[16], *lt[16];
  int ns = 0, nl = 0;
  int64_t cp = d->cur->poc;
  for (int i = 0; i < CATS_AVC_POOL; i++) {
    cats_avc__pic *p = &d->pics[i];
    if (!p->is_ref || p == d->cur || !p->buf) continue;
    if (p->is_long) { if (nl < 16) lt[nl++] = p; }
    else {
      p->frame_num_wrap = p->frame_num > (int)h->frame_num ? p->frame_num - max_fn : p->frame_num;
      if (ns < 16) st[ns++] = p;
    }
  }
  for (int i = 1; i < nl; i++) { cats_avc__pic *t = lt[i]; int j = i; while (j && lt[j - 1]->long_idx > t->long_idx) { lt[j] = lt[j - 1]; j--; } lt[j] = t; }
  int lists = h->type == 1 ? 2 : 1;
  cats_avc__pic *init[2][34];
  int n[2] = {0, 0};
  if (h->type == 0) {
    cats_avc__pic *t[16];
    memcpy(t, st, sizeof(cats_avc__pic *) * (size_t)ns);
    for (int i = 1; i < ns; i++) { cats_avc__pic *x = t[i]; int j = i; while (j && t[j - 1]->frame_num_wrap < x->frame_num_wrap) { t[j] = t[j - 1]; j--; } t[j] = x; }
    for (int i = 0; i < ns; i++) init[0][n[0]++] = t[i];
    for (int i = 0; i < nl; i++) init[0][n[0]++] = lt[i];
  } else {
    cats_avc__pic *bef[16], *aft[16];
    int nb = 0, na = 0;
    for (int i = 0; i < ns; i++) { if (st[i]->poc < cp) bef[nb++] = st[i]; else aft[na++] = st[i]; }
    for (int i = 1; i < nb; i++) { cats_avc__pic *x = bef[i]; int j = i; while (j && bef[j - 1]->poc < x->poc) { bef[j] = bef[j - 1]; j--; } bef[j] = x; }
    for (int i = 1; i < na; i++) { cats_avc__pic *x = aft[i]; int j = i; while (j && aft[j - 1]->poc > x->poc) { aft[j] = aft[j - 1]; j--; } aft[j] = x; }
    for (int i = 0; i < nb; i++) init[0][n[0]++] = bef[i];
    for (int i = 0; i < na; i++) init[0][n[0]++] = aft[i];
    for (int i = 0; i < na; i++) init[1][n[1]++] = aft[i];
    for (int i = 0; i < nb; i++) init[1][n[1]++] = bef[i];
    for (int i = 0; i < nl; i++) { init[0][n[0]++] = lt[i]; init[1][n[1]++] = lt[i]; }
    if (n[1] > 1 && !memcmp(init[0], init[1], sizeof(cats_avc__pic *) * (size_t)n[1])) {
      cats_avc__pic *t = init[1][0]; init[1][0] = init[1][1]; init[1][1] = t;
    }
  }
  for (int l = 0; l < lists; l++) {
    int want = (int)h->num_ref[l];
    cats_avc__pic *list[36] = {0};
    for (int i = 0; i < want && i < n[l]; i++) list[i] = init[l][i];
    if (!n[l]) return CATS_ERR_DECODE;
    int pred = (int)h->frame_num, idx = 0;
    for (unsigned m = 0; m < h->mod_count[l]; m++) {
      unsigned idc = h->mod[l][m].idc, val = h->mod[l][m].val;
      cats_avc__pic *target = NULL;
      int is_long = idc == 2;
      if (!is_long) {
        int diff = (int)val + 1;
        if (idc == 0) { pred -= diff; if (pred < 0) pred += max_fn; }
        else { pred += diff; if (pred >= max_fn) pred -= max_fn; }
        int pn = pred > (int)h->frame_num ? pred - max_fn : pred;
        for (int i = 0; i < ns; i++) if (st[i]->frame_num_wrap == pn) { target = st[i]; break; }
      } else {
        for (int i = 0; i < nl; i++) if (lt[i]->long_idx == (int)val) { target = lt[i]; break; }
      }
      if (!target || idx >= want) return CATS_ERR_DECODE;
      for (int c = want; c > idx; c--) list[c] = list[c - 1];
      list[idx++] = target;
      int w = idx;
      for (int c = idx; c <= want; c++)
        if (list[c] != target) list[w++] = list[c];
    }
    for (int i = 0; i < want; i++) {
      if (!list[i]) list[i] = list[0] ? list[0] : init[l][0];
      d->refs[l][i] = list[i];
    }
    d->nrefs[l] = want;
  }
  return CATS_OK;
}

/* 8.2.5: reference marking after a picture. */
static inline void cats_avc__mark(cats_avc *d, const cats_avc__sh *h, cats_avc__pic *cur)
{
  const cats_avc__sps *s = d->as;
  int max_fn = 1 << s->log2_max_frame_num;
  if (!h->nal_ref_idc) return;
  if (h->idr) {
    for (int i = 0; i < CATS_AVC_POOL; i++) if (&d->pics[i] != cur) { d->pics[i].is_ref = 0; d->pics[i].is_long = 0; }
    if (h->long_term_ref) { cur->is_long = 1; cur->long_idx = 0; d->max_long_idx = 0; }
    else d->max_long_idx = -1;
    cur->is_ref = 1;
    return;
  }
  int mmco5 = 0;
  if (h->adaptive) {
    for (unsigned k = 0; k < h->mmco_count; k++) {
      unsigned op = h->mmco[k].op;
      int curn = (int)h->frame_num;
      if (op == 1 || op == 3) {
        int pn = curn - ((int)h->mmco[k].a + 1);
        for (int i = 0; i < CATS_AVC_POOL; i++) {
          cats_avc__pic *p = &d->pics[i];
          if (p == cur || !p->is_ref || p->is_long) continue;
          int w = p->frame_num > curn ? p->frame_num - max_fn : p->frame_num;
          if (w != pn) continue;
          if (op == 1) p->is_ref = 0;
          else {
            for (int j = 0; j < CATS_AVC_POOL; j++) if (d->pics[j].is_long && d->pics[j].long_idx == (int)h->mmco[k].b) { d->pics[j].is_ref = 0; d->pics[j].is_long = 0; }
            p->is_long = 1; p->long_idx = (int)h->mmco[k].b;
          }
        }
      } else if (op == 2) {
        for (int i = 0; i < CATS_AVC_POOL; i++) if (d->pics[i].is_long && d->pics[i].long_idx == (int)h->mmco[k].a) { d->pics[i].is_ref = 0; d->pics[i].is_long = 0; }
      } else if (op == 4) {
        d->max_long_idx = (int)h->mmco[k].a - 1;
        for (int i = 0; i < CATS_AVC_POOL; i++) if (d->pics[i].is_long && d->pics[i].long_idx > d->max_long_idx) { d->pics[i].is_ref = 0; d->pics[i].is_long = 0; }
      } else if (op == 5) {
        for (int i = 0; i < CATS_AVC_POOL; i++) if (&d->pics[i] != cur) { d->pics[i].is_ref = 0; d->pics[i].is_long = 0; }
        d->max_long_idx = -1;
        mmco5 = 1;
      } else if (op == 6) {
        for (int j = 0; j < CATS_AVC_POOL; j++) if (&d->pics[j] != cur && d->pics[j].is_long && d->pics[j].long_idx == (int)h->mmco[k].b) { d->pics[j].is_ref = 0; d->pics[j].is_long = 0; }
        cur->is_long = 1; cur->long_idx = (int)h->mmco[k].b;
      }
    }
  } else {
    int count = 0;
    cats_avc__pic *oldest = NULL;
    for (int i = 0; i < CATS_AVC_POOL; i++) {
      cats_avc__pic *p = &d->pics[i];
      if (p == cur || !p->is_ref) continue;
      count++;
      if (!p->is_long) {
        p->frame_num_wrap = p->frame_num > (int)h->frame_num ? p->frame_num - max_fn : p->frame_num;
        if (!oldest || p->frame_num_wrap < oldest->frame_num_wrap) oldest = p;
      }
    }
    if (count >= (int)(s->max_num_ref_frames ? s->max_num_ref_frames : 1) && oldest) oldest->is_ref = 0;
  }
  cur->is_ref = 1;
  if (mmco5) {
    d->prev_mmco5 = 1; d->flush_next = 1;
    d->prev_poc_msb = 0; d->prev_poc_lsb = 0; d->prev_fn_offset = 0; d->prev_fn = 0;
    cur->frame_num = 0;
  }
}

/* ---- CAVLC residual block (9.2); levels come out in scan order ---- */
/* CAVLC codes are looked up by their count of leading zeros and the three bits after the first one */
static inline void cats_avc__vlc_table(uint16_t t[128], const uint8_t *len, const uint8_t *code, unsigned count)
{
  for (unsigned i = 0; i < 128; i++) {
    const unsigned rep = ((8u | (i & 7)) << 13 >> (i >> 3)) & 0x1ffffu;      /* 17 bits: 16 and one spare */
    t[i] = 0;
    for (unsigned j = 0; j < count; j++)
      if (len[j] && code[j] == (rep >> 1) >> (15 - (len[j] - 1))) { t[i] = (uint16_t)(len[j] << 8 | j); break; }
  }
}
static inline void cats_avc__cavlc_init(cats_avc__cavlc *t)
{
  if (t->ready) return;
  for (unsigned i = 0; i < 3; i++) cats_avc__vlc_table(t->token[i], cats_h264__tl1375[i], cats_h264__tb1375[i], 68);
  cats_avc__vlc_table(t->token[3], cats_h264__cdl1376, cats_h264__cdb1376, 20);
  for (unsigned i = 0; i < 15; i++) cats_avc__vlc_table(t->zeros[i], cats_h264__zl1375[i], cats_h264__zb1375[i], 16 - i);
  for (unsigned i = 0; i < 3; i++) cats_avc__vlc_table(t->czeros[i], cats_h264__czl1376[i], cats_h264__czb1376[i], 4 - i);
  for (unsigned i = 0; i < 7; i++) cats_avc__vlc_table(t->run[i], cats_h264__rl1375[i], cats_h264__rb1375[i], i < 6 ? i + 2 : 15);
  t->ready = 1;
}
/* symbol at the top of the window w, which moves past it; -1 for an invalid code */
static inline int cats_avc__vlc(const uint16_t t[128], uint64_t *w, unsigned *used)
{
  const int z = cats_avc__lz64(*w | 1u << 20);
  const unsigned e = z > 15 ? t[120] : t[z * 8 + (int)(*w << z >> 60 & 7)];
  if (!e) return -1;
  *w <<= e >> 8; *used += e >> 8;
  return (int)(e & 255);
}
static inline int cats_avc__dq(int v, int ls, int sh, int full)   /* 8.5.12.1: full = 4 (4x4) or 6 (8x8) */
{
  return sh >= full ? (v * ls) * (1 << (sh - full)) : (v * ls + (1 << (full - 1 - sh))) >> (full - sh);
}
/* CAVLC residual block (9.2). Coefficient k goes to lev[k] or, scaled, to out[scan[k * step]]. */
static inline int cats_avc__residual(const cats_avc__cavlc *t, cats_avc__br *b, int nc, unsigned maxn, unsigned *total,
                                     int *lev_out, int16_t *out, const uint8_t *scan, int step, const int *ls, int sh, int full)
{
  uint64_t w = cats_avc__peek(b);
  unsigned used = 0;
  int k, lev[16], rc = CATS_ERR_DECODE;
  *total = 0;
  if (maxn == 4) k = cats_avc__vlc(t->token[3], &w, &used);
  else if (nc >= 8) {
    unsigned v = (unsigned)(w >> 58);
    k = v == 3u ? 0 : (int)v + 4;
    w <<= 6; used = 6;
  } else k = cats_avc__vlc(t->token[nc < 2 ? 0 : nc < 4 ? 1 : 2], &w, &used);
  if (k < 0) goto out;
  const unsigned n = (unsigned)k / 4u, t1 = (unsigned)k % 4u;
  if (n > maxn || t1 > n) goto out;
  if (!n) { rc = 0; goto out; }
  *total = n;
  for (unsigned j = 0; j < t1; j++, w <<= 1, used++) lev[j] = w >> 63 ? -1 : 1;
  unsigned s = n > 10u && t1 < 3u;
  for (unsigned j = t1; j < n; j++) {
    if (used > 24) { cats_avc__skip(b, used); used = 0; w = cats_avc__peek(b); }
    const unsigned p = (unsigned)cats_avc__lz64(w | 1);
    unsigned bits, code;
    if (p > 15) goto out;
    code = cats_h264__levelbase1375(p, s, &bits);
    w <<= p + 1;
    if (bits) { code += (unsigned)(w >> (64 - bits)); w <<= bits; }
    used += p + 1 + bits;
    if (j == t1 && t1 < 3u) code += 2u;
    lev[j] = code & 1u ? -(int)((code + 1u) / 2u) : (int)((code + 2u) / 2u);
    s = cats_h264__suffix1375(s, lev[j]);
  }
  cats_avc__skip(b, used); used = 0; w = cats_avc__peek(b);
  int z = n == maxn ? 0 : cats_avc__vlc(maxn == 4u ? t->czeros[n - 1u] : t->zeros[n - 1u], &w, &used);
  if (z < 0) goto out;
  int p = (int)n + z - 1;
  if (p >= (int)maxn) goto out;
  for (unsigned j = 0; j < n; j++) {
    if (p < 0) goto out;
    if (lev_out) lev_out[p] = lev[j];
    else { const int at = scan[p * step]; out[at] = (int16_t)cats_avc__dq(lev[j], ls[at], sh, full); }
    if (j + 1u < n) {
      int r = 0;
      if (z) {
        if (used > 40) { cats_avc__skip(b, used); used = 0; w = cats_avc__peek(b); }
        r = cats_avc__vlc(t->run[z > 6 ? 6 : z - 1], &w, &used);
        if (r < 0 || r > z) goto out;
        z -= r;
      }
      p -= r + 1;
    }
  }
  rc = 0;
out:
  cats_avc__skip(b, used);
  if (rc) b->bad = 1;
  return b->bad ? CATS_ERR_DECODE : 0;
}

/* ---- pixel helpers, intra prediction, transforms ---- */
static inline int cats_avc__clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static inline int cats_avc__clip3(int lo, int hi, int v) { return v < lo ? lo : v > hi ? hi : v; }

/* t[0] = top-left, t[1+x] = top row (2N entries), l[y] = left column. */
static inline int cats_avc__P(const int *t, const int *l, int x, int y) { return y < 0 ? t[x + 1] : l[y]; }

static inline void cats_avc__pred_nxn(uint8_t *dst, int stride, int N, int mode, const int *t, const int *l, int at, int al)
{
  int pr[8][8];
#define PP(x, y) cats_avc__P(t, l, (x), (y))
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      int v = 128;
      switch (mode) {
        case 0: v = PP(x, -1); break;
        case 1: v = PP(-1, y); break;
        case 2: {
          int s = 0;
          if (at && al) { for (int i = 0; i < N; i++) s += PP(i, -1) + PP(-1, i); v = (s + N) / (2 * N); }
          else if (al) { for (int i = 0; i < N; i++) s += PP(-1, i); v = (s + N / 2) / N; }
          else if (at) { for (int i = 0; i < N; i++) s += PP(i, -1); v = (s + N / 2) / N; }
          break;
        }
        case 3:
          v = (x == N - 1 && y == N - 1) ? (PP(2 * N - 2, -1) + 3 * PP(2 * N - 1, -1) + 2) >> 2
                                         : (PP(x + y, -1) + 2 * PP(x + y + 1, -1) + PP(x + y + 2, -1) + 2) >> 2;
          break;
        case 4:
          if (x > y) v = (PP(x - y - 2, -1) + 2 * PP(x - y - 1, -1) + PP(x - y, -1) + 2) >> 2;
          else if (x < y) v = (PP(-1, y - x - 2) + 2 * PP(-1, y - x - 1) + PP(-1, y - x) + 2) >> 2;
          else v = (PP(0, -1) + 2 * PP(-1, -1) + PP(-1, 0) + 2) >> 2;
          break;
        case 5: {
          int z = 2 * x - y;
          if (z >= 0 && !(z & 1)) v = (PP(x - (y >> 1) - 1, -1) + PP(x - (y >> 1), -1) + 1) >> 1;
          else if (z >= 0) v = (PP(x - (y >> 1) - 2, -1) + 2 * PP(x - (y >> 1) - 1, -1) + PP(x - (y >> 1), -1) + 2) >> 2;
          else if (z == -1) v = (PP(-1, 0) + 2 * PP(-1, -1) + PP(0, -1) + 2) >> 2;
          else v = (PP(-1, y - 2 * x - 1) + 2 * PP(-1, y - 2 * x - 2) + PP(-1, y - 2 * x - 3) + 2) >> 2;
          break;
        }
        case 6: {
          int z = 2 * y - x;
          if (z >= 0 && !(z & 1)) v = (PP(-1, y - (x >> 1) - 1) + PP(-1, y - (x >> 1)) + 1) >> 1;
          else if (z >= 0) v = (PP(-1, y - (x >> 1) - 2) + 2 * PP(-1, y - (x >> 1) - 1) + PP(-1, y - (x >> 1)) + 2) >> 2;
          else if (z == -1) v = (PP(-1, 0) + 2 * PP(-1, -1) + PP(0, -1) + 2) >> 2;
          else v = (PP(x - 2 * y - 1, -1) + 2 * PP(x - 2 * y - 2, -1) + PP(x - 2 * y - 3, -1) + 2) >> 2;
          break;
        }
        case 7:
          if (!(y & 1)) v = (PP(x + (y >> 1), -1) + PP(x + (y >> 1) + 1, -1) + 1) >> 1;
          else v = (PP(x + (y >> 1), -1) + 2 * PP(x + (y >> 1) + 1, -1) + PP(x + (y >> 1) + 2, -1) + 2) >> 2;
          break;
        default: {
          int z = x + 2 * y, lim = 2 * N - 3;
          if (z > lim) v = PP(-1, N - 1);
          else if (z == lim) v = (PP(-1, N - 2) + 3 * PP(-1, N - 1) + 2) >> 2;
          else if (!(z & 1)) v = (PP(-1, y + (x >> 1)) + PP(-1, y + (x >> 1) + 1) + 1) >> 1;
          else v = (PP(-1, y + (x >> 1)) + 2 * PP(-1, y + (x >> 1) + 1) + PP(-1, y + (x >> 1) + 2) + 2) >> 2;
        }
      }
      pr[y][x] = v;
    }
#undef PP
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) dst[y * stride + x] = (uint8_t)pr[y][x];
}

/* 8.3.2.2.1 reference sample filtering for Intra 8x8. t has 17 entries (tl + 16), l has 8. */
static inline void cats_avc__filter8(int *t, int *l, int at, int al, int atl)
{
  int ft[17], fl[8];
  memcpy(ft, t, sizeof ft);
  memcpy(fl, l, sizeof fl);
  if (at) {
    ft[1] = atl ? (t[0] + 2 * t[1] + t[2] + 2) >> 2 : (3 * t[1] + t[2] + 2) >> 2;
    for (int x = 1; x < 15; x++) ft[1 + x] = (t[x] + 2 * t[x + 1] + t[x + 2] + 2) >> 2;
    ft[16] = (t[15] + 3 * t[16] + 2) >> 2;
  }
  if (atl) {
    if (at && al) ft[0] = (t[1] + 2 * t[0] + l[0] + 2) >> 2;
    else if (at) ft[0] = (3 * t[0] + t[1] + 2) >> 2;
    else if (al) ft[0] = (3 * t[0] + l[0] + 2) >> 2;
  }
  if (al) {
    fl[0] = atl ? (t[0] + 2 * l[0] + l[1] + 2) >> 2 : (3 * l[0] + l[1] + 2) >> 2;
    for (int y = 1; y < 7; y++) fl[y] = (l[y - 1] + 2 * l[y] + l[y + 1] + 2) >> 2;
    fl[7] = (l[6] + 3 * l[7] + 2) >> 2;
  }
  memcpy(t, ft, sizeof ft);
  memcpy(l, fl, sizeof fl);
}

static inline void cats_avc__pred16(uint8_t *dst, int stride, int mode, int al, int at, int atl)
{
  int t[17], l[16];
  for (int i = 0; i < 16; i++) { t[1 + i] = at ? dst[i - stride] : 0; l[i] = al ? dst[i * stride - 1] : 0; }
  t[0] = atl ? dst[-stride - 1] : 0;
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++) {
      int v;
      if (mode == 0) v = t[1 + x];
      else if (mode == 1) v = l[y];
      else if (mode == 2) {
        int s = 0;
        if (at && al) { for (int i = 0; i < 16; i++) s += t[1 + i] + l[i]; v = (s + 16) >> 5; }
        else if (al) { for (int i = 0; i < 16; i++) s += l[i]; v = (s + 8) >> 4; }
        else if (at) { for (int i = 0; i < 16; i++) s += t[1 + i]; v = (s + 8) >> 4; }
        else v = 128;
      } else {
        int H = 0, V = 0;
        for (int i = 0; i < 8; i++) {
          H += (i + 1) * (t[1 + 8 + i] - (6 - i >= 0 ? t[1 + 6 - i] : t[0]));
          V += (i + 1) * (l[8 + i] - (6 - i >= 0 ? l[6 - i] : t[0]));
        }
        int a = 16 * (l[15] + t[16]), b = (5 * H + 32) >> 6, c = (5 * V + 32) >> 6;
        v = cats_avc__clip((a + b * (x - 7) + c * (y - 7) + 16) >> 5);
      }
      dst[y * stride + x] = (uint8_t)v;
    }
}

static inline void cats_avc__pred_chroma(uint8_t *dst, int stride, int mode, int al, int at, int atl)
{
  int t[9], l[8];
  for (int i = 0; i < 8; i++) { t[1 + i] = at ? dst[i - stride] : 0; l[i] = al ? dst[i * stride - 1] : 0; }
  t[0] = atl ? dst[-stride - 1] : 0;
  if (mode == 0) {
    for (int by = 0; by < 2; by++)
      for (int bx = 0; bx < 2; bx++) {
        int st = 0, sl = 0, v = 128;
        for (int i = 0; i < 4; i++) { st += t[1 + bx * 4 + i]; sl += l[by * 4 + i]; }
        if ((!bx && !by) || (bx && by)) {
          if (at && al) v = (st + sl + 4) >> 3;
          else if (al) v = (sl + 2) >> 2;
          else if (at) v = (st + 2) >> 2;
        } else if (bx) {
          if (at) v = (st + 2) >> 2; else if (al) v = (sl + 2) >> 2;
        } else {
          if (al) v = (sl + 2) >> 2; else if (at) v = (st + 2) >> 2;
        }
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) dst[(by * 4 + y) * stride + bx * 4 + x] = (uint8_t)v;
      }
  } else if (mode == 1) {
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) dst[y * stride + x] = (uint8_t)l[y];
  } else if (mode == 2) {
    for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) dst[y * stride + x] = (uint8_t)t[1 + x];
  } else {
    int H = 0, V = 0;
    for (int i = 0; i < 4; i++) {
      H += (i + 1) * (t[1 + 4 + i] - (2 - i >= 0 ? t[1 + 2 - i] : t[0]));
      V += (i + 1) * (l[4 + i] - (2 - i >= 0 ? l[2 - i] : t[0]));
    }
    int a = 16 * (l[7] + t[8]), b = (34 * H + 32) >> 6, c = (34 * V + 32) >> 6;
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 8; x++) dst[y * stride + x] = (uint8_t)cats_avc__clip((a + b * (x - 3) + c * (y - 3) + 16) >> 5);
  }
}

static const uint8_t cats_avc__norm4[6][3] = {{10, 16, 13}, {11, 18, 14}, {13, 20, 16}, {14, 23, 18}, {16, 25, 20}, {18, 29, 23}};
static const uint8_t cats_avc__norm8[6][6] = {{20, 18, 32, 19, 25, 24}, {22, 19, 35, 21, 28, 26}, {26, 23, 42, 24, 33, 31},
                                              {28, 25, 45, 26, 35, 33}, {32, 28, 51, 30, 40, 38}, {36, 32, 58, 34, 46, 43}};
static const uint8_t cats_avc__qpc_tab[22] = {29, 30, 31, 32, 32, 33, 34, 34, 35, 35, 36, 36, 37, 37, 37, 38, 38, 38, 39, 39, 39, 39};
static inline int cats_avc__qpc(int qpy, int off)
{
  int q = cats_avc__clip3(0, 51, qpy + off);
  return q < 30 ? q : cats_avc__qpc_tab[q - 30];
}

/* LevelScale tables: ls4[list][qp%6][raster], ls8[list][qp%6][raster]. */
static inline void cats_avc__level_scale(const cats_avc__pps *p, int ls4[6][6][16], int ls8[2][6][64])
{
  for (int l = 0; l < 6; l++)
    for (int m = 0; m < 6; m++)
      for (int k = 0; k < 16; k++) {
        int pos = cats_avc__zz4[k], i = pos >> 2, j = pos & 3;
        int n = cats_avc__norm4[m][(!(i & 1) && !(j & 1)) ? 0 : ((i & 1) && (j & 1)) ? 1 : 2];
        ls4[l][m][pos] = p->scale4[l][k] * n;
      }
  for (int l = 0; l < 2; l++)
    for (int m = 0; m < 6; m++)
      for (int k = 0; k < 64; k++) {
        int pos = cats_avc__zz8[k], i = pos >> 3, j = pos & 7, c;
        if (!(i & 3) && !(j & 3)) c = 0;
        else if ((i & 1) && (j & 1)) c = 1;
        else if ((i & 3) == 2 && (j & 3) == 2) c = 2;
        else if ((!(i & 3) && (j & 1)) || ((i & 1) && !(j & 3))) c = 3;
        else if ((!(i & 3) && (j & 3) == 2) || ((i & 3) == 2 && !(j & 3))) c = 4;
        else c = 5;
        ls8[l][m][pos] = p->scale8[l][k] * cats_avc__norm8[m][c];
      }
}

/* The inverse transforms add their output to dst and clear c. Conforming streams never leave the 16-bit range. */
#ifdef CATS_AVC_SIMD
static inline void cats_avc__idct4(int16_t *c, uint8_t *dst, int stride)
{
  const __m128i z = _mm_setzero_si128();
  __m128i a = _mm_loadu_si128((const __m128i *)c), b = _mm_loadu_si128((const __m128i *)(c + 8));   /* rows 0 1, rows 2 3 */
  _mm_storeu_si128((__m128i *)c, z); _mm_storeu_si128((__m128i *)(c + 8), z);
  for (int pass = 0; pass < 2; pass++) {
    __m128i t0 = _mm_unpacklo_epi16(a, _mm_unpackhi_epi64(a, a)), t1 = _mm_unpacklo_epi16(b, _mm_unpackhi_epi64(b, b));
    __m128i x01 = _mm_unpacklo_epi32(t0, t1), x23 = _mm_unpackhi_epi32(t0, t1);                      /* columns 0 1, columns 2 3 */
    __m128i x0 = x01, x1 = _mm_unpackhi_epi64(x01, x01), x2 = x23, x3 = _mm_unpackhi_epi64(x23, x23);
    __m128i e0, e1, e2, e3;
    if (pass) x0 = _mm_add_epi16(x0, _mm_set1_epi16(32));
    e0 = _mm_add_epi16(x0, x2); e1 = _mm_sub_epi16(x0, x2); e2 = _mm_sub_epi16(_mm_srai_epi16(x1, 1), x3); e3 = _mm_add_epi16(x1, _mm_srai_epi16(x3, 1));
    a = _mm_unpacklo_epi64(_mm_add_epi16(e0, e3), _mm_add_epi16(e1, e2));
    b = _mm_unpacklo_epi64(_mm_sub_epi16(e1, e2), _mm_sub_epi16(e0, e3));
  }
  a = _mm_srai_epi16(a, 6); b = _mm_srai_epi16(b, 6);
  {
    int p[4];
    for (int i = 0; i < 4; i++) memcpy(&p[i], dst + i * (ptrdiff_t)stride, 4);
    a = _mm_add_epi16(a, _mm_unpacklo_epi8(_mm_unpacklo_epi32(_mm_cvtsi32_si128(p[0]), _mm_cvtsi32_si128(p[1])), z));
    b = _mm_add_epi16(b, _mm_unpacklo_epi8(_mm_unpacklo_epi32(_mm_cvtsi32_si128(p[2]), _mm_cvtsi32_si128(p[3])), z));
    _mm_storeu_si128((__m128i *)p, _mm_packus_epi16(a, b));
    for (int i = 0; i < 4; i++) memcpy(dst + i * (ptrdiff_t)stride, &p[i], 4);
  }
}
static inline void cats_avc__idct8(int16_t *c, uint8_t *dst, int stride)
{
#define A_(x, y) _mm_add_epi16(x, y)
#define S_(x, y) _mm_sub_epi16(x, y)
#define SR_(x, n) _mm_srai_epi16(x, n)
  const __m128i z = _mm_setzero_si128();
  __m128i d[8], b[8];
  for (int i = 0; i < 8; i++) { d[i] = _mm_loadu_si128((const __m128i *)(c + i * 8)); _mm_storeu_si128((__m128i *)(c + i * 8), z); }
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < 4; i++) { b[2 * i] = _mm_unpacklo_epi16(d[2 * i], d[2 * i + 1]); b[2 * i + 1] = _mm_unpackhi_epi16(d[2 * i], d[2 * i + 1]); }
    for (int i = 0; i < 2; i++) {
      d[i * 4] = _mm_unpacklo_epi32(b[i * 4], b[i * 4 + 2]); d[i * 4 + 1] = _mm_unpackhi_epi32(b[i * 4], b[i * 4 + 2]);
      d[i * 4 + 2] = _mm_unpacklo_epi32(b[i * 4 + 1], b[i * 4 + 3]); d[i * 4 + 3] = _mm_unpackhi_epi32(b[i * 4 + 1], b[i * 4 + 3]);
    }
    for (int i = 0; i < 4; i++) { b[2 * i] = _mm_unpacklo_epi64(d[i], d[i + 4]); b[2 * i + 1] = _mm_unpackhi_epi64(d[i], d[i + 4]); }
    if (pass) b[0] = A_(b[0], _mm_set1_epi16(32));
    {
      __m128i a0 = A_(b[0], b[4]), a4 = S_(b[0], b[4]), a2 = S_(SR_(b[2], 1), b[6]), a6 = A_(b[2], SR_(b[6], 1));
      __m128i b0 = A_(a0, a6), b2 = A_(a4, a2), b4 = S_(a4, a2), b6 = S_(a0, a6);
      __m128i a1 = S_(S_(S_(b[5], b[3]), b[7]), SR_(b[7], 1)), a3 = S_(S_(A_(b[1], b[7]), b[3]), SR_(b[3], 1));
      __m128i a5 = A_(A_(S_(b[7], b[1]), b[5]), SR_(b[5], 1)), a7 = A_(A_(A_(b[3], b[5]), b[1]), SR_(b[1], 1));
      __m128i b1 = A_(a1, SR_(a7, 2)), b7 = S_(a7, SR_(a1, 2)), b3 = A_(a3, SR_(a5, 2)), b5 = S_(SR_(a3, 2), a5);
      d[0] = A_(b0, b7); d[1] = A_(b2, b5); d[2] = A_(b4, b3); d[3] = A_(b6, b1);
      d[4] = S_(b6, b1); d[5] = S_(b4, b3); d[6] = S_(b2, b5); d[7] = S_(b0, b7);
    }
  }
  for (int i = 0; i < 8; i++, dst += stride)
    _mm_storel_epi64((__m128i *)dst, _mm_packus_epi16(A_(SR_(d[i], 6), _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)dst), z)), z));
#undef A_
#undef S_
#undef SR_
}
#else
static inline void cats_avc__idct4(int16_t *c, uint8_t *dst, int stride)
{
  int t[16];
  for (int i = 0; i < 4; i++) {
    const int16_t *r = c + 4 * i;
    int e0 = r[0] + r[2], e1 = r[0] - r[2], e2 = (r[1] >> 1) - r[3], e3 = r[1] + (r[3] >> 1);
    t[4 * i] = e0 + e3; t[4 * i + 1] = e1 + e2; t[4 * i + 2] = e1 - e2; t[4 * i + 3] = e0 - e3;
  }
  memset(c, 0, 16 * sizeof *c);
  for (int j = 0; j < 4; j++) {
    int e0 = t[j] + t[8 + j], e1 = t[j] - t[8 + j], e2 = (t[4 + j] >> 1) - t[12 + j], e3 = t[4 + j] + (t[12 + j] >> 1);
    int o[4] = {e0 + e3, e1 + e2, e1 - e2, e0 - e3};
    for (int i = 0; i < 4; i++) dst[i * stride + j] = (uint8_t)cats_avc__clip(dst[i * stride + j] + ((o[i] + 32) >> 6));
  }
}
static inline void cats_avc__idct8_1d(const int *in, int step, int *out)
{
  int d0 = in[0], d1 = in[step], d2 = in[2 * step], d3 = in[3 * step], d4 = in[4 * step], d5 = in[5 * step], d6 = in[6 * step], d7 = in[7 * step];
  int a0 = d0 + d4, a4 = d0 - d4, a2 = (d2 >> 1) - d6, a6 = d2 + (d6 >> 1);
  int b0 = a0 + a6, b2 = a4 + a2, b4 = a4 - a2, b6 = a0 - a6;
  int a1 = -d3 + d5 - d7 - (d7 >> 1), a3 = d1 + d7 - d3 - (d3 >> 1), a5 = -d1 + d7 + d5 + (d5 >> 1), a7 = d3 + d5 + d1 + (d1 >> 1);
  int b1 = a1 + (a7 >> 2), b7 = a7 - (a1 >> 2), b3 = a3 + (a5 >> 2), b5 = (a3 >> 2) - a5;
  out[0] = b0 + b7; out[step] = b2 + b5; out[2 * step] = b4 + b3; out[3 * step] = b6 + b1;
  out[4 * step] = b6 - b1; out[5 * step] = b4 - b3; out[6 * step] = b2 - b5; out[7 * step] = b0 - b7;
}
static inline void cats_avc__idct8(int16_t *c, uint8_t *dst, int stride)
{
  int t[64], o[64];
  for (int i = 0; i < 64; i++) { t[i] = c[i]; c[i] = 0; }
  for (int i = 0; i < 8; i++) cats_avc__idct8_1d(t + 8 * i, 1, o + 8 * i);
  for (int j = 0; j < 8; j++) cats_avc__idct8_1d(o + j, 8, t + j);
  for (int i = 0; i < 8; i++)
    for (int j = 0; j < 8; j++) dst[i * stride + j] = (uint8_t)cats_avc__clip(dst[i * stride + j] + ((t[i * 8 + j] + 32) >> 6));
}
#endif

/* Inverse Hadamard of the Intra16x16 luma DC (8.5.10); in/out raster 4x4. */
static inline void cats_avc__dc16(int *c, int ls00, int qp)
{
  int t[16], f[16];
  for (int i = 0; i < 4; i++) {
    const int *r = c + 4 * i;
    int a = r[0] + r[1], b = r[0] - r[1], cc = r[2] + r[3], dd = r[2] - r[3];
    t[4 * i] = a + cc; t[4 * i + 1] = a - cc; t[4 * i + 2] = b - dd; t[4 * i + 3] = b + dd;
  }
  for (int j = 0; j < 4; j++) {
    int a = t[j] + t[4 + j], b = t[j] - t[4 + j], cc = t[8 + j] + t[12 + j], dd = t[8 + j] - t[12 + j];
    f[j] = a + cc; f[4 + j] = a - cc; f[8 + j] = b - dd; f[12 + j] = b + dd;
  }
  int sh = qp / 6;
  for (int i = 0; i < 16; i++)
    c[i] = sh >= 6 ? (f[i] * ls00) * (1 << (sh - 6)) : (f[i] * ls00 + (1 << (5 - sh))) >> (6 - sh);
}

/* ---- inter prediction (8.4.2) ---- */
#ifdef CATS_AVC_SIMD
/* ---- SSE2 motion compensation ---- */
static inline __m128i cats_avc__ld8(const uint8_t *p) { return _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)p), _mm_setzero_si128()); }
/* a - 5b + 20c + 20d - 5e + f, not rounded */
static inline __m128i cats_avc__sum6(__m128i a, __m128i b, __m128i c, __m128i d, __m128i e, __m128i f)
{
  const __m128i x = _mm_sub_epi16(_mm_slli_epi16(_mm_add_epi16(c, d), 2), _mm_add_epi16(b, e));
  return _mm_add_epi16(_mm_add_epi16(a, f), _mm_add_epi16(x, _mm_slli_epi16(x, 2)));
}
static inline __m128i cats_avc__tap6(const uint8_t *p)
{
  return cats_avc__sum6(cats_avc__ld8(p - 2), cats_avc__ld8(p - 1), cats_avc__ld8(p), cats_avc__ld8(p + 1), cats_avc__ld8(p + 2), cats_avc__ld8(p + 3));
}
static inline __m128i cats_avc__half(__m128i raw) { return _mm_srai_epi16(_mm_add_epi16(raw, _mm_set1_epi16(16)), 5); }
static inline void cats_avc__st(uint8_t *d, __m128i v, int w)
{
  if (w >= 8) _mm_storel_epi64((__m128i *)d, v);
  else if (w == 4) { int t = _mm_cvtsi128_si32(v); memcpy(d, &t, 4); }
  else { int t = _mm_cvtsi128_si32(v); memcpy(d, &t, 2); }
}
/* The three half-sample planes. avg: a block whose samples are averaged with the plane, or NULL */
static inline void cats_avc__plane_b(const uint8_t *src, ptrdiff_t ss, int w, int h, const uint8_t *avg, ptrdiff_t as, uint8_t *dst, ptrdiff_t ds)
{
  for (; h > 0; h--, src += ss, dst += ds) {
    __m128i v = cats_avc__half(cats_avc__tap6(src));
    if (w == 16) {
      v = _mm_packus_epi16(v, cats_avc__half(cats_avc__tap6(src + 8)));
      if (avg) v = _mm_avg_epu8(v, _mm_loadu_si128((const __m128i *)avg));
      _mm_storeu_si128((__m128i *)dst, v);
    } else {
      v = _mm_packus_epi16(v, v);
      if (avg) v = _mm_avg_epu8(v, _mm_loadl_epi64((const __m128i *)avg));
      cats_avc__st(dst, v, w);
    }
    if (avg) avg += as;
  }
}
static inline void cats_avc__plane_h(const uint8_t *src, ptrdiff_t ss, int w, int h, const uint8_t *avg, ptrdiff_t as, uint8_t *dst, ptrdiff_t ds)
{
  for (int c = 0; c < w; c += 8) {
    const uint8_t *p = src + c + 3 * ss;
    __m128i a = cats_avc__ld8(p - 5 * ss), b = cats_avc__ld8(p - 4 * ss), x = cats_avc__ld8(p - 3 * ss), y = cats_avc__ld8(p - 2 * ss), e = cats_avc__ld8(p - ss);
    for (int r = 0; r < h; r++, p += ss) {
      __m128i f = cats_avc__ld8(p), v = cats_avc__half(cats_avc__sum6(a, b, x, y, e, f));
      v = _mm_packus_epi16(v, v);
      if (avg) v = _mm_avg_epu8(v, _mm_loadl_epi64((const __m128i *)(avg + r * as + c)));
      cats_avc__st(dst + r * ds + c, v, w - c);
      a = b; b = x; x = y; y = e; e = f;
    }
  }
}
static inline void cats_avc__plane_j(const uint8_t *src, ptrdiff_t ss, int w, int h, const uint8_t *avg, ptrdiff_t as, uint8_t *dst, ptrdiff_t ds)
{
  const __m128i k1 = _mm_set1_epi32((int)(((unsigned)(uint16_t)-5 << 16) | 1u)), k2 = _mm_set1_epi32((20 << 16) | 20), k3 = _mm_set1_epi32((int)((1u << 16) | (uint16_t)-5));
  const __m128i rnd = _mm_set1_epi32(512);
  for (int c = 0; c < w; c += 8) {
    __m128i R[21];
    for (int r = 0; r < h + 5; r++) R[r] = cats_avc__tap6(src + (r - 2) * ss + c);
    for (int r = 0; r < h; r++) {
      __m128i lo = _mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi16(R[r], R[r + 1]), k1), _mm_madd_epi16(_mm_unpacklo_epi16(R[r + 2], R[r + 3]), k2)),
                                 _mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi16(R[r + 4], R[r + 5]), k3), rnd));
      __m128i hi = _mm_add_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpackhi_epi16(R[r], R[r + 1]), k1), _mm_madd_epi16(_mm_unpackhi_epi16(R[r + 2], R[r + 3]), k2)),
                                 _mm_add_epi32(_mm_madd_epi16(_mm_unpackhi_epi16(R[r + 4], R[r + 5]), k3), rnd));
      __m128i v = _mm_packs_epi32(_mm_srai_epi32(lo, 10), _mm_srai_epi32(hi, 10));
      v = _mm_packus_epi16(v, v);
      if (avg) v = _mm_avg_epu8(v, _mm_loadl_epi64((const __m128i *)(avg + r * as + c)));
      cats_avc__st(dst + r * ds + c, v, w - c);
    }
  }
}
/* luma quarter-sample interpolation; src points at the full-sample position of the block, with 2 samples of margin
 * before and 3 (+ up to 7 for narrow blocks) after in both directions */
static inline void cats_avc__mc_luma_simd(const uint8_t *src, ptrdiff_t ss, int fx, int fy, int w, int h, uint8_t *dst, int ds)
{
  uint8_t P[16 * 16];
  if (!fx && !fy) {
    for (int r = 0; r < h; r++, src += ss, dst += ds) {
      if (w == 16) _mm_storeu_si128((__m128i *)dst, _mm_loadu_si128((const __m128i *)src));
      else cats_avc__st(dst, _mm_loadl_epi64((const __m128i *)src), w);
    }
  } else if (!fy) cats_avc__plane_b(src, ss, w, h, fx == 2 ? NULL : src + (fx == 3), ss, dst, ds);
  else if (!fx) cats_avc__plane_h(src, ss, w, h, fy == 2 ? NULL : src + (fy == 3 ? ss : 0), ss, dst, ds);
  else if (fx == 2 && fy == 2) cats_avc__plane_j(src, ss, w, h, NULL, 0, dst, ds);
  else if (fx == 2) {
    cats_avc__plane_b(src + (fy == 3 ? ss : 0), ss, w, h, NULL, 0, P, 16);      /* b or s */
    cats_avc__plane_j(src, ss, w, h, P, 16, dst, ds);
  } else if (fy == 2) {
    cats_avc__plane_h(src + (fx == 3), ss, w, h, NULL, 0, P, 16);               /* h or m */
    cats_avc__plane_j(src, ss, w, h, P, 16, dst, ds);
  } else {
    cats_avc__plane_b(src + (fy == 3 ? ss : 0), ss, w, h, NULL, 0, P, 16);
    cats_avc__plane_h(src + (fx == 3), ss, w, h, P, 16, dst, ds);
  }
}
#endif

static inline void cats_avc__mc_luma(const uint8_t *ref, int stride, int W, int H, int x, int y, int mvx, int mvy,
                                     int w, int h, uint8_t *dst, int ds)
{
  int xi = x + (mvx >> 2), yi = y + (mvy >> 2), fx = mvx & 3, fy = mvy & 3;
#ifdef CATS_AVC_SIMD
  if (w == 4 || w == 8 || w == 16) {
    int wr = (w + 7) & ~7;
    if (xi >= 2 && xi + wr + 3 <= W && yi >= 2 && yi + h + 3 <= H) {
      cats_avc__mc_luma_simd(ref + (size_t)yi * stride + xi, stride, fx, fy, w, h, dst, ds);
      return;
    }
    {
      uint8_t tmp[21 * 32];
      for (int r = 0; r < h + 5; r++) {
        const uint8_t *row = ref + (size_t)cats_avc__clip3(0, H - 1, yi - 2 + r) * stride;
        for (int c = 0; c < wr + 5; c++) tmp[r * 32 + c] = row[cats_avc__clip3(0, W - 1, xi - 2 + c)];
      }
      cats_avc__mc_luma_simd(tmp + 2 * 32 + 2, 32, fx, fy, w, h, dst, ds);
      return;
    }
  }
#endif
  if (!fx && !fy && xi >= 0 && xi + w <= W && yi >= 0 && yi + h <= H) {
    for (int r = 0; r < h; r++) memcpy(dst + r * ds, ref + (size_t)(yi + r) * stride + xi, (size_t)w);
    return;
  }
  int T[21][21];
  if (xi - 2 >= 0 && xi + w + 3 <= W && yi - 2 >= 0 && yi + h + 3 <= H) {
    for (int r = 0; r < h + 5; r++) {
      const uint8_t *row = ref + (size_t)(yi - 2 + r) * stride + (xi - 2);
      for (int c = 0; c < w + 5; c++) T[r][c] = row[c];
    }
  } else {
    for (int r = 0; r < h + 5; r++) {
      int yy = cats_avc__clip3(0, H - 1, yi - 2 + r);
      const uint8_t *row = ref + (size_t)yy * stride;
      for (int c = 0; c < w + 5; c++) T[r][c] = row[cats_avc__clip3(0, W - 1, xi - 2 + c)];
    }
  }
  if (!fx && !fy) {
    for (int r = 0; r < h; r++) for (int c = 0; c < w; c++) dst[r * ds + c] = (uint8_t)T[r + 2][c + 2];
    return;
  }
  int bI[21][16], hI[16][17], jI[16][16];
  int needj = (fx == 2 && fy) || (fy == 2 && fx);
  int needh = fy && fx != 2;
  /* rows of the horizontal half-sample plane b that are used */
  int br0 = 0, br1 = 0;
  if (fx) {
    if (needj) { br0 = 0; br1 = h + 5; }
    else if (fy == 3) { br0 = 3; br1 = h + 3; }
    else { br0 = 2; br1 = h + 2; }
  }
  for (int r = br0; r < br1; r++)
    for (int c = 0; c < w; c++) bI[r][c] = T[r][c] - 5 * T[r][c + 1] + 20 * T[r][c + 2] + 20 * T[r][c + 3] - 5 * T[r][c + 4] + T[r][c + 5];
  if (needh) {
    int hc = fx == 3 ? w + 1 : w;
    for (int r = 0; r < h; r++)
      for (int c = 0; c < hc; c++)
        hI[r][c] = T[r][c + 2] - 5 * T[r + 1][c + 2] + 20 * T[r + 2][c + 2] + 20 * T[r + 3][c + 2] - 5 * T[r + 4][c + 2] + T[r + 5][c + 2];
  }
  if (needj)
    for (int r = 0; r < h; r++)
      for (int c = 0; c < w; c++)
        jI[r][c] = bI[r][c] - 5 * bI[r + 1][c] + 20 * bI[r + 2][c] + 20 * bI[r + 3][c] - 5 * bI[r + 4][c] + bI[r + 5][c];
  /* fy == 0 or fx == 0: single-plane cases */
  if (!fy) {
    for (int r = 0; r < h; r++)
      for (int c = 0; c < w; c++) {
        int b = cats_avc__clip((bI[r + 2][c] + 16) >> 5);
        dst[r * ds + c] = (uint8_t)(fx == 2 ? b : ((fx == 1 ? T[r + 2][c + 2] : T[r + 2][c + 3]) + b + 1) >> 1);
      }
    return;
  }
  if (!fx) {
    for (int r = 0; r < h; r++)
      for (int c = 0; c < w; c++) {
        int hh = cats_avc__clip((hI[r][c] + 16) >> 5);
        dst[r * ds + c] = (uint8_t)(fy == 2 ? hh : ((fy == 1 ? T[r + 2][c + 2] : T[r + 3][c + 2]) + hh + 1) >> 1);
      }
    return;
  }
  for (int r = 0; r < h; r++)
    for (int c = 0; c < w; c++) {
      int b = 0, s = 0, hh = 0, m = 0, j = 0, v;
      if (fx != 2 || fy != 2) {
        if (fy == 3) s = cats_avc__clip((bI[r + 3][c] + 16) >> 5);
        else if (br1 > br0) b = cats_avc__clip((bI[r + 2][c] + 16) >> 5);
      }
      if (needh) {
        if (fx == 3) m = cats_avc__clip((hI[r][c + 1] + 16) >> 5);
        else hh = cats_avc__clip((hI[r][c] + 16) >> 5);
      }
      if (needj) j = cats_avc__clip((jI[r][c] + 512) >> 10);
      switch (fy * 4 + fx) {
        case 5: v = (b + hh + 1) >> 1; break;
        case 6: v = (b + j + 1) >> 1; break;
        case 7: v = (b + m + 1) >> 1; break;
        case 9: v = (hh + j + 1) >> 1; break;
        case 10: v = j; break;
        case 11: v = (j + m + 1) >> 1; break;
        case 13: v = (hh + s + 1) >> 1; break;
        case 14: v = (j + s + 1) >> 1; break;
        default: v = (m + s + 1) >> 1; break;
      }
      dst[r * ds + c] = (uint8_t)v;
    }
}

static inline void cats_avc__mc_chroma(const uint8_t *ref, int stride, int W, int H, int x, int y, int mvx, int mvy,
                                       int w, int h, uint8_t *dst, int ds)
{
  int xi = x + (mvx >> 3), yi = y + (mvy >> 3), fx = mvx & 7, fy = mvy & 7;
#ifdef CATS_AVC_SIMD
  if (w <= 8 && xi >= 0 && xi + 9 <= W && yi >= 0 && yi + h + 1 <= H) {
    const uint8_t *p = ref + (size_t)yi * stride + xi;
    if (!(fx | fy)) {
      for (int r = 0; r < h; r++, p += stride) cats_avc__st(dst + r * ds, _mm_loadl_epi64((const __m128i *)p), w);
      return;
    }
    {
      const __m128i kx = _mm_set1_epi16((short)fx), ky = _mm_set1_epi16((short)fy), rnd = _mm_set1_epi16(32);
      __m128i a = cats_avc__ld8(p), t = _mm_add_epi16(_mm_slli_epi16(a, 3), _mm_mullo_epi16(_mm_sub_epi16(cats_avc__ld8(p + 1), a), kx));   /* 8a + fx(b - a) */
      for (int r = 0; r < h; r++) {
        __m128i u, v;
        p += stride;
        a = cats_avc__ld8(p);
        u = _mm_add_epi16(_mm_slli_epi16(a, 3), _mm_mullo_epi16(_mm_sub_epi16(cats_avc__ld8(p + 1), a), kx));
        v = _mm_add_epi16(_mm_slli_epi16(t, 3), _mm_mullo_epi16(_mm_sub_epi16(u, t), ky));
        v = _mm_srli_epi16(_mm_add_epi16(v, rnd), 6);
        cats_avc__st(dst + r * ds, _mm_packus_epi16(v, v), w);
        t = u;
      }
    }
    return;
  }
#endif
  if (xi >= 0 && xi + w + 1 <= W && yi >= 0 && yi + h + 1 <= H) {
    const int wa = (8 - fx) * (8 - fy), wb = fx * (8 - fy), wc = (8 - fx) * fy, wd = fx * fy;
    if (!fx && !fy) {                       /* full-sample: weights collapse to 64*r0 */
      for (int r = 0; r < h; r++) memcpy(dst + r * ds, ref + (size_t)(yi + r) * stride + xi, (size_t)w);
      return;
    }
    if (!fy) {                              /* horizontal only */
      for (int r = 0; r < h; r++) {
        const uint8_t *r0 = ref + (size_t)(yi + r) * stride + xi;
        uint8_t *pd = dst + r * ds;
        for (int c = 0; c < w; c++) pd[c] = (uint8_t)((wa * r0[c] + wb * r0[c + 1] + 32) >> 6);
      }
      return;
    }
    if (!fx) {                              /* vertical only */
      for (int r = 0; r < h; r++) {
        const uint8_t *r0 = ref + (size_t)(yi + r) * stride + xi, *r1 = r0 + stride;
        uint8_t *pd = dst + r * ds;
        for (int c = 0; c < w; c++) pd[c] = (uint8_t)((wa * r0[c] + wc * r1[c] + 32) >> 6);
      }
      return;
    }
    for (int r = 0; r < h; r++) {
      const uint8_t *r0 = ref + (size_t)(yi + r) * stride + xi, *r1 = r0 + stride;
      uint8_t *pd = dst + r * ds;
      for (int c = 0; c < w; c++) pd[c] = (uint8_t)((wa * r0[c] + wb * r0[c + 1] + wc * r1[c] + wd * r1[c + 1] + 32) >> 6);
    }
    return;
  }
  for (int r = 0; r < h; r++) {
    const uint8_t *r0 = ref + (size_t)cats_avc__clip3(0, H - 1, yi + r) * stride;
    const uint8_t *r1 = ref + (size_t)cats_avc__clip3(0, H - 1, yi + r + 1) * stride;
    for (int c = 0; c < w; c++) {
      int x0 = cats_avc__clip3(0, W - 1, xi + c), x1 = cats_avc__clip3(0, W - 1, xi + c + 1);
      dst[r * ds + c] = (uint8_t)(((8 - fx) * (8 - fy) * r0[x0] + fx * (8 - fy) * r0[x1] + (8 - fx) * fy * r1[x0] + fx * fy * r1[x1] + 32) >> 6);
    }
  }
}

static inline void cats_avc__weight(uint8_t *dst, int ds, int w, int h, int log2wd, int wt, int off)
{
  for (int r = 0; r < h; r++)
    for (int c = 0; c < w; c++) {
      int v = dst[r * ds + c] * wt;
      v = log2wd >= 1 ? ((v + (1 << (log2wd - 1))) >> log2wd) + off : v + off;
      dst[r * ds + c] = (uint8_t)cats_avc__clip(v);
    }
}

/* ---- macroblock layer ---- */
/* win holds the arithmetic decoder's offset followed by `have` bits that were read ahead; zeros follow the slice */
typedef struct {
  uint64_t win;
  uint32_t range;
  int have;
  const uint8_t *p;
  size_t next, end;         /* next byte to load, bytes in the slice */
} cats_avc__cab;
#if defined(__GNUC__) || defined(__clang__)
#define CATS_AVC_INLINE static inline __attribute__((always_inline))
#else
#define CATS_AVC_INLINE static inline
#endif
typedef struct {
  cats_avc__br *b;
  const cats_avc__sh *h;
  const cats_avc__pps *pps;
  const cats_avc__sps *sps;
  int qp, slice_id, mbx, mby, mb;
  int cabac, last_dqp;
  cats_avc__cab c;
  uint8_t av[4];            /* neighbouring macroblocks in the slice: left, above left, above, above right */
  uint8_t ctx[1024];
  uint8_t trans[256];       /* next context state; index: state * 2 + (1 when the bin was the less probable one) */
  int16_t cf[24][16];       /* scaled coefficients in raster order, all zero between macroblocks: 16 luma (or 4 of 64), 8 chroma */
  int dc16[16], cdc[2][4];
  int iw[32][32];           /* implicit bi-pred weight w1 for (ref0, ref1) */
  int dsf[32];              /* temporal direct DistScaleFactor per list-0 index */
  int ls4[6][6][16], ls8[2][6][64];
} cats_avc__sl;

/* ---- CABAC engine (9.3.1.2, 9.3.3.2) ---- */
CATS_AVC_INLINE void cats_avc__cab_fill(cats_avc__cab *c)
{
  uint32_t v = 0;
  if (c->next + 4 <= c->end) {
    const uint8_t *p = c->p + c->next;
    v = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
  } else for (size_t i = 0; i < 4; i++) v = v << 8 | (c->next + i < c->end ? c->p[c->next + i] : 0u);
  c->win = c->win << 32 | v;
  c->next += 4;
  c->have += 32;
}
static inline void cats_avc__cab_start(cats_avc__sl *s)
{
  s->c.range = 510;
  s->c.p = s->b->p;
  s->c.next = s->b->pos >> 3;                     /* byte aligned here */
  s->c.end = (s->b->bits + 7) >> 3;
  s->c.win = 0;
  s->c.have = -9;
  cats_avc__cab_fill(&s->c);
}
/* position after the bits the arithmetic decoder has consumed */
static inline void cats_avc__cab_sync(cats_avc__sl *s)
{
  s->b->pos = s->c.next * 8 - (size_t)s->c.have;
  if (s->b->pos > s->b->bits) s->b->bad = 1;
}
/* H.264 Tables 9-13..9-33: (m,n) for cabac_init_idc 1 and 2 (P/B slices), ctxIdx 11..275 followed by
 * 399..435. The remaining contexts are identical to idc 0. */
static const int8_t cats_avc__cabac_pb12[2][302][2] = {
  {
    {22,25}, {34,0}, {16,0}, {-2,9}, {4,41}, {-29,118}, {2,65}, {-6,71},
    {-13,79}, {5,52}, {9,50}, {-3,70}, {10,54}, {26,34}, {19,22}, {40,0},
    {57,2}, {41,36}, {26,69}, {-45,127}, {-15,101}, {-4,76}, {-6,71}, {-13,79},
    {5,52}, {6,69}, {-13,90}, {0,52}, {8,43}, {-2,69}, {-5,82}, {-10,96},
    {2,59}, {2,75}, {-3,87}, {-3,100}, {1,56}, {-3,74}, {-6,85}, {0,59},
    {-3,81}, {-7,86}, {-5,95}, {-1,66}, {-1,77}, {1,70}, {-2,86}, {-5,72},
    {0,61}, {0,41}, {0,63}, {0,63}, {0,63}, {-9,83}, {4,86}, {0,97},
    {-7,72}, {13,41}, {3,62}, {13,15}, {7,51}, {2,80}, {-39,127}, {-18,91},
    {-17,96}, {-26,81}, {-35,98}, {-24,102}, {-23,97}, {-27,119}, {-24,99}, {-21,110},
    {-18,102}, {-36,127}, {0,80}, {-5,89}, {-7,94}, {-4,92}, {0,39}, {0,65},
    {-15,84}, {-35,127}, {-2,73}, {-12,104}, {-9,91}, {-31,127}, {3,55}, {7,56},
    {7,55}, {8,61}, {-3,53}, {0,68}, {-7,74}, {-9,88}, {-13,103}, {-13,91},
    {-9,89}, {-14,92}, {-8,76}, {-12,87}, {-23,110}, {-24,105}, {-10,78}, {-20,112},
    {-17,99}, {-78,127}, {-70,127}, {-50,127}, {-46,127}, {-4,66}, {-5,78}, {-4,71},
    {-8,72}, {2,59}, {-1,55}, {-7,70}, {-6,75}, {-8,89}, {-34,119}, {-3,75},
    {32,20}, {30,22}, {-44,127}, {0,54}, {-5,61}, {0,58}, {-1,60}, {-3,61},
    {-8,67}, {-25,84}, {-14,74}, {-5,65}, {5,52}, {2,57}, {0,61}, {-9,69},
    {-11,70}, {18,55}, {-4,71}, {0,58}, {7,61}, {9,41}, {18,25}, {9,32},
    {5,43}, {9,47}, {0,44}, {0,51}, {2,46}, {19,38}, {-4,66}, {15,38},
    {12,42}, {9,34}, {0,89}, {4,45}, {10,28}, {10,31}, {33,-11}, {52,-43},
    {18,15}, {28,0}, {35,-22}, {38,-25}, {34,0}, {39,-18}, {32,-12}, {102,-94},
    {0,0}, {56,-15}, {33,-4}, {29,10}, {37,-5}, {51,-29}, {39,-9}, {52,-34},
    {69,-58}, {67,-63}, {44,-5}, {32,7}, {55,-29}, {32,1}, {0,0}, {27,36},
    {33,-25}, {34,-30}, {36,-28}, {38,-28}, {38,-27}, {34,-18}, {35,-16}, {34,-14},
    {32,-8}, {37,-6}, {35,0}, {30,10}, {28,18}, {26,25}, {29,41}, {0,75},
    {2,72}, {8,77}, {14,35}, {18,31}, {17,35}, {21,30}, {17,45}, {20,42},
    {18,45}, {27,26}, {16,54}, {7,66}, {16,56}, {11,73}, {10,67}, {-10,116},
    {-23,112}, {-15,71}, {-7,61}, {0,53}, {-5,66}, {-11,77}, {-9,80}, {-9,84},
    {-10,87}, {-34,127}, {-21,101}, {-3,39}, {-5,53}, {-7,61}, {-11,75}, {-15,77},
    {-17,91}, {-25,107}, {-25,111}, {-28,122}, {-11,76}, {-10,44}, {-10,52}, {-10,57},
    {-9,58}, {-16,72}, {-7,69}, {-4,69}, {-5,74}, {-9,86}, {2,66}, {-9,34},
    {1,32}, {11,31}, {5,52}, {-2,55}, {-2,67}, {0,73}, {-8,89}, {3,52},
    {7,4}, {10,8}, {17,8}, {16,19}, {3,37}, {-1,61}, {-5,73}, {-1,70},
    {-4,78}, {25,32}, {21,49}, {21,54}, {-5,85}, {-6,81}, {-10,77}, {-7,81},
    {-17,80}, {-18,73}, {-4,74}, {-10,83}, {-9,71}, {-9,67}, {-1,61}, {-8,66},
    {-14,66}, {0,59}, {2,59}, {17,-10}, {32,-13}, {42,-9}, {49,-5}, {53,0},
    {64,3}, {68,10}, {66,27}, {47,57}, {-5,71}, {0,24}, {-1,36}, {-2,42},
    {-2,52}, {-9,57}, {-6,63}, {-4,65}, {-4,67}, {-7,82},
  },
  {
    {29,16}, {25,0}, {14,0}, {-10,51}, {-3,62}, {-27,99}, {26,16}, {-4,85},
    {-24,102}, {5,57}, {6,57}, {-17,73}, {14,57}, {20,40}, {20,10}, {29,0},
    {54,0}, {37,42}, {12,97}, {-32,127}, {-22,117}, {-2,74}, {-4,85}, {-24,102},
    {5,57}, {-6,93}, {-14,88}, {-6,44}, {4,55}, {-11,89}, {-15,103}, {-21,116},
    {19,57}, {20,58}, {4,84}, {6,96}, {1,63}, {-5,85}, {-13,106}, {5,63},
    {6,75}, {-3,90}, {-1,101}, {3,55}, {-4,79}, {-2,75}, {-12,97}, {-7,50},
    {1,60}, {0,41}, {0,63}, {0,63}, {0,63}, {-9,83}, {4,86}, {0,97},
    {-7,72}, {13,41}, {3,62}, {7,34}, {-9,88}, {-20,127}, {-36,127}, {-17,91},
    {-14,95}, {-25,84}, {-25,86}, {-12,89}, {-17,91}, {-31,127}, {-14,76}, {-18,103},
    {-13,90}, {-37,127}, {11,80}, {5,76}, {2,84}, {5,78}, {-6,55}, {4,61},
    {-14,83}, {-37,127}, {-5,79}, {-11,104}, {-11,91}, {-30,127}, {0,65}, {-2,79},
    {0,72}, {-4,92}, {-6,56}, {3,68}, {-8,71}, {-13,98}, {-4,86}, {-12,88},
    {-5,82}, {-3,72}, {-4,67}, {-8,72}, {-16,89}, {-9,69}, {-1,59}, {5,66},
    {4,57}, {-4,71}, {-2,71}, {2,58}, {-1,74}, {-4,44}, {-1,69}, {0,62},
    {-7,51}, {-4,47}, {-6,42}, {-3,41}, {-6,53}, {8,76}, {-9,78}, {-11,83},
    {9,52}, {0,67}, {-5,90}, {1,67}, {-15,72}, {-5,75}, {-8,80}, {-21,83},
    {-21,64}, {-13,31}, {-25,64}, {-29,94}, {9,75}, {17,63}, {-8,74}, {-5,35},
    {-2,27}, {13,91}, {3,65}, {-7,69}, {8,77}, {-10,66}, {3,62}, {-3,68},
    {-20,81}, {0,30}, {1,7}, {-3,23}, {-21,74}, {16,66}, {-23,124}, {17,37},
    {44,-18}, {50,-34}, {-22,127}, {4,39}, {0,42}, {7,34}, {11,29}, {8,31},
    {6,37}, {7,42}, {3,40}, {8,33}, {13,43}, {13,36}, {4,47}, {3,55},
    {2,58}, {6,60}, {8,44}, {11,44}, {14,42}, {7,48}, {4,56}, {4,52},
    {13,37}, {9,49}, {19,58}, {10,48}, {12,45}, {0,69}, {20,33}, {8,63},
    {35,-18}, {33,-25}, {28,-3}, {24,10}, {27,0}, {34,-14}, {52,-44}, {39,-24},
    {19,17}, {31,25}, {36,29}, {24,33}, {34,15}, {30,20}, {22,73}, {20,34},
    {19,31}, {27,44}, {19,16}, {15,36}, {15,36}, {21,28}, {25,21}, {30,20},
    {31,12}, {27,16}, {24,42}, {0,93}, {14,56}, {15,57}, {26,38}, {-24,127},
    {-24,115}, {-22,82}, {-9,62}, {0,53}, {0,59}, {-14,85}, {-13,89}, {-13,94},
    {-11,92}, {-29,127}, {-21,100}, {-14,57}, {-12,67}, {-11,71}, {-10,77}, {-21,85},
    {-16,88}, {-23,104}, {-15,98}, {-37,127}, {-10,82}, {-8,48}, {-8,61}, {-8,66},
    {-7,70}, {-14,75}, {-10,79}, {-9,83}, {-12,92}, {-18,108}, {-4,79}, {-22,69},
    {-16,75}, {-2,58}, {1,58}, {-13,78}, {-9,83}, {-4,81}, {-13,99}, {-13,81},
    {-6,38}, {-13,62}, {-6,58}, {-2,59}, {-16,73}, {-10,76}, {-13,86}, {-9,83},
    {-10,87}, {21,33}, {19,50}, {17,61}, {-3,78}, {-8,74}, {-9,72}, {-10,72},
    {-18,75}, {-12,71}, {-11,63}, {-5,70}, {-17,75}, {-14,72}, {-16,67}, {-8,53},
    {-14,59}, {-9,52}, {-11,68}, {9,-2}, {30,-10}, {31,-4}, {33,-1}, {33,7},
    {31,12}, {37,23}, {31,38}, {20,64}, {-9,71}, {-7,37}, {-8,44}, {-11,49},
    {-10,56}, {-12,59}, {-8,63}, {-9,67}, {-6,68}, {-10,79},
  },
};
static inline void cats_avc__cab_init_ctx(cats_avc__sl *s, int inter, int qp, unsigned idc)
{
  cats_h264__cab1478 t;
  memset(&t, 0, sizeof t);
  qp = qp < 0 ? 0 : qp > 51 ? 51 : qp;
  cats_h264__cabinit1478(&t, (unsigned)inter, (unsigned)qp);
  cats_h264__tx8init1499(&t, (unsigned)inter, (unsigned)qp);
  if (inter && (idc == 1 || idc == 2)) {
    for (unsigned k = 0; k < 302; k++) {
      unsigned ix = k < 265 ? 11 + k : 399 + (k - 265);
      const int8_t *v = cats_avc__cabac_pb12[idc - 1][k];
      int n = (v[0] * qp >> 4) + v[1]; /* v[0]*qp is exact; qp >= 0 so the shift floors */
      n = n < 1 ? 1 : n > 126 ? 126 : n;
      t.ctx[ix] = (uint8_t)(n < 64 ? 2 * (63 - n) : 2 * (n - 64) + 1);
    }
  }
  memcpy(s->ctx, t.ctx, sizeof s->ctx);
  for (unsigned i = 0; i < 128; i++) {
    unsigned st = i >> 1, mps = i & 1u;
    s->trans[i * 2 + 1] = (uint8_t)(cats_h264__cabac1478_next_lps[st] * 2 + (st ? mps : mps ^ 1u));
    s->trans[i * 2] = (uint8_t)((st < 62 ? st + 1 : st) * 2 + mps);
  }
}
static inline int cats_avc__lz9(unsigned v)       /* shifts that bring a 1..511 value to 256..511 */
{
#if defined(__GNUC__) || defined(__clang__)
  return __builtin_clz(v) - 23;
#else
  int n = 0;
  while (v < 256) { v <<= 1; n++; }
  return n;
#endif
}
CATS_AVC_INLINE unsigned cats_avc__bin(cats_avc__cab *c, uint8_t *ctx, const uint8_t *trans)
{
  const unsigned st = *ctx;
  const uint32_t lps = cats_h264__cabac1478_lps[st >> 1][(c->range >> 6) & 3u], mps = c->range - lps;
  const uint64_t lim = (uint64_t)mps << c->have, less = c->win >= lim, mask = 0 - less;   /* no branch: the outcome is close to random */
  const uint32_t r = mps ^ ((mps ^ lps) & (uint32_t)mask);
  const int sh = cats_avc__lz9(r);
  c->win -= lim & mask;
  c->range = r << sh;
  *ctx = trans[st * 2 + less];
  if ((c->have -= sh) < 0) cats_avc__cab_fill(c);
  return (st ^ (unsigned)less) & 1u;
}
CATS_AVC_INLINE unsigned cats_avc__bin_byp(cats_avc__cab *c)
{
  if (--c->have < 0) cats_avc__cab_fill(c);
  const uint64_t lim = (uint64_t)c->range << c->have, mask = 0 - (uint64_t)(c->win >= lim);
  c->win -= lim & mask;
  return (unsigned)mask & 1u;
}
static inline unsigned cats_avc__cab_dec(cats_avc__sl *s, int ix) { return cats_avc__bin(&s->c, s->ctx + ix, s->trans); }
static inline unsigned cats_avc__cab_byp(cats_avc__sl *s) { return cats_avc__bin_byp(&s->c); }
static inline unsigned cats_avc__cab_term(cats_avc__sl *s)
{
  s->c.range -= 2;
  if (s->c.win >= (uint64_t)s->c.range << s->c.have) return 1;
  if (s->c.range < 256) {
    s->c.range <<= 1;
    if (--s->c.have < 0) cats_avc__cab_fill(&s->c);
  }
  return 0;
}
static inline unsigned cats_avc__cab_egk(cats_avc__sl *s, unsigned k)
{
  unsigned v = 0;
  while (cats_avc__cab_byp(s)) {
    v += 1u << k;
    if (++k > 24) { s->b->bad = 1; return 0; }
  }
  while (k--) v += cats_avc__cab_byp(s) << k;
  return v;
}

typedef struct { int avail, ref, mv[2]; } cats_avc__nb;

static inline int cats_avc__mb_avail(const cats_avc *d, const cats_avc__sl *s, int dx, int dy)   /* (-1, 0), (-1..1, -1) */
{
  (void)d;
  return s->av[dy ? 2 + dx : 0];
}
static inline void cats_avc__set_mb(const cats_avc *d, cats_avc__sl *s, int mb)
{
  const int w = (int)d->mb_w, x = mb % w, y = mb / w, *sl = d->mb_slice + mb;
  s->mb = mb; s->mbx = x; s->mby = y;
  s->av[0] = x && sl[-1] == s->slice_id;
  s->av[1] = x && y && sl[-w - 1] == s->slice_id;
  s->av[2] = y && sl[-w] == s->slice_id;
  s->av[3] = y && x + 1 < w && sl[-w + 1] == s->slice_id;
}
static inline int cats_avc__intra_avail(const cats_avc *d, const cats_avc__sl *s, int dx, int dy)
{
  if (!cats_avc__mb_avail(d, s, dx, dy)) return 0;
  if (s->pps->constrained_intra && !d->mb_kind[(s->mby + dy) * d->mb_w + s->mbx + dx]) return 0;
  return 1;
}

static inline void cats_avc__get_nb(const cats_avc *d, const cats_avc__sl *s, int l, int bx, int by, unsigned done, cats_avc__nb *o)
{
  o->avail = 0; o->ref = -1; o->mv[0] = o->mv[1] = 0;
  int mb = s->mb;
  if (bx >= 0 && bx < 4 && by >= 0 && by < 4) {
    if (!((done >> (by * 4 + bx)) & 1)) return;
    o->avail = 1;
    o->ref = d->mb_ref[l][mb * 4 + (by >> 1) * 2 + (bx >> 1)];
    if (o->ref >= 0) {
      o->mv[0] = d->mb_mv[l][(mb * 16 + by * 4 + bx) * 2];
      o->mv[1] = d->mb_mv[l][(mb * 16 + by * 4 + bx) * 2 + 1];
    }
    return;
  }
  if (by > 3 || (by >= 0 && bx > 3)) return;
  int dx = bx < 0 ? -1 : bx > 3 ? 1 : 0, dy = by < 0 ? -1 : 0;
  if (!cats_avc__mb_avail(d, s, dx, dy)) return;
  int n = mb + dy * (int)d->mb_w + dx;
  o->avail = 1;
  if (!d->mb_kind[n]) {
    int lx = (bx + 4) & 3, ly = (by + 4) & 3;
    o->ref = d->mb_ref[l][n * 4 + (ly >> 1) * 2 + (lx >> 1)];
    if (o->ref >= 0) {
      o->mv[0] = d->mb_mv[l][(n * 16 + ly * 4 + lx) * 2];
      o->mv[1] = d->mb_mv[l][(n * 16 + ly * 4 + lx) * 2 + 1];
    }
  }
}

static inline int cats_avc__med(int a, int b, int c)
{
  int mx = a > b ? a : b, mn = a < b ? a : b;
  return c > mx ? mx : c < mn ? mn : c;
}

/* shape: 0 median, 1 16x8 top, 2 16x8 bottom, 3 8x16 left, 4 8x16 right */
static inline void cats_avc__mvp(const cats_avc *d, const cats_avc__sl *s, int l, int bx, int by, int w, int ref, int shape, unsigned done, int *mvp)
{
  cats_avc__nb A, B, C;
  cats_avc__get_nb(d, s, l, bx - 1, by, done, &A);
  cats_avc__get_nb(d, s, l, bx, by - 1, done, &B);
  cats_avc__get_nb(d, s, l, bx + w, by - 1, done, &C);
  if (!C.avail) cats_avc__get_nb(d, s, l, bx - 1, by - 1, done, &C);
  const cats_avc__nb *pick = NULL;
  if (shape == 1 && B.ref == ref) pick = &B;
  else if (shape == 2 && A.ref == ref) pick = &A;
  else if (shape == 3 && A.ref == ref) pick = &A;
  else if (shape == 4 && C.ref == ref) pick = &C;
  if (pick) { mvp[0] = pick->mv[0]; mvp[1] = pick->mv[1]; return; }
  if (!B.avail && !C.avail && A.avail) { B = A; C = A; }
  int ma = A.ref == ref, mbq = B.ref == ref, mc = C.ref == ref;
  if (ma + mbq + mc == 1) {
    const cats_avc__nb *p = ma ? &A : mbq ? &B : &C;
    mvp[0] = p->mv[0]; mvp[1] = p->mv[1];
    return;
  }
  mvp[0] = cats_avc__med(A.mv[0], B.mv[0], C.mv[0]);
  mvp[1] = cats_avc__med(A.mv[1], B.mv[1], C.mv[1]);
}

static inline void cats_avc__set_mv(cats_avc *d, int l, int mb, int bx, int by, int w, int h, const int *mv)
{
  int16_t pr[2] = {(int16_t)mv[0], (int16_t)mv[1]};
  uint32_t pk;
  memcpy(&pk, pr, 4);
  for (int y = by; y < by + h; y++) {
    int16_t *o = d->mb_mv[l] + (size_t)(mb * 16 + y * 4 + bx) * 2;
    for (int x = 0; x < w; x++) memcpy(o + 2 * x, &pk, 4);
  }
}
static inline void cats_avc__set_ref(cats_avc *d, const cats_avc__sl *s, int l, int mb, int bx, int by, int w, int h, int ref)
{
  int id = ref >= 0 && ref < (int)d->nrefs[l] && d->refs[l][ref] ? d->refs[l][ref]->id : 0;
  (void)s;
  for (int y = by >> 1; y <= (by + h - 1) >> 1; y++)
    for (int x = bx >> 1; x <= (bx + w - 1) >> 1; x++) {
      d->mb_ref[l][mb * 4 + y * 2 + x] = (int8_t)ref;
      d->mb_refpic[l][mb * 4 + y * 2 + x] = id;
    }
}
static inline void cats_avc__set_mvd(cats_avc *d, int l, int mb, int bx, int by, int w, int h, int ax, int ay)
{
  if (ax > 255) ax = 255;
  if (ay > 255) ay = 255;
  for (int y = by; y < by + h; y++)
    for (int x = bx; x < bx + w; x++) {
      d->mb_mvd[l][(mb * 16 + y * 4 + x) * 2] = (uint8_t)ax;
      d->mb_mvd[l][(mb * 16 + y * 4 + x) * 2 + 1] = (uint8_t)ay;
    }
}

/* ---- direct prediction (8.4.1.2) ---- */
typedef struct {
  int ready, zero;
  int ref[2], mv[2][2];
} cats_avc__sdirect;

static inline int cats_avc__minpos(int a, int b) { return (a >= 0 && b >= 0) ? (a < b ? a : b) : (a > b ? a : b); }

static inline void cats_avc__direct_prep(const cats_avc *d, const cats_avc__sl *s, cats_avc__sdirect *sd)
{
  sd->ready = 1;
  if (!s->h->direct_spatial) return;
  for (int l = 0; l < 2; l++) {
    cats_avc__nb A, B, C;
    cats_avc__get_nb(d, s, l, -1, 0, 0, &A);
    cats_avc__get_nb(d, s, l, 0, -1, 0, &B);
    cats_avc__get_nb(d, s, l, 4, -1, 0, &C);
    if (!C.avail) cats_avc__get_nb(d, s, l, -1, -1, 0, &C);
    sd->ref[l] = cats_avc__minpos(A.ref, cats_avc__minpos(B.ref, C.ref));
  }
  sd->zero = 0;
  if (sd->ref[0] < 0 && sd->ref[1] < 0) {
    sd->ref[0] = sd->ref[1] = 0;
    sd->zero = 1;
    sd->mv[0][0] = sd->mv[0][1] = sd->mv[1][0] = sd->mv[1][1] = 0;
    return;
  }
  for (int l = 0; l < 2; l++) {
    sd->mv[l][0] = sd->mv[l][1] = 0;
    if (sd->ref[l] >= 0) cats_avc__mvp(d, s, l, 0, 0, 4, sd->ref[l], 0, 0, sd->mv[l]);
  }
}

/* Derives refs and motion for one 8x8 block of the current macroblock. */
static inline int cats_avc__direct_block(cats_avc *d, cats_avc__sl *s, const cats_avc__sdirect *sd, int b8)
{
  const int mb = s->mb, x8 = (b8 & 1) * 2, y8 = (b8 >> 1) * 2;
  const cats_avc__pic *col = d->nrefs[1] ? d->refs[1][0] : NULL;
  if (!col || !col->kind) return CATS_ERR_DECODE;
  const int infer = d->as->direct_8x8;
  const int size = infer ? 2 : 1;
  for (int k = 0; k < (infer ? 1 : 4); k++) {
    int bx = x8 + (k & 1), by = y8 + (k >> 1);
    int cx = infer ? (b8 & 1) * 3 : bx, cy = infer ? (b8 >> 1) * 3 : by;
    int cb8 = (cy >> 1) * 2 + (cx >> 1);
    int col_intra = col->kind[mb] != 0;
    int cref = -1, cmv[2] = {0, 0}, cpic = 0;
    if (!col_intra) {
      int cl = col->ref[0][mb * 4 + cb8] >= 0 ? 0 : 1;
      cref = col->ref[cl][mb * 4 + cb8];
      cpic = col->refpic[cl][mb * 4 + cb8];
      if (cref >= 0) { cmv[0] = col->mv[cl][(mb * 16 + cy * 4 + cx) * 2]; cmv[1] = col->mv[cl][(mb * 16 + cy * 4 + cx) * 2 + 1]; }
    }
    int ref[2], mv[2][2];
    if (s->h->direct_spatial) {
      int colzero = !col->is_long && cref == 0 && cmv[0] >= -1 && cmv[0] <= 1 && cmv[1] >= -1 && cmv[1] <= 1;
      for (int l = 0; l < 2; l++) {
        ref[l] = sd->ref[l];
        mv[l][0] = sd->mv[l][0]; mv[l][1] = sd->mv[l][1];
        if (ref[l] < 0) mv[l][0] = mv[l][1] = 0;
        else if (ref[l] == 0 && colzero) mv[l][0] = mv[l][1] = 0;
      }
    } else {
      int r0 = 0;
      if (cref >= 0) {
        r0 = -1;
        for (int i = 0; i < d->nrefs[0]; i++) if (d->refs[0][i] && d->refs[0][i]->id == cpic) { r0 = i; break; }
        if (r0 < 0) return CATS_ERR_DECODE;
      } else { cmv[0] = cmv[1] = 0; }
      ref[0] = r0; ref[1] = 0;
      const cats_avc__pic *p0 = d->refs[0][r0], *p1 = col;
      int64_t tb = d->cur->poc - p0->poc, td = p1->poc - p0->poc;
      tb = tb < -128 ? -128 : tb > 127 ? 127 : tb;
      td = td < -128 ? -128 : td > 127 ? 127 : td;
      if (p0->is_long || td == 0) {
        mv[0][0] = cmv[0]; mv[0][1] = cmv[1]; mv[1][0] = mv[1][1] = 0;
      } else {
        int64_t tx = (16384 + (td < 0 ? -td : td) / 2) / td;
        int64_t f = (tb * tx + 32) >> 6;
        f = f < -1024 ? -1024 : f > 1023 ? 1023 : f;
        for (int c = 0; c < 2; c++) {
          mv[0][c] = (int)((f * cmv[c] + 128) >> 8);
          mv[1][c] = mv[0][c] - cmv[c];
        }
      }
    }
    for (int l = 0; l < 2; l++) {
      cats_avc__set_ref(d, s, l, mb, bx, by, size, size, ref[l]);
      cats_avc__set_mv(d, l, mb, bx, by, size, size, ref[l] >= 0 ? mv[l] : (int[2]){0, 0});
    }
  }
  return CATS_OK;
}

typedef struct { int x, y, w, h; } cats_avc__part;

/* Implicit weights (8.4.2.3): w1 for the pair, w0 = 64 - w1; returns 32 for the default. */
static inline int cats_avc__implicit_w1(const cats_avc *d, int r0, int r1)
{
  const cats_avc__pic *p0 = d->refs[0][r0], *p1 = d->refs[1][r1];
  if (!p0 || !p1 || p0->is_long || p1->is_long) return 32;
  int64_t tb = d->cur->poc - p0->poc, td = p1->poc - p0->poc;
  if (td == 0) return 32;
  tb = tb < -128 ? -128 : tb > 127 ? 127 : tb;
  td = td < -128 ? -128 : td > 127 ? 127 : td;
  int64_t tx = (16384 + (td < 0 ? -td : td) / 2) / td;
  int64_t f = (tb * tx + 32) >> 6;
  f = f < -1024 ? -1024 : f > 1023 ? 1023 : f;
  int w = (int)(f >> 2);
  return (w < -64 || w > 128) ? 32 : w;
}

static inline void cats_avc__avg_block(uint8_t *dst, const uint8_t *a, const uint8_t *b, int ss, int ds, int w, int h,
                                       int mode, int logwd, int w0, int w1, int o)
{
  if (mode == 0) {
    /* plain rounded average of two 8-bit samples: always in range, no clip */
    for (int r = 0; r < h; r++) {
      const uint8_t *pa = a + r * ss, *pb = b + r * ss;
      uint8_t *pd = dst + r * ds;
      int c = 0;
#ifdef CATS_AVC_SIMD
      if (w == 16) { _mm_storeu_si128((__m128i *)pd, _mm_avg_epu8(_mm_loadu_si128((const __m128i *)pa), _mm_loadu_si128((const __m128i *)pb))); continue; }
#endif
      /* 8 bytes at a time: (x+y+1)>>1 == (x|y) - (((x^y)>>1) & 0x7f..) per byte */
      for (; c + 8 <= w; c += 8) {
        uint64_t x, y;
        memcpy(&x, pa + c, 8); memcpy(&y, pb + c, 8);
        uint64_t v = (x | y) - (((x ^ y) >> 1) & 0x7f7f7f7f7f7f7f7fULL);
        memcpy(pd + c, &v, 8);
      }
      for (; c < w; c++) pd[c] = (uint8_t)((pa[c] + pb[c] + 1) >> 1);
    }
    return;
  }
  for (int r = 0; r < h; r++) {
    int c = 0;
#ifdef CATS_AVC_SIMD
    if (w0 >= -32768 && w0 <= 32767 && w1 >= -32768 && w1 <= 32767) {
      const __m128i k = _mm_set1_epi32((int)(((unsigned)(uint16_t)w1 << 16) | (uint16_t)w0)), rnd = _mm_set1_epi32(1 << logwd), off = _mm_set1_epi32(o), z = _mm_setzero_si128();
      for (; c + 8 <= w; c += 8) {
        __m128i A = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)(a + r * ss + c)), z), B = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)(b + r * ss + c)), z);
        __m128i lo = _mm_add_epi32(_mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi16(A, B), k), rnd), logwd + 1), off);
        __m128i hi = _mm_add_epi32(_mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpackhi_epi16(A, B), k), rnd), logwd + 1), off);
        _mm_storel_epi64((__m128i *)(dst + r * ds + c), _mm_packus_epi16(_mm_packs_epi32(lo, hi), z));
      }
      for (; c + 4 <= w; c += 4) {
        int ta, tb;
        memcpy(&ta, a + r * ss + c, 4); memcpy(&tb, b + r * ss + c, 4);
        __m128i A = _mm_unpacklo_epi8(_mm_cvtsi32_si128(ta), z), B = _mm_unpacklo_epi8(_mm_cvtsi32_si128(tb), z);
        __m128i lo = _mm_add_epi32(_mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi16(A, B), k), rnd), logwd + 1), off);
        int t = _mm_cvtsi128_si32(_mm_packus_epi16(_mm_packs_epi32(lo, lo), z));
        memcpy(dst + r * ds + c, &t, 4);
      }
    }
#endif
    for (; c < w; c++) {
      int p0 = a[r * ss + c], p1 = b[r * ss + c];
      int v = ((p0 * w0 + p1 * w1 + (1 << logwd)) >> (logwd + 1)) + o;
      dst[r * ds + c] = (uint8_t)cats_avc__clip(v);
    }
  }
}

static inline int cats_avc__inter_pred(cats_avc *d, cats_avc__sl *s, const cats_avc__part *parts, int np, uint8_t *yp, uint8_t *const cp[2])
{
  const cats_avc__sh *h = s->h;
  int W = (int)d->mb_w * 16, H = (int)d->mb_h * 16, ys = W, cs = W / 2;
  int explicit_w = (s->pps->weighted_pred && h->type == 0) || (s->pps->weighted_bipred == 1 && h->type == 1);
  int implicit = h->type == 1 && s->pps->weighted_bipred == 2;
  for (int i = 0; i < np; i++) {
    const cats_avc__part *p = &parts[i];
    int b8 = (p->y >> 1) * 2 + (p->x >> 1);
    int r[2] = {d->mb_ref[0][s->mb * 4 + b8], d->mb_ref[1][s->mb * 4 + b8]};
    int px = s->mbx * 16 + p->x * 4, py = s->mby * 16 + p->y * 4;
    uint8_t *ydst = yp + p->y * 4 * ys + p->x * 4;
    uint8_t *cdst[2] = {cp[0] + p->y * 2 * cs + p->x * 2, cp[1] + p->y * 2 * cs + p->x * 2};
    uint8_t tmpy[2][16 * 16], tmpc[2][2][8 * 8];
    int used = 0, which[2];
    for (int l = 0; l < 2; l++) {
      if (r[l] < 0) continue;
      if (r[l] >= d->nrefs[l] || !d->refs[l][r[l]] || !d->refs[l][r[l]]->buf) return CATS_ERR_DECODE;
      which[used++] = l;
    }
    if (!used) return CATS_ERR_DECODE;
    for (int u = 0; u < used; u++) {
      int l = which[u];
      const cats_avc__pic *ref = d->refs[l][r[l]];
      int mvx = d->mb_mv[l][(s->mb * 16 + p->y * 4 + p->x) * 2], mvy = d->mb_mv[l][(s->mb * 16 + p->y * 4 + p->x) * 2 + 1];
      if (used == 1) {   /* single reference: predict straight into the picture (refs never alias the current picture) */
        cats_avc__mc_luma(ref->p[0], ref->stride[0], W, H, px, py, mvx, mvy, p->w * 4, p->h * 4, ydst, ys);
        for (int c = 0; c < 2; c++)
          cats_avc__mc_chroma(ref->p[1 + c], ref->stride[1], W / 2, H / 2, px / 2, py / 2, mvx, mvy, p->w * 2, p->h * 2, cdst[c], cs);
        continue;
      }
      cats_avc__mc_luma(ref->p[0], ref->stride[0], W, H, px, py, mvx, mvy, p->w * 4, p->h * 4, tmpy[u], 16);
      for (int c = 0; c < 2; c++)
        cats_avc__mc_chroma(ref->p[1 + c], ref->stride[1], W / 2, H / 2, px / 2, py / 2, mvx, mvy, p->w * 2, p->h * 2, tmpc[u][c], 8);
    }
    int pw = p->w * 4, ph = p->h * 4;
    if (used == 1) {
      int l = which[0];
      if (explicit_w && (h->wl_flag[l][r[l]] || h->wc_flag[l][r[l]])) {
        cats_avc__weight(ydst, ys, pw, ph, (int)h->luma_log2, h->wl[l][r[l]][0], h->wl[l][r[l]][1]);
        for (int c = 0; c < 2; c++)
          cats_avc__weight(cdst[c], cs, pw / 2, ph / 2, (int)h->chroma_log2, h->wc[l][r[l]][c][0], h->wc[l][r[l]][c][1]);
      }
    } else {
      if (explicit_w) {
        int l0 = r[0], l1 = r[1];
        cats_avc__avg_block(ydst, tmpy[0], tmpy[1], 16, ys, pw, ph, 1, (int)h->luma_log2, h->wl[0][l0][0], h->wl[1][l1][0],
                            (h->wl[0][l0][1] + h->wl[1][l1][1] + 1) >> 1);
        for (int c = 0; c < 2; c++)
          cats_avc__avg_block(cdst[c], tmpc[0][c], tmpc[1][c], 8, cs, pw / 2, ph / 2, 1, (int)h->chroma_log2, h->wc[0][l0][c][0],
                              h->wc[1][l1][c][0], (h->wc[0][l0][c][1] + h->wc[1][l1][c][1] + 1) >> 1);
      } else if (implicit) {
        int w1 = cats_avc__implicit_w1(d, r[0], r[1]);
        int m = w1 == 32 ? 0 : 1;
        cats_avc__avg_block(ydst, tmpy[0], tmpy[1], 16, ys, pw, ph, m, 5, 64 - w1, w1, 0);
        for (int c = 0; c < 2; c++) cats_avc__avg_block(cdst[c], tmpc[0][c], tmpc[1][c], 8, cs, pw / 2, ph / 2, m, 5, 64 - w1, w1, 0);
      } else {
        cats_avc__avg_block(ydst, tmpy[0], tmpy[1], 16, ys, pw, ph, 0, 0, 0, 0, 0);
        for (int c = 0; c < 2; c++) cats_avc__avg_block(cdst[c], tmpc[0][c], tmpc[1][c], 8, cs, pw / 2, ph / 2, 0, 0, 0, 0, 0);
      }
    }
  }
  return CATS_OK;
}

static inline int cats_avc__nc(const cats_avc *d, const cats_avc__sl *s, int comp, int bx, int by)
{
  int wd = comp ? 2 : 4, base = comp ? 16 + (comp - 1) * 4 : 0, nA = -1, nB = -1;
  const uint8_t *cur = d->mb_nz + (size_t)s->mb * 24;
  if (bx > 0) nA = cur[base + by * wd + bx - 1];
  else if (cats_avc__mb_avail(d, s, -1, 0)) nA = d->mb_nz[(size_t)(s->mb - 1) * 24 + base + by * wd + wd - 1];
  if (by > 0) nB = cur[base + (by - 1) * wd + bx];
  else if (cats_avc__mb_avail(d, s, 0, -1)) nB = d->mb_nz[(size_t)(s->mb - d->mb_w) * 24 + base + (wd - 1) * wd + bx];
  if (nA >= 0 && nB >= 0) return (nA + nB + 1) >> 1;
  return nA >= 0 ? nA : nB >= 0 ? nB : 0;
}

static const uint8_t cats_avc__blkx[16] = {0, 1, 0, 1, 2, 3, 2, 3, 0, 1, 0, 1, 2, 3, 2, 3};
static const uint8_t cats_avc__blky[16] = {0, 0, 1, 1, 0, 0, 1, 1, 2, 2, 3, 3, 2, 2, 3, 3};

/* ---- CABAC residual block (9.3.2.x, 9.3.3.1.3): levels in scan order ---- */
static inline int cats_avc__cab_cbf_ctx(const cats_avc *d, const cats_avc__sl *s, int cat, int comp, int bx, int by, int cur_intra)
{
  int a, b;
  const int mb = s->mb;
  const int aav = cats_avc__mb_avail(d, s, -1, 0), bav = cats_avc__mb_avail(d, s, 0, -1);
  const int ml = mb - 1, mt = mb - (int)d->mb_w;
  if (cat == 0 || cat == 3) {
    int bit = cat == 0 ? 1 : (comp ? 4 : 2);
    a = aav ? ((d->mb_kind[ml] == 4) || (d->mb_dc[ml] & bit)) : cur_intra;
    b = bav ? ((d->mb_kind[mt] == 4) || (d->mb_dc[mt] & bit)) : cur_intra;
  } else {
    int wd = cat == 4 ? 2 : 4, base = cat == 4 ? 16 + comp * 4 : 0;
    const uint8_t *cur = d->mb_nz + (size_t)mb * 24;
    if (bx > 0) a = cur[base + by * wd + bx - 1] != 0;
    else a = aav ? (d->mb_kind[ml] == 4 || d->mb_nz[(size_t)ml * 24 + base + by * wd + wd - 1] != 0) : cur_intra;
    if (by > 0) b = cur[base + (by - 1) * wd + bx] != 0;
    else b = bav ? (d->mb_kind[mt] == 4 || d->mb_nz[(size_t)mt * 24 + base + (wd - 1) * wd + bx] != 0) : cur_intra;
  }
  return 85 + (cat == 5 ? 0 : cat * 4) + a + 2 * b;
}

static const uint8_t cats_avc__sig8[63] = {0, 1, 2, 3, 4, 5, 5, 4, 4, 3, 3, 4, 4, 4, 5, 5, 4, 4, 4, 4, 3, 3, 6, 7, 7, 7, 8, 9, 10, 9, 8, 7,
                                           7, 6, 11, 12, 13, 11, 6, 7, 8, 9, 14, 10, 9, 8, 6, 11, 12, 13, 11, 6, 9, 14, 10, 9, 11, 12, 13, 11, 14, 10, 12};
static const uint8_t cats_avc__sigoff[5] = {0, 15, 29, 44, 47};
static const uint8_t cats_avc__absoff[5] = {0, 10, 20, 30, 39};

/* Reads one block's coefficients (coded_block_flag already known to be 1). maxn: 4, 15, 16 or 64. DC blocks go to lev in
 * scan order, the others scaled to out in raster order. */
CATS_AVC_INLINE int cats_avc__cab_coefs(cats_avc__sl *s, int cat, int *lev, unsigned maxn, int16_t *out, const int *ls, int sh)
{
  static const uint8_t last8[63] = {0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
                                    3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8};
  const uint8_t *scan = cat == 5 ? cats_avc__zz8 : cats_avc__zz4 + (maxn == 15), *trans = s->trans;
  uint8_t *sig = s->ctx + (cat == 5 ? 402 : 105 + cats_avc__sigoff[cat]), *last = s->ctx + (cat == 5 ? 417 : 166 + cats_avc__sigoff[cat]);
  uint8_t *abs1 = s->ctx + (cat == 5 ? 426 : 227 + cats_avc__absoff[cat]);
  cats_avc__cab c = s->c;                         /* a local copy stays in registers */
  unsigned n = 0, i, eq1 = 1;
  int gt1 = 0;
  uint8_t pos[64];
  for (i = 0; i + 1 < maxn; i++) {
    const unsigned si = cat == 5 ? cats_avc__sig8[i] : cat == 3 && i > 2 ? 2 : i, li = cat == 5 ? last8[i] : si;
    if (cats_avc__bin(&c, sig + si, trans)) {
      pos[n++] = (uint8_t)i;
      if (cats_avc__bin(&c, last + li, trans)) goto levels;
    }
  }
  pos[n++] = (uint8_t)(maxn - 1);
levels:
  for (unsigned k = n; k--;) {
    int a = 1;
    if (!cats_avc__bin(&c, abs1 + (gt1 ? 0 : eq1), trans)) eq1 += eq1 < 4;
    else {
      uint8_t *more = abs1 + 5 + (gt1 > 4 - (cat == 3) ? 4 - (cat == 3) : gt1);
      a = 2;
      while (a < 15 && cats_avc__bin(&c, more, trans)) a++;
      if (a == 15) {
        unsigned e = 0;
        while (cats_avc__bin_byp(&c)) { a += 1 << e; if (++e > 16) { s->c = c; return -1; } }
        while (e--) a += (int)(cats_avc__bin_byp(&c) << e);
      }
      gt1++;
    }
    if (cats_avc__bin_byp(&c)) a = -a;
    if (lev) lev[pos[k]] = a;
    else { const int p = scan[pos[k]]; out[p] = (int16_t)cats_avc__dq(a, ls[p], sh, cat == 5 ? 6 : 4); }
  }
  s->c = c;
  return (int)n;
}
static inline int cats_avc__cab_block(cats_avc__sl *s, int cat, int *lev, unsigned maxn, int16_t *out, const int *ls, int sh)
{
  if (cat == 5) return cats_avc__cab_coefs(s, 5, NULL, 64, out, ls, sh);
  if (lev) return cats_avc__cab_coefs(s, cat, lev, maxn, NULL, NULL, 0);
  return cats_avc__cab_coefs(s, cat, NULL, maxn, out, ls, sh);
}

static inline int cats_avc__parse_residual(cats_avc *d, cats_avc__sl *s, int i16, int cbp, int t8, int cur_intra)
{
  cats_avc__br *b = s->b;
  uint8_t *nz = d->mb_nz + (size_t)s->mb * 24;
  const int *ls4 = s->ls4[cur_intra ? 0 : 3][s->qp % 6], *ls8 = s->ls8[cur_intra ? 0 : 1][s->qp % 6], sh = s->qp / 6;
  unsigned tot;
  memset(nz, 0, 24);
  memset(s->dc16, 0, sizeof s->dc16);
  memset(s->cdc, 0, sizeof s->cdc);
  d->mb_dc[s->mb] = 0;
  if (i16) {
    if (s->cabac) {
      if (cats_avc__cab_dec(s, cats_avc__cab_cbf_ctx(d, s, 0, 0, 0, 0, cur_intra))) {
        d->mb_dc[s->mb] |= 1;
        if (cats_avc__cab_block(s, 0, s->dc16, 16, NULL, NULL, 0) < 0) return CATS_ERR_DECODE;
      }
    } else if (cats_avc__residual(&d->cavlc, b, cats_avc__nc(d, s, 0, 0, 0), 16, &tot, s->dc16, NULL, NULL, 0, NULL, 0, 0)) return CATS_ERR_DECODE;
  }
  for (int i8 = 0; i8 < 4; i8++) {
    if (!(cbp & (1 << i8))) continue;
    if (s->cabac && t8) {
      if (cats_avc__cab_block(s, 5, NULL, 64, s->cf[i8 * 4], ls8, sh) < 0) return CATS_ERR_DECODE;
      int bx = (i8 & 1) * 2, by = (i8 >> 1) * 2;
      nz[by * 4 + bx] = nz[by * 4 + bx + 1] = nz[(by + 1) * 4 + bx] = nz[(by + 1) * 4 + bx + 1] = 1;
      continue;
    }
    for (int i4 = 0; i4 < 4; i4++) {
      int blk = i8 * 4 + i4, bx = cats_avc__blkx[blk], by = cats_avc__blky[blk];
      if (s->cabac) {
        int cat = i16 ? 1 : 2;
        if (cats_avc__cab_dec(s, cats_avc__cab_cbf_ctx(d, s, cat, 0, bx, by, cur_intra))) {
          if (cats_avc__cab_block(s, cat, NULL, i16 ? 15 : 16, s->cf[blk], ls4, sh) < 0) return CATS_ERR_DECODE;
          nz[by * 4 + bx] = 1;
        }
        continue;
      }
      {
        const int nc = cats_avc__nc(d, s, 0, bx, by);
        if (t8 ? cats_avc__residual(&d->cavlc, b, nc, 16, &tot, NULL, s->cf[i8 * 4], cats_avc__zz8 + i4, 4, ls8, sh, 6)
               : cats_avc__residual(&d->cavlc, b, nc, i16 ? 15 : 16, &tot, NULL, s->cf[blk], cats_avc__zz4 + i16, 1, ls4, sh, 4)) return CATS_ERR_DECODE;
      }
      nz[by * 4 + bx] = (uint8_t)tot;
    }
  }
  if (cbp & 0x30) {
    for (int c = 0; c < 2; c++) {
      if (s->cabac) {
        if (cats_avc__cab_dec(s, cats_avc__cab_cbf_ctx(d, s, 3, c, 0, 0, cur_intra))) {
          d->mb_dc[s->mb] |= (uint8_t)(c ? 4 : 2);
          if (cats_avc__cab_block(s, 3, s->cdc[c], 4, NULL, NULL, 0) < 0) return CATS_ERR_DECODE;
        }
      } else if (cats_avc__residual(&d->cavlc, b, -1, 4, &tot, s->cdc[c], NULL, NULL, 0, NULL, 0, 0)) return CATS_ERR_DECODE;
    }
    if (cbp & 0x20) {
      for (int c = 0; c < 2; c++) {
        const int qpc = d->mb_qpc[s->mb * 2 + c], *lc = s->ls4[(cur_intra ? 1 : 4) + c][qpc % 6];
        for (int blk = 0; blk < 4; blk++) {
          int bx = blk & 1, by = blk >> 1;
          if (s->cabac) {
            if (cats_avc__cab_dec(s, cats_avc__cab_cbf_ctx(d, s, 4, c, bx, by, cur_intra))) {
              if (cats_avc__cab_block(s, 4, NULL, 15, s->cf[16 + c * 4 + blk], lc, qpc / 6) < 0) return CATS_ERR_DECODE;
              nz[16 + c * 4 + blk] = 1;
            }
          } else {
            if (cats_avc__residual(&d->cavlc, b, cats_avc__nc(d, s, c + 1, bx, by), 15, &tot, NULL, s->cf[16 + c * 4 + blk], cats_avc__zz4 + 1, 1, lc, qpc / 6, 4)) return CATS_ERR_DECODE;
            nz[16 + c * 4 + blk] = (uint8_t)tot;
          }
        }
      }
    }
  }
  return b->bad ? CATS_ERR_DECODE : CATS_OK;
}
static inline void cats_avc__add_chroma(cats_avc *d, cats_avc__sl *s, int intra, int cbp, uint8_t *const cp[2], int cs)
{
  if (!(cbp & 0x30)) return;
  for (int c = 0; c < 2; c++) {
    const int qpc = d->mb_qpc[s->mb * 2 + c], ls = s->ls4[(intra ? 1 : 4) + c][qpc % 6][0], *dc = s->cdc[c];
    int f[4] = {dc[0] + dc[1] + dc[2] + dc[3], dc[0] - dc[1] + dc[2] - dc[3], dc[0] + dc[1] - dc[2] - dc[3], dc[0] - dc[1] - dc[2] + dc[3]};
    for (int blk = 0; blk < 4; blk++) {
      int16_t *cf = s->cf[16 + c * 4 + blk];
      cf[0] = (int16_t)(((f[blk] * ls) * (1 << (qpc / 6))) >> 5);
      if (cf[0] || d->mb_nz[(size_t)s->mb * 24 + 16 + (size_t)c * 4 + (size_t)blk]) cats_avc__idct4(cf, cp[c] + (blk >> 1) * 4 * cs + (blk & 1) * 4, cs);
    }
  }
}
/* residual of luma block blk (coding order), 8x8 block blk / 4 with the 8x8 transform */
static inline void cats_avc__add_luma4(cats_avc *d, cats_avc__sl *s, int blk, uint8_t *yp, int stride)
{
  const int bx = cats_avc__blkx[blk], by = cats_avc__blky[blk];
  if (s->cf[blk][0] || d->mb_nz[(size_t)s->mb * 24 + (size_t)(by * 4 + bx)]) cats_avc__idct4(s->cf[blk], yp + (ptrdiff_t)by * 4 * stride + bx * 4, stride);
}
static inline void cats_avc__add_luma8(cats_avc *d, cats_avc__sl *s, int i, uint8_t *yp, int stride)
{
  const uint8_t *nz = d->mb_nz + (size_t)s->mb * 24 + (i >> 1) * 8 + (i & 1) * 2;
  if (nz[0] | nz[1] | nz[4] | nz[5]) cats_avc__idct8(s->cf[i * 4], yp + (ptrdiff_t)(i >> 1) * 8 * stride + (i & 1) * 8, stride);
}

static inline void cats_avc__intra_nxn_pred(cats_avc *d, cats_avc__sl *s, uint8_t *yp, int stride, int N, int x0, int y0, int mode,
                                            int aL, int aT, int aTL, int aTR)
{
  int t[17], l[8];
  uint8_t *dst = yp + (size_t)y0 * stride + x0;
  (void)d; (void)s;
  memset(t, 0, sizeof t); memset(l, 0, sizeof l);
  if (aT) {
    for (int i = 0; i < N; i++) t[1 + i] = dst[i - stride];
    if (aTR) for (int i = N; i < 2 * N; i++) t[1 + i] = dst[i - stride];
    else for (int i = N; i < 2 * N; i++) t[1 + i] = t[N];
  }
  if (aL) for (int i = 0; i < N; i++) l[i] = dst[i * stride - 1];
  if (aTL) t[0] = dst[-stride - 1];
  if (N == 8) cats_avc__filter8(t, l, aT, aL, aTL);
  cats_avc__pred_nxn(dst, stride, N, mode, t, l, aT, aL);
}

/* ---- CABAC syntax elements ---- */
static inline int cats_avc__cab_skip(cats_avc *d, cats_avc__sl *s)
{
  int a = cats_avc__mb_avail(d, s, -1, 0) && !(d->mb_flags[s->mb - 1] & 1);
  int b = cats_avc__mb_avail(d, s, 0, -1) && !(d->mb_flags[s->mb - d->mb_w] & 1);
  return (int)cats_avc__cab_dec(s, (s->h->type == 1 ? 24 : 11) + a + b);
}

/* intra mb_type remainder after the first bin; returns 0..25 */
static inline int cats_avc__cab_intra_rest(cats_avc__sl *s, int cl, int cc, int cch2, int cp1, int cp2)
{
  if (cats_avc__cab_term(s)) return 25;
  int luma = (int)cats_avc__cab_dec(s, cl), chroma = 0, pred;
  if (cats_avc__cab_dec(s, cc)) chroma = 1 + (int)cats_avc__cab_dec(s, cch2);
  pred = (int)cats_avc__cab_dec(s, cp1) << 1;
  pred |= (int)cats_avc__cab_dec(s, cp2);
  return 1 + pred + 4 * chroma + 12 * luma;
}

static inline int cats_avc__cab_mbtype_I(cats_avc *d, cats_avc__sl *s)
{
  int a = cats_avc__mb_avail(d, s, -1, 0) && d->mb_kind[s->mb - 1] >= 3;
  int b = cats_avc__mb_avail(d, s, 0, -1) && d->mb_kind[s->mb - d->mb_w] >= 3;
  if (!cats_avc__cab_dec(s, 3 + a + b)) return 0;
  return cats_avc__cab_intra_rest(s, 6, 7, 8, 9, 10);
}

static inline int cats_avc__cab_mbtype_P(cats_avc *d, cats_avc__sl *s)
{
  (void)d;
  if (!cats_avc__cab_dec(s, 14)) {
    if (!cats_avc__cab_dec(s, 15)) return cats_avc__cab_dec(s, 16) ? 3 : 0;
    return cats_avc__cab_dec(s, 17) ? 1 : 2;
  }
  if (!cats_avc__cab_dec(s, 17)) return 5;
  return 5 + cats_avc__cab_intra_rest(s, 18, 19, 19, 20, 20);
}

static inline int cats_avc__cab_mbtype_B(cats_avc *d, cats_avc__sl *s)
{
  int a = cats_avc__mb_avail(d, s, -1, 0) && !(d->mb_flags[s->mb - 1] & 2);
  int b = cats_avc__mb_avail(d, s, 0, -1) && !(d->mb_flags[s->mb - d->mb_w] & 2);
  if (!cats_avc__cab_dec(s, 27 + a + b)) return 0;
  if (!cats_avc__cab_dec(s, 27 + 3)) return 1 + (int)cats_avc__cab_dec(s, 27 + 5);
  int bits = (int)cats_avc__cab_dec(s, 27 + 4) << 3;
  bits |= (int)cats_avc__cab_dec(s, 27 + 5) << 2;
  bits |= (int)cats_avc__cab_dec(s, 27 + 5) << 1;
  bits |= (int)cats_avc__cab_dec(s, 27 + 5);
  if (bits < 8) return bits + 3;
  if (bits == 13) {
    if (!cats_avc__cab_dec(s, 32)) return 23;
    return 23 + cats_avc__cab_intra_rest(s, 33, 34, 34, 35, 35);
  }
  if (bits == 14) return 11;
  if (bits == 15) return 22;
  bits = (bits << 1) | (int)cats_avc__cab_dec(s, 27 + 5);
  return bits - 4;
}

static inline int cats_avc__cab_sub_P(cats_avc__sl *s)
{
  if (cats_avc__cab_dec(s, 21)) return 0;
  if (!cats_avc__cab_dec(s, 22)) return 1;
  return cats_avc__cab_dec(s, 23) ? 2 : 3;
}
static inline int cats_avc__cab_sub_B(cats_avc__sl *s)
{
  if (!cats_avc__cab_dec(s, 36)) return 0;
  if (!cats_avc__cab_dec(s, 37)) return 1 + (int)cats_avc__cab_dec(s, 39);
  int t = 3;
  if (cats_avc__cab_dec(s, 38)) {
    if (cats_avc__cab_dec(s, 39)) return 11 + (int)cats_avc__cab_dec(s, 39);
    t += 4;
  }
  t += 2 * (int)cats_avc__cab_dec(s, 39);
  t += (int)cats_avc__cab_dec(s, 39);
  return t;
}

static inline int cats_avc__ref_gt0(const cats_avc *d, const cats_avc__sl *s, int l, int bx, int by)
{
  int n = s->mb, b8;
  if (bx < 0 || by < 0) {
    int dx = bx < 0 ? -1 : 0, dy = by < 0 ? -1 : 0;
    if (!cats_avc__mb_avail(d, s, dx, dy)) return 0;
    n = s->mb + dy * (int)d->mb_w + dx;
    bx = (bx + 4) & 3; by = (by + 4) & 3;
    if (d->mb_kind[n] || (d->mb_flags[n] & 2)) return 0;
  }
  b8 = (by >> 1) * 2 + (bx >> 1);
  if ((d->mb_direct8[n] >> b8) & 1) return 0;
  return d->mb_ref[l][n * 4 + b8] > 0;
}
static inline int cats_avc__cab_ref(cats_avc *d, cats_avc__sl *s, int l, int bx, int by)
{
  int ctx = 54 + cats_avc__ref_gt0(d, s, l, bx - 1, by) + 2 * cats_avc__ref_gt0(d, s, l, bx, by - 1);
  int v = 0;
  while (cats_avc__cab_dec(s, ctx)) {
    ctx = v ? 54 + 5 : 54 + 4;
    if (++v > 32) { s->b->bad = 1; break; }
  }
  return v;
}

static inline int cats_avc__mvd_abs(const cats_avc *d, const cats_avc__sl *s, int l, int c, int bx, int by)
{
  int n = s->mb;
  if (bx < 0 || by < 0) {
    int dx = bx < 0 ? -1 : 0, dy = by < 0 ? -1 : 0;
    if (!cats_avc__mb_avail(d, s, dx, dy)) return 0;
    n = s->mb + dy * (int)d->mb_w + dx;
    bx = (bx + 4) & 3; by = (by + 4) & 3;
  }
  return d->mb_mvd[l][(n * 16 + by * 4 + bx) * 2 + c];
}
static inline int cats_avc__cab_mvd(cats_avc *d, cats_avc__sl *s, int l, int c, int bx, int by)
{
  int sum = cats_avc__mvd_abs(d, s, l, c, bx - 1, by) + cats_avc__mvd_abs(d, s, l, c, bx, by - 1);
  int base = c ? 47 : 40;
  if (!cats_avc__cab_dec(s, base + (sum < 3 ? 0 : sum > 32 ? 2 : 1))) return 0;
  unsigned v = 1;
  while (v < 9 && cats_avc__cab_dec(s, base + (v <= 3 ? (int)v + 2 : 6))) v++;
  if (v == 9) v += cats_avc__cab_egk(s, 3);
  return cats_avc__cab_byp(s) ? -(int)v : (int)v;
}

static inline int cats_avc__cab_cbp(cats_avc *d, cats_avc__sl *s)
{
  int cbp = 0;
  const int mb = s->mb;
  const int aav = cats_avc__mb_avail(d, s, -1, 0), bav = cats_avc__mb_avail(d, s, 0, -1);
  for (int b8 = 0; b8 < 4; b8++) {
    int a, b;
    if (b8 & 1) a = !((cbp >> (b8 - 1)) & 1);
    else a = aav ? !((d->mb_cbp[mb - 1] >> (b8 + 1)) & 1) : 0;
    if (b8 & 2) b = !((cbp >> (b8 - 2)) & 1);
    else b = bav ? !((d->mb_cbp[mb - d->mb_w] >> (b8 + 2)) & 1) : 0;
    if (cats_avc__cab_dec(s, 73 + a + 2 * b)) cbp |= 1 << b8;
  }
  int a = aav && (d->mb_cbp[mb - 1] >> 4) != 0, b = bav && (d->mb_cbp[mb - d->mb_w] >> 4) != 0;
  if (cats_avc__cab_dec(s, 77 + a + 2 * b)) {
    a = aav && (d->mb_cbp[mb - 1] >> 4) == 2;
    b = bav && (d->mb_cbp[mb - d->mb_w] >> 4) == 2;
    cbp |= (1 + (int)cats_avc__cab_dec(s, 77 + 4 + a + 2 * b)) << 4;
  }
  return cbp;
}

static inline int cats_avc__cab_dqp(cats_avc__sl *s)
{
  if (!cats_avc__cab_dec(s, 60 + (s->last_dqp != 0))) return 0;
  int k = 1;
  if (cats_avc__cab_dec(s, 62)) {
    k = 2;
    while (cats_avc__cab_dec(s, 63)) { if (++k > 200) { s->b->bad = 1; break; } }
  }
  return (k & 1) ? (k + 1) >> 1 : -(k >> 1);
}

static inline int cats_avc__cab_chroma_mode(cats_avc *d, cats_avc__sl *s)
{
  int a = cats_avc__mb_avail(d, s, -1, 0) && d->mb_cm[s->mb - 1] != 0;
  int b = cats_avc__mb_avail(d, s, 0, -1) && d->mb_cm[s->mb - d->mb_w] != 0;
  if (!cats_avc__cab_dec(s, 64 + a + b)) return 0;
  if (!cats_avc__cab_dec(s, 64 + 3)) return 1;
  return cats_avc__cab_dec(s, 64 + 3) ? 3 : 2;
}

typedef struct { int x, y, w, h, pred, shape; } cats_avc__unit;

static inline int cats_avc__add_direct_parts(cats_avc__part *parts, int np, int b8, int infer)
{
  int x = (b8 & 1) * 2, y = (b8 >> 1) * 2;
  if (infer) { parts[np++] = (cats_avc__part){x, y, 2, 2}; return np; }
  for (int k = 0; k < 4; k++) parts[np++] = (cats_avc__part){x + (k & 1), y + (k >> 1), 1, 1};
  return np;
}

/* the four direct 8x8 blocks as one 16x16 part when they share references and vectors */
static inline int cats_avc__direct_merge(const cats_avc *d, int mb, cats_avc__part *parts, int np)
{
  if (np != 4) return np;
  for (int l = 0; l < 2; l++) {
    const int8_t *r = d->mb_ref[l] + (size_t)mb * 4;
    const int16_t *m = d->mb_mv[l] + (size_t)mb * 32;
    if (r[0] != r[1] || r[0] != r[2] || r[0] != r[3] || memcmp(m, m + 4, 4) || memcmp(m, m + 16, 4) || memcmp(m, m + 20, 4)) return np;
  }
  parts[0] = (cats_avc__part){0, 0, 4, 4};
  return 1;
}

static const uint8_t cats_avc__bpairs[9][2] = {{1, 1}, {2, 2}, {1, 2}, {2, 1}, {1, 3}, {2, 3}, {3, 1}, {3, 2}, {3, 3}};

static inline void cats_avc__intra_reset(cats_avc *d, int mb)
{
  for (int l = 0; l < 2; l++) {
    for (int i = 0; i < 4; i++) { d->mb_ref[l][mb * 4 + i] = -1; d->mb_refpic[l][mb * 4 + i] = 0; }
    memset(d->mb_mv[l] + (size_t)mb * 32, 0, 32 * sizeof(int16_t));
  }
}

static inline void cats_avc__finish_cbf(cats_avc *d, int mb, int t8)
{
  uint16_t m = 0;
  const uint8_t *nz = d->mb_nz + (size_t)mb * 24;
  for (int i = 0; i < 16; i++) if (nz[i]) m |= (uint16_t)(1u << i);
  if (t8)
    for (int i8 = 0; i8 < 4; i8++) {
      int bx = (i8 & 1) * 2, by = (i8 >> 1) * 2;
      uint16_t q = (uint16_t)((1u << (by * 4 + bx)) | (1u << (by * 4 + bx + 1)) | (1u << ((by + 1) * 4 + bx)) | (1u << ((by + 1) * 4 + bx + 1)));
      if (m & q) m |= q;
    }
  d->mb_cbf[mb] = m;
}

/* returns <0 on error. skip: skipped macroblock. */
static inline int cats_avc__macroblock(cats_avc *d, cats_avc__sl *s, int skip)
{
  cats_avc__br *b = s->b;
  const int mb = s->mb, mbw = (int)d->mb_w, ystride = mbw * 16, cstride = mbw * 8;
  const int stype = (int)s->h->type, cabac = s->cabac;
  cats_avc__pic *pic = d->cur;
  uint8_t *yp = pic->p[0] + (size_t)s->mby * 16 * ystride + s->mbx * 16;
  uint8_t *cp[2] = {pic->p[1] + (size_t)s->mby * 8 * cstride + s->mbx * 8, pic->p[2] + (size_t)s->mby * 8 * cstride + s->mbx * 8};
  cats_avc__part parts[24];
  int np = 0, kind = 0, cbp = 0, t8 = 0, i16 = 0, i16mode = 0, cmode = 0;
  int pm[16];
  cats_avc__sdirect sd;
  d->mb_slice[mb] = s->slice_id;
  d->mb_t8[mb] = 0; d->mb_cbf[mb] = 0; d->mb_flags[mb] = 0; d->mb_cm[mb] = 0; d->mb_dc[mb] = 0; d->mb_direct8[mb] = 0; d->mb_cbp[mb] = 0;
  memset(d->mb_nz + (size_t)mb * 24, 0, 24);
  memset(d->mb_mvd[0] + (size_t)mb * 32, 0, 32);
  memset(d->mb_mvd[1] + (size_t)mb * 32, 0, 32);
  sd.ready = 0;
  d->mb_kind[mb] = 0;

  if (skip) {
    d->mb_flags[mb] = 1;
    s->last_dqp = 0;
    d->mb_qp[mb] = (int8_t)s->qp;
    for (int c = 0; c < 2; c++) d->mb_qpc[mb * 2 + c] = (int8_t)cats_avc__qpc(s->qp, s->pps->chroma_qp_offset[c]);
    if (stype == 1) {
      d->mb_flags[mb] |= 2;
      d->mb_direct8[mb] = 15;
      cats_avc__direct_prep(d, s, &sd);
      for (int i = 0; i < 4; i++) {
        if (cats_avc__direct_block(d, s, &sd, i)) return CATS_ERR_DECODE;
        np = cats_avc__add_direct_parts(parts, np, i, d->as->direct_8x8);
      }
      np = cats_avc__direct_merge(d, mb, parts, np);
    } else {
      int mv[2] = {0, 0};
      cats_avc__nb A, B;
      cats_avc__get_nb(d, s, 0, -1, 0, 0, &A);
      cats_avc__get_nb(d, s, 0, 0, -1, 0, &B);
      int zero = !A.avail || !B.avail || (A.ref == 0 && !A.mv[0] && !A.mv[1]) || (B.ref == 0 && !B.mv[0] && !B.mv[1]);
      if (!zero) cats_avc__mvp(d, s, 0, 0, 0, 4, 0, 0, 0, mv);
      cats_avc__set_ref(d, s, 0, mb, 0, 0, 4, 4, 0);
      cats_avc__set_ref(d, s, 1, mb, 0, 0, 4, 4, -1);
      cats_avc__set_mv(d, 0, mb, 0, 0, 4, 4, mv);
      cats_avc__set_mv(d, 1, mb, 0, 0, 4, 4, (int[2]){0, 0});
      parts[np++] = (cats_avc__part){0, 0, 4, 4};
    }
    return cats_avc__inter_pred(d, s, parts, np, yp, cp);
  }

  int mt;
  if (cabac) mt = stype == 2 ? cats_avc__cab_mbtype_I(d, s) : stype == 0 ? cats_avc__cab_mbtype_P(d, s) : cats_avc__cab_mbtype_B(d, s);
  else mt = (int)cats_avc__ue(b);
  if (b->bad || mt < 0 || mt > 48) return CATS_ERR_DECODE;
  int intra = 1;
  if (stype == 0) { if (mt < 5) intra = 0; else mt -= 5; }
  else if (stype == 1) { if (mt < 23) intra = 0; else mt -= 23; }
  if (mt > 25) return CATS_ERR_DECODE;

  if (!intra) {
    const int nref0 = (int)s->h->num_ref[0], nref1 = (int)s->h->num_ref[1];
    int nref[2] = {nref0, nref1};
    cats_avc__unit u[4];
    int nu = 0, is8 = 0, direct16 = 0, allow8 = 1;
    unsigned sub[4] = {0, 0, 0, 0};
    if (stype == 0) {
      if (mt < 3) {
        if (mt == 0) u[nu++] = (cats_avc__unit){0, 0, 4, 4, 1, 0};
        else if (mt == 1) { u[nu++] = (cats_avc__unit){0, 0, 4, 2, 1, 1}; u[nu++] = (cats_avc__unit){0, 2, 4, 2, 1, 2}; }
        else { u[nu++] = (cats_avc__unit){0, 0, 2, 4, 1, 3}; u[nu++] = (cats_avc__unit){2, 0, 2, 4, 1, 4}; }
      } else is8 = 1;
    } else {
      if (mt == 0) direct16 = 1;
      else if (mt <= 3) u[nu++] = (cats_avc__unit){0, 0, 4, 4, mt, 0};
      else if (mt < 22) {
        int pr = (mt - 4) >> 1;
        if (!(mt & 1)) { u[nu++] = (cats_avc__unit){0, 0, 4, 2, cats_avc__bpairs[pr][0], 1}; u[nu++] = (cats_avc__unit){0, 2, 4, 2, cats_avc__bpairs[pr][1], 2}; }
        else { u[nu++] = (cats_avc__unit){0, 0, 2, 4, cats_avc__bpairs[pr][0], 3}; u[nu++] = (cats_avc__unit){2, 0, 2, 4, cats_avc__bpairs[pr][1], 4}; }
      } else is8 = 1;
    }
    if (direct16) {
      d->mb_flags[mb] |= 2;
      d->mb_direct8[mb] = 15;
      allow8 = d->as->direct_8x8;
    }
    if (is8) {
      for (int i = 0; i < 4; i++) {
        sub[i] = cabac ? (unsigned)(stype == 0 ? cats_avc__cab_sub_P(s) : cats_avc__cab_sub_B(s)) : cats_avc__ue(b);
        if (sub[i] > (stype == 0 ? 3u : 12u) || b->bad) return CATS_ERR_DECODE;
        int pred = 1, shape = 0;
        if (stype == 1) {
          if (sub[i] == 0) { d->mb_direct8[mb] |= (uint8_t)(1u << i); if (!d->as->direct_8x8) allow8 = 0; }
          else if (sub[i] <= 3) { pred = (int)sub[i]; }
          else if (sub[i] <= 9) { shape = ((sub[i] - 4) & 1) ? 2 : 1; pred = (int)((sub[i] - 4) >> 1) + 1; }
          else { shape = 3; pred = (int)sub[i] - 9; }
        } else shape = (int)sub[i];  /* P: 0 8x8, 1 8x4, 2 4x8, 3 4x4 */
        if (shape) allow8 = 0;
        u[nu++] = (cats_avc__unit){(i & 1) * 2, (i >> 1) * 2, 2, 2, (stype == 1 && sub[i] == 0) ? 0 : pred, 0};
        sub[i] = (unsigned)(stype == 1 && sub[i] == 0 ? 99 : shape);   /* sub[i]: shape, 99 = direct */
      }
    }
    if (stype == 1 && (direct16 || (is8 && (d->mb_direct8[mb])))) {
      cats_avc__direct_prep(d, s, &sd);
      for (int i = 0; i < 4; i++) {
        if (!((d->mb_direct8[mb] >> i) & 1)) continue;
        if (cats_avc__direct_block(d, s, &sd, i)) return CATS_ERR_DECODE;
      }
    }
    /* reference indices */
    for (int l = 0; l < 2; l++)
      for (int i = 0; i < nu; i++) {
        if (u[i].pred == 0) continue;           /* direct sub-block */
        int ref = -1;
        if (u[i].pred & (1 << l)) {
          ref = 0;
          if (nref[l] > 1 && !(stype == 0 && mt == 4 && !cabac)) {
            ref = cabac ? cats_avc__cab_ref(d, s, l, u[i].x, u[i].y) : (int)cats_avc__te(b, (unsigned)nref[l] - 1);
          }
          if (ref >= nref[l] || b->bad) return CATS_ERR_DECODE;
        }
        cats_avc__set_ref(d, s, l, mb, u[i].x, u[i].y, u[i].w, u[i].h, ref);
      }
    /* motion vectors */
    for (int l = 0; l < 2; l++) {
      unsigned dn = 0;
      for (int i = 0; i < nu; i++) {
        int b8 = is8 ? i : 0;
        if (is8 && sub[i] == 99) { /* direct 8x8 */
          dn |= 0x33u << (u[i].y * 4 + u[i].x);
          if (l == 0) np = cats_avc__add_direct_parts(parts, np, i, d->as->direct_8x8);
          continue;
        }
        (void)b8;
        int pw[4], ph[4], px[4], py[4], n = 1;
        px[0] = u[i].x; py[0] = u[i].y; pw[0] = u[i].w; ph[0] = u[i].h;
        if (is8 && sub[i] == 1) { n = 2; pw[0] = pw[1] = 2; ph[0] = ph[1] = 1; px[1] = px[0]; py[1] = py[0] + 1; }
        else if (is8 && sub[i] == 2) { n = 2; pw[0] = pw[1] = 1; ph[0] = ph[1] = 2; px[1] = px[0] + 1; py[1] = py[0]; }
        else if (is8 && sub[i] == 3) {
          n = 4;
          for (int k = 0; k < 4; k++) { pw[k] = ph[k] = 1; px[k] = u[i].x + (k & 1); py[k] = u[i].y + (k >> 1); }
        }
        for (int k = 0; k < n; k++) {
          if (u[i].pred & (1 << l)) {
            int ref = d->mb_ref[l][mb * 4 + (py[k] >> 1) * 2 + (px[k] >> 1)], mvp[2], mvd[2];
            cats_avc__mvp(d, s, l, px[k], py[k], pw[k], ref, is8 ? 0 : u[i].shape, dn, mvp);
            if (cabac) { mvd[0] = cats_avc__cab_mvd(d, s, l, 0, px[k], py[k]); mvd[1] = cats_avc__cab_mvd(d, s, l, 1, px[k], py[k]); }
            else { mvd[0] = cats_avc__se(b); mvd[1] = cats_avc__se(b); }
            mvp[0] += mvd[0]; mvp[1] += mvd[1];
            cats_avc__set_mv(d, l, mb, px[k], py[k], pw[k], ph[k], mvp);
            cats_avc__set_mvd(d, l, mb, px[k], py[k], pw[k], ph[k], abs(mvd[0]), abs(mvd[1]));
          } else cats_avc__set_mv(d, l, mb, px[k], py[k], pw[k], ph[k], (int[2]){0, 0});
          dn |= (((1u << pw[k]) - 1) * (0x1111u >> (16 - 4 * ph[k]))) << (py[k] * 4 + px[k]);
          if (l == 0) parts[np++] = (cats_avc__part){px[k], py[k], pw[k], ph[k]};
        }
      }
    }
    if (direct16) {
      for (int i = 0; i < 4; i++) np = cats_avc__add_direct_parts(parts, np, i, d->as->direct_8x8);
      np = cats_avc__direct_merge(d, mb, parts, np);
    }
    if (b->bad) return CATS_ERR_DECODE;
    /* coded block pattern */
    if (cabac) cbp = cats_avc__cab_cbp(d, s);
    else {
      unsigned code = cats_avc__ue(b);
      if (code > 47) return CATS_ERR_DECODE;
      cbp = cats_h264__cbp1376[code];
    }
    if ((cbp & 15) && s->pps->transform8x8 && allow8)
      t8 = cabac ? (int)cats_avc__cab_dec(s, 399 + (cats_avc__mb_avail(d, s, -1, 0) && d->mb_t8[mb - 1]) + (cats_avc__mb_avail(d, s, 0, -1) && d->mb_t8[mb - mbw]))
                 : (int)cats_avc__get1(b);
    if (cats_avc__inter_pred(d, s, parts, np, yp, cp)) return CATS_ERR_DECODE;
    d->mb_cbp[mb] = (uint8_t)cbp;
  } else {
    int aL = cats_avc__intra_avail(d, s, -1, 0), aT = cats_avc__intra_avail(d, s, 0, -1);
    int aTL = cats_avc__intra_avail(d, s, -1, -1), aTR = cats_avc__intra_avail(d, s, 1, -1);
    cats_avc__intra_reset(d, mb);
    if (mt == 25) { /* I_PCM */
      d->mb_kind[mb] = 4;
      if (cabac) cats_avc__cab_sync(s);
      b->pos = (b->pos + 7) & ~(size_t)7;
      if (b->pos + 384 * 8 > b->bits) return CATS_ERR_DECODE;
      const uint8_t *src = b->p + (b->pos >> 3);
      for (int y = 0; y < 16; y++) memcpy(yp + (size_t)y * ystride, src + y * 16, 16);
      src += 256;
      for (int c = 0; c < 2; c++) for (int y = 0; y < 8; y++) memcpy(cp[c] + (size_t)y * cstride, src + c * 64 + y * 8, 8);
      b->pos += 384 * 8;
      if (cabac) cats_avc__cab_start(s);
      memset(d->mb_nz + (size_t)mb * 24, 16, 24);
      d->mb_qp[mb] = 0;
      d->mb_dc[mb] = 7;
      d->mb_cbp[mb] = 47;
      s->last_dqp = 0;
      for (int c = 0; c < 2; c++) d->mb_qpc[mb * 2 + c] = (int8_t)cats_avc__qpc(0, s->pps->chroma_qp_offset[c]);
      d->mb_cbf[mb] = 0xffff;
      return CATS_OK;
    }
    if (mt == 0) {
      kind = 1;
      t8 = s->pps->transform8x8 ? (cabac ? (int)cats_avc__cab_dec(s, 399 + (cats_avc__mb_avail(d, s, -1, 0) && d->mb_t8[mb - 1]) + (cats_avc__mb_avail(d, s, 0, -1) && d->mb_t8[mb - mbw]))
                                         : (int)cats_avc__get1(b)) : 0;
      if (t8) kind = 2;
      d->mb_kind[mb] = (uint8_t)kind;
      int n = t8 ? 4 : 16;
      for (int i = 0; i < n; i++) {
        int bx = t8 ? (i & 1) * 2 : cats_avc__blkx[i], by = t8 ? (i >> 1) * 2 : cats_avc__blky[i];
        int dcflag = 0, ma = 2, mb2 = 2;
        if (bx > 0) ma = d->mb_ipm[mb * 16 + by * 4 + bx - 1];
        else if (!cats_avc__mb_avail(d, s, -1, 0) || (s->pps->constrained_intra && !d->mb_kind[mb - 1])) dcflag = 1;
        else if (d->mb_kind[mb - 1] == 1 || d->mb_kind[mb - 1] == 2) ma = d->mb_ipm[(mb - 1) * 16 + by * 4 + 3];
        if (by > 0) mb2 = d->mb_ipm[mb * 16 + (by - 1) * 4 + bx];
        else if (!cats_avc__mb_avail(d, s, 0, -1) || (s->pps->constrained_intra && !d->mb_kind[mb - mbw])) dcflag = 1;
        else if (d->mb_kind[mb - mbw] == 1 || d->mb_kind[mb - mbw] == 2) mb2 = d->mb_ipm[(mb - mbw) * 16 + 12 + bx];
        int pred = dcflag ? 2 : (ma < mb2 ? ma : mb2);
        int mode = pred;
        int flag = cabac ? (int)cats_avc__cab_dec(s, 68) : (int)cats_avc__get1(b);
        if (!flag) {
          int rem = cabac ? (int)(cats_avc__cab_dec(s, 69) | (cats_avc__cab_dec(s, 69) << 1) | (cats_avc__cab_dec(s, 69) << 2)) : (int)cats_avc__getn(b, 3);
          mode = rem < pred ? rem : rem + 1;
        }
        pm[i] = mode;
        int sz = t8 ? 2 : 1;
        for (int y = by; y < by + sz; y++) for (int x = bx; x < bx + sz; x++) d->mb_ipm[mb * 16 + y * 4 + x] = (uint8_t)mode;
      }
    } else {
      kind = 3; i16 = 1;
      d->mb_kind[mb] = 3;
      int tt = mt - 1;
      i16mode = tt & 3;
      cbp = (((tt >> 2) % 3) << 4) | (tt >= 12 ? 15 : 0);
      for (int i = 0; i < 16; i++) d->mb_ipm[mb * 16 + i] = 2;
    }
    cmode = cabac ? cats_avc__cab_chroma_mode(d, s) : (int)cats_avc__ue(b);
    if (cmode > 3 || b->bad) return CATS_ERR_DECODE;
    d->mb_cm[mb] = (uint8_t)cmode;
    if (!i16) {
      if (cabac) cbp = cats_avc__cab_cbp(d, s);
      else {
        unsigned code = cats_avc__ue(b);
        if (code > 47) return CATS_ERR_DECODE;
        cbp = cats_h264__icbp1378[code];
      }
    }
    d->mb_cbp[mb] = (uint8_t)cbp;
    if (cbp || i16) {
      int qd = cabac ? cats_avc__cab_dqp(s) : cats_avc__se(b);
      if (qd < -26 || qd > 25) return CATS_ERR_DECODE;
      s->qp = (s->qp + qd + 52) % 52;
      s->last_dqp = qd;
    } else s->last_dqp = 0;
    d->mb_qp[mb] = (int8_t)s->qp;
    for (int c = 0; c < 2; c++) d->mb_qpc[mb * 2 + c] = (int8_t)cats_avc__qpc(s->qp, s->pps->chroma_qp_offset[c]);
    d->mb_t8[mb] = (uint8_t)t8;
    if (cats_avc__parse_residual(d, s, i16, cbp, t8, 1) || b->bad) return CATS_ERR_DECODE;
    if (i16) {
      cats_avc__pred16(yp, ystride, i16mode, aL, aT, aTL);
      int dcs[16] = {0};
      for (int k = 0; k < 16; k++) dcs[cats_avc__zz4[k]] = s->dc16[k];
      cats_avc__dc16(dcs, s->ls4[0][s->qp % 6][0], s->qp);
      for (int blk = 0; blk < 16; blk++) {
        s->cf[blk][0] = (int16_t)dcs[cats_avc__blky[blk] * 4 + cats_avc__blkx[blk]];
        cats_avc__add_luma4(d, s, blk, yp, ystride);
      }
    } else if (!t8) {
      for (int blk = 0; blk < 16; blk++) {
        int bx = cats_avc__blkx[blk], by = cats_avc__blky[blk];
        int lL = bx > 0 || aL, lT = by > 0 || aT;
        int lTL = (bx > 0 && by > 0) || (!bx && by > 0 && aL) || (bx > 0 && !by && aT) || (!bx && !by && aTL);
        int lTR;
        if (by == 0) lTR = bx < 3 ? aT : aTR;
        else if (bx == 3) lTR = 0;
        else {
          int z0 = ((by >> 1) << 3) | ((bx >> 1) << 2) | ((by & 1) << 1) | (bx & 1);
          int z1 = (((by - 1) >> 1) << 3) | (((bx + 1) >> 1) << 2) | (((by - 1) & 1) << 1) | ((bx + 1) & 1);
          lTR = z1 < z0;
        }
        cats_avc__intra_nxn_pred(d, s, yp, ystride, 4, bx * 4, by * 4, pm[blk], lL, lT, lTL, lTR);
        if (cbp & (1 << (blk >> 2))) cats_avc__add_luma4(d, s, blk, yp, ystride);
      }
    } else {
      for (int i = 0; i < 4; i++) {
        int x8 = i & 1, y8 = i >> 1;
        int lL = x8 || aL, lT = y8 || aT;
        int lTL = (x8 && y8) || (!x8 && y8 && aL) || (x8 && !y8 && aT) || (!x8 && !y8 && aTL);
        int lTR = y8 == 0 ? (x8 == 0 ? aT : aTR) : (x8 == 0 ? 1 : 0);
        cats_avc__intra_nxn_pred(d, s, yp, ystride, 8, x8 * 8, y8 * 8, pm[i], lL, lT, lTL, lTR);
        if (cbp & (1 << i)) cats_avc__add_luma8(d, s, i, yp, ystride);
      }
    }
    cats_avc__pred_chroma(cp[0], cstride, cmode, aL, aT, aTL);
    cats_avc__pred_chroma(cp[1], cstride, cmode, aL, aT, aTL);
    cats_avc__add_chroma(d, s, 1, cbp, cp, cstride);
    cats_avc__finish_cbf(d, mb, t8);
    return CATS_OK;
  }

  /* inter residual */
  if (cbp) {
    int qd = cabac ? cats_avc__cab_dqp(s) : cats_avc__se(b);
    if (qd < -26 || qd > 25) return CATS_ERR_DECODE;
    s->qp = (s->qp + qd + 52) % 52;
    s->last_dqp = qd;
  } else s->last_dqp = 0;
  d->mb_qp[mb] = (int8_t)s->qp;
  for (int c = 0; c < 2; c++) d->mb_qpc[mb * 2 + c] = (int8_t)cats_avc__qpc(s->qp, s->pps->chroma_qp_offset[c]);
  d->mb_t8[mb] = (uint8_t)t8;
  if (cbp) {
    if (cats_avc__parse_residual(d, s, 0, cbp, t8, 0) || b->bad) return CATS_ERR_DECODE;
    if (!t8) {
      for (int blk = 0; blk < 16; blk++)
        if (cbp & (1 << (blk >> 2))) cats_avc__add_luma4(d, s, blk, yp, ystride);
    } else {
      for (int i = 0; i < 4; i++)
        if (cbp & (1 << i)) cats_avc__add_luma8(d, s, i, yp, ystride);
    }
    cats_avc__add_chroma(d, s, 0, cbp, cp, cstride);
    cats_avc__finish_cbf(d, mb, t8);
  }
  return CATS_OK;
}

/* ---- deblocking filter (8.7), frame pictures ---- */
static inline void cats_avc__filt(uint8_t *q, int xs, int bs, int alpha, int beta, int tc0, int chroma)
{
  int p0 = q[-xs], p1 = q[-2 * xs], q0 = q[0], q1 = q[xs];
  if (abs(p0 - q0) >= alpha || abs(p1 - p0) >= beta || abs(q1 - q0) >= beta) return;
  if (bs < 4) {
    int tc, ap = 0, aq = 0;
    if (chroma) tc = tc0 + 1;
    else {
      int p2 = q[-3 * xs], q2 = q[2 * xs];
      ap = abs(p2 - p0) < beta; aq = abs(q2 - q0) < beta;
      tc = tc0 + ap + aq;
      if (ap) q[-2 * xs] = (uint8_t)(p1 + cats_avc__clip3(-tc0, tc0, (p2 + ((p0 + q0 + 1) >> 1) - (p1 << 1)) >> 1));
      if (aq) q[xs] = (uint8_t)(q1 + cats_avc__clip3(-tc0, tc0, (q2 + ((p0 + q0 + 1) >> 1) - (q1 << 1)) >> 1));
    }
    int delta = cats_avc__clip3(-tc, tc, (((q0 - p0) * 4) + (p1 - q1) + 4) >> 3);
    q[-xs] = (uint8_t)cats_avc__clip(p0 + delta);
    q[0] = (uint8_t)cats_avc__clip(q0 - delta);
    return;
  }
  if (chroma) {
    q[-xs] = (uint8_t)((2 * p1 + p0 + q1 + 2) >> 2);
    q[0] = (uint8_t)((2 * q1 + q0 + p1 + 2) >> 2);
    return;
  }
  int p2 = q[-3 * xs], q2 = q[2 * xs], p3 = q[-4 * xs], q3 = q[3 * xs];
  int small = abs(p0 - q0) < ((alpha >> 2) + 2);
  if (abs(p2 - p0) < beta && small) {
    q[-xs] = (uint8_t)((p2 + 2 * p1 + 2 * p0 + 2 * q0 + q1 + 4) >> 3);
    q[-2 * xs] = (uint8_t)((p2 + p1 + p0 + q0 + 2) >> 2);
    q[-3 * xs] = (uint8_t)((2 * p3 + 3 * p2 + p1 + p0 + q0 + 4) >> 3);
  } else q[-xs] = (uint8_t)((2 * p1 + p0 + q1 + 2) >> 2);
  if (abs(q2 - q0) < beta && small) {
    q[0] = (uint8_t)((p1 + 2 * p0 + 2 * q0 + 2 * q1 + q2 + 4) >> 3);
    q[xs] = (uint8_t)((p0 + q0 + q1 + q2 + 2) >> 2);
    q[2 * xs] = (uint8_t)((2 * q3 + 3 * q2 + q1 + q0 + p0 + 4) >> 3);
  } else q[0] = (uint8_t)((2 * q1 + q0 + p1 + 2) >> 2);
}

#ifdef CATS_AVC_SIMD
/* ---- SSE2 deblocking kernels (16 luma lines / 8 chroma lines at a time) ---- */
typedef __m128i cats_avc__v;
static inline cats_avc__v cats_avc__vlt(cats_avc__v a, cats_avc__v b, int thr)   /* |a - b| < thr, thr in 1..255 -> 0xff lanes */
{
  cats_avc__v d = _mm_or_si128(_mm_subs_epu8(a, b), _mm_subs_epu8(b, a));
  return _mm_cmpeq_epi8(_mm_subs_epu8(d, _mm_set1_epi8((char)(thr - 1))), _mm_setzero_si128());
}
static inline cats_avc__v cats_avc__vsel(cats_avc__v m, cats_avc__v a, cats_avc__v b) { return _mm_or_si128(_mm_and_si128(m, a), _mm_andnot_si128(m, b)); }
static inline cats_avc__v cats_avc__lo(cats_avc__v a) { return _mm_unpacklo_epi8(a, _mm_setzero_si128()); }
static inline cats_avc__v cats_avc__hi(cats_avc__v a) { return _mm_unpackhi_epi8(a, _mm_setzero_si128()); }
static inline cats_avc__v cats_avc__clip16(cats_avc__v x, cats_avc__v lo, cats_avc__v hi) { return _mm_max_epi16(lo, _mm_min_epi16(hi, x)); }

/* normal filter (bs < 4) on 8 lanes of int16; ap / aq are 0 or -1 per lane. Writes the new p1 p0 q0 q1 (unselected) */
static inline void cats_avc__luma_n8(cats_avc__v p2, cats_avc__v p1, cats_avc__v p0, cats_avc__v q0, cats_avc__v q1, cats_avc__v q2, cats_avc__v tc0,
                                     cats_avc__v ap, cats_avc__v aq, cats_avc__v *np1, cats_avc__v *np0, cats_avc__v *nq0, cats_avc__v *nq1)
{
  cats_avc__v tc = _mm_sub_epi16(_mm_sub_epi16(tc0, ap), aq), ntc0 = _mm_sub_epi16(_mm_setzero_si128(), tc0), ntc = _mm_sub_epi16(_mm_setzero_si128(), tc);
  cats_avc__v d = _mm_srai_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(_mm_sub_epi16(q0, p0), 2), _mm_sub_epi16(p1, q1)), _mm_set1_epi16(4)), 3);
  d = cats_avc__clip16(d, ntc, tc);
  *np0 = _mm_add_epi16(p0, d);
  *nq0 = _mm_sub_epi16(q0, d);
  cats_avc__v avg = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(p0, q0), _mm_set1_epi16(1)), 1);
  cats_avc__v dp = cats_avc__clip16(_mm_srai_epi16(_mm_sub_epi16(_mm_add_epi16(p2, avg), _mm_slli_epi16(p1, 1)), 1), ntc0, tc0);
  cats_avc__v dq = cats_avc__clip16(_mm_srai_epi16(_mm_sub_epi16(_mm_add_epi16(q2, avg), _mm_slli_epi16(q1, 1)), 1), ntc0, tc0);
  *np1 = _mm_add_epi16(p1, _mm_and_si128(dp, ap));
  *nq1 = _mm_add_epi16(q1, _mm_and_si128(dq, aq));
}

/* luma edge: v[0..7] = p3 p2 p1 p0 q0 q1 q2 q3 as 16 lanes; tcb = per-lane tc0 (bytes), bsm = lanes with bs > 0; strong: bs == 4.
 * Returns 0 when no sample changes. */
static inline int cats_avc__luma_edge_v(cats_avc__v v[8], cats_avc__v tcb, cats_avc__v bsm, int alpha, int beta, int strong)
{
  cats_avc__v p3 = v[0], p2 = v[1], p1 = v[2], p0 = v[3], q0 = v[4], q1 = v[5], q2 = v[6], q3 = v[7];
  cats_avc__v en = _mm_and_si128(bsm, _mm_and_si128(cats_avc__vlt(p0, q0, alpha), _mm_and_si128(cats_avc__vlt(p1, p0, beta), cats_avc__vlt(q1, q0, beta))));
  if (!_mm_movemask_epi8(en)) return 0;
  cats_avc__v apb = cats_avc__vlt(p2, p0, beta), aqb = cats_avc__vlt(q2, q0, beta);
  if (!strong) {
    cats_avc__v a1, b1, c1, d1, a2, b2, c2, d2;
    cats_avc__luma_n8(cats_avc__lo(p2), cats_avc__lo(p1), cats_avc__lo(p0), cats_avc__lo(q0), cats_avc__lo(q1), cats_avc__lo(q2), cats_avc__lo(tcb),
                      _mm_unpacklo_epi8(apb, apb), _mm_unpacklo_epi8(aqb, aqb), &a1, &b1, &c1, &d1);
    cats_avc__luma_n8(cats_avc__hi(p2), cats_avc__hi(p1), cats_avc__hi(p0), cats_avc__hi(q0), cats_avc__hi(q1), cats_avc__hi(q2), cats_avc__hi(tcb),
                      _mm_unpackhi_epi8(apb, apb), _mm_unpackhi_epi8(aqb, aqb), &a2, &b2, &c2, &d2);
    v[2] = cats_avc__vsel(en, _mm_packus_epi16(a1, a2), p1);
    v[3] = cats_avc__vsel(en, _mm_packus_epi16(b1, b2), p0);
    v[4] = cats_avc__vsel(en, _mm_packus_epi16(c1, c2), q0);
    v[5] = cats_avc__vsel(en, _mm_packus_epi16(d1, d2), q1);
    return 1;
  }
  {
    cats_avc__v small = cats_avc__vlt(p0, q0, (alpha >> 2) + 2);
    cats_avc__v cp = _mm_and_si128(apb, small), cq = _mm_and_si128(aqb, small);
    cats_avc__v r[2][6];                                       /* new p2 p1 p0 q0 q1 q2 for the low / high halves */
    for (int h = 0; h < 2; h++) {
      cats_avc__v P3 = h ? cats_avc__hi(p3) : cats_avc__lo(p3), P2 = h ? cats_avc__hi(p2) : cats_avc__lo(p2), P1 = h ? cats_avc__hi(p1) : cats_avc__lo(p1), P0 = h ? cats_avc__hi(p0) : cats_avc__lo(p0);
      cats_avc__v Q0 = h ? cats_avc__hi(q0) : cats_avc__lo(q0), Q1 = h ? cats_avc__hi(q1) : cats_avc__lo(q1), Q2 = h ? cats_avc__hi(q2) : cats_avc__lo(q2), Q3 = h ? cats_avc__hi(q3) : cats_avc__lo(q3);
      cats_avc__v two = _mm_set1_epi16(2), four = _mm_set1_epi16(4);
      cats_avc__v mp = h ? _mm_unpackhi_epi8(cp, cp) : _mm_unpacklo_epi8(cp, cp), mq = h ? _mm_unpackhi_epi8(cq, cq) : _mm_unpacklo_epi8(cq, cq);
      /* p side */
      cats_avc__v s_p0 = _mm_add_epi16(P0, Q0);                                     /* p0 + q0 */
      cats_avc__v wp0 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(P2, _mm_slli_epi16(P1, 1)), _mm_add_epi16(_mm_slli_epi16(s_p0, 1), Q1)), four), 3);
      cats_avc__v wp1 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(P2, P1), s_p0), two), 2);
      cats_avc__v wp2 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(P3, 1), _mm_add_epi16(_mm_slli_epi16(P2, 1), P2)), _mm_add_epi16(P1, s_p0)), four), 3);
      cats_avc__v wpw = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(P1, 1), P0), Q1), two), 2);
      r[h][0] = _mm_or_si128(_mm_and_si128(mp, wp2), _mm_andnot_si128(mp, P2));
      r[h][1] = _mm_or_si128(_mm_and_si128(mp, wp1), _mm_andnot_si128(mp, P1));
      r[h][2] = _mm_or_si128(_mm_and_si128(mp, wp0), _mm_andnot_si128(mp, wpw));
      /* q side */
      cats_avc__v wq0 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(Q2, _mm_slli_epi16(Q1, 1)), _mm_add_epi16(_mm_slli_epi16(s_p0, 1), P1)), four), 3);
      cats_avc__v wq1 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(Q2, Q1), s_p0), two), 2);
      cats_avc__v wq2 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(Q3, 1), _mm_add_epi16(_mm_slli_epi16(Q2, 1), Q2)), _mm_add_epi16(Q1, s_p0)), four), 3);
      cats_avc__v wqw = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(Q1, 1), Q0), P1), two), 2);
      r[h][3] = _mm_or_si128(_mm_and_si128(mq, wq0), _mm_andnot_si128(mq, wqw));
      r[h][4] = _mm_or_si128(_mm_and_si128(mq, wq1), _mm_andnot_si128(mq, Q1));
      r[h][5] = _mm_or_si128(_mm_and_si128(mq, wq2), _mm_andnot_si128(mq, Q2));
    }
    for (int k = 0; k < 6; k++) v[1 + k] = cats_avc__vsel(en, _mm_packus_epi16(r[0][k], r[1][k]), v[1 + k]);
  }
  return 1;
}

/* byte vector with b[g] repeated 4 times for g = 0..3 */
static inline cats_avc__v cats_avc__rep4(const int b[4])
{
  return _mm_set_epi8((char)b[3], (char)b[3], (char)b[3], (char)b[3], (char)b[2], (char)b[2], (char)b[2], (char)b[2], (char)b[1], (char)b[1], (char)b[1], (char)b[1], (char)b[0], (char)b[0], (char)b[0], (char)b[0]);
}
static inline cats_avc__v cats_avc__rep2(const int b[4])
{
  return _mm_set_epi8(0, 0, 0, 0, 0, 0, 0, 0, (char)b[3], (char)b[3], (char)b[2], (char)b[2], (char)b[1], (char)b[1], (char)b[0], (char)b[0]);
}

static inline void cats_avc__luma_edge(uint8_t *q, ptrdiff_t xs, ptrdiff_t ls, const int bs[4], int alpha, int beta, int ia)
{
  int tc[4];
  for (int k = 0; k < 4; k++) tc[k] = bs[k] && bs[k] < 4 ? cats_h264__tc01383[bs[k] - 1][ia] : 0;
  int on[4];
  for (int k = 0; k < 4; k++) on[k] = bs[k] ? -1 : 0;
  cats_avc__v tcb = cats_avc__rep4(tc), bsm = cats_avc__rep4(on);
  int strong = bs[0] == 4;
  cats_avc__v v[8];
  if (xs == 1) {                                  /* vertical edge: lines are rows; transpose */
    cats_t16x8(q - 4, ls, v);
    if (cats_avc__luma_edge_v(v, tcb, bsm, alpha, beta, strong)) cats_t8x16(v, q - 4, ls);
  } else {                                        /* horizontal edge: lines are contiguous */
    for (int i = 0; i < 8; i++) v[i] = _mm_loadu_si128((const __m128i *)(q + (i - 4) * xs));
    if (!cats_avc__luma_edge_v(v, tcb, bsm, alpha, beta, strong)) return;
    for (int i = strong ? 1 : 2; i < (strong ? 7 : 6); i++) _mm_storeu_si128((__m128i *)(q + (i - 4) * xs), v[i]);
  }
}

/* chroma edge, 8 lines; the two lines of bs[k] share one entry */
static inline void cats_avc__chroma_edge(uint8_t *q, ptrdiff_t xs, ptrdiff_t ls, const int bs[4], int alpha, int beta, int ia)
{
  int tc[4], on[4];
  for (int k = 0; k < 4; k++) { tc[k] = bs[k] && bs[k] < 4 ? cats_h264__tc01383[bs[k] - 1][ia] + 1 : 0; on[k] = bs[k] ? -1 : 0; }
  cats_avc__v tcb = cats_avc__rep2(tc), bsm = cats_avc__rep2(on);
  cats_avc__v p1, p0, q0, q1;
  if (xs == 1) {
    cats_avc__v r[8], a[4], b0, b1, x01, x23;
    for (int i = 0; i < 8; i++) { int t; memcpy(&t, q - 2 + i * ls, 4); r[i] = _mm_cvtsi32_si128(t); }
    for (int i = 0; i < 4; i++) a[i] = _mm_unpacklo_epi8(r[2 * i], r[2 * i + 1]);
    b0 = _mm_unpacklo_epi16(a[0], a[1]); b1 = _mm_unpacklo_epi16(a[2], a[3]);
    x01 = _mm_unpacklo_epi32(b0, b1); x23 = _mm_unpackhi_epi32(b0, b1);
    p1 = x01; p0 = _mm_srli_si128(x01, 8); q0 = x23; q1 = _mm_srli_si128(x23, 8);
  } else {
    p1 = _mm_loadl_epi64((const __m128i *)(q - 2 * xs)); p0 = _mm_loadl_epi64((const __m128i *)(q - xs)); q0 = _mm_loadl_epi64((const __m128i *)q); q1 = _mm_loadl_epi64((const __m128i *)(q + xs));
  }
  cats_avc__v en = _mm_and_si128(bsm, _mm_and_si128(cats_avc__vlt(p0, q0, alpha), _mm_and_si128(cats_avc__vlt(p1, p0, beta), cats_avc__vlt(q1, q0, beta))));
  cats_avc__v P1 = cats_avc__lo(p1), P0 = cats_avc__lo(p0), Q0 = cats_avc__lo(q0), Q1 = cats_avc__lo(q1), np0, nq0;
  if (bs[0] == 4) {
    np0 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(P1, 1), P0), _mm_add_epi16(Q1, _mm_set1_epi16(2))), 2);
    nq0 = _mm_srli_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(Q1, 1), Q0), _mm_add_epi16(P1, _mm_set1_epi16(2))), 2);
  } else {
    cats_avc__v tcw = cats_avc__lo(tcb), d = _mm_srai_epi16(_mm_add_epi16(_mm_add_epi16(_mm_slli_epi16(_mm_sub_epi16(Q0, P0), 2), _mm_sub_epi16(P1, Q1)), _mm_set1_epi16(4)), 3);
    d = cats_avc__clip16(d, _mm_sub_epi16(_mm_setzero_si128(), tcw), tcw);
    np0 = _mm_add_epi16(P0, d);
    nq0 = _mm_sub_epi16(Q0, d);
  }
  p0 = cats_avc__vsel(en, _mm_packus_epi16(np0, np0), p0);
  q0 = cats_avc__vsel(en, _mm_packus_epi16(nq0, nq0), q0);
  if (xs == 1) {
    cats_avc__v u = _mm_unpacklo_epi8(p0, q0);
    uint16_t w[8];
    _mm_storeu_si128((__m128i *)w, u);
    for (int i = 0; i < 8; i++) memcpy(q - 1 + i * ls, &w[i], 2);
  } else {
    _mm_storel_epi64((__m128i *)(q - xs), p0);
    _mm_storel_epi64((__m128i *)q, q0);
  }
}
#endif

/* out[k] != 0 where the vectors of block k on the two sides differ by 4 or more; step: 1 along a row of blocks, 4 along a column */
static inline void cats_avc__mvdiff4(const int16_t *p, const int16_t *q, int step, int out[4])
{
#ifdef CATS_AVC_SIMD
  __m128i a, b;
  if (step == 1) { a = _mm_loadu_si128((const __m128i *)p); b = _mm_loadu_si128((const __m128i *)q); }
  else {
    int u[4], v[4];
    for (int k = 0; k < 4; k++) { memcpy(&u[k], p + k * 8, 4); memcpy(&v[k], q + k * 8, 4); }
    a = _mm_unpacklo_epi64(_mm_unpacklo_epi32(_mm_cvtsi32_si128(u[0]), _mm_cvtsi32_si128(u[1])), _mm_unpacklo_epi32(_mm_cvtsi32_si128(u[2]), _mm_cvtsi32_si128(u[3])));
    b = _mm_unpacklo_epi64(_mm_unpacklo_epi32(_mm_cvtsi32_si128(v[0]), _mm_cvtsi32_si128(v[1])), _mm_unpacklo_epi32(_mm_cvtsi32_si128(v[2]), _mm_cvtsi32_si128(v[3])));
  }
  a = _mm_sub_epi16(a, b);
  _mm_storeu_si128((__m128i *)out, _mm_or_si128(_mm_cmpgt_epi16(a, _mm_set1_epi16(3)), _mm_cmpgt_epi16(_mm_set1_epi16(-3), a)));
#else
  for (int k = 0; k < 4; k++, p += 2 * step, q += 2 * step) out[k] = abs(p[0] - q[0]) >= 4 || abs(p[1] - q[1]) >= 4;
#endif
}
/* boundary strengths (8.7.2.1) between the inter blocks bp + k * step of mp and bq + k * step of mq; unused lists have
 * reference 0 and a zero vector, so the two ways of pairing the lists cover every case. Returns 0 when all are 0. */
static inline int cats_avc__bs4(const cats_avc *d, int mp, int bp, int mq, int bq, int step, int bs[4])
{
  const unsigned cp = d->mb_cbf[mp], cq = d->mb_cbf[mq];
  int m[2][4], x[2][4], same[2], cross[2], any = 0;
  for (int i = 0; i < 2; i++) {
    const int p = bp + 2 * i * step, q = bq + 2 * i * step, p8 = (p >> 3) * 2 + ((p & 3) >> 1), q8 = (q >> 3) * 2 + ((q & 3) >> 1);
    const int p0 = d->mb_refpic[0][mp * 4 + p8], p1 = d->mb_refpic[1][mp * 4 + p8], q0 = d->mb_refpic[0][mq * 4 + q8], q1 = d->mb_refpic[1][mq * 4 + q8];
    same[i] = p0 == q0 && p1 == q1;
    cross[i] = p0 == q1 && p1 == q0;
  }
  const size_t ip = ((size_t)mp * 16 + (size_t)bp) * 2, iq = ((size_t)mq * 16 + (size_t)bq) * 2;
  if (same[0] | same[1]) for (int l = 0; l < 2; l++) cats_avc__mvdiff4(d->mb_mv[l] + ip, d->mb_mv[l] + iq, step, m[l]);
  if (cross[0] | cross[1]) for (int l = 0; l < 2; l++) cats_avc__mvdiff4(d->mb_mv[l] + ip, d->mb_mv[!l] + iq, step, x[l]);
  for (int k = 0; k < 4; k++, bp += step, bq += step) {
    if ((cp >> bp | cq >> bq) & 1) bs[k] = 2;
    else bs[k] = !((same[k >> 1] && !(m[0][k] | m[1][k])) || (cross[k >> 1] && !(x[0][k] | x[1][k])));
    any |= bs[k];
  }
  return any;
}

static inline void cats_avc__deblock_mb(const cats_avc *d, cats_avc__pic *pic, int mx, int my)
{
  const int mbw = (int)d->mb_w, ys = mbw * 16, cs = mbw * 8;
  {
      int mb = my * mbw + mx;
      if ((size_t)d->mb_slice[mb] >= d->sparam_cap) return;
      const cats_avc__sparam *sp = &d->sparam[d->mb_slice[mb]];
      if (sp->disable == 1) return;
      /* an inter macroblock without coefficients and with one motion vector / reference set has no internal edges to filter */
      int quiet = 0;
      const unsigned cbf = d->mb_cbf[mb];
      if (!d->mb_kind[mb]) {
        int same = 1;
        for (int l = 0; l < 2 && same; l++) {
          const int16_t *mv = d->mb_mv[l] + (size_t)mb * 32;
          const int *rp = &d->mb_refpic[l][mb * 4];
          same = rp[0] == rp[1] && rp[0] == rp[2] && rp[0] == rp[3];
#ifdef CATS_AVC_SIMD
          int first;
          memcpy(&first, mv, 4);
          const __m128i a = _mm_set1_epi32(first);
          __m128i eq = _mm_cmpeq_epi8(a, _mm_loadu_si128((const __m128i *)mv));
          for (int b = 8; b < 32; b += 8) eq = _mm_and_si128(eq, _mm_cmpeq_epi8(a, _mm_loadu_si128((const __m128i *)(mv + b))));
          same &= _mm_movemask_epi8(eq) == 0xffff;
#else
          for (int b = 1; b < 16; b++) same &= mv[b * 2] == mv[0] && mv[b * 2 + 1] == mv[1];
#endif
        }
        quiet = same;
      }
      for (int dir = 0; dir < 2; dir++) {
        for (int e = 0; e < 4; e++) {
          int mbedge = e == 0;
          int mp = mb;
          if (quiet && !mbedge && !cbf) continue;
          if (mbedge) {
            if (dir == 0 ? !mx : !my) continue;
            mp = dir == 0 ? mb - 1 : mb - mbw;
            if (sp->disable == 2 && d->mb_slice[mp] != d->mb_slice[mb]) continue;
          } else if (d->mb_t8[mb] && (e & 1)) continue;
          int bs[4], any = 0;
          if (d->mb_kind[mp] || d->mb_kind[mb]) any = bs[0] = bs[1] = bs[2] = bs[3] = mbedge ? 4 : 3;
          else if (!mbedge && quiet) {
            const int step = dir == 0 ? 4 : 1, bq = dir == 0 ? e : e * 4;
            const unsigned c = cbf >> bq | cbf >> (bq - (dir == 0 ? 1 : 4));
            for (int k = 0; k < 4; k++) any |= bs[k] = (int)(c >> (k * step) & 1) * 2;
          } else any = cats_avc__bs4(d, mp, mbedge ? (dir == 0 ? 3 : 12) : dir == 0 ? e - 1 : e * 4 - 4, mb, dir == 0 ? e : e * 4, dir == 0 ? 4 : 1, bs);
          if (!any) continue;
          {
            int qpav = (d->mb_qp[mp] + d->mb_qp[mb] + 1) >> 1;
            int ia = cats_avc__clip3(0, 51, qpav + sp->alpha), ib = cats_avc__clip3(0, 51, qpav + sp->beta);
            int alpha = cats_h264__alpha1383[ia], beta = cats_h264__beta1383[ib];
#ifdef CATS_AVC_SIMD
            if (alpha && beta) cats_avc__luma_edge(dir == 0 ? pic->p[0] + (size_t)(my * 16) * ys + mx * 16 + e * 4 : pic->p[0] + (size_t)(my * 16 + e * 4) * ys + mx * 16,
                                                    dir == 0 ? 1 : ys, dir == 0 ? ys : 1, bs, alpha, beta, ia);
#else
            if (alpha && beta)
              for (int i = 0; i < 16; i++) {
                int b = bs[i >> 2];
                if (!b) continue;
                uint8_t *q = dir == 0 ? pic->p[0] + (size_t)(my * 16 + i) * ys + mx * 16 + e * 4
                                      : pic->p[0] + (size_t)(my * 16 + e * 4) * ys + mx * 16 + i;
                cats_avc__filt(q, dir == 0 ? 1 : ys, b, alpha, beta, b < 4 ? cats_h264__tc01383[b - 1][ia] : 0, 0);
              }
#endif
          }
          if (e == 0 || e == 2) {
            for (int c = 0; c < 2; c++) {
              int qpav = (d->mb_qpc[mp * 2 + c] + d->mb_qpc[mb * 2 + c] + 1) >> 1;
              int ia = cats_avc__clip3(0, 51, qpav + sp->alpha), ib = cats_avc__clip3(0, 51, qpav + sp->beta);
              int alpha = cats_h264__alpha1383[ia], beta = cats_h264__beta1383[ib];
              if (!alpha || !beta) continue;
#ifdef CATS_AVC_SIMD
              cats_avc__chroma_edge(dir == 0 ? pic->p[1 + c] + (size_t)(my * 8) * cs + mx * 8 + e * 2 : pic->p[1 + c] + (size_t)(my * 8 + e * 2) * cs + mx * 8,
                                    dir == 0 ? 1 : cs, dir == 0 ? cs : 1, bs, alpha, beta, ia);
#else
              for (int i = 0; i < 8; i++) {
                int b = bs[i >> 1];
                if (!b) continue;
                uint8_t *q = dir == 0 ? pic->p[1 + c] + (size_t)(my * 8 + i) * cs + mx * 8 + e * 2
                                      : pic->p[1 + c] + (size_t)(my * 8 + e * 2) * cs + mx * 8 + i;
                cats_avc__filt(q, dir == 0 ? 1 : cs, b, alpha, beta, b < 4 ? cats_h264__tc01383[b - 1][ia] : 0, 1);
              }
#endif
            }
          }
        }
      }
  }
}

static inline void cats_avc__deblock(cats_avc *d)
{
  if (!d->sparam) return; /* no slice of this picture was decoded */
  for (int my = 0; my < (int)d->mb_h; my++)
    for (int mx = 0; mx < (int)d->mb_w; mx++) cats_avc__deblock_mb(d, d->cur, mx, my);
}

/* ---- slice / picture / NAL driver ---- */
static inline int cats_avc__slice_data(cats_avc *d, cats_avc__br *b, const cats_avc__sh *h, const cats_avc__pps *pps)
{
  cats_avc__sl *s = (cats_avc__sl *)malloc(sizeof *s);
  if (!s) return CATS_ERR_NOMEM;
  memset(s->cf, 0, sizeof s->cf);
  s->b = b; s->h = h; s->pps = pps; s->sps = d->as;
  s->qp = pps->init_qp + h->qp_delta;
  s->cabac = (int)pps->cabac;
  s->last_dqp = 0;
  if (s->qp < 0 || s->qp > 51) { free(s); return CATS_ERR_DECODE; }
  s->slice_id = ++d->slice_num;
  if ((size_t)s->slice_id >= d->sparam_cap) {
    size_t cap = d->sparam_cap ? d->sparam_cap * 2 : 64;
    cats_avc__sparam *n = (cats_avc__sparam *)realloc(d->sparam, cap * sizeof *n);
    if (!n) { free(s); return CATS_ERR_NOMEM; }
    d->sparam = n; d->sparam_cap = cap;
  }
  d->sparam[s->slice_id].disable = (uint8_t)h->disable_deblock;
  d->sparam[s->slice_id].alpha = (int8_t)h->alpha_off;
  d->sparam[s->slice_id].beta = (int8_t)h->beta_off;
  cats_avc__level_scale(pps, s->ls4, s->ls8);
  int mb = (int)h->first_mb, rc = CATS_OK;
  if (s->cabac) {
    b->pos = (b->pos + 7) & ~(size_t)7;
    cats_avc__cab_init_ctx(s, h->type != 2, s->qp, h->cabac_init_idc);
    cats_avc__cab_start(s);
    for (;;) {
      if (mb >= (int)d->mbs) { rc = CATS_ERR_DECODE; break; }
      cats_avc__set_mb(d, s, mb);
      int skip = h->type != 2 && cats_avc__cab_skip(d, s);
      rc = cats_avc__macroblock(d, s, skip);
      cats_avc__cab_sync(s);
      if (rc || b->bad) { rc = rc ? rc : CATS_ERR_DECODE; break; }
      mb++;
      if (cats_avc__cab_term(s)) break;
    }
  } else {
    int more = 1;
    cats_avc__cavlc_init(&d->cavlc);
    while (more && !rc) {
      if (h->type != 2) {
        unsigned run = cats_avc__ue(b);
        if (b->bad) { rc = CATS_ERR_DECODE; break; }
        for (unsigned i = 0; i < run && !rc; i++, mb++) {
          if (mb >= (int)d->mbs) { rc = CATS_ERR_DECODE; break; }
          cats_avc__set_mb(d, s, mb);
          rc = cats_avc__macroblock(d, s, 1);
        }
        if (rc) break;
        if (run) more = cats_avc__more_data(b);
      }
      if (more) {
        if (mb >= (int)d->mbs) { rc = CATS_ERR_DECODE; break; }
        cats_avc__set_mb(d, s, mb);
        rc = cats_avc__macroblock(d, s, 0);
        mb++;
        more = cats_avc__more_data(b);
      }
    }
  }
  free(s);
  return rc;
}

static inline void cats_avc__flush_all(cats_avc *d)
{
  while (cats_avc__bump(d)) {}
}

static inline void cats_avc__finish_pic(cats_avc *d)
{
  if (!d->have_pic) return;
  d->have_pic = 0;
  cats_avc__deblock(d);
  cats_avc__mark(d, &d->prev_sh, d->cur);
  d->cur->used = 0;
  d->cur->pending = 1;
  d->cur = NULL;
  /* Baseline streams have no reordering; otherwise hold up to 16 frames */
  int window = d->as && d->as->profile == 66 ? 0 : 16;
  /* output order == decode order for poc type 2; a declared num_reorder_frames bounds the delay otherwise */
  if (d->as && d->as->poc_type == 2) window = 0;
  else if (d->as && d->as->has_reorder_limit) window = (int)d->as->max_reorder;
  if (d->as && d->use_vui_reorder) {
    /* AVC streams without a declared restriction usually need decode order
     * here, including single-image clients of the OpenH264 API. */
    window = d->as->has_reorder_limit ? (int)d->as->max_reorder : 0;
  }
  if (d->flush_next) { cats_avc__flush_all(d); d->flush_next = 0; }
  while (cats_avc__npending(d) > window) cats_avc__bump(d);
}

static inline int cats_avc__new_picture(const cats_avc__sh *a, const cats_avc__sh *b)
{
  return a->frame_num != b->frame_num || a->pps_id != b->pps_id || (!a->nal_ref_idc) != (!b->nal_ref_idc) ||
         a->idr != b->idr || (a->idr && a->idr_pic_id != b->idr_pic_id) || a->poc_lsb != b->poc_lsb ||
         a->delta_poc_bottom != b->delta_poc_bottom || a->delta_poc[0] != b->delta_poc[0] || a->delta_poc[1] != b->delta_poc[1];
}

static inline int cats_avc__slice_nal(cats_avc *d, const uint8_t *rbsp, size_t n, unsigned type, unsigned ref_idc)
{
  cats_avc__br b = {rbsp, n * 8, 0, 0};
  cats_avc__sh h;
  const cats_avc__pps *pps = NULL;
  cats_avc__br pk = b;
  cats_avc__ue(&pk); cats_avc__ue(&pk);
  unsigned pid = cats_avc__ue(&pk);
  if (pk.bad || pid > 255 || !d->pps[pid].valid) return CATS_ERR_FORMAT;
  const cats_avc__sps *sps = &d->sps[d->pps[pid].sps_id];
  if (!sps->valid) return CATS_ERR_FORMAT;
  const cats_avc__sps *prev_as = d->as;
  d->as = sps;
  int rc = cats_avc__parse_slice_header(&b, &h, type, ref_idc, sps, d->pps, &pps);
  if (rc) { d->as = prev_as; return rc; }
  if (d->have_pic && cats_avc__new_picture(&d->prev_sh, &h)) {
    d->as = prev_as;
    cats_avc__finish_pic(d);
    d->as = sps;
  }
  if (!d->have_pic) {
    if (h.idr) cats_avc__flush_all(d);
    rc = cats_avc__alloc(d, sps);
    if (rc) return rc;
    d->cur = cats_avc__new_pic(d);
    if (!d->cur) return CATS_ERR_NOMEM;
    d->cur->poc = cats_avc__poc(d, &h);
    d->cur->timestamp = d->input_timestamp;
    d->cur->width = sps->mb_w * 16 - 2 * (sps->crop_l + sps->crop_r);
    d->cur->height = sps->mb_h * 16 - 2 * (sps->crop_t + sps->crop_b);
    d->cur->crop_l = sps->crop_l;
    d->cur->crop_t = sps->crop_t;
    d->cur->matrix = sps->matrix;
    d->cur->full_range = sps->full_range;
    d->cur->frame_num = (int)h.frame_num;
    d->mb_kind = d->cur->kind;
    for (int l = 0; l < 2; l++) { d->mb_mv[l] = d->cur->mv[l]; d->mb_ref[l] = d->cur->ref[l]; d->mb_refpic[l] = d->cur->refpic[l]; }
    memset(d->mb_slice, 0, d->mbs * sizeof(int));
    d->slice_num = 0;
    d->have_pic = 1;
  }
  d->prev_sh = h;
  if (h.type != 2) {
    rc = cats_avc__build_lists(d, &h);
    if (rc) return rc;
  }
  return cats_avc__slice_data(d, &b, &h, pps);
}

/* Remove emulation prevention bytes. Returns the rbsp length. */
static inline size_t cats_avc__unescape(const uint8_t *src, size_t n, uint8_t *dst)
{
  size_t o = 0;
  int zeros = 0;
  for (size_t i = 0; i < n; i++) {
    if (zeros >= 2 && src[i] == 3) { zeros = 0; continue; }
    zeros = src[i] ? 0 : zeros + 1;
    dst[o++] = src[i];
  }
  return o;
}

static inline int cats_avc__nal(cats_avc *d, const uint8_t *nal, size_t n)
{
  if (n < 1 || (nal[0] & 0x80)) return CATS_OK;
  unsigned type = nal[0] & 31, ref = (nal[0] >> 5) & 3;
  if (type != 1 && type != 5 && type != 7 && type != 8 && type != 9) return CATS_OK;
  uint8_t *rb = (uint8_t *)malloc(n);
  if (!rb) return CATS_ERR_NOMEM;
  size_t rn = cats_avc__unescape(nal + 1, n - 1, rb);
  int rc = CATS_OK;
  if (type == 7 || type == 8 || type == 9) cats_avc__finish_pic(d);
  if (type == 7) {
    cats_avc__br b = {rb, rn * 8, 0, 0};
    cats_avc__sps s;
    rc = cats_avc__parse_sps(&b, &s);
    if (!rc && !b.bad) d->sps[s.id] = s;
    else if (!rc) rc = CATS_ERR_FORMAT;
  } else if (type == 8) {
    cats_avc__br b = {rb, rn * 8, 0, 0};
    cats_avc__pps p;
    rc = cats_avc__parse_pps(&b, &p, d->sps);
    if (!rc) d->pps[p.id] = p;
  } else if (type == 1 || type == 5) {
    rc = cats_avc__slice_nal(d, rb, rn, type, ref);
  }
  free(rb);
  return rc;
}

static inline int cats_avc_extradata(cats_avc *d, const uint8_t *avcc, size_t n)
{
  if (!d || !avcc || n < 7 || avcc[0] != 1) return CATS_ERR_FORMAT;
  d->nal_len = (avcc[4] & 3u) + 1u;
  size_t pos = 5;
  unsigned ns = avcc[pos++] & 31u;
  int rc = CATS_OK;
  for (int pass = 0; pass < 2; pass++) {
    for (unsigned i = 0; i < ns; i++) {
      if (pos + 2 > n) return CATS_ERR_FORMAT;
      size_t l = ((size_t)avcc[pos] << 8) | avcc[pos + 1];
      pos += 2;
      if (pos + l > n) return CATS_ERR_FORMAT;
      int r = cats_avc__nal(d, avcc + pos, l);
      if (r && !rc) rc = r;
      pos += l;
    }
    if (!pass) { if (pos >= n) break; ns = avcc[pos++]; }
  }
  return rc;
}

/* nal_len == 0: Annex B; otherwise length-prefixed NAL units of that prefix size. */
static inline int cats_avc_decode(cats_avc *d, const uint8_t *data, size_t n, unsigned nal_len, cats_avc_frame_fn cb, void *user)
{
  if (!d || !data) return CATS_ERR_ARG;
  d->cb = cb; d->user = user;
  int rc = CATS_OK;
  if (nal_len) {
    size_t pos = 0;
    while (pos + nal_len <= n && !d->stop) {
      size_t l = 0;
      for (unsigned i = 0; i < nal_len; i++) l = (l << 8) | data[pos + i];
      pos += nal_len;
      if (l > n - pos) { rc = rc ? rc : CATS_ERR_FORMAT; break; }
      int r = cats_avc__nal(d, data + pos, l);
      if (r && !rc) rc = r;
      pos += l;
    }
  } else {
    size_t i = 0;
    while (i + 3 <= n && !(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1)) i++;
    while (i + 3 <= n && !d->stop) {
      size_t start = i + 3, e = start;
      while (e + 3 <= n && !(data[e] == 0 && data[e + 1] == 0 && (data[e + 2] == 1 || data[e + 2] == 0))) e++;
      size_t end = e + 3 <= n ? e : n;
      size_t stop = end;
      while (stop > start && data[stop - 1] == 0) stop--;
      int r = cats_avc__nal(d, data + start, stop - start);
      if (r && !rc) rc = r;
      i = end;
      while (i + 3 <= n && !(data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1)) i++;
    }
  }
  return rc;
}

static inline int cats_avc_flush(cats_avc *d, cats_avc_frame_fn cb, void *user)
{
  if (!d) return CATS_ERR_ARG;
  d->cb = cb; d->user = user;
  cats_avc__finish_pic(d);
  cats_avc__flush_all(d);
  return CATS_OK;
}

/* MP4 sample tables -> Annex B, keeping every NAL unit of every sample. */
static inline int cats_avc__mp4_collect(const uint8_t *input, const cats_h264__mp4_track *video,
                                        const cats_h264__mp4_span1474 *data, size_t data_count, cats_h264__mp4_buf1474 *es)
{
  uint32_t sample = 0, run = 0;
  if (cats_h264__mp4_append_nal(es, video->sps.p, video->sps.n) || cats_h264__mp4_append_nal(es, video->pps.p, video->pps.n)) return -1;
  for (uint32_t chunk = 0; chunk < video->chunk_count; ++chunk) {
    const uint8_t *mapping = video->chunks.p + 8 + (size_t)run * 12;
    if (run + 1 < video->runs && cats_h264__mp4_word(mapping + 12) == chunk + 1) { ++run; mapping += 12; }
    uint32_t count = cats_h264__mp4_word(mapping + 4);
    if (count > video->count - sample) return -1;
    uint64_t offset = cats_h264__mp4_read1474(video->offsets.p + 8 + (size_t)chunk * video->offset_bytes, video->offset_bytes);
    size_t m = 0, pos = 0;
    for (; m < data_count; ++m) {
      size_t begin = (size_t)(data[m].p - input);
      if (offset >= begin && offset - begin < data[m].n) { pos = (size_t)(offset - begin); break; }
    }
    if (m == data_count) return -1;
    for (uint32_t i = 0; i < count; ++i, ++sample) {
      size_t size = video->fixed ? video->fixed : cats_h264__mp4_word(video->sizes.p + 12 + (size_t)sample * 4);
      if (!size || size > data[m].n - pos) return -1;
      cats_h264__mp4_span1474 smp = {data[m].p + pos, size}, nal;
      size_t off = 0;
      while (off < smp.n) {
        if (cats_h264__mp4_read_nal(smp, video->nal_bytes, &off, &nal) || !nal.n) return -1;
        if (cats_h264__mp4_append_nal(es, nal.p, nal.n)) return -1;
      }
      pos += size;
    }
  }
  return sample == video->count ? 0 : -1;
}

/* ---- cats_video front end: Annex B or local MP4 (cf. cats_h264_video_decode) ---- */
/* Optional decode window for cats_avc_video_decode: stop after this many seconds / frames (0 = no limit). */
static double cats_avc__limit_s;
static size_t cats_avc__limit_n;
static inline void cats_avc_set_limit(double seconds, size_t frames)
{
  cats_avc__limit_s = seconds > 0 ? seconds : 0;
  cats_avc__limit_n = frames;
}

typedef struct {
  cats_video *out;
  size_t cap, bytes;
  uint8_t *i420;
  int err;
  cats_avc *d;
  double fps;
} cats_avc__vsink;

/* 4:2:0 frame -> RGBA (same arithmetic as cats__planar_to_rgba, without the intermediate copy). */
static inline void cats_avc_frame_to_rgba(const cats_avc_frame *f, uint8_t *rgba)
{
  for (unsigned y = 0; y < f->height; y++) {
    const uint8_t *py = f->plane[0] + (size_t)y * f->stride[0];
    const uint8_t *pu = f->plane[1] + (size_t)(y >> 1) * f->stride[1];
    const uint8_t *pv = f->plane[2] + (size_t)(y >> 1) * f->stride[2];
    uint8_t *o = rgba + (size_t)y * f->width * 4;
    unsigned x0 = 0;
#ifdef CATS_AVC_SIMD
    {
      const __m128i zero = _mm_setzero_si128(), c128 = _mm_set1_epi16(128), ones = _mm_set1_epi16(1), rnd = _mm_set1_epi32(128), alpha = _mm_set1_epi8((char)255);
      const __m128i kRY = _mm_set1_epi32((409 << 16) | 298), kGY = _mm_set1_epi32((int)(((unsigned)(uint16_t)-100 << 16) | 298u)), kGV = _mm_set1_epi32((128 << 16) | (uint16_t)-208), kBY = _mm_set1_epi32((516 << 16) | 298);
      for (; x0 + 8 <= f->width; x0 += 8) {
        int ui, vi;
        memcpy(&ui, pu + (x0 >> 1), 4);
        memcpy(&vi, pv + (x0 >> 1), 4);
        __m128i u4 = _mm_cvtsi32_si128(ui), v4 = _mm_cvtsi32_si128(vi);
        __m128i Y = _mm_unpacklo_epi8(_mm_subs_epu8(_mm_loadl_epi64((const __m128i *)(py + x0)), _mm_set1_epi8(16)), zero);
        __m128i U = _mm_sub_epi16(_mm_unpacklo_epi8(_mm_unpacklo_epi8(u4, u4), zero), c128), V = _mm_sub_epi16(_mm_unpacklo_epi8(_mm_unpacklo_epi8(v4, v4), zero), c128);
        __m128i rl = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi16(Y, V), kRY), rnd), 8), rh = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpackhi_epi16(Y, V), kRY), rnd), 8);
        __m128i gl = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi16(Y, U), kGY), _mm_madd_epi16(_mm_unpacklo_epi16(V, ones), kGV)), 8);
        __m128i gh = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpackhi_epi16(Y, U), kGY), _mm_madd_epi16(_mm_unpackhi_epi16(V, ones), kGV)), 8);
        __m128i bl = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpacklo_epi16(Y, U), kBY), rnd), 8), bh = _mm_srai_epi32(_mm_add_epi32(_mm_madd_epi16(_mm_unpackhi_epi16(Y, U), kBY), rnd), 8);
        __m128i R = _mm_packus_epi16(_mm_packs_epi32(rl, rh), zero), G = _mm_packus_epi16(_mm_packs_epi32(gl, gh), zero), B = _mm_packus_epi16(_mm_packs_epi32(bl, bh), zero);
        __m128i rg = _mm_unpacklo_epi8(R, G), ba = _mm_unpacklo_epi8(B, alpha);
        _mm_storeu_si128((__m128i *)(o + x0 * 4), _mm_unpacklo_epi16(rg, ba));
        _mm_storeu_si128((__m128i *)(o + x0 * 4 + 16), _mm_unpackhi_epi16(rg, ba));
      }
    }
    o += (size_t)x0 * 4;
#endif
    for (unsigned x = x0; x < f->width; x += 2) {
      int U = pu[x >> 1] - 128, V = pv[x >> 1] - 128;
      int rv = 409 * V + 128, guv = -100 * U - 208 * V + 128, bu = 516 * U + 128;
      for (unsigned k = 0; k < 2 && x + k < f->width; k++, o += 4) {
        int Y = py[x + k] - 16, r, g, b;
        if (Y < 0) Y = 0;
        Y *= 298;
        r = (Y + rv) >> 8;
        g = (Y + guv) >> 8;
        b = (Y + bu) >> 8;
        o[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
        o[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
        o[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
        o[3] = 255;
      }
    }
  }
}

static inline void cats_avc__vframe(void *user, const cats_avc_frame *f)
{
  cats_avc__vsink *k = (cats_avc__vsink *)user;
  if (k->err || k->d->stop) return;
  if (!k->out->width) {
    k->out->width = f->width;
    k->out->height = f->height;
  } else if (k->out->width != f->width || k->out->height != f->height) {
    k->err = CATS_ERR_DECODE;
    return;
  }
  size_t px = (size_t)f->width * f->height, fb = px * 4;
  if ((f->width & 1) || (f->height & 1) || k->out->frames >= k->cap) { k->err = CATS_ERR_DECODE; return; }
  if (k->bytes + fb > ((size_t)1 << 29)) { k->err = CATS_ERR_DECODE; return; }
  uint8_t *n = (uint8_t *)realloc(k->out->rgba, k->bytes + fb);
  if (!n) { k->err = CATS_ERR_NOMEM; return; }
  k->out->rgba = n;
  cats_avc_frame_to_rgba(f, n + k->bytes);
  k->bytes += fb;
  k->out->frames++;
  if ((cats_avc__limit_n && k->out->frames >= cats_avc__limit_n) ||
      (cats_avc__limit_s > 0 && (double)k->out->frames >= cats_avc__limit_s * k->fps + 1e-6))
    k->d->stop = 1;
}

static inline int cats_avc_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  const uint8_t *es = src;
  size_t es_n = n;
  uint32_t fps_num = 25, fps_den = 1;
  cats_h264__mp4_buf1474 buf = {0};
  size_t first = 0, shown = 0;
  int mp4 = 0;
  if (n >= 8 && !memcmp(src + 4, "ftyp", 4)) {
    cats_h264__mp4_span1474 file = {src, n}, movie = {0}, data[64], track = {0};
    size_t position = 0, dc = 0;
    while (position < n) {
      cats_h264__mp4_span1474 box;
      const uint8_t *tag;
      if (cats_h264__mp4_box_next(file, &position, &box, &tag)) return CATS_ERR_FORMAT;
      if (!memcmp(tag, "moov", 4)) { if (movie.p) return CATS_ERR_FORMAT; movie = box; }
      else if (!memcmp(tag, "mdat", 4)) { /* back-to-back mdat boxes are merged (interleaved files have hundreds) */
        if (dc && data[dc-1].p + data[dc-1].n < box.p && box.p - (data[dc-1].p + data[dc-1].n) <= 16) data[dc-1].n = (size_t)(box.p - data[dc-1].p) + box.n;
        else { if (dc >= 64) return CATS_ERR_FORMAT; data[dc++] = box; } }
      else if (!memcmp(tag, "moof", 4)) return CATS_ERR_UNSUPPORTED;
    }
    cats_h264__mp4_track video = {0};
    if (!movie.p || !dc) return CATS_ERR_FORMAT;
    int rc = cats_h264__mp4_video_track(movie, SIZE_MAX / 8, &video, &track);
    if (rc) return CATS_ERR_DECODE;
    if (cats_h264__mp4_edit_window(movie, track, &video, &first, &shown)) { first = 0; shown = video.count; }
    if (cats_avc__mp4_collect(src, &video, data, dc, &buf)) { free(buf.p); return CATS_ERR_DECODE; }
    es = buf.p; es_n = buf.n;
    fps_num = video.rate; fps_den = video.delta;
    mp4 = 1;
  }
  cats_avc *d = cats_avc_new();
  if (!d) { free(buf.p); return CATS_ERR_NOMEM; }
  cats_avc__vsink k = {out, (size_t)1 << 20, 0, NULL, 0, d, fps_den ? (double)fps_num / fps_den : 25.0};
  int rc = cats_avc_decode(d, es, es_n, 0, cats_avc__vframe, &k);
  cats_avc_flush(d, cats_avc__vframe, &k);
  cats_avc_free(d);
  free(buf.p);
  free(k.i420);
  if (k.err) rc = k.err;
  if (rc || !out->frames) {
    free(out->rgba);
    memset(out, 0, sizeof *out);
    return rc ? rc : CATS_ERR_DECODE;
  }
  if (mp4 && first + 1 <= out->frames && shown && first + shown <= out->frames && (first || shown != out->frames)) {
    size_t fb = (size_t)out->width * out->height * 4;
    if (first) memmove(out->rgba, out->rgba + first * fb, shown * fb);
    out->frames = shown;
  }
  out->fps_num = fps_num ? fps_num : 25;
  out->fps_den = fps_den ? fps_den : 1;
  return CATS_OK;
}

/* Prefer the native fast path for its own streams and fall back to general AVC. */
static inline int cats_h264_file_decode(const uint8_t *data, size_t n, cats_video *video)
{
  int ret = cats_h264_video_decode(data, n, video);
  if (!ret || ret == CATS_ERR_NOMEM || !data || !n) return ret;
  int avc = cats_avc_video_decode(data, n, video);
  return avc == CATS_OK || avc == CATS_ERR_NOMEM ? avc : ret;
}

/* ---- Streaming MP4 AVC decode ----
 * Incremental counterpart of cats_avc_video_decode for local, non-fragmented MP4: only the sample tables
 * are parsed at open and frames are decoded on demand (O(1) memory).
 *   cats_m4s_video *v = cats_m4s_video_open(file, n);        // NULL if there is no AVC track
 *   cats_m4s_video_get(v, display_frame, rgba);              // RGBA, width*height*4; restarts at the
 *                                                            // previous IDR for backward/far seeks
 * Sequential forward access is incremental; skipped frames are decoded but not converted. */
#define CATS_M4S_VIDEO_RING 24      /* > the 16-frame reorder window: a flush at an IDR emits a burst */
typedef struct {
  const uint8_t *file;
  cats_h264__mp4_track tr;
  const uint8_t **sp;           /* per-sample data */
  uint32_t *sn;
  uint8_t *key;                 /* per-sample: contains an IDR slice */
  uint32_t count;               /* samples in decode order */
  size_t first, shown;          /* edit window: display frames [first, first+shown) */
  unsigned width, height;
  uint32_t fps_num, fps_den;
  cats_avc *d;
  uint32_t next;                /* next sample to feed */
  uint64_t out_idx;             /* decoder-order display index of the next emitted frame */
  /* per-request state used by the callback */
  uint64_t want;
  uint8_t *dst;
  int got;
  /* Frames emitted ahead of `want` by one decode call (reorder delay) are kept so that sequential access never
   * has to restart at the previous keyframe. */
  uint8_t *ring[CATS_M4S_VIDEO_RING];
  uint64_t ridx[CATS_M4S_VIDEO_RING];
  uint8_t rok[CATS_M4S_VIDEO_RING];
  /* transport stream input: access units are runs of file segments (sp/sn unused) */
  cats_ts *ts;
  uint8_t *gbuf;
  size_t gcap;
  /* mkv header stripping: bytes removed from the front of every block */
  uint8_t strip[16];
  unsigned strip_n;
} cats_m4s_video;

static inline void cats_m4s_video_close(cats_m4s_video *v)
{
  if (!v) return;
  if (v->d) cats_avc_free(v->d);
  free(v->sp); free(v->sn); free(v->key);
  cats_ts_free(v->ts); free(v->gbuf);
  for (int i = 0; i < CATS_M4S_VIDEO_RING; i++) free(v->ring[i]);
  free(v);
}

static inline uint64_t cats_m4s_video_frames(const cats_m4s_video *v) { return v->shown; }

static inline void cats_m4s_video__cb(void *user, const cats_avc_frame *f)
{
  cats_m4s_video *v = (cats_m4s_video *)user;
  uint64_t idx = v->out_idx++;
  if (!v->dst || idx < v->want || idx >= v->want + CATS_M4S_VIDEO_RING || f->width != v->width || f->height != v->height) return;
  unsigned s = (unsigned)(idx % CATS_M4S_VIDEO_RING);
  if (!v->ring[s]) {
    v->ring[s] = (uint8_t *)malloc((size_t)v->width * v->height + 2 * (size_t)((v->width + 1) / 2) * ((v->height + 1) / 2));
    if (!v->ring[s]) return;
  }
  {
    unsigned cw = (v->width + 1) / 2, ch = (v->height + 1) / 2;
    uint8_t *d0 = v->ring[s], *d1 = d0 + (size_t)v->width * v->height, *d2 = d1 + (size_t)cw * ch;
    for (unsigned y = 0; y < v->height; y++) memcpy(d0 + (size_t)y * v->width, f->plane[0] + y * f->stride[0], v->width);
    for (unsigned y = 0; y < ch; y++) {
      memcpy(d1 + (size_t)y * cw, f->plane[1] + y * f->stride[1], cw);
      memcpy(d2 + (size_t)y * cw, f->plane[2] + y * f->stride[2], cw);
    }
  }
  v->ridx[s] = idx;
  v->rok[s] = 1;
  if (idx == v->want) v->got = 1;
}

static inline int cats_m4s_video__ring_rgba(cats_m4s_video *v, unsigned s, uint8_t *rgba)
{
  unsigned cw = (v->width + 1) / 2, ch = (v->height + 1) / 2;
  cats_avc_frame f;
  f.width = v->width; f.height = v->height;
  f.plane[0] = v->ring[s];
  f.plane[1] = f.plane[0] + (size_t)v->width * v->height;
  f.plane[2] = f.plane[1] + (size_t)cw * ch;
  f.stride[0] = v->width; f.stride[1] = f.stride[2] = cw;
  f.poc = 0; f.timestamp = 0; f.matrix = 2; f.full_range = 0;
  cats_avc_frame_to_rgba(&f, rgba);
  return 0;
}

static inline int cats_m4s_video__feed_ps(cats_m4s_video *v)
{
  if (v->ts) return 0;                   /* parameter sets travel in-band in a transport stream */
  size_t n = v->tr.sps.n + v->tr.pps.n + 8;
  uint8_t *b = (uint8_t *)malloc(n);
  if (!b) return -1;
  static const uint8_t sc[4] = {0, 0, 0, 1};
  memcpy(b, sc, 4);
  memcpy(b + 4, v->tr.sps.p, v->tr.sps.n);
  memcpy(b + 4 + v->tr.sps.n, sc, 4);
  memcpy(b + 8 + v->tr.sps.n, v->tr.pps.p, v->tr.pps.n);
  v->dst = NULL;
  int rc = cats_avc_decode(v->d, b, n, 0, cats_m4s_video__cb, v);
  free(b);
  return rc;
}

/* Restart decoding at sample `k` (must be a keyframe). */
static inline int cats_m4s_video__reset(cats_m4s_video *v, uint32_t k)
{
  if (v->d) cats_avc_free(v->d);
  v->d = cats_avc_new();
  if (!v->d) return -1;
  v->next = k;
  memset(v->rok, 0, sizeof v->rok);
  v->out_idx = k;            /* display index of an IDR == its decode index */
  if (cats_m4s_video__feed_ps(v)) return -1;
  v->out_idx = k;
  return 0;
}

/* Concatenates the segments of transport-stream access unit k into v->gbuf (at most `limit` bytes if non-zero). */
static inline const uint8_t *cats_m4s_video__gather(cats_m4s_video *v, uint32_t k, size_t *n, size_t limit)
{
  const cats_ts *t = v->ts;
  size_t total = 0;
  for (uint32_t s = t->au[k]; s < t->au[k + 1]; s++) total += t->seg[s].len;
  if (limit && total > limit) total = limit;
  if (total > v->gcap) {
    uint8_t *b = (uint8_t *)realloc(v->gbuf, total + total / 2);
    if (!b) return NULL;
    v->gbuf = b; v->gcap = total + total / 2;
  }
  size_t o = 0;
  for (uint32_t s = t->au[k]; s < t->au[k + 1] && o < total; s++) {
    size_t l = t->seg[s].len;
    if (l > total - o) l = total - o;
    memcpy(v->gbuf + o, t->file + t->seg[s].off, l);
    o += l;
  }
  *n = total;
  return v->gbuf;
}

/* Feed sample k to the decoder. mkv header stripping removed the first bytes of every block; they are put back
 * in a per-frame temporary copy (the file itself is mapped read-only). */
static inline int cats_m4s_video__decode_sample(cats_m4s_video *v, uint32_t k, cats_avc_frame_fn cb, void *user)
{
  if (!v->strip_n) return cats_avc_decode(v->d, v->sp[k], v->sn[k], v->tr.nal_bytes, cb, user);
  size_t n = v->strip_n + v->sn[k];
  if (n > v->gcap) {
    uint8_t *t = (uint8_t *)realloc(v->gbuf, n + 65536);
    if (!t) return -1;
    v->gbuf = t; v->gcap = n + 65536;
  }
  memcpy(v->gbuf, v->strip, v->strip_n);
  memcpy(v->gbuf + v->strip_n, v->sp[k], v->sn[k]);
  return cats_avc_decode(v->d, v->gbuf, n, v->tr.nal_bytes, cb, user);
}

/* Display index of the first keyframe at or after `frame`, or -1. A decoder that cannot keep up can jump there. */
static inline int64_t cats_m4s_video_next_key(const cats_m4s_video *v, uint64_t frame)
{
  for (uint64_t k = frame + v->first; k < v->count; k++)
    if (v->key[k]) return (int64_t)(k - v->first);
  return -1;
}

/* Decode display frame `frame` (0-based, after the edit window) into rgba (width*height*4).
 * Sequential forward access is incremental; anything else restarts at the previous keyframe.
 * Returns 0 on success. */
static inline int cats_m4s_video_get(cats_m4s_video *v, uint64_t frame, uint8_t *rgba)
{
  if (frame >= v->shown) return -1;
  uint64_t want = frame + v->first;
  uint32_t kf = (uint32_t)(want < v->count ? want : v->count - 1);
  while (kf > 0 && !v->key[kf]) kf--;
  unsigned s = (unsigned)(want % CATS_M4S_VIDEO_RING);
  if (v->rok[s] && v->ridx[s] == want) return cats_m4s_video__ring_rgba(v, s, rgba);
  if (!v->d || want < v->out_idx || kf > v->out_idx) {
    if (cats_m4s_video__reset(v, kf)) return -1;
  }
  v->want = want;
  v->dst = rgba;
  v->got = 0;
  while (!v->got && v->next < v->count) {
    uint32_t k = v->next++;
    if (v->ts) {
      size_t n = 0;
      const uint8_t *p = cats_m4s_video__gather(v, k, &n, 0);
      if (p) cats_avc_decode(v->d, p, n, 0, cats_m4s_video__cb, v);
    } else
      cats_m4s_video__decode_sample(v, k, cats_m4s_video__cb, v);
  }
  if (!v->got) cats_avc_flush(v->d, cats_m4s_video__cb, v);
  v->dst = NULL;
  if (!v->got) return -1;
  return cats_m4s_video__ring_rgba(v, s, rgba);
}

static inline cats_m4s_video *cats_m4s_video_open(const uint8_t *src, size_t n)
{
  if (!src || n < 16 || memcmp(src + 4, "ftyp", 4)) return NULL;
  cats_h264__mp4_span1474 file = {src, n}, movie = {0}, data[64], track = {0};
  size_t position = 0, dc = 0;
  while (position < n) {
    cats_h264__mp4_span1474 box;
    const uint8_t *tag;
    if (cats_h264__mp4_box_next(file, &position, &box, &tag)) { if (movie.p && dc) break; return NULL; }   /* trailing junk after the last box */
    if (!memcmp(tag, "moov", 4)) { if (movie.p) return NULL; movie = box; }
    else if (!memcmp(tag, "mdat", 4)) { /* back-to-back mdat boxes are merged */
      if (dc && data[dc-1].p + data[dc-1].n < box.p && box.p - (data[dc-1].p + data[dc-1].n) <= 16) data[dc-1].n = (size_t)(box.p - data[dc-1].p) + box.n;
        else { if (dc >= 64) return NULL; data[dc++] = box; } }
    else if (!memcmp(tag, "moof", 4)) return NULL;
  }
  if (!movie.p || !dc) return NULL;
  cats_m4s_video *v = (cats_m4s_video *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->file = src;
  v->tr.lenient = 1;
  if (cats_h264__mp4_video_track(movie, SIZE_MAX / 8, &v->tr, &track)) goto fail;
  cats_h264__mp4_track *t = &v->tr;
  v->count = t->count;
  if (!v->count) goto fail;
  v->sp = (const uint8_t **)malloc((size_t)v->count * sizeof *v->sp);
  v->sn = (uint32_t *)malloc((size_t)v->count * sizeof *v->sn);
  v->key = (uint8_t *)calloc(v->count, 1);
  if (!v->sp || !v->sn || !v->key) goto fail;
  uint32_t sample = 0, run = 0;
  for (uint32_t chunk = 0; chunk < t->chunk_count; ++chunk) {
    const uint8_t *mapping = t->chunks.p + 8 + (size_t)run * 12;
    if (run + 1 < t->runs && cats_h264__mp4_word(mapping + 12) == chunk + 1) { ++run; mapping += 12; }
    uint32_t cnt = cats_h264__mp4_word(mapping + 4);
    if (cnt > t->count - sample) goto fail;
    uint64_t offset = cats_h264__mp4_read1474(t->offsets.p + 8 + (size_t)chunk * t->offset_bytes, t->offset_bytes);
    size_t m = 0, pos = 0;
    for (; m < dc; ++m) {
      size_t begin = (size_t)(data[m].p - src);
      if (offset >= begin && offset - begin < data[m].n) { pos = (size_t)(offset - begin); break; }
    }
    if (m == dc) goto fail;
    for (uint32_t i = 0; i < cnt; ++i, ++sample) {
      size_t size = t->fixed ? t->fixed : cats_h264__mp4_word(t->sizes.p + 12 + (size_t)sample * 4);
      if (!size || size > data[m].n - pos) goto fail;
      v->sp[sample] = data[m].p + pos;
      v->sn[sample] = (uint32_t)size;
      /* keyframe: any NAL of type 5 */
      size_t o = 0;
      while (o + t->nal_bytes <= size) {
        size_t l = 0;
        for (unsigned b = 0; b < t->nal_bytes; b++) l = (l << 8) | v->sp[sample][o + b];
        o += t->nal_bytes;
        if (l == 0 || l > size - o) break;
        if ((v->sp[sample][o] & 31) == 5) { v->key[sample] = 1; break; }
        o += l;
      }
      pos += size;
    }
  }
  if (sample != t->count) goto fail;
  v->key[0] = 1;
  v->width = t->width;
  v->height = t->height;
  v->fps_num = t->rate ? t->rate : 25;
  v->fps_den = t->delta ? t->delta : 1;
  v->first = 0;
  v->shown = v->count;
  size_t first = 0, shown = 0;
  if (!cats_h264__mp4_edit_window(movie, track, t, &first, &shown) && shown && first < v->count && first + shown <= v->count) {
    v->first = first;
    v->shown = shown;
  }
  return v;
fail:
  cats_m4s_video_close(v);
  return NULL;
}

/* Streaming H.264 from an MPEG-2 transport stream (see cats_ts.h): takes the video access units out of `t`
 * (t->seg/au/pts are cleared on success; t->file must stay mapped). NULL if there is no decodable H.264. */
typedef struct { unsigned w, h; int got; } cats_m4s_video__probe;
static inline void cats_m4s_video__probe_cb(void *user, const cats_avc_frame *f)
{
  cats_m4s_video__probe *p = (cats_m4s_video__probe *)user;
  if (!p->got) { p->w = f->width; p->h = f->height; p->got = 1; }
}
static inline int cats_m4s_video__cmp64(const void *a, const void *b)
{
  int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
  return x < y ? -1 : x > y;
}

static inline cats_m4s_video *cats_m4s_video_open_ts(cats_ts *t)
{
  if (!t || t->count < 2 || !t->seg) return NULL;
  cats_m4s_video *v = (cats_m4s_video *)calloc(1, sizeof *v);
  if (!v) return NULL;
  v->file = t->file;
  v->count = (uint32_t)t->count;
  v->key = (uint8_t *)calloc(v->count, 1);
  if (!v->key) goto fail;
  /* the view of t that the gather helper uses (borrowed until the move below) */
  cats_ts view = *t;
  v->ts = &view;
  for (uint32_t k = 0; k < v->count; k++) {
    size_t n = 0;
    const uint8_t *p = cats_m4s_video__gather(v, k, &n, 4096);
    int sps = 0, idr = 0;
    for (size_t i = 0; p && i + 4 < n; i++)
      if (!p[i] && !p[i + 1] && p[i + 2] == 1) {
        unsigned ty = p[i + 3] & 31;
        if (ty == 7) sps = 1;
        else if (ty == 5) idr = 1;
        i += 2;
      }
    v->key[k] = sps && idr;
  }
  uint32_t first = 0;
  while (first < v->count && !v->key[first]) first++;
  if (first >= v->count) goto fail;
  /* frame size: decode the first keyframe */
  {
    cats_m4s_video__probe pr = {0, 0, 0};
    cats_avc *d = cats_avc_new();
    size_t n = 0;
    const uint8_t *p = d ? cats_m4s_video__gather(v, first, &n, 0) : NULL;
    if (p) {
      cats_avc_decode(d, p, n, 0, cats_m4s_video__probe_cb, &pr);
      if (!pr.got) cats_avc_flush(d, cats_m4s_video__probe_cb, &pr);
    }
    if (d) cats_avc_free(d);
    if (!pr.got || !pr.w || !pr.h) goto fail;
    v->width = pr.w;
    v->height = pr.h;
  }
  /* frame rate: smallest positive presentation-time step among the first AUs */
  {
    size_t m = v->count < 256 ? v->count : 256, c = 0;
    int64_t tmp[256], best = 0;
    for (size_t i = 0; i < m; i++) if (t->pts[i] >= 0) tmp[c++] = t->pts[i];
    qsort(tmp, c, sizeof *tmp, cats_m4s_video__cmp64);
    for (size_t i = 1; i < c; i++) {
      int64_t d = tmp[i] - tmp[i - 1];
      if (d > 0 && (!best || d < best)) best = d;
    }
    if (best < 900 || best > 9000) best = 3003;   /* 29.97 fps */
    v->fps_num = 90000;
    v->fps_den = (uint32_t)best;
  }
  v->ts = NULL;
  free(v->gbuf);
  v->gbuf = NULL; v->gcap = 0;
  v->ts = (cats_ts *)calloc(1, sizeof *v->ts);
  if (!v->ts) goto fail;
  *v->ts = *t;
  t->seg = NULL; t->au = NULL; t->pts = NULL; t->nseg = t->cseg = t->count = t->cau = 0;
  v->first = first;
  v->shown = v->count - first;
  return v;
fail:
  if (v->ts == &view) v->ts = NULL;
  cats_m4s_video_close(v);
  return NULL;
}

/* Streaming H.264 from a Matroska file (V_MPEG4/ISO/AVC track, see cats_mkv.h). NULL if there is none. */
static inline cats_m4s_video *cats_m4s_video_open_mkv(const cats_mkv *m)
{
  if (!m || m->vnum < 0 || m->vn < 2 || !m->vpriv || m->vpriv_n < 9 || m->vpriv[0] != 1) return NULL;
  cats_m4s_video *v = (cats_m4s_video *)calloc(1, sizeof *v);
  if (!v) return NULL;
  const uint8_t *c = m->vpriv, *e = c + m->vpriv_n;
  v->file = m->file;
  v->tr.nal_bytes = (c[4] & 3) + 1u;
  if ((c[5] & 31) < 1) goto fail;
  size_t sl = (size_t)c[6] << 8 | c[7];
  if (8 + sl + 3 > m->vpriv_n) goto fail;
  v->tr.sps.p = c + 8; v->tr.sps.n = sl;
  const uint8_t *q = c + 8 + sl;
  if (q[0] < 1 || q + 3 > e) goto fail;
  size_t pl = (size_t)q[1] << 8 | q[2];
  if (q + 3 + pl > e) goto fail;
  v->tr.pps.p = q + 3; v->tr.pps.n = pl;
  if (m->vstrip_n > sizeof v->strip) goto fail;
  if (m->vstrip_n) { memcpy(v->strip, m->vstrip, m->vstrip_n); v->strip_n = (unsigned)m->vstrip_n; }
  v->count = (uint32_t)m->vn;
  v->sp = (const uint8_t **)malloc((size_t)v->count * sizeof *v->sp);
  v->sn = (uint32_t *)malloc((size_t)v->count * sizeof *v->sn);
  v->key = (uint8_t *)calloc(v->count, 1);
  if (!v->sp || !v->sn || !v->key) goto fail;
  for (uint32_t k = 0; k < v->count; k++) {
    v->sp[k] = m->vp[k].p;
    v->sn[k] = m->vp[k].n;
    size_t o = 0, sn = v->strip_n, size = v->sn[k] + sn;     /* offsets include the stripped prefix */
#define CATS_MKV_B(i) ((i) < sn ? v->strip[i] : v->sp[k][(i) - sn])
    while (o + v->tr.nal_bytes <= size) {
      size_t l = 0;
      for (unsigned b = 0; b < v->tr.nal_bytes; b++) l = (l << 8) | CATS_MKV_B(o + b);
      o += v->tr.nal_bytes;
      if (l == 0 || l > size - o) break;
      if ((CATS_MKV_B(o) & 31) == 5) { v->key[k] = 1; break; }
      o += l;
    }
#undef CATS_MKV_B
  }
  uint32_t first = 0;
  while (first < v->count && !v->key[first]) first++;
  if (first >= v->count) goto fail;
  {
    cats_m4s_video__probe pr = {0, 0, 0};
    cats_avc *d = cats_avc_new();
    if (!d) goto fail;
    v->d = d;
    v->dst = NULL;
    if (!cats_m4s_video__feed_ps(v)) {
      cats_m4s_video__decode_sample(v, first, cats_m4s_video__probe_cb, &pr);
      if (!pr.got) cats_avc_flush(d, cats_m4s_video__probe_cb, &pr);
    }
    cats_avc_free(d);
    v->d = NULL;
    if (!pr.got || !pr.w || !pr.h) goto fail;
    v->width = pr.w; v->height = pr.h;
  }
  if (m->vdur) {
    v->fps_num = 1000000000u; v->fps_den = (uint32_t)m->vdur;
  } else {
    size_t cnt = v->count < 256 ? v->count : 256, nt = 0;
    int64_t tmp[256], best = 0;
    for (size_t i = 0; i < cnt; i++) tmp[nt++] = m->vp[i].ts;
    qsort(tmp, nt, sizeof *tmp, cats_m4s_video__cmp64);
    for (size_t i = 1; i < nt; i++) { int64_t d = tmp[i] - tmp[i - 1]; if (d > 0 && (!best || d < best)) best = d; }
    uint64_t ns = best ? (uint64_t)best * m->tscale : 33366667u;
    if (ns < 8000000u || ns > 200000000u) ns = 33366667u;
    v->fps_num = 1000000000u; v->fps_den = (uint32_t)ns;
  }
  v->first = first;
  v->shown = v->count - first;
  return v;
fail:
  cats_m4s_video_close(v);
  return NULL;
}

#endif /* CATS_AVC_H */
