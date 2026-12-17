/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * ISO/IEC 11172-3 / 13818-3 MPEG-1/2 Audio Layers I, II and III native encoders.
 * Also supports the de facto MPEG-2.5 extension.
 * CBR and indexed VBR MP3, optional encoder reservoir and bandwise scaling.
 * Native Layers I/II/III decode; MP3 reservoir and stereo tools.
 * Layer III Huffman tables are the normative values of ISO/IEC 11172-3.
 * Standalone C99/C++11; libc/libm only. Numeric window/code tables follow
 * MPEG Audio Annex B (cross-checked against public table listings).
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_mpeg_audio_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_mpeg_audio_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_mpeg_audio_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_mpeg_audio_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: encode only (MP3); opt->bitrate in bit/s, default 128000.
 */
#ifndef CATS_MPEG_AUDIO_H
#define CATS_MPEG_AUDIO_H
#ifndef CATS_MP3_PCM_BITS
#define CATS_MP3_PCM_BITS 24   /* significant bits of the int32 PCM this decoder returns: 24, or 32 for full-scale int32 */
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  unsigned sample_rate, channels, bitrate;
} cats_mpeg_audio_config;
typedef struct {
  size_t frames, bytes, nonzero_coefficients, priming_samples, end_padding;
} cats_mpeg_audio_stats;
static const int32_t cats_mpeg_audio__window[257] = {
  0, -1, -1, -1, -1, -1, -1, -2, -2, -2, -2, -3, -3, -4, -4, -5, -5, -6, -7, -7, -8, -9, -10, -11, -13, -14, -16, -17, -19, -21, -24, -26,
  -29, -31, -35, -38, -41, -45, -49, -53, -58, -63, -68, -73, -79, -85, -91, -97, -104, -111, -117, -125, -132, -139, -147, -154, -161, -169, -176, -183, -190, -196, -202, -208,
  213, 218, 222, 225, 227, 228, 228, 227, 224, 221, 215, 208, 200, 189, 177, 163, 146, 127, 106, 83, 57, 29, -2, -36, -72, -111, -153, -197, -244, -294, -347, -401,
  -459, -519, -581, -645, -711, -779, -848, -919, -991, -1064, -1137, -1210, -1283, -1356, -1428, -1498, -1567, -1634, -1698, -1759, -1817, -1870, -1919, -1962, -2001, -2032, -2057, -2075, -2085, -2087, -2080, -2063,
  2037, 2000, 1952, 1893, 1822, 1739, 1644, 1535, 1414, 1280, 1131, 970, 794, 605, 402, 185, -45, -288, -545, -814, -1095, -1388, -1692, -2006, -2330, -2663, -3004, -3351, -3705, -4063, -4425, -4788,
  -5153, -5517, -5879, -6237, -6589, -6935, -7271, -7597, -7910, -8209, -8491, -8755, -8998, -9219, -9416, -9585, -9727, -9838, -9916, -9959, -9966, -9935, -9863, -9750, -9592, -9389, -9139, -8840, -8492, -8092, -7640, -7134,
  6574, 5959, 5288, 4561, 3776, 2935, 2037, 1082, 70, -998, -2122, -3300, -4533, -5818, -7154, -8540, -9975, -11455, -12980, -14548, -16155, -17799, -19478, -21189, -22929, -24694, -26482, -28289, -30112, -31947, -33791, -35640,
  -37489, -39336, -41176, -43006, -44821, -46617, -48390, -50137, -51853, -53534, -55178, -56778, -58333, -59838, -61289, -62684, -64019, -65290, -66494, -67629, -68692, -69679, -70590, -71420, -72169, -72835, -73415, -73908, -74313, -74630, -74856, -74992, 75038
};
/* ISO Layer III pair table 16 (tables 16..23 share tree, different linbits). */
static const uint16_t cats_mpeg_audio__h16[256] = {
  1, 5, 14, 44, 74, 63, 110, 93, 172, 149, 138, 242, 225, 195, 376, 17,
  3, 4, 12, 20, 35, 62, 53, 47, 83, 75, 68, 119, 201, 107, 207, 9,
  15, 13, 23, 38, 67, 58, 103, 90, 161, 72, 127, 117, 110, 209, 206, 16,
  45, 21, 39, 69, 64, 114, 99, 87, 158, 140, 252, 212, 199, 387, 365, 26,
  75, 36, 68, 65, 115, 101, 179, 164, 155, 264, 246, 226, 395, 382, 362, 9,
  66, 30, 59, 56, 102, 185, 173, 265, 142, 253, 232, 400, 388, 378, 445, 16,
  111, 54, 52, 100, 184, 178, 160, 133, 257, 244, 228, 217, 385, 366, 715, 10,
  98, 48, 91, 88, 165, 157, 148, 261, 248, 407, 397, 372, 380, 889, 884, 8,
  85, 84, 81, 159, 156, 143, 260, 249, 427, 401, 392, 383, 727, 713, 708, 7,
  154, 76, 73, 141, 131, 256, 245, 426, 406, 394, 384, 735, 359, 710, 352, 11,
  139, 129, 67, 125, 247, 233, 229, 219, 393, 743, 737, 720, 885, 882, 439, 4,
  243, 120, 118, 115, 227, 223, 396, 746, 742, 736, 721, 712, 706, 223, 436, 6,
  202, 224, 222, 218, 216, 389, 386, 381, 364, 888, 443, 707, 440, 437, 1728, 4,
  747, 211, 210, 208, 370, 379, 734, 723, 714, 1735, 883, 877, 876, 3459, 865, 2,
  377, 369, 102, 187, 726, 722, 358, 711, 709, 866, 1734, 871, 3458, 870, 434, 0,
  12, 10, 7, 11, 10, 17, 11, 9, 13, 12, 10, 7, 5, 3, 1, 3
};
/* Lengths include sign bits; remove those when writing the tree code. */
static const uint8_t cats_mpeg_audio__l16[256] = {
  1, 5, 7, 9, 10, 10, 11, 11, 12, 12, 12, 13, 13, 13, 14, 10,
  4, 6, 8, 9, 10, 11, 11, 11, 12, 12, 12, 13, 14, 13, 14, 10,
  7, 8, 9, 10, 11, 11, 12, 12, 13, 12, 13, 13, 13, 14, 14, 11,
  9, 9, 10, 11, 11, 12, 12, 12, 13, 13, 14, 14, 14, 15, 15, 12,
  10, 10, 11, 11, 12, 12, 13, 13, 13, 14, 14, 14, 15, 15, 15, 11,
  10, 10, 11, 11, 12, 13, 13, 14, 13, 14, 14, 15, 15, 15, 16, 12,
  11, 11, 11, 12, 13, 13, 13, 13, 14, 14, 14, 14, 15, 15, 16, 12,
  11, 11, 12, 12, 13, 13, 13, 14, 14, 15, 15, 15, 15, 17, 17, 12,
  11, 12, 12, 13, 13, 13, 14, 14, 15, 15, 15, 15, 16, 16, 16, 12,
  12, 12, 12, 13, 13, 14, 14, 15, 15, 15, 15, 16, 15, 16, 15, 13,
  12, 13, 12, 13, 14, 14, 14, 14, 15, 16, 16, 16, 17, 17, 16, 12,
  13, 13, 13, 13, 14, 14, 15, 16, 16, 16, 16, 16, 16, 15, 16, 13,
  13, 14, 14, 14, 14, 15, 15, 15, 15, 17, 16, 16, 16, 16, 18, 13,
  15, 14, 14, 14, 15, 15, 16, 16, 16, 18, 17, 17, 17, 19, 17, 13,
  14, 15, 13, 14, 16, 16, 15, 16, 16, 17, 18, 17, 19, 17, 16, 13,
  10, 10, 10, 11, 11, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13, 10
};
static const uint8_t cats_mpeg_audio__lin[8] = {1, 2, 3, 4, 6, 8, 10, 13};
typedef struct {
  uint8_t *p;
  size_t bit, limit;
  int bad;
} cats_mpeg_audio__bw;
static inline void cats_mpeg_audio__put(cats_mpeg_audio__bw *b, unsigned n, unsigned v)
{
  if (b->bad)return;
  if (n > 32 || n > b->limit - b->bit) {
    b->bad = 1;
    return;
  }
  for (unsigned i = n; i; i--) {
    size_t k = b->bit++;
    b->p[k / 8] |= (uint8_t)(((v >> (i - 1)) & 1u) << (7 - (k % 8)));
  }
}
static inline unsigned cats_mpeg_audio__abs(int v)
{
  return (unsigned)(v < 0 ? -v : v);
}
/* Direct ISO analysis filter bank with a 512-sample delay line, then the
 * 36-sample long MDCT. Odd subbands invert odd time samples. */
typedef struct {
  double window[512], cosine[32][64], mdct[18][36], cs[8], ca[8];
} cats_mpeg_audio__tables;
static inline void cats_mpeg_audio__init(cats_mpeg_audio__tables *t)
{
  const double pi = 3.14159265358979323846;
  static const double ci[8] = {-0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037};
  for (unsigned i = 0; i < 512; i++) {
    int v = cats_mpeg_audio__window[i <= 256 ? i : 512 - i];
    if (i > 256 && (i % 64))v = -v;
    t->window[i] = v / 2097152.0;
  }
  for (unsigned k = 0; k < 32; k++)for (unsigned i = 0; i < 64; i++)t->cosine[k][i] = cos(pi * (2 * k + 1) * ((double)i - 16) / 64);
  for (unsigned k = 0; k < 18; k++)for (unsigned i = 0; i < 36; i++)t->mdct[k][i] = sin(pi * (i + 0.5) / 36) * cos(pi / 18 * (i + 0.5 + 9) * (k + 0.5)) / 9.0;
  for (unsigned i = 0; i < 8; i++) {
    t->cs[i] = 1 / sqrt(1 + ci[i] * ci[i]);
    t->ca[i] = ci[i] * t->cs[i];
  }
}
/* v1730: normalized double PCM is shared by all three native streaming
 * encoders. Legacy batch callers keep their exact PCM16 interpretation. */
static inline double cats_mpeg_audio__sample_v1730(const void *pcm, unsigned normalized, size_t i)
{
  return normalized ? ((const double*)pcm)[i] : ((const int16_t*)pcm)[i] / 32768.0;
}
static inline void cats_mpeg_audio__transform_v1730(const cats_mpeg_audio__tables *t, const void *pcm, unsigned normalized, size_t frames, unsigned channels, unsigned ch, size_t base, double history[32][18], double *xr)
{
  double next[32][18];
  for (unsigned slot = 0; slot < 18; slot++) {
    double y[64];
    size_t end = base + slot * 32 + 31;
    for (unsigned i = 0; i < 64; i++) {
      double a = 0;
      for (unsigned j = i; j < 512; j += 64) {
        if (end >= j && end - j < frames)a += cats_mpeg_audio__sample_v1730(pcm, normalized, (end - j) * channels + ch) * t->window[j];
      }
      y[i] = a;
    }
    for (unsigned k = 0; k < 32; k++) {
      double a = 0;
      for (unsigned i = 0; i < 64; i++)a += y[i] * t->cosine[k][i];
      next[k][slot] = ((k & slot & 1) ? -a : a);
    }
  }
  for (unsigned k = 0; k < 32; k++)for (unsigned f = 0; f < 18; f++) {
      double a = 0;
      for (unsigned i = 0; i < 18; i++)a += history[k][i] * t->mdct[f][i] + next[k][i] * t->mdct[f][i + 18];
      xr[k * 18 + f] = a;
    }
  memcpy(history, next, sizeof next);
  /* Inverse of decoder anti-alias butterfly. */
  for (unsigned k = 1; k < 32; k++)for (unsigned j = 0; j < 8; j++) {
      unsigned lo = k * 18 - 1 - j, hi = k * 18 + j;
      double a = xr[lo], b = xr[hi];
      xr[lo] = a * t->cs[j] + b * t->ca[j];
      xr[hi] = b * t->cs[j] - a * t->ca[j];
    }
}
static inline void cats_mpeg_audio__transform(const cats_mpeg_audio__tables *t, const int16_t *pcm, size_t frames, unsigned channels, unsigned ch, size_t base, double history[32][18], double *xr)
{
  cats_mpeg_audio__transform_v1730(t, pcm, 0, frames, channels, ch, base, history, xr);
}
typedef struct {
  int q[576];
  unsigned gain, big, book[3], bits, nz, quad_end;
} cats_mpeg_audio__granule;
static inline unsigned cats_mpeg_audio__pairbits(unsigned a, unsigned b, unsigned book)
{
  if (book == 0)return 0;
  if (book == 1) {
    static const unsigned l[] = {1, 4, 3, 5};
    return l[a * 2 + b];
  }
  unsigned lin = cats_mpeg_audio__lin[book - 16], x = a > 15 ? 15 : a, y = b > 15 ? 15 : b;
  return cats_mpeg_audio__l16[x * 16 + y] + lin * ((a >= 15) + (b >= 15));
}
static inline void cats_mpeg_audio__pair(cats_mpeg_audio__bw *b, int u, int v, unsigned book)
{
  unsigned a = cats_mpeg_audio__abs(u), c = cats_mpeg_audio__abs(v);
  if (!book)return;
  if (book == 1) {
    static const uint8_t code[] = {1, 1, 1, 0};
    unsigned n = cats_mpeg_audio__pairbits(a, c, 1) - (a != 0) - (c != 0);
    cats_mpeg_audio__put(b, n, code[a * 2 + c]);
    if (a)cats_mpeg_audio__put(b, 1, u < 0);
    if (c)cats_mpeg_audio__put(b, 1, v < 0);
    return;
  }
  unsigned lin = cats_mpeg_audio__lin[book - 16], x = a > 15 ? 15 : a, y = c > 15 ? 15 : c, idx = x * 16 + y;
  cats_mpeg_audio__put(b, cats_mpeg_audio__l16[idx] - (a != 0) - (c != 0), cats_mpeg_audio__h16[idx]);
  if (a >= 15)cats_mpeg_audio__put(b, lin, a - 15);
  if (a)cats_mpeg_audio__put(b, 1, u < 0);
  if (c >= 15)cats_mpeg_audio__put(b, lin, c - 15);
  if (c)cats_mpeg_audio__put(b, 1, v < 0);
}
/* Region boundaries for region0_count=7, region1_count=7. */
static const unsigned cats_mpeg_audio__regions[9][2] = {{36, 162}, {36, 156}, {36, 194}, {54, 238}, {54, 232}, {54, 238}, {54, 238}, {54, 238}, {108, 476}};
static inline unsigned cats_mpeg_audio__book(const int *q, unsigned start, unsigned end)
{
  unsigned peak = 0;
  for (unsigned i = start; i < end; i++) {
    unsigned a = cats_mpeg_audio__abs(q[i]);
    if (a > peak)peak = a;
  }
  if (peak <= 1)return peak;
  unsigned book = 16;
  while (book < 23 && peak > 15u+((1u << cats_mpeg_audio__lin[book - 16]) - 1u))book++;
  return book;
}
static inline unsigned cats_mpeg_audio__region(unsigned i, const unsigned *boundary)
{
  return i < boundary[0] ? 0 : i < boundary[1] ? 1 : 2;
}
static inline void cats_mpeg_audio__quant(const double *xr, unsigned budget, const unsigned *boundary, cats_mpeg_audio__granule *g)
{
  double pow34[576];
  double peak34 = 0;
  for (unsigned i = 0; i < 576; i++) {
    pow34[i] = pow(fabs(xr[i]), 0.75);
    if (pow34[i] > peak34)peak34 = pow34[i];
  }
  double min_gain = peak34 > 0 ? 210.0 + 16.0 / 3.0 * log(peak34 / 8206.0) / log(2.0) : 0;
  unsigned start = min_gain > 1 ? (unsigned)(min_gain - 1) : 0;
  for (unsigned gain = start; gain <= 255; gain++) {
    double f = pow(2.0, (210.0 - gain) * 3.0 / 16.0);
    unsigned last = 0, nz = 0, last_big = 0;
    int overflow = 0;
    for (unsigned i = 0; i < 576; i++) {
      double v = pow34[i] * f + 0.4054;
      if (v >= 8207) {
        overflow = 1;
        break;
      }
      unsigned a = (unsigned)v;
      g->q[i] = xr[i] < 0 ? -(int)a : (int)a;
      if (a) {
        last = i + 1;
        nz++;
        if (a > 1)last_big = i + 1;
      }
    }
    if (overflow)continue;
    unsigned pair_end = (last + 1) / 2 * 2, base = (last_big + 1) / 2 * 2, quad_end = base + ((last > base ? last - base : 0) +3) / 4 * 4;
    if (quad_end > 576) {
      base += 2;
      quad_end = base + ((last > base ? last - base : 0) +3) / 4 * 4;
    }
    unsigned best = UINT32_MAX, best_big = 0, best_end = 0, best_book[3] = {0, 0, 0};
    /* Compare all-pair vs count1 suffix. Book 33 uses four fixed bits plus signs. */
    for (unsigned mode = 0; mode < 2; mode++) {
      unsigned e = mode ? base : pair_end, qe = mode ? quad_end : e;
      unsigned a = boundary[0] < e ? boundary[0] : e, b = boundary[1] < e ? boundary[1] : e;
      unsigned books[3] = {cats_mpeg_audio__book(g->q, 0, a), cats_mpeg_audio__book(g->q, a, b), cats_mpeg_audio__book(g->q, b, e)}, bits = 0;
      for (unsigned i = 0; i < e; i += 2)bits += cats_mpeg_audio__pairbits(cats_mpeg_audio__abs(g->q[i]), cats_mpeg_audio__abs(g->q[i + 1]), books[cats_mpeg_audio__region(i, boundary)]);
      for (unsigned i = e; i < qe; i += 4) {
        bits += 4;
        for (unsigned j = 0; j < 4; j++)bits += g->q[i + j] != 0;
      }
      if (bits < best) {
        best = bits;
        best_big = e / 2;
        best_end = qe;
        memcpy(best_book, books, sizeof books);
      }
    }
    if (best <= budget) {
      g->gain = gain;
      g->big = best_big;
      g->quad_end = best_end;
      memcpy(g->book, best_book, sizeof best_book);
      g->bits = best;
      g->nz = nz;
      return;
    }
  }
  memset(g, 0, sizeof *g);
  g->gain = 255;
}
/* ISO MPEG-1/2 Layer III and MPEG-2.5. PCM scalar sample count; nonempty mono/stereo,
 * bitrate in bits/s from the standard table. Exact CBR frame padding.
 * No bit reservoir, short blocks, scalefactors, joint stereo or ID3/Xing.
 * Caller owns *out (free). Return 0, -1 invalid input, -2 allocation. */
static inline int cats_mpeg_audio_encode_mp3(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats)
{
  static const unsigned rates[9] = {44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000}, br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, br2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  if (!pcm || !samples || !c || !out || !out_bytes || c->channels < 1 || c->channels > 2 || samples % c->channels)return -1;
  unsigned ri = 0, bi = 1;
  while (ri < 9 && rates[ri] != c->sample_rate)ri++;
  if (ri == 9)return -1;
  unsigned ver = ri < 3 ? 3 : ri < 6 ? 2 : 0, sr = ri % 3, granules = ver == 3 ? 2 : 1, frame_samples = granules * 576;
  const unsigned *br = ver == 3 ? br1 : br2,*boundary = cats_mpeg_audio__regions[ri];
  unsigned br_limit = ver == 0 ? 9 : 15;
  while (bi < br_limit && br[bi] * 1000 != c->bitrate)bi++;
  if (bi == br_limit)return -1;
  unsigned ch = c->channels;
  size_t n = samples / ch, delay = 1057; /* filterbank + hybrid overlap; verified below */
  if (n > SIZE_MAX - 2 * 1152)return -1;
  size_t frames = (n + delay + frame_samples - 1) / frame_samples;
  if (frames < 2)frames = 2;
  unsigned unit = 72 * granules * c->bitrate / c->sample_rate, rem = 72 * granules * c->bitrate % c->sample_rate;
  if (frames > SIZE_MAX / (unit + 1))return -1;
  uint8_t *data = (uint8_t*)calloc(frames, unit + 1);
  if (!data)return -2;
  cats_mpeg_audio__tables t;
  cats_mpeg_audio__init(&t);
  double history[2][32][18] = {{{0}}};
  size_t at = 0;
  unsigned acc = 0;
  cats_mpeg_audio_stats st = {frames, 0, 0, delay, frames*frame_samples - n - delay};
  for (size_t f = 0; f < frames; f++) {
    acc += rem;
    unsigned pad = acc >= c->sample_rate;
    if (pad)acc -= c->sample_rate;
    unsigned len = unit + pad, side = ver == 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17);
    cats_mpeg_audio__bw b = {data + at, 0, (size_t)len * 8, 0};
    cats_mpeg_audio__put(&b, 11, 0x7ff);
    cats_mpeg_audio__put(&b, 2, ver);
    cats_mpeg_audio__put(&b, 2, 1);
    cats_mpeg_audio__put(&b, 1, 1);
    cats_mpeg_audio__put(&b, 4, bi);
    cats_mpeg_audio__put(&b, 2, sr);
    cats_mpeg_audio__put(&b, 1, pad);
    cats_mpeg_audio__put(&b, 1, 0);
    cats_mpeg_audio__put(&b, 2, ch == 1 ? 3 : 0);
    cats_mpeg_audio__put(&b, 6, 0);
    cats_mpeg_audio__put(&b, ver == 3 ? 9 : 8, 0);
    cats_mpeg_audio__put(&b, ver == 3 ? (ch == 1 ? 5 : 3) : ch, 0);
    if (ver == 3)cats_mpeg_audio__put(&b, 4 * ch, 0);
    cats_mpeg_audio__granule g[2][2];
    unsigned remaining = (len - 4 - side) * 8, units = granules * ch;
    for (unsigned gr = 0; gr < granules; gr++)for (unsigned k = 0; k < ch; k++) {
        double xr[576];
        cats_mpeg_audio__transform(&t, pcm, n, ch, k, f * frame_samples + gr * 576, history[k], xr);
        unsigned budget = remaining / units;
        if (budget > 4095)budget = 4095;
        cats_mpeg_audio__quant(xr, budget, boundary, &g[gr][k]);
        cats_mpeg_audio__granule *p = &g[gr][k];
        remaining -= p->bits;
        units--;
        st.nonzero_coefficients += p->nz;
        cats_mpeg_audio__put(&b, 12, p->bits);
        cats_mpeg_audio__put(&b, 9, p->big);
        cats_mpeg_audio__put(&b, 8, p->gain);
        cats_mpeg_audio__put(&b, ver == 3 ? 4 : 9, 0);
        cats_mpeg_audio__put(&b, 1, 0);
        for (unsigned i = 0; i < 3; i++)cats_mpeg_audio__put(&b, 5, p->book[i]);
        cats_mpeg_audio__put(&b, 4, 7);
        cats_mpeg_audio__put(&b, 3, 7);
        if (ver == 3)cats_mpeg_audio__put(&b, 1, 0);
        cats_mpeg_audio__put(&b, 1, 0);
        cats_mpeg_audio__put(&b, 1, 1);
      }
    if (b.bit != (4u+side) * 8u) {
      free(data);
      return -1;
    }
    for (unsigned gr = 0; gr < granules; gr++)for (unsigned k = 0; k < ch; k++) {
        cats_mpeg_audio__granule *p = &g[gr][k];
        for (unsigned i = 0; i < 2 * p->big; i += 2)cats_mpeg_audio__pair(&b, p->q[i], p->q[i + 1], p->book[cats_mpeg_audio__region(i, boundary)]);
        for (unsigned i = 2 * p->big; i < p->quad_end; i += 4) {
          unsigned pattern = 0;
          for (unsigned j = 0; j < 4; j++)pattern = (pattern << 1) | (p->q[i + j] != 0);
          cats_mpeg_audio__put(&b, 4, 15 - pattern);
          for (unsigned j = 0; j < 4; j++)if (p->q[i + j])cats_mpeg_audio__put(&b, 1, p->q[i + j] < 0);
        }
      }
    if (b.bad) {
      free(data);
      return -1;
    }
    at += len;
  }
  st.bytes = at;
  *out = data;
  *out_bytes = at;
  if (stats) * stats = st;
  return 0;
}
/* v1386: Layer I/II share the Layer III analysis window and cosine bank.
 * ISO/IEC 11172-3 and 13818-3: independent frames, no joint stereo/CRC.
 * Layer II allocation groups reproduce normative quantizer mappings. */
static inline void cats_mpeg_audio__analysis_v1730(const cats_mpeg_audio__tables *t, const void *pcm, unsigned normalized, size_t frames, unsigned channels, unsigned ch, size_t end, double *sb)
{
  double y[64];
  for (unsigned i = 0; i < 64; i++) {
    double a = 0;
    for (unsigned j = i; j < 512; j += 64)if (end >= j && end - j < frames)a += cats_mpeg_audio__sample_v1730(pcm, normalized, (end - j) * channels + ch) * t->window[j];
    y[i] = a;
  }
  for (unsigned k = 0; k < 32; k++) {
    double a = 0;
    for (unsigned i = 0; i < 64; i++)a += y[i] * t->cosine[k][i];
    sb[k] = a;
  }
}
static inline void cats_mpeg_audio__analysis(const cats_mpeg_audio__tables *t, const int16_t *pcm, size_t frames, unsigned channels, unsigned ch, size_t end, double *sb)
{
  cats_mpeg_audio__analysis_v1730(t, pcm, 0, frames, channels, ch, end, sb);
}
static const uint8_t cats_mpeg_audio__l2_nbits[8] = {4, 4, 3, 2, 4, 3, 4, 2};
static const int8_t cats_mpeg_audio__l2_class[8][16] = {
  {-1, 0, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16},
  {-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 16},
  {-1, 0, 1, 2, 3, 4, 5, 16}, {-1, 0, 1, 16},
  {-1, 0, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
  {-1, 0, 1, 3, 4, 5, 6, 7}, {-1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14}, {-1, 0, 1, 3}
};
static const unsigned cats_mpeg_audio__l2_steps[17] = {3, 5, 7, 9, 15, 31, 63, 127, 255, 511, 1023, 2047, 4095, 8191, 16383, 32767, 65535};
static const int8_t cats_mpeg_audio__l2_bits[17] = {-5, -7, 3, -10, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
static inline unsigned cats_mpeg_audio__l2_group(unsigned table, unsigned band)
{
  if (table < 2)return band < 3 ? 0 : band < 11 ? 1 : band < 23 ? 2 : 3;
  if (table < 4)return band < 2 ? 4 : 5;
  return band < 4 ? 6 : band < 11 ? 5 : 7;
}
static inline unsigned cats_mpeg_audio__sample_code(double x, double scale, unsigned levels)
{
  double v = (x / scale + 1) * 0.5 * levels;
  if (v <= 0)return 0;
  if (v >= levels)return levels - 1;
  return (unsigned)v;
}
static inline unsigned cats_mpeg_audio__sf(double peak, const double *sf)
{
  unsigned i = 0;
  while (i < 62 && sf[i + 1] >= peak)i++;
  return i;
}
static inline unsigned cats_mpeg_audio__cost(unsigned layer, unsigned group, unsigned allocation, unsigned scfsi)
{
  if (!allocation)return 0;
  if (layer == 1)return 6 + 12 * (allocation + 1);
  int b = cats_mpeg_audio__l2_bits[(unsigned)cats_mpeg_audio__l2_class[group][allocation]];
  return (scfsi == 2 ? 8 : scfsi ? 14 : 20) + (unsigned)(b < 0 ? -12 * b : 36 * b);
}
static inline unsigned cats_mpeg_audio__levels(unsigned layer, unsigned group, unsigned allocation)
{
  if (layer == 1)return (1u << (allocation + 1)) - 1;
  return cats_mpeg_audio__l2_steps[(unsigned)cats_mpeg_audio__l2_class[group][allocation]];
}
/* Energy reduction per added bit, measured with actual requantization.
 * Repeated greedy choice is deterministic; no psychoacoustic assumptions. */
static inline double cats_mpeg_audio__err(const double *samples, unsigned slots, const double *sc, unsigned levels)
{
  double e = 0;
  for (unsigned j = 0; j < slots; j++) {
    double x = samples[j], r = 0;
    if (levels) {
      unsigned v = cats_mpeg_audio__sample_code(x, sc[j / 12], levels);
      r = sc[j / 12] * (2.0 * v + 1.0 - levels) / levels;
    }
    double d = x - r;
    e += d * d;
  }
  return e;
}
/* v1415: intensity stereo shares one quantized sample stream above a
 * signalled joint-stereo bound, but preserves independent scale factors.
 * Least-squares common quantizer input accounts for unequal channel gains. */
static inline unsigned cats_mpeg_audio__joint_code(double l, double r, double sl, double sr, unsigned levels)
{
  double v = (l * sl + r * sr) / (sl * sl + sr * sr);
  return cats_mpeg_audio__sample_code(v, 1.0, levels);
}
static inline double cats_mpeg_audio__joint_err(const double *l, const double *r, unsigned slots, const double *sl, const double *sr, unsigned levels)
{
  double e = 0;
  for (unsigned j = 0; j < slots; j++) {
    double a = l[j], b = r[j];
    if (levels) {
      unsigned k = j / 12, v = cats_mpeg_audio__joint_code(a, b, sl[k], sr[k], levels);
      double z = (2.0 * v + 1.0 - levels) / levels;
      a -= sl[k] * z;
      b -= sr[k] * z;
    }
    e += a * a + b * b;
  }
  return e;
}
static inline unsigned cats_mpeg_audio__joint_cost(unsigned layer, unsigned g, unsigned a, unsigned sc0, unsigned sc1)
{
  if (!a)return 0;
  return cats_mpeg_audio__cost(layer, g, a, sc0) + (layer == 1 ? 6 : sc1 == 2 ? 8 : sc1 ? 14 : 20);
}
typedef struct {
  double error;
  size_t nz;
} cats_mpeg_audio__frame_measure;
typedef struct {
  size_t mode_frames[5];
  double independent_sse, selected_sse;
} cats_mpeg_audio_joint_stats;
static inline unsigned cats_mpeg_audio__crc16(const uint8_t *p, size_t bit, size_t count, unsigned crc);
/* v1642: shared single-frame Layer I/II layout and encoder. */
typedef struct {
  unsigned layer, ch, lsf, sr, bi, table, bands, slots, fs, base, rem, unit;
} cats_mpeg_audio__l12_layout_v1642;
static inline int cats_mpeg_audio__l12_layout_init_v1642(const cats_mpeg_audio_config *c, unsigned layer, cats_mpeg_audio__l12_layout_v1642 *layout)
{
  static const unsigned rates[3] = {44100, 48000, 32000};
  static const unsigned br[2][2][14] = {{{32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448}, {32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256}}, {{32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384}, {8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}}};
  if (!c || !layout || (layer != 1 && layer != 2) || (c->channels != 1 && c->channels != 2))return -1;
  unsigned sr = 0, lsf = 0, bi = 0, ch = c->channels, slots = layer == 1 ? 12 : 36, frame_samples = slots * 32;
  for (lsf = 0; lsf < 2; lsf++) {
    for (sr = 0; sr < 3; sr++)if (c->sample_rate == rates[sr] / (1u << lsf))break;
    if (sr < 3)break;
  }
  if (lsf == 2)return -1;
  for (bi = 0; bi < 14; bi++) {
    if (c->bitrate == 1000 * br[layer - 1][lsf][bi])break;
  }
  if (bi == 14)return -1;
  unsigned kb = c->bitrate / 1000, per = kb / ch;
  /* MPEG-1 Layer II permits these bitrate/mode combinations. */
  if (layer == 2 && !lsf && ((ch == 1 && kb > 192) || (ch == 2 && (kb == 32 || kb == 48 || kb == 56 || kb == 80))))return -1;
  unsigned table = lsf ? 4 : ((c->sample_rate == 48000 && per >= 56) || (per >= 56 && per <= 80)) ? 0 : (c->sample_rate != 48000 && per >= 96) ? 1 : (c->sample_rate != 32000 && per <= 48) ? 2 : 3;
  static const unsigned limits[5] = {27, 30, 8, 12, 30};
  unsigned bands = layer == 1 ? 32 : limits[table];
  unsigned factor = layer == 1 ? 12 : 144, unit = layer == 1 ? 4 : 1;
  uint64_t numerator = (uint64_t)factor * c->bitrate;
  cats_mpeg_audio__l12_layout_v1642 x = {layer, ch, lsf, sr, bi, table, bands, slots, frame_samples, (unsigned)(numerator / c->sample_rate), (unsigned)(numerator % c->sample_rate), unit};
  *layout = x;
  return 0;
}
static inline unsigned cats_mpeg_audio__l12_fixed_v1642(const cats_mpeg_audio__l12_layout_v1642 *l, unsigned joint, unsigned protect)
{
  unsigned bound = joint && joint < l->bands ? joint : l->bands, fixed = 32 + 16 * protect;
  for (unsigned b = 0; b < l->bands; b++)fixed += (l->layer == 1 ? 4 : cats_mpeg_audio__l2_nbits[cats_mpeg_audio__l2_group(l->table, b)]) * (b < bound ? l->ch : 1);
  return fixed;
}
static inline int cats_mpeg_audio__l12_frame_v1730(const cats_mpeg_audio__l12_layout_v1642 *l, const cats_mpeg_audio__tables *t, const double *sf, const void *pcm, unsigned normalized, size_t n, size_t base_sample, unsigned joint, unsigned protect, unsigned pad, uint8_t *p, cats_mpeg_audio__frame_measure *measure)
{
  unsigned layer = l->layer, ch = l->ch, lsf = l->lsf, sr = l->sr, bi = l->bi, table = l->table, bands = l->bands, slots = l->slots, bound = joint && joint < bands ? joint : bands, len = (l->base + pad) * l->unit;
  memset(p, 0, len);
  double sb[2][32][36], sc[2][32][3], error[2][32];
  unsigned sfi[2][32][3], scfsi[2][32], a[2][32] = {{0}}, g[32], nb[32];
  unsigned fixed = 32 + 16 * protect;
  for (unsigned b = 0; b < bands; b++) {
    g[b] = cats_mpeg_audio__l2_group(table, b);
    nb[b] = layer == 1 ? 4 : cats_mpeg_audio__l2_nbits[g[b]];
    fixed += nb[b] * (b < bound ? ch : 1);
  }
  if (fixed > len * 8) {
    return -1;
  }
  unsigned available = len * 8 - fixed;
  for (unsigned k = 0; k < ch; k++) {
    for (unsigned j = 0; j < slots; j++) {
      double tmp[32];
      cats_mpeg_audio__analysis_v1730(t, pcm, normalized, n, ch, k, base_sample + j * 32 + 31, tmp);
      for (unsigned b = 0; b < bands; b++)sb[k][b][j] = tmp[b];
    }
    for (unsigned b = 0; b < bands; b++) {
      for (unsigned gr = 0; gr < slots / 12; gr++) {
        double peak = 0;
        for (unsigned j = 0; j < 12; j++) {
          double v = fabs(sb[k][b][gr * 12 + j]);
          if (v > peak)peak = v;
        }
        sfi[k][b][gr] = cats_mpeg_audio__sf(peak, sf);
        sc[k][b][gr] = sf[sfi[k][b][gr]];
      }
      scfsi[k][b] = 0;
      if (layer == 2) {
        unsigned *v = sfi[k][b];
        if (v[0] == v[1] && v[1] == v[2])scfsi[k][b] = 2;
        else if (v[0] == v[1])scfsi[k][b] = 1;
        else if (v[1] == v[2])scfsi[k][b] = 3;
      }
      error[k][b] = cats_mpeg_audio__err(sb[k][b], slots, sc[k][b], 0);
    }
  }
  if (joint)for (unsigned b = bound; b < bands; b++) {
      error[0][b] += error[1][b];
      error[1][b] = 0;
    }
  /* Search all higher allocations, not just one increment, so grouped and
   * high-bit quantizers are reachable even when intermediate gains are low. */
  while (available) {
    double best = 0, newerr = 0;
    unsigned bk = 0, bb = 0, ba = 0, bc = 0;
    for (unsigned k = 0; k < ch; k++)for (unsigned b = 0; b < bands; b++) {
        unsigned shared = b >= bound;
        if (shared && k)continue;
        unsigned cur = a[k][b], old = shared ? cats_mpeg_audio__joint_cost(layer, g[b], cur, scfsi[0][b], scfsi[1][b]) : cats_mpeg_audio__cost(layer, g[b], cur, scfsi[k][b]), max = layer == 1 ? 14 : (1u << nb[b]) - 1;
        for (unsigned next = cur + 1; next <= max; next++) {
          unsigned cost = shared ? cats_mpeg_audio__joint_cost(layer, g[b], next, scfsi[0][b], scfsi[1][b]) : cats_mpeg_audio__cost(layer, g[b], next, scfsi[k][b]);
          if (cost <= old || cost - old > available)continue;
          unsigned levels = cats_mpeg_audio__levels(layer, g[b], next);
          double e = shared ? cats_mpeg_audio__joint_err(sb[0][b], sb[1][b], slots, sc[0][b], sc[1][b], levels) : cats_mpeg_audio__err(sb[k][b], slots, sc[k][b], levels);
          double merit = (error[k][b] - e) / (cost - old);
          if (merit > best) {
            best = merit;
            bk = k;
            bb = b;
            ba = next;
            bc = cost - old;
            newerr = e;
          }
        }
      }
    if (!ba)break;
    a[bk][bb] = ba;
    if (bb >= bound)a[1][bb] = ba;
    available -= bc;
    error[bk][bb] = newerr;
  }
  cats_mpeg_audio__bw bw = {p, 0, (size_t)len * 8, 0};
  cats_mpeg_audio__put(&bw, 11, 0x7ff);
  cats_mpeg_audio__put(&bw, 2, lsf ? 2 : 3);
  cats_mpeg_audio__put(&bw, 2, 4 - layer);
  cats_mpeg_audio__put(&bw, 1, !protect);
  cats_mpeg_audio__put(&bw, 4, bi + 1);
  cats_mpeg_audio__put(&bw, 2, sr);
  cats_mpeg_audio__put(&bw, 1, pad);
  cats_mpeg_audio__put(&bw, 1, 0);
  cats_mpeg_audio__put(&bw, 2, ch == 1 ? 3 : joint ? 1 : 0);
  cats_mpeg_audio__put(&bw, 2, joint ? joint / 4 - 1 : 0);
  cats_mpeg_audio__put(&bw, 4, 0);
  if (protect)cats_mpeg_audio__put(&bw, 16, 0);
  for (unsigned b = 0; b < bands; b++)for (unsigned k = 0; k < (b < bound ? ch : 1); k++)cats_mpeg_audio__put(&bw, nb[b], a[k][b]);
  if (layer == 2)for (unsigned b = 0; b < bands; b++)for (unsigned k = 0; k < ch; k++)if (a[k][b])cats_mpeg_audio__put(&bw, 2, scfsi[k][b]);
  if (protect) {
    if (bw.bad) {
      return -1;
    }
    unsigned crc = cats_mpeg_audio__crc16(p, 16, 16, 65535);
    crc = cats_mpeg_audio__crc16(p, 48, bw.bit - 48, crc);
    p[4] = (uint8_t)(crc >> 8);
    p[5] = (uint8_t)crc;
  }
  for (unsigned b = 0; b < bands; b++)for (unsigned k = 0; k < ch; k++)if (a[k][b]) {
        unsigned code = scfsi[k][b];
        cats_mpeg_audio__put(&bw, 6, sfi[k][b][0]);
        if (layer == 2) {
          if (code == 0)cats_mpeg_audio__put(&bw, 6, sfi[k][b][1]);
          if (code != 2)cats_mpeg_audio__put(&bw, 6, sfi[k][b][2]);
        }
      }
  unsigned group_size = layer == 1 ? 1 : 3;
  size_t nz = 0;
  for (unsigned j = 0; j < slots; j += group_size)for (unsigned b = 0; b < bands; b++)for (unsigned k = 0; k < (b < bound ? ch : 1); k++)if (a[k][b]) {
          unsigned al = a[k][b], levels = cats_mpeg_audio__levels(layer, g[b], al), v[3];
          for (unsigned z = 0; z < group_size; z++)v[z] = b >= bound ? cats_mpeg_audio__joint_code(sb[0][b][j + z], sb[1][b][j + z], sc[0][b][j / 12], sc[1][b][j / 12], levels) : cats_mpeg_audio__sample_code(sb[k][b][j + z], sc[k][b][j / 12], levels);
          for (unsigned z = 0; z < group_size; z++)nz += (v[z] != (levels - 1) / 2);
          if (layer == 1)cats_mpeg_audio__put(&bw, al + 1, v[0]);
          else {
            int bits = cats_mpeg_audio__l2_bits[(unsigned)cats_mpeg_audio__l2_class[g[b]][al]];
            if (bits < 0)cats_mpeg_audio__put(&bw, (unsigned) - bits, v[0] + levels * (v[1] + levels * v[2]));
            else for (unsigned z = 0; z < 3; z++)cats_mpeg_audio__put(&bw, (unsigned)bits, v[z]);
          }
        }
  if (bw.bad)return -1;
  double e = 0;
  for (unsigned k = 0; k < ch; k++)for (unsigned b = 0; b < bands; b++)e += error[k][b];
  measure->error = e;
  measure->nz = nz;
  return 0;
}
static inline int cats_mpeg_audio__l12_frame_v1642(const cats_mpeg_audio__l12_layout_v1642 *l, const cats_mpeg_audio__tables *t, const double *sf, const int16_t *pcm, size_t n, size_t base_sample, unsigned joint, unsigned protect, unsigned pad, uint8_t *p, cats_mpeg_audio__frame_measure *measure)
{
  return cats_mpeg_audio__l12_frame_v1730(l, t, sf, pcm, 0, n, base_sample, joint, protect, pad, p, measure);
}
static inline int cats_mpeg_audio__encode_l12_mode(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, unsigned layer, uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats, unsigned joint, unsigned protect, cats_mpeg_audio__frame_measure *measure)
{
  cats_mpeg_audio__l12_layout_v1642 l;
  if (!pcm || !out || !out_bytes || !samples || cats_mpeg_audio__l12_layout_init_v1642(c, layer, &l) || samples % l.ch || protect > 1 || (joint && (l.ch != 2 || joint > 16 || joint % 4)))return -1;
  size_t n = samples / l.ch;
  if (n > SIZE_MAX - l.fs - 512)return -1;
  size_t priming = 481, frames = (n + priming + l.fs - 1) / l.fs;
  size_t maxframe = (size_t)(l.base + 1) * l.unit;
  if (frames > SIZE_MAX / maxframe || frames > SIZE_MAX / l.fs)return -1;
  uint8_t *p = (uint8_t*)calloc(frames, maxframe);
  if (!p)return -2;
  cats_mpeg_audio__tables t;
  cats_mpeg_audio__init(&t);
  double sf[63];
  for (unsigned i = 0; i < 63; i++)sf[i] = 2 * pow(2.0, -(double)i / 3.0);
  cats_mpeg_audio_stats st = {frames, 0, 0, priming, frames*l.fs - n - priming};
  size_t at = 0;
  unsigned acc = 0;
  for (size_t f = 0; f < frames; f++) {
    unsigned pad = 0;
    acc += l.rem;
    if (acc >= c->sample_rate) {
      acc -= c->sample_rate;
      pad = 1;
    }
    cats_mpeg_audio__frame_measure m;
    if (cats_mpeg_audio__l12_frame_v1642(&l, &t, sf, pcm, n, f * l.fs, joint, protect, pad, p + at, &m)) {
      free(p);
      return -1;
    }
    st.nonzero_coefficients += m.nz;
    if (measure)measure[f] = m;
    at += (l.base + pad) * l.unit;
  }
  st.bytes = at;
  *out = p;
  *out_bytes = at;
  if (stats) * stats = st;
  return 0;
}
static inline int cats_mpeg_audio_encode_mp1(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, uint8_t **out, size_t *bytes, cats_mpeg_audio_stats *stats)
{
  return cats_mpeg_audio__encode_l12_mode(pcm, samples, c, 1, out, bytes, stats, 0, 0, NULL);
}
static inline int cats_mpeg_audio_encode_mp2(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, uint8_t **out, size_t *bytes, cats_mpeg_audio_stats *stats)
{
  return cats_mpeg_audio__encode_l12_mode(pcm, samples, c, 2, out, bytes, stats, 0, 0, NULL);
}
/* Fixed intensity-stereo bound (4,8,12,16) or zero for independent stereo.
 * All candidates have identical CBR frame lengths. No CRC or free format. */
static inline int cats_mpeg_audio_encode_l12_joint(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, unsigned layer, unsigned bound, uint8_t **out, size_t *bytes, cats_mpeg_audio_stats *stats)
{
  return cats_mpeg_audio__encode_l12_mode(pcm, samples, c, layer, out, bytes, stats, bound, 0, NULL);
}
/* Adaptive selection per independent frame, except first two frames share
 * one mode/bound to accommodate demuxer startup sync heuristics. Evaluate all
 * legal bounds and preserve the lowest measured in-band reconstruction SSE
 * under that constraint. CRC-protected Layer I uses independent channels
 * for interoperability with decoders that assume fixed-length protected
 * allocation fields. Explicit fixed-bound API still uses the actual bit count.
 * The bit budget and
 * rate/padding schedule are unchanged. This is not a psychoacoustic metric.
 * Mono falls back to the original independent mode. */
static inline int cats_mpeg_audio_encode_l12_adaptive_ex(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, unsigned layer, unsigned protect, uint8_t **out, size_t *bytes, cats_mpeg_audio_stats *stats, cats_mpeg_audio_joint_stats *joint_stats)
{
  if (!c || !pcm || !out || !bytes || protect > 1 || (layer != 1 && layer != 2) || (c->channels != 1 && c->channels != 2) || !samples || samples % c->channels)return -1;
  size_t frame_samples = layer == 1 ? 384 : 1152, n = samples / c->channels;
  if (n > SIZE_MAX - frame_samples - 512)return -1;
  size_t frames = (n + 481 + frame_samples - 1) / frame_samples;
  if (frames > SIZE_MAX / sizeof(cats_mpeg_audio__frame_measure))return -1;
  cats_mpeg_audio__frame_measure *best = (cats_mpeg_audio__frame_measure*)malloc(frames * sizeof(*best)),*tmp = (cats_mpeg_audio__frame_measure*)malloc(frames * sizeof(*tmp));
  uint8_t *mode = (uint8_t*)calloc(frames, 1),*data = NULL,*candidate = NULL;
  size_t len = 0, clen = 0;
  cats_mpeg_audio_stats st;
  cats_mpeg_audio_joint_stats jt = {{0}, 0, 0};
  int rc = -2;
  if (!best || !tmp || !mode)goto fail;
  rc = cats_mpeg_audio__encode_l12_mode(pcm, samples, c, layer, &data, &len, &st, 0, protect, best);
  if (rc)goto fail;
  for (size_t f = 0; f < frames; f++)jt.independent_sse += best[f].error;
  for (unsigned j = 1; j <= 4 && c->channels == 2 && !(layer == 1 && protect); j++) {
    rc = cats_mpeg_audio__encode_l12_mode(pcm, samples, c, layer, &candidate, &clen, NULL, j * 4, protect, tmp);
    if (rc)goto fail;
    if (clen != len) {
      rc = -1;
      goto fail;
    }
    size_t at = 0;
    unsigned factor = layer == 1 ? 12 : 144, unit = layer == 1 ? 4 : 1;
    size_t base = (size_t)((uint64_t)factor * c->bitrate / c->sample_rate);
    int startup = frames >= 2 && tmp[0].error + tmp[1].error < best[0].error + best[1].error;
    for (size_t f = 0; f < frames; f++) {
      if (len - at < 4) {
        rc = -1;
        goto fail;
      }
      size_t size = (base + ((data[at + 2] >> 1) & 1)) * unit;
      if (size > len - at) {
        rc = -1;
        goto fail;
      }
      if ((frames >= 2 && f < 2) ? startup : tmp[f].error < best[f].error) {
        memcpy(data + at, candidate + at, size);
        best[f] = tmp[f];
        mode[f] = (uint8_t)j;
      }
      at += size;
    }
    if (at != len) {
      rc = -1;
      goto fail;
    }
    free(candidate);
    candidate = NULL;
  }
  st.nonzero_coefficients = 0;
  for (size_t f = 0; f < frames; f++) {
    jt.mode_frames[mode[f]]++;
    jt.selected_sse += best[f].error;
    st.nonzero_coefficients += best[f].nz;
  }
  free(best);
  free(tmp);
  free(mode);
  *out = data;
  *bytes = len;
  if (stats) * stats = st;
  if (joint_stats) * joint_stats = jt;
  return 0;
fail: free(best);
  free(tmp);
  free(mode);
  free(data);
  free(candidate);
  return rc;
}
/* Optional CRC-protected Layer I/II output; CRC overhead is budgeted. */
static inline int cats_mpeg_audio_encode_l12_joint_ex(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, unsigned layer, unsigned bound, unsigned protect, uint8_t **out, size_t *bytes, cats_mpeg_audio_stats *stats)
{
  return cats_mpeg_audio__encode_l12_mode(pcm, samples, c, layer, out, bytes, stats, bound, protect, NULL);
}
static inline int cats_mpeg_audio_encode_l12_adaptive(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, unsigned layer, uint8_t **out, size_t *bytes, cats_mpeg_audio_stats *stats, cats_mpeg_audio_joint_stats *joint_stats)
{
  return cats_mpeg_audio_encode_l12_adaptive_ex(pcm, samples, c, layer, 0, out, bytes, stats, joint_stats);
}
/* Keep the historical internal entry point source-compatible. */
static inline int cats_mpeg_audio__encode_l12(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, unsigned layer, uint8_t **out, size_t *bytes, cats_mpeg_audio_stats *stats)
{
  return cats_mpeg_audio__encode_l12_mode(pcm, samples, c, layer, out, bytes, stats, 0, 0, NULL);
}
/* v1415 native MPEG Audio Layer I/II decoder. ISO/IEC 11172-3 / 13818-3
 * allocation tables reused from encoder. Direct 64-point synthesis matrix,
 * 1024-value delay line, and 512-point dewindowing (no external library). */
typedef struct {
  unsigned layer, rate, channels, bitrate, mode, bound, crc, frame_samples, frame_bytes, table, bands;
} cats_mpeg_audio_l12_info;
typedef struct {
  unsigned layer, rate, channels;
  double delay[2][1024], cosine[64][32], window[512];
} cats_mpeg_audio_l12_decoder;
typedef struct {
  const uint8_t *p;
  size_t bit, limit;
  int bad;
} cats_mpeg_audio__br;
static inline unsigned cats_mpeg_audio__get(cats_mpeg_audio__br *r, unsigned n)
{
  if (r->bad || n > 24 || n > r->limit - r->bit) {
    r->bad = 1;
    return 0;
  }
  unsigned v = 0;
  for (unsigned i = 0; i < n; i++) {
    size_t k = r->bit++;
    v = (v << 1)|((r->p[k/8]>>(7 - k % 8)) & 1);
  }
  return v;
}
static inline unsigned cats_mpeg_audio__crc16(const uint8_t *p, size_t bit, size_t count, unsigned crc)
{
  for (size_t i = 0; i < count; i++) {
    unsigned v = (p[(bit + i) / 8] >> (7 - (bit + i) % 8)) & 1, top = (crc >> 15)^v;
    crc = (crc << 1) & 65535;
    if (top)crc ^= 0x8005;
  }
  return crc;
}
static inline int cats_mpeg_audio_l12_header(const uint8_t *p, size_t n, cats_mpeg_audio_l12_info *out)
{
  static const unsigned rates[3] = {44100, 48000, 32000};
  static const unsigned br[2][2][14] = {{{32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448}, {32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256}}, {{32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384}, {8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160}}};
  static const unsigned limits[5] = {27, 30, 8, 12, 30};
  if (!p || n < 4 || !out || p[0] != 255 || (p[1] & 224) != 224)return -1;
  unsigned ver = (p[1] >> 3) & 3, layer = 4 - ((p[1] >> 1) & 3), idx = p[2] >> 4, sr = (p[2] >> 2) & 3, mode = p[3] >> 6;
  if ((ver != 2 && ver != 3) || (layer != 1 && layer != 2) || idx == 0 || idx == 15 || sr == 3 || (p[3] & 3) == 2)return -1;
  cats_mpeg_audio_l12_info h;
  memset(&h, 0, sizeof(h));
  unsigned lsf = ver == 2;
  h.layer = layer;
  h.rate = rates[sr] / (1u << lsf);
  h.channels = mode == 3 ? 1 : 2;
  h.bitrate = 1000 * br[layer - 1][lsf][idx - 1];
  h.mode = mode;
  h.crc = !(p[1] & 1);
  h.frame_samples = layer == 1 ? 384 : 1152;
  unsigned kb = h.bitrate / 1000, per = kb / h.channels;
  h.table = lsf ? 4 : ((h.rate == 48000 && per >= 56) || (per >= 56 && per <= 80)) ? 0 : (h.rate != 48000 && per >= 96) ? 1 : (h.rate != 32000 && per <= 48) ? 2 : 3;
  h.bands = layer == 1 ? 32 : limits[h.table];
  h.bound = mode == 1 ? 4 * (1 + ((p[3] >> 4) & 3)) : h.bands;
  if (h.bound > h.bands)h.bound = h.bands;
  h.frame_bytes = ((layer == 1 ? 12 : 144) * h.bitrate / h.rate + ((p[2] >> 1) & 1)) * (layer == 1 ? 4 : 1);
  if (h.frame_bytes < 4 + 2 * h.crc)return -1;
  *out = h;
  return 0;
}
static inline void cats_mpeg_audio_l12_decoder_init(cats_mpeg_audio_l12_decoder *s)
{
  if (!s)return;
  memset(s, 0, sizeof(*s));
  const double pi = 3.14159265358979323846;
  for (unsigned i = 0; i < 64; i++)for (unsigned k = 0; k < 32; k++)s->cosine[i][k] = cos(pi * (2 * k + 1) * (i + 16) / 64);
  for (unsigned i = 0; i < 512; i++) {
    int v = cats_mpeg_audio__window[i <= 256 ? i : 512 - i];
    if (i > 256 && (i % 64))v = -v;
    s->window[i] = v / 65536.0;
  }
}
static inline void cats_mpeg_audio__synth(cats_mpeg_audio_l12_decoder *s, unsigned ch, const double *sb, double *pcm, unsigned stride)
{
  double *v = s->delay[ch];
  memmove(v + 64, v, 960 * sizeof(double));
  for (unsigned i = 0; i < 64; i++) {
    double z = 0;
    for (unsigned k = 0; k < 32; k++)z += sb[k] * s->cosine[i][k];
    v[i] = z;
  }
  for (unsigned j = 0; j < 32; j++) {
    double x = 0;
    for (unsigned k = 0; k < 8; k++) {
      x += s->window[64 * k + j] * v[128 * k + j];
      x += s->window[64 * k + 32 + j] * v[128 * k + 96 + j];
    }
    pcm[j * stride] = (double)x;
  }
}
/* Parse and validate a whole frame before touching the synthesis history.
 * Returns normalized, unclipped double PCM, interleaved channels. */
static inline int cats_mpeg_audio_l12_decode_frame(cats_mpeg_audio_l12_decoder *s, const uint8_t *p, size_t n, double *pcm, size_t capacity, size_t *written, cats_mpeg_audio_l12_info *info)
{
  cats_mpeg_audio_l12_info h;
  if (!s || !pcm || !written || cats_mpeg_audio_l12_header(p, n, &h) || n != h.frame_bytes || capacity < (size_t)h.frame_samples * h.channels)return -1;
  if (s->layer && (s->layer != h.layer || s->rate != h.rate || s->channels != h.channels))return -1;
  unsigned layer = h.layer, ch = h.channels, bands = h.bands, bound = h.bound, slots = layer == 1 ? 12 : 36;
  cats_mpeg_audio__br r = {p, (size_t)(4 + 2 * h.crc) * 8, n * 8, 0};
  size_t crcstart = r.bit;
  unsigned a[2][32] = {{0}}, scfsi[2][32] = {{0}}, g[32];
  double sf[64], scale[2][32][3] = {{{0}}};
  double sb[2][36][32] = {{{0}}};
  for (unsigned i = 0; i < 63; i++)sf[i] = 2 * pow(2.0, -(double)i / 3.0);
  sf[63] = 0;
  for (unsigned b = 0; b < bands; b++) {
    g[b] = cats_mpeg_audio__l2_group(h.table, b);
    unsigned nb = layer == 1 ? 4 : cats_mpeg_audio__l2_nbits[g[b]];
    for (unsigned k = 0; k < (b < bound ? ch : 1); k++) {
      a[k][b] = cats_mpeg_audio__get(&r, nb);
      if (layer == 1 && a[k][b] == 15)return -1;
    }
    if (b >= bound)a[1][b] = a[0][b];
  }
  if (layer == 2)for (unsigned b = 0; b < bands; b++)for (unsigned k = 0; k < ch; k++)if (a[k][b])scfsi[k][b] = cats_mpeg_audio__get(&r, 2);
  if (r.bad)return -1;
  if (h.crc) {
    unsigned crc = cats_mpeg_audio__crc16(p, 16, 16, 65535);
    crc = cats_mpeg_audio__crc16(p, crcstart, r.bit - crcstart, crc);
    if (crc != ((unsigned)p[4] << 8 | p[5]))return -1;
  }
  for (unsigned b = 0; b < bands; b++)for (unsigned k = 0; k < ch; k++)if (a[k][b]) {
        unsigned code = scfsi[k][b];
        double x = sf[cats_mpeg_audio__get(&r, 6)];
        scale[k][b][0] = x;
        if (layer == 2) {
          if (code == 0) {
            scale[k][b][1] = sf[cats_mpeg_audio__get(&r, 6)];
            scale[k][b][2] = sf[cats_mpeg_audio__get(&r, 6)];
          } else if (code == 1) {
            scale[k][b][1] = x;
            scale[k][b][2] = sf[cats_mpeg_audio__get(&r, 6)];
          } else if (code == 2)scale[k][b][1] = scale[k][b][2] = x;
          else scale[k][b][1] = scale[k][b][2] = sf[cats_mpeg_audio__get(&r, 6)];
        }
      }
  unsigned group = layer == 1 ? 1 : 3;
  for (unsigned j = 0; j < slots; j += group)for (unsigned b = 0; b < bands; b++)for (unsigned k = 0; k < (b < bound ? ch : 1); k++)if (a[k][b]) {
          unsigned al = a[k][b], levels = cats_mpeg_audio__levels(layer, g[b], al), v[3] = {0, 0, 0};
          int bits = layer == 1 ? (int)(al + 1) : cats_mpeg_audio__l2_bits[(unsigned)cats_mpeg_audio__l2_class[g[b]][al]];
          if (bits < 0) {
            unsigned c = cats_mpeg_audio__get(&r, (unsigned) - bits);
            for (unsigned z = 0; z < group; z++) {
              v[z] = c % levels;
              c /= levels;
            }
            if (c)return -1;
          } else for (unsigned z = 0; z < group; z++) {
              v[z] = cats_mpeg_audio__get(&r, (unsigned)bits);
              if (v[z] >= levels)return -1;
            }
          for (unsigned z = 0; z < group; z++) {
            double q = (2.0 * v[z] + 1.0 - levels) / levels;
            sb[k][j + z][b] = scale[k][b][j / 12] * q;
            if (b >= bound)sb[1][j + z][b] = scale[1][b][j / 12] * q;
          }
        }
  if (r.bad)return -1;
  s->rate = h.rate;
  s->channels = ch;
  s->layer = layer;
  for (unsigned j = 0; j < slots; j++)for (unsigned k = 0; k < ch; k++)cats_mpeg_audio__synth(s, k, sb[k][j], pcm + (size_t)j * 32 * ch + k, ch);
  *written = (size_t)h.frame_samples * ch;
  if (info) * info = h;
  return 0;
}
/* Complete raw MP1/MP2 stream; optional leading ID3v2 and trailing ID3v1 tags.
 * No free-format, MPEG-2.5 layer I/II, MPEG transport stream or concealment. */
static inline int cats_mpeg_audio_l12_decode(const uint8_t *data, size_t bytes, size_t max_values, double **out, size_t *values, cats_mpeg_audio_l12_info *info)
{
  if (!data || !out || !values || bytes < 4)return -1;
  size_t at = 0, end = bytes, n = 0;
  cats_mpeg_audio_l12_info first, h;
  memset(&first, 0, sizeof(first));
  if (bytes >= 10 && !memcmp(data, "ID3", 3)) {
    if (data[3] < 2 || data[3] > 4 || (data[6] | data[7] | data[8] | data[9]) & 128)return -1;
    size_t sz = ((size_t)data[6] << 21) | ((size_t)data[7] << 14) | ((size_t)data[8] << 7) | data[9];
    at = 10 + sz + ((data[3] == 4 && (data[5] & 16)) ? 10 : 0);
    if (at > end)return -1;
  }
  if (end - at >= 128 && !memcmp(data + end - 128, "TAG", 3))end -= 128;
  size_t start = at;
  while (at < end) {
    if (cats_mpeg_audio_l12_header(data + at, end - at, &h) || h.frame_bytes > end - at ||
        (first.layer && (first.layer != h.layer || first.rate != h.rate || first.channels != h.channels))) {
      if (!n)return -1;
      end = at;   /* trailing junk (tag remnants, truncated last frame) after decodable audio */
      break;
    }
    if (!first.layer)first = h;
    size_t v = (size_t)h.frame_samples * h.channels;
    if (v > max_values - n || v > SIZE_MAX / sizeof(double) - n)return -2;
    n += v;
    at += h.frame_bytes;
  }
  if (!n)return -1;
  double *pcm = (double*)malloc(n * sizeof(double));
  cats_mpeg_audio_l12_decoder *s = (cats_mpeg_audio_l12_decoder*)malloc(sizeof(*s));
  if (!pcm || !s) {
    free(pcm);
    free(s);
    return -2;
  }
  cats_mpeg_audio_l12_decoder_init(s);
  size_t pos = 0;
  for (at = start; at < end;) {
    size_t w;
    if (cats_mpeg_audio_l12_header(data + at, end - at, &h) || cats_mpeg_audio_l12_decode_frame(s, data + at, h.frame_bytes, pcm + pos, n - pos, &w, NULL)) {
      free(s);
      free(pcm);
      return -1;
    }
    pos += w;
    at += h.frame_bytes;
  }
  free(s);
  *out = pcm;
  *values = n;
  if (info) * info = first;
  return 0;
}

/* v1416 Layer III Huffman numeric tables (ISO/IEC 11172-3 Annex B). */
static const uint16_t cats_mpeg_audio__h1_v1416[4] = {
  1, 1,
  1, 0
};
static const uint8_t cats_mpeg_audio__l1_v1416[4] = {
  1, 4,
  3, 5
};
static const uint16_t cats_mpeg_audio__h2_v1416[9] = {
  1, 2, 1,
  3, 1, 1,
  3, 2, 0
};
static const uint8_t cats_mpeg_audio__l2_v1416[9] = {
  1, 4, 7,
  4, 5, 7,
  6, 7, 8
};
static const uint16_t cats_mpeg_audio__h3_v1416[9] = {
  3, 2, 1,
  1, 1, 1,
  3, 2, 0
};
static const uint8_t cats_mpeg_audio__l3_v1416[9] = {
  2, 3, 7,
  4, 4, 7,
  6, 7, 8
};
static const uint16_t cats_mpeg_audio__h5_v1416[16] = {
  1, 2, 6, 5,
  3, 1, 4, 4,
  7, 5, 7, 1,
  6, 1, 1, 0
};
static const uint8_t cats_mpeg_audio__l5_v1416[16] = {
  1, 4, 7, 8,
  4, 5, 8, 9,
  7, 8, 9, 10,
  8, 8, 9, 10
};
static const uint16_t cats_mpeg_audio__h6_v1416[16] = {
  7, 3, 5, 1,
  6, 2, 3, 2,
  5, 4, 4, 1,
  3, 3, 2, 0
};
static const uint8_t cats_mpeg_audio__l6_v1416[16] = {
  3, 4, 6, 8,
  4, 4, 6, 7,
  5, 6, 7, 8,
  7, 7, 8, 9
};
static const uint16_t cats_mpeg_audio__h7_v1416[36] = {
  1, 2, 10, 19, 16, 10,
  3, 3, 7, 10, 5, 3,
  11, 4, 13, 17, 8, 4,
  12, 11, 18, 15, 11, 2,
  7, 6, 9, 14, 3, 1,
  6, 4, 5, 3, 2, 0
};
static const uint8_t cats_mpeg_audio__l7_v1416[36] = {
  1, 4, 7, 9, 9, 10,
  4, 6, 8, 9, 9, 10,
  7, 7, 9, 10, 10, 11,
  8, 9, 10, 11, 11, 11,
  8, 9, 10, 11, 11, 12,
  9, 10, 11, 12, 12, 12
};
static const uint16_t cats_mpeg_audio__h8_v1416[36] = {
  3, 4, 6, 18, 12, 5,
  5, 1, 2, 16, 9, 3,
  7, 3, 5, 14, 7, 3,
  19, 17, 15, 13, 10, 4,
  13, 5, 8, 11, 5, 1,
  12, 4, 4, 1, 1, 0
};
static const uint8_t cats_mpeg_audio__l8_v1416[36] = {
  2, 4, 7, 9, 9, 10,
  4, 4, 6, 10, 10, 10,
  7, 6, 8, 10, 10, 11,
  9, 10, 10, 11, 11, 12,
  9, 9, 10, 11, 12, 12,
  10, 10, 11, 11, 13, 13
};
static const uint16_t cats_mpeg_audio__h9_v1416[36] = {
  7, 5, 9, 14, 15, 7,
  6, 4, 5, 5, 6, 7,
  7, 6, 8, 8, 8, 5,
  15, 6, 9, 10, 5, 1,
  11, 7, 9, 6, 4, 1,
  14, 4, 6, 2, 6, 0
};
static const uint8_t cats_mpeg_audio__l9_v1416[36] = {
  3, 4, 6, 7, 9, 10,
  4, 5, 6, 7, 8, 10,
  5, 6, 7, 8, 9, 10,
  7, 7, 8, 9, 9, 10,
  8, 8, 9, 9, 10, 11,
  9, 9, 10, 10, 11, 11
};
static const uint16_t cats_mpeg_audio__h10_v1416[64] = {
  1, 2, 10, 23, 35, 30, 12, 17,
  3, 3, 8, 12, 18, 21, 12, 7,
  11, 9, 15, 21, 32, 40, 19, 6,
  14, 13, 22, 34, 46, 23, 18, 7,
  20, 19, 33, 47, 27, 22, 9, 3,
  31, 22, 41, 26, 21, 20, 5, 3,
  14, 13, 10, 11, 16, 6, 5, 1,
  9, 8, 7, 8, 4, 4, 2, 0
};
static const uint8_t cats_mpeg_audio__l10_v1416[64] = {
  1, 4, 7, 9, 10, 10, 10, 11,
  4, 6, 8, 9, 10, 11, 10, 10,
  7, 8, 9, 10, 11, 12, 11, 11,
  8, 9, 10, 11, 12, 12, 11, 12,
  9, 10, 11, 12, 12, 12, 12, 12,
  10, 11, 12, 12, 13, 13, 12, 13,
  9, 10, 11, 12, 12, 12, 13, 13,
  10, 10, 11, 12, 12, 13, 13, 13
};
static const uint16_t cats_mpeg_audio__h11_v1416[64] = {
  3, 4, 10, 24, 34, 33, 21, 15,
  5, 3, 4, 10, 32, 17, 11, 10,
  11, 7, 13, 18, 30, 31, 20, 5,
  25, 11, 19, 59, 27, 18, 12, 5,
  35, 33, 31, 58, 30, 16, 7, 5,
  28, 26, 32, 19, 17, 15, 8, 14,
  14, 12, 9, 13, 14, 9, 4, 1,
  11, 4, 6, 6, 6, 3, 2, 0
};
static const uint8_t cats_mpeg_audio__l11_v1416[64] = {
  2, 4, 6, 8, 9, 10, 9, 10,
  4, 5, 6, 8, 10, 10, 9, 10,
  6, 7, 8, 9, 10, 11, 10, 10,
  8, 8, 9, 11, 10, 12, 10, 11,
  9, 10, 10, 11, 11, 12, 11, 12,
  9, 10, 11, 12, 12, 13, 12, 13,
  9, 9, 9, 10, 11, 12, 12, 12,
  9, 9, 10, 11, 12, 12, 12, 12
};
static const uint16_t cats_mpeg_audio__h12_v1416[64] = {
  9, 6, 16, 33, 41, 39, 38, 26,
  7, 5, 6, 9, 23, 16, 26, 11,
  17, 7, 11, 14, 21, 30, 10, 7,
  17, 10, 15, 12, 18, 28, 14, 5,
  32, 13, 22, 19, 18, 16, 9, 5,
  40, 17, 31, 29, 17, 13, 4, 2,
  27, 12, 11, 15, 10, 7, 4, 1,
  27, 12, 8, 12, 6, 3, 1, 0
};
static const uint8_t cats_mpeg_audio__l12_v1416[64] = {
  4, 4, 6, 8, 9, 10, 10, 10,
  4, 5, 6, 7, 9, 9, 10, 10,
  6, 6, 7, 8, 9, 10, 9, 10,
  7, 7, 8, 8, 9, 10, 10, 10,
  8, 8, 9, 9, 10, 10, 10, 11,
  9, 9, 10, 10, 10, 11, 10, 11,
  9, 9, 9, 10, 10, 11, 11, 12,
  10, 10, 10, 11, 11, 11, 11, 12
};
static const uint16_t cats_mpeg_audio__h13_v1416[256] = {
  1, 5, 14, 21, 34, 51, 46, 71, 42, 52, 68, 52, 67, 44, 43, 19,
  3, 4, 12, 19, 31, 26, 44, 33, 31, 24, 32, 24, 31, 35, 22, 14,
  15, 13, 23, 36, 59, 49, 77, 65, 29, 40, 30, 40, 27, 33, 42, 16,
  22, 20, 37, 61, 56, 79, 73, 64, 43, 76, 56, 37, 26, 31, 25, 14,
  35, 16, 60, 57, 97, 75, 114, 91, 54, 73, 55, 41, 48, 53, 23, 24,
  58, 27, 50, 96, 76, 70, 93, 84, 77, 58, 79, 29, 74, 49, 41, 17,
  47, 45, 78, 74, 115, 94, 90, 79, 69, 83, 71, 50, 59, 38, 36, 15,
  72, 34, 56, 95, 92, 85, 91, 90, 86, 73, 77, 65, 51, 44, 43, 42,
  43, 20, 30, 44, 55, 78, 72, 87, 78, 61, 46, 54, 37, 30, 20, 16,
  53, 25, 41, 37, 44, 59, 54, 81, 66, 76, 57, 54, 37, 18, 39, 11,
  35, 33, 31, 57, 42, 82, 72, 80, 47, 58, 55, 21, 22, 26, 38, 22,
  53, 25, 23, 38, 70, 60, 51, 36, 55, 26, 34, 23, 27, 14, 9, 7,
  34, 32, 28, 39, 49, 75, 30, 52, 48, 40, 52, 28, 18, 17, 9, 5,
  45, 21, 34, 64, 56, 50, 49, 45, 31, 19, 12, 15, 10, 7, 6, 3,
  48, 23, 20, 39, 36, 35, 53, 21, 16, 23, 13, 10, 6, 1, 4, 2,
  16, 15, 17, 27, 25, 20, 29, 11, 17, 12, 16, 8, 1, 1, 0, 1
};
static const uint8_t cats_mpeg_audio__l13_v1416[256] = {
  1, 5, 7, 8, 9, 10, 10, 11, 10, 11, 12, 12, 13, 13, 14, 14,
  4, 6, 8, 9, 10, 10, 11, 11, 11, 11, 12, 12, 13, 14, 14, 14,
  7, 8, 9, 10, 11, 11, 12, 12, 11, 12, 12, 13, 13, 14, 15, 15,
  8, 9, 10, 11, 11, 12, 12, 12, 12, 13, 13, 13, 13, 14, 15, 15,
  9, 9, 11, 11, 12, 12, 13, 13, 12, 13, 13, 14, 14, 15, 15, 16,
  10, 10, 11, 12, 12, 12, 13, 13, 13, 13, 14, 13, 15, 15, 16, 16,
  10, 11, 12, 12, 13, 13, 13, 13, 13, 14, 14, 14, 15, 15, 16, 16,
  11, 11, 12, 13, 13, 13, 14, 14, 14, 14, 15, 15, 15, 16, 18, 18,
  10, 10, 11, 12, 12, 13, 13, 14, 14, 14, 14, 15, 15, 16, 17, 17,
  11, 11, 12, 12, 13, 13, 13, 15, 14, 15, 15, 16, 16, 16, 18, 17,
  11, 12, 12, 13, 13, 14, 14, 15, 14, 15, 16, 15, 16, 17, 18, 19,
  12, 12, 12, 13, 14, 14, 14, 14, 15, 15, 15, 16, 17, 17, 17, 18,
  12, 13, 13, 14, 14, 15, 14, 15, 16, 16, 17, 17, 17, 18, 18, 18,
  13, 13, 14, 15, 15, 15, 16, 16, 16, 16, 16, 17, 18, 17, 18, 18,
  14, 14, 14, 15, 15, 15, 17, 16, 16, 19, 17, 17, 17, 19, 18, 18,
  13, 14, 15, 16, 16, 16, 17, 16, 17, 17, 18, 18, 21, 20, 21, 18
};
static const uint16_t cats_mpeg_audio__h15_v1416[256] = {
  7, 12, 18, 53, 47, 76, 124, 108, 89, 123, 108, 119, 107, 81, 122, 63,
  13, 5, 16, 27, 46, 36, 61, 51, 42, 70, 52, 83, 65, 41, 59, 36,
  19, 17, 15, 24, 41, 34, 59, 48, 40, 64, 50, 78, 62, 80, 56, 33,
  29, 28, 25, 43, 39, 63, 55, 93, 76, 59, 93, 72, 54, 75, 50, 29,
  52, 22, 42, 40, 67, 57, 95, 79, 72, 57, 89, 69, 49, 66, 46, 27,
  77, 37, 35, 66, 58, 52, 91, 74, 62, 48, 79, 63, 90, 62, 40, 38,
  125, 32, 60, 56, 50, 92, 78, 65, 55, 87, 71, 51, 73, 51, 70, 30,
  109, 53, 49, 94, 88, 75, 66, 122, 91, 73, 56, 42, 64, 44, 21, 25,
  90, 43, 41, 77, 73, 63, 56, 92, 77, 66, 47, 67, 48, 53, 36, 20,
  71, 34, 67, 60, 58, 49, 88, 76, 67, 106, 71, 54, 38, 39, 23, 15,
  109, 53, 51, 47, 90, 82, 58, 57, 48, 72, 57, 41, 23, 27, 62, 9,
  86, 42, 40, 37, 70, 64, 52, 43, 70, 55, 42, 25, 29, 18, 11, 11,
  118, 68, 30, 55, 50, 46, 74, 65, 49, 39, 24, 16, 22, 13, 14, 7,
  91, 44, 39, 38, 34, 63, 52, 45, 31, 52, 28, 19, 14, 8, 9, 3,
  123, 60, 58, 53, 47, 43, 32, 22, 37, 24, 17, 12, 15, 10, 2, 1,
  71, 37, 34, 30, 28, 20, 17, 26, 21, 16, 10, 6, 8, 6, 2, 0
};
static const uint8_t cats_mpeg_audio__l15_v1416[256] = {
  3, 5, 6, 8, 8, 9, 10, 10, 10, 11, 11, 12, 12, 12, 13, 14,
  5, 5, 7, 8, 9, 9, 10, 10, 10, 11, 11, 12, 12, 12, 13, 13,
  6, 7, 7, 8, 9, 9, 10, 10, 10, 11, 11, 12, 12, 13, 13, 13,
  7, 8, 8, 9, 9, 10, 10, 11, 11, 11, 12, 12, 12, 13, 13, 13,
  8, 8, 9, 9, 10, 10, 11, 11, 11, 11, 12, 12, 12, 13, 13, 13,
  9, 9, 9, 10, 10, 10, 11, 11, 11, 11, 12, 12, 13, 13, 13, 14,
  10, 9, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 13, 13, 14, 14,
  10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 12, 13, 13, 13, 14,
  10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 13, 13, 14, 14, 14,
  10, 10, 11, 11, 11, 11, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14,
  11, 11, 11, 11, 12, 12, 12, 12, 12, 13, 13, 13, 13, 14, 15, 14,
  11, 11, 11, 11, 12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 15,
  12, 12, 11, 12, 12, 12, 13, 13, 13, 13, 13, 13, 14, 14, 15, 15,
  12, 12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 14, 15, 15,
  13, 13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 15, 15, 14, 15,
  13, 13, 13, 13, 13, 13, 13, 14, 14, 14, 14, 14, 15, 15, 15, 15
};
static const uint16_t cats_mpeg_audio__h24_v1416[256] = {
  15, 13, 46, 80, 146, 262, 248, 434, 426, 669, 653, 649, 621, 517, 1032, 88,
  14, 12, 21, 38, 71, 130, 122, 216, 209, 198, 327, 345, 319, 297, 279, 42,
  47, 22, 41, 74, 68, 128, 120, 221, 207, 194, 182, 340, 315, 295, 541, 18,
  81, 39, 75, 70, 134, 125, 116, 220, 204, 190, 178, 325, 311, 293, 271, 16,
  147, 72, 69, 135, 127, 118, 112, 210, 200, 188, 352, 323, 306, 285, 540, 14,
  263, 66, 129, 126, 119, 114, 214, 202, 192, 180, 341, 317, 301, 281, 262, 12,
  249, 123, 121, 117, 113, 215, 206, 195, 185, 347, 330, 308, 291, 272, 520, 10,
  435, 115, 111, 109, 211, 203, 196, 187, 353, 332, 313, 298, 283, 531, 381, 17,
  427, 212, 208, 205, 201, 193, 186, 177, 169, 320, 303, 286, 268, 514, 377, 16,
  335, 199, 197, 191, 189, 181, 174, 333, 321, 305, 289, 275, 521, 379, 371, 11,
  668, 184, 183, 179, 175, 344, 331, 314, 304, 290, 277, 530, 383, 373, 366, 10,
  652, 346, 171, 168, 164, 318, 309, 299, 287, 276, 263, 513, 375, 368, 362, 6,
  648, 322, 316, 312, 307, 302, 292, 284, 269, 261, 512, 376, 370, 364, 359, 4,
  620, 300, 296, 294, 288, 282, 273, 266, 515, 380, 374, 369, 365, 361, 357, 2,
  1033, 280, 278, 274, 267, 264, 259, 382, 378, 372, 367, 363, 360, 358, 356, 0,
  43, 20, 19, 17, 15, 13, 11, 9, 7, 6, 4, 7, 5, 3, 1, 3
};
static const uint8_t cats_mpeg_audio__l24_v1416[256] = {
  4, 5, 7, 8, 9, 10, 10, 11, 11, 12, 12, 12, 12, 12, 13, 10,
  5, 6, 7, 8, 9, 10, 10, 11, 11, 11, 12, 12, 12, 12, 12, 10,
  7, 7, 8, 9, 9, 10, 10, 11, 11, 11, 11, 12, 12, 12, 13, 9,
  8, 8, 9, 9, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 9,
  9, 9, 9, 10, 10, 10, 10, 11, 11, 11, 12, 12, 12, 12, 13, 9,
  10, 9, 10, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 12, 9,
  10, 10, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 12, 13, 9,
  11, 10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 12, 13, 13, 10,
  11, 11, 11, 11, 11, 11, 11, 11, 11, 12, 12, 12, 12, 13, 13, 10,
  11, 11, 11, 11, 11, 11, 11, 12, 12, 12, 12, 12, 13, 13, 13, 10,
  12, 11, 11, 11, 11, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 10,
  12, 12, 11, 11, 11, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 10,
  12, 12, 12, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 10,
  12, 12, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13, 10,
  13, 12, 12, 12, 12, 12, 12, 13, 13, 13, 13, 13, 13, 13, 13, 10,
  9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 10, 10, 10, 10, 6
};
/* v1416: complete non-reserved Layer III Huffman book selection. */
typedef struct {
  const uint16_t *code;
  const uint8_t *len;
  unsigned dim, lin;
} cats_mpeg_audio__hbook3;
static inline cats_mpeg_audio__hbook3 cats_mpeg_audio__hbook(unsigned b)
{
  static const uint8_t lin24[8] = {4, 5, 6, 7, 8, 9, 11, 13};
  cats_mpeg_audio__hbook3 t = {NULL, NULL, 0, 0};
#define CATS_MP3_HB(N,D) case N:t.code=cats_mpeg_audio__h##N##_v1416;t.len=cats_mpeg_audio__l##N##_v1416;t.dim=D;break
  switch (b) {
    CATS_MP3_HB(1, 2);
    CATS_MP3_HB(2, 3);
    CATS_MP3_HB(3, 3);
    CATS_MP3_HB(5, 4);
    CATS_MP3_HB(6, 4);
    CATS_MP3_HB(7, 6);
    CATS_MP3_HB(8, 6);
    CATS_MP3_HB(9, 6);
    CATS_MP3_HB(10, 8);
    CATS_MP3_HB(11, 8);
    CATS_MP3_HB(12, 8);
    CATS_MP3_HB(13, 16);
    CATS_MP3_HB(15, 16);
  default:
    if (b >= 16 && b < 32) {
      t.dim = 16;
      if (b < 24) {
        t.code = cats_mpeg_audio__h16;
        t.len = cats_mpeg_audio__l16;
        t.lin = cats_mpeg_audio__lin[b - 16];
      } else {
        t.code = cats_mpeg_audio__h24_v1416;
        t.len = cats_mpeg_audio__l24_v1416;
        t.lin = lin24[b - 24];
      }
    }
    break;
  }
#undef CATS_MP3_HB
  return t;
}
static inline unsigned cats_mpeg_audio__mp3_hbits(cats_mpeg_audio__hbook3 t, unsigned a, unsigned b)
{
  unsigned x = a > 15 ? 15 : a, y = b > 15 ? 15 : b;
  return t.len[x * t.dim + y] + (t.lin ? ((a >= 15) + (b >= 15)) * t.lin : 0);
}
static inline void cats_mpeg_audio__mp3_hput(cats_mpeg_audio__bw *w, int u, int v, unsigned book)
{
  if (!book)return;
  cats_mpeg_audio__hbook3 t = cats_mpeg_audio__hbook(book);
  unsigned a = cats_mpeg_audio__abs(u), b = cats_mpeg_audio__abs(v), x = a > 15 ? 15 : a, y = b > 15 ? 15 : b, i = x * t.dim + y;
  cats_mpeg_audio__put(w, t.len[i] - (a != 0) - (b != 0), t.code[i]);
  if (t.lin && a >= 15)cats_mpeg_audio__put(w, t.lin, a - 15);
  if (a)cats_mpeg_audio__put(w, 1, u < 0);
  if (t.lin && b >= 15)cats_mpeg_audio__put(w, t.lin, b - 15);
  if (b)cats_mpeg_audio__put(w, 1, v < 0);
}
static const uint8_t cats_mpeg_audio__qa_code[16] = {1, 5, 4, 5, 6, 5, 4, 4, 7, 3, 6, 0, 7, 2, 3, 1};
static const uint8_t cats_mpeg_audio__qa_len[16] = {1, 4, 4, 5, 4, 6, 5, 6, 4, 5, 5, 6, 5, 6, 6, 6};
static const uint8_t cats_mpeg_audio__sfb3[9][22] = {
  {4, 4, 4, 4, 4, 4, 6, 6, 8, 8, 10, 12, 16, 20, 24, 28, 34, 42, 50, 54, 76, 158},
  {4, 4, 4, 4, 4, 4, 6, 6, 6, 8, 10, 12, 16, 18, 22, 28, 34, 40, 46, 54, 54, 192},
  {4, 4, 4, 4, 4, 4, 6, 6, 8, 10, 12, 16, 20, 24, 30, 38, 46, 56, 68, 84, 102, 26},
  {6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54},
  {6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 18, 22, 26, 32, 38, 46, 54, 62, 70, 76, 36},
  {6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54},
  {6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54},
  {6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54},
  {12, 12, 12, 12, 12, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 76, 90, 2, 2, 2, 2, 2}
};
static const uint8_t cats_mpeg_audio__sfbshort3[9][13] = {
  {4, 4, 4, 4, 6, 8, 10, 12, 14, 18, 22, 30, 56}, {4, 4, 4, 4, 6, 6, 10, 12, 14, 16, 20, 26, 66}, {4, 4, 4, 4, 6, 8, 12, 16, 20, 26, 34, 42, 12},
  {4, 4, 4, 6, 6, 8, 10, 14, 18, 26, 32, 42, 18}, {4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 32, 44, 12}, {4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18},
  {4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18}, {4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18}, {8, 8, 8, 12, 16, 20, 24, 28, 36, 2, 2, 2, 26}
};
/* One pass over each candidate book; only the smallest sufficient linbits
 * in each escape family can be optimal. */
static inline unsigned cats_mpeg_audio__mp3_region_cost(const int *q, unsigned a, unsigned b, unsigned *book)
{
  unsigned peak = 0, best = UINT32_MAX;
  *book = 0;
  for (unsigned i = a; i < b; i++) {
    unsigned x = cats_mpeg_audio__abs(q[i]);
    if (x > peak)peak = x;
  }
  if (!peak)return 0;
  for (unsigned k = 1; k < 32; k++) {
    cats_mpeg_audio__hbook3 t = cats_mpeg_audio__hbook(k);
    if (!t.dim)continue;
    if (!t.lin) {
      if (peak >= t.dim)continue;
    } else {
      if (peak > 15 + ((1u << t.lin) -1))continue;
      if (k != 16 && k != 24) {
        cats_mpeg_audio__hbook3 prev = cats_mpeg_audio__hbook(k - 1);
        if (peak <= 15 + ((1u << prev.lin) -1))continue;
      }
    }
    unsigned n = 0;
    for (unsigned i = a; i < b; i += 2) {
      n += cats_mpeg_audio__mp3_hbits(t, cats_mpeg_audio__abs(q[i]), cats_mpeg_audio__abs(q[i + 1]));
      if (n >= best)break;
    }
    if (n < best) {
      best = n;
      *book = k;
    }
  }
  return best;
}
typedef struct {
  cats_mpeg_audio__granule g;
  unsigned r0, r1, bound[2], quad;
  double error;
} cats_mpeg_audio__mp3_choice;
typedef struct {
  size_t lr_frames, ms_frames, book_regions[32], count1_granules[2], block_granules[4], crc_frames;
  double legacy_sse, selected_sse;
} cats_mpeg_audio_mp3_adaptive_stats;
/* Compare multiple legal scalefactor-band region boundaries, both count1
 * tables and the all-pair alternative. Exact bits including escape/signs. */
static inline void cats_mpeg_audio__mp3_layout(cats_mpeg_audio__mp3_choice *p, unsigned ri, unsigned last, unsigned last_big, unsigned block)
{
  static const uint8_t layouts[][2] = {{7, 7}, {3, 7}, {5, 5}, {0, 7}, {15, 5}, {2, 3}, {9, 5}, {5, 7}, {7, 3}};
  unsigned sfb[23] = {0};
  for (unsigned i = 0; i < 22; i++)sfb[i + 1] = sfb[i] + cats_mpeg_audio__sfb3[ri][i];
  unsigned pair_end = (last + 1) / 2 * 2, base = (last_big + 1) / 2 * 2, best = UINT32_MAX;
  for (unsigned mode = 0; mode < 3; mode++) {
    unsigned e = mode ? base + 2 * (mode - 1) : pair_end;
    if (e > 576 || e > pair_end)continue;
    unsigned qe = e + ((last > e ? last - e : 0) +3) / 4 * 4;
    if (qe > 576)continue;
    if (!mode)qe = e;
    unsigned qc[2] = {0, 0};
    for (unsigned i = e; i < qe; i += 4) {
      unsigned pat = 0, sign = 0;
      for (unsigned j = 0; j < 4; j++) {
        unsigned nz = p->g.q[i + j] != 0;
        pat = pat * 2 + nz;
        sign += nz;
      }
      qc[0] += cats_mpeg_audio__qa_len[pat] + sign;
      qc[1] += 4 + sign;
    }
    unsigned quad = qc[0] < qc[1] ? 0 : 1;
    for (unsigned l = 0; l < (block ? 1 : sizeof(layouts) / sizeof(layouts[0])); l++) {
      unsigned r0 = layouts[l][0], r1 = layouts[l][1], b0 = block ? (block == 2 ? (ri == 8 ? 72 : 36) : (ri < 3 ? 36 : ri == 8 ? 108 : 54)) : sfb[r0 + 1], b1 = block ? 576 : sfb[r0 + r1 + 2], a = b0 < e ? b0 : e, b = b1 < e ? b1 : e, books[3];
      unsigned bits = qc[quad] + cats_mpeg_audio__mp3_region_cost(p->g.q, 0, a, &books[0]) + cats_mpeg_audio__mp3_region_cost(p->g.q, a, b, &books[1]) + cats_mpeg_audio__mp3_region_cost(p->g.q, b, e, &books[2]);
      if (bits < best) {
        best = bits;
        p->g.big = e / 2;
        p->g.quad_end = qe;
        memcpy(p->g.book, books, sizeof books);
        p->quad = quad;
        p->r0 = r0;
        p->r1 = r1;
        p->bound[0] = b0;
        p->bound[1] = b1;
      }
    }
  }
  p->g.bits = best;
}
static inline double cats_mpeg_audio__mp3_error(const double *x, const cats_mpeg_audio__granule *g)
{
  double e = 0, scale = pow(2.0, ((double)g->gain - 210) / 4);
  for (unsigned i = 0; i < 576; i++) {
    double q = g->q[i], v = pow(fabs(q), 4.0 / 3.0) * scale;
    if (q < 0)v = -v;
    double d = x[i] - v;
    e += d * d;
  }
  return e;
}
static inline void cats_mpeg_audio__mp3_quant(const double *x, unsigned budget, unsigned ri, unsigned block, cats_mpeg_audio__mp3_choice *out)
{
  cats_mpeg_audio__mp3_choice p;
  memset(&p, 0, sizeof p);
  double a[576], peak = 0;
  for (unsigned i = 0; i < 576; i++) {
    a[i] = pow(fabs(x[i]), 0.75);
    if (a[i] > peak)peak = a[i];
  }
  double start = peak ? 210 + 16.0 / 3.0 * log2(peak / 8206) : 0;
  unsigned gain = start > 1 ? (unsigned)(start - 1) : 0;
  /* Binary search a feasible gain; the final neighbourhood is explicitly
   * checked because Huffman length need not be strictly monotone. */
  unsigned lo = gain, hi = 255;
  while (lo < hi) {
    unsigned m = (lo + hi) / 2;
    double f = pow(2.0, (210.0 - m) * 3.0 / 16);
    unsigned last = 0, big = 0;
    int over = 0;
    for (unsigned i = 0; i < 576; i++) {
      double v = a[i] * f + 0.4054;
      if (v >= 8207) {
        over = 1;
        break;
      }
      unsigned q = (unsigned)v;
      p.g.q[i] = x[i] < 0 ? -(int)q : (int)q;
      if (q) {
        last = i + 1;
        if (q > 1)big = i + 1;
      }
    }
    if (!over)cats_mpeg_audio__mp3_layout(&p, ri, last, big, block);
    if (over || p.g.bits > budget)lo = m + 1;
    else hi = m;
  }
  /* Include the legacy allocation as a guaranteed feasible alternative. */
  if (!block) {
    cats_mpeg_audio__quant(x, budget, cats_mpeg_audio__regions[ri], &out->g);
    out->r0 = out->r1 = 7;
    out->bound[0] = cats_mpeg_audio__regions[ri][0];
    out->bound[1] = cats_mpeg_audio__regions[ri][1];
    out->quad = 1;
    out->error = cats_mpeg_audio__mp3_error(x, &out->g);
  } else {
    memset(out, 0, sizeof *out);
    out->g.gain = 255;
    out->bound[0] = block == 2 ? (ri == 8 ? 72 : 36) : (ri < 3 ? 36 : ri == 8 ? 108 : 54);
    out->bound[1] = 576;
    out->error = cats_mpeg_audio__mp3_error(x, &out->g);
  }
  unsigned first = lo > 3 ? lo - 3 : 0;
  if (first < gain)first = gain;
  unsigned lastgain = lo < 252 ? lo + 3 : 255;
  for (unsigned m = first; m <= lastgain; m++) {
    double f = pow(2.0, (210.0 - m) * 3.0 / 16);
    unsigned last = 0, big = 0, nz = 0;
    int over = 0;
    for (unsigned i = 0; i < 576; i++) {
      double v = a[i] * f + 0.4054;
      if (v >= 8207) {
        over = 1;
        break;
      }
      unsigned q = (unsigned)v;
      p.g.q[i] = x[i] < 0 ? -(int)q : (int)q;
      if (q) {
        last = i + 1;
        nz++;
        if (q > 1)big = i + 1;
      }
    }
    if (over)continue;
    cats_mpeg_audio__mp3_layout(&p, ri, last, big, block);
    if (p.g.bits > budget)continue;
    p.g.gain = m;
    p.g.nz = nz;
    p.error = cats_mpeg_audio__mp3_error(x, &p.g);
    if (p.error < out->error || (p.error == out->error && p.g.bits < out->g.bits)) * out = p;
  }
}
/* Initial sequential allocation (as in legacy), then give unused bits to
 * each granule/channel in turn, accepting only actual error reductions. */
static inline double cats_mpeg_audio__mp3_allocate(double x[4][576], unsigned units, unsigned budget, unsigned ri, const unsigned *blocks, cats_mpeg_audio__mp3_choice *p)
{
  unsigned left = budget;
  double e = 0;
  for (unsigned i = 0; i < units; i++) {
    unsigned b = left / (units - i);
    if (b > 4095)b = 4095;
    cats_mpeg_audio__mp3_quant(x[i], b, ri, blocks[i], p + i);
    left -= p[i].g.bits;
  }
  for (unsigned i = 0; i < units && left; i++) {
    unsigned b = p[i].g.bits + left;
    if (b > 4095)b = 4095;
    cats_mpeg_audio__mp3_choice q;
    cats_mpeg_audio__mp3_quant(x[i], b, ri, blocks[i], &q);
    if (q.error < p[i].error) {
      left += p[i].g.bits;
      left -= q.g.bits;
      p[i] = q;
    }
  }
  for (unsigned i = 0; i < units; i++)e += p[i].error;
  return e;
}
/* Switched hybrid analysis. MDCT normalization is 2/N, where N is
 * the coefficient count (18 or 6). Short spectra are reordered into SFB/window order. */
static inline void cats_mpeg_audio__mp3_transform_switch_v1730(const cats_mpeg_audio__tables *t, const void *pcm, unsigned normalized, size_t frames, unsigned channels, unsigned ch, size_t base, double history[32][18], unsigned block, unsigned ri, double *xr)
{
  if (!block) {
    cats_mpeg_audio__transform_v1730(t, pcm, normalized, frames, channels, ch, base, history, xr);
    return;
  }
  const double pi = 3.14159265358979323846;
  double next[32][18], raw[576];
  for (unsigned j = 0; j < 18; j++) {
    double sb[32];
    cats_mpeg_audio__analysis_v1730(t, pcm, normalized, frames, channels, ch, base + j * 32 + 31, sb);
    for (unsigned k = 0; k < 32; k++)next[k][j] = (k & j & 1) ? -sb[k] : sb[k];
  }
  for (unsigned k = 0; k < 32; k++) {
    double x[36];
    memcpy(x, history[k], 18 * sizeof(double));
    memcpy(x + 18, next[k], 18 * sizeof(double));
    if (block == 2) {
      for (unsigned w = 0; w < 3; w++)for (unsigned f = 0; f < 6; f++) {
          double v = 0;
          for (unsigned i = 0; i < 12; i++)v += x[6 + 6 * w + i] * sin(pi * (i + 0.5) / 12) * cos(pi / 6 * (i + 0.5 + 3) * (f + 0.5));
          raw[k * 18 + 3 * f + w] = v / 3;
        }
    } else for (unsigned f = 0; f < 18; f++) {
        double v = 0;
        for (unsigned i = 0; i < 36; i++) {
          double win = sin(pi * (i + 0.5) / 36);
          if (block == 1) {
            if (i >= 18 && i < 24)win = 1;
            else if (i >= 24 && i < 30)win = sin(pi * (i - 18 + 0.5) / 12);
            else if (i >= 30)win = 0;
          } else {
            if (i < 6)win = 0;
            else if (i < 12)win = sin(pi * (i - 6 + 0.5) / 12);
            else if (i < 18)win = 1;
          }
          v += x[i] * win * cos(pi / 18 * (i + 0.5 + 9) * (f + 0.5));
        }
        raw[k * 18 + f] = v / 9;
      }
  }
  memcpy(history, next, sizeof next);
  if (block == 2) {
    unsigned pos = 0;
    for (unsigned b = 0; b < 13; b++) {
      unsigned n = cats_mpeg_audio__sfbshort3[ri][b];
      for (unsigned w = 0; w < 3; w++)for (unsigned j = 0; j < n; j++)xr[pos + w * n + j] = raw[pos + 3 * j + w];
      pos += 3 * n;
    }
  } else {
    memcpy(xr, raw, sizeof raw);
    for (unsigned k = 1; k < 32; k++)for (unsigned j = 0; j < 8; j++) {
        unsigned lo = k * 18 - 1 - j, hi = k * 18 + j;
        double a = xr[lo], b = xr[hi];
        xr[lo] = a * t->cs[j] + b * t->ca[j];
        xr[hi] = b * t->cs[j] - a * t->ca[j];
      }
  }
}
static inline void cats_mpeg_audio__mp3_transform_switch(const cats_mpeg_audio__tables *t, const int16_t *pcm, size_t frames, unsigned channels, unsigned ch, size_t base, double history[32][18], unsigned block, unsigned ri, double *xr)
{
  cats_mpeg_audio__mp3_transform_switch_v1730(t, pcm, 0, frames, channels, ch, base, history, block, ri, xr);
}
/* Detect a sudden increase over recent 96-sample energy, compensating the
 * analysis bank's approximate 256-sample group delay. */
static inline int cats_mpeg_audio__mp3_attack_v1730(const void *pcm, unsigned normalized, size_t n, unsigned ch, size_t granule)
{
  size_t base = granule * 576;
  double recent[3] = {0, 0, 0};
  for (int b = -3; b < 6; b++) {
    int64_t at = (int64_t)base - 256 + 96 * b;
    double e = 0;
    for (unsigned j = 0; j < 96; j++) {
      int64_t i = at + j;
      if (i >= 0 && (uint64_t)i < n)for (unsigned k = 0; k < ch; k++) {
          double v = cats_mpeg_audio__sample_v1730(pcm, normalized, (size_t)i * ch + k);
          e += v * v;
        }
    }
    if (b >= 0 && e > 0.05 * ch && e > 8 * (recent[0] + recent[1] + recent[2]) / 3 + 0.015 * ch && e > 3 * recent[2])return 1;
    recent[0] = recent[1];
    recent[1] = recent[2];
    recent[2] = e;
  }
  return 0;
}
static inline int cats_mpeg_audio__mp3_attack(const int16_t *pcm, size_t n, unsigned ch, size_t granule)
{
  return cats_mpeg_audio__mp3_attack_v1730(pcm, 0, n, ch, granule);
}
/* Standard CBR, optional switched blocks and CRC, LR/MS frame selection. */
static inline int cats_mpeg_audio_encode_mp3_adaptive_ex(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats, cats_mpeg_audio_mp3_adaptive_stats *adaptive, unsigned transient, unsigned protect)
{
  if (transient > 1 || protect > 1)return -1;
  static const unsigned rates[9] = {44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000}, br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, br2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  if (!pcm || !samples || !c || !out || !out_bytes || c->channels < 1 || c->channels > 2 || samples % c->channels)return -1;
  unsigned ri = 0, bi = 1;
  while (ri < 9 && rates[ri] != c->sample_rate)ri++;
  if (ri == 9)return -1;
  unsigned ver = ri < 3 ? 3 : ri < 6 ? 2 : 0, granules = ver == 3 ? 2 : 1, fs = granules * 576, ch = c->channels, units = granules * ch;
  const unsigned *br = ver == 3 ? br1 : br2;
  unsigned limit = ver == 0 ? 9 : 15;
  while (bi < limit && br[bi] * 1000 != c->bitrate)bi++;
  if (bi == limit)return -1;
  size_t n = samples / ch, delay = 1057;
  if (n > SIZE_MAX - 2304)return -1;
  size_t frames = (n + delay + fs - 1) / fs;
  if (frames < 2)frames = 2;
  unsigned unit = 72 * granules * c->bitrate / c->sample_rate, rem = 72 * granules * c->bitrate % c->sample_rate, side = ver == 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17);
  if (unit < 4 + side + 2 * protect || frames > SIZE_MAX / (unit + 1))return -1;
  uint8_t *data = (uint8_t*)calloc(frames, unit + 1);
  if (!data)return -2;
  cats_mpeg_audio__tables t;
  cats_mpeg_audio__init(&t);
  double hist[2][32][18] = {{{0}}};
  size_t at = 0;
  unsigned acc = 0;
  cats_mpeg_audio_stats st = {frames, 0, 0, delay, frames*fs - n - delay};
  cats_mpeg_audio_mp3_adaptive_stats as;
  memset(&as, 0, sizeof as);
  unsigned previous = 0;
  for (size_t f = 0; f < frames; f++) {
    acc += rem;
    unsigned pad = acc >= c->sample_rate;
    if (pad)acc -= c->sample_rate;
    unsigned len = unit + pad, budget = (len - 4 - side - 2 * protect) * 8;
    double x[4][576], ms[4][576];
    cats_mpeg_audio__mp3_choice best[4], other[4];
    unsigned left = budget, mode = 0, blocks[4] = {0, 0, 0, 0}, switched = 0;
    double olderr = 0;
    for (unsigned gr = 0; gr < granules; gr++) {
      unsigned block = 0;
      size_t gi = f * granules + gr;
      if (transient) {
        int now = cats_mpeg_audio__mp3_attack(pcm, n, ch, gi), next = (gi + 1 < frames * granules) && cats_mpeg_audio__mp3_attack(pcm, n, ch, gi + 1);
        if (previous == 1)block = 2;
        else if (previous == 2)block = now ? 2 : 3;
        else block = (next || (!gi && now)) ? 1 : 0;
        previous = block;
      }
      if (block)switched = 1;
      as.block_granules[block]++;
      for (unsigned k = 0; k < ch; k++) {
        unsigned i = gr * ch + k;
        blocks[i] = block;
        cats_mpeg_audio__mp3_transform_switch(&t, pcm, n, ch, k, f * fs + gr * 576, hist[k], block, ri, x[i]);
      }
    }
    double err = cats_mpeg_audio__mp3_allocate(x, units, budget, ri, blocks, other), selected = err;
    if (!switched) {
      for (unsigned i = 0; i < units; i++) {
        unsigned b = left / (units - i);
        if (b > 4095)b = 4095;
        cats_mpeg_audio__quant(x[i], b, cats_mpeg_audio__regions[ri], &best[i].g);
        left -= best[i].g.bits;
        best[i].error = cats_mpeg_audio__mp3_error(x[i], &best[i].g);
        olderr += best[i].error;
        best[i].r0 = best[i].r1 = 7;
        best[i].bound[0] = cats_mpeg_audio__regions[ri][0];
        best[i].bound[1] = cats_mpeg_audio__regions[ri][1];
        best[i].quad = 1;
      }
      selected = olderr;
      if (err <= selected) {
        memcpy(best, other, units * sizeof(*best));
        selected = err;
      }
    } else {
      olderr = err;
      memcpy(best, other, units * sizeof(*best));
    }
    /* Keep first two modes stable for raw MP3 demux startup. */
    if (ch == 2 && f >= 2) {
      for (unsigned gr = 0; gr < granules; gr++)for (unsigned i = 0; i < 576; i++) {
          double l = x[gr * 2][i], r = x[gr * 2 + 1][i];
          ms[gr * 2][i] = (l + r) * 0.7071067811865475244;
          ms[gr * 2 + 1][i] = (l - r) * 0.7071067811865475244;
        }
      err = cats_mpeg_audio__mp3_allocate(ms, units, budget, ri, blocks, other);
      if (err < selected) {
        memcpy(best, other, units * sizeof(*best));
        selected = err;
        mode = 1;
      }
    }
    as.legacy_sse += olderr;
    as.selected_sse += selected;
    if (mode)as.ms_frames++;
    else as.lr_frames++;
    cats_mpeg_audio__bw w = {data + at, 0, (size_t)len * 8, 0};
    cats_mpeg_audio__put(&w, 11, 0x7ff);
    cats_mpeg_audio__put(&w, 2, ver);
    cats_mpeg_audio__put(&w, 2, 1);
    cats_mpeg_audio__put(&w, 1, !protect);
    cats_mpeg_audio__put(&w, 4, bi);
    cats_mpeg_audio__put(&w, 2, ri % 3);
    cats_mpeg_audio__put(&w, 1, pad);
    cats_mpeg_audio__put(&w, 1, 0);
    cats_mpeg_audio__put(&w, 2, ch == 1 ? 3 : mode ? 1 : 0);
    cats_mpeg_audio__put(&w, 2, mode ? 2 : 0);
    cats_mpeg_audio__put(&w, 4, 0);
    if (protect)cats_mpeg_audio__put(&w, 16, 0);
    cats_mpeg_audio__put(&w, ver == 3 ? 9 : 8, 0);
    cats_mpeg_audio__put(&w, ver == 3 ? (ch == 1 ? 5 : 3) : ch, 0);
    if (ver == 3)cats_mpeg_audio__put(&w, 4 * ch, 0);
    for (unsigned i = 0; i < units; i++) {
      cats_mpeg_audio__mp3_choice *p = best + i;
      cats_mpeg_audio__granule *g = &p->g;
      st.nonzero_coefficients += g->nz;
      cats_mpeg_audio__put(&w, 12, g->bits);
      cats_mpeg_audio__put(&w, 9, g->big);
      cats_mpeg_audio__put(&w, 8, g->gain);
      cats_mpeg_audio__put(&w, ver == 3 ? 4 : 9, 0);
      cats_mpeg_audio__put(&w, 1, blocks[i] != 0);
      if (blocks[i]) {
        cats_mpeg_audio__put(&w, 2, blocks[i]);
        cats_mpeg_audio__put(&w, 1, 0);
        for (unsigned j = 0; j < 2; j++) {
          cats_mpeg_audio__put(&w, 5, g->book[j]);
          as.book_regions[g->book[j]]++;
        }
        cats_mpeg_audio__put(&w, 9, 0);
      } else {
        for (unsigned j = 0; j < 3; j++) {
          cats_mpeg_audio__put(&w, 5, g->book[j]);
          as.book_regions[g->book[j]]++;
        }
        cats_mpeg_audio__put(&w, 4, p->r0);
        cats_mpeg_audio__put(&w, 3, p->r1);
      }
      if (ver == 3)cats_mpeg_audio__put(&w, 1, 0);
      cats_mpeg_audio__put(&w, 1, 0);
      cats_mpeg_audio__put(&w, 1, p->quad);
      as.count1_granules[p->quad]++;
    }
    if (w.bit != (4u+side + 2 * protect) * 8u) {
      free(data);
      return -1;
    }
    if (protect) {
      unsigned crc = cats_mpeg_audio__crc16(data + at, 16, 16, 65535);
      crc = cats_mpeg_audio__crc16(data + at, 48, side * 8, crc);
      data[at + 4] = (uint8_t)(crc >> 8);
      data[at + 5] = (uint8_t)crc;
      as.crc_frames++;
    }
    for (unsigned i = 0; i < units; i++) {
      cats_mpeg_audio__mp3_choice *p = best + i;
      cats_mpeg_audio__granule *g = &p->g;
      size_t before = w.bit;
      for (unsigned j = 0; j < 2 * g->big; j += 2)cats_mpeg_audio__mp3_hput(&w, g->q[j], g->q[j + 1], g->book[cats_mpeg_audio__region(j, p->bound)]);
      for (unsigned j = 2 * g->big; j < g->quad_end; j += 4) {
        unsigned pat = 0;
        for (unsigned z = 0; z < 4; z++)pat = pat * 2 + (g->q[j + z] != 0);
        cats_mpeg_audio__put(&w, p->quad ? 4 : cats_mpeg_audio__qa_len[pat], p->quad ? 15 - pat : cats_mpeg_audio__qa_code[pat]);
        for (unsigned z = 0; z < 4; z++)if (g->q[j + z])cats_mpeg_audio__put(&w, 1, g->q[j + z] < 0);
      }
      if (w.bad || w.bit - before != g->bits) {
        free(data);
        return -1;
      }
    }
    at += len;
  }
  st.bytes = at;
  *out = data;
  *out_bytes = at;
  if (stats) * stats = st;
  if (adaptive) * adaptive = as;
  return 0;
}

static inline int cats_mpeg_audio_encode_mp3_adaptive(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats, cats_mpeg_audio_mp3_adaptive_stats *adaptive)
{
  return cats_mpeg_audio_encode_mp3_adaptive_ex(pcm, samples, c, out, out_bytes, stats, adaptive, 0, 0);
}

/* ---- perceptual Layer III encoder (MPEG-1, 32/44.1/48 kHz, mono/stereo) ----------------
 * Replaces the single global-gain / MSE quantiser with:
 *   - per-band masking thresholds (Bark spreading + absolute threshold of hearing),
 *   - closed-form scalefactor selection, then one binary search on a global noise
 *     offset so each granule exactly fills its bit budget,
 *   - exact Huffman region/table optimisation from per-band prefix costs,
 *   - adaptive L/R / M/S per frame from estimated perceptual entropy,
 *   - a real bit reservoir (main_data_begin) driven by perceptual entropy,
 *   - long/start/short/stop block switching (short blocks keep the plain quantiser).
 * Output is standard MPEG-1 Layer III. Other sample rates fall back to
 * cats_mpeg_audio_encode_mp3().
 */
#ifndef CATS_MPEG_AUDIO_MP3Q_V1
#define CATS_MPEG_AUDIO_MP3Q_V1
static const uint8_t cats_mp3q_lin24[8] = {4, 5, 6, 7, 8, 9, 11, 13};
typedef struct cats_mp3q_unit {
  int q[576];
  unsigned gg, big, quad_end, table[3], r0, r1, bound[2], quad, bits, part2, slen_idx, block, nz;
  uint8_t sf[22];
} cats_mp3q_unit;
typedef struct cats_mp3q_model {
  unsigned ri, start[23];
  double spread[22][22], ath[22], gtab[320];
  cats_mpeg_audio__hbook3 tab[32];
  unsigned maxv[32];
} cats_mp3q_model;
static const uint8_t cats_mp3q_slen[16][2] = {{0, 0}, {0, 1}, {0, 2}, {0, 3}, {3, 0}, {1, 1}, {1, 2}, {1, 3},
  {2, 1}, {2, 2}, {2, 3}, {3, 1}, {3, 2}, {3, 3}, {4, 2}, {4, 3}};
static inline double cats_mp3q_bark(double f)
{
  return 13.0 * atan(0.00076 * f) + 3.5 * atan((f / 7500.0) * (f / 7500.0));
}
static inline void cats_mp3q_init(cats_mp3q_model *m, unsigned ri, const cats_mpeg_audio__tables *t)
{
  static const unsigned rates[3] = {44100, 48000, 32000};
  double z[22], fc[22], efs = 0, xr[576], hist[32][18];
  unsigned b, j, k, i;
  int16_t sine[2304];
  m->ri = ri;
  m->start[0] = 0;
  for (b = 0; b < 22; b++) m->start[b + 1] = m->start[b] + cats_mpeg_audio__sfb3[ri][b];
  for (b = 0; b < 22; b++) {
    fc[b] = ((double)m->start[b] + 0.5 * (double)cats_mpeg_audio__sfb3[ri][b]) * (double)rates[ri] * 0.5 / 576.0;
    z[b] = cats_mp3q_bark(fc[b]);
  }
  for (b = 0; b < 22; b++) {
    for (j = 0; j < 22; j++) {
      double dz = z[b] - z[j], s = 15.81 + 7.5 * (dz + 0.474) - 17.5 * sqrt(1.0 + (dz + 0.474) * (dz + 0.474));
      double off = -(9.0 + 0.5 * z[j]);   /* masker-to-threshold offset, dB */
      m->spread[b][j] = pow(10.0, (s + off) / 10.0);
    }
  }
  /* energy of a full-scale 4 kHz sine in one granule (steady state) calibrates the ATH */
  for (i = 0; i < 2304; i++) sine[i] = (int16_t)floor(32767.0 * sin(6.283185307179586 * 4000.0 * (double)i / 44100.0) + 0.5);
  memset(hist, 0, sizeof hist);
  for (k = 0; k < 3; k++) cats_mpeg_audio__transform(t, sine, 2304, 1, 0, 576u * k, hist, xr);
  for (i = 0; i < 576; i++) efs += xr[i] * xr[i];
  for (b = 0; b < 22; b++) {
    double f = fc[b] / 1000.0, ath;
    if (f < 0.02) f = 0.02;
    ath = 3.64 * pow(f, -0.8) - 6.5 * exp(-0.6 * (f - 3.3) * (f - 3.3)) + 0.001 * pow(f, 4.0);
    if (ath > 70.0) ath = 70.0;
    /* tone energy at ATH relative to a 96 dB SPL full-scale sine, spread over the lines of the band */
    m->ath[b] = efs * pow(10.0, (ath - 96.0 + 3.0) / 10.0) / 4.0;
  }
  for (i = 0; i < 320; i++) m->gtab[i] = pow(2.0, ((double)((int)i - 32) * -1.0 + 210.0) * 3.0 / 16.0);
  memset(m->tab, 0, sizeof m->tab);
  for (i = 1; i < 32; i++) {
    m->tab[i] = cats_mpeg_audio__hbook(i);
    if (!m->tab[i].dim) m->maxv[i] = 0;
    else if (!m->tab[i].lin) m->maxv[i] = m->tab[i].dim - 1;
    else m->maxv[i] = 15u + (1u << (i < 24 ? cats_mpeg_audio__lin[i - 16] : cats_mp3q_lin24[i - 24])) - 1u;
  }
}
/* Exact Huffman layout of u->q. Fills big, quad_end, tables, regions, quad, bits (excl. part2). */
static inline unsigned cats_mp3q_layout(const cats_mp3q_model *m, cats_mp3q_unit *u)
{
  static const unsigned flat[13] = {1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15};
  const int *q = u->q;
  unsigned last = 576, lastbig, e, qe, nb, b, t, i, j;
  uint32_t vmask[22];
  unsigned peak[22];
  uint32_t pc[15][23];            /* prefix cost: 13 flat trees, tree 16, tree 24 */
  uint32_t pn[2][23];             /* prefix escape counts for tree 16 / 24 */
  uint32_t best_cost[23][23];
  uint8_t best_tab[23][23];
  unsigned best = UINT32_MAX, qc[2] = {0, 0};
  while (last && !q[last - 1]) last--;
  if (!last) {
    u->big = u->quad_end = 0;
    u->table[0] = u->table[1] = u->table[2] = 0;
    u->r0 = u->r1 = 0;
    u->bound[0] = u->bound[1] = 0;
    u->quad = 0;
    u->bits = 0;
    return 0;
  }
  lastbig = last;
  while (lastbig && cats_mpeg_audio__abs(q[lastbig - 1]) <= 1) lastbig--;
  e = (lastbig + 1) & ~1u;
  for (;;) {
    qe = e + ((last > e ? last - e : 0) + 3) / 4 * 4;
    if (qe <= 576) break;
    e += 2;
  }
  for (i = e; i < qe; i += 4) {
    unsigned pat = 0, sg = 0;
    for (j = 0; j < 4; j++) {
      unsigned nz = q[i + j] != 0;
      pat = pat * 2 + nz;
      sg += nz;
    }
    qc[0] += cats_mpeg_audio__qa_len[pat] + sg;
    qc[1] += 4 + sg;
  }
  u->quad = qc[1] < qc[0];
  nb = 0;
  while (nb < 22 && m->start[nb] < e) nb++;
  for (t = 0; t < 15; t++) pc[t][0] = 0;
  pn[0][0] = pn[1][0] = 0;
  for (b = 0; b < nb; b++) {
    unsigned a0 = m->start[b], a1 = m->start[b + 1] < e ? m->start[b + 1] : e, pk = 0;
    uint32_t cost[15];
    for (i = a0; i < a1; i++) {
      unsigned v = cats_mpeg_audio__abs(q[i]);
      if (v > pk) pk = v;
    }
    peak[b] = pk;
    for (t = 0; t < 13; t++) {
      const cats_mpeg_audio__hbook3 *tb = &m->tab[flat[t]];
      uint32_t c = 0;
      if (pk > m->maxv[flat[t]]) {
        cost[t] = 0;
      } else {
        for (i = a0; i < a1; i += 2) {
          unsigned x = cats_mpeg_audio__abs(q[i]), y = cats_mpeg_audio__abs(q[i + 1]);
          c += tb->len[x * tb->dim + y];
        }
        cost[t] = c;
      }
    }
    for (t = 0; t < 2; t++) {
      const cats_mpeg_audio__hbook3 *tb = &m->tab[t ? 24 : 16];
      uint32_t c = 0;
      for (i = a0; i < a1; i += 2) {
        unsigned x = cats_mpeg_audio__abs(q[i]), y = cats_mpeg_audio__abs(q[i + 1]);
        c += tb->len[(x > 15 ? 15 : x) * 16 + (y > 15 ? 15 : y)];
      }
      cost[13 + t] = c;
    }
    vmask[b] = 0;
    for (t = 0; t < 13; t++) if (pk <= m->maxv[flat[t]]) vmask[b] |= 1u << t;
    for (t = 0; t < 15; t++) pc[t][b + 1] = pc[t][b] + cost[t];
    for (t = 0; t < 2; t++) {
      unsigned n2 = 0;
      for (i = a0; i < a1; i++) n2 += cats_mpeg_audio__abs(q[i]) >= 15;
      pn[t][b + 1] = pn[t][b] + n2;
    }
  }
  /* best table for every band range [i, j) */
  for (i = 0; i < nb; i++) {
    unsigned pk = 0;
    uint32_t vm = 0x1FFFu;
    for (j = i + 1; j <= nb; j++) {
      uint32_t bc = UINT32_MAX;
      unsigned bt = 0, set;
      if (peak[j - 1] > pk) pk = peak[j - 1];
      vm &= vmask[j - 1];
      if (!pk) {
        best_cost[i][j] = 0;
        best_tab[i][j] = 0;
        continue;
      }
      for (t = 0; t < 13; t++) {
        if (vm & (1u << t)) {
          uint32_t c = pc[t][j] - pc[t][i];
          if (c < bc) {
            bc = c;
            bt = flat[t];
          }
        }
      }
      for (set = 0; set < 2; set++) {
        unsigned k0 = set ? 24 : 16, kk;
        for (kk = k0; kk < k0 + 8; kk++) {
          if (m->maxv[kk] >= pk) {
            const uint8_t *lt = set ? cats_mp3q_lin24 : cats_mpeg_audio__lin;
            uint32_t c = pc[13 + set][j] - pc[13 + set][i] + (uint32_t)lt[kk - k0] * (pn[set][j] - pn[set][i]);
            if (c < bc) {
              bc = c;
              bt = kk;
            }
            break;
          }
        }
      }
      best_cost[i][j] = bc;
      best_tab[i][j] = (uint8_t)bt;
    }
  }
  {
    unsigned r0, r1;
    unsigned bests[2] = {0, 0};
    for (r0 = 0; r0 < 16; r0++) {
      unsigned c0 = r0 + 1 < nb ? r0 + 1 : nb;
      for (r1 = 0; r1 < 8; r1++) {
        unsigned c1 = r0 + r1 + 2 < nb ? r0 + r1 + 2 : nb;
        uint32_t cost = (c0 ? best_cost[0][c0] : 0) + (c1 > c0 ? best_cost[c0][c1] : 0) + (nb > c1 ? best_cost[c1][nb] : 0);
        if (cost < best) {
          best = cost;
          bests[0] = r0;
          bests[1] = r1;
          u->table[0] = c0 ? best_tab[0][c0] : 0;
          u->table[1] = c1 > c0 ? best_tab[c0][c1] : 0;
          u->table[2] = nb > c1 ? best_tab[c1][nb] : 0;
        }
      }
    }
    u->r0 = bests[0];
    u->r1 = bests[1];
    u->bound[0] = m->start[bests[0] + 1 < 22 ? bests[0] + 1 : 22];
    u->bound[1] = m->start[bests[0] + bests[1] + 2 < 22 ? bests[0] + bests[1] + 2 : 22];
  }
  u->big = e / 2;
  u->quad_end = qe;
  u->bits = best + qc[u->quad];
  return u->bits;
}
/* Quantise with band offsets G0 (+d); fills q, gg, sf, part2, and bits via layout. Returns total bits
 * (part2 + huffman) or UINT32_MAX when a value exceeds the Huffman range. */
static inline unsigned cats_mp3q_quantize(const cats_mp3q_model *m, const double *x, const double *p34, const double *G0,
    const uint8_t *active, int d, cats_mp3q_unit *u)
{
  int gband[22], gg = -1000, any = 0;
  unsigned b, i, mx1 = 0, mx2 = 0, k, best = 0, bestcost = UINT32_MAX;
  for (b = 0; b < 22; b++) {
    if (active[b]) {
      double g = G0[b] + (double)d;
      gband[b] = (int)floor(g + 0.5);
      if (b < 21 && gband[b] > gg) gg = gband[b];
      any = 1;
    } else gband[b] = -1000;
  }
  if (!any || gg == -1000) gg = 210;
  if (gg > 255) gg = 255;
  if (gg < 0) gg = 0;
  u->gg = (unsigned)gg;
  for (b = 0; b < 22; b++) {
    int sf = 0, e;
    if (b < 21 && active[b]) {
      sf = (gg - gband[b] + 1) / 2;
      if (sf < 0) sf = 0;
      if (sf > (b < 11 ? 15 : 7)) sf = b < 11 ? 15 : 7;
    }
    u->sf[b] = (uint8_t)sf;
    e = gg - 2 * sf;
    {
      double f = m->gtab[e + 32];
      for (i = m->start[b]; i < m->start[b + 1]; i++) {
        double v = p34[i] * f + 0.4054;
        unsigned a;
        if (v >= 8207.0) return UINT32_MAX;
        a = (unsigned)v;
        u->q[i] = x[i] < 0 ? -(int)a : (int)a;
      }
    }
    if (b < 11 && sf > (int)mx1) mx1 = (unsigned)sf;
    if (b >= 11 && b < 21 && sf > (int)mx2) mx2 = (unsigned)sf;
  }
  for (k = 0; k < 16; k++) {
    unsigned s1 = cats_mp3q_slen[k][0], s2 = cats_mp3q_slen[k][1];
    if ((mx1 >> s1) == 0 && (mx2 >> s2) == 0) {
      unsigned c = 11 * s1 + 10 * s2;
      if (c < bestcost) {
        bestcost = c;
        best = k;
      }
    }
  }
  if (bestcost == UINT32_MAX) return UINT32_MAX;
  u->slen_idx = best;
  u->part2 = bestcost;
  cats_mp3q_layout(m, u);
  return u->bits + u->part2;
}
static inline void cats_mp3q_nz(cats_mp3q_unit *u)
{
  unsigned i, n = 0;
  for (i = 0; i < 576; i++) n += u->q[i] != 0;
  u->nz = n;
}
/* per-band analysis: dens (power/line), A (mean sqrt|x|), thresholds T; p34 filled */
static inline double cats_mp3q_analyse(const cats_mp3q_model *m, const double *x, double *p34, double *dens, double *A)
{
  unsigned b, i;
  for (b = 0; b < 22; b++) {
    double e = 0, a = 0;
    unsigned n = m->start[b + 1] - m->start[b];
    for (i = m->start[b]; i < m->start[b + 1]; i++) {
      double s = sqrt(fabs(x[i]));
      p34[i] = s * sqrt(s);
      a += s;
      e += x[i] * x[i];
    }
    dens[b] = e / (double)n;
    A[b] = a / (double)n;
  }
  return 0;
}
#ifndef CATS_MP3Q_GAMMA
#define CATS_MP3Q_GAMMA 0.7   /* 1: noise follows the masking curve, 0: flat MSE noise */
#endif
static inline void cats_mp3q_thresholds(const cats_mp3q_model *m, const double *dens, double *T)
{
  unsigned b, j;
  double ref = 0, wsum = 0;
  for (b = 0; b < 22; b++) {
    double t = m->ath[b];
    for (j = 0; j < 22; j++) {
      double v = dens[j] * m->spread[b][j];
      if (v > t) t = v;
    }
    T[b] = t;
    if (dens[b] > m->ath[b]) {
      double w = (double)(m->start[b + 1] - m->start[b]);
      ref += w * log(t);
      wsum += w;
    }
  }
  /* compress the noise-shaping range toward the signal's mean masking level */
  if (wsum > 0) {
    ref /= wsum;
    for (b = 0; b < 22; b++) {
      double lt = log(T[b]);
      if (lt > log(m->ath[b])) T[b] = exp(CATS_MP3Q_GAMMA * lt + (1.0 - CATS_MP3Q_GAMMA) * ref);
      if (T[b] < m->ath[b]) T[b] = m->ath[b];
    }
  }
}
static inline double cats_mp3q_pe(const cats_mp3q_model *m, const double *dens, const double *T)
{
  unsigned b;
  double pe = 0;
  for (b = 0; b < 22; b++) {
    double r = dens[b] / T[b];
    if (r > 1.0) pe += (double)(m->start[b + 1] - m->start[b]) * 0.5 * log2(1.0 + r);
  }
  return pe;
}
static inline void cats_mp3q_g0(const cats_mp3q_model *m, const double *dens, const double *A, const double *T, double *G0,
    uint8_t *active)
{
  unsigned b;
  for (b = 0; b < 22; b++) {
    active[b] = dens[b] > 1e-30 && A[b] > 1e-15;
    if (active[b]) {
      double s = pow(T[b] / (0.148 * A[b]), 2.0 / 3.0);
      G0[b] = 210.0 + 4.0 * log2(s);
      if (G0[b] > 400.0) G0[b] = 400.0;
      if (G0[b] < -60.0) G0[b] = -60.0;
    } else G0[b] = 0.0;
  }
}
/* binary search for the finest offset that fits `budget` bits */
static inline void cats_mp3q_fit(const cats_mp3q_model *m, const double *x, const double *p34, const double *G0,
    const uint8_t *active, unsigned budget, cats_mp3q_unit *u)
{
  int lo = -60, hi = 260;
  if (budget > 4095) budget = 4095;
  while (lo < hi) {
    int mid = (lo + hi) >> 1;
    unsigned bits = cats_mp3q_quantize(m, x, p34, G0, active, mid, u);
    if (bits <= budget) hi = mid;
    else lo = mid + 1;
  }
  {
    unsigned bits = cats_mp3q_quantize(m, x, p34, G0, active, lo, u);
    while (bits > budget && lo < 400) {
      lo += 2;
      bits = cats_mp3q_quantize(m, x, p34, G0, active, lo, u);
    }
    if (bits > budget) {
      memset(u->q, 0, sizeof u->q);
      u->gg = 210;
      memset(u->sf, 0, sizeof u->sf);
      u->slen_idx = u->part2 = 0;
      cats_mp3q_layout(m, u);
    }
  }
  u->block = 0;
  cats_mp3q_nz(u);
}
typedef struct cats_mp3q_stream {
  uint8_t *data;
  size_t *slot_off, *slot_len;
  size_t cur_frame, cur_off, nframes;
} cats_mp3q_stream;
static inline void cats_mp3q_emit(cats_mp3q_stream *s, const uint8_t *src, size_t n)
{
  while (n && s->cur_frame < s->nframes) {
    size_t space = s->slot_len[s->cur_frame] - s->cur_off, take = n < space ? n : space;
    memcpy(s->data + s->slot_off[s->cur_frame] + s->cur_off, src, take);
    s->cur_off += take;
    src += take;
    n -= take;
    if (s->cur_off == s->slot_len[s->cur_frame]) {
      s->cur_frame++;
      s->cur_off = 0;
    }
  }
}
static inline int cats_mpeg_audio_encode_mp3_q(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c,
    uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats)
{
  static const unsigned rates[3] = {44100, 48000, 32000}, br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
  unsigned ri = 0, bi = 1, ch, units, side, unit_bytes, rem, acc = 0, previous = 0;
  size_t n, delay = 1057, frames, f, at = 0, total_slot = 0, stream_pos = 0;
  cats_mpeg_audio__tables t;
  cats_mp3q_model *m;
  cats_mp3q_stream st_;
  double hist[2][32][18] = {{{0}}}, pe_avg = 0;
  cats_mpeg_audio_stats st;
  uint8_t *data = NULL, md[4200];
  size_t *slot_off = NULL, *slot_len = NULL;
  int rc = 0;
  if (!pcm || !samples || !c || !out || !out_bytes || c->channels < 1 || c->channels > 2 || samples % c->channels) return -1;
  while (ri < 3 && rates[ri] != c->sample_rate) ri++;
  if (ri == 3) return cats_mpeg_audio_encode_mp3(pcm, samples, c, out, out_bytes, stats);
  while (bi < 15 && br1[bi] * 1000 != c->bitrate) bi++;
  if (bi == 15) return -1;
  ch = c->channels;
  units = 2 * ch;
  side = ch == 1 ? 17 : 32;
  n = samples / ch;
  if (n > SIZE_MAX - 2304) return -1;
  frames = (n + delay + 1151) / 1152;
  if (frames < 2) frames = 2;
  unit_bytes = 72 * 2 * c->bitrate / c->sample_rate;
  rem = 72 * 2 * c->bitrate % c->sample_rate;
  if (unit_bytes < 4 + side + 8 || frames > SIZE_MAX / (unit_bytes + 1) / 2) return -1;
  data = (uint8_t *)calloc(frames, unit_bytes + 1);
  slot_off = (size_t *)malloc(frames * sizeof(size_t));
  slot_len = (size_t *)malloc(frames * sizeof(size_t));
  m = (cats_mp3q_model *)malloc(sizeof *m);
  if (!data || !slot_off || !slot_len || !m) {
    rc = -2;
    goto fail;
  }
  cats_mpeg_audio__init(&t);
  cats_mp3q_init(m, ri, &t);
  st = (cats_mpeg_audio_stats){frames, 0, 0, delay, frames * 1152 - n - delay};
  st_.data = data;
  st_.slot_off = slot_off;
  st_.slot_len = slot_len;
  st_.cur_frame = st_.cur_off = 0;
  st_.nframes = frames;
  /* precompute slot layout (CBR padding pattern is deterministic) */
  {
    unsigned a2 = 0;
    size_t pos = 0;
    for (f = 0; f < frames; f++) {
      unsigned pad;
      a2 += rem;
      pad = a2 >= c->sample_rate;
      if (pad) a2 -= c->sample_rate;
      slot_off[f] = pos + 4 + side;
      slot_len[f] = unit_bytes + pad - 4 - side;
      pos += unit_bytes + pad;
    }
  }
  for (f = 0; f < frames; f++) {
    unsigned pad, len, mode = 0, blocks[4] = {0, 0, 0, 0}, k, gr, u_i, switched = 0;
    double x[4][576], xm[4][576], p34[4][576], dens[4][22], A[4][22], T[4][22], G0[4][22], pe_u[4], pe_lr = 0, pe_ms = 0;
    uint8_t act[4][22];
    cats_mp3q_unit unit[4];
    size_t main_begin;
    unsigned slot_bits, avail_bits, target, left, burn;
    acc += rem;
    pad = acc >= c->sample_rate;
    if (pad) acc -= c->sample_rate;
    len = unit_bytes + pad;
    slot_bits = (len - 4 - side) * 8;
    for (gr = 0; gr < 2; gr++) {
      unsigned block = 0;
      size_t gi = f * 2 + gr;
      int now = cats_mpeg_audio__mp3_attack(pcm, n, ch, gi), next = (gi + 1 < frames * 2) && cats_mpeg_audio__mp3_attack(pcm, n, ch, gi + 1);
      if (previous == 1) block = 2;
      else if (previous == 2) block = now ? 2 : 3;
      else block = (next || (!gi && now)) ? 1 : 0;
      previous = block;
      if (block) switched = 1;
      for (k = 0; k < ch; k++) {
        blocks[gr * ch + k] = block;
        cats_mpeg_audio__mp3_transform_switch(&t, pcm, n, ch, k, f * 1152 + gr * 576, hist[k], block, ri, x[gr * ch + k]);
      }
    }
    (void)switched;
    /* analysis and thresholds (long granules only) */
    for (u_i = 0; u_i < units; u_i++) {
      pe_u[u_i] = 200.0;
      if (!blocks[u_i]) {
        cats_mp3q_analyse(m, x[u_i], p34[u_i], dens[u_i], A[u_i]);
        cats_mp3q_thresholds(m, dens[u_i], T[u_i]);
      }
    }
    if (ch == 2 && f >= 2) {
      for (gr = 0; gr < 2; gr++) {
        unsigned i, b;
        double dm[22], ds[22], Tm[22], pl, pr, pm, ps;
        if (blocks[gr * 2]) continue;
        for (i = 0; i < 576; i++) {
          xm[gr * 2][i] = (x[gr * 2][i] + x[gr * 2 + 1][i]) * 0.7071067811865475244;
          xm[gr * 2 + 1][i] = (x[gr * 2][i] - x[gr * 2 + 1][i]) * 0.7071067811865475244;
        }
        for (b = 0; b < 22; b++) {
          double em = 0, es = 0;
          unsigned j;
          for (j = m->start[b]; j < m->start[b + 1]; j++) {
            em += xm[gr * 2][j] * xm[gr * 2][j];
            es += xm[gr * 2 + 1][j] * xm[gr * 2 + 1][j];
          }
          dm[b] = em / (double)(m->start[b + 1] - m->start[b]);
          ds[b] = es / (double)(m->start[b + 1] - m->start[b]);
          Tm[b] = T[gr * 2][b] < T[gr * 2 + 1][b] ? T[gr * 2][b] : T[gr * 2 + 1][b];
        }
        pl = cats_mp3q_pe(m, dens[gr * 2], T[gr * 2]);
        pr = cats_mp3q_pe(m, dens[gr * 2 + 1], T[gr * 2 + 1]);
        pm = cats_mp3q_pe(m, dm, Tm);
        ps = cats_mp3q_pe(m, ds, Tm);
        pe_lr += pl + pr;
        pe_ms += pm + ps;
      }
      mode = pe_ms > 0 && pe_ms < 0.95 * pe_lr;
    }
    if (mode) {
      for (gr = 0; gr < 2; gr++) {
        unsigned i;
        double Tm[22], *Tl = T[gr * 2], *Tr = T[gr * 2 + 1];
        unsigned b;
        if (blocks[gr * 2]) {
          for (i = 0; i < 576; i++) {
            double l = x[gr * 2][i], r = x[gr * 2 + 1][i];
            x[gr * 2][i] = (l + r) * 0.7071067811865475244;
            x[gr * 2 + 1][i] = (l - r) * 0.7071067811865475244;
          }
          continue;
        }
        for (b = 0; b < 22; b++) Tm[b] = Tl[b] < Tr[b] ? Tl[b] : Tr[b];
        for (k = 0; k < 2; k++) {
          memcpy(x[gr * 2 + k], xm[gr * 2 + k], sizeof x[0]);
          cats_mp3q_analyse(m, x[gr * 2 + k], p34[gr * 2 + k], dens[gr * 2 + k], A[gr * 2 + k]);
          memcpy(T[gr * 2 + k], Tm, sizeof Tm);
        }
      }
    }
    for (u_i = 0; u_i < units; u_i++) {
      if (!blocks[u_i]) {
        cats_mp3q_g0(m, dens[u_i], A[u_i], T[u_i], G0[u_i], act[u_i]);
        pe_u[u_i] = cats_mp3q_pe(m, dens[u_i], T[u_i]) + 20.0;
      }
    }
    /* bit reservoir bookkeeping: bytes available before this frame's slot */
    {
      size_t S = total_slot, R = S - stream_pos;
      if (R > 511) {
        uint8_t z[512];
        burn = (unsigned)(R - 511);
        memset(z, 0, sizeof z);
        while (burn) {
          unsigned take = burn > 512 ? 512 : burn;
          cats_mp3q_emit(&st_, z, take);
          stream_pos += take;
          burn -= take;
        }
        R = S - stream_pos;
      }
      main_begin = R;
      avail_bits = (unsigned)((R + (len - 4 - side)) * 8);
    }
    {
      double pe = 0, ratio, want;
      for (u_i = 0; u_i < units; u_i++) pe += pe_u[u_i];
      if (pe_avg <= 0) pe_avg = pe;
      ratio = pe / pe_avg;
      pe_avg = pe_avg * 0.92 + pe * 0.08;
      if (ratio < 0.5) ratio = 0.5;
      if (ratio > 2.0) ratio = 2.0;
      want = (double)slot_bits * pow(ratio, 0.6);
      target = (unsigned)want;
      if (target > avail_bits) target = avail_bits;
      if (target > 4095 * units) target = 4095 * units;
      left = target;
    }
    {
      double wsum = 0;
      unsigned ui;
      for (ui = 0; ui < units; ui++) wsum += pe_u[ui];
      for (ui = 0; ui < units; ui++) {
        unsigned budget = (unsigned)((double)left * pe_u[ui] / wsum);
        if (budget > 4095) budget = 4095;
        wsum -= pe_u[ui];
        if (blocks[ui]) {
          cats_mpeg_audio__mp3_choice ch_;
          cats_mpeg_audio__mp3_quant(x[ui], budget, ri, blocks[ui], &ch_);
          memcpy(unit[ui].q, ch_.g.q, sizeof unit[ui].q);
          unit[ui].gg = ch_.g.gain;
          unit[ui].big = ch_.g.big;
          unit[ui].quad_end = ch_.g.quad_end;
          memcpy(unit[ui].table, ch_.g.book, sizeof unit[ui].table);
          unit[ui].r0 = ch_.r0;
          unit[ui].r1 = ch_.r1;
          unit[ui].bound[0] = ch_.bound[0];
          unit[ui].bound[1] = ch_.bound[1];
          unit[ui].quad = ch_.quad;
          unit[ui].bits = ch_.g.bits;
          unit[ui].part2 = 0;
          unit[ui].slen_idx = 0;
          unit[ui].block = blocks[ui];
          unit[ui].nz = ch_.g.nz;
          memset(unit[ui].sf, 0, sizeof unit[ui].sf);
        } else {
          cats_mp3q_fit(m, x[ui], p34[ui], G0[ui], act[ui], budget, &unit[ui]);
          unit[ui].bits += unit[ui].part2;
        }
        left = left > unit[ui].bits ? left - unit[ui].bits : 0;
      }
    }
    /* main data into a temp buffer, then through the reservoir */
    {
      cats_mpeg_audio__bw w;
      unsigned ui, total_bits;
      memset(md, 0, sizeof md);
      w.p = md;
      w.bit = 0;
      w.limit = sizeof md * 8;
      w.bad = 0;
      for (ui = 0; ui < units; ui++) {
        cats_mp3q_unit *p = &unit[ui];
        size_t before = w.bit;
        unsigned j, s1 = cats_mp3q_slen[p->slen_idx][0], s2 = cats_mp3q_slen[p->slen_idx][1];
        if (!p->block && p->part2) {
          for (j = 0; j < 11; j++) if (s1) cats_mpeg_audio__put(&w, s1, p->sf[j]);
          for (j = 11; j < 21; j++) if (s2) cats_mpeg_audio__put(&w, s2, p->sf[j]);
        }
        for (j = 0; j < 2 * p->big; j += 2) {
          unsigned region = j < p->bound[0] ? 0 : j < p->bound[1] ? 1 : 2;
          cats_mpeg_audio__mp3_hput(&w, p->q[j], p->q[j + 1], p->table[region]);
        }
        for (j = 2 * p->big; j < p->quad_end; j += 4) {
          unsigned pat = 0, z;
          for (z = 0; z < 4; z++) pat = pat * 2 + (p->q[j + z] != 0);
          cats_mpeg_audio__put(&w, p->quad ? 4 : cats_mpeg_audio__qa_len[pat], p->quad ? 15 - pat : cats_mpeg_audio__qa_code[pat]);
          for (z = 0; z < 4; z++) if (p->q[j + z]) cats_mpeg_audio__put(&w, 1, p->q[j + z] < 0);
        }
        if (w.bad || w.bit - before != p->bits) {
          rc = -1;
          goto fail;
        }
      }
      total_bits = (unsigned)w.bit;
      {
        unsigned bytes = (total_bits + 7) / 8;
        cats_mp3q_emit(&st_, md, bytes);
        stream_pos += bytes;
        if ((size_t)(stream_pos) > total_slot + (len - 4 - side)) {
          rc = -1;
          goto fail;
        }
      }
    }
    total_slot += len - 4 - side;
    /* header + side info */
    {
      cats_mpeg_audio__bw w = {data + at, 0, (size_t)(4 + side) * 8, 0};
      unsigned ui;
      cats_mpeg_audio__put(&w, 11, 0x7ff);
      cats_mpeg_audio__put(&w, 2, 3);
      cats_mpeg_audio__put(&w, 2, 1);
      cats_mpeg_audio__put(&w, 1, 1);
      cats_mpeg_audio__put(&w, 4, bi);
      cats_mpeg_audio__put(&w, 2, ri);
      cats_mpeg_audio__put(&w, 1, pad);
      cats_mpeg_audio__put(&w, 1, 0);
      cats_mpeg_audio__put(&w, 2, ch == 1 ? 3 : mode ? 1 : 0);
      cats_mpeg_audio__put(&w, 2, mode ? 2 : 0);
      cats_mpeg_audio__put(&w, 4, 0);
      cats_mpeg_audio__put(&w, 9, (unsigned)main_begin);
      cats_mpeg_audio__put(&w, ch == 1 ? 5 : 3, 0);
      cats_mpeg_audio__put(&w, 4 * ch, 0);
      for (ui = 0; ui < units; ui++) {
        cats_mp3q_unit *p = &unit[ui];
        unsigned j;
        st.nonzero_coefficients += p->nz;
        cats_mpeg_audio__put(&w, 12, p->bits);
        cats_mpeg_audio__put(&w, 9, p->big);
        cats_mpeg_audio__put(&w, 8, p->gg);
        cats_mpeg_audio__put(&w, 4, p->slen_idx);
        cats_mpeg_audio__put(&w, 1, p->block != 0);
        if (p->block) {
          cats_mpeg_audio__put(&w, 2, p->block);
          cats_mpeg_audio__put(&w, 1, 0);
          for (j = 0; j < 2; j++) cats_mpeg_audio__put(&w, 5, p->table[j]);
          cats_mpeg_audio__put(&w, 9, 0);
        } else {
          for (j = 0; j < 3; j++) cats_mpeg_audio__put(&w, 5, p->table[j]);
          cats_mpeg_audio__put(&w, 4, p->r0);
          cats_mpeg_audio__put(&w, 3, p->r1);
        }
        cats_mpeg_audio__put(&w, 1, 0);
        cats_mpeg_audio__put(&w, 1, 0);
        cats_mpeg_audio__put(&w, 1, p->quad);
      }
      if (w.bad || w.bit != (size_t)(4 + side) * 8) {
        rc = -1;
        goto fail;
      }
    }
    at += len;
  }
  st.bytes = at;
  free(slot_off);
  free(slot_len);
  free(m);
  *out = data;
  *out_bytes = at;
  if (stats) *stats = st;
  return 0;
fail:
  free(data);
  free(slot_off);
  free(slot_len);
  free(m);
  return rc;
}
#endif /* CATS_MPEG_AUDIO_MP3Q_V1 */

/* v1416: independent Layer III decoder. All arrays owned by caller state;
 * no global initialization, external library or dynamically loaded codec. */
typedef struct {
  unsigned version, rate, rate_index, channels, bitrate, mode, mode_ext, crc, frame_samples, frame_bytes;
} cats_mpeg_audio_mp3_info;
typedef struct {
  cats_mpeg_audio_l12_decoder synth;
  double pow43[256];
  double overlap[2][32][18], long_imdct[4][36][18], short_imdct[12][6], cs[8], ca[8];
  int16_t tree[32][256][2];
  uint8_t reservoir[511];
  size_t reservoir_bytes;
  unsigned rate, channels;
} cats_mpeg_audio_mp3_decoder;
static inline int cats_mpeg_audio_mp3_header(const uint8_t *p, size_t n, cats_mpeg_audio_mp3_info *out)
{
  static const unsigned rate[3] = {44100, 48000, 32000}, br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, br2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  if (!p || n < 4 || !out || p[0] != 255 || (p[1] & 0xe6) != 0xe2)return -1;
  unsigned v = (p[1] >> 3) & 3, r = (p[2] >> 2) & 3, b = p[2] >> 4;
  if (v == 1 || r == 3 || !b || b == 15 || (p[3] & 3) == 2)return -1;
  cats_mpeg_audio_mp3_info h;
  h.version = v;
  h.rate_index = r + (v == 3 ? 0 : v == 2 ? 3 : 6);
  h.rate = rate[r] / (v == 3 ? 1 : v == 2 ? 2 : 4);
  h.mode = p[3] >> 6;
  h.channels = h.mode == 3 ? 1 : 2;
  h.mode_ext = h.mode == 1 ? (p[3] >> 4) & 3 : 0;
  h.crc = !(p[1] & 1);
  h.bitrate = 1000 * (v == 3 ? br1[b] : br2[b]);
  h.frame_samples = v == 3 ? 1152 : 576;
  h.frame_bytes = (v == 3 ? 144 : 72) * h.bitrate / h.rate + ((p[2] >> 1) & 1);
  unsigned side = v == 3 ? (h.channels == 1 ? 17 : 32) : (h.channels == 1 ? 9 : 17);
  if (h.frame_bytes < 4 + 2 * h.crc + side || h.frame_bytes > 2048)return -1;
  *out = h;
  return 0;
}
static inline unsigned cats_mpeg_audio__mp3_tree_book(unsigned b)
{
  return b < 16 ? b : b < 24 ? 16 : 24;
}
static inline void cats_mpeg_audio_mp3_decoder_init(cats_mpeg_audio_mp3_decoder *s)
{
  if (!s)return;
  memset(s, 0, sizeof *s);
  cats_mpeg_audio_l12_decoder_init(&s->synth);
  for (unsigned i = 0; i < 256; i++) s->pow43[i] = pow((double)i, 4.0 / 3);
  const double pi = 3.14159265358979323846;
  static const double ci[8] = {-0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037};
  for (unsigned i = 0; i < 8; i++) {
    s->cs[i] = 1 / sqrt(1 + ci[i] * ci[i]);
    s->ca[i] = ci[i] * s->cs[i];
  }
  for (unsigned bt = 0; bt < 4; bt++)for (unsigned i = 0; i < 36; i++) {
      double w = sin(pi * (i + 0.5) / 36);
      if (bt == 1) {
        if (i >= 18 && i < 24)w = 1;
        else if (i >= 24 && i < 30)w = sin(pi * (i - 18 + 0.5) / 12);
        else if (i >= 30)w = 0;
      } else if (bt == 3) {
        if (i < 6)w = 0;
        else if (i < 12)w = sin(pi * (i - 6 + 0.5) / 12);
        else if (i < 18)w = 1;
      }
      for (unsigned k = 0; k < 18; k++)s->long_imdct[bt][i][k] = w * cos(pi / 18 * (i + 0.5 + 9) * (k + 0.5));
    }
  for (unsigned i = 0; i < 12; i++)for (unsigned k = 0; k < 6; k++)s->short_imdct[i][k] = sin(pi * (i + 0.5) / 12) * cos(pi / 6 * (i + 0.5 + 3) * (k + 0.5));
  for (unsigned b = 1; b <= 24; b++) {
    if (b != cats_mpeg_audio__mp3_tree_book(b))continue;
    cats_mpeg_audio__hbook3 t = cats_mpeg_audio__hbook(b);
    if (!t.dim)continue;
    unsigned next = 2;
    for (unsigned i = 0; i < t.dim * t.dim; i++) {
      unsigned len = t.len[i] - (i / t.dim != 0) - (i % t.dim != 0), node = 1;
      for (unsigned j = len; j; j--) {
        unsigned bit = (t.code[i] >> (j - 1)) & 1;
        int16_t *p = &s->tree[b][node][bit];
        if (j == 1) * p = (int16_t)(-(int)i - 1);
        else {
          if (!*p) * p = (int16_t)next++;
          node = (unsigned) * p;
        }
      }
    }
  }
}
static inline int cats_mpeg_audio__mp3_pair_get(const cats_mpeg_audio_mp3_decoder *s, cats_mpeg_audio__br *r, unsigned b, int *x, int *y)
{
  *x = *y = 0;
  if (!b)return 0;
  cats_mpeg_audio__hbook3 t = cats_mpeg_audio__hbook(b);
  if (!t.dim)return -1;
  unsigned base = cats_mpeg_audio__mp3_tree_book(b), node = 1;
  int sym = 0;
  for (unsigned n = 0; n < 19; n++) {
    unsigned bit = cats_mpeg_audio__get(r, 1);
    if (r->bad)return -1;
    sym = s->tree[base][node][bit];
    if (sym < 0)break;
    if (sym == 0)return -1;
    node = (unsigned)sym;
  }
  if (sym >= 0)return -1;
  unsigned i = (unsigned)(-sym - 1), a = i / t.dim, c = i % t.dim;
  if (t.lin && a == 15)a += cats_mpeg_audio__get(r, t.lin);
  *x = a ? (cats_mpeg_audio__get(r, 1) ? -(int)a : (int)a) : 0;
  if (t.lin && c == 15)c += cats_mpeg_audio__get(r, t.lin);
  *y = c ? (cats_mpeg_audio__get(r, 1) ? -(int)c : (int)c) : 0;
  return r->bad ? -1 : 0;
}
static inline int cats_mpeg_audio__mp3_quad_get(cats_mpeg_audio__br *r, unsigned table, int *q)
{
  unsigned pat = 0;
  if (table)pat = 15 - cats_mpeg_audio__get(r, 4);
  else {
    unsigned code = 0, found = 0;
    for (unsigned len = 1; len <= 6 && !found; len++) {
      code = 2 * code + cats_mpeg_audio__get(r, 1);
      for (unsigned i = 0; i < 16; i++)if (cats_mpeg_audio__qa_len[i] == len && cats_mpeg_audio__qa_code[i] == code) {
          pat = i;
          found = 1;
          break;
        }
    }
    if (!found)return -1;
  }
  for (unsigned i = 0; i < 4; i++)q[i] = (pat & (8 >> i)) ? (cats_mpeg_audio__get(r, 1) ? -1 : 1) : 0;
  return r->bad ? -1 : 0;
}
typedef struct {
  unsigned bits, big, gain, compress, block, mixed, book[3], bound[2], sub[3], pre, scale, quad, scfsi, long_end, short_start, sf[40];
  uint8_t no_intensity[40]; /* LSF all-ones codes still scale nonzero right samples. */
  double x[576];
} cats_mpeg_audio__mp3_side;
static inline int cats_mpeg_audio__mp3_side_read(cats_mpeg_audio__br *r, cats_mpeg_audio__mp3_side *g, const cats_mpeg_audio_mp3_info *h)
{
  unsigned ri = h->rate_index;
  g->bits = cats_mpeg_audio__get(r, 12);
  g->big = cats_mpeg_audio__get(r, 9);
  g->gain = cats_mpeg_audio__get(r, 8);
  g->compress = cats_mpeg_audio__get(r, h->version == 3 ? 4 : 9);
  if (g->big > 288)return -1;
  if (cats_mpeg_audio__get(r, 1)) {
    g->block = cats_mpeg_audio__get(r, 2);
    g->mixed = cats_mpeg_audio__get(r, 1);
    if (!g->block || (g->mixed && g->block != 2))return -1;
    for (unsigned k = 0; k < 2; k++)g->book[k] = cats_mpeg_audio__get(r, 5);
    for (unsigned k = 0; k < 3; k++)g->sub[k] = cats_mpeg_audio__get(r, 3);
    g->bound[0] = g->block == 2 ? (ri == 8 ? 72 : 36) : (ri < 3 ? 36 : ri == 8 ? 108 : 54);
    g->bound[1] = 576;
  } else {
    for (unsigned k = 0; k < 3; k++)g->book[k] = cats_mpeg_audio__get(r, 5);
    unsigned a = cats_mpeg_audio__get(r, 4) +1, b = a + cats_mpeg_audio__get(r, 3) +1;
    if (b > 22)b = 22;
    for (unsigned k = 0; k < b; k++) {
      unsigned n = cats_mpeg_audio__sfb3[ri][k];
      g->bound[1] += n;
      if (k < a)g->bound[0] += n;
    }
  }
  for (unsigned k = 0; k < 3; k++)if (g->book[k] == 4 || g->book[k] == 14)return -1;
  g->long_end = g->block == 2 ? (g->mixed ? (ri < 3 ? 8 : 6) : 0) : 22;
  g->short_start = g->block == 2 ? (g->mixed ? 3 : 0) : 13;
  if (h->version == 3)g->pre = cats_mpeg_audio__get(r, 1);
  g->scale = cats_mpeg_audio__get(r, 1);
  g->quad = cats_mpeg_audio__get(r, 1);
  return r->bad ? -1 : 0;
}
static inline int cats_mpeg_audio__mp3_scalefactors(cats_mpeg_audio__br *r, cats_mpeg_audio__mp3_side *g, const cats_mpeg_audio__mp3_side *prev, const cats_mpeg_audio_mp3_info *h, unsigned ch)
{
  static const uint8_t slen[2][16] = {{0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4}, {0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3}};
  static const uint8_t nsf[6][3][4] = {{{6, 5, 5, 5}, {9, 9, 9, 9}, {6, 9, 9, 9}}, {{6, 5, 7, 3}, {9, 9, 12, 6}, {6, 9, 12, 6}}, {{11, 10, 0, 0}, {18, 18, 0, 0}, {15, 18, 0, 0}}, {{7, 7, 7, 0}, {12, 12, 12, 0}, {6, 15, 12, 0}}, {{6, 6, 6, 3}, {12, 9, 9, 6}, {6, 12, 9, 6}}, {{8, 8, 5, 0}, {15, 12, 9, 0}, {6, 18, 9, 0}}};
  unsigned pos = 0, c = g->compress;
  if (h->version == 3) {
    unsigned a = slen[0][c], b = slen[1][c];
    if (g->block == 2) {
      unsigned n = g->mixed ? 17 : 18;
      for (unsigned i = 0; i < n; i++)g->sf[pos++] = cats_mpeg_audio__get(r, a);
      for (unsigned i = 0; i < 18; i++)g->sf[pos++] = cats_mpeg_audio__get(r, b);
    } else {
      for (unsigned k = 0; k < 4; k++)for (unsigned i = 0; i < (k ? 5u : 6u); i++, pos++) {
          if (prev && (g->scfsi & (8 >> k)))g->sf[pos] = prev->sf[pos];
          else g->sf[pos] = cats_mpeg_audio__get(r, k < 2 ? a : b);
        }
    }
  } else {
    unsigned sl[4] = {0, 0, 0, 0}, t;
    if ((h->mode_ext & 1) && ch == 1) {
      c >>= 1;
      if (c < 180) {
        sl[0] = c / 36;
        sl[1] = c / 6 % 6;
        sl[2] = c % 6;
        t = 3;
      } else if (c < 244) {
        c -= 180;
        sl[0] = c / 16;
        sl[1] = c / 4 % 4;
        sl[2] = c % 4;
        t = 4;
      } else {
        c -= 244;
        sl[0] = c / 3;
        sl[1] = c % 3;
        t = 5;
      }
    } else if (c < 400) {
      sl[0] = c / 80;
      sl[1] = c / 16 % 5;
      sl[2] = c / 4 % 4;
      sl[3] = c % 4;
      t = 0;
    } else if (c < 500) {
      c -= 400;
      sl[0] = c / 20;
      sl[1] = c / 4 % 5;
      sl[2] = c % 4;
      t = 1;
    } else {
      c -= 500;
      sl[0] = c / 3;
      sl[1] = c % 3;
      g->pre = 1;
      t = 2;
    }
    unsigned type = g->block == 2 ? (g->mixed ? 2 : 1) : 0;
    for (unsigned k = 0; k < 4; k++)for (unsigned i = 0; i < nsf[t][type][k]; i++) {
      unsigned v = cats_mpeg_audio__get(r, sl[k]);
      g->sf[pos] = v;
      g->no_intensity[pos++] = t >= 3 && sl[k] && v == (1u << sl[k]) - 1;
    }
  }
  return r->bad ? -1 : 0;
}
static inline double cats_mpeg_audio__requant(const cats_mpeg_audio_mp3_decoder *s, unsigned magnitude)
{
  return magnitude < 256 ? s->pow43[magnitude] : pow((double)magnitude, 4.0 / 3);
}
static inline int cats_mpeg_audio__mp3_spectrum(const cats_mpeg_audio_mp3_decoder *s, cats_mpeg_audio__br *r, cats_mpeg_audio__mp3_side *g, const cats_mpeg_audio__mp3_side *prev, const cats_mpeg_audio_mp3_info *h, unsigned ch)
{
  if (g->bits > r->limit - r->bit)return -1;
  size_t lim = r->limit, end = r->bit + g->bits;
  r->limit = end;
  if (cats_mpeg_audio__mp3_scalefactors(r, g, prev, h, ch))return -1;
  int q[576] = {0};
  unsigned i = 0;
  for (; i < g->big * 2; i += 2)if (cats_mpeg_audio__mp3_pair_get(s, r, g->book[cats_mpeg_audio__region(i, g->bound)], q + i, q + i + 1))return -1;
  for (; i + 4 <= 576 && r->bit < end; i += 4) {
    int z[4];
    if (cats_mpeg_audio__mp3_quad_get(r, g->quad, z))break;
    memcpy(q + i, z, sizeof z);
  }
  r->bad = 0;
  r->bit = end;
  r->limit = lim;
  static const unsigned pre[22] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0};
  unsigned ri = h->rate_index, pos = 0, sc = 0;
  int gain = (int)g->gain - 210;
  double step = g->scale ? 1 : 0.5;
  for (unsigned b = 0; b < g->long_end; b++) {
    double f = exp2(gain / 4.0 - step * (g->sf[sc++] + (g->pre ? pre[b] : 0)));
    for (unsigned k = 0; k < cats_mpeg_audio__sfb3[ri][b]; k++, pos++) {
      int a = q[pos];
      g->x[pos] = (a < 0 ? -1 : 1) * cats_mpeg_audio__requant(s, cats_mpeg_audio__abs(a)) * f;
    }
  }
  for (unsigned b = g->short_start; b < 13; b++)for (unsigned w = 0; w < 3; w++) {
      double f = exp2(gain / 4.0 - 2.0 * g->sub[w] - step * g->sf[sc++]);
      for (unsigned k = 0; k < cats_mpeg_audio__sfbshort3[ri][b]; k++, pos++) {
        int a = q[pos];
        g->x[pos] = (a < 0 ? -1 : 1) * cats_mpeg_audio__requant(s, cats_mpeg_audio__abs(a)) * f;
      }
    }
  return pos == 576 ? 0 : -1;
}
static inline void cats_mpeg_audio__mp3_stereo_band(double *l, double *r, unsigned n, unsigned sf, unsigned *nonzero, const cats_mpeg_audio_mp3_info *h, unsigned compress)
{
  if (!*nonzero)for (unsigned i = 0; i < n; i++)if (r[i] != 0) {
        *nonzero = 1;
        break;
      }
  unsigned is = (h->mode_ext & 1) && !*nonzero && sf < (h->version == 3 ? 7u : 16u);
  if (is) {
    double a, b;
    if (h->version == 3) {
      if (sf == 6) {
        a = 1;
        b = 0;
      } else {
        double t = tan(sf * 3.14159265358979323846 / 12);
        a = t / (1 + t);
        b = 1 / (1 + t);
      }
    } else {
      double f = exp2(-(double)((compress & 1) +1) * ((sf + 1) / 2) / 4);
      a = sf & 1 ? f : 1;
      b = sf & 1 ? 1 : f;
    }
    for (unsigned i = 0; i < n; i++) {
      double x = l[i];
      l[i] = x * a;
      r[i] = x * b;
    }
  } else if (h->mode_ext & 2)for (unsigned i = 0; i < n; i++) {
      double a = l[i], b = r[i];
      l[i] = (a + b) * 0.7071067811865475244;
      r[i] = (a - b) * 0.7071067811865475244;
    }
}
/* An uncoded top band inherits the previous intensity position only if
 * that band contains no right-channel data. Short windows are independent. */
static inline unsigned cats_mpeg_audio__mp3_position(const cats_mpeg_audio__mp3_side *r, unsigned index,
    unsigned end, unsigned previous_width, unsigned version)
{
  for (unsigned i = 0; i < previous_width; i++)
    if (r->x[end - 1 - i] != 0) return version == 3 ? 3 : 0;
  return r->no_intensity[index] ? 16 : r->sf[index];
}
static inline int cats_mpeg_audio__mp3_stereo(cats_mpeg_audio__mp3_side *l, cats_mpeg_audio__mp3_side *r, const cats_mpeg_audio_mp3_info *h)
{
  if (!(h->mode_ext & 1)) {
    if (h->mode_ext & 2)for (unsigned i = 0; i < 576; i++) {
        double a = l->x[i], b = r->x[i];
        l->x[i] = (a + b) * 0.7071067811865475244;
        r->x[i] = (a - b) * 0.7071067811865475244;
      }
    return 0;
  }
  if (l->long_end != r->long_end || l->short_start != r->short_start)return -1;
  unsigned pos = 576, ri = h->rate_index, found[3] = {0, 0, 0};
  for (int b = 12; b >= (int)r->short_start; b--)for (int w = 2; w >= 0; w--) {
      unsigned n = cats_mpeg_audio__sfbshort3[ri][b];
      unsigned index = r->long_end + 3 * ((b == 12 ? 11 : b) - r->short_start) + w;
      pos -= n;
      unsigned prev = b == 12 ? cats_mpeg_audio__sfbshort3[ri][11] : 0;
      unsigned sf = cats_mpeg_audio__mp3_position(r, index, pos - w * n - (2 - w) * prev, prev, h->version);
      cats_mpeg_audio__mp3_stereo_band(l->x + pos, r->x + pos, n, sf, found + w, h, r->compress);
    }
  unsigned nz = found[0] | found[1] | found[2];
  for (int b = (int)r->long_end - 1; b >= 0; b--) {
    unsigned n = cats_mpeg_audio__sfb3[ri][b];
    pos -= n;
    unsigned sf = cats_mpeg_audio__mp3_position(r, b == 21 ? 20 : b, pos,
        b == 21 ? cats_mpeg_audio__sfb3[ri][20] : 0, h->version);
    cats_mpeg_audio__mp3_stereo_band(l->x + pos, r->x + pos, n, sf, &nz, h, r->compress);
  }
  return pos ? -1 : 0;
}
static inline void cats_mpeg_audio__mp3_hybrid(cats_mpeg_audio_mp3_decoder *s, cats_mpeg_audio__mp3_side *g, unsigned ri, unsigned ch, double sb[18][32])
{
  unsigned split = g->mixed ? (ri == 8 ? 4 : 2) : 0;
  if (g->block == 2) {
    double temp[576];
    unsigned pos = split * 18;
    for (unsigned b = g->short_start; b < 13; b++) {
      unsigned n = cats_mpeg_audio__sfbshort3[ri][b];
      for (unsigned w = 0; w < 3; w++)for (unsigned j = 0; j < n; j++)temp[pos + 3 * j + w] = g->x[pos + w * n + j];
      pos += 3 * n;
    }
    memcpy(g->x + split * 18, temp + split * 18, (576 - split * 18)*sizeof(double));
  }
  unsigned alias = g->block == 2 ? (split ? split : 1) : 32;
  for (unsigned k = 1; k < alias; k++)for (unsigned j = 0; j < 8; j++) {
      unsigned lo = k * 18 - 1 - j, hi = k * 18 + j;
      double a = g->x[lo], b = g->x[hi];
      g->x[lo] = a * s->cs[j] - b * s->ca[j];
      g->x[hi] = b * s->cs[j] + a * s->ca[j];
    }
  for (unsigned k = 0; k < 32; k++) {
    double z[36] = {0};
    const double *x = g->x + k * 18;
    unsigned bt = k < split ? 0 : g->block;
    if (bt == 2) {
      for (unsigned w = 0; w < 3; w++)for (unsigned i = 0; i < 12; i++) {
          double v = 0;
          for (unsigned f = 0; f < 6; f++)v += x[3 * f + w] * s->short_imdct[i][f];
          z[6 + 6 * w + i] += v;
        }
    } else for (unsigned i = 0; i < 36; i++)for (unsigned f = 0; f < 18; f++)z[i] += x[f] * s->long_imdct[bt][i][f];
    for (unsigned i = 0; i < 18; i++) {
      double y = z[i] + s->overlap[ch][k][i];
      sb[i][k] = (k & i & 1) ? -y : y;
      s->overlap[ch][k][i] = z[i + 18];
    }
  }
}
/* Decode exactly one complete frame; transactional on invalid syntax. Reservoir
 * is built from the physical main-data bytes of previous frames. */
static inline int cats_mpeg_audio_mp3_decode_frame(cats_mpeg_audio_mp3_decoder *s, const uint8_t *p, size_t n, double *pcm, size_t cap, size_t *written, cats_mpeg_audio_mp3_info *info)
{
  cats_mpeg_audio_mp3_info h;
  if (!s || !pcm || !written || cats_mpeg_audio_mp3_header(p, n, &h) || n != h.frame_bytes || cap < (size_t)h.channels * h.frame_samples || (s->rate && (s->rate != h.rate || s->channels != h.channels)))return -1;
  unsigned ch = h.channels, ngr = h.version == 3 ? 2 : 1, side = h.version == 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17), off = 4 + 2 * h.crc;
  if (h.crc) {
    unsigned crc = cats_mpeg_audio__crc16(p, 16, 16, 65535);
    crc = cats_mpeg_audio__crc16(p, off * 8, side * 8, crc);
    if (crc != ((unsigned)p[4] << 8 | p[5]))return -1;
  }
  cats_mpeg_audio__br r = {p, (size_t)off * 8, (size_t)(off + side) * 8, 0};
  unsigned back = cats_mpeg_audio__get(&r, h.version == 3 ? 9 : 8);
  cats_mpeg_audio__get(&r, h.version == 3 ? (ch == 1 ? 5 : 3) : ch);
  if (back > s->reservoir_bytes)return -1;
  unsigned scfsi[2] = {0, 0};
  if (h.version == 3)for (unsigned k = 0; k < ch; k++)scfsi[k] = cats_mpeg_audio__get(&r, 4);
  cats_mpeg_audio__mp3_side g[2][2];
  memset(g, 0, sizeof g);
  for (unsigned gr = 0; gr < ngr; gr++)for (unsigned k = 0; k < ch; k++) {
      g[gr][k].scfsi = gr ? scfsi[k] : 0;
      if (cats_mpeg_audio__mp3_side_read(&r, &g[gr][k], &h))return -1;
    }
  if (r.bad || r.bit != r.limit)return -1;
  unsigned payload = off + side;
  size_t len = n - payload;
  uint8_t main_data[511 + 2048];
  memcpy(main_data, s->reservoir + s->reservoir_bytes - back, back);
  memcpy(main_data + back, p + payload, len);
  cats_mpeg_audio__br bits = {main_data, 0, (back + len) * 8, 0};
  for (unsigned gr = 0; gr < ngr; gr++) {
    for (unsigned k = 0; k < ch; k++)if (cats_mpeg_audio__mp3_spectrum(s, &bits, &g[gr][k], gr ? &g[0][k] : NULL, &h, k))return -1;
    if (ch == 2 && cats_mpeg_audio__mp3_stereo(&g[gr][0], &g[gr][1], &h))return -1;
  }
  for (unsigned gr = 0; gr < ngr; gr++)for (unsigned k = 0; k < ch; k++) {
      double sb[18][32];
      cats_mpeg_audio__mp3_hybrid(s, &g[gr][k], h.rate_index, k, sb);
      for (unsigned j = 0; j < 18; j++)cats_mpeg_audio__synth(&s->synth, k, sb[j], pcm + ((size_t)gr * 576 + j * 32) * ch + k, ch);
    }
  if (len >= 511) {
    memcpy(s->reservoir, p + n - 511, 511);
    s->reservoir_bytes = 511;
  } else {
    size_t keep = s->reservoir_bytes;
    if (keep > 511 - len)keep = 511 - len;
    memmove(s->reservoir, s->reservoir + s->reservoir_bytes - keep, keep);
    memcpy(s->reservoir + keep, p + payload, len);
    s->reservoir_bytes = keep + len;
  }
  s->rate = h.rate;
  s->channels = ch;
  *written = (size_t)h.frame_samples * ch;
  if (info) * info = h;
  return 0;
}
/* Raw frame stream with bounded allocation, ID3v2/v1 skipping. No automatic
 * encoder-delay/Xing/LAME trimming, free-format, or concealment. */
static inline int cats_mpeg_audio_mp3_decode(const uint8_t *data, size_t bytes, size_t max_values, double **out, size_t *values, cats_mpeg_audio_mp3_info *info)
{
  if (!data || !out || !values || bytes < 4)return -1;
  size_t at = 0, end = bytes, n = 0;
  cats_mpeg_audio_mp3_info first, h;
  memset(&first, 0, sizeof first);
  if (bytes >= 10 && !memcmp(data, "ID3", 3)) {
    if (data[3] < 2 || data[3] > 4 || ((data[6] | data[7] | data[8] | data[9]) & 128))return -1;
    size_t sz = ((size_t)data[6] << 21) | ((size_t)data[7] << 14) | ((size_t)data[8] << 7) | data[9];
    at = 10 + sz + ((data[3] == 4 && (data[5] & 16)) ? 10 : 0);
    if (at > end)return -1;
  }
  if (end - at >= 128 && !memcmp(data + end - 128, "TAG", 3))end -= 128;
  size_t start = at;
  while (at < end) {
    if (cats_mpeg_audio_mp3_header(data + at, end - at, &h) || h.frame_bytes > end - at)return -1;
    if (!n)first = h;
    else if (first.rate != h.rate || first.channels != h.channels)return -1;
    size_t v = (size_t)h.frame_samples * h.channels;
    if (v > max_values - n || v > SIZE_MAX / sizeof(double) - n)return -2;
    n += v;
    at += h.frame_bytes;
  }
  if (!n)return -1;
  double *pcm = (double*)malloc(n * sizeof(double));
  cats_mpeg_audio_mp3_decoder *s = (cats_mpeg_audio_mp3_decoder*)malloc(sizeof *s);
  if (!pcm || !s) {
    free(pcm);
    free(s);
    return -2;
  }
  cats_mpeg_audio_mp3_decoder_init(s);
  size_t pos = 0;
  for (at = start; at < end;) {
    size_t w;
    if (cats_mpeg_audio_mp3_header(data + at, end - at, &h) || cats_mpeg_audio_mp3_decode_frame(s, data + at, h.frame_bytes, pcm + pos, n - pos, &w, NULL)) {
      free(s);
      free(pcm);
      return -1;
    }
    pos += w;
    at += h.frame_bytes;
  }
  free(s);
  *out = pcm;
  *values = n;
  if (info) * info = first;
  return 0;
}

/* Xing/Info metadata uses big-endian words. The 12-bit LAME-layout delay
 * is relative to the encoder; the conventional synthesis delay is 529. */
static inline uint32_t cats_mpeg_audio__mp3_be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline void cats_mpeg_audio__mp3_putbe32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}
typedef struct {
  size_t tag_bytes, frames, encoder_delay, encoder_padding, trim_start, trim_end;
  int valid_delay;
} cats_mpeg_audio_mp3_gapless_info;
static inline int cats_mpeg_audio__mp3_tag_bounds(const uint8_t *data, size_t bytes, size_t *start, size_t *end)
{
  *start = 0;
  *end = bytes;
  if (!data || bytes < 4)return -1;
  if (bytes >= 10 && !memcmp(data, "ID3", 3)) {
    if (data[3] < 2 || data[3] > 4 || ((data[6] | data[7] | data[8] | data[9]) & 128))return -1;
    size_t sz = ((size_t)data[6] << 21) | ((size_t)data[7] << 14) | ((size_t)data[8] << 7) | data[9];
    *start = 10 + sz + ((data[3] == 4 && (data[5] & 16)) ? 10 : 0);
    if (*start > *end)return -1;
  }
  if (*end - *start >= 128 && !memcmp(data + *end - 128, "TAG", 3)) * end -= 128;
  return *start < *end ? 0 : -1;
}
/* Inspect the first Xing/Info frame and common LAME-layout extension.
 * Return 0 with tag_bytes=0 if absent; reject truncated fields. */
static inline int cats_mpeg_audio_mp3_gapless_metadata(const uint8_t *data, size_t bytes, cats_mpeg_audio_mp3_gapless_info *out)
{
  size_t start, end;
  if (!out || cats_mpeg_audio__mp3_tag_bounds(data, bytes, &start, &end))return -1;
  cats_mpeg_audio_mp3_info h;
  if (cats_mpeg_audio_mp3_header(data + start, end - start, &h) || h.frame_bytes > end - start)return -1;
  cats_mpeg_audio_mp3_gapless_info g;
  memset(&g, 0, sizeof g);
  const uint8_t *p = data + start;
  size_t off = 4 + 2 * h.crc + (h.version == 3 ? (h.channels == 1 ? 17 : 32) : (h.channels == 1 ? 9 : 17));
  if (off + 4 > h.frame_bytes || (memcmp(p + off, "Xing", 4) && memcmp(p + off, "Info", 4))) {
    *out = g;
    return 0;
  }
  if (off + 8 > h.frame_bytes)return -1;
  g.tag_bytes = h.frame_bytes;
  uint32_t flags = cats_mpeg_audio__mp3_be32(p + off + 4);
  off += 8;
  if (flags & ~15u)return -1;
  if (flags & 1) {
    if (off + 4 > h.frame_bytes)return -1;
    g.frames = cats_mpeg_audio__mp3_be32(p + off);
    off += 4;
  }
  if (flags & 2) {
    if (off + 4 > h.frame_bytes)return -1;
    off += 4;
  }
  if (flags & 4) {
    if (off + 100 > h.frame_bytes)return -1;
    off += 100;
  }
  if (flags & 8) {
    if (off + 4 > h.frame_bytes)return -1;
    off += 4;
  }
  if (off + 24 <= h.frame_bytes && (!memcmp(p + off, "LAME", 4) || !memcmp(p + off, "Lavf", 4) || !memcmp(p + off, "Lavc", 4) || !memcmp(p + off, "CATS", 4))) {
    unsigned v = ((unsigned)p[off + 21] << 16) | ((unsigned)p[off + 22] << 8) | p[off + 23];
    g.encoder_delay = v >> 12;
    g.encoder_padding = v & 4095;
    if (g.encoder_padding >= 529) {
      g.trim_start = g.encoder_delay + 529;
      g.trim_end = g.encoder_padding - 529;
      g.valid_delay = 1;
    }
  }
  *out = g;
  return 0;
}
/* Decode with Xing/Info frame exclusion and validated gapless trim. If no
 * known delay extension is present, only the metadata frame is excluded. */
static inline int cats_mpeg_audio_mp3_decode_gapless(const uint8_t *data, size_t bytes, size_t max_values, double **out, size_t *values, cats_mpeg_audio_mp3_info *info, cats_mpeg_audio_mp3_gapless_info *metadata)
{
  if (!out || !values)return -1;
  size_t start, end;
  cats_mpeg_audio_mp3_gapless_info g;
  if (cats_mpeg_audio__mp3_tag_bounds(data, bytes, &start, &end) || cats_mpeg_audio_mp3_gapless_metadata(data, bytes, &g) || g.tag_bytes >= end - start)return -1;
  double *pcm = NULL;
  size_t n = 0;
  cats_mpeg_audio_mp3_info h;
  int rc = cats_mpeg_audio_mp3_decode(data + start + g.tag_bytes, end - start - g.tag_bytes, max_values, &pcm, &n, &h);
  if (rc)return rc;
  size_t per = n / h.channels;
  if (g.frames && g.frames != per / h.frame_samples) {
    free(pcm);
    return -1;
  }
  if (g.valid_delay) {
    if (g.trim_start > per || g.trim_end > per - g.trim_start) {
      free(pcm);
      return -1;
    }
    n = (per - g.trim_start - g.trim_end) * h.channels;
    memmove(pcm, pcm + g.trim_start * h.channels, n * sizeof(double));
  }
  *out = pcm;
  *values = n;
  if (info) * info = h;
  if (metadata) * metadata = g;
  return 0;
}
/* Incremental Layer III decoding over a caller-owned buffer, for players that
 * cannot hold the whole decoded stream (cats_mpeg_audio_mp3_decode* returns
 * every sample at once). ID3 tags and the Xing/Info frame are skipped and the
 * LAME/CATS encoder delay and padding are trimmed as in
 * cats_mpeg_audio_mp3_decode_gapless. The stream does not copy `data`: the
 * buffer must stay valid until cats_mpeg_audio_mp3_stream_close. A frame that
 * fails to decode becomes silence so the timeline stays exact.
 *
 *	cats_mpeg_audio_mp3_stream *s = cats_mpeg_audio_mp3_stream_open(data, size);
 *	int16_t buf[4096 * 2];   // interleaved, s->channels per frame
 *	size_t n;
 *	while ((n = cats_mpeg_audio_mp3_stream_read_s16(s, 4096, buf)) > 0) { ... }
 *	cats_mpeg_audio_mp3_stream_seek(s, frame);   // restarts, then discards `frame` frames
 *	cats_mpeg_audio_mp3_stream_close(s);
 *
 * rate, channels and total_frames (after trimming) are valid after open;
 * position counts frames read so far and at_end is set once the stream has
 * been read to its end. */
typedef struct cats_mpeg_audio_mp3_stream {
  unsigned rate, channels;
  uint64_t total_frames, position;
  int at_end;
  const uint8_t *data;
  size_t first, end, pos;
  uint64_t skip, drop;
  int16_t frame[2 * 1152];
  size_t frame_count, frame_offset;
  cats_mpeg_audio_mp3_decoder decoder;
} cats_mpeg_audio_mp3_stream;
static inline int16_t cats_mpeg_audio__mp3_stream_s16(double v)
{
  v = floor(v * 32768.0 + 0.5);
  return v >= 32767.0 ? 32767 : v <= -32768.0 ? -32768 : (int16_t)v;
}
static inline void cats_mpeg_audio_mp3_stream_rewind(cats_mpeg_audio_mp3_stream *s)
{
  cats_mpeg_audio_mp3_decoder_init(&s->decoder);
  s->pos = s->first;
  s->frame_count = s->frame_offset = 0;
  s->position = 0;
  s->at_end = 0;
  s->drop = s->skip;
}
static inline void cats_mpeg_audio_mp3_stream_close(cats_mpeg_audio_mp3_stream *s)
{
  free(s);
}
/* Returns NULL when `data` holds no decodable Layer III stream. */
static inline cats_mpeg_audio_mp3_stream *cats_mpeg_audio_mp3_stream_open(const uint8_t *data, size_t bytes)
{
  size_t start, end;
  cats_mpeg_audio_mp3_gapless_info g;
  cats_mpeg_audio_mp3_info h;
  if (!data || cats_mpeg_audio__mp3_tag_bounds(data, bytes, &start, &end) || cats_mpeg_audio_mp3_gapless_metadata(data, bytes, &g) || g.tag_bytes >= end - start)return NULL;
  size_t first = start + g.tag_bytes;
  while (first < end && (cats_mpeg_audio_mp3_header(data + first, end - first, &h) || h.frame_bytes > end - first))first++;
  if (first >= end)return NULL;
  cats_mpeg_audio_mp3_stream *s = (cats_mpeg_audio_mp3_stream *)calloc(1, sizeof *s);
  if (!s)return NULL;
  s->data = data;
  s->first = first;
  s->end = end;
  s->rate = h.rate;
  s->channels = h.channels;
  uint64_t frames = 0;
  for (size_t at = first; at < end;) {
    cats_mpeg_audio_mp3_info a;
    if (cats_mpeg_audio_mp3_header(data + at, end - at, &a) || a.frame_bytes > end - at || a.rate != h.rate || a.channels != h.channels) {
      at++;
      continue;
    }
    frames++;
    at += a.frame_bytes;
  }
  s->total_frames = frames * h.frame_samples;
  if (g.valid_delay && g.trim_start + g.trim_end <= s->total_frames) {
    s->skip = g.trim_start;
    s->total_frames -= g.trim_start + g.trim_end;
  }
  cats_mpeg_audio_mp3_stream_rewind(s);
  return s;
}
/* Decode the next frame into s->frame; 0 at the end of the data. */
static inline int cats_mpeg_audio__mp3_stream_next(cats_mpeg_audio_mp3_stream *s)
{
  while (s->pos < s->end) {
    cats_mpeg_audio_mp3_info h;
    if (cats_mpeg_audio_mp3_header(s->data + s->pos, s->end - s->pos, &h) || h.frame_bytes > s->end - s->pos || h.rate != s->rate || h.channels != s->channels) {
      s->pos++;
      continue;
    }
    double pcm[2 * 1152];
    size_t at = s->pos, written = 0;
    s->pos += h.frame_bytes;
    if (cats_mpeg_audio_mp3_decode_frame(&s->decoder, s->data + at, h.frame_bytes, pcm, sizeof pcm / sizeof *pcm, &written, NULL)) {
      memset(s->frame, 0, sizeof s->frame);
    } else {
      for (size_t i = 0; i < written; i++)s->frame[i] = cats_mpeg_audio__mp3_stream_s16(pcm[i]);
    }
    s->frame_count = h.frame_samples;
    s->frame_offset = 0;
    return 1;
  }
  return 0;
}
/* Read up to `frames` interleaved S16 frames; `out` may be NULL to discard.
 * Returns the number of frames produced (0 at the end). */
static inline size_t cats_mpeg_audio_mp3_stream_read_s16(cats_mpeg_audio_mp3_stream *s, size_t frames, int16_t *out)
{
  size_t done = 0;
  while (done < frames && s->position < s->total_frames) {
    if (s->frame_offset == s->frame_count && !cats_mpeg_audio__mp3_stream_next(s))break;
    size_t take = s->frame_count - s->frame_offset;
    if (s->drop) {
      size_t d = take < s->drop ? take : (size_t)s->drop;
      s->frame_offset += d;
      s->drop -= d;
      continue;
    }
    if (take > frames - done)take = frames - done;
    if (take > s->total_frames - s->position)take = (size_t)(s->total_frames - s->position);
    if (out)memcpy(out + done * s->channels, s->frame + s->frame_offset * s->channels, take * s->channels * sizeof *out);
    s->frame_offset += take;
    s->position += take;
    done += take;
  }
  if (s->position >= s->total_frames || done < frames)s->at_end = 1;
  return done;
}
/* Restart and discard `frame` frames (decoding from the start; no seek table). */
static inline int cats_mpeg_audio_mp3_stream_seek(cats_mpeg_audio_mp3_stream *s, uint64_t frame)
{
  cats_mpeg_audio_mp3_stream_rewind(s);
  while (frame) {
    size_t n = frame > 4096 ? 4096 : (size_t)frame;
    size_t got = cats_mpeg_audio_mp3_stream_read_s16(s, n, NULL);
    if (!got)return -1;
    frame -= got;
  }
  return 0;
}
/* Optional metadata frame for the CATS CBR encoders. This uses the public
 * Xing/Info field layout and a CATS identifier, not a false LAME identity.
 * Other players may skip the frame but not interpret the CATS trim fields. */
static inline int cats_mpeg_audio_mp3_wrap_gapless(const uint8_t *data, size_t bytes, const cats_mpeg_audio_stats *stats, uint8_t **out, size_t *out_bytes)
{
  if (!data || !stats || !out || !out_bytes || bytes < 4 || stats->priming_samples < 529||stats->priming_samples-529>4095||stats->end_padding>4095-529||stats->frames > UINT32_MAX)return -1;
  cats_mpeg_audio_mp3_info h, a;
  if (cats_mpeg_audio_mp3_header(data, bytes, &h))return -1;
  size_t pos = 0, frames = 0;
  while (pos < bytes) {
    if (cats_mpeg_audio_mp3_header(data + pos, bytes - pos, &a) || a.frame_bytes > bytes - pos || a.rate != h.rate || a.channels != h.channels || a.bitrate != h.bitrate)return -1;
    pos += a.frame_bytes;
    frames++;
  }
  if (frames != stats->frames || stats->bytes != bytes)return -1;
  unsigned side = h.version == 3 ? (h.channels == 1 ? 17 : 32) : (h.channels == 1 ? 9 : 17), off = 4 + side;
  uint8_t hdr[4];
  memcpy(hdr, data, 4);
  hdr[1] |= 1;
  hdr[2] &= 0xfcu;
  hdr[3] = (uint8_t)(h.channels == 1 ? 0xc0 : 0);
  unsigned bi = data[2] >> 4;
  size_t tag = 0;
  for (unsigned b = bi; b < 15; b++) {
    hdr[2] = (uint8_t)((hdr[2] & 15) | (b << 4));
    if (!cats_mpeg_audio_mp3_header(hdr, 4, &a) && a.frame_bytes >= off + 16 + 36) {
      tag = a.frame_bytes;
      break;
    }
  }
  if (!tag || bytes > UINT32_MAX - tag || bytes > SIZE_MAX - tag)return -1;
  uint8_t *p = (uint8_t*)calloc(1, tag + bytes);
  if (!p)return -2;
  memcpy(p, hdr, 4);
  memcpy(p + off, a.bitrate == h.bitrate ? "Info" : "Xing", 4);
  cats_mpeg_audio__mp3_putbe32(p + off + 4, 3);
  cats_mpeg_audio__mp3_putbe32(p + off + 8, (uint32_t)frames);
  cats_mpeg_audio__mp3_putbe32(p + off + 12, (uint32_t)(tag + bytes));
  uint8_t *v = p + off + 16;
  memcpy(v, "CATS1416", 8);
  v[9] = 1;
  unsigned delay = (unsigned)(stats->priming_samples - 529), pad = (unsigned)(stats->end_padding + 529), pair = (delay << 12) | pad;
  v[21] = (uint8_t)(pair >> 16);
  v[22] = (uint8_t)(pair >> 8);
  v[23] = (uint8_t)pair;
  cats_mpeg_audio__mp3_putbe32(v + 28, (uint32_t)(tag + bytes));
  /* LAME-layout music and tag CRC-16 (reflected polynomial 0xa001). */
  unsigned crc = 0;
  for (size_t i = 0; i < bytes; i++) {
    crc ^= data[i];
    for (unsigned j = 0; j < 8; j++)crc = (crc >> 1) ^ ((crc & 1) ? 0xa001u : 0);
  }
  v[32] = (uint8_t)(crc >> 8);
  v[33] = (uint8_t)crc;
  crc = 0;
  for (size_t i = 0; i < (size_t)(v + 34 - p); i++) {
    crc ^= p[i];
    for (unsigned j = 0; j < 8; j++)crc = (crc >> 1) ^ ((crc & 1) ? 0xa001u : 0);
  }
  v[34] = (uint8_t)(crc >> 8);
  v[35] = (uint8_t)crc;
  memcpy(p + tag, data, bytes);
  *out = p;
  *out_bytes = tag + bytes;
  return 0;
}

/* v1417: indexed VBR, bounded encoder reservoir, adaptive scale factors.
 * Independently authored MPL-2.0 algorithms, using the existing ISO tables.
 * Batch scheduling: logical main-data bytes are written once, then interleaved
 * with physical frame headers. Every granule starts at the exact bit offset;
 * only the end of a frame's logical data is rounded up to a byte. */
typedef struct {
  unsigned min_bitrate;       /* zero = CBR; otherwise inclusive VBR lower bound */
  unsigned target_snr_db;     /* VBR spectral SNR target, 1..80 dB */
  unsigned reservoir_bytes;  /* 0 disables; clipped to version and buffer limit */
  unsigned bandwise, transient, crc; /* boolean switches */
} cats_mpeg_audio_mp3_encode_options;
typedef struct {
  cats_mpeg_audio_mp3_adaptive_stats adaptive;
  size_t bitrate_frames[15], reservoir_frames, borrowed_frames, max_back;
  size_t scalefactor_granules, scalefactor_bits, target_met_frames;
  double energy, spectral_sse;
} cats_mpeg_audio_mp3_encode_report;
typedef struct {
  cats_mpeg_audio__mp3_choice p;
  unsigned sf[39], sl[4], groups[4], sf_bits, compress, scale;
} cats_mpeg_audio__mp3_scaled;
static inline unsigned cats_mpeg_audio__mp3_total(const cats_mpeg_audio__mp3_scaled *p)
{
  return p->p.g.bits + p->sf_bits;
}
static inline unsigned cats_mpeg_audio__mp3_width(unsigned x)
{
  unsigned n = 0;
  while (x) {
    n++;
    x >>= 1;
  }
  return n;
}
/* Use only the normal (non-preflag) LSF partition table, and select the
 * smallest legal MPEG-1 slen pair. The last long/short band is implicit 0. */
static inline void cats_mpeg_audio__mp3_sf_config(cats_mpeg_audio__mp3_scaled *p, unsigned ver, unsigned block)
{
  static const uint8_t slen[2][16] = {{0, 0, 0, 0, 3, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4}, {0, 1, 2, 3, 0, 1, 2, 3, 1, 2, 3, 1, 2, 3, 2, 3}};
  unsigned pos = 0, need[4] = {0, 0, 0, 0};
  memset(p->groups, 0, sizeof p->groups);
  memset(p->sl, 0, sizeof p->sl);
  if (ver == 3) {
    p->groups[0] = block == 2 ? 18 : 11;
    p->groups[1] = block == 2 ? 18 : 10;
  } else if (block == 2) {
    for (unsigned j = 0; j < 4; j++)p->groups[j] = 9;
  } else {
    p->groups[0] = 6;
    p->groups[1] = p->groups[2] = p->groups[3] = 5;
  }
  for (unsigned j = 0; j < 4; j++)for (unsigned k = 0; k < p->groups[j]; k++) {
      unsigned w = cats_mpeg_audio__mp3_width(p->sf[pos++]);
      if (w > need[j])need[j] = w;
    }
  p->sf_bits = 0;
  p->compress = 0;
  if (ver == 3) {
    unsigned best = UINT32_MAX;
    for (unsigned c = 0; c < 16; c++) {
      unsigned a = slen[0][c], b = slen[1][c], cost = a * p->groups[0] + b * p->groups[1];
      if (a >= need[0] && b >= need[1] && cost < best) {
        best = cost;
        p->compress = c;
        p->sl[0] = a;
        p->sl[1] = b;
      }
    }
    p->sf_bits = best;
  } else {
    for (unsigned j = 0; j < 4; j++) {
      p->sl[j] = need[j];
      p->sf_bits += need[j] * p->groups[j];
    }
    p->compress = 80 * need[0] + 16 * need[1] + 4 * need[2] + need[3];
  }
}
/* Original-domain distortion, accounting for the transmitted scale factors. */
static inline double cats_mpeg_audio__mp3_scaled_error(const double *x, const cats_mpeg_audio__mp3_scaled *p, const unsigned *edges, unsigned bands)
{
  double e = 0, base = exp2(((double)p->p.g.gain - 210) / 4);
  for (unsigned b = 0; b < bands; b++) {
    double scale = base * exp2(-(p->scale ? 1.0 : 0.5) * p->sf[b]);
    for (unsigned i = edges[b]; i < edges[b + 1]; i++) {
      int q = p->p.g.q[i];
      double v = pow((double)cats_mpeg_audio__abs(q), 4.0 / 3.0) * scale;
      if (q < 0)v = -v;
      double d = x[i] - v;
      e += d * d;
    }
  }
  return e;
}
static inline void cats_mpeg_audio__mp3_band_search(const double *x, unsigned budget, unsigned ri, unsigned block, unsigned ver, cats_mpeg_audio__mp3_scaled *best)
{
  unsigned edges[40] = {0}, bands = block == 2 ? 39 : 22, active = block == 2 ? 36 : 21;
  double rms[39] = {0}, noise[39] = {0}, peak = 0, peaknoise = 0, scaled[576];
  for (unsigned b = 0; b < bands; b++) {
    unsigned n = block == 2 ? cats_mpeg_audio__sfbshort3[ri][b / 3] : cats_mpeg_audio__sfb3[ri][b];
    edges[b + 1] = edges[b] + n;
    double e = 0, err = 0, base = exp2(((double)best->p.g.gain - 210) / 4);
    for (unsigned i = edges[b]; i < edges[b + 1]; i++) {
      e += x[i] * x[i];
      int q = best->p.g.q[i];
      double y = pow((double)cats_mpeg_audio__abs(q), 4.0 / 3.0) * base;
      if (q < 0)y = -y;
      double d = x[i] - y;
      err += d * d;
    }
    rms[b] = sqrt(e / n);
    noise[b] = sqrt(err / n);
    if (rms[b] > peak)peak = rms[b];
    if (noise[b] > peaknoise)peaknoise = noise[b];
  }
  if (peak == 0 || budget < 22 || best->p.error == 0)return;
  /* Search small scale-factor profiles; all candidates have legal syntax.
   * Profiles 0/1 refine lower-energy bands, 2/3 target current noise hotspots.
   * Retain a candidate only when exact unweighted reconstructed SSE improves. */
  for (unsigned profile = 0; profile < 4; profile++) {
    cats_mpeg_audio__mp3_scaled cand;
    memset(&cand, 0, sizeof cand);
    cand.scale = profile >= 2;
    unsigned used = 0;
    for (unsigned b = 0; b < active; b++) {
      unsigned s = 0;
      if (rms[b] > peak * 1e-5) {
        if (profile == 0)s = rms[b] < peak * 0.4;
        else if (profile == 1) {
          double d = log2(peak / rms[b]);
          s = d >= 3 ? 3 : d >= 2 ? 2 : d >= 1 ? 1 : 0;
        } else if (profile == 2)s = noise[b] > peaknoise * 0.35;
        else {
          s = noise[b] > peaknoise * 0.65 ? 2 : noise[b] > peaknoise * 0.25 ? 1 : 0;
        }
      }
      cand.sf[b] = s;
      used |= s;
    }
    if (!used)continue;
    cats_mpeg_audio__mp3_sf_config(&cand, ver, block);
    if (cand.sf_bits >= budget)continue;
    for (unsigned b = 0; b < bands; b++) {
      double fac = exp2((cand.scale ? 1.0 : 0.5) * cand.sf[b]);
      for (unsigned i = edges[b]; i < edges[b + 1]; i++)scaled[i] = x[i] * fac;
    }
    cats_mpeg_audio__mp3_quant(scaled, budget - cand.sf_bits, ri, block, &cand.p);
    cand.p.error = cats_mpeg_audio__mp3_scaled_error(x, &cand, edges, bands);
    if (cats_mpeg_audio__mp3_total(&cand) <= budget && (cand.p.error < best->p.error || (cand.p.error == best->p.error && cats_mpeg_audio__mp3_total(&cand) < cats_mpeg_audio__mp3_total(best)))) * best = cand;
  }
}
/* Bound a granule to 7680 bits across both channels as well as the individual
 * 12-bit part2_3_length. Re-evaluate candidate profiles with the leftover budget. */
static inline double cats_mpeg_audio__mp3_scaled_allocate(double x[4][576], unsigned units, unsigned ch, unsigned budget, unsigned ri, unsigned ver, const unsigned *blocks, unsigned bandwise, cats_mpeg_audio__mp3_scaled *p)
{
  cats_mpeg_audio__mp3_choice base[4];
  cats_mpeg_audio__mp3_allocate(x, units, budget, ri, blocks, base);
  /* The legacy sequential global-gain candidate is also useful on some signals. */
  unsigned left = budget;
  double eb = 0, el = 0;
  cats_mpeg_audio__mp3_choice legacy[4];
  int all_long = 1;
  for (unsigned i = 0; i < units; i++) {
    if (blocks[i])all_long = 0;
    eb += base[i].error;
  }
  if (all_long) {
    for (unsigned i = 0; i < units; i++) {
      unsigned b = left / (units - i);
      if (b > 4095)b = 4095;
      cats_mpeg_audio__quant(x[i], b, cats_mpeg_audio__regions[ri], &legacy[i].g);
      left -= legacy[i].g.bits;
      legacy[i].error = cats_mpeg_audio__mp3_error(x[i], &legacy[i].g);
      el += legacy[i].error;
      legacy[i].r0 = legacy[i].r1 = 7;
      legacy[i].bound[0] = cats_mpeg_audio__regions[ri][0];
      legacy[i].bound[1] = cats_mpeg_audio__regions[ri][1];
      legacy[i].quad = 1;
    }
    if (el < eb)memcpy(base, legacy, units * sizeof *base);
  }
  for (unsigned i = 0; i < units; i += ch) {
    unsigned g = 0;
    for (unsigned k = 0; k < ch; k++)g += base[i + k].g.bits;
    if (g > 7680) {
      unsigned rem = 7680;
      for (unsigned k = 0; k < ch; k++) {
        unsigned b = rem / (ch - k);
        if (b > 4095)b = 4095;
        cats_mpeg_audio__mp3_quant(x[i + k], b, ri, blocks[i + k], base + i + k);
        rem -= base[i + k].g.bits;
      }
    }
  }
  left = budget;
  for (unsigned i = 0; i < units; i++) {
    memset(p + i, 0, sizeof *p);
    p[i].p = base[i];
    left -= base[i].g.bits;
  }
  if (bandwise)for (unsigned i = 0; i < units; i++) {
      unsigned peer = ch == 2 ? cats_mpeg_audio__mp3_total(p + (i ^ 1)) : 0, b = cats_mpeg_audio__mp3_total(p + i) + left;
      if (b > 4095)b = 4095;
      if (b > 7680 - peer)b = 7680 - peer;
      unsigned old = cats_mpeg_audio__mp3_total(p + i);
      cats_mpeg_audio__mp3_band_search(x[i], b, ri, blocks[i], ver, p + i);
      left += old;
      left -= cats_mpeg_audio__mp3_total(p + i);
    }
  double e = 0;
  for (unsigned i = 0; i < units; i++)e += p[i].p.error;
  return e;
}
static inline double cats_mpeg_audio__mp3_scaled_select(double x[4][576], double ms[4][576], unsigned units, unsigned ch, unsigned budget, unsigned ri, unsigned ver, const unsigned *blocks, unsigned use_ms, unsigned bandwise, cats_mpeg_audio__mp3_scaled *best, unsigned *mode)
{
  *mode = 0;
  double e = cats_mpeg_audio__mp3_scaled_allocate(x, units, ch, budget, ri, ver, blocks, bandwise, best);
  if (use_ms) {
    cats_mpeg_audio__mp3_scaled alt[4];
    double v = cats_mpeg_audio__mp3_scaled_allocate(ms, units, ch, budget, ri, ver, blocks, bandwise, alt);
    if (v < e) {
      memcpy(best, alt, units * sizeof *best);
      e = v;
      *mode = 1;
    }
  }
  return e;
}
static inline unsigned cats_mpeg_audio__mp3_back(unsigned len, unsigned ver, unsigned requested, size_t available)
{
  /* Conservative ISO input-buffer bound: no reservoir for a frame >=960 B.
   * The 9-/8-bit pointer and caller's requested maximum also apply. */
  unsigned r = ver == 3 ? 511 : 255;
  if (r > requested)r = requested;
  if (len >= 960)return 0;
  if (r > 960 - len)r = 960 - len;
  if (available < r)r = (unsigned)available;
  return r;
}
static inline void cats_mpeg_audio__mp3_write_scaled(cats_mpeg_audio__bw *w, const cats_mpeg_audio__mp3_scaled *p)
{
  unsigned pos = 0;
  for (unsigned j = 0; j < 4; j++)for (unsigned k = 0; k < p->groups[j]; k++)cats_mpeg_audio__put(w, p->sl[j], p->sf[pos++]);
  const cats_mpeg_audio__mp3_choice *c = &p->p;
  const cats_mpeg_audio__granule *g = &c->g;
  for (unsigned j = 0; j < 2 * g->big; j += 2)cats_mpeg_audio__mp3_hput(w, g->q[j], g->q[j + 1], g->book[cats_mpeg_audio__region(j, c->bound)]);
  for (unsigned j = 2 * g->big; j < g->quad_end; j += 4) {
    unsigned pat = 0;
    for (unsigned z = 0; z < 4; z++)pat = pat * 2 + (g->q[j + z] != 0);
    cats_mpeg_audio__put(w, c->quad ? 4 : cats_mpeg_audio__qa_len[pat], c->quad ? 15 - pat : cats_mpeg_audio__qa_code[pat]);
    for (unsigned z = 0; z < 4; z++)if (g->q[j + z])cats_mpeg_audio__put(w, 1, g->q[j + z] < 0);
  }
}
/* A candidate rate uses exactly its own slot and available previous slots.
 * The rate search evaluates actual reconstructed error, not a PCM-energy-only
 * heuristic. CBR additionally compares the no-borrow alternative. */
static inline double cats_mpeg_audio__mp3_rate_candidate(double x[4][576], double ms[4][576], unsigned units, unsigned ch, unsigned ri, unsigned ver, const unsigned *blocks, unsigned use_ms, unsigned bandwise, unsigned len, unsigned overhead, unsigned back, cats_mpeg_audio__mp3_scaled *best, unsigned *mode)
{
  unsigned slot = len - overhead;
  double e = cats_mpeg_audio__mp3_scaled_select(x, ms, units, ch, (slot + back) * 8, ri, ver, blocks, use_ms, bandwise, best, mode);
  if (back) {
    cats_mpeg_audio__mp3_scaled alt[4];
    unsigned m;
    double v = cats_mpeg_audio__mp3_scaled_select(x, ms, units, ch, slot * 8, ri, ver, blocks, use_ms, bandwise, alt, &m);
    if (v < e) {
      e = v;
      *mode = m;
      memcpy(best, alt, units * sizeof *best);
    }
  }
  return e;
}
/* v1507: optional indexed bitrate bounds per coded frame, exact file budget,
 * exhaustive candidate selection, and optional Xing/Info overhead reservation.
 * The old rate-control entry point retains its original search and bytes. */
typedef struct {
  unsigned min_bitrate, max_bitrate, target_snr_db; /* 0 inherits global setting */
} cats_mpeg_audio_mp3_frame_plan;
typedef struct {
  const cats_mpeg_audio_mp3_frame_plan *frames;
  size_t frame_count;
  size_t max_file_bytes; /* 0 = unlimited, includes tag when requested */
  unsigned quality_first, gapless_tag; /* boolean; quality_first ignores SNR target */
} cats_mpeg_audio_mp3_rate_plan;
static inline unsigned cats_mpeg_audio__mp3_plan_index(const unsigned *br, unsigned lo, unsigned hi, unsigned bitrate, unsigned fallback)
{
  if (!bitrate)return fallback;
  for (unsigned i = lo; i <= hi; i++)if (br[i] * 1000u == bitrate)return i;
  return 0;
}
/* Exact unpadded length of the existing Xing/Info wrapper, including header,
 * side info, 100-entry TOC and the 36-byte CATS gapless record. */
static inline size_t cats_mpeg_audio__mp3_plan_tag(unsigned bi, unsigned ver, unsigned ri, unsigned ch)
{
  uint8_t h[4] = {255, (uint8_t)(0xe3u | (ver << 3)), 0, (uint8_t)(ch == 1 ? 0xc0 : 0)};
  cats_mpeg_audio_mp3_info info;
  size_t need = 4 + (ver == 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17)) + 116 + 36;
  for (unsigned k = bi; k < 15; k++) {
    h[2] = (uint8_t)((k << 4) | ((ri % 3) << 2));
    if (!cats_mpeg_audio_mp3_header(h, 4, &info) && info.frame_bytes >= need)return info.frame_bytes;
  }
  return 0;
}
static inline int cats_mpeg_audio__mp3_rate_control_plan(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, const cats_mpeg_audio_mp3_encode_options *o, const cats_mpeg_audio_mp3_rate_plan *plan, uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats, cats_mpeg_audio_mp3_encode_report *report)
{
  static const unsigned rates[9] = {44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000}, br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, br2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  if (!pcm || !samples || !c || !o || !out || !out_bytes || c->channels < 1 || c->channels > 2 || samples % c->channels || o->bandwise > 1 || o->transient > 1 || o->crc > 1 || o->reservoir_bytes > 511 || (o->min_bitrate && (o->target_snr_db < 1||o->target_snr_db > 80)))return -1;
  unsigned ri = 0;
  while (ri < 9 && rates[ri] != c->sample_rate)ri++;
  if (ri == 9)return -1;
  unsigned ver = ri < 3 ? 3 : ri < 6 ? 2 : 0, ng = ver == 3 ? 2 : 1, fs = ng * 576, ch = c->channels, units = ng * ch, side = ver == 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17), overhead = 4 + side + 2 * o->crc;
  const unsigned *br = ver == 3 ? br1 : br2;
  unsigned limit = ver == 0 ? 9 : 15, hi = 1, lo = 1;
  while (hi < limit && br[hi] * 1000 != c->bitrate)hi++;
  if (hi == limit)return -1;
  if (o->min_bitrate) {
    while (lo < limit && br[lo] * 1000 != o->min_bitrate)lo++;
    if (lo > hi)return -1;
  } else lo = hi;
  unsigned lengths[15] = {0}, remainders[15] = {0};
  for (unsigned k = lo; k <= hi; k++) {
    unsigned b = 72 * ng * br[k] * 1000;
    lengths[k] = b / c->sample_rate;
    remainders[k] = b % c->sample_rate;
  }
  if (lengths[lo] < overhead)return -1;
  size_t n = samples / ch, delay = 1057;
  if (n > SIZE_MAX - 2304)return -1;
  size_t frames = (n + delay + fs - 1) / fs;
  if (frames < 2)frames = 2;
  size_t stride = lengths[hi] + 1;
  if (frames > SIZE_MAX / 8 / stride)return -1;
  size_t capacity = frames * stride;
  /* The cumulative padding accumulator makes the exact byte count the floor
   * of the sum of the rational unpadded lengths. Keep the minimum suffix as
   * quotient/remainder, avoiding both multiplication overflow and O(n^2). */
  size_t reserve = 0, tag = 0;
  unsigned reserve_rem = 0;
  if (plan) {
    if (plan->quality_first > 1 || plan->gapless_tag > 1 || (plan->frames ? plan->frame_count != frames : plan->frame_count != 0))return -1;
    for (size_t f = 0; f < frames; f++) {
      const cats_mpeg_audio_mp3_frame_plan *fp = plan->frames ? plan->frames + f : NULL;
      unsigned a = fp ? cats_mpeg_audio__mp3_plan_index(br, lo, hi, fp->min_bitrate, lo) : lo;
      unsigned b = fp ? cats_mpeg_audio__mp3_plan_index(br, lo, hi, fp->max_bitrate, hi) : hi;
      if (!a || !b || a > b || (fp && fp->target_snr_db > 80))return -1;
      reserve += lengths[a];
      reserve_rem += remainders[a];
      if (reserve_rem >= c->sample_rate) {
        reserve++;
        reserve_rem -= c->sample_rate;
      }
      if (f == 0 && plan->gapless_tag) {
        tag = cats_mpeg_audio__mp3_plan_tag(a, ver, ri, ch);
        if (!tag)return -1;
      }
    }
    if (plan->max_file_bytes && (tag > plan->max_file_bytes || reserve > plan->max_file_bytes - tag))return -3;
    tag = 0;
  }
  uint8_t *data = (uint8_t*)calloc(capacity, 1),*logical = (uint8_t*)calloc(capacity, 1);
  if (!data || !logical) {
    free(data);
    free(logical);
    return -2;
  }
  cats_mpeg_audio__tables t;
  cats_mpeg_audio__init(&t);
  double hist[2][32][18] = {{{0}}};
  size_t at = 0, slots = 0, cursor = 0;
  unsigned acc = 0, previous = 0;
  cats_mpeg_audio_stats st = {frames, 0, 0, delay, frames*fs - n - delay};
  cats_mpeg_audio_mp3_encode_report rep;
  memset(&rep, 0, sizeof rep);
  double target = pow(10.0, -(double)o->target_snr_db / 10.0);
  int rc = -1;
  for (size_t f = 0; f < frames; f++) {
    double x[4][576], ms[4][576], energy = 0;
    unsigned blocks[4] = {0, 0, 0, 0}, use_ms = ch == 2 && f >= 2;
    cats_mpeg_audio__mp3_scaled best[4], candidate[4];
    for (unsigned gr = 0; gr < ng; gr++) {
      unsigned block = 0;
      size_t gi = f * ng + gr;
      if (o->transient) {
        int now = cats_mpeg_audio__mp3_attack(pcm, n, ch, gi), next = (gi + 1 < frames * ng) && cats_mpeg_audio__mp3_attack(pcm, n, ch, gi + 1);
        if (previous == 1)block = 2;
        else if (previous == 2)block = now ? 2 : 3;
        else block = (next || (!gi && now)) ? 1 : 0;
        previous = block;
      }
      rep.adaptive.block_granules[block]++;
      for (unsigned k = 0; k < ch; k++) {
        unsigned i = gr * ch + k;
        blocks[i] = block;
        cats_mpeg_audio__mp3_transform_switch(&t, pcm, n, ch, k, f * fs + gr * 576, hist[k], block, ri, x[i]);
        for (unsigned j = 0; j < 576; j++)energy += x[i][j] * x[i][j];
      }
    }
    if (use_ms)for (unsigned gr = 0; gr < ng; gr++)for (unsigned i = 0; i < 576; i++) {
          double l = x[2 * gr][i], r = x[2 * gr + 1][i];
          ms[2 * gr][i] = (l + r) * 0.7071067811865475244;
          ms[2 * gr + 1][i] = (l - r) * 0.7071067811865475244;
        }
    unsigned bi = hi, len = lengths[hi] + (acc + remainders[hi] >= c->sample_rate), back = cats_mpeg_audio__mp3_back(len, ver, o->reservoir_bytes, slots - cursor), mode = 0;
    double selected = 0; /* A bounded binary search over indexed frame rates. */
    if (plan) {
      const cats_mpeg_audio_mp3_frame_plan *fp = plan->frames ? plan->frames + f : NULL;
      unsigned a = fp ? cats_mpeg_audio__mp3_plan_index(br, lo, hi, fp->min_bitrate, lo) : lo;
      unsigned b = fp ? cats_mpeg_audio__mp3_plan_index(br, lo, hi, fp->max_bitrate, hi) : hi;
      reserve -= lengths[a];
      if (reserve_rem < remainders[a]) {
        reserve--;
        reserve_rem += c->sample_rate;
      }
      reserve_rem -= remainders[a];
      double frame_target = fp && fp->target_snr_db ? pow(10.0, -(double)fp->target_snr_db / 10.0) : target;
      int found = 0;
      size_t chosen_tag = tag;
      for (unsigned k = a; k <= b; k++) {
        unsigned sum = acc + remainders[k], z = lengths[k] + (sum >= c->sample_rate), next = sum % c->sample_rate;
        size_t future = reserve + (next + reserve_rem >= c->sample_rate);
        size_t kt = (!f && plan->gapless_tag) ? cats_mpeg_audio__mp3_plan_tag(k, ver, ri, ch) : tag;
        if (plan->gapless_tag && !kt)continue;
        if (plan->max_file_bytes) {
          size_t cap = plan->max_file_bytes;
          if (kt > cap)continue;
          cap -= kt;
          if (at > cap)continue;
          cap -= at;
          if (z > cap || future > cap - z)continue;
        }
        unsigned r = cats_mpeg_audio__mp3_back(z, ver, o->reservoir_bytes, slots - cursor), m;
        double e = cats_mpeg_audio__mp3_rate_candidate(x, ms, units, ch, ri, ver, blocks, use_ms, o->bandwise, z, overhead, r, candidate, &m);
        int meets = e <= energy * frame_target || energy == 0;
        if (!found || e < selected || (!plan->quality_first && meets)) {
          found = 1;
          bi = k;
          len = z;
          back = r;
          mode = m;
          selected = e;
          chosen_tag = kt;
          memcpy(best, candidate, units * sizeof *best);
        }
        /* Lowest indexed feasible rate meeting the requested target. If no
         * candidate meets it (or quality-first), retain minimum measured SSE. */
        if (!plan->quality_first && meets)break;
      }
      if (!found) {
        rc = -3;
        goto fail;
      }
      tag = chosen_tag;
    } else if (lo == hi)selected = cats_mpeg_audio__mp3_rate_candidate(x, ms, units, ch, ri, ver, blocks, use_ms, o->bandwise, len, overhead, back, best, &mode);
    else {
      unsigned low = lo, high = hi, found = 0;
      double fallback = 0; /* try min first; max is fallback */
      for (unsigned attempt = 0; attempt < 16 && low <= high; attempt++) {
        unsigned k = attempt == 0 ? low : attempt == 1 ? high : low + (high - low) / 2;
        unsigned z = lengths[k] + (acc + remainders[k] >= c->sample_rate), r = cats_mpeg_audio__mp3_back(z, ver, o->reservoir_bytes, slots - cursor), m;
        double e = cats_mpeg_audio__mp3_rate_candidate(x, ms, units, ch, ri, ver, blocks, use_ms, o->bandwise, z, overhead, r, candidate, &m);
        if (e <= energy * target || energy == 0) {
          found = 1;
          bi = k;
          len = z;
          back = r;
          mode = m;
          selected = e;
          memcpy(best, candidate, units * sizeof *best);
          if (k == low)break;
          high = k - 1;
        } else {
          if (!found && (attempt == 0 || e < fallback)) {
            fallback = e;
            bi = k;
            len = z;
            back = r;
            mode = m;
            selected = e;
            memcpy(best, candidate, units * sizeof *best);
          }
          if (k == hi)break;
          low = k + 1;
        }
      }
    }
    unsigned pad = acc + remainders[bi] >= c->sample_rate;
    acc += remainders[bi];
    if (pad)acc -= c->sample_rate;
    size_t start = slots - back;
    unsigned slot = len - overhead;
    unsigned bits = 0;
    for (unsigned i = 0; i < units; i++)bits += cats_mpeg_audio__mp3_total(best + i);
    if (bits > (slot + back) * 8 || start < cursor || at + len > capacity || slots + slot > capacity)goto fail;
    cats_mpeg_audio__bw w = {data + at, 0, (size_t)overhead * 8, 0};
    cats_mpeg_audio__put(&w, 11, 0x7ff);
    cats_mpeg_audio__put(&w, 2, ver);
    cats_mpeg_audio__put(&w, 2, 1);
    cats_mpeg_audio__put(&w, 1, !o->crc);
    cats_mpeg_audio__put(&w, 4, bi);
    cats_mpeg_audio__put(&w, 2, ri % 3);
    cats_mpeg_audio__put(&w, 1, pad);
    cats_mpeg_audio__put(&w, 1, 0);
    cats_mpeg_audio__put(&w, 2, ch == 1 ? 3 : mode ? 1 : 0);
    cats_mpeg_audio__put(&w, 2, mode ? 2 : 0);
    cats_mpeg_audio__put(&w, 4, 0);
    if (o->crc)cats_mpeg_audio__put(&w, 16, 0);
    cats_mpeg_audio__put(&w, ver == 3 ? 9 : 8, back);
    cats_mpeg_audio__put(&w, ver == 3 ? (ch == 1 ? 5 : 3) : ch, 0);
    if (ver == 3)cats_mpeg_audio__put(&w, 4 * ch, 0);
    for (unsigned i = 0; i < units; i++) {
      cats_mpeg_audio__mp3_scaled *s = best + i;
      cats_mpeg_audio__mp3_choice *p = &s->p;
      cats_mpeg_audio__granule *g = &p->g;
      st.nonzero_coefficients += g->nz;
      cats_mpeg_audio__put(&w, 12, cats_mpeg_audio__mp3_total(s));
      cats_mpeg_audio__put(&w, 9, g->big);
      cats_mpeg_audio__put(&w, 8, g->gain);
      cats_mpeg_audio__put(&w, ver == 3 ? 4 : 9, s->compress);
      cats_mpeg_audio__put(&w, 1, blocks[i] != 0);
      if (blocks[i]) {
        cats_mpeg_audio__put(&w, 2, blocks[i]);
        cats_mpeg_audio__put(&w, 1, 0);
        for (unsigned j = 0; j < 2; j++) {
          cats_mpeg_audio__put(&w, 5, g->book[j]);
          rep.adaptive.book_regions[g->book[j]]++;
        }
        cats_mpeg_audio__put(&w, 9, 0);
      } else {
        for (unsigned j = 0; j < 3; j++) {
          cats_mpeg_audio__put(&w, 5, g->book[j]);
          rep.adaptive.book_regions[g->book[j]]++;
        }
        cats_mpeg_audio__put(&w, 4, p->r0);
        cats_mpeg_audio__put(&w, 3, p->r1);
      }
      if (ver == 3)cats_mpeg_audio__put(&w, 1, 0);
      cats_mpeg_audio__put(&w, 1, s->scale);
      cats_mpeg_audio__put(&w, 1, p->quad);
      rep.adaptive.count1_granules[p->quad]++;
      if (s->sf_bits) {
        rep.scalefactor_granules++;
        rep.scalefactor_bits += s->sf_bits;
      }
    }
    if (w.bad || w.bit != (size_t)overhead * 8)goto fail;
    if (o->crc) {
      unsigned crc = cats_mpeg_audio__crc16(data + at, 16, 16, 65535);
      crc = cats_mpeg_audio__crc16(data + at, 48, side * 8, crc);
      data[at + 4] = (uint8_t)(crc >> 8);
      data[at + 5] = (uint8_t)crc;
      rep.adaptive.crc_frames++;
    }
    cats_mpeg_audio__bw payload = {logical + start, 0, (size_t)(slot + back) * 8, 0};
    for (unsigned i = 0; i < units; i++) {
      size_t before = payload.bit;
      cats_mpeg_audio__mp3_write_scaled(&payload, best + i);
      if (payload.bad || payload.bit - before != cats_mpeg_audio__mp3_total(best + i))goto fail;
    }
    cursor = start + (payload.bit + 7) / 8;
    slots += slot;
    at += len;
    rep.bitrate_frames[bi]++;
    if (back)rep.reservoir_frames++;
    if (bits > slot * 8)rep.borrowed_frames++;
    if (back > rep.max_back)rep.max_back = back;
    if (mode)rep.adaptive.ms_frames++;
    else rep.adaptive.lr_frames++;
    rep.energy += energy;
    rep.spectral_sse += selected;
    if (o->min_bitrate || plan) {
      double ft = target;
      if (plan && plan->frames && plan->frames[f].target_snr_db)ft = pow(10.0, -(double)plan->frames[f].target_snr_db / 10.0);
      if (selected <= energy * ft)rep.target_met_frames++;
    }
  }
  /* Materialize physical slots only after all references have been written. */
  {
    size_t p = 0, z = 0;
    while (p < at) {
      cats_mpeg_audio_mp3_info h;
      if (cats_mpeg_audio_mp3_header(data + p, at - p, &h) || h.frame_bytes > at - p || h.frame_bytes < overhead)goto fail;
      size_t k = h.frame_bytes - overhead;
      if (k > slots - z)goto fail;
      memcpy(data + p + overhead, logical + z, k);
      p += h.frame_bytes;
      z += k;
    }
    if (z != slots)goto fail;
  }
  st.bytes = at;
  rep.adaptive.selected_sse = rep.spectral_sse;
  free(logical);
  *out = data;
  *out_bytes = at;
  if (stats) * stats = st;
  if (report) * report = rep;
  return 0;
fail: free(logical);
  free(data);
  return rc;
}

static inline int cats_mpeg_audio_encode_mp3_rate_control(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, const cats_mpeg_audio_mp3_encode_options *o, uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats, cats_mpeg_audio_mp3_encode_report *report)
{
  return cats_mpeg_audio__mp3_rate_control_plan(pcm, samples, c, o, NULL, out, out_bytes, stats, report);
}

/* v1642: bounded reader-based Xing/Info writer. The raw MPEG stream is
 * finalized first; a scan collects exact seek offsets and music CRC.
 * The callback reads exactly n bytes at offset, returns 0 on success.
 * State, stats, output and callback storage must be disjoint. No heap. */
#define CATS_MP3_SEEK_TAG_MAX_V1642 2048u
typedef int (*cats_mpeg_audio_mp3_read_at_v1642)(void *context, uint64_t offset, uint8_t *dst, size_t n);
static inline unsigned cats_mpeg_audio__mp3_music_crc_v1642(unsigned crc, const uint8_t *p, size_t n)
{
  for (size_t i = 0; i < n; i++) {
    crc ^= p[i];
    for (unsigned j = 0; j < 8; j++)crc = (crc >> 1) ^ ((crc & 1) ? 0xa001u : 0);
  }
  return crc;
}
static inline int cats_mpeg_audio_mp3_build_seek_tag_v1642(cats_mpeg_audio_mp3_read_at_v1642 read_at, void *ctx, uint64_t bytes, const cats_mpeg_audio_stats *stats, uint8_t *out, size_t cap, size_t *written)
{
  if (!read_at || !stats || !out || !written || bytes < 4 || bytes > UINT32_MAX || stats->bytes != bytes || !stats->frames || stats->frames > UINT32_MAX || stats->priming_samples < 529||stats->priming_samples-529>4095||stats->end_padding > 4095 - 529)return -1;
  uint8_t hdr[4], frame[2048], p[CATS_MP3_SEEK_TAG_MAX_V1642];
  cats_mpeg_audio_mp3_info h, a, tag_info;
  if (read_at(ctx, 0, hdr, 4) || cats_mpeg_audio_mp3_header(hdr, 4, &h) || h.frame_bytes > bytes)return -1;
  unsigned side = h.version == 3 ? (h.channels == 1 ? 17 : 32) : (h.channels == 1 ? 9 : 17), off = 4 + side, first_side = 4 + 2 * h.crc;
  unsigned bi = hdr[2] >> 4;
  hdr[1] |= 1;
  hdr[2] &= 0xfcu;
  hdr[3] = (uint8_t)(h.channels == 1 ? 0xc0 : 0);
  size_t tag = 0;
  for (unsigned b = bi; b < 15; b++) {
    hdr[2] = (uint8_t)((hdr[2] & 15) | (b << 4));
    if (!cats_mpeg_audio_mp3_header(hdr, 4, &tag_info) && tag_info.frame_bytes >= off + 116 + 36) {
      tag = tag_info.frame_bytes;
      break;
    }
  }
  if (!tag || bytes > UINT32_MAX - tag)return -1;
  if (tag > cap)return -3;
  uint64_t total = bytes + tag, pos = 0, fi = 0;
  unsigned variable = 0, crc = 0, i = 1;
  memset(p, 0, tag);
  memcpy(p, hdr, 4);
  while (pos < bytes) {
    if (bytes - pos < 4 || fi >= stats->frames || read_at(ctx, pos, frame, 4) || cats_mpeg_audio_mp3_header(frame, 4, &a) || a.frame_bytes > bytes - pos || a.rate != h.rate || a.channels != h.channels || a.version != h.version || read_at(ctx, pos + 4, frame + 4, a.frame_bytes - 4))return -1;
    if (!fi && (frame[first_side] || (h.version == 3 && (frame[first_side + 1] & 128))))return -1;
    while (i < 100 && ((uint64_t)stats->frames * i) / 100 == fi) {
      p[off + 16 + i] = (uint8_t)(((tag + pos) * 256) / total);
      i++;
    }
    variable |= a.bitrate != h.bitrate;
    crc = cats_mpeg_audio__mp3_music_crc_v1642(crc, frame, a.frame_bytes);
    pos += a.frame_bytes;
    fi++;
  }
  if (fi != stats->frames || i != 100)return -1;
  memcpy(p + off, variable || tag_info.bitrate != h.bitrate ? "Xing" : "Info", 4);
  cats_mpeg_audio__mp3_putbe32(p + off + 4, 7);
  cats_mpeg_audio__mp3_putbe32(p + off + 8, (uint32_t)fi);
  cats_mpeg_audio__mp3_putbe32(p + off + 12, (uint32_t)total);
  uint8_t *v = p + off + 116;
  memcpy(v, "CATS1417", 8);
  v[9] = 1;
  unsigned delay = (unsigned)(stats->priming_samples - 529), pad = (unsigned)(stats->end_padding + 529), pair = (delay << 12) | pad;
  v[21] = (uint8_t)(pair >> 16);
  v[22] = (uint8_t)(pair >> 8);
  v[23] = (uint8_t)pair;
  cats_mpeg_audio__mp3_putbe32(v + 28, (uint32_t)total);
  v[32] = (uint8_t)(crc >> 8);
  v[33] = (uint8_t)crc;
  crc = cats_mpeg_audio__mp3_music_crc_v1642(0, p, (size_t)(v + 34 - p));
  v[34] = (uint8_t)(crc >> 8);
  v[35] = (uint8_t)crc;
  memcpy(out, p, tag);
  *written = tag;
  return 0;
}
typedef struct {
  const uint8_t *data;
  size_t bytes;
} cats_mpeg_audio__mp3_mem_reader_v1642;
static inline int cats_mpeg_audio__mp3_read_mem_v1642(void *ctx, uint64_t pos, uint8_t *dst, size_t n)
{
  const cats_mpeg_audio__mp3_mem_reader_v1642 *r = (const cats_mpeg_audio__mp3_mem_reader_v1642*)ctx;
  if (pos > r->bytes || n > r->bytes - (size_t)pos)return -1;
  memcpy(dst, r->data + (size_t)pos, n);
  return 0;
}
/* v1417 wrapper now shares the same tag generator; retains exact format. */
static inline int cats_mpeg_audio_mp3_wrap_rate_control(const uint8_t *data, size_t bytes, const cats_mpeg_audio_stats *stats, uint8_t **out, size_t *out_bytes)
{
  if (!data || !out || !out_bytes)return -1;
  cats_mpeg_audio__mp3_mem_reader_v1642 r = {data, bytes};
  uint8_t tag[CATS_MP3_SEEK_TAG_MAX_V1642];
  size_t n = 0;
  int rc = cats_mpeg_audio_mp3_build_seek_tag_v1642(cats_mpeg_audio__mp3_read_mem_v1642, &r, bytes, stats, tag, sizeof tag, &n);
  if (rc)return rc;
  if (bytes > SIZE_MAX - n)return -1;
  uint8_t *p = (uint8_t*)malloc(n + bytes);
  if (!p)return -2;
  memcpy(p, tag, n);
  memcpy(p + n, data, bytes);
  *out = p;
  *out_bytes = n + bytes;
  return 0;
}

/* v1507: success publishes complete file; stats describe audio frames only
 * (as with v1417 before wrapping). -3 means no feasible bounded schedule. */
static inline int cats_mpeg_audio_encode_mp3_rate_plan(const int16_t *pcm, size_t samples, const cats_mpeg_audio_config *c, const cats_mpeg_audio_mp3_encode_options *o, const cats_mpeg_audio_mp3_rate_plan *plan, uint8_t **out, size_t *out_bytes, cats_mpeg_audio_stats *stats, cats_mpeg_audio_mp3_encode_report *report)
{
  if (!plan || !out || !out_bytes || !o || o->target_snr_db < 1 || o->target_snr_db > 80)return -1;
  uint8_t *data = NULL,*wrapped = NULL;
  size_t bytes = 0, wn = 0;
  cats_mpeg_audio_stats st;
  cats_mpeg_audio_mp3_encode_report rep;
  int rc = cats_mpeg_audio__mp3_rate_control_plan(pcm, samples, c, o, plan, &data, &bytes, &st, &rep);
  if (rc)return rc;
  if (plan->gapless_tag) {
    rc = cats_mpeg_audio_mp3_wrap_rate_control(data, bytes, &st, &wrapped, &wn);
    free(data);
    if (rc)return rc;
    data = wrapped;
    bytes = wn;
  }
  if (plan->max_file_bytes && bytes > plan->max_file_bytes) {
    free(data);
    return -3;
  }
  *out = data;
  *out_bytes = bytes;
  if (stats) * stats = st;
  if (report) * report = rep;
  return 0;
}


/* v1641: bounded-memory MP3 PCM stream. Original MPL-2.0 code; the same
 * analysis, rate search, quantizer and ISO side-information syntax as v1417.
 * A one-frame lookahead preserves transient detection. Pending physical
 * frames are emitted only once no future main_data_begin can modify them.
 * No external codec calls; state, input, output and metadata must be disjoint. */
#define CATS_MP3_STREAM_MAX_OUTPUT_V1641 32768u
#define CATS_MP3_STREAM_PCM_V1641 2304u
typedef struct {
  cats_mpeg_audio_config codec;
  cats_mpeg_audio_mp3_encode_options options;
} cats_mpeg_audio_mp3_stream_config_v1641;
typedef struct {
  cats_mpeg_audio_mp3_stream_config_v1641 cfg;
  cats_mpeg_audio__tables tables;
  double hist[2][32][18];
  double prev[CATS_MP3_STREAM_PCM_V1641], pending[CATS_MP3_STREAM_PCM_V1641];
  uint8_t physical[CATS_MP3_STREAM_MAX_OUTPUT_V1641], logical[4096];
  size_t at, slots, cursor;
  unsigned ri, ver, ng, fs, overhead, lo, hi, acc, previous, held, eof, done, ready;
  unsigned lengths[15], remainders[15];
  uint64_t source_frames, coded_frames, emitted_frames, total_bytes;
  cats_mpeg_audio_stats stats;
  cats_mpeg_audio_mp3_encode_report report;
  /* v1758: optional prefix-bounded ABR. Credit units are bitrate indices
   * expressed in bits/s, accumulated once per equal-duration coded frame. */
  unsigned abr_target_bps, abr_credit_frames;
  unsigned independent_stereo;   /* keep both channels in independent stereo mode */
  uint64_t abr_credit;
} cats_mpeg_audio_mp3_stream_v1641;
typedef struct {
  size_t bytes;
  unsigned consumed_frames, coded, emitted, final_packet;
  uint64_t total_source_frames, total_coded_frames, total_emitted_frames, total_bytes;
  unsigned priming_samples, end_padding, bitrate, main_data_begin;
  unsigned abr_candidates;
  uint64_t abr_credit, abr_available; /* same units as state; zero when off */
} cats_mpeg_audio_mp3_stream_packet_v1641;
static inline int cats_mpeg_audio__mp3_stream_bounds_v1641(unsigned ri, unsigned ch, unsigned crc, unsigned min, unsigned max, unsigned target, unsigned *lo, unsigned *hi)
{
  static const unsigned rates[9] = {44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000}, br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, br2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  if (ri >= 9 || ch < 1 || ch > 2 || crc > 1 || (min && (target < 1 || target > 80)))return -1;
  const unsigned *br = ri < 3 ? br1 : br2;
  unsigned limit = ri >= 6 ? 9 : 15, a = cats_mpeg_audio__mp3_plan_index(br, 1, limit - 1, min, 0), b = cats_mpeg_audio__mp3_plan_index(br, 1, limit - 1, max, 0);
  if (!min)a = b;
  if (!a || !b || a > b)return -1;
  unsigned overhead = 4 + 2 * crc + (ri < 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17));
  /* A strictly positive slot is required for a finite pending-frame bound. */
  if ((ri < 3 ? 144u : 72u) * br[a] * 1000 / rates[ri] <= overhead)return -1;
  *lo = a;
  *hi = b;
  return 0;
}
static inline int cats_mpeg_audio_mp3_stream_init_v1641(cats_mpeg_audio_mp3_stream_v1641 *s, const cats_mpeg_audio_mp3_stream_config_v1641 *c)
{
  static const unsigned rates[9] = {44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000}, br1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320}, br2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  if (!s || !c || c->options.bandwise > 1 || c->options.transient > 1 || c->options.crc > 1 || c->options.reservoir_bytes > 511)return -1;
  unsigned ri = 0, lo, hi;
  while (ri < 9 && rates[ri] != c->codec.sample_rate)ri++;
  if (cats_mpeg_audio__mp3_stream_bounds_v1641(ri, c->codec.channels, c->options.crc, c->options.min_bitrate, c->codec.bitrate, c->options.target_snr_db, &lo, &hi))return -1;
  memset(s, 0, sizeof *s);
  s->cfg = *c;
  s->ri = ri;
  s->ver = ri < 3 ? 3 : ri < 6 ? 2 : 0;
  s->ng = ri < 3 ? 2 : 1;
  s->fs = s->ng * 576;
  s->lo = lo;
  s->hi = hi;
  unsigned ch = c->codec.channels;
  s->overhead = 4 + 2 * c->options.crc + (ri < 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17));
  const unsigned *br = ri < 3 ? br1 : br2;
  for (unsigned k = 1; k < (ri >= 6 ? 9u : 15u); k++) {
    unsigned b = 72 * s->ng * br[k] * 1000;
    s->lengths[k] = b / c->codec.sample_rate;
    s->remainders[k] = b % c->codec.sample_rate;
  }
  cats_mpeg_audio__init(&s->tables);
  s->stats.priming_samples = 1057;
  s->ready = 1;
  return 0;
}
static inline unsigned cats_mpeg_audio_mp3_stream_input_capacity_v1641(const cats_mpeg_audio_mp3_stream_v1641 *s)
{
  return s && s->ready && !s->eof && !s->done ? s->fs : 0;
}
/* v1758: all indexed frames have equal duration. Keep an exact rational
 * budget in rate units, independent of padding and delayed reservoir output.
 * Set before first input only; target=credit_frames=0 restores legacy VBR.
 * Credit is capped at target * credit_frames (0..1024); starts at zero.
 * A target between the indexed min/max is legal even if not itself indexed.
 * This bounds every coded-prefix average, excluding optional seek metadata,
 * priming/padding relative to the SOURCE duration, and container overhead.
 * No psychoacoustic or hard CBR claim. */
static inline unsigned cats_mpeg_audio__mp3_stream_bitrate_v1758(const cats_mpeg_audio_mp3_stream_v1641 *s, unsigned bi)
{
  return (unsigned)(((uint64_t)s->lengths[bi] * s->cfg.codec.sample_rate + s->remainders[bi]) / (72u * s->ng));
}
static inline int cats_mpeg_audio_mp3_stream_set_abr_v1758(cats_mpeg_audio_mp3_stream_v1641 *s, unsigned target_bps, unsigned credit_frames)
{
  if (!s || !s->ready || s->source_frames || s->held || s->coded_frames || s->eof || s->done || credit_frames > 1024u || (!target_bps && credit_frames))return -1;
  if (target_bps && (target_bps < cats_mpeg_audio__mp3_stream_bitrate_v1758(s, s->lo) || target_bps > cats_mpeg_audio__mp3_stream_bitrate_v1758(s, s->hi) || s->cfg.options.target_snr_db < 1||s->cfg.options.target_snr_db > 80))return -1;
  s->abr_target_bps = target_bps;
  s->abr_credit_frames = credit_frames;
  s->abr_credit = 0;
  return 0;
}
/* Changes affect the next coded frame, including one already buffered.
 * With ABR enabled, new bounds must still contain the ABR target. */
static inline int cats_mpeg_audio_mp3_stream_set_rate_v1641(cats_mpeg_audio_mp3_stream_v1641 *s, unsigned min, unsigned max, unsigned target)
{
  unsigned lo, hi;
  if (!s || !s->ready || s->eof || s->done || cats_mpeg_audio__mp3_stream_bounds_v1641(s->ri, s->cfg.codec.channels, s->cfg.options.crc, min, max, target, &lo, &hi))return -1;
  if (s->abr_target_bps && (s->abr_target_bps < cats_mpeg_audio__mp3_stream_bitrate_v1758(s, lo) || s->abr_target_bps > cats_mpeg_audio__mp3_stream_bitrate_v1758(s, hi) || target < 1 || target > 80))return -1;
  s->lo = lo;
  s->hi = hi;
  s->cfg.codec.bitrate = max;
  s->cfg.options.min_bitrate = min;
  s->cfg.options.target_snr_db = target;
  return 0;
}
static inline int cats_mpeg_audio__mp3_stream_code_v1730(cats_mpeg_audio_mp3_stream_v1641 *s, const double *pcm, unsigned next_count, uint64_t total, cats_mpeg_audio_mp3_stream_packet_v1641 *m)
{
  const cats_mpeg_audio_config *c = &s->cfg.codec;
  const cats_mpeg_audio_mp3_encode_options *o = &s->cfg.options;
  unsigned ch = c->channels, ng = s->ng, fs = s->fs, ri = s->ri, ver = s->ver, units = ng * ch, overhead = s->overhead, side = overhead - 4 - 2 * o->crc, lo = s->lo, hi = s->hi, acc = s->acc;
  const unsigned *lengths = s->lengths,*remainders = s->remainders;
  size_t at = s->at, slots = s->slots, cursor = s->cursor, capacity = sizeof s->physical;
  uint8_t *data = s->physical,*logical = s->logical;
  cats_mpeg_audio_stats st = s->stats;
  cats_mpeg_audio_mp3_encode_report rep = s->report;
  double view[3 * CATS_MP3_STREAM_PCM_V1641];
  size_t scalar = (size_t)fs * ch;
  memcpy(view, s->prev, scalar * sizeof *view);
  memcpy(view + scalar, s->pending, scalar * sizeof *view);
  memset(view + 2 * scalar, 0, scalar * sizeof *view);
  if (next_count)memcpy(view + 2 * scalar, pcm, (size_t)next_count * ch * sizeof *view);
  double x[4][576], ms[4][576], energy = 0;
  unsigned blocks[4] = {0, 0, 0, 0}, use_ms = ch == 2 && !s->independent_stereo && s->coded_frames >= 2;
  cats_mpeg_audio__mp3_scaled best[4], candidate[4];
  for (unsigned gr = 0; gr < ng; gr++) {
    unsigned block = 0, gi = ng + gr;
    if (o->transient) {
      int now = cats_mpeg_audio__mp3_attack_v1730(view, 1, 3u * fs, ch, gi), next = (!total || s->coded_frames + 1 < total || gr + 1 < ng) && cats_mpeg_audio__mp3_attack_v1730(view, 1, 3u * fs, ch, gi + 1);
      if (s->previous == 1)block = 2;
      else if (s->previous == 2)block = now ? 2 : 3;
      else block = (next || (!s->coded_frames && !gr && now)) ? 1 : 0;
      s->previous = block;
    }
    rep.adaptive.block_granules[block]++;
    for (unsigned k = 0; k < ch; k++) {
      unsigned i = gr * ch + k;
      blocks[i] = block;
      cats_mpeg_audio__mp3_transform_switch_v1730(&s->tables, view, 1, 3u * fs, ch, k, fs + gr * 576, s->hist[k], block, ri, x[i]);
      for (unsigned j = 0; j < 576; j++)energy += x[i][j] * x[i][j];
    }
  }
  if (use_ms)for (unsigned gr = 0; gr < ng; gr++)for (unsigned i = 0; i < 576; i++) {
        double l = x[2 * gr][i], r = x[2 * gr + 1][i];
        ms[2 * gr][i] = (l + r) * 0.7071067811865475244;
        ms[2 * gr + 1][i] = (l - r) * 0.7071067811865475244;
      }
  unsigned bi = hi, len = lengths[hi] + (acc + remainders[hi] >= c->sample_rate), back = cats_mpeg_audio__mp3_back(len, ver, o->reservoir_bytes, slots - cursor), mode = 0;
  double selected = 0, target = pow(10.0, -(double)o->target_snr_db / 10.0);
  if (s->abr_target_bps) {
    uint64_t available = s->abr_credit + s->abr_target_bps;
    unsigned found = 0;
    m->abr_available = available;
    /* Actual quantization for every affordable index until the lowest one
     * meeting the spectral error target. If none meets it, choose measured
     * minimum SSE (ties favor the lower rate); no monotonicity assumption. */
    for (unsigned k = lo; k <= hi; k++) {
      unsigned rate = cats_mpeg_audio__mp3_stream_bitrate_v1758(s, k);
      if (rate > available)break;
      unsigned z = lengths[k] + (acc + remainders[k] >= c->sample_rate), r = cats_mpeg_audio__mp3_back(z, ver, o->reservoir_bytes, slots - cursor), md;
      double e = cats_mpeg_audio__mp3_rate_candidate(x, ms, units, ch, ri, ver, blocks, use_ms, o->bandwise, z, overhead, r, candidate, &md);
      m->abr_candidates++;
      int meets = e <= energy * target || energy == 0;
      if (!found || e < selected || meets) {
        found = 1;
        bi = k;
        len = z;
        back = r;
        mode = md;
        selected = e;
        memcpy(best, candidate, units * sizeof *best);
      }
      if (meets)break;
    }
    if (!found)return -1;
    uint64_t credit = available - cats_mpeg_audio__mp3_stream_bitrate_v1758(s, bi), limit = (uint64_t)s->abr_target_bps * s->abr_credit_frames;
    s->abr_credit = credit > limit ? limit : credit;
  } else if (lo == hi)selected = cats_mpeg_audio__mp3_rate_candidate(x, ms, units, ch, ri, ver, blocks, use_ms, o->bandwise, len, overhead, back, best, &mode);
  else {
    unsigned low = lo, high = hi, found = 0;
    double fallback = 0;
    for (unsigned attempt = 0; attempt < 16 && low <= high; attempt++) {
      unsigned k = attempt == 0 ? low : attempt == 1 ? high : low + (high - low) / 2;
      unsigned z = lengths[k] + (acc + remainders[k] >= c->sample_rate), r = cats_mpeg_audio__mp3_back(z, ver, o->reservoir_bytes, slots - cursor), md;
      double e = cats_mpeg_audio__mp3_rate_candidate(x, ms, units, ch, ri, ver, blocks, use_ms, o->bandwise, z, overhead, r, candidate, &md);
      if (e <= energy * target || energy == 0) {
        found = 1;
        bi = k;
        len = z;
        back = r;
        mode = md;
        selected = e;
        memcpy(best, candidate, units * sizeof *best);
        if (k == low)break;
        high = k - 1;
      } else {
        if (!found && (attempt == 0 || e < fallback)) {
          fallback = e;
          bi = k;
          len = z;
          back = r;
          mode = md;
          selected = e;
          memcpy(best, candidate, units * sizeof *best);
        }
        if (k == hi)break;
        low = k + 1;
      }
    }
  }
  unsigned pad = acc + remainders[bi] >= c->sample_rate;
  acc += remainders[bi];
  if (pad)acc -= c->sample_rate;
  size_t start = slots - back;
  unsigned slot = len - overhead;
  unsigned bits = 0;
  for (unsigned i = 0; i < units; i++)bits += cats_mpeg_audio__mp3_total(best + i);
  if (bits > (slot + back) * 8 || start < cursor || at + len > capacity || slots + slot > sizeof s->logical)return -1;
  memset(data + at, 0, len);
  memset(logical + slots, 0, slot);
  cats_mpeg_audio__bw w = {data + at, 0, (size_t)overhead * 8, 0};
  cats_mpeg_audio__put(&w, 11, 0x7ff);
  cats_mpeg_audio__put(&w, 2, ver);
  cats_mpeg_audio__put(&w, 2, 1);
  cats_mpeg_audio__put(&w, 1, !o->crc);
  cats_mpeg_audio__put(&w, 4, bi);
  cats_mpeg_audio__put(&w, 2, ri % 3);
  cats_mpeg_audio__put(&w, 1, pad);
  cats_mpeg_audio__put(&w, 1, 0);
  cats_mpeg_audio__put(&w, 2, ch == 1 ? 3 : mode ? 1 : 0);
  cats_mpeg_audio__put(&w, 2, mode ? 2 : 0);
  cats_mpeg_audio__put(&w, 4, 0);
  if (o->crc)cats_mpeg_audio__put(&w, 16, 0);
  cats_mpeg_audio__put(&w, ver == 3 ? 9 : 8, back);
  cats_mpeg_audio__put(&w, ver == 3 ? (ch == 1 ? 5 : 3) : ch, 0);
  if (ver == 3)cats_mpeg_audio__put(&w, 4 * ch, 0);
  for (unsigned i = 0; i < units; i++) {
    cats_mpeg_audio__mp3_scaled *s = best + i;
    cats_mpeg_audio__mp3_choice *p = &s->p;
    cats_mpeg_audio__granule *g = &p->g;
    st.nonzero_coefficients += g->nz;
    cats_mpeg_audio__put(&w, 12, cats_mpeg_audio__mp3_total(s));
    cats_mpeg_audio__put(&w, 9, g->big);
    cats_mpeg_audio__put(&w, 8, g->gain);
    cats_mpeg_audio__put(&w, ver == 3 ? 4 : 9, s->compress);
    cats_mpeg_audio__put(&w, 1, blocks[i] != 0);
    if (blocks[i]) {
      cats_mpeg_audio__put(&w, 2, blocks[i]);
      cats_mpeg_audio__put(&w, 1, 0);
      for (unsigned j = 0; j < 2; j++) {
        cats_mpeg_audio__put(&w, 5, g->book[j]);
        rep.adaptive.book_regions[g->book[j]]++;
      }
      cats_mpeg_audio__put(&w, 9, 0);
    } else {
      for (unsigned j = 0; j < 3; j++) {
        cats_mpeg_audio__put(&w, 5, g->book[j]);
        rep.adaptive.book_regions[g->book[j]]++;
      }
      cats_mpeg_audio__put(&w, 4, p->r0);
      cats_mpeg_audio__put(&w, 3, p->r1);
    }
    if (ver == 3)cats_mpeg_audio__put(&w, 1, 0);
    cats_mpeg_audio__put(&w, 1, s->scale);
    cats_mpeg_audio__put(&w, 1, p->quad);
    rep.adaptive.count1_granules[p->quad]++;
    if (s->sf_bits) {
      rep.scalefactor_granules++;
      rep.scalefactor_bits += s->sf_bits;
    }
  }
  if (w.bad || w.bit != (size_t)overhead * 8)return -1;
  if (o->crc) {
    unsigned crc = cats_mpeg_audio__crc16(data + at, 16, 16, 65535);
    crc = cats_mpeg_audio__crc16(data + at, 48, side * 8, crc);
    data[at + 4] = (uint8_t)(crc >> 8);
    data[at + 5] = (uint8_t)crc;
    rep.adaptive.crc_frames++;
  }
  cats_mpeg_audio__bw payload = {logical + start, 0, (size_t)(slot + back) * 8, 0};
  for (unsigned i = 0; i < units; i++) {
    size_t before = payload.bit;
    cats_mpeg_audio__mp3_write_scaled(&payload, best + i);
    if (payload.bad || payload.bit - before != cats_mpeg_audio__mp3_total(best + i))return -1;
  }
  cursor = start + (payload.bit + 7) / 8;
  slots += slot;
  at += len;
  rep.bitrate_frames[bi]++;
  if (back)rep.reservoir_frames++;
  if (bits > slot * 8)rep.borrowed_frames++;
  if (back > rep.max_back)rep.max_back = back;
  if (mode)rep.adaptive.ms_frames++;
  else rep.adaptive.lr_frames++;
  rep.energy += energy;
  rep.spectral_sse += selected;
  if (o->min_bitrate && selected <= energy * target)rep.target_met_frames++;
  s->at = at;
  s->slots = slots;
  s->cursor = cursor;
  s->acc = acc;
  s->stats = st;
  s->report = rep;
  s->coded_frames++;
  s->stats.frames = (size_t)s->coded_frames;
  s->report.adaptive.selected_sse = s->report.spectral_sse;
  m->coded = 1;
  m->main_data_begin = back;
  m->bitrate = (unsigned)(((uint64_t)lengths[bi] * c->sample_rate + remainders[bi]) / (72u * ng));
  memcpy(s->prev, s->pending, scalar * sizeof *view);
  memset(s->pending, 0, scalar * sizeof *view);
  if (next_count)memcpy(s->pending, pcm, (size_t)next_count * ch * sizeof *view);
  return 0;
}
/* Success can return zero bytes or several complete frames. On EOF drain
 * with NULL,0,1 until final_packet. No Xing tag; exact trim is in metadata.
 * All errors leave state, output and metadata unchanged. */
static inline int cats_mpeg_audio_mp3_stream_push_f64_v1730(cats_mpeg_audio_mp3_stream_v1641 *s, const double *pcm, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_mp3_stream_packet_v1641 *meta)
{
  if (!s || !s->ready || s->done || !out || !meta || end > 1 || frames > s->fs || (frames && !pcm) || (!end && frames != s->fs) || (s->eof && (!end || frames)) || s->source_frames > UINT64_MAX - 4096 - frames || s->coded_frames >= SIZE_MAX / 8192 || s->total_bytes > SIZE_MAX - CATS_MP3_STREAM_MAX_OUTPUT_V1641)return -1;
  if (!s->source_frames && !frames)return -1;
  if (s->cfg.codec.channels < 1 || s->cfg.codec.channels > 2 || s->fs > 1152)return -1;
  for (size_t i = 0; i < (size_t)frames * s->cfg.codec.channels; i++)if (!(pcm[i] >= -1.0 && pcm[i] <= 1.0))return -1;
  cats_mpeg_audio_mp3_stream_v1641 t = *s;
  cats_mpeg_audio_mp3_stream_packet_v1641 m;
  memset(&m, 0, sizeof m);
  m.consumed_frames = frames;
  t.source_frames += frames;
  t.eof |= end;
  uint64_t total = t.eof ? (t.source_frames + 1057 + t.fs - 1) / t.fs : 0;
  if (t.eof && total < 2)total = 2;
  if (!t.held) {
    memcpy(t.pending, pcm, (size_t)frames * t.cfg.codec.channels * sizeof *pcm);
    t.held = 1;
  } else if (cats_mpeg_audio__mp3_stream_code_v1730(&t, pcm, frames, total, &m))return -1;
  t.done = t.eof && t.coded_frames == total;
  unsigned limit = t.ver == 3 ? 511 : 255;
  if (limit > t.cfg.options.reservoir_bytes)limit = t.cfg.options.reservoir_bytes;
  size_t safe = t.done ? t.slots : (t.slots > limit ? t.slots - limit : 0);
  if (safe < t.cursor)safe = t.cursor;
  size_t p = 0, z = 0;
  while (p < t.at) {
    cats_mpeg_audio_mp3_info a;
    if (cats_mpeg_audio_mp3_header(t.physical + p, t.at - p, &a) || a.frame_bytes > t.at - p || a.frame_bytes < t.overhead)return -1;
    size_t k = a.frame_bytes - t.overhead;
    if (k > safe - z)break;
    memcpy(t.physical + p + t.overhead, t.logical + z, k);
    p += a.frame_bytes;
    z += k;
    m.emitted++;
  }
  if (p > cap)return -3;
  if (t.done && (p != t.at || z != t.slots))return -1;
  if (p) {
    memcpy(out, t.physical, p);
    memmove(t.physical, t.physical + p, t.at - p);
    memmove(t.logical, t.logical + z, t.slots - z);
    t.at -= p;
    t.slots -= z;
    t.cursor = t.cursor > z ? t.cursor - z : 0;
  }
  t.emitted_frames += m.emitted;
  t.total_bytes += p;
  t.stats.bytes = (size_t)t.total_bytes;
  m.bytes = p;
  m.total_source_frames = t.source_frames;
  m.total_coded_frames = t.coded_frames;
  m.total_emitted_frames = t.emitted_frames;
  m.total_bytes = t.total_bytes;
  m.priming_samples = 1057;
  m.final_packet = t.done;
  m.abr_credit = t.abr_credit;
  if (t.done) {
    m.end_padding = (unsigned)(total * t.fs - t.source_frames - 1057);
    t.stats.end_padding = m.end_padding;
  }
  *s = t;
  *meta = m;
  return 0;
}

/* v1642: bounded, native MPEG Audio Layer I/II streaming encoder (MPL-2.0).
 * One PCM block per push, 480 prior source samples retained. Adaptive mode
 * holds only the first coded frame's five candidates for demux startup sync.
 * No heap allocation, no external SDK. All rejected calls are transactional.
 */
#define CATS_MPEG_AUDIO_L12_STREAM_MAX_FRAME_V1642 2048u
#define CATS_MPEG_AUDIO_L12_STREAM_MAX_OUTPUT_V1642 4096u
#define CATS_MPEG_AUDIO_L12_STREAM_ADAPTIVE_V1642 99u
typedef struct {
  cats_mpeg_audio_config codec;
  unsigned layer, mode, crc;
} cats_mpeg_audio_l12_stream_config_v1642;
typedef struct {
  cats_mpeg_audio_l12_stream_config_v1642 cfg;
  cats_mpeg_audio__l12_layout_v1642 layout;
  cats_mpeg_audio__tables tables;
  double sf[63];
  double history[480 * 2];
  uint8_t startup[5][CATS_MPEG_AUDIO_L12_STREAM_MAX_FRAME_V1642];
  cats_mpeg_audio__frame_measure first[5];
  uint64_t source_frames, coded_frames, emitted_frames, total_bytes, nonzero_coefficients, mode_frames[5];
  double selected_sse, independent_sse;
  unsigned clock, startup_len, initialized, eof, done;
} cats_mpeg_audio_l12_stream_v1642;
typedef struct {
  size_t bytes;
  unsigned consumed, encoded, emitted, final_packet, priming_samples, end_padding;
  uint64_t total_source_frames, total_coded_frames, total_emitted_frames, total_bytes;
} cats_mpeg_audio_l12_stream_packet_v1642;
static inline unsigned cats_mpeg_audio__l12_stream_candidates_v1642(const cats_mpeg_audio_l12_stream_config_v1642 *c)
{
  return c->mode == 99 && c->codec.channels == 2 && !(c->layer == 1 && c->crc) ? 5u : 1u;
}
static inline unsigned cats_mpeg_audio__l12_stream_bound_v1642(const cats_mpeg_audio_l12_stream_config_v1642 *c, unsigned i)
{
  return c->mode == 99 ? 4 * i : c->mode;
}
static inline int cats_mpeg_audio__l12_stream_layout_v1642(const cats_mpeg_audio_l12_stream_config_v1642 *c, cats_mpeg_audio__l12_layout_v1642 *l)
{
  if (!c || c->crc > 1 || cats_mpeg_audio__l12_layout_init_v1642(&c->codec, c->layer, l))return -1;
  if (c->mode != 99 && (c->mode > 16 || c->mode % 4 || (c->mode && c->codec.channels != 2)))return -1;
  /* Match the batch adaptive restriction for protected Layer I. Explicit
   * protected joint mode is retained in the batch API, not this profile. */
  if (c->layer == 1 && c->crc && c->mode && c->mode != 99)return -1;
  if ((l->base + 1) * l->unit > CATS_MPEG_AUDIO_L12_STREAM_MAX_FRAME_V1642 ||
      cats_mpeg_audio__l12_fixed_v1642(l, cats_mpeg_audio__l12_stream_bound_v1642(c, 0), c->crc) > 8 * l->base * l->unit)return -1;
  return 0;
}
static inline int cats_mpeg_audio_l12_stream_init_v1642(cats_mpeg_audio_l12_stream_v1642 *s, const cats_mpeg_audio_l12_stream_config_v1642 *c)
{
  cats_mpeg_audio__l12_layout_v1642 l;
  if (!s || cats_mpeg_audio__l12_stream_layout_v1642(c, &l))return -1;
  cats_mpeg_audio_l12_stream_v1642 t;
  memset(&t, 0, sizeof t);
  t.cfg = *c;
  t.layout = l;
  cats_mpeg_audio__init(&t.tables);
  for (unsigned i = 0; i < 63; i++)t.sf[i] = 2 * pow(2.0, -(double)i / 3.0);
  t.initialized = 1;
  *s = t;
  return 0;
}
static inline unsigned cats_mpeg_audio_l12_stream_input_capacity_v1642(const cats_mpeg_audio_l12_stream_v1642 *s)
{
  return s && s->initialized && !s->eof && !s->done ? s->layout.fs : 0;
}
static inline int cats_mpeg_audio_l12_stream_set_bitrate_v1642(cats_mpeg_audio_l12_stream_v1642 *s, unsigned bitrate)
{
  if (!s || !s->initialized || s->eof || s->done)return -1;
  cats_mpeg_audio_l12_stream_config_v1642 c = s->cfg;
  cats_mpeg_audio__l12_layout_v1642 l;
  c.codec.bitrate = bitrate;
  if (cats_mpeg_audio__l12_stream_layout_v1642(&c, &l))return -1;
  s->cfg = c;
  s->layout = l;
  return 0;
}
static inline void cats_mpeg_audio__l12_stream_record_v1642(cats_mpeg_audio_l12_stream_v1642 *s, unsigned candidate, const cats_mpeg_audio__frame_measure *m, const cats_mpeg_audio__frame_measure *independent)
{
  s->mode_frames[cats_mpeg_audio__l12_stream_bound_v1642(&s->cfg, candidate) / 4]++;
  s->nonzero_coefficients += m->nz;
  s->selected_sse += m->error;
  if (s->cfg.mode == 99 || s->cfg.mode == 0)s->independent_sse += independent->error;
}
static inline int cats_mpeg_audio_l12_stream_push_f64_v1730(cats_mpeg_audio_l12_stream_v1642 *s, const double *pcm, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_l12_stream_packet_v1642 *meta)
{
  if (!s || !s->initialized || s->done || !out || !meta || end > 1 || frames > s->layout.fs || (!pcm && frames) ||
      (s->eof && (frames || !end)) || (!end && frames != s->layout.fs) || (!s->source_frames && !frames) ||
      s->source_frames > UINT64_MAX - 4096 - frames || s->total_bytes > UINT64_MAX - CATS_MPEG_AUDIO_L12_STREAM_MAX_OUTPUT_V1642 || s->nonzero_coefficients > UINT64_MAX - 4608)return -1;
  if (s->layout.ch < 1 || s->layout.ch > 2 || s->layout.fs > 1152)return -1;
  for (size_t i = 0; i < (size_t)frames * s->layout.ch; i++)if (!(pcm[i] >= -1.0 && pcm[i] <= 1.0))return -1;
  cats_mpeg_audio_l12_stream_v1642 t = *s;
  cats_mpeg_audio_l12_stream_packet_v1642 m;
  memset(&m, 0, sizeof m);
  unsigned fs = t.layout.fs, ch = t.layout.ch, count = cats_mpeg_audio__l12_stream_candidates_v1642(&t.cfg);
  t.source_frames += frames;
  t.eof |= end;
  uint64_t total = t.eof ? (t.source_frames + 481 + fs - 1) / fs : 0;
  if (t.eof && t.coded_frames >= total)return -1;
  double view[(480 + 1152) * 2];
  memcpy(view, t.history, 480 * ch * sizeof *view);
  memset(view + 480 * ch, 0, fs * ch * sizeof *view);
  if (frames)memcpy(view + 480 * ch, pcm, frames * ch * sizeof *view);
  memcpy(t.history, view + fs * ch, 480 * ch * sizeof *view);
  t.clock += t.layout.rem;
  unsigned pad = t.clock >= t.cfg.codec.sample_rate;
  if (pad)t.clock -= t.cfg.codec.sample_rate;
  unsigned len = (t.layout.base + pad) * t.layout.unit;
  uint8_t candidate[5][CATS_MPEG_AUDIO_L12_STREAM_MAX_FRAME_V1642], result[CATS_MPEG_AUDIO_L12_STREAM_MAX_OUTPUT_V1642];
  cats_mpeg_audio__frame_measure measure[5];
  unsigned best = 0;
  for (unsigned i = 0; i < count; i++) {
    if (cats_mpeg_audio__l12_frame_v1730(&t.layout, &t.tables, t.sf, view, 1, 480 + fs, 480, cats_mpeg_audio__l12_stream_bound_v1642(&t.cfg, i), t.cfg.crc, pad, candidate[i], &measure[i]))return -1;
    double e = measure[i].error + (t.startup_len ? t.first[i].error : 0), b = measure[best].error + (t.startup_len ? t.first[best].error : 0);
    if (e < b)best = i;
  }
  t.coded_frames++;
  t.done = t.eof && t.coded_frames == total;
  m.encoded = 1;
  m.consumed = frames;
  if (count > 1 && t.coded_frames == 1 && !t.done) {
    t.startup_len = len;
    for (unsigned i = 0; i < count; i++) {
      memcpy(t.startup[i], candidate[i], len);
      t.first[i] = measure[i];
    }
  } else {
    if (t.startup_len) {
      memcpy(result, t.startup[best], t.startup_len);
      m.bytes = t.startup_len;
      m.emitted = 1;
      cats_mpeg_audio__l12_stream_record_v1642(&t, best, &t.first[best], &t.first[0]);
      t.startup_len = 0;
    }
    memcpy(result + m.bytes, candidate[best], len);
    m.bytes += len;
    m.emitted++;
    cats_mpeg_audio__l12_stream_record_v1642(&t, best, &measure[best], &measure[0]);
  }
  if (m.bytes > cap)return -3;
  t.emitted_frames += m.emitted;
  t.total_bytes += m.bytes;
  m.total_source_frames = t.source_frames;
  m.total_coded_frames = t.coded_frames;
  m.total_emitted_frames = t.emitted_frames;
  m.total_bytes = t.total_bytes;
  m.priming_samples = 481;
  m.final_packet = t.done;
  if (t.done)m.end_padding = (unsigned)(total * fs - t.source_frames - 481);
  if (m.bytes)memcpy(out, result, m.bytes);
  *s = t;
  *meta = m;
  return 0;
}

/* v1730 precision streaming: normalized IEEE float/double or signed right-
 * aligned integer PCM in int32_t storage. Reject nonfinite/out-of-range
 * samples before encoding. The existing PCM16 calls use the same core.
 * Input/output/state/metadata must be disjoint, and clients must recompile. */
static inline int cats_mpeg_audio__pcm_depth_v1730(const int32_t *pcm, size_t n, unsigned bits, double *out)
{
  if ((bits != 16 && bits != 20 && bits != 24 && bits != 32) || (n && !pcm))return -1;
  int64_t scale = INT64_C(1) << (bits - 1);
  for (size_t i = 0; i < n; i++) {
    if (pcm[i] < -scale || pcm[i] >= scale)return -1;
    out[i] = (double)pcm[i] / (double)scale;
  }
  return 0;
}
static inline int cats_mpeg_audio_mp3_stream_push_v1641(cats_mpeg_audio_mp3_stream_v1641 *s, const int16_t *pcm, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_mp3_stream_packet_v1641 *meta)
{
  if (!s || !s->ready || s->cfg.codec.channels < 1 || s->cfg.codec.channels > 2 || s->fs > 1152 || frames > s->fs || (frames && !pcm))return -1;
  double v[2304];
  size_t n = (size_t)frames * s->cfg.codec.channels;
  for (size_t i = 0; i < n; i++)v[i] = pcm[i] / 32768.0;
  return cats_mpeg_audio_mp3_stream_push_f64_v1730(s, frames ? v : NULL, frames, end, out, cap, meta);
}
static inline int cats_mpeg_audio_mp3_stream_push_f32_v1730(cats_mpeg_audio_mp3_stream_v1641 *s, const float *pcm, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_mp3_stream_packet_v1641 *meta)
{
  if (!s || !s->ready || s->cfg.codec.channels < 1 || s->cfg.codec.channels > 2 || s->fs > 1152 || frames > s->fs || (frames && !pcm))return -1;
  double v[2304];
  size_t n = (size_t)frames * s->cfg.codec.channels;
  for (size_t i = 0; i < n; i++)v[i] = (double)pcm[i];
  return cats_mpeg_audio_mp3_stream_push_f64_v1730(s, frames ? v : NULL, frames, end, out, cap, meta);
}
static inline int cats_mpeg_audio_mp3_stream_push_depth_v1730(cats_mpeg_audio_mp3_stream_v1641 *s, const int32_t *pcm, unsigned bits, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_mp3_stream_packet_v1641 *meta)
{
  if (!s || !s->ready || s->cfg.codec.channels < 1 || s->cfg.codec.channels > 2 || s->fs > 1152 || frames > s->fs || (frames && !pcm))return -1;
  double v[2304];
  size_t n = (size_t)frames * s->cfg.codec.channels;
  if (cats_mpeg_audio__pcm_depth_v1730(pcm, n, bits, v))return -1;
  return cats_mpeg_audio_mp3_stream_push_f64_v1730(s, frames ? v : NULL, frames, end, out, cap, meta);
}
static inline int cats_mpeg_audio_l12_stream_push_v1642(cats_mpeg_audio_l12_stream_v1642 *s, const int16_t *pcm, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_l12_stream_packet_v1642 *meta)
{
  if (!s || !s->initialized || s->layout.ch < 1 || s->layout.ch > 2 || s->layout.fs > 1152 || frames > s->layout.fs || (frames && !pcm))return -1;
  double v[2304];
  size_t n = (size_t)frames * s->layout.ch;
  for (size_t i = 0; i < n; i++)v[i] = pcm[i] / 32768.0;
  return cats_mpeg_audio_l12_stream_push_f64_v1730(s, frames ? v : NULL, frames, end, out, cap, meta);
}
static inline int cats_mpeg_audio_l12_stream_push_f32_v1730(cats_mpeg_audio_l12_stream_v1642 *s, const float *pcm, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_l12_stream_packet_v1642 *meta)
{
  if (!s || !s->initialized || s->layout.ch < 1 || s->layout.ch > 2 || s->layout.fs > 1152 || frames > s->layout.fs || (frames && !pcm))return -1;
  double v[2304];
  size_t n = (size_t)frames * s->layout.ch;
  for (size_t i = 0; i < n; i++)v[i] = (double)pcm[i];
  return cats_mpeg_audio_l12_stream_push_f64_v1730(s, frames ? v : NULL, frames, end, out, cap, meta);
}
static inline int cats_mpeg_audio_l12_stream_push_depth_v1730(cats_mpeg_audio_l12_stream_v1642 *s, const int32_t *pcm, unsigned bits, unsigned frames, unsigned end, uint8_t *out, size_t cap, cats_mpeg_audio_l12_stream_packet_v1642 *meta)
{
  if (!s || !s->initialized || s->layout.ch < 1 || s->layout.ch > 2 || s->layout.fs > 1152 || frames > s->layout.fs || (frames && !pcm))return -1;
  double v[2304];
  size_t n = (size_t)frames * s->layout.ch;
  if (cats_mpeg_audio__pcm_depth_v1730(pcm, n, bits, v))return -1;
  return cats_mpeg_audio_l12_stream_push_f64_v1730(s, frames ? v : NULL, frames, end, out, cap, meta);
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
#ifndef CATS_MPEG_AUDIO_API_V1
#define CATS_MPEG_AUDIO_API_V1

/* Decode MPEG Layers I–III into native float samples. */
/* MP3 frames wrapped in RIFF (RMP3, or WAVE with an MPEG format tag), optionally after an ID3v2 tag:
 * point at the "data" chunk.  Returns 1 and updates *d / *n if a wrapper was found, 0 otherwise. */
static inline int cats_mpeg_audio__unwrap(const uint8_t **d, size_t *n)
{
  const uint8_t *p = *d;
  size_t len = *n, at = 0;
  if (len >= 10 && !memcmp(p, "ID3", 3))
    at = 10 + (((size_t)p[6] << 21) | ((size_t)p[7] << 14) | ((size_t)p[8] << 7) | p[9]);
  if (at > len || len - at < 20 || memcmp(p + at, "RIFF", 4) || (memcmp(p + at + 8, "RMP3", 4) && memcmp(p + at + 8, "WAVE", 4)))
    return 0;
  at += 12;
  while (len - at >= 8) {
    size_t cl = (size_t)p[at + 4] | ((size_t)p[at + 5] << 8) | ((size_t)p[at + 6] << 16) | ((size_t)p[at + 7] << 24);
    if (!memcmp(p + at, "data", 4)) {
      at += 8;
      if (cl > len - at)
        cl = len - at;
      *d = p + at;
      *n = cl;
      return 1;
    }
    if (cl > len - at - 8)
      return 0;
    at += 8 + cl + (cl & 1);
  }
  return 0;
}
/* Length of the MPEG audio frame (Layer I/II/III) whose header is at p, 0 if p is not a valid header.
 * *sig receives the fields that must stay equal between frames of one stream. */
static inline size_t cats_mpeg_audio__frame_len(const uint8_t *p, unsigned *sig)
{
  static const int t1[3][16] = {{0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0},
                                {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0},
                                {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0}};
  static const int t2[3][16] = {{0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0},
                                {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0},
                                {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}};
  static const int sr1[4] = {44100, 48000, 32000, 0};
  unsigned ver, lay, bi, si, pad;
  int br, sr;
  if (p[0] != 0xff || (p[1] & 0xe0) != 0xe0)
    return 0;
  ver = (p[1] >> 3) & 3;
  lay = (p[1] >> 1) & 3;
  bi = p[2] >> 4;
  si = (p[2] >> 2) & 3;
  pad = (p[2] >> 1) & 1;
  if (ver == 1 || !lay || !bi || bi == 15 || si == 3)
    return 0;
  br = (ver == 3 ? t1 : t2)[3 - lay][bi] * 1000;
  sr = sr1[si] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
  if (sig)
    *sig = ver | (lay << 2) | (si << 4) | ((p[3] >> 6) == 3 ? 64u : 0);
  if (lay == 3)
    return (size_t)((12 * br / sr + pad) * 4);
  return (size_t)((lay == 2 || ver == 3 ? 144 : 72) * br / sr + pad);
}

/* Skip ID3 tags, zero padding and other junk in front of the audio: advance *d to the first offset where
 * four frame headers chain with one format.  Returns 1 when *d moved. */
static inline int cats_mpeg_audio__sync(const uint8_t **d, size_t *n)
{
  const uint8_t *p = *d;
  size_t len = *n, o = 0;
  while (len - o >= 10 && !memcmp(p + o, "ID3", 3)) {
    size_t t = 10 + (((size_t)p[o + 6] << 21) | ((size_t)p[o + 7] << 14) | ((size_t)p[o + 8] << 7) | p[o + 9]);
    if (t > len - o)
      break;
    o += t;
  }
  for (; o + 4 <= len; o++) {
    unsigned sig0, sig;
    size_t fl = cats_mpeg_audio__frame_len(p + o, &sig0), at = o;
    int k = 0;
    if (p[o] != 0xff)
      continue;
    while (fl && k < 4 && at + fl + 4 <= len) {
      k++;
      at += fl;
      fl = cats_mpeg_audio__frame_len(p + at, &sig);
      if (fl && sig != sig0)
        fl = 0;
    }
    if (k >= 4 || (k >= 1 && at + fl + 4 > len && fl)) {
      if (o) {
        *d = p + o;
        *n = len - o;
        return 1;
      }
      return 0;
    }
  }
  return 0;
}

/* Decode MPEG Layers I-III into interleaved double samples (nominal +-1.0): the decoder's own precision. */
static inline int cats_mpeg_audio_decode_f64(const uint8_t *src, size_t n,
    size_t max_values, int gapless, double **out, size_t *values, unsigned *rate, unsigned *channels)
{
  if (!src || !out || !values || !rate || !channels)
    return CATS_ERR_ARG;
  *out = NULL;
  *values = 0;
  cats_mpeg_audio__unwrap(&src, &n);
  cats_mpeg_audio__sync(&src, &n);
  int tagged = n >= 10 && !memcmp(src, "ID3", 3);
  if (!tagged && (n < 4 || src[0] != 0xFF || (src[1] & 0xE0) != 0xE0 ||
                  !((src[1] >> 1) & 3) || ((src[1] >> 3) & 3) == 1))
    return CATS_ERR_FORMAT;

  cats_mpeg_audio_mp3_info mp3;
  int rc = gapless ? cats_mpeg_audio_mp3_decode_gapless(src, n, max_values, out, values, &mp3, NULL) : -1;
  if (rc)
    rc = cats_mpeg_audio_mp3_decode(src, n, max_values, out, values, &mp3);
  if (!rc) {
    *rate = mp3.rate;
    *channels = mp3.channels;
    return CATS_OK;
  }

  cats_mpeg_audio_l12_info l12;
  if (cats_mpeg_audio_l12_decode(src, n, max_values, out, values, &l12))
    return CATS_ERR_DECODE;
  *rate = l12.rate;
  *channels = l12.channels;
  return CATS_OK;
}

/* float32 flavour: rounded from the double result */
static inline int cats_mpeg_audio_decode_float(const uint8_t *src, size_t n,
    size_t max_values, int gapless, float **out, size_t *values, unsigned *rate, unsigned *channels)
{
  double *d = NULL;
  size_t v = 0;
  int rc;
  if (!out || !values)
    return CATS_ERR_ARG;
  rc = cats_mpeg_audio_decode_f64(src, n, max_values, gapless, &d, &v, rate, channels);
  if (rc)
    return rc;
  float *f = (float *)malloc(v * sizeof(float) + 4);
  if (!f) {
    free(d);
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < v; i++)
    f[i] = (float)d[i];
  free(d);
  *out = f;
  *values = v;
  return CATS_OK;
}

static inline int16_t cats_mpeg_audio_float_to_s16(float sample)
{
  double rounded = floor((double)sample * 32768.0 + 0.5);
  return (int16_t)(rounded > 32767 ? 32767 : rounded < -32768 ? -32768 : rounded);
}

/* MPEG-1/2 audio Layer III, II and I (ID3 tags skipped; LAME/Xing delay trimmed when present). */
static inline int cats_mpeg_audio_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  if (!src || !out)
    return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  float *pcm;
  size_t values;
  unsigned rate, channels;
  int rc = cats_mpeg_audio_decode_float(src, n, (size_t)1 << 28, 1, &pcm, &values, &rate, &channels);
  if (rc)
    return rc;
  out->pcm = (int32_t *)malloc(values * sizeof(int32_t) + 4);
  if (!out->pcm) {
    free(pcm);
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < values; i++)
    out->pcm[i] = cats_mpeg_audio_float_to_s16(pcm[i]);
  free(pcm);
  out->frames = values / channels;
  out->channels = channels;
  out->sample_rate = rate;
  out->bits = 16;
  return CATS_OK;
}

/* Same decode, but 24 significant bits (au.bits == 24): the decoder's float result is kept to
 * 1/2^23 instead of being rounded to 16 bits, for float / 24-bit / DSD back ends. */
static inline int cats_mpeg_audio_audio_decode24(const uint8_t *src, size_t n, cats_audio *out)
{
  double *pcm;
  size_t values;
  unsigned rate, channels;
  int rc;
  if (!src || !out)
    return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  rc = cats_mpeg_audio_decode_f64(src, n, (size_t)1 << 28, 1, &pcm, &values, &rate, &channels);
  if (rc)
    return rc;
  out->pcm = (int32_t *)malloc(values * sizeof(int32_t) + 4);
  if (!out->pcm) {
    free(pcm);
    return CATS_ERR_NOMEM;
  }
  for (size_t i = 0; i < values; i++) {
    double v = pcm[i] * ldexp(1.0, CATS_MP3_PCM_BITS - 1);
    out->pcm[i] = (int32_t)(v >= ldexp(1.0, CATS_MP3_PCM_BITS - 1) - 1.0 ? ldexp(1.0, CATS_MP3_PCM_BITS - 1) - 1.0 : v <= -ldexp(1.0, CATS_MP3_PCM_BITS - 1) ? -ldexp(1.0, CATS_MP3_PCM_BITS - 1) : floor(v + 0.5));
  }
  free(pcm);
  out->frames = values / channels;
  out->channels = channels;
  out->sample_rate = rate;
  out->bits = CATS_MP3_PCM_BITS;
  return CATS_OK;
}

/* Decode a run of whole Layer III frames that starts mid-stream: the bit reservoir is taken as full of zeros,
 * so the first frames (which refer to data before the slice) are garbage.  Up to `tolerate` leading frames may
 * fail to decode (they become silence, their bytes still feed the reservoir); the caller discards them. */
/* Decode one frame with a persistent decoder.  While *tolerate is set a frame that fails (unreachable bit
 * reservoir after a seek) becomes silence but still feeds the reservoir; the first good frame clears it. */
static inline int cats_mpeg_audio__mp3_step(cats_mpeg_audio_mp3_decoder *s, const uint8_t *p, const cats_mpeg_audio_mp3_info *hp,
                                            double *pcm, size_t cap, size_t *wp, size_t *tolerate)
{
  const cats_mpeg_audio_mp3_info h = *hp;
  size_t w = 0;
  if (cats_mpeg_audio_mp3_decode_frame(s, p, h.frame_bytes, pcm, cap, &w, NULL)) {
    size_t payload, len, keep;
    if (!*tolerate)
      return -1;
    (*tolerate)--;
    w = (size_t)h.frame_samples * h.channels;
    if (w > cap)
      return -1;
    memset(pcm, 0, w * sizeof(double));
    payload = 4 + 2 * h.crc + (h.version == 3 ? (h.channels == 1 ? 17 : 32) : (h.channels == 1 ? 9 : 17));
    len = h.frame_bytes - payload;
    keep = s->reservoir_bytes;
    if (keep > 511 - (len < 511 ? len : 511))
      keep = 511 - (len < 511 ? len : 511);
    if (len >= 511) {
      memcpy(s->reservoir, p + h.frame_bytes - 511, 511);
      s->reservoir_bytes = 511;
    } else {
      memmove(s->reservoir, s->reservoir + s->reservoir_bytes - keep, keep);
      memcpy(s->reservoir + keep, p + payload, len);
      s->reservoir_bytes = keep + len;
    }
  } else if (*tolerate) {
    *tolerate = 0;
  }
  *wp = w;
  return 0;
}
static inline int cats_mpeg_audio__mp3_decode_slice(const uint8_t *data, size_t bytes, size_t tolerate, double **out, size_t *values, unsigned *channels)
{
  cats_mpeg_audio_mp3_info h;
  cats_mpeg_audio_mp3_decoder *s;
  double *pcm;
  size_t at = 0, n = 0, pos = 0;
  while (at < bytes) {
    if (cats_mpeg_audio_mp3_header(data + at, bytes - at, &h) || h.frame_bytes > bytes - at)
      return -1;
    n += (size_t)h.frame_samples * h.channels;
    *channels = h.channels;
    at += h.frame_bytes;
  }
  if (!n)
    return -1;
  pcm = (double *)malloc(n * sizeof(double));
  s = (cats_mpeg_audio_mp3_decoder *)malloc(sizeof *s);
  if (!pcm || !s) {
    free(pcm);
    free(s);
    return -2;
  }
  cats_mpeg_audio_mp3_decoder_init(s);
  s->reservoir_bytes = sizeof s->reservoir;
  memset(s->reservoir, 0, sizeof s->reservoir);
  for (at = 0; at < bytes;) {
    size_t w = 0;
    if (cats_mpeg_audio_mp3_header(data + at, bytes - at, &h)) {
      free(s);
      free(pcm);
      return -1;
    }
    if (cats_mpeg_audio__mp3_step(s, data + at, &h, pcm + pos, n - pos, &w, &tolerate)) {
      free(s);
      free(pcm);
      return -1;
    }
    pos += w;
    at += h.frame_bytes;
  }
  free(s);
  *out = pcm;
  *values = n;
  return 0;
}

/* ---- Streaming decode of MP3 (Layer III): read what you need, seek anywhere ----
 *   cats_mp3_stream *s = cats_mp3_stream_open(data, size, &info);   // borrows data; info: channels/rate/bits(24)/frames
 *   n = cats_mp3_stream_read(s, 4096, buf);  cats_mp3_stream_seek(s, frame);  cats_mp3_stream_close(s);
 * Output is bit exact with cats_mpeg_audio_audio_decode24.  The file is indexed once at open (frame walk,
 * ~0.1 s per 10 MB); pieces of ~0.25 s are decoded on demand, starting far enough back that the bit reservoir is full.  Returns NULL for non Layer III. */
typedef struct cats_mp3_stream {
  const uint8_t *src;
  size_t n, *foff, nfr;
  unsigned spf, channels, rate;
  uint64_t total, end, trim, pos, wpos;   /* positions are in decoder timeline; trim/end = gapless (LAME) start and end */
  double *win;   /* decoded frame, nominal +-1.0 */
  size_t winframes;
  cats_mpeg_audio_mp3_decoder *dec;   /* persistent decoder: sequential reads decode one frame at a time */
  size_t dec_next;                    /* frame index the decoder expects next */
} cats_mp3_stream;
static inline void cats_mp3_stream_close(cats_mp3_stream *s)
{
  if (s) {
    free(s->foff);
    free(s->win);
    free(s->dec);
    free(s);
  }
}
static inline cats_mp3_stream *cats_mp3_stream_open(const uint8_t *d, size_t n, cats_audio *info)
{
  static const int br1[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
  static const int br2[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
  static const int sr1[4] = {44100, 48000, 32000, 0};
  cats_mp3_stream *s;
  size_t o = 0, cap = 4096, cnt = 0, *fo;
  unsigned want_sr = 0, want_ch = 0, mpeg = 0;
  if (!d || n < 64)
    return NULL;
  cats_mpeg_audio__unwrap(&d, &n);
  cats_mpeg_audio__sync(&d, &n);
  if (!memcmp(d, "ID3", 3))
    o = 10 + (((size_t)d[6] << 21) | ((size_t)d[7] << 14) | ((size_t)d[8] << 7) | d[9]);
  fo = (size_t *)malloc(cap * sizeof *fo);
  if (!fo)
    return NULL;
  while (o + 4 <= n) {
    unsigned ver, lay, bi, si, pad, ch;
    int br, sr;
    size_t fl;
    if (d[o] != 0xff || (d[o + 1] & 0xe0) != 0xe0)
      break;
    ver = (d[o + 1] >> 3) & 3;
    lay = (d[o + 1] >> 1) & 3;
    bi = d[o + 2] >> 4;
    si = (d[o + 2] >> 2) & 3;
    pad = (d[o + 2] >> 1) & 1;
    ch = (d[o + 3] >> 6) == 3 ? 1 : 2;
    if (ver == 1 || lay != 1 || bi == 0 || bi == 15 || si == 3)
      break;
    br = (ver == 3 ? br1 : br2)[bi] * 1000;
    sr = sr1[si] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
    fl = (size_t)((ver == 3 ? 144 : 72) * br / sr) + pad;
    if (!want_sr) {
      want_sr = (unsigned)sr;
      want_ch = ch;
      mpeg = ver;
    } else if ((unsigned)sr != want_sr || ch != want_ch)
      break;
    if (o + fl > n)
      break;
    if (cnt + 2 > cap) {
      size_t *t = (size_t *)realloc(fo, (cap *= 2) * sizeof *fo);
      if (!t) {
        free(fo);
        return NULL;
      }
      fo = t;
    }
    fo[cnt++] = o;
    o += fl;
  }
  if (cnt < 8) {
    free(fo);
    return NULL;
  }
  fo[cnt] = o;
  {  /* a leading Xing/Info frame carries no audio (the decoder skips it) */
    const uint8_t *h = d + fo[0];
    unsigned ver = (h[1] >> 3) & 3, c1 = (h[3] >> 6) == 3;
    unsigned side = ver == 3 ? (c1 ? 17 : 32) : (c1 ? 9 : 17);
    size_t x = 4 + ((h[1] & 1) ? 0 : 2) + side;
    if (fo[1] > fo[0] + x + 4 && (!memcmp(h + x, "Xing", 4) || !memcmp(h + x, "Info", 4))) {
      memmove(fo, fo + 1, cnt * sizeof *fo);
      cnt--;
    }
  }
  s = (cats_mp3_stream *)calloc(1, sizeof *s);
  if (!s) {
    free(fo);
    return NULL;
  }
  s->src = d;
  s->n = n;
  s->foff = fo;
  s->nfr = cnt;
  s->spf = mpeg == 3 ? 1152 : 576;
  s->channels = want_ch;
  s->rate = want_sr;
  s->total = (uint64_t)cnt * s->spf;
  s->end = s->total;
  {  /* LAME/Xing delay and padding, trimmed exactly like cats_mpeg_audio_audio_decode24 */
    cats_mpeg_audio_mp3_gapless_info g;
    if (!cats_mpeg_audio_mp3_gapless_metadata(d, n, &g) && g.valid_delay && (!g.frames || g.frames == cnt) &&
        g.trim_start <= s->total && g.trim_end <= s->total - g.trim_start) {
      s->pos = s->trim = g.trim_start;
      s->end = s->total - g.trim_end;
    }
  }
  if (info) {
    memset(info, 0, sizeof *info);
    info->frames = (size_t)(s->end - s->trim);
    info->channels = s->channels;
    info->sample_rate = s->rate;
    info->bits = CATS_MP3_PCM_BITS;
  }
  return s;
}
static inline int cats_mp3_stream_seek(cats_mp3_stream *s, uint64_t frame)
{
  if (!s)
    return CATS_ERR_ARG;
  s->pos = frame > s->end - s->trim ? s->end : frame + s->trim;
  return CATS_OK;
}
static inline uint64_t cats_mp3_stream_tell(const cats_mp3_stream *s) { return s ? s->pos - s->trim : 0; }
/* Rebuild the reservoir directly from physical main-data bytes. Headers,
 * CRC and side information never count towards main_data_begin. */
static inline void cats_mp3_stream_prime(cats_mp3_stream *s, size_t first)
{
  cats_mpeg_audio_mp3_decoder *dec = s->dec;
  size_t limit = s->spf == 1152 ? 511 : 255;
  size_t at = limit;
  while (first && at) {
    cats_mpeg_audio_mp3_info h;
    size_t end = s->foff[first];
    size_t begin = s->foff[--first];
    if (cats_mpeg_audio_mp3_header(s->src + begin, end - begin, &h) ||
        h.frame_bytes != end - begin) break;
    unsigned side = h.version == 3 ? (h.channels == 1 ? 17 : 32) : (h.channels == 1 ? 9 : 17);
    size_t bytes = h.frame_bytes - 4 - 2 * h.crc - side;
    if (bytes > at) bytes = at;
    at -= bytes;
    memcpy(dec->reservoir + at, s->src + end - bytes, bytes);
  }
  dec->reservoir_bytes = limit - at;
  if (at) memmove(dec->reservoir, dec->reservoir + at, dec->reservoir_bytes);
}
/* Returns frames written (< `frames` only at the end or if the data is damaged). */
/* Read `frames` interleaved double frames (nominal +-1.0, the decoder's own precision); fewer at the end. */
static inline size_t cats_mp3_stream_read_f64(cats_mp3_stream *s, size_t frames, double *out)
{
  size_t done = 0;
  const unsigned ch = s ? s->channels : 0;
  while (s && done < frames && s->pos < s->end) {
    if (!s->winframes || s->pos < s->wpos || s->pos >= s->wpos + s->winframes) {
      /* one frame at a time from a persistent decoder; after a seek it is re-primed from the frames before `a`:
       * restore the reservoir first, then warm up the overlap and synthesis filters for two frames */
      const size_t spf = s->spf, a = (size_t)(s->pos / spf);
      cats_mpeg_audio_mp3_info h;
      size_t f0 = a > 2 ? a - 2 : 0, w = 0, tol = 0;
      if (a >= s->nfr)
        break;
      if (!s->win)
        s->win = (double *)malloc(spf * ch * sizeof(double));
      if (!s->win) break;
      /* Priming and decoding overwrite the old window, even on failure. */
      s->winframes = 0;
      if (!s->dec || s->dec_next != a) {
        if (!s->dec)
          s->dec = (cats_mpeg_audio_mp3_decoder *)malloc(sizeof *s->dec);
        if (!s->dec) {
          break;
        }
        cats_mpeg_audio_mp3_decoder_init(s->dec);
        cats_mp3_stream_prime(s, f0);
        tol = a - f0;
        for (; f0 < a; f0++) {
          if (cats_mpeg_audio_mp3_header(s->src + s->foff[f0], s->foff[f0 + 1] - s->foff[f0], &h) ||
              cats_mpeg_audio__mp3_step(s->dec, s->src + s->foff[f0], &h, s->win, spf * ch, &w, &tol))
            break;
        }
        if (f0 != a) {
          free(s->dec);
          s->dec = NULL;
          break;
        }
      }
      tol = 1;
      if (cats_mpeg_audio_mp3_header(s->src + s->foff[a], s->foff[a + 1] - s->foff[a], &h) || h.channels != ch ||
          cats_mpeg_audio__mp3_step(s->dec, s->src + s->foff[a], &h, s->win, spf * ch, &w, &tol)) {
        break;
      }
      if (w < spf * ch)
        memset(s->win + w, 0, (spf * ch - w) * sizeof(double));
      s->dec_next = a + 1;
      s->wpos = (uint64_t)a * spf;
      s->winframes = spf;
    }
    {
      size_t off = (size_t)(s->pos - s->wpos), take = s->winframes - off;
      if (take > frames - done)
        take = frames - done;
      if (take > s->end - s->pos)
        take = (size_t)(s->end - s->pos);   /* stop at the gapless end */
      memcpy(out + done * ch, s->win + off * ch, take * ch * sizeof(double));
      done += take;
      s->pos += take;
    }
  }
  return done;
}
/* int32 flavour: CATS_MP3_PCM_BITS significant bits (24, or 32 = full-scale int32), rounded and clipped */
static inline size_t cats_mp3_stream_read(cats_mp3_stream *s, size_t frames, int32_t *out)
{
  double t[2304 * 2];
  const unsigned ch = s ? s->channels : 0;
  const double sc = ldexp(1.0, CATS_MP3_PCM_BITS - 1);
  size_t done = 0, per = ch ? sizeof t / sizeof *t / ch : 0;
  while (ch && done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_mp3_stream_read_f64(s, n, t);
    for (size_t i = 0; i < g * ch; i++) {
      double v = floor(t[i] * sc + 0.5);
      out[done * ch + i] = (int32_t)(v >= sc - 1.0 ? sc - 1.0 : v < -sc ? -sc : v);
    }
    done += g;
    if (g < n) break;
  }
  return done;
}
/* int64 flavour: full-scale int64 */
static inline size_t cats_mp3_stream_read_i64(cats_mp3_stream *s, size_t frames, int64_t *out)
{
  double t[2304 * 2];
  const unsigned ch = s ? s->channels : 0;
  size_t done = 0, per = ch ? sizeof t / sizeof *t / ch : 0;
  while (ch && done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_mp3_stream_read_f64(s, n, t);
    for (size_t i = 0; i < g * ch; i++) {
      double v = t[i] * 9223372036854775808.0;
      out[done * ch + i] = v >= 9223372036854775807.0 ? INT64_MAX : v <= -9223372036854775808.0 ? INT64_MIN : (int64_t)floor(v + 0.5);
    }
    done += g;
    if (g < n) break;
  }
  return done;
}

/* MP3 (MPEG-1/2 Layer III). opt->bitrate in bits per second, default 128000 (64000 below 16 kHz). */
static inline int cats_mpeg_audio_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_mpeg_audio_config c;
  cats_mpeg_audio_stats st;
  int16_t *s16;
  int rc;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  c.sample_rate = in->sample_rate;
  c.channels = in->channels;
  c.bitrate = (unsigned)(opt && opt->bitrate > 0 ? opt->bitrate : in->sample_rate < 16000 ? 64000 : 128000);
  s16 = cats__audio_s16(in);
  if (!s16) {
    return CATS_ERR_NOMEM;
  }
  uint8_t *stream = NULL;
  size_t stream_size = 0;
  rc = cats_mpeg_audio_encode_mp3_q(s16, in->frames * in->channels, &c, &stream, &stream_size, &st);
  free(s16);
  if (!rc) {
    rc = cats_mpeg_audio_mp3_wrap_gapless(stream, stream_size, &st, out, out_n);
  }
  free(stream);
  return rc == -2 ? CATS_ERR_NOMEM : rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_MPEG_AUDIO_API_V1 */

/* ==== cats common API (end) ==== */
