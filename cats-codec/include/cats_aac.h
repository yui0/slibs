/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Huffman/codeword tables are the normative values of ISO/IEC 13818-7
 * Annex A and ISO/IEC 14496-3 (SBR, PS); they are format data, not code.
 * Native MPEG-4 AAC-LC / ADTS, raw AU, M4A and LOAS/LATM, v1414.
 * ISO/IEC 14496-3 GA syntax, ISO/IEC 13818-7 Annex A Huffman tables.
 * Independent C99 implementation; libc/libm only, no codec SDK or process.
 * Long/short sine windows, 1-8 channels, nonlinear quantization, adaptive Huffman sections,
 * per-access-unit rate ceiling. HE-AAC v1/v2 restricted native encode; no full psychoacoustic model.
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_aac_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_aac_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_aac_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_aac_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: AAC-LC in ADTS; opt->bitrate in bit/s (default 128000).
 */
#ifndef CATS_AAC_H
#define CATS_AAC_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cats_ts.h"
#include "cats_mkv.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned sample_rate, channels, bitrate;
} cats_aac_config;
typedef struct {
  size_t access_units, bytes, nonzero_coefficients;
  unsigned priming_samples, end_padding;
} cats_aac_stats;
typedef struct {
  uint8_t *p;
  size_t cap, bits;
  int bad;
} cats_aac__bw;
static inline void cats_aac__put(cats_aac__bw *b, unsigned n, unsigned v)
{
  if (b->bad)return;
  if (n > 32u || b->bits > b->cap * 8u || n > b->cap * 8u-b->bits) {
    b->bad = 1;
    return;
  }
  for (unsigned i = n; i; i--) {
    size_t at = b->bits / 8u;
    unsigned sh = 7u-(unsigned)(b->bits % 8u);
    if (sh == 7u)b->p[at] = 0;
    b->p[at] |= (uint8_t)(((v >> (i - 1u)) & 1u) << sh);
    b->bits++;
  }
}
/* Normative codewords and lengths (ISO/IEC 13818-7 Table A.12).
 * Index = min(abs(x),16)*17 + min(abs(y),16). */
static const uint16_t cats_aac__codes11[289] = {
  0x000, 0x006, 0x019, 0x03d, 0x09c, 0x0c6, 0x1a7, 0x390,
  0x3c2, 0x3df, 0x7e6, 0x7f3, 0xffb, 0x7ec, 0xffa, 0xffe,
  0x38e, 0x005, 0x001, 0x008, 0x014, 0x037, 0x042, 0x092,
  0x0af, 0x191, 0x1a5, 0x1b5, 0x39e, 0x3c0, 0x3a2, 0x3cd,
  0x7d6, 0x0ae, 0x017, 0x007, 0x009, 0x018, 0x039, 0x040,
  0x08e, 0x0a3, 0x0b8, 0x199, 0x1ac, 0x1c1, 0x3b1, 0x396,
  0x3be, 0x3ca, 0x09d, 0x03c, 0x015, 0x016, 0x01a, 0x03b,
  0x044, 0x091, 0x0a5, 0x0be, 0x196, 0x1ae, 0x1b9, 0x3a1,
  0x391, 0x3a5, 0x3d5, 0x094, 0x09a, 0x036, 0x038, 0x03a,
  0x041, 0x08c, 0x09b, 0x0b0, 0x0c3, 0x19e, 0x1ab, 0x1bc,
  0x39f, 0x38f, 0x3a9, 0x3cf, 0x093, 0x0bf, 0x03e, 0x03f,
  0x043, 0x045, 0x09e, 0x0a7, 0x0b9, 0x194, 0x1a2, 0x1ba,
  0x1c3, 0x3a6, 0x3a7, 0x3bb, 0x3d4, 0x09f, 0x1a0, 0x08f,
  0x08d, 0x090, 0x098, 0x0a6, 0x0b6, 0x0c4, 0x19f, 0x1af,
  0x1bf, 0x399, 0x3bf, 0x3b4, 0x3c9, 0x3e7, 0x0a8, 0x1b6,
  0x0ab, 0x0a4, 0x0aa, 0x0b2, 0x0c2, 0x0c5, 0x198, 0x1a4,
  0x1b8, 0x38c, 0x3a4, 0x3c4, 0x3c6, 0x3dd, 0x3e8, 0x0ad,
  0x3af, 0x192, 0x0bd, 0x0bc, 0x18e, 0x197, 0x19a, 0x1a3,
  0x1b1, 0x38d, 0x398, 0x3b7, 0x3d3, 0x3d1, 0x3db, 0x7dd,
  0x0b4, 0x3de, 0x1a9, 0x19b, 0x19c, 0x1a1, 0x1aa, 0x1ad,
  0x1b3, 0x38b, 0x3b2, 0x3b8, 0x3ce, 0x3e1, 0x3e0, 0x7d2,
  0x7e5, 0x0b7, 0x7e3, 0x1bb, 0x1a8, 0x1a6, 0x1b0, 0x1b2,
  0x1b7, 0x39b, 0x39a, 0x3ba, 0x3b5, 0x3d6, 0x7d7, 0x3e4,
  0x7d8, 0x7ea, 0x0ba, 0x7e8, 0x3a0, 0x1bd, 0x1b4, 0x38a,
  0x1c4, 0x392, 0x3aa, 0x3b0, 0x3bc, 0x3d7, 0x7d4, 0x7dc,
  0x7db, 0x7d5, 0x7f0, 0x0c1, 0x7fb, 0x3c8, 0x3a3, 0x395,
  0x39d, 0x3ac, 0x3ae, 0x3c5, 0x3d8, 0x3e2, 0x3e6, 0x7e4,
  0x7e7, 0x7e0, 0x7e9, 0x7f7, 0x190, 0x7f2, 0x393, 0x1be,
  0x1c0, 0x394, 0x397, 0x3ad, 0x3c3, 0x3c1, 0x3d2, 0x7da,
  0x7d9, 0x7df, 0x7eb, 0x7f4, 0x7fa, 0x195, 0x7f8, 0x3bd,
  0x39c, 0x3ab, 0x3a8, 0x3b3, 0x3b9, 0x3d0, 0x3e3, 0x3e5,
  0x7e2, 0x7de, 0x7ed, 0x7f1, 0x7f9, 0x7fc, 0x193, 0xffd,
  0x3dc, 0x3b6, 0x3c7, 0x3cc, 0x3cb, 0x3d9, 0x3da, 0x7d3,
  0x7e1, 0x7ee, 0x7ef, 0x7f5, 0x7f6, 0xffc, 0xfff, 0x19d,
  0x1c2, 0x0b5, 0x0a1, 0x096, 0x097, 0x095, 0x099, 0x0a0,
  0x0a2, 0x0ac, 0x0a9, 0x0b1, 0x0b3, 0x0bb, 0x0c0, 0x18f,
  0x004
};
static const uint8_t cats_aac__bits11[289] = {
  4, 5, 6, 7, 8, 8, 9, 10, 10, 10, 11, 11, 12, 11, 12, 12,
  10, 5, 4, 5, 6, 7, 7, 8, 8, 9, 9, 9, 10, 10, 10, 10,
  11, 8, 6, 5, 5, 6, 7, 7, 8, 8, 8, 9, 9, 9, 10, 10,
  10, 10, 8, 7, 6, 6, 6, 7, 7, 8, 8, 8, 9, 9, 9, 10,
  10, 10, 10, 8, 8, 7, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9,
  10, 10, 10, 10, 8, 8, 7, 7, 7, 7, 8, 8, 8, 9, 9, 9,
  9, 10, 10, 10, 10, 8, 9, 8, 8, 8, 8, 8, 8, 8, 9, 9,
  9, 10, 10, 10, 10, 10, 8, 9, 8, 8, 8, 8, 8, 8, 9, 9,
  9, 10, 10, 10, 10, 10, 10, 8, 10, 9, 8, 8, 9, 9, 9, 9,
  9, 10, 10, 10, 10, 10, 10, 11, 8, 10, 9, 9, 9, 9, 9, 9,
  9, 10, 10, 10, 10, 10, 10, 11, 11, 8, 11, 9, 9, 9, 9, 9,
  9, 10, 10, 10, 10, 10, 11, 10, 11, 11, 8, 11, 10, 9, 9, 10,
  9, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 8, 11, 10, 10, 10,
  10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 9, 11, 10, 9,
  9, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 9, 11, 10,
  10, 10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 9, 12,
  10, 10, 10, 10, 10, 10, 10, 11, 11, 11, 11, 11, 11, 12, 12, 9,
  9, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 9, 5
};
/* Additional normative signed spectral codebooks (ISO/IEC 13818-7 Annex A). */
static const uint16_t cats_aac__codes1[81] = {
  0x7f8, 0x1f1, 0x7fd, 0x3f5, 0x068, 0x3f0, 0x7f7, 0x1ec, 0x7f5, 0x3f1, 0x072, 0x3f4, 0x074, 0x011, 0x076, 0x1eb,
  0x06c, 0x3f6, 0x7fc, 0x1e1, 0x7f1, 0x1f0, 0x061, 0x1f6, 0x7f2, 0x1ea, 0x7fb, 0x1f2, 0x069, 0x1ed, 0x077, 0x017,
  0x06f, 0x1e6, 0x064, 0x1e5, 0x067, 0x015, 0x062, 0x012, 0x000, 0x014, 0x065, 0x016, 0x06d, 0x1e9, 0x063, 0x1e4,
  0x06b, 0x013, 0x071, 0x1e3, 0x070, 0x1f3, 0x7fe, 0x1e7, 0x7f3, 0x1ef, 0x060, 0x1ee, 0x7f0, 0x1e2, 0x7fa, 0x3f3,
  0x06a, 0x1e8, 0x075, 0x010, 0x073, 0x1f4, 0x06e, 0x3f7, 0x7f6, 0x1e0, 0x7f9, 0x3f2, 0x066, 0x1f5, 0x7ff, 0x1f7, 0x7f4
};
static const uint8_t cats_aac__bits1[81] = {11, 9, 11, 10, 7, 10, 11, 9, 11, 10, 7, 10, 7, 5, 7, 9, 7, 10, 11, 9, 11, 9, 7, 9, 11, 9, 11, 9, 7, 9, 7, 5, 7, 9, 7, 9, 7, 5, 7, 5, 1, 5, 7, 5, 7, 9, 7, 9, 7, 5, 7, 9, 7, 9, 11, 9, 11, 9, 7, 9, 11, 9, 11, 10, 7, 9, 7, 5, 7, 9, 7, 10, 11, 9, 11, 10, 7, 9, 11, 9, 11};
static const uint16_t cats_aac__codes2[81] = {
  0x1f3, 0x06f, 0x1fd, 0x0eb, 0x023, 0x0ea, 0x1f7, 0x0e8, 0x1fa, 0x0f2, 0x02d, 0x070, 0x020, 0x006, 0x02b, 0x06e,
  0x028, 0x0e9, 0x1f9, 0x066, 0x0f8, 0x0e7, 0x01b, 0x0f1, 0x1f4, 0x06b, 0x1f5, 0x0ec, 0x02a, 0x06c, 0x02c, 0x00a,
  0x027, 0x067, 0x01a, 0x0f5, 0x024, 0x008, 0x01f, 0x009, 0x000, 0x007, 0x01d, 0x00b, 0x030, 0x0ef, 0x01c, 0x064,
  0x01e, 0x00c, 0x029, 0x0f3, 0x02f, 0x0f0, 0x1fc, 0x071, 0x1f2, 0x0f4, 0x021, 0x0e6, 0x0f7, 0x068, 0x1f8, 0x0ee,
  0x022, 0x065, 0x031, 0x002, 0x026, 0x0ed, 0x025, 0x06a, 0x1fb, 0x072, 0x1fe, 0x069, 0x02e, 0x0f6, 0x1ff, 0x06d, 0x1f6
};
static const uint8_t cats_aac__bits2[81] = {9, 7, 9, 8, 6, 8, 9, 8, 9, 8, 6, 7, 6, 5, 6, 7, 6, 8, 9, 7, 8, 8, 6, 8, 9, 7, 9, 8, 6, 7, 6, 5, 6, 7, 6, 8, 6, 5, 6, 5, 3, 5, 6, 5, 6, 8, 6, 7, 6, 5, 6, 8, 6, 8, 9, 7, 9, 8, 6, 8, 8, 7, 9, 8, 6, 7, 6, 4, 6, 8, 6, 7, 9, 7, 9, 7, 6, 8, 9, 7, 9};
static const uint16_t cats_aac__codes5[81] = {
  0x1fff, 0x0ff7, 0x07f4, 0x07e8, 0x03f1, 0x07ee, 0x07f9, 0x0ff8, 0x1ffd, 0x0ffd, 0x07f1, 0x03e8, 0x01e8, 0x00f0, 0x01ec, 0x03ee,
  0x07f2, 0x0ffa, 0x0ff4, 0x03ef, 0x01f2, 0x00e8, 0x0070, 0x00ec, 0x01f0, 0x03ea, 0x07f3, 0x07eb, 0x01eb, 0x00ea, 0x001a, 0x0008,
  0x0019, 0x00ee, 0x01ef, 0x07ed, 0x03f0, 0x00f2, 0x0073, 0x000b, 0x0000, 0x000a, 0x0071, 0x00f3, 0x07e9, 0x07ef, 0x01ee, 0x00ef,
  0x0018, 0x0009, 0x001b, 0x00eb, 0x01e9, 0x07ec, 0x07f6, 0x03eb, 0x01f3, 0x00ed, 0x0072, 0x00e9, 0x01f1, 0x03ed, 0x07f7, 0x0ff6,
  0x07f0, 0x03e9, 0x01ed, 0x00f1, 0x01ea, 0x03ec, 0x07f8, 0x0ff9, 0x1ffc, 0x0ffc, 0x0ff5, 0x07ea, 0x03f3, 0x03f2, 0x07f5, 0x0ffb, 0x1ffe
};
static const uint8_t cats_aac__bits5[81] = {13, 12, 11, 11, 10, 11, 11, 12, 13, 12, 11, 10, 9, 8, 9, 10, 11, 12, 12, 10, 9, 8, 7, 8, 9, 10, 11, 11, 9, 8, 5, 4, 5, 8, 9, 11, 10, 8, 7, 4, 1, 4, 7, 8, 11, 11, 9, 8, 5, 4, 5, 8, 9, 11, 11, 10, 9, 8, 7, 8, 9, 10, 11, 12, 11, 10, 9, 8, 9, 10, 11, 12, 13, 12, 12, 11, 10, 10, 11, 12, 13};
static const uint16_t cats_aac__codes6[81] = {
  0x7fe, 0x3fd, 0x1f1, 0x1eb, 0x1f4, 0x1ea, 0x1f0, 0x3fc, 0x7fd, 0x3f6, 0x1e5, 0x0ea, 0x06c, 0x071, 0x068, 0x0f0,
  0x1e6, 0x3f7, 0x1f3, 0x0ef, 0x032, 0x027, 0x028, 0x026, 0x031, 0x0eb, 0x1f7, 0x1e8, 0x06f, 0x02e, 0x008, 0x004,
  0x006, 0x029, 0x06b, 0x1ee, 0x1ef, 0x072, 0x02d, 0x002, 0x000, 0x003, 0x02f, 0x073, 0x1fa, 0x1e7, 0x06e, 0x02b,
  0x007, 0x001, 0x005, 0x02c, 0x06d, 0x1ec, 0x1f9, 0x0ee, 0x030, 0x024, 0x02a, 0x025, 0x033, 0x0ec, 0x1f2, 0x3f8,
  0x1e4, 0x0ed, 0x06a, 0x070, 0x069, 0x074, 0x0f1, 0x3fa, 0x7ff, 0x3f9, 0x1f6, 0x1ed, 0x1f8, 0x1e9, 0x1f5, 0x3fb, 0x7fc
};
static const uint8_t cats_aac__bits6[81] = {11, 10, 9, 9, 9, 9, 9, 10, 11, 10, 9, 8, 7, 7, 7, 8, 9, 10, 9, 8, 6, 6, 6, 6, 6, 8, 9, 9, 7, 6, 4, 4, 4, 6, 7, 9, 9, 7, 6, 4, 4, 4, 6, 7, 9, 9, 7, 6, 4, 4, 4, 6, 7, 9, 9, 8, 6, 6, 6, 6, 6, 8, 9, 10, 9, 8, 7, 7, 7, 7, 8, 10, 11, 10, 9, 9, 9, 9, 9, 10, 11};
static inline unsigned cats_aac__quad_index(const int *q)
{
  return (unsigned)((((q[0] + 1) * 3 + q[1] + 1) * 3 + q[2] + 1) * 3 + q[3] + 1);
}
static inline unsigned cats_aac__pair_index(const int *q)
{
  return (unsigned)((q[0] + 4) * 9 + q[1] + 4);
}
static inline unsigned cats_aac__esc_bits(unsigned a)
{
  if (a < 16)return 0;
  unsigned n = 4;
  while (a >= (1u << (n + 1u)))n++;
  return 2u * n - 3u;
}
static inline unsigned cats_aac__book_cost(const int *q, unsigned n, unsigned book)
{
  unsigned max = 0, sum = 0;
  for (unsigned j = 0; j < n; j++) {
    unsigned a = (unsigned)abs(q[j]);
    if (a > max)max = a;
  }
  if (!book)return max ? 1000000u : 0u;
  if (book <= 2) {
    if (max > 1)return 1000000u;
    const uint8_t *bits = book == 1 ? cats_aac__bits1 : cats_aac__bits2;
    for (unsigned j = 0; j < n; j += 4)sum += bits[cats_aac__quad_index(q + j)];
  } else if (book <= 6) {
    if (max > 4)return 1000000u;
    const uint8_t *bits = book == 5 ? cats_aac__bits5 : cats_aac__bits6;
    for (unsigned j = 0; j < n; j += 2)sum += bits[cats_aac__pair_index(q + j)];
  } else for (unsigned j = 0; j < n; j += 2) {
      unsigned a = (unsigned)abs(q[j]), d = (unsigned)abs(q[j + 1]);
      sum += cats_aac__bits11[(a < 16 ? a : 16) * 17u+(d < 16 ? d : 16)] + (a != 0) + (d != 0) + cats_aac__esc_bits(a) + cats_aac__esc_bits(d);
    }
  return sum + 1u; /* nonzero book scalefactor delta */
}
/* Exact minimum bit cost for section grouping among the implemented books. */
static inline void cats_aac__choose_books(const int *q, const uint16_t *swb, unsigned max, uint8_t books[64], unsigned lenbits)
{
  static const uint8_t choices[6] = {0, 1, 2, 5, 6, 11};
  unsigned cost[64][6], dp[65], prev[65], chosen[65];
  dp[0] = 0;
  for (unsigned i = 0; i < max; i++)for (unsigned j = 0; j < 6; j++)cost[i][j] = cats_aac__book_cost(q + swb[i], swb[i + 1] - swb[i], choices[j]);
  for (unsigned end = 1; end <= max; end++) {
    dp[end] = ~0u;
    for (unsigned j = 0; j < 6; j++) {
      unsigned bits = 0;
      for (unsigned start = end; start;) {
        start--;
        unsigned c = cost[start][j];
        if (c >= 1000000u)break;
        bits += c;
        unsigned total = dp[start] + bits + 4u+lenbits * ((end - start) / ((1u << lenbits) -1u) +1u);
        if (total < dp[end]) {
          dp[end] = total;
          prev[end] = start;
          chosen[end] = choices[j];
        }
      }
    }
  }
  for (unsigned end = max; end;) {
    unsigned start = prev[end];
    for (unsigned i = start; i < end; i++)books[i] = (uint8_t)chosen[end];
    end = start;
  }
}
static const unsigned cats_aac__rates[13] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350};
/* Normative 1024-bin scalefactor-band boundaries. */
static const uint16_t cats_aac__s96[] = {0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 64, 72, 80, 88, 96, 108, 120, 132, 144, 156, 172, 188, 212, 240, 276, 320, 384, 448, 512, 576, 640, 704, 768, 832, 896, 960, 1024};
static const uint16_t cats_aac__s64[] = {0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 64, 72, 80, 88, 100, 112, 124, 140, 156, 172, 192, 216, 240, 268, 304, 344, 384, 424, 464, 504, 544, 584, 624, 664, 704, 744, 784, 824, 864, 904, 944, 984, 1024};
static const uint16_t cats_aac__s48[] = {0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 48, 56, 64, 72, 80, 88, 96, 108, 120, 132, 144, 160, 176, 196, 216, 240, 264, 292, 320, 352, 384, 416, 448, 480, 512, 544, 576, 608, 640, 672, 704, 736, 768, 800, 832, 864, 896, 928, 1024};
static const uint16_t cats_aac__s32[] = {0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 48, 56, 64, 72, 80, 88, 96, 108, 120, 132, 144, 160, 176, 196, 216, 240, 264, 292, 320, 352, 384, 416, 448, 480, 512, 544, 576, 608, 640, 672, 704, 736, 768, 800, 832, 864, 896, 928, 960, 992, 1024};
static const uint16_t cats_aac__s24[] = {0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 52, 60, 68, 76, 84, 92, 100, 108, 116, 124, 136, 148, 160, 172, 188, 204, 220, 240, 260, 284, 308, 336, 364, 396, 432, 468, 508, 552, 600, 652, 704, 768, 832, 896, 960, 1024};
static const uint16_t cats_aac__s16[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 72, 80, 88, 100, 112, 124, 136, 148, 160, 172, 184, 196, 212, 228, 244, 260, 280, 300, 320, 344, 368, 396, 424, 456, 492, 532, 572, 616, 664, 716, 772, 832, 896, 960, 1024};
static const uint16_t cats_aac__s8[] = {0, 12, 24, 36, 48, 60, 72, 84, 96, 108, 120, 132, 144, 156, 172, 188, 204, 220, 236, 252, 268, 288, 308, 328, 348, 372, 396, 420, 448, 476, 508, 544, 580, 620, 664, 712, 764, 820, 880, 944, 1024};
static inline const uint16_t *cats_aac__bands(unsigned idx)
{
  static const uint16_t *const t[13] = {cats_aac__s96, cats_aac__s96, cats_aac__s64, cats_aac__s48, cats_aac__s48, cats_aac__s32, cats_aac__s24, cats_aac__s24, cats_aac__s16, cats_aac__s16, cats_aac__s16, cats_aac__s8, cats_aac__s8};
  return t[idx];
}
static inline void cats_aac__escape(cats_aac__bw *b, unsigned a)
{
  unsigned n = 4;
  while (a >= (1u << (n + 1u)))n++;
  for (unsigned j = 4; j < n; j++)cats_aac__put(b, 1, 1);
  cats_aac__put(b, 1, 0);
  cats_aac__put(b, n, a - (1u << n));
}
static inline void cats_aac__pair(cats_aac__bw *b, int x, int y)
{
  unsigned a = (unsigned)(x < 0 ? -x : x), d = (unsigned)(y < 0 ? -y : y), i = (a < 16 ? a : 16) * 17u+(d < 16 ? d : 16);
  cats_aac__put(b, cats_aac__bits11[i], cats_aac__codes11[i]);
  if (a)cats_aac__put(b, 1, x < 0);
  if (d)cats_aac__put(b, 1, y < 0);
  if (a >= 16)cats_aac__escape(b, a);
  if (d >= 16)cats_aac__escape(b, d);
}
/* 2048-sample sine-window MDCT, 1024 bins. Recurrence avoids millions of
 * cos() calls. Input signed PCM magnitude is retained for AAC dequantization. */
static inline void cats_aac__mdct_ex_v1692(const void *pcm, unsigned high, size_t samples, unsigned ch, unsigned channel, size_t au, const double *win, double *v)
{
  double x[2048];
  size_t base = au ? (au - 1u) * 1024u : 0u;
  for (unsigned i = 0; i < 2048; i++) {
    size_t at = 0;
    int valid = 1;
    if (!au) {
      if (i < 1024u)valid = 0;
      else at = i - 1024u;
    } else {
      at = base + i;
      if (at < base)valid = 0;
    }
    x[i] = (valid && at < samples ? (high ? ((const double*)pcm)[at * ch + channel] : ((const int16_t*)pcm)[at * ch + channel]) : 0) * win[i];
  }
  for (unsigned k = 0; k < 1024; k++) {
    double step = 3.14159265358979323846 * (k + 0.5) / 1024.0, a = step * 512.5, c = cos(a), s = sin(a), cd = cos(step), sd = sin(step), sum = 0;
    for (unsigned i = 0; i < 2048; i++) {
      sum += x[i] * c;
      double nc = c * cd - s * sd;
      s = s * cd + c * sd;
      c = nc;
    }
    v[k] = 2.0 * sum;
  }
}
static inline void cats_aac__mdct(const int16_t *pcm, size_t samples, unsigned ch, unsigned channel, size_t au, const double *win, double *v)
{
  cats_aac__mdct_ex_v1692(pcm, 0, samples, ch, channel, au, win, v);
}
static inline void cats_aac__spectral(cats_aac__bw *b, const int *q, const uint16_t *swb, unsigned max, const uint8_t *books)
{
  for (unsigned i = 0; i < max; i++) {
    unsigned book = books[i];
    if (book == 1 || book == 2) {
      const uint8_t *bits = book == 1 ? cats_aac__bits1 : cats_aac__bits2;
      const uint16_t *codes = book == 1 ? cats_aac__codes1 : cats_aac__codes2;
      for (unsigned j = swb[i]; j < swb[i + 1u]; j += 4) {
        unsigned k = cats_aac__quad_index(q + j);
        cats_aac__put(b, bits[k], codes[k]);
      }
    } else if (book == 5 || book == 6) {
      const uint8_t *bits = book == 5 ? cats_aac__bits5 : cats_aac__bits6;
      const uint16_t *codes = book == 5 ? cats_aac__codes5 : cats_aac__codes6;
      for (unsigned j = swb[i]; j < swb[i + 1u]; j += 2) {
        unsigned k = cats_aac__pair_index(q + j);
        cats_aac__put(b, bits[k], codes[k]);
      }
    } else if (book == 11)for (unsigned j = swb[i]; j < swb[i + 1u]; j += 2)cats_aac__pair(b, q[j], q[j + 1u]);
  }
}
static inline void cats_aac__sections(cats_aac__bw *b, const uint8_t *books, unsigned max, unsigned lenbits)
{
  unsigned escape = (1u << lenbits) -1u;
  for (unsigned i = 0; i < max;) {
    unsigned j = i + 1u;
    while (j < max && books[j] == books[i])j++;
    unsigned n = j - i;
    cats_aac__put(b, 4, books[i]);
    while (n >= escape) {
      cats_aac__put(b, lenbits, escape);
      n -= escape;
    }
    cats_aac__put(b, lenbits, n);
    i = j;
  }
}
/* 128-bin normative scalefactor bands; ISO/IEC 14496-3 GA band tables. */
static const uint16_t cats_aac__short96[] = {0, 4, 8, 12, 16, 20, 24, 32, 40, 48, 64, 92, 128};
static const uint16_t cats_aac__short48[] = {0, 4, 8, 12, 16, 20, 28, 36, 44, 56, 68, 80, 96, 112, 128};
static const uint16_t cats_aac__short24[] = {0, 4, 8, 12, 16, 20, 24, 28, 36, 44, 52, 64, 76, 92, 108, 128};
static const uint16_t cats_aac__short16[] = {0, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 60, 72, 88, 108, 128};
static const uint16_t cats_aac__short8[] = {0, 4, 8, 12, 16, 20, 24, 28, 36, 44, 52, 60, 72, 88, 108, 128};
static inline const uint16_t *cats_aac__short_bands(unsigned fi)
{
  return fi < 3 ? cats_aac__short96 : fi < 6 ? cats_aac__short48 : fi < 8 ? cats_aac__short24 : fi < 11 ? cats_aac__short16 : cats_aac__short8;
}
/* Reorder one group into band-major order, so the existing section optimizer
 * works on all windows of each band. Grouping does not change quantization. */
static inline void cats_aac__short_group(const int *q, const uint16_t *swb, unsigned max, unsigned group, int *ordered, uint16_t *offset, uint8_t *books)
{
  for (unsigned i = 0; i <= max; i++)offset[i] = (uint16_t)(swb[i] * group);
  for (unsigned i = 0; i < max; i++) {
    unsigned n = swb[i + 1] - swb[i];
    for (unsigned w = 0; w < group; w++)memcpy(ordered + offset[i] + w * n, q + w * 128 + swb[i], n * sizeof(int));
  }
  cats_aac__choose_books(ordered, offset, max, books, 3);
}
/* Exact cost of one contiguous short-window group, including scalefactor
 * deltas. Search all 2^7 partitions by dynamic programming over the 8 windows. */
static inline unsigned cats_aac__group_cost(const int *q, const uint16_t *swb, unsigned max, unsigned group)
{
  unsigned cost = 0;
  int ordered[1024];
  uint16_t offsets[16];
  uint8_t books[64];
  cats_aac__short_group(q, swb, max, group, ordered, offsets, books);
  for (unsigned i = 0; i < max;) {
    unsigned j = i + 1;
    while (j < max && books[i] == books[j])j++;
    cost += 4u+3u * ((j - i) / 7u+1u);
    for (unsigned k = i; k < j; k++)cost += cats_aac__book_cost(ordered + offsets[k], offsets[k + 1] - offsets[k], books[k]);
    i = j;
  }
  return cost;
}
static inline void cats_aac__groups(const int*q, const uint16_t*swb, unsigned max, unsigned groups[8])
{
  unsigned dp[9];
  dp[8] = 0;
  for (unsigned end = 8; end;) {
    unsigned w = --end;
    dp[w] = ~0u;
    groups[w] = 1;
    for (unsigned g = 1; g <= 8 - w; g++) {
      unsigned cost = cats_aac__group_cost(q + w * 128, swb, max, g) + dp[w + g];
      if (cost <= dp[w]) {
        dp[w] = cost;
        groups[w] = g;
      }
    }
  }
}
static inline void cats_aac__ics(cats_aac__bw *b, const double *mag, const double *spec, unsigned gain, const uint16_t *swb, size_t *nz, unsigned seq, unsigned fi)
{
  int q[1024];
  uint8_t books[64];
  unsigned nb = 0, max = 0;
  double scale = pow(2.0, -0.1875 * ((int)gain - 100));
  for (unsigned i = 0; i < 1024; i++) {
    double z = mag[i] * scale;
    int a = z >= 8191.0 ? 8191 : (int)floor(z + 0.4054);
    q[i] = spec[i] < 0 ? -a : a;
    if (a)(*nz)++;
  }
  cats_aac__put(b, 8, gain);
  cats_aac__put(b, 1, 0);
  cats_aac__put(b, 2, seq);
  cats_aac__put(b, 1, 0);
  if (seq == 2) {
    swb = cats_aac__short_bands(fi);
    while (swb[nb] < 128) {
      for (unsigned w = 0; w < 8; w++)for (unsigned i = swb[nb]; i < swb[nb + 1]; i++)if (q[w * 128 + i])max = nb + 1;
      nb++;
    }
    unsigned groups[8];
    cats_aac__groups(q, swb, max, groups);
    cats_aac__put(b, 4, max);
    for (unsigned w = 0; w < 8; w += groups[w]) {
      if (w)cats_aac__put(b, 1, 0);
      for (unsigned j = 1; j < groups[w]; j++)cats_aac__put(b, 1, 1);
    }
    int ordered[1024];
    uint16_t offsets[16];
    uint8_t allbooks[8][64];
    for (unsigned w = 0; w < 8; w += groups[w]) {
      cats_aac__short_group(q + 128 * w, swb, max, groups[w], ordered, offsets, allbooks[w]);
      cats_aac__sections(b, allbooks[w], max, 3);
    }
    for (unsigned w = 0; w < 8; w += groups[w])for (unsigned i = 0; i < max; i++)if (allbooks[w][i])cats_aac__put(b, 1, 0);
    cats_aac__put(b, 1, 0);
    cats_aac__put(b, 1, 0);
    cats_aac__put(b, 1, 0);
    for (unsigned w = 0; w < 8; w += groups[w]) {
      cats_aac__short_group(q + 128 * w, swb, max, groups[w], ordered, offsets, books);
      cats_aac__spectral(b, ordered, offsets, max, books);
    }
  } else {
    while (swb[nb] < 1024) {
      unsigned any = 0;
      for (unsigned i = swb[nb]; i < swb[nb + 1u]; i++)if (q[i]) {
          any = 1;
          break;
        }
      if (any)max = nb + 1u;
      nb++;
    }
    cats_aac__choose_books(q, swb, max, books, 5);
    cats_aac__put(b, 6, max);
    cats_aac__put(b, 1, 0);
    cats_aac__sections(b, books, max, 5);
    for (unsigned i = 0; i < max; i++)if (books[i])cats_aac__put(b, 1, 0);
    cats_aac__put(b, 1, 0);
    cats_aac__put(b, 1, 0);
    cats_aac__put(b, 1, 0);
    cats_aac__spectral(b, q, swb, max, books);
  }
}
/* AAC transition windows have 448 flat/zero samples and a 128-sample
 * sine transition. Short MDCTs are centered at 448+128*w in the long input. */
static inline void cats_aac__short_mdct(const int16_t *pcm, size_t samples, unsigned ch, unsigned channel, size_t au, double *v)
{
  double x[256], win[256];
  for (unsigned i = 0; i < 256; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 256.0);
  for (unsigned w = 0; w < 8; w++) {
    for (unsigned i = 0; i < 256; i++) {
      size_t at = au * 1024u+448u+128u * w + i;
      x[i] = (at >= 1024u && at - 1024u < samples ? pcm[(at - 1024u) * ch + channel] : 0) * win[i];
    }
    for (unsigned k = 0; k < 128; k++) {
      double step = 3.14159265358979323846 * (k + 0.5) / 128.0, a = step * 64.5, c = cos(a), s = sin(a), cd = cos(step), sd = sin(step), sum = 0;
      for (unsigned i = 0; i < 256; i++) {
        sum += x[i] * c;
        double nc = c * cd - s * sd;
        s = s * cd + c * sd;
        c = nc;
      }
      v[w * 128 + k] = 2.0 * sum;
    }
  }
}
/* Conservative lookahead attack detection (128-sample energy steps). It is
 * independent of bitrate, ignores LFE, and does not switch for steady tones. */
static inline int cats_aac__attack(const int16_t *pcm, size_t samples, unsigned ch, size_t au)
{
  if (!au)return 0;
  size_t begin = au * 1024u-512u;
  if (begin >= samples)return 0;
  for (unsigned k = 0; k < ch; k++) {
    if (ch >= 6 && k == 3)continue;
    double prev = 0;
    for (size_t i = begin - 128u; i < begin; i++) {
      double v = i < samples ? pcm[i * ch + k] : 0;
      prev += v * v;
    }
    for (unsigned j = 0; j < 8; j++) {
      double e = 0;
      size_t start = begin + j * 128u;
      for (unsigned i = 0; i < 128; i++) {
        size_t at = start + i;
        double v = at < samples ? pcm[at * ch + k] : 0;
        e += v * v;
      }
      if (e > 8388608.0 && e > 8.0 * (prev + 1.0))return 1;
      prev = e;
    }
  }
  return 0;
}
/* AAC-LC channel elements in MPEG order. PCM uses WAVE/Microsoft order:
 * 3.0 FL FR FC; 4.0 FL FR FC BC; 5.0 FL FR FC BL BR;
 * 5.1 FL FR FC LFE BL BR; 6.1 FL FR FC LFE BC SL SR;
 * 7.1 FL FR FC LFE BL BR SL SR. Config 7 is deliberately not used for
 * 7.1 because its normative layout is wide front, not side/back surround. */
typedef struct cats_aac__element {
  uint8_t kind, tag, a, b;
} cats_aac__element;
static inline unsigned cats_aac__elements(unsigned ch, cats_aac__element e[5])
{
  unsigned n = 0;
  if (ch == 1) {
    e[n].kind = 0;
    e[n].tag = 0;
    e[n].a = 0;
    e[n++].b = 0;
    return n;
  }
  if (ch >= 3) {
    e[n].kind = 0;
    e[n].tag = 0;
    e[n].a = 2;
    e[n++].b = 0;
  }
  e[n].kind = 1;
  e[n].tag = 0;
  e[n].a = 0;
  e[n++].b = 1;
  if (ch == 4) {
    e[n].kind = 0;
    e[n].tag = 1;
    e[n].a = 3;
    e[n++].b = 0;
  }
  if (ch == 5 || ch == 6) {
    e[n].kind = 1;
    e[n].tag = 1;
    e[n].a = (uint8_t)(ch == 5 ? 3 : 4);
    e[n++].b = (uint8_t)(ch == 5 ? 4 : 5);
  }
  if (ch >= 7) {
    e[n].kind = 1;
    e[n].tag = 1;
    e[n].a = (uint8_t)(ch - 2);
    e[n++].b = (uint8_t)(ch - 1);
    if (ch == 7) {
      e[n].kind = 0;
      e[n].tag = 1;
      e[n].a = 4;
      e[n++].b = 0;
    } else {
      e[n].kind = 1;
      e[n].tag = 2;
      e[n].a = 4;
      e[n++].b = 5;
    }
  }
  if (ch >= 6) {
    e[n].kind = 3;
    e[n].tag = 0;
    e[n].a = 3;
    e[n++].b = 0;
  }
  return n;
}
/* Program Config Element for the two layouts not represented by the ADTS
 * 3-bit default channel_configuration field. Explicit front/side/back tags. */
static inline void cats_aac__pce(cats_aac__bw *b, unsigned channels, unsigned fi)
{
  cats_aac__put(b, 3, 5);
  cats_aac__put(b, 4, 0);
  cats_aac__put(b, 2, 1);
  cats_aac__put(b, 4, fi);
  cats_aac__put(b, 4, 2);
  cats_aac__put(b, 4, 1);
  cats_aac__put(b, 4, 1);
  cats_aac__put(b, 2, 1);
  cats_aac__put(b, 3, 0);
  cats_aac__put(b, 4, 0);
  cats_aac__put(b, 1, 0);
  cats_aac__put(b, 1, 0);
  cats_aac__put(b, 1, 0);
  cats_aac__put(b, 1, 1);
  cats_aac__put(b, 4, 0); /* front pair */
  cats_aac__put(b, 1, 0);
  cats_aac__put(b, 4, 0); /* front center */
  cats_aac__put(b, 1, 1);
  cats_aac__put(b, 4, 1); /* side pair */
  cats_aac__put(b, 1, channels == 8);
  cats_aac__put(b, 4, channels == 8 ? 2 : 1); /* back */
  cats_aac__put(b, 4, 0); /* LFE */
  if (b->bits % 8u)cats_aac__put(b, 8u-(unsigned)(b->bits % 8u), 0);
  cats_aac__put(b, 8, 0); /* no comment */
}
static inline size_t cats_aac__raw(uint8_t *dst, size_t cap, const double spec[8][1024], const double mag[8][1024], unsigned channels, unsigned fi, unsigned gain, const uint16_t *swb, size_t *nz, unsigned seq)
{
  cats_aac__bw b = {dst, cap, 0, 0};
  cats_aac__element e[5];
  unsigned n = cats_aac__elements(channels, e);
  *nz = 0;
  if (channels >= 7) {
    cats_aac__element t = e[0];
    e[0] = e[1];
    e[1] = t;
    cats_aac__pce(&b, channels, fi);
  }
  for (unsigned j = 0; j < n; j++) {
    cats_aac__put(&b, 3, e[j].kind);
    cats_aac__put(&b, 4, e[j].tag);
    if (e[j].kind == 1)cats_aac__put(&b, 1, 0); /* independently coded windows */
    cats_aac__ics(&b, mag[e[j].a], spec[e[j].a], gain, swb, nz, e[j].kind == 3 ? 0 : seq, fi);
    if (e[j].kind == 1)cats_aac__ics(&b, mag[e[j].b], spec[e[j].b], gain, swb, nz, e[j].kind == 3 ? 0 : seq, fi);
  }
  cats_aac__put(&b, 3, 7);
  if (b.bits % 8u)cats_aac__put(&b, 8u-(unsigned)(b.bits % 8u), 0);
  return b.bad ? 0 : b.bits / 8u;
}
static inline void cats_aac__adts(uint8_t *p, unsigned fi, unsigned ch, unsigned n)
{
  p[0] = 255;
  p[1] = 0xf1;
  p[2] = (uint8_t)(0x40u | (fi << 2)|(ch>>2));
  p[3] = (uint8_t)(((ch & 3u) << 6)|(n>>11));
  p[4] = (uint8_t)(n >> 3);
  p[5] = (uint8_t)(((n & 7u) << 5) | 31u);
  p[6] = 0xfc;
}
/* pcm_samples = interleaved int16_t count, divisible by channels, nonempty.
 * Output allocated with malloc, caller frees. 1024 sample priming and padding
 * reported; ADTS itself has no gapless trim signalling. bitrate is a ceiling
 * including ADTS header per frame, not an exact CBR average. Returns 0/-1/-2/-3
 * (success/invalid/allocation/size constraint); output unchanged on failure. */
static inline int cats_aac__encode_adts(const int16_t *pcm, size_t pcm_samples, const cats_aac_config *c, uint8_t **out, size_t *out_bytes, cats_aac_stats *stats, unsigned adaptive, size_t window_counts[4])
{
  if (!pcm || !c || !out || !out_bytes || (!c->channels || c->channels > 8) || !pcm_samples || pcm_samples % c->channels || pcm_samples > SIZE_MAX / sizeof(int16_t))return -1;
  unsigned fi = 0;
  while (fi < 13 && cats_aac__rates[fi] != c->sample_rate)fi++;
  if (fi == 13 || !c->bitrate || c->bitrate > (uint64_t)c->sample_rate * 6u * c->channels)return -1;
  size_t budget = (size_t)((uint64_t)c->bitrate * 1024u / (8u * c->sample_rate));
  if (budget < 24u || budget > 768u * c->channels + 7u)return -1;
  size_t samples = pcm_samples / c->channels, blocks = samples / 1024u+(samples % 1024u != 0u);
  if (blocks > SIZE_MAX / 1024u-2u)return -1;
  size_t aus = blocks + 1u;
  if (aus > SIZE_MAX / budget)return -1;
  uint8_t *result = (uint8_t*)malloc(aus * budget);
  if (!result)return -2;
  double win[2048], startwin[2048], stopwin[2048], spec[8][1024], mag[8][1024];
  for (unsigned i = 0; i < 2048; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 2048.0);
  for (unsigned i = 0; i < 2048; i++) {
    startwin[i] = i < 1024 ? win[i] : i < 1472 ? 1.0 : i < 1600 ? sin(3.14159265358979323846 * (i - 1472 + 128.5) / 256.0) : 0.0;
  }
  for (unsigned i = 0; i < 2048; i++)stopwin[i] = startwin[2047 - i];
  unsigned seq = 0;
  size_t counts[4] = {0, 0, 0, 0};
  int want = 0;
  const uint16_t *swb = cats_aac__bands(fi);
  cats_aac_stats st = {aus, 0, 0, 1024, (unsigned)(blocks * 1024u-samples)};
  size_t at = 0;
  for (size_t f = 0; f < aus; f++) {
    if (adaptive) {
      int next = cats_aac__attack(pcm, samples, c->channels, f + 1u);
      seq = seq == 1 ? 2u : seq == 2 ? (want || next ? 2u : 3u) : next ? 1u : 0u;
      want = next;
    }
    counts[seq]++;
    double peak = 0;
    for (unsigned k = 0; k < c->channels; k++) {
      unsigned qseq = c->channels >= 6 && k == 3 ? 0 : seq;
      if (qseq == 2)cats_aac__short_mdct(pcm, samples, c->channels, k, f, spec[k]);
      else cats_aac__mdct(pcm, samples, c->channels, k, f, qseq == 1 ? startwin : qseq == 3 ? stopwin : win, spec[k]);
      for (unsigned i = 0; i < 1024; i++) {
        double a;
        if (c->channels >= 6 && k == 3 && (2.0 * i + 1.0) * c->sample_rate > 491520.0)spec[k][i] = 0; /* LFE bin centers <=120 Hz */
        a = fabs(spec[k][i]);
        if (a > peak)peak = a;
        mag[k][i] = pow(a, 0.75);
      }
    }
    /* Start from a gain with no clipping of the largest coefficient. Search
     * upward in steps then refine to the smallest gain in the final interval. */
    unsigned lo = 0;
    if (peak > 0) {
      double g = 100.0 + 4.0 * log2(peak / pow(8190.0, 4.0 / 3.0));
      if (g > 0)lo = (unsigned)ceil(g);
      if (lo > 255u)lo = 255u;
    }
    unsigned first = lo, gain = lo;
    size_t n = 0, nz = 0;
    uint8_t *dst = result + at + 7u;
    for (;;) {
      n = cats_aac__raw(dst, budget - 7u, (const double (*)[1024])spec, (const double (*)[1024])mag, c->channels, fi, gain, swb, &nz, seq);
      if (n)break;
      if (gain == 255u) {
        free(result);
        return -3;
      }
      gain = gain > 251u ? 255u : gain + 4u;
    }
    unsigned from = gain > 3u ? gain - 3u : 0u;
    if (from < first)from = first;
    for (unsigned g = from; g < gain; g++) {
      size_t z = 0, t = cats_aac__raw(dst, budget - 7u, (const double (*)[1024])spec, (const double (*)[1024])mag, c->channels, fi, g, swb, &z, seq);
      if (t) {
        gain = g;
        n = t;
        nz = z;
        break;
      }
    }
    /* Failed trials overwrite the frame, so encode the accepted gain again. */
    n = cats_aac__raw(dst, budget - 7u, (const double (*)[1024])spec, (const double (*)[1024])mag, c->channels, fi, gain, swb, &nz, seq);
    if (!n) {
      free(result);
      return -3;
    }
    cats_aac__adts(result + at, fi, c->channels >= 7 ? 0 : c->channels, (unsigned)(n + 7u));
    at += n + 7u;
    st.nonzero_coefficients += nz;
  }
  st.bytes = at;
  *out = result;
  *out_bytes = at;
  if (stats) * stats = st;
  if (window_counts)memcpy(window_counts, counts, sizeof(counts));
  return 0;
}
/* Legacy API is byte-compatible; adaptive API returns counts by window sequence
 * (only-long, long-start, eight-short, long-stop). LFE is always long. */
static inline int cats_aac_encode_adts(const int16_t *pcm, size_t n, const cats_aac_config *c, uint8_t **out, size_t *bytes, cats_aac_stats *stats)
{
  return cats_aac__encode_adts(pcm, n, c, out, bytes, stats, 0, NULL);
}
static inline int cats_aac_encode_adts_adaptive(const int16_t *pcm, size_t n, const cats_aac_config *c, uint8_t **out, size_t *bytes, cats_aac_stats *stats, size_t window_counts[4])
{
  return cats_aac__encode_adts(pcm, n, c, out, bytes, stats, 1, window_counts);
}

/* ISO/IEC 13818-7 Annex A normative numeric codewords and lengths, cross-
 * checked against FFmpeg n7.1.1 aactab.c (ISO/IEC 13818-7 Annex A).
 * Only numeric table data are reproduced. */
static const uint16_t cats_aac__codes3[81] = {
  0x0000, 0x0009, 0x00ef, 0x000b, 0x0019, 0x00f0, 0x01eb, 0x01e6,
  0x03f2, 0x000a, 0x0035, 0x01ef, 0x0034, 0x0037, 0x01e9, 0x01ed,
  0x01e7, 0x03f3, 0x01ee, 0x03ed, 0x1ffa, 0x01ec, 0x01f2, 0x07f9,
  0x07f8, 0x03f8, 0x0ff8, 0x0008, 0x0038, 0x03f6, 0x0036, 0x0075,
  0x03f1, 0x03eb, 0x03ec, 0x0ff4, 0x0018, 0x0076, 0x07f4, 0x0039,
  0x0074, 0x03ef, 0x01f3, 0x01f4, 0x07f6, 0x01e8, 0x03ea, 0x1ffc,
  0x00f2, 0x01f1, 0x0ffb, 0x03f5, 0x07f3, 0x0ffc, 0x00ee, 0x03f7,
  0x7ffe, 0x01f0, 0x07f5, 0x7ffd, 0x1ffb, 0x3ffa, 0xffff, 0x00f1,
  0x03f0, 0x3ffc, 0x01ea, 0x03ee, 0x3ffb, 0x0ff6, 0x0ffa, 0x7ffc,
  0x07f2, 0x0ff5, 0xfffe, 0x03f4, 0x07f7, 0x7ffb, 0x0ff7, 0x0ff9, 0x7ffa
};
static const uint8_t cats_aac__bits3[81] = {
  1, 4, 8, 4, 5, 8, 9, 9, 10, 4, 6, 9, 6, 6, 9, 9, 9, 10, 9, 10, 13, 9, 9, 11, 11, 10, 12, 4, 6, 10, 6, 7,
  10, 10, 10, 12, 5, 7, 11, 6, 7, 10, 9, 9, 11, 9, 10, 13, 8, 9, 12, 10, 11, 12, 8, 10, 15, 9, 11, 15, 13, 14, 16, 8,
  10, 14, 9, 10, 14, 12, 12, 15, 11, 12, 16, 10, 11, 15, 12, 12, 15
};
static const uint16_t cats_aac__codes4[81] = {
  0x007, 0x016, 0x0f6, 0x018, 0x008, 0x0ef, 0x1ef, 0x0f3,
  0x7f8, 0x019, 0x017, 0x0ed, 0x015, 0x001, 0x0e2, 0x0f0,
  0x070, 0x3f0, 0x1ee, 0x0f1, 0x7fa, 0x0ee, 0x0e4, 0x3f2,
  0x7f6, 0x3ef, 0x7fd, 0x005, 0x014, 0x0f2, 0x009, 0x004,
  0x0e5, 0x0f4, 0x0e8, 0x3f4, 0x006, 0x002, 0x0e7, 0x003,
  0x000, 0x06b, 0x0e3, 0x069, 0x1f3, 0x0eb, 0x0e6, 0x3f6,
  0x06e, 0x06a, 0x1f4, 0x3ec, 0x1f0, 0x3f9, 0x0f5, 0x0ec,
  0x7fb, 0x0ea, 0x06f, 0x3f7, 0x7f9, 0x3f3, 0xfff, 0x0e9,
  0x06d, 0x3f8, 0x06c, 0x068, 0x1f5, 0x3ee, 0x1f2, 0x7f4,
  0x7f7, 0x3f1, 0xffe, 0x3ed, 0x1f1, 0x7f5, 0x7fe, 0x3f5, 0x7fc
};
static const uint8_t cats_aac__bits4[81] = {
  4, 5, 8, 5, 4, 8, 9, 8, 11, 5, 5, 8, 5, 4, 8, 8, 7, 10, 9, 8, 11, 8, 8, 10, 11, 10, 11, 4, 5, 8, 4, 4,
  8, 8, 8, 10, 4, 4, 8, 4, 4, 7, 8, 7, 9, 8, 8, 10, 7, 7, 9, 10, 9, 10, 8, 8, 11, 8, 7, 10, 11, 10, 12, 8,
  7, 10, 7, 7, 9, 10, 9, 11, 11, 10, 12, 10, 9, 11, 11, 10, 11
};
static const uint16_t cats_aac__codes7[64] = {
  0x000, 0x005, 0x037, 0x074, 0x0f2, 0x1eb, 0x3ed, 0x7f7,
  0x004, 0x00c, 0x035, 0x071, 0x0ec, 0x0ee, 0x1ee, 0x1f5,
  0x036, 0x034, 0x072, 0x0ea, 0x0f1, 0x1e9, 0x1f3, 0x3f5,
  0x073, 0x070, 0x0eb, 0x0f0, 0x1f1, 0x1f0, 0x3ec, 0x3fa,
  0x0f3, 0x0ed, 0x1e8, 0x1ef, 0x3ef, 0x3f1, 0x3f9, 0x7fb,
  0x1ed, 0x0ef, 0x1ea, 0x1f2, 0x3f3, 0x3f8, 0x7f9, 0x7fc,
  0x3ee, 0x1ec, 0x1f4, 0x3f4, 0x3f7, 0x7f8, 0xffd, 0xffe,
  0x7f6, 0x3f0, 0x3f2, 0x3f6, 0x7fa, 0x7fd, 0xffc, 0xfff
};
static const uint8_t cats_aac__bits7[64] = {
  1, 3, 6, 7, 8, 9, 10, 11, 3, 4, 6, 7, 8, 8, 9, 9,
  6, 6, 7, 8, 8, 9, 9, 10, 7, 7, 8, 8, 9, 9, 10, 10,
  8, 8, 9, 9, 10, 10, 10, 11, 9, 8, 9, 9, 10, 10, 11, 11,
  10, 9, 9, 10, 10, 11, 12, 12, 11, 10, 10, 10, 11, 11, 12, 12
};
static const uint16_t cats_aac__codes8[64] = {
  0x00e, 0x005, 0x010, 0x030, 0x06f, 0x0f1, 0x1fa, 0x3fe,
  0x003, 0x000, 0x004, 0x012, 0x02c, 0x06a, 0x075, 0x0f8,
  0x00f, 0x002, 0x006, 0x014, 0x02e, 0x069, 0x072, 0x0f5,
  0x02f, 0x011, 0x013, 0x02a, 0x032, 0x06c, 0x0ec, 0x0fa,
  0x071, 0x02b, 0x02d, 0x031, 0x06d, 0x070, 0x0f2, 0x1f9,
  0x0ef, 0x068, 0x033, 0x06b, 0x06e, 0x0ee, 0x0f9, 0x3fc,
  0x1f8, 0x074, 0x073, 0x0ed, 0x0f0, 0x0f6, 0x1f6, 0x1fd,
  0x3fd, 0x0f3, 0x0f4, 0x0f7, 0x1f7, 0x1fb, 0x1fc, 0x3ff
};
static const uint8_t cats_aac__bits8[64] = {
  5, 4, 5, 6, 7, 8, 9, 10, 4, 3, 4, 5, 6, 7, 7, 8,
  5, 4, 4, 5, 6, 7, 7, 8, 6, 5, 5, 6, 6, 7, 8, 8,
  7, 6, 6, 6, 7, 7, 8, 9, 8, 7, 6, 7, 7, 8, 8, 10,
  9, 7, 7, 8, 8, 8, 9, 9, 10, 8, 8, 8, 9, 9, 9, 10
};
static const uint16_t cats_aac__codes9[169] = {
  0x0000, 0x0005, 0x0037, 0x00e7, 0x01de, 0x03ce, 0x03d9, 0x07c8,
  0x07cd, 0x0fc8, 0x0fdd, 0x1fe4, 0x1fec, 0x0004, 0x000c, 0x0035,
  0x0072, 0x00ea, 0x00ed, 0x01e2, 0x03d1, 0x03d3, 0x03e0, 0x07d8,
  0x0fcf, 0x0fd5, 0x0036, 0x0034, 0x0071, 0x00e8, 0x00ec, 0x01e1,
  0x03cf, 0x03dd, 0x03db, 0x07d0, 0x0fc7, 0x0fd4, 0x0fe4, 0x00e6,
  0x0070, 0x00e9, 0x01dd, 0x01e3, 0x03d2, 0x03dc, 0x07cc, 0x07ca,
  0x07de, 0x0fd8, 0x0fea, 0x1fdb, 0x01df, 0x00eb, 0x01dc, 0x01e6,
  0x03d5, 0x03de, 0x07cb, 0x07dd, 0x07dc, 0x0fcd, 0x0fe2, 0x0fe7,
  0x1fe1, 0x03d0, 0x01e0, 0x01e4, 0x03d6, 0x07c5, 0x07d1, 0x07db,
  0x0fd2, 0x07e0, 0x0fd9, 0x0feb, 0x1fe3, 0x1fe9, 0x07c4, 0x01e5,
  0x03d7, 0x07c6, 0x07cf, 0x07da, 0x0fcb, 0x0fda, 0x0fe3, 0x0fe9,
  0x1fe6, 0x1ff3, 0x1ff7, 0x07d3, 0x03d8, 0x03e1, 0x07d4, 0x07d9,
  0x0fd3, 0x0fde, 0x1fdd, 0x1fd9, 0x1fe2, 0x1fea, 0x1ff1, 0x1ff6,
  0x07d2, 0x03d4, 0x03da, 0x07c7, 0x07d7, 0x07e2, 0x0fce, 0x0fdb,
  0x1fd8, 0x1fee, 0x3ff0, 0x1ff4, 0x3ff2, 0x07e1, 0x03df, 0x07c9,
  0x07d6, 0x0fca, 0x0fd0, 0x0fe5, 0x0fe6, 0x1feb, 0x1fef, 0x3ff3,
  0x3ff4, 0x3ff5, 0x0fe0, 0x07ce, 0x07d5, 0x0fc6, 0x0fd1, 0x0fe1,
  0x1fe0, 0x1fe8, 0x1ff0, 0x3ff1, 0x3ff8, 0x3ff6, 0x7ffc, 0x0fe8,
  0x07df, 0x0fc9, 0x0fd7, 0x0fdc, 0x1fdc, 0x1fdf, 0x1fed, 0x1ff5,
  0x3ff9, 0x3ffb, 0x7ffd, 0x7ffe, 0x1fe7, 0x0fcc, 0x0fd6, 0x0fdf,
  0x1fde, 0x1fda, 0x1fe5, 0x1ff2, 0x3ffa, 0x3ff7, 0x3ffc, 0x3ffd, 0x7fff
};
static const uint8_t cats_aac__bits9[169] = {
  1, 3, 6, 8, 9, 10, 10, 11, 11, 12, 12, 13, 13, 3, 4, 6,
  7, 8, 8, 9, 10, 10, 10, 11, 12, 12, 6, 6, 7, 8, 8, 9,
  10, 10, 10, 11, 12, 12, 12, 8, 7, 8, 9, 9, 10, 10, 11, 11,
  11, 12, 12, 13, 9, 8, 9, 9, 10, 10, 11, 11, 11, 12, 12, 12,
  13, 10, 9, 9, 10, 11, 11, 11, 12, 11, 12, 12, 13, 13, 11, 9,
  10, 11, 11, 11, 12, 12, 12, 12, 13, 13, 13, 11, 10, 10, 11, 11,
  12, 12, 13, 13, 13, 13, 13, 13, 11, 10, 10, 11, 11, 11, 12, 12,
  13, 13, 14, 13, 14, 11, 10, 11, 11, 12, 12, 12, 12, 13, 13, 14,
  14, 14, 12, 11, 11, 12, 12, 12, 13, 13, 13, 14, 14, 14, 15, 12,
  11, 12, 12, 12, 13, 13, 13, 13, 14, 14, 15, 15, 13, 12, 12, 12,
  13, 13, 13, 13, 14, 14, 14, 14, 15
};
static const uint16_t cats_aac__codes10[169] = {
  0x022, 0x008, 0x01d, 0x026, 0x05f, 0x0d3, 0x1cf, 0x3d0,
  0x3d7, 0x3ed, 0x7f0, 0x7f6, 0xffd, 0x007, 0x000, 0x001,
  0x009, 0x020, 0x054, 0x060, 0x0d5, 0x0dc, 0x1d4, 0x3cd,
  0x3de, 0x7e7, 0x01c, 0x002, 0x006, 0x00c, 0x01e, 0x028,
  0x05b, 0x0cd, 0x0d9, 0x1ce, 0x1dc, 0x3d9, 0x3f1, 0x025,
  0x00b, 0x00a, 0x00d, 0x024, 0x057, 0x061, 0x0cc, 0x0dd,
  0x1cc, 0x1de, 0x3d3, 0x3e7, 0x05d, 0x021, 0x01f, 0x023,
  0x027, 0x059, 0x064, 0x0d8, 0x0df, 0x1d2, 0x1e2, 0x3dd,
  0x3ee, 0x0d1, 0x055, 0x029, 0x056, 0x058, 0x062, 0x0ce,
  0x0e0, 0x0e2, 0x1da, 0x3d4, 0x3e3, 0x7eb, 0x1c9, 0x05e,
  0x05a, 0x05c, 0x063, 0x0ca, 0x0da, 0x1c7, 0x1ca, 0x1e0,
  0x3db, 0x3e8, 0x7ec, 0x1e3, 0x0d2, 0x0cb, 0x0d0, 0x0d7,
  0x0db, 0x1c6, 0x1d5, 0x1d8, 0x3ca, 0x3da, 0x7ea, 0x7f1,
  0x1e1, 0x0d4, 0x0cf, 0x0d6, 0x0de, 0x0e1, 0x1d0, 0x1d6,
  0x3d1, 0x3d5, 0x3f2, 0x7ee, 0x7fb, 0x3e9, 0x1cd, 0x1c8,
  0x1cb, 0x1d1, 0x1d7, 0x1df, 0x3cf, 0x3e0, 0x3ef, 0x7e6,
  0x7f8, 0xffa, 0x3eb, 0x1dd, 0x1d3, 0x1d9, 0x1db, 0x3d2,
  0x3cc, 0x3dc, 0x3ea, 0x7ed, 0x7f3, 0x7f9, 0xff9, 0x7f2,
  0x3ce, 0x1e4, 0x3cb, 0x3d8, 0x3d6, 0x3e2, 0x3e5, 0x7e8,
  0x7f4, 0x7f5, 0x7f7, 0xffb, 0x7fa, 0x3ec, 0x3df, 0x3e1,
  0x3e4, 0x3e6, 0x3f0, 0x7e9, 0x7ef, 0xff8, 0xffe, 0xffc, 0xfff
};
static const uint8_t cats_aac__bits10[169] = {
  6, 5, 6, 6, 7, 8, 9, 10, 10, 10, 11, 11, 12, 5, 4, 4,
  5, 6, 7, 7, 8, 8, 9, 10, 10, 11, 6, 4, 5, 5, 6, 6,
  7, 8, 8, 9, 9, 10, 10, 6, 5, 5, 5, 6, 7, 7, 8, 8,
  9, 9, 10, 10, 7, 6, 6, 6, 6, 7, 7, 8, 8, 9, 9, 10,
  10, 8, 7, 6, 7, 7, 7, 8, 8, 8, 9, 10, 10, 11, 9, 7,
  7, 7, 7, 8, 8, 9, 9, 9, 10, 10, 11, 9, 8, 8, 8, 8,
  8, 9, 9, 9, 10, 10, 11, 11, 9, 8, 8, 8, 8, 8, 9, 9,
  10, 10, 10, 11, 11, 10, 9, 9, 9, 9, 9, 9, 10, 10, 10, 11,
  11, 12, 10, 9, 9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 12, 11,
  10, 9, 10, 10, 10, 10, 10, 11, 11, 11, 11, 12, 11, 10, 10, 10,
  10, 10, 10, 11, 11, 12, 12, 12, 12
};
static const uint32_t cats_aac__sf_codes[121] = {
  0x3ffe8, 0x3ffe6, 0x3ffe7, 0x3ffe5, 0x7fff5, 0x7fff1, 0x7ffed, 0x7fff6,
  0x7ffee, 0x7ffef, 0x7fff0, 0x7fffc, 0x7fffd, 0x7ffff, 0x7fffe, 0x7fff7,
  0x7fff8, 0x7fffb, 0x7fff9, 0x3ffe4, 0x7fffa, 0x3ffe3, 0x1ffef, 0x1fff0,
  0x0fff5, 0x1ffee, 0x0fff2, 0x0fff3, 0x0fff4, 0x0fff1, 0x07ff6, 0x07ff7,
  0x03ff9, 0x03ff5, 0x03ff7, 0x03ff3, 0x03ff6, 0x03ff2, 0x01ff7, 0x01ff5,
  0x00ff9, 0x00ff7, 0x00ff6, 0x007f9, 0x00ff4, 0x007f8, 0x003f9, 0x003f7,
  0x003f5, 0x001f8, 0x001f7, 0x000fa, 0x000f8, 0x000f6, 0x00079, 0x0003a,
  0x00038, 0x0001a, 0x0000b, 0x00004, 0x00000, 0x0000a, 0x0000c, 0x0001b,
  0x00039, 0x0003b, 0x00078, 0x0007a, 0x000f7, 0x000f9, 0x001f6, 0x001f9,
  0x003f4, 0x003f6, 0x003f8, 0x007f5, 0x007f4, 0x007f6, 0x007f7, 0x00ff5,
  0x00ff8, 0x01ff4, 0x01ff6, 0x01ff8, 0x03ff8, 0x03ff4, 0x0fff0, 0x07ff4,
  0x0fff6, 0x07ff5, 0x3ffe2, 0x7ffd9, 0x7ffda, 0x7ffdb, 0x7ffdc, 0x7ffdd,
  0x7ffde, 0x7ffd8, 0x7ffd2, 0x7ffd3, 0x7ffd4, 0x7ffd5, 0x7ffd6, 0x7fff2,
  0x7ffdf, 0x7ffe7, 0x7ffe8, 0x7ffe9, 0x7ffea, 0x7ffeb, 0x7ffe6, 0x7ffe0,
  0x7ffe1, 0x7ffe2, 0x7ffe3, 0x7ffe4, 0x7ffe5, 0x7ffd7, 0x7ffec, 0x7fff4, 0x7fff3
};
static const uint8_t cats_aac__sf_bits[121] = {
  18, 18, 18, 18, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19,
  19, 19, 19, 18, 19, 18, 17, 17, 16, 17, 16, 16, 16, 16, 15, 15,
  14, 14, 14, 14, 14, 14, 13, 13, 12, 12, 12, 11, 12, 11, 10, 10,
  10, 9, 9, 8, 8, 8, 7, 6, 6, 5, 4, 3, 1, 4, 4, 5,
  6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 10, 11, 11, 11, 11, 12,
  12, 13, 13, 13, 14, 14, 16, 15, 16, 15, 18, 19, 19, 19, 19, 19,
  19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19,
  19, 19, 19, 19, 19, 19, 19, 19, 19
};

/* v1410: complete spectral Huffman set and common-window stereo encoder.
 * The old encoder functions above are kept intact for byte compatibility. */
typedef struct cats_aac__book_desc {
  const uint16_t *code;
  const uint8_t *bits;
  unsigned base, dim, bias, limit, count;
} cats_aac__book_desc;
static const cats_aac__book_desc cats_aac__books[12] = {
  {NULL, NULL, 0, 0, 0, 0, 0},
  {cats_aac__codes1, cats_aac__bits1, 3, 4, 1, 1, 81},
  {cats_aac__codes2, cats_aac__bits2, 3, 4, 1, 1, 81},
  {cats_aac__codes3, cats_aac__bits3, 3, 4, 0, 2, 81},
  {cats_aac__codes4, cats_aac__bits4, 3, 4, 0, 2, 81},
  {cats_aac__codes5, cats_aac__bits5, 9, 2, 4, 4, 81},
  {cats_aac__codes6, cats_aac__bits6, 9, 2, 4, 4, 81},
  {cats_aac__codes7, cats_aac__bits7, 8, 2, 0, 7, 64},
  {cats_aac__codes8, cats_aac__bits8, 8, 2, 0, 7, 64},
  {cats_aac__codes9, cats_aac__bits9, 13, 2, 0, 12, 169},
  {cats_aac__codes10, cats_aac__bits10, 13, 2, 0, 12, 169},
  {cats_aac__codes11, cats_aac__bits11, 17, 2, 0, 16, 289}
};
#define CATS_AAC__INF 1000000u
static inline unsigned cats_aac__tuple_index(const int *q, unsigned book)
{
  const cats_aac__book_desc *d = &cats_aac__books[book];
  unsigned idx = 0;
  for (unsigned i = 0; i < d->dim; i++) {
    unsigned a = (unsigned)abs(q[i]);
    idx = idx * d->base + (d->bias ? (unsigned)(q[i] + (int)d->bias) : (a > d->limit ? d->limit : a));
  }
  return idx;
}
static inline unsigned cats_aac__all_cost(const int *q, unsigned n, unsigned book)
{
  const cats_aac__book_desc *d = &cats_aac__books[book];
  unsigned max = 0, cost = 0;
  for (unsigned i = 0; i < n; i++) {
    unsigned a = (unsigned)abs(q[i]);
    if (a > max)max = a;
  }
  if (!book)return max ? CATS_AAC__INF : 0;
  if (n % d->dim || (book != 11 && max > d->limit))return CATS_AAC__INF;
  for (unsigned i = 0; i < n; i += d->dim) {
    cost += d->bits[cats_aac__tuple_index(q + i, book)];
    if (!d->bias)for (unsigned j = 0; j < d->dim; j++) {
        unsigned a = (unsigned)abs(q[i + j]);
        cost += a != 0;
        if (book == 11)cost += cats_aac__esc_bits(a);
      }
  }
  return cost + 1u; /* zero scalefactor delta */
}
static inline unsigned cats_aac__best_cost(const int *q, unsigned n)
{
  unsigned best = CATS_AAC__INF;
  for (unsigned b = 0; b < 12; b++) {
    unsigned c = cats_aac__all_cost(q, n, b);
    if (c < best)best = c;
  }
  return best;
}
/* Exact dynamic programming for sections using all 11 spectral books + ZERO. */
static inline unsigned cats_aac__all_sections(const int *q, const uint16_t *offset, unsigned max, unsigned lenbits, uint8_t *books)
{
  unsigned cost[64][12], dp[65], prev[65], chosen[65];
  dp[0] = 0;
  for (unsigned i = 0; i < max; i++)for (unsigned b = 0; b < 12; b++)cost[i][b] = cats_aac__all_cost(q + offset[i], offset[i + 1] - offset[i], b);
  for (unsigned end = 1; end <= max; end++) {
    dp[end] = ~0u;
    for (unsigned b = 0; b < 12; b++) {
      unsigned bits = 0;
      for (unsigned start = end; start;) {
        --start;
        if (cost[start][b] >= CATS_AAC__INF)break;
        bits += cost[start][b];
        unsigned total = dp[start] + bits + 4u+lenbits * ((end - start) / ((1u << lenbits) -1u) +1u);
        if (total < dp[end]) {
          dp[end] = total;
          prev[end] = start;
          chosen[end] = b;
        }
      }
    }
  }
  for (unsigned end = max; end;) {
    unsigned start = prev[end];
    for (unsigned i = start; i < end; i++)books[i] = (uint8_t)chosen[end];
    end = start;
  }
  return dp[max];
}
static inline void cats_aac__all_spectral(cats_aac__bw *b, const int*q, const uint16_t*off, unsigned max, const uint8_t*books)
{
  for (unsigned k = 0; k < max; k++) {
    unsigned book = books[k];
    if (!book)continue;
    const cats_aac__book_desc*d = &cats_aac__books[book];
    for (unsigned i = off[k]; i < off[k + 1]; i += d->dim) {
      unsigned idx = cats_aac__tuple_index(q + i, book);
      cats_aac__put(b, d->bits[idx], d->code[idx]);
      if (!d->bias) {
        for (unsigned j = 0; j < d->dim; j++)if (q[i + j])cats_aac__put(b, 1, q[i + j] < 0);
        if (book == 11)for (unsigned j = 0; j < 2; j++) {
            unsigned a = (unsigned)abs(q[i + j]);
            if (a >= 16)cats_aac__escape(b, a);
          }
      }
    }
  }
}
typedef struct cats_aac_enhanced_stats {
  size_t window_counts[4], book_bands[12], ms_bands, lr_bands, common_pairs, full_ms_pairs, mixed_ms_pairs, nonzero_coefficients;
} cats_aac_enhanced_stats;
typedef struct cats_aac__group_plan {
  int q[2][1024];
  uint16_t offsets[65];
  uint8_t books[2][64], ms[64];
  unsigned cost;
} cats_aac__group_plan;
typedef struct cats_aac__quant_set {
  int q[2][2][1024];
} cats_aac__quant_set;
static inline int cats_aac__quant_one(double x, double scale)
{
  double a = pow(fabs(x), 0.75) * scale;
  int v = a >= 8191 ? 8191 : (int)floor(a + 0.4054);
  return x < 0 ? -v : v;
}
/* A candidate group uses band-major ordering. LR/MS decision is per band,
 * and the final section cost (not the independent-band proxy) is evaluated. */
static inline unsigned cats_aac__make_group(const cats_aac__quant_set *qs, const uint16_t*swb, unsigned max, unsigned start, unsigned g, unsigned bins, unsigned channels, unsigned mode, cats_aac__group_plan *p)
{
  int alt[2][1024];
  unsigned cost = 0;
  for (unsigned i = 0; i <= max; i++)p->offsets[i] = (uint16_t)(swb[i] * g);
  for (unsigned i = 0; i < max; i++) {
    unsigned width = swb[i + 1] - swb[i], off = p->offsets[i], count = width * g, ms = mode == 2;
    for (unsigned ch = 0; ch < channels; ch++)for (unsigned w = 0; w < g; w++) {
        unsigned at = (start + w) * bins + swb[i];
        memcpy(p->q[ch] + off + w * width, qs->q[ms][ch] + at, width * sizeof(int));
        if (mode == 1)memcpy(alt[ch] + off + w * width, qs->q[1][ch] + at, width * sizeof(int));
      }
    if (mode == 1) {
      unsigned lr = 0, m = 0;
      for (unsigned ch = 0; ch < 2; ch++) {
        lr += cats_aac__best_cost(p->q[ch] + off, count);
        m += cats_aac__best_cost(alt[ch] + off, count);
      }
      if (m < lr) {
        ms = 1;
        for (unsigned ch = 0; ch < 2; ch++)memcpy(p->q[ch] + off, alt[ch] + off, count * sizeof(int));
      }
    }
    p->ms[i] = (uint8_t)ms;
  }
  for (unsigned ch = 0; ch < channels; ch++)cost += cats_aac__all_sections(p->q[ch], p->offsets, max, bins == 128 ? 3u : 5u, p->books[ch]);
  if (mode == 1)cost += max;
  return p->cost = cost;
}
/* Dynamic programming over every short-window grouping for each stereo mode. */
static inline unsigned cats_aac__plan_groups(const cats_aac__quant_set*qs, const uint16_t*swb, unsigned max, unsigned bins, unsigned channels, unsigned mode, unsigned lengths[8])
{
  cats_aac__group_plan p;
  unsigned n = bins == 128 ? 8u : 1u, dp[9];
  dp[n] = 0;
  for (unsigned end = n; end;) {
    unsigned w = --end;
    dp[w] = ~0u;
    lengths[w] = 1;
    for (unsigned g = 1; g <= n - w; g++) {
      unsigned v = cats_aac__make_group(qs, swb, max, w, g, bins, channels, mode, &p) + dp[w + g];
      if (v <= dp[w]) {
        dp[w] = v;
        lengths[w] = g;
      }
    }
  }
  return dp[0];
}
static inline void cats_aac__new_info(cats_aac__bw*b, unsigned seq, unsigned max, const unsigned lengths[8])
{
  cats_aac__put(b, 1, 0);
  cats_aac__put(b, 2, seq);
  cats_aac__put(b, 1, 0);
  if (seq == 2) {
    cats_aac__put(b, 4, max);
    for (unsigned w = 0; w < 8; w += lengths[w]) {
      if (w)cats_aac__put(b, 1, 0);
      for (unsigned j = 1; j < lengths[w]; j++)cats_aac__put(b, 1, 1);
    }
  } else {
    cats_aac__put(b, 6, max);
    cats_aac__put(b, 1, 0);
  }
}
/* v1414: optional quantized TNS syntax, one filter per window. */
typedef struct cats_aac__enc_tns_win {
  unsigned len, order, dir;
  int q[4];
} cats_aac__enc_tns_win;
typedef struct cats_aac__enc_tns {
  cats_aac__enc_tns_win w[8];
} cats_aac__enc_tns;
static inline void cats_aac__write_tns(cats_aac__bw *b, unsigned seq, const cats_aac__enc_tns *t)
{
  unsigned nw = seq == 2 ? 8 : 1, active = 0;
  for (unsigned w = 0; t && w < nw; w++)active |= t->w[w].order != 0;
  cats_aac__put(b, 1, 0); /* pulse_data_present */
  cats_aac__put(b, 1, active);
  if (active)for (unsigned w = 0; w < nw; w++) {
      const cats_aac__enc_tns_win *f = t->w + w;
      cats_aac__put(b, seq == 2 ? 1 : 2, f->order != 0);
      if (!f->order)continue;
      cats_aac__put(b, 1, 1); /* 4-bit resolution */
      cats_aac__put(b, seq == 2 ? 4 : 6, f->len);
      cats_aac__put(b, seq == 2 ? 3 : 5, f->order);
      cats_aac__put(b, 1, f->dir);
      cats_aac__put(b, 1, 0); /* no coefficient compression */
      for (unsigned j = 0; j < f->order; j++)cats_aac__put(b, 4, (unsigned)f->q[j] & 15u);
    }
  cats_aac__put(b, 1, 0); /* gain_control_data_present */
}
static inline void cats_aac__new_element_ex(cats_aac__bw*b, const double*left, const double*right, unsigned gain, unsigned fi, unsigned seq, cats_aac_enhanced_stats*st, const cats_aac__enc_tns *tl, const cats_aac__enc_tns *tr)
{
  cats_aac__quant_set qs;
  unsigned channels = right ? 2u : 1u, bins = seq == 2 ? 128u : 1024u, nw = 1024u / bins, max = 0, nb = 0, mode = 0, lengths[8] = {0}, tmp[8] = {0};
  const uint16_t*swb = seq == 2 ? cats_aac__short_bands(fi) : cats_aac__bands(fi);
  double scale = pow(2.0, -0.1875 * ((int)gain - 100));
  for (unsigned i = 0; i < 1024; i++) {
    double l = left[i], r = right ? right[i] : 0;
    qs.q[0][0][i] = cats_aac__quant_one(l, scale);
    if (right) {
      qs.q[0][1][i] = cats_aac__quant_one(r, scale);
      qs.q[1][0][i] = cats_aac__quant_one((l + r) * 0.5, scale);
      qs.q[1][1][i] = cats_aac__quant_one((l - r) * 0.5, scale);
    }
  }
  while (swb[nb] < bins) {
    for (unsigned w = 0; w < nw; w++)for (unsigned i = swb[nb]; i < swb[nb + 1]; i++)for (unsigned ch = 0; ch < channels; ch++)if (qs.q[0][ch][w * bins + i] || (right && qs.q[1][ch][w * bins + i]))max = nb + 1;
    nb++;
  }
  unsigned best = cats_aac__plan_groups(&qs, swb, max, bins, channels, 0, lengths);
  if (right && max) {
    for (unsigned m = 1; m <= 2; m++) {
      unsigned c = cats_aac__plan_groups(&qs, swb, max, bins, channels, m, tmp);
      if (c < best) {
        mode = m;
        best = c;
        memcpy(lengths, tmp, sizeof(lengths));
      }
    }
  }
  cats_aac__group_plan p[8];
  for (unsigned w = 0; w < nw; w += lengths[w])cats_aac__make_group(&qs, swb, max, w, lengths[w], bins, channels, mode, p + w);
  if (right) {
    cats_aac__put(b, 1, 1);
    cats_aac__new_info(b, seq, max, lengths);
    cats_aac__put(b, 2, mode);
    if (mode == 1)for (unsigned w = 0; w < nw; w += lengths[w])for (unsigned i = 0; i < max; i++)cats_aac__put(b, 1, p[w].ms[i]);
    if (st) {
      st->common_pairs++;
      st->full_ms_pairs += mode == 2;
      st->mixed_ms_pairs += mode == 1;
      for (unsigned w = 0; w < nw; w += lengths[w])for (unsigned i = 0; i < max; i++) {
          if (p[w].ms[i])st->ms_bands++;
          else st->lr_bands++;
        }
    }
  }
  for (unsigned ch = 0; ch < channels; ch++) {
    cats_aac__put(b, 8, gain);
    if (!right)cats_aac__new_info(b, seq, max, lengths);
    for (unsigned w = 0; w < nw; w += lengths[w])cats_aac__sections(b, p[w].books[ch], max, seq == 2 ? 3u : 5u);
    for (unsigned w = 0; w < nw; w += lengths[w])for (unsigned i = 0; i < max; i++) {
        unsigned book = p[w].books[ch][i];
        if (book)cats_aac__put(b, 1, 0);
        if (st) {
          st->book_bands[book]++;
          for (unsigned j = p[w].offsets[i]; j < p[w].offsets[i + 1]; j++)st->nonzero_coefficients += p[w].q[ch][j] != 0;
        }
      }
    cats_aac__write_tns(b, seq, ch ? tr : tl);
    for (unsigned w = 0; w < nw; w += lengths[w])cats_aac__all_spectral(b, p[w].q[ch], p[w].offsets, max, p[w].books[ch]);
  }
}
static inline void cats_aac__new_element(cats_aac__bw*b, const double*left, const double*right, unsigned gain, unsigned fi, unsigned seq, cats_aac_enhanced_stats*st)
{
  cats_aac__new_element_ex(b, left, right, gain, fi, seq, st, NULL, NULL);
}
static inline size_t cats_aac__raw_enhanced_ex(uint8_t*dst, size_t cap, const double spec[8][1024], unsigned channels, unsigned fi, unsigned gain, unsigned seq, cats_aac_enhanced_stats*st, const cats_aac__enc_tns *tns)
{
  cats_aac__bw b = {dst, cap, 0, 0};
  cats_aac__element e[5];
  unsigned n = cats_aac__elements(channels, e);
  if (channels >= 7) {
    cats_aac__element t = e[0];
    e[0] = e[1];
    e[1] = t;
    cats_aac__pce(&b, channels, fi);
  }
  for (unsigned j = 0; j < n; j++) {
    cats_aac__put(&b, 3, e[j].kind);
    cats_aac__put(&b, 4, e[j].tag);
    cats_aac__new_element_ex(&b, spec[e[j].a], e[j].kind == 1 ? spec[e[j].b] : NULL, gain, fi, e[j].kind == 3 ? 0 : seq, st, tns ? tns + e[j].a : NULL, tns && e[j].kind == 1 ? tns + e[j].b : NULL);
  }
  cats_aac__put(&b, 3, 7);
  if (b.bits % 8)cats_aac__put(&b, 8u-(unsigned)(b.bits % 8u), 0);
  return b.bad ? 0 : b.bits / 8;
}
static inline size_t cats_aac__raw_enhanced(uint8_t*dst, size_t cap, const double spec[8][1024], unsigned channels, unsigned fi, unsigned gain, unsigned seq, cats_aac_enhanced_stats*st)
{
  return cats_aac__raw_enhanced_ex(dst, cap, spec, channels, fi, gain, seq, st, NULL);
}
/* v1413: bandwise rate/distortion AAC-LC. Original MPL-2.0 logic; uses the
 * existing normative spectral/scalefactor VLC tables. This is a bounded
 * energy/neighbor masking proxy, not a full psychoacoustic model. */
typedef struct cats_aac_band_stats {
  size_t access_units, adapted_units, nonuniform_bands, scalefactor_changes;
  double weighted_error_before, weighted_error_after, spectral_error_before, spectral_error_after;
} cats_aac_band_stats;
#define CATS_AAC__RD_N 9
static const int cats_aac__rd_delta[CATS_AAC__RD_N] = {-16, -12, -8, -4, 0, 4, 8, 12, 16};
typedef struct cats_aac__rd_candidate {
  double error, weighted;
  unsigned bits, sf;
} cats_aac__rd_candidate;
typedef struct cats_aac__rd_group {
  cats_aac__group_plan p;
  double x[2][1024];
  cats_aac__rd_candidate choices[2][64][CATS_AAC__RD_N];
  uint8_t sf[2][64];
} cats_aac__rd_group;
typedef struct cats_aac__rd_element {
  cats_aac__element e;
  unsigned seq, channels, max, bins, nw, mode, lengths[8];
  cats_aac__rd_group g[8];
} cats_aac__rd_element;
typedef struct cats_aac__rd_plan {
  cats_aac__rd_element el[5];
  unsigned n, gain, fi, channels;
  double base, raw, lambda_max;
} cats_aac__rd_plan;
static inline int cats_aac__rd_quant(double x, unsigned sf)
{
  return cats_aac__quant_one(x, pow(2.0, -0.1875 * ((int)sf - 100)));
}
static inline double cats_aac__rd_recon(int q, unsigned sf)
{
  double a = pow((double)abs(q), 4.0 / 3.0) * exp2(((int)sf - 100) / 4.0);
  return q < 0 ? -a : a;
}
/* Fix the baseline encoder's grouping and M/S choices; per-band allocation
 * then explores nine gains. Exact section and scalefactor bits are emitted
 * for every candidate that is checked against the AU byte ceiling. */
static inline void cats_aac__rd_prepare(cats_aac__rd_plan *r, const double spec[8][1024], unsigned channels, unsigned fi, unsigned gain, unsigned seq)
{
  cats_aac__element e[5];
  r->n = cats_aac__elements(channels, e);
  r->gain = gain;
  r->fi = fi;
  r->channels = channels;
  r->base = r->raw = r->lambda_max = 0;
  if (channels >= 7) {
    cats_aac__element t = e[0];
    e[0] = e[1];
    e[1] = t;
  }
  for (unsigned j = 0; j < r->n; j++) {
    cats_aac__rd_element *a = r->el + j;
    a->e = e[j];
    a->seq = e[j].kind == 3 ? 0 : seq;
    a->channels = e[j].kind == 1 ? 2u : 1u;
    a->bins = a->seq == 2 ? 128u : 1024u;
    a->nw = 1024 / a->bins;
    a->max = a->mode = 0;
    const uint16_t *swb = a->seq == 2 ? cats_aac__short_bands(fi) : cats_aac__bands(fi);
    const double *l = spec[e[j].a],*rr = a->channels == 2 ? spec[e[j].b] : NULL;
    cats_aac__quant_set qs;
    double sc = pow(2.0, -0.1875 * ((int)gain - 100));
    unsigned nb = 0, tmp[8] = {0};
    memset(a->lengths, 0, sizeof(a->lengths));
    for (unsigned i = 0; i < 1024; i++) {
      qs.q[0][0][i] = cats_aac__quant_one(l[i], sc);
      if (rr) {
        qs.q[0][1][i] = cats_aac__quant_one(rr[i], sc);
        qs.q[1][0][i] = cats_aac__quant_one((l[i] + rr[i]) * 0.5, sc);
        qs.q[1][1][i] = cats_aac__quant_one((l[i] - rr[i]) * 0.5, sc);
      }
    }
    while (swb[nb] < a->bins) {
      for (unsigned w = 0; w < a->nw; w++)for (unsigned i = swb[nb]; i < swb[nb+1]; i++)for (unsigned ch=0; ch<a->channels; ch++)if (qs.q[0][ch][w * a->bins + i] || (rr && qs.q[1][ch][w * a->bins + i]))a->max = nb + 1;
      nb++;
    }
    unsigned best = cats_aac__plan_groups(&qs, swb, a->max, a->bins, a->channels, 0, a->lengths);
    if (rr && a->max)for (unsigned m = 1; m <= 2; m++) {
        unsigned n = cats_aac__plan_groups(&qs, swb, a->max, a->bins, a->channels, m, tmp);
        if (n < best) {
          a->mode = m;
          best = n;
          memcpy(a->lengths, tmp, sizeof(tmp));
        }
      }
    double avg = 0;
    for (unsigned i = 0; i < 1024; i++)avg += l[i] * l[i] + (rr ? rr[i] * rr[i] : 0);
    avg /= 1024 * a->channels;
    for (unsigned w = 0; w < a->nw; w += a->lengths[w]) {
      cats_aac__rd_group *g = a->g + w;
      unsigned len = a->lengths[w];
      cats_aac__make_group(&qs, swb, a->max, w, len, a->bins, a->channels, a->mode, &g->p);
      for (unsigned ch = 0; ch < a->channels; ch++) {
        double energies[64] = {0};
        for (unsigned k = 0; k < a->max; k++) {
          unsigned width = swb[k + 1] - swb[k], off = g->p.offsets[k], n = width * len;
          for (unsigned t = 0; t < len; t++)for (unsigned i = 0; i < width; i++) {
              unsigned ix = (w + t) * a->bins + swb[k] + i;
              double x = g->p.ms[k] ? (l[ix] + (ch ? -rr[ix] : rr[ix])) * 0.5 : (ch ? rr[ix] : l[ix]);
              g->x[ch][off + t * width + i] = x;
              energies[k] += x * x;
            }
          energies[k] /= n;
        }
        for (unsigned k = 0; k < a->max; k++) {
          unsigned off = g->p.offsets[k], n = g->p.offsets[k + 1] - off;
          int quant[1024];
          double m = energies[k] + (k ? 0.125 * energies[k - 1] : 0) + (k + 1 < a->max ? 0.125 * energies[k + 1] : 0) + avg * 0.002 + 1e-12;
          double stereo = g->p.ms[k] ? 2.0 : 1.0, weight = stereo / sqrt(m);
          for (unsigned c = 0; c < CATS_AAC__RD_N; c++) {
            cats_aac__rd_candidate *v = &g->choices[ch][k][c];
            int sf = (int)gain + cats_aac__rd_delta[c];
            if (sf < 0)sf = 0;
            if (sf > 255)sf = 255;
            v->sf = (unsigned)sf;
            v->error = 0;
            double scale = pow(2.0, -0.1875 * (sf - 100));
            for (unsigned i = 0; i < n; i++) {
              double x = g->x[ch][off + i];
              int q = c == 4 ? g->p.q[ch][off + i] : cats_aac__quant_one(x, scale);
              quant[i] = q;
              double err = x - cats_aac__rd_recon(q, (unsigned)sf);
              v->error += err * err;
            }
            v->weighted = v->error * weight;
            v->error *= stereo;
            v->bits = cats_aac__best_cost(quant, n);
            if (v->bits)v->bits += cats_aac__sf_bits[60 + sf - (int)gain] - 1u;
            if (v->weighted > r->lambda_max)r->lambda_max = v->weighted;
          }
          r->base += g->choices[ch][k][4].weighted;
          r->raw += g->choices[ch][k][4].error;
        }
      }
    }
  }
}
static inline size_t cats_aac__rd_write(cats_aac__rd_plan *r, uint8_t *dst, size_t cap, double lambda, double *weighted, double *raw, cats_aac_enhanced_stats *stats, size_t *nonuniform, size_t *changes)
{
  cats_aac__bw b = {dst, cap, 0, 0};
  *weighted = *raw = 0;
  *nonuniform = *changes = 0;
  if (stats)memset(stats, 0, sizeof(*stats));
  if (r->channels >= 7)cats_aac__pce(&b, r->channels, r->fi);
  for (unsigned j = 0; j < r->n; j++) {
    cats_aac__rd_element *a = r->el + j;
    unsigned max = a->max;
    cats_aac__put(&b, 3, a->e.kind);
    cats_aac__put(&b, 4, a->e.tag);
    for (unsigned w = 0; w < a->nw; w += a->lengths[w]) {
      cats_aac__rd_group *g = a->g + w;
      for (unsigned ch = 0; ch < a->channels; ch++) {
        for (unsigned k = 0; k < max; k++) {
          cats_aac__rd_candidate *v = g->choices[ch][k];
          unsigned best = 4;
          double cost = v[best].weighted + lambda * v[best].bits;
          for (unsigned i = 0; i < CATS_AAC__RD_N; i++) {
            double c = v[i].weighted + lambda * v[i].bits;
            if (c < cost) {
              cost = c;
              best = i;
            }
          }
          unsigned sf = v[best].sf;
          g->sf[ch][k] = (uint8_t)sf;
          *weighted += v[best].weighted;
          *raw += v[best].error;
          double scale = pow(2.0, -0.1875 * ((int)sf - 100));
          for (unsigned i = g->p.offsets[k]; i < g->p.offsets[k + 1]; i++)g->p.q[ch][i] = cats_aac__quant_one(g->x[ch][i], scale);
        }
        cats_aac__all_sections(g->p.q[ch], g->p.offsets, max, a->seq == 2 ? 3u : 5u, g->p.books[ch]);
      }
    }
    if (a->channels == 2) {
      cats_aac__put(&b, 1, 1);
      cats_aac__new_info(&b, a->seq, max, a->lengths);
      cats_aac__put(&b, 2, a->mode);
      if (a->mode == 1)for (unsigned w = 0; w < a->nw; w += a->lengths[w])for (unsigned k = 0; k < max; k++)cats_aac__put(&b, 1, a->g[w].p.ms[k]);
      if (stats) {
        stats->common_pairs++;
        stats->full_ms_pairs += a->mode == 2;
        stats->mixed_ms_pairs += a->mode == 1;
        for (unsigned w = 0; w < a->nw; w += a->lengths[w])for (unsigned k = 0; k < max; k++) {
            if (a->g[w].p.ms[k])stats->ms_bands++;
            else stats->lr_bands++;
          }
      }
    }
    for (unsigned ch = 0; ch < a->channels; ch++) {
      cats_aac__put(&b, 8, r->gain);
      if (a->channels == 1)cats_aac__new_info(&b, a->seq, max, a->lengths);
      for (unsigned w = 0; w < a->nw; w += a->lengths[w])cats_aac__sections(&b, a->g[w].p.books[ch], max, a->seq == 2 ? 3u : 5u);
      int last = (int)r->gain;
      for (unsigned w = 0; w < a->nw; w += a->lengths[w]) {
        cats_aac__rd_group *g = a->g + w;
        for (unsigned k = 0; k < max; k++) {
          unsigned book = g->p.books[ch][k];
          if (book) {
            int sf = g->sf[ch][k], sym = 60 + sf - last;
            if (sym < 0 || sym > 120)return 0;
            cats_aac__put(&b, cats_aac__sf_bits[sym], cats_aac__sf_codes[sym]);
            *changes += sf != last;
            *nonuniform += sf != (int)r->gain;
            last = sf;
          }
          if (stats) {
            stats->book_bands[book]++;
            for (unsigned i = g->p.offsets[k]; i < g->p.offsets[k + 1]; i++)stats->nonzero_coefficients += g->p.q[ch][i] != 0;
          }
        }
      }
      cats_aac__put(&b, 3, 0);
      for (unsigned w = 0; w < a->nw; w += a->lengths[w]) {
        cats_aac__rd_group *g = a->g + w;
        cats_aac__all_spectral(&b, g->p.q[ch], g->p.offsets, max, g->p.books[ch]);
      }
    }
  }
  cats_aac__put(&b, 3, 7);
  if (b.bits % 8)cats_aac__put(&b, 8u-(unsigned)(b.bits % 8u), 0);
  return b.bad ? 0 : b.bits / 8;
}
static inline void cats_aac__merge_stats(cats_aac_enhanced_stats *dst, const cats_aac_enhanced_stats *src)
{
  for (unsigned i = 0; i < 12; i++)dst->book_bands[i] += src->book_bands[i];
  dst->ms_bands += src->ms_bands;
  dst->lr_bands += src->lr_bands;
  dst->common_pairs += src->common_pairs;
  dst->full_ms_pairs += src->full_ms_pairs;
  dst->mixed_ms_pairs += src->mixed_ms_pairs;
  dst->nonzero_coefficients += src->nonzero_coefficients;
}
/* Compare fully serialized candidates, retain the uniform encoder fallback.
 * Require lower weighted error and no >5% increase in spectral squared error.
 * Exact PCM/listening improvement is not implied by this spectral objective. */
static inline size_t cats_aac__rd_select(uint8_t *dst, size_t cap, size_t original, const double spec[8][1024], unsigned ch, unsigned fi, unsigned gain, unsigned seq, cats_aac_enhanced_stats *en, cats_aac_band_stats *st)
{
  cats_aac__rd_plan *p = (cats_aac__rd_plan*)malloc(sizeof(*p));
  if (!p) {
    cats_aac__raw_enhanced(dst, cap, spec, ch, fi, gain, seq, en);
    return original;
  }
  cats_aac__rd_prepare(p, spec, ch, fi, gain, seq);
  st->access_units++;
  st->weighted_error_before += p->base;
  st->spectral_error_before += p->raw;
  double best = p->base, braw = p->raw, lo = -32.0, hi = 1.0;
  size_t nbest = original, bnon = 0, bchg = 0;
  cats_aac_enhanced_stats bestst;
  int changed = 0;
  uint8_t scratch[8192];
  for (unsigned it = 0; it < 15 && p->base > 0 && p->lambda_max > 0; it++) {
    double exponent = it == 0 ? lo : it == 1 ? hi : (lo + hi) * 0.5;
    double lambda = it == 0 ? 0 : p->lambda_max * exp2(exponent);
    double weighted = 0, raw = 0;
    size_t non = 0, chg = 0;
    cats_aac_enhanced_stats tmp;
    size_t n = cats_aac__rd_write(p, scratch, cap, lambda, &weighted, &raw, &tmp, &non, &chg);
    if (n && weighted < best * (1.0 - 1e-12) && raw <= p->raw * 1.05 + 1e-20) {
      best = weighted;
      braw = raw;
      nbest = n;
      bnon = non;
      bchg = chg;
      bestst = tmp;
      memcpy(dst, scratch, n);
      changed = 1;
    }
    if (it >= 2) {
      if (n)hi = exponent;
      else lo = exponent;
    }
  }
  if (changed) {
    st->adapted_units++;
    st->nonuniform_bands += bnon;
    st->scalefactor_changes += bchg;
    cats_aac__merge_stats(en, &bestst);
  } else cats_aac__raw_enhanced(dst, cap, spec, ch, fi, gain, seq, en);
  st->weighted_error_after += best;
  st->spectral_error_after += braw;
  free(p);
  return nbest;
}

/* New opt-in encoder; strict AU byte ceiling; legacy adaptive and fixed
 * encoders above remain unchanged. New grouping and stereo cost are exact
 * after bandwise mask selection; this is not globally optimal psychoacoustics. */
typedef struct cats_aac_tns_stats {
  size_t access_units, selected_units, long_filters, short_filters, bytes_before, bytes_after;
  double spectral_error_before, spectral_error_after;
} cats_aac_tns_stats;
static inline size_t cats_aac__tns_select(uint8_t *dst, size_t cap, size_t original, const double spec[8][1024], unsigned channels, unsigned fi, unsigned gain, unsigned seq, cats_aac_enhanced_stats *en, cats_aac_tns_stats *st);
/* v1504: offline AAC-LC measured-byte rate allocation. All limits include
 * the seven-byte ADTS header, not a proprietary bit reservoir syntax. */
typedef struct cats_aac_rate_trace {
  size_t cap_bytes, actual_bytes;
  unsigned baseline_gain, window_sequence;
} cats_aac_rate_trace;
typedef struct cats_aac_rate_options {
  size_t max_adts_bytes, max_output_bytes; /* 0 = nominal / no separate limit */
  unsigned max_au_bytes, mode; /* 0 = automatic maximum / bandwise, mode 1 = TNS */
  const unsigned *au_caps;
  size_t au_cap_count; /* optional explicit caps, one per AU */
} cats_aac_rate_options;
typedef struct cats_aac_rate_stats {
  size_t adts_limit, adts_bytes, output_bytes, nominal_au_bytes;
  size_t min_au_bytes, max_au_bytes, above_nominal_aus, below_nominal_aus;
  size_t min_reserved_au_bytes, attempts;
} cats_aac_rate_stats;
typedef struct cats_aac__rate_work {
  size_t limit, minimum, maximum;
  const double *suffix;
  const unsigned *caps;
  cats_aac_rate_trace *trace;
} cats_aac__rate_work;
static inline size_t cats_aac__rate_budget(const cats_aac__rate_work *r, size_t f, size_t aus, size_t used)
{
  size_t remaining = r->limit - used, reserve = (aus - f - 1u) * r->minimum;
  size_t available = remaining - reserve, cap = r->maximum;
  if (r->caps) {
    if (cap > r->caps[f])cap = r->caps[f];
  } else if (f + 1u < aus) {
    double ratio = (r->suffix[f] - r->suffix[f + 1u]) / r->suffix[f];
    double share = (double)(available - r->minimum) * ratio;
    if (share < (double)(cap - r->minimum))cap = r->minimum + (size_t)(share > 0 ? share : 0);
  }
  return cap < available ? cap : available;
}
static inline int cats_aac__encode_adts_enhanced_rate(const int16_t*pcm, size_t pcm_samples, const cats_aac_config*c, uint8_t**out, size_t*out_bytes, cats_aac_stats*stats, cats_aac_enhanced_stats*enhanced, cats_aac_band_stats*bands, cats_aac_tns_stats*tns, const cats_aac__rate_work *rate)
{
  if (!pcm || !c || !out || !out_bytes || !c->channels || c->channels > 8 || !pcm_samples || pcm_samples % c->channels || pcm_samples > SIZE_MAX / sizeof(int16_t))return -1;
  unsigned fi = 0;
  while (fi < 13 && cats_aac__rates[fi] != c->sample_rate)fi++;
  if (fi == 13 || !c->bitrate || c->bitrate > (uint64_t)c->sample_rate * 6u * c->channels)return -1;
  size_t budget = (size_t)((uint64_t)c->bitrate * 1024u / (8u * c->sample_rate));
  if (budget < 24u || budget > 768u * c->channels + 7u)return -1;
  size_t samples = pcm_samples / c->channels, blocks = samples / 1024u+(samples % 1024u != 0u);
  if (blocks > SIZE_MAX / 1024u-2u)return -1;
  size_t aus = blocks + 1u;
  if (aus > SIZE_MAX / budget)return -1;
  uint8_t*result = (uint8_t*)malloc(rate ? rate->limit : aus * budget);
  if (!result)return -2;
  double win[2048], startwin[2048], stopwin[2048], spec[8][1024];
  for (unsigned i = 0; i < 2048; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 2048.0);
  for (unsigned i = 0; i < 2048; i++)startwin[i] = i < 1024 ? win[i] : i < 1472 ? 1.0 : i < 1600 ? sin(3.14159265358979323846 * (i - 1472 + 128.5) / 256.0) : 0.0;
  for (unsigned i = 0; i < 2048; i++)stopwin[i] = startwin[2047 - i];
  cats_aac_enhanced_stats en;
  cats_aac_band_stats bstats;
  memset(&bstats, 0, sizeof(bstats));
  memset(&en, 0, sizeof(en));
  cats_aac_stats st = {aus, 0, 0, 1024, (unsigned)(blocks * 1024u-samples)};
  cats_aac_tns_stats tstats;
  memset(&tstats, 0, sizeof(tstats));
  unsigned seq = 0;
  int want = 0;
  size_t at = 0;
  for (size_t f = 0; f < aus; f++) {
    if (rate)budget = cats_aac__rate_budget(rate, f, aus, at);
    int next = cats_aac__attack(pcm, samples, c->channels, f + 1u);
    seq = seq == 1 ? 2u : seq == 2 ? (want || next ? 2u : 3u) : next ? 1u : 0u;
    want = next;
    en.window_counts[seq]++;
    double peak = 0;
    for (unsigned k = 0; k < c->channels; k++) {
      unsigned qseq = c->channels >= 6 && k == 3 ? 0 : seq;
      if (qseq == 2)cats_aac__short_mdct(pcm, samples, c->channels, k, f, spec[k]);
      else cats_aac__mdct(pcm, samples, c->channels, k, f, qseq == 1 ? startwin : qseq == 3 ? stopwin : win, spec[k]);
      for (unsigned i = 0; i < 1024; i++) {
        if (c->channels >= 6 && k == 3 && (2.0 * i + 1.0) * c->sample_rate > 491520.0)spec[k][i] = 0;
        double a = fabs(spec[k][i]);
        if (a > peak)peak = a;
      }
    }
    unsigned lo = 0;
    if (peak > 0) {
      double g = 100.0 + 4.0 * log2(peak / pow(8190.0, 4.0 / 3.0));
      if (g > 0)lo = (unsigned)ceil(g);
      if (lo > 255u)lo = 255u;
    }
    unsigned gain = lo;
    size_t n = 0;
    uint8_t*dst = result + at + 7u;
    for (;;) {
      n = cats_aac__raw_enhanced(dst, budget - 7u, (const double (*)[1024])spec, c->channels, fi, gain, seq, NULL);
      if (n)break;
      if (gain == 255u) {
        free(result);
        return -3;
      }
      gain = gain > 251u ? 255u : gain + 4u;
    }
    unsigned from = gain > 3u ? gain - 3u : 0u;
    if (from < lo)from = lo;
    for (unsigned g = from; g < gain; g++)if (cats_aac__raw_enhanced(dst, budget - 7u, (const double (*)[1024])spec, c->channels, fi, g, seq, NULL)) {
        gain = g;
        break;
      }
    n = cats_aac__raw_enhanced(dst, budget - 7u, (const double (*)[1024])spec, c->channels, fi, gain, seq, bands ? NULL : &en);
    if (!n) {
      free(result);
      return -3;
    }
    if (tns) {
      cats_aac_enhanced_stats au;
      memset(&au, 0, sizeof(au));
      n = cats_aac__rd_select(dst, budget - 7u, n, (const double (*)[1024])spec, c->channels, fi, gain, seq, &au, &bstats);
      n = cats_aac__tns_select(dst, budget - 7u, n, (const double (*)[1024])spec, c->channels, fi, gain, seq, &au, &tstats);
      cats_aac__merge_stats(&en, &au);
    } else if (bands)n = cats_aac__rd_select(dst, budget - 7u, n, (const double (*)[1024])spec, c->channels, fi, gain, seq, &en, &bstats);
    if (rate) {
      cats_aac_rate_trace *t = rate->trace + f;
      t->cap_bytes = budget;
      t->actual_bytes = n + 7u;
      t->baseline_gain = gain;
      t->window_sequence = seq;
    }
    cats_aac__adts(result + at, fi, c->channels >= 7 ? 0 : c->channels, (unsigned)(n + 7u));
    at += n + 7u;
  }
  st.bytes = at;
  st.nonzero_coefficients = en.nonzero_coefficients;
  *out = result;
  *out_bytes = at;
  if (stats) * stats = st;
  if (enhanced) * enhanced = en;
  if (bands) * bands = bstats;
  if (tns) * tns = tstats;
  return 0;
}
static inline int cats_aac__encode_adts_enhanced_ex2(const int16_t*pcm, size_t pcm_samples, const cats_aac_config*c, uint8_t**out, size_t*out_bytes, cats_aac_stats*stats, cats_aac_enhanced_stats*enhanced, cats_aac_band_stats*bands, cats_aac_tns_stats*tns)
{
  return cats_aac__encode_adts_enhanced_rate(pcm, pcm_samples, c, out, out_bytes, stats, enhanced, bands, tns, NULL);
}
static inline int cats_aac__encode_adts_enhanced_ex(const int16_t*pcm, size_t pcm_samples, const cats_aac_config*c, uint8_t**out, size_t*out_bytes, cats_aac_stats*stats, cats_aac_enhanced_stats*enhanced, cats_aac_band_stats*bands)
{
  return cats_aac__encode_adts_enhanced_ex2(pcm, pcm_samples, c, out, out_bytes, stats, enhanced, bands, NULL);
}
static inline int cats_aac_encode_adts_enhanced(const int16_t*pcm, size_t pcm_samples, const cats_aac_config*c, uint8_t**out, size_t*out_bytes, cats_aac_stats*stats, cats_aac_enhanced_stats*enhanced)
{
  return cats_aac__encode_adts_enhanced_ex(pcm, pcm_samples, c, out, out_bytes, stats, enhanced, NULL);
}
static inline int cats_aac_encode_adts_bandwise(const int16_t*pcm, size_t pcm_samples, const cats_aac_config*c, uint8_t**out, size_t*out_bytes, cats_aac_stats*stats, cats_aac_enhanced_stats*enhanced, cats_aac_band_stats*bands)
{
  cats_aac_band_stats tmp;
  return cats_aac__encode_adts_enhanced_ex(pcm, pcm_samples, c, out, out_bytes, stats, enhanced, bands ? bands : &tmp);
}

/* v1410 native AAC-LC decoder. ISO/IEC 14496-3 GA, 1024/128-bin filterbank.
 * Strict single-RDB ADTS (MPEG-2 or MPEG-4 LC, no CRC); no SBR/PS/CCE/SSR.
 * No external decoder is linked. Float PCM output is not clipped. */
typedef struct cats_aac_decode_info {
  unsigned sample_rate, channels, channel_configuration;
  uint32_t channel_mask;
  size_t access_units, window_counts[4], book_bands[16], ms_bands, intensity_bands, pns_bands, tns_filters, kbd_windows, pulse_count;
} cats_aac_decode_info;
typedef struct cats_aac__br {
  const uint8_t*p;
  size_t bits, pos;
  int bad;
} cats_aac__br;
static inline unsigned cats_aac__get(cats_aac__br*b, unsigned n)
{
  if (b->bad || n > 32 || b->pos > b->bits || n > b->bits - b->pos) {
    b->bad = 1;
    return 0;
  }
  unsigned v = 0;
  for (unsigned i = 0; i < n; i++, b->pos++)v = (v << 1)|((b->p[b->pos>>3]>>(7 - (b->pos & 7))) & 1u);
  return v;
}
static inline void cats_aac__skip(cats_aac__br*b, size_t n)
{
  if (b->bad || b->pos > b->bits || n > b->bits - b->pos)b->bad = 1;
  else b->pos += n;
}
static inline void cats_aac__align(cats_aac__br*b)
{
  cats_aac__skip(b, (8u-b->pos % 8u) % 8u);
}
/* Each tree has at most n-1 internal nodes. Zero = absent, negative = leaf. */
typedef struct cats_aac__tree {
  int16_t edge[289][2];
  unsigned used;
} cats_aac__tree;
static inline int cats_aac__make_tree(cats_aac__tree*t, const uint16_t*c, const uint32_t*cs, const uint8_t*len, unsigned n)
{
  memset(t, 0, sizeof(*t));
  t->used = 1;
  for (unsigned s = 0; s < n; s++) {
    unsigned p = 0, v = c ? c[s] : cs[s];
    for (unsigned k = len[s]; k; k--) {
      unsigned bit = (v >> (k - 1)) & 1u;
      int16_t *e = &t->edge[p][bit];
      if (k == 1) {
        if (*e)return -1;
        *e = (int16_t)(-(int)s - 1);
      } else {
        if (*e < 0)return -1;
        if (!*e) {
          if (t->used >= 289)return -1;
          *e = (int16_t)t->used++;
        }
        p = (unsigned) * e;
      }
    }
  }
  return 0;
}
static inline int cats_aac__read_vlc(cats_aac__br*b, const cats_aac__tree*t)
{
  unsigned p = 0;
  for (unsigned k = 0; k < 19; k++) {
    unsigned bit = cats_aac__get(b, 1);
    int e = t->edge[p][bit];
    if (b->bad || !e)break;
    if (e < 0)return -e - 1;
    p = (unsigned)e;
  }
  b->bad = 1;
  return 0;
}
static inline void cats_aac__read_tuple(cats_aac__br*b, const cats_aac__tree*t, unsigned book, int q[4])
{
  const cats_aac__book_desc*d = &cats_aac__books[book];
  int v = cats_aac__read_vlc(b, t);
  unsigned neg[4] = {0, 0, 0, 0};
  for (unsigned j = d->dim; j;) {
    --j;
    q[j] = v % (int)d->base - (int)d->bias;
    v /= (int)d->base;
  }
  if (!d->bias) {
    for (unsigned j = 0; j < d->dim; j++)if (q[j])neg[j] = cats_aac__get(b, 1);
    if (book == 11)for (unsigned j = 0; j < 2; j++)if (q[j] == 16) {
          unsigned n = 4;
          while (cats_aac__get(b, 1)) {
            if (++n > 12) {
              b->bad = 1;
              return;
            }
          }
          q[j] = (int)((1u << n) + cats_aac__get(b, n));
        }
    for (unsigned j = 0; j < d->dim; j++)if (neg[j])q[j] = -q[j];
  }
}
typedef struct cats_aac__info {
  const uint16_t*swb;
  unsigned seq, shape, max, nb, bins, nw, ng, g[8];
} cats_aac__info;
static inline int cats_aac__read_info(cats_aac__br*b, unsigned fi, cats_aac__info*i)
{
  memset(i, 0, sizeof(*i));
  if (cats_aac__get(b, 1))return -1;
  i->seq = cats_aac__get(b, 2);
  i->shape = cats_aac__get(b, 1);
  i->bins = i->seq == 2 ? 128u : 1024u;
  i->nw = 1024 / i->bins;
  i->swb = i->seq == 2 ? cats_aac__short_bands(fi) : cats_aac__bands(fi);
  while (i->swb[i->nb] < i->bins)i->nb++;
  i->max = cats_aac__get(b, i->seq == 2 ? 4u : 6u);
  if (i->max > i->nb)return -1;
  i->ng = 1;
  i->g[0] = 1;
  if (i->seq == 2) {
    for (unsigned w = 1; w < 8; w++) {
      if (cats_aac__get(b, 1))i->g[i->ng - 1]++;
      else i->g[i->ng++] = 1;
    }
  } else if (cats_aac__get(b, 1))return -1; /* AAC Main/LTP prediction is not LC */
  return b->bad ? -1 : 0;
}
typedef struct cats_aac__tns_filter {
  unsigned len, order, dir;
  double reflection[12];
} cats_aac__tns_filter;
typedef struct cats_aac__dec_ch {
  cats_aac__info info;
  uint8_t books[8][64];
  int sf[8][64];
  unsigned nf[8];
  cats_aac__tns_filter tns[8][3];
  double spec[1024];
} cats_aac__dec_ch;
typedef struct cats_aac__layout {
  cats_aac__element e[5];
  unsigned n, ch;
  uint32_t mask;
} cats_aac__layout;
typedef struct cats_aac__decoder {
  cats_aac__tree tree[12], sf_tree;
  cats_aac__layout layout;
  cats_aac_decode_info stats;
  unsigned fi, shape[8];
  uint32_t rng;
  double win[2][2][1024], overlap[8][1024];
  struct cats_sbr *sbr;     /* HE-AAC SBR state (NULL: plain AAC-LC) */
  int sbr_asc, sbr_probe, sbr_seen;
} cats_aac__decoder;
static inline double cats_aac__i0(double x)
{
  double term = 1, sum = 1;
  for (unsigned k = 1; k < 80; k++) {
    term *= x * x / (4.0 * k * k);
    sum += term;
    if (term < sum * 1e-16)break;
  }
  return sum;
}
static inline void cats_aac__windows(cats_aac__decoder*d)
{
  const double pi = 3.14159265358979323846;
  for (unsigned kind = 0; kind < 2; kind++) {
    unsigned n = kind ? 128 : 1024;
    double alpha = kind ? 6.0 : 4.0, total = 0, acc = 0;
    for (unsigned i = 0; i <= n; i++) {
      double x = 2.0 * i / n - 1.0;
      total += cats_aac__i0(pi * alpha * sqrt(fmax(0.0, 1 - x * x)));
    }
    for (unsigned i = 0; i < n; i++) {
      double x = 2.0 * i / n - 1.0;
      acc += cats_aac__i0(pi * alpha * sqrt(fmax(0.0, 1 - x * x)));
      d->win[kind][1][i] = sqrt(acc / total);
      d->win[kind][0][i] = sin(pi * (i + 0.5) / (2.0 * n));
    }
  }
}
static inline int cats_aac__decoder_init(cats_aac__decoder*d, unsigned fi, unsigned cfg)
{
  memset(d, 0, sizeof(*d));
  d->fi = fi;
  d->stats.sample_rate = cats_aac__rates[fi];
  d->stats.channel_configuration = cfg;
  d->rng = 0x1f2e3d4cu;
  for (unsigned b = 1; b <= 11; b++) {
    const cats_aac__book_desc*t = &cats_aac__books[b];
    if (cats_aac__make_tree(&d->tree[b], t->code, NULL, t->bits, t->count))return -1;
  }
  if (cats_aac__make_tree(&d->sf_tree, NULL, cats_aac__sf_codes, cats_aac__sf_bits, 121))return -1;
  if (cfg) {
    if (cfg <= 6) {
      static const uint32_t mask[7] = {0, 4, 3, 7, 0x107, 0x37, 0x3f};
      d->layout.ch = cfg;
      d->layout.n = cats_aac__elements(cfg, d->layout.e);
      d->layout.mask = mask[cfg];
    } else if (cfg == 7) { /* normative 7.1 wide: FL FR FC LFE BL BR FLC FRC */
      const cats_aac__element e[5] = {{0, 0, 2, 0}, {1, 0, 6, 7}, {1, 1, 0, 1}, {1, 2, 4, 5}, {3, 0, 3, 0}};
      memcpy(d->layout.e, e, sizeof(e));
      d->layout.n = 5;
      d->layout.ch = 8;
      d->layout.mask = 0xff;
    } else return -1;
  }
  cats_aac__windows(d);
  return 0;
}
/* PCE layouts supported: front pair/center, optional side/back and LFE,
 * with explicit front, side, back and LFE element tags. No coupling/height. */
static inline int cats_aac__read_pce(cats_aac__br*b, unsigned fi, cats_aac__layout*layout)
{
  cats_aac__layout l;
  memset(&l, 0, sizeof(l));
  unsigned profile = cats_aac__get(b, 2), rate = cats_aac__get(b, 4);
  unsigned counts[4];
  counts[0] = cats_aac__get(b, 4);
  counts[1] = cats_aac__get(b, 4);
  counts[2] = cats_aac__get(b, 4);
  counts[3] = cats_aac__get(b, 2);
  unsigned assoc = cats_aac__get(b, 3), cc = cats_aac__get(b, 4);
  if (profile != 1 || rate != fi || cc || counts[0] > 2 || counts[1] > 1 || counts[2] > 1 || counts[3] > 1 || counts[0] + counts[1] + counts[2] + counts[3] > 5)return -1;
  if (cats_aac__get(b, 1))cats_aac__skip(b, 4);
  if (cats_aac__get(b, 1))cats_aac__skip(b, 4);
  if (cats_aac__get(b, 1))cats_aac__skip(b, 3);
  unsigned region[5], total = 0, front_sce = 0, front_cpe = 0, side = 0, back = 0;
  for (unsigned g = 0; g < 4; g++)for (unsigned k = 0; k < counts[g]; k++) {
      cats_aac__element*e = &l.e[l.n];
      region[l.n++] = g;
      e->kind = (uint8_t)(g == 3 ? 3u : cats_aac__get(b, 1));
      e->tag = (uint8_t)cats_aac__get(b, 4);
      total += e->kind == 1 ? 2u : 1u;
      if (g == 0) {
        front_sce += e->kind == 0;
        front_cpe += e->kind == 1;
      }
      if (g == 1)side += e->kind == 1 ? 2u : 1u;
      if (g == 2)back += e->kind == 1 ? 2u : 1u;
    }
  cats_aac__skip(b, 4u * assoc);
  cats_aac__align(b);
  unsigned comment = cats_aac__get(b, 8);
  cats_aac__skip(b, 8u * comment);
  if (b->bad || !total || total > 8 || front_sce > 1 || front_cpe > 1 || side == 1 || (!front_cpe && (total != 1 || front_sce != 1)))return -1;
  l.ch = total;
  l.mask = (front_cpe ? 3u : 0u) | (front_sce ? 4u : 0u) | (counts[3] ? 8u : 0u) | (back == 1 ? 0x100u : back == 2 ? 0x30u : 0u) | (side ? 0x600u : 0u);
  unsigned surround = 2u+front_sce + counts[3];
  for (unsigned k = 0; k < l.n; k++) {
    cats_aac__element*e = &l.e[k];
    unsigned g = region[k];
    if (g == 0) {
      e->a = (uint8_t)(e->kind == 1 ? 0u : total == 1 ? 0u : 2u);
      if (e->kind == 1)e->b = 1;
    }
    if (g == 3)e->a = (uint8_t)(2u+front_sce);
    if (g == 2) {
      e->a = (uint8_t)surround;
      if (e->kind == 1)e->b = (uint8_t)(surround + 1u);
    }
    if (g == 1) {
      e->a = (uint8_t)(surround + back);
      e->b = (uint8_t)(surround + back + 1u);
    }
  }
  unsigned seen = 0;
  for (unsigned k = 0; k < l.n; k++) {
    cats_aac__element*e = &l.e[k];
    for (unsigned j = 0; j < k; j++)if (l.e[j].kind == e->kind && l.e[j].tag == e->tag)return -1;
    if (e->a >= total || (seen & (1u << e->a)))return -1;
    seen |= 1u << e->a;
    if (e->kind == 1) {
      if (e->b >= total || (seen & (1u << e->b)))return -1;
      seen |= 1u << e->b;
    }
  }
  if (seen != (1u << total) -1u)return -1;
  if (layout->ch) {
    if (layout->ch != l.ch || layout->n != l.n || layout->mask != l.mask)return -1;
    for (unsigned k = 0; k < l.n; k++) {
      unsigned j = 0;
      while (j < layout->n && memcmp(&l.e[k], &layout->e[j], sizeof(cats_aac__element)))j++;
      if (j == layout->n)return -1;
    }
  } else *layout = l;
  return 0;
}
static inline int cats_aac__parse_tns(cats_aac__br*b, cats_aac__dec_ch*c, cats_aac_decode_info*st)
{
  const cats_aac__info*i = &c->info;
  unsigned shortwin = i->seq == 2;
  for (unsigned w = 0; w < i->nw; w++) {
    unsigned nf = cats_aac__get(b, shortwin ? 1 : 2);
    c->nf[w] = nf;
    if (!nf)continue;
    unsigned res = 3u+cats_aac__get(b, 1);
    for (unsigned j = 0; j < nf; j++) {
      cats_aac__tns_filter*t = &c->tns[w][j];
      t->len = cats_aac__get(b, shortwin ? 4 : 6);
      t->order = cats_aac__get(b, shortwin ? 3 : 5);
      if (t->order > (shortwin ? 7u : 12u))return -1;
      if (t->order) {
        t->dir = cats_aac__get(b, 1);
        unsigned bits = res - cats_aac__get(b, 1);
        for (unsigned k = 0; k < t->order; k++) {
          unsigned code = cats_aac__get(b, bits);
          int q = (int)code;
          if (code & (1u << (bits - 1)))q -= (int)(1u << bits);
          t->reflection[k] = sin(q * 3.14159265358979323846 / ((1u << res) + (q < 0 ? 1.0 : -1.0)));
        }
        st->tns_filters++;
      }
    }
  }
  return b->bad ? -1 : 0;
}
static inline int cats_aac__apply_tns(cats_aac__dec_ch*c, unsigned fi)
{
  static const unsigned long_limit[13] = {31, 31, 34, 40, 42, 51, 46, 46, 42, 42, 42, 39, 39};
  static const unsigned short_limit[13] = {9, 9, 10, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14};
  const cats_aac__info*i = &c->info;
  unsigned lim = i->seq == 2 ? short_limit[fi] : long_limit[fi];
  if (lim > i->max)lim = i->max;
  for (unsigned w = 0; w < i->nw; w++) {
    unsigned bottom = i->nb;
    for (unsigned j = 0; j < c->nf[w]; j++) {
      cats_aac__tns_filter*t = &c->tns[w][j];
      unsigned top = bottom;
      bottom = t->len > top ? 0 : top - t->len;
      if (!t->order)continue;
      double a[12] = {0}, tmp[12];
      for (unsigned k = 0; k < t->order; k++) {
        for (unsigned z = 0; z < k; z++)tmp[z] = a[z] + t->reflection[k] * a[k - 1 - z];
        tmp[k] = t->reflection[k];
        memcpy(a, tmp, (k + 1)*sizeof(double));
      }
      unsigned lo = i->swb[bottom < lim ? bottom : lim], hi = i->swb[top < lim ? top : lim];
      int step = t->dir ? -1 : 1;
      int start = (int)(w * i->bins + (t->dir ? (hi ? hi - 1 : 0) : lo));
      for (unsigned k = 0; k < hi - lo; k++) {
        int at = start + (int)k * step;
        double v = c->spec[at];
        for (unsigned z = 1; z <= t->order && z <= k; z++)v -= a[z - 1] * c->spec[at - (int)z * step];
        if (!isfinite(v) || fabs(v) > 1e26)return -1;
        c->spec[at] = v;
      }
    }
  }
  return 0;
}
static inline int cats_aac__parse_ch(cats_aac__decoder*d, cats_aac__br*b, cats_aac__dec_ch*c, const cats_aac__info*common, unsigned allow_intensity)
{
  memset(c, 0, sizeof(*c));
  int gain = (int)cats_aac__get(b, 8);
  if (common)c->info = *common;
  else if (cats_aac__read_info(b, d->fi, &c->info))return -1;
  const cats_aac__info*i = &c->info;
  unsigned lenbits = i->seq == 2 ? 3 : 5, escape = (1u << lenbits) -1;
  d->stats.window_counts[i->seq]++;
  d->stats.kbd_windows += i->shape != 0;
  for (unsigned g = 0; g < i->ng; g++)for (unsigned k = 0; k < i->max;) {
      unsigned book = cats_aac__get(b, 4), n = 0, part;
      if (book == 12 || (book >= 14 && !allow_intensity))return -1;
      do {
        part = cats_aac__get(b, lenbits);
        n += part;
        if (b->bad || n > i->max - k)return -1;
      } while (part == escape);
      if (!n)return -1;
      for (unsigned j = 0; j < n; j++)c->books[g][k + j] = (uint8_t)book;
      k += n;
      d->stats.book_bands[book] += n;
    }
  int noise = gain - 90, ispos = 0;
  unsigned firstnoise = 1;
  for (unsigned g = 0; g < i->ng; g++)for (unsigned k = 0; k < i->max; k++) {
      unsigned book = c->books[g][k];
      if (!book)continue;
      if (book == 13) {
        noise += firstnoise ? (int)cats_aac__get(b, 9) -256 : cats_aac__read_vlc(b, &d->sf_tree) -60;
        firstnoise = 0;
        if (noise < -100 || noise > 155)return -1;
        c->sf[g][k] = noise;
        d->stats.pns_bands++;
      } else if (book >= 14) {
        ispos += cats_aac__read_vlc(b, &d->sf_tree) -60;
        if (ispos < -155 || ispos > 100)return -1;
        c->sf[g][k] = ispos;
        d->stats.intensity_bands++;
      } else {
        gain += cats_aac__read_vlc(b, &d->sf_tree) -60;
        if (gain < 0 || gain > 255)return -1;
        c->sf[g][k] = gain;
      }
    }
  unsigned np = 0, pulsepos[4], pulseamp[4];
  if (cats_aac__get(b, 1)) {
    if (i->seq == 2)return -1;
    np = cats_aac__get(b, 2) +1;
    unsigned sb = cats_aac__get(b, 6);
    if (sb >= i->nb)return -1;
    unsigned at = i->swb[sb];
    for (unsigned j = 0; j < np; j++) {
      at += cats_aac__get(b, 5);
      if (at >= 1024)return -1;
      pulsepos[j] = at;
      pulseamp[j] = cats_aac__get(b, 4);
    }
    d->stats.pulse_count += np;
  }
  if (cats_aac__get(b, 1) && cats_aac__parse_tns(b, c, &d->stats))return -1;
  if (cats_aac__get(b, 1))return -1; /* SSR gain control */
  if (b->bad)return -1;
  for (unsigned g = 0, win = 0; g < i->ng; win += i->g[g++])for (unsigned k = 0; k < i->max; k++) {
      unsigned book = c->books[g][k], width = i->swb[k + 1] - i->swb[k];
      if (!book || book >= 14)continue;
      double scale = exp2((c->sf[g][k] - (book == 13 ? 0 : 100)) / 4.0);
      for (unsigned w = 0; w < i->g[g]; w++) {
        unsigned base = (win + w) * i->bins + i->swb[k];
        double*x = c->spec + base;
        if (book == 13) {
          double sum = 0;
          for (unsigned j = 0; j < width; j++) {
            d->rng = d->rng * 1664525u+1013904223u;
            double v = d->rng < 0x80000000u ? (double)d->rng : (double)d->rng - 4294967296.0;
            x[j] = v;
            sum += v * v;
          }
          if (sum <= 0)return -1;
          double factor = scale / sqrt(sum);
          for (unsigned j = 0; j < width; j++)x[j] *= factor;
        } else {
          const cats_aac__book_desc*t = &cats_aac__books[book];
          if (width % t->dim)return -1;
          for (unsigned j = 0; j < width; j += t->dim) {
            int q[4];
            cats_aac__read_tuple(b, &d->tree[book], book, q);
            if (b->bad)return -1;
            for (unsigned z = 0; z < t->dim; z++) {
              int a = q[z];
              for (unsigned p = 0; p < np; p++)if (base + j + z == pulsepos[p])a += a > 0 ? (int)pulseamp[p] : -(int)pulseamp[p];
              double value = pow(fabs((double)a), 4.0 / 3.0) * scale;
              x[j + z] = a < 0 ? -value : value;
            }
          }
        }
      }
    }
  return b->bad ? -1 : 0;
}
static inline void cats_aac__stereo(cats_aac__decoder*d, cats_aac__dec_ch*l, cats_aac__dec_ch*r, const uint8_t*mask)
{
  const cats_aac__info*i = &l->info;
  for (unsigned g = 0, win = 0; g < i->ng; win += i->g[g++])for (unsigned k = 0; k < i->max; k++) {
      unsigned ms = mask[g * 64 + k], lb = l->books[g][k], rb = r->books[g][k];
      if (ms && lb < 13 && rb < 13)d->stats.ms_bands++;
      for (unsigned w = 0; w < i->g[g]; w++)for (unsigned j = i->swb[k]; j < i->swb[k + 1]; j++) {
          unsigned at = (win + w) * i->bins + j;
          double a = l->spec[at], b = r->spec[at];
          if (rb >= 14) {
            double f = exp2(-r->sf[g][k] / 4.0);
            if ((rb == 14) != !!ms)f = -f;
            r->spec[at] = a * f;
          } else if (ms && lb < 13 && rb < 13) {
            l->spec[at] = a + b;
            r->spec[at] = a - b;
          } else if (ms && lb == 13 && rb == 13) {
            /* correlated perceptual noise */r->spec[at] = a * exp2((r->sf[g][k] - l->sf[g][k]) / 4.0);
          }
        }
    }
}
/* Reference O(N^2) inverse MDCT, using recurrence rather than a per-coefficient cos().
 * The AAC normalization is 1/N with 2N output samples (encoder uses 2*MDCT). */
static inline void cats_aac__imdct_direct(const double*x, unsigned n, double*y)
{
  const double pi = 3.14159265358979323846;
  for (unsigned j = 0; j < 2 * n; j++) {
    double step = pi * (j + 0.5 + n * 0.5) / n, a = step * 0.5, c = cos(a), s = sin(a), cd = cos(step), sd = sin(step), sum = 0;
    for (unsigned k = 0; k < n; k++) {
      sum += x[k] * c;
      double nc = c * cd - s * sd;
      s = s * cd + c * sd;
      c = nc;
    }
    y[j] = sum / n;
  }
}
/* Fast inverse MDCT: y[j] = 1/n * sum_k x[k] cos(pi/n (j + 1/2 + n/2)(k + 1/2)), j < 2n.
 * Computed as a DCT-IV through an n/2-point complex FFT (O(n log n)), then unfolded using
 * the kernel symmetries c(2n-1-m) = -c(m) and c(m+2n) = -c(m). Same result as
 * cats_aac__imdct_direct to ~1e-12. Supports n = 128 and 1024; others fall back. */
typedef struct {
  int ready;
  unsigned h;
  double tw[1024];          /* exp(-i pi (k + 1/8) / n), k < n/2 */
  double fr[512];           /* exp(-2 pi i j / h), j < h/2 */
  unsigned short rev[512];  /* bit reversal of h points */
} cats_aac__imdct_plan;
static inline const cats_aac__imdct_plan*cats_aac__imdct_get(unsigned n)
{
  static cats_aac__imdct_plan plans[2];
  cats_aac__imdct_plan*p = &plans[n == 1024];
  if (!p->ready) {
    const double pi = 3.14159265358979323846;
    unsigned h = n / 2, bits = 0;
    while ((1u << bits) < h)bits++;
    for (unsigned k = 0; k < h; k++) {
      double a = -pi * (k + 0.125) / n;
      p->tw[2 * k] = cos(a);
      p->tw[2 * k + 1] = sin(a);
    }
    for (unsigned j = 0; j < h / 2; j++) {
      double a = -2.0 * pi * j / h;
      p->fr[2 * j] = cos(a);
      p->fr[2 * j + 1] = sin(a);
    }
    for (unsigned i = 0; i < h; i++) {
      unsigned r = 0;
      for (unsigned b = 0; b < bits; b++)if (i >> b & 1u)r |= 1u << (bits - 1 - b);
      p->rev[i] = (unsigned short)r;
    }
    p->h = h;
    p->ready = 1;
  }
  return p;
}
static inline void cats_aac__imdct(const double*x, unsigned n, double*y)
{
  if (n != 128 && n != 1024) {
    cats_aac__imdct_direct(x, n, y);
    return;
  }
  const cats_aac__imdct_plan*p = cats_aac__imdct_get(n);
  const unsigned h = p->h;
  double z[1024], t[1024];
  for (unsigned k = 0; k < h; k++) {
    double re = x[2 * k], im = x[n - 1 - 2 * k], c = p->tw[2 * k], s = p->tw[2 * k + 1];
    unsigned r = p->rev[k];
    z[2 * r] = re * c - im * s;
    z[2 * r + 1] = re * s + im * c;
  }
  for (unsigned len = 2; len <= h; len <<= 1) {
    unsigned half = len >> 1, step = h / len;
    for (unsigned i = 0; i < h; i += len)
      for (unsigned j = 0; j < half; j++) {
        double wr = p->fr[2 * j * step], wi = p->fr[2 * j * step + 1];
        double *a = z + 2 * (i + j), *b = z + 2 * (i + j + half);
        double tr = b[0] * wr - b[1] * wi, ti = b[0] * wi + b[1] * wr;
        b[0] = a[0] - tr; b[1] = a[1] - ti;
        a[0] += tr; a[1] += ti;
      }
  }
  for (unsigned m = 0; m < h; m++) {
    double c = p->tw[2 * m], s = p->tw[2 * m + 1];
    t[2 * m] = z[2 * m] * c - z[2 * m + 1] * s;
    t[n - 1 - 2 * m] = -(z[2 * m] * s + z[2 * m + 1] * c);
  }
  const double inv = 1.0 / n;
  unsigned half = n / 2;
  /* Four contiguous quarters allow SIMD loads without per-sample branches. */
  for (unsigned j = 0; j < half; j++) {
    y[j] = t[half + j] * inv;
    y[half + j] = -t[n - 1 - j] * inv;
    y[n + j] = -t[half - 1 - j] * inv;
    y[n + half + j] = -t[j] * inv;
  }
}
static inline int cats_aac__synth(cats_aac__decoder*d, cats_aac__dec_ch*c, unsigned ch, double*out, unsigned channels)
{
  if (cats_aac__apply_tns(c, d->fi))return -1;
  const cats_aac__info*i = &c->info;
  double block[2048] = {0};
  unsigned prev = d->shape[ch], cur = i->shape;
  if (i->seq == 2) {
    double shortout[256];
    for (unsigned w = 0; w < 8; w++) {
      cats_aac__imdct(c->spec + w * 128, 128, shortout);
      unsigned pos = 448u+w * 128u;
      for (unsigned j = 0; j < 128; j++) {
        block[pos + j] += shortout[j] * d->win[1][w ? cur : prev][j];
        block[pos + 128 + j] += shortout[128 + j] * d->win[1][cur][127 - j];
      }
    }
  } else {
    cats_aac__imdct(c->spec, 1024, block);
    for (unsigned j = 0; j < 1024; j++) {
      double a = i->seq == 3 ? (j < 448 ? 0 : j < 576?d->win[1][prev][j - 448] : 1) : d->win[0][prev][j];
      double b = i->seq == 1 ? (j < 448 ? 1 : j < 576?d->win[1][cur][575 - j] : 0) : d->win[0][cur][1023 - j];
      block[j] *= a;
      block[1024 + j] *= b;
    }
  }
  for (unsigned j = 0; j < 1024; j++) {
    double v = (block[j] + d->overlap[ch][j]) / 32768.0;
    if (!isfinite(v) || fabs(v) > 1e25)return -1;
    out[j * channels + ch] = v;
    d->overlap[ch][j] = block[j + 1024];
  }
  d->shape[ch] = cur;
  return 0;
}
/* Normative SBR tables of ISO/IEC 14496-3 (4.A): format data. */
static const uint8_t cats_sbr__k0[9][16] = {
  5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 16, 18, 20, 23, 27, 31,
  5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 16, 18, 20, 23, 27, 31,
  6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 19, 21, 23, 26, 30,
  7, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 20, 22, 24, 27, 31,
  8, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 21, 23, 25, 28, 32,
  10, 12, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 25, 27, 29, 32,
  11, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 25, 27, 29, 32,
  12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 26, 28, 30,
  16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
};
static const uint8_t cats_sbr__k2[9][14] = {
  13, 15, 17, 19, 21, 24, 27, 31, 35, 39, 44, 50, 57, 64,
  15, 17, 19, 21, 23, 26, 29, 33, 37, 41, 46, 51, 57, 64,
  20, 22, 24, 26, 28, 31, 34, 37, 41, 45, 49, 54, 59, 64,
  21, 23, 25, 27, 29, 32, 35, 38, 41, 45, 49, 54, 59, 64,
  23, 25, 27, 29, 31, 34, 37, 40, 43, 47, 51, 55, 59, 64,
  32, 34, 36, 38, 40, 42, 44, 46, 49, 52, 55, 58, 61, 64,
  32, 34, 36, 38, 40, 42, 44, 46, 49, 52, 55, 58, 61, 64,
  35, 36, 38, 40, 42, 44, 46, 48, 50, 52, 55, 58, 61, 64,
  48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 60, 62, 64
};
static const uint8_t cats_sbr__goal[9] = {
  21, 23, 32, 43, 46, 64, 85, 93, 128
};
static const uint8_t cats_sbr__hbits[10] = {
  19, 20, 17, 19, 19, 20, 14, 14, 14, 8
};
static const uint8_t cats_sbr__hcnt[10][20] = {
  0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 2, 3, 4, 2, 7, 4, 8, 72, 0,
  0, 2, 2, 2, 2, 2, 1, 3, 3, 2, 4, 4, 4, 3, 2, 5, 6, 13, 15, 46,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 2, 2, 0, 0, 1, 25, 10, 0, 0, 0,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 3, 1, 0, 1, 1, 2, 1, 29, 2, 0,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 2, 1, 2, 5, 1, 4, 2, 3, 34, 0,
  1, 1, 1, 1, 1, 1, 0, 2, 2, 2, 2, 2, 1, 2, 3, 4, 4, 7, 10, 16,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 13, 2, 0, 0, 0, 0, 0, 0,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 6, 8, 0, 0, 0, 0, 0, 0,
  1, 1, 1, 1, 1, 1, 0, 2, 0, 1, 1, 0, 51, 2, 0, 0, 0, 0, 0, 0,
  1, 1, 1, 0, 1, 1, 0, 20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
static const uint16_t cats_sbr__hoff[10] = {
  0, 121, 242, 291, 340, 403, 466, 491, 516, 579
};
static const int8_t cats_sbr__hsym[604] = {
  0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6, 6, -7, 7, -8,
  -9, 8, -10, 9, -11, 10, -12, -13, 11, -14, 12, -15, -16, 13, -19, -18,
  -17, 14, -24, -20, 16, -26, -21, 15, -23, -25, -22, -60, -59, -58, -57, -56,
  -55, -54, -53, -52, -51, -50, -49, -48, -47, -46, -45, -44, -43, -42, -41, -40,
  -39, -38, -37, -36, -35, -34, -33, -32, -31, -30, -29, -28, -27, 17, 18, 19,
  20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
  36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51,
  52, 53, 54, 55, 56, 57, 58, 59, 60, 0, -1, 1, -2, -3, 2, -4,
  3, -5, 4, -6, 5, -7, 6, -8, 7, -9, 8, -10, 9, -11, 10, 11,
  -12, 12, -13, 13, 14, -14, -15, 15, 16, 17, -16, -17, -18, -19, 18, 19,
  -20, -21, 20, 21, -24, -23, -22, -26, -28, 22, 23, 25, -41, -25, 26, 27,
  -30, -27, 24, 28, 44, -51, -46, -44, -43, -37, -33, -31, -29, 30, 37, 42,
  47, 48, -60, -59, -58, -57, -56, -55, -54, -53, -52, -50, -49, -48, -47, -45,
  -42, -40, -39, -38, -36, -35, -34, -32, 29, 31, 32, 33, 34, 35, 36, 38,
  39, 40, 41, 43, 45, 46, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58,
  59, 60, 0, 1, -1, 2, -2, 3, -3, 4, -4, -5, 5, -6, 6, 7,
  -7, 8, -24, -23, -22, -21, -20, -19, -18, -17, -16, -15, -14, -13, -12, -11,
  -10, -9, -8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21,
  22, 23, 24, 0, -1, 1, -2, 2, 3, -3, -4, 4, -5, 5, -6, 6,
  -7, 7, 8, -9, -8, -24, -23, -22, -21, -20, -19, -18, -17, -16, -15, -14,
  -13, -12, -11, -10, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
  21, 22, 23, 24, 0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6,
  -7, 6, -8, 7, -9, -10, 8, 9, 10, -13, -11, -12, -14, 11, 12, -31,
  -30, -29, -28, -27, -26, -25, -24, -23, -22, -21, -20, -19, -18, -17, -16, -15,
  13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28,
  29, 30, 31, 0, -1, 1, -2, 2, -3, 3, -4, 4, -5, 5, -6, 6,
  -7, 7, -8, 8, 9, -9, -10, 10, 11, -11, -12, 12, 13, -13, -15, 14,
  15, -14, 18, -18, -24, -19, 16, 17, -22, -21, -16, 20, 21, 22, 25, -23,
  -20, 24, -31, -30, -29, -28, -27, -26, -25, -17, 19, 23, 26, 27, 28, 29,
  30, 31, 0, 1, -1, -2, 2, 3, -3, -4, 4, -5, -12, -11, -10, -9,
  -8, -7, -6, 5, 6, 7, 8, 9, 10, 11, 12, 0, -1, 1, -2, 2,
  3, -3, -4, 4, -5, 5, 6, -12, -11, -10, -9, -8, -7, -6, 7, 8,
  9, 10, 11, 12, 0, 1, -1, -2, 2, -3, 3, -4, 4, -5, 5, 11,
  -31, -30, -29, -28, -27, -26, -25, -24, -23, -22, -21, -20, -19, -18, -17, -16,
  -15, -14, -13, -12, -11, -10, -9, -8, -7, -6, 6, 7, 8, 9, 10, 12,
  13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28,
  29, 30, 31, 0, -1, 1, -2, 2, -12, -11, -10, -9, -8, -7, -6, -5,
  -4, -3, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12
};
static const int32_t cats_sbr__qwin[640] = {
  0, 5626785, 28501021, 151082577, 775583026, 1833389597, -775583026, 151082577,
  -28501021, 5626785, -1186546, 5985137, 30903292, 148104219, 799679004, 1833032035,
  -751600835, 153722541, -26167087, 5288311, -1206390, 6328516, 33373088, 144853145,
  823849892, 1832022799, -727722657, 156073666, -23904832, 4942918, -1062471, 6684133,
  35932708, 141237995, 848086768, 1830310414, -703969563, 158141985, -21721843, 4608840,
  -1046947, 7030778, 38533025, 137319726, 872376078, 1827931966, -680382716, 159915461,
  -19611965, 4260852, -1050934, 7391397, 41204291, 133058684, 896724080, 1824889771,
  -656936417, 161399772, -17566037, 3940260, -1082485, 7732717, 43922868, 128455293,
  921081489, 1821133946, -633661590, 162630173, -15594128, 3622393, -1122396, 8075381,
  46700801, 123513100, 945441220, 1816732183, -610575598, 163584206, -13699291, 3316406,
  -1173936, 8419732, 49538189, 118210392, 969802871, 1811668376, -587687685, 164293391,
  -11883576, 2985538, -1219299, 8765975, 52433174, 112548291, 994136341, 1805935263,
  -565014394, 164756003, -10140975, 2701080, -1260773, 9076183, 55378416, 106510610,
  1018434073, 1799530596, -542557515, 164976139, -8461327, 2415952, -1316997, 9391100,
  58381368, 100137872, 1042657662, 1792491149, -520338914, 164964105, -6857727, 2123000,
  -1355598, 9708742, 61433531, 93365885, 1066807224, 1784781918, -498364570, 164732073,
  -5331498, 1848649, -1404526, 10008661, 64532454, 86212509, 1090882502, 1776457604,
  -476666787, 164280818, -3873947, 1601599, -1455498, 10293439, 67649516, 78687691,
  1114809221, 1767469213, -455209808, 163636639, -2484238, 1339896, -1490700, 10552220,
  70814150, 70777610, 1138647562, 1757882011, -434060170, 162781055, -1173445, 1096803,
  -1537112, 10821819, 74006785, 62453980, 1162337002, 1747663268, -413168712, 161735011,
  59280, 864693, -1558009, 11039645, 77244463, 53753139, 1185851478, 1736819277,
  -392597065, 160514215, 1252469, 633407, -1597930, 11265950, 80490447, 44667031,
  1209202760, 1725392677, -372332470, 159129320, 2341257, 438735, -1608594, 11482956,
  83763390, 35154577, 1232338673, 1713362616, -352393231, 157543750, 3389735, 235017,
  -1649562, 11638669, 87048071, 25259526, 1255290786, 1700750322, -332775585, 155839148,
  4353846, 28980, -1658898, 11784540, 90333705, 14954402, 1277993951, 1687568483,
  -313482467, 153975152, 5263169, -132571, -1682410, 11913319, 93651234, 4244630,
  1300469612, 1673810499, -294538498, 151962108, 6108895, -310608, -1670714, 12012599,
  96956397, -6890608, 1322658787, 1659528308, -275952261, 149814954, 6891680, -450614,
  -1675824, 12073291, 100253777, -18406458, 1344591630, 1644687904, -257714785, 147541539,
  7602360, -622122, -1675348, 12123661, 103544300, -30341545, 1366224825, 1629313187,
  -239836757, 145186212, 8258451, -751872, -1666013, 12109488, 106812778, -42699304,
  1387547102, 1613433983, -222335324, 142671837, 8858723, -879421, -1638700, 12083056,
  110070596, -55453888, 1408538026, 1597046623, -205199225, 140068999, 9406378, -989201,
  -1617055, 12008112, 113307840, -68618819, 1429180407, 1580163943, -188451898, 137377943,
  9886914, -1105003, -1571820, 11897996, 116490845, -82200643, 1449479133, 1562820251,
  -172093527, 134616689, 10331430, -1194984, -1549493, 11758285, 119652130, -96165783,
  1469384181, 1544999086, -156109885, 131738495, 10702991, -1276919, -1485616, 11561832,
  122753698, -110553355, 1488911053, 1526734264, -140533446, 128814118, 11034260, -1361847,
  -1428166, 11320623, 125824435, -125349764, 1508046494, 1508046494, -125349764, 125824435,
  11320623, -1428166, -1361847, 11034260, 128814118, -140533446, 1526734264, 1488911053,
  -110553355, 122753698, 11561832, -1485616, -1276919, 10702991, 131738495, -156109885,
  1544999086, 1469384181, -96165783, 119652130, 11758285, -1549493, -1194984, 10331430,
  134616689, -172093527, 1562820251, 1449479133, -82200643, 116490845, 11897996, -1571820,
  -1105003, 9886914, 137377943, -188451898, 1580163943, 1429180407, -68618819, 113307840,
  12008112, -1617055, -989201, 9406378, 140068999, -205199225, 1597046623, 1408538026,
  -55453888, 110070596, 12083056, -1638700, -879421, 8858723, 142671837, -222335324,
  1613433983, 1387547102, -42699304, 106812778, 12109488, -1666013, -751872, 8258451,
  145186212, -239836757, 1629313187, 1366224825, -30341545, 103544300, 12123661, -1675348,
  -622122, 7602360, 147541539, -257714785, 1644687904, 1344591630, -18406458, 100253777,
  12073291, -1675824, -450614, 6891680, 149814954, -275952261, 1659528308, 1322658787,
  -6890608, 96956397, 12012599, -1670714, -310608, 6108895, 151962108, -294538498,
  1673810499, 1300469612, 4244630, 93651234, 11913319, -1682410, -132571, 5263169,
  153975152, -313482467, 1687568483, 1277993951, 14954402, 90333705, 11784540, -1658898,
  28980, 4353846, 155839148, -332775585, 1700750322, 1255290786, 25259526, 87048071,
  11638669, -1649562, 235017, 3389735, 157543750, -352393231, 1713362616, 1232338673,
  35154577, 83763390, 11482956, -1608594, 438735, 2341257, 159129320, -372332470,
  1725392677, 1209202760, 44667031, 80490447, 11265950, -1597930, 633407, 1252469,
  160514215, -392597065, 1736819277, 1185851478, 53753139, 77244463, 11039645, -1558009,
  864693, 59280, 161735011, -413168712, 1747663268, 1162337002, 62453980, 74006785,
  10821819, -1537112, 1096803, -1173445, 162781055, -434060170, 1757882011, 1138647562,
  70777610, 70814150, 10552220, -1490700, 1339896, -2484238, 163636639, -455209808,
  1767469213, 1114809221, 78687691, 67649516, 10293439, -1455498, 1601599, -3873947,
  164280818, -476666787, 1776457604, 1090882502, 86212509, 64532454, 10008661, -1404526,
  1848649, -5331498, 164732073, -498364570, 1784781918, 1066807224, 93365885, 61433531,
  9708742, -1355598, 2123000, -6857727, 164964105, -520338914, 1792491149, 1042657662,
  100137872, 58381368, 9391100, -1316997, 2415952, -8461327, 164976139, -542557515,
  1799530596, 1018434073, 106510610, 55378416, 9076183, -1260773, 2701080, -10140975,
  164756003, -565014394, 1805935263, 994136341, 112548291, 52433174, 8765975, -1219299,
  2985538, -11883576, 164293391, -587687685, 1811668376, 969802871, 118210392, 49538189,
  8419732, -1173936, 3316406, -13699291, 163584206, -610575598, 1816732183, 945441220,
  123513100, 46700801, 8075381, -1122396, 3622393, -15594128, 162630173, -633661590,
  1821133946, 921081489, 128455293, 43922868, 7732717, -1082485, 3940260, -17566037,
  161399772, -656936417, 1824889771, 896724080, 133058684, 41204291, 7391397, -1050934,
  4260852, -19611965, 159915461, -680382716, 1827931966, 872376078, 137319726, 38533025,
  7030778, -1046947, 4608840, -21721843, 158141985, -703969563, 1830310414, 848086768,
  141237995, 35932708, 6684133, -1062471, 4942918, -23904832, 156073666, -727722657,
  1832022799, 823849892, 144853145, 33373088, 6328516, -1206390, 5288311, -26167087,
  153722541, -751600835, 1833032035, 799679004, 148104219, 30903292, 5985137, -1186545
};
static const int32_t cats_sbr__ntab[1024] = {
  -2146370248, -1277396664, 2085495553, -1450163822, 303440551, -2042063323, -1009435355, -801882199,
  1733128048, 636807677, -837120885, 1923557061, -22614074, -1437934822, -1959930328, -247453212,
  1177689114, 1615366560, 859192163, -2124492695, -2144648427, -1892943885, -2051514253, 1952250694,
  -981956941, -1217973776, -1566152846, -2104711631, 1623987294, 449904911, 151815124, -1680360825,
  1599794850, -1957839463, -2071037154, -2034524254, 653363941, -1061678700, 1429473215, 1388411219,
  1969178253, 376112376, -1519879807, 1128473739, -1504342690, -973669705, -2136671348, -1934279497,
  2108066388, -1663508598, -1174063252, -55210270, -36284508, 6174154, -1849205675, 913723878,
  -2123710587, -1887232945, 1111465116, 1437241758, -2139645900, -1247854012, -2146825892, 2112479436,
  1186833867, 1276658788, 742625137, 2037520053, 1345703654, -1597791634, -1656777222, -727646016,
  -1966928468, 79197079, -1638218474, -1962195922, 1713441494, -2001046120, 1169800499, -255963001,
  -1839089570, 911174193, -1994634416, 598542542, -251435354, -2143206794, 458632710, -1948117615,
  -1636204139, 2142504028, 2106918607, -2058458849, -1844973422, 2056571349, -2003757770, 1061538913,
  654676601, -1514835703, 1831581307, 1004295033, 1961255640, -2144039028, -126491080, 1519169185,
  609857141, 743749945, 2045653507, -1178827133, -1687198964, -1622822063, -2057063751, -438584767,
  1769766157, 2075642126, -1399846810, -1905569417, -2010981065, 2144708894, 1963383301, -2110772534,
  -1511735804, 1262651627, 12106911, 1326461924, 1912657426, 1133513868, -1474971392, 1735315924,
  1549738930, -1487344111, -1351373830, 292638400, 642922976, -988944775, -1971002559, -1589410988,
  2132423711, 876530027, 1768845744, -1589912007, -2115546988, -2146889455, -2059766849, -2131115538,
  -459800442, -2006282712, -1477929946, -577507881, 1972506637, 200966435, -2062932268, 775222165,
  1109093376, -1532730652, 1312772240, 1008246604, 1016535638, -586975534, 1954173799, 2076953047,
  963034730, 2130552342, 1430543893, 2074258239, 1608942834, -1930155271, -2138283581, 1133560443,
  2091672319, -361977054, 1560871597, -1032097272, 2049390749, 1478533975, -1566851495, -1645153795,
  -1833080859, 1905636743, -1748318629, -2093383554, -1888298958, 1605207685, -1537025581, -2116787692,
  1793670685, 1797498297, -1032640396, -2122755480, 2086046902, 1719997418, 1116537422, 1723304762,
  -18223357, -1646478462, -1509560194, 1188845024, -2059317164, -929119631, 2084761083, 200271259,
  -1984367097, 1836263962, -1492640067, 2118136408, 570354555, 1574412775, 602120986, 312199318,
  -1592104108, 2132673308, -37641007, -1774178733, -1183838438, -2123830058, 2103694284, -2019095195,
  -2130224518, 1439222439, -1453522763, 271259218, 196280853, -441044425, -1538864572, -2099985613,
  1739776148, 1153685089, 872243254, -568417631, -1453420985, 2029416121, 1865084702, -393711033,
  -2136754418, -56567341, 1810955552, 223487710, -197911417, 1493360389, 2146542477, -265397669,
  -1712248401, -1966719743, 2069099929, 2075338034, -1716758096, 1381345295, -248378815, 613919324,
  -857338920, 2021417803, 2127924315, -1977029830, 614852167, -1954962751, -1788912411, -1445909564,
  2048794822, 1055762348, -138509766, 69805262, -2138358013, 910313690, -1406626331, 1772664314,
  -1744925853, -1108686422, -2139889491, 1814420391, 6181330, 1390887817, 1507039372, -439225444,
  2069355665, 874175463, -1479267443, 1961489205, -748947496, 1534855755, 1975257204, 1428236735,
  -2126203123, 1844001723, 1478881611, 1195296202, -2136411268, -430625431, 2023241227, -2140964432,
  -1447718087, 1064039948, -1016604879, -1844781415, 307598071, -2021761327, -628531819, 123678414,
  940466014, -1694471326, -780505646, 1393167891, -187917804, 2097811156, -2072220097, -1158788747,
  1192431971, 1694182572, 1579221158, 2071292482, -663352844, -1732254580, 76772446, -2090051708,
  2120010560, 1039578230, -1754264280, -1950510083, 1457429723, 1745571429, -339486450, 1831364499,
  1733521710, -530802521, 1026255749, -994996773, 2069477481, 826496648, -2129098519, -535695750,
  1784169721, -2035403286, -1261715189, 27719126, 2051665252, -1837323703, -2072126739, -1374839882,
  -2090083580, 265818278, 1962807915, 1244949343, -2145891018, 1526535484, -1865645822, -435760922,
  -563500456, -1465970142, -529664235, -1882103484, 51889128, 583963388, 1762410186, -1827246334,
  1901540372, -1924935685, -390263882, -561613041, 200907329, 1177790049, -1173995256, 2061171427,
  795663965, -1286560468, -1511261429, 1959099206, -743046219, -2135488366, -1476920749, -649374100,
  -576455290, 1784895379, 1053820362, -974092328, 837003078, 2051176697, -2099318279, 113943218,
  -372063415, -1992235017, 2146367709, 1251672560, -1394710024, 1474151040, -258061404, -1227229399,
  -1265886990, -748336471, -897973304, 349533509, 2145028005, 239145830, -1216541200, -1943362457,
  2021598608, 757673393, -1626183636, 1152136781, 441135526, -2027979283, 2147062119, 1714463189,
  624451257, 760075593, -1349881852, 832486927, 932886320, -2116266332, -2110946013, 451433804,
  419039110, -2023784988, -2050345713, 2112362716, 2005312399, -1522179243, -1830416504, -179150558,
  -1855964740, -983440674, 834936898, 2088952464, 1976654002, -1340752479, 1914750800, 1180062785,
  -791011363, 2071426177, 2016310214, -1932055685, 2131756714, -80681698, -2019997672, 887605211,
  2141905003, -361432128, -770934028, -1001440917, 112468814, -550622573, 788203464, -830072559,
  1968237061, -656864325, 1481780972, 1953183008, -830190359, 2136779971, -628156448, 804125131,
  -1292403004, 1863578816, -2092048251, 2071645771, 1899697836, 1234983600, 111646237, 456762506,
  -1148895634, 2088246465, -1061491723, 2108482452, -2124616004, -864344108, -2106281599, -1564589918,
  -587082276, 2146429716, 135523448, -1171228724, -439411172, -305156946, 1422146203, 1557539394,
  -1820300459, 50945115, -1912116509, 1908395306, 2059507867, 1648084762, 1578489042, -80470575,
  -681706550, -791006530, -732524445, 863529434, 1026580586, -846607198, 2110959158, 42730445,
  -664926932, -388194619, 2147324481, -564398906, -2000375243, -2111259090, 2145840228, -1721057686,
  -558864787, -1632082415, -766920414, 414442091, -2145316504, 1602992540, 1858801106, 1193869197,
  717432248, 1850829266, 2126239373, 98835735, -1432248536, -1968031578, 1374750142, 336071116,
  2138260953, 984504989, -1362180380, 452670579, -165503279, -1923746713, 2117206074, 1894976532,
  1720120127, -791388456, 1682942807, 977255379, 186998724, 1738151681, -1864270994, 844977019,
  -847537273, -1434721630, 2101856614, -1556235035, -2040937541, 1923355495, 365184736, 1174309642,
  -1651646682, -2066450877, 2141970650, 916914466, 2049502206, 2083109048, 2138440710, -1161935246,
  602546542, -1833122550, 1830869922, -1386578818, -1086810123, -1414032415, -2087584642, -495965924,
  2049215832, -2131165931, -2081482253, 1584320125, 662974657, 891526989, -526645445, 1357352117,
  -726134339, -830255392, -125130188, -149051991, -491740715, 2084237105, -397497398, 1021466980,
  -225233197, -1884845268, -1543752683, 1675702589, 2143057120, 1933622419, 1236162619, -1954947509,
  620829929, 2068193913, 906001840, 1033984412, 2004354930, -934950469, -2084935490, 1860503505,
  788617656, 1402127597, -1741459466, 188514065, -563512660, -1992308528, 1803811059, 1199151629,
  -2145542660, -2062112706, 1603085036, 260809604, -1605772213, -577631483, 2056895647, -1697541308,
  2050252218, -184442561, 1046003481, 2147463066, 994972945, 235452817, -1642760672, 1915790118,
  1232599551, 757840609, 1618651132, 2076728671, -1270760514, -1919965710, 1612500518, -635927310,
  -2117587612, 537620636, -875337026, -1933713965, 1437295059, 2118052243, -2093016918, -4085014,
  1935860074, 2142789042, -1873878964, 2131025062, -1965580218, -337127177, -70990201, -798976936,
  155113847, -1907072891, 2136703542, 2085085464, -1608571327, 2147171912, 98467034, 2143453625,
  -1912440580, -682726137, -1799207856, 2096752193, 718436465, -1851807723, -2141203963, 2002270591,
  -490217428, 405332372, 1444140798, -78301793, -110521066, -1988563418, 2146351833, 2010586498,
  1437764448, 2123986432, -2138957205, -958952719, 1763189419, 2137621152, 2130014105, 1546682176,
  -1401975946, 1120701348, 2016174553, -1608364592, 2077373649, 1951886907, -477299046, 1226729199,
  -947744315, -1990477697, -1840285559, 1907921812, 1971025821, -995506684, 1558149161, -2145326625,
  -2141289915, 1250083736, 1667284322, 2025545980, 165728276, 1259250048, -1203660917, 1772152932,
  2113100151, 847556829, 1021062909, 1473453918, 1410361804, 393668910, 70295203, -1609176275,
  -830735684, 1102461176, -2090495186, -2073381812, -1144225589, -1963299668, 2143560426, 1312833472,
  -1079207186, -1907595511, 42861051, 1830161051, 2145988612, 2031066332, 1780430752, -135794896,
  -1259729148, 2079639782, -377393121, -1034376749, 1791737786, -279676473, 127699928, 440471382,
  1750316953, -2033365247, -965860426, 878204261, -1927290867, 2144188954, 852062587, -1607491768,
  -162971429, 1591204081, 1639457714, 896502040, -1599662818, 2034223465, 1393289963, 887698032,
  1338301877, -1999271060, 906577780, -165630848, 58079858, -116340314, 1718025005, 1965853672,
  -1704067624, -777580163, 1371648468, 174552893, 1135815289, 1289539717, 1594260784, 96463146,
  2128073219, -417710971, -1726841630, -1900819772, -1387545366, 1550454736, 250348719, -1796645676,
  -2041251551, -2081768611, -1336354870, 1777413436, 64520626, -2141876489, -2104259405, 784392662,
  -2147204062, -773558191, 1913636607, -2102263018, 223509250, 1661245973, 2060827053, -760978403,
  1091850118, 2063896954, 365208256, -1650427626, 555611466, 2145192367, -23965889, 2115185918,
  -1709369130, 2086031499, -2131693393, -2137665834, -2143825705, 40311249, -1520440253, 723287223,
  -1513268543, 2003017645, 2144176994, -2120119257, -1360752338, -353767746, -349142562, -2060277030,
  -937282002, -2035922519, -2144229603, 2066849222, -360701210, -2125740631, -1889339487, -1540298217,
  948824827, -2009378427, 2003820860, -2145621953, -2017387624, -1211382204, -1902455832, 1022730508,
  2146870836, -1801523050, -1618695556, 17494335, 2016222696, -242333398, 1828076289, 1124191617,
  852581534, 1756204271, -795094314, -1869849579, -773627296, 744226256, -2005509479, -1814119906,
  -1402281150, -395986868, 256845895, 2145322137, 2024917427, 1785931294, 1612355318, -763070157,
  1218095240, -517046125, 1006262879, -647256585, 2089766029, -2137781137, -822485734, 2115634527,
  881022347, 45456580, 206975806, 94746643, -1831443833, 1964422777, 1908400191, -2141798552,
  -1035139292, -2078884621, 592116699, 1259171740, -1414958285, 1263485622, 2122531755, 2147362307,
  -443484356, 1172376694, -1334154632, -1286207021, 436370941, -1865716192, -2100036040, 2067829335,
  238639866, 461381779, -888378279, 605951975, 518253066, 1101538050, -1425787638, -177160521,
  -1153152101, -2097015719, -2087885348, 474193028, 1876739156, -274795739, 409103388, 34415903,
  -995432570, -2045457592, -151700314, -2028938325, -1985221619, -224575039, -1800076490, -36400776,
  1615222993, -2146531906, -904155015, 2141490923, -1548223746, -751811733, 1693147212, 1134975150,
  2091520823, -573291034, 2130442581, -1224283023, 1649044307, -1643240673, -1760988600, -1579048582,
  1759325764, 2141007380, -573804428, 1479688599, -930102234, 1832272046, 2130195968, 1973027440,
  -1732847532, -700671100, 925136034, -470708995, 1454050267, -2050376066, 1205850091, -1518138047,
  232612483, -185302867, 1959136824, -1417067581, -1051684889, 1208802361, -1911983262, -1538812994,
  1401650712, 1415535425, 1448251765, -1754158722, -1025870815, -360552974, -2141384349, -2009309912,
  -1951839160, 1332178533, -142133837, -511363471, 2135248723, 403996549, 2097799517, -615566188,
  2036107635, -2093939150, -2049440228, -1709568321, -1054517188, 706419349, 2144931903, 1911131250,
  1083387607, -1846730118, 1012815374, -401154327, -1333191808, 1610627258, -942036979, 2147442185,
  2118075217, -1150598108, -1320924972, -1922320415, -82495962, -1500850889, -646438906, -164664943,
  899393729, 46989067, -1849744810, 2124880973, 1443685855, -289789797, -1519074073, -1643841810,
  2019599852, 193836194, -1769233449, 191657951, -688712323, 1076821786, 1236803763, -2125287749,
  -780095306, 159778004, 2147033636, -303445610, -1983545247, -2104089404, -957931865, -1164650219,
  949763318, 1531730438, 78853606, 1365936811, 1120458713, -1833882890, -2033691489, -39220529,
  -2120846410, 1767136684, 1877647920, 1919839551, -2006008322, 888501002, 2062957474, 1999666111,
  2094532144, 1850077152, 2139805675, 1507319705, -2033776314, -635226583, 1967090879, -2107708608
};

/* ---- HE-AAC v1: spectral band replication (ISO/IEC 14496-3, 4.6.18) ----
 * The core (AAC-LC, 1024 samples at fs) is followed by SBR: a 32-band complex QMF analysis of the core
 * output, high frequency generation by patching with inverse filtering, envelope / noise / sinusoid
 * adjustment, and a 64-band QMF synthesis giving 2048 samples at 2*fs.  Written from the standard's
 * algorithm descriptions; the tables above are the normative numeric data of the standard. */
#define CATS_SBR_E 5          /* max envelopes per frame */
#define CATS_SBR_PI 3.14159265358979323846
#ifndef CATS_SBR_EK
#define CATS_SBR_EK 0.125   /* envelope energies are referred to the unscaled QMF analysis above */
#endif
#ifndef CATS_SBR_ANA
#define CATS_SBR_ANA 1.0
#endif
#ifndef CATS_SBR_SYN
#define CATS_SBR_SYN (1.0 / 32.0)
#endif

typedef struct cats_sbr_hdr {
  unsigned amp_res, start, stop, xover, fscale, alter, nbands, lbands, lgains, interp, smooth, count;
} cats_sbr_hdr;
typedef struct cats_sbr_freq {
  int nmaster, nhigh, nlow, nq, kstart, m, npatch, nlim;
  uint8_t master[66], high[66], low[66], noise[8], lim[80], pn[8], ps[8];
} cats_sbr_freq;
typedef struct cats_sbr_chan {
  int cls, nenv, nnoise, ptr, la, ampf;
  int fres[CATS_SBR_E], te[CATS_SBR_E + 1], tq[3];
  uint8_t dtenv[CATS_SBR_E], dtnoise[2], invf[8], addh[64];
  int addh_flag;
  int16_t envq[CATS_SBR_E][64], noiq[2][8];
  double E[CATS_SBR_E][64], Q[2][8];
  int prev_nenv, prev_fres, prev_nnoise, la_prev, reset;
  int16_t penv[64], pnoi[8];
  uint8_t invf_prev[8], addh_prev[64];
  double chirp[8], gt[5][48], qt[5][48];
  int gi, noise_idx, sin_idx, got;
  double ax[320], sv[1280];
  double x[40][64][2];
} cats_sbr_chan;
typedef struct cats_sbr_el {
  cats_sbr_hdr hdr;
  cats_sbr_freq fq;
  int coupling, kstart_prev;
} cats_sbr_el;
typedef struct cats_sbr {
  unsigned ridx;          /* index of the output rate in cats_sbr__rates */
  cats_sbr_el el[8];
  cats_sbr_chan *ch;      /* two per element */
} cats_sbr;

static const unsigned cats_sbr__rates[9] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000};
static const double cats_sbr__newbw[4][4] = {{0, 0.6, 0.9, 0.98}, {0.6, 0.75, 0.9, 0.98}, {0, 0.75, 0.9, 0.98}, {0, 0.75, 0.9, 0.98}};
static const double cats_sbr__hsmooth[5] = {1.0 / 3.0, 0.30150283239582, 0.21816949906249, 0.11516383427084, 0.03183050093751};
static const double cats_sbr__limgain[4] = {0.70795 * 0.70795, 1.0, 1.41254 * 1.41254, 1e30};

typedef struct cats_sbr_tab {
  int ready;
  double c[640], ac[32][64], as[32][64], sc[64][128], ss[64][128];
} cats_sbr_tab;
static inline const cats_sbr_tab *cats_sbr__tab(void)
{
  static cats_sbr_tab t;
  if (!t.ready) {
    for (unsigned j = 0; j < 10; j++)
      for (unsigned k = 0; k < 64; k++)t.c[j * 64 + k] = cats_sbr__qwin[k * 10 + j] / 2147483648.0;
    for (unsigned k = 0; k < 32; k++)
      for (unsigned n = 0; n < 64; n++) {
        double a = CATS_SBR_PI / 64.0 * (k + 0.5) * (2.0 * n - 1.0);
        t.ac[k][n] = cos(a);
        t.as[k][n] = sin(a);
      }
    for (unsigned k = 0; k < 64; k++)
      for (unsigned n = 0; n < 128; n++) {
        double a = CATS_SBR_PI / 128.0 * (k + 0.5) * (2.0 * n - 255.0);
        t.sc[k][n] = cos(a);
        t.ss[k][n] = sin(a);
      }
    t.ready = 1;
  }
  return &t;
}

static inline int cats_sbr__huff(cats_aac__br *b, unsigned t)
{
  unsigned code = 0, first = 0, idx = 0;
  for (unsigned len = 1; len <= cats_sbr__hbits[t]; len++) {
    unsigned cnt = cats_sbr__hcnt[t][len - 1];
    code = (code << 1) | cats_aac__get(b, 1);
    if (code - first < cnt)return cats_sbr__hsym[cats_sbr__hoff[t] + idx + (code - first)];
    idx += cnt;
    first = (first + cnt) << 1;
  }
  b->bad = 1;
  return 0;
}
static inline void cats_sbr__sort(uint8_t *v, int n)
{
  for (int i = 1; i < n; i++) {
    uint8_t x = v[i];
    int j = i - 1;
    while (j >= 0 && v[j] > x) {
      v[j + 1] = v[j];
      j--;
    }
    v[j + 1] = x;
  }
}
static inline int cats_sbr__round(double x) { return (int)floor(x + 0.5); }

/* frequency band tables, 4.6.18.3.2 */
static inline int cats_sbr__freq_tables(const cats_sbr_hdr *h, cats_sbr_freq *f, unsigned ridx)
{
  int k0 = cats_sbr__k0[ridx][h->start], k2;
  if (h->stop == 14)k2 = 2 * k0;
  else if (h->stop == 15)k2 = 3 * k0;
  else k2 = cats_sbr__k2[ridx][h->stop];
  if (k2 > 64)k2 = 64;
  if (k2 <= k0)return -1;
  memset(f, 0, sizeof(*f));
  int nm = 0;
  if (h->fscale == 0) {
    int dk = h->alter ? 2 : 1, nb = h->alter ? 2 * ((k2 - k0 + 2) >> 2) : 2 * ((k2 - k0) >> 1);
    int vdk[64];
    if (nb <= 0 || nb > 62)return -1;
    int diff = k2 - (k0 + nb * dk);
    for (int k = 0; k < nb; k++)vdk[k] = dk;
    if (diff > 0)for (int k = nb - 1; diff; k--, diff--)vdk[k]++;
    else if (diff < 0)for (int k = 0; diff; k++, diff++)vdk[k]--;
    f->master[0] = (uint8_t)k0;
    for (int k = 1; k <= nb; k++)f->master[k] = (uint8_t)(f->master[k - 1] + vdk[k - 1]);
    nm = nb;
  } else {
    static const int bt[3] = {12, 10, 8};
    int bands = bt[h->fscale - 1], two = k2 * 10000 > 22449 * k0, k1 = two ? 2 * k0 : k2;
    double warp = h->alter ? 1.3 : 1.0;
    int nb0 = 2 * cats_sbr__round(bands * log2((double)k1 / k0) / 2.0);
    uint8_t d0[64], d1[64];
    int vlast = k0, max0 = 0;
    if (nb0 <= 0 || nb0 > 60)return -1;
    for (int k = 0; k < nb0; k++) {
      int vc = cats_sbr__round(k0 * pow((double)k1 / k0, (k + 1.0) / nb0));
      d0[k] = (uint8_t)(vc - vlast);
      vlast = vc;
    }
    cats_sbr__sort(d0, nb0);
    max0 = d0[nb0 - 1];
    f->master[0] = (uint8_t)k0;
    for (int k = 1; k <= nb0; k++)f->master[k] = (uint8_t)(f->master[k - 1] + d0[k - 1]);
    nm = nb0;
    if (two) {
      int nb1 = 2 * cats_sbr__round(bands * log2((double)k2 / k1) / (2.0 * warp));
      if (nb1 <= 0 || nb0 + nb1 > 62)return -1;
      vlast = k1;
      for (int k = 0; k < nb1; k++) {
        int vc = cats_sbr__round(k1 * pow((double)k2 / k1, (k + 1.0) / nb1));
        d1[k] = (uint8_t)(vc - vlast);
        vlast = vc;
      }
      cats_sbr__sort(d1, nb1);
      if (d1[0] < max0) {
        int change = max0 - d1[0];
        if (change > (d1[nb1 - 1] - d1[0]) >> 1)change = (d1[nb1 - 1] - d1[0]) >> 1;
        d1[0] = (uint8_t)(d1[0] + change);
        d1[nb1 - 1] = (uint8_t)(d1[nb1 - 1] - change);
        cats_sbr__sort(d1, nb1);
      }
      for (int k = 0; k < nb1; k++)f->master[nb0 + k + 1] = (uint8_t)(f->master[nb0 + k] + d1[k]);
      nm += nb1;
    }
  }
  f->nmaster = nm;
  f->nhigh = nm - (int)h->xover;
  if (f->nhigh <= 0 || f->nhigh > 48)return -1;
  for (int k = 0; k <= f->nhigh; k++)f->high[k] = f->master[k + h->xover];
  f->kstart = f->high[0];
  f->m = f->high[f->nhigh] - f->high[0];
  if (f->kstart + f->m > 64 || f->kstart > 32 + 31)return -1;
  f->nlow = f->nhigh - (f->nhigh >> 1);
  f->low[0] = f->high[0];
  for (int k = 1; k <= f->nlow; k++)f->low[k] = f->high[2 * k - (f->nhigh & 1)];
  /* noise floor bands */
  int nq = cats_sbr__round(h->nbands * log2((double)k2 / f->kstart));
  if (nq < 1)nq = 1;
  if (nq > 5)return -1;
  f->nq = nq;
  f->noise[0] = f->low[0];
  for (int k = 1, il = 0; k <= nq; k++) {
    int i = il + (f->nlow - il) / (nq + 1 - k);
    f->noise[k] = f->low[i];
    il = i;
  }
  /* patches */
  {
    int msb = k0, usb = f->kstart, np = 0, k, j, sb, odd;
    int goal = cats_sbr__goal[ridx];
    if (goal < f->kstart + f->m) {
      k = 0;
      for (int i = 0; f->master[i] < goal; i++)k = i + 1;
    } else k = nm;
    do {
      j = k + 1;
      do {
        j--;
        sb = f->master[j];
        odd = (sb - 2 + k0) & 1;
      } while (sb > k0 - 1 + msb - odd);
      f->pn[np] = (uint8_t)(sb - usb > 0 ? sb - usb : 0);
      f->ps[np] = (uint8_t)(k0 - odd - f->pn[np]);
      if (f->pn[np] < 3 && np > 0)break;
      if (f->pn[np] > 0) {
        usb = sb;
        msb = sb;
        np++;
      } else msb = f->kstart;
      if (f->master[k] - sb < 3)k = nm;
    } while (sb != f->kstart + f->m && np <= 5);
    f->npatch = np;
    if (np < 1 || np > 5)return -1;
  }
  /* limiter bands */
  {
    uint8_t pb[8];
    if (h->lbands == 0) {
      f->lim[0] = (uint8_t)(f->low[0] - f->kstart);
      f->lim[1] = (uint8_t)(f->low[f->nlow] - f->kstart);
      f->nlim = 1;
    } else {
      static const double lb[3] = {1.2, 2.0, 3.0};
      double bands = lb[h->lbands - 1] * 100.0;
      int nl = f->nlow + f->npatch - 1;
      pb[0] = (uint8_t)f->kstart;
      for (int k = 1; k < f->npatch; k++)pb[k] = (uint8_t)(pb[k - 1] + f->pn[k - 1]);
      pb[f->npatch] = f->low[f->nlow];
      for (int k = 0; k <= f->nlow; k++)f->lim[k] = f->low[k];
      for (int k = 1; k < f->npatch; k++)f->lim[k + f->nlow] = pb[k];
      cats_sbr__sort(f->lim, nl + 1);
      for (int k = 1; k <= nl;) {
        double oct = bands * log2((double)f->lim[k] / f->lim[k - 1]);
        if (oct < 49.0) {
          int a = 0, bf = 0;
          for (int q = 0; q <= f->npatch; q++) {
            if (pb[q] == f->lim[k])a = 1;
            if (pb[q] == f->lim[k - 1])bf = 1;
          }
          if (f->lim[k] == f->lim[k - 1] || !a) {
            for (int q = k; q < nl; q++)f->lim[q] = f->lim[q + 1];
            nl--;
          } else if (!bf) {
            for (int q = k - 1; q < nl; q++)f->lim[q] = f->lim[q + 1];
            nl--;
          } else k++;
        } else k++;
      }
      for (int k = 0; k <= nl; k++)f->lim[k] = (uint8_t)(f->lim[k] - f->kstart);
      f->nlim = nl;
    }
  }
  return 0;
}

static inline int cats_sbr__clog2(unsigned v) { return v <= 1 ? 0 : v <= 2 ? 1 : v <= 4 ? 2 : 3; }

/* sbr_grid(), 4.6.18.3.3 */
static inline void cats_sbr__grid(cats_aac__br *b, cats_sbr_chan *c, unsigned amp_res)
{
  int abs_lead = 0, abs_trail = 0, nlead = 0, ntrail = 0, rl[4] = {0}, rt[4] = {0}, mid = 0;
  c->ampf = (int)amp_res;
  c->cls = (int)cats_aac__get(b, 2);
  switch (c->cls) {
  case 0: {
    unsigned lg = cats_aac__get(b, 2);
    c->nenv = 1 << lg;
    if (c->nenv == 1)c->ampf = 0;
    unsigned fr = cats_aac__get(b, 1);
    for (int e = 0; e < c->nenv; e++)c->fres[e] = (int)fr;
    abs_trail = 16;
    nlead = c->nenv - 1;
    for (int r = 0; r < nlead; r++)rl[r] = 16 / c->nenv;
    mid = c->nenv >> 1;
    break;
  }
  case 1: {
    abs_trail = (int)cats_aac__get(b, 2) + 16;
    unsigned nr = cats_aac__get(b, 2);
    c->nenv = (int)nr + 1;
    ntrail = (int)nr;
    for (unsigned r = 0; r < nr; r++)rt[r] = 2 * (int)cats_aac__get(b, 2) + 2;
    c->ptr = (int)cats_aac__get(b, cats_sbr__clog2(c->nenv + 1));
    for (int e = c->nenv - 1; e >= 0; e--)c->fres[e] = (int)cats_aac__get(b, 1);
    mid = c->ptr > 1 ? c->nenv + 1 - c->ptr : c->nenv - 1;
    break;
  }
  case 2: {
    abs_lead = (int)cats_aac__get(b, 2);
    abs_trail = 16;
    unsigned nr = cats_aac__get(b, 2);
    c->nenv = (int)nr + 1;
    nlead = (int)nr;
    for (unsigned r = 0; r < nr; r++)rl[r] = 2 * (int)cats_aac__get(b, 2) + 2;
    c->ptr = (int)cats_aac__get(b, cats_sbr__clog2(c->nenv + 1));
    for (int e = 0; e < c->nenv; e++)c->fres[e] = (int)cats_aac__get(b, 1);
    mid = c->ptr == 0 ? 1 : c->ptr == 1 ? c->nenv - 1 : c->ptr - 1;
    break;
  }
  default: {
    abs_lead = (int)cats_aac__get(b, 2);
    abs_trail = (int)cats_aac__get(b, 2) + 16;
    unsigned n0 = cats_aac__get(b, 2), n1 = cats_aac__get(b, 2);
    c->nenv = (int)(n0 + n1) + 1;
    nlead = (int)n0;
    ntrail = (int)n1;
    for (unsigned r = 0; r < n0; r++)rl[r] = 2 * (int)cats_aac__get(b, 2) + 2;
    for (unsigned r = 0; r < n1; r++)rt[r] = 2 * (int)cats_aac__get(b, 2) + 2;
    c->ptr = (int)cats_aac__get(b, cats_sbr__clog2(n0 + n1 + 2));
    for (int e = 0; e < c->nenv; e++)c->fres[e] = (int)cats_aac__get(b, 1);
    mid = c->ptr > 1 ? c->nenv + 1 - c->ptr : c->nenv - 1;
    break;
  }
  }
  if (c->nenv > CATS_SBR_E || c->nenv < 1) {
    b->bad = 1;
    c->nenv = 1;
    return;
  }
  c->te[0] = abs_lead * 2;
  {
    int border = abs_lead, rel = 0;
    for (int e = 1; e <= nlead; e++) {
      border += rl[rel++];
      c->te[e] = border * 2;
    }
    border = abs_trail;
    rel = 0;
    for (int e = c->nenv - 1; e > nlead; e--) {
      border -= rt[rel++];
      c->te[e] = border * 2;
    }
    (void)ntrail;
  }
  c->te[c->nenv] = abs_trail * 2;
  if (c->nenv > 1) {
    c->nnoise = 2;
    c->tq[0] = c->te[0];
    c->tq[1] = c->te[mid];
    c->tq[2] = c->te[c->nenv];
  } else {
    c->nnoise = 1;
    c->tq[0] = c->te[0];
    c->tq[1] = c->te[1];
  }
  if ((c->cls == 1 || c->cls == 3) && c->ptr > 0)c->la = c->nenv + 1 - c->ptr;
  else if (c->cls == 2 && c->ptr > 1)c->la = c->ptr - 1;
  else c->la = -1;
}

/* envelope / noise floor data, 4.6.18.3.5 */
static inline void cats_sbr__envelope(cats_aac__br *b, cats_sbr_chan *c, const cats_sbr_freq *f, int coupled_r)
{
  int th, fh, start_bits, dsh = coupled_r ? 1 : 0;
  if (c->ampf) {
    th = coupled_r ? 6 : 4;
    fh = coupled_r ? 7 : 5;
    start_bits = coupled_r ? 5 : 6;
  } else {
    th = coupled_r ? 2 : 0;
    fh = coupled_r ? 3 : 1;
    start_bits = coupled_r ? 6 : 7;
  }
  for (int e = 0; e < c->nenv; e++) {
    int nb = c->fres[e] ? f->nhigh : f->nlow, fr = c->fres[e];
    int frp = e == 0 ? c->prev_fres : c->fres[e - 1];
    const int16_t *last = e == 0 ? c->penv : c->envq[e - 1];
    int16_t *q = c->envq[e];
    int16_t tmp[64];
    if (e == 0) {
      memcpy(tmp, c->penv, sizeof(tmp));
      last = tmp;
    }
    if (!c->dtenv[e]) {
      q[0] = (int16_t)((int)cats_aac__get(b, (unsigned)start_bits) << dsh);
      for (int k = 1; k < nb; k++)q[k] = (int16_t)(q[k - 1] + (cats_sbr__huff(b, (unsigned)fh) << dsh));
    } else if (fr == frp) {
      for (int k = 0; k < nb; k++)q[k] = (int16_t)(last[k] + (cats_sbr__huff(b, (unsigned)th) << dsh));
    } else if (fr == 0 && frp == 1) {
      for (int k = 0; k < nb; k++) {
        int v = cats_sbr__huff(b, (unsigned)th) << dsh;
        for (int i = 0; i < f->nhigh; i++)
          if (f->high[i] == f->low[k]) {
            v += last[i];
            break;
          }
        q[k] = (int16_t)v;
      }
    } else {
      for (int k = 0; k < nb; k++) {
        int v = cats_sbr__huff(b, (unsigned)th) << dsh;
        for (int i = 0; i < f->nlow; i++)
          if (f->low[i] <= f->high[k] && f->high[k] < f->low[i + 1]) {
            v += last[i];
            break;
          }
        q[k] = (int16_t)v;
      }
    }
  }
  c->prev_nenv = c->nenv;
  c->prev_fres = c->fres[c->nenv - 1];
  memcpy(c->penv, c->envq[c->nenv - 1], sizeof(c->penv));
}
static inline void cats_sbr__noise(cats_aac__br *b, cats_sbr_chan *c, const cats_sbr_freq *f, int coupled_r)
{
  int th = coupled_r ? 9 : 8, fh = coupled_r ? 7 : 5, dsh = coupled_r ? 1 : 0;
  for (int n = 0; n < c->nnoise; n++) {
    const int16_t *last = n == 0 ? c->pnoi : c->noiq[n - 1];
    int16_t tmp[8];
    int16_t *q = c->noiq[n];
    if (n == 0) {
      memcpy(tmp, c->pnoi, sizeof(tmp));
      last = tmp;
    }
    if (!c->dtnoise[n]) {
      q[0] = (int16_t)((int)cats_aac__get(b, 5) << dsh);
      for (int k = 1; k < f->nq; k++)q[k] = (int16_t)(q[k - 1] + (cats_sbr__huff(b, (unsigned)fh) << dsh));
    } else {
      for (int k = 0; k < f->nq; k++)q[k] = (int16_t)(last[k] + (cats_sbr__huff(b, (unsigned)th) << dsh));
    }
  }
  c->prev_nnoise = c->nnoise;
  memcpy(c->pnoi, c->noiq[c->nnoise - 1], sizeof(c->pnoi));
}
static inline void cats_sbr__dequant(cats_sbr_chan *c, const cats_sbr_freq *f)
{
  for (int e = 0; e < c->nenv; e++) {
    int nb = c->fres[e] ? f->nhigh : f->nlow;
    for (int k = 0; k < nb; k++)c->E[e][k] = CATS_SBR_EK * 64.0 * pow(2.0, (double)c->envq[e][k] / (c->ampf ? 1.0 : 2.0));
  }
  for (int n = 0; n < c->nnoise; n++)
    for (int k = 0; k < f->nq; k++)c->Q[n][k] = pow(2.0, 6.0 - (double)c->noiq[n][k]);
}
static inline void cats_sbr__uncouple(cats_sbr_chan *l, cats_sbr_chan *r, const cats_sbr_freq *f)
{
  int sc = l->ampf ? 0 : 1;
  for (int e = 0; e < l->nenv; e++) {
    int nb = l->fres[e] ? f->nhigh : f->nlow;
    for (int k = 0; k < nb; k++) {
      int e1 = r->envq[e][k] >> sc;
      e1 = e1 < 0 ? 0 : e1 > 24 ? 24 : e1;
      double base = l->E[e][k];
      l->E[e][k] = base * 2.0 / (1.0 + pow(2.0, 12.0 - e1));
      r->E[e][k] = base * 2.0 / (1.0 + pow(2.0, 12.0 - (24 - e1)));
    }
  }
  for (int n = 0; n < l->nnoise; n++)
    for (int k = 0; k < f->nq; k++) {
      int q1 = r->noiq[n][k];
      q1 = q1 < 0 ? 0 : q1 > 24 ? 24 : q1;
      double base = l->Q[n][k];
      l->Q[n][k] = base * 2.0 / (1.0 + pow(2.0, 12.0 - q1));
      r->Q[n][k] = base * 2.0 / (1.0 + pow(2.0, 12.0 - (24 - q1)));
    }
}

/* sbr_extension_data(): returns 0 when the frame carried usable SBR data for element `e` */
static inline int cats_sbr__parse(cats_sbr *s, unsigned e, int cpe, cats_aac__br *b, int crc)
{
  cats_sbr_el *el = &s->el[e];
  cats_sbr_chan *c0 = &s->ch[2 * e], *c1 = &s->ch[2 * e + 1];
  if (crc)cats_aac__skip(b, 10);
  if (cats_aac__get(b, 1)) {
    cats_sbr_hdr h = el->hdr;
    cats_sbr_hdr n;
    memset(&n, 0, sizeof(n));
    n.count = h.count + 1;
    n.amp_res = cats_aac__get(b, 1);
    n.start = cats_aac__get(b, 4);
    n.stop = cats_aac__get(b, 4);
    n.xover = cats_aac__get(b, 3);
    cats_aac__get(b, 2);
    unsigned x1 = cats_aac__get(b, 1), x2 = cats_aac__get(b, 1);
    n.fscale = 2;
    n.alter = 1;
    n.nbands = 2;
    n.lbands = 2;
    n.lgains = 2;
    n.interp = 1;
    n.smooth = 1;
    if (x1) {
      n.fscale = cats_aac__get(b, 2);
      n.alter = cats_aac__get(b, 1);
      n.nbands = cats_aac__get(b, 2);
    }
    if (x2) {
      n.lbands = cats_aac__get(b, 2);
      n.lgains = cats_aac__get(b, 2);
      n.interp = cats_aac__get(b, 1);
      n.smooth = cats_aac__get(b, 1);
    }
    if (b->bad)return -1;
    int changed = !h.count || n.start != h.start || n.stop != h.stop || n.fscale != h.fscale || n.alter != h.alter ||
                  n.xover != h.xover || n.nbands != h.nbands;
    if (changed) {
      cats_sbr_freq f;
      if (cats_sbr__freq_tables(&n, &f, s->ridx))return -1;
      el->kstart_prev = h.count ? el->fq.kstart : f.kstart;
      el->fq = f;
      c0->reset = 1;
      c1->reset = 1;
    }
    el->hdr = n;
  }
  if (!el->hdr.count)return -1;
  const cats_sbr_freq *f = &el->fq;
  const cats_sbr_hdr *h = &el->hdr;
  if (cats_aac__get(b, 1))cats_aac__skip(b, cpe ? 8 : 4);
  if (!cpe) {
    cats_sbr__grid(b, c0, h->amp_res);
    for (int i = 0; i < c0->nenv; i++)c0->dtenv[i] = (uint8_t)cats_aac__get(b, 1);
    for (int i = 0; i < c0->nnoise; i++)c0->dtnoise[i] = (uint8_t)cats_aac__get(b, 1);
    for (int i = 0; i < f->nq; i++)c0->invf[i] = (uint8_t)cats_aac__get(b, 2);
    cats_sbr__envelope(b, c0, f, 0);
    cats_sbr__noise(b, c0, f, 0);
    cats_sbr__dequant(c0, f);
    c0->addh_flag = (int)cats_aac__get(b, 1);
    memset(c0->addh, 0, sizeof(c0->addh));
    if (c0->addh_flag)for (int i = 0; i < f->nhigh; i++)c0->addh[i] = (uint8_t)cats_aac__get(b, 1);
    if (cats_aac__get(b, 1)) {
      unsigned n = cats_aac__get(b, 4);
      if (n == 15)n += cats_aac__get(b, 8);
      if (cats_aac__get(b, 2) == 2 || 1)cats_aac__skip(b, 0);   /* extension payload (PS) is ignored */
    }
  } else {
    int cp = (int)cats_aac__get(b, 1);
    el->coupling = cp;
    if (cp) {
      cats_sbr__grid(b, c0, h->amp_res);
      c1->cls = c0->cls; c1->nenv = c0->nenv; c1->nnoise = c0->nnoise; c1->ptr = c0->ptr; c1->la = c0->la; c1->ampf = c0->ampf;
      memcpy(c1->fres, c0->fres, sizeof(c0->fres));
      memcpy(c1->te, c0->te, sizeof(c0->te));
      memcpy(c1->tq, c0->tq, sizeof(c0->tq));
      for (int i = 0; i < c0->nenv; i++)c0->dtenv[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < c0->nnoise; i++)c0->dtnoise[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < c1->nenv; i++)c1->dtenv[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < c1->nnoise; i++)c1->dtnoise[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < f->nq; i++)c0->invf[i] = c1->invf[i] = (uint8_t)cats_aac__get(b, 2);
      cats_sbr__envelope(b, c0, f, 0);
      cats_sbr__noise(b, c0, f, 0);
      cats_sbr__envelope(b, c1, f, 1);
      cats_sbr__noise(b, c1, f, 1);
      cats_sbr__dequant(c0, f);
      cats_sbr__uncouple(c0, c1, f);
    } else {
      cats_sbr__grid(b, c0, h->amp_res);
      cats_sbr__grid(b, c1, h->amp_res);
      for (int i = 0; i < c0->nenv; i++)c0->dtenv[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < c0->nnoise; i++)c0->dtnoise[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < c1->nenv; i++)c1->dtenv[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < c1->nnoise; i++)c1->dtnoise[i] = (uint8_t)cats_aac__get(b, 1);
      for (int i = 0; i < f->nq; i++)c0->invf[i] = (uint8_t)cats_aac__get(b, 2);
      for (int i = 0; i < f->nq; i++)c1->invf[i] = (uint8_t)cats_aac__get(b, 2);
      cats_sbr__envelope(b, c0, f, 0);
      cats_sbr__envelope(b, c1, f, 0);
      cats_sbr__noise(b, c0, f, 0);
      cats_sbr__noise(b, c1, f, 0);
      cats_sbr__dequant(c0, f);
      cats_sbr__dequant(c1, f);
    }
    for (int ch = 0; ch < 2; ch++) {
      cats_sbr_chan *c = ch ? c1 : c0;
      c->addh_flag = (int)cats_aac__get(b, 1);
      memset(c->addh, 0, sizeof(c->addh));
      if (c->addh_flag)for (int i = 0; i < f->nhigh; i++)c->addh[i] = (uint8_t)cats_aac__get(b, 1);
    }
  }
  if (b->bad)return -1;
  c0->got = 1;
  if (cpe)c1->got = 1;
  return 0;
}

/* ---- processing ---- */
static inline void cats_sbr__analysis(cats_sbr_chan *c, const double *in, unsigned stride, unsigned slot, const cats_sbr_tab *t)
{
  double u[64], z;
  memmove(c->ax + 32, c->ax, 288 * sizeof(double));
  for (unsigned n = 0; n < 32; n++)c->ax[n] = in[(size_t)(slot * 32 + 31 - n) * stride] * (32768.0 * CATS_SBR_ANA);
  for (unsigned n = 0; n < 64; n++) {
    z = 0;
    for (unsigned j = 0; j < 5; j++)z += c->ax[n + 64 * j] * t->c[2 * (n + 64 * j)];
    u[n] = z;
  }
  for (unsigned k = 0; k < 32; k++) {
    double re = 0, im = 0;
    for (unsigned n = 0; n < 64; n++) {
      re += u[n] * t->ac[k][n];
      im += u[n] * t->as[k][n];
    }
    c->x[slot + 8][k][0] = re;
    c->x[slot + 8][k][1] = im;
  }
}
static inline void cats_sbr__synthesis(cats_sbr_chan *c, unsigned slot, double *out, unsigned stride, const cats_sbr_tab *t)
{
  double *v = c->sv;
  const double (*x)[2] = c->x[slot + 2];
  memmove(v + 128, v, 1152 * sizeof(double));
  for (unsigned n = 0; n < 128; n++) {
    double a = 0;
    for (unsigned k = 0; k < 64; k++)a += x[k][0] * t->sc[k][n] - x[k][1] * t->ss[k][n];
    v[n] = a;
  }
  for (unsigned k = 0; k < 64; k++) {
    double a = 0;
    for (unsigned m = 0; m < 5; m++)a += v[256 * m + k] * t->c[128 * m + k] + v[256 * m + 192 + k] * t->c[128 * m + 64 + k];
    out[(size_t)(slot * 64 + k) * stride] = a * (1.0 / 32768.0) * CATS_SBR_SYN;
  }
}


/* inverse filtering coefficients of low band p over the covariance window (4.6.18.6.2) */
static inline void cats_sbr__lpc(const double x[40][64][2], unsigned p, double a0[2], double a1[2])
{
  double ph[3][3][2];
  static const unsigned pairs[5][2] = {{0, 1}, {0, 2}, {1, 1}, {1, 2}, {2, 2}};
  memset(ph, 0, sizeof(ph));
  for (unsigned q = 0; q < 5; q++) {
    unsigned i = pairs[q][0], j = pairs[q][1];
    double re = 0, im = 0;
    for (unsigned n = 2; n < 40; n++) {
      const double *u = x[n - i][p], *v = x[n - j][p];
      re += u[0] * v[0] + u[1] * v[1];
      im += u[1] * v[0] - u[0] * v[1];
    }
    ph[i][j][0] = re;
    ph[i][j][1] = im;
  }
  a0[0] = a0[1] = a1[0] = a1[1] = 0;
  double d = ph[2][2][0] * ph[1][1][0] - (ph[1][2][0] * ph[1][2][0] + ph[1][2][1] * ph[1][2][1]) / (1.0 + 1e-6);
  if (d != 0) {
    double tr = ph[0][1][0] * ph[1][2][0] - ph[0][1][1] * ph[1][2][1] - ph[0][2][0] * ph[1][1][0];
    double ti = ph[0][1][0] * ph[1][2][1] + ph[0][1][1] * ph[1][2][0] - ph[0][2][1] * ph[1][1][0];
    a1[0] = tr / d;
    a1[1] = ti / d;
  }
  if (ph[1][1][0] != 0) {
    a0[0] = -(ph[0][1][0] + a1[0] * ph[1][2][0] + a1[1] * ph[1][2][1]) / ph[1][1][0];
    a0[1] = -(ph[0][1][1] - a1[0] * ph[1][2][1] + a1[1] * ph[1][2][0]) / ph[1][1][0];
  }
  if (a0[0] * a0[0] + a0[1] * a0[1] >= 16.0 || a1[0] * a1[0] + a1[1] * a1[1] >= 16.0)
    a0[0] = a0[1] = a1[0] = a1[1] = 0;
}

/* high frequency generation, 4.6.18.6 */
static inline void cats_sbr__generate(const cats_sbr_el *el, cats_sbr_chan *c)
{
  const cats_sbr_freq *f = &el->fq;
  for (int g = 0; g < f->nq; g++) {
    double nb = cats_sbr__newbw[c->invf_prev[g]][c->invf[g]], old = c->chirp[g];
    double t = nb < old ? 0.75 * nb + 0.25 * old : 0.90625 * nb + 0.09375 * old;
    if (t < 0.015625)t = 0;
    if (t > 0.99609375)t = 0.99609375;
    c->chirp[g] = t;
    c->invf_prev[g] = c->invf[g];
  }
  int iS = c->te[0] + 2, iE = c->te[c->nenv] + 2, k = f->kstart, g = 0;
  for (int pt = 0; pt < f->npatch; pt++)
    for (int x = 0; x < f->pn[pt]; x++, k++) {
      while (g + 1 < f->nq && k >= f->noise[g + 1])g++;
      double bw = c->chirp[g], a0[2], a1[2];
      unsigned p = (unsigned)(f->ps[pt] + x);
      if (bw != 0) {
        cats_sbr__lpc((const double (*)[64][2])c->x, p, a0, a1);
        double b2 = bw * bw;
        a0[0] *= bw; a0[1] *= bw;
        a1[0] *= b2; a1[1] *= b2;
        for (int i = iS; i < iE; i++) {
          const double *x0 = c->x[i][p], *x1 = c->x[i - 1][p], *x2 = c->x[i - 2][p];
          c->x[i][k][0] = x0[0] + a0[0] * x1[0] - a0[1] * x1[1] + a1[0] * x2[0] - a1[1] * x2[1];
          c->x[i][k][1] = x0[1] + a0[0] * x1[1] + a0[1] * x1[0] + a1[0] * x2[1] + a1[1] * x2[0];
        }
      } else {
        for (int i = iS; i < iE; i++) {
          c->x[i][k][0] = c->x[i][p][0];
          c->x[i][k][1] = c->x[i][p][1];
        }
      }
    }
}

/* HF adjustment, 4.6.18.7 */
static inline void cats_sbr__adjust(const cats_sbr_el *el, cats_sbr_chan *c)
{
  const cats_sbr_freq *f = &el->fq;
  const cats_sbr_hdr *h = &el->hdr;
  const int ks = f->kstart, M = f->m, la = c->la;
  uint8_t prev_new[64];
  int hfreset = c->reset;
  memcpy(prev_new, c->addh_prev, sizeof(prev_new));
  for (int env = 0; env < c->nenv; env++) {
    const int iS = c->te[env], iE = c->te[env + 1], hi = c->fres[env], nb = hi ? f->nhigh : f->nlow;
    const uint8_t *tab = hi ? f->high : f->low;
    int bandof[64], nf = (c->nnoise == 2 && c->tq[1] <= c->te[env]) ? 1 : 0;
    double ecur[64], gl[64], qmb[64], smb[64], glb[64], qmb2[64], smb2[64];
    unsigned smapped[64];
    memset(bandof, 0, sizeof(bandof));
    for (int b = 0; b < nb; b++)
      for (int m = tab[b] - ks; m < tab[b + 1] - ks; m++)bandof[m] = b;
    /* current energy of the generated signal */
    for (int m = 0; m < M; m++)ecur[m] = 0;
    if (iE > iS) {
      if (h->interp) {
        for (int m = 0; m < M; m++) {
          double a = 0;
          for (int i = iS; i < iE; i++)a += c->x[i + 2][ks + m][0] * c->x[i + 2][ks + m][0] + c->x[i + 2][ks + m][1] * c->x[i + 2][ks + m][1];
          ecur[m] = a / (iE - iS);
        }
      } else {
        for (int b = 0; b < nb; b++) {
          double a = 0;
          int m0 = tab[b], m1 = tab[b + 1];
          for (int i = iS; i < iE; i++)
            for (int m = m0; m < m1; m++)a += c->x[i + 2][m][0] * c->x[i + 2][m][0] + c->x[i + 2][m][1] * c->x[i + 2][m][1];
          a /= (double)(iE - iS) * (m1 - m0);
          for (int m = m0; m < m1; m++)ecur[m - ks] = a;
        }
      }
    }
    for (int b = 0; b < nb; b++) {
      int s0 = hi ? b : (b > 0 ? 2 * b - (f->nhigh & 1) : 0), s1 = hi ? b + 1 : 2 * (b + 1) - (f->nhigh & 1);
      smapped[b] = 0;
      for (int q = s0; q < s1 && q < f->nhigh; q++)
        if (c->addh[q]) {
          int r = (f->high[q + 1] + f->high[q]) >> 1;
          if (env >= la || c->addh_prev[r])smapped[b] = 1;
        }
    }
    const int dflag = (env == la || env == c->la_prev) ? 0 : 1;
    for (int l = 0; l < f->nlim; l++) {
      const int m0 = f->lim[l], m1 = f->lim[l + 1];
      double sEO = 0, sEC = 0, sGL = 0, sSM = 0, sQM = 0, gmax;
      for (int m = m0; m < m1; m++) {
        sEO += c->E[env][bandof[m]];
        sEC += ecur[m];
      }
      gmax = h->lgains == 3 ? 1e30 : cats_sbr__limgain[h->lgains] * (1e-12 + sEO) / (1e-12 + sEC);
      for (int m = m0; m < m1; m++) {
        int gq = 0, hb = 0;
        while (gq + 1 < f->nq && ks + m >= f->noise[gq + 1])gq++;
        while (hb + 1 < f->nhigh && ks + m >= f->high[hb + 1])hb++;
        double Qv = c->Q[nf][gq], qp1 = 1.0 / (1.0 + Qv), qqp1 = Qv / (1.0 + Qv);
        int r = (f->high[hb + 1] + f->high[hb]) >> 1, sidx = 0, band = bandof[m];
        if (ks + m == r && (env >= la || c->addh_prev[r]))sidx = c->addh[hb];
        if (env == c->nenv - 1)prev_new[ks + m] = (uint8_t)(ks + m == r ? c->addh[hb] : 0);
        double gain = c->E[env][band], qm = gain * qqp1, sm = sidx ? gain * qp1 : 0;
        if (dflag && !smapped[band])gain *= qp1;
        else if (smapped[band])gain *= qqp1;
        double gs = ecur[m] > 0 ? gain / ecur[m] : gain;
        if (gs > gmax) {
          double rr = gmax / gs;
          qm *= rr;
          gain *= rr;
          gl[m] = gmax;
        } else gl[m] = gs;
        qmb[m] = qm;
        smb[m] = sm;
        sSM += sm;
        if (env != la && env != c->la_prev && sm == 0)sQM += qm;
        if (ecur[m] > 0)sGL += gain;
      }
      double gb = (1e-12 + sEO) / (1e-12 + sGL + sSM + sQM);
      if (gb > 2.51188643150958)gb = 2.51188643150958;
      for (int m = m0; m < m1; m++) {
        glb[m] = sqrt(gl[m] * gb);
        qmb2[m] = sqrt(qmb[m] * gb);
        smb2[m] = sqrt(smb[m] * gb);
      }
    }
    /* map to the QMF samples: smoothing, noise and sinusoids */
    const int hsl = h->smooth ? 0 : 4;
    if (hfreset) {
      c->noise_idx = 2;
      for (int i = 0; i < hsl; i++) {
        for (int m = 0; m < M; m++) {
          c->gt[c->gi][m] = glb[m];
          c->qt[c->gi][m] = qmb2[m];
        }
        c->gi = (c->gi + 1) % 5;
      }
      hfreset = 0;
    }
    double gfl[64], qfl[64];
    memset(gfl, 0, sizeof(gfl));
    memset(qfl, 0, sizeof(qfl));
    for (int i = iS; i < iE; i++) {
      if (i - iS < 5)
        for (int m = 0; m < M; m++) {
          c->gt[c->gi][m] = glb[m];
          c->qt[c->gi][m] = qmb2[m];
        }
      double (*xs)[2] = c->x[i + 2] + ks;
      for (int m = 0; m < M; m++) {
        if (env == la || env == c->la_prev) {
          if (i == iS) {
            gfl[m] = c->gt[c->gi][m];
            qfl[m] = 0;
          }
        } else if (hsl == 0) {
          if (i == iS) {
            gfl[m] = c->gt[c->gi][m];
            qfl[m] = c->qt[c->gi][m];
          }
        } else if (i - iS < 5) {
          double gsum = 0, qsum = 0;
          int idx = c->gi;
          for (int j = 0; j < 5; j++) {
            gsum += c->gt[idx][m] * cats_sbr__hsmooth[j];
            qsum += c->qt[idx][m] * cats_sbr__hsmooth[j];
            idx = idx ? idx - 1 : 4;
          }
          gfl[m] = gsum;
          qfl[m] = qsum;
        }
        double sre, sim;
        if (smb2[m] != 0) {
          double v = smb2[m];
          int ph = c->sin_idx, odd = (ks + m) & 1;
          sre = ph == 0 ? v : ph == 2 ? -v : 0;
          sim = ph == 1 ? (odd ? -v : v) : ph == 3 ? (odd ? v : -v) : 0;
          c->noise_idx += 2;
        } else {
          sre = cats_sbr__ntab[c->noise_idx] / 2147483648.0 * qfl[m];
          sim = cats_sbr__ntab[c->noise_idx + 1] / 2147483648.0 * qfl[m];
          c->noise_idx += 2;
        }
        c->noise_idx &= 1023;
        xs[m][0] = gfl[m] * xs[m][0] + sre;
        xs[m][1] = gfl[m] * xs[m][1] + sim;
      }
      c->gi = (c->gi + 1) % 5;
      c->sin_idx = (c->sin_idx + 1) & 3;
    }
  }
  memcpy(c->addh_prev, prev_new, sizeof(prev_new));
  for (int i = 0; i < f->lim[0] + ks; i++)c->addh_prev[i] = 0;
  for (int i = f->lim[f->nlim] + ks; i < 64; i++)c->addh_prev[i] = 0;
  c->la_prev = la == c->nenv ? 0 : -1;
}

static inline void cats_sbr__channel(const cats_sbr_el *el, cats_sbr_chan *c, int on, const double *core, unsigned cs, double *out, unsigned os)
{
  const cats_sbr_tab *t = cats_sbr__tab();
  for (unsigned l = 0; l < 32; l++) {
    cats_sbr__analysis(c, core, cs, l, t);
    for (unsigned k = 32; k < 64; k++)c->x[l + 8][k][0] = c->x[l + 8][k][1] = 0;
    if (on)
      for (unsigned k = (unsigned)el->fq.kstart; k < 32; k++)c->x[l + 8][k][0] = c->x[l + 8][k][1] = 0;
  }
  if (on) {
    cats_sbr__generate(el, c);
    cats_sbr__adjust(el, c);
    c->reset = 0;
  }
  for (unsigned l = 0; l < 32; l++)cats_sbr__synthesis(c, l, out, os, t);
  memmove(c->x[0], c->x[32], 8 * sizeof(c->x[0]));
}

static inline int cats_aac__sbr_enable(cats_aac__decoder *d)
{
  unsigned r = 0;
  while (r < 9 && cats_sbr__rates[r] != d->stats.sample_rate * 2u)r++;
  if (r >= 9 || !d->layout.n || d->layout.n > 8)return -1;
  cats_sbr *s = (cats_sbr*)calloc(1, sizeof(*s));
  if (!s)return -1;
  s->ch = (cats_sbr_chan*)calloc(2u * d->layout.n, sizeof(cats_sbr_chan));
  if (!s->ch) {
    free(s);
    return -1;
  }
  s->ridx = r;
  for (unsigned i = 0; i < 2u * d->layout.n; i++) {
    s->ch[i].la_prev = -1;
    s->ch[i].reset = 1;
  }
  d->sbr = s;
  return 0;
}
static inline void cats_aac__sbr_free(cats_aac__decoder *d)
{
  if (d->sbr) {
    free(d->sbr->ch);
    free(d->sbr);
    d->sbr = NULL;
  }
}
/* SBR for one access unit: core = 1024 frames at the core rate (interleaved), out = 2048 frames */
static inline void cats_aac__sbr_apply(cats_aac__decoder *d, const double *core, double *out)
{
  cats_sbr *s = d->sbr;
  unsigned nch = d->layout.ch;
  for (unsigned e = 0; e < d->layout.n; e++) {
    const cats_aac__element *el = &d->layout.e[e];
    cats_sbr_chan *c0 = &s->ch[2 * e], *c1 = &s->ch[2 * e + 1];
    int cpe = el->kind == 1, on = c0->got && (!cpe || c1->got) && s->el[e].hdr.count;
    cats_sbr__channel(&s->el[e], c0, on, core + el->a, nch, out + el->a, nch);
    if (cpe)cats_sbr__channel(&s->el[e], c1, on, core + el->b, nch, out + el->b, nch);
    c0->got = c1->got = 0;
  }
}

static inline int cats_aac__read_au_ex(cats_aac__decoder*d, const uint8_t*src, size_t bytes, double*out, double (*spectra)[1024])
{
  if (!src || !bytes || bytes > SIZE_MAX / 8u || (!out && !spectra))return -1;
  cats_aac__br b = {src, bytes * 8u, 0, 0};
  unsigned seen = 0, ended = 0;
  int last_e = -1;
  while (!b.bad && b.pos + 3 <= b.bits) {
    unsigned type = cats_aac__get(&b, 3);
    if (type == 7) {
      ended = 1;
      break;
    }
    if (type == 6) {
      unsigned n = cats_aac__get(&b, 4);
      if (n == 15)n = 14u+cats_aac__get(&b, 8);
      if (n) {
        size_t at = b.pos;
        unsigned ext = cats_aac__get(&b, 4);
        if (ext == 13 || ext == 14) {
          if (d->sbr && last_e >= 0) {
            cats_aac__br sub = {b.p, at + 8u * n, b.pos, 0};
            const cats_aac__element *le = &d->layout.e[last_e];
            if (cats_sbr__parse(d->sbr, (unsigned)last_e, le->kind == 1, &sub, ext == 14)) {
              d->sbr->ch[2 * last_e].got = d->sbr->ch[2 * last_e + 1].got = 0;
            }
          } else if (d->sbr_probe)d->sbr_seen = 1;
          else return -1;
          cats_aac__skip(&b, 8u * n - 4u);
          continue;
        }
        cats_aac__skip(&b, 8u * n - 4u);
      }
      continue;
    }
    if (type == 2)return -1; /* coupling channel element */
    unsigned tag = cats_aac__get(&b, 4);
    if (type == 5) {
      if (seen || cats_aac__read_pce(&b, d->fi, &d->layout))return -1;
      continue;
    }
    if (type == 4) {
      unsigned align = cats_aac__get(&b, 1), n = cats_aac__get(&b, 8);
      if (n == 255)n += cats_aac__get(&b, 8);
      if (align)cats_aac__align(&b);
      cats_aac__skip(&b, 8u * n);
      continue;
    }
    if (type != 0 && type != 1 && type != 3)return -1;
    unsigned e = 0;
    while (e < d->layout.n && (d->layout.e[e].kind != type || d->layout.e[e].tag != tag))e++;
    if (e >= d->layout.n || (seen & (1u << e)))return -1;
    seen |= 1u << e;
    last_e = (int)e;
    const cats_aac__element*elem = &d->layout.e[e];
    cats_aac__dec_ch l, r;
    cats_aac__info common;
    const cats_aac__info*info = NULL;
    uint8_t mask[8 * 64] = {0};
    if (type == 1 && cats_aac__get(&b, 1)) {
      if (cats_aac__read_info(&b, d->fi, &common))return -1;
      info = &common;
      unsigned ms = cats_aac__get(&b, 2);
      if (ms == 3)return -1;
      for (unsigned g = 0; g < common.ng; g++)for (unsigned k = 0; k < common.max; k++)mask[g * 64 + k] = (uint8_t)(ms == 2 || (ms == 1 && cats_aac__get(&b, 1)));
    }
    if (cats_aac__parse_ch(d, &b, &l, info, 0))return -1;
    if (type == 1) {
      if (cats_aac__parse_ch(d, &b, &r, info, info != NULL))return -1;
      if (info)cats_aac__stereo(d, &l, &r, mask);
      if (spectra) {
        if (cats_aac__apply_tns(&r, d->fi))return -1;
        memcpy(spectra[elem->b], r.spec, sizeof(r.spec));
      } else if (cats_aac__synth(d, &r, elem->b, out, d->layout.ch))return -1;
    }
    if (spectra) {
      if (cats_aac__apply_tns(&l, d->fi))return -1;
      memcpy(spectra[elem->a], l.spec, sizeof(l.spec));
    } else if (cats_aac__synth(d, &l, elem->a, out, d->layout.ch))return -1;
  }
  if (b.bad || !ended || !d->layout.ch || seen != (1u << d->layout.n) -1u)return -1;
  cats_aac__align(&b);
  if (b.bad || b.pos != b.bits)return -1;
  return 0;
}
/* PCM frames produced per access unit */
static inline unsigned cats_aac__au_frames(const cats_aac__decoder*d) { return d->sbr ? 2048u : 1024u; }
static inline int cats_aac__read_au(cats_aac__decoder*d, const uint8_t*src, size_t bytes, double*out)
{
  if (d->sbr) {
    double core[1024 * 8];
    if (d->layout.ch > 8 || cats_aac__read_au_ex(d, src, bytes, core, NULL))return -1;
    cats_aac__sbr_apply(d, core, out);
    return 0;
  }
  return cats_aac__read_au_ex(d, src, bytes, out, NULL);
}
/* ID3v2 can precede the first ADTS frame or occur between frames.
 * Advance only at a known packet boundary, never inside compressed data. */
static inline int cats_aac__adts_tags(const uint8_t *src, size_t bytes, size_t *at)
{
  while (bytes - *at >= 10 && !memcmp(src + *at, "ID3", 3)) {
    const uint8_t *p = src + *at;
    if (p[3] < 2 || p[3] > 4 || p[4] == 255 || ((p[6]|p[7]|p[8]|p[9]) & 128)) return -1;
    size_t len = 10u + ((size_t)p[6] << 21) + ((size_t)p[7] << 14) + ((size_t)p[8] << 7) + p[9];
    if (len > bytes - *at) return -1;
    if (p[3] == 4 && (p[5] & 16)) {
      if (bytes - *at - len < 10 || memcmp(p + len, "3DI", 3) || memcmp(p + len + 3, p + 3, 7)) return -1;
      len += 10;
    }
    *at += len;
  }
  if (bytes - *at == 128 && !memcmp(src + *at, "TAG", 3)) *at = bytes;
  return 0;
}
static inline int cats_aac__adts_header(const uint8_t*p, size_t n, unsigned*fi, unsigned*cfg, size_t*frame)
{
  if (n < 7 || p[0] != 255 || (p[1] & 0xf7) != 0xf1 || (p[2] >> 6) != 1 || (p[6] & 3))return -1; /* no CRC/multi-RDB, LC only */
  *fi = (p[2] >> 2) & 15u;
  *cfg = ((p[2] & 1u) << 2)|(p[3]>>6);
  *frame = ((size_t)(p[3] & 3u) << 11)|((size_t)p[4]<<3) | (p[5] >> 5);
  return *fi >= 13 || *frame < 8 || *frame > n ? -1 : 0;
}
/* the float32 API of the whole-file decoders: the core runs in double, the result is rounded once at the end */
static inline int cats_aac__read_au_f32(cats_aac__decoder*d, const uint8_t*src, size_t bytes, float*out)
{
  double t[2048 * 8];
  if (cats_aac__read_au(d, src, bytes, t))return -1;
  size_t n = (size_t)cats_aac__au_frames(d) * d->layout.ch;
  for (size_t i = 0; i < n; i++)out[i] = (float)t[i];
  return 0;
}
/* Decode whole ADTS stream into allocated interleaved normalized float32 PCM.
 * Caller frees result. max_pcm_bytes is mandatory and includes all channels
 * and priming/padding. 0 success, -1 malformed/unsupported, -2 allocation,
 * -3 output ceiling. Output pointers and info are unchanged on failure. */
static inline int cats_aac__decode_adts(const uint8_t*src, size_t bytes, size_t max_pcm_bytes, float**out, int32_t**integer, unsigned bits, size_t*sample_count, cats_aac_decode_info*info)
{
  if (!src || !bytes || (!out && !integer) || !sample_count || !max_pcm_bytes)return -1;
  unsigned fi = 0, cfg = 0;
  size_t frames = 0, at = 0;
  while (at < bytes) {
    unsigned f, c;
    size_t n;
    if (cats_aac__adts_tags(src, bytes, &at))return -1;
    if (at == bytes)break;
    if (cats_aac__adts_header(src + at, bytes - at, &f, &c, &n))return -1;
    if (!frames) {
      fi = f;
      cfg = c;
    } else if (fi != f || cfg != c)return -1;
    at += n;
    frames++;
    if (frames > max_pcm_bytes / (1024u * sizeof(float)))return -3;
  }
  if (!frames)return -1;
  cats_aac__decoder*d = (cats_aac__decoder*)malloc(sizeof(*d));
  if (!d)return -2;
  if (cats_aac__decoder_init(d, fi, cfg)) {
    free(d);
    return -1;
  }
  void *pcm = NULL;
  double frame[2048 * 8];
  const double scale = ldexp(1.0, (int)bits - 1);
  size_t samples = 0;
  unsigned initial_ch = 0;
  uint32_t initial_mask = 0;
  int rc = -1;
  for (at = 0; at < bytes;) {
    unsigned f, c;
    size_t n;
    if (cats_aac__adts_tags(src, bytes, &at))goto finish;
    if (at == bytes)break;
    if (cats_aac__adts_header(src + at, bytes - at, &f, &c, &n) || cats_aac__read_au(d, src + at + 7, n - 7, frame))goto finish;
    if (!pcm) {
      unsigned ch = d->layout.ch;
      initial_ch = ch;
      initial_mask = d->layout.mask;
      if (frames > max_pcm_bytes / (1024u * ch * sizeof(float))) {
        rc = -3;
        goto finish;
      }
      pcm = (float*)malloc(frames * 1024u * ch * sizeof(float));
      if (!pcm) {
        rc = -2;
        goto finish;
      }
    }
    if (d->layout.ch != initial_ch || d->layout.mask != initial_mask)goto finish;
    size_t count = 1024u * d->layout.ch;
    if (integer) {
      for (size_t i = 0; i < count; i++) {
        double q = floor(frame[i] * scale + 0.5);
        ((int32_t *)pcm)[samples + i] = (int32_t)(q >= scale ? scale - 1 : q < -scale ? -scale : q == q ? q : 0);
      }
    } else {
      for (size_t i = 0; i < count; i++) ((float *)pcm)[samples + i] = (float)frame[i];
    }
    samples += count;
    at += n;
    d->stats.access_units++;
  }
  d->stats.channels = d->layout.ch;
  d->stats.channel_mask = d->layout.mask;
  if (info) * info = d->stats;
  if (integer) *integer = (int32_t *)pcm;
  else *out = (float *)pcm;
  *sample_count = samples;
  pcm = NULL;
  rc = 0;
finish: free(pcm);
  free(d);
  return rc;
}
static inline int cats_aac_decode_adts(const uint8_t*src, size_t bytes, size_t max_pcm_bytes, float**out, size_t*sample_count, cats_aac_decode_info*info)
{
  return cats_aac__decode_adts(src, bytes, max_pcm_bytes, out, NULL, 16, sample_count, info);
}
/* v1414: real TNS encoder. LPC on the MDCT frequency axis, quantized
 * reflection coefficients, forward FIR residual and exact decoded spectral
 * SSE selection. No external codec. The inverse TNS filter is the existing
 * LC decoder; its normative coefficient mapping is reused here. */
static inline double cats_aac__tns_ref(int q)
{
  return sin(q * 3.14159265358979323846 / (16.0 + (q < 0 ? 1.0 : -1.0)));
}
static inline void cats_aac__tns_lpc(const int *q, unsigned order, double a[4])
{
  double tmp[4];
  for (unsigned k = 0; k < order; k++) {
    double r = cats_aac__tns_ref(q[k]);
    for (unsigned j = 0; j < k; j++)tmp[j] = a[j] + r * a[k - 1 - j];
    tmp[k] = r;
    memcpy(a, tmp, (k + 1)*sizeof(double));
  }
}
static inline double cats_aac__tns_residual(const double *x, double *out, unsigned lo, unsigned hi, unsigned dir, const int *q, unsigned order)
{
  double a[4] = {0}, energy = 0;
  cats_aac__tns_lpc(q, order, a);
  int step = dir ? -1 : 1, start = (int)(dir ? hi - 1 : lo);
  for (unsigned k = 0; k < hi - lo; k++) {
    int at = start + (int)k * step;
    double v = x[at];
    for (unsigned j = 1; j <= order && j <= k; j++)v += a[j - 1] * x[at - (int)j * step];
    energy += v * v;
    if (out)out[at] = v;
  }
  return energy;
}
/* Choose one filter per window. Test both directions, each order 1..4,
 * and refine the quantized lattice by coordinate descent. Restrict poles
 * by limiting each reflection to codes [-4,4] for numerical robustness. */
static inline int cats_aac__tns_analyze(const double *x, double *out, const uint16_t *swb, unsigned nb, unsigned lim, unsigned variant, cats_aac__enc_tns_win *t)
{
  unsigned bottom = variant ? lim / 4u : 0u, lo = swb[bottom], hi = swb[lim];
  if (hi <= lo + 8)return 0;
  double corr[5] = {0}, a[4] = {0}, tmp[4], e, best;
  int q[4] = {0};
  for (unsigned k = 0; k <= 4; k++)for (unsigned j = lo + k; j < hi; j++)corr[k] += x[j] * x[j - k];
  if (corr[0] < 1e-10)return 0;
  e = corr[0];
  best = e * 0.94;
  for (unsigned k = 0; k < 4; k++) {
    double r = corr[k + 1];
    for (unsigned j = 0; j < k; j++)r += a[j] * corr[k - j];
    r = -r / fmax(e, corr[0] * 1e-12);
    if (r > 0.8)r = 0.8;
    if (r < -0.8)r = -0.8;
    for (unsigned j = 0; j < k; j++)tmp[j] = a[j] + r * a[k - 1 - j];
    tmp[k] = r;
    memcpy(a, tmp, (k + 1)*sizeof(double));
    e *= 1 - r * r;
    double err = 1e10;
    for (int code = -4; code <= 4; code++) {
      double v = fabs(cats_aac__tns_ref(code) - r);
      if (v < err) {
        err = v;
        q[k] = code;
      }
    }
    for (unsigned dir = 0; dir < 2; dir++) {
      int codes[4];
      memcpy(codes, q, sizeof(codes));
      double v = cats_aac__tns_residual(x, NULL, lo, hi, dir, codes, k + 1);
      for (unsigned j = 0; j <= k; j++) {
        int orig = codes[j], chosen = orig;
        for (int d = -1; d <= 1; d += 2) {
          int code = orig + d;
          if (code < -4 || code > 4)continue;
          codes[j] = code;
          double z = cats_aac__tns_residual(x, NULL, lo, hi, dir, codes, k + 1);
          if (z < v) {
            v = z;
            chosen = code;
          }
        }
        codes[j] = chosen;
      }
      unsigned order = k + 1;
      while (order && codes[order - 1] == 0)order--;
      if (!order)continue;
      double cost = v + corr[0] * (0.003 * order + 0.004);
      if (cost < best) {
        best = cost;
        t->len = nb - bottom;
        t->order = order;
        t->dir = dir;
        memcpy(t->q, codes, sizeof(codes));
      }
    }
  }
  if (!t->order)return 0;
  cats_aac__tns_residual(x, out, lo, hi, t->dir, t->q, t->order);
  return 1;
}
static inline unsigned cats_aac__tns_prepare(const double spec[8][1024], double filtered[8][1024], unsigned channels, unsigned fi, unsigned seq, unsigned variant, cats_aac__enc_tns t[8])
{
  static const unsigned long_limit[13] = {31, 31, 34, 40, 42, 51, 46, 46, 42, 42, 42, 39, 39}, short_limit[13] = {9, 9, 10, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14};
  unsigned count = 0, bins = seq == 2 ? 128 : 1024, nw = 1024 / bins, nb = 0;
  const uint16_t *swb = seq == 2 ? cats_aac__short_bands(fi) : cats_aac__bands(fi);
  while (swb[nb] < bins)nb++;
  unsigned lim = seq == 2 ? short_limit[fi] : long_limit[fi];
  if (lim > nb)lim = nb;
  memset(t, 0, 8 * sizeof(*t));
  memcpy(filtered, spec, channels * 1024 * sizeof(double));
  for (unsigned c = 0; c < channels; c++) {
    if (channels >= 6 && c == 3)continue;
    for (unsigned w = 0; w < nw; w++)count += cats_aac__tns_analyze(spec[c] + w * bins, filtered[c] + w * bins, swb, nb, lim, variant, &t[c].w[w]);
  }
  return count;
}
static inline double cats_aac__tns_score(cats_aac__decoder *d, const uint8_t *src, size_t n, const double spec[8][1024], unsigned channels)
{
  double rec[8][1024];
  if (cats_aac__read_au_ex(d, src, n, NULL, rec) || d->layout.ch != channels)return HUGE_VAL;
  double e = 0;
  for (unsigned c = 0; c < channels; c++)for (unsigned i = 0; i < 1024; i++) {
      double diff = spec[c][i] - rec[c][i];
      e += diff * diff;
    }
  return e;
}
static inline size_t cats_aac__tns_select(uint8_t *dst, size_t cap, size_t original, const double spec[8][1024], unsigned channels, unsigned fi, unsigned gain, unsigned seq, cats_aac_enhanced_stats *en, cats_aac_tns_stats *st)
{
  cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d));
  if (!d)return original;
  if (cats_aac__decoder_init(d, fi, channels >= 7 ? 0 : channels)) {
    free(d);
    return original;
  }
  double before = cats_aac__tns_score(d, dst, original, spec, channels);
  if (!isfinite(before)) {
    free(d);
    return original;
  }
  st->access_units++;
  st->bytes_before += original + 7;
  st->spectral_error_before += before;
  double best = before;
  size_t bestn = original;
  unsigned filters = 0;
  double filtered[8][1024];
  uint8_t scratch[8192];
  cats_aac__enc_tns t[8];
  if (before > 0)for (unsigned variant = 0; variant < 2; variant++) {
      unsigned nf = cats_aac__tns_prepare(spec, filtered, channels, fi, seq, variant, t);
      if (!nf)continue;
      /* Reuse the complete Huffman/group/M/S search at each gain. Search
       * around the baseline gain; always enforce the real serialized AU cap. */
      unsigned g = gain > 8 ? gain - 8 : 0;
      size_t n = 0;
      for (; g <= 255; g = g > 251 ? 256 : g + 4) {
        n = cats_aac__raw_enhanced_ex(scratch, cap, (const double (*)[1024])filtered, channels, fi, g, seq, NULL, t);
        if (n)break;
      }
      if (!n)continue;
      unsigned start = g > 3 ? g - 3 : 0, end = g > 253 ? 255 : g + 2;
      for (unsigned h = start; h <= end; h++) {
        cats_aac_enhanced_stats tmp;
        memset(&tmp, 0, sizeof(tmp));
        n = cats_aac__raw_enhanced_ex(scratch, cap, (const double (*)[1024])filtered, channels, fi, h, seq, &tmp, t);
        if (!n)continue;
        double err = cats_aac__tns_score(d, scratch, n, spec, channels);
        if (err < best * (1.0 - 1e-12)) {
          best = err;
          bestn = n;
          filters = nf;
          memcpy(dst, scratch, n);
          *en = tmp;
        }
      }
    }
  if (filters) {
    st->selected_units++;
    if (seq == 2)st->short_filters += filters;
    else st->long_filters += filters;
  }
  st->bytes_after += bestn + 7;
  st->spectral_error_after += best;
  free(d);
  return bestn;
}
/* Opt-in LC TNS encoder; compares against the existing bandwise result
 * in the original MDCT domain, after inverse quantization, M/S and TNS.
 * This is a spectral SSE criterion, not a claim of listening improvement. */
static inline int cats_aac_encode_adts_tns(const int16_t *pcm, size_t samples, const cats_aac_config *c, uint8_t **out, size_t *bytes, cats_aac_stats *stats, cats_aac_enhanced_stats *en, cats_aac_tns_stats *tns)
{
  cats_aac_band_stats bands;
  cats_aac_tns_stats temp;
  return cats_aac__encode_adts_enhanced_ex2(pcm, samples, c, out, bytes, stats, en, &bands, tns ? tns : &temp);
}
/* v1414: AAC-LC AudioSpecificConfig, native raw access units, and
 * non-fragmented ISO BMFF/M4A. No container or codec SDK. Original MPL-2.0. */
static inline int cats_aac__asc_read_ga(cats_aac__decoder *d, cats_aac__br *b)
{
  unsigned aot = cats_aac__get(b, 5), fi = cats_aac__get(b, 4);
  if (aot != 2)return -1; /* LC only */
  if (fi == 15) {
    unsigned rate = cats_aac__get(b, 24);
    fi = 0;
    while (fi < 13 && cats_aac__rates[fi] != rate)fi++;
  }
  unsigned cfg = cats_aac__get(b, 4);
  if (fi >= 13 || cfg > 7 || cats_aac__get(b, 1) || cats_aac__get(b, 1) || cats_aac__get(b, 1) || b->bad || cats_aac__decoder_init(d, fi, cfg))return -1;
  if (!cfg) {
    cats_aac__get(b, 4);
    if (cats_aac__read_pce(b, fi, &d->layout))return -1;
  }
  if (b->bad || !d->layout.ch)return -1;
  d->stats.channels = d->layout.ch;
  d->stats.channel_mask = d->layout.mask;
  return 0;
}
/* sbr != 0: HE-AAC v1 (explicit signalling) is accepted and the SBR stage is set up; the access unit is
 * then 2048 frames at twice the core rate (see cats_aac__au_frames).  PS (HE-AAC v2) is not supported. */
static inline int cats_aac__asc_init_ex(cats_aac__decoder *d, const uint8_t *asc, size_t n, int sbr)
{
  if (!d || !asc || n < 2 || n > 1024)return -1;
  if ((asc[0] >> 3) == 5 && n >= 4 && n <= 16) {            /* explicit HE-AAC signalling: AOT 5, core rate, channels, SBR rate, AOT 2 -> backwards compatible form */
    cats_aac__br e = {asc, n * 8u, 0, 0};
    cats_aac__get(&e, 5);
    unsigned fi = cats_aac__get(&e, 4), cfg = cats_aac__get(&e, 4), xi = cats_aac__get(&e, 4);
    if (!e.bad && fi < 13 && xi < 13 && cfg && cfg <= 7 && cats_aac__get(&e, 5) == 2) {
      uint64_t v = 2;                                       /* 00010 */
      v = v << 4 | fi; v = v << 4 | cfg; v = v << 3;       /* GA specific config: frame length, depends on core coder, extension flag */
      v = v << 11 | 0x2b7; v = v << 5 | 5; v = v << 1 | 1; v = v << 4 | xi;
      uint8_t t[5];
      v <<= 3;                                              /* 37 bits -> 40 */
      for (int i = 0; i < 5; ++i) t[i] = (uint8_t)(v >> (8 * (4 - i)));
      return cats_aac__asc_init_ex(d, t, 5, sbr);
    }
  }
  cats_aac__br b = {asc, n * 8u, 0, 0};
  int active = 0;
  if (cats_aac__asc_read_ga(d, &b))return -1;
  /* Common MPEG-4 backwards-compatible ASC sync extension. */
  if (b.bits - b.pos >= 16) {
    cats_aac__br t = b;
    unsigned sync = cats_aac__get(&t, 11);
    if (sync == 0x2b7) {
      if (cats_aac__get(&t, 5) != 5)return -1;
      if (cats_aac__get(&t, 1)) {
        unsigned xi = cats_aac__get(&t, 4);
        if (xi == 15)cats_aac__get(&t, 24);
        if (t.bad || !sbr || (xi < 13 && cats_aac__rates[xi] != 2u * d->stats.sample_rate) || (xi >= 13 && xi != 15))return -1;
        active = 1;
        if (t.bits - t.pos >= 12) {
          cats_aac__br u = t;
          if (cats_aac__get(&u, 11) == 0x548) {
            if (cats_aac__get(&u, 1))return -1;   /* parametric stereo */
            t = u;
          }
        }
      }
      b = t;
    }
  }
  while (b.pos < b.bits)if (cats_aac__get(&b, 1))return -1;
  if (b.bad || !d->layout.ch)return -1;
  d->stats.channels = d->layout.ch;
  d->stats.channel_mask = d->layout.mask;
  if (active && cats_aac__sbr_enable(d))return -1;
  return 0;
}
static inline int cats_aac__asc_init(cats_aac__decoder *d, const uint8_t *asc, size_t n)
{
  return cats_aac__asc_init_ex(d, asc, n, 0);
}
typedef struct cats_aac_decoder {
  cats_aac__decoder core;
} cats_aac_decoder;
/* Allocates a decoder from LC ASC. Caller frees with cats_aac_decoder_free.
 * Packet failure does not alter decoder state, output or written count. */
static inline int cats_aac_decoder_create(const uint8_t *asc, size_t bytes, cats_aac_decoder **out)
{
  if (!out)return -1;
  cats_aac_decoder *d = (cats_aac_decoder*)malloc(sizeof(*d));
  if (!d)return -2;
  if (cats_aac__asc_init(&d->core, asc, bytes)) {
    free(d);
    return -1;
  }
  *out = d;
  return 0;
}
static inline void cats_aac_decoder_free(cats_aac_decoder *d)
{
  free(d);
}
static inline int cats_aac_decoder_info(const cats_aac_decoder *d, cats_aac_decode_info *info)
{
  if (!d || !info)return -1;
  *info = d->core.stats;
  return 0;
}
static inline int cats_aac_decode_raw_packet(cats_aac_decoder *d, const uint8_t *p, size_t n, float *out, size_t cap, size_t *written)
{
  if (!d || !p || !n || n > 8191 || !out || !written || cap < 1024u * d->core.layout.ch)return -1;
  cats_aac__decoder *tmp = (cats_aac__decoder*)malloc(sizeof(*tmp));
  if (!tmp)return -2;
  *tmp = d->core;
  float frame[8192];
  if (cats_aac__read_au_f32(tmp, p, n, frame) || tmp->layout.ch != d->core.layout.ch || tmp->layout.mask != d->core.layout.mask) {
    free(tmp);
    return -1;
  }
  tmp->stats.access_units++;
  d->core = *tmp;
  free(tmp);
  size_t count = 1024u * d->core.layout.ch;
  memcpy(out, frame, count * sizeof(float));
  *written = count;
  return 0;
}
/* Copy the PCE from an ADTS first AU into ASC, with its byte-alignment
 * recomputed. The PCE has the same fields but no 3-bit ID_PCE in ASC. */
static inline void cats_aac__copy_bits(cats_aac__br *r, cats_aac__bw *w, unsigned n)
{
  unsigned v = cats_aac__get(r, n);
  cats_aac__put(w, n, v);
}
static inline int cats_aac__asc_pce(cats_aac__br *r, cats_aac__bw *w, unsigned fi, unsigned *channels)
{
  cats_aac__br check = *r;
  cats_aac__layout l;
  memset(&l, 0, sizeof(l));
  cats_aac__get(&check, 4);
  if (cats_aac__read_pce(&check, fi, &l))return -1;
  cats_aac__copy_bits(r, w, 4);
  cats_aac__copy_bits(r, w, 2);
  cats_aac__copy_bits(r, w, 4);
  unsigned counts[6], width[6] = {4, 4, 4, 2, 3, 4};
  for (unsigned i = 0; i < 6; i++) {
    counts[i] = cats_aac__get(r, width[i]);
    cats_aac__put(w, width[i], counts[i]);
  }
  for (unsigned i = 0; i < 3; i++) {
    unsigned present = cats_aac__get(r, 1);
    cats_aac__put(w, 1, present);
    if (present)cats_aac__copy_bits(r, w, i == 2 ? 3 : 4);
  }
  for (unsigned i = 0; i < 6; i++)for (unsigned j = 0; j < counts[i]; j++)cats_aac__copy_bits(r, w, i < 3 || i == 5 ? 5 : 4);
  cats_aac__align(r);
  if (w->bits % 8)cats_aac__put(w, 8u-(unsigned)(w->bits % 8), 0);
  unsigned comment = cats_aac__get(r, 8);
  cats_aac__put(w, 8, comment);
  for (unsigned i = 0; i < comment; i++)cats_aac__copy_bits(r, w, 8);
  if (r->bad || w->bad || r->pos != check.pos)return -1;
  *channels = l.ch;
  return 0;
}
/* Build LC ASC from the first ADTS AU; return sample rate and channel count.
 * Caller-provided buffer (up to 1024 bytes needed for PCE comments). */
static inline int cats_aac_adts_config(const uint8_t *p, size_t n, uint8_t *asc, size_t cap, size_t *written, unsigned *rate, unsigned *channels)
{
  unsigned fi, cfg, ch;
  size_t frame;
  if (!p || !asc || !written || !rate || !channels || cap < 2 || cap > 1024 || cats_aac__adts_header(p, n, &fi, &cfg, &frame))return -1;
  cats_aac__bw w = {asc, cap, 0, 0};
  cats_aac__put(&w, 5, 2);
  cats_aac__put(&w, 4, fi);
  cats_aac__put(&w, 4, cfg);
  cats_aac__put(&w, 3, 0);
  ch = cfg == 7 ? 8 : cfg;
  if (!cfg) {
    cats_aac__br r = {p + 7, (frame - 7) * 8u, 0, 0};
    if (cats_aac__get(&r, 3) != 5 || cats_aac__asc_pce(&r, &w, fi, &ch))return -1;
  }
  if (w.bad || w.bits % 8 || !ch)return -1;
  *written = w.bits / 8;
  *rate = cats_aac__rates[fi];
  *channels = ch;
  return 0;
}
/* Validate the supported LC payload syntax before labeling it as LC in a
 * new container. In particular reject implicit SBR/PS fill extensions. */
static inline int cats_aac__validate_adts_lc(const uint8_t *p, size_t bytes, const uint8_t *asc, size_t asc_n)
{
  cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d));
  if (!d)return -2;
  if (cats_aac__asc_init(d, asc, asc_n)) {
    free(d);
    return -1;
  }
  size_t at = 0;
  double spectra[8][1024];
  while (at < bytes) {
    unsigned fi, cfg;
    size_t n;
    if (cats_aac__adts_header(p + at, bytes - at, &fi, &cfg, &n) || fi != d->fi || cfg != d->stats.channel_configuration || cats_aac__read_au_ex(d, p + at + 7, n - 7, NULL, spectra)) {
      free(d);
      return -1;
    }
    at += n;
  }
  free(d);
  return 0;
}
typedef struct cats_aac_mp4_info {
  unsigned sample_rate, channels;
  size_t access_units, media_frames, trim_start, trim_end, output_frames;
} cats_aac_mp4_info;
typedef struct cats_aac__mp4_writer {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_aac__mp4_writer;
static inline void cats_aac__mp4_put(cats_aac__mp4_writer *w, const void *p, size_t n)
{
  if (w->bad || w->n > w->cap || n > w->cap - w->n) {
    w->bad = 1;
    return;
  }
  if (p)memcpy(w->p + w->n, p, n);
  else memset(w->p + w->n, 0, n);
  w->n += n;
}
static inline void cats_aac__mp4_be(cats_aac__mp4_writer *w, uint64_t v, unsigned n)
{
  uint8_t b[8];
  for (unsigned i = 0; i < n; i++)b[i] = (uint8_t)(v >> (8 * (n - 1 - i)));
  cats_aac__mp4_put(w, b, n);
}
static inline size_t cats_aac__mp4_box(cats_aac__mp4_writer *w, const char *tag)
{
  size_t at = w->n;
  cats_aac__mp4_be(w, 0, 4);
  cats_aac__mp4_put(w, tag, 4);
  return at;
}
static inline void cats_aac__mp4_end(cats_aac__mp4_writer *w, size_t at)
{
  if (w->bad || at > w->n || w->n - at < 8 || w->n - at > UINT32_MAX) {
    w->bad = 1;
    return;
  }
  uint32_t n = (uint32_t)(w->n - at);
  for (unsigned i = 0; i < 4; i++)w->p[at + i] = (uint8_t)(n >> (24 - 8 * i));
}
static inline void cats_aac__mp4_matrix(cats_aac__mp4_writer *w)
{
  for (unsigned i = 0; i < 9; i++)cats_aac__mp4_be(w, i == 8 ? 0x40000000u : (i == 0 || i == 4) ? 65536 : 0, 4);
}
static inline void cats_aac__mp4_desc(cats_aac__mp4_writer *w, unsigned tag, unsigned n)
{
  cats_aac__mp4_be(w, tag, 1);
  for (unsigned i = 3; i; i--)cats_aac__mp4_be(w, 0x80u | ((n >> (7 * i)) & 127), 1);
  cats_aac__mp4_be(w, n & 127u, 1);
}
/* Remux actual LC ADTS access units into M4A. No transcoding. Optionally
 * author one edit excluding priming and terminal padding (in samples/ch).
 * Supports default configurations and supported first-AU PCE. No CRC ADTS. */
static inline int cats_aac__mux_m4a_ex(const uint8_t *adts, size_t bytes, size_t priming, size_t padding, uint8_t **out, size_t *out_bytes, cats_aac_mp4_info *info, unsigned he)
{
  if (!adts || !bytes || !out || !out_bytes || bytes > UINT32_MAX - 4096u)return -1;
  uint8_t asc[1024];
  size_t asc_n = 0;
  unsigned rate = 0, ch = 0, au_samples = 1024;
  if (he) {
    unsigned fi, cfg, ext = 0;
    size_t z;
    if (cats_aac__adts_header(adts, bytes, &fi, &cfg, &z) || cfg < 1 || cfg > 2 || (he == 2 && cfg != 1))return -1;
    ch = he == 2 ? 2 : cfg;
    rate = cats_aac__rates[fi] * 2u;
    while (ext < 13 && cats_aac__rates[ext] != rate)ext++;
    if (ext == 13)return -1;
    cats_aac__bw a = {asc, sizeof(asc), 0, 0};
    cats_aac__put(&a, 5, 2);
    cats_aac__put(&a, 4, fi);
    cats_aac__put(&a, 4, cfg);
    cats_aac__put(&a, 3, 0);
    cats_aac__put(&a, 11, 0x2b7);
    cats_aac__put(&a, 5, 5);
    cats_aac__put(&a, 1, 1);
    cats_aac__put(&a, 4, ext);
    cats_aac__put(&a, 11, 0x548);
    cats_aac__put(&a, 1, he == 2); /* backward-compatible ASC with SBR, optional PS */
    if (a.bits % 8)cats_aac__put(&a, 8 - (unsigned)(a.bits % 8), 0);
    asc_n = a.bits / 8;
    au_samples = 2048;
  } else {
    if (cats_aac_adts_config(adts, bytes, asc, sizeof(asc), &asc_n, &rate, &ch))return -1;
    int valid = cats_aac__validate_adts_lc(adts, bytes, asc, asc_n);
    if (valid)return valid;
  }
  unsigned fi = 0, cfg = 0, max_au = 0;
  size_t count = 0, at = 0, payload = 0;
  while (at < bytes) {
    unsigned f, c;
    size_t n;
    if (cats_aac__adts_header(adts + at, bytes - at, &f, &c, &n) || (!count ? 0 : (f != fi || c != cfg)))return -1;
    fi = f;
    cfg = c;
    at += n;
    count++;
    payload += n - 7;
    if (n - 7 > max_au)max_au = (unsigned)(n - 7);
  }
  if (!count || count > UINT32_MAX / au_samples || priming > INT32_MAX || priming >= count * au_samples || padding >= count * au_samples - priming || count > (UINT32_MAX - 4096u-payload) / 4u)return -1;
  size_t frames = count * au_samples, play = frames - priming - padding, cap = payload + count * 4u+4096u;
  cats_aac__mp4_writer w = {(uint8_t*)malloc(cap), 0, cap, 0};
  if (!w.p)return -2;
  size_t b = cats_aac__mp4_box(&w, "ftyp");
  cats_aac__mp4_put(&w, "M4A ", 4);
  cats_aac__mp4_be(&w, 512, 4);
  cats_aac__mp4_put(&w, "M4A isommp42", 12);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "mdat");
  size_t offset = w.n;
  for (at = 0; at < bytes;) {
    unsigned f, c;
    size_t n;
    if (cats_aac__adts_header(adts + at, bytes - at, &f, &c, &n)) {
      free(w.p);
      return -1;
    }
    cats_aac__mp4_put(&w, adts + at + 7, n - 7);
    at += n;
  }
  cats_aac__mp4_end(&w, b);
  size_t moov = cats_aac__mp4_box(&w, "moov");
  b = cats_aac__mp4_box(&w, "mvhd");
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_be(&w, rate, 4);
  cats_aac__mp4_be(&w, play, 4);
  cats_aac__mp4_be(&w, 65536, 4);
  cats_aac__mp4_be(&w, 256, 2);
  cats_aac__mp4_put(&w, NULL, 10);
  cats_aac__mp4_matrix(&w);
  cats_aac__mp4_put(&w, NULL, 24);
  cats_aac__mp4_be(&w, 2, 4);
  cats_aac__mp4_end(&w, b);
  size_t trak = cats_aac__mp4_box(&w, "trak");
  b = cats_aac__mp4_box(&w, "tkhd");
  cats_aac__mp4_be(&w, 7, 4);
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_put(&w, NULL, 4);
  cats_aac__mp4_be(&w, play, 4);
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_be(&w, 256, 2);
  cats_aac__mp4_put(&w, NULL, 2);
  cats_aac__mp4_matrix(&w);
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_end(&w, b);
  if (priming || padding) {
    size_t edts = cats_aac__mp4_box(&w, "edts");
    b = cats_aac__mp4_box(&w, "elst");
    cats_aac__mp4_be(&w, 0, 4);
    cats_aac__mp4_be(&w, 1, 4);
    cats_aac__mp4_be(&w, play, 4);
    cats_aac__mp4_be(&w, priming, 4);
    cats_aac__mp4_be(&w, 65536, 4);
    cats_aac__mp4_end(&w, b);
    cats_aac__mp4_end(&w, edts);
  }
  size_t mdia = cats_aac__mp4_box(&w, "mdia");
  b = cats_aac__mp4_box(&w, "mdhd");
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_be(&w, rate, 4);
  cats_aac__mp4_be(&w, frames, 4);
  cats_aac__mp4_be(&w, 0x55c4, 2);
  cats_aac__mp4_be(&w, 0, 2);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "hdlr");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_put(&w, "soun", 4);
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_put(&w, "cats AAC", 9);
  cats_aac__mp4_end(&w, b);
  size_t minf = cats_aac__mp4_box(&w, "minf");
  b = cats_aac__mp4_box(&w, "smhd");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_end(&w, b);
  size_t dinf = cats_aac__mp4_box(&w, "dinf"), dref = cats_aac__mp4_box(&w, "dref");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  b = cats_aac__mp4_box(&w, "url ");
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, dref);
  cats_aac__mp4_end(&w, dinf);
  size_t stbl = cats_aac__mp4_box(&w, "stbl"), stsd = cats_aac__mp4_box(&w, "stsd");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  size_t entry = cats_aac__mp4_box(&w, "mp4a");
  cats_aac__mp4_put(&w, NULL, 6);
  cats_aac__mp4_be(&w, 1, 2);
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_be(&w, ch, 2);
  cats_aac__mp4_be(&w, 16, 2);
  cats_aac__mp4_put(&w, NULL, 4);
  cats_aac__mp4_be(&w, rate <= 65535 ? rate << 16 : 0, 4);
  b = cats_aac__mp4_box(&w, "esds");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_desc(&w, 3, (unsigned)(3 + 5 + 13 + 5 + asc_n + 6));
  cats_aac__mp4_be(&w, 1, 2);
  cats_aac__mp4_be(&w, 0, 1);
  cats_aac__mp4_desc(&w, 4, (unsigned)(13 + 5 + asc_n));
  cats_aac__mp4_be(&w, 0x40, 1);
  cats_aac__mp4_be(&w, 0x15, 1);
  cats_aac__mp4_be(&w, max_au, 3);
  cats_aac__mp4_be(&w, (uint64_t)max_au * 8u * rate / au_samples, 4);
  cats_aac__mp4_be(&w, (uint64_t)payload * 8u * rate / frames, 4);
  cats_aac__mp4_desc(&w, 5, (unsigned)asc_n);
  cats_aac__mp4_put(&w, asc, asc_n);
  cats_aac__mp4_desc(&w, 6, 1);
  cats_aac__mp4_be(&w, 2, 1);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, entry);
  cats_aac__mp4_end(&w, stsd);
  b = cats_aac__mp4_box(&w, "stts");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_be(&w, count, 4);
  cats_aac__mp4_be(&w, au_samples, 4);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "stsc");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_be(&w, count, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "stsz");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_be(&w, count, 4);
  for (at = 0; at < bytes;) {
    unsigned f, c;
    size_t n;
    if (cats_aac__adts_header(adts + at, bytes - at, &f, &c, &n)) {
      free(w.p);
      return -1;
    }
    cats_aac__mp4_be(&w, n - 7, 4);
    at += n;
  }
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "stco");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_be(&w, offset, 4);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, stbl);
  cats_aac__mp4_end(&w, minf);
  cats_aac__mp4_end(&w, mdia);
  cats_aac__mp4_end(&w, trak);
  cats_aac__mp4_end(&w, moov);
  if (w.bad) {
    free(w.p);
    return -2;
  }
  *out = w.p;
  *out_bytes = w.n;
  if (info) {
    cats_aac_mp4_info z = {rate, ch, count, frames, priming, padding, play};
    *info = z;
  }
  return 0;
}
static inline int cats_aac_mux_m4a(const uint8_t *adts, size_t bytes, size_t priming, size_t padding, uint8_t **out, size_t *out_bytes, cats_aac_mp4_info *info)
{
  return cats_aac__mux_m4a_ex(adts, bytes, priming, padding, out, out_bytes, info, 0);
}
/* Encode from PCM; mode 0 bandwise, mode 1 TNS. The edit list expresses
 * exact source duration. stats describes ADTS encoder, not container bytes. */
static inline int cats_aac_encode_m4a(const int16_t *pcm, size_t samples, const cats_aac_config *c, unsigned mode, uint8_t **out, size_t *bytes, cats_aac_stats *stats, cats_aac_mp4_info *info, cats_aac_tns_stats *tns)
{
  if (!out || !bytes || mode > 1)return -1;
  uint8_t *adts = NULL;
  size_t n = 0;
  cats_aac_stats st;
  cats_aac_tns_stats ts;
  memset(&ts, 0, sizeof(ts));
  int rc = mode ? cats_aac_encode_adts_tns(pcm, samples, c, &adts, &n, &st, NULL, &ts) : cats_aac_encode_adts_bandwise(pcm, samples, c, &adts, &n, &st, NULL, NULL);
  if (rc)return rc;
  rc = cats_aac_mux_m4a(adts, n, st.priming_samples, st.end_padding, out, bytes, info);
  free(adts);
  if (!rc) {
    if (stats) * stats = st;
    if (tns) * tns = ts;
  }
  return rc;
}
/* Non-fragmented ISO BMFF reader. All sizes/offsets checked, no recursive
 * unbounded scanning. stco/co64, stsc, stsz, stts, v0/v1 headers, esds. */
typedef struct cats_aac__mp4_span {
  const uint8_t *p;
  size_t n;
} cats_aac__mp4_span;
static inline uint32_t cats_aac__mp4_u32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t cats_aac__mp4_u64(const uint8_t *p)
{
  return ((uint64_t)cats_aac__mp4_u32(p) << 32) | cats_aac__mp4_u32(p + 4);
}
static inline unsigned cats_aac__mp4_u16(const uint8_t *p)
{
  return ((unsigned)p[0] << 8) | p[1];
}
static inline int cats_aac__mp4_next(cats_aac__mp4_span s, size_t *at, cats_aac__mp4_span *v, const uint8_t **tag)
{
  if (*at > s.n || s.n - *at < 8)return -1;
  const uint8_t *p = s.p + *at;
  uint64_t n = cats_aac__mp4_u32(p);
  size_t head = 8;
  *tag = p + 4;
  if (n == 1) {
    if (s.n - *at < 16)return -1;
    n = cats_aac__mp4_u64(p + 8);
    head = 16;
  } else if (!n)n = s.n - *at;
  if (n < head || n > s.n - *at)return -1;
  v->p = p + head;
  v->n = (size_t)n - head;
  *at += (size_t)n;
  return 0;
}
/* Top-level variant of cats_aac__mp4_next: a last box whose declared size runs past the end of the file
 * (truncated download) is clamped to what is there. */
static inline int cats_aac__mp4_next_top(cats_aac__mp4_span s, size_t *at, cats_aac__mp4_span *v, const uint8_t **tag)
{
  if (*at > s.n || s.n - *at < 8)return -1;
  const uint8_t *p = s.p + *at;
  uint64_t n = cats_aac__mp4_u32(p);
  size_t head = n == 1 ? 16 : 8;
  if (n == 1 && s.n - *at >= 16)n = cats_aac__mp4_u64(p + 8);
  if (n > s.n - *at && n >= head && s.n - *at >= head && !memcmp(p + 4, "mdat", 4)) {
    *tag = p + 4;
    v->p = p + head;
    v->n = s.n - *at - head;
    *at = s.n;
    return 0;
  }
  return cats_aac__mp4_next(s, at, v, tag);
}
static inline int cats_aac__mp4_find(cats_aac__mp4_span s, const char *name, cats_aac__mp4_span *v)
{
  size_t at = 0;
  while (at < s.n) {
    cats_aac__mp4_span b;
    const uint8_t *tag;
    if (cats_aac__mp4_next(s, &at, &b, &tag))return -1;
    if (!memcmp(tag, name, 4)) {
      *v = b;
      return 0;
    }
  }
  return -1;
}
static inline int cats_aac__mp4_descriptor(cats_aac__mp4_span s, size_t *at, cats_aac__mp4_span *v, unsigned *tag)
{
  if (*at >= s.n)return -1;
  *tag = s.p[(*at)++];
  uint32_t n = 0;
  for (unsigned i = 0; i < 4; i++) {
    if (*at >= s.n)return -1;
    unsigned z = s.p[(*at)++];
    n = (n << 7) | (z & 127);
    if (!(z & 128)) {
      if (n > s.n - *at)return -1;
      v->p = s.p + *at;
      v->n = n;
      *at += n;
      return 0;
    }
  }
  return -1;
}
static inline int cats_aac__mp4_esds(cats_aac__mp4_span es, cats_aac__mp4_span *asc)
{
  if (es.n < 4 || cats_aac__mp4_u32(es.p))return -1;
  size_t at = 4;
  unsigned tag;
  cats_aac__mp4_span e, dc;
  if (cats_aac__mp4_descriptor(es, &at, &e, &tag) || tag != 3 || e.n < 3)return -1;
  at = 3;
  unsigned flags = e.p[2];
  if (flags & 128)at += 2;
  if (flags & 64) {
    if (at >= e.n)return -1;
    at += 1u+e.p[at];
  }
  if (flags & 32)at += 2;
  if (at > e.n || cats_aac__mp4_descriptor(e, &at, &dc, &tag) || tag != 4 || dc.n < 13 || (dc.p[0] != 0x40 && dc.p[0] != 0x67) || (dc.p[1] >> 2) != 5)return -1;
  at = 13;
  while (at < dc.n) {
    cats_aac__mp4_span b;
    if (cats_aac__mp4_descriptor(dc, &at, &b, &tag))return -1;
    if (tag == 5) {
      *asc = b;
      return 0;
    }
  }
  return -1;
}
static inline int cats_aac__mp4_timescale(cats_aac__mp4_span s, unsigned *rate)
{
  if (s.n < 20 || s.p[0] > 1)return -1;
  size_t at = s.p[0] ? 20 : 12;
  if (s.n < at + 4)return -1;
  *rate = cats_aac__mp4_u32(s.p + at);
  return !*rate ? -1 : 0;
}
static inline int cats_aac__mp4_track(cats_aac__mp4_span moov, cats_aac__mp4_span *track, cats_aac__mp4_span *table, cats_aac__mp4_span *asc, unsigned *media_rate)
{
  size_t pos = 0;
  while (pos < moov.n) {
    cats_aac__mp4_span t, mdia, minf, tab, sd, h, mdhd, entry, children, es, wave;
    const uint8_t *tag;
    if (cats_aac__mp4_next(moov, &pos, &t, &tag))return -1;
    if (memcmp(tag, "trak", 4))continue;
    if (cats_aac__mp4_find(t, "mdia", &mdia) || cats_aac__mp4_find(mdia, "hdlr", &h) || h.n < 12 || memcmp(h.p + 8, "soun", 4) || cats_aac__mp4_find(mdia, "minf", &minf) || cats_aac__mp4_find(minf, "stbl", &tab) || cats_aac__mp4_find(tab, "stsd", &sd) || sd.n < 8 || cats_aac__mp4_u32(sd.p) || cats_aac__mp4_u32(sd.p + 4) != 1)continue;
    size_t at = 8;
    if (cats_aac__mp4_next(sd, &at, &entry, &tag) || memcmp(tag, "mp4a", 4) || entry.n < 28 || cats_aac__mp4_u16(entry.p + 6) != 1)continue;
    unsigned ver = cats_aac__mp4_u16(entry.p + 8);
    size_t off = ver == 0 ? 28 : ver == 1 ? 44 : 0;
    if (!off || entry.n < off)return -1;
    children.p = entry.p + off;
    children.n = entry.n - off;
    if (cats_aac__mp4_find(children, "esds", &es)) {
      if (cats_aac__mp4_find(children, "wave", &wave) || cats_aac__mp4_find(wave, "esds", &es))return -1;
    }
    if (cats_aac__mp4_esds(es, asc) || cats_aac__mp4_find(mdia, "mdhd", &mdhd) || cats_aac__mp4_timescale(mdhd, media_rate))return -1;
    *track = t;
    *table = tab;
    return 0;
  }
  return -1;
}
static inline int cats_aac__mp4_edit(cats_aac__mp4_span track, unsigned movie_rate, unsigned rate, uint64_t media_frames, uint64_t *start, uint64_t *length)
{
  cats_aac__mp4_span ed, el;
  *start = 0;
  *length = media_frames;
  if (cats_aac__mp4_find(track, "edts", &ed))return 0;
  if (cats_aac__mp4_find(ed, "elst", &el) || el.n < 8 || el.p[0] > 1 || cats_aac__mp4_u32(el.p + 4) != 1)return -1;
  unsigned v = el.p[0];
  if (el.n < (v ? 28u : 20u))return -1;
  uint64_t dur = v ? cats_aac__mp4_u64(el.p + 8) : cats_aac__mp4_u32(el.p + 8), time = v ? cats_aac__mp4_u64(el.p + 16) : cats_aac__mp4_u32(el.p + 12);
  if (cats_aac__mp4_u32(el.p + (v ? 24 : 16)) != 65536 || !dur || time >= media_frames || dur > (UINT64_MAX - movie_rate / 2u) / rate)return -1;
  uint64_t n = (dur * rate + movie_rate / 2u) / movie_rate;
  if (!n)return -1;
  if (n > media_frames - time) {
    /* external movie time scale may round duration */uint64_t tolerance = (rate + (uint64_t)movie_rate - 1) / movie_rate;
    if (n - (media_frames - time) > tolerance)return -1;
    n = media_frames - time;
  }
  *start = time;
  *length = n;
  return 0;
}
/* trim=0: all decoded AAC frames, including codec delay/padding.
 * trim=1: one unit-rate nonnegative edit, or stts media duration when
 * no edit. max_pcm_bytes bounds the full decoded allocation, before trim.
 * Only non-fragmented local samples; unsupported inputs fail explicitly. */
static inline int cats_aac_decode_m4a(const uint8_t *file, size_t bytes, size_t max_pcm_bytes, unsigned trim, float **out, size_t *samples, cats_aac_decode_info *info, cats_aac_mp4_info *mp4)
{
  if (!file || bytes < 8 || !max_pcm_bytes || trim > 1 || !out || !samples)return -1;
  cats_aac__mp4_span f = {file, bytes}, moov = {NULL, 0}, mdat[64], track, tab, asc, sz, sc, co, ts, mvhd;
  unsigned nd = 0, media_rate = 0, movie_rate = 0, wide = 0;
  size_t at = 0;
  while (at < bytes) {
    cats_aac__mp4_span b;
    const uint8_t *tag;
    if (cats_aac__mp4_next(f, &at, &b, &tag))return -1;
    if (!memcmp(tag, "moov", 4)) {
      if (moov.p)return -1;
      moov = b;
    } else if (!memcmp(tag, "mdat", 4)) {
      if (nd && mdat[nd-1].p + mdat[nd-1].n < b.p && b.p - (mdat[nd-1].p + mdat[nd-1].n) <= 16) mdat[nd-1].n = (size_t)(b.p - mdat[nd-1].p) + b.n;
        else { if (nd >= 64) return -1; mdat[nd++] = b; }
    } else if (!memcmp(tag, "moof", 4))return -1;
  }
  if (!moov.p || !nd || !cats_aac__mp4_find(moov, "mvex", &track) || cats_aac__mp4_find(moov, "mvhd", &mvhd) || cats_aac__mp4_timescale(mvhd, &movie_rate) || cats_aac__mp4_track(moov, &track, &tab, &asc, &media_rate) || cats_aac__mp4_find(tab, "stsz", &sz) || cats_aac__mp4_find(tab, "stsc", &sc) || cats_aac__mp4_find(tab, "stts", &ts))return -1;
  if (cats_aac__mp4_find(tab, "stco", &co)) {
    if (cats_aac__mp4_find(tab, "co64", &co))return -1;
    wide = 1;
  }
  if (sz.n < 12 || sc.n < 8 || co.n < 8 || ts.n < 8 || cats_aac__mp4_u32(sz.p) || cats_aac__mp4_u32(sc.p) || cats_aac__mp4_u32(co.p) || cats_aac__mp4_u32(ts.p))return -1;
  unsigned fixed = cats_aac__mp4_u32(sz.p + 4), count = cats_aac__mp4_u32(sz.p + 8), runs = cats_aac__mp4_u32(sc.p + 4), chunks = cats_aac__mp4_u32(co.p + 4), times = cats_aac__mp4_u32(ts.p + 4), unit = wide ? 8 : 4;
  if (!count || !runs || !chunks || !times || count > bytes || runs > (sc.n - 8) / 12 || chunks > (co.n - 8) / unit || times > (ts.n - 8) / 8 || (!fixed && count > (sz.n - 12) / 4) || fixed > 8191)return -1;
  uint64_t media = 0, nt = 0;
  for (unsigned i = 0; i < times; i++) {
    const uint8_t *p = ts.p + 8 + (size_t)i * 8;
    unsigned n = cats_aac__mp4_u32(p), delta = cats_aac__mp4_u32(p + 4);
    if (!n || n > count - nt || !delta || delta > 2048 )return -1;
    nt += n;
    media += (uint64_t)n * delta;
  }
  if (nt != count)return -1;
  media = (uint64_t)count * 1024u;   /* every AAC-LC frame is 1024 samples; some muxers write jittered stts deltas (1014, 1015, 1058 ...) */
  for (unsigned i = 0; i < runs; i++) {
    const uint8_t *p = sc.p + 8 + (size_t)i * 12;
    unsigned c = cats_aac__mp4_u32(p);
    if (!c || c > chunks || (!i && c != 1) || (i && c <= cats_aac__mp4_u32(p - 12)) || !cats_aac__mp4_u32(p + 4) || cats_aac__mp4_u32(p + 8) != 1)return -1;
  }
  cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d));
  if (!d)return -2;
  float *pcm = NULL;
  int rc = -1;
  unsigned ch = 0, run = 0, k = 0;
  uint32_t mask = 0;
  uint64_t all = (uint64_t)count * 1024u, start = 0, length = all;
  if (cats_aac__asc_init(d, asc.p, asc.n) || d->stats.sample_rate != media_rate)goto done;
  ch = d->layout.ch;
  mask = d->layout.mask;
  if (trim && cats_aac__mp4_edit(track, movie_rate, media_rate, media, &start, &length))goto done;
  if (all > max_pcm_bytes / (ch * sizeof(float)) || all > SIZE_MAX / (ch * sizeof(float))) {
    rc = -3;
    goto done;
  }
  pcm = (float*)malloc((size_t)all * ch * sizeof(float));
  if (!pcm) {
    rc = -2;
    goto done;
  }
  for (unsigned j = 0; j < chunks; j++) {
    while (run + 1 < runs && cats_aac__mp4_u32(sc.p + 8 + (size_t)(run + 1) * 12) == j + 1)run++;
    unsigned n = cats_aac__mp4_u32(sc.p + 12 + (size_t)run * 12);
    uint64_t off = wide ? cats_aac__mp4_u64(co.p + 8 + (size_t)j * unit) : cats_aac__mp4_u32(co.p + 8 + (size_t)j * unit);
    if (n > count - k || off >= bytes)goto done;
    unsigned m = 0;
    for (; m < nd; m++) {
      size_t lo = (size_t)(mdat[m].p - file);
      if (off >= lo && off - lo < mdat[m].n)break;
    }
    if (m == nd)goto done;
    size_t end = (size_t)(mdat[m].p - file) + mdat[m].n;
    for (unsigned i = 0; i < n; i++, k++) {
      unsigned z = fixed ? fixed : cats_aac__mp4_u32(sz.p + 12 + (size_t)k * 4);
      if (!z || z > 8191 || off > end || z > end - off || cats_aac__read_au_f32(d, file + (size_t)off, z, pcm + (size_t)k * 1024u * ch) || d->layout.ch != ch || d->layout.mask != mask)goto done;
      off += z;
      d->stats.access_units++;
    }
  }
  if (k != count || !length || start >= all)goto done;
  /* A remuxer may extend the final sample duration beyond one AAC frame.
   * There are no additional decoded PCM samples in that final timing gap. */
  if (length > all - start) {
    if (media <= all || length - (all - start) > media - all)goto done;
    length = all - start;
  }
  if (start)memmove(pcm, pcm + (size_t)start * ch, (size_t)length * ch * sizeof(float));
  if (info) * info = d->stats;
  if (mp4) {
    cats_aac_mp4_info v = {media_rate, ch, count, (size_t)all, (size_t)start, (size_t)(all - start - length), (size_t)length};
    *mp4 = v;
  }
  *out = pcm;
  *samples = (size_t)length * ch;
  pcm = NULL;
  rc = 0;
done: free(pcm);
  free(d);
  return rc;
}
/* ---- Streaming M4A/MP4 AAC decode ----
 * Incremental decode of a local, non-fragmented MP4/M4A held in memory (typically mmap'ed): only the
 * sample tables are parsed at open; access units are decoded on demand, so playback starts at once and
 * memory stays O(1) in duration.
 *   cats_m4s_audio *a = cats_m4s_audio_open(file, n);        // NULL if there is no AAC track
 *   cats_m4s_audio_seek(a, frame);                           // trimmed PCM frame index
 *   size_t got = cats_m4s_audio_read(a, floats, frames);     // interleaved float32, 0 at end
 * The decoder state is private to the handle; use one thread per handle. */

/* the track timescale must be the core rate or, with SBR, the output rate */
static inline int cats_aac__m4s_rate_ok(const cats_aac__decoder *d, unsigned media_rate)
{
  return media_rate == d->stats.sample_rate || (d->sbr && media_rate == 2u * d->stats.sample_rate);
}
typedef struct {
  const uint8_t *file;
  cats_aac__decoder *d;
  unsigned ch, rate;
  unsigned spa;                 /* PCM frames per access unit: 1024, or 2048 with SBR */
  uint32_t count;               /* access units */
  uint64_t *off;                /* per-AU file offset */
  uint32_t *sz;                 /* per-AU size */
  uint64_t start, length;       /* trimmed window, in PCM frames of the untrimmed stream */
  uint32_t next_au;
  uint32_t rng_known;            /* contiguous LC prefix with known PNS state */
  uint32_t *rng_after;          /* allocated on the first noise-coded AU */
  uint64_t cur;                 /* untrimmed frame index of buf[buf_i] */
  uint64_t want;                /* drop frames below this (seek target) */
  double *buf;
  size_t buf_i, buf_n;          /* in frames */
  uint8_t *own;                 /* demuxed elementary stream (transport stream input), file points into it */
} cats_m4s_audio;

static inline void cats_m4s_audio_close(cats_m4s_audio *a)
{
  if (!a) return;
  if (a->d) cats_aac__sbr_free(a->d);
  free(a->rng_after); free(a->off); free(a->sz); free(a->buf); free(a->d); free(a->own);
  free(a);
}

/* Total trimmed length in PCM frames. */
static inline uint64_t cats_m4s_audio_frames(const cats_m4s_audio *a) { return a->length; }

static inline void cats_m4s_audio_seek(cats_m4s_audio *a, uint64_t frame)
{
  if (frame > a->length) frame = a->length;
  uint64_t target = a->start + frame;
  uint64_t au = target / a->spa;
  /* two AUs of pre-roll rebuild the MDCT overlap state; SBR also needs its QMF history and the
   * time-differential envelope chain, which a longer run settles */
  uint64_t lead = a->d->sbr ? 24u : 2u, pre = au >= lead ? au - lead : 0;
  /* Starting at AU zero must reproduce a fresh decoder, even on tracks
   * without an edit list to hide the first overlap block. */
  if (!pre && a->next_au) {
    cats_aac__decoder *d = a->d;
    memset(d->overlap, 0, sizeof d->overlap);
    memset(d->shape, 0, sizeof d->shape);
    d->rng = 0x1f2e3d4cu;
    if (d->sbr) {
      cats_sbr *s = d->sbr;
      memset(s->el, 0, sizeof s->el);
      memset(s->ch, 0, 2u * d->layout.n * sizeof *s->ch);
      for (unsigned i = 0; i < 2u * d->layout.n; i++) {
        s->ch[i].la_prev = -1;
        s->ch[i].reset = 1;
      }
    }
  }
  a->next_au = (uint32_t)(pre < a->count ? pre : a->count);
  if (!a->d->sbr && a->next_au <= a->rng_known)
    a->d->rng = a->next_au && a->rng_after ? a->rng_after[a->next_au - 1] : 0x1f2e3d4cu;
  a->cur = (uint64_t)a->next_au * a->spa;
  a->want = target;
  a->buf_i = a->buf_n = 0;
}

/* Fill up to `frames` interleaved double frames (nominal +-1.0, the decoder's own precision). Returns frames
 * written (0 at end or on error). */
static inline size_t cats_m4s_audio_read_f64(cats_m4s_audio *a, double *out, size_t frames)
{
  size_t done = 0;
  uint64_t end = a->start + a->length;
  while (done < frames) {
    if (a->buf_i >= a->buf_n) {
      if (a->next_au >= a->count || a->cur >= end) break;
      uint32_t k = a->next_au++;
      uint32_t before = a->d->rng;
      if (cats_aac__read_au(a->d, a->file + a->off[k], a->sz[k], a->buf)) break;
      if (!a->d->sbr && k >= a->rng_known) {
        if (a->d->rng != before && k > a->rng_known) {
          /* A seek skipped unindexed AUs. Only PNS depends on their RNG.
           * Resume at the known prefix, rebuilding overlap before advancing
           * to the first sample that has not yet been returned. */
          uint64_t resume = a->want > a->cur ? a->want : a->cur;
          uint32_t pre = a->rng_known > 2 ? a->rng_known - 2 : 0;
          memset(a->d->overlap, 0, sizeof a->d->overlap);
          memset(a->d->shape, 0, sizeof a->d->shape);
          a->d->rng = pre && a->rng_after ? a->rng_after[pre - 1] : 0x1f2e3d4cu;
          a->next_au = pre;
          a->cur = (uint64_t)pre * a->spa;
          a->want = resume;
          continue;
        }
        if (k == a->rng_known) {
          if (!a->rng_after && a->d->rng != before) {
            a->rng_after = (uint32_t *)calloc(a->count, sizeof *a->rng_after);
            if (!a->rng_after) {
              a->next_au = a->count;
              break;
            }
            for (uint32_t i = 0; i < k; ++i) a->rng_after[i] = before;
          }
          if (a->rng_after) a->rng_after[k] = a->d->rng;
          a->rng_known++;
        }
      }
      a->buf_i = 0;
      a->buf_n = a->spa;
    }
    /* drop pre-roll / priming */
    while (a->buf_i < a->buf_n && a->cur < a->want) { a->buf_i++; a->cur++; }
    size_t n = a->buf_n - a->buf_i;
    if (n > frames - done) n = frames - done;
    if (a->cur + n > end) n = a->cur >= end ? 0 : (size_t)(end - a->cur);
    if (!n) { if (a->cur >= end) break; continue; }
    memcpy(out + done * a->ch, a->buf + a->buf_i * a->ch, n * a->ch * sizeof(double));
    a->buf_i += n; a->cur += n; done += n;
  }
  return done;
}
/* float32 flavour (kept for existing callers): rounded from the double result */
static inline size_t cats_m4s_audio_read(cats_m4s_audio *a, float *out, size_t frames)
{
  double t[2048 * 8];
  size_t done = 0, per = 2048u * 8u / (a->ch ? a->ch : 1u);
  while (done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_m4s_audio_read_f64(a, t, n);
    for (size_t i = 0; i < g * a->ch; i++)out[done * a->ch + i] = (float)t[i];
    done += g;
    if (g < n) break;
  }
  return done;
}
/* int64 full scale (the double result scaled to 2^63, rounded) */
static inline size_t cats_m4s_audio_read_i64(cats_m4s_audio *a, int64_t *out, size_t frames)
{
  double t[2048 * 8];
  size_t done = 0, per = 2048u * 8u / (a->ch ? a->ch : 1u);
  while (done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_m4s_audio_read_f64(a, t, n);
    for (size_t i = 0; i < g * a->ch; i++) {
      double v = t[i] * 9223372036854775808.0;
      out[done * a->ch + i] = v >= 9223372036854775807.0 ? INT64_MAX : v <= -9223372036854775808.0 ? INT64_MIN : (int64_t)floor(v + 0.5);
    }
    done += g;
    if (g < n) break;
  }
  return done;
}
/* Quantize the double output once, at the requested PCM width. */
static inline size_t cats_m4s__read_pcm(cats_m4s_audio *a, int32_t *out, size_t frames, unsigned bits)
{
  const double scale = ldexp(1.0, (int)bits - 1);
  double t[2048 * 8];
  size_t done = 0, per = 2048u * 8u / (a->ch ? a->ch : 1u);
  while (done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_m4s_audio_read_f64(a, t, n);
    for (size_t i = 0; i < g * a->ch; i++) {
      double v = floor(t[i] * scale + 0.5);
      out[done * a->ch + i] = (int32_t)(v >= scale ? scale - 1 : v < -scale ? -scale : v == v ? v : 0);
    }
    done += g;
    if (g < n) break;
  }
  return done;
}
static inline size_t cats_m4s_audio_read_i32(cats_m4s_audio *a, int32_t *out, size_t frames)
{
  return cats_m4s__read_pcm(a, out, frames, 32);
}

static inline cats_m4s_audio *cats_m4s__open_plain(const uint8_t *file, size_t bytes)
{
  if (!file || bytes < 8) return NULL;
  cats_aac__mp4_span f = {file, bytes}, moov = {NULL, 0}, mdat[64], track, tab, asc, sz, sc, co, ts, mvhd;
  unsigned nd = 0, media_rate = 0, movie_rate = 0, wide = 0;
  size_t at = 0;
  while (at < bytes) {
    cats_aac__mp4_span b;
    const uint8_t *tag;
    if (cats_aac__mp4_next_top(f, &at, &b, &tag)) { if (moov.p && nd) break; return NULL; }   /* trailing junk after the last box */
    if (!memcmp(tag, "moov", 4)) { if (moov.p) return NULL; moov = b; }
    else if (!memcmp(tag, "mdat", 4)) { /* back-to-back mdat boxes are merged */
      if (nd && mdat[nd-1].p + mdat[nd-1].n < b.p && b.p - (mdat[nd-1].p + mdat[nd-1].n) <= 16) mdat[nd-1].n = (size_t)(b.p - mdat[nd-1].p) + b.n;
        else { if (nd >= 64) return NULL; mdat[nd++] = b; } }
    else if (!memcmp(tag, "moof", 4)) return NULL;
  }
  if (!moov.p || !nd || !cats_aac__mp4_find(moov, "mvex", &track) || cats_aac__mp4_find(moov, "mvhd", &mvhd) ||
      cats_aac__mp4_timescale(mvhd, &movie_rate) || cats_aac__mp4_track(moov, &track, &tab, &asc, &media_rate) ||
      cats_aac__mp4_find(tab, "stsz", &sz) || cats_aac__mp4_find(tab, "stsc", &sc) || cats_aac__mp4_find(tab, "stts", &ts))
    return NULL;
  if (cats_aac__mp4_find(tab, "stco", &co)) {
    if (cats_aac__mp4_find(tab, "co64", &co)) return NULL;
    wide = 1;
  }
  if (sz.n < 12 || sc.n < 8 || co.n < 8 || ts.n < 8 || cats_aac__mp4_u32(sz.p) || cats_aac__mp4_u32(sc.p) ||
      cats_aac__mp4_u32(co.p) || cats_aac__mp4_u32(ts.p))
    return NULL;
  unsigned fixed = cats_aac__mp4_u32(sz.p + 4), count = cats_aac__mp4_u32(sz.p + 8), runs = cats_aac__mp4_u32(sc.p + 4),
           chunks = cats_aac__mp4_u32(co.p + 4), times = cats_aac__mp4_u32(ts.p + 4), unit = wide ? 8 : 4;
  if (!count || !runs || !chunks || !times || count > bytes || runs > (sc.n - 8) / 12 || chunks > (co.n - 8) / unit ||
      times > (ts.n - 8) / 8 || (!fixed && count > (sz.n - 12) / 4) || fixed > 8191)
    return NULL;
  uint64_t media = 0, nt = 0;
  for (unsigned i = 0; i < times; i++) {
    const uint8_t *p = ts.p + 8 + (size_t)i * 8;
    unsigned n = cats_aac__mp4_u32(p), delta = cats_aac__mp4_u32(p + 4);
    if (!n || n > count - nt || !delta || delta > 2048 ) return NULL;
    nt += n;
    media += (uint64_t)n * delta;
  }
  if (nt != count) return NULL;
  media = (uint64_t)count * 1024u;   /* see cats_aac_decode_m4a */
  for (unsigned i = 0; i < runs; i++) {
    const uint8_t *p = sc.p + 8 + (size_t)i * 12;
    unsigned c = cats_aac__mp4_u32(p);
    if (!c || c > chunks || (!i && c != 1) || (i && c <= cats_aac__mp4_u32(p - 12)) || !cats_aac__mp4_u32(p + 4) ||
        cats_aac__mp4_u32(p + 8) != 1)
      return NULL;
  }
  cats_m4s_audio *a = (cats_m4s_audio *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->file = file;
  a->d = (cats_aac__decoder *)malloc(sizeof *a->d);
  a->off = (uint64_t *)malloc((size_t)count * sizeof *a->off);
  a->sz = (uint32_t *)malloc((size_t)count * sizeof *a->sz);
  if (!a->d || !a->off || !a->sz) goto fail;
  if (cats_aac__asc_init_ex(a->d, asc.p, asc.n, 1) || !cats_aac__m4s_rate_ok(a->d, media_rate)) goto fail;
  a->ch = a->d->layout.ch;
  a->spa = cats_aac__au_frames(a->d);
  a->rate = a->d->sbr ? 2u * a->d->stats.sample_rate : a->d->stats.sample_rate;
  a->count = count;
  if (!a->ch || a->ch > 8) goto fail;
  a->buf = (double *)malloc((size_t)a->spa * a->ch * sizeof(double));
  if (!a->buf) goto fail;
  {
    uint64_t all = (uint64_t)count * a->spa, st = 0, len = all, sc = media_rate == a->rate ? 1u : 2u;
    if (cats_aac__mp4_edit(track, movie_rate, media_rate, media * (a->spa / 1024u) / sc, &st, &len)) { st = 0; len = all; }
    else if (sc == 2u) { st *= 2u; len *= 2u; }
    if (st > all) st = all;
    if (len > all - st) len = all - st;
    a->start = st;
    a->length = len;
  }
  unsigned run = 0, k = 0;
  for (unsigned j = 0; j < chunks; j++) {
    while (run + 1 < runs && cats_aac__mp4_u32(sc.p + 8 + (size_t)(run + 1) * 12) == j + 1) run++;
    unsigned n = cats_aac__mp4_u32(sc.p + 12 + (size_t)run * 12);
    uint64_t off = wide ? cats_aac__mp4_u64(co.p + 8 + (size_t)j * unit) : cats_aac__mp4_u32(co.p + 8 + (size_t)j * unit);
    if (n > count - k) goto fail;
    if (off >= bytes) break;                       /* chunk table points past a truncated file */
    unsigned m = 0;
    for (; m < nd; m++) {
      size_t lo = (size_t)(mdat[m].p - file);
      if (off >= lo && off - lo < mdat[m].n) break;
    }
    if (m == nd) break;
    size_t end = (size_t)(mdat[m].p - file) + mdat[m].n;
    int cut = 0;
    for (unsigned i = 0; i < n; i++, k++) {
      unsigned z = fixed ? fixed : cats_aac__mp4_u32(sz.p + 12 + (size_t)k * 4);
      if (!z || z > 8191) goto fail;
      if (off > end || z > end - off) { cut = 1; break; }   /* truncated mdat: keep the access units that are there */
      a->off[k] = off;
      a->sz[k] = z;
      off += z;
    }
    if (cut) break;
  }
  if (k != count) {
    if (!k) goto fail;
    a->count = count = k;
    {
      uint64_t all = (uint64_t)count * a->spa;
      if (a->start > all) goto fail;
      if (a->length > all - a->start) a->length = all - a->start;
    }
  }
  if (!a->length) goto fail;
  cats_m4s_audio_seek(a, 0);
  return a;
fail:
  cats_m4s_audio_close(a);
  return NULL;
}
/* Fragmented MP4 (moov with an empty sample table + mvex, then moof/mdat pairs, DASH-style or ffmpeg
 * -movflags frag_keyframe): the access-unit table is built from the tfhd/trun boxes of every moof. */
static inline cats_m4s_audio *cats_m4s__open_frag(const uint8_t *file, size_t bytes)
{
  cats_aac__mp4_span f = {file, bytes}, moov = {NULL, 0}, track, tab, asc, mvhd, mvex, tkhd, trex;
  unsigned media_rate = 0, movie_rate = 0, tid = 0, def_size = 0;
  size_t at = 0, cnt = 0, cap = 0;
  uint64_t *off = NULL;
  uint32_t *sz = NULL;
  cats_m4s_audio *a = NULL;
  while (at < bytes) {
    cats_aac__mp4_span b;
    const uint8_t *tag;
    if (cats_aac__mp4_next_top(f, &at, &b, &tag)) break;
    if (!memcmp(tag, "moov", 4)) { moov = b; break; }
  }
  if (!moov.p || cats_aac__mp4_find(moov, "mvex", &mvex) || cats_aac__mp4_find(moov, "mvhd", &mvhd) ||
      cats_aac__mp4_timescale(mvhd, &movie_rate) || cats_aac__mp4_track(moov, &track, &tab, &asc, &media_rate) ||
      cats_aac__mp4_find(track, "tkhd", &tkhd) || tkhd.n < 24)
    return NULL;
  tid = cats_aac__mp4_u32(tkhd.p + (tkhd.p[0] == 1 ? 20 : 12));
  {
    size_t p = 0;
    cats_aac__mp4_span t;
    const uint8_t *tag;
    while (!cats_aac__mp4_next(mvex, &p, &t, &tag)) {
      if (!memcmp(tag, "trex", 4) && t.n >= 24 && cats_aac__mp4_u32(t.p + 4) == tid) def_size = cats_aac__mp4_u32(t.p + 16);
    }
    (void)trex;
  }
  at = 0;
  while (at < bytes) {
    cats_aac__mp4_span b, tr;
    const uint8_t *tag;
    size_t box0 = at, p = 0;
    if (cats_aac__mp4_next_top(f, &at, &b, &tag)) break;
    if (memcmp(tag, "moof", 4)) continue;
    while (!cats_aac__mp4_next(b, &p, &tr, &tag)) {
      cats_aac__mp4_span tfhd, run;
      size_t q = 0;
      uint64_t base = box0, next = 0;
      unsigned fl, tsz = def_size, have_next = 0;
      const uint8_t *tg;
      if (memcmp(tag, "traf", 4) || cats_aac__mp4_find(tr, "tfhd", &tfhd) || tfhd.n < 8 || cats_aac__mp4_u32(tfhd.p + 4) != tid)
        continue;
      fl = cats_aac__mp4_u32(tfhd.p) & 0xffffffu;
      {
        size_t o = 8;
        if (fl & 1) { if (tfhd.n < o + 8) goto fail; base = cats_aac__mp4_u64(tfhd.p + o); o += 8; }
        if (fl & 2) o += 4;
        if (fl & 8) o += 4;
        if (fl & 16) { if (tfhd.n < o + 4) goto fail; tsz = cats_aac__mp4_u32(tfhd.p + o); }
      }
      while (!cats_aac__mp4_next(tr, &q, &run, &tg)) {
        unsigned rf, n, i;
        size_t o = 8;
        uint64_t pos;
        if (memcmp(tg, "trun", 4) || run.n < 8) continue;
        rf = cats_aac__mp4_u32(run.p) & 0xffffffu;
        n = cats_aac__mp4_u32(run.p + 4);
        if (rf & 1) { if (run.n < o + 4) goto fail; next = base + (uint64_t)(int64_t)(int32_t)cats_aac__mp4_u32(run.p + o); o += 4; have_next = 1; }
        else if (!have_next) { next = base; have_next = 1; }
        if (rf & 4) o += 4;
        pos = next;
        for (i = 0; i < n; i++) {
          unsigned z = tsz;
          if (rf & 0x100) o += 4;
          if (rf & 0x200) { if (run.n < o + 4) goto fail; z = cats_aac__mp4_u32(run.p + o); o += 4; }
          if (rf & 0x400) o += 4;
          if (rf & 0x800) o += 4;
          if (run.n < o) goto fail;
          if (!z || z > 8191) goto fail;
          if (pos > bytes || z > bytes - pos) goto done;            /* truncated file: keep what is there */
          if (cnt == cap) {
            size_t nc = cap ? cap * 2 : 4096;
            uint64_t *o2 = (uint64_t *)realloc(off, nc * sizeof *o2);
            uint32_t *z2;
            if (!o2) goto fail;
            off = o2;
            z2 = (uint32_t *)realloc(sz, nc * sizeof *z2);
            if (!z2) goto fail;
            sz = z2;
            cap = nc;
          }
          off[cnt] = pos;
          sz[cnt] = z;
          cnt++;
          pos += z;
        }
        next = pos;
      }
    }
  }
done:
  if (!cnt) goto fail;
  a = (cats_m4s_audio *)calloc(1, sizeof *a);
  if (!a) goto fail;
  a->file = file;
  a->d = (cats_aac__decoder *)malloc(sizeof *a->d);
  a->buf = NULL;
  if (!a->d || cats_aac__asc_init_ex(a->d, asc.p, asc.n, 1) || !cats_aac__m4s_rate_ok(a->d, media_rate)) goto fail;
  a->ch = a->d->layout.ch;
  a->spa = cats_aac__au_frames(a->d);
  a->rate = a->d->sbr ? 2u * a->d->stats.sample_rate : a->d->stats.sample_rate;
  a->count = (uint32_t)cnt;
  a->off = off;
  a->sz = sz;
  off = NULL;
  sz = NULL;
  if (!a->ch || a->ch > 8) goto fail;
  a->buf = (double *)malloc((size_t)a->spa * a->ch * sizeof(double));
  if (!a->buf) goto fail;
  {
    uint64_t all = (uint64_t)cnt * a->spa, st = 0, len = all, sc = media_rate == a->rate ? 1u : 2u;
    if (cats_aac__mp4_edit(track, movie_rate, media_rate, all / sc, &st, &len)) { st = 0; len = all; }
    else if (sc == 2u) { st *= 2u; len *= 2u; }
    if (st > all) st = all;
    if (len > all - st) len = all - st;
    a->start = st;
    a->length = len;
  }
  if (!a->length) goto fail;
  cats_m4s_audio_seek(a, 0);
  return a;
fail:
  free(off);
  free(sz);
  cats_m4s_audio_close(a);
  return NULL;
}

/* Open a local MP4/M4A (plain or fragmented) for incremental decode; NULL if there is no AAC-LC track. */
static inline cats_m4s_audio *cats_m4s_audio_open(const uint8_t *file, size_t bytes)
{
  cats_m4s_audio *a = cats_m4s__open_plain(file, bytes);
  return a ? a : cats_m4s__open_frag(file, bytes);
}
/* Indexed ADTS LC. Borrow the file image and use the same double-precision
 * synthesis, overlap and PNS seek handling as the MP4 reader. */
static inline cats_m4s_audio *cats_m4s_audio_open_adts(const uint8_t *file, size_t bytes)
{
  if (!file || bytes < 8) return NULL;
  size_t at = 0, count = 0;
  unsigned fi = 0, cfg = 0;
  while (at < bytes) {
    unsigned f, c;
    size_t n;
    if (cats_aac__adts_tags(file, bytes, &at)) return NULL;
    if (at == bytes) break;
    if (cats_aac__adts_header(file + at, bytes - at, &f, &c, &n) || !c ||
        (count && (f != fi || c != cfg)) || count == UINT32_MAX) return NULL;
    fi = f; cfg = c; ++count;
    at += n;
  }
  if (!count || count > SIZE_MAX / 1024u) return NULL;
  cats_m4s_audio *a = (cats_m4s_audio *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->d = (cats_aac__decoder *)calloc(1, sizeof *a->d);
  a->off = (uint64_t *)calloc(count, sizeof *a->off);
  a->sz = (uint32_t *)calloc(count, sizeof *a->sz);
  if (!a->d || !a->off || !a->sz || cats_aac__decoder_init(a->d, fi, cfg)) goto fail;
  a->file = file;
  a->count = (uint32_t)count;
  a->rate = a->d->stats.sample_rate;
  a->ch = a->d->layout.ch;
  a->spa = 1024;
  a->length = count * 1024u;
  a->buf = (double *)malloc(1024u * a->ch * sizeof *a->buf);
  if (!a->buf) goto fail;
  at = 0;
  for (size_t i = 0; i < count; ++i) {
    size_t n;
    if (cats_aac__adts_tags(file, bytes, &at) ||
        cats_aac__adts_header(file + at, bytes - at, &fi, &cfg, &n)) goto fail;
    a->off[i] = at + 7;
    a->sz[i] = (uint32_t)n - 7;
    at += n;
  }
  /* Unsupported extensions must still reach the compatibility decoder. */
  if (cats_aac__read_au(a->d, file + a->off[0], a->sz[0], a->buf) ||
      a->d->layout.ch != a->ch) goto fail;
  a->next_au = 1;
  a->buf_n = a->spa;
  a->rng_known = 1;
  if (a->d->stats.pns_bands) {
    a->rng_after = (uint32_t *)calloc(count, sizeof *a->rng_after);
    if (!a->rng_after) goto fail;
    a->rng_after[0] = a->d->rng;
  }
  return a;
fail:
  cats_m4s_audio_close(a);
  return NULL;
}
/* Streaming AAC from an MPEG-2 transport stream (see cats_ts.h): takes ownership of the demuxed ADTS stream
 * (t->aes is cleared on success). Returns NULL if the TS has no usable ADTS audio. */
static inline cats_m4s_audio *cats_m4s_audio_open_ts(cats_ts *t)
{
  static const unsigned rates[13] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350};
  const uint8_t *e = t ? t->aes : NULL;
  size_t n = t ? t->an : 0, at = 0;
  if (!e || n < 16) return NULL;
  while (at + 7 < n && !(e[at] == 0xff && (e[at + 1] & 0xf6) == 0xf0)) at++;
  if (at + 7 >= n) return NULL;
  unsigned prof = e[at + 2] >> 6, fi = e[at + 2] >> 2 & 15, chc = (e[at + 2] & 1) << 2 | e[at + 3] >> 6;
  if (fi > 12 || !chc || chc > 7) return NULL;
  size_t cap = n / 100 + 16, cnt = 0;
  cats_m4s_audio *a = (cats_m4s_audio *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->d = (cats_aac__decoder *)malloc(sizeof *a->d);
  a->off = (uint64_t *)malloc(cap * sizeof *a->off);
  a->sz = (uint32_t *)malloc(cap * sizeof *a->sz);
  if (!a->d || !a->off || !a->sz) goto fail;
  while (at + 7 <= n) {
    const uint8_t *h = e + at;
    if (!(h[0] == 0xff && (h[1] & 0xf6) == 0xf0) || h[2] >> 6 != prof || (h[2] >> 2 & 15) != fi) { at++; continue; }
    size_t len = (size_t)(h[3] & 3) << 11 | (size_t)h[4] << 3 | h[5] >> 5, hdr = (h[1] & 1) ? 7 : 9;
    if (len <= hdr || at + len > n) { at++; continue; }
    if (cnt == cap) {
      cap *= 2;
      uint64_t *o = (uint64_t *)realloc(a->off, cap * sizeof *o);
      if (!o) goto fail;
      a->off = o;
      uint32_t *z = (uint32_t *)realloc(a->sz, cap * sizeof *z);
      if (!z) goto fail;
      a->sz = z;
    }
    a->off[cnt] = at + hdr;
    a->sz[cnt] = (uint32_t)(len - hdr);
    cnt++;
    at += len;
  }
  if (!cnt) goto fail;
  {
    uint8_t asc[2] = {(uint8_t)(((prof + 1) << 3) | fi >> 1), (uint8_t)((fi << 7) | (chc << 3))};
    if (cats_aac__asc_init(a->d, asc, 2)) goto fail;
  }
  a->ch = a->d->layout.ch;
  a->rate = a->d->stats.sample_rate ? a->d->stats.sample_rate : rates[fi];
  a->spa = 1024u;
  if (!a->ch || a->ch > 8) goto fail;
  a->buf = (double *)malloc((size_t)a->spa * a->ch * sizeof(double));
  if (!a->buf) goto fail;
  a->file = a->own = t->aes;
  t->aes = NULL; t->an = t->acap = 0;
  a->count = (uint32_t)cnt;
  a->start = 0;
  a->length = (uint64_t)cnt * 1024u;
  cats_m4s_audio_seek(a, 0);
  return a;
fail:
  cats_m4s_audio_close(a);
  return NULL;
}
/* Streaming AAC from a Matroska file (A_AAC track, see cats_mkv.h). NULL if there is none. */
static inline cats_m4s_audio *cats_m4s_audio_open_mkv(const cats_mkv *m)
{
  if (!m || m->anum < 0 || m->an < 4 || !m->apriv || m->apriv_n < 2) return NULL;
  cats_m4s_audio *a = (cats_m4s_audio *)calloc(1, sizeof *a);
  if (!a) return NULL;
  size_t cnt = m->an;
  a->file = m->file;
  a->d = (cats_aac__decoder *)malloc(sizeof *a->d);
  a->off = (uint64_t *)malloc(cnt * sizeof *a->off);
  a->sz = (uint32_t *)malloc(cnt * sizeof *a->sz);
  if (!a->d || !a->off || !a->sz) goto fail;
  if (cats_aac__asc_init(a->d, m->apriv, m->apriv_n)) goto fail;
  a->ch = a->d->layout.ch;
  a->rate = a->d->stats.sample_rate;
  a->spa = 1024u;
  if (!a->ch || a->ch > 8 || !a->rate) goto fail;
  a->buf = (double *)malloc((size_t)a->spa * a->ch * sizeof(double));
  if (!a->buf) goto fail;
  for (size_t i = 0; i < cnt; i++) {
    if (!m->ap[i].n || m->ap[i].n > 8191) goto fail;
    a->off[i] = (uint64_t)(m->ap[i].p - m->file);
    a->sz[i] = m->ap[i].n;
  }
  a->count = (uint32_t)cnt;
  a->start = 0;
  a->length = (uint64_t)cnt * 1024u;
  cats_m4s_audio_seek(a, 0);
  return a;
fail:
  cats_m4s_audio_close(a);
  return NULL;
}
/* v1414: ISO/IEC 14496-3 LOAS AudioSyncStream carrying LATM AudioMuxElement.
 * Version 0, one program/layer/subframe, frameLengthType 0, no otherData
 * or config CRC. Native wrapping and LC decoding, no external demux. */
static inline int cats_aac__loas_header(const uint8_t *p, size_t n, size_t *len)
{
  if (n < 3 || p[0] != 0x56 || (p[1] & 0xe0) != 0xe0)return -1;
  *len = ((size_t)(p[1] & 31) << 8) | p[2];
  return !*len || *len > n - 3 ? -1 : 0;
}
static inline int cats_aac__latm_write_config_ex(cats_aac__bw *w, const uint8_t *first, size_t bytes, unsigned fi, unsigned cfg, unsigned he)
{
  cats_aac__put(w, 1, he != 0); /* audioMuxVersion */
  if (he) {
    cats_aac__put(w, 1, 0); /* versionA=0; taraBufferFullness=0 */
    cats_aac__put(w, 2, 0);
    cats_aac__put(w, 8, 0);
  }
  cats_aac__put(w, 1, 1); /* allStreamsSameTimeFraming */
  cats_aac__put(w, 6, 0);
  cats_aac__put(w, 4, 0);
  cats_aac__put(w, 3, 0);
  if (he) {
    unsigned ext = 0;
    while (ext < 13 && cats_aac__rates[ext] != 2u * cats_aac__rates[fi])ext++;
    if (ext == 13 || cfg < 1 || cfg > 2 || (he == 2 && cfg != 1))return -1;
    cats_aac__put(w, 2, 0);
    cats_aac__put(w, 8, 49); /* ASC length in bits */ cats_aac__put(w, 5, 2);
    cats_aac__put(w, 4, fi);
    cats_aac__put(w, 4, cfg);
    cats_aac__put(w, 3, 0);
    cats_aac__put(w, 11, 0x2b7);
    cats_aac__put(w, 5, 5);
    cats_aac__put(w, 1, 1);
    cats_aac__put(w, 4, ext);
    cats_aac__put(w, 11, 0x548);
    cats_aac__put(w, 1, he == 2);
  } else {
    cats_aac__put(w, 5, 2);
    cats_aac__put(w, 4, fi);
    cats_aac__put(w, 4, cfg);
    cats_aac__put(w, 3, 0);
  }
  if (!cfg) {
    unsigned f, c, ch;
    size_t n;
    if (cats_aac__adts_header(first, bytes, &f, &c, &n) || f != fi || c != cfg)return -1;
    cats_aac__br r = {first + 7, (n - 7) * 8u, 0, 0};
    if (cats_aac__get(&r, 3) != 5 || cats_aac__asc_pce(&r, w, fi, &ch))return -1;
  }
  cats_aac__put(w, 3, 0);
  cats_aac__put(w, 8, 255);
  cats_aac__put(w, 1, 0);
  cats_aac__put(w, 1, 0);
  return w->bad ? -1 : 0;
}
static inline int cats_aac__latm_write_config(cats_aac__bw *w, const uint8_t *first, size_t bytes, unsigned fi, unsigned cfg)
{
  return cats_aac__latm_write_config_ex(w, first, bytes, fi, cfg, 0);
}
/* Configuration interval: 0 writes StreamMuxConfig in first AU only;
 * N>0 repeats it every N AUs. The raw AAC payload is preserved exactly. */
static inline int cats_aac__mux_loas_ex(const uint8_t *adts, size_t bytes, unsigned interval, uint8_t **out, size_t *out_bytes, unsigned he)
{
  if (!adts || !bytes || !out || !out_bytes)return -1;
  uint8_t asc[1024];
  size_t asc_n;
  unsigned rate, ch;
  if (he) {
    asc_n = 7;
  } else {
    if (cats_aac_adts_config(adts, bytes, asc, sizeof(asc), &asc_n, &rate, &ch))return -1;
    int valid = cats_aac__validate_adts_lc(adts, bytes, asc, asc_n);
    if (valid)return valid;
  }
  unsigned fi = 0, cfg = 0;
  size_t at = 0, count = 0;
  while (at < bytes) {
    unsigned f, c;
    size_t n;
    if (cats_aac__adts_header(adts + at, bytes - at, &f, &c, &n) || (count && (f != fi || c != cfg)))return -1;
    fi = f;
    cfg = c;
    at += n;
    count++;
  }
  size_t repeats = interval ? (count - 1) / interval + 1 : 1, extra = bytes / 255u;
  if (count > (SIZE_MAX - extra) / 5u)return -1;
  extra += count * 5u;
  if (repeats > (SIZE_MAX - extra) / (asc_n + 16u))return -1;
  extra += repeats * (asc_n + 16u);
  if (bytes > SIZE_MAX - extra)return -1;
  size_t cap = bytes + extra, pos = 0;
  uint8_t *p = (uint8_t*)malloc(cap);
  if (!p)return -2;
  at = 0;
  for (size_t i = 0; i < count; i++) {
    unsigned f, c;
    size_t n;
    uint8_t scratch[8191];
    if (cats_aac__adts_header(adts + at, bytes - at, &f, &c, &n)) {
      free(p);
      return -1;
    }
    cats_aac__bw w = {scratch, sizeof(scratch), 0, 0};
    unsigned config = !i || (interval && i % interval == 0);
    cats_aac__put(&w, 1, !config);
    if (config && cats_aac__latm_write_config_ex(&w, adts, bytes, fi, cfg, he)) {
      free(p);
      return -1;
    }
    size_t left = n - 7;
    while (left >= 255) {
      cats_aac__put(&w, 8, 255);
      left -= 255;
    }
    cats_aac__put(&w, 8, (unsigned)left);
    for (size_t j = 7; j < n; j++)cats_aac__put(&w, 8, adts[at + j]);
    if (w.bits % 8)cats_aac__put(&w, 8u-(unsigned)(w.bits % 8), 0);
    size_t z = w.bits / 8;
    if (w.bad || z > 8191 || z + 3u > cap - pos) {
      free(p);
      return -1;
    }
    p[pos] = 0x56;
    p[pos + 1] = (uint8_t)(0xe0u | (z >> 8));
    p[pos + 2] = (uint8_t)z;
    memcpy(p + pos + 3, scratch, z);
    pos += z + 3;
    at += n;
  }
  *out = p;
  *out_bytes = pos;
  return 0;
}
static inline int cats_aac_mux_loas(const uint8_t *adts, size_t bytes, unsigned interval, uint8_t **out, size_t *out_bytes)
{
  return cats_aac__mux_loas_ex(adts, bytes, interval, out, out_bytes, 0);
}
static inline int cats_aac_encode_loas(const int16_t *pcm, size_t samples, const cats_aac_config *c, unsigned mode, unsigned interval, uint8_t **out, size_t *bytes, cats_aac_stats *stats, cats_aac_tns_stats *tns)
{
  if (!out || !bytes || mode > 1)return -1;
  uint8_t *adts = NULL;
  size_t n = 0;
  cats_aac_stats st;
  cats_aac_tns_stats ts;
  memset(&ts, 0, sizeof(ts));
  int rc = mode ? cats_aac_encode_adts_tns(pcm, samples, c, &adts, &n, &st, NULL, &ts) : cats_aac_encode_adts_bandwise(pcm, samples, c, &adts, &n, &st, NULL, NULL);
  if (rc)return rc;
  rc = cats_aac_mux_loas(adts, n, interval, out, bytes);
  free(adts);
  if (!rc) {
    if (stats) * stats = st;
    if (tns) * tns = ts;
  }
  return rc;
}
static inline int cats_aac__latm_read_config(cats_aac__br *b, cats_aac__decoder *d)
{
  if (cats_aac__get(b, 1) || !cats_aac__get(b, 1) || cats_aac__get(b, 6) || cats_aac__get(b, 4) || cats_aac__get(b, 3) || cats_aac__asc_read_ga(d, b) || cats_aac__get(b, 3))return -1;
  cats_aac__get(b, 8);
  if (cats_aac__get(b, 1) || cats_aac__get(b, 1) || b->bad)return -1;
  return 0;
}
static inline int cats_aac__same_layout(const cats_aac__decoder *a, const cats_aac__decoder *b)
{
  if (a->fi != b->fi || a->stats.channel_configuration != b->stats.channel_configuration || a->layout.ch != b->layout.ch || a->layout.mask != b->layout.mask || a->layout.n != b->layout.n)return 0;
  for (unsigned i = 0; i < a->layout.n; i++) {
    unsigned j = 0;
    while (j < b->layout.n && memcmp(a->layout.e + i, b->layout.e + j, sizeof(cats_aac__element)))j++;
    if (j == b->layout.n)return 0;
  }
  return 1;
}
/* Returns decoded raw PCM including priming and padding (LOAS carries no
 * edit list). Repeated identical StreamMuxConfig preserves overlap state. */
static inline int cats_aac_decode_loas(const uint8_t *p, size_t bytes, size_t max_pcm_bytes, float **out, size_t *samples, cats_aac_decode_info *info)
{
  if (!p || !bytes || !max_pcm_bytes || !out || !samples)return -1;
  size_t at = 0, count = 0;
  while (at < bytes) {
    size_t n;
    if (cats_aac__loas_header(p + at, bytes - at, &n))return -1;
    at += n + 3;
    count++;
    if (count > max_pcm_bytes / (1024u * sizeof(float)))return -3;
  }
  cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d)),*tmp = (cats_aac__decoder*)malloc(sizeof(*tmp));
  if (!d || !tmp) {
    free(d);
    free(tmp);
    return -2;
  }
  float *pcm = NULL;
  int rc = -1;
  unsigned ch = 0;
  size_t k = 0;
  at = 0;
  while (at < bytes) {
    size_t n;
    if (cats_aac__loas_header(p + at, bytes - at, &n))goto done;
    cats_aac__br b = {p + at + 3, n * 8u, 0, 0};
    unsigned same = cats_aac__get(&b, 1);
    if (!same) {
      if (cats_aac__latm_read_config(&b, tmp))goto done;
      if (!k) {
        *d = *tmp;
        ch = d->layout.ch;
        if (count > max_pcm_bytes / (1024u * ch * sizeof(float))) {
          rc = -3;
          goto done;
        }
        pcm = (float*)malloc(count * 1024u * ch * sizeof(float));
        if (!pcm) {
          rc = -2;
          goto done;
        }
      } else if (!cats_aac__same_layout(d, tmp))goto done;
    } else if (!k)goto done;
    unsigned z = 0, v;
    do {
      v = cats_aac__get(&b, 8);
      z += v;
      if (b.bad || z > 8191)goto done;
    } while (v == 255);
    if (!z || z > (b.bits - b.pos) / 8u)goto done;
    uint8_t raw[8191];
    for (unsigned j = 0; j < z; j++)raw[j] = (uint8_t)cats_aac__get(&b, 8);
    if (b.bits - b.pos > 7)goto done;
    while (b.pos < b.bits)if (cats_aac__get(&b, 1))goto done;
    if (b.bad || cats_aac__read_au_f32(d, raw, z, pcm + k * 1024u * ch))goto done;
    d->stats.access_units++;
    k++;
    at += n + 3;
  }
  if (k != count || !pcm)goto done;
  if (info) * info = d->stats;
  *out = pcm;
  *samples = count * 1024u * ch;
  pcm = NULL;
  rc = 0;
done: free(pcm);
  free(tmp);
  free(d);
  return rc;
}

/* v1426: HE-AAC v1, AAC-LC + implicit SBR (ISO/IEC 14496-3, 4.6.18).
 * Original MPL-2.0 encoder. Fixed linear master table, one/two FIXFIX envelopes,
 * independent stereo, actual input-dependent envelope/noise/harmonic data.
 * Frequency-domain analysis is an approximation to the reference QMF analysis;
 * this is not a full psychoacoustic HE-AAC encoder. No runtime codec dependency. */
typedef struct cats_aac_he_options {
  unsigned high_resolution; /* 0 low, 1 high; 2 adaptive */
  unsigned header_interval; /* 0 means every AU; otherwise 1..256 */
  unsigned harmonic; /* 0 off; 1 input-adaptive sinusoids */
  unsigned temporal; /* 0 adaptive, 1 one envelope, 2 two envelopes */
} cats_aac_he_options;
typedef struct cats_aac_he_stats {
  size_t access_units, bytes, sbr_bytes, high_resolution_units, two_envelope_units, harmonic_bands;
  unsigned sample_rate, core_rate, channels, crossover_hz, upper_hz;
  size_t priming_samples, end_padding; /* at output rate, includes SBR delay */
  unsigned envelope_min, envelope_max;
} cats_aac_he_stats;
typedef struct cats_aac__he_layout {
  unsigned fi, ext_fi, start, k0, n_hi;
} cats_aac__he_layout;
static inline int cats_aac__he_layout_init(unsigned rate, cats_aac__he_layout *l)
{
  switch (rate) {
  case 16000:
    l->start = 4;
    l->k0 = 20;
    break;
  case 22050:
    l->start = 8;
    l->k0 = 20;
    break;
  case 24000:
    l->start = 8;
    l->k0 = 20;
    break;
  case 32000:
    l->start = 8;
    l->k0 = 20;
    break;
  case 44100:
    l->start = 14;
    l->k0 = 28;
    break;
  case 48000:
    l->start = 13;
    l->k0 = 24;
    break;
  default:
    return -1;
  }
  l->fi = 0;
  l->ext_fi = 0;
  while (l->fi < 13 && cats_aac__rates[l->fi] != rate / 2)l->fi++;
  while (l->ext_fi < 13 && cats_aac__rates[l->ext_fi] != rate)l->ext_fi++;
  l->n_hi = l->k0 / 2;
  return l->fi >= 13 || l->ext_fi >= 13 ? -1 : 0;
}
/* Normative frequency differential envelope codewords, 1.5 dB, delta -60..60.
 * Normative values of ISO/IEC 14496-3 (SBR). No decoder code imported. */
static const uint32_t cats_aac__he_fc[121] = {
  0x7ffe7, 0x7ffe8, 0xfffd2, 0xfffd3, 0xfffd4, 0xfffd5, 0xfffd6, 0xfffd7,
  0xfffd8, 0x7ffda, 0xfffd9, 0xfffda, 0xfffdb, 0xfffdc, 0x7ffdb, 0xfffdd,
  0x7ffdc, 0x7ffdd, 0xfffde, 0x3ffe4, 0xfffdf, 0xfffe0, 0xfffe1, 0x7ffde,
  0xfffe2, 0xfffe3, 0xfffe4, 0x7ffdf, 0xfffe5, 0x7ffe0, 0x3ffe8, 0x7ffe1,
  0x3ffe0, 0x3ffe9, 0x1ffef, 0x3ffe5, 0x1ffec, 0x1ffed, 0x1ffee, 0x0fff4,
  0x0fff3, 0x0fff0, 0x07ff7, 0x07ff6, 0x03ffa, 0x01ffa, 0x01ff9, 0x00ffa,
  0x00ff8, 0x007f9, 0x003fb, 0x001fc, 0x001fa, 0x000fb, 0x0007c, 0x0003c,
  0x0001c, 0x0000c, 0x00005, 0x00001, 0x00000, 0x00004, 0x0000d, 0x0001d,
  0x0003d, 0x000fa, 0x000fc, 0x001fb, 0x003fa, 0x007f8, 0x007fa, 0x007fb,
  0x00ff9, 0x00ffb, 0x01ff8, 0x01ffb, 0x03ff8, 0x03ff9, 0x0fff1, 0x0fff2,
  0x1ffea, 0x1ffeb, 0x3ffe1, 0x3ffe2, 0x3ffea, 0x3ffe3, 0x3ffe6, 0x3ffe7,
  0x3ffeb, 0xfffe6, 0x7ffe2, 0xfffe7, 0xfffe8, 0xfffe9, 0xfffea, 0xfffeb,
  0xfffec, 0x7ffe3, 0xfffed, 0xfffee, 0xfffef, 0xffff0, 0x7ffe4, 0xffff1,
  0x3ffec, 0xffff2, 0xffff3, 0x7ffe5, 0x7ffe6, 0xffff4, 0xffff5, 0xffff6,
  0xffff7, 0xffff8, 0xffff9, 0xffffa, 0xffffb, 0xffffc, 0xffffd, 0xffffe, 0xfffff
};
static inline void cats_aac__he_delta(cats_aac__bw *w, int d)
{
  if (d < -60 || d > 60) {
    w->bad = 1;
    return;
  }
  unsigned v = cats_aac__he_fc[d + 60], n = 2;
  while (v >> n)n++;
  cats_aac__put(w, n, v);
}
static inline double cats_aac__he_input_v1692(const void *p, unsigned high, size_t frames, unsigned ch, unsigned c, int64_t t)
{
  return t >= 0 && (uint64_t)t < frames ? (high ? ((const double*)p)[(size_t)t * ch + c] : ((const int16_t*)p)[(size_t)t * ch + c]) : 0;
}
/* Symmetric 95-tap Blackman-windowed low-pass, decimation by two. The
 * crossover is below the core Nyquist so no spectral alias is intentional. */
static inline void cats_aac__he_downsample_v1692(const void *p, unsigned high, size_t frames, unsigned ch, const cats_aac__he_layout *l, void *out, size_t n)
{
  const double pi = 3.14159265358979323846, fc = l->k0 / 128.0;
  double h[95], sum = 0;
  for (int j = -47; j <= 47; j++) {
    double a = 0.42 + 0.5 * cos(pi * j / 47.0) +0.08 * cos(2 * pi * j / 47.0);
    h[j + 47] = a * (j ? sin(2 * pi * fc * j) / (pi * j) : 2 * fc);
    sum += h[j + 47];
  }
  for (size_t i = 0; i < n; i++)for (unsigned c = 0; c < ch; c++) {
      double v = 0;
      for (int j = -47; j <= 47; j++)v += h[j + 47] * cats_aac__he_input_v1692(p, high, frames, ch, c, (int64_t)(2 * i) + j);
      v /= sum;
      if (v > (high ? 32768.0 : 32767.0))v = high ? 32768.0 : 32767.0;
      if (v < -32768)v = -32768;
      if (high)((double *)out)[i * ch + c] = v;
      else ((int16_t*)out)[i * ch + c] = (int16_t)lround(v);
    }
}
static inline void cats_aac__he_downsample(const int16_t *p, size_t frames, unsigned ch, const cats_aac__he_layout *l, int16_t *out, size_t n)
{
  cats_aac__he_downsample_v1692(p, 0, frames, ch, l, out, n);
}
/* Independent short-time spectral estimator: 256 point Hann-window FFT,
 * 16 half-overlapped windows per 2048 output samples, two FFT bins/QMF band. */
static inline void cats_aac__he_fft(double re[256], double im[256])
{
  for (unsigned i = 1, j = 0; i < 256; i++) {
    unsigned bit = 128;
    for (; j & bit; bit >>= 1)j ^= bit;
    j ^= bit;
    if (i < j) {
      double v = re[i];
      re[i] = re[j];
      re[j] = v;
    }
  }
  for (unsigned len = 2; len <= 256; len *= 2) {
    double a = -6.28318530717958647692 / len, dr = cos(a), di = sin(a);
    for (unsigned i = 0; i < 256; i += len) {
      double wr = 1, wi = 0;
      for (unsigned j = 0; j < len / 2; j++) {
        unsigned u = i + j, v = u + len / 2;
        double r = wr * re[v] - wi * im[v], q = wi * re[v] + wr * im[v];
        re[v] = re[u] - r;
        im[v] = im[u] - q;
        re[u] += r;
        im[u] += q;
        double x = wr * dr - wi * di;
        wi = wi * dr + wr * di;
        wr = x;
      }
    }
  }
}
typedef struct cats_aac__he_analysis {
  double e[64], peak[64];
  unsigned q[2][16], noise, harm[16];
} cats_aac__he_analysis;
static inline void cats_aac__he_analyze_v1692(const void *p, unsigned high, size_t frames, unsigned ch, unsigned c, size_t au, unsigned first, unsigned slots, const cats_aac__he_layout *l, cats_aac__he_analysis *s)
{
  memset(s, 0, sizeof(*s));
  double win[256];
  for (unsigned j = 0; j < 256; j++)win[j] = 0.5 - 0.5 * cos(6.28318530717958647692 * (j + 0.5) / 256.0);
  int64_t base = (int64_t)(au * 2048u) -2048 - 384;
  double total[129] = {0};
  for (unsigned t = first; t < first + slots; t++) {
    double re[256], im[256] = {0};
    for (unsigned j = 0; j < 256; j++)re[j] = win[j] * cats_aac__he_input_v1692(p, high, frames, ch, c, base + (int64_t)(128 * t + j) -64);
    cats_aac__he_fft(re, im);
    for (unsigned k = 0; k <= 128; k++)total[k] += re[k] * re[k] + im[k] * im[k];
  }
  /* One-sided mean-square spectrum, then conversion to SBR envelope scale.
   * A 64-channel analysis bank has a power gain proportional to 64^2.
   * FFT scale is measured against the independent decoder in the tests. */
  for (unsigned k = 0; k < 64; k++) {
    double a = total[2 * k] * 0.5, b = total[2 * k + 1], d = total[2 * k + 2] * 0.5;
    s->e[k] = (a + b + d) * (2.0 / (slots * 256.0 * 96.0));
    s->peak[k] = fmax(a, fmax(b, d)) * (2.0 / (slots * 256.0 * 96.0));
  }
  for (unsigned res = 0; res < 2; res++) {
    unsigned width = res ? 2 : 4, nb = l->k0 / width;
    for (unsigned i = 0; i < nb; i++) {
      double e = 0;
      for (unsigned k = 0; k < width; k++)e += s->e[l->k0 + i * width + k];
      e /= width;
      double q = 2.0 * log2(fmax(e * 4096.0, 64.0) / 64.0);
      if (q > 110)q = 110;
      s->q[res][i] = (unsigned)lround(q);
    }
  }
  double arithmetic = 0, geometric = 0;
  for (unsigned k = l->k0; k < 2 * l->k0; k++) {
    arithmetic += s->e[k] + 1.0;
    geometric += log(s->e[k] + 1.0);
  }
  double flat = exp(geometric / l->k0) / (arithmetic / l->k0);
  s->noise = (unsigned)lround(15.0 - 9.0 * fmin(1.0, flat));
  for (unsigned i = 0; i < l->n_hi; i++) {
    unsigned k = l->k0 + 2 * i;
    double e = s->e[k] + s->e[k + 1], a = s->peak[k], b = s->peak[k + 1], neighbors = (k > l->k0 ? s->e[k - 1] : 0) + (k + 2 < 2 * l->k0 ? s->e[k + 2] : 0);
    s->harm[i] = e > 10000 && fmax(a, b) > 0.47 * e && e > 4.0 * (neighbors + 1.0);
  }
}
static inline void cats_aac__he_analyze(const int16_t *p, size_t frames, unsigned ch, unsigned c, size_t au, unsigned first, unsigned slots, const cats_aac__he_layout *l, cats_aac__he_analysis *a)
{
  cats_aac__he_analyze_v1692(p, 0, frames, ch, c, au, first, slots, l, a);
}
/* Frequency-only envelope coding, limit each delta to the normative book.
 * Both forward/backward clipping preserve the brightest/narrowest peak only
 * to the degree permitted by the differential syntax. */
static inline void cats_aac__he_quant_v1777(const cats_aac__he_analysis *s, unsigned res, unsigned n, unsigned q[16])
{
  for (unsigned i = 0; i < n; i++)q[i] = s->q[res][i];
  for (unsigned i = 1; i < n; i++)if (q[i] > q[i - 1] + 60)q[i] = q[i - 1] + 60;
  for (unsigned i = n - 1; i; i--)if (q[i - 1] > q[i] + 60)q[i - 1] = q[i] + 60;
}
static inline void cats_aac__he_env(cats_aac__bw*w, const cats_aac__he_analysis *s, unsigned res, unsigned n, cats_aac_he_stats *st)
{
  unsigned q[16];
  cats_aac__he_quant_v1777(s, res, n, q);
  cats_aac__put(w, 7, q[0]);
  for (unsigned i = 1; i < n; i++)cats_aac__he_delta(w, (int)q[i] - (int)q[i - 1]);
  if (st)for (unsigned i = 0; i < n; i++) {
      if (q[i] < st->envelope_min)st->envelope_min = q[i];
      if (q[i] > st->envelope_max)st->envelope_max = q[i];
    }
}
/* Normative uncoupled SBR time differential books (1.5 dB envelope,
 * 3 dB noise). Normative values of ISO/IEC 14496-3 (SBR). No codec code imported. */
static const uint32_t cats_aac__he_tc_v1777[121] = {
  0x3ffd6, 0x3ffd7, 0x3ffd8, 0x3ffd9, 0x3ffda, 0x3ffdb, 0x7ffb8, 0x7ffb9,
  0x7ffba, 0x7ffbb, 0x7ffbc, 0x7ffbd, 0x7ffbe, 0x7ffbf, 0x7ffc0, 0x7ffc1,
  0x7ffc2, 0x7ffc3, 0x7ffc4, 0x7ffc5, 0x7ffc6, 0x7ffc7, 0x7ffc8, 0x7ffc9,
  0x7ffca, 0x7ffcb, 0x7ffcc, 0x7ffcd, 0x7ffce, 0x7ffcf, 0x7ffd0, 0x7ffd1,
  0x7ffd2, 0x7ffd3, 0x1ffe6, 0x3ffd4, 0x0fff0, 0x1ffe9, 0x3ffd5, 0x1ffe7,
  0x0fff1, 0x0ffec, 0x0ffed, 0x0ffee, 0x07ff4, 0x03ff9, 0x03ff7, 0x01ffa,
  0x01ff9, 0x00ffb, 0x007fc, 0x003fc, 0x001fd, 0x000fd, 0x0007d, 0x0003d,
  0x0001d, 0x0000d, 0x00005, 0x00001, 0x00000, 0x00004, 0x0000c, 0x0001c,
  0x0003c, 0x0007c, 0x000fc, 0x001fc, 0x003fd, 0x00ffa, 0x01ff8, 0x03ff6,
  0x03ff8, 0x07ff5, 0x0ffef, 0x1ffe8, 0x0fff2, 0x7ffd4, 0x7ffd5, 0x7ffd6,
  0x7ffd7, 0x7ffd8, 0x7ffd9, 0x7ffda, 0x7ffdb, 0x7ffdc, 0x7ffdd, 0x7ffde,
  0x7ffdf, 0x7ffe0, 0x7ffe1, 0x7ffe2, 0x7ffe3, 0x7ffe4, 0x7ffe5, 0x7ffe6,
  0x7ffe7, 0x7ffe8, 0x7ffe9, 0x7ffea, 0x7ffeb, 0x7ffec, 0x7ffed, 0x7ffee,
  0x7ffef, 0x7fff0, 0x7fff1, 0x7fff2, 0x7fff3, 0x7fff4, 0x7fff5, 0x7fff6,
  0x7fff7, 0x7fff8, 0x7fff9, 0x7fffa, 0x7fffb, 0x7fffc, 0x7fffd, 0x7fffe, 0x7ffff
};
static const uint16_t cats_aac__he_nt_v1777[63] = {
  0x1fce, 0x1fcf, 0x1fd0, 0x1fd1, 0x1fd2, 0x1fd3, 0x1fd4, 0x1fd5,
  0x1fd6, 0x1fd7, 0x1fd8, 0x1fd9, 0x1fda, 0x1fdb, 0x1fdc, 0x1fdd,
  0x1fde, 0x1fdf, 0x1fe0, 0x1fe1, 0x1fe2, 0x1fe3, 0x1fe4, 0x1fe5,
  0x1fe6, 0x1fe7, 0x07f2, 0x00fd, 0x003e, 0x000e, 0x0006, 0x0000,
  0x0002, 0x001e, 0x00fc, 0x03f8, 0x1fcc, 0x1fe8, 0x1fe9, 0x1fea,
  0x1feb, 0x1fec, 0x1fcd, 0x1fed, 0x1fee, 0x1fef, 0x1ff0, 0x1ff1,
  0x1ff2, 0x1ff3, 0x1ff4, 0x1ff5, 0x1ff6, 0x1ff7, 0x1ff8, 0x1ff9,
  0x1ffa, 0x1ffb, 0x1ffc, 0x1ffd, 0x1ffe, 0x3ffe, 0x3fff
};
static inline unsigned cats_aac__he_code_bits_v1777(uint32_t v, unsigned minimum)
{
  while (v >> minimum)minimum++;
  return minimum;
}
typedef struct cats_aac_he_sbr_history_v1777 {
  unsigned valid, res, channels, bands;
  unsigned q[2][16], noise[2];
} cats_aac_he_sbr_history_v1777;
typedef struct cats_aac_he_sbr_report_v1777 {
  unsigned policy, baseline_bytes, selected_bytes, core_budget_bytes;
  unsigned envelope_time_vectors, noise_time_vectors, envelope_bits_saved, noise_bits_saved;
  unsigned used_core_budget_bytes, core_compared, core_extra_selected, core_rescue, core_fallback;
  double core_baseline_sse, core_selected_sse;
} cats_aac_he_sbr_report_v1777;
/* v1427: native HE-AAC v2 (SBR + Parametric Stereo), coarse IID/ICC.
 * Standard frequency/time Huffman syntax, 10/20 parameter bands, 1/2
 * FIXFIX envelopes. FFT estimates the hybrid bank; this is not a reference
 * psychoacoustic encoder. Numerical codebooks are normative (ISO/IEC 14496-3). */
typedef struct cats_aac_ps_options {
  unsigned bands; /* 10 or 20 */
  unsigned envelopes; /* 1 or 2 */
  unsigned time_differential; /* 0 frequency only; 1 select actual smaller code */
  unsigned header_interval; /* 0 every AU; 1..256 repeat interval */
  unsigned phase; /* 0 baseline IID/ICC; 1 IPD/OPD extension */
} cats_aac_ps_options;
typedef struct cats_aac_ps_stats {
  cats_aac_he_stats he; /* output channels=2, core_rate=half rate */
  size_t ps_bytes, ps_header_units, frequency_vectors, time_vectors, nonzero_iid, nonzero_icc;
  size_t downmix_clipped_samples, downmix_phase_fallback_bins;
  size_t phase_bytes, nonzero_ipd, nonzero_opd;
  unsigned bands, envelopes, phase;
} cats_aac_ps_stats;
typedef struct cats_aac__ps_vector {
  int iid[20], icc[20], ipd[11], opd[11];
} cats_aac__ps_vector;
/* Codeword/length assignments for the four coarse PS differential books.
 * Normative numeric wire tables of ISO/IEC 14496-3 (PS). */
static const uint32_t cats_aac__ps_iid_code[2][29] = {
  {0x1fffb, 0x1fffc, 0x1fffd, 0x1fffa, 0xfffc, 0x7ffc, 0x1ffd, 0x3fe, 0x1fe, 0x7e, 0x3c, 0x1d, 0xd, 5, 0, 4, 0xc, 0x1c, 0x3d, 0x3e, 0xfe, 0x7fe, 0x1ffc, 0x3ffc, 0x3ffd, 0x7ffd, 0x1fffe, 0x3fffe, 0x3ffff},
  {0x7fff9, 0x7fffa, 0x7fffb, 0xffff8, 0xffff9, 0xffffa, 0x1fffd, 0x7ffe, 0xffe, 0x3fe, 0xfe, 0x3e, 0xe, 2, 0, 6, 0x1e, 0x7e, 0x1fe, 0x7fe, 0x1ffe, 0x3ffe, 0x1fffc, 0x7fff8, 0xffffb, 0xffffc, 0xffffd, 0xffffe, 0xfffff}
};
static const uint8_t cats_aac__ps_iid_len[2][29] = {
  {17, 17, 17, 17, 16, 15, 13, 10, 9, 7, 6, 5, 4, 3, 1, 3, 4, 5, 6, 6, 8, 11, 13, 14, 14, 15, 17, 18, 18},
  {19, 19, 19, 20, 20, 20, 17, 15, 12, 10, 8, 6, 4, 2, 1, 3, 5, 7, 9, 11, 13, 14, 17, 19, 20, 20, 20, 20, 20}
};
static const uint16_t cats_aac__ps_icc_code[2][15] = {
  {0x3fff, 0x3ffe, 0xffe, 0x3fe, 0x7e, 0x1e, 6, 0, 2, 0xe, 0x3e, 0xfe, 0x1fe, 0x7fe, 0x1ffe},
  {0x3ffe, 0x1ffe, 0x7fe, 0x1fe, 0x7e, 0x1e, 6, 0, 2, 0xe, 0x3e, 0xfe, 0x3fe, 0xffe, 0x3fff}
};
static const uint8_t cats_aac__ps_icc_len[2][15] = {
  {14, 14, 12, 10, 7, 5, 3, 1, 2, 4, 6, 8, 9, 11, 13},
  {14, 13, 11, 9, 7, 5, 3, 1, 2, 4, 6, 8, 10, 12, 14}
};
static inline int cats_aac__ps_valid(const cats_aac_ps_options *o)
{
  return o && (o->bands == 10 || o->bands == 20) && (o->envelopes == 1 || o->envelopes == 2) && o->time_differential <= 1 && o->header_interval <= 256 && o->phase <= 1;
}
static inline void cats_aac__ps_fft(double re[1024], double im[1024], unsigned inv)
{
  for (unsigned i = 1, j = 0; i < 1024; i++) {
    unsigned bit = 512;
    for (; j & bit; bit >>= 1)j ^= bit;
    j ^= bit;
    if (i < j) {
      double x = re[i];
      re[i] = re[j];
      re[j] = x;
      x = im[i];
      im[i] = im[j];
      im[j] = x;
    }
  }
  for (unsigned n = 2; n <= 1024; n *= 2) {
    double a = (inv ? 6.28318530717958647692 : -6.28318530717958647692) / n, dr = cos(a), di = sin(a);
    for (unsigned i = 0; i < 1024; i += n) {
      double wr = 1, wi = 0;
      for (unsigned j = 0; j < n / 2; j++) {
        unsigned u = i + j, v = u + n / 2;
        double r = wr * re[v] - wi * im[v], q = wi * re[v] + wr * im[v];
        re[v] = re[u] - r;
        im[v] = im[u] - q;
        re[u] += r;
        im[u] += q;
        double x = wr * dr - wi * di;
        wi = wi * dr + wr * di;
        wr = x;
      }
    }
  }
  if (inv)for (unsigned i = 0; i < 1024; i++) {
      re[i] /= 1024;
      im[i] /= 1024;
    }
}
static inline void cats_aac__ps_spectra_v1692(const void *pcm, unsigned high, size_t frames, int64_t base, const double win[1024], double re[2][1024], double im[2][1024])
{
  for (unsigned c = 0; c < 2; c++) {
    for (unsigned j = 0; j < 1024; j++) {
      re[c][j] = win[j] * cats_aac__he_input_v1692(pcm, high, frames, 2, c, base + j);
      im[c][j] = 0;
    }
    cats_aac__ps_fft(re[c], im[c], 0);
  }
}
/* Power-preserving complex downmix, not (L+R)/2. Near cancellation use the
 * dominant input phase. 50% sine-window overlap-add gives exact dual-mono
 * reconstruction before quantization, with no extra nominal group delay. */
static inline int cats_aac__ps_downmix_v1692(const void *pcm, unsigned high, size_t frames, void *mono, cats_aac_ps_stats *st)
{
  if (frames > SIZE_MAX / sizeof(double) || frames > (size_t)(INT64_MAX - 2048))return -1;
  double *acc = (double*)calloc(frames, sizeof(double));
  if (!acc)return -2;
  double win[1024], re[2][1024], im[2][1024];
  for (unsigned j = 0; j < 1024; j++)win[j] = sin(3.14159265358979323846 * (j + 0.5) / 1024);
  for (int64_t t = -512; t < (int64_t)frames; t += 512) {
    cats_aac__ps_spectra_v1692(pcm, high, frames, t, win, re, im);
    for (unsigned k = 0; k <= 512; k++) {
      double l = re[0][k] * re[0][k] + im[0][k] * im[0][k], r = re[1][k] * re[1][k] + im[1][k] * im[1][k];
      double x = (re[0][k] + re[1][k]) * 0.5, y = (im[0][k] + im[1][k]) * 0.5, m = x * x + y * y, p = (l + r) * 0.5;
      if (m < 0.125 * p) {
        unsigned c = r > l * 1.000000001;
        x = re[c][k];
        y = im[c][k];
        m = x * x + y * y;
        st->downmix_phase_fallback_bins++;
      }
      double g = m > 1e-16 ? sqrt(p / m) : 0;
      re[0][k] = x * g;
      im[0][k] = (k == 0 || k == 512) ? 0 : y * g;
      if (k && k < 512) {
        re[0][1024 - k] = re[0][k];
        im[0][1024 - k] = -im[0][k];
      }
    }
    cats_aac__ps_fft(re[0], im[0], 1);
    for (unsigned j = 0; j < 1024; j++) {
      int64_t a = t + j;
      if (a >= 0 && (uint64_t)a < frames)acc[a] += re[0][j] * win[j];
    }
  }
  for (size_t i = 0; i < frames; i++) {
    double v = acc[i];
    if (v > (high ? 32768.0 : 32767.0)) {
      v = high ? 32768.0 : 32767.0;
      st->downmix_clipped_samples++;
    }
    if (v < -32768) {
      v = -32768;
      st->downmix_clipped_samples++;
    }
    if (high)((double *)mono)[i] = v;
    else ((int16_t*)mono)[i] = (int16_t)lround(v);
  }
  free(acc);
  return 0;
}
static inline int cats_aac__ps_downmix(const int16_t *pcm, size_t frames, int16_t *mono, cats_aac_ps_stats *st)
{
  return cats_aac__ps_downmix_v1692(pcm, 0, frames, mono, st);
}
/* Approximate monotonic 20-band hybrid-bank boundaries in 1024-FFT bins.
 * Low QMF bands use sub-band boundaries, high bands follow grouped QMF.
 * 10-band mode merges adjacent parameter bands. */
static inline void cats_aac__ps_analyze_v1692(const void *pcm, const void *mono, unsigned high, size_t frames, size_t au, unsigned env, unsigned envs, unsigned bands, unsigned phase, cats_aac__ps_vector *v)
{
  static const unsigned edges[21] = {0, 2, 4, 6, 8, 12, 16, 20, 24, 32, 40, 48, 56, 64, 72, 88, 112, 144, 184, 280, 513};
  static const double db[15] = {-25, -18, -14, -10, -7, -4, -2, 0, 2, 4, 7, 10, 14, 18, 25};
  static const double rho[8] = {1, 0.937, 0.84118, 0.60092, 0.36764, 0, -0.589, -1};
  double win[1024], re[2][1024], im[2][1024], mr[1024], mi[1024], l[20] = {0}, r[20] = {0}, cross[20] = {0}, imag[20] = {0}, omr[20] = {0}, omi[20] = {0}, mp[20] = {0}, total = 0;
  unsigned hop = 20 / bands, phase_bands = bands == 10 ? 5 : 11;
  for (unsigned j = 0; j < 1024; j++)win[j] = sin(3.14159265358979323846 * (j + 0.5) / 1024);
  int64_t base = (int64_t)(au * 2048u) -2048 - 384 + (int64_t)env * 2048 / envs;
  for (unsigned t = 0; t < 4 / envs; t++) {
    int64_t pos = base + (int64_t)t * 512 - 256;
    cats_aac__ps_spectra_v1692(pcm, high, frames, pos, win, re, im);
    if (phase) {
      for (unsigned j = 0; j < 1024; j++) {
        mr[j] = win[j] * cats_aac__he_input_v1692(mono, high, frames, 1, 0, pos + j);
        mi[j] = 0;
      }
      cats_aac__ps_fft(mr, mi, 0);
    }
    for (unsigned b = 0; b < bands; b++)for (unsigned k = edges[b * hop]; k < edges[(b + 1) * hop]; k++) {
        l[b] += re[0][k] * re[0][k] + im[0][k] * im[0][k];
        r[b] += re[1][k] * re[1][k] + im[1][k] * im[1][k];
        cross[b] += re[0][k] * re[1][k] + im[0][k] * im[1][k];
        if (phase && b < phase_bands) {
          imag[b] += im[0][k] * re[1][k] - re[0][k] * im[1][k];
          omr[b] += re[0][k] * mr[k] + im[0][k] * mi[k];
          omi[b] += im[0][k] * mr[k] - re[0][k] * mi[k];
          mp[b] += mr[k] * mr[k] + mi[k] * mi[k];
        }
      }
  }
  for (unsigned b = 0; b < bands; b++)total += l[b] + r[b];
  memset(v, 0, sizeof(*v));
  for (unsigned b = 0; b < bands; b++) {
    if (l[b] + r[b] < fmax(1.0, total * 1e-7))continue;
    double z = 10 * log10((l[b] + 1) / (r[b] + 1)), coh = cross[b] / sqrt((l[b] + 1) * (r[b] + 1));
    unsigned i = 0, j = 0;
    for (unsigned k = 1; k < 15; k++)if (fabs(z - db[k]) < fabs(z - db[i]))i = k;
    /* If either channel is essentially absent, coherence is undefined; use
     * the coherent intensity case instead of artificial decorrelated leakage. */
    if (fmin(l[b], r[b]) < 1e-5 * fmax(l[b], r[b]))coh = 1;
    else if (phase && b < phase_bands) {
      double mag = hypot(cross[b], imag[b]) / sqrt((l[b] + 1) * (r[b] + 1));
      if (mag >= 0.5 && hypot(omr[b], omi[b]) >= 0.35 * sqrt((l[b] + 1) * (mp[b] + 1))) {
        v->ipd[b] = (int)(lround(atan2(imag[b], cross[b]) * 1.2732395447351626862) +8) % 8;
        v->opd[b] = (int)(lround(atan2(omi[b], omr[b]) * 1.2732395447351626862) +8) % 8;
        coh = mag;
      }
    }
    for (unsigned k = 1; k < 8; k++)if (fabs(coh - rho[k]) < fabs(coh - rho[j]))j = k;
    v->iid[b] = (int)i - 7;
    v->icc[b] = (int)j;
  }
  /* In inaudible bands inherit nearest energetic vector, avoiding needless
   * frequency jumps, and preserve stable spatial behavior for SBR patches. */
  for (unsigned b = 0; b < bands; b++)if (l[b] + r[b] < fmax(1.0, total * 1e-7)) {
      unsigned best = b, dist = bands;
      for (unsigned k = 0; k < bands; k++)if (l[k] + r[k] >= fmax(1.0, total * 1e-7)) {
          unsigned d = k > b ? k - b : b - k;
          if (d < dist) {
            dist = d;
            best = k;
          }
        }
      v->iid[b] = v->iid[best];
      v->icc[b] = v->icc[best];
      if (phase && b < phase_bands && best < phase_bands) {
        v->ipd[b] = v->ipd[best];
        v->opd[b] = v->opd[best];
      }
    }
}
static inline void cats_aac__ps_analyze(const int16_t *pcm, const int16_t *mono, size_t frames, size_t au, unsigned env, unsigned envs, unsigned bands, unsigned phase, cats_aac__ps_vector *v)
{
  cats_aac__ps_analyze_v1692(pcm, mono, 0, frames, au, env, envs, bands, phase, v);
}
static inline int cats_aac__ps_vector_write(cats_aac__bw *w, const int *v, const int *prev, unsigned bands, unsigned icc, unsigned allow_time, cats_aac_ps_stats *st)
{
  unsigned cost[2] = {0, 0}, offset = icc ? 7u : 14u;
  for (unsigned b = 0; b < bands; b++) {
    int lo = icc ? 0 : -7, hi = 7;
    if (v[b] < lo || v[b] > hi || (prev && (prev[b] < lo || prev[b] > hi)))return -1;
    unsigned f = (unsigned)(v[b] - (b ? v[b - 1] : 0) + (int)offset), t = (unsigned)(v[b] - (prev ? prev[b] : 0) + (int)offset);
    cost[0] += icc ? cats_aac__ps_icc_len[0][f] : cats_aac__ps_iid_len[0][f];
    cost[1] += icc ? cats_aac__ps_icc_len[1][t] : cats_aac__ps_iid_len[1][t];
  }
  unsigned dt = allow_time && prev && cost[1] < cost[0];
  cats_aac__put(w, 1, dt);
  for (unsigned b = 0; b < bands; b++) {
    unsigned x = (unsigned)(v[b] - (dt ? prev[b] : b ? v[b - 1] : 0) + (int)offset);
    cats_aac__put(w, icc ? cats_aac__ps_icc_len[dt][x] : cats_aac__ps_iid_len[dt][x], icc ? cats_aac__ps_icc_code[dt][x] : cats_aac__ps_iid_code[dt][x]);
  }
  if (st) {
    st->time_vectors += dt;
    st->frequency_vectors += !dt;
  }
  return w->bad ? -1 : 0;
}
/* Wrapped modulo-eight phase differential books, IPD and OPD. */
static const uint8_t cats_aac__ps_phase_code[2][2][8] = {
  {{1, 0, 6, 4, 2, 3, 5, 7}, {1, 2, 2, 3, 2, 0, 3, 3}},
  {{1, 1, 6, 4, 15, 14, 5, 0}, {1, 2, 1, 7, 6, 0, 2, 3}}
};
static const uint8_t cats_aac__ps_phase_len[2][2][8] = {
  {{1, 3, 4, 4, 4, 4, 4, 4}, {1, 3, 4, 5, 5, 4, 4, 3}},
  {{1, 3, 4, 4, 5, 5, 4, 3}, {1, 3, 4, 5, 5, 4, 4, 3}}
};
static inline int cats_aac__ps_phase_write(cats_aac__bw *w, const int *v, const int *prev, unsigned bands, unsigned opd, unsigned allow_time, cats_aac_ps_stats *st)
{
  unsigned cost[2] = {0, 0};
  for (unsigned b = 0; b < bands; b++) {
    if (v[b] < 0 || v[b] > 7 || (prev && (prev[b] < 0 || prev[b] > 7)))return -1;
    unsigned f = (unsigned)(v[b] - (b ? v[b - 1] : 0) +8) % 8, t = (unsigned)(v[b] - (prev ? prev[b] : 0) +8) % 8;
    cost[0] += cats_aac__ps_phase_len[opd][0][f];
    cost[1] += cats_aac__ps_phase_len[opd][1][t];
  }
  unsigned dt = allow_time && prev && cost[1] < cost[0];
  cats_aac__put(w, 1, dt);
  for (unsigned b = 0; b < bands; b++) {
    unsigned x = (unsigned)(v[b] - (dt ? prev[b] : b ? v[b - 1] : 0) +8) % 8;
    cats_aac__put(w, cats_aac__ps_phase_len[opd][dt][x], cats_aac__ps_phase_code[opd][dt][x]);
  }
  if (st) {
    st->time_vectors += dt;
    st->frequency_vectors += !dt;
  }
  return w->bad ? -1 : 0;
}
static inline size_t cats_aac__ps_phase_extension(uint8_t *p, size_t cap, const cats_aac__ps_vector v[2], const cats_aac__ps_vector *prev, const cats_aac_ps_options *o, unsigned header, cats_aac_ps_stats *st)
{
  cats_aac__bw w = {p, cap, 0, 0};
  unsigned nb = o->bands == 10 ? 5 : 11;
  cats_aac__put(&w, 2, 0);
  cats_aac__put(&w, 1, 1);
  for (unsigned e = 0; e < o->envelopes; e++) {
    const cats_aac__ps_vector *q = e ? &v[e - 1] : header ? NULL : prev;
    if (cats_aac__ps_phase_write(&w, v[e].ipd, q ? q->ipd : NULL, nb, 0, o->time_differential, st) || cats_aac__ps_phase_write(&w, v[e].opd, q ? q->opd : NULL, nb, 1, o->time_differential, st))return 0;
    if (st)for (unsigned b = 0; b < nb; b++) {
        st->nonzero_ipd += v[e].ipd[b] != 0;
        st->nonzero_opd += v[e].opd[b] != 0;
      }
  }
  cats_aac__put(&w, 1, 0);
  if (w.bits % 8)cats_aac__put(&w, 8 - (unsigned)(w.bits % 8), 0);
  if (w.bad)return 0;
  if (st)st->phase_bytes += w.bits / 8;
  return w.bits / 8;
}
/* Entire SBR extension byte sequence (extension ID=2 plus PS data).
 * Header refresh forces independent frequency-coded first envelope. */
static inline size_t cats_aac__ps_payload(uint8_t *p, size_t cap, const cats_aac__ps_vector v[2], const cats_aac__ps_vector *prev, const cats_aac_ps_options *o, unsigned header, cats_aac_ps_stats *st)
{
  if (!p || !cats_aac__ps_valid(o))return 0;
  cats_aac__bw w = {p, cap, 0, 0};
  cats_aac__put(&w, 2, 2);
  cats_aac__put(&w, 1, header);
  if (header) {
    cats_aac__put(&w, 1, 1); /* IID, ICC, optional phase extension */
    cats_aac__put(&w, 3, o->bands == 20);
    cats_aac__put(&w, 1, 1);
    cats_aac__put(&w, 3, o->bands == 20);
    cats_aac__put(&w, 1, o->phase);
  }
  cats_aac__put(&w, 1, 0);
  cats_aac__put(&w, 2, o->envelopes); /* FIXFIX */
  for (unsigned type = 0; type < 2; type++)for (unsigned e = 0; e < o->envelopes; e++) {
      const cats_aac__ps_vector *q = e ? &v[e - 1] : header ? NULL : prev;
      if (cats_aac__ps_vector_write(&w, type ? v[e].icc : v[e].iid, q ? (type ? q->icc : q->iid) : NULL, o->bands, type, o->time_differential, st))return 0;
    }
  if (o->phase) {
    uint8_t ext[64];
    size_t n = cats_aac__ps_phase_extension(ext, sizeof(ext), v, prev, o, header, st);
    if (!n)return 0;
    cats_aac__put(&w, 4, n < 15 ? (unsigned)n : 15);
    if (n >= 15)cats_aac__put(&w, 8, (unsigned)n - 15);
    for (size_t i = 0; i < n; i++)cats_aac__put(&w, 8, ext[i]);
  }
  if (w.bits % 8)cats_aac__put(&w, 8 - (unsigned)(w.bits % 8), 0);
  if (w.bad)return 0;
  if (st) {
    st->ps_header_units += header;
    st->ps_bytes += w.bits / 8;
    for (unsigned e = 0; e < o->envelopes; e++)for (unsigned b = 0; b < o->bands; b++) {
        st->nonzero_iid += v[e].iid[b] != 0;
        st->nonzero_icc += v[e].icc[b] != 0;
      }
  }
  return w.bits / 8;
}
static inline size_t cats_aac__he_payload_delta_v1777(uint8_t *p, size_t cap, const cats_aac__he_layout *l, const cats_aac__he_analysis a[2][2], unsigned ch, unsigned envs, unsigned res, unsigned header, unsigned harmonic, cats_aac_he_stats *st, const uint8_t *ps, size_t psn, const cats_aac_he_sbr_history_v1777 *prior, cats_aac_he_sbr_history_v1777 *next, cats_aac_he_sbr_report_v1777 *report)
{
  if (!p || !l || !a || ch < 1 || ch > 2 || envs < 1||envs>2||res>1||!l->n_hi||l->n_hi > 16)return 0;
  unsigned nb = res ? l->n_hi : l->n_hi / 2;
  if (!nb)return 0;
  unsigned q[2][2][16] = {{{0}}}, de[2][2] = {{0}}, dn[2][2] = {{0}}, es = 0, ns = 0, et = 0, nt = 0;
  /* Quantize exactly as the legacy frequency writer, then choose a
   * shorter lossless representation. No inter-AU reference on headers,
   * format changes or absent history; second envelope may use first. */
  unsigned usable = prior && prior->valid && !header && prior->res == res && prior->channels == ch && prior->bands == nb;
  for (unsigned c = 0; c < ch; c++)for (unsigned e = 0; e < envs; e++) {
      cats_aac__he_quant_v1777(&a[c][e], res, nb, q[c][e]);
      if (!next || (!e && !usable))continue;
      const unsigned *prev = e ? q[c][e - 1] : prior->q[c];
      unsigned fb = 7, tb = 0;
      for (unsigned i = 0; i < nb; i++) {
        if (i)fb += cats_aac__he_code_bits_v1777(cats_aac__he_fc[(int)q[c][e][i] - (int)q[c][e][i - 1] + 60], 2);
        int d = (int)q[c][e][i] - (int)prev[i];
        if (d < -60 || d > 60) {
          tb = UINT32_MAX;
          break;
        }
        tb += cats_aac__he_code_bits_v1777(cats_aac__he_tc_v1777[d + 60], 2);
      }
      if (tb < fb) {
        de[c][e] = 1;
        es += fb - tb;
        et++;
      }
      int delta = (int)a[c][e].noise - (int)(e ? a[c][e - 1].noise : prior->noise[c]);
      if (delta >= -31 && delta <= 31) {
        unsigned n = cats_aac__he_code_bits_v1777(cats_aac__he_nt_v1777[delta + 31], 1);
        if (n < 5) {
          dn[c][e] = 1;
          ns += 5 - n;
          nt++;
        }
      }
    }
  cats_aac__bw w = {p, cap, 0, 0};
  cats_aac__put(&w, 4, 13);
  cats_aac__put(&w, 1, header);
  if (header) {
    cats_aac__put(&w, 1, 0);
    cats_aac__put(&w, 4, l->start);
    cats_aac__put(&w, 4, 14);
    cats_aac__put(&w, 3, 0);
    cats_aac__put(&w, 2, 0);
    cats_aac__put(&w, 1, 1);
    cats_aac__put(&w, 1, 0);
    cats_aac__put(&w, 2, 0);
    cats_aac__put(&w, 1, 1);
    cats_aac__put(&w, 2, 0);
  }
  cats_aac__put(&w, 1, 0);
  if (ch == 2)cats_aac__put(&w, 1, 0); /* no extra data; uncoupled CPE */
  for (unsigned c = 0; c < ch; c++) {
    cats_aac__put(&w, 2, 0); /* FIXFIX */
    cats_aac__put(&w, 2, envs - 1);
    cats_aac__put(&w, 1, res);
  }
  for (unsigned c = 0; c < ch; c++) {
    for (unsigned e = 0; e < envs; e++)cats_aac__put(&w, 1, de[c][e]); /* df_env, df_noise */
    for (unsigned e = 0; e < envs; e++)cats_aac__put(&w, 1, dn[c][e]);
  }
  for (unsigned c = 0; c < ch; c++)cats_aac__put(&w, 2, 2); /* one noise band, mid inverse filter */
  for (unsigned c = 0; c < ch; c++)for (unsigned e = 0; e < envs; e++) {
      if (!de[c][e])cats_aac__he_env(&w, &a[c][e], res, nb, st);
      else {
        const unsigned *prev = e ? q[c][e - 1] : prior->q[c];
        for (unsigned i = 0; i < nb; i++) {
          uint32_t v = cats_aac__he_tc_v1777[(int)q[c][e][i] - (int)prev[i] + 60];
          cats_aac__put(&w, cats_aac__he_code_bits_v1777(v, 2), v);
          if (st) {
            if (q[c][e][i] < st->envelope_min)st->envelope_min = q[c][e][i];
            if (q[c][e][i] > st->envelope_max)st->envelope_max = q[c][e][i];
          }
        }
      }
    }
  for (unsigned c = 0; c < ch; c++)for (unsigned e = 0; e < envs; e++) {
      if (!dn[c][e])cats_aac__put(&w, 5, a[c][e].noise);
      else {
        uint32_t v = cats_aac__he_nt_v1777[(int)a[c][e].noise - (int)(e ? a[c][e - 1].noise : prior->noise[c]) + 31];
        cats_aac__put(&w, cats_aac__he_code_bits_v1777(v, 1), v);
      }
    }
  for (unsigned c = 0; c < ch; c++) {
    unsigned any = 0;
    if (harmonic)for (unsigned i = 0; i < l->n_hi; i++)any |= a[c][0].harm[i] | (envs == 2 ? a[c][1].harm[i] : 0);
    cats_aac__put(&w, 1, any);
    if (any)for (unsigned i = 0; i < l->n_hi; i++) {
        unsigned v = a[c][0].harm[i] | (envs == 2 ? a[c][1].harm[i] : 0);
        cats_aac__put(&w, 1, v);
        if (st)st->harmonic_bands += v;
      }
  }
  cats_aac__put(&w, 1, psn != 0); /* SBR extended data */
  if (psn) {
    if (!ps || psn > 270)return 0;
    cats_aac__put(&w, 4, psn < 15 ? (unsigned)psn : 15u);
    if (psn >= 15)cats_aac__put(&w, 8, (unsigned)psn - 15);
    for (size_t i = 0; i < psn; i++)cats_aac__put(&w, 8, ps[i]);
  }
  if (w.bits % 8)cats_aac__put(&w, 8 - (unsigned)(w.bits % 8), 0);
  if (w.bad)return 0;
  if (next) {
    cats_aac_he_sbr_history_v1777 h;
    memset(&h, 0, sizeof(h));
    h.valid = 1;
    h.res = res;
    h.channels = ch;
    h.bands = nb;
    for (unsigned c = 0; c < ch; c++) {
      memcpy(h.q[c], q[c][envs - 1], nb * sizeof(unsigned));
      h.noise[c] = a[c][envs - 1].noise;
    }
    *next = h;
  }
  if (report) {
    report->envelope_time_vectors = et;
    report->noise_time_vectors = nt;
    report->envelope_bits_saved = es;
    report->noise_bits_saved = ns;
  }
  return w.bits / 8;
}
static inline size_t cats_aac__he_payload_ex(uint8_t *p, size_t cap, const cats_aac__he_layout *l, const cats_aac__he_analysis a[2][2], unsigned ch, unsigned envs, unsigned res, unsigned header, unsigned harmonic, cats_aac_he_stats *st, const uint8_t *ps, size_t psn)
{
  return cats_aac__he_payload_delta_v1777(p, cap, l, a, ch, envs, res, header, harmonic, st, ps, psn, NULL, NULL, NULL);
}
static inline size_t cats_aac__he_payload(uint8_t *p, size_t cap, const cats_aac__he_layout *l, const cats_aac__he_analysis a[2][2], unsigned ch, unsigned envs, unsigned res, unsigned header, unsigned harmonic, cats_aac_he_stats *st)
{
  return cats_aac__he_payload_ex(p, cap, l, a, ch, envs, res, header, harmonic, st, NULL, 0);
}
/* The raw LC writer is reused, not an external codec. Append a normative
 * FIL/SBR element immediately before the LC writer's ID_END. */
static inline size_t cats_aac__he_append(uint8_t *p, size_t n, size_t cap, const uint8_t *sbr, size_t sn)
{
  if (!n || n > cap || !sn || sn > 269)return 0;
  size_t pos = n * 8;
  while (pos && !(p[(pos - 1) / 8] & (1u << (7 - (pos - 1) % 8))))pos--;
  if (pos < 3)return 0;
  for (unsigned i = 0; i < 3; i++)if (!(p[(pos - 1 - i) / 8] & (1u << (7 - (pos - 1 - i) % 8))))return 0;
  pos -= 3;
  if (pos % 8)p[pos / 8] &= (uint8_t)(0xffu << (8 - pos % 8));
  cats_aac__bw w = {p, cap, pos, 0};
  cats_aac__put(&w, 3, 6);
  cats_aac__put(&w, 4, sn < 15 ? (unsigned)sn : 15u);
  if (sn >= 15)cats_aac__put(&w, 8, (unsigned)sn - 14);
  for (size_t i = 0; i < sn; i++)cats_aac__put(&w, 8, sbr[i]);
  cats_aac__put(&w, 3, 7);
  if (w.bits % 8)cats_aac__put(&w, 8 - (unsigned)(w.bits % 8), 0);
  return w.bad ? 0 : w.bits / 8;
}
/* Input rate is the full output sample rate; scalar interleaved PCM16.
 * Bitrate is a hard ADTS AU ceiling, not a CBR promise. The extra flush AU
 * makes room for SBR filterbank latency. Output unchanged on all failures. */
static inline int cats_aac__encode_he_adts_ex(const int16_t *pcm, size_t scalar, const cats_aac_config *c, const cats_aac_he_options *options, uint8_t **out, size_t *bytes, cats_aac_he_stats *stats, const int16_t *stereo, const cats_aac_ps_options *psopt, cats_aac_ps_stats *psst)
{
  cats_aac_he_options def = {2, 16, 1, 0};
  const cats_aac_he_options *o = options ? options : &def;
  cats_aac__he_layout l;
  if (!pcm || !c || !out || !bytes || c->channels < 1 || c->channels > 2 || !scalar || scalar % c->channels || scalar > SIZE_MAX / sizeof(int16_t) || o->high_resolution > 2 || o->header_interval > 256 || o->harmonic > 1 || o->temporal > 2 || cats_aac__he_layout_init(c->sample_rate, &l))return -1;
  size_t frames = scalar / c->channels;
  if (frames > (size_t)(INT64_MAX - 8192) || frames > SIZE_MAX - 8192)return -1;
  size_t budget = (size_t)((uint64_t)c->bitrate * 2048u / (8u * c->sample_rate));
  if (budget < 32 || budget > 768u * c->channels + 7u || budget > 8191)return -1;
  size_t blocks = frames / 2048 + (frames % 2048 != 0), aus = blocks + 2, core = frames / 2 + (frames % 2 != 0);
  if (aus > SIZE_MAX / budget || core > SIZE_MAX / (c->channels * sizeof(int16_t)))return -1;
  uint8_t *result = (uint8_t*)malloc(aus * budget);
  int16_t *low = (int16_t*)malloc(core * c->channels * sizeof(int16_t));
  if (!result || !low) {
    free(result);
    free(low);
    return -2;
  }
  cats_aac__he_downsample(pcm, frames, c->channels, &l, low, core);
  double win[2048], spec[8][1024], mag[8][1024];
  for (unsigned i = 0; i < 2048; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 2048.0);
  cats_aac_he_stats st;
  memset(&st, 0, sizeof(st));
  st.access_units = aus;
  st.sample_rate = c->sample_rate;
  st.core_rate = c->sample_rate / 2;
  st.channels = c->channels;
  st.crossover_hz = c->sample_rate * l.k0 / 128u;
  st.upper_hz = 2 * st.crossover_hz;
  st.envelope_min = 127;
  st.priming_samples = 3010;
  st.end_padding = aus * 2048 - frames - st.priming_samples;
  if (stereo)st.channels = 2;
  cats_aac__ps_vector prior;
  memset(&prior, 0, sizeof(prior));
  size_t at = 0;
  for (size_t f = 0; f < aus; f++) {
    uint8_t ps[269];
    size_t psn = 0;
    if (stereo) {
      cats_aac__ps_vector v[2];
      memset(v, 0, sizeof(v));
      for (unsigned e = 0; e < psopt->envelopes; e++)cats_aac__ps_analyze(stereo, pcm, frames, f, e, psopt->envelopes, psopt->bands, psopt->phase, &v[e]);
      unsigned ph = !f || !psopt->header_interval || f % psopt->header_interval == 0;
      psn = cats_aac__ps_payload(ps, sizeof(ps), v, &prior, psopt, ph, psst);
      if (!psn) {
        free(low);
        free(result);
        return -3;
      }
      prior = v[psopt->envelopes - 1];
    }
    cats_aac__he_analysis a[2][2], half[2][2];
    memset(a, 0, sizeof(a));
    memset(half, 0, sizeof(half));
    unsigned want_two = o->temporal == 2;
    for (unsigned k = 0; k < c->channels; k++) {
      cats_aac__he_analyze(pcm, frames, c->channels, k, f, 0, 16, &l, &a[k][0]);
      if (o->temporal != 1) {
        for (unsigned e = 0; e < 2; e++)cats_aac__he_analyze(pcm, frames, c->channels, k, f, e * 8, 8, &l, &half[k][e]);
        double p0 = 0, p1 = 0;
        for (unsigned i = l.k0; i < 2 * l.k0; i++) {
          p0 += half[k][0].e[i];
          p1 += half[k][1].e[i];
        }
        if (fmax(p0, p1) > 2000 && fmax(p0, p1) > 4 * (fmin(p0, p1) +1))want_two = 1;
      }
    }
    unsigned res = o->high_resolution == 1, envs = 1, header = !f || !o->header_interval || f % o->header_interval == 0;
    uint8_t sbr[269];
    if (want_two) {
      size_t trial = cats_aac__he_payload_ex(sbr, sizeof(sbr), &l, (const cats_aac__he_analysis (*)[2])half, c->channels, 2, res, header, o->harmonic, NULL, ps, psn);
      if (o->temporal == 2 || (trial && trial + 8 <= budget / 3))envs = 2;
    }
    const cats_aac__he_analysis (*use)[2] = envs == 2 ? (const cats_aac__he_analysis (*)[2])half : (const cats_aac__he_analysis (*)[2])a;
    if (o->high_resolution == 2) {
      size_t high = cats_aac__he_payload_ex(sbr, sizeof(sbr), &l, use, c->channels, envs, 1, header, o->harmonic, NULL, ps, psn);
      if (high && high + 8 <= budget / 4)res = 1;
    }
    size_t sn = cats_aac__he_payload_ex(sbr, sizeof(sbr), &l, use, c->channels, envs, res, header, o->harmonic, &st, ps, psn);
    if (!sn || budget <= sn + 10u) {
      free(low);
      free(result);
      return -3;
    }
    size_t reserve = sn + 2u; /* FIL id/count incl escape, safe byte rounding */
    st.sbr_bytes += sn;
    st.high_resolution_units += res;
    st.two_envelope_units += envs == 2;
    double peak = 0;
    for (unsigned k = 0; k < c->channels; k++) {
      cats_aac__mdct(low, core, c->channels, k, f, win, spec[k]);
      for (unsigned i = 0; i < 1024; i++) {
        double v = fabs(spec[k][i]);
        if (v > peak)peak = v;
        mag[k][i] = pow(v, 0.75);
      }
    }
    unsigned gain = 0;
    if (peak > 0) {
      double g = 100 + 4 * log2(peak / pow(8190.0, 4.0 / 3.0));
      if (g > 0)gain = (unsigned)fmin(255, ceil(g));
    }
    unsigned start = gain;
    size_t n = 0, nz = 0;
    uint8_t *dst = result + at + 7;
    size_t core_cap = budget - 7 - reserve;
    for (;;) {
      n = cats_aac__raw(dst, core_cap, (const double (*)[1024])spec, (const double (*)[1024])mag, c->channels, l.fi, gain, cats_aac__bands(l.fi), &nz, 0);
      if (n)break;
      if (gain == 255) {
        free(low);
        free(result);
        return -3;
      }
      gain = gain > 251 ? 255 : gain + 4;
    }
    for (unsigned g = gain > 3 && gain - 3 > start ? gain - 3 : start; g < gain; g++)if (cats_aac__raw(dst, core_cap, (const double (*)[1024])spec, (const double (*)[1024])mag, c->channels, l.fi, g, cats_aac__bands(l.fi), &nz, 0)) {
        gain = g;
        break;
      }
    n = cats_aac__raw(dst, core_cap, (const double (*)[1024])spec, (const double (*)[1024])mag, c->channels, l.fi, gain, cats_aac__bands(l.fi), &nz, 0);
    n = cats_aac__he_append(dst, n, budget - 7, sbr, sn);
    if (!n) {
      free(low);
      free(result);
      return -3;
    }
    cats_aac__adts(result + at, l.fi, c->channels, (unsigned)(n + 7));
    at += n + 7;
  }
  free(low);
  st.bytes = at;
  *out = result;
  *bytes = at;
  if (stats) * stats = st;
  return 0;
}

static inline int cats_aac_encode_he_adts(const int16_t *pcm, size_t scalar, const cats_aac_config *c, const cats_aac_he_options *o, uint8_t **out, size_t *bytes, cats_aac_he_stats *stats)
{
  return cats_aac__encode_he_adts_ex(pcm, scalar, c, o, out, bytes, stats, NULL, NULL, NULL);
}
/* Stereo PCM16 at output rate; a real mono AAC core plus SBR and PS.
 * Existing HE-v1 options apply to SBR; optional PS controls default to
 * 10 bands, one envelope, cost-selected differential coding, refresh 16.
 * On failure all caller outputs are unchanged. malloc output, caller frees. */
static inline int cats_aac_encode_hev2_adts(const int16_t *pcm, size_t scalar, const cats_aac_config *c, const cats_aac_he_options *he, const cats_aac_ps_options *ps, uint8_t **out, size_t *bytes, cats_aac_ps_stats *stats)
{
  cats_aac_ps_options def = {10, 1, 1, 16, 0};
  cats_aac__he_layout l;
  const cats_aac_ps_options *o = ps ? ps : &def;
  if (!pcm || !c || c->channels != 2 || !out || !bytes || !scalar || scalar % 2 || scalar > SIZE_MAX / sizeof(int16_t) || cats_aac__he_layout_init(c->sample_rate, &l) || !cats_aac__ps_valid(o) || (he && (he->high_resolution > 2 || he->header_interval > 256 || he->harmonic > 1 || he->temporal > 2)))return -1;
  size_t frames = scalar / 2, budget = (size_t)((uint64_t)c->bitrate * 2048u / (8u * c->sample_rate));
  if (budget < 32 || budget > 775 || frames > SIZE_MAX / sizeof(double) || frames > (size_t)(INT64_MAX - 8192))return -1;
  int16_t *mono = (int16_t*)malloc(frames * sizeof(int16_t));
  if (!mono)return -2;
  cats_aac_ps_stats st;
  memset(&st, 0, sizeof(st));
  st.bands = o->bands;
  st.envelopes = o->envelopes;
  st.phase = o->phase;
  int rc = cats_aac__ps_downmix(pcm, frames, mono, &st);
  if (!rc) {
    cats_aac_config m = *c;
    m.channels = 1;
    rc = cats_aac__encode_he_adts_ex(mono, frames, &m, he, out, bytes, &st.he, pcm, o, &st);
  }
  free(mono);
  if (!rc && stats) * stats = st;
  return rc;
}
/* Native HE-AAC v1 file output. Backward-compatible AudioSpecificConfig, 2048 samples/AU
 * at the output rate. ASC sync extension explicitly disables PS. Private
 * remux paths only receive our own encoder output. */
static inline int cats_aac_encode_he_m4a(const int16_t *pcm, size_t scalar, const cats_aac_config *c, const cats_aac_he_options *o, uint8_t **out, size_t *bytes, cats_aac_he_stats *st, cats_aac_mp4_info *info)
{
  if (!out || !bytes)return -1;
  uint8_t *a = NULL;
  size_t n = 0;
  cats_aac_he_stats z;
  int r = cats_aac_encode_he_adts(pcm, scalar, c, o, &a, &n, &z);
  if (r)return r;
  r = cats_aac__mux_m4a_ex(a, n, z.priming_samples, z.end_padding, out, bytes, info, 1);
  free(a);
  if (!r && st) * st = z;
  return r;
}
static inline int cats_aac_encode_he_loas(const int16_t *pcm, size_t scalar, const cats_aac_config *c, const cats_aac_he_options *o, unsigned interval, uint8_t **out, size_t *bytes, cats_aac_he_stats *st)
{
  if (!out || !bytes)return -1;
  uint8_t *a = NULL;
  size_t n = 0;
  cats_aac_he_stats z;
  int r = cats_aac_encode_he_adts(pcm, scalar, c, o, &a, &n, &z);
  if (r)return r;
  r = cats_aac__mux_loas_ex(a, n, interval, out, bytes, 1);
  free(a);
  if (!r && st) * st = z;
  return r;
}

static inline int cats_aac_encode_hev2_m4a(const int16_t *pcm, size_t scalar, const cats_aac_config *c, const cats_aac_he_options *he, const cats_aac_ps_options *ps, uint8_t **out, size_t *bytes, cats_aac_ps_stats *stats, cats_aac_mp4_info *info)
{
  if (!out || !bytes)return -1;
  uint8_t *a = NULL;
  size_t n = 0;
  cats_aac_ps_stats st;
  int rc = cats_aac_encode_hev2_adts(pcm, scalar, c, he, ps, &a, &n, &st);
  if (rc)return rc;
  rc = cats_aac__mux_m4a_ex(a, n, st.he.priming_samples, st.he.end_padding, out, bytes, info, 2);
  free(a);
  if (!rc && stats) * stats = st;
  return rc;
}
static inline int cats_aac_encode_hev2_loas(const int16_t *pcm, size_t scalar, const cats_aac_config *c, const cats_aac_he_options *he, const cats_aac_ps_options *ps, unsigned interval, uint8_t **out, size_t *bytes, cats_aac_ps_stats *stats)
{
  if (!out || !bytes)return -1;
  uint8_t *a = NULL;
  size_t n = 0;
  cats_aac_ps_stats st;
  int rc = cats_aac_encode_hev2_adts(pcm, scalar, c, he, ps, &a, &n, &st);
  if (rc)return rc;
  rc = cats_aac__mux_loas_ex(a, n, interval, out, bytes, 2);
  free(a);
  if (!rc && stats) * stats = st;
  return rc;
}

/* v1504: native LC offline average-rate encoder. PCM overlap activity is a
 * cheap complexity proxy, not a psychoacoustic model. Account for ACTUAL
 * serialized bytes, keep enough capacity for every remaining silent AU,
 * and redistribute unused budget to subsequent units. Explicit AU caps
 * may be supplied instead. The legacy fixed-ceiling API remains unchanged. */
static inline double cats_aac__rate_weight(const int16_t *pcm, size_t samples, unsigned ch, size_t f)
{
  size_t base = f ? (f - 1u) * 1024u : 0u, span = f ? 2048u : 1024u;
  size_t n = base < samples ? samples - base : 0;
  if (n > span)n = span;
  double e = 0, d = 0;
  for (unsigned k = 0; k < ch; k++) {
    double prev = base && base <= samples ? pcm[(base - 1u) * ch + k] : 0;
    for (size_t i = 0; i < n; i++) {
      double x = pcm[(base + i) * ch + k], dx = x - prev;
      e += x * x;
      d += dx * dx;
      prev = x;
    }
  }
  double scale = 1.0 / (2048.0 * ch);
  return 0.5 + sqrt(sqrt(e * scale) / 256.0) +2.0 * sqrt(sqrt(d * scale) / 256.0);
}
static inline size_t cats_aac__rate_minimum(unsigned ch, unsigned fi)
{
  double zero[8][1024];
  uint8_t scratch[8192];
  size_t cap = 24;
  memset(zero, 0, sizeof(zero));
  for (unsigned seq = 0; seq < 4; seq++) {
    size_t n = cats_aac__raw_enhanced(scratch, sizeof(scratch), (const double (*)[1024])zero, ch, fi, 255, seq, NULL);
    if (!n)return 0;
    if (n + 7u > cap)cap = n + 7u;
  }
  return cap;
}
/* container: 0 ADTS, 1 M4A, 2 LOAS/LATM; interval only used by LOAS.
 * Returned allocation is caller-owned. On error all caller outputs,
 * including stats and trace, remain unchanged. Buffers must not overlap.
 * options==NULL selects bandwise, automatic AU maximum and nominal cap.
 * The final container cap includes headers; up to 8 whole-stream trials
 * are made with tighter ADTS budgets. Failure (-3) is explicit; no global
 * optimality or guaranteed success for every feasible cap is claimed. */
static inline int cats_aac_encode_rate(const int16_t *pcm, size_t pcm_samples, const cats_aac_config *c, const cats_aac_rate_options *options, unsigned container, unsigned interval, uint8_t **out, size_t *bytes, cats_aac_stats *stats, cats_aac_rate_stats *rate_stats, cats_aac_rate_trace *trace, size_t trace_count)
{
  cats_aac_rate_options defaults = {0, 0, 0, 0, NULL, 0};
  const cats_aac_rate_options *o = options ? options : &defaults;
  if (!pcm || !c || !out || !bytes || !c->channels || c->channels > 8 || !pcm_samples || pcm_samples % c->channels || pcm_samples > SIZE_MAX / sizeof(int16_t) || container > 2 || o->mode > 1 || (!trace && trace_count) || (!o->au_caps && o->au_cap_count))return -1;
  unsigned fi = 0;
  while (fi < 13 && cats_aac__rates[fi] != c->sample_rate)fi++;
  if (fi == 13 || !c->bitrate || c->bitrate > (uint64_t)c->sample_rate * 6u * c->channels)return -1;
  size_t nominal = (size_t)((uint64_t)c->bitrate * 1024u / (8u * c->sample_rate)), legal = 768u * c->channels + 7u;
  size_t samples = pcm_samples / c->channels, blocks = samples / 1024u+(samples % 1024u != 0u);
  if (nominal < 24 || nominal > legal || blocks > SIZE_MAX / 1024u-2u)return -1;
  size_t aus = blocks + 1u;
  if (aus > SIZE_MAX / nominal || aus > SIZE_MAX / sizeof(cats_aac_rate_trace) || aus >= SIZE_MAX / sizeof(double))return -1;
  if ((trace && trace_count < aus) || (o->au_caps && o->au_cap_count != aus))return -1;
  size_t minimum = cats_aac__rate_minimum(c->channels, fi);
  if (!minimum)return -3;
  size_t maximum = o->max_au_bytes ? o->max_au_bytes : (nominal * 2u < legal ? nominal * 2u : legal);
  if (maximum < minimum || maximum > legal)return -1;
  size_t limit = aus * nominal;
  if (o->max_adts_bytes && o->max_adts_bytes < limit)limit = o->max_adts_bytes;
  if (!container && o->max_output_bytes && o->max_output_bytes < limit)limit = o->max_output_bytes;
  if (aus > limit / minimum)return -3;
  size_t floor_bytes = aus * minimum;
  if (o->au_caps)for (size_t f = 0; f < aus; f++)if (o->au_caps[f] < minimum||o->au_caps[f] > maximum)return -1;
  cats_aac_rate_trace *tr = (cats_aac_rate_trace*)malloc(aus * sizeof(*tr));
  double *suffix = o->au_caps ? NULL : (double*)malloc((aus + 1u) * sizeof(*suffix));
  if (!tr || (!o->au_caps && !suffix)) {
    free(tr);
    free(suffix);
    return -2;
  }
  if (suffix) {
    suffix[aus] = 0;
    for (size_t f = aus; f; f--)suffix[f - 1u] = suffix[f] + cats_aac__rate_weight(pcm, samples, c->channels, f - 1u);
  }
  cats_aac__rate_work work = {limit, minimum, maximum, suffix, o->au_caps, tr};
  int rc = -3;
  uint8_t *a = NULL,*file = NULL;
  size_t an = 0, fn = 0;
  for (size_t attempt = 1; attempt <= 8; attempt++) {
    cats_aac_stats st;
    cats_aac_band_stats bands;
    cats_aac_tns_stats tns;
    rc = cats_aac__encode_adts_enhanced_rate(pcm, pcm_samples, c, &a, &an, &st, NULL, &bands, o->mode ? &tns : NULL, &work);
    if (rc)break;
    if (container == 1)rc = cats_aac_mux_m4a(a, an, st.priming_samples, st.end_padding, &file, &fn, NULL);
    else if (container == 2)rc = cats_aac_mux_loas(a, an, interval, &file, &fn);
    else {
      file = a;
      fn = an;
      a = NULL;
      rc = 0;
    }
    free(a);
    a = NULL;
    if (rc)break;
    if (!o->max_output_bytes || fn <= o->max_output_bytes) {
      cats_aac_rate_stats r = {work.limit, an, fn, nominal, SIZE_MAX, 0, 0, 0, minimum, attempt};
      for (size_t f = 0; f < aus; f++) {
        size_t z = tr[f].actual_bytes;
        if (z < r.min_au_bytes)r.min_au_bytes = z;
        if (z > r.max_au_bytes)r.max_au_bytes = z;
        r.above_nominal_aus += z > nominal;
        r.below_nominal_aus += z < nominal;
      }
      *out = file;
      *bytes = fn;
      if (stats) * stats = st;
      if (rate_stats) * rate_stats = r;
      if (trace)memcpy(trace, tr, aus * sizeof(*tr));
      file = NULL;
      rc = 0;
      break;
    }
    size_t excess = fn - o->max_output_bytes;
    free(file);
    file = NULL;
    rc = -3;
    if (work.limit == floor_bytes)break;
    size_t next = an > excess ? an - excess : floor_bytes;
    if (next < floor_bytes)next = floor_bytes;
    if (next >= work.limit)next = work.limit - 1u;
    work.limit = next;
  }
  free(a);
  free(file);
  free(tr);
  free(suffix);
  return rc;
}

/* v1638: incremental AAC-LC, one block of attack lookahead. Native ADTS or
 * LOAS/LATM (one AU per AudioMuxElement). No file-size-dependent allocation.
 * State, input, destination and metadata must be disjoint. A failed push or
 * setter publishes nothing. The inherited RD search uses bounded heap scratch
 * and may fall back to the uniform quantizer if that allocation fails. */
#define CATS_AAC_STREAM_FRAMES_V1638 1024u
#define CATS_AAC_STREAM_MAX_PACKET_V1638 8194u
#define CATS_AAC_STREAM_MAGIC_V1638 UINT32_C(0x41414338)
typedef struct cats_aac_stream_config_v1638 {
  cats_aac_config codec; /* aggregate bit/s; ADTS bytes included in budget */
  unsigned mode; /* 0 bandwise, 1 TNS + bandwise, 2 uniform enhanced */
  unsigned max_au_bytes; /* 0 = codec limit, includes 7-byte ADTS header */
  unsigned credit_bytes; /* bounded unused ADTS bytes carried to next AU */
  unsigned container; /* 0 ADTS, 1 LOAS/LATM */
  unsigned config_interval; /* LATM: 0 first only, otherwise every N AUs */
} cats_aac_stream_config_v1638;
/* v1728: opt-in measured AAC-LC spectral refinement. All byte counts
 * include the ADTS header, even when transported in LOAS or fMP4. */
typedef struct cats_aac_refinement_v1728 {
  size_t baseline_bytes, byte_cap;
  double baseline_sse, selected_sse;
  unsigned trials, accepted, fallback;
  /* v1729: metric=1 means normalized time-domain SSE, including tail proxy. */
  unsigned metric, pcm_frames, tail_frames;
  double baseline_pcm_sse, selected_pcm_sse, baseline_tail_sse, selected_tail_sse;
} cats_aac_refinement_v1728;
/* The previous raw LC AU is sufficient to recover its right-hand overlap:
 * these native encoders use sine windows and never encode PNS. Retain it
 * even when refinement is off so time-domain mode may be enabled midstream.
 * Copy only at the publication point; no external decoder or ownership. */
#define CATS_AAC_REFINE_HISTORY_V1729 (768u*8u)
typedef struct cats_aac__time_context_v1729 {
  const uint8_t *prior;
  size_t prior_bytes;
  const void *target;
  unsigned high, pcm_frames, tail_frames;
} cats_aac__time_context_v1729;
static inline unsigned cats_aac__valid_block_v1729(uint64_t start, uint64_t frames)
{
  return start >= frames ? 0u : frames - start >= 1024u ? 1024u : (unsigned)(frames - start);
}
/* v1760: measured quality-target rate allocation for LC. Error/energy
 * are normalized squared PCM units, separately for current output and
 * the ideal MDCT right-tail proxy. Counts include the ADTS header. */
typedef struct cats_aac_quality_v1760 {
  size_t baseline_bytes, selected_bytes, selected_cap;
  double pcm_energy, tail_energy, baseline_pcm_sse, baseline_tail_sse;
  double selected_pcm_sse, selected_tail_sse;
  unsigned target_snr_db, measured, target_met, trials, fitting, fallback;
} cats_aac_quality_v1760;
typedef struct cats_aac_stream_packet_v1638 {
  size_t bytes, adts_bytes, cap_bytes;
  uint64_t index, start_sample, total_source_frames, adts_total_bytes;
  unsigned consumed_frames, window_sequence, baseline_gain, credit_bytes;
  unsigned priming_samples, end_padding, final_packet;
  unsigned tns_filters; /* selected long/short TNS filters in this AU */
  cats_aac_refinement_v1728 refinement;
  cats_aac_quality_v1760 quality;
} cats_aac_stream_packet_v1638;
typedef struct cats_aac_stream_v1638 {
  cats_aac_stream_config_v1638 config;
  uint32_t magic;
  unsigned fi, minimum, maximum, seq, want, eof, done, credit, remainder;
  uint64_t input_frames, input_blocks, aus, adts_bytes;
  int16_t prev[1024u * 8u], current[1024u * 8u];
  unsigned refinement_policy; /* 0 off; 1/2 spectral; 3/4 overlap-aware */
  size_t refinement_prior_bytes;
  uint8_t refinement_prior[CATS_AAC_REFINE_HISTORY_V1729];
  unsigned quality_snr_db; /* 0 off, 1..80 measured quality target */
} cats_aac_stream_v1638;
static inline int cats_aac__stream_rate_valid_v1638(const cats_aac_stream_v1638 *s, unsigned bitrate)
{
  unsigned rate = s->config.codec.sample_rate, ch = s->config.codec.channels;
  return bitrate && (uint64_t)bitrate <= (uint64_t)rate * 6u * ch &&
         (uint64_t)bitrate * 1024u / (8u * rate) >= s->minimum;
}
static inline int cats_aac_stream_init_v1638(cats_aac_stream_v1638 *s, const cats_aac_stream_config_v1638 *c)
{
  if (!s || !c || !c->codec.channels || c->codec.channels > 8 || c->mode > 2 || c->container > 1)return -1;
  unsigned fi = 0;
  while (fi < 13 && cats_aac__rates[fi] != c->codec.sample_rate)fi++;
  if (fi == 13)return -1;
  unsigned legal = 768u * c->codec.channels + 7u;
  size_t minimum = cats_aac__rate_minimum(c->codec.channels, fi);
  if (!minimum || minimum > legal || c->max_au_bytes > legal || c->credit_bytes > 256u * legal)return -1;
  cats_aac_stream_v1638 t;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.fi = fi;
  t.minimum = (unsigned)minimum;
  t.maximum = c->max_au_bytes ? c->max_au_bytes : legal;
  if (t.maximum < t.minimum || !cats_aac__stream_rate_valid_v1638(&t, c->codec.bitrate))return -1;
  t.magic = CATS_AAC_STREAM_MAGIC_V1638;
  *s = t;
  return 0;
}
/* Rate change affects the NEXT coded AU, not a specific source sample. It
 * preserves input/MDCT history, fractional-byte phase and accumulated credit.
 * Reconfiguration is allowed before EOF only. */
static inline int cats_aac_stream_set_bitrate_v1638(cats_aac_stream_v1638 *s, unsigned bitrate)
{
  if (!s || s->magic != CATS_AAC_STREAM_MAGIC_V1638 || s->eof || !cats_aac__stream_rate_valid_v1638(s, bitrate))return -1;
  s->config.codec.bitrate = bitrate;
  return 0;
}
/* Applies to the next coded AU, including a buffered source block. */
static inline int cats_aac_stream_set_refinement_v1728(cats_aac_stream_v1638 *s, unsigned policy)
{
  if (!s || s->magic != CATS_AAC_STREAM_MAGIC_V1638 || s->eof || policy > 2u)return -1;
  s->refinement_policy = policy;
  return 0;
}
/* 3: overlap-aware conservative, 4: overlap-aware use AU budget. */
static inline int cats_aac_stream_set_refinement_v1729(cats_aac_stream_v1638 *s, unsigned policy)
{
  if (!s || s->magic != CATS_AAC_STREAM_MAGIC_V1638 || s->eof || policy > 4u)return -1;
  s->refinement_policy = policy;
  return 0;
}
/* Enable/disable quality-target selection for the next coded AU. The
 * existing rate/credit clock remains authoritative; no debt is introduced. */
static inline int cats_aac_stream_set_quality_v1760(cats_aac_stream_v1638 *s, unsigned snr_db)
{
  if (!s || s->magic != CATS_AAC_STREAM_MAGIC_V1638 || s->eof || snr_db > 80u)return -1;
  s->quality_snr_db = snr_db;
  return 0;
}
/* Fixed input quantum while accepting data. Only the last source block may
 * be partial (end=1). Once EOF is declared, call with NULL,0,1 until final. */
static inline unsigned cats_aac_stream_input_capacity_v1638(const cats_aac_stream_v1638 *s)
{
  return s && s->magic == CATS_AAC_STREAM_MAGIC_V1638 && !s->eof ? 1024u : 0u;
}
static inline size_t cats_aac__stream_loas_v1638(const uint8_t *adts, size_t n, unsigned fi, unsigned cfg, int config, uint8_t *out)
{
  cats_aac__bw w = {out + 3, 8191, 0, 0};
  cats_aac__put(&w, 1, !config);
  if (config && cats_aac__latm_write_config(&w, adts, n, fi, cfg))return 0;
  size_t left = n - 7u;
  while (left >= 255u) {
    cats_aac__put(&w, 8, 255);
    left -= 255u;
  }
  cats_aac__put(&w, 8, (unsigned)left);
  for (size_t j = 7; j < n; j++)cats_aac__put(&w, 8, adts[j]);
  if (w.bits % 8u)cats_aac__put(&w, 8u-(unsigned)(w.bits % 8u), 0);
  size_t z = w.bits / 8u;
  if (w.bad || !z || z > 8191u)return 0;
  out[0] = 0x56;
  out[1] = (uint8_t)(0xe0u | (z >> 8));
  out[2] = (uint8_t)z;
  return z + 3u;
}
/* Encode one standard access unit with continuous overlap/window state. The
 * three block view is [previous, current, lookahead]; the leading zero block
 * provides the same 1024-sample priming as the legacy complete-buffer path. */
static inline size_t cats_aac__stream_spectrum_v1691(const double spec[8][1024], double peak, unsigned ch, unsigned fi, unsigned mode, unsigned seq, size_t budget, uint8_t *dst, unsigned *gain_out, unsigned *filters)
{
  unsigned lo = 0;
  if (peak > 0) {
    double g = 100.0 + 4.0 * log2(peak / pow(8190.0, 4.0 / 3.0));
    if (g > 0)lo = (unsigned)ceil(g);
    if (lo > 255u)lo = 255u;
  }
  unsigned gain = lo;
  size_t n = 0;
  for (;;) {
    n = cats_aac__raw_enhanced(dst, budget - 7u, (const double (*)[1024])spec, ch, fi, gain, seq, NULL);
    if (n)break;
    if (gain == 255u)return 0;
    gain = gain > 251u ? 255u : gain + 4u;
  }
  unsigned from = gain > 3u ? gain - 3u : 0u;
  if (from < lo)from = lo;
  for (unsigned g = from; g < gain; g++)if (cats_aac__raw_enhanced(dst, budget - 7u, (const double (*)[1024])spec, ch, fi, g, seq, NULL)) {
      gain = g;
      break;
    }
  n = cats_aac__raw_enhanced(dst, budget - 7u, (const double (*)[1024])spec, ch, fi, gain, seq, NULL);
  if (!n)return 0;
  *filters = 0;
  if (mode < 2) {
    cats_aac_enhanced_stats en;
    cats_aac_band_stats bs;
    memset(&en, 0, sizeof(en));
    memset(&bs, 0, sizeof(bs));
    n = cats_aac__rd_select(dst, budget - 7u, n, (const double (*)[1024])spec, ch, fi, gain, seq, &en, &bs);
    if (mode == 1) {
      cats_aac_tns_stats ts;
      memset(&ts, 0, sizeof(ts));
      n = cats_aac__tns_select(dst, budget - 7u, n, (const double (*)[1024])spec, ch, fi, gain, seq, &en, &ts);
      *filters = (unsigned)(ts.long_filters + ts.short_filters);
    }
  }
  *gain_out = gain;
  return n;
}
/* v1729: evaluate the actual emitted PCM with the committed overlap and
 * a proxy for the next output block (the ideal unquantized MDCT tail).
 * Exclude codec priming and final padding from both metrics. The native
 * encoder uses only sine windows and spectral codebooks 0..11, so the
 * previous AU can be decoded in isolation to recover its right tail. */
typedef struct cats_aac__time_measure_v1729 {
  cats_aac__decoder history;
  double ideal_tail[8][1024];
  const cats_aac__time_context_v1729 *context;
} cats_aac__time_measure_v1729;
typedef struct cats_aac__time_cost_v1729 {
  double pcm, tail;
} cats_aac__time_cost_v1729;
static inline int cats_aac__time_prepare_v1729(cats_aac__time_measure_v1729 *m, cats_aac__decoder *d, const cats_aac__time_context_v1729 *ctx, const double spec[8][1024], unsigned ch, unsigned seq)
{
  float pcm[8192];
  double pd[8192];
  m->context = ctx;
  if (ctx->prior_bytes) {
    if (cats_aac__read_au_f32(d, ctx->prior, ctx->prior_bytes, pcm) || d->layout.ch != ch || d->stats.pns_bands)return -1;
  }
  m->history = *d;
  if (ctx->tail_frames) {
    for (unsigned k = 0; k < ch; k++) {
      cats_aac__dec_ch c;
      memset(&c, 0, sizeof(c));
      c.info.seq = ch >= 6 && k == 3 ? 0 : seq;
      c.info.nw = c.info.seq == 2 ? 8u : 1u;
      c.info.bins = 1024u / c.info.nw;
      memcpy(c.spec, spec[k], sizeof(c.spec));
      if (cats_aac__synth(d, &c, k, pd, ch))return -1;
      memcpy(m->ideal_tail[k], d->overlap[k], sizeof(m->ideal_tail[k]));
    }
  }
  *d = m->history;
  return 0;
}
static inline double cats_aac__time_score_v1729(cats_aac__time_measure_v1729 *m, cats_aac__decoder *d, const uint8_t *src, size_t n, unsigned ch, cats_aac__time_cost_v1729 *cost)
{
  float pcm[8192];
  const cats_aac__time_context_v1729 *ctx = m->context;
  *d = m->history;
  cost->pcm = cost->tail = 0;
  if (cats_aac__read_au_f32(d, src, n, pcm) || d->layout.ch != ch || d->stats.pns_bands)return HUGE_VAL;
  for (unsigned i = 0; i < ctx->pcm_frames * ch; i++) {
    double orig = ctx->high ? ((const double*)ctx->target)[i] : ((const int16_t*)ctx->target)[i];
    double e = orig / 32768.0 - (double)pcm[i];
    cost->pcm += e * e;
  }
  for (unsigned k = 0; k < ch; k++)for (unsigned i = 0; i < ctx->tail_frames; i++) {
      double e = (m->ideal_tail[k][i] - d->overlap[k][i]) / 32768.0;
      cost->tail += e * e;
    }
  return cost->pcm + cost->tail;
}
static inline double cats_aac__refine_score_v1729(cats_aac__time_measure_v1729 *m, cats_aac__decoder *d, const uint8_t *src, size_t n, const double spec[8][1024], unsigned ch, cats_aac__time_cost_v1729 *cost)
{
  return m ? cats_aac__time_score_v1729(m, d, src, n, ch, cost) : cats_aac__tns_score(d, src, n, spec, ch);
}
static inline void cats_aac__refine_candidate_v1729(cats_aac__time_measure_v1729 *m, cats_aac__decoder *d, const uint8_t *src, size_t n, const double spec[8][1024], unsigned ch, uint8_t *dst, size_t *bestn, double *best, unsigned *filters, cats_aac_refinement_v1728 *report)
{
  cats_aac__time_cost_v1729 cost = {0, 0};
  double e = cats_aac__refine_score_v1729(m, d, src, n, spec, ch, &cost);
  /* Require actual current PCM error to be non-increasing as well as the
   * combined current/tail objective. Future PCM is not yet determined. */
  if ((!m || cost.pcm <= report->selected_pcm_sse) && (e < *best || (e == *best && n < *bestn))) {
    *best = e;
    *bestn = n;
    memcpy(dst, src, n);
    report->accepted++;
    *filters = 0;
    if (m) {
      report->selected_pcm_sse = cost.pcm;
      report->selected_tail_sse = cost.tail;
    }
  }
}
/* v1728: unweighted spectral R/D alternatives at three gain anchors.
 * Evaluate every fitting candidate after normative inverse quantization,
 * M/S and TNS. The old selected AU is the fallback. No new private syntax.
 * Exactly 3*(1+10) extra encode attempts at most; no overlap history is
 * touched by the spectral decoder. SSE is in the encoder's MDCT units. */
static inline size_t cats_aac__stream_spectrum_refine_v1728(const double spec[8][1024], double peak, unsigned ch, unsigned fi, unsigned mode, unsigned seq, size_t budget, uint8_t *dst, unsigned *gain_out, unsigned *filters, unsigned policy, cats_aac_refinement_v1728 *report, const cats_aac__time_context_v1729 *ctx)
{
  size_t original = cats_aac__stream_spectrum_v1691(spec, peak, ch, fi, mode, seq, budget, dst, gain_out, filters);
  if (!original || !policy)return original;
  size_t cap = (policy == 1 || policy == 3) ? original : budget - 7u, bestn = original;
  report->baseline_bytes = original + 7u;
  report->byte_cap = cap + 7u;
  cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d));
  if (!d) {
    report->fallback = 1;
    return original;
  }
  if (cats_aac__decoder_init(d, fi, ch >= 7 ? 0 : ch)) {
    free(d);
    report->fallback = 1;
    return original;
  }
  cats_aac__time_measure_v1729 *tm = NULL;
  cats_aac__time_cost_v1729 cost = {0, 0};
  if (policy >= 3) {
    report->metric = 1;
    report->pcm_frames = ctx->pcm_frames;
    report->tail_frames = ctx->tail_frames;
    tm = (cats_aac__time_measure_v1729*)malloc(sizeof(*tm));
    if (!tm || cats_aac__time_prepare_v1729(tm, d, ctx, spec, ch, seq)) {
      free(tm);
      free(d);
      report->fallback = 1;
      return original;
    }
  }
  double best = cats_aac__refine_score_v1729(tm, d, dst, original, spec, ch, &cost);
  if (!isfinite(best)) {
    free(tm);
    free(d);
    report->fallback = 1;
    return original;
  }
  report->baseline_sse = report->selected_sse = best;
  report->baseline_pcm_sse = report->selected_pcm_sse = cost.pcm;
  report->baseline_tail_sse = report->selected_tail_sse = cost.tail;
  if (best == 0) {
    free(tm);
    free(d);
    return original;
  }
  cats_aac__rd_plan *p = (cats_aac__rd_plan*)malloc(sizeof(*p));
  if (!p) {
    free(tm);
    free(d);
    report->fallback = 1;
    return original;
  }
  uint8_t scratch[8192];
  const int shifts[3] = {0, -4, 4};
  unsigned used[3], nu = 0;
  for (unsigned a = 0; a < 3; a++) {
    int g = (int) * gain_out + shifts[a];
    if (g < 0)g = 0;
    if (g > 255)g = 255;
    unsigned seen = 0;
    for (unsigned k = 0; k < nu; k++)seen |= used[k] == (unsigned)g;
    if (seen)continue;
    used[nu++] = (unsigned)g;
    size_t n = cats_aac__raw_enhanced(scratch, cap, spec, ch, fi, (unsigned)g, seq, NULL);
    report->trials++;
    if (n)cats_aac__refine_candidate_v1729(tm, d, scratch, n, spec, ch, dst, &bestn, &best, filters, report);
    cats_aac__rd_prepare(p, spec, ch, fi, (unsigned)g, seq);
    /* Replace masking-proxy costs with the physical per-channel squared
     * error. M/S bands have already received the required factor of two. */
    p->lambda_max = 0;
    for (unsigned j = 0; j < p->n; j++) {
      cats_aac__rd_element *el = p->el + j;
      for (unsigned w = 0; w < el->nw; w += el->lengths[w])for (unsigned c = 0; c < el->channels; c++)for (unsigned k = 0; k < el->max; k++)for (unsigned x = 0; x < CATS_AAC__RD_N; x++) {
              cats_aac__rd_candidate *v = &el->g[w].choices[c][k][x];
              v->weighted = v->error;
              if (v->error > p->lambda_max)p->lambda_max = v->error;
            }
    }
    if (p->lambda_max <= 0)continue;
    double lo = -32.0, hi = 1.0;
    for (unsigned t = 0; t < 10; t++) {
      double exponent = t == 0 ? lo : t == 1 ? hi : (lo + hi) * 0.5;
      double weighted, raw;
      size_t nonuniform, changes;
      n = cats_aac__rd_write(p, scratch, cap, t == 0 ? 0.0 : p->lambda_max * exp2(exponent), &weighted, &raw, NULL, &nonuniform, &changes);
      report->trials++;
      if (n)cats_aac__refine_candidate_v1729(tm, d, scratch, n, spec, ch, dst, &bestn, &best, filters, report);
      if (t >= 2) {
        if (n)hi = exponent;
        else lo = exponent;
      }
    }
  }
  report->selected_sse = best;
  free(p);
  free(tm);
  free(d);
  return bestn;
}
/* The full-budget candidate is always available as a fallback. Only
 * reduce its size when both measured current-block and tail-proxy SNR
 * targets are met. Try three smaller caps, each based on the ACTUAL full
 * candidate length, not the available credit. Reuse the MDCT and committed
 * overlap. No output state is touched until the caller commits the AU. */
static inline int cats_aac__quality_met_v1760(cats_aac__time_cost_v1729 c, double pe, double te, double ratio)
{
  return isfinite(c.pcm) && isfinite(c.tail) && c.pcm <= pe * ratio && c.tail <= te * ratio;
}
static inline size_t cats_aac__quality_spectrum_v1760(const double spec[8][1024], double peak, unsigned ch, unsigned fi, unsigned mode, unsigned seq, size_t budget, uint8_t *dst, unsigned *gain_out, unsigned *filters, unsigned policy, cats_aac_refinement_v1728 *report, const cats_aac__time_context_v1729 *ctx, unsigned target, cats_aac_quality_v1760 *q)
{
  size_t n = cats_aac__stream_spectrum_refine_v1728(spec, peak, ch, fi, mode, seq, budget, dst, gain_out, filters, policy, report, ctx);
  if (!n || !target)return n;
  q->target_snr_db = target;
  q->baseline_bytes = q->selected_bytes = n + 7u;
  q->selected_cap = budget;
  cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d));
  cats_aac__time_measure_v1729 *tm = (cats_aac__time_measure_v1729*)malloc(sizeof(*tm));
  if (!d || !tm || cats_aac__decoder_init(d, fi, ch >= 7 ? 0 : ch) || cats_aac__time_prepare_v1729(tm, d, ctx, spec, ch, seq)) {
    free(tm);
    free(d);
    q->fallback = 1;
    return n;
  }
  cats_aac__time_cost_v1729 base = {0, 0};
  double err = cats_aac__time_score_v1729(tm, d, dst, n, ch, &base);
  if (!isfinite(err)) {
    free(tm);
    free(d);
    q->fallback = 1;
    return n;
  }
  for (unsigned i = 0; i < ctx->pcm_frames * ch; i++) {
    double x = (ctx->high ? ((const double*)ctx->target)[i] : ((const int16_t*)ctx->target)[i]) / 32768.0;
    q->pcm_energy += x * x;
  }
  for (unsigned k = 0; k < ch; k++)for (unsigned i = 0; i < ctx->tail_frames; i++) {
      double x = tm->ideal_tail[k][i] / 32768.0;
      q->tail_energy += x * x;
    }
  q->measured = 1;
  q->baseline_pcm_sse = q->selected_pcm_sse = base.pcm;
  q->baseline_tail_sse = q->selected_tail_sse = base.tail;
  double ratio = pow(10.0, -(double)target / 10.0);
  q->target_met = (unsigned)cats_aac__quality_met_v1760(base, q->pcm_energy, q->tail_energy, ratio);
  if (q->target_met) {
    size_t minimum = cats_aac__rate_minimum(ch, fi), last_cap = 0;
    uint8_t scratch[8192];
    for (unsigned step = 1; step <= 3; step++) {
      size_t cap = q->baseline_bytes * step / 4u;
      if (cap < minimum)cap = minimum;
      if (cap == last_cap)continue;
      last_cap = cap;
      /* Later caps might still encode fewer actual bytes; do not assume
       * quantizer size/quality is monotone. */
      if (cap >= q->baseline_bytes || cap < 8u)continue;
      unsigned g = 0, f = 0;
      cats_aac_refinement_v1728 r;
      memset(&r, 0, sizeof(r));
      q->trials++;
      size_t z = cats_aac__stream_spectrum_refine_v1728(spec, peak, ch, fi, mode, seq, cap, scratch, &g, &f, policy, &r, ctx);
      if (!z || z + 7u > cap)continue;
      cats_aac__time_cost_v1729 cost = {0, 0};
      if (!isfinite(cats_aac__time_score_v1729(tm, d, scratch, z, ch, &cost)) || !cats_aac__quality_met_v1760(cost, q->pcm_energy, q->tail_energy, ratio))continue;
      q->fitting++;
      if (z < n) {
        n = z;
        memcpy(dst, scratch, z);
        *gain_out = g;
        *filters = f;
        *report = r;
        q->selected_bytes = z + 7u;
        q->selected_cap = cap;
        q->selected_pcm_sse = cost.pcm;
        q->selected_tail_sse = cost.tail;
      }
    }
  }
  free(tm);
  free(d);
  return n;
}
static inline size_t cats_aac__stream_au_v1638(const int16_t *blocks, unsigned ch, unsigned fi, unsigned mode, unsigned seq, unsigned rate, size_t budget, uint8_t *dst, unsigned *gain_out, unsigned *filters, unsigned policy, cats_aac_refinement_v1728 *report, const cats_aac__time_context_v1729 *ctx, unsigned target, cats_aac_quality_v1760 *quality)
{
  double win[2048], startwin[2048], stopwin[2048], spec[8][1024];
  for (unsigned i = 0; i < 2048; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 2048.0);
  for (unsigned i = 0; i < 2048; i++)startwin[i] = i < 1024 ? win[i] : i < 1472 ? 1.0 : i < 1600 ? sin(3.14159265358979323846 * (i - 1472 + 128.5) / 256.0) : 0.0;
  for (unsigned i = 0; i < 2048; i++)stopwin[i] = startwin[2047 - i];
  double peak = 0;
  for (unsigned k = 0; k < ch; k++) {
    unsigned qseq = ch >= 6 && k == 3 ? 0 : seq;
    if (qseq == 2)cats_aac__short_mdct(blocks, 3072, ch, k, 1, spec[k]);
    else cats_aac__mdct(blocks, 3072, ch, k, 1, qseq == 1 ? startwin : qseq == 3 ? stopwin : win, spec[k]);
    for (unsigned i = 0; i < 1024; i++) {
      if (ch >= 6 && k == 3 && (2.0 * i + 1.0) * rate > 491520.0)spec[k][i] = 0;
      double a = fabs(spec[k][i]);
      if (a > peak)peak = a;
    }
  }
  return cats_aac__quality_spectrum_v1760((const double (*)[1024])spec, peak, ch, fi, mode, seq, budget, dst, gain_out, filters, policy, report, ctx, target, quality);
}
/* Return 0 on accepted input or output, -1 for invalid arguments, -3 for
 * insufficient budget/capacity or encoding failure. First push buffers a
 * block and reports bytes=0; later calls produce exactly one AU. Metadata
 * describes the coded timeline (includes priming), not a container edit list.
 * ADTS/LOAS have no standard per-file gapless trim field; use the metadata
 * to trim 1024 priming samples and final end_padding externally. */
static inline int cats_aac_stream_push_v1638(cats_aac_stream_v1638 *s, const int16_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_stream_packet_v1638 *meta)
{
  if (!s || s->magic != CATS_AAC_STREAM_MAGIC_V1638 || !meta || !out || s->done || end > 1u || frames > 1024u ||
      (frames && !pcm) || (!end && frames != 1024u) || (s->eof && (!end || frames)) || (!s->input_blocks && !frames) ||
      s->input_frames > UINT64_MAX - 2048u-frames || (request && request < s->minimum))return -1;
  unsigned ch = s->config.codec.channels;
  size_t block = 1024u * ch, blockbytes = block * sizeof(int16_t);
  cats_aac_stream_packet_v1638 m;
  memset(&m, 0, sizeof(m));
  m.consumed_frames = (unsigned)frames;
  m.priming_samples = 1024;
  m.total_source_frames = s->input_frames + frames;
  m.credit_bytes = s->credit;
  m.adts_total_bytes = s->adts_bytes;
  if (!s->input_blocks) {
    memset(s->current, 0, blockbytes);
    memcpy(s->current, pcm, frames * ch * sizeof(int16_t));
    s->input_frames = frames;
    s->input_blocks = 1;
    s->eof = end;
    *meta = m;
    return 0;
  }
  uint64_t blocks_count = s->input_blocks + (frames != 0);
  unsigned eof = s->eof || end;
  if (s->aus >= UINT64_MAX / 1024u-1u || s->adts_bytes > UINT64_MAX - CATS_AAC_STREAM_MAX_PACKET_V1638)return -1;
  if (eof && s->aus >= blocks_count + 1u)return -1;
  uint64_t tokens = (uint64_t)s->config.codec.bitrate * 1024u+s->remainder;
  unsigned denom = 8u * s->config.codec.sample_rate, grant = (unsigned)(tokens / denom), remainder = (unsigned)(tokens % denom);
  unsigned balance = grant + s->credit, limit = balance < s->maximum ? balance : s->maximum;
  if (request && limit > request)limit = request;
  if (limit < s->minimum)return -3;
  int16_t view[3u * 1024u * 8u];
  memcpy(view, s->prev, blockbytes);
  memcpy(view + block, s->current, blockbytes);
  memset(view + 2u * block, 0, blockbytes);
  if (frames)memcpy(view + 2u * block, pcm, frames * ch * sizeof(int16_t));
  unsigned next = (unsigned)cats_aac__attack(view, 3072, ch, 2), seq = s->seq == 1 ? 2u : s->seq == 2 ? (s->want || next ? 2u : 3u) : next ? 1u : 0u;
  uint8_t adts[8192], latm[CATS_AAC_STREAM_MAX_PACKET_V1638];
  cats_aac__time_context_v1729 ctx = {s->refinement_prior, s->refinement_prior_bytes, view, 0u,
                                      s->aus ? cats_aac__valid_block_v1729((s->aus - 1u) * 1024u, m.total_source_frames) : 0u,
                                      cats_aac__valid_block_v1729(s->aus * 1024u, m.total_source_frames)
                                     };
  size_t n = cats_aac__stream_au_v1638(view, ch, s->fi, s->config.mode, seq, s->config.codec.sample_rate, limit, adts + 7, &m.baseline_gain, &m.tns_filters, s->refinement_policy, &m.refinement, &ctx, s->quality_snr_db, &m.quality);
  if (!n || n + 7u > limit)return -3;
  n += 7u;
  unsigned cfg = ch >= 7 ? 0 : ch;
  cats_aac__adts(adts, s->fi, cfg, (unsigned)n);
  size_t z = n;
  const uint8_t *src = adts;
  if (s->config.container) {
    int config = !s->aus || (s->config.config_interval && s->aus % s->config.config_interval == 0);
    z = cats_aac__stream_loas_v1638(adts, n, s->fi, cfg, config, latm);
    if (!z)return -3;
    src = latm;
  }
  if (z > cap)return -3;
  m.index = s->aus;
  m.start_sample = s->aus * 1024u;
  m.bytes = z;
  m.adts_bytes = n;
  m.cap_bytes = limit;
  m.window_sequence = seq;
  m.adts_total_bytes = s->adts_bytes + n;
  m.credit_bytes = balance - (unsigned)n;
  if (m.credit_bytes > s->config.credit_bytes)m.credit_bytes = s->config.credit_bytes;
  m.final_packet = eof && s->aus == blocks_count;
  if (m.final_packet)m.end_padding = (unsigned)((blocks_count * 1024u) - m.total_source_frames);
  if (n - 7u > sizeof(s->refinement_prior))return -3;
  /* Publication point: no subsequent fallible work. */
  memcpy(s->refinement_prior, adts + 7, n - 7u);
  s->refinement_prior_bytes = n - 7u;
  memcpy(out, src, z);
  memcpy(s->prev, s->current, blockbytes);
  memcpy(s->current, view + 2u * block, blockbytes);
  s->input_frames = m.total_source_frames;
  s->input_blocks = blocks_count;
  s->aus++;
  s->adts_bytes = m.adts_total_bytes;
  s->seq = seq;
  s->want = next;
  s->eof = eof;
  s->done = m.final_packet;
  s->credit = m.credit_bytes;
  s->remainder = remainder;
  *meta = m;
  return 0;
}

/* v1639: incremental AAC-LC -> fragmented ISO BMFF. This is an encoder
 * frontend, not a subprocess or an external muxer. Bounded fragments, one
 * track, one sample description, no seek/patch requirement. The caller must
 * keep state, PCM, output and metadata disjoint. */
#define CATS_AAC_FMP4_MAX_AUS_V1639 64u
#define CATS_AAC_FMP4_MAX_RAW_V1639 (768u*8u)
#define CATS_AAC_FMP4_MAX_PAYLOAD_V1639 (CATS_AAC_FMP4_MAX_AUS_V1639*CATS_AAC_FMP4_MAX_RAW_V1639)
#define CATS_AAC_FMP4_MAX_OUTPUT_V1639 (CATS_AAC_FMP4_MAX_PAYLOAD_V1639+4096u+1024u)
#define CATS_AAC_FMP4_MAGIC_V1639 UINT32_C(0x41414339)
typedef struct cats_aac_fmp4_config_v1639 {
  cats_aac_stream_config_v1638 encoder; /* container must be ADTS (0) */
  unsigned fragment_aus; /* 1..64 */
  uint64_t source_frames; /* 0 unknown; otherwise exact frames per channel */
} cats_aac_fmp4_config_v1639;
typedef struct cats_aac_fmp4_packet_v1639 {
  cats_aac_stream_packet_v1638 audio; /* internal ADTS-equivalent accounting */
  size_t bytes, init_bytes, fragment_bytes;
  uint64_t fragment_start_sample, total_bytes;
  unsigned fragment_sequence, fragment_aus;
} cats_aac_fmp4_packet_v1639;
typedef struct cats_aac_fmp4_stream_v1639 {
  cats_aac_stream_v1638 encoder;
  uint32_t magic;
  unsigned fragment_aus, queued, sequence, initialized;
  uint64_t source_frames, total_bytes;
  size_t payload_bytes;
  unsigned sizes[CATS_AAC_FMP4_MAX_AUS_V1639];
  uint8_t payload[CATS_AAC_FMP4_MAX_PAYLOAD_V1639];
} cats_aac_fmp4_stream_v1639;
static inline int cats_aac_fmp4_init_v1639(cats_aac_fmp4_stream_v1639 *s, const cats_aac_fmp4_config_v1639 *c)
{
  if (!s || !c || c->encoder.container || !c->fragment_aus || c->fragment_aus > CATS_AAC_FMP4_MAX_AUS_V1639 || c->source_frames > UINT64_MAX - 2048u)return -1;
  cats_aac_stream_v1638 e;
  if (cats_aac_stream_init_v1638(&e, &c->encoder))return -1;
  memset(s, 0, sizeof(*s));
  s->encoder = e;
  s->fragment_aus = c->fragment_aus;
  s->source_frames = c->source_frames;
  s->magic = CATS_AAC_FMP4_MAGIC_V1639;
  return 0;
}
static inline unsigned cats_aac_fmp4_input_capacity_v1639(const cats_aac_fmp4_stream_v1639 *s)
{
  return s && s->magic == CATS_AAC_FMP4_MAGIC_V1639 ? cats_aac_stream_input_capacity_v1638(&s->encoder) : 0;
}
static inline int cats_aac_fmp4_set_bitrate_v1639(cats_aac_fmp4_stream_v1639 *s, unsigned bitrate)
{
  return s && s->magic == CATS_AAC_FMP4_MAGIC_V1639 ? cats_aac_stream_set_bitrate_v1638(&s->encoder, bitrate) : -1;
}
/* ISO BMFF initialization: empty sample tables, mvex/trex, a version-1
 * edit starting after the 1024-sample encoder priming. Zero edit duration
 * means the edit spans subsequent media fragments (unknown source length). */
static inline size_t cats_aac__fmp4_init_ex_v1640(uint8_t *dst, size_t cap, const uint8_t *asc, size_t asc_n, unsigned rate, unsigned ch, unsigned max_au, uint64_t frames, unsigned au_samples, unsigned priming)
{
  cats_aac__mp4_writer w = {dst, 0, cap, 0};
  size_t b = cats_aac__mp4_box(&w, "ftyp");
  cats_aac__mp4_put(&w, "iso6", 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_put(&w, "iso6isommp41", 12);
  cats_aac__mp4_end(&w, b);
  size_t moov = cats_aac__mp4_box(&w, "moov");
  b = cats_aac__mp4_box(&w, "mvhd");
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_be(&w, rate, 4);
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 65536, 4);
  cats_aac__mp4_be(&w, 256, 2);
  cats_aac__mp4_put(&w, NULL, 10);
  cats_aac__mp4_matrix(&w);
  cats_aac__mp4_put(&w, NULL, 24);
  cats_aac__mp4_be(&w, 2, 4);
  cats_aac__mp4_end(&w, b);
  size_t trak = cats_aac__mp4_box(&w, "trak");
  b = cats_aac__mp4_box(&w, "tkhd");
  cats_aac__mp4_be(&w, 7, 4);
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_put(&w, NULL, 4);
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_be(&w, 256, 2);
  cats_aac__mp4_put(&w, NULL, 2);
  cats_aac__mp4_matrix(&w);
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_end(&w, b);
  size_t edts = cats_aac__mp4_box(&w, "edts");
  b = cats_aac__mp4_box(&w, "elst");
  cats_aac__mp4_be(&w, 0x01000000u, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_be(&w, frames, 8);
  cats_aac__mp4_be(&w, priming, 8);
  cats_aac__mp4_be(&w, 65536, 4);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, edts);
  size_t mdia = cats_aac__mp4_box(&w, "mdia");
  b = cats_aac__mp4_box(&w, "mdhd");
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_be(&w, rate, 4);
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 0x55c4, 2);
  cats_aac__mp4_be(&w, 0, 2);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "hdlr");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_put(&w, "soun", 4);
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_put(&w, "cats AAC", 9);
  cats_aac__mp4_end(&w, b);
  size_t minf = cats_aac__mp4_box(&w, "minf");
  b = cats_aac__mp4_box(&w, "smhd");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_end(&w, b);
  size_t dinf = cats_aac__mp4_box(&w, "dinf"), dref = cats_aac__mp4_box(&w, "dref");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  b = cats_aac__mp4_box(&w, "url ");
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, dref);
  cats_aac__mp4_end(&w, dinf);
  size_t stbl = cats_aac__mp4_box(&w, "stbl"), stsd = cats_aac__mp4_box(&w, "stsd");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  size_t entry = cats_aac__mp4_box(&w, "mp4a");
  cats_aac__mp4_put(&w, NULL, 6);
  cats_aac__mp4_be(&w, 1, 2);
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_be(&w, ch, 2);
  cats_aac__mp4_be(&w, 16, 2);
  cats_aac__mp4_put(&w, NULL, 4);
  cats_aac__mp4_be(&w, (rate <= 65535u ? rate : rate / 2u) << 16, 4); /* ASC is definitive at high rates. */
  b = cats_aac__mp4_box(&w, "esds");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_desc(&w, 3, (unsigned)(3 + 5 + 13 + 5 + asc_n + 6));
  cats_aac__mp4_be(&w, 1, 2);
  cats_aac__mp4_be(&w, 0, 1);
  cats_aac__mp4_desc(&w, 4, (unsigned)(13 + 5 + asc_n));
  cats_aac__mp4_be(&w, 0x40, 1);
  cats_aac__mp4_be(&w, 0x15, 1);
  cats_aac__mp4_be(&w, max_au, 3);
  cats_aac__mp4_be(&w, (uint64_t)max_au * 8u * rate / au_samples, 4);
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_desc(&w, 5, (unsigned)asc_n);
  cats_aac__mp4_put(&w, asc, asc_n);
  cats_aac__mp4_desc(&w, 6, 1);
  cats_aac__mp4_be(&w, 2, 1);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, entry);
  cats_aac__mp4_end(&w, stsd);
  b = cats_aac__mp4_box(&w, "stts");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "stsc");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "stsz");
  cats_aac__mp4_put(&w, NULL, 12);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "stco");
  cats_aac__mp4_put(&w, NULL, 8);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, stbl);
  cats_aac__mp4_end(&w, minf);
  cats_aac__mp4_end(&w, mdia);
  cats_aac__mp4_end(&w, trak);
  size_t mvex = cats_aac__mp4_box(&w, "mvex");
  b = cats_aac__mp4_box(&w, "trex");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_be(&w, au_samples, 4);
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, 0x02000000u, 4);
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, mvex);
  cats_aac__mp4_end(&w, moov);
  return w.bad ? 0 : w.n;
}
static inline size_t cats_aac__fmp4_init_v1639(uint8_t *dst, size_t cap, const uint8_t *asc, size_t asc_n, unsigned rate, unsigned ch, unsigned max_au, uint64_t frames)
{
  return cats_aac__fmp4_init_ex_v1640(dst, cap, asc, asc_n, rate, ch, max_au, frames, 1024u, 1024u);
}
/* Write one moof plus the mdat header, all offsets relative to moof.
 * Each AAC AU has 1024 coded samples; only the last presentation duration
 * is shortened to exclude end padding. No 32-bit timeline/offset limit. */
static inline size_t cats_aac__fmp4_fragment_ex_v1640(uint8_t *dst, size_t cap, unsigned sequence, uint64_t start, const unsigned *sizes, unsigned count, unsigned last_size, unsigned last_duration, size_t payload, unsigned au_samples)
{
  cats_aac__mp4_writer w = {dst, 0, cap, 0};
  size_t moof = cats_aac__mp4_box(&w, "moof"), b = cats_aac__mp4_box(&w, "mfhd");
  cats_aac__mp4_be(&w, 0, 4);
  cats_aac__mp4_be(&w, sequence, 4);
  cats_aac__mp4_end(&w, b);
  size_t traf = cats_aac__mp4_box(&w, "traf");
  b = cats_aac__mp4_box(&w, "tfhd");
  cats_aac__mp4_be(&w, 0x00020000u, 4);
  cats_aac__mp4_be(&w, 1, 4);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "tfdt");
  cats_aac__mp4_be(&w, 0x01000000u, 4);
  cats_aac__mp4_be(&w, start, 8);
  cats_aac__mp4_end(&w, b);
  b = cats_aac__mp4_box(&w, "trun");
  cats_aac__mp4_be(&w, 0x00000301u, 4);
  cats_aac__mp4_be(&w, count, 4);
  size_t offset = w.n;
  cats_aac__mp4_be(&w, 0, 4);
  for (unsigned i = 0; i < count; i++) {
    cats_aac__mp4_be(&w, i + 1u == count ? last_duration : au_samples, 4);
    cats_aac__mp4_be(&w, i + 1u == count ? last_size : sizes[i], 4);
  }
  cats_aac__mp4_end(&w, b);
  cats_aac__mp4_end(&w, traf);
  cats_aac__mp4_end(&w, moof);
  if (w.bad || w.n > INT32_MAX - 8u || payload > UINT32_MAX - 8u)return 0;
  uint32_t v = (uint32_t)(w.n + 8u);
  for (unsigned i = 0; i < 4; i++)dst[offset + i] = (uint8_t)(v >> (24 - 8 * i));
  cats_aac__mp4_be(&w, payload + 8u, 4);
  cats_aac__mp4_put(&w, "mdat", 4);
  return w.bad ? 0 : w.n;
}
static inline size_t cats_aac__fmp4_fragment_v1639(uint8_t *dst, size_t cap, unsigned sequence, uint64_t start, const unsigned *sizes, unsigned count, unsigned last_size, unsigned last_duration, size_t payload)
{
  return cats_aac__fmp4_fragment_ex_v1640(dst, cap, sequence, start, sizes, count, last_size, last_duration, payload, 1024u);
}
/* Same PCM push/drain semantics as v1638. May return an initialization
 * segment, a complete fragment, both, or zero bytes. On any rejection all
 * caller-visible state, metadata and destination bytes are unchanged. */
static inline int cats_aac_fmp4_push_v1639(cats_aac_fmp4_stream_v1639 *s, const int16_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_fmp4_packet_v1639 *meta)
{
  if (!s || s->magic != CATS_AAC_FMP4_MAGIC_V1639 || !out || !meta || frames > 1024u || s->encoder.input_frames > UINT64_MAX - frames)return -1;
  uint64_t next = s->encoder.input_frames + frames;
  if (s->source_frames && (next > s->source_frames || (end && next != s->source_frames)))return -1;
  cats_aac_stream_v1638 e = s->encoder;
  uint8_t adts[CATS_AAC_STREAM_MAX_PACKET_V1638];
  cats_aac_fmp4_packet_v1639 m;
  memset(&m, 0, sizeof(m));
  int rc = cats_aac_stream_push_v1638(&e, pcm, frames, end, request, adts, sizeof(adts), &m.audio);
  if (rc)return rc;
  m.total_bytes = s->total_bytes;
  if (!m.audio.bytes) {
    s->encoder = e;
    *meta = m;
    return 0;
  }
  if (m.audio.bytes <= 7u || m.audio.bytes - 7u > CATS_AAC_FMP4_MAX_RAW_V1639)return -3;
  size_t n = m.audio.bytes - 7u;
  unsigned count = s->queued + 1u, emit = count == s->fragment_aus || m.audio.final_packet;
  uint8_t init[4096], head[1024];
  size_t ni = 0, nh = 0, payload = s->payload_bytes + n;
  if (!s->initialized) {
    uint8_t asc[1024];
    size_t an = 0;
    unsigned rate, ch;
    if (cats_aac_adts_config(adts, m.audio.bytes, asc, sizeof(asc), &an, &rate, &ch) || rate != e.config.codec.sample_rate || ch != e.config.codec.channels)return -3;
    ni = cats_aac__fmp4_init_v1639(init, sizeof(init), asc, an, rate, ch, e.maximum - 7u, s->source_frames);
    if (!ni)return -3;
  }
  if (emit) {
    if (s->sequence == UINT32_MAX || m.audio.index < s->queued || m.audio.end_padding >= 1024u)return -3;
    m.fragment_sequence = s->sequence + 1u;
    m.fragment_aus = count;
    m.fragment_start_sample = (m.audio.index - s->queued) * 1024u;
    nh = cats_aac__fmp4_fragment_v1639(head, sizeof(head), m.fragment_sequence, m.fragment_start_sample, s->sizes, count, (unsigned)n, 1024u-m.audio.end_padding, payload);
    if (!nh)return -3;
    m.fragment_bytes = nh + payload;
  }
  m.init_bytes = ni;
  m.bytes = ni + m.fragment_bytes;
  if (m.bytes > cap || s->total_bytes > UINT64_MAX - m.bytes || payload > sizeof(s->payload))return -3;
  /* Publication point, only bounded copies remain. */
  if (ni)memcpy(out, init, ni);
  if (emit) {
    memcpy(out + ni, head, nh);
    memcpy(out + ni + nh, s->payload, s->payload_bytes);
    memcpy(out + ni + nh + s->payload_bytes, adts + 7, n);
    s->queued = 0;
    s->payload_bytes = 0;
    s->sequence = m.fragment_sequence;
  } else {
    memcpy(s->payload + s->payload_bytes, adts + 7, n);
    s->sizes[s->queued] = (unsigned)n;
    s->queued = count;
    s->payload_bytes = payload;
  }
  s->initialized = 1;
  s->encoder = e;
  s->total_bytes += m.bytes;
  m.total_bytes = s->total_bytes;
  *meta = m;
  return 0;
}


/* v1640: bounded-input HE-AAC v1/v2 streaming. Each AU uses a four-block
 * sliding source view; a full lookahead block covers the symmetric FIR and
 * PS overlap-add. Reuse the existing LC/SBR/PS native algorithms, including
 * the 3010-output-sample priming and two drain AUs. No external SDK.
 * All state, PCM, packet, and metadata objects must be disjoint. */
#define CATS_AAC_HE_STREAM_MAGIC_V1640 UINT32_C(0x41414340)
#define CATS_AAC_HE_STREAM_BLOCK_V1640 2048u
#define CATS_AAC_HE_STREAM_MAX_PACKET_V1640 2048u
#define CATS_AAC_HE_STREAM_PRIMING_V1640 3010u
typedef struct cats_aac_he_stream_config_v1640 {
  cats_aac_config codec; /* full output rate, input channels (v2 requires 2) */
  cats_aac_he_options he;
  cats_aac_ps_options ps; /* ignored for v1 */
  unsigned profile; /* 1 HE-AAC, 2 HE-AACv2 */
  unsigned container; /* 0 ADTS, 1 LOAS/LATM */
  unsigned config_interval; /* 0 first only */
  unsigned fractional; /* 0 legacy floor, 1 fractional byte clock */
  unsigned credit_bytes; /* max unused ADTS bytes carried forward */
} cats_aac_he_stream_config_v1640;
/* v1761: measured LC-core candidate selection, without changing SBR/PS. */
typedef struct cats_aac_he_core_report_v1761 {
  double spectral_energy, baseline_sse, selected_sse;
  unsigned policy, measured, trials, fitting, accepted, fallback, selected_kind;
  unsigned baseline_core_bytes, selected_core_bytes, baseline_adts_bytes, selected_adts_bytes;
} cats_aac_he_core_report_v1761;
typedef struct cats_aac_he_stream_packet_v1640 {
  uint64_t index, start_sample, total_source_frames, total_adts_bytes, total_bytes;
  size_t bytes, adts_bytes;
  unsigned consumed_frames, cap_bytes, credit_bytes, priming_samples, end_padding, final_packet;
  unsigned sbr_bytes, ps_bytes, ps_header, high_resolution, two_envelopes;
  unsigned ps_frequency_vectors, ps_time_vectors;
  cats_aac_he_core_report_v1761 core;
  cats_aac_he_sbr_report_v1777 sbr;
} cats_aac_he_stream_packet_v1640;
typedef struct cats_aac_he_stream_v1640 {
  cats_aac_he_stream_config_v1640 config;
  cats_aac__he_layout layout;
  cats_aac__ps_vector prior;
  uint64_t input_frames, input_blocks, aus, adts_bytes, total_bytes;
  unsigned magic, core_channels, maximum, eof, done, remainder, credit;
  int16_t ring[4][2048u * 2u];
  unsigned core_policy; /* 0 legacy; 1 same AU byte ceiling; 2 full available budget */
  unsigned sbr_policy; /* 0 legacy; 1 preserve LC budget; 2 reuse saved SBR bytes */
  cats_aac_he_sbr_history_v1777 sbr_history;
} cats_aac_he_stream_v1640;
static inline int cats_aac__he_stream_rate_v1640(const cats_aac_he_stream_v1640 *s, unsigned rate)
{
  uint64_t b = (uint64_t)rate * 2048u / (8u * s->config.codec.sample_rate);
  return b >= 32u && b <= s->maximum;
}
static inline int cats_aac_he_stream_init_v1640(cats_aac_he_stream_v1640 *s, const cats_aac_he_stream_config_v1640 *c)
{
  cats_aac_he_stream_v1640 t;
  memset(&t, 0, sizeof(t));
  if (!s || !c || c->profile < 1 || c->profile > 2 || c->codec.channels < 1||c->codec.channels > 2 ||
      (c->profile == 2 && (c->codec.channels != 2 || !cats_aac__ps_valid(&c->ps))) ||
      c->container > 1 || c->config_interval > 256 || c->fractional > 1 || c->credit_bytes > 256u * 1543u ||
      c->he.high_resolution > 2 || c->he.header_interval > 256 || c->he.harmonic > 1 || c->he.temporal > 2 ||
      cats_aac__he_layout_init(c->codec.sample_rate, &t.layout))return -1;
  t.config = *c;
  t.core_channels = c->profile == 2 ? 1 : c->codec.channels;
  t.maximum = 768u * t.core_channels + 7u;
  if (!cats_aac__he_stream_rate_v1640(&t, c->codec.bitrate))return -1;
  t.magic = CATS_AAC_HE_STREAM_MAGIC_V1640;
  *s = t;
  return 0;
}
static inline unsigned cats_aac_he_stream_input_capacity_v1640(const cats_aac_he_stream_v1640 *s)
{
  return s && s->magic == CATS_AAC_HE_STREAM_MAGIC_V1640 && !s->eof && !s->done ? 2048u : 0u;
}
static inline int cats_aac_he_stream_set_bitrate_v1640(cats_aac_he_stream_v1640 *s, unsigned rate)
{
  if (!s || s->magic != CATS_AAC_HE_STREAM_MAGIC_V1640 || s->eof || s->done || !cats_aac__he_stream_rate_v1640(s, rate))return -1;
  s->config.codec.bitrate = rate;
  return 0;
}
/* Optional encoder-only policy, changeable before EOF. The stream and
 * packet layouts grow; callers must recompile. Zero is bit-exact legacy. */
static inline int cats_aac_he_stream_set_core_policy_v1761(cats_aac_he_stream_v1640 *s, unsigned policy)
{
  if (!s || s->magic != CATS_AAC_HE_STREAM_MAGIC_V1640 || s->eof || s->done || policy > 2)return -1;
  s->core_policy = policy;
  return 0;
}
/* Opt-in; all stream copies (including fMP4) carry actual transmitted
 * SBR history. Disabling invalidates it; re-enable begins frequency-first. */
static inline int cats_aac_he_stream_set_sbr_policy_v1777(cats_aac_he_stream_v1640 *s, unsigned policy)
{
  if (!s || s->magic != CATS_AAC_HE_STREAM_MAGIC_V1640 || s->eof || s->done || policy > 2)return -1;
  if (!policy || !s->sbr_policy)memset(&s->sbr_history, 0, sizeof(s->sbr_history));
  s->sbr_policy = policy;
  return 0;
}
/* Score the actual serialized LC core after inverse quantization and
 * M/S. Include FIL overhead in the final comparison; the SBR/PS payload
 * is identical for all candidates. This is not full HE PCM distortion. */
static inline void cats_aac__he_core_candidate_v1761(cats_aac__decoder *d, const uint8_t *raw, size_t n, unsigned kind, const double spec[8][1024], unsigned ch, const uint8_t *sbr, size_t sn, size_t cap, uint8_t *best, size_t *bestn, cats_aac_he_core_report_v1761 *r)
{
  r->trials++;
  if (!n || n > cap || n > CATS_AAC_HE_STREAM_MAX_PACKET_V1640)return;
  uint8_t trial[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
  memcpy(trial, raw, n);
  size_t z = cats_aac__he_append(trial, n, cap, sbr, sn);
  if (!z || (r->policy == 1 && z + 7u > r->baseline_adts_bytes))return;
  double e = cats_aac__tns_score(d, raw, n, spec, ch);
  if (!isfinite(e))return;
  r->fitting++;
  if (e < r->selected_sse || (e == r->selected_sse && z < *bestn)) {
    memcpy(best, trial, z);
    *bestn = z;
    r->selected_sse = e;
    r->selected_kind = kind;
    r->selected_core_bytes = (unsigned)n;
    r->selected_adts_bytes = (unsigned)(z + 7u);
    r->accepted++;
  }
}
static inline size_t cats_aac__he_core_select_v1761(uint8_t *dst, size_t raw_n, size_t core_cap, size_t cap, const uint8_t *sbr, size_t sn, const double spec[8][1024], double peak, unsigned ch, unsigned fi, unsigned policy, cats_aac_he_core_report_v1761 *r)
{
  if (!raw_n || raw_n > core_cap || core_cap > cap || cap > CATS_AAC_HE_STREAM_MAX_PACKET_V1640)return 0;
  if (!policy)return cats_aac__he_append(dst, raw_n, cap, sbr, sn);
  uint8_t raw[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
  memcpy(raw, dst, raw_n);
  size_t bestn = cats_aac__he_append(dst, raw_n, cap, sbr, sn);
  if (!bestn)return 0;
  r->policy = policy;
  r->baseline_core_bytes = r->selected_core_bytes = (unsigned)raw_n;
  r->baseline_adts_bytes = r->selected_adts_bytes = (unsigned)(bestn + 7u);
  cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d));
  if (!d || cats_aac__decoder_init(d, fi, ch)) {
    free(d);
    r->fallback = 1;
    return bestn;
  }
  double err = cats_aac__tns_score(d, raw, raw_n, spec, ch);
  if (!isfinite(err)) {
    free(d);
    r->fallback = 1;
    return bestn;
  }
  r->measured = 1;
  r->baseline_sse = r->selected_sse = err;
  for (unsigned k = 0; k < ch; k++)for (unsigned i = 0; i < 1024; i++)r->spectral_energy += spec[k][i] * spec[k][i];
  if (!err) {
    free(d);
    return bestn;
  }
  size_t limit = policy == 1 ? raw_n : core_cap;
  unsigned gain = 0, filters = 0;
  size_t n = cats_aac__stream_spectrum_v1691(spec, peak, ch, fi, 2, 0, limit + 7u, raw, &gain, &filters);
  cats_aac__he_core_candidate_v1761(d, raw, n, 1, spec, ch, sbr, sn, cap, dst, &bestn, r);
  if (n) {
    cats_aac_enhanced_stats en;
    cats_aac_band_stats bs;
    memset(&en, 0, sizeof(en));
    memset(&bs, 0, sizeof(bs));
    n = cats_aac__rd_select(raw, limit, n, spec, ch, fi, gain, 0, &en, &bs);
    cats_aac__he_core_candidate_v1761(d, raw, n, 2, spec, ch, sbr, sn, cap, dst, &bestn, r);
  }
  free(d);
  return bestn;
}
/* The LC encoder is unchanged. The optional extra-budget candidate
 * uses the same source MDCT, policy and SBR/PS bytes as the baseline. */
static inline size_t cats_aac__he_core_encode_v1777(uint8_t *dst, size_t core_cap, size_t cap, const uint8_t *sbr, size_t sn, const double spec[8][1024], const double mag[8][1024], double peak, unsigned ch, unsigned fi, unsigned policy, cats_aac_he_core_report_v1761 *r)
{
  if (core_cap < 2u || core_cap > cap)return 0;
  unsigned gain = 0;
  if (peak > 0) {
    double g = 100 + 4 * log2(peak / pow(8190.0, 4.0 / 3.0));
    if (g > 0)gain = (unsigned)fmin(255, ceil(g));
  }
  unsigned start = gain;
  size_t n = 0, nz = 0;
  for (;;) {
    n = cats_aac__raw(dst, core_cap, spec, mag, ch, fi, gain, cats_aac__bands(fi), &nz, 0);
    if (n)break;
    if (gain == 255)return 0;
    gain = gain > 251 ? 255 : gain + 4;
  }
  for (unsigned g = gain > 3 && gain - 3 > start ? gain - 3 : start; g < gain; g++)if (cats_aac__raw(dst, core_cap, spec, mag, ch, fi, g, cats_aac__bands(fi), &nz, 0)) {
      gain = g;
      break;
    }
  n = cats_aac__raw(dst, core_cap, spec, mag, ch, fi, gain, cats_aac__bands(fi), &nz, 0);
  return cats_aac__he_core_select_v1761(dst, n, core_cap, cap, sbr, sn, spec, peak, ch, fi, policy, r);
}
/* Remove the FIL element just appended by cats_aac__he_append, retaining
 * the exact standalone LC AU for actual inverse-quantized spectral SSE.
 * This helper is restricted to the native writer, not a general demuxer. */
static inline double cats_aac__he_core_wire_score_v1777(cats_aac__decoder *d, const uint8_t *p, size_t n, size_t sn, const double spec[8][1024], unsigned ch)
{
  if (!n || n > CATS_AAC_HE_STREAM_MAX_PACKET_V1640 || !sn || sn > 269)return HUGE_VAL;
  size_t pos = n * 8u;
  while (pos && !(p[(pos - 1) / 8] & (1u << (7 - (pos - 1) % 8))))pos--;
  if (pos < 3u+sn * 8u+(sn >= 15u ? 15u : 7u))return HUGE_VAL;
  for (unsigned i = 0; i < 3; i++)if (!(p[(pos - 1 - i) / 8] & (1u << (7 - (pos - 1 - i) % 8))))return HUGE_VAL;
  size_t start = pos - 3u-sn * 8u, pre = start - (sn >= 15u ? 15u : 7u);
  cats_aac__br br = {p, start, pre, 0};
  if (cats_aac__get(&br, 3) != 6u)return HUGE_VAL;
  unsigned z = cats_aac__get(&br, 4);
  if (z == 15u)z = 14u+cats_aac__get(&br, 8);
  if (br.bad || z != sn || br.pos != start)return HUGE_VAL;
  uint8_t raw[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
  memcpy(raw, p, (pre + 7u) / 8u);
  if (pre % 8u)raw[pre / 8u] &= (uint8_t)(0xffu << (8u-pre % 8u));
  cats_aac__bw w = {raw, sizeof(raw), pre, 0};
  cats_aac__put(&w, 3, 7);
  if (w.bits % 8u)cats_aac__put(&w, 8u-(unsigned)(w.bits % 8u), 0);
  if (w.bad)return HUGE_VAL;
  return cats_aac__tns_score(d, raw, w.bits / 8u, spec, ch);
}
/* The bounded view begins on a 2048-sample boundary. Interior PS samples
 * retain both overlapping FFT windows, and the original EOF is never
 * replaced with downmixed padding. */
static inline size_t cats_aac__he_stream_au_v1692(cats_aac_he_stream_v1640 *s, const void *view, unsigned high, size_t frames, size_t f, unsigned budget, uint8_t *adts, cats_aac_he_stream_packet_v1640 *m)
{
  const cats_aac_he_options *o = &s->config.he;
  const cats_aac_ps_options *psopt = &s->config.ps;
  const cats_aac__he_layout *l = &s->layout;
  unsigned ch = s->core_channels;
  uint64_t global = s->aus;
  union {
    int16_t i[8192];
    double d[8192];
  } mono_storage, low_storage;
  void *mono = high ? (void*)mono_storage.d : (void*)mono_storage.i,*low = high ? (void*)low_storage.d : (void*)low_storage.i;
  const void *pcm = view,*stereo = NULL;
  cats_aac_ps_stats pst;
  memset(&pst, 0, sizeof(pst));
  pst.he.envelope_min = 127;
  if (s->config.profile == 2) {
    if (cats_aac__ps_downmix_v1692(view, high, frames, mono, &pst))return 0;
    stereo = view;
    pcm = mono;
  }
  size_t core = (frames + 1u) / 2u;
  cats_aac__he_downsample_v1692(pcm, high, frames, ch, l, low, core);
  uint8_t ps[269];
  size_t psn = 0;
  if (stereo) {
    cats_aac__ps_vector v[2];
    memset(v, 0, sizeof(v));
    for (unsigned e = 0; e < psopt->envelopes; e++)cats_aac__ps_analyze_v1692(stereo, pcm, high, frames, f, e, psopt->envelopes, psopt->bands, psopt->phase, &v[e]);
    unsigned ph = !global || !psopt->header_interval || global % psopt->header_interval == 0;
    psn = cats_aac__ps_payload(ps, sizeof(ps), v, &s->prior, psopt, ph, &pst);
    if (!psn)return 0;
    s->prior = v[psopt->envelopes - 1];
    m->ps_header = ph;
  }
  cats_aac__he_analysis a[2][2], half[2][2];
  memset(a, 0, sizeof(a));
  memset(half, 0, sizeof(half));
  unsigned want_two = o->temporal == 2;
  for (unsigned k = 0; k < ch; k++) {
    cats_aac__he_analyze_v1692(pcm, high, frames, ch, k, f, 0, 16, l, &a[k][0]);
    if (o->temporal != 1) {
      for (unsigned e = 0; e < 2; e++)cats_aac__he_analyze_v1692(pcm, high, frames, ch, k, f, e * 8, 8, l, &half[k][e]);
      double p0 = 0, p1 = 0;
      for (unsigned i = l->k0; i < 2 * l->k0; i++) {
        p0 += half[k][0].e[i];
        p1 += half[k][1].e[i];
      }
      if (fmax(p0, p1) > 2000 && fmax(p0, p1) > 4 * (fmin(p0, p1) +1))want_two = 1;
    }
  }
  unsigned res = o->high_resolution == 1, envs = 1, header = !global || !o->header_interval || global % o->header_interval == 0;
  uint8_t sbr[269];
  if (want_two) {
    size_t trial = cats_aac__he_payload_ex(sbr, sizeof(sbr), l, (const cats_aac__he_analysis (*)[2])half, ch, 2, res, header, o->harmonic, NULL, ps, psn);
    if (o->temporal == 2 || (trial && trial + 8 <= budget / 3))envs = 2;
  }
  const cats_aac__he_analysis (*use)[2] = envs == 2 ? (const cats_aac__he_analysis (*)[2])half : (const cats_aac__he_analysis (*)[2])a;
  if (o->high_resolution == 2) {
    size_t high = cats_aac__he_payload_ex(sbr, sizeof(sbr), l, use, ch, envs, 1, header, o->harmonic, NULL, ps, psn);
    if (high && high + 8 <= budget / 4)res = 1;
  }
  size_t sn = cats_aac__he_payload_ex(sbr, sizeof(sbr), l, use, ch, envs, res, header, o->harmonic, &pst.he, ps, psn);
  if (!sn)return 0;
  size_t reserve = sn;
  if (s->sbr_policy) {
    uint8_t trial[269];
    cats_aac_he_sbr_report_v1777 r;
    memset(&r, 0, sizeof(r));
    cats_aac_he_sbr_history_v1777 next;
    size_t z = cats_aac__he_payload_delta_v1777(trial, sizeof(trial), l, use, ch, envs, res, header, o->harmonic, NULL, ps, psn, &s->sbr_history, &next, &r);
    if (!z || z > sn)return 0;
    r.policy = s->sbr_policy;
    r.baseline_bytes = (unsigned)sn;
    /* Avoid temporal dependency when byte alignment removes the gain. */
    if (z < sn) {
      memcpy(sbr, trial, z);
      sn = z;
    } else {
      r.envelope_time_vectors = r.noise_time_vectors = r.envelope_bits_saved = r.noise_bits_saved = 0;
    }
    r.selected_bytes = (unsigned)sn;
    s->sbr_history = next;
    m->sbr = r;
    if (s->sbr_policy == 2)reserve = sn;
  }
  if (budget <= reserve + 10u)return 0;
  double win[2048], spec[8][1024], mag[8][1024], peak = 0;
  for (unsigned i = 0; i < 2048; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 2048.0);
  for (unsigned k = 0; k < ch; k++) {
    cats_aac__mdct_ex_v1692(low, high, core, ch, k, f, win, spec[k]);
    for (unsigned i = 0; i < 1024; i++) {
      double v = fabs(spec[k][i]);
      if (v > peak)peak = v;
      mag[k][i] = pow(v, 0.75);
    }
  }
  size_t core_cap = budget - 7u-reserve - 2u;
  uint8_t *dst = adts + 7;
  m->sbr.core_budget_bytes = s->sbr_policy ? (unsigned)core_cap : 0;
  m->sbr.used_core_budget_bytes = m->sbr.core_budget_bytes;
  size_t n = cats_aac__he_core_encode_v1777(dst, core_cap, budget - 7u, sbr, sn, (const double (*)[1024])spec, (const double (*)[1024])mag, peak, ch, l->fi, s->core_policy, &m->core);
  if (s->sbr_policy == 2 && sn < m->sbr.baseline_bytes) {
    /* Compare with the same-state baseline LC budget, even if the extra
     * budget produced a coarser quantization due to the heuristic search. */
    uint8_t base[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
    cats_aac_he_core_report_v1761 br;
    memset(&br, 0, sizeof(br));
    size_t bc = budget > m->sbr.baseline_bytes + 10u ? budget - 9u-m->sbr.baseline_bytes : 0;
    size_t bn = bc ? cats_aac__he_core_encode_v1777(base, bc, budget - 7u, sbr, sn, (const double (*)[1024])spec, (const double (*)[1024])mag, peak, ch, l->fi, s->core_policy, &br) : 0;
    if (!bn) {
      m->sbr.core_rescue = n != 0;
    } else {
      unsigned take_extra = 0;
      if (n) {
        cats_aac__decoder *d = (cats_aac__decoder*)malloc(sizeof(*d));
        if (d && !cats_aac__decoder_init(d, l->fi, ch)) {
          double e0 = cats_aac__he_core_wire_score_v1777(d, base, bn, sn, (const double (*)[1024])spec, ch);
          double e1 = cats_aac__decoder_init(d, l->fi, ch) ? HUGE_VAL : cats_aac__he_core_wire_score_v1777(d, dst, n, sn, (const double (*)[1024])spec, ch);
          if (isfinite(e0) && isfinite(e1)) {
            m->sbr.core_compared = 1;
            m->sbr.core_baseline_sse = e0;
            take_extra = e1 < e0 || (e1 == e0 && n < bn);
            m->sbr.core_selected_sse = take_extra ? e1 : e0;
          }
        }
        free(d);
      }
      if (!m->sbr.core_compared)m->sbr.core_fallback = 1;
      if (take_extra)m->sbr.core_extra_selected = 1;
      else {
        memcpy(dst, base, bn);
        n = bn;
        m->core = br;
        m->sbr.used_core_budget_bytes = (unsigned)bc;
      }
    }
  }
  if (!n)return 0;
  cats_aac__adts(adts, l->fi, ch, (unsigned)(n + 7u));
  m->sbr_bytes = (unsigned)sn;
  m->ps_bytes = (unsigned)psn;
  m->high_resolution = res;
  m->two_envelopes = envs == 2;
  m->ps_frequency_vectors = (unsigned)pst.frequency_vectors;
  m->ps_time_vectors = (unsigned)pst.time_vectors;
  return n + 7u;
}
static inline size_t cats_aac__he_stream_au_v1640(cats_aac_he_stream_v1640 *s, const int16_t *view, size_t frames, size_t f, unsigned budget, uint8_t *adts, cats_aac_he_stream_packet_v1640 *m)
{
  return cats_aac__he_stream_au_v1692(s, view, 0, frames, f, budget, adts, m);
}
static inline size_t cats_aac__he_stream_loas_v1640(const uint8_t *adts, size_t n, const cats_aac_he_stream_v1640 *s, uint8_t *out)
{
  unsigned config = !s->aus || (s->config.config_interval && s->aus % s->config.config_interval == 0);
  cats_aac__bw w = {out + 3, CATS_AAC_HE_STREAM_MAX_PACKET_V1640 - 3u, 0, 0};
  cats_aac__put(&w, 1, !config);
  if (config && cats_aac__latm_write_config_ex(&w, adts, n, s->layout.fi, s->core_channels, s->config.profile))return 0;
  size_t left = n - 7;
  while (left >= 255) {
    cats_aac__put(&w, 8, 255);
    left -= 255;
  }
  cats_aac__put(&w, 8, (unsigned)left);
  for (size_t i = 7; i < n; i++)cats_aac__put(&w, 8, adts[i]);
  if (w.bits % 8)cats_aac__put(&w, 8u-(unsigned)(w.bits % 8), 0);
  size_t z = w.bits / 8;
  if (w.bad || !z || z > 8191)return 0;
  out[0] = 0x56;
  out[1] = (uint8_t)(0xe0u | (z >> 8));
  out[2] = (uint8_t)z;
  return z + 3u;
}
/* First full/partial block is accepted without producing bytes. Then one AU
 * per push; after EOF drain with NULL,0,1 until final_packet. If a request,
 * output capacity or bit budget cannot fit, nothing is published. */
static inline int cats_aac_he_stream_push_v1640(cats_aac_he_stream_v1640 *s, const int16_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_stream_packet_v1640 *meta)
{
  if (!s || s->magic != CATS_AAC_HE_STREAM_MAGIC_V1640 || !meta || !out || s->done || end > 1 || frames > 2048u ||
      (frames && !pcm) || (!end && frames != 2048u) || (s->eof && (!end || frames)) || (!s->input_blocks && !frames) ||
      s->input_frames > UINT64_MAX - 8192u-frames || (request && request < 32u))return -1;
  cats_aac_he_stream_v1640 t = *s;
  cats_aac_he_stream_packet_v1640 m;
  memset(&m, 0, sizeof(m));
  unsigned ch = t.config.codec.channels;
  if (frames) {
    int16_t *slot = t.ring[t.input_blocks % 4u];
    memset(slot, 0, 2048u * ch * sizeof(int16_t));
    memcpy(slot, pcm, frames * ch * sizeof(int16_t));
    t.input_blocks++;
    t.input_frames += frames;
  }
  t.eof |= end;
  m.consumed_frames = (unsigned)frames;
  m.total_source_frames = t.input_frames;
  m.priming_samples = CATS_AAC_HE_STREAM_PRIMING_V1640;
  m.credit_bytes = t.credit;
  m.total_adts_bytes = t.adts_bytes;
  m.total_bytes = t.total_bytes;
  if (!s->input_blocks) {
    *s = t;
    *meta = m;
    return 0;
  }
  if (t.aus >= UINT64_MAX / 2048u-1u || t.aus >= t.input_blocks + 2u || t.adts_bytes > UINT64_MAX - CATS_AAC_HE_STREAM_MAX_PACKET_V1640 || t.total_bytes > UINT64_MAX - CATS_AAC_HE_STREAM_MAX_PACKET_V1640)return -1;
  uint64_t begin = t.aus >= 2u ? t.aus - 2u : 0u;
  size_t len = (size_t)(t.input_frames - begin * 2048u);
  if (!len || len > 8192u || begin >= t.input_blocks || t.input_blocks - begin > 4u)return -1;
  int16_t view[8192u * 2u];
  for (uint64_t b = begin; b < t.input_blocks; b++) {
    size_t off = (size_t)(b - begin) * 2048u, take = len - off;
    if (take > 2048u)take = 2048u;
    memcpy(view + off * ch, t.ring[b % 4u], take * ch * sizeof(int16_t));
  }
  unsigned den = 8u * t.config.codec.sample_rate;
  uint64_t tokens = (uint64_t)t.config.codec.bitrate * 2048u+t.remainder;
  unsigned grant = (unsigned)(tokens / den), balance = grant + t.credit, limit = balance < t.maximum ? balance : t.maximum;
  if (request && limit > request)limit = request;
  uint8_t adts[CATS_AAC_HE_STREAM_MAX_PACKET_V1640], latm[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
  size_t n = cats_aac__he_stream_au_v1640(&t, view, len, (size_t)(t.aus - begin), limit, adts, &m);
  if (!n || n > limit)return -3;
  size_t z = n;
  const uint8_t *src = adts;
  if (t.config.container) {
    z = cats_aac__he_stream_loas_v1640(adts, n, &t, latm);
    if (!z)return -3;
    src = latm;
  }
  if (z > cap)return -3;
  m.index = t.aus;
  m.start_sample = t.aus * 2048u;
  m.bytes = z;
  m.adts_bytes = n;
  m.cap_bytes = limit;
  t.aus++;
  t.adts_bytes += n;
  t.total_bytes += z;
  t.remainder = t.config.fractional ? (unsigned)(tokens % den) : 0;
  t.credit = balance - (unsigned)n;
  if (t.credit > t.config.credit_bytes)t.credit = t.config.credit_bytes;
  m.credit_bytes = t.credit;
  m.total_adts_bytes = t.adts_bytes;
  m.total_bytes = t.total_bytes;
  m.final_packet = t.eof && t.aus == t.input_blocks + 2u;
  t.done = m.final_packet;
  if (t.done)m.end_padding = (unsigned)(t.aus * 2048u-t.input_frames - m.priming_samples);
  memcpy(out, src, z);
  *s = t;
  *meta = m;
  return 0;
}


/* HE-AAC fMP4: same ISO BMFF box writers as LC. HE padding can exceed
 * one AU; retain every complete coded AU and the full 2048-sample media
 * duration. A known-length edit specifies exact presentation length. With
 * unknown length use an open-ended edit and report exact trim to the caller.
 * Never author a zero-duration or negative-duration drain AU. */
#define CATS_AAC_HE_FMP4_MAGIC_V1640 UINT32_C(0x41414341)
#define CATS_AAC_HE_FMP4_MAX_PAYLOAD_V1640 (64u*1536u)
#define CATS_AAC_HE_FMP4_MAX_OUTPUT_V1640 (CATS_AAC_HE_FMP4_MAX_PAYLOAD_V1640+4096u+1024u)
typedef struct cats_aac_he_fmp4_config_v1640 {
  cats_aac_he_stream_config_v1640 encoder; /* ADTS internally */
  unsigned fragment_aus;
  uint64_t source_frames; /* 0 unknown */
} cats_aac_he_fmp4_config_v1640;
typedef struct cats_aac_he_fmp4_packet_v1640 {
  cats_aac_he_stream_packet_v1640 audio;
  size_t bytes, init_bytes, fragment_bytes;
  uint64_t fragment_start_sample, total_bytes;
  unsigned fragment_sequence, fragment_aus;
} cats_aac_he_fmp4_packet_v1640;
typedef struct cats_aac_he_fmp4_stream_v1640 {
  cats_aac_he_stream_v1640 encoder;
  uint32_t magic;
  unsigned fragment_aus, queued, sequence, initialized;
  uint64_t source_frames, total_bytes;
  size_t payload_bytes;
  unsigned sizes[64];
  uint8_t payload[CATS_AAC_HE_FMP4_MAX_PAYLOAD_V1640];
} cats_aac_he_fmp4_stream_v1640;
static inline int cats_aac_he_fmp4_init_v1640(cats_aac_he_fmp4_stream_v1640 *s, const cats_aac_he_fmp4_config_v1640 *c)
{
  if (!s || !c || c->encoder.container || !c->fragment_aus || c->fragment_aus > 64u || c->source_frames > UINT64_MAX - 8192u)return -1;
  cats_aac_he_stream_v1640 e;
  if (cats_aac_he_stream_init_v1640(&e, &c->encoder))return -1;
  memset(s, 0, sizeof(*s));
  s->encoder = e;
  s->fragment_aus = c->fragment_aus;
  s->source_frames = c->source_frames;
  s->magic = CATS_AAC_HE_FMP4_MAGIC_V1640;
  return 0;
}
static inline unsigned cats_aac_he_fmp4_input_capacity_v1640(const cats_aac_he_fmp4_stream_v1640 *s)
{
  return s && s->magic == CATS_AAC_HE_FMP4_MAGIC_V1640 ? cats_aac_he_stream_input_capacity_v1640(&s->encoder) : 0;
}
static inline int cats_aac_he_fmp4_set_bitrate_v1640(cats_aac_he_fmp4_stream_v1640 *s, unsigned bitrate)
{
  return s && s->magic == CATS_AAC_HE_FMP4_MAGIC_V1640 ? cats_aac_he_stream_set_bitrate_v1640(&s->encoder, bitrate) : -1;
}
/* Backward-compatible ASC: LC core + explicit sync extension SBR and PS. */
static inline size_t cats_aac__he_stream_asc_v1640(const cats_aac_he_stream_v1640 *s, uint8_t *asc, size_t cap)
{
  cats_aac__bw w = {asc, cap, 0, 0};
  cats_aac__put(&w, 5, 2);
  cats_aac__put(&w, 4, s->layout.fi);
  cats_aac__put(&w, 4, s->core_channels);
  cats_aac__put(&w, 3, 0);
  cats_aac__put(&w, 11, 0x2b7);
  cats_aac__put(&w, 5, 5);
  cats_aac__put(&w, 1, 1);
  cats_aac__put(&w, 4, s->layout.ext_fi);
  cats_aac__put(&w, 11, 0x548);
  cats_aac__put(&w, 1, s->config.profile == 2);
  if (w.bits % 8)cats_aac__put(&w, 8 - (unsigned)(w.bits % 8), 0);
  return w.bad ? 0 : w.bits / 8;
}
static inline int cats_aac_he_fmp4_push_v1640(cats_aac_he_fmp4_stream_v1640 *s, const int16_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_fmp4_packet_v1640 *meta)
{
  if (!s || s->magic != CATS_AAC_HE_FMP4_MAGIC_V1640 || !out || !meta || frames > 2048u || s->encoder.input_frames > UINT64_MAX - frames)return -1;
  uint64_t next = s->encoder.input_frames + frames;
  if (s->source_frames && (next > s->source_frames || (end && next != s->source_frames)))return -1;
  cats_aac_he_stream_v1640 e = s->encoder;
  uint8_t adts[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
  cats_aac_he_fmp4_packet_v1640 m;
  memset(&m, 0, sizeof(m));
  int rc = cats_aac_he_stream_push_v1640(&e, pcm, frames, end, request, adts, sizeof(adts), &m.audio);
  if (rc)return rc;
  m.total_bytes = s->total_bytes;
  if (!m.audio.bytes) {
    s->encoder = e;
    *meta = m;
    return 0;
  }
  if (m.audio.bytes <= 7 || m.audio.bytes - 7 > 1536u)return -3;
  size_t n = m.audio.bytes - 7u;
  unsigned count = s->queued + 1u, emit = count == s->fragment_aus || m.audio.final_packet;
  uint8_t init[4096], head[1024];
  size_t ni = 0, nh = 0, payload = s->payload_bytes + n;
  if (!s->initialized) {
    uint8_t asc[7];
    size_t an = cats_aac__he_stream_asc_v1640(&e, asc, sizeof(asc));
    if (!an)return -3;
    ni = cats_aac__fmp4_init_ex_v1640(init, sizeof(init), asc, an, e.config.codec.sample_rate, e.config.codec.channels, e.maximum - 7u, s->source_frames, 2048u, CATS_AAC_HE_STREAM_PRIMING_V1640);
    if (!ni)return -3;
  }
  if (emit) {
    if (s->sequence == UINT32_MAX || m.audio.index < s->queued)return -3;
    m.fragment_sequence = s->sequence + 1u;
    m.fragment_aus = count;
    m.fragment_start_sample = (m.audio.index - s->queued) * 2048u;
    nh = cats_aac__fmp4_fragment_ex_v1640(head, sizeof(head), m.fragment_sequence, m.fragment_start_sample, s->sizes, count, (unsigned)n, 2048u, payload, 2048u);
    if (!nh)return -3;
    m.fragment_bytes = nh + payload;
  }
  m.init_bytes = ni;
  m.bytes = ni + m.fragment_bytes;
  if (m.bytes > cap || s->total_bytes > UINT64_MAX - m.bytes || payload > sizeof(s->payload))return -3;
  if (ni)memcpy(out, init, ni);
  if (emit) {
    memcpy(out + ni, head, nh);
    memcpy(out + ni + nh, s->payload, s->payload_bytes);
    memcpy(out + ni + nh + s->payload_bytes, adts + 7, n);
    s->queued = 0;
    s->payload_bytes = 0;
    s->sequence = m.fragment_sequence;
  } else {
    memcpy(s->payload + s->payload_bytes, adts + 7, n);
    s->sizes[s->queued] = (unsigned)n;
    s->queued = count;
    s->payload_bytes = payload;
  }
  s->initialized = 1;
  s->encoder = e;
  s->total_bytes += m.bytes;
  m.total_bytes = s->total_bytes;
  *meta = m;
  return 0;
}


/* v1691: high-depth native AAC-LC input, 16/20/24/32 signed right-aligned
 * PCM. The analysis uses double precision in the historical 16-bit amplitude
 * units (power-of-two scaling, no intermediate integer rounding). This is
 * lossy AAC, NOT a bit-exact 24/32-bit output format. Same LC window, LFE,
 * channel layout, rate credit and quantizer as v1638. Caller keeps input,
 * state, output and metadata disjoint. Fixed 1024-sample source quantum,
 * short final block allowed, then NULL/0/1 until final. State/output unchanged
 * on rejection. ADTS/LOAS metadata reports 1024 priming and end padding;
 * fMP4 reuses the v1639 gapless timeline and fragment writers.
 * Large state and bounded scratch: use heap state on small-stack targets. */
#define CATS_AAC_DEPTH_MAGIC_V1691 UINT32_C(0x41414391)
#define CATS_AAC_DEPTH_FMP4_MAGIC_V1691 UINT32_C(0x41414d91)
typedef struct cats_aac_depth_stream_v1691 {
  cats_aac_stream_config_v1638 config;
  uint32_t magic;
  unsigned depth, fi, minimum, maximum, seq, want, eof, done, credit, remainder;
  uint64_t input_frames, input_blocks, aus, adts_bytes;
  double prev[1024u * 8u], current[1024u * 8u];
  unsigned refinement_policy; /* 0 off; 1/2 spectral; 3/4 overlap-aware */
  size_t refinement_prior_bytes;
  uint8_t refinement_prior[CATS_AAC_REFINE_HISTORY_V1729];
  unsigned quality_snr_db; /* 0 off, 1..80 measured quality target */
} cats_aac_depth_stream_v1691;
static inline int cats_aac__depth_rate_valid_v1691(const cats_aac_depth_stream_v1691 *s, unsigned bitrate)
{
  unsigned rate = s->config.codec.sample_rate, ch = s->config.codec.channels;
  return bitrate && (uint64_t)bitrate <= (uint64_t)rate * 6u * ch &&
         (uint64_t)bitrate * 1024u / (8u * rate) >= s->minimum;
}
static inline int cats_aac_depth_stream_init_v1691(cats_aac_depth_stream_v1691 *s, const cats_aac_stream_config_v1638 *c, unsigned depth)
{
  if (!s || !c || (depth != 16 && depth != 20 && depth != 24 && depth != 32) || !c->codec.channels || c->codec.channels > 8 || c->mode > 2 || c->container > 1)return -1;
  unsigned fi = 0;
  while (fi < 13 && cats_aac__rates[fi] != c->codec.sample_rate)fi++;
  if (fi == 13)return -1;
  unsigned legal = 768u * c->codec.channels + 7u;
  size_t minimum = cats_aac__rate_minimum(c->codec.channels, fi);
  if (!minimum || minimum > legal || c->max_au_bytes > legal || c->credit_bytes > 256u * legal)return -1;
  cats_aac_depth_stream_v1691 t;
  memset(&t, 0, sizeof(t));
  t.config = *c;
  t.depth = depth;
  t.fi = fi;
  t.minimum = (unsigned)minimum;
  t.maximum = c->max_au_bytes ? c->max_au_bytes : legal;
  if (t.maximum < t.minimum || !cats_aac__depth_rate_valid_v1691(&t, c->codec.bitrate))return -1;
  t.magic = CATS_AAC_DEPTH_MAGIC_V1691;
  *s = t;
  return 0;
}
/* Rate change affects the NEXT coded AU, not a specific source sample. It
 * preserves input/MDCT history, fractional-byte phase and accumulated credit.
 * Reconfiguration is allowed before EOF only. */
static inline int cats_aac_depth_stream_set_bitrate_v1691(cats_aac_depth_stream_v1691 *s, unsigned bitrate)
{
  if (!s || s->magic != CATS_AAC_DEPTH_MAGIC_V1691 || s->eof || !cats_aac__depth_rate_valid_v1691(s, bitrate))return -1;
  s->config.codec.bitrate = bitrate;
  return 0;
}
/* Applies to the next coded AU, including a buffered source block. */
static inline int cats_aac_depth_stream_set_refinement_v1728(cats_aac_depth_stream_v1691 *s, unsigned policy)
{
  if (!s || s->magic != CATS_AAC_DEPTH_MAGIC_V1691 || s->eof || policy > 2u)return -1;
  s->refinement_policy = policy;
  return 0;
}
/* 3: overlap-aware conservative, 4: overlap-aware use AU budget. */
static inline int cats_aac_depth_stream_set_refinement_v1729(cats_aac_depth_stream_v1691 *s, unsigned policy)
{
  if (!s || s->magic != CATS_AAC_DEPTH_MAGIC_V1691 || s->eof || policy > 4u)return -1;
  s->refinement_policy = policy;
  return 0;
}
/* Enable/disable quality-target selection for the next coded AU. The
 * existing rate/credit clock remains authoritative; no debt is introduced. */
static inline int cats_aac_depth_stream_set_quality_v1760(cats_aac_depth_stream_v1691 *s, unsigned snr_db)
{
  if (!s || s->magic != CATS_AAC_DEPTH_MAGIC_V1691 || s->eof || snr_db > 80u)return -1;
  s->quality_snr_db = snr_db;
  return 0;
}
/* Fixed input quantum while accepting data. Only the last source block may
 * be partial (end=1). Once EOF is declared, call with NULL,0,1 until final. */
static inline unsigned cats_aac_depth_stream_input_capacity_v1691(const cats_aac_depth_stream_v1691 *s)
{
  return s && s->magic == CATS_AAC_DEPTH_MAGIC_V1691 && !s->eof ? 1024u : 0u;
}
static inline void cats_aac__mdct_v1691(const double *pcm, size_t samples, unsigned ch, unsigned channel, size_t au, const double *win, double *v)
{
  cats_aac__mdct_ex_v1692(pcm, 1, samples, ch, channel, au, win, v);
}
static inline void cats_aac__short_mdct_v1691(const double *pcm, size_t samples, unsigned ch, unsigned channel, size_t au, double *v)
{
  double x[256], win[256];
  for (unsigned i = 0; i < 256; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 256.0);
  for (unsigned w = 0; w < 8; w++) {
    for (unsigned i = 0; i < 256; i++) {
      size_t at = au * 1024u+448u+128u * w + i;
      x[i] = (at >= 1024u && at - 1024u < samples ? pcm[(at - 1024u) * ch + channel] : 0) * win[i];
    }
    for (unsigned k = 0; k < 128; k++) {
      double step = 3.14159265358979323846 * (k + 0.5) / 128.0, a = step * 64.5, c = cos(a), s = sin(a), cd = cos(step), sd = sin(step), sum = 0;
      for (unsigned i = 0; i < 256; i++) {
        sum += x[i] * c;
        double nc = c * cd - s * sd;
        s = s * cd + c * sd;
        c = nc;
      }
      v[w * 128 + k] = 2.0 * sum;
    }
  }
}
/* Conservative lookahead attack detection (128-sample energy steps). It is
 * independent of bitrate, ignores LFE, and does not switch for steady tones. */
static inline int cats_aac__attack_v1691(const double *pcm, size_t samples, unsigned ch, size_t au)
{
  if (!au)return 0;
  size_t begin = au * 1024u-512u;
  if (begin >= samples)return 0;
  for (unsigned k = 0; k < ch; k++) {
    if (ch >= 6 && k == 3)continue;
    double prev = 0;
    for (size_t i = begin - 128u; i < begin; i++) {
      double v = i < samples ? pcm[i * ch + k] : 0;
      prev += v * v;
    }
    for (unsigned j = 0; j < 8; j++) {
      double e = 0;
      size_t start = begin + j * 128u;
      for (unsigned i = 0; i < 128; i++) {
        size_t at = start + i;
        double v = at < samples ? pcm[at * ch + k] : 0;
        e += v * v;
      }
      if (e > 8388608.0 && e > 8.0 * (prev + 1.0))return 1;
      prev = e;
    }
  }
  return 0;
}
static inline size_t cats_aac__depth_au_v1691(const double *blocks, unsigned ch, unsigned fi, unsigned mode, unsigned seq, unsigned rate, size_t budget, uint8_t *dst, unsigned *gain_out, unsigned *filters, unsigned policy, cats_aac_refinement_v1728 *report, const cats_aac__time_context_v1729 *ctx, unsigned target, cats_aac_quality_v1760 *quality)
{
  double win[2048], startwin[2048], stopwin[2048], spec[8][1024];
  for (unsigned i = 0; i < 2048; i++)win[i] = sin(3.14159265358979323846 * (i + 0.5) / 2048.0);
  for (unsigned i = 0; i < 2048; i++)startwin[i] = i < 1024 ? win[i] : i < 1472 ? 1.0 : i < 1600 ? sin(3.14159265358979323846 * (i - 1472 + 128.5) / 256.0) : 0.0;
  for (unsigned i = 0; i < 2048; i++)stopwin[i] = startwin[2047 - i];
  double peak = 0;
  for (unsigned k = 0; k < ch; k++) {
    unsigned qseq = ch >= 6 && k == 3 ? 0 : seq;
    if (qseq == 2)cats_aac__short_mdct_v1691(blocks, 3072, ch, k, 1, spec[k]);
    else cats_aac__mdct_v1691(blocks, 3072, ch, k, 1, qseq == 1 ? startwin : qseq == 3 ? stopwin : win, spec[k]);
    for (unsigned i = 0; i < 1024; i++) {
      if (ch >= 6 && k == 3 && (2.0 * i + 1.0) * rate > 491520.0)spec[k][i] = 0;
      double a = fabs(spec[k][i]);
      if (a > peak)peak = a;
    }
  }
  return cats_aac__quality_spectrum_v1760((const double (*)[1024])spec, peak, ch, fi, mode, seq, budget, dst, gain_out, filters, policy, report, ctx, target, quality);
}
/* v1692: normalized binary64 PCM input. Depth zero selects finite
 * normalized doubles in [-1,1]; integer inputs use the original signed
 * right-aligned convention. Reject out-of-range samples before publication. */
static inline int cats_aac__normalize_v1692(const void *pcm, size_t n, unsigned depth, double *out)
{
  if (depth == 0) {
    const double *p = (const double*)pcm;
    for (size_t i = 0; i < n; i++) {
      double x = p[i];
      if (!isfinite(x) || x < -1.0 || x > 1.0)return -1;
      out[i] = x * 32768.0;
    }
    return 0;
  }
  if (depth != 16 && depth != 20 && depth != 24 && depth != 32)return -1;
  const int32_t *p = (const int32_t*)pcm;
  int64_t bound = INT64_C(1) << (depth - 1u);
  double scale = ldexp(1.0, 16 - (int)depth);
  for (size_t i = 0; i < n; i++) {
    if ((int64_t)p[i] < -bound || (int64_t)p[i] >= bound)return -1;
    out[i] = (double)p[i] * scale;
  }
  return 0;
}
static inline int cats_aac__depth_stream_push_v1692(cats_aac_depth_stream_v1691 *s, const void *pcm, unsigned floating, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_stream_packet_v1638 *meta)
{
  if (!s || s->magic != CATS_AAC_DEPTH_MAGIC_V1691 || !meta || !out || s->done || ((s->depth == 0) != floating) || end > 1u || frames > 1024u ||
      (frames && !pcm) || (!end && frames != 1024u) || (s->eof && (!end || frames)) || (!s->input_blocks && !frames) ||
      s->input_frames > UINT64_MAX - 2048u-frames || (request && request < s->minimum))return -1;
  unsigned ch = s->config.codec.channels;
  size_t block = 1024u * ch, blockbytes = block * sizeof(double);
  double input[1024u * 8u];
  if (cats_aac__normalize_v1692(pcm, frames * ch, s->depth, input))return -1;
  cats_aac_stream_packet_v1638 m;
  memset(&m, 0, sizeof(m));
  m.consumed_frames = (unsigned)frames;
  m.priming_samples = 1024;
  m.total_source_frames = s->input_frames + frames;
  m.credit_bytes = s->credit;
  m.adts_total_bytes = s->adts_bytes;
  if (!s->input_blocks) {
    memset(s->current, 0, blockbytes);
    memcpy(s->current, input, frames * ch * sizeof(double));
    s->input_frames = frames;
    s->input_blocks = 1;
    s->eof = end;
    *meta = m;
    return 0;
  }
  uint64_t blocks_count = s->input_blocks + (frames != 0);
  unsigned eof = s->eof || end;
  if (s->aus >= UINT64_MAX / 1024u-1u || s->adts_bytes > UINT64_MAX - CATS_AAC_STREAM_MAX_PACKET_V1638)return -1;
  if (eof && s->aus >= blocks_count + 1u)return -1;
  uint64_t tokens = (uint64_t)s->config.codec.bitrate * 1024u+s->remainder;
  unsigned denom = 8u * s->config.codec.sample_rate, grant = (unsigned)(tokens / denom), remainder = (unsigned)(tokens % denom);
  unsigned balance = grant + s->credit, limit = balance < s->maximum ? balance : s->maximum;
  if (request && limit > request)limit = request;
  if (limit < s->minimum)return -3;
  double view[3u * 1024u * 8u];
  memcpy(view, s->prev, blockbytes);
  memcpy(view + block, s->current, blockbytes);
  memset(view + 2u * block, 0, blockbytes);
  if (frames)memcpy(view + 2u * block, input, frames * ch * sizeof(double));
  unsigned next = (unsigned)cats_aac__attack_v1691(view, 3072, ch, 2), seq = s->seq == 1 ? 2u : s->seq == 2 ? (s->want || next ? 2u : 3u) : next ? 1u : 0u;
  uint8_t adts[8192], latm[CATS_AAC_STREAM_MAX_PACKET_V1638];
  cats_aac__time_context_v1729 ctx = {s->refinement_prior, s->refinement_prior_bytes, view, 1u,
                                      s->aus ? cats_aac__valid_block_v1729((s->aus - 1u) * 1024u, m.total_source_frames) : 0u,
                                      cats_aac__valid_block_v1729(s->aus * 1024u, m.total_source_frames)
                                     };
  size_t n = cats_aac__depth_au_v1691(view, ch, s->fi, s->config.mode, seq, s->config.codec.sample_rate, limit, adts + 7, &m.baseline_gain, &m.tns_filters, s->refinement_policy, &m.refinement, &ctx, s->quality_snr_db, &m.quality);
  if (!n || n + 7u > limit)return -3;
  n += 7u;
  unsigned cfg = ch >= 7 ? 0 : ch;
  cats_aac__adts(adts, s->fi, cfg, (unsigned)n);
  size_t z = n;
  const uint8_t *src = adts;
  if (s->config.container) {
    int config = !s->aus || (s->config.config_interval && s->aus % s->config.config_interval == 0);
    z = cats_aac__stream_loas_v1638(adts, n, s->fi, cfg, config, latm);
    if (!z)return -3;
    src = latm;
  }
  if (z > cap)return -3;
  m.index = s->aus;
  m.start_sample = s->aus * 1024u;
  m.bytes = z;
  m.adts_bytes = n;
  m.cap_bytes = limit;
  m.window_sequence = seq;
  m.adts_total_bytes = s->adts_bytes + n;
  m.credit_bytes = balance - (unsigned)n;
  if (m.credit_bytes > s->config.credit_bytes)m.credit_bytes = s->config.credit_bytes;
  m.final_packet = eof && s->aus == blocks_count;
  if (m.final_packet)m.end_padding = (unsigned)((blocks_count * 1024u) - m.total_source_frames);
  if (n - 7u > sizeof(s->refinement_prior))return -3;
  /* Publication point: no subsequent fallible work. */
  memcpy(s->refinement_prior, adts + 7, n - 7u);
  s->refinement_prior_bytes = n - 7u;
  memcpy(out, src, z);
  memcpy(s->prev, s->current, blockbytes);
  memcpy(s->current, view + 2u * block, blockbytes);
  s->input_frames = m.total_source_frames;
  s->input_blocks = blocks_count;
  s->aus++;
  s->adts_bytes = m.adts_total_bytes;
  s->seq = seq;
  s->want = next;
  s->eof = eof;
  s->done = m.final_packet;
  s->credit = m.credit_bytes;
  s->remainder = remainder;
  *meta = m;
  return 0;
}
static inline int cats_aac_depth_stream_push_v1691(cats_aac_depth_stream_v1691 *s, const int32_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_stream_packet_v1638 *meta)
{
  return cats_aac__depth_stream_push_v1692(s, pcm, 0, frames, end, request, out, cap, meta);
}
static inline int cats_aac_float_stream_init_v1692(cats_aac_depth_stream_v1691 *s, const cats_aac_stream_config_v1638 *c)
{
  int rc = cats_aac_depth_stream_init_v1691(s, c, 32);
  if (!rc)s->depth = 0;
  return rc;
}
static inline int cats_aac_float_stream_push_v1692(cats_aac_depth_stream_v1691 *s, const double *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_stream_packet_v1638 *meta)
{
  return cats_aac__depth_stream_push_v1692(s, pcm, 1, frames, end, request, out, cap, meta);
}

typedef struct cats_aac_depth_fmp4_stream_v1691 {
  cats_aac_depth_stream_v1691 encoder;
  uint32_t magic;
  unsigned fragment_aus, queued, sequence, initialized;
  uint64_t source_frames, total_bytes;
  size_t payload_bytes;
  unsigned sizes[CATS_AAC_FMP4_MAX_AUS_V1639];
  uint8_t payload[CATS_AAC_FMP4_MAX_PAYLOAD_V1639];
} cats_aac_depth_fmp4_stream_v1691;
static inline int cats_aac_depth_fmp4_init_v1691(cats_aac_depth_fmp4_stream_v1691 *s, const cats_aac_fmp4_config_v1639 *c, unsigned depth)
{
  if (!s || !c || c->encoder.container || !c->fragment_aus || c->fragment_aus > CATS_AAC_FMP4_MAX_AUS_V1639 || c->source_frames > UINT64_MAX - 2048u)return -1;
  cats_aac_depth_stream_v1691 e;
  if (cats_aac_depth_stream_init_v1691(&e, &c->encoder, depth))return -1;
  memset(s, 0, sizeof(*s));
  s->encoder = e;
  s->fragment_aus = c->fragment_aus;
  s->source_frames = c->source_frames;
  s->magic = CATS_AAC_DEPTH_FMP4_MAGIC_V1691;
  return 0;
}
static inline unsigned cats_aac_depth_fmp4_input_capacity_v1691(const cats_aac_depth_fmp4_stream_v1691 *s)
{
  return s && s->magic == CATS_AAC_DEPTH_FMP4_MAGIC_V1691 ? cats_aac_depth_stream_input_capacity_v1691(&s->encoder) : 0;
}
static inline int cats_aac_depth_fmp4_set_bitrate_v1691(cats_aac_depth_fmp4_stream_v1691 *s, unsigned bitrate)
{
  return s && s->magic == CATS_AAC_DEPTH_FMP4_MAGIC_V1691 ? cats_aac_depth_stream_set_bitrate_v1691(&s->encoder, bitrate) : -1;
}
static inline int cats_aac__depth_fmp4_push_v1692(cats_aac_depth_fmp4_stream_v1691 *s, const void *pcm, unsigned floating, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_fmp4_packet_v1639 *meta)
{
  if (!s || s->magic != CATS_AAC_DEPTH_FMP4_MAGIC_V1691 || !out || !meta || frames > 1024u || s->encoder.input_frames > UINT64_MAX - frames)return -1;
  uint64_t next = s->encoder.input_frames + frames;
  if (s->source_frames && (next > s->source_frames || (end && next != s->source_frames)))return -1;
  cats_aac_depth_stream_v1691 e = s->encoder;
  uint8_t adts[CATS_AAC_STREAM_MAX_PACKET_V1638];
  cats_aac_fmp4_packet_v1639 m;
  memset(&m, 0, sizeof(m));
  int rc = cats_aac__depth_stream_push_v1692(&e, pcm, floating, frames, end, request, adts, sizeof(adts), &m.audio);
  if (rc)return rc;
  m.total_bytes = s->total_bytes;
  if (!m.audio.bytes) {
    s->encoder = e;
    *meta = m;
    return 0;
  }
  if (m.audio.bytes <= 7u || m.audio.bytes - 7u > CATS_AAC_FMP4_MAX_RAW_V1639)return -3;
  size_t n = m.audio.bytes - 7u;
  unsigned count = s->queued + 1u, emit = count == s->fragment_aus || m.audio.final_packet;
  uint8_t init[4096], head[1024];
  size_t ni = 0, nh = 0, payload = s->payload_bytes + n;
  if (!s->initialized) {
    uint8_t asc[1024];
    size_t an = 0;
    unsigned rate, ch;
    if (cats_aac_adts_config(adts, m.audio.bytes, asc, sizeof(asc), &an, &rate, &ch) || rate != e.config.codec.sample_rate || ch != e.config.codec.channels)return -3;
    ni = cats_aac__fmp4_init_v1639(init, sizeof(init), asc, an, rate, ch, e.maximum - 7u, s->source_frames);
    if (!ni)return -3;
  }
  if (emit) {
    if (s->sequence == UINT32_MAX || m.audio.index < s->queued || m.audio.end_padding >= 1024u)return -3;
    m.fragment_sequence = s->sequence + 1u;
    m.fragment_aus = count;
    m.fragment_start_sample = (m.audio.index - s->queued) * 1024u;
    nh = cats_aac__fmp4_fragment_v1639(head, sizeof(head), m.fragment_sequence, m.fragment_start_sample, s->sizes, count, (unsigned)n, 1024u-m.audio.end_padding, payload);
    if (!nh)return -3;
    m.fragment_bytes = nh + payload;
  }
  m.init_bytes = ni;
  m.bytes = ni + m.fragment_bytes;
  if (m.bytes > cap || s->total_bytes > UINT64_MAX - m.bytes || payload > sizeof(s->payload))return -3;
  /* Publication point, only bounded copies remain. */
  if (ni)memcpy(out, init, ni);
  if (emit) {
    memcpy(out + ni, head, nh);
    memcpy(out + ni + nh, s->payload, s->payload_bytes);
    memcpy(out + ni + nh + s->payload_bytes, adts + 7, n);
    s->queued = 0;
    s->payload_bytes = 0;
    s->sequence = m.fragment_sequence;
  } else {
    memcpy(s->payload + s->payload_bytes, adts + 7, n);
    s->sizes[s->queued] = (unsigned)n;
    s->queued = count;
    s->payload_bytes = payload;
  }
  s->initialized = 1;
  s->encoder = e;
  s->total_bytes += m.bytes;
  m.total_bytes = s->total_bytes;
  *meta = m;
  return 0;
}
static inline int cats_aac_depth_fmp4_push_v1691(cats_aac_depth_fmp4_stream_v1691 *s, const int32_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_fmp4_packet_v1639 *meta)
{
  return cats_aac__depth_fmp4_push_v1692(s, pcm, 0, frames, end, request, out, cap, meta);
}
static inline int cats_aac_float_fmp4_init_v1692(cats_aac_depth_fmp4_stream_v1691 *s, const cats_aac_fmp4_config_v1639 *c)
{
  int rc = cats_aac_depth_fmp4_init_v1691(s, c, 32);
  if (!rc)s->encoder.depth = 0;
  return rc;
}
static inline int cats_aac_float_fmp4_push_v1692(cats_aac_depth_fmp4_stream_v1691 *s, const double *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_fmp4_packet_v1639 *meta)
{
  return cats_aac__depth_fmp4_push_v1692(s, pcm, 1, frames, end, request, out, cap, meta);
}



/* HE-AAC v1/v2 precision path. Reuse the legacy rate, SBR/PS and mux helpers;
 * control.ring is unused in this state. Depth=0
 * denotes normalized finite double input; other depths use signed int32.
 * For 16-bit input the new FIR and PS synthesis retain fractional values;
 * use the original v1640 API for historical bit-exact output. */
typedef struct cats_aac_he_depth_stream_v1692 {
  cats_aac_he_stream_v1640 control;
  unsigned depth;
  double ring[4][2048u * 2u];
} cats_aac_he_depth_stream_v1692;
static inline int cats_aac_he_depth_stream_init_v1692(cats_aac_he_depth_stream_v1692 *s, const cats_aac_he_stream_config_v1640 *c, unsigned depth)
{
  if (!s || (depth && depth != 16 && depth != 20 && depth != 24 && depth != 32))return -1;
  cats_aac_he_stream_v1640 e;
  if (cats_aac_he_stream_init_v1640(&e, c))return -1;
  memset(s, 0, sizeof(*s));
  s->control = e;
  s->depth = depth;
  return 0;
}
static inline unsigned cats_aac_he_depth_stream_input_capacity_v1692(const cats_aac_he_depth_stream_v1692 *s)
{
  return s ? cats_aac_he_stream_input_capacity_v1640(&s->control) : 0;
}
static inline int cats_aac_he_depth_stream_set_bitrate_v1692(cats_aac_he_depth_stream_v1692 *s, unsigned rate)
{
  return s ? cats_aac_he_stream_set_bitrate_v1640(&s->control, rate) : -1;
}
static inline int cats_aac_he_depth_stream_set_core_policy_v1761(cats_aac_he_depth_stream_v1692 *s, unsigned policy)
{
  return s ? cats_aac_he_stream_set_core_policy_v1761(&s->control, policy) : -1;
}
static inline int cats_aac_he_depth_stream_set_sbr_policy_v1777(cats_aac_he_depth_stream_v1692 *s, unsigned policy)
{
  return s ? cats_aac_he_stream_set_sbr_policy_v1777(&s->control, policy) : -1;
}
static inline int cats_aac__he_depth_push_v1692(cats_aac_he_depth_stream_v1692 *s, const void *pcm, unsigned floating, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_stream_packet_v1640 *meta)
{
  if (!s || s->control.magic != CATS_AAC_HE_STREAM_MAGIC_V1640 || ((s->depth == 0) != floating) || !meta || !out || s->control.done || end > 1 || frames > 2048u ||
      (frames && !pcm) || (!end && frames != 2048u) || (s->control.eof && (!end || frames)) || (!s->control.input_blocks && !frames) ||
      s->control.input_frames > UINT64_MAX - 8192u-frames || (request && request < 32u))return -1;
  cats_aac_he_stream_v1640 t = s->control;
  cats_aac_he_stream_packet_v1640 m;
  memset(&m, 0, sizeof(m));
  unsigned ch = t.config.codec.channels;
  double input[2048u * 2u];
  if (cats_aac__normalize_v1692(pcm, frames * ch, s->depth, input))return -1;
  if (frames) {
    t.input_blocks++;
    t.input_frames += frames;
  }
  t.eof |= end;
  m.consumed_frames = (unsigned)frames;
  m.total_source_frames = t.input_frames;
  m.priming_samples = CATS_AAC_HE_STREAM_PRIMING_V1640;
  m.credit_bytes = t.credit;
  m.total_adts_bytes = t.adts_bytes;
  m.total_bytes = t.total_bytes;
  if (!s->control.input_blocks) {
    memcpy(s->ring[0], input, frames * ch * sizeof(double));
    s->control = t;
    *meta = m;
    return 0;
  }
  if (t.aus >= UINT64_MAX / 2048u-1u || t.aus >= t.input_blocks + 2u || t.adts_bytes > UINT64_MAX - CATS_AAC_HE_STREAM_MAX_PACKET_V1640 || t.total_bytes > UINT64_MAX - CATS_AAC_HE_STREAM_MAX_PACKET_V1640)return -1;
  uint64_t begin = t.aus >= 2u ? t.aus - 2u : 0u;
  size_t len = (size_t)(t.input_frames - begin * 2048u);
  if (!len || len > 8192u || begin >= t.input_blocks || t.input_blocks - begin > 4u)return -1;
  double view[8192u * 2u];
  for (uint64_t b = begin; b < t.input_blocks; b++) {
    size_t off = (size_t)(b - begin) * 2048u, take = len - off;
    if (take > 2048u)take = 2048u;
    memcpy(view + off * ch, (frames && b == t.input_blocks - 1u) ? input : s->ring[b % 4u], take * ch * sizeof(double));
  }
  unsigned den = 8u * t.config.codec.sample_rate;
  uint64_t tokens = (uint64_t)t.config.codec.bitrate * 2048u+t.remainder;
  unsigned grant = (unsigned)(tokens / den), balance = grant + t.credit, limit = balance < t.maximum ? balance : t.maximum;
  if (request && limit > request)limit = request;
  uint8_t adts[CATS_AAC_HE_STREAM_MAX_PACKET_V1640], latm[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
  size_t n = cats_aac__he_stream_au_v1692(&t, view, 1, len, (size_t)(t.aus - begin), limit, adts, &m);
  if (!n || n > limit)return -3;
  size_t z = n;
  const uint8_t *src = adts;
  if (t.config.container) {
    z = cats_aac__he_stream_loas_v1640(adts, n, &t, latm);
    if (!z)return -3;
    src = latm;
  }
  if (z > cap)return -3;
  m.index = t.aus;
  m.start_sample = t.aus * 2048u;
  m.bytes = z;
  m.adts_bytes = n;
  m.cap_bytes = limit;
  t.aus++;
  t.adts_bytes += n;
  t.total_bytes += z;
  t.remainder = t.config.fractional ? (unsigned)(tokens % den) : 0;
  t.credit = balance - (unsigned)n;
  if (t.credit > t.config.credit_bytes)t.credit = t.config.credit_bytes;
  m.credit_bytes = t.credit;
  m.total_adts_bytes = t.adts_bytes;
  m.total_bytes = t.total_bytes;
  m.final_packet = t.eof && t.aus == t.input_blocks + 2u;
  t.done = m.final_packet;
  if (t.done)m.end_padding = (unsigned)(t.aus * 2048u-t.input_frames - m.priming_samples);
  memcpy(out, src, z);
  if (frames)memcpy(s->ring[(t.input_blocks - 1u) % 4u], input, frames * ch * sizeof(double));
  s->control = t;
  *meta = m;
  return 0;
}
static inline int cats_aac_he_depth_stream_push_v1692(cats_aac_he_depth_stream_v1692 *s, const int32_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_stream_packet_v1640 *meta)
{
  return cats_aac__he_depth_push_v1692(s, pcm, 0, frames, end, request, out, cap, meta);
}
static inline int cats_aac_he_float_stream_push_v1692(cats_aac_he_depth_stream_v1692 *s, const double *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_stream_packet_v1640 *meta)
{
  return cats_aac__he_depth_push_v1692(s, pcm, 1, frames, end, request, out, cap, meta);
}
typedef struct cats_aac_he_depth_fmp4_stream_v1692 {
  cats_aac_he_depth_stream_v1692 encoder;
  uint32_t magic;
  unsigned fragment_aus, queued, sequence, initialized;
  uint64_t source_frames, total_bytes;
  size_t payload_bytes;
  unsigned sizes[64];
  uint8_t payload[CATS_AAC_HE_FMP4_MAX_PAYLOAD_V1640];
} cats_aac_he_depth_fmp4_stream_v1692;
static inline int cats_aac_he_depth_fmp4_init_v1692(cats_aac_he_depth_fmp4_stream_v1692 *s, const cats_aac_he_fmp4_config_v1640 *c, unsigned depth)
{
  if (!s || !c || c->encoder.container || !c->fragment_aus || c->fragment_aus > 64u || c->source_frames > UINT64_MAX - 8192u)return -1;
  cats_aac_he_depth_stream_v1692 e;
  if (cats_aac_he_depth_stream_init_v1692(&e, &c->encoder, depth))return -1;
  memset(s, 0, sizeof(*s));
  s->encoder = e;
  s->fragment_aus = c->fragment_aus;
  s->source_frames = c->source_frames;
  s->magic = CATS_AAC_HE_FMP4_MAGIC_V1640;
  return 0;
}
static inline unsigned cats_aac_he_depth_fmp4_input_capacity_v1692(const cats_aac_he_depth_fmp4_stream_v1692 *s)
{
  return s && s->magic == CATS_AAC_HE_FMP4_MAGIC_V1640 ? cats_aac_he_depth_stream_input_capacity_v1692(&s->encoder) : 0;
}
static inline int cats_aac_he_depth_fmp4_set_bitrate_v1692(cats_aac_he_depth_fmp4_stream_v1692 *s, unsigned bitrate)
{
  return s && s->magic == CATS_AAC_HE_FMP4_MAGIC_V1640 ? cats_aac_he_depth_stream_set_bitrate_v1692(&s->encoder, bitrate) : -1;
}
static inline int cats_aac__he_depth_fmp4_push_v1692(cats_aac_he_depth_fmp4_stream_v1692 *s, const void *pcm, unsigned floating, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_fmp4_packet_v1640 *meta)
{
  if (!s || s->magic != CATS_AAC_HE_FMP4_MAGIC_V1640 || !out || !meta || frames > 2048u || s->encoder.control.input_frames > UINT64_MAX - frames)return -1;
  uint64_t next = s->encoder.control.input_frames + frames;
  if (s->source_frames && (next > s->source_frames || (end && next != s->source_frames)))return -1;
  cats_aac_he_depth_stream_v1692 e = s->encoder;
  uint8_t adts[CATS_AAC_HE_STREAM_MAX_PACKET_V1640];
  cats_aac_he_fmp4_packet_v1640 m;
  memset(&m, 0, sizeof(m));
  int rc = cats_aac__he_depth_push_v1692(&e, pcm, floating, frames, end, request, adts, sizeof(adts), &m.audio);
  if (rc)return rc;
  m.total_bytes = s->total_bytes;
  if (!m.audio.bytes) {
    s->encoder = e;
    *meta = m;
    return 0;
  }
  if (m.audio.bytes <= 7 || m.audio.bytes - 7 > 1536u)return -3;
  size_t n = m.audio.bytes - 7u;
  unsigned count = s->queued + 1u, emit = count == s->fragment_aus || m.audio.final_packet;
  uint8_t init[4096], head[1024];
  size_t ni = 0, nh = 0, payload = s->payload_bytes + n;
  if (!s->initialized) {
    uint8_t asc[7];
    size_t an = cats_aac__he_stream_asc_v1640(&e.control, asc, sizeof(asc));
    if (!an)return -3;
    ni = cats_aac__fmp4_init_ex_v1640(init, sizeof(init), asc, an, e.control.config.codec.sample_rate, e.control.config.codec.channels, e.control.maximum - 7u, s->source_frames, 2048u, CATS_AAC_HE_STREAM_PRIMING_V1640);
    if (!ni)return -3;
  }
  if (emit) {
    if (s->sequence == UINT32_MAX || m.audio.index < s->queued)return -3;
    m.fragment_sequence = s->sequence + 1u;
    m.fragment_aus = count;
    m.fragment_start_sample = (m.audio.index - s->queued) * 2048u;
    nh = cats_aac__fmp4_fragment_ex_v1640(head, sizeof(head), m.fragment_sequence, m.fragment_start_sample, s->sizes, count, (unsigned)n, 2048u, payload, 2048u);
    if (!nh)return -3;
    m.fragment_bytes = nh + payload;
  }
  m.init_bytes = ni;
  m.bytes = ni + m.fragment_bytes;
  if (m.bytes > cap || s->total_bytes > UINT64_MAX - m.bytes || payload > sizeof(s->payload))return -3;
  if (ni)memcpy(out, init, ni);
  if (emit) {
    memcpy(out + ni, head, nh);
    memcpy(out + ni + nh, s->payload, s->payload_bytes);
    memcpy(out + ni + nh + s->payload_bytes, adts + 7, n);
    s->queued = 0;
    s->payload_bytes = 0;
    s->sequence = m.fragment_sequence;
  } else {
    memcpy(s->payload + s->payload_bytes, adts + 7, n);
    s->sizes[s->queued] = (unsigned)n;
    s->queued = count;
    s->payload_bytes = payload;
  }
  s->initialized = 1;
  s->encoder = e;
  s->total_bytes += m.bytes;
  m.total_bytes = s->total_bytes;
  *meta = m;
  return 0;
}
static inline int cats_aac_he_depth_fmp4_push_v1692(cats_aac_he_depth_fmp4_stream_v1692 *s, const int32_t *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_fmp4_packet_v1640 *meta)
{
  return cats_aac__he_depth_fmp4_push_v1692(s, pcm, 0, frames, end, request, out, cap, meta);
}
static inline int cats_aac_he_float_fmp4_push_v1692(cats_aac_he_depth_fmp4_stream_v1692 *s, const double *pcm, size_t frames, unsigned end, unsigned request, uint8_t *out, size_t cap, cats_aac_he_fmp4_packet_v1640 *meta)
{
  return cats_aac__he_depth_fmp4_push_v1692(s, pcm, 1, frames, end, request, out, cap, meta);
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
#ifndef CATS_AAC_API_V1
#define CATS_AAC_API_V1

/* Whole-file lossy PCM output. Keep the legacy 16-bit default for callers. */
#ifndef CATS_AUDIO_DECODE_BITS
#define CATS_AUDIO_DECODE_BITS 16
#endif
#if CATS_AUDIO_DECODE_BITS != 16 && CATS_AUDIO_DECODE_BITS != 24 && CATS_AUDIO_DECODE_BITS != 32
#error "CATS_AUDIO_DECODE_BITS must be 16, 24 or 32"
#endif
static inline int cats_aac_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_aac_decode_info di;
  float *f = NULL;
  size_t count = 0, i;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  memset(&di, 0, sizeof di);
  const size_t max_pcm_bytes = (size_t)1 << 30;
  int rc;
  if (n >= 7 && ((src[0] == 0xFF && (src[1] & 0xF6) == 0xF0) || !memcmp(src, "ID3", 3))) {
    if (CATS_AUDIO_DECODE_BITS > 16) {
      rc = cats_aac__decode_adts(src, n, max_pcm_bytes, NULL, &out->pcm, CATS_AUDIO_DECODE_BITS, &count, &di);
      if (rc) return rc == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
      out->frames = count / di.channels;
      out->channels = di.channels;
      out->sample_rate = di.sample_rate;
      out->bits = CATS_AUDIO_DECODE_BITS;
      return CATS_OK;
    }
    rc = cats_aac_decode_adts(src, n, max_pcm_bytes, &f, &count, &di);
  } else if (n >= 8 && !memcmp(src + 4, "ftyp", 4)) {
    /* Use the same double-precision path as playback for plain and
     * fragmented tracks. Keep the compatibility path for partial files. */
    if (CATS_AUDIO_DECODE_BITS > 16) {
      cats_m4s_audio *a = cats_m4s_audio_open(src, n);
      if (a) {
        uint64_t fr = cats_m4s_audio_frames(a);
        if (a->ch && fr && fr <= max_pcm_bytes / sizeof(int32_t) / a->ch) {
          int32_t *pcm = (int32_t *)malloc((size_t)fr * a->ch * sizeof *pcm);
          if (!pcm) {
            cats_m4s_audio_close(a);
            return CATS_ERR_NOMEM;
          }
          if (cats_m4s__read_pcm(a, pcm, (size_t)fr, CATS_AUDIO_DECODE_BITS) == fr) {
            out->pcm = pcm;
            out->frames = (size_t)fr;
            out->channels = a->ch;
            out->sample_rate = a->rate;
            out->bits = CATS_AUDIO_DECODE_BITS;
            cats_m4s_audio_close(a);
            return CATS_OK;
          }
          free(pcm);
        }
        cats_m4s_audio_close(a);
      }
    }
    rc = cats_aac_decode_m4a(src, n, max_pcm_bytes, 1, &f, &count, &di, NULL);
    if (rc && rc != -2) {
      /* fragmented / truncated MP4: fall back to the streaming reader (handles moof/trun) */
      cats_m4s_audio *a = cats_m4s_audio_open(src, n);
      if (a) {
        uint64_t fr = cats_m4s_audio_frames(a);
        if (a->ch && fr && fr <= max_pcm_bytes / sizeof(float) / a->ch) {
          f = (float *)malloc((size_t)fr * a->ch * sizeof(float));
          if (f) {
            size_t got = cats_m4s_audio_read(a, f, (size_t)fr);
            if (got) {
              count = got * a->ch;
              di.channels = a->ch;
              di.sample_rate = a->rate;
              rc = 0;
            } else {
              free(f);
              f = NULL;
            }
          }
        }
        cats_m4s_audio_close(a);
      }
    }
  } else {
    return CATS_ERR_FORMAT;
  }
  if (rc || !di.channels) {
    free(f);
    return rc == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  }
  out->pcm = (int32_t *)malloc(count * sizeof(int32_t) + 4);
  if (!out->pcm) {
    free(f);
    return CATS_ERR_NOMEM;
  }
  const double scale = (double)(1u << (CATS_AUDIO_DECODE_BITS - 1));
  for (i = 0; i < count; i++) {
    double q = floor(f[i] * scale + 0.5);
    int32_t sample = (int32_t)(q >= scale ? scale - 1 : q < -scale ? -scale : q == q ? q : 0);
    out->pcm[i] = sample;
  }
  free(f);
  out->frames = count / di.channels;
  out->channels = di.channels;
  out->sample_rate = di.sample_rate;
  out->bits = CATS_AUDIO_DECODE_BITS;
  return CATS_OK;
}
static inline int cats_aac__audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n, int m4a)
{
  cats_aac_config c;
  cats_aac_stats st;
  int16_t *s16;
  int rc;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  c.sample_rate = in->sample_rate;
  c.channels = in->channels;
  c.bitrate = (unsigned)(opt && opt->bitrate > 0 ? opt->bitrate : 128000);
  s16 = cats__audio_s16(in);
  if (!s16) {
    return CATS_ERR_NOMEM;
  }
  rc = m4a ? cats_aac_encode_m4a(s16, in->frames * in->channels, &c, 0, out, out_n, &st, NULL, NULL)
       : cats_aac_encode_adts(s16, in->frames * in->channels, &c, out, out_n, &st);
  free(s16);
  return rc == -2 ? CATS_ERR_NOMEM : rc ? CATS_ERR_ENCODE : CATS_OK;
}
/* AAC-LC encoders. opt->bitrate in bit/s, default 128000. */
static inline int cats_aac_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  return cats_aac__audio_encode(in, opt, out, out_n, 0);
}
static inline int cats_aac_m4a_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  return cats_aac__audio_encode(in, opt, out, out_n, 1);
}
#endif /* CATS_AAC_API_V1 */

/* ==== cats common API (end) ==== */
