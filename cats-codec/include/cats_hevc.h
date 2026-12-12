/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Standalone HEVC/H.265 Main, Main10 and Range Extensions I/P and low-delay B encoder.
 * C99/C++11; planar 400/420/422/444 at 8/10/12 bits.
 * ITU-T H.265 clauses 7, 8.4, 8.6, 8.7, 9.3, Annexes A, B and E.
 * Arbitrary image content: integer DST/DCT, scalar quantization, CABAC.
 * Optional exact lossless transquant bypass; rare PCM entropy-limit fallback.
 * Periodic IDR, optional even-pixel or quarter-luma-sample motion;
 * optional two-picture short-term history with per-slice or per-CU selection.
 * Optional scene-cut IDR insertion; profile-specific Annex A level budgets.
 * Optional normative luma/chroma deblocking followed by CTU-adaptive SAO.
 * Joint filter RD: derive distinct SAO maps from all six deblock choices.
 * CTU32/CU8/TU4 baseline; opt-in 16/32 inter CU and TU4 tree (v1573).
 * Measured variable-slice-QP byte-budget mode (v1433).
 * v1537 optional standard 4x4 transform skip, per-TU selection by CU RD.
 * v1538 optional explicit inter residual DPCM for Main 4:4:4 RExt.
 * v1539 implicit intra residual DPCM, compatibility and full search.
 * No external codec dependency.
 *
 * Basic usage:
 *	#include "cats_hevc.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_hevc_encode_annexb()
 *	//   cats_hevc_encode_main10_annexb()
 *	//   cats_hevc_encode_ip_annexb()
 *	//   cats_hevc_encode_main10_ip_annexb()
 *	//   cats_hevc_encode_mp4()
 *	//   cats_hevc_encode_main10_mp4()
 */
#ifndef CATS_HEVC_H
#define CATS_HEVC_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Dimensions 2..4096, chroma-aligned by format; legacy API requires even
 * width and height. QP 0..51; 0<fps_num/fps_den<=240; lossless 0/1. */
typedef struct {
  unsigned width, height, qp, fps_num, fps_den, lossless;
} cats_hevc_config;
/* v1502: picture-level QP and component-level offsets. Frame offsets are
 * slice deltas relative to the PPS offsets; each sum must be in [-12,12].
 * Explicit schedules and automatic rate selection are mutually exclusive. */
typedef struct {
  unsigned qp;
  int cb_delta, cr_delta;
} cats_hevc_frame_qp_v1502;
typedef struct {
  int cb_offset, cr_offset;
  const cats_hevc_frame_qp_v1502 *schedule;
  size_t schedule_count;
  unsigned legacy_decoder_compat; /* old-decoder QP/PCM compatibility; gray12 lossless avoids PCM */
} cats_hevc_qp_options_v1502;
/* Measured after the selected in-loop filters; hash is FNV-1a over each
 * plane's cropped samples in frame order (low byte then high byte, even at 8 bit). */
typedef struct {
  uint64_t sse[3], samples[3], recon_hash[3];
  unsigned peak_error[3], min_qp, max_qp;
} cats_hevc_quality_stats_v1502;
/* v1572: native per-picture measurements, indexed by DISPLAY order.
 * annexb_au_bytes includes start codes and first-AU parameter sets;
 * mp4_sample_bytes excludes out-of-band parameter sets, zero for Annex B. */
typedef struct {
  size_t annexb_au_bytes, mp4_sample_bytes, coding_index;
  uint64_t sse[3];
  unsigned qp;
} cats_hevc_frame_measure_v1572;

/* Optional static colour signalling. No sample conversion is performed.
 * CICP fields use H.273 code points. SAR=0/0 means absent. Mastering
 * primaries are G,B,R, x/y in units of 1/50000; luminance in 1/10000 cd/m2.
 * CLL values are cd/m2 (0=unknown). All presence flags are 0 or 1. */
typedef struct {
  unsigned signal_present, full_range, primaries, transfer, matrix;
  unsigned sar_width, sar_height, chroma_loc_present, chroma_loc;
  unsigned mastering_present, light_present;
  unsigned primary_x[3], primary_y[3], white_x, white_y;
  uint32_t max_luminance, min_luminance;
  unsigned max_cll, max_fall;
} cats_hevc_color_config;
/* Opt-in quarter-pel refinement: OR this flag with a luma-pixel radius 1..16.
 * Legacy even-integer search arguments 0,2,...,16 retain their exact behavior. */
enum { CATS_HEVC_SEARCH_QPEL = 32, CATS_HEVC_SEARCH_INTRA = 64, CATS_HEVC_SEARCH_REF2 = 128, CATS_HEVC_SEARCH_CUREF = 256, CATS_HEVC_SEARCH_SCENECUT = 512, CATS_HEVC_SEARCH_SAO = 1024, CATS_HEVC_SEARCH_DEBLOCK = 2048, CATS_HEVC_SEARCH_ADAPT_DB = 4096, CATS_HEVC_SEARCH_JOINT_SAO = 8192, CATS_HEVC_SEARCH_LOW_DELAY_B = 16384, CATS_HEVC_SEARCH_B_QPEL = 32768, CATS_HEVC_SEARCH_FUTURE_B = 65536, CATS_HEVC_SEARCH_FUTURE_B2 = 131072, CATS_HEVC_SEARCH_FUTURE_B3 = 262144, CATS_HEVC_SEARCH_HIERARCHICAL_B = 524288, CATS_HEVC_SEARCH_TEMPORAL_LAYERS = 1048576, CATS_HEVC_SEARCH_WEIGHTED_B = 2097152, CATS_HEVC_SEARCH_WEIGHTED_P = 4194304, CATS_HEVC_SEARCH_WP_ADAPT_DENOM = 8388608, CATS_HEVC_SEARCH_WP_FIXED_DENOM = 16777216, CATS_HEVC_SEARCH_WP_DENOM_MASK = 2113929216 };
/* v1536: CU-local measured quantizer search and pooled CTU entropy budget.
 * A macro (rather than an enum member) keeps strict C99 enum ranges valid.
 * Does not change decoder syntax; legacy search masks retain their output. */
#define CATS_HEVC_SEARCH_CU_RD 0x80000000u
/* OR into the RExt/ measured API mode, not the motion search mask. */
#define CATS_HEVC_MODE_LARGE_CU_V1573 16u
/* Request CTU64 and adaptive 8/16/32/64 inter CU. B, alternate
 * reference and weighted search modes retain CTU32 for interoperability. */
#define CATS_HEVC_MODE_CTU64_V1574 32u
/* Adaptive 8x8 DCT TUs in single-reference inter CUs, lossy only. */
#define CATS_HEVC_MODE_TU8_V1575 64u
/* MaxTU32; adaptive 4/8/16/32 inter transform tree. */
#define CATS_HEVC_MODE_TU32_V1575 128u
/* Opt-in adaptive intra CU/TU up to 32; combines with TU8 for max8.
 * SEARCH_INTRA enables planar/DC/angular luma and chroma search. */
#define CATS_HEVC_MODE_INTRA_TU_V1576 256u
/* Explicit L0/L1/Bi inter CU/TU up to 32 in B slices, lossy. */
#define CATS_HEVC_MODE_B_TU_V1577 512u
/* Large explicit L0 CU/TU with one/two refs and weighted P. */
#define CATS_HEVC_MODE_P_REFS_TU_V1577 1024u
/* Spatial merge index zero and skip with adaptive square P/B TU. */
#define CATS_HEVC_MODE_MERGE_TU_V1578 2048u
/* Five-entry spatial/combined/zero merge list, TMVP remains disabled. */
#define CATS_HEVC_MODE_MERGE_LIST_V1579 4096u
/* Temporal merge/AMVP for consecutive single-reference P pictures. */
#define CATS_HEVC_MODE_TMVP_V1580 8192u
/* Two short-term P references, with POC-distance scaled TMVP. */
#define CATS_HEVC_MODE_TMVP_REFS_V1581 16384u
/* Low-delay B: collocated L0[0], per-list temporal merge and AMVP. */
#define CATS_HEVC_MODE_TMVP_LD_B_V1582 32768u
/* Future B: collocated L1[0], signed distances including hierarchical B. */
#define CATS_HEVC_MODE_TMVP_FUTURE_B_V1582 65536u
/* Opt-in CTU64 for lossy P/B references; transform/PU maximum remains 32. */
#define CATS_HEVC_MODE_CTU64_REFS_V1583 131072u
/* Full-size inter PU with four normative <=32 TUs; opt-in. */
#define CATS_HEVC_MODE_INTER64_V1584 262144u
/* Adaptive inter TU tree: 8/16/32 leaves, optional CTU64. */
#define CATS_HEVC_MODE_MIXED_TU_V1585 524288u
/* Extend the adaptive inter tree to 4x4 luma / full-resolution chroma. */
#define CATS_HEVC_MODE_MIXED_TU4_V1586 1048576u
/* Symmetric rectangular P/B prediction (2NxN / Nx2N). */
#define CATS_HEVC_MODE_RECT_PU_V1587 2097152u
#define CATS_HEVC_MODE_AMP_PU_V1588 4194304u
/* Geometry-aware temporal AMVP for symmetric and asymmetric inter PUs. */
#define CATS_HEVC_MODE_RECT_TMVP_V1589 8388608u
/* Native spatial/temporal merge for symmetric and AMP partitions. */
#define CATS_HEVC_MODE_RECT_MERGE_V1590 16777216u
#define CATS_HEVC_MODE_AMP16_V1591 33554432u
#define CATS_HEVC_MODE_RECT8_V1592 67108864u
/* Adaptive intra transform tree, 8/16/32 leaves, depth <= 2. */
#define CATS_HEVC_MODE_INTRA_MIXED_V1593 134217728u
#define CATS_HEVC_MODE_INTRA_MIXED4_V1594 268435456u
/* CTU64, intra hierarchy depth four, including TU4 and same-mode CU8 splits. */
#define CATS_HEVC_MODE_INTRA_DEEP_V1595 536870912u
#define CATS_HEVC_MODE_RECT_CROSS_TU_V1595 1073741824u
/* Exact rectangular/AMP inter prediction, raw 4x4 bypass residuals. */
#define CATS_HEVC_MODE_LOSSLESS_RECT_V1596 2147483648u
/* Opt in using two existing bits; the 32-bit mode word is full. */
#define CATS_HEVC_MODE_LOSSLESS_TMVP_V1597 (CATS_HEVC_MODE_LOSSLESS_RECT_V1596 | CATS_HEVC_MODE_RECT_TMVP_V1589)
/* Future B GOP: temporal AMVP and merge for P anchors as well as B.
 * Add LOSSLESS_RECT for exact coding. The existing mode word is full;
 * the formerly redundant single-P TMVP bit opts in within future GOPs. */
#define CATS_HEVC_MODE_ANCHOR_TMVP_V1598 (CATS_HEVC_MODE_RECT_TMVP_V1589 | CATS_HEVC_MODE_TMVP_V1580)
/* Low-delay mixed P/B: I P B B P B B P..., all reference pictures in
 * display order. P after B uses scaled L0-preferred colocated motion.
 * Three existing bits explicitly opt in without expanding the mode word. */
#define CATS_HEVC_MODE_LD_PB_TMVP_V1599 (CATS_HEVC_MODE_ANCHOR_TMVP_V1598 | CATS_HEVC_MODE_TMVP_LD_B_V1582)
/* v1535: optional display-order weight plan. mode=0 retains automatic
 * selection; mode=1 emits the exact supplied table on weighted slices;
 * mode=2 compares that table with the normal automatic selection.
 * Slot 0 is first active L0; slot 1 is second active L0 (CUREF) or B L1.
 * I slices and slices without the corresponding weighted flag ignore the row.
 * Weights are absolute (not deltas), offsets are in 8-bit sample units. */
enum { CATS_HEVC_WEIGHT_AUTO = 0, CATS_HEVC_WEIGHT_FORCE = 1, CATS_HEVC_WEIGHT_CANDIDATE = 2 };
typedef struct {
  unsigned mode, denom[2];
  int weight[2][3], offset[2][3];
} cats_hevc_weight_frame_v1535;
static inline int cats_hevc_weight_frame_identity_v1535(cats_hevc_weight_frame_v1535 *w, unsigned y, unsigned c)
{
  unsigned r, k;
  if (!w || y > 7 || c > 7)return 0;
  w->mode = CATS_HEVC_WEIGHT_FORCE;
  w->denom[0] = y;
  w->denom[1] = c;
  for (r = 0; r < 2; r++)for (k = 0; k < 3; k++) {
      w->weight[r][k] = 1 << w->denom[k != 0];
      w->offset[r][k] = 0;
    }
  return 1;
}
static inline int cats_hevc_weight_frame_valid_v1535(const cats_hevc_weight_frame_v1535 *w)
{
  unsigned r, k;
  if (!w || w->mode > CATS_HEVC_WEIGHT_CANDIDATE)return 0;
  if (!w->mode)return 1;
  if (w->denom[0] > 7 || w->denom[1] > 7)return 0;
  for (r = 0; r < 2; r++)for (k = 0; k < 3; k++) {
      unsigned d = w->denom[k != 0];
      int base = 1 << d, g=w->weight[r][k], o = w->offset[r][k], cd;
      if (g < base - 128 || g > base + 127 || o < -128 || o > 127)return 0;
      if (k) {
        cd = o - 128 + (128 >> d) * g;
        if (cd < -512 || cd > 511)return 0;
      }
    }
  return 1;
}
/* Explicit denominators are log2 values, each 0..7. Zero return means invalid.
 * OR the result with WEIGHTED_P and/or WEIGHTED_B (and their prerequisites). */
static inline unsigned cats_hevc_weight_denom_flags(unsigned luma, unsigned chroma)
{
  return luma <= 7 && chroma <= 7 ? CATS_HEVC_SEARCH_WP_FIXED_DENOM | (luma << 25) | (chroma << 28) : 0u;
}
/* OR CATS_HEVC_SEARCH_INTRA with any valid motion search to enable all 35
 * luma intra modes, all five chroma choices and per-CU reconstruction/rate
 * comparison (luma search with DC chroma, then chroma refinement). */
/* REF2 tries both preceding reconstructed pictures within the current GOP
 * (one active reference per slice), using measured NAL size and picture SSE.
 * Rate mode prefers a fitting candidate; no reordering or future references.
 * CUREF requires REF2; also tries both references active, choosing per CU.
 * SCENECUT inserts IDR on a strong luma block-mean change (minimum interval
 * two pictures, maximum interval gop); works with fixed QP and rate mode.
 * SAO enables CTU-local band/edge offsets selected from a pilot reconstruction.
 * DEBLOCK enables normative luma/chroma deblocking before SAO and reference use.
 * ADAPT_DB requires DEBLOCK; six slice filter modes are compared using actual
 * escaped bytes and cropped SSE, without rerunning transform or CABAC coding.
 * JOINT_SAO requires SAO, DEBLOCK and ADAPT_DB. Derive up to six distinct
 * SAO maps from the same pilot, then evaluate all six deblock choices for
 * each map with its actual CABAC payload. Includes the legacy pilot map.
 * Lossless ignores both filters. Final slice selection compares actual bytes and SSE. */
/* Planar Y/U/V chroma format; 0 retains legacy internal layout. */
enum { CATS_HEVC_420 = 0, CATS_HEVC_422 = 1, CATS_HEVC_444 = 2, CATS_HEVC_400 = 3 };
static inline unsigned cats_hevc__planes(unsigned format)
{
  return format == CATS_HEVC_400 ? 1u : 3u;
}
static inline unsigned cats_hevc__blocks(unsigned format)
{
  return format == CATS_HEVC_400 ? 4u : format == CATS_HEVC_444 ? 12u : format == CATS_HEVC_422 ? 8u : 6u;
}
static inline unsigned cats_hevc__chroma_idc(unsigned format)
{
  return format == CATS_HEVC_400 ? 0u : format + 1u;
}
static inline size_t cats_hevc__chroma_area(size_t area, unsigned format)
{
  return format == CATS_HEVC_400 ? 0 : area >> (2u-format);
}
static inline int cats_hevc_color_valid(const cats_hevc_color_config *c, unsigned format)
{
  unsigned i;
  if (!c)return 1;
  if (c->signal_present > 1 || c->full_range > 1 || c->mastering_present > 1 || c->light_present > 1 || c->chroma_loc_present > 1)return 0;
  if ((!c->sar_width) != (!c->sar_height) || c->sar_width > 65535 || c->sar_height > 65535)return 0;
  if (c->chroma_loc_present && (format != CATS_HEVC_420 || c->chroma_loc > 5))return 0;
  if (c->signal_present) {
    if (!(c->primaries == 1 || c->primaries == 2 || (c->primaries >= 4 && c->primaries <= 12) || c->primaries == 22))return 0;
    if (!(c->transfer == 1 || c->transfer == 2 || (c->transfer >= 4 && c->transfer <= 18)))return 0;
    if (!(c->matrix <= 2 || (c->matrix >= 4 && c->matrix <= 14)))return 0;
    if (c->matrix == 0 && format != CATS_HEVC_444)return 0;
  }
  if (c->mastering_present) {
    if (!c->max_luminance || c->min_luminance >= c->max_luminance || c->white_x > 50000 || c->white_y > 50000 || c->white_x + c->white_y > 50000)return 0;
    for (i = 0; i < 3; i++)if (c->primary_x[i] > 50000 || c->primary_y[i] > 50000 || c->primary_x[i] + c->primary_y[i] > 50000)return 0;
  }
  if (c->light_present && (c->max_cll > 65535 || c->max_fall > 65535 || (c->max_cll && c->max_fall > c->max_cll)))return 0;
  return 1;
}
/* Low-delay B: two distinct previous reference pictures, explicit L0/L1/Bi
 * CU prediction. Even-integer motion by default; v1525 B_QPEL opts into
 * quarter-luma search with internal-precision Bi interpolation. No reordering.
 * REF2/CUREF are not supported in this B subset. Deblocking supports
 * distinct L0/L1 references, including adaptive and joint SAO selection. */
#define CATS_HEVC_LOW_DELAY_B_DEBLOCK 1
/* The optional modifiers require the base future-B flag. */
static inline unsigned cats_hevc__future_count_v1528(unsigned search)
{
  return search & CATS_HEVC_SEARCH_FUTURE_B3 ? 3u : search & CATS_HEVC_SEARCH_FUTURE_B2 ? 2u : 1u;
}
static inline int cats_hevc_search_valid(unsigned search)
{
  unsigned modifiers = search & (CATS_HEVC_SEARCH_FUTURE_B2 | CATS_HEVC_SEARCH_FUTURE_B3);
  unsigned wp_modes = search & (CATS_HEVC_SEARCH_WP_ADAPT_DENOM | CATS_HEVC_SEARCH_WP_FIXED_DENOM);
  if (wp_modes && (!(search & (CATS_HEVC_SEARCH_WEIGHTED_P | CATS_HEVC_SEARCH_WEIGHTED_B)) ||
                   wp_modes == (CATS_HEVC_SEARCH_WP_ADAPT_DENOM | CATS_HEVC_SEARCH_WP_FIXED_DENOM)))return 0;
  if ((search & CATS_HEVC_SEARCH_WP_DENOM_MASK) && !(search & CATS_HEVC_SEARCH_WP_FIXED_DENOM))return 0;
  /* Weighted P supports both single-reference and two-active L0 CUREF. */
  if ((search & CATS_HEVC_SEARCH_WEIGHTED_B) && !(search & CATS_HEVC_SEARCH_LOW_DELAY_B))return 0;
  if ((search & CATS_HEVC_SEARCH_TEMPORAL_LAYERS) && !(search & CATS_HEVC_SEARCH_HIERARCHICAL_B))return 0;
  if ((search & CATS_HEVC_SEARCH_HIERARCHICAL_B) && (!(search & CATS_HEVC_SEARCH_FUTURE_B) || modifiers != CATS_HEVC_SEARCH_FUTURE_B3))return 0;
  if (modifiers && (!(search & CATS_HEVC_SEARCH_FUTURE_B) || modifiers == (CATS_HEVC_SEARCH_FUTURE_B2 | CATS_HEVC_SEARCH_FUTURE_B3)))return 0;
  if ((search & CATS_HEVC_SEARCH_FUTURE_B) &&
      (!(search & CATS_HEVC_SEARCH_LOW_DELAY_B) || (search & CATS_HEVC_SEARCH_SCENECUT)))return 0;
  if ((search & CATS_HEVC_SEARCH_B_QPEL) &&
      (!(search & CATS_HEVC_SEARCH_LOW_DELAY_B) || !(search & CATS_HEVC_SEARCH_QPEL) || !(search & 31u)))return 0;
  if ((search & CATS_HEVC_SEARCH_LOW_DELAY_B) && (search & (CATS_HEVC_SEARCH_REF2 | CATS_HEVC_SEARCH_CUREF)))return 0;
  if ((search & CATS_HEVC_SEARCH_CUREF) && !(search & CATS_HEVC_SEARCH_REF2))return 0;
  if ((search & CATS_HEVC_SEARCH_ADAPT_DB) && !(search & CATS_HEVC_SEARCH_DEBLOCK))return 0;
  if ((search & CATS_HEVC_SEARCH_JOINT_SAO) &&
      (search & (CATS_HEVC_SEARCH_SAO | CATS_HEVC_SEARCH_DEBLOCK | CATS_HEVC_SEARCH_ADAPT_DB)) !=
      (CATS_HEVC_SEARCH_SAO | CATS_HEVC_SEARCH_DEBLOCK | CATS_HEVC_SEARCH_ADAPT_DB))return 0;
  search &= ~(unsigned)(CATS_HEVC_SEARCH_CU_RD | CATS_HEVC_SEARCH_INTRA | CATS_HEVC_SEARCH_REF2 | CATS_HEVC_SEARCH_CUREF | CATS_HEVC_SEARCH_SCENECUT | CATS_HEVC_SEARCH_SAO | CATS_HEVC_SEARCH_DEBLOCK | CATS_HEVC_SEARCH_ADAPT_DB | CATS_HEVC_SEARCH_JOINT_SAO | CATS_HEVC_SEARCH_LOW_DELAY_B | CATS_HEVC_SEARCH_B_QPEL | CATS_HEVC_SEARCH_FUTURE_B | CATS_HEVC_SEARCH_FUTURE_B2 | CATS_HEVC_SEARCH_FUTURE_B3 | CATS_HEVC_SEARCH_HIERARCHICAL_B | CATS_HEVC_SEARCH_TEMPORAL_LAYERS | CATS_HEVC_SEARCH_WEIGHTED_B | CATS_HEVC_SEARCH_WEIGHTED_P | CATS_HEVC_SEARCH_WP_ADAPT_DENOM | CATS_HEVC_SEARCH_WP_FIXED_DENOM | CATS_HEVC_SEARCH_WP_DENOM_MASK);
  return (search <= 16 && !(search & 1u)) ||
         (search > CATS_HEVC_SEARCH_QPEL && search <= CATS_HEVC_SEARCH_QPEL + 16u);
}
typedef struct {
  size_t frames, bytes, nonzero_coefficients, intra_blocks, lossless_blocks;
  size_t pcm_blocks, max_ctu_read_bits;
  size_t key_frames, inter_frames, inter_blocks, skip_blocks, nonzero_mv_blocks;
} cats_hevc_stats;
/* v1433: exact elementary-stream byte budgeting, variable slice QP.
 * target_bps is bits/s; burst_bytes is additional permitted cumulative
 * prefix bytes (never extra final bytes). max_au_bytes=0 disables the
 * optional user AU ceiling, including the parameter sets in the first AU.
 * cfg.qp remains the PPS base; min_qp/max_qp define the trial range.
 * Rate mode is lossy only. MP4 overhead is not counted in the ES budget. */
typedef struct {
  uint32_t target_bps;
  unsigned min_qp, max_qp;
  size_t burst_bytes, max_au_bytes;
} cats_hevc_rate_config;
typedef struct {
  uint64_t target_bytes, qp_sum;
  size_t coded_bytes, peak_au_bytes, trial_frames;
  unsigned min_qp_used, max_qp_used, passes;
} cats_hevc_rate_stats;
/* Return 0 success, -1 invalid input, -2 allocation/coding error,
 * -3 no supported profile tier/level fits the measured access units,
 * -4 rate budget could not be satisfied with the committed history. */
/* Internal bitstream and CABAC engine. Syntax: ITU-T H.265 (04/2015),
 * clauses 7.3, 9.3 and Annex E. The bit-at-a-time arithmetic engine follows
 * the specification's Figures 9-11 through 9-15; no codec library is used.
 * Buffer n includes a partially filled final byte when used != 0. */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  unsigned used;
  int bad;
} cats_hevc__buf;

static inline void cats_hevc__byte(cats_hevc__buf *b, unsigned value)
{
  if (b->bad) return;
  if (b->n == b->cap) {
    size_t cap = b->cap ? b->cap : 256;
    uint8_t *p;
    if (cap > SIZE_MAX / 2) {
      b->bad = 1;
      return;
    }
    cap *= 2;
    p = (uint8_t *)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  b->p[b->n++] = (uint8_t)value;
}

static inline void cats_hevc__bit(cats_hevc__buf *b, unsigned value)
{
  if (b->bad) return;
  if (!b->used) cats_hevc__byte(b, 0);
  if (b->bad) return;
  b->p[b->n - 1] |= (uint8_t)((value & 1u) << (7 - b->used));
  b->used = (b->used + 1) & 7u;
}

static inline void cats_hevc__bits(cats_hevc__buf *b, uint32_t value, unsigned count)
{
  while (count) cats_hevc__bit(b, (value >> --count) & 1u);
}

static inline void cats_hevc__ue(cats_hevc__buf *b, uint32_t value)
{
  uint64_t code = (uint64_t)value + 1;
  uint64_t t = code;
  unsigned k = 0, i;
  while (t >>= 1) ++k;
  for (i = 0; i < k; ++i) cats_hevc__bit(b, 0);
  for (i = k + 1; i; --i) cats_hevc__bit(b, (unsigned)(code >> (i - 1)) & 1u);
}

static inline void cats_hevc__se(cats_hevc__buf *b, int value)
{
  uint32_t u = value <= 0 ? (uint32_t)(-(int64_t)value * 2) :
               (uint32_t)((int64_t)value * 2 - 1);
  cats_hevc__ue(b, u);
}

static inline void cats_hevc__align(cats_hevc__buf *b)
{
  while (b->used && !b->bad) cats_hevc__bit(b, 0);
}

static inline void cats_hevc__trail(cats_hevc__buf *b)
{
  cats_hevc__bit(b, 1);
  cats_hevc__align(b);
}

/* Append an aligned RBSP with four-byte Annex B start code and two-byte NAL
 * header; insert emulation-prevention bytes only into the RBSP. */
static inline void cats_hevc__nal_parts_tid(cats_hevc__buf *out, unsigned type,
    const cats_hevc__buf *header, const cats_hevc__buf *rbsp, unsigned tid)
{
  size_t i;
  unsigned part;
  unsigned zeros = 0;
  if (rbsp->bad || rbsp->used || (header && (header->bad || header->used))) {
    out->bad = 1;
    return;
  }
  cats_hevc__byte(out, 0);
  cats_hevc__byte(out, 0);
  cats_hevc__byte(out, 0);
  cats_hevc__byte(out, 1);
  cats_hevc__byte(out, type << 1);
  cats_hevc__byte(out, tid + 1);
  for (part = 0; part < 2; part++) {
    const cats_hevc__buf *b = part ? rbsp : header;
    if (!b)continue;
    for (i = 0; i < b->n; ++i) {
      unsigned byte = b->p[i];
      if (zeros == 2 && byte <= 3) {
        cats_hevc__byte(out, 3);
        zeros = 0;
      }
      cats_hevc__byte(out, byte);
      zeros = byte ? 0 : zeros + 1;
    }
  }
}
static inline void cats_hevc__nal_parts(cats_hevc__buf *out, unsigned type, const cats_hevc__buf *header, const cats_hevc__buf *rbsp)
{
  cats_hevc__nal_parts_tid(out, type, header, rbsp, 0);
}
static inline void cats_hevc__nal(cats_hevc__buf *out, unsigned type, const cats_hevc__buf *rbsp)
{
  cats_hevc__nal_parts(out, type, NULL, rbsp);
}

/* Main or Main10 profile, selected tier and level. CTU32 satisfies all listed levels;
 * the encoder subsequently splits each CTU to its 8x8 leaf CUs. */
static inline void cats_hevc__ptl_format(cats_hevc__buf *b, unsigned level, unsigned tier, unsigned depth, unsigned format)
{
  cats_hevc__bits(b, 0, 2);  /* general_profile_space */
  cats_hevc__bit(b, tier);
  if (format || depth == 12) {
    /* Range Extensions, Annex A: Main12 / Main422 10,12 / Main444 8,10,12.
     * 422 8-bit is a subset of the Main422 10 profile. */
    cats_hevc__bits(b, 4, 5);
    cats_hevc__bits(b, UINT32_C(1) << 27, 32);
    cats_hevc__bits(b, 11, 4);
    cats_hevc__bit(b, 1);
    cats_hevc__bit(b, depth <= 10);
    cats_hevc__bit(b, (format == CATS_HEVC_444 || format == CATS_HEVC_400) && depth == 8);
    cats_hevc__bit(b, format != CATS_HEVC_444);
    cats_hevc__bit(b, format == CATS_HEVC_420 || format == CATS_HEVC_400);
    cats_hevc__bit(b, format == CATS_HEVC_400);
    cats_hevc__bit(b, 0);
    cats_hevc__bit(b, 0);
    cats_hevc__bit(b, 1); /* lower_bit_rate_constraint_flag */
    cats_hevc__bits(b, 0, 32);
    cats_hevc__bits(b, 0, 3);
    cats_hevc__bits(b, level, 8);
    return;
  }
  cats_hevc__bits(b, depth == 10 ? 2 : 1, 5);
  cats_hevc__bits(b, (depth == 10 ? UINT32_C(1) : UINT32_C(3)) << 29, 32);
  cats_hevc__bits(b, 11, 4); /* progressive, not interlaced, non-packed, frames */
  cats_hevc__bits(b, 0, 32);
  cats_hevc__bits(b, 0, 12);
  cats_hevc__bits(b, level, 8);
}

static inline void cats_hevc__ptl_depth(cats_hevc__buf *b, unsigned level, unsigned tier, unsigned depth)
{
  cats_hevc__ptl_format(b, level, tier, depth, 0);
}
/* v1530: general PTL applies to each sublayer; no separately signalled
 * sublayer profile or level. Reserved_zero_2bits complete the 16-bit field.
 * Conservative common DPB capacity; per-layer reordering bounds tighten for
 * base anchors and reference B. No HRD is signalled. */
static inline void cats_hevc__ptl_sublayers_v1530(cats_hevc__buf *b, unsigned level, unsigned tier, unsigned depth, unsigned format, unsigned max_tid)
{
  cats_hevc__ptl_format(b, level, tier, depth, format);
  if (max_tid)cats_hevc__bits(b, 0, 16);
}
static inline void cats_hevc__ordering_v1530(cats_hevc__buf *b, unsigned inter, unsigned reorder, unsigned max_tid)
{
  unsigned i;
  cats_hevc__bit(b, max_tid != 0);
  for (i = 0; i <= max_tid; i++) {
    cats_hevc__ue(b, inter);
    cats_hevc__ue(b, i == max_tid ? reorder : i);
    cats_hevc__ue(b, 0);
  }
}
static inline void cats_hevc__vps_layers_v1530(cats_hevc__buf *b, unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, unsigned reorder, unsigned max_tid)
{
  cats_hevc__bits(b, 0, 4);
  cats_hevc__bit(b, 1);
  cats_hevc__bit(b, 1);
  cats_hevc__bits(b, 0, 6);
  cats_hevc__bits(b, max_tid, 3);
  cats_hevc__bit(b, 1);
  cats_hevc__bits(b, 65535, 16);
  cats_hevc__ptl_sublayers_v1530(b, level, tier, depth, format, max_tid);
  cats_hevc__ordering_v1530(b, inter, reorder, max_tid);
  cats_hevc__bits(b, 0, 6);
  cats_hevc__ue(b, 0);
  cats_hevc__bit(b, 0); /* no duplicate VPS timing */
  cats_hevc__bit(b, 0);
  cats_hevc__trail(b);
}

static inline void cats_hevc__vps_reorder_v1527(cats_hevc__buf *b, unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, unsigned reorder)
{
  cats_hevc__vps_layers_v1530(b, level, tier, depth, inter, format, reorder, 0);
}

static inline void cats_hevc__vps_format(cats_hevc__buf *b, unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format)
{
  cats_hevc__vps_reorder_v1527(b, level, tier, depth, inter, format, 0);
}

static inline void cats_hevc__vps_depth(cats_hevc__buf *b, unsigned level, unsigned tier, unsigned depth, unsigned inter)
{
  cats_hevc__vps_format(b, level, tier, depth, inter, 0);
}
static inline void cats_hevc__vps(cats_hevc__buf *b, unsigned level, unsigned tier)
{
  cats_hevc__vps_depth(b, level, tier, 8, 0);
}

/* v1541: one NAL CPB, one temporal sublayer, fixed picture interval.
 * Annex B CPB counts start codes; MP4 CPB counts NAL bytes only. */
typedef struct {
  uint32_t bps, cpb_units, initial_delay, level, tier, byte_stream;
  size_t max_output;
  unsigned vbr; /* v1542: variable arrival, no filler */
  const uint64_t *prefix_cap; /* v1543: optional decode-order lookahead ceilings */
} cats_hevc__hrd_v1541;
/* Conservative exact integer conversion in bit * fps_num units. Split
 * products before multiplication; bounded by the signalled CPB size. */
static inline uint64_t cats_hevc__hrd_credit_v1542(uint32_t delay, uint32_t bps, unsigned fn)
{
  uint64_t x = (uint64_t)delay * bps;
  return (x / 90000u) * fn + (x % 90000u) * fn / 90000u;
}
static inline uint32_t cats_hevc__hrd_delay_v1542(uint64_t credit, uint32_t bps, unsigned fn)
{
  uint64_t x = (credit / fn) * 90000u;
  return (uint32_t)(x / bps + ((x % bps) * fn + (credit % fn) * 90000u) / ((uint64_t)bps * fn));
}

static inline void cats_hevc__write_hrd_v1541(cats_hevc__buf *b, const cats_hevc__hrd_v1541 *h)
{
  cats_hevc__bit(b, 1); /* nal_hrd_parameters_present_flag */
  cats_hevc__bit(b, 0); /* vcl_hrd_parameters_present_flag */
  cats_hevc__bit(b, 0); /* sub_pic_hrd_params_present_flag */
  cats_hevc__bits(b, 0, 4);
  cats_hevc__bits(b, 0, 4); /* scales: 64 bps, 16 bits */
  cats_hevc__bits(b, 23, 5);
  cats_hevc__bits(b, 31, 5);
  cats_hevc__bits(b, 7, 5);
  cats_hevc__bit(b, 1); /* fixed_pic_rate_general_flag */
  cats_hevc__ue(b, 0); /* elemental_duration_in_tc_minus1 */
  cats_hevc__ue(b, 0); /* cpb_cnt_minus1 */
  cats_hevc__ue(b, h->bps / 64u-1);
  cats_hevc__ue(b, h->cpb_units - 1);
  cats_hevc__bit(b, !h->vbr); /* cbr_flag */
}
static inline void cats_hevc__sps_layers_v1574(cats_hevc__buf *b, const cats_hevc_config *cfg,
    unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, const cats_hevc_color_config *color, unsigned sao, unsigned reorder, unsigned max_tid, unsigned rdpcm, const cats_hevc__hrd_v1541 *hrd, unsigned ctu)
{
  unsigned cw = (cfg->width + 7u) & ~7u;
  unsigned ch = (cfg->height + 7u) & ~7u;
  unsigned tmvp = (ctu >> 16) & 1u, amp = (ctu >> 17) & 1u, intra_mixed = (ctu >> 18) & 3u, tu8 = (ctu >> 7) & 3u;
  ctu &= 127u;
  cats_hevc__bits(b, 0, 4);
  cats_hevc__bits(b, max_tid, 3);
  cats_hevc__bit(b, 1);
  cats_hevc__ptl_sublayers_v1530(b, level, tier, depth, rdpcm ? CATS_HEVC_444 : format, max_tid);
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, cats_hevc__chroma_idc(format));
  if (format == CATS_HEVC_444)cats_hevc__bit(b, 0); /* separate_colour_plane_flag */
  cats_hevc__ue(b, cw);
  cats_hevc__ue(b, ch);
  cats_hevc__bit(b, cw != cfg->width || ch != cfg->height);
  if (cw != cfg->width || ch != cfg->height) {
    cats_hevc__ue(b, 0);
    cats_hevc__ue(b, (cw - cfg->width) >> (format == CATS_HEVC_420 || format == CATS_HEVC_422));
    cats_hevc__ue(b, 0);
    cats_hevc__ue(b, (ch - cfg->height) >> (format == CATS_HEVC_420));
  }
  cats_hevc__ue(b, depth - 8);
  cats_hevc__ue(b, depth - 8);
  cats_hevc__ue(b, 0);
  cats_hevc__ordering_v1530(b, inter, reorder, max_tid);
  cats_hevc__ue(b, 0); /* min CU8 */
  cats_hevc__ue(b, ctu == 64 ? 3 : 2); /* max CTU32/64 */
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, tu8); /* min TU4, max TU4/8 */
  cats_hevc__ue(b, tu8 ? (ctu == 64 ? 4u : 3u) : 1u);
  cats_hevc__ue(b, intra_mixed ? intra_mixed + 1u : 1u); /* transform hierarchy depths */
  cats_hevc__bit(b, 0); /* scaling lists */
  cats_hevc__bit(b, amp); /* AMP */
  cats_hevc__bit(b, sao != 0); /* SAO */
  cats_hevc__bit(b, 1); /* rare entropy-limit PCM fallback */
  cats_hevc__bits(b, depth - 1, 4);
  cats_hevc__bits(b, depth - 1, 4);
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, 0); /* PCM CU8 only */
  cats_hevc__bit(b, 1); /* PCM filtering disabled */
  cats_hevc__ue(b, inter != 0);
  if (inter) { /* one short-term reference, POC - 1 */
    cats_hevc__ue(b, 1);
    cats_hevc__ue(b, 0);
    cats_hevc__ue(b, 0);
    cats_hevc__bit(b, 1);
  }
  cats_hevc__bit(b, 0); /* no long-term refs */
  cats_hevc__bit(b, tmvp); /* temporal MVP */
  cats_hevc__bit(b, 0); /* strong smoothing */
  cats_hevc__bit(b, 1); /* VUI */
  cats_hevc__bit(b, color && color->sar_width);
  if (color && color->sar_width) {
    cats_hevc__bits(b, 255, 8);
    cats_hevc__bits(b, color->sar_width, 16);
    cats_hevc__bits(b, color->sar_height, 16);
  }
  cats_hevc__bit(b, 0); /* overscan */
  cats_hevc__bit(b, color && color->signal_present);
  if (color && color->signal_present) {
    cats_hevc__bits(b, 5, 3); /* unspecified video_format */
    cats_hevc__bit(b, color->full_range);
    cats_hevc__bit(b, 1);
    cats_hevc__bits(b, color->primaries, 8);
    cats_hevc__bits(b, color->transfer, 8);
    cats_hevc__bits(b, color->matrix, 8);
  }
  cats_hevc__bit(b, color && color->chroma_loc_present);
  if (color && color->chroma_loc_present) {
    cats_hevc__ue(b, color->chroma_loc);
    cats_hevc__ue(b, color->chroma_loc);
  }
  cats_hevc__bits(b, 0, 4); /* neutral,field,frame,window */
  cats_hevc__bit(b, 1); /* timing present */
  cats_hevc__bits(b, cfg->fps_den, 32);
  cats_hevc__bits(b, cfg->fps_num, 32);
  cats_hevc__bit(b, 1);
  cats_hevc__ue(b, 0); /* one picture per tick */
  cats_hevc__bit(b, hrd != NULL);
  if (hrd)cats_hevc__write_hrd_v1541(b, hrd);
  cats_hevc__bit(b, 0); /* bitstream restriction */
  cats_hevc__bit(b, rdpcm != 0); /* SPS extension */
  if (rdpcm) {
    cats_hevc__bit(b, 1); /* sps_range_extension_flag */
    cats_hevc__bits(b, 0, 7); /* other extension flags and reserved bits */
    cats_hevc__bit(b, (rdpcm >> 4) & 1u); /* transform_skip_rotation_enabled_flag */
    cats_hevc__bit(b, (rdpcm >> 2) & 1u); /* transform_skip_context_enabled_flag */
    cats_hevc__bit(b, (rdpcm & 3u) > 1); /* implicit_rdpcm_enabled_flag */
    cats_hevc__bit(b, 1); /* explicit_rdpcm_enabled_flag */
    cats_hevc__bits(b, 0, 3); /* extended precision, intra smoothing, high precision offsets off */
    cats_hevc__bit(b, (rdpcm >> 3) & 1u); /* persistent_rice_adaptation_enabled_flag */
    cats_hevc__bit(b, 0); /* CABAC bypass alignment off */
  }
  cats_hevc__trail(b);
}

static inline void cats_hevc__sps_layers_v1541(cats_hevc__buf *b, const cats_hevc_config *cfg,
    unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, const cats_hevc_color_config *color, unsigned sao, unsigned reorder, unsigned max_tid, unsigned rdpcm, const cats_hevc__hrd_v1541 *hrd)
{
  cats_hevc__sps_layers_v1574(b, cfg, level, tier, depth, inter, format, color, sao, reorder, max_tid, rdpcm, hrd, 32);
}

static inline void cats_hevc__sps_layers_v1538(cats_hevc__buf *b, const cats_hevc_config *cfg,
    unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, const cats_hevc_color_config *color, unsigned sao, unsigned reorder, unsigned max_tid, unsigned rdpcm)
{
  cats_hevc__sps_layers_v1541(b, cfg, level, tier, depth, inter, format, color, sao, reorder, max_tid, rdpcm, NULL);
}

/* Buffering period and picture timing, H.265 D.2.2 / D.2.3. All lengths
 * fixed by write_hrd: 24-bit initial, 32-bit AU, 8-bit DPB. A BP starts
 * at each IDR; timing of that IDR is relative to the PREVIOUS BP. */
static inline void cats_hevc__timing_sei_v1541(cats_hevc__buf *out, cats_hevc__buf *b,
    const cats_hevc__hrd_v1541 *h, unsigned idr, uint32_t delay, uint32_t dpb, uint64_t frac, uint64_t den, uint32_t vbr_delay)
{
  if (idr) {
    uint32_t initial = h->vbr ? vbr_delay : h->initial_delay + (uint32_t)((frac * UINT64_C(720000)) / (den * h->bps));
    uint32_t full = (uint32_t)((uint64_t)h->cpb_units * 16u * 90000u / h->bps);
    cats_hevc__byte(b, 0);
    cats_hevc__byte(b, 11);
    cats_hevc__ue(b, 0);
    cats_hevc__bit(b, 0);
    cats_hevc__bit(b, 0);
    cats_hevc__bits(b, 0, 32); /* au_cpb_removal_delay_delta_minus1 */
    cats_hevc__bits(b, initial, 24);
    cats_hevc__bits(b, full - initial, 24);
    if (b->used)cats_hevc__trail(b);
  }
  cats_hevc__byte(b, 1);
  cats_hevc__byte(b, 5);
  cats_hevc__bits(b, delay - 1, 32);
  cats_hevc__bits(b, dpb, 8);
  cats_hevc__trail(b);
  cats_hevc__nal(out, 39, b);
  b->n = 0;
  b->used = 0;
}
/* fd_nut: ff_byte(s), then rbsp_trailing_bits. Size includes NAL header,
 * excludes the four-byte Annex B start code. Never counted as VCL data. */
static inline void cats_hevc__filler_v1541(cats_hevc__buf *out, size_t bytes)
{
  if (bytes < 3) {
    out->bad = 1;
    return;
  }
  cats_hevc__byte(out, 0);
  cats_hevc__byte(out, 0);
  cats_hevc__byte(out, 0);
  cats_hevc__byte(out, 1);
  cats_hevc__byte(out, 38u << 1);
  cats_hevc__byte(out, 1);
  for (bytes -= 3; bytes && !out->bad; --bytes)cats_hevc__byte(out, 255);
  cats_hevc__byte(out, 128);
}
static inline void cats_hevc__sps_layers_v1530(cats_hevc__buf *b, const cats_hevc_config *cfg,
    unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, const cats_hevc_color_config *color, unsigned sao, unsigned reorder, unsigned max_tid)
{
  cats_hevc__sps_layers_v1538(b, cfg, level, tier, depth, inter, format, color, sao, reorder, max_tid, 0);
}

static inline void cats_hevc__sps_reorder_v1527(cats_hevc__buf *b, const cats_hevc_config *cfg, unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, const cats_hevc_color_config *color, unsigned sao, unsigned reorder)
{
  cats_hevc__sps_layers_v1530(b, cfg, level, tier, depth, inter, format, color, sao, reorder, 0);
}

static inline void cats_hevc__sps_color_sao(cats_hevc__buf *b, const cats_hevc_config *cfg, unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, const cats_hevc_color_config *color, unsigned sao)
{
  cats_hevc__sps_reorder_v1527(b, cfg, level, tier, depth, inter, format, color, sao, 0);
}
static inline void cats_hevc__sps_color(cats_hevc__buf *b, const cats_hevc_config *cfg,
                                        unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format, const cats_hevc_color_config *color)
{
  cats_hevc__sps_color_sao(b, cfg, level, tier, depth, inter, format, color, 0);
}
static inline void cats_hevc__sps_format(cats_hevc__buf *b, const cats_hevc_config *cfg, unsigned level, unsigned tier, unsigned depth, unsigned inter, unsigned format)
{
  cats_hevc__sps_color(b, cfg, level, tier, depth, inter, format, NULL);
}
/* Prefix SEI at each IDR. Payload 137 (MDCV) and 144 (CLLI).
 * The same values are written into the MP4 sample description. */
static inline void cats_hevc__static_sei(cats_hevc__buf *out, cats_hevc__buf *b, const cats_hevc_color_config *color)
{
  unsigned i;
  if (!color || (!color->mastering_present && !color->light_present))return;
  if (color->mastering_present) {
    cats_hevc__byte(b, 137);
    cats_hevc__byte(b, 24);
    for (i = 0; i < 3; i++) {
      cats_hevc__bits(b, color->primary_x[i], 16);
      cats_hevc__bits(b, color->primary_y[i], 16);
    }
    cats_hevc__bits(b, color->white_x, 16);
    cats_hevc__bits(b, color->white_y, 16);
    cats_hevc__bits(b, color->max_luminance, 32);
    cats_hevc__bits(b, color->min_luminance, 32);
  }
  if (color->light_present) {
    cats_hevc__byte(b, 144);
    cats_hevc__byte(b, 4);
    cats_hevc__bits(b, color->max_cll, 16);
    cats_hevc__bits(b, color->max_fall, 16);
  }
  cats_hevc__trail(b);
  cats_hevc__nal(out, 39, b);
  b->n = 0;
  b->used = 0;
}
static inline void cats_hevc__sps_depth(cats_hevc__buf *b, const cats_hevc_config *cfg, unsigned level, unsigned tier, unsigned depth, unsigned inter)
{
  cats_hevc__sps_format(b, cfg, level, tier, depth, inter, 0);
}
static inline void cats_hevc__sps(cats_hevc__buf *b, const cats_hevc_config *cfg,
                                  unsigned level, unsigned tier)
{
  cats_hevc__sps_depth(b, cfg, level, tier, 8, 0);
}

static inline void cats_hevc__pps_filter_qp_wp_v1537(cats_hevc__buf *b, unsigned qp, unsigned deblock, unsigned adapt, int cb, int cr, unsigned slice_offsets, unsigned low_delay_b, unsigned weighted_b, unsigned weighted_p, unsigned transform_skip)
{
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, 0);
  cats_hevc__bit(b, 0);
  cats_hevc__bit(b, 0);
  cats_hevc__bits(b, 0, 3);
  cats_hevc__bit(b, 0); /* no sign-data hiding */
  cats_hevc__bit(b, low_delay_b); /* alternate CABAC init for B slices */
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, 0);
  cats_hevc__se(b, (int)qp - 26);
  cats_hevc__bit(b, 0); /* constrained intra */
  cats_hevc__bit(b, transform_skip); /* transform_skip_enabled_flag */
  cats_hevc__bit(b, 0); /* CU QP delta */
  cats_hevc__se(b, cb);
  cats_hevc__se(b, cr);
  cats_hevc__bit(b, slice_offsets);
  cats_hevc__bit(b, weighted_p);
  cats_hevc__bit(b, weighted_b); /* weighted_pred, weighted_bipred */
  cats_hevc__bit(b, 1); /* per-CU transquant bypass allowed */
  cats_hevc__bit(b, 0);
  cats_hevc__bit(b, 0); /* tiles and WPP */
  cats_hevc__bit(b, 0); /* across-slice filter */
  cats_hevc__bit(b, 1); /* deblocking control present */
  cats_hevc__bit(b, adapt);
  cats_hevc__bit(b, !deblock); /* slice override permission */
  if (deblock) {
    cats_hevc__se(b, 0); /* beta/tC offsets */
    cats_hevc__se(b, 0);
  }
  cats_hevc__bit(b, 0);
  cats_hevc__bit(b, low_delay_b); /* scaling and ref-list mods */
  cats_hevc__ue(b, 0); /* parallel merge level */
  cats_hevc__bit(b, 0);
  cats_hevc__bit(b, 0); /* slice/PPS extensions */
  cats_hevc__trail(b);
}

static inline void cats_hevc__pps_filter_qp_wp_v1532(cats_hevc__buf *b, unsigned qp, unsigned deblock, unsigned adapt, int cb, int cr, unsigned slice_offsets, unsigned low_delay_b, unsigned weighted_b, unsigned weighted_p)
{
  cats_hevc__pps_filter_qp_wp_v1537(b, qp, deblock, adapt, cb, cr, slice_offsets, low_delay_b, weighted_b, weighted_p, 0);
}

static inline void cats_hevc__pps_filter_qp_b_v1531(cats_hevc__buf *b, unsigned qp, unsigned deblock, unsigned adapt, int cb, int cr, unsigned slice_offsets, unsigned low_delay_b, unsigned weighted_b)
{
  cats_hevc__pps_filter_qp_wp_v1532(b, qp, deblock, adapt, cb, cr, slice_offsets, low_delay_b, weighted_b, 0);
}

static inline void cats_hevc__pps_filter_qp_b_v1524(cats_hevc__buf *b, unsigned qp, unsigned deblock, unsigned adapt, int cb, int cr, unsigned slice_offsets, unsigned low_delay_b)
{
  cats_hevc__pps_filter_qp_b_v1531(b, qp, deblock, adapt, cb, cr, slice_offsets, low_delay_b, 0);
}

/* Explicit weighted prediction: independent luma/chroma log2 denominators.
 * Offsets are in the ordinary 8-bit signalling domain. H.265 7.3.6.3/7.4.7.3.
 * Internal weight table; default legacy mode sets both denominators to 5. */
typedef struct {
  int w[2][3], o[2][3];
  unsigned denom[2];
} cats_hevc__wp_v1531;
static inline int cats_hevc__wp_base_v1534(const cats_hevc__wp_v1531 *wp, unsigned k)
{
  return 1 << wp->denom[k != 0];
}
static inline unsigned cats_hevc__wp_flag_v1534(const cats_hevc__wp_v1531 *wp, unsigned r, unsigned chroma)
{
  int base = cats_hevc__wp_base_v1534(wp, chroma);
  if (!chroma)return wp->w[r][0] != base || wp->o[r][0] != 0;
  return wp->w[r][1] != base || wp->o[r][1] != 0 || wp->w[r][2] != base || wp->o[r][2] != 0;
}
static inline int cats_hevc__wp_chroma_delta_v1534(const cats_hevc__wp_v1531 *wp, unsigned r, unsigned k)
{
  return wp->o[r][k] - 128 + (128 >> wp->denom[1]) * wp->w[r][k];
}
/* For P with one L0 reference or B with one reference in each list. */
static inline void cats_hevc__wp_table_v1532(cats_hevc__buf *b, unsigned format, const cats_hevc__wp_v1531 *wp, unsigned lists)
{
  unsigned l, k;
  cats_hevc__ue(b, wp->denom[0]);
  if (format != CATS_HEVC_400)cats_hevc__se(b, (int)wp->denom[1] - (int)wp->denom[0]);
  for (l = 0; l < lists; l++) {
    unsigned lf = cats_hevc__wp_flag_v1534(wp, l, 0), cf = cats_hevc__wp_flag_v1534(wp, l, 1);
    cats_hevc__bit(b, lf);
    if (format != CATS_HEVC_400)cats_hevc__bit(b, cf);
    if (lf) {
      cats_hevc__se(b, wp->w[l][0] - cats_hevc__wp_base_v1534(wp, 0));
      cats_hevc__se(b, wp->o[l][0]);
    }
    if (format != CATS_HEVC_400 && cf)for (k = 1; k < 3; k++) {
        cats_hevc__se(b, wp->w[l][k] - cats_hevc__wp_base_v1534(wp, k));
        cats_hevc__se(b, cats_hevc__wp_chroma_delta_v1534(wp, l, k));
      }
  }
}
/* Two active L0 pictures: all luma flags, all chroma flags, then parameters. */
static inline void cats_hevc__wp_table_l0_two_v1533(cats_hevc__buf *b, unsigned format, const cats_hevc__wp_v1531 *wp)
{
  unsigned r, k, lf[2], cf[2];
  cats_hevc__ue(b, wp->denom[0]);
  if (format != CATS_HEVC_400)cats_hevc__se(b, (int)wp->denom[1] - (int)wp->denom[0]);
  for (r = 0; r < 2; r++) {
    lf[r] = cats_hevc__wp_flag_v1534(wp, r, 0);
    cf[r] = cats_hevc__wp_flag_v1534(wp, r, 1);
    cats_hevc__bit(b, lf[r]);
  }
  if (format != CATS_HEVC_400)for (r = 0; r < 2; r++)cats_hevc__bit(b, cf[r]);
  for (r = 0; r < 2; r++) {
    if (lf[r]) {
      cats_hevc__se(b, wp->w[r][0] - cats_hevc__wp_base_v1534(wp, 0));
      cats_hevc__se(b, wp->o[r][0]);
    }
    if (format != CATS_HEVC_400 && cf[r])for (k = 1; k < 3; k++) {
        cats_hevc__se(b, wp->w[r][k] - cats_hevc__wp_base_v1534(wp, k));
        cats_hevc__se(b, cats_hevc__wp_chroma_delta_v1534(wp, r, k));
      }
  }
}

static inline void cats_hevc__wp_table_v1531(cats_hevc__buf *b, unsigned format, const cats_hevc__wp_v1531 *wp)
{
  cats_hevc__wp_table_v1532(b, format, wp, 2);
}

static inline void cats_hevc__pps_filter_qp_v1502(cats_hevc__buf *b, unsigned qp, unsigned deblock, unsigned adapt, int cb, int cr, unsigned slice_offsets)
{
  cats_hevc__pps_filter_qp_b_v1524(b, qp, deblock, adapt, cb, cr, slice_offsets, 0);
}

/* P at POC 1, then low-delay reference B pictures. RPS retains POC-1
 * and POC-2. List 0 uses the first, list 1 explicitly selects the second.
 * B uses P CABAC initialisation (H.265 7.3.6.1, 9.3.2.2). */
static inline void cats_hevc__slice_db(cats_hevc__buf *b, unsigned adapt, unsigned choice);
static inline void cats_hevc__ld_slice_header_v1532_v1582(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp, unsigned max_merge, unsigned tmvp_ld)
{
  cats_hevc__bit(b, 1);
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, is_b ? 0 : 1);
  cats_hevc__bits(b, poc & 15u, 4);
  cats_hevc__bit(b, !is_b);
  if (is_b) {
    cats_hevc__bit(b, 0); /* inline RPS, no inter RPS prediction */
    cats_hevc__ue(b, 2);
    cats_hevc__ue(b, 0);
    cats_hevc__ue(b, 0);
    cats_hevc__bit(b, 1);
    cats_hevc__ue(b, 0);
    cats_hevc__bit(b, 1);
  }
  if (tmvp_ld)cats_hevc__bit(b, is_b || (tmvp_ld & 2u)); /* first P after IDR has no temporal candidate */
  if (sao) {
    cats_hevc__bit(b, enabled);
    if (format != CATS_HEVC_400)cats_hevc__bit(b, enabled);
  }
  cats_hevc__bit(b, 0); /* one active picture per list */
  if (is_b) {
    cats_hevc__bit(b, 0); /* list0 default: POC-1 */
    cats_hevc__bit(b, 1);
    cats_hevc__bit(b, 1); /* list1: POC-2 */
    cats_hevc__bit(b, 0); /* mvd_l1_zero_flag */
  }
  cats_hevc__bit(b, is_b); /* B uses P context initialization; P unchanged */
  if (tmvp_ld && is_b)cats_hevc__bit(b, 1); /* collocated_from_l0_flag; one active reference */
  if (wp)cats_hevc__wp_table_v1532(b, format, wp, is_b ? 2u : 1u);
  cats_hevc__ue(b, 5u-max_merge); /* five_minus_max_num_merge_cand */
  cats_hevc__se(b, delta);
  if (slice_offsets) {
    cats_hevc__se(b, cb);
    cats_hevc__se(b, cr);
  }
  cats_hevc__slice_db(b, adapt, choice);
  cats_hevc__trail(b);
}
static inline void cats_hevc__ld_slice_header_v1532_v1579(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp, unsigned max_merge)
{
  cats_hevc__ld_slice_header_v1532_v1582(b, poc, delta, is_b, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, wp, max_merge, 0);
}
static inline void cats_hevc__ld_slice_header_v1532(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp)
{
  cats_hevc__ld_slice_header_v1532_v1579(b, poc, delta, is_b, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, wp, 1);
}
static inline void cats_hevc__ld_slice_header_v1531(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp)
{
  cats_hevc__ld_slice_header_v1532(b, poc, delta, is_b, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, is_b ? wp : NULL);
}
static inline void cats_hevc__ld_slice_header_v1526(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice)
{
  cats_hevc__ld_slice_header_v1531(b, poc, delta, is_b, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, NULL);
}
/* Closed GOP: I P B P B ... in decoding order. B is TRAIL_N, with
 * short-term POC-1 and POC+1 references; anchors are TRAIL_R. */
static inline void cats_hevc__future_slice_header_v1532_v1582(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned distance, unsigned forward_distance, unsigned keep_forward, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp, unsigned max_merge, unsigned tmvp_future)
{
  cats_hevc__bit(b, 1);
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, is_b ? 0 : 1);
  cats_hevc__bits(b, poc & 15u, 4);
  cats_hevc__bit(b, !is_b && distance == 1);
  if (is_b || distance != 1) {
    cats_hevc__bit(b, 0); /* inline RPS, no inter RPS prediction */
    cats_hevc__ue(b, 1);
    cats_hevc__ue(b, is_b ? 1u+(keep_forward != 0) : 0u);
    cats_hevc__ue(b, distance - 1);
    cats_hevc__bit(b, 1);
    if (is_b) {
      cats_hevc__ue(b, forward_distance - 1);
      cats_hevc__bit(b, 1);
      /* Retain the outer future anchor without adding it to L1. */
      if (keep_forward) {
        cats_hevc__ue(b, keep_forward - 1);
        cats_hevc__bit(b, 0);
      }
    }
  }
  if (tmvp_future)cats_hevc__bit(b, is_b || (tmvp_future & 2u)); /* bit 1 enables P anchor TMVP */
  if (sao) {
    cats_hevc__bit(b, enabled);
    if (format != CATS_HEVC_400)cats_hevc__bit(b, enabled);
  }
  cats_hevc__bit(b, 0); /* one active reference per list */
  if (is_b) {
    cats_hevc__bit(b, 0); /* default L0/L1, mvd_l1_zero=0 */
    cats_hevc__bit(b, 0);
    cats_hevc__bit(b, 0);
  }
  cats_hevc__bit(b, is_b); /* P CABAC initialization */
  if (tmvp_future && is_b)cats_hevc__bit(b, 0); /* collocated_from_l0_flag=0: future L1[0] */
  if (wp)cats_hevc__wp_table_v1532(b, format, wp, is_b ? 2u : 1u);
  cats_hevc__ue(b, 5u-max_merge);
  cats_hevc__se(b, delta);
  if (slice_offsets) {
    cats_hevc__se(b, cb);
    cats_hevc__se(b, cr);
  }
  cats_hevc__slice_db(b, adapt, choice);
  cats_hevc__trail(b);
}
static inline void cats_hevc__future_slice_header_v1532_v1579(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned distance, unsigned forward_distance, unsigned keep_forward, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp, unsigned max_merge)
{
  cats_hevc__future_slice_header_v1532_v1582(b, poc, delta, is_b, distance, forward_distance, keep_forward, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, wp, max_merge, 0);
}
static inline void cats_hevc__future_slice_header_v1532(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned distance, unsigned forward_distance, unsigned keep_forward, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp)
{
  cats_hevc__future_slice_header_v1532_v1579(b, poc, delta, is_b, distance, forward_distance, keep_forward, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, wp, 1);
}
static inline void cats_hevc__future_slice_header_v1531(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned distance, unsigned forward_distance, unsigned keep_forward, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice, const cats_hevc__wp_v1531 *wp)
{
  cats_hevc__future_slice_header_v1532(b, poc, delta, is_b, distance, forward_distance, keep_forward, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, is_b ? wp : NULL);
}
static inline void cats_hevc__future_slice_header_v1527(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned distance, unsigned forward_distance, unsigned keep_forward, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr, unsigned adapt, unsigned choice)
{
  cats_hevc__future_slice_header_v1531(b, poc, delta, is_b, distance, forward_distance, keep_forward, sao, enabled, format, slice_offsets, cb, cr, adapt, choice, NULL);
}
static inline void cats_hevc__ld_slice_header_v1524(cats_hevc__buf *b, unsigned poc, int delta, unsigned is_b, unsigned sao, unsigned enabled, unsigned format, unsigned slice_offsets, int cb, int cr)
{
  cats_hevc__ld_slice_header_v1526(b, poc, delta, is_b, sao, enabled, format, slice_offsets, cb, cr, 0, 0);
}

static inline void cats_hevc__pps_filter_adapt(cats_hevc__buf *b, unsigned qp, unsigned deblock, unsigned adapt)
{
  cats_hevc__pps_filter_qp_v1502(b, qp, deblock, adapt, 0, 0, 0);
}

static inline void cats_hevc__pps_filter(cats_hevc__buf *b, unsigned qp, unsigned deblock)
{
  cats_hevc__pps_filter_adapt(b, qp, deblock, 0);
}

static inline void cats_hevc__pps(cats_hevc__buf *b, unsigned qp)
{
  cats_hevc__pps_filter(b, qp, 0);
}

/* H.265 7.3.6.1: default PPS, disable, and four independent beta/tC pairs.
 * Values are offset_div2, so the table indices are shifted by twice these. */
#define CATS_HEVC__DB_MODES 6u
static const int8_t cats_hevc__db_offsets[CATS_HEVC__DB_MODES][2] = {
  {0, 0}, {0, 0}, {-2, -2}, {2, 2}, {-2, 2}, {2, -2}
};
static inline void cats_hevc__slice_db(cats_hevc__buf *b, unsigned adapt, unsigned choice)
{
  if (!adapt)return;
  cats_hevc__bit(b, choice != 0);
  if (choice) {
    cats_hevc__bit(b, choice == 1);
    if (choice != 1) {
      cats_hevc__se(b, cats_hevc__db_offsets[choice][0]);
      cats_hevc__se(b, cats_hevc__db_offsets[choice][1]);
    }
  }
}
static inline void cats_hevc__slice_header_qp_v1502(cats_hevc__buf *b, int delta, unsigned sao, unsigned enabled, unsigned format, unsigned adapt, unsigned choice, unsigned slice_offsets, int cb, int cr)
{
  cats_hevc__bit(b, 1); /* first slice */
  cats_hevc__bit(b, 0); /* preserve prior pictures' output */
  cats_hevc__ue(b, 0);  /* PPS */
  cats_hevc__ue(b, 2);  /* I slice */
  if (sao) {
    cats_hevc__bit(b, enabled);
    if (format != CATS_HEVC_400)cats_hevc__bit(b, enabled);
  }
  cats_hevc__se(b, delta);  /* QP delta */
  if (slice_offsets) {
    cats_hevc__se(b, cb);
    cats_hevc__se(b, cr);
  }
  cats_hevc__slice_db(b, adapt, choice);
  cats_hevc__trail(b);  /* byte_alignment(), before CABAC starts */
}

static inline void cats_hevc__slice_header_filters(cats_hevc__buf *b, int delta, unsigned sao, unsigned enabled, unsigned format, unsigned adapt, unsigned choice)
{
  cats_hevc__slice_header_qp_v1502(b, delta, sao, enabled, format, adapt, choice, 0, 0, 0);
}
static inline void cats_hevc__slice_header_sao(cats_hevc__buf *b, int delta, unsigned sao, unsigned enabled, unsigned format)
{
  cats_hevc__slice_header_filters(b, delta, sao, enabled, format, 0, 0);
}
static inline void cats_hevc__slice_header(cats_hevc__buf *b, int delta)
{
  cats_hevc__slice_header_sao(b, delta, 0, 0, 0);
}
static inline void cats_hevc__p_slice_header_qp_v1532_v1579(cats_hevc__buf *b, unsigned poc, int delta, unsigned distance, unsigned sao, unsigned enabled, unsigned format, unsigned adapt, unsigned choice, unsigned slice_offsets, int cb, int cr, const cats_hevc__wp_v1531 *wp, unsigned max_merge, unsigned tmvp)
{
  cats_hevc__bit(b, 1); /* first slice, TRAIL_R */
  cats_hevc__ue(b, 0);
  cats_hevc__ue(b, 1); /* PPS, P slice */
  cats_hevc__bits(b, poc & 15u, 4);
  cats_hevc__bit(b, distance == 0); /* first P/legacy: RPS from SPS */
  if (distance) {
    /* Inline short_term_ref_pic_set, index 1 (SPS contains one set).
     * Retain both POC-1 and POC-2. Distance 3 activates both in L0. */
    cats_hevc__bit(b, 0); /* inter_ref_pic_set_prediction_flag */
    cats_hevc__ue(b, 2);
    cats_hevc__ue(b, 0);
    cats_hevc__ue(b, 0);
    cats_hevc__bit(b, distance != 2);
    cats_hevc__ue(b, 0);
    cats_hevc__bit(b, distance != 1);
  }
  if (tmvp)cats_hevc__bit(b, 1); /* slice_temporal_mvp_enabled_flag */
  if (sao) {
    cats_hevc__bit(b, enabled);
    if (format != CATS_HEVC_400)cats_hevc__bit(b, enabled);
  }
  cats_hevc__bit(b, distance == 3); /* active-reference override */
  if (distance == 3)cats_hevc__ue(b, 1); /* two active L0 pictures */
  if (tmvp && distance == 3)cats_hevc__ue(b, 0); /* collocated_ref_idx: L0[0] */
  if (wp) {
    if (distance == 3)cats_hevc__wp_table_l0_two_v1533(b, format, wp);
    else cats_hevc__wp_table_v1532(b, format, wp, 1);
  }
  cats_hevc__ue(b, 5u-max_merge); /* five_minus_max_num_merge_cand */
  cats_hevc__se(b, delta);
  if (slice_offsets) {
    cats_hevc__se(b, cb);
    cats_hevc__se(b, cr);
  }
  cats_hevc__slice_db(b, adapt, choice);
  cats_hevc__trail(b);
}
static inline void cats_hevc__p_slice_header_qp_v1532(cats_hevc__buf *b, unsigned poc, int delta, unsigned distance, unsigned sao, unsigned enabled, unsigned format, unsigned adapt, unsigned choice, unsigned slice_offsets, int cb, int cr, const cats_hevc__wp_v1531 *wp)
{
  cats_hevc__p_slice_header_qp_v1532_v1579(b, poc, delta, distance, sao, enabled, format, adapt, choice, slice_offsets, cb, cr, wp, 1, 0);
}
static inline void cats_hevc__p_slice_header_qp_v1502(cats_hevc__buf *b, unsigned poc, int delta, unsigned distance, unsigned sao, unsigned enabled, unsigned format, unsigned adapt, unsigned choice, unsigned slice_offsets, int cb, int cr)
{
  cats_hevc__p_slice_header_qp_v1532(b, poc, delta, distance, sao, enabled, format, adapt, choice, slice_offsets, cb, cr, NULL);
}
static inline void cats_hevc__p_slice_header_ref_filters(cats_hevc__buf *b, unsigned poc, int delta, unsigned distance, unsigned sao, unsigned enabled, unsigned format, unsigned adapt, unsigned choice)
{
  cats_hevc__p_slice_header_qp_v1502(b, poc, delta, distance, sao, enabled, format, adapt, choice, 0, 0, 0);
}
static inline void cats_hevc__p_slice_header_ref_sao(cats_hevc__buf *b, unsigned poc, int delta, unsigned distance, unsigned sao, unsigned enabled, unsigned format)
{
  cats_hevc__p_slice_header_ref_filters(b, poc, delta, distance, sao, enabled, format, 0, 0);
}

static inline void cats_hevc__p_slice_header_ref(cats_hevc__buf *b, unsigned poc, int delta, unsigned distance)
{
  cats_hevc__p_slice_header_ref_sao(b, poc, delta, distance, 0, 0, 0);
}
static inline void cats_hevc__p_slice_header(cats_hevc__buf *b, unsigned poc, int delta)
{
  cats_hevc__p_slice_header_ref(b, poc, delta, 0);
}

/* Normative probability range and state-transition tables, H.265 9-46/9-47. */
static const uint8_t cats_hevc__lps[64][4] = {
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
static const uint8_t cats_hevc__next_lps[64] = {
  0, 0, 1, 2, 2, 4, 4, 5, 6, 7, 8, 9, 9, 11, 11, 12,
  13, 13, 15, 15, 16, 16, 18, 18, 19, 19, 21, 21, 22, 22, 23, 24,
  24, 25, 26, 26, 27, 27, 28, 29, 29, 30, 30, 30, 31, 32, 32, 33,
  33, 33, 34, 34, 35, 35, 35, 36, 36, 36, 37, 37, 37, 38, 38, 63
};

typedef struct {
  cats_hevc__buf *b;
  unsigned low, range, first, done;
  size_t pending, bins, read_bits;
} cats_hevc__cabac;

static inline uint8_t cats_hevc__ctx_init(unsigned init_value, unsigned qp)
{
  int m = (int)(init_value >> 4) * 5 - 45;
  int n = (int)(init_value & 15) * 8 - 16;
  int product = m * (int)qp;
  int pre = (product >= 0 ? product / 16 : -((-product + 15) / 16)) + n;
  if (pre < 1) pre = 1;
  if (pre > 126) pre = 126;
  return (uint8_t)(pre <= 63 ? (63 - pre) * 2 : (pre - 64) * 2 + 1);
}

static inline void cats_hevc__cabac_init(cats_hevc__cabac *c, cats_hevc__buf *b)
{
  c->b = b;
  c->low = 0;
  c->range = 510;
  c->first = 1;
  c->pending = 0;
  c->bins = 0;
  c->read_bits = 0;
  c->done = 0;
}

static inline void cats_hevc__output(cats_hevc__cabac *c, unsigned bit)
{
  if (c->first) c->first = 0;
  else cats_hevc__bit(c->b, bit);
  while (c->pending) {
    cats_hevc__bit(c->b, bit ^ 1u);
    --c->pending;
  }
}

static inline void cats_hevc__renorm(cats_hevc__cabac *c)
{
  while (c->range < 256) {
    if (c->low < 256) cats_hevc__output(c, 0);
    else if (c->low >= 512) {
      c->low -= 512;
      cats_hevc__output(c, 1);
    } else {
      c->low -= 256;
      ++c->pending;
    }
    c->low *= 2;
    c->range *= 2;
    ++c->read_bits;
  }
}

static inline void cats_hevc__bin(cats_hevc__cabac *c, uint8_t *context, unsigned bit)
{
  unsigned state = *context >> 1, mps = *context & 1u;
  unsigned lps = cats_hevc__lps[state][(c->range >> 6) & 3u];
  c->range -= lps;
  if (bit != mps) {
    c->low += c->range;
    c->range = lps;
    if (!state) mps ^= 1;
    state = cats_hevc__next_lps[state];
  } else if (state < 62) ++state;
  *context = (uint8_t)(state * 2 + mps);
  cats_hevc__renorm(c);
  ++c->bins;
}

static inline void cats_hevc__ep(cats_hevc__cabac *c, unsigned bit)
{
  c->low = c->low * 2 + (bit ? c->range : 0);
  if (c->low >= 1024) {
    c->low -= 1024;
    cats_hevc__output(c, 1);
  } else if (c->low < 512) cats_hevc__output(c, 0);
  else {
    c->low -= 512;
    ++c->pending;
  }
  ++c->bins;
  ++c->read_bits;
}

/* A terminating one flushes the arithmetic state AND writes the RBSP stop bit.
 * Only zero alignment is required afterward; do not append another stop bit. */
static inline void cats_hevc__term(cats_hevc__cabac *c, unsigned bit)
{
  c->range -= 2;
  if (bit) {
    size_t saved_read_bits = c->read_bits;
    c->low += c->range;
    c->range = 2;
    cats_hevc__renorm(c);
    c->read_bits = saved_read_bits; /* decoder does not renormalize term1 */
    cats_hevc__output(c, (c->low >> 9) & 1u);
    cats_hevc__bits(c->b, ((c->low >> 7) & 3u) | 1u, 2);
    c->done = 1;
  } else cats_hevc__renorm(c);
  ++c->bins;
}

static inline void cats_hevc__finish(cats_hevc__cabac *c)
{
  if (!c->done) c->b->bad = 1;
  cats_hevc__align(c->b);
}

/* The terminating-one flush also provides PCM's final arithmetic bit. The
 * following alignment bits are zero. Write raw samples to c->b next. */
static inline void cats_hevc__pcm_start(cats_hevc__cabac *c)
{
  cats_hevc__term(c, 1);
  cats_hevc__finish(c);
}

/* Restart only arithmetic coding after PCM samples; contexts and cumulative
 * bin/read-bit counts remain intact. */
static inline void cats_hevc__pcm_end(cats_hevc__cabac *c)
{
  c->low = 0;
  c->range = 510;
  c->first = 1;
  c->done = 0;
  c->pending = 0;
}

/* Append IDR_N_LP or TRAIL_R with CABAC zero-word stuffing (9.3.5.7).
 * Raw sample allowance is bit_depth times the coded sample count. */
static inline void cats_hevc__slice_nal_parts_tid(cats_hevc__buf *out, const cats_hevc__buf *header,
    const cats_hevc__buf *rbsp, size_t bins, unsigned cw, unsigned ch, unsigned depth, unsigned type, unsigned format, unsigned tid)
{
  size_t start = out->n;
  uint64_t raw_bits = (uint64_t)(depth * (cats_hevc__blocks(format) / 2u) / 2u) * cw * ch;
  /* Preserve historical 420 sample allowance, including its integer rounding. */
  uint64_t bin_bits = (uint64_t)bins * 32;
  cats_hevc__nal_parts_tid(out, type, header, rbsp, tid);
  if (bin_bits > raw_bits) {
    uint64_t minimum = ((bin_bits - raw_bits) * 3 + 1023) / 1024;
    while (!out->bad && (uint64_t)(out->n - start - 4) < minimum) {
      cats_hevc__byte(out, 0);
      cats_hevc__byte(out, 0);
      cats_hevc__byte(out, 3);
    }
  }
}

static inline void cats_hevc__slice_nal_parts(cats_hevc__buf *out, const cats_hevc__buf *header, const cats_hevc__buf *rbsp, size_t bins, unsigned cw, unsigned ch, unsigned depth, unsigned type, unsigned format)
{
  cats_hevc__slice_nal_parts_tid(out, header, rbsp, bins, cw, ch, depth, type, format, 0);
}

static inline void cats_hevc__slice_nal_format(cats_hevc__buf *out, const cats_hevc__buf *rbsp, size_t bins, unsigned cw, unsigned ch, unsigned depth, unsigned type, unsigned format)
{
  cats_hevc__slice_nal_parts(out, NULL, rbsp, bins, cw, ch, depth, type, format);
}

static inline void cats_hevc__slice_nal(cats_hevc__buf *out, const cats_hevc__buf *rbsp, size_t bins, unsigned cw, unsigned ch, unsigned depth, unsigned type)
{
  cats_hevc__slice_nal_format(out, rbsp, bins, cw, ch, depth, type, 0);
}
/* H.265 (08/2021) Annex A.4, Tables A.8-A.10. The emitted RExt PTL
 * has lower_bit_rate_constraint_flag=1, so HbrFactor=1. Main422 8-bit
 * is signalled as Main422 10. FormatCapabilityFactor is in eighths;
 * scale=2 denotes MinCrScaleFactor=0.5. Use VCL budget conservatively
 * for the whole AU including parameter sets, SEI and start codes.
 * The constant one-frame interval bound is intentionally stricter than
 * a full variable-size HRD schedule. This is not HRD/VBV signalling. */
static inline int cats_hevc__profile_limits(unsigned depth, unsigned format,
    unsigned *factor, unsigned *cap8, unsigned *scale)
{
  if ((depth != 8 && depth != 10 && depth != 12) || format > CATS_HEVC_400)return 0;
  *scale = 1;
  switch (format) {
  case CATS_HEVC_400:
    *factor = depth == 8 ? 667u : depth == 10 ? 833u : 1000u;
    *cap8 = depth;
    break;
  case CATS_HEVC_420:
    *factor = depth == 12 ? 1500u : 1000u;
    *cap8 = 3u * depth / 2u;
    break;
  case CATS_HEVC_422:
    *factor = depth == 12 ? 2000u : 1667u;
    *cap8 = 2u * (depth == 8 ? 10u : depth);
    *scale = 2;
    break;
  default:
    *factor = 250u * depth;
    *cap8 = 3u * depth;
    *scale = 2;
    break;
  }
  return 1;
}
static inline uint64_t cats_hevc__au_budget(unsigned max_br, unsigned max_cpb,
    uint32_t max_sr, unsigned min_cr, unsigned fps_num, unsigned fps_den,
    unsigned factor, unsigned cap8, unsigned scale)
{
  uint64_t br = (uint64_t)max_br * factor * fps_den / (UINT64_C(8) * fps_num);
  uint64_t cpb = (uint64_t)max_cpb * factor / 8;
  uint64_t cr_rate = (uint64_t)max_sr * cap8 * scale / (8u * min_cr);
  /* On overflow the exact quotient exceeds every supported CPB bound. */
  uint64_t cr = cr_rate > UINT64_MAX / fps_den ? UINT64_MAX : cr_rate * fps_den / fps_num;
  if (cpb < br)br = cpb;
  return cr < br ? cr : br;
}
static inline uint64_t cats_hevc__max_au_budget(unsigned fps_num, unsigned fps_den, unsigned depth, unsigned format)
{
  unsigned factor, cap8, scale;
  if (!fps_num || !fps_den || !cats_hevc__profile_limits(depth, format, &factor, &cap8, &scale))return 0;
  return cats_hevc__au_budget(800000, 800000, UINT32_C(4278190080), 4, fps_num, fps_den, factor, cap8, scale);
}
static inline int cats_hevc__choose_level_format_v1541(unsigned width, unsigned height,
    unsigned fps_num, unsigned fps_den, size_t peak_au_bytes,
    unsigned *level, unsigned *tier, unsigned depth, unsigned format, uint64_t hrd_bps, uint64_t hrd_cpb_bits)
{
  static const unsigned idc[13] = {30, 60, 63, 90, 93, 120, 123, 150, 153, 156, 180, 183, 186};
  static const uint32_t max_ps[13] = {36864, 122880, 245760, 552960, 983040,
                                      2228224, 2228224, 8912896, 8912896, 8912896, 35651584, 35651584, 35651584
                                     };
  static const uint32_t max_sr[13] = {552960, 3686400, 7372800, 16588800, 33177600,
                                      66846720, 133693440, 267386880, 534773760, 1069547520, 1069547520,
                                      2139095040, UINT32_C(4278190080)
                                     };
  static const uint32_t max_br[2][13] = {
    {128, 1500, 3000, 6000, 10000, 12000, 20000, 25000, 40000, 60000, 60000, 120000, 240000},
    {0, 0, 0, 0, 0, 30000, 50000, 100000, 160000, 240000, 240000, 480000, 800000}
  };
  static const uint32_t max_cpb[2][13] = {
    {350, 1500, 3000, 6000, 10000, 12000, 20000, 25000, 40000, 60000, 60000, 120000, 240000},
    {0, 0, 0, 0, 0, 30000, 50000, 100000, 160000, 240000, 240000, 480000, 800000}
  };
  static const unsigned min_cr[2][13] = {
    {2, 2, 2, 2, 2, 4, 4, 6, 8, 8, 8, 8, 6},
    {0, 0, 0, 0, 0, 4, 4, 4, 4, 4, 4, 4, 4}
  };
  uint64_t area = (uint64_t)width * height;
  unsigned i, t, factor, cap8, scale;
  if (!width || !height || !fps_num || !fps_den || !peak_au_bytes || !level || !tier ||
      !cats_hevc__profile_limits(depth, format, &factor, &cap8, &scale))return 0;
  for (i = 0; i < 13; i++) {
    if (area > max_ps[i] || (uint64_t)width * width > (uint64_t)max_ps[i] * 8 ||
        (uint64_t)height * height > (uint64_t)max_ps[i] * 8 ||
        area * fps_num > (uint64_t)max_sr[i]*fps_den) continue;
    for (t = 0; t < 2; t++) {
      if (!max_br[t][i]) continue;
      if (hrd_bps > (uint64_t)max_br[t][i]*factor || hrd_cpb_bits > (uint64_t)max_cpb[t][i]*factor)continue;
      if ((uint64_t)peak_au_bytes > cats_hevc__au_budget(max_br[t][i], max_cpb[t][i],
          max_sr[i], min_cr[t][i], fps_num, fps_den, factor, cap8, scale))continue;
      *level = idc[i];
      *tier = t;
      return 1;
    }
  }
  return 0;
}

static inline int cats_hevc__choose_level_format(unsigned width, unsigned height,
    unsigned fps_num, unsigned fps_den, size_t peak_au_bytes,
    unsigned *level, unsigned *tier, unsigned depth, unsigned format)
{
  return cats_hevc__choose_level_format_v1541(width, height, fps_num, fps_den, peak_au_bytes, level, tier, depth, format, 0, 0);
}

static inline int cats_hevc__choose_level(unsigned width, unsigned height, unsigned fps_num, unsigned fps_den, size_t peak_au_bytes, unsigned *level, unsigned *tier)
{
  return cats_hevc__choose_level_format(width, height, fps_num, fps_den, peak_au_bytes, level, tier, 8, 0);
}

/* Original 4x4 HEVC residual encoder, diagonal scan, Main profile syntax.
 * Normative tables: ITU-T H.265 (07/2024), clauses 9.3.2 and 9.3.3.
 * No transform-skip flag, no sign-data-hiding, no range-extension flags.
 * All context state is local to a slice; Y and Cb/Cr have distinct contexts.
 */
typedef struct {
  uint8_t lastx[2][3], lasty[2][3];
  uint8_t sig[2][9], gt1[2][4], gt2[2];
  uint8_t ts_sig[2], entropy_tools;
  uint8_t last8x[12], last8y[12], group8[2][2], sig8[2][6], sigdir8[6], sigbig[2][6], gt1extra[2][3][4], gt2extra[2][3];
  unsigned rice_stat[4]; /* separate luma/chroma x transform/bypass histories */
} cats_hevc__resctx;

/* Additional H.265 context initializers for grouped and directional residual coding.
 * Existing 4x4 context states remain shared where the standard requires it. */
static void cats_hevc__resctx8_init_v1575(cats_hevc__resctx *s, int qp, unsigned inter)
{
  static const uint8_t last[2][12] = {{125, 140, 153, 125, 127, 140, 109, 111, 143, 127, 111, 79}, {110, 95, 79, 125, 111, 110, 78, 110, 111, 111, 95, 94}};
  static const uint8_t cg[2][2][2] = {{{91, 171}, {134, 141}}, {{121, 140}, {61, 154}}};
  static const uint8_t sig[2][2][6] = {{{107, 125, 141, 179, 153, 125}, {136, 139, 111, 0, 0, 0}}, {{166, 183, 140, 136, 153, 154}, {151, 183, 140, 0, 0, 0}}};
  static const uint8_t sigbig[2][2][6] = {{{107, 125, 141, 179, 153, 125}, {136, 139, 111, 154, 154, 154}}, {{166, 183, 140, 136, 153, 154}, {151, 183, 140, 154, 154, 154}}};
  static const uint8_t gt1[2][2][3][4] = {
    {{{140, 152, 138, 139}, {153, 74, 149, 92}, {139, 107, 122, 152}}, {{140, 227, 122, 197}, {154, 154, 154, 154}, {154, 154, 154, 154}}},
    {{{154, 152, 167, 182}, {182, 134, 149, 136}, {153, 121, 136, 137}}, {{154, 167, 137, 182}, {154, 154, 154, 154}, {154, 154, 154, 154}}}
  };
  static const uint8_t gt2[2][2][3] = {{{153, 136, 167}, {152, 154, 154}}, {{167, 91, 122}, {167, 154, 154}}};
  unsigned i, j, k;
  for (i = 0; i < 12; i++)s->last8x[i] = s->last8y[i] = cats_hevc__ctx_init(last[inter][i], qp);
  for (i = 0; i < 6; i++)s->sigdir8[i] = cats_hevc__ctx_init(sig[inter][0][i], qp);
  for (i = 0; i < 2; i++) {
    for (j = 0; j < 2; j++)s->group8[i][j] = cats_hevc__ctx_init(cg[inter][i][j], qp);
    for (j = 0; j < 6; j++) {
      s->sig8[i][j] = cats_hevc__ctx_init(sig[inter][i][j], qp);
      s->sigbig[i][j] = cats_hevc__ctx_init(sigbig[inter][i][j], qp);
    }
    for (j = 0; j < 3; j++) {
      s->gt2extra[i][j] = cats_hevc__ctx_init(gt2[inter][i][j], qp);
      for (k = 0; k < 4; k++)s->gt1extra[i][j][k] = cats_hevc__ctx_init(gt1[inter][i][j][k], qp);
    }
  }
}
static void cats_hevc__resctx_init(cats_hevc__resctx *s, int qp)
{
  static const uint8_t last[2][3] = {{110, 110, 124}, {108, 123, 63}};
  static const uint8_t sig[2][9] = {
    {111, 111, 125, 110, 110, 94, 124, 108, 124},
    {140, 139, 182, 182, 152, 136, 152, 136, 153}
  };
  static const uint8_t gt1[2][4] = {{140, 92, 137, 138}, {140, 179, 166, 182}};
  static const uint8_t gt2[2] = {138, 152};
  unsigned p, i;
  cats_hevc__resctx8_init_v1575(s, qp, 0);
  s->ts_sig[0] = cats_hevc__ctx_init(141, qp);
  s->ts_sig[1] = cats_hevc__ctx_init(111, qp);
  s->entropy_tools = 0;
  memset(s->rice_stat, 0, sizeof(s->rice_stat));
  for (p = 0; p < 2; p++) {
    for (i = 0; i < 3; i++) s->lastx[p][i] = s->lasty[p][i] = cats_hevc__ctx_init(last[p][i], qp);
    for (i = 0; i < 9; i++) s->sig[p][i] = cats_hevc__ctx_init(sig[p][i], qp);
    for (i = 0; i < 4; i++) s->gt1[p][i] = cats_hevc__ctx_init(gt1[p][i], qp);
    s->gt2[p] = cats_hevc__ctx_init(gt2[p], qp);
  }
}

/* P-slice initialization values, H.265 tables 9-5 through 9-40.
 * Contexts for 4x4 residuals, including all three scan orders. */
static void cats_hevc__resctx_init_p(cats_hevc__resctx *s, int qp)
{
  static const uint8_t last[2][3] = {{125, 110, 94}, {108, 123, 108}};
  static const uint8_t sig[2][9] = {{155, 154, 139, 153, 139, 123, 123, 63, 153},
    {170, 153, 123, 123, 107, 121, 107, 121, 167}
  };
  static const uint8_t gt1[2][4] = {{154, 196, 196, 167}, {169, 194, 166, 167}};
  static const uint8_t gt2[2] = {107, 107};
  unsigned p, i;
  cats_hevc__resctx8_init_v1575(s, qp, 1);
  s->ts_sig[0] = s->ts_sig[1] = cats_hevc__ctx_init(140, qp);
  s->entropy_tools = 0;
  memset(s->rice_stat, 0, sizeof(s->rice_stat));
  for (p = 0; p < 2; p++) {
    for (i = 0; i < 3; i++)s->lastx[p][i] = s->lasty[p][i] = cats_hevc__ctx_init(last[p][i], qp);
    for (i = 0; i < 9; i++)s->sig[p][i] = cats_hevc__ctx_init(sig[p][i], qp);
    for (i = 0; i < 4; i++)s->gt1[p][i] = cats_hevc__ctx_init(gt1[p][i], qp);
    s->gt2[p] = cats_hevc__ctx_init(gt2[p], qp);
  }
}

static void cats_hevc__rem(cats_hevc__cabac *c, unsigned rem, unsigned rice)
{
  unsigned ones, bits = rice, i;
  if (rem < (3u << rice)) {
    ones = rem >> rice;
    rem &= (1u << rice) -1u;
  } else {
    rem -= 3u << rice;
    while (rem >= (1u << bits)) {
      rem -= 1u << bits;
      ++bits;
    }
    ones = 3u+bits - rice;
  }
  for (i = 0; i < ones; i++) cats_hevc__ep(c, 1);
  cats_hevc__ep(c, 0);
  for (i = bits; i > 0; i--) cats_hevc__ep(c, (rem >> (i - 1)) & 1u);
}

/* coeff[] is raster-order signed residual/quantized coefficients.
 * Caller emits cbf=0 instead of calling this for an all-zero block.
 * Return number of coded nonzero coefficients (zero produces no syntax).
 */
static unsigned cats_hevc__residual_scan_v1540(cats_hevc__cabac *c, cats_hevc__resctx *s,
    const int coeff[16], int chroma, unsigned direction, unsigned bypass)
{
  static const uint8_t scans[3][16] = {
    {0, 4, 1, 8, 5, 2, 12, 9, 6, 3, 13, 10, 7, 14, 11, 15},
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
    {0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15}
  };
  static const uint8_t sigctx[16] = {0, 1, 4, 5, 2, 3, 4, 5, 6, 6, 8, 8, 7, 7, 8, 8};
  const uint8_t *scan = scans[direction];
  unsigned level[16], negative[16], greater[8] = {0}, n = 0, k, p = (chroma != 0), a;
  unsigned c1 = 1, first = 16, g2 = 0, xy[2];
  unsigned persistent = (s->entropy_tools >> 1) & 1u, slot = 2u * (1u-p) + (bypass != 0),
                                                      rice = persistent ? s->rice_stat[slot] / 4u : 0u, initial_rice = rice, updated = 0;
  int last = 15, j;
  while (last >= 0 && !coeff[scan[last]]) --last;
  if (last < 0) return 0;
  xy[0] = scan[last] & 3u;
  xy[1] = scan[last] >> 2;
  if (direction == 2) {
    unsigned swap = xy[0];
    xy[0] = xy[1];
    xy[1] = swap;
  }
  for (a = 0; a < 2; a++) {
    uint8_t *ctx = a ? s->lasty[p] : s->lastx[p];
    for (k = 0; k < xy[a]; k++) cats_hevc__bin(c, &ctx[k], 1);
    if (xy[a] < 3) cats_hevc__bin(c, &ctx[xy[a]], 0);
  }
  for (j = last; j >= 0; j--) {
    int value = coeff[scan[j]];
    if (j != last) cats_hevc__bin(c, (s->entropy_tools & 1u) && bypass ? &s->ts_sig[p] : &s->sig[p][sigctx[scan[j]]], value != 0);
    if (value) {
      negative[n] = (value < 0);
      level[n++] = (unsigned)(value < 0 ? -value : value);
    }
  }
  for (k = 0; k < n && k < 8; k++) {
    greater[k] = (level[k] > 1);
    cats_hevc__bin(c, &s->gt1[p][c1], greater[k]);
    if (greater[k]) {
      c1 = 0;
      if (first == 16) first = k;
    } else if (c1 && c1 < 3) ++c1;
  }
  if (first != 16) {
    g2 = (level[first] > 2);
    cats_hevc__bin(c, &s->gt2[p], g2);
  }
  for (k = 0; k < n; k++) cats_hevc__ep(c, negative[k]);
  for (k = 0; k < n; k++) {
    unsigned base = k < 8 ? 1u+greater[k] + (k == first ? g2 : 0u) : 1u;
    if (k >= 8 || base == (k == first ? 3u : 2u)) {
      unsigned rem = level[k] - base;
      cats_hevc__rem(c, rem, rice);
      if ((persistent || rice < 4) && level[k] > (3u << rice)) ++rice;
      /* H.265 persistent Rice statistics: update only at the first
       * remaining-level syntax element in this 4x4 coefficient group.
       * Quantized and bypassed levels have a bounded 16-bit range. */
      if (persistent && !updated) {
        if (rem >= (3u << initial_rice))++s->rice_stat[slot];
        else if (2u * rem < (1u << initial_rice) && s->rice_stat[slot])--s->rice_stat[slot];
        updated = 1;
      }
    }
  }
  return n;
}

/* H.265 9.3.3: grouped 8/16/32 residual, diagonal and 8x8 directional scans.
 * Encode in reverse scan order; the first and last group flags are inferred.
 * Sign hiding is disabled by the encoder PPS. This path uses ordinary DCT,
 * including the same persistent-Rice state as other transformed TUs. */
static unsigned cats_hevc__residual_big_scan_v1576(cats_hevc__cabac *c, cats_hevc__resctx *s, const int *coeff, unsigned chroma, unsigned size, unsigned direction)
{
  static const unsigned scans[3][16] = {{0, 4, 1, 8, 5, 2, 12, 9, 6, 3, 13, 10, 7, 14, 11, 15}, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15}, {0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15}};
  const unsigned *scan = scans[direction];
  unsigned gx[64], gy[64], groups[8][8] = {{0}}, pos[1024], i, j, a, xy[2], prefix[2], suffix[2] = {0}, sbits[2] = {0}, count = 0, previous_c1 = 1;
  unsigned group_size = size / 4, lg = size == 8 ? 3u : size == 16 ? 4u : 5u, ng = 0, diag;
  int last = (int)(size * size) -1, g;
  if (direction) {
    for (i = 0; i < group_size * group_size; i++) {
      gx[ng] = direction == 1 ? i % group_size : i / group_size;
      gy[ng++] = direction == 1 ? i / group_size : i % group_size;
    }
  } else for (diag = 0; diag < 2 * group_size - 1; diag++) {
      unsigned x0 = diag < group_size ? 0 : diag - group_size + 1, x1 = diag < group_size ? diag : group_size - 1;
      for (i = x0; i <= x1; i++) {
        gx[ng] = i;
        gy[ng++] = diag - i;
      }
    }
  for (i = 0; i < ng; i++)for (j = 0; j < 16; j++) {
      unsigned x = 4 * gx[i] + (scan[j] & 3), y = 4 * gy[i] + (scan[j] >> 2);
      pos[16 * i + j] = size * y + x;
      if (coeff[size * y + x])groups[gy[i]][gx[i]] = 1;
    }
  while (last >= 0 && !coeff[pos[last]])--last;
  if (last < 0)return 0;
  xy[0] = pos[last] & (size - 1);
  xy[1] = pos[last] >> lg;
  if (direction == 2) {
    unsigned swap = xy[0];
    xy[0] = xy[1];
    xy[1] = swap;
  }
  for (a = 0; a < 2; a++) {
    unsigned shift = chroma ? lg - 2 : ((lg + 1) >> 2), offset = chroma ? 0 : 3 * (lg - 3) + ((lg - 1) >> 2), max = 2 * lg - 1;
    uint8_t *ctx = chroma ? (a ? s->lasty[1] : s->lastx[1]) : (a ? s->last8y : s->last8x) + offset;
    prefix[a] = xy[a];
    if (xy[a] >= 4) {
      unsigned bits = 1;
      while (xy[a] >= (4u << bits))++bits;
      prefix[a] = 2 * (bits + 1) + ((xy[a] >> bits) & 1u);
      sbits[a] = bits;
      suffix[a] = xy[a] & ((1u << bits) -1u);
    }
    for (i = 0; i < prefix[a]; i++)cats_hevc__bin(c, &ctx[i >> shift], 1);
    if (prefix[a] < max)cats_hevc__bin(c, &ctx[prefix[a] >> shift], 0);
  }
  for (a = 0; a < 2; a++)for (i = sbits[a]; i > 0; i--)cats_hevc__ep(c, (suffix[a] >> (i - 1)) & 1u);
  /* DC group is implicitly significant, even when all its coefficients are zero. */
  groups[0][0] = 1;
  for (g = last / 16; g >= 0; --g) {
    unsigned x = gx[g], y = gy[g], right = x + 1 < group_size ? groups[y][x + 1] : 0, below = y + 1 < group_size ? groups[y + 1][x] : 0;
    unsigned n = 0, level[16], negative[16], gt[8] = {0}, first = 16, g2 = 0, c1 = 1, ctxset;
    unsigned persistent = (s->entropy_tools >> 1) & 1u, slot = 2u * (1u-chroma), rice = persistent ? s->rice_stat[slot] / 4u : 0u, initial = rice, updated = 0;
    int k, top = g == last / 16 ? last % 16 : 15;
    if (g != last / 16 && g)cats_hevc__bin(c, &s->group8[chroma][right || below], groups[y][x]);
    if (!groups[y][x])continue;
    for (k = top; k >= 0; --k) {
      unsigned local = scan[k], lx = local & 3u, ly = local >> 2, idx;
      int v = coeff[pos[16 * g + k]];
      if (!(g == last / 16 && k == top) && !(g && g != last / 16 && k == 0 && !n)) {
        uint8_t *ctx;
        if (!k && !g)ctx = &s->sig[chroma][0];
        else {
          if (!k)idx = 2;
          else if (right && below)idx = 2;
          else if (right)idx = ly == 0 ? 2u : ly == 1 ? 1u : 0u;
          else if (below)idx = lx == 0 ? 2u : lx == 1 ? 1u : 0u;
          else idx = lx + ly == 0 ? 2u : lx + ly < 3 ? 1u : 0u;
          /* no-neighbor case: positions with x+y==1 or 2 -> 1;
           * x+y==3 or more -> 0 (DC handled separately). */
          if (!chroma && g)idx += 3;
          ctx = size == 8 ? (!chroma && direction ? &s->sigdir8[idx] : &s->sig8[chroma][idx]) : &s->sigbig[chroma][idx];
        }
        cats_hevc__bin(c, ctx, v != 0);
      }
      if (v) {
        level[n] = (unsigned)abs(v);
        negative[n++] = (unsigned)(v < 0);
      }
    }
    if (!n)continue;
    ctxset = (!chroma && g ? 2u : 0u) + (g != last / 16 && previous_c1 == 0);
    for (i = 0; i < n && i < 8; i++) {
      uint8_t *ctx = ctxset ? &s->gt1extra[chroma][ctxset - 1][c1] : &s->gt1[chroma][c1];
      gt[i] = level[i] > 1;
      cats_hevc__bin(c, ctx, gt[i]);
      if (gt[i]) {
        c1 = 0;
        if (first == 16)first = i;
      } else if (c1 && c1 < 3)++c1;
    }
    previous_c1 = c1;
    if (first != 16) {
      g2 = level[first] > 2;
      cats_hevc__bin(c, ctxset ? &s->gt2extra[chroma][ctxset - 1] : &s->gt2[chroma], g2);
    }
    for (i = 0; i < n; i++)cats_hevc__ep(c, negative[i]);
    for (i = 0; i < n; i++) {
      unsigned base = i < 8 ? 1u+gt[i] + (i == first ? g2 : 0u) : 1u;
      if (i >= 8 || base == (i == first ? 3u : 2u)) {
        unsigned rem = level[i] - base;
        cats_hevc__rem(c, rem, rice);
        if ((persistent || rice < 4) && level[i] > (3u << rice))++rice;
        if (persistent && !updated) {
          if (rem >= (3u << initial))++s->rice_stat[slot];
          else if (2u * rem < (1u << initial) && s->rice_stat[slot])--s->rice_stat[slot];
          updated = 1;
        }
      }
    }
    count += n;
  }
  return count;
}
static unsigned cats_hevc__residual_big_v1575(cats_hevc__cabac *c, cats_hevc__resctx *s, const int *coeff, unsigned chroma, unsigned size)
{
  return cats_hevc__residual_big_scan_v1576(c, s, coeff, chroma, size, 0);
}
static inline unsigned cats_hevc__residual8_v1575(cats_hevc__cabac *c, cats_hevc__resctx *s, const int coeff[64], unsigned chroma)
{
  return cats_hevc__residual_big_v1575(c, s, coeff, chroma, 8);
}

static inline unsigned cats_hevc__residual_scan(cats_hevc__cabac *c, cats_hevc__resctx *s,
    const int coeff[16], int chroma, unsigned direction)
{
  return cats_hevc__residual_scan_v1540(c, s, coeff, chroma, direction, 0);
}

static inline unsigned cats_hevc__residual(cats_hevc__cabac *c, cats_hevc__resctx *s, const int coeff[16], int chroma)
{
  return cats_hevc__residual_scan(c, s, coeff, chroma, 0);
}

/* The integer transform matrices and inverse scaling follow H.265 8.6.
 * Forward quantization is this encoder's choice; decoder reconstruction is
 * calculated locally so later predictions use the decoded, clipped pixels. */
static inline int cats_hevc__sar(int v, unsigned s)
{
  return v >= 0 ? (int)((unsigned)v >> s) :
         -(int)(((unsigned)(-v) + ((1u << s) - 1u)) >> s);
}
static inline int cats_hevc__clip16(int v)
{
  return v < -32768 ? -32768 : v > 32767 ? 32767 : v;
}
static inline uint16_t cats_hevc__clip_sample(int v, unsigned depth)
{
  int maxval = (1 << depth) -1;
  return (uint16_t)(v < 0 ? 0 : v > maxval ? maxval : v);
}
static void cats_hevc__predict_dc(const uint16_t *rec, unsigned stride,
                                  unsigned x, unsigned y, int chroma,
                                  int pred[16], unsigned depth)
{
  int left[4], top[4], dc = 4, mid = 1 << (depth - 1);
  unsigned i, j;
  for (i = 0; i < 4; i++) {
    top[i] = y ? rec[(size_t)(y - 1) * stride + x + i] :
             x ? rec[(size_t)y * stride + x - 1] : mid;
    left[i] = x ? rec[(size_t)(y + i) * stride + x - 1] :
              y ? rec[(size_t)(y - 1) * stride + x] : mid;
    dc += top[i] + left[i];
  }
  dc >>= 3;
  for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) pred[j * 4 + i] = dc;
  if (!chroma) {
    pred[0] = (left[0] + 2 * dc + top[0] + 2) >> 2;
    for (i = 1; i < 4; i++) {
      pred[i] = (top[i] + 3 * dc + 2) >> 2;
      pred[i * 4] = (left[i] + 3 * dc + 2) >> 2;
    }
  }
}
/* Availability follows CTU raster order and 4x4 Morton order within a CTU.
 * References are substituted in order from lower-left to upper-right. */
static inline unsigned cats_hevc__z4(unsigned x, unsigned y)
{
  x = (x & 63u) >> 2;
  y = (y & 63u) >> 2;
  return (x & 1u) | ((y & 1u) << 1) | ((x & 2u) << 1) | ((y & 2u) << 2) | ((x & 4u) << 2) | ((y & 4u) << 3) | ((x & 8u) << 3) | ((y & 8u) << 4);
}
static inline int cats_hevc__intra_available_v1574(int x, int y, unsigned bx, unsigned by, unsigned w, unsigned h, unsigned ctu)
{
  if (x < 0 || y < 0 || (unsigned)x>=w || (unsigned)y >= h)return 0;
  if ((unsigned)y / ctu != by / ctu)return (unsigned)y / ctu < by / ctu;
  if ((unsigned)x / ctu != bx / ctu)return (unsigned)x / ctu < bx / ctu;
  return cats_hevc__z4((unsigned)x, (unsigned)y) < cats_hevc__z4(bx, by);
}
static void cats_hevc__predict_intra_v1574(const uint16_t *rec, unsigned stride, unsigned height,
    unsigned x, unsigned y, unsigned mode, unsigned depth, int pred[16], unsigned sx, unsigned sy, int chroma, unsigned no_boundary_filter, unsigned ctu)
{
  static const int angle[33] = {32, 26, 21, 17, 13, 9, 5, 2, 0, -2, -5, -9, -13, -17, -21, -26, -32, -26, -21, -17, -13, -9, -5, -2, 0, 2, 5, 9, 13, 17, 21, 26, 32};
  static const unsigned inverse[9] = {0, 4096, 1638, 910, 630, 482, 390, 315, 256};
  static const unsigned mag[9] = {0, 2, 5, 9, 13, 17, 21, 26, 32};
  int edge[17], top[9], left[9], store[17],*ref = store + 8;
  int i, j, first = -1;
  if (mode == 1) {
    cats_hevc__predict_dc(rec, stride, x, y, chroma, pred, depth);
    return;
  }
  for (i = 0; i < 17; i++) {
    int rx = i < 9 ? (int)x - 1 : (int)x + i - 9, ry = i < 8 ? (int)y + 7 - i : (int)y - 1;
    if (rx >= 0 && ry >= 0 && cats_hevc__intra_available_v1574(rx * (1 << sx), ry * (1 << sy), x << sx, y << sy, stride << sx, height << sy, ctu)) {
      edge[i] = rec[(size_t)ry * stride + (unsigned)rx];
      if (first < 0)first = i;
    } else edge[i] = -1;
  }
  if (first < 0)for (i = 0; i < 17; i++)edge[i] = 1 << (depth - 1);
  else {
    for (i = 0; i < first; i++)edge[i] = edge[first];
    for (i = first + 1; i < 17; i++)if (edge[i] < 0)edge[i] = edge[i - 1];
  }
  for (i = 0; i < 9; i++) {
    top[i] = edge[8 + i];
    left[i] = edge[8 - i];
  }
  if (mode == 0) {
    for (j = 0; j < 4; j++)for (i = 0; i < 4; i++)
        pred[j * 4 + i] = ((3 - i) * left[j + 1] + (i + 1) * top[5] + (3 - j) * top[i + 1] + (j + 1) * left[5] + 4) >> 3;
  } else {
    int vertical = mode >= 18, a = angle[mode - 2];
    const int *mainref = vertical ? top : left,*side = vertical ? left : top;
    for (i = 0; i < 9; i++)ref[i] = mainref[i];
    if (a < 0) {
      unsigned k = 1;
      while (mag[k] != (unsigned) - a)++k;
      for (i = -1; i > cats_hevc__sar(4 * a, 5); i--)ref[i] = side[((unsigned) - i * inverse[k] + 128) >> 8];
    }
    for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
        int along = vertical ? i : j, across = vertical ? j : i;
        int delta = (across + 1) * a, base = cats_hevc__sar(delta, 5), frac = delta - 32 * base;
        int pos = along + base + 1, v = ref[pos];
        if (frac)v = ((32 - frac) * v + frac * ref[pos + 1] + 16) >> 5;
        if (!chroma && !no_boundary_filter && !a && !along)v = cats_hevc__clip_sample(v + cats_hevc__sar(side[across + 1] - side[0], 1), depth);
        pred[j * 4 + i] = v;
      }
  }
}
/* H.265 8.6.1/Table 8-10; minimum is -QpBdOffset for transforms,
 * and zero for chroma deblocking. ChromaArrayType 2/3 use min(qPi,51). */
static inline int cats_hevc__chroma_qp_v1502(int qp, unsigned format, int minimum)
{
  static const int map[14] = {29, 30, 31, 32, 33, 33, 34, 34, 35, 35, 36, 36, 37, 37};
  if (qp < minimum)qp = minimum;
  if (qp > 57)qp = 57;
  if (format == CATS_HEVC_420)return qp < 30 ? qp : qp <= 43 ? map[qp - 30] : qp - 6;
  return qp > 51 ? 51 : qp;
}
static void cats_hevc__quant_reconstruct(const int residual[16], int coeff[16],
    int recon[16], int qp, int chroma, unsigned depth, int inter, unsigned policy)
{
  static const int matrix[2][4][4] = {
    {{29, 55, 74, 84}, {74, 74, 0, -74}, {84, -29, -74, 55}, {55, -84, 74, -29}},
    {{64, 64, 64, 64}, {83, 36, -36, -83}, {64, -64, -64, 64}, {36, -83, 83, -36}}
  };
  static const unsigned level_scale[6] = {40, 45, 51, 57, 64, 72};
  const int (*m)[4] = matrix[chroma != 0 || inter != 0];
  int tmp[16], d[16];
  unsigned x, y, k, step, shift = depth - 7;
  if (chroma)qp = cats_hevc__chroma_qp_v1502(qp, chroma == 1 ? CATS_HEVC_420 : CATS_HEVC_444, -6 * (int)(depth - 8));
  qp += 6 * (int)(depth - 8);
  step = level_scale[(unsigned)qp % 6] << ((unsigned)qp / 6);
  for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) {
      int sum = 0;
      for (k = 0; k < 4; k++) sum += m[x][k] * residual[y * 4 + k];
      tmp[y * 4 + x] = cats_hevc__sar(sum + (1 << (shift - 1)), shift);
    }
  for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) {
      int sum = 0, v;
      unsigned a;
      for (k = 0; k < 4; k++) sum += m[y][k] * tmp[k * 4 + x];
      v = cats_hevc__sar(sum + 128, 8);
      a = (unsigned)(v < 0 ? -v : v);
      /* Nearest (0), floor (1), quarter offset (2), three-quarter
       * offset (3), nearest with unit AC pruning (4), DC-only (5),
       * and zero residual (6). All are legal quantized levels. */
      unsigned bias = policy == 1 ? 0u : policy == 2 ? step / 4 : policy == 3 ? step - step / 4 : step / 2;
      unsigned level = ((a << shift) + bias) / step;
      if (policy == 6 || ((x || y) && (policy == 5 || (policy == 4 && level == 1))))level = 0;
      coeff[y * 4 + x] = (int)level * (v < 0 ? -1 : 1);
      /* Default 4x4 scaling list, with QpBdOffset and bit-depth shift. */
      d[y * 4 + x] = cats_hevc__clip16(cats_hevc__sar(coeff[y * 4 + x] * (int)step + (1 << (shift - 1)), shift));
    }
  for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) {
      int sum = 0;
      for (k = 0; k < 4; k++) sum += m[k][y] * d[k * 4 + x];
      tmp[y * 4 + x] = cats_hevc__clip16(cats_hevc__sar(sum + 64, 7));
    }
  for (y = 0; y < 4; y++) for (x = 0; x < 4; x++) {
      int sum = 0;
      for (k = 0; k < 4; k++) sum += m[k][x] * tmp[y * 4 + k];
      recon[y * 4 + x] = cats_hevc__sar(sum + (1 << (19 - depth)), 20 - depth);
    }
}
/* Normative 8x8 integer DCT and inverse scaling; independent of any SDK. */
static unsigned cats_hevc__quant8_v1575(const int residual[64], int coeff[64], int recon[64], int qp, unsigned chroma, unsigned depth)
{
  static const int m[8][8] = {
    {64, 64, 64, 64, 64, 64, 64, 64}, {89, 75, 50, 18, -18, -50, -75, -89},
    {83, 36, -36, -83, -83, -36, 36, 83}, {75, -18, -89, -50, 50, 89, 18, -75},
    {64, -64, -64, 64, 64, -64, -64, 64}, {50, -89, 18, 75, -75, -18, 89, -50},
    {36, -83, 83, -36, -36, 83, -83, 36}, {18, -50, 75, -89, 89, -75, 50, -18}
  };
  static const unsigned scales[6] = {40, 45, 51, 57, 64, 72};
  int tmp[64], d[64];
  unsigned x, y, k, nz = 0, shift = depth - 6, step;
  if (chroma)qp = cats_hevc__chroma_qp_v1502(qp, chroma == 1 ? CATS_HEVC_420 : CATS_HEVC_444, -6 * (int)(depth - 8));
  qp += 6 * (int)(depth - 8);
  step = scales[(unsigned)qp % 6] << ((unsigned)qp / 6);
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      int v = 0;
      for (k = 0; k < 8; k++)v += m[x][k] * residual[8 * y + k];
      tmp[8 * y + x] = cats_hevc__sar(v + (1 << (shift - 1)), shift);
    }
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      int v = 0;
      unsigned level;
      for (k = 0; k < 8; k++)v += m[y][k] * tmp[8 * k + x];
      v = cats_hevc__sar(v + 256, 9);
      level = (((unsigned)abs(v) << shift) + step / 2) / step;
      coeff[8 * y + x] = (int)level * (v < 0 ? -1 : 1);
      nz += level != 0;
      d[8 * y + x] = cats_hevc__clip16(cats_hevc__sar(coeff[8 * y + x] * (int)step + (1 << (shift - 1)), shift));
    }
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      int v = 0;
      for (k = 0; k < 8; k++)v += m[k][y] * d[8 * k + x];
      tmp[8 * y + x] = cats_hevc__clip16(cats_hevc__sar(v + 64, 7));
    }
  for (y = 0; y < 8; y++)for (x = 0; x < 8; x++) {
      int v = 0;
      for (k = 0; k < 8; k++)v += m[k][x] * tmp[8 * y + k];
      recon[8 * y + x] = cats_hevc__sar(v + (1 << (19 - depth)), 20 - depth);
    }
  return nz;
}
/* H.265 integer transform constants, folded by cosine symmetry.
 * The 16/32 matrices use the same normative values, not rounded floats. */
static int cats_hevc__dct_entry_v1575(unsigned k, unsigned x, unsigned n)
{
  static const int m[33] = {90, 90, 90, 90, 89, 88, 87, 85, 83, 82, 80, 78, 75, 73, 70, 67, 64, 61, 57, 54, 50, 46, 43, 38, 36, 31, 25, 22, 18, 13, 9, 4, 0};
  unsigned phase;
  int sign = 1;
  if (!k)return 64;
  phase = ((2 * x + 1) * k * (32 / n)) & 127u;
  if (phase > 64)phase = 128 - phase;
  if (phase > 32) {
    phase = 64 - phase;
    sign = -1;
  }
  return sign * m[phase];
}
static unsigned cats_hevc__quant_big_v1575(const int *residual, int *coeff, int *recon, int qp, unsigned chroma, unsigned depth, unsigned size)
{
  static const unsigned scales[6] = {40, 45, 51, 57, 64, 72};
  int tmp[1024], d[1024], m[32][32];
  unsigned x, y, k, nz = 0, lg = size == 16 ? 4u : 5u, shift = depth + lg - 9, step;
  if (size == 8)return cats_hevc__quant8_v1575(residual, coeff, recon, qp, chroma, depth);
  if (chroma)qp = cats_hevc__chroma_qp_v1502(qp, chroma == 1 ? CATS_HEVC_420 : CATS_HEVC_444, -6 * (int)(depth - 8));
  qp += 6 * (int)(depth - 8);
  step = scales[(unsigned)qp % 6] << ((unsigned)qp / 6);
  for (y = 0; y < size; y++)for (x = 0; x < size; x++)m[y][x] = cats_hevc__dct_entry_v1575(y, x, size);
  for (y = 0; y < size; y++)for (x = 0; x < size; x++) {
      int v = 0;
      for (k = 0; k < size; k++)v += m[x][k] * residual[size * y + k];
      tmp[size * y + x] = cats_hevc__sar(v + (1 << (shift - 1)), shift);
    }
  for (y = 0; y < size; y++)for (x = 0; x < size; x++) {
      int v = 0;
      unsigned level;
      for (k = 0; k < size; k++)v += m[y][k] * tmp[size * k + x];
      v = cats_hevc__sar(v + (1 << (lg + 5)), lg + 6);
      level = (((unsigned)abs(v) << shift) + step / 2) / step;
      coeff[size * y + x] = (int)level * (v < 0 ? -1 : 1);
      nz += level != 0;
      d[size * y + x] = cats_hevc__clip16(cats_hevc__sar(coeff[size * y + x] * (int)step + (1 << (shift - 1)), shift));
    }
  for (y = 0; y < size; y++)for (x = 0; x < size; x++) {
      int v = 0;
      for (k = 0; k < size; k++)v += m[k][y] * d[size * k + x];
      tmp[size * y + x] = cats_hevc__clip16(cats_hevc__sar(v + 64, 7));
    }
  for (y = 0; y < size; y++)for (x = 0; x < size; x++) {
      int v = 0;
      for (k = 0; k < size; k++)v += m[k][x] * tmp[size * y + k];
      recon[size * y + x] = cats_hevc__sar(v + (1 << (19 - depth)), 20 - depth);
    }
  return nz;
}
/* v1537: standard 4x4 transform skip. Default scaling list and no RExt
 * transform-skip rotation, RDPCM or extended precision. The forward
 * transform is the residual scaled by 2^(13-depth), so the quantizer's
 * numerator simplifies to abs(residual)*64 at every supported depth.
 * Apply the two distinct normative rounded inverse shifts, including the
 * coefficient clip, before adding the prediction. */
#define CATS_HEVC__TS_MARK_V1537 256u
#define CATS_HEVC__RDPCM_SHIFT_V1538 9u
#define CATS_HEVC__RDPCM_MASK_V1538 1536u
static void cats_hevc__skip_quant_v1537(const int residual[16], int coeff[16],
                                        int recon[16], int qp, int chroma, unsigned depth, unsigned policy)
{
  static const unsigned scale[6] = {40, 45, 51, 57, 64, 72};
  unsigned i, step, sh = depth - 7, ts = 13 - depth, bias;
  if (chroma)qp = cats_hevc__chroma_qp_v1502(qp, chroma == 1 ? CATS_HEVC_420 : CATS_HEVC_444, -6 * (int)(depth - 8));
  qp += 6 * (int)(depth - 8);
  step = scale[(unsigned)qp % 6] << ((unsigned)qp / 6);
  bias = policy == 1 ? 0u : policy == 2 ? step / 4 : policy == 3 ? step - step / 4 : step / 2;
  for (i = 0; i < 16; i++) {
    int v = residual[i], d;
    unsigned level = ((unsigned)abs(v) * 64u+bias) / step;
    if (policy == 6 || (policy == 4 && level == 1) || (policy == 5 && i))level = 0;
    coeff[i] = (int)level * (v < 0 ? -1 : 1);
    d = cats_hevc__clip16(cats_hevc__sar(coeff[i] * (int)step + (1 << (sh - 1)), sh));
    recon[i] = cats_hevc__sar(d + (1 << (ts - 1)), ts);
  }
}
/* Explicit inter RDPCM: forward differences against the already reconstructed
 * predecessor in the same TU. This prevents error propagation from using
 * original instead of decoded residuals. Direction 1=horizontal, 2=vertical.
 * The inverse transform-skip scaling is exactly the ordinary TS scaling.
 * The 4x4 residual dynamic range stays within signed 16-bit at 8..12 bits. */
static void cats_hevc__rdpcm_quant_v1538(const int residual[16], int coeff[16], int recon[16],
    int qp, int chroma, unsigned depth, unsigned policy, unsigned direction, unsigned lossless)
{
  static const unsigned scale[6] = {40, 45, 51, 57, 64, 72};
  unsigned i, step = 1, sh = depth - 7, ts = 13 - depth, bias = 0;
  if (!lossless) {
    if (chroma)qp = cats_hevc__chroma_qp_v1502(qp, chroma == 1 ? CATS_HEVC_420 : CATS_HEVC_444, -6 * (int)(depth - 8));
    qp += 6 * (int)(depth - 8);
    step = scale[(unsigned)qp % 6] << ((unsigned)qp / 6);
    bias = policy == 1 ? 0u : policy == 2 ? step / 4 : policy == 3 ? step - step / 4 : step / 2;
  }
  for (i = 0; i < 16; i++) {
    int prev = direction == 1 ? (i % 4 ? recon[i - 1] : 0) : (i >= 4 ? recon[i - 4] : 0);
    int diff = residual[i] - prev, d = diff;
    if (!lossless) {
      unsigned level = ((unsigned)abs(diff) * 64u+bias) / step;
      if (policy == 6 || (policy == 4 && level == 1) || (policy == 5 && i))level = 0;
      coeff[i] = (int)level * (diff < 0 ? -1 : 1);
      d = cats_hevc__clip16(cats_hevc__sar(coeff[i] * (int)step + (1 << (sh - 1)), sh));
      d = cats_hevc__sar(d + (1 << (ts - 1)), ts);
    } else coeff[i] = diff;
    recon[i] = prev + d;
  }
}
/* Extend input edge pixels into the coded multiple-of-eight picture. */
static inline unsigned cats_hevc__sample(const void *src, size_t i, unsigned depth)
{
  return depth == 8 ? ((const uint8_t*)src)[i] : ((const uint16_t*)src)[i];
}
static unsigned cats_hevc__block(const void *src, unsigned width, unsigned height,
                                 uint16_t *rec, unsigned stride, unsigned x, unsigned y,
                                 int qp, int chroma, int lossless, int coeff[16], unsigned depth, int inter, const uint16_t *ref, int dx, int dy, const int *fractional, unsigned policy)
{
  int pred[16], residual[16], recon[16];
  unsigned i, j, nz = 0, rdpcm = policy / 16u;
  policy %= 16u;
  if (fractional)memcpy(pred, fractional, sizeof(pred));
  else if (inter) {
    for (j = 0; j < 4; j++)for (i = 0; i < 4; i++)pred[j * 4 + i] = ref[(size_t)((int)y + dy + (int)j) * stride + (unsigned)((int)x + dx + (int)i)];
  } else cats_hevc__predict_dc(rec, stride, x, y, chroma, pred, depth);
  for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) {
      unsigned sx = x + i < width ? x + i : width - 1, sy = y + j < height ? y + j : height - 1;
      residual[j * 4 + i] = (int)cats_hevc__sample(src, (size_t)sy * width + sx, depth) - pred[j * 4 + i];
    }
  if (rdpcm)cats_hevc__rdpcm_quant_v1538(residual, coeff, recon, qp, chroma, depth, policy >= 7 ? policy - 7 : policy, rdpcm, (unsigned)lossless);
  else if (lossless) {
    memcpy(coeff, residual, sizeof(residual));
    memcpy(recon, residual, sizeof(residual));
  } else if (policy >= 7)cats_hevc__skip_quant_v1537(residual, coeff, recon, qp, chroma, depth, policy - 7);
  else cats_hevc__quant_reconstruct(residual, coeff, recon, qp, chroma, depth, inter, policy);
  for (j = 0; j < 4; j++) for (i = 0; i < 4; i++) {
      rec[(size_t)(y + j)*stride + x + i] = cats_hevc__clip_sample(pred[j * 4 + i] + recon[j * 4 + i], depth);
      nz += coeff[j * 4 + i] != 0;
    }
  return nz ? (nz | (policy >= 7 && !lossless ? CATS_HEVC__TS_MARK_V1537 : 0u) | (rdpcm << CATS_HEVC__RDPCM_SHIFT_V1538)) : 0u;
}

typedef struct {
  uint8_t split[3], bypass, part, prev, chroma, cbfc, cbfc_child, cbfy, skip[3], pred_mode, merge, mvd0, mvd1, mvp, root_cbf;
  cats_hevc__resctx residual;
  uint8_t ref_idx, two_refs, b_slice, b_dir[5], ctu64_b, cbfc_deep[3];
  uint8_t ts_enabled, ts_ctx[2], rdpcm_enabled, rdpcm_flag[2], rdpcm_dir[2];
  uint8_t tu8, split_tu8, split_tu16, split_tu32, cbfy_root;
  uint8_t merge_idx, max_merge, part_rect, part_amp, amp, rect_lossless;
} cats_hevc__ctx;

static void cats_hevc__contexts(cats_hevc__ctx *s, unsigned qp)
{
  static const unsigned split[3] = {139, 141, 157};
  unsigned i;
  for (i = 0; i < 3; i++) s->split[i] = cats_hevc__ctx_init(split[i], qp);
  s->bypass = cats_hevc__ctx_init(154, qp);
  s->part = cats_hevc__ctx_init(184, qp);
  s->part_rect = cats_hevc__ctx_init(154, qp);
  s->part_amp = cats_hevc__ctx_init(154, qp);
  s->amp = 0;
  s->rect_lossless = 0;
  s->prev = cats_hevc__ctx_init(184, qp);
  s->chroma = cats_hevc__ctx_init(63, qp);
  s->cbfc = cats_hevc__ctx_init(94, qp);
  s->cbfc_child = cats_hevc__ctx_init(138, qp);
  s->cbfc_deep[0] = cats_hevc__ctx_init(182, qp);
  s->cbfc_deep[1] = s->cbfc_deep[2] = cats_hevc__ctx_init(154, qp);
  s->cbfy = cats_hevc__ctx_init(111, qp);
  s->cbfy_root = cats_hevc__ctx_init(141, qp);
  s->tu8 = 0;
  s->split_tu8 = cats_hevc__ctx_init(138, qp);
  s->split_tu16 = cats_hevc__ctx_init(138, qp);
  s->split_tu32 = cats_hevc__ctx_init(153, qp);
  cats_hevc__resctx_init(&s->residual, (int)qp);
  s->ref_idx = 0;
  s->two_refs = 0;
  s->b_slice = 0;
  s->ctu64_b = 0;
  s->max_merge = 1;
  s->merge_idx = 0;
  s->ts_enabled = 0;
  s->ts_ctx[0] = s->ts_ctx[1] = cats_hevc__ctx_init(139, qp);
  s->rdpcm_enabled = 0;
  s->rdpcm_flag[0] = s->rdpcm_flag[1] = s->rdpcm_dir[0] = s->rdpcm_dir[1] = cats_hevc__ctx_init(139, qp);
}

static void cats_hevc__contexts_p(cats_hevc__ctx *s, unsigned qp)
{
  static const unsigned split[3] = {107, 139, 126}, skip[3] = {197, 185, 201};
  unsigned i;
  for (i = 0; i < 3; i++) {
    s->split[i] = cats_hevc__ctx_init(split[i], qp);
    s->skip[i] = cats_hevc__ctx_init(skip[i], qp);
  }
  s->bypass = cats_hevc__ctx_init(154, qp);
  s->pred_mode = cats_hevc__ctx_init(149, qp);
  s->part = cats_hevc__ctx_init(154, qp);
  s->part_rect = cats_hevc__ctx_init(139, qp);
  s->part_amp = cats_hevc__ctx_init(154, qp);
  s->amp = 0;
  s->rect_lossless = 0;
  s->merge = cats_hevc__ctx_init(110, qp);
  s->merge_idx = cats_hevc__ctx_init(122, qp);
  s->max_merge = 1;
  s->mvd0 = cats_hevc__ctx_init(140, qp);
  s->mvd1 = cats_hevc__ctx_init(198, qp);
  s->mvp = cats_hevc__ctx_init(168, qp);
  s->root_cbf = cats_hevc__ctx_init(79, qp);
  s->prev = cats_hevc__ctx_init(154, qp);
  s->chroma = cats_hevc__ctx_init(152, qp);
  s->cbfc = cats_hevc__ctx_init(149, qp);
  s->cbfc_child = cats_hevc__ctx_init(107, qp);
  s->cbfc_deep[0] = cats_hevc__ctx_init(167, qp);
  s->cbfc_deep[1] = s->cbfc_deep[2] = cats_hevc__ctx_init(154, qp);
  s->cbfy = cats_hevc__ctx_init(153, qp);
  s->cbfy_root = cats_hevc__ctx_init(111, qp);
  s->tu8 = 0;
  s->split_tu8 = cats_hevc__ctx_init(94, qp);
  s->split_tu16 = cats_hevc__ctx_init(138, qp);
  s->split_tu32 = cats_hevc__ctx_init(124, qp);
  cats_hevc__resctx_init_p(&s->residual, (int)qp);
  s->ref_idx = cats_hevc__ctx_init(153, qp);
  s->two_refs = 0;
  s->b_slice = 0;
  s->ctu64_b = 0;
  s->ts_enabled = 0;
  s->ts_ctx[0] = s->ts_ctx[1] = cats_hevc__ctx_init(139, qp);
  s->rdpcm_enabled = 0;
  s->rdpcm_flag[0] = s->rdpcm_flag[1] = s->rdpcm_dir[0] = s->rdpcm_dir[1] = cats_hevc__ctx_init(139, qp);
  s->b_dir[0] = cats_hevc__ctx_init(63, qp); /* depth 2, CU8 */
  s->b_dir[1] = cats_hevc__ctx_init(31, qp);
  s->b_dir[2] = cats_hevc__ctx_init(79, qp); /* CU16, CTU32 */
  s->b_dir[3] = cats_hevc__ctx_init(95, qp); /* CU32, CTU32 */
  s->b_dir[4] = cats_hevc__ctx_init(31, qp); /* depth 3, independent from L0/L1 context */
}

typedef struct {
  int x, y;
  unsigned valid;
} cats_hevc__mv;
/* code is the MPM/rem-intra code for intra, L0 index for mixed inter.
 * mvp1 holds merge_idx only when merge/skip is selected (otherwise L1 MVP). */
typedef struct {
  unsigned merge, mvp, skip;
  int dx, dy;
  unsigned intra, luma, code, chroma_code;
  int dx1, dy1;
  unsigned mvp1;
} cats_hevc__inter_mode;
/* MPM indices 0..2, or 3 + rem_intra_luma_pred_mode. */
static unsigned cats_hevc__intra_code(unsigned left, unsigned above, unsigned mode)
{
  unsigned cand[3], i, rem = mode;
  if (left == above) {
    if (left < 2) {
      cand[0] = 0;
      cand[1] = 1;
      cand[2] = 26;
    } else {
      cand[0] = left;
      cand[1] = 2 + ((left + 29) & 31u);
      cand[2] = 2 + ((left - 1) & 31u);
    }
  } else {
    cand[0] = left;
    cand[1] = above;
    cand[2] = left && above ? 0 : (left != 1 && above != 1 ? 1 : 26);
  }
  for (i = 0; i < 3; i++)if (mode == cand[i])return i;
  for (i = 0; i < 3; i++)if (cand[i] < mode)--rem;
  return 3 + rem;
}
/* H.265 mvd_coding: context flags, order-1 exponential Golomb and signs.
 * Motion-vector differences are in quarter-luma-sample units. */
/* Chroma mode syntax 0..3 or 4 (derived). H.265 Table 8-2, 8-3.
 * The 4:2:2 mapping compensates for the rectangular chroma sample grid. */
static unsigned cats_hevc__chroma_mode(unsigned luma, unsigned code, unsigned format)
{
  static const uint8_t direct[4] = {0, 26, 10, 1};
  static const uint8_t map422[35] = {0, 1, 2, 2, 2, 2, 3, 5, 7, 8, 10, 12, 13, 15, 17, 18, 19, 20, 21, 22, 23, 23, 24, 24, 25, 25, 26, 27, 27, 28, 28, 29, 29, 30, 31};
  unsigned m = code == 4 ? luma : direct[code] == luma ? 34 : direct[code];
  return format == CATS_HEVC_422 ? map422[m] : m;
}
static unsigned cats_hevc__scan_mode(unsigned mode)
{
  return mode >= 6 && mode <= 14 ? 2 : mode >= 22 && mode <= 30 ? 1 : 0;
}
static void cats_hevc__mvd(cats_hevc__cabac *c, cats_hevc__ctx *s, int dx, int dy)
{
  int v[2] = {dx, dy};
  unsigned a[2], i;
  for (i = 0; i < 2; i++) {
    a[i] = (unsigned)(v[i] < 0 ? -v[i] : v[i]);
    cats_hevc__bin(c, &s->mvd0, a[i] != 0);
  }
  for (i = 0; i < 2; i++)if (a[i])cats_hevc__bin(c, &s->mvd1, a[i] > 1);
  for (i = 0; i < 2; i++)if (a[i]) {
      if (a[i] > 1) {
        unsigned n = a[i] - 2, k = 1;
        while (n >= (1u << k)) {
          cats_hevc__ep(c, 1);
          n -= 1u << k;
          ++k;
        }
        cats_hevc__ep(c, 0);
        while (k)cats_hevc__ep(c, (n >> --k) & 1u);
      }
      cats_hevc__ep(c, v[i] < 0);
    }
}

/* H.265 residual_coding: flag precedes the last-significant position,
 * only for coded TUs when enabled by PPS and not transquant bypassed.
 * Intra-dependent scan is unchanged; RExt transform_skip_context_enabled
 * is not signalled. The two transform-skip contexts start with 139. */
static inline unsigned cats_hevc__tu_residual_v1537(cats_hevc__cabac *c, cats_hevc__ctx *s,
    const int coeff[16], unsigned nz, unsigned lossless, unsigned chroma, unsigned direction, unsigned inter_tu)
{
  unsigned ts = (nz & CATS_HEVC__TS_MARK_V1537) != 0;
  int rotated[16];
  if (s->ts_enabled && !lossless)cats_hevc__bin(c, &s->ts_ctx[chroma != 0], ts);
  if (s->rdpcm_enabled && inter_tu && (ts || lossless)) {
    unsigned rdpcm = (nz & CATS_HEVC__RDPCM_MASK_V1538) >> CATS_HEVC__RDPCM_SHIFT_V1538;
    cats_hevc__bin(c, &s->rdpcm_flag[chroma != 0], rdpcm != 0);
    if (rdpcm)cats_hevc__bin(c, &s->rdpcm_dir[chroma != 0], rdpcm == 2);
  }
  /* Rotation is a coefficient placement operation, not a change to the
   * spatial-domain reconstructed residual. The decoder reverses it before
   * inverse TS scaling and implicit RDPCM. Intra 4x4 TS only; bypass rotation
   * is deliberately not offered in v1540. */
  if ((s->residual.entropy_tools & 4u) && ts && !inter_tu && !lossless) {
    unsigned i;
    for (i = 0; i < 16; i++)rotated[i] = coeff[15 - i];
    coeff = rotated;
  }
  return cats_hevc__residual_scan_v1540(c, &s->residual, coeff, (int)chroma, direction, ts || lossless);
}
/* HEVC merge_idx: context-coded first bin, then truncated unary bypass. */
static void cats_hevc__merge_idx_v1579(cats_hevc__cabac *c, cats_hevc__ctx *s, unsigned idx)
{
  unsigned k;
  if (s->max_merge <= 1)return;
  cats_hevc__bin(c, &s->merge_idx, idx != 0);
  if (idx)for (k = 1; k + 1 < s->max_merge; k++) {
      cats_hevc__ep(c, idx > k);
      if (idx == k)break;
    }
}
static size_t cats_hevc__cu_bins(cats_hevc__cabac *c, cats_hevc__ctx *s,
                                 int coeff[][16], unsigned nz[], unsigned lossless, unsigned inter, unsigned skip_ctx, const cats_hevc__inter_mode *mode, unsigned format)
{
  unsigned k, scan = 0, chroma_scan = 0;
  size_t n = 0;
  cats_hevc__bin(c, &s->bypass, lossless);
  if (inter) {
    cats_hevc__bin(c, &s->skip[skip_ctx], mode->skip);
    if (mode->skip) {
      cats_hevc__merge_idx_v1579(c, s, mode->mvp1);
      return 0;
    }
    cats_hevc__bin(c, &s->pred_mode, mode->intra);
    if (!mode->intra) {
      cats_hevc__bin(c, &s->part, 1); /* 2Nx2N */
      cats_hevc__bin(c, &s->merge, mode->merge);
      if (mode->merge)cats_hevc__merge_idx_v1579(c, s, mode->mvp1);
      if (!mode->merge) {
        unsigned total = 0;
        if (s->b_slice) {
          /* 2Nx2N CU8: depth context, then L0/L1 context.
           * Each active list uses its own MVD and MVP index. */
          cats_hevc__bin(c, &s->b_dir[s->ctu64_b ? 4 : 0], mode->code == 2);
          if (mode->code != 2)cats_hevc__bin(c, &s->b_dir[1], mode->code == 1);
          if (mode->code != 1) {
            cats_hevc__mvd(c, s, mode->dx, mode->dy);
            cats_hevc__bin(c, &s->mvp, mode->mvp);
          }
          if (mode->code != 0) {
            cats_hevc__mvd(c, s, mode->dx1, mode->dy1);
            cats_hevc__bin(c, &s->mvp, mode->mvp1);
          }
        } else {
          if (s->two_refs)cats_hevc__bin(c, &s->ref_idx, mode->code);
          cats_hevc__mvd(c, s, mode->dx, mode->dy);
          cats_hevc__bin(c, &s->mvp, mode->mvp);
        }
        for (k = 0; k < cats_hevc__blocks(format); k++)total += nz[k];
        cats_hevc__bin(c, &s->root_cbf, total != 0);
        if (!total)return 0;
      } /* merge 2Nx2N has inferred root CBF=1 */
    }
  }
  if (!inter || mode->intra) {
    cats_hevc__bin(c, &s->part, 1); /* 2Nx2N */
    cats_hevc__term(c, 0);       /* pcm_flag */
    cats_hevc__bin(c, &s->prev, mode->code < 3);
    if (mode->code < 3) {
      cats_hevc__ep(c, mode->code != 0);
      if (mode->code)cats_hevc__ep(c, mode->code == 2);
    } else for (k = 5; k > 0; k--)cats_hevc__ep(c, ((mode->code - 3) >> (k - 1)) & 1u);
    scan = cats_hevc__scan_mode(mode->luma);
    if (format != CATS_HEVC_400) {
      cats_hevc__bin(c, &s->chroma, mode->chroma_code != 4);
      if (mode->chroma_code != 4) {
        cats_hevc__ep(c, mode->chroma_code >> 1);
        cats_hevc__ep(c, mode->chroma_code & 1u);
      }
      chroma_scan = cats_hevc__scan_mode(cats_hevc__chroma_mode(mode->luma, mode->chroma_code, format));
    }
  }
  /* Legacy MaxTU4 infers the split; MaxTU8 explicitly signals it. */
  if (s->tu8)cats_hevc__bin(c, &s->split_tu8, 1);
  if (format == CATS_HEVC_400) {
    for (k = 0; k < 4; k++) {
      cats_hevc__bin(c, &s->cbfy, nz[k] != 0);
      if (nz[k])n += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 0, scan, inter && !mode->intra);
    }
    return n;
  }
  if (format == CATS_HEVC_444) {
    unsigned cb = nz[4] | nz[5] | nz[6] | nz[7], cr = nz[8] | nz[9] | nz[10] | nz[11];
    cats_hevc__bin(c, &s->cbfc, cb != 0);
    cats_hevc__bin(c, &s->cbfc, cr != 0);
    for (k = 0; k < 4; k++) {
      if (cb)cats_hevc__bin(c, &s->cbfc_child, nz[4 + k] != 0);
      if (cr)cats_hevc__bin(c, &s->cbfc_child, nz[8 + k] != 0);
      cats_hevc__bin(c, &s->cbfy, nz[k] != 0);
      if (nz[k])n += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 0, scan, inter && !mode->intra);
      if (nz[4 + k])n += cats_hevc__tu_residual_v1537(c, s, coeff[4 + k], nz[4 + k], lossless, 1, chroma_scan, inter && !mode->intra);
      if (nz[8 + k])n += cats_hevc__tu_residual_v1537(c, s, coeff[8 + k], nz[8 + k], lossless, 1, chroma_scan, inter && !mode->intra);
    }
    return n;
  }
  cats_hevc__bin(c, &s->cbfc, nz[4] != 0);
  if (format == CATS_HEVC_422)cats_hevc__bin(c, &s->cbfc, nz[5] != 0);
  cats_hevc__bin(c, &s->cbfc, nz[format == CATS_HEVC_422 ? 6 : 5] != 0);
  if (format == CATS_HEVC_422)cats_hevc__bin(c, &s->cbfc, nz[7] != 0);
  for (k = 0; k < 4; k++) {
    cats_hevc__bin(c, &s->cbfy, nz[k] != 0);
    if (nz[k]) n += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 0, scan, inter && !mode->intra);
  }
  for (k = 4; k < (format == CATS_HEVC_422 ? 8u : 6u); k++) if (nz[k])
      n += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 1, chroma_scan, inter && !mode->intra);
  return n;
}

/* SAO off (0), BO (1, four circular bands), EO (2, four edge classes).
 * No RExt offset scaling is signalled: offsets are in sample units. */
typedef struct {
  uint8_t enabled, band;
  int8_t offset[4];
} cats_hevc__sao_plane;
typedef struct {
  cats_hevc__sao_plane plane[3];
} cats_hevc__sao_ctu;
typedef struct {
  const cats_hevc_config *cfg;
  const void *src[3],*previous[3];
  uint16_t *rec[3],*ref[3];
  uint8_t *large_depth; /* optional actual CU depth at each 8x8 cell */
  unsigned large_disable; /* dry-run: disallow proposals at or above this size */
  uint8_t *skip_map,*intra_map,*pcm_map,*db_map; /* intra bit 4, luma CBF bits 0..3 */
  unsigned deblock, db_adapt, db_choice;
  uint16_t *db_raw; /* reusable unfiltered reconstruction, adaptive mode only */
  cats_hevc__buf db_header;
#ifdef CATS_HEVC_TEST_DEBLOCK
  size_t db_bs1, db_bs2, db_strong, db_weak, db_chroma, db_changed, db_pcm;
#endif
  cats_hevc__sao_ctu *sao_map,*sao_joint_maps;
  unsigned sao_joint;
#ifdef CATS_HEVC_TEST_JOINT
  unsigned joint_count, joint_winner, joint_source, joint_pilot;
#endif
  uint16_t *sao_rows; /* two original rows, shared among planes */
  unsigned sao;
  uint64_t sao_limit; /* available NAL bytes, 0 means no explicit cap */
#ifdef CATS_HEVC_TEST_SAO
  size_t sao_slices, sao_ctus, sao_chroma, sao_merges, sao_pixels, sao_rejected, sao_edges, sao_edge_chroma;
#endif
  unsigned intra_search, ref_distance, cu_ref_search; /* 0: SPS, 1/2: single active, 3: both active */
  uint16_t *alt_ref[3];
  cats_hevc__mv *b_mv[2];
  unsigned low_delay_b, b_slice, b_qpel, future_b, future_distance, future_forward_distance;
  unsigned future_ref_b, future_keep_forward, temporal_id;
  unsigned weighted_b, weighted_p, wp_active, wp_list, wp_denom_mode, wp_luma_denom, wp_chroma_denom;
  cats_hevc__wp_v1531 wp;
  const cats_hevc_weight_frame_v1535 *weight_frame;
#ifdef CATS_HEVC_TEST_INTRA_HIST
  size_t intra_hist[35], chroma_hist[5]; /* test-only committed modes */
#endif
  cats_hevc__mv *mv_map,*col_mv; /* previous committed picture, same map units */
  unsigned tmvp, tmvp_refs, tmvp_ld, tmvp_future, tmvp_anchor, tmvp_ld_pb, tmvp_ld_p_active;
  unsigned col_anchor_dist, col_mid_past, col_mid_future, col_is_middle;
  cats_hevc__mv *col_older; /* second committed picture; quarter-luma units, valid=POC distance */
  unsigned cw, ch, depth, inter, search, qpel, format, ctu_size, tu8, intra_big, b_big, p_big, merge_big, merge_list, inter64, mixed_tu, rect_pu, amp_pu, rect_tmvp, rect_merge, amp16, rect8, intra_mixed, rect_cross, rect_lossless, rect_disable;
  int pps_chroma[2], slice_chroma[2];
  unsigned slice_chroma_present, legacy_decoder_compat, compat_pcm, avoid_mono_pcm;
  unsigned cu_rd, quant_policy, ctu_left, transform_skip, ts_mask, rdpcm; /* rdpcm: 0 off, 1 explicit, 2 both/compat, 3 both/full */
  unsigned rext_entropy; /* bits 0/1/2: skip contexts, persistent Rice, rotation */
  unsigned rdpcm_compat_inter, intra_boundary_diff; /* lossless implicit RDPCM interoperability */
  uint32_t rdpcm_map;
  size_t ctu_start, ctu_budget;
  cats_hevc__ctx ctx;
  cats_hevc__cabac cabac;
  cats_hevc__buf trial;
  cats_hevc_stats stats;
} cats_hevc__picture;

static inline unsigned cats_hevc__ctu_v1574(const cats_hevc__picture *p)
{
  return p->ctu_size == 64 ? 64u : 32u;
}
static inline unsigned cats_hevc__cu_depth_v1574(const cats_hevc__picture *p, unsigned n)
{
  return (n == 64 ? 0u : n == 32 ? 1u : n == 16 ? 2u : 3u) - (cats_hevc__ctu_v1574(p) == 32);
}


static inline void cats_hevc__db_record(cats_hevc__picture *p, size_t pos, unsigned intra, const unsigned *nz)
{
#ifdef CATS_HEVC_TS_TRACE_V1537
  if (nz && p->transform_skip) {
    unsigned k, mask = 0, coded = 0, blocks = cats_hevc__blocks(p->format);
    for (k = 0; k < blocks; k++) {
      if (nz[k])coded |= 1u << k;
      if (nz[k]&CATS_HEVC__TS_MARK_V1537)mask |= 1u << k;
    }
    CATS_HEVC_TS_TRACE_V1537(mask, coded, p->inter, p->b_slice, intra);
  }
#endif
#ifdef CATS_HEVC_RDPCM_TRACE_V1538
  if (nz && p->rdpcm && !intra && p->inter) {
    unsigned k;
    for (k = 0; k < cats_hevc__blocks(p->format); k++) {
      unsigned dir = (nz[k] & CATS_HEVC__RDPCM_MASK_V1538) >> CATS_HEVC__RDPCM_SHIFT_V1538;
      if (dir)CATS_HEVC_RDPCM_TRACE_V1538(dir, p->b_slice, k, p->cfg->lossless);
    }
  }
#endif
#ifdef CATS_HEVC_IMPLICIT_RDPCM_TRACE_V1539
  if (nz && p->rdpcm > 1 && intra) {
    unsigned k;
    for (k = 0; k < cats_hevc__blocks(p->format); k++) {
      unsigned dir = (nz[k] & CATS_HEVC__RDPCM_MASK_V1538) >> CATS_HEVC__RDPCM_SHIFT_V1538;
      if (dir)CATS_HEVC_IMPLICIT_RDPCM_TRACE_V1539(dir, p->inter, p->b_slice, k, p->cfg->lossless);
    }
  }
#endif
  if (p->db_map) {
    unsigned k, v = intra ? 16u : 0u;
    if (nz)for (k = 0; k < 4; k++)if (nz[k])v |= 1u << k;
    p->db_map[pos] = (uint8_t)v;
  }
}

static void cats_hevc__pcm_cu(cats_hevc__picture *p, unsigned x, unsigned y, unsigned skip_ctx)
{
  unsigned plane, i, j;
  cats_hevc__bin(&p->cabac, &p->ctx.bypass, p->cfg->lossless);
  if (p->inter) {
    cats_hevc__bin(&p->cabac, &p->ctx.skip[skip_ctx], 0);
    cats_hevc__bin(&p->cabac, &p->ctx.pred_mode, 1);
  }
  cats_hevc__bin(&p->cabac, &p->ctx.part, 1);
  cats_hevc__pcm_start(&p->cabac);
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sxshift = plane && p->format != CATS_HEVC_444, syshift = plane && p->format == CATS_HEVC_420;
    unsigned nx = 8u >> sxshift, ny = 8u >> syshift, px = x >> sxshift, py = y >> syshift;
    unsigned w = p->cfg->width >> sxshift, h = p->cfg->height >> syshift, stride = p->cw >> sxshift;
    for (j = 0; j < ny; j++) for (i = 0; i < nx; i++) {
        unsigned sx = px + i < w ? px + i : w - 1, sy = py + j < h ? py + j : h - 1;
        unsigned v = cats_hevc__sample(p->src[plane], (size_t)sy * w + sx, p->depth);
        cats_hevc__bits(p->cabac.b, v, p->depth);
        p->rec[plane][(size_t)(py + j)*stride + px + i] = (uint16_t)v;
      }
  }
  cats_hevc__pcm_end(&p->cabac);
  if (p->pcm_map)p->pcm_map[(size_t)(y / 8) * (p->cw / 8) + x / 8] = 1;
  cats_hevc__db_record(p, (size_t)(y / 8) * (p->cw / 8) + x / 8, 1, NULL);
  ++p->stats.pcm_blocks;
}

/* Reuse exactly identical source CUs (including chroma); edge padding is
 * implicit. The reconstructed reference is left intact, even in lossy mode. */
static int cats_hevc__same_cu(const cats_hevc__picture *p, unsigned x, unsigned y)
{
  unsigned plane, i, j;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sxshift = plane && p->format != CATS_HEVC_444, syshift = plane && p->format == CATS_HEVC_420;
    unsigned nx = 8u >> sxshift, ny = 8u >> syshift, px = x >> sxshift, py = y >> syshift;
    unsigned w = p->cfg->width >> sxshift, h = p->cfg->height >> syshift;
    for (j = 0; j < ny && py + j < h; j++)for (i = 0; i < nx && px + i < w; i++) {
        size_t k = (size_t)(py + j) * w + px + i;
        if (cats_hevc__sample(p->src[plane], k, p->depth) !=
            cats_hevc__sample(p->previous[plane], k, p->depth))return 0;
      }
  }
  return 1;
}

/* Optional fine motion grid: four entries per legacy 8x8 cell. Preserve
 * the compact legacy representation and use exact luma coordinates for
 * spatial AMVP/merge and four-sample deblocking segments. */
static size_t cats_hevc__mv_cells_v1591(const cats_hevc__picture *p)
{
  return p->amp16 ? 4u : 1u;
}
static size_t cats_hevc__mv_index_v1591(const cats_hevc__picture *p, unsigned x, unsigned y)
{
  size_t at = (size_t)(y / 8) * (p->cw / 8) + x / 8;
  return p->amp16 ? at * 4u+((y & 4u) ? 2u : 0u) + ((x & 4u) ? 1u : 0u) : at;
}
static cats_hevc__mv cats_hevc__mv_lookup_v1591(const cats_hevc__picture *p, const cats_hevc__mv *map, int x, int y)
{
  cats_hevc__mv none = {0, 0, 0};
  if (!map || x < 0 || y < 0||(unsigned)x>=p->cw||(unsigned)y>=p->ch)return none;
  return map[cats_hevc__mv_index_v1591(p, (unsigned)x, (unsigned)y)];
}
static void cats_hevc__mv_store_v1591(const cats_hevc__picture *p, cats_hevc__mv *map, size_t at, cats_hevc__mv v)
{
  size_t k, n = cats_hevc__mv_cells_v1591(p);
  for (k = 0; k < n; k++)map[at * n + k] = v;
}
static void cats_hevc__mv_save_v1591(const cats_hevc__picture *p, const cats_hevc__mv *map, size_t at, cats_hevc__mv dst[4])
{
  size_t n = cats_hevc__mv_cells_v1591(p);
  memcpy(dst, map + at * n, n * sizeof(*map));
}
static void cats_hevc__mv_restore_v1591(const cats_hevc__picture *p, cats_hevc__mv *map, size_t at, const cats_hevc__mv src[4])
{
  size_t n = cats_hevc__mv_cells_v1591(p);
  memcpy(map + at * n, src, n * sizeof(*map));
}
static cats_hevc__mv cats_hevc__mv_at(const cats_hevc__picture *p, int x, int y)
{
  return cats_hevc__mv_lookup_v1591(p, p->mv_map, x, y);
}
/* H.265 8.5.3.1.7: C0 if in the same CTU row, otherwise C1;
 * colocated motion is sampled on the 16-luma grid. In this mode both
 * pictures reference the immediately preceding POC, so tb==td==1 and
 * the normative temporal scaling is the identity. No long-term refs. */
static cats_hevc__mv cats_hevc__scale_tmvp_v1581(cats_hevc__mv v, unsigned distance)
{
  int td = (int)v.valid, tb = (int)distance, tx, scale, ax, ay;
  if (!td || td > 2 || tb < 1 || tb > 2) {
    cats_hevc__mv none = {0, 0, 0};
    return none;
  }
  if (td == tb)return v;
  tx = (16384 + (td / 2)) / td;
  scale = cats_hevc__sar(tb * tx + 32, 6);
  if (scale > 4095)scale = 4095;
  else if (scale < -4096)scale = -4096;
  ax = scale * cats_hevc__clip16(v.x);
  ay = scale * cats_hevc__clip16(v.y);
  v.x = cats_hevc__clip16((ax < 0 ? -1 : 1) * ((abs(ax) +127) >> 8));
  v.y = cats_hevc__clip16((ay < 0 ? -1 : 1) * ((abs(ay) +127) >> 8));
  v.valid = distance;
  return v;
}
static cats_hevc__mv cats_hevc__tmvp_ref_v1581_wh_v1589(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h, unsigned distance)
{
  cats_hevc__mv v = {0, 0, 0};
  unsigned xx = x + w, yy = y + h;
  const cats_hevc__mv *col = p->ref_distance == 2 ? p->col_older : p->col_mv;
  if (!p->tmvp || !col)return v;
  if (xx < p->cw && yy < p->ch && y / cats_hevc__ctu_v1574(p) == yy / cats_hevc__ctu_v1574(p))
    v = col[cats_hevc__mv_index_v1591(p, xx & ~15u, yy & ~15u)];
  if (!v.valid) {
    xx = (x + w / 2) & ~15u;
    yy = (y + h / 2) & ~15u;
    v = col[cats_hevc__mv_index_v1591(p, xx, yy)];
  }
  return cats_hevc__scale_tmvp_v1581(v, distance);
}
static cats_hevc__mv cats_hevc__tmvp_ref_v1581(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned distance)
{
  return cats_hevc__tmvp_ref_v1581_wh_v1589(p, x, y, n, n, distance);
}
/* Low-delay B has no future references: use the colocated motion for the
 * requested list if present, otherwise the other list, then scale its POC
 * distance. C0 is unavailable across a CTU row; C1 is the fallback. */
static cats_hevc__mv cats_hevc__tmvp_ld_v1582_wh_v1589(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h, unsigned list)
{
  cats_hevc__mv v = {0, 0, 0};
  unsigned xx = x + w, yy = y + h;
  size_t at;
  const cats_hevc__mv *a = list ? p->col_older : p->col_mv,*b = list ? p->col_mv : p->col_older;
  if (!p->tmvp_ld || (!p->b_slice && (!p->tmvp_ld_p_active || list)) || !a || !b)return v;
  if (xx < p->cw && yy < p->ch && y / cats_hevc__ctu_v1574(p) == yy / cats_hevc__ctu_v1574(p)) {
    at = cats_hevc__mv_index_v1591(p, xx & ~15u, yy & ~15u);
    v = a[at].valid ? a[at] : b[at];
  }
  if (!v.valid) {
    xx = (x + w / 2) & ~15u;
    yy = (y + h / 2) & ~15u;
    at = cats_hevc__mv_index_v1591(p, xx, yy);
    v = a[at].valid ? a[at] : b[at];
  }
  v = cats_hevc__scale_tmvp_v1581(v, list + 1u);
  if (v.valid)v.valid = list + 1u;
  return v;
}
static cats_hevc__mv cats_hevc__tmvp_ld_v1582(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned list)
{
  return cats_hevc__tmvp_ld_v1582_wh_v1589(p, x, y, n, n, list);
}
/* Signed short-term POC scaling, HEVC 8.5.3.1.8. The anchor and middle
 * maps have reference distances independent of the current B picture.
 * Future-B collocated_from_l0_flag=0 selects L0 for a colocated Bi CU;
 * the stored middle map prefers L0, with L1 retained when L0 is absent. */
static cats_hevc__mv cats_hevc__tmvp_signed_v1582(cats_hevc__mv v, int td, int tb)
{
  int tx, scale, ax, ay;
  if (!v.valid || !td) {
    cats_hevc__mv none = {0, 0, 0};
    return none;
  }
  if (td == tb)return v;
  if (td < -128)td = -128;
  else if (td > 127)td = 127;
  if (tb < -128)tb = -128;
  else if (tb > 127)tb = 127;
  tx = (16384 + abs(td) / 2) / td;
  scale = cats_hevc__sar(tb * tx + 32, 6);
  if (scale > 4095)scale = 4095;
  else if (scale < -4096)scale = -4096;
  ax = scale * cats_hevc__clip16(v.x);
  ay = scale * cats_hevc__clip16(v.y);
  v.x = cats_hevc__clip16((ax < 0 ? -1 : 1) * ((abs(ax) +127) >> 8));
  v.y = cats_hevc__clip16((ay < 0 ? -1 : 1) * ((abs(ay) +127) >> 8));
  return v;
}
static cats_hevc__mv cats_hevc__tmvp_future_v1582_wh_v1589(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h, unsigned list)
{
  cats_hevc__mv v = {0, 0, 0};
  unsigned xx = x + w, yy = y + h;
  int td, tb;
  const cats_hevc__mv *col = p->col_is_middle ? p->col_older : p->col_mv;
  if (!p->tmvp_future || !p->b_slice || !col)return v;
  if (xx < p->cw && yy < p->ch && y / cats_hevc__ctu_v1574(p) == yy / cats_hevc__ctu_v1574(p))
    v = col[cats_hevc__mv_index_v1591(p, xx & ~15u, yy & ~15u)];
  if (!v.valid) {
    xx = (x + w / 2) & ~15u;
    yy = (y + h / 2) & ~15u;
    v = col[cats_hevc__mv_index_v1591(p, xx, yy)];
  }
  td = p->col_is_middle ? (v.valid == 1 ? (int)p->col_mid_past : -(int)p->col_mid_future) : (int)p->col_anchor_dist;
  tb = list ? -(int)p->future_forward_distance : (int)p->future_distance;
  v = cats_hevc__tmvp_signed_v1582(v, td, tb);
  if (v.valid)v.valid = list + 1;
  return v;
}
static cats_hevc__mv cats_hevc__tmvp_future_v1582(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned list)
{
  return cats_hevc__tmvp_future_v1582_wh_v1589(p, x, y, n, n, list);
}
static cats_hevc__mv cats_hevc__tmvp_b_v1582(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned list)
{
  return p->tmvp_future ? cats_hevc__tmvp_future_v1582(p, x, y, n, list) : cats_hevc__tmvp_ld_v1582(p, x, y, n, list);
}
static cats_hevc__mv cats_hevc__tmvp_v1580_wh_v1589(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h)
{
  cats_hevc__mv v = {0, 0, 0};
  unsigned xx = x + w, yy = y + h;
  if (p->tmvp_future) {
    /* The previous committed P anchor is L0[0], not the intervening
     * B pictures. Its motion map stores quarter-luma vectors and its
     * own POC distance; a shortened GOP tail can have a different tb. */
    if (!p->tmvp_anchor || p->b_slice || !p->col_anchor_dist || !p->col_mv)return v;
    if (xx < p->cw && yy < p->ch && y / cats_hevc__ctu_v1574(p) == yy / cats_hevc__ctu_v1574(p))
      v = p->col_mv[cats_hevc__mv_index_v1591(p, xx & ~15u, yy & ~15u)];
    if (!v.valid) {
      xx = (x + w / 2) & ~15u;
      yy = (y + h / 2) & ~15u;
      v = p->col_mv[cats_hevc__mv_index_v1591(p, xx, yy)];
    }
    v = cats_hevc__tmvp_signed_v1582(v, (int)p->col_anchor_dist, (int)p->future_distance);
    if (v.valid)v.valid = 1;
    return v;
  }
  if (p->tmvp_ld) {
    /* In a low-delay P slice, the only active L0 picture is the
     * immediately preceding B/P. Prefer its L0 motion, falling back
     * to L1 and scaling td=2 to tb=1 if necessary. */
    if (p->tmvp_ld_p_active && !p->b_slice)return cats_hevc__tmvp_ld_v1582_wh_v1589(p, x, y, w, h, 0);
    return v;
  }
  if (p->tmvp_refs) {
    v = cats_hevc__tmvp_ref_v1581_wh_v1589(p, x, y, w, h, p->ref_distance == 2 ? 2u : 1u);
    if (v.valid)v.valid = 1;
    return v;
  }
  if (!p->tmvp || !p->col_mv)return v;
  if (xx < p->cw && yy < p->ch && y / cats_hevc__ctu_v1574(p) == yy / cats_hevc__ctu_v1574(p)) {
    v = p->col_mv[cats_hevc__mv_index_v1591(p, xx & ~15u, yy & ~15u)];
    if (v.valid)return v;
  }
  xx = (x + w / 2) & ~15u;
  yy = (y + h / 2) & ~15u;
  return p->col_mv[cats_hevc__mv_index_v1591(p, xx, yy)];
}
static cats_hevc__mv cats_hevc__tmvp_v1580(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n)
{
  return cats_hevc__tmvp_v1580_wh_v1589(p, x, y, n, n);
}
static int cats_hevc__mv_equal(cats_hevc__mv a, cats_hevc__mv b)
{
  return a.x == b.x && a.y == b.y;
}
/* Conservative interoperability gate for P following a reference B.
 * P has only L0 and the normative low-delay temporal predictor prefers
 * the colocated L0 when both lists are present. FFmpeg 7.1.5 matched
 * encoder reconstruction with this enabled unconditionally, but libde265
 * 1.0.15 disagreed on some lossy P-after-B streams. Avoid the ambiguous
 * dual-list case: if scaled colocated L0/L1 would yield different vectors,
 * disable P TMVP for the whole slice (including the merge list) rather
 * than emit a stream with known decoder disagreement. B TMVP is unchanged.
 * Only the 16-luma sampling grid can be used for a temporal candidate.
 * This is an encoder policy, not a different decoder prediction rule. */
static int cats_hevc__ld_p_tmvp_safe_v1599(const cats_hevc__picture *p)
{
  unsigned x, y;
  if (!p->col_mv || !p->col_older)return 0;
  for (y = 0; y < p->ch; y += 16)for (x = 0; x < p->cw; x += 16) {
      size_t at = cats_hevc__mv_index_v1591(p, x, y);
      cats_hevc__mv a = p->col_mv[at], b = p->col_older[at];
      if (a.valid && b.valid) {
        a = cats_hevc__scale_tmvp_v1581(a, 1);
        b = cats_hevc__scale_tmvp_v1581(b, 1);
        if (!a.valid || !b.valid || !cats_hevc__mv_equal(a, b))return 0;
      }
    }
  return 1;
}
/* The only reference list is L0[0]; every inter neighbor has the same
 * reference POC. Optional v1580 temporal candidate; no scaled spatial candidate. */
static void cats_hevc__motion_candidates(const cats_hevc__picture *p, unsigned x, unsigned y,
    cats_hevc__mv pred[2], cats_hevc__mv *merge)
{
  int cx = (int)x, cy = (int)y;
  cats_hevc__mv a0 = cats_hevc__mv_at(p, cx - 1, cy + 8), a1 = cats_hevc__mv_at(p, cx - 1, cy + 7);
  cats_hevc__mv b0 = cats_hevc__mv_at(p, cx + 8, cy - 1), b1 = cats_hevc__mv_at(p, cx + 7, cy - 1), b2 = cats_hevc__mv_at(p, cx - 1, cy - 1);
  cats_hevc__mv a = a0.valid ? a0 : a1, b = b0.valid ? b0 : b1.valid ? b1 : b2, zero = {0, 0, 1};
  *merge = a1.valid ? a1 : b1.valid ? b1 : b0.valid ? b0 : a0.valid ? a0 : b2.valid ? b2 : zero;
  pred[0] = a.valid ? a : b.valid ? b : zero;
  pred[1] = (a.valid && b.valid && !cats_hevc__mv_equal(a, b)) ? b : zero;
  if (p->tmvp) {
    cats_hevc__mv t = cats_hevc__tmvp_v1580(p, x, y, 8);
    if (t.valid) {
      if (!a.valid && !b.valid) {
        *merge = t;
        pred[0] = t;
      } else if (!a.valid || !b.valid || cats_hevc__mv_equal(a, b))pred[1] = t;
    }
  }
}
/* Two short-term references at POC distances 1 and 2. Same-reference
 * neighbors take precedence; cross-reference candidates are scaled in
 * quarter-sample units (H.265 spatial AMVP). No temporal candidate. */
static cats_hevc__mv cats_hevc__scale_ref_mv(cats_hevc__mv v, unsigned distance)
{
  if (v.valid && v.valid != distance) {
    if (distance == 2) {
      v.x *= 2;
      v.y *= 2;
    } else {
      v.x /= 2;
      v.y /= 2;
    }
    v.valid = distance;
  }
  return v;
}
static void cats_hevc__mixed_candidates(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned distance,
                                        cats_hevc__mv pred[2], cats_hevc__mv *merge)
{
  int cx = (int)x, cy = (int)y;
  unsigned i, n = 0;
  cats_hevc__mv left[2] = {cats_hevc__mv_at(p, cx - 1, cy + 8), cats_hevc__mv_at(p, cx - 1, cy + 7)};
  cats_hevc__mv top[3] = {cats_hevc__mv_at(p, cx + 8, cy - 1), cats_hevc__mv_at(p, cx + 7, cy - 1), cats_hevc__mv_at(p, cx - 1, cy - 1)};
  cats_hevc__mv a = {0, 0, 0}, b = {0, 0, 0}, zero = {0, 0, 1};
  *merge = left[1].valid ? left[1] : top[1].valid ? top[1] : top[0].valid ? top[0] : left[0].valid ? left[0] : top[2].valid ? top[2] : zero;
  for (i = 0; i < 2; i++)if (left[i].valid == distance) {
      a = left[i];
      break;
    }
  if (!a.valid)for (i = 0; i < 2; i++)if (left[i].valid) {
        a = cats_hevc__scale_ref_mv(left[i], distance);
        break;
      }
  for (i = 0; i < 3; i++)if (top[i].valid == distance) {
      b = top[i];
      break;
    }
  if (!a.valid) {
    a = b;
    b.valid = 0;
    for (i = 0; i < 3; i++)if (top[i].valid) {
        b = cats_hevc__scale_ref_mv(top[i], distance);
        break;
      }
  }
  if (a.valid)pred[n++] = a;
  if (b.valid && (!a.valid || !cats_hevc__mv_equal(a, b)))pred[n++] = b;
  if (p->tmvp_refs) {
    cats_hevc__mv t = cats_hevc__tmvp_ref_v1581(p, x, y, 8, distance);
    if (n < 2 && t.valid)pred[n++] = t;
    if (!left[1].valid && !top[1].valid && !top[0].valid && !left[0].valid && !top[2].valid) {
      t = cats_hevc__tmvp_ref_v1581(p, x, y, 8, 1);
      if (t.valid) * merge = t;
    }
  }
  while (n < 2)pred[n++] = zero;
}
/* H.265 8.5.3.3.3: fractional sample interpolation; the luma filter
 * uses 8 taps at quarter-sample phases and 420 chroma uses 4 taps at
 * eighth-sample phases. Border extension refers to coded picture dimensions,
 * not its conformance window. Do not clip the first separable pass. */
static const int8_t cats_hevc__luma_phase[4][8] = {
  {0, 0, 0, 64, 0, 0, 0, 0}, {-1, 4, -10, 58, 17, -5, 1, 0},
  {-1, 4, -11, 40, 40, -11, 4, -1}, {0, 1, -5, 17, 58, -10, 4, -1}
};
static const int8_t cats_hevc__chroma_phase[8][4] = {
  {0, 64, 0, 0}, {-2, 58, 10, -2}, {-4, 54, 16, -2}, {-6, 46, 28, -4},
  {-4, 36, 36, -4}, {-4, 28, 46, -6}, {-2, 16, 54, -4}, {-2, 10, 58, -2}
};
static inline unsigned cats_hevc__edge(int x, unsigned n)
{
  return x < 0 ? 0u : (unsigned)x >= n ? n - 1u : (unsigned)x;
}
static inline int cats_hevc__edge_ref(const uint16_t *ref, unsigned w, unsigned h, int x, int y)
{
  return ref[(size_t)cats_hevc__edge(y, h) * w + cats_hevc__edge(x, w)];
}
/* Predicted n*n block, n=4 or 8; dx/dy are quarter-luma units for all planes. */
static void cats_hevc__qpel_predict(const uint16_t *ref, unsigned w, unsigned h,
                                    unsigned x, unsigned y, unsigned n, unsigned chroma, unsigned depth, int dx, int dy, int *pred)
{
  unsigned phase_bits = chroma ? 3u : 2u, scale = 1u << phase_bits, taps = chroma ? 4u : 8u;
  int ix = cats_hevc__sar(dx, phase_bits), iy = cats_hevc__sar(dy, phase_bits);
  unsigned fx = (unsigned)(dx - ix * (int)scale), fy = (unsigned)(dy - iy * (int)scale), i, j, k;
  const int8_t *hx = chroma ? cats_hevc__chroma_phase[fx] : cats_hevc__luma_phase[fx];
  const int8_t *hy = chroma ? cats_hevc__chroma_phase[fy] : cats_hevc__luma_phase[fy];
  int before = chroma ? 1 : 3, ox = (int)x + ix, oy = (int)y + iy;
  if (!fx && !fy) {
    for (j = 0; j < n; j++)for (i = 0; i < n; i++)pred[j * n + i] = cats_hevc__edge_ref(ref, w, h, ox + (int)i, oy + (int)j);
  } else if (!fx || !fy) {
    const int8_t *f = fx ? hx : hy;
    for (j = 0; j < n; j++)for (i = 0; i < n; i++) {
        int sum = 0;
        for (k = 0; k < taps; k++)if (f[k]) {
            int off = (int)k - before;
            sum += f[k] * cats_hevc__edge_ref(ref, w, h, ox + (int)i + (fx ? off : 0), oy + (int)j + (fy ? off : 0));
          }
        pred[j * n + i] = cats_hevc__clip_sample(cats_hevc__sar(sum + 32, 6), depth);
      }
  } else {
    int tmp[15 * 8];
    unsigned sh1 = depth - 8, sh3 = 14 - depth;
    for (j = 0; j < n + taps - 1; j++)for (i = 0; i < n; i++) {
        int sum = 0;
        for (k = 0; k < taps; k++)if (hx[k])sum += hx[k] * cats_hevc__edge_ref(ref, w, h, ox + (int)i + (int)k - before, oy + (int)j - before);
        tmp[j * n + i] = cats_hevc__sar(sum, sh1);
      }
    for (j = 0; j < n; j++)for (i = 0; i < n; i++) {
        int sum = 0;
        for (k = 0; k < taps; k++)sum += hy[k] * tmp[(j + k) * n + i];
        pred[j * n + i] = cats_hevc__clip_sample(cats_hevc__sar(cats_hevc__sar(sum, 6) + (1 << (sh3 - 1)), sh3), depth);
      }
  }
}
/* v1525: HEVC fractional prediction in the 14-bit internal domain.
 * Unbiased representation (no -8192 offset); the final Bi average applies
 * the rounding and clipping once, not independently to each reference.
 * The 2D first pass truncates to internal precision before vertical filtering. */
static void cats_hevc__qpel_internal_v1525(const uint16_t *ref, unsigned w, unsigned h,
    unsigned x, unsigned y, unsigned n, unsigned chroma, unsigned depth, int dx, int dy, int *pred)
{
  unsigned phase_bits = chroma ? 3u : 2u, scale = 1u << phase_bits, taps = chroma ? 4u : 8u;
  int ix = cats_hevc__sar(dx, phase_bits), iy = cats_hevc__sar(dy, phase_bits);
  unsigned fx = (unsigned)(dx - ix * (int)scale), fy = (unsigned)(dy - iy * (int)scale), i, j, k;
  const int8_t *hx = chroma ? cats_hevc__chroma_phase[fx] : cats_hevc__luma_phase[fx];
  const int8_t *hy = chroma ? cats_hevc__chroma_phase[fy] : cats_hevc__luma_phase[fy];
  int before = chroma ? 1 : 3, ox = (int)x + ix, oy = (int)y + iy;
  unsigned sh = depth - 8;
  if (!fx && !fy) {
    for (j = 0; j < n; j++)for (i = 0; i < n; i++)pred[j * n + i] = cats_hevc__edge_ref(ref, w, h, ox + (int)i, oy + (int)j) * (1 << (14 - depth));
  } else if (!fx || !fy) {
    const int8_t *f = fx ? hx : hy;
    for (j = 0; j < n; j++)for (i = 0; i < n; i++) {
        int sum = 0;
        for (k = 0; k < taps; k++)if (f[k]) {
            int off = (int)k - before;
            sum += f[k] * cats_hevc__edge_ref(ref, w, h, ox + (int)i + (fx ? off : 0), oy + (int)j + (fy ? off : 0));
          }
        pred[j * n + i] = cats_hevc__sar(sum, sh);
      }
  } else {
    int tmp[15 * 8];
    for (j = 0; j < n + taps - 1; j++)for (i = 0; i < n; i++) {
        int sum = 0;
        for (k = 0; k < taps; k++)if (hx[k])sum += hx[k] * cats_hevc__edge_ref(ref, w, h, ox + (int)i + (int)k - before, oy + (int)j - before);
        tmp[j * n + i] = cats_hevc__sar(sum, sh);
      }
    for (j = 0; j < n; j++)for (i = 0; i < n; i++) {
        int sum = 0;
        for (k = 0; k < taps; k++)sum += hy[k] * tmp[(j + k) * n + i];
        pred[j * n + i] = cats_hevc__sar(sum, 6);
      }
  }
}
/* H.265 explicit weighted prediction, unbiased 14-bit internal samples.
 * Depth 8..12, denom 0..7, legal delta weights and ordinary offsets.
 * Intermediate multiplication fits int for all allowed weights and samples. */
static inline int cats_hevc__wp_uni_v1534(int a, int w, int o, unsigned depth, unsigned denom)
{
  unsigned sh = 14 - depth + denom;
  return cats_hevc__clip_sample(cats_hevc__sar(a * w + (1 << (sh - 1)), sh) + o * (1 << (depth - 8)), depth);
}
static inline int cats_hevc__wp_bi_v1534(int a, int b, int w0, int w1, int o0, int o1, unsigned depth, unsigned denom)
{
  unsigned sh = 14 - depth + denom;
  return cats_hevc__clip_sample(cats_hevc__sar(a * w0 + b * w1 + ((o0 + o1) * (1 << (depth - 8)) + 1) * (1 << sh), sh + 1), depth);
}
static inline int cats_hevc__wp_uni_v1531(int a, int w, int o, unsigned depth)
{
  return cats_hevc__wp_uni_v1534(a, w, o, depth, 5);
}
static inline int cats_hevc__wp_bi_v1531(int a, int b, int w0, int w1, int o0, int o1, unsigned depth)
{
  return cats_hevc__wp_bi_v1534(a, b, w0, w1, o0, o1, depth, 5);
}
static inline void cats_hevc__wp_identity_v1534(cats_hevc__wp_v1531 *wp, unsigned y, unsigned c)
{
  unsigned l, k;
  wp->denom[0] = y;
  wp->denom[1] = c;
  for (l = 0; l < 2; l++)for (k = 0; k < 3; k++) {
      wp->w[l][k] = 1 << wp->denom[k != 0];
      wp->o[l][k] = 0;
    }
}
static inline void cats_hevc__wp_identity_v1531(cats_hevc__wp_v1531 *wp)
{
  cats_hevc__wp_identity_v1534(wp, 5, 5);
}
static inline int64_t cats_hevc__wp_round_v1531(int64_t n, int64_t d)
{
  return n < 0 ? -((-n + d / 2) / d) : (n + d / 2) / d;
}
static inline int cats_hevc__wp_bound_v1531(int64_t v, int lo, int hi)
{
  return v < lo ? lo : v > hi ? hi : (int)v;
}
/* Fit global per-plane gain and offset on a bounded spatial grid of cropped
 * source/reconstructed reference pairs. Try identity, offset-only, gain-only,
 * and nearby affine parameters with exact clipped sample SSE. Motion is then
 * searched using the weighted predictor. Full-slice RD can reject this fit. */
static unsigned cats_hevc__wp_fit_v1532(cats_hevc__picture *p, unsigned lists)
{
  unsigned l, k, x, y, active = 0;
  int scale = 1 << (p->depth - 8), internal = 1 << (14 - p->depth);
  cats_hevc__wp_identity_v1531(&p->wp);
  for (l = 0; l < lists; l++)for (k = 0; k < cats_hevc__planes(p->format); k++) {
      unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
      unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx;
      unsigned step = (w > h ? w : h) / 64 + 1, n = 0, i, j;
      const uint16_t *r = l ? p->alt_ref[k] : p->ref[k];
      int64_t sr = 0, ss = 0, srr = 0, srs = 0, var, cov;
      uint64_t base = 0, best;
      int gain, ws[4], bw = 32, bo = 0;
      for (y = 0; y < h; y += step)for (x = 0; x < w; x += step) {
          int a = r[(size_t)y * stride + x], b = (int)cats_hevc__sample(p->src[k], (size_t)y * w + x, p->depth), d = b - a;
          ++n;
          sr += a;
          ss += b;
          srr += (int64_t)a * a;
          srs += (int64_t)a * b;
          base += (uint64_t)(d * d);
        }
      var = (int64_t)n * srr - sr * sr;
      cov = (int64_t)n * srs - sr * ss;
      if (!base)continue;
      gain = var ? cats_hevc__wp_bound_v1531(cats_hevc__wp_round_v1531(cov * 32, var), -32, 96) : 32;
      ws[0] = 32;
      ws[1] = gain;
      ws[2] = gain > -32 ? gain - 1 : gain;
      ws[3] = gain < 96 ? gain + 1 : gain;
      best = base;
      for (i = 0; i < 4; i++) {
        int g = ws[i], off = cats_hevc__wp_bound_v1531(cats_hevc__wp_round_v1531(32 * ss - g * sr, (int64_t)32 * n * scale), -128, 127);
        int os[4] = {0, off, off > -128 ? off - 1 : off, off < 127 ? off + 1 : off};
        for (j = 0; j < 4; j++) {
          int o = os[j];
          uint64_t err = 0;
          if (g == 32 && !o)continue;
          for (y = 0; y < h; y += step)for (x = 0; x < w; x += step) {
              int a = r[(size_t)y * stride + x], b = (int)cats_hevc__sample(p->src[k], (size_t)y * w + x, p->depth);
              int d = b - cats_hevc__wp_uni_v1531(a * internal, g, o, p->depth);
              err += (uint64_t)(d * d);
            }
          if (err < best) {
            best = err;
            bw = g;
            bo = o;
          }
        }
      }
      if (base - best > (uint64_t)n * scale * scale / 4) {
        p->wp.w[l][k] = bw;
        p->wp.o[l][k] = bo;
        active = 1;
      }
    }
  return active;
}
static inline unsigned cats_hevc__wp_fit_v1531(cats_hevc__picture *p)
{
  return cats_hevc__wp_fit_v1532(p, 2);
}
/* Fit a single component at a selected denominator. Use the legal signed
 * delta-weight interval; for chroma also enforce representable offset deltas.
 * Evaluate exact clipped samples on the same bounded grid as the old fit. */
static uint64_t cats_hevc__wp_fit_plane_v1534(const cats_hevc__picture *p, cats_hevc__wp_v1531 *wp, unsigned l, unsigned k)
{
  unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
  unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx;
  unsigned step = (w > h ? w : h) / 64 + 1, n = 0, x, y, i, j, denom = wp->denom[k != 0];
  const uint16_t *r = l ? p->alt_ref[k] : p->ref[k];
  int scale = 1 << (p->depth - 8), internal = 1 << (14 - p->depth), one = 1 << denom;
  int lo = one - 128, hi = one + 127, gain, ws[4], bw = one, bo = 0;
  int64_t sr = 0, ss = 0, srr = 0, srs = 0, var, cov;
  uint64_t base = 0, best;
  for (y = 0; y < h; y += step)for (x = 0; x < w; x += step) {
      int a = r[(size_t)y * stride + x], b = (int)cats_hevc__sample(p->src[k], (size_t)y * w + x, p->depth), d = b - a;
      ++n;
      sr += a;
      ss += b;
      srr += (int64_t)a * a;
      srs += (int64_t)a * b;
      base += (uint64_t)(d * d);
    }
  if (!base)return 0;
  /* At least one legal ordinary chroma offset must be representable. */
  if (k) {
    if (lo < -3 * one)lo = -3 * one;
    if (hi > 5 * one - 1)hi = 5 * one - 1;
  }
  var = (int64_t)n * srr - sr * sr;
  cov = (int64_t)n * srs - sr * ss;
  gain = var ? cats_hevc__wp_bound_v1531(cats_hevc__wp_round_v1531(cov * one, var), lo, hi) : one;
  ws[0] = one;
  ws[1] = gain;
  ws[2] = gain > lo ? gain - 1 : gain;
  ws[3] = gain < hi ? gain + 1 : gain;
  best = base;
  for (i = 0; i < 4; i++) {
    int g = ws[i], ol = -128, oh = 127, off, os[4], term = (128 >> denom) * g;
    if (k) {
      if (ol < -384 - term)ol = -384 - term;
      if (oh > 639 - term)oh = 639 - term;
    }
    if (ol > oh)continue;
    off = cats_hevc__wp_bound_v1531(cats_hevc__wp_round_v1531((int64_t)one * ss - g * sr, (int64_t)one * n * scale), ol, oh);
    os[0] = cats_hevc__wp_bound_v1531(0, ol, oh);
    os[1] = off;
    os[2] = off > ol ? off - 1 : off;
    os[3] = off < oh ? off + 1 : off;
    for (j = 0; j < 4; j++) {
      int o = os[j];
      uint64_t err = 0;
      if (g == one && !o)continue;
      for (y = 0; y < h; y += step)for (x = 0; x < w; x += step) {
          int a = r[(size_t)y * stride + x], b = (int)cats_hevc__sample(p->src[k], (size_t)y * w + x, p->depth);
          int d = b - cats_hevc__wp_uni_v1534(a * internal, g, o, p->depth, denom);
          err += (uint64_t)(d * d);
        }
      if (err < best) {
        best = err;
        bw = g;
        bo = o;
      }
    }
  }
  if (base - best > (uint64_t)n * scale * scale / 4) {
    wp->w[l][k] = bw;
    wp->o[l][k] = bo;
    return best;
  }
  return base;
}
static inline unsigned cats_hevc__wp_ue_bits_v1534(unsigned v)
{
  unsigned n = 1;
  for (++v; v > 1; v >>= 1)n += 2;
  return n;
}
static inline unsigned cats_hevc__wp_se_bits_v1534(int v)
{
  return cats_hevc__wp_ue_bits_v1534((unsigned)(v > 0 ? 2 * v - 1 : -2 * v));
}
static unsigned cats_hevc__wp_table_bits_v1534(const cats_hevc__wp_v1531 *wp, unsigned format, unsigned lists)
{
  unsigned l, k, n = cats_hevc__wp_ue_bits_v1534(wp->denom[0]);
  if (format != CATS_HEVC_400)n += cats_hevc__wp_se_bits_v1534((int)wp->denom[1] - (int)wp->denom[0]);
  for (l = 0; l < lists; l++) {
    n += 1 + (format != CATS_HEVC_400);
    if (cats_hevc__wp_flag_v1534(wp, l, 0))n += cats_hevc__wp_se_bits_v1534(wp->w[l][0] - cats_hevc__wp_base_v1534(wp, 0)) + cats_hevc__wp_se_bits_v1534(wp->o[l][0]);
    if (format != CATS_HEVC_400 && cats_hevc__wp_flag_v1534(wp, l, 1))for (k = 1; k < 3; k++)n += cats_hevc__wp_se_bits_v1534(wp->w[l][k] - cats_hevc__wp_base_v1534(wp, k)) + cats_hevc__wp_se_bits_v1534(cats_hevc__wp_chroma_delta_v1534(wp, l, k));
  }
  return n;
}
static unsigned cats_hevc__wp_active_v1534(const cats_hevc__wp_v1531 *wp, unsigned format, unsigned lists)
{
  unsigned l;
  for (l = 0; l < lists; l++)if (cats_hevc__wp_flag_v1534(wp, l, 0) || (format != CATS_HEVC_400 && cats_hevc__wp_flag_v1534(wp, l, 1)))return 1;
  return 0;
}
/* Fit each denominator once per component; combine the eight luma and eight
 * chroma choices (64 pairs) using sampled SSE and exact table syntax length.
 * Full-slice comparison still includes the original denominator-5 fit. */
static void cats_hevc__wp_fit_denoms_v1534(cats_hevc__picture *p, unsigned lists, cats_hevc__wp_v1531 *fit)
{
  cats_hevc__wp_v1531 t[8], v;
  uint64_t err[8][2] = {{0}}, best = UINT64_MAX;
  unsigned d, l, k, y, c, planes = cats_hevc__planes(p->format);
  if (p->wp_denom_mode == 2) {
    cats_hevc__wp_identity_v1534(fit, p->wp_luma_denom, p->wp_chroma_denom);
    for (l = 0; l < lists; l++)for (k = 0; k < planes; k++)(void)cats_hevc__wp_fit_plane_v1534(p, fit, l, k);
    return;
  }
  for (d = 0; d < 8; d++) {
    cats_hevc__wp_identity_v1534(&t[d], d, d);
    for (l = 0; l < lists; l++)for (k = 0; k < planes; k++)err[d][k != 0] += cats_hevc__wp_fit_plane_v1534(p, &t[d], l, k);
  }
  for (y = 0; y < 8; y++)for (c = 0; c < 8; c++) {
      uint64_t cost;
      if (planes == 1 && y != c)continue;
      v = t[y];
      v.denom[1] = c;
      for (l = 0; l < 2; l++)for (k = 1; k < 3; k++) {
          v.w[l][k] = t[c].w[l][k];
          v.o[l][k] = t[c].o[l][k];
        }
      cost = err[y][0] + err[c][1] + (UINT64_C(1) << (2 * (p->depth - 8))) * cats_hevc__wp_table_bits_v1534(&v, p->format, lists);
      if (cost < best) {
        best = cost;
        *fit = v;
      }
    }
}
#ifndef CATS_HEVC_WP_DENOM_TRACE
#define CATS_HEVC_WP_DENOM_TRACE(y,c,active) ((void)0)
#endif
static unsigned cats_hevc__qpel_cost(const cats_hevc__picture *p, unsigned x, unsigned y, int dx, int dy)
{
  unsigned plane, i, j, cost = 0;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sxshift = plane && p->format != CATS_HEVC_444, syshift = plane && p->format == CATS_HEVC_420;
    unsigned nx = 8u >> sxshift, ny = 8u >> syshift, px = x >> sxshift, py = y >> syshift;
    unsigned w = p->cfg->width >> sxshift, h = p->cfg->height >> syshift;
    unsigned bx, by;
    int block[16];
    for (by = 0; by < ny; by += 4)for (bx = 0; bx < nx; bx += 4) {
        if (p->wp_active && (p->b_slice ? p->weighted_b : p->weighted_p)) {
          cats_hevc__qpel_internal_v1525(p->ref[plane], p->cw >> sxshift, p->ch >> syshift, px + bx, py + by, 4, plane != 0, p->depth,
                                         dx * (plane && !sxshift ? 2 : 1), dy * (plane && !syshift ? 2 : 1), block);
          for (i = 0; i < 16; i++)block[i] = cats_hevc__wp_uni_v1534(block[i], p->wp.w[p->wp_list][plane], p->wp.o[p->wp_list][plane], p->depth, p->wp.denom[plane != 0]);
        } else cats_hevc__qpel_predict(p->ref[plane], p->cw >> sxshift, p->ch >> syshift, px + bx, py + by, 4, plane != 0, p->depth,
                                         dx * (plane && !sxshift ? 2 : 1), dy * (plane && !syshift ? 2 : 1), block);
        for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
            unsigned sx = px + bx + i < w ? px + bx + i : w - 1, sy = py + by + j < h ? py + by + j : h - 1;
            int d = (int)cats_hevc__sample(p->src[plane], (size_t)sy * w + sx, p->depth) - block[j * 4 + i];
            cost += (unsigned)(d < 0 ? -d : d);
          }
      }
  }
  return cost;
}
static unsigned cats_hevc__motion_cost(const cats_hevc__picture *p, unsigned x, unsigned y, int dx, int dy)
{
  unsigned plane, i, j, cost = 0;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sxshift = plane && p->format != CATS_HEVC_444, syshift = plane && p->format == CATS_HEVC_420;
    unsigned nx = 8u >> sxshift, ny = 8u >> syshift, px = x >> sxshift, py = y >> syshift;
    unsigned w = p->cfg->width >> sxshift, h = p->cfg->height >> syshift, stride = p->cw >> sxshift;
    unsigned rx = (unsigned)((int)px + dx / (1 << sxshift)), ry = (unsigned)((int)py + dy / (1 << syshift));
    for (j = 0; j < ny; j++)for (i = 0; i < nx; i++) {
        unsigned sx = px + i < w ? px + i : w - 1, sy = py + j < h ? py + j : h - 1;
        int a = p->ref[plane][(size_t)(ry + j) * stride + rx + i], d;
        if (p->wp_active && (p->b_slice ? p->weighted_b : p->weighted_p))a = cats_hevc__wp_uni_v1534(a * (1 << (14-p->depth)), p->wp.w[p->wp_list][plane], p->wp.o[p->wp_list][plane], p->depth, p->wp.denom[plane != 0]);
        d = (int)cats_hevc__sample(p->src[plane], (size_t)sy * w + sx, p->depth) - a;
        cost += (unsigned)(d < 0 ? -d : d);
      }
  }
  return cost;
}
/* Even-integer coarse search, then optional integer/half/quarter refinement.
 * Tie-break for shorter displacement and lower vector signalling. */
static cats_hevc__mv cats_hevc__motion_search(const cats_hevc__picture *p, unsigned x, unsigned y)
{
  cats_hevc__mv best = {0, 0, 1};
  unsigned cost = cats_hevc__motion_cost(p, x, y, 0, 0), weight = 1u << (p->depth - 8);
  int dx, dy, r = (int)(p->search & ~1u);
  if (!cost)return best;
  for (dy = -r; dy <= r; dy += 2)for (dx = -r; dx <= r; dx += 2) {
      unsigned c;
      if ((!dx && !dy) || (int)x + dx < 0 || (int)y + dy < 0 ||
          (int)x + dx + 8 > (int)p->cw || (int)y + dy + 8 > (int)p->ch)continue;
      c = cats_hevc__motion_cost(p, x, y, dx, dy) + weight * (unsigned)(abs(dx) + abs(dy));
      if (c < cost) {
        cost = c;
        best.x = dx;
        best.y = dy;
      }
    }
  if (p->qpel) {
    int step, range = 4 * (int)p->search;
    best.x *= 4;
    best.y *= 4;
    /* Refine around the coarse winner with a bounded 3x3 search at
     * 1, 1/2 and 1/4 luma-pixel steps; evaluate actual chroma too. */
    for (step = 4; step; step /= 2) {
      int bx = best.x, by = best.y;
      for (dy = -step; dy <= step; dy += step)for (dx = -step; dx <= step; dx += step) {
          int nx = bx + dx, ny = by + dy;
          unsigned c;
          if ((!dx && !dy) || abs(nx) > range || abs(ny) > range)continue;
          c = cats_hevc__qpel_cost(p, x, y, nx, ny) + weight * (unsigned)((abs(nx) + abs(ny) +3) / 4);
          if (c < cost) {
            cost = c;
            best.x = nx;
            best.y = ny;
          }
        }
    }
  }
  return best;
}

/* Each plane is tiled with 4x4 TUs in raster order. 4:2:2 has two
 * vertical chroma TUs; 4:4:4 has four per component. */
static unsigned cats_hevc__cu_transform(cats_hevc__picture *p, unsigned x, unsigned y,
                                        int coeff[][16], unsigned nz[], int inter, int dx, int dy, unsigned luma, unsigned chroma_code)
{
  unsigned plane, bx, by, k = 0, total = 0;
  int fractional[16];
  unsigned weighted = inter && !p->b_slice && p->weighted_p && p->wp_active;
  const int *pred = inter && (p->qpel || weighted) ? fractional : NULL;
  p->intra_boundary_diff = 0;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420;
    unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx;
    for (by = 0; by < (8u >> sy); by += 4)for (bx = 0; bx < (8u>>sx); bx += 4) {
        unsigned px = (x >> sx) + bx, py = (y >> sy) + by;
        unsigned imode = plane ? cats_hevc__chroma_mode(luma, chroma_code, p->format) : luma;
        unsigned ts = (p->ts_mask >> k) & 1u, dir = (p->rdpcm_map >> (2 * k)) & 3u;
        /* H.265 8.4.4.1: implicit RDPCM is inferred from the actual
         * component intra mode (after the 4:2:2 remap) and TU bypass.
         * No per-TU RDPCM flag is coded for an intra CU. */
        if (!inter && p->rdpcm > 1 && (ts || p->cfg->lossless))dir = imode == 10 ? 1u : imode == 26 ? 2u : 0u;
        if (weighted) {
          unsigned i;
          int mul = p->qpel ? 1 : 4;
          cats_hevc__qpel_internal_v1525(p->ref[plane], stride, p->ch >> sy, px, py, 4, plane != 0, p->depth,
                                         dx * mul * (plane && !sx ? 2 : 1), dy * mul * (plane && !sy ? 2 : 1), fractional);
          for (i = 0; i < 16; i++)fractional[i] = cats_hevc__wp_uni_v1534(fractional[i], p->wp.w[p->wp_list][plane], p->wp.o[p->wp_list][plane], p->depth, p->wp.denom[plane != 0]);
        } else if (pred)cats_hevc__qpel_predict(p->ref[plane], stride, p->ch >> sy, px, py, 4, plane != 0, p->depth,
                                                  dx * (plane && !sx ? 2 : 1), dy * (plane && !sy ? 2 : 1), fractional);
        if (!inter && imode != 1) {
          unsigned disable = p->rdpcm > 1 && p->cfg->lossless;
          cats_hevc__predict_intra_v1574(p->rec[plane], stride, p->ch >> sy, px, py, imode, p->depth, fractional, sx, sy, plane != 0, disable, cats_hevc__ctu_v1574(p));
          /* Some decoders retain the angular edge filter on bypassed
           * luma TUs. Avoid the ambiguous reconstruction rather than
           * emit non-normative residuals. Chroma is never edge filtered. */
          if (disable && p->rdpcm == 2 && !plane && dir) {
            int alternate[16];
            cats_hevc__predict_intra_v1574(p->rec[plane], stride, p->ch >> sy, px, py, imode, p->depth, alternate, sx, sy, 0, 0, cats_hevc__ctu_v1574(p));
            if (memcmp(fractional, alternate, sizeof(alternate)))p->intra_boundary_diff = 1;
          }
        }
        int qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
        nz[k] = cats_hevc__block(p->src[plane], w, h, p->rec[plane], stride, px, py, qp,
                                 plane ? (p->format ? 2 : 1) : 0, (int)p->cfg->lossless, coeff[k], p->depth, inter, p->ref[plane], dx / (1 << sx), dy / (1 << sy), (!inter && imode != 1) ? fractional : pred, p->quant_policy + 7u * ts + 16u * dir);
        total += nz[k++];
      }
  }
  return total;
}
static void cats_hevc__cu_recon(cats_hevc__picture *p, unsigned x, unsigned y, uint16_t samples[], int restore)
{
  unsigned plane, i, j, k = 0;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420;
    unsigned nx = 8u >> sx, ny = 8u >> sy, px = x >> sx, py = y >> sy, stride = p->cw >> sx;
    for (j = 0; j < ny; j++)for (i = 0; i < nx; i++) {
        uint16_t *v = &p->rec[plane][(size_t)(py + j) * stride + px + i];
        if (restore) * v = samples[k];
        else samples[k] = *v;
        ++k;
      }
  }
}
static uint64_t cats_hevc__cu_sse(const cats_hevc__picture *p, unsigned x, unsigned y)
{
  unsigned plane, i, j;
  uint64_t sse = 0;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sxshift = plane && p->format != CATS_HEVC_444, syshift = plane && p->format == CATS_HEVC_420;
    unsigned nx = 8u >> sxshift, ny = 8u >> syshift, px = x >> sxshift, py = y >> syshift;
    unsigned w = p->cfg->width >> sxshift, h = p->cfg->height >> syshift, stride = p->cw >> sxshift;
    for (j = 0; j < ny; j++)for (i = 0; i < nx; i++) {
        unsigned sx = px + i < w ? px + i : w - 1, sy = py + j < h ? py + j : h - 1;
        int d = (int)cats_hevc__sample(p->src[plane], (size_t)sy * w + sx, p->depth) - p->rec[plane][(size_t)(py + j) * stride + px + i];
        sse += (uint64_t)(d * d);
      }
  }
  return sse;
}
static size_t cats_hevc__cu_measure(cats_hevc__picture *p, int coeff[][16], unsigned nz[], unsigned skip_ctx, const cats_hevc__inter_mode *mode)
{
  cats_hevc__ctx ctx = p->ctx;
  cats_hevc__cabac cabac = p->cabac;
  p->trial.n = 0;
  p->trial.used = 0;
  cabac.b = &p->trial;
  (void)cats_hevc__cu_bins(&cabac, &ctx, coeff, nz, p->cfg->lossless, p->inter, skip_ctx, mode, p->format);
  if (p->trial.bad) {
    p->cabac.b->bad = 1;
    return SIZE_MAX;
  }
  return cabac.read_bits - p->cabac.read_bits;
}
/* Pool unused CABAC decoder-read-bit allowance across a CTU. The legacy
 * CU limit is still reserved for every remaining CU. 64 read bits (lossless, SAO off) or 512 (lossy) are
 * reserved for split flags, SAO and termination; the original CTU bound
 * is independently checked on the finished CTU. */
static inline size_t cats_hevc__cu_limit_v1536(const cats_hevc__picture *p)
{
  size_t legacy = (p->depth == 8 ? 1180u : p->depth == 10 ? 1480u : 1770u) * cats_hevc__blocks(p->format) / 6u;
  size_t used, reserve;
  /* Preserve inexpensive PCM on ordinary lossless chroma formats.
   * Monochrome PCM has known independent-decoder differences;
   * prefer exact transform bypass there, even if the stream grows. */
  if (!p->cu_rd || !p->ctu_left || (p->cfg->lossless && p->format != CATS_HEVC_400))return legacy;
  used = p->cabac.read_bits - p->ctu_start;
  reserve = (size_t)(p->ctu_left - 1u) * legacy + (p->cfg->lossless ? 64u : 512u);
  if (used >= p->ctu_budget || reserve >= p->ctu_budget - used)return legacy;
  return p->ctu_budget - used - reserve > legacy ? p->ctu_budget - used - reserve : legacy;
}
static size_t cats_hevc__quant_refine_v1536(cats_hevc__picture *p, unsigned x, unsigned y,
    int coeff[][16], unsigned nz[], unsigned skip_ctx, cats_hevc__inter_mode *mode,
    int dx, int dy, const cats_hevc__mv *bmv, size_t bits, size_t limit);
static size_t cats_hevc__intra_choose(cats_hevc__picture *p, unsigned x, unsigned y, unsigned skip_ctx, size_t limit,
                                      cats_hevc__inter_mode *mode, int coeff[][16], unsigned nz[])
{
  unsigned pos = (y / 8) * (p->cw / 8) + x / 8, left = x && p->intra_map ? p->intra_map[pos - 1] : 1;
  unsigned above = (y & (cats_hevc__ctu_v1574(p) -1)) && p->intra_map ? p->intra_map[pos - p->cw / 8] : 1;
  uint64_t lambda = (UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8)));
  uint64_t best_cost = UINT64_MAX;
  size_t best_bits = SIZE_MAX;
  unsigned k, blocks = cats_hevc__blocks(p->format), count = p->intra_search ? 35u : 1u;
  unsigned total = count + (p->intra_search && p->format != CATS_HEVC_400 ? 5u : 0u), best_luma = 1;
  uint16_t saved[192];
  int trial[12][16];
  unsigned tnz[12];
  cats_hevc__inter_mode candidate = {0, 0, 0, 0, 0, 1, 1, 1, 4, 0, 0, 0};
  lambda = (lambda + 8) / 16;
  if (!lambda)lambda = 1;
  for (k = 0; k < total; k++) {
    unsigned m = k < count ? (k == 0 ? 1 : k == 1 ? 0 : k) : best_luma;
    size_t bits;
    uint64_t cost;
    candidate.luma = m;
    candidate.code = cats_hevc__intra_code(left, above, m);
    candidate.chroma_code = k < count ? (m == 1 ? 4u : 3u) : k - count;
    if (p->rdpcm_compat_inter && p->format != CATS_HEVC_400) {
      unsigned cm = cats_hevc__chroma_mode(m, candidate.chroma_code, p->format);
      if (cm == 10 || cm == 26)continue; /* older FFmpeg retains chroma mode for inter bypass */
    }
    if (k >= count && candidate.chroma_code == (m == 1 ? 4u : 3u))continue; /* already evaluated */
    (void)cats_hevc__cu_transform(p, x, y, trial, tnz, 0, 0, 0, m, candidate.chroma_code);
    if (p->intra_boundary_diff)continue;
    bits = cats_hevc__cu_measure(p, trial, tnz, skip_ctx, &candidate);
    if (p->cabac.b->bad)return SIZE_MAX;
    cost = cats_hevc__cu_sse(p, x, y) + lambda * bits;
    if (k == 0 || (bits <= limit && (best_bits > limit || cost < best_cost))||(bits>limit && best_bits > limit && cost < best_cost)) {
      best_bits = bits;
      best_cost = cost;
      *mode = candidate;
      best_luma = m;
      memcpy(coeff, trial, blocks * sizeof(trial[0]));
      memcpy(nz, tnz, blocks * sizeof(tnz[0]));
      cats_hevc__cu_recon(p, x, y, saved, 0);
    }
    if (p->rdpcm > 1 && !p->cfg->lossless) {
      unsigned cm = cats_hevc__chroma_mode(m, candidate.chroma_code, p->format);
      unsigned mask = (m == 10 || m == 26 ? 15u : 0u) | (cm == 10 || cm == 26 ? ((1u << blocks) -1u) & ~15u : 0u);
      if (mask) {
        p->ts_mask = mask;
        (void)cats_hevc__cu_transform(p, x, y, trial, tnz, 0, 0, 0, m, candidate.chroma_code);
        p->ts_mask = 0;
        bits = cats_hevc__cu_measure(p, trial, tnz, skip_ctx, &candidate);
        if (p->cabac.b->bad)return SIZE_MAX;
        cost = cats_hevc__cu_sse(p, x, y) + lambda * bits;
        if ((bits <= limit && (best_bits > limit || cost < best_cost))||(bits>limit && best_bits > limit && cost < best_cost)) {
          best_bits = bits;
          best_cost = cost;
          *mode = candidate;
          best_luma = m;
          memcpy(coeff, trial, blocks * sizeof(trial[0]));
          memcpy(nz, tnz, blocks * sizeof(tnz[0]));
          cats_hevc__cu_recon(p, x, y, saved, 0);
        }
      }
    }
  }
  cats_hevc__cu_recon(p, x, y, saved, 1);
  return cats_hevc__quant_refine_v1536(p, x, y, coeff, nz, skip_ctx, mode, 0, 0, NULL, best_bits, limit);
}
/* Both L0 entries active: actual trial CABAC bits and reconstruction SSE
 * choose each CU's prediction. The map holds quarter-pel MVs and 1-based
 * reference distance. Old single-reference CU logic is untouched. */
static void cats_hevc__mixed_cu(cats_hevc__picture *p, unsigned x, unsigned y)
{
  int coeff[12][16], trial[12][16];
  unsigned nz[12], tnz[12], r, k, skip_ctx = 0;
  size_t blocks = cats_hevc__blocks(p->format), pos = (size_t)(y / 8) * (p->cw / 8) + x / 8;
  size_t limit = cats_hevc__cu_limit_v1536(p), best_bits = SIZE_MAX;
  uint64_t lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16, best_cost = UINT64_MAX;
  cats_hevc__inter_mode best = {0, 0, 0, 0, 0, 1, 1, 1, 4, 0, 0, 0};
  cats_hevc__mv best_mv = {0, 0, 0};
  uint16_t saved[192],*recent[3];
  const void *prev[3];
  size_t fs = (size_t)p->cfg->width * p->cfg->height * blocks / 4u;
  if (!lambda)lambda = 1;
  if (x)skip_ctx += p->skip_map[pos - 1];
  if (y)skip_ctx += p->skip_map[pos - p->cw / 8];
  memcpy(recent, p->ref, sizeof(recent));
  memcpy(prev, p->previous, sizeof(prev));
  for (r = 0; r < 3; r++) {
    cats_hevc__inter_mode mode = {0, 0, 0, 0, 0, 1, 1, 1, 4, 0, 0, 0};
    cats_hevc__mv mv = {0, 0, 0};
    size_t bits;
    uint64_t cost;
    if (r < 2) {
      cats_hevc__mv pred[2], merge;
      unsigned total, d0, d1, same;
      int dx, dy;
      for (k = 0; k < 3; k++) {
        p->ref[k] = r ? p->alt_ref[k] : recent[k];
        if (p->depth == 8)p->previous[k] = (const uint8_t *)prev[k] - r * fs;
        else p->previous[k] = (const uint16_t*)prev[k] - r * fs;
      }
      p->wp_list = r;
      same = !(p->weighted_p && p->wp_active) && (unsigned)cats_hevc__same_cu(p, x, y);
      if (p->search && !same)mv = cats_hevc__motion_search(p, x, y);
      dx = mv.x;
      dy = mv.y;
      if (!p->qpel) {
        mv.x *= 4;
        mv.y *= 4;
      }
      mv.valid = r + 1;
      mode.intra = 0;
      mode.code = r;
      cats_hevc__mixed_candidates(p, x, y, r + 1, pred, &merge);
      mode.merge = merge.valid == mv.valid && cats_hevc__mv_equal(mv, merge);
      if (!mode.merge) {
        d0 = (unsigned)(abs(mv.x - pred[0].x) + abs(mv.y - pred[0].y));
        d1 = (unsigned)(abs(mv.x - pred[1].x) + abs(mv.y - pred[1].y));
        mode.mvp = d1 < d0;
        mode.dx = mv.x - pred[mode.mvp].x;
        mode.dy = mv.y - pred[mode.mvp].y;
      }
      if (same) {
        /* Source-identical blocks reuse the chosen reconstruction,
         * even if that reference is not the initial rec buffer. */
        for (k = 0; k < cats_hevc__planes(p->format); k++) {
          unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420, j, stride = p->cw >> sx;
          size_t off = (size_t)(y >> sy) * stride + (x >> sx);
          for (j = 0; j < (8u >> sy); j++)memcpy(p->rec[k] + off + (size_t)j * stride, p->ref[k] + off + (size_t)j * stride, (8u >> sx) * sizeof(uint16_t));
        }
        memset(trial, 0, sizeof(trial));
        memset(tnz, 0, sizeof(tnz));
        total = 0;
      } else total = cats_hevc__cu_transform(p, x, y, trial, tnz, 1, dx, dy, 1, 4);
      mode.skip = mode.merge && !total;
      bits = cats_hevc__cu_measure(p, trial, tnz, skip_ctx, &mode);
      if (!same)bits = cats_hevc__quant_refine_v1536(p, x, y, trial, tnz, skip_ctx, &mode, dx, dy, NULL, bits, limit);
    } else if (p->intra_search)bits = cats_hevc__intra_choose(p, x, y, skip_ctx, limit, &mode, trial, tnz);
    else {
      (void)cats_hevc__cu_transform(p, x, y, trial, tnz, 0, 0, 0, 1, 4);
      bits = cats_hevc__cu_measure(p, trial, tnz, skip_ctx, &mode);
      bits = cats_hevc__quant_refine_v1536(p, x, y, trial, tnz, skip_ctx, &mode, 0, 0, NULL, bits, limit);
    }
    if (p->cabac.b->bad)break;
    cost = cats_hevc__cu_sse(p, x, y) + lambda * bits;
    if (r == 0 || (bits <= limit && (best_bits > limit || cost < best_cost))||(bits>limit && best_bits > limit && cost < best_cost)) {
      best = mode;
      best_mv = mv;
      best_bits = bits;
      best_cost = cost;
      memcpy(coeff, trial, blocks * sizeof(trial[0]));
      memcpy(nz, tnz, blocks * sizeof(tnz[0]));
      cats_hevc__cu_recon(p, x, y, saved, 0);
    }
  }
  memcpy(p->ref, recent, sizeof(recent));
  memcpy(p->previous, prev, sizeof(prev));
  p->wp_list = 0;
  if (p->cabac.b->bad)return;
  cats_hevc__cu_recon(p, x, y, saved, 1);
  if (best_bits > limit) {
    cats_hevc__pcm_cu(p, x, y, skip_ctx);
    ++p->stats.intra_blocks;
    best.skip = 0;
    best_mv.valid = 0;
  } else {
    p->stats.nonzero_coefficients += cats_hevc__cu_bins(&p->cabac, &p->ctx, coeff, nz, p->cfg->lossless, 1, skip_ctx, &best, p->format);
    if (best.intra) {
      ++p->stats.intra_blocks;
#ifdef CATS_HEVC_TEST_INTRA_HIST
      ++p->intra_hist[best.luma];
      if (p->format != CATS_HEVC_400)++p->chroma_hist[best.chroma_code];
#endif
    } else if (best.skip)++p->stats.skip_blocks;
    else ++p->stats.inter_blocks;
#ifdef CATS_HEVC_WP_MIXED_TRACE
    if (!best.intra && p->weighted_p && p->wp_active)CATS_HEVC_WP_MIXED_TRACE(best.code, best.skip, best_mv.x, best_mv.y);
#endif
  }
  if (best_bits <= limit)cats_hevc__db_record(p, pos, best.intra, nz);
  if (p->intra_map)p->intra_map[pos] = (uint8_t)(best_bits <= limit && best.intra ? best.luma : 1);
  p->skip_map[pos] = (uint8_t)best.skip;
  cats_hevc__mv_store_v1591(p, p->mv_map, pos, best_mv);
  if (best_mv.valid && (best_mv.x || best_mv.y))++p->stats.nonzero_mv_blocks;
  p->stats.lossless_blocks += p->cfg->lossless;
}
/* H.265 spatial AMVP, with one distinct short-term reference per list.
 * Vectors in the committed maps are quarter-luma units. For POC distances
 * 1 and 2, cross-list scaling is multiplication by 2 or division by 2
 * with half ties toward zero (H.265 temporal MV scaling). */
static cats_hevc__mv cats_hevc__b_mv_at(const cats_hevc__picture *p, int x, int y, unsigned list)
{
  return cats_hevc__mv_lookup_v1591(p, p->b_mv[list], x, y);
}
/* H.265 8.5.3.2.7: signed POC distances, clipped fixed point ratio,
 * round magnitudes with +127 (ties toward zero). Here distances are 1..3. */
static cats_hevc__mv cats_hevc__future_scale_v1528(cats_hevc__mv v, unsigned list, unsigned past, unsigned future)
{
  int td = list ? (int)past : -(int)future, tb = list ? -(int)future : (int)past;
  int tx = (16384 + abs(td) / 2) / td, scale = cats_hevc__sar(tb * tx + 32, 6);
  int a, b;
  if (scale < -4096)scale = -4096;
  else if (scale > 4095)scale = 4095;
  a = scale * v.x;
  b = scale * v.y;
  v.x = cats_hevc__clip16(a < 0 ? -((abs(a) +127) >> 8) : ((a + 127) >> 8));
  v.y = cats_hevc__clip16(b < 0 ? -((abs(b) +127) >> 8) : ((b + 127) >> 8));
  v.valid = list + 1;
  return v;
}
static cats_hevc__mv cats_hevc__b_group(const cats_hevc__picture *p, const int (*xy)[2], unsigned count, unsigned list, unsigned scaled)
{
  unsigned i;
  cats_hevc__mv v = {0, 0, 0};
  for (i = 0; i < count; i++) {
    v = cats_hevc__b_mv_at(p, xy[i][0], xy[i][1], list);
    if (v.valid)return v;
    if (scaled) {
      v = cats_hevc__b_mv_at(p, xy[i][0], xy[i][1], 1 - list);
      if (v.valid) {
        if (p->future_b)return cats_hevc__future_scale_v1528(v, list, p->future_distance, p->future_forward_distance);
        return cats_hevc__scale_ref_mv(v, list + 1);
      }
    }
  }
  return v;
}
static void cats_hevc__b_predictors(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned list, cats_hevc__mv pred[2])
{
  int cx = (int)x, cy = (int)y, left[2][2] = {{cx - 1, cy + 8}, {cx - 1, cy + 7}}, top[3][2] = {{cx + 8, cy - 1}, {cx + 7, cy - 1}, {cx - 1, cy - 1}};
  cats_hevc__mv a = cats_hevc__b_group(p, (const int (*)[2])left, 2, list, 0), b, zero = {0, 0, 1};
  unsigned n = 0;
  if (!a.valid)a = cats_hevc__b_group(p, (const int (*)[2])left, 2, list, 1);
  b = cats_hevc__b_group(p, (const int (*)[2])top, 3, list, 0);
  if (!a.valid) {
    a = b;
    b = cats_hevc__b_group(p, (const int (*)[2])top, 3, list, 1);
  }
  if (a.valid)pred[n++] = a;
  if (b.valid && (!a.valid || !cats_hevc__mv_equal(a, b)))pred[n++] = b;
  if ((p->tmvp_ld || p->tmvp_future) && n < 2) {
    cats_hevc__mv t = cats_hevc__tmvp_b_v1582(p, x, y, 8, list);
    if (t.valid)pred[n++] = t;
  }
  while (n < 2)pred[n++] = zero;
}
/* Explicit B prediction on integer or fractional luma/chroma grids, with separate
 * vectors for the two lists. No intermediate picture-sized blend buffer.
 * Optional qpel uses internal-precision interpolation for Bi prediction. */
static void cats_hevc__b_transform(cats_hevc__picture *p, unsigned x, unsigned y, unsigned dir,
                                   const cats_hevc__mv mv[2], int coeff[][16], unsigned nz[])
{
  unsigned plane, bx, by, i, j, k = 0;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420;
    unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx;
    int dx0 = mv[0].x / (4 << sx), dy0 = mv[0].y / (4 << sy), dx1 = mv[1].x / (4 << sx), dy1 = mv[1].y / (4 << sy);
    int qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
    for (by = 0; by < (8u >> sy); by += 4)for (bx = 0; bx < (8u>>sx); bx += 4) {
        unsigned px = (x >> sx) + bx, py = (y >> sy) + by;
        int pred[16];
        if (p->weighted_b && p->wp_active) {
          int a[16], b[16];
          if (dir != 1)cats_hevc__qpel_internal_v1525(p->ref[plane], stride, p->ch >> sy, px, py, 4, plane != 0, p->depth, mv[0].x * (plane && !sx ? 2 : 1), mv[0].y * (plane && !sy ? 2 : 1), a);
          if (dir != 0)cats_hevc__qpel_internal_v1525(p->alt_ref[plane], stride, p->ch >> sy, px, py, 4, plane != 0, p->depth, mv[1].x * (plane && !sx ? 2 : 1), mv[1].y * (plane && !sy ? 2 : 1), b);
          for (i = 0; i < 16; i++)pred[i] = dir == 2 ? cats_hevc__wp_bi_v1534(a[i], b[i], p->wp.w[0][plane], p->wp.w[1][plane], p->wp.o[0][plane], p->wp.o[1][plane], p->depth, p->wp.denom[plane != 0]) :
                                              cats_hevc__wp_uni_v1534(dir ? b[i] : a[i], p->wp.w[dir][plane], p->wp.o[dir][plane], p->depth, p->wp.denom[plane != 0]);
        } else if (p->b_qpel) {
          int a[16], b[16];
          int ax = mv[0].x * (plane && !sx ? 2 : 1), ay = mv[0].y * (plane && !sy ? 2 : 1);
          int bxv = mv[1].x * (plane && !sx ? 2 : 1), byv = mv[1].y * (plane && !sy ? 2 : 1);
          if (dir == 2) {
            unsigned shift = 15 - p->depth;
            cats_hevc__qpel_internal_v1525(p->ref[plane], stride, p->ch >> sy, px, py, 4, plane != 0, p->depth, ax, ay, a);
            cats_hevc__qpel_internal_v1525(p->alt_ref[plane], stride, p->ch >> sy, px, py, 4, plane != 0, p->depth, bxv, byv, b);
            for (i = 0; i < 16; i++)pred[i] = cats_hevc__clip_sample(cats_hevc__sar(a[i] + b[i] + (1 << (shift - 1)), shift), p->depth);
          } else cats_hevc__qpel_predict(dir ? p->alt_ref[plane] : p->ref[plane], stride, p->ch >> sy, px, py, 4, plane != 0, p->depth, dir ? bxv : ax, dir ? byv : ay, pred);
        } else for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
              int a = 0, b = 0;
              if (dir != 1)a = p->ref[plane][(size_t)((int)py + (int)j + dy0) * stride + (unsigned)((int)px + (int)i + dx0)];
              if (dir != 0)b = p->alt_ref[plane][(size_t)((int)py + (int)j + dy1) * stride + (unsigned)((int)px + (int)i + dx1)];
              pred[j * 4 + i] = dir == 2 ? (a + b + 1) >> 1 : a + b;
            }
        nz[k] = cats_hevc__block(p->src[plane], w, h, p->rec[plane], stride, px, py, qp,
                                 plane ? (p->format ? 2 : 1) : 0, (int)p->cfg->lossless, coeff[k], p->depth, 1, p->ref[plane], 0, 0, pred, p->quant_policy + ((p->ts_mask & (1u << k))?7u:0u)+16u*((p->rdpcm_map>>(2 * k)) & 3u));
        ++k;
      }
  }
}
/* Use the actual context state to measure each complete CU, not a fixed
 * per-coefficient entropy estimate. Reconstruct all 4x4 TUs in their
 * normal order so intra references reflect earlier TUs of that candidate.
 * Motion and prediction mode are fixed within this local refinement.
 * For candidate ties retain the original nearest-rounding result. */
static size_t cats_hevc__quant_refine_v1536(cats_hevc__picture *p, unsigned x, unsigned y,
    int coeff[][16], unsigned nz[], unsigned skip_ctx, cats_hevc__inter_mode *mode,
    int dx, int dy, const cats_hevc__mv *bmv, size_t bits, size_t limit)
{
  unsigned policy, iter, best_policy = 0, best_mask = 0, blocks = cats_hevc__blocks(p->format);
  unsigned all = (1u << blocks)-1u, rdpcm=p->rdpcm&&p->inter && !mode->intra;
  uint32_t best_map = 0;
  int trial[12][16];
  unsigned tnz[12];
  uint16_t saved[192];
  uint64_t lambda, best_cost;
  if (!p->cu_rd || (p->cfg->lossless && !rdpcm) || p->cabac.b->bad)return bits;
  lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  if (!lambda)lambda = 1;
  best_cost = cats_hevc__cu_sse(p, x, y) + lambda * bits;
  cats_hevc__cu_recon(p, x, y, saved, 0);
  /* The v1539 intra-mode search may already have selected mixed TS. */
  if (p->rdpcm > 1)for (iter = 0; iter < blocks; iter++)if (nz[iter]&CATS_HEVC__TS_MARK_V1537)best_mask |= 1u << iter;
  /* Seven legacy DCT/DST policies (including initial policy 0), four
   * all-skip policies, luma-only/chroma-only masks, then a coordinate
   * sweep toggling each TU of the current best mask. Re-encode the whole
   * CU for every candidate, with the real CABAC context and causal intra
   * reconstruction. No extra frame buffer; ties keep the earlier choice. */
  for (iter = 1; !p->cfg->lossless && iter <= (p->transform_skip ? 12u+blocks : 6u); iter++) {
    cats_hevc__inter_mode candidate = *mode;
    unsigned total = 0, mask = 0;
    size_t measured;
    uint64_t cost;
    if (iter <= 6)policy = iter;
    else if (iter <= 10) {
      policy = iter - 7;
      mask = all;
    } else if (iter <= 12) {
      policy = best_policy;
      mask = iter == 11 ? 15u : all & ~15u;
      if (mask == 0 || mask == all)continue;
    } else {
      policy = best_policy;
      mask = best_mask ^ (1u << (iter - 13));
    }
    p->quant_policy = policy;
    p->ts_mask = mask;
    if (bmv)cats_hevc__b_transform(p, x, y, candidate.code, bmv, trial, tnz);
    else total = cats_hevc__cu_transform(p, x, y, trial, tnz, p->inter && !candidate.intra, dx, dy, candidate.luma, candidate.chroma_code);
    if (!bmv && p->inter && !candidate.intra)candidate.skip = candidate.merge && !total;
    measured = cats_hevc__cu_measure(p, trial, tnz, skip_ctx, &candidate);
    if (p->cabac.b->bad)break;
    cost = cats_hevc__cu_sse(p, x, y) + lambda * measured;
    if ((measured <= limit && (bits > limit || cost < best_cost))||(measured>limit && bits > limit && cost < best_cost)) {
      bits = measured;
      best_cost = cost;
      *mode = candidate;
      best_policy = policy;
      best_mask = mask;
      memcpy(coeff, trial, blocks * sizeof(trial[0]));
      memcpy(nz, tnz, blocks * sizeof(tnz[0]));
      cats_hevc__cu_recon(p, x, y, saved, 0);
#ifdef CATS_HEVC_CU_RD_TRACE
      if (iter <= 6)CATS_HEVC_CU_RD_TRACE(policy, p->inter, p->b_slice, candidate.intra, measured);
#endif
    }
  }
  /* Compare both full-CU directions (four quantizer biases for lossy),
   * then refine each TU against the current best map. The local choices
   * are ordinary transform, plain TS, horizontal RDPCM and vertical
   * RDPCM; lossless omits the redundant plain TS option. */
  for (iter = 0; rdpcm && iter < (p->cfg->lossless ? 2u : 8u) +4u * blocks && !p->cabac.b->bad; iter++) {
    cats_hevc__inter_mode candidate = *mode;
    unsigned global = p->cfg->lossless ? 2u : 8u;
    unsigned total = 0, mask = best_mask, dir, trial_policy = best_policy;
    uint32_t map = best_map;
    size_t measured;
    uint64_t cost;
    if (iter < global) {
      dir = 1u+iter % 2u;
      trial_policy = iter / 2u;
      map = (dir == 1 ? UINT32_C(0x55555555) : UINT32_C(0xaaaaaaaa)) & ((UINT32_C(1) << (2 * blocks)) - 1u);
      mask = all;
    } else {
      unsigned k = (iter - global) / 4u, choice = (iter - global) % 4u, old = (map >> (2 * k)) & 3u;
      unsigned old_choice = old ? old + 1u : !p->cfg->lossless && ((mask >> k) & 1u);
      if (choice == old_choice || (p->cfg->lossless && choice == 1))continue;
      dir = choice >= 2 ? choice - 1u : 0u;
      map = (map & ~(UINT32_C(3) << (2 * k))) | ((uint32_t)dir << (2 * k));
      if (choice)mask |= 1u << k;
      else mask &= ~(1u << k);
    }
    if (p->rdpcm == 2 && p->cfg->lossless && dir == 2)continue; /* older FFmpeg ignores explicit vertical in bypass when implicit flag is set */
    p->quant_policy = p->cfg->lossless ? 0 : trial_policy;
    p->ts_mask = p->cfg->lossless ? 0 : mask;
    p->rdpcm_map = map;
    if (bmv)cats_hevc__b_transform(p, x, y, candidate.code, bmv, trial, tnz);
    else total = cats_hevc__cu_transform(p, x, y, trial, tnz, 1, dx, dy, candidate.luma, candidate.chroma_code);
    if (!bmv)candidate.skip = candidate.merge && !total;
    measured = cats_hevc__cu_measure(p, trial, tnz, skip_ctx, &candidate);
    if (p->cabac.b->bad)break;
    cost = cats_hevc__cu_sse(p, x, y) + lambda * measured;
    if ((measured <= limit && (bits > limit || cost < best_cost))||(measured>limit && bits > limit && cost < best_cost)) {
      bits = measured;
      best_cost = cost;
      *mode = candidate;
      best_policy = trial_policy;
      best_mask = mask;
      best_map = map;
      memcpy(coeff, trial, blocks * sizeof(trial[0]));
      memcpy(nz, tnz, blocks * sizeof(tnz[0]));
      cats_hevc__cu_recon(p, x, y, saved, 0);
    }
  }
  p->quant_policy = 0;
  p->ts_mask = 0;
  p->rdpcm_map = 0;
  cats_hevc__cu_recon(p, x, y, saved, 1);
  return p->cabac.b->bad ? SIZE_MAX : bits;
}
static void cats_hevc__b_cu_v1524(cats_hevc__picture *p, unsigned x, unsigned y)
{
  /* Zero and motion-search candidates: L0, L1, Bi(0,0), L0 motion,
   * L1 motion, Bi(m0,0), Bi(0,m1), Bi(m0,m1), intra. */
  static const uint8_t choices[8][3] = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0, 1, 0}, {1, 0, 1}, {2, 1, 0}, {2, 0, 1}, {2, 1, 1}};
  int coeff[12][16], trial[12][16];
  unsigned nz[12], tnz[12], r, l, qpel = p->qpel, skip_ctx = 0;
  size_t pos = (size_t)(y / 8) * (p->cw / 8) + x / 8, blocks = cats_hevc__blocks(p->format);
  size_t limit = cats_hevc__cu_limit_v1536(p), best_bits = SIZE_MAX;
  uint64_t lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16, best_cost = UINT64_MAX;
  uint16_t *recent[3], saved[192];
  cats_hevc__mv mv[2][2], pred[2][2], best_mv[2] = {{0, 0, 0}, {0, 0, 0}};
  cats_hevc__inter_mode best = {0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 0, 0};
  if (x)skip_ctx += p->skip_map[pos - 1];
  if (y)skip_ctx += p->skip_map[pos - p->cw / 8];
  memcpy(recent, p->ref, sizeof(recent));
  if (!lambda)lambda = 1;
  p->qpel = p->b_qpel; /* preserve the original integer B path unless requested */
  for (l = 0; l < 2; l++) {
    cats_hevc__mv zero = {0, 0, l + 1};
    mv[l][0] = zero;
    mv[l][1] = zero;
    if (p->search >= 2 || p->b_qpel) {
      p->wp_list = l;
      memcpy(p->ref, l ? p->alt_ref : recent, sizeof(recent));
      mv[l][1] = cats_hevc__motion_search(p, x, y);
      if (!p->b_qpel) {
        mv[l][1].x *= 4;
        mv[l][1].y *= 4;
      }
      mv[l][1].valid = l + 1;
    }
    cats_hevc__b_predictors(p, x, y, l, pred[l]);
  }
  memcpy(p->ref, recent, sizeof(recent));
  p->qpel = qpel;
  for (r = 0; r < 9; r++) {
    cats_hevc__inter_mode mode = {0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 0, 0};
    cats_hevc__mv v[2] = {{0, 0, 0}, {0, 0, 0}};
    size_t bits;
    uint64_t cost;
    if (r < 8) {
      unsigned dir = choices[r][0];
      if ((choices[r][1] && !mv[0][1].x && !mv[0][1].y) || (choices[r][2] && !mv[1][1].x && !mv[1][1].y))continue;
      mode.code = dir;
      v[0] = mv[0][choices[r][1]];
      v[1] = mv[1][choices[r][2]];
      for (l = 0; l < 2; l++) {
        unsigned m;
        int dx, dy;
        if (dir == 1 - l) {
          v[l].valid = 0;
          continue;
        }
        m = (abs(v[l].x - pred[l][1].x) + abs(v[l].y - pred[l][1].y)) < (abs(v[l].x - pred[l][0].x) + abs(v[l].y - pred[l][0].y));
        dx = v[l].x - pred[l][m].x;
        dy = v[l].y - pred[l][m].y;
        if (l) {
          mode.dx1 = dx;
          mode.dy1 = dy;
          mode.mvp1 = m;
        } else {
          mode.dx = dx;
          mode.dy = dy;
          mode.mvp = m;
        }
      }
      cats_hevc__b_transform(p, x, y, dir, v, trial, tnz);
      bits = cats_hevc__cu_measure(p, trial, tnz, skip_ctx, &mode);
      bits = cats_hevc__quant_refine_v1536(p, x, y, trial, tnz, skip_ctx, &mode, 0, 0, v, bits, limit);
    } else {
      mode.intra = 1;
      bits = cats_hevc__intra_choose(p, x, y, skip_ctx, limit, &mode, trial, tnz);
    }
    if (p->cabac.b->bad)return;
    cost = cats_hevc__cu_sse(p, x, y) + lambda * bits;
    if (r == 0 || (bits <= limit && (best_bits > limit || cost < best_cost))||(bits>limit && best_bits > limit && cost < best_cost)) {
      best = mode;
      best_bits = bits;
      best_cost = cost;
      memcpy(best_mv, v, sizeof(best_mv));
      memcpy(coeff, trial, blocks * sizeof(trial[0]));
      memcpy(nz, tnz, blocks * sizeof(tnz[0]));
      cats_hevc__cu_recon(p, x, y, saved, 0);
    }
  }
  cats_hevc__cu_recon(p, x, y, saved, 1);
  if (best_bits > limit) {
    cats_hevc__pcm_cu(p, x, y, skip_ctx);
    ++p->stats.intra_blocks;
    best_mv[0].valid = best_mv[1].valid = 0;
  } else {
    p->stats.nonzero_coefficients += cats_hevc__cu_bins(&p->cabac, &p->ctx, coeff, nz, p->cfg->lossless, 1, skip_ctx, &best, p->format);
    if (best.intra) {
      ++p->stats.intra_blocks;
#ifdef CATS_HEVC_TEST_INTRA_HIST
      ++p->intra_hist[best.luma];
      if (p->format != CATS_HEVC_400)++p->chroma_hist[best.chroma_code];
#endif
    } else {
      ++p->stats.inter_blocks;
#ifdef CATS_HEVC_WP_CU_TRACE
      if (p->weighted_b && p->wp_active)CATS_HEVC_WP_CU_TRACE(best.code);
#endif
      if ((best_mv[0].valid && (best_mv[0].x || best_mv[0].y)) || (best_mv[1].valid && (best_mv[1].x || best_mv[1].y))) {
        ++p->stats.nonzero_mv_blocks;
#ifdef CATS_HEVC_B_MV_TRACE
        CATS_HEVC_B_MV_TRACE(best.code);
#endif
#ifdef CATS_HEVC_B_QPEL_TRACE
        if ((best_mv[0].valid && (best_mv[0].x % 4 || best_mv[0].y % 4)) ||
            (best_mv[1].valid && (best_mv[1].x % 4 || best_mv[1].y % 4)))
          CATS_HEVC_B_QPEL_TRACE(best.code, best_mv[0].x, best_mv[0].y, best_mv[1].x, best_mv[1].y);
#endif
      }
    }
#ifdef CATS_HEVC_B_TRACE
    CATS_HEVC_B_TRACE(best.intra ? 3u : best.code);
#endif
  }
  if (best_bits <= limit)cats_hevc__db_record(p, pos, best.intra, nz);
  for (l = 0; l < 2; l++)if (p->b_mv[l])cats_hevc__mv_store_v1591(p, p->b_mv[l], pos, best_mv[l]);
  if (p->intra_map)p->intra_map[pos] = (uint8_t)(best_bits <= limit && best.intra ? best.luma : 1);
  p->skip_map[pos] = 0;
  p->stats.lossless_blocks += p->cfg->lossless;
}
static void cats_hevc__cu(cats_hevc__picture *p, unsigned x, unsigned y)
{
  int coeff[12][16];
  unsigned nz[12], skip_ctx = 0, skip = 0, total = 0, same = 0;
  size_t limit = cats_hevc__cu_limit_v1536(p), bits;
  cats_hevc__mv mv = {0, 0, 1}, pred[2] = {{0, 0, 1}, {0, 0, 1}}, merge = {0, 0, 1};
  cats_hevc__inter_mode mode = {1, 0, 0, 0, 0, 0, 1, 1, 4, 0, 0, 0};
  size_t map_pos = (size_t)(y / 8) * (p->cw / 8) + x / 8;
  if (p->compat_pcm) {
    if (p->inter) {
      if (x)skip_ctx += p->skip_map[map_pos - 1];
      if (y)skip_ctx += p->skip_map[map_pos - p->cw / 8];
    }
    cats_hevc__pcm_cu(p, x, y, skip_ctx);
    ++p->stats.intra_blocks;
    if (p->intra_map)p->intra_map[map_pos] = 1;
    if (p->inter) {
      p->skip_map[map_pos] = 0;
      mv.valid = 0;
      if (p->mv_map)cats_hevc__mv_store_v1591(p, p->mv_map, map_pos, mv);
    }
    return;
  }
  if (p->b_slice) {
    cats_hevc__b_cu_v1524(p, x, y);
    return;
  }
  if (p->inter && p->ref_distance == 3) {
    cats_hevc__mixed_cu(p, x, y);
    return;
  }
  if (p->inter) {
    if (x)skip_ctx += p->skip_map[map_pos - 1];
    if (y)skip_ctx += p->skip_map[map_pos - p->cw / 8];
    same = !(p->weighted_p && p->wp_active) && (unsigned)cats_hevc__same_cu(p, x, y);
    if (p->search || p->tmvp) {
      cats_hevc__motion_candidates(p, x, y, pred, &merge);
      if (!same && p->search)mv = cats_hevc__motion_search(p, x, y);
      mode.merge = (unsigned)cats_hevc__mv_equal(mv, merge);
      if (!mode.merge) {
        unsigned d0 = (unsigned)(abs(mv.x - pred[0].x) + abs(mv.y - pred[0].y));
        unsigned d1 = (unsigned)(abs(mv.x - pred[1].x) + abs(mv.y - pred[1].y));
        mode.mvp = d1 < d0;
        mode.dx = (p->qpel ? 1 : 4) * (mv.x - pred[mode.mvp].x);
        mode.dy = (p->qpel ? 1 : 4) * (mv.y - pred[mode.mvp].y);
      }
    }
    if (same) {
      /* A repeated source CU must reuse its previous reconstruction.
       * It is already in rec; zero-residual explicit mode if needed. */
      memset(nz, 0, sizeof(nz));
      mode.skip = mode.merge;
      (void)cats_hevc__cu_bins(&p->cabac, &p->ctx, NULL, nz, p->cfg->lossless, 1, skip_ctx, &mode, p->format);
      cats_hevc__db_record(p, map_pos, 0, NULL);
      if (p->intra_map)p->intra_map[map_pos] = 1;
      p->skip_map[map_pos] = (uint8_t)mode.skip;
      if (p->mv_map)cats_hevc__mv_store_v1591(p, p->mv_map, map_pos, mv);
      if (mode.skip)++p->stats.skip_blocks;
      else ++p->stats.inter_blocks;
      p->stats.lossless_blocks += p->cfg->lossless;
      return;
    }
  }
  if (!p->inter && p->intra_search)bits = cats_hevc__intra_choose(p, x, y, skip_ctx, limit, &mode, coeff, nz);
  else {
    total = cats_hevc__cu_transform(p, x, y, coeff, nz, (int)p->inter, mv.x, mv.y, 1, 4);
    skip = p->inter && mode.merge && !total;
    mode.skip = skip;
    bits = cats_hevc__cu_measure(p, coeff, nz, skip_ctx, &mode);
    bits = cats_hevc__quant_refine_v1536(p, x, y, coeff, nz, skip_ctx, &mode, mv.x, mv.y, NULL, bits, limit);
    skip = mode.skip;
  }
  if (p->cabac.b->bad)return;
  /* On P frames compare actual trial CABAC read bits and squared error.
   * The encoder may use a spatial intra CU if a scene change, occlusion,
   * or poorly predicted texture makes temporal coding less efficient.
   * The original temporal reconstruction is retained if it wins. */
  if (p->inter) {
    int intra_coeff[12][16];
    unsigned intra_nz[12];
    uint16_t saved[192];
    cats_hevc__inter_mode intra_mode = {0, 0, 0, 0, 0, 1, 1, 1, 4, 0, 0, 0};
    uint64_t lambda = (UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8)));
    uint64_t inter_cost, intra_cost;
    size_t intra_bits;
    lambda = (lambda + 8) / 16;
    if (!lambda)lambda = 1;
    inter_cost = cats_hevc__cu_sse(p, x, y) + lambda * bits;
    cats_hevc__cu_recon(p, x, y, saved, 0);
    if (p->intra_search)intra_bits = cats_hevc__intra_choose(p, x, y, skip_ctx, limit, &intra_mode, intra_coeff, intra_nz);
    else {
      (void)cats_hevc__cu_transform(p, x, y, intra_coeff, intra_nz, 0, 0, 0, 1, 4);
      intra_bits = cats_hevc__cu_measure(p, intra_coeff, intra_nz, skip_ctx, &intra_mode);
      intra_bits = cats_hevc__quant_refine_v1536(p, x, y, intra_coeff, intra_nz, skip_ctx, &intra_mode, 0, 0, NULL, intra_bits, limit);
    }
    if (p->cabac.b->bad)return;
    intra_cost = cats_hevc__cu_sse(p, x, y) + lambda * intra_bits;
    if (intra_bits <= limit && (bits > limit || intra_cost < inter_cost)) {
      size_t blocks = cats_hevc__blocks(p->format);
      memcpy(coeff, intra_coeff, blocks * sizeof(coeff[0]));
      memcpy(nz, intra_nz, blocks * sizeof(nz[0]));
      mode = intra_mode;
      bits = intra_bits;
      skip = 0;
      mv.valid = 0;
    } else cats_hevc__cu_recon(p, x, y, saved, 1);
  }
  /* 16 CUs per CTU, with room for split flags and termination. */
  if (bits > limit) {
    cats_hevc__pcm_cu(p, x, y, skip_ctx);
    ++p->stats.intra_blocks;
    skip = 0;
    mv.valid = 0;
  } else {
    p->stats.nonzero_coefficients += cats_hevc__cu_bins(&p->cabac, &p->ctx,
                                     coeff, nz, p->cfg->lossless, p->inter, skip_ctx, &mode, p->format);
    if (!p->inter || mode.intra) {
      ++p->stats.intra_blocks;
#ifdef CATS_HEVC_TEST_INTRA_HIST
      ++p->intra_hist[mode.luma];
      if (p->format != CATS_HEVC_400)++p->chroma_hist[mode.chroma_code];
#endif
    } else if (skip)++p->stats.skip_blocks;
    else ++p->stats.inter_blocks;
#ifdef CATS_HEVC_WP_P_CU_TRACE
    if (p->inter && !mode.intra && p->weighted_p && p->wp_active)CATS_HEVC_WP_P_CU_TRACE(skip, mv.x, mv.y);
#endif
  }
  if (bits <= limit)cats_hevc__db_record(p, map_pos, !p->inter || mode.intra, nz);
  if (p->intra_map)p->intra_map[map_pos] = (uint8_t)(bits <= limit && (!p->inter || mode.intra) ? mode.luma : 1);
  if (p->inter) {
    p->skip_map[map_pos] = (uint8_t)skip;
    if (p->mv_map)cats_hevc__mv_store_v1591(p, p->mv_map, map_pos, mv);
    if (mv.valid && (mv.x || mv.y))++p->stats.nonzero_mv_blocks;
  }
  p->stats.lossless_blocks += p->cfg->lossless;
}

/* v1573: actual 16/32 square inter CU geometry. Use a full-region
 * zero-residual predictor when all source samples are reproduced exactly,
 * or when the legacy unchanged-source shortcut would reuse the same
 * reconstructed samples. Otherwise test a TU4 residual tree against
 * the recursively split alternative. No larger TU syntax is required.
 * Prediction is generated in bounded 4x4 tiles using the existing native
 * interpolation; candidate vectors are expressed in the existing map units. */
static uint64_t cats_hevc__large_predict_v1573(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n,
    cats_hevc__mv mv, unsigned commit)
{
  unsigned k, bx, by, i, j;
  uint64_t sse = 0;
  int dx = mv.x * (p->qpel ? 1 : 4), dy = mv.y * (p->qpel ? 1 : 4);
  for (k = 0; k < cats_hevc__planes(p->format); k++) {
    unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
    unsigned stride = p->cw >> sx, w = p->cfg->width >> sx;
    unsigned px = x >> sx, py = y >> sy;
    for (by = 0; by < (n >> sy); by += 4)for (bx = 0; bx < (n>>sx); bx += 4) {
        int pred[16];
        cats_hevc__qpel_predict(p->ref[k], stride, p->ch >> sy, px + bx, py + by, 4, k != 0, p->depth,
                                dx * (k && !sx ? 2 : 1), dy * (k && !sy ? 2 : 1), pred);
        for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
            unsigned xx = px + bx + i, yy = py + by + j;
            if (commit)p->rec[k][(size_t)yy * stride + xx] = (uint16_t)pred[j * 4 + i];
            else {
              int d = (int)cats_hevc__sample(p->src[k], (size_t)yy * w + xx, p->depth) - pred[j * 4 + i];
              sse += (uint64_t)(d * d);
            }
          }
      }
  }
  return sse;
}
static void cats_hevc__large_candidates_v1573(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n,
    cats_hevc__mv pred[2], cats_hevc__mv *merge)
{
  cats_hevc__mv zero = {0, 0, 1};
  int cx = (int)x, cy = (int)y, s = (int)n;
  *merge = pred[0] = pred[1] = zero;
  if (p->mv_map) {
    cats_hevc__mv a0 = cats_hevc__mv_at(p, cx - 1, cy + s), a1 = cats_hevc__mv_at(p, cx - 1, cy + s - 1);
    cats_hevc__mv b0 = cats_hevc__mv_at(p, cx + s, cy - 1), b1 = cats_hevc__mv_at(p, cx + s - 1, cy - 1), b2 = cats_hevc__mv_at(p, cx - 1, cy - 1);
    cats_hevc__mv a = a0.valid ? a0 : a1, b = b0.valid ? b0 : b1.valid ? b1 : b2;
    *merge = a1.valid ? a1 : b1.valid ? b1 : b0.valid ? b0 : a0.valid ? a0 : b2.valid ? b2 : zero;
    pred[0] = a.valid ? a : b.valid ? b : zero;
    pred[1] = (a.valid && b.valid && !cats_hevc__mv_equal(a, b)) ? b : zero;
    if (p->tmvp) {
      cats_hevc__mv t = cats_hevc__tmvp_v1580(p, x, y, n);
      if (t.valid) {
        if (!a.valid && !b.valid) {
          *merge = t;
          pred[0] = t;
        } else if (!a.valid || !b.valid || cats_hevc__mv_equal(a, b))pred[1] = t;
      }
    }
  }
}
static int cats_hevc__large_select_v1573(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n,
    cats_hevc__inter_mode *mode, cats_hevc__mv *winner)
{
  cats_hevc__mv cand[9], pred[2], merge, zero = {0, 0, 1};
  unsigned i, j, count = 0, same = 1, found = 0;
  uint64_t best = UINT64_MAX;
  /* Simple single-reference P pictures only. Other slice modes retain
   * their existing CU8 implementation, including B and weighted refs. */
  if (!p->large_depth || (p->large_disable && n >= p->large_disable) || !p->inter || p->b_slice || p->low_delay_b || p->ref_distance || p->weighted_p || p->compat_pcm ||
      x + n > p->cfg->width || y + n > p->cfg->height)return 0;
  cats_hevc__large_candidates_v1573(p, x, y, n, pred, &merge);
  for (j = 0; j < n && same; j += 8)for (i = 0; i < n && same; i += 8)same = (unsigned)cats_hevc__same_cu(p, x + i, y + j);
  if (same) {
    *winner = zero;
    found = 1;
  } else {
    cand[count++] = merge;
    cand[count++] = zero;
    cand[count++] = pred[0];
    cand[count++] = pred[1];
    for (i = 0; i < count; i++) {
      uint64_t err;
      for (j = 0; j < i; j++)if (cats_hevc__mv_equal(cand[i], cand[j]))break;
      if (j != i)continue;
      err = cats_hevc__large_predict_v1573(p, x, y, n, cand[i], 0);
      if (err < best) {
        best = err;
        *winner = cand[i];
      }
      if (!err) {
        found = 1;
        break;
      }
    }
    if (!found && p->search) {
      unsigned old = count;
      cand[count++] = cats_hevc__motion_search(p, x, y);
      cand[count++] = cats_hevc__motion_search(p, x + n - 8, y);
      cand[count++] = cats_hevc__motion_search(p, x, y + n - 8);
      cand[count++] = cats_hevc__motion_search(p, x + n - 8, y + n - 8);
      cand[count++] = cats_hevc__motion_search(p, x + n / 2 - 4, y + n / 2 - 4);
      for (i = old; i < count; i++) {
        uint64_t err;
        for (j = 0; j < i; j++)if (cats_hevc__mv_equal(cand[i], cand[j]))break;
        if (j != i)continue;
        err = cats_hevc__large_predict_v1573(p, x, y, n, cand[i], 0);
        if (err < best) {
          best = err;
          *winner = cand[i];
        }
        if (!err) {
          found = 1;
          break;
        }
      }
    }
  }
  memset(mode, 0, sizeof(*mode));
  mode->skip = mode->merge = (unsigned)cats_hevc__mv_equal(*winner, merge);
  if (!mode->skip) {
    unsigned d0 = (unsigned)(abs(winner->x - pred[0].x) + abs(winner->y - pred[0].y));
    unsigned d1 = (unsigned)(abs(winner->x - pred[1].x) + abs(winner->y - pred[1].y));
    mode->mvp = d1 < d0;
    mode->dx = (p->qpel ? 1 : 4) * (winner->x - pred[mode->mvp].x);
    mode->dy = (p->qpel ? 1 : 4) * (winner->y - pred[mode->mvp].y);
  }
  return found ? 1 : 2;
}
static void cats_hevc__large_commit_v1573(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n,
    const cats_hevc__inter_mode *mode, cats_hevc__mv mv)
{
  unsigned i, j, skip_ctx = 0, nz[12] = {0}, stride = p->cw / 8, depth = cats_hevc__cu_depth_v1574(p, n);
  size_t pos = (size_t)(y / 8) * stride + x / 8;
  if (x)skip_ctx += p->skip_map[pos - 1];
  if (y)skip_ctx += p->skip_map[pos - stride];
  /* Inter 2Nx2N and merge/skip syntax has the same bins at each CU size
   * when root CBF=0; no min-CU intra partition flag is involved. */
  (void)cats_hevc__cu_bins(&p->cabac, &p->ctx, NULL, nz, p->cfg->lossless, 1, skip_ctx, mode, p->format);
  (void)cats_hevc__large_predict_v1573(p, x, y, n, mv, 1);
  for (j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++) {
      size_t at = pos + (size_t)j * stride + i;
      p->large_depth[at] = (uint8_t)depth;
      p->skip_map[at] = (uint8_t)mode->skip;
      if (p->mv_map)cats_hevc__mv_store_v1591(p, p->mv_map, at, mv);
      if (p->intra_map)p->intra_map[at] = 1;
      cats_hevc__db_record(p, at, 0, NULL);
    }
#ifdef CATS_HEVC_CTU64_TRACE_V1574
  if (!p->large_disable && n == 64)CATS_HEVC_CTU64_TRACE_V1574(mode->skip, mv.x, mv.y);
#endif
  if (mode->skip)++p->stats.skip_blocks;
  else ++p->stats.inter_blocks;
  if (mv.x || mv.y)++p->stats.nonzero_mv_blocks;
  p->stats.lossless_blocks += p->cfg->lossless;
  if (p->cu_rd)p->ctu_left -= (n / 8) * (n / 8);
#ifdef CATS_HEVC_LARGE_CU_TRACE_V1573
  if (!p->large_disable && n > 8 && n < 64)CATS_HEVC_LARGE_CU_TRACE_V1573(n, mode->skip, mv.x, mv.y);
#endif
}

/* v1573: larger inter CUs may have nonzero residuals. The SPS still
 * signals maximum transform size 4x4, so every intermediate TU split is
 * inferred. Chroma coded-block flags follow transform depth, with the
 * subsampled chroma residual emitted at the final 4x4 luma child of CU8. */
typedef struct {
  int coeff[64][12][16];
  unsigned nz[64][12];
  int coeff8[64][3][64];
  unsigned nz8[64][3];
  uint8_t use8[64];
  int coeffbig[3][4096];
  unsigned nzbig[64][5];
  uint8_t big[64], covered[64];
} cats_hevc__large_residual_v1573;
static inline uint8_t *cats_hevc__large_cbfc_v1573(cats_hevc__ctx *s, unsigned depth)
{
  return depth == 0 ? &s->cbfc : depth == 1 ? &s->cbfc_child : &s->cbfc_deep[depth - 2];
}
static unsigned cats_hevc__tu_offset_v1575(unsigned x, unsigned y)
{
  unsigned i, v = 0;
  x /= 8;
  y /= 8;
  for (i = 0; i < 3; i++)v |= ((x >> i) & 1u) << (2 * i), v |= ((y >> i) & 1u) << (2 * i + 1);
  return 64 * v;
}
static size_t cats_hevc__large_tu_bins_v1573(cats_hevc__cabac *c, cats_hevc__ctx *s,
    cats_hevc__large_residual_v1573 *a, unsigned root, unsigned x, unsigned y, unsigned n, unsigned dep,
    unsigned format, unsigned lossless, unsigned parent_cb, unsigned parent_cr)
{
  unsigned i, j, k, cb = 0, cr = 0, cb0 = 0, cb1 = 0, cr0 = 0, cr1 = 0, blocks = cats_hevc__blocks(format), mid = 4 + (blocks - 4) / 2;
  size_t count = 0;
  uint8_t *ctx = cats_hevc__large_cbfc_v1573(s, dep);
  if (n > 8) {
    unsigned pos = (y / 8) * (root / 8) + x / 8;
    if (s->tu8 == 3 && n <= 32) {
      unsigned big = a->big[pos] == n;
      cats_hevc__bin(c, n == 16 ? &s->split_tu16 : &s->split_tu32, !big);
      if (big) {
        unsigned l = a->nzbig[pos][0], cs = (format == CATS_HEVC_420 || format == CATS_HEVC_422) ? n / 2 : n, off = cats_hevc__tu_offset_v1575(x, y);
        cb = format == CATS_HEVC_400 ? 0 : a->nzbig[pos][1];
        cr = format == CATS_HEVC_400 ? 0 : a->nzbig[pos][2];
        cb1 = format == CATS_HEVC_422 ? a->nzbig[pos][3] : 0;
        cr1 = format == CATS_HEVC_422 ? a->nzbig[pos][4] : 0;
        if (format != CATS_HEVC_400) {
          if (parent_cb) {
            cats_hevc__bin(c, ctx, cb != 0);
            if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, cb1 != 0);
          }
          if (parent_cr) {
            cats_hevc__bin(c, ctx, cr != 0);
            if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, cr1 != 0);
          }
        }
        if (dep || cb || cr || cb1 || cr1)cats_hevc__bin(c, dep ? &s->cbfy : &s->cbfy_root, l != 0);
        if (l)count += cats_hevc__residual_big_v1575(c, &s->residual, a->coeffbig[0] + off, 0, n);
        if (cb)count += cats_hevc__residual_big_v1575(c, &s->residual, a->coeffbig[1] + off, 1, cs);
        if (cb1)count += cats_hevc__residual_big_v1575(c, &s->residual, a->coeffbig[1] + off + cs * cs, 1, cs);
        if (cr)count += cats_hevc__residual_big_v1575(c, &s->residual, a->coeffbig[2] + off, 1, cs);
        if (cr1)count += cats_hevc__residual_big_v1575(c, &s->residual, a->coeffbig[2] + off + cs * cs, 1, cs);
        return count;
      }
    }
    if (format != CATS_HEVC_400) {
      for (j = y; j < y + n; j += 8)for (i = x; i < x + n; i += 8) {
          unsigned pos = (j / 8) * (root / 8) + i / 8;
          for (k = 4; k < mid; k++)cb |= a->nz[pos][k];
          for (k = mid; k < blocks; k++)cr |= a->nz[pos][k];
        }
      if (!dep || parent_cb)cats_hevc__bin(c, ctx, cb != 0);
      if (!dep || parent_cr)cats_hevc__bin(c, ctx, cr != 0);
    }
    for (j = 0; j < 2; j++)for (i = 0; i < 2; i++)count += cats_hevc__large_tu_bins_v1573(c, s, a, root, x + i * n / 2, y + j * n / 2, n / 2, dep + 1, format, lossless, cb != 0, cr != 0);
    return count;
  }
  {
    unsigned pos = (y / 8) * (root / 8) + x / 8,*nz = a->nz[pos];
    int (*coeff)[16] = a->coeff[pos];
    if (s->tu8)cats_hevc__bin(c, &s->split_tu8, !a->use8[pos]);
    if (s->tu8 && a->use8[pos]) {
      unsigned l = a->nz8[pos][0];
      if (format == CATS_HEVC_444) {
        cb = a->nz8[pos][1];
        cr = a->nz8[pos][2];
        if (parent_cb)cats_hevc__bin(c, ctx, cb != 0);
        if (parent_cr)cats_hevc__bin(c, ctx, cr != 0);
      } else if (format != CATS_HEVC_400) {
        cb = nz[4];
        cr = nz[mid];
        if (parent_cb) {
          cats_hevc__bin(c, ctx, cb != 0);
          if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[5] != 0);
        }
        if (parent_cr) {
          cats_hevc__bin(c, ctx, cr != 0);
          if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[7] != 0);
        }
      }
      if (dep || cb || cr || (format == CATS_HEVC_422 && (nz[5] || nz[7])))
        cats_hevc__bin(c, dep ? &s->cbfy : &s->cbfy_root, l != 0);
      if (l)count += cats_hevc__residual8_v1575(c, &s->residual, a->coeff8[pos][0], 0);
      if (format == CATS_HEVC_444) {
        if (cb)count += cats_hevc__residual8_v1575(c, &s->residual, a->coeff8[pos][1], 1);
        if (cr)count += cats_hevc__residual8_v1575(c, &s->residual, a->coeff8[pos][2], 1);
      } else for (k = 4; k < blocks; k++)if (nz[k])count += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 1, 0, 1);
      return count;
    }
    if (format == CATS_HEVC_444) {
      for (k = 0; k < 4; k++) {
        cb |= nz[4 + k];
        cr |= nz[8 + k];
      }
      if (parent_cb)cats_hevc__bin(c, ctx, cb != 0);
      if (parent_cr)cats_hevc__bin(c, ctx, cr != 0);
      for (k = 0; k < 4; k++) {
        if (cb)cats_hevc__bin(c, cats_hevc__large_cbfc_v1573(s, dep + 1), nz[4 + k] != 0);
        if (cr)cats_hevc__bin(c, cats_hevc__large_cbfc_v1573(s, dep + 1), nz[8 + k] != 0);
        cats_hevc__bin(c, &s->cbfy, nz[k] != 0);
        if (nz[k])count += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 0, 0, 1);
        if (nz[4 + k])count += cats_hevc__tu_residual_v1537(c, s, coeff[4 + k], nz[4 + k], lossless, 1, 0, 1);
        if (nz[8 + k])count += cats_hevc__tu_residual_v1537(c, s, coeff[8 + k], nz[8 + k], lossless, 1, 0, 1);
      }
      return count;
    }
    if (format != CATS_HEVC_400) {
      cb0 = nz[4] != 0;
      cr0 = nz[mid] != 0;
      if (format == CATS_HEVC_422) {
        cb1 = nz[5] != 0;
        cr1 = nz[7] != 0;
      }
      if (parent_cb) {
        cats_hevc__bin(c, ctx, cb0);
        if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, cb1);
      }
      if (parent_cr) {
        cats_hevc__bin(c, ctx, cr0);
        if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, cr1);
      }
    }
    for (k = 0; k < 4; k++) {
      cats_hevc__bin(c, &s->cbfy, nz[k] != 0);
      if (nz[k])count += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 0, 0, 1);
    }
    for (k = 4; k < blocks; k++)if (nz[k])count += cats_hevc__tu_residual_v1537(c, s, coeff[k], nz[k], lossless, 1, 0, 1);
  }
  return count;
}
static size_t cats_hevc__large_bins_v1573(cats_hevc__cabac *c, cats_hevc__ctx *s,
    cats_hevc__large_residual_v1573 *a, unsigned n, unsigned lossless, unsigned skip_ctx, const cats_hevc__inter_mode *mode, unsigned format, unsigned total)
{
  cats_hevc__bin(c, &s->bypass, lossless);
  cats_hevc__bin(c, &s->skip[skip_ctx], mode->skip);
  if (mode->skip) {
    cats_hevc__merge_idx_v1579(c, s, mode->mvp1);
    return 0;
  }
  cats_hevc__bin(c, &s->pred_mode, 0);
  cats_hevc__bin(c, &s->part, 1);
  cats_hevc__bin(c, &s->merge, mode->merge);
  if (mode->merge)cats_hevc__merge_idx_v1579(c, s, mode->mvp1);
  if (!mode->merge) {
    cats_hevc__mvd(c, s, mode->dx, mode->dy);
    cats_hevc__bin(c, &s->mvp, mode->mvp);
    cats_hevc__bin(c, &s->root_cbf, total != 0);
    if (!total)return 0;
  }
  return cats_hevc__large_tu_bins_v1573(c, s, a, n, 0, 0, n, 0, format, lossless, 1, 1);
}
/* Compare full 8x8 transforms against four 4x4 transforms for each cell.
 * A deterministic coefficient cost is a local prefilter; the complete CU
 * is subsequently compared with the recursively split CU by actual CABAC. */
static unsigned cats_hevc__large_cell8_v1575(cats_hevc__picture *p, unsigned x, unsigned y,
    int dx, int dy, cats_hevc__large_residual_v1573 *a, unsigned pos)
{
  unsigned plane, k, j, i, nplanes = p->format == CATS_HEVC_444 ? 3u : 1u, oldnz = 0, newnz = 0;
  uint16_t original[192];
  uint64_t oldcost = 0, newcost = 0, lambda;
  cats_hevc__cu_recon(p, x, y, original, 0);
  lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  if (!lambda)lambda = 1;
  for (plane = 0; plane < nplanes; plane++) {
    unsigned w = p->cfg->width, h = p->cfg->height, stride = p->cw;
    int pred[64], r[64], rec[64], qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
    cats_hevc__qpel_predict(p->ref[plane], stride, p->ch, x, y, 8, plane != 0, p->depth, dx * (plane ? 2 : 1), dy * (plane ? 2 : 1), pred);
    for (j = 0; j < 8; j++)for (i = 0; i < 8; i++)r[8 * j + i] = (int)cats_hevc__sample(p->src[plane], (size_t)(y + j) * w + x + i, p->depth) - pred[8 * j + i];
    (void)h;
    a->nz8[pos][plane] = cats_hevc__quant8_v1575(r, a->coeff8[pos][plane], rec, qp, plane ? 2u : 0u, p->depth);
    newnz += a->nz8[pos][plane];
    for (j = 0; j < 8; j++)for (i = 0; i < 8; i++) {
        int orig = pred[8 * j + i] + r[8 * j + i], v = cats_hevc__clip_sample(pred[8 * j + i] + rec[8 * j + i], p->depth);
        int e = orig - original[64 * plane + 8 * j + i], f = orig - v;
        oldcost += (uint64_t)(e * e);
        newcost += (uint64_t)(f * f);
        p->rec[plane][(size_t)(y + j)*stride + x + i] = (uint16_t)v;
      }
    for (k = 0; k < 4; k++)oldnz += a->nz[pos][4 * plane + k];
  }
  /* Estimate the rate by actually coding each transformed residual against a
   * copy of the current slice CABAC state, rather than by nonzero count. */
  {
    cats_hevc__cabac c = p->cabac;
    cats_hevc__ctx ctx = p->ctx;
    p->trial.n = 0;
    p->trial.used = 0;
    c.b = &p->trial;
    for (plane = 0; plane < nplanes; plane++)for (k = 0; k < 4; k++)if (a->nz[pos][4 * plane + k])
          cats_hevc__tu_residual_v1537(&c, &ctx, a->coeff[pos][4 * plane + k], a->nz[pos][4 * plane + k], 0, plane != 0, 0, 1);
    oldcost += lambda * (c.read_bits - p->cabac.read_bits + 4 * nplanes);
    c = p->cabac;
    ctx = p->ctx;
    p->trial.n = 0;
    p->trial.used = 0;
    c.b = &p->trial;
    for (plane = 0; plane < nplanes; plane++)if (a->nz8[pos][plane])
        cats_hevc__residual8_v1575(&c, &ctx.residual, a->coeff8[pos][plane], plane != 0);
    newcost += lambda * (c.read_bits - p->cabac.read_bits + nplanes);
  }
  if (p->trial.bad) {
    p->cabac.b->bad = 1;
    cats_hevc__cu_recon(p, x, y, original, 1);
    return oldnz;
  }
  if (newcost >= oldcost) {
    cats_hevc__cu_recon(p, x, y, original, 1);
    return oldnz;
  }
  a->use8[pos] = 1;
  /* Parent CBF and deblock metadata need the spatial luma CBF for each 4x4. */
  for (plane = 0; plane < nplanes; plane++)for (k = 0; k < 4; k++)a->nz[pos][4 * plane + k] = a->nz8[pos][plane] != 0;
  return newnz;
}
/* Try an unsplit 16/32 TU against the existing mixed 4/8/16 subtree.
 * Subsampled chroma has half-width transforms; 4:2:2 has two vertically
 * adjacent chroma transforms. Track internal edges for deblocking. */
static void cats_hevc__large_tu_try_big_v1575(cats_hevc__picture *p, unsigned x, unsigned y, unsigned root, unsigned ox, unsigned oy, unsigned n,
    int dx, int dy, cats_hevc__large_residual_v1573 *a)
{
  unsigned pos = (oy / 8) * (root / 8) + ox / 8, off = cats_hevc__tu_offset_v1575(ox, oy), i, j, k, plane, nz[5] = {0}, oldnzbig[5], dep = 0, t = root;
  unsigned oldnz[16][12], ncell = 0;
  uint8_t oldbig = a->big[pos];
  int coeff[3][1024], oldcoeff[3][1024];
  uint16_t saved[16][192];
  uint64_t oldcost = 0, newcost = 0, lambda;
  cats_hevc__ctx ctx = p->ctx;
  cats_hevc__cabac cabac = p->cabac;
  memcpy(oldnzbig, a->nzbig[pos], sizeof(oldnzbig));
  for (; t > n; t /= 2)++dep;
  for (j = 0; j < n; j += 8)for (i = 0; i < n; i += 8) {
      unsigned at = ((oy + j) / 8) * (root / 8) + (ox + i) / 8;
      cats_hevc__cu_recon(p, x + ox + i, y + oy + j, saved[ncell], 0);
      oldcost += cats_hevc__cu_sse(p, x + ox + i, y + oy + j);
      memcpy(oldnz[ncell++], a->nz[at], sizeof(a->nz[at]));
    }
  lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  if (!lambda)lambda = 1;
  p->trial.n = 0;
  p->trial.used = 0;
  cabac.b = &p->trial;
  cats_hevc__large_tu_bins_v1573(&cabac, &ctx, a, root, ox, oy, n, dep, p->format, 0, 1, 1);
  oldcost += lambda * (cabac.read_bits - p->cabac.read_bits);
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420, sz = n >> sx, px = (x + ox) >> sx, py0 = (y + oy) >> sy, stride = p->cw >> sx, w = p->cfg->width >> sx;
    unsigned part, parts = (plane && p->format == CATS_HEVC_422) ? 2u : 1u;
    int pred[1024], res[1024], rec[1024], qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
    memcpy(oldcoeff[plane], a->coeffbig[plane] + off, n * n * sizeof(int));
    for (part = 0; part < parts; part++) {
      unsigned py = py0 + part * sz;
      for (j = 0; j < sz; j += 8)for (i = 0; i < sz; i += 8) {
          int block[64];
          unsigned u, v;
          cats_hevc__qpel_predict(p->ref[plane], stride, p->ch >> sy, px + i, py + j, 8, plane != 0, p->depth, dx * (plane && !sx ? 2 : 1), dy * (plane && !sy ? 2 : 1), block);
          for (v = 0; v < 8; v++)for (u = 0; u < 8; u++)pred[(j + v) * sz + i + u] = block[v * 8 + u];
        }
      for (j = 0; j < sz; j++)for (i = 0; i < sz; i++)res[j * sz + i] = (int)cats_hevc__sample(p->src[plane], (size_t)(py + j) * w + px + i, p->depth) - pred[j * sz + i];
      nz[plane + 2 * part] = cats_hevc__quant_big_v1575(res, coeff[plane] + part * sz * sz, rec, qp, plane ? (sy ? 1u : 2u) : 0u, p->depth, sz);
      for (j = 0; j < sz; j++)for (i = 0; i < sz; i++)p->rec[plane][(size_t)(py + j) * stride + px + i] = cats_hevc__clip_sample(pred[j * sz + i] + rec[j * sz + i], p->depth);
    }
    memcpy(a->coeffbig[plane] + off, coeff[plane], parts * sz * sz * sizeof(int));
  }
  a->big[pos] = (uint8_t)n;
  memcpy(a->nzbig[pos], nz, sizeof(nz));
  for (j = 0; j < n; j += 8)for (i = 0; i < n; i += 8) {
      unsigned at = ((oy + j) / 8) * (root / 8) + (ox + i) / 8;
      newcost += cats_hevc__cu_sse(p, x + ox + i, y + oy + j);
      for (k = 0; k < 4; k++)a->nz[at][k] = nz[0] != 0;
      if (p->format == CATS_HEVC_420) {
        a->nz[at][4] = nz[1] != 0;
        a->nz[at][5] = nz[2] != 0;
      }
      if (p->format == CATS_HEVC_422) {
        a->nz[at][4] = nz[1] != 0;
        a->nz[at][5] = nz[3] != 0;
        a->nz[at][6] = nz[2] != 0;
        a->nz[at][7] = nz[4] != 0;
      }
      if (p->format == CATS_HEVC_444)for (k = 0; k < 4; k++) {
          a->nz[at][4 + k] = nz[1] != 0;
          a->nz[at][8 + k] = nz[2] != 0;
        }
    }
  ctx = p->ctx;
  cabac = p->cabac;
  p->trial.n = 0;
  p->trial.used = 0;
  cabac.b = &p->trial;
  cats_hevc__large_tu_bins_v1573(&cabac, &ctx, a, root, ox, oy, n, dep, p->format, 0, 1, 1);
  newcost += lambda * (cabac.read_bits - p->cabac.read_bits);
  if (p->trial.bad)p->cabac.b->bad = 1;
  if (p->trial.bad || newcost >= oldcost) {
    a->big[pos] = oldbig;
    memcpy(a->nzbig[pos], oldnzbig, sizeof(oldnzbig));
    for (plane = 0; plane < cats_hevc__planes(p->format); plane++)
      memcpy(a->coeffbig[plane] + off, oldcoeff[plane], n * n * sizeof(int));
    for (ncell = 0, j = 0; j < n; j += 8)for (i = 0; i < n; i += 8) {
        unsigned at = ((oy + j) / 8) * (root / 8) + (ox + i) / 8;
        cats_hevc__cu_recon(p, x + ox + i, y + oy + j, saved[ncell], 1);
        memcpy(a->nz[at], oldnz[ncell++], sizeof(a->nz[at]));
      }
  } else {
    for (j = 0; j < n; j += 8)for (i = 0; i < n; i += 8) {
        unsigned at = ((oy + j) / 8) * (root / 8) + (ox + i) / 8;
        a->covered[at] = (uint8_t)(1u | (i ? 2u : 0u) | (j ? 4u : 0u));
        if (at != pos)a->big[at] = 0;
      }
  }
}
static unsigned cats_hevc__large_coeff_v1573(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n,
    cats_hevc__mv mv, cats_hevc__large_residual_v1573 *a)
{
  unsigned i, j, k, bx, by, total = 0;
  int dx = mv.x * (p->qpel ? 1 : 4), dy = mv.y * (p->qpel ? 1 : 4);
  memset(a->big, 0, sizeof(a->big));
  memset(a->covered, 0, sizeof(a->covered));
  for (j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++) {
      unsigned pos = j * (n / 8) + i, block = 0, celltotal = 0;
      a->use8[pos] = 0;
      for (k = 0; k < cats_hevc__planes(p->format); k++) {
        unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
        unsigned stride = p->cw >> sx, w = p->cfg->width >> sx, h = p->cfg->height >> sy;
        int qp = (int)p->cfg->qp + (k ? p->pps_chroma[k - 1] + p->slice_chroma[k - 1] : 0);
        for (by = 0; by < (8u >> sy); by += 4)for (bx = 0; bx < (8u>>sx); bx += 4) {
            unsigned px = ((x + i * 8) >> sx) + bx, py = ((y + j * 8) >> sy) + by;
            int pred[16];
            cats_hevc__qpel_predict(p->ref[k], stride, p->ch >> sy, px, py, 4, k != 0, p->depth,
                                    dx * (k && !sx ? 2 : 1), dy * (k && !sy ? 2 : 1), pred);
            a->nz[pos][block] = cats_hevc__block(p->src[k], w, h, p->rec[k], stride, px, py, qp,
                                                 k ? (p->format ? 2 : 1) : 0, (int)p->cfg->lossless, a->coeff[pos][block], p->depth, 1, p->ref[k], 0, 0, pred, 0);
            celltotal += a->nz[pos][block++];
          }
      }
      if (p->tu8) {
        unsigned old = 0, nb = p->format == CATS_HEVC_444 ? 12u : 4u;
        for (k = 0; k < nb; k++)old += a->nz[pos][k];
        celltotal = celltotal - old + cats_hevc__large_cell8_v1575(p, x + i * 8, y + j * 8, dx, dy, a, pos);
      }
      total += celltotal;
    }
  if (p->tu8 == 3 && n >= 16) {
    unsigned sz, cell;
    /* Initialize the backing store so trial rollback never reads indeterminate data. */
    memset(a->coeffbig, 0, sizeof(a->coeffbig));
    memset(a->nzbig, 0, sizeof(a->nzbig));
    for (sz = 16; sz <= 32 && sz <= n; sz *= 2)for (j = 0; j < n; j += sz)for (i = 0; i < n; i += sz)
          cats_hevc__large_tu_try_big_v1575(p, x, y, n, i, j, sz, dx, dy, a);
    total = 0;
    for (cell = 0; cell < (n / 8) * (n / 8); cell++) {
      if (a->big[cell]) {
        for (k = 0; k < 5; k++)total += a->nzbig[cell][k];
      } else if (!a->covered[cell]) {
        if (a->use8[cell]) {
          for (k = 0; k < (p->format == CATS_HEVC_444 ? 3u : 1u); k++)total += a->nz8[cell][k];
          if (p->format == CATS_HEVC_420 || p->format == CATS_HEVC_422)for (k = 4; k < cats_hevc__blocks(p->format); k++)total += a->nz[cell][k];
        } else for (k = 0; k < cats_hevc__blocks(p->format); k++)total += a->nz[cell][k];
      }
    }
  }
  return total;
}
static void cats_hevc__tree(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n);
/* Save the local 8x8-indexed state, dry-run the split subtree (allowing 16x16 children of 32x32)
 * with the actual arithmetic coder and reconstruction, restore
 * it, then commit the large region only when its measured RD cost wins.
 * This is a local comparison, not an exhaustive global partition search. */
static int cats_hevc__large_residual_try_v1573(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned split_ctx,
    cats_hevc__inter_mode mode, cats_hevc__mv mv)
{
  cats_hevc__large_residual_v1573 a;
  uint16_t original[64][192], candidate[64][192];
  cats_hevc__mv old_mv[64][4];
  uint8_t old_depth[64], old_skip[64], old_intra[64], old_pcm[64], old_db[64];
  cats_hevc__picture trial;
  cats_hevc__buf scratch = {NULL, 0, 0, 0, 0};
  cats_hevc__ctx ctx = p->ctx;
  cats_hevc__cabac cabac = p->cabac;
  unsigned i, j, cell = 0, stride = p->cw / 8, skip_ctx = 0, total;
  size_t pos = (size_t)(y / 8) * stride + x / 8, large_bits, small_bits, limit;
  uint64_t large_sse = 0, small_sse = 0, lambda;
  if (x)skip_ctx += p->skip_map[pos - 1];
  if (y)skip_ctx += p->skip_map[pos - stride];
  for (j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + 8 * i, y + 8 * j, original[cell], 0);
  total = cats_hevc__large_coeff_v1573(p, x, y, n, mv, &a);
  mode.skip = mode.merge && !total;
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      large_sse += cats_hevc__cu_sse(p, x + 8 * i, y + 8 * j);
      cats_hevc__cu_recon(p, x + 8 * i, y + 8 * j, candidate[cell], 0);
      cats_hevc__cu_recon(p, x + 8 * i, y + 8 * j, original[cell], 1);
    }
  /* A depth-4 4:4:4 chroma CBF path decoded in FFmpeg but was rejected
   * by the independent libde265 1.0.15 oracle. Keep the 64 CU candidate
   * only when chroma is all zero; otherwise try 32 or smaller CUs. */
  if (n == 64 && p->format == CATS_HEVC_444) {
    for (i = 0; i < cell; i++)for (j = 4; j < 12; j++)if (a.nz[i][j])return 0;
  }
  if (n == 8 && !a.use8[0])return 0;
  /* Trial CABAC output only; the original arithmetic state is untouched. */
  p->trial.n = 0;
  p->trial.used = 0;
  cabac.b = &p->trial;
  if (n > 8)cats_hevc__bin(&cabac, &ctx.split[split_ctx], 0);
  (void)cats_hevc__large_bins_v1573(&cabac, &ctx, &a, n, p->cfg->lossless, skip_ctx, &mode, p->format, total);
  if (p->trial.bad) {
    p->cabac.b->bad = 1;
    return 0;
  }
  large_bits = cabac.read_bits - p->cabac.read_bits;
  limit = (size_t)cell * (p->depth == 8 ? 1180u : p->depth == 10 ? 1480u : 1770u) * cats_hevc__blocks(p->format) / 6u;
  if (large_bits > limit)return 0;
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      old_depth[cell] = p->large_depth[at];
      old_skip[cell] = p->skip_map[at];
      if (p->intra_map)old_intra[cell] = p->intra_map[at];
      if (p->pcm_map)old_pcm[cell] = p->pcm_map[at];
      if (p->db_map)old_db[cell] = p->db_map[at];
      if (p->mv_map)cats_hevc__mv_save_v1591(p, p->mv_map, at, old_mv[cell]);
    }
  trial = *p;
  trial.large_disable = n;
  memset(&trial.trial, 0, sizeof(trial.trial));
  if (p->cabac.b->used) {
    cats_hevc__byte(&scratch, p->cabac.b->p[p->cabac.b->n - 1]);
    scratch.used = p->cabac.b->used;
  }
  trial.cabac.b = &scratch;
  cats_hevc__tree(&trial, x, y, n);
  small_bits = trial.cabac.read_bits - p->cabac.read_bits;
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      small_sse += cats_hevc__cu_sse(p, x + 8 * i, y + 8 * j);
      cats_hevc__cu_recon(p, x + 8 * i, y + 8 * j, original[cell], 1);
      p->large_depth[at] = old_depth[cell];
      p->skip_map[at] = old_skip[cell];
      if (p->intra_map)p->intra_map[at] = old_intra[cell];
      if (p->pcm_map)p->pcm_map[at] = old_pcm[cell];
      if (p->db_map)p->db_map[at] = old_db[cell];
      if (p->mv_map)cats_hevc__mv_restore_v1591(p, p->mv_map, at, old_mv[cell]);
    }
  if (scratch.bad || trial.trial.bad)p->cabac.b->bad = 1;
  free(scratch.p);
  free(trial.trial.p);
  if (p->cabac.b->bad)return 0;
  lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  if (!lambda)lambda = 1;
  /* Exact lossless mode compares rate only; neither candidate may be
   * non-exact. Lossy mode uses the existing CU RD multiplier. */
  if (p->cfg->lossless ? (large_sse != 0 || small_bits <= large_bits) :
      (large_sse + lambda * large_bits >= small_sse + lambda * small_bits))return 0;
  if (n > 8)cats_hevc__bin(&p->cabac, &p->ctx.split[split_ctx], 0);
  p->stats.nonzero_coefficients += cats_hevc__large_bins_v1573(&p->cabac, &p->ctx, &a, n, p->cfg->lossless, skip_ctx, &mode, p->format, total);
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      cats_hevc__cu_recon(p, x + 8 * i, y + 8 * j, candidate[cell], 1);
      p->large_depth[at] = (uint8_t)cats_hevc__cu_depth_v1574(p, n);
      p->skip_map[at] = (uint8_t)mode.skip;
      if (p->mv_map)cats_hevc__mv_store_v1591(p, p->mv_map, at, mv);
      if (p->intra_map)p->intra_map[at] = 1;
      cats_hevc__db_record(p, at, 0, a.nz[cell]);
      if (p->db_map)p->db_map[at] |= (uint8_t)((a.covered[cell] & 6u) << 4);
#ifdef CATS_HEVC_TU8_TRACE_V1575
      if (!p->large_disable && p->tu8 && a.use8[cell] && !a.covered[cell] && !mode.skip)
        CATS_HEVC_TU8_TRACE_V1575(a.nz8[cell][0], p->format == CATS_HEVC_444 ? a.nz8[cell][1] + a.nz8[cell][2] : 0);
#endif
#ifdef CATS_HEVC_TU_BIG_TRACE_V1575
      if (!p->large_disable && p->tu8 == 3 && a.big[cell] && !mode.skip)CATS_HEVC_TU_BIG_TRACE_V1575(a.big[cell], a.nzbig[cell][0], a.nzbig[cell][1] + a.nzbig[cell][2] + a.nzbig[cell][3] + a.nzbig[cell][4]);
#endif
    }
  if (mode.skip)++p->stats.skip_blocks;
  else ++p->stats.inter_blocks;
  if (mv.x || mv.y)++p->stats.nonzero_mv_blocks;
  p->stats.lossless_blocks += p->cfg->lossless;
  if (p->cu_rd)p->ctu_left -= cell;
#ifdef CATS_HEVC_LARGE_CU_TRACE_V1573
  if (!p->large_disable && n > 8 && n < 64)CATS_HEVC_LARGE_CU_TRACE_V1573(n, mode.skip, mv.x, mv.y);
#endif
#ifdef CATS_HEVC_LARGE_RESIDUAL_TRACE_V1573
  if (!p->large_disable && n > 8 && n < 64)CATS_HEVC_LARGE_RESIDUAL_TRACE_V1573(n, total, mv.x, mv.y, large_bits, small_bits);
#endif
#ifdef CATS_HEVC_CTU64_TRACE_V1574
  if (!p->large_disable && n == 64)CATS_HEVC_CTU64_TRACE_V1574(mode.skip, mv.x, mv.y);
#endif
#ifdef CATS_HEVC_CTU64_RESIDUAL_TRACE_V1574
  if (!p->large_disable && n == 64)CATS_HEVC_CTU64_RESIDUAL_TRACE_V1574(total, mv.x, mv.y);
#endif
  return 1;
}

/* v1576: unsplit intra CU/TU 8/16/32 with DC, planar and angular
 * prediction. Chroma uses the matching square transform (two vertically
 * stacked squares for 4:2:2). */
typedef struct {
  int coeff[5][1024];
  unsigned nz[5];
} cats_hevc__intra_big_v1576;
static void cats_hevc__predict_dc_big_v1576(const uint16_t *rec, unsigned stride, unsigned x, unsigned y, unsigned n, unsigned chroma, unsigned depth, int *pred)
{
  unsigned i, j;
  int top[32], left[32], dc = (int)n, mid = 1 << (depth - 1);
  for (i = 0; i < n; i++) {
    top[i] = y ? rec[(size_t)(y - 1) * stride + x + i] : x ? rec[(size_t)y * stride + x - 1] : mid;
    left[i] = x ? rec[(size_t)(y + i) * stride + x - 1] : y ? rec[(size_t)(y - 1) * stride + x] : mid;
    dc += top[i] + left[i];
  }
  dc /= (int)(2 * n);
  for (i = 0; i < n * n; i++)pred[i] = dc;
  if (!chroma && n < 32) {
    pred[0] = (left[0] + 2 * dc + top[0] + 2) >> 2;
    for (j = 1; j < n; j++) {
      pred[j] = (top[j] + 3 * dc + 2) >> 2;
      pred[j * n] = (left[j] + 3 * dc + 2) >> 2;
    }
  }
}
/* Planar/angular prediction for the same square geometry. Strong smoothing
 * is disabled in our SPS. The ordinary reference filter follows the
 * size/mode thresholds; subsampled chroma never uses it. */
static void cats_hevc__predict_intra_big_v1576(const uint16_t *rec, unsigned stride, unsigned height,
    unsigned x, unsigned y, unsigned n, unsigned mode, unsigned depth, unsigned sx, unsigned sy, unsigned chroma, unsigned ctu, int *pred)
{
  static const int angle[33] = {32, 26, 21, 17, 13, 9, 5, 2, 0, -2, -5, -9, -13, -17, -21, -26, -32, -26, -21, -17, -13, -9, -5, -2, 0, 2, 5, 9, 13, 17, 21, 26, 32};
  static const unsigned inverse[9] = {0, 4096, 1638, 910, 630, 482, 390, 315, 256}, mag[9] = {0, 2, 5, 9, 13, 17, 21, 26, 32};
  int edge[129], filtered[129], top[65], left[65], store[129],*ref = store + 64;
  int i, j, nn = (int)n, first = -1;
  if (mode == 1) {
    cats_hevc__predict_dc_big_v1576(rec, stride, x, y, n, chroma, depth, pred);
    return;
  }
  if (n == 4) {
    cats_hevc__predict_intra_v1574(rec, stride, height, x, y, mode, depth, pred, sx, sy, (int)chroma, 0, ctu);
    return;
  }
  for (i = 0; i <= 4 * nn; i++) {
    int rx = i <= 2 * nn ? (int)x - 1 : (int)x + i - 2 * nn - 1, ry = i < 2 * nn ? (int)y + 2 * nn - 1 - i : (int)y - 1;
    if (rx >= 0 && ry >= 0 && cats_hevc__intra_available_v1574(rx * (1 << sx), ry * (1 << sy), x << sx, y << sy, stride << sx, height << sy, ctu)) {
      edge[i] = rec[(size_t)ry * stride + (unsigned)rx];
      if (first < 0)first = i;
    } else edge[i] = -1;
  }
  if (first < 0)for (i = 0; i <= 4 * nn; i++)edge[i] = 1 << (depth - 1);
  else {
    for (i = 0; i < first; i++)edge[i] = edge[first];
    for (i = first + 1; i <= 4 * nn; i++)if (edge[i] < 0)edge[i] = edge[i - 1];
  }
  if (!chroma || (!sx && !sy)) {
    int a = abs((int)mode - 10), b = abs((int)mode - 26), threshold = n == 8 ? 7 : n == 16 ? 1 : 0;
    if ((a < b ? a : b) > threshold) {
      filtered[0] = edge[0];
      filtered[4 * nn] = edge[4 * nn];
      for (i = 1; i < 4 * nn; i++)filtered[i] = (edge[i - 1] + 2 * edge[i] + edge[i + 1] + 2) >> 2;
      memcpy(edge, filtered, (4 * n + 1)*sizeof(edge[0]));
    }
  }
  for (i = 0; i <= 2 * nn; i++) {
    top[i] = edge[2 * nn + i];
    left[i] = edge[2 * nn - i];
  }
  if (mode == 0) {
    for (j = 0; j < nn; j++)for (i = 0; i < nn; i++)pred[j * nn + i] = ((nn - 1 - i) * left[j + 1] + (i + 1) * top[n + 1] + (nn - 1 - j) * top[i + 1] + (j + 1) * left[n + 1] + nn) / (2 * nn);
  } else {
    int vertical = mode >= 18, a = angle[mode - 2];
    const int *mainref = vertical ? top : left,*side = vertical ? left : top;
    for (i = 0; i <= 2 * nn; i++)ref[i] = mainref[i];
    if (a < 0) {
      unsigned k = 1;
      while (mag[k] != (unsigned) - a)++k;
      for (i = -1; i > cats_hevc__sar(nn * a, 5); i--)ref[i] = side[((unsigned) - i * inverse[k] + 128) >> 8];
    }
    for (j = 0; j < nn; j++)for (i = 0; i < nn; i++) {
        int along = vertical ? i : j, across = vertical ? j : i, delta = (across + 1) * a, base = cats_hevc__sar(delta, 5), frac = delta - 32 * base, pos = along + base + 1, v = ref[pos];
        if (frac)v = ((32 - frac) * v + frac * ref[pos + 1] + 16) >> 5;
        if (!chroma && n < 32 && !a && !along)v = cats_hevc__clip_sample(v + cats_hevc__sar(side[across + 1] - side[0], 1), depth);
        pred[j * nn + i] = v;
      }
  }
}

static void cats_hevc__intra_big_coeff_v1576(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, cats_hevc__intra_big_v1576 *a, unsigned luma, unsigned chroma_code)
{
  unsigned k, part, i, j;
  memset(a, 0, sizeof(*a));
  for (k = 0; k < cats_hevc__planes(p->format); k++) {
    unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
    unsigned size = n >> sx, parts = k && p->format == CATS_HEVC_422 ? 2u : 1u;
    unsigned stride = p->cw >> sx, w = p->cfg->width >> sx, h = p->cfg->height >> sy, px = x >> sx;
    int qp = (int)p->cfg->qp + (k ? p->pps_chroma[k - 1] + p->slice_chroma[k - 1] : 0);
    for (part = 0; part < parts; part++) {
      unsigned py = (y >> sy) + part * size, slot = k + 2 * part;
      int pred[1024], res[1024], recon[1024];
      cats_hevc__predict_intra_big_v1576(p->rec[k], stride, p->ch >> sy, px, py, size, k ? cats_hevc__chroma_mode(luma, chroma_code, p->format) : luma, p->depth, sx, sy, k != 0, cats_hevc__ctu_v1574(p), pred);
      for (j = 0; j < size; j++)for (i = 0; i < size; i++) {
          unsigned xx = px + i < w ? px + i : w - 1, yy = py + j < h ? py + j : h - 1;
          res[j * size + i] = (int)cats_hevc__sample(p->src[k], (size_t)yy * w + xx, p->depth) - pred[j * size + i];
        }
      if (size == 4) {
        cats_hevc__quant_reconstruct(res, a->coeff[slot], recon, qp, k ? (p->format == CATS_HEVC_420 ? 1 : 2) : 0, p->depth, 0, 0);
        for (i = 0; i < 16; i++)a->nz[slot] += a->coeff[slot][i] != 0;
      } else a->nz[slot] = cats_hevc__quant_big_v1575(res, a->coeff[slot], recon, qp, k ? (p->format == CATS_HEVC_420 ? 1u : 2u) : 0u, p->depth, size);
      for (j = 0; j < size; j++)for (i = 0; i < size; i++)p->rec[k][(size_t)(py + j) * stride + px + i] = cats_hevc__clip_sample(pred[j * size + i] + recon[j * size + i], p->depth);
    }
  }
}
static void cats_hevc__intra_header_v1593(cats_hevc__cabac *c, cats_hevc__ctx *s,
    unsigned n, unsigned format, unsigned inter, unsigned skip_ctx, unsigned code, unsigned chroma_code)
{
  unsigned k;
  cats_hevc__bin(c, &s->bypass, 0);
  if (inter) {
    cats_hevc__bin(c, &s->skip[skip_ctx], 0);
    cats_hevc__bin(c, &s->pred_mode, 1);
  }
  if (n == 8) {
    cats_hevc__bin(c, &s->part, 1);
    cats_hevc__term(c, 0);
  }
  cats_hevc__bin(c, &s->prev, code < 3);
  if (code < 3) {
    cats_hevc__ep(c, code != 0);
    if (code)cats_hevc__ep(c, code == 2);
  } else for (k = 5; k > 0; k--)cats_hevc__ep(c, ((code - 3) >> (k - 1)) & 1u);
  if (format != CATS_HEVC_400) {
    cats_hevc__bin(c, &s->chroma, chroma_code != 4);
    if (chroma_code != 4) {
      cats_hevc__ep(c, chroma_code >> 1);
      cats_hevc__ep(c, chroma_code & 1u);
    }
  }
}
static size_t cats_hevc__intra_big_bins_v1576(cats_hevc__cabac *c, cats_hevc__ctx *s, const cats_hevc__intra_big_v1576 *a,
    unsigned n, unsigned format, unsigned inter, unsigned skip_ctx, unsigned code, unsigned chroma_code, unsigned luma)
{
  unsigned k, cs = (format == CATS_HEVC_420 || format == CATS_HEVC_422) ? n / 2 : n;
  size_t count = 0;
  unsigned cs_scan = n == 8 && format != CATS_HEVC_400 ? cats_hevc__scan_mode(cats_hevc__chroma_mode(luma, chroma_code, format)) : 0;
  cats_hevc__intra_header_v1593(c, s, n, format, inter, skip_ctx, code, chroma_code);
  cats_hevc__bin(c, n == 8 ? &s->split_tu8 : n == 16 ? &s->split_tu16 : &s->split_tu32, 0);
  if (format != CATS_HEVC_400) {
    cats_hevc__bin(c, &s->cbfc, a->nz[1] != 0);
    if (format == CATS_HEVC_422)cats_hevc__bin(c, &s->cbfc, a->nz[3] != 0);
    cats_hevc__bin(c, &s->cbfc, a->nz[2] != 0);
    if (format == CATS_HEVC_422)cats_hevc__bin(c, &s->cbfc, a->nz[4] != 0);
  }
  cats_hevc__bin(c, &s->cbfy_root, a->nz[0] != 0);
  if (a->nz[0])count += cats_hevc__residual_big_scan_v1576(c, &s->residual, a->coeff[0], 0, n, n == 8 ? cats_hevc__scan_mode(luma) : 0);
  for (k = 1; k < 5; k++) {
    unsigned slot = k == 1 ? 1 : k == 2 ? 3 : k == 3 ? 2 : 4;
    if (!a->nz[slot])continue;
    if (cs == 4)count += cats_hevc__tu_residual_v1537(c, s, a->coeff[slot], a->nz[slot], 0, 1, cs_scan, 0);
    else count += cats_hevc__residual_big_scan_v1576(c, &s->residual, a->coeff[slot], 1, cs, cs_scan);
  }
  return count;
}
/* v1593: compact Morton-addressed intra transform tree. Each leaf
 * predicts from causal reconstructed samples, not from the parent predictor.
 * Chroma is interleaved with the corresponding luma leaf; 4:2:2 has
 * two square chroma transforms. v1594 extends storage to 85 nodes
 * for CU64 and packs four 4x4 leaves at each split TU8 node. */
typedef struct {
  int coeff[3][4096];
  unsigned nz[85][5];
  uint8_t split[85], db[64];
  unsigned sizes[3], fine, size4, nz4[64][12];
} cats_hevc__intra_mixed_v1593;
static void cats_hevc__im_store_v1593(cats_hevc__intra_mixed_v1593 *t, unsigned idx, unsigned x, unsigned y, unsigned n, unsigned format, const cats_hevc__intra_big_v1576 *a)
{
  unsigned k, cs = (format == CATS_HEVC_420 || format == CATS_HEVC_422) ? n / 2 : n, off = cats_hevc__tu_offset_v1575(x, y);
  t->split[idx] = 0;
  memcpy(t->nz[idx], a->nz, sizeof(a->nz));
  for (k = 0; k < 5; k++)if (a->nz[k]) {
      unsigned plane = k > 2 ? k - 2 : k, sz = k ? cs : n;
      memcpy(t->coeff[plane] + off + (k > 2 ? cs*cs : 0), a->coeff[k], sz * sz * sizeof(int));
    }
}
/* v1594: four causal luma TUs. Full-resolution chroma follows each
 * luma leaf; subsampled chroma is shared by the four luma leaves. */
static unsigned cats_hevc__im_coeff4_v1594(cats_hevc__picture *p, unsigned plane, unsigned x, unsigned y, unsigned mode, int *coeff)
{
  unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420;
  unsigned stride = p->cw >> sx, w = p->cfg->width >> sx, h = p->cfg->height >> sy, i, j, nz = 0;
  int pred[16], res[16], rec[16], qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
  cats_hevc__predict_intra_v1574(p->rec[plane], stride, p->ch >> sy, x, y, mode, p->depth, pred, sx, sy, plane != 0, 0, cats_hevc__ctu_v1574(p));
  for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
      unsigned xx = x + i < w ? x + i : w - 1, yy = y + j < h ? y + j : h - 1;
      res[4 * j + i] = (int)cats_hevc__sample(p->src[plane], (size_t)yy * w + xx, p->depth) - pred[4 * j + i];
    }
  cats_hevc__quant_reconstruct(res, coeff, rec, qp, plane ? (sy ? 1 : 2) : 0, p->depth, 0, 0);
  for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
      p->rec[plane][(size_t)(y + j)*stride + x + i] = cats_hevc__clip_sample(pred[4 * j + i] + rec[4 * j + i], p->depth);
      nz += coeff[4 * j + i] != 0;
    }
  return nz;
}
static void cats_hevc__im_split8_v1594(cats_hevc__picture *p, cats_hevc__intra_mixed_v1593 *t, unsigned idx, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned luma, unsigned chroma)
{
  unsigned off = cats_hevc__tu_offset_v1575(ox, oy),*nz = t->nz4[off / 64], i, k, cm = cats_hevc__chroma_mode(luma, chroma, p->format);
  memset(nz, 0, 12 * sizeof(*nz));
  memset(t->nz[idx], 0, 5 * sizeof(unsigned));
  t->split[idx] = 1;
  for (i = 0; i < 4; i++) {
    unsigned px = x + 4 * (i & 1), py = y + 4 * (i >> 1);
    nz[i] = cats_hevc__im_coeff4_v1594(p, 0, px, py, luma, t->coeff[0] + off + 16 * i);
    t->nz[idx][0] += nz[i];
    if (p->format == CATS_HEVC_444)for (k = 1; k <= 2; k++) {
        nz[4 * k + i] = cats_hevc__im_coeff4_v1594(p, k, px, py, cm, t->coeff[k] + off + 16 * i);
        t->nz[idx][k] += nz[4 * k + i];
      }
  }
  if (p->format == CATS_HEVC_420 || p->format == CATS_HEVC_422) {
    unsigned parts = p->format == CATS_HEVC_422 ? 2u : 1u;
    for (k = 1; k <= 2; k++)for (i = 0; i < parts; i++) {
        unsigned slot = 4 + (k - 1) * parts + i;
        nz[slot] = cats_hevc__im_coeff4_v1594(p, k, x / 2, (p->format == CATS_HEVC_420 ? y / 2 : y) +4 * i, cm, t->coeff[k] + off + 16 * i);
        t->nz[idx][k + 2 * i] = nz[slot];
      }
  }
}
static size_t cats_hevc__im_split8_bins_v1594(cats_hevc__cabac *c, cats_hevc__ctx *s, const cats_hevc__intra_mixed_v1593 *t, unsigned off, unsigned dep, unsigned format, unsigned parent_cb, unsigned parent_cr, unsigned luma, unsigned chroma)
{
  const unsigned *nz = t->nz4[off / 64];
  unsigned k, cb = 0, cr = 0, mid = format == CATS_HEVC_444 ? 8 : format == CATS_HEVC_422 ? 6 : 5;
  unsigned scan = cats_hevc__scan_mode(luma), cs_scan = cats_hevc__scan_mode(cats_hevc__chroma_mode(luma, chroma, format));
  size_t count = 0;
  uint8_t *ctx = cats_hevc__large_cbfc_v1573(s, dep);
  if (format == CATS_HEVC_444) {
    for (k = 0; k < 4; k++) {
      cb |= nz[4 + k];
      cr |= nz[8 + k];
    }
    if (parent_cb)cats_hevc__bin(c, ctx, cb != 0);
    if (parent_cr)cats_hevc__bin(c, ctx, cr != 0);
  } else if (format != CATS_HEVC_400) {
    if (parent_cb) {
      cats_hevc__bin(c, ctx, nz[4] != 0);
      if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[5] != 0);
    }
    if (parent_cr) {
      cats_hevc__bin(c, ctx, nz[mid] != 0);
      if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[7] != 0);
    }
  }
  for (k = 0; k < 4; k++) {
    if (format == CATS_HEVC_444) {
      uint8_t *child = cats_hevc__large_cbfc_v1573(s, dep + 1);
      if (cb)cats_hevc__bin(c, child, nz[4 + k] != 0);
      if (cr)cats_hevc__bin(c, child, nz[8 + k] != 0);
    }
    cats_hevc__bin(c, &s->cbfy, nz[k] != 0);
    if (nz[k])count += cats_hevc__tu_residual_v1537(c, s, t->coeff[0] + off + 16 * k, nz[k], 0, 0, scan, 0);
    if (format == CATS_HEVC_444) {
      if (nz[4 + k])count += cats_hevc__tu_residual_v1537(c, s, t->coeff[1] + off + 16 * k, nz[4 + k], 0, 1, cs_scan, 0);
      if (nz[8 + k])count += cats_hevc__tu_residual_v1537(c, s, t->coeff[2] + off + 16 * k, nz[8 + k], 0, 1, cs_scan, 0);
    }
  }
  if (format == CATS_HEVC_420 || format == CATS_HEVC_422) {
    unsigned plane, parts = format == CATS_HEVC_422 ? 2u : 1u;
    for (plane = 1; plane <= 2; plane++)for (k = 0; k < parts; k++) {
        unsigned z = nz[(plane == 1 ? 4 : mid) + k];
        if (z)count += cats_hevc__tu_residual_v1537(c, s, t->coeff[plane] + off + 16 * k, z, 0, 1, cs_scan, 0);
      }
  }
  return count;
}
static size_t cats_hevc__im_bins_v1593(cats_hevc__cabac *c, cats_hevc__ctx *s, const cats_hevc__intra_mixed_v1593 *t, unsigned idx, unsigned x, unsigned y, unsigned n, unsigned dep, unsigned format, unsigned parent_cb, unsigned parent_cr, unsigned luma, unsigned chroma)
{
  const unsigned *nz = t->nz[idx];
  unsigned k, cb = nz[1] | nz[3], cr = nz[2] | nz[4], cs = (format == CATS_HEVC_420 || format == CATS_HEVC_422) ? n / 2 : n, off = cats_hevc__tu_offset_v1575(x, y);
  unsigned scan = n == 8 ? cats_hevc__scan_mode(luma) : 0, cs_scan = n == 8 ? cats_hevc__scan_mode(cats_hevc__chroma_mode(luma, chroma, format)) : 0;
  uint8_t *ctx = cats_hevc__large_cbfc_v1573(s, dep);
  size_t count = 0;
  if (n <= 32 && dep < 2u+t->fine)cats_hevc__bin(c, n==8?&s->split_tu8:n==16?&s->split_tu16:&s->split_tu32, t->split[idx]);
  if (n == 8 && t->split[idx])return cats_hevc__im_split8_bins_v1594(c, s, t, off, dep, format, parent_cb, parent_cr, luma, chroma);
  if (format != CATS_HEVC_400) {
    if (parent_cb) {
      cats_hevc__bin(c, ctx, t->split[idx] ? cb != 0 : nz[1] != 0);
      if (!t->split[idx] && format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[3] != 0);
    }
    if (parent_cr) {
      cats_hevc__bin(c, ctx, t->split[idx] ? cr != 0 : nz[2] != 0);
      if (!t->split[idx] && format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[4] != 0);
    }
  }
  if (t->split[idx]) {
    for (k = 0; k < 4; k++)count += cats_hevc__im_bins_v1593(c, s, t, 4 * idx + 1 + k, x + (k & 1) * n / 2, y + (k >> 1) * n / 2, n / 2, dep + 1, format, cb != 0, cr != 0, luma, chroma);
    return count;
  }
  cats_hevc__bin(c, dep ? &s->cbfy : &s->cbfy_root, nz[0] != 0);
  if (nz[0])count += cats_hevc__residual_big_scan_v1576(c, &s->residual, t->coeff[0] + off, 0, n, scan);
  for (k = 1; k < 5; k++) {
    unsigned slot = k == 1 ? 1 : k == 2 ? 3 : k == 3 ? 2 : 4, plane = slot > 2 ? slot - 2 : slot;
    const int *coeff = t->coeff[plane] + off + (slot > 2 ? cs*cs : 0);
    if (!nz[slot])continue;
    if (cs == 4)count += cats_hevc__tu_residual_v1537(c, s, coeff, nz[slot], 0, 1, cs_scan, 0);
    else count += cats_hevc__residual_big_scan_v1576(c, &s->residual, coeff, 1, cs, cs_scan);
  }
  return count;
}
static uint64_t cats_hevc__im_sse_v1593(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n)
{
  unsigned i, j;
  uint64_t err = 0;
  for (j = 0; j < n; j += 8)for (i = 0; i < n; i += 8)err += cats_hevc__cu_sse(p, x + i, y + j);
  return err;
}
static uint64_t cats_hevc__im_cost_v1593(cats_hevc__picture *p, const cats_hevc__intra_mixed_v1593 *t, unsigned idx, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned n, unsigned dep, unsigned luma, unsigned chroma, uint64_t lambda)
{
  cats_hevc__cabac c = p->cabac;
  cats_hevc__ctx ctx = p->ctx;
  p->trial.n = 0;
  p->trial.used = 0;
  c.b = &p->trial;
  (void)cats_hevc__im_bins_v1593(&c, &ctx, t, idx, ox, oy, n, dep, p->format, 1, 1, luma, chroma);
  if (p->trial.bad) {
    p->cabac.b->bad = 1;
    return UINT64_MAX;
  }
  return cats_hevc__im_sse_v1593(p, x, y, n) + lambda * (c.read_bits - p->cabac.read_bits);
}
static void cats_hevc__im_build_v1593(cats_hevc__picture *p, cats_hevc__intra_mixed_v1593 *t, unsigned idx, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned n, unsigned dep, unsigned luma, unsigned chroma, uint64_t lambda)
{
  cats_hevc__intra_big_v1576 a;
  unsigned k, j;
  uint64_t leaf = UINT64_MAX, split;
  if (n <= 32) {
    cats_hevc__intra_big_coeff_v1576(p, x, y, n, &a, luma, chroma);
    cats_hevc__im_store_v1593(t, idx, ox, oy, n, p->format, &a);
    if (n == 8 && (!t->fine || dep >= 2u+t->fine))return;
    leaf = cats_hevc__im_cost_v1593(p, t, idx, x, y, ox, oy, n, dep, luma, chroma, lambda);
    if (n == 8) {
      cats_hevc__im_split8_v1594(p, t, idx, x, y, ox, oy, luma, chroma);
      /* Older independent decoders reject depth-four 4:4:4 chroma
       * CBFs. Preserve luma-only deep leaves, but retain TU8 when
       * either full-resolution chroma plane has nonzero TU4 levels. */
      if (t->fine == 2 && dep == 3 && p->format == CATS_HEVC_444 && (t->nz[idx][1] || t->nz[idx][2])) {
        cats_hevc__intra_big_coeff_v1576(p, x, y, n, &a, luma, chroma);
        cats_hevc__im_store_v1593(t, idx, ox, oy, n, p->format, &a);
        return;
      }
      split = cats_hevc__im_cost_v1593(p, t, idx, x, y, ox, oy, n, dep, luma, chroma, lambda);
      if (leaf <= split) {
        cats_hevc__intra_big_coeff_v1576(p, x, y, n, &a, luma, chroma);
        cats_hevc__im_store_v1593(t, idx, ox, oy, n, p->format, &a);
      }
      return;
    }
  }
  t->split[idx] = 1;
  memset(t->nz[idx], 0, sizeof(t->nz[idx]));
  for (k = 0; k < 4; k++) {
    unsigned dx = (k & 1) * n / 2, dy = (k >> 1) * n / 2, child = 4 * idx + 1 + k;
    cats_hevc__im_build_v1593(p, t, child, x + dx, y + dy, ox + dx, oy + dy, n / 2, dep + 1, luma, chroma, lambda);
    for (j = 0; j < 5; j++)t->nz[idx][j] += t->nz[child][j];
  }
  if (n == 64)return;
  split = cats_hevc__im_cost_v1593(p, t, idx, x, y, ox, oy, n, dep, luma, chroma, lambda);
  if (leaf <= split) {
    cats_hevc__intra_big_coeff_v1576(p, x, y, n, &a, luma, chroma);
    cats_hevc__im_store_v1593(t, idx, ox, oy, n, p->format, &a);
  }
}
static void cats_hevc__im_maps_v1593(cats_hevc__intra_mixed_v1593 *t, unsigned idx, unsigned x, unsigned y, unsigned n, unsigned root)
{
  unsigned i, j;
  if (t->split[idx]) {
    if (n == 8) {
      const unsigned *nz = t->nz4[cats_hevc__tu_offset_v1575(x, y) / 64];
      unsigned at = (y / 8) * (root / 8) + x / 8;
      t->db[at] = 16;
      for (i = 0; i < 4; i++)if (nz[i])t->db[at] |= (uint8_t)(1u << i);
      t->size4 += 4;
      return;
    }
    for (i = 0; i < 4; i++)cats_hevc__im_maps_v1593(t, 4 * idx + 1 + i, x + (i & 1) * n / 2, y + (i >> 1) * n / 2, n / 2, root);
    return;
  }
  ++t->sizes[n == 8 ? 0 : n == 16 ? 1 : 2];
  for (j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++)t->db[(y / 8 + j) * (root / 8) + x / 8 + i] = (uint8_t)(16u | (t->nz[idx][0] ? 15u : 0u) | (i ? 32u : 0u) | (j ? 64u : 0u));
}
/* Full entropy/reconstruction trial with map rollback. Compare to the
 * actual smaller-CU subtree rather than a coefficient-count proxy. */
static int cats_hevc__intra_big_try_v1576(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned split_ctx)
{
  cats_hevc__intra_big_v1576 a, proposal;
  cats_hevc__intra_mixed_v1593 best_tree;
  unsigned use_tree = 0;
  uint16_t original[64][192], candidate[64][192];
  cats_hevc__mv old_mv[64][4], old_b[2][64][4];
  uint8_t old_depth[64], old_skip[64], old_intra[64], old_pcm[64], old_db[64];
  cats_hevc__picture trial;
  cats_hevc__buf scratch = {NULL, 0, 0, 0, 0};
  cats_hevc__ctx ctx = p->ctx;
  cats_hevc__cabac cabac = p->cabac;
  unsigned i, j, k, cell = 0, stride = p->cw / 8, skip_ctx = 0, left, above, code = 0, best_mode = 1, best_chroma = 4, m;
  size_t pos = (size_t)(y / 8) * stride + x / 8, bits = 0, small_bits, limit;
  uint64_t sse = 0, small_sse = 0, lambda, best_cost = UINT64_MAX;
  if (!p->intra_big || !p->tu8 || p->compat_pcm || n > (p->tu8 == 3 ? (p->intra_mixed >= 2 ? 64u : 32u) : 8u) || (p->large_disable && n >= p->large_disable))return 0;
  if (p->inter) {
    if (x)skip_ctx += p->skip_map[pos - 1];
    if (y)skip_ctx += p->skip_map[pos - stride];
  }
  left = x && p->intra_map ? p->intra_map[pos - 1] : 1;
  above = (y & (cats_hevc__ctu_v1574(p) -1)) && p->intra_map ? p->intra_map[pos - stride] : 1;
  for (j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 0);
  limit = (size_t)cell * (p->depth == 8 ? 1180u : p->depth == 10 ? 1480u : 1770u) * cats_hevc__blocks(p->format) / 6u;
  lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  if (!lambda)lambda = 1;
  /* TU8 supports diagonal, horizontal and vertical coefficient scans;
   * TU16/32 use diagonal. Search all luma directions followed by the
   * five legal chroma choices at the best luma direction. */
  for (m = 0; n <= 32 && m < (p->intra_search ? (p->format == CATS_HEVC_400 ? 35u : 40u) : 1u); m++) {
    unsigned luma = m >= 35 ? best_mode : m == 0 ? 1 : m == 1 ? 0 : m, chroma = m >= 35 ? m - 35 : luma <= 1 ? 4u : 3u, ic = cats_hevc__intra_code(left, above, luma);
    uint64_t err = 0, cost;
    size_t rb;
    if (m >= 35 && chroma == (luma <= 1 ? 4u : 3u))continue;
    cats_hevc__intra_big_coeff_v1576(p, x, y, n, &proposal, luma, chroma);
    for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)err += cats_hevc__cu_sse(p, x + i * 8, y + j * 8);
    ctx = p->ctx;
    cabac = p->cabac;
    p->trial.n = 0;
    p->trial.used = 0;
    cabac.b = &p->trial;
    if (n > 8)cats_hevc__bin(&cabac, &ctx.split[split_ctx], 0);
    (void)cats_hevc__intra_big_bins_v1576(&cabac, &ctx, &proposal, n, p->format, p->inter, skip_ctx, ic, chroma, luma);
    rb = cabac.read_bits - p->cabac.read_bits;
    cost = err + lambda * rb;
    if (!p->trial.bad && rb <= limit && cost < best_cost) {
      best_cost = cost;
      sse = err;
      bits = rb;
      code = ic;
      best_mode = luma;
      best_chroma = chroma;
      a = proposal;
      for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, candidate[cell], 0);
    }
    for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 1);
    if (p->trial.bad) {
      p->cabac.b->bad = 1;
      return 0;
    }
  }
  if (p->intra_mixed && (n >= 16 || p->intra_mixed == 3)) {
    cats_hevc__intra_mixed_v1593 t;
    unsigned modes[5] = {best_mode, 1, 0, 10, 26}, chroma_modes[5] = {best_chroma, 4, 4, 3, 3};
    for (m = 0; m < (p->intra_search ? 5u : 1u); m++) {
      unsigned luma = modes[m], chroma = chroma_modes[m], ic = cats_hevc__intra_code(left, above, luma), dup = 0;
      uint64_t err, cost;
      size_t rb;
      for (k = 0; k < m; k++)if (modes[k] == luma && chroma_modes[k] == chroma)dup = 1;
      if (dup)continue;
      memset(&t, 0, sizeof(t));
      t.fine = p->intra_mixed >= 2 ? p->intra_mixed - 1 : 0;
      cats_hevc__im_build_v1593(p, &t, 0, x, y, 0, 0, n, 0, luma, chroma, lambda);
      if (t.split[0]) {
        err = cats_hevc__im_sse_v1593(p, x, y, n);
        ctx = p->ctx;
        cabac = p->cabac;
        p->trial.n = 0;
        p->trial.used = 0;
        cabac.b = &p->trial;
        if (n > 8)cats_hevc__bin(&cabac, &ctx.split[split_ctx], 0);
        cats_hevc__intra_header_v1593(&cabac, &ctx, n, p->format, p->inter, skip_ctx, ic, chroma);
        (void)cats_hevc__im_bins_v1593(&cabac, &ctx, &t, 0, 0, 0, n, 0, p->format, 1, 1, luma, chroma);
        rb = cabac.read_bits - p->cabac.read_bits;
        cost = err + lambda * rb;
        if (!p->trial.bad && !p->cabac.b->bad && rb <= limit && cost < best_cost) {
          best_cost = cost;
          sse = err;
          bits = rb;
          code = ic;
          best_mode = luma;
          best_chroma = chroma;
          use_tree = 1;
          best_tree = t;
          for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, candidate[cell], 0);
        }
      }
      for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 1);
      if (p->trial.bad || p->cabac.b->bad) {
        p->cabac.b->bad = 1;
        return 0;
      }
    }
  }
  if (best_cost == UINT64_MAX)return 0;
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      old_depth[cell] = p->large_depth[at];
      if (p->inter)old_skip[cell] = p->skip_map[at];
      if (p->intra_map)old_intra[cell] = p->intra_map[at];
      if (p->pcm_map)old_pcm[cell] = p->pcm_map[at];
      if (p->db_map)old_db[cell] = p->db_map[at];
      if (p->inter && p->mv_map)cats_hevc__mv_save_v1591(p, p->mv_map, at, old_mv[cell]);
      for (k = 0; k < 2; k++)if (p->b_slice && p->b_mv[k])cats_hevc__mv_save_v1591(p, p->b_mv[k], at, old_b[k][cell]);
    }
  trial = *p;
  trial.large_disable = n;
  memset(&trial.trial, 0, sizeof(trial.trial));
  if (p->cabac.b->used) {
    cats_hevc__byte(&scratch, p->cabac.b->p[p->cabac.b->n - 1]);
    scratch.used = p->cabac.b->used;
  }
  trial.cabac.b = &scratch;
  cats_hevc__tree(&trial, x, y, n);
  small_bits = trial.cabac.read_bits - p->cabac.read_bits;
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      small_sse += cats_hevc__cu_sse(p, x + i * 8, y + j * 8);
      cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 1);
      p->large_depth[at] = old_depth[cell];
      if (p->inter)p->skip_map[at] = old_skip[cell];
      if (p->intra_map)p->intra_map[at] = old_intra[cell];
      if (p->pcm_map)p->pcm_map[at] = old_pcm[cell];
      if (p->db_map)p->db_map[at] = old_db[cell];
      if (p->inter && p->mv_map)cats_hevc__mv_restore_v1591(p, p->mv_map, at, old_mv[cell]);
      for (k = 0; k < 2; k++)if (p->b_slice && p->b_mv[k])cats_hevc__mv_restore_v1591(p, p->b_mv[k], at, old_b[k][cell]);
    }
  if (scratch.bad || trial.trial.bad)p->cabac.b->bad = 1;
  free(scratch.p);
  free(trial.trial.p);
  if (p->cabac.b->bad)return 0;
  if (sse + lambda * bits >= small_sse + lambda * small_bits)return 0;
  if (n > 8)cats_hevc__bin(&p->cabac, &p->ctx.split[split_ctx], 0);
  if (use_tree) {
    cats_hevc__intra_header_v1593(&p->cabac, &p->ctx, n, p->format, p->inter, skip_ctx, code, best_chroma);
    p->stats.nonzero_coefficients += cats_hevc__im_bins_v1593(&p->cabac, &p->ctx, &best_tree, 0, 0, 0, n, 0, p->format, 1, 1, best_mode, best_chroma);
    cats_hevc__im_maps_v1593(&best_tree, 0, 0, 0, n, n);
#ifdef CATS_HEVC_INTRA_MIXED_TRACE_V1593
    if (!p->large_disable && n <= 32)CATS_HEVC_INTRA_MIXED_TRACE_V1593(n, p->inter, p->b_slice, best_mode, best_tree.sizes[0], best_tree.sizes[1]);
#endif
#ifdef CATS_HEVC_INTRA_MIXED4_TRACE_V1594
    if (!p->large_disable && best_tree.fine)CATS_HEVC_INTRA_MIXED4_TRACE_V1594(n, p->inter, p->b_slice, best_mode, best_tree.size4, best_tree.sizes[0], best_tree.sizes[1], best_tree.sizes[2]);
#endif
#ifdef CATS_HEVC_INTRA_DEEP_TRACE_V1595
    if (!p->large_disable && best_tree.fine == 2)CATS_HEVC_INTRA_DEEP_TRACE_V1595(n, p->inter, p->b_slice, best_mode, best_tree.size4, best_tree.sizes[0], best_tree.sizes[1], best_tree.sizes[2]);
#endif
  } else p->stats.nonzero_coefficients += cats_hevc__intra_big_bins_v1576(&p->cabac, &p->ctx, &a, n, p->format, p->inter, skip_ctx, code, best_chroma, best_mode);
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      cats_hevc__mv none = {0, 0, 0};
      cats_hevc__cu_recon(p, x + i * 8, y + j * 8, candidate[cell], 1);
      p->large_depth[at] = (uint8_t)cats_hevc__cu_depth_v1574(p, n);
      if (p->inter)p->skip_map[at] = 0;
      if (p->intra_map)p->intra_map[at] = (uint8_t)best_mode;
      if (p->pcm_map)p->pcm_map[at] = 0;
      if (p->inter && p->mv_map)cats_hevc__mv_store_v1591(p, p->mv_map, at, none);
      for (k = 0; k < 2; k++)if (p->b_slice && p->b_mv[k])cats_hevc__mv_store_v1591(p, p->b_mv[k], at, none);
      if (p->db_map)p->db_map[at] = use_tree ? best_tree.db[cell] : (uint8_t)(16u | (a.nz[0] ? 15u : 0u) | (i ? 32u : 0u) | (j ? 64u : 0u));
    }
  ++p->stats.intra_blocks;
  if (p->cu_rd)p->ctu_left -= cell;
#ifdef CATS_HEVC_TEST_INTRA_HIST
  ++p->intra_hist[best_mode];
  if (p->format != CATS_HEVC_400)++p->chroma_hist[best_chroma];
#endif
#ifdef CATS_HEVC_INTRA_BIG_TRACE_V1576
  if (!p->large_disable)CATS_HEVC_INTRA_BIG_TRACE_V1576(n, p->inter, p->b_slice, use_tree ? best_tree.nz[0][0] : a.nz[0], use_tree ? best_tree.nz[0][1] + best_tree.nz[0][2] + best_tree.nz[0][3] + best_tree.nz[0][4] : a.nz[1] + a.nz[2] + a.nz[3] + a.nz[4]);
#endif
#ifdef CATS_HEVC_INTRA_MODE_TRACE_V1576
  if (!p->large_disable)CATS_HEVC_INTRA_MODE_TRACE_V1576(n, best_mode, best_chroma);
#endif
  return 1;
}

/* v1577: explicit P/B 2Nx2N prediction and unsplit transforms up to 32.
 * All candidate vectors are quarter-luma units. P can select either of two
 * active L0 entries; B can select L0, L1 or Bi (one active ref per list).
 * Trial CUs use bounded arrays and restore every mutable per-cell map.
 * CTU32 remains mandatory for B slices. No merge/TMVP is introduced here. */
static void cats_hevc__b_predictors_v1577(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned size, unsigned list, cats_hevc__mv pred[2])
{
  int cx = (int)x, cy = (int)y, n = (int)size;
  int left[2][2] = {{cx - 1, cy + n}, {cx - 1, cy + n - 1}}, top[3][2] = {{cx + n, cy - 1}, {cx + n - 1, cy - 1}, {cx - 1, cy - 1}};
  cats_hevc__mv a = cats_hevc__b_group(p, (const int (*)[2])left, 2, list, 0), b, zero = {0, 0, 1};
  unsigned count = 0;
  if (!a.valid)a = cats_hevc__b_group(p, (const int (*)[2])left, 2, list, 1);
  b = cats_hevc__b_group(p, (const int (*)[2])top, 3, list, 0);
  if (!a.valid) {
    a = b;
    b = cats_hevc__b_group(p, (const int (*)[2])top, 3, list, 1);
  }
  if (a.valid)pred[count++] = a;
  if (b.valid && (!a.valid || !cats_hevc__mv_equal(a, b)))pred[count++] = b;
  if ((p->tmvp_ld || p->tmvp_future) && count < 2) {
    cats_hevc__mv t = cats_hevc__tmvp_b_v1582(p, x, y, size, list);
    if (t.valid)pred[count++] = t;
  }
  while (count < 2)pred[count++] = zero;
}
/* Geometry-aware two-active-L0 spatial AMVP. Map units match the
 * existing mixed-CU path (quarter luma samples, 1-based distance). */
static void cats_hevc__p_predictors_v1577(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned size, unsigned ref, cats_hevc__mv pred[2])
{
  cats_hevc__mv merge;
  if (p->ref_distance != 3) {
    unsigned i;
    cats_hevc__large_candidates_v1573(p, x, y, size, pred, &merge);
    if (!p->qpel)for (i = 0; i < 2; i++) {
        pred[i].x *= 4;
        pred[i].y *= 4;
      }
  } else {
    int cx = (int)x, cy = (int)y, n = (int)size;
    unsigned i, count = 0, d = ref + 1;
    cats_hevc__mv left[2] = {cats_hevc__mv_at(p, cx - 1, cy + n), cats_hevc__mv_at(p, cx - 1, cy + n - 1)};
    cats_hevc__mv top[3] = {cats_hevc__mv_at(p, cx + n, cy - 1), cats_hevc__mv_at(p, cx + n - 1, cy - 1), cats_hevc__mv_at(p, cx - 1, cy - 1)};
    cats_hevc__mv a = {0, 0, 0}, b = {0, 0, 0}, zero = {0, 0, 1};
    for (i = 0; i < 2; i++)if (left[i].valid == d) {
        a = left[i];
        break;
      }
    if (!a.valid)for (i = 0; i < 2; i++)if (left[i].valid) {
          a = cats_hevc__scale_ref_mv(left[i], d);
          break;
        }
    for (i = 0; i < 3; i++)if (top[i].valid == d) {
        b = top[i];
        break;
      }
    if (!a.valid) {
      a = b;
      b.valid = 0;
      for (i = 0; i < 3; i++)if (top[i].valid) {
          b = cats_hevc__scale_ref_mv(top[i], d);
          break;
        }
    }
    if (a.valid)pred[count++] = a;
    if (b.valid && (!a.valid || !cats_hevc__mv_equal(a, b)))pred[count++] = b;
    if (p->tmvp_refs && count < 2) {
      cats_hevc__mv t = cats_hevc__tmvp_ref_v1581(p, x, y, size, d);
      if (t.valid)pred[count++] = t;
    }
    while (count < 2)pred[count++] = zero;
  }
}
/* v1578: the slice header signals MaxNumMergeCand=1, with TMVP off.
 * A1, B1, B0, A0, B2 are tested in normative order. The causal maps
 * contain only already-coded neighbors; all predictions are 2Nx2N.
 * The zero padding entry is L0[0] for P and L0[0]+L1[0] for B. */
static unsigned cats_hevc__merge_first_v1578(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, cats_hevc__mv v[2], unsigned *spatial)
{
  int cx = (int)x, cy = (int)y, q = (int)n;
  int xy[5][2] = {{cx - 1, cy + q - 1}, {cx + q - 1, cy - 1}, {cx + q, cy - 1}, {cx - 1, cy + q}, {cx - 1, cy - 1}};
  cats_hevc__mv zero = {0, 0, 1}, none = {0, 0, 0};
  unsigned i;
  *spatial = 0;
  v[0] = zero;
  v[1] = none;
  for (i = 0; i < 5; i++) {
    if (p->b_slice) {
      cats_hevc__mv a = cats_hevc__b_mv_at(p, xy[i][0], xy[i][1], 0), b = cats_hevc__b_mv_at(p, xy[i][0], xy[i][1], 1);
      if (a.valid || b.valid) {
        v[0] = a;
        v[1] = b;
        *spatial = 1;
        return a.valid ? (b.valid ? 2u : 0u) : 1u;
      }
    } else {
      cats_hevc__mv a = cats_hevc__mv_at(p, xy[i][0], xy[i][1]);
      if (a.valid) {
        unsigned r = p->ref_distance == 3 ? a.valid - 1u : 0u;
        if (!p->qpel && p->ref_distance != 3) {
          a.x *= 4;
          a.y *= 4;
        }
        a.valid = r + 1;
        v[0] = v[1] = none;
        v[r] = a;
        *spatial = 1;
        return r;
      }
    }
  }
  if (p->b_slice) {
    v[1] = zero;
    v[1].valid = 2;
    return 2;
  }
  return 0;
}
/* H.265 spatial merge list (2Nx2N, one slice/tile, parallel merge
 * level 2; temporal candidate optional from v1580). Duplicate tests are position-specific,
 * not an all-pairs deduplication. Preserve the normative list order. */
typedef struct {
  cats_hevc__mv v[2];
  unsigned dir, kind;
} cats_hevc__merge_entry_v1579;
static int cats_hevc__merge_equal_v1579(const cats_hevc__merge_entry_v1579 *a, const cats_hevc__merge_entry_v1579 *b)
{
  unsigned k;
  for (k = 0; k < 2; k++)if (a->v[k].valid != b->v[k].valid || (a->v[k].valid && !cats_hevc__mv_equal(a->v[k], b->v[k])))return 0;
  return 1;
}
static void cats_hevc__merge_list_wh_v1590(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h, unsigned excluded, cats_hevc__merge_entry_v1579 out[5])
{
  int cx = (int)x, cy = (int)y, qw = (int)w, qh = (int)h;
  int xy[5][2] = {{cx - 1, cy + qh - 1}, {cx + qw - 1, cy - 1}, {cx + qw, cy - 1}, {cx - 1, cy + qh}, {cx - 1, cy - 1}};
  cats_hevc__merge_entry_v1579 at[5];
  unsigned avail[5] = {0}, i, count = 0, orig, zero = 0;
  static const unsigned pair[12][2] = {{0, 1}, {1, 0}, {0, 2}, {2, 0}, {1, 2}, {2, 1}, {0, 3}, {3, 0}, {1, 3}, {3, 1}, {2, 3}, {3, 2}};
  memset(at, 0, sizeof(at));
  memset(out, 0, 5 * sizeof(*out));
  for (i = 0; i < 5; i++) {
    cats_hevc__merge_entry_v1579 *a = &at[i];
    if (excluded & (1u << i))continue;
    if (p->b_slice) {
      a->v[0] = cats_hevc__b_mv_at(p, xy[i][0], xy[i][1], 0);
      a->v[1] = cats_hevc__b_mv_at(p, xy[i][0], xy[i][1], 1);
    } else {
      cats_hevc__mv v = cats_hevc__mv_at(p, xy[i][0], xy[i][1]);
      if (v.valid) {
        unsigned r = p->ref_distance == 3 ? v.valid - 1u : 0u;
        if (!p->qpel && p->ref_distance != 3) {
          v.x *= 4;
          v.y *= 4;
        }
        v.valid = r + 1;
        a->v[r] = v;
      }
    }
    avail[i] = a->v[0].valid || a->v[1].valid;
    a->dir = a->v[0].valid ? (a->v[1].valid ? 2u : 0u) : 1u;
    a->kind = 1;
  }
  for (i = 0; i < 5; i++) {
    if (!avail[i])continue;
    if (i == 1 && avail[0] && cats_hevc__merge_equal_v1579(&at[i], &at[0]))continue;
    if (i == 2 && avail[1] && cats_hevc__merge_equal_v1579(&at[i], &at[1]))continue;
    if (i == 3 && avail[0] && cats_hevc__merge_equal_v1579(&at[i], &at[0]))continue;
    if (i == 4 && (count == 4 || (avail[0] && cats_hevc__merge_equal_v1579(&at[i], &at[0])) || (avail[1] && cats_hevc__merge_equal_v1579(&at[i], &at[1]))))continue;
    out[count++] = at[i];
  }
  if ((p->tmvp_ld || p->tmvp_future) && p->b_slice && count < 5) {
    cats_hevc__mv a = p->tmvp_future ? cats_hevc__tmvp_future_v1582_wh_v1589(p, x, y, w, h, 0) : cats_hevc__tmvp_ld_v1582_wh_v1589(p, x, y, w, h, 0),
                  b = p->tmvp_future ? cats_hevc__tmvp_future_v1582_wh_v1589(p, x, y, w, h, 1) : cats_hevc__tmvp_ld_v1582_wh_v1589(p, x, y, w, h, 1);
    if (a.valid || b.valid) {
      out[count].v[0] = a;
      out[count].v[1] = b;
      out[count].dir = a.valid ? (b.valid ? 2u : 0u) : 1u;
      out[count++].kind = 3;
    }
  } else if (p->tmvp && count < 5) {
    cats_hevc__mv t = cats_hevc__tmvp_v1580_wh_v1589(p, x, y, w, h);
    if (t.valid) {
      if (!p->qpel) {
        t.x *= 4;
        t.y *= 4;
      }
      t.valid = 1;
      out[count].v[0] = t;
      out[count].dir = 0;
      out[count++].kind = 3;
    }
  }
  orig = count;
  /* L0/L1 refer to distinct POCs for the supported B configurations,
   * so combining valid lists cannot duplicate a single reference. */
  if (p->b_slice)for (i = 0; i < orig * (orig - 1u) && count < 5; i++) {
      unsigned a = pair[i][0], b = pair[i][1];
      if (out[a].v[0].valid && out[b].v[1].valid) {
        out[count].v[0] = out[a].v[0];
        out[count].v[1] = out[b].v[1];
        out[count].dir = 2;
        out[count++].kind = 2;
      }
    }
  while (count < 5) {
    cats_hevc__merge_entry_v1579 *a = &out[count++];
    a->kind = 0;
    if (p->b_slice) {
      a->dir = 2;
      a->v[0].valid = 1;
      a->v[1].valid = 2;
    } else {
      unsigned r = p->ref_distance == 3 && zero == 1 ? 1u : 0u;
      a->dir = r;
      a->v[r].valid = r + 1;
    }
    ++zero;
  }
}
static void cats_hevc__merge_list_v1579(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, cats_hevc__merge_entry_v1579 out[5])
{
  cats_hevc__merge_list_wh_v1590(p, x, y, n, n, 0, out);
}
/* Generate native P/B motion compensation;
 * retain internal precision until weighted or unweighted Bi averaging. */
static void cats_hevc__inter_pred4_v1577(const cats_hevc__picture *p, unsigned plane, unsigned x, unsigned y, unsigned dir, const cats_hevc__mv v[2], int pred[16])
{
  unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420, stride = p->cw >> sx, i;
  int a[16] = {0}, b[16] = {0}, ax = v[0].x * (plane && !sx ? 2 : 1), ay = v[0].y * (plane && !sy ? 2 : 1), bx = v[1].x * (plane && !sx ? 2 : 1), by = v[1].y * (plane && !sy ? 2 : 1);
  if (!p->b_slice) {
    const uint16_t *ref = dir ? p->alt_ref[plane] : p->ref[plane];
    if (p->weighted_p && p->wp_active) {
      cats_hevc__qpel_internal_v1525(ref, stride, p->ch >> sy, x, y, 4, plane != 0, p->depth, dir ? bx : ax, dir ? by : ay, a);
      for (i = 0; i < 16; i++)pred[i] = cats_hevc__wp_uni_v1534(a[i], p->wp.w[dir][plane], p->wp.o[dir][plane], p->depth, p->wp.denom[plane != 0]);
    } else cats_hevc__qpel_predict(ref, stride, p->ch >> sy, x, y, 4, plane != 0, p->depth, dir ? bx : ax, dir ? by : ay, pred);
  } else if (p->weighted_b && p->wp_active) {
    if (dir != 1)cats_hevc__qpel_internal_v1525(p->ref[plane], stride, p->ch >> sy, x, y, 4, plane != 0, p->depth, ax, ay, a);
    if (dir != 0)cats_hevc__qpel_internal_v1525(p->alt_ref[plane], stride, p->ch >> sy, x, y, 4, plane != 0, p->depth, bx, by, b);
    for (i = 0; i < 16; i++)pred[i] = dir == 2 ? cats_hevc__wp_bi_v1534(a[i], b[i], p->wp.w[0][plane], p->wp.w[1][plane], p->wp.o[0][plane], p->wp.o[1][plane], p->depth, p->wp.denom[plane != 0]) :
                                        cats_hevc__wp_uni_v1534(dir ? b[i] : a[i], p->wp.w[dir][plane], p->wp.o[dir][plane], p->depth, p->wp.denom[plane != 0]);
  } else if (dir == 2) {
    unsigned shift = 15 - p->depth;
    cats_hevc__qpel_internal_v1525(p->ref[plane], stride, p->ch >> sy, x, y, 4, plane != 0, p->depth, ax, ay, a);
    cats_hevc__qpel_internal_v1525(p->alt_ref[plane], stride, p->ch >> sy, x, y, 4, plane != 0, p->depth, bx, by, b);
    for (i = 0; i < 16; i++)pred[i] = cats_hevc__clip_sample(cats_hevc__sar(a[i] + b[i] + (1 << (shift - 1)), shift), p->depth);
  } else cats_hevc__qpel_predict(dir ? p->alt_ref[plane] : p->ref[plane], stride, p->ch >> sy, x, y, 4, plane != 0, p->depth, dir ? bx : ax, dir ? by : ay, pred);
}
static unsigned cats_hevc__inter_big_coeff_v1577(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned dir, const cats_hevc__mv v[2], cats_hevc__intra_big_v1576 *a, unsigned force_skip)
{
  unsigned plane, part, i, j, u, k, total = 0;
  memset(a, 0, sizeof(*a));
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420, sz = n >> sx, parts = plane && p->format == CATS_HEVC_422 ? 2u : 1u;
    unsigned stride = p->cw >> sx, w = p->cfg->width >> sx, px = x >> sx;
    int qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
    for (part = 0; part < parts; part++) {
      unsigned py = (y >> sy) + part * sz, slot = plane + 2 * part;
      int pred[1024], res[1024], rec[1024];
      for (j = 0; j < sz; j += 4)for (i = 0; i < sz; i += 4) {
          int block[16];
          cats_hevc__inter_pred4_v1577(p, plane, px + i, py + j, dir, v, block);
          for (k = 0; k < 4; k++)for (u = 0; u < 4; u++)pred[(j + k) * sz + i + u] = block[k * 4 + u];
        }
      for (j = 0; j < sz; j++)for (i = 0; i < sz; i++)res[j * sz + i] = (int)cats_hevc__sample(p->src[plane], (size_t)(py + j) * w + px + i, p->depth) - pred[j * sz + i];
      if (force_skip)memset(rec, 0, sz * sz * sizeof(*rec));
      else if (sz == 4) {
        cats_hevc__quant_reconstruct(res, a->coeff[slot], rec, qp, plane ? (sy ? 1u : 2u) : 0u, p->depth, 0, 0);
        for (i = 0; i < 16; i++)a->nz[slot] += a->coeff[slot][i] != 0;
      } else a->nz[slot] = cats_hevc__quant_big_v1575(res, a->coeff[slot], rec, qp, plane ? (sy ? 1u : 2u) : 0u, p->depth, sz);
      for (j = 0; j < sz; j++)for (i = 0; i < sz; i++)p->rec[plane][(size_t)(py + j) * stride + px + i] = cats_hevc__clip_sample(pred[j * sz + i] + rec[j * sz + i], p->depth);
      total += a->nz[slot];
    }
  }
  return total;
}
static int cats_hevc__inter_header_v1585(cats_hevc__cabac *c, cats_hevc__ctx *s, unsigned n, unsigned skip_ctx, const cats_hevc__inter_mode *m, unsigned total)
{
  cats_hevc__bin(c, &s->bypass, 0);
  cats_hevc__bin(c, &s->skip[skip_ctx], m->skip);
  if (m->skip) {
    cats_hevc__merge_idx_v1579(c, s, m->mvp1);
    return 0;
  }
  cats_hevc__bin(c, &s->pred_mode, 0);
  cats_hevc__bin(c, &s->part, 1);
  cats_hevc__bin(c, &s->merge, m->merge);
  if (m->merge)cats_hevc__merge_idx_v1579(c, s, m->mvp1);
  if (!m->merge) {
    if (s->b_slice) {
      cats_hevc__bin(c, &s->b_dir[s->ctu64_b ? (n == 8 ? 4 : n == 16 ? 0 : n == 32 ? 2 : 3) : (n == 8 ? 0 : n == 16 ? 2 : 3)], m->code == 2);
      if (m->code != 2)cats_hevc__bin(c, &s->b_dir[1], m->code == 1);
      if (m->code != 1) {
        cats_hevc__mvd(c, s, m->dx, m->dy);
        cats_hevc__bin(c, &s->mvp, m->mvp);
      }
      if (m->code != 0) {
        cats_hevc__mvd(c, s, m->dx1, m->dy1);
        cats_hevc__bin(c, &s->mvp, m->mvp1);
      }
    } else {
      if (s->two_refs)cats_hevc__bin(c, &s->ref_idx, m->code);
      cats_hevc__mvd(c, s, m->code ? m->dx1 : m->dx, m->code ? m->dy1 : m->dy);
      cats_hevc__bin(c, &s->mvp, m->code ? m->mvp1 : m->mvp);
    }
    cats_hevc__bin(c, &s->root_cbf, total != 0);
    if (!total)return 0;
  } /* non-skip 2Nx2N merge infers root CBF=1 */
  return 1;
}
static size_t cats_hevc__inter_big_bins_v1577(cats_hevc__cabac *c, cats_hevc__ctx *s, const cats_hevc__intra_big_v1576 *a,
    unsigned n, unsigned format, unsigned skip_ctx, const cats_hevc__inter_mode *m, unsigned total)
{
  unsigned k, cs;
  size_t count = 0;
  if (!cats_hevc__inter_header_v1585(c, s, n, skip_ctx, m, total))return 0;
  {
    unsigned child, nchild = n == 64 ? 4u : 1u, edge = n == 64 ? 32u : n, cb = 0, cr = 0;
    cs = (format == CATS_HEVC_420 || format == CATS_HEVC_422) ? edge / 2 : edge;
    if (n == 64 && format != CATS_HEVC_400) {
      for (child = 0; child < 4; child++) {
        cb |= a[child].nz[1] | a[child].nz[3];
        cr |= a[child].nz[2] | a[child].nz[4];
      }
      cats_hevc__bin(c, &s->cbfc, cb != 0);
      cats_hevc__bin(c, &s->cbfc, cr != 0);
    }
    for (child = 0; child < nchild; child++) {
      const cats_hevc__intra_big_v1576 *t = a + child;
      uint8_t *chctx = n == 64 ? &s->cbfc_child : &s->cbfc;
      cats_hevc__bin(c, edge == 8 ? &s->split_tu8 : edge == 16 ? &s->split_tu16 : &s->split_tu32, 0);
      if (format != CATS_HEVC_400) {
        if (n != 64 || cb) {
          cats_hevc__bin(c, chctx, t->nz[1] != 0);
          if (format == CATS_HEVC_422)cats_hevc__bin(c, chctx, t->nz[3] != 0);
        }
        if (n != 64 || cr) {
          cats_hevc__bin(c, chctx, t->nz[2] != 0);
          if (format == CATS_HEVC_422)cats_hevc__bin(c, chctx, t->nz[4] != 0);
        }
      }
      if (n == 64 || t->nz[1] || t->nz[2] || t->nz[3] || t->nz[4])cats_hevc__bin(c, n == 64 ? &s->cbfy : &s->cbfy_root, t->nz[0] != 0);
      if (t->nz[0])count += cats_hevc__residual_big_v1575(c, &s->residual, t->coeff[0], 0, edge);
      for (k = 1; k < 5; k++) {
        unsigned slot = k == 1 ? 1 : k == 2 ? 3 : k == 3 ? 2 : 4;
        if (!t->nz[slot])continue;
        if (cs == 4)count += cats_hevc__tu_residual_v1537(c, s, t->coeff[slot], t->nz[slot], 0, 1, 0, 1);
        else count += cats_hevc__residual_big_v1575(c, &s->residual, t->coeff[slot], 1, cs);
      }
    }
  }
  return count;
}
/* Packed Morton coefficient storage. A 64 root has an inferred split;
 * every other node either owns a square TU or has four children. */
typedef struct {
  int coeff[3][4096];
  unsigned nz[85][5];
  uint8_t split[85], db[64];
  unsigned sizes[3];
  unsigned nz4[64][12], size4;
} cats_hevc__mixed_tu_v1585;
static void cats_hevc__mixed_store_v1585(cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned ox, unsigned oy, unsigned n, unsigned format, const cats_hevc__intra_big_v1576 *a)
{
  unsigned k, cs = (format == CATS_HEVC_420 || format == CATS_HEVC_422) ? n / 2 : n, off = cats_hevc__tu_offset_v1575(ox, oy);
  t->split[idx] = 0;
  memcpy(t->nz[idx], a->nz, sizeof(a->nz));
  for (k = 0; k < 5; k++)if (a->nz[k]) {
      unsigned plane = k > 2 ? k - 2 : k, sz = k ? cs : n;
      memcpy(t->coeff[plane] + off + (k > 2 ? cs*cs : 0), a->coeff[k], sz * sz * sizeof(int));
    }
}
/* An 8x8 split has four luma TUs, and either four full-resolution
 * chroma TUs per plane or one/two shared subsampled chroma TUs.
 * Keep the latter at their parent; they are emitted after the fourth luma TU. */
static void cats_hevc__mixed_split8_v1586(cats_hevc__picture *p, cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned dir, const cats_hevc__mv v[2], const cats_hevc__intra_big_v1576 *a)
{
  unsigned plane, k, i, j, off = cats_hevc__tu_offset_v1575(ox, oy),*nz = t->nz4[off / 64];
  memset(nz, 0, 12 * sizeof(*nz));
  memset(t->nz[idx], 0, 5 * sizeof(unsigned));
  t->split[idx] = 1;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444;
    unsigned stride = p->cw >> sx, w = p->cfg->width >> sx;
    unsigned base = plane == 0 ? 0 : plane == 1 ? 4 : p->format == CATS_HEVC_444 ? 8 : p->format == CATS_HEVC_422 ? 6 : 5;
    int qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
    if (sx) {
      unsigned parts = p->format == CATS_HEVC_422 ? 2u : 1u;
      for (k = 0; k < parts; k++) {
        unsigned slot = plane + 2 * k;
        nz[base + k] = t->nz[idx][slot] = a->nz[slot];
        memcpy(t->coeff[plane] + off + k * 16, a->coeff[slot], 16 * sizeof(int));
      }
      continue; /* reconstruction of the shared chroma TUs is unchanged */
    }
    for (k = 0; k < 4; k++) {
      unsigned px = x + (k & 1) * 4, py = y + (k >> 1) * 4;
      int pred[16], res[16], rec[16],*coeff = t->coeff[plane] + off + 16 * k;
      cats_hevc__inter_pred4_v1577(p, plane, px, py, dir, v, pred);
      for (j = 0; j < 4; j++)for (i = 0; i < 4; i++)res[j * 4 + i] = (int)cats_hevc__sample(p->src[plane], (size_t)(py + j) * w + px + i, p->depth) - pred[j * 4 + i];
      cats_hevc__quant_reconstruct(res, coeff, rec, qp, plane ? 2u : 0u, p->depth, 1, 0);
      for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
          unsigned at = j * 4 + i;
          nz[base + k] += coeff[at] != 0;
          p->rec[plane][(size_t)(py + j)*stride + px + i] = cats_hevc__clip_sample(pred[at] + rec[at], p->depth);
        }
      t->nz[idx][plane] += nz[base + k];
    }
  }
}
static size_t cats_hevc__mixed_split8_bins_v1586(cats_hevc__cabac *c, cats_hevc__ctx *s, const cats_hevc__mixed_tu_v1585 *t, unsigned off, unsigned dep, unsigned format, unsigned parent_cb, unsigned parent_cr)
{
  const unsigned *nz = t->nz4[off / 64];
  unsigned k, cb = 0, cr = 0, mid = format == CATS_HEVC_444 ? 8 : format == CATS_HEVC_422 ? 6 : 5;
  size_t count = 0;
  uint8_t *ctx = cats_hevc__large_cbfc_v1573(s, dep);
  if (format == CATS_HEVC_444) {
    for (k = 0; k < 4; k++) {
      cb |= nz[4 + k];
      cr |= nz[8 + k];
    }
    if (parent_cb)cats_hevc__bin(c, ctx, cb != 0);
    if (parent_cr)cats_hevc__bin(c, ctx, cr != 0);
  } else if (format != CATS_HEVC_400) {
    if (parent_cb) {
      cats_hevc__bin(c, ctx, nz[4] != 0);
      if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[5] != 0);
    }
    if (parent_cr) {
      cats_hevc__bin(c, ctx, nz[mid] != 0);
      if (format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[7] != 0);
    }
  }
  for (k = 0; k < 4; k++) {
    if (format == CATS_HEVC_444) {
      uint8_t *child = cats_hevc__large_cbfc_v1573(s, dep + 1);
      if (cb)cats_hevc__bin(c, child, nz[4 + k] != 0);
      if (cr)cats_hevc__bin(c, child, nz[8 + k] != 0);
    }
    cats_hevc__bin(c, &s->cbfy, nz[k] != 0);
    if (nz[k])count += cats_hevc__tu_residual_v1537(c, s, t->coeff[0] + off + 16 * k, nz[k], s->rect_lossless, 0, 0, 1);
    if (format == CATS_HEVC_444) {
      if (nz[4 + k])count += cats_hevc__tu_residual_v1537(c, s, t->coeff[1] + off + 16 * k, nz[4 + k], s->rect_lossless, 1, 0, 1);
      if (nz[8 + k])count += cats_hevc__tu_residual_v1537(c, s, t->coeff[2] + off + 16 * k, nz[8 + k], s->rect_lossless, 1, 0, 1);
    }
  }
  if (format == CATS_HEVC_420 || format == CATS_HEVC_422) {
    unsigned plane, parts = format == CATS_HEVC_422 ? 2u : 1u;
    for (plane = 1; plane <= 2; plane++)for (k = 0; k < parts; k++) {
        unsigned z = nz[(plane == 1 ? 4 : mid) + k];
        if (z)count += cats_hevc__tu_residual_v1537(c, s, t->coeff[plane] + off + 16 * k, z, s->rect_lossless, 1, 0, 1);
      }
  }
  return count;
}
static size_t cats_hevc__mixed_bins_v1585(cats_hevc__cabac *c, cats_hevc__ctx *s, cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned x, unsigned y, unsigned n, unsigned dep, unsigned format, unsigned parent_cb, unsigned parent_cr)
{
  const unsigned *nz = t->nz[idx];
  unsigned k, cb = nz[1] | nz[3], cr = nz[2] | nz[4], cs = (format == CATS_HEVC_420 || format == CATS_HEVC_422) ? n / 2 : n, off = cats_hevc__tu_offset_v1575(x, y);
  uint8_t *ctx = cats_hevc__large_cbfc_v1573(s, dep);
  size_t count = 0;
  if (s->tu8 && n <= 32)cats_hevc__bin(c, n == 8 ? &s->split_tu8 : n == 16 ? &s->split_tu16 : &s->split_tu32, t->split[idx]);
  if (n == 8 && t->split[idx])return cats_hevc__mixed_split8_bins_v1586(c, s, t, off, dep, format, parent_cb, parent_cr);
  if (format != CATS_HEVC_400) {
    if (parent_cb) {
      cats_hevc__bin(c, ctx, t->split[idx] ? cb != 0 : nz[1] != 0);
      if (!t->split[idx] && format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[3] != 0);
    }
    if (parent_cr) {
      cats_hevc__bin(c, ctx, t->split[idx] ? cr != 0 : nz[2] != 0);
      if (!t->split[idx] && format == CATS_HEVC_422)cats_hevc__bin(c, ctx, nz[4] != 0);
    }
  }
  if (t->split[idx]) {
    for (k = 0; k < 4; k++)count += cats_hevc__mixed_bins_v1585(c, s, t, 4 * idx + 1 + k, x + (k & 1) * n / 2, y + (k >> 1) * n / 2, n / 2, dep + 1, format, cb != 0, cr != 0);
    return count;
  }
  if (dep || cb || cr)cats_hevc__bin(c, dep ? &s->cbfy : &s->cbfy_root, nz[0] != 0);
  if (nz[0])count += cats_hevc__residual_big_v1575(c, &s->residual, t->coeff[0] + off, 0, n);
  for (k = 1; k < 5; k++) {
    unsigned slot = k == 1 ? 1 : k == 2 ? 3 : k == 3 ? 2 : 4, plane = slot > 2 ? slot - 2 : slot;
    int *coeff = t->coeff[plane] + off + (slot > 2 ? cs*cs : 0);
    if (!nz[slot])continue;
    if (cs == 4)count += cats_hevc__tu_residual_v1537(c, s, coeff, nz[slot], 0, 1, 0, 1);
    else count += cats_hevc__residual_big_v1575(c, &s->residual, coeff, 1, cs);
  }
  return count;
}
static uint64_t cats_hevc__mixed_sse_v1585(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n)
{
  unsigned i, j;
  uint64_t err = 0;
  for (j = 0; j < n; j += 8)for (i = 0; i < n; i += 8)err += cats_hevc__cu_sse(p, x + i, y + j);
  return err;
}
/* Local comparison uses cloned CU-entry CABAC state. The whole chosen
 * tree is compared against the original candidate in full CU context. */
static uint64_t cats_hevc__mixed_cost_v1585(cats_hevc__picture *p, cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned ox, unsigned oy, unsigned n, unsigned dep, uint64_t err, uint64_t lambda)
{
  cats_hevc__cabac c = p->cabac;
  cats_hevc__ctx ctx = p->ctx;
  p->trial.n = 0;
  p->trial.used = 0;
  c.b = &p->trial;
  (void)cats_hevc__mixed_bins_v1585(&c, &ctx, t, idx, ox, oy, n, dep, p->format, 1, 1);
  if (p->trial.bad) {
    p->cabac.b->bad = 1;
    return UINT64_MAX;
  }
  return err + lambda * (c.read_bits - p->cabac.read_bits);
}
static void cats_hevc__mixed_build_v1585(cats_hevc__picture *p, cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned n, unsigned dep, unsigned dir, const cats_hevc__mv v[2], uint64_t lambda)
{
  cats_hevc__intra_big_v1576 a;
  unsigned k, j;
  uint64_t leaf = UINT64_MAX, split;
  if (n <= 32) {
    (void)cats_hevc__inter_big_coeff_v1577(p, x, y, n, dir, v, &a, 0);
    cats_hevc__mixed_store_v1585(t, idx, ox, oy, n, p->format, &a);
    /* Restrict the deepest 4:4:4 tree for decoder interoperability.
     * 4x4 TU remains available in CU8/16/32. */
    if (n == 8 && (p->mixed_tu < 2 || (p->format == CATS_HEVC_444 && dep >= 3)))return;
    leaf = cats_hevc__mixed_cost_v1585(p, t, idx, ox, oy, n, dep, cats_hevc__mixed_sse_v1585(p, x, y, n), lambda);
    if (n == 8) {
      cats_hevc__mixed_split8_v1586(p, t, idx, x, y, ox, oy, dir, v, &a);
      split = cats_hevc__mixed_cost_v1585(p, t, idx, ox, oy, n, dep, cats_hevc__mixed_sse_v1585(p, x, y, n), lambda);
      if (leaf <= split) {
        (void)cats_hevc__inter_big_coeff_v1577(p, x, y, n, dir, v, &a, 0);
        cats_hevc__mixed_store_v1585(t, idx, ox, oy, n, p->format, &a);
      }
      return;
    }
  }
  t->split[idx] = 1;
  memset(t->nz[idx], 0, sizeof(t->nz[idx]));
  for (k = 0; k < 4; k++) {
    unsigned dx = (k & 1) * n / 2, dy = (k >> 1) * n / 2, child = 4 * idx + 1 + k;
    cats_hevc__mixed_build_v1585(p, t, child, x + dx, y + dy, ox + dx, oy + dy, n / 2, dep + 1, dir, v, lambda);
    for (j = 0; j < 5; j++)t->nz[idx][j] += t->nz[child][j];
  }
  if (n == 64)return;
  split = cats_hevc__mixed_cost_v1585(p, t, idx, ox, oy, n, dep, cats_hevc__mixed_sse_v1585(p, x, y, n), lambda);
  if (leaf <= split) {
    (void)cats_hevc__inter_big_coeff_v1577(p, x, y, n, dir, v, &a, 0);
    cats_hevc__mixed_store_v1585(t, idx, ox, oy, n, p->format, &a);
  }
}
static void cats_hevc__mixed_maps_v1585(cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned x, unsigned y, unsigned n, unsigned root)
{
  unsigned i, j;
  if (t->split[idx]) {
    if (n == 8) {
      const unsigned *nz = t->nz4[cats_hevc__tu_offset_v1575(x, y) / 64];
      unsigned at = (y / 8) * (root / 8) + x / 8;
      t->db[at] = 0;
      for (i = 0; i < 4; i++)if (nz[i])t->db[at] |= (uint8_t)(1u << i);
      t->size4 += 4;
      return;
    }
    for (i = 0; i < 4; i++)cats_hevc__mixed_maps_v1585(t, 4 * idx + 1 + i, x + (i & 1) * n / 2, y + (i >> 1) * n / 2, n / 2, root);
    return;
  }
  ++t->sizes[n == 8 ? 0 : n == 16 ? 1 : 2];
  for (j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++) {
      unsigned at = (y / 8 + j) * (root / 8) + x / 8 + i;
      t->db[at] = (uint8_t)((t->nz[idx][0] ? 15u : 0u) | (i ? 32u : 0u) | (j ? 64u : 0u));
    }
}

/* v1587: explicit symmetric PUs with independent reference and MV
 * choices. Virtual first-PU motion state makes the second PU's spatial
 * AMVP normative without modifying the committed map during trials. */
typedef struct {
  unsigned dir, merge_kind;
  cats_hevc__mv v[2];
  cats_hevc__inter_mode m;
} cats_hevc__rect_part_v1587;
typedef struct {
  unsigned axis, temporal_mask;
  cats_hevc__rect_part_v1587 part[2];
} cats_hevc__rect_v1587;
/* Modes 0/1: symmetric; 2/3: narrow first; 4/5: narrow second.
 * CU16 AMP and CU8 symmetric shapes use the optional fine motion map. */
static unsigned cats_hevc__rect_cut_v1588(unsigned n, unsigned axis)
{
  return axis < 2 ? n / 2 : axis < 4 ? n / 4 : 3 * n / 4;
}
static cats_hevc__mv cats_hevc__rect_neighbor_v1587(const cats_hevc__picture *p, int cx, int cy, int x, int y, int n, unsigned axis, unsigned part, const cats_hevc__rect_part_v1587 *first, unsigned list)
{
  cats_hevc__mv v = {0, 0, 0};
  if (cx >= x && cy >= y && cx < x + n && cy < y + n) {
    if (part && ((axis & 1u) ? cx < x + (int)cats_hevc__rect_cut_v1588((unsigned)n, axis) : cy < y + (int)cats_hevc__rect_cut_v1588((unsigned)n, axis))) {
      if (p->b_slice)return first->v[list];
      return first->v[first->dir];
    }
    return v;
  }
  if (p->b_slice)return cats_hevc__b_mv_at(p, cx, cy, list);
  v = cats_hevc__mv_at(p, cx, cy);
  if (!p->qpel && p->ref_distance != 3) {
    v.x *= 4;
    v.y *= 4;
  }
  return v;
}
static cats_hevc__mv cats_hevc__rect_group_v1587(const cats_hevc__picture *p, const int (*xy)[2], unsigned count, int x, int y, int n, unsigned axis, unsigned part, const cats_hevc__rect_part_v1587 *first, unsigned list, unsigned scaled)
{
  cats_hevc__mv v = {0, 0, 0};
  unsigned i;
  for (i = 0; i < count; i++) {
    v = cats_hevc__rect_neighbor_v1587(p, xy[i][0], xy[i][1], x, y, n, axis, part, first, list);
    if (v.valid == list + 1)return v;
    if (scaled) {
      if (p->b_slice)v = cats_hevc__rect_neighbor_v1587(p, xy[i][0], xy[i][1], x, y, n, axis, part, first, 1 - list);
      if (v.valid) {
        if (p->b_slice && p->future_b)return cats_hevc__future_scale_v1528(v, list, p->future_distance, p->future_forward_distance);
        return cats_hevc__scale_ref_mv(v, list + 1);
      }
    }
  }
  v.valid = 0;
  return v;
}
static void cats_hevc__rect_pred_v1587(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned axis, unsigned part, const cats_hevc__rect_part_v1587 *first, unsigned list, cats_hevc__mv pred[2], unsigned *temporal_index)
{
  int cx = (int)x, cy = (int)y, s = (int)n, cut = (int)cats_hevc__rect_cut_v1588((unsigned)s, axis);
  int extent = part ? s - cut : cut, w = (axis & 1u) ? extent : s, h = (axis & 1u) ? s : extent;
  int px = cx + ((axis & 1u) && part ? cut : 0), py = cy + (!(axis & 1u) && part ? cut : 0);
  int left[2][2] = {{px - 1, py + h}, {px - 1, py + h - 1}}, top[3][2] = {{px + w, py - 1}, {px + w - 1, py - 1}, {px - 1, py - 1}};
  cats_hevc__mv a, b, zero = {0, 0, 1};
  unsigned count = 0;
  a = cats_hevc__rect_group_v1587(p, (const int (*)[2])left, 2, cx, cy, s, axis, part, first, list, 0);
  if (!a.valid && (p->b_slice || p->ref_distance == 3))a = cats_hevc__rect_group_v1587(p, (const int (*)[2])left, 2, cx, cy, s, axis, part, first, list, 1);
  b = cats_hevc__rect_group_v1587(p, (const int (*)[2])top, 3, cx, cy, s, axis, part, first, list, 0);
  if (!a.valid && (p->b_slice || p->ref_distance == 3)) {
    a = b;
    b = cats_hevc__rect_group_v1587(p, (const int (*)[2])top, 3, cx, cy, s, axis, part, first, list, 1);
  }
  if (a.valid)pred[count++] = a;
  if (b.valid && (!a.valid || !cats_hevc__mv_equal(a, b)))pred[count++] = b;
  *temporal_index = 2;
  if (p->rect_tmvp && p->tmvp && count < 2) {
    cats_hevc__mv t = {0, 0, 0};
    unsigned ux = (unsigned)px, uy = (unsigned)py, uw = (unsigned)w, uh = (unsigned)h;
    if (p->b_slice) {
      t = p->tmvp_future ? cats_hevc__tmvp_future_v1582_wh_v1589(p, ux, uy, uw, uh, list) : cats_hevc__tmvp_ld_v1582_wh_v1589(p, ux, uy, uw, uh, list);
    } else if (p->tmvp_refs && p->ref_distance == 3) {
      t = cats_hevc__tmvp_ref_v1581_wh_v1589(p, ux, uy, uw, uh, list + 1);
    } else {
      t = cats_hevc__tmvp_v1580_wh_v1589(p, ux, uy, uw, uh);
      if (!p->qpel) {
        t.x *= 4;
        t.y *= 4;
      }
    }
    if (t.valid) {
      *temporal_index = count;
      pred[count++] = t;
    }
  }
  while (count < 2)pred[count++] = zero;
}
static int cats_hevc__rect_header_v1587(cats_hevc__cabac *c, cats_hevc__ctx *s, unsigned n, unsigned skip_ctx, const cats_hevc__rect_v1587 *r, unsigned total)
{
  unsigned i;
  cats_hevc__bin(c, &s->bypass, s->rect_lossless);
  cats_hevc__bin(c, &s->skip[skip_ctx], 0);
  cats_hevc__bin(c, &s->pred_mode, 0);
  cats_hevc__bin(c, &s->part, 0);
  cats_hevc__bin(c, &s->part_rect, !(r->axis & 1u));
  if (n > 8 && s->amp) {
    cats_hevc__bin(c, &s->part_amp, r->axis < 2);
    if (r->axis >= 2)cats_hevc__ep(c, r->axis >= 4);
  }
  for (i = 0; i < 2; i++) {
    const cats_hevc__inter_mode *m = &r->part[i].m;
    unsigned dir = r->part[i].dir;
    cats_hevc__bin(c, &s->merge, m->merge);
    if (m->merge) {
      cats_hevc__merge_idx_v1579(c, s, m->mvp1);
      continue;
    }
    if (s->b_slice) {
      /* 8x4 / 4x8: inter_pred_idc has only the L0/L1 bin. */
      if (n > 8)cats_hevc__bin(c, &s->b_dir[s->ctu64_b ? (n == 16 ? 0 : n == 32 ? 2 : 3) : (n == 16 ? 2 : 3)], dir == 2);
      if (dir != 2)cats_hevc__bin(c, &s->b_dir[1], dir == 1);
      if (dir != 1) {
        cats_hevc__mvd(c, s, m->dx, m->dy);
        cats_hevc__bin(c, &s->mvp, m->mvp);
      }
      if (dir != 0) {
        cats_hevc__mvd(c, s, m->dx1, m->dy1);
        cats_hevc__bin(c, &s->mvp, m->mvp1);
      }
    } else {
      if (s->two_refs)cats_hevc__bin(c, &s->ref_idx, dir);
      cats_hevc__mvd(c, s, dir ? m->dx1 : m->dx, dir ? m->dy1 : m->dy);
      cats_hevc__bin(c, &s->mvp, dir ? m->mvp1 : m->mvp);
    }
  }
  cats_hevc__bin(c, &s->root_cbf, total != 0);
  return total != 0;
}
static uint64_t cats_hevc__rect_error_v1587(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h, const cats_hevc__rect_part_v1587 *r)
{
  unsigned plane, i, j, u, k;
  uint64_t err = 0;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420, stride = p->cfg->width >> sx;
    for (j = 0; j < (h >> sy); j += 4)for (i = 0; i < (w>>sx); i += 4) {
        int pred[16];
        unsigned px = (x >> sx) + i, py = (y >> sy) + j;
        cats_hevc__inter_pred4_v1577(p, plane, px, py, r->dir, r->v, pred);
        for (k = 0; k < 4 && j + k < (h>>sy); k++)for (u=0; u<4 && i + u < (w >> sx); u++) {
            int d = (int)cats_hevc__sample(p->src[plane], (size_t)(py + k) * stride + px + u, p->depth) - pred[k * 4 + u];
            err += (uint64_t)(d * d);
          }
      }
  }
  return err;
}
/* One short-term reference: keep both zero and center search candidates.
 * Multiple references: rank the native prediction error of up to 8 modes,
 * keep the best three unique modes per half before full CABAC/TU trials. */
static unsigned cats_hevc__rect_choices_v1587(cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h, cats_hevc__rect_part_v1587 out[3])
{
  static const unsigned choices[8][3] = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0, 1, 0}, {1, 0, 1}, {2, 1, 1}, {2, 1, 0}, {2, 0, 1}};
  cats_hevc__mv mv[2][2];
  uint16_t *recent[3];
  uint64_t scores[3] = {UINT64_MAX, UINT64_MAX, UINT64_MAX};
  unsigned l, r, count = 0, refs = p->b_slice || p->ref_distance == 3 ? 2u : 1u, oldq = p->qpel, oldlist = p->wp_list;
  memset(mv, 0, sizeof(mv));
  memcpy(recent, p->ref, sizeof(recent));
  if (p->b_slice)p->qpel = p->b_qpel;
  for (l = 0; l < refs; l++) {
    cats_hevc__mv zero = {0, 0, l + 1};
    mv[l][0] = zero;
    p->wp_list = l;
    memcpy(p->ref, l ? p->alt_ref : recent, sizeof(recent));
    if (w < 8 || h < 8) {
      cats_hevc__rect_part_v1587 q;
      uint64_t best = UINT64_MAX;
      int dx, dy, step, rad = (int)(p->search & ~1u) * 4;
      memset(&q, 0, sizeof(q));
      q.dir = l;
      q.v[l] = zero;
      mv[l][1] = zero;
      for (dy = -rad; dy <= rad; dy += 8)for (dx = -rad; dx <= rad; dx += 8) {
          uint64_t c;
          q.v[l].x = dx;
          q.v[l].y = dy;
          c = cats_hevc__rect_error_v1587(p, x, y, w, h, &q) + (uint64_t)(abs(dx) + abs(dy));
          if (c < best) {
            best = c;
            mv[l][1] = q.v[l];
          }
        }
      for (step = p->qpel ? 4 : 0; step; step /= 2) {
        cats_hevc__mv center = mv[l][1];
        for (dy = -step; dy <= step; dy += step)for (dx = -step; dx <= step; dx += step) {
            uint64_t c;
            q.v[l].x = center.x + dx;
            q.v[l].y = center.y + dy;
            if (abs(q.v[l].x) > rad || abs(q.v[l].y) > rad)continue;
            c = cats_hevc__rect_error_v1587(p, x, y, w, h, &q) + (uint64_t)(abs(q.v[l].x) + abs(q.v[l].y));
            if (c < best) {
              best = c;
              mv[l][1] = q.v[l];
            }
          }
      }
    } else {
      mv[l][1] = cats_hevc__motion_search(p, x + (w - 8) / 2, y + (h - 8) / 2);
      if (!p->qpel) {
        mv[l][1].x *= 4;
        mv[l][1].y *= 4;
      }
    }
    mv[l][1].valid = l + 1;
  }
  memcpy(p->ref, recent, sizeof(recent));
  p->qpel = oldq;
  p->wp_list = oldlist;
  for (r = 0; r < 8; r++) {
    cats_hevc__rect_part_v1587 q;
    uint64_t cost;
    unsigned pos, j;
    memset(&q, 0, sizeof(q));
    q.dir = choices[r][0];
    if (!p->b_slice && (q.dir >= refs || q.dir == 2))continue;
    if (w + h == 12 && q.dir == 2)continue;
    if ((choices[r][1] && !mv[0][1].x && !mv[0][1].y) || (choices[r][2] && !mv[1][1].x && !mv[1][1].y))continue;
    q.v[0] = mv[0][choices[r][1]];
    q.v[1] = mv[1][choices[r][2]];
    for (l = 0; l < 2; l++)if (q.dir == 1 - l)q.v[l].valid = 0;
    if (refs == 1) {
      out[count++] = q;
      continue;
    }
    cost = cats_hevc__rect_error_v1587(p, x, y, w, h, &q);
    for (pos = 0; pos < count; pos++)if (cost < scores[pos])break;
    if (pos >= 3)continue;
    if (count < 3)count++;
    for (j = count - 1; j > pos; j--) {
      scores[j] = scores[j - 1];
      out[j] = out[j - 1];
    }
    scores[pos] = cost;
    out[pos] = q;
  }
  return count;
}
/* Each rectangle has its own merge list. For the second partition the
 * internal A1 (vertical) or B1 (horizontal) is excluded, including AMP.
 * Rank the five normative entries, keeping two distinct predictions for
 * the full residual/CABAC search; explicit AMVP candidates remain intact. */
static unsigned cats_hevc__rect_merge_choices_v1590(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned w, unsigned h, unsigned excluded, cats_hevc__rect_part_v1587 out[2])
{
  cats_hevc__merge_entry_v1579 list[5];
  uint64_t score[2] = {UINT64_MAX, UINT64_MAX};
  unsigned i, j, k, count = 0;
  cats_hevc__merge_list_wh_v1590(p, x, y, w, h, excluded, list);
  for (i = 0; i < 5; i++) {
    cats_hevc__rect_part_v1587 q;
    uint64_t cost;
    for (j = 0; j < i; j++)if (cats_hevc__merge_equal_v1579(&list[i], &list[j]))break;
    if (j != i)continue;
    memset(&q, 0, sizeof(q));
    q.dir = list[i].dir;
    memcpy(q.v, list[i].v, sizeof(q.v));
    q.m.merge = 1;
    q.m.mvp1 = i;
    q.merge_kind = list[i].kind;
    /* A bi merge entry retains its normative index but small PUs
     * infer L0-only motion after merge selection. */
    if (w + h == 12 && q.dir == 2) {
      q.dir = 0;
      q.v[1].valid = 0;
    }
    cost = cats_hevc__rect_error_v1587(p, x, y, w, h, &q);
    for (j = 0; j < count && score[j] <= cost; j++) {}
    if (j >= 2)continue;
    if (count < 2)count++;
    for (k = count - 1; k > j; k--) {
      out[k] = out[k - 1];
      score[k] = score[k - 1];
    }
    out[j] = q;
    score[j] = cost;
  }
  return count;
}
/* Legacy rectangular mode splits TUs at PU boundaries. The v1595
 * cross-TU option below also evaluates a joined residual. */
/* CU16 AMP or CU8 symmetric PU cuts an 8x8 region in half. Luma/4:4:4 use independent
 * 4x4 TUs; subsampled chroma retains its shared 4x4 TU, composing
 * the predictor sample-by-sample before transforming the residual. */
static void cats_hevc__amp_split8_v1591(cats_hevc__picture *p, cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned root, const cats_hevc__rect_v1587 *r)
{
  unsigned plane, k, i, j, cut = cats_hevc__rect_cut_v1588(root, r->axis), vertical = r->axis & 1u;
  unsigned off = cats_hevc__tu_offset_v1575(ox, oy),*nz = t->nz4[off / 64];
  memset(nz, 0, 12 * sizeof(*nz));
  memset(t->nz[idx], 0, 5 * sizeof(unsigned));
  t->split[idx] = 1;
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420;
    unsigned stride = p->cw >> sx, w = p->cfg->width >> sx, base = plane == 0 ? 0 : plane == 1 ? 4 : p->format == CATS_HEVC_444 ? 8 : p->format == CATS_HEVC_422 ? 6 : 5;
    unsigned nx = (8u >> sx) / 4, ny = (8u >> sy) / 4;
    int qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
    for (k = 0; k < nx * ny; k++) {
      unsigned bx = (k % nx) * 4, by = (k / nx) * 4, px = (x >> sx) + bx, py = (y >> sy) + by;
      int pred[2][16], res[16], rec[16],*coef = t->coeff[plane] + off + 16 * k;
      for (i = 0; i < 2; i++)cats_hevc__inter_pred4_v1577(p, plane, px, py, r->part[i].dir, r->part[i].v, pred[i]);
      for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
          unsigned a = j * 4 + i, part = vertical ? ox + ((bx + i) << sx)>=cut : oy + ((by + j) << sy) >= cut;
          res[a] = (int)cats_hevc__sample(p->src[plane], (size_t)(py + j) * w + px + i, p->depth) - pred[part][a];
        }
      if (p->rect_lossless) {
        memcpy(coef, res, sizeof(res));
        memcpy(rec, res, sizeof(res));
      } else cats_hevc__quant_reconstruct(res, coef, rec, qp, plane ? (sy ? 1u : 2u) : 0u, p->depth, 1, 0);
      for (j = 0; j < 4; j++)for (i = 0; i < 4; i++) {
          unsigned a = j * 4 + i, part = vertical ? ox + ((bx + i) << sx)>=cut : oy + ((by + j) << sy) >= cut;
          nz[base + k] += coef[a] != 0;
          p->rec[plane][(size_t)(py + j)*stride + px + i] = cats_hevc__clip_sample(pred[part][a] + rec[a], p->depth);
        }
      t->nz[idx][sx && k ? plane + 2 : plane] += nz[base + k];
    }
  }
}
/* v1595: a TU may cover two independent inter PUs. Assemble the
 * prediction in the plane's sample grid, then transform the joined residual.
 * The CU64 root remains implicitly split, and each chroma plane keeps its
 * normative square transform dimensions (two stacked blocks for 4:2:2). */
static void cats_hevc__rect_cross_coeff_v1595(cats_hevc__picture *p, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned n, unsigned root, const cats_hevc__rect_v1587 *r, cats_hevc__intra_big_v1576 *a)
{
  unsigned plane, part, i, j, u, k, cut = cats_hevc__rect_cut_v1588(root, r->axis), vertical = r->axis & 1u;
  memset(a, 0, sizeof(*a));
  for (plane = 0; plane < cats_hevc__planes(p->format); plane++) {
    unsigned sx = plane && p->format != CATS_HEVC_444, sy = plane && p->format == CATS_HEVC_420, sz = n >> sx, parts = plane && p->format == CATS_HEVC_422 ? 2u : 1u;
    unsigned stride = p->cw >> sx, w = p->cfg->width >> sx, px = x >> sx;
    int qp = (int)p->cfg->qp + (plane ? p->pps_chroma[plane - 1] + p->slice_chroma[plane - 1] : 0);
    for (part = 0; part < parts; part++) {
      unsigned py = (y >> sy) + part * sz, slot = plane + 2 * part;
      int pred[1024], res[1024], rec[1024];
      for (j = 0; j < sz; j += 4)for (i = 0; i < sz; i += 4) {
          int block[2][16];
          for (k = 0; k < 2; k++)cats_hevc__inter_pred4_v1577(p, plane, px + i, py + j, r->part[k].dir, r->part[k].v, block[k]);
          for (k = 0; k < 4; k++)for (u = 0; u < 4; u++) {
              unsigned sel = vertical ? ox + ((i + u) << sx)>=cut : oy + ((part * sz + j + k) << sy) >= cut;
              pred[(j + k)*sz + i + u] = block[sel][k * 4 + u];
            }
        }
      for (j = 0; j < sz; j++)for (i = 0; i < sz; i++)res[j * sz + i] = (int)cats_hevc__sample(p->src[plane], (size_t)(py + j) * w + px + i, p->depth) - pred[j * sz + i];
      if (sz == 4) {
        cats_hevc__quant_reconstruct(res, a->coeff[slot], rec, qp, plane ? (sy ? 1u : 2u) : 0u, p->depth, 1, 0);
        for (i = 0; i < 16; i++)a->nz[slot] += a->coeff[slot][i] != 0;
      } else a->nz[slot] = cats_hevc__quant_big_v1575(res, a->coeff[slot], rec, qp, plane ? (sy ? 1u : 2u) : 0u, p->depth, sz);
      for (j = 0; j < sz; j++)for (i = 0; i < sz; i++)p->rec[plane][(size_t)(py + j) * stride + px + i] = cats_hevc__clip_sample(pred[j * sz + i] + rec[j * sz + i], p->depth);
    }
  }
}
static void cats_hevc__amp_tree_v1588(cats_hevc__picture *p, cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned x, unsigned y, unsigned ox, unsigned oy, unsigned n, unsigned dep, unsigned root, const cats_hevc__rect_v1587 *r, uint64_t lambda)
{
  unsigned cut = cats_hevc__rect_cut_v1588(root, r->axis), at = (r->axis & 1u) ? ox : oy, k, j;
  uint64_t leaf = UINT64_MAX, split;
  if (!p->rect_lossless && (at + n <= cut || at >= cut)) {
    const cats_hevc__rect_part_v1587 *q = &r->part[at >= cut];
    cats_hevc__mixed_build_v1585(p, t, idx, x, y, ox, oy, n, dep, q->dir, q->v, lambda);
    return;
  }
  if (p->rect_cross && n <= 32) {
    cats_hevc__intra_big_v1576 a;
    cats_hevc__rect_cross_coeff_v1595(p, x, y, ox, oy, n, root, r, &a);
    cats_hevc__mixed_store_v1585(t, idx, ox, oy, n, p->format, &a);
    leaf = cats_hevc__mixed_cost_v1585(p, t, idx, ox, oy, n, dep, cats_hevc__mixed_sse_v1585(p, x, y, n), lambda);
  }
  if (n == 8)cats_hevc__amp_split8_v1591(p, t, idx, x, y, ox, oy, root, r);
  else {
    t->split[idx] = 1;
    memset(t->nz[idx], 0, sizeof(t->nz[idx]));
    for (k = 0; k < 4; k++) {
      unsigned dx = (k & 1u) * n / 2, dy = (k >> 1) * n / 2, child = 4 * idx + 1 + k;
      cats_hevc__amp_tree_v1588(p, t, child, x + dx, y + dy, ox + dx, oy + dy, n / 2, dep + 1, root, r, lambda);
      for (j = 0; j < 5; j++)t->nz[idx][j] += t->nz[child][j];
    }
  }
  if (p->rect_cross && n <= 32) {
    split = cats_hevc__mixed_cost_v1585(p, t, idx, ox, oy, n, dep, cats_hevc__mixed_sse_v1585(p, x, y, n), lambda);
    if (leaf <= split) {
      cats_hevc__intra_big_v1576 a;
      cats_hevc__rect_cross_coeff_v1595(p, x, y, ox, oy, n, root, r, &a);
      cats_hevc__mixed_store_v1585(t, idx, ox, oy, n, p->format, &a);
    }
  }
}
#ifdef CATS_HEVC_RECT_CROSS_TRACE_V1595
static unsigned cats_hevc__rect_cross_count_v1595(const cats_hevc__mixed_tu_v1585 *t, unsigned idx, unsigned at, unsigned n, unsigned cut, unsigned vertical)
{
  unsigned k, count = 0;
  if (at >= cut || at + n <= cut)return 0;
  if (!t->split[idx])return 1;
  if (n == 8)return 0;
  for (k = 0; k < 4; k++)count += cats_hevc__rect_cross_count_v1595(t, 4 * idx + 1 + k, at + (vertical ? (k & 1u) : (k >> 1)) * n / 2, n / 2, cut, vertical);
  return count;
}
#endif
static unsigned cats_hevc__rect_select_v1587(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned split_ctx, unsigned skip_ctx, size_t limit, uint64_t lambda, uint64_t *best_cost, unsigned *best_total, cats_hevc__mixed_tu_v1585 **best_tree, cats_hevc__rect_v1587 *best_rect, uint16_t original[64][192], uint16_t candidate[64][192])
{
  unsigned axis, k, l, a, b, i, j, cell, total, selected = 0;
  cats_hevc__mixed_tu_v1585 *t;
  if (!p->rect_pu || (n < 16 && !(n == 8 && p->rect8)) || (p->tmvp && !p->rect_tmvp) || !p->search)return 0;
  t = (cats_hevc__mixed_tu_v1585*)calloc(1, sizeof(*t));
  if (!t) {
    p->cabac.b->bad = 1;
    return 0;
  }
  for (axis = 0; axis < (p->amp_pu && (n >= 32 || (n == 16 && p->amp16)) ? 6u : 2u); axis++) {
    cats_hevc__rect_part_v1587 choices[2][5];
    unsigned count[2], cut = cats_hevc__rect_cut_v1588(n, axis), vertical = axis & 1u;
    for (l = 0; l < 2; l++) {
      unsigned extent = l ? n - cut : cut, w = vertical ? extent : n, h = vertical ? n : extent;
      unsigned px = x + (vertical && l ? cut : 0), py = y + (!vertical && l ? cut : 0);
      count[l] = cats_hevc__rect_choices_v1587(p, px, py, w, h, choices[l]);
      if (p->rect_merge)count[l] += cats_hevc__rect_merge_choices_v1590(p, px, py, w, h, l ? (vertical ? 1u : 2u) : 0u, choices[l] + count[l]);
    }
    for (a = 0; a < count[0]; a++)for (b = 0; b < count[1]; b++) {
        cats_hevc__rect_v1587 r;
        cats_hevc__cabac c;
        cats_hevc__ctx ctx;
        uint64_t cost;
        size_t bits;
        r.axis = axis;
        r.temporal_mask = 0;
        r.part[0] = choices[0][a];
        r.part[1] = choices[1][b];
        if (r.part[0].dir == r.part[1].dir && cats_hevc__mv_equal(r.part[0].v[0], r.part[1].v[0]) && cats_hevc__mv_equal(r.part[0].v[1], r.part[1].v[1]))continue;
        for (l = 0; l < 2; l++)for (k = 0; k < 2; k++)if (!r.part[l].m.merge && r.part[l].v[k].valid) {
              cats_hevc__mv pred[2], v = r.part[l].v[k];
              unsigned idx, temporal_index;
              cats_hevc__inter_mode *m = &r.part[l].m;
              cats_hevc__rect_pred_v1587(p, x, y, n, axis, l, &r.part[0], k, pred, &temporal_index);
              idx = abs(v.x - pred[1].x) + abs(v.y - pred[1].y) < abs(v.x - pred[0].x) + abs(v.y - pred[0].y);
              if (idx == temporal_index)r.temporal_mask |= 1u << (2 * l + k);
              if (k) {
                m->mvp1 = idx;
                m->dx1 = v.x - pred[idx].x;
                m->dy1 = v.y - pred[idx].y;
              } else {
                m->mvp = idx;
                m->dx = v.x - pred[idx].x;
                m->dy = v.y - pred[idx].y;
              }
            }
        memset(t, 0, sizeof(*t));
        total = 0;
        cats_hevc__amp_tree_v1588(p, t, 0, x, y, 0, 0, n, 0, n, &r, lambda);
        for (i = 0; i < 5; i++)total += t->nz[0][i];
        c = p->cabac;
        ctx = p->ctx;
        p->trial.n = 0;
        p->trial.used = 0;
        c.b = &p->trial;
        if (n > 8)cats_hevc__bin(&c, &ctx.split[split_ctx], 0);
        if (cats_hevc__rect_header_v1587(&c, &ctx, n, skip_ctx, &r, total))
          (void)cats_hevc__mixed_bins_v1585(&c, &ctx, t, 0, 0, 0, n, 0, p->format, 1, 1);
        bits = c.read_bits - p->cabac.read_bits;
        cost = cats_hevc__mixed_sse_v1585(p, x, y, n) + lambda * bits;
        if (p->rect_lossless && cost != bits) {
          p->cabac.b->bad = 1;
        }
        if (!p->cabac.b->bad && !p->trial.bad && bits <= limit && cost < *best_cost) {
          if (!*best_tree) * best_tree = (cats_hevc__mixed_tu_v1585*)malloc(sizeof(*t));
          if (!*best_tree) {
            p->cabac.b->bad = 1;
          } else {
            *best_cost = cost;
            *best_total = total;
            *best_rect = r;
            **best_tree = *t;
            selected = 1;
            cats_hevc__mixed_maps_v1585(*best_tree, 0, 0, 0, n, n);
            for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, candidate[cell], 0);
          }
        }
        for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 1);
        if (p->trial.bad || p->cabac.b->bad) {
          p->cabac.b->bad = 1;
          free(t);
          return selected;
        }
      }
  }
  free(t);
  return selected;
}

static int cats_hevc__inter_big_try_v1577(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n, unsigned split_ctx)
{
  cats_hevc__intra_big_v1576 a[4], proposal[4];
  cats_hevc__mixed_tu_v1585 *mixed = NULL;
  cats_hevc__rect_v1587 rect;
  unsigned rectangular = 0;
  uint16_t original[64][192], candidate[64][192],*recent[3];
  cats_hevc__mv old_mv[64][4], old_b[2][64][4], pred[2][2], mv[2][2], best_v[2];
  uint8_t old_depth[64], old_skip[64], old_intra[64], old_pcm[64], old_db[64];
  cats_hevc__picture trial;
  cats_hevc__buf scratch = {NULL, 0, 0, 0, 0};
  cats_hevc__ctx ctx;
  cats_hevc__cabac cabac;
  cats_hevc__inter_mode best;
  cats_hevc__merge_entry_v1579 list[5];
  unsigned i, j, k, l, cell = 0, stride = p->cw / 8, skip_ctx = 0, r, old_qpel, old_list, best_total = 0, best_spatial = 0;
  size_t pos = (size_t)(y / 8) * stride + x / 8, small_bits, limit;
  uint64_t small_sse = 0, lambda, best_cost = UINT64_MAX;
  static const unsigned choices[8][3] = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0, 1, 0}, {1, 0, 1}, {2, 1, 1}, {2, 1, 0}, {2, 0, 1}};
  unsigned is_b = p->b_slice, refs = is_b || p->ref_distance == 3 ? 2u : 1u;
  if (!p->inter || p->compat_pcm || (p->large_disable && n >= p->large_disable) || x + n > p->cfg->width || y + n > p->cfg->height)return 0;
  if (p->rect_lossless) {
    if (n > p->ctu_size || (n == 64 && p->format == CATS_HEVC_444) || (p->rect_disable && n >= p->rect_disable) || !p->search || (is_b ? !p->b_mv[0] : !p->mv_map))return 0;
  } else {
    if (!p->tu8 || n > (p->tu8 == 3 ? (p->inter64 ? 64u : 32u) : 8u))return 0;
    if (is_b ? (!p->b_big || !p->b_mv[0]) : (!p->p_big || !p->mv_map))return 0;
  }
  if (x)skip_ctx += p->skip_map[pos - 1];
  if (y)skip_ctx += p->skip_map[pos - stride];
  for (j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 0);
  limit = (size_t)cell * (p->depth == 8 ? 1180u : p->depth == 10 ? 1480u : 1770u) * cats_hevc__blocks(p->format) / 6u;
  lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  if (!lambda)lambda = 1;
  if (p->rect_lossless) {
    lambda = 1;
    goto rect_only_v1596;
  }
  memset(mv, 0, sizeof(mv));
  memset(pred, 0, sizeof(pred));
  memcpy(recent, p->ref, sizeof(recent));
  old_qpel = p->qpel;
  old_list = p->wp_list;
  if (is_b)p->qpel = p->b_qpel;
  for (l = 0; l < refs; l++) {
    cats_hevc__mv zero = {0, 0, l + 1};
    mv[l][0] = mv[l][1] = zero;
    if (p->search >= 2 || p->qpel) {
      p->wp_list = l;
      memcpy(p->ref, l ? p->alt_ref : recent, sizeof(recent));
      mv[l][1] = cats_hevc__motion_search(p, x + (n - 8) / 2, y + (n - 8) / 2);
      if (!p->qpel) {
        mv[l][1].x *= 4;
        mv[l][1].y *= 4;
      }
      mv[l][1].valid = l + 1;
    }
    if (is_b)cats_hevc__b_predictors_v1577(p, x, y, n, l, pred[l]);
    else cats_hevc__p_predictors_v1577(p, x, y, n, l, pred[l]);
  }
  memcpy(p->ref, recent, sizeof(recent));
  p->qpel = old_qpel;
  p->wp_list = old_list;
  if (p->merge_list)cats_hevc__merge_list_v1579(p, x, y, n, list);
  for (r = 0; r < (p->merge_list ? 18u : p->merge_big ? 10u : 8u); r++) {
    cats_hevc__inter_mode m = {0, 0, 0, 0, 0, 0, 1, 0, 4, 0, 0, 0};
    cats_hevc__mv v[2];
    unsigned dir, total, spatial = 0;
    uint64_t err = 0, cost;
    size_t bits;
    if (r >= 8) {
      unsigned idx = (r - 8) / 2;
      if (p->merge_list) {
        unsigned a;
        for (a = 0; a < idx; a++)if (cats_hevc__merge_equal_v1579(&list[a], &list[idx]))break;
        if (a != idx)continue;
        dir = list[idx].dir;
        spatial = list[idx].kind;
        memcpy(v, list[idx].v, sizeof(v));
        m.mvp1 = idx;
      } else dir = cats_hevc__merge_first_v1578(p, x, y, n, v, &spatial);
      m.merge = 1;
      m.code = dir;
    } else {
      dir = choices[r][0];
      if (!is_b && (dir == 2 || dir >= refs))continue;
      if ((choices[r][1] && !mv[0][1].x && !mv[0][1].y) || (choices[r][2] && !mv[1][1].x && !mv[1][1].y))continue;
      m.code = dir;
      v[0] = mv[0][choices[r][1]];
      v[1] = mv[1][choices[r][2]];
      for (l = 0; l < 2; l++) {
        unsigned idx;
        int dx, dy;
        if (dir == 1 - l) {
          v[l].valid = 0;
          continue;
        }
        idx = abs(v[l].x - pred[l][1].x) + abs(v[l].y - pred[l][1].y) < abs(v[l].x - pred[l][0].x) + abs(v[l].y - pred[l][0].y);
        dx = v[l].x - pred[l][idx].x;
        dy = v[l].y - pred[l][idx].y;
        if (l) {
          m.dx1 = dx;
          m.dy1 = dy;
          m.mvp1 = idx;
        } else {
          m.dx = dx;
          m.dy = dy;
          m.mvp = idx;
        }
      }
    }
    total = 0;
    if (n == 64) {
      for (k = 0; k < 4; k++)total += cats_hevc__inter_big_coeff_v1577(p, x + (k & 1u) * 32, y + (k >> 1) * 32, 32, dir, v, proposal + k, r >= 8 && (r & 1u));
    } else total = cats_hevc__inter_big_coeff_v1577(p, x, y, n, dir, v, proposal, r >= 8 && (r & 1u));
    if (m.merge)m.skip = total == 0;
    for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)err += cats_hevc__cu_sse(p, x + i * 8, y + j * 8);
    ctx = p->ctx;
    cabac = p->cabac;
    p->trial.n = 0;
    p->trial.used = 0;
    cabac.b = &p->trial;
    if (n > 8)cats_hevc__bin(&cabac, &ctx.split[split_ctx], 0);
    (void)cats_hevc__inter_big_bins_v1577(&cabac, &ctx, proposal, n, p->format, skip_ctx, &m, total);
    bits = cabac.read_bits - p->cabac.read_bits;
    cost = err + lambda * bits;
    if (!p->trial.bad && bits <= limit && cost < best_cost) {
      best_cost = cost;
      best = m;
      best_total = total;
      best_spatial = spatial;
      memcpy(a, proposal, (n == 64 ? 4u : 1u)*sizeof(*a));
      memcpy(best_v, v, sizeof(v));
      for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, candidate[cell], 0);
    }
    for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 1);
    if (p->trial.bad) {
      p->cabac.b->bad = 1;
      return 0;
    }
  }
  if (best_cost == UINT64_MAX)return 0;
  if (p->mixed_tu && (n >= 16 || p->mixed_tu == 2) && !best.skip) {
    unsigned total = 0;
    uint64_t cost;
    size_t bits;
    cats_hevc__inter_mode m = best;
    mixed = (cats_hevc__mixed_tu_v1585*)calloc(1, sizeof(*mixed));
    if (!mixed) {
      p->cabac.b->bad = 1;
      return 0;
    }
    cats_hevc__mixed_build_v1585(p, mixed, 0, x, y, 0, 0, n, 0, best.code, best_v, lambda);
    for (k = 0; k < 5; k++)total += mixed->nz[0][k];
    if (m.merge)m.skip = total == 0;
    ctx = p->ctx;
    cabac = p->cabac;
    p->trial.n = 0;
    p->trial.used = 0;
    cabac.b = &p->trial;
    if (n > 8)cats_hevc__bin(&cabac, &ctx.split[split_ctx], 0);
    if (cats_hevc__inter_header_v1585(&cabac, &ctx, n, skip_ctx, &m, total))
      (void)cats_hevc__mixed_bins_v1585(&cabac, &ctx, mixed, 0, 0, 0, n, 0, p->format, 1, 1);
    bits = cabac.read_bits - p->cabac.read_bits;
    cost = cats_hevc__mixed_sse_v1585(p, x, y, n) + lambda * bits;
    if (!p->cabac.b->bad && !p->trial.bad && bits <= limit && cost < best_cost) {
      best_cost = cost;
      best = m;
      best_total = total;
      cats_hevc__mixed_maps_v1585(mixed, 0, 0, 0, n, n);
      for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, candidate[cell], 0);
    } else {
      free(mixed);
      mixed = NULL;
    }
    for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++)cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 1);
    if (p->trial.bad || p->cabac.b->bad) {
      p->cabac.b->bad = 1;
      free(mixed);
      return 0;
    }
  }
rect_only_v1596:
  rectangular = cats_hevc__rect_select_v1587(p, x, y, n, split_ctx, skip_ctx, limit, lambda, &best_cost, &best_total, &mixed, &rect, original, candidate);
  if (p->cabac.b->bad || (p->rect_lossless && !rectangular)) {
    free(mixed);
    return 0;
  }
  if (rectangular) {
    memset(&best, 0, sizeof(best));
    best.code = rect.part[0].dir;
    memcpy(best_v, rect.part[0].v, sizeof(best_v));
    best_spatial = 0;
  }
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      old_depth[cell] = p->large_depth[at];
      old_skip[cell] = p->skip_map[at];
      if (p->intra_map)old_intra[cell] = p->intra_map[at];
      if (p->pcm_map)old_pcm[cell] = p->pcm_map[at];
      if (p->db_map)old_db[cell] = p->db_map[at];
      if (p->mv_map)cats_hevc__mv_save_v1591(p, p->mv_map, at, old_mv[cell]);
      if (is_b)for (l = 0; l < 2; l++)cats_hevc__mv_save_v1591(p, p->b_mv[l], at, old_b[l][cell]);
    }
  trial = *p;
  if (p->rect_lossless)trial.rect_disable = n;
  else trial.large_disable = n;
  memset(&trial.trial, 0, sizeof(trial.trial));
  if (p->cabac.b->used) {
    cats_hevc__byte(&scratch, p->cabac.b->p[p->cabac.b->n - 1]);
    scratch.used = p->cabac.b->used;
  }
  trial.cabac.b = &scratch;
  cats_hevc__tree(&trial, x, y, n);
  small_bits = trial.cabac.read_bits - p->cabac.read_bits;
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      small_sse += cats_hevc__cu_sse(p, x + i * 8, y + j * 8);
      cats_hevc__cu_recon(p, x + i * 8, y + j * 8, original[cell], 1);
      p->large_depth[at] = old_depth[cell];
      p->skip_map[at] = old_skip[cell];
      if (p->intra_map)p->intra_map[at] = old_intra[cell];
      if (p->pcm_map)p->pcm_map[at] = old_pcm[cell];
      if (p->db_map)p->db_map[at] = old_db[cell];
      if (p->mv_map)cats_hevc__mv_restore_v1591(p, p->mv_map, at, old_mv[cell]);
      if (is_b)for (l = 0; l < 2; l++)cats_hevc__mv_restore_v1591(p, p->b_mv[l], at, old_b[l][cell]);
    }
  if (scratch.bad || trial.trial.bad)p->cabac.b->bad = 1;
  free(scratch.p);
  free(trial.trial.p);
  if (p->cabac.b->bad || (p->rect_lossless ? (small_sse == 0 && best_cost >= small_bits) : best_cost >= small_sse + lambda * small_bits)) {
    free(mixed);
    return 0;
  }
  if (n > 8)cats_hevc__bin(&p->cabac, &p->ctx.split[split_ctx], 0);
  if (rectangular) {
    if (cats_hevc__rect_header_v1587(&p->cabac, &p->ctx, n, skip_ctx, &rect, best_total))
      p->stats.nonzero_coefficients += cats_hevc__mixed_bins_v1585(&p->cabac, &p->ctx, mixed, 0, 0, 0, n, 0, p->format, 1, 1);
  } else if (mixed) {
    if (cats_hevc__inter_header_v1585(&p->cabac, &p->ctx, n, skip_ctx, &best, best_total))
      p->stats.nonzero_coefficients += cats_hevc__mixed_bins_v1585(&p->cabac, &p->ctx, mixed, 0, 0, 0, n, 0, p->format, 1, 1);
  } else p->stats.nonzero_coefficients += cats_hevc__inter_big_bins_v1577(&p->cabac, &p->ctx, a, n, p->format, skip_ctx, &best, best_total);
  for (cell = 0, j = 0; j < n / 8; j++)for (i = 0; i < n / 8; i++, cell++) {
      size_t at = pos + (size_t)j * stride + i;
      cats_hevc__cu_recon(p, x + i * 8, y + j * 8, candidate[cell], 1);
      p->large_depth[at] = (uint8_t)cats_hevc__cu_depth_v1574(p, n);
      p->skip_map[at] = (uint8_t)best.skip;
      if (p->intra_map)p->intra_map[at] = 1;
      if (p->pcm_map)p->pcm_map[at] = 0;
      /* Keep all four 4x4 entries distinct where the AMP boundary cuts
       * an 8x8 cell. A regular PU replicates its motion to each entry. */
      for (k = 0; k < cats_hevc__mv_cells_v1591(p); k++) {
        unsigned cut = rectangular ? cats_hevc__rect_cut_v1588(n, rect.axis) : 0;
        unsigned px = i * 8 + (k & 1u) * 4, py = j * 8 + (k >> 1) * 4;
        const cats_hevc__rect_part_v1587 *rp = rectangular ? &rect.part[(rect.axis & 1u) ? px >= cut : py >= cut] : NULL;
        size_t m = at * cats_hevc__mv_cells_v1591(p) + k;
        if (is_b) {
          for (l = 0; l < 2; l++)p->b_mv[l][m] = rp ? rp->v[l] : best_v[l];
        } else {
          cats_hevc__mv v = rp ? rp->v[rp->dir] : best_v[best.code];
          if (p->ref_distance != 3) {
            v.valid = 1;
            if (!p->qpel) {
              v.x /= 4;
              v.y /= 4;
            }
          }
          p->mv_map[m] = v;
        }
      }
      if (p->db_map && !p->rect_lossless) {
        unsigned sub = n == 64 ? 4u : 8u, idx = n == 64 ? (i / 4) +2 * (j / 4) : 0u;
        p->db_map[at] = (uint8_t)((a[idx].nz[0] ? 15u : 0u) | ((i % sub) ? 32u : 0u) | ((j % sub) ? 64u : 0u));
        if (mixed)p->db_map[at] = mixed->db[cell];
        if (best.skip || (mixed && !best_total))p->db_map[at] = (uint8_t)((i ? 32u : 0u) | (j ? 64u : 0u));
        if (rectangular && !(cats_hevc__rect_cut_v1588(n, rect.axis) & 7u)) {
          unsigned cut = cats_hevc__rect_cut_v1588(n, rect.axis) / 8, hor = !(rect.axis & 1u), mask = hor ? 64u : 32u;
          if ((hor ? j : i) == cut) {
            /* A PU-only edge is eligible for motion BS, not residual BS.
             * Crossed TU leaves have uniform luma CBF bits; bit3 can
             * encode the PU-only orientation while bit0 retains CBF. */
            if (p->rect_cross && (p->db_map[at]&mask))p->db_map[at] = (uint8_t)((p->db_map[at] & ~8u) | 128u | (hor ? 8u : 0u));
            p->db_map[at] &= (uint8_t)~mask;
          }
        }
      }
    }
#ifdef CATS_HEVC_RECT_CROSS_TRACE_V1595
  if (rectangular && p->rect_cross && mixed && !p->large_disable && best_total) {
    unsigned cross = cats_hevc__rect_cross_count_v1595(mixed, 0, 0, n, cats_hevc__rect_cut_v1588(n, rect.axis), rect.axis & 1u);
    if (cross)CATS_HEVC_RECT_CROSS_TRACE_V1595(n, is_b, rect.axis, cross);
  }
#endif
#ifdef CATS_HEVC_RECT8_TRACE_V1592
  if (rectangular && n == 8 && !p->large_disable)CATS_HEVC_RECT8_TRACE_V1592(rect.axis, is_b, best_total, rect.part[0].m.merge, rect.part[1].m.merge, rect.temporal_mask, rect.part[0].dir, rect.part[1].dir);
#endif
#ifdef CATS_HEVC_RECT_MERGE_TRACE_V1590
  if (rectangular && p->rect_merge && !p->large_disable)CATS_HEVC_RECT_MERGE_TRACE_V1590(n, rect.axis, is_b, rect.part[0].m.merge ? rect.part[0].m.mvp1 + 1 : 0, rect.part[1].m.merge ? rect.part[1].m.mvp1 + 1 : 0, best_total);
#endif
#ifdef CATS_HEVC_RECT_TMVP_TRACE_V1589
  if (rectangular && p->rect_tmvp && p->tmvp && !p->large_disable)CATS_HEVC_RECT_TMVP_TRACE_V1589(n, rect.axis, is_b, rect.temporal_mask);
#endif
#ifdef CATS_HEVC_RECT_TRACE_V1587
  if (rectangular && n >= 16 && !p->large_disable)CATS_HEVC_RECT_TRACE_V1587(n, rect.axis & 1u, best_total, rect.part[0].v[rect.part[0].dir == 1].x, rect.part[0].v[rect.part[0].dir == 1].y, rect.part[1].v[rect.part[1].dir == 1].x, rect.part[1].v[rect.part[1].dir == 1].y);
#endif
#ifdef CATS_HEVC_AMP16_TRACE_V1591
  if (rectangular && n == 16 && rect.axis >= 2 && !p->large_disable)CATS_HEVC_AMP16_TRACE_V1591(rect.axis, is_b, best_total, rect.part[0].m.merge, rect.part[1].m.merge);
#endif
#ifdef CATS_HEVC_AMP_TRACE_V1588
  if (rectangular && rect.axis >= 2 && !p->large_disable)CATS_HEVC_AMP_TRACE_V1588(n, rect.axis, is_b, best_total, rect.part[0].dir, rect.part[1].dir);
#endif
#ifdef CATS_HEVC_RECT_DIR_TRACE_V1587
  if (rectangular && !p->large_disable)CATS_HEVC_RECT_DIR_TRACE_V1587(n, is_b, p->ref_distance, rect.part[0].dir, rect.part[1].dir);
#endif
#ifdef CATS_HEVC_MIXED_TU4_TRACE_V1586
  if (mixed && !p->large_disable && best_total && mixed->size4)CATS_HEVC_MIXED_TU4_TRACE_V1586(n, is_b, mixed->size4, mixed->sizes[0], mixed->sizes[1], mixed->sizes[2]);
#endif
#ifdef CATS_HEVC_MIXED_TU_TRACE_V1585
  if (mixed && !p->large_disable && best_total)CATS_HEVC_MIXED_TU_TRACE_V1585(n, is_b, mixed->sizes[0], mixed->sizes[1], mixed->sizes[2]);
#endif
#ifdef CATS_HEVC_LOSSLESS_TMVP_TRACE_V1597
  if (p->rect_lossless && p->tmvp && !p->rect_disable && !p->large_disable)CATS_HEVC_LOSSLESS_TMVP_TRACE_V1597(is_b, rect.temporal_mask != 0, (rect.part[0].m.merge && rect.part[0].merge_kind == 3) + (rect.part[1].m.merge && rect.part[1].merge_kind == 3));
#endif
#ifdef CATS_HEVC_LOSSLESS_RECT_TRACE_V1596
  if (p->rect_lossless && !p->rect_disable && !p->large_disable)CATS_HEVC_LOSSLESS_RECT_TRACE_V1596(n, is_b, rect.axis, best_total, rect.part[0].m.merge, rect.part[1].m.merge, rect.part[0].dir, rect.part[1].dir);
#endif
  p->stats.lossless_blocks += p->rect_lossless != 0;
  free(mixed);
#ifdef CATS_HEVC_INTER64_TRACE_V1584
  if (n == 64 && !p->large_disable)CATS_HEVC_INTER64_TRACE_V1584(is_b, best.code, best.merge, best.skip, best_total, best_v[0].x, best_v[0].y, best_v[1].x, best_v[1].y);
#endif
  if (best.skip)++p->stats.skip_blocks;
  else ++p->stats.inter_blocks;
  if (rectangular) {
    unsigned moving = 0;
    for (l = 0; l < 2; l++)for (k = 0; k < 2; k++)moving |= rect.part[l].v[k].valid && (rect.part[l].v[k].x || rect.part[l].v[k].y);
    p->stats.nonzero_mv_blocks += moving;
  } else for (k = 0; k < 2; k++)if (best_v[k].valid && (best_v[k].x || best_v[k].y)) {
        ++p->stats.nonzero_mv_blocks;
        break;
      }
  if (p->cu_rd)p->ctu_left -= cell;
#ifdef CATS_HEVC_MERGE_TRACE_V1578
  if (best.merge && !p->large_disable)CATS_HEVC_MERGE_TRACE_V1578(n, is_b, best.code, best.skip, best_spatial == 1, best_total, best_v[0].x, best_v[0].y, best_v[1].x, best_v[1].y);
#else
  (void)best_spatial;
#endif
#ifdef CATS_HEVC_MERGE_LIST_TRACE_V1579
  if (p->merge_list && best.merge && !p->large_disable)CATS_HEVC_MERGE_LIST_TRACE_V1579(n, is_b, best.mvp1, best_spatial == 3 ? 1u : best_spatial, best.skip, best_total);
#endif
#ifdef CATS_HEVC_TMVP_FUTURE_TRACE_V1582
  if (p->tmvp_future && is_b && best.merge && best_spatial == 3 && !p->large_disable)CATS_HEVC_TMVP_FUTURE_TRACE_V1582(n, best.mvp1, best.skip, best_total, best_v[0].x, best_v[0].y, best_v[1].x, best_v[1].y, p->col_is_middle);
#endif
#ifdef CATS_HEVC_TMVP_LD_TRACE_V1582
  if (p->tmvp_ld && is_b && best.merge && best_spatial == 3 && !p->large_disable)CATS_HEVC_TMVP_LD_TRACE_V1582(n, best.mvp1, best.skip, best_total, best_v[0].x, best_v[0].y, best_v[1].x, best_v[1].y);
#endif
#ifdef CATS_HEVC_TMVP_TRACE_V1580
  if (p->tmvp && best.merge && best_spatial == 3 && !p->large_disable)CATS_HEVC_TMVP_TRACE_V1580(n, best.mvp1, best.skip, best_total, best_v[0].x, best_v[0].y);
#endif
#ifdef CATS_HEVC_B_BIG_TRACE_V1577
  if (is_b && !p->large_disable)CATS_HEVC_B_BIG_TRACE_V1577(n, best.code, best_total, best_v[0].x, best_v[0].y, best_v[1].x, best_v[1].y);
#endif
#ifdef CATS_HEVC_P_BIG_TRACE_V1577
  if (!is_b && !p->large_disable)CATS_HEVC_P_BIG_TRACE_V1577(n, p->ref_distance, best.code, best_total, best_v[best.code].x, best_v[best.code].y);
#endif
  return 1;
}

static void cats_hevc__tree(cats_hevc__picture *p, unsigned x, unsigned y, unsigned n)
{
  unsigned half, ctx = (x != 0) + (y != 0), depth = cats_hevc__cu_depth_v1574(p, n);
  size_t pos = (size_t)(y / 8) * (p->cw / 8) + x / 8;
  if (x >= p->cw || y >= p->ch || p->cabac.b->bad) return;
  if (n == 8) {
    if (p->large_depth && cats_hevc__inter_big_try_v1577(p, x, y, n, 0))return;
    if (p->cabac.b->bad)return;
    if (p->tu8 && !p->large_disable && p->large_depth) {
      cats_hevc__inter_mode mode;
      cats_hevc__mv mv;
      if (cats_hevc__large_select_v1573(p, x, y, n, &mode, &mv) == 2 && cats_hevc__large_residual_try_v1573(p, x, y, n, 0, mode, mv))return;
      if (p->cabac.b->bad)return;
    }
    if (p->large_depth && cats_hevc__intra_big_try_v1576(p, x, y, n, 0))return;
    if (p->cabac.b->bad)return;
    cats_hevc__cu(p, x, y);
    if (p->large_depth)p->large_depth[pos] = (uint8_t)depth;
    if (p->cu_rd)--p->ctu_left;
    return;
  }
  if (p->large_depth) {
    cats_hevc__inter_mode mode;
    cats_hevc__mv mv;
    /* split_cu_flag context is the number of adjacent CUs deeper
     * than this node, not merely the existence of a neighbor. */
    ctx = (unsigned)(x && p->large_depth[pos - 1] > depth) + (unsigned)(y && p->large_depth[pos - p->cw / 8] > depth);
    if (x + n <= p->cw && y + n <= p->ch && !(p->rect_lossless && n == 64 && p->format == CATS_HEVC_444)) {
      int choice;
      if (cats_hevc__inter_big_try_v1577(p, x, y, n, ctx))return;
      if (p->cabac.b->bad)return;
      choice = cats_hevc__large_select_v1573(p, x, y, n, &mode, &mv);
      if (choice == 1) {
        cats_hevc__bin(&p->cabac, &p->ctx.split[ctx], 0);
        cats_hevc__large_commit_v1573(p, x, y, n, &mode, mv);
        return;
      }
      if (choice == 2 && cats_hevc__large_residual_try_v1573(p, x, y, n, ctx, mode, mv))return;
      if (p->cabac.b->bad)return;
      if (cats_hevc__intra_big_try_v1576(p, x, y, n, ctx))return;
      if (p->cabac.b->bad)return;
    }
  }
  if (x + n <= p->cw && y + n <= p->ch)cats_hevc__bin(&p->cabac, &p->ctx.split[ctx], 1);
  half = n / 2;
  cats_hevc__tree(p, x, y, half);
  cats_hevc__tree(p, x + half, y, half);
  cats_hevc__tree(p, x, y + half, half);
  cats_hevc__tree(p, x + half, y + half, half);
}

static inline size_t cats_hevc_format_frame_samples(unsigned width, unsigned height, unsigned format)
{
  if (width < 2 || height < 2 || width>4096 || height>4096 || format > CATS_HEVC_400 ||
      ((format == CATS_HEVC_420 || format == CATS_HEVC_422) && (width & 1u)) || (format == CATS_HEVC_420 && (height & 1u)))return 0;
  return (size_t)width * height * cats_hevc__blocks(format) / 4u;
}
static inline size_t cats_hevc_frame_samples(unsigned width, unsigned height)
{
  return cats_hevc_format_frame_samples(width, height, 0);
}

/* Source-only scene detector: area-weighted 16x16 luma block means.
 * Compare absolute mean change to 20% of full range, and require at least
 * half the picture area to change by more than 12.5%. Exact integer sums,
 * no encoder-state mutation or lookahead. Reject small/local changes.
 * This is a heuristic for strong cuts, not a general shot detector. */
static inline int cats_hevc__scene_cut(const void *a, const void *b,
                                       unsigned w, unsigned h, unsigned depth)
{
  uint64_t change = 0, changed = 0, area = (uint64_t)w * h;
  unsigned x, y, i, j, maxv = (1u << depth) -1;
  for (y = 0; y < h; y += 16)for (x = 0; x < w; x += 16) {
      unsigned nx = w - x < 16 ? w - x : 16, ny = h - y < 16 ? h - y : 16, n = nx * ny, sa = 0, sb = 0, diff;
      for (j = 0; j < ny; j++)for (i = 0; i < nx; i++) {
          size_t k = (size_t)(y + j) * w + x + i;
          sa += cats_hevc__sample(a, k, depth);
          sb += cats_hevc__sample(b, k, depth);
        }
      diff = sa > sb ? sa - sb : sb - sa;
      change += diff;
      if (8u * diff > maxv * n)changed += n;
    }
  return 5 * change > area * maxv && 2 * changed >= area;
}

/* H.265 7.3.8.3 / 8.7.3: CTU-local BO/EO, circular four-band
 * window; PCM samples are never filtered. Pilot stats use only visible
 * samples; final filtering includes coded padding used in motion prediction. */
static inline unsigned cats_hevc__sao_max(unsigned depth)
{
  return (1u << ((depth < 10 ? depth : 10) -5)) - 1;
}
static inline uint64_t cats_hevc__sao_lambda(const cats_hevc__picture *p)
{
  uint64_t v = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  return v ? v : 1;
}
static inline int cats_hevc__sao_pcm(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned sx, unsigned sy)
{
  return p->pcm_map[(size_t)((y << sy) / 8) * (p->cw / 8) + (x << sx) / 8] != 0;
}
static int64_t cats_hevc__sao_select_plane(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned k,
    cats_hevc__sao_plane *a, uint64_t lambda)
{
  unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
  unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx;
  unsigned x0 = x >> sx, y0 = y >> sy, x1 = x0 + (cats_hevc__ctu_v1574(p) >> sx), y1 = y0 + (cats_hevc__ctu_v1574(p) >> sy), i, j, b;
  unsigned count[32] = {0}, max = cats_hevc__sao_max(p->depth);
  int64_t sum[32] = {0}, gain[32] = {0}, best = 0;
  int8_t offsets[32] = {0};
  memset(a, 0, sizeof(*a));
  if (x1 > w)x1 = w;
  if (y1 > h)y1 = h;
  for (j = y0; j < y1; j++)for (i = x0; i < x1; i++) {
      unsigned v = p->rec[k][(size_t)j * stride + i];
      if (cats_hevc__sao_pcm(p, i, j, sx, sy))continue;
      b = v >> (p->depth - 5);
      ++count[b];
      sum[b] += (int)cats_hevc__sample(p->src[k], (size_t)j * w + i, p->depth) - (int)v;
    }
  /* For each class choose the best representable signed offset. The
   * quadratic gain is conservative at clipping boundaries. Unary lengths
   * and signs are exact bypass-bit costs, type/merge bins approximated. */
  for (b = 0; b < 32; b++)if (count[b]) {
      unsigned m;
      int sign = sum[b] < 0 ? -1 : 1;
      for (m = 1; m <= max; m++) {
        int o = sign * (int)m;
        int64_t g = 2 * o * sum[b] - (int64_t)count[b] * o * o - (int64_t)lambda * (m + (m < max));
        if (g > gain[b]) {
          gain[b] = g;
          offsets[b] = (int8_t)o;
        }
      }
    }
  for (b = 0; b < 32; b++) {
    int64_t g = -(int64_t)lambda * 9; /* band position + four zero unary codes */
    for (i = 0; i < 4; i++)g += gain[(b + i) & 31];
    if (g > best) {
      best = g;
      a->band = (uint8_t)b;
      a->enabled = 1;
      for (i = 0; i < 4; i++)a->offset[i] = offsets[(b + i) & 31];
    }
  }
  return best;
}
/* Neighbor directions: horizontal, vertical, 135, 45 degrees. The
 * classification index maps a full/half valley, flat, half/full peak. */
static const int8_t cats_hevc__sao_dx[4] = {1, 0, 1, -1};
static const int8_t cats_hevc__sao_dy[4] = {0, 1, 1, 1};
static inline unsigned cats_hevc__sao_edge(unsigned c, unsigned a, unsigned b)
{
  static const unsigned map[5] = {1, 2, 0, 3, 4};
  return map[2 + (c > a) - (c < a) + (c > b) - (c < b)];
}
static int64_t cats_hevc__sao_select_edge(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned k,
    unsigned dir, cats_hevc__sao_plane *a, uint64_t lambda)
{
  unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
  unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx, ph = p->ch >> sy;
  unsigned x0 = x >> sx, y0 = y >> sy, x1 = x0 + (cats_hevc__ctu_v1574(p) >> sx), y1 = y0 + (cats_hevc__ctu_v1574(p) >> sy), i, j, b;
  int dx = cats_hevc__sao_dx[dir], dy = cats_hevc__sao_dy[dir];
  unsigned count[5] = {0}, max = cats_hevc__sao_max(p->depth);
  int64_t sum[5] = {0}, total = 0;
  memset(a, 0, sizeof(*a));
  a->band = (uint8_t)dir;
  if (x1 > w)x1 = w;
  if (y1 > h)y1 = h;
  for (j = y0; j < y1; j++)for (i = x0; i < x1; i++) {
      int ix = (int)i, iy = (int)j;
      size_t pos = (size_t)j * stride + i;
      unsigned v = p->rec[k][pos];
      if (ix - dx < 0 || ix + dx < 0 || ix-dx>=(int)stride||ix+dx>=(int)stride || iy - dy < 0 || iy + dy >= (int)ph || cats_hevc__sao_pcm(p, i, j, sx, sy))continue;
      b = cats_hevc__sao_edge(v, p->rec[k][(size_t)(iy - dy) * stride + (unsigned)(ix - dx)], p->rec[k][(size_t)(iy + dy) * stride + (unsigned)(ix + dx)]);
      if (b) {
        ++count[b];
        sum[b] += (int)cats_hevc__sample(p->src[k], (size_t)j * w + i, p->depth) - (int)v;
      }
    }
  for (b = 1; b < 5; b++)if (count[b]) {
      int64_t best = 0;
      unsigned m;
      for (m = 1; m <= max; m++) {
        int o = b <= 2 ? (int)m : -(int)m;
        int64_t g = 2 * o * sum[b] - (int64_t)count[b] * o * o - (int64_t)lambda * (m - (m == max));
        if (g > best) {
          best = g;
          a->offset[b - 1] = (int8_t)o;
        }
      }
      total += best;
    }
  total -= (int64_t)lambda * 4; /* four zero unary codes; direction cost shared */
  if (total <= 0) {
    memset(a->offset, 0, sizeof(a->offset));
    return 0;
  }
  a->enabled = 2;
  return total;
}
/* Some widely used decoders do not restore chroma PCM samples after SAO.
 * Suppress SAO in any CTU containing PCM for interoperability, including
 * when replay changed a CU decision. The filter also protects PCM samples
 * independently, as required by pcm_loop_filter_disabled_flag. */
static int cats_hevc__sao_ctu_pcm(const cats_hevc__picture *p, unsigned x, unsigned y)
{
  unsigned i, j;
  for (j = y; j < y + cats_hevc__ctu_v1574(p) && j < p->ch; j += 8)for (i = x; i < x + cats_hevc__ctu_v1574(p) && i < p->cw; i += 8)
      if (p->pcm_map[(size_t)(j / 8) * (p->cw / 8) + i / 8])return 1;
  return 0;
}
static int cats_hevc__sao_pcm_safe(const cats_hevc__picture *p)
{
  unsigned x, y;
  size_t idx = 0;
  for (y = 0; y < p->ch; y += cats_hevc__ctu_v1574(p))for (x = 0; x < p->cw; x += cats_hevc__ctu_v1574(p)) {
      const cats_hevc__sao_ctu *a = p->sao_map + idx++;
      if ((a->plane[0].enabled || a->plane[1].enabled) && cats_hevc__sao_ctu_pcm(p, x, y))return 0;
    }
  return 1;
}
static unsigned cats_hevc__sao_select(cats_hevc__picture *p)
{
  unsigned x, y, any = 0;
  size_t idx = 0;
  uint64_t lambda = cats_hevc__sao_lambda(p);
  for (y = 0; y < p->ch; y += cats_hevc__ctu_v1574(p))for (x = 0; x < p->cw; x += cats_hevc__ctu_v1574(p)) {
      cats_hevc__sao_ctu *a = &p->sao_map[idx++];
      int64_t l, cb = 0, cr = 0, bestc = 0;
      unsigned dir;
      cats_hevc__sao_plane trial[2];
      memset(a, 0, sizeof(*a));
      if (cats_hevc__sao_ctu_pcm(p, x, y))continue;
      l = cats_hevc__sao_select_plane(p, x, y, 0, &a->plane[0], lambda);
      for (dir = 0; dir < 4; dir++) {
        int64_t g = cats_hevc__sao_select_edge(p, x, y, 0, dir, trial, lambda) - (int64_t)lambda * 2;
        if (g > l) {
          l = g;
          a->plane[0] = trial[0];
        }
      }
      if (l <= (int64_t)lambda * 3)memset(&a->plane[0], 0, sizeof(a->plane[0]));
      if (p->format != CATS_HEVC_400) {
        cb = cats_hevc__sao_select_plane(p, x, y, 1, &a->plane[1], lambda);
        cr = cats_hevc__sao_select_plane(p, x, y, 2, &a->plane[2], lambda);
        /* Chroma shares the type and, for EO, direction. BO band
         * positions and all offsets are separately coded. */
        bestc = cb + cr - (int64_t)lambda * ((!cb ? 9 : 0) + (!cr ? 9 : 0));
        if (bestc > (int64_t)lambda * 3)a->plane[1].enabled = a->plane[2].enabled = 1;
        else {
          bestc = 0;
          memset(&a->plane[1], 0, 2 * sizeof(a->plane[1]));
        }
        for (dir = 0; dir < 4; dir++) {
          int64_t g;
          cb = cats_hevc__sao_select_edge(p, x, y, 1, dir, trial, lambda);
          cr = cats_hevc__sao_select_edge(p, x, y, 2, dir, trial + 1, lambda);
          g = cb + cr - (int64_t)lambda * (2 + (!cb ? 4 : 0) + (!cr ? 4 : 0));
          if (g > bestc && g > (int64_t)lambda * 3) {
            bestc = g;
            a->plane[1] = trial[0];
            a->plane[2] = trial[1];
            a->plane[1].enabled = a->plane[2].enabled = 2;
          }
        }
      }
      any |= a->plane[0].enabled | a->plane[1].enabled;
    }
  return any;
}
static inline void cats_hevc__sao_bins(cats_hevc__picture *p, unsigned x, unsigned y,
                                       uint8_t *merge_ctx, uint8_t *type_ctx)
{
  unsigned stride = (p->cw + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p), k, i, j, max = cats_hevc__sao_max(p->depth);
  size_t pos = (size_t)(y / cats_hevc__ctu_v1574(p)) * stride + x / cats_hevc__ctu_v1574(p);
  const cats_hevc__sao_ctu *a = p->sao_map + pos;
  /* Exact parameter reuse; raster CTUs in one independent slice. */
  if (x) {
    unsigned same = !memcmp(a, a - 1, sizeof(*a));
    cats_hevc__bin(&p->cabac, merge_ctx, same);
    if (same) {
#ifdef CATS_HEVC_TEST_SAO
      ++p->sao_merges;
#endif
      return;
    }
  }
  if (y) {
    unsigned same = !memcmp(a, a - stride, sizeof(*a));
    cats_hevc__bin(&p->cabac, merge_ctx, same);
    if (same) {
#ifdef CATS_HEVC_TEST_SAO
      ++p->sao_merges;
#endif
      return;
    }
  }
  for (k = 0; k < cats_hevc__planes(p->format); k++) {
    const cats_hevc__sao_plane *v = &a->plane[k];
    if (k != 2) {
      cats_hevc__bin(&p->cabac, type_ctx, v->enabled != 0);
      if (v->enabled)cats_hevc__ep(&p->cabac, v->enabled == 2);
    }
    if (!v->enabled)continue;
    for (i = 0; i < 4; i++) {
      unsigned m = (unsigned)abs(v->offset[i]);
      for (j = 0; j < m; j++)cats_hevc__ep(&p->cabac, 1);
      if (m < max)cats_hevc__ep(&p->cabac, 0);
    }
    if (v->enabled == 1) {
      for (i = 0; i < 4; i++)if (v->offset[i])cats_hevc__ep(&p->cabac, v->offset[i] < 0);
      for (i = 5; i; i--)cats_hevc__ep(&p->cabac, (v->band >> (i - 1)) & 1u);
    } else if (k != 2) {
      cats_hevc__ep(&p->cabac, v->band >> 1);
      cats_hevc__ep(&p->cabac, v->band & 1u);
    }
  }
}
/* Row raster filtering with two immutable original rows; next row has not
 * been modified yet. EO classification therefore never sees filtered neighbors,
 * even across CTU boundaries. At coded picture boundaries EO is disabled. */
static void cats_hevc__sao_apply(cats_hevc__picture *p)
{
  unsigned x, y, k, ctw = (p->cw + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p);
#ifdef CATS_HEVC_TEST_SAO
  size_t i, ctus = (size_t)ctw * ((p->ch + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p));
  for (i = 0; i < ctus; i++) {
    const cats_hevc__sao_ctu *a = p->sao_map + i;
    p->sao_ctus += a->plane[0].enabled || a->plane[1].enabled;
    p->sao_chroma += a->plane[1].enabled != 0;
    p->sao_edges += a->plane[0].enabled == 2;
    p->sao_edge_chroma += a->plane[1].enabled == 2;
  }
#endif
  for (k = 0; k < cats_hevc__planes(p->format); k++) {
    unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
    unsigned w = p->cw >> sx, h = p->ch >> sy;
    uint16_t *prev = p->sao_rows,*curr = p->sao_rows + p->cw;
    for (y = 0; y < h; y++) {
      uint16_t *row = p->rec[k] + (size_t)y * w,*swap;
      memcpy(curr, row, w * sizeof(*curr));
      for (x = 0; x < w; x++) {
        const cats_hevc__sao_plane *v = &p->sao_map[(size_t)((y << sy) / cats_hevc__ctu_v1574(p)) * ctw + (x << sx) / cats_hevc__ctu_v1574(p)].plane[k];
        int off = 0;
        if (!v->enabled || cats_hevc__sao_pcm(p, x, y, sx, sy))continue;
        if (v->enabled == 1) {
          unsigned band = ((curr[x] >> (p->depth - 5)) + 32u-v->band) & 31u;
          if (band < 4)off = v->offset[band];
        } else {
          int dx = cats_hevc__sao_dx[v->band], dy = cats_hevc__sao_dy[v->band], ix = (int)x;
          unsigned e;
          if (ix - dx < 0 || ix + dx < 0||ix-dx>=(int)w || ix + dx >= (int)w || (dy && (!y || y + 1 == h)))continue;
          e = cats_hevc__sao_edge(curr[x], (dy ? prev : curr)[ix - dx], (dy ? row + w : curr)[ix + dx]);
          if (e)off = v->offset[e - 1];
        }
        if (off) {
          row[x] = cats_hevc__clip_sample((int)curr[x] + off, p->depth);
#ifdef CATS_HEVC_TEST_SAO
          ++p->sao_pixels;
#endif
        }
      }
      swap = prev;
      prev = curr;
      curr = swap;
    }
  }
}
/* H.265 8.7.2: fixed 8x8 CU/4x4 TU boundary strengths and deblocking.
 * Uniform slice QP, optional slice beta/tC offsets, no tiles or extra slice boundaries.
 * Each 4-sample segment has its own bS; chroma uses the 8-sample chroma grid.
 * Work in coded (not cropped) coordinates. Vertical pass precedes horizontal. */
static const uint8_t cats_hevc__db_beta[52] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18,
  20, 22, 24, 26, 28, 30, 32, 34, 36, 38, 40, 42, 44, 46, 48, 50, 52, 54, 56, 58, 60, 62, 64
};
static const uint8_t cats_hevc__db_tc[54] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2,
  3, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 7, 8, 9, 10, 11, 13, 14, 16, 18, 20, 22, 24
};
static inline int cats_hevc__db_clip(int v, int a)
{
  return v < -a ? -a : v > a ? a : v;
}
static inline unsigned cats_hevc__db_pos(const cats_hevc__picture *p, unsigned x, unsigned y)
{
  return (y / 8) * (p->cw / 8) + x / 8;
}
static unsigned cats_hevc__db_strength(const cats_hevc__picture *p, unsigned x, unsigned y, unsigned hor)
{
  unsigned ax = x - !hor, ay = y - hor, a = cats_hevc__db_pos(p, ax, ay), b = cats_hevc__db_pos(p, x, y);
  unsigned ai = ((ay & 4u) ? 2u : 0u) + ((ax & 4u) ? 1u : 0u), bi = ((y & 4u) ? 2u : 0u) + ((x & 4u) ? 1u : 0u);
  if (p->db_map[b] & (hor ? 64u : 32u))return 0;
  if ((p->db_map[a] | p->db_map[b]) & 16) {
#ifdef CATS_HEVC_B_DB_TRACE
    if (p->b_slice && !p->db_choice)CATS_HEVC_B_DB_TRACE(4);
#endif
    return 2;
  }
  if (!((p->db_map[b] & 128u) && ((p->db_map[b] & 8u) != 0) == (hor != 0)) &&
      ((p->db_map[a] & (1u << ((p->db_map[a]&128u)?0u:ai)))||(p->db_map[b] & (1u << ((p->db_map[b] & 128u) ? 0u : bi))))) {
#ifdef CATS_HEVC_B_DB_TRACE
    if (p->b_slice && !p->db_choice)CATS_HEVC_B_DB_TRACE(3);
#endif
    return 1;
  }
  if (p->b_slice) {
    unsigned l;
    /* L0=POC-1 and L1=POC-2, distinct pictures, one active reference
     * each. A change in list membership is a reference/count change;
     * otherwise compare corresponding vectors in quarter-luma units.
     * No swapped-list same-picture case is possible in this subset. */
    for (l = 0; l < 2; l++)if (p->b_mv[l]) {
        cats_hevc__mv m = p->b_mv[l][cats_hevc__mv_index_v1591(p, ax, ay)], n = p->b_mv[l][cats_hevc__mv_index_v1591(p, x, y)];
        if (m.valid != n.valid) {
#ifdef CATS_HEVC_B_DB_TRACE
          if (!p->db_choice)CATS_HEVC_B_DB_TRACE(0);
#endif
          return 1;
        }
      }
    for (l = 0; l < 2; l++)if (p->b_mv[l]) {
        cats_hevc__mv m = p->b_mv[l][cats_hevc__mv_index_v1591(p, ax, ay)], n = p->b_mv[l][cats_hevc__mv_index_v1591(p, x, y)];
        if (m.valid && (abs(m.x - n.x) >= 4 || abs(m.y - n.y) >= 4)) {
#ifdef CATS_HEVC_B_DB_TRACE
          if (!p->db_choice)CATS_HEVC_B_DB_TRACE(1);
#endif
          return 1;
        }
      }
#ifdef CATS_HEVC_B_DB_TRACE
    if (!p->db_choice)CATS_HEVC_B_DB_TRACE(2);
#endif
    return 0;
  }
  if (p->mv_map) {
    cats_hevc__mv m = p->mv_map[cats_hevc__mv_index_v1591(p, ax, ay)], n = p->mv_map[cats_hevc__mv_index_v1591(p, x, y)];
    int scale = p->qpel || p->ref_distance == 3 ? 1 : 4;
    if (m.valid != n.valid || abs(m.x - n.x) * scale >= 4 || abs(m.y - n.y) * scale >= 4)return 1;
  }
  return 0;
}
static inline void cats_hevc__db_write(uint16_t *v, int value, int radius, unsigned depth)
{
  *v = cats_hevc__clip_sample((int) * v + cats_hevc__db_clip(value - (int) * v, radius), depth);
}
static void cats_hevc__db_luma(cats_hevc__picture *pic, uint16_t *q, ptrdiff_t across, ptrdiff_t along, int beta, int tc, unsigned keep_p, unsigned keep_q)
{
  int curvature_p = 0, curvature_q = 0, strong = 1;
  unsigned j;
  if (!tc || !beta || (keep_p && keep_q))return;
  for (j = 0; j < 4; j += 3) {
    const uint16_t *v = q + j * along;
    int p0 = v[-across], p1 = v[-2 * across], p2 = v[-3 * across], p3 = v[-4 * across];
    int q0 = v[0], q1 = v[across], q2 = v[2 * across], q3 = v[3 * across];
    int dp = abs(p2 - 2 * p1 + p0), dq = abs(q2 - 2 * q1 + q0);
    curvature_p += dp;
    curvature_q += dq;
    if (2 * (dp + dq) >= (beta >> 2) || abs(p3 - p0) + abs(q3 - q0) >= (beta >> 3) || abs(p0 - q0) >= ((5 * tc + 1) >> 1))strong = 0;
  }
  if (curvature_p + curvature_q >= beta)return;
  for (j = 0; j < 4; j++) {
    uint16_t *v = q + j * along;
    int p0 = v[-across], p1 = v[-2 * across], p2 = v[-3 * across], p3 = v[-4 * across];
    int q0 = v[0], q1 = v[across], q2 = v[2 * across], q3 = v[3 * across];
    if (strong) {
      if (!keep_p) {
        cats_hevc__db_write(v - across, (p2 + 2 * p1 + 2 * p0 + 2 * q0 + q1 + 4) / 8, 2 * tc, pic->depth);
        cats_hevc__db_write(v - 2 * across, (p2 + p1 + p0 + q0 + 2) / 4, 2 * tc, pic->depth);
        cats_hevc__db_write(v - 3 * across, (2 * p3 + 3 * p2 + p1 + p0 + q0 + 4) / 8, 2 * tc, pic->depth);
      }
      if (!keep_q) {
        cats_hevc__db_write(v, (p1 + 2 * p0 + 2 * q0 + 2 * q1 + q2 + 4) / 8, 2 * tc, pic->depth);
        cats_hevc__db_write(v + across, (p0 + q0 + q1 + q2 + 2) / 4, 2 * tc, pic->depth);
        cats_hevc__db_write(v + 2 * across, (p0 + q0 + q1 + 3 * q2 + 2 * q3 + 4) / 8, 2 * tc, pic->depth);
      }
    } else {
      int d = cats_hevc__sar(9 * (q0 - p0) -3 * (q1 - p1) +8, 4), threshold = (beta + (beta >> 1)) >> 3;
      if (abs(d) >= 10 * tc)continue;
      d = cats_hevc__db_clip(d, tc);
      if (!keep_p) {
        v[-across] = cats_hevc__clip_sample(p0 + d, pic->depth);
        if (curvature_p < threshold)cats_hevc__db_write(v - 2 * across, p1 + cats_hevc__sar(((p2 + p0 + 1) >> 1) - p1 + d, 1), tc >> 1, pic->depth);
      }
      if (!keep_q) {
        v[0] = cats_hevc__clip_sample(q0 - d, pic->depth);
        if (curvature_q < threshold)cats_hevc__db_write(v + across, q1 + cats_hevc__sar(((q2 + q0 + 1) >> 1) - q1 - d, 1), tc >> 1, pic->depth);
      }
    }
#ifdef CATS_HEVC_TEST_DEBLOCK
    pic->db_changed += (v[-across] != p0 || v[0] != q0 || v[-2 * across] != p1 || v[across] != q1 || v[-3 * across] != p2 || v[2 * across] != q2);
#endif
#ifdef CATS_HEVC_B_DB_PIX_TRACE
    if (pic->b_slice)CATS_HEVC_B_DB_PIX_TRACE(0, (v[-across] != p0) + (v[0] != q0) + (v[-2 * across] != p1) + (v[across] != q1) + (v[-3 * across] != p2) + (v[2 * across] != q2));
#endif
  }
#ifdef CATS_HEVC_TEST_DEBLOCK
  if (strong)++pic->db_strong;
  else ++pic->db_weak;
#endif
}
static void cats_hevc__db_chroma(cats_hevc__picture *p, uint16_t *v, ptrdiff_t across, ptrdiff_t along, int tc, unsigned keep_p, unsigned keep_q)
{
  unsigned j;
  if (!tc || (keep_p && keep_q))return;
  for (j = 0; j < 4; j++, v += along) {
    int a = v[-across], b = v[0], d = cats_hevc__db_clip(cats_hevc__sar(4 * (b - a) + v[-2 * across] - v[across] + 4, 3), tc);
    if (!keep_p)v[-across] = cats_hevc__clip_sample(a + d, p->depth);
    if (!keep_q)v[0] = cats_hevc__clip_sample(b - d, p->depth);
#ifdef CATS_HEVC_TEST_DEBLOCK
    p->db_changed += (v[-across] != a || v[0] != b);
#endif
#ifdef CATS_HEVC_B_DB_PIX_TRACE
    if (p->b_slice)CATS_HEVC_B_DB_PIX_TRACE(1, (v[-across] != a) + (v[0] != b));
#endif
  }
#ifdef CATS_HEVC_TEST_DEBLOCK
  ++p->db_chroma;
#endif
}
static inline unsigned cats_hevc__db_index(int v, unsigned hi)
{
  return v < 0 ? 0u : (unsigned)v > hi ? hi : (unsigned)v;
}
static void cats_hevc__db_apply(cats_hevc__picture *p)
{
  unsigned hor, k, x, y, qp = p->cfg->qp, scale = 1u << (p->depth - 8);
  int beta_off = 2 * cats_hevc__db_offsets[p->db_choice][0], tc_off = 2 * cats_hevc__db_offsets[p->db_choice][1];
  unsigned beta_idx = cats_hevc__db_index((int)qp + beta_off, 51);
#ifdef CATS_HEVC_B_DB_MODE_TRACE
  if (p->b_slice)CATS_HEVC_B_DB_MODE_TRACE(p->db_choice);
#endif
  if (p->db_choice == 1)return;
  for (hor = 0; hor < 2; hor++)for (k = 0; k < cats_hevc__planes(p->format); k++) {
      /* Only PPS chroma offsets affect deblocking, not slice deltas. */
      int qpc = k ? cats_hevc__chroma_qp_v1502((int)qp + p->pps_chroma[k - 1], p->format, 0) : (int)qp;
      unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
      unsigned w = p->cw >> sx, h = p->ch >> sy, stepx = hor ? 4 : 8, stepy = hor ? 8 : 4;
      ptrdiff_t across = hor ? (ptrdiff_t)w : 1, along = hor ? 1 : (ptrdiff_t)w;
      for (y = hor ? 8u : 0u; y < h; y += stepy)for (x = hor ? 0u : 8u; x < w; x += stepx) {
          unsigned lx = x << sx, ly = y << sy, bs = cats_hevc__db_strength(p, lx, ly, hor);
          unsigned a = cats_hevc__db_pos(p, lx - !hor, ly - hor), b = cats_hevc__db_pos(p, lx, ly);
          unsigned keep_p = p->pcm_map[a], keep_q = p->pcm_map[b];
          uint16_t *v = p->rec[k] + (size_t)y * w + x;
          if (!bs)continue;
          if (!k) {
#ifdef CATS_HEVC_TEST_DEBLOCK
            if (bs == 1)++p->db_bs1;
            else ++p->db_bs2;
            p->db_pcm += keep_p || keep_q;
#endif
            cats_hevc__db_luma(p, v, across, along, (int)(cats_hevc__db_beta[beta_idx]*scale), (int)(cats_hevc__db_tc[cats_hevc__db_index((int)qp + 2 * ((int)bs - 1) + tc_off, 53)]*scale), keep_p, keep_q);
          } else if (bs == 2)cats_hevc__db_chroma(p, v, across, along, (int)(cats_hevc__db_tc[cats_hevc__db_index((int)qpc + 2 + tc_off, 53)]*scale), keep_p, keep_q);
        }
    }
}

static inline int cats_hevc__sao_alloc(cats_hevc__picture *p)
{
  if (!p->sao && !p->deblock)return 1;
  p->pcm_map = (uint8_t*)malloc((size_t)p->cw * p->ch / 64);
  if (p->deblock) {
    p->db_map = (uint8_t*)malloc((size_t)p->cw * p->ch / 64);
    if (!p->db_map)return 0;
  }
  if (p->db_adapt) {
    size_t ca = (size_t)p->cw * p->ch;
    p->db_raw = (uint16_t*)malloc((ca + 2 * cats_hevc__chroma_area(ca, p->format)) * sizeof(*p->db_raw));
    if (!p->db_raw)return 0;
  }
  if (!p->sao)return p->pcm_map != NULL;
  p->sao_map = (cats_hevc__sao_ctu*)malloc((size_t)((p->cw + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p)) * ((p->ch + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p)) * sizeof(*p->sao_map));
  p->sao_rows = (uint16_t*)malloc(2u * p->cw * sizeof(*p->sao_rows));
  if (p->sao_joint) {
    size_t ctus = (size_t)((p->cw + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p)) * ((p->ch + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p));
    p->sao_joint_maps = (cats_hevc__sao_ctu*)malloc(ctus * CATS_HEVC__DB_MODES * sizeof(*p->sao_joint_maps));
    if (!p->sao_joint_maps)return 0;
  }
  return p->pcm_map && p->sao_map && p->sao_rows;
}

static uint64_t cats_hevc__picture_sse(const cats_hevc__picture *p);
/* All candidates share the same byte-aligned CABAC payload and CU maps. Only
 * slice header and the reconstructed pixels differ. Measure complete escaped
 * NAL size (including zero words), apply the actual filters, then select RD.
 * No extra motion/transform/CABAC passes for the six filter choices. */
static inline int cats_hevc__db_emit(cats_hevc__picture *p, cats_hevc__buf *result,
                                     const cats_hevc__buf *payload, unsigned poc, int delta, unsigned enabled)
{
  cats_hevc__buf *h = &p->db_header;
  h->n = 0;
  h->used = 0;
  if (p->inter && p->future_b)cats_hevc__future_slice_header_v1532_v1582(h, poc, delta, p->b_slice, p->future_distance, p->future_forward_distance, p->future_keep_forward, p->sao, enabled, p->format, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1], 1, p->db_choice, (p->b_slice ? p->weighted_b : p->weighted_p) ? &p->wp : NULL, p->merge_list ? 5u : 1u, p->tmvp_future | (p->tmvp_anchor && p->col_anchor_dist ? 2u : 0u));
  else if (p->inter && p->low_delay_b)cats_hevc__ld_slice_header_v1532_v1582(h, poc, delta, p->b_slice, p->sao, enabled, p->format, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1], 1, p->db_choice, (p->b_slice ? p->weighted_b : p->weighted_p) ? &p->wp : NULL, p->merge_list ? 5u : 1u, p->tmvp_ld | (p->tmvp_ld_p_active ? 2u : 0u));
  else if (p->inter)cats_hevc__p_slice_header_qp_v1532_v1579(h, poc, delta, p->ref_distance, p->sao, enabled, p->format, 1, p->db_choice, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1], p->weighted_p ? &p->wp : NULL, p->merge_list ? 5u : 1u, p->tmvp);
  else cats_hevc__slice_header_qp_v1502(h, delta, p->sao, enabled, p->format, 1, p->db_choice, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1]);
  cats_hevc__slice_nal_parts_tid(result, h, payload, p->cabac.bins, p->cw, p->ch, p->depth, p->inter ? (p->future_b && p->b_slice && !p->future_ref_b ? 0 : 1) : 20, p->format, p->temporal_id);
  return result->bad ? -2 : 0;
}
static int cats_hevc__db_select(cats_hevc__picture *p, cats_hevc__buf *result,
                                const cats_hevc__buf *payload, unsigned poc, int delta, unsigned enabled)
{
  size_t ca = (size_t)p->cw * p->ch, bytes = (ca + 2 * cats_hevc__chroma_area(ca, p->format)) * sizeof(uint16_t);
  size_t start = result->n, best_size = 0;
  uint64_t lambda = cats_hevc__sao_lambda(p), best_cost = 0;
  unsigned i, best = 0;
#ifdef CATS_HEVC_TEST_SAO
  size_t sc = p->sao_ctus, sh = p->sao_chroma, sp = p->sao_pixels, se = p->sao_edges, sec = p->sao_edge_chroma;
#endif
  memcpy(p->db_raw, p->rec[0], bytes);
#ifdef CATS_HEVC_TEST_FORCE_DB_CHOICE
  /* Test-only exercise of every legal slice override; never active in CLI. */
  if (CATS_HEVC_TEST_FORCE_DB_CHOICE >= 0 && CATS_HEVC_TEST_FORCE_DB_CHOICE < (int)CATS_HEVC__DB_MODES) {
    p->db_choice = (unsigned)CATS_HEVC_TEST_FORCE_DB_CHOICE;
    cats_hevc__db_apply(p);
    if (enabled)cats_hevc__sao_apply(p);
    return cats_hevc__db_emit(p, result, payload, poc, delta, enabled);
  }
#endif
  for (i = 0; i <= CATS_HEVC__DB_MODES; i++) {
    size_t n;
    uint64_t cost;
    if (i == CATS_HEVC__DB_MODES && best == i - 1)return 0;
    p->db_choice = i == CATS_HEVC__DB_MODES ? best : i;
    if (i)memcpy(p->rec[0], p->db_raw, bytes);
    result->n = start;
    result->used = 0;
#ifdef CATS_HEVC_TEST_SAO
    p->sao_ctus = sc;
    p->sao_chroma = sh;
    p->sao_pixels = sp;
    p->sao_edges = se;
    p->sao_edge_chroma = sec;
#endif
    cats_hevc__db_apply(p);
    if (enabled)cats_hevc__sao_apply(p);
    if (cats_hevc__db_emit(p, result, payload, poc, delta, enabled))return -2;
    if (i == CATS_HEVC__DB_MODES)return 0;
    n = result->n - start;
    cost = cats_hevc__picture_sse(p) +8 * lambda * n;
    if (!i || ((p->sao_limit && (uint64_t)best_size > p->sao_limit) ?
               ((uint64_t)n <= p->sao_limit || n < best_size) :
               ((!p->sao_limit || (uint64_t)n <= p->sao_limit) && cost < best_cost))) {
      best = i;
      best_size = n;
      best_cost = cost;
    }
  }
  return -2;
}

/* Atomic output: only success assigns out, bytes and optional stats. The
 * caller owns the result and releases it with free(). */
/* Encode one candidate from the same committed reference, with its own
 * CABAC contexts and QP. Rejected candidates never alter committed statistics
 * or the output prefix. The caller restores rec before retrying a P picture. */
static inline int cats_hevc__encode_candidate_pass(cats_hevc__picture *p,
    cats_hevc__buf *result, cats_hevc__buf *rbsp, unsigned poc, int delta, unsigned enabled)
{
  unsigned x, y;
  uint8_t merge_ctx = cats_hevc__ctx_init(153, p->cfg->qp), type_ctx = cats_hevc__ctx_init(p->inter ? 185 : 200, p->cfg->qp);
  size_t coded_area = (size_t)p->cw * p->ch;
  /* Work around legacy inverse-quantizer bugs without changing normative QP.
   * FFmpeg 7.1.5 misses 12-bit QP' 74/75; libde265 1.0.15 omits the
   * RExt chroma min(qPi,51). PCM has no inverse transform. Its filter
   * bypass also avoids old decoder differences in chroma deblocking. */
  p->compat_pcm = 0;
  if (p->legacy_decoder_compat && !p->cfg->lossless) {
    unsigned k;
    if (p->depth == 12 && p->cfg->qp >= 50)p->compat_pcm = 1;
    for (k = 1; k < cats_hevc__planes(p->format); k++) {
      int base = (int)p->cfg->qp + p->pps_chroma[k - 1], qpi = base + p->slice_chroma[k - 1];
      int qpc = cats_hevc__chroma_qp_v1502(qpi, p->format, -6 * (int)(p->depth - 8));
      if ((p->format != CATS_HEVC_420 && (qpi > 51 || base > 51)) || (p->depth == 12 && qpc >= 50))p->compat_pcm = 1;
    }
  }
  if (p->large_depth) {
    memset(p->large_depth, 0, coded_area / 64);
    if (p->intra_map)memset(p->intra_map, 1, coded_area / 64);
    if (p->db_map)memset(p->db_map, 0, coded_area / 64);
  }
  if (p->pcm_map)memset(p->pcm_map, 0, coded_area / 64);
  if (p->inter) {
    memset(p->skip_map, 0, coded_area / 64);
    if (p->mv_map)memset(p->mv_map, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(p) * sizeof(*p->mv_map));
    if (p->b_slice && p->b_mv[0]) {
      memset(p->b_mv[0], 0, coded_area / 64 * cats_hevc__mv_cells_v1591(p)*sizeof(*p->b_mv[0]));
      memset(p->b_mv[1], 0, coded_area / 64 * cats_hevc__mv_cells_v1591(p)*sizeof(*p->b_mv[1]));
    }
    cats_hevc__contexts_p(&p->ctx, p->cfg->qp);
    p->ctx.two_refs = (uint8_t)(p->ref_distance == 3);
    p->ctx.b_slice = (uint8_t)p->b_slice;
    p->ctx.ctu64_b = (uint8_t)(p->ctu_size == 64);
    p->ctx.max_merge = (uint8_t)(p->merge_list ? 5u : 1u);
    if (!p->db_adapt) {
      if (p->future_b)cats_hevc__future_slice_header_v1532_v1582(rbsp, poc, delta, p->b_slice, p->future_distance, p->future_forward_distance, p->future_keep_forward, p->sao, enabled, p->format, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1], 0, 0, (p->b_slice ? p->weighted_b : p->weighted_p) ? &p->wp : NULL, p->merge_list ? 5u : 1u, p->tmvp_future | (p->tmvp_anchor && p->col_anchor_dist ? 2u : 0u));
      else if (p->low_delay_b)cats_hevc__ld_slice_header_v1532_v1582(rbsp, poc, delta, p->b_slice, p->sao, enabled, p->format, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1], 0, 0, (p->b_slice ? p->weighted_b : p->weighted_p) ? &p->wp : NULL, p->merge_list ? 5u : 1u, p->tmvp_ld | (p->tmvp_ld_p_active ? 2u : 0u));
      else cats_hevc__p_slice_header_qp_v1532_v1579(rbsp, poc, delta, p->ref_distance, p->sao, enabled, p->format, 0, 0, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1], p->weighted_p ? &p->wp : NULL, p->merge_list ? 5u : 1u, p->tmvp);
    }
    ++p->stats.inter_frames;
  } else {
    cats_hevc__contexts(&p->ctx, p->cfg->qp);
    if (!p->db_adapt)cats_hevc__slice_header_qp_v1502(rbsp, delta, p->sao, enabled, p->format, 0, 0, p->slice_chroma_present, p->slice_chroma[0], p->slice_chroma[1]);
    ++p->stats.key_frames;
  }
  p->ctx.tu8 = (uint8_t)p->tu8;
  p->ctx.amp = (uint8_t)p->amp_pu;
  p->ctx.rect_lossless = (uint8_t)p->rect_lossless;
  p->ctx.ts_enabled = (uint8_t)p->transform_skip;
  p->ctx.rdpcm_enabled = (uint8_t)p->rdpcm;
  p->ctx.residual.entropy_tools = (uint8_t)p->rext_entropy;
  cats_hevc__cabac_init(&p->cabac, rbsp);
  for (y = 0; y < p->ch; y += cats_hevc__ctu_v1574(p)) for (x = 0; x < p->cw; x += cats_hevc__ctu_v1574(p)) {
      unsigned ctu = cats_hevc__ctu_v1574(p);
      size_t budget = (size_t)2560 * (ctu / 32) * (ctu / 32) * p->depth * cats_hevc__blocks(p->format) / 6u;
      size_t before = p->cabac.read_bits, used;
      if (p->cu_rd) {
        unsigned nx = p->cw - x < ctu ? p->cw - x : ctu, ny = p->ch - y < ctu ? p->ch - y : ctu;
        p->ctu_start = before;
        p->ctu_left = (nx / 8) * (ny / 8);
        p->ctu_budget = budget;
      }
      if (enabled)cats_hevc__sao_bins(p, x, y, &merge_ctx, &type_ctx);
      cats_hevc__tree(p, x, y, ctu);
      cats_hevc__term(&p->cabac, x + ctu >= p->cw && y + ctu >= p->ch);
      used = p->cabac.read_bits - before;
      if (used > p->stats.max_ctu_read_bits)p->stats.max_ctu_read_bits = used;
      if (used > budget)rbsp->bad = 1;
    }
  cats_hevc__finish(&p->cabac);
  if (p->db_adapt) {
    if (rbsp->bad || result->bad || p->trial.bad || cats_hevc__db_select(p, result, rbsp, poc, delta, enabled))return -2;
  } else cats_hevc__slice_nal_parts_tid(result, NULL, rbsp, p->cabac.bins, p->cw, p->ch, p->depth, p->inter ? (p->future_b && p->b_slice && !p->future_ref_b ? 0 : 1) : 20, p->format, p->temporal_id);
  if (result->bad || rbsp->bad || p->trial.bad)return -2;
  rbsp->n = 0;
  rbsp->used = 0;
  ++p->stats.frames;
  if (!p->db_adapt) {
    if (p->deblock)cats_hevc__db_apply(p);
    if (enabled)cats_hevc__sao_apply(p);
  }
  return 0;
}
/* Joint in-loop search. The no-SAO pass already gives an unfiltered image
 * (db_raw) and immutable CU metadata. Derive a portfolio of SAO maps from
 * each deblock mode, legacy winner first. Deduplicate maps before replaying
 * CABAC; each replay evaluates all six deblock modes on its own raw pixels.
 * Include the no-SAO result, respect the same actual NAL budget and reject
 * PCM-unsafe maps. Restore only the selected candidate, not trial stats.
 * Local search at fixed reference/QP, not a global GOP optimization. */
static int cats_hevc__encode_joint_sao(cats_hevc__picture *p,
                                       cats_hevc__buf *result, cats_hevc__buf *rbsp, unsigned poc, int delta)
{
  cats_hevc_stats saved = p->stats;
  size_t ca = (size_t)p->cw * p->ch, bytes = (ca + 2 * cats_hevc__chroma_area(ca, p->format)) * sizeof(uint16_t);
  size_t ctus = (size_t)((p->cw + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p)) * ((p->ch + cats_hevc__ctu_v1574(p) -1) / cats_hevc__ctu_v1574(p)), mapbytes = ctus * sizeof(*p->sao_map);
  size_t start = result->n, best_size;
  uint64_t lambda = cats_hevc__sao_lambda(p), best_cost;
  unsigned pilot, i, j, count = 0, best = 0, last = 0;
#ifdef CATS_HEVC_TEST_JOINT
  unsigned sources[CATS_HEVC__DB_MODES];
  p->joint_count = p->joint_winner = p->joint_source = p->joint_pilot = 0;
#endif
#ifdef CATS_HEVC_TEST_INTRA_HIST
  size_t ih[35], ch[5];
  memcpy(ih, p->intra_hist, sizeof(ih));
  memcpy(ch, p->chroma_hist, sizeof(ch));
#endif
#ifdef CATS_HEVC_TEST_SAO
  size_t sc = p->sao_ctus, sh = p->sao_chroma, sm = p->sao_merges, sp = p->sao_pixels, se = p->sao_edges, sec = p->sao_edge_chroma;
#endif
  if (cats_hevc__encode_candidate_pass(p, result, rbsp, poc, delta, 0))return -2;
  pilot = p->db_choice;
#ifdef CATS_HEVC_TEST_JOINT
  p->joint_pilot = p->joint_source = pilot;
#endif
  best_size = result->n - start;
  best_cost = cats_hevc__picture_sse(p) +8 * lambda * best_size;
  for (i = 0; i < CATS_HEVC__DB_MODES; i++) {
    /* Cyclic order preserves the old single-map proposal first. */
    if (i) {
      p->db_choice = (pilot + i) % CATS_HEVC__DB_MODES;
      memcpy(p->rec[0], p->db_raw, bytes);
      cats_hevc__db_apply(p);
    }
    if (!cats_hevc__sao_select(p))continue;
    for (j = 0; j < count; j++)if (!memcmp(p->sao_map, p->sao_joint_maps + (size_t)j * ctus, mapbytes))break;
    if (j == count) {
      memcpy(p->sao_joint_maps + (size_t)count * ctus, p->sao_map, mapbytes);
#ifdef CATS_HEVC_TEST_JOINT
      sources[count] = p->db_choice;
#endif
      ++count;
    }
  }
  if (!count) {
    /* Map derivation changed the pixels, but not the pilot payload/maps. */
    memcpy(p->rec[0], p->db_raw, bytes);
    p->db_choice = pilot;
    cats_hevc__db_apply(p);
    return 0;
  }
#ifdef CATS_HEVC_TEST_JOINT
  p->joint_count = count;
#endif
  /* Candidate zero denotes the original no-SAO pilot. A nonzero index
   * denotes a distinct SAO map. Replay the winner only if necessary. */
  for (i = 1; i <= count + 1; i++) {
    unsigned idx = i == count + 1 ? best : i;
    size_t n;
    uint64_t cost;
    if (i == count + 1 && last == best)break;
    result->n = start;
    result->used = 0;
    p->stats = saved;
    if (p->inter)memcpy(p->rec[0], p->ref[0], bytes);
#ifdef CATS_HEVC_TEST_INTRA_HIST
    memcpy(p->intra_hist, ih, sizeof(ih));
    memcpy(p->chroma_hist, ch, sizeof(ch));
#endif
#ifdef CATS_HEVC_TEST_SAO
    p->sao_ctus = sc;
    p->sao_chroma = sh;
    p->sao_merges = sm;
    p->sao_pixels = sp;
    p->sao_edges = se;
    p->sao_edge_chroma = sec;
#endif
    if (idx)memcpy(p->sao_map, p->sao_joint_maps + (size_t)(idx - 1) * ctus, mapbytes);
    if (cats_hevc__encode_candidate_pass(p, result, rbsp, poc, delta, idx != 0))return -2;
    last = idx;
    if (idx && !cats_hevc__sao_pcm_safe(p)) {
      if (i == count + 1)return -2; /* deterministic replay must be safe */
      continue;
    }
    if (i == count + 1)break;
    n = result->n - start;
    cost = cats_hevc__picture_sse(p) +8 * lambda * n;
    if ((p->sao_limit && (uint64_t)best_size > p->sao_limit) ?
        n < best_size : ((!p->sao_limit || (uint64_t)n <= p->sao_limit) && cost < best_cost)) {
      best = idx;
      best_size = n;
      best_cost = cost;
    }
  }
#ifdef CATS_HEVC_TEST_JOINT
  p->joint_winner = best;
  p->joint_source = best ? sources[best - 1] : pilot;
#endif
#ifdef CATS_HEVC_TEST_SAO
  if (best)++p->sao_slices;
  else ++p->sao_rejected;
#endif
  return 0;
}

/* Trial an unfiltered slice, derive BO/EO parameters, replay with the standard
 * SAO syntax (BO/EO) and filtered reconstruction. Compare actual escaped bytes/SSE;
 * if the filter does not improve RD, replay the unfiltered slice. References
 * are kept immutable during all passes, including zero-radius motion. */
static inline int cats_hevc__encode_candidate(cats_hevc__picture *p,
    cats_hevc__buf *result, cats_hevc__buf *rbsp, unsigned poc, int delta)
{
  cats_hevc_stats saved;
  size_t start, ca, bytes, base_size;
  uint64_t base_cost, lambda;
  unsigned pass;
#ifdef CATS_HEVC_TEST_INTRA_HIST
  size_t ih[35], ch[5];
#endif
#ifdef CATS_HEVC_TEST_SAO
  size_t old_ctus, old_chroma, old_merges, old_pixels, old_edges, old_edge_chroma;
#endif
  if (p->sao_joint)return cats_hevc__encode_joint_sao(p, result, rbsp, poc, delta);
  if (!p->sao)return cats_hevc__encode_candidate_pass(p, result, rbsp, poc, delta, 0);
  saved = p->stats;
  start = result->n;
  ca = (size_t)p->cw * p->ch;
  bytes = (ca + 2 * cats_hevc__chroma_area(ca, p->format)) * sizeof(uint16_t);
  lambda = cats_hevc__sao_lambda(p);
#ifdef CATS_HEVC_TEST_INTRA_HIST
  memcpy(ih, p->intra_hist, sizeof(ih));
  memcpy(ch, p->chroma_hist, sizeof(ch));
#endif
#ifdef CATS_HEVC_TEST_SAO
  old_ctus = p->sao_ctus;
  old_chroma = p->sao_chroma;
  old_merges = p->sao_merges;
  old_pixels = p->sao_pixels;
  old_edges = p->sao_edges;
  old_edge_chroma = p->sao_edge_chroma;
#endif
  if (cats_hevc__encode_candidate_pass(p, result, rbsp, poc, delta, 0))return -2;
  if (!cats_hevc__sao_select(p))return 0;
  base_size = result->n - start;
  base_cost = cats_hevc__picture_sse(p) +8 * lambda * base_size;
  for (pass = 1; pass <= 2; pass++) {
    result->n = start;
    result->used = 0;
    p->stats = saved;
    if (p->inter)memcpy(p->rec[0], p->ref[0], bytes);
#ifdef CATS_HEVC_TEST_INTRA_HIST
    memcpy(p->intra_hist, ih, sizeof(ih));
    memcpy(p->chroma_hist, ch, sizeof(ch));
#endif
    if (cats_hevc__encode_candidate_pass(p, result, rbsp, poc, delta, pass == 1))return -2;
    if (pass == 2)return 0;
    /* Keep a fitting unfiltered candidate when the SAO overhead would
     * exceed the AU budget; if neither fits prefer the smaller trial. */
    if (cats_hevc__sao_pcm_safe(p) && ((!p->sao_limit || (uint64_t)base_size <= p->sao_limit) ?
                                       ((!p->sao_limit || (uint64_t)(result->n - start) <= p->sao_limit) && cats_hevc__picture_sse(p) +8 * lambda * (result->n - start) < base_cost) :
                                       (result->n - start < base_size))) {
#ifdef CATS_HEVC_TEST_SAO
      ++p->sao_slices;
#endif
      return 0;
    }
#ifdef CATS_HEVC_TEST_SAO
    p->sao_ctus = old_ctus;
    p->sao_chroma = old_chroma;
    p->sao_merges = old_merges;
    p->sao_pixels = old_pixels;
    p->sao_edges = old_edges;
    p->sao_edge_chroma = old_edge_chroma;
    ++p->sao_rejected;
#endif
  }
  return -2;
}

/* Compare the old table, the independently fitted denominators and a shorter
 * identity header using actual escaped NAL bytes and filtered reconstruction.
 * Fixed mode uses the requested denominator pair even when identity wins.
 * Restore the reference before every trial, and replay the winning candidate
 * if necessary. No additional full-picture buffers. */
static int cats_hevc__encode_wp_denoms_v1534(cats_hevc__picture *p, cats_hevc__buf *result, cats_hevc__buf *rbsp, unsigned poc, int delta)
{
  cats_hevc__wp_v1531 t[4], fit;
  cats_hevc_stats saved = p->stats;
  size_t start = result->n, ca = (size_t)p->cw * p->ch, bytes = (ca + 2 * cats_hevc__chroma_area(ca, p->format)) * sizeof(uint16_t), sz[4];
  uint64_t cost[4], lambda = cats_hevc__sao_lambda(p);
  unsigned lists = p->b_slice || p->ref_distance == 3 ? 2u : 1u, count = 1, i, j, winner = 0, active[4];
  p->wp_list = 0;
  if (p->wp_denom_mode == 2)cats_hevc__wp_identity_v1534(&t[0], p->wp_luma_denom, p->wp_chroma_denom);
  else {
    cats_hevc__wp_identity_v1531(&t[0]);
    if (cats_hevc__wp_fit_v1532(p, lists))t[count++] = p->wp;
  }
  cats_hevc__wp_fit_denoms_v1534(p, lists, &fit);
  for (j = 0; j < count; j++)if (!memcmp(&fit, &t[j], sizeof(fit)))break;
  if (j == count)t[count++] = fit;
  if (p->wp_denom_mode == 1) {
    cats_hevc__wp_identity_v1534(&fit, 0, 0);
    for (j = 0; j < count; j++)if (!memcmp(&fit, &t[j], sizeof(fit)))break;
    if (j == count)t[count++] = fit;
  }
  for (i = 0; i < count; i++) {
    p->wp = t[i];
    p->wp_active = active[i] = cats_hevc__wp_active_v1534(&t[i], p->format, lists);
    result->n = start;
    result->used = 0;
    p->stats = saved;
    memcpy(p->rec[0], p->ref[0], bytes);
    if (cats_hevc__encode_candidate(p, result, rbsp, poc, delta))return -2;
    sz[i] = result->n - start;
    cost[i] = cats_hevc__picture_sse(p) +8 * lambda * sz[i];
    if (i && ((p->sao_limit && (uint64_t)sz[winner] > p->sao_limit) ? sz[i] < sz[winner] :
              ((!p->sao_limit || (uint64_t)sz[i] <= p->sao_limit) && cost[i] < cost[winner])))winner = i;
  }
  if (winner != count - 1) {
    p->wp = t[winner];
    p->wp_active = active[winner];
    result->n = start;
    result->used = 0;
    p->stats = saved;
    memcpy(p->rec[0], p->ref[0], bytes);
    if (cats_hevc__encode_candidate(p, result, rbsp, poc, delta))return -2;
  }
  CATS_HEVC_WP_DENOM_TRACE(p->wp.denom[0], p->wp.denom[1], p->wp_active);
  return 0;
}

/* Compare identity and fitted table with actual escaped slice size and SSE,
 * including in-loop filter selection. Replay the identity candidate if it
 * wins; no extra picture allocation. Stats are restored before each trial. */
static int cats_hevc__encode_weighted_auto_v1535(cats_hevc__picture *p, cats_hevc__buf *result,
    cats_hevc__buf *rbsp, unsigned poc, int delta)
{
  cats_hevc_stats saved = p->stats;
  cats_hevc__wp_v1531 fit;
  size_t start = result->n, base_size, sz, ca = (size_t)p->cw * p->ch;
  size_t bytes = (ca + 2 * cats_hevc__chroma_area(ca, p->format)) * sizeof(uint16_t);
  uint64_t lambda, base_cost, cost;
  unsigned active;
  if (!p->inter || !(p->b_slice ? p->weighted_b : p->weighted_p))return cats_hevc__encode_candidate(p, result, rbsp, poc, delta);
  if (p->wp_denom_mode)return cats_hevc__encode_wp_denoms_v1534(p, result, rbsp, poc, delta);
  p->wp_list = 0;
  active = p->b_slice ? cats_hevc__wp_fit_v1531(p) : cats_hevc__wp_fit_v1532(p, p->ref_distance == 3 ? 2u : 1u);
  fit = p->wp;
  p->wp_active = 0;
  cats_hevc__wp_identity_v1531(&p->wp);
  if (cats_hevc__encode_candidate(p, result, rbsp, poc, delta))return -2;
  if (!active)return 0;
  lambda = cats_hevc__sao_lambda(p);
  base_size = result->n - start;
  base_cost = cats_hevc__picture_sse(p) +8 * lambda * base_size;
  p->wp = fit;
  p->wp_active = 1;
  result->n = start;
  result->used = 0;
  p->stats = saved;
  memcpy(p->rec[0], p->ref[0], bytes);
  if (cats_hevc__encode_candidate(p, result, rbsp, poc, delta))return -2;
  sz = result->n - start;
  cost = cats_hevc__picture_sse(p) +8 * lambda * sz;
  if ((p->sao_limit && (uint64_t)base_size > p->sao_limit) ? sz < base_size :
      ((!p->sao_limit || (uint64_t)sz <= p->sao_limit) && cost < base_cost))return 0;
  p->wp_active = 0;
  cats_hevc__wp_identity_v1531(&p->wp);
  result->n = start;
  result->used = 0;
  p->stats = saved;
  memcpy(p->rec[0], p->ref[0], bytes);
  return cats_hevc__encode_candidate(p, result, rbsp, poc, delta);
}

/* Direct application and measured RD competition for the requested table.
 * The automatic path is unchanged and is replayed if it wins. */
static int cats_hevc__encode_weighted_v1531(cats_hevc__picture *p, cats_hevc__buf *result,
    cats_hevc__buf *rbsp, unsigned poc, int delta)
{
  const cats_hevc_weight_frame_v1535 *w = p->weight_frame;
  cats_hevc_stats saved = p->stats;
  size_t start = result->n, base_size = 0, sz, ca = (size_t)p->cw * p->ch;
  size_t bytes = (ca + 2 * cats_hevc__chroma_area(ca, p->format)) * sizeof(uint16_t);
  uint64_t lambda = cats_hevc__sao_lambda(p), base_cost = 0, cost;
  unsigned lists = p->b_slice || p->ref_distance == 3 ? 2u : 1u;
  if (!p->inter || !(p->b_slice ? p->weighted_b : p->weighted_p) || !w || !w->mode)
    return cats_hevc__encode_weighted_auto_v1535(p, result, rbsp, poc, delta);
  if (w->mode == CATS_HEVC_WEIGHT_CANDIDATE) {
    if (cats_hevc__encode_weighted_auto_v1535(p, result, rbsp, poc, delta))return -2;
    base_size = result->n - start;
    base_cost = cats_hevc__picture_sse(p) +8 * lambda * base_size;
    result->n = start;
    result->used = 0;
    p->stats = saved;
    memcpy(p->rec[0], p->ref[0], bytes);
  }
  p->wp_list = 0;
  memcpy(p->wp.denom, w->denom, sizeof(p->wp.denom));
  memcpy(p->wp.w, w->weight, sizeof(p->wp.w));
  memcpy(p->wp.o, w->offset, sizeof(p->wp.o));
  p->wp_active = cats_hevc__wp_active_v1534(&p->wp, p->format, lists);
  if (cats_hevc__encode_candidate(p, result, rbsp, poc, delta))return -2;
  if (w->mode == CATS_HEVC_WEIGHT_FORCE)return 0;
  sz = result->n - start;
  cost = cats_hevc__picture_sse(p) +8 * lambda * sz;
  if ((p->sao_limit && (uint64_t)base_size > p->sao_limit) ? sz < base_size :
      ((!p->sao_limit || (uint64_t)sz <= p->sao_limit) && cost < base_cost))return 0;
  result->n = start;
  result->used = 0;
  p->stats = saved;
  memcpy(p->rec[0], p->ref[0], bytes);
  return cats_hevc__encode_weighted_auto_v1535(p, result, rbsp, poc, delta);
}

/* Restore the selected reconstruction and source history before a slice trial.
 * Source plane pointers all point into a single contiguous input sequence. */
static void cats_hevc__restore_reference(cats_hevc__picture *p, uint16_t *ref, size_t rec_bytes, unsigned distance)
{
  size_t ca = (size_t)p->cw * p->ch, cc = cats_hevc__chroma_area(ca, p->format);
  size_t fs = cats_hevc_format_frame_samples(p->cfg->width, p->cfg->height, p->format);
  unsigned k;
  p->ref[0] = ref;
  p->ref[1] = ref + ca;
  p->ref[2] = p->ref[1] + cc;
  for (k = 0; k < 3; k++) {
    if (p->depth == 8)p->previous[k] = (const uint8_t *)p->src[k] - fs * distance;
    else p->previous[k] = (const uint16_t*)p->src[k] - fs * distance;
  }
  memcpy(p->rec[0], ref, rec_bytes);
  p->ref_distance = distance;
}
static uint64_t cats_hevc__picture_sse(const cats_hevc__picture *p)
{
  uint64_t sse = 0;
  unsigned k, x, y;
  for (k = 0; k < cats_hevc__planes(p->format); k++) {
    unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
    unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx;
    for (y = 0; y < h; y++)for (x = 0; x < w; x++) {
        int d = (int)cats_hevc__sample(p->src[k], (size_t)y * w + x, p->depth) - p->rec[k][(size_t)y * stride + x];
        sse += (uint64_t)(d * d);
      }
  }
  return sse;
}
/* Compare actual escaped NAL bytes and cropped picture SSE, not an estimated
 * motion cost. If a rate limit is present, prefer a fitting reference; if
 * neither fits, return the smaller candidate so the QP search can continue.
 * Replaying the first candidate avoids a fourth full-picture allocation. */
static int cats_hevc__encode_ref2(cats_hevc__picture *p, cats_hevc__buf *result,
                                  cats_hevc__buf *rbsp, unsigned poc, int delta, uint16_t *recent, uint16_t *older,
                                  size_t rec_bytes, uint64_t available)
{
  cats_hevc_stats saved = p->stats;
#ifdef CATS_HEVC_TEST_SAO
  size_t ss = p->sao_slices, sc = p->sao_ctus, sh = p->sao_chroma, sm = p->sao_merges, sp = p->sao_pixels, sr = p->sao_rejected, se = p->sao_edges, sec = p->sao_edge_chroma;
#endif
#ifdef CATS_HEVC_TEST_INTRA_HIST
  size_t ih[35], ch[5];
  memcpy(ih, p->intra_hist, sizeof(ih));
  memcpy(ch, p->chroma_hist, sizeof(ch));
#endif
  uint64_t lambda = ((UINT64_C(1) << (p->cfg->qp / 3)) * (UINT64_C(1) << (2 * (p->depth - 8))) + 8) / 16;
  uint64_t cost[3];
  size_t start = result->n, sz[3], ca = (size_t)p->cw * p->ch;
  unsigned i, winner = 0, count = p->cu_ref_search ? 3u : 2u;
  p->alt_ref[0] = older;
  p->alt_ref[1] = older + ca;
  p->alt_ref[2] = p->alt_ref[1] + cats_hevc__chroma_area(ca, p->format);
  if (!lambda)lambda = 1;
  for (i = 0; i < count; i++) {
    result->n = start;
    result->used = 0;
    p->stats = saved;
#ifdef CATS_HEVC_TEST_SAO
    p->sao_slices = ss;
    p->sao_ctus = sc;
    p->sao_chroma = sh;
    p->sao_merges = sm;
    p->sao_pixels = sp;
    p->sao_rejected = sr;
    p->sao_edges = se;
    p->sao_edge_chroma = sec;
#endif
#ifdef CATS_HEVC_TEST_INTRA_HIST
    memcpy(p->intra_hist, ih, sizeof(ih));
    memcpy(p->chroma_hist, ch, sizeof(ch));
#endif
    cats_hevc__restore_reference(p, i == 1 ? older : recent, rec_bytes, i == 1 ? 2u : 1u);
    p->ref_distance = i + 1;
    if (cats_hevc__encode_weighted_v1531(p, result, rbsp, poc, delta))return -2;
    sz[i] = result->n - start;
    /* Bound: <=4096x4096x3 samples at 12 bits, and a bounded slice. */
    cost[i] = cats_hevc__picture_sse(p) +8 * lambda * sz[i];
  }
  for (i = 1; i < count; i++) {
    if ((uint64_t)sz[winner] > available) {
      if ((uint64_t)sz[i] <= available || sz[i] < sz[winner])winner = i;
    } else if ((uint64_t)sz[i] <= available && cost[i] < cost[winner])winner = i;
  }
  if (winner == count - 1)return 0;
  result->n = start;
  result->used = 0;
  p->stats = saved;
#ifdef CATS_HEVC_TEST_SAO
  p->sao_slices = ss;
  p->sao_ctus = sc;
  p->sao_chroma = sh;
  p->sao_merges = sm;
  p->sao_pixels = sp;
  p->sao_rejected = sr;
  p->sao_edges = se;
  p->sao_edge_chroma = sec;
#endif
#ifdef CATS_HEVC_TEST_INTRA_HIST
  memcpy(p->intra_hist, ih, sizeof(ih));
  memcpy(p->chroma_hist, ch, sizeof(ch));
#endif
  cats_hevc__restore_reference(p, winner == 1 ? older : recent, rec_bytes, winner + 1);
  return cats_hevc__encode_weighted_v1531(p, result, rbsp, poc, delta);
}

/* Exact rational byte clock. Bound products before multiplying; reject
 * theoretical unrepresentable budgets rather than wrapping the counters. */
static inline int cats_hevc__rate_budget(const cats_hevc_config *cfg,
    const cats_hevc_rate_config *rate, size_t frames, uint64_t *total,
    uint64_t *step, uint64_t *rem, uint64_t *den)
{
  uint64_t a, whole, extra;
  if (!rate->target_bps || rate->min_qp > rate->max_qp || rate->max_qp > 51 ||
      cfg->lossless || frames > UINT32_MAX || frames > SIZE_MAX / 378)return 0;
  a = (uint64_t)rate->target_bps * cfg->fps_den;
  *den = (uint64_t)8 * cfg->fps_num;
  *step = a / *den;
  *rem = a % *den;
  if ((*step && frames > UINT64_MAX / *step) || (*rem && frames > UINT64_MAX / *rem))return 0;
  whole = *step * frames;
  extra = *rem * frames / *den;
  if (whole > UINT64_MAX - extra)return 0;
  *total = whole + extra;
  return 1;
}

static inline int cats_hevc__qp_options_valid_v1502(const cats_hevc_qp_options_v1502 *o, size_t frames, unsigned format, unsigned lossless, int rate)
{
  size_t i;
  if (!o)return 1;
  if (o->legacy_decoder_compat > 1 || o->cb_offset < -12 || o->cb_offset > 12 || o->cr_offset < -12||o->cr_offset > 12)return 0;
  if ((format == CATS_HEVC_400 || lossless) && (o->cb_offset || o->cr_offset))return 0;
  if (!o->schedule)return o->schedule_count == 0;
  if (rate || lossless || o->schedule_count != frames)return 0;
  for (i = 0; i < frames; i++) {
    const cats_hevc_frame_qp_v1502 *q = o->schedule + i;
    if (q->qp > 51 || q->cb_delta < -12 || q->cb_delta > 12 || q->cr_delta < -12||q->cr_delta > 12)return 0;
    if (q->cb_delta + o->cb_offset < -12 || q->cb_delta + o->cb_offset > 12 || q->cr_delta + o->cr_offset < -12||q->cr_delta+o->cr_offset > 12)return 0;
    if (format == CATS_HEVC_400 && (q->cb_delta || q->cr_delta))return 0;
  }
  return 1;
}
static inline void cats_hevc__quality_v1502(const cats_hevc__picture *p, cats_hevc_quality_stats_v1502 *q)
{
  unsigned k, x, y;
  if (p->cfg->qp < q->min_qp)q->min_qp = p->cfg->qp;
  if (p->cfg->qp > q->max_qp)q->max_qp = p->cfg->qp;
  for (k = 0; k < cats_hevc__planes(p->format); k++) {
    unsigned sx = k && p->format != CATS_HEVC_444, sy = k && p->format == CATS_HEVC_420;
    unsigned w = p->cfg->width >> sx, h = p->cfg->height >> sy, stride = p->cw >> sx;
    for (y = 0; y < h; y++)for (x = 0; x < w; x++) {
        unsigned v = p->rec[k][(size_t)y * stride + x];
        int d = (int)cats_hevc__sample(p->src[k], (size_t)y * w + x, p->depth) - (int)v;
        unsigned e = (unsigned)abs(d);
        q->sse[k] += (uint64_t)e * e;
        if (e > q->peak_error[k])q->peak_error[k] = e;
        q->recon_hash[k] = (q->recon_hash[k] ^ (v & 255u)) * UINT64_C(1099511628211);
        q->recon_hash[k] = (q->recon_hash[k] ^ (v >> 8)) * UINT64_C(1099511628211);
      }
    q->samples[k] += (uint64_t)w * h;
  }
}
/* Closed GOP with 1..3 non-reference B pictures between P anchors.
 * The final interval is shortened as necessary; no cross-GOP references.
 * All indices are size_t and additions bounded by the actual GOP length. */
typedef struct {
  size_t display, past, anchor;
} cats_hevc__future_slot_v1528;
static inline cats_hevc__future_slot_v1528 cats_hevc__future_slot(size_t frame, size_t frames, unsigned gop, unsigned count)
{
  size_t local = frame % gop, start = frame - local, left = frames - start;
  size_t first, anchor;
  cats_hevc__future_slot_v1528 v = {frame, frame, frame};
  if (left > gop)left = gop;
  if (!local)return v;
  first = 1 + ((local - 1) / (count + 1)) * (count + 1);
  anchor = left - first <= count ? left - 1 : first + count;
  v.past = start + first - 1;
  v.anchor = start + anchor;
  v.display = local == first ? v.anchor : frame - 1;
  return v;
}
/* A two-level reference B tree: for distances 3/4, decode the outer P,
 * then B(mid), then left and optional right non-reference B. The shorter
 * distance-2 tail uses the existing flat schedule. No temporal sublayer
 * signalling: all pictures remain temporal_id 0. */
typedef struct {
  size_t display, past, anchor, middle;
  unsigned kind;
} cats_hevc__hier_slot_v1529;
static inline cats_hevc__hier_slot_v1529 cats_hevc__hier_slot(size_t frame, size_t frames, unsigned gop, unsigned search)
{
  cats_hevc__future_slot_v1528 t = cats_hevc__future_slot(frame, frames, gop, cats_hevc__future_count_v1528(search));
  cats_hevc__hier_slot_v1529 h = {t.display, t.past, t.anchor, t.past, 0};
  if ((search & CATS_HEVC_SEARCH_HIERARCHICAL_B) && t.anchor - t.past >= 3) {
    size_t offset = frame - t.past;
    h.middle = t.past + 2;
    if (offset == 2) {
      h.display = h.middle;
      h.kind = 1;
    } else if (offset == 3) {
      h.display = t.past + 1;
      h.kind = 2;
    } else if (offset == 4) {
      h.display = t.past + 3;
      h.kind = 3;
    }
  }
  return h;
}
static inline size_t cats_hevc__future_display_v1527(size_t frame, size_t frames, unsigned gop)
{
  return cats_hevc__future_slot(frame, frames, gop, 1).display;
}
static inline unsigned cats_hevc__future_reorder_v1528(size_t frames, unsigned gop, unsigned count)
{
  size_t n = frames < gop ? frames : gop;
  return n < 3 ? 0 : n - 2 < count ? (unsigned)(n - 2) : count;
}
/* Higher temporal IDs never serve as references to lower temporal IDs.
 * A tail with one B uses the highest available layer; no invented B layer
 * for a clip with only IDR/P. Parameter sets and static SEI stay at T0. */
static inline unsigned cats_hevc__max_tid_v1530(unsigned search, unsigned reorder)
{
  return search & CATS_HEVC_SEARCH_TEMPORAL_LAYERS ? (reorder >= 2 ? 2u : reorder) : 0u;
}
static inline unsigned cats_hevc__slot_tid_v1530(cats_hevc__hier_slot_v1529 slot, size_t frame, unsigned max_tid)
{
  return !max_tid ? 0u : slot.kind == 1 ? 1u : (slot.kind >= 2 || slot.display < frame) ? max_tid : 0u;
}
static inline void cats_hevc__source_v1527(cats_hevc__picture *p, const void *yuv, size_t frame, size_t fs, size_t area, size_t cc)
{
  if (p->depth == 8) {
    const uint8_t *src = (const uint8_t*)yuv + frame * fs;
    p->src[0] = src;
    p->src[1] = src + area;
    p->src[2] = src + area + cc;
  } else {
    const uint16_t *src = (const uint16_t*)yuv + frame * fs;
    p->src[0] = src;
    p->src[1] = src + area;
    p->src[2] = src + area + cc;
  }
}
static inline int cats_hevc__encode_annexb_color_once_v1572(const void *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes,
    cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, size_t *work, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip, const cats_hevc__hrd_v1541 *hrd, size_t *pilot_sizes, cats_hevc_frame_measure_v1572 *measure)
{
  cats_hevc__buf result = {NULL, 0, 0, 0, 0}, rbsp = {NULL, 0, 0, 0, 0};
  cats_hevc__picture p;
  cats_hevc_config candidate;
  cats_hevc_quality_stats_v1502 qs = {{0, 0, 0}, {0, 0, 0}, {UINT64_C(14695981039346656037), UINT64_C(14695981039346656037), UINT64_C(14695981039346656037)}, {0, 0, 0}, 51, 0};
  cats_hevc_rate_stats rs = {0, 0, 0, 0, 0, 51, 0, 1};
  uint64_t step = 0, rem = 0, den = 1, clock = 0, frac = 0, max_au, vbr_credit = 0, vbr_capacity = 0, vbr_coded = 0;
  size_t fs, frame, area, coded_area, chroma_area, coded_chroma, prefix_bytes, peak_au_bytes = 0, rec_bytes, last_idr = 0, last_bp = 0;
  unsigned level, tier, multi, anchor_qp = 0, middle_qp = 0, b_count = 0, reorder = 0, dpb = 0, max_tid = 0;
  uint16_t *rec,*reference = NULL,*older = NULL,*middle = NULL;
  int rc = -2;
  unsigned large_cu = transform_skip & 4294967280u;
  unsigned exact_tmvp = cfg && cfg->lossless && ((large_cu & CATS_HEVC_MODE_LOSSLESS_TMVP_V1597) == CATS_HEVC_MODE_LOSSLESS_TMVP_V1597);
  unsigned anchor_tmvp = (search & CATS_HEVC_SEARCH_FUTURE_B) && ((large_cu & CATS_HEVC_MODE_ANCHOR_TMVP_V1598) == CATS_HEVC_MODE_ANCHOR_TMVP_V1598);
  unsigned ld_pb = (search & CATS_HEVC_SEARCH_LOW_DELAY_B) && !(search & CATS_HEVC_SEARCH_FUTURE_B) && ((large_cu & CATS_HEVC_MODE_LD_PB_TMVP_V1599) == CATS_HEVC_MODE_LD_PB_TMVP_V1599);
  transform_skip &= ~4294967280u;
  if (transform_skip > 9 || !cfg || !yuv || !out || !bytes || !frames || !gop || !cats_hevc_search_valid(search) || (depth != 8 && depth != 10 && depth != 12)) return -1;
  fs = cats_hevc_format_frame_samples(cfg->width, cfg->height, format);
  if (!fs || !cats_hevc_color_valid(color, format) || frames > SIZE_MAX / fs || samples != frames * fs || cfg->qp > 51 ||
      cfg->lossless > 1 || (transform_skip >= 8 && cfg->lossless) || !cfg->fps_num || !cfg->fps_den ||
      (uint64_t)cfg->fps_num > (uint64_t)cfg->fps_den * 240u) return -1;
  if (!cats_hevc__qp_options_valid_v1502(options, frames, format, cfg->lossless, rate != NULL))return -1;
  if (weights) {
    size_t i;
    if (weight_count != frames || frames > SIZE_MAX / sizeof(*weights) || !(search & (CATS_HEVC_SEARCH_WEIGHTED_P | CATS_HEVC_SEARCH_WEIGHTED_B)))return -1;
    for (i = 0; i < frames; i++)if (!cats_hevc_weight_frame_valid_v1535(weights + i))return -1;
  } else if (weight_count)return -1;
  if (quality && samples > UINT64_MAX / ((UINT64_C(1) << depth) -1) / ((UINT64_C(1) << depth) -1))return -1;
  if (rate && !cats_hevc__rate_budget(cfg, rate, frames, &rs.target_bytes, &step, &rem, &den))return -1;
  if (rate && !rs.target_bytes)return -4;
  if (depth != 8) {
    size_t i;
    const uint16_t *src = (const uint16_t*)yuv;
    if (samples > SIZE_MAX / sizeof(*src))return -1;
    for (i = 0; i < samples; i++)if (src[i] > ((1u << depth) -1))return -1;
  }
  max_au = cats_hevc__max_au_budget(cfg->fps_num, cfg->fps_den, depth, format);
  if ((search & CATS_HEVC_SEARCH_LOW_DELAY_B) && gop < 3)return -1;
  multi = (search & (CATS_HEVC_SEARCH_REF2 | CATS_HEVC_SEARCH_LOW_DELAY_B)) && gop > 2 && frames > 2;
  candidate = *cfg;
  if ((large_cu & 1073741824u) && !cfg->lossless)large_cu |= 67108864u;
  if ((large_cu & 536870912u) && !cfg->lossless)large_cu |= 268435456u | 131072u;
  if ((large_cu & 268435456u) && !cfg->lossless)large_cu |= 134217728u;
  if ((large_cu & 134217728u) && !cfg->lossless)large_cu |= 256u | 128u;
  if ((large_cu & 67108864u) && !cfg->lossless)large_cu |= 33554432u;
  if ((large_cu & 33554432u) && !cfg->lossless)large_cu |= 16777216u;
  if ((large_cu & 16777216u) && !cfg->lossless)large_cu |= 4194304u;
  if ((large_cu & 8388608u) && (!cfg->lossless || exact_tmvp)) {
    large_cu |= 4194304u;
    if (search & CATS_HEVC_SEARCH_FUTURE_B)large_cu |= 65536u;
    else if (search & CATS_HEVC_SEARCH_LOW_DELAY_B)large_cu |= 32768u;
    else if (search & CATS_HEVC_SEARCH_REF2)large_cu |= 16384u;
    else large_cu |= 8192u;
  }
  if ((large_cu & 4194304u) && !cfg->lossless)large_cu |= 2097152u;
  if ((large_cu & 2097152u) && !cfg->lossless)large_cu |= 1048576u;
  if ((large_cu & 1048576u) && !cfg->lossless)large_cu |= 524288u;
  if ((large_cu & 524288u) && !cfg->lossless)large_cu |= 4096u | 128u;
  if ((large_cu & 262144u) && !cfg->lossless)large_cu |= 131072u | 4096u | 128u;
  memset(&p, 0, sizeof(p));
  p.cfg = &candidate;
  p.depth = depth;
  p.format = format;
  p.ctu_size = ((large_cu & 131072u) && (!cfg->lossless || exact_tmvp)) || ((large_cu & 32u) && !(search & (CATS_HEVC_SEARCH_LOW_DELAY_B | CATS_HEVC_SEARCH_FUTURE_B | CATS_HEVC_SEARCH_REF2 | CATS_HEVC_SEARCH_WEIGHTED_P | CATS_HEVC_SEARCH_WEIGHTED_B))) ? 64u : 32u;
  p.qpel = (search & CATS_HEVC_SEARCH_QPEL) != 0;
  p.search = search & 31u;
  p.tmvp_ld = (!cfg->lossless || exact_tmvp) && multi && (large_cu & 32768u) && (search & CATS_HEVC_SEARCH_LOW_DELAY_B) && !(search & CATS_HEVC_SEARCH_FUTURE_B);
  p.tmvp_future = (!cfg->lossless || exact_tmvp) && (large_cu & 65536u) && (search & CATS_HEVC_SEARCH_FUTURE_B) && gop > 2 && frames > 2;
  if (large_cu & (32768u | 65536u))large_cu |= 4096u;
  if (large_cu & 16384u)large_cu |= 8192u;
  if (large_cu & 8192u)large_cu |= 4096u;
  p.tmvp_refs = (!cfg->lossless || exact_tmvp) && multi && (large_cu & 16384u) && !(search & (CATS_HEVC_SEARCH_LOW_DELAY_B | CATS_HEVC_SEARCH_FUTURE_B));
  p.tmvp_anchor = anchor_tmvp && p.tmvp_future;
  p.tmvp_ld_pb = ld_pb && p.tmvp_ld;
  if ((anchor_tmvp || ld_pb) && !p.search)return -1;
  if (ld_pb && cfg->lossless && !exact_tmvp)return -1;
  if (p.tmvp_refs || p.tmvp_anchor || p.tmvp_ld_pb)p.qpel = 1; /* keep scaled P vectors in quarter-luma units */
  p.tmvp = p.tmvp_future || p.tmvp_ld || p.tmvp_refs || ((!cfg->lossless || exact_tmvp) && gop > 1 && frames > 1 && (large_cu & 8192u) && !(search & (CATS_HEVC_SEARCH_LOW_DELAY_B | CATS_HEVC_SEARCH_FUTURE_B | CATS_HEVC_SEARCH_REF2)));
  p.tu8 = cfg->lossless ? 0u : (large_cu & 128u) ? 3u : (large_cu & 64u) ? 1u : (large_cu & 7936u) ? 3u : 0u;
  p.inter64 = !cfg->lossless && (large_cu & 262144u) != 0;
  p.rect_pu = !cfg->lossless && (large_cu & 2097152u) != 0;
  p.amp_pu = !cfg->lossless && (large_cu & 4194304u) != 0;
  p.rect_tmvp = (!cfg->lossless || exact_tmvp) && (large_cu & 8388608u) != 0;
  p.rect_merge = !cfg->lossless && (large_cu & 16777216u) != 0;
  p.amp16 = !cfg->lossless && (large_cu & 33554432u) != 0;
  p.rect8 = !cfg->lossless && (large_cu & 67108864u) != 0;
  p.rect_cross = !cfg->lossless && (large_cu & 1073741824u) != 0;
  p.mixed_tu = cfg->lossless ? 0u : (large_cu & 1048576u) ? 2u : (large_cu & 524288u) ? 1u : 0u;
  p.intra_big = !cfg->lossless && (large_cu & 256u) != 0;
  p.intra_mixed = cfg->lossless ? 0u : (large_cu & 536870912u) ? 3u : (large_cu & 268435456u) ? 2u : (large_cu & 134217728u) ? 1u : 0u;
  p.merge_list = !cfg->lossless && (large_cu & 4096u) != 0;
  p.merge_big = !cfg->lossless && (large_cu & (2048u | 4096u)) != 0;
  p.b_big = !cfg->lossless && (large_cu & (512u | 2048u | 4096u)) != 0;
  p.p_big = !cfg->lossless && (large_cu & (1024u | 2048u | 4096u)) != 0;
  if (options) {
    p.pps_chroma[0] = options->cb_offset;
    p.pps_chroma[1] = options->cr_offset;
    p.slice_chroma_present = options->schedule != NULL && format != CATS_HEVC_400;
    p.legacy_decoder_compat = options->legacy_decoder_compat;
  }
  p.rect_lossless = cfg->lossless && (large_cu & CATS_HEVC_MODE_LOSSLESS_RECT_V1596) != 0;
  if ((large_cu & CATS_HEVC_MODE_LOSSLESS_RECT_V1596) && !cfg->lossless)return -1;
  if (p.rect_lossless) {
    p.rect_pu = p.amp_pu = p.amp16 = p.rect8 = p.rect_merge = p.merge_list = 1;
  }
  if (exact_tmvp && !p.search)return -1;
  p.intra_search = (search & CATS_HEVC_SEARCH_INTRA) != 0;
  p.transform_skip = transform_skip && !cfg->lossless;
  p.rdpcm = transform_skip >= 5 ? 2u : transform_skip >= 2 ? transform_skip - 1 : 0;
  p.rext_entropy = transform_skip == 9 ? 7u : transform_skip >= 5 ? transform_skip - 4 : 0;
  if (p.rdpcm > 1)p.intra_search = 1;
  p.rdpcm_compat_inter = p.rdpcm == 2 && cfg->lossless && gop > 1 && frames > 1;
  p.cu_rd = (search & CATS_HEVC_SEARCH_CU_RD) != 0 || transform_skip;
  if (cfg->lossless && format == CATS_HEVC_400 && depth == 12 && (p.legacy_decoder_compat || p.ctu_size == 64 || p.tmvp_ld_pb)) {
    p.cu_rd = 1;
    p.avoid_mono_pcm = p.legacy_decoder_compat || p.tmvp_ld_pb;
  }
  /* Search spatial predictions too in the monochrome exact
   * path; the lowest-entropy legal residual helps avoid PCM fallback. */
  if (p.cu_rd && cfg->lossless && format == CATS_HEVC_400)p.intra_search = 1;
  p.low_delay_b = (search & CATS_HEVC_SEARCH_LOW_DELAY_B) != 0;
  p.b_qpel = (search & CATS_HEVC_SEARCH_B_QPEL) != 0;
  p.weighted_b = (search & CATS_HEVC_SEARCH_WEIGHTED_B) != 0;
  p.weighted_p = (search & CATS_HEVC_SEARCH_WEIGHTED_P) != 0;
  p.wp_denom_mode = (search & CATS_HEVC_SEARCH_WP_FIXED_DENOM) ? 2u : (search & CATS_HEVC_SEARCH_WP_ADAPT_DENOM) ? 1u : 0u;
  p.wp_luma_denom = (search >> 25) & 7u;
  p.wp_chroma_denom = (search >> 28) & 7u;
  p.future_b = (search & CATS_HEVC_SEARCH_FUTURE_B) != 0;
  b_count = cats_hevc__future_count_v1528(search);
  reorder = p.future_b ? cats_hevc__future_reorder_v1528(frames, gop, b_count) : 0;
  max_tid = cats_hevc__max_tid_v1530(search, reorder);
  dpb = multi ? 2u : (unsigned)(gop > 1);
  if (reorder > dpb)dpb = reorder;
  p.sao = !cfg->lossless && (search & CATS_HEVC_SEARCH_SAO) != 0;
  p.deblock = !cfg->lossless && (search & CATS_HEVC_SEARCH_DEBLOCK) != 0;
  p.db_adapt = p.deblock && (search & CATS_HEVC_SEARCH_ADAPT_DB) != 0;
  p.sao_joint = p.sao && p.db_adapt && (search & CATS_HEVC_SEARCH_JOINT_SAO) != 0;
  p.cu_ref_search = multi && (search & CATS_HEVC_SEARCH_CUREF) != 0;
  p.cw = (cfg->width + 7u) & ~7u;
  p.ch = (cfg->height + 7u) & ~7u;
  area = (size_t)cfg->width * cfg->height;
  coded_area = (size_t)p.cw * p.ch;
  chroma_area = cats_hevc__chroma_area(area, format);
  coded_chroma = cats_hevc__chroma_area(coded_area, format);
  rec_bytes = (coded_area + 2 * coded_chroma) * sizeof(*rec);
  rec = (uint16_t*)malloc(rec_bytes);
  if (!rec) return -2;
  if (p.intra_big)memset(rec, 0, rec_bytes);
  if (!cats_hevc__sao_alloc(&p))goto done;
  if (large_cu) {
    p.large_depth = (uint8_t*)malloc(coded_area / 64);
    if (!p.large_depth)goto done;
  }
  if (p.intra_search) {
    p.intra_map = (uint8_t*)malloc(coded_area / 64);
    if (!p.intra_map)goto done;
  }
  if (gop > 1) {
    p.skip_map = (uint8_t*)malloc(coded_area / 64);
    if (!p.skip_map)goto done;
  }
  p.rec[0] = rec;
  p.rec[1] = rec + coded_area;
  p.rec[2] = p.rec[1] + coded_chroma;
  if (gop > 1 && (large_cu || p.search || rate || multi || p.sao || p.deblock || p.low_delay_b || p.weighted_p || p.rdpcm || (p.cu_rd && !cfg->lossless))) {
    reference = (uint16_t*)malloc(rec_bytes);
    if (p.search || p.cu_ref_search || p.p_big)p.mv_map = (cats_hevc__mv *)malloc(coded_area / 64 * cats_hevc__mv_cells_v1591(&p) * sizeof(*p.mv_map));
    if (!reference || ((p.search || p.cu_ref_search || p.p_big) && !p.mv_map))goto done;
    p.ref[0] = reference;
    p.ref[1] = reference + coded_area;
    p.ref[2] = p.ref[1] + coded_chroma;
  } else memcpy(p.ref, p.rec, sizeof(p.rec));
  if (p.tmvp) {
    p.col_mv = (cats_hevc__mv*)calloc(coded_area / 64 * cats_hevc__mv_cells_v1591(&p), sizeof(*p.col_mv));
    if (!p.col_mv)goto done;
  }
  if (p.tmvp_refs || p.tmvp_ld || p.tmvp_future) {
    p.col_older = (cats_hevc__mv*)calloc(coded_area / 64 * cats_hevc__mv_cells_v1591(&p), sizeof(*p.col_older));
    if (!p.col_older)goto done;
  }
  if (multi) {
    older = (uint16_t*)malloc(rec_bytes);
    if (!older)goto done;
  }
  if ((search & CATS_HEVC_SEARCH_HIERARCHICAL_B) && reorder >= 2) {
    middle = (uint16_t*)malloc(rec_bytes);
    if (!middle)goto done;
  }
  if (multi && p.low_delay_b) {
    p.alt_ref[0] = older;
    p.alt_ref[1] = older + coded_area;
    p.alt_ref[2] = p.alt_ref[1] + coded_chroma;
    if (p.search >= 2 || p.b_qpel || p.deblock || p.b_big || p.rect_lossless) {
      p.b_mv[0] = (cats_hevc__mv*)malloc(coded_area / 64 * cats_hevc__mv_cells_v1591(&p) * sizeof(*p.b_mv[0]));
      p.b_mv[1] = (cats_hevc__mv*)malloc(coded_area / 64 * cats_hevc__mv_cells_v1591(&p) * sizeof(*p.b_mv[1]));
      if (!p.b_mv[0] || !p.b_mv[1])goto done;
    }
  }
  cats_hevc__vps_layers_v1530(&rbsp, hrd ? hrd->level : 186u, hrd ? hrd->tier : 1u, depth, dpb, p.rdpcm ? CATS_HEVC_444 : format, reorder, max_tid);
  cats_hevc__nal(&result, 32, &rbsp);
  rbsp.n = 0;
  cats_hevc__sps_layers_v1574(&rbsp, cfg, hrd ? hrd->level : 186u, hrd ? hrd->tier : 1u, depth, dpb, format, color, p.sao, reorder, max_tid, p.rdpcm | (p.rext_entropy << 2), hrd, p.ctu_size | (p.tu8 << 7) | (p.tmvp << 16) | (p.amp_pu << 17) | (p.intra_mixed << 18));
  cats_hevc__nal(&result, 33, &rbsp);
  rbsp.n = 0;
  cats_hevc__pps_filter_qp_wp_v1537(&rbsp, cfg->qp, p.deblock, p.db_adapt, p.pps_chroma[0], p.pps_chroma[1], p.slice_chroma_present, p.low_delay_b, p.weighted_b, p.weighted_p, p.transform_skip);
  cats_hevc__nal(&result, 34, &rbsp);
  rbsp.n = 0;
  prefix_bytes = result.n;
  if (hrd && hrd->vbr) {
    vbr_capacity = cats_hevc__hrd_credit_v1542(hrd->initial_delay, hrd->bps, cfg->fps_num);
    vbr_credit = vbr_capacity;
  }
  if (rate && !hrd && (rs.target_bytes <= prefix_bytes || (rate->max_au_bytes && rate->max_au_bytes <= prefix_bytes))) {
    rc = -4;
    goto done;
  }
  for (frame = 0; frame < frames && !result.bad; frame++) {
    cats_hevc__hier_slot_v1529 slot = {frame, frame, frame, frame, 0};
    size_t frame_start, au_bytes, display, past;
    uint64_t nal_slot = 0;
    unsigned prefix_count = 0;
    if (p.future_b)slot = cats_hevc__hier_slot(frame, frames, gop, search);
    display = slot.display;
    p.weight_frame = weights ? weights + display : NULL;
    p.temporal_id = cats_hevc__slot_tid_v1530(slot, frame, max_tid);
    size_t au_start = frame ? result.n : 0;
    unsigned poc = (unsigned)(frame - last_idr), two;
    if (p.future_b)last_idr = frame - frame % gop;
    else if (poc >= gop)last_idr = frame;
    else if (poc >= 2 && (search & CATS_HEVC_SEARCH_SCENECUT)) {
      const void *a,*b;
      if (depth == 8) {
        a = (const uint8_t*)yuv + (frame - 1) * fs;
        b = (const uint8_t*)yuv + frame * fs;
      } else {
        a = (const uint16_t*)yuv + (frame - 1) * fs;
        b = (const uint16_t*)yuv + frame * fs;
      }
      if (cats_hevc__scene_cut(a, b, cfg->width, cfg->height, depth))last_idr = frame;
    }
    poc = (unsigned)(display - last_idr);
    two = multi && poc >= 2;
    p.inter = poc != 0;
    p.ref_distance = 0;
    p.b_slice = p.future_b ? (slot.kind != 0 || display < frame) : p.low_delay_b && two && (!p.tmvp_ld_pb || poc % 3u != 1u);
    p.tmvp_ld_p_active = p.tmvp_ld_pb && p.inter && !p.b_slice && poc > 1 && cats_hevc__ld_p_tmvp_safe_v1599(&p);
    past = slot.kind == 3 ? slot.middle : slot.past;
    p.col_is_middle = slot.kind == 2;
    p.future_ref_b = slot.kind == 1;
    p.future_keep_forward = slot.kind == 2 ? (unsigned)(slot.anchor - slot.middle) : 0;
    if (p.future_b) {
      p.future_distance = (unsigned)(display - past);
      p.future_forward_distance = (unsigned)((slot.kind == 2 ? slot.middle : slot.anchor) - display);
      two = 0;
    }
    if (reference) {
      p.ref[0] = slot.kind == 3 ? middle : reference;
      p.ref[1] = p.ref[0] + coded_area;
      p.ref[2] = p.ref[1] + coded_chroma;
    }
    if (p.future_b && older) {
      p.alt_ref[0] = slot.kind == 2 ? middle : older;
      p.alt_ref[1] = p.alt_ref[0] + coded_area;
      p.alt_ref[2] = p.alt_ref[1] + coded_chroma;
    }
    if (hrd && !p.inter) {
      size_t j;
      prefix_count = 3;
      /* Repeat parameter sets at each IDR. Byte-at-a-time copy is safe
       * across result reallocations (value fetched before call). */
      if (frame)for (j = 0; j < prefix_bytes && !result.bad; j++)cats_hevc__byte(&result, result.p[j]);
    }
    if (!p.inter) {
      cats_hevc__static_sei(&result, &rbsp, color);
      if (hrd && color && (color->mastering_present || color->light_present))++prefix_count;
    }
    if (hrd) {
      uint32_t delay = frame ? (uint32_t)(frame - last_bp) : 1u;
      uint32_t dpb_delay = (uint32_t)((int64_t)reorder + (int64_t)display - (int64_t)frame);
      uint32_t vbr_delay = 0;
      if (hrd->vbr) {
        /* Slack until nominal removal, clamped by earliest VBR arrival.
         * At each BP round down to a signalable 90 kHz delay and restart
         * the conservative credit at that exact (rounded-down) time. */
        if (frame) {
          uint64_t advance = (uint64_t)hrd->bps * cfg->fps_den;
          vbr_credit = advance >= vbr_capacity - vbr_credit ? vbr_capacity : vbr_credit + advance;
        }
        if (!p.inter) {
          vbr_delay = cats_hevc__hrd_delay_v1542(vbr_credit, hrd->bps, cfg->fps_num);
          if (!vbr_delay) {
            rc = -4;
            goto done;
          }
          vbr_credit = cats_hevc__hrd_credit_v1542(vbr_delay, hrd->bps, cfg->fps_num);
        }
      }
      cats_hevc__timing_sei_v1541(&result, &rbsp, hrd, !p.inter, delay, dpb_delay, frac, den, vbr_delay);
      ++prefix_count;
      if (!p.inter)last_bp = frame;
    }
    frame_start = result.n;
    if (result.bad || rbsp.bad)goto done;
    if (p.future_b) {
      if (p.inter) {
        cats_hevc__source_v1527(&p, yuv, past, fs, area, chroma_area);
        memcpy(p.previous, p.src, sizeof(p.src));
        memcpy(rec, p.ref[0], rec_bytes);
      }
      cats_hevc__source_v1527(&p, yuv, display, fs, area, chroma_area);
    } else {
      if (p.inter)memcpy(p.previous, p.src, sizeof(p.src));
      cats_hevc__source_v1527(&p, yuv, frame, fs, area, chroma_area);
      if (two)memcpy(older, reference, rec_bytes);
      if (p.inter && reference)memcpy(reference, rec, rec_bytes);
    }
    /* In mixed low-delay P/B, rotate both buffers above even on P
     * pictures, but P slices use only L0[0], not REF2 trial syntax. */
    if (p.b_slice || p.tmvp_ld_pb)two = 0;
    if (!rate) {
      int delta = 0;
      if (options && options->schedule) {
        const cats_hevc_frame_qp_v1502 *q = options->schedule + display;
        candidate.qp = q->qp;
        p.slice_chroma[0] = q->cb_delta;
        p.slice_chroma[1] = q->cr_delta;
        delta = (int)q->qp - (int)cfg->qp;
      }
      p.sao_limit = max_au > (uint64_t)(frame_start - au_start) ? max_au - (frame_start - au_start) : 0;
      if (two) {
        if (cats_hevc__encode_ref2(&p, &result, &rbsp, poc, delta, reference, older, rec_bytes, max_au > (uint64_t)(frame_start - au_start) ? max_au - (frame_start - au_start) : 0))goto done;
      } else if (cats_hevc__encode_weighted_v1531(&p, &result, &rbsp, poc, delta))goto done;
    } else {
      cats_hevc_stats saved = p.stats;
      unsigned q = rate->min_qp, best = 52, lo = rate->min_qp, hi = rate->max_qp;
      unsigned tried[52] = {0};
      uint64_t ceiling, available;
      int phase = 0, commit = 0;
      nal_slot = clock;
      clock += step;
      frac += rem;
      if (frac >= den) {
        frac -= den;
        ++clock;
      }
      nal_slot = clock - nal_slot;
      if (hrd && hrd->vbr) {
        uint64_t limit = vbr_credit / den;
        ceiling = clock;
        if (rs.target_bytes - clock < (uint64_t)rate->burst_bytes)ceiling = rs.target_bytes;
        else ceiling += (uint64_t)rate->burst_bytes;
        if (hrd->prefix_cap && ceiling > hrd->prefix_cap[frame])ceiling = hrd->prefix_cap[frame];
        if (ceiling < vbr_coded) {
          rc = -4;
          goto done;
        }
        available = ceiling - vbr_coded;
        if (available > limit)available = limit;
        if (rate->max_au_bytes && available > rate->max_au_bytes)available = rate->max_au_bytes;
        /* The shared encoder constructs Annex B; count the NAL
         * payload alone for MP4 HRD. Prefix plus one VCL NAL. */
        if (!hrd->byte_stream)available += 4u * (prefix_count + 1u);
      } else if (hrd) {
        /* Byte-stream CPB counts start codes; MP4 CPB excludes lengths. Reserve the
         * 3-byte minimum filler NAL, plus its separate start code. */
        available = hrd->byte_stream ? nal_slot - 7u : nal_slot - 3u+4u * (prefix_count + 1u);
        if (rate->max_au_bytes && nal_slot > rate->max_au_bytes) {
          rc = -4;
          goto done;
        }
      } else {
        ceiling = clock;
        if (rs.target_bytes - clock < (uint64_t)rate->burst_bytes)ceiling = rs.target_bytes;
        else ceiling += (uint64_t)rate->burst_bytes;
        if (ceiling < (uint64_t)au_start) {
          rc = -4;
          goto done;
        }
        available = ceiling - au_start;
        if (rate->max_au_bytes && available > rate->max_au_bytes)available = rate->max_au_bytes;
      }
      if (available > max_au)available = max_au;
      if (available <= (uint64_t)(frame_start - au_start)) {
        rc = -4;
        goto done;
      }
      p.sao_limit = available - (frame_start - au_start);
      /* Fast search: min QP, max QP, then bisection. Size is not strictly
       * monotonic: if both endpoints fail, scan the interior before
       * giving up. Only a measured fitting candidate can be committed. */
      for (;;) {
        int fit;
        candidate.qp = q;
        result.n = frame_start;
        result.used = 0;
        p.stats = saved;
        if (p.inter)memcpy(rec, p.ref[0], rec_bytes);
        if (two) {
          if (cats_hevc__encode_ref2(&p, &result, &rbsp, poc, (int)q - (int)cfg->qp, reference, older, rec_bytes, available - (frame_start - au_start)))goto done;
        } else if (cats_hevc__encode_weighted_v1531(&p, &result, &rbsp, poc, (int)q - (int)cfg->qp))goto done;
        ++rs.trial_frames;
        if (work)++*work;
        tried[q] = 1;
        au_bytes = result.n - au_start;
        fit = (uint64_t)au_bytes <= available && cats_hevc__choose_level_format(p.cw, p.ch, cfg->fps_num, cfg->fps_den, au_bytes, &level, &tier, depth, format);
        if (commit) {
          if (!fit) {
            rc = -4;
            goto done;
          }
          break;
        }
        if (fit && q < best)best = q;
        if (q == rate->min_qp && fit)break;
        if (phase == 0) {
          if (lo == hi) {
            rc = -4;
            goto done;
          }
          q = hi;
          phase = 1;
          continue;
        }
        if (phase == 1) {
          if (fit)phase = 2;
          else phase = 3;
        } else if (phase == 2) {
          if (fit)hi = q;
          else lo = q;
        }
        if (phase == 2) {
          if (hi > lo + 1) {
            q = lo + (hi - lo) / 2;
            continue;
          }
        } else {
          unsigned k;
          for (k = rate->min_qp + 1; k < rate->max_qp; k++)if (!tried[k])break;
          if (fit || k == rate->max_qp) {
            if (best == 52) {
              rc = -4;
              goto done;
            }
          } else {
            q = k;
            continue;
          }
        }
        if (best == 52) {
          rc = -4;
          goto done;
        }
        if (q == best && fit)break;
        q = best;
        commit = 1;
      }
      rs.qp_sum += q;
      if (q < rs.min_qp_used)rs.min_qp_used = q;
      if (q > rs.max_qp_used)rs.max_qp_used = q;
    }
    /* Keep the actual AU inside its profile-specific level-6.2 cap. */
    au_bytes = result.n - au_start;
    if ((uint64_t)au_bytes > max_au) {
      rc = -3;
      goto done;
    }
    if (hrd && hrd->vbr) {
      size_t coded = hrd->byte_stream ? au_bytes : au_bytes - 4u * (prefix_count + 1u);
      if ((uint64_t)coded > vbr_credit / den || coded > rs.target_bytes - vbr_coded ||
          (hrd->max_output && result.n > hrd->max_output)) {
        rc = -4;
        goto done;
      }
      vbr_credit -= (uint64_t)coded * den;
      vbr_coded += coded;
      au_bytes = coded;
    } else if (hrd) {
      size_t coded = hrd->byte_stream ? au_bytes + 4u : au_bytes - 4u * (prefix_count + 1u), filler;
      if ((uint64_t)coded + 3u > nal_slot) {
        rc = -4;
        goto done;
      }
      filler = (size_t)(nal_slot - coded);
      if (hrd->max_output && (result.n > hrd->max_output || filler + 4u > hrd->max_output - result.n)) {
        rc = -4;
        goto done;
      }
      cats_hevc__filler_v1541(&result, filler);
      au_bytes = (size_t)nal_slot;
    }
    if (p.tmvp) {
      if (p.tmvp_future) {
        size_t m;
        if (!p.inter) {
          memset(p.col_mv, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
          memset(p.col_older, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_older));
          p.col_anchor_dist = p.col_mid_past = p.col_mid_future = 0;
        } else if (!p.b_slice) {
          memcpy(p.col_mv, p.mv_map, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
          if (!p.qpel)for (m = 0; m < coded_area / 64 * cats_hevc__mv_cells_v1591(&p); m++) {
              p.col_mv[m].x *= 4;
              p.col_mv[m].y *= 4;
            }
          p.col_anchor_dist = p.future_distance;
        } else if (p.future_ref_b) {
          for (m = 0; m < coded_area / 64 * cats_hevc__mv_cells_v1591(&p); m++)p.col_older[m] = p.b_mv[0][m].valid ? p.b_mv[0][m] : p.b_mv[1][m];
          p.col_mid_past = p.future_distance;
          p.col_mid_future = p.future_forward_distance;
        }
      } else if (p.tmvp_ld) {
        if (p.b_slice) {
          memcpy(p.col_mv, p.b_mv[0], coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
          memcpy(p.col_older, p.b_mv[1], coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_older));
        } else {
          size_t m;
          memset(p.col_older, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_older));
          if (p.inter) {
            memcpy(p.col_mv, p.mv_map, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
            if (!p.qpel)for (m = 0; m < coded_area / 64 * cats_hevc__mv_cells_v1591(&p); m++) {
                p.col_mv[m].x *= 4;
                p.col_mv[m].y *= 4;
              }
          } else memset(p.col_mv, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
        }
      } else if (p.tmvp_refs) {
        size_t m;
        memcpy(p.col_older, p.col_mv, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
        if (p.inter) {
          memcpy(p.col_mv, p.mv_map, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
          if (p.ref_distance == 2)for (m = 0; m < coded_area / 64 * cats_hevc__mv_cells_v1591(&p); m++)if (p.col_mv[m].valid)p.col_mv[m].valid = 2;
#ifdef CATS_HEVC_TMVP_FRAME_TRACE_V1581
          CATS_HEVC_TMVP_FRAME_TRACE_V1581(p.ref_distance, p.col_mv, coded_area / 64 * cats_hevc__mv_cells_v1591(&p));
#endif
        } else {
          memset(p.col_mv, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
          memset(p.col_older, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_older));
        }
      } else if (p.inter)memcpy(p.col_mv, p.mv_map, coded_area / 64 * cats_hevc__mv_cells_v1591(&p) * sizeof(*p.col_mv));
      else memset(p.col_mv, 0, coded_area / 64 * cats_hevc__mv_cells_v1591(&p)*sizeof(*p.col_mv));
    }
    if (pilot_sizes)pilot_sizes[frame] = au_bytes;
    if (measure) {
      cats_hevc_quality_stats_v1502 m;
      memset(&m, 0, sizeof(m));
      m.min_qp = 51;
      cats_hevc__quality_v1502(&p, &m);
      measure[display].annexb_au_bytes = au_bytes;
      measure[display].mp4_sample_bytes = 0;
      measure[display].coding_index = frame;
      memcpy(measure[display].sse, m.sse, sizeof(m.sse));
      measure[display].qp = candidate.qp;
    }

    if (au_bytes > peak_au_bytes)peak_au_bytes = au_bytes;
    if (p.future_b) {
      if (slot.kind == 1) {
        /* Save the decoded reference B; defer quality hashing until left leaf. */
        memcpy(middle, rec, rec_bytes);
        middle_qp = candidate.qp;
      } else if (slot.kind >= 2) {
        if (quality) {
          unsigned q = candidate.qp;
          cats_hevc__quality_v1502(&p, &qs);
          if (slot.kind == 2) {
            candidate.qp = middle_qp;
            cats_hevc__source_v1527(&p, yuv, slot.middle, fs, area, chroma_area);
            p.rec[0] = middle;
            p.rec[1] = middle + coded_area;
            p.rec[2] = p.rec[1] + coded_chroma;
            cats_hevc__quality_v1502(&p, &qs);
          }
          if (frame == slot.anchor) {
            candidate.qp = anchor_qp;
            cats_hevc__source_v1527(&p, yuv, slot.anchor, fs, area, chroma_area);
            p.rec[0] = older;
            p.rec[1] = older + coded_area;
            p.rec[2] = p.rec[1] + coded_chroma;
            cats_hevc__quality_v1502(&p, &qs);
          }
          p.rec[0] = rec;
          p.rec[1] = rec + coded_area;
          p.rec[2] = p.rec[1] + coded_chroma;
          candidate.qp = q;
        }
        if (frame == slot.anchor)memcpy(reference, older, rec_bytes);
      } else if (display > frame) { /* anchor must survive the following nonreference B */
        memcpy(older, rec, rec_bytes);
        anchor_qp = candidate.qp;
      } else {
        if (quality)cats_hevc__quality_v1502(&p, &qs);
        if (p.b_slice && frame == slot.anchor) {
          /* Flush the pending anchor after the last B, in display order. */
          if (quality) {
            unsigned q = candidate.qp;
            candidate.qp = anchor_qp;
            cats_hevc__source_v1527(&p, yuv, slot.anchor, fs, area, chroma_area);
            p.rec[0] = older;
            p.rec[1] = older + coded_area;
            p.rec[2] = p.rec[1] + coded_chroma;
            cats_hevc__quality_v1502(&p, &qs);
            p.rec[0] = rec;
            p.rec[1] = rec + coded_area;
            p.rec[2] = p.rec[1] + coded_chroma;
            candidate.qp = q;
          }
          memcpy(reference, older, rec_bytes);
        } else if (!p.b_slice && reference)memcpy(reference, rec, rec_bytes);
      }
    } else if (quality)cats_hevc__quality_v1502(&p, &qs);
  }
  if (result.bad || rbsp.bad || p.trial.bad) goto done;
  if (hrd) {
    level = hrd->level;
    tier = hrd->tier;
  } else if (!cats_hevc__choose_level_format(p.cw, p.ch, cfg->fps_num, cfg->fps_den,
             peak_au_bytes, &level, &tier, depth, format)) {
    rc = -3;
    goto done;
  }
  /* Rebuild parameter sets with measured level; PPS QP stays fixed. */
  p.trial.n = 0;
  p.trial.used = 0;
  cats_hevc__vps_layers_v1530(&rbsp, level, tier, depth, dpb, p.rdpcm ? CATS_HEVC_444 : format, reorder, max_tid);
  cats_hevc__nal(&p.trial, 32, &rbsp);
  rbsp.n = 0;
  cats_hevc__sps_layers_v1574(&rbsp, cfg, level, tier, depth, dpb, format, color, p.sao, reorder, max_tid, p.rdpcm | (p.rext_entropy << 2), hrd, p.ctu_size | (p.tu8 << 7) | (p.tmvp << 16) | (p.amp_pu << 17) | (p.intra_mixed << 18));
  cats_hevc__nal(&p.trial, 33, &rbsp);
  rbsp.n = 0;
  cats_hevc__pps_filter_qp_wp_v1537(&rbsp, cfg->qp, p.deblock, p.db_adapt, p.pps_chroma[0], p.pps_chroma[1], p.slice_chroma_present, p.low_delay_b, p.weighted_b, p.weighted_p, p.transform_skip);
  cats_hevc__nal(&p.trial, 34, &rbsp);
  rbsp.n = 0;
  if (rbsp.bad || p.trial.bad || p.trial.n != prefix_bytes) goto done;
  memcpy(result.p, p.trial.p, prefix_bytes);
  p.stats.bytes = result.n;
  rs.coded_bytes = hrd ? (size_t)(hrd->vbr ? vbr_coded : clock) : result.n;
  rs.peak_au_bytes = peak_au_bytes;
  if (rate && !hrd && (uint64_t)result.n > rs.target_bytes) {
    rc = -4;
    goto done;
  }
  if (p.avoid_mono_pcm && p.stats.pcm_blocks) {
    rc = -4;
    goto done;
  }
  *out = result.p;
  *bytes = result.n;
  if (stats) *stats = p.stats;
  if (rate && rate_stats) * rate_stats = rs;
  if (quality) * quality = qs;
  result.p = NULL;
  rc = 0;
done:
  free(p.large_depth);
  free(rec);
  free(reference);
  free(older);
  free(middle);
  free(p.b_mv[0]);
  free(p.b_mv[1]);
  free(p.intra_map);
  free(p.mv_map);
  free(p.col_mv);
  free(p.col_older);
  free(p.skip_map);
  free(p.pcm_map);
  free(p.db_map);
  free(p.db_raw);
  free(p.db_header.p);
  free(p.sao_map);
  free(p.sao_joint_maps);
  free(p.sao_rows);
  free(p.trial.p);
  free(rbsp.p);
  free(result.p);
  return rc;
}

/* Preserve the existing pilot API. */
static inline int cats_hevc__encode_annexb_color_once_v1543(const void *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes,
    cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, size_t *work, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip, const cats_hevc__hrd_v1541 *hrd, size_t *pilot_sizes)
{
  return cats_hevc__encode_annexb_color_once_v1572(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rate_stats, work, format, color, options, quality, weights, weight_count, transform_skip, hrd, pilot_sizes, NULL);
}

/* Preserve internal entry point used by historical tests and callers. */
static inline int cats_hevc__encode_annexb_color_once_v1541(const void *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes,
    cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, size_t *work, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip, const cats_hevc__hrd_v1541 *hrd)
{
  return cats_hevc__encode_annexb_color_once_v1543(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rate_stats, work, format, color, options, quality, weights, weight_count, transform_skip, hrd, NULL);
}

/* If a greedy allocation spent too much on early frames, retry with a
 * progressively higher minimum QP, up to the maximum QP. Each pass starts from a
 * clean IDR history. This is bounded recovery, not a global optimizer. */
static inline int cats_hevc__encode_annexb_rate_color_v1541(const void *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes,
    cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip, const cats_hevc__hrd_v1541 *hrd)
{
  cats_hevc_rate_config r;
  cats_hevc_rate_stats rs;
  size_t work = 0;
  unsigned pass;
  int rc;
  if (!rate)return cats_hevc__encode_annexb_color_once_v1541(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, NULL, NULL, NULL, format, color, options, quality, weights, weight_count, transform_skip, hrd);
  r = *rate;
  for (pass = 1; pass <= 7; pass++) {
    rc = cats_hevc__encode_annexb_color_once_v1541(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, &r, &rs, &work, format, color, options, quality, weights, weight_count, transform_skip, hrd);
    if (!rc) {
      rs.trial_frames = work;
      rs.passes = pass;
      if (rate_stats) * rate_stats = rs;
      return 0;
    }
    if (rc != -4 || r.min_qp >= r.max_qp || !work) return rc;
    r.min_qp += (r.max_qp - r.min_qp + 1) / 2;
  }
  return -4;
}

static inline int cats_hevc__encode_annexb_color_once_v1537(const void *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes,
    cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, size_t *work, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip)
{
  return cats_hevc__encode_annexb_color_once_v1541(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rate_stats, work, format, color, options, quality, weights, weight_count, transform_skip, NULL);
}
static inline int cats_hevc__encode_annexb_rate_color_v1537(const void *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes,
    cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip)
{
  return cats_hevc__encode_annexb_rate_color_v1541(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rate_stats, format, color, options, quality, weights, weight_count, transform_skip, NULL);
}

static inline int cats_hevc__encode_annexb_rate_color(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rs, unsigned format, const cats_hevc_color_config *color)
{
  return cats_hevc__encode_annexb_rate_color_v1537(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format, color, NULL, NULL, NULL, 0, 0);
}
static inline int cats_hevc__encode_annexb_rate_format(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rs, unsigned format)
{
  return cats_hevc__encode_annexb_rate_color(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format, NULL);
}
static inline int cats_hevc__encode_annexb_rate_depth(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rs)
{
  return cats_hevc__encode_annexb_rate_format(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, 0);
}
static inline int cats_hevc__encode_annexb_depth(const void *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes,
    cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search)
{
  return cats_hevc__encode_annexb_rate_depth(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, NULL, NULL);
}

/* Main 8-bit API kept source-compatible; Main10 input is unshifted uint16_t.
 * samples counts elements, not bytes. Valid values are 0..1023. */
static inline int cats_hevc_encode_annexb(const uint8_t *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_annexb_depth(yuv, samples, frames, cfg, out, bytes, stats, 8, 1, 0);
}
static inline int cats_hevc_encode_main10_annexb(const uint16_t *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_annexb_depth(yuv, samples, frames, cfg, out, bytes, stats, 10, 1, 0);
}

/* I/P variants: optional two-picture history/per-CU references, merge/AMVP,
 * coded temporal residual,
 * periodic IDR. search=0,2,...,16 uses the legacy integer path; OR
 * CATS_HEVC_SEARCH_QPEL with radius 1..16 for fractional refinement.
 * gop=1 selects the legacy all-intra stream. */
static inline int cats_hevc_encode_ip_annexb(const uint8_t *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, unsigned gop, unsigned search, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_annexb_depth(yuv, samples, frames, cfg, out, bytes, stats, 8, gop, search);
}
static inline int cats_hevc_encode_main10_ip_annexb(const uint16_t *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, unsigned gop, unsigned search, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_annexb_depth(yuv, samples, frames, cfg, out, bytes, stats, 10, gop, search);
}

/* ISO/IEC 14496-12 video-only MP4 and ISO/IEC 14496-15 hvc1 sample entry.
 * One chunk, exact rational timing, IDR sample table for I/P, version-1
 * time/duration boxes; VPS/SPS/PPS are carried in hvcC. */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_hevc__mp4buf;
static inline void cats_hevc__mp4put(cats_hevc__mp4buf *b, const void *p, size_t n)
{
  size_t need, cap;
  uint8_t *q;
  if (b->bad || !n)return;
  if (n > SIZE_MAX - b->n) {
    b->bad = 1;
    return;
  }
  need = b->n + n;
  if (need > b->cap) {
    cap = b->cap ? b->cap : 1024;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        cap = need;
        break;
      }
      cap *= 2;
    }
    q = (uint8_t*)realloc(b->p, cap);
    if (!q) {
      b->bad = 1;
      return;
    }
    b->p = q;
    b->cap = cap;
  }
  memcpy(b->p + b->n, p, n);
  b->n = need;
}
static inline void cats_hevc__mp4be(cats_hevc__mp4buf *b, uint64_t v, unsigned n)
{
  uint8_t a[8];
  unsigned k;
  for (k = 0; k < n; k++)a[n - 1 - k] = (uint8_t)(v >> (k * 8));
  cats_hevc__mp4put(b, a, n);
}
static inline void cats_hevc__mp4zero(cats_hevc__mp4buf *b, unsigned n)
{
  static const uint8_t zero[32] = {0};
  while (n) {
    unsigned z = n > 32 ? 32 : n;
    cats_hevc__mp4put(b, zero, z);
    n -= z;
  }
}
static inline size_t cats_hevc__mp4box(cats_hevc__mp4buf *b, const char *type)
{
  size_t at = b->n;
  cats_hevc__mp4be(b, 0, 4);
  cats_hevc__mp4put(b, type, 4);
  return at;
}
static inline void cats_hevc__mp4end(cats_hevc__mp4buf *b, size_t at)
{
  size_t n;
  unsigned i;
  if (b->bad)return;
  n = b->n - at;
  if (n > UINT32_MAX || n < 8) {
    b->bad = 1;
    return;
  }
  for (i = 0; i < 4; i++)b->p[at + i] = (uint8_t)(n >> (24 - 8 * i));
}
static inline void cats_hevc__mp4matrix(cats_hevc__mp4buf *b)
{
  unsigned i;
  for (i = 0; i < 9; i++)cats_hevc__mp4be(b, i == 0 || i == 4 ? 0x10000 : i == 8 ? 0x40000000 : 0, 4);
}
static inline size_t cats_hevc__mp4startcode(const uint8_t *p, size_t n, size_t pos, unsigned *prefix)
{
  size_t i;
  for (i = pos; i < n && n - i >= 3; i++)if (!p[i] && !p[i + 1]) {
      if (p[i + 2] == 1) {
        *prefix = 3;
        return i;
      }
      if (n - i >= 4 && !p[i + 2] && p[i + 3] == 1) {
        *prefix = 4;
        return i;
      }
    }
  *prefix = 0;
  return n;
}

/* Extract a temporal sub-bitstream from this encoder's Annex B subset.
 * Four-byte start codes, one layer and one VCL NAL per picture, initial
 * VPS/SPS/PPS and optional static prefix SEI immediately before IDR only.
 * Do not change retained NAL bytes, POC, VUI timing or parameter sets.
 * This is NOT a general HEVC parser or MP4 retiming/remuxer. The caller
 * must supply a valid stream from the CATS nested encoder; structural
 * checks below reject unsupported NALs, not arbitrary invalid slice data.
 * Result is malloc-owned; 0 success, -1 invalid input, -2 allocation,
 * -4 max_output ceiling (0 disables ceiling). Output empty on error. */
static inline int cats_hevc_extract_temporal_annexb(const uint8_t *src, size_t n, unsigned max_tid, size_t max_output, uint8_t **out, size_t *bytes)
{
  size_t pos, start, next, kept = 0;
  unsigned prefix, nprefix, params = 0, seen = 0, pending = 0, signalled = 0, pass;
  uint8_t *copy = NULL;
  if (!out || !bytes)return -1;
  *out = NULL;
  *bytes = 0;
  if (!src || n < 7 || max_tid > 2)return -1;
  for (pass = 0; pass < 2; pass++) {
    size_t written = 0;
    pos = cats_hevc__mp4startcode(src, n, 0, &prefix);
    params = seen = pending = signalled = 0;
    if (pos || prefix != 4)goto invalid;
    while (prefix) {
      unsigned type, tid;
      if (prefix != 4 || n - pos < 7)goto invalid;
      start = pos + 4;
      next = cats_hevc__mp4startcode(src, n, start, &nprefix);
      if (next - start < 3 || (src[start] & 0x81) || (src[start + 1] & 0xf8) || !(src[start + 1] & 7))goto invalid;
      type = (src[start] >> 1) & 63u;
      tid = (src[start + 1] & 7u) -1;
      if (tid > 2)goto invalid;
      if (params < 3) {
        if (type != 32 + params || tid)goto invalid;
        if (type == 32) {
          if (next - start < 4)goto invalid;
          signalled = (src[start + 3] >> 1) & 7u;
          if (signalled > 2 || !(src[start + 3] & 1u))goto invalid;
        }
        if (type == 33 && (((src[start + 2] >> 1) & 7u) != signalled || !(src[start + 2] & 1u)))goto invalid;
        ++params;
      } else if (type == 39) {
        if (tid || pending)goto invalid;
        pending = 1;
      } else if (type == 20) {
        if (tid)goto invalid;
        seen = 1;
        pending = 0;
      } else if (type <= 1) {
        if (!seen || pending || tid > signalled)goto invalid;
      } else goto invalid;
      if (tid <= max_tid) {
        if (pass)memcpy(copy + written, src + pos, next - pos);
        written += next - pos;
      }
      pos = next;
      prefix = nprefix;
    }
    if (params != 3 || !seen || pending)goto invalid;
    if (!pass) {
      kept = written;
      if (max_output && kept > max_output)return -4;
      copy = (uint8_t*)malloc(kept);
      if (!copy)return -2;
    } else if (written != kept)goto invalid;
  }
  *out = copy;
  *bytes = kept;
  return 0;
invalid:
  free(copy);
  return -1;
}

static inline int cats_hevc__encode_mp4_rate_color_v1572(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip, const cats_hevc__hrd_v1541 *hrd, cats_hevc_frame_measure_v1572 *measure)
{
  cats_hevc__mp4buf b = {NULL, 0, 0, 0};
  cats_hevc_stats st;
  cats_hevc_rate_stats rs;
  cats_hevc_quality_stats_v1502 qs;
  uint8_t *annexb = NULL, ptl[13], name[32] = {9, 'c', 'a', 't', 's', ' ', 'H', 'E', 'V', 'C'};
  const uint8_t *param[3] = {NULL, NULL, NULL};
  size_t plen[3] = {0, 0, 0}, annexn = 0, pos, next, start, len, found = 0, mdat, moov, trak, mdia, minf, stbl, box, sub, entry;
  uint32_t *sizes = NULL;
  uint8_t *keys = NULL;
  uint64_t duration, mdatlen, display_width;
  size_t pending = 0, key_count = 0, last_key = 0;
  unsigned prefix, nprefix, type, i, j, zeros;
  int rc;
  if (!out || !bytes || !cfg || !frames || !gop || frames > UINT32_MAX || frames > SIZE_MAX / sizeof(*sizes))return -1;
  if (cfg->fps_den && frames > UINT64_MAX / cfg->fps_den)return -1;
  if ((search & CATS_HEVC_SEARCH_FUTURE_B) &&
      cfg->fps_den > (unsigned)INT32_MAX / cats_hevc__future_count_v1528(search))return -1;
  if (!cats_hevc_color_valid(color, format))return -1;
  display_width = (uint64_t)cfg->width << 16;
  if (color && color->sar_width) {
    if (cfg->width > 4096)return -1;
    display_width = display_width * color->sar_width / color->sar_height;
  }
  if (!display_width || display_width > UINT32_MAX)return -1;
  if (measure) {
    if (rate || hrd)return -1;
    rc = cats_hevc__encode_annexb_color_once_v1572(yuv, samples, frames, cfg, &annexb, &annexn, &st, depth, gop, search, NULL, NULL, NULL, format, color, options, quality ? &qs : NULL, weights, weight_count, transform_skip, NULL, NULL, measure);
  } else
    rc = cats_hevc__encode_annexb_rate_color_v1541(yuv, samples, frames, cfg, &annexb, &annexn, &st, depth, gop, search, rate, &rs, format, color, options, quality ? &qs : NULL, weights, weight_count, transform_skip, hrd);
  if (rc)return rc;
  sizes = (uint32_t*)malloc(frames * sizeof(*sizes));
  if (!sizes) {
    free(annexb);
    return -2;
  }
  if (gop > 1 && (search & CATS_HEVC_SEARCH_SCENECUT)) {
    keys = (uint8_t*)malloc(frames);
    if (!keys) {
      free(sizes);
      free(annexb);
      return -2;
    }
  }
  duration = (uint64_t)frames * cfg->fps_den;
  box = cats_hevc__mp4box(&b, "ftyp");
  cats_hevc__mp4put(&b, "isom", 4);
  cats_hevc__mp4be(&b, 0x200, 4);
  cats_hevc__mp4put(&b, hrd ? "isomiso6hev1mp41" : "isomiso6hvc1mp41", 16);
  cats_hevc__mp4end(&b, box);
  /* A 64-bit mdat header avoids an extra pass and supports a large chunk. */
  mdat = b.n;
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4put(&b, "mdat", 4);
  cats_hevc__mp4be(&b, 0, 8);
  pos = cats_hevc__mp4startcode(annexb, annexn, 0, &prefix);
  while (prefix) {
    start = pos + prefix;
    next = cats_hevc__mp4startcode(annexb, annexn, start, &nprefix);
    len = next - start;
    if (len < 2) {
      b.bad = 1;
      break;
    }
    type = (annexb[start] >> 1) & 63u;
    if (type >= 32 && type <= 34) {
      if (!param[type - 32]) {
        param[type - 32] = annexb + start;
        plen[type - 32] = len;
      }
      if (hrd) {
        if (found == frames || len > UINT32_MAX - 4u || pending > UINT32_MAX - 4u-len) {
          b.bad = 1;
          break;
        }
        pending += len + 4u;
        cats_hevc__mp4be(&b, len, 4);
        cats_hevc__mp4put(&b, annexb + start, len);
      }
    } else if (type == 39) {
      if (found == frames || len > UINT32_MAX - 4u || pending > UINT32_MAX - 4u-len || (!hrd && ((!keys && found % gop) || pending))) {
        b.bad = 1;
        break;
      }
      pending += len + 4u;
      cats_hevc__mp4be(&b, len, 4);
      cats_hevc__mp4put(&b, annexb + start, len);
    } else if (type == 20 || type == 1 || ((search & CATS_HEVC_SEARCH_FUTURE_B) && type == 0)) {
      if (found == frames || len > UINT32_MAX - 4u || pending > UINT32_MAX - 4u-len || (!keys && ((found % gop == 0) != (type == 20))) || (!hrd && pending && type != 20)) {
        b.bad = 1;
        break;
      }
      if (keys) {
        if (type == 20) {
          keys[found] = 1;
          ++key_count;
          last_key = found;
        } else {
          if (!found || found - last_key >= gop) {
            b.bad = 1;
            break;
          }
          keys[found] = 0;
        }
      }
      sizes[found++] = (uint32_t)(pending + len + 4u);
      pending = 0;
      cats_hevc__mp4be(&b, len, 4);
      cats_hevc__mp4put(&b, annexb + start, len);
    } else if (hrd && type == 38) {
      if (!found || pending || len > UINT32_MAX - 4u || sizes[found - 1] > UINT32_MAX - 4u-len) {
        b.bad = 1;
        break;
      }
      sizes[found - 1] += (uint32_t)(len + 4u);
      cats_hevc__mp4be(&b, len, 4);
      cats_hevc__mp4put(&b, annexb + start, len);
    } else if (type < 32) {
      b.bad = 1;
      break;
    }
    pos = next;
    prefix = nprefix;
  }
  if (found != frames || pending || !param[0] || !param[1] || !param[2] || (keys && key_count != st.key_frames))b.bad = 1;
  for (i = 0; i < 3; i++)if (plen[i] > 65535)b.bad = 1;
  /* SPS starts with one byte, then the 12-byte general profile_tier_level.
   * Copy the RBSP prefix after removing emulation-prevention bytes. */
  j = 0;
  zeros = 0;
  if (param[1])for (i = 2; i < plen[1] && j < 13; i++) {
      unsigned v = param[1][i];
      if (zeros == 2 && v == 3) {
        zeros = 0;
        continue;
      }
      ptl[j++] = (uint8_t)v;
      zeros = v == 0 ? zeros + 1 : 0;
    }
  if (j != 13 || (ptl[0] & 14u) != (cats_hevc__max_tid_v1530(search, (search & CATS_HEVC_SEARCH_FUTURE_B) ? cats_hevc__future_reorder_v1528(frames, gop, cats_hevc__future_count_v1528(search)) : 0) << 1))b.bad = 1;
  if (b.bad) {
    rc = -2;
    goto done;
  }
  mdatlen = (uint64_t)(b.n - mdat);
  for (i = 0; i < 8; i++)b.p[mdat + 8 + i] = (uint8_t)(mdatlen >> (56 - 8 * i));
  moov = cats_hevc__mp4box(&b, "moov");
  box = cats_hevc__mp4box(&b, "mvhd");
  cats_hevc__mp4be(&b, 0x01000000, 4);
  cats_hevc__mp4zero(&b, 16);
  cats_hevc__mp4be(&b, cfg->fps_num, 4);
  cats_hevc__mp4be(&b, duration, 8);
  cats_hevc__mp4be(&b, 0x10000, 4);
  cats_hevc__mp4be(&b, 0x100, 2);
  cats_hevc__mp4zero(&b, 10);
  cats_hevc__mp4matrix(&b);
  cats_hevc__mp4zero(&b, 24);
  cats_hevc__mp4be(&b, 2, 4);
  cats_hevc__mp4end(&b, box);
  trak = cats_hevc__mp4box(&b, "trak");
  box = cats_hevc__mp4box(&b, "tkhd");
  cats_hevc__mp4be(&b, 0x01000007, 4);
  cats_hevc__mp4zero(&b, 16);
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, duration, 8);
  cats_hevc__mp4zero(&b, 16);
  cats_hevc__mp4matrix(&b);
  cats_hevc__mp4be(&b, display_width, 4);
  cats_hevc__mp4be(&b, (uint32_t)cfg->height << 16, 4);
  cats_hevc__mp4end(&b, box);
  mdia = cats_hevc__mp4box(&b, "mdia");
  box = cats_hevc__mp4box(&b, "mdhd");
  cats_hevc__mp4be(&b, 0x01000000, 4);
  cats_hevc__mp4zero(&b, 16);
  cats_hevc__mp4be(&b, cfg->fps_num, 4);
  cats_hevc__mp4be(&b, duration, 8);
  cats_hevc__mp4be(&b, 0x55c4, 2);
  cats_hevc__mp4be(&b, 0, 2);
  cats_hevc__mp4end(&b, box);
  box = cats_hevc__mp4box(&b, "hdlr");
  cats_hevc__mp4zero(&b, 8);
  cats_hevc__mp4put(&b, "vide", 4);
  cats_hevc__mp4zero(&b, 12);
  cats_hevc__mp4put(&b, "cats HEVC", 10);
  cats_hevc__mp4end(&b, box);
  minf = cats_hevc__mp4box(&b, "minf");
  box = cats_hevc__mp4box(&b, "vmhd");
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4zero(&b, 8);
  cats_hevc__mp4end(&b, box);
  box = cats_hevc__mp4box(&b, "dinf");
  sub = cats_hevc__mp4box(&b, "dref");
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, 1, 4);
  entry = cats_hevc__mp4box(&b, "url ");
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4end(&b, entry);
  cats_hevc__mp4end(&b, sub);
  cats_hevc__mp4end(&b, box);
  stbl = cats_hevc__mp4box(&b, "stbl");
  box = cats_hevc__mp4box(&b, "stsd");
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, 1, 4);
  sub = cats_hevc__mp4box(&b, hrd ? "hev1" : "hvc1");
  cats_hevc__mp4zero(&b, 6);
  cats_hevc__mp4be(&b, 1, 2);
  cats_hevc__mp4zero(&b, 16);
  cats_hevc__mp4be(&b, cfg->width, 2);
  cats_hevc__mp4be(&b, cfg->height, 2);
  cats_hevc__mp4be(&b, 0x480000, 4);
  cats_hevc__mp4be(&b, 0x480000, 4);
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, 1, 2);
  cats_hevc__mp4put(&b, name, 32);
  cats_hevc__mp4be(&b, 24, 2);
  cats_hevc__mp4be(&b, 65535, 2);
  entry = cats_hevc__mp4box(&b, "hvcC");
  cats_hevc__mp4be(&b, 1, 1);
  cats_hevc__mp4put(&b, ptl + 1, 12);
  cats_hevc__mp4be(&b, 0xf000, 2);
  cats_hevc__mp4be(&b, 0xfc, 1);
  cats_hevc__mp4be(&b, 0xfcu | cats_hevc__chroma_idc(format), 1);
  cats_hevc__mp4be(&b, 0xf8u | (depth - 8), 1);
  cats_hevc__mp4be(&b, 0xf8u | (depth - 8), 1);
  cats_hevc__mp4be(&b, 0, 2);
  cats_hevc__mp4be(&b, 0x47u | (((ptl[0] >> 1 & 7u) +1u) << 3), 1);
  cats_hevc__mp4be(&b, 3, 1);
  for (i = 0; i < 3; i++) {
    cats_hevc__mp4be(&b, (hrd ? 0x20u : 0xa0u) + i, 1);
    cats_hevc__mp4be(&b, 1, 2);
    cats_hevc__mp4be(&b, plen[i], 2);
    cats_hevc__mp4put(&b, param[i], plen[i]);
  }
  cats_hevc__mp4end(&b, entry);
  if (color && color->signal_present) {
    entry = cats_hevc__mp4box(&b, "colr");
    cats_hevc__mp4put(&b, "nclx", 4);
    cats_hevc__mp4be(&b, color->primaries, 2);
    cats_hevc__mp4be(&b, color->transfer, 2);
    cats_hevc__mp4be(&b, color->matrix, 2);
    cats_hevc__mp4be(&b, color->full_range << 7, 1);
    cats_hevc__mp4end(&b, entry);
  }
  if (color && color->sar_width) {
    entry = cats_hevc__mp4box(&b, "pasp");
    cats_hevc__mp4be(&b, color->sar_width, 4);
    cats_hevc__mp4be(&b, color->sar_height, 4);
    cats_hevc__mp4end(&b, entry);
  }
  if (color && color->mastering_present) {
    entry = cats_hevc__mp4box(&b, "mdcv");
    for (i = 0; i < 3; i++) {
      cats_hevc__mp4be(&b, color->primary_x[i], 2);
      cats_hevc__mp4be(&b, color->primary_y[i], 2);
    }
    cats_hevc__mp4be(&b, color->white_x, 2);
    cats_hevc__mp4be(&b, color->white_y, 2);
    cats_hevc__mp4be(&b, color->max_luminance, 4);
    cats_hevc__mp4be(&b, color->min_luminance, 4);
    cats_hevc__mp4end(&b, entry);
  }
  if (color && color->light_present) {
    entry = cats_hevc__mp4box(&b, "clli");
    cats_hevc__mp4be(&b, color->max_cll, 2);
    cats_hevc__mp4be(&b, color->max_fall, 2);
    cats_hevc__mp4end(&b, entry);
  }
  cats_hevc__mp4end(&b, sub);
  cats_hevc__mp4end(&b, box);
  box = cats_hevc__mp4box(&b, "stts");
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4be(&b, frames, 4);
  cats_hevc__mp4be(&b, cfg->fps_den, 4);
  cats_hevc__mp4end(&b, box);
  if (search & CATS_HEVC_SEARCH_FUTURE_B) {
    /* Signed version-1 composition offsets: DTS is decode order,
     * PTS is original display order. No global presentation delay. */
    box = cats_hevc__mp4box(&b, "ctts");
    cats_hevc__mp4be(&b, 0x01000000, 4);
    cats_hevc__mp4be(&b, frames, 4);
    for (pos = 0; pos < frames; pos++) {
      size_t display = cats_hevc__hier_slot(pos, frames, gop, search).display;
      uint32_t offset = display >= pos ? (uint32_t)(display - pos) * cfg->fps_den : 0u-(uint32_t)(pos - display) * cfg->fps_den;
      cats_hevc__mp4be(&b, 1, 4);
      cats_hevc__mp4be(&b, offset, 4);
    }
    cats_hevc__mp4end(&b, box);
  }
  if (gop > 1) {
    box = cats_hevc__mp4box(&b, "stss");
    cats_hevc__mp4be(&b, 0, 4);
    cats_hevc__mp4be(&b, keys ? key_count : (frames - 1) / gop + 1, 4);
    if (keys) {
      for (pos = 0; pos < frames; pos++)if (keys[pos])cats_hevc__mp4be(&b, pos + 1, 4);
    } else for (pos = 0; pos < frames;) {
        cats_hevc__mp4be(&b, pos + 1, 4);
        if (frames - pos <= gop)break;
        pos += gop;
      }
    cats_hevc__mp4end(&b, box);
  }
  box = cats_hevc__mp4box(&b, "stsc");
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4be(&b, frames, 4);
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4end(&b, box);
  box = cats_hevc__mp4box(&b, "stsz");
  cats_hevc__mp4zero(&b, 8);
  cats_hevc__mp4be(&b, frames, 4);
  for (pos = 0; pos < frames; pos++)cats_hevc__mp4be(&b, sizes[pos], 4);
  cats_hevc__mp4end(&b, box);
  box = cats_hevc__mp4box(&b, "stco");
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4be(&b, mdat + 16, 4);
  cats_hevc__mp4end(&b, box);
  cats_hevc__mp4end(&b, stbl);
  cats_hevc__mp4end(&b, minf);
  cats_hevc__mp4end(&b, mdia);
  cats_hevc__mp4end(&b, trak);
  cats_hevc__mp4end(&b, moov);
  if (b.bad) {
    rc = -2;
    goto done;
  }
  if (measure)for (pos = 0; pos < frames; pos++)measure[pos].mp4_sample_bytes = sizes[measure[pos].coding_index];
  st.bytes = b.n;
  *out = b.p;
  *bytes = b.n;
  if (stats) * stats = st;
  if (rate && rate_stats) * rate_stats = rs;
  if (quality) * quality = qs;
  b.p = NULL;
  rc = 0;
done:
  free(b.p);
  free(sizes);
  free(keys);
  free(annexb);
  return rc;
}

static inline int cats_hevc__encode_mp4_rate_color_v1541(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip, const cats_hevc__hrd_v1541 *hrd)
{
  return cats_hevc__encode_mp4_rate_color_v1572(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rate_stats, format, color, options, quality, weights, weight_count, transform_skip, hrd, NULL);
}

static inline int cats_hevc__encode_mp4_rate_color_v1537(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rate_stats, unsigned format, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, cats_hevc_quality_stats_v1502 *quality, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip)
{
  return cats_hevc__encode_mp4_rate_color_v1541(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rate_stats, format, color, options, quality, weights, weight_count, transform_skip, NULL);
}
static inline int cats_hevc__encode_mp4_rate_color(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rs, unsigned format, const cats_hevc_color_config *color)
{
  return cats_hevc__encode_mp4_rate_color_v1537(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format, color, NULL, NULL, NULL, 0, 0);
}
static inline int cats_hevc__encode_mp4_rate_format(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rs, unsigned format)
{
  return cats_hevc__encode_mp4_rate_color(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format, NULL);
}
static inline int cats_hevc__encode_mp4_rate_depth(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate, cats_hevc_rate_stats *rs)
{
  return cats_hevc__encode_mp4_rate_format(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, 0);
}
static inline int cats_hevc__encode_mp4_depth(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, unsigned depth, unsigned gop, unsigned search)
{
  return cats_hevc__encode_mp4_rate_depth(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, NULL, NULL);
}

static inline int cats_hevc_encode_mp4(const uint8_t *yuv, size_t samples, size_t frames,
                                       const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_mp4_depth(yuv, samples, frames, cfg, out, bytes, stats, 8, 1, 0);
}
static inline int cats_hevc_encode_main10_mp4(const uint16_t *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_mp4_depth(yuv, samples, frames, cfg, out, bytes, stats, 10, 1, 0);
}

static inline int cats_hevc_encode_ip_mp4(const uint8_t *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, unsigned gop, unsigned search, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_mp4_depth(yuv, samples, frames, cfg, out, bytes, stats, 8, gop, search);
}
static inline int cats_hevc_encode_main10_ip_mp4(const uint16_t *yuv, size_t samples,
    size_t frames, const cats_hevc_config *cfg, unsigned gop, unsigned search, uint8_t **out, size_t *bytes, cats_hevc_stats *stats)
{
  return cats_hevc__encode_mp4_depth(yuv, samples, frames, cfg, out, bytes, stats, 10, gop, search);
}

/* Byte-budgeted Main/Main10 I/P. Output and both statistics are atomic.
 * The final target is floor(frames*target_bps*fps_den/(8*fps_num)).
 * Every prefix is bounded by its rational allowance + burst_bytes, clipped
 * to the final target. Up to seven passes retry with stricter QP floors.
 * No filler, no HRD/VBV signaling, no lookahead. Nonmonotonic sizes and
 * greedy prior-frame decisions mean failure (-4)
 * is not proof that every possible QP schedule is infeasible. */
static inline int cats_hevc_encode_ip_rate_annexb(const uint8_t *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return rate ? cats_hevc__encode_annexb_rate_depth(yuv, samples, frames, cfg, out, bytes, stats, 8, gop, search, rate, rs) : -1;
}
static inline int cats_hevc_encode_main10_ip_rate_annexb(const uint16_t *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return rate ? cats_hevc__encode_annexb_rate_depth(yuv, samples, frames, cfg, out, bytes, stats, 10, gop, search, rate, rs) : -1;
}
static inline int cats_hevc_encode_ip_rate_mp4(const uint8_t *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return rate ? cats_hevc__encode_mp4_rate_depth(yuv, samples, frames, cfg, out, bytes, stats, 8, gop, search, rate, rs) : -1;
}
static inline int cats_hevc_encode_main10_ip_rate_mp4(const uint16_t *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return rate ? cats_hevc__encode_mp4_rate_depth(yuv, samples, frames, cfg, out, bytes, stats, 10, gop, search, rate, rs) : -1;
}

/* v1445/v1446 native format API. Samples are tightly packed planar Y,U,V
 * (only Y for CATS_HEVC_400),
 * uint8_t for depth 8, right-aligned host uint16_t for depth 10/12.
 * rate=NULL selects fixed QP (including cfg.lossless); non-NULL selects
 * the same measured ES-only budget as the existing Main/Main10 APIs. */
static inline int cats_hevc_encode_format_annexb(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned format, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return cats_hevc__encode_annexb_rate_format(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format);
}
static inline int cats_hevc_encode_format_mp4(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned format, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return cats_hevc__encode_mp4_rate_format(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format);
}

/* v1446: optional static metadata, same sample and rate semantics as format API.
 * Caller owns the metadata; no input pixels are rescaled or colour-converted.
 * NULL color preserves the existing output exactly. ES rate includes SEI. */
static inline int cats_hevc_encode_color_annexb(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned format, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, const cats_hevc_color_config *color, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return cats_hevc__encode_annexb_rate_color(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format, color);
}
static inline int cats_hevc_encode_color_mp4(const void *yuv, size_t samples, size_t frames,
    const cats_hevc_config *cfg, unsigned format, unsigned depth, unsigned gop, unsigned search,
    const cats_hevc_rate_config *rate, const cats_hevc_color_config *color, uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs)
{
  return cats_hevc__encode_mp4_rate_color(yuv, samples, frames, cfg, out, bytes, stats, depth, gop, search, rate, rs, format, color);
}
/* v1502: standard I/P encoder, optional PPS/slice chroma QP, explicit
 * frame QP, quality stats and exact output ceiling. The rate argument is
 * still the original elementary-stream rate mode; max_output_bytes is an
 * additional final output ceiling (including container for MP4), zero=off.
 * Return -4 if the rate/size ceiling is missed; no outputs/stats on failure. */
static inline int cats_hevc__encode_qp_v1537(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, unsigned transform_skip)
{
  uint8_t *p = NULL;
  size_t n = 0;
  cats_hevc_stats st;
  cats_hevc_rate_stats r;
  cats_hevc_quality_stats_v1502 q;
  int rc;
  if (!out || !bytes)return -1;
  *out = NULL;
  *bytes = 0;
  rc = mp4 ? cats_hevc__encode_mp4_rate_color_v1537(yuv, samples, frames, cfg, &p, &n, stats ? &st : NULL, depth, gop, search, rate, &r, format, color, options, quality ? &q : NULL, weights, weight_count, transform_skip) :
       cats_hevc__encode_annexb_rate_color_v1537(yuv, samples, frames, cfg, &p, &n, stats ? &st : NULL, depth, gop, search, rate, &r, format, color, options, quality ? &q : NULL, weights, weight_count, transform_skip);
  if (rc)return rc;
  if (max_output_bytes && n > max_output_bytes) {
    free(p);
    return -4;
  }
  *out = p;
  *bytes = n;
  if (stats) * stats = st;
  if (rate && rs) * rs = r;
  if (quality) * quality = q;
  return 0;
}
static inline int cats_hevc_encode_qp_annexb_v1502(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality)
{
  return cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, out, bytes, stats, rs, quality, 0, NULL, 0, 0);
}
static inline int cats_hevc_encode_qp_mp4_v1502(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality)
{
  return cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, out, bytes, stats, rs, quality, 1, NULL, 0, 0);
}
/* v1535: exact per-display-picture tables; NULL/0 is the legacy path.
 * Same output ceilings, QP options, quality stats and rate semantics as v1502.
 * mp4 selects Annex B (0) or MP4 (1). */
static inline int cats_hevc_encode_weight_plan_v1535(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4)
{
  if (mp4 > 1) {
    if (out) * out = NULL;
    if (bytes) * bytes = 0;
    return -1;
  }
  return cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, out, bytes, stats, rs, quality, mp4, weights, weight_count, 0);
}
/* v1537: optional standard 4x4 transform skip, measured whole-CU search.
 * transform_skip=0 is exactly v1535/v1536 behavior; 1 enables CU_RD and
 * PPS transform skip for lossy clips. Lossless keeps bypass and no TS flags.
 * All previous public signatures and struct layouts are unchanged. */
static inline int cats_hevc_encode_transform_skip_v1537(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned transform_skip)
{
  if (mp4 > 1 || transform_skip > 1) {
    if (out) * out = NULL;
    if (bytes) * bytes = 0;
    return -1;
  }
  return cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, out, bytes, stats, rs, quality, mp4, weights, weight_count, transform_skip);
}
/* v1538: mode 0=legacy, 1=standard TS, 2=TS + explicit inter RDPCM
 * (signals Main 4:4:4 RExt at 8/10/12 bits, preserves input chroma format).
 * Lossless mode 2 selects directional
 * residuals in transquant bypass, without transform-skip flags. */
static inline int cats_hevc_encode_rdpcm_v1538(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned mode)
{
  if (mp4 > 1 || mode > 2) {
    if (out) * out = NULL;
    if (bytes) * bytes = 0;
    return -1;
  }
  return cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, out, bytes, stats, rs, quality, mp4, weights, weight_count, mode);
}
/* v1539: mode 3 enables both intra and inter RDPCM with conservative
 * lossless candidate restrictions for older FFmpeg decoders. Mode 4
 * enables unrestricted normative candidate selection. Both apply the
 * specified angular boundary-filter bypass for lossless intra.
 * Modes 0..2 retain the preceding API behavior and bitstream. */
static inline int cats_hevc_encode_rdpcm_v1539(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned mode)
{
  if (mp4 > 1 || mode > 4) {
    if (out) * out = NULL;
    if (bytes) * bytes = 0;
    return -1;
  }
  return cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, out, bytes, stats, rs, quality, mp4, weights, weight_count, mode);
}
/* v1540: 0..4 preserve v1539; 5 uses dedicated significance contexts,
 * 6 persistent Rice, 7 both; 8 intra TS rotation, 9 all three. Modes 8/9
 * are lossy only. Mode 10 chooses the smallest actual stream among the
 * compatible candidates without increasing any plane SSE versus mode 3
 * when that baseline meets the requested budget. New modes include conservative RDPCM.
 * All entropy histories live in the snapshot-able slice CABAC context. */
static inline int cats_hevc_encode_rext_entropy_v1540(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned mode)
{
  unsigned large_cu = mode & 4294967280u;
  mode &= ~4294967280u;
  if (mp4 > 1 || mode > 10) {
    if (out) * out = NULL;
    if (bytes) * bytes = 0;
    return -1;
  }
  if (mode != 10)return cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, out, bytes, stats, rs, quality, mp4, weights, weight_count, mode | large_cu);
  /* Sequence-wide tools are signalled in the SPS. Compare complete
   * streams, not incompatible per-CU switches. Keep the baseline if a
   * candidate increases any plane SSE, even when its stream is smaller.
   * If mode 3 cannot meet the budget (-4), select among successful
   * candidates instead. Other errors are propagated transactionally. */
  {
    static const unsigned modes[6] = {3, 5, 6, 7, 8, 9};
    uint8_t *best = NULL;
    size_t best_n = 0;
    unsigned i, k, limit, have_baseline = 0;
    cats_hevc_stats best_st;
    cats_hevc_rate_stats best_rs;
    cats_hevc_quality_stats_v1502 best_q, baseline_q;
    if (out) * out = NULL;
    if (bytes) * bytes = 0;
    if (!out || !bytes || !cfg)return -1;
    limit = cfg->lossless ? 4u : 6u;
    for (i = 0; i < limit; i++) {
      uint8_t *trial = NULL;
      size_t n = 0;
      cats_hevc_stats st;
      cats_hevc_rate_stats r;
      cats_hevc_quality_stats_v1502 q;
      int rc = cats_hevc__encode_qp_v1537(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, max_output_bytes, &trial, &n, &st, rate ? &r : NULL, &q, mp4, weights, weight_count, modes[i] | large_cu);
      unsigned admissible = 1;
      if (rc == -4)continue;
      if (rc) {
        free(best);
        return rc;
      }
      if (!i) {
        baseline_q = q;
        have_baseline = 1;
      }
      if (have_baseline)for (k = 0; k < 3; k++)if (q.sse[k] > baseline_q.sse[k])admissible = 0;
      if (admissible && (!best || n < best_n || (n == best_n &&
                         q.sse[0] + q.sse[1] + q.sse[2] < best_q.sse[0] + best_q.sse[1] + best_q.sse[2]))) {
        free(best);
        best = trial;
        best_n = n;
        best_st = st;
        best_q = q;
        if (rate)best_rs = r;
      } else free(trial);
    }
    if (!best)return -4;
    *out = best;
    *bytes = best_n;
    if (stats) * stats = best_st;
    if (rate && rs) * rs = best_rs;
    if (quality) * quality = best_q;
    return 0;
  }
}
/* v1541 native NAL-HRD CBR. rate->target_bps must be a multiple of 64,
 * burst_bytes=0; max_au_bytes counts Annex B bytes or MP4 NAL bytes.
 * fps rational 1..240, components <= 1000000. One temporal sublayer,
 * one CPB, regular or reordered GOPs; lossy mode 0..7, 8/9 intra only.
 * No DU/HRD extraction.
 * The exact rational byte clock distributes fractional bytes across AUs.
 * A two-picture CPB and a one-picture-plus-byte initial delay avoid
 * underflow even on random access at subsequent IDR buffering periods.
 * rate_stats.target_bytes/coded_bytes/peak_au_bytes count the same;
 * stats.bytes and max_output_bytes count final serialized file bytes. */
static inline int cats_hevc_encode_hrd_cbr_v1541(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned mode)
{
  cats_hevc__hrd_v1541 h;
  cats_hevc_stats st;
  cats_hevc_rate_stats rr;
  cats_hevc_quality_stats_v1502 q;
  uint64_t total, step, rem, den, slot;
  uint8_t *p = NULL;
  size_t n = 0;
  int rc;
  unsigned level, tier;
  if (out) * out = NULL;
  if (bytes) * bytes = 0;
  if (!out || !bytes || !cfg || !rate || !frames || !gop || mp4 > 1 || (mode & ~4294967280u) > 9 || ((mode & ~4294967280u) >= 8 && gop != 1) || cfg->lossless || rate->burst_bytes ||
      !rate->target_bps || (rate->target_bps & 63u) || !cfg->fps_num || !cfg->fps_den || cfg->fps_num > 1000000u || cfg->fps_den > cfg->fps_num ||
      (uint64_t)cfg->fps_num > (uint64_t)cfg->fps_den * 240u || !cats_hevc_search_valid(search) || (depth != 8 && depth != 10 && depth != 12) ||
      (search & CATS_HEVC_SEARCH_TEMPORAL_LAYERS) || !cats_hevc_format_frame_samples(cfg->width, cfg->height, format) ||
      !cats_hevc__rate_budget(cfg, rate, frames, &total, &step, &rem, &den))return -1;
  slot = step + (rem != 0);
  if (step < 128u || slot > UINT32_MAX - 64u || total > SIZE_MAX)return -4;
  if ((rate->max_au_bytes && slot > rate->max_au_bytes) || (max_output_bytes && total > max_output_bytes))return -4;
  if (!cats_hevc__choose_level_format_v1541((cfg->width + 7u) & ~7u, (cfg->height + 7u) & ~7u, cfg->fps_num, cfg->fps_den,
      (size_t)slot + 64u, &level, &tier, depth, format, rate->target_bps, slot * 16u))return -3;
  h.vbr = 0;
  h.prefix_cap = NULL;
  h.byte_stream = !mp4;
  h.bps = rate->target_bps;
  h.cpb_units = (uint32_t)slot;
  h.level = level;
  h.tier = tier;
  h.max_output = max_output_bytes;
  h.initial_delay = (uint32_t)(((uint64_t)90000u * cfg->fps_den + cfg->fps_num - 1u) / cfg->fps_num +
                               (UINT64_C(720000) + h.bps - 1u) / h.bps);
  rc = mp4 ? cats_hevc__encode_mp4_rate_color_v1541(yuv, samples, frames, cfg, &p, &n, &st, depth, gop, search, rate, &rr, format, color, options, quality ? &q : NULL, weights, weight_count, mode, &h) :
       cats_hevc__encode_annexb_rate_color_v1541(yuv, samples, frames, cfg, &p, &n, &st, depth, gop, search, rate, &rr, format, color, options, quality ? &q : NULL, weights, weight_count, mode, &h);
  if (rc)return rc;
  if (max_output_bytes && n > max_output_bytes) {
    free(p);
    return -4;
  }
  *out = p;
  *bytes = n;
  if (stats) * stats = st;
  if (rs) * rs = rr;
  if (quality) * quality = q;
  return 0;
}
/* v1542: NAL-HRD capped VBR. Separate average sequence budget and peak
 * transfer rate; CPB bytes must be positive/even (16-bit granularity).
 * No filler. burst_bytes allows average-budget prefix overshoot, clipped
 * to total target; unused bytes remain available to later frames. The
 * independently tracked CPB credit enforces each AU's arrival deadline.
 * Full CPB startup delay (rounded down to 90 kHz); BP resignal at IDR.
 * Same restrictions as CBR for temporal layers, lossy and rotation.
 * peak_bps is a multiple of 64 and >= rate->target_bps. max_au_bytes
 * and rate_stats count Annex B or MP4 NAL bytes, not the MP4 wrapper. */
static inline int cats_hevc__encode_hrd_vbr_v1543(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned mode,
    uint32_t peak_bps, uint32_t cpb_bytes, const uint64_t *prefix_cap)
{
  cats_hevc__hrd_v1541 h;
  cats_hevc_stats st;
  cats_hevc_rate_stats rr;
  cats_hevc_quality_stats_v1502 q;
  uint64_t total, step, rem, den, full, limit;
  uint8_t *p = NULL;
  size_t n = 0;
  int rc;
  unsigned level, tier;
  if (out) * out = NULL;
  if (bytes) * bytes = 0;
  if (!out || !bytes || !cfg || !rate || !frames || !gop || mp4 > 1 || (mode & ~4294967280u) > 9 || ((mode & ~4294967280u) >= 8 && gop != 1) || cfg->lossless ||
      !rate->target_bps || !peak_bps || (peak_bps & 63u) || peak_bps < rate->target_bps || !cpb_bytes || (cpb_bytes & 1u) ||
      !cfg->fps_num || !cfg->fps_den || cfg->fps_num > 1000000u || cfg->fps_den > cfg->fps_num ||
      (uint64_t)cfg->fps_num > (uint64_t)cfg->fps_den * 240u || !cats_hevc_search_valid(search) || (depth != 8 && depth != 10 && depth != 12) ||
      (search & CATS_HEVC_SEARCH_TEMPORAL_LAYERS) || !cats_hevc_format_frame_samples(cfg->width, cfg->height, format) ||
      !cats_hevc__rate_budget(cfg, rate, frames, &total, &step, &rem, &den))return -1;
  full = (uint64_t)cpb_bytes * 8u * 90000u / peak_bps;
  if (!full || full > 0xffffffu)return -1;
  if (!total || total > SIZE_MAX)return -4;
  /* Select a level capable of all AUs allowed by the CPB and average
   * cap, including the temporary start codes used for MP4 assembly. */
  limit = cpb_bytes;
  if (limit > total)limit = total;
  if (rate->max_au_bytes && limit > rate->max_au_bytes)limit = rate->max_au_bytes;
  limit += 64u;
  {
    uint64_t cap = cats_hevc__max_au_budget(cfg->fps_num, cfg->fps_den, depth, format);
    if (limit > cap)limit = cap;
  }
  if (limit > SIZE_MAX || !cats_hevc__choose_level_format_v1541((cfg->width + 7u) & ~7u, (cfg->height + 7u) & ~7u, cfg->fps_num, cfg->fps_den,
      (size_t)limit, &level, &tier, depth, format, peak_bps, (uint64_t)cpb_bytes * 8u))return -3;
  h.vbr = 1;
  h.prefix_cap = prefix_cap;
  h.byte_stream = !mp4;
  h.bps = peak_bps;
  h.cpb_units = cpb_bytes / 2u;
  h.level = level;
  h.tier = tier;
  h.max_output = max_output_bytes;
  h.initial_delay = (uint32_t)full;
  rc = mp4 ? cats_hevc__encode_mp4_rate_color_v1541(yuv, samples, frames, cfg, &p, &n, &st, depth, gop, search, rate, &rr, format, color, options, quality ? &q : NULL, weights, weight_count, mode, &h) :
       cats_hevc__encode_annexb_rate_color_v1541(yuv, samples, frames, cfg, &p, &n, &st, depth, gop, search, rate, &rr, format, color, options, quality ? &q : NULL, weights, weight_count, mode, &h);
  if (rc)return rc;
  if (max_output_bytes && n > max_output_bytes) {
    free(p);
    return -4;
  }
  *out = p;
  *bytes = n;
  if (stats) * stats = st;
  if (rs) * rs = rr;
  if (quality) * quality = q;
  return 0;
}


/* Legacy VBR entry point, with no lookahead ceiling. */
static inline int cats_hevc_encode_hrd_vbr_v1542(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned mode,
    uint32_t peak_bps, uint32_t cpb_bytes)
{
  return cats_hevc__encode_hrd_vbr_v1543(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, weights, weight_count, max_output_bytes, out, bytes, stats, rs, quality, mp4, mode, peak_bps, cpb_bytes, NULL);
}

/* v1543: fixed-QP pilot followed by actual HRD encodes with decode-order
 * weighted prefix budgets. All legacy average, burst, peak, CPB and AU
 * bounds remain in force. The pilot is never published. Two weight curves
 * temper measured picture complexity; final exact byte budget is shared
 * via quotient/remainder arithmetic, not floating point. */
enum { CATS_HEVC_LOOKAHEAD_BALANCED = 1, CATS_HEVC_LOOKAHEAD_COMPLEXITY = 2, CATS_HEVC_LOOKAHEAD_AUTO = 3 };
typedef struct {
  unsigned pilot_qp, selected_policy, successful_mask; /* bit 0 baseline, bits 1/2 planned */
  uint64_t pilot_bytes;
  size_t pilot_frames;
} cats_hevc_lookahead_stats_v1543;
static inline unsigned cats_hevc__lookahead_weight_v1543(size_t n, size_t maximum, unsigned policy)
{
  /* Normalize without multiplying a potentially huge size_t. Actual
   * encoder AU limit is far smaller; rounding is conservative. */
  uint64_t a = n, b = maximum;
  while (b > UINT64_MAX / 1024u) {
    a >>= 1;
    b >>= 1;
  }
  return (policy == 1 ? 256u : 64u) + (unsigned)(a * (policy == 1 ? 768u : 960u) / b);
}
static inline int cats_hevc__lookahead_caps_v1543(const size_t *sizes, size_t frames, uint64_t total, unsigned policy, uint64_t *caps)
{
  size_t i, maximum = 0;
  uint64_t sum = 0, rem = 0, prefix = 0, whole, part;
  if (!sizes || !caps || !frames || frames > UINT32_MAX || !total || (policy != 1 && policy != 2))return 0;
  for (i = 0; i < frames; i++)if (sizes[i] > maximum)maximum = sizes[i];
  if (!maximum)return 0;
  for (i = 0; i < frames; i++)sum += cats_hevc__lookahead_weight_v1543(sizes[i], maximum, policy);
  whole = total / sum;
  part = total % sum;
  /* sum <= 1024 * UINT32_MAX, so remainder times weight + carry
   * fits uint64_t. Prefix never exceeds total. */
  for (i = 0; i < frames; i++) {
    unsigned w = cats_hevc__lookahead_weight_v1543(sizes[i], maximum, policy);
    uint64_t fraction = part * w + rem;
    prefix += whole * w + fraction / sum;
    rem = fraction % sum;
    caps[i] = prefix;
  }
  return prefix == total && rem == 0;
}
/* Full-clip native lookahead: policy 1 or 2 forces the respective plan;
 * policy 3 compares baseline and both plans, returning a successful
 * candidate with no higher SSE in any plane than baseline if available.
 * Prefer lower total SSE, then smaller serialized size. When baseline
 * fails with -4, the successful plans compete without baseline constraint.
 * Allocation/invalid errors propagate; no statistics or partial output
 * are published on failure. Rate stats describe the selected stream only. */
static inline int cats_hevc_encode_hrd_vbr_lookahead_v1543(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_rate_config *rate,
    const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, size_t max_output_bytes,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_rate_stats *rs, cats_hevc_quality_stats_v1502 *quality, unsigned mp4, unsigned mode,
    uint32_t peak_bps, uint32_t cpb_bytes, unsigned policy, cats_hevc_lookahead_stats_v1543 *lookahead)
{
  cats_hevc_lookahead_stats_v1543 ls = {0, 0, 0, 0, 0};
  cats_hevc_quality_stats_v1502 bq, baseq, q;
  cats_hevc_stats bst, st;
  cats_hevc_rate_stats brs, rr;
  cats_hevc_config pilot;
  uint8_t *best = NULL,*trial = NULL;
  size_t best_n = 0, n = 0, fs,*sizes = NULL;
  uint64_t *caps = NULL, total, step, rem, den;
  unsigned k, p, first, last;
  int rc, have_base = 0;
  if (out) * out = NULL;
  if (bytes) * bytes = 0;
  if (!out || !bytes || !cfg || !rate || !yuv || !frames || !gop || policy < 1 || policy > 3 || mp4 > 1 || (mode & ~4294967280u) > 9 || ((mode & ~4294967280u) >= 8 && gop != 1) || cfg->lossless || cfg->qp > 51 ||
      !rate->target_bps || !peak_bps || (peak_bps & 63u) || peak_bps < rate->target_bps || !cpb_bytes || (cpb_bytes & 1u) ||
      !cfg->fps_num || !cfg->fps_den || cfg->fps_num > 1000000u || cfg->fps_den > cfg->fps_num || (uint64_t)cfg->fps_num > (uint64_t)cfg->fps_den * 240u ||
      !cats_hevc_search_valid(search) || (search & CATS_HEVC_SEARCH_TEMPORAL_LAYERS) || (depth != 8 && depth != 10 && depth != 12) ||
      !cats_hevc_color_valid(color, format) || !cats_hevc__qp_options_valid_v1502(options, frames, format, 0, 1) ||
      !(fs = cats_hevc_format_frame_samples(cfg->width, cfg->height, format)) || frames > SIZE_MAX / fs || samples != frames * fs ||
      frames > SIZE_MAX / sizeof(*sizes) || frames > SIZE_MAX / sizeof(*caps) ||
      samples > UINT64_MAX / ((UINT64_C(1) << depth) -1) / ((UINT64_C(1) << depth) -1) ||
      !cats_hevc__rate_budget(cfg, rate, frames, &total, &step, &rem, &den))return -1;
  if (!total || total > SIZE_MAX)return -4;
  {
    uint64_t delay = (uint64_t)cpb_bytes * 8u * 90000u / peak_bps;
    if (!delay || delay > 0xffffffu)return -1;
  }
  /* Baseline before pilot: even if the pilot exceeds the supported level,
   * an already successful baseline remains usable in AUTO mode. */
  if (policy == 3) {
    rc = cats_hevc__encode_hrd_vbr_v1543(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, weights, weight_count, max_output_bytes, &best, &best_n, &bst, &brs, &bq, mp4, mode, peak_bps, cpb_bytes, NULL);
    if (rc && rc != -4)return rc;
    if (!rc) {
      have_base = 1;
      baseq = bq;
      ls.successful_mask = 1;
    }
  }
  sizes = (size_t*)malloc(frames * sizeof(*sizes));
  caps = (uint64_t*)malloc(frames * sizeof(*caps));
  if (!sizes || !caps) {
    rc = -2;
    goto done;
  }
  pilot = *cfg;
  if (pilot.qp < rate->min_qp)pilot.qp = rate->min_qp;
  if (pilot.qp > rate->max_qp)pilot.qp = rate->max_qp;
  rc = cats_hevc__encode_annexb_color_once_v1543(yuv, samples, frames, &pilot, &trial, &n, NULL, depth, gop, search, NULL, NULL, NULL, format, color, options, NULL, weights, weight_count, mode, NULL, sizes);
  if (rc == -3 && pilot.qp != rate->max_qp) {
    pilot.qp = rate->max_qp;
    rc = cats_hevc__encode_annexb_color_once_v1543(yuv, samples, frames, &pilot, &trial, &n, NULL, depth, gop, search, NULL, NULL, NULL, format, color, options, NULL, weights, weight_count, mode, NULL, sizes);
  }
  if (rc) {
    if (rc == -3 && have_base)goto publish;
    goto done;
  }
  ls.pilot_bytes = n;
  ls.pilot_frames = frames;
  ls.pilot_qp = pilot.qp;
  free(trial);
  trial = NULL;
  first = policy == 3 ? 1u : policy;
  last = policy == 3 ? 2u : policy;
  for (p = first; p <= last; p++) {
    unsigned admissible = 1;
    if (!cats_hevc__lookahead_caps_v1543(sizes, frames, total, p, caps)) {
      rc = -1;
      goto done;
    }
    rc = cats_hevc__encode_hrd_vbr_v1543(yuv, samples, frames, cfg, format, depth, gop, search, rate, color, options, weights, weight_count, max_output_bytes, &trial, &n, &st, &rr, &q, mp4, mode, peak_bps, cpb_bytes, caps);
    if (rc == -4)continue;
    if (rc)goto done;
    ls.successful_mask |= 1u << p;
    if (have_base)for (k = 0; k < 3; k++)if (q.sse[k] > baseq.sse[k])admissible = 0;
    if (admissible && (!best || q.sse[0] + q.sse[1] + q.sse[2] < bq.sse[0] + bq.sse[1] + bq.sse[2] ||
                       (q.sse[0] + q.sse[1] + q.sse[2] == bq.sse[0] + bq.sse[1] + bq.sse[2] && n < best_n))) {
      free(best);
      best = trial;
      trial = NULL;
      best_n = n;
      bst = st;
      brs = rr;
      bq = q;
      ls.selected_policy = p;
    }
    free(trial);
    trial = NULL;
  }
  if (!best) {
    rc = -4;
    goto done;
  }
publish:
  *out = best;
  *bytes = best_n;
  best = NULL;
  if (stats) * stats = bst;
  if (rs) * rs = brs;
  if (quality) * quality = bq;
  if (lookahead) * lookahead = ls;
  rc = 0;
done:
  free(trial);
  free(best);
  free(sizes);
  free(caps);
  return rc;
}

/* v1572: measured finite-clip, closed-loop QP portfolio. This is NOT HRD.
 * Every candidate is an ordinary native HEVC bitstream; reordering,
 * reference reconstruction, weights, filters and chroma offsets are retained.
 * All constraints apply to actual serialized bytes, not estimates. */
typedef struct {
  size_t max_output_bytes, max_au_bytes; /* required output cap; optional AU cap in Annex B bytes */
  unsigned min_qp, max_qp, trial_limit; /* inclusive QP bounds; 0 trials = 32, otherwise 3..256 (mode 10: 8..256) */
  const uint8_t *importance; /* optional display-order weights 1..255 */
  size_t importance_count;
} cats_hevc_measured_config_v1572;
typedef struct {
  unsigned trials, feasible_trials, variable_qp, selected_mode;
  size_t peak_annexb_au_bytes, initial_bytes;
  uint64_t weighted_sse, initial_weighted_sse;
  unsigned initial_feasible;
} cats_hevc_measured_stats_v1572;
/* Exact complete-file bytes for a rational constant frame rate. */
static inline int cats_hevc_measured_bitrate_bytes_v1572(uint32_t bps, unsigned fps_num, unsigned fps_den, size_t frames, size_t *bytes)
{
  cats_hevc_config c;
  cats_hevc_rate_config r;
  uint64_t total, step, rem, den;
  if (!bytes || !fps_num || !fps_den || !frames)return 0;
  memset(&c, 0, sizeof(c));
  memset(&r, 0, sizeof(r));
  c.fps_num = fps_num;
  c.fps_den = fps_den;
  r.target_bps = bps;
  r.max_qp = 51;
  if (!cats_hevc__rate_budget(&c, &r, frames, &total, &step, &rem, &den) || !total || total > SIZE_MAX)return 0;
  *bytes = (size_t)total;
  return 1;
}
typedef struct {
  const void *yuv;
  size_t samples, frames;
  const cats_hevc_config *cfg;
  unsigned format, depth, gop, search, mp4, mode, limit;
  const cats_hevc_color_config *color;
  const cats_hevc_weight_frame_v1535 *weights;
  size_t weight_count;
  const cats_hevc_measured_config_v1572 *control;
  cats_hevc_qp_options_v1502 opts;
  cats_hevc_frame_qp_v1502 *plan,*best_plan;
  cats_hevc_frame_measure_v1572 *trace,*best_trace;
  uint8_t *best;
  size_t best_bytes;
  cats_hevc_stats best_stats;
  cats_hevc_quality_stats_v1502 best_quality;
  cats_hevc_measured_stats_v1572 report;
} cats_hevc__measured_search_v1572;
static inline uint64_t cats_hevc__measured_error_v1572(const cats_hevc__measured_search_v1572 *s, const cats_hevc_frame_measure_v1572 *m, size_t i)
{
  return (m[i].sse[0] + m[i].sse[1] + m[i].sse[2]) * (s->control->importance ? s->control->importance[i] : 1u);
}
/* 1 fitting candidate, 0 infeasible, negative invalid/allocation error.
 * The first measured candidate is retained as a diagnostic even if it misses
 * the output cap. A level overflow is treated as an infeasible candidate. */
static inline int cats_hevc__measured_try_v1572(cats_hevc__measured_search_v1572 *s)
{
  uint8_t *data = NULL;
  size_t n = 0, i, peak = 0;
  uint64_t error = 0, sum[3] = {0, 0, 0};
  unsigned k, fit;
  cats_hevc_stats st;
  cats_hevc_quality_stats_v1502 quality;
  int rc;
  if (s->report.trials >= s->limit)return 0;
  ++s->report.trials;
  rc = s->mp4 ? cats_hevc__encode_mp4_rate_color_v1572(s->yuv, s->samples, s->frames, s->cfg, &data, &n, &st, s->depth, s->gop, s->search, NULL, NULL, s->format, s->color, &s->opts, &quality, s->weights, s->weight_count, s->mode, NULL, s->trace) :
       cats_hevc__encode_annexb_color_once_v1572(s->yuv, s->samples, s->frames, s->cfg, &data, &n, &st, s->depth, s->gop, s->search, NULL, NULL, NULL, s->format, s->color, &s->opts, &quality, s->weights, s->weight_count, s->mode, NULL, NULL, s->trace);
  if (rc) {
    free(data);
    return rc == -3 || rc == -4 ? 0 : rc;
  }
  for (i = 0; i < s->frames; i++) {
    if (s->trace[i].annexb_au_bytes > peak)peak = s->trace[i].annexb_au_bytes;
    error += cats_hevc__measured_error_v1572(s, s->trace, i);
    for (k = 0; k < 3; k++)sum[k] += s->trace[i].sse[k];
  }
  /* Verify display-order per-picture accounting against full-clip quality. */
  for (k = 0; k < 3; k++)if (sum[k] != quality.sse[k]) {
      free(data);
      return -2;
    }
  fit = n <= s->control->max_output_bytes && (!s->control->max_au_bytes || peak <= s->control->max_au_bytes);
  if (s->report.trials == 1) {
    s->report.initial_bytes = n;
    s->report.initial_weighted_sse = error;
    s->report.initial_feasible = fit;
  }
  if (fit) {
    ++s->report.feasible_trials;
    if (!s->best || error < s->report.weighted_sse || (error == s->report.weighted_sse && n < s->best_bytes)) {
      free(s->best);
      s->best = data;
      data = NULL;
      s->best_bytes = n;
      s->best_stats = st;
      s->best_quality = quality;
      s->report.weighted_sse = error;
      s->report.peak_annexb_au_bytes = peak;
      s->report.selected_mode = s->mode;
      memcpy(s->best_plan, s->plan, s->frames * sizeof(*s->plan));
      memcpy(s->best_trace, s->trace, s->frames * sizeof(*s->trace));
    }
  }
  free(data);
  return (int)fit;
}
static inline void cats_hevc__measured_uniform_v1572(cats_hevc__measured_search_v1572 *s, unsigned qp)
{
  size_t i;
  for (i = 0; i < s->frames; i++)s->plan[i].qp = qp;
}
/* Full clip cap includes MP4 headers/sample tables when mp4=1. max_au
 * independently caps Annex B AU bytes in both containers. options->schedule
 * can seed QP and supplies chroma deltas, which are held fixed in all trials.
 * Optional selected_plan/selected_measure each have 'frames' entries.
 * On failure *out=NULL,*bytes=0; all other caller outputs are untouched.
 * Mode 10 additionally compares sequence-wide RExt entropy modes 3/5/6/7
 * (8/9 also for all-intra), within the same complete-encode trial budget.
 * Bounded heuristic, not an exhaustive feasibility proof or HRD signal. */
static inline int cats_hevc_encode_measured_v1572(const void *yuv, size_t samples, size_t frames, const cats_hevc_config *cfg,
    unsigned format, unsigned depth, unsigned gop, unsigned search, const cats_hevc_color_config *color, const cats_hevc_qp_options_v1502 *options,
    const cats_hevc_weight_frame_v1535 *weights, size_t weight_count, const cats_hevc_measured_config_v1572 *control, unsigned mp4, unsigned mode,
    uint8_t **out, size_t *bytes, cats_hevc_stats *stats, cats_hevc_quality_stats_v1502 *quality, cats_hevc_measured_stats_v1572 *measured,
    cats_hevc_frame_qp_v1502 *selected_plan, cats_hevc_frame_measure_v1572 *selected_measure)
{
  cats_hevc__measured_search_v1572 s;
  size_t i, fs;
  unsigned lo, hi, initial, uniform = 1, step, pass, total_limit, seen_q[52] = {0};
  int rc;
  uint8_t *visited = NULL;
  unsigned large_cu = mode & 4294967280u;
  mode &= ~4294967280u;
  if (out) * out = NULL;
  if (bytes) * bytes = 0;
  if (!out || !bytes || !cfg || !control || !yuv || !frames || !gop || mp4 > 1 || mode > 10 || ((mode == 8 || mode == 9) && gop != 1) || cfg->lossless || cfg->qp > 51 ||
      !cfg->fps_num || !cfg->fps_den || (uint64_t)cfg->fps_num > (uint64_t)cfg->fps_den * 240u ||
      (depth != 8 && depth != 10 && depth != 12) || !cats_hevc_search_valid(search) || !cats_hevc_color_valid(color, format) ||
      !control->max_output_bytes || control->min_qp > control->max_qp || control->max_qp > 51 ||
      (control->trial_limit && (control->trial_limit < (mode == 10 ? 8u : 3u) || control->trial_limit > 256)) ||
      (control->importance ? control->importance_count != frames : control->importance_count != 0) ||
      !cats_hevc__qp_options_valid_v1502(options, frames, format, 0, 0) ||
      !(fs = cats_hevc_format_frame_samples(cfg->width, cfg->height, format)) || frames > UINT32_MAX || frames > SIZE_MAX / fs || samples != frames * fs ||
      frames > SIZE_MAX / sizeof(cats_hevc_frame_qp_v1502) || frames > SIZE_MAX / sizeof(cats_hevc_frame_measure_v1572) ||
      samples > UINT64_MAX / ((UINT64_C(1) << depth) -1) / ((UINT64_C(1) << depth) -1) / (control->importance ? 255u : 1u))return -1;
  if (control->importance)for (i = 0; i < frames; i++)if (!control->importance[i])return -1;
  memset(&s, 0, sizeof(s));
  s.yuv = yuv;
  s.samples = samples;
  s.frames = frames;
  s.cfg = cfg;
  s.format = format;
  s.depth = depth;
  s.gop = gop;
  s.search = search;
  s.mp4 = mp4;
  s.mode = (mode == 10 ? 3u : mode) | large_cu;
  s.color = color;
  s.weights = weights;
  s.weight_count = weight_count;
  s.control = control;
  total_limit = control->trial_limit ? control->trial_limit : 32u;
  s.limit = total_limit;
  /* Reserve a trial for each additional legal entropy mode, even if the
   * initial uniform-QP proposal misses the cap. */
  if (mode == 10)s.limit -= gop == 1 ? 5u : 3u;
  if (options)s.opts = *options;
  s.plan = (cats_hevc_frame_qp_v1502*)malloc(frames * sizeof(*s.plan));
  s.best_plan = (cats_hevc_frame_qp_v1502*)malloc(frames * sizeof(*s.plan));
  s.trace = (cats_hevc_frame_measure_v1572*)malloc(frames * sizeof(*s.trace));
  s.best_trace = (cats_hevc_frame_measure_v1572*)malloc(frames * sizeof(*s.trace));
  visited = (uint8_t*)malloc(frames);
  if (!s.plan || !s.best_plan || !s.trace || !s.best_trace || !visited) {
    rc = -2;
    goto done;
  }
  lo = control->min_qp;
  hi = control->max_qp;
  initial = cfg->qp < lo ? lo : cfg->qp > hi ? hi : cfg->qp;
  for (i = 0; i < frames; i++) {
    unsigned q = options && options->schedule ? options->schedule[i].qp : initial;
    s.plan[i].qp = q < lo ? lo : q > hi ? hi : q;
    s.plan[i].cb_delta = options && options->schedule ? options->schedule[i].cb_delta : 0;
    s.plan[i].cr_delta = options && options->schedule ? options->schedule[i].cr_delta : 0;
    if (s.plan[i].qp != s.plan[0].qp)uniform = 0;
  }
  s.opts.schedule = s.plan;
  s.opts.schedule_count = frames;
  rc = cats_hevc__measured_try_v1572(&s);
  if (rc < 0)goto done;
  if (uniform)seen_q[s.plan[0].qp] = rc ? 2u : 1u;
  /* Always attempt both configured endpoints (unless already measured). */
  if (!seen_q[control->max_qp]) {
    cats_hevc__measured_uniform_v1572(&s, control->max_qp);
    rc = cats_hevc__measured_try_v1572(&s);
    if (rc < 0)goto done;
    seen_q[control->max_qp] = rc ? 2u : 1u;
  }
  if (!seen_q[lo]) {
    cats_hevc__measured_uniform_v1572(&s, lo);
    rc = cats_hevc__measured_try_v1572(&s);
    if (rc < 0)goto done;
    seen_q[lo] = rc ? 2u : 1u;
  }
  /* Uniform search is a proposal only: HEVC size is not strictly monotonic.
   * Use previously measured endpoints/seed rather than stopping on a duplicate. */
  for (hi = lo; hi <= control->max_qp && seen_q[hi] != 2u; hi++) {}
  if (hi <= control->max_qp) {
    for (i = lo; i < hi; i++)if (seen_q[i] == 1u)lo = (unsigned)i;
    for (pass = 0; pass < 6 && hi > lo + 1 && s.report.trials < s.limit; pass++) {
      unsigned q = lo + (hi - lo) / 2;
      cats_hevc__measured_uniform_v1572(&s, q);
      rc = cats_hevc__measured_try_v1572(&s);
      if (rc < 0)goto done;
      seen_q[q] = rc ? 2u : 1u;
      if (rc)hi = q;
      else lo = q;
    }
  }
  if (!s.best) { /* nonmonotonic fallback: sample remaining uniform QPs */
    for (i = control->max_qp + 1u; i > control->min_qp && s.report.trials < s.limit; i--) {
      unsigned q = (unsigned)i - 1u;
      if (seen_q[q])continue;
      cats_hevc__measured_uniform_v1572(&s, q);
      rc = cats_hevc__measured_try_v1572(&s);
      if (rc < 0)goto done;
      if (s.best)break;
    }
  }
  s.limit = total_limit;
  if (mode == 10) {
    static const unsigned modes[5] = {5, 6, 7, 8, 9};
    unsigned nm = gop == 1 ? 5u : 3u;
    for (pass = 0; pass < nm && s.report.trials < s.limit; pass++) {
      if (s.best)memcpy(s.plan, s.best_plan, frames * sizeof(*s.plan));
      else cats_hevc__measured_uniform_v1572(&s, control->max_qp);
      s.mode = modes[pass] | large_cu;
      rc = cats_hevc__measured_try_v1572(&s);
      if (rc < 0)goto done;
    }
  }
  if (!s.best) {
    rc = -4;
    goto done;
  }
  s.mode = s.report.selected_mode;
  /* Prioritize high weighted error pictures. Try lowering their QP, then
   * exchange bits with a low-error picture if the direct move cannot fit.
   * Re-encode the ENTIRE clip for every move, including reference effects. */
  for (pass = 0; pass < 5 && s.report.trials < s.limit; pass++) {
    uint64_t before_pass = s.report.weighted_sse;
    size_t before_bytes = s.best_bytes;
    step = pass ? 1u : 3u;
    memset(visited, 0, frames);
    for (i = 0; i < frames && s.report.trials < s.limit; i++) {
      size_t j, focus = frames, donor = frames, prior_bytes = s.best_bytes;
      uint64_t high = 0, low = UINT64_MAX, prior_error = s.report.weighted_sse;
      for (j = 0; j < frames; j++)if (!visited[j] && s.best_plan[j].qp > control->min_qp) {
          uint64_t e = cats_hevc__measured_error_v1572(&s, s.best_trace, j);
          if (focus == frames || e > high) {
            focus = j;
            high = e;
          }
        }
      if (focus == frames)break;
      visited[focus] = 1;
      memcpy(s.plan, s.best_plan, frames * sizeof(*s.plan));
      s.plan[focus].qp = s.plan[focus].qp - control->min_qp > step ? s.plan[focus].qp - step : control->min_qp;
      rc = cats_hevc__measured_try_v1572(&s);
      if (rc < 0)goto done;
      if (s.report.weighted_sse != prior_error || s.best_bytes != prior_bytes || s.report.trials >= s.limit)continue;
      for (j = 0; j < frames; j++)if (j != focus && s.best_plan[j].qp < control->max_qp) {
          uint64_t e = cats_hevc__measured_error_v1572(&s, s.best_trace, j) / (s.best_trace[j].annexb_au_bytes ? s.best_trace[j].annexb_au_bytes : 1u);
          if (donor == frames || e < low || (e == low && s.best_trace[j].annexb_au_bytes > s.best_trace[donor].annexb_au_bytes)) {
            donor = j;
            low = e;
          }
        }
      if (donor == frames)continue;
      s.plan[donor].qp = control->max_qp - s.plan[donor].qp > step ? s.plan[donor].qp + step : control->max_qp;
      rc = cats_hevc__measured_try_v1572(&s);
      if (rc < 0)goto done;
    }
    if (pass && before_pass == s.report.weighted_sse && before_bytes == s.best_bytes)break;
  }
  if (mode == 10) {
    static const unsigned modes[6] = {3, 5, 6, 7, 8, 9};
    unsigned nm = gop == 1 ? 6u : 4u;
    for (pass = 0; pass < nm && s.report.trials < s.limit; pass++) {
      if ((modes[pass] | large_cu) == s.report.selected_mode)continue;
      memcpy(s.plan, s.best_plan, frames * sizeof(*s.plan));
      s.mode = modes[pass] | large_cu;
      rc = cats_hevc__measured_try_v1572(&s);
      if (rc < 0)goto done;
    }
  }
  for (i = 1; i < frames; i++)if (s.best_plan[i].qp != s.best_plan[0].qp)s.report.variable_qp = 1;
  *out = s.best;
  *bytes = s.best_bytes;
  s.best = NULL;
  if (stats) * stats = s.best_stats;
  if (quality) * quality = s.best_quality;
  if (measured) * measured = s.report;
  if (selected_plan)memcpy(selected_plan, s.best_plan, frames * sizeof(*s.best_plan));
  if (selected_measure)memcpy(selected_measure, s.best_trace, frames * sizeof(*s.best_trace));
  rc = 0;
done:
  free(s.best);
  free(s.plan);
  free(s.best_plan);
  free(s.trace);
  free(s.best_trace);
  free(visited);
  return rc;
}

/* v1643: bounded closed-GOP native Annex B encoder (MPL-2.0).
 * Independent IDR groups retain the full native I/P/B coding tools within
 * each group. No references cross group boundaries. This is not NAL HRD. */
#define CATS_HEVC_STREAM_MAX_GOP_V1643 64u
#define CATS_HEVC_STREAM_MAX_INPUT_V1643 (256u*1024u*1024u)
typedef struct {
  unsigned max_qp, qp_step; /* inclusive limit; 1..51 step, last trial is max_qp */
  uint32_t target_bps; /* 0 disables rational GOP byte clock */
  size_t max_group_bytes, max_au_bytes, credit_bytes; /* 0 disables each */
} cats_hevc_stream_control_v1643;
typedef struct {
  cats_hevc_config codec;
  unsigned format, depth, gop, search, mode; /* mode: existing native RExt/CU flags */
  unsigned color_present;
  cats_hevc_color_config color;
  cats_hevc_stream_control_v1643 control;
} cats_hevc_stream_config_v1643;
/* v1780: GOP-local chroma QP offsets, independent Cb/Cr. */
typedef struct {
  int cb, cr;
} cats_hevc_chroma_delta_v1780;
#define CATS_HEVC_CHROMA_CANDIDATES_V1780 11u
#define CATS_HEVC_CHROMA_MASK_V1780 1023u
typedef struct {
  cats_hevc_stream_config_v1643 config;
  uint8_t *input;
  size_t frame_samples, frame_bytes, pending;
  uint64_t frames, groups, bytes, rate_granted, fraction, credit;
  unsigned finished;
  unsigned adaptive_min_qp, adaptive_trial_limit, adaptive_use_budget; /* v1724; zero limit disables */
  unsigned avoid_mono12_pcm_v1764; /* opt-in old-decoder compatible exact coding */
  int chroma_cb_v1780, chroma_cr_v1780;
  unsigned chroma_mask_v1780, chroma_pattern_v1780;
  cats_hevc_chroma_delta_v1780 chroma_delta_v1780[CATS_HEVC_STREAM_MAX_GOP_V1643];
} cats_hevc_stream_v1643;
typedef struct {
  uint64_t first_frame, total_frames, group_index, total_bytes, rate_granted, credit;
  size_t frames, bytes, peak_au_bytes;
  uint64_t byte_cap; /* UINT64_MAX means unlimited */
  unsigned trials, qp, final_packet;
  cats_hevc_stats coding;
  cats_hevc_quality_stats_v1502 quality;
  cats_hevc_frame_measure_v1572 measure[CATS_HEVC_STREAM_MAX_GOP_V1643];
  size_t adaptive_baseline_bytes;
  uint64_t adaptive_baseline_sse, adaptive_byte_cap;
  unsigned adaptive_trials, adaptive_accepted;
  /* At selected uniform luma QP, BEFORE optional v1724 refinement.
   * bit 0 is baseline, bits 1..10 correspond to candidate offsets. */
  int chroma_cb_v1780, chroma_cr_v1780;
  unsigned chroma_selected_v1780, chroma_evaluated_v1780, chroma_eligible_v1780, chroma_failed_v1780;
  size_t chroma_bytes_v1780[CATS_HEVC_CHROMA_CANDIDATES_V1780];
  uint64_t chroma_sse_v1780[CATS_HEVC_CHROMA_CANDIDATES_V1780];
} cats_hevc_stream_packet_v1643;
static inline int cats_hevc__stream_control_valid_v1643(const cats_hevc_config *c, const cats_hevc_stream_control_v1643 *r)
{
  return r && r->max_qp >= c->qp && r->max_qp <= 51 && r->qp_step >= 1 && r->qp_step <= 51 &&
         (!c->lossless || r->max_qp == c->qp) && (!r->credit_bytes || r->target_bps);
}
/* Init only a fresh/destroyed object; output state unchanged on failure.
 * Heap storage is owned by state; do not shallow-copy it. Destroy after use. */
static inline int cats_hevc_stream_init_v1643(cats_hevc_stream_v1643 *s, const cats_hevc_stream_config_v1643 *c)
{
  cats_hevc_stream_v1643 t;
  size_t fs, b;
  if (!s || !c || !c->gop || c->gop > CATS_HEVC_STREAM_MAX_GOP_V1643 || c->codec.qp > 51 || c->codec.lossless > 1 ||
      !c->codec.fps_num || !c->codec.fps_den || c->codec.fps_den > 1000000u || c->codec.fps_num > 240000000u ||
      (uint64_t)c->codec.fps_num > (uint64_t)c->codec.fps_den * 240u ||
      (c->depth != 8 && c->depth != 10 && c->depth != 12) || !cats_hevc_search_valid(c->search) ||
      ((c->search & CATS_HEVC_SEARCH_LOW_DELAY_B) && c->gop < 3) ||
      (c->mode & 15u) > 9u || ((c->mode & 15u) >= 8u && c->codec.lossless) ||
      ((c->mode & CATS_HEVC_MODE_LOSSLESS_RECT_V1596) && !c->codec.lossless) ||
      c->color_present > 1 || !cats_hevc_color_valid(c->color_present ? &c->color : NULL, c->format) ||
      !cats_hevc__stream_control_valid_v1643(&c->codec, &c->control))return -1;
  fs = cats_hevc_format_frame_samples(c->codec.width, c->codec.height, c->format);
  if (!fs || fs > SIZE_MAX / (c->depth == 8 ? 1u : 2u))return -1;
  b = fs * (c->depth == 8 ? 1u : 2u);
  if (b > CATS_HEVC_STREAM_MAX_INPUT_V1643 / c->gop)return -1;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.frame_samples = fs;
  t.frame_bytes = b;
  t.input = (uint8_t*)malloc(b * c->gop);
  if (!t.input)return -2;
  *s = t;
  return 0;
}
static inline void cats_hevc_stream_destroy_v1643(cats_hevc_stream_v1643 *s)
{
  if (s) {
    free(s->input);
    memset(s, 0, sizeof(*s));
  }
}
/* New policy applies to the next emitted group, including buffered frames.
 * When switching between rate-controlled and unlimited, reset credit and
 * fractional clock. Changing a nonzero rate keeps the fractional remainder. */
static inline int cats_hevc_stream_set_control_v1643(cats_hevc_stream_v1643 *s, const cats_hevc_stream_control_v1643 *c)
{
  if (!s || !s->input || s->finished || !cats_hevc__stream_control_valid_v1643(&s->config.codec, c))return -1;
  if (!c->target_bps || !s->config.control.target_bps) {
    s->fraction = 0;
    s->credit = 0;
  }
  if (s->credit > c->credit_bytes)s->credit = c->credit_bytes;
  s->config.control = *c;
  return 0;
}
/* v1780: set the requested PPS offsets and optional display-order GOP
 * pattern (exactly gop entries, copied; short groups use its prefix).
 * Changes apply to all pending pictures of the next emitted group. A scene
 * cut starts a fresh pattern. 0 mask disables measured selection. Bit i of
 * mask enables candidate i+1 from the table below. Offsets, deltas and their
 * sums must each be in [-12,12]. Nonzero controls require lossy color input.
 * No new allocation; failed calls preserve state. Recompile state users. */
static inline int cats_hevc__chroma_pair_valid_v1780(int cb, int cr,
    const cats_hevc_chroma_delta_v1780 *pattern, size_t count)
{
  size_t i;
  if (cb < -12 || cb > 12 || cr < -12 || cr > 12)return 0;
  if (!pattern)return !count;
  for (i = 0; i < count; i++) {
    int a = pattern[i].cb, b = pattern[i].cr;
    if (a < -12 || a > 12 || b < -12 || b > 12 || cb + a < -12 || cb + a > 12 || cr + b < -12 || cr + b > 12) return 0;
  }
  return 1;
}
static inline int cats_hevc_stream_set_chroma_v1780(cats_hevc_stream_v1643 *s,
    int cb, int cr, const cats_hevc_chroma_delta_v1780 *pattern, size_t count, unsigned mask)
{
  cats_hevc_chroma_delta_v1780 copy[CATS_HEVC_STREAM_MAX_GOP_V1643];
  if (!s || !s->input || s->finished || mask > CATS_HEVC_CHROMA_MASK_V1780 ||
      (pattern ? count != s->config.gop : count != 0) ||
      ((cb || cr || pattern || mask) && (s->config.codec.lossless || s->config.format == CATS_HEVC_400)) ||
      !cats_hevc__chroma_pair_valid_v1780(cb, cr, pattern, count))return -1;
  memset(copy, 0, sizeof(copy));
  if (pattern)memcpy(copy, pattern, count * sizeof(*pattern));
  s->chroma_cb_v1780 = cb;
  s->chroma_cr_v1780 = cr;
  s->chroma_pattern_v1780 = pattern != NULL;
  s->chroma_mask_v1780 = mask;
  memcpy(s->chroma_delta_v1780, copy, sizeof(copy));
  return 0;
}
/* Relative to the requested PPS offsets; baseline is index 0. */
static inline int cats_hevc_chroma_candidate_v1780(unsigned index, int *cb, int *cr)
{
  static const int pairs[11][2] = {{0, 0}, {-3, -3}, {3, 3}, {-6, -6}, {6, 6}, {-3, 3}, {3, -3}, {-3, 0}, {0, -3}, {3, 0}, {0, 3}};
  if (index >= CATS_HEVC_CHROMA_CANDIDATES_V1780 || !cb || !cr)return -1;
  *cb = pairs[index][0];
  *cr = pairs[index][1];
  return 0;
}
static inline void cats_hevc__chroma_options_v1780(const cats_hevc_stream_v1643 *s, size_t count, unsigned q,
    int cb, int cr, cats_hevc_frame_qp_v1502 *plan, cats_hevc_qp_options_v1502 *o)
{
  size_t i;
  memset(o, 0, sizeof(*o));
  o->cb_offset = cb;
  o->cr_offset = cr;
  o->legacy_decoder_compat = s->avoid_mono12_pcm_v1764;
  if (q != s->config.codec.qp || s->chroma_pattern_v1780) {
    for (i = 0; i < count; i++) {
      plan[i].qp = q;
      plan[i].cb_delta = s->chroma_delta_v1780[i].cb;
      plan[i].cr_delta = s->chroma_delta_v1780[i].cr;
    }
    o->schedule = plan;
    o->schedule_count = count;
  }
}
/* v1724: bounded, actual-bitstream GOP QP allocation. The uniform-QP
 * hard-cap result remains a feasible fallback. Conservative policy never
 * exceeds baseline bytes; budget policy may use the actual finite cap.
 * Neither policy increases aggregate visible SSE. All QPs are 0..51.
 * trial_limit=0,min_qp=0,use_budget=0 disables; applies to pending GOP.
 * This is not a perceptual metric, HRD, or exhaustive optimization. */
static inline int cats_hevc_stream_set_adaptive_v1724(cats_hevc_stream_v1643 *s,
    unsigned min_qp, unsigned trial_limit, unsigned use_budget)
{
  if (!s || !s->input || s->finished || trial_limit > 64u || use_budget > 1u ||
      (!trial_limit && (min_qp || use_budget)) || (trial_limit && (s->config.codec.lossless || min_qp > s->config.codec.qp)))return -1;
  s->adaptive_min_qp = min_qp;
  s->adaptive_trial_limit = trial_limit;
  s->adaptive_use_budget = use_budget;
  return 0;
}
static inline uint64_t cats_hevc__gop_sse_v1724(const cats_hevc_quality_stats_v1502 *q)
{
  return q->sse[0] + q->sse[1] + q->sse[2];
}
/* Compare actual same-QP encodes. Require non-increasing visible SSE and
 * elementary bytes, plus both hard caps. Minimize SSE then bytes; ties keep
 * earlier candidate. A cap-exceeding baseline may be rescued by a legal
 * alternative. Baseline encoder errors still return to the QP loop.
 * Optional trial failures do not invalidate a known-good baseline. */
static inline void cats_hevc__chroma_select_v1780(const cats_hevc_stream_v1643 *s, size_t count, unsigned q, uint64_t cap,
    cats_hevc_stream_packet_v1643 *m, uint8_t **data, size_t *n)
{
  unsigned j;
  size_t base_n = *n;
  uint64_t base_e = cats_hevc__gop_sse_v1724(&m->quality), best_e = base_e;
  int have = (uint64_t) * n <= cap && (!s->config.control.max_au_bytes || m->peak_au_bytes <= s->config.control.max_au_bytes);
  m->chroma_cb_v1780 = s->chroma_cb_v1780;
  m->chroma_cr_v1780 = s->chroma_cr_v1780;
  m->chroma_selected_v1780 = m->chroma_failed_v1780 = 0;
  m->chroma_evaluated_v1780 = 1;
  m->chroma_eligible_v1780 = have ? 1u : 0u;
  memset(m->chroma_bytes_v1780, 0, sizeof(m->chroma_bytes_v1780));
  memset(m->chroma_sse_v1780, 0, sizeof(m->chroma_sse_v1780));
  m->chroma_bytes_v1780[0] = base_n;
  m->chroma_sse_v1780[0] = base_e;
  for (j = 1; j < CATS_HEVC_CHROMA_CANDIDATES_V1780; j++)if (s->chroma_mask_v1780 & (1u << (j - 1))) {
      cats_hevc_stream_packet_v1643 t;
      cats_hevc_frame_qp_v1502 plan[CATS_HEVC_STREAM_MAX_GOP_V1643];
      cats_hevc_qp_options_v1502 o;
      int cb = 0, cr = 0, rc;
      uint8_t *p = NULL;
      size_t z = 0, i, peak = 0;
      uint64_t e;
      (void)cats_hevc_chroma_candidate_v1780(j, &cb, &cr);
      cb += s->chroma_cb_v1780;
      cr += s->chroma_cr_v1780;
      if (!cats_hevc__chroma_pair_valid_v1780(cb, cr, s->chroma_pattern_v1780 ? s->chroma_delta_v1780 : NULL, s->chroma_pattern_v1780 ? count : 0))continue;
      memset(&t, 0, sizeof(t));
      cats_hevc__chroma_options_v1780(s, count, q, cb, cr, plan, &o);
      rc = cats_hevc__encode_annexb_color_once_v1572(s->input, count * s->frame_samples, count, &s->config.codec, &p, &z, &t.coding,
           s->config.depth, s->config.gop, s->config.search, NULL, NULL, NULL, s->config.format,
           s->config.color_present ? &s->config.color : NULL, &o, &t.quality, NULL, 0, s->config.mode, NULL, NULL, t.measure);
      if (rc) {
        free(p);
        m->chroma_failed_v1780 |= 1u << j;
        continue;
      }
      for (i = 0; i < count; i++)if (t.measure[i].annexb_au_bytes > peak)peak = t.measure[i].annexb_au_bytes;
      e = cats_hevc__gop_sse_v1724(&t.quality);
      m->chroma_evaluated_v1780 |= 1u << j;
      m->chroma_bytes_v1780[j] = z;
      m->chroma_sse_v1780[j] = e;
      if (z <= base_n && e <= base_e && (uint64_t)z <= cap && (!s->config.control.max_au_bytes || peak <= s->config.control.max_au_bytes)) {
        m->chroma_eligible_v1780 |= 1u << j;
        if (!have || e < best_e || (e == best_e && z < *n)) {
          free(*data);
          *data = p;
          p = NULL;
          *n = z;
          best_e = e;
          have = 1;
          m->coding = t.coding;
          m->quality = t.quality;
          m->peak_au_bytes = peak;
          memcpy(m->measure, t.measure, count * sizeof(t.measure[0]));
          m->chroma_cb_v1780 = cb;
          m->chroma_cr_v1780 = cr;
          m->chroma_selected_v1780 = j;
        }
      }
      free(p);
    }
}
static inline uint64_t cats_hevc__picture_sse_v1724(const cats_hevc_frame_measure_v1572 *m)
{
  return m->sse[0] + m->sse[1] + m->sse[2];
}
/* Return 1 if candidate adopted, 0 if not, or negative fatal error. The
 * caller owns the baseline until a successful replacement is committed. */
static inline int cats_hevc__adaptive_try_v1724(const cats_hevc_stream_v1643 *s, size_t count,
    const cats_hevc_frame_qp_v1502 *plan, cats_hevc_stream_packet_v1643 *m, uint8_t **data, size_t *n)
{
  cats_hevc_stream_packet_v1643 t;
  cats_hevc_qp_options_v1502 o = {m->chroma_cb_v1780, m->chroma_cr_v1780, plan, count, s->avoid_mono12_pcm_v1764};
  uint8_t *p = NULL;
  size_t z = 0, i, peak = 0;
  uint64_t error, previous;
  int rc;
  memset(&t, 0, sizeof(t));
  ++m->adaptive_trials;
  rc = cats_hevc__encode_annexb_color_once_v1572(s->input, count * s->frame_samples, count, &s->config.codec, &p, &z, &t.coding,
       s->config.depth, s->config.gop, s->config.search, NULL, NULL, NULL, s->config.format,
       s->config.color_present ? &s->config.color : NULL, &o, &t.quality, NULL, 0, s->config.mode, NULL, NULL, t.measure);
  if (rc) {
    free(p);
    return rc == -3 || rc == -4 ? 0 : rc;
  }
  for (i = 0; i < count; i++)if (t.measure[i].annexb_au_bytes > peak)peak = t.measure[i].annexb_au_bytes;
  error = cats_hevc__gop_sse_v1724(&t.quality);
  previous = cats_hevc__gop_sse_v1724(&m->quality);
  if ((uint64_t)z <= m->adaptive_byte_cap && (!s->config.control.max_au_bytes || peak <= s->config.control.max_au_bytes) &&
      (error < previous || (error == previous && z < *n))) {
    free(*data);
    *data = p;
    *n = z;
    m->coding = t.coding;
    m->quality = t.quality;
    m->peak_au_bytes = peak;
    memcpy(m->measure, t.measure, count * sizeof(t.measure[0]));
    ++m->adaptive_accepted;
    return 1;
  }
  free(p);
  return 0;
}
static inline int cats_hevc__adaptive_refine_v1724(const cats_hevc_stream_v1643 *s, size_t count,
    cats_hevc_stream_packet_v1643 *m, uint8_t **data, size_t *n, uint64_t cap)
{
  cats_hevc_frame_qp_v1502 plan[CATS_HEVC_STREAM_MAX_GOP_V1643];
  unsigned pass, step, lo = s->adaptive_min_qp, hi = s->config.control.max_qp;
  size_t i, j, focus, donor;
  uint64_t visited, high, low, e;
  int rc;
  m->adaptive_baseline_bytes = *n;
  m->adaptive_byte_cap = s->adaptive_use_budget && cap != UINT64_MAX ? cap : (uint64_t) * n;
  m->adaptive_baseline_sse = cats_hevc__gop_sse_v1724(&m->quality);
  /* Coarse then fine local search. Re-evaluate all pictures in each trial,
   * including reference-dependent reconstruction and B-picture coding. */
  for (pass = 0; pass < 3 && m->adaptive_trials < s->adaptive_trial_limit; pass++) {
    unsigned before = m->adaptive_accepted;
    step = pass ? 1u : 3u;
    visited = 0;
    while (m->adaptive_trials < s->adaptive_trial_limit) {
      focus = count;
      high = 0;
      for (i = 0; i < count; i++)if (!(visited & (UINT64_C(1) << i)) && m->measure[i].qp > lo) {
          e = cats_hevc__picture_sse_v1724(&m->measure[i]);
          if (e > high) {
            high = e;
            focus = i;
          }
        }
      if (focus == count)break;
      visited |= UINT64_C(1) << focus;
      for (i = 0; i < count; i++) {
        plan[i].qp = m->measure[i].qp;
        plan[i].cb_delta = s->chroma_delta_v1780[i].cb;
        plan[i].cr_delta = s->chroma_delta_v1780[i].cr;
      }
      plan[focus].qp -= plan[focus].qp - lo > step ? step : plan[focus].qp - lo;
      rc = cats_hevc__adaptive_try_v1724(s, count, plan, m, data, n);
      if (rc < 0)return rc;
      if (rc || m->adaptive_trials == s->adaptive_trial_limit)continue;
      /* Exchange bits with the least distorted eligible picture.
       * Try a larger donor step if the first exchange is insufficient. */
      donor = count;
      low = UINT64_MAX;
      for (j = 0; j < count; j++)if (j != focus && plan[j].qp < hi) {
          e = cats_hevc__picture_sse_v1724(&m->measure[j]) / (m->measure[j].annexb_au_bytes ? m->measure[j].annexb_au_bytes : 1u);
          if (donor == count || e < low || (e == low && m->measure[j].annexb_au_bytes > m->measure[donor].annexb_au_bytes)) {
            donor = j;
            low = e;
          }
        }
      if (donor == count)continue;
      for (j = 0; j < 2 && m->adaptive_trials < s->adaptive_trial_limit && plan[donor].qp < hi; j++) {
        plan[donor].qp += hi - plan[donor].qp > step ? step : hi - plan[donor].qp;
        rc = cats_hevc__adaptive_try_v1724(s, count, plan, m, data, n);
        if (rc < 0)return rc;
        if (rc)break;
      }
    }
    if (pass && before == m->adaptive_accepted)break;
  }
  return 0;
}
/* Rational byte grant for one group. No advance until encoding succeeds.
 * 64 frames and bounded fps_den ensure numerator fits in uint64_t. */
static inline void cats_hevc__stream_budget_v1643(const cats_hevc_stream_v1643 *s, size_t count, uint64_t *grant, uint64_t *fraction)
{
  uint64_t a = (uint64_t)s->config.control.target_bps * s->config.codec.fps_den * count + s->fraction;
  uint64_t d = (uint64_t)s->config.codec.fps_num * 8u;
  *grant = a / d;
  *fraction = a % d;
}
/* Push exactly one tightly packed host-endian frame or NULL,0,1 at EOF.
 * On success: *out is NULL for no output, otherwise malloc-owned Annex B
 * group (free by caller), and meta describes the emitted display-order group.
 * On failure: output pointer, metadata and logical state unchanged. Bytes
 * beyond pending input may have been used as scratch; pending frames intact.
 * Objects must be disjoint. A failed closing push can be retried after changing
 * the cap. No partial group output. A stream with no frames is rejected. */
static inline int cats_hevc_stream_push_v1643(cats_hevc_stream_v1643 *s, const void *frame, size_t samples, unsigned end,
    uint8_t **out, cats_hevc_stream_packet_v1643 *meta)
{
  cats_hevc_stream_packet_v1643 m;
  cats_hevc_config c;
  cats_hevc_frame_qp_v1502 plan[CATS_HEVC_STREAM_MAX_GOP_V1643];
  cats_hevc_qp_options_v1502 options = {0, 0, NULL, 0, 0};
  size_t count, i, n = 0;
  uint64_t grant = 0, frac = 0, cap = UINT64_MAX, credit = 0;
  unsigned q;
  int rc;
  uint8_t *data = NULL;
  if (!s || !s->input || s->finished || !out || !meta || end > 1 ||
      (frame ? samples != s->frame_samples : (!end || samples != 0)) || s->pending >= s->config.gop)return -1;
  if (frame && s->config.depth != 8) {
    const uint16_t *x = (const uint16_t*)frame;
    unsigned max = (1u << s->config.depth) -1u;
    for (i = 0; i < samples; i++)if (x[i] > max)return -1;
  }
  count = s->pending + (frame != NULL);
  memset(&m, 0, sizeof(m));
  m.first_frame = s->frames;
  m.total_frames = s->frames;
  m.group_index = s->groups;
  m.total_bytes = s->bytes;
  m.rate_granted = s->rate_granted;
  m.credit = s->credit;
  m.byte_cap = UINT64_MAX;
  m.final_packet = end;
  if (!count) {
    if (!s->frames)return -1;
    s->finished = 1;
    *out = NULL;
    *meta = m;
    return 0;
  }
  if (count > UINT64_MAX - s->frames || s->groups == UINT64_MAX)return -1;
  if (frame)memcpy(s->input + s->pending * s->frame_bytes, frame, s->frame_bytes);
  if (!end && count < s->config.gop) {
    s->pending = count;
    *out = NULL;
    *meta = m;
    return 0;
  }
  if (s->config.control.target_bps) {
    cats_hevc__stream_budget_v1643(s, count, &grant, &frac);
    if (grant > UINT64_MAX - s->rate_granted || grant > UINT64_MAX - s->credit)return -1;
    cap = grant + s->credit;
  }
  if (s->config.control.max_group_bytes && cap > s->config.control.max_group_bytes)cap = s->config.control.max_group_bytes;
  if (!cap)return -4;
  c = s->config.codec;
  q = c.qp;
  for (;;) {
    /* Keep base PPS QP fixed; subsequent trials use slice QP deltas.
     * Do not insert an unnecessary schedule in the legacy-QP path. */
    cats_hevc__chroma_options_v1780(s, count, q, s->chroma_cb_v1780, s->chroma_cr_v1780, plan, &options);
    ++m.trials;
    data = NULL;
    n = 0;
    m.peak_au_bytes = 0;
    rc = cats_hevc__encode_annexb_color_once_v1572(s->input, count * s->frame_samples, count, &c, &data, &n, &m.coding,
         s->config.depth, s->config.gop, s->config.search, NULL, NULL, NULL, s->config.format,
         s->config.color_present ? &s->config.color : NULL, (options.schedule || options.legacy_decoder_compat || options.cb_offset || options.cr_offset) ? &options : NULL, &m.quality, NULL, 0,
         s->config.mode, NULL, NULL, m.measure);
    if (!rc) {
      for (i = 0; i < count; i++)if (m.measure[i].annexb_au_bytes > m.peak_au_bytes)m.peak_au_bytes = m.measure[i].annexb_au_bytes;
      if (s->chroma_cb_v1780 || s->chroma_cr_v1780 || s->chroma_pattern_v1780 || s->chroma_mask_v1780)
        cats_hevc__chroma_select_v1780(s, count, q, cap, &m, &data, &n);
      if ((uint64_t)n <= cap && (!s->config.control.max_au_bytes || m.peak_au_bytes <= s->config.control.max_au_bytes))break;
      rc = -4;
    }
    free(data);
    data = NULL;
    if (rc != -3 && rc != -4)return rc;
    if (q == s->config.control.max_qp)return rc;
    q += s->config.control.qp_step;
    if (q > s->config.control.max_qp)q = s->config.control.max_qp;
  }
  if (s->adaptive_trial_limit) {
    rc = cats_hevc__adaptive_refine_v1724(s, count, &m, &data, &n, cap);
    if (rc) {
      free(data);
      return rc;
    }
  }
  if ((uint64_t)n > UINT64_MAX - s->bytes) {
    free(data);
    return -1;
  }
  if (s->config.control.target_bps) {
    credit = grant + s->credit - n;
    if (credit > s->config.control.credit_bytes)credit = s->config.control.credit_bytes;
  }
  m.frames = count;
  m.bytes = n;
  m.qp = q;
  m.byte_cap = cap;
  s->frames += count;
  s->groups++;
  s->bytes += n;
  s->pending = 0;
  s->rate_granted += grant;
  s->fraction = frac;
  s->credit = credit;
  s->finished = end;
  m.total_frames = s->frames;
  m.total_bytes = s->bytes;
  m.rate_granted = s->rate_granted;
  m.credit = s->credit;
  *out = data;
  *meta = m;
  return 0;
}


/* v1644: native closed-GOP HEVC -> fragmented ISO BMFF (MPL-2.0).
 * hev1 preserves in-band parameter sets, including PPS changes due to QP
 * retries and SPS temporal-layer changes in a short terminal GOP. The
 * initial configuration describes the first (full-size, unless final) GOP.
 * One track, one moof/mdat per GOP; no external encoder or muxer. */
typedef struct {
  cats_hevc_stream_v1643 encoder;
  size_t max_fragment_bytes; /* includes moof/mdat, excludes init; zero unlimited */
  size_t track_au_limit; /* immutable explicit initial AU bound, if any */
  unsigned level, tier; /* conservative track envelope for hvcC */
  uint32_t cts_bias; /* media clock offset removed by one edit */
  unsigned max_tid_envelope; /* v1764: immutable track temporal-layer bound */
  uint64_t total_bytes;
  uint8_t ptl[13];
  unsigned started;
} cats_hevc_fmp4_stream_v1644;
typedef struct {
  cats_hevc_stream_packet_v1643 hevc;
  size_t init_bytes, fragment_bytes, bytes;
  uint64_t total_bytes, decode_time;
} cats_hevc_fmp4_packet_v1644;
static inline int cats_hevc_fmp4_stream_init_v1644(cats_hevc_fmp4_stream_v1644 *s,
    const cats_hevc_stream_config_v1643 *c, size_t max_fragment_bytes)
{
  cats_hevc_fmp4_stream_v1644 t;
  int rc;
  uint64_t dw;
  if (!s || !c)return -1;
  if (c->color_present && c->color.sar_width) {
    if (!c->color.sar_height || c->codec.width > 4096)return -1;
    dw = ((uint64_t)c->codec.width << 16)*c->color.sar_width / c->color.sar_height;
    if (!dw || dw > UINT32_MAX)return -1;
  }
  memset(&t, 0, sizeof(t));
  rc = cats_hevc_stream_init_v1643(&t.encoder, c);
  if (rc)return rc;
  t.max_fragment_bytes = max_fragment_bytes;
  t.track_au_limit = c->control.max_au_bytes;
  t.level = 186;
  t.tier = 1;
  if (c->search & CATS_HEVC_SEARCH_FUTURE_B) {
    size_t i;
    t.max_tid_envelope = cats_hevc__max_tid_v1530(c->search, cats_hevc__future_reorder_v1528(c->gop, c->gop, cats_hevc__future_count_v1528(c->search)));
    for (i = 0; i < c->gop; i++) {
      size_t j = cats_hevc__hier_slot(i, c->gop, c->gop, c->search).display;
      if (i > j && (i - j) * c->codec.fps_den > t.cts_bias)t.cts_bias = (uint32_t)((i - j) * c->codec.fps_den);
    }
  }
  if (t.track_au_limit) {
    unsigned level, tier;
    if (cats_hevc__choose_level_format((c->codec.width + 7u) & ~7u, (c->codec.height + 7u) & ~7u,
                                       c->codec.fps_num, c->codec.fps_den, t.track_au_limit, &level, &tier, c->depth, c->format)) {
      t.level = level;
      t.tier = level >= 120 ? 1u : tier;
    }
  }
  *s = t;
  return 0;
}
static inline void cats_hevc_fmp4_stream_destroy_v1644(cats_hevc_fmp4_stream_v1644 *s)
{
  if (s) {
    cats_hevc_stream_destroy_v1643(&s->encoder);
    memset(s, 0, sizeof(*s));
  }
}
static inline int cats_hevc_fmp4_stream_set_control_v1644(cats_hevc_fmp4_stream_v1644 *s,
    const cats_hevc_stream_control_v1643 *c, size_t max_fragment_bytes)
{
  int rc;
  if (!s || !c || (s->track_au_limit && (!c->max_au_bytes || c->max_au_bytes > s->track_au_limit)))return -1;
  rc = cats_hevc_stream_set_control_v1643(&s->encoder, c);
  if (rc)return rc;
  s->max_fragment_bytes = max_fragment_bytes;
  return 0;
}
/* Parse only the native one-VCL-NAL-per-picture, four-byte-startcode subset.
 * Use actual encoder display/coding indices and AU measurements. Keep all
 * parameter sets and SEI in samples; no payload re-encoding or guesswork. */
static inline int cats_hevc__fmp4_scan_v1644(const uint8_t *p, size_t n,
    cats_hevc_stream_packet_v1643 *m, const uint8_t **param, size_t *plen,
    uint8_t *ptl, uint32_t *sizes, uint32_t *flags, unsigned *display)
{
  size_t pos, next, start, len, pending = 0, found = 0, i, j;
  unsigned prefix, nprefix, type, params = 0, zeros = 0;
  uint8_t seen[64] = {0};
  if (!p || !n || !m->frames || m->frames > 64)return -1;
  for (i = 0; i < m->frames; i++) {
    j = m->measure[i].coding_index;
    if (j >= m->frames || seen[j])return -1;
    seen[j] = 1;
    display[j] = (unsigned)i;
  }
  pos = cats_hevc__mp4startcode(p, n, 0, &prefix);
  if (pos || prefix != 4)return -1;
  while (prefix) {
    if (prefix != 4 || n - pos < 7)return -1;
    start = pos + 4;
    next = cats_hevc__mp4startcode(p, n, start, &nprefix);
    len = next - start;
    if (len < 3 || (p[start] & 0x81) || (p[start + 1] & 0xf8) || !(p[start + 1] & 7) ||
        found >= m->frames || len > UINT32_MAX - 4u || pending > UINT32_MAX - 4u-len)return -1;
    type = (p[start] >> 1) & 63u;
    pending += len + 4;
    if (params < 3) {
      if (type != 32 + params || (p[start + 1] & 7) != 1 || len > 65535)return -1;
      param[params] = p + start;
      plen[params++] = len;
    } else if (type == 39) {
      if ((p[start + 1] & 7) != 1)return -1;
    } else if (type == 20 || type <= 1) {
      if (!found && type != 20)return -1;
      if (m->measure[display[found]].annexb_au_bytes != pending)return -1;
      sizes[found] = (uint32_t)pending;
      flags[found] = type == 20 ? 0x02000000u : 0x01010000u;
      m->measure[display[found]].mp4_sample_bytes = pending;
      found++;
      pending = 0;
    } else return -1;
    pos = next;
    prefix = nprefix;
  }
  if (params != 3 || found != m->frames || pending)return -1;
  j = 0;
  for (i = 2; i < plen[1] && j < 13; i++) {
    unsigned v = param[1][i];
    if (zeros == 2 && v == 3) {
      zeros = 0;
      continue;
    }
    ptl[j++] = (uint8_t)v;
    zeros = v == 0 ? zeros + 1 : 0;
  }
  return j == 13 && (ptl[0] & 1u) ? 0 : -1;
}
static inline void cats_hevc__fmp4_initbox_v1644(cats_hevc__mp4buf *b,
    const cats_hevc_stream_config_v1643 *c, const uint8_t *ptl,
    const uint8_t *const *param, const size_t *plen, uint32_t cts_bias)
{
  const cats_hevc_config *cfg = &c->codec;
  const cats_hevc_color_config *color = c->color_present ? &c->color : NULL;
  const uint8_t name[32] = {9, 'c', 'a', 't', 's', ' ', 'H', 'E', 'V', 'C'};
  unsigned format = c->format, depth = c->depth, i;
  size_t moov, trak, mdia, minf, stbl, box, sub, entry;
  uint64_t display_width = (uint64_t)cfg->width << 16;
  if (color && color->sar_width)display_width = display_width * color->sar_width / color->sar_height;
  box = cats_hevc__mp4box(b, "ftyp");
  cats_hevc__mp4put(b, "iso6", 4);
  cats_hevc__mp4be(b, 0, 4);
  cats_hevc__mp4put(b, "iso6isomhev1mp41", 16);
  cats_hevc__mp4end(b, box);
  moov = cats_hevc__mp4box(b, "moov");
  box = cats_hevc__mp4box(b, "mvhd");
  cats_hevc__mp4be(b, 0x01000000, 4);
  cats_hevc__mp4zero(b, 16);
  cats_hevc__mp4be(b, cfg->fps_num, 4);
  cats_hevc__mp4be(b, 0, 8);
  cats_hevc__mp4be(b, 0x10000, 4);
  cats_hevc__mp4be(b, 0x100, 2);
  cats_hevc__mp4zero(b, 10);
  cats_hevc__mp4matrix(b);
  cats_hevc__mp4zero(b, 24);
  cats_hevc__mp4be(b, 2, 4);
  cats_hevc__mp4end(b, box);
  trak = cats_hevc__mp4box(b, "trak");
  box = cats_hevc__mp4box(b, "tkhd");
  cats_hevc__mp4be(b, 0x01000007, 4);
  cats_hevc__mp4zero(b, 16);
  cats_hevc__mp4be(b, 1, 4);
  cats_hevc__mp4be(b, 0, 4);
  cats_hevc__mp4be(b, 0, 8);
  cats_hevc__mp4zero(b, 16);
  cats_hevc__mp4matrix(b);
  cats_hevc__mp4be(b, display_width, 4);
  cats_hevc__mp4be(b, (uint32_t)cfg->height << 16, 4);
  cats_hevc__mp4end(b, box);
  if (cts_bias) {
    box = cats_hevc__mp4box(b, "edts");
    sub = cats_hevc__mp4box(b, "elst");
    cats_hevc__mp4be(b, 0x01000000, 4);
    cats_hevc__mp4be(b, 1, 4);
    cats_hevc__mp4be(b, 0, 8);
    cats_hevc__mp4be(b, cts_bias, 8);
    cats_hevc__mp4be(b, 0x10000, 4);
    cats_hevc__mp4end(b, sub);
    cats_hevc__mp4end(b, box);
  }
  mdia = cats_hevc__mp4box(b, "mdia");
  box = cats_hevc__mp4box(b, "mdhd");
  cats_hevc__mp4be(b, 0x01000000, 4);
  cats_hevc__mp4zero(b, 16);
  cats_hevc__mp4be(b, cfg->fps_num, 4);
  cats_hevc__mp4be(b, 0, 8);
  cats_hevc__mp4be(b, 0x55c4, 2);
  cats_hevc__mp4be(b, 0, 2);
  cats_hevc__mp4end(b, box);
  box = cats_hevc__mp4box(b, "hdlr");
  cats_hevc__mp4zero(b, 8);
  cats_hevc__mp4put(b, "vide", 4);
  cats_hevc__mp4zero(b, 12);
  cats_hevc__mp4put(b, "cats HEVC", 10);
  cats_hevc__mp4end(b, box);
  minf = cats_hevc__mp4box(b, "minf");
  box = cats_hevc__mp4box(b, "vmhd");
  cats_hevc__mp4be(b, 1, 4);
  cats_hevc__mp4zero(b, 8);
  cats_hevc__mp4end(b, box);
  box = cats_hevc__mp4box(b, "dinf");
  sub = cats_hevc__mp4box(b, "dref");
  cats_hevc__mp4be(b, 0, 4);
  cats_hevc__mp4be(b, 1, 4);
  entry = cats_hevc__mp4box(b, "url ");
  cats_hevc__mp4be(b, 1, 4);
  cats_hevc__mp4end(b, entry);
  cats_hevc__mp4end(b, sub);
  cats_hevc__mp4end(b, box);
  stbl = cats_hevc__mp4box(b, "stbl");
  box = cats_hevc__mp4box(b, "stsd");
  cats_hevc__mp4be(b, 0, 4);
  cats_hevc__mp4be(b, 1, 4);
  sub = cats_hevc__mp4box(b, "hev1");
  cats_hevc__mp4zero(b, 6);
  cats_hevc__mp4be(b, 1, 2);
  cats_hevc__mp4zero(b, 16);
  cats_hevc__mp4be(b, cfg->width, 2);
  cats_hevc__mp4be(b, cfg->height, 2);
  cats_hevc__mp4be(b, 0x480000, 4);
  cats_hevc__mp4be(b, 0x480000, 4);
  cats_hevc__mp4be(b, 0, 4);
  cats_hevc__mp4be(b, 1, 2);
  cats_hevc__mp4put(b, name, 32);
  cats_hevc__mp4be(b, 24, 2);
  cats_hevc__mp4be(b, 65535, 2);
  entry = cats_hevc__mp4box(b, "hvcC");
  cats_hevc__mp4be(b, 1, 1);
  cats_hevc__mp4put(b, ptl + 1, 12);
  cats_hevc__mp4be(b, 0xf000, 2);
  cats_hevc__mp4be(b, 0xfc, 1);
  cats_hevc__mp4be(b, 0xfcu | cats_hevc__chroma_idc(format), 1);
  cats_hevc__mp4be(b, 0xf8u | (depth - 8), 1);
  cats_hevc__mp4be(b, 0xf8u | (depth - 8), 1);
  cats_hevc__mp4be(b, 0, 2);
  cats_hevc__mp4be(b, 0x47u | (((ptl[0] >> 1 & 7u) +1u) << 3), 1);
  cats_hevc__mp4be(b, 3, 1);
  for (i = 0; i < 3; i++) {
    cats_hevc__mp4be(b, 0x20u+i, 1);
    cats_hevc__mp4be(b, 1, 2);
    cats_hevc__mp4be(b, plen[i], 2);
    cats_hevc__mp4put(b, param[i], plen[i]);
  }
  cats_hevc__mp4end(b, entry);
  if (color && color->signal_present) {
    entry = cats_hevc__mp4box(b, "colr");
    cats_hevc__mp4put(b, "nclx", 4);
    cats_hevc__mp4be(b, color->primaries, 2);
    cats_hevc__mp4be(b, color->transfer, 2);
    cats_hevc__mp4be(b, color->matrix, 2);
    cats_hevc__mp4be(b, color->full_range << 7, 1);
    cats_hevc__mp4end(b, entry);
  }
  if (color && color->sar_width) {
    entry = cats_hevc__mp4box(b, "pasp");
    cats_hevc__mp4be(b, color->sar_width, 4);
    cats_hevc__mp4be(b, color->sar_height, 4);
    cats_hevc__mp4end(b, entry);
  }
  if (color && color->mastering_present) {
    entry = cats_hevc__mp4box(b, "mdcv");
    for (i = 0; i < 3; i++) {
      cats_hevc__mp4be(b, color->primary_x[i], 2);
      cats_hevc__mp4be(b, color->primary_y[i], 2);
    }
    cats_hevc__mp4be(b, color->white_x, 2);
    cats_hevc__mp4be(b, color->white_y, 2);
    cats_hevc__mp4be(b, color->max_luminance, 4);
    cats_hevc__mp4be(b, color->min_luminance, 4);
    cats_hevc__mp4end(b, entry);
  }
  if (color && color->light_present) {
    entry = cats_hevc__mp4box(b, "clli");
    cats_hevc__mp4be(b, color->max_cll, 2);
    cats_hevc__mp4be(b, color->max_fall, 2);
    cats_hevc__mp4end(b, entry);
  }
  cats_hevc__mp4end(b, sub);
  cats_hevc__mp4end(b, box);

  box = cats_hevc__mp4box(b, "stts");
  cats_hevc__mp4zero(b, 8);
  cats_hevc__mp4end(b, box);
  box = cats_hevc__mp4box(b, "stsc");
  cats_hevc__mp4zero(b, 8);
  cats_hevc__mp4end(b, box);
  box = cats_hevc__mp4box(b, "stsz");
  cats_hevc__mp4zero(b, 12);
  cats_hevc__mp4end(b, box);
  box = cats_hevc__mp4box(b, "stco");
  cats_hevc__mp4zero(b, 8);
  cats_hevc__mp4end(b, box);
  cats_hevc__mp4end(b, stbl);
  cats_hevc__mp4end(b, minf);
  cats_hevc__mp4end(b, mdia);
  cats_hevc__mp4end(b, trak);
  box = cats_hevc__mp4box(b, "mvex");
  sub = cats_hevc__mp4box(b, "trex");
  cats_hevc__mp4zero(b, 4);
  cats_hevc__mp4be(b, 1, 4);
  cats_hevc__mp4be(b, 1, 4);
  cats_hevc__mp4be(b, cfg->fps_den, 4);
  cats_hevc__mp4zero(b, 8);
  cats_hevc__mp4end(b, sub);
  cats_hevc__mp4end(b, box);
  cats_hevc__mp4end(b, moov);
}
/* Output first init+fragment, then fragment only. No seek or source duration
 * needed. A failed call (including mux allocation/cap failure) leaves logical
 * encoder and mux state, pending input and output arguments unchanged.
 * Rate clock is for HEVC payload; max_fragment_bytes includes exact boxes.
 * All group bytes are converted from 4-byte start codes to 4-byte lengths. */
static inline int cats_hevc_fmp4_stream_push_v1644(cats_hevc_fmp4_stream_v1644 *s,
    const void *frame, size_t samples, unsigned end, uint8_t **out, cats_hevc_fmp4_packet_v1644 *meta)
{
  cats_hevc_fmp4_stream_v1644 t;
  cats_hevc_fmp4_packet_v1644 m;
  cats_hevc__mp4buf b = {NULL, 0, 0, 0};
  uint8_t *es = NULL, ptl[13];
  const uint8_t *param[3] = {NULL, NULL, NULL};
  size_t plen[3] = {0, 0, 0};
  uint32_t sizes[64], flags[64];
  unsigned display[64], prefix, nprefix;
  size_t count, overhead, cap, moof, mfhd, traf, box, at, i, pos, start, next;
  int rc;
  if (!s || !s->encoder.input || s->encoder.finished || !out || !meta || end > 1 ||
      (frame ? samples != s->encoder.frame_samples : (!end || samples)) || s->encoder.pending >= s->encoder.config.gop)return -1;
  t = *s;
  memset(&m, 0, sizeof(m));
  count = t.encoder.pending + (frame != NULL);
  if (count && (end || count == t.encoder.config.gop)) {
    overhead = 96 + 16 * count;
    if (t.encoder.groups >= UINT32_MAX || count > UINT64_MAX / t.encoder.config.codec.fps_den ||
        t.encoder.frames > UINT64_MAX / t.encoder.config.codec.fps_den - count)return -1;
    /* At most 63 frames of reordering. */
    if (t.max_fragment_bytes) {
      if (t.max_fragment_bytes <= overhead)return -4;
      cap = t.max_fragment_bytes - overhead;
      if (!t.encoder.config.control.max_group_bytes || cap < t.encoder.config.control.max_group_bytes)
        t.encoder.config.control.max_group_bytes = cap;
    }
  }
  rc = cats_hevc_stream_push_v1643(&t.encoder, frame, samples, end, &es, &m.hevc);
  if (rc)return rc;
  t.encoder.config.control = s->encoder.config.control;
  m.total_bytes = t.total_bytes;
  if (!es) {
    *s = t;
    *out = NULL;
    *meta = m;
    return 0;
  }
  rc = cats_hevc__fmp4_scan_v1644(es, m.hevc.bytes, &m.hevc, param, plen, ptl, sizes, flags, display);
  if (rc)goto done;
  if (!t.started) {
    memcpy(t.ptl, ptl, 13);
    t.ptl[1] = (uint8_t)((t.ptl[1] & ~0x20u) | (t.tier << 5));
    t.ptl[12] = (uint8_t)t.level;
    t.ptl[0] = (uint8_t)((t.ptl[0] & ~14u) | (t.max_tid_envelope << 1));
    cats_hevc__fmp4_initbox_v1644(&b, &t.encoder.config, t.ptl, param, plen, t.cts_bias);
    t.started = 1;
    m.init_bytes = b.n;
  }
  if (((t.ptl[1]^ptl[1]) & ~0x20u) || memcmp(t.ptl + 2, ptl + 2, 10) || ptl[12] > t.ptl[12] ||
      (ptl[1] & 0x20u) > (t.ptl[1] & 0x20u) || ((ptl[0] >> 1) & 7u) > ((t.ptl[0] >> 1) & 7u)) {
    rc = -1;
    goto done; /* profile or declared track envelope changed */
  }
  m.decode_time = m.hevc.first_frame * t.encoder.config.codec.fps_den;
  moof = cats_hevc__mp4box(&b, "moof");
  mfhd = cats_hevc__mp4box(&b, "mfhd");
  cats_hevc__mp4be(&b, 0, 4);
  cats_hevc__mp4be(&b, t.encoder.groups, 4);
  cats_hevc__mp4end(&b, mfhd);
  traf = cats_hevc__mp4box(&b, "traf");
  box = cats_hevc__mp4box(&b, "tfhd");
  cats_hevc__mp4be(&b, 0x020000, 4);
  cats_hevc__mp4be(&b, 1, 4);
  cats_hevc__mp4end(&b, box);
  box = cats_hevc__mp4box(&b, "tfdt");
  cats_hevc__mp4be(&b, 0x01000000, 4);
  cats_hevc__mp4be(&b, m.decode_time, 8);
  cats_hevc__mp4end(&b, box);
  box = cats_hevc__mp4box(&b, "trun");
  cats_hevc__mp4be(&b, 0x00000f01, 4);
  cats_hevc__mp4be(&b, m.hevc.frames, 4);
  at = b.n;
  cats_hevc__mp4be(&b, 0, 4);
  for (i = 0; i < m.hevc.frames; i++) {
    int64_t cto = ((int64_t)display[i] - (int64_t)i) * t.encoder.config.codec.fps_den + t.cts_bias;
    if (cto < 0 || cto > UINT32_MAX) {
      rc = -1;
      goto done;
    }
    cats_hevc__mp4be(&b, t.encoder.config.codec.fps_den, 4);
    cats_hevc__mp4be(&b, sizes[i], 4);
    cats_hevc__mp4be(&b, flags[i], 4);
    cats_hevc__mp4be(&b, (uint32_t)cto, 4);
  }
  cats_hevc__mp4end(&b, box);
  cats_hevc__mp4end(&b, traf);
  cats_hevc__mp4end(&b, moof);
  if (b.bad) {
    rc = -2;
    goto done;
  }
  cap = b.n - moof + 8;
  if (cap != 96 + 16 * m.hevc.frames || cap > INT32_MAX || m.hevc.bytes > UINT32_MAX - 8u) {
    rc = -1;
    goto done;
  }
  for (i = 0; i < 4; i++)b.p[at + i] = (uint8_t)(cap >> (24 - 8 * i));
  box = cats_hevc__mp4box(&b, "mdat");
  pos = cats_hevc__mp4startcode(es, m.hevc.bytes, 0, &prefix);
  while (prefix) {
    start = pos + prefix;
    next = cats_hevc__mp4startcode(es, m.hevc.bytes, start, &nprefix);
    cats_hevc__mp4be(&b, next - start, 4);
    cats_hevc__mp4put(&b, es + start, next - start);
    pos = next;
    prefix = nprefix;
  }
  cats_hevc__mp4end(&b, box);
  if (b.bad) {
    rc = -2;
    goto done;
  }
  m.fragment_bytes = b.n - moof;
  m.bytes = b.n;
  if (m.fragment_bytes != cap + m.hevc.bytes) {
    rc = -1;
    goto done;
  }
  if (t.max_fragment_bytes && m.fragment_bytes > t.max_fragment_bytes) {
    rc = -4;
    goto done;
  }
  if (m.bytes > UINT64_MAX - t.total_bytes) {
    rc = -1;
    goto done;
  }
  t.total_bytes += m.bytes;
  m.total_bytes = t.total_bytes;
  *s = t;
  *meta = m;
  *out = b.p;
  b.p = NULL;
  rc = 0;
done:
  free(es);
  free(b.p);
  return rc;
}

/* Explicit early closed-GOP emission: finish the current pending group but
 * keep the encoder alive, preserving its rational rate clock, QP control and
 * cumulative timeline. Useful for application-driven scene boundaries or
 * latency control. No empty group; no cross-GOP references. */
static inline int cats_hevc_stream_flush_group_v1644(cats_hevc_stream_v1643 *s,
    uint8_t **out, cats_hevc_stream_packet_v1643 *meta)
{
  int rc;
  if (!s || !s->pending)return -1;
  rc = cats_hevc_stream_push_v1643(s, NULL, 0, 1, out, meta);
  if (!rc) {
    s->finished = 0;
    meta->final_packet = 0;
  }
  return rc;
}
static inline int cats_hevc_fmp4_stream_flush_group_v1644(cats_hevc_fmp4_stream_v1644 *s,
    uint8_t **out, cats_hevc_fmp4_packet_v1644 *meta)
{
  int rc;
  if (!s || !s->encoder.pending)return -1;
  rc = cats_hevc_fmp4_stream_push_v1644(s, NULL, 0, 1, out, meta);
  if (!rc) {
    s->encoder.finished = 0;
    meta->hevc.final_packet = 0;
  }
  return rc;
}

/* v1698: measured soft average bitrate control for closed-GOP HEVC (MPL-2.0).
 * Byte clock charges native Annex B, identically for HEVC and hev1 output.
 * Hard group/AU/fragment caps remain independent. Each candidate is encoded
 * with the existing native encoder; only the selected logical state commits.
 * The shared raw buffer is scratch beyond pending frames, never freed by trials.
 * No HRD/VBV/CBR claim. One owner; do not shallow-copy the public state. */
typedef struct {
  uint32_t target_bps;
  unsigned qp_min, qp_max;
  uint32_t balance_limit_bytes; /* 0: one second of target, minimum 1 byte */
} cats_hevc_abr_control_v1698;
typedef struct {
  cats_hevc_fmp4_stream_v1644 base; /* encoder shared by both output modes */
  cats_hevc_abr_control_v1698 control;
  uint64_t grant_total, fraction, wire_bytes;
  int64_t balance_bytes;
  unsigned fmp4, last_qp;
  unsigned adaptive_trial_limit, adaptive_use_budget; /* v1725; 0 disables */
} cats_hevc_abr_stream_v1698;
typedef struct {
  cats_hevc_fmp4_packet_v1644 packet; /* Annex B: packet.bytes=hevc.bytes */
  uint64_t grant_bytes, budget_bytes, grant_total, wire_bytes;
  int64_t balance_bytes;
  unsigned trials, over_budget;
  unsigned adaptive_fallback; /* v1725: optional replay failed; baseline retained */
} cats_hevc_abr_packet_v1698;
static inline int cats_hevc__abr_valid_v1698(const cats_hevc_abr_control_v1698 *r)
{
  return r && r->target_bps && r->qp_min <= r->qp_max && r->qp_max <= 51;
}
static inline int64_t cats_hevc__abr_limit_v1698(const cats_hevc_abr_control_v1698 *r)
{
  return r->balance_limit_bytes ? r->balance_limit_bytes : r->target_bps / 8u ? r->target_bps / 8u : 1;
}
static inline int64_t cats_hevc__abr_clip_v1698(int64_t x, int64_t limit)
{
  return x > limit ? limit : x < -limit ? -limit : x;
}
static inline int cats_hevc_abr_init_v1698(cats_hevc_abr_stream_v1698 *s,
    const cats_hevc_stream_config_v1643 *c, const cats_hevc_abr_control_v1698 *r,
    unsigned fmp4, size_t max_fragment_bytes)
{
  cats_hevc_abr_stream_v1698 t;
  cats_hevc_stream_config_v1643 cfg;
  int rc;
  if (!s || !c || !cats_hevc__abr_valid_v1698(r) || fmp4 > 1 || (!fmp4 && max_fragment_bytes) ||
      c->codec.lossless || c->codec.qp < r->qp_min || c->codec.qp > r->qp_max ||
      c->control.target_bps || c->control.credit_bytes)return -1;
  cfg = *c;
  cfg.control.max_qp = cfg.codec.qp;
  cfg.control.qp_step = 1;
  memset(&t, 0, sizeof(t));
  rc = fmp4 ? cats_hevc_fmp4_stream_init_v1644(&t.base, &cfg, max_fragment_bytes) :
       cats_hevc_stream_init_v1643(&t.base.encoder, &cfg);
  if (rc)return rc;
  t.control = *r;
  t.fmp4 = fmp4;
  t.last_qp = cfg.codec.qp;
  *s = t;
  return 0;
}
static inline void cats_hevc_abr_destroy_v1698(cats_hevc_abr_stream_v1698 *s)
{
  if (s) {
    cats_hevc_fmp4_stream_destroy_v1644(&s->base);
    memset(s, 0, sizeof(*s));
  }
}
/* New rate/range applies to the next emitted group, even buffered frames.
 * Preserve fractional clock and bounded signed debt/credit across changes. */
static inline int cats_hevc_abr_set_control_v1698(cats_hevc_abr_stream_v1698 *s,
    const cats_hevc_abr_control_v1698 *r)
{
  if (!s || !s->base.encoder.input || s->base.encoder.finished || !cats_hevc__abr_valid_v1698(r))return -1;
  s->control = *r;
  s->balance_bytes = cats_hevc__abr_clip_v1698(s->balance_bytes, cats_hevc__abr_limit_v1698(r));
  if (s->last_qp < r->qp_min)s->last_qp = r->qp_min;
  if (s->last_qp > r->qp_max)s->last_qp = r->qp_max;
  return 0;
}
/* v1725: enable actual per-picture QP refinement after the ordinary soft
 * ABR uniform search, only once per emitted GOP. The active ABR qp_min/max
 * bound every picture. use_budget=0 preserves the baseline payload bound;
 * use_budget=1 can consume unused soft budget, but never grows an already
 * over-budget baseline. Independent hard caps still apply. Zero disables.
 * The policy follows dynamic ABR range/rate changes automatically. */
static inline int cats_hevc_abr_set_adaptive_v1725(cats_hevc_abr_stream_v1698 *s,
    unsigned trial_limit, unsigned use_budget)
{
  if (!s || !s->base.encoder.input || s->base.encoder.finished || trial_limit > 64u || use_budget > 1u ||
      (!trial_limit && use_budget))return -1;
  s->adaptive_trial_limit = trial_limit;
  s->adaptive_use_budget = use_budget;
  return 0;
}
static inline int cats_hevc_abr_set_caps_v1698(cats_hevc_abr_stream_v1698 *s,
    size_t max_group_bytes, size_t max_au_bytes, size_t max_fragment_bytes)
{
  cats_hevc_stream_control_v1643 c;
  if (!s || !s->base.encoder.input || s->base.encoder.finished || (!s->fmp4 && max_fragment_bytes))return -1;
  c = s->base.encoder.config.control;
  c.max_group_bytes = max_group_bytes;
  c.max_au_bytes = max_au_bytes;
  return s->fmp4 ? cats_hevc_fmp4_stream_set_control_v1644(&s->base, &c, max_fragment_bytes) :
         cats_hevc_stream_set_control_v1643(&s->base.encoder, &c);
}
static inline int cats_hevc__abr_trial_v1698(cats_hevc_fmp4_stream_v1644 *t, unsigned fmp4,
    const void *frame, size_t samples, unsigned end, uint8_t **out, cats_hevc_fmp4_packet_v1644 *m)
{
  int rc;
  if (fmp4)return cats_hevc_fmp4_stream_push_v1644(t, frame, samples, end, out, m);
  memset(m, 0, sizeof(*m));
  rc = cats_hevc_stream_push_v1643(&t->encoder, frame, samples, end, out, &m->hevc);
  if (!rc) {
    m->bytes = m->fragment_bytes = m->hevc.bytes;
    m->total_bytes = m->hevc.total_bytes;
    m->decode_time = m->hevc.first_frame * t->encoder.config.codec.fps_den;
  }
  return rc;
}
/* Bounded measured search. Start at the previous selected QP, then bisect.
 * Among tested candidates prefer the lowest QP meeting the soft budget;
 * otherwise choose the smallest valid ES (ties: lower QP). Size is not
 * necessarily monotone; this is a heuristic, not exhaustive optimization. */
static inline int cats_hevc_abr_push_v1698(cats_hevc_abr_stream_v1698 *s,
    const void *frame, size_t samples, unsigned end, uint8_t **out, cats_hevc_abr_packet_v1698 *meta)
{
  cats_hevc_abr_packet_v1698 m;
  cats_hevc_fmp4_packet_v1644 cm;
  cats_hevc_fmp4_stream_v1644 t, best;
  uint8_t *p = NULL,*chosen = NULL;
  size_t count, best_bytes = 0;
  uint64_t num, den, grant, frac, budget;
  int64_t available, limit;
  int lo, hi, q, bestq = -1, fit = 0, rc, last = -4;
  unsigned trials = 0;
  if (!s || !s->base.encoder.input || s->base.encoder.finished || !out || !meta || end > 1 ||
      (frame ? samples != s->base.encoder.frame_samples : (!end || samples)) ||
      s->base.encoder.pending >= s->base.encoder.config.gop)return -1;
  count = s->base.encoder.pending + (frame != NULL);
  memset(&m, 0, sizeof(m));
  m.grant_total = s->grant_total;
  m.wire_bytes = s->wire_bytes;
  m.balance_bytes = s->balance_bytes;
  if (!count || (!end && count < s->base.encoder.config.gop)) {
    t = s->base;
    rc = cats_hevc__abr_trial_v1698(&t, s->fmp4, frame, samples, end, &p, &m.packet);
    if (rc)return rc;
    /* No GOP emission in this branch. */
    if (p) {
      free(p);
      return -2;
    }
    s->base = t;
    *out = NULL;
    *meta = m;
    return 0;
  }
  num = (uint64_t)s->control.target_bps * s->base.encoder.config.codec.fps_den * count + s->fraction;
  den = (uint64_t)s->base.encoder.config.codec.fps_num * 8u;
  grant = num / den;
  frac = num % den;
  /* Config limits bound grant well below INT64_MAX. */
  if (grant > UINT64_MAX - s->grant_total || grant > (uint64_t)(INT64_MAX - INT64_C(4294967295)))return -1;
  available = (int64_t)grant + s->balance_bytes;
  budget = available > 0 ? (uint64_t)available : 0;
  lo = (int)s->control.qp_min;
  hi = (int)s->control.qp_max;
  q = (int)s->last_qp;
  while (lo <= hi && trials < 8) {
    t = s->base;
    t.encoder.config.codec.qp = (unsigned)q;
    t.encoder.config.control.max_qp = (unsigned)q;
    if (s->adaptive_trial_limit)t.encoder.adaptive_trial_limit = 0;
    p = NULL;
    ++trials;
    rc = cats_hevc__abr_trial_v1698(&t, s->fmp4, frame, samples, end, &p, &cm);
    if (rc) {
      free(p);
      if (rc != -3 && rc != -4) {
        free(chosen);
        return rc;
      }
      last = rc;
      lo = q + 1;
    } else {
      size_t n = cm.hevc.bytes;
      int fits = (uint64_t)n <= budget;
      if (!p || !n) {
        free(p);
        free(chosen);
        return -2;
      }
      if (bestq < 0 || (fits && (!fit || q < bestq)) || (!fits && !fit && (n < best_bytes || (n == best_bytes && q < bestq)))) {
        free(chosen);
        chosen = p;
        p = NULL;
        best = t;
        bestq = q;
        best_bytes = n;
        fit = fits;
        m.packet = cm;
      }
      free(p);
      if (fits)hi = q - 1;
      else lo = q + 1;
    }
    if (lo <= hi)q = lo + (hi - lo) / 2;
  }
  if (bestq < 0)return last;
  if (s->adaptive_trial_limit) {
    /* Replay the selected uniform-QP GOP once with v1724 refinement.
     * No candidate ever commits the shared input buffer's logical state.
     * Cap the optional search to available soft bytes only when the
     * baseline fits. A soft miss is not a hard error. */
    uint64_t refine_cap = s->adaptive_use_budget && fit ? budget : (uint64_t)best_bytes;
    unsigned use_budget = s->adaptive_use_budget && fit;
    t = s->base;
    t.encoder.config.codec.qp = (unsigned)bestq;
    t.encoder.config.control.max_qp = s->control.qp_max;
    /* Replay the selected chroma pair, not the entire optional search.
     * This keeps the known feasible baseline under the tighter replay cap
     * even if a previous optional candidate failed allocation. */
    if (m.packet.hevc.chroma_evaluated_v1780) {
      t.encoder.chroma_cb_v1780 = m.packet.hevc.chroma_cb_v1780;
      t.encoder.chroma_cr_v1780 = m.packet.hevc.chroma_cr_v1780;
      t.encoder.chroma_mask_v1780 = 0;
    }
    if (refine_cap <= SIZE_MAX && (!t.encoder.config.control.max_group_bytes ||
                                   refine_cap < t.encoder.config.control.max_group_bytes))
      t.encoder.config.control.max_group_bytes = (size_t)refine_cap;
    rc = cats_hevc_stream_set_adaptive_v1724(&t.encoder, s->control.qp_min,
         s->adaptive_trial_limit, use_budget);
    if (rc) {
      free(chosen);
      return rc;
    }
    p = NULL;
    rc = cats_hevc__abr_trial_v1698(&t, s->fmp4, frame, samples, end, &p, &cm);
    if (rc) {
      /* Optional optimization may fail e.g. an allocation or a mux
       * envelope check. Keep the known-valid original result. */
      free(p);
      m.adaptive_fallback = 1;
    } else {
      /* Verify the replayed baseline and final invariants before
       * replacing the original output. The baseline must have the
       * same uniform QP, exact payload bytes and reconstruction SSE. */
      uint64_t base_sse = cats_hevc__gop_sse_v1724(&m.packet.hevc.quality);
      uint64_t new_sse = cats_hevc__gop_sse_v1724(&cm.hevc.quality);
      if (!p || !cm.hevc.bytes || cm.hevc.qp != (unsigned)bestq ||
          cm.hevc.adaptive_baseline_bytes != best_bytes || cm.hevc.adaptive_baseline_sse != base_sse ||
          (uint64_t)cm.hevc.bytes > refine_cap || new_sse > base_sse ||
          cm.hevc.quality.min_qp < s->control.qp_min || cm.hevc.quality.max_qp > s->control.qp_max) {
        free(p);
        free(chosen);
        return -2;
      }
      /* An unmodified baseline is retained verbatim, including the
       * original mux output. Report the refinement measurements. */
      if (cm.hevc.adaptive_accepted) {
        cm.hevc.byte_cap = m.packet.hevc.byte_cap; /* report original hard cap */
        /* Preserve the original measured chroma portfolio report. */
        cm.hevc.chroma_cb_v1780 = m.packet.hevc.chroma_cb_v1780;
        cm.hevc.chroma_cr_v1780 = m.packet.hevc.chroma_cr_v1780;
        cm.hevc.chroma_selected_v1780 = m.packet.hevc.chroma_selected_v1780;
        cm.hevc.chroma_evaluated_v1780 = m.packet.hevc.chroma_evaluated_v1780;
        cm.hevc.chroma_eligible_v1780 = m.packet.hevc.chroma_eligible_v1780;
        cm.hevc.chroma_failed_v1780 = m.packet.hevc.chroma_failed_v1780;
        memcpy(cm.hevc.chroma_bytes_v1780, m.packet.hevc.chroma_bytes_v1780, sizeof(cm.hevc.chroma_bytes_v1780));
        memcpy(cm.hevc.chroma_sse_v1780, m.packet.hevc.chroma_sse_v1780, sizeof(cm.hevc.chroma_sse_v1780));
        free(chosen);
        chosen = p;
        best = t;
        best_bytes = cm.hevc.bytes;
        m.packet = cm;
      } else {
        free(p);
        m.packet.hevc.adaptive_baseline_bytes = cm.hevc.adaptive_baseline_bytes;
        m.packet.hevc.adaptive_baseline_sse = cm.hevc.adaptive_baseline_sse;
        m.packet.hevc.adaptive_byte_cap = cm.hevc.adaptive_byte_cap;
        m.packet.hevc.adaptive_trials = cm.hevc.adaptive_trials;
      }
      fit = (uint64_t)best_bytes <= budget;
    }
  }
  if (best_bytes > (uint64_t)INT64_MAX || m.packet.bytes > UINT64_MAX - s->wire_bytes) {
    free(chosen);
    return -1;
  }
  /* Saturate without signed overflow, even for extreme theoretical sizes. */
  limit = cats_hevc__abr_limit_v1698(&s->control);
  if (available < 0 && best_bytes > (uint64_t)(INT64_MAX + available))m.balance_bytes = -limit;
  else m.balance_bytes = cats_hevc__abr_clip_v1698(available - (int64_t)best_bytes, limit);
  /* Restore the immutable base QP/config. In-band PPS belongs to the
   * selected GOP; hev1 permits updated parameter sets in subsequent GOPs. */
  best.encoder.config = s->base.encoder.config;
  best.encoder.adaptive_min_qp = s->base.encoder.adaptive_min_qp;
  best.encoder.adaptive_trial_limit = s->base.encoder.adaptive_trial_limit;
  best.encoder.adaptive_use_budget = s->base.encoder.adaptive_use_budget;
  best.encoder.chroma_cb_v1780 = s->base.encoder.chroma_cb_v1780;
  best.encoder.chroma_cr_v1780 = s->base.encoder.chroma_cr_v1780;
  best.encoder.chroma_mask_v1780 = s->base.encoder.chroma_mask_v1780;
  s->base = best;
  s->last_qp = (unsigned)bestq;
  s->fraction = frac;
  s->grant_total += grant;
  s->wire_bytes += m.packet.bytes;
  s->balance_bytes = m.balance_bytes;
  m.grant_bytes = grant;
  m.budget_bytes = budget;
  m.grant_total = s->grant_total;
  m.wire_bytes = s->wire_bytes;
  m.trials = trials;
  m.over_budget = !fit;
  *out = chosen;
  *meta = m;
  return 0;
}
static inline int cats_hevc_abr_flush_group_v1698(cats_hevc_abr_stream_v1698 *s,
    uint8_t **out, cats_hevc_abr_packet_v1698 *meta)
{
  int rc;
  if (!s || !s->base.encoder.pending)return -1;
  rc = cats_hevc_abr_push_v1698(s, NULL, 0, 1, out, meta);
  if (!rc) {
    s->base.encoder.finished = 0;
    meta->packet.hevc.final_packet = 0;
  }
  return rc;
}

/* v1757 (MPL-2.0): source-driven closed-GOP scene segmentation. Existing
 * native encoder/mux writes the actual bitstream. Normalize each plane
 * separately to detect chroma-only cuts. On a cut, emit the previous GOP
 * and buffer the incoming frame as the next GOP's first frame. When enabled,
 * EOF must be a separate NULL,0,1 push. No extra allocation or cross-GOP
 * references. State/input/output must be disjoint. Errors preserve pending
 * frames, logical state and caller outputs. A heuristic, not semantic or RDO. */
typedef struct {
  unsigned min_gop, cut_percent;
} cats_hevc_scene_options_v1757;
typedef struct {
  unsigned tested, cut, change_percent;
} cats_hevc_scene_stats_v1757;
static inline int cats_hevc__scene_check_v1757(const cats_hevc_stream_v1643 *s,
    const void *frame, size_t samples, unsigned end, const cats_hevc_scene_options_v1757 *o,
    cats_hevc_scene_stats_v1757 *m)
{
  size_t n[3], at = 0, i;
  unsigned p, peak = 0, max;
  const uint8_t *a,*b;
  memset(m, 0, sizeof(*m));
  if (!s || !s->input || s->finished || !o || end > 1 || s->pending >= s->config.gop ||
      (frame ? samples != s->frame_samples : (!end || samples)) ||
      (!o->min_gop && o->cut_percent) ||
      (o->min_gop && (!o->cut_percent || o->cut_percent > 100 || o->min_gop > s->config.gop || (frame && end))))return -1;
  if (o->min_gop && (s->config.search & CATS_HEVC_SEARCH_SCENECUT))return -1; /* one cut policy at a time */
  max = (1u << s->config.depth) -1u;
  if (frame && s->config.depth != 8) {
    if ((uintptr_t)frame & 1u)return -1;
    for (i = 0; i < samples; i++)if (((const uint16_t *)frame)[i] > max)return -1;
  }
  if (!o->min_gop || !frame || s->pending < o->min_gop)return 0;
  n[0] = (size_t)s->config.codec.width * s->config.codec.height;
  n[1] = n[2] = (s->frame_samples - n[0]) / 2;
  a = s->input + (s->pending - 1) * s->frame_bytes;
  b = (const uint8_t*)frame;
  for (p = 0; p < 3; p++)if (n[p]) {
      uint64_t sum = 0;
      unsigned change;
      for (i = 0; i < n[p]; i++) {
        unsigned x = s->config.depth == 8 ? a[at + i] : ((const uint16_t*)a)[at + i];
        unsigned y = s->config.depth == 8 ? b[at + i] : ((const uint16_t*)b)[at + i];
        sum += x > y ? x - y : y - x;
      }
      change = (unsigned)(100u * sum / ((uint64_t)n[p] * max));
      if (change > peak)peak = change;
      at += n[p];
    }
  m->tested = 1;
  m->change_percent = peak;
  m->cut = peak >= o->cut_percent;
  return 0;
}
static inline int cats_hevc_stream_scene_push_v1757(cats_hevc_stream_v1643 *s,
    const void *frame, size_t samples, unsigned end, const cats_hevc_scene_options_v1757 *o,
    uint8_t **out, cats_hevc_stream_packet_v1643 *meta, cats_hevc_scene_stats_v1757 *stats)
{
  cats_hevc_scene_stats_v1757 m;
  cats_hevc_stream_v1643 *base;
  int rc;
  if (!s || !out || !meta)return -1;
  base = s;
  rc = cats_hevc__scene_check_v1757(base, frame, samples, end, o, &m);
  if (rc)return rc;
  if (m.cut) {
    rc = cats_hevc_stream_flush_group_v1644(s, out, meta);
    if (rc)return rc;
    /* A validated frame fits the now-empty buffer; no further failure. */
    memcpy(base->input, frame, base->frame_bytes);
    base->pending = 1;
  } else {
    rc = cats_hevc_stream_push_v1643(s, frame, samples, end, out, meta);
    if (rc)return rc;
  }
  if (stats) * stats = m;
  return 0;
}
static inline int cats_hevc_fmp4_scene_push_v1757(cats_hevc_fmp4_stream_v1644 *s,
    const void *frame, size_t samples, unsigned end, const cats_hevc_scene_options_v1757 *o,
    uint8_t **out, cats_hevc_fmp4_packet_v1644 *meta, cats_hevc_scene_stats_v1757 *stats)
{
  cats_hevc_scene_stats_v1757 m;
  cats_hevc_stream_v1643 *base;
  int rc;
  if (!s || !out || !meta)return -1;
  base = &s->encoder;
  rc = cats_hevc__scene_check_v1757(base, frame, samples, end, o, &m);
  if (rc)return rc;
  if (m.cut) {
    rc = cats_hevc_fmp4_stream_flush_group_v1644(s, out, meta);
    if (rc)return rc;
    /* A validated frame fits the now-empty buffer; no further failure. */
    memcpy(base->input, frame, base->frame_bytes);
    base->pending = 1;
  } else {
    rc = cats_hevc_fmp4_stream_push_v1644(s, frame, samples, end, out, meta);
    if (rc)return rc;
  }
  if (stats) * stats = m;
  return 0;
}
static inline int cats_hevc_abr_scene_push_v1757(cats_hevc_abr_stream_v1698 *s,
    const void *frame, size_t samples, unsigned end, const cats_hevc_scene_options_v1757 *o,
    uint8_t **out, cats_hevc_abr_packet_v1698 *meta, cats_hevc_scene_stats_v1757 *stats)
{
  cats_hevc_scene_stats_v1757 m;
  cats_hevc_stream_v1643 *base;
  int rc;
  if (!s || !out || !meta)return -1;
  base = &s->base.encoder;
  rc = cats_hevc__scene_check_v1757(base, frame, samples, end, o, &m);
  if (rc)return rc;
  if (m.cut) {
    rc = cats_hevc_abr_flush_group_v1698(s, out, meta);
    if (rc)return rc;
    /* A validated frame fits the now-empty buffer; no further failure. */
    memcpy(base->input, frame, base->frame_bytes);
    base->pending = 1;
  } else {
    rc = cats_hevc_abr_push_v1698(s, frame, samples, end, out, meta);
    if (rc)return rc;
  }
  if (stats) * stats = m;
  return 0;
}

/* v1764 (MPL-2.0): measured, optional closed-GOP B-depth selection.
 * Every candidate is produced by the existing native codec and transport.
 * Only the selected candidate's clocks, controls and metadata are committed.
 * Caller objects must be disjoint; input beyond pending frames is scratch. */
typedef struct {
  unsigned policy, lambda_per_byte;
} cats_hevc_b_options_v1764;
typedef struct {
  size_t bytes[4], wire_bytes[4];
  uint64_t sse[4];
  unsigned baseline_b, selected_b, evaluated_mask, eligible_mask, failed_mask;
} cats_hevc_b_report_v1764;
static inline int cats_hevc__b_valid_v1764(const cats_hevc_stream_v1643 *s, const cats_hevc_b_options_v1764 *o)
{
  return s && s->input && !s->finished && o && o->policy <= 2 && o->lambda_per_byte <= 1000000u &&
         (o->policy == 2 || !o->lambda_per_byte) && (!o->policy ||
             ((s->config.search & CATS_HEVC_SEARCH_FUTURE_B) && s->config.gop >= 3));
}
static inline unsigned cats_hevc__b_search_v1764(unsigned search, unsigned b)
{
  if (b == cats_hevc__future_count_v1528(search))return search;
  search &= ~(unsigned)(CATS_HEVC_SEARCH_FUTURE_B2 | CATS_HEVC_SEARCH_FUTURE_B3 |
                        CATS_HEVC_SEARCH_HIERARCHICAL_B | CATS_HEVC_SEARCH_TEMPORAL_LAYERS);
  if (b == 2)search |= CATS_HEVC_SEARCH_FUTURE_B2;
  else if (b == 3)search |= CATS_HEVC_SEARCH_FUTURE_B3;
  else if (!b) {
    search &= ~(unsigned)(CATS_HEVC_SEARCH_LOW_DELAY_B | CATS_HEVC_SEARCH_FUTURE_B |
                          CATS_HEVC_SEARCH_B_QPEL | CATS_HEVC_SEARCH_WEIGHTED_B);
    if (!(search & CATS_HEVC_SEARCH_WEIGHTED_P))search &= ~(unsigned)(CATS_HEVC_SEARCH_WP_ADAPT_DENOM |
        CATS_HEVC_SEARCH_WP_FIXED_DENOM | CATS_HEVC_SEARCH_WP_DENOM_MASK);
  }
  return search;
}
/* Exact compare of e + lambda*n without overflowing a multiplication. */
static inline int cats_hevc__b_better_v1764(uint64_t e, size_t n, uint64_t old_e, size_t old_n, unsigned lambda)
{
  uint64_t delta, bytes, product;
  if (n == old_n)return e < old_e;
  if (n < old_n) {
    if (e <= old_e)return 1;
    delta = e - old_e;
    bytes = (uint64_t)(old_n - n);
    if (lambda && bytes > UINT64_MAX / lambda)return 1;
    product = bytes * lambda;
    return delta <= product; /* tie: prefer smaller bytes */
  }
  if (e >= old_e)return 0;
  delta = old_e - e;
  bytes = (uint64_t)(n - old_n);
  if (lambda && bytes > UINT64_MAX / lambda)return 0;
  return delta > bytes * lambda;
}
/* One adapter for both normal and soft-ABR states. The original future-B
 * configuration is the immutable track/reorder envelope; each trial has a
 * private logical state and uses the same pending source buffer. */
static inline int cats_hevc__b_trial_v1764(cats_hevc_abr_stream_v1698 *t, unsigned soft,
    const void *frame, size_t samples, unsigned end, uint8_t **out, cats_hevc_abr_packet_v1698 *m)
{
  if (soft)return cats_hevc_abr_push_v1698(t, frame, samples, end, out, m);
  memset(m, 0, sizeof(*m));
  return cats_hevc__abr_trial_v1698(&t->base, t->fmp4, frame, samples, end, out, &m->packet);
}
static inline int cats_hevc__b_push_v1764(cats_hevc_abr_stream_v1698 *s, unsigned soft,
    const void *frame, size_t samples, unsigned end, const cats_hevc_b_options_v1764 *o,
    const cats_hevc_scene_options_v1757 *scene, uint8_t **out, cats_hevc_abr_packet_v1698 *meta,
    cats_hevc_b_report_v1764 *report, cats_hevc_scene_stats_v1757 *scene_stats)
{
  cats_hevc_abr_stream_v1698 best, t;
  cats_hevc_abr_packet_v1698 m, cm;
  cats_hevc_b_report_v1764 r;
  cats_hevc_scene_stats_v1757 sc = {0, 0, 0};
  const void *src = frame;
  size_t ns = samples;
  unsigned eof = end, search, maxb, b;
  uint8_t *chosen = NULL,*p = NULL;
  int rc;
  if (!s || !out || !meta || !report || !cats_hevc__b_valid_v1764(&s->base.encoder, o))return -1;
  if (scene) {
    rc = cats_hevc__scene_check_v1757(&s->base.encoder, frame, samples, end, scene, &sc);
    if (rc)return rc;
    if (sc.cut) {
      src = NULL;
      ns = 0;
      eof = 1;
    }
  }
  if (src && s->base.encoder.config.depth != 8 && ((uintptr_t)src & 1u))return -1;
  search = s->base.encoder.config.search;
  maxb = search & CATS_HEVC_SEARCH_FUTURE_B ? cats_hevc__future_count_v1528(search) : 0;
  memset(&r, 0, sizeof(r));
  r.baseline_b = r.selected_b = maxb;
  best = *s;
  if (o->policy && best.base.encoder.config.codec.lossless && best.base.encoder.config.format == CATS_HEVC_400 && best.base.encoder.config.depth == 12)
    best.base.encoder.avoid_mono12_pcm_v1764 = 1;
  rc = cats_hevc__b_trial_v1764(&best, soft, src, ns, eof, &chosen, &m);
  if (rc) {
    free(chosen);
    return rc;
  }
  if (chosen && m.packet.hevc.frames) {
    size_t base_n = m.packet.hevc.bytes;
    uint64_t base_e = cats_hevc__gop_sse_v1724(&m.packet.hevc.quality);
    uint64_t soft_cap = soft ? (m.budget_bytes > base_n ? m.budget_bytes : (uint64_t)base_n) : UINT64_MAX;
    r.bytes[maxb] = base_n;
    r.wire_bytes[maxb] = m.packet.bytes;
    r.sse[maxb] = base_e;
    r.evaluated_mask = r.eligible_mask = 1u << maxb;
    /* At most four independent, actual GOP trials. Short GOPs may have
     * equal schedules; avoid redundant work on one/two-picture groups. */
    if (o->policy && m.packet.hevc.frames > 2)for (b = maxb; b > 0;) {
        unsigned alt = --b;
        size_t n;
        uint64_t e;
        int take = 0;
        t = *s;
        t.base.encoder.config.search = cats_hevc__b_search_v1764(search, alt);
        if (o->policy && t.base.encoder.config.codec.lossless && t.base.encoder.config.format == CATS_HEVC_400 && t.base.encoder.config.depth == 12)
          t.base.encoder.avoid_mono12_pcm_v1764 = 1;
        if (!cats_hevc_search_valid(t.base.encoder.config.search)) {
          r.failed_mask |= 1u << alt;
          continue;
        }
        p = NULL;
        rc = cats_hevc__b_trial_v1764(&t, soft, src, ns, eof, &p, &cm);
        if (rc || !p || cm.packet.hevc.frames != m.packet.hevc.frames) {
          free(p);
          r.failed_mask |= 1u << alt;
          continue;
        }
        n = cm.packet.hevc.bytes;
        e = cats_hevc__gop_sse_v1724(&cm.packet.hevc.quality);
        r.evaluated_mask |= 1u << alt;
        r.bytes[alt] = n;
        r.wire_bytes[alt] = cm.packet.bytes;
        r.sse[alt] = e;
        if ((uint64_t)n <= soft_cap && (o->policy == 2 || (n <= base_n && e <= base_e && cm.packet.bytes <= r.wire_bytes[maxb]))) {
          unsigned prev = r.selected_b;
          r.eligible_mask |= 1u << alt;
          if (o->policy == 1)take = n < r.bytes[prev] || (n == r.bytes[prev] && e < r.sse[prev]);
          else take = cats_hevc__b_better_v1764(e, n, r.sse[prev], r.bytes[prev], o->lambda_per_byte);
        }
        if (take) {
          free(chosen);
          chosen = p;
          p = NULL;
          best = t;
          m = cm;
          r.selected_b = alt;
        }
        free(p);
      }
  }
  /* The configured maximum is not a permanent change to the chosen depth. */
  best.base.encoder.config.search = search;
  best.base.encoder.avoid_mono12_pcm_v1764 = s->base.encoder.avoid_mono12_pcm_v1764;
  if (sc.cut) {
    best.base.encoder.finished = 0;
    m.packet.hevc.final_packet = 0;
    memcpy(best.base.encoder.input, frame, best.base.encoder.frame_bytes);
    best.base.encoder.pending = 1;
  }
  *s = best;
  *out = chosen;
  *meta = m;
  *report = r;
  if (scene_stats) * scene_stats = sc;
  return 0;
}
/* Initialize with existing v1643/v1644/v1698 init. 0 is legacy, 1 is
 * same-state non-increasing SSE and bytes, 2 is measured SSE+lambda*ES bytes.
 * NULL scene means no source-driven early split. All output is malloc-owned.
 * On failed baseline, no alternative is committed; failed optional trials
 * leave the valid baseline eligible. No ABI changes to packet structs. */
static inline int cats_hevc_stream_b_push_v1764(cats_hevc_stream_v1643 *s,
    const void *frame, size_t samples, unsigned end, const cats_hevc_b_options_v1764 *o,
    const cats_hevc_scene_options_v1757 *scene, uint8_t **out, cats_hevc_stream_packet_v1643 *meta,
    cats_hevc_b_report_v1764 *report, cats_hevc_scene_stats_v1757 *scene_stats)
{
  cats_hevc_abr_stream_v1698 t;
  cats_hevc_abr_packet_v1698 m;
  int rc;
  if (!s || !meta)return -1;
  memset(&t, 0, sizeof(t));
  t.base.encoder = *s;
  rc = cats_hevc__b_push_v1764(&t, 0, frame, samples, end, o, scene, out, &m, report, scene_stats);
  if (!rc) {
    *s = t.base.encoder;
    *meta = m.packet.hevc;
  }
  return rc;
}
static inline int cats_hevc_fmp4_b_push_v1764(cats_hevc_fmp4_stream_v1644 *s,
    const void *frame, size_t samples, unsigned end, const cats_hevc_b_options_v1764 *o,
    const cats_hevc_scene_options_v1757 *scene, uint8_t **out, cats_hevc_fmp4_packet_v1644 *meta,
    cats_hevc_b_report_v1764 *report, cats_hevc_scene_stats_v1757 *scene_stats)
{
  cats_hevc_abr_stream_v1698 t;
  cats_hevc_abr_packet_v1698 m;
  int rc;
  if (!s || !meta)return -1;
  memset(&t, 0, sizeof(t));
  t.base = *s;
  t.fmp4 = 1;
  rc = cats_hevc__b_push_v1764(&t, 0, frame, samples, end, o, scene, out, &m, report, scene_stats);
  if (!rc) {
    *s = t.base;
    *meta = m.packet;
  }
  return rc;
}
static inline int cats_hevc_abr_b_push_v1764(cats_hevc_abr_stream_v1698 *s,
    const void *frame, size_t samples, unsigned end, const cats_hevc_b_options_v1764 *o,
    const cats_hevc_scene_options_v1757 *scene, uint8_t **out, cats_hevc_abr_packet_v1698 *meta,
    cats_hevc_b_report_v1764 *report, cats_hevc_scene_stats_v1757 *scene_stats)
{
  return cats_hevc__b_push_v1764(s, 1, frame, samples, end, o, scene, out, meta, report, scene_stats);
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
#ifndef CATS_HEVC_API_V1
#define CATS_HEVC_API_V1

static inline int cats_hevc_video_decode(const uint8_t *src, size_t n, cats_video *out);

static inline int cats_hevc_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)in;
  (void)opt;
  (void)out;
  (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_HEVC_API_V1 */

/* ==== cats common API (end) ==== */

#ifndef CATS_HEVC_DECODER_V1
#define CATS_HEVC_DECODER_V1
/* ==== HEVC decoder (begin) ====
 * Intra, P and B pictures of Main, Main 10, Main Still Picture and the 4:0:0 / 4:2:2 / 4:4:4 Range Extensions
 * profiles (merge/AMVP/TMVP, 8-tap/4-tap interpolation, weighted prediction, long-term references).
 * Range-extension tools combined with inter prediction (cross-component prediction, explicit RDPCM) and tiles are not supported.
 * ITU-T H.265 clauses 7, 8.4, 8.6, 8.7 and 9.3. */
#define CATS_HEVC_DEC_OK 0
#define CATS_HEVC_DEC_ERROR (-1)
#define CATS_HEVC_DEC_UNSUPPORTED (-2)
#define CATS_HEVC_DEC_NOMEM (-3)

typedef struct { const uint8_t *p; size_t n, pos; int err; } chd_br;

static inline unsigned chd_u(chd_br *b, unsigned n)
{
  unsigned v = 0;
  while (n--) {
    size_t byte = b->pos >> 3;
    if (byte >= b->n) { b->err = 1; return 0; }
    v = (v << 1) | ((b->p[byte] >> (7 - (b->pos & 7))) & 1u);
    b->pos++;
  }
  return v;
}
static inline unsigned chd_ue(chd_br *b)
{
  unsigned z = 0, v;
  while (!chd_u(b, 1)) { if (b->err || ++z >= 32) { b->err = 1; return 0; } }
  if (!z) return 0;
  v = chd_u(b, z);
  return ((1u << z) - 1) + v;
}
static inline int chd_se(chd_br *b)
{
  unsigned k = chd_ue(b);
  return (k & 1) ? (int)((k + 1) >> 1) : -(int)(k >> 1);
}
static inline unsigned chd_ceil_log2(unsigned v) { unsigned n = 0; while ((1u << n) < v) n++; return n; }

typedef struct {
  unsigned n_neg, n_pos;
  int dpoc_s0[16], dpoc_s1[16];
  unsigned used_s0[16], used_s1[16];
} chd_rps;

typedef struct {
  int valid;
  unsigned id, chroma_format_idc, separate_colour_plane, ChromaArrayType, width, height;
  unsigned crop_l, crop_r, crop_t, crop_b;
  unsigned bd_y, bd_c, log2_max_poc_lsb, max_reorder;
  unsigned log2_min_cb, log2_ctb, log2_min_tb, log2_max_tb, max_th_depth_inter, max_th_depth_intra;
  unsigned scaling_list_enabled, sps_scaling_list_present, amp, sao, pcm, pcm_bd_y, pcm_bd_c, log2_min_pcm, log2_max_pcm, pcm_lf_disabled;
  unsigned num_st_rps, long_term_present, num_lt_sps, temporal_mvp, strong_intra;
  chd_rps st_rps[65];
  uint16_t lt_lsb[32]; uint8_t lt_used[32];
  unsigned ts_rotation, ts_context, implicit_rdpcm, explicit_rdpcm, extended_precision, intra_smoothing_disabled;
  unsigned high_precision_offsets, persistent_rice, cabac_bypass_alignment;
  unsigned vui_full_range, vui_matrix, vui_colour_present;
  unsigned vui_time_scale;
  uint64_t vui_frame_ticks;
  uint8_t sl[4][6][64]; uint8_t sl_dc[2][6]; /* scaling lists: [sizeId][matrixId][coef], dc for 16x16 and 32x32 */
} chd_sps;

typedef struct {
  int valid;
  unsigned id, sps_id, dependent_slices, output_flag_present, num_extra_bits, sign_hiding, cabac_init_present;
  int init_qp;
  unsigned constrained_intra, transform_skip, cu_qp_delta, diff_cu_qp_delta_depth;
  int cb_qp_offset, cr_qp_offset;
  unsigned slice_chroma_qp_offsets_present, weighted_pred, weighted_bipred, transquant_bypass;
  unsigned tiles, wpp, num_tile_cols, num_tile_rows, uniform_spacing;
  unsigned col_w[64], row_h[64];
  unsigned lf_across_tiles, lf_across_slices, deblocking_control, deblocking_override, deblocking_disabled;
  int beta_offset_div2, tc_offset_div2;
  unsigned scaling_list_present, lists_modification, log2_parallel_merge, slice_header_ext;
  unsigned log2_max_ts_size, cross_component_pred, chroma_qp_offset_list, diff_cu_chroma_qp_offset_depth, chroma_qp_offset_list_len;
  int cb_qp_offset_list[6], cr_qp_offset_list[6];
  unsigned log2_sao_offset_scale_luma, log2_sao_offset_scale_chroma;
  unsigned num_ref_def[2];
  uint8_t sl[4][6][64]; uint8_t sl_dc[2][6];
} chd_pps;

/* Remove emulation prevention bytes; returns the RBSP length. */
static size_t chd_unescape(const uint8_t *src, size_t n, uint8_t *dst)
{
  size_t i, o = 0;
  unsigned zeros = 0;
  for (i = 0; i < n; i++) {
    if (zeros >= 2 && src[i] == 3) { zeros = 0; continue; }
    dst[o++] = src[i];
    zeros = src[i] == 0 ? zeros + 1 : 0;
  }
  return o;
}

static void chd_profile_tier_level(chd_br *b, unsigned max_sub_layers_minus1)
{
  unsigned i, sp[8], sl[8];
  chd_u(b, 8); chd_u(b, 32); chd_u(b, 32); chd_u(b, 16); /* profile space..flags (8+32+4+43+1 bits) */
  chd_u(b, 8); /* general_level_idc */
  for (i = 0; i < max_sub_layers_minus1; i++) { sp[i] = chd_u(b, 1); sl[i] = chd_u(b, 1); }
  if (max_sub_layers_minus1 > 0) for (i = max_sub_layers_minus1; i < 8; i++) chd_u(b, 2);
  for (i = 0; i < max_sub_layers_minus1; i++) {
    if (sp[i]) { chd_u(b, 32); chd_u(b, 32); chd_u(b, 24); }
    if (sl[i]) chd_u(b, 8);
  }
}

static void chd_sub_layer_hrd(chd_br *b, unsigned cpb_cnt, unsigned sub_pic)
{
  unsigned i;
  for (i = 0; i < cpb_cnt; i++) {
    chd_ue(b); chd_ue(b);
    if (sub_pic) { chd_ue(b); chd_ue(b); }
    chd_u(b, 1);
  }
}

static void chd_hrd(chd_br *b, unsigned common, unsigned max_sub_layers_minus1)
{
  unsigned nal = 0, vcl = 0, sub_pic = 0, i;
  if (common) {
    nal = chd_u(b, 1); vcl = chd_u(b, 1);
    if (nal || vcl) {
      sub_pic = chd_u(b, 1);
      if (sub_pic) { chd_u(b, 8); chd_u(b, 5); chd_u(b, 1); chd_u(b, 5); }
      chd_u(b, 4); chd_u(b, 4);
      if (sub_pic) chd_u(b, 4);
      chd_u(b, 5); chd_u(b, 5); chd_u(b, 5);
    }
  }
  for (i = 0; i <= max_sub_layers_minus1 && !b->err; i++) {
    unsigned fixed_general = chd_u(b, 1), fixed_cvs = 1, low_delay = 0, cpb_cnt = 1;
    if (!fixed_general) fixed_cvs = chd_u(b, 1);
    if (fixed_cvs) chd_ue(b); else low_delay = chd_u(b, 1);
    if (!low_delay) cpb_cnt = chd_ue(b) + 1;
    if (cpb_cnt > 32) { b->err = 1; return; }
    if (nal) chd_sub_layer_hrd(b, cpb_cnt, sub_pic);
    if (vcl) chd_sub_layer_hrd(b, cpb_cnt, sub_pic);
  }
}

static void chd_vui(chd_br *b, chd_sps *s, unsigned max_sub_layers_minus1)
{
  if (chd_u(b, 1)) { if (chd_u(b, 8) == 255) { chd_u(b, 16); chd_u(b, 16); } }
  if (chd_u(b, 1)) chd_u(b, 1);
  if (chd_u(b, 1)) {
    chd_u(b, 3); s->vui_full_range = chd_u(b, 1);
    if (chd_u(b, 1)) { chd_u(b, 8); chd_u(b, 8); s->vui_matrix = chd_u(b, 8); s->vui_colour_present = 1; }
  }
  if (chd_u(b, 1)) { chd_ue(b); chd_ue(b); }
  chd_u(b, 1); chd_u(b, 1); chd_u(b, 1);
  if (chd_u(b, 1)) { chd_ue(b); chd_ue(b); chd_ue(b); chd_ue(b); }
  if (chd_u(b, 1)) {
    s->vui_frame_ticks = chd_u(b, 32);
    s->vui_time_scale = chd_u(b, 32);
    if (chd_u(b, 1)) s->vui_frame_ticks *= 1 + (uint64_t)chd_ue(b);
    if (chd_u(b, 1)) chd_hrd(b, 1, max_sub_layers_minus1);
  }
  if (chd_u(b, 1)) { chd_u(b, 1); chd_u(b, 1); chd_u(b, 1); chd_ue(b); chd_ue(b); chd_ue(b); chd_ue(b); chd_ue(b); }
}

/* st_ref_pic_set(idx), 7.3.7 / 7.4.8 */
static int chd_st_rps(chd_br *b, chd_rps *sets, unsigned idx, unsigned num_sets)
{
  chd_rps *r = &sets[idx];
  unsigned inter = idx != 0 ? chd_u(b, 1) : 0, i;
  memset(r, 0, sizeof *r);
  if (inter) {
    unsigned delta_idx = 1, sign, abs_d, used[33], use_delta[33];
    int delta_rps, ref_i;
    const chd_rps *ref;
    unsigned nref, j;
    if (idx == num_sets) delta_idx = chd_ue(b) + 1;
    if (!delta_idx || delta_idx > idx) return -1;
    ref_i = (int)(idx - delta_idx); ref = &sets[ref_i];
    sign = chd_u(b, 1); abs_d = chd_ue(b) + 1;
    if (!abs_d || abs_d > 32768) return -1;
    delta_rps = (int)(1 - 2 * (int)sign) * (int)abs_d;
    nref = ref->n_neg + ref->n_pos;
    for (j = 0; j <= nref; j++) {
      used[j] = chd_u(b, 1); use_delta[j] = 1;
      if (!used[j]) use_delta[j] = chd_u(b, 1);
    }
    if (b->err) return -1;
    /* derive (7-61, 7-62) */
    i = 0;
    for (j = ref->n_pos; j-- > 0;) {
      int dpoc = ref->dpoc_s1[j] + delta_rps;
      if (dpoc < 0 && use_delta[ref->n_neg + j] && i < 16) { r->dpoc_s0[i] = dpoc; r->used_s0[i++] = used[ref->n_neg + j]; }
    }
    if (delta_rps < 0 && use_delta[nref] && i < 16) { r->dpoc_s0[i] = delta_rps; r->used_s0[i++] = used[nref]; }
    for (j = 0; j < ref->n_neg; j++) {
      int dpoc = ref->dpoc_s0[j] + delta_rps;
      if (dpoc < 0 && use_delta[j] && i < 16) { r->dpoc_s0[i] = dpoc; r->used_s0[i++] = used[j]; }
    }
    r->n_neg = i; i = 0;
    for (j = ref->n_neg; j-- > 0;) {
      int dpoc = ref->dpoc_s0[j] + delta_rps;
      if (dpoc > 0 && use_delta[j] && i < 16) { r->dpoc_s1[i] = dpoc; r->used_s1[i++] = used[j]; }
    }
    if (delta_rps > 0 && use_delta[nref] && i < 16) { r->dpoc_s1[i] = delta_rps; r->used_s1[i++] = used[nref]; }
    for (j = 0; j < ref->n_pos; j++) {
      int dpoc = ref->dpoc_s1[j] + delta_rps;
      if (dpoc > 0 && use_delta[ref->n_neg + j] && i < 16) { r->dpoc_s1[i] = dpoc; r->used_s1[i++] = used[ref->n_neg + j]; }
    }
    r->n_pos = i;
  } else {
    int prev = 0;
    r->n_neg = chd_ue(b); r->n_pos = chd_ue(b);
    if (r->n_neg > 16 || r->n_pos > 16) return -1;
    for (i = 0; i < r->n_neg; i++) {
      unsigned delta = chd_ue(b);
      if (delta >= 32768) return -1;
      prev -= (int)delta + 1;
      r->dpoc_s0[i] = prev; r->used_s0[i] = chd_u(b, 1);
    }
    prev = 0;
    for (i = 0; i < r->n_pos; i++) {
      unsigned delta = chd_ue(b);
      if (delta >= 32768) return -1;
      prev += (int)delta + 1;
      r->dpoc_s1[i] = prev; r->used_s1[i] = chd_u(b, 1);
    }
  }
  return b->err ? -1 : 0;
}

/* scaling_list_data(): lists are stored as coefficient values in diagonal scan order */
static const uint8_t chd_sl_default_intra[64] = {
  16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 17, 16, 17, 16, 17, 18, 17, 18, 18, 17, 18, 21, 19, 20, 21, 20, 19, 21, 24, 22, 22, 24,
  24, 22, 22, 24, 25, 25, 27, 30, 27, 25, 25, 29, 31, 35, 35, 31, 29, 36, 41, 44, 41, 36, 47, 54, 54, 47, 65, 70, 65, 88, 88, 115
};
static const uint8_t chd_sl_default_inter[64] = {
  16, 16, 16, 16, 16, 16, 16, 16, 16, 16, 17, 17, 17, 17, 17, 18, 18, 18, 18, 18, 18, 20, 20, 20, 20, 20, 20, 20, 24, 24, 24, 24,
  24, 24, 24, 24, 25, 25, 25, 25, 25, 25, 25, 28, 28, 28, 28, 28, 28, 33, 33, 33, 33, 33, 41, 41, 41, 41, 54, 54, 54, 71, 71, 91
};

static void chd_sl_set_default(uint8_t sl[4][6][64], uint8_t dc[2][6])
{
  unsigned s, m, i;
  for (s = 0; s < 4; s++)
    for (m = 0; m < 6; m++)
      for (i = 0; i < 64; i++) sl[s][m][i] = s == 0 ? 16 : (m < 3 ? chd_sl_default_intra[i] : chd_sl_default_inter[i]);
  for (s = 0; s < 2; s++) for (m = 0; m < 6; m++) dc[s][m] = 16;
}

static int chd_scaling_list_data(chd_br *b, uint8_t sl[4][6][64], uint8_t dc[2][6])
{
  unsigned size_id, matrix_id;
  for (size_id = 0; size_id < 4; size_id++)
    for (matrix_id = 0; matrix_id < 6; matrix_id += (size_id == 3) ? 3 : 1) {
      unsigned n = size_id == 0 ? 16 : 64, i;
      if (!chd_u(b, 1)) {
        unsigned delta = chd_ue(b);
        if (size_id == 3) delta *= 3;
        if (delta > matrix_id) return -1;
        if (delta == 0) {
          for (i = 0; i < 64; i++) sl[size_id][matrix_id][i] = size_id == 0 ? 16 : (matrix_id < 3 ? chd_sl_default_intra[i] : chd_sl_default_inter[i]);
          if (size_id > 1) dc[size_id - 2][matrix_id] = 16;
        } else {
          memcpy(sl[size_id][matrix_id], sl[size_id][matrix_id - delta], 64);
          if (size_id > 1) dc[size_id - 2][matrix_id] = dc[size_id - 2][matrix_id - delta];
        }
      } else {
        int next = 8;
        if (size_id > 1) { next = chd_se(b) + 8; dc[size_id - 2][matrix_id] = (uint8_t)next; }
        for (i = 0; i < n; i++) { next = (next + chd_se(b) + 256) & 255; sl[size_id][matrix_id][i] = (uint8_t)next; }
      }
      if (b->err) return -1;
    }
  /* 32x32 chroma matrices (RExt 4:4:4) are copies of the 16x16 ones, 7.3.4 */
  for (matrix_id = 1; matrix_id < 6; matrix_id++)
    if (matrix_id % 3) { memcpy(sl[3][matrix_id], sl[2][matrix_id], 64); dc[1][matrix_id] = dc[0][matrix_id]; }
  return 0;
}

static int chd_parse_sps(const uint8_t *rbsp, size_t n, chd_sps *s)
{
  chd_br b = {rbsp, n, 0, 0};
  unsigned max_sub, i, sub_info;
  memset(s, 0, sizeof *s);
  chd_u(&b, 4); max_sub = chd_u(&b, 3); chd_u(&b, 1);
  chd_profile_tier_level(&b, max_sub);
  s->id = chd_ue(&b);
  s->chroma_format_idc = chd_ue(&b);
  if (s->chroma_format_idc > 3) return -1;
  if (s->chroma_format_idc == 3) s->separate_colour_plane = chd_u(&b, 1);
  s->ChromaArrayType = s->separate_colour_plane ? 0 : s->chroma_format_idc;
  s->width = chd_ue(&b); s->height = chd_ue(&b);
  if (!s->width || !s->height || s->width > 16384 || s->height > 16384 ||
      (uint64_t)s->width * s->height > (UINT64_C(1) << 26)) return -1;
  if (chd_u(&b, 1)) {
    unsigned subw = (s->chroma_format_idc == 1 || s->chroma_format_idc == 2) ? 2 : 1, subh = s->chroma_format_idc == 1 ? 2 : 1;
    unsigned l = chd_ue(&b), r = chd_ue(&b), t = chd_ue(&b), bottom = chd_ue(&b);
    if (l > s->width / subw || r > s->width / subw || t > s->height / subh || bottom > s->height / subh) return -1;
    s->crop_l = l * subw; s->crop_r = r * subw; s->crop_t = t * subh; s->crop_b = bottom * subh;
  }
  if (s->crop_l >= s->width || s->crop_r >= s->width - s->crop_l ||
      s->crop_t >= s->height || s->crop_b >= s->height - s->crop_t) return -1;
  s->bd_y = chd_ue(&b) + 8; s->bd_c = chd_ue(&b) + 8;
  s->log2_max_poc_lsb = chd_ue(&b) + 4;
  if (s->log2_max_poc_lsb < 4 || s->log2_max_poc_lsb > 16) return -1;
  sub_info = chd_u(&b, 1);
  for (i = sub_info ? 0 : max_sub; i <= max_sub; i++) { chd_ue(&b); s->max_reorder = chd_ue(&b); chd_ue(&b); }
  s->log2_min_cb = chd_ue(&b) + 3; s->log2_ctb = s->log2_min_cb + chd_ue(&b);
  s->log2_min_tb = chd_ue(&b) + 2; s->log2_max_tb = s->log2_min_tb + chd_ue(&b);
  if (s->log2_min_cb < 3 || s->log2_min_cb > s->log2_ctb || s->log2_ctb > 6 ||
      s->log2_min_tb < 2 || s->log2_max_tb < s->log2_min_tb || s->log2_max_tb > 5 ||
      s->bd_y < 8 || s->bd_c < 8) return -1;
  s->max_th_depth_inter = chd_ue(&b); s->max_th_depth_intra = chd_ue(&b);
  chd_sl_set_default(s->sl, s->sl_dc);
  s->scaling_list_enabled = chd_u(&b, 1);
  if (s->scaling_list_enabled) {
    s->sps_scaling_list_present = chd_u(&b, 1);
    if (s->sps_scaling_list_present && chd_scaling_list_data(&b, s->sl, s->sl_dc)) return -1;
  }
  s->amp = chd_u(&b, 1); s->sao = chd_u(&b, 1);
  s->pcm = chd_u(&b, 1);
  if (s->pcm) {
    s->pcm_bd_y = chd_u(&b, 4) + 1; s->pcm_bd_c = chd_u(&b, 4) + 1;
    s->log2_min_pcm = chd_ue(&b) + 3; s->log2_max_pcm = s->log2_min_pcm + chd_ue(&b);
    s->pcm_lf_disabled = chd_u(&b, 1);
  }
  s->num_st_rps = chd_ue(&b);
  if (s->num_st_rps > 64) return -1;
  for (i = 0; i < s->num_st_rps; i++) if (chd_st_rps(&b, s->st_rps, i, s->num_st_rps)) return -1;
  s->long_term_present = chd_u(&b, 1);
  if (s->long_term_present) {
    s->num_lt_sps = chd_ue(&b);
    if (s->num_lt_sps > 32) return -1;
    for (i = 0; i < s->num_lt_sps; i++) { s->lt_lsb[i] = (uint16_t)chd_u(&b, s->log2_max_poc_lsb); s->lt_used[i] = (uint8_t)chd_u(&b, 1); }
  }
  s->temporal_mvp = chd_u(&b, 1); s->strong_intra = chd_u(&b, 1);
  if (chd_u(&b, 1)) chd_vui(&b, s, max_sub);
  if (chd_u(&b, 1)) {
    unsigned range = chd_u(&b, 1);
    chd_u(&b, 7);
    if (range) {
      s->ts_rotation = chd_u(&b, 1); s->ts_context = chd_u(&b, 1); s->implicit_rdpcm = chd_u(&b, 1); s->explicit_rdpcm = chd_u(&b, 1);
      s->extended_precision = chd_u(&b, 1); s->intra_smoothing_disabled = chd_u(&b, 1); s->high_precision_offsets = chd_u(&b, 1);
      s->persistent_rice = chd_u(&b, 1); s->cabac_bypass_alignment = chd_u(&b, 1);
    }
  }
  if (b.err) return -1;
  if (s->log2_ctb < 4 || s->log2_ctb > 6 || s->log2_max_tb > 5 || s->log2_min_tb >= s->log2_min_cb || s->bd_y > 16 || s->bd_c > 16 ||
      !s->width || !s->height || s->width > 16384 || s->height > 16384) return -1;
  s->valid = 1;
  return 0;
}

static int chd_parse_pps(const uint8_t *rbsp, size_t n, const chd_sps *spss, chd_pps *p)
{
  chd_br b = {rbsp, n, 0, 0};
  unsigned i;
  memset(p, 0, sizeof *p);
  p->id = chd_ue(&b); p->sps_id = chd_ue(&b);
  if (p->id > 63 || p->sps_id > 15) return -1;
  p->dependent_slices = chd_u(&b, 1); p->output_flag_present = chd_u(&b, 1); p->num_extra_bits = chd_u(&b, 3);
  p->sign_hiding = chd_u(&b, 1); p->cabac_init_present = chd_u(&b, 1);
  p->num_ref_def[0] = chd_ue(&b) + 1; p->num_ref_def[1] = chd_ue(&b) + 1;
  if (p->num_ref_def[0] > 15 || p->num_ref_def[1] > 15) return -1;
  p->init_qp = chd_se(&b);
  if (p->init_qp < -50 || p->init_qp > 25) return -1;
  p->init_qp += 26;
  p->constrained_intra = chd_u(&b, 1); p->transform_skip = chd_u(&b, 1);
  p->cu_qp_delta = chd_u(&b, 1);
  if (p->cu_qp_delta) p->diff_cu_qp_delta_depth = chd_ue(&b);
  p->cb_qp_offset = chd_se(&b); p->cr_qp_offset = chd_se(&b);
  p->slice_chroma_qp_offsets_present = chd_u(&b, 1);
  p->weighted_pred = chd_u(&b, 1); p->weighted_bipred = chd_u(&b, 1);
  p->transquant_bypass = chd_u(&b, 1);
  p->tiles = chd_u(&b, 1); p->wpp = chd_u(&b, 1);
  p->num_tile_cols = p->num_tile_rows = 1; p->uniform_spacing = 1; p->lf_across_tiles = 1;
  if (p->tiles) {
    p->num_tile_cols = chd_ue(&b) + 1; p->num_tile_rows = chd_ue(&b) + 1;
    if (p->num_tile_cols > 64 || p->num_tile_rows > 64) return -1;
    p->uniform_spacing = chd_u(&b, 1);
    if (!p->uniform_spacing) {
      for (i = 0; i + 1 < p->num_tile_cols; i++) p->col_w[i] = chd_ue(&b) + 1;
      for (i = 0; i + 1 < p->num_tile_rows; i++) p->row_h[i] = chd_ue(&b) + 1;
    }
    p->lf_across_tiles = chd_u(&b, 1);
  }
  p->lf_across_slices = chd_u(&b, 1);
  p->deblocking_control = chd_u(&b, 1);
  if (p->deblocking_control) {
    p->deblocking_override = chd_u(&b, 1); p->deblocking_disabled = chd_u(&b, 1);
    if (!p->deblocking_disabled) { p->beta_offset_div2 = chd_se(&b); p->tc_offset_div2 = chd_se(&b); }
  }
  p->scaling_list_present = chd_u(&b, 1);
  if (p->scaling_list_present) {
    chd_sl_set_default(p->sl, p->sl_dc);
    if (chd_scaling_list_data(&b, p->sl, p->sl_dc)) return -1;
  }
  p->lists_modification = chd_u(&b, 1); p->log2_parallel_merge = chd_ue(&b) + 2; p->slice_header_ext = chd_u(&b, 1);
  p->log2_max_ts_size = 2;
  if (chd_u(&b, 1)) {
    unsigned range = chd_u(&b, 1);
    chd_u(&b, 7);
    if (range) {
      if (p->transform_skip) p->log2_max_ts_size = chd_ue(&b) + 2;
      p->cross_component_pred = chd_u(&b, 1);
      p->chroma_qp_offset_list = chd_u(&b, 1);
      if (p->chroma_qp_offset_list) {
        p->diff_cu_chroma_qp_offset_depth = chd_ue(&b); p->chroma_qp_offset_list_len = chd_ue(&b) + 1;
        if (p->chroma_qp_offset_list_len > 6) return -1;
        for (i = 0; i < p->chroma_qp_offset_list_len; i++) { p->cb_qp_offset_list[i] = chd_se(&b); p->cr_qp_offset_list[i] = chd_se(&b); }
      }
      p->log2_sao_offset_scale_luma = chd_ue(&b); p->log2_sao_offset_scale_chroma = chd_ue(&b);
    }
  }
  (void)spss;
  if (p->cb_qp_offset < -12 || p->cb_qp_offset > 12 || p->cr_qp_offset < -12 || p->cr_qp_offset > 12 ||
      p->beta_offset_div2 < -6 || p->beta_offset_div2 > 6 || p->tc_offset_div2 < -6 || p->tc_offset_div2 > 6 ||
      p->log2_sao_offset_scale_luma > 6 || p->log2_sao_offset_scale_chroma > 6) return -1;
  if (b.err) return -1;
  p->valid = 1;
  return 0;
}

typedef struct {
  int valid, first_in_pic, dependent, type, pic_output, sao_luma, sao_chroma, qp_delta;
  unsigned pps_id, address, nal_type;
  int cb_off, cr_off, cu_chroma_qp_offset_enabled;
  int deblock_disabled, beta_div2, tc_div2, lf_across_slices;
  size_t data_pos; /* byte offset of slice data inside the unescaped NAL */
  unsigned num_entry;
  /* inter */
  unsigned poc_lsb, tmvp, num_ref[2], mod[2], entry[2][16], mvd_l1_zero, cabac_init, col_l0, col_idx, max_merge, ntotal;
  chd_rps rps;
  unsigned n_lt, lt_lsb[16], lt_used[16], lt_msb_present[16], lt_cycle[16];
  int wp_on, wp_log2[2];
  int16_t wp_w[2][16][3], wp_o[2][16][3];
} chd_slice;

static int chd_parse_slice_header(chd_br *b, unsigned nal_type, const chd_sps *spss, const chd_pps *ppss,
                                  const chd_slice *prev, chd_slice *s, const chd_sps **sps_out, const chd_pps **pps_out)
{
  const chd_pps *pps;
  const chd_sps *sps;
  unsigned i, ctbs;
  memset(s, 0, sizeof *s);
  s->nal_type = nal_type;
  s->first_in_pic = chd_u(b, 1);
  if (nal_type >= 16 && nal_type <= 23) chd_u(b, 1);
  s->pps_id = chd_ue(b);
  if (s->pps_id > 63 || !ppss[s->pps_id].valid) return -1;
  pps = &ppss[s->pps_id];
  if (!spss[pps->sps_id].valid) return -1;
  sps = &spss[pps->sps_id];
  ctbs = ((sps->width + (1u << sps->log2_ctb) - 1) >> sps->log2_ctb) * ((sps->height + (1u << sps->log2_ctb) - 1) >> sps->log2_ctb);
  if (!s->first_in_pic) {
    if (pps->dependent_slices) s->dependent = chd_u(b, 1);
    s->address = chd_u(b, chd_ceil_log2(ctbs));
    if (s->address >= ctbs) return -1;
  }
  if (s->dependent) {
    unsigned a = s->address, f = s->first_in_pic, n = nal_type, id = s->pps_id;
    if (!prev || !prev->valid) return -1;
    *s = *prev;
    s->address = a; s->first_in_pic = f; s->nal_type = n; s->pps_id = id; s->dependent = 1;
  } else {
    for (i = 0; i < pps->num_extra_bits; i++) chd_u(b, 1);
    s->type = chd_ue(b);
    if (s->type > 2) return -1;
    s->pic_output = 1;
    if (pps->output_flag_present) s->pic_output = chd_u(b, 1);
    if (sps->separate_colour_plane) chd_u(b, 2);
    if (nal_type != 19 && nal_type != 20) {
      chd_rps sets[65];
      unsigned k;
      s->poc_lsb = chd_u(b, sps->log2_max_poc_lsb);
      memcpy(sets, sps->st_rps, sizeof(chd_rps) * sps->num_st_rps);
      if (!chd_u(b, 1)) {
        if (chd_st_rps(b, sets, sps->num_st_rps, sps->num_st_rps)) return -1;
        s->rps = sets[sps->num_st_rps];
      } else {
        unsigned idx = sps->num_st_rps > 1 ? chd_u(b, chd_ceil_log2(sps->num_st_rps)) : 0;
        if (idx >= sps->num_st_rps) return -1;
        s->rps = sps->st_rps[idx];
      }
      if (sps->long_term_present) {
        unsigned nsps = 0, npics, prev_cycle = 0;
        if (sps->num_lt_sps > 0) nsps = chd_ue(b);
        npics = chd_ue(b);
        if (nsps > sps->num_lt_sps || npics > 16 || nsps + npics > 16) return -1;
        s->n_lt = nsps + npics;
        for (k = 0; k < s->n_lt; k++) {
          unsigned cyc;
          if (k < nsps) {
            unsigned idx = sps->num_lt_sps > 1 ? chd_u(b, chd_ceil_log2(sps->num_lt_sps)) : 0;
            if (idx >= sps->num_lt_sps) return -1;
            s->lt_lsb[k] = sps->lt_lsb[idx]; s->lt_used[k] = sps->lt_used[idx];
          } else { s->lt_lsb[k] = chd_u(b, sps->log2_max_poc_lsb); s->lt_used[k] = chd_u(b, 1); }
          s->lt_msb_present[k] = chd_u(b, 1);
          cyc = s->lt_msb_present[k] ? chd_ue(b) : 0;
          prev_cycle = (k == 0 || k == nsps) ? cyc : prev_cycle + cyc;
          s->lt_cycle[k] = prev_cycle;
        }
      }
      if (sps->temporal_mvp) s->tmvp = chd_u(b, 1);
    }
    if (sps->sao) { s->sao_luma = chd_u(b, 1); if (sps->ChromaArrayType) s->sao_chroma = chd_u(b, 1); }
    if (s->type != 2) {
      unsigned i2, ntotal = 0;
      for (i2 = 0; i2 < s->rps.n_neg; i2++) ntotal += s->rps.used_s0[i2];
      for (i2 = 0; i2 < s->rps.n_pos; i2++) ntotal += s->rps.used_s1[i2];
      for (i2 = 0; i2 < s->n_lt; i2++) ntotal += s->lt_used[i2];
      s->ntotal = ntotal;
      s->num_ref[0] = pps->num_ref_def[0];
      s->num_ref[1] = s->type == 0 ? pps->num_ref_def[1] : 0;
      if (chd_u(b, 1)) {
        s->num_ref[0] = chd_ue(b) + 1;
        if (s->type == 0) s->num_ref[1] = chd_ue(b) + 1;
      }
      if (s->num_ref[0] > 15 || s->num_ref[1] > 15 || !ntotal) return -1;
      if (pps->lists_modification && ntotal > 1) {
        unsigned bits = chd_ceil_log2(ntotal), l;
        for (l = 0; l < (s->type == 0 ? 2u : 1u); l++) {
          s->mod[l] = chd_u(b, 1);
          if (s->mod[l]) for (i2 = 0; i2 < s->num_ref[l]; i2++) { s->entry[l][i2] = chd_u(b, bits); if (s->entry[l][i2] >= ntotal) return -1; }
        }
      }
      if (s->type == 0) s->mvd_l1_zero = chd_u(b, 1);
      if (pps->cabac_init_present) s->cabac_init = chd_u(b, 1);
      s->col_l0 = 1;
      if (s->tmvp) {
        if (s->type == 0) s->col_l0 = chd_u(b, 1);
        if ((s->col_l0 && s->num_ref[0] > 1) || (!s->col_l0 && s->num_ref[1] > 1)) s->col_idx = chd_ue(b);
        if (s->col_idx >= s->num_ref[s->col_l0 ? 0 : 1]) return -1;
      }
      if ((pps->weighted_pred && s->type == 1) || (pps->weighted_bipred && s->type == 0)) {
        unsigned l, cat = sps->ChromaArrayType, nl = s->type == 0 ? 2u : 1u;
        int hr_c = sps->high_precision_offsets ? 1 << (sps->bd_c - 1) : 128;
        int sh_y = sps->high_precision_offsets ? 0 : (int)sps->bd_y - 8, sh_c = sps->high_precision_offsets ? 0 : (int)sps->bd_c - 8;
        s->wp_on = 1;
        s->wp_log2[0] = (int)chd_ue(b);
        s->wp_log2[1] = s->wp_log2[0];
        if (cat) s->wp_log2[1] += chd_se(b);
        if (s->wp_log2[0] > 7 || s->wp_log2[1] < 0 || s->wp_log2[1] > 7) return -1;
        for (l = 0; l < nl; l++) {
          uint8_t lf[16] = {0}, cf[16] = {0};
          for (i2 = 0; i2 < s->num_ref[l]; i2++) lf[i2] = (uint8_t)chd_u(b, 1);
          if (cat) for (i2 = 0; i2 < s->num_ref[l]; i2++) cf[i2] = (uint8_t)chd_u(b, 1);
          for (i2 = 0; i2 < s->num_ref[l]; i2++) {
            unsigned j;
            s->wp_w[l][i2][0] = (int16_t)(1 << s->wp_log2[0]); s->wp_o[l][i2][0] = 0;
            if (lf[i2]) {
              int dw = chd_se(b), of = chd_se(b);
              s->wp_w[l][i2][0] = (int16_t)((1 << s->wp_log2[0]) + dw);
              s->wp_o[l][i2][0] = (int16_t)(of * (1 << sh_y));
            }
            for (j = 1; j < 3; j++) { s->wp_w[l][i2][j] = (int16_t)(1 << s->wp_log2[1]); s->wp_o[l][i2][j] = 0; }
            if (cf[i2]) for (j = 1; j < 3; j++) {
                int dw = chd_se(b), dof = chd_se(b), w = (1 << s->wp_log2[1]) + dw, o;
                o = hr_c + dof - ((hr_c * w) >> s->wp_log2[1]);
                if (o < -hr_c) o = -hr_c;
                if (o > hr_c - 1) o = hr_c - 1;
                s->wp_w[l][i2][j] = (int16_t)w; s->wp_o[l][i2][j] = (int16_t)(o * (1 << sh_c));
              }
          }
        }
      }
      s->max_merge = 5 - chd_ue(b);
      if (s->max_merge < 1 || s->max_merge > 5) return -1;
    }
    s->qp_delta = chd_se(b);
    if (pps->slice_chroma_qp_offsets_present) { s->cb_off = chd_se(b); s->cr_off = chd_se(b); }
    if (pps->chroma_qp_offset_list) s->cu_chroma_qp_offset_enabled = chd_u(b, 1);
    {
      unsigned override = 0;
      s->deblock_disabled = pps->deblocking_disabled; s->beta_div2 = pps->beta_offset_div2; s->tc_div2 = pps->tc_offset_div2;
      if (pps->deblocking_override) override = chd_u(b, 1);
      if (override) {
        s->deblock_disabled = chd_u(b, 1);
        if (!s->deblock_disabled) { s->beta_div2 = chd_se(b); s->tc_div2 = chd_se(b); }
      }
    }
    s->lf_across_slices = pps->lf_across_slices;
    if (pps->lf_across_slices && (s->sao_luma || s->sao_chroma || !s->deblock_disabled)) s->lf_across_slices = chd_u(b, 1);
  }
  if (pps->tiles || pps->wpp) {
    s->num_entry = chd_ue(b);
    if (s->num_entry) {
      unsigned len = chd_ue(b) + 1;
      if (len > 32 || s->num_entry > 1u << 20) return -1;
      for (i = 0; i < s->num_entry; i++) chd_u(b, len);
    }
  }
  if (pps->slice_header_ext) { unsigned n = chd_ue(b); while (n-- && !b->err) chd_u(b, 8); }
  chd_u(b, 1);
  while (b->pos & 7) chd_u(b, 1);
  if (b->err || s->qp_delta < -128 || s->qp_delta > 128 ||
      pps->init_qp + s->qp_delta < -6 * ((int)sps->bd_y - 8) || pps->init_qp + s->qp_delta > 51 ||
      s->cb_off < -12 || s->cb_off > 12 || s->cr_off < -12 || s->cr_off > 12 ||
      s->beta_div2 < -6 || s->beta_div2 > 6 || s->tc_div2 < -6 || s->tc_div2 > 6) return -1;
  s->data_pos = b->pos >> 3;
  s->valid = 1;
  *sps_out = sps; *pps_out = pps;
  return 0;
}

/* ---- CABAC ---- */
enum {
  CHD_C_SAO_MERGE = 0, CHD_C_SAO_TYPE = 1, CHD_C_SPLIT = 2, CHD_C_TQB = 5, CHD_C_PART = 6, CHD_C_PREV_INTRA = 7,
  CHD_C_CHROMA_MODE = 8, CHD_C_QPD = 9, CHD_C_TSPLIT = 11, CHD_C_CBF_Y = 14, CHD_C_CBF_C = 16, CHD_C_TS = 21,
  CHD_C_LAST_X = 23, CHD_C_LAST_Y = 41, CHD_C_CSBF = 59, CHD_C_SIG = 63, CHD_C_G1 = 107, CHD_C_G2 = 131,
  CHD_C_CQP_FLAG = 137, CHD_C_CQP_IDX = 138, CHD_C_RES_SCALE = 139, CHD_C_RES_SIGN = 147, CHD_C_COUNT_I = 149,
  CHD_C_SKIP = 149, CHD_C_PREDMODE = 152, CHD_C_PARTX = 153, CHD_C_MERGE_FLAG = 156, CHD_C_MERGE_IDX = 157, CHD_C_IPI = 158,
  CHD_C_REFIDX = 163, CHD_C_MVP = 165, CHD_C_RQT = 166, CHD_C_MVD0 = 167, CHD_C_MVD1 = 168, CHD_C_COUNT = 169
};

static const uint8_t chd_ctx_init_i[CHD_C_COUNT_I] = {
  153, 200, 139, 141, 157, 154, 184, 184, 63, 154, 154, 153, 138, 138, 111, 141, 94, 138, 182, 154, 154, 139, 139,
  110, 110, 124, 125, 140, 153, 125, 127, 140, 109, 111, 143, 127, 111, 79, 108, 123, 63,
  110, 110, 124, 125, 140, 153, 125, 127, 140, 109, 111, 143, 127, 111, 79, 108, 123, 63,
  91, 171, 134, 141,
  111, 111, 125, 110, 110, 94, 124, 108, 124, 107, 125, 141, 179, 153, 125, 107, 125, 141, 179, 153, 125, 107, 125, 141, 179, 153, 125,
  140, 139, 182, 182, 152, 136, 152, 136, 153, 136, 139, 111, 136, 139, 111, 141, 111,
  140, 92, 137, 138, 140, 152, 138, 139, 153, 74, 149, 92, 139, 107, 122, 152, 140, 179, 166, 182, 140, 227, 122, 197,
  138, 153, 136, 167, 152, 152,
  154, 154, 154, 154, 154, 154, 154, 154, 154, 154, 154, 154
};

typedef struct {
  const uint8_t *p; size_t n, pos; /* pos in bytes */
  unsigned range, offset;
  int bits_left; unsigned cur;
  uint8_t st[CHD_C_COUNT]; /* (state<<1)|mps */
  uint8_t stat_coeff[4];
  int err;
} chd_cabac;

static inline unsigned chd_cabac_bit(chd_cabac *c)
{
  if (c->bits_left == 0) {
    if (c->pos >= c->n) { c->err = 1; c->cur = 0; }
    else c->cur = c->p[c->pos];
    c->pos++;
    c->bits_left = 8;
  }
  c->bits_left--;
  return (c->cur >> c->bits_left) & 1u;
}

static void chd_cabac_start(chd_cabac *c, const uint8_t *p, size_t n, size_t pos)
{
  int i;
  c->p = p; c->n = n; c->pos = pos; c->bits_left = 0; c->cur = 0; c->range = 510; c->offset = 0; c->err = 0;
  for (i = 0; i < 9; i++) c->offset = (c->offset << 1) | chd_cabac_bit(c);
}

/* initValue of context i for initType t (0 = I, 1 = P, 2 = B), H.265 tables 9-5 to 9-37 */
static unsigned chd_init_value(unsigned t, unsigned i)
{
  static const uint8_t last_p[18] = {125, 110, 94, 110, 95, 79, 125, 111, 110, 78, 110, 111, 111, 95, 94, 108, 123, 108};
  static const uint8_t last_b[18] = {125, 110, 124, 110, 95, 94, 125, 111, 111, 79, 125, 126, 111, 111, 79, 108, 123, 93};
  static const uint8_t sig_p[42] = {155, 154, 139, 153, 139, 123, 123, 63, 153, 166, 183, 140, 136, 153, 154, 166, 183, 140, 136, 153, 154, 166, 183, 140, 136, 153, 154,
                                    170, 153, 123, 123, 107, 121, 107, 121, 167, 151, 183, 140, 151, 183, 140};
  static const uint8_t sig_b[42] = {170, 154, 139, 153, 139, 123, 123, 63, 124, 166, 183, 140, 136, 153, 154, 166, 183, 140, 136, 153, 154, 166, 183, 140, 136, 153, 154,
                                    170, 153, 138, 138, 122, 121, 122, 121, 167, 151, 183, 140, 151, 183, 140};
  static const uint8_t g1_p[24] = {154, 196, 196, 167, 154, 152, 167, 182, 182, 134, 149, 136, 153, 121, 136, 137, 169, 194, 166, 167, 154, 167, 137, 182};
  static const uint8_t g1_b[24] = {154, 196, 167, 167, 154, 152, 167, 182, 182, 134, 149, 136, 153, 121, 136, 122, 169, 208, 166, 167, 154, 152, 167, 182};
  static const uint8_t g2_p[6] = {107, 167, 91, 122, 107, 167}, g2_b[6] = {107, 167, 91, 107, 107, 167};
  static const uint8_t tsp[3] = {124, 138, 94}, tsb[3] = {224, 167, 122}, cbc_p[5] = {149, 107, 167, 154, 154}, cbc_b[5] = {149, 92, 167, 154, 154};
  static const uint8_t spl[3] = {107, 139, 126}, skp[3] = {197, 185, 201}, ipi[5] = {95, 79, 63, 31, 31}, cg[4] = {121, 140, 61, 154};
  unsigned p = t == 1;
  if (t == 0) return i < CHD_C_COUNT_I ? chd_ctx_init_i[i] : 154;
  if (i < 2) return i == 0 ? 153 : (p ? 185 : 160);
  if (i < 5) return spl[i - 2];
  if (i == 5 || i == 6) return 154;
  if (i == 7) return p ? 154 : 183;
  if (i == 8) return 152;
  if (i < 11) return 154;
  if (i < 14) return p ? tsp[i - 11] : tsb[i - 11];
  if (i < 16) return i == 14 ? 153 : 111;
  if (i < 21) return p ? cbc_p[i - 16] : cbc_b[i - 16];
  if (i < 23) return 139;
  if (i < 41) return p ? last_p[i - 23] : last_b[i - 23];
  if (i < 59) return p ? last_p[i - 41] : last_b[i - 41];
  if (i < 63) return cg[i - 59];
  if (i < 105) return p ? sig_p[i - 63] : sig_b[i - 63];
  if (i < 107) return i == 105 ? 141 : 111;
  if (i < 131) return p ? g1_p[i - 107] : g1_b[i - 107];
  if (i < 137) return p ? g2_p[i - 131] : g2_b[i - 131];
  if (i < 149) return 154;
  if (i < 152) return skp[i - 149];
  if (i == 152) return p ? 149 : 134;
  if (i < 156) return i == 153 ? 139 : 154;
  if (i == 156) return p ? 110 : 154;
  if (i == 157) return p ? 122 : 137;
  if (i < 163) return ipi[i - 158];
  if (i < 165) return 153;
  if (i == 165) return 168;
  if (i == 166) return 79;
  if (i == 167) return p ? 140 : 169;
  return 198;
}

static void chd_cabac_init_ctx(chd_cabac *c, int slice_qp, unsigned init_type)
{
  int i, qp = slice_qp < 0 ? 0 : slice_qp > 51 ? 51 : slice_qp;
  for (i = 0; i < CHD_C_COUNT; i++) {
    int iv = (int)chd_init_value(init_type, (unsigned)i), m = (iv >> 4) * 5 - 45, n = ((iv & 15) << 3) - 16;
    int pre = ((m * qp) >> 4) + n;
    if (pre < 1) pre = 1;
    if (pre > 126) pre = 126;
    c->st[i] = (uint8_t)(pre <= 63 ? (63 - pre) << 1 : (((pre - 64) << 1) | 1));
  }
  memset(c->stat_coeff, 0, sizeof c->stat_coeff);
}

static inline unsigned chd_dec(chd_cabac *c, int ctx)
{
  unsigned s = c->st[ctx] >> 1, mps = c->st[ctx] & 1, lps = cats_hevc__lps[s][(c->range >> 6) & 3], bin;
  c->range -= lps;
  if (c->offset >= c->range) {
    bin = !mps; c->offset -= c->range; c->range = lps;
    if (s == 0) mps = 1 - mps;
    s = cats_hevc__next_lps[s];
  } else {
    bin = mps;
    if (s < 62) s++;
  }
  c->st[ctx] = (uint8_t)((s << 1) | mps);
  while (c->range < 256) { c->range <<= 1; c->offset = (c->offset << 1) | chd_cabac_bit(c); }
  return bin;
}

static inline unsigned chd_bypass(chd_cabac *c)
{
  c->offset = (c->offset << 1) | chd_cabac_bit(c);
  if (c->offset >= c->range) { c->offset -= c->range; return 1; }
  return 0;
}

static inline unsigned chd_bypass_n(chd_cabac *c, unsigned n)
{
  unsigned v = 0;
  while (n--) v = (v << 1) | chd_bypass(c);
  return v;
}

static inline unsigned chd_terminate(chd_cabac *c)
{
  c->range -= 2;
  if (c->offset >= c->range) return 1;
  while (c->range < 256) { c->range <<= 1; c->offset = (c->offset << 1) | chd_cabac_bit(c); }
  return 0;
}

/* After a terminating bin equal to 1 the arithmetic decoder has already consumed the final '1' bit of the flush;
 * only the zero alignment bits remain. */
static void chd_cabac_finish(chd_cabac *c)
{
  c->bits_left = 0;
}


typedef struct { uint8_t type, cls; int16_t off[4]; } chd_sao;

/* motion data of one 4x4 luma unit; ref < 0 means the list is unused (intra when both are) */
typedef struct { int16_t mv[2][2]; int32_t poc[2]; int8_t ref[2]; uint8_t lt; } chd_mf;

/* a decoded picture held in the DPB */
typedef struct {
  uint16_t *pl[3]; chd_mf *mf;
  unsigned pw[3], ph[3], stride[3];
  unsigned fmt, bdy, bdc, width, height, crop_l, crop_t, has_colour, full_range, matrix;
  int poc, ref, out, used; /* ref: 0 unused, 1 short-term, 2 long-term */
  unsigned cvs;
} chd_pic;

/* ---- decoder state ---- */
typedef struct {
  const chd_sps *sps; const chd_pps *pps; chd_slice sl;
  chd_cabac cb;
  uint16_t *pl[3]; unsigned pw[3], ph[3], stride[3]; /* plane geometry */
  unsigned ctb, ctbs_w, ctbs_h, minw, minh; /* minw/minh: 4x4 unit grid */
  unsigned subw, subh; /* chroma subsampling shifts */
  uint16_t *cus;        /* slice index + 1 of the CU covering each 4x4 unit */
  uint16_t *done_slice; /* [minw*minh] slice index + 1 once reconstructed */
  uint8_t *ipm;          /* luma intra mode per 4x4 */
  uint8_t *ctdepth;      /* coding quadtree depth per 4x4 */
  int8_t *qp;            /* QpY per 4x4 */
  uint8_t *flags;        /* bit0 TU edge left, bit1 TU edge top, bit2 CU edge left, bit3 CU edge top, bit4 bypass/pcm-nofilter */
  uint16_t *ctb_slice;   /* per CTB: slice index (increasing) for deblock/SAO parameters */
  chd_sao *sao;         /* per CTB * 3 */
  chd_slice *slices; unsigned nslices, slices_cap, cur_slice, slice_addr_rs, ctb_addr;
  int slice_qp, qg_pred;
  /* per-CU / per-TU state */
  int qp_y, qp_prev, cu_qp_delta_val, is_cu_qp_delta_coded, is_cu_chroma_qp_offset_coded, cu_qp_off_cb, cu_qp_off_cr;
  int cu_transquant_bypass, qg_x, qg_y, cu_pcm;
  unsigned qg_log2;
  uint8_t cur_ipm[4], cur_chroma_mode[4]; int cur_part_nxn;
  int32_t coef[32 * 32]; int32_t res[32 * 32]; int32_t tmp[32 * 32];
  uint16_t ref[2][3 * 64 + 8];
  chd_mf *mf; uint8_t *aux; /* aux: bit0 cu_skip_flag, bit1 luma TU has coefficients */
  chd_pic *rp[2][16]; int rpoc[2][16]; uint8_t rlt[2][16]; int cur_poc, no_backward; chd_pic *colpic;
  int cur_inter, cur_part;
  int16_t mcp[2][64 * 64];
  chd_cabac saved_cb, wpp_cb; int have_saved;
  uint8_t scan_tab[3][4][64][2]; /* scan, log2 size, coefficient, coordinate */
  int err;
} chd_ctx;

static void chd_init_tables(chd_ctx *d)
{
  unsigned lg, i, x, y;
  for (lg = 0; lg < 4; lg++) {
    unsigned blk = 1u << lg, n = 0;
    int xx = 0, yy = 0;
    while (n < blk * blk) {
      while (yy >= 0) {
        if ((unsigned)xx < blk && (unsigned)yy < blk) { d->scan_tab[0][lg][n][0] = (uint8_t)xx; d->scan_tab[0][lg][n][1] = (uint8_t)yy; n++; }
        yy--; xx++;
      }
      yy = xx; xx = 0;
    }
    for (i = 0; i < blk * blk; i++) {
      x = i % blk; y = i / blk;
      d->scan_tab[1][lg][i][0] = (uint8_t)x; d->scan_tab[1][lg][i][1] = (uint8_t)y;
      d->scan_tab[2][lg][i][0] = (uint8_t)y; d->scan_tab[2][lg][i][1] = (uint8_t)x;
    }
  }
}

/* ---- transforms ---- */
static const uint8_t chd_dct_u[32] = {64, 90, 90, 90, 89, 88, 87, 85, 83, 82, 80, 78, 75, 73, 70, 67,
                                      64, 61, 57, 54, 50, 46, 43, 38, 36, 31, 25, 22, 18, 13, 9, 4};
static inline int chd_dct_m(unsigned k, unsigned n)
{
  unsigned m = (((2 * n + 1) * k) & 127);
  int sign = 1;
  if (m > 64) m = 128 - m;
  if (m > 32) { sign = -1; m = 64 - m; }
  return sign * (int)chd_dct_u[m];
}
static const int8_t chd_dst_m[4][4] = {{29, 55, 74, 84}, {74, 74, 0, -74}, {84, -29, -74, 55}, {55, -84, 74, -29}};

static inline int32_t chd_clip16(int64_t v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : (int32_t)v; }

/* inverse 2-D transform of c (n x n, row-major [y*n+x]) into r */
static void chd_inv_transform(const int32_t *c, int32_t *r, int32_t *tmp, unsigned log2, int dst, unsigned bit_depth)
{
  unsigned n = 1u << log2, x, y, j, step = 32u >> log2;
  int shift2 = 20 - (int)bit_depth;
  for (x = 0; x < n; x++) {
    unsigned last = 0;
    for (j = 0; j < n; j++) if (c[j * n + x]) last = j + 1;
    for (y = 0; y < n; y++) {
      int64_t s = 0;
      for (j = 0; j < last; j++) s += (int64_t)(dst ? chd_dst_m[j][y] : chd_dct_m(j * step, y)) * c[j * n + x];
      tmp[y * n + x] = chd_clip16((s + 64) >> 7);
    }
  }
  for (y = 0; y < n; y++) {
    for (x = 0; x < n; x++) {
      int64_t s = 0;
      for (j = 0; j < n; j++) s += (int64_t)(dst ? chd_dst_m[j][x] : chd_dct_m(j * step, x)) * tmp[y * n + j];
      r[y * n + x] = (int32_t)((s + ((int64_t)1 << (shift2 - 1))) >> shift2);
    }
  }
}

static const uint8_t chd_level_scale[6] = {40, 45, 51, 57, 64, 72};
static const uint8_t chd_ctx_idx_map[16] = {0, 1, 4, 5, 2, 3, 4, 5, 6, 6, 8, 8, 7, 7, 8, 8};

/* coefficient (x,y) scaling factor m for the block */
static inline unsigned chd_scale_m(const chd_ctx *d, unsigned log2, unsigned matrix_id, unsigned x, unsigned y)
{
  const uint8_t (*sl)[6][64] = d->pps->scaling_list_present ? d->pps->sl : d->sps->sl;
  const uint8_t (*dc)[6] = d->pps->scaling_list_present ? d->pps->sl_dc : d->sps->sl_dc;
  unsigned size_id = log2 - 2, i, bx, by, ratio;
  if (size_id == 0) {
    for (i = 0; i < 16; i++) if (d->scan_tab[0][2][i][0] == x && d->scan_tab[0][2][i][1] == y) return sl[0][matrix_id][i];
    return 16;
  }
  ratio = size_id == 1 ? 1 : (size_id == 2 ? 2 : 4);
  if (size_id >= 2 && x == 0 && y == 0) return dc[size_id - 2][matrix_id];
  bx = x / ratio; by = y / ratio;
  for (i = 0; i < 64; i++) if (d->scan_tab[0][3][i][0] == bx && d->scan_tab[0][3][i][1] == by) return sl[size_id][matrix_id][i];
  return 16;
}

/* residual_coding(): parses one transform block and writes residual samples into d->res (n x n). */
static void chd_residual(chd_ctx *d, unsigned log2, unsigned cidx, unsigned pred_mode, int qp)
{
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  const chd_pps *pps = d->pps;
  unsigned n = 1u << log2, bd = cidx ? sps->bd_c : sps->bd_y;
  unsigned ts = 0, scan_idx = 0, k;
  int last_x, last_y;
  unsigned ctx_off, ctx_shift, cmax;
  unsigned last_sub, last_pos, sub_w = n >> 2;
  uint8_t csbf[8][8];
  int bypass = d->cu_transquant_bypass;
  int rdpcm_implicit = 0, sign_hidden_allowed;
  unsigned greater1_ctx = 1, nsub;
  int32_t *coef = d->coef;

  memset(coef, 0, sizeof(int32_t) * n * n);
  memset(csbf, 0, sizeof csbf);
  if (pps->transform_skip && !bypass && log2 <= pps->log2_max_ts_size) ts = chd_dec(c, CHD_C_TS + (cidx ? 1 : 0));
  if (log2 == 2 || (log2 == 3 && cidx == 0) || (log2 == 3 && sps->ChromaArrayType == 3)) {
    if (pred_mode >= 6 && pred_mode <= 14) scan_idx = 2;
    else if (pred_mode >= 22 && pred_mode <= 30) scan_idx = 1;
  }
  /* last significant coefficient position */
  if (cidx == 0) { ctx_off = 3 * (log2 - 2) + ((log2 - 1) >> 2); ctx_shift = (log2 + 1) >> 2; }
  else { ctx_off = 15; ctx_shift = log2 - 2; }
  cmax = (log2 << 1) - 1;
  for (last_x = 0; (unsigned)last_x < cmax && chd_dec(c, CHD_C_LAST_X + ctx_off + (last_x >> ctx_shift)); last_x++) {}
  for (last_y = 0; (unsigned)last_y < cmax && chd_dec(c, CHD_C_LAST_Y + ctx_off + (last_y >> ctx_shift)); last_y++) {}
  if (last_x > 3) { int nb = (last_x >> 1) - 1; last_x = (1 << nb) * (2 + (last_x & 1)) + (int)chd_bypass_n(c, nb); }
  if (last_y > 3) { int nb = (last_y >> 1) - 1; last_y = (1 << nb) * (2 + (last_y & 1)) + (int)chd_bypass_n(c, nb); }
  if (scan_idx == 2) { int t = last_x; last_x = last_y; last_y = t; }
  if ((unsigned)last_x >= n || (unsigned)last_y >= n) { d->err = 1; return; }
  /* find last sub-block and position inside */
  {
    unsigned lg_sub = log2 - 2;
    unsigned sx = (unsigned)last_x >> 2, sy = (unsigned)last_y >> 2, px = last_x & 3, py = last_y & 3;
    nsub = 1u << (2 * lg_sub);
    for (last_sub = 0; last_sub < nsub; last_sub++)
      if (d->scan_tab[scan_idx][lg_sub][last_sub][0] == sx && d->scan_tab[scan_idx][lg_sub][last_sub][1] == sy) break;
    for (last_pos = 0; last_pos < 16; last_pos++)
      if (d->scan_tab[scan_idx][2][last_pos][0] == px && d->scan_tab[scan_idx][2][last_pos][1] == py) break;
  }
  rdpcm_implicit = sps->implicit_rdpcm && (ts || bypass) && (pred_mode == 10 || pred_mode == 26);
  sign_hidden_allowed = pps->sign_hiding && !bypass && !rdpcm_implicit;
  {
    unsigned sb_type = (cidx == 0 ? 2 : 0) + ((ts || bypass) ? 1 : 0);
    int ts_ctx = sps->ts_context && (ts || bypass);
    int sub;
    for (sub = (int)last_sub; sub >= 0; sub--) {
      unsigned xs = d->scan_tab[scan_idx][log2 - 2][sub][0], ys = d->scan_tab[scan_idx][log2 - 2][sub][1];
      unsigned coded = 1, infer_dc = 0, nsig = 0, prev_csbf, first_pos = 16, last_sig = 0;
      int n_start;
      uint8_t sig_pos[16];
      unsigned abs_lvl[16], g1[16];
      int sgn_hidden;
      prev_csbf = 0;
      if (xs + 1 < sub_w) prev_csbf |= csbf[ys][xs + 1];
      if (ys + 1 < sub_w) prev_csbf |= (unsigned)csbf[ys + 1][xs] << 1;
      if ((unsigned)sub < last_sub && sub > 0) {
        unsigned inc = (prev_csbf & 1 || prev_csbf >> 1) ? 1 : 0;
        coded = chd_dec(c, CHD_C_CSBF + inc + (cidx ? 2 : 0));
        infer_dc = 1;
      }
      csbf[ys][xs] = (uint8_t)coded;
      if (!coded) continue;
      n_start = (unsigned)sub == last_sub ? (int)last_pos - 1 : 15;
      if ((unsigned)sub == last_sub) { sig_pos[nsig++] = (uint8_t)last_pos; }
      for (k = (unsigned)n_start + 1; k-- > 0;) {
        unsigned px = d->scan_tab[scan_idx][2][k][0], py = d->scan_tab[scan_idx][2][k][1];
        unsigned xc = (xs << 2) + px, yc = (ys << 2) + py, sig;
        if (k > 0 || !infer_dc) {
          unsigned sig_ctx;
          if (ts_ctx) sig_ctx = cidx == 0 ? 42 : 16;
          else if (log2 == 2) sig_ctx = chd_ctx_idx_map[(yc << 2) + xc];
          else if (xc + yc == 0) sig_ctx = 0;
          else {
            if (prev_csbf == 0) sig_ctx = (px + py == 0) ? 2 : (px + py < 3) ? 1 : 0;
            else if (prev_csbf == 1) sig_ctx = py == 0 ? 2 : py == 1 ? 1 : 0;
            else if (prev_csbf == 2) sig_ctx = px == 0 ? 2 : px == 1 ? 1 : 0;
            else sig_ctx = 2;
            if (cidx == 0) {
              if (xs + ys > 0) sig_ctx += 3;
              sig_ctx += log2 == 3 ? (scan_idx == 0 ? 9 : 15) : 21;
            } else sig_ctx += log2 == 3 ? 9 : 12;
          }
          sig = chd_dec(c, CHD_C_SIG + (cidx == 0 ? sig_ctx : 27 + sig_ctx));
          if (sig) infer_dc = 0;
        } else sig = 1; /* inferred DC of a coded sub-block */
        if (sig) sig_pos[nsig++] = (uint8_t)k;
      }
      if (!nsig) continue;
      /* greater1 / greater2 */
      {
        unsigned ctx_set = (sub > 0 && cidx == 0) ? 2 : 0, m, first_g1 = 99, n8 = nsig < 8 ? nsig : 8;
        if ((unsigned)sub != last_sub && greater1_ctx == 0) ctx_set++;
        greater1_ctx = 1;
        for (m = 0; m < nsig; m++) g1[m] = 0;
        for (m = 0; m < n8; m++) {
          g1[m] = chd_dec(c, CHD_C_G1 + (ctx_set << 2) + greater1_ctx + (cidx ? 16 : 0));
          if (g1[m]) { greater1_ctx = 0; if (first_g1 == 99) first_g1 = m; }
          else if (greater1_ctx > 0 && greater1_ctx < 3) greater1_ctx++;
        }
        for (m = 0; m < nsig; m++) abs_lvl[m] = 1 + g1[m];
        if (first_g1 != 99) abs_lvl[first_g1] += chd_dec(c, CHD_C_G2 + ctx_set + (cidx ? 4 : 0));
        last_sig = sig_pos[0]; first_pos = sig_pos[nsig - 1];
        sgn_hidden = sign_hidden_allowed && (last_sig - first_pos > 3);
        {
          unsigned nsgn = nsig - (sgn_hidden ? 1 : 0), sgn_bits, rice = 0, first_rem = 1, sum = 0;
          int32_t lvl[16];
          sgn_bits = nsgn ? chd_bypass_n(c, nsgn) << (32 - nsgn) : 0;
          if (sps->persistent_rice) rice = c->stat_coeff[sb_type] >> 2;
          for (m = 0; m < nsig; m++) {
            unsigned base = abs_lvl[m], thr = m < 8 ? (m == first_g1 ? 3 : 2) : 1;
            if (base == thr) {
              unsigned prefix = 0, rem;
              if (rice > 15) { d->err = 1; return; }
              while (prefix < 32 && chd_bypass(c)) prefix++;
              if (prefix <= 3) rem = (prefix << rice) + chd_bypass_n(c, rice);
              else {
                unsigned nb = prefix - 3 + rice;
                if (nb > 31) { d->err = 1; return; }
                rem = (((1u << (prefix - 3)) + 3 - 1) << rice) + chd_bypass_n(c, nb);
              }
              if (rem > 32768) { d->err = 1; return; }
              base += rem;
              if (sps->persistent_rice && first_rem) {
                unsigned sc = c->stat_coeff[sb_type];
                if (rem >= (3u << (sc >> 2))) c->stat_coeff[sb_type]++;
                else if (2 * rem < (1u << (sc >> 2)) && sc > 0) c->stat_coeff[sb_type]--;
              }
              first_rem = 0;
              if (base > 3 * (1u << rice)) { rice++; if (!sps->persistent_rice && rice > 4) rice = 4; }
            }
            lvl[m] = (int32_t)base;
            sum += base;
          }
          for (m = 0; m < nsig; m++) {
            int neg;
            if (m < nsgn) { neg = (int)((sgn_bits >> (31 - m)) & 1); }
            else neg = (sum & 1);
            if (neg) lvl[m] = -lvl[m];
            {
              unsigned px = d->scan_tab[scan_idx][2][sig_pos[m]][0], py = d->scan_tab[scan_idx][2][sig_pos[m]][1];
              unsigned xc = (xs << 2) + px, yc = (ys << 2) + py;
              int64_t v = lvl[m];
              if (v < -32768) v = -32768;
              if (v > 32767) v = 32767;
              coef[yc * n + xc] = (int32_t)v;
            }
          }
        }
      }
    }
  }
  /* dequantisation */
  if (!bypass) {
    int bd_shift = (int)bd + (int)log2 - 5;
    unsigned x, y, matrix_id = cidx + (d->cur_inter ? 3u : 0u);
    int use_flat = !sps->scaling_list_enabled || (ts && n > 4);
    int qper = qp / 6, qrem = qp % 6;
    for (y = 0; y < n; y++)
      for (x = 0; x < n; x++) {
        int32_t v = coef[y * n + x];
        int64_t t;
        if (!v) continue;
        t = (int64_t)v * (use_flat ? 16 : (int)chd_scale_m(d, log2, matrix_id, x, y)) * chd_level_scale[qrem];
        t = t * ((int64_t)1 << qper) + ((int64_t)1 << (bd_shift - 1));
        t >>= bd_shift;
        coef[y * n + x] = chd_clip16(t);
      }
  }
  /* residual */
  if (bypass) {
    memcpy(d->res, coef, sizeof(int32_t) * n * n);
  } else if (ts) {
    unsigned x, y; int bd_shift = 20 - (int)bd, ts_shift = 5 + (int)log2;
    for (y = 0; y < n; y++)
      for (x = 0; x < n; x++)
        d->res[y * n + x] = (int32_t)(((int64_t)coef[y * n + x] * (1LL << ts_shift) + (1LL << (bd_shift - 1))) >> bd_shift);
  } else {
    chd_inv_transform(coef, d->res, d->tmp, log2, cidx == 0 && log2 == 2 && !d->cur_inter, bd);
  }
  if (rdpcm_implicit) {
    unsigned x, y;
    if (pred_mode == 10) { for (y = 0; y < n; y++) for (x = 1; x < n; x++) d->res[y * n + x] += d->res[y * n + x - 1]; }
    else { for (y = 1; y < n; y++) for (x = 0; x < n; x++) d->res[y * n + x] += d->res[(y - 1) * n + x]; }
  }
  (void)ts;
}

/* ---- intra prediction ---- */
static const int8_t chd_ang[35] = {0, 0, 32, 26, 21, 17, 13, 9, 5, 2, 0, -2, -5, -9, -13, -17, -21, -26, -32, -26, -21, -17, -13, -9, -5, -2, 0, 2, 5, 9, 13, 17, 21, 26, 32};
static const int16_t chd_inv_ang[35] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -4096, -1638, -910, -630, -482, -390, -315, -256, -315, -390, -482, -630, -910, -1638, -4096, 0, 0, 0, 0, 0, 0, 0, 0, 0};
static const uint8_t chd_mode422[35] = {0, 1, 2, 2, 2, 2, 3, 5, 7, 8, 10, 11, 13, 15, 16, 18, 19, 20, 21, 22, 23, 23, 24, 24, 25, 25, 26, 27, 27, 28, 28, 29, 29, 30, 31};

static inline int chd_avail(const chd_ctx *d, int xl, int yl)
{
  if (xl < 0 || yl < 0 || (unsigned)xl >= d->pw[0] || (unsigned)yl >= d->ph[0]) return 0;
  if (d->pps->constrained_intra) {
    const chd_mf *m = &d->mf[(unsigned)(yl >> 2) * d->minw + (unsigned)(xl >> 2)];
    if (m->ref[0] >= 0 || m->ref[1] >= 0) return 0;
  }
  return d->done_slice[(unsigned)(yl >> 2) * d->minw + (unsigned)(xl >> 2)] == d->cur_slice + 1;
}

static inline int chd_iabs(int v) { return v < 0 ? -v : v; }
static inline int chd_clip3(int lo, int hi, int v) { return v < lo ? lo : v > hi ? hi : v; }

static inline int32_t chd_clip_pix(int32_t v, unsigned bd) { int32_t m = (1 << bd) - 1; return v < 0 ? 0 : v > m ? m : v; }

/* predicts an nxn block of component cidx at component position (x0,y0) directly into the picture */
static void chd_intra_pred(chd_ctx *d, unsigned cidx, int x0, int y0, unsigned log2, unsigned mode)
{
  const chd_sps *sps = d->sps;
  unsigned n = 1u << log2, bd = cidx ? sps->bd_c : sps->bd_y, sw = cidx ? d->subw : 0, sh = cidx ? d->subh : 0;
  unsigned stride = d->stride[cidx], i, x, y, total = 4 * n + 1;
  uint16_t *pl = d->pl[cidx];
  int32_t lin[4 * 32 + 1], flt[4 * 32 + 1];
  uint8_t av[4 * 32 + 1];
  unsigned ux = 4u >> sw, uy = 4u >> sh;
  int any = 0;
  int32_t *p = lin;
  /* gather: lin[0..2n-1] left column bottom->top, lin[2n] corner, lin[2n+1..4n] top row */
  for (i = 0; i < 2 * n; i += uy) {
    int yy = y0 + (int)(2 * n - 1 - i) - (int)(uy - 1);
    int ok = chd_avail(d, (x0 - 1) * (1 << sw), yy * (1 << sh));
    unsigned j;
    for (j = 0; j < uy; j++) {
      unsigned idx = i + j; /* idx counts from the bottom: sample row = y0 + 2n-1-idx */
      av[idx] = (uint8_t)ok;
      if (ok) p[idx] = pl[(unsigned)(y0 + (int)(2 * n - 1 - idx)) * stride + (unsigned)(x0 - 1)];
    }
    any |= ok;
  }
  av[2 * n] = (uint8_t)chd_avail(d, (x0 - 1) * (1 << sw), (y0 - 1) * (1 << sh));
  if (av[2 * n]) { p[2 * n] = pl[(unsigned)(y0 - 1) * stride + (unsigned)(x0 - 1)]; any = 1; }
  for (i = 0; i < 2 * n; i += ux) {
    int ok = chd_avail(d, (x0 + (int)i) << sw, (y0 - 1) * (1 << sh));
    unsigned j;
    for (j = 0; j < ux; j++) {
      av[2 * n + 1 + i + j] = (uint8_t)ok;
      if (ok) p[2 * n + 1 + i + j] = pl[(unsigned)(y0 - 1) * stride + (unsigned)(x0 + (int)(i + j))];
    }
    any |= ok;
  }
  if (!any) { for (i = 0; i < total; i++) p[i] = 1 << (bd - 1); }
  else {
    if (!av[0]) {
      for (i = 1; i < total; i++) if (av[i]) { p[0] = p[i]; break; }
    }
    for (i = 1; i < total; i++) if (!av[i]) p[i] = p[i - 1];
  }
  /* filtering of neighbouring samples */
  if ((cidx == 0 || sps->ChromaArrayType == 3) && !sps->intra_smoothing_disabled && mode != 1 && n != 4) {
    int mind = (int)(mode > 26 ? mode - 26 : 26 - mode), m2 = (int)(mode > 10 ? mode - 10 : 10 - mode);
    int thr = n == 8 ? 7 : n == 16 ? 1 : 0;
    if (m2 < mind) mind = m2;
    if (mind > thr) {
      int strong = 0;
      if (sps->strong_intra && cidx == 0 && n == 32) {
        int c = lin[2 * n], l = lin[0], t = lin[4 * n], lim = 1 << (bd - 5);
        {
          int pl_mid = lin[2 * n - 32], pt_mid = lin[2 * n + 32];
          int a = c + l - 2 * pl_mid, b = c + t - 2 * pt_mid;
          strong = (a < 0 ? -a : a) < lim && (b < 0 ? -b : b) < lim;
        }
      }
      if (strong) {
        int c = lin[2 * n], l = lin[0], t = lin[4 * n];
        flt[2 * n] = c; flt[0] = l; flt[4 * n] = t;
        for (i = 0; i < 63; i++) {
          flt[2 * n - 1 - i] = ((63 - (int)i) * c + ((int)i + 1) * l + 32) >> 6;
          flt[2 * n + 1 + i] = ((63 - (int)i) * c + ((int)i + 1) * t + 32) >> 6;
        }
      } else {
        flt[0] = lin[0]; flt[total - 1] = lin[total - 1];
        for (i = 1; i + 1 < total; i++) flt[i] = (lin[i - 1] + 2 * lin[i] + lin[i + 1] + 2) >> 2;
      }
      memcpy(lin, flt, sizeof(int32_t) * total);
    }
  }
#define CHD_L(yy) lin[2 * n - 1 - (yy)] /* p[-1][yy], yy >= -1 */
#define CHD_T(xx) lin[2 * n + 1 + (xx)] /* p[xx][-1], xx >= -1 */
  {
    uint16_t *dst = pl + (unsigned)y0 * stride + (unsigned)x0;
    int edge = cidx == 0 && n < 32;
    if (mode == 0) {
      for (y = 0; y < n; y++)
        for (x = 0; x < n; x++)
          dst[y * stride + x] = (uint16_t)(((n - 1 - x) * CHD_L((int)y) + (x + 1) * CHD_T((int)n) + (n - 1 - y) * CHD_T((int)x) + (y + 1) * CHD_L((int)n) + n) >> (log2 + 1));
    } else if (mode == 1) {
      int dc = (int)n;
      for (i = 0; i < n; i++) dc += CHD_T((int)i) + CHD_L((int)i);
      dc >>= (log2 + 1);
      for (y = 0; y < n; y++) for (x = 0; x < n; x++) dst[y * stride + x] = (uint16_t)dc;
      if (edge) {
        dst[0] = (uint16_t)((CHD_L(0) + 2 * dc + CHD_T(0) + 2) >> 2);
        for (x = 1; x < n; x++) dst[x] = (uint16_t)((CHD_T((int)x) + 3 * dc + 2) >> 2);
        for (y = 1; y < n; y++) dst[y * stride] = (uint16_t)((CHD_L((int)y) + 3 * dc + 2) >> 2);
      }
    } else {
      int ang = chd_ang[mode], ref_buf[3 * 32 + 2], *ref = ref_buf + 32;
      int no_edge = sps->implicit_rdpcm && d->cu_transquant_bypass;
      if (mode >= 18) {
        for (x = 0; x <= n; x++) ref[x] = CHD_T((int)x - 1);
        if (ang < 0) {
          int last = ((int)n * ang) >> 5;
          if (last < -1) for (int xx = last; xx <= -1; xx++) ref[xx] = CHD_L(-1 + ((xx * chd_inv_ang[mode] + 128) >> 8));
        } else for (x = n + 1; x <= 2 * n; x++) ref[x] = CHD_T((int)x - 1);
        for (y = 0; y < n; y++) {
          int idx = (((int)y + 1) * ang) >> 5, fact = (((int)y + 1) * ang) & 31;
          for (x = 0; x < n; x++) {
            int v = fact ? ((32 - fact) * ref[(int)x + idx + 1] + fact * ref[(int)x + idx + 2] + 16) >> 5 : ref[(int)x + idx + 1];
            dst[y * stride + x] = (uint16_t)v;
          }
        }
        if (mode == 26 && edge && !no_edge)
          for (y = 0; y < n; y++) dst[y * stride] = (uint16_t)chd_clip_pix(CHD_T(0) + ((CHD_L((int)y) - CHD_L(-1)) >> 1), bd);
      } else {
        for (x = 0; x <= n; x++) ref[x] = CHD_L((int)x - 1);
        if (ang < 0) {
          int last = ((int)n * ang) >> 5;
          if (last < -1) for (int xx = last; xx <= -1; xx++) ref[xx] = CHD_T(-1 + ((xx * chd_inv_ang[mode] + 128) >> 8));
        } else for (x = n + 1; x <= 2 * n; x++) ref[x] = CHD_L((int)x - 1);
        for (x = 0; x < n; x++) {
          int idx = (((int)x + 1) * ang) >> 5, fact = (((int)x + 1) * ang) & 31;
          for (y = 0; y < n; y++) {
            int v = fact ? ((32 - fact) * ref[(int)y + idx + 1] + fact * ref[(int)y + idx + 2] + 16) >> 5 : ref[(int)y + idx + 1];
            dst[y * stride + x] = (uint16_t)v;
          }
        }
        if (mode == 10 && edge && !no_edge)
          for (x = 0; x < n; x++) dst[x] = (uint16_t)chd_clip_pix(CHD_L(0) + ((CHD_T((int)x) - CHD_T(-1)) >> 1), bd);
      }
    }
  }
#undef CHD_L
#undef CHD_T
}

static void chd_add_residual(chd_ctx *d, unsigned cidx, int x0, int y0, unsigned log2)
{
  unsigned n = 1u << log2, x, y, stride = d->stride[cidx], bd = cidx ? d->sps->bd_c : d->sps->bd_y;
  uint16_t *dst = d->pl[cidx] + (unsigned)y0 * stride + (unsigned)x0;
  for (y = 0; y < n; y++)
    for (x = 0; x < n; x++) dst[y * stride + x] = (uint16_t)chd_clip_pix((int32_t)dst[y * stride + x] + d->res[y * n + x], bd);
}

/* ---- coding tree ---- */
static const uint8_t chd_qpc_tab[14] = {29, 30, 31, 32, 33, 33, 34, 34, 35, 35, 36, 36, 37, 37};

static inline int chd_chroma_qp(const chd_ctx *d, unsigned cidx)
{
  const chd_sps *sps = d->sps;
  int off = cidx == 1 ? d->pps->cb_qp_offset + d->sl.cb_off + d->cu_qp_off_cb : d->pps->cr_qp_offset + d->sl.cr_off + d->cu_qp_off_cr;
  int bdoff = 6 * ((int)sps->bd_c - 8), qpi = d->qp_y + off, qpc;
  if (qpi < -bdoff) qpi = -bdoff;
  if (qpi > 57) qpi = 57;
  if (sps->ChromaArrayType == 1) qpc = qpi < 30 ? qpi : qpi >= 44 ? qpi - 6 : chd_qpc_tab[qpi - 30];
  else qpc = qpi < 51 ? qpi : 51;
  return qpc + bdoff;
}

static inline int chd_cu_avail(const chd_ctx *d, int xl, int yl)
{
  if (xl < 0 || yl < 0 || (unsigned)xl >= d->pw[0] || (unsigned)yl >= d->ph[0]) return 0;
  return d->cus[(unsigned)(yl >> 2) * d->minw + (unsigned)(xl >> 2)] == d->cur_slice + 1;
}

static void chd_set_map8(uint8_t *m, const chd_ctx *d, int x0, int y0, unsigned size, uint8_t v)
{
  unsigned x, y, x1 = ((unsigned)x0 + size) >> 2, y1 = ((unsigned)y0 + size) >> 2;
  for (y = (unsigned)y0 >> 2; y < y1 && y < d->minh; y++)
    for (x = (unsigned)x0 >> 2; x < x1 && x < d->minw; x++) m[y * d->minw + x] = v;
}

static void chd_mark_done(chd_ctx *d, int x0, int y0, unsigned size)
{
  unsigned x, y, x1 = ((unsigned)x0 + size) >> 2, y1 = ((unsigned)y0 + size) >> 2;
  for (y = (unsigned)y0 >> 2; y < y1 && y < d->minh; y++)
    for (x = (unsigned)x0 >> 2; x < x1 && x < d->minw; x++) d->done_slice[y * d->minw + x] = (uint16_t)(d->cur_slice + 1);
}

static void chd_mark_tu_edges(chd_ctx *d, int x0, int y0, unsigned size)
{
  unsigned i, n = size >> 2;
  for (i = 0; i < n; i++) {
    if ((unsigned)(y0 >> 2) + i < d->minh) d->flags[((unsigned)(y0 >> 2) + i) * d->minw + (unsigned)(x0 >> 2)] |= 1;
    if ((unsigned)(x0 >> 2) + i < d->minw) d->flags[(unsigned)(y0 >> 2) * d->minw + (unsigned)(x0 >> 2) + i] |= 2;
  }
}

static void chd_decode_cu_qp_delta(chd_ctx *d)
{
  chd_cabac *c = &d->cb;
  unsigned v = 0;
  int qpbd = 6 * ((int)d->sps->bd_y - 8);
  if (chd_dec(c, CHD_C_QPD)) {
    v = 1;
    while (v < 5 && chd_dec(c, CHD_C_QPD + 1)) v++;
    if (v == 5) {
      unsigned k = 0;
      while (k < 6 && chd_bypass(c)) { v += 1u << k; k++; }
      if (k >= 6) { d->err = 1; return; }
      v += chd_bypass_n(c, k);
    }
  }
  d->is_cu_qp_delta_coded = 1;
  d->cu_qp_delta_val = (int)v;
  if (v && chd_bypass(c)) d->cu_qp_delta_val = -(int)v;
  d->qp_y = ((d->qg_pred + d->cu_qp_delta_val + 52 + 2 * qpbd) % (52 + qpbd)) - qpbd;
}

static void chd_decode_cu_chroma_qp_offset(chd_ctx *d)
{
  chd_cabac *c = &d->cb;
  const chd_pps *pps = d->pps;
  if (chd_dec(c, CHD_C_CQP_FLAG)) {
    unsigned idx = 0;
    if (pps->chroma_qp_offset_list_len > 1) while (idx + 1 < pps->chroma_qp_offset_list_len && chd_dec(c, CHD_C_CQP_IDX)) idx++;
    d->cu_qp_off_cb = pps->cb_qp_offset_list[idx]; d->cu_qp_off_cr = pps->cr_qp_offset_list[idx];
  } else d->cu_qp_off_cb = d->cu_qp_off_cr = 0;
  d->is_cu_chroma_qp_offset_coded = 1;
}

static void chd_recon_block(chd_ctx *d, unsigned cidx, int x0, int y0, unsigned log2, unsigned mode, int coded)
{
  if (!d->cur_inter) chd_intra_pred(d, cidx, x0, y0, log2, mode);
  if (coded) {
    int qp = cidx == 0 ? d->qp_y + 6 * ((int)d->sps->bd_y - 8) : chd_chroma_qp(d, cidx);
    chd_residual(d, log2, cidx, d->cur_inter ? 0u : mode, qp);
    if (d->err) return;
    chd_add_residual(d, cidx, x0, y0, log2);
  }
}

static void chd_transform_unit(chd_ctx *d, int x0, int y0, int xb, int yb, unsigned log2, unsigned blk, int cbf_l, const uint8_t cb[2], const uint8_t cr[2],
                               int xcu, int ycu, unsigned log2cu)
{
  const chd_sps *sps = d->sps;
  unsigned cat = sps->ChromaArrayType, i;
  int cbf_c = 0;
  if (cat) cbf_c = cb[0] || cb[1] || cr[0] || cr[1];
  if (cbf_l || cbf_c) {
    if (d->pps->cu_qp_delta && !d->is_cu_qp_delta_coded) chd_decode_cu_qp_delta(d);
    if (d->sl.cu_chroma_qp_offset_enabled && cbf_c && !d->cu_transquant_bypass && !d->is_cu_chroma_qp_offset_coded) chd_decode_cu_chroma_qp_offset(d);
    if (d->err) return;
  }
  {
    unsigned lmode = d->ipm[(unsigned)(y0 >> 2) * d->minw + (unsigned)(x0 >> 2)];
    chd_recon_block(d, 0, x0, y0, log2, lmode, cbf_l);
    if (d->err) return;
    if (cbf_l) {
      unsigned xx, yy;
      for (yy = (unsigned)y0 >> 2; yy < ((unsigned)y0 + (1u << log2)) >> 2; yy++) for (xx = (unsigned)x0 >> 2; xx < ((unsigned)x0 + (1u << log2)) >> 2; xx++) d->aux[yy * d->minw + xx] |= 2;
    }
    chd_mark_done(d, x0, y0, 1u << log2);
    chd_mark_tu_edges(d, x0, y0, 1u << log2);
  }
  if (!cat) return;
  if (log2 > 2 || cat == 3) {
    unsigned log2c = cat == 3 ? log2 : log2 - 1, nc = 1u << log2c, t, nt = cat == 2 ? 2 : 1, c;
    unsigned part = 0;
    if (d->cur_part_nxn && cat == 3) {
      unsigned half = 1u << (log2cu - 1);
      part = (unsigned)((y0 - ycu) >= (int)half) * 2 + (unsigned)((x0 - xcu) >= (int)half);
    }
    for (c = 1; c <= 2; c++) {
      const uint8_t *cf = c == 1 ? cb : cr;
      for (t = 0; t < nt; t++) {
        unsigned m = d->cur_chroma_mode[cat == 3 ? part : 0];
        chd_recon_block(d, c, x0 >> d->subw, (y0 >> d->subh) + (int)(t * nc), log2c, m, cf[t]);
        if (d->err) return;
      }
    }
  } else if (blk == 3) {
    unsigned t, nt = cat == 2 ? 2 : 1, c;
    for (c = 1; c <= 2; c++) {
      const uint8_t *cf = c == 1 ? cb : cr;
      for (t = 0; t < nt; t++) {
        chd_recon_block(d, c, xb >> d->subw, (yb >> d->subh) + (int)(t * 4), 2, d->cur_chroma_mode[0], cf[t]);
        if (d->err) return;
      }
    }
  }
  (void)i;
}

static void chd_transform_tree(chd_ctx *d, int x0, int y0, int xb, int yb, unsigned log2, unsigned depth, unsigned blk,
                               const uint8_t pcb[2], const uint8_t pcr[2], int intra_split, unsigned max_depth,
                               int xcu, int ycu, unsigned log2cu)
{
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  unsigned cat = sps->ChromaArrayType, split;
  uint8_t cb[2] = {0, 0}, cr[2] = {0, 0};
  if (log2 <= sps->log2_max_tb && log2 > sps->log2_min_tb && depth < max_depth && !(intra_split && depth == 0))
    split = chd_dec(c, CHD_C_TSPLIT + 5 - log2);
  else split = (log2 > sps->log2_max_tb) || (intra_split && depth == 0) || (d->cur_inter && sps->max_th_depth_inter == 0 && d->cur_part != 0 && depth == 0);
  if ((log2 > 2 && cat) || cat == 3) {
    unsigned k;
    for (k = 0; k < 2; k++) {
      uint8_t *cf = k ? cr : cb;
      const uint8_t *pf = k ? pcr : pcb;
      if (depth == 0 || pf[0]) {
        cf[0] = (uint8_t)chd_dec(c, CHD_C_CBF_C + depth);
        if (cat == 2 && (!split || log2 == 3)) cf[1] = (uint8_t)chd_dec(c, CHD_C_CBF_C + depth);
      }
    }
  } else if (log2 == 2 && cat) {
    cb[0] = pcb[0]; cb[1] = pcb[1]; cr[0] = pcr[0]; cr[1] = pcr[1];
  }
  if (split) {
    unsigned h = 1u << (log2 - 1), i;
    for (i = 0; i < 4; i++)
      chd_transform_tree(d, x0 + (int)((i & 1) * h), y0 + (int)((i >> 1) * h), x0, y0, log2 - 1, depth + 1, i, cb, cr, intra_split, max_depth, xcu, ycu, log2cu);
  } else {
    int cbf_l = (d->cur_inter && depth == 0 && !(cb[0] || cb[1] || cr[0] || cr[1])) ? 1 : (int)chd_dec(c, CHD_C_CBF_Y + (depth == 0 ? 1 : 0));
    chd_transform_unit(d, x0, y0, xb, yb, log2, blk, cbf_l, cb, cr, xcu, ycu, log2cu);
  }
}

static unsigned chd_chroma_mode_from(unsigned idc, unsigned luma, const chd_sps *sps)
{
  unsigned m;
  switch (idc) { case 0: m = 0; break; case 1: m = 26; break; case 2: m = 10; break; case 3: m = 1; break; default: m = luma; }
  if (idc < 4 && m == luma) m = 34;
  if (sps->ChromaArrayType == 2) m = chd_mode422[m];
  return m;
}

static void chd_pcm_samples(chd_ctx *d, int x0, int y0, unsigned log2)
{
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  chd_br b;
  unsigned cidx, ncomp = sps->ChromaArrayType ? 3 : 1;
  chd_cabac_finish(c);
  b.p = c->p; b.n = c->n; b.pos = c->pos * 8; b.err = 0;
  for (cidx = 0; cidx < ncomp; cidx++) {
    unsigned w = (1u << log2) >> (cidx ? d->subw : 0), h = (1u << log2) >> (cidx ? d->subh : 0), x, y;
    unsigned pbd = cidx ? sps->pcm_bd_c : sps->pcm_bd_y, bd = cidx ? sps->bd_c : sps->bd_y;
    uint16_t *dst = d->pl[cidx] + (unsigned)(y0 >> (cidx ? d->subh : 0)) * d->stride[cidx] + (unsigned)(x0 >> (cidx ? d->subw : 0));
    for (y = 0; y < h; y++)
      for (x = 0; x < w; x++) dst[y * d->stride[cidx] + x] = (uint16_t)(chd_u(&b, pbd) << (bd - pbd));
  }
  if (b.err) { d->err = 1; return; }
  chd_cabac_start(c, c->p, c->n, (b.pos + 7) >> 3);
}

/* ==== inter prediction ==== */
static const int8_t chd_lfilt[4][8] = {{0, 0, 0, 64, 0, 0, 0, 0}, {-1, 4, -10, 58, 17, -5, 1, 0}, {-1, 4, -11, 40, 40, -11, 4, -1}, {0, 1, -5, 17, 58, -10, 4, -1}};
static const int8_t chd_cfilt[8][4] = {{0, 64, 0, 0}, {-2, 58, 10, -2}, {-4, 54, 16, -2}, {-6, 46, 28, -4}, {-4, 36, 36, -4}, {-4, 28, 46, -6}, {-2, 16, 54, -4}, {-2, 10, 58, -2}};

typedef struct { int16_t mv[2][2]; int8_t ref[2]; } chd_pu;

static inline chd_mf *chd_mfat(const chd_ctx *d, int x, int y) { return &d->mf[(unsigned)(y >> 2) * d->minw + (unsigned)(x >> 2)]; }
static inline int chd_mf_inter(const chd_mf *m) { return m->ref[0] >= 0 || m->ref[1] >= 0; }

static void chd_store_pu(chd_ctx *d, int x, int y, int w, int h, const chd_pu *pu)
{
  chd_mf m;
  int l, xx, yy;
  memset(&m, 0, sizeof m);
  for (l = 0; l < 2; l++) {
    m.ref[l] = pu->ref[l];
    if (pu->ref[l] >= 0) {
      m.mv[l][0] = pu->mv[l][0]; m.mv[l][1] = pu->mv[l][1];
      m.poc[l] = d->rpoc[l][pu->ref[l]];
      if (d->rlt[l][pu->ref[l]]) m.lt |= (uint8_t)(1u << l);
    }
  }
  for (yy = y >> 2; yy < (y + h) >> 2; yy++)
    for (xx = x >> 2; xx < (x + w) >> 2; xx++) d->mf[(unsigned)yy * d->minw + (unsigned)xx] = m;
}

static void chd_mark_pu_edges(chd_ctx *d, int x, int y, int w, int h)
{
  int i;
  for (i = 0; i < h >> 2; i++) d->flags[(unsigned)((y >> 2) + i) * d->minw + (unsigned)(x >> 2)] |= 32;
  for (i = 0; i < w >> 2; i++) d->flags[(unsigned)(y >> 2) * d->minw + (unsigned)((x >> 2) + i)] |= 64;
}

/* Fractional-sample interpolation of one block into 14-bit intermediate samples (8.5.3.3.3). */
static void chd_interp(const uint16_t *src, unsigned stride, int pw, int ph, int xi, int yi, int fx, int fy,
                       int w, int h, int nt, const int8_t *cx, const int8_t *cy, unsigned bd, int16_t *dst)
{
  uint16_t pad[(64 + 7) * (64 + 7)];
  int16_t tmp[(64 + 7) * 64];
  int before = nt / 2 - 1, pwid = w + nt - 1, phei = h + nt - 1, x, y, t;
  int shift1 = (int)bd - 8 < 4 ? (int)bd - 8 : 4, shift3 = 14 - (int)bd;
  for (y = 0; y < phei; y++) {
    int sy = yi - before + y;
    const uint16_t *row;
    sy = sy < 0 ? 0 : sy >= ph ? ph - 1 : sy;
    row = src + (size_t)sy * stride;
    if (xi - before >= 0 && xi - before + pwid <= pw) memcpy(pad + y * pwid, row + (xi - before), (size_t)pwid * sizeof(uint16_t));
    else for (x = 0; x < pwid; x++) { int sx = xi - before + x; sx = sx < 0 ? 0 : sx >= pw ? pw - 1 : sx; pad[y * pwid + x] = row[sx]; }
  }
  if (!fx && !fy) {
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) dst[y * w + x] = (int16_t)(pad[(y + before) * pwid + x + before] << shift3);
  } else if (!fy) {
    for (y = 0; y < h; y++)
      for (x = 0; x < w; x++) {
        int s = 0;
        for (t = 0; t < nt; t++) s += cx[t] * pad[(y + before) * pwid + x + t];
        dst[y * w + x] = (int16_t)(s >> shift1);
      }
  } else if (!fx) {
    for (y = 0; y < h; y++)
      for (x = 0; x < w; x++) {
        int s = 0;
        for (t = 0; t < nt; t++) s += cy[t] * pad[(y + t) * pwid + x + before];
        dst[y * w + x] = (int16_t)(s >> shift1);
      }
  } else {
    for (y = 0; y < phei; y++)
      for (x = 0; x < w; x++) {
        int s = 0;
        for (t = 0; t < nt; t++) s += cx[t] * pad[y * pwid + x + t];
        tmp[y * w + x] = (int16_t)(s >> shift1);
      }
    for (y = 0; y < h; y++)
      for (x = 0; x < w; x++) {
        int s = 0;
        for (t = 0; t < nt; t++) s += cy[t] * tmp[(y + t) * w + x];
        dst[y * w + x] = (int16_t)(s >> 6);
      }
  }
}

static void chd_mc_pu(chd_ctx *d, int xPb, int yPb, int w, int h, const chd_pu *pu)
{
  const chd_sps *sps = d->sps;
  unsigned c, ncomp = sps->ChromaArrayType ? 3 : 1;
  int use0 = pu->ref[0] >= 0, use1 = pu->ref[1] >= 0;
  for (c = 0; c < ncomp; c++) {
    unsigned sw = c ? d->subw : 0, sh = c ? d->subh : 0, bd = c ? sps->bd_c : sps->bd_y, stride = d->stride[c];
    int cw = w >> sw, ch = h >> sh, cxp = xPb >> sw, cyp = yPb >> sh, l, x, y, maxv = (1 << bd) - 1;
    int shift1 = 14 - (int)bd;
    uint16_t *dst = d->pl[c] + (size_t)cyp * stride + (unsigned)cxp;
    for (l = 0; l < 2; l++) {
      const chd_pic *rp;
      int mvx, mvy, xi, yi, fx, fy;
      if (pu->ref[l] < 0) continue;
      rp = d->rp[l][pu->ref[l]];
      if (!rp || !rp->pl[c]) { d->err = 1; return; }
      mvx = pu->mv[l][0]; mvy = pu->mv[l][1];
      if (!c) {
        xi = xPb + (mvx >> 2); yi = yPb + (mvy >> 2); fx = mvx & 3; fy = mvy & 3;
        chd_interp(rp->pl[0], stride, (int)d->pw[0], (int)d->ph[0], xi, yi, fx, fy, cw, ch, 8, chd_lfilt[fx], chd_lfilt[fy], bd, d->mcp[l]);
      } else {
        xi = cxp + (mvx >> (sw ? 3 : 2)); fx = sw ? (mvx & 7) : ((mvx & 3) << 1);
        yi = cyp + (mvy >> (sh ? 3 : 2)); fy = sh ? (mvy & 7) : ((mvy & 3) << 1);
        chd_interp(rp->pl[c], stride, (int)d->pw[c], (int)d->ph[c], xi, yi, fx, fy, cw, ch, 4, chd_cfilt[fx], chd_cfilt[fy], bd, d->mcp[l]);
      }
    }
    if (!d->sl.wp_on) {
      if (use0 && use1) {
        int shift2 = 15 - (int)bd, off = 1 << (shift2 - 1);
        for (y = 0; y < ch; y++)
          for (x = 0; x < cw; x++) {
            int v = (d->mcp[0][y * cw + x] + d->mcp[1][y * cw + x] + off) >> shift2;
            dst[(size_t)y * stride + (unsigned)x] = (uint16_t)(v < 0 ? 0 : v > maxv ? maxv : v);
          }
      } else {
        const int16_t *p = use0 ? d->mcp[0] : d->mcp[1];
        int off = shift1 > 0 ? 1 << (shift1 - 1) : 0;
        for (y = 0; y < ch; y++)
          for (x = 0; x < cw; x++) {
            int v = (p[y * cw + x] + off) >> shift1;
            dst[(size_t)y * stride + (unsigned)x] = (uint16_t)(v < 0 ? 0 : v > maxv ? maxv : v);
          }
      }
    } else {
      int log2wd = d->sl.wp_log2[c ? 1 : 0] + shift1;
      if (use0 && use1) {
        int w0 = d->sl.wp_w[0][pu->ref[0]][c], w1 = d->sl.wp_w[1][pu->ref[1]][c];
        int o0 = d->sl.wp_o[0][pu->ref[0]][c], o1 = d->sl.wp_o[1][pu->ref[1]][c];
        for (y = 0; y < ch; y++)
          for (x = 0; x < cw; x++) {
            int v = (d->mcp[0][y * cw + x] * w0 + d->mcp[1][y * cw + x] * w1 + ((o0 + o1 + 1) << log2wd)) >> (log2wd + 1);
            dst[(size_t)y * stride + (unsigned)x] = (uint16_t)(v < 0 ? 0 : v > maxv ? maxv : v);
          }
      } else {
        int lx = use0 ? 0 : 1, wt = d->sl.wp_w[lx][pu->ref[lx]][c], o = d->sl.wp_o[lx][pu->ref[lx]][c];
        const int16_t *p = d->mcp[lx];
        for (y = 0; y < ch; y++)
          for (x = 0; x < cw; x++) {
            int v = log2wd >= 1 ? ((p[y * cw + x] * wt + (1 << (log2wd - 1))) >> log2wd) + o : p[y * cw + x] * wt + o;
            dst[(size_t)y * stride + (unsigned)x] = (uint16_t)(v < 0 ? 0 : v > maxv ? maxv : v);
          }
      }
    }
  }
}

/* ---- motion vector prediction ---- */
static int chd_mv_scale(int mv, int td, int tb)
{
  int tx, dsf, p, v;
  td = chd_clip3(-128, 127, td); tb = chd_clip3(-128, 127, tb);
  if (!td) return mv;
  tx = (16384 + (chd_iabs(td) >> 1)) / td;
  dsf = chd_clip3(-4096, 4095, (tb * tx + 32) >> 6);
  p = dsf * mv;
  v = (p < 0 ? -1 : 1) * ((chd_iabs(p) + 127) >> 8);
  return chd_clip3(-32768, 32767, v);
}

/* temporal luma motion vector prediction at one collocated position (8.5.3.2.9) */
static int chd_col_mv(const chd_ctx *d, int x, int y, int refIdx, int X, int16_t out[2])
{
  const chd_pic *col = d->colpic;
  const chd_mf *m = &col->mf[(unsigned)(y >> 2) * d->minw + (unsigned)(x >> 2)];
  int l, colpd, curpd, cur_lt = d->rlt[X][refIdx], col_lt;
  if (!chd_mf_inter(m)) return 0;
  if (m->ref[0] < 0) l = 1;
  else if (m->ref[1] < 0) l = 0;
  else l = d->no_backward ? X : (int)d->sl.col_l0;
  col_lt = (m->lt >> l) & 1;
  if (col_lt != cur_lt) return 0;
  colpd = col->poc - m->poc[l]; curpd = d->cur_poc - d->rpoc[X][refIdx];
  if (cur_lt || colpd == curpd || !colpd) { out[0] = m->mv[l][0]; out[1] = m->mv[l][1]; }
  else { out[0] = (int16_t)chd_mv_scale(m->mv[l][0], colpd, curpd); out[1] = (int16_t)chd_mv_scale(m->mv[l][1], colpd, curpd); }
  return 1;
}

static int chd_tmvp(const chd_ctx *d, int xPb, int yPb, int nPbW, int nPbH, int refIdx, int X, int16_t out[2])
{
  int xb, yb;
  if (!d->sl.tmvp || !d->colpic || !d->colpic->mf) return 0;
  xb = xPb + nPbW; yb = yPb + nPbH;
  if ((yPb >> d->sps->log2_ctb) == (yb >> d->sps->log2_ctb) && yb < (int)d->ph[0] && xb < (int)d->pw[0])
    if (chd_col_mv(d, (xb >> 4) << 4, (yb >> 4) << 4, refIdx, X, out)) return 1;
  xb = xPb + (nPbW >> 1); yb = yPb + (nPbH >> 1);
  return chd_col_mv(d, (xb >> 4) << 4, (yb >> 4) << 4, refIdx, X, out);
}

/* availability of a neighbouring prediction block (6.4.2) */
static int chd_pb_avail(const chd_ctx *d, int xCb, int yCb, int nCbS, int nPbW, int nPbH, int partIdx, int xN, int yN)
{
  int same = xN >= xCb && yN >= yCb && xN < xCb + nCbS && yN < yCb + nCbS;
  if (same) {
    if ((nPbW << 1) == nCbS && (nPbH << 1) == nCbS && partIdx == 1 && yCb + nPbH <= yN && xCb + nPbW > xN) return 0;
  } else if (!chd_cu_avail(d, xN, yN)) return 0;
  return chd_mf_inter(chd_mfat(d, xN, yN));
}

static int chd_mf_eq(const chd_mf *a, const chd_mf *b)
{
  int l;
  for (l = 0; l < 2; l++) {
    if (a->ref[l] != b->ref[l]) return 0;
    if (a->ref[l] >= 0 && (a->mv[l][0] != b->mv[l][0] || a->mv[l][1] != b->mv[l][1])) return 0;
  }
  return 1;
}

static void chd_pu_from_mf(chd_pu *p, const chd_mf *m)
{
  int l;
  for (l = 0; l < 2; l++) {
    p->ref[l] = m->ref[l];
    p->mv[l][0] = m->ref[l] >= 0 ? m->mv[l][0] : 0; p->mv[l][1] = m->ref[l] >= 0 ? m->mv[l][1] : 0;
  }
}

static void chd_merge(chd_ctx *d, int xCb, int yCb, int nCbS, int xPb, int yPb, int nPbW, int nPbH, int partIdx, unsigned pm, unsigned idx, chd_pu *out)
{
  chd_pu list[8];
  int n = 0, max = (int)d->sl.max_merge, ow = nPbW, oh = nPbH, pml = (int)d->pps->log2_parallel_merge, x, y;
  const chd_mf *a1 = NULL, *b1 = NULL, *b0 = NULL, *a0 = NULL, *b2 = NULL;
  if (pml > 2 && nCbS == 8) { xPb = xCb; yPb = yCb; nPbW = nPbH = nCbS; partIdx = 0; pm = 0; }
#define CHD_MER(xx, yy) (((xPb >> pml) == ((xx) >> pml)) && ((yPb >> pml) == ((yy) >> pml)))
#define CHD_PBA(xx, yy) chd_pb_avail(d, xCb, yCb, nCbS, nPbW, nPbH, partIdx, (xx), (yy))
  x = xPb - 1; y = yPb + nPbH - 1;
  if (!CHD_MER(x, y) && !(partIdx == 1 && (pm == 2 || pm == 6 || pm == 7)) && CHD_PBA(x, y)) a1 = chd_mfat(d, x, y);
  x = xPb + nPbW - 1; y = yPb - 1;
  if (!CHD_MER(x, y) && !(partIdx == 1 && (pm == 1 || pm == 4 || pm == 5)) && CHD_PBA(x, y)) b1 = chd_mfat(d, x, y);
  x = xPb + nPbW; y = yPb - 1;
  if (!CHD_MER(x, y) && CHD_PBA(x, y)) b0 = chd_mfat(d, x, y);
  x = xPb - 1; y = yPb + nPbH;
  if (!CHD_MER(x, y) && CHD_PBA(x, y)) a0 = chd_mfat(d, x, y);
  x = xPb - 1; y = yPb - 1;
  if (!CHD_MER(x, y) && CHD_PBA(x, y)) b2 = chd_mfat(d, x, y);
#undef CHD_MER
#undef CHD_PBA
  if (a1) chd_pu_from_mf(&list[n++], a1);
  if (b1 && !(a1 && chd_mf_eq(a1, b1))) chd_pu_from_mf(&list[n++], b1);
  if (b0 && !(b1 && chd_mf_eq(b1, b0))) chd_pu_from_mf(&list[n++], b0);
  if (a0 && !(a1 && chd_mf_eq(a1, a0))) chd_pu_from_mf(&list[n++], a0);
  if (b2 && !(a1 && chd_mf_eq(a1, b2)) && !(b1 && chd_mf_eq(b1, b2)) && n != 4) chd_pu_from_mf(&list[n++], b2);
  if (d->sl.tmvp && d->colpic && n < 5) {
    chd_pu t;
    int av0, av1 = 0;
    memset(&t, 0, sizeof t);
    t.ref[0] = t.ref[1] = -1;
    av0 = chd_tmvp(d, xPb, yPb, nPbW, nPbH, 0, 0, t.mv[0]);
    if (d->sl.type == 0) av1 = chd_tmvp(d, xPb, yPb, nPbW, nPbH, 0, 1, t.mv[1]);
    if (av0) t.ref[0] = 0;
    if (av1) t.ref[1] = 0;
    if (!av0) t.mv[0][0] = t.mv[0][1] = 0;
    if (!av1) t.mv[1][0] = t.mv[1][1] = 0;
    if (av0 || av1) list[n++] = t;
  }
  if (d->sl.type == 0 && n > 1 && n < max) {
    static const uint8_t l0i[12] = {0, 1, 0, 2, 1, 2, 0, 3, 1, 3, 2, 3}, l1i[12] = {1, 0, 2, 0, 2, 1, 3, 0, 3, 1, 3, 2};
    int orig = n, ci = 0;
    for (;;) {
      const chd_pu *p0 = &list[l0i[ci]], *p1 = &list[l1i[ci]];
      if (p0->ref[0] >= 0 && p1->ref[1] >= 0 &&
          (d->rpoc[0][p0->ref[0]] != d->rpoc[1][p1->ref[1]] || p0->mv[0][0] != p1->mv[1][0] || p0->mv[0][1] != p1->mv[1][1])) {
        chd_pu t;
        t.ref[0] = p0->ref[0]; t.ref[1] = p1->ref[1];
        t.mv[0][0] = p0->mv[0][0]; t.mv[0][1] = p0->mv[0][1];
        t.mv[1][0] = p1->mv[1][0]; t.mv[1][1] = p1->mv[1][1];
        list[n++] = t;
      }
      ci++;
      if (ci == orig * (orig - 1) || n == max) break;
    }
  }
  {
    int zi = 0, nref = d->sl.type == 1 ? (int)d->sl.num_ref[0] : (int)(d->sl.num_ref[0] < d->sl.num_ref[1] ? d->sl.num_ref[0] : d->sl.num_ref[1]);
    while (n < max) {
      chd_pu t;
      int r = zi < nref ? zi : 0;
      memset(&t, 0, sizeof t);
      t.ref[0] = (int8_t)r; t.ref[1] = d->sl.type == 0 ? (int8_t)r : -1;
      list[n++] = t; zi++;
    }
  }
  if (idx >= (unsigned)n) idx = 0;
  *out = list[idx];
  if (out->ref[0] >= 0 && out->ref[1] >= 0 && ow + oh == 12) { out->ref[1] = -1; out->mv[1][0] = out->mv[1][1] = 0; }
}

static int chd_amvp_p1(const chd_mf *m, int X, int tpoc, int16_t mv[2])
{
  int Y = 1 - X;
  if (m->ref[X] >= 0 && m->poc[X] == tpoc) { mv[0] = m->mv[X][0]; mv[1] = m->mv[X][1]; return 1; }
  if (m->ref[Y] >= 0 && m->poc[Y] == tpoc) { mv[0] = m->mv[Y][0]; mv[1] = m->mv[Y][1]; return 1; }
  return 0;
}

static int chd_amvp_p2(const chd_ctx *d, const chd_mf *m, int X, int tpoc, int tlt, int16_t mv[2])
{
  int Y = 1 - X, l = -1;
  if (m->ref[X] >= 0 && (int)((m->lt >> X) & 1) == tlt) l = X;
  else if (m->ref[Y] >= 0 && (int)((m->lt >> Y) & 1) == tlt) l = Y;
  if (l < 0) return 0;
  mv[0] = m->mv[l][0]; mv[1] = m->mv[l][1];
  if (!tlt) {
    int td = d->cur_poc - m->poc[l], tb = d->cur_poc - tpoc;
    if (td && td != tb) { mv[0] = (int16_t)chd_mv_scale(mv[0], td, tb); mv[1] = (int16_t)chd_mv_scale(mv[1], td, tb); }
  }
  return 1;
}

static void chd_amvp(chd_ctx *d, int xCb, int yCb, int nCbS, int xPb, int yPb, int nPbW, int nPbH, int partIdx, int X, int refIdx, unsigned flag, int16_t out[2])
{
  const chd_mf *na[2] = {NULL, NULL}, *nb[3] = {NULL, NULL, NULL};
  int ax[2], ay[2], bx[3], by[3], k, tpoc = d->rpoc[X][refIdx], tlt = d->rlt[X][refIdx], fa = 0, fb = 0, scaled, cnt = 0;
  int16_t mva[2] = {0, 0}, mvb[2] = {0, 0}, list[3][2];
  ax[0] = xPb - 1; ay[0] = yPb + nPbH; ax[1] = xPb - 1; ay[1] = yPb + nPbH - 1;
  bx[0] = xPb + nPbW; by[0] = yPb - 1; bx[1] = xPb + nPbW - 1; by[1] = yPb - 1; bx[2] = xPb - 1; by[2] = yPb - 1;
  for (k = 0; k < 2; k++) if (chd_pb_avail(d, xCb, yCb, nCbS, nPbW, nPbH, partIdx, ax[k], ay[k])) na[k] = chd_mfat(d, ax[k], ay[k]);
  for (k = 0; k < 3; k++) if (chd_pb_avail(d, xCb, yCb, nCbS, nPbW, nPbH, partIdx, bx[k], by[k])) nb[k] = chd_mfat(d, bx[k], by[k]);
  scaled = na[0] != NULL || na[1] != NULL;
  for (k = 0; k < 2 && !fa; k++) if (na[k]) fa = chd_amvp_p1(na[k], X, tpoc, mva);
  for (k = 0; k < 2 && !fa; k++) if (na[k]) fa = chd_amvp_p2(d, na[k], X, tpoc, tlt, mva);
  for (k = 0; k < 3 && !fb; k++) if (nb[k]) fb = chd_amvp_p1(nb[k], X, tpoc, mvb);
  if (!scaled && fb) { mva[0] = mvb[0]; mva[1] = mvb[1]; fa = 1; }
  if (!scaled) {
    fb = 0;
    for (k = 0; k < 3 && !fb; k++) if (nb[k]) fb = chd_amvp_p2(d, nb[k], X, tpoc, tlt, mvb);
  }
  if (fa) { list[cnt][0] = mva[0]; list[cnt][1] = mva[1]; cnt++; }
  if (fb && !(fa && mva[0] == mvb[0] && mva[1] == mvb[1])) { list[cnt][0] = mvb[0]; list[cnt][1] = mvb[1]; cnt++; }
  if (cnt < 2) {
    int16_t t[2];
    if (chd_tmvp(d, xPb, yPb, nPbW, nPbH, refIdx, X, t)) { list[cnt][0] = t[0]; list[cnt][1] = t[1]; cnt++; }
  }
  while (cnt < 2) { list[cnt][0] = list[cnt][1] = 0; cnt++; }
  out[0] = list[flag][0]; out[1] = list[flag][1];
}

/* ---- prediction_unit() syntax ---- */
static void chd_mvd_parse(chd_cabac *c, int mvd[2])
{
  unsigned g0x = chd_dec(c, CHD_C_MVD0), g0y = chd_dec(c, CHD_C_MVD0), g1x = 0, g1y = 0, k;
  if (g0x) g1x = chd_dec(c, CHD_C_MVD1);
  if (g0y) g1y = chd_dec(c, CHD_C_MVD1);
  mvd[0] = mvd[1] = 0;
  for (k = 0; k < 2; k++) {
    unsigned g0 = k ? g0y : g0x, g1 = k ? g1y : g1x, v;
    if (!g0) continue;
    v = 1;
    if (g1) {
      unsigned e = 1, add = 0;
      while (e < 31 && chd_bypass(c)) { add += 1u << e; e++; }
      add += chd_bypass_n(c, e);
      v = 2 + add;
    }
    mvd[k] = chd_bypass(c) ? -(int)v : (int)v;
  }
}

static unsigned chd_ref_idx_parse(chd_cabac *c, unsigned num)
{
  unsigned r = 0, cmax = num - 1;
  if (num < 2) return 0;
  if (chd_dec(c, CHD_C_REFIDX)) {
    r = 1;
    if (cmax > 1 && chd_dec(c, CHD_C_REFIDX + 1)) {
      r = 2;
      while (r < cmax && chd_bypass(c)) r++;
    }
  }
  return r;
}

static int chd_pu_syntax(chd_ctx *d, int xCb, int yCb, int nCbS, int xPb, int yPb, int nPbW, int nPbH, int partIdx, unsigned pm, int skip, unsigned depth, chd_pu *pu)
{
  chd_cabac *c = &d->cb;
  int merge = skip ? 1 : (int)chd_dec(c, CHD_C_MERGE_FLAG);
  if (merge) {
    unsigned idx = 0;
    if (d->sl.max_merge > 1 && chd_dec(c, CHD_C_MERGE_IDX)) {
      idx = 1;
      while (idx < d->sl.max_merge - 1 && chd_bypass(c)) idx++;
    }
    chd_merge(d, xCb, yCb, nCbS, xPb, yPb, nPbW, nPbH, partIdx, pm, idx, pu);
  } else {
    unsigned idc = 0, ref[2] = {0, 0}, mvp[2] = {0, 0};
    int mvd[2][2] = {{0, 0}, {0, 0}}, X;
    if (d->sl.type == 0) {
      if (nPbW + nPbH != 12 && chd_dec(c, CHD_C_IPI + depth)) idc = 2;
      else idc = chd_dec(c, CHD_C_IPI + 4);
    }
    for (X = 0; X < 2; X++) {
      if (!(idc == 2 || idc == (unsigned)X)) continue;
      ref[X] = chd_ref_idx_parse(c, d->sl.num_ref[X]);
      if (X == 1 && d->sl.mvd_l1_zero && idc == 2) { mvd[1][0] = mvd[1][1] = 0; }
      else chd_mvd_parse(c, mvd[X]);
      mvp[X] = chd_dec(c, CHD_C_MVP);
    }
    if (c->err) return 0;
    for (X = 0; X < 2; X++) {
      if (!(idc == 2 || idc == (unsigned)X)) { pu->ref[X] = -1; pu->mv[X][0] = pu->mv[X][1] = 0; continue; }
      {
        int16_t p[2];
        chd_amvp(d, xCb, yCb, nCbS, xPb, yPb, nPbW, nPbH, partIdx, X, (int)ref[X], mvp[X], p);
        pu->ref[X] = (int8_t)ref[X];
        pu->mv[X][0] = (int16_t)(p[0] + mvd[X][0]); pu->mv[X][1] = (int16_t)(p[1] + mvd[X][1]);
      }
    }
  }
  return merge;
}

static unsigned chd_parse_part_mode(chd_ctx *d, unsigned log2)
{
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  if (chd_dec(c, CHD_C_PART)) return 0;
  if (log2 == sps->log2_min_cb) {
    if (log2 == 3) return chd_dec(c, CHD_C_PARTX) ? 1 : 2;
    if (chd_dec(c, CHD_C_PARTX)) return 1;
    return chd_dec(c, CHD_C_PARTX + 1) ? 2 : 3;
  }
  if (!sps->amp) return chd_dec(c, CHD_C_PARTX) ? 1 : 2;
  {
    unsigned hor = chd_dec(c, CHD_C_PARTX);
    if (chd_dec(c, CHD_C_PARTX + 2)) return hor ? 1 : 2;
    return hor ? (chd_bypass(c) ? 5u : 4u) : (chd_bypass(c) ? 7u : 6u);
  }
}

static void chd_inter_cu(chd_ctx *d, int x0, int y0, unsigned log2, unsigned depth, int skip)
{
  static const uint8_t geo[8][4][4] = {
    {{0, 0, 4, 4}}, {{0, 0, 4, 2}, {0, 2, 4, 2}}, {{0, 0, 2, 4}, {2, 0, 2, 4}},
    {{0, 0, 2, 2}, {2, 0, 2, 2}, {0, 2, 2, 2}, {2, 2, 2, 2}},
    {{0, 0, 4, 1}, {0, 1, 4, 3}}, {{0, 0, 4, 3}, {0, 3, 4, 1}}, {{0, 0, 1, 4}, {1, 0, 3, 4}}, {{0, 0, 3, 4}, {3, 0, 1, 4}}};
  static const uint8_t nparts[8] = {1, 2, 2, 4, 2, 2, 2, 2};
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  unsigned n = 1u << log2, part = 0, i, x, y;
  int root = 1, merge0 = 0, qpbd = 6 * ((int)sps->bd_y - 8);
  static const uint8_t z[2] = {0, 0};
  d->cur_part_nxn = 0; d->cur_inter = 1;
  d->qp_y = (d->qg_pred + d->cu_qp_delta_val + 52 + 2 * qpbd) % (52 + qpbd) - qpbd;
  chd_set_map8((uint8_t *)d->ctdepth, d, x0, y0, n, (uint8_t)depth);
  for (y = (unsigned)y0 >> 2; y < ((unsigned)y0 + n) >> 2; y++) for (x = (unsigned)x0 >> 2; x < ((unsigned)x0 + n) >> 2; x++) d->cus[y * d->minw + x] = (uint16_t)(d->cur_slice + 1);
  chd_mark_tu_edges(d, x0, y0, n);
  chd_set_map8(d->ipm, d, x0, y0, n, 1);
  if (skip) chd_set_map8(d->aux, d, x0, y0, n, 1);
  if (!skip) part = chd_parse_part_mode(d, log2);
  d->cur_part = part;
  for (i = 0; i < nparts[part]; i++) {
    chd_pu pu;
    int px = x0 + (int)(geo[part][i][0] * (n >> 2)), py = y0 + (int)(geo[part][i][1] * (n >> 2));
    int pw = (int)(geo[part][i][2] * (n >> 2)), ph = (int)(geo[part][i][3] * (n >> 2));
    int m = chd_pu_syntax(d, x0, y0, (int)n, px, py, pw, ph, (int)i, part, skip, depth, &pu);
    if (c->err || d->err) { d->err = 1; return; }
    if (i == 0) merge0 = m;
    chd_store_pu(d, px, py, pw, ph, &pu);
    chd_mark_pu_edges(d, px, py, pw, ph);
    chd_mc_pu(d, px, py, pw, ph, &pu);
    if (d->err) return;
  }
  if (skip) root = 0;
  else if (!(part == 0 && merge0)) root = (int)chd_dec(c, CHD_C_RQT);
  if (root) chd_transform_tree(d, x0, y0, x0, y0, log2, 0, 0, z, z, 0, sps->max_th_depth_inter, x0, y0, log2);
  if (d->err) return;
  chd_mark_done(d, x0, y0, n);
  chd_set_map8((uint8_t *)d->qp, d, x0, y0, n, (uint8_t)(int8_t)d->qp_y);
  d->qp_prev = d->qp_y;
  if (d->cu_transquant_bypass) {
    for (y = (unsigned)y0 >> 2; y < ((unsigned)y0 + n) >> 2; y++) for (x = (unsigned)x0 >> 2; x < ((unsigned)x0 + n) >> 2; x++) d->flags[y * d->minw + x] |= 16;
  }
  d->cur_inter = 0;
}

static void chd_coding_unit(chd_ctx *d, int x0, int y0, unsigned log2, unsigned depth)
{
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  unsigned n = 1u << log2, i, nparts = 1, part_nxn = 0, pcm = 0;
  unsigned prev_flag[4], mpm_idx[4], rem[4], chroma_idc[4], cat = sps->ChromaArrayType;
  d->cu_transquant_bypass = 0;
  if (d->pps->transquant_bypass) d->cu_transquant_bypass = (int)chd_dec(c, CHD_C_TQB);
  d->cur_inter = 0;
  if (d->sl.type != 2) {
    unsigned skip, inc = 0;
    if (chd_cu_avail(d, x0 - 1, y0) && (d->aux[(unsigned)(y0 >> 2) * d->minw + (unsigned)((x0 - 1) >> 2)] & 1)) inc++;
    if (chd_cu_avail(d, x0, y0 - 1) && (d->aux[(unsigned)((y0 - 1) >> 2) * d->minw + (unsigned)(x0 >> 2)] & 1)) inc++;
    skip = chd_dec(c, CHD_C_SKIP + inc);
    if (skip || !chd_dec(c, CHD_C_PREDMODE)) { chd_inter_cu(d, x0, y0, log2, depth, (int)skip); return; }
  }
  if (log2 == sps->log2_min_cb) { part_nxn = !chd_dec(c, CHD_C_PART); if (part_nxn && log2 <= sps->log2_min_tb) { d->err = 1; return; } }
  d->cur_part_nxn = (int)part_nxn;
  d->qp_y = (d->qg_pred + d->cu_qp_delta_val + 52 + 2 * 6 * ((int)sps->bd_y - 8)) % (52 + 6 * ((int)sps->bd_y - 8)) - 6 * ((int)sps->bd_y - 8);
  chd_set_map8((uint8_t *)d->ctdepth, d, x0, y0, n, (uint8_t)depth);
  {
    unsigned x, y;
    for (y = (unsigned)y0 >> 2; y < ((unsigned)y0 + n) >> 2; y++) for (x = (unsigned)x0 >> 2; x < ((unsigned)x0 + n) >> 2; x++) d->cus[y * d->minw + x] = (uint16_t)(d->cur_slice + 1);
  }
  chd_mark_tu_edges(d, x0, y0, n);
  if (!part_nxn && sps->pcm && log2 >= sps->log2_min_pcm && log2 <= sps->log2_max_pcm) pcm = chd_terminate(c);
  if (pcm) {
    chd_set_map8(d->ipm, d, x0, y0, n, 1);
    chd_pcm_samples(d, x0, y0, log2);
    chd_mark_done(d, x0, y0, n);
    if (sps->pcm_lf_disabled) {
      unsigned x, y;
      for (y = (unsigned)y0 >> 2; y < ((unsigned)y0 + n) >> 2; y++) for (x = (unsigned)x0 >> 2; x < ((unsigned)x0 + n) >> 2; x++) d->flags[y * d->minw + x] |= 16;
    }
  } else {
    unsigned half = n >> 1;
    nparts = part_nxn ? 4 : 1;
    for (i = 0; i < nparts; i++) prev_flag[i] = chd_dec(c, CHD_C_PREV_INTRA);
    for (i = 0; i < nparts; i++) {
      if (prev_flag[i]) { mpm_idx[i] = chd_bypass(c) ? (chd_bypass(c) ? 2u : 1u) : 0u; rem[i] = 0; }
      else { mpm_idx[i] = 0; rem[i] = chd_bypass_n(c, 5); }
      /* derive the luma mode now: later parts depend on earlier ones */
      {
        int px = x0 + (int)((i & 1) * half), py = y0 + (int)((i >> 1) * half);
        unsigned ca = 1, cb2 = 1, cand[3], mode, sz = part_nxn ? half : n;
        if (px > 0 && chd_cu_avail(d, px - 1, py)) ca = d->ipm[(unsigned)(py >> 2) * d->minw + (unsigned)((px - 1) >> 2)];
        if (py > 0 && (py & ((1 << sps->log2_ctb) - 1)) != 0 && chd_cu_avail(d, px, py - 1)) cb2 = d->ipm[(unsigned)((py - 1) >> 2) * d->minw + (unsigned)(px >> 2)];
        if (ca == cb2) {
          if (ca < 2) { cand[0] = 0; cand[1] = 1; cand[2] = 26; }
          else { cand[0] = ca; cand[1] = 2 + ((ca + 29) % 32); cand[2] = 2 + ((ca - 2 + 1) % 32); }
        } else {
          cand[0] = ca; cand[1] = cb2;
          if (ca != 0 && cb2 != 0) cand[2] = 0; else if (ca != 1 && cb2 != 1) cand[2] = 1; else cand[2] = 26;
        }
        if (prev_flag[i]) mode = cand[mpm_idx[i]];
        else {
          unsigned t;
          if (cand[0] > cand[1]) { t = cand[0]; cand[0] = cand[1]; cand[1] = t; }
          if (cand[0] > cand[2]) { t = cand[0]; cand[0] = cand[2]; cand[2] = t; }
          if (cand[1] > cand[2]) { t = cand[1]; cand[1] = cand[2]; cand[2] = t; }
          mode = rem[i];
          for (t = 0; t < 3; t++) if (mode >= cand[t]) mode++;
        }
        chd_set_map8(d->ipm, d, px, py, sz, (uint8_t)mode);
        d->cur_ipm[i] = (uint8_t)mode;
      }
    }
    if (cat) {
      unsigned nc = (cat == 3 && part_nxn) ? 4 : 1;
      for (i = 0; i < nc; i++) {
        chroma_idc[i] = chd_dec(c, CHD_C_CHROMA_MODE) ? chd_bypass_n(c, 2) : 4;
        d->cur_chroma_mode[i] = (uint8_t)chd_chroma_mode_from(chroma_idc[i], d->cur_ipm[i], sps);
      }
    }
    {
      unsigned max_depth = sps->max_th_depth_intra + (part_nxn ? 1u : 0u);
      static const uint8_t z[2] = {0, 0};
      chd_transform_tree(d, x0, y0, x0, y0, log2, 0, 0, z, z, (int)part_nxn, max_depth, x0, y0, log2);
    }
  }
  if (d->err) return;
  /* final QP of the CU */
  chd_set_map8((uint8_t *)d->qp, d, x0, y0, n, (uint8_t)(int8_t)d->qp_y);
  d->qp_prev = d->qp_y;
  if (d->cu_transquant_bypass) {
    unsigned x, y;
    for (y = (unsigned)y0 >> 2; y < ((unsigned)y0 + n) >> 2; y++) for (x = (unsigned)x0 >> 2; x < ((unsigned)x0 + n) >> 2; x++) d->flags[y * d->minw + x] |= 16;
  }
}

static void chd_sao_syntax(chd_ctx *d, unsigned rx, unsigned ry)
{
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  unsigned ctb = ry * d->ctbs_w + rx, cidx, k, merge_left = 0, merge_up = 0, ncomp = sps->ChromaArrayType ? 3 : 1;
  chd_sao *s = d->sao + ctb * 3;
  memset(s, 0, 3 * sizeof *s);
  if (rx > 0 && d->ctb_slice[ctb - 1] == d->cur_slice + 1) merge_left = chd_dec(c, CHD_C_SAO_MERGE);
  if (ry > 0 && !merge_left && d->ctb_slice[ctb - d->ctbs_w] == d->cur_slice + 1) merge_up = chd_dec(c, CHD_C_SAO_MERGE);
  if (merge_left) { memcpy(s, d->sao + (ctb - 1) * 3, 3 * sizeof *s); return; }
  if (merge_up) { memcpy(s, d->sao + (ctb - d->ctbs_w) * 3, 3 * sizeof *s); return; }
  for (cidx = 0; cidx < ncomp; cidx++) {
    unsigned bd = cidx ? sps->bd_c : sps->bd_y, cmax = (1u << ((bd < 10 ? bd : 10) - 5)) - 1;
    int scale = (int)(cidx ? d->pps->log2_sao_offset_scale_chroma : d->pps->log2_sao_offset_scale_luma);
    if (!((d->sl.sao_luma && cidx == 0) || (d->sl.sao_chroma && cidx > 0))) continue;
    if (cidx == 2) { s[2].type = s[1].type; s[2].cls = s[1].cls; }
    else {
      s[cidx].type = 0;
      if (chd_dec(c, CHD_C_SAO_TYPE)) s[cidx].type = chd_bypass(c) ? 2 : 1;
    }
    if (!s[cidx].type) continue;
    {
      int off[4];
      for (k = 0; k < 4; k++) { unsigned v = 0; while (v < cmax && chd_bypass(c)) v++; off[k] = (int)v; }
      if (s[cidx].type == 1) {
        for (k = 0; k < 4; k++) if (off[k] && chd_bypass(c)) off[k] = -off[k];
        s[cidx].cls = (uint8_t)chd_bypass_n(c, 5);
      } else {
        off[2] = -off[2]; off[3] = -off[3];
        if (cidx < 2) s[cidx].cls = (uint8_t)chd_bypass_n(c, 2);
      }
      for (k = 0; k < 4; k++) s[cidx].off[k] = (int16_t)(off[k] * (1 << scale));
    }
  }
}

static void chd_coding_quadtree(chd_ctx *d, int x0, int y0, unsigned log2, unsigned depth)
{
  chd_cabac *c = &d->cb;
  const chd_sps *sps = d->sps;
  unsigned n = 1u << log2, split;
  if ((unsigned)x0 + n <= d->pw[0] && (unsigned)y0 + n <= d->ph[0] && log2 > sps->log2_min_cb) {
    unsigned inc = 0;
    if (chd_cu_avail(d, x0 - 1, y0) && d->ctdepth[(unsigned)(y0 >> 2) * d->minw + (unsigned)((x0 - 1) >> 2)] > depth) inc++;
    if (chd_cu_avail(d, x0, y0 - 1) && d->ctdepth[(unsigned)((y0 - 1) >> 2) * d->minw + (unsigned)(x0 >> 2)] > depth) inc++;
    split = chd_dec(c, CHD_C_SPLIT + inc);
  } else split = log2 > sps->log2_min_cb;
  if (log2 >= d->qg_log2) {
    int mask = (1 << sps->log2_ctb) - 1, qa, qb;
    d->is_cu_qp_delta_coded = 0; d->cu_qp_delta_val = 0;
    qa = (x0 & mask) ? d->qp[(unsigned)(y0 >> 2) * d->minw + (unsigned)((x0 - 1) >> 2)] : d->qp_prev;
    qb = (y0 & mask) ? d->qp[(unsigned)((y0 - 1) >> 2) * d->minw + (unsigned)(x0 >> 2)] : d->qp_prev;
    d->qg_pred = (qa + qb + 1) >> 1;
  }
  if (d->sl.cu_chroma_qp_offset_enabled && log2 >= sps->log2_ctb - d->pps->diff_cu_chroma_qp_offset_depth) d->is_cu_chroma_qp_offset_coded = 0;
  if (split) {
    unsigned h = n >> 1, i;
    for (i = 0; i < 4; i++) {
      int x1 = x0 + (int)((i & 1) * h), y1 = y0 + (int)((i >> 1) * h);
      if ((unsigned)x1 < d->pw[0] && (unsigned)y1 < d->ph[0]) chd_coding_quadtree(d, x1, y1, log2 - 1, depth + 1);
      if (d->err) return;
    }
  } else chd_coding_unit(d, x0, y0, log2, depth);
}

/* decodes the slice segment data of d->sl from the unescaped NAL */
static int chd_slice_data(chd_ctx *d, const uint8_t *rbsp, size_t n)
{
  const chd_pps *pps = d->pps;
  const chd_sps *sps = d->sps;
  chd_cabac *c = &d->cb;
  unsigned total = d->ctbs_w * d->ctbs_h, addr = d->sl.address, itype;
  chd_cabac_start(c, rbsp, n, d->sl.data_pos);
  itype = d->sl.type == 2 ? 0u : d->sl.type == 1 ? (d->sl.cabac_init ? 2u : 1u) : (d->sl.cabac_init ? 1u : 2u);
  if (d->sl.dependent && d->have_saved) { memcpy(c->st, d->saved_cb.st, sizeof c->st); memcpy(c->stat_coeff, d->saved_cb.stat_coeff, 4); }
  else chd_cabac_init_ctx(c, d->slice_qp, itype);
  if (!d->sl.dependent) { d->qp_prev = d->slice_qp; d->cu_qp_off_cb = d->cu_qp_off_cr = 0; }
  d->qg_pred = d->qp_prev;
  for (;;) {
    unsigned rx = addr % d->ctbs_w, ry = addr / d->ctbs_w, end;
    if (pps->wpp && rx == 0 && addr != d->sl.address) {
      /* new substream: re-initialise the arithmetic decoder and synchronise contexts */
      unsigned ok = ry > 0 && d->ctbs_w > 1 && d->ctb_slice[(ry - 1) * d->ctbs_w + 1] == d->cur_slice + 1;
      chd_cabac_start(c, rbsp, n, c->pos);
      if (ok) { memcpy(c->st, d->wpp_cb.st, sizeof c->st); memcpy(c->stat_coeff, d->wpp_cb.stat_coeff, 4); }
      else chd_cabac_init_ctx(c, d->slice_qp, itype);
      d->qp_prev = d->slice_qp;
    } else if (pps->wpp && rx == 0 && addr == d->sl.address && ry > 0 && d->ctbs_w > 1 && d->ctb_slice[(ry - 1) * d->ctbs_w + 1] == d->cur_slice + 1) {
      memcpy(c->st, d->wpp_cb.st, sizeof c->st); memcpy(c->stat_coeff, d->wpp_cb.stat_coeff, 4);
    }
    if (d->ctb_slice[addr]) return CATS_HEVC_DEC_ERROR;
    d->ctb_slice[addr] = (uint16_t)(d->cur_slice + 1);
    if (d->sl.sao_luma || d->sl.sao_chroma) chd_sao_syntax(d, rx, ry);
    else memset(d->sao + addr * 3, 0, 3 * sizeof(chd_sao));
    chd_coding_quadtree(d, (int)(rx << sps->log2_ctb), (int)(ry << sps->log2_ctb), sps->log2_ctb, 0);
    if (d->err || c->err) return CATS_HEVC_DEC_ERROR;
    if (pps->wpp && rx == 1) { memcpy(d->wpp_cb.st, c->st, sizeof c->st); memcpy(d->wpp_cb.stat_coeff, c->stat_coeff, 4); }
    end = chd_terminate(c);
    addr++;
    if (end) break;
    if (addr >= total) return CATS_HEVC_DEC_ERROR;
    if (pps->wpp && addr % d->ctbs_w == 0) {
      if (!chd_terminate(c)) {
        return CATS_HEVC_DEC_ERROR;
      }
      chd_cabac_finish(c);
    }
  }
  memcpy(d->saved_cb.st, c->st, sizeof c->st); memcpy(d->saved_cb.stat_coeff, c->stat_coeff, 4);
  d->have_saved = 1;
  return CATS_HEVC_DEC_OK;
}

/* ---- in-loop filters ---- */
static const uint8_t chd_beta_tab[52] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 22, 24,
                                         26, 28, 30, 32, 34, 36, 38, 40, 42, 44, 46, 48, 50, 52, 54, 56, 58, 60, 62, 64};
static const uint8_t chd_tc_tab[54] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4,
                                       5, 5, 6, 6, 7, 8, 9, 10, 11, 13, 14, 16, 18, 20, 22, 24};

/* Filters one 4-sample luma edge segment. p points at q0 of line 0; step is the distance across the edge, line the distance along it. */
static void chd_luma_edge(uint16_t *q0p, ptrdiff_t step, ptrdiff_t line, int beta, int tc, int no_p, int no_q, unsigned bd)
{
  int dp0, dp3, dq0, dq3, dpq0, dpq3, dp, dq, d, i;
  int dsam0, dsam3, strong, dep, deq;
#define P(i, l) ((int)q0p[(ptrdiff_t)(l) * line - (ptrdiff_t)((i) + 1) * step])
#define Q(i, l) ((int)q0p[(ptrdiff_t)(l) * line + (ptrdiff_t)(i) * step])
  dp0 = chd_iabs(P(2, 0) - 2 * P(1, 0) + P(0, 0)); dp3 = chd_iabs(P(2, 3) - 2 * P(1, 3) + P(0, 3));
  dq0 = chd_iabs(Q(2, 0) - 2 * Q(1, 0) + Q(0, 0)); dq3 = chd_iabs(Q(2, 3) - 2 * Q(1, 3) + Q(0, 3));
  dpq0 = dp0 + dq0; dpq3 = dp3 + dq3; dp = dp0 + dp3; dq = dq0 + dq3; d = dpq0 + dpq3;
  if (d >= beta) return;
  dsam0 = 2 * dpq0 < (beta >> 2) && chd_iabs(P(3, 0) - P(0, 0)) + chd_iabs(Q(0, 0) - Q(3, 0)) < (beta >> 3) && chd_iabs(P(0, 0) - Q(0, 0)) < ((5 * tc + 1) >> 1);
  dsam3 = 2 * dpq3 < (beta >> 2) && chd_iabs(P(3, 3) - P(0, 3)) + chd_iabs(Q(0, 3) - Q(3, 3)) < (beta >> 3) && chd_iabs(P(0, 3) - Q(0, 3)) < ((5 * tc + 1) >> 1);
  strong = dsam0 && dsam3;
  dep = dp < ((beta + (beta >> 1)) >> 3); deq = dq < ((beta + (beta >> 1)) >> 3);
  for (i = 0; i < 4; i++) {
    int p0 = P(0, i), p1 = P(1, i), p2 = P(2, i), p3 = P(3, i), q0 = Q(0, i), q1 = Q(1, i), q2 = Q(2, i), q3 = Q(3, i);
    uint16_t *base = q0p + (ptrdiff_t)i * line;
    int maxv = (1 << bd) - 1;
    if (strong) {
      if (!no_p) {
        base[-1 * step] = (uint16_t)chd_clip3(p0 - 2 * tc, p0 + 2 * tc, (p2 + 2 * p1 + 2 * p0 + 2 * q0 + q1 + 4) >> 3);
        base[-2 * step] = (uint16_t)chd_clip3(p1 - 2 * tc, p1 + 2 * tc, (p2 + p1 + p0 + q0 + 2) >> 2);
        base[-3 * step] = (uint16_t)chd_clip3(p2 - 2 * tc, p2 + 2 * tc, (2 * p3 + 3 * p2 + p1 + p0 + q0 + 4) >> 3);
      }
      if (!no_q) {
        base[0] = (uint16_t)chd_clip3(q0 - 2 * tc, q0 + 2 * tc, (p1 + 2 * p0 + 2 * q0 + 2 * q1 + q2 + 4) >> 3);
        base[step] = (uint16_t)chd_clip3(q1 - 2 * tc, q1 + 2 * tc, (p0 + q0 + q1 + q2 + 2) >> 2);
        base[2 * step] = (uint16_t)chd_clip3(q2 - 2 * tc, q2 + 2 * tc, (p0 + q0 + q1 + 3 * q2 + 2 * q3 + 4) >> 3);
      }
    } else {
      int delta = (9 * (q0 - p0) - 3 * (q1 - p1) + 8) >> 4;
      if (chd_iabs(delta) < tc * 10) {
        delta = chd_clip3(-tc, tc, delta);
        if (!no_p) {
          base[-1 * step] = (uint16_t)chd_clip3(0, maxv, p0 + delta);
          if (dep) {
            int dlt = chd_clip3(-(tc >> 1), tc >> 1, (((p2 + p0 + 1) >> 1) - p1 + delta) >> 1);
            base[-2 * step] = (uint16_t)chd_clip3(0, maxv, p1 + dlt);
          }
        }
        if (!no_q) {
          base[0] = (uint16_t)chd_clip3(0, maxv, q0 - delta);
          if (deq) {
            int dlt = chd_clip3(-(tc >> 1), tc >> 1, (((q2 + q0 + 1) >> 1) - q1 - delta) >> 1);
            base[step] = (uint16_t)chd_clip3(0, maxv, q1 + dlt);
          }
        }
      }
    }
  }
#undef P
#undef Q
}

static void chd_chroma_edge(uint16_t *q0p, ptrdiff_t step, ptrdiff_t line, int count, int tc, int no_p, int no_q, unsigned bd)
{
  int i, maxv = (1 << bd) - 1;
  for (i = 0; i < count; i++) {
    uint16_t *b = q0p + (ptrdiff_t)i * line;
    int p0 = b[-step], p1 = b[-2 * step], q0 = b[0], q1 = b[step];
    int delta = chd_clip3(-tc, tc, ((((q0 - p0) * 4) + p1 - q1 + 4) >> 3));
    if (!no_p) b[-step] = (uint16_t)chd_clip3(0, maxv, p0 + delta);
    if (!no_q) b[0] = (uint16_t)chd_clip3(0, maxv, q0 - delta);
  }
}

static int chd_chroma_qpc(const chd_ctx *d, int qpi)
{
  if (d->sps->ChromaArrayType == 1) return qpi < 30 ? qpi : qpi >= 44 ? qpi - 6 : chd_qpc_tab[qpi - 30];
  return qpi < 51 ? qpi : 51;
}

static int chd_mvdiff(const int16_t a[2], const int16_t b[2]) { return chd_iabs(a[0] - b[0]) >= 4 || chd_iabs(a[1] - b[1]) >= 4; }

/* boundary strength of an edge between 4x4 units pidx and idx (8.7.2.4) */
static int chd_bs(const chd_ctx *d, unsigned idx, unsigned pidx, int tu_edge)
{
  const chd_mf *p = &d->mf[pidx], *q = &d->mf[idx];
  int np, nq;
  if (!chd_mf_inter(p) || !chd_mf_inter(q)) return 2;
  if (tu_edge && ((d->aux[pidx] | d->aux[idx]) & 2)) return 1;
  np = (p->ref[0] >= 0) + (p->ref[1] >= 0); nq = (q->ref[0] >= 0) + (q->ref[1] >= 0);
  if (np != nq) return 1;
  if (np == 1) {
    int lp = p->ref[0] >= 0 ? 0 : 1, lq = q->ref[0] >= 0 ? 0 : 1;
    if (p->poc[lp] != q->poc[lq]) return 1;
    return chd_mvdiff(p->mv[lp], q->mv[lq]);
  }
  {
    int p0 = p->poc[0], p1 = p->poc[1], q0 = q->poc[0], q1 = q->poc[1];
    if (!((p0 == q0 && p1 == q1) || (p0 == q1 && p1 == q0))) return 1;
    if (p0 != p1) {
      if (p0 == q0) return chd_mvdiff(p->mv[0], q->mv[0]) || chd_mvdiff(p->mv[1], q->mv[1]);
      return chd_mvdiff(p->mv[0], q->mv[1]) || chd_mvdiff(p->mv[1], q->mv[0]);
    }
    return (chd_mvdiff(p->mv[0], q->mv[0]) || chd_mvdiff(p->mv[1], q->mv[1])) && (chd_mvdiff(p->mv[0], q->mv[1]) || chd_mvdiff(p->mv[1], q->mv[0]));
  }
}

static void chd_deblock(chd_ctx *d)
{
  const chd_sps *sps = d->sps;
  unsigned dir, ux, uy, cat = sps->ChromaArrayType;
  for (dir = 0; dir < 2; dir++) {
    for (uy = 0; uy < d->minh; uy++) {
      for (ux = 0; ux < d->minw; ux++) {
        unsigned x = ux << 2, y = uy << 2, idx = uy * d->minw + ux, pidx;
        const chd_slice *sq;
        unsigned cq, cp;
        int qpq, qpp, qpl, beta, tc, no_p, no_q, bs;
        if (dir == 0) { if ((x & 7) || x == 0 || !(d->flags[idx] & 33)) continue; pidx = idx - 1; cp = ((y >> sps->log2_ctb) * d->ctbs_w) + ((x - 1) >> sps->log2_ctb); }
        else { if ((y & 7) || y == 0 || !(d->flags[idx] & 66)) continue; pidx = idx - d->minw; cp = (((y - 1) >> sps->log2_ctb) * d->ctbs_w) + (x >> sps->log2_ctb); }
        cq = ((y >> sps->log2_ctb) * d->ctbs_w) + (x >> sps->log2_ctb);
        sq = &d->slices[d->ctb_slice[cq] - 1];
        if (sq->deblock_disabled) continue;
        if (cp != cq && d->ctb_slice[cp] != d->ctb_slice[cq] && !sq->lf_across_slices) continue;
        bs = chd_bs(d, idx, pidx, dir == 0 ? (d->flags[idx] & 1) : (d->flags[idx] & 2));
        if (!bs) continue;
        qpq = d->qp[idx]; qpp = d->qp[pidx];
        no_p = (d->flags[pidx] & 16) != 0; no_q = (d->flags[idx] & 16) != 0;
        qpl = (qpq + qpp + 1) >> 1;
        beta = chd_beta_tab[chd_clip3(0, 51, qpl + (sq->beta_div2 * 2))] * (1 << (sps->bd_y - 8));
        tc = chd_tc_tab[chd_clip3(0, 53, qpl + 2 * (bs - 1) + (sq->tc_div2 * 2))] * (1 << (sps->bd_y - 8));
        {
          uint16_t *q0 = d->pl[0] + (size_t)y * d->stride[0] + x;
          chd_luma_edge(q0, dir == 0 ? 1 : (ptrdiff_t)d->stride[0], dir == 0 ? (ptrdiff_t)d->stride[0] : 1, beta, tc, no_p, no_q, sps->bd_y);
        }
        if (cat && bs == 2) {
          unsigned c;
          unsigned cx = x >> d->subw, cy = y >> d->subh;
          if ((dir == 0 && (cx & 7)) || (dir == 1 && (cy & 7))) continue;
          for (c = 1; c <= 2; c++) {
            int off = c == 1 ? d->pps->cb_qp_offset : d->pps->cr_qp_offset;
            int qpc = chd_chroma_qpc(d, qpl + off), ctc;
            int count = dir == 0 ? (int)(4u >> d->subh) : (int)(4u >> d->subw);
            ctc = chd_tc_tab[chd_clip3(0, 53, qpc + 2 + (sq->tc_div2 * 2))] * (1 << (sps->bd_c - 8));
            chd_chroma_edge(d->pl[c] + (size_t)cy * d->stride[c] + cx, dir == 0 ? 1 : (ptrdiff_t)d->stride[c], dir == 0 ? (ptrdiff_t)d->stride[c] : 1, count, ctc, no_p, no_q, sps->bd_c);
          }
        }
      }
    }
  }
}

static void chd_sao_apply(chd_ctx *d)
{
  const chd_sps *sps = d->sps;
  unsigned cidx, ncomp = sps->ChromaArrayType ? 3 : 1;
  unsigned rx, ry;
  for (cidx = 0; cidx < ncomp; cidx++) {
    unsigned sw = cidx ? d->subw : 0, sh = cidx ? d->subh : 0, w = d->pw[cidx], h = d->ph[cidx], stride = d->stride[cidx];
    unsigned bd = cidx ? sps->bd_c : sps->bd_y, any = 0;
    uint16_t *src, *pl = d->pl[cidx];
    for (rx = 0; rx < d->ctbs_w * d->ctbs_h; rx++) if (d->sao[rx * 3 + cidx].type) any = 1;
    if (!any) continue;
    src = (uint16_t *)malloc((size_t)stride * h * sizeof(uint16_t));
    if (!src) { d->err = 1; return; }
    memcpy(src, pl, (size_t)stride * h * sizeof(uint16_t));
    for (ry = 0; ry < d->ctbs_h; ry++)
      for (rx = 0; rx < d->ctbs_w; rx++) {
        unsigned ctb = ry * d->ctbs_w + rx;
        const chd_sao *s = &d->sao[ctb * 3 + cidx];
        unsigned cw = (1u << sps->log2_ctb) >> sw, chh = (1u << sps->log2_ctb) >> sh;
        unsigned x0 = rx * cw, y0 = ry * chh, x1 = x0 + cw < w ? x0 + cw : w, y1 = y0 + chh < h ? y0 + chh : h, x, y;
        const chd_slice *sc = &d->slices[d->ctb_slice[ctb] - 1];
        int maxv = (1 << bd) - 1;
        if (!s->type) continue;
        if (s->type == 1) {
          int table[32], k;
          unsigned shift = bd - 5;
          memset(table, 0, sizeof table);
          for (k = 0; k < 4; k++) table[(k + s->cls) & 31] = s->off[k];
          for (y = y0; y < y1; y++)
            for (x = x0; x < x1; x++) {
              if (d->flags[((y << sh) >> 2) * d->minw + ((x << sw) >> 2)] & 16) continue;
              pl[y * stride + x] = (uint16_t)chd_clip3(0, maxv, (int)src[y * stride + x] + table[src[y * stride + x] >> shift]);
            }
        } else {
          static const int8_t hp[4][2] = {{-1, 1}, {0, 0}, {-1, 1}, {1, -1}}, vp[4][2] = {{0, 0}, {-1, 1}, {-1, 1}, {-1, 1}};
          for (y = y0; y < y1; y++)
            for (x = x0; x < x1; x++) {
              int k, edge = 2, skip = 0;
              if (d->flags[((y << sh) >> 2) * d->minw + ((x << sw) >> 2)] & 16) continue;
              for (k = 0; k < 2 && !skip; k++) {
                int xn = (int)x + hp[s->cls][k], yn = (int)y + vp[s->cls][k];
                int a = src[y * stride + x], b;
                if (xn < 0 || yn < 0 || (unsigned)xn >= w || (unsigned)yn >= h) { skip = 1; break; }
                {
                  unsigned cn = ((unsigned)(yn << sh) >> sps->log2_ctb) * d->ctbs_w + ((unsigned)(xn << sw) >> sps->log2_ctb);
                  if (cn != ctb && d->ctb_slice[cn] != d->ctb_slice[ctb]) {
                    const chd_slice *other = &d->slices[d->ctb_slice[cn] - 1];
                    if (d->ctb_slice[cn] < d->ctb_slice[ctb] ? !sc->lf_across_slices : !other->lf_across_slices) { skip = 1; break; }
                  }
                }
                b = src[(unsigned)yn * stride + (unsigned)xn];
                edge += (a > b) - (a < b);
              }
              if (skip) continue;
              if (edge == 2) continue;
              {
                int ei = edge == 0 ? 0 : edge == 1 ? 1 : edge == 3 ? 2 : 3;
                pl[y * stride + x] = (uint16_t)chd_clip3(0, maxv, (int)src[y * stride + x] + s->off[ei]);
              }
            }
        }
      }
    free(src);
  }
}

/* ---- public API ---- */
typedef struct {
  unsigned width, height, chroma_format_idc, bit_depth_y, bit_depth_c;
  unsigned has_colour, full_range, matrix; /* from the VUI when present */
  unsigned pw[3], ph[3], stride[3];
  uint16_t *plane[3]; /* cropped views are described by crop_*; planes hold the full coded picture */
  unsigned crop_l, crop_t; /* luma units; width/height are the cropped size */
  int poc; /* picture order count (video decoding) */
} cats_hevc_picture;

typedef struct {
  chd_sps *sps; chd_pps *pps;
  chd_ctx *c; int started, finished;
  chd_slice prev;
  chd_pic dpb[17]; chd_pic *cur, *last;
  unsigned cvs, n_before, n_after, n_lt, reorder;
  chd_pic *st_before[16], *st_after[16], *lt_curr[16];
  int prev_lsb, prev_msb, first_pic, after_eos, no_rasl_out, cur_poc, cur_output;
} chd_dstate;

static void chd_pic_release(chd_pic *p)
{
  unsigned i;
  for (i = 0; i < 3; i++) free(p->pl[i]);
  free(p->mf);
  memset(p, 0, sizeof *p);
}

static void chd_ctx_free(chd_ctx *c)
{
  unsigned i;
  if (!c) return;
  for (i = 0; i < 3; i++) free(c->pl[i]);
  free(c->cus); free(c->done_slice); free(c->ipm); free(c->ctdepth); free(c->qp); free(c->flags); free(c->ctb_slice); free(c->sao); free(c->slices);
  free(c->mf); free(c->aux);
  free(c);
}

static int chd_start_picture(chd_dstate *D, const chd_sps *sps, const chd_pps *pps)
{
  chd_ctx *c = (chd_ctx *)calloc(1, sizeof *c);
  unsigned i, units, nctb;
  if (!c) return CATS_HEVC_DEC_NOMEM;
  chd_init_tables(c);
  c->sps = sps; c->pps = pps;
  c->ctb = 1u << sps->log2_ctb;
  c->ctbs_w = (sps->width + c->ctb - 1) >> sps->log2_ctb; c->ctbs_h = (sps->height + c->ctb - 1) >> sps->log2_ctb;
  c->minw = sps->width >> 2; c->minh = sps->height >> 2;
  c->subw = (sps->chroma_format_idc == 1 || sps->chroma_format_idc == 2) ? 1 : 0;
  c->subh = sps->chroma_format_idc == 1 ? 1 : 0;
  c->qg_log2 = sps->log2_ctb - pps->diff_cu_qp_delta_depth;
  units = c->minw * c->minh; nctb = c->ctbs_w * c->ctbs_h;
  for (i = 0; i < (sps->chroma_format_idc ? 3u : 1u); i++) {
    c->pw[i] = i ? sps->width >> c->subw : sps->width; c->ph[i] = i ? sps->height >> c->subh : sps->height; c->stride[i] = c->pw[i];
    c->pl[i] = (uint16_t *)malloc((size_t)c->pw[i] * c->ph[i] * sizeof(uint16_t));
    if (!c->pl[i]) { chd_ctx_free(c); return CATS_HEVC_DEC_NOMEM; }
    memset(c->pl[i], 0, (size_t)c->pw[i] * c->ph[i] * sizeof(uint16_t));
  }
  c->cus = (uint16_t *)calloc(units, 2); c->done_slice = (uint16_t *)calloc(units, 2);
  c->ipm = (uint8_t *)calloc(units, 1); c->ctdepth = (uint8_t *)calloc(units, 1); c->qp = (int8_t *)calloc(units, 1); c->flags = (uint8_t *)calloc(units, 1);
  c->aux = (uint8_t *)calloc(units, 1);
  c->mf = (chd_mf *)malloc((size_t)units * sizeof(chd_mf));
  c->ctb_slice = (uint16_t *)calloc(nctb, 2); c->sao = (chd_sao *)calloc((size_t)nctb * 3, sizeof(chd_sao));
  c->slices_cap = 8; c->slices = (chd_slice *)calloc(c->slices_cap, sizeof(chd_slice));
  if (!c->cus || !c->done_slice || !c->ipm || !c->ctdepth || !c->qp || !c->flags || !c->ctb_slice || !c->sao || !c->slices || !c->aux || !c->mf) { chd_ctx_free(c); return CATS_HEVC_DEC_NOMEM; }
  memset(c->mf, 0xff, (size_t)units * sizeof(chd_mf));
  D->c = c; D->started = 1;
  return CATS_HEVC_DEC_OK;
}

static chd_pic *chd_pic_slot(chd_dstate *D)
{
  unsigned i;
  for (i = 0; i < 17; i++) if (!D->dpb[i].used) return &D->dpb[i];
  return NULL;
}

/* a gray reference picture standing in for one that is missing from the stream */
static chd_pic *chd_pic_missing(chd_dstate *D, const chd_sps *sps, int poc, int lt)
{
  chd_pic *p = chd_pic_slot(D);
  unsigned i, ncomp = sps->chroma_format_idc ? 3 : 1, units = (sps->width >> 2) * (sps->height >> 2);
  if (!p) return NULL;
  memset(p, 0, sizeof *p);
  for (i = 0; i < ncomp; i++) {
    unsigned w = i ? sps->width >> ((sps->chroma_format_idc == 1 || sps->chroma_format_idc == 2) ? 1 : 0) : sps->width;
    unsigned h = i ? sps->height >> (sps->chroma_format_idc == 1 ? 1 : 0) : sps->height, k;
    uint16_t v = (uint16_t)(1u << ((i ? sps->bd_c : sps->bd_y) - 1));
    p->pl[i] = (uint16_t *)malloc((size_t)w * h * sizeof(uint16_t));
    if (!p->pl[i]) { chd_pic_release(p); return NULL; }
    for (k = 0; k < w * h; k++) p->pl[i][k] = v;
  }
  p->mf = (chd_mf *)malloc((size_t)units * sizeof(chd_mf));
  if (!p->mf) { chd_pic_release(p); return NULL; }
  memset(p->mf, 0xff, (size_t)units * sizeof(chd_mf));
  p->used = 1; p->poc = poc; p->ref = lt ? 2 : 1; p->cvs = D->cvs;
  return p;
}

static chd_pic *chd_pic_find(chd_dstate *D, int poc, int lt, int mask)
{
  unsigned i;
  for (i = 0; i < 17; i++) {
    chd_pic *p = &D->dpb[i];
    if (!p->used || p == D->cur || !p->ref) continue;
    if (lt) { if ((mask ? (p->poc & mask) : p->poc) == poc) return p; }
    else if (p->ref == 1 && p->poc == poc) return p;
  }
  return NULL;
}

/* POC derivation, reference picture set and DPB marking for a new picture (8.3.1, 8.3.2) */
static int chd_pic_begin(chd_dstate *D, const chd_sps *sps, const chd_slice *sl, unsigned type, unsigned tid)
{
  unsigned i, irap = type >= 16 && type <= 23, idr = type == 19 || type == 20;
  int no_rasl = 0, poc, maxlsb = 1 << sps->log2_max_poc_lsb, lsb = idr ? 0 : (int)sl->poc_lsb, msb;
  uint8_t keep[17];
  D->n_before = D->n_after = D->n_lt = 0;
  if (irap) { no_rasl = idr || (type >= 16 && type <= 18) || D->first_pic || D->after_eos; D->no_rasl_out = no_rasl; }
  if (irap && no_rasl) msb = 0;
  else if (lsb < D->prev_lsb && D->prev_lsb - lsb >= maxlsb / 2) msb = D->prev_msb + maxlsb;
  else if (lsb > D->prev_lsb && lsb - D->prev_lsb > maxlsb / 2) msb = D->prev_msb - maxlsb;
  else msb = D->prev_msb;
  poc = msb + lsb;
  if (tid == 0 && !(type >= 6 && type <= 9) && !(type < 16 && !(type & 1))) { D->prev_lsb = lsb; D->prev_msb = msb; }
  D->first_pic = 0; D->after_eos = 0;
  D->cur_poc = poc;
  if (irap && no_rasl) {
    D->cvs++;
    for (i = 0; i < 17; i++) D->dpb[i].ref = 0;
  } else {
    chd_pic *lt_pics[16] = {0};
    memset(keep, 0, sizeof keep);
    /* long-term first: they are identified among all reference pictures */
    for (i = 0; i < sl->n_lt; i++) {
      int pl = (int)sl->lt_lsb[i], mask = 0;
      chd_pic *p;
      if (sl->lt_msb_present[i]) pl += poc - (int)sl->lt_cycle[i] * maxlsb - (poc & (maxlsb - 1));
      else mask = maxlsb - 1;
      p = chd_pic_find(D, pl, 1, mask);
      if (p) keep[p - D->dpb] = 1;
      lt_pics[i] = p;
      if (!p && sl->lt_used[i]) {
        p = chd_pic_missing(D, sps, pl, 1);
        if (!p) return CATS_HEVC_DEC_NOMEM;
        keep[p - D->dpb] = 1; lt_pics[i] = p;
      }
    }
    for (i = 0; i < sl->rps.n_neg; i++) {
      int pp = poc + sl->rps.dpoc_s0[i];
      chd_pic *p = chd_pic_find(D, pp, 0, 0);
      if (!p && sl->rps.used_s0[i]) { p = chd_pic_missing(D, sps, pp, 0); if (!p) return CATS_HEVC_DEC_NOMEM; }
      if (p) keep[p - D->dpb] = 1;
      if (p && sl->rps.used_s0[i] && D->n_before < 16) D->st_before[D->n_before++] = p;
    }
    for (i = 0; i < sl->rps.n_pos; i++) {
      int pp = poc + sl->rps.dpoc_s1[i];
      chd_pic *p = chd_pic_find(D, pp, 0, 0);
      if (!p && sl->rps.used_s1[i]) { p = chd_pic_missing(D, sps, pp, 0); if (!p) return CATS_HEVC_DEC_NOMEM; }
      if (p) keep[p - D->dpb] = 1;
      if (p && sl->rps.used_s1[i] && D->n_after < 16) D->st_after[D->n_after++] = p;
    }
    for (i = 0; i < sl->n_lt; i++) {
      if (!lt_pics[i]) continue;
      lt_pics[i]->ref = 2;
      if (sl->lt_used[i] && D->n_lt < 16) D->lt_curr[D->n_lt++] = lt_pics[i];
    }
    for (i = 0; i < 17; i++) if (!keep[i]) D->dpb[i].ref = 0;
  }
  /* drop pictures that are neither referenced nor waiting for output */
  for (i = 0; i < 17; i++) if (D->dpb[i].used && !D->dpb[i].ref && !D->dpb[i].out) chd_pic_release(&D->dpb[i]);
  D->cur = chd_pic_slot(D);
  if (!D->cur) return CATS_HEVC_DEC_NOMEM;
  memset(D->cur, 0, sizeof *D->cur);
  D->cur->used = 1; D->cur->poc = poc; D->cur->cvs = D->cvs;
  D->cur_output = sl->pic_output && !((type == 8 || type == 9) && D->no_rasl_out);
  D->reorder = sps->max_reorder;
  return CATS_HEVC_DEC_OK;
}

/* reference picture lists of one slice (8.3.4) */
static int chd_slice_refs(chd_dstate *D, chd_ctx *c, const chd_slice *sl)
{
  chd_pic *tmp[64];
  uint8_t tlt[64];
  unsigned total = D->n_before + D->n_after + D->n_lt, l, i, r;
  if (!total || sl->num_ref[0] > 15 || sl->num_ref[1] > 15) return CATS_HEVC_DEC_ERROR;
  for (l = 0; l < (sl->type == 0 ? 2u : 1u); l++) {
    unsigned nt = sl->num_ref[l] > total ? sl->num_ref[l] : total, k = 0;
    chd_pic **first = l ? D->st_after : D->st_before, **second = l ? D->st_before : D->st_after;
    unsigned nf = l ? D->n_after : D->n_before, ns = l ? D->n_before : D->n_after;
    while (k < nt) {
      for (i = 0; i < nf && k < nt; i++) { tmp[k] = first[i]; tlt[k++] = 0; }
      for (i = 0; i < ns && k < nt; i++) { tmp[k] = second[i]; tlt[k++] = 0; }
      for (i = 0; i < D->n_lt && k < nt; i++) { tmp[k] = D->lt_curr[i]; tlt[k++] = 1; }
    }
    for (r = 0; r < sl->num_ref[l]; r++) {
      unsigned e = sl->mod[l] ? sl->entry[l][r] : r;
      if (e >= nt) return CATS_HEVC_DEC_ERROR;
      c->rp[l][r] = tmp[e]; c->rlt[l][r] = tlt[e]; c->rpoc[l][r] = tmp[e]->poc;
    }
  }
  c->cur_poc = D->cur_poc;
  c->no_backward = 1;
  for (l = 0; l < (sl->type == 0 ? 2u : 1u); l++) for (r = 0; r < sl->num_ref[l]; r++) if (c->rpoc[l][r] > c->cur_poc) c->no_backward = 0;
  c->colpic = NULL;
  if (sl->tmvp) c->colpic = c->rp[sl->col_l0 ? 0 : 1][sl->col_idx];
  return CATS_HEVC_DEC_OK;
}

static int chd_nal(chd_dstate *D, const uint8_t *nal, size_t n)
{
  unsigned type, layer;
  uint8_t *rbsp;
  size_t rn;
  int ret = CATS_HEVC_DEC_OK;
  if (n < 3 || (nal[0] & 0x80) || !(nal[1] & 7)) return CATS_HEVC_DEC_ERROR;
  type = (nal[0] >> 1) & 0x3f; layer = ((nal[0] & 1u) << 5) | (nal[1] >> 3);
  if (layer) return CATS_HEVC_DEC_OK;
  if (type == 36 || type == 37) { D->after_eos = 1; return CATS_HEVC_DEC_OK; }
  if (type != 33 && type != 34 && type > 21) return CATS_HEVC_DEC_OK;
  if (type > 9 && type < 16) return CATS_HEVC_DEC_OK;
  if (D->started && (type == 33 || type == 34 || (type <= 21 && (nal[2] & 0x80)))) {
    D->finished = 1;
    return CATS_HEVC_DEC_OK;
  }
  if ((type == 8 || type == 9) && D->no_rasl_out) return CATS_HEVC_DEC_OK;
  rbsp = (uint8_t *)malloc(n);
  if (!rbsp) return CATS_HEVC_DEC_NOMEM;
  rn = chd_unescape(nal + 2, n - 2, rbsp);
  if (type == 33) {
    chd_sps tmp;
    int rr = chd_parse_sps(rbsp, rn, &tmp);
    if (rr == 0 && tmp.id < 16) D->sps[tmp.id] = tmp;
    else ret = CATS_HEVC_DEC_ERROR;
  } else if (type == 34) {
    chd_pps tmp;
    int rr = chd_parse_pps(rbsp, rn, D->sps, &tmp);
    if (rr == 0) D->pps[tmp.id] = tmp;
    else ret = CATS_HEVC_DEC_ERROR;
  } else if (type <= 21) {
    chd_br b = {rbsp, rn, 0, 0};
    chd_slice sl;
    const chd_sps *sps = NULL; const chd_pps *pps = NULL;
    ret = chd_parse_slice_header(&b, type, D->sps, D->pps, D->started ? &D->prev : NULL, &sl, &sps, &pps);
    if (ret == 0) {
      if (sl.first_in_pic && D->started) { D->finished = 1; free(rbsp); return CATS_HEVC_DEC_OK; }
      if (sl.first_in_pic || !D->started) {
        if (!sl.first_in_pic) { free(rbsp); return CATS_HEVC_DEC_ERROR; }
        if (pps->diff_cu_qp_delta_depth > sps->log2_ctb - sps->log2_min_cb ||
            pps->diff_cu_chroma_qp_offset_depth > sps->log2_ctb - sps->log2_min_cb ||
            (sps->pcm && (sps->log2_min_pcm < 3 || sps->log2_max_pcm < sps->log2_min_pcm || sps->log2_max_pcm > 5 ||
                          sps->pcm_bd_y > sps->bd_y || sps->pcm_bd_c > sps->bd_c)) ||
            pps->tiles || sps->extended_precision || sps->cabac_bypass_alignment || pps->cross_component_pred || sps->separate_colour_plane ||
            (sl.type != 2 && sps->explicit_rdpcm) || sps->ts_rotation || sps->bd_y > 12 || sps->bd_c > 12 || (sps->width & ((1u << sps->log2_min_cb) - 1)) || (sps->height & ((1u << sps->log2_min_cb) - 1))) {
          free(rbsp); return CATS_HEVC_DEC_UNSUPPORTED;
        }
        ret = chd_start_picture(D, sps, pps);
        if (ret) { free(rbsp); return ret; }
        ret = chd_pic_begin(D, sps, &sl, type, (unsigned)(nal[1] & 7) - 1u);
        if (ret) { free(rbsp); chd_ctx_free(D->c); D->c = NULL; D->started = 0; return ret; }
        D->c->cur_slice = 0 - 1u;
      }
      {
        chd_ctx *c = D->c;
        if (sps != c->sps || pps != c->pps) { free(rbsp); return CATS_HEVC_DEC_ERROR; }
        c->pps = pps; c->sl = sl;
        if (!sl.dependent) {
          c->cur_slice++;
          if (c->cur_slice + 1 >= 65535u) { free(rbsp); return CATS_HEVC_DEC_ERROR; }
          if (c->cur_slice >= c->slices_cap) {
            chd_slice *ns = (chd_slice *)realloc(c->slices, c->slices_cap * 2 * sizeof(chd_slice));
            if (!ns) { free(rbsp); return CATS_HEVC_DEC_NOMEM; }
            c->slices = ns; c->slices_cap *= 2;
          }
          c->slices[c->cur_slice] = sl;
          if (sl.type != 2) { ret = chd_slice_refs(D, c, &sl); if (ret) { free(rbsp); return ret; } }
          c->slice_addr_rs = sl.address;
          c->slice_qp = pps->init_qp + sl.qp_delta;
        }
        D->prev = sl;
        ret = chd_slice_data(c, rbsp, rn);
      }
    }
  }
  free(rbsp);
  return ret;
}

/* deblocking and SAO of the picture being decoded; stores it in the DPB */
static int chd_finish_pic(chd_dstate *D)
{
  chd_ctx *c = D->c;
  chd_pic *p = D->cur;
  const chd_sps *sps;
  unsigned i;
  if (!c || !p) return CATS_HEVC_DEC_ERROR;
  for (i = 0; i < c->ctbs_w * c->ctbs_h; i++)
    if (!c->ctb_slice[i]) return CATS_HEVC_DEC_ERROR;
  sps = c->sps;
  chd_deblock(c);
  chd_sao_apply(c);
  if (c->err) return CATS_HEVC_DEC_ERROR;
  for (i = 0; i < 3; i++) { p->pl[i] = c->pl[i]; c->pl[i] = NULL; p->pw[i] = c->pw[i]; p->ph[i] = c->ph[i]; p->stride[i] = c->stride[i]; }
  p->mf = c->mf; c->mf = NULL;
  p->fmt = sps->chroma_format_idc; p->bdy = sps->bd_y; p->bdc = sps->bd_c;
  p->crop_l = sps->crop_l; p->crop_t = sps->crop_t;
  p->width = sps->width - sps->crop_l - sps->crop_r; p->height = sps->height - sps->crop_t - sps->crop_b;
  p->has_colour = sps->vui_colour_present; p->full_range = sps->vui_full_range; p->matrix = sps->vui_matrix;
  p->ref = 1; p->out = D->cur_output;
  D->last = p; D->cur = NULL;
  return CATS_HEVC_DEC_OK;
}

static int chd_pic_export(const chd_pic *p, cats_hevc_picture *pic)
{
  unsigned i;
  memset(pic, 0, sizeof *pic);
  pic->chroma_format_idc = p->fmt; pic->bit_depth_y = p->bdy; pic->bit_depth_c = p->bdc;
  pic->crop_l = p->crop_l; pic->crop_t = p->crop_t; pic->width = p->width; pic->height = p->height;
  pic->has_colour = p->has_colour; pic->full_range = p->full_range; pic->matrix = p->matrix; pic->poc = p->poc;
  for (i = 0; i < 3; i++) {
    size_t sz;
    if (!p->pl[i]) continue;
    sz = (size_t)p->pw[i] * p->ph[i] * sizeof(uint16_t);
    pic->plane[i] = (uint16_t *)malloc(sz);
    if (!pic->plane[i]) {
      unsigned k;
      for (k = 0; k < i; k++) free(pic->plane[k]);
      memset(pic, 0, sizeof *pic);
      return CATS_HEVC_DEC_NOMEM;
    }
    memcpy(pic->plane[i], p->pl[i], sz);
    pic->pw[i] = p->pw[i]; pic->ph[i] = p->ph[i]; pic->stride[i] = p->stride[i];
  }
  return CATS_HEVC_DEC_OK;
}

/* Next picture in output order; flush drains the DPB. Returns 1 with *pic filled, 0 when nothing is due, <0 on error. */
static int chd_pop(chd_dstate *D, cats_hevc_picture *pic, int flush)
{
  unsigned i, nout = 0;
  chd_pic *best = NULL;
  int r;
  for (i = 0; i < 17; i++) {
    chd_pic *p = &D->dpb[i];
    if (!p->used || !p->out || p == D->cur) continue;
    nout++;
    if (!best || p->cvs < best->cvs || (p->cvs == best->cvs && p->poc < best->poc)) best = p;
  }
  if (!best) return 0;
  if (!flush && best->cvs >= D->cvs && nout <= D->reorder) return 0;
  r = chd_pic_export(best, pic);
  if (r) return -r;
  best->out = 0;
  if (!best->ref) chd_pic_release(best);
  return 1;
}

/* Legacy single-picture API: hands out the picture that was just finished. */
static int chd_finish(chd_dstate *D, cats_hevc_picture *pic)
{
  int r = chd_finish_pic(D);
  if (r) return r;
  r = chd_pic_export(D->last, pic);
  D->last->out = 0;
  return r;
}

static inline void cats_hevc_picture_free(cats_hevc_picture *p)
{
  unsigned i;
  if (!p) return;
  for (i = 0; i < 3; i++) free(p->plane[i]);
  memset(p, 0, sizeof *p);
}

static void chd_dec_free(chd_dstate *D)
{
  unsigned i;
  chd_ctx_free(D->c);
  for (i = 0; i < 17; i++) if (D->dpb[i].used) chd_pic_release(&D->dpb[i]);
  free(D->sps); free(D->pps);
}

static int chd_dec_init(chd_dstate *D)
{
  memset(D, 0, sizeof *D);
  D->first_pic = 1;
  D->sps = (chd_sps *)calloc(16, sizeof(chd_sps)); D->pps = (chd_pps *)calloc(64, sizeof(chd_pps));
  return D->sps && D->pps ? 0 : -1;
}

static int chd_map_err(int r)
{
  return r == CATS_HEVC_DEC_OK ? CATS_OK : r == CATS_HEVC_DEC_UNSUPPORTED ? CATS_ERR_UNSUPPORTED : r == CATS_HEVC_DEC_NOMEM ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
}

/* Iterate over NAL units without their start codes or trailing zero bytes. */
static int chd_annexb_next(const uint8_t *src, size_t n, size_t *cursor,
                           const uint8_t **nal, size_t *len)
{
  size_t start = *cursor, end;
  if (start == SIZE_MAX) return 0;
  end = start;
  while (n - end >= 3 && (src[end] || src[end + 1] || src[end + 2] != 1)) end++;
  *cursor = n - end >= 3 ? end + 3 : SIZE_MAX;
  if (n - end < 3) end = n;
  while (end > start && !src[end - 1]) end--;
  *nal = src + start;
  *len = end - start;
  return 1;
}

/* Start the iterator after the leading start code. */
static size_t chd_annexb_start(const uint8_t *src, size_t n)
{
  size_t i = 0;
  while (i < n && !src[i]) i++;
  return i >= 2 && i < n && src[i] == 1 ? i + 1 : SIZE_MAX;
}

/* Decodes the first picture of an Annex-B byte stream (intra slices only). */
static inline int cats_hevc_decode_annexb_picture(const uint8_t *src, size_t n, cats_hevc_picture *pic)
{
  chd_dstate D;
  const uint8_t *nal;
  size_t cursor, len;
  int r = CATS_HEVC_DEC_OK;
  if (!src || !n || !pic) return CATS_ERR_ARG;
  cursor = chd_annexb_start(src, n);
  if (chd_dec_init(&D)) { chd_dec_free(&D); return CATS_ERR_NOMEM; }
  while (chd_annexb_next(src, n, &cursor, &nal, &len)) {
    r = chd_nal(&D, nal, len);
    if (r || D.finished) break;
  }
  if (!r && D.started) r = chd_finish(&D, pic);
  else if (!r) r = CATS_HEVC_DEC_ERROR;
  chd_dec_free(&D);
  return chd_map_err(r);
}

/* Load parameter sets and return the NAL length field width on success. */
static int chd_hvcc_config(chd_dstate *D, const uint8_t *hvcc, size_t n, unsigned *nl)
{
  size_t p = 23;
  if (n < p || hvcc[0] != 1) return CATS_ERR_FORMAT;
  for (unsigned a = 0; a < hvcc[22]; a++) {
    unsigned count;
    if (n - p < 3) return CATS_ERR_DECODE;
    count = ((unsigned)hvcc[p + 1] << 8) | hvcc[p + 2];
    p += 3;
    for (unsigned k = 0; k < count; k++) {
      size_t len;
      int r;
      if (n - p < 2) return CATS_ERR_DECODE;
      len = ((size_t)hvcc[p] << 8) | hvcc[p + 1];
      p += 2;
      if (len > n - p) return CATS_ERR_DECODE;
      r = chd_map_err(chd_nal(D, hvcc + p, len));
      if (r) return r;
      if (D->started) return CATS_ERR_DECODE;
      p += len;
    }
  }
  if (p != n) return CATS_ERR_DECODE;
  *nl = (hvcc[21] & 3u) + 1;
  return CATS_OK;
}

static int chd_hvcc_sample(chd_dstate *D, unsigned nl, const uint8_t *data, size_t n)
{
  size_t i = 0;
  while (!D->finished && nl <= n - i) {
    size_t len = 0;
    int r;
    for (unsigned j = 0; j < nl; j++) len = (len << 8) | data[i + j];
    i += nl;
    if (len > n - i) return CATS_ERR_DECODE;
    r = chd_map_err(chd_nal(D, data + i, len));
    if (r) return r;
    i += len;
  }
  if ((!D->finished && i != n) || !D->started) return CATS_ERR_DECODE;
  return CATS_OK;
}

/* Decodes one HEIF item: hvcC is the HEVCDecoderConfigurationRecord, data holds length-prefixed NAL units. */
static inline int cats_hevc_decode_hvcc_picture(const uint8_t *hvcc, size_t hn, const uint8_t *data, size_t n, cats_hevc_picture *pic)
{
  chd_dstate D;
  unsigned nl;
  int r;
  if (!hvcc || !data || !pic) return CATS_ERR_ARG;
  if (hn < 23 || hvcc[0] != 1) return CATS_ERR_FORMAT;
  if (chd_dec_init(&D)) { chd_dec_free(&D); return CATS_ERR_NOMEM; }
  r = chd_hvcc_config(&D, hvcc, hn, &nl);
  if (!r) r = chd_hvcc_sample(&D, nl, data, n);
  if (!r) r = chd_map_err(chd_finish(&D, pic));
  chd_dec_free(&D);
  return r;
}

/* YCbCr -> RGBA8. matrix: ITU-T H.273 matrix_coefficients (0 = GBR identity); chroma is replicated. */
static inline int cats_hevc_picture_to_rgba(const cats_hevc_picture *pic, unsigned matrix, int full_range, cats_image *im)
{
  unsigned x, y, bd, bdc, sw, sh;
  int r;
  float kr = 0.299f, kb = 0.114f, kg;
  if (!pic || !im || !pic->plane[0]) return CATS_ERR_ARG;
  bd = pic->bit_depth_y; bdc = pic->bit_depth_c;
  if (bd < 8 || bd > 12 || bdc < 8 || bdc > 12) return CATS_ERR_ARG;
  r = cats__image_alloc(im, pic->width, pic->height);
  if (r) return (int)r;
  sw = pic->chroma_format_idc == 1 || pic->chroma_format_idc == 2; sh = pic->chroma_format_idc == 1;
  switch (matrix) {
    case 1: kr = 0.2126f; kb = 0.0722f; break;
    case 4: kr = 0.30f; kb = 0.11f; break;
    case 7: kr = 0.212f; kb = 0.087f; break;
    case 9: case 10: kr = 0.2627f; kb = 0.0593f; break;
    default: break;
  }
  kg = 1.0f - kr - kb;
  {
    float ys = full_range ? 255.0f / (float)((1 << bd) - 1) : 255.0f / (219.0f * (float)(1 << (bd - 8))), yo = full_range ? 0.0f : 16.0f * (float)(1 << (bd - 8));
    float cs = full_range ? 255.0f / (float)((1 << bdc) - 1) : 255.0f / (224.0f * (float)(1 << (bdc - 8))), co = 128.0f * (float)(1 << (bdc - 8));
    for (y = 0; y < pic->height; y++) {
      uint8_t *row = im->rgba + (size_t)y * pic->width * 4;
      const uint16_t *yp = pic->plane[0] + (size_t)(y + pic->crop_t) * pic->stride[0] + pic->crop_l;
      for (x = 0; x < pic->width; x++) {
        float Y = ((float)yp[x] - yo) * ys, R, G, B;
        if (!pic->chroma_format_idc) {
          float v = Y < 0 ? 0 : Y > 255 ? 255 : Y;
          row[x * 4] = row[x * 4 + 1] = row[x * 4 + 2] = (uint8_t)(v + 0.5f); row[x * 4 + 3] = 255;
          continue;
        }
        {
          size_t cx = ((size_t)x + pic->crop_l) >> sw, cy = ((size_t)y + pic->crop_t) >> sh;
          float U = ((float)pic->plane[1][cy * pic->stride[1] + cx] - co) * cs, V = ((float)pic->plane[2][cy * pic->stride[2] + cx] - co) * cs;
          if (matrix == 0) {
            float scale = full_range ? 255.0f / ((1u << bdc) - 1) : 255.0f / (219u << (bdc - 8));
            float offset = full_range ? 0.0f : (float)(16u << (bdc - 8));
            G = Y;
            B = (pic->plane[1][cy * pic->stride[1] + cx] - offset) * scale;
            R = (pic->plane[2][cy * pic->stride[2] + cx] - offset) * scale;
          }
          else { R = Y + 2.0f * (1.0f - kr) * V; B = Y + 2.0f * (1.0f - kb) * U; G = (Y - kr * R - kb * B) / kg; }
        }
        R = R < 0 ? 0 : R > 255 ? 255 : R; G = G < 0 ? 0 : G > 255 ? 255 : G; B = B < 0 ? 0 : B > 255 ? 255 : B;
        row[x * 4] = (uint8_t)(R + 0.5f); row[x * 4 + 1] = (uint8_t)(G + 0.5f); row[x * 4 + 2] = (uint8_t)(B + 0.5f); row[x * 4 + 3] = 255;
      }
    }
  }
  return CATS_OK;
}
static void chd_reset_picture(chd_dstate *D)
{
  chd_ctx_free(D->c);
  D->c = NULL;
  if (D->cur) { chd_pic_release(D->cur); D->cur = NULL; }
  D->started = D->finished = 0;
}

static int chd_video_rate(cats_video *out, uint64_t num, uint64_t den)
{
  uint64_t a = num, b = den;
  if (!num || !den) return CATS_ERR_UNSUPPORTED;
  while (b) { uint64_t t = a % b; a = b; b = t; }
  num /= a;
  den /= a;
  if (num > UINT32_MAX || den > UINT32_MAX ||
      (out->frames && (out->fps_num != num || out->fps_den != den)))
    return CATS_ERR_UNSUPPORTED;
  out->fps_num = (uint32_t)num;
  out->fps_den = (uint32_t)den;
  return CATS_OK;
}

static int chd_video_emit(cats_hevc_picture *picp, cats_video *out, size_t *capacity)
{
  const size_t limit = (size_t)128 * 1024 * 1024;
  cats_hevc_picture pic = *picp;
  cats_image im = {0};
  size_t bytes = 0, used = 0, needed;
  int r = CATS_OK;
  if (out->frames && (out->width != pic.width || out->height != pic.height)) {
    r = CATS_ERR_UNSUPPORTED;
  } else if ((uint64_t)pic.width * pic.height > limit / 4) {
    r = CATS_ERR_UNSUPPORTED;
  } else {
    bytes = (size_t)pic.width * pic.height * 4;
    used = out->frames * bytes;
    if (bytes > limit - used) r = CATS_ERR_UNSUPPORTED;
  }
  if (!r) r = cats_hevc_picture_to_rgba(&pic, pic.has_colour ? pic.matrix : 6, pic.full_range, &im);
  cats_hevc_picture_free(&pic);
  if (r) return r;
  needed = used + bytes;
  if (needed > *capacity) {
    size_t grown = *capacity * 2;
    uint8_t *rgba;
    if (grown < needed) grown = needed;
    if (grown > limit) grown = limit;
    rgba = (uint8_t *)realloc(out->rgba, grown);
    if (!rgba) { cats_image_free(&im); return CATS_ERR_NOMEM; }
    out->rgba = rgba;
    *capacity = grown;
  }
  memcpy(out->rgba + used, im.rgba, bytes);
  out->width = im.width; out->height = im.height;
  out->frames++;
  cats_image_free(&im);
  return CATS_OK;
}

/* Finishes the current picture and appends every picture that is now due in output order. */
static int chd_video_append(chd_dstate *D, cats_video *out, size_t *capacity)
{
  cats_hevc_picture pic;
  int r = chd_map_err(chd_finish_pic(D)), k;
  if (r) return r;
  while ((k = chd_pop(D, &pic, 0)) > 0) {
    r = chd_video_emit(&pic, out, capacity);
    if (r) return r;
  }
  return k < 0 ? chd_map_err(-k) : CATS_OK;
}

static int chd_video_flush(chd_dstate *D, cats_video *out, size_t *capacity)
{
  cats_hevc_picture pic;
  int r, k;
  while ((k = chd_pop(D, &pic, 1)) > 0) {
    r = chd_video_emit(&pic, out, capacity);
    if (r) return r;
  }
  return k < 0 ? chd_map_err(-k) : CATS_OK;
}

static int chd_append_annexb_picture(chd_dstate *D, cats_video *out, size_t *capacity)
{
  const chd_sps *sps = D->c->sps;
  int r = sps->vui_time_scale && sps->vui_frame_ticks ?
      chd_video_rate(out, sps->vui_time_scale, sps->vui_frame_ticks) : chd_video_rate(out, 25, 1);
  if (!r) r = chd_video_append(D, out, capacity);
  return r;
}

/* Decode all intra pictures in an Annex-B stream with a fixed size and nominal rate. */
static inline int cats_hevc_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  chd_dstate D;
  const uint8_t *nal;
  size_t cursor, len, capacity = 0;
  int r = CATS_OK;
  if (!out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (!src || !n) return CATS_ERR_ARG;
  cursor = chd_annexb_start(src, n);
  if (cursor == SIZE_MAX) return CATS_ERR_FORMAT;
  if (chd_dec_init(&D)) { chd_dec_free(&D); return CATS_ERR_NOMEM; }
  while (chd_annexb_next(src, n, &cursor, &nal, &len)) {
    r = chd_map_err(chd_nal(&D, nal, len));
    if (r) break;
    if (D.finished) {
      r = chd_append_annexb_picture(&D, out, &capacity);
      if (r) break;
      chd_reset_picture(&D);
      r = chd_map_err(chd_nal(&D, nal, len));
      if (r) break;
    }
  }
  if (!r && D.started) r = chd_append_annexb_picture(&D, out, &capacity);
  if (!r) r = chd_video_flush(&D, out, &capacity);
  if (!r && !out->frames) r = CATS_ERR_DECODE;
  chd_dec_free(&D);
  if (r) cats_video_free(out);
  return r;
}
/* ==== HEVC decoder (end) ==== */

/* Decode the first intra picture of an Annex-B HEVC stream to RGBA8. */
static inline int cats_hevc_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_hevc_picture pic;
  int r;
  if (!out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (!src) return CATS_ERR_ARG;
  size_t pos = 0;
  while (pos < n && !src[pos]) pos++;
  if (pos < 2 || n - pos < 3 || src[pos] != 1 ||
      (src[pos + 1] & 0x80) || !(src[pos + 2] & 7))
    return CATS_ERR_FORMAT;
  /* An intra HEVC bytestream begins with a non-VCL NAL, such as VPS or SPS. */
  if (((src[pos + 1] >> 1) & 63) < 32) return CATS_ERR_FORMAT;
  r = cats_hevc_decode_annexb_picture(src, n, &pic);
  if (r) return r;
  r = cats_hevc_picture_to_rgba(&pic, pic.has_colour ? pic.matrix : 6, pic.full_range, out);
  cats_hevc_picture_free(&pic);
  return r;
}
/* The common encoding API has no still-image options for HEVC. */
static inline int cats_hevc_image_encode(const cats_image *in, const cats_options *opt,
                                         uint8_t **out, size_t *out_n)
{
  (void)in; (void)opt; (void)out; (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_HEVC_DECODER_V1 */
