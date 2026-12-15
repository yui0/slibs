/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for caf; source includes preserved.
 *
 * include-only: implementation is enabled automatically
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_caf_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_caf_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_caf__decode_all(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_caf_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * LPCM preserves integer precision up to 32 bits. Floating PCM is converted to S32.
 */
#ifndef CATS_CAF_IMPLEMENTATION
#define CATS_CAF_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_CAF_IMPLEMENTATION
#define CATS_NATIVE_CAF_IMPLEMENTATION
#endif
#ifndef CATS_CAF_SINGLE_DISTRIBUTION_V961
#define CATS_CAF_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
/* entry: cats_caf.h */
/* SPDX-License-Identifier: MPL-2.0
 * Core Audio Format (CAF) native LPCM/IMA4/G.711 reader/writer.
 * CAF is a container; included sample codecs are native and independent of
 * CoreAudio, libavcodec, libsndfile, FFmpeg. No heap allocation.
 * Define CATS_CAF_IMPLEMENTATION in exactly one translation unit.
 */
#ifndef CATS_CAF_H
#define CATS_CAF_H
#ifdef CATS_CAF_IMPLEMENTATION
# ifndef CATS_NATIVE_CAF_IMPLEMENTATION
#  define CATS_NATIVE_CAF_IMPLEMENTATION
# endif
#endif

/* ---- inlined from cats_native_caf.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_caf.h - Apple Core Audio Format CAF parser and PCM/IMA4 decoder.
 * Independent C99 implementation. No dynamic allocations or file I/O.
 * Uses cats_native_ima_qt.h for the Apple 'ima4' codec.
 * Supports constant packet-size, interleaved packed lpcm or IMA4.
 * Not a generic ALAC/AAC/MP3 decoder. Variable packet sizes and packet tables
 * are not decoded; unknown chunks are safely skipped.
 */
#ifndef CATS_NATIVE_CAF_H
#define CATS_NATIVE_CAF_H
#include <stddef.h>
#include <stdint.h>

/* ---- inlined from cats_native_ima_qt.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_ima_qt.h - QuickTime IMA4 (Apple IMA ADPCM), C99 single header.
 * 34 bytes per channel per packet, 64 PCM frames per packet.
 * Stereo packet: 34 bytes left followed by 34 bytes right.
 * Header contains 9-bit signed predictor (bits 15..7) and 7-bit step index.
 * Not compatible with Microsoft WAVE IMA ADPCM block layout.
 * No allocations, I/O, or external dependencies.
 */
#ifndef CATS_NATIVE_IMA_QT_H
#define CATS_NATIVE_IMA_QT_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_IMA_QT_OK 0
#define CATS_NATIVE_IMA_QT_INVALID (-1)
#define CATS_NATIVE_IMA_QT_CAPACITY (-2)
#define CATS_NATIVE_IMA_QT_TRUNCATED (-3)
#define CATS_NATIVE_IMA_QT_FRAMES 64u
#define CATS_NATIVE_IMA_QT_BYTES_PER_CHANNEL 34u

typedef struct {
  int32_t predictor;
  unsigned step_index;
  int initialized;
} cats_native_ima_qt_state;
static inline void cats_native_ima_qt_init(cats_native_ima_qt_state *s)
{
  if (s)memset(s, 0, sizeof *s);
}
static inline const int *cats_native_ima_qt_steps(void)
{
  static const int v[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80,
    88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
    598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,
    2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493,
    10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
  };
  return v;
}
/* v1413: standard saturated QuickTime IMA4 predictor, legacy API retained. */
static inline int16_t cats_native_ima_qt_nibble(cats_native_ima_qt_state *s, unsigned code)
{
  static const int8_t adjust[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  int step = cats_native_ima_qt_steps()[s->step_index];
  int diff = step >> 3;
  if (code & 1)diff += step >> 2;
  if (code & 2)diff += step >> 1;
  if (code & 4)diff += step;
  /* Saturate reconstruction instead of wrapping the predictor. */
  {
    int64_t pred = (int64_t)s->predictor + ((code & 8) ? -diff : diff);
    if (pred > 32767)pred = 32767;
    if (pred < -32768)pred = -32768;
    s->predictor = (int32_t)pred;
  }
  {
    int idx = (int)s->step_index + adjust[code & 7];
    s->step_index = (unsigned)(idx < 0 ? 0 : idx > 88 ? 88 : idx);
  }
  return (int16_t)(uint16_t)s->predictor;
}
/* Decode one complete 34*channels packet. pcm_capacity counts int16 elements.
 * Decoder state must be preserved between packets; it is not changed on error.
 * No output is modified when the function returns an error. */
static inline int cats_native_ima_qt_decode(const uint8_t *src, size_t bytes, unsigned channels,
    cats_native_ima_qt_state state[2], int16_t *pcm, size_t pcm_capacity)
{
  cats_native_ima_qt_state tmp[2];
  unsigned ch, i;
  size_t need;
  if (!src || !state || !pcm || channels < 1 || channels > 2)return CATS_NATIVE_IMA_QT_INVALID;
  need = (size_t)CATS_NATIVE_IMA_QT_BYTES_PER_CHANNEL * channels;
  if (bytes < need)return CATS_NATIVE_IMA_QT_TRUNCATED;
  if (pcm_capacity < (size_t)CATS_NATIVE_IMA_QT_FRAMES * channels)return CATS_NATIVE_IMA_QT_CAPACITY;
  memcpy(tmp, state, channels * sizeof tmp[0]);
  for (ch = 0; ch < channels; ch++) {
    const uint8_t *p = src + ch * 34u;
    int16_t h = (int16_t)(((unsigned)p[0] << 8) | p[1]);
    unsigned idx = (unsigned)h & 127u;
    int32_t predictor = (int16_t)(h & ~127);
    if (idx > 88)return CATS_NATIVE_IMA_QT_INVALID;
    /* QT permits continuing the previous predictor when the index agrees and
     * the rounded header differs from the previous predictor by <=127. */
    if (!tmp[ch].initialized || tmp[ch].step_index != idx ||
        (int64_t)predictor - tmp[ch].predictor > 127 || (int64_t)tmp[ch].predictor - predictor > 127) {
      tmp[ch].predictor = predictor;
      tmp[ch].step_index = idx;
    }
    tmp[ch].initialized = 1;
  }
  for (ch = 0; ch < channels; ch++)for (i = 0; i < 32; i++) {
      unsigned b = src[ch * 34u+2u+i];
      pcm[(2u * i)*channels + ch] = cats_native_ima_qt_nibble(&tmp[ch], b & 15);
      pcm[(2u * i + 1u)*channels + ch] = cats_native_ima_qt_nibble(&tmp[ch], b >> 4);
    }
  memcpy(state, tmp, channels * sizeof tmp[0]);
  return CATS_NATIVE_IMA_QT_OK;
}
/* Encode 64 interleaved frames. A locally greedy 16-way search selects the
 * nibble with smallest reconstructed error; state persists between packets.
 * Output is a valid QuickTime IMA4 packet, not necessarily byte-identical
 * to Apple's or FFmpeg's encoders. */
static inline int cats_native_ima_qt_encode(const int16_t *pcm, size_t frames, unsigned channels,
    cats_native_ima_qt_state state[2], uint8_t *dst, size_t dst_capacity)
{
  cats_native_ima_qt_state tmp[2];
  uint8_t buf[68];
  unsigned ch, i;
  if (!pcm || !state || !dst || channels < 1 || channels > 2 || frames != 64)return CATS_NATIVE_IMA_QT_INVALID;
  if (dst_capacity < 34u * channels)return CATS_NATIVE_IMA_QT_CAPACITY;
  memcpy(tmp, state, channels * sizeof tmp[0]);
  for (ch = 0; ch < channels; ch++) {
    unsigned idx;
    int32_t pred;
    uint16_t h;
    if (!tmp[ch].initialized) {
      tmp[ch].predictor = (int32_t)pcm[ch] & ~127;
      tmp[ch].step_index = 0;
      tmp[ch].initialized = 1;
    }
    idx = tmp[ch].step_index;
    pred = (int16_t)(uint16_t)tmp[ch].predictor;
    /* Header encodes only the upper 9 bits of a signed 16-bit predictor. */
    h = (uint16_t)((pred & ~127) | (int32_t)idx);
    /* Match the reference decoder's header resynchronization decision. */
    {
      int32_t rounded = (int16_t)(h & ~127u);
      if (tmp[ch].step_index != idx || (int64_t)rounded - tmp[ch].predictor > 127 || (int64_t)tmp[ch].predictor - rounded > 127) {
        tmp[ch].predictor = rounded;
        tmp[ch].step_index = idx;
      }
    }
    buf[ch * 34u] = (uint8_t)(h >> 8);
    buf[ch * 34u+1] = (uint8_t)h;
    for (i = 0; i < 64; i++) {
      int target = pcm[i * channels + ch];
      unsigned k, best = 0;
      int64_t best_error = INT64_MAX;
      cats_native_ima_qt_state chosen = tmp[ch];
      for (k = 0; k < 16; k++) {
        cats_native_ima_qt_state candidate = tmp[ch];
        int v = cats_native_ima_qt_nibble(&candidate, k);
        int64_t e = (int64_t)target - v;
        e *= e;
        if (e < best_error) {
          best_error = e;
          best = k;
          chosen = candidate;
        }
      }
      tmp[ch] = chosen;
      if (!(i & 1))buf[ch * 34u+2u+i / 2] = (uint8_t)best;
      else buf[ch * 34u+2u+i / 2] |= (uint8_t)(best << 4);
    }
  }
  memcpy(dst, buf, 34u * channels);
  memcpy(state, tmp, channels * sizeof tmp[0]);
  return CATS_NATIVE_IMA_QT_OK;
}
#ifdef __cplusplus
}
#endif
#endif


/* ---- end cats_native_ima_qt.h ---- */


/* ---- inlined from cats_native_g711.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_g711.h - ITU-T G.711 A-law and mu-law, C99 header only.
 * No heap allocation, no external libraries, no tables copied from other decoders.
 * The input/output are 8-bit companded samples and signed 16-bit PCM.
 * Encoder follows conventional 13-bit/14-bit companding, not bit-exact to
 * every vendor's zero/endpoint tie-breaking encoder.
 */
#ifndef CATS_NATIVE_G711_H
#define CATS_NATIVE_G711_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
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
static inline uint8_t cats_native_g711_ulaw_encode(int16_t pcm)
{
  int v = pcm, mask, seg = 0;
  unsigned uv;
  if (v < 0) {
    v = -v;
    mask = 0x7f;
  } else mask = 0xff;
  v += 0x84;
  if (v > 32635)v = 32635;
  while (seg < 8 && v >= (0x100 << seg))seg++;
  uv = ((unsigned)seg << 4)|((unsigned)v>>(seg + 3) & 15u);
  return (uint8_t)(uv ^ (unsigned)mask);
}
static inline uint8_t cats_native_g711_alaw_encode(int16_t pcm)
{
  int v = pcm, seg = 0, mask;
  unsigned av;
  if (v >= 0)mask = 0xd5;
  else {
    mask = 0x55;
    v = -v - 1;
  }
  if (v > 32767)v = 32767;
  if (v < 256)av = (unsigned)v >> 4;
  else {
    while (seg < 8 && v >= (256 << seg))seg++;
    av = ((unsigned)seg << 4)|((unsigned)v>>(seg + 3) & 15u);
  }
  return (uint8_t)(av ^ (unsigned)mask);
}
static inline int cats_native_g711_decode(const uint8_t *src, size_t n, int16_t *dst, int alaw)
{
  size_t i;
  if (!src || !dst)return -1;
  for (i = 0; i < n; i++)dst[i] = alaw ? cats_native_g711_alaw_decode(src[i]) : cats_native_g711_ulaw_decode(src[i]);
  return 0;
}
static inline int cats_native_g711_encode(const int16_t *src, size_t n, uint8_t *dst, int alaw)
{
  size_t i;
  if (!src || !dst)return -1;
  for (i = 0; i < n; i++)dst[i] = alaw ? cats_native_g711_alaw_encode(src[i]) : cats_native_g711_ulaw_encode(src[i]);
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif


/* ---- end cats_native_g711.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_CAF_OK 0
#define CATS_NATIVE_CAF_INVALID (-1)
#define CATS_NATIVE_CAF_TRUNCATED (-2)
#define CATS_NATIVE_CAF_UNSUPPORTED (-3)
#define CATS_NATIVE_CAF_CAPACITY (-4)
#define CATS_NATIVE_CAF_FORMAT_LPCM 1u
#define CATS_NATIVE_CAF_FORMAT_IMA4 2u
#define CATS_NATIVE_CAF_FORMAT_ULAW 3u
#define CATS_NATIVE_CAF_FORMAT_ALAW 4u
typedef struct {
  unsigned sample_rate, channels, bits, format, format_flags;
  unsigned bytes_per_packet, frames_per_packet;
  const uint8_t *audio;
  size_t audio_bytes;
} cats_native_caf_info;
static inline int cats_native_caf_open(const uint8_t *file, size_t bytes, cats_native_caf_info *out);
/* Decode all lpcm/ima4 samples as interleaved signed 16-bit PCM.
 * *frames=0 on error, pcm_capacity in int16 elements.
 * Supported LPCM: interleaved integer 8/16/24/32 bit (signed, or unsigned 8),
 * floating-point 32/64 bit, byte endian flag 0x2 = little-endian.
 * IMA4 packet is 34 bytes/channel and 64 frames/channel.
 */
static inline int cats_native_caf_decode_s16(const cats_native_caf_info *in, int16_t *pcm, size_t pcm_capacity, size_t *frames);
/* Pack interleaved s16 PCM into CAF LPCM, or lossy IMA4 into CAF.
 * IMA4 requires frames multiple of 64. Both are constant-packet streams.
 * Output capacity is measured in bytes; *written=0 on failure. */
static inline int cats_native_caf_encode_s16(const int16_t *pcm, size_t frames, unsigned channels, unsigned rate,
    uint8_t *dst, size_t capacity, size_t *written);
static inline int cats_native_caf_encode_g711(const int16_t *pcm, size_t frames, unsigned channels, unsigned rate,
    unsigned format, uint8_t *dst, size_t capacity, size_t *written);
static inline int cats_native_caf_encode_ima4(const int16_t *pcm, size_t frames, unsigned channels, unsigned rate,
    uint8_t *dst, size_t capacity, size_t *written);
#ifdef __cplusplus
}
#endif
#endif
#ifdef CATS_NATIVE_CAF_IMPLEMENTATION
#ifndef CATS_NATIVE_CAF_IMPLEMENTED
#define CATS_NATIVE_CAF_IMPLEMENTED
#include <string.h>
#include <math.h>
static uint32_t cats_native_caf__be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint64_t cats_native_caf__be64(const uint8_t *p)
{
  return ((uint64_t)cats_native_caf__be32(p) << 32) | cats_native_caf__be32(p + 4);
}
static uint32_t cats_native_caf__u32(const uint8_t *p, int le)
{
  return le ? ((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24)) : cats_native_caf__be32(p);
}
static uint64_t cats_native_caf__u64(const uint8_t *p, int le)
{
  return le ? ((uint64_t)cats_native_caf__u32(p, 1) | ((uint64_t)cats_native_caf__u32(p + 4, 1) << 32)) : cats_native_caf__be64(p);
}
static int16_t cats_native_caf__clip(double x)
{
  if (!(x == x))return 0;
  if (x >= 32767.0)return 32767;
  if (x <= -32768.0)return -32768;
  return (int16_t)(x < 0 ? x - 0.5 : x + 0.5);
}
static void cats_native_caf__wr32(uint8_t *p, uint32_t n)
{
  p[0] = (uint8_t)(n >> 24);
  p[1] = (uint8_t)(n >> 16);
  p[2] = (uint8_t)(n >> 8);
  p[3] = (uint8_t)n;
}
static void cats_native_caf__wr64(uint8_t *p, uint64_t n)
{
  cats_native_caf__wr32(p, (uint32_t)(n >> 32));
  cats_native_caf__wr32(p + 4, (uint32_t)n);
}
static int cats_native_caf__header(uint8_t *dst, size_t capacity, size_t audio_bytes, unsigned channels,
                                   unsigned rate, unsigned format, unsigned bpp, unsigned bytes_per_packet, unsigned frames_per_packet)
{
  uint64_t hzbits;
  double hz = (double)rate;
  if (!dst || capacity < 68 || audio_bytes > capacity - 68 || audio_bytes > UINT64_MAX - 4 ||
      channels < 1 || channels > 2 || rate < 1 || rate > 384000)return CATS_NATIVE_CAF_CAPACITY;
  memcpy(&hzbits, &hz, 8);
  memset(dst, 0, 68);
  memcpy(dst, "caff", 4);
  dst[5] = 1;
  memcpy(dst + 8, "desc", 4);
  cats_native_caf__wr64(dst + 12, 32);
  cats_native_caf__wr64(dst + 20, hzbits);
  memcpy(dst + 28, format == CATS_NATIVE_CAF_FORMAT_LPCM ? "lpcm" :
         format == CATS_NATIVE_CAF_FORMAT_IMA4 ? "ima4" : format == CATS_NATIVE_CAF_FORMAT_ULAW ? "ulaw" : "alaw", 4);
  cats_native_caf__wr32(dst + 32, format == CATS_NATIVE_CAF_FORMAT_LPCM ? 2u : 0u);
  cats_native_caf__wr32(dst + 36, bytes_per_packet);
  cats_native_caf__wr32(dst + 40, frames_per_packet);
  cats_native_caf__wr32(dst + 44, channels);
  cats_native_caf__wr32(dst + 48, bpp);
  memcpy(dst + 52, "data", 4);
  cats_native_caf__wr64(dst + 56, 4u+(uint64_t)audio_bytes);
  return 0;
}
static inline int cats_native_caf_encode_s16(const int16_t *pcm, size_t frames, unsigned channels, unsigned rate,
    uint8_t *dst, size_t cap, size_t *written)
{
  size_t i, bytes;
  if (!written)return CATS_NATIVE_CAF_INVALID;
  *written = 0;
  if (!pcm || !dst || channels < 1 || channels > 2 || frames > SIZE_MAX / channels / 2)return CATS_NATIVE_CAF_INVALID;
  bytes = frames * channels * 2;
  if (cats_native_caf__header(dst, cap, bytes, channels, rate, CATS_NATIVE_CAF_FORMAT_LPCM, 16, channels * 2, 1))return CATS_NATIVE_CAF_CAPACITY;
  for (i = 0; i < frames * channels; i++) {
    uint16_t v = (uint16_t)pcm[i];
    dst[68 + 2 * i] = (uint8_t)v;
    dst[69 + 2 * i] = (uint8_t)(v >> 8);
  }
  *written = 68 + bytes;
  return 0;
}
static inline int cats_native_caf_encode_g711(const int16_t *pcm, size_t frames, unsigned channels, unsigned rate,
    unsigned format, uint8_t *dst, size_t capacity, size_t *written);
static inline int cats_native_caf_encode_ima4(const int16_t *pcm, size_t frames, unsigned channels, unsigned rate,
    uint8_t *dst, size_t cap, size_t *written)
{
  size_t i, pkts, bytes;
  cats_native_ima_qt_state st[2];
  if (!written)return CATS_NATIVE_CAF_INVALID;
  *written = 0;
  if (!pcm || !dst || channels < 1 || channels > 2 || frames % 64)return CATS_NATIVE_CAF_INVALID;
  pkts = frames / 64;
  if (pkts > SIZE_MAX / (34 * channels))return CATS_NATIVE_CAF_INVALID;
  bytes = pkts * 34 * channels;
  if (cats_native_caf__header(dst, cap, bytes, channels, rate, CATS_NATIVE_CAF_FORMAT_IMA4, 4, 34 * channels, 64))return CATS_NATIVE_CAF_CAPACITY;
  cats_native_ima_qt_init(&st[0]);
  cats_native_ima_qt_init(&st[1]);
  for (i = 0; i < pkts; i++)if (cats_native_ima_qt_encode(pcm + i * 64 * channels, 64, channels, st, dst + 68 + i * 34 * channels, 34 * channels))return CATS_NATIVE_CAF_INVALID;
  *written = 68 + bytes;
  return 0;
}
static inline int cats_native_caf_encode_g711(const int16_t *pcm, size_t frames, unsigned channels, unsigned rate,
    unsigned format, uint8_t *dst, size_t capacity, size_t *written)
{
  size_t n, i;
  if (!written)return CATS_NATIVE_CAF_INVALID;
  *written = 0;
  if (!dst || (!pcm && frames) || channels < 1 || channels > 2 ||
      (format != CATS_NATIVE_CAF_FORMAT_ULAW && format != CATS_NATIVE_CAF_FORMAT_ALAW) ||
      frames > SIZE_MAX / channels)return CATS_NATIVE_CAF_INVALID;
  n = frames * channels;
  if (n > SIZE_MAX - 68u)return CATS_NATIVE_CAF_INVALID;
  if (cats_native_caf__header(dst, capacity, n, channels, rate, format, 8u, channels, 1u))return CATS_NATIVE_CAF_CAPACITY;
  for (i = 0; i < n; i++)dst[68 + i] = format == CATS_NATIVE_CAF_FORMAT_ULAW ?
                                         cats_native_g711_ulaw_encode(pcm[i]) : cats_native_g711_alaw_encode(pcm[i]);
  *written = 68u+n;
  return CATS_NATIVE_CAF_OK;
}
static inline int cats_native_caf_open(const uint8_t *file, size_t bytes, cats_native_caf_info *out)
{
  size_t at = 8;
  int seen_desc = 0, seen_data = 0;
  if (!file || !out || bytes < 8 || memcmp(file, "caff", 4) || file[4] != 0 || file[5] != 1)return CATS_NATIVE_CAF_INVALID;
  memset(out, 0, sizeof *out);
  while (at < bytes) {
    uint64_t sz;
    size_t chunk_len;
    const uint8_t *chunk;
    unsigned flags;
    if (bytes - at < 12)return CATS_NATIVE_CAF_TRUNCATED;
    sz = cats_native_caf__be64(file + at + 4);
    at += 12;
    if (sz == UINT64_MAX) {
      if (memcmp(file + at - 12, "data", 4))return CATS_NATIVE_CAF_UNSUPPORTED;
      chunk_len = bytes - at;
    } else {
      if (sz > bytes - at)return CATS_NATIVE_CAF_TRUNCATED;
      chunk_len = (size_t)sz;
    }
    chunk = file + at;
    if (!memcmp(file + at - 12, "desc", 4)) {
      uint64_t d;
      double hz;
      if (seen_desc || chunk_len != 32)return CATS_NATIVE_CAF_INVALID;
      d = cats_native_caf__be64(chunk);
      memcpy(&hz, &d, sizeof hz); /* encoded big-endian IEEE-754 */
      if (!(hz >= 1.0 && hz <= 384000.0) || (double)(unsigned)hz != hz)return CATS_NATIVE_CAF_UNSUPPORTED;
      out->sample_rate = (unsigned)hz;
      out->format = !memcmp(chunk + 8, "lpcm", 4) ? CATS_NATIVE_CAF_FORMAT_LPCM :
                    !memcmp(chunk + 8, "ima4", 4) ? CATS_NATIVE_CAF_FORMAT_IMA4 :
                    !memcmp(chunk + 8, "ulaw", 4) ? CATS_NATIVE_CAF_FORMAT_ULAW :
                    !memcmp(chunk + 8, "alaw", 4) ? CATS_NATIVE_CAF_FORMAT_ALAW : 0;
      out->format_flags = flags = cats_native_caf__be32(chunk + 12);
      out->bytes_per_packet = cats_native_caf__be32(chunk + 16);
      out->frames_per_packet = cats_native_caf__be32(chunk + 20);
      out->channels = cats_native_caf__be32(chunk + 24);
      out->bits = cats_native_caf__be32(chunk + 28);
      if (!out->format || out->channels < 1 || out->channels > 2 || !out->frames_per_packet)return CATS_NATIVE_CAF_UNSUPPORTED;
      if (out->format == CATS_NATIVE_CAF_FORMAT_LPCM) {
        unsigned sample_bits = out->bits;
        if (out->frames_per_packet != 1 || !(sample_bits == 8 || sample_bits == 16 || sample_bits == 24 || sample_bits == 32 || sample_bits == 64) ||
            out->bytes_per_packet != (sample_bits / 8) * out->channels || (flags & ~15u) ||
            ((flags & 1u) != 0 && sample_bits != 32 && sample_bits != 64) || ((flags & 1u) == 0 && sample_bits == 64))return CATS_NATIVE_CAF_UNSUPPORTED;
      } else if (out->format == CATS_NATIVE_CAF_FORMAT_IMA4) {
        if (out->bytes_per_packet != 34 * out->channels || out->frames_per_packet != 64 || (out->bits != 0 && out->bits != 4))return CATS_NATIVE_CAF_UNSUPPORTED;
      } else if (flags || (out->bits != 0 && out->bits != 8) || out->frames_per_packet != 1 ||
                 out->bytes_per_packet != out->channels)return CATS_NATIVE_CAF_UNSUPPORTED;
      seen_desc = 1;
    } else if (!memcmp(file + at - 12, "data", 4)) {
      if (seen_data || chunk_len < 4)return CATS_NATIVE_CAF_INVALID;
      out->audio = chunk + 4;
      out->audio_bytes = chunk_len - 4;
      seen_data = 1;
    }
    at += chunk_len;
  }
  if (!seen_desc || !seen_data)return CATS_NATIVE_CAF_INVALID;
  return out->audio_bytes % out->bytes_per_packet ? CATS_NATIVE_CAF_TRUNCATED : CATS_NATIVE_CAF_OK;
}
static inline int cats_native_caf_decode_s16(const cats_native_caf_info *in, int16_t *pcm, size_t cap, size_t *frames)
{
  size_t n, i;
  unsigned ch, bits;
  int little;
  if (!in || !pcm || !frames || !in->audio || !in->channels || !in->bytes_per_packet || !in->frames_per_packet)return CATS_NATIVE_CAF_INVALID;
  *frames = 0;
  n = in->audio_bytes / in->bytes_per_packet;
  if (n > SIZE_MAX / in->frames_per_packet)return CATS_NATIVE_CAF_CAPACITY;
  n *= in->frames_per_packet;
  if (n > SIZE_MAX / in->channels || cap < n * in->channels)return CATS_NATIVE_CAF_CAPACITY;
  ch = in->channels;
  bits = in->bits;
  little = (in->format_flags & 2u) != 0;
  if (in->format == CATS_NATIVE_CAF_FORMAT_IMA4) {
    size_t packet_count = n / 64, p;
    cats_native_ima_qt_state st[2];
    cats_native_ima_qt_init(&st[0]);
    cats_native_ima_qt_init(&st[1]);
    for (p = 0; p < packet_count; p++) {
      if (cats_native_ima_qt_decode(in->audio + p * 34u * ch, 34u * ch, ch, st, pcm + p * 64u * ch, 64u * ch))return CATS_NATIVE_CAF_INVALID;
    }
  } else if (in->format == CATS_NATIVE_CAF_FORMAT_ULAW || in->format == CATS_NATIVE_CAF_FORMAT_ALAW) {
    for (i = 0; i < n * ch; i++)pcm[i] = in->format == CATS_NATIVE_CAF_FORMAT_ULAW ?
                                           cats_native_g711_ulaw_decode(in->audio[i]) : cats_native_g711_alaw_decode(in->audio[i]);
  } else if (in->format == CATS_NATIVE_CAF_FORMAT_LPCM) {
    size_t k;
    unsigned bps = bits / 8, is_float = in->format_flags & 1u, is_signed = in->format_flags & 4u;
    for (i = 0; i < n; i++)for (k = 0; k < ch; k++) {
        const uint8_t *p = in->audio + (i * ch + k) * bps;
        if (is_float) {
          double f;
          uint64_t d = bits == 32 ? cats_native_caf__u32(p, little) : cats_native_caf__u64(p, little);
          if (bits == 32) {
            uint32_t t = (uint32_t)d;
            float v;
            memcpy(&v, &t, 4);
            f = v;
          } else memcpy(&f, &d, 8);
          pcm[i * ch + k] = cats_native_caf__clip(f * 32768.0);
        } else {
          uint32_t u = 0;
          unsigned j;
          for (j = 0; j < bps; j++)u = little ? (u | ((uint32_t)p[j] << (8 * j))) : ((u << 8) | p[j]);
          if (bits == 8 && !is_signed)pcm[i * ch + k] = (int16_t)((int)u - 128) * 256;
          else {
            int32_t s;
            if (bits == 32)s = (int32_t)u;
            else {
              uint32_t m = 1u << (bits - 1);
              s = (int32_t)((u ^ m) - m);
            }
            if (bits > 16) {
              int64_t shift = (int64_t)1 << (bits - 16);
              s = (int32_t)((int64_t)s / shift);
            } else if (bits < 16)s *= 1 << (16 - bits);
            pcm[i * ch + k] = cats_native_caf__clip((double)s);
          }
        }
      }
  } else return CATS_NATIVE_CAF_UNSUPPORTED;
  *frames = n;
  return 0;
}
#endif
#endif


/* ---- end cats_native_caf.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
typedef cats_native_caf_info cats_caf_info;
enum { CATS_CAF_LPCM = CATS_NATIVE_CAF_FORMAT_LPCM, CATS_CAF_IMA4 = CATS_NATIVE_CAF_FORMAT_IMA4,
       CATS_CAF_ULAW = CATS_NATIVE_CAF_FORMAT_ULAW, CATS_CAF_ALAW = CATS_NATIVE_CAF_FORMAT_ALAW
     };
static inline int cats_caf_probe(const uint8_t *file, size_t len, cats_caf_info *info)
{
  return cats_native_caf_open(file, len, info);
}
/* Decode one entire CAF file to interleaved s16. cap in int16 elements. */
static inline int cats_caf_decode(const uint8_t *file, size_t len, int16_t *pcm,
                                  size_t cap, size_t *frames, cats_caf_info *info)
{
  cats_caf_info tmp;
  int err;
  if (!frames)return CATS_NATIVE_CAF_INVALID;
  *frames = 0;
  err = cats_native_caf_open(file, len, &tmp);
  if (err)return err;
  err = cats_native_caf_decode_s16(&tmp, pcm, cap, frames);
  if (!err && info) * info = tmp;
  return err;
}
/* Encode lossless 16-bit PCM to a complete CAF. */
static inline int cats_caf_encode(const int16_t *pcm, size_t frames, unsigned channels,
                                  unsigned rate, uint8_t *dst, size_t cap, size_t *written)
{
  return cats_native_caf_encode_s16(pcm, frames, channels, rate, dst, cap, written);
}
static inline int cats_caf_encode_ima4(const int16_t *pcm, size_t frames,
                                       unsigned channels, unsigned rate, uint8_t *dst, size_t cap, size_t *written)
{
  return cats_native_caf_encode_ima4(pcm, frames, channels, rate, dst, cap, written);
}
static inline int cats_caf_encode_g711(const int16_t *pcm, size_t frames,
                                       unsigned channels, unsigned rate, unsigned alaw,
                                       uint8_t *dst, size_t cap, size_t *written)
{
  return cats_native_caf_encode_g711(pcm, frames, channels, rate,
                                     alaw ? CATS_NATIVE_CAF_FORMAT_ALAW : CATS_NATIVE_CAF_FORMAT_ULAW,
                                     dst, cap, written);
}
#ifdef __cplusplus
}
#endif
#endif


/* v1755: precision PCM CAF writer/reader. SPDX-License-Identifier: MPL-2.0.
 * Raw API: interleaved little-endian, ceil(bits/8) bytes per sample,
 * signed PCM high-aligned with zero low padding; float is IEEE bits.
 * No allocator, file IO, numeric sample conversion or external SDK. */
#ifndef CATS_CAF_PCM_V1755_H
#define CATS_CAF_PCM_V1755_H
#include <float.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  double rate;
  unsigned channels, bits, is_float, big_endian, storage_bytes;
  uint32_t channel_mask; /* CAF bitmap; zero means unspecified */
} cats_caf_pcm_config_v1755;
typedef int (*cats_caf_pcm_sink_v1755)(void*, const uint8_t*, size_t);
typedef struct {
  cats_caf_pcm_config_v1755 config;
  cats_caf_pcm_sink_v1755 sink;
  void *user;
  uint64_t expected, frames, written, max_bytes;
  unsigned raw_frame, wire_frame, state; /* 1 active, 2 finished, 3 sink failure */
} cats_caf_pcm_writer_v1755;
typedef struct {
  cats_caf_pcm_config_v1755 config;
  const uint8_t *data;
  size_t data_bytes;
  uint64_t frames;
  uint32_t layout_tag, edit_count;
  unsigned has_layout, unknown_size;
} cats_caf_pcm_view_v1755;
#define CATS_CAF_PCM_UNKNOWN_V1755 UINT64_MAX
static inline unsigned cats_caf_pcm_pop_v1755(uint32_t x)
{
  unsigned n = 0;
  while (x) {
    x &= x - 1u;
    n++;
  }
  return n;
}
static inline uint64_t cats_caf_pcm_get_v1755(const uint8_t*p, unsigned n)
{
  uint64_t x = 0;
  while (n--)x = (x << 8) | *p++;
  return x;
}
static inline void cats_caf_pcm_put_v1755(uint8_t*p, unsigned n, uint64_t x)
{
  while (n) {
    p[--n] = (uint8_t)x;
    x >>= 8;
  }
}
static inline int cats_caf_pcm_shape_v1755(const cats_caf_pcm_config_v1755*c, unsigned*r, unsigned*w)
{
  unsigned b, s;
  if (!c || sizeof(double) != 8 || DBL_MANT_DIG != 53 || DBL_MAX_EXP != 1024 || FLT_RADIX != 2 ||
      !(c->rate > 0.0 && c->rate <= DBL_MAX) || !c->channels || c->channels > 32 || c->is_float > 1 || c->big_endian > 1 ||
      (c->is_float ? (c->bits != 32 && c->bits != 64) : (c->bits < 8 || c->bits > 32)) ||
      (c->channel_mask && (c->channel_mask & ~UINT32_C(0x3ffff) || cats_caf_pcm_pop_v1755(c->channel_mask) != c->channels)))return -1;
  b = (c->bits + 7u) / 8u;
  s = c->storage_bytes ? c->storage_bytes : b;
  if (s != b && !(c->bits == 24 && s == 4))return -1;
  *r = b * c->channels;
  *w = s * c->channels;
  return 0;
}
/* Header only: useful for seekable writers to finalize a formerly unknown length.
 * Return -1 invalid, -2 cap/overflow, -3 sink failure (stream functions). */
static inline int cats_caf_pcm_header_v1755(const cats_caf_pcm_config_v1755*c, uint64_t frames, uint8_t*dst, size_t cap, size_t*written)
{
  uint8_t h[92];
  unsigned r, w;
  size_t p = 52, hn;
  uint64_t ratebits, sz;
  if (!dst || !written || cats_caf_pcm_shape_v1755(c, &r, &w))return -1;
  (void)r;
  if (frames != UINT64_MAX && frames > ((uint64_t)INT64_MAX - 4u) / w)return -2;
  sz = frames == UINT64_MAX ? UINT64_MAX : frames * w + 4u;
  hn = c->channel_mask ? 92u : 68u;
  if (cap < hn)return -2;
  memset(h, 0, sizeof h);
  memcpy(h, "caff", 4);
  h[5] = 1;
  memcpy(h + 8, "desc", 4);
  cats_caf_pcm_put_v1755(h + 12, 8, 32);
  memcpy(&ratebits, &c->rate, 8);
  cats_caf_pcm_put_v1755(h + 20, 8, ratebits);
  memcpy(h + 28, "lpcm", 4);
  cats_caf_pcm_put_v1755(h + 32, 4, c->is_float + 2u * !c->big_endian);
  cats_caf_pcm_put_v1755(h + 36, 4, w);
  cats_caf_pcm_put_v1755(h + 40, 4, 1);
  cats_caf_pcm_put_v1755(h + 44, 4, c->channels);
  cats_caf_pcm_put_v1755(h + 48, 4, c->bits);
  if (c->channel_mask) {
    memcpy(h + p, "chan", 4);
    cats_caf_pcm_put_v1755(h + p + 4, 8, 12);
    cats_caf_pcm_put_v1755(h + p + 12, 4, 0x10000);
    cats_caf_pcm_put_v1755(h + p + 16, 4, c->channel_mask);
    p += 24;
  }
  memcpy(h + p, "data", 4);
  cats_caf_pcm_put_v1755(h + p + 4, 8, sz);
  memcpy(dst, h, hn);
  *written = hn;
  return 0;
}
static inline int cats_caf_pcm_begin_v1755(cats_caf_pcm_writer_v1755*s, const cats_caf_pcm_config_v1755*c, uint64_t frames, uint64_t max_bytes, cats_caf_pcm_sink_v1755 sink, void*user)
{
  cats_caf_pcm_writer_v1755 t;
  uint8_t h[92];
  size_t hn;
  int e;
  if (!s || !sink)return -1;
  memset(&t, 0, sizeof t);
  e = cats_caf_pcm_header_v1755(c, frames, h, sizeof h, &hn);
  if (e)return e;
  if (cats_caf_pcm_shape_v1755(c, &t.raw_frame, &t.wire_frame))return -1;
  if (max_bytes && (max_bytes < hn || (frames != UINT64_MAX && frames > (max_bytes - hn) / t.wire_frame)))return -2;
  t.config = *c;
  t.sink = sink;
  t.user = user;
  t.expected = frames;
  t.written = hn;
  t.max_bytes = max_bytes;
  t.state = 1;
  if (sink(user, h, hn)) {
    t.state = 3;
    *s = t;
    return -3;
  }
  *s = t;
  return 0;
}
static inline int cats_caf_pcm_push_v1755(cats_caf_pcm_writer_v1755*s, const uint8_t*raw, size_t bytes)
{
  uint8_t buf[8192];
  size_t off = 0;
  unsigned b, k, pad, mask;
  uint64_t f, wire;
  if (!s || s->state != 1 || (!raw && bytes) || !s->raw_frame || !s->wire_frame || bytes % s->raw_frame)return -1;
  f = bytes / s->raw_frame;
  if (s->frames > ((uint64_t)INT64_MAX - 4u) / s->wire_frame || f > ((uint64_t)INT64_MAX - 4u) / s->wire_frame - s->frames ||
      (s->expected != UINT64_MAX && (s->frames > s->expected || f > s->expected - s->frames)))return -2;
  wire = f * s->wire_frame;
  if (wire > UINT64_MAX - s->written || (s->max_bytes && (s->written > s->max_bytes || wire > s->max_bytes - s->written)))return -2;
  b = s->raw_frame / s->config.channels;
  k = s->wire_frame / s->config.channels;
  pad = k - b;
  mask = (1u << ((8u-s->config.bits % 8u) % 8u)) - 1u;
  if (mask)for (size_t i = 0; i < bytes; i += b)if (raw[i] & mask)return -1;
  if (!s->config.big_endian && !pad) {
    if (bytes && s->sink(s->user, raw, bytes)) {
      s->state = 3;
      return -3;
    }
  } else while (off < bytes) {
      size_t n = (bytes - off) / b, lim = sizeof(buf) / k;
      if (n > lim)n = lim;
      for (size_t i = 0; i < n; i++)for (unsigned j = 0; j < k; j++) {
          unsigned q = s->config.big_endian ? k - 1u-j : j;
          buf[i * k + j] = q < pad ? 0 : raw[off + i * b + q - pad];
        }
      if (s->sink(s->user, buf, n * k)) {
        s->state = 3;
        return -3;
      }
      off += n * b;
    }
  s->frames += f;
  s->written += wire;
  return 0;
}
static inline int cats_caf_pcm_finish_v1755(cats_caf_pcm_writer_v1755*s, uint64_t*written)
{
  if (!s || s->state != 1 || !written || (s->expected != UINT64_MAX && s->expected != s->frames))return -1;
  s->state = 2;
  *written = s->written;
  return 0;
}
/* Bounded memory-file parser. Returns a borrowed view; unknown chunks skipped.
 * All LPCM packets are returned, not edits/markers/packet-table trim semantics. */
static inline int cats_caf_pcm_open_v1755(const uint8_t*src, size_t bytes, cats_caf_pcm_view_v1755*out)
{
  cats_caf_pcm_view_v1755 v;
  size_t p = 8;
  unsigned r = 0, w = 0, desc = 0, data = 0;
  if (!src || !out || bytes < 8 || memcmp(src, "caff\0\1", 6))return -1;
  memset(&v, 0, sizeof v);
  while (p < bytes) {
    const uint8_t*id,*d;
    uint64_t n;
    size_t z;
    if (bytes - p < 12)return -1;
    id = src + p;
    n = cats_caf_pcm_get_v1755(id + 4, 8);
    p += 12;
    d = src + p;
    if (n == UINT64_MAX) {
      if (memcmp(id, "data", 4))return -1;
      z = bytes - p;
    } else {
      if (n > INT64_MAX || n > bytes - p)return -1;
      z = (size_t)n;
    }
    if (!desc && memcmp(id, "desc", 4))return -1;
    if (!memcmp(id, "desc", 4)) {
      uint64_t rb;
      uint32_t flags, bpp;
      if (desc || z != 32 || memcmp(d + 8, "lpcm", 4) || cats_caf_pcm_get_v1755(d + 20, 4) != 1 || sizeof(double) != 8)return -1;
      rb = cats_caf_pcm_get_v1755(d, 8);
      memcpy(&v.config.rate, &rb, 8);
      flags = (uint32_t)cats_caf_pcm_get_v1755(d + 12, 4);
      bpp = (uint32_t)cats_caf_pcm_get_v1755(d + 16, 4);
      v.config.channels = (unsigned)cats_caf_pcm_get_v1755(d + 24, 4);
      v.config.bits = (unsigned)cats_caf_pcm_get_v1755(d + 28, 4);
      v.config.is_float = flags & 1u;
      v.config.big_endian = !(flags & 2u);
      if (flags & ~3u || !v.config.channels || bpp % v.config.channels || !bpp)return -1;
      v.config.storage_bytes = bpp / v.config.channels;
      if (cats_caf_pcm_shape_v1755(&v.config, &r, &w) || w != bpp)return -1;
      desc = 1;
    } else if (!memcmp(id, "chan", 4)) {
      uint32_t tag, mask, count;
      if (v.has_layout || z < 12)return -1;
      tag = (uint32_t)cats_caf_pcm_get_v1755(d, 4);
      mask = (uint32_t)cats_caf_pcm_get_v1755(d + 4, 4);
      count = (uint32_t)cats_caf_pcm_get_v1755(d + 8, 4);
      if ((uint64_t)count * 20u != z - 12u)return -1;
      if (tag == 0) {
        if (count != v.config.channels)return -1;
      } else if (tag == 0x10000u) {
        if (count || !mask || cats_caf_pcm_pop_v1755(mask) != v.config.channels || mask & ~UINT32_C(0x3ffff))return -1;
        v.config.channel_mask = mask;
      } else if (count || (tag & 0xffffu) != v.config.channels)return -1;
      v.has_layout = 1;
      v.layout_tag = tag;
    } else if (!memcmp(id, "data", 4)) {
      if (data || z < 4)return -1;
      data = 1;
      v.data = d + 4;
      v.data_bytes = z - 4;
      v.unknown_size = n == UINT64_MAX;
      v.edit_count = (uint32_t)cats_caf_pcm_get_v1755(d, 4);
    }
    p += z;
  }
  if (!desc || !data || !w || v.data_bytes % w)return -1;
  v.frames = v.data_bytes / w;
  *out = v;
  return 0;
}
/* Decode selected frames to canonical LE samples, without changing float bits.
 * A NULL destination validates/counts selected samples. Nonzero low padding
 * is rejected (including the zero byte in unpacked 24-bit). */
static inline int cats_caf_pcm_decode_v1755(const cats_caf_pcm_view_v1755*v, uint64_t first, size_t frames, uint8_t*dst, size_t cap, size_t*written)
{
  unsigned r, w, b, k, pad, mask;
  size_t start, n, wn;
  const uint8_t*src;
  if (!v || !written || !v->data || cats_caf_pcm_shape_v1755(&v->config, &r, &w) || v->data_bytes % w || v->frames != v->data_bytes / w || first > v->frames || frames > v->frames - first || frames > SIZE_MAX / r)return -1;
  start = (size_t)first * w;
  n = frames * r;
  wn = frames * w;
  src = v->data + start;
  if (dst && cap < n)return -2;
  if (dst && n && wn) {
    uintptr_t a = (uintptr_t)dst, z = (uintptr_t)src;
    if (a <= z ? z - a < n : a - z < wn)return -1;
  }
  b = r / v->config.channels;
  k = w / v->config.channels;
  pad = k - b;
  mask = (1u << ((8u-v->config.bits % 8u) % 8u)) - 1u;
  for (size_t i = 0; i < wn; i += k) {
    for (unsigned j = 0; j < pad; j++)if (src[i + (v->config.big_endian ? k - 1u-j : j)])return -1;
    if (src[i + (v->config.big_endian ? k - 1u-pad : pad)]&mask)return -1;
  }
  if (dst) {
    if (!v->config.big_endian && !pad)memcpy(dst, src, n);
    else for (size_t i = 0, j = 0; i < wn; i += k, j += b)for (unsigned x = 0; x < b; x++)dst[j + x] = src[i + (v->config.big_endian ? k - 1u-pad - x : pad + x)];
  }
  *written = n;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_CAF_PCM_V1755_H */

#endif /* CATS_CAF_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_CAF_API_V1
#define CATS_CAF_API_V1

/* Preserve packed and padded LPCM without passing through the s16 API. */
static inline int cats_caf__audio_lpcm(const uint8_t *data, size_t frames, unsigned channels,
    unsigned rate, unsigned bits, unsigned width, int little, int floating, cats_audio *out)
{
  if (!frames || frames > SIZE_MAX / channels / sizeof(int32_t)) return CATS_ERR_DECODE;
  size_t count = frames * channels;
  int32_t *pcm = (int32_t *)malloc(count * sizeof *pcm);
  if (!pcm) return CATS_ERR_NOMEM;
  for (size_t i = 0; i < count; i++, data += width) {
    if (floating) {
      double v;
      if (bits == 32) {
        uint32_t u = cats_native_caf__u32(data, little);
        float f;
        memcpy(&f, &u, sizeof f);
        v = f;
      } else {
        uint64_t u = cats_native_caf__u64(data, little);
        memcpy(&v, &u, sizeof v);
      }
      double q = floor(v * 2147483648.0 + 0.5);
      pcm[i] = (int32_t)(q >= 2147483648.0 ? INT32_MAX : q < -2147483648.0 ? INT32_MIN : q == q ? q : 0);
    } else {
      uint32_t u = 0;
      for (unsigned j = 0; j < width; j++)
        u = (u << 8) | data[little ? width - 1 - j : j];
      u >>= width * 8 - bits;
      uint32_t sign = UINT32_C(1) << (bits - 1);
      pcm[i] = (int32_t)((int64_t)(u ^ sign) - sign);
    }
  }
  out->pcm = pcm;
  out->frames = frames;
  out->channels = channels;
  out->sample_rate = rate;
  out->bits = floating ? 32 : bits;
  return CATS_OK;
}

static inline int cats_caf__decode_all(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_caf_info ci;
  size_t frames = 0, cap;
  int16_t *p16;
  int rc;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 4 || memcmp(src, "caff", 4)) return CATS_ERR_FORMAT;
  if (cats_caf_probe(src, n, &ci)) {
    /* Extended LPCM (including 24-in-32 and multichannel). */
    cats_caf_pcm_view_v1755 v;
    size_t packed;
    if (cats_caf_pcm_open_v1755(src, n, &v) || v.config.rate > 384000 ||
        v.config.rate != (unsigned)v.config.rate ||
        cats_caf_pcm_decode_v1755(&v, 0, (size_t)v.frames, NULL, 0, &packed)) return CATS_ERR_FORMAT;
    return cats_caf__audio_lpcm(v.data, (size_t)v.frames, v.config.channels, (unsigned)v.config.rate,
        v.config.bits, v.config.storage_bytes, !v.config.big_endian, v.config.is_float, out);
  }
  if (ci.format == CATS_CAF_LPCM && ci.bits > 8)
    return cats_caf__audio_lpcm(ci.audio, ci.audio_bytes / ci.bytes_per_packet, ci.channels,
        ci.sample_rate, ci.bits, ci.bits / 8, ci.format_flags & 2u, ci.format_flags & 1u, out);
  cap = (ci.audio_bytes / (ci.bytes_per_packet ? ci.bytes_per_packet : 1) + 1) *
        (ci.frames_per_packet ? ci.frames_per_packet : 1) * ci.channels + 65536;
  p16 = (int16_t *)malloc(cap * sizeof *p16);
  if (!p16) {
    return CATS_ERR_NOMEM;
  }
  if (cats_caf_decode(src, n, p16, cap, &frames, &ci)) {
    free(p16);
    return CATS_ERR_DECODE;
  }
  rc = cats__audio_from_s16(out, p16, frames, ci.channels, ci.sample_rate);
  free(p16);
  return rc;
}
/* Fixed-size CAF packets can include encoder priming and trailing padding.
 * Decode all packets first so IMA4 keeps its predictor across the cut. */
static inline int cats_caf_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  int rc = cats_caf__decode_all(src, n, out);
  if (rc != CATS_OK) return rc;
  const uint8_t *pakt = NULL;
  unsigned fpp = 0;
  size_t at = 8;
  while (n - at >= 12) {
    const uint8_t *chunk = src + at;
    uint64_t size = cats_native_caf__be64(chunk + 4);
    at += 12;
    if (size > n - at) break; /* includes open-ended data */
    if (!memcmp(chunk, "desc", 4) && size == 32)
      fpp = cats_native_caf__be32(src + at + 20);
    if (!memcmp(chunk, "pakt", 4)) {
      if (pakt || size < 24) return CATS_OK;
      pakt = src + at;
    }
    at += (size_t)size;
  }
  if (pakt && fpp && out->frames % fpp == 0 &&
      cats_native_caf__be64(pakt) == out->frames / fpp) {
    uint64_t valid = cats_native_caf__be64(pakt + 8);
    uint32_t skip = cats_native_caf__be32(pakt + 16);
    uint32_t tail = cats_native_caf__be32(pakt + 20);
    if (valid && valid <= out->frames && skip <= INT32_MAX && tail <= INT32_MAX &&
        out->frames - valid == (uint64_t)skip + tail) {
      if (skip) memmove(out->pcm, out->pcm + (size_t)skip * out->channels,
                        (size_t)valid * out->channels * sizeof *out->pcm);
      out->frames = (size_t)valid;
    }
  }
  return CATS_OK;
}

static inline int cats_caf_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  int16_t *s16;
  uint8_t *dst;
  size_t cap, wr = 0;
  (void)opt;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  s16 = cats__audio_s16(in);
  cap = in->frames * in->channels * 2 + 4096;
  dst = (uint8_t *)malloc(cap);
  if (!s16 || !dst) {
    free(s16);
    free(dst);
    return CATS_ERR_NOMEM;
  }
  if (cats_caf_encode(s16, in->frames, in->channels, in->sample_rate, dst, cap, &wr)) {
    free(s16);
    free(dst);
    return CATS_ERR_ENCODE;
  }
  free(s16);
  *out = dst;
  *out_n = wr;
  return CATS_OK;
}
#endif /* CATS_CAF_API_V1 */

/* ==== cats common API (end) ==== */
