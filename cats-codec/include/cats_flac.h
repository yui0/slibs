/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for flac; source includes preserved.
 *
 * include-only: implementation is enabled automatically
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_flac_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_flac_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_flac_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_flac_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossless.
 */
#ifndef CATS_CAF_IMPLEMENTATION
#define CATS_CAF_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_CAF_IMPLEMENTATION
#define CATS_NATIVE_CAF_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_FLAC_IMPLEMENTATION
#define CATS_NATIVE_FLAC_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_FLAC_PCM_IMPLEMENTATION
#define CATS_NATIVE_FLAC_PCM_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_OGG_FLAC_IMPLEMENTATION
#define CATS_NATIVE_OGG_FLAC_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_OGG_IMPLEMENTATION
#define CATS_NATIVE_OGG_IMPLEMENTATION
#endif
#ifndef CATS_FLAC_SINGLE_DISTRIBUTION_V961
#define CATS_FLAC_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_flac.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats_flac.h — unified decode/encode header.
 * Original in-tree implementation and licences retained.
 */
#ifndef CATS_FLAC_UNIFIED_H
#define CATS_FLAC_UNIFIED_H

/* SPDX-License-Identifier: MPL-2.0
 * cats_flac.h - Native FLAC -> interleaved PCM, integrity checked.
 * C99, independent implementation, no heap allocation or I/O.
 * Uses the existing cats_native_flac.h original lossless frame decoder.
 * Define CATS_NATIVE_FLAC_IMPLEMENTATION and CATS_NATIVE_FLAC_PCM_IMPLEMENTATION in one C TU.
 */
#ifndef CATS_NATIVE_FLAC_PCM_H
#define CATS_NATIVE_FLAC_PCM_H
#include <stddef.h>
#include <stdint.h>

/* ---- inlined from cats_native_flac.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_flac.h - small, self-contained FLAC encoder/decoder (C99, MPL-2.0).
 * Original implementation. No allocation, no IO, no runtime dependencies.
 * One frame per call. Caller owns buffers. Supports 1-8ch, 8-32bit, 16-65535
 * samples/frame (1..15 only for final short block); decoder supports independent and stereo decorrelation,
 * constant/verbatim/fixed/LPC, Rice 4/5 and escape, wasted bits.
 * Define CATS_NATIVE_FLAC_IMPLEMENTATION in exactly one .c before including.
 */
#ifndef CATS_NATIVE_FLAC_H
#define CATS_NATIVE_FLAC_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_FLAC_OK 0
#define CATS_NATIVE_FLAC_INVALID -1
#define CATS_NATIVE_FLAC_TRUNCATED -2
#define CATS_NATIVE_FLAC_NO_SPACE -3
#define CATS_NATIVE_FLAC_CRC -4
/* STREAMINFO: 42-byte standalone file header. MD5=0 (unknown). */
static inline int cats_native_flac_streaminfo(uint8_t out[42], unsigned rate, unsigned channels, unsigned bps, uint64_t total_samples, unsigned block_size);
static inline int cats_native_flac_read_streaminfo(const uint8_t *data, size_t len, unsigned *rate, unsigned *channels, unsigned *bps, uint64_t *samples, unsigned *max_block);
/* Find the byte offset of the first audio frame (skip all metadata blocks). */
static inline int cats_native_flac_audio_offset(const uint8_t *data, size_t bytes, size_t *offset)
{
  size_t pos = 4;
  int done = 0;
  if (!data || !offset || bytes < 8 || data[0] != 'f' || data[1] != 'L' || data[2] != 'a' || data[3] != 'C')return CATS_NATIVE_FLAC_INVALID;
  while (!done) {
    size_t length;
    if (bytes - pos < 4)return CATS_NATIVE_FLAC_TRUNCATED;
    done = (data[pos] >> 7) != 0;
    length = ((size_t)data[pos + 1] << 16) | ((size_t)data[pos + 2] << 8) | data[pos + 3];
    if (length > bytes - pos - 4)return CATS_NATIVE_FLAC_TRUNCATED;
    pos += 4 + length;
  }
  *offset = pos;
  return CATS_NATIVE_FLAC_OK;
}
/* Default encoder is FAST. Use cats_native_flac_encode_frame_ex(...,0,...) for
 * 4th-order fixed prediction and stereo decorrelation; set CATS_NATIVE_FLAC_ENCODE_LPC
 * for higher-quality 1..12-tap LPC with locally evaluated Rice bit costs.
 * Combine CATS_NATIVE_FLAC_ENCODE_PARTITIONED to select independently optimized Rice
 * parameters in up to 32 equal-time partitions per subframe.
 * CATS_NATIVE_FLAC_ENCODE_WASTED enables FLAC subframe wasted-bits coding for samples
 * with common zero LSBs; analyzed independently per channel/stereo assignment.
 * PCM is interleaved signed values; sample_offset is absolute. */
#define CATS_NATIVE_FLAC_ENCODE_FAST 1u /* 0..1 predictor, independent channels */
#define CATS_NATIVE_FLAC_ENCODE_INDEPENDENT 2u /* skip stereo decorrelation */
#define CATS_NATIVE_FLAC_ENCODE_LPC 4u /* 1..12 tap autocorrelation/Levinson LPC */
#define CATS_NATIVE_FLAC_ENCODE_PARTITIONED 8u /* choose Rice partition order 0..5 */
#define CATS_NATIVE_FLAC_ENCODE_WASTED 16u /* enable per-subframe common trailing-zero coding */
/* Opt-in v1419 exhaustive residual planning, LPC 1..32, escape and full-width PCM.
 * Uses bounded temporary heap workspace; FAST/INDEPENDENT still restrict search. */
#define CATS_NATIVE_FLAC_ENCODE_EXACT 32u
static inline int cats_native_flac_encode_frame_ex(const int32_t *pcm, unsigned channels, unsigned bps, unsigned block_size, uint64_t sample_offset,
    unsigned flags, uint8_t *out, size_t cap, size_t *written);

/* In-memory FLAC file helpers. No heap, IO or MD5 implementation; STREAMINFO
 * MD5 stays 0 (unknown). PCM is interleaved signed int32. block_size=16..65535.
 * Last frame may have fewer than 16 samples. *written=0 on error.
 * cap must accommodate header and every encoded frame; -3 if too small. */
static inline int cats_native_flac_encode_file(const int32_t *pcm, size_t sample_frames, unsigned channels, unsigned bps,
    unsigned sample_rate, unsigned block_size, unsigned flags,
    uint8_t *out, size_t cap, size_t *written);
/* scratch must hold channels*max_block int64 values, output must hold channels*max_block int32.
 * Consumes exactly one frame from beginning of data, n_samples written per channel. */
/* Optional compressed subframe inspection. The sample/coefficients and Rice
 * partition buffers are valid for the duration of the callback. Samples
 * contain the coded verbatim values, or warmup values followed by residuals.
 * Callbacks may run before the frame CRC has been checked. */
typedef struct {
  unsigned method, order, capacity;
  uint32_t *parameters, *raw_bits;
} cats_native_flac_rice_info;

typedef struct {
  unsigned type, wasted_bits, bits, order, precision;
  int shift;
  const int64_t *samples, *coefficients;
  const cats_native_flac_rice_info *rice;
} cats_native_flac_subframe_info;
typedef int (*cats_native_flac_subframe_cb)(void *, unsigned, unsigned, const cats_native_flac_subframe_info *);

static inline int cats_native_flac_decode_frame_inspect(const uint8_t *, size_t, unsigned, unsigned, unsigned,
    int64_t *, size_t, int32_t *, size_t, unsigned *, size_t *,
    cats_native_flac_subframe_cb, void *, cats_native_flac_rice_info *);
static inline int cats_native_flac_decode_frame(const uint8_t *data, size_t size, unsigned stream_rate, unsigned stream_bps, unsigned stream_channels, int64_t *scratch, size_t scratch_elems, int32_t *pcm, size_t pcm_elems, unsigned *n_samples, size_t *consumed);

#ifdef __cplusplus
}
#endif
#endif

#ifdef CATS_NATIVE_FLAC_IMPLEMENTATION
#ifndef CATS_NATIVE_FLAC_IMPLEMENTED
#define CATS_NATIVE_FLAC_IMPLEMENTED
#include <string.h>
#include <limits.h>
#include <stdlib.h>
typedef struct {
  const uint8_t *p;
  size_t n;
  size_t bit;
} cats_native_flac_br;
typedef struct {
  uint8_t *p;
  size_t n;
  size_t bit;
} cats_native_flac_bw;
static int cats_native_flac_r(cats_native_flac_br *b, unsigned bits, uint64_t *v)
{
  uint64_t t = 0;
  size_t k, end;
  if (bits > 63 || b->bit > b->n * 8 || bits > b->n * 8 - b->bit)return CATS_NATIVE_FLAC_TRUNCATED;
  k = b->bit;
  end = k + bits;
  /* byte-wise: at most bits/8 + 2 steps instead of one per bit */
  while (k < end) {
    unsigned off = (unsigned)(k & 7), take = 8 - off;
    if (take > end - k)take = (unsigned)(end - k);
    t = (t << take) | (uint64_t)((b->p[k >> 3] >> (8 - off - take)) & ((1u << take) - 1u));
    k += take;
  }
  b->bit = end;
  *v = t;
  return 0;
}
static int64_t cats_native_flac_sign(uint64_t v, unsigned n)
{
  if (n == 0)return 0;
  return (int64_t)(v ^ (UINT64_C(1) << (n - 1))) - (int64_t)(UINT64_C(1) << (n - 1));
}
static int cats_native_flac_w(cats_native_flac_bw *b, unsigned bits, uint64_t v)
{
  unsigned i;
  if (bits > 63 || b->bit > b->n * 8 || bits > b->n * 8 - b->bit)return CATS_NATIVE_FLAC_NO_SPACE;
  for (i = 0; i < bits; i++) {
    size_t k = b->bit++;
    uint8_t m = (uint8_t)(1u << (7 - (k & 7)));
    if ((v >> (bits - i - 1)) & 1) b->p[k >> 3] |= m;
    else b->p[k >> 3] &= (uint8_t)~m;
  }
  return 0;
}
static const uint8_t cats_native_flac_crc8_tab[256] = {
  0x00, 0x07, 0x0E, 0x09, 0x1C, 0x1B, 0x12, 0x15,
  0x38, 0x3F, 0x36, 0x31, 0x24, 0x23, 0x2A, 0x2D,
  0x70, 0x77, 0x7E, 0x79, 0x6C, 0x6B, 0x62, 0x65,
  0x48, 0x4F, 0x46, 0x41, 0x54, 0x53, 0x5A, 0x5D,
  0xE0, 0xE7, 0xEE, 0xE9, 0xFC, 0xFB, 0xF2, 0xF5,
  0xD8, 0xDF, 0xD6, 0xD1, 0xC4, 0xC3, 0xCA, 0xCD,
  0x90, 0x97, 0x9E, 0x99, 0x8C, 0x8B, 0x82, 0x85,
  0xA8, 0xAF, 0xA6, 0xA1, 0xB4, 0xB3, 0xBA, 0xBD,
  0xC7, 0xC0, 0xC9, 0xCE, 0xDB, 0xDC, 0xD5, 0xD2,
  0xFF, 0xF8, 0xF1, 0xF6, 0xE3, 0xE4, 0xED, 0xEA,
  0xB7, 0xB0, 0xB9, 0xBE, 0xAB, 0xAC, 0xA5, 0xA2,
  0x8F, 0x88, 0x81, 0x86, 0x93, 0x94, 0x9D, 0x9A,
  0x27, 0x20, 0x29, 0x2E, 0x3B, 0x3C, 0x35, 0x32,
  0x1F, 0x18, 0x11, 0x16, 0x03, 0x04, 0x0D, 0x0A,
  0x57, 0x50, 0x59, 0x5E, 0x4B, 0x4C, 0x45, 0x42,
  0x6F, 0x68, 0x61, 0x66, 0x73, 0x74, 0x7D, 0x7A,
  0x89, 0x8E, 0x87, 0x80, 0x95, 0x92, 0x9B, 0x9C,
  0xB1, 0xB6, 0xBF, 0xB8, 0xAD, 0xAA, 0xA3, 0xA4,
  0xF9, 0xFE, 0xF7, 0xF0, 0xE5, 0xE2, 0xEB, 0xEC,
  0xC1, 0xC6, 0xCF, 0xC8, 0xDD, 0xDA, 0xD3, 0xD4,
  0x69, 0x6E, 0x67, 0x60, 0x75, 0x72, 0x7B, 0x7C,
  0x51, 0x56, 0x5F, 0x58, 0x4D, 0x4A, 0x43, 0x44,
  0x19, 0x1E, 0x17, 0x10, 0x05, 0x02, 0x0B, 0x0C,
  0x21, 0x26, 0x2F, 0x28, 0x3D, 0x3A, 0x33, 0x34,
  0x4E, 0x49, 0x40, 0x47, 0x52, 0x55, 0x5C, 0x5B,
  0x76, 0x71, 0x78, 0x7F, 0x6A, 0x6D, 0x64, 0x63,
  0x3E, 0x39, 0x30, 0x37, 0x22, 0x25, 0x2C, 0x2B,
  0x06, 0x01, 0x08, 0x0F, 0x1A, 0x1D, 0x14, 0x13,
  0xAE, 0xA9, 0xA0, 0xA7, 0xB2, 0xB5, 0xBC, 0xBB,
  0x96, 0x91, 0x98, 0x9F, 0x8A, 0x8D, 0x84, 0x83,
  0xDE, 0xD9, 0xD0, 0xD7, 0xC2, 0xC5, 0xCC, 0xCB,
  0xE6, 0xE1, 0xE8, 0xEF, 0xFA, 0xFD, 0xF4, 0xF3
};
static const uint16_t cats_native_flac_crc16_tab[256] = {
  0x0000, 0x8005, 0x800F, 0x000A, 0x801B, 0x001E, 0x0014, 0x8011,
  0x8033, 0x0036, 0x003C, 0x8039, 0x0028, 0x802D, 0x8027, 0x0022,
  0x8063, 0x0066, 0x006C, 0x8069, 0x0078, 0x807D, 0x8077, 0x0072,
  0x0050, 0x8055, 0x805F, 0x005A, 0x804B, 0x004E, 0x0044, 0x8041,
  0x80C3, 0x00C6, 0x00CC, 0x80C9, 0x00D8, 0x80DD, 0x80D7, 0x00D2,
  0x00F0, 0x80F5, 0x80FF, 0x00FA, 0x80EB, 0x00EE, 0x00E4, 0x80E1,
  0x00A0, 0x80A5, 0x80AF, 0x00AA, 0x80BB, 0x00BE, 0x00B4, 0x80B1,
  0x8093, 0x0096, 0x009C, 0x8099, 0x0088, 0x808D, 0x8087, 0x0082,
  0x8183, 0x0186, 0x018C, 0x8189, 0x0198, 0x819D, 0x8197, 0x0192,
  0x01B0, 0x81B5, 0x81BF, 0x01BA, 0x81AB, 0x01AE, 0x01A4, 0x81A1,
  0x01E0, 0x81E5, 0x81EF, 0x01EA, 0x81FB, 0x01FE, 0x01F4, 0x81F1,
  0x81D3, 0x01D6, 0x01DC, 0x81D9, 0x01C8, 0x81CD, 0x81C7, 0x01C2,
  0x0140, 0x8145, 0x814F, 0x014A, 0x815B, 0x015E, 0x0154, 0x8151,
  0x8173, 0x0176, 0x017C, 0x8179, 0x0168, 0x816D, 0x8167, 0x0162,
  0x8123, 0x0126, 0x012C, 0x8129, 0x0138, 0x813D, 0x8137, 0x0132,
  0x0110, 0x8115, 0x811F, 0x011A, 0x810B, 0x010E, 0x0104, 0x8101,
  0x8303, 0x0306, 0x030C, 0x8309, 0x0318, 0x831D, 0x8317, 0x0312,
  0x0330, 0x8335, 0x833F, 0x033A, 0x832B, 0x032E, 0x0324, 0x8321,
  0x0360, 0x8365, 0x836F, 0x036A, 0x837B, 0x037E, 0x0374, 0x8371,
  0x8353, 0x0356, 0x035C, 0x8359, 0x0348, 0x834D, 0x8347, 0x0342,
  0x03C0, 0x83C5, 0x83CF, 0x03CA, 0x83DB, 0x03DE, 0x03D4, 0x83D1,
  0x83F3, 0x03F6, 0x03FC, 0x83F9, 0x03E8, 0x83ED, 0x83E7, 0x03E2,
  0x83A3, 0x03A6, 0x03AC, 0x83A9, 0x03B8, 0x83BD, 0x83B7, 0x03B2,
  0x0390, 0x8395, 0x839F, 0x039A, 0x838B, 0x038E, 0x0384, 0x8381,
  0x0280, 0x8285, 0x828F, 0x028A, 0x829B, 0x029E, 0x0294, 0x8291,
  0x82B3, 0x02B6, 0x02BC, 0x82B9, 0x02A8, 0x82AD, 0x82A7, 0x02A2,
  0x82E3, 0x02E6, 0x02EC, 0x82E9, 0x02F8, 0x82FD, 0x82F7, 0x02F2,
  0x02D0, 0x82D5, 0x82DF, 0x02DA, 0x82CB, 0x02CE, 0x02C4, 0x82C1,
  0x8243, 0x0246, 0x024C, 0x8249, 0x0258, 0x825D, 0x8257, 0x0252,
  0x0270, 0x8275, 0x827F, 0x027A, 0x826B, 0x026E, 0x0264, 0x8261,
  0x0220, 0x8225, 0x822F, 0x022A, 0x823B, 0x023E, 0x0234, 0x8231,
  0x8213, 0x0216, 0x021C, 0x8219, 0x0208, 0x820D, 0x8207, 0x0202
};
static uint8_t cats_native_flac_crc8(const uint8_t *p, size_t n)
{
  uint8_t c = 0;
  size_t i;
  for (i = 0; i < n; i++)c = cats_native_flac_crc8_tab[c ^ p[i]];
  return c;
}
static uint16_t cats_native_flac_crc16(const uint8_t *p, size_t n)
{
  uint16_t c = 0;
  size_t i;
  for (i = 0; i < n; i++)c = (uint16_t)((c << 8) ^ cats_native_flac_crc16_tab[(c >> 8) ^ p[i]]);
  return c;
}
static inline int cats_native_flac_streaminfo(uint8_t out[42], unsigned rate, unsigned ch, unsigned bps, uint64_t total, unsigned block)
{
  uint64_t x;
  if (!out || rate < 1 || rate > 1048575 || ch < 1||ch>8||bps<4 || bps>32 || total > UINT64_C(0xfffffffff) || block < 16 || block > 65535)return CATS_NATIVE_FLAC_INVALID;
  memset(out, 0, 42);
  memcpy(out, "fLaC", 4);
  out[4] = 0x80;
  out[7] = 34;
  out[8] = (uint8_t)(block >> 8);
  out[9] = (uint8_t)block;
  out[10] = out[8];
  out[11] = out[9];
  x = ((uint64_t)rate << 44) | ((uint64_t)(ch - 1) << 41) | ((uint64_t)(bps - 1) << 36) | total;
  for (int i = 0; i < 8; i++)out[18 + i] = (uint8_t)(x >> (56 - 8 * i));
  return 0;
}
static inline int cats_native_flac_read_streaminfo(const uint8_t *p, size_t n, unsigned *rate, unsigned *ch, unsigned *bps, uint64_t *total, unsigned *block)
{
  uint64_t x = 0;
  int i;
  if (!p || n < 42 || memcmp(p, "fLaC", 4) || (p[4] & 127) != 0 || p[5] || p[6] || p[7] != 34)return CATS_NATIVE_FLAC_INVALID;
  for (i = 0; i < 8; i++)x = (x << 8) | p[18 + i];
  if (rate) * rate = (unsigned)((x >> 44) & 0xfffff);
  if (ch) * ch = (unsigned)((x >> 41) & 7) +1;
  if (bps) * bps = (unsigned)((x >> 36) & 31) +1;
  if (total) * total = x & UINT64_C(0xfffffffff);
  if (block) * block = ((unsigned)p[10] << 8) | p[11];
  return 0;
}
static int cats_native_flac_utfw(cats_native_flac_bw *w, uint64_t u)
{
  unsigned n = 1, i;
  uint64_t t = u;
  while (n < 7 && t >= (UINT64_C(1) << (n == 1 ? 7 : 5 * n + 1)))n++;
  if (n == 7 && u > UINT64_C(0xfffffffff))return CATS_NATIVE_FLAC_INVALID;
  if (n == 1)return cats_native_flac_w(w, 8, u);
  for (i = 0; i < n; i++) {
    unsigned shift = 6 * (n - i - 1);
    unsigned char c;
    if (i == 0) {
      unsigned low = 7 - n;
      c = (unsigned char)((0xffu << (8-n))|((unsigned)(u>>shift) & ((1u << low) -1u)));
    } else c = (unsigned char)(0x80 | ((u >> shift) & 63));
    if (cats_native_flac_w(w, 8, c))return CATS_NATIVE_FLAC_NO_SPACE;
  }
  return 0;
}
static int cats_native_flac_utfr(cats_native_flac_br *r, uint64_t *val)
{
  uint64_t a, v;
  unsigned count = 0, i;
  int rc;
  if ((rc = cats_native_flac_r(r, 8, &a)))return rc;
  if (a < 128) {
    *val = a;
    return 0;
  }
  for (uint8_t mask = 0x80; mask && (a & mask); mask >>= 1)count++;
  if (count < 2 || count > 7)return CATS_NATIVE_FLAC_INVALID;
  v = a & ((1u << (7 - count)) - 1u);
  for (i = 1; i < count; i++) {
    if ((rc = cats_native_flac_r(r, 8, &a)))return rc;
    if ((a & 0xc0) != 0x80)return CATS_NATIVE_FLAC_INVALID;
    v = (v << 6) | (a & 63);
  }
  *val = v;
  return 0;
}
static uint64_t cats_native_flac_zz(int64_t x)
{
  return x < 0 ? ((uint64_t)(-(x + 1)) * 2 + 1) : ((uint64_t)x * 2);
}
static int cats_native_flac_ricew(cats_native_flac_bw *w, uint64_t u, unsigned k)
{
  uint64_t q = u >> k;
  int rc;
  if (q > UINT64_C(1000000))return CATS_NATIVE_FLAC_INVALID;
  while (q >= 32) {
    if ((rc = cats_native_flac_w(w, 32, 0)))return rc;
    q -= 32;
  }
  if (q && (rc = cats_native_flac_w(w, (unsigned)q, 0)))return rc;
  if ((rc = cats_native_flac_w(w, 1, 1)))return rc;
  return cats_native_flac_w(w, k, u & ((UINT64_C(1) << k) -1));
}
static int cats_native_flac_unary(cats_native_flac_br *r, uint64_t *q)
{
  uint64_t n = 0;
  size_t k = r->bit, total = r->n * 8;
  for (;;) {
    unsigned off, byte, lz;
    if (k >= total)return CATS_NATIVE_FLAC_TRUNCATED;
    off = (unsigned)(k & 7);
    byte = ((unsigned)r->p[k >> 3] << off) & 0xFFu;
    if (byte) {
      lz = 0;
      while (!(byte & 0x80u)) {
        byte <<= 1;
        lz++;
      }
      n += lz;
      k += (size_t)lz + 1;
      break;
    }
    n += 8 - off;
    k += 8 - off;
    if (n > UINT64_C(1000000))return CATS_NATIVE_FLAC_INVALID;
  }
  if (n > UINT64_C(999999))return CATS_NATIVE_FLAC_INVALID;
  r->bit = k;
  *q = n;
  return 0;
}
/* Interleaved PCM -> independent/left-side/right-side/mid-side channel value. */
static int64_t cats_native_flac_ch_sample(const int32_t *p, unsigned channels, unsigned i, unsigned c, unsigned mode, unsigned wasted)
{
  int64_t l = p[(size_t)i * channels], r, v;
  if (channels != 2 || !mode)v = p[(size_t)i * channels + c];
  else {
    r = p[(size_t)i * channels + 1];
    if (mode == 8)v = c == 0 ? l : l - r;
    else if (mode == 9)v = c == 0 ? l - r : r;
    else if (c == 0) {
      int64_t sum = l + r;
      v = sum >= 0 ? sum / 2 : -((-sum + 1) / 2);
    } else v = l - r;
  }
  /* All shifted values are divisible by 2^wasted; / is exact, including negatives. */
  return wasted ? v / (INT64_C(1) << wasted) : v;
}
static unsigned cats_native_flac_common_wasted(const int32_t *pcm, unsigned ch, unsigned c,
    unsigned mode, unsigned bits, unsigned count)
{
  uint64_t any = 0;
  unsigned i, w = 0;
  for (i = 0; i < count; i++)any |= (uint64_t)cats_native_flac_ch_sample(pcm, ch, i, c, mode, 0);
  while (w + 1 < bits && !(any & (UINT64_C(1) << w)))w++;
  return w;
}
static int64_t cats_native_flac_fixed_residual(const int32_t *p, unsigned channels, unsigned c, unsigned mode, unsigned i, unsigned order, unsigned wasted)
{
  int64_t a = cats_native_flac_ch_sample(p, channels, i, c, mode, wasted), x;
  if (order == 0)return a;
  x = cats_native_flac_ch_sample(p, channels, i - 1, c, mode, wasted);
  if (order == 1)return a - x;
  a -= order * x;
  x = cats_native_flac_ch_sample(p, channels, i - 2, c, mode, wasted);
  if (order == 2)return a + x;
  a += (int64_t)(order * (order - 1) / 2) * x;
  x = cats_native_flac_ch_sample(p, channels, i - 3, c, mode, wasted);
  if (order == 3)return a - x;
  a -= 4 * x;
  return a + cats_native_flac_ch_sample(p, channels, i - 4, c, mode, wasted);
}
/* FLAC LPC uses a 4-bit precision-minus-one field (15-bit coefficients) and
 * a signed 5-bit quantization shift. We use non-negative shifts only. */
#define CATS_NATIVE_FLAC_LPC_MAX_ORDER 12u
typedef struct {
  unsigned st, k, partition_order, rice_method, wasted;
  uint8_t part_k[256], part_raw[256];
  uint64_t cost, precision, shift;
  int16_t coeff[32];
} cats_native_flac_plan;
static int64_t cats_native_flac_lpc_error(const int32_t *pcm, unsigned ch, unsigned c, unsigned mode,
    unsigned i, const int16_t *coef, unsigned order, unsigned shift, unsigned wasted)
{
  int64_t sum = 0;
  unsigned j;
  for (j = 0; j < order; j++)sum += (int64_t)coef[j] * cats_native_flac_ch_sample(pcm, ch, i - 1 - j, c, mode, wasted);
  /* Floor rounding for signed prediction, independent of signed >> behavior. */
  {
    int64_t d = INT64_C(1) << shift;
    int64_t q = sum >= 0 ? sum / d : -((-sum + d - 1) / d);
    return cats_native_flac_ch_sample(pcm, ch, i, c, mode, wasted) - q;
  }
}
/* Choose exact Rice costs independently for equal-time partitions. The
 * first partition holds its warm-up samples, so its residual count is smaller.
 * Encode one method (4 or 5 bit parameter) for the entire subframe. Never emit
 * the escape parameter (15/31), which requires separate raw-residual coding.
 * Error arithmetic is int64; the mapped residuals may exceed 32 bits. */
static void cats_native_flac_choose_partitions(const int32_t *pcm, unsigned ch, unsigned c,
    unsigned mode, unsigned bps, unsigned n, unsigned order, int lpc, unsigned wasted,
    const int16_t *coeff, unsigned shift, cats_native_flac_plan *best)
{
  unsigned po, method, p, j, k, parts, plen;
  uint64_t cost, subcost, sum, v, q, bestpart;
  unsigned local_k;
  uint8_t ks[32];
  unsigned limit;
  /* 32-bit residual Rice decoding is not uniformly supported by independent
   * decoders (some reserve INT32_MIN as an error sentinel). For full-width
   * PCM, retain the established single-partition/v119 selection. */
  if (n < 32 || bps >= 32)return;
  for (po = 1; po <= 5; po++) {
    parts = 1u << po;
    if (n % parts || n / parts <= order)continue;
    plen = n / parts;
    for (method = 0; method <= 1; method++) {
      unsigned valid = 1;
      cost = 8 + (uint64_t)order * bps + (lpc ? (9u+(uint64_t)order * 15u) : 0u) +6;
      limit = method ? 30u : 14u;
      for (p = 0; p < parts; p++) {
        unsigned begin = p * plen + (p == 0 ? order : 0);
        unsigned end = (p + 1) * plen, center = 0, lo, hi;
        sum = 0;
        for (j = begin; j < end; j++) {
          int64_t err = lpc ? cats_native_flac_lpc_error(pcm, ch, c, mode, j, coeff, order, shift, wasted) :
                        cats_native_flac_fixed_residual(pcm, ch, c, mode, j, order, wasted);
          v = cats_native_flac_zz(err);
          if (sum > UINT64_MAX - v) {
            valid = 0;
            break;
          }
          sum += v;
        }
        if (!valid)break;
        {
          uint64_t avg = sum / (end - begin);
          while (avg > 1 && center < 63u) {
            avg >>= 1;
            center++;
          }
        }
        lo = center > 3 ? center - 3 : 0;
        hi = center + 3 < limit ? center + 3 : limit;
        if (lo > limit)lo = limit;
        bestpart = UINT64_MAX;
        local_k = 0;
        for (k = lo; k <= hi; k++) {
          subcost = method ? 5u : 4u;
          for (j = begin; j < end; j++) {
            int64_t err = lpc ? cats_native_flac_lpc_error(pcm, ch, c, mode, j, coeff, order, shift, wasted) :
                          cats_native_flac_fixed_residual(pcm, ch, c, mode, j, order, wasted);
            v = cats_native_flac_zz(err);
            q = v >> k;
            if (q > 1000000u || subcost > bestpart || UINT64_MAX - subcost < q + k + 1u) {
              subcost = UINT64_MAX;
              break;
            }
            subcost += q + k + 1u;
          }
          if (subcost < bestpart) {
            bestpart = subcost;
            local_k = k;
          }
        }
        if (bestpart == UINT64_MAX || UINT64_MAX - cost < bestpart) {
          valid = 0;
          break;
        }
        ks[p] = (uint8_t)local_k;
        cost += bestpart;
        if (cost >= best->cost) {
          valid = 0;
          break;
        }
      }
      if (valid && cost < best->cost) {
        best->cost = cost;
        best->st = lpc ? 31u+order : 8u+order;
        best->partition_order = po;
        best->rice_method = method;
        best->k = ks[0];
        memcpy(best->part_k, ks, parts);
        if (lpc) {
          best->precision = 15;
          best->shift = shift;
          for (j = 0; j < order; j++)best->coeff[j] = coeff[j];
        }
      }
    }
  }
}
/* Estimate LPC taps from normalized autocorrelation via Levinson-Durbin.
 * Re-evaluate the *integer quantized* predictor and Rice coding cost for each
 * order. No allocation or dependency on external math/codec libraries. */
static void cats_native_flac_choose_lpc(const int32_t *pcm, unsigned ch, unsigned c, unsigned mode,
                                        unsigned bps, unsigned n, unsigned wasted, cats_native_flac_plan *best)
{
  double r[CATS_NATIVE_FLAC_LPC_MAX_ORDER + 1] = {0}, a[CATS_NATIVE_FLAC_LPC_MAX_ORDER] = {0};
  unsigned i, j, order, max = CATS_NATIVE_FLAC_LPC_MAX_ORDER;
  double mean = 0, e;
  if (n < 32)return;
  if (n <= max)max = n - 1;
  for (i = 0; i < n; i++)mean += (double)cats_native_flac_ch_sample(pcm, ch, i, c, mode, wasted);
  mean /= (double)n;
  for (i = 0; i <= max; i++) {
    double sum = 0;
    for (j = i; j < n; j++) {
      double x = (double)cats_native_flac_ch_sample(pcm, ch, j, c, mode, wasted) - mean;
      double y = (double)cats_native_flac_ch_sample(pcm, ch, j - i, c, mode, wasted) - mean;
      sum += x * y;
    }
    r[i] = sum;
  }
  e = r[0];
  if (e < 1.0)return;
  for (order = 1; order <= max; order++) {
    double reflection = r[order], new_a[CATS_NATIVE_FLAC_LPC_MAX_ORDER];
    int16_t coef[CATS_NATIVE_FLAC_LPC_MAX_ORDER];
    unsigned shift, k, klo, khi;
    unsigned center = 0;
    uint64_t sum = 0;
    for (j = 1; j < order; j++)reflection -= a[j - 1] * r[order - j];
    if (e <= r[0] * 1e-12 || reflection <= -e || reflection >= e)break;
    reflection /= e;
    for (j = 0; j < order - 1; j++)new_a[j] = a[j] - reflection * a[order - 2 - j];
    new_a[order - 1] = reflection;
    for (j = 0; j < order; j++)a[j] = new_a[j];
    e *= 1.0 - reflection * reflection;
    shift = 12;
    for (;;) {
      int ok = 1;
      for (j = 0; j < order; j++) {
        double scaled = a[j] * (double)(1u << shift);
        if (scaled > 16382.5 || scaled < -16383.5) {
          ok = 0;
          break;
        }
        coef[j] = (int16_t)(scaled + (scaled >= 0 ? 0.5 : -0.5));
      }
      if (ok)break;
      if (!shift)return;
      shift--;
    }
    /* Avoid re-evaluating almost-zero noise taps which cannot compensate for
       coefficient overhead, but always consider the common orders 1/2/4/8. */
    for (i = order; i < n; i++) {
      uint64_t val = cats_native_flac_zz(cats_native_flac_lpc_error(pcm, ch, c, mode, i, coef, order, shift, wasted));
      if (sum > UINT64_MAX - val) {
        sum = UINT64_MAX;
        break;
      }
      sum += val;
    }
    if (sum == UINT64_MAX)continue;
    {
      uint64_t avg = sum / (n - order);
      while (avg > 1 && center < 30) {
        avg >>= 1;
        center++;
      }
    }
    klo = center > 2 ? center - 2 : 0;
    khi = center + 2 < 30 ? center + 2 : 30;
    for (k = klo; k <= khi; k++) {
      uint64_t cost = 8 + (uint64_t)order * bps + 4 + 5 + (uint64_t)order * 15 + 10 + (uint64_t)(n - order) * (k + 1);
      cost += (k > 14) ? 1 : 0;
      if (cost >= best->cost)continue;
      for (i = order; i < n; i++) {
        uint64_t q = cats_native_flac_zz(cats_native_flac_lpc_error(pcm, ch, c, mode, i, coef, order, shift, wasted)) >> k;
        if (q > 1000000 || cost > best->cost) {
          cost = UINT64_MAX;
          break;
        }
        cost += q;
      }
      if (cost < best->cost) {
        best->st = 31 + order;
        best->k = k;
        best->cost = cost;
        best->partition_order = 0;
        best->rice_method = k > 14;
        best->precision = 15;
        best->shift = shift;
        for (j = 0; j < order; j++)best->coeff[j] = coef[j];
      }
    }
  }
}
/* Each channel selects constant, verbatim, or fixed predictor 0..4 + Rice.
 * Estimate the useful Rice parameter near the mean mapped residual (no tables). */
static cats_native_flac_plan cats_native_flac_choose(const int32_t *pcm, unsigned ch, unsigned c, unsigned mode, unsigned bps, unsigned n, unsigned flags, unsigned wasted)
{
  cats_native_flac_plan best;
  unsigned i, order, maxorder = (flags & CATS_NATIVE_FLAC_ENCODE_FAST) ? 1 : 4, constant = 1;
  int64_t first = cats_native_flac_ch_sample(pcm, ch, 0, c, mode, wasted);
  memset(&best, 0, sizeof(best));
  best.st = 1;
  best.k = 0;
  best.cost = 8 + (uint64_t)n * bps;
  for (i = 1; i < n; i++)if (cats_native_flac_ch_sample(pcm, ch, i, c, mode, wasted) != first) {
      constant = 0;
      break;
    }
  if (constant) {
    best.st = 0;
    best.cost = 8 + bps;
    return best;
  }
  /* Full-range 32-bit adjacent samples may produce residuals beyond signed
   * 32-bit FLAC decoder arithmetic. Verbatim avoids decoder overflow. */
  if (bps >= 32)return best;
  if (maxorder >= n)maxorder = n - 1;
  for (order = 0; order <= maxorder; order++) {
    uint64_t sum = 0;
    unsigned center = 0, k, klo, khi;
    for (i = order; i < n; i++)sum += cats_native_flac_zz(cats_native_flac_fixed_residual(pcm, ch, c, mode, i, order, wasted));
    {
      uint64_t avg = sum / (n - order);
      while (avg > 1 && center < 30) {
        avg >>= 1;
        center++;
      }
    }
    klo = center > 2 ? center - 2 : 0;
    khi = center + 2 < 30 ? center + 2 : 30;
    for (k = klo; k <= khi; k++) {
      uint64_t cost = 8 + (uint64_t)order * bps + 10 + (uint64_t)(n - order) * (k + 1); /* 2+4 Rice header, unary 1s */
      /* Rice-4 parameter 15 is reserved for escape; Rice-5 allows 0..30. */
      cost += (k > 14) ? 1 : 0;
      for (i = order; i < n; i++) {
        uint64_t q = cats_native_flac_zz(cats_native_flac_fixed_residual(pcm, ch, c, mode, i, order, wasted)) >> k;
        if (q > 1000000 || cost > best.cost) {
          cost = UINT64_MAX;
          break;
        }
        cost += q;
      }
      if (cost < best.cost) {
        best.st = 8 + order;
        best.k = k;
        best.cost = cost;
        best.partition_order = 0;
        best.rice_method = k > 14;
      }
    }
  }
  if ((flags & CATS_NATIVE_FLAC_ENCODE_LPC) && !(flags & CATS_NATIVE_FLAC_ENCODE_FAST))
    cats_native_flac_choose_lpc(pcm, ch, c, mode, bps, n, wasted, &best);
  /* Partition search only for the already selected predictor. Searching
   * every LPC candidate would multiply encoding work for little benefit. */
  if ((flags & CATS_NATIVE_FLAC_ENCODE_PARTITIONED) && best.st >= 8) {
    unsigned order = best.st >= 32 ? best.st - 31 : best.st - 8;
    cats_native_flac_choose_partitions(pcm, ch, c, mode, bps, n, order, best.st >= 32, wasted,
                                       best.coeff, (unsigned)best.shift, &best);
  }
  return best;
}
/* v1419: exhaustive Rice costs, 0..8 partition orders, escape residuals,
 * and quantized LPC through order 32. Original code, MPL-2.0; RFC 9639.
 * All residuals must fit signed 32-bit excluding INT32_MIN. */
#define CATS_FLAC_EXACT_PARTS 256u
typedef struct {
  uint64_t q[31];
  uint32_t max_u;
  unsigned n;
} cats_flac_exact_leaf;
typedef struct {
  int64_t *x;
  cats_flac_exact_leaf leaf[CATS_FLAC_EXACT_PARTS];
} cats_flac_exact_work;
static unsigned cats_flac_exact_width(uint32_t u)
{
  unsigned n = 0;
  while (u) {
    n++;
    u >>= 1;
  }
  return n;
}
static int64_t cats_flac_exact_floor(int64_t x, unsigned shift)
{
  /* Floor division by 2^shift without signed right shift or negating INT64_MIN. */
  return x >= 0 ? x >> shift : -1 - ((-1 - x) >> shift);
}
static int64_t cats_flac_exact_prediction(const int64_t *x, unsigned i, unsigned order, const int16_t *co, unsigned shift, int lpc)
{
  int64_t p = 0;
  unsigned j;
  if (lpc) {
    for (j = 0; j < order; j++)p += (int64_t)co[j] * x[i - 1 - j];
    return cats_flac_exact_floor(p, shift);
  }
  switch (order) {
  case 0:
    return 0;
  case 1:
    return x[i - 1];
  case 2:
    return 2 * x[i - 1] - x[i - 2];
  case 3:
    return 3 * x[i - 1] - 3 * x[i - 2] + x[i - 3];
  default:
    return 4 * x[i - 1] - 6 * x[i - 2] + 4 * x[i - 3] - x[i - 4];
  }
}
/* Accumulate exact sum(folded >> k) at the finest legal partition order,
 * then merge adjacent leaves. This evaluates all Rice parameters without
 * rescanning the residual for each candidate partition order. */
static void cats_flac_exact_residual_plan(cats_flac_exact_work *w, unsigned n, unsigned bits, unsigned order, int lpc, const int16_t *co, unsigned precision, unsigned shift, cats_native_flac_plan *best)
{
  unsigned po = 0, parts, plen, i, k, j, m, p;
  uint64_t base = 8u+(uint64_t)order * bits + 6u+(lpc ? 9u+(uint64_t)order*precision : 0u);
  uint8_t pk[256], raw[256];
  if (order >= n || base >= best->cost)return;
  while (po < 8 && !(n % (2u << po)) && n / (2u << po) > order)po++;
  parts = 1u << po;
  plen = n / parts;
  memset(w->leaf, 0, parts * sizeof(w->leaf[0]));
  for (i = order; i < n; i++) {
    int64_t e = w->x[i] - cats_flac_exact_prediction(w->x, i, order, co, shift, lpc);
    uint32_t u, v;
    cats_flac_exact_leaf *a;
    if (e <= INT32_MIN || e > INT32_MAX)return;
    u = (uint32_t)cats_native_flac_zz(e);
    a = &w->leaf[i / plen];
    a->n++;
    if (u > a->max_u)a->max_u = u;
    for (k = 0, v = u; k < 31 && v; k++, v >>= 1)a->q[k] += v;
  }
  for (;;) {
    for (m = 0; m < 2; m++) {
      unsigned lim = m ? 30u : 14u, param = m ? 5u : 4u;
      uint64_t cost = base + (uint64_t)parts * param;
      for (p = 0; p < parts; p++) {
        cats_flac_exact_leaf *a = &w->leaf[p];
        uint64_t min = UINT64_MAX;
        unsigned choice = 0, r = 0, width = cats_flac_exact_width(a->max_u);
        if (cost >= best->cost)break;
        for (k = 0; k <= lim; k++) {
          uint64_t c;
          if ((a->max_u >> k) > 1000000u)continue; /* legacy decoder's bounded unary */
          c = a->q[k] + (uint64_t)a->n * (k + 1u);
          if (c < min) {
            min = c;
            choice = k;
          }
        }
        if (width <= 31) {
          uint64_t c = 5u+(uint64_t)a->n * width;
          if (c < min) {
            min = c;
            choice = lim + 1;
            r = width;
          }
        }
        if (min == UINT64_MAX)break;
        pk[p] = (uint8_t)choice;
        raw[p] = (uint8_t)r;
        cost += min;
      }
      if (p == parts && cost < best->cost) {
        best->cost = cost;
        best->st = lpc ? 31u+order : 8u+order;
        best->k = pk[0];
        best->rice_method = m;
        best->partition_order = po;
        best->precision = precision;
        best->shift = shift;
        memcpy(best->part_k, pk, parts);
        memcpy(best->part_raw, raw, parts);
        if (lpc)for (j = 0; j < order; j++)best->coeff[j] = co[j];
      }
    }
    if (!po)break;
    for (p = 0; p < parts / 2; p++) {
      cats_flac_exact_leaf a = w->leaf[2 * p],*b = &w->leaf[2 * p + 1];
      a.n += b->n;
      if (b->max_u > a.max_u)a.max_u = b->max_u;
      for (k = 0; k < 31; k++)a.q[k] += b->q[k];
      w->leaf[p] = a;
    }
    po--;
    parts >>= 1;
  }
}
static cats_native_flac_plan cats_flac_exact_choose(cats_flac_exact_work *w, const int32_t *pcm, unsigned ch, unsigned c, unsigned mode, unsigned bits, unsigned n, unsigned flags, unsigned wasted)
{
  cats_native_flac_plan best;
  unsigned i, j, order, maxorder;
  int same = 1;
  double r[33] = {0}, a[32] = {0}, mean = 0, e;
  memset(&best, 0, sizeof(best));
  best.st = 1;
  best.cost = 8u+(uint64_t)n * bits;
  for (i = 0; i < n; i++) {
    w->x[i] = cats_native_flac_ch_sample(pcm, ch, i, c, mode, wasted);
    if (i && w->x[i] != w->x[0])same = 0;
    mean += (double)w->x[i];
  }
  if (same) {
    best.st = 0;
    best.cost = 8u+bits;
    return best;
  }
  maxorder = (flags & CATS_NATIVE_FLAC_ENCODE_FAST) ? 1u : 4u;
  if (maxorder >= n)maxorder = n - 1;
  for (order = 0; order <= maxorder; order++)cats_flac_exact_residual_plan(w, n, bits, order, 0, NULL, 0, 0, &best);
  if ((flags & CATS_NATIVE_FLAC_ENCODE_FAST) || n < 32)return best;
  maxorder = n > 32 ? 32 : n - 1;
  mean /= n;
  for (i = 0; i <= maxorder; i++)for (j = i; j < n; j++)r[i]+=((double)w->x[j] - mean) * ((double)w->x[j - i] - mean);
  e = r[0];
  if (e < 1.0)return best;
  for (order = 1; order <= maxorder; order++) {
    double reflection = r[order], tmp[32];
    unsigned maxshift = 15, try_shift[5], t;
    int16_t co[32];
    for (j = 1; j < order; j++)reflection -= a[j - 1] * r[order - j];
    if (e <= r[0] * 1e-12 || reflection <= -e || reflection >= e)break;
    reflection /= e;
    for (j = 0; j + 1 < order; j++)tmp[j] = a[j] - reflection * a[order - 2 - j];
    tmp[order - 1] = reflection;
    for (j = 0; j < order; j++)a[j] = tmp[j];
    e *= 1.0 - reflection * reflection;
    for (;;) {
      int ok = 1;
      for (j = 0; j < order; j++) {
        double x = a[j] * (double)(1u << maxshift);
        if (x > 16382.5 || x < -16383.5) {
          ok = 0;
          break;
        }
      }
      if (ok)break;
      if (!maxshift)return best;
      maxshift--;
    }
    try_shift[0] = maxshift;
    try_shift[1] = maxshift < 12 ? maxshift : 12;
    try_shift[2] = maxshift < 9 ? maxshift : 9;
    try_shift[3] = maxshift < 5 ? maxshift : 5;
    try_shift[4] = maxshift < 3 ? maxshift : 3;
    for (t = 0; t < 5; t++) {
      unsigned shift = try_shift[t], precision = 1, seen = 0;
      for (j = 0; j < t; j++)if (try_shift[j] == shift)seen = 1;
      if (seen)continue;
      for (j = 0; j < order; j++) {
        double x = a[j] * (double)(1u << shift);
        int v = (int)(x + (x >= 0 ? 0.5 : -0.5));
        unsigned p = cats_flac_exact_width((uint32_t)cats_native_flac_zz(v));
        if (p > precision)precision = p;
        co[j] = (int16_t)v;
      }
      cats_flac_exact_residual_plan(w, n, bits, order, 1, co, precision, shift, &best);
    }
  }
  return best;
}

static inline int cats_native_flac_encode_frame_ex(const int32_t *pcm, unsigned ch, unsigned bps, unsigned count, uint64_t offset,
    unsigned flags, uint8_t *out, size_t cap, size_t *written)
{
  cats_native_flac_bw b;
  cats_native_flac_plan plans[8], chosen[8];
  unsigned c, i, mode = 0, modes = 1, mi;
  uint64_t best = UINT64_MAX;
  int rc;
  uint16_t crc;
  cats_flac_exact_work *work = NULL;
  if (!pcm || !out || !written || ch < 1 || ch > 8 || bps < 4||bps>32 || count < 1 || count > 65535 ||
      offset > UINT64_C(0xfffffffff) || cap < 16 || cap > SIZE_MAX / 8)return CATS_NATIVE_FLAC_INVALID;
  {
    int64_t lo = -(INT64_C(1) << (bps - 1)), hi = (INT64_C(1) << (bps - 1)) - 1;
    for (i = 0; i < count; i++)for (c = 0; c < ch; c++) {
        int64_t v = pcm[(size_t)i * ch + c];
        if (v < lo || v > hi)return CATS_NATIVE_FLAC_INVALID;
      }
  }
  if (flags & CATS_NATIVE_FLAC_ENCODE_EXACT) {
    work = (cats_flac_exact_work*)malloc(sizeof(*work));
    if (!work)return CATS_NATIVE_FLAC_NO_SPACE;
    work->x = (int64_t*)malloc((size_t)count * sizeof(*work->x));
    if (!work->x) {
      free(work);
      return CATS_NATIVE_FLAC_NO_SPACE;
    }
  }
  if (ch == 2 && !(flags & (CATS_NATIVE_FLAC_ENCODE_FAST | CATS_NATIVE_FLAC_ENCODE_INDEPENDENT)))modes = 4;
  for (mi = 0; mi < modes; mi++) {
    unsigned current = mi == 0 ? 0 : mi + 7;
    uint64_t cost = 0;
    for (c = 0; c < ch; c++) {
      unsigned bits = bps + ((current == 8 && c == 1) || (current == 9 && c == 0) || (current == 10 && c == 1));
      plans[c] = work ? cats_flac_exact_choose(work, pcm, ch, c, current, bits, count, flags, 0) : cats_native_flac_choose(pcm, ch, c, current, bits, count, flags, 0);
      if (flags & (CATS_NATIVE_FLAC_ENCODE_WASTED | CATS_NATIVE_FLAC_ENCODE_EXACT)) {
        unsigned waste = cats_native_flac_common_wasted(pcm, ch, c, current, bits, count);
        if (waste) {
          cats_native_flac_plan candidate = work ? cats_flac_exact_choose(work, pcm, ch, c, current, bits - waste, count, flags, waste) : cats_native_flac_choose(pcm, ch, c, current, bits - waste, count, flags, waste);
          if (candidate.cost + waste < plans[c].cost) {
            candidate.wasted = waste;
            candidate.cost += waste;
            plans[c] = candidate;
          }
        }
      }
      cost += plans[c].cost;
    }
    if (cost < best) {
      best = cost;
      mode = current;
      for (c = 0; c < ch; c++)chosen[c] = plans[c];
    }
  }
  if (work) {
    free(work->x);
    free(work);
  }
  b.p = out;
  b.n = cap;
  b.bit = 0;
#define FW2(N,V) do{if((rc=cats_native_flac_w(&b,(N),(uint64_t)(V))))return rc;}while(0)
  {
    unsigned bs = 7;
    if (flags & CATS_NATIVE_FLAC_ENCODE_EXACT) {
      if (count == 192)bs = 1;
      else if (count <= 256)bs = 6;
      for (i = 2; i <= 5; i++)if (count == (576u << (i - 2)))bs = i;
      for (i = 8; i <= 15; i++)if (count == (256u << (i - 8)))bs = i;
    }
    FW2(14, 0x3ffe);
    FW2(1, 0);
    FW2(1, 1);
    FW2(4, bs);
    FW2(4, 0);
    FW2(4, mode ? mode : ch - 1);
    FW2(3, 0);
    FW2(1, 0);
    if ((rc = cats_native_flac_utfw(&b, offset)))return rc;
    if (bs == 6)FW2(8, count - 1);
    else if (bs == 7)FW2(16, count - 1);
  }
  FW2(8, cats_native_flac_crc8(out, b.bit >> 3));
  for (c = 0; c < ch; c++) {
    cats_native_flac_plan plan = chosen[c];
    unsigned bits = bps + ((mode == 8 && c == 1) || (mode == 9 && c == 0) || (mode == 10 && c == 1));
    FW2(1, 0);
    FW2(6, plan.st);
    FW2(1, plan.wasted ? 1 : 0);
    if (plan.wasted) {
      FW2(plan.wasted - 1, 0);
      FW2(1, 1);
      bits -= plan.wasted;
    }
    if (plan.st == 0)FW2(bits, cats_native_flac_ch_sample(pcm, ch, 0, c, mode, plan.wasted));
    else if (plan.st == 1)for (i = 0; i < count; i++)FW2(bits, cats_native_flac_ch_sample(pcm, ch, i, c, mode, plan.wasted));
    else {
      unsigned order = plan.st >= 32 ? plan.st - 31 : plan.st - 8, k = plan.k;
      for (i = 0; i < order; i++)FW2(bits, cats_native_flac_ch_sample(pcm, ch, i, c, mode, plan.wasted));
      if (plan.st >= 32) {
        unsigned j;
        FW2(4, plan.precision - 1);
        FW2(5, plan.shift);
        for (j = 0; j < order; j++)FW2(plan.precision, (uint16_t)plan.coeff[j]);
      }
      {
        unsigned po = plan.partition_order, parts = 1u << po, part;
        unsigned method = (po || (flags & CATS_NATIVE_FLAC_ENCODE_EXACT)) ? plan.rice_method : (k > 14 ? 1u : 0u);
        FW2(2, method);
        FW2(4, po);
        for (part = 0; part < parts; part++) {
          unsigned first = part * (count / parts) + (part == 0 ? order : 0);
          unsigned last = (part + 1) * (count / parts);
          unsigned pk = po ? plan.part_k[part] : k;
          FW2(method ? 5 : 4, pk);
          if (pk == (method ? 31u : 15u))FW2(5, plan.part_raw[part]);
          for (i = first; i < last; i++) {
            int64_t residual = plan.st >= 32 ?
                               cats_native_flac_lpc_error(pcm, ch, c, mode, i, plan.coeff, order, (unsigned)plan.shift, plan.wasted) :
                               cats_native_flac_fixed_residual(pcm, ch, c, mode, i, order, plan.wasted);
            if (pk == (method ? 31u : 15u)) {
              FW2(plan.part_raw[part], residual);
            } else if ((rc = cats_native_flac_ricew(&b, cats_native_flac_zz(residual), pk)))return rc;
          }
        }
      }
    }
  }
  while (b.bit & 7)FW2(1, 0);
  if (b.bit / 8 + 2 > cap)return CATS_NATIVE_FLAC_NO_SPACE;
  crc = cats_native_flac_crc16(out, b.bit >> 3);
  FW2(16, crc);
  *written = b.bit >> 3;
  return 0;
#undef FW2
}

static int cats_native_flac_residual(cats_native_flac_br *r, int64_t *samples, unsigned n, unsigned order,
                                     cats_native_flac_rice_info *rice)
{
  uint64_t u;
  unsigned method, po, parts, p, j, k, idx = order, rbits;
  int rc;
  if ((rc = cats_native_flac_r(r, 2, &u)))return rc;
  method = (unsigned)u;
  if (method > 1)return CATS_NATIVE_FLAC_INVALID;
  if ((rc = cats_native_flac_r(r, 4, &u)))return rc;
  po = (unsigned)u;
  parts = 1u << po;
  if (!parts || n % parts || n / parts < order)return CATS_NATIVE_FLAC_INVALID;
  if (rice) {
    if (parts > rice->capacity || !rice->parameters || !rice->raw_bits)return CATS_NATIVE_FLAC_NO_SPACE;
    rice->method = method;
    rice->order = po;
  }
  for (p = 0; p < parts; p++) {
    unsigned plen = n / parts - (p == 0 ? order : 0);
    if ((rc = cats_native_flac_r(r, method ? 5 : 4, &u)))return rc;
    k = (unsigned)u;
    if (rice) {
      rice->parameters[p] = k;
      rice->raw_bits[p] = 0;
    }
    if (k == (method ? 31u : 15u)) {
      if ((rc = cats_native_flac_r(r, 5, &u)))return rc;
      rbits = (unsigned)u;
      if (rice)rice->raw_bits[p] = rbits;
      for (j = 0; j < plen; j++) {
        if ((rc = cats_native_flac_r(r, rbits, &u)))return rc;
        samples[idx++] = cats_native_flac_sign(u, rbits);
      }
    } else for (j = 0; j < plen; j++) {
        uint64_t q, v;
        if ((rc = cats_native_flac_unary(r, &q)))return rc;
        if ((rc = cats_native_flac_r(r, k, &u)))return rc;
        if (q > (UINT64_MAX >> k))return CATS_NATIVE_FLAC_INVALID;
        v = (q << k) | u;
        if (v > UINT64_C(4294967294))return CATS_NATIVE_FLAC_INVALID;
        samples[idx++] = (v & 1) ? -((int64_t)(v >> 1) +1) : (int64_t)(v >> 1);
      }
  }
  return idx == n ? 0 : CATS_NATIVE_FLAC_INVALID;
}
static inline int cats_native_flac_decode_frame_inspect(const uint8_t *data, size_t size, unsigned rate, unsigned bps, unsigned channels, int64_t *scratch, size_t scratch_len, int32_t *pcm, size_t pcm_len, unsigned *ns, size_t *consumed,
    cats_native_flac_subframe_cb inspect, void *user, cats_native_flac_rice_info *rice)
{
  cats_native_flac_br b;
  uint64_t x;
  unsigned sc, sr, chassign, n, c, i, bs;
  int rc;
  int64_t v;
  size_t hend;
  uint16_t crc;
  if (!data || !scratch || !pcm || !ns || !consumed || size < 10 || channels < 1||channels>8||bps<4 || bps > 32 || size > SIZE_MAX / 8)return CATS_NATIVE_FLAC_INVALID;
  b.p = data;
  b.n = size;
  b.bit = 0;
#define FR(N,V) do{if((rc=cats_native_flac_r(&b,(N),&(V))))return rc;}while(0)
  FR(14, x);
  if (x != 0x3ffe)return CATS_NATIVE_FLAC_INVALID;
  FR(1, x);
  if (x)return CATS_NATIVE_FLAC_INVALID;
  FR(1, x); /* variable/fixed */
  FR(4, x);
  bs = (unsigned)x;
  FR(4, x);
  sr = (unsigned)x;
  FR(4, x);
  chassign = (unsigned)x;
  FR(3, x);
  sc = (unsigned)x;
  FR(1, x);
  if (x)return CATS_NATIVE_FLAC_INVALID;
  if ((rc = cats_native_flac_utfr(&b, &x)))return rc;
  if (bs == 0)return CATS_NATIVE_FLAC_INVALID;
  if (bs == 1)n = 192;
  else if (bs >= 2 && bs <= 5)n = 576u << (bs - 2);
  else if (bs == 6 || bs == 7) {
    FR(bs == 6 ? 8 : 16, x);
    n = (unsigned)x + 1;
  } else n = 256u << (bs - 8);
  if (n < 1 || n > 65535)return CATS_NATIVE_FLAC_INVALID;
  if (sr == 12) {
    FR(8, x);
    if (rate != (unsigned)x * 1000)return CATS_NATIVE_FLAC_INVALID;
  } else if (sr == 13) {
    FR(16, x);
    if (rate != (unsigned)x)return CATS_NATIVE_FLAC_INVALID;
  } else if (sr == 14) {
    FR(16, x);
    if (rate != (unsigned)x * 10)return CATS_NATIVE_FLAC_INVALID;
  } else if (sr == 15)return CATS_NATIVE_FLAC_INVALID;
  else if (sr) {
    static const unsigned rates[12] = {0, 88200, 176400, 192000, 8000, 16000, 22050, 24000, 32000, 44100, 48000, 96000};
    if (rate != rates[sr])return CATS_NATIVE_FLAC_INVALID;
  }
  if (chassign <= 7) {
    if (chassign + 1 != channels)return CATS_NATIVE_FLAC_INVALID;
  } else if (chassign > 10 || channels != 2)return CATS_NATIVE_FLAC_INVALID;
  {
    static const unsigned bs_code[8] = {0, 8, 12, 0, 16, 20, 24, 32};
    if (sc && (sc >= 8 || !bs_code[sc] || bs_code[sc] != bps))return CATS_NATIVE_FLAC_INVALID;
  }
  if (n > (scratch_len / channels) || n > (pcm_len / channels))return CATS_NATIVE_FLAC_NO_SPACE;
  if (b.bit & 7)return CATS_NATIVE_FLAC_INVALID;
  hend = b.bit >> 3;
  FR(8, x);
  if ((uint8_t)x != cats_native_flac_crc8(data, hend))return CATS_NATIVE_FLAC_CRC;
  for (c = 0; c < channels; c++) {
    unsigned sbps = bps + (chassign >= 8 && chassign <= 10 && ((chassign == 8 && c == 1) || (chassign == 9 && c == 0) || (chassign == 10 && c == 1)));
    unsigned st, wasted = 0, order = 0, precision, shift;
    int64_t *a = scratch + (size_t)c * n, coefs[32];
    FR(1, x);
    if (x)return CATS_NATIVE_FLAC_INVALID;
    FR(6, x);
    st = (unsigned)x;
    FR(1, x);
    if (x) {
      do {
        FR(1, x);
        wasted++;
        if (wasted > sbps)return CATS_NATIVE_FLAC_INVALID;
      } while (!x);
    }
    if (wasted >= sbps || sbps - wasted > 33)return CATS_NATIVE_FLAC_INVALID;
    sbps -= wasted;
    if (st == 0) {
      FR(sbps, x);
      v = cats_native_flac_sign(x, sbps);
      for (i = 0; i < n; i++)a[i] = v;
    } else if (st == 1) {
      for (i = 0; i < n; i++) {
        FR(sbps, x);
        a[i] = cats_native_flac_sign(x, sbps);
      }
    } else if ((st >= 8 && st <= 12) || (st >= 32 && st <= 63)) {
      order = (st <= 12) ? st - 8 : st - 31;
      if (order > n)return CATS_NATIVE_FLAC_INVALID;
      for (i = 0; i < order; i++) {
        FR(sbps, x);
        a[i] = cats_native_flac_sign(x, sbps);
      }
      if (st >= 32) {
        FR(4, x);
        precision = (unsigned)x + 1;
        if (precision == 16)return CATS_NATIVE_FLAC_INVALID;
        FR(5, x);
        shift = (unsigned)x;
        if (shift > 15)return CATS_NATIVE_FLAC_INVALID;
        for (i = 0; i < order; i++) {
          FR(precision, x);
          coefs[i] = cats_native_flac_sign(x, precision);
        }
      } else {
        precision = 0;
        shift = 0;
      }
      if ((rc = cats_native_flac_residual(&b, a, n, order, inspect ? rice : NULL)))return rc;
      if (inspect) {
        cats_native_flac_subframe_info info = {st, wasted, sbps, order, precision, (int)shift, a, coefs, rice};
        if (inspect(user, c, n, &info))return CATS_NATIVE_FLAC_NO_SPACE;
      }
      for (i = order; i < n; i++) {
        int64_t p = 0;
        if (st <= 12) {
          switch (order) {
          case 0:
            p = 0;
            break;
          case 1:
            p = a[i - 1];
            break;
          case 2:
            p = 2 * a[i - 1] - a[i - 2];
            break;
          case 3:
            p = 3 * a[i - 1] - 3 * a[i - 2] + a[i - 3];
            break;
          case 4:
            p = 4 * a[i - 1] - 6 * a[i - 2] + 4 * a[i - 3] - a[i - 4];
            break;
          }
        } else {
          unsigned j;
          /* a[] is range-checked as it is produced (warm-up samples are read as sbps-bit
           * signed values), so no per-tap check is needed to keep the sum bounded. */
          const int64_t *ap = a + i - 1;
          for (j = 0; j < order; j++)p += coefs[j] * ap[-(long)j];
          p = cats_flac_exact_floor(p, shift);
        }
        a[i] += p;
        if (a[i] < -(INT64_C(1) << (sbps - 1)) || a[i] >= (INT64_C(1) << (sbps - 1)))return CATS_NATIVE_FLAC_INVALID;
      }
    } else return CATS_NATIVE_FLAC_INVALID;
    if (inspect && st <= 1) {
      cats_native_flac_subframe_info info = {st, wasted, sbps, 0, 0, 0, a, NULL, NULL};
      if (inspect(user, c, n, &info))return CATS_NATIVE_FLAC_NO_SPACE;
    }
    /* Raw and warm-up values came from sbps bits. Predicted samples
     * were checked during reconstruction, before use as history. */
    if (wasted)
      for (i = 0; i < n; i++) a[i] *= INT64_C(1) << wasted;
  }
  while (b.bit & 7) {
    FR(1, x);
    if (x)return CATS_NATIVE_FLAC_INVALID;
  }
  hend = b.bit >> 3;
  FR(16, x);
  crc = cats_native_flac_crc16(data, hend);
  if ((uint16_t)x != crc)return CATS_NATIVE_FLAC_CRC;
  for (i = 0; i < n; i++) {
    if (chassign >= 8) {
      int64_t a = scratch[i], s = scratch[n + i], l, r;
      if (chassign == 8) {
        l = a;
        r = a - s;
      } else if (chassign == 9) {
        r = s;
        l = r + a;
      } else {
        l = a + ((s & 1) ? ((s + 1) / 2) : (s / 2));
        r = l - s;
      }
      if (l < -(INT64_C(1) << (bps - 1)) || l >= (INT64_C(1) << (bps - 1)) || r < -(INT64_C(1) << (bps - 1)) || r >= (INT64_C(1) << (bps - 1)))return CATS_NATIVE_FLAC_INVALID;
      pcm[(size_t)i * channels] = (int32_t)l;
      pcm[(size_t)i * channels + 1] = (int32_t)r;
    } else for (c = 0; c < channels; c++) {
        v = scratch[(size_t)c * n + i];
        if (v < INT32_MIN || v > INT32_MAX)return CATS_NATIVE_FLAC_INVALID;
        pcm[(size_t)i * channels + c] = (int32_t)v;
      }
  }
  *ns = n;
  *consumed = b.bit >> 3;
  return 0;
#undef FR
}

static inline int cats_native_flac_decode_frame(const uint8_t *data, size_t size, unsigned rate, unsigned bps, unsigned channels, int64_t *scratch, size_t scratch_len, int32_t *pcm, size_t pcm_len, unsigned *ns, size_t *consumed)
{
  return cats_native_flac_decode_frame_inspect(data, size, rate, bps, channels, scratch, scratch_len,
         pcm, pcm_len, ns, consumed, NULL, NULL, NULL);
}
#endif
#endif

/* Container helpers, same implementation macro as the frame encoder/decoder. */
#ifdef CATS_NATIVE_FLAC_IMPLEMENTATION
#ifndef CATS_NATIVE_FLAC_FILE_IMPLEMENTED
#define CATS_NATIVE_FLAC_FILE_IMPLEMENTED
static inline int cats_native_flac_encode_file(const int32_t *pcm, size_t frames, unsigned ch, unsigned bps,
    unsigned rate, unsigned block, unsigned flags,
    uint8_t *out, size_t cap, size_t *written)
{
  size_t at = 42, done = 0, bytes;
  int rc;
  if (written) * written = 0;
  if (!out || !written || (!pcm && frames) || !cap || block < 16 || block > 65535 ||
      ch < 1 || ch > 8 || bps < 4||bps>32 || !rate || rate > 1048575 ||
      frames > UINT64_C(0xfffffffff) || frames > SIZE_MAX / ch)return CATS_NATIVE_FLAC_INVALID;
  if (cap < 42)return CATS_NATIVE_FLAC_NO_SPACE;
  if ((rc = cats_native_flac_streaminfo(out, rate, ch, bps, frames, block)))return rc;
  while (done < frames) {
    unsigned n = (unsigned)((frames - done) < block ? (frames - done) : block);
    rc = cats_native_flac_encode_frame_ex(pcm + done * ch, ch, bps, n, done, flags, out + at, cap - at, &bytes);
    if (rc)return rc;
    if (bytes > cap - at)return CATS_NATIVE_FLAC_NO_SPACE;
    at += bytes;
    done += n;
  }
  *written = at;
  return CATS_NATIVE_FLAC_OK;
}

#endif
#endif

/* ---- end cats_native_flac.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_FLAC_PCM_OK 0
#define CATS_NATIVE_FLAC_PCM_INVALID (-1)
#define CATS_NATIVE_FLAC_PCM_TRUNCATED (-2)
#define CATS_NATIVE_FLAC_PCM_CAPACITY (-3)
#define CATS_NATIVE_FLAC_PCM_CRC (-4)
#define CATS_NATIVE_FLAC_PCM_MD5 (-5)
#define CATS_NATIVE_FLAC_PCM_SAMPLE_COUNT (-6)
#define CATS_NATIVE_FLAC_PCM_SINK (-7)
typedef struct {
  unsigned rate, channels, bits, max_block;
  uint64_t declared_frames, frames;
  unsigned md5_present, md5_verified;
  unsigned metadata_blocks, audio_frames;
} cats_native_flac_pcm_info;
typedef int (*cats_native_flac_pcm_sink)(void *user, const int32_t *interleaved, unsigned frames, unsigned channels);
/* C frame decoder's scratch and pcm require >= channels * max block
 * elements. Actual frame/block sizes are checked before writing.
 * STREAMINFO MD5 is verified when nonzero; FLAC frame CRC8+CRC16 always.
 * No allocation. The input bytes must remain live during the call.
 * callback receives one frame at a time, may be NULL for validation only.
 */
/* Encode a complete FLAC stream, including a populated STREAMINFO MD5.
 * This is a lossless wrapper over cats_native_flac_encode_file(), not a new lossy encoder.
 */
static inline int cats_native_flac_pcm_encode_file(const int32_t *pcm, size_t frames,
    unsigned channels, unsigned bits, unsigned rate, unsigned block_size, unsigned flags,
    uint8_t *out, size_t cap, size_t *written);
static inline int cats_native_flac_pcm_decode(const uint8_t *data, size_t bytes,
    int64_t *scratch, size_t scratch_elements,
    int32_t *pcm, size_t pcm_elements,
    cats_native_flac_pcm_sink sink, void *user, cats_native_flac_pcm_info *info);
#ifdef __cplusplus
}
#endif
#endif
#ifdef CATS_NATIVE_FLAC_PCM_IMPLEMENTATION
#ifndef CATS_NATIVE_FLAC_PCM_IMPLEMENTED
#define CATS_NATIVE_FLAC_PCM_IMPLEMENTED
#include <string.h>
typedef struct {
  uint32_t h[4];
  uint64_t count;
  uint8_t buf[64];
  size_t used;
} cats_native_flac_pcm__md5;
static uint32_t cats_native_flac_pcm__r32(uint32_t v, unsigned n)
{
  return (v << n)|(v>>(32 - n));
}
static void cats_native_flac_pcm__md5_block(cats_native_flac_pcm__md5 *s, const uint8_t *p)
{
  static const unsigned shifts[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
  };
  static const uint32_t k[64] = {
    0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu, 0x4787c62au, 0xa8304613u, 0xfd469501u,
    0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu, 0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u,
    0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau, 0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
    0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu, 0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au,
    0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu, 0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
    0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u, 0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
    0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
    0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u, 0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u
  };
  uint32_t w[16], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
  unsigned i;
  for (i = 0; i < 16; i++) {
    const uint8_t *q = p + 4 * i;
    w[i] = (uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24);
  }
  for (i = 0; i < 64; i++) {
    uint32_t f;
    unsigned g;
    if (i < 16) {
      f = (b & c) | (~b & d);
      g = i;
    } else if (i < 32) {
      f = (d & b) | (~d & c);
      g = (5 * i + 1) & 15;
    } else if (i < 48) {
      f = b ^ c ^ d;
      g = (3 * i + 5) & 15;
    } else {
      f = c ^ (b | ~d);
      g = (7 * i) & 15;
    }
    {
      uint32_t z = d;
      d = c;
      c = b;
      b = b + cats_native_flac_pcm__r32(a + f + k[i] + w[g], shifts[i]);
      a = z;
    }
  }
  s->h[0] += a;
  s->h[1] += b;
  s->h[2] += c;
  s->h[3] += d;
}
static void cats_native_flac_pcm__md5_init(cats_native_flac_pcm__md5 *s)
{
  memset(s, 0, sizeof(*s));
  s->h[0] = 0x67452301u;
  s->h[1] = 0xefcdab89u;
  s->h[2] = 0x98badcfeu;
  s->h[3] = 0x10325476u;
}
static void cats_native_flac_pcm__md5_update(cats_native_flac_pcm__md5 *s, const uint8_t *p, size_t n)
{
  s->count += (uint64_t)n;
  while (n) {
    size_t take = 64 - s->used;
    if (take > n)take = n;
    memcpy(s->buf + s->used, p, take);
    s->used += take;
    p += take;
    n -= take;
    if (s->used == 64) {
      cats_native_flac_pcm__md5_block(s, s->buf);
      s->used = 0;
    }
  }
}
static void cats_native_flac_pcm__md5_end(cats_native_flac_pcm__md5 *s, uint8_t out[16])
{
  uint64_t bits = s->count * 8;
  uint8_t padding[72];
  size_t n;
  memset(padding, 0, sizeof padding);
  padding[0] = 0x80;
  n = (s->used < 56) ? 56 - s->used : 120 - s->used;
  cats_native_flac_pcm__md5_update(s, padding, n);
  {
    unsigned i;
    for (i = 0; i < 8; i++)padding[i] = (uint8_t)(bits >> (8 * i));
  }
  cats_native_flac_pcm__md5_update(s, padding, 8);
  {
    unsigned i;
    for (i = 0; i < 4; i++) {
      uint32_t v = s->h[i];
      out[4 * i] = (uint8_t)v;
      out[4 * i + 1] = (uint8_t)(v >> 8);
      out[4 * i + 2] = (uint8_t)(v >> 16);
      out[4 * i + 3] = (uint8_t)(v >> 24);
    }
  }
}
static int cats_native_flac_pcm__core(const uint8_t *data, size_t bytes,
                                      int64_t *scratch, size_t scratch_elements, int32_t *pcm, size_t pcm_elements,
                                      cats_native_flac_pcm_sink sink, void *user, cats_native_flac_pcm_info *info)
{
  cats_native_flac_pcm_info result;
  cats_native_flac_pcm__md5 state;
  size_t at = 4;
  uint8_t expected_md5[16], actual_md5[16];
  unsigned rate, channels, bits, block;
  uint64_t total;
  int have_md5 = 0, first = 1, last = 0, rc;
  if (!data || !scratch || !pcm || !info || bytes < 42 || memcmp(data, "fLaC", 4))return CATS_NATIVE_FLAC_PCM_INVALID;
  memset(&result, 0, sizeof result);
  memset(expected_md5, 0, sizeof expected_md5);
  if (cats_native_flac_read_streaminfo(data, bytes, &rate, &channels, &bits, &total, &block))return CATS_NATIVE_FLAC_PCM_INVALID;
  if (!rate || rate > 1048575 || channels < 1 || channels > 8 || bits < 4||bits>32 || block < 16 || block > 65535)return CATS_NATIVE_FLAC_PCM_INVALID;
  if ((size_t)block > scratch_elements / channels || (size_t)block > pcm_elements / channels)return CATS_NATIVE_FLAC_PCM_CAPACITY;
  result.rate = rate;
  result.channels = channels;
  result.bits = bits;
  result.max_block = block;
  result.declared_frames = total;
  cats_native_flac_pcm__md5_init(&state);
  while (!last) {
    size_t len;
    unsigned type;
    if (at > bytes || bytes - at < 4)return CATS_NATIVE_FLAC_PCM_TRUNCATED;
    last = (data[at] & 128) != 0;
    type = data[at] & 127;
    len = ((size_t)data[at + 1] << 16) | ((size_t)data[at + 2] << 8) | data[at + 3];
    if (type == 127 || len > bytes - at - 4)return CATS_NATIVE_FLAC_PCM_INVALID;
    if (first) {
      if (type != 0 || len != 34)return CATS_NATIVE_FLAC_PCM_INVALID;
      memcpy(expected_md5, data + at + 4 + 18, 16);
      {
        unsigned j;
        for (j = 0; j < 16; j++)have_md5 |= expected_md5[j] != 0;
      }
    } else if (type == 0)return CATS_NATIVE_FLAC_PCM_INVALID;
    first = 0;
    result.metadata_blocks++;
    at += 4 + len;
  }
  result.md5_present = have_md5 ? 1u : 0u;
  while (at < bytes) {
    unsigned ns = 0;
    size_t consumed = 0, j, count;
    uint8_t packed[4096];
    size_t occupied = 0;
    rc = cats_native_flac_decode_frame(data + at, bytes - at, rate, bits, channels,
                                       scratch, scratch_elements, pcm, pcm_elements, &ns, &consumed);
    if (rc == CATS_NATIVE_FLAC_NO_SPACE)return CATS_NATIVE_FLAC_PCM_CAPACITY;
    if (rc == CATS_NATIVE_FLAC_CRC)return CATS_NATIVE_FLAC_PCM_CRC;
    if (rc)return CATS_NATIVE_FLAC_PCM_INVALID;
    if (!consumed || consumed > bytes - at || ns == 0 || result.frames > UINT64_MAX - ns)return CATS_NATIVE_FLAC_PCM_INVALID;
    if (total && result.frames + ns > total)return CATS_NATIVE_FLAC_PCM_SAMPLE_COUNT;
    count = (size_t)ns * channels;
    /* FLAC MD5 uses little-endian signed PCM of the actual bit depth. */
    for (j = 0; j < count; j++) {
      uint32_t sample = (uint32_t)pcm[j];
      unsigned k, width = (bits + 7) / 8;
      for (k = 0; k < width; k++) {
        if (occupied == sizeof packed) {
          cats_native_flac_pcm__md5_update(&state, packed, occupied);
          occupied = 0;
        }
        packed[occupied++] = (uint8_t)(sample >> (8 * k));
      }
    }
    if (occupied)cats_native_flac_pcm__md5_update(&state, packed, occupied);
    if (sink && sink(user, pcm, ns, channels))return CATS_NATIVE_FLAC_PCM_SINK;
    result.frames += ns;
    result.audio_frames++;
    at += consumed;
  }
  if (total && total != result.frames)return CATS_NATIVE_FLAC_PCM_SAMPLE_COUNT;
  if (!result.audio_frames && result.frames != 0)return CATS_NATIVE_FLAC_PCM_INVALID;
  cats_native_flac_pcm__md5_end(&state, actual_md5);
  if (have_md5 && memcmp(expected_md5, actual_md5, 16))return CATS_NATIVE_FLAC_PCM_MD5;
  result.md5_verified = have_md5 ? 1u : 0u;
  *info = result;
  return CATS_NATIVE_FLAC_PCM_OK;
}
static inline int cats_native_flac_pcm_encode_file(const int32_t *pcm, size_t frames,
    unsigned channels, unsigned bits, unsigned rate, unsigned block_size, unsigned flags,
    uint8_t *out, size_t cap, size_t *written)
{
  cats_native_flac_pcm__md5 md5;
  uint8_t hash[16], buf[4096];
  size_t n = 0, total, i;
  int rc;
  if (written) * written = 0;
  if (!written || !out || (!pcm && frames) || channels < 1 || channels > 8 || bits < 4 || bits > 32 ||
      frames > SIZE_MAX / channels)return CATS_NATIVE_FLAC_PCM_INVALID;
  rc = cats_native_flac_encode_file(pcm, frames, channels, bits, rate, block_size, flags, out, cap, &total);
  if (rc)return rc;
  if (total < 42)return CATS_NATIVE_FLAC_PCM_INVALID;
  cats_native_flac_pcm__md5_init(&md5);
  for (i = 0; i < frames * channels; i++) {
    uint32_t sample = (uint32_t)pcm[i];
    unsigned j, width = (bits + 7) / 8;
    for (j = 0; j < width; j++) {
      if (n == sizeof buf) {
        cats_native_flac_pcm__md5_update(&md5, buf, n);
        n = 0;
      }
      buf[n++] = (uint8_t)(sample >> (8 * j));
    }
  }
  if (n)cats_native_flac_pcm__md5_update(&md5, buf, n);
  cats_native_flac_pcm__md5_end(&md5, hash);
  memcpy(out + 26, hash, 16);
  *written = total;
  return CATS_NATIVE_FLAC_PCM_OK;
}
static inline int cats_native_flac_pcm_decode(const uint8_t *data, size_t bytes,
    int64_t *scratch, size_t scratch_elements, int32_t *pcm, size_t pcm_elements,
    cats_native_flac_pcm_sink sink, void *user, cats_native_flac_pcm_info *info)
{
  if (info)memset(info, 0, sizeof(*info));
  return cats_native_flac_pcm__core(data, bytes, scratch, scratch_elements, pcm, pcm_elements, sink, user, info);
}
#endif
#endif

/* SPDX-License-Identifier: MPL-2.0
 * cats_flac.h - streaming lossless FLAC with MD5 STREAMINFO.
 * Wraps the existing native cats_native_flac.h encoder (fixed/LPC/Rice/wasted bits).
 * C99/C++11; zero allocations and no third-party codec libraries.
 * Define CATS_NATIVE_FLAC_IMPLEMENTATION in exactly one translation unit as usual.
 * Output each frame to caller-owned memory and patch STREAMINFO MD5 on finish.
 * Stream must write full blocks except the final short block.
 * Reference: RFC 9639 and Filmcraft crates/flac.
 */
#ifndef CATS_NATIVE_FLAC_STREAM_ENCODE_H
#define CATS_NATIVE_FLAC_STREAM_ENCODE_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ---- inlined from cats_native_flac.h ---- */
/* dependency provided above: cats_native_flac.h */

/* ---- end cats_native_flac.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_FLAC_STREAM_BAD_ARGUMENT (-1)
#define CATS_NATIVE_FLAC_STREAM_CAPACITY (-3)
#define CATS_NATIVE_FLAC_STREAM_LIMIT (-4)
#define CATS_NATIVE_FLAC_STREAM_INCOMPLETE (-5)
typedef struct {
  uint32_t h[4];
  uint64_t count;
  uint8_t buf[64];
  size_t used;
} cats_native_flac_stream__md5;
static uint32_t cats_native_flac_stream__r32(uint32_t v, unsigned n)
{
  return (v << n)|(v>>(32 - n));
}
static void cats_native_flac_stream__md5_block(cats_native_flac_stream__md5 *s, const uint8_t *p)
{
  static const unsigned shifts[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
  };
  static const uint32_t k[64] = {
    0xd76aa478u, 0xe8c7b756u, 0x242070dbu, 0xc1bdceeeu, 0xf57c0fafu, 0x4787c62au, 0xa8304613u, 0xfd469501u,
    0x698098d8u, 0x8b44f7afu, 0xffff5bb1u, 0x895cd7beu, 0x6b901122u, 0xfd987193u, 0xa679438eu, 0x49b40821u,
    0xf61e2562u, 0xc040b340u, 0x265e5a51u, 0xe9b6c7aau, 0xd62f105du, 0x02441453u, 0xd8a1e681u, 0xe7d3fbc8u,
    0x21e1cde6u, 0xc33707d6u, 0xf4d50d87u, 0x455a14edu, 0xa9e3e905u, 0xfcefa3f8u, 0x676f02d9u, 0x8d2a4c8au,
    0xfffa3942u, 0x8771f681u, 0x6d9d6122u, 0xfde5380cu, 0xa4beea44u, 0x4bdecfa9u, 0xf6bb4b60u, 0xbebfbc70u,
    0x289b7ec6u, 0xeaa127fau, 0xd4ef3085u, 0x04881d05u, 0xd9d4d039u, 0xe6db99e5u, 0x1fa27cf8u, 0xc4ac5665u,
    0xf4292244u, 0x432aff97u, 0xab9423a7u, 0xfc93a039u, 0x655b59c3u, 0x8f0ccc92u, 0xffeff47du, 0x85845dd1u,
    0x6fa87e4fu, 0xfe2ce6e0u, 0xa3014314u, 0x4e0811a1u, 0xf7537e82u, 0xbd3af235u, 0x2ad7d2bbu, 0xeb86d391u
  };
  uint32_t w[16], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
  unsigned i;
  for (i = 0; i < 16; i++) {
    const uint8_t *q = p + 4 * i;
    w[i] = (uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24);
  }
  for (i = 0; i < 64; i++) {
    uint32_t f;
    unsigned g;
    if (i < 16) {
      f = (b & c) | (~b & d);
      g = i;
    } else if (i < 32) {
      f = (d & b) | (~d & c);
      g = (5 * i + 1) & 15;
    } else if (i < 48) {
      f = b ^ c ^ d;
      g = (3 * i + 5) & 15;
    } else {
      f = c ^ (b | ~d);
      g = (7 * i) & 15;
    }
    {
      uint32_t z = d;
      d = c;
      c = b;
      b = b + cats_native_flac_stream__r32(a + f + k[i] + w[g], shifts[i]);
      a = z;
    }
  }
  s->h[0] += a;
  s->h[1] += b;
  s->h[2] += c;
  s->h[3] += d;
}
static void cats_native_flac_stream__md5_init(cats_native_flac_stream__md5 *s)
{
  memset(s, 0, sizeof(*s));
  s->h[0] = 0x67452301u;
  s->h[1] = 0xefcdab89u;
  s->h[2] = 0x98badcfeu;
  s->h[3] = 0x10325476u;
}
static void cats_native_flac_stream__md5_update(cats_native_flac_stream__md5 *s, const uint8_t *p, size_t n)
{
  s->count += (uint64_t)n;
  while (n) {
    size_t take = 64 - s->used;
    if (take > n)take = n;
    memcpy(s->buf + s->used, p, take);
    s->used += take;
    p += take;
    n -= take;
    if (s->used == 64) {
      cats_native_flac_stream__md5_block(s, s->buf);
      s->used = 0;
    }
  }
}
static void cats_native_flac_stream__md5_end(cats_native_flac_stream__md5 *s, uint8_t out[16])
{
  uint64_t bits = s->count * 8;
  uint8_t padding[72];
  size_t n;
  memset(padding, 0, sizeof padding);
  padding[0] = 0x80;
  n = (s->used < 56) ? 56 - s->used : 120 - s->used;
  cats_native_flac_stream__md5_update(s, padding, n);
  {
    unsigned i;
    for (i = 0; i < 8; i++)padding[i] = (uint8_t)(bits >> (8 * i));
  }
  cats_native_flac_stream__md5_update(s, padding, 8);
  {
    unsigned i;
    for (i = 0; i < 4; i++) {
      uint32_t v = s->h[i];
      out[4 * i] = (uint8_t)v;
      out[4 * i + 1] = (uint8_t)(v >> 8);
      out[4 * i + 2] = (uint8_t)(v >> 16);
      out[4 * i + 3] = (uint8_t)(v >> 24);
    }
  }
}

typedef struct {
  unsigned rate, channels, bits, block_size, flags;
  unsigned final_block_seen;
  uint64_t total_samples, expected_samples, blocks;
  cats_native_flac_stream__md5 md5;
} cats_native_flac_stream_encoder;

static inline int cats_native_flac_stream_init(cats_native_flac_stream_encoder *s,
    unsigned rate, unsigned channels, unsigned bits, unsigned block_size,
    uint64_t expected_samples, unsigned flags)
{
  if (!s || !rate || rate > 655350u || channels < 1u || channels > 8u ||
      (bits < 4u || bits > 32u) ||
      block_size < 16u || block_size > 65535u || expected_samples >= (UINT64_C(1) << 36))
    return CATS_NATIVE_FLAC_STREAM_BAD_ARGUMENT;
  memset(s, 0, sizeof *s);
  s->rate = rate;
  s->channels = channels;
  s->bits = bits;
  s->block_size = block_size;
  s->expected_samples = expected_samples;
  s->flags = flags;
  cats_native_flac_stream__md5_init(&s->md5);
  return 0;
}


/* Write one block. A block smaller than block_size MUST be the last block.
 * The caller must supply at least the encoded-size buffer required by cats_native_flac.h.
 * On successful encode, update MD5 for the uncompressed PCM using canonical
 * little-endian signed sample bytes. On error, stream state is unchanged.
 * sample_frames may be <16 only for the final block. */
static inline int cats_native_flac_stream_push(cats_native_flac_stream_encoder *s,
    const int32_t *pcm, unsigned sample_frames,
    uint8_t *out, size_t cap, size_t *written)
{
  size_t bytes = 0;
  uint64_t count;
  unsigned i, c, k;
  int rc;
  if (written) * written = 0;
  if (!s || !pcm || !out || !written || !s->rate ||
      !sample_frames || sample_frames > s->block_size || s->final_block_seen ||
      s->total_samples > UINT64_C(0xfffffffff) - sample_frames ||
      (s->expected_samples && sample_frames > s->expected_samples - s->total_samples))
    return CATS_NATIVE_FLAC_STREAM_BAD_ARGUMENT;
  if (cap < 16u) return CATS_NATIVE_FLAC_STREAM_CAPACITY;
  count = s->total_samples + sample_frames;
  if (s->expected_samples && sample_frames < s->block_size && count != s->expected_samples)
    return CATS_NATIVE_FLAC_STREAM_INCOMPLETE;
  if (s->bits < 32u) {
    int64_t min = -(INT64_C(1) << (s->bits - 1u)), max = (INT64_C(1) << (s->bits - 1u)) - 1;
    for (i = 0; i < sample_frames * s->channels; ++i)
      if ((int64_t)pcm[i] < min || (int64_t)pcm[i] > max)
        return CATS_NATIVE_FLAC_STREAM_BAD_ARGUMENT;
  }
  rc = cats_native_flac_encode_frame_ex(pcm, s->channels, s->bits, sample_frames, s->total_samples,
                                        s->flags, out, cap, &bytes);
  if (rc)return rc;
  /* PCM bytes as represented in FLAC's STREAMINFO MD5 rule. */
  for (i = 0; i < sample_frames; ++i)for (c = 0; c < s->channels; ++c) {
      uint32_t val = (uint32_t)pcm[i * s->channels + c];
      uint8_t le[4];
      for (k = 0; k < (s->bits + 7u) / 8u; ++k) le[k] = (uint8_t)(val >> (k * 8u));
      cats_native_flac_stream__md5_update(&s->md5, le, (s->bits + 7u) / 8u);
    }
  s->total_samples = count;
  s->blocks++;
  if (sample_frames < s->block_size)s->final_block_seen = 1u;
  *written = bytes;
  return 0;
}

/* Finalize MD5 without changing source state; patch existing header after
 * streaming (seekable outputs) or return MD5 separately to a caller.
 * A second finalize produces the same result; no reinitialization needed. */
static inline int cats_native_flac_stream_finish(const cats_native_flac_stream_encoder *s,
    uint8_t header[42])
{
  cats_native_flac_stream__md5 copy;
  if (!s || !header || !s->rate) return CATS_NATIVE_FLAC_STREAM_BAD_ARGUMENT;
  if (s->expected_samples && s->total_samples != s->expected_samples)
    return CATS_NATIVE_FLAC_STREAM_INCOMPLETE;
  if (cats_native_flac_streaminfo(header, s->rate, s->channels, s->bits,
                                  s->expected_samples ? s->expected_samples : s->total_samples,
                                  s->block_size)) return CATS_NATIVE_FLAC_STREAM_BAD_ARGUMENT;
  copy = s->md5;
  cats_native_flac_stream__md5_end(&copy, header + 26u);
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_NATIVE_FLAC_STREAM_ENCODE_H */

/* v1419 indexed FLAC encoder and bounded sample-range decoding (RFC 9639).
 * Full decode verifies STREAMINFO MD5; range decode verifies frame CRCs only.
 * Optional adaptive splitting is exact within the dyadic partition tree. */
#ifndef CATS_FLAC_INDEXED_V1419_H
#define CATS_FLAC_INDEXED_V1419_H
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif
#if defined(CATS_NATIVE_FLAC_IMPLEMENTATION) && defined(CATS_NATIVE_FLAC_PCM_IMPLEMENTATION) && !defined(CATS_FLAC_INDEXED_V1419_IMPLEMENTED)
#define CATS_FLAC_INDEXED_V1419_IMPLEMENTED
static void cats_flac_ix_be(uint8_t *p, uint64_t value, unsigned n)
{
  unsigned i;
  for (i = 0; i < n; i++)p[n - 1 - i] = (uint8_t)(value >> (8 * i));
}
static uint64_t cats_flac_ix_get(const uint8_t *p, unsigned n)
{
  uint64_t v = 0;
  unsigned i;
  for (i = 0; i < n; i++)v = (v << 8) | p[i];
  return v;
}


static int cats_flac_ix_number(const uint8_t *p, size_t n, unsigned block, uint64_t *sample)
{
  cats_native_flac_br b;
  uint64_t v;
  int rc;
  if (n < 5 || n > SIZE_MAX / 8 || p[0] != 0xff || (p[1] & 0xfe) != 0xf8)return CATS_NATIVE_FLAC_INVALID;
  b.p = p;
  b.n = n;
  b.bit = 32;
  if ((rc = cats_native_flac_utfr(&b, &v)))return rc;
  if (p[1] & 1) {
    if (v > UINT64_C(0xfffffffff))return CATS_NATIVE_FLAC_INVALID;
    *sample = v;
  } else {
    if (v > UINT32_C(0x7fffffff))return CATS_NATIVE_FLAC_INVALID;
    *sample = v * block;
  }
  return 0;
}

#endif

/* v1510: measured variable-block FLAC shortest-path encoder, MPL-2.0.
 * Every edge uses the existing standard exact frame encoder (RFC 9639).
 * Candidate boundaries: group start, step multiples, group end, plus the
 * legacy depth-3 dyadic tree. Independent
 * groups bound search; no claim of a global optimum over arbitrary boundaries. */
#ifndef CATS_FLAC_GRID_V1510_H
#define CATS_FLAC_GRID_V1510_H
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif
#if defined(CATS_NATIVE_FLAC_IMPLEMENTATION) && defined(CATS_NATIVE_FLAC_PCM_IMPLEMENTATION) && !defined(CATS_FLAC_GRID_V1510_IMPLEMENTED)
#define CATS_FLAC_GRID_V1510_IMPLEMENTED


#endif

/* v1419: FLAC-in-ISO BMFF, fLaC sample entry / dfLa metadata. MPL-2.0.
 * One nonfragmented local FLAC track, one complete FLAC frame per sample.
 * Wrap and unwrap preserve compressed packets and FLAC native metadata.
 * Both validate all frame CRCs, sample counts and a present STREAMINFO MD5.
 * Caller supplies output; *used=0 on error. No external media libraries. */
#ifndef CATS_FLAC_MP4_V1419_H
#define CATS_FLAC_MP4_V1419_H
#ifdef __cplusplus
extern "C" {
#endif
static inline int cats_flac_mp4_wrap(const uint8_t *flac, size_t bytes, uint8_t *out, size_t cap, size_t *used);
static inline int cats_flac_mp4_unwrap(const uint8_t *mp4, size_t bytes, uint8_t *out, size_t cap, size_t *used);
#ifdef __cplusplus
}
#endif
#endif
#if defined(CATS_NATIVE_FLAC_IMPLEMENTATION) && defined(CATS_NATIVE_FLAC_PCM_IMPLEMENTATION) && !defined(CATS_FLAC_MP4_V1419_IMPLEMENTED)
#define CATS_FLAC_MP4_V1419_IMPLEMENTED
#define CATS_FMP4_TAG(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_fmp4_writer;
static void cats_fmp4_put(cats_fmp4_writer *w, const void *p, size_t n)
{
  if (w->bad || n > w->cap - w->n) {
    w->bad = 1;
    return;
  }
  if (p)memcpy(w->p + w->n, p, n);
  else memset(w->p + w->n, 0, n);
  w->n += n;
}
static void cats_fmp4_be(cats_fmp4_writer *w, uint64_t v, unsigned n)
{
  uint8_t b[8];
  cats_flac_ix_be(b, v, n);
  cats_fmp4_put(w, b, n);
}
static size_t cats_fmp4_begin(cats_fmp4_writer *w, const char *name)
{
  size_t at = w->n;
  cats_fmp4_be(w, 0, 4);
  cats_fmp4_put(w, name, 4);
  return at;
}
static void cats_fmp4_end(cats_fmp4_writer *w, size_t at)
{
  if (w->bad || w->n - at > UINT32_MAX) {
    w->bad = 1;
    return;
  }
  cats_flac_ix_be(w->p + at, w->n - at, 4);
}
static void cats_fmp4_matrix(cats_fmp4_writer *w)
{
  unsigned i;
  for (i = 0; i < 9; i++)cats_fmp4_be(w, i == 0 || i == 4 ? 0x10000 : i == 8 ? 0x40000000 : 0, 4);
}
static void cats_fmp4_md5_feed(cats_native_flac_pcm__md5 *md5, const int32_t *pcm, size_t n, unsigned bits)
{
  uint8_t buf[4096];
  size_t at = 0, i;
  unsigned k, width = (bits + 7) / 8;
  for (i = 0; i < n; i++) {
    uint32_t v = (uint32_t)pcm[i];
    for (k = 0; k < width; k++) {
      buf[at++] = (uint8_t)(v >> (8 * k));
      if (at == sizeof(buf)) {
        cats_native_flac_pcm__md5_update(md5, buf, at);
        at = 0;
      }
    }
  }
  if (at)cats_native_flac_pcm__md5_update(md5, buf, at);
}
static int cats_fmp4_md5_check(cats_native_flac_pcm__md5 *md5, const uint8_t *expected)
{
  uint8_t hash[16];
  unsigned i, have = 0;
  for (i = 0; i < 16; i++)have |= expected[i];
  cats_native_flac_pcm__md5_end(md5, hash);
  return !have || !memcmp(expected, hash, 16) ? 0 : CATS_NATIVE_FLAC_PCM_MD5;
}
static unsigned cats_fmp4_rate16(unsigned rate)
{
  unsigned d;
  if (rate <= 65535)return rate;
  for (d = 2; d <= rate / 16 + 1; d++)if (rate % d == 0 && rate / d <= 65535)return rate / d;
  return 65535;
}
static inline int cats_flac_mp4_wrap(const uint8_t *flac, size_t bytes, uint8_t *out, size_t cap, size_t *used)
{
  unsigned rate, ch, bits, block, ns;
  uint64_t total = 0, done = 0, num;
  size_t audio, at, len, packets = 0, maxpackets, i, runs = 0;
  uint32_t *sizes = NULL,*dur = NULL;
  int64_t *scratch = NULL;
  int32_t *pcm = NULL;
  cats_native_flac_pcm__md5 md5;
  int rc = CATS_NATIVE_FLAC_INVALID;
  cats_fmp4_writer w;
  size_t box, moov, trak, mdia, minf, stbl, sub, entry, mdat;
  if (used) * used = 0;
  if (!flac || !out || !used || bytes > UINT32_MAX || cap > UINT32_MAX || cats_native_flac_read_streaminfo(flac, bytes, &rate, &ch, &bits, &total, &block) || !rate || ch < 1 || ch > 8 || bits < 4||bits>32 || block < 16 || cats_native_flac_audio_offset(flac, bytes, &audio) || audio >= bytes)return rc;
  for (at = 4; at < audio;) {
    size_t n = (size_t)cats_flac_ix_get(flac + at + 1, 3);
    if ((flac[at] & 127) == 127 || (at > 4 && (flac[at] & 127) == 0))return rc;
    at += 4 + n;
  }
  maxpackets = (bytes - audio) / 10 + 1;
  if (maxpackets > SIZE_MAX / sizeof(*sizes))return rc;
  sizes = (uint32_t*)malloc(maxpackets * sizeof(*sizes));
  dur = (uint32_t*)malloc(maxpackets * sizeof(*dur));
  scratch = (int64_t*)malloc((size_t)block * ch * sizeof(*scratch));
  pcm = (int32_t*)malloc((size_t)block * ch * sizeof(*pcm));
  if (!sizes || !dur || !scratch || !pcm) {
    rc = CATS_NATIVE_FLAC_NO_SPACE;
    goto fail;
  }
  cats_native_flac_pcm__md5_init(&md5);
  for (at = audio; at < bytes; at += len) {
    if (packets >= maxpackets || cats_flac_ix_number(flac + at, bytes - at, block, &num) || num != done)goto fail;
    rc = cats_native_flac_decode_frame(flac + at, bytes - at, rate, bits, ch, scratch, (size_t)block * ch, pcm, (size_t)block * ch, &ns, &len);
    if (rc)goto fail;
    rc = CATS_NATIVE_FLAC_INVALID;
    if (!len || len > UINT32_MAX || !ns || ns > block || done > UINT64_C(0xfffffffff) - ns)goto fail;
    sizes[packets] = (uint32_t)len;
    dur[packets] = (uint32_t)ns;
    if (!packets || dur[packets - 1] != ns)runs++;
    packets++;
    done += ns;
    cats_fmp4_md5_feed(&md5, pcm, (size_t)ns * ch, bits);
  }
  if (!packets || packets > UINT32_MAX || (total && total != done))goto fail;
  if ((rc = cats_fmp4_md5_check(&md5, flac + 26)))goto fail;
  w.p = out;
  w.n = 0;
  w.cap = cap;
  w.bad = 0;
#define B(N,V) cats_fmp4_be(&w,(V),(N))
#define Z(N) cats_fmp4_put(&w,NULL,(N))
#define S(P,N) cats_fmp4_put(&w,(P),(N))
  box = cats_fmp4_begin(&w, "ftyp");
  S("isom", 4);
  B(4, 0x200);
  S("isomiso2mp41", 12);
  cats_fmp4_end(&w, box);
  box = cats_fmp4_begin(&w, "mdat");
  mdat = w.n;
  S(flac + audio, bytes - audio);
  cats_fmp4_end(&w, box);
  moov = cats_fmp4_begin(&w, "moov");
  box = cats_fmp4_begin(&w, "mvhd");
  B(4, 0x01000000);
  Z(16);
  B(4, rate);
  B(8, done);
  B(4, 0x10000);
  B(2, 0x100);
  Z(10);
  cats_fmp4_matrix(&w);
  Z(24);
  B(4, 2);
  cats_fmp4_end(&w, box);
  trak = cats_fmp4_begin(&w, "trak");
  box = cats_fmp4_begin(&w, "tkhd");
  B(4, 0x01000007);
  Z(16);
  B(4, 1);
  Z(4);
  B(8, done);
  Z(12);
  B(2, 0x100);
  Z(2);
  cats_fmp4_matrix(&w);
  Z(8);
  cats_fmp4_end(&w, box);
  mdia = cats_fmp4_begin(&w, "mdia");
  box = cats_fmp4_begin(&w, "mdhd");
  B(4, 0x01000000);
  Z(16);
  B(4, rate);
  B(8, done);
  B(2, 0x55c4);
  Z(2);
  cats_fmp4_end(&w, box);
  box = cats_fmp4_begin(&w, "hdlr");
  Z(8);
  S("soun", 4);
  Z(12);
  S("cats FLAC\0", 10);
  cats_fmp4_end(&w, box);
  minf = cats_fmp4_begin(&w, "minf");
  box = cats_fmp4_begin(&w, "smhd");
  Z(8);
  cats_fmp4_end(&w, box);
  box = cats_fmp4_begin(&w, "dinf");
  sub = cats_fmp4_begin(&w, "dref");
  Z(4);
  B(4, 1);
  entry = cats_fmp4_begin(&w, "url ");
  B(4, 1);
  cats_fmp4_end(&w, entry);
  cats_fmp4_end(&w, sub);
  cats_fmp4_end(&w, box);
  stbl = cats_fmp4_begin(&w, "stbl");
  box = cats_fmp4_begin(&w, "stsd");
  Z(4);
  B(4, 1);
  sub = cats_fmp4_begin(&w, "fLaC");
  Z(6);
  B(2, 1);
  Z(8);
  B(2, ch);
  B(2, bits);
  Z(4);
  B(4, (uint32_t)cats_fmp4_rate16(rate) << 16);
  entry = cats_fmp4_begin(&w, "dfLa");
  Z(4);
  S(flac + 4, audio - 4);
  cats_fmp4_end(&w, entry);
  cats_fmp4_end(&w, sub);
  cats_fmp4_end(&w, box);
  box = cats_fmp4_begin(&w, "stts");
  Z(4);
  B(4, runs);
  for (i = 0; i < packets;) {
    size_t start = i++;
    while (i < packets && dur[i] == dur[start])i++;
    B(4, i - start);
    B(4, dur[start]);
  }
  cats_fmp4_end(&w, box);
  box = cats_fmp4_begin(&w, "stsc");
  Z(4);
  B(4, 1);
  B(4, 1);
  B(4, packets);
  B(4, 1);
  cats_fmp4_end(&w, box);
  /* A single one-sample FLAC packet needs an explicit constant stsz size.
   * Some MOV demuxers use the constant size for duration-one audio tracks
   * and otherwise return a zero-byte packet. Preserve all other layouts. */
  box = cats_fmp4_begin(&w, "stsz");
  Z(4);
  if (packets == 1 && dur[0] == 1) {
    B(4, sizes[0]);
    B(4, 1);
  } else {
    Z(4);
    B(4, packets);
    for (i = 0; i < packets; i++)B(4, sizes[i]);
  }
  cats_fmp4_end(&w, box);
  box = cats_fmp4_begin(&w, "stco");
  Z(4);
  B(4, 1);
  B(4, mdat);
  cats_fmp4_end(&w, box);
  cats_fmp4_end(&w, stbl);
  cats_fmp4_end(&w, minf);
  cats_fmp4_end(&w, mdia);
  cats_fmp4_end(&w, trak);
  cats_fmp4_end(&w, moov);
#undef B
#undef Z
#undef S
  if (w.bad) {
    rc = CATS_NATIVE_FLAC_NO_SPACE;
    goto fail;
  }
  *used = w.n;
  rc = 0;
fail: free(sizes);
  free(dur);
  free(scratch);
  free(pcm);
  return rc;
}
typedef struct {
  const uint8_t *p;
  size_t n;
} cats_fmp4_span;
static uint32_t cats_fmp4_u32(const uint8_t *p)
{
  return (uint32_t)cats_flac_ix_get(p, 4);
}
static int cats_fmp4_next(cats_fmp4_span s, size_t *at, cats_fmp4_span *b, uint32_t *type)
{
  uint64_t n;
  size_t head = 8, start = *at;
  if (start > s.n || s.n - start < 8)return -1;
  n = cats_fmp4_u32(s.p + start);
  *type = cats_fmp4_u32(s.p + start + 4);
  if (n == 1) {
    if (s.n - start < 16)return -1;
    n = cats_flac_ix_get(s.p + start + 8, 8);
    head = 16;
  } else if (!n)n = s.n - start;
  if (n < head || n > s.n - start)return -1;
  b->p = s.p + start + head;
  b->n = (size_t)n - head;
  *at = start + (size_t)n;
  return 0;
}
static int cats_fmp4_find(cats_fmp4_span s, const char *type, cats_fmp4_span *out)
{
  size_t at = 0;
  uint32_t tag, want = cats_fmp4_u32((const uint8_t*)type);
  cats_fmp4_span b;
  while (at < s.n) {
    if (cats_fmp4_next(s, &at, &b, &tag))return -1;
    if (tag == want) {
      *out = b;
      return 0;
    }
  }
  return -1;
}
static int cats_fmp4_extent(cats_fmp4_span file, uint64_t off, size_t *left)
{
  size_t at = 0;
  uint32_t type;
  cats_fmp4_span b;
  int found = 0;
  while (at < file.n) {
    size_t start;
    if (cats_fmp4_next(file, &at, &b, &type))return -1;
    if (type == CATS_FMP4_TAG('m', 'o', 'o', 'f'))return -1;
    if (type != CATS_FMP4_TAG('m', 'd', 'a', 't'))continue;
    start = (size_t)(b.p - file.p);
    if (off >= start && off < at) {
      *left = at - (size_t)off;
      found = 1;
    }
  }
  return found ? 0 : -1;
}
static int cats_fmp4_track(cats_fmp4_span f, cats_fmp4_span *table, cats_fmp4_span *meta, unsigned *timescale)
{
  cats_fmp4_span moov, trak, mdia, minf, stbl, stsd, entries, entry, children, dfla, mdhd, hdlr;
  size_t at = 0;
  uint32_t type;
  unsigned found = 0;
  if (cats_fmp4_find(f, "moov", &moov))return -1;
  while (at < moov.n) {
    size_t e = 0;
    if (cats_fmp4_next(moov, &at, &trak, &type))return -1;
    if (type != CATS_FMP4_TAG('t', 'r', 'a', 'k'))continue;
    if (cats_fmp4_find(trak, "mdia", &mdia) || cats_fmp4_find(mdia, "hdlr", &hdlr) || hdlr.n < 12 || memcmp(hdlr.p + 8, "soun", 4) || cats_fmp4_find(mdia, "minf", &minf) || cats_fmp4_find(minf, "stbl", &stbl) || cats_fmp4_find(stbl, "stsd", &stsd) || stsd.n < 8 || cats_fmp4_u32(stsd.p + 4) != 1)continue;
    entries.p = stsd.p + 8;
    entries.n = stsd.n - 8;
    if (cats_fmp4_next(entries, &e, &entry, &type) || type != CATS_FMP4_TAG('f', 'L', 'a', 'C'))continue;
    if (entry.n < 28 || entry.p[6] || entry.p[7] != 1 || entry.p[8] || entry.p[9])return -1;
    children.p = entry.p + 28;
    children.n = entry.n - 28;
    if (cats_fmp4_find(children, "dfLa", &dfla) || dfla.n < 42 || cats_fmp4_u32(dfla.p) || cats_fmp4_find(mdia, "mdhd", &mdhd))return -1;
    if (mdhd.n < 24)return -1;
    if (mdhd.p[0] == 0) * timescale = cats_fmp4_u32(mdhd.p + 12);
    else if (mdhd.p[0] == 1 && mdhd.n >= 36) * timescale = cats_fmp4_u32(mdhd.p + 20);
    else return -1;
    if (found++)return -1;
    meta->p = dfla.p + 4;
    meta->n = dfla.n - 4;
    *table = stbl;
  }
  return found ? 0 : -1;
}
static inline int cats_flac_mp4_probe(const uint8_t *mp4, size_t bytes)
{
  cats_fmp4_span file = {mp4, bytes}, table, meta;
  unsigned scale;
  return mp4 && bytes >= 12 && !memcmp(mp4 + 4, "ftyp", 4) &&
         !cats_fmp4_track(file, &table, &meta, &scale);
}

static inline int cats_flac__mp4_walk(const uint8_t *mp4, size_t bytes, uint8_t *out, size_t cap, size_t *used,
    cats_native_flac_pcm_sink sink, void *user, cats_native_flac_pcm_info *info)
{
  cats_fmp4_span f, table, meta, sz, sc, co, ts;
  uint8_t header[42];
  unsigned rate, ch, bits, block, scale = 0, cw = 4;
  uint64_t total, done = 0, num;
  uint32_t packets, chunks, scount, tcount, constant, idx = 0, chunk, run = 0, per = 0, trun = 0, tleft = 0, delta = 0;
  size_t at, extent, off;
  int64_t *scratch = NULL;
  int32_t *pcm = NULL;
  cats_native_flac_pcm__md5 md5;
  int rc = CATS_NATIVE_FLAC_INVALID;
  if (used) * used = 0;
  if (!mp4 || (!out && !sink) || !used)return rc;
  f.p = mp4;
  f.n = bytes;
  if (cats_fmp4_track(f, &table, &meta, &scale) || meta.n < 38 || meta.n > cap || cap - meta.n < 4)return rc;
  memcpy(header, "fLaC", 4);
  memcpy(header + 4, meta.p, 38);
  if (cats_native_flac_read_streaminfo(header, sizeof(header), &rate, &ch, &bits, &total, &block) || !rate || !scale || scale % rate || ch < 1 || ch > 8 || bits < 4 || bits > 32 || block < 16)return rc;
  /* Check metadata block chain before copying. */
  at = 0;
  for (;;) {
    size_t n;
    if (meta.n - at < 4)return rc;
    n = (size_t)cats_flac_ix_get(meta.p + at + 1, 3);
    if (n > meta.n - at - 4 || (meta.p[at] & 127) == 127 || (at && (meta.p[at] & 127) == 0))return rc;
    if (meta.p[at] & 128) {
      if (at + 4 + n != meta.n)return rc;
      break;
    }
    at += 4 + n;
  }
  if (cats_fmp4_find(table, "stsz", &sz) || sz.n < 12 || cats_fmp4_u32(sz.p) || cats_fmp4_find(table, "stsc", &sc) || sc.n < 8 || cats_fmp4_u32(sc.p) || cats_fmp4_find(table, "stts", &ts) || ts.n < 8 || cats_fmp4_u32(ts.p))return rc;
  if (cats_fmp4_find(table, "stco", &co)) {
    cw = 8;
    if (cats_fmp4_find(table, "co64", &co))return rc;
  }
  if (co.n < 8 || cats_fmp4_u32(co.p))return rc;
  constant = cats_fmp4_u32(sz.p + 4);
  packets = cats_fmp4_u32(sz.p + 8);
  scount = cats_fmp4_u32(sc.p + 4);
  chunks = cats_fmp4_u32(co.p + 4);
  tcount = cats_fmp4_u32(ts.p + 4);
  if (!packets || !chunks || !scount || !tcount || chunks > packets || scount > (sc.n - 8) / 12 || chunks > (co.n - 8) / cw || tcount > (ts.n - 8) / 8 || (!constant && packets > (sz.n - 12) / 4) || cats_fmp4_u32(sc.p + 8) != 1)return rc;
  scratch = (int64_t*)malloc((size_t)block * ch * sizeof(*scratch));
  pcm = (int32_t*)malloc((size_t)block * ch * sizeof(*pcm));
  if (!scratch || !pcm) {
    rc = CATS_NATIVE_FLAC_NO_SPACE;
    goto fail;
  }
  if (out) {
    memcpy(out, "fLaC", 4);
    memcpy(out + 4, meta.p, meta.n);
  }
  at = 4 + meta.n;
  cats_native_flac_pcm__md5_init(&md5);
  for (chunk = 0; chunk < chunks; chunk++) {
    uint64_t u = cats_flac_ix_get(co.p + 8 + (size_t)chunk * cw, cw);
    uint32_t j;
    const uint8_t *e = sc.p + 8 + (size_t)run * 12;
    if (run < scount && cats_fmp4_u32(e) == chunk + 1) {
      per = cats_fmp4_u32(e + 4);
      if (!per || cats_fmp4_u32(e + 8) != 1)goto fail;
      run++;
      if (run < scount && cats_fmp4_u32(e + 12) <= chunk + 1)goto fail;
    }
    if (!per || per > packets - idx || cats_fmp4_extent(f, u, &extent) || u > SIZE_MAX)goto fail;
    off = (size_t)u;
    for (j = 0; j < per; j++, idx++) {
      size_t n = constant ? constant : cats_fmp4_u32(sz.p + 12 + (size_t)idx * 4), consumed = 0;
      unsigned ns = 0;
      if (!tleft) {
        if (trun >= tcount)goto fail;
        tleft = cats_fmp4_u32(ts.p + 8 + (size_t)trun * 8);
        delta = cats_fmp4_u32(ts.p + 12 + (size_t)trun * 8);
        trun++;
        if (!tleft || !delta)goto fail;
      }
      if (!n || n > extent || n > cap - at) {
        if (n > cap - at)rc = CATS_NATIVE_FLAC_NO_SPACE;
        goto fail;
      }
      if (cats_flac_ix_number(mp4 + off, n, block, &num) || num != done)goto fail;
      rc = cats_native_flac_decode_frame(mp4 + off, n, rate, bits, ch, scratch, (size_t)block * ch, pcm, (size_t)block * ch, &ns, &consumed);
      if (rc)goto fail;
      rc = CATS_NATIVE_FLAC_INVALID;
      if (consumed != n || !ns || ns > block || delta != (uint64_t)ns * (scale / rate) || done > UINT64_C(0xfffffffff) - ns)goto fail;
      if (sink && sink(user, pcm, ns, ch)) {
        rc = CATS_NATIVE_FLAC_PCM_SINK;
        goto fail;
      }
      if (out) memcpy(out + at, mp4 + off, n);
      at += n;
      off += n;
      extent -= n;
      tleft--;
      done += ns;
      cats_fmp4_md5_feed(&md5, pcm, (size_t)ns * ch, bits);
    }
  }
  if (idx != packets || run != scount || trun != tcount || tleft || (total && total != done))goto fail;
  if ((rc = cats_fmp4_md5_check(&md5, header + 26)))goto fail;
  if (info) {
    info->rate = rate;
    info->channels = ch;
    info->bits = bits;
    info->frames = done;
  }
  *used = at;
  rc = 0;
fail: free(scratch);
  free(pcm);
  return rc;
}
static inline int cats_flac_mp4_unwrap(const uint8_t *mp4, size_t bytes, uint8_t *out, size_t cap, size_t *used)
{
  return cats_flac__mp4_walk(mp4, bytes, out, cap, used, NULL, NULL, NULL);
}
#undef CATS_FMP4_TAG
#endif

/* Common codec entry points. Implementation is enabled with
 * CATS_NATIVE_FLAC_IMPLEMENTATION and CATS_NATIVE_FLAC_PCM_IMPLEMENTATION in one C TU. */
static inline int cats_flac_encode(const int32_t *pcm, size_t frames, unsigned channels,
                                   unsigned bits, unsigned rate, unsigned block, unsigned flags, uint8_t *out, size_t cap, size_t *used)
{
  return cats_native_flac_pcm_encode_file(pcm, frames, channels, bits, rate, block, flags, out, cap, used);
}
static inline int cats_flac_decode(const uint8_t *src, size_t len, int64_t *scratch, size_t scratch_size,
                                   int32_t *pcm, size_t pcm_capacity, cats_native_flac_pcm_sink sink, void *user, cats_native_flac_pcm_info *info)
{
  return cats_native_flac_pcm_decode(src, len, scratch, scratch_size, pcm, pcm_capacity, sink, user, info);
}

/* Native Ogg FLAC transport (RFC 5334): the compressed FLAC samples are
 * independently encoded/decoded by cats_native_flac.h, not an external libFLAC.
 * Define CATS_NATIVE_OGG_IMPLEMENTATION and CATS_NATIVE_OGG_FLAC_IMPLEMENTATION in ONE .c
 * together with CATS_NATIVE_FLAC_IMPLEMENTATION when calling these entry points.
 * This is an additional transport of the SAME codec, not a new codec.
 */

/* ---- inlined from cats_native_ogg_flac.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_ogg_flac.h - Ogg FLAC (RFC 5334) -> interleaved signed PCM32.
 * Original C99 implementation, no allocation or I/O. Uses cats_native_ogg.h and cats_native_flac.h.
 * Define CATS_NATIVE_OGG_IMPLEMENTATION and CATS_NATIVE_FLAC_IMPLEMENTATION in one .c file.
 * Requires caller-provided packet, PCM and FLAC scratch buffers.
 * Supports one complete logical Ogg FLAC stream (BOS to EOS) with 0x7fFLAC v1 header.
 * Does not decode Opus/Vorbis and does not support chained/multiplexed streams.
 * v210 also encodes RFC5334 Ogg FLAC using the native FLAC encoder.
 */
#ifndef CATS_NATIVE_OGG_FLAC_H
#define CATS_NATIVE_OGG_FLAC_H
#include <stdint.h>
#include <stddef.h>

/* ---- inlined from cats_native_ogg.h ---- */
/* cats_native_ogg.h - dependency-free Ogg page/packet transport, MPL-2.0.
   Define CATS_NATIVE_OGG_IMPLEMENTATION in exactly one C translation unit. */
#ifndef CATS_NATIVE_OGG_H
#define CATS_NATIVE_OGG_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_OGG_OK 0
#define CATS_NATIVE_OGG_EINVAL (-1)
#define CATS_NATIVE_OGG_ECRC (-2)
#define CATS_NATIVE_OGG_ENOSPACE (-3)
#define CATS_NATIVE_OGG_ECONTINUITY (-4)
typedef struct {
  uint8_t flags;
  uint64_t granule;
  uint32_t serial, sequence, checksum;
  const uint8_t *laces,*payload;
  size_t header_size, payload_size, page_size;
  unsigned segments;
} cats_native_ogg_page;
/* Page buffer must contain a complete page. CRC verification is optional. */
static inline int cats_native_ogg_parse(const uint8_t *data, size_t len, cats_native_ogg_page *out, int check_crc);
static inline uint32_t cats_native_ogg_crc(const uint8_t *page, size_t page_size);
/* Single logical stream, caller owns packet buffer. Call per page in order.
   Callback's packet bytes are valid until the callback returns.
   A NULL callback is allowed; completed packets are simply discarded. */
typedef int (*cats_native_ogg_packet_cb)(void *opaque, const uint8_t *packet, size_t len, int bos, int eos, int64_t granule);
typedef struct {
  uint8_t *packet;
  size_t capacity, used;
  uint32_t serial, next_sequence;
  int started, partial, packet_bos;
} cats_native_ogg_stream;
static inline void cats_native_ogg_stream_init(cats_native_ogg_stream *s, uint8_t *buffer, size_t capacity);
static inline int cats_native_ogg_submit(cats_native_ogg_stream *s, const cats_native_ogg_page *p, cats_native_ogg_packet_cb cb, void *opaque);
#ifdef __cplusplus
}
#endif
#ifdef CATS_NATIVE_OGG_IMPLEMENTATION
#include <string.h>
static uint32_t cats_native_ogg_u32(const uint8_t*p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t cats_native_ogg_u64(const uint8_t*p)
{
  return (uint64_t)cats_native_ogg_u32(p) | ((uint64_t)cats_native_ogg_u32(p + 4) << 32);
}
static inline uint32_t cats_native_ogg_crc_update(uint32_t crc, const uint8_t *bytes, size_t size)
{
  for (size_t i = 0; i < size; ++i) {
    crc ^= (uint32_t)bytes[i] << 24;
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc << 1) ^ ((crc & 0x80000000u) ? 0x04c11db7u : 0);
    }
  }
  return crc;
}
static inline uint32_t cats_native_ogg_crc(const uint8_t *page, size_t size)
{
  static const uint8_t zero[4] = {0};
  if (!page) {
    return 0;
  }
  if (size <= 22) {
    return cats_native_ogg_crc_update(0, page, size);
  }
  uint32_t crc = cats_native_ogg_crc_update(0, page, 22);
  if (size <= 26) {
    return cats_native_ogg_crc_update(crc, zero, size - 22);
  }
  crc = cats_native_ogg_crc_update(crc, zero, sizeof(zero));
  return cats_native_ogg_crc_update(crc, page + 26, size - 26);
}
static inline int cats_native_ogg_parse(const uint8_t*d, size_t n, cats_native_ogg_page *o, int verify)
{
  size_t i, total = 0, h;
  unsigned count;
  if (!d || !o || n < 27 || memcmp(d, "OggS", 4) || d[4] != 0 || (d[5] & ~7u))return CATS_NATIVE_OGG_EINVAL;
  count = d[26];
  h = 27u+count;
  if (n < h)return CATS_NATIVE_OGG_EINVAL;
  for (i = 0; i < count; i++)total += d[27 + i];
  if (total > n - h)return CATS_NATIVE_OGG_EINVAL;
  if (verify && cats_native_ogg_crc(d, h + total) != cats_native_ogg_u32(d + 22))return CATS_NATIVE_OGG_ECRC;
  o->flags = d[5];
  o->granule = cats_native_ogg_u64(d + 6);
  o->serial = cats_native_ogg_u32(d + 14);
  o->sequence = cats_native_ogg_u32(d + 18);
  o->checksum = cats_native_ogg_u32(d + 22);
  o->laces = d + 27;
  o->payload = d + h;
  o->header_size = h;
  o->payload_size = total;
  o->page_size = h + total;
  o->segments = count;
  return 0;
}
static inline void cats_native_ogg_stream_init(cats_native_ogg_stream*s, uint8_t*b, size_t n)
{
  if (!s)return;
  memset(s, 0, sizeof(*s));
  s->packet = b;
  s->capacity = n;
}
static inline int cats_native_ogg_submit(cats_native_ogg_stream*s, const cats_native_ogg_page*p, cats_native_ogg_packet_cb cb, void*ctx)
{
  size_t i, pos = 0, last_complete = SIZE_MAX;
  int skip = 0, ret;
  if (!s || !p || (!s->packet && s->capacity) || (!p->laces && p->segments) || (!p->payload && p->payload_size))return CATS_NATIVE_OGG_EINVAL;
  if (!s->started) {
    s->started = 1;
    s->serial = p->serial;
    s->next_sequence = p->sequence;
    s->partial = 0;
  }
  if (p->serial != s->serial || p->sequence != s->next_sequence)return CATS_NATIVE_OGG_ECONTINUITY;
  s->next_sequence++;
  for (i = 0; i < p->segments; i++)if (p->laces[i] < 255)last_complete = i;
  if ((p->flags & 1) != !!s->partial) {
    /* Page starts in middle of packet: drop the orphan continuation. */if (p->flags & 1) {
      skip = 1;
      s->used = 0;
      s->partial = 0;
    } else if (s->partial) {
      s->used = 0;
      s->partial = 0;
    }
  }
  for (i = 0; i < p->segments; i++) {
    size_t z = p->laces[i];
    int end = (z < 255);
    if (z > p->payload_size - pos)return CATS_NATIVE_OGG_EINVAL;
    if (skip) {
      pos += z;
      if (end)skip = 0;
      continue;
    }
    if (z > s->capacity - s->used)return CATS_NATIVE_OGG_ENOSPACE;
    if (s->used == 0)s->packet_bos = (p->flags & 2) && i == 0;
    if (z)memcpy(s->packet + s->used, p->payload + pos, z);
    s->used += z;
    pos += z;
    s->partial = !end;
    if (end) {
      int64_t granule = (i == last_complete && p->granule != UINT64_MAX && p->granule <= INT64_MAX) ? (int64_t)p->granule : -1;
      int eos = !!(p->flags & 4) && i == last_complete;
      if (cb) {
        ret = cb(ctx, s->packet, s->used, s->packet_bos, eos, granule);
        if (ret)return ret;
      }
      s->used = 0;
      s->packet_bos = 0;
    }
  }
  return 0;
}
#endif
#endif

/* ---- end cats_native_ogg.h ---- */

/* ---- inlined from cats_native_flac.h ---- */
/* dependency provided above: cats_native_flac.h */

/* ---- end cats_native_flac.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_OGG_FLAC_OK 0
#define CATS_NATIVE_OGG_FLAC_INVALID (-1)
#define CATS_NATIVE_OGG_FLAC_TRUNCATED (-2)
#define CATS_NATIVE_OGG_FLAC_CAPACITY (-3)
#define CATS_NATIVE_OGG_FLAC_UNSUPPORTED (-4)
typedef struct {
  unsigned rate, channels, bits;
  size_t sample_frames;
  uint64_t declared_frames;
  int seen_header, seen_audio, seen_eos;
} cats_native_ogg_flac_info;
/* decode checks each Ogg page's CRC and every FLAC frame's CRC.
 * scratch_elems: >= max FLAC block size * channels.
 * packet capacity: enough to hold the longest compressed FLAC packet.
 * pcm_elems: enough for all decoded interleaved samples. Samples are right-
 * aligned signed int32 (e.g. 16-bit audio stays [-32768,32767]).
 * On error partial PCM may have been written, *frames is always zero.
 */
static inline int cats_native_ogg_flac_decode(const uint8_t *ogg, size_t ogg_bytes,
    uint8_t *packet, size_t packet_capacity, int64_t *scratch, size_t scratch_elems,
    int32_t *pcm, size_t pcm_elems, cats_native_ogg_flac_info *info);
/* v210: lossless FLAC codec in RFC 5334 Ogg mapping.
 * The caller owns the temporary FLAC packet buffer and all output memory.
 * A complete FLAC frame forms one Ogg packet, possibly across Ogg pages.
 * All page CRCs, sequence numbers, continued flags, granules and EOS are
 * generated natively, without libogg/libFLAC, malloc or file IO.
 * PCM is interleaved signed int32 (right aligned at `bps`).
 */
static inline int cats_native_ogg_flac_encode(const int32_t *pcm, size_t frames, unsigned channels,
    unsigned bps, unsigned rate, unsigned block_size, unsigned flac_flags,
    uint32_t stream_serial, uint8_t *packet, size_t packet_cap,
    uint8_t *out, size_t out_cap, size_t *written);
#ifdef __cplusplus
}
#endif
#endif
#ifdef CATS_NATIVE_OGG_FLAC_IMPLEMENTATION
#ifndef CATS_NATIVE_OGG_FLAC_IMPLEMENTED
#define CATS_NATIVE_OGG_FLAC_IMPLEMENTED
#include <string.h>
typedef struct {
  cats_native_ogg_flac_info info;
  int64_t *scratch;
  size_t scratch_elems;
  int32_t *pcm;
  size_t pcm_elems;
  uint64_t last_granule;
  int have_granule;
} cats_native_ogg_flac__context;
static int cats_native_ogg_flac__packet(void *opaque, const uint8_t *p, size_t n, int bos, int eos, int64_t granule)
{
  cats_native_ogg_flac__context *c = (cats_native_ogg_flac__context*)opaque;
  if (!c->info.seen_header) {
    unsigned mb = 0;
    if (!bos || n < 51 || p[0] != 0x7f || memcmp(p + 1, "FLAC", 4) || p[5] != 1 || p[6] != 0 || memcmp(p + 9, "fLaC", 4))return CATS_NATIVE_OGG_FLAC_UNSUPPORTED;
    if (cats_native_flac_read_streaminfo(p + 9, n - 9, &c->info.rate, &c->info.channels, &c->info.bits, &c->info.declared_frames, &mb))return CATS_NATIVE_OGG_FLAC_INVALID;
    if (c->info.channels < 1 || c->info.channels > 8 || c->info.bits < 8||c->info.bits>32 || c->info.rate == 0)return CATS_NATIVE_OGG_FLAC_UNSUPPORTED;
    c->info.seen_header = 1;
  } else if (n >= 2 && p[0] == 0xff && (p[1] & 0xfc) == 0xf8) {
    unsigned count = 0;
    size_t consumed = 0, space, write_at, needed;
    int rc;
    if (c->info.seen_eos)return CATS_NATIVE_OGG_FLAC_INVALID;
    if (c->info.sample_frames > SIZE_MAX / c->info.channels)return CATS_NATIVE_OGG_FLAC_CAPACITY;
    write_at = c->info.sample_frames * c->info.channels;
    if (write_at > c->pcm_elems)return CATS_NATIVE_OGG_FLAC_CAPACITY;
    space = c->pcm_elems - write_at;
    rc = cats_native_flac_decode_frame(p, n, c->info.rate, c->info.bits, c->info.channels, c->scratch, c->scratch_elems,
                                       c->pcm + write_at, space, &count, &consumed);
    if (rc)return rc == CATS_NATIVE_FLAC_NO_SPACE ? CATS_NATIVE_OGG_FLAC_CAPACITY : CATS_NATIVE_OGG_FLAC_INVALID;
    if (consumed != n || count == 0 || count > SIZE_MAX / c->info.channels)return CATS_NATIVE_OGG_FLAC_INVALID;
    needed = (size_t)count * c->info.channels;
    if (needed > space || c->info.sample_frames > SIZE_MAX - count)return CATS_NATIVE_OGG_FLAC_CAPACITY;
    c->info.sample_frames += count;
    c->info.seen_audio = 1;
  } else if (c->info.seen_audio) {
    return CATS_NATIVE_OGG_FLAC_UNSUPPORTED;
  }
  if (granule >= 0) {
    c->last_granule = (uint64_t)granule;
    c->have_granule = 1;
  }
  if (eos)c->info.seen_eos = 1;
  return 0;
}
static inline int cats_native_ogg_flac_decode(const uint8_t *ogg, size_t ogg_bytes,
    uint8_t *packet, size_t packet_capacity, int64_t *scratch, size_t scratch_elems,
    int32_t *pcm, size_t pcm_elems, cats_native_ogg_flac_info *info)
{
  cats_native_ogg_flac__context c;
  cats_native_ogg_stream s;
  size_t at = 0;
  int rc;
  if (!ogg || !packet || !packet_capacity || !scratch || !scratch_elems || !pcm || !info || !ogg_bytes)return CATS_NATIVE_OGG_FLAC_INVALID;
  memset(&c, 0, sizeof c);
  memset(info, 0, sizeof *info);
  c.scratch = scratch;
  c.scratch_elems = scratch_elems;
  c.pcm = pcm;
  c.pcm_elems = pcm_elems;
  cats_native_ogg_stream_init(&s, packet, packet_capacity);
  while (at < ogg_bytes) {
    cats_native_ogg_page page;
    rc = cats_native_ogg_parse(ogg + at, ogg_bytes - at, &page, 1);
    if (rc)return rc == CATS_NATIVE_OGG_ECRC ? CATS_NATIVE_OGG_FLAC_INVALID : CATS_NATIVE_OGG_FLAC_TRUNCATED;
    if (c.info.seen_eos)return CATS_NATIVE_OGG_FLAC_UNSUPPORTED;
    rc = cats_native_ogg_submit(&s, &page, cats_native_ogg_flac__packet, &c);
    if (rc)return rc == CATS_NATIVE_OGG_ENOSPACE ? CATS_NATIVE_OGG_FLAC_CAPACITY : rc == CATS_NATIVE_OGG_ECONTINUITY ? CATS_NATIVE_OGG_FLAC_UNSUPPORTED : rc;
    at += page.page_size;
  }
  if (!c.info.seen_header || !c.info.seen_audio || !c.info.seen_eos || s.partial)return CATS_NATIVE_OGG_FLAC_INVALID;
  /* FLAC sample count and Ogg granule both count decoded sample frames. */
  if (c.info.declared_frames && c.info.sample_frames != c.info.declared_frames)return CATS_NATIVE_OGG_FLAC_INVALID;
  if (c.have_granule && c.last_granule != c.info.sample_frames)return CATS_NATIVE_OGG_FLAC_INVALID;
  *info = c.info;
  return 0;
}
/* Add one complete packet, splitting it at 255 laces per page as required. */
static int cats_native_ogg_flac__pages(const uint8_t *packet, size_t packet_len,
                                       uint32_t serial, uint32_t *sequence, uint64_t granule,
                                       unsigned bos, unsigned eos, uint8_t *out, size_t cap, size_t *at)
{
  size_t offset = 0;
  unsigned continued = 0, finished = 0;
  if (!packet || !sequence || !out || !at || !packet_len)return CATS_NATIVE_OGG_FLAC_INVALID;
  while (!finished) {
    size_t start = *at, size, used = 0, remaining = packet_len - offset;
    unsigned segments = 0, i;
    uint8_t laces[255];
    uint8_t flags = 0;
    while (segments < 255u && remaining >= 255u) {
      laces[segments++] = 255u;
      used += 255u;
      remaining -= 255u;
    }
    if (segments < 255u) {
      laces[segments++] = (uint8_t)remaining;
      used += remaining;
      finished = 1;
    }
    size = 27u+segments + used;
    if (start > cap || size > cap - start)return CATS_NATIVE_OGG_FLAC_CAPACITY;
    memcpy(out + start, "OggS", 4);
    out[start + 4] = 0;
    if (bos && !continued)flags |= 2u;
    if (continued)flags |= 1u;
    if (eos && finished)flags |= 4u;
    out[start + 5] = flags;
    {
      uint64_t g = finished ? granule : UINT64_MAX;
      for (i = 0; i < 8u; i++)out[start + 6u+i] = (uint8_t)(g >> (8u * i));
    }
    for (i = 0; i < 4u; i++) {
      out[start + 14u+i] = (uint8_t)(serial >> (8u * i));
      out[start + 18u+i] = (uint8_t)((*sequence) >> (8u * i));
    }
    memset(out + start + 22, 0, 4);
    out[start + 26] = (uint8_t)segments;
    memcpy(out + start + 27, laces, segments);
    if (used)memcpy(out + start + 27u+segments, packet + offset, used);
    {
      uint32_t crc = cats_native_ogg_crc(out + start, size);
      for (i = 0; i < 4u; i++)out[start + 22u+i] = (uint8_t)(crc >> (8u * i));
    }
    *at += size;
    offset += used;
    (*sequence)++;
    continued = 1;
  }
  return CATS_NATIVE_OGG_FLAC_OK;
}
static inline int cats_native_ogg_flac_encode(const int32_t *pcm, size_t frames, unsigned channels,
    unsigned bps, unsigned rate, unsigned block_size, unsigned flac_flags,
    uint32_t serial, uint8_t *packet, size_t packet_cap,
    uint8_t *out, size_t cap, size_t *written)
{
  uint8_t header[51];
  uint8_t streaminfo[42];
  static const uint8_t comment_block[12] = {0x84, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0};
  size_t at = 0, done = 0;
  uint32_t seq = 0;
  int rc;
  if (written) * written = 0;
  if (!pcm || !packet || !out || !written || !frames || !packet_cap ||
      frames > UINT64_C(0xfffffffff) || channels < 1 || channels > 8 ||
      bps < 8 || bps > 32 || rate < 1 || rate > 655350 || block_size < 16 || block_size > 65535 ||
      frames > SIZE_MAX / channels)return CATS_NATIVE_OGG_FLAC_INVALID;
  if (packet_cap < 16u)return CATS_NATIVE_OGG_FLAC_CAPACITY;
  if (cats_native_flac_streaminfo(streaminfo, rate, channels, bps, frames, block_size))return CATS_NATIVE_OGG_FLAC_INVALID;
  header[0] = 0x7f;
  memcpy(header + 1, "FLAC", 4);
  header[5] = 1;
  header[6] = 0;
  header[7] = 0;
  header[8] = 1;
  memcpy(header + 9, streaminfo, sizeof streaminfo);
  /* RFC 5334 header packets end with a final FLAC metadata packet.
   * STREAMINFO is non-final; an empty VORBIS_COMMENT is final. */
  header[13] &= 0x7fu;
  rc = cats_native_ogg_flac__pages(header, sizeof header, serial, &seq, 0, 1, 0, out, cap, &at);
  if (rc)return rc;
  rc = cats_native_ogg_flac__pages(comment_block, sizeof comment_block, serial, &seq, 0, 0, 0, out, cap, &at);
  if (rc)return rc;
  while (done < frames) {
    unsigned count = frames - done < block_size ? (unsigned)(frames - done) : block_size;
    size_t encoded = 0;
    rc = cats_native_flac_encode_frame_ex(pcm + done * channels, channels, bps, count, done,
                                          flac_flags, packet, packet_cap, &encoded);
    if (rc)return rc == CATS_NATIVE_FLAC_NO_SPACE ? CATS_NATIVE_OGG_FLAC_CAPACITY : CATS_NATIVE_OGG_FLAC_INVALID;
    if (!encoded)return CATS_NATIVE_OGG_FLAC_INVALID;
    done += count;
    rc = cats_native_ogg_flac__pages(packet, encoded, serial, &seq, done, 0, done == frames, out, cap, &at);
    if (rc)return rc;
  }
  *written = at;
  return CATS_NATIVE_OGG_FLAC_OK;
}

#endif
#endif

/* ---- end cats_native_ogg_flac.h ---- */

static inline int cats_flac_ogg_encode(const int32_t *pcm, size_t frames,
                                       unsigned channels, unsigned bits, unsigned rate, unsigned block, unsigned flags,
                                       uint32_t serial, uint8_t *packet, size_t packet_capacity,
                                       uint8_t *out, size_t capacity, size_t *written)
{
  return cats_native_ogg_flac_encode(pcm, frames, channels, bits, rate, block, flags,
                                     serial, packet, packet_capacity, out, capacity, written);
}
static inline int cats_flac_ogg_decode(const uint8_t *src, size_t n,
                                       uint8_t *packet, size_t packet_capacity, int64_t *scratch, size_t scratch_elements,
                                       int32_t *pcm, size_t pcm_elements, cats_native_ogg_flac_info *info)
{
  return cats_native_ogg_flac_decode(src, n, packet, packet_capacity, scratch, scratch_elements,
                                     pcm, pcm_elements, info);
}

#endif /* CATS_FLAC_UNIFIED_H */

/* entry: cats_flac_ogg.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats_flac_ogg.h — native FLAC -> restricted CELT Opus / CELP Speex.
 * Decode FLAC in verified blocks (CRC, STREAMINFO sample count and MD5),
 * then transcode to standard Ogg without libFLAC/libopus/libspeex/libogg.
 * Define CATS_NATIVE_FLAC_IMPLEMENTATION and CATS_NATIVE_FLAC_PCM_IMPLEMENTATION in exactly
 * one C/C++ translation unit to supply the bundled standalone FLAC decoder.
 * This header does NOT implement full Opus SILK/Hybrid or all Speex modes.
 */
#ifndef CATS_FLAC_OGG_H
#define CATS_FLAC_OGG_H
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <stdint.h>
#include <stddef.h>

#include <string.h>

#ifndef CATS_NATIVE_OPUS_H_P2
#define CATS_NATIVE_OPUS_H_P2

/* Output frame count and samples at 48kHz from the RFC 6716 TOC byte. */
static inline int cats_native_opus_packet_samples(const uint8_t *p, size_t n, unsigned *samples, unsigned *frames)
{
  unsigned toc, count, sp;
  if (!p || !n || !samples || !frames)return -1;
  toc = p[0];
  if (toc & 0x80)sp = (unsigned)(120u << ((toc>>3) & 3));
  else if ((toc & 0x60) == 0x60)sp = (toc & 8) ? 960 : 480;
  else {
    static const unsigned silk[] = {480, 960, 1920, 2880};
    sp = silk[(toc >> 3) & 3];
  }
  switch (toc & 3) {
  case 0:
    count = 1;
    break;
  case 1:
  case 2:
    count = 2;
    break;
  default:
    if (n < 2)return -1;
    count = p[1] & 63;
    if (count < 1)return -1;
  }
  if (count * sp > 5760)return -1;
  *samples = count * sp;
  *frames = count;
  return 0;
}

/* RFC 6716 section 3.2 packet framing: 0/1/2/3 modes and optional padding.
 * This is a strict, nonallocating view of the compressed frames. The caller
 * must subsequently decode each frame using the shared TOC configuration.
 * No pointers survive past the source packet's lifetime. */
#define CATS_NATIVE_OPUS_MAX_FRAMES 48
typedef struct {
  const uint8_t *data;
  uint16_t bytes;
} cats_native_opus_frame_view;

typedef struct {
  unsigned count, samples_per_frame, channels, config;
  cats_native_opus_frame_view frame[CATS_NATIVE_OPUS_MAX_FRAMES];
} cats_native_opus_frame_views;

static inline int cats_native_opus_split_packet(const uint8_t *p, size_t n, cats_native_opus_frame_views *out)
{
  cats_native_opus_frame_views z;
  unsigned samples = 0, frames = 0, mode, vbr = 0, padding = 0;
  size_t pos = 1, end = n, sz[CATS_NATIVE_OPUS_MAX_FRAMES] = {0}, i;
  if (!p || !out || n < 2 || cats_native_opus_packet_samples(p, n, &samples, &frames))return -1;
  if (frames > CATS_NATIVE_OPUS_MAX_FRAMES)return -1;
  memset(&z, 0, sizeof(z));
  z.count = frames;
  z.samples_per_frame = samples / frames;
  z.channels = (p[0] & 4u) ? 2u : 1u;
  z.config = (unsigned)(p[0] >> 3);
  mode = p[0] & 3u;
  if (mode == 0) {
    sz[0] = n - 1;
  } else if (mode == 1) {
    if (((n - pos) & 1u) != 0)return -1;
    sz[0] = sz[1] = (n - pos) / 2;
  } else if (mode == 2) {
    unsigned v;
    if (pos >= end)return -1;
    v = p[pos++];
    if (v < 252)sz[0] = v;
    else {
      if (pos >= end)return -1;
      sz[0] = (size_t)(v) +4u * (unsigned)p[pos++];
    }
    if (sz[0] > end - pos)return -1;
    sz[1] = end - pos - sz[0];
  } else {
    unsigned control;
    if (pos >= end)return -1;
    control = p[pos++];
    padding = (control >> 6) & 1u;
    vbr = (control >> 7) & 1u;
    if (padding) {
      size_t pad = 0;
      for (;;) {
        unsigned b;
        if (pos >= end)return -1;
        b = p[pos++];
        {
          size_t v = (b == 255u) ? 254u : (size_t)b;
          if (pad > end || v > end - pad)return -1;
          pad += v;
        }
        if (b != 255)break;
      }
      if (pad > end - pos)return -1;
      end -= pad;
    }
    if (vbr) {
      for (i = 0; i < frames - 1; i++) {
        unsigned v;
        if (pos >= end)return -1;
        v = p[pos++];
        if (v < 252)sz[i] = v;
        else {
          if (pos >= end)return -1;
          sz[i] = (size_t)v + 4u * (unsigned)p[pos++];
        }
      }
      {
        size_t total = 0;
        for (i = 0; i < frames - 1; i++) {
          if (sz[i] > end - pos - total)return -1;
          total += sz[i];
        }
        sz[frames - 1] = end - pos - total;
      }
    } else {
      if ((end - pos) % frames)return -1;
      for (i = 0; i < frames; i++)sz[i] = (end - pos) / frames;
    }
  }
  for (i = 0; i < frames; i++) {
    if (!sz[i] || sz[i] > 1275 || sz[i] > end - pos)return -1;
    z.frame[i].data = p + pos;
    z.frame[i].bytes = (uint16_t)sz[i];
    pos += sz[i];
  }
  if (pos != end)return -1;
  *out = z;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_H_P2 */

/* ---- end cats_native_opus.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_RANGE_H_P3
#define CATS_NATIVE_OPUS_RANGE_H_P3

static inline unsigned cats_native_opus_range_ilog(uint32_t x)
{
  unsigned n = 0;
  while (x) {
    ++n;
    x >>= 1;
  }
  return n;
}
#endif /* CATS_NATIVE_OPUS_RANGE_H_P3 */

#ifndef CATS_NATIVE_OPUS_RANGE_H_P5
#define CATS_NATIVE_OPUS_RANGE_H_P5

/* Matching independent Opus range encoder (RFC 6716 section 5.1). Both
 * arithmetic symbols at the front and uncoded raw bits at the back share a
 * single caller-owned output buffer. The output size is fixed at init.
 */
typedef struct {
  uint8_t *buf;
  size_t size, offs, end_offs;
  uint32_t low, rng, end_window, ext;
  int32_t rem, nend_bits;
  int error;
} cats_native_opus_range_encoder;

static inline int cats_native_opus_range_encoder_init(cats_native_opus_range_encoder*e,
    uint8_t*out, size_t bytes)
{
  if (!e || !out || bytes < 2)return -1;
  memset(e, 0, sizeof(*e));
  memset(out, 0, bytes);
  e->buf = out;
  e->size = bytes;
  e->rng = UINT32_C(0x80000000);
  e->rem = -1;
  return 0;
}

static inline void cats_native_opus_range_carry(cats_native_opus_range_encoder*e, uint32_t c)
{
  unsigned carry = c >> 8;
  if (c == 255) {
    ++e->ext;
    return;
  }
  if (e->rem >= 0) {
    if (e->offs + e->end_offs >= e->size) {
      e->error = 1;
      return;
    }
    e->buf[e->offs++] = (uint8_t)((uint32_t)e->rem + carry);
  }
  while (e->ext) {
    if (e->offs + e->end_offs >= e->size) {
      e->error = 1;
      return;
    }
    e->buf[e->offs++] = (uint8_t)((255u+carry) & 255u);
    --e->ext;
  }
  e->rem = (int32_t)(c & 255u);
}

static inline void cats_native_opus_range_encode_normalize(cats_native_opus_range_encoder*e)
{
  while (e->rng <= (UINT32_C(1) << 23)) {
    cats_native_opus_range_carry(e, e->low >> 23);
    e->low = (e->low << 8)&UINT32_C(0x7fffffff);
    e->rng <<= 8;
  }
}

static inline int cats_native_opus_range_encode(cats_native_opus_range_encoder*e,
    uint32_t fl, uint32_t fh, uint32_t ft)
{
  uint32_t r;
  if (!e || e->error || ft < 2 || fl >= fh || fh > ft || !(r = e->rng / ft)) {
    if (e)e->error = 1;
    return -1;
  }
  if (fl > 0) {
    e->low += e->rng - r * (ft - fl);
    e->rng = r * (fh - fl);
  } else e->rng -= r * (ft - fh);
  cats_native_opus_range_encode_normalize(e);
  return e->error ? -1 : 0;
}

static inline int cats_native_opus_range_encode_bit_logp(cats_native_opus_range_encoder*e,
    unsigned value, unsigned logp)
{
  uint32_t s, r, r2;
  if (!e || e->error || logp < 1 || logp > 15) {
    if (e)e->error = 1;
    return -1;
  }
  r = e->rng;
  s = r >> logp;
  r2 = r - s;
  if (value) {
    e->low += r2;
    e->rng = s;
  } else e->rng = r2;
  cats_native_opus_range_encode_normalize(e);
  return e->error ? -1 : 0;
}

static inline int cats_native_opus_range_encode_icdf(cats_native_opus_range_encoder*e,
    unsigned sym, const uint8_t *icdf, size_t n, unsigned ftb)
{
  uint32_t r;
  if (!e || e->error || !icdf || !n || sym >= n || ftb < 1 || ftb > 8) {
    if (e)e->error = 1;
    return -1;
  }
  r = e->rng >> ftb;
  if (sym) {
    e->low += e->rng - r * icdf[sym - 1];
    e->rng = r * (icdf[sym - 1] - icdf[sym]);
  } else e->rng -= r * icdf[0];
  cats_native_opus_range_encode_normalize(e);
  return e->error ? -1 : 0;
}

static inline int cats_native_opus_range_encode_bits(cats_native_opus_range_encoder*e, uint32_t val, unsigned bits)
{
  uint32_t w;
  int used;
  if (!e || e->error || bits > 25 || (bits < 32 && val >> bits)) {
    if (e)e->error = 1;
    return -1;
  }
  w = e->end_window;
  used = e->nend_bits;
  if ((unsigned)used + bits > 32u) {
    while (used >= 8) {
      if (e->offs + e->end_offs >= e->size) {
        e->error = 1;
        return -1;
      }
      e->buf[e->size - 1 - (e->end_offs++)] = (uint8_t)(w & 255u);
      w >>= 8;
      used -= 8;
    }
  }
  w |= val << used;
  used += (int)bits;
  e->end_window = w;
  e->nend_bits = used;
  return 0;
}

static inline int cats_native_opus_range_encode_uint(cats_native_opus_range_encoder*e,
    uint32_t val, uint32_t ft)
{
  uint32_t ft1, ftb, top, v;
  if (!e || e->error || ft < 2 || val >= ft) {
    if (e)e->error = 1;
    return -1;
  }
  ft1 = ft - 1;
  ftb = cats_native_opus_range_ilog(ft1);
  if (ftb > 8) {
    ftb -= 8;
    top = (ft1 >> ftb) +1;
    v = val >> ftb;
    if (cats_native_opus_range_encode(e, v, v + 1, top))return -1;
    return cats_native_opus_range_encode_bits(e, val & ((1u << ftb) -1u), ftb);
  }
  return cats_native_opus_range_encode(e, val, val + 1, ft);
}

static inline int cats_native_opus_range_encoder_finish(cats_native_opus_range_encoder*e)
{
  int l;
  uint32_t mask, end, window;
  int used;
  if (!e || e->error)return -1;
  l = 32 - (int)cats_native_opus_range_ilog(e->rng);
  mask = (UINT32_C(0x7fffffff) >> l);
  end = (e->low + mask) & ~mask;
  if ((end | mask) >= e->low + e->rng) {
    ++l;
    mask >>= 1;
    end = (e->low + mask) & ~mask;
  }
  while (l > 0) {
    cats_native_opus_range_carry(e, end >> 23);
    end = (end << 8)&UINT32_C(0x7fffffff);
    l -= 8;
  }
  if (e->rem >= 0 || e->ext > 0)cats_native_opus_range_carry(e, 0);
  window = e->end_window;
  used = e->nend_bits;
  while (used > 0) {
    if (e->offs + e->end_offs >= e->size) {
      e->error = 1;
      return -1;
    }
    e->buf[e->size - 1 - (e->end_offs++)] = (uint8_t)(window & 255u);
    window >>= 8;
    used -= 8;
  }
  return e->error ? -1 : 0;
}
#endif /* CATS_NATIVE_OPUS_RANGE_H_P5 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_range.h ---- */

#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_H_P2
#define CATS_NATIVE_OPUS_CELT_H_P2
#define CATS_NATIVE_OPUS_CELT_MAX_FINE_BITS 8
static const uint8_t cats_native_opus_celt_prob[4][2][42] = {
  { {72, 127, 65, 129, 66, 128, 65, 128, 64, 128, 62, 128, 64, 128, 64, 128, 92, 78, 92, 79, 92, 78, 90, 79, 116, 41, 115, 40, 114, 40, 132, 26, 132, 26, 145, 17, 161, 12, 176, 10, 177, 11},
    {24, 179, 48, 138, 54, 135, 54, 132, 53, 134, 56, 133, 55, 132, 55, 132, 61, 114, 70, 96, 74, 88, 75, 88, 87, 74, 89, 66, 91, 67, 100, 59, 108, 50, 120, 40, 122, 37, 97, 43, 78, 50}
  },
  { {83, 78, 84, 81, 88, 75, 86, 74, 87, 71, 90, 73, 93, 74, 93, 74, 109, 40, 114, 36, 117, 34, 117, 34, 143, 17, 145, 18, 146, 19, 162, 12, 165, 10, 178, 7, 189, 6, 190, 8, 177, 9},
    {23, 178, 54, 115, 63, 102, 66, 98, 69, 99, 74, 89, 71, 91, 73, 91, 78, 89, 86, 80, 92, 66, 93, 64, 102, 59, 103, 60, 104, 60, 117, 52, 123, 44, 138, 35, 133, 31, 97, 38, 77, 45}
  },
  { {61, 90, 93, 60, 105, 42, 107, 41, 110, 45, 116, 38, 113, 38, 112, 38, 124, 26, 132, 27, 136, 19, 140, 20, 155, 14, 159, 16, 158, 18, 170, 13, 177, 10, 187, 8, 192, 6, 175, 9, 159, 10},
    {21, 178, 59, 110, 71, 86, 75, 85, 84, 83, 91, 66, 88, 73, 87, 72, 92, 75, 98, 72, 105, 58, 107, 54, 115, 52, 114, 55, 112, 56, 129, 51, 132, 40, 150, 33, 140, 29, 98, 35, 77, 42}
  },
  { {42, 121, 96, 66, 108, 43, 111, 40, 117, 44, 123, 32, 120, 36, 119, 33, 127, 33, 134, 34, 139, 21, 147, 23, 152, 20, 158, 25, 154, 26, 166, 21, 173, 16, 184, 13, 184, 10, 150, 13, 139, 15},
    {22, 178, 63, 114, 74, 82, 84, 83, 92, 82, 103, 62, 96, 72, 96, 67, 101, 73, 107, 72, 113, 55, 118, 52, 125, 52, 118, 52, 117, 55, 135, 49, 137, 39, 157, 32, 145, 29, 97, 33, 77, 40}
  }
};

static const float cats_native_opus_celt_pred_coef[4] = {29440.f / 32768.f, 26112.f / 32768.f, 21248.f / 32768.f, 16384.f / 32768.f};

static const float cats_native_opus_celt_beta_coef[4] = {30147.f / 32768.f, 22282.f / 32768.f, 12124.f / 32768.f, 6554.f / 32768.f};
#endif /* CATS_NATIVE_OPUS_CELT_H_P2 */

/* v127: CELT pulse vector quantisation (PVQ), band-shape reconstruction,
 * inverse spreading, energy denormalisation and a reference slow IMDCT.
 * Based on RFC 6716 4.3.4-4.3.6 and Filmcraft celt/bands.rs (MIT).
 * These stages are directly usable for a complete decoder, but do NOT by
 * themselves implement CELT bit allocation, TF, band splitting or overlap.
 * Unlike some simple PVQ implementations, no heap allocations are required.
 */
#include <stddef.h>
#include <math.h>
#include <float.h>
#include <limits.h>

#ifndef CATS_NATIVE_OPUS_CELT_H_P4
#define CATS_NATIVE_OPUS_CELT_H_P4
#define CATS_NATIVE_OPUS_CELT_PVQ_MAX_K 256u
#define CATS_NATIVE_OPUS_CELT_PVQ_MAX_N 960u
/* Counts signed integer N-vectors with L1 norm K, saturating at UINT32_MAX+1.
 * V(0,0)=1; V(n,0)=1; V(n,k)=V(n-1,k)+V(n,k-1)+V(n-1,k-1).
 */
static inline uint64_t cats_native_opus_celt_pvq_count(unsigned n, unsigned k)
{
  uint64_t row[CATS_NATIVE_OPUS_CELT_PVQ_MAX_K + 1], old[CATS_NATIVE_OPUS_CELT_PVQ_MAX_K + 1];
  uint64_t *a = row,*b = old,*tmp;
  unsigned i, j;
  if (!n || n > CATS_NATIVE_OPUS_CELT_PVQ_MAX_N || k > CATS_NATIVE_OPUS_CELT_PVQ_MAX_K)return 0;
  /* The one/two-dimensional codebooks admit exact closed-form counts. */
  if (k == 0)return 1;
  if (n == 1)return 2;
  if (n == 2)return (uint64_t)4 * k;
  for (j = 0; j <= k; j++)a[j] = (j == 0);
  for (i = 1; i <= n; i++) {
    b[0] = 1;
    for (j = 1; j <= k; j++) {
      uint64_t val = a[j] + b[j - 1] + a[j - 1];
      b[j] = val > UINT64_C(0x100000000) ? UINT64_C(0x100000000) : val;
    }
    tmp = a;
    a = b;
    b = tmp;
  }
  return a[k];
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P4 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P8
#define CATS_NATIVE_OPUS_CELT_H_P8

static const uint8_t cats_native_opus_celt_ebands[22] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 34, 40, 48, 60, 78, 100};

static const float cats_native_opus_celt_e_means[21] = {
  6.4375f, 6.25f, 5.75f, 5.3125f, 5.0625f, 4.8125f, 4.5f, 4.375f, 4.875f,
  4.6875f, 4.5625f, 4.4375f, 4.875f, 4.625f, 4.3125f, 4.5f, 4.375f,
  4.625f, 4.75f, 4.4375f, 3.75f
};
#endif /* CATS_NATIVE_OPUS_CELT_H_P8 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P12
#define CATS_NATIVE_OPUS_CELT_H_P12

/* v128: CELT TF-resolution signalling, dynamic per-band bit allocation and
 * standard-rate table search (RFC 6716 section 4.3.3).
 * Derived from RFC 6716 and MIT Filmcraft celt/rate.rs and celt/mod.rs.
 * Integer bit accounting is in 1/8-bit units, as in the normative decoder.
 * A complete audible CELT decoder additionally needs full PVQ band recursion,
 * energy fine refinement, overlap-add and deemphasis, and SILK for speech.
 */
static const uint8_t cats_native_opus_celt_alloc_table[21][11] = {
  {0, 90, 110, 118, 126, 134, 144, 152, 162, 172, 200},
  {0, 80, 100, 110, 119, 127, 137, 145, 155, 165, 200},
  {0, 75, 90, 103, 112, 120, 130, 138, 148, 158, 200},
  {0, 69, 84, 93, 104, 114, 124, 132, 142, 152, 200},
  {0, 63, 78, 86, 95, 103, 113, 123, 133, 143, 200},
  {0, 56, 71, 80, 89, 97, 107, 117, 127, 137, 200},
  {0, 49, 65, 75, 83, 91, 101, 111, 121, 131, 200},
  {0, 40, 58, 70, 78, 85, 95, 105, 115, 125, 200},
  {0, 34, 51, 65, 72, 78, 88, 98, 108, 118, 198},
  {0, 29, 45, 59, 66, 72, 82, 92, 102, 112, 193},
  {0, 20, 39, 53, 60, 66, 76, 86, 96, 106, 188},
  {0, 18, 32, 47, 54, 60, 70, 80, 90, 100, 183},
  {0, 10, 26, 40, 47, 54, 64, 74, 84, 94, 178},
  {0, 0, 20, 31, 39, 47, 57, 67, 77, 87, 173},
  {0, 0, 12, 23, 32, 41, 51, 61, 71, 81, 168},
  {0, 0, 0, 15, 25, 35, 45, 55, 65, 75, 163},
  {0, 0, 0, 4, 17, 29, 39, 49, 59, 69, 158},
  {0, 0, 0, 0, 12, 23, 33, 43, 53, 63, 153},
  {0, 0, 0, 0, 1, 16, 26, 36, 46, 56, 148},
  {0, 0, 0, 0, 0, 10, 15, 20, 30, 45, 129},
  {0, 0, 0, 0, 0, 1, 1, 1, 1, 20, 104}
};
#endif /* CATS_NATIVE_OPUS_CELT_H_P12 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P14
#define CATS_NATIVE_OPUS_CELT_H_P14

static const int cats_native_opus_celt_log2_frac_table[24] = {
  0, 8, 13, 16, 19, 21, 23, 24, 26, 27, 28, 29, 30, 31, 32, 32, 33, 34, 34, 35, 36, 36, 37, 37
};

static inline int cats_native_opus_celt_min_i(int a, int b)
{
  return a < b ? a : b;
}

static inline int cats_native_opus_celt_max_i(int a, int b)
{
  return a > b ? a : b;
}

/* Exact integer version of CELT's conservative log2 in fractional bits. */
static inline int cats_native_opus_celt_log2_frac(uint32_t val, unsigned frac)
{
  int l, acc;
  unsigned b;
  if (!val || frac > 3)return -1;
  l = (int)cats_native_opus_range_ilog(val);
  if ((val & (val - 1u)) == 0)return (l - 1) << frac;
  if (l > 16)val = ((val - 1u) >> (l - 16)) + 1u;
  else val <<= (16 - l);
  acc = (l - 1) << frac;
  for (;;) {
    b = val >> 16;
    acc += (int)b << frac;
    val = (val + b) >> b;
    val = (uint32_t)(((uint64_t)val * val + 0x7fffu) >> 15);
    if (frac == 0)break;
    --frac;
  }
  return acc + (val > 0x8000u);
}

static inline unsigned cats_native_opus_celt_get_pulses(int i)
{
  return i < 0 ? 0u : (i < 8 ? (unsigned)i:(unsigned)(8+(i&7)) << ((i >> 3) -1));
}

/* Compute canonical PVQ rate. Cache tables can be generated from this, with
 * no runtime allocation and no dependency on libopus. */
static inline int cats_native_opus_celt_pvq_rate(unsigned n, unsigned k)
{
  uint64_t count;
  if (!n || !k)return 0;
  if (n == 1)return 8;
  count = cats_native_opus_celt_pvq_count(n, k);
  if (count < 2 || count > UINT32_MAX)return -1;
  return cats_native_opus_celt_log2_frac((uint32_t)count, 3);
}

static inline unsigned cats_native_opus_celt_max_pseudo(unsigned n)
{
  int i = 0;
  while (i < 40) {
    unsigned k = cats_native_opus_celt_get_pulses(i + 1);
    if (!k || cats_native_opus_celt_pvq_count(n, k) > UINT32_MAX)break;
    ++i;
  }
  return (unsigned)i;
}

static inline int cats_native_opus_celt_caps(unsigned lm, unsigned channels, int caps[21])
{
  unsigned i;
  if (!caps || lm > 3 || channels < 1 || channels > 2)return -1;
  for (i = 0; i < 21; i++) {
    int n0 = (int)cats_native_opus_celt_ebands[i + 1] - (int)cats_native_opus_celt_ebands[i];
    int mb, ndof, offset, num, den, qb, lm0 = 0, n, steps, k, w, maxbits;
    if ((n0 << (int)lm) == 1)maxbits = (int)channels * 9 * 8;
    else {
      unsigned maxp;
      int lp;
      if (n0 > 2) {
        n0 >>= 1;
        lm0 = -1;
      } else if (n0 <= 1) {
        lm0 = (int)(lm < 1 ? lm : 1);
        n0 <<= lm0;
      }
      maxp = cats_native_opus_celt_max_pseudo((unsigned)n0);
      lp = cats_native_opus_celt_pvq_rate((unsigned)n0, cats_native_opus_celt_get_pulses((int)maxp));
      if (lp < 0)return -1;
      mb = lp;
      n = n0;
      steps = (int)lm - lm0;
      for (k = 0; k < steps; k++) {
        mb <<= 1;
        offset = (cats_native_opus_celt_log2_frac((unsigned)(cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]), 3) + ((lm0 + k) * 8)) / 2 - 4;
        num = 459 * ((2 * n - 1) * offset + mb);
        den = ((2 * n - 1) << 9) -459;
        qb = cats_native_opus_celt_min_i((num + (den >> 1)) / den, 57);
        mb += qb;
        n <<= 1;
      }
      if (channels == 2) {
        mb <<= 1;
        offset = (cats_native_opus_celt_log2_frac((unsigned)(cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]), 3) + ((int)lm << 3)) / 2 - (n == 2 ? 16 : 4);
        ndof = 2 * n - 1 - (n == 2);
        num = (n == 2 ? 512 : 487) * (mb + ndof * offset);
        den = (ndof << 9) - (n == 2 ? 512 : 487);
        qb = cats_native_opus_celt_min_i((num + (den >> 1)) / den, n == 2 ? 64 : 61);
        mb += qb;
      }
      ndof = (int)channels * n + (channels == 2 && n > 2);
      offset = (cats_native_opus_celt_log2_frac((unsigned)(cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]), 3) + ((int)lm << 3)) / 2 - 21;
      if (n == 2)offset += 2;
      num = mb + ndof * offset;
      den = (ndof - 1) << 3;
      qb = cats_native_opus_celt_min_i((num + (den >> 1)) / den, 8);
      mb += (int)channels * qb * 8;
      maxbits = mb;
    }
    w = (int)channels * (int)(cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]) << lm;
    caps[i] = (4 * maxbits / w) -64;
    if (caps[i] < 0)caps[i] = 0;
    if (caps[i] > 255)caps[i] = 255;
    caps[i] = (caps[i] + 64) * (int)channels * (int)(cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]) * (1 << (int)lm)>>2;
  }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P14 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P16
#define CATS_NATIVE_OPUS_CELT_H_P16

typedef struct {
  int pulses[21], fine[21], priority[21], offsets[21], tf[21];
  unsigned coded_bands, intensity;
  int dual_stereo, balance, spread, alloc_trim;
  unsigned tell_bits;
  int anti_collapse_reserved; /* RFC 6716 transient LM>=2: one raw bit */
} cats_native_opus_celt_allocation;
#endif /* CATS_NATIVE_OPUS_CELT_H_P16 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_celt.h ---- */

/* ---- inlined from cats_native_opus.h ---- */
/* dependency provided above: cats_native_opus.h */

/* ---- end cats_native_opus.h ---- */

#include <math.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_PCM_H_P3
#define CATS_NATIVE_OPUS_CELT_PCM_H_P3

/* v141: precomputed CELT LM=-1/0 mono PVQ bit-cost tables (1/8 bits),
 * generated using the existing canonical integer V(N,K) and log2_frac.
 * -1 denotes a vector count larger than the 32-bit range coder can encode.
 * 10 widths x 41 pseudo-pulse indices = 820 bytes of constant ROM.
 * Avoids repeated quadratic table reconstruction per frame.
 */
static const unsigned char cats_native_opus_celt_mono_cache_width[10] = {2, 3, 4, 6, 8, 9, 11, 12, 18, 22};

static const int16_t cats_native_opus_celt_mono_cache_bits[10][41] = {
  {0, 16, 24, 29, 32, 35, 37, 39, 40, 42, 43, 44, 45, 46, 47, 48, 48, 50, 51, 52, 53, 54, 55, 56, 56, 58, 59, 60, 61, 62, 63, 64, 64, 66, 67, 68, 69, 70, 71, 72, 72},
  {0, 21, 34, 42, 49, 54, 58, 62, 65, 67, 70, 72, 74, 76, 77, 79, 81, 83, 86, 88, 90, 92, 93, 95, 97, 99, 102, 104, 106, 108, 109, 111, 113, 115, 118, 120, 122, 124, 125, 127, 129},
  {0, 24, 40, 52, 61, 68, 74, 80, 84, 88, 92, 95, 98, 101, 103, 106, 108, 112, 116, 119, 122, 125, 127, 130, 132, 136, 140, 143, 146, 149, 151, 154, 156, 160, 164, 167, 170, 173, 175, 178, 180},
  {0, 29, 50, 66, 79, 90, 100, 108, 115, 121, 127, 133, 137, 142, 146, 150, 154, 160, 166, 172, 177, 181, 186, 190, 193, 200, 206, 212, 217, 221, 226, 230, 233, 240, 246, 252, -1, -1, -1, -1, -1},
  {0, 32, 56, 76, 92, 106, 118, 129, 139, 147, 155, 162, 169, 175, 181, 186, 191, 201, 209, 216, 223, 230, 236, 241, 246, 256, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
  {0, 34, 59, 80, 98, 113, 126, 138, 149, 158, 167, 175, 183, 190, 196, 202, 208, 218, 228, 236, 244, 252, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
  {0, 36, 64, 87, 107, 124, 140, 153, 166, 178, 188, 198, 207, 215, 223, 231, 238, 251, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
  {0, 37, 66, 90, 111, 129, 145, 160, 174, 186, 197, 208, 218, 227, 235, 243, 251, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
  {0, 42, 75, 104, 129, 152, 173, 192, 210, 226, 242, 256, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
  {0, 44, 80, 111, 139, 164, 187, 208, 228, 247, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
};

static inline int cats_native_opus_celt_rate_to_index(unsigned n, int budget)
{
  unsigned max = 0, lo = 0, hi = 0, ci, found = 0;
  const int16_t *rates = NULL;
  int b = budget - 1;
  for (ci = 0; ci < 10; ci++)if (cats_native_opus_celt_mono_cache_width[ci] == n) {
      rates = cats_native_opus_celt_mono_cache_bits[ci];
      found = 1;
      break;
    }
  if (found) {
    max = 0;
    for (ci = 1; ci <= 40; ci++) {
      if (rates[ci] < 0)break;
      max = ci;
    }
    hi = max;
  } else {
    max = cats_native_opus_celt_max_pseudo(n);
    hi = max;
  }
  unsigned t;
  for (t = 0; t < 6; t++) {
    unsigned mid = (lo + hi + 1u) >> 1;
    int v = (rates ? rates[mid] : cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses((int)mid))) - 1;
    if (v >= b)hi = mid;
    else lo = mid;
  }
  if (hi == 0)return 0;
  {
    int rb = (rates ? rates[hi] : cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses((int)hi))) - 1;
    int lb = lo ? (rates ? rates[lo] : cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses((int)lo))) - 1 : -1;
    return b - lb <= rb - b ? (int)lo : (int)hi;
  }
}
#endif /* CATS_NATIVE_OPUS_CELT_PCM_H_P3 */

#ifdef __cplusplus
}
#endif
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ---- inlined from cats_native_opus.h ---- */
/* dependency provided above: cats_native_opus.h */

/* ---- end cats_native_opus.h ---- */

/* ---- inlined from cats_native_opus_silk.h ---- */
/* dependency provided above: cats_native_opus_silk.h */

/* ---- end cats_native_opus_silk.h ---- */

/* ---- inlined from cats_native_opus_silk_resample.h ---- */
/* dependency provided above: cats_native_opus_silk_resample.h */

/* ---- end cats_native_opus_silk_resample.h ---- */

/* ---- inlined from cats_native_opus_celt_pcm.h ---- */
/* dependency provided above: cats_native_opus_celt_pcm.h */

/* ---- end cats_native_opus_celt_pcm.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_AUDIO_H_P1
#define CATS_NATIVE_OPUS_AUDIO_H_P1
/* Explicit runtime opt-in for experimental CELT mono LM=2/3.
 * The pre-v548 compile-time flags remain honored for direct cats_native_opus_audio
 * clients; the default builds remain disabled. The Ogg PCM facade uses its
 * own per-open flags and never silently inherits these experiments. */
#ifndef CATS_NATIVE_OPUS_AUDIO_EXPERIMENTAL_CELT10
#define CATS_NATIVE_OPUS_AUDIO_EXPERIMENTAL_CELT10 0
#endif
#ifndef CATS_NATIVE_OPUS_AUDIO_EXPERIMENTAL_CELT20
#define CATS_NATIVE_OPUS_AUDIO_EXPERIMENTAL_CELT20 0
#endif
#endif /* CATS_NATIVE_OPUS_AUDIO_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_audio.h ---- */

/* ---- inlined from cats_native_opus_silk_ogg_native.h ---- */
/* dependency provided above: cats_native_opus_silk_ogg_native.h */

/* ---- end cats_native_opus_silk_ogg_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_multistream_native.h ---- */

/* The default decoder is native. For intentionally external libopus
 * integration include optional/cats_native_opus_libopus_decode.h explicitly. */
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_UNIFIED_H_P5
#define CATS_OPUS_UNIFIED_H_P5
#define CATS_OPUS_SILENCE_INVALID (-1)
#endif /* CATS_OPUS_UNIFIED_H_P5 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* ---- inlined from cats_native_opus.h ---- */
/* dependency provided above: cats_native_opus.h */

/* ---- end cats_native_opus.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_OPUS_OGG_NATIVE_H_P1
#define CATS_OPUS_OGG_NATIVE_H_P1
#define CATS_OPUS_OGG_OK 0
#define CATS_OPUS_OGG_INVALID (-1)
#define CATS_OPUS_OGG_CAPACITY (-2)
#endif /* CATS_OPUS_OGG_NATIVE_H_P1 */

#ifndef CATS_OPUS_OGG_NATIVE_H_P3
#define CATS_OPUS_OGG_NATIVE_H_P3

typedef struct cats_opus_packet {
  const uint8_t *data;
  size_t bytes;
} cats_opus_packet;
#endif /* CATS_OPUS_OGG_NATIVE_H_P3 */

#ifndef CATS_OPUS_OGG_NATIVE_H_P5
#define CATS_OPUS_OGG_NATIVE_H_P5

static inline uint32_t cats_opus__ogg_crc(const uint8_t *p, size_t bytes)
{
  uint32_t crc = 0;
  size_t i;
  unsigned j;
  for (i = 0; i < bytes; i++) {
    crc ^= (uint32_t)(i >= 22u && i < 26u ? 0u : p[i]) << 24;
    for (j = 0; j < 8; j++)crc = (crc << 1) ^ ((crc & 0x80000000u) ? 0x04c11db7u : 0u);
  }
  return crc;
}

static inline unsigned cats_opus__ogg_rd32(const uint8_t *p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}
#endif /* CATS_OPUS_OGG_NATIVE_H_P5 */

#ifndef CATS_OPUS_OGG_NATIVE_H_P7
#define CATS_OPUS_OGG_NATIVE_H_P7

static inline void cats_opus__ogg_wr32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}

static inline void cats_opus__ogg_wr64(uint8_t *p, uint64_t v)
{
  cats_opus__ogg_wr32(p, (uint32_t)v);
  cats_opus__ogg_wr32(p + 4, (uint32_t)(v >> 32));
}

/* One packet/page. Legal Opus packets fit (<=65024 bytes).
 * Encoding is atomic on capacity errors; Ogg checksum covers header+lacing+data. */
static inline size_t cats_opus__ogg_page_size(size_t bytes)
{
  return bytes <= 65024u ? 27u+bytes / 255u+1u+bytes : 0u;
}

static inline void cats_opus__ogg_page(uint8_t *p, uint32_t serial, uint32_t seq,
                                       unsigned flags, uint64_t gp, const uint8_t *data, size_t bytes)
{
  size_t i, seg = bytes / 255u+1u, used = 0, remain = bytes;
  memset(p, 0, 27u+seg);
  memcpy(p, "OggS", 4);
  p[5] = (uint8_t)flags;
  cats_opus__ogg_wr64(p + 6, gp);
  cats_opus__ogg_wr32(p + 14, serial);
  cats_opus__ogg_wr32(p + 18, seq);
  p[26] = (uint8_t)seg;
  for (i = 0; i < seg; i++) {
    size_t n = remain > 255u ? 255u : remain;
    p[27u+i] = (uint8_t)n;
    used += n;
    remain -= n;
  }
  (void)used;
  memcpy(p + 27u+seg, data, bytes);
  cats_opus__ogg_wr32(p + 22, cats_opus__ogg_crc(p, 27u+seg + bytes));
}
#endif /* CATS_OPUS_OGG_NATIVE_H_P7 */

#ifndef CATS_OPUS_OGG_NATIVE_H_P8
#define CATS_OPUS_OGG_NATIVE_H_P8

/* `end_granule == UINT64_MAX` means full decoded duration. Otherwise only
 * final-packet trim may be specified. Output includes OpusHead/OpusTags.
 * Sizing with dst==NULL; no output writes on invalid/capacity errors.
 * Format: family-0 mono/stereo only; packets <=65024 and one per page. */
static inline int cats_opus_ogg_mux_ex(const cats_opus_packet *packets, size_t count,
                                       unsigned channels, unsigned pre_skip, uint32_t input_rate, int gain_q8,
                                       uint32_t serial, uint64_t end_granule,
                                       uint8_t *dst, size_t capacity, size_t *written)
{
  static const uint8_t tags[20] = {'O', 'p', 'u', 's', 'T', 'a', 'g', 's', 4, 0, 0, 0, 'c', 'a', 't', 's', 0, 0, 0, 0};
  uint8_t head[19] = {0};
  size_t i, bytes = 47u+48u, at = 0;
  uint64_t total = 0, final;
  unsigned duration = 0, frames;
  if (written) * written = 0;
  if (!written || !packets || !count || channels < 1u || channels > 2u || pre_skip > 65535u ||
      gain_q8 < -32768 || gain_q8 > 32767 || count > UINT32_MAX - 2u)
    return CATS_OPUS_OGG_INVALID;
  for (i = 0; i < count; i++) {
    size_t page = cats_opus__ogg_page_size(packets[i].bytes);
    if (!page || !packets[i].data || !packets[i].bytes ||
        cats_native_opus_packet_samples(packets[i].data, packets[i].bytes, &duration, &frames) ||
        total > INT64_MAX - (uint64_t)duration || page > SIZE_MAX - bytes)
      return CATS_OPUS_OGG_INVALID;
    total += duration;
    bytes += page;
  }
  final = end_granule == UINT64_MAX ? total : end_granule;
  if (final > total || final < total - duration || final < pre_skip)
    return CATS_OPUS_OGG_INVALID;
  *written = bytes;
  if (!dst)return CATS_OPUS_OGG_OK;
  if (capacity < bytes) {
    *written = 0;
    return CATS_OPUS_OGG_CAPACITY;
  }
  memcpy(head, "OpusHead", 8);
  head[8] = 1u;
  head[9] = (uint8_t)channels;
  head[10] = (uint8_t)pre_skip;
  head[11] = (uint8_t)(pre_skip >> 8);
  cats_opus__ogg_wr32(head + 12, input_rate);
  head[16] = (uint8_t)gain_q8;
  head[17] = (uint8_t)((uint16_t)gain_q8 >> 8);
  cats_opus__ogg_page(dst + at, serial, 0u, 2u, 0u, head, 19u);
  at += 47u;
  cats_opus__ogg_page(dst + at, serial, 1u, 0u, 0u, tags, 20u);
  at += 48u;
  total = 0;
  for (i = 0; i < count; i++) {
    size_t page = cats_opus__ogg_page_size(packets[i].bytes);
    cats_native_opus_packet_samples(packets[i].data, packets[i].bytes, &duration, &frames);
    total += duration;
    cats_opus__ogg_page(dst + at, serial, (uint32_t)i + 2u, i + 1u == count ? 4u : 0u,
                        i + 1u == count ? final : total, packets[i].data, packets[i].bytes);
    at += page;
  }
  return CATS_OPUS_OGG_OK;
}

/* Simple default: 48kHz source rate metadata and 0dB output gain. */
static inline int cats_opus_ogg_mux(const cats_opus_packet *packets, size_t count,
                                    unsigned channels, unsigned pre_skip, uint32_t serial, uint64_t end_granule,
                                    uint8_t *dst, size_t capacity, size_t *written)
{
  return cats_opus_ogg_mux_ex(packets, count, channels, pre_skip, 48000u, 0,
                              serial, end_granule, dst, capacity, written);
}
#endif /* CATS_OPUS_OGG_NATIVE_H_P8 */

#ifdef __cplusplus
}
#endif

/* Canonical cats_* entry points for the existing restricted native Opus PCM
 * decoder. Requires a supported elementary Opus profile; no dynamic loader. */
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* v728: Native CELT encoder-side PCM spectral analysis for nonzero audio.
 * 48 kHz mono windowed MDCT with standard CELT band boundaries. This is a
 * scalar reference transform (O(N^2)), not Opus's bit-exact short-overlap
 * MDCT. Rate control, PVQ, range coding and compressed PCM packets are not
 * implemented; general-purpose Opus PCM encoding remains unsupported. */
#include <math.h>

#ifndef CATS_OPUS_UNIFIED_H_P11
#define CATS_OPUS_UNIFIED_H_P11
static inline int cats_opus_celt_analyze_48k(
  const float *time, size_t samples, unsigned n,
  float *spectrum, size_t spectrum_capacity, float band_energy[21])
{
  unsigned i, k, b, scale;
  double bands[21] = {0};
  if (!time || !spectrum || !band_energy ||
      (n != 120u && n != 240u && n != 480u && n != 960u) ||
      samples != (size_t)n * 2u || spectrum_capacity < n)return CATS_OPUS_SILENCE_INVALID;
  for (i = 0; i < 2u * n; i++)if (!isfinite(time[i]))return CATS_OPUS_SILENCE_INVALID;
  scale = n / 120u;
  for (k = 0; k < n; k++) {
    double sum = 0, angle = (3.14159265358979323846 / (double)n) * (k + 0.5);
    for (i = 0; i < 2u * n; i++) {
      double window = sin(3.14159265358979323846 * ((double)i + 0.5) / (2.0 * n));
      sum += (double)time[i] * window * cos(angle * ((double)i + 0.5 + (double)n / 2.0));
    }
    spectrum[k] = (float)(sum / (double)n);
  }
  for (b = 0; b < 21u; b++) {
    unsigned lo = cats_native_opus_celt_ebands[b] * scale;
    unsigned hi = cats_native_opus_celt_ebands[b + 1u] * scale;
    for (k = lo; k < hi; k++)bands[b] += (double)spectrum[k] * spectrum[k];
  }
  for (b = 0; b < 21u; b++)band_energy[b] = (float)bands[b];
  return 0;
}
#endif /* CATS_OPUS_UNIFIED_H_P11 */
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>

/* ---- inlined from cats_native_opus_range.h ---- */
/* dependency provided above: cats_native_opus_range.h */

/* ---- end cats_native_opus_range.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P1
#define CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P1
#define CATS_OPUS_PVQ_MAX_N 176u
#define CATS_OPUS_PVQ_MAX_K 128u
#define CATS_OPUS_PVQ_ERROR (-1)
#define CATS_OPUS_PVQ_UNSUPPORTED (-2)
/* Table V(n,k): number of signed integer vectors with sum(abs(v))=k.
 * Each table is local; there is no global cache, heap or race condition.
 * Caller requests only PVQ partitions that fit the 32-bit RFC range coder. */
static inline int cats_opus_pvq_table(unsigned n, unsigned k, uint32_t *table)
{
  unsigned a, b, stride = k + 1u;
  if (!table || !n || !k || n > CATS_OPUS_PVQ_MAX_N || k > CATS_OPUS_PVQ_MAX_K)return -1;
  memset(table, 0, (size_t)(n + 1u) * (k + 1u)*sizeof(uint32_t));
  table[0] = 1u;
  for (a = 1; a <= n; a++) {
    table[(size_t)a * stride] = 1;
    for (b = 1; b <= k; b++) {
      uint64_t value = (uint64_t)table[(size_t)(a - 1u) * stride + b] +
                       table[(size_t)a * stride + b - 1u] + table[(size_t)(a - 1u) * stride + b - 1u];
      table[(size_t)a * stride + b] = (uint32_t)(value > UINT32_MAX ? UINT32_MAX : value);
    }
  }
  return table[(size_t)n * stride + k] < 2u || table[(size_t)n * stride + k] == UINT32_MAX ? -2 : 0;
}

/* CWRS ranking matches the official CELT decode_pulses order:
 * +largest magnitude ... 0 ... -largest magnitude, with recursively ranked
 * suffix vectors. The signed pulse vector must sum to exactly K pulses. */
static inline int cats_opus_pvq_rank(const int16_t *pulses, unsigned n, unsigned k,
                                     uint32_t *rank, uint32_t *total)
{
  uint32_t table[(CATS_OPUS_PVQ_MAX_N + 1u) * (CATS_OPUS_PVQ_MAX_K + 1u)];
  unsigned i, kk = k, stride = k + 1u;
  uint64_t index = 0u;
  int rc;
  if (!pulses || !rank || !total || !n || n > CATS_OPUS_PVQ_MAX_N || k > CATS_OPUS_PVQ_MAX_K)return CATS_OPUS_PVQ_ERROR;
  if (k == 0u) {
    for (i = 0; i < n; i++)if (pulses[i])return CATS_OPUS_PVQ_ERROR;
    *rank = 0u;
    *total = 1u;
    return 0;
  }
  rc = cats_opus_pvq_table(n, k, table);
  if (rc)return CATS_OPUS_PVQ_UNSUPPORTED;
  for (i = 0; i < n; i++) {
    unsigned rem = n - i, mag, m;
    uint64_t positive = 0u, earlier = 0u;
    int val = pulses[i];
    mag = (unsigned)(val < 0 ? -(int64_t)val : val);
    if (mag > kk)return CATS_OPUS_PVQ_ERROR;
    for (m = 1; m <= kk; m++) {
      const uint32_t v = table[(size_t)(rem - 1u) * stride + kk - m];
      positive += v;
      if (m > mag)earlier += v;
    }
    if (val > 0)index += earlier;
    else if (val == 0)index += positive;
    else index += positive + table[(size_t)(rem - 1u) * stride + kk] + earlier;
    kk -= mag;
  }
  if (kk || index >= table[(size_t)n * stride + k])return CATS_OPUS_PVQ_ERROR;
  *rank = (uint32_t)index;
  *total = table[(size_t)n * stride + k];
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P1 */

#ifndef CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P3
#define CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P3

/* Entropy-encode PVQ shape into a shared CELT Opus arithmetic coder. */
static inline int cats_opus_pvq_encode(cats_native_opus_range_encoder *coder,
                                       const int16_t *pulses, unsigned n, unsigned k)
{
  uint32_t rank, total;
  int rc;
  if (!coder)return CATS_OPUS_PVQ_ERROR;
  rc = cats_opus_pvq_rank(pulses, n, k, &rank, &total);
  if (rc)return rc;
  return total == 1u ? 0 : cats_native_opus_range_encode_uint(coder, rank, total);
}
#endif /* CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P3 */

#ifndef CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P5
#define CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P5

/* Simple CELT-band pulse quantizer: greedy projection to integer pulses.
 * For actual full Opus packet encoding, a psychoacoustic rate allocation,
 * overlap/window, all band-energy side information, and anti-collapse/stereo
 * coding still need implementation. This step is a real PVQ encoder stage. */
static inline int cats_opus_pvq_quantize(const float *band, unsigned n, unsigned k, int16_t *pulses)
{
  double weight[CATS_OPUS_PVQ_MAX_N], sum = 0.;
  unsigned i, j;
  if (!band || !pulses || !n || n > CATS_OPUS_PVQ_MAX_N || k > CATS_OPUS_PVQ_MAX_K)return -1;
  if (k == 0u) {
    memset(pulses, 0, (size_t)n * sizeof(*pulses));
    return 0;
  }
  for (i = 0; i < n; i++) {
    if (!isfinite(band[i]))return -1;
    weight[i] = fabs((double)band[i]);
    sum += weight[i];
  }
  if (sum < 1e-15)return -1;
  memset(pulses, 0, n * sizeof(int16_t));
  for (j = 0; j < k; j++) {
    unsigned selected = 0;
    double best = -1e300;
    for (i = 0; i < n; i++) {
      double metric = weight[i] * ((double)k / sum) - fabs((double)pulses[i]);
      if (metric > best) {
        best = metric;
        selected = i;
      }
    }
    pulses[selected] += (int16_t)(band[selected] >= 0.0f ? 1 : -1);
  }
  return 0;
}

/* Rate-distortion pulse selection for real nonzero CELT frequency bands.
 * The original simple projection is left intact for compatibility.
 * The new search maximises squared cosine similarity between the input band
 * and the *normalised* integer pulse vector. A refinement pass relocates
 * pulses until it cannot improve correlation. Both routines are native C99.
 * This is a transform-encoder component, not a complete Opus bitstream. */
static inline int cats_opus_pvq_quantize_rd(const float *band, unsigned n,
    unsigned k, int16_t *pulses)
{
  double weights[CATS_OPUS_PVQ_MAX_N], dot = 0., sq = 0., target = 0.;
  unsigned i, t, moves = 0u;
  if (!band || !pulses || !n || n > CATS_OPUS_PVQ_MAX_N || k > CATS_OPUS_PVQ_MAX_K)return -1;
  for (i = 0; i < n; i++) {
    double v = (double)band[i];
    if (!isfinite(v))return -1;
    weights[i] = fabs(v);
    target += v * v;
  }
  /* A spectral band may be exactly zero even when the CELT allocator
   * assigns PVQ pulses to it. A valid CWRS symbol is still required to keep
   * the range stream aligned. Quantize the arbitrary direction to axis 0;
   * the separately-coded (near-zero) energy controls audible amplitude.
   * This also handles tiny nonzero powers that underflow the RD metric. */
  if (k && target < 1e-25) {
    memset(pulses, 0, n * sizeof(*pulses));
    pulses[0] = (int16_t)k;
    return 0;
  }
  memset(pulses, 0, n * sizeof(*pulses));
  for (t = 0; t < k; t++) {
    unsigned best = 0u;
    double val = -1.;
    for (i = 0; i < n; i++) {
      const double p = (double)(pulses[i] < 0 ? -pulses[i] : pulses[i]);
      const double numerator = dot + weights[i];
      const double denominator = sq + 2.*p + 1.;
      const double score = numerator * numerator / denominator;
      if (score > val) {
        val = score;
        best = i;
      }
    }
    dot += weights[best];
    sq += 2.*fabs((double)pulses[best]) + 1.;
    pulses[best] += (int16_t)(band[best] < 0.f ? -1 : 1);
  }
  /* Local search cannot decrease the cosine-score; limit to K*N swaps
   * for a bounded runtime even on near-tie inputs. */
  while (k && moves < k + n) {
    unsigned from = 0u, to = 0u, found = 0u;
    const double current = dot * dot / sq;
    double best = current;
    for (i = 0; i < n; i++) {
      unsigned j;
      double pi = fabs((double)pulses[i]);
      if (!pi)continue;
      for (j = 0; j < n; j++) {
        const double pj = fabs((double)pulses[j]);
        double num, den, score;
        if (i == j)continue;
        num = dot - weights[i] + weights[j];
        den = sq - (2.*pi - 1.) + (2.*pj + 1.);
        score = num * num / den;
        if (score > best + 1e-11 * (current + 1e-10)) {
          best = score;
          from = i;
          to = j;
          found = 1;
        }
      }
    }
    if (!found)break;
    dot = dot - weights[from] + weights[to];
    sq = sq - (2.*fabs((double)pulses[from]) - 1.) +
         (2.*fabs((double)pulses[to]) + 1.);
    pulses[from] += (int16_t)(band[from] < 0.f ? 1 : -1);
    pulses[to] += (int16_t)(band[to] < 0.f ? -1 : 1);
    ++moves;
  }
  /* The legacy projection is a useful independent candidate. Never regress
   * its cosine alignment even for pathological narrow-band spectra. */
  if (k) {
    int16_t legacy[CATS_OPUS_PVQ_MAX_N];
    double ld = 0., le = 0.;
    if (!cats_opus_pvq_quantize(band, n, k, legacy)) {
      for (i = 0; i < n; i++) {
        ld += (double)band[i] * legacy[i];
        le += (double)legacy[i] * legacy[i];
      }
      if (le > 0. && ld * ld / le > dot * dot / sq + 1e-9 && ld > 0.)
        memcpy(pulses, legacy, (size_t)n * sizeof(*pulses));
    }
  }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P5 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <math.h>

/* ---- inlined from cats_native_opus_celt.h ---- */
/* dependency provided above: cats_native_opus_celt.h */

/* ---- end cats_native_opus_celt.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_COARSE_ENCODE_H_P1
#define CATS_NATIVE_OPUS_CELT_COARSE_ENCODE_H_P1
#define CATS_OPUS_CELT_COARSE_BAD_ARG (-1)
#define CATS_OPUS_CELT_COARSE_OUT_OF_RANGE (-2)
/* Encode the precise signed Laplace symbol which the CELT range decoder
 * reconstructs. Intervals mirror cats_native_opus_celt_laplace(), including the
 * unit-width long tail. fs and decay have the RFC CELT 15-bit scaling. */
static inline int cats_opus_celt_laplace_encode(
  cats_native_opus_range_encoder *e, int qi, uint32_t fs0, uint32_t decay)
{
  uint32_t fl = 0u, fs = fs0, m;
  if (!e || e->error || fs0 == 0 || fs0 >= 32768 || decay >= 16384 ||
      fs0 > 32736u || qi < -30000 || qi > 30000)return CATS_OPUS_CELT_COARSE_BAD_ARG;
  if (qi != 0) {
    m = (uint32_t)(qi < 0 ? -qi : qi);
    fl = fs0;
    fs = ((32768u-32u-fs0) * (16384u-decay) >> 15) +1u;
    while (m > 1u && fs > 1u) {
      fs *= 2u;
      fl += fs;
      fs = (((fs - 2u) * decay) >> 15) +1u;
      m--;
    }
    if (m > 1u) {
      if (m - 1u > (32768u-fl) / 2u)return CATS_OPUS_CELT_COARSE_OUT_OF_RANGE;
      fl += 2u * (m - 1u);
    }
    if (qi > 0)fl += fs;
  }
  if (!fs || fl >= 32768u || fs > 32768u-fl)
    return CATS_OPUS_CELT_COARSE_OUT_OF_RANGE;
  return cats_native_opus_range_encode(e, fl, fl + fs, 32768u);
}

/* Send explicit q symbols (signed low-rate coarse-energy residuals).
 * old_e: 21 bands/plane, previous reconstructed energies. On success
 * updated to *exactly* the same predictor state as coarse() decoder.
 * The shared range encoder needs sufficient space for all symbols; this
 * component deliberately does NOT implement 1- or 2-bit low-budget fallback
 * used by complete CELT frames. Use ample fixed storage for this stage.
 */
static inline int cats_opus_celt_coarse_encode_q(
  cats_native_opus_range_encoder *e, float old_e[42], const int8_t q[42],
  unsigned start, unsigned end, unsigned channels, unsigned lm, int intra)
{
  float prev[2] = {0.f, 0.f}, stage[42];
  unsigned i, ch;
  float coef, beta;
  const uint8_t *prob;
  if (!e || !old_e || !q || e->error || start >= end || end > 21u ||
      channels < 1u || channels > 2u || lm > 3u)return CATS_OPUS_CELT_COARSE_BAD_ARG;
  coef = intra ? 0.f : cats_native_opus_celt_pred_coef[lm];
  beta = intra ? 4915.f / 32768.f : cats_native_opus_celt_beta_coef[lm];
  prob = cats_native_opus_celt_prob[lm][intra != 0];
  for (i = 0; i < 42; i++)stage[i] = old_e[i];
  for (i = start; i < end; i++)for (ch = 0; ch < channels; ch++) {
      unsigned pi = 2u * (i < 20u ? i : 20u);
      float prev_e = stage[i + 21u * ch], x;
      int rc;
      if (!isfinite(prev_e))return CATS_OPUS_CELT_COARSE_BAD_ARG;
      rc = cats_opus_celt_laplace_encode(e, q[i + 21u * ch],
                                         (uint32_t)prob[pi] << 7u, (uint32_t)prob[pi + 1u] << 6u);
      if (rc)return rc;
      x = prev_e < -9.f ? -9.f : prev_e;
      stage[i + 21u * ch] = coef * x + prev[ch] + q[i + 21u * ch];
      prev[ch] += (1.f-beta) * q[i + 21u * ch];
    }
  for (i = 0; i < 42; i++)old_e[i] = stage[i];
  return 0;
}

/* Quantise real log-energy predictor residuals and entropy-code.
 * `target` uses CELT log-energy units (e.g. log2(spectral_norm)-E_MEAN);
 * reconstructed state is committed per symbol, not necessarily target.
 * q_out optional. Caller owns its range encoder and end-of-frame budget.
 */
static inline int cats_opus_celt_coarse_encode_target(
  cats_native_opus_range_encoder *e, float old_e[42], const float target[42],
  int8_t q_out[42], unsigned start, unsigned end, unsigned channels,
  unsigned lm, int intra)
{
  unsigned i, ch;
  int8_t q[42] = {0};
  float prev[2] = {0.f, 0.f};
  float state[42], coef, beta;
  int rc;
  if (!e || !old_e || !target || start >= end || end > 21u ||
      channels < 1u || channels > 2u || lm > 3u)return CATS_OPUS_CELT_COARSE_BAD_ARG;
  coef = intra ? 0.f : cats_native_opus_celt_pred_coef[lm];
  beta = intra ? 4915.f / 32768.f : cats_native_opus_celt_beta_coef[lm];
  for (i = 0; i < 42; i++)state[i] = old_e[i];
  for (i = start; i < end; i++)for (ch = 0; ch < channels; ch++) {
      unsigned at = i + 21u * ch;
      float old = state[at], quant;
      int qi;
      if (!isfinite(old) || !isfinite(target[at]))return CATS_OPUS_CELT_COARSE_BAD_ARG;
      if (old < -9.f)old = -9.f;
      quant = target[at] - (coef * old + prev[ch]);
      if (quant > 60.f)quant = 60.f;
      if (quant < -60.f)quant = -60.f;
      qi = quant >= 0.f ? (int)(quant + 0.5f) : (int)(quant - 0.5f);
      q[at] = (int8_t)qi;
      state[at] = coef * old + prev[ch] + (float)qi;
      prev[ch] += (1.f-beta) * (float)qi;
    }
  rc = cats_opus_celt_coarse_encode_q(e, old_e, q, start, end, channels, lm, intra);
  if (!rc && q_out)for (i = 0; i < 42; i++)q_out[i] = q[i];
  return rc;
}

/* CELT fine-energy quantisation stores uncoded raw bits at the back of
 * the same range coder. Decoder uses (q+0.5)/2^fine - 0.5, so the encoder
 * quantises a target residual to its nearest available midpoint. This is
 * one standard CELT frame stage, not an Ogg/Opus encoder by itself. */
static inline int cats_opus_celt_fine_encode(
  cats_native_opus_range_encoder *e, float old_e[42], const float target[42],
  const int fine[21], unsigned start, unsigned end, unsigned channels)
{
  unsigned i, ch;
  if (!e || !old_e || !target || !fine || start >= end || end > 21u ||
      channels < 1 || channels > 2)return CATS_OPUS_CELT_COARSE_BAD_ARG;
  for (i = start; i < end; i++) {
    int fq = fine[i];
    unsigned range;
    if (fq < 0 || fq > 14)return CATS_OPUS_CELT_COARSE_BAD_ARG;
    if (fq == 0)continue;
    range = 1u << fq;
    for (ch = 0; ch < channels; ch++) {
      unsigned at = i + 21u * ch;
      double quant;
      int q;
      if (!isfinite(old_e[at]) || !isfinite(target[at]))return CATS_OPUS_CELT_COARSE_BAD_ARG;
      quant = floor(((double)target[at] - old_e[at] + 0.5) * (double)range);
      if (quant < 0.)quant = 0.;
      if (quant > (double)(range - 1u))quant = (double)(range - 1u);
      q = (int)quant;
      if (cats_native_opus_range_encode_bits(e, (uint32_t)q, (unsigned)fq))return -1;
      old_e[at] += ((float)q + 0.5f) / (float)range - 0.5f;
    }
  }
  return 0;
}

/* Exact inverse of the CELT 'finalise_energy' raw-bit decoder.
 * Caller supplies the remaining frame bit budget, as the complete CELT
 * frame's allocation algorithm must decide how many bits remain. */
static inline int cats_opus_celt_fine_final_encode(
  cats_native_opus_range_encoder *e, float old_e[42], const float target[42],
  const int fine[21], const int priority[21], unsigned start, unsigned end,
  unsigned channels, int bits_left)
{
  unsigned i, ch;
  int prio;
  if (!e || !old_e || !target || !fine || !priority || start >= end || end > 21u ||
      channels < 1 || channels > 2 || bits_left < 0)return CATS_OPUS_CELT_COARSE_BAD_ARG;
  for (prio = 0; prio < 2; prio++)for (i = start; i < end && bits_left >= (int)channels; i++) {
      int fq = fine[i];
      if (priority[i] != prio || fq >= CATS_NATIVE_OPUS_CELT_MAX_FINE_BITS)continue;
      if (fq < 0)return CATS_OPUS_CELT_COARSE_BAD_ARG;
      for (ch = 0; ch < channels; ch++) {
        unsigned at = i + 21u * ch, q;
        if (!isfinite(old_e[at]) || !isfinite(target[at]))return CATS_OPUS_CELT_COARSE_BAD_ARG;
        q = target[at] >= old_e[at];
        if (cats_native_opus_range_encode_bits(e, q, 1u))return -1;
        old_e[at] += (q ? 0.5f : -0.5f) / (float)(1u << (fq + 1u));
        bits_left--;
      }
    }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_COARSE_ENCODE_H_P1 */

#ifdef __cplusplus
}
#endif
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

/* ---- inlined from cats_native_opus_celt_coarse_encode.h ---- */
/* dependency provided above: cats_native_opus_celt_coarse_encode.h */

/* ---- end cats_native_opus_celt_coarse_encode.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P2
#define CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P2
/* Exact equivalent of CELT ec_enc_tell(), including carry-out bytes which
 * have not reached the output buffer yet. No reliance on private libopus. */
static inline unsigned cats_opus_celt_encoder_tell(const cats_native_opus_range_encoder *e)
{
  uint64_t norm, nbits;
  unsigned used;
  if (!e || !e->rng)return 0u;
  norm = (uint64_t)e->offs + (e->rem >= 0 ? 1u : 0u) + (uint64_t)e->ext;
  nbits = 33u+8u * norm + (uint64_t)e->end_offs * 8u+(unsigned)e->nend_bits;
  used = cats_native_opus_range_ilog(e->rng);
  return nbits >= used && (nbits - used) <= UINT32_MAX ? (unsigned)(nbits - used) : UINT32_MAX;
}

/* Normative 1/8-bit tell for rate decisions before encoder termination. */
static inline unsigned cats_opus_celt_encoder_tell_frac(const cats_native_opus_range_encoder *e)
{
  unsigned r, l, k;
  uint64_t nbits, norm;
  if (!e || !e->rng)return 0;
  norm = (uint64_t)e->offs + (e->rem >= 0 ? 1u : 0u) + (uint64_t)e->ext;
  nbits = 33u+8u * norm + (uint64_t)e->end_offs * 8u+(unsigned)e->nend_bits;
  l = cats_native_opus_range_ilog(e->rng);
  r = e->rng >> (l - 16);
  for (k = 0; k < 3; k++) {
    unsigned b;
    r = (r * r) >> 15;
    b = r >> 16;
    l = (l << 1) | b;
    r >>= b;
  }
  return ((nbits << 3) >= (uint64_t)l && ((nbits << 3) - l) <= UINT32_MAX) ?
         (unsigned)((nbits << 3) - l) : UINT32_MAX;
}
#endif /* CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P2 */

#ifdef __cplusplus
}
#endif
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* ---- inlined from cats_opus.h ---- */
/* recursive dependency already active: cats_opus.h */

/* ---- end cats_opus.h ---- */

/* ---- inlined from cats_native_opus_celt_pcm.h ---- */
/* dependency provided above: cats_native_opus_celt_pcm.h */

/* ---- end cats_native_opus_celt_pcm.h ---- */

/* ---- inlined from cats_native_opus_celt_frame_prefix_encode.h ---- */
/* dependency provided above: cats_native_opus_celt_frame_prefix_encode.h */

/* ---- end cats_native_opus_celt_frame_prefix_encode.h ---- */

/* ---- inlined from cats_native_opus_celt_pvq_encode.h ---- */
/* dependency provided above: cats_native_opus_celt_pvq_encode.h */

/* ---- end cats_native_opus_celt_pvq_encode.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P1
#define CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P1
static inline int cats_opus_celt_allocate_encode(cats_native_opus_range_encoder *e, unsigned start, unsigned end,
    const int offsets[21], const int caps[21], int alloc_trim, int total,
    unsigned channels, unsigned lm, cats_native_opus_celt_allocation *a)
{
  int bits1[21] = {0}, bits2[21] = {0}, thresh[21] = {0}, trim[21] = {0}, bits[21] = {0};
  int c = (int)channels, lmi = (int)lm, lo, hi, psum, mid, done, skip_rsv, intensity_rsv = 0, dual_rsv = 0;
  int skip_start = (int)start, alloc_floor, stereo, logm, balance = 0;
  int j, k, left, span, percoeff, rem, bandbits, excess, den, n, nclogn, offset, eb, extra_fine, extra_bits;
  unsigned coded;
  if (!e || !offsets || !caps || !a || start >= end || end > 21 || channels != 1 || lm != 0 ||
      alloc_trim < 0 || alloc_trim > 10) {
    if (e)e->error = 1;
    return -1;
  }
  memset(a->pulses, 0, sizeof(a->pulses));
  memset(a->fine, 0, sizeof(a->fine));
  memset(a->priority, 0, sizeof(a->priority));
  total = cats_native_opus_celt_max_i(0, total);
  stereo = (c > 1);
  alloc_floor = c << 3;
  logm = lmi << 3;
  skip_rsv = total >= 8 ? 8 : 0;
  total -= skip_rsv;
  if (c == 2) {
    intensity_rsv = cats_native_opus_celt_log2_frac_table[end - start];
    if (intensity_rsv > total)intensity_rsv = 0;
    else {
      total -= intensity_rsv;
      dual_rsv = total >= 8 ? 8 : 0;
      total -= dual_rsv;
    }
  }
  for (j = (int)start; j < (int)end; j++) {
    int w = (int)cats_native_opus_celt_ebands[j + 1] - cats_native_opus_celt_ebands[j];
    thresh[j] = cats_native_opus_celt_max_i(c << 3, (3*w<<(lmi + 3)) >> 4);
    trim[j] = c * w * (alloc_trim - 5 - lmi) * ((int)end - j - 1) * (1 << (lmi + 3)) / 64;
    if ((w << lmi) == 1)trim[j] -= c << 3;
  }
  lo = 1;
  hi = 10;
  while (lo <= hi) {
    mid = (lo + hi) >> 1;
    psum = 0;
    done = 0;
    for (j = (int)end - 1; j >= (int)start; j--) {
      n = (int)cats_native_opus_celt_ebands[j + 1] - cats_native_opus_celt_ebands[j];
      k = c * n * (int)cats_native_opus_celt_alloc_table[j][mid] * (1 << lmi) / 4;
      if (k > 0)k = cats_native_opus_celt_max_i(0, k + trim[j]);
      k += offsets[j];
      if (k >= thresh[j] || done) {
        done = 1;
        psum += cats_native_opus_celt_min_i(k, caps[j]);
      } else if (k >= alloc_floor)psum += alloc_floor;
    }
    if (psum > total)hi = mid - 1;
    else lo = mid + 1;
  }
  hi = lo;
  lo--;
  for (j = (int)start; j < (int)end; j++) {
    n = (int)cats_native_opus_celt_ebands[j + 1] - cats_native_opus_celt_ebands[j];
    bits1[j] = c * n * (int)cats_native_opus_celt_alloc_table[j][lo] * (1 << lmi) / 4;
    bits2[j] = hi >= 11 ? caps[j] : c * n * (int)cats_native_opus_celt_alloc_table[j][hi] * (1 << lmi) / 4;
    if (bits1[j] > 0)bits1[j] = cats_native_opus_celt_max_i(0, bits1[j] + trim[j]);
    if (bits2[j] > 0)bits2[j] = cats_native_opus_celt_max_i(0, bits2[j] + trim[j]);
    if (lo > 0)bits1[j] += offsets[j];
    bits2[j] += offsets[j];
    if (offsets[j] > 0)skip_start = j;
    bits2[j] = cats_native_opus_celt_max_i(0, bits2[j] - bits1[j]);
  }
  lo = 0;
  hi = 64;
  for (k = 0; k < 6; k++) {
    mid = (lo + hi) >> 1;
    psum = 0;
    done = 0;
    for (j = (int)end - 1; j >= (int)start; j--) {
      n = bits1[j] + (mid * bits2[j] / 64);
      if (n >= thresh[j] || done) {
        done = 1;
        psum += cats_native_opus_celt_min_i(n, caps[j]);
      } else if (n >= alloc_floor)psum += alloc_floor;
    }
    if (psum > total)hi = mid;
    else lo = mid;
  }
  psum = 0;
  done = 0;
  for (j = (int)end - 1; j >= (int)start; j--) {
    n = bits1[j] + (lo * bits2[j] / 64);
    if (n < thresh[j] && !done)n = n >= alloc_floor ? alloc_floor : 0;
    else done = 1;
    bits[j] = cats_native_opus_celt_min_i(n, caps[j]);
    psum += bits[j];
  }
  coded = end;
  for (;;) {
    j = (int)coded - 1;
    if (j <= skip_start) {
      total += skip_rsv;
      break;
    }
    left = total - psum;
    span = (int)cats_native_opus_celt_ebands[coded] - cats_native_opus_celt_ebands[start];
    if (span <= 0) {
      e->error = 1;
      return -1;
    }
    percoeff = left / span;
    left -= span * percoeff;
    rem = cats_native_opus_celt_max_i(0, left - ((int)cats_native_opus_celt_ebands[j] - cats_native_opus_celt_ebands[start]));
    n = (int)cats_native_opus_celt_ebands[coded] - cats_native_opus_celt_ebands[j];
    bandbits = bits[j] + percoeff * n + rem;
    if (bandbits >= cats_native_opus_celt_max_i(thresh[j], alloc_floor + 8)) {
      {
        if (cats_native_opus_range_encode_bit_logp(e, 1u, 1u))return -1;
        break;
      }
      psum += 8;
      bandbits -= 8;
    }
    psum -= bits[j] + intensity_rsv;
    if (intensity_rsv > 0)intensity_rsv = cats_native_opus_celt_log2_frac_table[j - (int)start];
    psum += intensity_rsv;
    if (bandbits >= alloc_floor) {
      psum += alloc_floor;
      bits[j] = alloc_floor;
    } else bits[j] = 0;
    coded--;
  }
  a->intensity = intensity_rsv ? start /* mono-only; no intensity symbol */ : 0;
  if (a->intensity <= start) {
    total += dual_rsv;
    dual_rsv = 0;
  }
  a->dual_stereo = 0 /* mono-only */;
  left = total - psum;
  span = (int)cats_native_opus_celt_ebands[coded] - cats_native_opus_celt_ebands[start];
  if (span <= 0) {
    e->error = 1;
    return -1;
  }
  percoeff = left / span;
  left -= span * percoeff;
  for (j = (int)start; j < (int)coded; j++)
    bits[j] += percoeff * ((int)cats_native_opus_celt_ebands[j + 1] - cats_native_opus_celt_ebands[j]);
  for (j = (int)start; j < (int)coded; j++) {
    int w = (int)cats_native_opus_celt_ebands[j + 1] - cats_native_opus_celt_ebands[j];
    int t = cats_native_opus_celt_min_i(left, w);
    bits[j] += t;
    left -= t;
  }
  for (j = (int)start; j < (int)coded; j++) {
    int w = (int)cats_native_opus_celt_ebands[j + 1] - cats_native_opus_celt_ebands[j];
    n = w << lmi;
    k = bits[j] + balance;
    if (n > 1) {
      excess = cats_native_opus_celt_max_i(0, k - caps[j]);
      bits[j] = k - excess;
      den = c * n + (c == 2 && n > 2 && !a->dual_stereo && (unsigned)j < a->intensity);
      nclogn = den * (cats_native_opus_celt_log2_frac((unsigned)w, 3) + logm);
      offset = (nclogn >> 1) - den * 21;
      if (n == 2)offset += (den << 3)>>2;
      if (bits[j] + offset < den * 16)offset += nclogn >> 2;
      else if (bits[j] + offset < den * 24)offset += nclogn >> 3;
      eb = cats_native_opus_celt_max_i(0, bits[j] + offset + (den << 2));
      eb = (eb / den) >> 3;
      if (c * eb > (bits[j] >> 3))eb = bits[j] >> stereo >> 3;
      eb = cats_native_opus_celt_min_i(eb, 8);
      a->fine[j] = eb;
      a->priority[j] = eb * (den << 3) >= bits[j] + offset;
      bits[j] -= c * eb * 8;
    } else {
      excess = cats_native_opus_celt_max_i(0, k - (c << 3));
      bits[j] = k - excess;
      a->fine[j] = 0;
      a->priority[j] = 1;
    }
    if (excess > 0) {
      extra_fine = cats_native_opus_celt_min_i(excess >> (stereo + 3), 8 - a->fine[j]);
      a->fine[j] += extra_fine;
      extra_bits = extra_fine * c * 8;
      a->priority[j] = extra_bits >= excess - balance;
      excess -= extra_bits;
    }
    balance = excess;
  }
  for (j = (int)coded; j < (int)end; j++) {
    a->fine[j] = bits[j] >> stereo >> 3;
    bits[j] = 0;
    a->priority[j] = (a->fine[j] < 1);
  }
  a->coded_bands = coded;
  a->balance = balance;
  memcpy(a->pulses, bits, sizeof(bits));
  return e->error ? -1 : 0;
}

/* Encode one independently decodable CELT-only 2.5-ms mono packet.
 * The samples parameter is a 240-sample analysis window; output is a
 * single standard 120-sample Opus time-domain frame. Selected CELT
 * bandwidths: NB (config 16), WB (20), SWB (24), FB (28). Mono only. No backends are loaded.
 * 'old_energy' is the CELT previous-band energy predictor (42 entries);
 * initialise to all-zero, retain across frames. Successful calls commit it.
 * All output and state are transactionally updated.
 */
static inline int cats_opus_celt_encode_mono_2p5ms_profile(
  const float *pcm, size_t samples, unsigned payload_bytes,
  unsigned end_band, float old_energy[42], uint8_t *packet, size_t capacity, size_t *written)
{
  uint8_t local[1276];
  cats_native_opus_range_encoder e;
  cats_native_opus_celt_allocation a;
  float spectrum[960], energies[21], target[42], stage[42];
  int8_t coarse_q[42] = {0};
  int caps[21] = {0};
  unsigned i, lo, hi, n, total_bits, used;
  int left, balance;
  static const uint8_t spread_icdf[4] = {25, 23, 2, 0};
  static const uint8_t trim_icdf[11] = {126, 124, 119, 109, 87, 41, 19, 9, 4, 2, 0};
  if (written) * written = 0;
  if (!pcm || !old_energy || !packet || !written || samples != 240u || (end_band != 13u && end_band != 17u && end_band != 19u && end_band != 21u) ||
      payload_bytes < 32u || payload_bytes > 160u || capacity < (size_t)payload_bytes + 1u)
    return -1;
  for (i = 0; i < 42; i++) if (!isfinite(old_energy[i]))return -1;
  /* The zero-input special case is a standard CELT entropy-coded silence
   * frame; it needs neither PVQ nor log-energy payload. */
  {
    unsigned nonzero = 0u;
    for (i = 0; i < 240u; i++) {
      if (!isfinite(pcm[i]))return -1;
      if (pcm[i] != 0.f)nonzero = 1u;
    }
    if (!nonzero) {
      memset(local, 0, sizeof(local));
      local[0] = (uint8_t)((end_band == 13u ? 16u : end_band == 17u ? 20u : end_band == 19u ? 24u : 28u) << 3u);
      if (cats_native_opus_range_encoder_init(&e, local + 1, payload_bytes) ||
          cats_native_opus_range_encode_bit_logp(&e, 1u, 15u) ||
          cats_native_opus_range_encoder_finish(&e))return -2;
      memcpy(packet, local, (size_t)payload_bytes + 1u);
      for (i = 0; i < 42; i++)old_energy[i] = -28.f;
      *written = (size_t)payload_bytes + 1u;
      return 0;
    }
  }
  if (cats_opus_celt_analyze_48k(pcm, 240u, 120u, spectrum, 960u, energies))return -1;
  for (i = 0; i < 42; i++)target[i] = stage[i] = old_energy[i];
  /* Empirical correction for the bundled scalar floating reference MDCT
   * versus CELT's fixed-band normalisation. Profile-dependent calibration; experimental wider-band quality. */
  for (i = 0; i < end_band; i++)target[i] = 0.5f * log2f(energies[i] + 1e-12f) - cats_native_opus_celt_e_means[i] + 13.25f;
  memset(local, 0, sizeof(local));
  local[0] = (uint8_t)((end_band == 13u ? 16u : end_band == 17u ? 20u : end_band == 19u ? 24u : 28u) << 3u); /* RFC 6716 mono config 16/20/24/28, code 0 */
  if (cats_native_opus_range_encoder_init(&e, local + 1, payload_bytes))return -1;
  total_bits = payload_bytes * 8u;
  /* CELT non-silence, no comb postfilter, non-transient, intra energies. */
  if (cats_native_opus_range_encode_bit_logp(&e, 0u, 15u) ||
      cats_native_opus_range_encode_bit_logp(&e, 0u, 1u) ||
      cats_native_opus_range_encode_bit_logp(&e, 1u, 3u))return -2;
  if (cats_opus_celt_coarse_encode_target(&e, stage, target, coarse_q, 0u, end_band, 1u, 0u, 1))return -2;
  /* All-zero TF, no spreading, zero dynamic-alloc offsets, trim=5. */
  for (i = 0; i < end_band; i++) {
    unsigned lp = i == 0 ? 4u : 5u;
    /* LM=0 has no TF-select flag. */
    if (cats_opus_celt_encoder_tell(&e) + lp <= total_bits)
      if (cats_native_opus_range_encode_bit_logp(&e, 0u, lp))return -2;
  }
  if (cats_opus_celt_encoder_tell(&e) +4u <= total_bits)
    if (cats_native_opus_range_encode_icdf(&e, 0u, spread_icdf, 4u, 5u))return -2;
  memset(&a, 0, sizeof(a));
  if (cats_native_opus_celt_caps(0u, 1u, caps))return -2;
  {
    int dynalloc_logp = 6;
    int total = (int)total_bits * 8;
    int old_tell = (int)cats_opus_celt_encoder_tell_frac(&e);
    for (i = 0; i < end_band; i++) {
      int lp = dynalloc_logp;
      if (old_tell + (lp << 3) < total && a.offsets[i] < caps[i]) {
        if (cats_native_opus_range_encode_bit_logp(&e, 0u, (unsigned)lp))return -2;
        old_tell = (int)cats_opus_celt_encoder_tell_frac(&e);
      }
    }
    a.alloc_trim = 5;
    if (old_tell + 48 <= total) {
      if (cats_native_opus_range_encode_icdf(&e, 5u, trim_icdf, 11u, 7u))return -2;
    }
    left = total - (int)cats_opus_celt_encoder_tell_frac(&e) -1;
    if (left < 0)left = 0;
    if (cats_opus_celt_allocate_encode(&e, 0u, end_band, a.offsets, caps, 5, left, 1u, 0u, &a))return -2;
  }
  /* Midpoint fine energy, coded raw at the end of the same range stream. */
  if (cats_opus_celt_fine_encode(&e, stage, target, a.fine, 0u, end_band, 1u))return -2;
  balance = a.balance;
  for (i = 0; i < end_band; i++) {
    unsigned tell = cats_opus_celt_encoder_tell_frac(&e);
    int remaining = (int)total_bits * 8 - (int)tell - 1;
    int b;
    if (i > 0)balance -= (int)tell;
    b = i < a.coded_bands ?
        cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(16383,
                                    cats_native_opus_celt_min_i(remaining + 1, a.pulses[i] + balance /
                                      cats_native_opus_celt_min_i(3, (int)a.coded_bands - (int)i)))) : 0;
    lo = cats_native_opus_celt_ebands[i];
    hi = cats_native_opus_celt_ebands[i + 1];
    n = hi - lo;
    if (n == 1u) {
      if (remaining >= 8) {
        if (cats_native_opus_range_encode_bits(&e, spectrum[lo] < 0.f ? 1u : 0u, 1u))return -2;
        remaining -= 8;
      }
    } else {
      int q = cats_native_opus_celt_rate_to_index(n, b);
      int rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
      remaining -= rate;
      while (q > 0 && remaining < 0) {
        remaining += rate;
        --q;
        rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
        remaining -= rate;
      }
      if (q) {
        int16_t pulses[120] = {0};
        unsigned count = cats_native_opus_celt_get_pulses(q);
        if (cats_opus_pvq_quantize_rd(spectrum + lo, n, count, pulses) ||
            cats_opus_pvq_encode(&e, pulses, n, count))return -2;
      }
    }
    balance += a.pulses[i] + (int)tell;
  }
  left = (int)total_bits - (int)cats_opus_celt_encoder_tell(&e);
  if (left < 0)left = 0;
  if (cats_opus_celt_fine_final_encode(&e, stage, target, a.fine, a.priority,
                                       0u, end_band, 1u, left))return -2;
  used = cats_opus_celt_encoder_tell(&e);
  if (e.error || used > total_bits || cats_native_opus_range_encoder_finish(&e))return -2;
  memcpy(packet, local, (size_t)payload_bytes + 1u);
  memcpy(old_energy, stage, sizeof(stage));
  *written = (size_t)payload_bytes + 1u;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P1 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_NB2P5_GROUP_ENCODE_H_P1
#define CATS_NATIVE_OPUS_CELT_NB2P5_GROUP_ENCODE_H_P1
/* `previous_pcm` is the previous 120 input samples, zero-initialised for the
 * first call; `energy` is the CELT band predictor. Both are committed only
 * on success. `pcm` contains `frames * 120` consecutive 48kHz mono samples.
 * Returns 0 on success; -1 invalid input and -2 insufficient capacity or
 * encode failure. The packet is RFC 6716 code-3, equal-frame-size CBR.
 * It contains exactly `frames` distinct 2.5-ms subframes.
 * `end_band`: 13=NB, 17=WB, 19=SWB, 21=FB. */
static inline int cats_opus_celt_encode_mono_profile2p5_group(
  const float *pcm, size_t samples, unsigned frames, unsigned payload_bytes,
  unsigned end_band, float energy[42], float previous_pcm[120],
  uint8_t *packet, size_t capacity, size_t *written)
{
  float energy_copy[42], prev_copy[120], win[240];
  uint8_t coded[1275], frame[161];
  size_t length, i, k, got;
  if (written) * written = 0;
  if (!written || !pcm || !energy || !previous_pcm || !packet ||
      (frames != 1u && frames != 2u && frames != 4u && frames != 8u) ||
      samples != (size_t)frames * 120u || payload_bytes < 32u || payload_bytes > 160u ||
      (end_band != 13u && end_band != 17u && end_band != 19u && end_band != 21u))
    return -1;
  length = 2u+(size_t)frames * payload_bytes;
  if (length > 1275u || capacity < length)return -2;
  for (i = 0; i < 42; i++)if (!isfinite(energy[i]))return -1;
  for (i = 0; i < 120; i++)if (!isfinite(previous_pcm[i]))return -1;
  for (i = 0; i < samples; i++)if (!isfinite(pcm[i]))return -1;
  memcpy(energy_copy, energy, sizeof(energy_copy));
  memcpy(prev_copy, previous_pcm, sizeof(prev_copy));
  coded[0] = (uint8_t)(((end_band == 13u ? 16u : end_band == 17u ? 20u :
                         end_band == 19u ? 24u : 28u) << 3u) | 3u); /* mono, 2.5ms, code-3 */
  coded[1] = (uint8_t)frames; /* CBR, no padding */
  for (i = 0; i < frames; i++) {
    for (k = 0; k < 120u; k++) {
      win[k] = prev_copy[k];
      win[k + 120u] = pcm[i * 120u+k];
    }
    if (cats_opus_celt_encode_mono_2p5ms_profile(win, 240u, payload_bytes,
        end_band, energy_copy, frame, sizeof(frame), &got) || got != payload_bytes + 1u ||
        frame[0] != (uint8_t)(coded[0] & 0xf8u))
      return -2;
    memcpy(coded + 2u+i * payload_bytes, frame + 1u, payload_bytes);
    memcpy(prev_copy, win + 120u, sizeof(prev_copy));
  }
  /* Confirm the new packet is accepted by the native RFC 6716 splitter. */
  {
    cats_native_opus_frame_views view;
    if (cats_native_opus_split_packet(coded, length, &view) || view.count != frames ||
        view.samples_per_frame != 120u)return -2;
  }
  memcpy(packet, coded, length);
  memcpy(energy, energy_copy, sizeof(energy_copy));
  memcpy(previous_pcm, prev_copy, sizeof(prev_copy));
  *written = length;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_NB2P5_GROUP_ENCODE_H_P1 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_UNIFIED_H_P14
#define CATS_OPUS_UNIFIED_H_P14
#define CATS_OPUS_NATIVE_INVALID (-1)
#endif /* CATS_OPUS_UNIFIED_H_P14 */

#ifndef CATS_OPUS_UNIFIED_H_P16
#define CATS_OPUS_UNIFIED_H_P16

/* v743: memory-bounded, SDK-free streaming Ogg Opus PCM encoder.
 * The packet generation is the SAME restricted 20-ms CELT profile as
 * cats_opus_encode_{f32,s16}; this function removes the 60-second in-memory
 * limitation and the need to allocate every compressed packet in advance.
 * Callbacks receive a complete validated Ogg page while it is on the stack.
 * One page per packet; sink failure leaves a partial output (not atomic).
 * Input samples must remain accessible for this call. 48 kHz, interleaved
 * WAVE order for 5.0/5.1/7.1, 1 through 8 channels. NOT a SILK/Hybrid codec.
 */
typedef int (*cats_opus_page_sink)(void *user, const uint8_t *page, size_t bytes);

#define CATS_OPUS_PAGE_SINK_READY_V887 1
#define CATS_OPUS_STREAM_SINK (-4)
#endif /* CATS_OPUS_UNIFIED_H_P16 */

#ifndef CATS_OPUS_UNIFIED_H_P18
#define CATS_OPUS_UNIFIED_H_P18

/* v745: true bounded-memory, push/push/finish native Opus PCM streaming.
 * Unlike encode_*_stream_rate, this never requires the whole source buffer.
 * Arbitrary input chunk boundaries are supported, including 44.1 kHz and
 * noninteger 48k/rate conversion. Carries one source sample, at most one
 * 960-frame PCM block and one compressed 20-ms packet. The output is byte
 * identical to cats_opus_encode_*_stream_rate for the same input.
 *
 * The fixed-band CELT profile remains deliberately restricted. The callback
 * emits complete Ogg pages; partial output is not reversible on sink error.
 * Call open, zero or more push calls, finish, close. No external SDK. */
typedef struct cats_opus_pcm_stream {
  cats_opus_page_sink sink;
  void *user;
  float energy[8][42], previous[8][120];
  float last[8], block[960u * 8u];
  uint8_t packet[8u * 770u+7u];
  uint8_t page[6300u];
  uint32_t serial, seq;
  uint64_t input_frames, output_frames;
  size_t packet_bytes, packets;
  unsigned rate, channels, filled, format, have_last, opened, finished, broken;
  /* v840: configurable CELT 2.5-ms frame size and coded bandwidth. */
  unsigned payload_bytes, end_band;
  /* v841: optional content-adaptive CELT packet budgets (standard Opus). */
  unsigned adaptive_vbr, vbr_min_bytes, vbr_max_bytes;
  /* v843: signed bit reservoir for 20ms target bitrate (optional). */
  unsigned vbr_target_bps, vbr_fraction;
  int64_t vbr_balance_bits;
  /* v960: optional max CELT bytes/per-2.5-ms-frame change per packet. */
  unsigned vbr_slew_bytes;
  /* v961: actual compressed Opus audio payload bits (excludes Ogg pages). */
  uint64_t coded_audio_bits_v961;
  unsigned pending_target_bps_v961;
  /* v845: optional per-channel CELT bit budget for genuine Opus multistream. */
  unsigned channel_allocation, channel_min_bytes, channel_max_bytes;
  /* v855 optional SDK-free 48kHz DC-blocking audio preprocessing. */
  unsigned highpass_enabled, highpass_stages;
  float highpass_alpha;
  float highpass_prev_input[8], highpass_prev_output[8];
  float highpass_prev_input2[8], highpass_prev_output2[8];
  /* v962: third independent 48kHz DC-blocker stage. */
  float highpass_prev_input3[8], highpass_prev_output3[8];
} cats_opus_pcm_stream;

#define CATS_OPUS_PCM_STREAM_DECLARED_V828 1

static inline int cats_opus_pcm_stream_open(cats_opus_pcm_stream *s,
    unsigned rate, unsigned channels, int s16, uint32_t serial,
    cats_opus_page_sink sink, void *user)
{
  static const uint8_t mapping3[3] = {0, 2, 1};
  static const uint8_t mapping4[4] = {0, 1, 2, 3};
  static const uint8_t mapping5[5] = {0, 2, 1, 3, 4};
  static const uint8_t mapping6[6] = {0, 2, 1, 4, 5, 3};
  static const uint8_t mapping7[7] = {0, 2, 1, 5, 6, 4, 3};
  static const uint8_t mapping8[8] = {0, 2, 1, 6, 7, 4, 5, 3};
  static const uint8_t tags[20] = {
    'O', 'p', 'u', 's', 'T', 'a', 'g', 's', 4, 0, 0, 0, 'c', 'a', 't', 's', 0, 0, 0, 0
  };
  uint8_t head[29] = {'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1u};
  const uint8_t *mapping;
  unsigned ch;
  size_t n;
  if (!s || !sink || rate < 8000u || rate > 48000u ||
      (channels < 1u || channels > 8u) ||
      (s16 != 0 && s16 != 1))return CATS_OPUS_NATIVE_INVALID;
  memset(s, 0, sizeof(*s));
  s->rate = rate;
  s->channels = channels;
  s->format = (unsigned)s16;
  s->serial = serial;
  s->sink = sink;
  s->user = user;
  s->payload_bytes = 96u;
  s->end_band = 21u;
  s->packet_bytes = (size_t)channels * 770u+(channels > 1u ? channels - 1u : 0u);
  if (cats_opus__ogg_page_size(s->packet_bytes) > sizeof(s->page))return CATS_OPUS_NATIVE_INVALID;
  head[9] = (uint8_t)channels;
  head[10] = 120u;
  cats_opus__ogg_wr32(head + 12, rate);
  if (channels > 1u) {
    mapping = channels == 3u ? mapping3 : channels == 4u ? mapping4 :
              channels == 5u ? mapping5 : channels == 6u ? mapping6 :
              channels == 7u ? mapping7 : mapping8;
    head[18] = 1u;
    head[19] = (uint8_t)channels;
    head[20] = 0u;
    if (channels == 2u) {
      head[21] = 0u;
      head[22] = 1u;
    } else for (ch = 0; ch < channels; ch++)head[21u+ch] = mapping[ch];
  }
  n = channels == 1u ? 19u : 21u+channels;
  cats_opus__ogg_page(s->page, serial, s->seq++, 2u, 0u, head, n);
  if (sink(user, s->page, cats_opus__ogg_page_size(n))) {
    s->broken = 1u;
    return CATS_OPUS_STREAM_SINK;
  }
  cats_opus__ogg_page(s->page, serial, s->seq++, 0u, 0u, tags, sizeof(tags));
  if (sink(user, s->page, cats_opus__ogg_page_size(sizeof(tags)))) {
    s->broken = 1u;
    return CATS_OPUS_STREAM_SINK;
  }
  s->opened = 1u;
  return 0;
}
#endif /* CATS_OPUS_UNIFIED_H_P18 */

#ifndef CATS_OPUS_UNIFIED_H_P24
#define CATS_OPUS_UNIFIED_H_P24

/* Encode exactly 960 resampled PCM samples, committing predictor state.
 * A one-packet delay leaves the last page available for an EOS granule. */
static inline int cats_opus_pcm_stream__packet(cats_opus_pcm_stream *s)
{
  uint8_t mono[770];
  float samples[960];
  size_t at = 0u, got, j;
  unsigned ch;

  if (s->packets) {
    cats_opus__ogg_page(s->page, s->serial, s->seq++, 0u,
                        (uint64_t)s->packets * 960u, s->packet, s->packet_bytes);
    if (s->sink(s->user, s->page, cats_opus__ogg_page_size(s->packet_bytes))) {
      s->broken = 1u;
      return CATS_OPUS_STREAM_SINK;
    }
  }
  if (s->adaptive_vbr) {
    double mean = 0.0;
    size_t t, n = (size_t)960u * s->channels;
    unsigned extra, range = s->vbr_max_bytes - s->vbr_min_bytes;
    for (t = 0u; t < n; t++)mean += fabs((double)s->block[t]);
    mean /= n;
    if (s->adaptive_vbr == 3u || s->adaptive_vbr == 5u) {
      /* One 20ms packet budget plus a bounded, signed feedback reservoir. */
      int64_t overhead = (int64_t)(2u * s->channels + s->channels - 1u);
      int64_t target_bits = (int64_t)s->vbr_target_bps / 50;
      unsigned fraction = s->vbr_fraction + (s->vbr_target_bps % 50u);
      if (fraction >= 50u)target_bits++;
      int64_t budget_bits = target_bits + s->vbr_balance_bits / 8;
      int64_t budget_bytes, per_frame;
      double activity = 0.0;
      for (t = (size_t)s->channels; t < n; t++)
        activity += fabs((double)s->block[t] - s->block[t - s->channels]);
      activity /= (double)(n - s->channels);
      /* Content hint is deliberately small; the reservoir ensures the
       * long-term average does not drift with noisy speech. */
      budget_bytes = budget_bits / 8;
      per_frame = (budget_bytes - overhead) / (int64_t)(8u * s->channels);
      if (s->adaptive_vbr == 5u) {
        /* v958: short-window spectral/transient cue with ABR reservoir.
         * An activity bias of at most +/-4 bytes per CELT frame is applied
         * before clamping, so the following reservoir compensates long-term. */
        double window_energy[4] = {0, 0, 0, 0};
        double window_delta[4] = {0, 0, 0, 0};
        double lo, hi, score;
        unsigned w;
        size_t j;
        for (w = 0; w < 4u; w++) {
          for (j = 0; j < 240u; j++) {
            size_t c, base = ((size_t)w * 240u+j) * s->channels;
            for (c = 0; c < s->channels; c++) {
              double v = fabs((double)s->block[base + c]);
              window_energy[w] += v;
              if (j)window_delta[w] += fabs((double)s->block[base + c] -
                                              (double)s->block[base + c - s->channels]);
            }
          }
          window_energy[w] /= 240.0 * s->channels;
          window_delta[w] /= 239.0 * s->channels;
        }
        lo = hi = window_energy[0];
        for (w = 1u; w < 4u; w++) {
          if (window_energy[w] < lo)lo = window_energy[w];
          if (window_energy[w] > hi)hi = window_energy[w];
        }
        score = 2.0 * (hi - lo);
        for (w = 0u; w < 4u; w++)score += 0.35 * window_delta[w];
        if (score > 0.50)per_frame += 4;
        else if (score > 0.25)per_frame += 2;
        else if (score < 0.02)per_frame -= 3;
        else if (score < 0.05)per_frame -= 1;
      } else {
        if (activity > 0.25)per_frame += 2;
        else if (activity < 0.03)per_frame -= 2;
      }
      if (per_frame < (int64_t)s->vbr_min_bytes)per_frame = s->vbr_min_bytes;
      if (per_frame > (int64_t)s->vbr_max_bytes)per_frame = s->vbr_max_bytes;
      extra = (unsigned)per_frame - s->vbr_min_bytes;
    } else if (s->adaptive_vbr == 4u) {
      /* v957: native 20-ms CELT packet budget from short-term spectral
       * activity. Split samples into four consecutive 5-ms windows, compute
       * per-window mean absolute amplitude and high-frequency differences.
       * This changes the real CELT frame payload sizes; no SDK/padding. */
      double average[4] = {0.0, 0.0, 0.0, 0.0};
      double delta[4] = {0.0, 0.0, 0.0, 0.0};
      double peak = 0.0, minavg, maxavg, score;
      size_t win, idx;
      unsigned c;
      for (win = 0; win < 4u; win++) {
        for (idx = 0; idx < 240u; idx++)for (c = 0; c < s->channels; c++) {
            size_t pos = (win * 240u+idx) * s->channels + c;
            double a = fabs((double)s->block[pos]);
            average[win] += a;
            if (a > peak)peak = a;
            if (idx)delta[win] += fabs((double)s->block[pos] -
                                         (double)s->block[pos - s->channels]);
          }
        average[win] /= (240.0 * s->channels);
        delta[win] /= (239.0 * s->channels);
      }
      minavg = maxavg = average[0];
      for (win = 1; win < 4u; win++) {
        if (average[win] < minavg)minavg = average[win];
        if (average[win] > maxavg)maxavg = average[win];
      }
      score = (maxavg - minavg) * 2.0 + peak * 0.2;
      for (win = 0; win < 4u; win++)score += delta[win] * 0.5;
      if (score < 0.0)score = 0.0;
      if (score > 1.0)score = 1.0;
      extra = (unsigned)(score * range + 0.5);
    } else if (s->adaptive_vbr == 2u) {
      /* v842: a simple signal-complexity cue, measured on real resampled PCM.
       * Unlike loudness-only VBR, rapid signal changes receive more CELT bytes.
       * All work is per 20-ms packet and independent of input chunk boundaries. */
      double variation = 0.0, activity;
      for (t = (size_t)s->channels; t < n; t++)
        variation += fabs((double)s->block[t] - (double)s->block[t - s->channels]);
      variation /= (n - (size_t)s->channels);
      activity = mean * 1.2 + variation * 3.0;
      if (activity > 1.0)activity = 1.0;
      extra = (unsigned)(activity * range + 0.5);
    } else {
      if (mean > 0.5)mean = 0.5; /* avoid undefined float -> unsigned conversions */
      extra = (unsigned)(mean * 2.0 * range + 0.5);
    }
    if (extra > range)extra = range;
    /* Apply a bounded per-packet payload change after the ABR decision.
     * This changes actual CELT coding, not packet padding. The signed
     * bit reservoir continues to compensate a temporary rate mismatch. */
    if (s->vbr_slew_bytes && s->packets) {
      unsigned wanted = s->vbr_min_bytes + extra, prior = s->payload_bytes;
      unsigned step = s->vbr_slew_bytes;
      if (wanted > prior && wanted - prior > step)wanted = prior + step;
      if (prior > wanted && prior - wanted > step)wanted = prior - step;
      if (wanted < s->vbr_min_bytes)wanted = s->vbr_min_bytes;
      if (wanted > s->vbr_max_bytes)wanted = s->vbr_max_bytes;
      extra = wanted - s->vbr_min_bytes;
    }
    s->payload_bytes = s->vbr_min_bytes + extra;
    s->packet_bytes = (size_t)s->channels * (2u+8u * s->payload_bytes) +
                      (s->channels > 1u ? s->channels - 1u : 0u);

  }
  {
    unsigned bytes_for_ch[8] = {0u};
    for (ch = 0; ch < s->channels; ch++)bytes_for_ch[ch] = s->payload_bytes;
    if (s->channel_allocation) {
      /* Bounded activity-based water filling: keep the total coded payload
       * unchanged while distributing some of it to the more active streams. */
      double levels[8] = {0.0}, average = 0.0;
      int64_t remaining = 0;
      unsigned rounds = 0u;
      for (ch = 0; ch < s->channels; ch++) {
        for (j = 0u; j < 960u; j++)levels[ch] += fabs((double)s->block[j * s->channels + ch]);
        levels[ch] /= 960.0;
        average += levels[ch];
      }
      average /= s->channels;
      if (average > 1e-12) {
        for (ch = 0; ch < s->channels; ch++) {
          int64_t proposed = (int64_t)s->payload_bytes +
                             (int64_t)((levels[ch] / average - 1.0) * 12.0);
          if (proposed < (int64_t)s->channel_min_bytes)proposed = s->channel_min_bytes;
          if (proposed > (int64_t)s->channel_max_bytes)proposed = s->channel_max_bytes;
          bytes_for_ch[ch] = (unsigned)proposed;
          remaining += (int64_t)s->payload_bytes - (int64_t)proposed;
        }
        /* Each iteration can always make progress because the common base
         * lies within the configured min/max interval for every channel. */
        while (remaining && rounds++ < 1024u) {
          unsigned best = s->channels;
          double selected = remaining > 0 ? -1.0 : 1e30;
          for (ch = 0; ch < s->channels; ch++) {
            if (remaining > 0 && bytes_for_ch[ch] >= s->channel_max_bytes)continue;
            if (remaining < 0 && bytes_for_ch[ch] <= s->channel_min_bytes)continue;
            if ((remaining > 0 && levels[ch] > selected) ||
                (remaining < 0 && levels[ch] < selected)) {
              best = ch;
              selected = levels[ch];
            }
          }
          if (best == s->channels)break;
          if (remaining > 0) {
            bytes_for_ch[best]++;
            remaining--;
          } else {
            bytes_for_ch[best]--;
            remaining++;
          }
        }
        if (remaining) {
          s->broken = 1u;
          return CATS_OPUS_NATIVE_INVALID;
        }
      }
    }
    for (ch = 0; ch < s->channels; ch++) {
      size_t expect = 2u+8u * bytes_for_ch[ch];
      for (j = 0; j < 960u; j++)samples[j] = s->block[j * s->channels + ch];
      if (cats_opus_celt_encode_mono_profile2p5_group(samples, 960u, 8u,
          bytes_for_ch[ch], s->end_band, s->energy[ch], s->previous[ch],
          mono, sizeof(mono), &got) || got != expect) {
        s->broken = 1u;
        return CATS_OPUS_NATIVE_INVALID;
      }
      if (ch + 1u < s->channels) {
        s->packet[at++] = mono[0];
        s->packet[at++] = mono[1];
        s->packet[at++] = (uint8_t)bytes_for_ch[ch];
        memcpy(s->packet + at, mono + 2u, got - 2u);
        at += got - 2u;
      } else {
        memcpy(s->packet + at, mono, got);
        at += got;
      }
    }
    if (at != s->packet_bytes) {
      s->broken = 1u;
      return CATS_OPUS_NATIVE_INVALID;
    }
  }
  if (s->adaptive_vbr == 3u || s->adaptive_vbr == 5u) {
    int64_t target_bits = (int64_t)(s->vbr_target_bps / 50u);
    unsigned fraction = s->vbr_fraction + (s->vbr_target_bps % 50u);
    if (fraction >= 50u) {
      target_bits++;
      fraction -= 50u;
    }
    s->vbr_fraction = fraction;
    int64_t delta = target_bits -
                    (int64_t)s->packet_bytes * 8;
    int64_t limit = (int64_t)(8u * s->channels *
                              (s->vbr_max_bytes - s->vbr_min_bytes) +1u) * 8 * 32;
    s->vbr_balance_bits += delta;
    if (s->vbr_balance_bits > limit)s->vbr_balance_bits = limit;
    if (s->vbr_balance_bits < -limit)s->vbr_balance_bits = -limit;
  }
  /* v961: report the bits actually produced, not just the rate target. */
  if (s->coded_audio_bits_v961 > UINT64_MAX - (uint64_t)s->packet_bytes * 8u) {
    s->broken = 1u;
    return CATS_OPUS_NATIVE_INVALID;
  }
  s->coded_audio_bits_v961 += (uint64_t)s->packet_bytes * 8u;
  /* A re-target requested during this packet's partial PCM input takes
   * effect only from the following packet, not retroactively. */
  if (s->pending_target_bps_v961) {
    s->vbr_target_bps = s->pending_target_bps_v961;
    s->pending_target_bps_v961 = 0u;
    s->vbr_balance_bits = 0;
    s->vbr_fraction = 0u;
  }
  s->packets++;
  s->filled = 0u;
  return 0;
}
#endif /* CATS_OPUS_UNIFIED_H_P24 */

#ifndef CATS_OPUS_UNIFIED_H_P26
#define CATS_OPUS_UNIFIED_H_P26

static inline int cats_opus_pcm_stream__sample(cats_opus_pcm_stream *s,
    const float *sample)
{
  unsigned ch;
  int rc;
  for (ch = 0; ch < s->channels; ch++) {
    float x = sample[ch];
    if (s->highpass_enabled) {
      float y = x - s->highpass_prev_input[ch] +
                s->highpass_alpha * s->highpass_prev_output[ch];
      s->highpass_prev_input[ch] = x;
      s->highpass_prev_output[ch] = y;
      x = y;
      if (s->highpass_stages >= 2u) {
        float z = x - s->highpass_prev_input2[ch] +
                  s->highpass_alpha * s->highpass_prev_output2[ch];
        s->highpass_prev_input2[ch] = x;
        s->highpass_prev_output2[ch] = z;
        x = z;
      }
      if (s->highpass_stages >= 3u) {
        float z = x - s->highpass_prev_input3[ch] +
                  s->highpass_alpha * s->highpass_prev_output3[ch];
        s->highpass_prev_input3[ch] = x;
        s->highpass_prev_output3[ch] = z;
        x = z;
      }
    }
    s->block[(size_t)s->filled * s->channels + ch] = x;
  }
  s->filled++;
  s->output_frames++;
  if (s->filled != 960u)return 0;
  rc = cats_opus_pcm_stream__packet(s);
  return rc;
}

static inline int cats_opus_pcm_stream__push(cats_opus_pcm_stream *s,
    const void *pcm, size_t frames, int s16)
{
  size_t i;
  unsigned ch;
  float current[8];
  int rc;
  if (!s || !s->opened || s->finished || s->broken ||
      s->format != (unsigned)s16 || (!pcm && frames) ||
      frames > SIZE_MAX / ((size_t)s->channels * (s16 ? sizeof(int16_t) : sizeof(float))))
    return CATS_OPUS_NATIVE_INVALID;
  if (frames > (uint64_t)s->rate * 3600u-s->input_frames)return CATS_OPUS_NATIVE_INVALID;
  if (!s16) {
    const float *fp = (const float*)pcm;
    for (i = 0; i < frames * (size_t)s->channels; i++)
      if (!isfinite(fp[i]))return CATS_OPUS_NATIVE_INVALID;
  }
  for (i = 0; i < frames; i++) {
    for (ch = 0; ch < s->channels; ch++)
      current[ch] = s16 ? ((float)((const int16_t *)pcm)[i * s->channels + ch] / 32768.f) :
                    ((const float *)pcm)[i * s->channels + ch];
    if (s->have_last) {
      /* Each source frame generates >=1 samples at the canonical 48k clock.
       * Keep the last input frame until its right-hand interpolant arrives. */
      while (((s->output_frames * (uint64_t)s->rate) / 48000u) < s->input_frames) {
        uint64_t phase = s->output_frames * (uint64_t)s->rate;
        float frac = (float)(phase % 48000u) / 48000.f, interpolated[8];
        for (ch = 0; ch < s->channels; ch++)
          interpolated[ch] = s->rate == 48000u ? s->last[ch] :
                             s->last[ch] + (current[ch] - s->last[ch]) * frac;
        rc = cats_opus_pcm_stream__sample(s, interpolated);
        if (rc)return rc;
      }
    }
    memcpy(s->last, current, sizeof(float)*s->channels);
    s->have_last = 1u;
    s->input_frames++;
  }
  return 0;
}

static inline int cats_opus_pcm_stream_push_f32(cats_opus_pcm_stream *s,
    const float *pcm, size_t frames)
{
  return cats_opus_pcm_stream__push(s, pcm, frames, 0);
}
#endif /* CATS_OPUS_UNIFIED_H_P26 */

#ifndef CATS_OPUS_UNIFIED_H_P28
#define CATS_OPUS_UNIFIED_H_P28

static inline int cats_opus_pcm_stream_finish(cats_opus_pcm_stream *s)
{
  uint64_t count, target;
  int rc;
  if (!s || !s->opened || s->broken || s->finished || !s->have_last)
    return CATS_OPUS_NATIVE_INVALID;
  target = (s->input_frames * 48000u+(uint64_t)s->rate / 2u) / s->rate;
  while (s->output_frames < target) {
    rc = cats_opus_pcm_stream__sample(s, s->last);
    if (rc)return rc;
  }
  /* The restricted CELT profile reserves a lookahead 2.5-ms unit. */
  count = (target + 119u) / 960u+1u;
  while (s->packets < count) {
    float zeros[8] = {0};
    while (s->filled < 960u) {
      unsigned ch;
      for (ch = 0; ch < s->channels; ch++)
        s->block[(size_t)s->filled * s->channels + ch] = zeros[ch];
      s->filled++;
    }
    rc = cats_opus_pcm_stream__packet(s);
    if (rc)return rc;
  }
  cats_opus__ogg_page(s->page, s->serial, s->seq++, 4u,
                      120u+target, s->packet, s->packet_bytes);
  if (s->sink(s->user, s->page, cats_opus__ogg_page_size(s->packet_bytes))) {
    s->broken = 1u;
    return CATS_OPUS_STREAM_SINK;
  }
  s->finished = 1u;
  return 0;
}
#endif /* CATS_OPUS_UNIFIED_H_P28 */

#ifndef CATS_NATIVE_OPUS_RESAMPLE_HQ_H
#define CATS_NATIVE_OPUS_RESAMPLE_HQ_H
#endif
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P1
#define CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P1
typedef struct cats_opus_hq_stream {
  cats_opus_page_sink sink;
  void *user;
  cats_opus_pcm_stream core;
  float ring[64][8];
  uint64_t received, emitted;
  unsigned input_rate, channels, s16, opened, finished, broken;
} cats_opus_hq_stream;

/* Rewrite ONLY the Ogg OpusHead original-input-rate hint; the decoder
 * continues to operate at the mandatory 48-kHz Opus granule clock. The
 * underlying native encoder always declares 48000. This wrapper keeps the
 * actual input rate without touching compressed packets or their timing. */
static inline int cats_opus_hq_stream__sink(void *user,
    const uint8_t *page, size_t bytes)
{
  cats_opus_hq_stream *s = (cats_opus_hq_stream*)user;
  if (bytes >= 47u && bytes <= 57u && page[5] == 2u && page[26] == 1u &&
      memcmp(page, "OggS", 4u) == 0 &&
      memcmp(page + 28u, "OpusHead", 8u) == 0) {
    uint8_t header[29], copy[57];
    size_t n = bytes - 28u;
    memcpy(header, page + 28u, n);
    cats_opus__ogg_wr32(header + 12u, s->input_rate);
    cats_opus__ogg_page(copy, cats_opus__ogg_rd32(page + 14u), 0u, 2u, 0u,
                        header, n);
    return s->sink(s->user, copy, bytes);
  }
  return s->sink(s->user, page, bytes);
}

static inline int cats_opus_hq_stream_open(cats_opus_hq_stream *s,
    unsigned sample_rate, unsigned channels, int s16, uint32_t serial,
    cats_opus_page_sink sink, void *user)
{
  int rc;
  if (!s || !sink || sample_rate < 8000u || sample_rate > 192000u ||
      (s16 != 0 && s16 != 1))return CATS_OPUS_NATIVE_INVALID;
  memset(s, 0, sizeof(*s));
  s->input_rate = sample_rate;
  s->sink = sink;
  s->user = user;
  rc = cats_opus_pcm_stream_open(&s->core, 48000u, channels, 0, serial,
                                 cats_opus_hq_stream__sink, s);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->input_rate = sample_rate;
  s->channels = channels;
  s->s16 = (unsigned)s16;
  s->opened = 1u;
  return 0;
}

/* The source index needed for each output is in [floor(t)-15,floor(t)+16].
 * Do not use future samples until present, except at EOS where edge samples
 * are repeated. Normalise finite-window weights for exact DC preservation.
 * This processes at most one resampled sample at a time, with no whole-file
 * buffering. Error from the Ogg sink makes the stream permanently broken. */
static inline int cats_opus_hq_stream__emit(cats_opus_hq_stream *s, int eos)
{
  const double pi = 3.1415926535897932384626433832795;
  uint64_t phase = s->emitted * (uint64_t)s->input_rate;
  uint64_t base = phase / 48000u;
  double frac = (double)(phase % 48000u) / 48000.0;
  double weight[32], sum = 0.0;
  double cutoff = s->input_rate > 48000u ? 48000.0 / (double)s->input_rate : 1.0;
  float frame[8];
  unsigned ch, j;
  int rc;
  if (!s->received || base >= s->received)return 0;
  if (!eos && (base + 16u >= s->received))return 0;
  for (j = 0; j < 32; j++) {
    double d = frac - (double)((int)j - 15), w;
    if (d == 0.0)w = cutoff;
    else if (fabs(d) >= 16.0)w = 0.0;
    else w = sin(pi * cutoff * d) / (pi * d);
    if (fabs(d) < 16.0)w *= 0.5 + 0.5 * cos(pi * d / 16.0);
    weight[j] = w;
    sum += w;
  }
  if (!(sum > 0.0) || !isfinite(sum))return CATS_OPUS_NATIVE_INVALID;
  for (ch = 0; ch < s->channels; ch++) {
    double v = 0.0;
    for (j = 0; j < 32; j++) {
      int64_t ix = (int64_t)base + (int)j - 15;
      if (ix < 0)ix = 0;
      if ((uint64_t)ix >= s->received)ix = (int64_t)s->received - 1;
      /* At a streaming boundary at most 32 historical frames are accessed. */
      v += weight[j] * (double)s->ring[(unsigned)((uint64_t)ix & 63u)][ch];
    }
    frame[ch] = (float)(v / sum);
  }
  rc = cats_opus_pcm_stream_push_f32(&s->core, frame, 1u);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->emitted++;
  return 1;
}

static inline int cats_opus_hq_stream__push(cats_opus_hq_stream *s,
    const void *pcm, size_t frames, int s16)
{
  size_t i;
  unsigned ch;
  int rc;
  if (!s || !s->opened || s->finished || s->broken ||
      s->s16 != (unsigned)s16 || (!pcm && frames))return CATS_OPUS_NATIVE_INVALID;
  if (!s->channels || s->channels > 8u || frames > SIZE_MAX / s->channels ||
      s->received > (uint64_t)s->input_rate * 3600u ||
      frames > (uint64_t)s->input_rate * 3600u-s->received)return CATS_OPUS_NATIVE_INVALID;
  if (!s16) {
    const float *fp = (const float*)pcm;
    for (i = 0; i < frames * (size_t)s->channels; i++)
      if (!isfinite(fp[i]))return CATS_OPUS_NATIVE_INVALID;
  }
  for (i = 0; i < frames; i++) {
    for (ch = 0; ch < s->channels; ch++)
      s->ring[(unsigned)(s->received & 63u)][ch] = s16 ?
        (float)((const int16_t *)pcm)[i * s->channels + ch] / 32768.f :
        ((const float *)pcm)[i * s->channels + ch];
    s->received++;
    do {
      rc = cats_opus_hq_stream__emit(s, 0);
      if (rc < 0)return rc;
    } while (rc > 0);
  }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P1 */

#ifndef CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P2
#define CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P2

static inline int cats_opus_hq_stream_push_f32(cats_opus_hq_stream *s,
    const float *pcm, size_t frames)
{
  return cats_opus_hq_stream__push(s, pcm, frames, 0);
}
#endif /* CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P2 */

#ifndef CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P4
#define CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P4

static inline int cats_opus_hq_stream_finish(cats_opus_hq_stream *s)
{
  uint64_t target;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || !s->received)
    return CATS_OPUS_NATIVE_INVALID;
  target = (s->received * 48000u+s->input_rate / 2u) / s->input_rate;
  while (s->emitted < target) {
    rc = cats_opus_hq_stream__emit(s, 1);
    if (rc <= 0) {
      s->broken = 1u;
      return rc < 0 ? rc : CATS_OPUS_NATIVE_INVALID;
    }
  }
  rc = cats_opus_pcm_stream_finish(&s->core);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->finished = 1u;
  return 0;
}

static inline void cats_opus_hq_stream_close(cats_opus_hq_stream *s)
{
  if (s)memset(s, 0, sizeof(*s));
}
#endif /* CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P4 */

#ifdef __cplusplus
}
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifndef CATS_NATIVE_WAV_H_P1
#define CATS_NATIVE_WAV_H_P1

#define CATS_NATIVE_WAV_OK 0
#define CATS_NATIVE_WAV_INVALID (-1)
#define CATS_NATIVE_WAV_TRUNCATED (-2)
#endif /* CATS_NATIVE_WAV_H_P1 */

#ifndef CATS_NATIVE_WAV_H_P3
#define CATS_NATIVE_WAV_H_P3
#define CATS_NATIVE_WAV_UNSUPPORTED (-4)
#define CATS_NATIVE_WAV_PCM 1u
#define CATS_NATIVE_WAV_MS_ADPCM 2u
#define CATS_NATIVE_WAV_IEEE_FLOAT 3u
#define CATS_NATIVE_WAV_ALAW 6u
#define CATS_NATIVE_WAV_MULAW 7u
#define CATS_NATIVE_WAV_IMA_ADPCM 17u
#define CATS_NATIVE_WAV_GSM610 49u
#define CATS_NATIVE_WAV_EXTENSIBLE 65534u
#endif /* CATS_NATIVE_WAV_H_P3 */

#ifndef CATS_NATIVE_WAV_H_P5
#define CATS_NATIVE_WAV_H_P5

typedef struct {
  uint16_t format, source_format, channels, bits_per_sample, block_align;
  uint16_t valid_bits, samples_per_block;
  uint32_t sample_rate, byte_rate, channel_mask, fact_frames;
  int has_fact, extensible;
  const uint8_t *data;
  size_t data_bytes;
} cats_native_wav_info;
#endif /* CATS_NATIVE_WAV_H_P5 */

#ifndef CATS_NATIVE_WAV_H_P7
#define CATS_NATIVE_WAV_H_P7

static inline unsigned cats_native_wav_u16(const uint8_t *p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8);
}

static inline uint32_t cats_native_wav_u32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t cats_native_wav_u64(const uint8_t *p)
{
  return (uint64_t)cats_native_wav_u32(p) | ((uint64_t)cats_native_wav_u32(p + 4) << 32);
}
#endif /* CATS_NATIVE_WAV_H_P7 */

#ifndef CATS_NATIVE_WAV_H_P9
#define CATS_NATIVE_WAV_H_P9

/* Return sample frames for a full ADPCM block, 0 if layout is invalid. */
static inline unsigned cats_native_wav_block_frames(unsigned format, unsigned channels, unsigned align)
{
  if (format == CATS_NATIVE_WAV_IMA_ADPCM) {
    if (channels == 1 && align >= 5)return 1 + (align - 4) * 2;
    if (channels == 2 && align >= 16 && (align % 8) == 0)return 1 + (align - 8);
  } else if (format == CATS_NATIVE_WAV_MS_ADPCM) {
    if (channels == 1 && align >= 8)return 2 + (align - 7) * 2;
    if (channels == 2 && align >= 15)return 2 + (align - 14);
  }
  return 0;
}

/* Strict whole-file RIFF reader. Unknown chunks and odd-byte padding supported.
 * Return TRUNCATED if the RIFF length exceeds the supplied buffer.
 * A valid trailing pad byte is required for odd-sized chunks. */
static inline int cats_native_wav_parse(const void *buffer, size_t length, cats_native_wav_info *result)
{
  const uint8_t *p = (const uint8_t*)buffer;
  cats_native_wav_info w;
  size_t pos, end, rf_data = 0u;
  uint64_t rf_frames = 0u;
  int fmt = 0, dat = 0, rf64 = 0, rf_ds64 = 0;
  if (!p || !result)return CATS_NATIVE_WAV_INVALID;
  if (length < 12u)return CATS_NATIVE_WAV_TRUNCATED;
  if (memcmp(p + 8, "WAVE", 4))return CATS_NATIVE_WAV_UNSUPPORTED;
  rf64 = !memcmp(p, "RF64", 4);
  if (!rf64 && memcmp(p, "RIFF", 4))return CATS_NATIVE_WAV_UNSUPPORTED;
  if (rf64) {
    uint64_t riff64, data64;
    uint32_t tab;
    /* RF64 requires ds64 before any chunk with a 0xffffffff length. */
    if (cats_native_wav_u32(p + 4) != UINT32_MAX || length < 48u ||
        memcmp(p + 12, "ds64", 4))return CATS_NATIVE_WAV_INVALID;
    if (cats_native_wav_u32(p + 16) < 28u)return CATS_NATIVE_WAV_INVALID;
    if ((uint64_t)cats_native_wav_u32(p + 16) +20u > length)return CATS_NATIVE_WAV_TRUNCATED;
    riff64 = cats_native_wav_u64(p + 20);
    data64 = cats_native_wav_u64(p + 28);
    rf_frames = cats_native_wav_u64(p + 36);
    tab = cats_native_wav_u32(p + 44);
    if ((uint64_t)tab * 12u+28u > cats_native_wav_u32(p + 16))return CATS_NATIVE_WAV_INVALID;
    if (riff64 < 40u || riff64 > SIZE_MAX - 8u || data64 > SIZE_MAX)return CATS_NATIVE_WAV_UNSUPPORTED;
    if (riff64 + 8u > length)return CATS_NATIVE_WAV_TRUNCATED;
    rf_data = (size_t)data64;
    end = (size_t)(riff64 + 8u);
  } else {
    if ((uint64_t)cats_native_wav_u32(p + 4) +8u > length)return CATS_NATIVE_WAV_TRUNCATED;
    end = (size_t)cats_native_wav_u32(p + 4) +8u;
  }
  if (end < 12u)return CATS_NATIVE_WAV_INVALID;
  memset(&w, 0, sizeof w);
  pos = 12u;
  while (pos < end) {
    size_t size, at, next;
    const uint8_t *q;
    uint32_t size32;
    if (end - pos < 8u)return CATS_NATIVE_WAV_TRUNCATED;
    size32 = cats_native_wav_u32(p + pos + 4u);
    if (rf64 && !memcmp(p + pos, "ds64", 4)) {
      if (rf_ds64++ || pos != 12u || size32 < 28u)return CATS_NATIVE_WAV_INVALID;
    } else if (size32 == UINT32_MAX) {
      if (!rf64 || !rf_ds64 || memcmp(p + pos, "data", 4))return CATS_NATIVE_WAV_UNSUPPORTED;
    }
    size = (size_t)(rf64 && !memcmp(p + pos, "data", 4) && size32 == UINT32_MAX ?
                    rf_data : size32);
    at = pos + 8u;
    if (size > end - at)return CATS_NATIVE_WAV_TRUNCATED;
    next = at + size;
    if (size & 1u) {
      if (next == end)return CATS_NATIVE_WAV_TRUNCATED;
      next++;
    }
    q = p + at;
    if (rf64 && !memcmp(p + pos, "data", 4) && size != rf_data)return CATS_NATIVE_WAV_INVALID;
    if (!memcmp(p + pos, "fmt ", 4)) {
      unsigned original;
      if (fmt++ || size < 16)return CATS_NATIVE_WAV_INVALID;
      original = cats_native_wav_u16(q);
      w.source_format = (uint16_t)original;
      w.format = (uint16_t)original;
      w.channels = (uint16_t)cats_native_wav_u16(q + 2);
      w.sample_rate = cats_native_wav_u32(q + 4);
      w.byte_rate = cats_native_wav_u32(q + 8);
      w.block_align = (uint16_t)cats_native_wav_u16(q + 12);
      w.bits_per_sample = (uint16_t)cats_native_wav_u16(q + 14);
      w.valid_bits = w.bits_per_sample;
      if (size > 16) {
        if (size < 18 || cats_native_wav_u16(q + 16) > size - 18)return CATS_NATIVE_WAV_INVALID;
      }
      if (original == CATS_NATIVE_WAV_EXTENSIBLE) {
        static const uint8_t guid_tail[12] = {0, 0, 0x10, 0, 0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71};
        uint32_t subtype;
        if (size < 40 || cats_native_wav_u16(q + 16) < 22)return CATS_NATIVE_WAV_INVALID;
        subtype = cats_native_wav_u32(q + 24);
        if (subtype != CATS_NATIVE_WAV_PCM && subtype != CATS_NATIVE_WAV_IEEE_FLOAT)return CATS_NATIVE_WAV_UNSUPPORTED;
        if (memcmp(q + 28, guid_tail, 12))return CATS_NATIVE_WAV_UNSUPPORTED;
        w.format = (uint16_t)subtype;
        w.extensible = 1;
        w.valid_bits = (uint16_t)cats_native_wav_u16(q + 18);
        w.channel_mask = cats_native_wav_u32(q + 20);
        if (!w.valid_bits || w.valid_bits > w.bits_per_sample)return CATS_NATIVE_WAV_INVALID;
      } else if (original == CATS_NATIVE_WAV_GSM610) {
        if (size < 20 || cats_native_wav_u16(q + 16) < 2 || w.channels != 1 || w.sample_rate != 8000 ||
            w.block_align != 65 || w.bits_per_sample != 0 || cats_native_wav_u16(q + 18) != 320)return CATS_NATIVE_WAV_INVALID;
        w.samples_per_block = 320;
      } else if (original == CATS_NATIVE_WAV_IMA_ADPCM || original == CATS_NATIVE_WAV_MS_ADPCM) {
        unsigned f;
        if (size < 20 || cats_native_wav_u16(q + 16) < 2)return CATS_NATIVE_WAV_INVALID;
        f = cats_native_wav_block_frames(original, w.channels, w.block_align);
        if (!f || f > 65535 || cats_native_wav_u16(q + 18) != f || w.bits_per_sample != 4)return CATS_NATIVE_WAV_INVALID;
        w.samples_per_block = (uint16_t)f;
        if (original == CATS_NATIVE_WAV_MS_ADPCM) {
          /* The common Microsoft layout has seven 16-bit coefficient pairs. */
          static const int16_t coeffs[14] = {256, 0, 512, -256, 0, 0, 192, 64, 240, 0, 460, -208, 392, -232};
          unsigned j;
          if (size < 50 || cats_native_wav_u16(q + 16) < 32 || cats_native_wav_u16(q + 20) != 7)return CATS_NATIVE_WAV_UNSUPPORTED;
          for (j = 0; j < 14; j++)if ((int16_t)cats_native_wav_u16(q + 22 + j * 2) != coeffs[j])return CATS_NATIVE_WAV_UNSUPPORTED;
        }
      }
    } else if (!memcmp(p + pos, "fact", 4)) {
      if (size < 4 || w.has_fact)return CATS_NATIVE_WAV_INVALID;
      w.fact_frames = cats_native_wav_u32(q);
      w.has_fact = 1;
    } else if (!memcmp(p + pos, "data", 4)) {
      if (dat++)return CATS_NATIVE_WAV_INVALID;
      w.data = q;
      w.data_bytes = size;
    }
    pos = next;
  }
  if (!fmt || !dat)return CATS_NATIVE_WAV_INVALID;
  if (rf64 && (!rf_ds64 || (rf_frames && w.format == CATS_NATIVE_WAV_PCM &&
                            (!w.block_align || (uint64_t)w.data_bytes / w.block_align != rf_frames))))return CATS_NATIVE_WAV_INVALID;
  if (!w.sample_rate || !w.channels || !w.block_align || !w.byte_rate)return CATS_NATIVE_WAV_INVALID;
  if (w.format == CATS_NATIVE_WAV_PCM || w.format == CATS_NATIVE_WAV_IEEE_FLOAT || w.format == CATS_NATIVE_WAV_ALAW || w.format == CATS_NATIVE_WAV_MULAW) {
    unsigned b = w.bits_per_sample, bytes;
    if (w.format == CATS_NATIVE_WAV_PCM) {
      if (b != 8 && b != 16 && b != 24 && b != 32)return CATS_NATIVE_WAV_UNSUPPORTED;
    } else if (w.format == CATS_NATIVE_WAV_IEEE_FLOAT) {
      if (b != 32 && b != 64)return CATS_NATIVE_WAV_UNSUPPORTED;
    } else if (b != 8)return CATS_NATIVE_WAV_INVALID;
    bytes = b / 8;
    if ((uint64_t)w.channels * bytes != w.block_align)return CATS_NATIVE_WAV_INVALID;
  } else if (w.format == CATS_NATIVE_WAV_GSM610) {
    if (w.channels != 1 || w.sample_rate != 8000 || w.block_align != 65 || w.bits_per_sample != 0 ||
        w.samples_per_block != 320 || w.data_bytes % 65)return CATS_NATIVE_WAV_INVALID;
  } else if (w.format == CATS_NATIVE_WAV_IMA_ADPCM || w.format == CATS_NATIVE_WAV_MS_ADPCM) {
    if (w.channels > 2 || !w.samples_per_block)return CATS_NATIVE_WAV_INVALID;
    if (w.data_bytes % w.block_align)return CATS_NATIVE_WAV_INVALID;
  } else return CATS_NATIVE_WAV_UNSUPPORTED;
  /* A declared decoded sample count cannot exceed complete-block capacity. */
  if ((w.format == CATS_NATIVE_WAV_IMA_ADPCM || w.format == CATS_NATIVE_WAV_MS_ADPCM || w.format == CATS_NATIVE_WAV_GSM610) && w.has_fact &&
      (uint64_t)w.fact_frames > (w.data_bytes / w.block_align) * (uint64_t)w.samples_per_block)
    return CATS_NATIVE_WAV_INVALID;
  /* Broken/malicious fmt byte-rate must not overflow known constraints. */
  if (w.format == CATS_NATIVE_WAV_PCM || w.format == CATS_NATIVE_WAV_IEEE_FLOAT || w.format == CATS_NATIVE_WAV_ALAW || w.format == CATS_NATIVE_WAV_MULAW) {
    if ((uint64_t)w.sample_rate * w.block_align != w.byte_rate)return CATS_NATIVE_WAV_INVALID;
  } else {
    /* Legacy encoders often use nominal bitrate rather than exact block throughput.
     * Do not reject valid ADPCM WAV files on byte_rate alone. */
  }
  *result = w;
  return CATS_NATIVE_WAV_OK;
}
#endif /* CATS_NATIVE_WAV_H_P9 */

/* ---- end cats_wav.h ---- */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_OPUS_BYTE_CHUNKS_NATIVE_H
#define CATS_NATIVE_OPUS_BYTE_CHUNKS_NATIVE_H
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_BYTE_CHUNKS_NATIVE_H_P1
#define CATS_NATIVE_PCM_BYTE_CHUNKS_NATIVE_H_P1
typedef int (*cats_pcm_byte_frames_sink)(void *, const uint8_t *, size_t, size_t);

typedef struct cats_pcm_byte_chunks {
  size_t frame_bytes, used;
  uint8_t leftover[64];
  unsigned broken;
} cats_pcm_byte_chunks;

static inline int cats_pcm_byte_chunks_init(cats_pcm_byte_chunks *s,
    unsigned channels, unsigned bits, unsigned ieee)
{
  size_t bytes;
  if (!s || !channels || channels > 8u || ieee > 1u ||
      (ieee ? (bits != 32u && bits != 64u) : (bits != 8u && bits != 16u && bits != 24u && bits != 32u)))return -1;
  bytes = (size_t)channels * (bits / 8u);
  if (!bytes || bytes > sizeof(s->leftover))return -1;
  memset(s, 0, sizeof(*s));
  s->frame_bytes = bytes;
  return 0;
}

static inline int cats_pcm_byte_chunks_push(cats_pcm_byte_chunks *s,
    const uint8_t *src, size_t bytes, cats_pcm_byte_frames_sink sink, void *user)
{
  size_t at = 0u, need;
  int rc;
  if (!s || !s->frame_bytes || s->frame_bytes > sizeof(s->leftover) ||
      s->used >= s->frame_bytes || s->broken || !sink || (!src && bytes))return -1;
  if (s->used) {
    need = s->frame_bytes - s->used;
    if (bytes < need) {
      /* Explicit object bound also helps whole-program GCC range analysis for
       * the large Speex union embedding this 64-byte leftover buffer. */
      if (bytes > sizeof(s->leftover) - s->used)return -1;
      if (bytes)memcpy(s->leftover + s->used, src, bytes);
      s->used += bytes;
      return 0;
    }
    if (need > sizeof(s->leftover) - s->used)return -1;
    memcpy(s->leftover + s->used, src, need);
    /* Copy was complete; failure prevents reopening the poisoned Ogg sink. */
    rc = sink(user, s->leftover, s->frame_bytes, 1u);
    if (rc) {
      s->broken = 1u;
      return rc;
    }
    s->used = 0u;
    at = need;
  }
  while (bytes - at >= s->frame_bytes) {
    size_t n = (bytes - at) / s->frame_bytes;
    if (n > 128u)n = 128u;
    rc = sink(user, src + at, n * s->frame_bytes, n);
    if (rc) {
      s->broken = 1u;
      return rc;
    }
    at += n * s->frame_bytes;
  }
  if (bytes > at) {
    s->used = bytes - at;
    memcpy(s->leftover, src + at, s->used);
  }
  return 0;
}

/* v832: validate ALL IEEE samples in one fragmented caller push before
 * forwarding any bytes. Includes a partial sample left by an earlier push.
 * Rejects NaN and infinity without performing a float conversion, so every
 * finite IEEE64 bit pattern (including large finite values) is accepted.
 * Returns an error WITHOUT changing the chunker or invoking its sink. */
static inline int cats_pcm_byte_chunks_preflight_ieee(
  const cats_pcm_byte_chunks *s, const uint8_t *src, size_t bytes,
  unsigned bits, unsigned big_endian)
{
  uint8_t word[8];
  size_t i, have, bps;
  if (!s || !s->frame_bytes || s->broken || big_endian > 1u ||
      (bits != 32u && bits != 64u) || (!src && bytes))return -1;
  bps = bits / 8u;
  if (s->frame_bytes < bps || s->frame_bytes % bps)return -1;
  have = s->used % bps;
  if (have)memcpy(word, s->leftover + s->used - have, have);
  for (i = 0u; i < bytes; i++) {
    size_t j;
    uint64_t raw = 0u;
    word[have++] = src[i];
    if (have != bps)continue;
    for (j = 0u; j < bps; j++)raw |= (uint64_t)word[big_endian ? bps - 1u-j : j] << (8u * j);
    if ((bits == 32u && ((uint32_t)raw & UINT32_C(0x7f800000)) == UINT32_C(0x7f800000)) ||
        (bits == 64u && (raw & UINT64_C(0x7ff0000000000000)) == UINT64_C(0x7ff0000000000000)))
      return -1;
    have = 0u;
  }
  return 0;
}

static inline int cats_pcm_byte_chunks_complete(const cats_pcm_byte_chunks *s)
{
  return s && s->frame_bytes && !s->broken && s->used == 0u ? 0 : -1;
}
#endif /* CATS_NATIVE_PCM_BYTE_CHUNKS_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_pcm_byte_chunks_native.h ---- */

/* ---- inlined from cats_native_opus_pcm_vbr_unified_native.h ---- */
/* dependency provided above: cats_native_opus_pcm_vbr_unified_native.h */

/* ---- end cats_native_opus_pcm_vbr_unified_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_G711_H_P1
#define CATS_NATIVE_G711_H_P1
static inline int16_t cats_native_g711_ulaw_decode(uint8_t u)
{
  unsigned t;
  int sample;
  u = (uint8_t)~u;
  t = (((unsigned)(u & 15u) << 3) + 0x84u) << ((u >> 4) & 7u);
  sample = (int)t - 0x84;
  return (int16_t)((u & 0x80u) ? -sample : sample);
}

static inline int16_t cats_native_g711_alaw_decode(uint8_t a)
{
  unsigned e, m, t;
  int v;
  a ^= 0x55u;
  e = (a >> 4) & 7u;
  m = a & 15u;
  t = (m << 4) +8u;
  if (e != 0) {
    t += 0x100u;
    t <<= (e - 1u);
  }
  v = (int)t;
  return (int16_t)((a & 0x80u) ? v : -v);
}
#endif /* CATS_NATIVE_G711_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_g711.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_SAMPLES_H_P1
#define CATS_PCM_SAMPLES_H_P1
/* All enum values are independent of WAVE format tags. */
enum cats_pcm_sample_format {
  CATS_PCM_FMT_U8 = 1,
  CATS_PCM_FMT_S16LE = 2, CATS_PCM_FMT_S24LE = 3, CATS_PCM_FMT_S32LE = 4,
  CATS_PCM_FMT_F32LE = 5, CATS_PCM_FMT_F64LE = 6,
  CATS_PCM_FMT_S16BE = 7, CATS_PCM_FMT_S24BE = 8, CATS_PCM_FMT_S32BE = 9,
  CATS_PCM_FMT_F32BE = 10, CATS_PCM_FMT_F64BE = 11,
  CATS_PCM_FMT_S8 = 12,
  CATS_PCM_FMT_G711_MULAW = 13, CATS_PCM_FMT_G711_ALAW = 14
};

static inline unsigned cats_pcm_sample_bytes(unsigned format)
{
  switch (format) {
  case CATS_PCM_FMT_U8:
  case CATS_PCM_FMT_S8:
  case CATS_PCM_FMT_G711_MULAW:
  case CATS_PCM_FMT_G711_ALAW:
    return 1u;
  case CATS_PCM_FMT_S16LE:
  case CATS_PCM_FMT_S16BE:
    return 2u;
  case CATS_PCM_FMT_S24LE:
  case CATS_PCM_FMT_S24BE:
    return 3u;
  case CATS_PCM_FMT_S32LE:
  case CATS_PCM_FMT_S32BE:
  case CATS_PCM_FMT_F32LE:
  case CATS_PCM_FMT_F32BE:
    return 4u;
  case CATS_PCM_FMT_F64LE:
  case CATS_PCM_FMT_F64BE:
    return 8u;
  default:
    return 0u;
  }
}

/* Read a normalized sample. No casts via incompatible pointer types; all
 * unaligned/endian/IEEE input is decoded from bytes. Caller preflights a
 * complete push before emitting any page to preserve invalid-input atomicity.
 */
static inline int cats_pcm_sample_read_f32(const uint8_t *src, unsigned format,
    float *value)
{
  unsigned n = cats_pcm_sample_bytes(format), i;
  uint64_t bits = 0;
  double sample;
  int64_t signed_value;
  if (!src || !value || !n)return -1;
  if (format == CATS_PCM_FMT_G711_MULAW || format == CATS_PCM_FMT_G711_ALAW) {
    int16_t decoded = format == CATS_PCM_FMT_G711_MULAW ?
                      cats_native_g711_ulaw_decode(src[0]) : cats_native_g711_alaw_decode(src[0]);
    *value = (float)decoded / 32768.0f;
    return 0;
  }
  if (format == CATS_PCM_FMT_S8) {
    *value = (float)(int8_t)src[0] / 128.0f;
    return 0;
  }
  if (format == CATS_PCM_FMT_U8) {
    *value = ((float)src[0] - 128.0f) / 128.0f;
    return 0;
  }
  if (format == CATS_PCM_FMT_F32LE || format == CATS_PCM_FMT_F32BE) {
    uint32_t word;
    float f;
    if (sizeof(float) != 4u || FLT_RADIX != 2 || FLT_MANT_DIG != 24)return -1;
    if (format == CATS_PCM_FMT_F32LE)
      word = (uint32_t)src[0] | ((uint32_t)src[1] << 8u) |
             ((uint32_t)src[2] << 16u) | ((uint32_t)src[3] << 24u);
    else word = ((uint32_t)src[0] << 24u) | ((uint32_t)src[1] << 16u) |
                  ((uint32_t)src[2] << 8u) | (uint32_t)src[3];
    memcpy(&f, &word, sizeof(f));
    if (!isfinite(f))return -1;
    *value = f;
    return 0;
  }
  if (format == CATS_PCM_FMT_F64LE || format == CATS_PCM_FMT_F64BE) {
    double d;
    if (sizeof(double) != 8u || FLT_RADIX != 2 || DBL_MANT_DIG != 53)return -1;
    for (i = 0; i < 8u; i++)bits |= (uint64_t)src[
                                        format == CATS_PCM_FMT_F64BE ? 7u-i : i] << (i * 8u);
    memcpy(&d, &bits, sizeof(d));
    if (!isfinite(d) || fabs(d) > FLT_MAX)return -1;
    *value = (float)d;
    return 0;
  }
  for (i = 0; i < n; i++) {
    unsigned index = format >= CATS_PCM_FMT_S16BE ? n - i - 1u : i;
    bits |= (uint64_t)src[index] << (i * 8u);
  }
  if (bits & (UINT64_C(1) << (n * 8u-1u)))
    signed_value = (int64_t)bits - (int64_t)(UINT64_C(1) << (n * 8u));
  else signed_value = (int64_t)bits;
  sample = (double)signed_value / (double)(UINT64_C(1) << (n * 8u-1u));
  *value = (float)sample;
  return 0;
}
#endif /* CATS_PCM_SAMPLES_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_pcm_samples.h ---- */
/* recursive dependency already active: cats_pcm_samples.h */

/* ---- end cats_pcm_samples.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_CLIP_V838_H_P1
#define CATS_NATIVE_PCM_CLIP_V838_H_P1
static inline int cats_pcm_sample_read_f32_clipped(const uint8_t *src,
    unsigned format, float *out)
{
  float sample;
  unsigned i;
  uint64_t bits = 0;
  double d;
  if (!src || !out)return -1;
  if (format == CATS_PCM_FMT_F64LE || format == CATS_PCM_FMT_F64BE) {
    if (sizeof(double) != 8u || FLT_RADIX != 2 || DBL_MANT_DIG != 53)return -1;
    for (i = 0u; i < 8u; i++)bits |= (uint64_t)src[
                                         format == CATS_PCM_FMT_F64BE ? 7u-i : i] << (i * 8u);
    memcpy(&d, &bits, sizeof(d));
    if (!isfinite(d))return -1;
    *out = d > 1.0 ? 1.0f : d < -1.0 ? -1.0f : (float)d;
    return 0;
  }
  if (cats_pcm_sample_read_f32(src, format, &sample))return -1;
  *out = sample > 1.f ? 1.f : sample < -1.f ? -1.f : sample;
  return 0;
}
#endif /* CATS_NATIVE_PCM_CLIP_V838_H_P1 */

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PCM_STREAM_DECLARED_V828 */
/* v838 standard CELT/Ogg Opus: clipped PCM byte formats, including huge F64. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)

#ifndef CATS_OPUS_HQ_F64_NATIVE_V860
#define CATS_OPUS_HQ_F64_NATIVE_V860
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#endif

/* ---- inlined from cats_pcm_samples.h ---- */
/* dependency provided above: cats_pcm_samples.h */

/* ---- end cats_pcm_samples.h ---- */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_INTERLEAVED_OGG_NATIVE_H_P1
#define CATS_NATIVE_PCM_INTERLEAVED_OGG_NATIVE_H_P1
static inline int cats_pcm_interleaved_preflight(const uint8_t *data,
    size_t bytes, size_t frame_stride, size_t frames, unsigned channels,
    unsigned sample_format, unsigned maximum_channels)
{
  unsigned depth = cats_pcm_sample_bytes(sample_format), c;
  size_t i;
  float value;
  if (!data || !frames || !channels || channels > maximum_channels || !depth ||
      frame_stride < (size_t)channels * depth ||
      (frames - 1u) > (SIZE_MAX - (size_t)channels * depth) / frame_stride ||
      bytes < (frames - 1u) * frame_stride + (size_t)channels * depth)return -1;
  for (i = 0; i < frames; i++)for (c = 0; c < channels; c++)
      if (cats_pcm_sample_read_f32_clipped(data + i * frame_stride + c * depth,
                                           sample_format, &value))return -1;
  return 0;
}
#endif /* CATS_NATIVE_PCM_INTERLEAVED_OGG_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* Opus standard Ogg output; caller-owned sink receives Ogg pages. */
#if defined(CATS_OPUS_HQ_F64_NATIVE_V860) && !defined(CATS_NATIVE_PCM_INTERLEAVED_OPUS_OGG_V863)
#define CATS_NATIVE_PCM_INTERLEAVED_OPUS_OGG_V863

#endif /* CATS_NATIVE_PCM_INTERLEAVED_OPUS_OGG_V863 */
#if defined(CATS_SPEEX_F32_NATIVE_V860) && !defined(CATS_NATIVE_PCM_INTERLEAVED_SPEEX_OGG_V863)
#define CATS_NATIVE_PCM_INTERLEAVED_SPEEX_OGG_V863

#endif /* CATS_NATIVE_PCM_INTERLEAVED_SPEEX_OGG_V863 */

/* ---- inlined from cats_native_pcm_interleaved_ogg_native.h ---- */
/* dependency provided above: cats_native_pcm_interleaved_ogg_native.h */

/* ---- end cats_native_pcm_interleaved_ogg_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_PLANAR_OGG_V864_H_P1
#define CATS_NATIVE_PCM_PLANAR_OGG_V864_H_P1
static inline int cats_pcm_planar_preflight_native(
  const uint8_t *const planes[8], const size_t capacities[8],
  const size_t strides[8], size_t frames, unsigned channels,
  unsigned format, unsigned max_channels)
{
  unsigned size = cats_pcm_sample_bytes(format), c;
  size_t i;
  float sample;
  if (!planes || !capacities || !strides || !size || !frames ||
      !channels || channels > max_channels || channels > 8u)return -1;
  for (c = 0; c < channels; c++) {
    if (!planes[c] || strides[c] < size ||
        (frames - 1u) > (SIZE_MAX - size) / strides[c] ||
        capacities[c] < (frames - 1u) * strides[c] + size)return -1;
  }
  for (c = 0; c < channels; c++)for (i = 0u; i < frames; i++)
      if (cats_pcm_sample_read_f32_clipped(planes[c] + i * strides[c],
                                           format, &sample))return -1;
  return 0;
}
#endif /* CATS_NATIVE_PCM_PLANAR_OGG_V864_H_P1 */

#ifdef __cplusplus
}
#endif

#if defined(CATS_OPUS_HQ_F64_NATIVE_V860) && !defined(CATS_NATIVE_PCM_PLANAR_OPUS_OGG_V864)
#define CATS_NATIVE_PCM_PLANAR_OPUS_OGG_V864
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

#if defined(CATS_SPEEX_F32_NATIVE_V860) && !defined(CATS_NATIVE_PCM_PLANAR_SPEEX_OGG_V864)
#define CATS_NATIVE_PCM_PLANAR_SPEEX_OGG_V864
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* v887: planar PCM16, HQ resampling, restricted native CELT. */
#if defined(CATS_OPUS_PAGE_SINK_READY_V887) && defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)

/* ---- inlined from cats_native_opus_planar_s16_v887.h ---- */
/* dependency provided above: cats_native_opus_planar_s16_v887.h */

/* ---- end cats_native_opus_planar_s16_v887.h ---- */

#endif
/* v890: one zero-copy PCM view for all supported native CELT PCM formats. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828) && defined(CATS_NATIVE_OPUS_RESAMPLE_HQ_H)

#ifndef CATS_NATIVE_OPUS_PCM_VIEW_V890_H
#define CATS_NATIVE_OPUS_PCM_VIEW_V890_H
#endif

/* ---- end cats_pcm_view_v890.h ---- */

#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_pcm_view_v890.h ---- */

#endif

/* v894: CAF audio via shared PCM view (single-header CAF implementation convention). */
#if defined(CATS_NATIVE_OPUS_PCM_VIEW_V890_H)
#include <stddef.h>
#include <stdint.h>

/* ---- end cats_native_ima_qt.h ---- */

/* ---- inlined from cats_native_g711.h ---- */
/* dependency provided above: cats_native_g711.h */

/* ---- end cats_native_g711.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_CAF_H_P2
#define CATS_NATIVE_CAF_H_P2
#define CATS_NATIVE_CAF_FORMAT_LPCM 1u
#define CATS_NATIVE_CAF_FORMAT_IMA4 2u
#define CATS_NATIVE_CAF_FORMAT_ULAW 3u
#define CATS_NATIVE_CAF_FORMAT_ALAW 4u
#endif /* CATS_NATIVE_CAF_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_caf.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_CAF_H_P2
#define CATS_CAF_H_P2

enum { CATS_CAF_LPCM = CATS_NATIVE_CAF_FORMAT_LPCM, CATS_CAF_IMA4 = CATS_NATIVE_CAF_FORMAT_IMA4,
       CATS_CAF_ULAW = CATS_NATIVE_CAF_FORMAT_ULAW, CATS_CAF_ALAW = CATS_NATIVE_CAF_FORMAT_ALAW
     };
#endif /* CATS_CAF_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_caf.h ---- */

/* ---- inlined from cats_pcm_view_v890.h ---- */
/* dependency provided above: cats_pcm_view_v890.h */

/* ---- end cats_pcm_view_v890.h ---- */

#include <stdlib.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_caf_pcm_ogg_v894.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_caf_v894.h ---- */

#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {

#endif

#ifndef CATS_SPEEX_H_P1
#define CATS_SPEEX_H_P1
#define CATS_SPEEX_OK 0
#define CATS_SPEEX_INVALID (-1)
#define CATS_SPEEX_UNSUPPORTED (-2)
#define CATS_SPEEX_CALLBACK (-3)
#define CATS_SPEEX_CORRUPT (-4)
#define CATS_SPEEX_PACKET_MAX 3800u

typedef int (*cats_speex_page_sink)(void *user, const uint8_t *page, size_t bytes);
#endif /* CATS_SPEEX_H_P1 */

#ifndef CATS_SPEEX_H_P4
#define CATS_SPEEX_H_P4

typedef struct cats_speex_info {
  unsigned sample_rate, frame_samples, frame_count;
  uint64_t valid_samples;
  uint32_t serial;
} cats_speex_info;
#endif /* CATS_SPEEX_H_P4 */

#ifndef CATS_SPEEX_H_P6
#define CATS_SPEEX_H_P6

static inline void cats_speex__put32(uint8_t *p, uint32_t v)
{
  unsigned i;
  for (i = 0; i < 4u; i++)p[i] = (uint8_t)(v >> (8u * i));
}

static inline void cats_speex__put64(uint8_t *p, uint64_t v)
{
  cats_speex__put32(p, (uint32_t)v);
  cats_speex__put32(p + 4, (uint32_t)(v >> 32));
}

static inline uint32_t cats_speex__crc(const uint8_t *p, size_t n)
{
  uint32_t c = 0u;
  size_t i;
  unsigned j;
  for (i = 0; i < n; i++) {
    uint8_t b = (i >= 22u && i < 26u) ? 0u : p[i];
    c ^= (uint32_t)b << 24;
    for (j = 0; j < 8u; j++)c = (c << 1) ^ ((c & 0x80000000u) ? 0x04c11db7u : 0u);
  }
  return c;
}

static inline unsigned cats_speex__rate_mode(unsigned rate)
{
  return rate == 8000u ? 0u : rate == 16000u ? 1u : rate == 32000u ? 2u : UINT_MAX;
}

/* Ogg v0 page with a single complete packet; includes zero-size terminator
 * lace if packet length is a multiple of 255. Packet maximum is 3800 bytes.
 * Page buffer stays on stack and remains valid only during sink callback. */
static inline int cats_speex__emit(cats_speex_page_sink sink, void *user,
                                   const uint8_t *packet, size_t bytes, uint32_t serial, uint32_t sequence,
                                   uint64_t granule, unsigned flags)
{
  uint8_t page[27u+16u+CATS_SPEEX_PACKET_MAX];
  size_t segs, head, i, left;
  if (!sink || (!packet && bytes) || bytes > CATS_SPEEX_PACKET_MAX || flags & ~6u)return CATS_SPEEX_INVALID;
  segs = bytes / 255u+1u;
  if (segs > 16u)return CATS_SPEEX_INVALID;
  head = 27u+segs;
  memset(page, 0, head);
  memcpy(page, "OggS", 4);
  page[5] = (uint8_t)flags;
  cats_speex__put64(page + 6, granule);
  cats_speex__put32(page + 14, serial);
  cats_speex__put32(page + 18, sequence);
  page[26] = (uint8_t)segs;
  left = bytes;
  for (i = 0; i < segs; i++) {
    unsigned n = left < 255u ? (unsigned)left : 255u;
    page[27u+i] = (uint8_t)n;
    left -= n;
  }
  if (bytes)memcpy(page + head, packet, bytes);
  cats_speex__put32(page + 22, cats_speex__crc(page, head + bytes));
  return sink(user, page, head + bytes) ? CATS_SPEEX_CALLBACK : CATS_SPEEX_OK;
}

/* Stateful Speex Ogg muxer: no need to retain an array of all compressed
 * speech packets. Holds one pending packet so the last one can receive the
 * EOS flag and (optionally) a partial-sample granule position. This muxer
 * accepts already compressed Speex packets; it never encodes PCM/CELP.
 * open/write/finish callbacks are synchronous; page data is transient.
 * For unambiguous cleanup, a closed/finished writer must not be reused
 * except by calling open again. On callback failure output is incomplete. */
typedef struct cats_speex_ogg_writer {
  cats_speex_page_sink sink;
  void *user;
  uint8_t pending[CATS_SPEEX_PACKET_MAX];
  size_t pending_bytes;
  unsigned sample_rate, frame_samples, pending_samples, packets, opened, finished;
  uint32_t serial, sequence;
  uint64_t total_samples;
} cats_speex_ogg_writer;

static inline int cats_speex_ogg_writer_open(cats_speex_ogg_writer *writer,
    unsigned sample_rate, uint32_t serial, cats_speex_page_sink sink, void *user)
{
  cats_speex_ogg_writer next;
  uint8_t head[80] = {0}, comment[20] = {0};
  int rc;
  if (!writer || !sink || cats_speex__rate_mode(sample_rate) == UINT_MAX)
    return CATS_SPEEX_INVALID;
  memset(&next, 0, sizeof(next));
  next.sink = sink;
  next.user = user;
  next.sample_rate = sample_rate;
  next.frame_samples = sample_rate / 50u;
  next.serial = serial ? serial : UINT32_C(0x53504558);
  next.sequence = 2u;
  next.opened = 1u;
  memcpy(head, "Speex   ", 8);
  memcpy(head + 8, "1.2.1", 5);
  cats_speex__put32(head + 28, 1u);
  cats_speex__put32(head + 32, 80u);
  cats_speex__put32(head + 36, sample_rate);
  cats_speex__put32(head + 40, cats_speex__rate_mode(sample_rate));
  cats_speex__put32(head + 44, 4u);
  cats_speex__put32(head + 48, 1u);
  cats_speex__put32(head + 52, UINT32_MAX);
  cats_speex__put32(head + 56, next.frame_samples);
  cats_speex__put32(head + 64, 1u);
  cats_speex__put32(comment, 12u);
  memcpy(comment + 4, "cats-codec-v", 12);
  rc = cats_speex__emit(sink, user, head, sizeof(head), next.serial, 0u, 0u, 2u);
  if (rc)return rc;
  rc = cats_speex__emit(sink, user, comment, sizeof(comment), next.serial, 1u, 0u, 0u);
  if (rc)return rc;
  *writer = next;
  return CATS_SPEEX_OK;
}

/* valid_samples: 1..frame_samples. Only the final packet may be short.
 * Earlier packets, if any, must be full-length. */
static inline int cats_speex_ogg_writer_write(cats_speex_ogg_writer *w,
    const uint8_t *packet, size_t bytes, unsigned valid_samples)
{
  int rc;
  if (!w || !w->opened || w->finished || !packet || !bytes ||
      bytes > CATS_SPEEX_PACKET_MAX || !valid_samples ||
      valid_samples > w->frame_samples || w->packets >= UINT32_MAX - 2u)
    return CATS_SPEEX_INVALID;
  if (w->packets) {
    if (w->pending_samples != w->frame_samples)return CATS_SPEEX_INVALID;
    rc = cats_speex__emit(w->sink, w->user, w->pending, w->pending_bytes,
                          w->serial, w->sequence, w->total_samples + w->pending_samples, 0u);
    if (rc)return rc;
    w->total_samples += w->pending_samples;
    w->sequence++;
  }
  memcpy(w->pending, packet, bytes);
  w->pending_bytes = bytes;
  w->pending_samples = valid_samples;
  w->packets++;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_ogg_writer_finish(cats_speex_ogg_writer *w,
    cats_speex_info *info)
{
  uint64_t end;
  int rc;
  if (!w || !w->opened || w->finished || !w->packets)return CATS_SPEEX_INVALID;
  end = w->total_samples + w->pending_samples;
  rc = cats_speex__emit(w->sink, w->user, w->pending, w->pending_bytes,
                        w->serial, w->sequence, end, 4u);
  if (rc)return rc;
  w->total_samples = end;
  w->finished = 1u;
  w->sequence++;
  if (info) {
    info->sample_rate = w->sample_rate;
    info->frame_samples = w->frame_samples;
    info->frame_count = w->packets;
    info->valid_samples = end;
    info->serial = w->serial;
  }
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P6 */

/* Narrowband CELP front-end: 160-sample LPC analysis and 17..144 lag search.
 * Provides analysis coefficients; the separate low-rate Mode-1 LPC->LSP
 * VQ and CELP packet writer below use these values. General NB/WB CELP
 * adaptive/fixed codebooks remain unsupported.
 * Normalized float LPC a[0..9] and estimated pitch lag are returned. */
#include <math.h>

#ifndef CATS_SPEEX_H_P12
#define CATS_SPEEX_H_P12
static inline int cats_speex_celp_nb_analyze(const int16_t *pcm,
    float lpc[10], unsigned *pitch)
{
  double s[160], r[11] = {0}, a[11] = {0}, next[11], energy;
  unsigned i, j, k, best_lag = 40u;
  double best = -1.0;
  if (!pcm || !lpc || !pitch)return CATS_SPEEX_INVALID;
  for (i = 0; i < 160u; i++) {
    double window = 0.54 - 0.46 * cos(6.283185307179586 * (double)i / 159.0);
    s[i] = ((double)pcm[i] / 32768.0) * window;
  }
  for (k = 0; k <= 10u; k++)for (i = k; i < 160u; i++)r[k] += s[i] * s[i - k];
  if (r[0] < 1e-14) {
    memset(lpc, 0, 10u * sizeof(float));
    *pitch = 0u;
    return 0;
  }
  energy = r[0] * (1.0001);
  for (i = 1; i <= 10u; i++) {
    double acc = r[i], refl;
    for (j = 1; j < i; j++)acc += a[j] * r[i - j];
    refl = -acc / energy;
    if (refl > 0.999)refl = 0.999;
    if (refl < -0.999)refl = -0.999;
    for (j = 0; j <= 10u; j++)next[j] = a[j];
    next[i] = refl;
    for (j = 1; j < i; j++)next[j] = a[j] + refl * a[i - j];
    for (j = 1; j <= i; j++)a[j] = next[j];
    energy *= 1.0 - refl * refl;
    if (energy < r[0] * 1e-9)energy = r[0] * 1e-9;
  }
  for (i = 0; i < 10u; i++)lpc[i] = (float)a[i + 1u];
  for (k = 17u; k <= 144u; k++) {
    double xy = 0, x2 = 0, y2 = 0, corr;
    for (i = k; i < 160u; i++) {
      xy += s[i] * s[i - k];
      x2 += s[i] * s[i];
      y2 += s[i - k] * s[i - k];
    }
    corr = (x2 > 1e-12 && y2 > 1e-12) ? xy / sqrt(x2 * y2) : 0.0;
    if (corr > best) {
      best = corr;
      best_lag = k;
    }
  }
  *pitch = best_lag;
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P12 */
#include <stdint.h>
#include <math.h>
#include <stddef.h>

#ifndef CATS_NATIVE_SPEEX_LSP_VQ_H_P1
#define CATS_NATIVE_SPEEX_LSP_VQ_H_P1
static const int8_t cats_spx__cdbk_nb[640] = {
  30, 19, 38, 34, 40, 32, 46, 43, 58, 43, 5, -18, -25, -40, -33, -55, -52, 20, 34, 28,
  -20, -63, -97, -92, 61, 53, 47, 49, 53, 75, -14, -53, -77, -79, 0, -3, -5, 19, 22, 26,
  -9, -53, -55, 66, 90, 72, 85, 68, 74, 52, -4, -41, -58, -31, -18, -31, 27, 32, 30, 18,
  24, 3, 8, 5, -12, -3, 26, 28, 74, 63, -2, -39, -67, -77, -106, -74, 59, 59, 73, 65,
  44, 40, 71, 72, 82, 83, 98, 88, 89, 60, -6, -31, -47, -48, -13, -39, -9, 7, 2, 79,
  -1, -39, -60, -17, 87, 81, 65, 50, 45, 19, -21, -67, -91, -87, -41, -50, 7, 18, 39, 74,
  10, -31, -28, 39, 24, 13, 23, 5, 56, 45, 29, 10, -5, -13, -11, -35, -18, -8, -10, -8,
  -25, -71, -77, -21, 2, 16, 50, 63, 87, 87, 5, -32, -40, -51, -68, 0, 12, 6, 54, 34,
  5, -12, 32, 52, 68, 64, 69, 59, 65, 45, 14, -16, -31, -40, -65, -67, 41, 49, 47, 37,
  -11, -52, -75, -84, -4, 57, 48, 42, 42, 33, -11, -51, -68, -6, 13, 0, 8, -8, 26, 32,
  -23, -53, 0, 36, 56, 76, 97, 105, 111, 97, -1, -28, -39, -40, -43, -54, -44, -40, -18, 35,
  16, -20, -19, -28, -42, 29, 47, 38, 74, 45, 3, -29, -48, -62, -80, -104, -33, 56, 59, 59,
  10, 17, 46, 72, 84, 101, 117, 123, 123, 106, -7, -33, -49, -51, -70, -67, -27, -31, 70, 67,
  -16, -62, -85, -20, 82, 71, 86, 80, 85, 74, -19, -58, -75, -45, -29, -33, -18, -25, 45, 57,
  -12, -42, -5, 12, 28, 36, 52, 64, 81, 82, 13, -9, -27, -28, 22, 3, 2, 22, 26, 6,
  -6, -44, -51, 2, 15, 10, 48, 43, 49, 34, -19, -62, -84, -89, -102, -24, 8, 17, 61, 68,
  39, 24, 23, 19, 16, -5, 12, 15, 27, 15, -8, -44, -49, -60, -18, -32, -28, 52, 54, 62,
  -8, -48, -77, -70, 66, 101, 83, 63, 61, 37, -12, -50, -75, -64, 33, 17, 13, 25, 15, 77,
  1, -42, -29, 72, 64, 46, 49, 31, 61, 44, -8, -47, -54, -46, -30, 19, 20, -1, -16, 0,
  16, -12, -18, -9, -26, -27, -10, -22, 53, 45, -10, -47, -75, -82, -105, -109, 8, 25, 49, 77,
  50, 65, 114, 117, 124, 118, 115, 96, 90, 61, -9, -45, -63, -60, -75, -57, 8, 11, 20, 29,
  0, -35, -49, -43, 40, 47, 35, 40, 55, 38, -24, -76, -103, -112, -27, 3, 23, 34, 52, 75,
  8, -29, -43, 12, 63, 38, 35, 29, 24, 8, 25, 11, 1, -15, -18, -43, -7, 37, 40, 21,
  -20, -56, -19, -19, -4, -2, 11, 29, 51, 63, -2, -44, -62, -75, -89, 30, 57, 51, 74, 51,
  50, 46, 68, 64, 65, 52, 63, 55, 65, 43, 18, -9, -26, -35, -55, -69, 3, 6, 8, 17,
  -15, -61, -86, -97, 1, 86, 93, 74, 78, 67, -1, -38, -66, -48, 48, 39, 29, 25, 17, -1,
  13, 13, 29, 39, 50, 51, 69, 82, 97, 98, -2, -36, -46, -27, -16, -30, -13, -4, -7, -4,
  25, -5, -11, -6, -25, -21, 33, 12, 31, 29, -8, -38, -52, -63, -68, -89, -33, -1, 10, 74,
  -2, -15, 59, 91, 105, 105, 101, 87, 84, 62, -7, -33, -50, -35, -54, -47, 25, 17, 82, 81,
  -13, -56, -83, 21, 58, 31, 42, 25, 72, 65, -24, -66, -91, -56, 9, -2, 21, 10, 69, 75,
  2, -24, 11, 22, 25, 28, 38, 34, 48, 33, 7, -29, -26, 17, 15, -1, 14, 0, -2, 0,
  -6, -41, -67, 6, -2, -9, 19, 2, 85, 74, -22, -67, -84, -71, -50, 3, 11, -9, 2, 62,
};

static const int8_t cats_spx__cdbk_nb_low1[320] = {
  -34, -52, -15, 45, 2, 23, 21, 52, 24, -33, -9, -1, 9, -44, -41, -13, -17, 44, 22, -17,
  -6, -4, -1, 22, 38, 26, 16, 2, 50, 27, -35, -34, -9, -41, 6, 0, -16, -34, 51, 8,
  -14, -31, -49, 15, -33, 45, 49, 33, -11, -37, -62, -54, 45, 11, -5, -72, 11, -1, -12, -11,
  24, 27, -11, -43, 46, 43, 33, -12, -9, -1, 1, -4, -23, -57, -71, 11, 8, 16, 17, -8,
  -20, -31, -41, 53, 48, -16, 3, 65, -24, -8, -23, -32, -37, -32, -49, -10, -17, 6, 38, 5,
  -9, -17, -46, 8, 52, 3, 6, 45, 40, 39, -7, -6, -34, -74, 31, 8, 1, -16, 43, 68,
  -11, -19, -31, 4, 6, 0, -6, -17, -16, -38, -16, -30, 2, 9, -39, -16, -1, 43, -10, 48,
  3, 3, -16, -31, -3, 62, 68, 43, 13, 3, -10, 8, 20, -56, 12, 12, -2, -18, 22, -15,
  -40, -36, 1, 7, 41, 0, 1, 46, -6, -62, -4, -12, -2, -11, -83, -13, -2, 91, 33, -10,
  0, 4, -11, -16, 79, 32, 37, 14, 9, 51, -21, -28, -56, -34, 0, 21, 9, -26, 11, 28,
  -42, -54, -23, -2, -15, 31, 30, 8, -39, -66, -39, -36, 31, -28, -40, -46, 35, 40, 22, 24,
  33, 48, 23, -34, 14, 40, 32, 17, 27, -3, 25, 26, -13, -61, -17, 11, 4, 31, 60, -6,
  -26, -41, -64, 13, 16, -26, 54, 31, -11, -23, -9, -11, -34, -71, -21, -34, -35, 55, 50, 29,
  -22, -27, -50, -38, 57, 33, 42, 57, 48, 26, 11, 0, -49, -31, 26, -4, -14, 5, 78, 37,
  17, 0, -49, -12, -23, 26, 14, 2, 2, -43, -17, -12, 10, -8, -4, 8, 18, 12, -6, 20,
  -12, -6, -13, -25, 34, 15, 40, 49, 7, 8, 13, 20, 20, -19, -22, -2, -8, 2, 51, -51,
};

static const int8_t cats_spx__cdbk_nb_high1[320] = {
  -26, -8, 29, 21, 4, 19, -39, 33, -7, -36, 56, 54, 48, 40, 29, -4, -24, -42, -66, -43,
  -60, 19, -2, 37, 41, -10, -37, -60, -64, 18, -22, 77, 73, 40, 25, 4, 19, -19, -66, -2,
  11, 5, 21, 14, 26, -25, -86, -4, 18, 1, 26, -37, 10, 37, -1, 24, -12, -59, -11, 20,
  -6, 34, -16, -16, 42, 19, -28, -51, 53, 32, 4, 10, 62, 21, -12, -34, 27, 4, -48, -48,
  -50, -49, 31, -7, -21, -42, -25, -4, -43, -22, 59, 2, 27, 12, -9, -6, -16, -8, -32, -58,
  -16, -29, -5, 41, 23, -30, -33, -46, -13, -10, -38, 52, 52, 1, -17, -9, 10, 26, -25, -6,
  33, -20, 53, 55, 25, -32, -5, -42, 23, 21, 66, 5, -28, 20, 9, 75, 29, -7, -42, -39,
  15, 3, -23, 21, 6, 11, 1, -29, 14, 63, 10, 54, 26, -24, -51, -49, 7, -23, -51, 15,
  -66, 1, 60, 25, 10, 0, -30, -4, -15, 17, 19, 59, 40, 4, -5, 33, 6, -22, -58, -70,
  -5, 23, -6, 60, 44, -29, -16, -47, -29, 52, -19, 50, 28, 16, 35, 31, 36, 0, -21, 6,
  21, 27, 22, 42, 7, -66, -40, -8, 7, 19, 46, 0, -4, 60, 36, 45, -7, -29, -6, -32,
  -39, 2, 6, -9, 33, 20, -51, -34, 18, -6, 19, 6, 11, 5, -19, -29, -2, 42, -11, -45,
  -21, -55, 57, 37, 2, -14, -67, -16, -27, -38, 69, 48, 19, 2, -17, 20, -20, -16, -34, -17,
  -25, -61, 10, 73, 45, 16, -40, -64, -17, -29, -22, 56, 17, -39, 8, -11, 8, -25, -18, -13,
  -19, 8, 54, 57, 36, -17, -26, -4, 6, -21, 40, 42, -4, 20, 31, 53, 10, -34, -53, 31,
  -17, 35, 0, 15, -6, -20, -63, -73, 22, 25, 29, 17, 8, -29, -39, -69, 18, 15, -15, -5,
};

/* LPC -> line spectral frequencies from the symmetric/antisymmetric
 * A(z) +/- z^-(M+1) A(1/z) roots. Root search brackets are deterministic.
 * Only stable 10th order NB LPC coefficients are accepted. */
static inline double cats_spx__lsf_eval(const float a[10], double omega, int odd)
{
  unsigned i;
  double v = odd ? sin(5.5 * omega) : cos(5.5 * omega);
  for (i = 0; i < 10; i++) {
    double angle = (4.5 - (double)i) * omega;
    v += (double)a[i] * (odd ? sin(angle) : cos(angle));
  }
  return v;
}

static inline int cats_speex_nb_lpc_to_lsf(const float lpc[10], double lsf[10])
{
  unsigned i, k, count = 0;
  double last, w, step = 3.14159265358979323846 / 4096.0;
  double found[12];
  if (!lpc || !lsf)return -1;
  for (i = 0; i < 10; i++)if (!isfinite(lpc[i]) || fabs(lpc[i]) >= 4.0)return -1;
  for (k = 0; k < 2; k++) {
    last = cats_spx__lsf_eval(lpc, step * 0.5, (int)k);
    for (i = 1; i <= 4096; i++) {
      double v = cats_spx__lsf_eval(lpc, step * ((double)i + 0.5), (int)k);
      if ((last > 0 && v < 0) || (last < 0 && v > 0)) {
        double lo = step * ((double)i - 0.5), hi = step * ((double)i + 0.5);
        double vlo = last;
        unsigned it;
        for (it = 0; it < 22; it++) {
          double mid = (lo + hi) * 0.5;
          double vm = cats_spx__lsf_eval(lpc, mid, (int)k);
          if ((vlo > 0) == (vm > 0)) {
            lo = mid;
            vlo = vm;
          } else hi = mid;
        }
        w = (lo + hi) * 0.5;
        if (w > 0.000001 && w < 3.14159265358979323846 - 0.000001) {
          if (count >= 12)return -1;
          found[count++] = w;
        }
      }
      last = v;
    }
  }
  if (count != 10)return -1;
  for (i = 0; i < 10; i++) {
    unsigned j;
    double min = 100.0;
    unsigned idx = 0;
    for (j = 0; j < count; j++)if (found[j] < min) {
        min = found[j];
        idx = j;
      }
    lsf[i] = min;
    found[idx] = 100.0;
    if (i && lsf[i] - lsf[i - 1] < 0.005)return -1;
  }
  return 0;
}

/* The NB low bitrate 18-bit LSP VQ layout is 6+6+6: 10-D first
 * codebook, then two independent 5-D refinements.  This searches all
 * first-stage candidates and optimizes both residual VQs under spacing
 * weights, rather than holding the LSP bits at zero. */
static inline int cats_speex_nb_lsp_vq(const double lsf[10], unsigned *packed)
{
  unsigned base, half, j, i, chosen[3] = {0, 0, 0};
  double weight[10], best = 1e300;
  if (!lsf || !packed)return -1;
  for (i = 0; i < 10; i++) {
    double gap = i == 0 ? lsf[0] : lsf[i] - lsf[i - 1];
    double next = i == 9 ? 3.14159265358979323846 - lsf[9] : lsf[i + 1] - lsf[i];
    if (!isfinite(lsf[i]) || lsf[i] < 0.0 || lsf[i] > 3.14159265358979323846 || gap <= 0.0 || next <= 0.0)return -1;
    weight[i] = 1.0 / (0.04 + (gap < next ? gap : next));
  }
  for (base = 0; base < 64; base++) {
    unsigned index[2] = {0, 0};
    double err = 0.0;
    for (half = 0; half < 2; half++) {
      const int8_t *book = half ? cats_spx__cdbk_nb_high1 : cats_spx__cdbk_nb_low1;
      double least = 1e300;
      for (j = 0; j < 64; j++) {
        double d = 0.0;
        for (i = 0; i < 5; i++) {
          unsigned pos = half * 5u+i;
          double reconstruction = 0.25 * (pos + 1u) + cats_spx__cdbk_nb[base * 10u+pos] / 256.0 + book[j * 5u+i] / 512.0;
          double difference = (lsf[pos] - reconstruction) * weight[pos];
          d += difference * difference;
        }
        if (d < least) {
          least = d;
          index[half] = j;
        }
      }
      err += least;
    }
    if (err < best) {
      best = err;
      chosen[0] = base;
      chosen[1] = index[0];
      chosen[2] = index[1];
    }
  }
  *packed = (chosen[0] << 12) | (chosen[1] << 6) | chosen[2];
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_LSP_VQ_H_P1 */

#ifndef CATS_SPEEX_H_P13
#define CATS_SPEEX_H_P13

/* ---- end cats_native_speex_lsp_vq.h ---- */

/* v728: genuine Speex NB 2.15 kbps CELP *mode 1* packet writer (43 bits).
 * Parameters are standard Speex quantizer indices, not PCM samples.
 * The 18-bit LSP VQ index is caller-supplied. The v729 PCM helper below
 * estimates it using LPC->LSF and 3-stage 6+6+6 reference VQ codebooks.
 * This mode remains a narrowband low-quality vocoder (not full Speex).
 * Decoder may freely choose any matching standard implementation. */
static inline void cats_speex__bits_put(uint8_t *packet, unsigned *at,
                                        unsigned value, unsigned nbits)
{
  unsigned i;
  for (i = 0; i < nbits; i++) {
    unsigned at_bit = *at + i;
    packet[at_bit >> 3] |= (uint8_t)(((value >> (nbits - 1u-i)) & 1u) << (7u-(at_bit & 7u)));
  }
  *at += nbits;
}

static inline int cats_speex_nb_mode1_encode_packet(unsigned lsp18,
    unsigned pitch_lag, unsigned pitch_gain, unsigned exc_gain, unsigned sub_gains,
    uint8_t packet[6])
{
  unsigned bit = 0u, i;
  if (!packet || lsp18 > 262143u || pitch_lag < 17u || pitch_lag > 144u ||
      pitch_gain > 15u || exc_gain > 31u || sub_gains > 15u)return CATS_SPEEX_INVALID;
  memset(packet, 0, 6u);
  cats_speex__bits_put(packet, &bit, 0u, 1u); /* narrowband frame */
  cats_speex__bits_put(packet, &bit, 1u, 4u); /* mode 1, 43 bits total */
  cats_speex__bits_put(packet, &bit, lsp18, 18u);
  cats_speex__bits_put(packet, &bit, pitch_lag - 17u, 7u);
  cats_speex__bits_put(packet, &bit, pitch_gain, 4u);
  cats_speex__bits_put(packet, &bit, exc_gain, 5u);
  for (i = 0; i < 4u; i++)cats_speex__bits_put(packet, &bit, (sub_gains >> (3u-i)) & 1u, 1u);
  return bit == 43u ? CATS_SPEEX_OK : CATS_SPEEX_INVALID;
}

/* Shared Mode-1 PCM analysis/packet writer. Kept separate from Ogg muxing
 * so a final partial frame can be padded yet granule-trimmed correctly. */
static inline int cats_speex_nb1_encode_pcm_packet(const int16_t frame[160],
    uint8_t packet[6], size_t *packet_bytes)
{
  double energy = 0.0, rms, g;
  float lpc[10];
  unsigned lag = 0, level = 0, lsp18 = 0, j;
  if (!frame || !packet || !packet_bytes)return CATS_SPEEX_INVALID;
  *packet_bytes = 0;
  for (j = 0; j < 160u; j++)energy += (double)frame[j] * (double)frame[j];
  if (energy == 0.0) {
    memset(packet, 0, 6u);
    *packet_bytes = 1u;
    return 0;
  }
  rms = sqrt(energy / 160.0);
  g = 3.5 * log(rms * 0.20 + 1e-8);
  if (g < 0.0)g = 0.0;
  if (g > 31.0)g = 31.0;
  level = (unsigned)(g + 0.5);
  if (cats_speex_celp_nb_analyze(frame, lpc, &lag))return CATS_SPEEX_INVALID;
  if (lag < 17u || lag > 144u)lag = 40u;
  {
    double lsf[10];
    if (cats_speex_nb_lpc_to_lsf(lpc, lsf) == 0)
      (void)cats_speex_nb_lsp_vq(lsf, &lsp18);
  }
  if (cats_speex_nb_mode1_encode_packet(lsp18, lag, 8u, level, 15u, packet))
    return CATS_SPEEX_INVALID;
  *packet_bytes = 6u;
  return 0;
}
#endif /* CATS_SPEEX_H_P13 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

/* ---- inlined from cats_native_speex_lsp_vq.h ---- */
/* dependency provided above: cats_native_speex_lsp_vq.h */

/* ---- end cats_native_speex_lsp_vq.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P2
#define CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P2

  /* Native 18-bit Speex low-bitrate LSP reconstruction. The standard
   * decoder performs monotone LSP margin enforcement after dequantization. */
  static inline void cats_speex_nb1__lsf(unsigned packed, double out[10])
  {
    unsigned b = (packed >> 12) & 63u, l = (packed >> 6) & 63u, h = packed & 63u, i;
    const double pi = 3.14159265358979323846, margin = 0.05;
    for (i = 0; i < 10u; i++) {
      int v = (int)cats_spx__cdbk_nb[b * 10u+i];
      int d = (int)(i < 5u ? cats_spx__cdbk_nb_low1[l * 5u+i] : cats_spx__cdbk_nb_high1[h * 5u+i - 5u]);
      out[i] = 0.25 * (i + 1u) + (double)v / 256.0 + (double)d / 512.0;
    }
    if (out[0] < margin)out[0] = margin;
    for (i = 1; i < 10u; i++)if (out[i] < out[i - 1u] + margin)out[i] = out[i - 1u] + margin;
    if (out[9] > pi - margin) {
      out[9] = pi - margin;
      for (i = 9; i > 0u; i--)if (out[i - 1u] > out[i] - margin)out[i - 1u] = out[i] - margin;
    }
  }

  /* Derive 10-pole LPC synthesis polynomial from alternating LSP roots.
   * A(z) = ((1+z^-1)P(z)+(1-z^-1)Q(z))/2, with five pairs per branch. */
  static inline void cats_speex_nb1__lsp_to_lpc(const double w[10], double a[10])
  {
    double p[11] = {1}, q[11] = {1};
    unsigned i, j;
    for (i = 0; i < 5; i++) {
      const double cp = -2.0 * cos(w[2u * i]), cq = -2.0 * cos(w[2u * i + 1u]);
      for (j = 2u * (i + 1u); j > 0u; j--) {
        p[j] = (j > 1u ? p[j - 2u] : 0.0) + cp * p[j - 1u] + p[j];
        q[j] = (j > 1u ? q[j - 2u] : 0.0) + cq * q[j - 1u] + q[j];
      }
    }
    for (i = 1; i <= 10u; i++) {
      double term = (p[i] + q[i] + p[i - 1u] - q[i - 1u]) * 0.5;
      a[i - 1u] = term;
    }
  }
#endif /* CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P2 */

#ifndef CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P4
#define CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P4

  static inline void cats_speex_nb1__lsp_interp(const double *old, const double *now,
      double *freq, unsigned sub)
  {
    const double margin = 0.05, pi = 3.14159265358979323846;
    unsigned j;
    double a = (sub + 1.0) * 0.25;
    for (j = 0; j < 10; j++)freq[j] = old[j] * (1.0 - a) + now[j] * a;
    if (freq[0] < margin)freq[0] = margin;
    if (freq[9] > pi - margin)freq[9] = pi - margin;
    for (j = 1; j < 9; j++) {
      if (freq[j] < freq[j - 1] + margin)freq[j] = freq[j - 1] + margin;
      if (freq[j] > freq[j + 1] - margin)freq[j] = 0.5 * (freq[j] + freq[j + 1] - margin);
    }
  }
#endif /* CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P4 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

/* ---- inlined from cats_native_speex_nb1_native_decode.h ---- */
/* dependency provided above: cats_native_speex_nb1_native_decode.h */

/* ---- end cats_native_speex_nb1_native_decode.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB8_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB8_NATIVE_H_P1
  static const int8_t cats_spx__exc_20_32[640] = {
    12, 32, 25, 46, 36, 33, 9, 14, -3, 6, 1, -8, 0, -10, -5, -7, -7, -7, -5, -5,
    31, -27, 24, -32, -4, 10, -11, 21, -3, 19, 23, -9, 22, 24, -10, -1, -10, -13, -7, -11,
    42, -33, 31, 19, -8, 0, -10, -16, 1, -21, -17, 10, -8, 14, 8, 4, 11, -2, 5, -2,
    -33, 11, -16, 33, 11, -4, 9, -4, 11, 2, 6, -5, 8, -5, 11, -4, -6, 26, -36, -16,
    0, 4, -2, -8, 12, 6, -1, 34, -46, -22, 9, 9, 21, 9, 5, -66, -5, 26, 2, 10,
    13, 2, 19, 9, 12, -81, 3, 13, 13, 0, -14, 22, -35, 6, -7, -4, 6, -6, 10, -6,
    -31, 38, -33, 0, -10, -11, 5, -12, 12, -17, 5, 0, -6, 13, -9, 10, 8, 25, 33, 2,
    -12, 8, -6, 10, -2, 21, 7, 17, 43, 5, 11, -7, -9, -20, -36, -20, -23, -4, -4, -3,
    27, -9, -9, -49, -39, -38, -11, -9, 6, 5, 23, 25, 5, 3, 3, 4, 1, 2, -3, -1,
    87, 39, 17, -21, -9, -19, -9, -15, -13, -14, -17, -11, -10, -11, -8, -6, -1, -3, -3, -1,
    -54, -34, -27, -8, -11, -4, -5, 0, 0, 4, 8, 6, 9, 7, 9, 7, 6, 5, 5, 5,
    48, 10, 19, -10, 12, -1, 9, -3, 2, 5, -3, 2, -2, -2, 0, -2, -26, 6, 9, -7,
    -16, -9, 2, 7, 7, -5, -43, 11, 22, -11, -9, 34, 37, -15, -13, -6, 1, -1, 1, 1,
    -64, 56, 52, -11, -27, 5, 4, 3, 1, 2, 1, 3, -1, -4, -4, -10, -7, -4, -4, 2,
    -1, -7, -7, -12, -10, -15, -9, -5, -5, -11, -16, -13, 6, 16, 4, -13, -16, -10, -4, 2,
    -47, -13, 25, 47, 19, -14, -20, -8, -17, 0, -3, -13, 1, 6, -17, -14, 15, 1, 10, 6,
    -24, 0, -10, 19, -69, -8, 14, 49, 17, -5, 33, -29, 3, -4, 0, 2, -8, 5, -6, 2,
    120, -56, -12, -47, 23, -9, 6, -5, 1, 2, -5, 1, -10, 4, -1, -1, 4, -1, 0, -3,
    30, -52, -67, 30, 22, 11, -1, -4, 3, 0, 7, 2, 0, 1, -10, -4, -8, -13, 5, 1,
    1, -1, 5, 13, -9, -3, -10, -62, 22, 48, -4, -6, 2, 3, 5, 1, 1, 4, 1, 13,
    3, -20, 10, -9, 13, -2, -4, 9, -20, 44, -1, 20, -32, -67, 19, 0, 28, 11, 8, 2,
    -11, 15, -19, -53, 31, 2, 34, 10, 6, -4, -58, 8, 10, 13, 14, 1, 12, 2, 0, 0,
    -128, 37, -8, 44, -9, 26, -3, 18, 2, 6, 11, -1, 9, 1, 5, 3, 0, 1, 1, 2,
    12, 3, -2, -3, 7, 25, 9, 18, -6, -37, 3, -8, -16, 3, -10, -7, 17, -34, -44, 11,
    17, -15, -3, -16, -1, -13, 11, -46, -65, -2, 8, 13, 2, 4, 4, 5, 15, 5, 9, 6,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    -9, 19, -12, 12, -28, 38, 29, -1, 12, 2, 5, 23, -10, 3, 4, -15, 21, -4, 3, 3,
    6, 17, -9, -4, -8, -20, 26, 5, -10, 6, 1, -19, 18, -15, -12, 47, -6, -2, -7, -9,
    -1, -17, -2, -2, -14, 30, -14, 2, -7, -4, -1, -12, 11, -25, 16, -3, -12, 11, -7, 7,
    -17, 1, 19, -28, 31, -7, -10, 7, -10, 3, 12, 5, -16, 6, 24, 41, -29, -54, 0, 1,
    7, -1, 5, -6, 13, 10, -4, -8, 8, -9, -27, -53, -38, -1, 10, 19, 17, 16, 12, 12,
    0, 3, -7, -4, 13, 12, -31, -14, 6, -5, 3, 5, 17, 43, 50, 25, 10, 1, -6, -2,
  };

  /* 79-bit Speex NB Mode 8: 5-bit mode, 18-bit LSP VQ, 7-bit pitch,
   * 4-bit forced gain, 5-bit frame excitation gain, 8x5-bit split VQ.
   * The bitstream is standard, but this independent fast encoder uses
   * analysis-by-synthesis approximations rather than libspeex's perceptual
   * weighting and innovation search. It is a 3.95-kbps narrowband subset. */
  typedef struct cats_speex_nb8_encoder {
    double history[10];
    double old_lsf[10], old_lpc[10];
    double excitation_history[144]; /* previous decoded excitation for pitch search */
    unsigned frames;
    unsigned adaptive_pitch; /* 0=legacy, 1=joint gain, 2=lag +/-3, 3=lag +/-6 */
    double last_residual_error; /* diagnostic SSE of last non-silent analysis frame */
  } cats_speex_nb8_encoder;
#endif /* CATS_NATIVE_SPEEX_NB8_NATIVE_H_P1 */

#ifndef CATS_NATIVE_SPEEX_NB8_NATIVE_H_P3
#define CATS_NATIVE_SPEEX_NB8_NATIVE_H_P3

  static inline void cats_speex_nb8_encoder_init(cats_speex_nb8_encoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB8_NATIVE_H_P3 */

#ifndef CATS_NATIVE_SPEEX_NB8_NATIVE_H_P6
#define CATS_NATIVE_SPEEX_NB8_NATIVE_H_P6

  /* Compose a standards-compliant 79-bit Mode 8 packet (padding bit zero).
   * Caller's LSP index and codebook indices are already quantized. */
  static inline int cats_speex_nb8_encode_indices(unsigned lsp18,
      unsigned lag, unsigned pitch_gain, unsigned level, const uint8_t codebook[8],
      uint8_t packet[10])
  {
    unsigned i, bit = 0u;
    if (!codebook || !packet || lsp18 > 262143u || lag < 17u || lag > 144u || pitch_gain > 15u || level > 31u)return -1;
    for (i = 0; i < 8; i++)if (codebook[i] > 31u)return -1;
    memset(packet, 0, 10);
    cats_speex__bits_put(packet, &bit, 0u, 1u);
    cats_speex__bits_put(packet, &bit, 8u, 4u);
    cats_speex__bits_put(packet, &bit, lsp18, 18u);
    cats_speex__bits_put(packet, &bit, lag - 17u, 7u);
    cats_speex__bits_put(packet, &bit, pitch_gain, 4u);
    cats_speex__bits_put(packet, &bit, level, 5u);
    for (i = 0; i < 8; i++)cats_speex__bits_put(packet, &bit, codebook[i], 5u);
    return bit == 79u ? 0 : -1;
  }

  /* Encode 160 8-kHz mono signed-16-bit samples. A DTX packet is one byte.
   * Quantize the LPC residual with the actual Mode 8 32x20 innovation VQ.
   * The excitation gain is searched over the standard exp(q/3.5) table.
   * This is a lossy low-rate codec, not a transparent or full-quality CELP. */
  static inline int cats_speex_nb8_encode_packet(cats_speex_nb8_encoder *enc,
      const int16_t pcm[160], uint8_t packet[10], size_t *bytes)
  {
    cats_speex_nb8_encoder stage;
    double x[160], lsf[10], interp[10], lp[10], target[160];
    float lpc[10];
    uint8_t best[8] = {0};
    unsigned packed = 0, lag = 40u;
    unsigned i, j, sub, q, chosen_level = 0;
    double best_err = 1e300;
    if (!enc || !pcm || !packet || !bytes)return -1;
    *bytes = 0u;
    stage = *enc;
    for (i = 0; i < 160; i++)x[i] = (double)pcm[i];
    for (i = 0; i < 160; i++)if (pcm[i])break;
    if (i == 160u) {
      uint8_t z[10] = {0};
      memcpy(packet, z, 1u);
      *bytes = 1u;
      stage.last_residual_error = 0.0;
      stage.frames++;
      *enc = stage;
      return 0;
    }
    if (cats_speex_celp_nb_analyze(pcm, lpc, &lag))return -1;
    if (cats_speex_nb_lpc_to_lsf(lpc, lsf) != 0 ||
        cats_speex_nb_lsp_vq(lsf, &packed) != 0)packed = 0u;
    cats_speex_nb1__lsf(packed, lsf);
    if (!stage.frames)memcpy(stage.old_lsf, lsf, sizeof(lsf));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(stage.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lp);
      for (i = 0; i < 40; i++) {
        unsigned idx = sub * 40u+i;
        double residual = x[idx];
        for (j = 0; j < 10; j++)residual += stage.old_lpc[j] * stage.history[j];
        target[idx] = residual;
        for (j = 9; j > 0; j--)stage.history[j] = stage.history[j - 1];
        stage.history[0] = x[idx];
      }
      memcpy(stage.old_lpc, lp, sizeof(lp));
    }
    memcpy(stage.old_lsf, lsf, sizeof(lsf));
    if (!stage.adaptive_pitch) {
      for (q = 0; q < 32; q++) {
        double gain = exp((double)q / 3.5) / 32.0, ss = 0.;
        uint8_t indexes[8];
        for (sub = 0; sub < 8; sub++) {
          unsigned selected = 0;
          double min_err = 1e300;
          for (i = 0; i < 32; i++) {
            double err = 0.;
            for (j = 0; j < 20; j++) {
              double d = target[sub * 20u+j] - gain * (double)cats_spx__exc_20_32[i * 20u+j];
              err += d * d;
            }
            if (err < min_err) {
              min_err = err;
              selected = i;
            }
          }
          indexes[sub] = (uint8_t)selected;
          ss += min_err;
        }
        if (ss < best_err) {
          best_err = ss;
          chosen_level = q;
          memcpy(best, indexes, sizeof(best));
        }
      }
      if (cats_speex_nb8_encode_indices(packed, lag, 0u, chosen_level, best, packet))return -1;
    } else {
      /* Jointly select the 4-bit adaptive pitch gain, 5-bit excitation gain
       * and the eight 5-bit innovation vectors.  Each trial synthesizes decoded
       * excitation, so gain search measures the *reconstructed* residual rather
       * than an encoder-only predictor.  The internal history is updated only
       * with the chosen codewords, preserving decoder/encoder synchronisation.
       * This is a constrained CELP search, not libspeex perceptual weighting. */
      {
        double best_history[144];
        unsigned chosen_pg = 0u;
        unsigned pg, lag_candidate, lag_low = lag, lag_high = lag, chosen_lag = lag;
        /* In mode 2, examine neighbouring legal lags with the same decoded
         * excitation synthesis used for pitch-gain/innovation search.  The
         * open-loop lag remains a candidate, so the first-frame residual SSE
         * cannot worsen merely from expanding the search space. */
        if (stage.adaptive_pitch >= 2u) {
          const unsigned radius = stage.adaptive_pitch == 3u ? 6u : 3u;
          lag_low = lag > 17u+radius ? lag - radius : 17u;
          lag_high = lag < 144u-radius ? lag + radius : 144u;
        }
        for (lag_candidate = lag_low; lag_candidate <= lag_high; lag_candidate++)
          for (pg = 0; pg <= 15u; pg++)for (q = 0; q < 32u; q++) {
              const double g = (double)pg / 15.0;
              const double gain = exp((double)q / 3.5) / 32.0;
              double hist[144], score = 0.;
              uint8_t trial[8];
              memcpy(hist, stage.excitation_history, sizeof(hist));
              for (sub = 0; sub < 8u; sub++) {
                unsigned cb, selected = 0u;
                double minimal = 1e300, selected_exc[20];
                for (cb = 0; cb < 32u; cb++) {
                  double trial_exc[20], err = 0.;
                  for (j = 0; j < 20u; j++) {
                    const double past = j < lag_candidate ? hist[144u-lag_candidate + j] : trial_exc[j - lag_candidate];
                    const double v = g * past + gain * (double)cats_spx__exc_20_32[cb * 20u+j];
                    const double d = target[sub * 20u+j] - v;
                    trial_exc[j] = v;
                    err += d * d;
                  }
                  if (err < minimal) {
                    minimal = err;
                    selected = cb;
                    memcpy(selected_exc, trial_exc, sizeof(selected_exc));
                  }
                }
                score += minimal;
                trial[sub] = (uint8_t)selected;
                memmove(hist, hist + 20u, 124u * sizeof(double));
                memcpy(hist + 124u, selected_exc, sizeof(selected_exc));
                if (score >= best_err)break;
              }
              if (sub == 8u && score < best_err) {
                best_err = score;
                chosen_level = q;
                chosen_pg = pg;
                chosen_lag = lag_candidate;
                memcpy(best, trial, sizeof(best));
                memcpy(best_history, hist, sizeof(best_history));
              }
            }
        if (best_err >= 1e299)return -1;
        memcpy(stage.excitation_history, best_history, sizeof(best_history));
        if (cats_speex_nb8_encode_indices(packed, chosen_lag, chosen_pg, chosen_level, best, packet))return -1;
      }
    } /* adaptive_pitch */
    stage.last_residual_error = best_err;
    *bytes = 10u;
    stage.frames++;
    *enc = stage;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB8_NATIVE_H_P6 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <string.h>

/* ---- inlined from cats_native_speex_nb8_native.h ---- */
/* dependency provided above: cats_native_speex_nb8_native.h */

/* ---- end cats_native_speex_nb8_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB2_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB2_NATIVE_H_P1
  static const int8_t cats_spx2_exc[160] = {
    22, 39, 14, 44, 11, 35, -2, 23, -4, 6, 46, -28, 13, -27, -23, 12,
    4, 20, -5, 9, 37, -18, -23, 23, 0, 9, -6, -20, 4, -1, -17, -5,
    -4, 17, 0, 1, 9, -2, 1, 2, 2, -12, 8, -25, 39, 15, 9, 16,
    -55, -11, 9, 11, 5, 10, -2, -60, 8, 13, -6, 11, -16, 27, -47, -12,
    11, 1, 16, -7, 9, -3, -29, 9, -14, 25, -19, 34, 36, 12, 40, -10,
    -3, -24, -14, -37, -21, -35, -2, -36, 3, -6, 67, 28, 6, -17, -3, -12,
    -16, -15, -17, -7, -59, -36, -13, 1, 7, 1, 2, 10, 2, 11, 13, 10,
    8, -2, 7, 3, 5, 4, 2, 2, -3, -8, 4, -5, 6, 7, -42, 15,
    35, -2, -46, 38, 28, -20, -9, 1, 7, -3, 0, -2, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, -15, -28, 52, 32, 5, -5, -17, -20, -10, -1,
  };

  static const int8_t cats_spx2_gain[128] = {
    -32, -32, -32, 0, -31, -58, -16, 22, -41, -24, -43, 14, -56, -22, -55, 29,
    -13, 33, -41, 47, -4, -39, -9, 29, -41, 15, -12, 38, -8, -15, -12, 31,
    1, 2, -44, 40, -22, -66, -42, 27, -38, 28, -23, 38, -21, 14, -37, 31,
    0, 21, -50, 52, -53, -71, -27, 33, -37, -1, -19, 25, -19, -5, -28, 22,
    6, 65, -44, 74, -33, -48, -33, 9, -40, 57, -14, 58, -17, 4, -45, 32,
    -31, 38, -33, 36, -23, 28, -40, 39, -43, 29, -12, 46, -34, 13, -23, 28,
    -16, 15, -27, 34, -14, -82, -15, 43, -31, 25, -32, 29, -21, 5, -5, 38,
    -47, -63, -51, 33, -46, 12, 3, 47, -28, -17, -29, 11, -10, 14, -40, 38,
  };

  /* 119 active bits in 15 bytes; the low padding bit is ignored. */
  typedef struct cats_speex_nb2_encoder {
    double old_lsf[10], old_lpc[10], history[10], excitation[160];
    unsigned frames;
  } cats_speex_nb2_encoder;
#endif /* CATS_NATIVE_SPEEX_NB2_NATIVE_H_P1 */

#ifndef CATS_NATIVE_SPEEX_NB2_NATIVE_H_P3
#define CATS_NATIVE_SPEEX_NB2_NATIVE_H_P3

  static inline void cats_speex_nb2_encoder_init(cats_speex_nb2_encoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB2_NATIVE_H_P3 */

#ifndef CATS_NATIVE_SPEEX_NB2_NATIVE_H_P5
#define CATS_NATIVE_SPEEX_NB2_NATIVE_H_P5

  /* Standard 3-tap pitch predictor, using pre-subframe excitation history.
   * During one subframe, Speex repeats the previous pitch cycle rather than
   * using future/partially reconstructed excitation samples. */
  static inline void cats_speex_nb2_pitch(const double hist[160],
                                          unsigned lag, unsigned gain_index, double predicted[40])
  {
    unsigned j, t;
    for (j = 0; j < 40; j++) {
      double sum = 0.;
      for (t = 0; t < 3; t++) {
        unsigned pp = lag + 1u-t;
        unsigned pos;
        if (j >= pp + lag)continue;
        pos = j < pp ? 160u+j - pp : 160u+j - pp - lag;
        sum += ((double)cats_spx2_gain[gain_index * 4u+2u-t] / 64. + 0.5) * hist[pos];
      }
      predicted[j] = sum;
    }
  }

  static inline int cats_speex_nb2_encode_indices(unsigned lsp18,
      unsigned lag, unsigned level, const uint8_t pg[4], const uint8_t cb[16],
      uint8_t packet[15])
  {
    unsigned pos = 0, s, k;
    if (!pg || !cb || !packet || lsp18 > 262143u || lag < 17u || lag > 144u || level > 31u)return -1;
    for (s = 0; s < 4; s++)if (pg[s] > 31u)return -1;
    for (k = 0; k < 16; k++)if (cb[k] > 15u)return -1;
    memset(packet, 0, 15u);
    cats_speex__bits_put(packet, &pos, 0u, 1u);
    cats_speex__bits_put(packet, &pos, 2u, 4u);
    cats_speex__bits_put(packet, &pos, lsp18, 18u);
    cats_speex__bits_put(packet, &pos, lag - 17u, 7u);
    cats_speex__bits_put(packet, &pos, level, 5u);
    for (s = 0; s < 4; s++) {
      cats_speex__bits_put(packet, &pos, pg[s], 5u);
      for (k = 0; k < 4; k++)cats_speex__bits_put(packet, &pos, cb[s * 4u+k], 4u);
    }
    return pos == 119u ? 0 : -1;
  }

  /* Inner greedy innovation VQ, one subframe. Hist holds the reconstructed
   * past 160 excitation samples; no source PCM values are kept in the model. */
  static inline double cats_speex_nb2_choose(const double target[40],
      double hist[160], unsigned lag, unsigned pg, double gain, uint8_t indices[4])
  {
    double pitch[40], error = 0.;
    unsigned b, c, j;
    cats_speex_nb2_pitch(hist, lag, pg, pitch);
    for (b = 0; b < 4; b++) {
      unsigned winner = 0;
      double best = 1e300;
      for (c = 0; c < 16; c++) {
        double err = 0.;
        for (j = 0; j < 10; j++) {
          double v = pitch[b * 10u+j] + gain * (double)cats_spx2_exc[c * 10u+j];
          double d = target[b * 10u+j] - v;
          err += d * d;
        }
        if (err < best) {
          best = err;
          winner = c;
        }
      }
      indices[b] = (uint8_t)winner;
      error += best;
    }
    memmove(hist, hist + 40, 120u * sizeof(double));
    for (j = 0; j < 40; j++)hist[120u+j] = pitch[j] + gain * (double)cats_spx2_exc[indices[j / 10u] * 10u+j % 10u];
    return error;
  }

  /* PCM16, 8kHz, 160 mono samples. Produces one standard 15-byte NB2
   * packet, or 1-byte DTX for exact digital silence. Transactional state.
   * Search: 32 frame-gain candidates, 32 pitch-gain codewords/subframe,
   * and 16 innovation vectors for each 10-sample subvector. */
  static inline int cats_speex_nb2_encode_packet(cats_speex_nb2_encoder *s,
      const int16_t pcm[160], uint8_t packet[15], size_t *bytes)
  {
    cats_speex_nb2_encoder next;
    double x[160], lsf[10], interp[10], lp[10], target[160];
    float lpc[10];
    uint8_t best_pg[4] = {0}, best_cb[16] = {0};
    unsigned packed = 0, lag = 40, i, j, sub, q, best_q = 0u;
    double besterr = 1e300, besthist[160];
    uint8_t tmp_packet[15];
    if (!s || !pcm || !packet || !bytes)return -1;
    next = *s;
    for (i = 0; i < 160; i++) {
      x[i] = (double)pcm[i];
      if (pcm[i])break;
    }
    if (i == 160u) {
      tmp_packet[0] = 0;
      next.frames++;
      memcpy(packet, tmp_packet, 1);
      *bytes = 1;
      *s = next;
      return 0;
    }
    for (i = 0; i < 160; i++)x[i] = (double)pcm[i];
    if (cats_speex_celp_nb_analyze(pcm, lpc, &lag))return -1;
    if (cats_speex_nb_lpc_to_lsf(lpc, lsf) != 0 || cats_speex_nb_lsp_vq(lsf, &packed) != 0)packed = 0;
    cats_speex_nb1__lsf(packed, lsf);
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lp);
      for (i = 0; i < 40; i++) {
        unsigned index = sub * 40u+i;
        double residual = x[index];
        for (j = 0; j < 10; j++)residual += next.old_lpc[j] * next.history[j];
        target[index] = residual;
        for (j = 9; j > 0; j--)next.history[j] = next.history[j - 1];
        next.history[0] = x[index];
      }
      memcpy(next.old_lpc, lp, sizeof(lp));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    for (q = 0; q < 32; q++) {
      uint8_t pg[4] = {0}, cb[16] = {0};
      double hist[160], err = 0.;
      double gain = exp((double)q / 3.5) / 32.0;
      memcpy(hist, next.excitation, sizeof(hist));
      for (sub = 0; sub < 4; sub++) {
        unsigned g, id = 0;
        double minerr = 1e300, chosen[160] = {0};
        uint8_t idx[4] = {0}, pick[4] = {0};
        for (g = 0; g < 32; g++) {
          double trialhist[160], trialerr;
          memcpy(trialhist, hist, sizeof(trialhist));
          trialerr = cats_speex_nb2_choose(target + sub * 40u, trialhist, lag, g, gain, idx);
          if (trialerr < minerr) {
            id = g;
            minerr = trialerr;
            memcpy(pick, idx, sizeof(pick));
            memcpy(chosen, trialhist, sizeof(chosen));
          }
        }
        err += minerr;
        pg[sub] = (uint8_t)id;
        memcpy(cb + sub * 4u, pick, sizeof(pick));
        memcpy(hist, chosen, sizeof(hist));
        if (err >= besterr)break;
      }
      if (sub == 4u && err < besterr) {
        besterr = err;
        best_q = q;
        memcpy(best_pg, pg, sizeof(pg));
        memcpy(best_cb, cb, sizeof(cb));
        memcpy(besthist, hist, sizeof(besthist));
      }
    }
    if (besterr >= 1e299)return -1;
    if (cats_speex_nb2_encode_indices(packed, lag, best_q, best_pg, best_cb, tmp_packet))return -1;
    memcpy(next.excitation, besthist, sizeof(besthist));
    next.frames++;
    memcpy(packet, tmp_packet, 15);
    *bytes = 15;
    *s = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB2_NATIVE_H_P5 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

/* ---- inlined from cats_native_speex_nb2_native.h ---- */
/* dependency provided above: cats_native_speex_nb2_native.h */

/* ---- end cats_native_speex_nb2_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB3_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB3_NATIVE_H_P1
  static const int8_t cats_spx3_exc[320] = {
    7, 17, 17, 27, 25, 22, 12, 4, -3, 0, 28, -36, 39, -24, -15, 3, -9, 15, -5, 10,
    31, -28, 11, 31, -21, 9, -11, -11, -2, -7, -25, 14, -22, 31, 4, -14, 19, -12, 14, -5,
    4, -7, 4, -5, 9, 0, -2, 42, -47, -16, 1, 8, 0, 9, 23, -57, 0, 28, -11, 6,
    -31, 55, -45, 3, -5, 4, 2, -2, 4, -7, -3, 6, -2, 7, -3, 12, 5, 8, 54, -10,
    8, -7, -8, -24, -25, -27, -14, -5, 8, 5, 44, 23, 5, -9, -11, -11, -13, -9, -12, -8,
    -29, -8, -22, 6, -15, 3, -12, -1, -5, -3, 34, -1, 29, -16, 17, -4, 12, 2, 1, 4,
    -2, -4, 2, -1, 11, -3, -52, 28, 30, -9, -32, 25, 44, -20, -24, 4, 6, -1, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -25, -10, 22, 29, 13, -13, -22, -13, -4, 0,
    -4, -16, 10, 15, -36, -24, 28, 25, -1, -3, 66, -33, -11, -15, 6, 0, 3, 4, -2, 5,
    24, -20, -47, 29, 19, -2, -4, -1, 0, -1, -2, 3, 1, 8, -11, 5, 5, -57, 28, 28,
    0, -16, 4, -4, 12, -6, -1, 2, -20, 61, -9, 24, -22, -42, 29, 6, 17, 8, 4, 2,
    -65, 15, 8, 10, 5, 6, 5, 3, 2, -2, -3, 5, -9, 4, -5, 23, 13, 23, -3, -63,
    3, -5, -4, -6, 0, -3, 23, -36, -46, 9, 5, 5, 8, 4, 9, -5, 1, -3, 10, 1,
    -6, 10, -11, 24, -47, 31, 22, -12, 14, -10, 6, 11, -7, -7, 7, -31, 51, -12, -6, 7,
    6, -17, 9, -11, -20, 52, -19, 3, -6, -6, -8, -5, 23, -41, 37, 1, -21, 10, -14, 8,
    7, 5, -15, -15, 23, 39, -26, -33, 7, 2, -32, -30, -21, -8, 4, 12, 17, 15, 14, 11
  };

  static const double cats_spx3_subgain[2] = {0.70469, 1.05127};

  typedef struct cats_speex_nb3_encoder {
    double old_lsf[10], old_lpc[10], history[10], excitation[160];
    unsigned frames;
  } cats_speex_nb3_encoder;
#endif /* CATS_NATIVE_SPEEX_NB3_NATIVE_H_P1 */

#ifndef CATS_NATIVE_SPEEX_NB3_NATIVE_H_P3
#define CATS_NATIVE_SPEEX_NB3_NATIVE_H_P3

  static inline void cats_speex_nb3_encoder_init(cats_speex_nb3_encoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB3_NATIVE_H_P3 */

#ifndef CATS_NATIVE_SPEEX_NB3_NATIVE_H_P5
#define CATS_NATIVE_SPEEX_NB3_NATIVE_H_P5

  /* Standard 160-bit syntax. No 7-bit frame-level lag field exists in NB3.
   * Subframe 33-bit layout: lag(7), 3-tap VQ(5), gain(1), 4*innovation(5). */
  static inline int cats_speex_nb3_encode_indices(unsigned lsp18, unsigned level,
      const uint8_t lag[4], const uint8_t pg[4], const uint8_t sg[4],
      const uint8_t cb[16], uint8_t packet[20])
  {
    unsigned bit = 0, i, j;
    if (!lag || !pg || !sg || !cb || !packet || lsp18 > 262143u || level > 31u)return -1;
    for (i = 0; i < 4; i++)if (lag[i] > 127u || pg[i] > 31u || sg[i] > 1u)return -1;
    for (i = 0; i < 16; i++)if (cb[i] > 31u)return -1;
    memset(packet, 0, 20u);
    cats_speex__bits_put(packet, &bit, 0u, 1u);
    cats_speex__bits_put(packet, &bit, 3u, 4u);
    cats_speex__bits_put(packet, &bit, lsp18, 18u);
    cats_speex__bits_put(packet, &bit, level, 5u);
    for (i = 0; i < 4; i++) {
      cats_speex__bits_put(packet, &bit, lag[i], 7u);
      cats_speex__bits_put(packet, &bit, pg[i], 5u);
      cats_speex__bits_put(packet, &bit, sg[i], 1u);
      for (j = 0; j < 4; j++)cats_speex__bits_put(packet, &bit, cb[i * 4u+j], 5u);
    }
    return bit == 160u ? 0 : -1;
  }

  /* Greedy 3-tap pitch + 4x10-dimensional split VQ, 1-bit gain correction.
   * Search the two best (lag,pitch gain) pairs, each with 2 gain scalings.
   * `hist` is a rolling 160-sample *quantized* excitation history.
   * Never needs external libspeex to encode or decode. */
  static inline double cats_speex_nb3_subframe(const double target[40],
      double hist[160], double base, uint8_t *out_lag, uint8_t *out_pg,
      uint8_t *out_sg, uint8_t cb[4])
  {
    unsigned lag, g, i, b, v, trial, chosen_lag[2] = {17, 17}, chosen_pg[2] = {0, 0};
    double first = 1e300, second = 1e300, besterr = 1e300, besthist[160] = {0};
    uint8_t bestcb[4] = {0};
    unsigned best_lag = 17, best_pg = 0, best_sg = 0;
    for (lag = 40; lag <= 144; lag++) {
      double tmp[40];
      for (g = 0; g < 32; g++) {
        double err = 0;
        cats_speex_nb2_pitch(hist, lag, g, tmp);
        for (i = 0; i < 40; i++) {
          double d = target[i] - tmp[i];
          err += d * d;
        }
        if (err < first) {
          second = first;
          chosen_lag[1] = chosen_lag[0];
          chosen_pg[1] = chosen_pg[0];
          first = err;
          chosen_lag[0] = lag;
          chosen_pg[0] = g;
        } else if (err < second) {
          second = err;
          chosen_lag[1] = lag;
          chosen_pg[1] = g;
        }
      }
    }
    for (trial = 0; trial < 2; trial++) {
      double pitch[40];
      cats_speex_nb2_pitch(hist, chosen_lag[trial], chosen_pg[trial], pitch);
      for (g = 0; g < 2; g++) {
        double gain = base * cats_spx3_subgain[g], cur[160], err = 0.;
        uint8_t chosen[4];
        memcpy(cur, hist, 160u * sizeof(double));
        for (b = 0; b < 4; b++) {
          double lowerr = 1e300;
          unsigned winner = 0;
          for (v = 0; v < 32; v++) {
            double e = 0.;
            for (i = 0; i < 10; i++) {
              double d = target[10u * b + i] - pitch[10u * b + i] - gain * cats_spx3_exc[v * 10u+i];
              e += d * d;
            }
            if (e < lowerr) {
              lowerr = e;
              winner = v;
            }
          }
          chosen[b] = (uint8_t)winner;
          err += lowerr;
        }
        if (err < besterr) {
          besterr = err;
          best_lag = chosen_lag[trial];
          best_pg = chosen_pg[trial];
          best_sg = g;
          memcpy(bestcb, chosen, 4);
          memmove(cur, cur + 40, 120u * sizeof(double));
          for (i = 0; i < 40; i++)cur[120u+i] = pitch[i] + gain * cats_spx3_exc[chosen[i / 10u] * 10u+i % 10u];
          memcpy(besthist, cur, sizeof(besthist));
        }
      }
    }
    memcpy(hist, besthist, sizeof(besthist));
    memcpy(cb, bestcb, 4);
    *out_lag = (uint8_t)(best_lag - 17u);
    *out_pg = (uint8_t)best_pg;
    *out_sg = (uint8_t)best_sg;
    return besterr;
  }

  static inline int cats_speex_nb3_encode_packet(cats_speex_nb3_encoder *s,
      const int16_t pcm[160], uint8_t packet[20], size_t *bytes)
  {
    cats_speex_nb3_encoder next;
    double x[160], lsf[10], interp[10], lp[10], target[160];
    double besterr = 1e300, besthist[160] = {0};
    float lpc[10];
    unsigned packed = 0, ol_lag = 40, i, j, sub, q, bestq = 0;
    uint8_t lag[4], pg[4], sg[4], cb[16], blag[4], bpg[4], bsg[4], bcb[16], tmp[20];
    if (!s || !pcm || !packet || !bytes)return -1;
    next = *s;
    for (i = 0; i < 160; i++)if (pcm[i])break;
    if (i == 160) {
      tmp[0] = 0;
      next.frames++;
      packet[0] = 0;
      *bytes = 1;
      *s = next;
      return 0;
    }
    for (i = 0; i < 160; i++)x[i] = pcm[i];
    if (cats_speex_celp_nb_analyze(pcm, lpc, &ol_lag))return -1;
    if (cats_speex_nb_lpc_to_lsf(lpc, lsf) || cats_speex_nb_lsp_vq(lsf, &packed))packed = 0;
    cats_speex_nb1__lsf(packed, lsf);
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lp);
      for (i = 0; i < 40; i++) {
        unsigned at = sub * 40u+i;
        double residue = x[at];
        for (j = 0; j < 10; j++)residue += next.old_lpc[j] * next.history[j];
        target[at] = residue;
        for (j = 9; j > 0; j--)next.history[j] = next.history[j - 1];
        next.history[0] = x[at];
      }
      memcpy(next.old_lpc, lp, sizeof(lp));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    /* Exhaustive 32-level frame gain search (slow reference implementation).
     * Unlike libspeex this does not perform perceptually weighted analysis. */
    for (q = 0; q < 32; q++) {
      double hist[160], err = 0, base = exp((double)q / 3.5) / 32.0;
      memcpy(hist, next.excitation, sizeof(hist));
      for (sub = 0; sub < 4; sub++) {
        double e = cats_speex_nb3_subframe(target + 40u * sub, hist, base,
                                           lag + sub, pg + sub, sg + sub, cb + 4u * sub);
        err += e;
        if (err >= besterr)break;
      }
      if (sub == 4u && err < besterr) {
        besterr = err;
        bestq = q;
        memcpy(blag, lag, sizeof(lag));
        memcpy(bpg, pg, sizeof(pg));
        memcpy(bsg, sg, sizeof(sg));
        memcpy(bcb, cb, sizeof(cb));
        memcpy(besthist, hist, sizeof(hist));
      }
    }
    if (besterr >= 1e299 || cats_speex_nb3_encode_indices(packed, bestq,
        blag, bpg, bsg, bcb, tmp))return -1;
    memcpy(next.excitation, besthist, sizeof(besthist));
    next.frames++;
    memcpy(packet, tmp, 20);
    *bytes = 20;
    *s = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB3_NATIVE_H_P5 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

/* ---- inlined from cats_native_speex_nb2_native.h ---- */
/* dependency provided above: cats_native_speex_nb2_native.h */

/* ---- end cats_native_speex_nb2_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB4_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB4_NATIVE_H_P1
  static const int8_t cats_spx4_exc[1024] = {
    -14, 9, 13, -32, 2, -10, 31, -10, -8, -8, 6, -4, -1, 10, -64, 23, 6, 20, 13, 6,
    8, -22, 16, 34, 7, 42, -49, -28, 5, 26, 4, -15, 41, 34, 41, 32, 33, 24, 23, 14,
    8, 40, 34, 4, -24, -41, -19, -15, 13, -13, 33, -54, 24, 27, -44, 33, 27, -15, -15, 24,
    -19, 14, -36, 14, -9, 24, -12, -4, 37, -5, 16, -34, 5, 10, 33, -15, -54, -16, 12, 25,
    12, 1, 2, 0, 3, -1, -4, -4, 11, 2, -56, 54, 27, -20, 13, -6, -46, -41, -33, -11,
    -5, 7, 12, 14, -14, -5, 8, 20, 6, 3, 4, -8, -5, -42, 11, 8, -14, 25, -2, 2,
    13, 11, -22, 39, -9, 9, 5, -45, -9, 7, -9, 12, -7, 34, -17, -102, 7, 2, -42, 18,
    35, -9, -34, 11, -5, -2, 3, 22, 46, -52, -25, -9, -94, 8, 11, -5, -5, -5, 4, -7,
    -35, -7, 54, 5, -32, 3, 24, -9, -22, 8, 65, 37, -1, -12, -23, -6, -9, -28, 55, -33,
    14, -3, 2, 18, -60, 41, -17, 8, -16, 17, -11, 0, -11, 29, -28, 37, 9, -53, 33, -14,
    -9, 7, -25, -7, -11, 26, -32, -8, 24, -21, 22, -19, 19, -10, 29, -14, 0, 0, 0, 0,
    0, 0, 0, 0, -5, -52, 10, 41, 6, -30, -4, 16, 32, 22, -27, -22, 32, -3, -28, -3,
    3, -35, 6, 17, 23, 21, 8, 2, 4, -45, -17, 14, 23, -4, -31, -11, -3, 14, 1, 19,
    -11, 2, 61, -8, 9, -12, 7, -10, 12, -3, -24, 99, -48, 23, 50, -37, -5, -23, 0, 8,
    -14, 35, -64, -5, 46, -25, 13, -1, -49, -19, -15, 9, 34, 50, 25, 11, -6, -9, -16, -20,
    -32, -33, -32, -27, 10, -8, 12, -15, 56, -14, -32, 33, 3, -9, 1, 65, -9, -9, -10, -2,
    -6, -23, 9, 17, 3, -28, 13, -32, 4, -2, -10, 4, -16, 76, 12, -52, 6, 13, 33, -6,
    4, -14, -9, -3, 1, -15, -16, 28, 1, -15, 11, 16, 9, 4, -21, -37, -40, -6, 22, 12,
    -15, -23, -14, -17, -16, -9, -10, -9, 13, -39, 41, 5, -9, 16, -38, 25, 46, -47, 4, 49,
    -14, 17, -2, 6, 18, 5, -6, -33, -22, 44, 50, -2, 1, 3, -6, 7, 7, -3, -21, 38,
    -18, 34, -14, -41, 60, -13, 6, 16, -24, 35, 19, -13, -36, 24, 3, -17, -14, -10, 36, 44,
    -44, -29, -3, 3, -54, -8, 12, 55, 26, 4, -2, -5, 2, -11, 22, -23, 2, 22, 1, -25,
    -39, 66, -49, 21, -8, -2, 10, -14, -60, 25, 6, 10, 27, -25, 16, 5, -2, -9, 26, -13,
    -20, 58, -2, 7, 52, -9, 2, 5, -4, -15, 23, -1, -38, 23, 8, 27, -6, 0, -27, -7,
    39, -10, -14, 26, 11, -45, -12, 9, -5, 34, 4, -35, 10, 43, -22, -11, 56, -7, 20, 1,
    10, 1, -26, 9, 94, 11, -27, -14, -13, 1, -11, 0, 14, -5, -6, -10, -4, -15, -8, -41,
    21, -5, 1, -28, -8, 22, -9, 33, -23, -4, -4, -12, 39, 4, -7, 3, -60, 80, 8, -17,
    2, -6, 12, -5, 1, 9, 15, 27, 31, 30, 27, 23, 61, 47, 26, 10, -5, -8, -12, -13,
    5, -18, 25, -15, -4, -15, -11, 12, -2, -2, -16, -2, -6, 24, 12, 11, -4, 9, 1, -9,
    14, -45, 57, 12, 20, -35, 26, 11, -64, 32, -10, -10, 42, -4, -9, -16, 32, 24, 7, 10,
    52, -11, -57, 29, 0, 8, 0, -6, 17, -17, -56, -40, 7, 20, 18, 12, -6, 16, 5, 7,
    -1, 9, 1, 10, 29, 12, 16, 13, -2, 23, 7, 9, -3, -4, -5, 18, -64, 13, 55, -25,
    9, -9, 24, 14, -25, 15, -11, -40, -30, 37, 1, -19, 22, -5, -31, 13, -2, 0, 7, -4,
    16, -67, 12, 66, -36, 24, -8, 18, -15, -23, 19, 0, -45, -7, 4, 3, -13, 13, 35, 5,
    13, 33, 10, 27, 23, 0, -7, -11, 43, -74, 36, -12, 2, 5, -8, 6, -33, 11, -16, -14,
    -5, -7, -3, 17, -34, 27, -16, 11, -9, 15, 33, -31, 8, -16, 7, -6, -7, 63, -55, -17,
    11, -1, 20, -46, 34, -30, 6, 9, 19, 28, -9, 5, -24, -8, -23, -2, 31, -19, -16, -5,
    -15, -18, 0, 26, 18, 37, -5, -15, -2, 17, 5, -27, 21, -33, 44, 12, -27, -9, 17, 11,
    25, -21, -31, -7, 13, 33, -8, -25, -7, 7, -10, 4, -6, -9, 48, -82, -23, -8, 6, 11,
    -23, 3, -3, 49, -29, 25, 31, 4, 14, 16, 9, -4, -18, 10, -26, 3, 5, -44, -9, 9,
    -47, -55, 15, 9, 28, 1, 4, -3, 46, 6, -6, -38, -29, -31, -15, -6, 3, 0, 14, -6,
    8, -54, -50, 33, -5, 1, -14, 33, -48, 26, -4, -5, -3, -5, -3, -5, -28, -22, 77, 55,
    -1, 2, 10, 10, -9, -14, -66, -49, 11, -36, -6, -20, 10, -10, 16, 12, 4, -1, -16, 45,
    -44, -50, 31, -2, 25, 42, 23, -32, -22, 0, 11, 20, -40, -35, -40, -36, -32, -26, -21, -13,
    52, -22, 6, -24, -20, 17, -5, -8, 36, -25, -11, 21, -26, 6, 34, -8, 7, 20, -3, 5,
    -25, -8, 18, -5, -9, -4, 1, -9, 20, 20, 39, 48, -24, 9, 5, -65, 22, 29, 4, 3,
    -43, -11, 32, -6, 9, 19, -27, -10, -47, -14, 24, 10, -7, -36, -7, -1, -4, -5, -5, 16,
    53, 25, -26, -29, -4, -12, 45, -58, -34, 33, -5, 2, -1, 27, -48, 31, -15, 22, -5, 4,
    7, 7, -25, -3, 11, -22, 16, -12, 8, -3, 7, -11, 45, 14, -73, -19, 56, -46, 24, -20,
    28, -12, -2, -1, -36, -3, -33, 19, -6, 7, 2, -15, 5, -31, -45, 8, 35, 13, 20, 0,
    -9, 48, -13, -43, -3, -13, 2, -5, 72, -68, -27, 2, 1, -2, -7, 5, 36, 33, -40, -12,
    -4, -5, 23, 19
  };

  static const double cats_spx4_subgain[2] = {0.70469, 1.05127};

  typedef struct cats_speex_nb4_encoder {
    double old_lsf[10], old_lpc[10], history[10], excitation[160];
    unsigned frames;
  } cats_speex_nb4_encoder;
#endif /* CATS_NATIVE_SPEEX_NB4_NATIVE_H_P1 */

#ifndef CATS_NATIVE_SPEEX_NB4_NATIVE_H_P3
#define CATS_NATIVE_SPEEX_NB4_NATIVE_H_P3

  static inline void cats_speex_nb4_encoder_init(cats_speex_nb4_encoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB4_NATIVE_H_P3 */

#ifndef CATS_NATIVE_SPEEX_NB4_NATIVE_H_P5
#define CATS_NATIVE_SPEEX_NB4_NATIVE_H_P5

  /* Standard 220-bit syntax. No 7-bit frame-level lag field exists in NB4.
   * Subframe 33-bit layout: lag(7), 3-tap VQ(5), gain(1), 4*innovation(5). */
  static inline int cats_speex_nb4_encode_indices(unsigned lsp18, unsigned level,
      const uint8_t lag[4], const uint8_t pg[4], const uint8_t sg[4],
      const uint8_t cb[20], uint8_t packet[28])
  {
    unsigned bit = 0, i, j;
    if (!lag || !pg || !sg || !cb || !packet || lsp18 > 262143u || level > 31u)return -1;
    for (i = 0; i < 4; i++)if (lag[i] > 127u || pg[i] > 31u || sg[i] > 1u)return -1;
    for (i = 0; i < 20; i++)if (cb[i] > 127u)return -1;
    memset(packet, 0, 28u);
    cats_speex__bits_put(packet, &bit, 0u, 1u);
    cats_speex__bits_put(packet, &bit, 4u, 4u);
    cats_speex__bits_put(packet, &bit, lsp18, 18u);
    cats_speex__bits_put(packet, &bit, level, 5u);
    for (i = 0; i < 4; i++) {
      cats_speex__bits_put(packet, &bit, lag[i], 7u);
      cats_speex__bits_put(packet, &bit, pg[i], 5u);
      cats_speex__bits_put(packet, &bit, sg[i], 1u);
      for (j = 0; j < 5; j++)cats_speex__bits_put(packet, &bit, cb[i * 5u+j], 7u);
    }
    return bit == 220u ? 0 : -1;
  }

  /* Greedy 3-tap pitch + 5x8-dimensional split VQ, 1-bit gain correction.
   * Search the two best (lag,pitch gain) pairs, each with 2 gain scalings.
   * `hist` is a rolling 160-sample *quantized* excitation history.
   * Never needs external libspeex to encode or decode. */
  static inline double cats_speex_nb4_subframe(const double target[40],
      double hist[160], double base, uint8_t *out_lag, uint8_t *out_pg,
      uint8_t *out_sg, uint8_t cb[5])
  {
    unsigned lag, g, i, b, v, trial, chosen_lag[2] = {17, 17}, chosen_pg[2] = {0, 0};
    double first = 1e300, second = 1e300, besterr = 1e300, besthist[160] = {0};
    uint8_t bestcb[5] = {0};
    unsigned best_lag = 17, best_pg = 0, best_sg = 0;
    for (lag = 40; lag <= 144; lag++) {
      double tmp[40];
      for (g = 0; g < 32; g++) {
        double err = 0;
        cats_speex_nb2_pitch(hist, lag, g, tmp);
        for (i = 0; i < 40; i++) {
          double d = target[i] - tmp[i];
          err += d * d;
        }
        if (err < first) {
          second = first;
          chosen_lag[1] = chosen_lag[0];
          chosen_pg[1] = chosen_pg[0];
          first = err;
          chosen_lag[0] = lag;
          chosen_pg[0] = g;
        } else if (err < second) {
          second = err;
          chosen_lag[1] = lag;
          chosen_pg[1] = g;
        }
      }
    }
    for (trial = 0; trial < 2; trial++) {
      double pitch[40];
      cats_speex_nb2_pitch(hist, chosen_lag[trial], chosen_pg[trial], pitch);
      for (g = 0; g < 2; g++) {
        double gain = base * cats_spx4_subgain[g], cur[160], err = 0.;
        uint8_t chosen[5];
        memcpy(cur, hist, 160u * sizeof(double));
        for (b = 0; b < 5; b++) {
          double lowerr = 1e300;
          unsigned winner = 0;
          for (v = 0; v < 128; v++) {
            double e = 0.;
            for (i = 0; i < 8; i++) {
              double d = target[8u * b + i] - pitch[8u * b + i] - gain * cats_spx4_exc[v * 8u+i];
              e += d * d;
            }
            if (e < lowerr) {
              lowerr = e;
              winner = v;
            }
          }
          chosen[b] = (uint8_t)winner;
          err += lowerr;
        }
        if (err < besterr) {
          besterr = err;
          best_lag = chosen_lag[trial];
          best_pg = chosen_pg[trial];
          best_sg = g;
          memcpy(bestcb, chosen, 5);
          memmove(cur, cur + 40, 120u * sizeof(double));
          for (i = 0; i < 40; i++)cur[120u+i] = pitch[i] + gain * cats_spx4_exc[chosen[i / 8u] * 8u+i % 8u];
          memcpy(besthist, cur, sizeof(besthist));
        }
      }
    }
    memcpy(hist, besthist, sizeof(besthist));
    memcpy(cb, bestcb, sizeof(bestcb));
    *out_lag = (uint8_t)(best_lag - 17u);
    *out_pg = (uint8_t)best_pg;
    *out_sg = (uint8_t)best_sg;
    return besterr;
  }

  static inline int cats_speex_nb4_encode_packet(cats_speex_nb4_encoder *s,
      const int16_t pcm[160], uint8_t packet[28], size_t *bytes)
  {
    cats_speex_nb4_encoder next;
    double x[160], lsf[10], interp[10], lp[10], target[160];
    double besterr = 1e300, besthist[160] = {0};
    float lpc[10];
    unsigned packed = 0, ol_lag = 40, i, j, sub, q, bestq = 0;
    uint8_t lag[4], pg[4], sg[4], cb[20], blag[4], bpg[4], bsg[4], bcb[20], tmp[28];
    if (!s || !pcm || !packet || !bytes)return -1;
    next = *s;
    for (i = 0; i < 160; i++)if (pcm[i])break;
    if (i == 160) {
      tmp[0] = 0;
      next.frames++;
      packet[0] = 0;
      *bytes = 1;
      *s = next;
      return 0;
    }
    for (i = 0; i < 160; i++)x[i] = pcm[i];
    if (cats_speex_celp_nb_analyze(pcm, lpc, &ol_lag))return -1;
    if (cats_speex_nb_lpc_to_lsf(lpc, lsf) || cats_speex_nb_lsp_vq(lsf, &packed))packed = 0;
    cats_speex_nb1__lsf(packed, lsf);
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lp);
      for (i = 0; i < 40; i++) {
        unsigned at = sub * 40u+i;
        double residue = x[at];
        for (j = 0; j < 10; j++)residue += next.old_lpc[j] * next.history[j];
        target[at] = residue;
        for (j = 9; j > 0; j--)next.history[j] = next.history[j - 1];
        next.history[0] = x[at];
      }
      memcpy(next.old_lpc, lp, sizeof(lp));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    /* Exhaustive 32-level frame gain search (slow reference implementation).
     * Unlike libspeex this does not perform perceptually weighted analysis. */
    for (q = 0; q < 32; q++) {
      double hist[160], err = 0, base = exp((double)q / 3.5) / 32.0;
      memcpy(hist, next.excitation, sizeof(hist));
      for (sub = 0; sub < 4; sub++) {
        double e = cats_speex_nb4_subframe(target + 40u * sub, hist, base,
                                           lag + sub, pg + sub, sg + sub, cb + 5u * sub);
        err += e;
        if (err >= besterr)break;
      }
      if (sub == 4u && err < besterr) {
        besterr = err;
        bestq = q;
        memcpy(blag, lag, sizeof(lag));
        memcpy(bpg, pg, sizeof(pg));
        memcpy(bsg, sg, sizeof(sg));
        memcpy(bcb, cb, sizeof(cb));
        memcpy(besthist, hist, sizeof(hist));
      }
    }
    if (besterr >= 1e299 || cats_speex_nb4_encode_indices(packed, bestq,
        blag, bpg, bsg, bcb, tmp))return -1;
    memcpy(next.excitation, besthist, sizeof(besthist));
    next.frames++;
    memcpy(packet, tmp, 28);
    *bytes = 28;
    *s = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB4_NATIVE_H_P5 */

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_SPEEX_H_P24
#define CATS_SPEEX_H_P24

/* v744: incremental, no-allocation native Speex narrowband CELP PCM writer.
 * PCM may be submitted in arbitrarily-sized chunks; the current 160-sample
 * frame and encoder predictor state are retained, not the entire recording.
 * The Ogg stream is standard and uses the same packet encoders as
 * cats_speex_encode. A short final frame is zero-padded but Ogg EOS carries
 * its exact count. 8kHz mono modes 1/2/3/4/8 only; no WB/UWB or PLC.
 * The sink is synchronous. On sink failure, this instance becomes unusable
 * (partial output cannot be rolled back). Each instance is used once. */
typedef struct cats_speex_pcm_stream {
  cats_speex_ogg_writer ogg;
  cats_speex_nb2_encoder nb2;
  cats_speex_nb3_encoder nb3;
  cats_speex_nb4_encoder nb4;
  cats_speex_nb8_encoder nb8;
  int16_t pending[160];
  unsigned mode, buffered, opened, finished, broken;
} cats_speex_pcm_stream;

static inline int cats_speex_pcm_stream_open(cats_speex_pcm_stream *s,
    unsigned mode, uint32_t serial, cats_speex_page_sink sink, void *user)
{
  int rc;
  if (!s || !sink || (mode != 1u && mode != 2u && mode != 3u && mode != 4u && mode != 8u))
    return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  s->mode = mode;
  cats_speex_nb2_encoder_init(&s->nb2);
  cats_speex_nb3_encoder_init(&s->nb3);
  cats_speex_nb4_encoder_init(&s->nb4);
  cats_speex_nb8_encoder_init(&s->nb8);
  rc = cats_speex_ogg_writer_open(&s->ogg, 8000u, serial, sink, user);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->opened = 1u;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_pcm_stream__frame(cats_speex_pcm_stream *s,
    const int16_t pcm[160], unsigned valid)
{
  uint8_t packet[28];
  size_t n = 0u;
  int rc;
  if (s->ogg.packets >= UINT32_MAX - 2u)return CATS_SPEEX_UNSUPPORTED;
  switch (s->mode) {
  case 1u:
    rc = cats_speex_nb1_encode_pcm_packet(pcm, packet, &n);
    break;
  case 2u:
    rc = cats_speex_nb2_encode_packet(&s->nb2, pcm, packet, &n);
    break;
  case 3u:
    rc = cats_speex_nb3_encode_packet(&s->nb3, pcm, packet, &n);
    break;
  case 4u:
    rc = cats_speex_nb4_encode_packet(&s->nb4, pcm, packet, &n);
    break;
  case 8u:
    rc = cats_speex_nb8_encode_packet(&s->nb8, pcm, packet, &n);
    break;
  default:
    return CATS_SPEEX_INVALID;
  }
  if (rc)return CATS_SPEEX_INVALID;
  return cats_speex_ogg_writer_write(&s->ogg, packet, n, valid);
}

static inline int cats_speex_pcm_stream_push(cats_speex_pcm_stream *s,
    const int16_t *pcm, size_t frames)
{
  size_t at = 0u;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || (!pcm && frames))
    return CATS_SPEEX_INVALID;
  /* Reject an overflow before emitting more pages or changing CELP state. */
  if (frames > SIZE_MAX - s->buffered - 159u ||
      (frames + s->buffered + 159u) / 160u > UINT32_MAX - 2u-s->ogg.packets)
    return CATS_SPEEX_UNSUPPORTED;
  while (at < frames) {
    size_t take = 160u-s->buffered;
    if (take > frames - at)take = frames - at;
    memcpy(s->pending + s->buffered, pcm + at, take * sizeof(int16_t));
    s->buffered += (unsigned)take;
    at += take;
    if (s->buffered == 160u) {
      rc = cats_speex_pcm_stream__frame(s, s->pending, 160u);
      if (rc) {
        s->broken = 1u;
        return rc;
      }
      s->buffered = 0u;
    }
  }
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P24 */

#ifndef CATS_SPEEX_H_P26
#define CATS_SPEEX_H_P26

static inline int cats_speex_pcm_stream_finish(cats_speex_pcm_stream *s,
    cats_speex_info *info)
{
  int rc;
  if (!s || !s->opened || s->finished || s->broken ||
      (!s->ogg.packets && !s->buffered))return CATS_SPEEX_INVALID;
  if (s->buffered) {
    unsigned valid = s->buffered;
    memset(s->pending + valid, 0, (160u-valid)*sizeof(int16_t));
    rc = cats_speex_pcm_stream__frame(s, s->pending, valid);
    if (rc) {
      s->broken = 1u;
      return rc;
    }
    s->buffered = 0u;
  }
  rc = cats_speex_ogg_writer_finish(&s->ogg, info);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->finished = 1u;
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P26 */
#include <math.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_RATE_STREAM_H_P1
#define CATS_NATIVE_SPEEX_RATE_STREAM_H_P1

typedef struct cats_speex_rate_stream {
  cats_speex_pcm_stream encoder;
  int16_t history[1024];
  uint64_t received, emitted;
  unsigned rate, half, opened, finished, broken;
} cats_speex_rate_stream;

static inline int cats_speex_rate_stream_open(cats_speex_rate_stream *s,
    unsigned input_rate, unsigned mode, uint32_t serial,
    cats_speex_page_sink sink, void *user)
{
  int rc;
  if (!s || !sink || input_rate < 8000u || input_rate > 192000u ||
      (mode != 1u && mode != 2u && mode != 3u && mode != 4u && mode != 8u))
    return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  s->rate = input_rate;
  s->half = 12u * ((input_rate + 7999u) / 8000u);
  rc = cats_speex_pcm_stream_open(&s->encoder, mode, serial, sink, user);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->opened = 1u;
  return CATS_SPEEX_OK;
}

/* Returns 1 for a produced 8-kHz sample, 0 if future source is required,
 * negative on invalid state or compressed sink/codec error. */
static inline int cats_speex_rate_stream__emit(cats_speex_rate_stream *s, int eos)
{
  const double pi = 3.1415926535897932384626433832795;
  uint64_t phase = s->emitted * (uint64_t)s->rate, base = phase / 8000u;
  unsigned half = s->half;
  double fraction = (double)(phase % 8000u) / 8000.0;
  double cutoff = 0.46 * 8000.0 / (double)s->rate;
  double total = 0.0, sum = 0.0, value;
  int off;
  int16_t pcm;
  int rc;
  if (!s->received || base >= s->received)return 0;
  if (!eos && base + half >= s->received)return 0;
  if (s->rate == 8000u) {
    pcm = s->history[(unsigned)(base & 1023u)];
  } else {
    for (off = -(int)half; off <= (int)half; off++) {
      double d = fraction - (double)off, w;
      int64_t ix = (int64_t)base + (int64_t)off;
      if (fabs(d) > half)continue;
      w = d == 0.0 ? 2.0 * cutoff : sin(2.0 * pi * cutoff * d) / (pi * d);
      w *= 0.5 + 0.5 * cos(pi * d / (double)half);
      if (ix < 0)ix = 0;
      if ((uint64_t)ix >= s->received)ix = (int64_t)s->received - 1;
      /* Half <=288 with 192kHz source; ring holds 1024 frames. */
      total += w * (double)s->history[(unsigned)((uint64_t)ix & 1023u)];
      sum += w;
    }
    if (!(sum > 0.0) || !isfinite(sum))return CATS_SPEEX_INVALID;
    value = total / sum;
    if (value > 32767.0)value = 32767.0;
    if (value < -32768.0)value = -32768.0;
    pcm = (int16_t)(value >= 0.0 ? value + 0.5 : value - 0.5);
  }
  rc = cats_speex_pcm_stream_push(&s->encoder, &pcm, 1u);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->emitted++;
  return 1;
}

static inline int cats_speex_rate_stream_push_s16(cats_speex_rate_stream *s,
    const int16_t *pcm, size_t frames)
{
  size_t i;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || (!pcm && frames))
    return CATS_SPEEX_INVALID;
  /* The underlying Ogg writer has a 65535-packet limit (20-ms frames). */
  if (s->received > (UINT64_C(65535) * 160u * s->rate) / 8000u ||
      frames > (UINT64_C(65535) * 160u * s->rate) / 8000u-s->received)
    return CATS_SPEEX_UNSUPPORTED;
  for (i = 0; i < frames; i++) {
    s->history[(unsigned)(s->received & 1023u)] = pcm[i];
    s->received++;
    do {
      rc = cats_speex_rate_stream__emit(s, 0);
      if (rc < 0)return rc;
    } while (rc > 0);
  }
  return CATS_SPEEX_OK;
}

static inline int cats_speex_rate_stream_finish(cats_speex_rate_stream *s,
    cats_speex_info *info)
{
  uint64_t target;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || !s->received)
    return CATS_SPEEX_INVALID;
  target = (s->received * 8000u+s->rate / 2u) / s->rate;
  if (!target || target > (uint64_t)65535u * 160u)return CATS_SPEEX_UNSUPPORTED;
  while (s->emitted < target) {
    rc = cats_speex_rate_stream__emit(s, 1);
    if (rc <= 0) {
      s->broken = 1u;
      return rc < 0 ? rc : CATS_SPEEX_INVALID;
    }
  }
  rc = cats_speex_pcm_stream_finish(&s->encoder, info);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->finished = 1u;
  return CATS_SPEEX_OK;
}
#endif /* CATS_NATIVE_SPEEX_RATE_STREAM_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_speex_rate_stream.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#include <math.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB_LOWBAND_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_WB_LOWBAND_NATIVE_H_P1
static inline unsigned cats_speex_wb__nb_bits(unsigned mode)
{
  switch (mode) {
  case 1u:
    return 43u;
  case 2u:
    return 119u;
  case 3u:
    return 160u;
  case 4u:
    return 220u;
  case 8u:
    return 79u;
  default:
    return 0u;
  }
}

/* NB packet has a length-specific number of active bits; append a 1-bit WB
 * flag and a 3-bit *zero* highband submode without carrying NB pad bits.
 * The highband mode-0 header is 4 bits: 1000 (MSB first). */
static inline int cats_speex_wb__packet(const uint8_t *nb, size_t nb_bytes,
                                        unsigned mode, unsigned layers, uint8_t out[32], size_t *out_bytes)
{
  unsigned i, bits, used = 0u;
  if (!nb || !out || !out_bytes || !nb_bytes || layers < 1u || layers > 2u)
    return CATS_SPEEX_INVALID;
  bits = ((nb[0] >> 3u) & 15u) == 0u ? 5u : cats_speex_wb__nb_bits(mode);
  if (!bits || nb_bytes != (size_t)((bits + 7u) / 8u) ||
      (nb[0] & 0x80u) || (((nb[0] >> 3u) & 15u) != 0u && ((nb[0] >> 3u) & 15u) != mode))
    return CATS_SPEEX_INVALID;
  memset(out, 0, 32);
  for (i = 0; i < bits; i++)cats_speex__bits_put(out, &used,
      (nb[i >> 3u] >> (7u-(i & 7u))) & 1u, 1u);
  for (i = 0; i < layers; i++) {
    cats_speex__bits_put(out, &used, 1u, 1u); /* highband layer */
    cats_speex__bits_put(out, &used, 0u, 3u); /* highband submode 0 */
  }
  *out_bytes = (used + 7u) / 8u;
  return CATS_SPEEX_OK;
}
#endif /* CATS_NATIVE_SPEEX_WB_LOWBAND_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_QMF_NATIVE_H_P2
#define CATS_NATIVE_SPEEX_QMF_NATIVE_H_P2

/* Each call consumes one 20ms low band (160 or 320 samples), and produces
 * twice as many 16-bit samples. The state is continuous across packets.
 * The caller must not alias input and output (unlike the reference decoder's
 * in-place case); this avoids an extra full-frame scratch allocation.
 */
static const float cats_speex_qmf__h0[64] = {
  3.596189e-05f, -0.0001123515f, -0.0001104587f, 0.0002790277f,
  0.0002298438f, -0.0005953563f, -0.0003823631f, 0.00113826f,
  0.0005308539f, -0.001986177f, -0.0006243724f, 0.003235877f,
  0.0005743159f, -0.004989147f, -0.0002584767f, 0.007367171f,
  -0.0004857935f, -0.01050689f, 0.001894714f, 0.01459396f,
  -0.004313674f, -0.01994365f, 0.00828756f, 0.02716055f,
  -0.01485397f, -0.03764973f, 0.026447f, 0.05543245f,
  -0.05095487f, -0.09779096f, 0.1382363f, 0.4600981f,
  0.4600981f, 0.1382363f, -0.09779096f, -0.05095487f,
  0.05543245f, 0.026447f, -0.03764973f, -0.01485397f,
  0.02716055f, 0.00828756f, -0.01994365f, -0.004313674f,
  0.01459396f, 0.001894714f, -0.01050689f, -0.0004857935f,
  0.007367171f, -0.0002584767f, -0.004989147f, 0.0005743159f,
  0.003235877f, -0.0006243724f, -0.001986177f, 0.0005308539f,
  0.00113826f, -0.0003823631f, -0.0005953563f, 0.0002298438f,
  0.0002790277f, -0.0001104587f, -0.0001123515f, 3.596189e-05f
};

/* Decompose a 16/32 kHz PCM signal into low/high 8/16 kHz subbands.
 * This does not quantize or transmit Speex WB highband CELP yet. The highband
 * output is a real (nonzero) signal that can drive subsequent CELP stages.
 * Fixed 64-tap prototype and QMF spectral mirror, with 63-sample history.
 */
typedef struct cats_speex_qmf_analysis {
  float history[63];
} cats_speex_qmf_analysis;

static inline void cats_speex_qmf_analysis_init(cats_speex_qmf_analysis *s)
{
  if (s)memset(s, 0, sizeof(*s));
}

static inline int cats_speex_qmf_analyze(
  cats_speex_qmf_analysis *s, const int16_t *pcm, unsigned count,
  float *low, float *high)
{
  float work[703];
  unsigned i, k;
  if (!s || !pcm || !low || !high || (count != 320u && count != 640u))return -1;
  for (i = 0; i < 63u; i++)work[i] = s->history[i];
  for (i = 0; i < count; i++)work[63u+i] = (float)pcm[i];
  for (i = 0; i < count / 2u; i++) {
    double lo = 0.0, hi = 0.0;
    for (k = 0u; k < 64u; k++) {
      double v = work[2u * i + k];
      lo += cats_speex_qmf__h0[k] * v;
      hi += (k & 1u ? -1.0 : 1.0) * cats_speex_qmf__h0[63u-k] * v;
    }
    low[i] = (float)lo;
    high[i] = (float)hi;
  }
  for (i = 0; i < 63u; i++)s->history[i] = work[count + i];
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_QMF_NATIVE_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_speex_qmf_native.h ---- */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB_LOWBAND_DECODE_H_P2
#define CATS_NATIVE_SPEEX_WB_LOWBAND_DECODE_H_P2

static inline unsigned cats_speex_lowband__bit(
  const uint8_t *data, unsigned at)
{
  return (data[at >> 3u] >> (7u-(at & 7u))) & 1u;
}
#endif /* CATS_NATIVE_SPEEX_WB_LOWBAND_DECODE_H_P2 */

#ifndef CATS_NATIVE_SPEEX_WB_LOWBAND_DECODE_H_P4
#define CATS_NATIVE_SPEEX_WB_LOWBAND_DECODE_H_P4

/* WB highband Mode 1 consists of four header bits, 12 LSP bits and
 * 4x5 folding gains. This reader intentionally extracts ONLY the NB CELP;
 * it does not claim to decode or reconstruct Mode-1 high frequencies. */
static inline int cats_speex_wb1__extract_low(
  const uint8_t *data, size_t size, unsigned mode, uint8_t nb[28], size_t *nb_bytes)
{
  unsigned bits = cats_speex_wb__nb_bits(mode), needed, i;
  if (!data || !nb || !nb_bytes || !bits || size > 40u)return CATS_SPEEX_INVALID;
  needed = bits + 36u;
  if (size != (needed + 7u) / 8u || data[0] & 0x80u ||
      ((data[0] >> 3u) & 15u) != mode ||
      cats_speex_lowband__bit(data, bits) != 1u ||
      cats_speex_lowband__bit(data, bits + 1u) != 0u ||
      cats_speex_lowband__bit(data, bits + 2u) != 0u ||
      cats_speex_lowband__bit(data, bits + 3u) != 1u)return CATS_SPEEX_UNSUPPORTED;
  for (i = needed; i < size * 8u; i++)
    if (cats_speex_lowband__bit(data, i))return CATS_SPEEX_CORRUPT;
  memset(nb, 0, 28u);
  for (i = 0u; i < bits; i++)if (cats_speex_lowband__bit(data, i))
      nb[i >> 3u] |= (uint8_t)(0x80u >> (i & 7u));
  *nb_bytes = (bits + 7u) / 8u;
  return CATS_SPEEX_OK;
}
#endif /* CATS_NATIVE_SPEEX_WB_LOWBAND_DECODE_H_P4 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_wb_lowband_native.h ---- */
/* dependency provided above: cats_native_speex_wb_lowband_native.h */

/* ---- end cats_native_speex_wb_lowband_native.h ---- */

/* ---- inlined from cats_native_speex_qmf_native.h ---- */
/* dependency provided above: cats_native_speex_qmf_native.h */

/* ---- end cats_native_speex_qmf_native.h ---- */

#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB_MODE1_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_WB_MODE1_NATIVE_H_P1
static inline unsigned cats_speex_wb1__quant_gain(double ratio)
{
  static const float bounds[32] = {
    .30498f, .34559f, .39161f, .44375f, .50283f, .56979f, .64565f, .73162f,
    .82903f, .93942f, 1.06450f, 1.20624f, 1.36685f, 1.54884f, 1.75506f, 1.98875f,
    2.25355f, 2.55360f, 2.89361f, 3.27889f, 3.71547f, 4.21018f, 4.77076f, 5.40598f,
    6.12577f, 6.94141f, 7.86565f, 8.91295f, 10.09969f, 11.44445f, 12.96826f, 14.69497f
  };
  unsigned i;
  for (i = 0u; i < 32u; i++)if (ratio < bounds[i])return i;
  return 31u;
}

/* nb is an independently encoded 20ms 8kHz Speex frame with no padding
 * before the high-band bits; low/high are QMF-analysis float subbands.
 * The 6+6 LSP codebook indices are held constant for this first native
 * rate-controlled mode-1 encoder (no actual high-band LSP analysis yet).
 */
static inline int cats_speex_wb1_packet(
  const uint8_t *nb, size_t nb_bytes, unsigned nb_mode,
  const float low[160], const float high[160],
  uint8_t out[40], size_t *out_bytes)
{
  unsigned i, at = 0u, bits = cats_speex_wb__nb_bits(nb_mode);
  if (!nb || !low || !high || !out || !out_bytes || !bits ||
      nb_bytes != (bits + 7u) / 8u || ((nb[0] >> 3u) & 15u) != nb_mode)return -1;
  for (i = 0u; i < 160u; i++)if (!isfinite(low[i]) || !isfinite(high[i]))return -1;
  memset(out, 0, 40u);
  for (i = 0u; i < bits; i++)cats_speex__bits_put(out, &at,
      (nb[i >> 3u] >> (7u-(i & 7u))) & 1u, 1u);
  cats_speex__bits_put(out, &at, 1u, 1u); /* has high-band */
  cats_speex__bits_put(out, &at, 1u, 3u); /* high-band submode 1 */
  cats_speex__bits_put(out, &at, 0u, 6u); /* coarse high-band LSP index */
  cats_speex__bits_put(out, &at, 0u, 6u); /* refinement LSP index */
  for (i = 0u; i < 4u; i++) {
    unsigned j;
    double e_lo = 1.0, e_hi = 0.0, ratio;
    for (j = 0u; j < 40u; j++) {
      double l = low[40u * i + j], h = high[40u * i + j];
      e_lo += l * l;
      e_hi += h * h;
    }
    ratio = sqrt(e_hi / e_lo);
    cats_speex__bits_put(out, &at, cats_speex_wb1__quant_gain(ratio), 5u);
  }
  if (at != bits + 36u)return -1;
  *out_bytes = (at + 7u) / 8u;
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_WB_MODE1_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_wb_lowband_decode.h ---- */
/* dependency provided above: cats_native_speex_wb_lowband_decode.h */

/* ---- end cats_native_speex_wb_lowband_decode.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB1_PARAMS_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_WB1_PARAMS_NATIVE_H_P1
typedef struct cats_speex_wb1_params {
  unsigned lsp_coarse, lsp_refine;
  unsigned gain[4];
} cats_speex_wb1_params;

static inline unsigned cats_speex_wb1__bits_read(const uint8_t *p, unsigned start, unsigned n)
{
  unsigned i, x = 0u;
  for (i = 0; i < n; i++)x = (x << 1u) | cats_speex_lowband__bit(p, start + i);
  return x;
}

/* Validates the entire packet, including canonical unused padding bits. */
static inline int cats_speex_wb1_params_read(
  const uint8_t *packet, size_t size, unsigned nb_mode, cats_speex_wb1_params *out)
{
  unsigned bits = cats_speex_wb__nb_bits(nb_mode), i;
  cats_speex_wb1_params s;
  uint8_t nb[28];
  size_t used;
  if (!out || !bits || cats_speex_wb1__extract_low(packet, size, nb_mode, nb, &used))return -1;
  s.lsp_coarse = cats_speex_wb1__bits_read(packet, bits + 4u, 6u);
  s.lsp_refine = cats_speex_wb1__bits_read(packet, bits + 10u, 6u);
  for (i = 0; i < 4u; i++)s.gain[i] = cats_speex_wb1__bits_read(packet, bits + 16u+5u * i, 5u);
  *out = s;
  return 0;
}

/* Transactional replacement of highband parameters in an already validated
 * packet: leaves the NB CELP bitstream (and any Ogg framing) untouched.
 * Output may alias input and is only modified after validation. */
static inline int cats_speex_wb1_params_write(
  const uint8_t *packet, size_t size, unsigned nb_mode,
  const cats_speex_wb1_params *p, uint8_t *dst, size_t capacity)
{
  unsigned bits = cats_speex_wb__nb_bits(nb_mode), i, k;
  cats_speex_wb1_params old;
  if (!p || !dst || size > 40u || capacity < size ||
      p->lsp_coarse >= 64u || p->lsp_refine >= 64u ||
      cats_speex_wb1_params_read(packet, size, nb_mode, &old))return -1;
  for (i = 0; i < 4u; i++)if (p->gain[i] >= 32u)return -1;
  memmove(dst, packet, size);
  for (i = 0; i < 36u; i++) {
    unsigned bit = i < 4u ? (i == 0u || i == 3u) :
                   i < 10u ? ((p->lsp_coarse >> (9u-i)) & 1u) :
                   i < 16u ? ((p->lsp_refine >> (15u-i)) & 1u) :
                   ((p->gain[(i - 16u) / 5u] >> (4u-(i - 16u) % 5u)) & 1u);
    k = bits + i;
    if (bit)dst[k >> 3u] |= (uint8_t)(0x80u >> (k & 7u));
    else dst[k >> 3u] &= (uint8_t)~(0x80u >> (k & 7u));
  }
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_WB1_PARAMS_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_wb_mode1_native.h ---- */
/* dependency provided above: cats_native_speex_wb_mode1_native.h */

/* ---- end cats_native_speex_wb_mode1_native.h ---- */

/* ---- inlined from cats_native_speex_wb1_params_native.h ---- */
/* dependency provided above: cats_native_speex_wb1_params_native.h */

/* ---- end cats_native_speex_wb1_params_native.h ---- */

#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB_LSP8_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_WB_LSP8_NATIVE_H_P1
static const int8_t cats_speex_high_lsp_0[512] = {
  39, 12, -14, -20, -29, -61, -67, -76, -32, -71, -67, 68, 77, 46, 34, 5,
  -13, -48, -46, -72, -81, -84, -60, -58, -40, -28, 82, 93, 68, 45, 29, 3,
  -19, -47, -28, -43, -35, -30, -8, -13, -39, -91, -91, -123, -96, 10, 10, -6,
  -18, -55, -60, -91, -56, -36, -27, -16, -48, -75, 40, 28, -10, -28, 35, 9,
  37, 19, 1, -20, -31, -41, -18, -25, -35, -68, -80, 45, 27, -1, 47, 13,
  0, -29, -35, -57, -50, -79, -73, -38, -19, 5, 35, 14, -10, -23, 16, -8,
  5, -24, -40, -62, -23, -27, -22, -16, -18, -46, -72, -77, 43, 21, 33, 1,
  -80, -70, -70, -64, -56, -52, -39, -33, -31, -38, -19, -19, -15, 32, 33, -2,
  7, -15, -15, -24, -23, -33, -41, -56, -24, -57, 5, 89, 64, 41, 27, 5,
  -9, -47, -60, -97, -97, -124, -20, -9, -44, -73, 31, 29, -4, 64, 48, 7,
  -35, -57, 0, -3, -26, -47, -3, -6, -40, -76, -79, -48, 12, 81, 55, 10,
  9, -24, -43, -73, -57, -69, 16, 5, -28, -53, 18, 29, 20, 0, -4, -11,
  6, -13, 23, 7, -17, -35, -37, -37, -30, -68, -63, 6, 24, -9, -14, 3,
  21, -13, -27, -57, -49, -80, -24, -41, -5, -16, -5, 1, 45, 25, 12, -7,
  3, -15, -6, -16, -15, -8, 6, -13, -42, -81, -80, -87, 14, 1, -10, -3,
  -43, -69, -46, -24, -28, -29, 36, 6, -43, -56, -12, 12, 54, 79, 43, 9,
  54, 22, 2, 8, -12, -43, -46, -52, -38, -69, -89, -5, 75, 38, 33, 5,
  -13, -53, -62, -87, -89, -113, -99, -55, -34, -37, 62, 55, 33, 16, 21, -2,
  -17, -46, -29, -38, -38, -48, -39, -42, -36, -75, -72, -88, -48, -30, 21, 2,
  -15, -57, -64, -98, -84, -76, 25, 1, -46, -80, -12, 18, -7, 3, 34, 6,
  38, 31, 23, 4, -1, 20, 14, -15, -43, -78, -91, -24, 14, -3, 54, 16,
  0, -27, -28, -44, -56, -83, -92, -89, -3, 34, 56, 41, 36, 22, 20, -8,
  -7, -35, -42, -62, -49, 3, 12, -10, -50, -87, -96, -66, 92, 70, 38, 9,
  -70, -71, -62, -42, -39, -43, -11, -7, -50, -79, -58, -50, -31, 32, 31, -6,
  -4, -25, 7, -17, -38, -70, -58, -27, -43, -83, -28, 59, 36, 20, 31, 2,
  -27, -71, -80, -109, -98, -75, -33, -32, -31, -2, 33, 15, -6, 43, 33, -5,
  0, -22, -10, -27, -34, -49, -11, -20, -41, -91, -100, -121, -39, 57, 41, 10,
  -19, -50, -38, -59, -60, -70, -18, -20, -8, -31, -8, -15, 1, -14, -26, -25,
  33, 21, 32, 17, 1, -19, -19, -26, -58, -81, -35, -22, 45, 30, 11, -11,
  3, -26, -48, -87, -67, -83, -58, 3, -1, -26, -20, 44, 10, 25, 39, 5,
  -9, -35, -27, -38, 7, 10, 4, -9, -42, -85, -102, -127, 52, 44, 28, 10,
  -47, -61, -40, -39, -17, -1, -10, -33, -42, -74, -48, 21, -4, 70, 52, 10
};

static const int8_t cats_speex_high_lsp_1[512] = {
  -36, -62, 6, -9, -10, -14, -56, 23, 1, -26, 23, -48, -17, 12, 8, -7,
  23, 29, -36, -28, -6, -29, -17, -5, 40, 23, 10, 10, -46, -13, 36, 6,
  4, -30, -29, 62, 32, -32, -1, 22, -14, 1, -4, -22, -45, 2, 54, 4,
  -30, -57, -59, -12, 27, -3, -31, 8, -9, 5, 10, -14, 32, 66, 19, 9,
  2, -25, -37, 23, -15, 18, -38, -31, 5, -9, -21, 15, 0, 22, 62, 30,
  15, -12, -14, -46, 77, 21, 33, 3, 34, 29, -19, 50, 2, 11, 9, -38,
  -12, -37, 62, 1, -15, 54, 32, 6, 2, -24, 20, 35, -21, 2, 19, 24,
  -13, 55, 4, 9, 39, -19, 30, -1, -21, 73, 54, 33, 8, 18, 3, 15,
  6, -19, -47, 6, -3, -48, -50, 1, 26, 20, 8, -23, -50, 65, -14, -55,
  -17, -31, -37, -28, 53, -1, -17, -53, 1, 57, 11, -8, -25, -30, -37, 64,
  5, -52, -45, 15, 23, 31, 15, 14, -25, 24, 33, -2, -44, -56, -18, 6,
  -21, -43, 4, -12, 17, -37, 20, -10, 34, 15, 2, 15, 55, 21, -11, -31,
  -6, 46, 25, 16, -9, -25, -8, -62, 28, 17, 20, -32, -29, 26, 30, 25,
  -19, 2, -16, -17, 26, -51, 2, 50, 42, 19, -66, 23, 29, -2, 3, 19,
  -19, -37, 32, 15, 6, 30, -34, 13, 11, -5, 40, 31, 10, -42, 4, -9,
  26, -9, -70, 17, -2, -23, 20, -22, -55, 51, -24, -31, 22, -22, 15, -13,
  3, -10, -28, -16, 56, 4, -63, 11, -18, -15, -18, -38, -35, 16, -7, 34,
  -1, -21, -49, -47, 9, -37, 7, 8, 69, 55, 20, 6, -33, -45, -10, -9,
  6, -9, 12, 71, 15, -3, -42, -7, -24, 32, -35, -2, -42, -17, -5, 0,
  -2, -33, -54, 13, -12, -34, 47, 23, 19, 55, 7, -8, 74, 31, 14, 16,
  -23, -26, 19, 12, -18, -49, -28, -31, -20, 2, -14, -20, -47, 78, 40, 13,
  -23, -11, 21, -6, 18, 1, 47, 5, 38, 35, 32, 46, 22, 8, 13, 16,
  -14, 18, 51, 19, 40, 39, 11, -26, -1, -17, 47, 2, -53, -15, 31, -22,
  38, 21, -15, -16, 5, -33, 53, 15, -38, 86, 11, -3, -24, 49, 13, -4,
  -11, -18, 28, 20, -12, -27, -26, 35, -25, -35, -3, -20, -61, 30, 10, -55,
  -12, -22, -52, -54, -14, 19, -32, -12, 45, 15, -8, -48, -9, 11, -32, 8,
  -16, -34, -13, 51, 18, 38, -2, -32, -17, 22, -2, -18, -28, -70, 59, 27,
  -28, -19, -10, -20, -9, -9, -8, -21, 21, -8, 35, -2, 45, -3, -9, 12,
  0, 30, 7, -39, 43, 27, -38, -91, 30, 26, 19, -55, -4, 63, 14, -17,
  13, 9, 13, 2, 7, 4, 6, 61, 72, -1, -17, 29, -1, -22, -17, 8,
  -28, -37, 63, 44, 41, 3, 2, 14, 9, -6, 75, -8, -7, -12, -15, -12,
  13, 9, -4, 30, -22, -65, 15, 0, -45, 4, -4, 1, 5, 22, 11, 23
};

static inline double cats_speex_wb_lsp__root(const double a[8], double w, int odd)
{
  double x = odd ? sin(4.5 * w) : cos(4.5 * w);
  unsigned k;
  for (k = 0; k < 8u; k++)x += a[k] * (odd ? sin((3.5 - (double)k) * w) : cos((3.5 - (double)k) * w));
  return x;
}

/* LPC -> eight ordered LSP angles, stable signals only; returns -1 when
 * numerical root finding fails and the caller may retain prior indices. */
static inline int cats_speex_wb_lsp_analyze(const float high[160], double lsp[8])
{
  double r[9] = {0}, a[8] = {0}, next[8], e;
  double roots[8];
  unsigned i, j, p, count = 0u;
  if (!high || !lsp)return -1;
  for (i = 0; i < 160u; i++)if (!isfinite(high[i]))return -1;
  for (i = 0; i <= 8u; i++)for (j = i; j < 160u; j++)r[i] += (double)high[j] * high[j - i];
  r[0] = r[0] * 1.015 + 1.0;
  e = r[0];
  for (i = 0; i < 8u; i++) {
    double k = r[i + 1];
    for (j = 0; j < i; j++)k += a[j] * r[i - j];
    k = -k / e;
    if (k <= -0.98)k = -0.98;
    if (k >= 0.98)k = 0.98;
    for (j = 0; j < i; j++)next[j] = a[j] + k * a[i - 1u-j];
    for (j = 0; j < i; j++)a[j] = next[j];
    a[i] = k;
    e *= 1.0 - k * k;
    if (e <= 1.e-15)return -1;
  }
  {
    double gamma = .985;
    for (i = 0; i < 8u; i++) {
      a[i] *= gamma;
      gamma *= .985;
    }
  }
  for (p = 0; p < 2u; p++) {
    double prev = cats_speex_wb_lsp__root(a, 1.e-7, (int)p);
    for (i = 1u; i <= 8192u; i++) {
      double w = 3.14159265358979323846 * (double)i / 8192.0;
      double y = cats_speex_wb_lsp__root(a, w, (int)p);
      if ((prev < 0.) != (y < 0.)) {
        double lo = 3.14159265358979323846 * (double)(i - 1u) / 8192.0, hi = w;
        unsigned iter;
        double vlo = prev;
        for (iter = 0; iter < 32u; iter++) {
          double mid = (lo + hi) * 0.5, v = cats_speex_wb_lsp__root(a, mid, (int)p);
          if ((vlo < 0.) == (v < 0.)) {
            lo = mid;
            vlo = v;
          } else hi = mid;
        }
        if (count >= 8u)return -1;
        roots[count++] = (lo + hi) * 0.5;
      }
      prev = y;
    }
  }
  if (count != 8u)return -1;
  for (i = 1; i < 8; i++) {
    double v = roots[i];
    j = i;
    while (j && roots[j - 1u] > v) {
      roots[j] = roots[j - 1u];
      j--;
    }
    roots[j] = v;
  }
  for (i = 0; i < 8u; i++)lsp[i] = roots[i];
  return 0;
}

/* Two-stage (6+6 bits) quantizer, using the standard high-band Speex VQ
 * codebooks. Weighting approximates Speex's LSP-neighbour distance weights.
 * On failure index outputs are unchanged. */
/* Exhaustive joint search over the normative 64 x 64 high-band LSP VQ.
 * The previous greedy 64+64 search could miss significantly better pairs.
 * Reconstructed candidates use the same saturation / minimum-spacing rules
 * as the native decoder, so the score is measured on actual synthesis LSPs.
 * Inputs and outputs are transactional; ties prefer the lower code indices.
 */
static inline int cats_speex_wb_lsp_quantize(const double lsp[8],
    unsigned *coarse, unsigned *refine, double reconstructed[8])
{
  double weights[8], best = HUGE_VAL, winner[8];
  unsigned i, c, f, best_c = 0u, best_f = 0u;
  if (!lsp || !coarse || !refine || !reconstructed)return -1;
  for (i = 0u; i < 8u; i++) {
    double left = i ? lsp[i] - lsp[i - 1u] : lsp[i];
    double right = i == 7u ? 3.14159265358979323846 - lsp[i] : lsp[i + 1u] - lsp[i];
    if (!isfinite(lsp[i]) || lsp[i] <= 0.0 || lsp[i] >= 3.14159265358979323846 ||
        left <= 0.0 || right <= 0.0)return -1;
    weights[i] = 10.0 / (.04 + (left < right ? left : right));
  }
  for (c = 0u; c < 64u; c++)for (f = 0u; f < 64u; f++) {
      double trial[8], err = 0.0;
      for (i = 0u; i < 8u; i++) {
        double v = .75 + .3125 * (double)i +
                   (double)cats_speex_high_lsp_0[c * 8u+i] / 256.0 +
                   (double)cats_speex_high_lsp_1[f * 8u+i] / 512.0;
        if (v < .02)v = .02;
        if (v > 3.12)v = 3.12;
        if (i && v < trial[i - 1u] + .04)v = trial[i - 1u] + .04;
        if (v > 3.13) {
          err = HUGE_VAL;
          break;
        }
        trial[i] = v;
        {
          double d = v - lsp[i];
          err += weights[i] * d * d;
        }
      }
      if (err < best) {
        best = err;
        best_c = c;
        best_f = f;
        memcpy(winner, trial, sizeof(winner));
      }
    }
  if (!isfinite(best))return -1;
  *coarse = best_c;
  *refine = best_f;
  memcpy(reconstructed, winner, sizeof(winner));
  return 0;
}

/* Replaces the two fixed high-band LSP indices in a standard Mode-1 WB
 * packet, leaving narrowband CELP and four gain fields unmodified. */
static inline int cats_speex_wb1_packet_lsp8(
  const uint8_t *nb, size_t nb_bytes, unsigned nb_mode,
  const float low[160], const float high[160],
  uint8_t out[40], size_t *out_bytes, unsigned *coarse, unsigned *refine)
{
  double lsp[8], recon[8];
  cats_speex_wb1_params params;
  unsigned c = 0u, f = 0u;
  uint8_t tmp[40];
  size_t n;
  if (!nb || !low || !high || !out || !out_bytes)return -1;
  if (cats_speex_wb1_packet(nb, nb_bytes, nb_mode, low, high, tmp, &n))return -1;
  if (!cats_speex_wb_lsp_analyze(high, lsp) &&
      cats_speex_wb_lsp_quantize(lsp, &c, &f, recon))return -1;
  if (cats_speex_wb1_params_read(tmp, n, nb_mode, &params))return -1;
  params.lsp_coarse = c;
  params.lsp_refine = f;
  if (cats_speex_wb1_params_write(tmp, n, nb_mode, &params, out, 40u))return -1;
  *out_bytes = n;
  if (coarse) * coarse = c;
  if (refine) * refine = f;
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_WB_LSP8_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_speex_wb_lsp8_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB_ADAPTIVE_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_WB_ADAPTIVE_NATIVE_H_P1
typedef struct cats_speex_wb_adaptive_state {
  unsigned mode1;
  unsigned hold;
} cats_speex_wb_adaptive_state;

static inline void cats_speex_wb_adaptive_init(cats_speex_wb_adaptive_state *s)
{
  if (s) {
    s->mode1 = 0u;
    s->hold = 0u;
  }
}

/* `low` and `high` are the native 64-tap QMF output for 320 input samples.
 * Hysteresis: enable when highband/lowband energy >= 0.06; disable when <
 * 0.018 for two successive frames. Output packet is zero-padded and no
 * hidden NB alignment bits are inserted between NB and WB syntax.
 */
static inline int cats_speex_wb_adaptive_packet(
  cats_speex_wb_adaptive_state *s, const uint8_t *nb, size_t nb_bytes,
  unsigned nb_mode, const float low[160], const float high[160],
  uint8_t packet[40], size_t *packet_bytes, unsigned *high_mode)
{
  double lo = 1.0, hi = 0.0;
  unsigned i, bits, mode1, hold;
  uint8_t stage[40] = {0};
  size_t length = 0u;
  if (!s || !nb || !low || !high || !packet || !packet_bytes || !high_mode ||
      (s->mode1 > 1u) || s->hold > 2u)return -1;
  /* NB mode-1 may lawfully emit the 5-bit mode-0 DTX frame for silence.
   * The highband must then be submode 0; preserve frame synchronization. */
  if (nb_bytes == 1u && ((nb[0] >> 3u) & 15u) == 0u && !(nb[0] & 128u)) {
    uint8_t compact[32];
    if (cats_speex_wb__packet(nb, nb_bytes, nb_mode, 1u, compact, &length))return -1;
    memcpy(packet, compact, length);
    *packet_bytes = length;
    *high_mode = 0u;
    s->mode1 = 0u;
    s->hold = 0u;
    return 0;
  }
  bits = cats_speex_wb__nb_bits(nb_mode);
  if (!bits || nb_bytes != (bits + 7u) / 8u || (nb[0] & 128u) ||
      ((nb[0] >> 3u) & 15u) != nb_mode)return -1;
  for (i = 0; i < 160u; i++) {
    double l = low[i], h = high[i];
    if (!isfinite(l) || !isfinite(h))return -1;
    lo += l * l;
    hi += h * h;
  }
  mode1 = s->mode1;
  hold = s->hold;
  if (hi >= 0.06 * lo) {
    mode1 = 1u;
    hold = 0u;
  } else if (hi < 0.018 * lo) {
    if (hold < 2u)hold++;
    if (hold >= 2u)mode1 = 0u;
  } else hold = 0u;
  if (mode1) {
    if (cats_speex_wb1_packet_lsp8(nb, nb_bytes, nb_mode, low, high, stage, &length, NULL, NULL))return -1;
  } else {
    uint8_t compact[32];
    if (cats_speex_wb__packet(nb, nb_bytes, nb_mode, 1u, compact, &length))return -1;
    memcpy(stage, compact, length);
  }
  memcpy(packet, stage, length);
  *packet_bytes = length;
  *high_mode = mode1;
  s->mode1 = mode1;
  s->hold = hold;
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_WB_ADAPTIVE_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB_VBR_SELECT_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB_VBR_SELECT_NATIVE_H_P1
static inline unsigned cats_speex_nb_vbr_select_mode(
  const int16_t *pcm, size_t frames, unsigned max_mode)
{
  /* RMS thresholds are in 16-bit PCM amplitude. Integer arithmetic is
   * deterministic on all supported C99 platforms. */
  uint64_t sum = 0u;
  unsigned i, chosen = 1u;
  if (!pcm || !frames || frames > 640u ||
      (max_mode != 1u && max_mode != 2u && max_mode != 3u &&
       max_mode != 4u && max_mode != 8u))return 0u;
  for (i = 0u; i < frames; i++) {
    int64_t a = pcm[i];
    sum += (uint64_t)(a * a);
  }
  sum /= frames;
  if (sum > UINT64_C(200) * 200u)chosen = 2u;
  if (sum > UINT64_C(850) * 850u)chosen = 3u;
  if (sum > UINT64_C(2500) * 2500u)chosen = 4u;
  if (sum > UINT64_C(6000) * 6000u)chosen = 8u;
  if (chosen > max_mode)chosen = max_mode;
  return chosen;
}

/* Opt-in voicing/spectral-flux-aware mode decision on a 160-sample NB
 * CELP subframe. Returns only standard modes 1,2,3,4,8, with an upper cap.
 * The additional time-domain analysis can spend bits on low-amplitude
 * but structured speech rather than treating RMS as the only indicator.
 * Encoded CELP is not libspeex bit-exact and this is not reference VBR. */
static inline unsigned cats_speex_nb_vbr_select_mode_speech(
  const int16_t *pcm, size_t count, unsigned cap, unsigned previous)
{
  uint64_t energy = 0u, ac = 0u;
  int64_t correlation = 0;
  unsigned i, mode, rank;
  if (!pcm || count != 160u ||
      (cap != 1u && cap != 2u && cap != 3u && cap != 4u && cap != 8u))return 0u;
  for (i = 0u; i < count; i++) {
    int64_t v = pcm[i];
    energy += (uint64_t)(v * v);
    if (i) {
      int64_t a = pcm[i - 1u], diff = v - a;
      ac += (uint64_t)(diff < 0 ? -diff : diff);
      correlation += v * a;
    }
  }
  mode = cats_speex_nb_vbr_select_mode(pcm, count, cap);
  /* Retain speech detail if the frame is correlated and non-silent.
   * Do not raise bitrate on digital silence or rapidly changing noise. */
  if (energy > UINT64_C(160) * UINT64_C(250) * 250u &&
      ac < (uint64_t)count * 4500u && correlation > (int64_t)(energy / 5u)) {
    if (mode == 1u)mode = 2u;
    else if (mode == 2u)mode = 3u;
    else if (mode == 3u)mode = 4u;
  }
  if (mode > cap)mode = cap;
  /* The previous mode is only used to suppress frame-to-frame oscillation
   * into high-rate mode 8 at the expense of one transient frame. */
  if (mode == 8u && previous != 8u && cap == 8u &&
      energy < UINT64_C(160) * UINT64_C(8500) * 8500u)mode = 4u;
  rank = mode;
  if (rank != 1u && rank != 2u && rank != 3u && rank != 4u && rank != 8u)return 0u;
  return rank;
}
#endif /* CATS_NATIVE_SPEEX_NB_VBR_SELECT_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_wb_lsp8_native.h ---- */
/* dependency provided above: cats_native_speex_wb_lsp8_native.h */

/* ---- end cats_native_speex_wb_lsp8_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB1_JOINT_VQ_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_WB1_JOINT_VQ_NATIVE_H_P1
static inline int cats_speex_wb_lsp_quantize_joint(const double lsp[8],
    unsigned *coarse, unsigned *refine, double reconstructed[8])
{
  double weights[8], best = HUGE_VAL, selection[8] = {0.};
  unsigned c, f, k, chosen_c = 0u, chosen_f = 0u, found = 0u;
  if (!lsp || !coarse || !refine || !reconstructed)return -1;
  for (k = 0u; k < 8u; k++) {
    double left = k ? lsp[k] - lsp[k - 1u] : lsp[k];
    double right = k == 7u ? 3.14159265358979323846 - lsp[k] : lsp[k + 1u] - lsp[k];
    if (!isfinite(lsp[k]) || lsp[k] <= 0.0 || lsp[k] >= 3.14159265358979323846 ||
        left <= 0.0 || right <= 0.0)return -1;
    weights[k] = 1.0 / (0.03 + (left < right ? left : right));
  }
  for (c = 0u; c < 64u; c++)for (f = 0u; f < 64u; f++) {
      double v[8], err = 0.0;
      int valid = 1;
      for (k = 0u; k < 8u; k++) {
        double p = 0.75 + 0.3125 * k +
                   (double)cats_speex_high_lsp_0[c * 8u+k] / 256.0 +
                   (double)cats_speex_high_lsp_1[f * 8u+k] / 512.0;
        /* The synthesized all-pole model must remain strictly ordered, so
         * exclude codeword pairs that require lossy ordering corrections. */
        if (p < 0.02 || p > 3.12 || (k && p < v[k - 1u] + 0.04)) {
          valid = 0;
          break;
        }
        v[k] = p;
        {
          double d = p - lsp[k];
          err += weights[k] * d * d;
        }
      }
      if (valid && err < best) {
        for (k = 0u; k < 8u; k++)selection[k] = v[k];
        best = err;
        chosen_c = c;
        chosen_f = f;
        found = 1u;
      }
    }
  if (!found)return -2;
  for (k = 0u; k < 8u; k++)reconstructed[k] = selection[k];
  *coarse = chosen_c;
  *refine = chosen_f;
  return 0;
}

/* Standard 36-bit WB Mode 1 highband syntax, replacing ONLY the 12 LSP
 * index bits in an already valid NB+WB packet. Keep folded CELP gains. */
static inline int cats_speex_wb1_packet_lsp8_joint(
  const uint8_t *nb, size_t nb_bytes, unsigned nb_mode,
  const float low[160], const float high[160],
  uint8_t out[40], size_t *out_bytes, unsigned *coarse, unsigned *refine)
{
  double lsp[8], recon[8];
  cats_speex_wb1_params params;
  unsigned c = 0u, f = 0u;
  uint8_t stage[40];
  size_t n;
  if (!nb || !low || !high || !out || !out_bytes)return -1;
  if (cats_speex_wb1_packet(nb, nb_bytes, nb_mode, low, high, stage, &n))return -1;
  if (!cats_speex_wb_lsp_analyze(high, lsp)) {
    if (cats_speex_wb_lsp_quantize_joint(lsp, &c, &f, recon)) {
      /* Keep previous conservative quantizer for unstable/no-valid pairs. */
      if (cats_speex_wb_lsp_quantize(lsp, &c, &f, recon))return -1;
    }
  }
  if (cats_speex_wb1_params_read(stage, n, nb_mode, &params))return -1;
  params.lsp_coarse = c;
  params.lsp_refine = f;
  if (cats_speex_wb1_params_write(stage, n, nb_mode, &params, out, 40u))return -1;
  *out_bytes = n;
  if (coarse) * coarse = c;
  if (refine) * refine = f;
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_WB1_JOINT_VQ_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_speex_wb1_joint_vq_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB_STREAM_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_WB_STREAM_NATIVE_H_P1
/* Defined in cats_speex.h after the native streaming machinery. */
static inline int cats_speex_wb1_packet_temporal_gain_rdo(
  const uint8_t *nb, size_t nb_bytes, unsigned nb_mode,
  const float low[160], const float high[160],
  unsigned *previous_gain, double continuity_penalty,
  uint8_t out[40], size_t *out_bytes, double *proxy_sse);

typedef struct cats_speex_wb_stream {
  cats_speex_ogg_writer ogg;
  cats_speex_qmf_analysis qmf;
  cats_speex_wb_adaptive_state adaptive;
  cats_speex_nb2_encoder nb2;
  cats_speex_nb3_encoder nb3;
  cats_speex_nb4_encoder nb4;
  cats_speex_nb8_encoder nb8;
  int16_t buffer[320];
  unsigned filled, mode, opened, finished, broken, analyze_high_lsp, adaptive_nb, previous_nb_mode;
  size_t total;
  /* v824 optional temporal highband gain: untouched legacy path when disabled. */
  unsigned temporal_gain_enabled, previous_high_gain;
  double temporal_gain_penalty;
} cats_speex_wb_stream;

static inline int cats_speex_wb_stream_open(cats_speex_wb_stream *s,
    unsigned nb_mode, uint32_t serial, cats_speex_page_sink sink, void *user)
{
  int rc;
  if (!s || !sink || !cats_speex_wb__nb_bits(nb_mode))return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  s->mode = nb_mode;
  cats_speex_qmf_analysis_init(&s->qmf);
  cats_speex_wb_adaptive_init(&s->adaptive);
  cats_speex_nb2_encoder_init(&s->nb2);
  cats_speex_nb3_encoder_init(&s->nb3);
  cats_speex_nb4_encoder_init(&s->nb4);
  cats_speex_nb8_encoder_init(&s->nb8);
  rc = cats_speex_ogg_writer_open(&s->ogg, 16000u, serial, sink, user);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->opened = 1u;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_wb_stream__frame(cats_speex_wb_stream *s,
    unsigned valid)
{
  int16_t nbpcm[160];
  float low[160], high[160];
  uint8_t nb[28], wb[40];
  size_t nbs = 0u, wbs = 0u, j;
  unsigned mode1;
  int rc;
  if (cats_speex_qmf_analyze(&s->qmf, s->buffer, 320u, low, high))return CATS_SPEEX_INVALID;
  for (j = 0u; j < 160u; j++) {
    double x = low[j];
    if (x > 32767.)x = 32767.;
    if (x < -32768.)x = -32768.;
    nbpcm[j] = (int16_t)(x < 0. ? x - .5 : x + .5);
  }
  unsigned used_mode = s->adaptive_nb ?
                       (s->adaptive_nb == 2u ? cats_speex_nb_vbr_select_mode_speech(nbpcm, 160u, s->mode, s->previous_nb_mode) :
                        cats_speex_nb_vbr_select_mode(nbpcm, 160u, s->mode)) : s->mode;
  s->previous_nb_mode = used_mode;
  switch (used_mode) {
  case 1u:
    rc = cats_speex_nb1_encode_pcm_packet(nbpcm, nb, &nbs);
    break;
  case 2u:
    rc = cats_speex_nb2_encode_packet(&s->nb2, nbpcm, nb, &nbs);
    break;
  case 3u:
    rc = cats_speex_nb3_encode_packet(&s->nb3, nbpcm, nb, &nbs);
    break;
  case 4u:
    rc = cats_speex_nb4_encode_packet(&s->nb4, nbpcm, nb, &nbs);
    break;
  default:
    rc = cats_speex_nb8_encode_packet(&s->nb8, nbpcm, nb, &nbs);
    break;
  }
  if (rc || cats_speex_wb_adaptive_packet(&s->adaptive, nb, nbs, used_mode,
                                          low, high, wb, &wbs, &mode1))return CATS_SPEEX_INVALID;
  /* Opt-in real high-band LSP analysis: the legacy entry point remains
   * byte-for-byte compatible with the older fixed-VQ high-band mode. */
  /* The adaptive packet builder already runs the standard 6+6 LSP VQ.
   * Only the more expensive strict-validity joint search needs a rewrite;
   * analyzed=1 must not needlessly analyze the same 160 samples twice. */
  if (mode1 && s->temporal_gain_enabled) {
    unsigned new_gain = s->previous_high_gain;
    if (cats_speex_wb1_packet_temporal_gain_rdo(nb, nbs, used_mode, low, high,
        &new_gain, s->temporal_gain_penalty, wb, &wbs, NULL))return CATS_SPEEX_INVALID;
    /* Only advance the gain history if the packet reached the Ogg sink. */
    rc = cats_speex_ogg_writer_write(&s->ogg, wb, wbs, valid);
    if (!rc)s->previous_high_gain = new_gain;
    return rc;
  }
  if (mode1 && s->analyze_high_lsp == 2u &&
      cats_speex_wb1_packet_lsp8_joint(nb, nbs, used_mode, low, high,
                                       wb, &wbs, NULL, NULL))return CATS_SPEEX_INVALID;
  return cats_speex_ogg_writer_write(&s->ogg, wb, wbs, valid);
}
#endif /* CATS_NATIVE_SPEEX_WB_STREAM_NATIVE_H_P1 */

#ifndef CATS_NATIVE_SPEEX_WB_STREAM_NATIVE_H_P3
#define CATS_NATIVE_SPEEX_WB_STREAM_NATIVE_H_P3

/* v823: Bound long WB streams by the Ogg page/packet counters rather than
 * the obsolete 65,535-frame test cap. Preflight prevents partially emitting
 * a chunk that cannot fit in the stream. All arithmetic is overflow-checked. */
static inline int cats_speex_wb_stream_can_push(
  const cats_speex_wb_stream *s, size_t samples)
{
  size_t frames;
  if (!s || !s->opened || s->finished || s->broken ||
      samples > SIZE_MAX - s->total ||
      samples > SIZE_MAX - (size_t)s->filled - 319u ||
      s->ogg.packets > UINT32_MAX - 2u)return CATS_SPEEX_INVALID;
  frames = (samples + (size_t)s->filled + 319u) / 320u;
  if (frames > (size_t)(UINT32_MAX - 2u-s->ogg.packets))return CATS_SPEEX_UNSUPPORTED;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_wb_stream_push_s16(cats_speex_wb_stream *s,
    const int16_t *pcm, size_t samples)
{
  size_t at = 0u;
  if ((!pcm && samples) || cats_speex_wb_stream_can_push(s, samples))
    return CATS_SPEEX_INVALID;
  while (at < samples) {
    size_t n = 320u-s->filled;
    int rc;
    if (n > samples - at)n = samples - at;
    memcpy(s->buffer + s->filled, pcm + at, n * sizeof(int16_t));
    s->filled += (unsigned)n;
    at += n;
    s->total += n;
    if (s->filled == 320u) {
      rc = cats_speex_wb_stream__frame(s, 320u);
      if (rc) {
        s->broken = 1u;
        return rc;
      }
      s->filled = 0u;
    }
  }
  return CATS_SPEEX_OK;
}

static inline int cats_speex_wb_stream_finish(cats_speex_wb_stream *s,
    cats_speex_info *info)
{
  int rc;
  if (!s || !s->opened || s->broken || s->finished || !s->total)return CATS_SPEEX_INVALID;
  if (s->filled) {
    unsigned valid = s->filled, i;
    for (i = valid; i < 320u; i++)s->buffer[i] = s->buffer[valid - 1u];
    rc = cats_speex_wb_stream__frame(s, valid);
    if (rc) {
      s->broken = 1u;
      return rc;
    }
    s->filled = 0u;
  }
  rc = cats_speex_ogg_writer_finish(&s->ogg, info);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->finished = 1u;
  return CATS_SPEEX_OK;
}

/* Opt-in analyzed high-band VQ while retaining streaming CELP/QMF state.
 * Produces standard Ogg Speex WB, but high-band excitation is experimental. */
static inline int cats_speex_wb_stream_open_analyzed(cats_speex_wb_stream *s,
    unsigned nb_mode, uint32_t serial, cats_speex_page_sink sink, void *user)
{
  int rc = cats_speex_wb_stream_open(s, nb_mode, serial, sink, user);
  if (!rc)s->analyze_high_lsp = 1u;
  return rc;
}
#endif /* CATS_NATIVE_SPEEX_WB_STREAM_NATIVE_H_P3 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_speex_qmf_synth_bands_native.h ---- */

#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_WB1_HIGHBAND_APPROX_NATIVE_H_P2
#define CATS_NATIVE_SPEEX_WB1_HIGHBAND_APPROX_NATIVE_H_P2

/* Reconstruct the eight LSP radians using Xiph's published codebooks. */
static inline int cats_speex_wb1_highband_lsp(
  const cats_speex_wb1_params *p, double out[8])
{
  unsigned i;
  if (!p || !out || p->lsp_coarse >= 64u || p->lsp_refine >= 64u)return -1;
  for (i = 0u; i < 8u; i++) {
    double v = .75 + .3125 * (double)i +
               (double)cats_speex_high_lsp_0[p->lsp_coarse * 8u+i] / 256.0 +
               (double)cats_speex_high_lsp_1[p->lsp_refine * 8u+i] / 512.0;
    if (v < .02)v = .02;
    if (v > 3.12)v = 3.12;
    if (i && v < out[i - 1u] + .04)v = out[i - 1u] + .04;
    if (v > 3.13)return -1;
    out[i] = v;
  }
  return 0;
}

/* Build the stable eighth-order LPC polynomial from LSP root pairs. */
static inline int cats_speex_wb1_highband_lpc(const double lsp[8], double a[8])
{
  double p[9] = {1.}, q[9] = {1.};
  unsigned i, k, order;
  if (!lsp || !a)return -1;
  for (i = 0u; i < 8u; i++)if (!isfinite(lsp[i]) || lsp[i] <= 0. || lsp[i] >= 3.141592654 ||
                                 (i && lsp[i] <= lsp[i - 1u]))return -1;
  for (order = 0u; order < 4u; order++) {
    double cp = -2.*cos(lsp[2u * order]), cq = -2.*cos(lsp[2u * order + 1u]);
    unsigned n = order * 2u;
    for (k = n + 2u; k-->0u;) {
      double u = k <= n ? p[k] : 0., v = k >= 1u && k - 1u <= n ? p[k - 1u] : 0.;
      double z = k >= 2u ? p[k - 2u] : 0.;
      p[k] = u + cp * v + z;
      u = k <= n ? q[k] : 0.;
      v = k >= 1u && k - 1u <= n ? q[k - 1u] : 0.;
      z = k >= 2u ? q[k - 2u] : 0.;
      q[k] = u + cq * v + z;
    }
  }
  for (i = 1u; i <= 8u; i++) {
    double x = .5 * (p[i] + p[i - 1u] + q[i] - q[i - 1u]);
    if (!isfinite(x) || fabs(x) > 32.)return -1;
    a[i - 1u] = x;
  }
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_WB1_HIGHBAND_APPROX_NATIVE_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_uwb_wb1_native.h ---- */
/* dependency provided above: cats_native_speex_uwb_wb1_native.h */

/* ---- end cats_native_speex_uwb_wb1_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_UWB_STREAM_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_UWB_STREAM_NATIVE_H_P1
typedef struct cats_speex_uwb_stream {
  cats_speex_ogg_writer ogg;
  cats_speex_qmf_analysis upper, lower;
  cats_speex_wb_adaptive_state adaptive;
  cats_speex_nb2_encoder nb2;
  cats_speex_nb3_encoder nb3;
  cats_speex_nb4_encoder nb4;
  cats_speex_nb8_encoder nb8;
  int16_t pending[640];
  unsigned buffered, mode, top_mode1, opened, finished, broken, adaptive_nb, previous_nb_mode;
  unsigned joint_top_lsp; /* opt-in exhaustive 6+6 highband LSP VQ */
  unsigned abr_target_bps, abr_fraction;
  int64_t abr_balance_bits;
  unsigned abr_silence_rms, abr_silent_frames;

  uint64_t total_samples;
  unsigned wb_mode1_frames, uwb_mode1_frames;
} cats_speex_uwb_stream;

static inline int cats_speex_uwb_stream_open(cats_speex_uwb_stream *s,
    unsigned nb_mode, unsigned enable_top_mode1, uint32_t serial,
    cats_speex_page_sink sink, void *user)
{
  int rc;
  if (!s || !sink || !cats_speex_wb__nb_bits(nb_mode) || enable_top_mode1 > 1u)
    return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  s->mode = nb_mode;
  s->top_mode1 = enable_top_mode1;
  cats_speex_qmf_analysis_init(&s->upper);
  cats_speex_qmf_analysis_init(&s->lower);
  cats_speex_wb_adaptive_init(&s->adaptive);
  cats_speex_nb2_encoder_init(&s->nb2);
  cats_speex_nb3_encoder_init(&s->nb3);
  cats_speex_nb4_encoder_init(&s->nb4);
  cats_speex_nb8_encoder_init(&s->nb8);
  rc = cats_speex_ogg_writer_open(&s->ogg, 32000u, serial, sink, user);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->opened = 1u;
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_UWB_STREAM_NATIVE_H_P1 */

#ifndef CATS_NATIVE_SPEEX_UWB_STREAM_NATIVE_H_P3
#define CATS_NATIVE_SPEEX_UWB_STREAM_NATIVE_H_P3

static inline int cats_speex_uwb_stream__frame(cats_speex_uwb_stream *s,
    unsigned valid)
{
  int16_t mid[320], narrow[160];
  float l16[320], h16[320], lo[160], hi[160];
  uint8_t nb[28] = {0}, pkt[40] = {0};
  size_t nbs = 0u, sz = 0u, j;
  unsigned mode1, offset, top = 0u, gated = 0u;
  int rc;
  if (cats_speex_qmf_analyze(&s->upper, s->pending, 640u, l16, h16))
    return CATS_SPEEX_INVALID;
  for (j = 0u; j < 320u; j++) {
    double x = l16[j];
    if (x > 32767.)x = 32767.;
    if (x < -32768.)x = -32768.;
    mid[j] = (int16_t)(x < 0. ? x - .5 : x + .5);
  }
  if (cats_speex_qmf_analyze(&s->lower, mid, 320u, lo, hi))
    return CATS_SPEEX_INVALID;
  for (j = 0u; j < 160u; j++) {
    double x = lo[j];
    if (x > 32767.)x = 32767.;
    if (x < -32768.)x = -32768.;
    narrow[j] = (int16_t)(x < 0. ? x - .5 : x + .5);
  }
  unsigned used_mode = s->adaptive_nb ?
                       (s->adaptive_nb == 2u ? cats_speex_nb_vbr_select_mode_speech(narrow, 160u, s->mode, s->previous_nb_mode) :
                        cats_speex_nb_vbr_select_mode(narrow, 160u, s->mode)) : s->mode;
  if (s->abr_target_bps) {
    /* Select among *actually implemented* standard NB CELP submodes.
     * Account for the WB and UWB extension layers in the bit budget. */
    static const unsigned candidates[5] = {1u, 2u, 3u, 4u, 8u};
    int64_t aim = (int64_t)(s->abr_target_bps / 50u) + s->abr_balance_bits / 8;
    uint64_t best = UINT64_MAX;
    unsigned c;
    unsigned extra = (s->top_mode1 ? 36u : 4u) +36u;
    for (c = 0u; c < 5u; c++) {
      unsigned mode = candidates[c], bits;
      int64_t diff;
      if (mode > s->mode)continue;
      bits = cats_speex_wb__nb_bits(mode) + extra;
      diff = aim - (int64_t)bits;
      if ((uint64_t)(diff < 0 ? -diff : diff) < best) {
        best = (uint64_t)(diff < 0 ? -diff : diff);
        used_mode = mode;
      }
    }
  }
  {
    if (s->abr_silence_rms) {
      uint64_t sum = 0u;
      unsigned t;
      for (t = 0u; t < 160u; t++) {
        int32_t v = narrow[t];
        sum += (uint64_t)((int64_t)v * v);
      }
      if (sum < (uint64_t)160u * s->abr_silence_rms * s->abr_silence_rms) {
        used_mode = 1u;
        gated = 1u;
      }
    }
    /* Count only packets actually delivered to the Ogg writer. */
  }
  s->previous_nb_mode = used_mode;
  switch (used_mode) {
  case 1u:
    rc = cats_speex_nb1_encode_pcm_packet(narrow, nb, &nbs);
    break;
  case 2u:
    rc = cats_speex_nb2_encode_packet(&s->nb2, narrow, nb, &nbs);
    break;
  case 3u:
    rc = cats_speex_nb3_encode_packet(&s->nb3, narrow, nb, &nbs);
    break;
  case 4u:
    rc = cats_speex_nb4_encode_packet(&s->nb4, narrow, nb, &nbs);
    break;
  default:
    rc = cats_speex_nb8_encode_packet(&s->nb8, narrow, nb, &nbs);
    break;
  }
  if (rc || cats_speex_wb_adaptive_packet(&s->adaptive, nb, nbs, used_mode, lo, hi,
                                          pkt, &sz, &mode1))return CATS_SPEEX_INVALID;
  offset = (((nb[0] >> 3u) & 15u) == 0u ? 5u : cats_speex_wb__nb_bits(used_mode)) + (mode1 ? 36u : 4u);
  {
    double e0 = 1.0, e1 = 0.0;
    float lo_top[160], hi_top[160];
    for (j = 0u; j < 160u; j++) {
      lo_top[j] = 0.5f * (l16[j * 2u] + l16[j * 2u+1u]);
      hi_top[j] = 0.5f * (h16[j * 2u] + h16[j * 2u+1u]);
      e0 += (double)lo_top[j] * lo_top[j];
      e1 += (double)hi_top[j] * hi_top[j];
    }
    top = s->top_mode1 && e1 > 0.06 * e0 && ((nb[0] >> 3u) & 15u) != 0u;
    if (top) {
      uint8_t temp[40];
      size_t n;
      unsigned b, base = cats_speex_wb__nb_bits(used_mode);
      if ((s->joint_top_lsp ?
           cats_speex_wb1_packet_lsp8_joint(nb, nbs, used_mode, lo_top, hi_top,
                                            temp, &n, NULL, NULL) :
           cats_speex_wb1_packet_lsp8(nb, nbs, used_mode, lo_top, hi_top,
                                      temp, &n, NULL, NULL)) || offset + 36u > sizeof(pkt) * 8u ||
          base + 36u > n * 8u)return CATS_SPEEX_INVALID;
      for (b = 0u; b < 36u; b++) {
        unsigned bit = (temp[(base + b) >> 3u] >> (7u-((base + b) & 7u))) & 1u;
        cats_speex__bits_put(pkt, &offset, bit, 1u);
      }
    } else {
      if (offset + 4u > sizeof(pkt) * 8u)return CATS_SPEEX_INVALID;
      cats_speex__bits_put(pkt, &offset, 1u, 1u);
      cats_speex__bits_put(pkt, &offset, 0u, 3u);
    }
  }
  sz = (offset + 7u) / 8u;
  if (s->abr_target_bps) {
    int64_t target = (int64_t)(s->abr_target_bps / 50u);
    unsigned fraction = s->abr_fraction + (s->abr_target_bps % 50u);
    if (fraction >= 50u) {
      target++;
      fraction -= 50u;
    }
    s->abr_fraction = fraction;
    s->abr_balance_bits += target - (int64_t)sz * 8;
    if (s->abr_balance_bits > 4096)s->abr_balance_bits = 4096;
    if (s->abr_balance_bits < -4096)s->abr_balance_bits = -4096;
  }
  rc = cats_speex_ogg_writer_write(&s->ogg, pkt, sz, valid);
  if (!rc) {
    s->wb_mode1_frames += mode1;
    s->uwb_mode1_frames += top;
    s->abr_silent_frames += gated;
  }
  return rc;
}

static inline int cats_speex_uwb_stream_push_s16(cats_speex_uwb_stream *s,
    const int16_t *pcm, size_t samples)
{
  size_t at = 0u;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || (!pcm && samples) ||
      s->total_samples > UINT64_C(65535) * 640u ||
      samples > UINT64_C(65535) * 640u-s->total_samples)
    return CATS_SPEEX_INVALID;
  while (at < samples) {
    size_t n = 640u-s->buffered;
    if (n > samples - at)n = samples - at;
    memcpy(s->pending + s->buffered, pcm + at, n * sizeof(int16_t));
    s->buffered += (unsigned)n;
    at += n;
    s->total_samples += n;
    if (s->buffered == 640u) {
      rc = cats_speex_uwb_stream__frame(s, 640u);
      if (rc) {
        s->broken = 1u;
        return rc;
      }
      s->buffered = 0u;
    }
  }
  return 0;
}

static inline int cats_speex_uwb_stream_finish(cats_speex_uwb_stream *s,
    cats_speex_info *info, unsigned *wb_mode1, unsigned *uwb_mode1)
{
  int rc;
  if (!s || !s->opened || s->finished || s->broken || !s->total_samples)
    return CATS_SPEEX_INVALID;
  if (s->buffered) {
    unsigned valid = s->buffered, i;
    for (i = valid; i < 640u; i++)s->pending[i] = s->pending[valid - 1u];
    rc = cats_speex_uwb_stream__frame(s, valid);
    if (rc) {
      s->broken = 1u;
      return rc;
    }
    s->buffered = 0u;
  }
  rc = cats_speex_ogg_writer_finish(&s->ogg, info);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->finished = 1u;
  if (wb_mode1) * wb_mode1 = s->wb_mode1_frames;
  if (uwb_mode1) * uwb_mode1 = s->uwb_mode1_frames;
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_UWB_STREAM_NATIVE_H_P3 */

#ifdef __cplusplus
}
#endif
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P1

typedef struct cats_speex_multiband_rate_stream {
  union {
    cats_speex_wb_stream wb;
    cats_speex_uwb_stream uwb;
  } encoder;
  int16_t history[512];
  uint64_t received, emitted;
  unsigned input_rate, output_rate, half, opened, finished, broken;
} cats_speex_multiband_rate_stream;

static inline int cats_speex_multiband_rate_stream_open(
  cats_speex_multiband_rate_stream *s, unsigned input_rate,
  unsigned output_rate, unsigned nb_mode, unsigned enable_highband,
  uint32_t serial, cats_speex_page_sink sink, void *user)
{
  int rc;
  if (!s || !sink || input_rate < 8000u || input_rate > 192000u ||
      (output_rate != 16000u && output_rate != 32000u) || enable_highband > 1u ||
      !cats_speex_wb__nb_bits(nb_mode))return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  s->input_rate = input_rate;
  s->output_rate = output_rate;
  s->half = 12u * ((input_rate + output_rate - 1u) / output_rate);
  /* At the source/target rate ceiling, two 144-tap neighborhoods fit in
   * the 512-sample ring, even while the lookahead is still incomplete. */
  if (s->half >= 256u)return CATS_SPEEX_INVALID;
  if (output_rate == 16000u) {
    rc = enable_highband ?
         cats_speex_wb_stream_open_analyzed(&s->encoder.wb, nb_mode, serial, sink, user) :
         cats_speex_wb_stream_open(&s->encoder.wb, nb_mode, serial, sink, user);
  } else {
    rc = cats_speex_uwb_stream_open(&s->encoder.uwb, nb_mode,
                                    enable_highband, serial, sink, user);
  }
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->opened = 1u;
  return CATS_SPEEX_OK;
}

/* 1 sample emitted, 0 waiting for lookahead, negative codec/sink error. */
static inline int cats_speex_multiband_rate_stream__emit(
  cats_speex_multiband_rate_stream *s, int eos)
{
  const double pi = 3.1415926535897932384626433832795;
  uint64_t phase = s->emitted * (uint64_t)s->input_rate;
  uint64_t base = phase / s->output_rate;
  unsigned half = s->half;
  double fraction = (double)(phase % s->output_rate) / (double)s->output_rate;
  double cutoff = 0.46 * (s->input_rate > s->output_rate ?
                          (double)s->output_rate / (double)s->input_rate : 1.0);
  double total = 0.0, sum = 0.0, value;
  int off, rc;
  int16_t pcm;
  if (!s->received || base >= s->received)return 0;
  if (!eos && base + half >= s->received)return 0;
  if (s->input_rate == s->output_rate) {
    pcm = s->history[(unsigned)(base & 511u)];
  } else {
    for (off = -(int)half; off <= (int)half; off++) {
      int64_t ix = (int64_t)base + (int64_t)off;
      double d = fraction - (double)off, w;
      if (fabs(d) >= (double)half)continue;
      w = (d == 0.0 ? 2.0 * cutoff : sin(2.0 * pi * cutoff * d) / (pi * d));
      w *= 0.5 + 0.5 * cos(pi * d / (double)half);
      if (ix < 0)ix = 0;
      if ((uint64_t)ix >= s->received)ix = (int64_t)s->received - 1;
      total += w * (double)s->history[(unsigned)((uint64_t)ix & 511u)];
      sum += w;
    }
    if (!(sum > 0.0) || !isfinite(sum))return CATS_SPEEX_INVALID;
    value = total / sum;
    if (value > 32767.0)value = 32767.0;
    if (value < -32768.0)value = -32768.0;
    pcm = (int16_t)(value >= 0.0 ? value + 0.5 : value - 0.5);
  }
  rc = s->output_rate == 16000u ?
       cats_speex_wb_stream_push_s16(&s->encoder.wb, &pcm, 1u) :
       cats_speex_uwb_stream_push_s16(&s->encoder.uwb, &pcm, 1u);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->emitted++;
  return 1;
}

static inline int cats_speex_multiband_rate_stream_push_s16(
  cats_speex_multiband_rate_stream *s, const int16_t *pcm, size_t frames)
{
  size_t i;
  int rc;
  uint64_t max_in;
  if (!s || !s->opened || s->finished || s->broken || (!pcm && frames))
    return CATS_SPEEX_INVALID;
  /* Prevent overflow and rejection after a partially emitted Ogg stream. */
  max_in = (UINT64_C(65535) * (s->output_rate / 50u) * s->input_rate) / s->output_rate;
  if (s->received > max_in || frames > max_in - s->received)
    return CATS_SPEEX_UNSUPPORTED;
  for (i = 0u; i < frames; i++) {
    s->history[(unsigned)(s->received & 511u)] = pcm[i];
    s->received++;
    do {
      rc = cats_speex_multiband_rate_stream__emit(s, 0);
      if (rc < 0)return rc;
    } while (rc > 0);
  }
  return CATS_SPEEX_OK;
}
#endif /* CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P1 */

#ifndef CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P3
#define CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P3

static inline int cats_speex_multiband_rate_stream_finish(
  cats_speex_multiband_rate_stream *s, cats_speex_info *info)
{
  uint64_t target;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || !s->received)
    return CATS_SPEEX_INVALID;
  target = (s->received * s->output_rate + s->input_rate / 2u) / s->input_rate;
  if (!target || target > UINT64_C(65535) * (s->output_rate / 50u))
    return CATS_SPEEX_UNSUPPORTED;
  while (s->emitted < target) {
    rc = cats_speex_multiband_rate_stream__emit(s, 1);
    if (rc <= 0) {
      s->broken = 1u;
      return rc < 0 ? rc : CATS_SPEEX_INVALID;
    }
  }
  if (s->output_rate == 16000u)
    rc = cats_speex_wb_stream_finish(&s->encoder.wb, info);
  else rc = cats_speex_uwb_stream_finish(&s->encoder.uwb, info, NULL, NULL);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->finished = 1u;
  return CATS_SPEEX_OK;
}
#endif /* CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P3 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_multiband_rate_stream_native.h ---- */
/* dependency provided above: cats_native_speex_multiband_rate_stream_native.h */

/* ---- end cats_native_speex_multiband_rate_stream_native.h ---- */

#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_PACKED_STREAM_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_PACKED_STREAM_NATIVE_H_P1

#endif /* CATS_NATIVE_SPEEX_PACKED_STREAM_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_rate_stream.h ---- */
/* dependency provided above: cats_native_speex_rate_stream.h */

/* ---- end cats_native_speex_rate_stream.h ---- */

#include <math.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB_PACKED_STREAM_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB_PACKED_STREAM_NATIVE_H_P1

#endif /* CATS_NATIVE_SPEEX_NB_PACKED_STREAM_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_SPEEX_BYTE_CHUNKS_NATIVE_H
#define CATS_NATIVE_SPEEX_BYTE_CHUNKS_NATIVE_H
#endif

/* ---- inlined from cats_native_pcm_byte_chunks_native.h ---- */
/* dependency provided above: cats_native_pcm_byte_chunks_native.h */

/* ---- end cats_native_pcm_byte_chunks_native.h ---- */

/* ---- inlined from cats_native_speex_nb_packed_stream_native.h ---- */
/* dependency provided above: cats_native_speex_nb_packed_stream_native.h */

/* ---- end cats_native_speex_nb_packed_stream_native.h ---- */

/* ---- inlined from cats_native_speex_packed_stream_native.h ---- */
/* dependency provided above: cats_native_speex_packed_stream_native.h */

/* ---- end cats_native_speex_packed_stream_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_BYTE_CHUNKS_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_BYTE_CHUNKS_NATIVE_H_P1


#endif /* CATS_NATIVE_SPEEX_BYTE_CHUNKS_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_SPEEX_WB_BEAM_RDO_V815_P1
#define CATS_SPEEX_WB_BEAM_RDO_V815_P1
/* Native multi-subframe highband CELP proxy decoder-in-loop gain search.
 * Unlike the previous greedy search, this keeps the best eight LPC synthesis
 * histories across four 40-sample subframes; all 32 normative 5-bit gain
 * candidates are evaluated at each step. Output is a syntactically valid
 * Speex WB mode-1 packet, but the highband excitation remains approximate.
 * No libspeex is linked. On error the output and size remain unchanged. */
typedef struct cats_speex_wb_beam_v815 {
  double history[8], prev, cost;
  unsigned gain[4];
} cats_speex_wb_beam_v815;
#endif /* CATS_SPEEX_WB_BEAM_RDO_V815_P1 */

#ifndef CATS_SPEEX_WB_BEAM_RDO_V815_P3
#define CATS_SPEEX_WB_BEAM_RDO_V815_P3

/* v822: stateful, optional temporal regularization of the actual
 * 5-bit WB Mode-1 highband gains.  The 4-subframe beam and normative packet
 * packing are identical to v815; only search costs change.  A caller keeps
 * previous_gain across packets (initially 10).  This does not make the
 * approximate folded highband excitation reference-quality Speex. */
static inline int cats_speex_wb1_packet_temporal_gain_rdo(
  const uint8_t *nb, size_t nb_bytes, unsigned nb_mode,
  const float low[160], const float high[160],
  unsigned *previous_gain, double continuity_penalty,
  uint8_t out[40], size_t *out_bytes, double *proxy_sse)
{
  cats_speex_wb_beam_v815 curr[8], next[8];
  cats_speex_wb1_params params;
  uint8_t base[40], stage[40];
  double lsp[8], co[8];
  unsigned sub, k, g, i, ncur = 1u;
  size_t n = 0;
  if (!nb || !low || !high || !out || !out_bytes || !previous_gain ||
      *previous_gain >= 32u || !isfinite(continuity_penalty) ||
      continuity_penalty < 0. || continuity_penalty > 1000000.)return -1;
  for (i = 0u; i < 160u; i++)if (!isfinite(low[i]) || !isfinite(high[i]))return -1;
  if (cats_speex_wb1_packet_lsp8_joint(nb, nb_bytes, nb_mode, low, high,
                                       base, &n, NULL, NULL) || cats_speex_wb1_params_read(base, n, nb_mode, &params) ||
      cats_speex_wb1_highband_lsp(&params, lsp) ||
      cats_speex_wb1_highband_lpc(lsp, co))return -1;
  memset(curr, 0, sizeof(curr));
  for (sub = 0u; sub < 4u; sub++) {
    unsigned available = 0u, c;
    for (c = 0u; c < ncur; c++)for (g = 0u; g < 32u; g++) {
        cats_speex_wb_beam_v815 candidate = curr[c];
        double gain = exp(.125 * ((double)g - 10.0)), err = 0.;
        for (i = 0u; i < 40u; i++) {
          unsigned at = sub * 40u+i;
          double v = .22 * gain * ((double)low[at] - .77 * candidate.prev) *
                     (at & 1u ? -1. : 1.);
          candidate.prev = (double)low[at];
          for (k = 0u; k < 8u; k++)v -= co[k] * candidate.history[k];
          if (!isfinite(v))return -1;
          if (v > 20000.)v = 20000.;
          if (v < -20000.)v = -20000.;
          {
            double delta = v - (double)high[at];
            err += delta * delta;
          }
          for (k = 7u; k > 0u; k--)candidate.history[k] = candidate.history[k - 1u];
          candidate.history[0] = v;
        }
        candidate.gain[sub] = g;
        /* Prior-gain and adjacent-subframe regularization. The
         * CELP packet still carries only the four normative 5-bit indices. */
        {
          unsigned prev = sub ? candidate.gain[sub - 1u] : *previous_gain;
          int delta = (int)g - (int)prev;
          candidate.cost += err + continuity_penalty * (double)(delta * delta);
        }
        /* Deterministic insertion-sort into a fixed-size beam. */
        if (available < 8u || candidate.cost < next[available - 1u].cost) {
          unsigned pos = available < 8u ? available++ : 7u;
          while (pos > 0u && candidate.cost < next[pos - 1u].cost) {
            next[pos] = next[pos - 1u];
            pos--;
          }
          next[pos] = candidate;
        }
      }
    memcpy(curr, next, available * sizeof(*curr));
    ncur = available;
  }
  for (sub = 0u; sub < 4u; sub++)params.gain[sub] = curr[0].gain[sub];
  if (cats_speex_wb1_params_write(base, n, nb_mode, &params, stage, sizeof(stage)))return -1;
  memcpy(out, stage, n);
  *out_bytes = n;
  if (proxy_sse) * proxy_sse = curr[0].cost;
  *previous_gain = curr[0].gain[3u];
  return 0;
}
#endif /* CATS_SPEEX_WB_BEAM_RDO_V815_P3 */
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_SPEEX_F32_NATIVE_V860
#define CATS_SPEEX_F32_NATIVE_V860
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_SPEEX_PCM_VIEW_V890_H
#define CATS_NATIVE_SPEEX_PCM_VIEW_V890_H
#endif

/* ---- inlined from cats_pcm_view_v890.h ---- */
/* dependency provided above: cats_pcm_view_v890.h */

/* ---- end cats_pcm_view_v890.h ---- */

#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_speex.h ---- */

#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* SPDX-License-Identifier: MPL-2.0
 * v1689: bounded variable-block native FLAC/Ogg FLAC encoder.
 * RFC 9639 / Ogg FLAC mapping. All PCM coding is local; no codec SDK.
 * Each call encodes a complete group of samples, or a short final group.
 * Initial and finalized headers are same-length; on nonseekable sinks the
 * initial count (0 if unknown) and unknown MD5/frame sizes remain valid.
 */
#ifndef CATS_FLAC_ADAPTIVE_STREAM_V1689_H
#define CATS_FLAC_ADAPTIVE_STREAM_V1689_H
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_FLAC_STREAM_HEADER_MAX_V1689 119u
#define CATS_FLAC_STREAM_SAMPLE_LIMIT_V1689 UINT64_C(0xfffffffff)


#if defined(CATS_NATIVE_FLAC_IMPLEMENTATION) && defined(CATS_NATIVE_FLAC_PCM_IMPLEMENTATION)


#endif
#ifdef __cplusplus
}
#endif
#endif /* CATS_FLAC_ADAPTIVE_STREAM_V1689_H */

/* SPDX-License-Identifier: MPL-2.0
 * v1690: Ogg FLAC multi-packet streaming pages (RFC 9639 section 10.1,
 * RFC 3533). Reuses the native v1689 adaptive frame planner. A bounded
 * pending page survives group boundaries; no external codec or muxer.
 */
#ifndef CATS_FLAC_OGG_PACK_V1690_H
#define CATS_FLAC_OGG_PACK_V1690_H
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_FLAC_OGG_PAGE_MAX_V1690 65307u


#if defined(CATS_NATIVE_FLAC_IMPLEMENTATION) && defined(CATS_NATIVE_FLAC_PCM_IMPLEMENTATION)


#endif
#ifdef __cplusplus
}
#endif
#endif /* CATS_FLAC_OGG_PACK_V1690_H */

/* SPDX-License-Identifier: MPL-2.0
 * v1690: bounded native FLAC-in-fragmented-ISO-BMFF encoding.
 * One FLAC frame per MP4 sample; one moof/mdat per PCM group.
 * Actual trun per-sample overhead participates in the adaptive search.
 */
#ifndef CATS_FLAC_FMP4_STREAM_V1690_H
#define CATS_FLAC_FMP4_STREAM_V1690_H
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_FLAC_FMP4_HEADER_MAX_V1690 1024u
#define CATS_FLAC_FMP4_FRAGMENT_FIXED_V1690 96u


#if defined(CATS_NATIVE_FLAC_IMPLEMENTATION) && defined(CATS_NATIVE_FLAC_PCM_IMPLEMENTATION)


#endif
#ifdef __cplusplus
}
#endif
#endif /* CATS_FLAC_FMP4_STREAM_V1690_H */

/* SPDX-License-Identifier: MPL-2.0
 * v1773: bounded, seek-indexed variable-group native FLAC encoder.
 * RFC 9639 8.5: offsets are relative to the first audio frame; unused
 * reserved entries are trailing placeholders. The caller owns point storage.
 */
#ifndef CATS_FLAC_INDEX_STREAM_V1773_H
#define CATS_FLAC_INDEX_STREAM_V1773_H
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_FLAC_INDEX_MAX_SLOTS_V1773 (0xffffffu/18u)


#if defined(CATS_NATIVE_FLAC_IMPLEMENTATION) && defined(CATS_NATIVE_FLAC_PCM_IMPLEMENTATION)


#endif
#ifdef __cplusplus
}
#endif
#endif /* CATS_FLAC_INDEX_STREAM_V1773_H */

#endif /* CATS_FLAC_SINGLE_DISTRIBUTION_V961 */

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
/* ---- fast LPC encoder (v1) ------------------------------------------------
 * Windowed-autocorrelation LPC (Tukey 0.5), Levinson-Durbin, order search by
 * estimated size with a final exact check, fixed predictors, Rice partitions
 * 0..8 chosen from partition sums, wasted-bit detection and adaptive
 * L/R, L/S, R/S, M/S selection. Table-driven CRC16 and a 64-bit bit writer;
 * no per-sample function calls. Output is plain FLAC (RFC 9639) and decodes
 * with any decoder. Supports 4..24 bit PCM, 1..8 channels.
 */
#ifndef CATS_FLAC_FAST_V1
#define CATS_FLAC_FAST_V1
#define CATS_FLACF_MAX_ORDER 32
#define CATS_FLACF_MAX_PART 8
typedef struct cats_flacf_bw {
  uint8_t *p;
  size_t n;
  uint64_t acc;
  unsigned nb;
} cats_flacf_bw;
static inline void cats_flacf_put(cats_flacf_bw *b, unsigned n, uint32_t v)
{
  b->acc = (b->acc << n) | v;
  b->nb += n;
  while (b->nb >= 8) {
    b->nb -= 8;
    b->p[b->n++] = (uint8_t)(b->acc >> b->nb);
  }
}
static inline void cats_flacf_puts(cats_flacf_bw *b, unsigned n, int32_t v)
{
  if (n < 32) {
    cats_flacf_put(b, n, (uint32_t)v & ((1u << n) - 1u));
  } else {
    cats_flacf_put(b, 32, (uint32_t)v);
  }
}
static inline void cats_flacf_rice(cats_flacf_bw *b, uint32_t u, unsigned k)
{
  uint32_t q = u >> k;
  if (q + 1 + k <= 32 && q < 31) {
    cats_flacf_put(b, q + 1 + k, (1u << k) | (u & ((1u << k) - 1u)));
  } else {
    while (q >= 32) {
      cats_flacf_put(b, 32, 0);
      q -= 32;
    }
    cats_flacf_put(b, q + 1, 1);
    if (k) {
      cats_flacf_put(b, k, u & ((1u << k) - 1u));
    }
  }
}
static inline uint32_t cats_flacf_zz(int32_t v)
{
  return ((uint32_t)v << 1) ^ (uint32_t)(v >> 31);
}
typedef struct cats_flacf_plan {
  unsigned type;          /* 0 const, 1 verbatim, 2 fixed, 3 lpc */
  unsigned order, wasted, prec, shift, po;
  int32_t coef[CATS_FLACF_MAX_ORDER];
  uint8_t k[1u << CATS_FLACF_MAX_PART];
  uint64_t bits;          /* estimated subframe size */
} cats_flacf_plan;
typedef struct cats_flacf_ctx {
  unsigned maxo, bs, win_n, level;
  double *win, *w;
  int32_t *res;
  uint32_t *sums_mem;
  int32_t *sh;           /* wasted-shifted copy */
  uint16_t crc16[256];
} cats_flacf_ctx;

/* estimated rice bits of m residuals summing to s (zigzag) with best k */
static inline uint64_t cats_flacf_part_bits(uint64_t s, uint64_t m, unsigned *kbest)
{
  unsigned k0 = 0, k, best = 0;
  uint64_t bb = UINT64_MAX;
  if (!m) {
    *kbest = 0;
    return 0;
  }
  while (k0 < 29 && (m << (k0 + 1)) <= s) {
    k0++;
  }
  for (k = k0 ? k0 - 1 : 0; k <= k0 + 1 && k <= 30; k++) {
    uint64_t bits = m * (k + 1) + (s >> k);
    if (bits < bb) {
      bb = bits;
      best = k;
    }
  }
  *kbest = best;
  return bb;
}
/* Rice partitioning of res[order..n). Returns estimated bits, fills po and k[]. */
static inline uint64_t cats_flacf_partition(const int32_t *res, unsigned n, unsigned order, unsigned *po_out,
    uint8_t *kout)
{
  uint64_t sums[CATS_FLACF_MAX_PART + 1][1u << CATS_FLACF_MAX_PART];
  unsigned pmax = 0, po, j, parts, m0;
  uint64_t best = UINT64_MAX;
  while (pmax < CATS_FLACF_MAX_PART && !(n & ((1u << (pmax + 1)) - 1u)) && (n >> (pmax + 1)) > order) {
    pmax++;
  }
  parts = 1u << pmax;
  m0 = n >> pmax;
  for (j = 0; j < parts; j++) {
    unsigned a = j * m0 + (j == 0 ? order : 0), e = (j + 1) * m0, i;
    uint64_t s = 0;
    for (i = a; i < e; i++) {
      s += cats_flacf_zz(res[i]);
    }
    sums[pmax][j] = s;
  }
  for (po = pmax; po > 0; po--) {
    for (j = 0; j < (1u << (po - 1)); j++) {
      sums[po - 1][j] = sums[po][2 * j] + sums[po][2 * j + 1];
    }
  }
  *po_out = 0;
  for (po = 0; po <= pmax; po++) {
    uint64_t total = 0;
    unsigned cnt = 1u << po, m = n >> po;
    for (j = 0; j < cnt; j++) {
      unsigned kk;
      uint64_t mm = m - (j == 0 ? order : 0);
      total += 4 + cats_flacf_part_bits(sums[po][j], mm, &kk);
    }
    if (total < best) {
      best = total;
      *po_out = po;
    }
  }
  {
    unsigned cnt = 1u << *po_out, m = n >> *po_out;
    for (j = 0; j < cnt; j++) {
      unsigned kk;
      cats_flacf_part_bits(sums[*po_out][j], m - (j == 0 ? order : 0), &kk);
      kout[j] = (uint8_t)kk;
    }
  }
  return best;
}
/* fixed predictor residual; returns 0 on overflow */
static inline void cats_flacf_fixed_res(const int32_t *x, unsigned n, unsigned order, int32_t *res)
{
  unsigned i;
  switch (order) {
  case 0:
    for (i = 0; i < n; i++) res[i] = x[i];
    break;
  case 1:
    for (i = 1; i < n; i++) res[i] = x[i] - x[i - 1];
    break;
  case 2:
    for (i = 2; i < n; i++) res[i] = x[i] - 2 * x[i - 1] + x[i - 2];
    break;
  case 3:
    for (i = 3; i < n; i++) res[i] = x[i] - 3 * x[i - 1] + 3 * x[i - 2] - x[i - 3];
    break;
  default:
    for (i = 4; i < n; i++) res[i] = x[i] - 4 * x[i - 1] + 6 * x[i - 2] - 4 * x[i - 3] + x[i - 4];
    break;
  }
}
static inline int cats_flacf_lpc_res(const int32_t *x, unsigned n, const int32_t *q, unsigned order, unsigned shift,
    int32_t *res)
{
  unsigned i, j;
  for (i = order; i < n; i++) {
    int64_t s = 0;
    int64_t r;
    for (j = 0; j < order; j++) {
      s += (int64_t)q[j] * x[i - 1 - j];
    }
    r = (int64_t)x[i] - (s >> shift);
    if (r > 0x7fffffffLL || r < -0x7fffffffLL) {
      return 0;
    }
    res[i] = (int32_t)r;
  }
  return 1;
}
static inline void cats_flacf_ctx_free(cats_flacf_ctx *c)
{
  if (c) {
    free(c->win);
    free(c->w);
    free(c->res);
    free(c->sh);
  }
}
static inline int cats_flacf_ctx_init(cats_flacf_ctx *c, unsigned bs, unsigned level)
{
  static const unsigned maxo[9] = {0, 4, 6, 8, 8, 10, 12, 12, 16};
  unsigned i, j;
  memset(c, 0, sizeof *c);
  c->bs = bs;
  c->level = level > 8 ? 8 : level;
  c->maxo = maxo[c->level];
  c->win = (double *)malloc(bs * sizeof(double));
  c->w = (double *)malloc(bs * sizeof(double));
  c->res = (int32_t *)malloc(bs * sizeof(int32_t));
  c->sh = (int32_t *)malloc(bs * sizeof(int32_t));
  if (!c->win || !c->w || !c->res || !c->sh) {
    cats_flacf_ctx_free(c);
    return -1;
  }
  for (i = 0; i < 256; i++) {
    unsigned v = i << 8;
    for (j = 0; j < 8; j++) {
      v = (v << 1) ^ ((v & 0x8000u) ? 0x8005u : 0u);
    }
    c->crc16[i] = (uint16_t)v;
  }
  return 0;
}
static inline void cats_flacf_window(cats_flacf_ctx *c, unsigned n)
{
  /* Tukey(0.5): cosine tapers over a quarter of the block at each end */
  unsigned i, t = n / 4;
  for (i = 0; i < n; i++) {
    double v = 1.0;
    if (t) {
      if (i < t) {
        v = 0.5 - 0.5 * cos(3.14159265358979323846 * (double)i / (double)t);
      } else if (i >= n - t) {
        v = 0.5 - 0.5 * cos(3.14159265358979323846 * (double)(n - 1 - i) / (double)t);
      }
    }
    c->win[i] = v;
  }
}
/* Choose the cheapest subframe for x[0..n) at `bps` bits. */
static inline void cats_flacf_choose(cats_flacf_ctx *c, const int32_t *xin, unsigned n, unsigned bps,
    cats_flacf_plan *best)
{
  const int32_t *x = xin;
  unsigned i, j, o, wasted = 0, maxo = c->maxo;
  uint32_t orv = 0;
  int32_t *res = c->res;
  cats_flacf_plan cur;
  memset(best, 0, sizeof *best);
  for (i = 0; i < n; i++) {
    orv |= (uint32_t)xin[i];
  }
  best->type = 0;
  best->bits = 8 + bps;
  if (!orv) {
    return;
  }
  {
    int same = 1;
    for (i = 1; i < n; i++) {
      if (xin[i] != xin[0]) {
        same = 0;
        break;
      }
    }
    if (same) {
      return;
    }
  }
  while (!(orv & 1u) && wasted + 1 < bps) {
    orv >>= 1;
    wasted++;
  }
  if (wasted) {
    for (i = 0; i < n; i++) {
      c->sh[i] = xin[i] >> wasted;
    }
    x = c->sh;
    bps -= wasted;
  }
  best->type = 1;
  best->wasted = wasted;
  best->bits = 8 + (wasted ? wasted + 0 : 0) + (uint64_t)n * bps;
  if (maxo + 1 > n) {
    maxo = n > 1 ? n - 1 : 0;
  }
  /* fixed predictors 0..4 */
  for (o = 0; o <= 4 && o < n; o++) {
    uint64_t bits;
    unsigned po;
    cats_flacf_fixed_res(x, n, o, res);
    bits = 8 + wasted + (uint64_t)o * bps + 6 + cats_flacf_partition(res, n, o, &po, cur.k);
    if (bits < best->bits) {
      best->type = 2;
      best->order = o;
      best->wasted = wasted;
      best->po = po;
      best->bits = bits;
      memcpy(best->k, cur.k, (size_t)1u << po);
    }
  }
  if (maxo >= 1 && n > 32) {
    double ac[CATS_FLACF_MAX_ORDER + 1], lp[CATS_FLACF_MAX_ORDER + 1][CATS_FLACF_MAX_ORDER + 1];
    double err[CATS_FLACF_MAX_ORDER + 1], a[CATS_FLACF_MAX_ORDER + 1], t[CATS_FLACF_MAX_ORDER + 1];
    unsigned cand[4], ncand = 0, prec, bestest = 1;
    double bestbits = 1e300;
    if (n != c->win_n) {
      cats_flacf_window(c, n);
      c->win_n = n;
    }
    for (i = 0; i < n; i++) {
      c->w[i] = (double)x[i] * c->win[i];
    }
    for (j = 0; j <= maxo; j++) {
      double s = 0;
      for (i = j; i < n; i++) {
        s += c->w[i] * c->w[i - j];
      }
      ac[j] = s;
    }
    if (ac[0] <= 0.0) {
      return;
    }
    ac[0] *= 1.0 + 1e-9;
    /* Levinson-Durbin */
    memset(a, 0, sizeof a);
    err[0] = ac[0];
    for (o = 1; o <= maxo; o++) {
      double r = -ac[o], k;
      for (j = 1; j < o; j++) {
        r -= a[j] * ac[o - j];
      }
      k = r / err[o - 1];
      for (j = 1; j < o; j++) {
        t[j] = a[j] + k * a[o - j];
      }
      for (j = 1; j < o; j++) {
        a[j] = t[j];
      }
      a[o] = k;
      err[o] = err[o - 1] * (1.0 - k * k);
      if (err[o] <= 0.0) {
        err[o] = 1e-30;
      }
      for (j = 1; j <= o; j++) {
        lp[o][j - 1] = -a[j];
      }
    }
    for (o = 1; o <= maxo; o++) {
      double bps_est = 0.5 * log(err[o] / (double)n * 1.0 + 1e-9) / 0.69314718056 + 0.0;
      double total;
      if (bps_est < 0.0) {
        bps_est = 0.0;
      }
      total = bps_est * (double)(n - o) + (double)o * (bps + 15);
      if (total < bestbits) {
        bestbits = total;
        bestest = o;
      }
    }
    cand[ncand++] = bestest;
    if (c->level >= 3) {
      unsigned o2 = bestest + (bestest + 3 <= maxo ? 3 : 0), o3 = bestest > 3 ? bestest - 3 : 0;
      if (o2 != bestest) cand[ncand++] = o2;
      if (o3 && o3 != bestest) cand[ncand++] = o3;
    }
    if (c->level >= 6 && maxo > bestest && bestest + 1 != cand[ncand - 1]) {
      cand[ncand++] = bestest + 1 <= maxo ? bestest + 1 : bestest;
    }
    prec = bps >= 20 ? 15 : (bps >= 16 ? 14 : 13);
    for (j = 0; j < ncand; j++) {
      unsigned order = cand[j], shift, e, po, p;
      double cmax = 0.0, errq = 0.0;
      int32_t q[CATS_FLACF_MAX_ORDER];
      uint64_t bits;
      int ex;
      for (i = 0; i < order; i++) {
        double v = fabs(lp[order][i]);
        if (v > cmax) cmax = v;
      }
      if (cmax <= 0.0) continue;
      (void)frexp(cmax, &ex);
      e = (unsigned)(ex > 0 ? ex : 0);
      p = prec;
      if (p < e + 2) continue;
      shift = p - 1 - e;
      if (ex <= 0) shift = p - 1;
      if (shift > 15) shift = 15;
      for (i = 0; i < order; i++) {
        double v = lp[order][i] * (double)(1u << shift) + errq;
        long qi = lround(v);
        long lim = (1L << (p - 1));
        if (qi >= lim) qi = lim - 1;
        if (qi < -lim) qi = -lim;
        errq = v - (double)qi;
        q[i] = (int32_t)qi;
      }
      if (!cats_flacf_lpc_res(x, n, q, order, shift, res)) continue;
      bits = 8 + wasted + (uint64_t)order * bps + 9 + (uint64_t)order * p + 6 +
             cats_flacf_partition(res, n, order, &po, cur.k);
      if (bits < best->bits) {
        best->type = 3;
        best->order = order;
        best->wasted = wasted;
        best->prec = p;
        best->shift = shift;
        best->po = po;
        best->bits = bits;
        memcpy(best->coef, q, order * sizeof(int32_t));
        memcpy(best->k, cur.k, (size_t)1u << po);
      }
    }
  }
}
/* write one subframe; x is the unshifted channel */
static inline void cats_flacf_write_sub(cats_flacf_ctx *c, cats_flacf_bw *b, const int32_t *xin, unsigned n,
    unsigned bps, const cats_flacf_plan *pl)
{
  const int32_t *x = xin;
  unsigned i, bits = bps - pl->wasted, order = pl->order;
  cats_flacf_put(b, 1, 0);
  if (pl->type == 0) {
    cats_flacf_put(b, 6, 0);
  } else if (pl->type == 1) {
    cats_flacf_put(b, 6, 1);
  } else if (pl->type == 2) {
    cats_flacf_put(b, 6, 8 + order);
  } else {
    cats_flacf_put(b, 6, 32 + order - 1);
  }
  if (pl->wasted) {
    cats_flacf_put(b, 1, 1);
    for (i = 0; i + 1 < pl->wasted; i++) {
      cats_flacf_put(b, 1, 0);
    }
    cats_flacf_put(b, 1, 1);
    for (i = 0; i < n; i++) {
      c->sh[i] = xin[i] >> pl->wasted;
    }
    x = c->sh;
  } else {
    cats_flacf_put(b, 1, 0);
  }
  if (pl->type == 0) {
    cats_flacf_puts(b, bits, x[0]);
    return;
  }
  if (pl->type == 1) {
    for (i = 0; i < n; i++) {
      cats_flacf_puts(b, bits, x[i]);
    }
    return;
  }
  for (i = 0; i < order; i++) {
    cats_flacf_puts(b, bits, x[i]);
  }
  if (pl->type == 3) {
    cats_flacf_put(b, 4, pl->prec - 1);
    cats_flacf_put(b, 5, pl->shift);
    for (i = 0; i < order; i++) {
      cats_flacf_puts(b, pl->prec, pl->coef[i]);
    }
    cats_flacf_lpc_res(x, n, pl->coef, order, pl->shift, c->res);
  } else {
    cats_flacf_fixed_res(x, n, order, c->res);
  }
  {
    unsigned po = pl->po, parts = 1u << po, m = n >> po, j, method = 0;
    for (j = 0; j < parts; j++) {
      if (pl->k[j] > 14) method = 1;
    }
    cats_flacf_put(b, 2, method);
    cats_flacf_put(b, 4, po);
    for (j = 0; j < parts; j++) {
      unsigned a = j * m + (j == 0 ? order : 0), e = (j + 1) * m, k = pl->k[j];
      cats_flacf_put(b, method ? 5 : 4, k);
      for (i = a; i < e; i++) {
        cats_flacf_rice(b, cats_flacf_zz(c->res[i]), k);
      }
    }
  }
}
static inline unsigned cats_flacf_utf8(uint8_t *o, uint64_t v)
{
  if (v < 0x80) {
    o[0] = (uint8_t)v;
    return 1;
  }
  {
    unsigned n = v < 0x800 ? 2 : v < 0x10000 ? 3 : v < 0x200000 ? 4 : v < 0x4000000 ? 5 : v < 0x80000000ULL ? 6 : 7;
    unsigned i;
    o[0] = (uint8_t)((0xFF00u >> n) & 0xFFu) | (uint8_t)(v >> (6 * (n - 1)));
    for (i = 1; i < n; i++) {
      o[i] = (uint8_t)(0x80u | ((v >> (6 * (n - 1 - i))) & 0x3Fu));
    }
    return n;
  }
}
/* PCM -> FLAC file. level 0..8 (default 5). Returns 0 or a CATS_ERR_* code. */
static inline int cats_flac_fast_encode(const int32_t *pcm, size_t frames, unsigned channels, unsigned bits,
    unsigned rate, unsigned level, uint8_t *out, size_t cap, size_t *used)
{
  cats_flacf_ctx c;
  unsigned bs = rate > 48000 ? 8192 : 4096, ch, i;
  size_t pos = 42, f0, nframes = 0, minfs = (size_t)-1, maxfs = 0;
  uint8_t *scratch;
  int32_t *chan[4];
  cats_native_flac_pcm__md5 md5;
  uint8_t hash[16];
  int rc = 0;
  uint64_t frame_no = 0;
  if (used) {
    *used = 0;
  }
  if (!out || !used || (!pcm && frames) || channels < 1 || channels > 8 || bits < 4 || bits > 24 || !rate ||
      rate > 655350u) {
    return CATS_ERR_ARG;
  }
  if (frames && frames > SIZE_MAX / channels / 4) {
    return CATS_ERR_ARG;
  }
  {
    int32_t lo = -(int32_t)(1 << (bits - 1)), hi = (1 << (bits - 1)) - 1;
    size_t k;
    for (k = 0; k < frames * channels; k++) {
      if (pcm[k] < lo || pcm[k] > hi) {
        return CATS_ERR_ARG;
      }
    }
  }
  if (cats_flacf_ctx_init(&c, bs, level)) {
    return CATS_ERR_NOMEM;
  }
  for (i = 0; i < 4; i++) chan[i] = NULL;
  for (i = 0; i < (channels == 2 ? 4u : channels); i++) {
    if (i < 4) {
      chan[i] = (int32_t *)malloc(bs * sizeof(int32_t));
      if (!chan[i]) {
        rc = CATS_ERR_NOMEM;
      }
    }
  }
  scratch = (uint8_t *)malloc((size_t)bs * channels * 5 + 1024);
  if (!scratch || rc) {
    rc = CATS_ERR_NOMEM;
    goto done;
  }
  if (cats_native_flac_streaminfo(out, rate, channels, bits, frames, bs)) {
    rc = CATS_ERR_ARG;
    goto done;
  }
  cats_native_flac_pcm__md5_init(&md5);
  for (f0 = 0; f0 < frames; f0 += bs, frame_no++) {
    unsigned n = (unsigned)(frames - f0 < bs ? frames - f0 : bs);
    cats_flacf_bw b;
    cats_flacf_plan plan[8];
    unsigned mode = 0;      /* 0 independent, 8 L/S, 9 R/S, 10 M/S */
    unsigned hdr_ch = channels - 1;
    const int32_t *sub[8];
    unsigned subbps[8];
    uint32_t crc8 = 0;
    size_t hdr_len, fs, k;
    const int32_t *src = pcm + f0 * channels;
    int32_t *mix = NULL;
    /* de-interleave */
    if (channels <= 4 && channels != 2) {
      for (i = 0; i < channels; i++) {
        for (k = 0; k < n; k++) chan[i][k] = src[k * channels + i];
        sub[i] = chan[i];
        subbps[i] = bits;
      }
    } else if (channels == 2) {
      int32_t *L = chan[0], *R = chan[1], *M = chan[2], *S = chan[3];
      for (k = 0; k < n; k++) {
        L[k] = src[2 * k];
        R[k] = src[2 * k + 1];
        M[k] = (L[k] + R[k]) >> 1;
        S[k] = L[k] - R[k];
      }
      sub[0] = L; sub[1] = R; subbps[0] = subbps[1] = bits;
    } else {
      mix = (int32_t *)malloc((size_t)n * channels * sizeof(int32_t));
      if (!mix) {
        rc = CATS_ERR_NOMEM;
        goto done;
      }
      for (i = 0; i < channels; i++) {
        for (k = 0; k < n; k++) mix[(size_t)i * n + k] = src[k * channels + i];
        sub[i] = mix + (size_t)i * n;
        subbps[i] = bits;
      }
    }
    if (channels == 2 && n > 16) {
      /* cheap order-2 estimate decides the stereo mode */
      double e[4];
      unsigned m;
      int32_t *chs[4];
      chs[0] = chan[0]; chs[1] = chan[1]; chs[2] = chan[2]; chs[3] = chan[3];
      for (m = 0; m < 4; m++) {
        uint64_t s = 0;
        for (k = 2; k < n; k++) {
          int32_t r = chs[m][k] - 2 * chs[m][k - 1] + chs[m][k - 2];
          s += (uint64_t)(r < 0 ? -r : r);
        }
        e[m] = (double)(n - 2) * log2((double)s / (double)(n - 2) + 1.0);
      }
      {
        double lr = e[0] + e[1], ls = e[0] + e[3], rs = e[1] + e[3], ms = e[2] + e[3], bst = lr;
        if (ls < bst) { bst = ls; mode = 8; }
        if (rs < bst) { bst = rs; mode = 9; }
        if (ms < bst) { bst = ms; mode = 10; }
      }
      if (c.level >= 7) {
        cats_flacf_plan p4[4];
        uint64_t bst = UINT64_MAX, t;
        unsigned mm;
        for (m = 0; m < 4; m++) cats_flacf_choose(&c, chan[m], n, bits + (m == 3), &p4[m]);
        for (mm = 0; mm < 4; mm++) {
          static const unsigned a[4] = {0, 0, 1, 2}, bb[4] = {1, 3, 3, 3};
          static const unsigned md[4] = {0, 8, 9, 10};
          t = p4[a[mm]].bits + p4[bb[mm]].bits;
          if (t < bst) { bst = t; mode = md[mm]; }
        }
      }
      if (mode == 0)      { sub[0] = chan[0]; sub[1] = chan[1]; subbps[0] = bits; subbps[1] = bits; }
      else if (mode == 8) { sub[0] = chan[0]; sub[1] = chan[3]; subbps[0] = bits; subbps[1] = bits + 1; }
      else if (mode == 9) { sub[0] = chan[3]; sub[1] = chan[1]; subbps[0] = bits + 1; subbps[1] = bits; }
      else                { sub[0] = chan[2]; sub[1] = chan[3]; subbps[0] = bits; subbps[1] = bits + 1; }
      hdr_ch = mode ? mode : 1;
    }
    for (i = 0; i < channels; i++) {
      cats_flacf_choose(&c, sub[i], n, subbps[i], &plan[i]);
    }
    /* frame header */
    b.p = scratch;
    b.n = 0;
    b.acc = 0;
    b.nb = 0;
    {
      unsigned bsc = n == 192 ? 1 : n == 576 ? 2 : n == 1152 ? 3 : n == 2304 ? 4 : n == 4608 ? 5 : n == 256 ? 8 :
                     n == 512 ? 9 : n == 1024 ? 10 : n == 2048 ? 11 : n == 4096 ? 12 : n == 8192 ? 13 :
                     n == 16384 ? 14 : n == 32768 ? 15 : n <= 256 ? 6 : 7;
      unsigned bpc = bits == 8 ? 1 : bits == 12 ? 2 : bits == 16 ? 4 : bits == 20 ? 5 : bits == 24 ? 6 : 0;
      uint8_t u[8];
      unsigned un = cats_flacf_utf8(u, frame_no), z;
      cats_flacf_put(&b, 16, 0xFFF8u);
      cats_flacf_put(&b, 4, bsc);
      cats_flacf_put(&b, 4, 0);
      cats_flacf_put(&b, 4, hdr_ch);
      cats_flacf_put(&b, 3, bpc);
      cats_flacf_put(&b, 1, 0);
      for (z = 0; z < un; z++) cats_flacf_put(&b, 8, u[z]);
      if (bsc == 6) cats_flacf_put(&b, 8, n - 1);
      if (bsc == 7) cats_flacf_put(&b, 16, n - 1);
    }
    hdr_len = b.n;
    for (k = 0; k < hdr_len; k++) {
      unsigned bit;
      crc8 ^= scratch[k];
      for (bit = 0; bit < 8; bit++) crc8 = ((crc8 << 1) ^ ((crc8 & 0x80) ? 7u : 0u)) & 0xFFu;
    }
    cats_flacf_put(&b, 8, crc8);
    for (i = 0; i < channels; i++) {
      cats_flacf_write_sub(&c, &b, sub[i], n, subbps[i], &plan[i]);
    }
    if (b.nb) {
      cats_flacf_put(&b, 8 - b.nb, 0);
    }
    {
      unsigned crc = 0;
      for (k = 0; k < b.n; k++) {
        crc = ((crc << 8) ^ c.crc16[((crc >> 8) ^ scratch[k]) & 0xFFu]) & 0xFFFFu;
      }
      scratch[b.n++] = (uint8_t)(crc >> 8);
      scratch[b.n++] = (uint8_t)crc;
    }
    fs = b.n;
    if (fs > cap - pos) {
      rc = CATS_ERR_ENCODE;
      free(mix);
      goto done;
    }
    memcpy(out + pos, scratch, fs);
    pos += fs;
    nframes++;
    if (fs < minfs) minfs = fs;
    if (fs > maxfs) maxfs = fs;
    /* MD5 of the original little-endian samples */
    {
      unsigned w = (bits + 7) / 8;
      uint8_t buf[4096];
      size_t m = 0, t2;
      for (t2 = 0; t2 < (size_t)n * channels; t2++) {
        uint32_t v = (uint32_t)src[t2];
        unsigned z;
        if (m + 4 > sizeof buf) {
          cats_native_flac_pcm__md5_update(&md5, buf, m);
          m = 0;
        }
        for (z = 0; z < w; z++) buf[m++] = (uint8_t)(v >> (8 * z));
      }
      if (m) cats_native_flac_pcm__md5_update(&md5, buf, m);
    }
    free(mix);
  }
  cats_native_flac_pcm__md5_end(&md5, hash);
  memcpy(out + 26, hash, 16);
  if (nframes) {
    out[12] = (uint8_t)(minfs >> 16); out[13] = (uint8_t)(minfs >> 8); out[14] = (uint8_t)minfs;
    out[15] = (uint8_t)(maxfs >> 16); out[16] = (uint8_t)(maxfs >> 8); out[17] = (uint8_t)maxfs;
  }
  *used = pos;
done:
  for (i = 0; i < 4; i++) free(chan[i]);
  free(scratch);
  cats_flacf_ctx_free(&c);
  return rc;
}
#endif /* CATS_FLAC_FAST_V1 */

#ifndef CATS_FLAC_API_V1
#define CATS_FLAC_API_V1

typedef struct cats_flac__sink {
  cats_audio *a;
  size_t cap;
} cats_flac__sink;
static inline int cats_flac__collect(void *u, const int32_t *p, unsigned frames, unsigned ch)
{
  cats_flac__sink *s = (cats_flac__sink *)u;
  cats_audio *a = s->a;
  if (!ch || frames > SIZE_MAX / sizeof(int32_t) / ch ||
      a->frames > SIZE_MAX / sizeof(int32_t) / ch - frames) return -1;
  if ((a->frames + frames) * ch > s->cap) {
    size_t c = s->cap ? s->cap : (size_t)1 << 16;
    int32_t *t;
    while (c < (a->frames + frames) * ch) {
      if (c > SIZE_MAX / sizeof(int32_t) / 2) {
        c = (a->frames + frames) * ch;
        break;
      }
      c *= 2;
    }
    t = (int32_t *)realloc(a->pcm, c * sizeof(int32_t));
    if (!t) {
      return -1;
    }
    a->pcm = t;
    s->cap = c;
  }
  memcpy(a->pcm + a->frames * ch, p, (size_t)frames * ch * sizeof(int32_t));
  a->frames += frames;
  return 0;
}
/* Use the same FLAC-relative offsets in the stream and whole-file readers. */
static inline int cats_flac__skip_id3(const uint8_t **src, size_t *n)
{
  const uint8_t *p = *src;
  while (*n >= 10 && !memcmp(p, "ID3", 3)) {
    if (p[3] < 2 || p[3] > 4 || p[4] == 255 || ((p[6]|p[7]|p[8]|p[9]) & 128)) return -1;
    size_t len = 10u + ((size_t)p[6] << 21) + ((size_t)p[7] << 14) + ((size_t)p[8] << 7) + p[9];
    if (len > *n) return -1;
    if (p[3] == 4 && (p[5] & 16)) {
      if (*n - len < 10 || memcmp(p + len, "3DI", 3) || memcmp(p + len + 3, p + 3, 7)) return -1;
      len += 10;
    }
    p += len;
    *n -= len;
  }
  *src = p;
  return 0;
}

static inline int cats_flac__ogg_audio(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_native_ogg_page page;
  cats_native_ogg_flac_info info;
  unsigned rate, ch, bits, block;
  uint64_t total;
  size_t at = 0, partial = 0, longest = 0;
  if (cats_native_ogg_parse(src, n, &page, 1) || page.payload_size < 51 ||
      memcmp(page.payload, "\177FLAC", 5) ||
      cats_native_flac_read_streaminfo(page.payload + 9, page.payload_size - 9,
                                      &rate, &ch, &bits, &total, &block) ||
      !ch || ch > 8 || block < 16) return CATS_ERR_FORMAT;
  /* Count continued packets too. The actual decode checks every page CRC. */
  while (at < n) {
    if (cats_native_ogg_parse(src + at, n - at, &page, 0)) return CATS_ERR_DECODE;
    for (unsigned i = 0; i < page.segments; ++i) {
      partial += page.laces[i];
      if (page.laces[i] < 255) {
        if (partial > longest) longest = partial;
        partial = 0;
      }
    }
    at += page.page_size;
  }
  if (!total) total = page.granule;
  if (!longest || partial || !total || total > ((size_t)1 << 28) / ch ||
      !(page.flags & 4) || page.granule != total) return CATS_ERR_DECODE;
  size_t count = (size_t)total * ch, sc = (size_t)block * ch;
  uint8_t *packet = (uint8_t *)malloc(longest);
  int64_t *scratch = (int64_t *)malloc(sc * sizeof *scratch);
  int32_t *pcm = (int32_t *)malloc(count * sizeof *pcm);
  int rc = CATS_ERR_NOMEM;
  if (packet && scratch && pcm) {
    rc = cats_flac_ogg_decode(src, n, packet, longest, scratch, sc, pcm, count, &info);
    if (!rc && info.sample_frames == total) {
      out->pcm = pcm;
      out->frames = info.sample_frames;
      out->channels = info.channels;
      out->bits = info.bits;
      out->sample_rate = info.rate;
    } else rc = CATS_ERR_DECODE;
  }
  free(packet);
  free(scratch);
  if (rc) free(pcm);
  return rc;
}

static inline int cats_flac_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_native_flac_pcm_info fi;
  cats_flac__sink fs;
  size_t sc;
  int64_t *scratch;
  int32_t *tmp;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (cats_flac__skip_id3(&src, &n)) return CATS_ERR_FORMAT;
  if (n >= 4 && !memcmp(src, "OggS", 4)) return cats_flac__ogg_audio(src, n, out);
  if (n >= 12 && !memcmp(src + 4, "ftyp", 4)) {
    /* Keep the PCM produced during packet validation. Never publish partial
     * output when a later frame, timing entry or STREAMINFO digest fails. */
    size_t used;
    fs.a = out;
    fs.cap = 0;
    rc = cats_flac__mp4_walk(src, n, NULL, n, &used, cats_flac__collect, &fs, &fi);
    if (rc) {
      cats_audio_free(out);
      memset(out, 0, sizeof *out);
      return rc == CATS_NATIVE_FLAC_PCM_SINK ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
    }
    out->channels = fi.channels;
    out->sample_rate = fi.rate;
    out->bits = fi.bits;
    return CATS_OK;
  }
  if (n < 4 || memcmp(src, "fLaC", 4)) {
    return CATS_ERR_FORMAT;
  }
  memset(&fi, 0, sizeof fi);
  if (cats_native_flac_read_streaminfo(src, n, &fi.rate, &fi.channels, &fi.bits, &fi.declared_frames, &fi.max_block) ||
      !fi.channels || fi.channels > 8) {
    return CATS_ERR_DECODE;
  }
  sc = (size_t)fi.channels * 65536;
  scratch = (int64_t *)malloc(sc * sizeof(int64_t));
  tmp = (int32_t *)malloc(sc * sizeof(int32_t));
  if (!scratch || !tmp) {
    free(scratch);
    free(tmp);
    return CATS_ERR_NOMEM;
  }
  fs.a = out;
  fs.cap = 0;
  /* STREAMINFO only sizes the first allocation: growing by doubling would copy, and hold old + new */
  if (fi.declared_frames && fi.declared_frames <= ((uint64_t)1 << 28) / fi.channels) {
    size_t cap = (size_t)fi.declared_frames * fi.channels;
    out->pcm = (int32_t *)malloc(cap * sizeof(int32_t));
    if (out->pcm) fs.cap = cap;
  }
  rc = cats_flac_decode(src, n, scratch, sc, tmp, sc, cats_flac__collect, &fs, &fi);
  free(scratch);
  free(tmp);
  if (rc) {
    cats_audio_free(out);
    return CATS_ERR_DECODE;
  }
  out->channels = fi.channels;
  out->sample_rate = fi.rate;
  out->bits = fi.bits;
  return CATS_OK;
}
/* ---- Streaming decode: read what you need, seek anywhere (borrows `src`, which must stay valid) ----
 *   cats_flac_stream *s = cats_flac_stream_open(data, size, &info);   // info: channels/rate/bits/frames
 *   n = cats_flac_stream_read(s, 4096, buf);                         // interleaved int32, returns frames
 *   cats_flac_stream_seek(s, frame);  cats_flac_stream_close(s);
 * Bit exact with cats_flac_audio_decode.  Reading is sequential, one FLAC frame at a time.  A seek goes to
 * the nearest earlier position this stream has already passed (a checkpoint every ~4 s) or, going forward,
 * continues from the current position, so files without a SEEKTABLE stay fast. */
typedef struct cats_flac_stream {
  const uint8_t *src;
  size_t n, audio, at;           /* at: byte offset of the next frame to decode */
  uint64_t total, pos, wpos, fpos; /* fpos: first sample of the frame at `at` */
  unsigned channels, rate, bits, maxblock;
  int64_t *scratch;
  int32_t *temp, *win;
  size_t winframes, wincap, E;
  uint64_t *ckpos;               /* checkpoints: sample position / byte offset, ascending */
  size_t *ckat, nck, ckcap;
} cats_flac_stream;
static inline void cats_flac_stream_close(cats_flac_stream *s)
{
  if (s) {
    free(s->scratch);
    free(s->temp);
    free(s->win);
    free(s->ckpos);
    free(s->ckat);
    free(s);
  }
}
static inline cats_flac_stream *cats_flac_stream_open(const uint8_t *src, size_t n, cats_audio *info)
{
  cats_flac_stream *s;
  if (!src || cats_flac__skip_id3(&src, &n) || n < 42) return NULL;
  s = (cats_flac_stream *)calloc(1, sizeof *s);
  if (!s) return NULL;
  s->src = src;
  s->n = n;
  if (cats_native_flac_read_streaminfo(src, n, &s->rate, &s->channels, &s->bits, &s->total, &s->maxblock) ||
      !s->total || s->total > SIZE_MAX || !s->rate || s->maxblock < 16 || s->bits < 4 ||
      cats_native_flac_audio_offset(src, n, &s->audio)) {
    free(s);
    return NULL;
  }
  s->at = s->audio;
  s->E = (size_t)s->channels * s->maxblock;
  s->wincap = (size_t)s->rate / 8 + s->maxblock;   /* ~0.12 s plus one frame */
  s->scratch = (int64_t *)malloc(s->E * sizeof(int64_t));
  s->temp = (int32_t *)malloc(s->E * sizeof(int32_t));
  s->win = (int32_t *)malloc(s->wincap * s->channels * sizeof(int32_t));
  s->ckcap = 64;
  s->ckpos = (uint64_t *)malloc(s->ckcap * sizeof *s->ckpos);
  s->ckat = (size_t *)malloc(s->ckcap * sizeof *s->ckat);
  if (!s->scratch || !s->temp || !s->win || !s->ckpos || !s->ckat) {
    cats_flac_stream_close(s);
    return NULL;
  }
  s->ckpos[0] = 0;
  s->ckat[0] = s->audio;
  s->nck = 1;
  if (info) {
    memset(info, 0, sizeof *info);
    info->frames = (size_t)s->total;
    info->channels = s->channels;
    info->sample_rate = s->rate;
    info->bits = s->bits;
  }
  return s;
}
static inline int cats_flac_stream_seek(cats_flac_stream *s, uint64_t frame)
{
  if (!s)
    return CATS_ERR_ARG;
  s->pos = frame > s->total ? s->total : frame;
  return CATS_OK;
}
static inline uint64_t cats_flac_stream_tell(const cats_flac_stream *s) { return s ? s->pos : 0; }
/* Fill the window with whole frames so that it covers s->pos.  0 on success. */
static inline int cats_flac__stream_fill(cats_flac_stream *s)
{
  const unsigned ch = s->channels;
  size_t k;
  if (s->fpos > s->pos) {            /* the current position is already past the target: go back to a checkpoint */
    k = s->nck;
    while (k > 1 && s->ckpos[k - 1] > s->pos)
      k--;
    s->fpos = s->ckpos[k - 1];
    s->at = s->ckat[k - 1];
  } else if (s->nck > 1) {           /* a later checkpoint is closer than walking from here */
    k = s->nck;
    while (k > 1 && s->ckpos[k - 1] > s->pos)
      k--;
    if (s->ckpos[k - 1] > s->fpos) {
      s->fpos = s->ckpos[k - 1];
      s->at = s->ckat[k - 1];
    }
  }
  s->winframes = 0;
  while (s->at < s->n && s->fpos < s->total && (s->winframes < s->wincap - s->maxblock || s->fpos <= s->pos)) {
    size_t consumed = 0;
    unsigned ns = 0;
    uint64_t end;
    if (cats_native_flac_decode_frame(s->src + s->at, s->n - s->at, s->rate, s->bits, ch, s->scratch, s->E, s->temp, s->E, &ns, &consumed) ||
        !ns || ns > s->maxblock || !consumed)
      break; /* Return previously verified frames even if read-ahead failed. */
    end = s->fpos + ns;
    if (s->fpos / ((uint64_t)s->rate * 4) != end / ((uint64_t)s->rate * 4) && s->ckpos[s->nck - 1] < end) {
      if (s->nck == s->ckcap) {      /* remember where we have been (every ~4 s) */
        uint64_t *p = (uint64_t *)realloc(s->ckpos, s->ckcap * 2 * sizeof *p);
        size_t *q;
        if (p) {
          s->ckpos = p;
          q = (size_t *)realloc(s->ckat, s->ckcap * 2 * sizeof *q);
          if (q) {
            s->ckat = q;
            s->ckcap *= 2;
          }
        }
      }
      if (s->nck < s->ckcap) {
        s->ckpos[s->nck] = end;
        s->ckat[s->nck] = s->at + consumed;
        s->nck++;
      }
    }
    if (end > s->pos) {
      if (!s->winframes)
        s->wpos = s->fpos;
      memcpy(s->win + s->winframes * ch, s->temp, (size_t)ns * ch * sizeof(int32_t));
      s->winframes += ns;
    }
    s->fpos = end;
    s->at += consumed;
  }
  return s->winframes && s->pos >= s->wpos && s->pos < s->wpos + s->winframes ? 0 : -1;
}
/* Returns the number of frames written (< `frames` only at the end of the stream or on a damaged frame). */
static inline size_t cats_flac_stream_read(cats_flac_stream *s, size_t frames, int32_t *out)
{
  size_t done = 0;
  const unsigned ch = s ? s->channels : 0;
  while (s && done < frames && s->pos < s->total) {
    if (!s->winframes || s->pos < s->wpos || s->pos >= s->wpos + s->winframes) {
      if (cats_flac__stream_fill(s))
        break;
    }
    {
      size_t off = (size_t)(s->pos - s->wpos), take = s->winframes - off;
      if (take > frames - done)
        take = frames - done;
      if (take > s->total - s->pos) take = (size_t)(s->total - s->pos);
      memcpy(out + done * ch, s->win + off * ch, take * ch * sizeof(int32_t));
      done += take;
      s->pos += take;
    }
  }
  return done;
}
static inline int cats_flac_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  uint8_t *dst;
  size_t cap, wr = 0;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  cap = in->frames * in->channels * 4 + 65536;
  dst = (uint8_t *)malloc(cap);
  if (!dst) {
    return CATS_ERR_NOMEM;
  }
  if (in->bits >= 4 && in->bits <= 24) {
    /* fast LPC path; quality 1..9 selects level 0..8, default 5 */
    unsigned level = opt && opt->quality >= 1 && opt->quality <= 9 ? (unsigned)opt->quality - 1 : 5;
    int rc = cats_flac_fast_encode(in->pcm, in->frames, in->channels, in->bits, in->sample_rate, level, dst, cap, &wr);
    if (rc == CATS_OK) {
      *out = dst;
      *out_n = wr;
      return CATS_OK;
    }
    if (rc == CATS_ERR_NOMEM) {
      free(dst);
      return rc;
    }
    wr = 0;   /* e.g. samples outside the declared depth: let the exact encoder report it */
  }
  if (cats_flac_encode(in->pcm, in->frames, in->channels, in->bits, in->sample_rate, 4096, 0, dst, cap, &wr)) {
    free(dst);
    return CATS_ERR_ENCODE;
  }
  *out = dst;
  *out_n = wr;
  return CATS_OK;
}
#endif /* CATS_FLAC_API_V1 */

/* ==== cats common API (end) ==== */
