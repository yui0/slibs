/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Appended VC-1 VLC tables are the normative values of SMPTE 421M.
 * Standalone MPEG Video family: MPEG-1/2 (v1384) and MPEG-4 Part 2 (v1392).
 * ISO/IEC 11172-2; ITU-T H.262 / ISO/IEC 13818-2. Progressive 8-bit 4:2:0,
 * I/P pictures, closed GOPs, default quantization matrices, VLC/escape.
 * MPEG-4 Visual Simple Profile I/P and MP4 are appended below.
 * No external codec, I/O or process dependency; C99/C++11, libm.
 *
 * Basic usage:
 *	#include "cats_mpeg_video.h"   // include only, link with -lm
 *	// main entry points; see the comment above each function for its arguments:
 *	//   cats_mpeg4_encode_rate()
 *	//   cats_mpeg4_encode_stream()
 *	//   cats_mpeg4_encode_mp4()
 *	//   cats_h263_encode()
 *	//   cats_flv1_encode_frame()
 *	//   cats_flv1_encode_flv()
 */
#ifndef CATS_MPEG_VIDEO_H
#define CATS_MPEG_VIDEO_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Return 0 success, -1 invalid, -2 allocation, -3 rate/size constraint.
 * Allocated output belongs to caller (free). Output arguments untouched on error. */
typedef struct {
  unsigned version, width, height, frame_rate_code, quantiser;
} cats_mpeg_video_config;
typedef struct {
  size_t frames, bytes, nonzero_ac;
  unsigned max_quantiser;
} cats_mpeg_video_stats;
typedef struct {
  uint8_t *p;
  size_t cap, bits;
  int bad;
} cats_mpeg_video__bw;
static inline void cats_mpeg_video__put(cats_mpeg_video__bw *b, unsigned n, unsigned v)
{
  if (b->bad)return;
  if (n > 32u || b->bits > SIZE_MAX - n) {
    b->bad = 1;
    return;
  }
  size_t need = (b->bits + n) / 8u+((b->bits + n) % 8u != 0u);
  if (need > b->cap) {
    size_t cap = b->cap ? b->cap : 4096u;
    while (cap < need) {
      if (cap > SIZE_MAX / 2u) {
        b->bad = 1;
        return;
      }
      cap *= 2u;
    }
    uint8_t *p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  for (unsigned i = n; i; i--) {
    size_t at = b->bits / 8u;
    unsigned shift = 7u-(unsigned)(b->bits % 8u);
    if (shift == 7u)b->p[at] = 0;
    b->p[at] = (uint8_t)((b->p[at] & ~(1u << shift))|(((v>>(i - 1u)) & 1u) << shift));
    b->bits++;
  }
}
static inline void cats_mpeg_video__start(cats_mpeg_video__bw *b, unsigned code)
{
  if (b->bits % 8u)cats_mpeg_video__put(b, 8u-(unsigned)(b->bits % 8u), 0);
  cats_mpeg_video__put(b, 24, 1);
  cats_mpeg_video__put(b, 8, code);
}
static const uint8_t cats_mpeg_video__scan[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
/* H.262 Fig. 7-3 and Table 7-6, natural coefficient indices. */
static const uint8_t cats_mpeg_video__alternate_scan[64] = {0, 8, 16, 24, 1, 9, 2, 10, 17, 25, 32, 40, 48, 56, 57, 49, 41, 33, 26, 18, 3, 11, 4, 12, 19, 27, 34, 42, 50, 58, 35, 43, 51, 59, 20, 28, 5, 13, 6, 14, 21, 29, 36, 44, 52, 60, 37, 45, 53, 61, 22, 30, 7, 15, 23, 31, 38, 46, 54, 62, 39, 47, 55, 63};
static const uint8_t cats_mpeg_video__nonlinear_scale[32] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 44, 48, 52, 56, 64, 72, 80, 88, 96, 104, 112};
static inline const uint8_t *cats_mpeg_video__scan_for(unsigned tools)
{
  return (tools & 1u) ? cats_mpeg_video__alternate_scan : cats_mpeg_video__scan;
}
static inline unsigned cats_mpeg_video__scale_for(unsigned q, unsigned tools)
{
  return (tools & 2u) ? cats_mpeg_video__nonlinear_scale[q] : 2u * q;
}
static const uint8_t cats_mpeg_video__matrix[64] = {8, 16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40, 22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};
/* v1522: H.262 6.3.11 custom matrices, natural row-major DCT order.
 * NULL luma matrix uses the standard default. NULL chroma matrix inherits
 * its luma counterpart. Each non-NULL matrix points to exactly 64 bytes.
 * Matrices are constant for the stream; separate chroma only with 4:2:2.
 * DC precision in actual bits (8..10 Main, 8..11 422); optional display-order
 * override, exactly one byte per frame. No ownership transfer. */
typedef struct {
  const uint8_t *intra,*non_intra,*chroma_intra,*chroma_non_intra;
  unsigned dc_precision;
  const uint8_t *dc_precisions;
  size_t dc_count;
} cats_mpeg_video_quant_config;
static inline unsigned cats_mpeg_video__dc_code(unsigned tools)
{
  return (tools >> 4) & 3u;
}
static inline int cats_mpeg_video__dc_reset(unsigned tools)
{
  return 128 << cats_mpeg_video__dc_code(tools);
}
static inline unsigned cats_mpeg_video__precision_tools(const cats_mpeg_video_quant_config *a, size_t frame)
{
  return a ? ((unsigned)(a->dc_precisions ? a->dc_precisions[frame] : a->dc_precision) -8u) << 4 : 0u;
}
static inline int cats_mpeg_video__valid_quant(const cats_mpeg_video_quant_config *a, unsigned c422, size_t frames)
{
  if (!a)return 1;
  unsigned max = c422 ? 11u : 10u;
  if (a->dc_precision < 8u || a->dc_precision > max || (!c422 && (a->chroma_intra || a->chroma_non_intra)) || (a->dc_precisions ? a->dc_count != frames : a->dc_count != 0))return 0;
  const uint8_t *m[4] = {a->intra, a->non_intra, a->chroma_intra, a->chroma_non_intra};
  for (unsigned j = 0; j < 4; j++)if (m[j]) {
      if (!(j & 1u) && m[j][0] != 8u)return 0;
      for (unsigned i = 0; i < 64; i++)if (!m[j][i])return 0;
    }
  if (a->dc_precisions)for (size_t i = 0; i < frames; i++)if (a->dc_precisions[i] < 8u||a->dc_precisions[i] > max)return 0;
  return 1;
}
static inline const uint8_t *cats_mpeg_video__quant_matrix(const cats_mpeg_video_quant_config *a, unsigned chroma, int intra)
{
  if (a) {
    const uint8_t *m = chroma ? (intra ? a->chroma_intra : a->chroma_non_intra) : NULL;
    if (m)return m;
    m = intra ? a->intra : a->non_intra;
    if (m)return m;
  }
  return intra ? cats_mpeg_video__matrix : NULL;
}
static inline void cats_mpeg_video__load_matrix(cats_mpeg_video__bw *b, const uint8_t *m)
{
  cats_mpeg_video__put(b, 1, m != NULL);
  if (m)for (unsigned k = 0; k < 64; k++)cats_mpeg_video__put(b, 8, m[cats_mpeg_video__scan[k]]);
}
static inline void cats_mpeg_video__chroma_matrix_extension(cats_mpeg_video__bw *b, const cats_mpeg_video_quant_config *a)
{
  if (a && (a->chroma_intra || a->chroma_non_intra)) {
    cats_mpeg_video__start(b, 0xb5);
    cats_mpeg_video__put(b, 4, 3);
    cats_mpeg_video__put(b, 2, 0);
    cats_mpeg_video__load_matrix(b, a->chroma_intra);
    cats_mpeg_video__load_matrix(b, a->chroma_non_intra);
  }
}
/* DC-size VLCs, H.262 tables B-12 and B-13 (normative numeric data). */
static inline void cats_mpeg_video__dc(cats_mpeg_video__bw *b, int diff, unsigned chroma)
{
  static const uint16_t lc[12] = {4, 0, 1, 5, 6, 14, 30, 62, 126, 254, 510, 511};
  static const uint8_t ln[12] = {3, 2, 2, 3, 3, 4, 5, 6, 7, 8, 9, 9};
  static const uint16_t cc[12] = {0, 1, 2, 6, 14, 30, 62, 126, 254, 510, 1022, 1023};
  static const uint8_t cn[12] = {2, 2, 2, 3, 4, 5, 6, 7, 8, 9, 10, 10};
  unsigned a = (unsigned)(diff < 0 ? -diff : diff), s = 0;
  while (a) {
    s++;
    a >>= 1;
  }
  cats_mpeg_video__put(b, chroma ? cn[s] : ln[s], chroma ? cc[s] : lc[s]);
  if (s)cats_mpeg_video__put(b, s, (unsigned)(diff < 0 ? diff + (int)((1u << s) -1u) : diff));
}
/* Common B-14 run/level symbols; escape handles every remaining coefficient. */
static inline void cats_mpeg_video__ac(cats_mpeg_video__bw *b, unsigned run, int level, unsigned version)
{
  unsigned a = (unsigned)(level < 0 ? -level : level), n = 0, v = 0;
  if (run == 0) {
    switch (a) {
    case 1:
      n = 2;
      v = 3;
      break;
    case 2:
      n = 4;
      v = 4;
      break;
    case 3:
      n = 5;
      v = 5;
      break;
    case 4:
      n = 7;
      v = 6;
      break;
    default:
      break;
    }
  } else if (a == 1) {
    switch (run) {
    case 1:
      n = 3;
      v = 3;
      break;
    case 2:
      n = 4;
      v = 5;
      break;
    case 3:
      n = 5;
      v = 7;
      break;
    case 4:
      n = 5;
      v = 6;
      break;
    case 5:
      n = 6;
      v = 7;
      break;
    default:
      break;
    }
  }
  if (n) {
    cats_mpeg_video__put(b, n, v);
    cats_mpeg_video__put(b, 1, level < 0);
    return;
  }
  cats_mpeg_video__put(b, 6, 1);
  cats_mpeg_video__put(b, 6, run);
  if (version == 2)cats_mpeg_video__put(b, 12, (unsigned)level & 4095u);
  else if (level > 127) {
    cats_mpeg_video__put(b, 8, 0);
    cats_mpeg_video__put(b, 8, (unsigned)level);
  } else if (level < -127) {
    cats_mpeg_video__put(b, 8, 128);
    cats_mpeg_video__put(b, 8, (unsigned)level & 255u);
  } else cats_mpeg_video__put(b, 8, (unsigned)level & 255u);
}
/* v1521: H.262 Tables B.14/B.15 numeric codewords (sign excluded).
 * A run indexes a contiguous range of positive levels; lengths in high byte.
 * Bit 3 opts into complete VLCs; bit 2 selects table one for intra only.
 * Legacy callers keep the historical sparse table-zero/escape output. */
static const uint8_t cats_mpeg_video__vlc_offset[33] = {0, 40, 58, 63, 67, 70, 73, 76, 78, 80, 82, 84, 86, 88, 90, 92, 94, 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111};
static const uint16_t cats_mpeg_video__vlc_codes[2][111] = {
  {
    0x0203, 0x0404, 0x0505, 0x0706, 0x0826, 0x0821, 0x0a0a, 0x0c1d, 0x0c18, 0x0c13, 0x0c10, 0x0d1a,
    0x0d19, 0x0d18, 0x0d17, 0x0e1f, 0x0e1e, 0x0e1d, 0x0e1c, 0x0e1b, 0x0e1a, 0x0e19, 0x0e18, 0x0e17,
    0x0e16, 0x0e15, 0x0e14, 0x0e13, 0x0e12, 0x0e11, 0x0e10, 0x0f18, 0x0f17, 0x0f16, 0x0f15, 0x0f14,
    0x0f13, 0x0f12, 0x0f11, 0x0f10, 0x0303, 0x0606, 0x0825, 0x0a0c, 0x0c1b, 0x0d16, 0x0d15, 0x0f1f,
    0x0f1e, 0x0f1d, 0x0f1c, 0x0f1b, 0x0f1a, 0x0f19, 0x1013, 0x1012, 0x1011, 0x1010, 0x0405, 0x0704,
    0x0a0b, 0x0c14, 0x0d14, 0x0507, 0x0824, 0x0c1c, 0x0d13, 0x0506, 0x0a0f, 0x0c12, 0x0607, 0x0a09,
    0x0d12, 0x0605, 0x0c1e, 0x1014, 0x0604, 0x0c15, 0x0707, 0x0c11, 0x0705, 0x0d11, 0x0827, 0x0d10,
    0x0823, 0x101a, 0x0822, 0x1019, 0x0820, 0x1018, 0x0a0e, 0x1017, 0x0a0d, 0x1016, 0x0a08, 0x1015,
    0x0c1f, 0x0c1a, 0x0c19, 0x0c17, 0x0c16, 0x0d1f, 0x0d1e, 0x0d1d, 0x0d1c, 0x0d1b, 0x101f, 0x101e,
    0x101d, 0x101c, 0x101b
  },
  {
    0x0202, 0x0306, 0x0407, 0x051c, 0x051d, 0x0605, 0x0604, 0x077b, 0x077c, 0x0823, 0x0822, 0x08fa,
    0x08fb, 0x08fe, 0x08ff, 0x0e1f, 0x0e1e, 0x0e1d, 0x0e1c, 0x0e1b, 0x0e1a, 0x0e19, 0x0e18, 0x0e17,
    0x0e16, 0x0e15, 0x0e14, 0x0e13, 0x0e12, 0x0e11, 0x0e10, 0x0f18, 0x0f17, 0x0f16, 0x0f15, 0x0f14,
    0x0f13, 0x0f12, 0x0f11, 0x0f10, 0x0302, 0x0506, 0x0779, 0x0827, 0x0820, 0x0d16, 0x0d15, 0x0f1f,
    0x0f1e, 0x0f1d, 0x0f1c, 0x0f1b, 0x0f1a, 0x0f19, 0x1013, 0x1012, 0x1011, 0x1010, 0x0505, 0x0707,
    0x08fc, 0x0a0c, 0x0d14, 0x0507, 0x0826, 0x0c1c, 0x0d13, 0x0606, 0x08fd, 0x0c12, 0x0607, 0x0904,
    0x0d12, 0x0706, 0x0c1e, 0x1014, 0x0704, 0x0c15, 0x0705, 0x0c11, 0x0778, 0x0d11, 0x077a, 0x0d10,
    0x0821, 0x101a, 0x0825, 0x1019, 0x0824, 0x1018, 0x0905, 0x1017, 0x0907, 0x1016, 0x0a0d, 0x1015,
    0x0c1f, 0x0c1a, 0x0c19, 0x0c17, 0x0c16, 0x0d1f, 0x0d1e, 0x0d1d, 0x0d1c, 0x0d1b, 0x101f, 0x101e,
    0x101d, 0x101c, 0x101b
  }
};
static inline void cats_mpeg_video__ac_tools(cats_mpeg_video__bw *b, unsigned run, int level, unsigned ver, unsigned tools, unsigned intra)
{
  if (!(tools & 8u) || (ver != 1u && ver != 2u)) {
    cats_mpeg_video__ac(b, run, level, ver);
    return;
  }
  /* MPEG-1 uses the same table-zero VLCs but its own 8/16-bit escape. */
  unsigned a = (unsigned)(level < 0 ? -level : level), alt = ver == 2u && intra && ((tools & 4u) != 0u);
  if (run < 32u && a && a <= (unsigned)(cats_mpeg_video__vlc_offset[run + 1u] - cats_mpeg_video__vlc_offset[run])) {
    unsigned code = cats_mpeg_video__vlc_codes[alt][cats_mpeg_video__vlc_offset[run] + a - 1u];
    cats_mpeg_video__put(b, code >> 8, code & 255u);
    cats_mpeg_video__put(b, 1, level < 0);
    return;
  }
  if (ver == 1u) {
    cats_mpeg_video__ac(b, run, level, ver);
    return;
  }
  cats_mpeg_video__put(b, 6, 1);
  cats_mpeg_video__put(b, 6, run);
  cats_mpeg_video__put(b, 12, (unsigned)level & 4095u);
}
static inline void cats_mpeg_video__eob_tools(cats_mpeg_video__bw *b, unsigned tools, unsigned intra)
{
  if (intra && (tools & 4u))cats_mpeg_video__put(b, 4, 6);
  else cats_mpeg_video__put(b, 2, 2);
}
static inline void cats_mpeg_video__block(cats_mpeg_video__bw *b, const uint8_t *p, unsigned w, unsigned h, unsigned x, unsigned y, const double *basis, unsigned q, unsigned ver, int *pred, unsigned chroma, size_t *nonzero)
{
  double tmp[64], d[64];
  for (unsigned r = 0; r < 8; r++)for (unsigned u = 0; u < 8; u++) {
      double s = 0;
      for (unsigned c = 0; c < 8; c++) {
        unsigned xx = x + c < w ? x + c : w - 1u, yy = y + r < h ? y + r : h - 1u;
        s += p[(size_t)yy * w + xx] * basis[u * 8u+c];
      }
      tmp[r * 8u+u] = s;
    }
  for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
      double s = 0;
      for (unsigned r = 0; r < 8; r++)s += tmp[r * 8u+u] * basis[v * 8u+r];
      d[v * 8u+u] = s;
    }
  int dc = (int)floor(d[0] / 8.0 + 0.5);
  if (dc < 0)dc = 0;
  if (dc > 255)dc = 255;
  cats_mpeg_video__dc(b, dc - *pred, chroma);
  *pred = dc;
  unsigned run = 0;
  for (unsigned k = 1; k < 64; k++) {
    unsigned i = cats_mpeg_video__scan[k];
    double z = d[i] * 8.0 / (q * cats_mpeg_video__matrix[i]);
    int l = (int)(z < 0 ? ceil(z - 0.5) : floor(z + 0.5));
    int lim = ver == 1 ? 255 : 2047;
    if (l > lim)l = lim;
    if (l < -lim)l = -lim;
    if (!l) {
      run++;
      continue;
    }
    cats_mpeg_video__ac(b, run, l, ver);
    run = 0;
    (*nonzero)++;
  }
  cats_mpeg_video__put(b, 2, 2);
}
static inline void cats_mpeg_video__sequence_profile_quant(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned br, unsigned vbv, unsigned c422, unsigned profile, unsigned interlace, const cats_mpeg_video_quant_config *quant)
{
  cats_mpeg_video__start(b, 0xb3);
  cats_mpeg_video__put(b, 12, c->width);
  cats_mpeg_video__put(b, 12, c->height);
  cats_mpeg_video__put(b, 4, 1);
  cats_mpeg_video__put(b, 4, c->frame_rate_code);
  cats_mpeg_video__put(b, 18, br);
  cats_mpeg_video__put(b, 1, 1);
  cats_mpeg_video__put(b, 10, vbv);
  cats_mpeg_video__put(b, 1, 0);
  cats_mpeg_video__load_matrix(b, quant ? quant->intra : NULL);
  cats_mpeg_video__load_matrix(b, quant ? quant->non_intra : NULL);
  if (c->version == 2) {
    cats_mpeg_video__start(b, 0xb5);
    cats_mpeg_video__put(b, 4, 1);
    cats_mpeg_video__put(b, 8, profile);
    cats_mpeg_video__put(b, 1, !interlace);
    cats_mpeg_video__put(b, 2, c422 ? 2u : 1u);
    cats_mpeg_video__put(b, 2, 0);
    cats_mpeg_video__put(b, 2, 0);
    cats_mpeg_video__put(b, 12, br >> 18);
    cats_mpeg_video__put(b, 1, 1);
    cats_mpeg_video__put(b, 8, vbv >> 10);
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 2, 0);
    cats_mpeg_video__put(b, 5, 0);
  }
}
static inline void cats_mpeg_video__sequence_profile_ex(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned br, unsigned vbv, unsigned c422, unsigned profile, unsigned interlace)
{
  cats_mpeg_video__sequence_profile_quant(b, c, br, vbv, c422, profile, interlace, NULL);
}
static inline void cats_mpeg_video__sequence_profile(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned br, unsigned vbv, unsigned c422, unsigned profile)
{
  cats_mpeg_video__sequence_profile_ex(b, c, br, vbv, c422, profile, 0);
}
static inline void cats_mpeg_video__sequence_fmt(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned br, unsigned vbv, unsigned c422)
{
  cats_mpeg_video__sequence_profile(b, c, br, vbv, c422, c422 ? 0x85u : 0x48u);
}
static inline void cats_mpeg_video__sequence(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned br, unsigned vbv)
{
  cats_mpeg_video__sequence_fmt(b, c, br, vbv, 0);
}
static inline void cats_mpeg_video__picture_header_tools(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned nominal, unsigned temporal, unsigned c422, unsigned interlace, unsigned tools)
{
  unsigned seconds = (unsigned)((frame / nominal) % 86400u);
  if (!temporal) {
    cats_mpeg_video__start(b, 0xb8);
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 5, seconds / 3600u);
    cats_mpeg_video__put(b, 6, seconds / 60u % 60u);
    cats_mpeg_video__put(b, 1, 1);
    cats_mpeg_video__put(b, 6, seconds % 60u);
    cats_mpeg_video__put(b, 6, (unsigned)(frame % nominal));
    cats_mpeg_video__put(b, 1, 1);
    cats_mpeg_video__put(b, 1, 0);
  }
  cats_mpeg_video__start(b, 0);
  cats_mpeg_video__put(b, 10, temporal);
  cats_mpeg_video__put(b, 3, temporal ? 2 : 1);
  cats_mpeg_video__put(b, 16, 65535);
  if (temporal) {
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 3, c->version == 1 ? 2 : 7);
  }
  cats_mpeg_video__put(b, 1, 0);
  if (c->version == 2) {
    cats_mpeg_video__start(b, 0xb5);
    cats_mpeg_video__put(b, 4, 8);
    cats_mpeg_video__put(b, 16, temporal ? 0x22ff : 0xffff);
    cats_mpeg_video__put(b, 2, cats_mpeg_video__dc_code(tools));
    cats_mpeg_video__put(b, 2, 3);
    cats_mpeg_video__put(b, 1, interlace == 1u);
    cats_mpeg_video__put(b, 1, !interlace);
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 1, (tools >> 1) & 1u);
    cats_mpeg_video__put(b, 1, (tools >> 2) & 1u);
    cats_mpeg_video__put(b, 1, tools & 1u);
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 1, !c422 && !interlace);
    cats_mpeg_video__put(b, 1, !interlace);
    cats_mpeg_video__put(b, 1, 0);
  }
}
static inline void cats_mpeg_video__picture_header_fmt_ex(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned nominal, unsigned temporal, unsigned c422, unsigned interlace)
{
  cats_mpeg_video__picture_header_tools(b, c, frame, nominal, temporal, c422, interlace, 0);
}
static inline void cats_mpeg_video__picture_header_fmt(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned nominal, unsigned temporal, unsigned c422)
{
  cats_mpeg_video__picture_header_fmt_ex(b, c, frame, nominal, temporal, c422, 0);
}
static inline void cats_mpeg_video__picture_header(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned nominal, unsigned temporal)
{
  cats_mpeg_video__picture_header_fmt(b, c, frame, nominal, temporal, 0);
}
static inline void cats_mpeg_video__picture(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, const uint8_t *p, size_t frame, unsigned nominal, unsigned q, const double *basis, size_t *nz)
{
  unsigned w = c->width, h = c->height, mw = (w + 15u) / 16u, mh = (h + 15u) / 16u;
  cats_mpeg_video__picture_header(b, c, frame, nominal, 0);
  for (unsigned my = 0; my < mh; my++) {
    cats_mpeg_video__start(b, my + 1u);
    cats_mpeg_video__put(b, 5, q);
    cats_mpeg_video__put(b, 1, 0);
    int pred[3] = {128, 128, 128};
    for (unsigned mx = 0; mx < mw; mx++) {
      cats_mpeg_video__put(b, 1, 1);
      cats_mpeg_video__put(b, 1, 1);
      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3u, pw = ch ? w / 2u : w, ph = ch ? h / 2u : h;
        const uint8_t *plane = p + (ch ? (size_t)w * h + (ch - 1u) * (size_t)w * h / 4u : 0u);
        unsigned x = ch ? mx * 8u : mx * 16u+(k % 2u) * 8u, y = ch ? my * 8u : my * 16u+(k / 2u) * 8u;
        cats_mpeg_video__block(b, plane, pw, ph, x, y, basis, q, c->version, &pred[ch], ch != 0, nz);
      }
    }
  }
  if (b->bits % 8u)cats_mpeg_video__put(b, 8u-(unsigned)(b->bits % 8u), 0);
}
/* Tight contiguous Y,U,V planes, frames consecutive. Dimensions even; MPEG-2
 * Main Profile/Main Level progressive up to 720x576 and 10,368,000 luma/s.
 * MPEG-1: up to 720x576, constrained_parameters_flag=0. Frame rate codes
 * 1..8 follow sequence_header. A bounded per-picture budget is enforced by
 * raising q when necessary; no inter prediction or CBR mux/VBV simulation. */
static inline int cats_mpeg_video_encode(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, uint8_t **out, size_t *out_bytes, cats_mpeg_video_stats *stats)
{
  static const unsigned rn[8] = {24000, 24, 25, 30000, 30, 50, 60000, 60}, rd[8] = {1001, 1, 1, 1001, 1, 1, 1001, 1}, nom[8] = {24, 24, 25, 30, 30, 50, 60, 60};
  if (!src || !c || !out || !out_bytes || !frames || (c->version != 1 && c->version != 2) || !c->width || !c->height || c->width > 720 || c->height > 576 || (c->width & 1u) || (c->height & 1u) || c->quantiser < 1 || c->quantiser > 31 || c->frame_rate_code < 1||c->frame_rate_code > 8)return -1;
  unsigned f = c->frame_rate_code - 1u;
  size_t pixels = (size_t)c->width * c->height, fb = pixels + pixels / 2u;
  if (frames > SIZE_MAX / fb || src_bytes != frames * fb || (c->version == 2 && (rn[f] > 30u * rd[f] || (uint64_t)pixels * rn[f] > 10368000ull * rd[f])))return -1;
  unsigned br = 37500u, vbv = 112u;
  size_t budget = (size_t)((uint64_t)br * 400u * rd[f] / (8u * rn[f]));
  double basis[64];
  for (unsigned u = 0; u < 8; u++)for (unsigned x = 0; x < 8; x++)basis[u * 8u+x] = (u ? 0.5 : 0.3535533905932737622) * cos(3.14159265358979323846 * (2u * x + 1u) * u / 16.0);
  cats_mpeg_video__bw b = {NULL, 0, 0, 0};
  cats_mpeg_video_stats st = {frames, 0, 0, 0};
  cats_mpeg_video__sequence(&b, c, br, vbv);
  for (size_t i = 0; i < frames; i++) {
    size_t mark = b.bits, nz = 0;
    unsigned q = c->quantiser;
    for (;;) {
      b.bits = mark;
      nz = 0;
      cats_mpeg_video__picture(&b, c, src + i * fb, i, nom[f], q, basis, &nz);
      if (b.bad) {
        free(b.p);
        return -2;
      }
      if ((b.bits - mark) / 8u <= budget)break;
      if (q == 31) {
        free(b.p);
        return -3;
      }
      q++;
    }
    st.nonzero_ac += nz;
    if (q > st.max_quantiser)st.max_quantiser = q;
  }
  cats_mpeg_video__start(&b, 0xb7);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.bytes = b.bits / 8u;
  *out = b.p;
  *out_bytes = st.bytes;
  if (stats) * stats = st;
  return 0;
}
/* v1384: actual forward prediction + DCT residuals, closed I/P GOPs. */
typedef struct {
  size_t i_frames, p_frames, intra_mb, inter_mb, residual_mb, nonzero_motion_mb, bytes;
  unsigned max_quantiser;
} cats_mpeg_video_ip_stats;
typedef struct {
  int16_t q[8][64];
  uint8_t recon[8][64];
  uint64_t sse;
  unsigned cbp;
  int dx, dy;
} cats_mpeg_video__candidate;
static inline unsigned cats_mpeg_video__plane_offset(unsigned ch, unsigned w, unsigned h)
{
  return ch ? w * h + (ch - 1u) * w * h / 4u : 0u;
}
static inline unsigned cats_mpeg_video__block_x(unsigned k, unsigned mx)
{
  return k < 4 ? mx * 16u+(k % 2u) * 8u : mx * 8u;
}
static inline unsigned cats_mpeg_video__block_y(unsigned k, unsigned my)
{
  return k < 4 ? my * 16u+(k / 2u) * 8u : my * 8u;
}
/* v1516: common 420/422 block layout (H.262 Fig. 6-10/6-11). */
static inline unsigned cats_mpeg_video__fmt_ch(unsigned k)
{
  return k < 4 ? 0 : 1u+(k & 1u);
}
static inline unsigned cats_mpeg_video__fmt_off(unsigned ch, unsigned w, unsigned h, unsigned c422)
{
  return ch ? w * h + (ch - 1u) * w * h / (c422 ? 2u : 4u) : 0u;
}
static inline unsigned cats_mpeg_video__fmt_y(unsigned k, unsigned my, unsigned c422)
{
  return k < 4 ? my * 16u+(k / 2u) * 8u : c422 ? my * 16u+((k - 4u) / 2u) * 8u : my * 8u;
}
/* v1518: field-DCT rearranges rows, not the reference picture. 420 chroma
 * remains one frame block per plane; 422 uses two interleaved field blocks. */
static inline unsigned cats_mpeg_video__dct_step(unsigned k, unsigned c422, unsigned field)
{
  return field && (k < 4u || c422) ? 2u : 1u;
}
static inline unsigned cats_mpeg_video__dct_y(unsigned k, unsigned my, unsigned c422, unsigned field)
{
  return cats_mpeg_video__dct_step(k, c422, field) == 2u ? my * 16u+(k < 4u ? k / 2u : (k - 4u) / 2u) : cats_mpeg_video__fmt_y(k, my, c422);
}
static inline void cats_mpeg_video__make_candidate_tools(cats_mpeg_video__candidate *a, const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned q, unsigned ver, const double *basis, int intra, int dx, int dy, unsigned c422, unsigned keep, unsigned field, unsigned tools, const cats_mpeg_video_quant_config *quant)
{
  a->sse = 0;
  a->cbp = 0;
  a->dx = dx;
  a->dy = dy;
  unsigned blocks = c422 ? 8u : 6u, qs = cats_mpeg_video__scale_for(q, tools);
  const uint8_t *scan = cats_mpeg_video__scan_for(tools);
  for (unsigned k = 0; k < blocks; k++) {
    unsigned ch = cats_mpeg_video__fmt_ch(k), pw = ch ? w / 2u : w, off = cats_mpeg_video__fmt_off(ch, w, h, c422), x = cats_mpeg_video__block_x(k, mx), y = cats_mpeg_video__dct_y(k, my, c422, field);
    const uint8_t *s = src + off + (size_t)y * pw + x,*p = intra ? NULL : ref + off + (size_t)((int)y + dy / (ch && !c422 ? 2 : 1)) * pw + (unsigned)((int)x + dx / (ch ? 2 : 1));
    pw *= cats_mpeg_video__dct_step(k, c422, field);
    const uint8_t *matrix = cats_mpeg_video__quant_matrix(quant, ch != 0, intra);
    double tmp[64], coef[64];
    int iq[64], sum = 0;
    unsigned nz = 0;
    for (unsigned r = 0; r < 8; r++)for (unsigned u = 0; u < 8; u++) {
        double t = 0;
        for (unsigned c = 0; c < 8; c++)t += ((int)s[r * pw + c] - (intra ? 0 : p[r * pw + c])) * basis[u * 8u+c];
        tmp[r * 8u+u] = t;
      }
    for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
        double t = 0;
        for (unsigned r = 0; r < 8; r++)t += tmp[r * 8u+u] * basis[v * 8u+r];
        coef[v * 8u+u] = t;
      }
    for (unsigned index = 0; index < 64; index++) {
      unsigned i = keep == 64u ? index : scan[index];
      int l, d;
      double z = fabs(coef[i]);
      if (intra && i == 0) {
        unsigned p = cats_mpeg_video__dc_code(tools), step = 8u >> p;
        int max = (256 << p) -1;
        l = (int)floor(coef[0] / step + 0.5);
        if (l < 0)l = 0;
        if (l > max)l = max;
        d = l * (int)step;
      } else {
        int lim = ver == 1 ? 255 : 2047;
        /* Intra: nearest to l*q*W/8. Inter: nearest to (2*l+1)*q.
         * Zero is a separate candidate with a wider deadzone. */
        if (!intra && matrix) {
          unsigned weight = qs * matrix[i];
          double step = weight / 16.0;
          l = z < 0.75 * step ? 0 : (int)floor(z / step);
          if (l > lim)l = lim;
          d = l ? (2 * l + 1) * (int)weight / 32 : 0;
        } else if (tools & 2u) {
          /* H.262 inverse quantisation, including odd nonlinear scales. */
          if (intra)l = (int)floor(z * 16.0 / (qs * matrix[i]) + 0.5);
          else l = z < 0.75 * qs ? 0 : (int)floor(z / qs);
          if (l > lim)l = lim;
          d = intra ? l * (int)qs * matrix[i] / 16 : (l ? (2 * l + 1) * (int)qs / 2 : 0);
        } else {
          if (intra)l = (int)floor(z * 8.0 / (q * matrix[i]) + 0.5);
          else l = z < 1.5 * q ? 0 : (int)floor(z / (2.0 * q));
          if (l > lim)l = lim;
          d = intra ? l * (int)q * matrix[i] / 8 : (l ? (2 * l + 1) * (int)q : 0);
        }
        if (l && ver == 1)d = (d - 1) | 1;
        if (coef[i] < 0) {
          l = -l;
          d = -d;
        }
      }
      if (index >= keep && !(intra && i == 0)) {
        l = 0;
        d = 0;
      }
      if (d > 2047)d = 2047;
      if (d < -2048)d = -2048;
      a->q[k][i] = (int16_t)l;
      iq[i] = d;
      sum += d;
      nz |= l != 0;
    }
    if (nz || intra) {
      if (ver == 2 && sum % 2 == 0)iq[63] += iq[63] % 2 == 0 ? 1 : -1;
    }
    if (nz)a->cbp |= 1u << (blocks - 1u-k);
    if (!nz && !intra) {
      for (unsigned r = 0; r < 8; r++)for (unsigned c = 0; c < 8; c++) {
          int d = (int)s[r * pw + c] - p[r * pw + c];
          a->recon[k][r * 8u+c] = p[r * pw + c];
          a->sse += (uint64_t)(d * d);
        }
      continue;
    }
    for (unsigned v = 0; v < 8; v++)for (unsigned x2 = 0; x2 < 8; x2++) {
        double t = 0;
        for (unsigned u = 0; u < 8; u++)t += iq[v * 8u+u] * basis[u * 8u+x2];
        tmp[v * 8u+x2] = t;
      }
    for (unsigned r = 0; r < 8; r++)for (unsigned c = 0; c < 8; c++) {
        double t = 0;
        for (unsigned v = 0; v < 8; v++)t += tmp[v * 8u+c] * basis[v * 8u+r];
        int d = (int)floor(t + 0.5) + (intra ? 0 : p[r * pw + c]);
        if (d < 0)d = 0;
        if (d > 255)d = 255;
        a->recon[k][r * 8u+c] = (uint8_t)d;
        d = (int)s[r * pw + c] - d;
        a->sse += (uint64_t)(d * d);
      }
  }
}
static inline void cats_mpeg_video__make_candidate_fmt_ex(cats_mpeg_video__candidate *a, const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned q, unsigned ver, const double *basis, int intra, int dx, int dy, unsigned c422, unsigned keep, unsigned field)
{
  cats_mpeg_video__make_candidate_tools(a, src, ref, w, h, mx, my, q, ver, basis, intra, dx, dy, c422, keep, field, 0, NULL);
}
static inline void cats_mpeg_video__make_candidate_fmt(cats_mpeg_video__candidate *a, const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned q, unsigned ver, const double *basis, int intra, int dx, int dy, unsigned c422, unsigned keep)
{
  cats_mpeg_video__make_candidate_fmt_ex(a, src, ref, w, h, mx, my, q, ver, basis, intra, dx, dy, c422, keep, 0);
}
static inline void cats_mpeg_video__make_candidate(cats_mpeg_video__candidate *a, const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned q, unsigned ver, const double *basis, int intra, int dx, int dy)
{
  cats_mpeg_video__make_candidate_fmt(a, src, ref, w, h, mx, my, q, ver, basis, intra, dx, dy, 0, 64u);
}
static inline void cats_mpeg_video__mv(cats_mpeg_video__bw *b, int diff)
{
  /* f_code=2, wrap into [-32,31] halfpel units. */
  static const uint8_t code[17] = {1, 1, 1, 1, 3, 5, 4, 3, 11, 10, 9, 17, 16, 15, 14, 13, 12}, len[17] = {1, 2, 3, 4, 6, 7, 7, 7, 9, 9, 9, 10, 10, 10, 10, 10, 10};
  if (diff > 31)diff -= 64;
  if (diff < -32)diff += 64;
  if (!diff) {
    cats_mpeg_video__put(b, 1, 1);
    return;
  }
  unsigned mag = (unsigned)(diff < 0 ? -diff : diff) -1u, i = (mag >> 1) +1u;
  cats_mpeg_video__put(b, len[i], code[i]);
  cats_mpeg_video__put(b, 1, diff < 0);
  cats_mpeg_video__put(b, 1, mag & 1u);
}
static inline void cats_mpeg_video__cbp(cats_mpeg_video__bw *b, unsigned cbp)
{
  /* H.262 Table B-9, indexed by the six-bit coded_block_pattern. */
  static const uint8_t code[64] = {1, 11, 9, 13, 13, 23, 19, 31, 12, 22, 18, 30, 19, 27, 23, 19, 11, 21, 17, 29, 17, 25, 21, 17, 15, 15, 13, 3, 15, 11, 7, 7, 10, 20, 16, 28, 14, 14, 12, 2, 16, 24, 20, 16, 14, 10, 6, 6, 18, 26, 22, 18, 13, 9, 5, 5, 12, 8, 4, 4, 7, 10, 8, 12};
  static const uint8_t len[64] = {9, 5, 5, 6, 4, 7, 7, 8, 4, 7, 7, 8, 5, 8, 8, 8, 4, 7, 7, 8, 5, 8, 8, 8, 6, 8, 8, 9, 5, 8, 8, 9, 4, 7, 7, 8, 6, 8, 8, 9, 5, 8, 8, 8, 5, 8, 8, 9, 5, 8, 8, 8, 5, 8, 8, 9, 5, 8, 8, 9, 3, 5, 5, 6};
  cats_mpeg_video__put(b, len[cbp], code[cbp]);
}
static inline void cats_mpeg_video__cbp_fmt(cats_mpeg_video__bw *b, unsigned cbp, unsigned c422)
{
  cats_mpeg_video__cbp(b, c422 ? cbp >> 2 : cbp);
  if (c422)cats_mpeg_video__put(b, 2, cbp & 3u);
}
static inline void cats_mpeg_video__emit_mb_tools(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned intra, unsigned p_frame, unsigned ver, int pred[3], int mv[2], int scale, unsigned c422, unsigned interlace, unsigned field, unsigned tools)
{
  cats_mpeg_video__put(b, 1, 1); /* macroblock_address_increment=1 */
  if (intra) {
    cats_mpeg_video__put(b, p_frame ? 5 : 1, p_frame ? 3 : 1);
    if (interlace)cats_mpeg_video__put(b, 1, field);
    mv[0] = mv[1] = 0;
  } else {
    cats_mpeg_video__put(b, a->cbp ? 1 : 3, 1);
    if (interlace) {
      cats_mpeg_video__put(b, 2, 2);
      if (a->cbp)cats_mpeg_video__put(b, 1, field);
    }
    cats_mpeg_video__mv(b, scale * a->dx - mv[0]);
    cats_mpeg_video__mv(b, scale * a->dy - mv[1]);
    mv[0] = scale * a->dx;
    mv[1] = scale * a->dy;
    pred[0] = pred[1] = pred[2] = cats_mpeg_video__dc_reset(tools);
    if (a->cbp)cats_mpeg_video__cbp_fmt(b, a->cbp, c422);
  }
  unsigned blocks = c422 ? 8u : 6u;
  for (unsigned k = 0; k < blocks; k++) {
    if (!intra && !(a->cbp & (1u << (blocks - 1u-k))))continue;
    unsigned first = 0, run = 0;
    if (intra) {
      unsigned ch = cats_mpeg_video__fmt_ch(k);
      int dc = a->q[k][0];
      cats_mpeg_video__dc(b, dc - pred[ch], ch != 0);
      pred[ch] = dc;
      first = 1;
    } else if (a->q[k][0] == 1 || a->q[k][0] == -1) {
      cats_mpeg_video__put(b, 2, a->q[k][0] < 0 ? 3 : 2);
      first = 1;
    }
    for (unsigned j = first; j < 64; j++) {
      int l = a->q[k][cats_mpeg_video__scan_for(tools)[j]];
      if (l) {
        cats_mpeg_video__ac_tools(b, run, l, ver, tools, intra);
        run = 0;
      } else run++;
    }
    cats_mpeg_video__eob_tools(b, tools, intra);
  }
}
static inline void cats_mpeg_video__emit_mb_units_fmt_ex(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned intra, unsigned p_frame, unsigned ver, int pred[3], int mv[2], int scale, unsigned c422, unsigned interlace, unsigned field)
{
  cats_mpeg_video__emit_mb_tools(b, a, intra, p_frame, ver, pred, mv, scale, c422, interlace, field, 0);
}
static inline void cats_mpeg_video__emit_mb_units_fmt(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned intra, unsigned p_frame, unsigned ver, int pred[3], int mv[2], int scale, unsigned c422)
{
  cats_mpeg_video__emit_mb_units_fmt_ex(b, a, intra, p_frame, ver, pred, mv, scale, c422, 0, 0);
}
static inline void cats_mpeg_video__emit_mb_units(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned intra, unsigned p_frame, unsigned ver, int pred[3], int mv[2], int scale)
{
  cats_mpeg_video__emit_mb_units_fmt(b, a, intra, p_frame, ver, pred, mv, scale, 0);
}
static inline void cats_mpeg_video__emit_mb(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned intra, unsigned p_frame, unsigned ver, int pred[3], int mv[2])
{
  cats_mpeg_video__emit_mb_units(b, a, intra, p_frame, ver, pred, mv, 2);
}
/* Integer motion search restricted to even luma displacements (integer chroma)
 * and padded-frame bounds. Subsampled luma SAD shortlists one candidate. */
static inline void cats_mpeg_video__search(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned radius, int *bx, int *by)
{
  int x = (int)(mx * 16u), y = (int)(my * 16u);
  unsigned best = ~0u;
  *bx = *by = 0;
  for (int dy = -(int)radius; dy <= (int)radius; dy += 2)for (int dx = -(int)radius; dx <= (int)radius; dx += 2) {
      if (x + dx < 0 || y + dy < 0 || x+dx+16>(int)w || y + dy + 16 > (int)h)continue;
      unsigned sad = 0;
      for (int r = 0; r < 16; r += 2)for (int c = 0; c < 16; c += 2) {
          int d = src[(size_t)(y + r) * w + (unsigned)(x + c)] - ref[(size_t)(y + dy + r) * w + (unsigned)(x + dx + c)];
          sad += (unsigned)(d < 0 ? -d : d);
        }
      sad += 2u * (unsigned)(abs(dx) + abs(dy));
      if (sad < best) {
        best = sad;
        *bx = dx;
        *by = dy;
      }
    }
}
static inline void cats_mpeg_video__ip_picture(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned temporal, unsigned nominal, unsigned q, const double *basis, const uint8_t *src, const uint8_t *ref, uint8_t *cur, unsigned w, unsigned h, unsigned radius, cats_mpeg_video_ip_stats *st)
{
  cats_mpeg_video__picture_header(b, c, frame, nominal, temporal);
  for (unsigned my = 0; my < h / 16u; my++) {
    cats_mpeg_video__start(b, my + 1u);
    cats_mpeg_video__put(b, 5, q);
    cats_mpeg_video__put(b, 1, 0);
    int pred[3] = {128, 128, 128}, mv[2] = {0, 0};
    for (unsigned mx = 0; mx < w / 16u; mx++) {
      cats_mpeg_video__candidate a, z;
      cats_mpeg_video__make_candidate(&a, src, NULL, w, h, mx, my, q, c->version, basis, 1, 0, 0);
      unsigned intra = 1;
      const cats_mpeg_video__candidate *winner = &a;
      if (temporal) {
        int dx, dy;
        cats_mpeg_video__search(src, ref, w, h, mx, my, radius, &dx, &dy);
        cats_mpeg_video__make_candidate(&z, src, ref, w, h, mx, my, q, c->version, basis, 0, dx, dy);
        size_t mark = b->bits;
        int tp[3], tm[2];
        memcpy(tp, pred, sizeof(tp));
        memcpy(tm, mv, sizeof(tm));
        cats_mpeg_video__emit_mb(b, &a, 1, 1, c->version, tp, tm);
        size_t ab = b->bits - mark;
        b->bits = mark;
        memcpy(tp, pred, sizeof(tp));
        memcpy(tm, mv, sizeof(tm));
        cats_mpeg_video__emit_mb(b, &z, 0, 1, c->version, tp, tm);
        size_t zb = b->bits - mark;
        b->bits = mark;
        uint64_t lambda = (uint64_t)q * q * 4u;
        if (z.sse + lambda * zb <= a.sse + lambda * ab) {
          winner = &z;
          intra = 0;
        }
      }
      cats_mpeg_video__emit_mb(b, winner, intra, temporal != 0, c->version, pred, mv);
      if (intra)st->intra_mb++;
      else {
        st->inter_mb++;
        if (winner->cbp)st->residual_mb++;
        if (winner->dx || winner->dy)st->nonzero_motion_mb++;
      }
      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3u, pw = ch ? w / 2u : w, off = cats_mpeg_video__plane_offset(ch, w, h), x = cats_mpeg_video__block_x(k, mx), y = cats_mpeg_video__block_y(k, my);
        for (unsigned r = 0; r < 8; r++)memcpy(cur + off + (size_t)(y + r) * pw + x, winner->recon[k] + r * 8u, 8u);
      }
    }
  }
  if (b->bits % 8u)cats_mpeg_video__put(b, 8u-(unsigned)(b->bits % 8u), 0);
}
/* gop=1..1024, radius even 0..8. Output is standard I/P MPEG-1 or MPEG-2
 * with local closed-loop reconstruction and no B pictures. Approximate
 * floating-point IDCT may differ by +/-1 from an independent decoder. */
static inline int cats_mpeg_video_encode_ip(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, unsigned gop, unsigned radius, uint8_t **out, size_t *out_bytes, cats_mpeg_video_ip_stats *stats)
{
  static const unsigned rn[8] = {24000, 24, 25, 30000, 30, 50, 60000, 60}, rd[8] = {1001, 1, 1, 1001, 1, 1, 1001, 1}, nom[8] = {24, 24, 25, 30, 30, 50, 60, 60};
  if (!src || !c || !out || !out_bytes || !frames || !gop || gop > 1024u || radius > 8u || (radius & 1u) || (c->version != 1 && c->version != 2) || !c->width || !c->height || c->width > 720 || c->height > 576 || (c->width & 1u) || (c->height & 1u) || c->quantiser < 1 || c->quantiser > 31 || c->frame_rate_code < 1||c->frame_rate_code > 8)return -1;
  unsigned f = c->frame_rate_code - 1u, w = (c->width + 15u) & ~15u, h = (c->height + 15u) & ~15u;
  size_t pixels = (size_t)c->width * c->height, fb = pixels + pixels / 2u, pfb = (size_t)w * h * 3u / 2u;
  if (frames > SIZE_MAX / fb || src_bytes != frames * fb || (c->version == 2 && (rn[f] > 30u * rd[f] || (uint64_t)pixels * rn[f] > 10368000ull * rd[f])))return -1;
  unsigned br = 37500u;
  size_t budget = (size_t)((uint64_t)br * 400u * rd[f] / (8u * rn[f]));
  double basis[64];
  for (unsigned u = 0; u < 8; u++)for (unsigned x = 0; x < 8; x++)basis[u * 8u+x] = (u ? 0.5 : 0.3535533905932737622) * cos(3.14159265358979323846 * (2u * x + 1u) * u / 16.0);
  uint8_t *mem = (uint8_t*)malloc(3u * pfb);
  if (!mem)return -2;
  uint8_t *pad = mem,*ref = mem + pfb,*cur = mem + 2u * pfb;
  cats_mpeg_video__bw b = {NULL, 0, 0, 0};
  cats_mpeg_video_ip_stats st = {0, 0, 0, 0, 0, 0, 0, 0};
  cats_mpeg_video__sequence(&b, c, br, 112u);
  for (size_t i = 0; i < frames; i++) {
    for (unsigned ch = 0; ch < 3; ch++) {
      unsigned sw = c->width / (ch ? 2u : 1u), sh = c->height / (ch ? 2u : 1u), pw = w / (ch ? 2u : 1u), ph = h / (ch ? 2u : 1u);
      const uint8_t *s = src + i * fb + cats_mpeg_video__plane_offset(ch, c->width, c->height);
      uint8_t *d = pad + cats_mpeg_video__plane_offset(ch, w, h);
      for (unsigned y = 0; y < ph; y++)for (unsigned x = 0; x < pw; x++)d[(size_t)y * pw + x] = s[(size_t)(y < sh ? y : sh - 1u) * sw + (x < sw ? x : sw - 1u)];
    }
    size_t mark = b.bits;
    unsigned q = c->quantiser, temporal = (unsigned)(i % gop);
    cats_mpeg_video_ip_stats trial;
    for (;;) {
      b.bits = mark;
      trial = st;
      cats_mpeg_video__ip_picture(&b, c, i, temporal, nom[f], q, basis, pad, ref, cur, w, h, radius, &trial);
      if (b.bad) {
        free(mem);
        free(b.p);
        return -2;
      }
      if ((b.bits - mark) / 8u <= budget)break;
      if (q == 31u) {
        free(mem);
        free(b.p);
        return -3;
      }
      q++;
    }
    st = trial;
    if (temporal)st.p_frames++;
    else st.i_frames++;
    if (q > st.max_quantiser)st.max_quantiser = q;
    uint8_t *t = cur;
    cur = ref;
    ref = t;
  }
  free(mem);
  cats_mpeg_video__start(&b, 0xb7);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.bytes = b.bits / 8u;
  *out = b.p;
  *out_bytes = st.bytes;
  if (stats) * stats = st;
  return 0;
}

/* v1514: progressive MPEG-1/2 closed I/P/B GOPs. Original MPL-2.0 code.
 * B macroblock-type VLC assignments: ITU-T H.262 Table B.4; MPEG-1
 * uses the same non-quantized subset. Full-pixel even luma motion, separate
 * forward/backward predictors, all six 4:2:0 blocks, reconstructed anchors. */
typedef struct {
  unsigned gop, b_frames, radius, b_quantiser;
  size_t max_bytes; /* complete elementary stream cap; 0 = no extra cap */
} cats_mpeg_video_ibp_config;
typedef struct {
  cats_mpeg_video_ip_stats ip; /* I/P-only statistics, bytes = complete ES */
  size_t b_frames, b_intra_mb, b_forward_mb, b_backward_mb, b_bidir_mb;
  size_t b_residual_mb, b_nonzero_motion_mb;
  unsigned max_b_quantiser;
  uint64_t visible_sse;
} cats_mpeg_video_ibp_stats;
static inline void cats_mpeg_video__b_header_tools(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned temporal, unsigned c422, unsigned interlace, unsigned tools)
{
  cats_mpeg_video__start(b, 0);
  cats_mpeg_video__put(b, 10, temporal);
  cats_mpeg_video__put(b, 3, 3);
  cats_mpeg_video__put(b, 16, 65535);
  for (unsigned i = 0; i < 2; i++) {
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 3, c->version == 1 ? 2 : 7);
  }
  cats_mpeg_video__put(b, 1, 0);
  if (c->version == 2) {
    cats_mpeg_video__start(b, 0xb5);
    cats_mpeg_video__put(b, 4, 8);
    cats_mpeg_video__put(b, 16, 0x2222);
    cats_mpeg_video__put(b, 2, cats_mpeg_video__dc_code(tools));
    cats_mpeg_video__put(b, 2, 3);
    cats_mpeg_video__put(b, 1, interlace == 1u);
    cats_mpeg_video__put(b, 1, !interlace);
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 1, (tools >> 1) & 1u);
    cats_mpeg_video__put(b, 1, (tools >> 2) & 1u);
    cats_mpeg_video__put(b, 1, tools & 1u);
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 1, !c422 && !interlace);
    cats_mpeg_video__put(b, 1, !interlace);
    cats_mpeg_video__put(b, 1, 0);
  }
}
static inline void cats_mpeg_video__b_header_fmt_ex(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned temporal, unsigned c422, unsigned interlace)
{
  cats_mpeg_video__b_header_tools(b, c, temporal, c422, interlace, 0);
}
static inline void cats_mpeg_video__b_header_fmt(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned temporal, unsigned c422)
{
  cats_mpeg_video__b_header_fmt_ex(b, c, temporal, c422, 0);
}
static inline void cats_mpeg_video__b_header(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned temporal)
{
  cats_mpeg_video__b_header_fmt(b, c, temporal, 0);
}
/* mode 0 = intra, 1 = forward, 2 = backward, 3 = interpolated. */
static inline void cats_mpeg_video__emit_b_mb_tools(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned mode, unsigned ver, int pred[3], int mv[4], const int vectors[4], int scale, unsigned c422, unsigned interlace, unsigned field, unsigned tools)
{
  cats_mpeg_video__put(b, 1, 1);
  if (!mode) {
    cats_mpeg_video__put(b, 5, 3);
    if (interlace)cats_mpeg_video__put(b, 1, field);
    mv[0] = mv[1] = mv[2] = mv[3] = 0;
  } else {
    cats_mpeg_video__put(b, mode == 3 ? 2u : mode == 2 ? 3u : 4u, 2u+(a->cbp != 0));
    if (interlace) {
      cats_mpeg_video__put(b, 2, 2);
      if (a->cbp)cats_mpeg_video__put(b, 1, field);
    }
    for (unsigned d = 0; d < 2; d++)if (mode & (1u << d))for (unsigned j = 0; j < 2; j++) {
          unsigned k = d * 2u+j;
          int next = scale * vectors[k];
          cats_mpeg_video__mv(b, next - mv[k]);
          mv[k] = next;
        }
    pred[0] = pred[1] = pred[2] = cats_mpeg_video__dc_reset(tools);
    if (a->cbp)cats_mpeg_video__cbp_fmt(b, a->cbp, c422);
  }
  unsigned blocks = c422 ? 8u : 6u;
  for (unsigned k = 0; k < blocks; k++) {
    if (mode && !(a->cbp & (1u << (blocks - 1u-k))))continue;
    unsigned first = 0, run = 0;
    if (!mode) {
      unsigned ch = cats_mpeg_video__fmt_ch(k);
      int dc = a->q[k][0];
      cats_mpeg_video__dc(b, dc - pred[ch], ch != 0);
      pred[ch] = dc;
      first = 1;
    } else if (a->q[k][0] == 1 || a->q[k][0] == -1) {
      cats_mpeg_video__put(b, 2, a->q[k][0] < 0 ? 3 : 2);
      first = 1;
    }
    for (unsigned j = first; j < 64; j++) {
      int l = a->q[k][cats_mpeg_video__scan_for(tools)[j]];
      if (l) {
        cats_mpeg_video__ac_tools(b, run, l, ver, tools, !mode);
        run = 0;
      } else run++;
    }
    cats_mpeg_video__eob_tools(b, tools, !mode);
  }
}
static inline void cats_mpeg_video__emit_b_mb_units_fmt_ex(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned mode, unsigned ver, int pred[3], int mv[4], const int vectors[4], int scale, unsigned c422, unsigned interlace, unsigned field)
{
  cats_mpeg_video__emit_b_mb_tools(b, a, mode, ver, pred, mv, vectors, scale, c422, interlace, field, 0);
}
static inline void cats_mpeg_video__emit_b_mb_units_fmt(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned mode, unsigned ver, int pred[3], int mv[4], const int vectors[4], int scale, unsigned c422)
{
  cats_mpeg_video__emit_b_mb_units_fmt_ex(b, a, mode, ver, pred, mv, vectors, scale, c422, 0, 0);
}
static inline void cats_mpeg_video__emit_b_mb_units(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned mode, unsigned ver, int pred[3], int mv[4], const int vectors[4], int scale)
{
  cats_mpeg_video__emit_b_mb_units_fmt(b, a, mode, ver, pred, mv, vectors, scale, 0);
}
static inline void cats_mpeg_video__emit_b_mb(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned mode, unsigned ver, int pred[3], int mv[4], const int vectors[4])
{
  cats_mpeg_video__emit_b_mb_units(b, a, mode, ver, pred, mv, vectors, 2);
}
static inline void cats_mpeg_video__b_mix(uint8_t *mix, const uint8_t *prev, const uint8_t *next, unsigned w, unsigned h, unsigned mx, unsigned my, const int v[4])
{
  for (unsigned ch = 0; ch < 3; ch++) {
    unsigned scale = ch ? 2u : 1u, pw = w / scale, bs = 16u / scale, x = mx * bs, y = my * bs, off = cats_mpeg_video__plane_offset(ch, w, h);
    const uint8_t *p = prev + off + (size_t)((int)y + v[1] / (int)scale) * pw + (unsigned)((int)x + v[0] / (int)scale);
    const uint8_t *n = next + off + (size_t)((int)y + v[3] / (int)scale) * pw + (unsigned)((int)x + v[2] / (int)scale);
    uint8_t *d = mix + off + (size_t)y * pw + x;
    for (unsigned r = 0; r < bs; r++)for (unsigned c = 0; c < bs; c++)d[(size_t)r * pw+c]=(uint8_t)(((unsigned)p[(size_t)r * pw+c]+n[(size_t)r * pw+c]+1u)>>1);
  }
}
static inline void cats_mpeg_video__b_picture(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, unsigned temporal, unsigned q, const double *basis, const uint8_t *src, const uint8_t *prev, const uint8_t *next, uint8_t *cur, uint8_t *mix, unsigned w, unsigned h, unsigned radius, cats_mpeg_video_ibp_stats *st)
{
  cats_mpeg_video__b_header(b, c, temporal);
  for (unsigned my = 0; my < h / 16u; my++) {
    cats_mpeg_video__start(b, my + 1u);
    cats_mpeg_video__put(b, 5, q);
    cats_mpeg_video__put(b, 1, 0);
    int pred[3] = {128, 128, 128}, mv[4] = {0, 0, 0, 0};
    for (unsigned mx = 0; mx < w / 16u; mx++) {
      cats_mpeg_video__candidate a[4];
      int v[4];
      cats_mpeg_video__search(src, prev, w, h, mx, my, radius, &v[0], &v[1]);
      cats_mpeg_video__search(src, next, w, h, mx, my, radius, &v[2], &v[3]);
      cats_mpeg_video__b_mix(mix, prev, next, w, h, mx, my, v);
      cats_mpeg_video__make_candidate(&a[0], src, NULL, w, h, mx, my, q, c->version, basis, 1, 0, 0);
      cats_mpeg_video__make_candidate(&a[1], src, prev, w, h, mx, my, q, c->version, basis, 0, v[0], v[1]);
      cats_mpeg_video__make_candidate(&a[2], src, next, w, h, mx, my, q, c->version, basis, 0, v[2], v[3]);
      cats_mpeg_video__make_candidate(&a[3], src, mix, w, h, mx, my, q, c->version, basis, 0, 0, 0);
      size_t mark = b->bits;
      uint64_t best = UINT64_MAX, lambda = (uint64_t)q * q * 4u;
      unsigned mode = 0;
      for (unsigned m = 0; m < 4; m++) {
        int tp[3], tm[4];
        memcpy(tp, pred, sizeof(tp));
        memcpy(tm, mv, sizeof(tm));
        cats_mpeg_video__emit_b_mb(b, &a[m], m, c->version, tp, tm, v);
        if (b->bad)return;
        uint64_t score = a[m].sse + lambda * (b->bits - mark);
        b->bits = mark;
        if (score < best) {
          best = score;
          mode = m;
        }
      }
      const cats_mpeg_video__candidate *winner = &a[mode];
      cats_mpeg_video__emit_b_mb(b, winner, mode, c->version, pred, mv, v);
      if (b->bad)return;
      if (!mode)st->b_intra_mb++;
      else {
        if (mode == 1)st->b_forward_mb++;
        else if (mode == 2)st->b_backward_mb++;
        else st->b_bidir_mb++;
        if (winner->cbp)st->b_residual_mb++;
        if (((mode & 1u) && (v[0] || v[1])) || ((mode & 2u) && (v[2] || v[3])))st->b_nonzero_motion_mb++;
      }
      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3u, pw = ch ? w / 2u : w, off = cats_mpeg_video__plane_offset(ch, w, h), x = cats_mpeg_video__block_x(k, mx), y = cats_mpeg_video__block_y(k, my);
        for (unsigned r = 0; r < 8; r++)memcpy(cur + off + (size_t)(y + r) * pw + x, winner->recon[k] + r * 8u, 8u);
      }
    }
  }
  if (b->bits % 8u)cats_mpeg_video__put(b, 8u-(unsigned)(b->bits % 8u), 0);
}
/* v1515: original MPL-2.0 fractional motion. Vectors are half-luma units,
 * f_code=2; chroma 4:2:0 vectors are scaled with truncation toward zero. */
typedef struct {
  cats_mpeg_video_ibp_stats base;
  size_t p_half_luma_mb, b_half_luma_mb, p_half_chroma_mb, b_half_chroma_mb;
  size_t motion_candidates;
} cats_mpeg_video_halfpel_stats;
static inline int cats_mpeg_video__hp_floor(int v)
{
  return v / 2 - (v < 0 && v % 2 != 0);
}
static inline unsigned cats_mpeg_video__hp_sample(const uint8_t *p, unsigned stride, int x, int y, int dx, int dy)
{
  int ix = cats_mpeg_video__hp_floor(dx), iy = cats_mpeg_video__hp_floor(dy);
  unsigned fx = (unsigned)(dx - 2 * ix), fy = (unsigned)(dy - 2 * iy);
  const uint8_t *a = p + (size_t)(y + iy) * stride + (unsigned)(x + ix);
  if (!fx && !fy)return a[0];
  if (!fy)return ((unsigned)a[0] + a[1] + 1u) >> 1;
  if (!fx)return ((unsigned)a[0] + a[stride] + 1u) >> 1;
  return ((unsigned)a[0] + a[1] + a[stride] + a[stride + 1] + 2u) >> 2;
}
static inline int cats_mpeg_video__hp_valid(unsigned w, unsigned h, unsigned mx, unsigned my, int dx, int dy, unsigned c422)
{
  for (unsigned ch = 0; ch < 2; ch++) {
    int sx = ch ? 2 : 1, sy = ch && !c422 ? 2 : 1, bx = 16 / sx, by = 16 / sy, x = (int)mx * bx, y = (int)my * by;
    int vx = dx / sx, vy = dy / sy, ix = cats_mpeg_video__hp_floor(vx), iy = cats_mpeg_video__hp_floor(vy);
    if (x + ix < 0 || y + iy < 0 || x + ix + bx + (vx - 2*ix)>(int)w / sx || y + iy + by + (vy - 2 * iy) > (int)h / sy)return 0;
  }
  return 1;
}
static inline unsigned cats_mpeg_video__hp_sad(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned mx, unsigned my, int dx, int dy)
{
  unsigned sad = (unsigned)(abs(dx) + abs(dy));
  int x = (int)mx * 16, y = (int)my * 16;
  for (int r = 0; r < 16; r += 2)for (int c = 0; c < 16; c += 2) {
      int d = (int)src[(size_t)(y + r) * w + (unsigned)(x + c)] - (int)cats_mpeg_video__hp_sample(ref, w, x + c, y + r, dx, dy);
      sad += (unsigned)abs(d);
    }
  return sad;
}
/* Keep the original even-pixel candidate, refine its +/-3 half-pel
 * neighborhood, and compare both with measured coding cost. */
static inline void cats_mpeg_video__hp_search(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned radius, int vectors[4], unsigned c422)
{
  int x, y;
  cats_mpeg_video__search(src, ref, w, h, mx, my, radius & ~1u, &x, &y);
  vectors[0] = vectors[2] = 2 * x;
  vectors[1] = vectors[3] = 2 * y;
  unsigned best = cats_mpeg_video__hp_sad(src, ref, w, mx, my, 2 * x, 2 * y);
  int lim = (int)(2u * radius);
  for (int dy = 2 * y - 3; dy <= 2 * y + 3; dy++)for (int dx = 2 * x - 3; dx <= 2 * x + 3; dx++) {
      if (abs(dx) > lim || abs(dy) > lim || !cats_mpeg_video__hp_valid(w, h, mx, my, dx, dy, c422))continue;
      unsigned score = cats_mpeg_video__hp_sad(src, ref, w, mx, my, dx, dy);
      if (score < best) {
        best = score;
        vectors[2] = dx;
        vectors[3] = dy;
      }
    }
}
static inline void cats_mpeg_video__hp_predict(uint8_t *mix, const uint8_t *prev, const uint8_t *next, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned mode, const int v[4], unsigned c422)
{
  for (unsigned ch = 0; ch < 3; ch++) {
    unsigned sx = ch ? 2u : 1u, sy = ch && !c422 ? 2u : 1u, pw = w / sx, bx = 16u / sx, by = 16u / sy, off = cats_mpeg_video__fmt_off(ch, w, h, c422);
    int x = (int)(mx * bx), y = (int)(my * by);
    for (unsigned r = 0; r < by; r++)for (unsigned c = 0; c < bx; c++) {
        unsigned a = 0, z = 0;
        if (mode & 1u)a = cats_mpeg_video__hp_sample(prev + off, pw, x + (int)c, y + (int)r, v[0] / (int)sx, v[1] / (int)sy);
        if (mode & 2u)z = cats_mpeg_video__hp_sample(next + off, pw, x + (int)c, y + (int)r, v[2] / (int)sx, v[3] / (int)sy);
        mix[off + (size_t)(y + (int)r)*pw + (unsigned)(x + (int)c)] = (uint8_t)(mode == 3u ? (a + z + 1u) >> 1 : mode == 1u ? a : z);
      }
  }
}
/* v1519: H.262 frame-picture field motion, two independently selected
 * reference fields and half-field vectors per prediction direction. MPL-2.0.
 * Vertical vectors are in half field-line units (one frame scanline).
 * Both predictor slots retain frame units, including across mode switches. */
typedef struct {
  int x, y;
  unsigned select;
} cats_mpeg_video__fmv;
static inline int cats_mpeg_video__fmv_valid(unsigned w, unsigned h, unsigned mx, unsigned my, int dx, int dy, unsigned c422)
{
  for (unsigned ch = 0; ch < 2; ch++) {
    int sx = ch ? 2 : 1, sy = ch && !c422 ? 2 : 1, bx = 16 / sx, by = 8 / sy, x = (int)mx * bx, y = (int)my * by;
    int vx = dx / sx, vy = dy / sy, ix = cats_mpeg_video__hp_floor(vx), iy = cats_mpeg_video__hp_floor(vy);
    if (x + ix < 0 || y + iy < 0 || x + ix + bx + (vx - 2*ix)>(int)w / sx || y + iy + by + (vy - 2 * iy) > (int)h / (2 * sy))return 0;
  }
  return 1;
}
static inline unsigned cats_mpeg_video__fmv_sad(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned mx, unsigned my, unsigned parity, unsigned sel, int dx, int dy)
{
  unsigned sad = (unsigned)(abs(dx) + abs(dy)) + (parity != sel);
  int x = (int)mx * 16, y = (int)my * 8;
  for (int r = 0; r < 8; r++)for (int c = 0; c < 16; c += 2) {
      int d = (int)src[(size_t)(2 * (y + r) + (int)parity) * w + (unsigned)(x + c)] - (int)cats_mpeg_video__hp_sample(ref + (size_t)sel * w, 2u * w, x + c, y + r, dx, dy);
      sad += (unsigned)abs(d);
    }
  return sad;
}
static inline void cats_mpeg_video__fmv_search(const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned radius, unsigned c422, cats_mpeg_video__fmv v[2])
{
  int rx = (int)radius * 2, ry = (int)radius;
  for (unsigned p = 0; p < 2; p++) {
    unsigned best = ~0u;
    cats_mpeg_video__fmv win = {0, 0, p};
    for (unsigned sel = 0; sel < 2; sel++) {
      unsigned local = ~0u;
      int bx = 0, by = 0;
      for (int dy = -(ry & ~1); dy <= ry; dy += 2)for (int dx = -rx; dx <= rx; dx += 2) {
          if (!cats_mpeg_video__fmv_valid(w, h, mx, my, dx, dy, c422))continue;
          unsigned cost = cats_mpeg_video__fmv_sad(src, ref, w, mx, my, p, sel, dx, dy);
          if (cost < local) {
            local = cost;
            bx = dx;
            by = dy;
          }
        }
      for (int dy = by - 1; dy <= by + 1; dy++)for (int dx = bx - 1; dx <= bx + 1; dx++) {
          if (abs(dx) > rx || abs(dy) > ry || !cats_mpeg_video__fmv_valid(w, h, mx, my, dx, dy, c422))continue;
          unsigned cost = cats_mpeg_video__fmv_sad(src, ref, w, mx, my, p, sel, dx, dy);
          if (cost < best) {
            best = cost;
            win.x = dx;
            win.y = dy;
            win.select = sel;
          }
        }
    }
    v[p] = win;
  }
}
static inline void cats_mpeg_video__fmv_predict(uint8_t *mix, const uint8_t *prev, const uint8_t *next, unsigned w, unsigned h, unsigned mx, unsigned my, unsigned mode, const cats_mpeg_video__fmv v[2][2], unsigned c422)
{
  for (unsigned ch = 0; ch < 3; ch++) {
    unsigned sx = ch ? 2u : 1u, sy = ch && !c422 ? 2u : 1u, pw = w / sx, bx = 16u / sx, by = 8u / sy, off = cats_mpeg_video__fmt_off(ch, w, h, c422);
    int x = (int)(mx * bx), y = (int)(my * by);
    for (unsigned p = 0; p < 2; p++)for (unsigned r = 0; r < by; r++)for (unsigned c = 0; c < bx; c++) {
          unsigned a = 0, z = 0;
          if (mode & 1u)a = cats_mpeg_video__hp_sample(prev + off + (size_t)v[0][p].select * pw, 2u * pw, x + (int)c, y + (int)r, v[0][p].x / (int)sx, v[0][p].y / (int)sy);
          if (mode & 2u)z = cats_mpeg_video__hp_sample(next + off + (size_t)v[1][p].select * pw, 2u * pw, x + (int)c, y + (int)r, v[1][p].x / (int)sx, v[1][p].y / (int)sy);
          mix[off + (size_t)(2 * (y + (int)r) + (int)p)*pw + (unsigned)(x + (int)c)] = (uint8_t)(mode == 3u ? (a + z + 1u) >> 1 : mode == 1u ? a : z);
        }
  }
}
static inline void cats_mpeg_video__emit_fmv_tools(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned mode, int is_b, unsigned c422, unsigned field, int pred[3], int mv[4], int mv2[4], const cats_mpeg_video__fmv v[2][2], unsigned tools)
{
  cats_mpeg_video__put(b, 1, 1);
  if (is_b)cats_mpeg_video__put(b, mode == 3 ? 2u : mode == 2 ? 3u : 4u, 2u+(a->cbp != 0));
  else cats_mpeg_video__put(b, a->cbp ? 1 : 3, 1);
  cats_mpeg_video__put(b, 2, 1); /* frame_motion_type=field */
  if (a->cbp)cats_mpeg_video__put(b, 1, field);
  for (unsigned d = 0; d < 2; d++)if (mode & (1u << d))for (unsigned p = 0; p < 2; p++) {
        int *m = p ? mv2 : mv;
        unsigned k = d * 2u;
        cats_mpeg_video__put(b, 1, v[d][p].select);
        cats_mpeg_video__mv(b, v[d][p].x - m[k]);
        cats_mpeg_video__mv(b, v[d][p].y - cats_mpeg_video__hp_floor(m[k + 1]));
        m[k] = v[d][p].x;
        m[k + 1] = 2 * v[d][p].y;
      }
  pred[0] = pred[1] = pred[2] = cats_mpeg_video__dc_reset(tools);
  if (a->cbp)cats_mpeg_video__cbp_fmt(b, a->cbp, c422);
  unsigned blocks = c422 ? 8u : 6u;
  for (unsigned k = 0; k < blocks; k++)if (a->cbp & (1u << (blocks - 1u-k))) {
      unsigned first = 0, run = 0;
      if (a->q[k][0] == 1 || a->q[k][0] == -1) {
        cats_mpeg_video__put(b, 2, a->q[k][0] < 0 ? 3 : 2);
        first = 1;
      }
      for (unsigned j = first; j < 64; j++) {
        int l = a->q[k][cats_mpeg_video__scan_for(tools)[j]];
        if (l) {
          cats_mpeg_video__ac_tools(b, run, l, 2, tools, 0);
          run = 0;
        } else run++;
      }
      cats_mpeg_video__put(b, 2, 2);
    }
}
static inline void cats_mpeg_video__emit_fmv_mb(cats_mpeg_video__bw *b, const cats_mpeg_video__candidate *a, unsigned mode, int is_b, unsigned c422, unsigned field, int pred[3], int mv[4], int mv2[4], const cats_mpeg_video__fmv v[2][2])
{
  cats_mpeg_video__emit_fmv_tools(b, a, mode, is_b, c422, field, pred, mv, mv2, v, 0);
}
static inline void cats_mpeg_video__hp_picture_tools(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned temporal, unsigned nominal, unsigned q, const double *basis, const uint8_t *src, const uint8_t *prev, const uint8_t *next, uint8_t *cur, uint8_t *mix, unsigned w, unsigned h, unsigned radius, int is_b, cats_mpeg_video_halfpel_stats *st, unsigned c422, unsigned keep, unsigned interlace, unsigned dct_policy, size_t *counts, unsigned motion_policy, unsigned tools, const cats_mpeg_video_quant_config *quant)
{
  if (is_b)cats_mpeg_video__b_header_tools(b, c, temporal, c422, interlace, tools);
  else cats_mpeg_video__picture_header_tools(b, c, frame, nominal, temporal, c422, interlace, tools);
  if (!temporal && !is_b)cats_mpeg_video__chroma_matrix_extension(b, quant);
  for (unsigned my = 0; my < h / 16u; my++) {
    cats_mpeg_video__start(b, my + 1u);
    cats_mpeg_video__put(b, 5, q);
    cats_mpeg_video__put(b, 1, 0);
    int dc_reset = cats_mpeg_video__dc_reset(tools);
    int pred[3] = {dc_reset, dc_reset, dc_reset}, mv[4] = {0, 0, 0, 0}, mv2[4] = {0, 0, 0, 0};
    unsigned previous_motion = 0;
    for (unsigned mx = 0; mx < w / 16u; mx++) {
      cats_mpeg_video__candidate a, win;
      int vf[4] = {0, 0, 0, 0}, vb[4] = {0, 0, 0, 0}, bestv[4] = {0, 0, 0, 0};
      cats_mpeg_video__fmv fv[2][2] = {{{0, 0, 0}, {0, 0, 1}}, {{0, 0, 0}, {0, 0, 1}}};
      unsigned mode = 0, bestfield = 0, bestmotion = 0;
      uint64_t best = UINT64_MAX, lambda = (uint64_t)cats_mpeg_video__scale_for(q, tools) * cats_mpeg_video__scale_for(q, tools);
      size_t mark = b->bits;
      if (temporal) {
        cats_mpeg_video__hp_search(src, prev, w, h, mx, my, radius, vf, c422);
        if (is_b)cats_mpeg_video__hp_search(src, next, w, h, mx, my, radius, vb, c422);
      }
      if (temporal && motion_policy) {
        cats_mpeg_video__fmv_search(src, prev, w, h, mx, my, radius, c422, fv[0]);
        if (is_b)cats_mpeg_video__fmv_search(src, next, w, h, mx, my, radius, c422, fv[1]);
      }
      for (unsigned m = 0; m <= (is_b ? 3u : temporal ? 1u : 0u); m++) {
        if (m && motion_policy == 2u)continue;
        unsigned nf = (m & 1u) && (vf[0] != vf[2] || vf[1] != vf[3]) ? 2u : 1u, nb = (m & 2u) && (vb[0] != vb[2] || vb[1] != vb[3]) ? 2u : 1u;
        for (unsigned f = 0; f < nf; f++)for (unsigned z = 0; z < nb; z++) {
            int v[4] = {vf[2 * f], vf[2 * f + 1], vb[2 * z], vb[2 * z + 1]};
            if (m)cats_mpeg_video__hp_predict(mix, prev, next, w, h, mx, my, m, v, c422);
            for (unsigned field = interlace && dct_policy == 2u ? 1u : 0u; field <= (interlace && dct_policy != 1u ? 1u : 0u); field++) {
              cats_mpeg_video__make_candidate_tools(&a, src, m ? mix : NULL, w, h, mx, my, q, c->version, basis, !m, 0, 0, c422, keep, field, tools, quant);
              a.dx = v[0];
              a.dy = v[1];
              int tp[3], tm[4];
              memcpy(tp, pred, sizeof(tp));
              memcpy(tm, mv, sizeof(tm));
              if (is_b)cats_mpeg_video__emit_b_mb_tools(b, &a, m, c->version, tp, tm, v, 1, c422, interlace, field, tools);
              else cats_mpeg_video__emit_mb_tools(b, &a, !m, temporal != 0, c->version, tp, tm, 1, c422, interlace, field, tools);
              if (b->bad)return;
              uint64_t score = a.sse + lambda * (b->bits - mark);
              b->bits = mark;
              st->motion_candidates++;
              if (score < best) {
                best = score;
                mode = m;
                bestfield = field;
                bestmotion = 0;
                win = a;
                memcpy(bestv, v, sizeof(bestv));
              }
            }
          }
      }
      if (temporal && motion_policy)for (unsigned m = 1; m <= (is_b ? 3u : 1u); m++) {
          cats_mpeg_video__fmv_predict(mix, prev, next, w, h, mx, my, m, fv, c422);
          for (unsigned field = dct_policy == 2u ? 1u : 0u; field <= (dct_policy != 1u ? 1u : 0u); field++) {
            cats_mpeg_video__make_candidate_tools(&a, src, mix, w, h, mx, my, q, c->version, basis, 0, 0, 0, c422, keep, field, tools, quant);
            int tp[3], tm[4], tm2[4];
            memcpy(tp, pred, sizeof(tp));
            memcpy(tm, mv, sizeof(tm));
            memcpy(tm2, mv2, sizeof(tm2));
            cats_mpeg_video__emit_fmv_tools(b, &a, m, is_b, c422, field, tp, tm, tm2, fv, tools);
            if (b->bad)return;
            uint64_t score = a.sse + lambda * (b->bits - mark);
            b->bits = mark;
            st->motion_candidates++;
            if (score < best) {
              best = score;
              mode = m;
              bestfield = field;
              bestmotion = 1;
              win = a;
            }
          }
        }
      if (bestmotion) {
        cats_mpeg_video__emit_fmv_tools(b, &win, mode, is_b, c422, bestfield, pred, mv, mv2, fv, tools);
        if (counts) {
          counts[is_b ? 3 : 2]++;
          for (unsigned d = 0; d < 2; d++)if (mode & (1u << d))for (unsigned p = 0; p < 2; p++) {
                counts[4] += fv[d][p].select != p;
                counts[5] += fv[d][p].x != 0 || fv[d][p].y != 0;
                counts[8] += fv[d][p].y % 2 != 0;
                counts[9] += fv[d][p].x < 0 || fv[d][p].y < 0;
              }
        }
      } else {
        if (is_b)cats_mpeg_video__emit_b_mb_tools(b, &win, mode, c->version, pred, mv, bestv, 1, c422, interlace, bestfield, tools);
        else cats_mpeg_video__emit_mb_tools(b, &win, !mode, temporal != 0, c->version, pred, mv, 1, c422, interlace, bestfield, tools);
        if (!mode)memset(mv2, 0, sizeof(mv2));
        else for (unsigned d = 0; d < 2; d++)if (mode & (1u << d)) {
              mv2[2 * d] = mv[2 * d];
              mv2[2 * d + 1] = mv[2 * d + 1];
            }
      }
      if (counts && motion_policy) {
        unsigned kind = mode ? bestmotion ? 2u : 1u : 0u;
        if (previous_motion == 1u && kind == 2u)counts[6]++;
        if (previous_motion == 2u && kind == 1u)counts[7]++;
        previous_motion = kind;
        if (bestmotion && is_b)counts[9u+mode]++;
      }
      if (counts && interlace && (!mode || win.cbp))counts[bestfield]++;
      if (b->bad)return;
      int half = 0, chalf = 0, nonzero = 0;
      for (unsigned d = 0; d < 2; d++)if (mode & (1u << d))for (unsigned j = 0; j < 2; j++) {
            int v = bestv[2 * d + j];
            half |= v % 2 != 0;
            chalf |= (v / (c422 && j == 1 ? 1 : 2)) % 2 != 0;
            nonzero |= v != 0;
          }
      if (bestmotion) {
        half = chalf = nonzero = 0;
        for (unsigned d = 0; d < 2; d++)if (mode & (1u << d))for (unsigned p = 0; p < 2; p++) {
              int x = fv[d][p].x, y = fv[d][p].y;
              half |= (x % 2 != 0) || (y % 2 != 0);
              chalf |= (x / 2 % 2 != 0) || (y / (c422 ? 1 : 2) % 2 != 0);
              nonzero |= x != 0 || y != 0;
            }
      }
      if (is_b) {
        if (!mode)st->base.b_intra_mb++;
        else {
          if (mode == 1)st->base.b_forward_mb++;
          else if (mode == 2)st->base.b_backward_mb++;
          else st->base.b_bidir_mb++;
          if (win.cbp)st->base.b_residual_mb++;
          if (nonzero)st->base.b_nonzero_motion_mb++;
          if (half)st->b_half_luma_mb++;
          if (chalf)st->b_half_chroma_mb++;
        }
      } else {
        if (!mode)st->base.ip.intra_mb++;
        else {
          st->base.ip.inter_mb++;
          if (win.cbp)st->base.ip.residual_mb++;
          if (nonzero)st->base.ip.nonzero_motion_mb++;
          if (half)st->p_half_luma_mb++;
          if (chalf)st->p_half_chroma_mb++;
        }
      }
      for (unsigned k = 0; k < (c422 ? 8u : 6u); k++) {
        unsigned ch = cats_mpeg_video__fmt_ch(k), pw = ch ? w / 2u : w, off = cats_mpeg_video__fmt_off(ch, w, h, c422), x = cats_mpeg_video__block_x(k, mx), y = cats_mpeg_video__dct_y(k, my, c422, bestfield);
        unsigned step = cats_mpeg_video__dct_step(k, c422, bestfield);
        for (unsigned r = 0; r < 8; r++)memcpy(cur + off + (size_t)(y + r * step) * pw + x, win.recon[k] + r * 8u, 8u);
      }
    }
  }
  if (b->bits % 8u)cats_mpeg_video__put(b, 8u-(unsigned)(b->bits % 8u), 0);
}
static inline void cats_mpeg_video__hp_picture_ex(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned temporal, unsigned nominal, unsigned q, const double *basis, const uint8_t *src, const uint8_t *prev, const uint8_t *next, uint8_t *cur, uint8_t *mix, unsigned w, unsigned h, unsigned radius, int is_b, cats_mpeg_video_halfpel_stats *st, unsigned c422, unsigned keep, unsigned interlace, unsigned dct_policy, size_t *counts, unsigned motion_policy)
{
  cats_mpeg_video__hp_picture_tools(b, c, frame, temporal, nominal, q, basis, src, prev, next, cur, mix, w, h, radius, is_b, st, c422, keep, interlace, dct_policy, counts, motion_policy, 0, NULL);
}
static inline void cats_mpeg_video__hp_picture(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned temporal, unsigned nominal, unsigned q, const double *basis, const uint8_t *src, const uint8_t *prev, const uint8_t *next, uint8_t *cur, uint8_t *mix, unsigned w, unsigned h, unsigned radius, int is_b, cats_mpeg_video_halfpel_stats *st, unsigned c422, unsigned keep)
{
  cats_mpeg_video__hp_picture_ex(b, c, frame, temporal, nominal, q, basis, src, prev, next, cur, mix, w, h, radius, is_b, st, c422, keep, 0, 0, NULL, 0);
}
static inline void cats_mpeg_video__ibp_pad_ex(const uint8_t *src, uint8_t *pad, unsigned sw, unsigned sh, unsigned w, unsigned h, unsigned c422, unsigned interlace)
{
  for (unsigned ch = 0; ch < 3; ch++) {
    unsigned sx = ch ? 2u : 1u, sy = ch && !c422 ? 2u : 1u, iw = sw / sx, ih = sh / sy, pw = w / sx, ph = h / sy;
    const uint8_t *s = src + cats_mpeg_video__fmt_off(ch, sw, sh, c422);
    uint8_t *d = pad + cats_mpeg_video__fmt_off(ch, w, h, c422);
    for (unsigned y = 0; y < ph; y++)for (unsigned x = 0; x < pw; x++)d[(size_t)y * pw + x] = s[(size_t)(y < ih ? y : interlace ? ih - 2u+(y & 1u) : ih - 1u) * iw + (x < iw ? x : iw - 1u)];
  }
}
static inline void cats_mpeg_video__ibp_pad(const uint8_t *src, uint8_t *pad, unsigned sw, unsigned sh, unsigned w, unsigned h, unsigned c422)
{
  cats_mpeg_video__ibp_pad_ex(src, pad, sw, sh, w, h, c422, 0);
}
static inline uint64_t cats_mpeg_video__ibp_visible(const uint8_t *src, const uint8_t *pad, uint8_t *rec, unsigned sw, unsigned sh, unsigned w, unsigned h, unsigned c422)
{
  uint64_t sse = 0;
  for (unsigned ch = 0; ch < 3; ch++) {
    unsigned sx = ch ? 2u : 1u, sy = ch && !c422 ? 2u : 1u, iw = sw / sx, ih = sh / sy, pw = w / sx, off = cats_mpeg_video__fmt_off(ch, sw, sh, c422);
    const uint8_t *s = src + off,*p = pad + cats_mpeg_video__fmt_off(ch, w, h, c422);
    for (unsigned y = 0; y < ih; y++) {
      if (rec)memcpy(rec + off + (size_t)y * iw, p + (size_t)y * pw, iw);
      for (unsigned x = 0; x < iw; x++) {
        int e = (int)s[(size_t)y * iw + x] - p[(size_t)y * pw + x];
        sse += (uint64_t)(e * e);
      }
    }
  }
  return sse;
}
/* The anchor and B encoders preserve the existing per-picture rate ceiling.
 * Optional quantisers[] is in DISPLAY order, with exactly frames entries;
 * each entry is the initial Q (1..31), which may increase to fit the ceiling.
 * Reconstructed YUV420, if requested, is allocated and returned in DISPLAY
 * order. Neither output pointer, byte count, nor stats changes on error.
 * max_bytes is an exact final ES rejection cap, not a global rate controller. */
/* v1516: accepted picture statistics, including nominal-rate retries. The
 * retained zigzag prefix may be zero for inter blocks; intra DC is mandatory. */
typedef struct {
  cats_mpeg_video_halfpel_stats halfpel;
  size_t picture_retries, pruned_pictures, max_picture_bytes;
  unsigned min_kept_coefficients;
} cats_mpeg_video_422_stats;
/* Interlaced statistics count macroblocks carrying dct_type, excluding
 * motion-only blocks (which have no DCT type bit). */
typedef struct {
  cats_mpeg_video_422_stats rate;
  size_t frame_dct_mb, field_dct_mb;
} cats_mpeg_video_interlace_stats;
typedef struct {
  cats_mpeg_video_interlace_stats base;
  size_t p_field_motion_mb, b_field_motion_mb, opposite_field_vectors, nonzero_field_vectors, frame_to_field_mb, field_to_frame_mb, half_field_vertical_vectors, negative_field_vectors, b_field_forward_mb, b_field_backward_mb, b_field_bidir_mb;
} cats_mpeg_video_field_motion_stats;
/* v1520: bit 0 = alternate scan, bit 1 = nonlinear quantiser scale.
 * A mask selects one or more of the four mode indices. Full-picture RD trials
 * share the same incoming references and a common lambda (initial Q code).
 * A fitting candidate always wins over an oversized candidate. If none fit,
 * retain the smallest trial to drive the existing Q/retention retry loop. */
enum { CATS_MPEG2_TOOLS_ZIGZAG_LINEAR = 1, CATS_MPEG2_TOOLS_ALTERNATE_LINEAR = 2,
       CATS_MPEG2_TOOLS_ZIGZAG_NONLINEAR = 4, CATS_MPEG2_TOOLS_ALTERNATE_NONLINEAR = 8,
       CATS_MPEG2_TOOLS_AUTO = 15
     };
typedef struct {
  cats_mpeg_video_field_motion_stats base;
  size_t pictures[4], picture_trials, picture_replays;
} cats_mpeg_video_tools_stats;
/* v1521: mask bits 0..3 use full table zero; 4..7 use table one for
 * intra blocks and full table zero for inter. Lower two index bits retain
 * the v1520 scan/scale meaning. All 8 modes can be independently selected. */
enum { CATS_MPEG2_VLC_TABLE_ZERO = 15, CATS_MPEG2_VLC_TABLE_ONE = 240, CATS_MPEG2_VLC_AUTO = 255 };
typedef struct {
  cats_mpeg_video_field_motion_stats base;
  size_t pictures[8], picture_trials, picture_replays;
} cats_mpeg_video_vlc_stats;

static inline unsigned cats_mpeg_video__hp_picture_select(cats_mpeg_video__bw *b, const cats_mpeg_video_config *c, size_t frame, unsigned temporal, unsigned nominal, unsigned q, const double *basis, const uint8_t *src, const uint8_t *visible, const uint8_t *prev, const uint8_t *next, uint8_t *cur, uint8_t *mix, unsigned w, unsigned h, unsigned radius, int is_b, cats_mpeg_video_halfpel_stats *st, unsigned c422, unsigned keep, unsigned interlace, unsigned dct_policy, size_t *counts, unsigned motion_policy, unsigned mask, size_t budget, cats_mpeg_video_vlc_stats *ts, unsigned full_vlc, const cats_mpeg_video_quant_config *quant)
{
  size_t mark = b->bits, best_bytes = 0, orig_counts[13], trial_counts[13];
  unsigned winner = 0, last = 0, best_fit = 0, have = 0;
  uint64_t best_score = 0;
  cats_mpeg_video_halfpel_stats orig = *st, trial;
  memcpy(orig_counts, counts, sizeof(orig_counts));
  for (unsigned m = 0; m < (full_vlc ? 8u : 4u); m++)if (mask & (1u << m)) {
      b->bits = mark;
      trial = orig;
      memcpy(trial_counts, orig_counts, sizeof(trial_counts));
      cats_mpeg_video__hp_picture_tools(b, c, frame, temporal, nominal, q, basis, src, prev, next, cur, mix, w, h, radius, is_b, &trial, c422, keep, interlace, dct_policy, trial_counts, motion_policy, m | (full_vlc ? 8u : 0u) | cats_mpeg_video__precision_tools(quant, frame), quant);
      if (b->bad)return 0;
      ts->picture_trials++;
      last = m;
      size_t bytes = (b->bits - mark) / 8u;
      unsigned fit = bytes <= budget;
      /* No scoring pass for a fixed mode. */
      if (!(mask & (mask - 1u))) {
        *st = trial;
        memcpy(counts, trial_counts, sizeof(trial_counts));
        return m;
      }
      uint64_t score = cats_mpeg_video__ibp_visible(visible, cur, NULL, c->width, c->height, w, h, c422) + (uint64_t)q * q * 4u * (b->bits - mark);
      if (!have || fit > best_fit || (fit == best_fit && (fit ? (score < best_score || (score == best_score && bytes < best_bytes)) : (bytes < best_bytes || (bytes == best_bytes && score < best_score))))) {
        have = 1;
        winner = m;
        best_fit = fit;
        best_score = score;
        best_bytes = bytes;
      }
    }
  if (last != winner) {
    b->bits = mark;
    trial = orig;
    memcpy(trial_counts, orig_counts, sizeof(trial_counts));
    cats_mpeg_video__hp_picture_tools(b, c, frame, temporal, nominal, q, basis, src, prev, next, cur, mix, w, h, radius, is_b, &trial, c422, keep, interlace, dct_policy, trial_counts, motion_policy, winner | (full_vlc ? 8u : 0u) | cats_mpeg_video__precision_tools(quant, frame), quant);
    ts->picture_replays++;
  }
  *st = trial;
  memcpy(counts, trial_counts, sizeof(trial_counts));
  return winner;
}
static inline int cats_mpeg_video__encode_ibp_profile_tools(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_ibp_stats *stats, int halfpel, cats_mpeg_video_halfpel_stats *hpstats, unsigned c422, unsigned br, cats_mpeg_video_422_stats *rstats, unsigned profile, unsigned interlace, unsigned dct_policy, cats_mpeg_video_interlace_stats *istats, unsigned motion_policy, cats_mpeg_video_field_motion_stats *fstats, unsigned tools_mask, const uint8_t *tool_masks, size_t tool_count, cats_mpeg_video_vlc_stats *tstats, unsigned full_vlc, const cats_mpeg_video_quant_config *quant)
{
  static const unsigned rn[8] = {24000, 24, 25, 30000, 30, 50, 60000, 60}, rd[8] = {1001, 1, 1, 1001, 1, 1, 1001, 1}, nom[8] = {24, 24, 25, 30, 30, 50, 60, 60};
  /* H.262 Tables 8-4, 8-11..8-14. HD conservatively uses padded luma rate. */
  unsigned maxw = 720u, maxh = 576u, maxfps = 30u, maxbr = c422 ? 125000u : 37500u, vbv = c422 ? 576u : 112u;
  uint64_t maxsamples = 10368000ull;
  if (profile) {
    if (!c || c->version != 2u || !halfpel)return -1;
    maxh = 1088u;
    maxfps = 60u;
    if (profile == 0x44u && !c422) {
      maxw = 1920u;
      maxbr = 200000u;
      vbv = 597u;
      maxsamples = 62668800ull;
    } else if (profile == 0x46u && !c422) {
      maxw = 1440u;
      maxbr = 150000u;
      vbv = 448u;
      maxsamples = 47001600ull;
    } else if (profile == 0x82u && c422) {
      maxw = 1920u;
      maxbr = 750000u;
      vbv = 2880u;
      maxsamples = 62668800ull;
    } else return -1;
  }
  if (!br || br > maxbr || !src || !c || !cfg || !out || !out_bytes || reconstructed == out || !frames || frames > 1000000u || !cfg->gop || cfg->gop > 1024u || cfg->b_frames > 16u || cfg->radius > 8u || (!halfpel && (cfg->radius & 1u)) || cfg->b_quantiser > 31u || (c->version != 1 && c->version != 2) || (c422 && c->version != 2) || !c->width || !c->height || c->width > maxw || c->height > maxh || (c->width & 1u) || (c->height & 1u) || !c->quantiser || c->quantiser > 31u || !c->frame_rate_code || c->frame_rate_code > 8u || (quantisers ? quantiser_count != frames : quantiser_count != 0))return -1;
  unsigned f = c->frame_rate_code - 1u, w = (c->width + 15u) & ~15u, h = interlace ? (c->height + 31u) & ~31u : (c->height + 15u) & ~15u;
  if (motion_policy > 2u || (motion_policy && !interlace))return -1;
  if (!tools_mask || tools_mask > (full_vlc ? 255u : 15u) || (tool_masks ? tool_count != frames : tool_count != 0) || ((tools_mask != 1u || tool_masks) && (c->version != 2u || !halfpel)) || (tstats && !halfpel))return -1;
  if (tool_masks)for (size_t i = 0; i < frames; i++)if (!tool_masks[i] || tool_masks[i] > (full_vlc ? 255u : 15u))return -1;
  if (quant && (!full_vlc || !cats_mpeg_video__valid_quant(quant, c422, frames)))return -1;
  cats_mpeg_video_vlc_stats ts;
  memset(&ts, 0, sizeof(ts));
  if (interlace && (interlace > 2u || dct_policy > 2u || c->version != 2u || !halfpel || (!c422 && (c->height & 3u)) || rn[f] > 30u * rd[f]))return -1;
  size_t pixels = (size_t)c->width * c->height, fb = pixels + pixels / (c422 ? 1u : 2u), pfb = (size_t)w * h * (c422 ? 4u : 3u) / 2u;
  if (frames > SIZE_MAX / fb || src_bytes != frames * fb || (c->version == 2 && (rn[f] > maxfps * rd[f] || ((profile || interlace) ? (uint64_t)w * h : (uint64_t)pixels) * rn[f] > maxsamples * rd[f])))return -1;
  if (quantisers)for (size_t i = 0; i < frames; i++)if (!quantisers[i] || quantisers[i] > 31u)return -1;
  size_t budget = (size_t)((uint64_t)br * 400u * rd[f] / (8u * rn[f]));
  double basis[64];
  for (unsigned u = 0; u < 8; u++)for (unsigned x = 0; x < 8; x++)basis[u * 8u+x] = (u ? 0.5 : 0.3535533905932737622) * cos(3.14159265358979323846 * (2u * x + 1u) * u / 16.0);
  uint8_t *mem = (uint8_t*)malloc(5u * pfb),*rec = NULL;
  if (!mem)return -2;
  if (reconstructed) {
    rec = (uint8_t*)malloc(src_bytes);
    if (!rec) {
      free(mem);
      return -2;
    }
  }
  uint8_t *pad = mem,*prev = mem + pfb,*next = mem + 2u * pfb,*cur = mem + 3u * pfb,*mix = mem + 4u * pfb;
  cats_mpeg_video__bw b = {NULL, 0, 0, 0};
  cats_mpeg_video_ibp_stats st;
  memset(&st, 0, sizeof(st));
  cats_mpeg_video_halfpel_stats hs;
  memset(&hs, 0, sizeof(hs));
  int rc = 0;
  cats_mpeg_video_422_stats rs;
  memset(&rs, 0, sizeof(rs));
  rs.min_kept_coefficients = 64u;
  size_t counts[13] = {0}, trialcounts[13] = {0};
  cats_mpeg_video__sequence_profile_quant(&b, c, br, vbv, c422, profile ? profile : (c422 ? 0x85u : 0x48u), interlace, quant);
  size_t hd_overhead = (profile || interlace || (quant && (quant->intra || quant->non_intra || quant->chroma_intra || quant->chroma_non_intra))) ? b.bits / 8u+4u : 0u;
  if (b.bad) {
    rc = -2;
    goto done;
  }
  if (hd_overhead >= budget) {
    rc = -3;
    goto done;
  }
  for (size_t start = 0; start < frames;) {
    size_t count = frames - start;
    if (count > cfg->gop)count = cfg->gop;
    size_t end = start + count, anchor = start, old = start;
    for (;;) {
      unsigned temporal = (unsigned)(anchor - start), q = quantisers ? quantisers[anchor] : c->quantiser, keep = 64u;
      cats_mpeg_video__ibp_pad_ex(src + anchor * fb, pad, c->width, c->height, w, h, c422, interlace);
      size_t mark = b.bits;
      unsigned chosen = 0;
      cats_mpeg_video_ip_stats trial;
      cats_mpeg_video_halfpel_stats ht;
      for (;;) {
        b.bits = mark;
        trial = st.ip;
        if (halfpel) {
          ht = hs;
          ht.base = st;
          memcpy(trialcounts, counts, sizeof(counts));
          chosen = cats_mpeg_video__hp_picture_select(&b, c, anchor, temporal, nom[f], q, basis, pad, src + anchor * fb, prev, NULL, next, mix, w, h, cfg->radius, 0, &ht, c422, keep, interlace, dct_policy, trialcounts, motion_policy, tool_masks ? tool_masks[anchor] : tools_mask, budget - ((anchor == 0) ? hd_overhead : 0u), &ts, full_vlc, quant);
          trial = ht.base.ip;
        } else cats_mpeg_video__ip_picture(&b, c, anchor, temporal, nom[f], q, basis, pad, prev, next, w, h, cfg->radius, &trial);
        if (b.bad) {
          rc = -2;
          goto done;
        }
        if ((b.bits - mark) / 8u <= budget - ((anchor == 0) ? hd_overhead : 0u))break;
        rs.picture_retries++;
        if (q == 31u) {
          if ((!c422 && !profile && !interlace) || !keep) {
            rc = -3;
            goto done;
          }
          keep /= 2u;
        } else q++;
      }
      if (halfpel) {
        hs = ht;
        memcpy(counts, trialcounts, sizeof(counts));
        ts.pictures[chosen]++;
      }
      if (rstats || istats || fstats) {
        size_t sz = (b.bits - mark) / 8u;
        if (sz > rs.max_picture_bytes)rs.max_picture_bytes = sz;
        if (keep < 64u)rs.pruned_pictures++;
        if (keep < rs.min_kept_coefficients)rs.min_kept_coefficients = keep;
      }
      st.ip = trial;
      if (temporal)st.ip.p_frames++;
      else st.ip.i_frames++;
      if (q > st.ip.max_quantiser)st.ip.max_quantiser = q;
      st.visible_sse += cats_mpeg_video__ibp_visible(src + anchor * fb, next, rec ? rec + anchor*fb : NULL, c->width, c->height, w, h, c422);
      /* The later reference picture is emitted before the intervening B pictures. */
      if (temporal)for (size_t i = old + 1; i < anchor; i++) {
          unsigned bq = quantisers ? quantisers[i] : (cfg->b_quantiser ? cfg->b_quantiser : c->quantiser), bkeep = 64u;
          cats_mpeg_video__ibp_pad_ex(src + i * fb, pad, c->width, c->height, w, h, c422, interlace);
          size_t bm = b.bits;
          unsigned bchosen = 0;
          cats_mpeg_video_ibp_stats bt;
          for (;;) {
            b.bits = bm;
            bt = st;
            if (halfpel) {
              ht = hs;
              ht.base = st;
              memcpy(trialcounts, counts, sizeof(counts));
              bchosen = cats_mpeg_video__hp_picture_select(&b, c, i, (unsigned)(i - start), nom[f], bq, basis, pad, src + i * fb, prev, next, cur, mix, w, h, cfg->radius, 1, &ht, c422, bkeep, interlace, dct_policy, trialcounts, motion_policy, tool_masks ? tool_masks[i] : tools_mask, budget, &ts, full_vlc, quant);
              bt = ht.base;
            } else cats_mpeg_video__b_picture(&b, c, (unsigned)(i - start), bq, basis, pad, prev, next, cur, mix, w, h, cfg->radius, &bt);
            if (b.bad) {
              rc = -2;
              goto done;
            }
            if ((b.bits - bm) / 8u <= budget)break;
            rs.picture_retries++;
            if (bq == 31u) {
              if ((!c422 && !profile && !interlace) || !bkeep) {
                rc = -3;
                goto done;
              }
              bkeep /= 2u;
            } else bq++;
          }
          if (halfpel) {
            hs = ht;
            memcpy(counts, trialcounts, sizeof(counts));
            ts.pictures[bchosen]++;
          }
          if (rstats || istats || fstats) {
            size_t sz = (b.bits - bm) / 8u;
            if (sz > rs.max_picture_bytes)rs.max_picture_bytes = sz;
            if (bkeep < 64u)rs.pruned_pictures++;
            if (bkeep < rs.min_kept_coefficients)rs.min_kept_coefficients = bkeep;
          }
          st = bt;
          st.b_frames++;
          if (bq > st.max_b_quantiser)st.max_b_quantiser = bq;
          st.visible_sse += cats_mpeg_video__ibp_visible(src + i * fb, cur, rec ? rec + i*fb : NULL, c->width, c->height, w, h, c422);
        }
      if (cfg->max_bytes && b.bits / 8u > cfg->max_bytes) {
        rc = -3;
        goto done;
      }
      {
        uint8_t *t = prev;
        prev = next;
        next = t;
      }
      old = anchor;
      if (anchor == end - 1u)break;
      size_t step = cfg->b_frames + 1u;
      if (step > end - 1u-anchor)step = end - 1u-anchor;
      anchor += step;
    }
    start = end;
  }
  cats_mpeg_video__start(&b, 0xb7);
  if (b.bad) {
    rc = -2;
    goto done;
  }
  st.ip.bytes = b.bits / 8u;
  if (cfg->max_bytes && st.ip.bytes > cfg->max_bytes) {
    rc = -3;
    goto done;
  }
  *out = b.p;
  *out_bytes = st.ip.bytes;
  if (reconstructed) * reconstructed = rec;
  if (stats) * stats = st;
  if (hpstats) {
    hs.base = st;
    *hpstats = hs;
  }
  if (rstats || istats || fstats) {
    hs.base = st;
    rs.halfpel = hs;
    if (rstats) * rstats = rs;
    if (istats) {
      istats->rate = rs;
      istats->frame_dct_mb = counts[0];
      istats->field_dct_mb = counts[1];
    }
    if (fstats) {
      fstats->base.rate = rs;
      fstats->base.frame_dct_mb = counts[0];
      fstats->base.field_dct_mb = counts[1];
      fstats->p_field_motion_mb = counts[2];
      fstats->b_field_motion_mb = counts[3];
      fstats->opposite_field_vectors = counts[4];
      fstats->nonzero_field_vectors = counts[5];
      fstats->frame_to_field_mb = counts[6];
      fstats->field_to_frame_mb = counts[7];
      fstats->half_field_vertical_vectors = counts[8];
      fstats->negative_field_vectors = counts[9];
      fstats->b_field_forward_mb = counts[10];
      fstats->b_field_backward_mb = counts[11];
      fstats->b_field_bidir_mb = counts[12];
    }
  }
  b.p = NULL;
  rec = NULL;
  if (tstats) {
    if (fstats)ts.base = *fstats;
    *tstats = ts;
  }
done: free(b.p);
  free(rec);
  free(mem);
  return rc;
}

static inline int cats_mpeg_video__encode_ibp_profile_ex(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_ibp_stats *stats, int halfpel, cats_mpeg_video_halfpel_stats *hpstats, unsigned c422, unsigned br, cats_mpeg_video_422_stats *rstats, unsigned profile, unsigned interlace, unsigned dct_policy, cats_mpeg_video_interlace_stats *istats, unsigned motion_policy, cats_mpeg_video_field_motion_stats *fstats)
{
  return cats_mpeg_video__encode_ibp_profile_tools(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, stats, halfpel, hpstats, c422, br, rstats, profile, interlace, dct_policy, istats, motion_policy, fstats, 1, NULL, 0, NULL, 0, NULL);
}

/* Native MPEG-2 coding tools, progressive (order=0, frame motion/DCT) or
 * interlaced (order=1/2). Masks in display order; NULL uses default_mask.
 * Success publishes all outputs atomically. No new external dependencies. */
static inline int cats_mpeg_video_encode_ibp_tools(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, unsigned profile, unsigned max_bitrate, unsigned field_order, unsigned dct_policy, unsigned motion_policy, unsigned default_mask, const uint8_t *tool_masks, size_t tool_count, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_tools_stats *stats)
{
  unsigned hd = profile;
  if (profile == 0x48u || profile == 0x85u)hd = 0;
  else if (profile != 0x44u && profile != 0x46u && profile != 0x82u)return -1;
  if (!c || c->version != 2u || !max_bitrate || max_bitrate % 400u || field_order > 2u || dct_policy > 2u || motion_policy > 2u || (!field_order && (dct_policy > 1u || motion_policy)))return -1;
  cats_mpeg_video_field_motion_stats fs;
  cats_mpeg_video_vlc_stats ext;
  int rc = cats_mpeg_video__encode_ibp_profile_tools(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, profile == 0x85u || profile == 0x82u, max_bitrate / 400u, NULL, hd, field_order, dct_policy, NULL, motion_policy, &fs, default_mask, tool_masks, tool_count, stats ? &ext : NULL, 0, NULL);
  if (!rc && stats) {
    stats->base = ext.base;
    memcpy(stats->pictures, ext.pictures, sizeof(stats->pictures));
    stats->picture_trials = ext.picture_trials;
    stats->picture_replays = ext.picture_replays;
  }
  return rc;
}
/* Complete coefficient VLC encoder. Masks 1..255 in display order, as
 * described above. DC precision, profile/rate rules and cap semantics are
 * unchanged. Non-intra first run=0/level=1 still uses its special code. */
static inline int cats_mpeg_video_encode_ibp_vlc(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, unsigned profile, unsigned max_bitrate, unsigned field_order, unsigned dct_policy, unsigned motion_policy, unsigned default_mask, const uint8_t *tool_masks, size_t tool_count, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_vlc_stats *stats)
{
  unsigned hd = profile;
  if (profile == 0x48u || profile == 0x85u)hd = 0;
  else if (profile != 0x44u && profile != 0x46u && profile != 0x82u)return -1;
  if (!c || c->version != 2u || !max_bitrate || max_bitrate % 400u || field_order > 2u || dct_policy > 2u || motion_policy > 2u || (!field_order && (dct_policy > 1u || motion_policy)))return -1;
  cats_mpeg_video_field_motion_stats fs;
  return cats_mpeg_video__encode_ibp_profile_tools(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, profile == 0x85u || profile == 0x82u, max_bitrate / 400u, NULL, hd, field_order, dct_policy, NULL, motion_policy, &fs, default_mask, tool_masks, tool_count, stats, 1, NULL);
}
/* v1522: custom quantisation matrices and per-picture intra DC precision.
 * A NULL quant config is exactly the v1521 complete-VLC path. */
static inline int cats_mpeg_video_encode_ibp_quant(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, unsigned profile, unsigned max_bitrate, unsigned field_order, unsigned dct_policy, unsigned motion_policy, unsigned default_mask, const uint8_t *tool_masks, size_t tool_count, const uint8_t *quantisers, size_t quantiser_count, const cats_mpeg_video_quant_config *quant, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_vlc_stats *stats)
{
  unsigned hd = profile;
  if (profile == 0x48u || profile == 0x85u)hd = 0;
  else if (profile != 0x44u && profile != 0x46u && profile != 0x82u)return -1;
  if (!c || c->version != 2u || !max_bitrate || max_bitrate % 400u || field_order > 2u || dct_policy > 2u || motion_policy > 2u || (!field_order && (dct_policy > 1u || motion_policy)))return -1;
  cats_mpeg_video_field_motion_stats fs;
  return cats_mpeg_video__encode_ibp_profile_tools(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, profile == 0x85u || profile == 0x82u, max_bitrate / 400u, NULL, hd, field_order, dct_policy, NULL, motion_policy, &fs, default_mask, tool_masks, tool_count, stats, 1, quant);
}
static inline int cats_mpeg_video__encode_ibp_profile(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_ibp_stats *stats, int halfpel, cats_mpeg_video_halfpel_stats *hpstats, unsigned c422, unsigned br, cats_mpeg_video_422_stats *rstats, unsigned profile)
{
  return cats_mpeg_video__encode_ibp_profile_ex(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, stats, halfpel, hpstats, c422, br, rstats, profile, 0, 0, NULL, 0, NULL);
}
static inline int cats_mpeg_video__encode_ibp_mode(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_ibp_stats *stats, int halfpel, cats_mpeg_video_halfpel_stats *hpstats, unsigned c422, unsigned br, cats_mpeg_video_422_stats *rstats)
{
  return cats_mpeg_video__encode_ibp_profile(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, stats, halfpel, hpstats, c422, br, rstats, 0);
}
/* v1517: explicit HD levels; 8-bit progressive YUV420 or YUV422. Rate in
 * bit/s, positive multiple of 400. Nominal per-picture budget (stream
 * prefix/end reserved in first interval), NOT a full VBV model. */
enum { CATS_MPEG2_MAIN_HIGH1440 = 0x46, CATS_MPEG2_MAIN_HIGH = 0x44, CATS_MPEG2_422_HIGH = 0x82 };
static inline int cats_mpeg_video_encode_ibp_hd(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, unsigned profile, unsigned max_bitrate, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_422_stats *stats)
{
  if ((profile != CATS_MPEG2_MAIN_HIGH1440 && profile != CATS_MPEG2_MAIN_HIGH && profile != CATS_MPEG2_422_HIGH) || !max_bitrate || max_bitrate % 400u)return -1;
  return cats_mpeg_video__encode_ibp_profile(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, profile == CATS_MPEG2_422_HIGH, max_bitrate / 400u, stats, profile);
}

/* v1518: woven interlaced frame pictures with frame motion compensation,
 * selectable DCT layout (0=adaptive RD, 1=frame, 2=field). Field order 1=TFF,
 * 2=BFF. Profiles 0x48/0x85 SD and 0x44/0x46/0x82 HD. No field pictures,
 * field-motion search or telecine. 420 input chroma must already be in
 * interlaced row order (height divisible by 4); 422 needs even height.
 * Frame rate is the woven frame rate, not the field rate (up to 30 fps).
 * All allocations, byte caps and output atomicity match the HD API. */
enum { CATS_MPEG2_MAIN_MAIN = 0x48, CATS_MPEG2_422_MAIN = 0x85,
       CATS_MPEG2_TFF = 1, CATS_MPEG2_BFF = 2,
       CATS_MPEG2_DCT_ADAPTIVE = 0, CATS_MPEG2_DCT_FRAME = 1, CATS_MPEG2_DCT_FIELD = 2
     };
static inline int cats_mpeg_video_encode_ibp_interlaced(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, unsigned profile, unsigned max_bitrate, unsigned field_order, unsigned dct_policy, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_interlace_stats *stats)
{
  unsigned hd = profile;
  if (profile == CATS_MPEG2_MAIN_MAIN || profile == CATS_MPEG2_422_MAIN)hd = 0;
  else if (profile != CATS_MPEG2_MAIN_HIGH1440 && profile != CATS_MPEG2_MAIN_HIGH && profile != CATS_MPEG2_422_HIGH)return -1;
  if (!field_order || field_order > 2u || dct_policy > 2u || !max_bitrate || max_bitrate % 400u)return -1;
  return cats_mpeg_video__encode_ibp_profile_ex(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, profile == CATS_MPEG2_422_MAIN || profile == CATS_MPEG2_422_HIGH, max_bitrate / 400u, NULL, hd, field_order, dct_policy, stats, 0, NULL);
}

/* v1519: optional independent field motion in interlaced frame pictures.
 * Motion policy 0=legacy frame only, 1=adaptive frame/field RD, 2=field
 * only for inter MBs (intra remains legal). No field pictures/dual prime.
 * Input, rate, ownership, DCT policy and output rules match v1518. */
enum { CATS_MPEG2_MOTION_FRAME = 0, CATS_MPEG2_MOTION_ADAPTIVE = 1, CATS_MPEG2_MOTION_FIELD = 2 };
static inline int cats_mpeg_video_encode_ibp_field_motion(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, unsigned profile, unsigned max_bitrate, unsigned field_order, unsigned dct_policy, unsigned motion_policy, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_field_motion_stats *stats)
{
  unsigned hd = profile;
  if (profile == CATS_MPEG2_MAIN_MAIN || profile == CATS_MPEG2_422_MAIN)hd = 0;
  else if (profile != CATS_MPEG2_MAIN_HIGH1440 && profile != CATS_MPEG2_MAIN_HIGH && profile != CATS_MPEG2_422_HIGH)return -1;
  if (!field_order || field_order > 2u || dct_policy > 2u || motion_policy > 2u || !max_bitrate || max_bitrate % 400u)return -1;
  return cats_mpeg_video__encode_ibp_profile_ex(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, profile == CATS_MPEG2_422_MAIN || profile == CATS_MPEG2_422_HIGH, max_bitrate / 400u, NULL, hd, field_order, dct_policy, NULL, motion_policy, stats);
}

/* v1514 compatibility entry point: same vector search and exact output. */
static inline int cats_mpeg_video_encode_ibp(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_ibp_stats *stats)
{
  return cats_mpeg_video__encode_ibp_mode(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, stats, 0, NULL, 0, 37500u, NULL);
}
/* v1515 opt-in half-luma and half-chroma MPEG-1/2 I/P/B; radius 0..8
 * in full-pixel units (odd values also accepted). All ownership and cap
 * semantics are identical to encode_ibp. Stats report accepted pictures. */
static inline int cats_mpeg_video_encode_ibp_halfpel(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_halfpel_stats *stats)
{
  return cats_mpeg_video__encode_ibp_mode(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, stats, 0, 37500u, NULL);
}

/* v1516: MPEG-2 4:2:2 Profile @ Main Level, 8-bit progressive I/P/B.
 * Input/reconstruction: contiguous Y(w*h), Cb(w/2*h), Cr(w/2*h), per frame.
 * Uses shared DCT, VLC, half-pel search and closed-GOP machinery; retains
 * a configurable per-picture bitrate ceiling, not a VBV simulation.
 * At Q=31, retry with decreasing zigzag coefficient retention; intra DC
 * is always retained and the reference is rebuilt from emitted levels.
 * All output/ownership/error and Q-plan semantics match halfpel 4:2:0. */
static inline int cats_mpeg_video_encode_ibp_422(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_422_stats *stats)
{
  return cats_mpeg_video__encode_ibp_mode(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, 1, 125000u, stats);
}

/* A caller may select a lower advertised ceiling (400 bit/s units).
 * max_bitrate must be a positive multiple of 400 and <= 50,000,000.
 * Each complete picture (including its own headers) must fit its nominal
 * frame interval budget; sequence headers and end code are outside that
 * per-picture budget. This is not a CBR or VBV decoder-buffer model. */
static inline int cats_mpeg_video_encode_ibp_422_rate(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *cfg, unsigned max_bitrate, const uint8_t *quantisers, size_t quantiser_count, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_422_stats *stats)
{
  if (!max_bitrate || max_bitrate > 50000000u || max_bitrate % 400u)return -1;
  return cats_mpeg_video__encode_ibp_mode(src, src_bytes, frames, c, cfg, quantisers, quantiser_count, out, out_bytes, reconstructed, NULL, 1, NULL, 1, max_bitrate / 400u, stats);
}

/* v1704: closed-GOP MPEG-2 streaming, complete coefficient VLC and measured
 * soft ABR. The existing picture/level ceiling remains independent. Each push
 * emits a sequence header and one closed GOP (no sequence_end until finish).
 * No reference crosses a push. Reconstructed output is in display order.
 * All errors leave state and output arguments unchanged. No owned state. */
typedef struct {
  cats_mpeg_video_config video;
  unsigned gop, b_frames, radius, profile, max_bitrate, field_order, dct_policy, motion_policy, vlc_mask;
} cats_mpeg2_stream_config_v1704;
typedef struct {
  unsigned q_min, q_max, target_bps, balance_limit_bytes;
  size_t max_gop_bytes; /* packet cap, excludes the final four-byte sequence_end */
} cats_mpeg2_stream_control_v1704;
typedef struct {
  cats_mpeg2_stream_config_v1704 config;
  cats_mpeg2_stream_control_v1704 control;
  size_t frame_bytes;
  uint64_t frames, groups, total_bytes, phase;
  int64_t balance;
  unsigned fps_num, fps_den, nominal, last_q, initialized, finished;
} cats_mpeg2_stream_v1704;
typedef struct {
  uint64_t frame_index, group_index, total_bytes, grant_bytes, budget_bytes;
  int64_t balance_bytes;
  size_t bytes;
  unsigned frames, q, trials, over_budget;
  cats_mpeg_video_vlc_stats coding;
} cats_mpeg2_stream_packet_v1704;
static inline int cats_mpeg2__control_valid_v1704(const cats_mpeg2_stream_config_v1704 *c, const cats_mpeg2_stream_control_v1704 *r)
{
  return r && r->q_min >= 1u && r->q_min <= r->q_max && r->q_max <= 31u&&r->target_bps <= c->max_bitrate;
}
static inline uint64_t cats_mpeg2__balance_limit_v1704(const cats_mpeg2_stream_control_v1704 *r)
{
  uint64_t n = r->balance_limit_bytes ? r->balance_limit_bytes : r->target_bps / 8u;
  return n ? n : 1u;
}
static inline int64_t cats_mpeg2__clip_balance_v1704(int64_t v, const cats_mpeg2_stream_control_v1704 *r)
{
  int64_t lim = (int64_t)cats_mpeg2__balance_limit_v1704(r);
  return v > lim ? lim : v < -lim ? -lim : v;
}
static inline int cats_mpeg2_stream_init_v1704(cats_mpeg2_stream_v1704 *s, const cats_mpeg2_stream_config_v1704 *c, const cats_mpeg2_stream_control_v1704 *r)
{
  static const unsigned rn[8] = {24000, 24, 25, 30000, 30, 50, 60000, 60}, rd[8] = {1001, 1, 1, 1001, 1, 1, 1001, 1}, nom[8] = {24, 24, 25, 30, 30, 50, 60, 60};
  unsigned maxw = 720, maxh = 576, maxfps = 30, maxbr = 15000000, c422, hd, f, w, h;
  uint64_t maxsamples = 10368000ull;
  cats_mpeg2_stream_v1704 t;
  if (!s || !c || !cats_mpeg2__control_valid_v1704(c, r) || c->video.version != 2u || !c->video.frame_rate_code || c->video.frame_rate_code > 8u || !c->gop || c->gop > 1024u || c->b_frames > 16u || c->radius > 8u || c->field_order > 2u || c->dct_policy > 2u || c->motion_policy > 2u || (!c->field_order && (c->dct_policy > 1u || c->motion_policy)) || !c->vlc_mask || c->vlc_mask > 255u || c->video.quantiser < r->q_min || c->video.quantiser > r->q_max)return -1;
  c422 = c->profile == 0x85u || c->profile == 0x82u;
  hd = c->profile != 0x48u && c->profile != 0x85u;
  switch (c->profile) {
  case 0x48u:
    break;
  case 0x85u:
    maxbr = 50000000u;
    break;
  case 0x44u:
    maxw = 1920;
    maxh = 1088;
    maxfps = 60;
    maxbr = 80000000u;
    maxsamples = 62668800ull;
    break;
  case 0x46u:
    maxw = 1440;
    maxh = 1088;
    maxfps = 60;
    maxbr = 60000000u;
    maxsamples = 47001600ull;
    break;
  case 0x82u:
    maxw = 1920;
    maxh = 1088;
    maxfps = 60;
    maxbr = 300000000u;
    maxsamples = 62668800ull;
    break;
  default:
    return -1;
  }
  if (!c->video.width || !c->video.height || c->video.width > maxw || c->video.height > maxh || (c->video.width & 1u) || (c->video.height & 1u) || !c->max_bitrate || c->max_bitrate % 400u || c->max_bitrate > maxbr)return -1;
  f = c->video.frame_rate_code - 1u;
  w = (c->video.width + 15u) & ~15u;
  h = c->field_order ? (c->video.height + 31u) & ~31u : (c->video.height + 15u) & ~15u;
  if (rn[f] > maxfps * rd[f] || ((hd || c->field_order) ? (uint64_t)w * h : (uint64_t)c->video.width * c->video.height) * rn[f] > maxsamples * rd[f] || (c->field_order && (rn[f] > 30u * rd[f] || (!c422 && (c->video.height & 3u)))))return -1;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.control = *r;
  t.fps_num = rn[f];
  t.fps_den = rd[f];
  t.nominal = nom[f];
  t.last_q = c->video.quantiser;
  t.frame_bytes = (size_t)c->video.width * c->video.height * (c422 ? 4u : 3u) / 2u;
  t.initialized = 1;
  *s = t;
  return 0;
}
static inline int cats_mpeg2_stream_set_control_v1704(cats_mpeg2_stream_v1704 *s, const cats_mpeg2_stream_control_v1704 *r)
{
  if (!s || !s->initialized || s->finished || !cats_mpeg2__control_valid_v1704(&s->config, r))return -1;
  if (s->control.target_bps != r->target_bps)s->phase = 0;
  s->balance = (!s->control.target_bps || !r->target_bps) ? 0 : cats_mpeg2__clip_balance_v1704(s->balance, r);
  s->control = *r;
  if (s->last_q < r->q_min)s->last_q = r->q_min;
  if (s->last_q > r->q_max)s->last_q = r->q_max;
  return 0;
}
/* The legacy GOP uses a zero-based local time code. Replace its first GOP
 * time code with the global non-drop frame count (24-hour wrap). */
static inline int cats_mpeg2__global_time_v1704(uint8_t *p, size_t n, uint64_t frame, unsigned nominal)
{
  if (n < 12u || memcmp(p, "\0\0\1\263", 4) || memcmp(p + n - 4, "\0\0\1\267", 4))return 0;
  for (size_t i = 4; i + 8 <= n - 4; i++)if (p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1) {
      if (p[i + 3] == 0u)return 0;
      if (p[i + 3] == 0xb8u) {
        unsigned sec = (unsigned)((frame / nominal) % 86400u);
        uint32_t v = ((uint32_t)(sec / 3600u) << 26) | ((uint32_t)(sec / 60u % 60u) << 20) | (1u << 19) | ((uint32_t)(sec % 60u) << 13) | ((uint32_t)(frame % nominal) << 7) | (1u << 6);
        p[i + 4] = (uint8_t)(v >> 24);
        p[i + 5] = (uint8_t)(v >> 16);
        p[i + 6] = (uint8_t)(v >> 8);
        p[i + 7] = (uint8_t)v;
        return 1;
      }
    }
  return 0;
}
/* v1706: MPEG-1 measured GOP encoder, optional complete table-zero VLC.
 * MPEG-1 retains its own escape syntax, oddification and halfpel rules.
 * max_bitrate is a positive multiple of 400, <= 15 Mbps, not a VBV model. */
static inline int cats_mpeg1_encode_ibp_v1706(const uint8_t *src, size_t src_bytes, size_t frames, const cats_mpeg_video_config *c, const cats_mpeg_video_ibp_config *g, unsigned max_bitrate, unsigned full_vlc, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg_video_vlc_stats *stats)
{
  cats_mpeg_video_vlc_stats t;
  memset(&t, 0, sizeof(t));
  if (!c || c->version != 1u || !max_bitrate || max_bitrate > 15000000u || max_bitrate % 400u || full_vlc > 1u)return -1;
  int rc = cats_mpeg_video__encode_ibp_profile_tools(src, src_bytes, frames, c, g, NULL, 0, out, out_bytes, reconstructed, NULL, 1, NULL, 0, max_bitrate / 400u, NULL, 0, 0, 0, NULL, 0, &t.base, 1, NULL, 0, &t, full_vlc, NULL);
  if (!rc && stats) * stats = t;
  return rc;
}
/* Shared MPEG-1/2 controller. MPEG-1: profile=0, field/dct/motion policies=0;
 * vlc_mask=0 sparse or 1 complete. MPEG-2 retains v1704 configuration. */
typedef cats_mpeg2_stream_config_v1704 cats_mpeg12_stream_config_v1706;
typedef cats_mpeg2_stream_control_v1704 cats_mpeg12_stream_control_v1706;
typedef cats_mpeg2_stream_v1704 cats_mpeg12_stream_v1706;
typedef cats_mpeg2_stream_packet_v1704 cats_mpeg12_stream_packet_v1706;
static inline int cats_mpeg12_stream_init_v1706(cats_mpeg12_stream_v1706 *s, const cats_mpeg12_stream_config_v1706 *c, const cats_mpeg12_stream_control_v1706 *r)
{
  static const unsigned rn[8] = {24000, 24, 25, 30000, 30, 50, 60000, 60}, rd[8] = {1001, 1, 1, 1001, 1, 1, 1001, 1}, nom[8] = {24, 24, 25, 30, 30, 50, 60, 60};
  cats_mpeg12_stream_v1706 t;
  unsigned f;
  if (!s || !c)return -1;
  if (c->video.version == 2u)return cats_mpeg2_stream_init_v1704(s, c, r);
  if (c->video.version != 1u || !cats_mpeg2__control_valid_v1704(c, r) || !c->video.width || !c->video.height || c->video.width > 720u || c->video.height > 576u || (c->video.width & 1u) || (c->video.height & 1u) || !c->video.frame_rate_code || c->video.frame_rate_code > 8u || c->video.quantiser < r->q_min || c->video.quantiser > r->q_max || !c->gop || c->gop > 1024u || c->b_frames > 16u || c->radius > 8u || c->profile || !c->max_bitrate || c->max_bitrate > 15000000u || c->max_bitrate % 400u || c->field_order || c->dct_policy || c->motion_policy || c->vlc_mask > 1u)return -1;
  f = c->video.frame_rate_code - 1u;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.control = *r;
  t.fps_num = rn[f];
  t.fps_den = rd[f];
  t.nominal = nom[f];
  t.last_q = c->video.quantiser;
  t.frame_bytes = (size_t)c->video.width * c->video.height * 3u / 2u;
  t.initialized = 1;
  *s = t;
  return 0;
}
static inline int cats_mpeg12__stream_push_quant_v1766(cats_mpeg2_stream_v1704 *s, const uint8_t *src, size_t src_bytes, unsigned frames, const cats_mpeg_video_quant_config *quant, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg2_stream_packet_v1704 *meta)
{
  cats_mpeg2_stream_v1704 t;
  cats_mpeg2_stream_packet_v1704 m;
  uint8_t *best = NULL,*best_rec = NULL;
  size_t best_n = 0;
  uint64_t best_sse = 0, budget = 0, grant = 0, phase = 0;
  unsigned best_q = 0, tried[32] = {0}, lo, hi, q, fit_best = 0, trials = 0;
  int rc = -3;
  if (!s || !s->initialized || s->finished || !src || !out || !out_bytes || reconstructed == out || !frames || frames > s->config.gop || !s->frame_bytes || frames > SIZE_MAX / s->frame_bytes || src_bytes != (size_t)frames * s->frame_bytes || s->frames > UINT64_MAX - frames || s->groups == UINT64_MAX)return -1;
  if (quant && (s->config.video.version != 2u || !cats_mpeg_video__valid_quant(quant, s->config.profile == 0x85u || s->config.profile == 0x82u, frames)))return -1;
  t = *s;
  memset(&m, 0, sizeof(m));
  lo = t.control.q_min;
  hi = t.control.q_max;
  q = t.last_q;
  if (t.control.target_bps) {
    uint64_t numerator = (uint64_t)t.control.target_bps * frames * t.fps_den + t.phase, denom = 8ull * t.fps_num;
    grant = numerator / denom;
    phase = numerator % denom;
    int64_t v = (int64_t)grant + t.balance;
    budget = v > 0 ? (uint64_t)v : 0u;
  } else {
    q = t.config.video.quantiser;
    if (q < lo)q = lo;
    if (q > hi)q = hi;
  }
  for (unsigned attempt = 0; attempt < 9u; attempt++) {
    cats_mpeg_video_config c = t.config.video;
    cats_mpeg_video_ibp_config g = {frames, t.config.b_frames, t.config.radius, 0, 0};
    cats_mpeg_video_vlc_stats st;
    uint8_t *p = NULL,*rec = NULL;
    size_t n = 0;
    unsigned fits = 0, valid = 0;
    c.quantiser = q;
    tried[q] = 1;
    trials++;
    if (c.version == 1u)rc = cats_mpeg1_encode_ibp_v1706(src, src_bytes, frames, &c, &g, t.config.max_bitrate, t.config.vlc_mask, &p, &n, reconstructed ? &rec : NULL, &st);
    else rc = cats_mpeg_video_encode_ibp_quant(src, src_bytes, frames, &c, &g, t.config.profile, t.config.max_bitrate, t.config.field_order, t.config.dct_policy, t.config.motion_policy, t.config.vlc_mask, NULL, 0, NULL, 0, quant, &p, &n, reconstructed ? &rec : NULL, &st);
    if (rc && rc != -3) {
      free(p);
      free(rec);
      goto fail;
    }
    if (!rc) {
      const cats_mpeg_video_ibp_stats *is = &st.base.base.rate.halfpel.base;
      if (n < 4u || memcmp(p + n - 4, "\0\0\1\267", 4)) {
        free(p);
        free(rec);
        rc = -2;
        goto fail;
      }
      n -= 4u;
      valid = is->ip.max_quantiser <= t.control.q_max && is->max_b_quantiser <= t.control.q_max && (!t.control.max_gop_bytes || n <= t.control.max_gop_bytes);
      fits = valid && (!t.control.target_bps || n <= budget);
      if (valid && (!best || (fits && !fit_best) || (fits == fit_best && (fits ? (is->visible_sse < best_sse || (is->visible_sse == best_sse && (n < best_n||(n==best_n&&q<best_q)))) : (n < best_n || (n == best_n && (is->visible_sse < best_sse || (is->visible_sse == best_sse && q < best_q)))))))) {
        free(best);
        free(best_rec);
        best = p;
        best_rec = rec;
        best_n = n;
        best_q = q;
        best_sse = is->visible_sse;
        fit_best = fits;
        m.coding = st;
        p = NULL;
        rec = NULL;
      }
    }
    free(p);
    free(rec);
    if (!t.control.target_bps)break;
    /* Maintain a measured monotonic bracket as a heuristic, but test both
     * configured endpoints independently; MPEG sizes are not strictly monotonic. */
    if (fits) {
      if (q == 0u)break;
      if (q - 1u < hi)hi = q - 1u;
    } else if (q + 1u > lo)lo = q + 1u;
    if (!tried[t.control.q_min])q = t.control.q_min;
    else if (!tried[t.control.q_max])q = t.control.q_max;
    else {
      if (lo > hi)break;
      q = lo + (hi - lo) / 2u;
      if (tried[q]) {
        unsigned k;
        for (k = lo; k <= hi && tried[k]; k++) {} if (k > hi)break;
        q = k;
      }
    }
  }
  if (!best) {
    rc = -3;
    goto fail;
  }
  if (best_n > UINT64_MAX - t.total_bytes || best_n > (size_t)INT64_MAX || !cats_mpeg2__global_time_v1704(best, best_n + 4u, t.frames, t.nominal)) {
    rc = -2;
    goto fail;
  }
  m.frame_index = t.frames;
  m.group_index = t.groups;
  m.frames = frames;
  m.bytes = best_n;
  m.q = best_q;
  m.trials = trials;
  m.grant_bytes = grant;
  m.budget_bytes = budget;
  m.over_budget = t.control.target_bps && best_n > budget;
  t.frames += frames;
  t.groups++;
  t.total_bytes += best_n;
  t.last_q = best_q;
  t.phase = phase;
  if (t.control.target_bps)t.balance = cats_mpeg2__clip_balance_v1704((int64_t)grant + t.balance - (int64_t)best_n, &t.control);
  else t.balance = 0;
  m.total_bytes = t.total_bytes;
  m.balance_bytes = t.balance;
  m.coding.base.base.rate.halfpel.base.ip.bytes = best_n;
  *s = t;
  *out = best;
  *out_bytes = best_n;
  if (reconstructed) * reconstructed = best_rec;
  else free(best_rec);
  if (meta) * meta = m;
  return 0;
fail: free(best);
  free(best_rec);
  return rc;
}
static inline int cats_mpeg12__stream_push_v1706(cats_mpeg2_stream_v1704 *s, const uint8_t *src, size_t src_bytes, unsigned frames, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg2_stream_packet_v1704 *meta)
{
  return cats_mpeg12__stream_push_quant_v1766(s, src, src_bytes, frames, NULL, out, out_bytes, reconstructed, meta);
}
/* v1766: measured MPEG-1/2 closed-GOP B-depth selection and MPEG-2
 * normative quantization matrix/DC precision support in fixed-Q/ABR streams.
 * No state layout change. All trials start from the same stream state.
 * Policy 0: fixed B depth (0..16); 1: no larger bytes or SSE than baseline;
 * 2: prefer soft-budget fits, then SSE + lambda*bytes, or smallest bytes
 * if none fits. Adaptive modes support configured B depth 0..3.
 * Policy 2 may rescue an infeasible baseline; policy 1 requires a baseline.
 * Quant config is borrowed only during this call, MPEG-2 only. Matrices
 * must be constant within the stream; per-GOP DC schedule is allowed.
 * Input/state/out/report must not overlap. On any failure no commit. */
typedef struct {
  unsigned policy, lambda_per_byte;
} cats_mpeg12_b_options_v1766;
typedef struct {
  unsigned baseline_b, selected_b, tried_mask, valid_mask, eligible_mask;
  size_t bytes[4];
  uint64_t sse[4];
  unsigned q[4], trials[4];
} cats_mpeg12_b_report_v1766;
static inline int cats_mpeg12_stream_push_adaptive_v1766(cats_mpeg12_stream_v1706 *s, const uint8_t *src, size_t src_bytes, unsigned frames, const cats_mpeg_video_quant_config *quant, const cats_mpeg12_b_options_v1766 *opt, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg12_stream_packet_v1706 *meta, cats_mpeg12_b_report_v1766 *report)
{
  cats_mpeg12_b_options_v1766 options = {0, 0};
  cats_mpeg12_b_report_v1766 r;
  cats_mpeg12_stream_v1706 best_state;
  cats_mpeg12_stream_packet_v1706 best_meta;
  uint8_t *best = NULL,*best_rec = NULL;
  size_t best_n = 0;
  uint64_t best_sse = 0;
  unsigned max_b, policy;
  int rc = -3;
  if (opt)options = *opt;
  policy = options.policy;
  if (!s || !s->initialized || s->finished || !out || !out_bytes || out == reconstructed || policy > 2u || options.lambda_per_byte > 1000000u || (policy != 2u && options.lambda_per_byte))return -1;
  max_b = s->config.b_frames;
  if ((policy && max_b > 3u) || (!policy && max_b > 3u && report))return -1;
  if (!policy && !report)return cats_mpeg12__stream_push_quant_v1766(s, src, src_bytes, frames, quant, out, out_bytes, reconstructed, meta);
  memset(&r, 0, sizeof(r));
  r.baseline_b = max_b;
  for (int b = (int)max_b; b >= 0; b--) {
    cats_mpeg12_stream_v1706 trial = *s;
    cats_mpeg12_stream_packet_v1706 m;
    uint8_t *p = NULL,*rec = NULL;
    size_t n = 0;
    uint64_t sse;
    unsigned bit = 1u << (unsigned)b;
    int take = 0;
    if ((unsigned)b != max_b && (!policy || frames <= 2u || (unsigned)b >= frames - 1u))continue;
    trial.config.b_frames = (unsigned)b;
    r.tried_mask |= bit;
    rc = cats_mpeg12__stream_push_quant_v1766(&trial, src, src_bytes, frames, quant, &p, &n, reconstructed ? &rec : NULL, &m);
    if (rc) {
      if (rc == -3 && (policy == 2u || ((unsigned)b != max_b && policy == 1u)))continue;
      goto fail;
    }
    trial.config.b_frames = max_b;
    sse = m.coding.base.base.rate.halfpel.base.visible_sse;
    r.valid_mask |= bit;
    r.bytes[b] = n;
    r.sse[b] = sse;
    r.q[b] = m.q;
    r.trials[b] = m.trials;
    if (policy == 1u && (n > r.bytes[max_b] || sse > r.sse[max_b])) {
      free(p);
      free(rec);
      continue;
    }
    r.eligible_mask |= bit;
    if (!best)take = 1;
    else if (policy == 1u)take = n < best_n || (n == best_n && sse < best_sse);
    else if (policy == 2u) {
      if (m.over_budget != best_meta.over_budget)take = !m.over_budget;
      else if (m.over_budget)take = n < best_n || (n == best_n && sse < best_sse);
      else {
        long double cost = (long double)sse + (long double)options.lambda_per_byte * n;
        long double previous = (long double)best_sse + (long double)options.lambda_per_byte * best_n;
        take = cost < previous || (cost == previous && (n < best_n || (n == best_n && sse < best_sse)));
      }
    }
    if (take) {
      free(best);
      free(best_rec);
      best = p;
      best_rec = rec;
      best_n = n;
      best_sse = sse;
      best_state = trial;
      best_meta = m;
      r.selected_b = (unsigned)b;
    } else {
      free(p);
      free(rec);
    }
  }
  if (!best) {
    rc = -3;
    goto fail;
  }
  *s = best_state;
  *out = best;
  *out_bytes = best_n;
  if (reconstructed) * reconstructed = best_rec;
  if (meta) * meta = best_meta;
  if (report) * report = r;
  return 0;
fail: free(best);
  free(best_rec);
  return rc;
}
static inline int cats_mpeg2_stream_push_v1704(cats_mpeg2_stream_v1704 *s, const uint8_t *src, size_t src_bytes, unsigned frames, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg2_stream_packet_v1704 *meta)
{
  return cats_mpeg12__stream_push_v1706(s, src, src_bytes, frames, out, out_bytes, reconstructed, meta);
}
static inline int cats_mpeg12_stream_push_v1706(cats_mpeg12_stream_v1706 *s, const uint8_t *src, size_t src_bytes, unsigned frames, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg12_stream_packet_v1706 *meta)
{
  return cats_mpeg12__stream_push_v1706(s, src, src_bytes, frames, out, out_bytes, reconstructed, meta);
}
static inline int cats_mpeg12_stream_set_control_v1706(cats_mpeg12_stream_v1706 *s, const cats_mpeg12_stream_control_v1706 *r)
{
  return cats_mpeg2_stream_set_control_v1704(s, r);
}
static inline int cats_mpeg2_stream_finish_v1704(cats_mpeg2_stream_v1704 *s, uint8_t *out, size_t capacity)
{
  if (!s || !s->initialized || s->finished || !s->frames || !out || capacity < 4u || s->total_bytes > UINT64_MAX - 4u)return -1;
  memcpy(out, "\0\0\1\267", 4);
  s->finished = 1;
  s->total_bytes += 4u;
  return 0;
}

static inline int cats_mpeg12_stream_finish_v1706(cats_mpeg12_stream_v1706 *s, uint8_t *out, size_t capacity)
{
  return cats_mpeg2_stream_finish_v1704(s, out, capacity);
}

/* MPEG-4 Part 2 Visual (v1392), in the same family header as MPEG-1/2.
 * Progressive rectangular Simple Profile, 8-bit YCbCr 4:2:0, I/P VOPs,
 * H.263-style quantization, one motion vector per macroblock, no B pictures.
 * Original implementation. Requires libc/libm only; no external codec calls.
 */
typedef struct {
  unsigned width, height, quantiser, fps_num, fps_den, gop, motion_range;
} cats_mpeg4_config;

typedef struct {
  size_t frames, bytes, i_frames, p_frames;
  size_t intra_macroblocks, inter_macroblocks, skipped_macroblocks;
  size_t residual_macroblocks, motion_macroblocks;
  size_t nonzero_ac; /* intra AC plus all inter residual coefficients */
  size_t coefficient_limited_frames;
  unsigned min_quantiser, max_quantiser, min_coefficients, profile_level;
} cats_mpeg4_stats;


/* MPEG-4 Part 2 Visual, progressive Simple Profile syntax.
 * Original encoder implementation; no external codec code is embedded.
 * Normative numeric assignments are from ISO/IEC 14496-2 Annex B. */

typedef struct {
  uint8_t *p;
  size_t cap, bits;
  int bad;
} cats_mpeg4__bw;

/* Replaces every written bit, including zeros: callers may rewind bits for
 * rate/distortion trials. p==NULL measures a bitstream without storing it. */
static inline void cats_mpeg4__put(cats_mpeg4__bw *b, unsigned n, uint32_t v)
{
  size_t end;
  if (b->bad) return;
  if (n > 32 || b->bits > (size_t) -1 - n) {
    b->bad = 1;
    return;
  }
  end = b->bits + n;
  if ((end >> 3) + (size_t)((end & 7) != 0) > b->cap) {
    b->bad = 1;
    return;
  }
  while (n) {
    unsigned used = (unsigned)(b->bits & 7), take = 8 - used, mask, part;
    if (take > n) take = n;
    mask = ((1u << take) -1u) << (8 - used - take);
    part = ((v >> (n - take)) & ((1u << take) -1u)) << (8 - used - take);
    if (b->p) {
      unsigned previous = used ? b->p[b->bits >> 3] : 0u;
      b->p[b->bits >> 3] = (uint8_t)((previous & ~mask) | part);
    }
    b->bits += take;
    n -= take;
  }
}

static inline void cats_mpeg4__stuff(cats_mpeg4__bw *b)
{
  unsigned n = 8 - (unsigned)(b->bits & 7);
  cats_mpeg4__put(b, n, (1u << (n - 1)) - 1u);
}

static inline void cats_mpeg4__start(cats_mpeg4__bw *b, unsigned code)
{
  if ((b->bits & 7) || code > 255) {
    b->bad = 1;
    return;
  }
  cats_mpeg4__put(b, 24, 1);
  cats_mpeg4__put(b, 8, code);
}

static const uint8_t cats_mpeg4__scan[64] = {
  0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
  35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
  58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63
};

static inline unsigned cats_mpeg4__time_bits(unsigned resolution)
{
  unsigned n = 0, v = resolution ? resolution - 1 : 0;
  do {
    ++n;
    v >>= 1;
  } while (v);
  return n;
}

/* The caller chooses a level whose resource and bitrate limits it enforces.
 * Resolution is the reduced fps numerator; exact frame timestamps are supplied
 * by the caller, so no floating-point frame-rate approximation is involved. */
static inline void cats_mpeg4__headers(cats_mpeg4__bw *b,
                                       unsigned width, unsigned height, unsigned resolution,
                                       unsigned profile_level)
{
  if (!width || width > 8191 || !height || height > 8191 ||
      !resolution || resolution > 65535 || !profile_level || profile_level > 6) {
    b->bad = 1;
    return;
  }
  cats_mpeg4__start(b, 0xb0);
  cats_mpeg4__put(b, 8, profile_level);
  cats_mpeg4__start(b, 0xb5);
  cats_mpeg4__put(b, 1, 1); /* visual_object_identifier present */
  cats_mpeg4__put(b, 4, 1); /* visual_object_verid */
  cats_mpeg4__put(b, 3, 1); /* visual_object_priority */
  cats_mpeg4__put(b, 4, 1); /* video */
  cats_mpeg4__put(b, 1, 0); /* no video_signal_type extension */
  cats_mpeg4__stuff(b);
  cats_mpeg4__start(b, 0x00); /* video object zero */
  cats_mpeg4__start(b, 0x20); /* its first video object layer */
  cats_mpeg4__put(b, 1, 0); /* random_accessible_vol */
  cats_mpeg4__put(b, 8, 1); /* Simple Object Type */
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 4, 1); /* version 1 */
  cats_mpeg4__put(b, 3, 1); /* priority 1 */
  cats_mpeg4__put(b, 4, 1); /* square pixels */
  cats_mpeg4__put(b, 1, 1); /* vol_control_parameters */
  cats_mpeg4__put(b, 2, 1); /* 4:2:0 */
  cats_mpeg4__put(b, 1, 1); /* low_delay: no B VOPs */
  cats_mpeg4__put(b, 1, 0); /* no explicit vbv_parameters */
  cats_mpeg4__put(b, 2, 0); /* rectangular shape */
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 16, resolution);
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 1, 0); /* timestamps explicitly carried in each VOP */
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 13, width);
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 13, height);
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 1, 0); /* progressive */
  cats_mpeg4__put(b, 1, 1); /* disable overlapped motion compensation */
  cats_mpeg4__put(b, 1, 0); /* no sprite */
  cats_mpeg4__put(b, 1, 0); /* 8-bit samples */
  cats_mpeg4__put(b, 1, 0); /* second (H.263) inverse quantization method */
  cats_mpeg4__put(b, 1, 1); /* no complexity estimation headers */
  cats_mpeg4__put(b, 1, 1); /* no resynchronization markers */
  cats_mpeg4__put(b, 1, 0); /* no data partitioning */
  cats_mpeg4__put(b, 1, 0); /* no scalability */
  cats_mpeg4__stuff(b);
}

/* modulo_seconds is the change of floor(timestamp/resolution) since the last
 * I/P VOP; time_increment is timestamp modulo resolution. No GOP header is
 * emitted, so a second timestamp base cannot silently reset this state. */
static inline void cats_mpeg4__vop(cats_mpeg4__bw *b, int is_p,
                                   unsigned q, unsigned resolution, unsigned time_increment,
                                   unsigned modulo_seconds)
{
  if (!q || q > 31 || !resolution || resolution > 65535 ||
      time_increment >= resolution) {
    b->bad = 1;
    return;
  }
  cats_mpeg4__start(b, 0xb6);
  cats_mpeg4__put(b, 2, is_p ? 1u : 0u);
  while (modulo_seconds--) cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 1, 0);
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, cats_mpeg4__time_bits(resolution), time_increment);
  cats_mpeg4__put(b, 1, 1);
  cats_mpeg4__put(b, 1, 1); /* vop_coded */
  if (is_p) cats_mpeg4__put(b, 1, 0); /* normal half-sample rounding */
  cats_mpeg4__put(b, 3, 0); /* separate DC VLC at every quantizer */
  cats_mpeg4__put(b, 5, q);
  if (is_p) cats_mpeg4__put(b, 3, 1); /* fcode_forward=1, half units[-32,31] */
}

static inline void cats_mpeg4__mb_header(cats_mpeg4__bw *b,
    int is_p, int is_intra, unsigned cbp)
{
  static const uint8_t i_code[4] = {1, 1, 2, 3}, i_bits[4] = {1, 3, 3, 3};
  static const uint8_t p_code[8] = {1, 3, 2, 5, 3, 4, 3, 3};
  static const uint8_t p_bits[8] = {1, 4, 4, 6, 5, 8, 8, 7};
  static const uint8_t y_code[16] = {3, 5, 4, 9, 3, 7, 2, 11, 2, 3, 5, 10, 4, 8, 6, 3};
  static const uint8_t y_bits[16] = {4, 5, 5, 4, 5, 4, 6, 4, 5, 6, 4, 4, 4, 4, 4, 2};
  unsigned c = cbp & 3, y = cbp >> 2;
  if (cbp > 63 || (!is_p && !is_intra)) {
    b->bad = 1;
    return;
  }
  if (is_p) {
    cats_mpeg4__put(b, 1, 0); /* coded macroblock; skipped MB is a lone 1 */
    c += is_intra ? 4u : 0u;
    cats_mpeg4__put(b, p_bits[c], p_code[c]);
  } else cats_mpeg4__put(b, i_bits[c], i_code[c]);
  if (is_intra) cats_mpeg4__put(b, 1, 0); /* mandatory DC prediction, AC off */
  else y ^= 15;
  cats_mpeg4__put(b, y_bits[y], y_code[y]);
}

static inline void cats_mpeg4__dc(cats_mpeg4__bw *b, int difference,
                                  int chroma)
{
  unsigned mag, size = 0, t, code, bits, payload;
  if (difference < -4095 || difference > 4095) {
    b->bad = 1;
    return;
  }
  mag = (unsigned)(difference < 0 ? -difference : difference);
  for (t = mag; t; t >>= 1) ++size;
  if (chroma) {
    code = size == 0 ? 3u : (size == 1 ? 2u : 1u);
    bits = size < 2 ? 2u : size;
  } else {
    static const uint8_t code_small[4] = {3, 3, 2, 2};
    static const uint8_t bits_small[4] = {3, 2, 2, 3};
    code = size < 4 ? code_small[size] : 1u;
    bits = size < 4 ? bits_small[size] : size - 1;
  }
  cats_mpeg4__put(b, bits, code);
  payload = difference < 0 ? ((1u << size) -1u) - mag : mag;
  cats_mpeg4__put(b, size, payload);
  if (size > 8) cats_mpeg4__put(b, 1, 1); /* prevent start-code emulation */
}

/* One-component DC grid with a one-block border, initialized to 1024 for each
 * VOP. Non-intra block positions retain/reset to 1024. The stored F[0][0] is
 * saturated, as required for prediction from previously reconstructed blocks. */
static inline int cats_mpeg4__dc_difference(int16_t *grid, size_t stride,
    unsigned bx, unsigned by, int quant_dc, unsigned dc_scale)
{
  size_t pos = (size_t)(by + 1) * stride + bx + 1;
  int a = grid[pos - 1], corner = grid[pos - stride - 1], c = grid[pos - stride];
  int ha = a - corner, va = corner - c, predictor, product;
  if (ha < 0) ha = -ha;
  if (va < 0) va = -va;
  predictor = (ha < va) ? c : a;
  predictor = (predictor + (int)(dc_scale / 2)) / (int)dc_scale;
  product = quant_dc * (int)dc_scale;
  if (product < 0) product = 0;
  if (product > 2047) product = 2047;
  grid[pos] = (int16_t)product;
  return quant_dc - predictor;
}

static inline int cats_mpeg4__median(int a, int b, int c)
{
  int t;
  if (a > b) {
    t = a;
    a = b;
    b = t;
  }
  if (b > c) b = c;
  return a > b ? a : b;
}

/* Flat [mb_height][mb_width][2] grid, values in half-luma-sample units. Intra
 * and skipped macroblocks have zero vectors. A missing candidate is distinct
 * from a valid zero vector: a single available neighbor is replicated. */
static inline void cats_mpeg4__motion_prediction(const int16_t *grid,
    unsigned mb_width, unsigned mx, unsigned my, int *px, int *py)
{
  int a[2] = {0, 0}, b[2] = {0, 0}, c[2] = {0, 0};
  unsigned available = 0, k;
  size_t pos = ((size_t)my * mb_width + mx) * 2;
  if (mx) {
    a[0] = grid[pos - 2];
    a[1] = grid[pos - 1];
    ++available;
  }
  if (my) {
    b[0] = grid[pos - (size_t)mb_width * 2];
    b[1] = grid[pos - (size_t)mb_width * 2 + 1];
    ++available;
    if (mx + 1 < mb_width) {
      c[0] = grid[pos - (size_t)mb_width * 2 + 2];
      c[1] = grid[pos - (size_t)mb_width * 2 + 3];
      ++available;
    }
  }
  for (k = 0; k < 2; ++k) {
    int value = available < 2 ? a[k] + b[k] + c[k] : cats_mpeg4__median(a[k], b[k], c[k]);
    if (k == 0) *px = value;
    else *py = value;
  }
}

static inline void cats_mpeg4__motion(cats_mpeg4__bw *b, int delta)
{
  static const uint8_t code[33] = {1, 1, 1, 1, 3, 5, 4, 3, 11, 10, 9, 17, 16, 15, 14, 13,
                                   12, 11, 10, 9, 8, 7, 6, 5, 4, 7, 6, 5, 4, 3, 2, 3, 2
                                  };
  static const uint8_t bits[33] = {1, 2, 3, 4, 6, 7, 7, 7, 9, 9, 9, 10, 10, 10, 10, 10,
                                   10, 10, 10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 12, 12
                                  };
  unsigned mag;
  delta %= 64;
  if (delta < -32) delta += 64;
  if (delta > 31) delta -= 64;
  mag = (unsigned)(delta < 0 ? -delta : delta);
  cats_mpeg4__put(b, bits[mag], code[mag]);
  if (mag) cats_mpeg4__put(b, 1, delta < 0 ? 1u : 0u);
}

/* Normative MPEG-4 Visual Annex B run/level assignments.  Each table is
 * ordered by LAST, RUN, then increasing positive LEVEL; signs are separate.
 * Numeric format data transcribed from the public ISO committee draft
 * Tables 11-15/11-16 (final standard Tables B-16/B-17). */
typedef struct {
  uint16_t code;
  uint8_t bits;
} cats_mpeg4__vlc;
static const cats_mpeg4__vlc cats_mpeg4__rl_code[2][102] = {
  {
    {2, 2}, {15, 4}, {21, 6}, {23, 7}, {31, 8}, {37, 9},
    {36, 9}, {33, 10}, {32, 10}, {7, 11}, {6, 11}, {32, 11},
    {6, 3}, {20, 6}, {30, 8}, {15, 10}, {33, 11}, {80, 12},
    {14, 4}, {29, 8}, {14, 10}, {81, 12}, {13, 5}, {35, 9},
    {13, 10}, {12, 5}, {34, 9}, {82, 12}, {11, 5}, {12, 10},
    {83, 12}, {19, 6}, {11, 10}, {84, 12}, {18, 6}, {10, 10},
    {17, 6}, {9, 10}, {16, 6}, {8, 10}, {22, 7}, {85, 12},
    {21, 7}, {20, 7}, {28, 8}, {27, 8}, {33, 9}, {32, 9},
    {31, 9}, {30, 9}, {29, 9}, {28, 9}, {27, 9}, {26, 9},
    {34, 11}, {35, 11}, {86, 12}, {87, 12}, {7, 4}, {25, 9},
    {5, 11}, {15, 6}, {4, 11}, {14, 6}, {13, 6}, {12, 6},
    {19, 7}, {18, 7}, {17, 7}, {16, 7}, {26, 8}, {25, 8},
    {24, 8}, {23, 8}, {22, 8}, {21, 8}, {20, 8}, {19, 8},
    {24, 9}, {23, 9}, {22, 9}, {21, 9}, {20, 9}, {19, 9},
    {18, 9}, {17, 9}, {7, 10}, {6, 10}, {5, 10}, {4, 10},
    {36, 11}, {37, 11}, {38, 11}, {39, 11}, {88, 12}, {89, 12},
    {90, 12}, {91, 12}, {92, 12}, {93, 12}, {94, 12}, {95, 12},
  },
  {
    {2, 2}, {6, 3}, {15, 4}, {13, 5}, {12, 5}, {21, 6},
    {19, 6}, {18, 6}, {23, 7}, {31, 8}, {30, 8}, {29, 8},
    {37, 9}, {36, 9}, {35, 9}, {33, 9}, {33, 10}, {32, 10},
    {15, 10}, {14, 10}, {7, 11}, {6, 11}, {32, 11}, {33, 11},
    {80, 12}, {81, 12}, {82, 12}, {14, 4}, {20, 6}, {22, 7},
    {28, 8}, {32, 9}, {31, 9}, {13, 10}, {34, 11}, {83, 12},
    {85, 12}, {11, 5}, {21, 7}, {30, 9}, {12, 10}, {86, 12},
    {17, 6}, {27, 8}, {29, 9}, {11, 10}, {16, 6}, {34, 9},
    {10, 10}, {13, 6}, {28, 9}, {8, 10}, {18, 7}, {27, 9},
    {84, 12}, {20, 7}, {26, 9}, {87, 12}, {25, 8}, {9, 10},
    {24, 8}, {35, 11}, {23, 8}, {25, 9}, {24, 9}, {7, 10},
    {88, 12}, {7, 4}, {12, 6}, {22, 8}, {23, 9}, {6, 10},
    {5, 11}, {4, 11}, {89, 12}, {15, 6}, {22, 9}, {5, 10},
    {14, 6}, {4, 10}, {17, 7}, {36, 11}, {16, 7}, {37, 11},
    {19, 7}, {90, 12}, {21, 8}, {91, 12}, {20, 8}, {19, 8},
    {26, 8}, {21, 9}, {20, 9}, {19, 9}, {18, 9}, {17, 9},
    {38, 11}, {39, 11}, {92, 12}, {93, 12}, {94, 12}, {95, 12},
  },
};

/* [intra][last][run] gives the first symbol for a run. */
static const uint8_t cats_mpeg4__rl_begin[2][2][42] = {
  {
    {0, 12, 18, 22, 25, 28, 31, 34, 36, 38, 40, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 58, 58, 58, 58, 58, 58, 58, 58, 58, 58, 58, 58, 58, 58},
    {58, 61, 63, 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102},
  },
  {
    {0, 27, 37, 42, 46, 49, 52, 55, 58, 60, 62, 63, 64, 65, 66, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67, 67},
    {67, 75, 78, 80, 82, 84, 86, 88, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 100, 101, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102, 102},
  },
};

static inline int cats_mpeg4__rl_find(unsigned intra, unsigned last,
                                      unsigned run, unsigned magnitude)
{
  unsigned begin, end;
  if (run > 40 || !magnitude) return -1;
  begin = cats_mpeg4__rl_begin[intra][last][run];
  end = cats_mpeg4__rl_begin[intra][last][run + 1];
  return magnitude <= end - begin ? (int)(begin + magnitude - 1) : -1;
}

/* Normal VLC and all three legal escape forms. Escapes 1 and 2 extend a table
 * symbol by its maximum level/run. Escape 3 covers the remaining complete
 * signed 12-bit nonzero coefficient range without a private format. */
static inline void cats_mpeg4__run_level(cats_mpeg4__bw *b,
    unsigned intra, unsigned last, unsigned run, int level)
{
  unsigned magnitude, sign, mode = 3, best = 30, extra, k;
  int found, selected = -1;
  const cats_mpeg4__vlc *table;
  if (intra > 1 || last > 1 || run > 63 || !level || level < -2047 || level > 2047) {
    b->bad = 1;
    return;
  }
  magnitude = (unsigned)(level < 0 ? -level : level);
  sign = level < 0 ? 1u : 0u;
  table = cats_mpeg4__rl_code[intra];
  found = cats_mpeg4__rl_find(intra, last, run, magnitude);
  if (found >= 0) {
    cats_mpeg4__put(b, table[found].bits, table[found].code);
    cats_mpeg4__put(b, 1, sign);
    return;
  }
  if (run < 41) {
    extra = (unsigned)cats_mpeg4__rl_begin[intra][last][run + 1] -
            cats_mpeg4__rl_begin[intra][last][run];
    if (magnitude > extra) {
      found = cats_mpeg4__rl_find(intra, last, run, magnitude - extra);
      if (found >= 0 && (unsigned)table[found].bits + 9 < best) {
        best = (unsigned)table[found].bits + 9;
        mode = 1;
        selected = found;
      }
    }
  }
  /* RMAX is derived directly from the run groups for this magnitude. */
  extra = 0;
  for (k = 0; k < 41; ++k) {
    unsigned count = (unsigned)cats_mpeg4__rl_begin[intra][last][k + 1] -
                     cats_mpeg4__rl_begin[intra][last][k];
    if (magnitude <= count) extra = k + 1;
  }
  if (extra && run >= extra) {
    found = cats_mpeg4__rl_find(intra, last, run - extra, magnitude);
    if (found >= 0 && (unsigned)table[found].bits + 10 < best) {
      mode = 2;
      selected = found;
    }
  }
  cats_mpeg4__put(b, 7, 3); /* ESCAPE */
  if (mode == 1 || mode == 2) {
    cats_mpeg4__put(b, mode == 1 ? 1u : 2u, mode == 1 ? 0u : 2u);
    cats_mpeg4__put(b, table[selected].bits, table[selected].code);
    cats_mpeg4__put(b, 1, sign);
  } else {
    cats_mpeg4__put(b, 2, 3);
    cats_mpeg4__put(b, 1, last);
    cats_mpeg4__put(b, 6, run);
    cats_mpeg4__put(b, 1, 1);
    cats_mpeg4__put(b, 12, (uint32_t)level & 4095u);
    cats_mpeg4__put(b, 1, 1);
  }
}

/* scan64 is already in zigzag order. Intra DC is handled separately. Return
 * the number of coded AC (intra) or residual (inter) coefficients. */
static inline unsigned cats_mpeg4__block(cats_mpeg4__bw *b,
    const int16_t scan64[64], int is_intra)
{
  int last = 63, previous = is_intra ? 0 : -1, i;
  unsigned count = 0, intra = is_intra ? 1u : 0u;
  while (last > previous && !scan64[last]) --last;
  for (i = previous + 1; i <= last; ++i) if (scan64[i]) {
      cats_mpeg4__run_level(b, intra, (unsigned)(i == last),
                            (unsigned)(i - previous - 1), scan64[i]);
      previous = i;
      ++count;
    }
  return count;
}

static inline unsigned cats_mpeg4__coded_pattern(const int16_t blocks[6][64],
    int is_intra)
{
  unsigned cbp = 0, block, coefficient;
  for (block = 0; block < 6; ++block) {
    for (coefficient = is_intra ? 1u : 0u; coefficient < 64; ++coefficient) {
      if (blocks[block][coefficient]) {
        cbp |= 32u >> block;
        break;
      }
    }
  }
  return cbp;
}

/* Original MPEG-4 Visual transform and closed-loop prediction helpers.
 * Progressive rectangular 8-bit 4:2:0, quant_type=0, one MV/macroblock.
 * The owning header supplies cats_mpeg4__scan (scan index -> natural index).
 * No implementation or runtime dependency on an external codec library.
 */
typedef struct {
  int16_t q[6][64];                 /* zigzag order; absolute intra DC */
  uint8_t recon[6][64];             /* reconstructed raster-order blocks */
  uint64_t sse;
  unsigned cbp, nz;                /* nz excludes separately coded intra DC */
  int dx, dy;                      /* integer luma pixels, not wire MV units */
} cats_mpeg4__candidate;

static inline void cats_mpeg4__basis_init(double *basis)
{
  unsigned u, x;
  for (u = 0; u < 8; ++u)
    for (x = 0; x < 8; ++x)
      basis[u * 8u + x] = (u ? 0.5 : 0.3535533905932737622) *
                          cos(3.14159265358979323846 * (2u * x + 1u) * u / 16.0);
}

static inline unsigned cats_mpeg4__dc_scale(unsigned quant, int chroma)
{
  if (quant <= 4u) return 8u;
  if (chroma) return quant <= 24u ? (quant + 13u) / 2u : quant - 6u;
  if (quant <= 8u) return quant * 2u;
  return quant <= 24u ? quant + 8u : quant * 2u - 16u;
}

static inline int cats_mpeg4__clip_coefficient(int value)
{
  return value < -2048 ? -2048 : value > 2047 ? 2047 : value;
}

/* MPEG-4 Visual second inverse quantisation method. There is no MPEG-style
 * mismatch-control parity adjustment when quant_type is zero. */
static inline int cats_mpeg4__dequant_level(int level, unsigned quant,
    int intra_dc, int chroma)
{
  int value;
  if (intra_dc) {
    value = level * (int)cats_mpeg4__dc_scale(quant, chroma);
  } else if (level) {
    int magnitude = level < 0 ? -level : level;
    value = 2 * (int)quant * magnitude + (int)((quant - 1u) | 1u);
    if (level < 0) value = -value;
  } else {
    value = 0;
  }
  return cats_mpeg4__clip_coefficient(value);
}

/* Choose the closest reconstructed coefficient, including the wider zero
 * interval. Quantisation is an encoder decision; inverse quantisation is the
 * specified decoder operation. Equal-error ties prefer the smaller level.
 * Legal image/residual DCT magnitudes do not exceed 2040; the outer clamp also
 * keeps a manually attenuated or otherwise edited coefficient well-defined. */
static inline int16_t cats_mpeg4__quant_level(double value, unsigned quant,
    int intra_dc, int chroma)
{
  int level;
  if (intra_dc) {
    double scaled = value / cats_mpeg4__dc_scale(quant, chroma);
    double lower_error, upper_error;
    if (scaled <= 0.0) return 0;
    if (scaled >= 255.0) return 255;
    level = (int)floor(scaled);
    lower_error = fabs(value - cats_mpeg4__dequant_level(level, quant, 1, chroma));
    upper_error = fabs(value - cats_mpeg4__dequant_level(level + 1, quant, 1, chroma));
    return (int16_t)(upper_error < lower_error ? level + 1 : level);
  }
  {
    const int sign = value < 0.0 ? -1 : 1;
    const double magnitude = value < 0.0 ? -value : value;
    const int offset = (int)((quant - 1u) | 1u);
    const double estimate = (magnitude - offset) / (2.0 * quant);
    double best_error = magnitude;
    int best = 0, first, last;
    if (estimate <= 1.0) level = 1;
    else if (estimate >= 2047.0) level = 2047;
    else level = (int)floor(estimate);
    first = level > 1 ? level - 1 : 1;
    last = level < 2047 ? level + 1 : 2047;
    for (level = first; level <= last; ++level) {
      int decoded = cats_mpeg4__dequant_level(sign * level, quant, 0, chroma);
      double error = fabs(value - decoded);
      if (error < best_error) {
        best_error = error;
        best = sign * level;
      }
    }
    return (int16_t)best;
  }
}

/* Natural-order orthonormal DCT. Intra blocks use unsigned samples directly;
 * inter blocks use signed prediction errors. No 128 level shift is applied. */
static inline void cats_mpeg4__fdct(const int16_t *samples,
                                    const double *basis, double *coefficients)
{
  double rows[64];
  unsigned y, x, u, v;
  for (y = 0; y < 8; ++y) for (u = 0; u < 8; ++u) {
      double sum = 0.0;
      for (x = 0; x < 8; ++x)
        sum += samples[y * 8u + x] * basis[u * 8u + x];
      rows[y * 8u + u] = sum;
    }
  for (v = 0; v < 8; ++v) for (u = 0; u < 8; ++u) {
      double sum = 0.0;
      for (y = 0; y < 8; ++y)
        sum += rows[y * 8u + u] * basis[v * 8u + y];
      coefficients[v * 8u + u] = sum;
    }
}

/* keep=64 retains all coefficients. Smaller values discard only trailing
 * zigzag positions, after the DCT and before entropy coding/reconstruction.
 * Intra DC is always retained; keep=0 is allowed for an inter zero residual. */
static inline void cats_mpeg4__quant_block(const double *coefficients,
    unsigned quant, int intra, int chroma,
    unsigned keep, int16_t *levels)
{
  unsigned j;
  for (j = 0; j < 64; ++j) {
    if (j >= keep && !(intra && j == 0)) levels[j] = 0;
    else levels[j] = cats_mpeg4__quant_level(coefficients[cats_mpeg4__scan[j]],
                       quant, intra && j == 0, chroma);
  }
}

/* A mathematically orthonormal IDCT with nearest-integer output. MPEG-4 allows
 * compliant finite-precision IDCT implementations; independent integer IDCTs
 * can differ by a sample. Reference pictures always use these actual decoded
 * levels, never the original source. */
static inline void cats_mpeg4__idct(const int16_t *levels, unsigned quant,
                                    int intra, int chroma, const double *basis,
                                    int16_t *samples)
{
  double rows[64];
  int coefficients[64];
  unsigned j, y, x, u, v;
  for (j = 0; j < 64; ++j)
    coefficients[cats_mpeg4__scan[j]] =
      cats_mpeg4__dequant_level(levels[j], quant, intra && j == 0, chroma);
  for (v = 0; v < 8; ++v) for (x = 0; x < 8; ++x) {
      double sum = 0.0;
      for (u = 0; u < 8; ++u)
        sum += coefficients[v * 8u + u] * basis[u * 8u + x];
      rows[v * 8u + x] = sum;
    }
  for (y = 0; y < 8; ++y) for (x = 0; x < 8; ++x) {
      double sum = 0.0;
      for (v = 0; v < 8; ++v)
        sum += rows[v * 8u + x] * basis[v * 8u + y];
      /* Cauchy-Schwarz bounds the sum by 16384 for 12-bit coefficients. */
      samples[y * 8u + x] = (int16_t)floor(sum + 0.5);
    }
}

/* Half-sample coordinates require floor division, including negative MVs. */
static inline int cats_mpeg4__floor_half(int value)
{
  return value >= 0 ? value / 2 : -((-value + 1) / 2);
}

/* One luma MV in half-luma units -> one chroma MV in half-chroma units.
 * Quarter-chroma fractions 1/4, 1/2 and 3/4 all map to 1/2, also for negative
 * vectors. For the encoder's even luma MVs this equals its integer dx/dy. */
static inline int cats_mpeg4__chroma_mv(int half_luma_mv)
{
  int magnitude = half_luma_mv < 0 ? -half_luma_mv : half_luma_mv;
  int rounded = 2 * (magnitude / 4) + (magnitude % 4 != 0);
  return half_luma_mv < 0 ? -rounded : rounded;
}

static inline unsigned cats_mpeg4__reference_sample(const uint8_t *plane,
    unsigned w, unsigned h,
    int x, int y)
{
  if (x < 0) x = 0;
  else if ((unsigned)x >= w) x = (int)w - 1;
  if (y < 0) y = 0;
  else if ((unsigned)y >= h) y = (int)h - 1;
  return plane[(size_t)(unsigned)y * w + (unsigned)x];
}

static inline uint8_t cats_mpeg4__predict_sample(const uint8_t *plane,
    unsigned w, unsigned h,
    int x, int y, int mvx, int mvy,
    unsigned rounding)
{
  int ix = cats_mpeg4__floor_half(mvx), iy = cats_mpeg4__floor_half(mvy);
  unsigned hx = (unsigned)(mvx - 2 * ix), hy = (unsigned)(mvy - 2 * iy);
  unsigned a = cats_mpeg4__reference_sample(plane, w, h, x + ix, y + iy);
  if (hx && hy) {
    unsigned b = cats_mpeg4__reference_sample(plane, w, h, x + ix + 1, y + iy);
    unsigned c = cats_mpeg4__reference_sample(plane, w, h, x + ix, y + iy + 1);
    unsigned d = cats_mpeg4__reference_sample(plane, w, h, x + ix + 1, y + iy + 1);
    return (uint8_t)((a + b + c + d + 2u - rounding) / 4u);
  }
  if (hx) {
    unsigned b = cats_mpeg4__reference_sample(plane, w, h, x + ix + 1, y + iy);
    return (uint8_t)((a + b + 1u - rounding) / 2u);
  }
  if (hy) {
    unsigned c = cats_mpeg4__reference_sample(plane, w, h, x + ix, y + iy + 1);
    return (uint8_t)((a + c + 1u - rounding) / 2u);
  }
  return (uint8_t)a;
}

static inline size_t cats_mpeg4__plane_offset(unsigned channel,
    unsigned w, unsigned h)
{
  size_t pixels = (size_t)w * h;
  return channel ? pixels + (channel - 1u) * (pixels / 4u) : 0u;
}

static inline unsigned cats_mpeg4__block_x(unsigned block, unsigned mx)
{
  return block < 4u ? mx * 16u + (block % 2u) * 8u : mx * 8u;
}

static inline unsigned cats_mpeg4__block_y(unsigned block, unsigned my)
{
  return block < 4u ? my * 16u + (block / 2u) * 8u : my * 8u;
}

static inline void cats_mpeg4__prediction_block(uint8_t *prediction,
    const uint8_t *reference,
    unsigned w, unsigned h,
    unsigned block, unsigned mx,
    unsigned my, int dx, int dy,
    unsigned rounding)
{
  unsigned channel = block < 4u ? 0u : block - 3u;
  unsigned pw = channel ? w / 2u : w, ph = channel ? h / 2u : h;
  unsigned bx = cats_mpeg4__block_x(block, mx), by = cats_mpeg4__block_y(block, my);
  const uint8_t *plane = reference + cats_mpeg4__plane_offset(channel, w, h);
  int mvx = channel ? cats_mpeg4__chroma_mv(2 * dx) : 2 * dx;
  int mvy = channel ? cats_mpeg4__chroma_mv(2 * dy) : 2 * dy;
  unsigned y, x;
  for (y = 0; y < 8; ++y) for (x = 0; x < 8; ++x)
      prediction[y * 8u + x] = cats_mpeg4__predict_sample(plane, pw, ph,
                               (int)(bx + x), (int)(by + y), mvx, mvy, rounding);
}

/* Coefficients are a flat 6*64 natural-order array, allowing callers to retain
 * the transform across quantiser/bit-budget retries. The input and reference
 * are padded planar YUV420 frames, with w/h divisible by 16. */
static inline void cats_mpeg4__mb_coefficients(double *coefficients,
    const uint8_t *source,
    const uint8_t *reference,
    unsigned w, unsigned h,
    unsigned mx, unsigned my,
    const double *basis, int intra,
    int dx, int dy, unsigned rounding)
{
  unsigned k, y, x;
  for (k = 0; k < 6; ++k) {
    unsigned channel = k < 4u ? 0u : k - 3u;
    unsigned pw = channel ? w / 2u : w;
    unsigned bx = cats_mpeg4__block_x(k, mx), by = cats_mpeg4__block_y(k, my);
    const uint8_t *s = source + cats_mpeg4__plane_offset(channel, w, h) +
                       (size_t)by * pw + bx;
    uint8_t prediction[64];
    int16_t samples[64];
    if (intra) memset(prediction, 0, sizeof(prediction));
    else cats_mpeg4__prediction_block(prediction, reference, w, h,
                                        k, mx, my, dx, dy, rounding);
    for (y = 0; y < 8; ++y) for (x = 0; x < 8; ++x)
        samples[y * 8u + x] = (int16_t)((int)s[(size_t)y * pw + x] -
                                        prediction[y * 8u + x]);
    cats_mpeg4__fdct(samples, basis, coefficients + k * 64u);
  }
}

/* Recompute all derived fields after quantisation or caller-controlled
 * coefficient attenuation. No stale source pixels may enter the reference. */
static inline void cats_mpeg4__candidate_reconstruct(cats_mpeg4__candidate *a,
    const uint8_t *source,
    const uint8_t *reference,
    unsigned w, unsigned h,
    unsigned mx, unsigned my,
    unsigned quant,
    const double *basis,
    int intra,
    unsigned rounding)
{
  unsigned k, j, y, x;
  a->sse = 0;
  a->cbp = a->nz = 0;
  for (k = 0; k < 6; ++k) {
    unsigned channel = k < 4u ? 0u : k - 3u;
    unsigned pw = channel ? w / 2u : w;
    unsigned bx = cats_mpeg4__block_x(k, mx), by = cats_mpeg4__block_y(k, my);
    const uint8_t *s = source + cats_mpeg4__plane_offset(channel, w, h) +
                       (size_t)by * pw + bx;
    unsigned nz = 0;
    uint8_t prediction[64];
    int16_t samples[64];
    if (intra) memset(prediction, 0, sizeof(prediction));
    else cats_mpeg4__prediction_block(prediction, reference, w, h,
                                        k, mx, my, a->dx, a->dy, rounding);
    for (j = intra ? 1u : 0u; j < 64; ++j) nz += a->q[k][j] != 0;
    a->nz += nz;
    if (nz) a->cbp |= 1u << (5u - k);
    cats_mpeg4__idct(a->q[k], quant, intra, channel != 0, basis, samples);
    for (y = 0; y < 8; ++y) for (x = 0; x < 8; ++x) {
        unsigned index = y * 8u + x;
        int value = samples[index] + prediction[index], error;
        if (value < 0) value = 0;
        else if (value > 255) value = 255;
        a->recon[k][index] = (uint8_t)value;
        error = (int)s[(size_t)y * pw + x] - value;
        a->sse += (uint64_t)(error * error);
      }
  }
}

static inline void cats_mpeg4__quantize_candidate(cats_mpeg4__candidate *a,
    const double *coefficients,
    const uint8_t *source,
    const uint8_t *reference,
    unsigned w, unsigned h,
    unsigned mx, unsigned my,
    unsigned quant,
    const double *basis,
    int intra, int dx, int dy,
    unsigned rounding,
    unsigned keep)
{
  unsigned k;
  a->dx = dx;
  a->dy = dy;
  for (k = 0; k < 6; ++k)
    cats_mpeg4__quant_block(coefficients + k * 64u, quant, intra, k >= 4u,
                            keep, a->q[k]);
  cats_mpeg4__candidate_reconstruct(a, source, reference, w, h, mx, my,
                                    quant, basis, intra, rounding);
}

static inline void cats_mpeg4__make_candidate(cats_mpeg4__candidate *a,
    const uint8_t *source,
    const uint8_t *reference,
    unsigned w, unsigned h,
    unsigned mx, unsigned my,
    unsigned quant,
    const double *basis,
    int intra, int dx, int dy,
    unsigned rounding, unsigned keep)
{
  double coefficients[6 * 64];
  cats_mpeg4__mb_coefficients(coefficients, source, reference, w, h, mx, my,
                              basis, intra, dx, dy, rounding);
  cats_mpeg4__quantize_candidate(a, coefficients, source, reference, w, h,
                                 mx, my, quant, basis, intra, dx, dy,
                                 rounding, keep);
}

static inline unsigned cats_mpeg4__motion_sad(const uint8_t *source,
    const uint8_t *reference,
    unsigned w, unsigned h,
    unsigned mx, unsigned my,
    int dx, int dy, unsigned rounding,
    unsigned step)
{
  unsigned channel, y, x, sad = 0;
  for (channel = 0; channel < 3; ++channel) {
    unsigned pw = channel ? w / 2u : w, ph = channel ? h / 2u : h;
    unsigned size = channel ? 8u : 16u, bx = mx * size, by = my * size;
    const uint8_t *s = source + cats_mpeg4__plane_offset(channel, w, h);
    const uint8_t *r = reference + cats_mpeg4__plane_offset(channel, w, h);
    int mvx = channel ? cats_mpeg4__chroma_mv(2 * dx) : 2 * dx;
    int mvy = channel ? cats_mpeg4__chroma_mv(2 * dy) : 2 * dy;
    for (y = 0; y < size; y += step) for (x = 0; x < size; x += step) {
        int predicted = cats_mpeg4__predict_sample(r, pw, ph,
                        (int)(bx + x), (int)(by + y), mvx, mvy, rounding);
        int error = (int)s[(size_t)(by + y) * pw + bx + x] - predicted;
        sad += (unsigned)(error < 0 ? -error : error);
      }
  }
  return sad;
}

/* Search all integer luma offsets using every second sample of all planes,
 * then use full-sample SAD for the winning neighbourhood and zero vector.
 * The caller subsequently compares actual entropy cost and reconstructed SSE.
 * Radius 0..15 ensures fcode=1 wire vectors 2*dx,2*dy lie in [-30,30]. */
static inline void cats_mpeg4__search(const uint8_t *source,
                                      const uint8_t *reference,
                                      unsigned w, unsigned h,
                                      unsigned mx, unsigned my,
                                      unsigned radius, unsigned rounding,
                                      int *best_x, int *best_y)
{
  int dx, dy, center_x = 0, center_y = 0;
  unsigned best = cats_mpeg4__motion_sad(source, reference, w, h, mx, my,
                                         0, 0, rounding, 2u);
  for (dy = -(int)radius; dy <= (int)radius; ++dy)
    for (dx = -(int)radius; dx <= (int)radius; ++dx) {
      unsigned magnitude = (unsigned)(abs(dx) + abs(dy));
      unsigned score = cats_mpeg4__motion_sad(source, reference, w, h,
                                              mx, my, dx, dy, rounding, 2u) + magnitude;
      if (score < best) {
        best = score;
        center_x = dx;
        center_y = dy;
      }
    }
  *best_x = *best_y = 0;
  best = cats_mpeg4__motion_sad(source, reference, w, h, mx, my,
                                0, 0, rounding, 1u);
  for (dy = center_y - 1; dy <= center_y + 1; ++dy)
    for (dx = center_x - 1; dx <= center_x + 1; ++dx) {
      unsigned magnitude, score;
      if (dx < -(int)radius || dx > (int)radius ||
          dy < -(int)radius || dy > (int)radius) continue;
      magnitude = (unsigned)(abs(dx) + abs(dy));
      score = cats_mpeg4__motion_sad(source, reference, w, h, mx, my,
                                     dx, dy, rounding, 1u) + 4u * magnitude;
      if (score < best) {
        best = score;
        *best_x = dx;
        *best_y = dy;
      }
    }
}

/* Original ISO BMFF writer for MPEG-4 Visual, one progressive I/P track.
 * mp4v + esds ObjectTypeIndication 0x20, VisualStream 0x04; DecoderSpecificInfo
 * carries the VOS/VO/VOL prefix, while mdat carries the indexed VOP packets.
 * Exact rational timing, variable sample sizes, and explicit sync samples.
 * The bounded 32-bit file layout has one chunk; long durations use version-1
 * movie/track/media headers. No B pictures, therefore composition equals DTS.
 */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_mpeg4__mp4_buf;

static inline void cats_mpeg4__mp4_bytes(cats_mpeg4__mp4_buf *b,
    const uint8_t *p, size_t n)
{
  if (b->bad) return;
  if (b->n > b->cap || n > b->cap - b->n) {
    b->bad = 1;
    return;
  }
  if (b->p && n) memcpy(b->p + b->n, p, n);
  b->n += n;
}

static inline void cats_mpeg4__mp4_zero(cats_mpeg4__mp4_buf *b, size_t n)
{
  if (b->bad) return;
  if (b->n > b->cap || n > b->cap - b->n) {
    b->bad = 1;
    return;
  }
  if (b->p && n) memset(b->p + b->n, 0, n);
  b->n += n;
}

static inline void cats_mpeg4__mp4_uint(cats_mpeg4__mp4_buf *b,
                                        unsigned n, uint64_t v)
{
  uint8_t p[8];
  if (n > 8u) {
    b->bad = 1;
    return;
  }
  for (unsigned i = n; i; --i) {
    p[i - 1u] = (uint8_t)v;
    v >>= 8;
  }
  cats_mpeg4__mp4_bytes(b, p, n);
}

static inline size_t cats_mpeg4__mp4_box(cats_mpeg4__mp4_buf *b,
    const char tag[4])
{
  size_t at = b->n;
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_bytes(b, (const uint8_t *)tag, 4);
  return at;
}

static inline void cats_mpeg4__mp4_end(cats_mpeg4__mp4_buf *b, size_t at)
{
  uint32_t size;
  if (b->bad) return;
  if (at > b->n || b->n - at < 8u || b->n - at > UINT32_MAX) {
    b->bad = 1;
    return;
  }
  size = (uint32_t)(b->n - at);
  if (b->p) for (unsigned i = 4; i; --i) {
      b->p[at + i - 1u] = (uint8_t)size;
      size >>= 8;
    }
}

static inline void cats_mpeg4__mp4_matrix(cats_mpeg4__mp4_buf *b)
{
  static const uint32_t matrix[9] = {
    65536, 0, 0, 0, 65536, 0, 0, 0, 0x40000000
  };
  for (unsigned i = 0; i < 9; ++i) cats_mpeg4__mp4_uint(b, 4, matrix[i]);
}

static inline unsigned cats_mpeg4__mp4_desc_len(uint32_t size)
{
  unsigned n = 1;
  while (size > 127u) {
    ++n;
    size >>= 7;
  }
  return n;
}

static inline void cats_mpeg4__mp4_desc(cats_mpeg4__mp4_buf *b,
                                        unsigned tag, uint32_t size)
{
  unsigned n = cats_mpeg4__mp4_desc_len(size);
  cats_mpeg4__mp4_uint(b, 1, tag);
  for (unsigned i = n; i; --i)
    cats_mpeg4__mp4_uint(b, 1,
                         ((size >> (7u * (i - 1u))) & 127u) | (i > 1u ? 128u : 0u));
}

/* Invoked twice: a checked count-only pass and an exact-size write pass. */
static inline void cats_mpeg4__mp4_layout(cats_mpeg4__mp4_buf *b,
    const uint8_t *stream, const size_t *offsets, const size_t *sizes,
    const uint8_t *keyframes, size_t frames, const uint8_t *decoder_config,
    uint32_t decoder_config_bytes, const cats_mpeg4_config *c,
    unsigned scale, unsigned delta, uint64_t duration, uint32_t maximum,
    uint32_t max_rate, uint32_t avg_rate, uint32_t sync_count)
{
  size_t atom, moov, trak, mdia, minf, dinf, dref, stbl, stsd, entry;
  uint32_t dec_size = 13u + 1u + cats_mpeg4__mp4_desc_len(decoder_config_bytes)
                      + decoder_config_bytes;
  uint32_t es_size = 3u + 1u + cats_mpeg4__mp4_desc_len(dec_size) + dec_size + 3u;
  int wide = duration > UINT32_MAX;

  atom = cats_mpeg4__mp4_box(b, "ftyp");
  cats_mpeg4__mp4_bytes(b, (const uint8_t *)"isom", 4);
  cats_mpeg4__mp4_uint(b, 4, 512);
  cats_mpeg4__mp4_bytes(b, (const uint8_t *)"isomiso2mp41mp42", 16);
  cats_mpeg4__mp4_end(b, atom);
  if (frames) {
    atom = cats_mpeg4__mp4_box(b, "mdat");
    for (size_t i = 0; i < frames; ++i)
      cats_mpeg4__mp4_bytes(b, stream + offsets[i], sizes[i]);
    cats_mpeg4__mp4_end(b, atom);
  }

  moov = cats_mpeg4__mp4_box(b, "moov");
  atom = cats_mpeg4__mp4_box(b, "mvhd");
  cats_mpeg4__mp4_uint(b, 4, wide ? 0x01000000u : 0u);
  cats_mpeg4__mp4_zero(b, wide ? 16u : 8u);
  cats_mpeg4__mp4_uint(b, 4, scale);
  cats_mpeg4__mp4_uint(b, wide ? 8u : 4u, duration);
  cats_mpeg4__mp4_uint(b, 4, 65536);
  cats_mpeg4__mp4_uint(b, 2, 256);
  cats_mpeg4__mp4_zero(b, 10);
  cats_mpeg4__mp4_matrix(b);
  cats_mpeg4__mp4_zero(b, 24);
  cats_mpeg4__mp4_uint(b, 4, 2);
  cats_mpeg4__mp4_end(b, atom);

  trak = cats_mpeg4__mp4_box(b, "trak");
  atom = cats_mpeg4__mp4_box(b, "tkhd");
  cats_mpeg4__mp4_uint(b, 4, wide ? 0x01000007u : 7u);
  cats_mpeg4__mp4_zero(b, wide ? 16u : 8u);
  cats_mpeg4__mp4_uint(b, 4, 1);
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, wide ? 8u : 4u, duration);
  cats_mpeg4__mp4_zero(b, 16);
  cats_mpeg4__mp4_matrix(b);
  cats_mpeg4__mp4_uint(b, 4, (uint32_t)c->width << 16);
  cats_mpeg4__mp4_uint(b, 4, (uint32_t)c->height << 16);
  cats_mpeg4__mp4_end(b, atom);

  mdia = cats_mpeg4__mp4_box(b, "mdia");
  atom = cats_mpeg4__mp4_box(b, "mdhd");
  cats_mpeg4__mp4_uint(b, 4, wide ? 0x01000000u : 0u);
  cats_mpeg4__mp4_zero(b, wide ? 16u : 8u);
  cats_mpeg4__mp4_uint(b, 4, scale);
  cats_mpeg4__mp4_uint(b, wide ? 8u : 4u, duration);
  cats_mpeg4__mp4_uint(b, 2, 0x55c4); /* ISO 639-2/T: und */
  cats_mpeg4__mp4_uint(b, 2, 0);
  cats_mpeg4__mp4_end(b, atom);
  atom = cats_mpeg4__mp4_box(b, "hdlr");
  cats_mpeg4__mp4_zero(b, 8);
  cats_mpeg4__mp4_bytes(b, (const uint8_t *)"vide", 4);
  cats_mpeg4__mp4_zero(b, 12);
  cats_mpeg4__mp4_bytes(b, (const uint8_t *)"cats MPEG-4 Visual", 19);
  cats_mpeg4__mp4_end(b, atom);

  minf = cats_mpeg4__mp4_box(b, "minf");
  atom = cats_mpeg4__mp4_box(b, "vmhd");
  cats_mpeg4__mp4_uint(b, 4, 1);
  cats_mpeg4__mp4_zero(b, 8);
  cats_mpeg4__mp4_end(b, atom);
  dinf = cats_mpeg4__mp4_box(b, "dinf");
  dref = cats_mpeg4__mp4_box(b, "dref");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, 1);
  atom = cats_mpeg4__mp4_box(b, "url ");
  cats_mpeg4__mp4_uint(b, 4, 1);
  cats_mpeg4__mp4_end(b, atom);
  cats_mpeg4__mp4_end(b, dref);
  cats_mpeg4__mp4_end(b, dinf);

  stbl = cats_mpeg4__mp4_box(b, "stbl");
  stsd = cats_mpeg4__mp4_box(b, "stsd");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, 1);
  entry = cats_mpeg4__mp4_box(b, "mp4v");
  cats_mpeg4__mp4_zero(b, 6);
  cats_mpeg4__mp4_uint(b, 2, 1);
  cats_mpeg4__mp4_zero(b, 16);
  cats_mpeg4__mp4_uint(b, 2, c->width);
  cats_mpeg4__mp4_uint(b, 2, c->height);
  cats_mpeg4__mp4_uint(b, 4, 0x00480000);
  cats_mpeg4__mp4_uint(b, 4, 0x00480000);
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 2, 1);
  cats_mpeg4__mp4_uint(b, 1, 18);
  cats_mpeg4__mp4_bytes(b, (const uint8_t *)"cats MPEG-4 Visual", 18);
  cats_mpeg4__mp4_zero(b, 13);
  cats_mpeg4__mp4_uint(b, 2, 24);
  cats_mpeg4__mp4_uint(b, 2, 65535);
  atom = cats_mpeg4__mp4_box(b, "esds");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_desc(b, 3, es_size);
  cats_mpeg4__mp4_uint(b, 2, 1);
  cats_mpeg4__mp4_uint(b, 1, 0);
  cats_mpeg4__mp4_desc(b, 4, dec_size);
  cats_mpeg4__mp4_uint(b, 1, 0x20);
  cats_mpeg4__mp4_uint(b, 1, 0x11);
  cats_mpeg4__mp4_uint(b, 3, maximum);
  cats_mpeg4__mp4_uint(b, 4, max_rate);
  cats_mpeg4__mp4_uint(b, 4, avg_rate);
  cats_mpeg4__mp4_desc(b, 5, decoder_config_bytes);
  cats_mpeg4__mp4_bytes(b, decoder_config, decoder_config_bytes);
  cats_mpeg4__mp4_desc(b, 6, 1);
  cats_mpeg4__mp4_uint(b, 1, 2);
  cats_mpeg4__mp4_end(b, atom);
  atom = cats_mpeg4__mp4_box(b, "pasp");
  cats_mpeg4__mp4_uint(b, 4, 1);
  cats_mpeg4__mp4_uint(b, 4, 1);
  cats_mpeg4__mp4_end(b, atom);
  cats_mpeg4__mp4_end(b, entry);
  cats_mpeg4__mp4_end(b, stsd);

  atom = cats_mpeg4__mp4_box(b, "stts");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, frames ? 1u : 0u);
  if (frames) {
    cats_mpeg4__mp4_uint(b, 4, frames);
    cats_mpeg4__mp4_uint(b, 4, delta);
  }
  cats_mpeg4__mp4_end(b, atom);
  atom = cats_mpeg4__mp4_box(b, "stsc");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, frames ? 1u : 0u);
  if (frames) {
    cats_mpeg4__mp4_uint(b, 4, 1);
    cats_mpeg4__mp4_uint(b, 4, frames);
    cats_mpeg4__mp4_uint(b, 4, 1);
  }
  cats_mpeg4__mp4_end(b, atom);
  atom = cats_mpeg4__mp4_box(b, "stsz");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, frames);
  for (size_t i = 0; i < frames; ++i) cats_mpeg4__mp4_uint(b, 4, sizes[i]);
  cats_mpeg4__mp4_end(b, atom);
  atom = cats_mpeg4__mp4_box(b, "stco");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, frames ? 1u : 0u);
  if (frames) cats_mpeg4__mp4_uint(b, 4, 40);
  cats_mpeg4__mp4_end(b, atom);
  if (frames) {
    atom = cats_mpeg4__mp4_box(b, "stss");
    cats_mpeg4__mp4_uint(b, 4, 0);
    cats_mpeg4__mp4_uint(b, 4, sync_count);
    for (size_t i = 0; i < frames; ++i)
      if (keyframes[i]) cats_mpeg4__mp4_uint(b, 4, i + 1u);
    cats_mpeg4__mp4_end(b, atom);
  }
  cats_mpeg4__mp4_end(b, stbl);
  cats_mpeg4__mp4_end(b, minf);
  cats_mpeg4__mp4_end(b, mdia);
  cats_mpeg4__mp4_end(b, trak);
  if (!frames) {
    size_t mvex = cats_mpeg4__mp4_box(b, "mvex");
    atom = cats_mpeg4__mp4_box(b, "trex");
    cats_mpeg4__mp4_uint(b, 4, 0);
    cats_mpeg4__mp4_uint(b, 4, 1);
    cats_mpeg4__mp4_uint(b, 4, 1);
    cats_mpeg4__mp4_uint(b, 4, delta);
    cats_mpeg4__mp4_uint(b, 4, 0);
    cats_mpeg4__mp4_uint(b, 4, 0);
    cats_mpeg4__mp4_end(b, atom);
    cats_mpeg4__mp4_end(b, mvex);
  }
  cats_mpeg4__mp4_end(b, moov);
}

/* Atomic outputs. 0 success, -1 invalid input, -2 allocation, -3 MP4 field
 * or file-size limit. The caller has already validated/encoded its VOPs.
 * scale is limited by MPEG-4 Visual's 16-bit time_increment_resolution;
 * accepting a non-reduced public ratio still preserves its exact rate.
 */
static inline int cats_mpeg4__mux_mp4(const uint8_t *stream, size_t stream_bytes,
                                      const size_t *offsets, const size_t *sizes, const uint8_t *keyframes,
                                      size_t frames, const uint8_t *decoder_config, size_t decoder_config_bytes,
                                      const cats_mpeg4_config *c, uint8_t **out, size_t *out_bytes)
{
  unsigned gcd, rem, scale, delta;
  size_t media_bytes = 0;
  uint32_t maximum = 0, sync_count = 0;
  uint64_t duration, max_rate, avg_rate, rate_numerator;
  cats_mpeg4__mp4_buf count = {NULL, 0, UINT32_MAX, 0}, write;
  uint8_t *result;
  if (!stream || !stream_bytes || !offsets || !sizes || !keyframes ||
      !frames || !decoder_config || !decoder_config_bytes || !c ||
      !out || !out_bytes || !c->width || c->width > 65535u ||
      !c->height || c->height > 65535u || !c->fps_num || !c->fps_den)
    return -1;
  if (frames > UINT32_MAX || decoder_config_bytes > 0x0fffffdfu) return -3;
  if (!keyframes[0]) return -1;
  gcd = c->fps_num;
  rem = c->fps_den;
  while (rem) {
    unsigned r = gcd % rem;
    gcd = rem;
    rem = r;
  }
  scale = c->fps_num / gcd;
  delta = c->fps_den / gcd;
  if (scale > 65535u) return -1;
  duration = (uint64_t)frames * delta;
  for (size_t i = 0; i < frames; ++i) {
    if (!sizes[i] || offsets[i] > stream_bytes ||
        sizes[i] > stream_bytes - offsets[i] || keyframes[i] > 1u) return -1;
    if (sizes[i] > 0xffffffu || sizes[i] > UINT32_MAX - 40u - media_bytes)
      return -3;
    media_bytes += sizes[i];
    if (sizes[i] > maximum) maximum = (uint32_t)sizes[i];
    sync_count += keyframes[i];
  }
  rate_numerator = (uint64_t)maximum * 8u * scale;
  max_rate = rate_numerator / delta + (rate_numerator % delta != 0u);
  rate_numerator = (uint64_t)media_bytes * 8u * scale;
  avg_rate = rate_numerator / duration + (rate_numerator % duration != 0u);
  if (max_rate > UINT32_MAX || avg_rate > UINT32_MAX) return -3;
  cats_mpeg4__mp4_layout(&count, stream, offsets, sizes, keyframes, frames,
                         decoder_config, (uint32_t)decoder_config_bytes, c, scale, delta, duration,
                         maximum, (uint32_t)max_rate, (uint32_t)avg_rate, sync_count);
  if (count.bad) return -3;
  result = (uint8_t *)malloc(count.n);
  if (!result) return -2;
  write.p = result;
  write.n = 0;
  write.cap = count.n;
  write.bad = 0;
  cats_mpeg4__mp4_layout(&write, stream, offsets, sizes, keyframes, frames,
                         decoder_config, (uint32_t)decoder_config_bytes, c, scale, delta, duration,
                         maximum, (uint32_t)max_rate, (uint32_t)avg_rate, sync_count);
  if (write.bad || write.n != count.n) {
    free(result);
    return -3;
  }
  *out = result;
  *out_bytes = write.n;
  return 0;
}

/* Public MPEG-4 encoder contract:
 * - tight 8-bit planar Y, Cb, Cr; chroma dimensions are ceil(width/2),
 *   ceil(height/2), including for odd-sized pictures;
 * - Simple Profile Level 6, progressive I/P VOPs, no B pictures;
 * - dimensions 1..1280 by 1..720, <=3600 macroblocks and <=108000 MB/s;
 * - exact positive rational fps <=60, reduced numerator/denominator <=65535;
 * - quantiser 1..31 is a minimum; gop 1..132; integer motion_range 0..15;
 * - each frame is bounded by 12 Mbit/s at the selected fps and the Level 6
 *   VBV size. Quantiser increases, then trailing AC reduction, enforce this.
 * - 0 success, -1 invalid arguments, -2 allocation failure, -3 size/internal
 *   limit. All public outputs, including optional stats, are atomic on error.
 * - src_bytes must equal frames * cats_mpeg4_frame_bytes(config).
 *   Complete output is limited to UINT32_MAX bytes; frames to UINT32_MAX.
 * - caller frees the allocated output using free(). No external codec calls.
 */
static inline unsigned cats_mpeg4__gcd(unsigned a, unsigned b)
{
  while (b) {
    unsigned r = a % b;
    a = b;
    b = r;
  }
  return a;
}

static inline size_t cats_mpeg4_frame_bytes(const cats_mpeg4_config *c)
{
  unsigned d, n, den;
  uint64_t macroblocks;
  if (!c || !c->width || c->width > 1280u || !c->height ||
      c->height > 720u || !c->quantiser || c->quantiser > 31u ||
      !c->gop || c->gop > 132u || c->motion_range > 15u ||
      !c->fps_num || !c->fps_den) return 0;
  d = cats_mpeg4__gcd(c->fps_num, c->fps_den);
  n = c->fps_num / d;
  den = c->fps_den / d;
  if (n > 65535u || den > 65535u || (uint64_t)n > 60u * (uint64_t)den)
    return 0;
  macroblocks = (uint64_t)((c->width + 15u) / 16u) *
                ((c->height + 15u) / 16u);
  if (macroblocks > 3600u || macroblocks * n > 108000u * (uint64_t)den)
    return 0;
  return (size_t)c->width * c->height +
         2u * (size_t)((c->width + 1u) / 2u) * ((c->height + 1u) / 2u);
}

typedef struct {
  double intra[384], inter[384];
  int dx, dy;
} cats_mpeg4__cached_mb;

typedef struct {
  int16_t *dc[3], *motion;
  size_t stride[3], count[3];
  unsigned mb_width, mb_height;
} cats_mpeg4__predictors;

static inline void cats_mpeg4__reset_predictors(cats_mpeg4__predictors *p)
{
  unsigned k;
  for (k = 0; k < 3; ++k)
    for (size_t j = 0; j < p->count[k]; ++j) p->dc[k][j] = 1024;
  memset(p->motion, 0, (size_t)p->mb_width * p->mb_height * 2u * sizeof(int16_t));
}

static inline size_t cats_mpeg4__dc_position(const cats_mpeg4__predictors *p,
    unsigned k, unsigned mx, unsigned my)
{
  unsigned ch = k < 4u ? 0u : k - 3u;
  unsigned bx = k < 4u ? mx * 2u + k % 2u : mx;
  unsigned by = k < 4u ? my * 2u + k / 2u : my;
  return (size_t)(by + 1u) * p->stride[ch] + bx + 1u;
}

/* mode 0 is P skip, 1 is intra, 2 is inter. State follows transmitted data. */
static inline void cats_mpeg4__emit_mb(cats_mpeg4__bw *b,
                                       cats_mpeg4__predictors *p, const cats_mpeg4__candidate *a,
                                       unsigned mx, unsigned my, unsigned q, int is_p, unsigned mode)
{
  unsigned k;
  size_t mv = ((size_t)my * p->mb_width + mx) * 2u;
  if (mode == 0u) cats_mpeg4__put(b, 1, 1);
  else {
    cats_mpeg4__mb_header(b, is_p, mode == 1u, a->cbp);
    if (mode == 2u) {
      int px, py;
      cats_mpeg4__motion_prediction(p->motion, p->mb_width, mx, my, &px, &py);
      cats_mpeg4__motion(b, 2 * a->dx - px);
      cats_mpeg4__motion(b, 2 * a->dy - py);
    }
  }
  for (k = 0; k < 6; ++k) {
    unsigned ch = k < 4u ? 0u : k - 3u;
    if (mode == 1u) {
      unsigned bx = k < 4u ? mx * 2u + k % 2u : mx;
      unsigned by = k < 4u ? my * 2u + k / 2u : my;
      int difference = cats_mpeg4__dc_difference(p->dc[ch], p->stride[ch],
                       bx, by, a->q[k][0], cats_mpeg4__dc_scale(q, ch != 0u));
      cats_mpeg4__dc(b, difference, ch != 0u);
    } else p->dc[ch][cats_mpeg4__dc_position(p, k, mx, my)] = 1024;
    if (mode && (a->cbp & (32u >> k)))
      cats_mpeg4__block(b, a->q[k], mode == 1u);
  }
  p->motion[mv] = mode == 2u ? (int16_t)(2 * a->dx) : 0;
  p->motion[mv + 1u] = mode == 2u ? (int16_t)(2 * a->dy) : 0;
}

/* Entropy trials preserve all DC and MV prediction state. The bit writer's
 * NULL destination is an exact counter, not an approximate bitrate model. */
static inline size_t cats_mpeg4__mb_bits(cats_mpeg4__predictors *p,
    const cats_mpeg4__candidate *a, unsigned mx, unsigned my,
    unsigned q, int is_p, unsigned mode)
{
  int16_t saved[8];
  size_t mv = ((size_t)my * p->mb_width + mx) * 2u;
  cats_mpeg4__bw b = {NULL, (size_t) -1, 0, 0};
  unsigned k;
  for (k = 0; k < 6; ++k)
    saved[k] = p->dc[k < 4u ? 0u : k - 3u][cats_mpeg4__dc_position(p, k, mx, my)];
  saved[6] = p->motion[mv];
  saved[7] = p->motion[mv + 1u];
  cats_mpeg4__emit_mb(&b, p, a, mx, my, q, is_p, mode);
  for (k = 0; k < 6; ++k)
    p->dc[k < 4u ? 0u : k - 3u][cats_mpeg4__dc_position(p, k, mx, my)] = saved[k];
  p->motion[mv] = saved[6];
  p->motion[mv + 1u] = saved[7];
  return b.bad ? (size_t) -1 : b.bits;
}

static inline void cats_mpeg4__skip_candidate(cats_mpeg4__candidate *a,
    const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h,
    unsigned mx, unsigned my)
{
  unsigned k, y, x;
  memset(a, 0, sizeof(*a));
  for (k = 0; k < 6; ++k) {
    unsigned ch = k < 4u ? 0u : k - 3u, pw = ch ? w / 2u : w;
    size_t at = cats_mpeg4__plane_offset(ch, w, h) +
                (size_t)cats_mpeg4__block_y(k, my) * pw + cats_mpeg4__block_x(k, mx);
    for (y = 0; y < 8; ++y) for (x = 0; x < 8; ++x) {
        int e = (int)src[at + (size_t)y * pw + x] - ref[at + (size_t)y * pw + x];
        a->recon[k][y * 8u + x] = ref[at + (size_t)y * pw + x];
        a->sse += (uint64_t)(e * e);
      }
  }
}

static inline void cats_mpeg4__store_mb(uint8_t *cur,
                                        const cats_mpeg4__candidate *a, unsigned w, unsigned h, unsigned mx, unsigned my)
{
  for (unsigned k = 0; k < 6; ++k) {
    unsigned ch = k < 4u ? 0u : k - 3u, pw = ch ? w / 2u : w;
    size_t at = cats_mpeg4__plane_offset(ch, w, h) +
                (size_t)cats_mpeg4__block_y(k, my) * pw + cats_mpeg4__block_x(k, mx);
    for (unsigned y = 0; y < 8; ++y)
      memcpy(cur + at + (size_t)y * pw, a->recon[k] + y * 8u, 8);
  }
}

static inline void cats_mpeg4__pad_frame(uint8_t *dst, const uint8_t *src,
    unsigned w, unsigned h, unsigned width, unsigned height)
{
  size_t source_offset = 0;
  for (unsigned ch = 0; ch < 3; ++ch) {
    unsigned sw = ch ? (width + 1u) / 2u : width;
    unsigned sh = ch ? (height + 1u) / 2u : height;
    unsigned pw = ch ? w / 2u : w, ph = ch ? h / 2u : h;
    uint8_t *d = dst + cats_mpeg4__plane_offset(ch, w, h);
    for (unsigned y = 0; y < ph; ++y) {
      const uint8_t *s = src + source_offset + (size_t)(y < sh ? y : sh - 1u) * sw;
      memcpy(d + (size_t)y * pw, s, sw);
      memset(d + (size_t)y * pw + sw, s[sw - 1u], pw - sw);
    }
    source_offset += (size_t)sw * sh;
  }
}

/* Private observer used by the independent regression to compare reconstructed
 * references with decoder output. Public APIs never request a reconstruction. */
static inline void cats_mpeg4__crop_frame(uint8_t *dst, const uint8_t *src,
    unsigned w, unsigned h, unsigned width, unsigned height)
{
  size_t offset = 0;
  for (unsigned ch = 0; ch < 3; ++ch) {
    unsigned sw = ch ? (width + 1u) / 2u : width;
    unsigned sh = ch ? (height + 1u) / 2u : height, pw = ch ? w / 2u : w;
    const uint8_t *s = src + cats_mpeg4__plane_offset(ch, w, h);
    for (unsigned y = 0; y < sh; ++y)
      memcpy(dst + offset + (size_t)y * sw, s + (size_t)y * pw, sw);
    offset += (size_t)sw * sh;
  }
}

static inline void cats_mpeg4__cache_frame(cats_mpeg4__cached_mb *cache,
    const uint8_t *src, const uint8_t *ref, unsigned w, unsigned h,
    const double *basis, int is_p, unsigned radius)
{
  for (unsigned my = 0; my < h / 16u; ++my)
    for (unsigned mx = 0; mx < w / 16u; ++mx) {
      cats_mpeg4__cached_mb *m = cache + (size_t)my * (w / 16u) + mx;
      m->dx = m->dy = 0;
      cats_mpeg4__mb_coefficients(m->intra, src, ref, w, h, mx, my,
                                  basis, 1, 0, 0, 0);
      if (is_p) {
        cats_mpeg4__search(src, ref, w, h, mx, my, radius, 0, &m->dx, &m->dy);
        cats_mpeg4__mb_coefficients(m->inter, src, ref, w, h, mx, my,
                                    basis, 0, m->dx, m->dy, 0);
      }
    }
}

static inline int cats_mpeg4__frame_trial(cats_mpeg4__bw *b,
    cats_mpeg4__predictors *predictors, const cats_mpeg4__cached_mb *cache,
    const uint8_t *src, const uint8_t *ref, uint8_t *cur,
    unsigned w, unsigned h, const double *basis, int is_p,
    unsigned q, unsigned keep, unsigned resolution, unsigned increment,
    unsigned seconds, cats_mpeg4_stats *st)
{
  cats_mpeg4__candidate intra, inter, skip;
  memset(st, 0, sizeof(*st));
  b->bits = 0;
  b->bad = 0;
  cats_mpeg4__reset_predictors(predictors);
  cats_mpeg4__vop(b, is_p, q, resolution, increment, seconds);
  for (unsigned my = 0; my < h / 16u; ++my)
    for (unsigned mx = 0; mx < w / 16u; ++mx) {
      const cats_mpeg4__cached_mb *m = cache + (size_t)my * (w / 16u) + mx;
      const cats_mpeg4__candidate *chosen = &intra;
      unsigned mode = 1;
      cats_mpeg4__quantize_candidate(&intra, m->intra, src, ref, w, h,
                                     mx, my, q, basis, 1, 0, 0, 0, keep);
      if (is_p) {
        size_t bits = cats_mpeg4__mb_bits(predictors, &intra, mx, my, q, 1, 1);
        uint64_t score, candidate_score;
        if (bits == (size_t) -1) return -3;
        score = 4u * intra.sse + 3u * (uint64_t)q * q * bits;
        cats_mpeg4__quantize_candidate(&inter, m->inter, src, ref, w, h,
                                       mx, my, q, basis, 0, m->dx, m->dy, 0, keep);
        bits = cats_mpeg4__mb_bits(predictors, &inter, mx, my, q, 1, 2);
        if (bits == (size_t) -1) return -3;
        candidate_score = 4u * inter.sse + 3u * (uint64_t)q * q * bits;
        if (candidate_score < score) {
          score = candidate_score;
          chosen = &inter;
          mode = 2;
        }
        cats_mpeg4__skip_candidate(&skip, src, ref, w, h, mx, my);
        candidate_score = 4u * skip.sse + 3u * (uint64_t)q * q;
        if (candidate_score <= score) {
          chosen = &skip;
          mode = 0;
        }
      }
      cats_mpeg4__emit_mb(b, predictors, chosen, mx, my, q, is_p, mode);
      cats_mpeg4__store_mb(cur, chosen, w, h, mx, my);
      if (mode == 1u) ++st->intra_macroblocks;
      else if (mode == 2u) {
        ++st->inter_macroblocks;
        st->residual_macroblocks += chosen->cbp != 0;
        st->motion_macroblocks += chosen->dx != 0 || chosen->dy != 0;
      } else ++st->skipped_macroblocks;
      st->nonzero_ac += chosen->nz;
    }
  cats_mpeg4__stuff(b);
  return b->bad ? -3 : 0;
}

static inline int cats_mpeg4__append(uint8_t **p, size_t *length, size_t *capacity,
                                     const uint8_t *src, size_t bytes)
{
  size_t need, cap;
  uint8_t *next;
  if (*length > UINT32_MAX || bytes > UINT32_MAX - *length) return -3;
  need = *length + bytes;
  if (need > *capacity) {
    cap = *capacity ? *capacity : 4096u;
    while (cap < need) {
      if (cap > UINT32_MAX / 2u) {
        cap = need;
        break;
      }
      cap *= 2u;
    }
    next = (uint8_t *)realloc(*p, cap);
    if (!next) return -2;
    *p = next;
    *capacity = cap;
  }
  memcpy(*p + *length, src, bytes);
  *length = need;
  return 0;
}

/* v1513: measured MPEG-4 Visual I/P frame plan, original MPL-2.0 code.
 * The compact pass minimizes packet bytes locally, not globally across P refs. */
typedef struct {
  unsigned min_quantiser, max_quantiser;
  size_t max_file_bytes;
} cats_mpeg4_rate_config;
typedef struct {
  unsigned min_quantiser, max_quantiser, force_i, weight;
  size_t max_packet_bytes;
} cats_mpeg4_frame_plan;
typedef struct {
  size_t packet_bytes;
  uint64_t sse;
  unsigned quantiser, keyframe;
} cats_mpeg4_frame_result;
typedef struct {
  size_t trials, bytes, compact_pass_bytes;
  uint64_t sse;
  unsigned used_compact_pass;
} cats_mpeg4_rate_stats;
typedef struct {
  const cats_mpeg4_rate_config *cfg;
  const cats_mpeg4_frame_plan *plan;
  cats_mpeg4_frame_result *trace;
  const cats_mpeg4_frame_result *baseline;
  uint64_t weights, reserve, remaining, sse;
  size_t trials;
  int compact;
} cats_mpeg4__rate_pass;

static inline uint64_t cats_mpeg4__visible_sse(const uint8_t *a,
    const uint8_t *b, unsigned w, unsigned h, unsigned width, unsigned height)
{
  uint64_t sse = 0;
  size_t off = 0;
  for (unsigned ch = 0; ch < 3; ++ch) {
    unsigned stride = ch ? w / 2u : w, rows = ch ? h / 2u : h;
    unsigned vw = ch ? (width + 1u) / 2u : width;
    unsigned vh = ch ? (height + 1u) / 2u : height;
    for (unsigned y = 0; y < vh; ++y)
      for (unsigned x = 0; x < vw; ++x) {
        size_t i = off + (size_t)y * stride + x;
        int d = (int)a[i] - (int)b[i];
        sse += (unsigned)(d * d);
      }
    off += (size_t)stride * rows;
  }
  return sse;
}

static inline int cats_mpeg4__is_p(const cats_mpeg4_config *c,
                                   const cats_mpeg4__rate_pass *rate, size_t f)
{
  return f % c->gop != 0u && !(rate && rate->plan && rate->plan[f].force_i);
}

/* Count actual MP4 overhead using the same serializer, with zero-byte samples.
 * All offsets and sizes must be zero, and stream points at a valid prefix. */
static inline size_t cats_mpeg4__rate_overhead(const cats_mpeg4_config *c,
    const uint8_t *prefix, size_t prefix_bytes, const size_t *offsets,
    const size_t *sizes, const uint8_t *keys, size_t frames,
    unsigned num, unsigned den, int mp4)
{
  if (!mp4) return prefix_bytes;
  cats_mpeg4__mp4_buf count = {NULL, 0, UINT32_MAX, 0};
  uint32_t sync_count = 0;
  for (size_t f = 0; f < frames; ++f) sync_count += keys[f];
  cats_mpeg4__mp4_layout(&count, prefix, offsets, sizes, keys, frames,
                         prefix, (uint32_t)prefix_bytes, c, num, den, (uint64_t)frames * den,
                         0, 0, 0, sync_count);
  return count.bad ? 0 : count.n;
}

/* Shared implementation; reconstruction is a private regression observer. */
static inline int cats_mpeg4__encode_impl(const uint8_t *src, size_t src_bytes,
    size_t frames, const cats_mpeg4_config *c, uint8_t **out, size_t *out_bytes,
    cats_mpeg4_stats *stats, int mp4, uint8_t *reconstruction,
    cats_mpeg4__rate_pass *rate)
{
  size_t fb = cats_mpeg4_frame_bytes(c), mbs, padded_bytes, scratch_bytes;
  unsigned w, h, gcd, num, den;
  uint64_t bit_budget;
  size_t budget, prefix_bytes, length = 0, capacity = 0, result_bytes = 0;
  uint8_t *mem = NULL, *scratch = NULL, *encoded = NULL, *result = NULL;
  uint8_t *source, *reference, *current, *keyframes = NULL;
  size_t *index = NULL, *offsets, *sizes;
  int16_t *prediction_memory = NULL;
  cats_mpeg4__cached_mb *cache = NULL;
  cats_mpeg4__predictors p;
  cats_mpeg4__bw writer;
  cats_mpeg4_stats total;
  double basis[64];
  uint8_t prefix[64];
  int status = -2;
  if (!src || !out || !out_bytes || !fb || !frames) return -1;
  if (frames > UINT32_MAX || frames > (size_t) -1 / fb) return -3;
  if (src_bytes != frames * fb) return -1;
  w = (c->width + 15u) & ~15u;
  h = (c->height + 15u) & ~15u;
  mbs = (size_t)(w / 16u) * (h / 16u);
  if (frames > (size_t) -1 / (mbs * 384u) ||
      frames > (size_t) -1 / (2u * sizeof(size_t))) return -3;
  padded_bytes = (size_t)w * h * 3u / 2u;
  scratch_bytes = mbs * 1536u + 16384u;
  gcd = cats_mpeg4__gcd(c->fps_num, c->fps_den);
  num = c->fps_num / gcd;
  den = c->fps_den / gcd;
  bit_budget = UINT64_C(12000000) * den / num;
  if (bit_budget > UINT64_C(248) * 16384u) bit_budget = UINT64_C(248) * 16384u;
  budget = (size_t)(bit_budget / 8u);
  memset(&total, 0, sizeof(total));
  total.frames = frames;
  total.min_quantiser = 31;
  total.min_coefficients = 64;
  total.profile_level = 6;
  writer.p = prefix;
  writer.cap = sizeof(prefix);
  writer.bits = 0;
  writer.bad = 0;
  cats_mpeg4__headers(&writer, c->width, c->height, num, 6);
  if (writer.bad) return -3;
  prefix_bytes = writer.bits / 8u;
  mem = (uint8_t *)malloc(padded_bytes * 3u);
  scratch = (uint8_t *)malloc(scratch_bytes);
  cache = (cats_mpeg4__cached_mb *)malloc(mbs * sizeof(*cache));
  index = (size_t *)malloc(frames * 2u * sizeof(size_t));
  keyframes = (uint8_t *)malloc(frames);
  p.mb_width = w / 16u;
  p.mb_height = h / 16u;
  p.stride[0] = p.mb_width * 2u + 2u;
  p.stride[1] = p.stride[2] = p.mb_width + 2u;
  p.count[0] = p.stride[0] * (p.mb_height * 2u + 2u);
  p.count[1] = p.count[2] = p.stride[1] * (p.mb_height + 2u);
  prediction_memory = (int16_t *)malloc((p.count[0] + p.count[1] + p.count[2] +
                                         2u * mbs) * sizeof(int16_t));
  if (!mem || !scratch || !cache || !index || !keyframes || !prediction_memory)
    goto cleanup;
  source = mem;
  reference = mem + padded_bytes;
  current = reference + padded_bytes;
  memset(reference, 0, padded_bytes);
  p.dc[0] = prediction_memory;
  p.dc[1] = p.dc[0] + p.count[0];
  p.dc[2] = p.dc[1] + p.count[1];
  p.motion = p.dc[2] + p.count[2];
  offsets = index;
  sizes = index + frames;
  if (rate) {
    memset(index, 0, frames * 2u * sizeof(size_t));
    for (size_t f = 0; f < frames; ++f)
      keyframes[f] = (uint8_t)!cats_mpeg4__is_p(c, rate, f);
    size_t overhead = cats_mpeg4__rate_overhead(c, prefix, prefix_bytes,
                      offsets, sizes, keyframes, frames, num, den, mp4);
    if (!overhead) {
      status = -3;
      goto cleanup;
    }
    if (!rate->compact && rate->cfg->max_file_bytes) {
      if (overhead >= rate->cfg->max_file_bytes) {
        status = -4;
        goto cleanup;
      }
      rate->remaining = rate->cfg->max_file_bytes - overhead;
      if (rate->reserve > rate->remaining) {
        status = -4;
        goto cleanup;
      }
    }
  }
  cats_mpeg4__basis_init(basis);
  status = cats_mpeg4__append(&encoded, &length, &capacity, prefix, prefix_bytes);
  if (status) goto cleanup;
  writer.p = scratch;
  writer.cap = scratch_bytes;
  for (size_t f = 0; f < frames; ++f) {
    uint64_t ticks = (uint64_t)f * den;
    uint64_t last_seconds = f ? (uint64_t)(f - 1u) * den / num : 0;
    unsigned seconds = (unsigned)(ticks / num - last_seconds);
    unsigned increment = (unsigned)(ticks % num);
    unsigned q = c->quantiser, keep = 64, low = q, high = 31;
    unsigned best_q = 0, best_keep = 0;
    int is_p = cats_mpeg4__is_p(c, rate, f), stage = 0;
    size_t allowed = budget - (f == 0u ? prefix_bytes : 0u);
    cats_mpeg4_stats trial;
    cats_mpeg4__pad_frame(source, src + f * fb, w, h, c->width, c->height);
    /* One-MB-wide pictures use zero MV: deployed decoders disagree on
     * sole-top-neighbor MV prediction. Inter residual coding stays active. */
    cats_mpeg4__cache_frame(cache, source, reference, w, h, basis, is_p,
                            w == 16u ? 0u : c->motion_range);
    if (rate) {
      const cats_mpeg4_frame_plan *fp = rate->plan ? rate->plan + f : NULL;
      unsigned qmin = fp ? fp->min_quantiser : rate->cfg->min_quantiser;
      unsigned qmax = fp ? fp->max_quantiser : rate->cfg->max_quantiser;
      unsigned weight = fp ? fp->weight : 1u;
      uint64_t best_sse = UINT64_MAX;
      size_t best_bytes = SIZE_MAX;
      if (fp && fp->max_packet_bytes && fp->max_packet_bytes < allowed)
        allowed = fp->max_packet_bytes;
      if (!rate->compact && rate->cfg->max_file_bytes) {
        uint64_t base = rate->baseline[f].packet_bytes;
        uint64_t share = base + (rate->remaining - rate->reserve) * weight / rate->weights;
        if (share < allowed) allowed = (size_t)share;
      }
      for (q = qmin; q <= qmax; ++q) {
        uint64_t sse;
        size_t bytes;
        status = cats_mpeg4__frame_trial(&writer, &p, cache, source, reference,
                                         current, w, h, basis, is_p, q, 64, num, increment, seconds, &trial);
        if (status) goto cleanup;
        ++rate->trials;
        bytes = writer.bits / 8u;
        if (bytes > allowed) continue;
        sse = cats_mpeg4__visible_sse(source, current, w, h, c->width, c->height);
        if (!best_q || (rate->compact ?
                        (bytes < best_bytes || (bytes == best_bytes && sse < best_sse)) :
                        (sse < best_sse || (sse == best_sse && bytes < best_bytes)))) {
          best_q = q;
          best_bytes = bytes;
          best_sse = sse;
        }
      }
      if (!best_q) {
        status = -4;
        goto cleanup;
      }
      q = best_q;
      status = cats_mpeg4__frame_trial(&writer, &p, cache, source, reference,
                                       current, w, h, basis, is_p, q, 64, num, increment, seconds, &trial);
      if (status) goto cleanup;
      ++rate->trials;
      if (writer.bits / 8u != best_bytes ||
          cats_mpeg4__visible_sse(source, current, w, h, c->width, c->height) != best_sse) {
        status = -3;
        goto cleanup;
      }
      rate->trace[f].packet_bytes = best_bytes;
      rate->trace[f].sse = best_sse;
      rate->trace[f].quantiser = q;
      rate->trace[f].keyframe = (unsigned)!is_p;
      rate->sse += best_sse;
      if (!rate->compact && rate->cfg->max_file_bytes) {
        rate->remaining -= best_bytes;
        rate->reserve -= rate->baseline[f].packet_bytes;
        rate->weights -= weight;
      }
    } else {
      /* Try requested quality, then bound the search by q31. A known fitting
       * result is always re-encoded after the binary search, so correctness
       * does not depend on monotonic rate/distortion mode choices. */
      for (;;) {
        int fits;
        status = cats_mpeg4__frame_trial(&writer, &p, cache, source, reference,
                                         current, w, h, basis, is_p, q, keep, num, increment, seconds, &trial);
        if (status) goto cleanup;
        fits = writer.bits / 8u <= allowed;
        if (stage == 0) {
          if (fits) break;
          low = q + 1u;
          q = 31;
          stage = 1;
          if (low > 31u) stage = 2;
          if (stage == 2) keep = 32;
        } else if (stage == 1) {
          if (fits) {
            best_q = q;
            best_keep = 64;
            if (q <= low) break;
            high = q - 1u;
          } else low = q + 1u;
          if (!best_q && low > 31u) {
            keep = 32;
            stage = 2;
          } else if (low > high) {
            q = best_q;
            stage = 4;
          } else q = low + (high - low) / 2u;
        } else if (stage == 2) {
          if (fits) {
            best_q = 31;
            best_keep = keep;
            low = keep + 1u;
            high = keep * 2u - 1u;
            if (high > 63u) high = 63;
            if (low > high) break;
            keep = low + (high - low) / 2u;
            stage = 3;
          } else {
            if (keep <= 1u) {
              status = -3;
              goto cleanup;
            }
            keep /= 2u;
          }
        } else if (stage == 3) {
          if (fits) {
            best_keep = keep;
            low = keep + 1u;
          } else high = keep - 1u;
          if (low > high) {
            keep = best_keep;
            stage = 4;
          } else keep = low + (high - low) / 2u;
        } else {
          if (!fits) {
            status = -3;
            goto cleanup;
          }
          break;
        }
      }
    }
    offsets[f] = length;
    sizes[f] = writer.bits / 8u;
    keyframes[f] = (uint8_t)!is_p;
    status = cats_mpeg4__append(&encoded, &length, &capacity, scratch, sizes[f]);
    if (status) goto cleanup;
    total.i_frames += !is_p;
    total.p_frames += is_p != 0;
    total.intra_macroblocks += trial.intra_macroblocks;
    total.inter_macroblocks += trial.inter_macroblocks;
    total.skipped_macroblocks += trial.skipped_macroblocks;
    total.residual_macroblocks += trial.residual_macroblocks;
    total.motion_macroblocks += trial.motion_macroblocks;
    total.nonzero_ac += trial.nonzero_ac;
    total.coefficient_limited_frames += keep < 64u;
    if (q < total.min_quantiser) total.min_quantiser = q;
    if (q > total.max_quantiser) total.max_quantiser = q;
    if (keep < total.min_coefficients) total.min_coefficients = keep;
    if (reconstruction) cats_mpeg4__crop_frame(reconstruction + f * fb,
          current, w, h, c->width, c->height);
    /* Preserve all decoded macroblock pixels, including right/bottom
     * padding. They form the reference edge of modern Visual decoders. */
    {
      uint8_t *t = reference;
      reference = current;
      current = t;
    }
  }
  if (mp4) {
    status = cats_mpeg4__mux_mp4(encoded, length, offsets, sizes, keyframes,
                                 frames, prefix, prefix_bytes, c, &result, &result_bytes);
    if (status) goto cleanup;
  } else {
    result = encoded;
    encoded = NULL;
    result_bytes = length;
  }
  if (rate && !rate->compact && rate->cfg->max_file_bytes &&
      result_bytes > rate->cfg->max_file_bytes) {
    free(result);
    status = -4;
    goto cleanup;
  }
  total.bytes = result_bytes;
  *out = result;
  *out_bytes = result_bytes;
  if (stats) *stats = total;
  status = 0;
cleanup:
  free(mem);
  free(scratch);
  free(cache);
  free(index);
  free(keyframes);
  free(prediction_memory);
  free(encoded);
  return status;
}

/* Keep the original internal observer and public wrappers source-compatible. */
static inline int cats_mpeg4__encode(const uint8_t *src, size_t src_bytes,
                                     size_t frames, const cats_mpeg4_config *c, uint8_t **out, size_t *out_bytes,
                                     cats_mpeg4_stats *stats, int mp4, uint8_t *reconstruction)
{
  return cats_mpeg4__encode_impl(src, src_bytes, frames, c, out, out_bytes,
                                 stats, mp4, reconstruction, NULL);
}

/* v1513 offline native rate planner. All public outputs are atomic on failure.
 * plan=NULL, plan_count=0 uses cfg bounds and weight 1. Otherwise exactly
 * frames entries, each contained in cfg bounds. Trace/recon optional, with
 * exact lengths if supplied. max_file_bytes=0 disables the file cap.
 * -4 means no fitting candidate was found (not proof of global infeasibility).
 * For capped operation retain a locally compact measured baseline; only adopt
 * the second-pass result if it fits and total visible SSE does not increase.
 * Full 64-coefficient candidates only; old encoder retains its pruning path. */
static inline int cats_mpeg4_encode_rate(const uint8_t *src, size_t src_bytes,
    size_t frames, const cats_mpeg4_config *c, const cats_mpeg4_rate_config *cfg,
    const cats_mpeg4_frame_plan *plan, size_t plan_count, unsigned mp4,
    uint8_t **out, size_t *out_bytes, cats_mpeg4_stats *stats,
    cats_mpeg4_rate_stats *rate_stats, cats_mpeg4_frame_result *trace, size_t trace_count,
    uint8_t *reconstruction, size_t reconstruction_bytes)
{
  size_t fb = cats_mpeg4_frame_bytes(c), bn = 0, qn = 0;
  uint8_t *base = NULL, *quality = NULL, *br = NULL, *qr = NULL;
  cats_mpeg4_frame_result *bt = NULL, *qt = NULL;
  cats_mpeg4_stats bs, qs;
  cats_mpeg4__rate_pass b, q;
  cats_mpeg4_rate_stats rs;
  uint64_t weights = 0, reserve = 0;
  int status = -2, use_base = 0;
  if (!src || !out || !out_bytes || !fb || !frames || !cfg || mp4 > 1u ||
      !cfg->min_quantiser || cfg->min_quantiser > cfg->max_quantiser ||
      cfg->max_quantiser > 31u || cfg->max_file_bytes > UINT32_MAX ||
      (plan ? plan_count != frames : plan_count != 0) ||
      (trace ? trace_count != frames : trace_count != 0) ||
      (reconstruction ? reconstruction_bytes != src_bytes : reconstruction_bytes != 0)) return -1;
  if (frames > UINT32_MAX || frames > SIZE_MAX / fb ||
      frames > SIZE_MAX / sizeof(*bt) || frames > SIZE_MAX / 64u ||
      frames > UINT64_MAX / ((uint64_t)fb * 65025u)) return -3;
  if (src_bytes != frames * fb) return -1;
  for (size_t f = 0; f < frames; ++f) {
    if (plan && (plan[f].min_quantiser < cfg->min_quantiser ||
                 plan[f].max_quantiser > cfg->max_quantiser ||
                 plan[f].min_quantiser > plan[f].max_quantiser ||
                 plan[f].force_i > 1u || !plan[f].weight || plan[f].weight > 65535u)) return -1;
    weights += plan ? plan[f].weight : 1u;
  }
  memset(&b, 0, sizeof(b));
  memset(&q, 0, sizeof(q));
  memset(&rs, 0, sizeof(rs));
  qt = (cats_mpeg4_frame_result *)calloc(frames, sizeof(*qt));
  if (reconstruction) qr = (uint8_t *)malloc(src_bytes);
  if (!qt || (reconstruction && !qr)) goto done;
  if (cfg->max_file_bytes) {
    bt = (cats_mpeg4_frame_result *)calloc(frames, sizeof(*bt));
    if (reconstruction) br = (uint8_t *)malloc(src_bytes);
    if (!bt || (reconstruction && !br)) goto done;
    b.cfg = cfg;
    b.plan = plan;
    b.trace = bt;
    b.compact = 1;
    status = cats_mpeg4__encode_impl(src, src_bytes, frames, c, &base, &bn,
                                     &bs, (int)mp4, br, &b);
    if (status) goto done;
    if (bn > cfg->max_file_bytes) {
      status = -4;
      goto done;
    }
    for (size_t f = 0; f < frames; ++f) reserve += bt[f].packet_bytes;
  }
  q.cfg = cfg;
  q.plan = plan;
  q.trace = qt;
  q.baseline = bt;
  q.weights = weights;
  q.reserve = reserve;
  status = cats_mpeg4__encode_impl(src, src_bytes, frames, c, &quality, &qn,
                                   &qs, (int)mp4, qr, &q);
  if (status && (status != -4 || !base)) goto done;
  if (base && (status || q.sse > b.sse)) use_base = 1;
  rs.trials = b.trials + q.trials;
  rs.compact_pass_bytes = bn;
  rs.used_compact_pass = (unsigned)use_base;
  rs.sse = use_base ? b.sse : q.sse;
  rs.bytes = use_base ? bn : qn;
  if (trace) memcpy(trace, use_base ? bt : qt, frames * sizeof(*trace));
  if (reconstruction) memcpy(reconstruction, use_base ? br : qr, src_bytes);
  if (stats) *stats = use_base ? bs : qs;
  if (rate_stats) *rate_stats = rs;
  *out = use_base ? base : quality;
  *out_bytes = rs.bytes;
  if (use_base) base = NULL;
  else quality = NULL;
  status = 0;
done:
  free(base);
  free(quality);
  free(bt);
  free(qt);
  free(br);
  free(qr);
  return status;
}

static inline int cats_mpeg4_encode_stream(const uint8_t *src, size_t src_bytes,
    size_t frames, const cats_mpeg4_config *config, uint8_t **out,
    size_t *out_bytes, cats_mpeg4_stats *stats)
{
  return cats_mpeg4__encode(src, src_bytes, frames, config, out, out_bytes,
                            stats, 0, NULL);
}

static inline int cats_mpeg4_encode_mp4(const uint8_t *src, size_t src_bytes,
                                        size_t frames, const cats_mpeg4_config *config, uint8_t **out,
                                        size_t *out_bytes, cats_mpeg4_stats *stats)
{
  return cats_mpeg4__encode(src, src_bytes, frames, config, out, out_bytes,
                            stats, 1, NULL);
}

/* v1705: native frame-at-a-time MPEG-4 Visual I/P encoder with measured ABR.
 * Fixed Q or exhaustive bounded Q search. All successful calls return owned
 * output; a failed push does not commit references, timing or rate counters.
 * Work buffers are private scratch, not part of the committed state. */
typedef struct {
  unsigned q_min, q_max, target_bps;
  size_t max_packet_bytes; /* full emitted packet, including headers/container */
  unsigned balance_limit_bytes;
} cats_mpeg4_stream_control_v1705;
typedef struct {
  cats_mpeg4_config config;
  cats_mpeg4_stream_control_v1705 control;
  unsigned w, h, num, den, mp4, initialized, finished;
  size_t frame_bytes, padded, mbs, scratch_bytes, prefix_bytes, codec_budget;
  uint8_t prefix[64];
  uint8_t *memory,*scratch,*reference;
  cats_mpeg4__cached_mb *cache;
  int16_t *predmem;
  cats_mpeg4__predictors predictors;
  double basis[64];
  uint64_t frames, total_bytes, phase;
  int64_t balance;
} cats_mpeg4_stream_v1705;
typedef struct {
  uint64_t frame_index, ticks, total_bytes, grant_bytes, budget_bytes, sse;
  int64_t balance_bytes;
  size_t bytes, vop_bytes;
  unsigned q, trials, keyframe, over_budget;
  cats_mpeg4_stats coding;
} cats_mpeg4_stream_packet_v1705;
static inline int cats_mpeg4__stream_control_v1705(const cats_mpeg4_stream_control_v1705 *r)
{
  return r && r->q_min && r->q_min <= r->q_max && r->q_max <= 31u && r->target_bps <= 12000000u;
}
static inline int64_t cats_mpeg4__clip_balance_v1705(int64_t v, const cats_mpeg4_stream_control_v1705 *r)
{
  int64_t lim = r->balance_limit_bytes ? r->balance_limit_bytes : r->target_bps / 8u;
  if (!lim)lim = 1;
  return v > lim ? lim : v < -lim ? -lim : v;
}
static inline void cats_mpeg4_stream_free_v1705(cats_mpeg4_stream_v1705 *s)
{
  if (!s)return;
  free(s->memory);
  free(s->scratch);
  free(s->cache);
  free(s->predmem);
  memset(s, 0, sizeof(*s));
}
/* Init into a fresh or previously freed state; do not copy an initialized state. */
static inline int cats_mpeg4_stream_init_v1705(cats_mpeg4_stream_v1705 *s, const cats_mpeg4_config *c, const cats_mpeg4_stream_control_v1705 *r, unsigned mp4)
{
  cats_mpeg4_stream_v1705 t;
  cats_mpeg4__bw bw;
  unsigned gcd;
  uint64_t budget;
  if (!s || !c || !cats_mpeg4__stream_control_v1705(r) || mp4 > 1u || !cats_mpeg4_frame_bytes(c) || c->quantiser < r->q_min || c->quantiser > r->q_max)return -1;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.control = *r;
  t.mp4 = mp4;
  t.frame_bytes = cats_mpeg4_frame_bytes(c);
  t.w = (c->width + 15u) & ~15u;
  t.h = (c->height + 15u) & ~15u;
  t.mbs = (size_t)t.w / 16u * (t.h / 16u);
  t.padded = (size_t)t.w * t.h * 3u / 2u;
  t.scratch_bytes = t.mbs * 1536u+16384u;
  gcd = cats_mpeg4__gcd(c->fps_num, c->fps_den);
  t.num = c->fps_num / gcd;
  t.den = c->fps_den / gcd;
  budget = UINT64_C(12000000) * t.den / t.num;
  if (budget > UINT64_C(248) * 16384u)budget = UINT64_C(248) * 16384u;
  t.codec_budget = (size_t)(budget / 8u);
  bw.p = t.prefix;
  bw.cap = sizeof(t.prefix);
  bw.bits = 0;
  bw.bad = 0;
  cats_mpeg4__headers(&bw, c->width, c->height, t.num, 6);
  if (bw.bad)return -3;
  t.prefix_bytes = bw.bits / 8u;
  t.memory = (uint8_t*)malloc(t.padded * 4u);
  t.scratch = (uint8_t*)malloc(t.scratch_bytes);
  t.cache = (cats_mpeg4__cached_mb*)malloc(t.mbs * sizeof(*t.cache));
  t.predictors.mb_width = t.w / 16u;
  t.predictors.mb_height = t.h / 16u;
  t.predictors.stride[0] = t.predictors.mb_width * 2u+2u;
  t.predictors.stride[1] = t.predictors.stride[2] = t.predictors.mb_width + 2u;
  t.predictors.count[0] = t.predictors.stride[0] * (t.predictors.mb_height * 2u+2u);
  t.predictors.count[1] = t.predictors.count[2] = t.predictors.stride[1] * (t.predictors.mb_height + 2u);
  t.predmem = (int16_t*)malloc((t.predictors.count[0] + t.predictors.count[1] + t.predictors.count[2] + 2u * t.mbs) * sizeof(int16_t));
  if (!t.memory || !t.scratch || !t.cache || !t.predmem) {
    cats_mpeg4_stream_free_v1705(&t);
    return -2;
  }
  t.reference = t.memory + t.padded;
  memset(t.reference, 0, t.padded);
  t.predictors.dc[0] = t.predmem;
  t.predictors.dc[1] = t.predmem + t.predictors.count[0];
  t.predictors.dc[2] = t.predictors.dc[1] + t.predictors.count[1];
  t.predictors.motion = t.predictors.dc[2] + t.predictors.count[2];
  cats_mpeg4__basis_init(t.basis);
  t.initialized = 1;
  *s = t;
  return 0;
}
static inline int cats_mpeg4_stream_set_control_v1705(cats_mpeg4_stream_v1705 *s, const cats_mpeg4_stream_control_v1705 *r)
{
  if (!s || !s->initialized || s->finished || !cats_mpeg4__stream_control_v1705(r))return -1;
  if (s->control.target_bps != r->target_bps)s->phase = 0;
  s->balance = (!s->control.target_bps || !r->target_bps) ? 0 : cats_mpeg4__clip_balance_v1705(s->balance, r);
  s->control = *r;
  return 0;
}
/* The conventional writer's zero-sample mode emits an initialization segment. */
static inline void cats_mpeg4__fragment_init_v1705(cats_mpeg4__mp4_buf *b, const cats_mpeg4_stream_v1705 *s)
{
  cats_mpeg4__mp4_layout(b, s->prefix, NULL, NULL, NULL, 0, s->prefix, (uint32_t)s->prefix_bytes, &s->config, s->num, s->den, 0, 0, 12000000u, 0, 0);
}
static inline void cats_mpeg4__fragment_v1705(cats_mpeg4__mp4_buf *b, const cats_mpeg4_stream_v1705 *s, const uint8_t *vop, size_t n, unsigned key)
{
  size_t moof, traf, a;
  moof = cats_mpeg4__mp4_box(b, "moof");
  a = cats_mpeg4__mp4_box(b, "mfhd");
  cats_mpeg4__mp4_uint(b, 4, 0);
  cats_mpeg4__mp4_uint(b, 4, s->frames + 1u);
  cats_mpeg4__mp4_end(b, a);
  traf = cats_mpeg4__mp4_box(b, "traf");
  a = cats_mpeg4__mp4_box(b, "tfhd");
  cats_mpeg4__mp4_uint(b, 4, 0x020000);
  cats_mpeg4__mp4_uint(b, 4, 1);
  cats_mpeg4__mp4_end(b, a);
  a = cats_mpeg4__mp4_box(b, "tfdt");
  cats_mpeg4__mp4_uint(b, 4, 0x01000000);
  cats_mpeg4__mp4_uint(b, 8, s->frames * s->den);
  cats_mpeg4__mp4_end(b, a);
  a = cats_mpeg4__mp4_box(b, "trun");
  cats_mpeg4__mp4_uint(b, 4, 0x701);
  cats_mpeg4__mp4_uint(b, 4, 1);
  cats_mpeg4__mp4_uint(b, 4, 108);
  cats_mpeg4__mp4_uint(b, 4, s->den);
  cats_mpeg4__mp4_uint(b, 4, n);
  cats_mpeg4__mp4_uint(b, 4, key ? 0x02000000u : 0x01010000u);
  cats_mpeg4__mp4_end(b, a);
  cats_mpeg4__mp4_end(b, traf);
  cats_mpeg4__mp4_end(b, moof);
  if (b->n - moof != 100u) {
    b->bad = 1;
    return;
  }
  a = cats_mpeg4__mp4_box(b, "mdat");
  cats_mpeg4__mp4_bytes(b, vop, n);
  cats_mpeg4__mp4_end(b, a);
}
/* force_i is optional per-frame random-access request; fixed cadence is retained.
 * target=0 uses config Q clipped to current bounds (no implicit pruning).
 * The codec's existing Simple@L6 AU ceiling applies even in soft ABR mode. */
static inline int cats_mpeg4_stream_push_v1705(cats_mpeg4_stream_v1705 *s, const uint8_t *src, size_t src_bytes, unsigned force_i, uint8_t **out, size_t *out_bytes, uint8_t **reconstructed, cats_mpeg4_stream_packet_v1705 *meta)
{
  cats_mpeg4_stream_packet_v1705 m;
  cats_mpeg4__bw bw;
  cats_mpeg4__mp4_buf box;
  uint8_t *source,*current,*best_rec,*best = NULL,*result = NULL,*rec = NULL;
  size_t overhead = 0, codec_prefix = 0, best_n = 0, emitted = 0;
  unsigned lo, hi, best_q = 0, trials = 0, fit_best = 0, seconds, increment;
  int is_p, rc = -4;
  uint64_t ticks, grant = 0, phase = 0, budget = 0, best_sse = 0;
  if (!s || !s->initialized || s->finished || !src || src_bytes != s->frame_bytes || force_i > 1u || !out || !out_bytes || reconstructed == out || s->frames >= UINT32_MAX)return -1;
  memset(&m, 0, sizeof(m));
  source = s->memory;
  current = source + 2u * s->padded;
  best_rec = current + s->padded;
  is_p = s->frames % s->config.gop != 0u && !force_i;
  ticks = s->frames * s->den;
  seconds = (unsigned)(ticks / s->num - (s->frames ? (s->frames - 1u) * s->den / s->num : 0));
  increment = (unsigned)(ticks % s->num);
  codec_prefix = s->frames ? 0 : s->prefix_bytes;
  if (s->mp4) {
    box.p = NULL;
    box.n = 0;
    box.cap = UINT32_MAX;
    box.bad = 0;
    if (!s->frames)cats_mpeg4__fragment_init_v1705(&box, s);
    if (box.bad)return -3;
    overhead = box.n + 108u;
  } else overhead = codec_prefix;
  if (s->control.target_bps) {
    uint64_t numer = (uint64_t)s->control.target_bps * s->den + s->phase, div = 8ull * s->num;
    int64_t v;
    grant = numer / div;
    phase = numer % div;
    v = (int64_t)grant + s->balance;
    budget = v > 0 ? (uint64_t)v : 0;
  }
  lo = s->control.q_min;
  hi = s->control.q_max;
  if (!s->control.target_bps) {
    unsigned q = s->config.quantiser;
    if (q < lo)q = lo;
    if (q > hi)q = hi;
    lo = hi = q;
  }
  cats_mpeg4__pad_frame(source, src, s->w, s->h, s->config.width, s->config.height);
  cats_mpeg4__cache_frame(s->cache, source, s->reference, s->w, s->h, s->basis, is_p, s->w == 16u ? 0u : s->config.motion_range);
  bw.p = s->scratch;
  bw.cap = s->scratch_bytes;
  bw.bits = 0;
  bw.bad = 0;
  for (unsigned q = lo; q <= hi; q++) {
    cats_mpeg4_stats st;
    size_t n, whole;
    uint64_t sse;
    unsigned fits;
    rc = cats_mpeg4__frame_trial(&bw, &s->predictors, s->cache, source, s->reference, current, s->w, s->h, s->basis, is_p, q, 64, s->num, increment, seconds, &st);
    if (rc)goto fail;
    trials++;
    n = bw.bits / 8u;
    whole = n + overhead;
    if (n + codec_prefix > s->codec_budget || (s->control.max_packet_bytes && whole > s->control.max_packet_bytes))continue;
    sse = cats_mpeg4__visible_sse(source, current, s->w, s->h, s->config.width, s->config.height);
    fits = !s->control.target_bps || whole <= budget;
    if (!best || (fits && !fit_best) || (fits == fit_best && (fits ? (sse < best_sse || (sse == best_sse && n < best_n)) : (n < best_n || (n == best_n && sse < best_sse))))) {
      uint8_t *p = (uint8_t*)realloc(best, n);
      if (!p) {
        rc = -2;
        goto fail;
      }
      best = p;
      memcpy(best, s->scratch, n);
      memcpy(best_rec, current, s->padded);
      best_n = n;
      best_q = q;
      best_sse = sse;
      fit_best = fits;
      m.coding = st;
    }
  }
  if (!best) {
    rc = -4;
    goto fail;
  }
  emitted = best_n + overhead;
  if (emitted > UINT64_MAX - s->total_bytes) {
    rc = -3;
    goto fail;
  }
  result = (uint8_t*)malloc(emitted);
  if (!result) {
    rc = -2;
    goto fail;
  }
  if (s->mp4) {
    box.p = result;
    box.n = 0;
    box.cap = emitted;
    box.bad = 0;
    if (!s->frames)cats_mpeg4__fragment_init_v1705(&box, s);
    cats_mpeg4__fragment_v1705(&box, s, best, best_n, (unsigned)!is_p);
    if (box.bad || box.n != emitted) {
      rc = -3;
      goto fail;
    }
  } else {
    if (codec_prefix)memcpy(result, s->prefix, codec_prefix);
    memcpy(result + codec_prefix, best, best_n);
  }
  if (reconstructed) {
    rec = (uint8_t*)malloc(s->frame_bytes);
    if (!rec) {
      rc = -2;
      goto fail;
    }
    cats_mpeg4__crop_frame(rec, best_rec, s->w, s->h, s->config.width, s->config.height);
  }
  /* Commit only after all allocations and serialization succeeded. */
  memcpy(s->reference, best_rec, s->padded);
  m.frame_index = s->frames;
  m.ticks = ticks;
  s->frames++;
  s->total_bytes += emitted;
  s->phase = phase;
  s->balance = s->control.target_bps ? cats_mpeg4__clip_balance_v1705((int64_t)grant + s->balance - (int64_t)emitted, &s->control) : 0;
  m.total_bytes = s->total_bytes;
  m.grant_bytes = grant;
  m.budget_bytes = budget;
  m.balance_bytes = s->balance;
  m.bytes = emitted;
  m.vop_bytes = best_n;
  m.sse = best_sse;
  m.q = best_q;
  m.trials = trials;
  m.keyframe = (unsigned)!is_p;
  m.over_budget = s->control.target_bps && emitted > budget;
  m.coding.frames = 1;
  m.coding.bytes = best_n;
  m.coding.i_frames = !is_p;
  m.coding.p_frames = !!is_p;
  m.coding.min_quantiser = m.coding.max_quantiser = best_q;
  m.coding.min_coefficients = 64;
  m.coding.profile_level = 6;
  *out = result;
  *out_bytes = emitted;
  if (reconstructed) * reconstructed = rec;
  if (meta) * meta = m;
  free(best);
  return 0;
fail: free(best);
  free(result);
  free(rec);
  return rc;
}
/* Neither elementary Visual nor fragmented MP4 requires a trailer. */
static inline int cats_mpeg4_stream_finish_v1705(cats_mpeg4_stream_v1705 *s)
{
  if (!s || !s->initialized || s->finished || !s->frames)return -1;
  s->finished = 1;
  return 0;
}

/* v1393: H.263 baseline / MPEG-4 Visual short-video-header family.
 * The normal TCOEF table is shared with MPEG-4 inter coding. Intra DC and
 * baseline ESCAPE follow H.263, not MPEG-4 Visual's predictive DC/ESC3.
 * Tight YUV420, five standard picture formats, I/P with bounded integer motion prediction.
 * TR tick duration = 1001/30000 s; tr_step 1..30; no optional annex tools.
 */
typedef struct {
  unsigned width, height, quantiser, tr_step, gop, motion_range;
} cats_h263_config;
typedef struct {
  size_t frames, bytes, i_frames, p_frames, skipped_mbs, nonzero_coefficients, motion_mbs;
} cats_h263_stats;
static inline unsigned cats_h263__format(unsigned w, unsigned h)
{
  static const unsigned ws[5] = {128, 176, 352, 704, 1408}, hs[5] = {96, 144, 288, 576, 1152};
  for (unsigned i = 0; i < 5; i++)if (w == ws[i] && h == hs[i])return i + 1;
  return 0;
}
static inline size_t cats_h263_frame_bytes(const cats_h263_config *c)
{
  if (!c || !cats_h263__format(c->width, c->height) || !c->quantiser || c->quantiser > 31 || !c->tr_step || c->tr_step > 30 || !c->gop || c->gop > 256 || c->motion_range > 14)return 0;
  return (size_t)c->width * c->height * 3 / 2;
}
static inline void cats_h263__rl(cats_mpeg_video__bw *b, unsigned last, unsigned run, int level)
{
  unsigned mag = (unsigned)(level < 0 ? -level : level);
  int idx = cats_mpeg4__rl_find(0, last, run, mag);
  if (idx >= 0) {
    const cats_mpeg4__vlc *v = &cats_mpeg4__rl_code[0][idx];
    cats_mpeg_video__put(b, v->bits, v->code);
    cats_mpeg_video__put(b, 1, level < 0);
  } else {
    cats_mpeg_video__put(b, 7, 3);
    cats_mpeg_video__put(b, 1, last);
    cats_mpeg_video__put(b, 6, run);
    cats_mpeg_video__put(b, 8, (unsigned)level & 255);
  }
}
static inline void cats_h263__mb(cats_mpeg_video__bw *b, int is_p, unsigned cbp, int dx, int dy)
{
  static const uint8_t i_code[4] = {1, 1, 2, 3}, i_bits[4] = {1, 3, 3, 3};
  static const uint8_t p_code[4] = {1, 3, 2, 5}, p_bits[4] = {1, 4, 4, 6};
  static const uint8_t y_code[16] = {3, 5, 4, 9, 3, 7, 2, 11, 2, 3, 5, 10, 4, 8, 6, 3};
  static const uint8_t y_bits[16] = {4, 5, 5, 4, 5, 4, 6, 4, 5, 6, 4, 4, 4, 4, 4, 2};
  unsigned c = cbp & 3, y = cbp >> 2;
  if (is_p) {
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, p_bits[c], p_code[c]);
    y ^= 15;
  } else cats_mpeg_video__put(b, i_bits[c], i_code[c]);
  cats_mpeg_video__put(b, y_bits[y], y_code[y]);
  if (is_p) {
    uint8_t temp[8] = {0};
    cats_mpeg4__bw mb = {temp, sizeof(temp), 0, 0};
    cats_mpeg4__motion(&mb, dx);
    cats_mpeg4__motion(&mb, dy);
    for (size_t i = 0; i < mb.bits; i++)cats_mpeg_video__put(b, 1, (temp[i / 8] >> (7 - i % 8)) & 1u);
  }
}
/* Shared H.263/Sorenson macroblock transform and closed-loop prediction.
 * All planes are padded to macroblocks. Motion search only uses full visible
 * macroblocks; this avoids references to decoder-dependent border samples. */
static inline void cats_h263__macroblocks(cats_mpeg_video__bw *b, const cats_h263_config *c, const uint8_t *src, const uint8_t *ref, uint8_t *cur, int is_p, unsigned visible_w, unsigned visible_h, const double *basis, int16_t *mv, cats_h263_stats *st)
{
  unsigned w = c->width, h = c->height, quant = c->quantiser;
  memset(mv, 0, (size_t)(w / 16) * (h / 16) * 2 * sizeof(*mv));
  if (is_p)st->p_frames++;
  else st->i_frames++;
  for (unsigned my = 0; my < h / 16 && !b->bad; my++)for (unsigned mx = 0; mx < w / 16 && !b->bad; mx++) {
      int16_t q[6][64];
      unsigned cbp = 0;
      int dx = 0, dy = 0, px = 0, py = 0;
      size_t mi = ((size_t)my * (w / 16) + mx) * 2;
      if (is_p && c->motion_range && w > 16 && mx * 16 + 16 <= visible_w && my * 16 + 16 <= visible_h) {
        /* Even integer luma displacement ensures exact integer chroma displacement,
         * avoids out-of-picture references and restricts MVs to the baseline range. */
        unsigned best = cats_mpeg4__motion_sad(src, ref, w, h, mx, my, 0, 0, 0, 2);
        int r = (int)(c->motion_range & ~1u);
        for (int yy = -r; yy <= r; yy += 2)for (int xx = -r; xx <= r; xx += 2) {
            if ((int)mx * 16 + xx < 0 || (int)my * 16 + yy < 0 || (int)mx * 16+xx+16>(int)visible_w || (int)my * 16 + yy + 16 > (int)visible_h)continue;
            unsigned sad = cats_mpeg4__motion_sad(src, ref, w, h, mx, my, xx, yy, 0, 2) + (unsigned)(abs(xx) + abs(yy)) * 2;
            if (sad < best) {
              best = sad;
              dx = xx;
              dy = yy;
            }
          }
      }
      if (is_p)cats_mpeg4__motion_prediction(mv, w / 16, mx, my, &px, &py);
      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3, pw = ch ? w / 2 : w, ph = ch ? h / 2 : h;
        size_t off = ch ? (size_t)w * h + (ch - 1u) * (size_t)pw * ph : 0;
        unsigned bx = ch ? mx * 8 : mx * 16 + (k % 2) * 8, by = ch ? my * 8 : my * 16 + (k / 2) * 8;
        int16_t s[64];
        double coeff[64], rows[64];
        int recon[64];
        for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
            size_t idx = off + (size_t)(by + y) * pw + bx + x;
            size_t ri = off + (size_t)((int)(by + y) + dy / (ch ? 2 : 1)) * pw + (size_t)((int)(bx + x) + dx / (ch ? 2 : 1));
            s[y * 8 + x] = (int16_t)((int)src[idx] - (is_p ? ref[ri] : 0));
          }
        cats_mpeg4__fdct(s, basis, coeff);
        for (unsigned z = 0; z < 64; z++) {
          int v;
          if (!is_p && !z) {
            v = (int)floor(coeff[0] / 8 + 0.5);
            if (v < 1)v = 1;
            if (v > 254)v = 254;
          } else {
            v = cats_mpeg4__quant_level(coeff[cats_mpeg4__scan[z]], quant, 0, 0);
            if (v < -127)v = -127;
            if (v > 127)v = 127;
            if (v)cbp |= 1u << (5 - k);
          }
          q[k][z] = (int16_t)v;
          recon[cats_mpeg4__scan[z]] = !is_p && !z ? v * 8 : cats_mpeg4__dequant_level(v, quant, 0, 0);
        }
        /* Closed-loop inverse DCT; finite precision may drift between decoders. */
        for (unsigned v = 0; v < 8; v++)for (unsigned x = 0; x < 8; x++) {
            double t = 0;
            for (unsigned u = 0; u < 8; u++)t += recon[v * 8 + u] * basis[u * 8 + x];
            rows[v * 8 + x] = t;
          }
        for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
            double t = 0;
            size_t idx = off + (size_t)(by + y) * pw + bx + x;
            for (unsigned v = 0; v < 8; v++)t += rows[v * 8 + x] * basis[v * 8 + y];
            size_t ri = off + (size_t)((int)(by + y) + dy / (ch ? 2 : 1)) * pw + (size_t)((int)(bx + x) + dx / (ch ? 2 : 1));
            int val = (int)floor(t + 0.5) + (is_p ? ref[ri] : 0);
            cur[idx] = (uint8_t)(val < 0 ? 0 : val > 255 ? 255 : val);
          }
      }
      if (is_p && !cbp && !dx && !dy) {
        cats_mpeg_video__put(b, 1, 1);
        st->skipped_mbs++;
        continue;
      }
      cats_h263__mb(b, is_p, cbp, 2 * dx - px, 2 * dy - py);
      mv[mi] = (int16_t)(2 * dx);
      mv[mi + 1] = (int16_t)(2 * dy);
      if (dx || dy)st->motion_mbs++;
      for (unsigned k = 0; k < 6; k++) {
        if (!is_p)cats_mpeg_video__put(b, 8, q[k][0] == 128 ? 255 : (unsigned)q[k][0]);
        int last = 63, prev = is_p ? -1 : 0;
        while (last > prev && !q[k][last])last--;
        for (int i = prev + 1; i <= last; i++)if (q[k][i]) {
            cats_h263__rl(b, (unsigned)(i == last), (unsigned)(i - prev - 1), q[k][i]);
            prev = i;
            st->nonzero_coefficients++;
          }
      }
    }
  if (b->bits % 8)cats_mpeg_video__put(b, 8 - (unsigned)(b->bits % 8), 0);
}
static inline void cats_h263__picture(cats_mpeg_video__bw *b, const cats_h263_config *c, const uint8_t *src, const uint8_t *ref, uint8_t *cur, size_t f, const double *basis, int16_t *mv, cats_h263_stats *st)
{
  unsigned w = c->width, h = c->height, quant = c->quantiser;
  int is_p = f % c->gop != 0;
  if (b->bits % 8)cats_mpeg_video__put(b, 8 - (unsigned)(b->bits % 8), 0);
  cats_mpeg_video__put(b, 22, 32);
  cats_mpeg_video__put(b, 8, (unsigned)(f % 256)*c->tr_step & 255);
  cats_mpeg_video__put(b, 1, 1);
  cats_mpeg_video__put(b, 4, 0);
  cats_mpeg_video__put(b, 3, cats_h263__format(w, h));
  cats_mpeg_video__put(b, 1, is_p);
  cats_mpeg_video__put(b, 4, 0);
  cats_mpeg_video__put(b, 5, quant);
  cats_mpeg_video__put(b, 1, 0);
  cats_mpeg_video__put(b, 1, 0);
  cats_h263__macroblocks(b, c, src, ref, cur, is_p, w, h, basis, mv, st);
}
static inline int cats_h263_encode(const uint8_t *src, size_t src_bytes, size_t frames, const cats_h263_config *c, uint8_t **out, size_t *out_bytes, cats_h263_stats *stats)
{
  size_t fb = cats_h263_frame_bytes(c);
  uint8_t *ref = NULL,*cur = NULL;
  cats_mpeg_video__bw b = {NULL, 0, 0, 0};
  cats_h263_stats st = {0, 0, 0, 0, 0, 0, 0};
  double basis[64];
  int16_t *mv = NULL;
  if (!src || !out || !out_bytes || !fb || !frames || frames > SIZE_MAX / fb || src_bytes != frames * fb)return -1;
  ref = (uint8_t*)malloc(fb);
  cur = (uint8_t*)malloc(fb);
  mv = (int16_t*)malloc((size_t)(c->width / 16) * (c->height / 16) * 2 * sizeof(*mv));
  if (!ref || !cur || !mv) {
    free(ref);
    free(cur);
    free(mv);
    return -2;
  }
  cats_mpeg4__basis_init(basis);
  for (size_t i = 0; i < frames && !b.bad; i++) {
    uint8_t *tmp;
    cats_h263__picture(&b, c, src + i * fb, ref, cur, i, basis, mv, &st);
    tmp = ref;
    ref = cur;
    cur = tmp;
  }
  free(ref);
  free(cur);
  free(mv);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.frames = frames;
  st.bytes = b.bits / 8;
  *out = b.p;
  *out_bytes = st.bytes;
  if (stats) * stats = st;
  return 0;
}

/* v1396: Sorenson Spark / FLV1, shared baseline H.263 coefficient/motion
 * engine, FLV video-only mux. Version 0 picture syntax, 8-bit escape levels.
 * Original code, MPL-2.0. No external codec or container library. */
typedef struct {
  unsigned width, height, quantiser, fps_num, fps_den, gop, motion_range;
} cats_flv1_config;
typedef cats_h263_stats cats_flv1_stats;
static inline size_t cats_flv1_frame_bytes(const cats_flv1_config *c)
{
  if (!c || !c->width || !c->height || c->width > 4096 || c->height > 4096 || !c->quantiser || c->quantiser > 31 ||
      !c->fps_num || !c->fps_den || c->fps_num > 1000000 || c->fps_den > 1000000 ||
      (uint64_t)c->fps_num > 60ull * c->fps_den || !c->gop || c->gop > 256 || c->motion_range > 14)return 0;
  return (size_t)c->width * c->height + 2 * (size_t)((c->width + 1) / 2) * ((c->height + 1) / 2);
}
static inline void cats_flv1__pad(uint8_t *dst, const uint8_t *src, unsigned w, unsigned h, unsigned pw, unsigned ph)
{
  for (unsigned ch = 0; ch < 3; ch++) {
    unsigned sw = ch ? (w + 1) / 2 : w, sh = ch ? (h + 1) / 2 : h, dw = ch ? pw / 2 : pw, dh = ch ? ph / 2 : ph;
    for (unsigned y = 0; y < dh; y++) {
      const uint8_t *line = src + (size_t)(y < sh ? y : sh - 1) * sw;
      uint8_t *out = dst + (size_t)y * dw;
      memcpy(out, line, sw);
      memset(out + sw, line[sw - 1], dw - sw);
    }
    src += (size_t)sw * sh;
    dst += (size_t)dw * dh;
  }
}
static inline void cats_flv1__header(cats_mpeg_video__bw *b, const cats_flv1_config *c, unsigned tr, int is_p)
{
  unsigned w = c->width, h = c->height, fmt = w <= 255 && h <= 255 ? 0 : 1;
  /* Explicit dimensions are valid for standard sizes as well. */
  cats_mpeg_video__put(b, 17, 1);
  cats_mpeg_video__put(b, 5, 0);
  cats_mpeg_video__put(b, 8, tr & 255);
  cats_mpeg_video__put(b, 3, fmt);
  cats_mpeg_video__put(b, fmt ? 16 : 8, w);
  cats_mpeg_video__put(b, fmt ? 16 : 8, h);
  cats_mpeg_video__put(b, 2, is_p ? 1 : 0);
  cats_mpeg_video__put(b, 1, 0); /* no deblocking */
  cats_mpeg_video__put(b, 5, c->quantiser);
  cats_mpeg_video__put(b, 1, 0); /* no extra info */
}
static inline void cats_flv1__tag(cats_mpeg_video__bw *file, const cats_mpeg_video__bw *pic, uint32_t ms, int is_p)
{
  unsigned n = (unsigned)(pic->bits / 8) +1;
  cats_mpeg_video__put(file, 8, 9);
  cats_mpeg_video__put(file, 24, n);
  cats_mpeg_video__put(file, 24, ms & 0xffffff);
  cats_mpeg_video__put(file, 8, ms >> 24);
  cats_mpeg_video__put(file, 24, 0);
  cats_mpeg_video__put(file, 8, is_p ? 0x22 : 0x12);
  for (size_t i = 0; i < pic->bits / 8 && !file->bad; i++)cats_mpeg_video__put(file, 8, pic->p[i]);
  cats_mpeg_video__put(file, 32, n + 11);
}
static inline int cats_flv1__encode(const uint8_t *src, size_t src_bytes, size_t frames, const cats_flv1_config *c, int mux, uint8_t **out, size_t *out_bytes, cats_flv1_stats *stats)
{
  size_t fb = cats_flv1_frame_bytes(c), padbytes;
  unsigned pw, ph;
  double basis[64];
  cats_mpeg_video__bw file = {NULL, 0, 0, 0}, pic = {NULL, 0, 0, 0};
  cats_flv1_stats st = {0, 0, 0, 0, 0, 0, 0};
  uint8_t *pad = NULL,*ref = NULL,*cur = NULL;
  int16_t *mv = NULL;
  int rc = -2;
  cats_h263_config hcfg;
  /* Cap frame count before time multiplication; 32-bit millisecond timestamps. */
  if (!src || !out || !out_bytes || !fb || !frames || frames > UINT32_MAX || frames > SIZE_MAX / fb || src_bytes != frames * fb || (!mux && frames != 1))return -1;
  if ((uint64_t)(frames - 1) > ((uint64_t)UINT32_MAX * c->fps_num) / (1000ull * c->fps_den))return -1;
  pw = (c->width + 15) & ~15u;
  ph = (c->height + 15) & ~15u;
  padbytes = (size_t)pw * ph * 3 / 2;
  hcfg.width = pw;
  hcfg.height = ph;
  hcfg.quantiser = c->quantiser;
  hcfg.tr_step = 1;
  hcfg.gop = c->gop;
  hcfg.motion_range = c->motion_range;
  pad = (uint8_t*)malloc(padbytes);
  ref = (uint8_t*)malloc(padbytes);
  cur = (uint8_t*)malloc(padbytes);
  mv = (int16_t*)malloc((size_t)(pw / 16) * (ph / 16) * 2 * sizeof(*mv));
  if (!pad || !ref || !cur || !mv)goto done;
  cats_mpeg4__basis_init(basis);
  if (mux) {
    cats_mpeg_video__put(&file, 24, 0x464c56);
    cats_mpeg_video__put(&file, 8, 1);
    cats_mpeg_video__put(&file, 8, 1);
    cats_mpeg_video__put(&file, 32, 9);
    cats_mpeg_video__put(&file, 32, 0);
  }
  for (size_t i = 0; i < frames && !file.bad; i++) {
    uint64_t t = (uint64_t)i * c->fps_den;
    unsigned tr = (unsigned)((t * 30 / c->fps_num) & 255);
    int is_p = i % c->gop != 0;
    uint8_t *swap;
    pic.bits = 0;
    cats_flv1__pad(pad, src + i * fb, c->width, c->height, pw, ph);
    cats_flv1__header(&pic, c, tr, is_p);
    cats_h263__macroblocks(&pic, &hcfg, pad, ref, cur, is_p, c->width, c->height, basis, mv, &st);
    if (pic.bad)goto done;
    if (pic.bits / 8 >= 0xffffff) {
      rc = -3;
      goto done;
    }
    if (mux)cats_flv1__tag(&file, &pic, (uint32_t)(t * 1000 / c->fps_num), is_p);
    else {
      file = pic;
      pic.p = NULL;
      pic.bits = pic.cap = 0;
    }
    swap = ref;
    ref = cur;
    cur = swap;
  }
  if (file.bad)goto done;
  st.frames = frames;
  st.bytes = file.bits / 8;
  *out = file.p;
  *out_bytes = st.bytes;
  file.p = NULL;
  if (stats) * stats = st;
  rc = 0;
done: free(file.p);
  free(pic.p);
  free(pad);
  free(ref);
  free(cur);
  free(mv);
  return rc;
}
/* Single raw key picture (packet boundaries belong to caller) or FLV stream. */
static inline int cats_flv1_encode_frame(const uint8_t *src, size_t src_bytes, const cats_flv1_config *c, uint8_t **out, size_t *out_bytes, cats_flv1_stats *stats)
{
  return cats_flv1__encode(src, src_bytes, 1, c, 0, out, out_bytes, stats);
}
static inline int cats_flv1_encode_flv(const uint8_t *src, size_t src_bytes, size_t frames, const cats_flv1_config *c, uint8_t **out, size_t *out_bytes, cats_flv1_stats *stats)
{
  return cats_flv1__encode(src, src_bytes, frames, c, 1, out, out_bytes, stats);
}

/* v1397: Microsoft MPEG-4 v3 and WMV1 (Windows Media Video 7).
 * Original encoder and AVI/ASF writers, MPL-2.0. VLC assignments are format data,
 * cross-checked against FFmpeg 7.1.5's tables and published Doxygen.
 * Not WMV3 / SMPTE VC-1. */
typedef struct {
  unsigned width, height, quantiser, fps_num, fps_den, gop, version, motion_range;
} cats_msvid_config;
typedef struct {
  size_t frames, i_frames, p_frames, skipped_mbs, residual_mbs, nonzero_coefficients, bytes, motion_mbs;
} cats_msvid_stats;
typedef struct {
  uint32_t code;
  unsigned bits;
} cats_msvid__vlc;
static const cats_msvid__vlc cats_msvid__dc_y[120] = {
  {1, 1}, {1, 2}, {1, 4}, {1, 5}, {5, 5}, {7, 5}, {8, 6}, {12, 6},
  {0, 7}, {2, 7}, {18, 7}, {26, 7}, {3, 8}, {7, 8}, {39, 8}, {55, 8},
  {5, 9}, {76, 9}, {108, 9}, {109, 9}, {8, 10}, {25, 10}, {155, 10}, {27, 10},
  {154, 10}, {19, 11}, {52, 11}, {53, 11}, {97, 12}, {72, 13}, {196, 13}, {74, 13},
  {198, 13}, {199, 13}, {146, 14}, {395, 14}, {147, 14}, {387, 14}, {386, 14}, {150, 14},
  {151, 14}, {384, 14}, {788, 15}, {789, 15}, {1541, 16}, {1540, 16}, {1542, 16}, {3086, 17},
  {197581, 23}, {197577, 23}, {197576, 23}, {197578, 23}, {197579, 23}, {197580, 23}, {197582, 23}, {197583, 23},
  {197584, 23}, {197585, 23}, {197586, 23}, {197587, 23}, {197588, 23}, {197589, 23}, {197590, 23}, {197591, 23},
  {197592, 23}, {197593, 23}, {197594, 23}, {197595, 23}, {197596, 23}, {197597, 23}, {197598, 23}, {197599, 23},
  {197600, 23}, {197601, 23}, {197602, 23}, {197603, 23}, {197604, 23}, {197605, 23}, {197606, 23}, {197607, 23},
  {197608, 23}, {197609, 23}, {197610, 23}, {197611, 23}, {197612, 23}, {197613, 23}, {197614, 23}, {197615, 23},
  {197616, 23}, {197617, 23}, {197618, 23}, {197619, 23}, {197620, 23}, {197621, 23}, {197622, 23}, {197623, 23},
  {197624, 23}, {197625, 23}, {197626, 23}, {197627, 23}, {197628, 23}, {197629, 23}, {197630, 23}, {197631, 23},
  {395136, 24}, {395137, 24}, {395138, 24}, {395139, 24}, {395140, 24}, {395141, 24}, {395142, 24}, {395143, 24},
  {395144, 24}, {395145, 24}, {395146, 24}, {395147, 24}, {395148, 24}, {395149, 24}, {395150, 24}, {395151, 24},
};
static const cats_msvid__vlc cats_msvid__dc_c[120] = {
  {0, 2}, {1, 2}, {5, 3}, {9, 4}, {13, 4}, {17, 5}, {29, 5}, {31, 5},
  {33, 6}, {49, 6}, {56, 6}, {51, 6}, {57, 6}, {61, 6}, {97, 7}, {121, 7},
  {128, 8}, {200, 8}, {202, 8}, {240, 8}, {129, 8}, {192, 8}, {201, 8}, {263, 9},
  {262, 9}, {406, 9}, {387, 9}, {483, 9}, {482, 9}, {522, 10}, {523, 10}, {1545, 11},
  {1042, 11}, {1043, 11}, {1547, 11}, {1041, 11}, {1546, 11}, {1631, 11}, {1040, 11}, {1629, 11},
  {1630, 11}, {3256, 12}, {3088, 12}, {3257, 12}, {6179, 13}, {12357, 14}, {24713, 15}, {49424, 16},
  {3163208, 22}, {3163209, 22}, {3163210, 22}, {3163211, 22}, {3163212, 22}, {3163213, 22}, {3163214, 22}, {3163215, 22},
  {3163216, 22}, {3163217, 22}, {3163218, 22}, {3163219, 22}, {3163220, 22}, {3163221, 22}, {3163222, 22}, {3163223, 22},
  {3163224, 22}, {3163225, 22}, {3163226, 22}, {3163227, 22}, {3163228, 22}, {3163229, 22}, {3163230, 22}, {3163231, 22},
  {3163232, 22}, {3163233, 22}, {3163234, 22}, {3163235, 22}, {3163236, 22}, {3163237, 22}, {3163238, 22}, {3163239, 22},
  {3163240, 22}, {3163241, 22}, {3163242, 22}, {3163243, 22}, {3163244, 22}, {3163245, 22}, {3163246, 22}, {3163247, 22},
  {3163248, 22}, {3163249, 22}, {3163250, 22}, {3163251, 22}, {3163252, 22}, {3163253, 22}, {3163254, 22}, {3163255, 22},
  {3163256, 22}, {3163257, 22}, {3163258, 22}, {3163259, 22}, {3163260, 22}, {3163261, 22}, {3163262, 22}, {3163263, 22},
  {6326400, 23}, {6326401, 23}, {6326402, 23}, {6326403, 23}, {6326404, 23}, {6326405, 23}, {6326406, 23}, {6326407, 23},
  {6326408, 23}, {6326409, 23}, {6326410, 23}, {6326411, 23}, {6326412, 23}, {6326413, 23}, {6326414, 23}, {6326415, 23},
};
static const cats_msvid__vlc cats_msvid__mb_i[64] = {
  {1, 1}, {23, 6}, {9, 5}, {5, 5}, {6, 5}, {71, 9}, {32, 7}, {16, 7},
  {2, 5}, {124, 9}, {58, 7}, {29, 7}, {2, 6}, {236, 9}, {119, 8}, {0, 8},
  {3, 5}, {183, 9}, {44, 7}, {19, 7}, {1, 6}, {360, 10}, {70, 8}, {63, 8},
  {30, 6}, {1810, 13}, {181, 9}, {66, 8}, {34, 7}, {453, 11}, {286, 10}, {135, 9},
  {6, 4}, {3, 9}, {30, 7}, {28, 6}, {18, 7}, {904, 12}, {68, 9}, {112, 9},
  {31, 6}, {574, 11}, {57, 8}, {142, 9}, {1, 7}, {454, 11}, {182, 9}, {69, 9},
  {20, 6}, {575, 11}, {125, 9}, {24, 9}, {7, 7}, {455, 11}, {134, 9}, {25, 9},
  {21, 6}, {475, 10}, {2, 9}, {70, 9}, {13, 8}, {1811, 13}, {474, 10}, {361, 10},
};
static const cats_msvid__vlc cats_msvid__mb_p[128] = {
  {64, 7}, {5065, 13}, {2557, 12}, {508, 15}, {2556, 12}, {2691, 18}, {77108, 17}, {33724, 16},
  {2106, 12}, {2040, 17}, {1021, 16}, {1023, 16}, {121, 13}, {2690, 18}, {38557, 16}, {676, 16},
  {2424, 12}, {1347, 17}, {16863, 15}, {2041, 17}, {4851, 13}, {154219, 18}, {155385, 18}, {1018, 16},
  {8430, 14}, {616875, 20}, {38556, 16}, {155384, 18}, {4818, 13}, {2693, 18}, {38558, 16}, {19400, 15},
  {61, 12}, {77695, 17}, {674, 16}, {38559, 16}, {9710, 14}, {1233749, 21}, {77693, 17}, {77694, 17},
  {2533, 12}, {2689, 18}, {308436, 19}, {33725, 16}, {120, 13}, {38555, 16}, {1022, 16}, {677, 16},
  {126, 13}, {2688, 18}, {675, 16}, {1019, 16}, {4214, 13}, {2692, 18}, {339, 15}, {19401, 15},
  {85, 13}, {1233748, 21}, {19422, 15}, {9701, 14}, {603, 10}, {19276, 15}, {2411, 12}, {2410, 12},
  {1, 2}, {0, 7}, {38, 6}, {299, 9}, {7, 3}, {527, 10}, {4, 9}, {40, 12},
  {6, 3}, {522, 10}, {296, 9}, {43, 12}, {17, 5}, {27, 11}, {314, 9}, {1279, 11},
  {3, 4}, {631, 10}, {262, 9}, {2105, 12}, {11, 4}, {635, 10}, {300, 9}, {1215, 11},
  {9, 6}, {53, 12}, {638, 10}, {5064, 13}, {1, 6}, {1194, 11}, {520, 10}, {41, 12},
  {1, 4}, {596, 10}, {302, 9}, {2104, 12}, {36, 6}, {1267, 11}, {630, 10}, {4854, 13},
  {1, 5}, {634, 10}, {318, 9}, {62, 12}, {8, 6}, {1043, 11}, {12, 10}, {1214, 11},
  {20, 5}, {1042, 11}, {595, 10}, {2426, 12}, {33, 6}, {1195, 11}, {523, 10}, {52, 12},
  {21, 5}, {632, 10}, {594, 10}, {2408, 12}, {5, 5}, {11, 10}, {156, 8}, {14, 10},
};
static const uint8_t cats_msvid__scan_i[64] = {0, 8, 1, 2, 9, 16, 24, 17, 10, 3, 4, 11, 18, 25, 32, 40, 33, 48, 26, 19, 12, 5, 6, 13, 20, 27, 34, 41, 56, 49, 57, 42, 35, 28, 21, 14, 7, 15, 22, 29, 36, 43, 50, 58, 51, 59, 44, 37, 30, 23, 31, 38, 45, 52, 60, 53, 61, 46, 39, 47, 54, 62, 55, 63};
static const uint8_t cats_msvid__scan_p[64] = {0, 8, 1, 2, 9, 16, 24, 17, 10, 3, 4, 11, 18, 25, 32, 40, 48, 56, 41, 33, 26, 19, 12, 5, 6, 13, 20, 27, 34, 49, 57, 58, 50, 42, 35, 28, 21, 14, 7, 15, 22, 29, 36, 43, 51, 59, 60, 52, 44, 37, 30, 23, 31, 38, 45, 53, 61, 62, 54, 46, 39, 47, 55, 63};
/* WMV2 inter-only symbols (CBP table index 0). */
static const cats_msvid__vlc cats_msvid__wmv2_p[64] = {
  {0x1, 3}, {0x10, 8}, {0x2f, 6}, {0x4c, 10}, {0xd, 4}, {0x0, 10}, {0x6, 9}, {0x134, 12},
  {0xc, 4}, {0x7, 10}, {0x7, 9}, {0x6e1, 12}, {0xe, 5}, {0xda, 9}, {0x22, 9}, {0x364, 11},
  {0xf, 4}, {0x6, 10}, {0xf, 9}, {0x135, 12}, {0x14, 5}, {0xdd, 9}, {0x4, 9}, {0x15, 11},
  {0x1a, 6}, {0x1b3, 10}, {0x5, 10}, {0x6e3, 12}, {0xc, 5}, {0xb9, 8}, {0x4, 8}, {0xdb, 9},
  {0xe, 4}, {0xb, 10}, {0x23, 9}, {0x6cb, 12}, {0x5, 6}, {0x1b1, 10}, {0x1, 10}, {0x6e0, 12},
  {0x11, 5}, {0xdf, 9}, {0xe, 9}, {0x373, 11}, {0x3, 5}, {0xb8, 8}, {0x6, 8}, {0x175, 9},
  {0x15, 5}, {0x174, 9}, {0x27, 9}, {0x372, 11}, {0x10, 5}, {0xbb, 8}, {0x5, 8}, {0xde, 9},
  {0xf, 5}, {0x1, 9}, {0x12, 8}, {0x4, 10}, {0x2, 3}, {0x16, 5}, {0x9, 4}, {0x1, 5}
};
static inline size_t cats_msvid_frame_bytes(const cats_msvid_config *c)
{
  if (!c || c->width < 2 || c->height < 2||c->width>4096||c->height>4096||(c->width&1)||(c->height&1)||!c->quantiser||c->quantiser>31||!c->fps_num||!c->fps_den||c->fps_num>1000000||c->fps_den>1000000||(uint64_t)c->fps_num>120ull * c->fps_den||!c->gop||c->gop>10000||c->motion_range>14||(c->version!=3&&c->version != 7 && c->version != 8))return 0;
  return (size_t)c->width * c->height * 3 / 2;
}
/* Legacy picture rate is a 5-bit integer hint; containers carry real timing. */
static inline unsigned cats_msvid__nominal_fps(const cats_msvid_config *c)
{
  unsigned fps = c->fps_num / c->fps_den;
  return fps > 31 ? 31 : fps ? fps : 1;
}
static inline unsigned cats_msvid__dc_scale(unsigned q, int chroma, unsigned version)
{
  if (version == 3)return cats_mpeg4__dc_scale(q, chroma);
  return chroma ? (q <= 4 ? 8 : 6 + (q + 1) / 2) : (q <= 5 ? 8 : 6 + q / 2);
}
static inline void cats_msvid__dc(cats_mpeg4__bw *b, int diff, int chroma)
{
  unsigned m = (unsigned)abs(diff), i = m < 119 ? m : 119;
  const cats_msvid__vlc *t = chroma ? cats_msvid__dc_c : cats_msvid__dc_y;
  if (m > 255) {
    b->bad = 1;
    return;
  }
  cats_mpeg4__put(b, t[i].bits, t[i].code);
  if (i == 119)cats_mpeg4__put(b, 8, m);
  if (m)cats_mpeg4__put(b, 1, diff < 0);
}
static inline void cats_msvid__ac(cats_mpeg4__bw *b, const int16_t *q, int intra, int chroma, unsigned version, unsigned qp, int *escaped)
{
  int last = 63, prev = intra ? 0 : -1;
  unsigned table = (unsigned)(intra && !chroma);
  while (last > prev && !q[last])--last;
  for (int j = prev + 1; j <= last; j++)if (q[j]) {
      unsigned m = (unsigned)abs(q[j]), run = (unsigned)(j - prev - 1), final = (unsigned)(j == last);
      int idx = cats_mpeg4__rl_find(table, final, run, m);
      if (idx >= 0) {
        cats_mpeg4__vlc v = cats_mpeg4__rl_code[table][idx];
        cats_mpeg4__put(b, v.bits, v.code);
        cats_mpeg4__put(b, 1, q[j] < 0);
      } else {
        cats_mpeg4__put(b, 7, 3);
        cats_mpeg4__put(b, 2, 0);
        cats_mpeg4__put(b, 1, final);
        if (version >= 7) {
          if (!*escaped) {
            if (qp < 8) {
              cats_mpeg4__put(b, 3, 0);
              cats_mpeg4__put(b, 1, 1);
            } else cats_mpeg4__put(b, 6, 0);
            cats_mpeg4__put(b, 2, 3);
            *escaped = 1;
          }
          cats_mpeg4__put(b, 6, run);
          cats_mpeg4__put(b, 1, q[j] < 0);
          cats_mpeg4__put(b, qp < 8 ? 9 : 8, m);
        } else {
          cats_mpeg4__put(b, 6, run);
          cats_mpeg4__put(b, 8, (unsigned)q[j] & 255);
        }
      }
      prev = j;
    }
}
static inline void cats_msvid__quantize(const double *co, int16_t *q, const uint8_t *scan, unsigned qp, unsigned dc, int intra, unsigned version)
{
  for (unsigned j = 0; j < 64; j++) {
    int v = intra && !j ? (int)floor(co[0] / dc + 0.5) : cats_mpeg4__quant_level(co[scan[j]], qp, 0, 0);
    int limit = intra && !j ? 255 : version == 3 ? 127 : qp < 8 ? 511 : 255;
    if (v > limit)v = limit;
    if (v < -limit)v = -limit;
    q[j] = (int16_t)v;
  }
}
static inline void cats_msvid__recon(const int16_t *q, const uint8_t *scan, unsigned qp, unsigned dc, int intra, const double *basis, uint8_t *dst, const uint8_t *ref, unsigned stride)
{
  double co[64], tmp[64];
  for (unsigned j = 0; j < 64; j++)co[scan[j]] = intra && !j ? q[j] * (int)dc : cats_mpeg4__dequant_level(q[j], qp, 0, 0);
  for (unsigned v = 0; v < 8; v++)for (unsigned x = 0; x < 8; x++) {
      double z = 0;
      for (unsigned u = 0; u < 8; u++)z += co[v * 8 + u] * basis[u * 8 + x];
      tmp[v * 8 + x] = z;
    }
  for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
      double z = 0;
      for (unsigned v = 0; v < 8; v++)z += tmp[v * 8 + x] * basis[v * 8 + y];
      int value = (int)floor(z + 0.5) + (intra ? 0 : ref[(size_t)y * stride + x]);
      dst[(size_t)y * stride + x] = (uint8_t)(value < 0 ? 0 : value > 255 ? 255 : value);
    }
}
static inline int cats_msvid__picture(const uint8_t *src, const uint8_t *ref, uint8_t *rec, unsigned w, unsigned h, const cats_msvid_config *c, int intra, cats_mpeg4__bw *bw, cats_msvid_stats *st)
{
  unsigned mw = w / 16, mh = h / 16, lstride = 2 * mw + 1, cstride = mw + 1, qp = c->quantiser;
  size_t ln = (size_t)lstride * (2 * mh + 1), cn = (size_t)cstride * (mh + 1);
  uint8_t *coded = NULL;
  int16_t *dc = NULL,*mv = NULL;
  double basis[64];
  int escaped = 0;
  if (!intra) {
    mv = (int16_t*)calloc((size_t)mw * mh * 2, sizeof(*mv));
    if (!mv)return -1;
  }
  if (intra) {
    coded = (uint8_t*)calloc(ln, 1);
    dc = (int16_t*)malloc((ln + 2 * cn) * sizeof(*dc));
    if (!coded || !dc) {
      free(coded);
      free(dc);
      return -1;
    }
    for (size_t i = 0; i < ln + 2 * cn; i++)dc[i] = 1024;
  }
  cats_mpeg4__basis_init(basis);
  size_t skip_pos = 0;
  if (c->version == 8) {
    cats_mpeg4__put(bw, 1, intra ? 0 : 1);
    if (intra)cats_mpeg4__put(bw, 7, 0);
    cats_mpeg4__put(bw, 5, qp);
    if (intra) {
      cats_mpeg4__put(bw, 2, 3);
      cats_mpeg4__put(bw, 2, 3);
      cats_mpeg4__put(bw, 1, 0);
    } else {
      /* Skip map followed by the table selector; choose the first CBP table
       * for all three quantiser ranges. Optional sequence tools are off. */
      cats_mpeg4__put(bw, 2, 1);
      skip_pos = bw->bits;
      for (size_t i = 0; i < (size_t)mw * mh; i++)cats_mpeg4__put(bw, 1, 0);
      unsigned idx = qp <= 10 ? 0 : qp <= 20 ? 1 : 2;
      cats_mpeg4__put(bw, idx ? 2 : 1, idx ? idx + 1 : 0);
      cats_mpeg4__put(bw, 2, 3);
      cats_mpeg4__put(bw, 1, 0);
      cats_mpeg4__put(bw, 1, 0);
    }
  } else {
    cats_mpeg4__put(bw, 2, intra ? 0 : 1);
    cats_mpeg4__put(bw, 5, qp);
    if (intra) {
      cats_mpeg4__put(bw, 5, 0x17);
      if (c->version == 7) {
        cats_mpeg4__put(bw, 5, cats_msvid__nominal_fps(c));
        cats_mpeg4__put(bw, 11, 1024);
        cats_mpeg4__put(bw, 1, 0);
        cats_mpeg4__put(bw, 1, 0);
      }
      cats_mpeg4__put(bw, 2, 3);
      cats_mpeg4__put(bw, 2, 3);
      cats_mpeg4__put(bw, 1, 0);
    } else {
      cats_mpeg4__put(bw, 1, 1);
      if (c->version == 7)cats_mpeg4__put(bw, 1, 0);
      cats_mpeg4__put(bw, 2, 3);
      cats_mpeg4__put(bw, 1, 0);
      cats_mpeg4__put(bw, 1, 0);
    }
  }
  const uint8_t *scan = c->version == 3 ? cats_mpeg4__scan : (intra ? cats_msvid__scan_i : cats_msvid__scan_p);
  for (unsigned my = 0; my < mh && !bw->bad; my++)for (unsigned mx = 0; mx < mw && !bw->bad; mx++) {
      double coeff[6 * 64];
      int16_t q[6][64];
      unsigned cbp = 0, wire = 0;
      int dx = 0, dy = 0, px = 0, py = 0;
      size_t mi = ((size_t)my * mw + mx) * 2;
      if (!intra) {
        cats_mpeg4__motion_prediction(mv, mw, mx, my, &px, &py);
        if (c->motion_range && mw > 1 && mx * 16 + 16 <= c->width && my * 16 + 16 <= c->height) {
          int r = (int)(c->motion_range & ~1u);
          unsigned best = cats_mpeg4__motion_sad(src, ref, w, h, mx, my, 0, 0, 0, 2);
          for (int yy = -r; yy <= r; yy += 2)for (int xx = -r; xx <= r; xx += 2) {
              int ddx = 2 * xx - px, ddy = 2 * yy - py;
              if (ddx < -32 || ddx > 31 || ddy < -32 || ddy > 31 || (int)mx * 16+xx<0||(int)my * 16+yy<0||(int)mx * 16+xx+16>(int)c->width || (int)my * 16 + yy + 16 > (int)c->height)continue;
              unsigned sad = cats_mpeg4__motion_sad(src, ref, w, h, mx, my, xx, yy, 0, 2) + (unsigned)(abs(xx) + abs(yy)) * 2;
              if (sad < best) {
                best = sad;
                dx = xx;
                dy = yy;
              }
            }
        }
      }
      cats_mpeg4__mb_coefficients(coeff, src, ref, w, h, mx, my, basis, intra, dx, dy, 0);
      for (unsigned k = 0; k < 6; k++) {
        cats_msvid__quantize(coeff + k * 64, q[k], scan, qp, cats_msvid__dc_scale(qp, k >= 4, c->version), intra, c->version);
        for (unsigned j = intra ? 1 : 0; j < 64; j++)if (q[k][j]) {
            cbp |= 32u >> k;
            st->nonzero_coefficients++;
          }
      }
      if (intra) {
        for (unsigned k = 0; k < 6; k++) {
          unsigned val = (cbp >> (5 - k)) & 1u;
          if (k < 4) {
            size_t i = (size_t)(2 * my + k / 2 + 1) * lstride + 2 * mx + k % 2 + 1;
            unsigned pred = coded[i - lstride - 1] == coded[i - lstride] ? coded[i - 1] : coded[i - lstride];
            coded[i] = (uint8_t)val;
            val ^= pred;
          }
          wire |= val << (5 - k);
        }
        cats_mpeg4__put(bw, cats_msvid__mb_i[wire].bits, cats_msvid__mb_i[wire].code);
        cats_mpeg4__put(bw, 1, 0);
      } else if (!cbp && !dx && !dy) {
        if (c->version == 8) {
          size_t b = skip_pos + (size_t)my * mw + mx;
          if (!bw->bad && bw->p)bw->p[b / 8] |= (uint8_t)(0x80u >> (b % 8));
        } else cats_mpeg4__put(bw, 1, 1);
        st->skipped_mbs++;
      } else {
        int ddx = 2 * dx - px, ddy = 2 * dy - py;
        if (c->version == 8)cats_mpeg4__put(bw, cats_msvid__wmv2_p[cbp].bits, cats_msvid__wmv2_p[cbp].code);
        else {
          cats_mpeg4__put(bw, 1, 0);
          cats_mpeg4__put(bw, cats_msvid__mb_p[64 + cbp].bits, cats_msvid__mb_p[64 + cbp].code);
        }
        if (!ddx && !ddy)cats_mpeg4__put(bw, 1, 1);
        else {
          cats_mpeg4__put(bw, 8, 0);
          cats_mpeg4__put(bw, 6, (unsigned)(ddx + 32));
          cats_mpeg4__put(bw, 6, (unsigned)(ddy + 32));
        }
        mv[mi] = (int16_t)(2 * dx);
        mv[mi + 1] = (int16_t)(2 * dy);
        if (cbp)st->residual_mbs++;
        if (dx || dy)st->motion_mbs++;
      }
      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3, scale = cats_msvid__dc_scale(qp, ch != 0, c->version), stride = ch ? w / 2 : w;
        size_t pos = cats_mpeg4__plane_offset(ch, w, h) + (size_t)cats_mpeg4__block_y(k, my) * stride + cats_mpeg4__block_x(k, mx);
        if (intra) {
          unsigned ds = ch ? cstride : lstride;
          size_t i = ch ? ln + (ch - 1) * cn + (size_t)(my + 1) * ds + mx + 1 : (size_t)(2 * my + k / 2 + 1) * ds + 2 * mx + k % 2 + 1;
          int a = (dc[i - 1] + scale / 2) / scale, b = (dc[i - ds - 1] + scale / 2) / scale, d = (dc[i - ds] + scale / 2) / scale;
          int top = c->version >= 7 ? abs(a - b) < abs(b - d) : abs(a - b) <= abs(b - d);
          cats_msvid__dc(bw, q[k][0] - (top ? d : a), ch != 0);
          dc[i] = (int16_t)(q[k][0] * scale);
        }
        if (cbp & (32u >> k))cats_msvid__ac(bw, q[k], intra, ch != 0, c->version, qp, &escaped);
        size_t rp = pos;
        if (!intra)rp = (size_t)((ptrdiff_t)pos + (ptrdiff_t)(dy / (ch ? 2 : 1)) * stride + dx / (ch ? 2 : 1));
        cats_msvid__recon(q[k], scan, qp, scale, intra, basis, rec + pos, intra ? NULL : ref + rp, stride);
      }
    }
  if (intra && c->version == 3) {
    cats_mpeg4__put(bw, 5, cats_msvid__nominal_fps(c));
    cats_mpeg4__put(bw, 11, 1024);
    cats_mpeg4__put(bw, 1, 0);
  }
  cats_mpeg4__put(bw, (unsigned)((8 - bw->bits % 8) % 8), 0);
  free(coded);
  free(dc);
  free(mv);
  return bw->bad ? -1 : 0;
}
/* Bounded classic AVI 1.0 writer. All sizes/offsets fit 32 bits. */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_msvid__buf;
static inline void cats_msvid__append(cats_msvid__buf *b, const void *data, size_t n)
{
  if (b->bad)return;
  if (n > 0x7fffffffu-b->n) {
    b->bad = 1;
    return;
  }
  size_t need = b->n + n;
  if (need > b->cap) {
    size_t cap = b->cap ? b->cap : 1024;
    while (cap < need) {
      if (cap > 0x3fffffffu) {
        cap = need;
        break;
      }
      cap *= 2;
    }
    uint8_t *p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  if (n)memcpy(b->p + b->n, data, n);
  b->n = need;
}
static inline void cats_msvid__u32(cats_msvid__buf *b, uint32_t v)
{
  uint8_t a[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
  cats_msvid__append(b, a, 4);
}
static inline void cats_msvid__patch(cats_msvid__buf *b, size_t off, uint32_t v)
{
  if (b->bad || off > b->n || b->n - off < 4) {
    b->bad = 1;
    return;
  }
  for (unsigned i = 0; i < 4; i++)b->p[off + i] = (uint8_t)(v >> (8 * i));
}
static inline size_t cats_msvid__chunk(cats_msvid__buf *b, const char *id)
{
  cats_msvid__append(b, id, 4);
  size_t off = b->n;
  cats_msvid__u32(b, 0);
  return off;
}
static inline void cats_msvid__close(cats_msvid__buf *b, size_t off)
{
  if (b->bad || off > b->n || b->n - off < 4) {
    b->bad = 1;
    return;
  }
  size_t n = b->n - off - 4;
  cats_msvid__patch(b, off, (uint32_t)n);
  if (n & 1)cats_msvid__append(b, "\0", 1);
}
static inline void cats_msvid__wmv2_extra(cats_msvid__buf *b, const cats_msvid_config *c)
{
  unsigned n = (cats_msvid__nominal_fps(c) << 11) | 1024u;
  uint8_t x[4] = {(uint8_t)(n >> 8), (uint8_t)n, 0, 128};
  cats_msvid__append(b, x, 4);
}
static inline int cats_msvid_encode_avi(const uint8_t *src, size_t src_bytes, size_t frames, const cats_msvid_config *c, uint8_t **out, size_t *out_bytes, cats_msvid_stats *stats)
{
  size_t fb = cats_msvid_frame_bytes(c);
  if (!fb || !src || !frames || frames > 1000000 || frames > SIZE_MAX / fb || src_bytes != frames * fb || !out || !out_bytes)return -1;
  unsigned w = (c->width + 15) & ~15u, h = (c->height + 15) & ~15u;
  size_t pad = (size_t)w * h * 3 / 2, pcap = (size_t)w * h * 8 + 128;
  uint8_t *padded = (uint8_t*)malloc(pad),*prev = (uint8_t*)malloc(pad),*next = (uint8_t*)malloc(pad),*packet = (uint8_t*)malloc(pcap);
  cats_msvid__buf b = {NULL, 0, 0, 0}, idx = {NULL, 0, 0, 0};
  cats_msvid_stats st = {0, 0, 0, 0, 0, 0, 0, 0};
  int rc = -1;
  if (!padded || !prev || !next || !packet)goto done;
  {
    const char *fcc = c->version == 8 ? "WMV2" : c->version == 7 ? "WMV1" : "MP43";
    size_t riff = cats_msvid__chunk(&b, "RIFF");
    cats_msvid__append(&b, "AVI ", 4);
    size_t hdrl = cats_msvid__chunk(&b, "LIST");
    cats_msvid__append(&b, "hdrl", 4);
    size_t avih = cats_msvid__chunk(&b, "avih");
    uint64_t us = (1000000ull * c->fps_den + c->fps_num / 2) / c->fps_num;
    if (us > UINT32_MAX)goto done;
    cats_msvid__u32(&b, (uint32_t)us);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 0x10);
    cats_msvid__u32(&b, (uint32_t)frames);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 1);
    size_t avbuf = b.n;
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    for (int j = 0; j < 4; j++)cats_msvid__u32(&b, 0);
    cats_msvid__close(&b, avih);
    size_t strl = cats_msvid__chunk(&b, "LIST");
    cats_msvid__append(&b, "strl", 4);
    size_t strh = cats_msvid__chunk(&b, "strh");
    cats_msvid__append(&b, "vids", 4);
    cats_msvid__append(&b, fcc, 4);
    for (int j = 0; j < 3; j++)cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->fps_den);
    cats_msvid__u32(&b, c->fps_num);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, (uint32_t)frames);
    size_t strbuf = b.n;
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, UINT32_MAX);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->width | (c->height << 16));
    cats_msvid__close(&b, strh);
    size_t strf = cats_msvid__chunk(&b, "strf");
    cats_msvid__u32(&b, 40);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    cats_msvid__u32(&b, 0x180001);
    cats_msvid__append(&b, fcc, 4);
    cats_msvid__u32(&b, (uint32_t)fb);
    for (int j = 0; j < 4; j++)cats_msvid__u32(&b, 0);
    if (c->version == 8)cats_msvid__wmv2_extra(&b, c);
    cats_msvid__close(&b, strf);
    cats_msvid__close(&b, strl);
    cats_msvid__close(&b, hdrl);
    size_t movi = cats_msvid__chunk(&b, "LIST"), origin = b.n;
    cats_msvid__append(&b, "movi", 4);
    uint32_t maxpacket = 0;
    for (size_t f = 0; f < frames; f++) {
      int intra = (f % c->gop) == 0;
      cats_mpeg4__bw bw = {packet, pcap, 0, 0};
      cats_flv1__pad(padded, src + f * fb, c->width, c->height, w, h);
      if (cats_msvid__picture(padded, prev, next, w, h, c, intra, &bw, &st))goto done;
      uint32_t size = (uint32_t)(bw.bits / 8);
      if (size > maxpacket)maxpacket = size;
      cats_msvid__append(&idx, "00dc", 4);
      cats_msvid__u32(&idx, intra ? 0x10 : 0);
      cats_msvid__u32(&idx, (uint32_t)(b.n - origin));
      cats_msvid__u32(&idx, size);
      size_t chunk = cats_msvid__chunk(&b, "00dc");
      cats_msvid__append(&b, packet, size);
      cats_msvid__close(&b, chunk);
      if (b.bad || idx.bad)goto done;
      uint8_t *swap = prev;
      prev = next;
      next = swap;
      st.frames++;
      if (intra)st.i_frames++;
      else st.p_frames++;
    }
    cats_msvid__close(&b, movi);
    size_t ix = cats_msvid__chunk(&b, "idx1");
    cats_msvid__append(&b, idx.p, idx.n);
    cats_msvid__close(&b, ix);
    cats_msvid__patch(&b, avbuf, maxpacket);
    cats_msvid__patch(&b, strbuf, maxpacket);
    cats_msvid__close(&b, riff);
    if (b.bad)goto done;
    st.bytes = b.n;
    *out = b.p;
    *out_bytes = b.n;
    if (stats) * stats = st;
    b.p = NULL;
    rc = 0;
  }
done: free(padded);
  free(prev);
  free(next);
  free(packet);
  free(b.p);
  free(idx.p);
  return rc;
}
/* ASF video-only fixed-size packet writer. Each payload is one media object
 * or a fragment thereof; all frames have an independent timestamp. */
static inline void cats_msvid__u16(cats_msvid__buf *b, unsigned v)
{
  uint8_t a[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
  cats_msvid__append(b, a, 2);
}
static inline void cats_msvid__u64(cats_msvid__buf *b, uint64_t v)
{
  cats_msvid__u32(b, (uint32_t)v);
  cats_msvid__u32(b, (uint32_t)(v >> 32));
}
static inline void cats_msvid__patch64(cats_msvid__buf *b, size_t off, uint64_t v)
{
  cats_msvid__patch(b, off, (uint32_t)v);
  cats_msvid__patch(b, off + 4, (uint32_t)(v >> 32));
}
static inline size_t cats_msvid__object(cats_msvid__buf *b, const uint8_t *guid)
{
  size_t pos = b->n;
  cats_msvid__append(b, guid, 16);
  cats_msvid__u64(b, 0);
  return pos;
}
static inline void cats_msvid__object_end(cats_msvid__buf *b, size_t pos)
{
  if (b->bad || pos > b->n) {
    b->bad = 1;
    return;
  }
  cats_msvid__patch64(b, pos + 16, b->n - pos);
}
static const uint8_t cats_msvid__asf_header[16] = {0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11, 0xa6, 0xd9, 0, 0xaa, 0, 0x62, 0xce, 0x6c};
static const uint8_t cats_msvid__asf_file[16] = {0xa1, 0xdc, 0xab, 0x8c, 0x47, 0xa9, 0xcf, 0x11, 0x8e, 0xe4, 0, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t cats_msvid__asf_ext[16] = {0xb5, 0x03, 0xbf, 0x5f, 0x2e, 0xa9, 0xcf, 0x11, 0x8e, 0xe3, 0, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t cats_msvid__asf_reserved[16] = {0x11, 0xd2, 0xd3, 0xab, 0xba, 0xa9, 0xcf, 0x11, 0x8e, 0xe6, 0, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t cats_msvid__asf_stream[16] = {0x91, 0x07, 0xdc, 0xb7, 0xb7, 0xa9, 0xcf, 0x11, 0x8e, 0xe6, 0, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t cats_msvid__asf_video[16] = {0xc0, 0xef, 0x19, 0xbc, 0x4d, 0x5b, 0xcf, 0x11, 0xa8, 0xfd, 0, 0x80, 0x5f, 0x5c, 0x44, 0x2b};
static const uint8_t cats_msvid__asf_nocorrection[16] = {0, 0x57, 0xfb, 0x20, 0x55, 0x5b, 0xcf, 0x11, 0xa8, 0xfd, 0, 0x80, 0x5f, 0x5c, 0x44, 0x2b};
static const uint8_t cats_msvid__asf_data[16] = {0x36, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11, 0xa6, 0xd9, 0, 0xaa, 0, 0x62, 0xce, 0x6c};
/* The optional codec list and seek index are deliberately omitted. */
static inline int cats_msvid_encode_asf(const uint8_t *src, size_t src_bytes, size_t frames, const cats_msvid_config *c, uint8_t **out, size_t *out_bytes, cats_msvid_stats *stats)
{
  enum {PKT = 3200, HEAD = 28, PREROLL = 1000};
  size_t fb = cats_msvid_frame_bytes(c);
  if (!fb || !src || !frames || frames > 1000000 || frames > SIZE_MAX / fb || src_bytes != frames * fb || !out || !out_bytes)return -1;
  uint64_t duration = (uint64_t)frames * c->fps_den * 10000000ull / c->fps_num;
  if (duration / 10000 > UINT32_MAX - PREROLL || ((uint64_t)c->fps_den * 1000 / c->fps_num) > 65534)return -1;
  unsigned w = (c->width + 15) & ~15u, h = (c->height + 15) & ~15u;
  size_t pad = (size_t)w * h * 3 / 2, pcap = (size_t)w * h * 8 + 128;
  uint8_t *padded = (uint8_t*)malloc(pad),*prev = (uint8_t*)malloc(pad),*next = (uint8_t*)malloc(pad),*packet = (uint8_t*)malloc(pcap);
  cats_msvid__buf b = {NULL, 0, 0, 0};
  cats_msvid_stats st = {0, 0, 0, 0, 0, 0, 0, 0};
  int rc = -1;
  uint8_t zeros[PKT] = {0}, id[16];
  if (!padded || !prev || !next || !packet)goto done;
  {
    /* Deterministic file ID derived from input; UUID version/variant bits. */
    uint64_t h1 = 14695981039346656037ull, h2 = 1099511628211ull;
    for (size_t i = 0; i < src_bytes; i++) {
      h1 = (h1 ^ src[i]) * 1099511628211ull;
      h2 = (h2 ^ src[i]) * 0x9e3779b185ebca87ull;
    }
    h1 ^= ((uint64_t)c->width << 32) | c->height;
    h2 ^= ((uint64_t)c->version << 48)|((uint64_t)c->quantiser << 32) | c->fps_num;
    h1 = (h1 ^ c->fps_den) * 1099511628211ull;
    h2 = (h2 ^ ((uint64_t)c->gop << 16)^c->motion_range) * 0x9e3779b185ebca87ull;
    for (unsigned i = 0; i < 8; i++) {
      id[i] = (uint8_t)(h1 >> (i * 8));
      id[i + 8] = (uint8_t)(h2 >> (i * 8));
    }
    id[7] = (uint8_t)((id[7] & 15) | 0x40);
    id[8] = (uint8_t)((id[8] & 63) | 0x80);
    const char *fcc = c->version == 8 ? "WMV2" : c->version == 7 ? "WMV1" : "MP43";
    size_t head = cats_msvid__object(&b, cats_msvid__asf_header);
    cats_msvid__u32(&b, 3);
    cats_msvid__append(&b, "\1\2", 2);
    size_t fprop = cats_msvid__object(&b, cats_msvid__asf_file);
    cats_msvid__append(&b, id, 16);
    size_t filesize = b.n;
    cats_msvid__u64(&b, 0);
    cats_msvid__u64(&b, 0);
    size_t np = b.n;
    cats_msvid__u64(&b, 0);
    cats_msvid__u64(&b, duration + PREROLL * 10000ull);
    cats_msvid__u64(&b, duration);
    cats_msvid__u64(&b, PREROLL);
    cats_msvid__u32(&b, 2);
    cats_msvid__u32(&b, PKT);
    cats_msvid__u32(&b, PKT);
    size_t rate = b.n;
    cats_msvid__u32(&b, 0);
    cats_msvid__object_end(&b, fprop);
    size_t ext = cats_msvid__object(&b, cats_msvid__asf_ext);
    cats_msvid__append(&b, cats_msvid__asf_reserved, 16);
    cats_msvid__u16(&b, 6);
    cats_msvid__u32(&b, 0);
    cats_msvid__object_end(&b, ext);
    size_t sp = cats_msvid__object(&b, cats_msvid__asf_stream);
    cats_msvid__append(&b, cats_msvid__asf_video, 16);
    cats_msvid__append(&b, cats_msvid__asf_nocorrection, 16);
    cats_msvid__u64(&b, 0);
    cats_msvid__u32(&b, c->version == 8 ? 55 : 51);
    cats_msvid__u32(&b, 0);
    cats_msvid__u16(&b, 1);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    cats_msvid__append(&b, "\2", 1);
    cats_msvid__u16(&b, c->version == 8 ? 44 : 40);
    cats_msvid__u32(&b, c->version == 8 ? 44 : 40);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    cats_msvid__u32(&b, 0x180001);
    cats_msvid__append(&b, fcc, 4);
    cats_msvid__u32(&b, (uint32_t)fb);
    for (int j = 0; j < 4; j++)cats_msvid__u32(&b, 0);
    if (c->version == 8)cats_msvid__wmv2_extra(&b, c);
    cats_msvid__object_end(&b, sp);
    cats_msvid__object_end(&b, head);
    size_t data = cats_msvid__object(&b, cats_msvid__asf_data);
    cats_msvid__append(&b, id, 16);
    size_t dp = b.n;
    cats_msvid__u64(&b, 0);
    cats_msvid__append(&b, "\1\1", 2);
    uint64_t packets = 0, max_frame_wire = 0;
    for (size_t f = 0; f < frames; f++) {
      int intra = (f % c->gop) == 0;
      cats_mpeg4__bw bw = {packet, pcap, 0, 0};
      cats_flv1__pad(padded, src + f * fb, c->width, c->height, w, h);
      if (cats_msvid__picture(padded, prev, next, w, h, c, intra, &bw, &st))goto done;
      uint32_t size = (uint32_t)(bw.bits / 8), time = (uint32_t)((uint64_t)f * c->fps_den * 1000 / c->fps_num), endtime = (uint32_t)((uint64_t)(f + 1) * c->fps_den * 1000 / c->fps_num);
      uint64_t frame_packets = 0;
      for (uint32_t off = 0; off < size;) {
        unsigned n = size - off;
        if (n > PKT - HEAD)n = PKT - HEAD;
        unsigned padding = PKT - HEAD - n;
        cats_msvid__append(&b, "\202\0\0\20\135", 5);
        cats_msvid__u16(&b, padding);
        cats_msvid__u32(&b, time);
        cats_msvid__u16(&b, endtime - time);
        uint8_t idnum[2] = {(uint8_t)(intra ? 0x81 : 0x01), (uint8_t)(f + 1)};
        cats_msvid__append(&b, idnum, 2);
        cats_msvid__u32(&b, off);
        cats_msvid__append(&b, "\10", 1);
        cats_msvid__u32(&b, size);
        cats_msvid__u32(&b, time + PREROLL);
        cats_msvid__append(&b, packet + off, n);
        cats_msvid__append(&b, zeros, padding);
        if (b.bad)goto done;
        off += n;
        packets++;
        frame_packets++;
      }
      if (frame_packets * PKT > max_frame_wire)max_frame_wire = frame_packets * PKT;
      uint8_t *swap = prev;
      prev = next;
      next = swap;
      st.frames++;
      if (intra)st.i_frames++;
      else st.p_frames++;
    }
    cats_msvid__object_end(&b, data);
    cats_msvid__patch64(&b, filesize, b.n);
    cats_msvid__patch64(&b, np, packets);
    cats_msvid__patch64(&b, dp, packets);
    uint64_t br = (max_frame_wire * 8 * c->fps_num + c->fps_den - 1) / c->fps_den;
    cats_msvid__patch(&b, rate, (uint32_t)(br > UINT32_MAX ? UINT32_MAX : br));
    if (b.bad)goto done;
    st.bytes = b.n;
    *out = b.p;
    *out_bytes = b.n;
    if (stats) * stats = st;
    b.p = NULL;
    rc = 0;
  }
done: free(padded);
  free(prev);
  free(next);
  free(packet);
  free(b.p);
  return rc;
}

/* v1398: ITU-T H.261 (picture, GOB and macroblock syntax, Tables 1-5).
 * QCIF/CIF progressive YCbCr 4:2:0, I/P scheduling, unfiltered integer
 * motion compensation and reconstructed references. No transport framing.
 * Even luma displacements avoid ambiguous chroma rounding. Original MPL-2.0
 * encoder; common DCT, quantisation and VLC assignments shared above. */
typedef struct {
  unsigned width, height, quantiser, tr_step, gop, motion_range;
} cats_h261_config;
typedef struct {
  size_t frames, bytes, i_frames, p_frames, skipped_mbs, motion_mbs, residual_mbs, nonzero_coefficients;
} cats_h261_stats;
static inline size_t cats_h261_frame_bytes(const cats_h261_config *c)
{
  if (!c || !((c->width == 176 && c->height == 144) || (c->width == 352 && c->height == 288)) || !c->quantiser || c->quantiser > 31 || !c->tr_step || c->tr_step > 31 || !c->gop || c->gop > 132 || c->motion_range > 14)return 0;
  return (size_t)c->width * c->height * 3 / 2;
}
static inline void cats_h261__mba(cats_mpeg_video__bw *b, unsigned d)
{
  static const uint8_t code[33] = {1, 3, 2, 3, 2, 3, 2, 7, 6, 11, 10, 9, 8, 7, 6, 23, 22, 21, 20, 19, 18, 35, 34, 33, 32, 31, 30, 29, 28, 27, 26, 25, 24};
  static const uint8_t len[33] = {1, 3, 3, 4, 4, 5, 5, 7, 7, 8, 8, 8, 8, 8, 8, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11, 11};
  cats_mpeg_video__put(b, len[d - 1], code[d - 1]);
}
static inline void cats_h261__mvd(cats_mpeg_video__bw *b, int delta)
{
  static const uint8_t code[17] = {1, 1, 1, 1, 3, 5, 4, 3, 11, 10, 9, 17, 16, 15, 14, 13, 12};
  static const uint8_t len[17] = {1, 2, 3, 4, 6, 7, 7, 7, 9, 9, 9, 10, 10, 10, 10, 10, 10};
  if (delta > 15)delta -= 32;
  if (delta < -16)delta += 32;
  unsigned mag = (unsigned)abs(delta);
  cats_mpeg_video__put(b, len[mag], code[mag]);
  if (mag)cats_mpeg_video__put(b, 1, delta < 0);
}
static inline void cats_h261__coeffs(cats_mpeg_video__bw *b, const int16_t *q, int intra)
{
  unsigned start = 0, run = 0;
  if (intra) {
    unsigned dc = (unsigned)q[0];
    cats_mpeg_video__put(b, 8, dc == 128 ? 255 : dc);
    start = 1;
  } else if (q[0] == 1 || q[0] == -1) {
    cats_mpeg_video__put(b, 2, q[0] < 0 ? 3 : 2);
    start = 1;
  }
  for (unsigned j = start; j < 64; j++) {
    if (q[j]) {
      cats_mpeg_video__ac(b, run, q[j], 1);
      run = 0;
    } else run++;
  }
  cats_mpeg_video__put(b, 2, 2);
}
static inline void cats_h261__picture(cats_mpeg_video__bw *b, const uint8_t *src, const uint8_t *ref, uint8_t *rec, const cats_h261_config *c, size_t frame, int intra, const double *basis, cats_h261_stats *st)
{
  unsigned w = c->width, h = c->height, qp = c->quantiser, cols = w / 176, rows = h / 48;
  cats_mpeg_video__put(b, 20, 16);
  cats_mpeg_video__put(b, 5, (unsigned)((frame & 31u)*c->tr_step) & 31u);
  cats_mpeg_video__put(b, 2, 0);
  cats_mpeg_video__put(b, 1, (unsigned)intra);
  cats_mpeg_video__put(b, 1, cols == 2);
  cats_mpeg_video__put(b, 2, 3);
  cats_mpeg_video__put(b, 1, 0);
  for (unsigned gy = 0; gy < rows && !b->bad; gy++)for (unsigned gx = 0; gx < cols && !b->bad; gx++) {
      unsigned last = 0;
      int prevx = 0, prevy = 0;
      cats_mpeg_video__put(b, 16, 1);
      cats_mpeg_video__put(b, 4, 1 + 2 * gy + gx);
      cats_mpeg_video__put(b, 5, qp);
      cats_mpeg_video__put(b, 1, 0);
      for (unsigned mb = 0; mb < 33 && !b->bad; mb++) {
        unsigned mx = gx * 11 + mb % 11, my = gy * 3 + mb / 11, cbp = 0;
        int dx = 0, dy = 0;
        double coeff[384];
        int16_t q[6][64];
        if (!intra && c->motion_range) {
          int r = (int)(c->motion_range & ~1u);
          unsigned best = cats_mpeg4__motion_sad(src, ref, w, h, mx, my, 0, 0, 0, 2);
          for (int yy = -r; yy <= r; yy += 2)for (int xx = -r; xx <= r; xx += 2) {
              if ((int)mx * 16 + xx < 0 || (int)my * 16 + yy < 0||(int)mx * 16+xx+16>(int)w || (int)my * 16 + yy + 16 > (int)h)continue;
              unsigned sad = cats_mpeg4__motion_sad(src, ref, w, h, mx, my, xx, yy, 0, 2) + (unsigned)(abs(xx) + abs(yy)) * 2;
              if (sad < best) {
                best = sad;
                dx = xx;
                dy = yy;
              }
            }
        }
        cats_mpeg4__mb_coefficients(coeff, src, ref, w, h, mx, my, basis, intra, dx, dy, 0);
        for (unsigned k = 0; k < 6; k++) {
          for (unsigned j = 0; j < 64; j++) {
            int v = intra && !j ? (int)floor(coeff[k * 64] / 8.0 + 0.5) : cats_mpeg4__quant_level(coeff[k * 64 + cats_mpeg4__scan[j]], qp, 0, 0);
            if (intra && !j)v = v < 1 ? 1 : v > 254 ? 254 : v;
            else {
              v = v < -127 ? -127 : v > 127 ? 127 : v;
              if (v) {
                cbp |= 32u >> k;
                st->nonzero_coefficients++;
              }
            }
            q[k][j] = (int16_t)v;
          }
        }
        if (!intra && !cbp && !dx && !dy) {
          st->skipped_mbs++;
        } else {
          unsigned diff = mb + 1 - last;
          cats_h261__mba(b, diff);
          if (intra) {
            cats_mpeg_video__put(b, 4, 1);
            prevx = prevy = 0;
          } else if (dx || dy) {
            cats_mpeg_video__put(b, cbp ? 8 : 9, 1);
            if (mb % 11 == 0 || diff != 1)prevx = prevy = 0;
            cats_h261__mvd(b, dx - prevx);
            cats_h261__mvd(b, dy - prevy);
            prevx = dx;
            prevy = dy;
            st->motion_mbs++;
          } else {
            cats_mpeg_video__put(b, 1, 1);
            prevx = prevy = 0;
          }
          if (!intra && cbp) {
            cats_mpeg_video__cbp(b, cbp);
            st->residual_mbs++;
          }
          for (unsigned k = 0; k < 6; k++)if (intra || (cbp & (32u >> k)))cats_h261__coeffs(b, q[k], intra);
          last = mb + 1;
        }
        for (unsigned k = 0; k < 6; k++) {
          unsigned ch = k < 4 ? 0 : k - 3, stride = ch ? w / 2 : w;
          size_t pos = cats_mpeg4__plane_offset(ch, w, h) + (size_t)cats_mpeg4__block_y(k, my) * stride + cats_mpeg4__block_x(k, mx);
          size_t rp = pos;
          if (!intra)rp = (size_t)((ptrdiff_t)pos + (ptrdiff_t)(dy / (ch ? 2 : 1)) * stride + dx / (ch ? 2 : 1));
          cats_msvid__recon(q[k], cats_mpeg4__scan, qp, 8, intra, basis, rec + pos, intra ? NULL : ref + rp, stride);
        }
      }
    }
  /* Byte-aligned pictures for elementary-stream demuxers. MBA stuffing and
   * GOB start-code zero fill are both legal between pictures. */
  if (b->bits % 8)cats_mpeg_video__put(b, (unsigned)(8 - b->bits % 8), 0);
}
static inline int cats_h261_encode(const uint8_t *src, size_t src_bytes, size_t frames, const cats_h261_config *c, uint8_t **out, size_t *out_bytes, cats_h261_stats *stats)
{
  size_t fb = cats_h261_frame_bytes(c);
  if (!fb || !src || !frames || frames > 1000000 || frames > SIZE_MAX / fb || src_bytes != frames * fb || !out || !out_bytes)return -1;
  uint8_t *prev = (uint8_t*)malloc(fb),*next = (uint8_t*)malloc(fb);
  cats_mpeg_video__bw b = {NULL, 0, 0, 0};
  cats_h261_stats st = {0, 0, 0, 0, 0, 0, 0, 0};
  double basis[64];
  if (!prev || !next) {
    free(prev);
    free(next);
    return -2;
  }
  cats_mpeg4__basis_init(basis);
  for (size_t f = 0; f < frames && !b.bad; f++) {
    int intra = f % c->gop == 0;
    cats_h261__picture(&b, src + f * fb, prev, next, c, f, intra, basis, &st);
    uint8_t *swap = prev;
    prev = next;
    next = swap;
    st.frames++;
    if (intra)st.i_frames++;
    else st.p_frames++;
  }
  free(prev);
  free(next);
  if (b.bad) {
    free(b.p);
    return -2;
  }
  st.bytes = b.bits / 8;
  *out = b.p;
  *out_bytes = st.bytes;
  if (stats) * stats = st;
  return 0;
}

/* Normative numeric VLC assignments (SMPTE 421M VC-1 tables). */
typedef struct {
  uint16_t code;
  uint8_t bits, run, level, last;
} cats_vc1__rl;
static const cats_vc1__rl cats_vc1__rl0[185] = {
  {1, 2, 0, 1, 0}, {5, 3, 0, 2, 0}, {13, 4, 0, 3, 0}, {18, 5, 0, 4, 0}, {14, 6, 0, 5, 0}, {21, 7, 0, 6, 0},
  {19, 8, 0, 7, 0}, {63, 8, 0, 8, 0}, {75, 9, 0, 9, 0}, {287, 9, 0, 10, 0}, {184, 10, 0, 11, 0}, {995, 10, 0, 12, 0},
  {370, 11, 0, 13, 0}, {589, 12, 0, 14, 0}, {986, 12, 0, 15, 0}, {733, 13, 0, 16, 0}, {8021, 13, 0, 17, 0}, {1465, 14, 0, 18, 0},
  {16046, 14, 0, 19, 0}, {0, 4, 1, 1, 0}, {16, 5, 1, 2, 0}, {8, 7, 1, 3, 0}, {32, 8, 1, 4, 0}, {41, 9, 1, 5, 0},
  {500, 9, 1, 6, 0}, {563, 10, 1, 7, 0}, {480, 11, 1, 8, 0}, {298, 12, 1, 9, 0}, {989, 12, 1, 10, 0}, {1290, 13, 1, 11, 0},
  {7977, 13, 1, 12, 0}, {2626, 14, 1, 13, 0}, {4722, 15, 1, 14, 0}, {5943, 15, 1, 15, 0}, {3, 5, 2, 1, 0}, {17, 7, 2, 2, 0},
  {196, 8, 2, 3, 0}, {75, 10, 2, 4, 0}, {180, 11, 2, 5, 0}, {2004, 11, 2, 6, 0}, {837, 12, 2, 7, 0}, {727, 13, 2, 8, 0},
  {1983, 13, 2, 9, 0}, {2360, 14, 2, 10, 0}, {3003, 14, 2, 11, 0}, {2398, 15, 2, 12, 0}, {19, 5, 3, 1, 0}, {120, 7, 3, 2, 0},
  {105, 9, 3, 3, 0}, {562, 10, 3, 4, 0}, {1121, 11, 3, 5, 0}, {1004, 12, 3, 6, 0}, {1312, 13, 3, 7, 0}, {7978, 13, 3, 8, 0},
  {15952, 14, 3, 9, 0}, {15953, 14, 3, 10, 0}, {5254, 15, 3, 11, 0}, {12, 6, 4, 1, 0}, {36, 9, 4, 2, 0}, {148, 11, 4, 3, 0},
  {2240, 12, 4, 4, 0}, {3849, 14, 4, 5, 0}, {7920, 15, 4, 6, 0}, {61, 6, 5, 1, 0}, {83, 9, 5, 2, 0}, {416, 11, 5, 3, 0},
  {726, 13, 5, 4, 0}, {3848, 14, 5, 5, 0}, {19, 7, 6, 1, 0}, {124, 9, 6, 2, 0}, {1985, 11, 6, 3, 0}, {1196, 14, 6, 4, 0},
  {27, 7, 7, 1, 0}, {160, 10, 7, 2, 0}, {836, 12, 7, 3, 0}, {3961, 14, 7, 4, 0}, {121, 7, 8, 1, 0}, {993, 10, 8, 2, 0},
  {724, 13, 8, 3, 0}, {8966, 14, 8, 4, 0}, {33, 8, 9, 1, 0}, {572, 10, 9, 2, 0}, {4014, 12, 9, 3, 0}, {9182, 14, 9, 4, 0},
  {53, 8, 10, 1, 0}, {373, 11, 10, 2, 0}, {1971, 13, 10, 3, 0}, {197, 8, 11, 1, 0}, {372, 11, 11, 2, 0}, {1925, 13, 11, 3, 0},
  {72, 9, 12, 1, 0}, {419, 11, 12, 2, 0}, {1182, 13, 12, 3, 0}, {44, 9, 13, 1, 0}, {250, 10, 13, 2, 0}, {2006, 11, 13, 3, 0},
  {146, 10, 14, 1, 0}, {1484, 13, 14, 2, 0}, {7921, 15, 14, 3, 0}, {163, 10, 15, 1, 0}, {1005, 12, 15, 2, 0}, {2366, 14, 15, 3, 0},
  {482, 11, 16, 1, 0}, {4723, 15, 16, 2, 0}, {1988, 11, 17, 1, 0}, {5255, 15, 17, 2, 0}, {657, 12, 18, 1, 0}, {659, 12, 19, 1, 0},
  {3978, 12, 20, 1, 0}, {1289, 13, 21, 1, 0}, {1288, 13, 22, 1, 0}, {1933, 13, 23, 1, 0}, {1982, 13, 24, 1, 0}, {1932, 13, 25, 1, 0},
  {1198, 14, 26, 1, 0}, {3002, 14, 27, 1, 0}, {8967, 14, 28, 1, 0}, {2970, 14, 29, 1, 0}, {5942, 15, 30, 1, 0}, {14, 4, 0, 1, 1},
  {69, 7, 0, 2, 1}, {499, 9, 0, 3, 1}, {1146, 11, 0, 4, 1}, {1500, 13, 0, 5, 1}, {9183, 14, 0, 6, 1}, {25, 5, 1, 1, 1},
  {40, 9, 1, 2, 1}, {374, 11, 1, 3, 1}, {1181, 13, 1, 4, 1}, {9181, 14, 1, 5, 1}, {48, 6, 2, 1, 1}, {162, 10, 2, 2, 1},
  {751, 12, 2, 3, 1}, {1464, 14, 2, 4, 1}, {63, 6, 3, 1, 1}, {165, 10, 3, 2, 1}, {987, 12, 3, 3, 1}, {2367, 14, 3, 4, 1},
  {68, 7, 4, 1, 1}, {1995, 11, 4, 2, 1}, {2399, 15, 4, 3, 1}, {99, 7, 5, 1, 1}, {963, 12, 5, 2, 1}, {21, 8, 6, 1, 1},
  {2294, 12, 6, 2, 1}, {23, 8, 7, 1, 1}, {1176, 13, 7, 2, 1}, {44, 8, 8, 1, 1}, {1970, 13, 8, 2, 1}, {47, 8, 9, 1, 1},
  {8020, 13, 9, 2, 1}, {141, 8, 10, 1, 1}, {1981, 13, 10, 2, 1}, {142, 8, 11, 1, 1}, {4482, 13, 11, 2, 1}, {251, 8, 12, 1, 1},
  {1291, 13, 12, 2, 1}, {45, 8, 13, 1, 1}, {1984, 11, 13, 2, 1}, {121, 9, 14, 1, 1}, {8031, 13, 14, 2, 1}, {122, 9, 15, 1, 1},
  {8022, 13, 15, 2, 1}, {561, 10, 16, 1, 1}, {996, 10, 17, 1, 1}, {417, 11, 18, 1, 1}, {323, 11, 19, 1, 1}, {503, 11, 20, 1, 1},
  {367, 12, 21, 1, 1}, {658, 12, 22, 1, 1}, {743, 12, 23, 1, 1}, {364, 12, 24, 1, 1}, {365, 12, 25, 1, 1}, {988, 12, 26, 1, 1},
  {3979, 12, 27, 1, 1}, {1177, 13, 28, 1, 1}, {984, 12, 29, 1, 1}, {1934, 13, 30, 1, 1}, {725, 13, 31, 1, 1}, {8030, 13, 32, 1, 1},
  {7979, 13, 33, 1, 1}, {1935, 13, 34, 1, 1}, {1197, 14, 35, 1, 1}, {16047, 14, 36, 1, 1}, {9180, 14, 37, 1, 1},
};
static const cats_vc1__rl cats_vc1__rl1[168] = {
  {0, 3, 0, 1, 0}, {3, 4, 0, 2, 0}, {11, 5, 0, 3, 0}, {20, 6, 0, 4, 0}, {63, 6, 0, 5, 0}, {93, 7, 0, 6, 0},
  {162, 8, 0, 7, 0}, {172, 9, 0, 8, 0}, {366, 9, 0, 9, 0}, {522, 10, 0, 10, 0}, {738, 10, 0, 11, 0}, {1074, 11, 0, 12, 0},
  {1481, 11, 0, 13, 0}, {2087, 12, 0, 14, 0}, {2900, 12, 0, 15, 0}, {1254, 13, 0, 16, 0}, {4191, 13, 0, 17, 0}, {5930, 13, 0, 18, 0},
  {8370, 14, 0, 19, 0}, {11598, 14, 0, 20, 0}, {14832, 14, 0, 21, 0}, {16757, 15, 0, 22, 0}, {23198, 15, 0, 23, 0}, {4, 4, 1, 1, 0},
  {30, 5, 1, 2, 0}, {66, 7, 1, 3, 0}, {182, 8, 1, 4, 0}, {371, 9, 1, 5, 0}, {917, 10, 1, 6, 0}, {1838, 11, 1, 7, 0},
  {2964, 12, 1, 8, 0}, {5796, 13, 1, 9, 0}, {8371, 14, 1, 10, 0}, {11845, 14, 1, 11, 0}, {5, 5, 2, 1, 0}, {64, 7, 2, 2, 0},
  {73, 9, 2, 3, 0}, {655, 10, 2, 4, 0}, {1483, 11, 2, 5, 0}, {1162, 13, 2, 6, 0}, {2525, 14, 2, 7, 0}, {29666, 15, 2, 8, 0},
  {24, 5, 3, 1, 0}, {37, 8, 3, 2, 0}, {138, 10, 3, 3, 0}, {1307, 11, 3, 4, 0}, {3679, 12, 3, 5, 0}, {2505, 14, 3, 6, 0},
  {5020, 15, 3, 7, 0}, {41, 6, 4, 1, 0}, {79, 9, 4, 2, 0}, {1042, 11, 4, 3, 0}, {1165, 13, 4, 4, 0}, {11841, 14, 4, 5, 0},
  {56, 6, 5, 1, 0}, {270, 9, 5, 2, 0}, {1448, 11, 5, 3, 0}, {4188, 13, 5, 4, 0}, {14834, 14, 5, 5, 0}, {88, 7, 6, 1, 0},
  {543, 10, 6, 2, 0}, {3710, 12, 6, 3, 0}, {14847, 14, 6, 4, 0}, {35, 8, 7, 1, 0}, {739, 10, 7, 2, 0}, {1253, 13, 7, 3, 0},
  {11840, 14, 7, 4, 0}, {161, 8, 8, 1, 0}, {1470, 11, 8, 2, 0}, {2504, 14, 8, 3, 0}, {131, 8, 9, 1, 0}, {314, 11, 9, 2, 0},
  {5921, 13, 9, 3, 0}, {68, 9, 10, 1, 0}, {630, 12, 10, 2, 0}, {14838, 14, 10, 3, 0}, {139, 10, 11, 1, 0}, {1263, 13, 11, 2, 0},
  {23195, 15, 11, 3, 0}, {520, 10, 12, 1, 0}, {7422, 13, 12, 2, 0}, {921, 10, 13, 1, 0}, {7348, 13, 13, 2, 0}, {926, 10, 14, 1, 0},
  {14835, 14, 14, 2, 0}, {1451, 11, 15, 1, 0}, {29667, 15, 15, 2, 0}, {1847, 11, 16, 1, 0}, {23199, 15, 16, 2, 0}, {2093, 12, 17, 1, 0},
  {3689, 12, 18, 1, 0}, {3688, 12, 19, 1, 0}, {1075, 11, 20, 1, 0}, {2939, 12, 21, 1, 0}, {11768, 14, 22, 1, 0}, {11862, 14, 23, 1, 0},
  {11863, 14, 24, 1, 0}, {14839, 14, 25, 1, 0}, {20901, 15, 26, 1, 0}, {3, 3, 0, 1, 1}, {42, 6, 0, 2, 1}, {228, 8, 0, 3, 1},
  {654, 10, 0, 4, 1}, {1845, 11, 0, 5, 1}, {4184, 13, 0, 6, 1}, {7418, 13, 0, 7, 1}, {11769, 14, 0, 8, 1}, {16756, 15, 0, 9, 1},
  {9, 4, 1, 1, 1}, {84, 8, 1, 2, 1}, {920, 10, 1, 3, 1}, {1163, 13, 1, 4, 1}, {5021, 15, 1, 5, 1}, {13, 4, 2, 1, 1},
  {173, 9, 2, 2, 1}, {2086, 12, 2, 3, 1}, {11596, 14, 2, 4, 1}, {17, 5, 3, 1, 1}, {363, 9, 3, 2, 1}, {2943, 12, 3, 3, 1},
  {20900, 15, 3, 4, 1}, {25, 5, 4, 1, 1}, {539, 10, 4, 2, 1}, {5885, 13, 4, 3, 1}, {29, 5, 5, 1, 1}, {916, 10, 5, 2, 1},
  {10451, 14, 5, 3, 1}, {43, 6, 6, 1, 1}, {1468, 11, 6, 2, 1}, {23194, 15, 6, 3, 1}, {47, 6, 7, 1, 1}, {583, 12, 7, 2, 1},
  {16, 7, 8, 1, 1}, {2613, 12, 8, 2, 1}, {62, 6, 9, 1, 1}, {2938, 12, 9, 2, 1}, {89, 7, 10, 1, 1}, {4190, 13, 10, 2, 1},
  {38, 8, 11, 1, 1}, {2511, 14, 11, 2, 1}, {85, 8, 12, 1, 1}, {7349, 13, 12, 2, 1}, {87, 8, 13, 1, 1}, {3675, 12, 13, 2, 1},
  {160, 8, 14, 1, 1}, {5224, 13, 14, 2, 1}, {368, 9, 15, 1, 1}, {144, 10, 16, 1, 1}, {462, 9, 17, 1, 1}, {538, 10, 18, 1, 1},
  {536, 10, 19, 1, 1}, {360, 9, 20, 1, 1}, {542, 10, 21, 1, 1}, {580, 12, 22, 1, 1}, {1846, 11, 23, 1, 1}, {312, 11, 24, 1, 1},
  {1305, 11, 25, 1, 1}, {3678, 12, 26, 1, 1}, {1836, 11, 27, 1, 1}, {2901, 12, 28, 1, 1}, {2524, 14, 29, 1, 1}, {8379, 14, 30, 1, 1},
  {1164, 13, 31, 1, 1}, {5923, 13, 32, 1, 1}, {11844, 14, 33, 1, 1}, {5797, 13, 34, 1, 1}, {1304, 11, 35, 1, 1}, {14846, 14, 36, 1, 1},

};
/* First symbol per run; levels within each run are consecutive. */
static const uint16_t cats_vc1__rlstart[2][2][65] = {
  {
    {0, 19, 34, 46, 57, 63, 68, 72, 76, 80, 84, 87, 90, 93, 96, 99, 102, 104, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119, 119},
    {119, 125, 130, 134, 138, 141, 143, 145, 147, 149, 151, 153, 155, 157, 159, 161, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185, 185},
  },
  {
    {0, 23, 34, 42, 49, 54, 59, 63, 67, 70, 73, 76, 79, 81, 83, 85, 87, 89, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99},
    {99, 108, 113, 117, 121, 124, 127, 130, 132, 134, 136, 138, 140, 142, 144, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164, 165, 166, 167, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168, 168},
  },
};
/* v1429: independent progressive VC-1 Advanced and WMV3 Main I/P encoder.
 * Original algorithms MPL-2.0; numeric VLC/transform data are normative (SMPTE 421M).
 * No external codec runtime. 8-bit planar 4:2:0. */
enum { CATS_VC1_SEARCH_QPEL = 32 };
typedef struct {
  unsigned width, height, quantiser, fps_num, fps_den, gop, repeat_threshold, motion_range;
} cats_vc1_config;
typedef struct {
  size_t frames, bytes, i_frames, repeat_frames, ac_symbols, escape_symbols, p_frames, skipped_mbs, residual_mbs, motion_mbs;
  unsigned max_quantiser;
} cats_vc1_stats;
static inline size_t cats_vc1_frame_bytes(const cats_vc1_config *c)
{
  if (!c || c->width < 2 || c->height < 2||c->width>1920||c->height>1088||(c->width&1)||(c->height&1)||!c->quantiser||c->quantiser>31||!c->fps_num||!c->fps_den||c->fps_num>1000000||c->fps_den>1000000||c->fps_num<c->fps_den||(uint64_t)c->fps_num>60ull * c->fps_den||!c->gop||c->gop>10000||c->repeat_threshold>255||((c->motion_range&CATS_VC1_SEARCH_QPEL)?(c->motion_range<33||c->motion_range>48) : (c->motion_range > 16 || (c->motion_range & 1))))return 0;
  return (size_t)c->width * c->height * 3 / 2;
}
static const int8_t cats_vc1__matrix[8][8] = {
  {12, 12, 12, 12, 12, 12, 12, 12}, {16, 15, 9, 4, -4, -9, -15, -16},
  {16, 6, -6, -16, -16, -6, 6, 16}, {15, -4, -16, -9, 9, 16, 4, -15},
  {12, -12, -12, 12, 12, -12, -12, 12}, {9, -16, 4, 15, -15, -4, 16, -9},
  {6, -16, 16, -6, -6, 16, -16, 6}, {4, -9, 15, -16, 16, -15, 9, -4}
};
static const uint8_t cats_vc1__dcscale[32] = {0, 2, 4, 8, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18, 19, 19, 20, 20, 21, 21};
/* Invert the normative transform matrix, rather than using a mismatched DCT.
 * Decoder synthesizes M^T C M / 1024, with intermediate integer rounding. */
static inline void cats_vc1__basis(double basis[8][8])
{
  double a[8][16];
  for (unsigned r = 0; r < 8; r++)for (unsigned x = 0; x < 16; x++)a[r][x] = x < 8 ? cats_vc1__matrix[x][r] : (x - 8 == r ? 1. : 0.);
  for (unsigned k = 0; k < 8; k++) {
    unsigned p = k;
    for (unsigned j = k + 1; j < 8; j++)if (fabs(a[j][k]) > fabs(a[p][k]))p = j;
    for (unsigned j = 0; j < 16; j++) {
      double t = a[p][j];
      a[p][j] = a[k][j];
      a[k][j] = t;
    }
    double d = a[k][k];
    for (unsigned j = 0; j < 16; j++)a[k][j] /= d;
    for (unsigned r = 0; r < 8; r++)if (r != k) {
        d = a[r][k];
        for (unsigned j = 0; j < 16; j++)a[r][j] -= d * a[k][j];
      }
  }
  for (unsigned r = 0; r < 8; r++)for (unsigned x = 0; x < 8; x++)basis[r][x] = 32 * a[r][x + 8];
}
static inline void cats_vc1__dc(cats_mpeg_video__bw *b, int v, unsigned chroma, unsigned qp)
{
  unsigned m = qp < 3 ? 3 - qp : 0, mag = (unsigned)abs(v), symbol = (mag + ((1u << m) -1)) >> m;
  if (symbol >= 119)symbol = 119;
  const cats_msvid__vlc *t = chroma ? cats_msvid__dc_c : cats_msvid__dc_y;
  cats_mpeg_video__put(b, t[symbol].bits, t[symbol].code);
  if (symbol == 119) {
    if (mag >= (1u << (8 + m))) {
      b->bad = 1;
      return;
    }
    cats_mpeg_video__put(b, 8 + m, mag);
  } else if (symbol && m)cats_mpeg_video__put(b, m, mag - ((symbol - 1) << m) -1);
  if (mag)cats_mpeg_video__put(b, 1, v < 0);
}
/* Direct high-motion VLCs; escape 3 handles all remaining run/level pairs. */
static inline void cats_vc1__ac(cats_mpeg_video__bw *b, const int16_t *q, unsigned chroma, unsigned qp, unsigned *escaped, cats_vc1_stats *st, int intra)
{
  const cats_vc1__rl *t = chroma ? cats_vc1__rl1 : cats_vc1__rl0;
  unsigned end = 63;
  int prev = intra ? 0 : -1;
  while (end && !q[end])end--;
  for (unsigned j = intra ? 1 : 0; j <= end; j++)if (q[j]) {
      unsigned run = j - prev - 1, lev = (unsigned)abs(q[j]), last = j == end;
      const cats_vc1__rl *hit = NULL;
      const uint16_t *first = cats_vc1__rlstart[chroma][last];
      unsigned idx = first[run] + lev - 1;
      if (idx < first[run + 1])hit = t + idx;
      if (hit) {
        cats_mpeg_video__put(b, hit->bits, hit->code);
        cats_mpeg_video__put(b, 1, q[j] < 0);
      } else {
        cats_mpeg_video__put(b, 9, chroma ? 0x169 : 0x4a);
        cats_mpeg_video__put(b, 2, 0);
        cats_mpeg_video__put(b, 1, last);
        if (!*escaped) {
          if (qp < 8) {
            cats_mpeg_video__put(b, 3, 0);
            cats_mpeg_video__put(b, 2, 2);
          } else cats_mpeg_video__put(b, 6, 0);
          cats_mpeg_video__put(b, 2, 3);
          *escaped = 1;
        }
        cats_mpeg_video__put(b, 6, run);
        cats_mpeg_video__put(b, 1, q[j] < 0);
        cats_mpeg_video__put(b, qp < 8 ? 10 : 8, lev);
        st->escape_symbols++;
      }
      st->ac_symbols++;
      prev = j;
    }
}
static inline void cats_vc1__quant(const uint8_t *src, const uint8_t *ref, unsigned stride, int center, double basis[8][8], unsigned qp, int intra, int16_t q[64])
{
  double tmp[8][8], coef[64];
  unsigned dc = cats_vc1__dcscale[qp];
  for (unsigned y = 0; y < 8; y++)for (unsigned u = 0; u < 8; u++) {
      double s = 0;
      for (unsigned x = 0; x < 8; x++)s += basis[u][x] * (src[y * stride + x] - (ref ? ref[y * stride + x] : center));
      tmp[y][u] = s;
    }
  for (unsigned v = 0; v < 8; v++)for (unsigned u = 0; u < 8; u++) {
      double s = 0;
      for (unsigned y = 0; y < 8; y++)s += basis[v][y] * tmp[y][u];
      coef[v * 8 + u] = s;
    }
  for (unsigned i = 0; i < 64; i++) {
    double a = coef[(intra ? cats_msvid__scan_i : cats_msvid__scan_p)[i]];
    int v = (int)floor(fabs(a) / (i || !intra ? 2 * qp : dc) +0.5);
    unsigned lim = i || !intra ? (qp < 8 ? 1023 : 255) : 1023;
    if ((unsigned)v > lim)v = (int)lim;
    q[i] = (int16_t)(a < 0 ? -v : v);
  }
}
/* Integer inverse-transform reconstruction keeps the predictive reference in
 * decoder sample space; avoid implementation-defined right shift of negatives. */
static inline int cats_vc1__roundshift(int a, unsigned n)
{
  return a >= 0 ? a / (1 << n) : -((-a + (1 << n) -1) / (1 << n));
}
static inline void cats_vc1__recon(const int16_t *q, uint8_t *dst, const uint8_t *ref, unsigned stride, int center, unsigned qp, int intra)
{
  int coef[64] = {0}, tmp[8][8];
  const uint8_t *scan = intra ? cats_msvid__scan_i : cats_msvid__scan_p;
  for (unsigned i = 0; i < 64; i++)coef[scan[i]] = q[i] * (i || !intra ? 2 * qp : cats_vc1__dcscale[qp]);
  for (unsigned v = 0; v < 8; v++)for (unsigned x = 0; x < 8; x++) {
      int a = 4;
      for (unsigned u = 0; u < 8; u++)a += cats_vc1__matrix[u][x] * coef[v * 8 + u];
      tmp[v][x] = cats_vc1__roundshift(a, 3);
    }
  for (unsigned y = 0; y < 8; y++)for (unsigned x = 0; x < 8; x++) {
      int a = 64 + (y >= 4);
      for (unsigned v = 0; v < 8; v++)a += cats_vc1__matrix[v][y] * tmp[v][x];
      a = cats_vc1__roundshift(a, 7) + (ref ? ref[y * stride + x] : center);
      dst[y * stride + x] = (uint8_t)(a < 0 ? 0 : a > 255 ? 255 : a);
    }
}
static inline void cats_vc1__padbits(cats_mpeg_video__bw *b)
{
  cats_mpeg_video__put(b, (unsigned)((8 - b->bits % 8) % 8), 0);
}
static inline void cats_vc1__unit(cats_msvid__buf *out, unsigned type, cats_mpeg_video__bw *b)
{
  uint8_t start[4] = {0, 0, 1, (uint8_t)type};
  unsigned zeros = 0;
  cats_vc1__padbits(b);
  if (b->bad) {
    out->bad = 1;
    return;
  }
  cats_msvid__append(out, start, 4);
  for (size_t i = 0; i < b->bits / 8; i++) {
    uint8_t v = b->p[i];
    if (zeros >= 2 && v <= 3) {
      uint8_t esc = 3;
      cats_msvid__append(out, &esc, 1);
      zeros = 0;
    }
    cats_msvid__append(out, &v, 1);
    zeros = v ? 0 : zeros + 1;
  }
  b->bits = 0;
}
static inline void cats_vc1__sequence(cats_msvid__buf *out, cats_mpeg_video__bw *b, const cats_vc1_config *c)
{
  cats_mpeg_video__put(b, 2, 3);
  cats_mpeg_video__put(b, 3, 4);
  cats_mpeg_video__put(b, 2, 1);
  cats_mpeg_video__put(b, 3, 7);
  cats_mpeg_video__put(b, 5, 31);
  cats_mpeg_video__put(b, 1, 0);
  cats_mpeg_video__put(b, 12, c->width / 2 - 1);
  cats_mpeg_video__put(b, 12, c->height / 2 - 1);
  cats_mpeg_video__put(b, 4, 0);
  cats_mpeg_video__put(b, 1, 1);
  cats_mpeg_video__put(b, 1, 0);
  cats_mpeg_video__put(b, 1, 1);
  cats_mpeg_video__put(b, 14, c->width - 1);
  cats_mpeg_video__put(b, 14, c->height - 1);
  cats_mpeg_video__put(b, 1, 1);
  cats_mpeg_video__put(b, 4, 1);
  cats_mpeg_video__put(b, 1, 1);
  unsigned fps = (unsigned)(((uint64_t)c->fps_num * 32 + c->fps_den / 2) / c->fps_den);
  if (!fps)fps = 1;
  static const unsigned nr[7] = {24, 25, 30, 50, 60, 48, 72};
  unsigned match = 0, den = 0;
  for (unsigned i = 0; i < 7; i++)for (unsigned d = 1000; d <= 1001; d++)if ((uint64_t)c->fps_num * d == (uint64_t)nr[i] * 1000 * c->fps_den) {
        match = i + 1;
        den = d - 999;
      }
  if (match) {
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 8, match);
    cats_mpeg_video__put(b, 4, den);
  } else {
    cats_mpeg_video__put(b, 1, 1);
    cats_mpeg_video__put(b, 16, fps - 1);
  }
  cats_mpeg_video__put(b, 1, 0);
  cats_mpeg_video__put(b, 1, 0);
  cats_vc1__unit(out, 0x0f, b);
  /* closed entry, uniform quantizer, no optional filtering/overlap. */
  cats_mpeg_video__put(b, 2, 1);
  cats_mpeg_video__put(b, 3, 0);
  cats_mpeg_video__put(b, 1, 1);
  cats_mpeg_video__put(b, 5, 0);
  cats_mpeg_video__put(b, 2, 3);
  cats_mpeg_video__put(b, 3, 0);
  cats_vc1__unit(out, 0x0e, b);
}
static inline int cats_vc1__picture(cats_mpeg_video__bw *b, const uint8_t *src, uint8_t *rec, unsigned w, unsigned h, const cats_vc1_config *c, int adv, double basis[8][8], cats_vc1_stats *st)
{
  unsigned mw = w / 16, mh = h / 16, ls = 2 * mw + 1, cs = mw + 1, qp = c->quantiser, esc = 0;
  size_t ln = (size_t)ls * (2 * mh + 1), cn = (size_t)cs * (mh + 1);
  uint8_t *coded = (uint8_t*)calloc(ln, 1);
  int16_t *dc = (int16_t*)calloc(ln + 2 * cn, sizeof(*dc));
  if (!coded || !dc) {
    free(coded);
    free(dc);
    return -2;
  }
  if (!adv) {
    unsigned base = (1024 + cats_vc1__dcscale[qp] / 2) / cats_vc1__dcscale[qp];
    for (size_t i = 0; i < ln + 2 * cn; i++)dc[i] = (int16_t)base;
    cats_mpeg_video__put(b, 3, 0);
    cats_mpeg_video__put(b, 7, 0);
  } else {
    cats_mpeg_video__put(b, 3, 6);
    cats_mpeg_video__put(b, 1, 1);
  }
  cats_mpeg_video__put(b, 5, qp);
  if (qp < 9)cats_mpeg_video__put(b, 1, 0);
  if (adv)cats_mpeg_video__put(b, 5, 0); /* invert 0, RAW imode */
  cats_mpeg_video__put(b, 2, 2);
  cats_mpeg_video__put(b, 2, 2);
  cats_mpeg_video__put(b, 1, 0); /* high motion AC sets, DC table 0 */
  for (unsigned my = 0; my < mh && !b->bad; my++)for (unsigned mx = 0; mx < mw && !b->bad; mx++) {
      int16_t q[6][64];
      unsigned cbp = 0, wire = 0;
      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3, stride = ch ? w / 2 : w;
        size_t pos = cats_mpeg4__plane_offset(ch, w, h) + (size_t)cats_mpeg4__block_y(k, my) * stride + cats_mpeg4__block_x(k, mx);
        cats_vc1__quant(src + pos, NULL, stride, adv ? 128 : 0, basis, qp, 1, q[k]);
        if (rec)cats_vc1__recon(q[k], rec + pos, NULL, stride, adv ? 128 : 0, qp, 1);
        unsigned val = 0;
        for (unsigned j = 1; j < 64; j++)if (q[k][j]) {
            val = 1;
            break;
          }
        cbp |= val << (5 - k);
        if (k < 4) {
          size_t i = (size_t)(2 * my + k / 2 + 1) * ls + 2 * mx + k % 2 + 1;
          unsigned pred = coded[i - ls - 1] == coded[i - ls] ? coded[i - 1] : coded[i - ls];
          coded[i] = (uint8_t)val;
          val ^= pred;
        }
        wire |= val << (5 - k);
      }
      cats_mpeg_video__put(b, cats_msvid__mb_i[wire].bits, cats_msvid__mb_i[wire].code);
      cats_mpeg_video__put(b, 1, 0);
      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3, ds = ch ? cs : ls;
        size_t i = ch ? ln + (ch - 1) * cn + (size_t)(my + 1) * ds + mx + 1 : (size_t)(2 * my + k / 2 + 1) * ds + 2 * mx + k % 2 + 1;
        int a = dc[i - ds], bb = dc[i - ds - 1], cc = dc[i - 1], pred;
        int top = my || k == 2 || k == 3, left = mx || k == 1 || k == 3;
        if (adv)pred = left && (!top || abs(a - bb) <= abs(bb - cc)) ? cc : top ? a : 0;
        else pred = abs(a - bb) <= abs(bb - cc) ? cc : a;
        cats_vc1__dc(b, q[k][0] - pred, ch != 0, qp);
        dc[i] = q[k][0];
        if (cbp & (32u >> k))cats_vc1__ac(b, q[k], ch != 0, qp, &esc, st, 1);
      }
    }
  /* Trailing zero byte ensures the final macroblock is not read at EOF. */
  cats_vc1__padbits(b);
  cats_mpeg_video__put(b, 8, 0);
  free(coded);
  free(dc);
  return b->bad ? -2 : 0;
}
/* Progressive 1MV: full-pixel search on an even-luma grid (integer chroma).
 * Median prediction and hybrid selector are coded in decoder order. */
static inline int cats_vc1__med(int a, int b, int c)
{
  return a > b ? (b > c ? b : a > c ? c : a) : (a > c ? a : b > c ? c : b);
}
static inline unsigned cats_vc1__sad(const uint8_t *a, const uint8_t *b, unsigned stride)
{
  unsigned cost = 0;
  for (unsigned y = 0; y < 16; y++)for (unsigned x = 0; x < 16; x++)cost += (unsigned)abs((int)a[y * stride + x] - b[y * stride + x]);
  return cost;
}
static const uint8_t cats_vc1__cbpc[64] = {0, 6, 15, 13, 13, 11, 3, 13, 5, 8, 49, 10, 12, 114, 102, 119, 1, 54, 96, 8, 10, 111, 5, 15, 12, 10, 2, 12, 13, 115, 53, 63, 1, 7, 1, 7, 14, 12, 4, 14, 1, 9, 97, 11, 7, 58, 52, 62, 4, 103, 1, 9, 11, 56, 101, 118, 4, 110, 100, 30, 2, 5, 4, 3};
static const uint8_t cats_vc1__cbpb[64] = {13, 13, 7, 13, 7, 13, 13, 12, 6, 13, 7, 12, 6, 8, 8, 8, 5, 7, 8, 12, 6, 8, 13, 12, 7, 13, 13, 12, 6, 8, 7, 7, 6, 13, 8, 12, 7, 13, 13, 12, 7, 13, 8, 12, 5, 7, 7, 7, 6, 8, 13, 12, 6, 7, 8, 8, 5, 8, 8, 6, 3, 3, 3, 2};
/* v1442: four-tap quarter-sample luma and FASTUVMC bilinear chroma.
 * Filter coefficients and rounding are VC-1 wire-format constants. */
static const int8_t cats_vc1__qfilter[4][4] = {{0, 1, 0, 0}, {-4, 53, 18, -3}, {-1, 9, 9, -1}, {-3, 18, 53, -4}};
static inline unsigned cats_vc1__qsample(const uint8_t *p, unsigned stride, unsigned w, unsigned h, int x, int y)
{
  if (x < 0)x = 0;
  else if (x >= (int)w)x = (int)w - 1;
  if (y < 0)y = 0;
  else if (y >= (int)h)y = (int)h - 1;
  return p[(size_t)y * stride + (unsigned)x];
}
static inline uint8_t cats_vc1__qpel(const uint8_t *p, unsigned stride, unsigned w, unsigned h, int x, int y, int dx, int dy, int rnd)
{
  int ix = cats_vc1__roundshift(dx, 2), iy = cats_vc1__roundshift(dy, 2);
  unsigned fx = (unsigned)(dx - 4 * ix), fy = (unsigned)(dy - 4 * iy);
  x += ix;
  y += iy;
  int v = 0;
  if (!fx && !fy)return (uint8_t)cats_vc1__qsample(p, stride, w, h, x, y);
  if (fx && fy) {
    unsigned sh = (fx == 2 ? 1u : 5u) + (fy == 2 ? 1u : 5u);
    sh /= 2;
    for (unsigned i = 0; i < 4; i++) {
      int a = 0;
      for (unsigned j = 0; j < 4; j++)a += cats_vc1__qfilter[fy][j] * (int)cats_vc1__qsample(p, stride, w, h, x + (int)i - 1, y + (int)j - 1);
      v += cats_vc1__qfilter[fx][i] * cats_vc1__roundshift(a + (1 << (sh - 1)) + rnd - 1, sh);
    }
    v = cats_vc1__roundshift(v + 64 - rnd, 7);
  } else {
    unsigned f = fx ? fx : fy, sh = f == 2 ? 4u : 6u;
    for (unsigned i = 0; i < 4; i++)v += cats_vc1__qfilter[f][i] * (int)cats_vc1__qsample(p, stride, w, h, x + (fx ? (int)i - 1 : 0), y + (fy ? (int)i - 1 : 0));
    v = cats_vc1__roundshift(v + (1 << (sh - 1)) - (fx ? rnd : 1 - rnd), sh);
  }
  return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}
static inline int cats_vc1__uvmv(int d)
{
  int q = cats_vc1__roundshift(d + (((unsigned)d & 3u) == 3u), 1);
  return q % 2 ? q + (q < 0 ? 1 : -1) : q;
}
static inline uint8_t cats_vc1__uvpel(const uint8_t *p, unsigned stride, unsigned w, unsigned h, int x, int y, int dx, int dy, int rnd)
{
  int ix = cats_vc1__roundshift(dx, 2), iy = cats_vc1__roundshift(dy, 2);
  unsigned fx = (unsigned)(dx - 4 * ix), fy = (unsigned)(dy - 4 * iy);
  x += ix;
  y += iy;
  unsigned a = cats_vc1__qsample(p, stride, w, h, x, y), b = cats_vc1__qsample(p, stride, w, h, x + 1, y), c = cats_vc1__qsample(p, stride, w, h, x, y + 1), d = cats_vc1__qsample(p, stride, w, h, x + 1, y + 1);
  return (uint8_t)(((4 - fx) * (4 - fy) * a + fx * (4 - fy) * b + (4 - fx) * fy * c + fx * fy * d + 8u-(unsigned)rnd) / 16);
}
static inline unsigned cats_vc1__qsad(const uint8_t *src, const uint8_t *ref, unsigned stride, unsigned w, unsigned h, unsigned x, unsigned y, int dx, int dy, int rnd)
{
  unsigned cost = 0;
  for (unsigned j = 0; j < 16; j++)for (unsigned i = 0; i < 16; i++)cost += (unsigned)abs((int)src[(size_t)(y + j) * stride + x + i] - cats_vc1__qpel(ref, stride, w, h, (int)(x + i), (int)(y + j), dx, dy, rnd));
  return cost;
}
static inline int cats_vc1__qinside(unsigned x, unsigned y, unsigned w, unsigned h, int dx, int dy, int radius)
{
  return abs(dx) <= radius && abs(dy) <= radius&&(int)x*4+dx>=0 && (int)y * 4 + dy >= 0 && (int)(x + 15) * 4 + dx < (int)w * 4 && (int)(y + 15) * 4 + dy < (int)h * 4;
}
static inline int cats_vc1__p_picture_rnd(cats_mpeg_video__bw *b, const uint8_t *src, const uint8_t *ref, uint8_t *rec, unsigned w, unsigned h, const cats_vc1_config *c, int adv, int repeat, double basis[8][8], cats_vc1_stats *st, int rnd)
{
  unsigned qp = c->quantiser, esc = 0, mw = w / 16, mh = h / 16;
  int8_t *mv = (int8_t*)calloc((size_t)mw * mh * 2, 1);
  if (!mv)return -2;
  int frac = (c->motion_range & CATS_VC1_SEARCH_QPEL) != 0, scale = frac ? 4 : 1;
  if (adv) {
    cats_mpeg_video__put(b, 1, 0);
    cats_mpeg_video__put(b, 1, 1);
    rnd = 1;
  } else cats_mpeg_video__put(b, 3, 1);
  cats_mpeg_video__put(b, 5, qp);
  if (qp < 9)cats_mpeg_video__put(b, 1, 0);
  cats_mpeg_video__put(b, qp > 12 ? 2 : 1, 1); /* 1MV */
  cats_mpeg_video__put(b, 5, 0); /* RAW skip plane */
  cats_mpeg_video__put(b, 4, 0); /* MV and CBP table 0 */
  cats_mpeg_video__put(b, 2, 2);
  cats_mpeg_video__put(b, 1, 0); /* AC set 1, DC 0 */
  for (unsigned my = 0; my < h / 16 && !b->bad; my++)for (unsigned mx = 0; mx < w / 16 && !b->bad; mx++) {
      int16_t q[6][64];
      unsigned cbp = 0;
      size_t pos[6], rp[6];
      unsigned stride[6];
      uint8_t pred[6][64], block[64];
      size_t mi = ((size_t)my * mw + mx) * 2;
      int dx = 0, dy = 0, px = 0, py = 0, ax = 0, ay = 0, cx = 0, cy = 0, bx = 0, by = 0, hybrid = 0, selector = 0;
      if (my) {
        ax = mv[mi - 2 * mw];
        ay = mv[mi - 2 * mw + 1];
        if (mw > 1) {
          size_t bi = mx + 1 < mw ? mi - 2 * mw + 2 : mi - 2 * mw - 2;
          bx = mv[bi];
          by = mv[bi + 1];
        }
      }
      if (mx) {
        cx = mv[mi - 2];
        cy = mv[mi - 1];
      }
      if (my && (mw > 1 || mx)) {
        px = cats_vc1__med(ax, bx, cx);
        py = cats_vc1__med(ay, by, cy);
      } else if (my) {
        px = ax;
        py = ay;
      } else if (mx) {
        px = cx;
        py = cy;
      }
      /* At the outer edge, pullback is measured relative to 16-pixel MBs. */
      if (px < (-(int)mx * 16 - 15) * scale)px = (-(int)mx * 16 - 15) * scale;
      if (py < (-(int)my * 16 - 15) * scale)py = (-(int)my * 16 - 15) * scale;
      if (px > ((int)(mw - mx) * 16 - 1) * scale)px = ((int)(mw - mx) * 16 - 1) * scale;
      if (py > ((int)(mh - my) * 16 - 1) * scale)py = ((int)(mh - my) * 16 - 1) * scale;
      if (!repeat && c->motion_range && mx * 16 + 16 <= c->width && my * 16 + 16 <= c->height) {
        size_t base = (size_t)my * 16 * w + mx * 16;
        unsigned best = cats_vc1__sad(src + base, ref + base, w);
        int r = (int)(c->motion_range & 31u);
        for (int yy = -(r & ~1); yy <= r; yy += 2)for (int xx = -(r & ~1); xx <= r; xx += 2) {
            if ((!xx && !yy) || (int)mx * 16 + xx < 0 || (int)my * 16 + yy < 0||(int)mx * 16+xx+16>(int)c->width||(int)my * 16+yy+16>(int)c->height)continue;
            const uint8_t *pr = ref + (size_t)((ptrdiff_t)base + (ptrdiff_t)yy * w + xx);
            unsigned cost = cats_vc1__sad(src + base, pr, w) +2 * qp * (unsigned)(abs(xx) + abs(yy) +2);
            if (cost < best) {
              best = cost;
              dx = xx;
              dy = yy;
            }
          }
        if (frac) {
          dx *= 4;
          dy *= 4;
          int radius = r * 4;
          /* Hierarchical refinement around the measured even-pixel winner. */
          for (int step = 4; step; step /= 2) {
            int cx0 = dx, cy0 = dy;
            for (int yy = -step; yy <= step; yy += step)for (int xx = -step; xx <= step; xx += step) {
                int u = cx0 + xx, v = cy0 + yy;
                if ((!xx && !yy) || !cats_vc1__qinside(mx * 16, my * 16, c->width, c->height, u, v, radius))continue;
                unsigned cost = cats_vc1__qsad(src, ref, w, adv ? c->width : w, adv ? c->height : h, mx * 16, my * 16, u, v, rnd) + ((u || v) ? qp * (unsigned)(abs(u) + abs(v) +8) / 2 : 0);
                if (cost < best) {
                  best = cost;
                  dx = u;
                  dy = v;
                }
              }
          }
        }
      }
      if (my && mx && (abs(px - ax) + abs(py - ay) > 8 * scale || abs(px - cx) + abs(py - cy) > 8 * scale)) {
        hybrid = 1;
        selector = abs(dx - ax) + abs(dy - ay) < abs(dx - cx) + abs(dy - cy);
        px = selector ? ax : cx;
        py = selector ? ay : cy;
      }
      mv[mi] = (int8_t)dx;
      mv[mi + 1] = (int8_t)dy;
      if (dx || dy)st->motion_mbs++;
#ifdef CATS_VC1_TEST_MV
      CATS_VC1_TEST_MV(dx * (4 / scale), dy * (4 / scale));
#endif

      for (unsigned k = 0; k < 6; k++) {
        unsigned ch = k < 4 ? 0 : k - 3;
        stride[k] = ch ? w / 2 : w;
        pos[k] = cats_mpeg4__plane_offset(ch, w, h) + (size_t)cats_mpeg4__block_y(k, my) * stride[k] + cats_mpeg4__block_x(k, mx);
        if (frac) {
          const uint8_t *plane = ref + cats_mpeg4__plane_offset(ch, w, h);
          int bx0 = (int)cats_mpeg4__block_x(k, mx), by0 = (int)cats_mpeg4__block_y(k, my);
          unsigned pw = adv ? (ch ? c->width / 2 : c->width) : stride[k], ph = adv ? (ch ? c->height / 2 : c->height) : (ch ? h / 2 : h);
          for (unsigned j = 0; j < 8; j++)for (unsigned i = 0; i < 8; i++) {
              block[j * 8 + i] = src[pos[k] + (size_t)j * stride[k] + i];
              /* Zero motion retains padded reference samples, including partial MBs. */
              pred[k][j * 8 + i] = (!dx && !dy) ? ref[pos[k] + (size_t)j * stride[k] + i] : ch ? cats_vc1__uvpel(plane, stride[k], pw, ph, bx0 + (int)i, by0 + (int)j, cats_vc1__uvmv(dx), cats_vc1__uvmv(dy), rnd) : cats_vc1__qpel(plane, stride[k], pw, ph, bx0 + (int)i, by0 + (int)j, dx, dy, rnd);
            }
          if (repeat)memset(q[k], 0, sizeof(q[k]));
          else cats_vc1__quant(block, pred[k], 8, 0, basis, qp, 0, q[k]);
        } else {
          rp[k] = (size_t)((ptrdiff_t)pos[k] + (ptrdiff_t)(dy / (ch ? 2 : 1)) * stride[k] + dx / (ch ? 2 : 1));
          if (repeat)memset(q[k], 0, sizeof(q[k]));
          else cats_vc1__quant(src + pos[k], ref + rp[k], stride[k], 0, basis, qp, 0, q[k]);
        }
        for (unsigned j = 0; j < 64; j++)if (q[k][j]) {
            cbp |= 32u >> k;
            break;
          }
      }
      int ddx = (dx - px) * (4 / scale), ddy = (dy - py) * (4 / scale), skip = !cbp && !ddx && !ddy;
      cats_mpeg_video__put(b, 1, skip);
      if (!skip) {
        if (ddx || ddy) {
          cats_mpeg_video__put(b, cbp ? 9 : 13, cbp ? 447 : 294);
          cats_mpeg_video__put(b, 9, (unsigned)ddx & 511);
          cats_mpeg_video__put(b, 8, (unsigned)ddy & 255);
        } else cats_mpeg_video__put(b, 3, 2);
      }
      if (hybrid)cats_mpeg_video__put(b, 1, selector);
      if (cbp) {
        cats_mpeg_video__put(b, cats_vc1__cbpb[cbp], cats_vc1__cbpc[cbp]);
        st->residual_mbs++;
      } else if (skip)st->skipped_mbs++;
      for (unsigned k = 0; k < 6; k++) {
        if (cbp & (32u >> k))cats_vc1__ac(b, q[k], 1, qp, &esc, st, 0);
        if (frac) {
          if (cbp & (32u >> k))cats_vc1__recon(q[k], block, pred[k], 8, 0, qp, 0);
          else memcpy(block, pred[k], 64);
          for (unsigned y = 0; y < 8; y++)memcpy(rec + pos[k] + (size_t)y * stride[k], block + 8 * y, 8);
        } else if (cbp & (32u >> k))cats_vc1__recon(q[k], rec + pos[k], ref + rp[k], stride[k], 0, qp, 0);
        else for (unsigned y = 0; y < 8; y++)memcpy(rec + pos[k] + y * stride[k], ref + rp[k] + y * stride[k], 8);
      }
    }
  cats_vc1__padbits(b);
  cats_mpeg_video__put(b, 8, 0);
  free(mv);
  return b->bad ? -2 : 0;
}
/* Historical internal test entry: first P after I uses RND=0 for Main. */
static inline int cats_vc1__p_picture(cats_mpeg_video__bw *b, const uint8_t *src, const uint8_t *ref, uint8_t *rec, unsigned w, unsigned h, const cats_vc1_config *c, int adv, int repeat, double basis[8][8], cats_vc1_stats *st)
{
  return cats_vc1__p_picture_rnd(b, src, ref, rec, w, h, c, adv, repeat, basis, st, adv ? 1 : 0);
}
static inline int cats_vc1__repeat(const uint8_t *a, const uint8_t *p, size_t n, unsigned threshold)
{
  for (size_t i = 0; i < n; i++)if (abs((int)a[i] - p[i]) > (int)threshold)return 0;
  return 1;
}
/* v1435: native measured VC-1/WMV3 rate control. Original algorithms MPL-2.0.
 * File budget includes ES sequence/end, AVI chunks/index, or fixed ASF packets. */
typedef struct {
  unsigned target_bps, min_qp, max_qp;
  uint64_t burst_bytes, max_frame_bytes;
  unsigned asf_packet_bytes;
} cats_vc1_rate_config;
typedef struct {
  uint64_t budget_bytes, wire_bytes, peak_frame_bytes, qp_sum;
  size_t trials, coded_frames;
  unsigned min_qp, max_qp, passes;
} cats_vc1_rate_stats;
typedef struct {
  const cats_vc1_rate_config *cfg;
  cats_vc1_rate_stats st;
  uint64_t used;
  unsigned floor, format;
  uint8_t *trace;
} cats_vc1__rate;
/* n<=1e6, bps<=1e9, fps terms<=1e6 and fps>=1 by public validation. */
static inline uint64_t cats_vc1__budget(size_t n, unsigned bps, const cats_vc1_config *c)
{
  uint64_t a = (uint64_t)n * bps, d = 8ull * c->fps_num;
  return (a / d) * c->fps_den + (a % d) * c->fps_den / d;
}
static inline uint64_t cats_vc1__wire(const cats_mpeg_video__bw *b, unsigned format, unsigned packet_bytes)
{
  uint64_t n = (uint64_t)(b->bits / 8) + (b->bits % 8 != 0);
  if (format == 1)return n + 24 + (n & 1); /* AVI chunk header + pad + idx1 entry */
  if (format == 2) {
    unsigned pkt = packet_bytes ? packet_bytes : 3200; /* ASF fixed packets */
    return ((n + pkt - 29) / (pkt - 28)) * pkt;
  }
  unsigned zeros = 0;
  uint64_t count = 4;
  for (size_t i = 0; i < (size_t)n; i++) {
    unsigned v = b->p[i];
    if (zeros >= 2 && v <= 3) {
      count++;
      zeros = 0;
    }
    count++;
    zeros = v ? 0 : zeros + 1;
  }
  return count;
}
static inline int cats_vc1__candidate(cats_mpeg_video__bw *b, const uint8_t *pad, const uint8_t *ref, uint8_t *rec, unsigned w, unsigned h, const cats_vc1_config *c, unsigned fmt, int intra, int repeat, double basis[8][8], cats_vc1_stats *st, unsigned qp, int rnd)
{
  cats_vc1_config q = *c;
  q.quantiser = qp;
  b->bits = 0;
  if (!fmt && repeat) {
    cats_mpeg_video__put(b, 4, 15);
    return b->bad ? -2 : 0;
  }
  return intra ? cats_vc1__picture(b, pad, rec, w, h, &q, !fmt, basis, st) : cats_vc1__p_picture_rnd(b, pad, ref, rec, w, h, &q, !fmt, repeat, basis, st, rnd);
}
/* Trial reconstruction never becomes a reference until the chosen picture is
 * re-encoded and committed by the caller. Trial statistics are discarded. */
static inline int cats_vc1__select(cats_vc1__rate *r, cats_mpeg_video__bw *b, const uint8_t *pad, const uint8_t *ref, uint8_t *rec, unsigned w, unsigned h, const cats_vc1_config *c, int intra, int repeat, double basis[8][8], cats_vc1_stats *st, size_t f, size_t frames)
{
  int rnd = r->format ? !(f % c->gop & 1u) : 1;
  uint64_t prefix = cats_vc1__budget(f + 1, r->cfg->target_bps, c), total = r->st.budget_bytes;
  if (prefix >= total || r->cfg->burst_bytes >= total - prefix)prefix = total;
  else prefix += r->cfg->burst_bytes;
  if (r->used >= prefix)return -4;
  uint64_t hard = prefix - r->used;
  if (r->cfg->max_frame_bytes && hard > r->cfg->max_frame_bytes)hard = r->cfg->max_frame_bytes;
  size_t keys = (frames - 1) / c->gop + 1 - (f + c->gop - 1) / c->gop;
  uint64_t soft = (total - r->used) * (intra ? 3u : 1u) / (frames - f + 2 * keys);
  if (soft > hard || f + 1 == frames)soft = hard;
  /* Search actual serialized sizes. The endpoint/binary path is fast; a
   * nonmonotonic fallback scans every candidate if neither endpoint fits. */
  unsigned lo = r->floor, hi = r->cfg->max_qp, chosen = 0;
  uint64_t sizes[32] = {0};
  cats_vc1_stats tmp = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  if (!r->format && repeat) {
    if (cats_vc1__candidate(b, pad, ref, rec, w, h, c, 0, intra, repeat, basis, &tmp, lo, rnd))return -2;
    uint64_t n = cats_vc1__wire(b, 0, 0);
    if (n > hard)return -4;
    r->used += n;
    if (n > r->st.peak_frame_bytes)r->st.peak_frame_bytes = n;
    if (r->trace)r->trace[f] = 0;
    return 0;
  }
#define CATS_VC1_MEASURE(Q) do { unsigned cats_q_=(Q); if(!sizes[cats_q_]) { memset(&tmp,0,sizeof(tmp)); if(cats_vc1__candidate(b,pad,ref,rec,w,h,c,r->format,intra,repeat,basis,&tmp,cats_q_,rnd))return -2; sizes[cats_q_]=cats_vc1__wire(b,r->format,r->cfg->asf_packet_bytes);r->st.trials++; }} while(0)
  CATS_VC1_MEASURE(lo);
  if (sizes[lo] <= soft)chosen = lo;
  else {
    CATS_VC1_MEASURE(hi);
    uint64_t goal = sizes[hi] <= soft ? soft : hard;
    if (sizes[lo] <= goal)chosen = lo;
    else if (sizes[hi] <= goal) {
      unsigned a = lo, bq = hi;
      while (bq - a > 1) {
        unsigned m = a + (bq - a) / 2;
        CATS_VC1_MEASURE(m);
        if (sizes[m] <= goal)bq = m;
        else a = m;
      }
      chosen = bq;
    } else {
      for (unsigned q = lo + 1; q < hi; q++) {
        CATS_VC1_MEASURE(q);
        if (sizes[q] <= hard) {
          chosen = q;
          break;
        }
      }
    }
  }
#undef CATS_VC1_MEASURE
  if (!chosen)return -4;
  if (cats_vc1__candidate(b, pad, ref, rec, w, h, c, r->format, intra, repeat, basis, st, chosen, rnd))return -2;
  r->st.trials++;
  uint64_t n = cats_vc1__wire(b, r->format, r->cfg->asf_packet_bytes);
  if (n != sizes[chosen] || n > hard)return -2;
  r->used += n;
  if (n > r->st.peak_frame_bytes)r->st.peak_frame_bytes = n;
  if (!r->st.coded_frames || chosen < r->st.min_qp)r->st.min_qp = chosen;
  if (chosen > r->st.max_qp)r->st.max_qp = chosen;
  r->st.qp_sum += chosen;
  r->st.coded_frames++;
  if (r->trace)r->trace[f] = (uint8_t)chosen;
  return 0;
}
static inline int cats_vc1__encode(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats, cats_vc1__rate *rate)
{
  size_t fb = cats_vc1_frame_bytes(c);
  if (!fb || !src || !frames || frames > 1000000 || frames > SIZE_MAX / fb || src_bytes != frames * fb || !out || !out_bytes)return -1;
  unsigned w = (c->width + 15) & ~15u, h = (c->height + 15) & ~15u;
  size_t pn = (size_t)w * h * 3 / 2;
  uint8_t *pad = (uint8_t*)malloc(pn),*ref = (uint8_t*)malloc(pn),*rec = (uint8_t*)malloc(pn);
  cats_msvid__buf dst = {NULL, 0, 0, 0};
  cats_mpeg_video__bw b = {NULL, 0, 0, 0};
  cats_vc1_stats st = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  double basis[8][8];
  cats_vc1__basis(basis);
  size_t anchor = 0;
  if (!pad || !ref || !rec) {
    free(pad);
    free(ref);
    free(rec);
    return -2;
  }
  cats_vc1__sequence(&dst, &b, c);
  int rc = -2;
  if (rate)rate->used = dst.n + 4;
  for (size_t f = 0; f < frames && !dst.bad; f++) {
    int intra = f % c->gop == 0, repeat = !intra && cats_vc1__repeat(src + anchor * fb, src + f * fb, fb, c->repeat_threshold);
    if (rate) {
      if (!repeat)cats_mpeg4__pad_frame(pad, src + f * fb, w, h, c->width, c->height);
      int r = cats_vc1__select(rate, &b, pad, ref, rec, w, h, c, intra, repeat, basis, &st, f, frames);
      if (r) {
        rc = r;
        dst.bad = 1;
        break;
      }
    } else if (repeat)cats_mpeg_video__put(&b, 4, 15);
    else {
      cats_mpeg4__pad_frame(pad, src + f * fb, w, h, c->width, c->height);
      int r = intra ? cats_vc1__picture(&b, pad, rec, w, h, c, 1, basis, &st) : cats_vc1__p_picture(&b, pad, ref, rec, w, h, c, 1, 0, basis, &st);
      if (r) {
        dst.bad = 1;
        break;
      }
    }
    if (repeat)st.repeat_frames++;
    else {
      uint8_t *swap = ref;
      ref = rec;
      rec = swap;
      anchor = f;
    }
    if (intra)st.i_frames++;
    else st.p_frames++;
    cats_vc1__unit(&dst, 0x0d, &b);
    st.frames++;
  }
  if (!dst.bad)cats_msvid__append(&dst, "\0\0\1\12", 4);
  free(b.p);
  free(pad);
  free(ref);
  free(rec);
  if (dst.bad) {
    free(dst.p);
    return rc;
  }
  if (rate && dst.n != rate->used) {
    free(dst.p);
    return -2;
  }
  st.bytes = dst.n;
  st.max_quantiser = rate ? rate->st.max_qp : c->quantiser;
  *out = dst.p;
  *out_bytes = dst.n;
  if (stats) * stats = st;
  return 0;
}

/* Main-profile decoder configuration, 32 bits (WMV3 private data). */
static inline void cats_vc1__wmv3_extra(cats_msvid__buf *b)
{
  static const uint8_t extra[4] = {0x4f, 0xf1, 0x80, 0x0d};
  cats_msvid__append(b, extra, 4);
}
static inline int cats_vc1__main_frame(cats_mpeg_video__bw *bw, const uint8_t *src, uint8_t *padded, uint8_t *ref, uint8_t *rec, unsigned w, unsigned h, const cats_vc1_config *c, int intra, int repeat, double basis[8][8], cats_vc1_stats *st, int rnd)
{
  bw->bits = 0;
  cats_mpeg4__pad_frame(padded, src, w, h, c->width, c->height);
  return intra ? cats_vc1__picture(bw, padded, rec, w, h, c, 0, basis, st) : cats_vc1__p_picture_rnd(bw, padded, ref, rec, w, h, c, 0, repeat, basis, st, rnd);
}
static inline int cats_vc1__encode_wmv3_avi(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats, cats_vc1__rate *rate)
{
  size_t fb = cats_vc1_frame_bytes(c);
  if (!fb || !src || !frames || frames > 1000000 || frames > SIZE_MAX / fb || src_bytes != frames * fb || !out || !out_bytes)return -1;
  unsigned w = (c->width + 15) & ~15u, h = (c->height + 15) & ~15u;
  size_t pad = (size_t)w * h * 3 / 2;
  uint8_t *padded = (uint8_t*)malloc(pad),*prev = (uint8_t*)malloc(pad),*next = (uint8_t*)malloc(pad);
  cats_msvid__buf b = {NULL, 0, 0, 0}, idx = {NULL, 0, 0, 0};
  cats_vc1_stats st = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  cats_mpeg_video__bw bw = {NULL, 0, 0, 0};
  double basis[8][8];
  cats_vc1__basis(basis);
  size_t anchor = 0;
  int rc = -2;
  if (!padded || !prev || !next)goto done;
  {
    const char *fcc = "WMV3";
    size_t riff = cats_msvid__chunk(&b, "RIFF");
    cats_msvid__append(&b, "AVI ", 4);
    size_t hdrl = cats_msvid__chunk(&b, "LIST");
    cats_msvid__append(&b, "hdrl", 4);
    size_t avih = cats_msvid__chunk(&b, "avih");
    uint64_t us = (1000000ull * c->fps_den + c->fps_num / 2) / c->fps_num;
    if (us > UINT32_MAX)goto done;
    cats_msvid__u32(&b, (uint32_t)us);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 0x10);
    cats_msvid__u32(&b, (uint32_t)frames);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 1);
    size_t avbuf = b.n;
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    for (int j = 0; j < 4; j++)cats_msvid__u32(&b, 0);
    cats_msvid__close(&b, avih);
    size_t strl = cats_msvid__chunk(&b, "LIST");
    cats_msvid__append(&b, "strl", 4);
    size_t strh = cats_msvid__chunk(&b, "strh");
    cats_msvid__append(&b, "vids", 4);
    cats_msvid__append(&b, fcc, 4);
    for (int j = 0; j < 3; j++)cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->fps_den);
    cats_msvid__u32(&b, c->fps_num);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, (uint32_t)frames);
    size_t strbuf = b.n;
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, UINT32_MAX);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->width | (c->height << 16));
    cats_msvid__close(&b, strh);
    size_t strf = cats_msvid__chunk(&b, "strf");
    cats_msvid__u32(&b, 44);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    cats_msvid__u32(&b, 0x180001);
    cats_msvid__append(&b, fcc, 4);
    cats_msvid__u32(&b, (uint32_t)fb);
    for (int j = 0; j < 4; j++)cats_msvid__u32(&b, 0);
    cats_vc1__wmv3_extra(&b);
    cats_msvid__close(&b, strf);
    cats_msvid__close(&b, strl);
    cats_msvid__close(&b, hdrl);
    size_t movi = cats_msvid__chunk(&b, "LIST"), origin = b.n;
    cats_msvid__append(&b, "movi", 4);
    uint32_t maxpacket = 0;
    if (b.bad)goto done;
    if (rate)rate->used = b.n + 8;
    for (size_t f = 0; f < frames; f++) {
      int intra = (f % c->gop) == 0, repeat = !intra && cats_vc1__repeat(src + anchor * fb, src + f * fb, fb, c->repeat_threshold);
      if (rate) {
        cats_mpeg4__pad_frame(padded, src + f * fb, w, h, c->width, c->height);
        int r = cats_vc1__select(rate, &bw, padded, prev, next, w, h, c, intra, repeat, basis, &st, f, frames);
        if (r) {
          rc = r;
          goto done;
        }
      } else if (cats_vc1__main_frame(&bw, src + f * fb, padded, prev, next, w, h, c, intra, repeat, basis, &st, !(f % c->gop & 1u)))goto done;
      if (repeat)st.repeat_frames++;
      else anchor = f;
      uint32_t size = (uint32_t)(bw.bits / 8);
      if (size > maxpacket)maxpacket = size;
      cats_msvid__append(&idx, "00dc", 4);
      cats_msvid__u32(&idx, intra ? 0x10 : 0);
      cats_msvid__u32(&idx, (uint32_t)(b.n - origin));
      cats_msvid__u32(&idx, size);
      size_t chunk = cats_msvid__chunk(&b, "00dc");
      cats_msvid__append(&b, bw.p, size);
      cats_msvid__close(&b, chunk);
      if (b.bad || idx.bad)goto done;
      uint8_t *swap = prev;
      prev = next;
      next = swap;
      st.frames++;
      if (intra)st.i_frames++;
      else st.p_frames++;
    }
    cats_msvid__close(&b, movi);
    size_t ix = cats_msvid__chunk(&b, "idx1");
    cats_msvid__append(&b, idx.p, idx.n);
    cats_msvid__close(&b, ix);
    cats_msvid__patch(&b, avbuf, maxpacket);
    cats_msvid__patch(&b, strbuf, maxpacket);
    cats_msvid__close(&b, riff);
    if (b.bad || (rate && b.n != rate->used))goto done;
    st.max_quantiser = rate ? rate->st.max_qp : c->quantiser;
    st.bytes = b.n;
    *out = b.p;
    *out_bytes = b.n;
    if (stats) * stats = st;
    b.p = NULL;
    rc = 0;
  }
done: free(padded);
  free(prev);
  free(next);
  free(bw.p);
  free(b.p);
  free(idx.p);
  return rc;
}
static inline int cats_vc1__encode_wmv3_asf(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats, cats_vc1__rate *rate)
{
  enum {MAX_PKT = 3200, HEAD = 28, PREROLL = 1000};
  unsigned pkt = rate && rate->cfg->asf_packet_bytes ? rate->cfg->asf_packet_bytes : (unsigned)MAX_PKT;
  size_t fb = cats_vc1_frame_bytes(c);
  if (!fb || !src || !frames || frames > 1000000 || frames > SIZE_MAX / fb || src_bytes != frames * fb || !out || !out_bytes)return -1;
  uint64_t duration = (uint64_t)frames * c->fps_den * 10000000ull / c->fps_num;
  if (duration / 10000 > UINT32_MAX - PREROLL || ((uint64_t)c->fps_den * 1000 / c->fps_num) > 65534)return -1;
  unsigned w = (c->width + 15) & ~15u, h = (c->height + 15) & ~15u;
  size_t pad = (size_t)w * h * 3 / 2;
  uint8_t *padded = (uint8_t*)malloc(pad),*prev = (uint8_t*)malloc(pad),*next = (uint8_t*)malloc(pad);
  cats_msvid__buf b = {NULL, 0, 0, 0};
  cats_vc1_stats st = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  cats_mpeg_video__bw bw = {NULL, 0, 0, 0};
  double basis[8][8];
  cats_vc1__basis(basis);
  size_t anchor = 0;
  int rc = -2;
  uint8_t zeros[MAX_PKT] = {0}, id[16];
  if (!padded || !prev || !next)goto done;
  {
    /* Deterministic file ID derived from input; UUID version/variant bits. */
    uint64_t h1 = 14695981039346656037ull, h2 = 1099511628211ull;
    for (size_t i = 0; i < src_bytes; i++) {
      h1 = (h1 ^ src[i]) * 1099511628211ull;
      h2 = (h2 ^ src[i]) * 0x9e3779b185ebca87ull;
    }
    h1 ^= ((uint64_t)c->width << 32) | c->height;
    h2 ^= (3ull << 48) | ((uint64_t)c->quantiser << 32) | c->fps_num;
    h1 = (h1 ^ c->fps_den) * 1099511628211ull;
    h2 = (h2 ^ ((uint64_t)c->gop << 16)^c->repeat_threshold) * 0x9e3779b185ebca87ull;
    if (pkt != MAX_PKT)h2 = (h2 ^ pkt) * 0x9e3779b185ebca87ull;
    for (unsigned i = 0; i < 8; i++) {
      id[i] = (uint8_t)(h1 >> (i * 8));
      id[i + 8] = (uint8_t)(h2 >> (i * 8));
    }
    id[7] = (uint8_t)((id[7] & 15) | 0x40);
    id[8] = (uint8_t)((id[8] & 63) | 0x80);
    const char *fcc = "WMV3";
    size_t head = cats_msvid__object(&b, cats_msvid__asf_header);
    cats_msvid__u32(&b, 3);
    cats_msvid__append(&b, "\1\2", 2);
    size_t fprop = cats_msvid__object(&b, cats_msvid__asf_file);
    cats_msvid__append(&b, id, 16);
    size_t filesize = b.n;
    cats_msvid__u64(&b, 0);
    cats_msvid__u64(&b, 0);
    size_t np = b.n;
    cats_msvid__u64(&b, 0);
    cats_msvid__u64(&b, duration + PREROLL * 10000ull);
    cats_msvid__u64(&b, duration);
    cats_msvid__u64(&b, PREROLL);
    cats_msvid__u32(&b, 2);
    cats_msvid__u32(&b, pkt);
    cats_msvid__u32(&b, pkt);
    size_t rate_off = b.n;
    cats_msvid__u32(&b, 0);
    cats_msvid__object_end(&b, fprop);
    size_t ext = cats_msvid__object(&b, cats_msvid__asf_ext);
    cats_msvid__append(&b, cats_msvid__asf_reserved, 16);
    cats_msvid__u16(&b, 6);
    cats_msvid__u32(&b, 0);
    cats_msvid__object_end(&b, ext);
    size_t sp = cats_msvid__object(&b, cats_msvid__asf_stream);
    cats_msvid__append(&b, cats_msvid__asf_video, 16);
    cats_msvid__append(&b, cats_msvid__asf_nocorrection, 16);
    cats_msvid__u64(&b, 0);
    cats_msvid__u32(&b, 55);
    cats_msvid__u32(&b, 0);
    cats_msvid__u16(&b, 1);
    cats_msvid__u32(&b, 0);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    cats_msvid__append(&b, "\2", 1);
    cats_msvid__u16(&b, 44);
    cats_msvid__u32(&b, 44);
    cats_msvid__u32(&b, c->width);
    cats_msvid__u32(&b, c->height);
    cats_msvid__u32(&b, 0x180001);
    cats_msvid__append(&b, fcc, 4);
    cats_msvid__u32(&b, (uint32_t)fb);
    for (int j = 0; j < 4; j++)cats_msvid__u32(&b, 0);
    cats_vc1__wmv3_extra(&b);
    cats_msvid__object_end(&b, sp);
    cats_msvid__object_end(&b, head);
    size_t data = cats_msvid__object(&b, cats_msvid__asf_data);
    cats_msvid__append(&b, id, 16);
    size_t dp = b.n;
    cats_msvid__u64(&b, 0);
    cats_msvid__append(&b, "\1\1", 2);
    uint64_t packets = 0, max_frame_wire = 0;
    if (b.bad)goto done;
    if (rate)rate->used = b.n;
    for (size_t f = 0; f < frames; f++) {
      int intra = (f % c->gop) == 0, repeat = !intra && cats_vc1__repeat(src + anchor * fb, src + f * fb, fb, c->repeat_threshold);
      if (rate) {
        cats_mpeg4__pad_frame(padded, src + f * fb, w, h, c->width, c->height);
        int r = cats_vc1__select(rate, &bw, padded, prev, next, w, h, c, intra, repeat, basis, &st, f, frames);
        if (r) {
          rc = r;
          goto done;
        }
      } else if (cats_vc1__main_frame(&bw, src + f * fb, padded, prev, next, w, h, c, intra, repeat, basis, &st, !(f % c->gop & 1u)))goto done;
      if (repeat)st.repeat_frames++;
      else anchor = f;
      uint32_t size = (uint32_t)(bw.bits / 8), time = (uint32_t)((uint64_t)f * c->fps_den * 1000 / c->fps_num), endtime = (uint32_t)((uint64_t)(f + 1) * c->fps_den * 1000 / c->fps_num);
      uint64_t frame_packets = 0;
      for (uint32_t off = 0; off < size;) {
        unsigned n = size - off;
        if (n > pkt - HEAD)n = pkt - HEAD;
        unsigned padding = pkt - HEAD - n;
        cats_msvid__append(&b, "\202\0\0\20\135", 5);
        cats_msvid__u16(&b, padding);
        cats_msvid__u32(&b, time);
        cats_msvid__u16(&b, endtime - time);
        uint8_t idnum[2] = {(uint8_t)(intra ? 0x81 : 0x01), (uint8_t)(f + 1)};
        cats_msvid__append(&b, idnum, 2);
        cats_msvid__u32(&b, off);
        cats_msvid__append(&b, "\10", 1);
        cats_msvid__u32(&b, size);
        cats_msvid__u32(&b, time + PREROLL);
        cats_msvid__append(&b, bw.p + off, n);
        cats_msvid__append(&b, zeros, padding);
        if (b.bad)goto done;
        off += n;
        packets++;
        frame_packets++;
      }
      if (frame_packets * pkt > max_frame_wire)max_frame_wire = frame_packets * pkt;
      uint8_t *swap = prev;
      prev = next;
      next = swap;
      st.frames++;
      if (intra)st.i_frames++;
      else st.p_frames++;
    }
    cats_msvid__object_end(&b, data);
    cats_msvid__patch64(&b, filesize, b.n);
    cats_msvid__patch64(&b, np, packets);
    cats_msvid__patch64(&b, dp, packets);
    uint64_t br = (max_frame_wire * 8 * c->fps_num + c->fps_den - 1) / c->fps_den;
    cats_msvid__patch(&b, rate_off, (uint32_t)(br > UINT32_MAX ? UINT32_MAX : br));
    if (b.bad || (rate && b.n != rate->used))goto done;
    st.max_quantiser = rate ? rate->st.max_qp : c->quantiser;
    st.bytes = b.n;
    *out = b.p;
    *out_bytes = b.n;
    if (stats) * stats = st;
    b.p = NULL;
    rc = 0;
  }
done: free(padded);
  free(prev);
  free(next);
  free(bw.p);
  free(b.p);
  return rc;
}

static inline int cats_vc1_encode(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats)
{
  return cats_vc1__encode(src, src_bytes, frames, c, out, out_bytes, stats, NULL);
}
static inline int cats_vc1_encode_wmv3_avi(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats)
{
  return cats_vc1__encode_wmv3_avi(src, src_bytes, frames, c, out, out_bytes, stats, NULL);
}
static inline int cats_vc1_encode_wmv3_asf(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats)
{
  return cats_vc1__encode_wmv3_asf(src, src_bytes, frames, c, out, out_bytes, stats, NULL);
}
/* Internal trace is optional and test-only; public outputs are transactional. */
static inline int cats_vc1__encode_rate(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, const cats_vc1_rate_config *cfg, unsigned fmt, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats, cats_vc1_rate_stats *rs, uint8_t *trace)
{
  size_t fb = cats_vc1_frame_bytes(c);
  if (!fb || !src || !frames || frames > 1000000 || frames > SIZE_MAX / fb || src_bytes != frames * fb || !out || !out_bytes || !cfg || !cfg->target_bps || cfg->target_bps > 1000000000u || !cfg->min_qp || cfg->min_qp > cfg->max_qp || cfg->max_qp > 31 || fmt > 2 || (cfg->asf_packet_bytes && (fmt != 2 || cfg->asf_packet_bytes < 128 || cfg->asf_packet_bytes > 3200)))return -1;
  uint64_t budget = cats_vc1__budget(frames, cfg->target_bps, c);
  size_t trials = 0;
  unsigned floor = cfg->min_qp;
  for (unsigned pass = 1; pass <= 6; pass++) {
    cats_vc1__rate r;
    memset(&r, 0, sizeof(r));
    r.cfg = cfg;
    r.floor = floor;
    r.format = fmt;
    r.trace = trace;
    r.st.budget_bytes = budget > 0x7fffffffu ? 0x7fffffffu : budget;
    uint8_t *p = NULL;
    size_t n = 0;
    cats_vc1_stats st;
    int rc = (fmt == 0 ? cats_vc1__encode : fmt == 1 ? cats_vc1__encode_wmv3_avi : cats_vc1__encode_wmv3_asf)(src, src_bytes, frames, c, &p, &n, &st, &r);
    trials += r.st.trials;
    if (!rc) {
      if (n > r.st.budget_bytes || n != r.used) {
        free(p);
        return -2;
      }
      r.st.wire_bytes = n;
      r.st.budget_bytes = budget;
      r.st.trials = trials;
      r.st.passes = pass;
      *out = p;
      *out_bytes = n;
      if (stats) * stats = st;
      if (rs) * rs = r.st;
      return 0;
    }
    free(p);
    if (rc != -4)return rc;
    if (floor == cfg->max_qp)break;
    unsigned step = (cfg->max_qp - floor + 1) / 2;
    floor = pass == 5 ? cfg->max_qp : floor + step;
  }
  return -4;
}
static inline int cats_vc1_encode_rate(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, const cats_vc1_rate_config *cfg, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats, cats_vc1_rate_stats *rs)
{
  return cats_vc1__encode_rate(src, src_bytes, frames, c, cfg, 0, out, out_bytes, stats, rs, NULL);
}
static inline int cats_vc1_encode_wmv3_rate_avi(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, const cats_vc1_rate_config *cfg, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats, cats_vc1_rate_stats *rs)
{
  return cats_vc1__encode_rate(src, src_bytes, frames, c, cfg, 1, out, out_bytes, stats, rs, NULL);
}
static inline int cats_vc1_encode_wmv3_rate_asf(const uint8_t *src, size_t src_bytes, size_t frames, const cats_vc1_config *c, const cats_vc1_rate_config *cfg, uint8_t **out, size_t *out_bytes, cats_vc1_stats *stats, cats_vc1_rate_stats *rs)
{
  return cats_vc1__encode_rate(src, src_bytes, frames, c, cfg, 2, out, out_bytes, stats, rs, NULL);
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
#ifndef CATS_MPEG_VIDEO_API_V1
#define CATS_MPEG_VIDEO_API_V1

static inline int cats_mpeg_video_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  (void)src;
  (void)n;
  if (out) {
    memset(out, 0, sizeof *out);
  }
  return CATS_ERR_UNSUPPORTED;
}

static inline int cats_mpeg_video_video_encode(const cats_video *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)in;
  (void)opt;
  (void)out;
  (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_MPEG_VIDEO_API_V1 */

/* ==== cats common API (end) ==== */
