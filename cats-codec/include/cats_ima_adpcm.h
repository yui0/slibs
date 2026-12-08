/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for ima_adpcm; source includes preserved.
 *
 * include-only: implementation is enabled automatically
 *
 * Basic usage:
 *	// cats_ima_adpcm.h has no encoder/decoder behind the common API yet;
 *	// cats_ima_adpcm_audio_decode/encode return CATS_ERR_UNSUPPORTED. Use the native API below.
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_ima_adpcm_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_ima_adpcm_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 */
#ifndef CATS_IMA_ADPCM_IMPLEMENTATION
#define CATS_IMA_ADPCM_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_IMA_IMPLEMENTATION
#define CATS_NATIVE_IMA_IMPLEMENTATION
#endif
#ifndef CATS_IMA_ADPCM_SINGLE_DISTRIBUTION_V961
#define CATS_IMA_ADPCM_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
#define CATS_IMA_ADPCM_IMPLEMENTATION
/* entry: cats_ima_adpcm.h */
/* SPDX-License-Identifier: MPL-2.0
 * Native WAV IMA/DVI ADPCM mono/stereo block codec, PCM16.
 * Define CATS_IMA_ADPCM_IMPLEMENTATION in one translation unit.
 */
#ifndef CATS_IMA_ADPCM_H
#define CATS_IMA_ADPCM_H
#if defined(CATS_IMA_ADPCM_IMPLEMENTATION) && !defined(CATS_NATIVE_IMA_IMPLEMENTATION)
#define CATS_NATIVE_IMA_IMPLEMENTATION
#endif

/* ---- inlined from cats_native_ima_adpcm.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
/* cats_native_ima_adpcm.h - standalone IMA/DVI ADPCM WAVE block codec, C99.
 * One translation unit: #define CATS_NATIVE_IMA_IMPLEMENTATION before including.
 * Input/output PCM is interleaved signed 16-bit. No allocation or IO.
 * Data format: WAVE IMA ADPCM (format tag 0x0011), not QuickTime IMA4.
 */
#ifndef CATS_NATIVE_IMA_ADPCM_H
#define CATS_NATIVE_IMA_ADPCM_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_NATIVE_IMA_OK 0
#define CATS_NATIVE_IMA_INVALID -1
#define CATS_NATIVE_IMA_SPACE -2
#define CATS_NATIVE_IMA_TRUNCATED -3
/* block_bytes: mono >=5; stereo >=16 and divisible by 8.
 * samples per channel, including one uncompressed seed sample. */
static inline size_t cats_native_ima_block_samples(unsigned channels, size_t block_bytes);
/* Exactly `cats_native_ima_block_samples()` frames expected. `pcm_samples` counts int16 elements;
 * `out_bytes` is byte capacity. On success *written = block_bytes. */
static inline int cats_native_ima_encode_block(const int16_t *pcm, size_t pcm_samples, unsigned channels,
    size_t block_bytes, uint8_t *out, size_t out_bytes, size_t *written);
/* Returns decoded samples-per-channel in *frames and interleaved PCM. */
static inline int cats_native_ima_decode_block(const uint8_t *block, size_t block_bytes, unsigned channels,
    int16_t *pcm, size_t pcm_samples, size_t *frames);
/* Return 0 and fill a canonical 60-byte WAVE header for `blocks` blocks.
 * Each block has samples_per_block frames, including 1 seed PCM sample. */
static inline int cats_native_ima_write_wav_header(uint8_t out[60], unsigned sample_rate, unsigned channels,
    unsigned block_align, uint32_t blocks, uint32_t total_frames);
/* Parse format 0x11 RIFF/WAVE. Chunk order/unknown chunks supported.
 * PCM duration from fact chunk if present; *pcm_frames=0 otherwise. */
static inline int cats_native_ima_parse_wav(const uint8_t *wav, size_t wav_bytes, unsigned *rate, unsigned *channels,
    unsigned *block_align, unsigned *samples_per_block,
    const uint8_t **data, size_t *data_bytes, uint32_t *pcm_frames);
#ifdef __cplusplus
}
#endif
#endif

#ifdef CATS_NATIVE_IMA_IMPLEMENTATION
#ifndef CATS_NATIVE_IMA_IMPLEMENTED
#define CATS_NATIVE_IMA_IMPLEMENTED
#include <string.h>
static const int cats_native_ima_steps[89] = {
  7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80,
  88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
  598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499,
  2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493,
  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};
static const int8_t cats_native_ima_index_adj[16] = {-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8};
typedef struct {
  int pred, index;
} cats_native_ima_state;
static int cats_native_ima_clamp16(int x)
{
  return x > 32767 ? 32767 : x < -32768 ? -32768 : x;
}
static int cats_native_ima_decode_nibble(cats_native_ima_state *s, int nib)
{
  int step = cats_native_ima_steps[s->index], diff = (step * (2 * (nib & 7) +1)) >> 3;
  s->pred = cats_native_ima_clamp16(s->pred + ((nib & 8) ? -diff : diff));
  s->index += cats_native_ima_index_adj[nib];
  if (s->index < 0)s->index = 0;
  if (s->index > 88)s->index = 88;
  return s->pred;
}
static int cats_native_ima_encode_nibble(cats_native_ima_state *s, int sample)
{
  int step = cats_native_ima_steps[s->index], delta = sample - s->pred, code = 0, diff;
  if (delta < 0) {
    code = 8;
    delta = -delta;
  }
  if (delta >= step) {
    code |= 4;
    delta -= step;
  }
  if (delta >= step / 2) {
    code |= 2;
    delta -= step / 2;
  }
  if (delta >= step / 4) {
    code |= 1;
  }
  /* One multiplication preserves fractional contributions until final division.
   * The earlier sum of right-shifted terms systematically rounded low. */
  diff = (step * (2 * (code & 7) +1)) >> 3;
  s->pred = cats_native_ima_clamp16(s->pred + ((code & 8) ? -diff : diff));
  s->index += cats_native_ima_index_adj[code];
  if (s->index < 0)s->index = 0;
  if (s->index > 88)s->index = 88;
  return code;
}
static inline size_t cats_native_ima_block_samples(unsigned channels, size_t bytes)
{
  if (channels == 1)return bytes >= 5 && bytes <= (SIZE_MAX - 4) / 2 ? 1 + (bytes - 4) * 2 : 0;
  if (channels == 2)return bytes >= 16 && (bytes % 8) == 0 ? 1 + (bytes - 8) : 0;
  return 0;
}
static void cats_native_ima_write16(uint8_t *p, unsigned v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}
static void cats_native_ima_write32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16);
  p[3] = (uint8_t)(v >> 24);
}
static unsigned cats_native_ima_le16(const uint8_t *p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8);
}
static uint32_t cats_native_ima_le32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline int cats_native_ima_encode_block(const int16_t *pcm, size_t count, unsigned channels, size_t bytes, uint8_t *out, size_t cap, size_t *written)
{
  cats_native_ima_state s[2] = {{0, 0}, {0, 0}};
  size_t f = cats_native_ima_block_samples(channels, bytes), t, i, ch;
  if (written) * written = 0;
  if (!pcm || !out || !written || !f || f > SIZE_MAX / channels || count != f * channels || bytes > cap)return bytes > cap ? CATS_NATIVE_IMA_SPACE : CATS_NATIVE_IMA_INVALID;
  for (ch = 0; ch < channels; ch++) {
    size_t j, look = f < 9 ? f : 9;
    unsigned long long sum = 0;
    int target;
    s[ch].pred = pcm[ch];
    for (j = 1; j < look; j++) {
      int diff = (int)pcm[j * channels + ch] - (int)pcm[(j - 1) * channels + ch];
      sum += (unsigned)(diff < 0 ? -diff : diff);
    }
    target = (look > 1) ? (int)(sum * 4 / (5 * (look - 1))) : 0;
    while (s[ch].index < 88 && cats_native_ima_steps[s[ch].index] < target)s[ch].index++;
    out[ch * 4] = (uint8_t)s[ch].pred;
    out[ch * 4 + 1] = (uint8_t)((unsigned)s[ch].pred >> 8);
    out[ch * 4 + 2] = (uint8_t)s[ch].index;
    out[ch * 4 + 3] = 0;
  }
  if (channels == 1) {
    for (i = 1; i < f; i += 2) {
      int a = cats_native_ima_encode_nibble(&s[0], pcm[i]);
      int b = cats_native_ima_encode_nibble(&s[0], pcm[i + 1]);
      out[4 + (i - 1) / 2] = (uint8_t)(a | (b << 4));
    }
  } else {
    /* Microsoft IMA WAV stereo stores 8 samples/channel in alternating 4-byte groups. */
    for (t = 1; t < f; t += 8) {
      size_t offset = 8 + (t - 1);
      for (ch = 0; ch < 2; ch++)for (i = 0; i < 8; i += 2) {
          int a = cats_native_ima_encode_nibble(&s[ch], pcm[2 * (t + i) + ch]);
          int b = cats_native_ima_encode_nibble(&s[ch], pcm[2 * (t + i + 1) + ch]);
          out[offset + ch * 4 + i / 2] = (uint8_t)(a | (b << 4));
        }
    }
  }
  *written = bytes;
  return 0;
}
static inline int cats_native_ima_decode_block(const uint8_t *data, size_t bytes, unsigned channels, int16_t *pcm, size_t cap, size_t *frames)
{
  cats_native_ima_state s[2] = {{0, 0}, {0, 0}};
  size_t f = cats_native_ima_block_samples(channels, bytes), ch, i, t;
  if (frames) * frames = 0;
  if (!data || !pcm || !frames || !f || f > SIZE_MAX / channels)return CATS_NATIVE_IMA_INVALID;
  if (cap < f * channels)return CATS_NATIVE_IMA_SPACE;
  for (ch = 0; ch < channels; ch++) {
    int idx = data[4 * ch + 2];
    if (idx > 88 || data[4 * ch + 3] != 0)return CATS_NATIVE_IMA_INVALID;
    s[ch].pred = (int16_t)cats_native_ima_le16(data + ch * 4);
    s[ch].index = idx;
    pcm[ch] = (int16_t)s[ch].pred;
  }
  if (channels == 1) {
    for (i = 1; i < f; i += 2) {
      uint8_t b = data[4 + (i - 1) / 2];
      pcm[i] = (int16_t)cats_native_ima_decode_nibble(s, b & 15);
      pcm[i + 1] = (int16_t)cats_native_ima_decode_nibble(s, b >> 4);
    }
  } else {
    for (t = 1; t < f; t += 8) {
      size_t off = 8 + t - 1;
      for (ch = 0; ch < 2; ch++)for (i = 0; i < 8; i += 2) {
          uint8_t b = data[off + ch * 4 + i / 2];
          pcm[2 * (t + i) + ch] = (int16_t)cats_native_ima_decode_nibble(&s[ch], b & 15);
          pcm[2 * (t + i + 1) + ch] = (int16_t)cats_native_ima_decode_nibble(&s[ch], b >> 4);
        }
    }
  }
  *frames = f;
  return 0;
}
static inline int cats_native_ima_write_wav_header(uint8_t out[60], unsigned rate, unsigned channels, unsigned align, uint32_t blocks, uint32_t frames)
{
  uint64_t total = (uint64_t)blocks * align;
  size_t spb = cats_native_ima_block_samples(channels, align);
  uint64_t br = spb ? (uint64_t)rate * align / spb : 0;
  if (!out || !rate || !spb || spb > 65535 || align > 65535 || total > UINT32_MAX - 52 || br > UINT32_MAX || frames > (uint64_t)blocks * spb)return CATS_NATIVE_IMA_INVALID;
  memset(out, 0, 60);
  memcpy(out, "RIFF", 4);
  cats_native_ima_write32(out + 4, (uint32_t)(52 + total));
  memcpy(out + 8, "WAVEfmt ", 8);
  cats_native_ima_write32(out + 16, 20);
  cats_native_ima_write16(out + 20, 17);
  cats_native_ima_write16(out + 22, channels);
  cats_native_ima_write32(out + 24, rate);
  cats_native_ima_write32(out + 28, (uint32_t)br);
  cats_native_ima_write16(out + 32, align);
  cats_native_ima_write16(out + 34, 4);
  cats_native_ima_write16(out + 36, 2);
  cats_native_ima_write16(out + 38, (unsigned)spb);
  memcpy(out + 40, "fact", 4);
  cats_native_ima_write32(out + 44, 4);
  cats_native_ima_write32(out + 48, frames);
  memcpy(out + 52, "data", 4);
  cats_native_ima_write32(out + 56, (uint32_t)total);
  return CATS_NATIVE_IMA_OK;
}
static inline int cats_native_ima_parse_wav(const uint8_t *w, size_t n, unsigned *rate, unsigned *ch, unsigned *align, unsigned *spb,
    const uint8_t **data, size_t *data_bytes, uint32_t *frames)
{
  size_t pos = 12;
  int have_fmt = 0, have_data = 0;
  if (!w || !rate || !ch || !align || !spb || !data || !data_bytes || !frames || n < 12 || memcmp(w, "RIFF", 4) || memcmp(w + 8, "WAVE", 4))return CATS_NATIVE_IMA_INVALID;
  *rate = *ch = *align = *spb = 0;
  *frames = 0;
  *data = NULL;
  *data_bytes = 0;
  /* Do not read bytes past the RIFF chunk, even when trailing data is present. */
  {
    uint64_t declared = (uint64_t)cats_native_ima_le32(w + 4) +8;
    if (declared > n)return CATS_NATIVE_IMA_TRUNCATED;
    if (declared < 12)return CATS_NATIVE_IMA_INVALID;
    n = (size_t)declared;
  }
  while (pos + 8 <= n) {
    size_t size = cats_native_ima_le32(w + pos + 4), chunk = pos + 8;
    if (size > n - chunk)return CATS_NATIVE_IMA_TRUNCATED;
    if (!memcmp(w + pos, "fmt ", 4)) {
      if (size < 20 || cats_native_ima_le16(w + chunk) != 17 || cats_native_ima_le16(w + chunk + 14) != 4)return CATS_NATIVE_IMA_INVALID;
      /* fmt: format=0,channels=2,rate=4,byterate=8,align=12,bits=14,cbSize=16,samples=18 */
      *ch = cats_native_ima_le16(w + chunk + 2);
      *rate = cats_native_ima_le32(w + chunk + 4);
      *align = cats_native_ima_le16(w + chunk + 12);
      *spb = cats_native_ima_le16(w + chunk + 18);
      if (!*rate || *spb != cats_native_ima_block_samples(*ch, *align))return CATS_NATIVE_IMA_INVALID;
      have_fmt = 1;
    } else if (!memcmp(w + pos, "fact", 4)) {
      if (size >= 4) * frames = cats_native_ima_le32(w + chunk);
    } else if (!memcmp(w + pos, "data", 4)) {
      *data = w + chunk;
      *data_bytes = size;
      have_data = 1;
    }
    if (size > SIZE_MAX - chunk - 1)return CATS_NATIVE_IMA_INVALID;
    pos = chunk + size + (size & 1);
  }
  return have_fmt && have_data ? CATS_NATIVE_IMA_OK : CATS_NATIVE_IMA_INVALID;
}
#endif
#endif


/* ---- end cats_native_ima_adpcm.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
static inline size_t cats_ima_adpcm_frames(unsigned channels, size_t block_bytes)
{
  return cats_native_ima_block_samples(channels, block_bytes);
}
static inline int cats_ima_adpcm_encode(const int16_t *pcm, size_t pcm_samples, unsigned channels,
                                        size_t block_bytes, uint8_t *dst, size_t cap, size_t *written)
{
  return cats_native_ima_encode_block(pcm, pcm_samples, channels, block_bytes, dst, cap, written);
}
static inline int cats_ima_adpcm_decode(const uint8_t *src, size_t block_bytes, unsigned channels,
                                        int16_t *pcm, size_t cap_samples, size_t *frames)
{
  return cats_native_ima_decode_block(src, block_bytes, channels, pcm, cap_samples, frames);
}
#ifdef __cplusplus
}
#endif
#endif


/* SPDX-License-Identifier: MPL-2.0
 * Microsoft ADPCM (RIFF WAVE format tag 0x0002), 4-bit, mono/stereo.
 * Seven standard predictor pairs; independent block predictor/step search.
 * Original implementation. No companion header or external codec required.
 */
#ifndef CATS_MS_ADPCM_H
#define CATS_MS_ADPCM_H
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
static const int cats_ms_adpcm__coeff[7][2] = {{256, 0}, {512, -256}, {0, 0}, {192, 64}, {240, 0}, {460, -208}, {392, -232}};
static const unsigned cats_ms_adpcm__adapt[16] = {230, 230, 230, 230, 307, 409, 512, 614, 768, 614, 512, 409, 307, 230, 230, 230};
typedef struct {
  int a, b;
  unsigned delta, coef;
} cats_ms_adpcm__state;
typedef struct {
  size_t frames, blocks, padded_frames, bytes;
} cats_ms_adpcm_stats;
static inline size_t cats_ms_adpcm_block_frames(unsigned channels, size_t block_bytes)
{
  if ((channels != 1 && channels != 2) || block_bytes <= 7u * channels || block_bytes > 32768)return 0;
  return 2 + (block_bytes - 7u * channels) * 2u / channels;
}
static inline void cats_ms_adpcm__put16(uint8_t *p, unsigned v)
{
  p[0] = (uint8_t)v;
  p[1] = (uint8_t)(v >> 8);
}
static inline void cats_ms_adpcm__put32(uint8_t *p, uint32_t v)
{
  cats_ms_adpcm__put16(p, v);
  cats_ms_adpcm__put16(p + 2, v >> 16);
}
static inline unsigned cats_ms_adpcm__get16(const uint8_t *p)
{
  return (unsigned)p[0] | ((unsigned)p[1] << 8);
}
static inline int cats_ms_adpcm__signed16(const uint8_t *p)
{
  unsigned u = cats_ms_adpcm__get16(p);
  return u < 32768 ? (int)u : (int)u - 65536;
}
static inline int cats_ms_adpcm__predict(const cats_ms_adpcm__state *s)
{
  return (s->a * cats_ms_adpcm__coeff[s->coef][0] + s->b * cats_ms_adpcm__coeff[s->coef][1]) / 256;
}
/* Guard malicious block inputs before adaptation can overflow a decoder. */
static inline int cats_ms_adpcm__step(cats_ms_adpcm__state *s, unsigned n)
{
  int signed_n = n < 8 ? (int)n : (int)n - 16;
  int64_t v = (int64_t)cats_ms_adpcm__predict(s) + (int64_t)signed_n * s->delta;
  uint64_t d = (uint64_t)s->delta * cats_ms_adpcm__adapt[n] / 256;
  if (d > UINT32_C(0x0fffffff))return -1;
  s->b = s->a;
  s->a = v > 32767 ? 32767 : v < -32768 ? -32768 : (int)v;
  s->delta = d < 16 ? 16 : (unsigned)d;
  return 0;
}
static inline unsigned cats_ms_adpcm__quant(cats_ms_adpcm__state *s, int x)
{
  int d = x - cats_ms_adpcm__predict(s), a = d < 0 ? -d : d;
  unsigned q = ((unsigned)a + s->delta / 2) / s->delta;
  int n = d < 0 ? -(int)(q > 8 ? 8 : q) : (int)(q > 7 ? 7 : q);
  unsigned nib = (unsigned)n & 15u;
  /* With nearest residual quantization, delta remains bounded by the
   * source and predictor range, not by block duration. */
  (void)cats_ms_adpcm__step(s, nib);
  return nib;
}
static inline unsigned cats_ms_adpcm__seed(unsigned v)
{
  return v < 16 ? 16 : v > 32767 ? 32767 : v;
}
static inline int cats_ms_adpcm__sample(const int16_t *pcm, size_t frames, unsigned ch, unsigned c, size_t i)
{
  return pcm[(i < frames ? i : frames - 1) * ch + c];
}
/* Exactly one full block, or a short final block padded by the final sample.
 * pcm_samples counts interleaved int16 values. Output capacity is in bytes.
 * Returns 0 or -1 (invalid input/capacity); no output writes on failure. */
static inline int cats_ms_adpcm_encode_block(const int16_t *pcm, size_t pcm_samples, unsigned channels,
    size_t block_bytes, uint8_t *dst, size_t cap, size_t *written)
{
  size_t spb = cats_ms_adpcm_block_frames(channels, block_bytes), frames, i;
  unsigned c, p, j;
  if (!spb || !pcm || !dst || !written || !pcm_samples || pcm_samples % channels || cap < block_bytes)return -1;
  frames = pcm_samples / channels;
  if (frames > spb)return -1;
  memset(dst, 0, block_bytes);
  for (c = 0; c < channels; c++) {
    uint64_t best = UINT64_MAX;
    unsigned bestp = 0, bestd = 16;
    int a = cats_ms_adpcm__sample(pcm, frames, channels, c, 1), b = pcm[c];
    cats_ms_adpcm__state s;
    for (p = 0; p < 7; p++) {
      uint64_t sum = 0;
      unsigned peak = 0, seed[6];
      size_t limit = frames < 34 ? frames : 34;
      s.a = a;
      s.b = b;
      s.coef = p;
      s.delta = 16;
      for (i = 2; i < limit; i++) {
        int x = cats_ms_adpcm__sample(pcm, frames, channels, c, i), d = x - cats_ms_adpcm__predict(&s);
        unsigned ad = (unsigned)(d < 0 ? -d : d);
        sum += ad;
        if (ad > peak)peak = ad;
        s.b = s.a;
        s.a = x;
      }
      j = limit > 2 ? (unsigned)(sum / (limit - 2)) : 16;
      seed[0] = 16;
      seed[1] = cats_ms_adpcm__seed(j / 2);
      seed[2] = cats_ms_adpcm__seed(j);
      seed[3] = cats_ms_adpcm__seed(peak / 7);
      seed[4] = cats_ms_adpcm__seed(peak / 3);
      seed[5] = cats_ms_adpcm__seed(peak);
      for (j = 0; j < 6; j++) {
        uint64_t error = 0;
        s.a = a;
        s.b = b;
        s.coef = p;
        s.delta = seed[j];
        for (i = 2; i < frames; i++) {
          int x = cats_ms_adpcm__sample(pcm, frames, channels, c, i), e;
          (void)cats_ms_adpcm__quant(&s, x);
          e = x - s.a;
          error += (uint64_t)((int64_t)e * e);
          if (error >= best)break;
        }
        if (error < best) {
          best = error;
          bestp = p;
          bestd = seed[j];
        }
      }
    }
    dst[c] = (uint8_t)bestp;
    cats_ms_adpcm__put16(dst + channels + 2 * c, bestd);
    cats_ms_adpcm__put16(dst + 3 * channels + 2 * c, (unsigned)a);
    cats_ms_adpcm__put16(dst + 5 * channels + 2 * c, (unsigned)b);
    s.a = a;
    s.b = b;
    s.coef = bestp;
    s.delta = bestd;
    for (i = 2; i < spb; i++) {
      size_t nib = (i - 2) * channels + c;
      unsigned q = cats_ms_adpcm__quant(&s, cats_ms_adpcm__sample(pcm, frames, channels, c, i));
      dst[7 * channels + nib / 2] |= (uint8_t)(q << (nib & 1 ? 0 : 4));
    }
  }
  *written = block_bytes;
  return 0;
}
/* Standard 7-coefficient block decoder. Two passes preserve output on
 * invalid headers or malicious adaptation overflow. No allocation. */
static inline int cats_ms_adpcm_decode_block(const uint8_t *src, size_t block_bytes, unsigned channels,
    int16_t *pcm, size_t cap_samples, size_t *frames)
{
  size_t spb = cats_ms_adpcm_block_frames(channels, block_bytes), i;
  unsigned c, pass;
  if (!spb || !src || !pcm || !frames || cap_samples < spb * channels)return -1;
  for (c = 0; c < channels; c++) {
    unsigned d = cats_ms_adpcm__get16(src + channels + 2 * c);
    if (src[c] >= 7 || d < 16 || d > 32767)return -1;
  }
  for (pass = 0; pass < 2; pass++)for (c = 0; c < channels; c++) {
      cats_ms_adpcm__state s;
      s.coef = src[c];
      s.delta = cats_ms_adpcm__get16(src + channels + 2 * c);
      s.a = cats_ms_adpcm__signed16(src + 3 * channels + 2 * c);
      s.b = cats_ms_adpcm__signed16(src + 5 * channels + 2 * c);
      if (pass) {
        pcm[c] = (int16_t)s.b;
        pcm[channels + c] = (int16_t)s.a;
      }
      for (i = 2; i < spb; i++) {
        size_t nib = (i - 2) * channels + c;
        unsigned v = src[7 * channels + nib / 2];
        if (cats_ms_adpcm__step(&s, (v >> (nib & 1 ? 0 : 4)) & 15u))return -1;
        if (pass)pcm[i * channels + c] = (int16_t)s.a;
      }
    }
  *frames = spb;
  return 0;
}
/* RIFF WAVE with standard 7 coefficient pairs and exact original fact
 * count. Data is complete fixed-size blocks; some decoders expose padding.
 * Returned buffer is owned by caller (free). On failure outputs unchanged. */
static inline int cats_ms_adpcm_encode_wav(const int16_t *pcm, size_t samples, unsigned rate, unsigned channels,
    unsigned block_bytes, uint8_t **out, size_t *bytes, cats_ms_adpcm_stats *stats)
{
  size_t spb = cats_ms_adpcm_block_frames(channels, block_bytes), frames, blocks, data, total, i, n;
  uint8_t *buf;
  unsigned c;
  cats_ms_adpcm_stats st;
  if (!spb || !pcm || !samples || samples % channels || !out || !bytes || rate < 1 || rate > 384000)return -1;
  frames = samples / channels;
  if (frames > UINT32_MAX)return -1;
  blocks = 1 + (frames - 1) / spb;
  if (blocks > (UINT32_MAX - 100u) / block_bytes || blocks > (SIZE_MAX - 100u) / block_bytes || blocks > SIZE_MAX / spb)return -1;
  data = blocks * block_bytes;
  total = 90 + data + (data & 1u);
  buf = (uint8_t*)malloc(total);
  if (!buf)return -2;
  memset(buf, 0, total);
  memcpy(buf, "RIFF", 4);
  cats_ms_adpcm__put32(buf + 4, (uint32_t)(total - 8));
  memcpy(buf + 8, "WAVEfmt ", 8);
  cats_ms_adpcm__put32(buf + 16, 50);
  cats_ms_adpcm__put16(buf + 20, 2);
  cats_ms_adpcm__put16(buf + 22, channels);
  cats_ms_adpcm__put32(buf + 24, rate);
  cats_ms_adpcm__put32(buf + 28, (uint32_t)((uint64_t)rate * block_bytes / spb));
  cats_ms_adpcm__put16(buf + 32, block_bytes);
  cats_ms_adpcm__put16(buf + 34, 4);
  cats_ms_adpcm__put16(buf + 36, 32);
  cats_ms_adpcm__put16(buf + 38, (unsigned)spb);
  cats_ms_adpcm__put16(buf + 40, 7);
  for (c = 0; c < 7; c++) {
    cats_ms_adpcm__put16(buf + 42 + 4 * c, (unsigned)cats_ms_adpcm__coeff[c][0]);
    cats_ms_adpcm__put16(buf + 44 + 4 * c, (unsigned)cats_ms_adpcm__coeff[c][1]);
  }
  memcpy(buf + 70, "fact", 4);
  cats_ms_adpcm__put32(buf + 74, 4);
  cats_ms_adpcm__put32(buf + 78, (uint32_t)frames);
  memcpy(buf + 82, "data", 4);
  cats_ms_adpcm__put32(buf + 86, (uint32_t)data);
  for (i = 0; i < blocks; i++) {
    size_t start = i * spb, left = frames - start, count = left < spb ? left : spb;
    if (cats_ms_adpcm_encode_block(pcm + start * channels, count * channels, channels, block_bytes, buf + 90 + i * block_bytes, block_bytes, &n)) {
      free(buf);
      return -1;
    }
  }
  st.frames = frames;
  st.blocks = blocks;
  st.padded_frames = blocks * spb - frames;
  st.bytes = total;
  *out = buf;
  *bytes = total;
  if (stats) * stats = st;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_MS_ADPCM_H */

/* v1413: G.726 linear PCM (Annex A-style) 16/24/32/40 kbps and
 * enhanced Apple IMA4, all in the ADPCM family header. */
#ifndef CATS_ADPCM_V1413_H
#define CATS_ADPCM_V1413_H
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
/* ITU-T G.726 (12/90) ADPCM, 16/24/32/40 kbit/s. Written from the
 * recommendation's block diagrams (section 4: INVQAN, ADDA, ANTILOG, TRANS,
 * UPA1/UPA2/UPB, FLOATA/FMULT, FILTA/FILTB, LIMA/LIMB, FUNCTW/FUNCTF,
 * FILTD/FILTE/FILTC, SUBTC, TRIGB, MIX). Quantizer, scale and weighting
 * tables are the normative values of the recommendation. */
typedef struct cats_g726_f11 {
  unsigned sign, exp, mant;
} cats_g726_f11;
typedef struct cats_g726_state {
  cats_g726_f11 sr[2], dq[6];
  int a[2], b[6], pk[2], ap, yu, yl, dms, dml, td, se, sez, y;
  unsigned bits;
} cats_g726_state;
/* Tables mirrored by the sign bit; the quantizer boundaries are inclusive. */
static const int cats_g726__q[4][15] = {
  {260}, {7, 217, 330}, {-125, 79, 177, 245, 299, 348, 399},
  {-122, -16, 67, 138, 197, 249, 297, 338, 377, 412, 444, 474, 501, 527, 552}
};
static const int16_t cats_g726__iq[4][16] = {
  {116, 365}, {INT16_MIN, 135, 273, 373}, {INT16_MIN, 4, 135, 213, 273, 323, 373, 425},
  {INT16_MIN, -66, 28, 104, 169, 224, 274, 318, 358, 395, 429, 459, 488, 514, 539, 566}
};
static const int16_t cats_g726__w[4][16] = {
  {-22, 439}, {-4, 30, 137, 582}, {-12, 18, 41, 64, 112, 198, 355, 1122},
  {14, 14, 24, 39, 40, 41, 58, 100, 141, 179, 219, 280, 358, 440, 529, 696}
};
static const uint8_t cats_g726__f[4][16] = {
  {0, 7}, {0, 1, 2, 7}, {0, 0, 0, 1, 1, 1, 3, 7}, {0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 2, 3, 4, 5, 6, 6}
};
/* Defined arithmetic floor shifts and two's-complement wrapping, including
 * the legacy G.726 linear PCM output convention of the interoperability oracle. */
static inline int cats_g726__asr(int x, unsigned n)
{
  return x >= 0 ? x / (1 << n) : -(int)((-(int64_t)x + ((1u << n) -1u)) / (1u << n));
}
static inline int cats_g726__clip(int v, int lo, int hi)
{
  return v < lo ? lo : v > hi ? hi : v;
}
static inline int cats_g726__s16(int x)
{
  unsigned v = (unsigned)x & 65535u;
  return v >= 32768u ? (int)v - 65536 : (int)v;
}
static inline unsigned cats_g726__log2(unsigned v)
{
  unsigned e = 0;
  while (v > 1) {
    v >>= 1;
    e++;
  }
  return e;
}
static inline cats_g726_f11 cats_g726__float(int x)
{
  cats_g726_f11 f;
  unsigned m = (unsigned)(x < 0 ? -(int64_t)x : x);
  f.sign = x < 0;
  f.exp = m ? cats_g726__log2(m) +1u : 0;
  f.mant = m ? (unsigned)(((uint64_t)m << 6)>>f.exp) : 32;
  return f;
}
static inline int cats_g726__mul(cats_g726_f11 a, cats_g726_f11 b)
{
  unsigned e = a.exp + b.exp, v = (a.mant * b.mant + 48u) >> 4;
  v = e > 19 ? v << (e-19):v>>(19 - e);
  return cats_g726__s16((a.sign ^ b.sign) ? -(int)v : (int)v);
}
static inline int cats_g726_init(cats_g726_state *s, unsigned bits)
{
  if (!s || bits < 2 || bits > 5)return -1;
  memset(s, 0, sizeof(*s));
  s->bits = bits;
  s->y = s->yu = 544;
  s->yl = 34816;
  for (unsigned i = 0; i < 2; i++) {
    s->pk[i] = 1;
    s->sr[i].mant = 32;
  }
  for (unsigned i = 0; i < 6; i++)s->dq[i].mant = 32;
  return 0;
}
static inline int cats_g726__sgn(int x)
{
  return (x > 0) - (x < 0);
}
/* Decode a codeword and advance the common encoder/decoder predictor. */
static inline int cats_g726__update(cats_g726_state *s, unsigned code)
{
  const unsigned nb = s->bits, t = nb - 2, all = (1u << nb) -1u;
  const unsigned dqs = code >> (nb - 1), idx = dqs ? (code ^ all) : code;
  /* INVQAN + ADDA + ANTILOG: quantized difference magnitude. */
  int dql = cats_g726__iq[t][idx] + (s->y >> 2), dqmag = 0;
  if (dql >= 0)dqmag = cats_g726__s16(((128 + (dql & 127)) << ((dql>>7)&15))>>7);
  /* TRANS + TRIGB: detect a partial-band signal transition. */
  int ylint = s->yl >> 15, ylfrac = (s->yl >> 10) & 31;
  int dthr = ylint > 9 ? (31 << 10) : (32 + ylfrac) << ylint;
  int tr = s->td && dqmag > ((dthr + (dthr >> 1)) >> 1);
  int dq = dqs ? -dqmag : dqmag;
  /* RECONS: reconstructed signal and the sign information for the predictors. */
  int sr = cats_g726__s16(s->se + dq), dqsez = s->sez + dq;
  int psg = cats_g726__sgn(dqsez), dsg = cats_g726__sgn(dq);
  if (tr) {
    memset(s->a, 0, sizeof(s->a));
    memset(s->b, 0, sizeof(s->b));
  } else {
    /* UPA2: second-order predictor coefficient. */
    int fa = cats_g726__clip(cats_g726__asr(-s->a[0] * s->pk[0] * psg, 5), -256, 255);
    int a2 = s->a[1] + 128 * psg * s->pk[1] + fa - cats_g726__asr(s->a[1], 7);
    s->a[1] = cats_g726__clip(a2, -12288, 12288);
    /* UPA1 with the LIMB stability bound. */
    int a1 = s->a[0] + 192 * psg * s->pk[0] - cats_g726__asr(s->a[0], 8), lim = 15360 - s->a[1];
    s->a[0] = cats_g726__clip(a1, -lim, lim);
    /* UPB: sixth-order predictor coefficients. */
    for (unsigned i = 0; i < 6; i++) {
      int sg = s->dq[i].sign ? -1 : 1;
      s->b[i] += 128 * dsg * sg - cats_g726__asr(s->b[i], 8);
    }
  }
  /* Shift the signal and quantized-difference histories (FLOATA). */
  s->pk[1] = s->pk[0];
  s->pk[0] = psg ? psg : 1;
  s->sr[1] = s->sr[0];
  s->sr[0] = cats_g726__float(sr);
  for (unsigned i = 5; i > 0; i--)s->dq[i] = s->dq[i - 1];
  s->dq[0] = cats_g726__float(dq);
  s->dq[0].sign = dqs;
  s->td = s->a[1] < -11776; /* TONE */
  /* FUNCTF + FILTD/FILTE: short and long term averages of |I|. */
  int fi = 16 * cats_g726__f[t][idx];
  s->dms += fi + cats_g726__asr(-s->dms, 5);
  s->dml += fi + cats_g726__asr(-s->dml, 7);
  /* SUBTC + FILTC: speed control. */
  if (tr)s->ap = 256;
  else {
    s->ap += cats_g726__asr(-s->ap, 4);
    if (s->y <= 1535 || s->td || abs(4 * s->dms - s->dml) >= (s->dml >> 3))s->ap += 32;
  }
  /* FUNCTW + LIMB + FILTD + MIX: quantizer scale factor adaptation. */
  s->yu = cats_g726__clip(s->y + cats_g726__w[t][idx] + cats_g726__asr(-s->y, 5), 544, 5120);
  s->yl += s->yu + cats_g726__asr(-s->yl, 6);
  int al = s->ap >= 256 ? 64 : s->ap >> 2;
  s->y = (s->yl + (s->yu - (s->yl >> 6)) * al) >> 6;
  /* FILTA/FILTB (FMULT sums) for the next predicted sample. */
  int sezi = 0;
  for (unsigned i = 0; i < 6; i++)sezi += cats_g726__mul(cats_g726__float(cats_g726__asr(s->b[i], 2)), s->dq[i]);
  s->sez = cats_g726__asr(sezi, 1);
  int sei = sezi;
  for (unsigned i = 0; i < 2; i++)sei += cats_g726__mul(cats_g726__float(cats_g726__asr(s->a[i], 2)), s->sr[i]);
  s->se = cats_g726__asr(sei, 1);
  return cats_g726__s16(cats_g726__clip(sr * 4, -65535, 65535));
}
/* Caller initializes state once and preserves it across adjacent blocks.
 * State is not an untrusted serialized input. */
static inline int cats_g726_encode_sample(cats_g726_state *s, int16_t sample, uint8_t *code)
{
  if (!s || !code || s->bits < 2 || s->bits > 5)return -1;
  int d = (int)sample / 4 - s->se;
  unsigned mag = (unsigned)(d < 0 ? -d : d), e = cats_g726__log2(mag), i = 0, half = 1u << (s->bits - 1);
  int logv = (int)(e * 128u+(((mag << 7)>>e)&127u))-(s->y>>2);
  while (i + 1 < half && logv > cats_g726__q[s->bits - 2][i])i++;
  if (d < 0)i = (2u * half - 1u)^i;
  if (s->bits != 2 && i == 0)i = 2u * half - 1u;
  (void)cats_g726__update(s, i);
  *code = (uint8_t)i;
  return 0;
}
static inline int cats_g726_decode_sample(cats_g726_state *s, unsigned code, int16_t *sample)
{
  if (!s || !sample || s->bits < 2 || s->bits > 5 || code >= (1u << s->bits))return -1;
  *sample = (int16_t)cats_g726__update(s, code);
  return 0;
}
/* Byte-aligned packed blocks: little=1 RFC 3551 LSB-first; little=0
 * MSB-first (AAL2). No implicit padding or lost tail bits.
 * Caller-owned buffers; failed preconditions do not alter state or output. */
static inline int cats_g726_encode_block(cats_g726_state *s, const int16_t *pcm, size_t n, unsigned little, uint8_t *out, size_t cap, size_t *written)
{
  if (!s || !pcm || !n || !out || !written || s->bits < 2 || s->bits > 5 || little > 1 || n > SIZE_MAX / s->bits || n * s->bits % 8)return -1;
  size_t bytes = n * s->bits / 8;
  if (cap < bytes)return -2;
  unsigned acc = 0, used = 0;
  size_t at = 0;
  for (size_t i = 0; i < n; i++) {
    uint8_t code = 0;
    cats_g726_encode_sample(s, pcm[i], &code);
    if (little) {
      acc |= (unsigned)code << used;
      used += s->bits;
      if (used >= 8) {
        out[at++] = (uint8_t)acc;
        acc >>= 8;
        used -= 8;
      }
    } else {
      acc = (acc << s->bits) | code;
      used += s->bits;
      if (used >= 8) {
        used -= 8;
        out[at++] = (uint8_t)(acc >> used);
        acc &= (1u << used) -1u;
      }
    }
  }
  *written = at;
  return 0;
}
static inline int cats_g726_decode_block(cats_g726_state *s, const uint8_t *src, size_t bytes, unsigned little, int16_t *pcm, size_t cap, size_t *samples)
{
  if (!s || !src || !bytes || !pcm || !samples || s->bits < 2 || s->bits > 5 || little > 1 || bytes > SIZE_MAX / 8 || bytes * 8 % s->bits)return -1;
  size_t n = bytes * 8 / s->bits;
  if (cap < n)return -2;
  unsigned acc = 0, used = 0, mask = (1u << s->bits) -1u;
  size_t at = 0;
  for (size_t i = 0; i < bytes; i++) {
    if (little) {
      acc |= (unsigned)src[i] << used;
      used += 8;
      while (used >= s->bits) {
        cats_g726_decode_sample(s, acc & mask, pcm + at++);
        acc >>= s->bits;
        used -= s->bits;
      }
    } else {
      acc = (acc << 8) | src[i];
      used += 8;
      while (used >= s->bits) {
        used -= s->bits;
        cats_g726_decode_sample(s, (acc >> used)&mask, pcm + at++);
      }
      acc &= (1u << used) -1u;
    }
  }
  *samples = at;
  return 0;
}

/* IMA4 (Apple QuickTime) improved MPL-2.0 packet engine. Unlike the legacy
 * CAF-only v961 implementation, this uses saturated 16-bit reconstruction,
 * a distinct per-term rounding rule, adaptive initial step index, and
 * optional 8-state error-minimizing trellis. All public APIs are standalone. */
typedef struct cats_ima4_state {
  int predictor;
  unsigned index;
} cats_ima4_state;
static inline void cats_ima4_init(cats_ima4_state *s)
{
  if (s) {
    s->predictor = 0;
    s->index = 0;
  }
}
static inline int cats_ima4__step(cats_ima4_state *s, unsigned code)
{
  int step = cats_native_ima_steps[s->index], d = step >> 3;
  if (code & 1)d += step >> 2;
  if (code & 2)d += step >> 1;
  if (code & 4)d += step;
  s->predictor = cats_native_ima_clamp16(s->predictor + ((code & 8) ? -d : d));
  int idx = (int)s->index + cats_native_ima_index_adj[code];
  s->index = (unsigned)(idx < 0 ? 0 : idx > 88 ? 88 : idx);
  return s->predictor;
}
static inline unsigned cats_ima4__header(cats_ima4_state s)
{
  return ((unsigned)s.predictor & 0xff80u) | s.index;
}
static inline int cats_ima4__state_ok(const cats_ima4_state *s)
{
  return s->index <= 88 && s->predictor >= -32768 && s->predictor <= 32767;
}
static inline int cats_ima4__load(cats_ima4_state *s, unsigned header)
{
  unsigned i = header & 127u;
  int p = cats_g726__s16((int)(header & 0xff80u));
  if (i > 88)return -1;
  if (i != s->index || abs(p - s->predictor) > 127) {
    s->index = i;
    s->predictor = p;
  }
  return 0;
}
/* Stateful packet decoder. For random access initialize state to zero before
 * the first packet. FFmpeg/Apple permit carrying 7 low predictor bits when
 * the next header matches the previous index and rounded predictor. */
static inline int cats_ima4_decode_packet(const uint8_t *src, size_t bytes, unsigned ch, cats_ima4_state state[2], int16_t *pcm, size_t cap)
{
  if (!src || !state || !pcm || ch < 1 || ch > 2 || bytes != 34u * ch)return -1;
  if (cap < 64u * ch)return -2;
  cats_ima4_state tmp[2];
  memcpy(tmp, state, ch * sizeof(*tmp));
  for (unsigned c = 0; c < ch; c++) {
    if (!cats_ima4__state_ok(tmp + c) || cats_ima4__load(tmp + c, ((unsigned)src[34 * c] << 8) | src[34 * c + 1]))return -1;
  }
  for (unsigned c = 0; c < ch; c++)for (unsigned i = 0; i < 64; i++) {
      unsigned b = src[34 * c + 2 + i / 2], code = (i & 1) ? b >> 4 : b & 15;
      pcm[i * ch + c] = (int16_t)cats_ima4__step(tmp + c, code);
    }
  memcpy(state, tmp, ch * sizeof(*tmp));
  return 0;
}
static inline uint64_t cats_ima4__err(int target, int got)
{
  int64_t d = (int64_t)target - got;
  return (uint64_t)(d * d);
}
static inline unsigned cats_ima4__greedy(cats_ima4_state *s, int target)
{
  cats_ima4_state best = *s;
  unsigned code = 0;
  uint64_t cost = UINT64_MAX;
  for (unsigned k = 0; k < 16; k++) {
    cats_ima4_state q = *s;
    uint64_t e = cats_ima4__err(target, cats_ima4__step(&q, k));
    if (e < cost) {
      cost = e;
      best = q;
      code = k;
    }
  }
  *s = best;
  return code;
}
static inline uint64_t cats_ima4__trial(const int16_t *pcm, unsigned stride, unsigned valid, cats_ima4_state s, uint8_t path[32], cats_ima4_state *end)
{
  uint64_t cost = 0;
  memset(path, 0, 32);
  for (unsigned i = 0; i < 64; i++) {
    unsigned k = cats_ima4__greedy(&s, pcm[(i < valid ? i : valid - 1) * stride]);
    if (i < valid)cost += cats_ima4__err(pcm[i * stride], s.predictor);
    path[i / 2] |= (uint8_t)(k << ((i & 1) * 4));
  }
  *end = s;
  return cost;
}
typedef struct cats_ima4__node {
  cats_ima4_state s;
  uint64_t cost;
  uint8_t path[32];
} cats_ima4__node;
/* Bounded beam of 8 distinct (predictor,index) states, with a greedy
 * fallback so the refinement cannot worsen the chosen seed's SSE. */
static inline uint64_t cats_ima4__beam(const int16_t *pcm, unsigned stride, unsigned valid, cats_ima4_state seed, uint8_t path[32], cats_ima4_state *end)
{
  cats_ima4__node cur[8], next[8];
  unsigned n = 1;
  memset(cur, 0, sizeof(cur));
  cur[0].s = seed;
  for (unsigned i = 0; i < valid; i++) {
    unsigned m = 0;
    for (unsigned a = 0; a < n; a++)for (unsigned k = 0; k < 16; k++) {
        cats_ima4__node q = cur[a];
        q.cost += cats_ima4__err(pcm[i * stride], cats_ima4__step(&q.s, k));
        if (m == 8 && q.cost >= next[7].cost)continue;
        unsigned j = 0;
        while (j < m && (next[j].s.predictor != q.s.predictor || next[j].s.index != q.s.index))j++;
        if (j < m) {
          if (next[j].cost <= q.cost)continue;
          for (unsigned z = j + 1; z < m; z++)next[z - 1] = next[z];
          m--;
        }
        q.path[i / 2] |= (uint8_t)(k << ((i & 1) * 4));
        j = m;
        while (j && next[j - 1].cost > q.cost)j--;
        if (j >= 8)continue;
        if (m < 8)m++;
        for (unsigned z = m - 1; z > j; z--)next[z] = next[z - 1];
        next[j] = q;
      }
    memcpy(cur, next, m * sizeof(*cur));
    n = m;
  }
  cats_ima4__node q = cur[0];
  for (unsigned i = valid; i < 64; i++) {
    unsigned k = cats_ima4__greedy(&q.s, pcm[(valid - 1) * stride]);
    q.path[i / 2] |= (uint8_t)(k << ((i & 1) * 4));
  }
  memcpy(path, q.path, 32);
  *end = q.s;
  return q.cost;
}
/* quality=0 adaptive seed + greedy; quality=1 additionally trellis.
 * valid=1..64 PCM frames, remaining samples repeat the last input sample.
 * The previous packet's state is an explicit candidate; other candidate
 * headers are scored using the exact decoder initialization rule. */
static inline int cats_ima4_encode_packet(const int16_t *pcm, unsigned valid, unsigned ch, cats_ima4_state state[2], unsigned quality, uint8_t *dst, size_t cap, uint64_t *sse)
{
  if (!pcm || !state || !dst || !valid || valid > 64 || ch < 1 || ch > 2 || quality > 1)return -1;
  if (cap < 34u * ch)return -2;
  cats_ima4_state tmp[2];
  uint8_t buf[68];
  uint64_t total = 0;
  memcpy(tmp, state, ch * sizeof(*tmp));
  for (unsigned c = 0; c < ch; c++)if (!cats_ima4__state_ok(tmp + c))return -1;
  for (unsigned c = 0; c < ch; c++) {
    unsigned header = cats_ima4__header(tmp[c]), besth = header;
    cats_ima4_state seed = tmp[c], bestseed, bestend, finish;
    uint8_t path[32], bestpath[32];
    cats_ima4__load(&seed, header);
    bestseed = seed;
    uint64_t best = cats_ima4__trial(pcm + c, ch, valid, seed, bestpath, &bestend);
    /* Search 89 step indices at a floor-rounded and a ceil-rounded predictor.
     * First use up to 12 samples to screen candidates, then evaluate the best
     * eight full 64-sample paths. No signal-dependent unbounded search. */
    uint64_t shortcost[8];
    unsigned sh[8], count = 0, look = valid < 12 ? valid : 12;
    int p = cats_g726__s16((int)((unsigned)pcm[c] & 0xff80u));
    for (unsigned r = 0; r < 2; r++) {
      int pred = p + (int)r * 128;
      if (pred > 32640)continue;
      for (unsigned i = 0; i < 89; i++) {
        unsigned h = ((unsigned)pred & 0xff80u) | i;
        cats_ima4_state s = tmp[c];
        uint64_t cost = 0;
        cats_ima4__load(&s, h);
        for (unsigned k = 0; k < look; k++) {
          cats_ima4__greedy(&s, pcm[k * ch + c]);
          cost += cats_ima4__err(pcm[k * ch + c], s.predictor);
        }
        unsigned j = count;
        while (j && shortcost[j - 1] > cost)j--;
        if (j >= 8)continue;
        if (count < 8)count++;
        for (unsigned k = count - 1; k > j; k--) {
          shortcost[k] = shortcost[k - 1];
          sh[k] = sh[k - 1];
        }
        shortcost[j] = cost;
        sh[j] = h;
      }
    }
    for (unsigned i = 0; i < count; i++) {
      seed = tmp[c];
      cats_ima4__load(&seed, sh[i]);
      uint64_t cost = cats_ima4__trial(pcm + c, ch, valid, seed, path, &finish);
      if (cost < best) {
        best = cost;
        besth = sh[i];
        bestseed = seed;
        bestend = finish;
        memcpy(bestpath, path, 32);
      }
    }
    if (quality) {
      uint64_t cost = cats_ima4__beam(pcm + c, ch, valid, bestseed, path, &finish);
      if (cost < best) {
        best = cost;
        bestend = finish;
        memcpy(bestpath, path, 32);
      }
    }
    buf[34 * c] = (uint8_t)(besth >> 8);
    buf[34 * c + 1] = (uint8_t)besth;
    memcpy(buf + 34 * c + 2, bestpath, 32);
    tmp[c] = bestend;
    total += best;
  }
  memcpy(dst, buf, 34u * ch);
  memcpy(state, tmp, ch * sizeof(*tmp));
  if (sse) * sse = total;
  return 0;
}
/* Whole-file IMA4 helpers. PCM arrays contain signed 16-bit values, interleaved.
 * Allocations returned through out are owned by caller (free). */
typedef struct cats_ima4_info {
  unsigned rate, channels;
  size_t frames, packets, padded_frames;
  uint64_t sse;
} cats_ima4_info;
static inline unsigned cats_ima4__be16(const uint8_t *p)
{
  return ((unsigned)p[0] << 8) | p[1];
}
static inline uint32_t cats_ima4__be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static inline uint64_t cats_ima4__be64(const uint8_t *p)
{
  return ((uint64_t)cats_ima4__be32(p) << 32) | cats_ima4__be32(p + 4);
}
static inline void cats_ima4__wr32(uint8_t *p, uint32_t v)
{
  for (unsigned i = 0; i < 4; i++)p[i] = (uint8_t)(v >> (24 - 8 * i));
}
static inline void cats_ima4__wr64(uint8_t *p, uint64_t v)
{
  cats_ima4__wr32(p, (uint32_t)(v >> 32));
  cats_ima4__wr32(p + 4, (uint32_t)v);
}
static inline uint64_t cats_ima4__rate_bits(unsigned r)
{
  /* exact binary64 representation of positive integer */unsigned e = cats_g726__log2(r);
  return ((uint64_t)(1023 + e) << 52) | (((uint64_t)r << (52 - e))&UINT64_C(0xfffffffffffff));
}
static inline unsigned cats_ima4__read_rate(uint64_t d)
{
  unsigned e = (unsigned)((d >> 52) & 2047);
  if (d >> 63 || e < 1023 || e > 1041)return 0;
  unsigned r = (unsigned)(((d & UINT64_C(0xfffffffffffff)) | UINT64_C(0x10000000000000)) >> (1075 - e));
  return cats_ima4__rate_bits(r) == d && r <= 384000 ? r : 0;
}
static inline int cats_ima4__layout(size_t frames, unsigned ch, unsigned rate, unsigned quality, size_t *packets, size_t *bytes)
{
  if (!frames || ch < 1 || ch > 2 || rate < 1||rate>384000||quality>1||frames>SIZE_MAX / ch / 2 || frames > UINT32_MAX - 64)return -1;
  *packets = 1 + (frames - 1) / 64;
  if (*packets > (SIZE_MAX - 4096) / (34u * ch))return -1;
  *bytes = *packets * 34u * ch;
  return 0;
}
static inline int cats_ima4__encode_all(const int16_t *pcm, size_t frames, unsigned ch, unsigned quality, uint8_t *dst, size_t packets, uint64_t *sse)
{
  cats_ima4_state state[2];
  cats_ima4_init(state);
  cats_ima4_init(state + 1);
  uint64_t err = 0;
  for (size_t i = 0; i < packets; i++) {
    size_t remain = frames - i * 64;
    unsigned n = (unsigned)(remain < 64 ? remain : 64);
    uint64_t e = 0;
    if (cats_ima4_encode_packet(pcm + i * 64 * ch, n, ch, state, quality, dst + i * 34 * ch, 34u * ch, &e))return -1;
    err = UINT64_MAX - err < e ? UINT64_MAX : err + e;
  }
  *sse = err;
  return 0;
}
/* Apple CAF v1, constant 34*channels byte packets; compressed sample bits=0.
 * pakt records exact original frames and final packet padding. */
static inline int cats_ima4_encode_caf(const int16_t *pcm, size_t frames, unsigned ch, unsigned rate, unsigned quality, uint8_t **out, size_t *bytes, cats_ima4_info *info)
{
  size_t packets, n;
  uint64_t sse;
  if (!pcm || !out || !bytes || cats_ima4__layout(frames, ch, rate, quality, &packets, &n))return -1;
  uint8_t *p = (uint8_t*)calloc(1, 104 + n);
  if (!p)return -2;
  memcpy(p, "caff", 4);
  p[5] = 1;
  memcpy(p + 8, "desc", 4);
  cats_ima4__wr64(p + 12, 32);
  cats_ima4__wr64(p + 20, cats_ima4__rate_bits(rate));
  memcpy(p + 28, "ima4", 4);
  cats_ima4__wr32(p + 36, 34 * ch);
  cats_ima4__wr32(p + 40, 64);
  cats_ima4__wr32(p + 44, ch);
  memcpy(p + 52, "pakt", 4);
  cats_ima4__wr64(p + 56, 24);
  cats_ima4__wr64(p + 64, 0);
  cats_ima4__wr64(p + 72, frames);
  cats_ima4__wr32(p + 84, (uint32_t)(packets * 64 - frames));
  memcpy(p + 88, "data", 4);
  cats_ima4__wr64(p + 92, n + 4);
  if (cats_ima4__encode_all(pcm, frames, ch, quality, p + 104, packets, &sse)) {
    free(p);
    return -1;
  }
  *out = p;
  *bytes = n + 104;
  if (info) {
    info->rate = rate;
    info->channels = ch;
    info->frames = frames;
    info->packets = packets;
    info->padded_frames = packets * 64 - frames;
    info->sse = sse;
  }
  return 0;
}
/* Read finite/terminal unknown-size CAF data; accept legacy bits=4 as emitted
 * by FFmpeg. Constant-rate pakt has no packet-size entries. */
static inline int cats_ima4_decode_caf(const uint8_t *file, size_t bytes, size_t max_samples, int16_t **out, size_t *samples, cats_ima4_info *info)
{
  if (!file || !out || !samples || bytes < 8 || memcmp(file, "caff\0\1", 6))return -1;
  size_t at = 8, n = 0;
  unsigned rate = 0, ch = 0, bpp = 0;
  const uint8_t *data = NULL,*pakt = NULL;
  int desc = 0;
  while (at < bytes) {
    if (bytes - at < 12)return -1;
    const uint8_t *tag = file + at;
    uint64_t len = cats_ima4__be64(tag + 4);
    at += 12;
    if (len == UINT64_MAX && !memcmp(tag, "data", 4))len = bytes - at;
    if (len > bytes - at)return -1;
    const uint8_t *p = file + at;
    if (!memcmp(tag, "desc", 4)) {
      if (desc++ || len != 32 || memcmp(p + 8, "ima4", 4) || cats_ima4__be32(p + 12) || cats_ima4__be32(p + 20) != 64)return -1;
      rate = cats_ima4__read_rate(cats_ima4__be64(p));
      ch = cats_ima4__be32(p + 24);
      bpp = cats_ima4__be32(p + 16);
      unsigned bits = cats_ima4__be32(p + 28);
      if (!rate || ch < 1 || ch > 2 || bpp != 34 * ch || (bits != 0 && bits != 4))return -1;
    } else if (!memcmp(tag, "data", 4)) {
      if (data || len < 4 || cats_ima4__be32(p))return -1;
      data = p + 4;
      n = (size_t)len - 4;
    } else if (!memcmp(tag, "pakt", 4)) {
      if (pakt || len != 24)return -1;
      pakt = p;
    }
    at += (size_t)len;
  }
  if (!desc || !data || !n || n % bpp)return -1;
  size_t packets = n / bpp;
  if (packets > SIZE_MAX / 64)return -1;
  size_t all = packets * 64, frames = all, priming = 0;
  if (pakt) {
    uint64_t np = cats_ima4__be64(pakt), v = cats_ima4__be64(pakt + 8);
    unsigned first = cats_ima4__be32(pakt + 16), tail = cats_ima4__be32(pakt + 20);
    if ((np && np != packets) || first > all || tail > all - first || v != all - first - tail || !v)return -1;
    frames = (size_t)v;
    priming = first;
  }
  if (frames > SIZE_MAX / ch / 2 || frames * ch > max_samples)return -2;
  int16_t *pcm = (int16_t*)malloc(frames * ch * sizeof(int16_t));
  if (!pcm)return -2;
  cats_ima4_state state[2];
  cats_ima4_init(state);
  cats_ima4_init(state + 1);
  for (size_t k = 0; k < packets; k++) {
    int16_t tmp[128];
    if (cats_ima4_decode_packet(data + k * bpp, bpp, ch, state, tmp, 128)) {
      free(pcm);
      return -1;
    }
    size_t begin = k * 64, end = begin + 64, lo = begin > priming ? begin : priming, hi = end < priming + frames ? end : priming + frames;
    if (hi > lo)memcpy(pcm + (lo - priming) * ch, tmp + (lo - begin) * ch, (hi - lo) * ch * 2);
  }
  *out = pcm;
  *samples = frames * ch;
  if (info) {
    info->rate = rate;
    info->channels = ch;
    info->frames = frames;
    info->packets = packets;
    info->padded_frames = all - frames;
    info->sse = 0;
  }
  return 0;
}
/* QuickTime MOV v1 sound description; fixed packet size with sample-table
 * duration 64 for each packet except a possibly short final packet. */
typedef struct cats_ima4__writer {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_ima4__writer;
static inline void cats_ima4__put(cats_ima4__writer *w, const void *p, size_t n)
{
  if (w->bad || n > w->cap - w->n) {
    w->bad = 1;
    return;
  }
  if (p)memcpy(w->p + w->n, p, n);
  else memset(w->p + w->n, 0, n);
  w->n += n;
}
static inline void cats_ima4__be(cats_ima4__writer *w, uint64_t v, unsigned n)
{
  uint8_t b[8];
  for (unsigned i = 0; i < n; i++)b[i] = (uint8_t)(v >> (8 * (n - 1 - i)));
  cats_ima4__put(w, b, n);
}
static inline size_t cats_ima4__box(cats_ima4__writer *w, const char *tag)
{
  size_t at = w->n;
  cats_ima4__be(w, 0, 4);
  cats_ima4__put(w, tag, 4);
  return at;
}
static inline void cats_ima4__end(cats_ima4__writer *w, size_t at)
{
  if (!w->bad && at <= w->n && w->n - at <= UINT32_MAX)cats_ima4__wr32(w->p + at, (uint32_t)(w->n - at));
  else w->bad = 1;
}
static inline void cats_ima4__matrix(cats_ima4__writer *w)
{
  for (unsigned i = 0; i < 9; i++)cats_ima4__be(w, i == 8 ? 0x40000000u : (i == 0 || i == 4) ? 65536 : 0, 4);
}
static inline int cats_ima4_encode_mov(const int16_t *pcm, size_t frames, unsigned ch, unsigned rate, unsigned quality, uint8_t **out, size_t *bytes, cats_ima4_info *info)
{
  size_t packets, n;
  uint64_t sse;
  unsigned scale = frames == 1 ? 2u : 1u;
  if (!pcm || !out || !bytes || rate > 65535 || cats_ima4__layout(frames, ch, rate, quality, &packets, &n) || n > UINT32_MAX - 4096)return -1;
  cats_ima4__writer w;
  w.p = (uint8_t*)malloc(n + 4096);
  w.n = 0;
  w.cap = n + 4096;
  w.bad = 0;
  if (!w.p)return -2;
  size_t b = cats_ima4__box(&w, "ftyp");
  cats_ima4__put(&w, "qt  ", 4);
  cats_ima4__be(&w, 512, 4);
  cats_ima4__put(&w, "qt  ", 4);
  cats_ima4__end(&w, b);
  b = cats_ima4__box(&w, "mdat");
  size_t offset = w.n;
  if (cats_ima4__encode_all(pcm, frames, ch, quality, w.p + offset, packets, &sse)) {
    free(w.p);
    return -1;
  }
  w.n += n;
  cats_ima4__end(&w, b);
  size_t moov = cats_ima4__box(&w, "moov");
  b = cats_ima4__box(&w, "mvhd");
  cats_ima4__put(&w, NULL, 12);
  cats_ima4__be(&w, rate * scale, 4);
  cats_ima4__be(&w, frames * scale, 4);
  cats_ima4__be(&w, 65536, 4);
  cats_ima4__be(&w, 256, 2);
  cats_ima4__put(&w, NULL, 10);
  cats_ima4__matrix(&w);
  cats_ima4__put(&w, NULL, 24);
  cats_ima4__be(&w, 2, 4);
  cats_ima4__end(&w, b);
  size_t trak = cats_ima4__box(&w, "trak");
  b = cats_ima4__box(&w, "tkhd");
  cats_ima4__be(&w, 7, 4);
  cats_ima4__put(&w, NULL, 8);
  cats_ima4__be(&w, 1, 4);
  cats_ima4__put(&w, NULL, 4);
  cats_ima4__be(&w, frames * scale, 4);
  cats_ima4__put(&w, NULL, 12);
  cats_ima4__be(&w, 256, 2);
  cats_ima4__put(&w, NULL, 2);
  cats_ima4__matrix(&w);
  cats_ima4__put(&w, NULL, 8);
  cats_ima4__end(&w, b);
  size_t mdia = cats_ima4__box(&w, "mdia");
  b = cats_ima4__box(&w, "mdhd");
  cats_ima4__put(&w, NULL, 12);
  cats_ima4__be(&w, rate * scale, 4);
  cats_ima4__be(&w, frames * scale, 4);
  cats_ima4__be(&w, 0x7fff, 2);
  cats_ima4__be(&w, 0, 2);
  cats_ima4__end(&w, b);
  b = cats_ima4__box(&w, "hdlr");
  cats_ima4__put(&w, NULL, 4);
  cats_ima4__put(&w, "mhlrsoun", 8);
  cats_ima4__put(&w, NULL, 12);
  cats_ima4__be(&w, 10, 1);
  cats_ima4__put(&w, "cats IMA4 ", 10);
  cats_ima4__end(&w, b);
  size_t minf = cats_ima4__box(&w, "minf");
  b = cats_ima4__box(&w, "smhd");
  cats_ima4__put(&w, NULL, 8);
  cats_ima4__end(&w, b);
  b = cats_ima4__box(&w, "hdlr");
  cats_ima4__put(&w, NULL, 4);
  cats_ima4__put(&w, "dhlralis", 8);
  cats_ima4__put(&w, NULL, 12);
  cats_ima4__be(&w, 0, 1);
  cats_ima4__end(&w, b);
  size_t dinf = cats_ima4__box(&w, "dinf"), dref = cats_ima4__box(&w, "dref");
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, 1, 4);
  b = cats_ima4__box(&w, "alis");
  cats_ima4__be(&w, 1, 4);
  cats_ima4__end(&w, b);
  cats_ima4__end(&w, dref);
  cats_ima4__end(&w, dinf);
  size_t stbl = cats_ima4__box(&w, "stbl"), stsd = cats_ima4__box(&w, "stsd");
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, 1, 4);
  b = cats_ima4__box(&w, "ima4");
  cats_ima4__put(&w, NULL, 6);
  cats_ima4__be(&w, 1, 2);
  cats_ima4__be(&w, 1, 2);
  cats_ima4__put(&w, NULL, 6);
  cats_ima4__be(&w, ch, 2);
  cats_ima4__be(&w, 16, 2);
  cats_ima4__be(&w, 0xfffe, 2);
  cats_ima4__be(&w, 0, 2);
  cats_ima4__be(&w, (uint32_t)rate << 16, 4);
  cats_ima4__be(&w, 64, 4);
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, 2, 4);
  cats_ima4__end(&w, b);
  cats_ima4__end(&w, stsd);
  unsigned tail = (unsigned)(frames % 64);
  b = cats_ima4__box(&w, "stts");
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, tail && packets > 1 ? 2 : 1, 4);
  if (tail && packets > 1) {
    cats_ima4__be(&w, packets - 1, 4);
    cats_ima4__be(&w, 64, 4);
    cats_ima4__be(&w, 1, 4);
    cats_ima4__be(&w, tail, 4);
  } else {
    cats_ima4__be(&w, packets, 4);
    cats_ima4__be(&w, (tail ? tail : 64)*scale, 4);
  }
  cats_ima4__end(&w, b);
  b = cats_ima4__box(&w, "stsc");
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, 1, 4);
  cats_ima4__be(&w, 1, 4);
  cats_ima4__be(&w, packets, 4);
  cats_ima4__be(&w, 1, 4);
  cats_ima4__end(&w, b);
  b = cats_ima4__box(&w, "stsz");
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, 34 * ch, 4);
  cats_ima4__be(&w, packets, 4);
  cats_ima4__end(&w, b);
  b = cats_ima4__box(&w, "stco");
  cats_ima4__be(&w, 0, 4);
  cats_ima4__be(&w, 1, 4);
  cats_ima4__be(&w, offset, 4);
  cats_ima4__end(&w, b);
  cats_ima4__end(&w, stbl);
  cats_ima4__end(&w, minf);
  cats_ima4__end(&w, mdia);
  cats_ima4__end(&w, trak);
  cats_ima4__end(&w, moov);
  if (w.bad) {
    free(w.p);
    return -2;
  }
  *out = w.p;
  *bytes = w.n;
  if (info) {
    info->rate = rate;
    info->channels = ch;
    info->frames = frames;
    info->packets = packets;
    info->padded_frames = packets * 64 - frames;
    info->sse = sse;
  }
  return 0;
}
/* Bounded non-fragmented MOV parser. Select the first IMA4 sample table.
 * Does not apply edit lists; media samples/durations only. */
typedef struct cats_ima4__span {
  const uint8_t *p;
  size_t n;
} cats_ima4__span;
static inline int cats_ima4__atom(cats_ima4__span s, size_t *at, cats_ima4__span *child, const uint8_t **tag)
{
  if (*at > s.n || s.n - *at < 8)return -1;
  const uint8_t *p = s.p + *at;
  uint64_t n = cats_ima4__be32(p);
  size_t head = 8;
  *tag = p + 4;
  if (n == 1) {
    if (s.n - *at < 16)return -1;
    n = cats_ima4__be64(p + 8);
    head = 16;
  } else if (!n)n = s.n - *at;
  if (n < head || n > s.n - *at)return -1;
  child->p = p + head;
  child->n = (size_t)n - head;
  *at += (size_t)n;
  return 0;
}
static inline int cats_ima4__find(cats_ima4__span s, const char *name, cats_ima4__span *v)
{
  size_t pos = 0;
  while (pos < s.n) {
    cats_ima4__span b;
    const uint8_t *tag;
    if (cats_ima4__atom(s, &pos, &b, &tag))return -1;
    if (!memcmp(tag, name, 4)) {
      *v = b;
      return 0;
    }
  }
  return -1;
}
static inline int cats_ima4__table(cats_ima4__span f, cats_ima4__span *stbl, unsigned *ch, unsigned *rate, unsigned *scale)
{
  cats_ima4__span moov;
  if (cats_ima4__find(f, "moov", &moov))return -1;
  size_t pos = 0;
  while (pos < moov.n) {
    cats_ima4__span t, mdia, minf, tab, sd, mdhd;
    const uint8_t *tag;
    if (cats_ima4__atom(moov, &pos, &t, &tag))return -1;
    if (memcmp(tag, "trak", 4))continue;
    if (cats_ima4__find(t, "mdia", &mdia) || cats_ima4__find(mdia, "minf", &minf) || cats_ima4__find(minf, "stbl", &tab) || cats_ima4__find(tab, "stsd", &sd) || sd.n < 8)continue;
    if (cats_ima4__be32(sd.p + 4) != 1)continue;
    size_t at = 8;
    cats_ima4__span d;
    if (cats_ima4__atom(sd, &at, &d, &tag) || memcmp(tag, "ima4", 4) || d.n < 44 || cats_ima4__be16(d.p + 6) != 1 || cats_ima4__be16(d.p + 8) != 1)continue;
    unsigned c = cats_ima4__be16(d.p + 16), r = cats_ima4__be32(d.p + 24);
    if (c < 1 || c > 2 || !(r >> 16) || (r & 65535) || cats_ima4__be32(d.p + 28) != 64)return -1;
    if (cats_ima4__find(mdia, "mdhd", &mdhd) || mdhd.n < 24 || mdhd.p[0] > 1)return -1;
    size_t off = mdhd.p[0] ? 20 : 12;
    if (mdhd.n < off + 4)return -1;
    unsigned ticks = cats_ima4__be32(mdhd.p + off);
    r >>= 16;
    if (!ticks || ticks % r || ticks / r > 16)return -1;
    *scale = ticks / r;
    *ch = c;
    *rate = r;
    *stbl = tab;
    return 0;
  }
  return -1;
}
static inline int cats_ima4_decode_mov(const uint8_t *file, size_t bytes, size_t max_samples, int16_t **out, size_t *samples, cats_ima4_info *info)
{
  if (!file || !out || !samples || bytes < 8)return -1;
  cats_ima4__span f = {file, bytes}, tab, sz, sc, co, ts;
  unsigned ch = 0, rate = 0, wide = 0, scale = 0;
  if (cats_ima4__table(f, &tab, &ch, &rate, &scale) || cats_ima4__find(tab, "stsz", &sz) || cats_ima4__find(tab, "stsc", &sc) || cats_ima4__find(tab, "stts", &ts))return -1;
  if (cats_ima4__find(tab, "stco", &co)) {
    if (cats_ima4__find(tab, "co64", &co))return -1;
    wide = 1;
  }
  if (sz.n < 12 || sc.n < 8 || co.n < 8 || ts.n < 8 || cats_ima4__be32(sz.p) || cats_ima4__be32(sc.p) || cats_ima4__be32(co.p) || cats_ima4__be32(ts.p))return -1;
  unsigned bpp = 34 * ch, fixed = cats_ima4__be32(sz.p + 4), packets = cats_ima4__be32(sz.p + 8), runs = cats_ima4__be32(sc.p + 4), chunks = cats_ima4__be32(co.p + 4), times = cats_ima4__be32(ts.p + 4), unit = wide ? 8 : 4;
  if (!packets || !runs || !chunks || !times || runs > (sc.n - 8) / 12 || chunks > (co.n - 8) / unit || times > (ts.n - 8) / 8 || (!fixed && packets > (sz.n - 12) / 4) || (fixed && fixed != bpp) || packets > bytes / bpp)return -1;
  uint64_t nframes = 0, nt = 0;
  for (unsigned j = 0; j < times; j++) {
    const uint8_t *p = ts.p + 8 + (size_t)8 * j;
    unsigned count = cats_ima4__be32(p), delta = cats_ima4__be32(p + 4);
    if (!count || !delta || delta % scale || delta / scale > 64 || count > packets - nt)return -1;
    delta /= scale;
    nt += count;
    nframes += (uint64_t)count * delta;
    if (delta != 64 && (j != times - 1 || count != 1))return -1;
  }
  if (nt != packets || !nframes || nframes > SIZE_MAX / ch / 2 || nframes * ch > max_samples)return -2;
  for (unsigned j = 0; j < runs; j++) {
    const uint8_t *p = sc.p + 8 + (size_t)12 * j;
    unsigned c = cats_ima4__be32(p);
    if (!c || c > chunks || (!j && c != 1) || (j && c <= cats_ima4__be32(p - 12)) || !cats_ima4__be32(p + 4) || cats_ima4__be32(p + 8) != 1)return -1;
  }
  size_t frames = (size_t)nframes;
  int16_t *pcm = (int16_t*)malloc(frames * ch * 2);
  if (!pcm)return -2;
  cats_ima4_state state[2];
  cats_ima4_init(state);
  cats_ima4_init(state + 1);
  unsigned run = 0, k = 0;
  for (unsigned j = 0; j < chunks; j++) {
    while (run + 1 < runs && cats_ima4__be32(sc.p + 8 + (size_t)12 * (run + 1)) == j + 1)run++;
    unsigned count = cats_ima4__be32(sc.p + 12 + (size_t)12 * run);
    uint64_t off = wide ? cats_ima4__be64(co.p + 8 + (size_t)j * unit) : cats_ima4__be32(co.p + 8 + (size_t)j * unit);
    if (count > packets - k || off > bytes || (uint64_t)count * bpp > bytes - off) {
      free(pcm);
      return -1;
    }
    for (unsigned z = 0; z < count; z++, k++, off += bpp) {
      int16_t tmp[128];
      if ((!fixed && cats_ima4__be32(sz.p + 12 + (size_t)k * 4) != bpp) || cats_ima4_decode_packet(file + (size_t)off, bpp, ch, state, tmp, 128)) {
        free(pcm);
        return -1;
      }
      size_t start = (size_t)k * 64, n = frames - start;
      if (n > 64)n = 64;
      memcpy(pcm + start * ch, tmp, n * ch * 2);
    }
  }
  if (k != packets) {
    free(pcm);
    return -1;
  }
  *out = pcm;
  *samples = frames * ch;
  if (info) {
    info->rate = rate;
    info->channels = ch;
    info->frames = frames;
    info->packets = packets;
    info->padded_frames = (size_t)packets * 64 - frames;
    info->sse = 0;
  }
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_ADPCM_V1413_H */

/* SPDX-License-Identifier: MPL-2.0
 * v1415: ITU-T G.722 wideband SB-ADPCM. Standalone integer implementation,
 * written from ITU-T G.722 (11/88) and its block diagrams (QMF, QUANTL/H,
 * INVQAL/H, LOGSCL/H, SCALEL/H, PARREC, UPPOL1/2, UPZERO, FILTEZ, FILTEP).
 * The QMF taps, quantizer and logarithmic scale tables are the normative
 * values of the recommendation.
 * 16 kHz mono, 8/7/6 useful bits per two PCM samples, MSB-aligned octets.
 * The 1/2 auxiliary bits in the lower-rate modes are zero on encode, ignored
 * on decode. No packed 7/6-bit or RTP header is implied.
 */
#ifndef CATS_ADPCM_G722_V1415_H
#define CATS_ADPCM_G722_V1415_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  int pred, zero, sign[2], last, pole[2], diff[6], coef[6], log, scale;
} cats_g722_band;
typedef struct {
  cats_g722_band band[2];
  int16_t history[24];
  unsigned bits;
} cats_g722_state;
static const int16_t cats_g722_qmf[12] = {3, -11, 12, 32, -210, 951, 3876, -805, 362, -156, 53, -11};
static const int16_t cats_g722_exp[32] = {2048, 2093, 2139, 2186, 2233, 2282, 2332, 2383, 2435, 2489, 2543, 2599, 2656, 2714, 2774, 2834, 2896, 2960, 3025, 3091, 3158, 3228, 3298, 3371, 3444, 3520, 3597, 3676, 3756, 3838, 3922, 4008};
static const int16_t cats_g722_loadapt[16] = {-60, 3042, 1198, 538, 334, 172, 58, -30, 3042, 1198, 538, 334, 172, 58, -30, -60};
static const int16_t cats_g722_hi[4] = {-926, -202, 926, 202};
static const int16_t cats_g722_lo4[16] = {0, -2557, -1612, -1121, -786, -530, -323, -150, 2557, 1612, 1121, 786, 530, 323, 150, 0};
static const int16_t cats_g722_lo5[32] = {-35, -35, -2919, -2195, -1765, -1458, -1219, -1023, -858, -714, -587, -473, -370, -276, -190, -110, 2919, 2195, 1765, 1458, 1219, 1023, 858, 714, 587, 473, 370, 276, 190, 110, 35, -35};
static const int16_t cats_g722_lo6[64] = {-17, -17, -17, -17, -3101, -2738, -2376, -2088, -1873, -1689, -1535, -1399, -1279, -1170, -1072, -982, -899, -822, -750, -682, -618, -558, -501, -447, -396, -347, -300, -254, -211, -170, -130, -91, 3101, 2738, 2376, 2088, 1873, 1689, 1535, 1399, 1279, 1170, 1072, 982, 899, 822, 750, 682, 618, 558, 501, 447, 396, 347, 300, 254, 211, 170, 130, 91, 54, 17, -54, -17};
static const int16_t cats_g722_threshold[29] = {35, 72, 110, 150, 190, 233, 276, 323, 370, 422, 473, 530, 587, 650, 714, 786, 858, 940, 1023, 1121, 1219, 1339, 1458, 1612, 1765, 1980, 2195, 2557, 2919};
/* Floor right shift, including negative operands, independent of compiler's
 * signed right-shift choice. The intermediate products fit int64_t. */
static inline int cats_g722__shr(int64_t x, unsigned n)
{
  int64_t d = (int64_t)1 << n;
  return (int)(x >= 0 ? x / d : -((-x + d - 1) / d));
}
static inline int cats_g722__clip(int x, int lo, int hi)
{
  return x < lo ? lo : x > hi ? hi : x;
}
static inline int cats_g722__s16(int x)
{
  return cats_g722__clip(x, -32768, 32767);
}
static inline int cats_g722__s15(int x)
{
  return cats_g722__clip(x, -16384, 16383);
}
static inline int cats_g722_init(cats_g722_state *s, unsigned bits)
{
  if (!s || bits < 6 || bits > 8)return -1;
  memset(s, 0, sizeof(*s));
  s->bits = bits;
  s->band[0].scale = 8;
  s->band[1].scale = 2;
  return 0;
}
/* Transmit/receive QMF: 24-tap filter split into even and odd phases. */
static inline void cats_g722__qmf(cats_g722_state *s, int a, int b, int *even, int *odd)
{
  int64_t acc_even = 0, acc_odd = 0;
  memmove(s->history, s->history + 2, 22 * sizeof(int16_t));
  s->history[22] = (int16_t)a;
  s->history[23] = (int16_t)b;
  for (unsigned k = 0; k < 12; k++) {
    acc_odd += (int)s->history[2 * k] * cats_g722_qmf[k];
    acc_even += (int)s->history[2 * k + 1] * cats_g722_qmf[11 - k];
  }
  *even = (int)acc_even;
  *odd = (int)acc_odd;
}
/* BLOCK 4: adaptive predictor for one sub-band, given quantized difference d.
 * Order: PARREC (reconstructed partial signal), UPPOL2, UPPOL1, UPZERO,
 * FILTEZ (zero predictor), FILTEP (pole predictor), PREDIC. */
static inline void cats_g722__predict(cats_g722_band *b, int d)
{
  int p = b->zero + d;             /* partially reconstructed signal */
  int neg = p < 0;
  int s0 = neg != b->sign[0] ? 1 : -1; /* sign relations of PLT, PLT1, PLT2 */
  int s1 = neg == b->sign[1] ? 1 : -1;
  b->sign[1] = b->sign[0];
  b->sign[0] = neg;
  /* UPPOL2 */
  int wd1 = cats_g722__clip(b->pole[0], -8191, 8191);
  int a2 = cats_g722__shr((int64_t)s0 * wd1, 5) +128 * s1 + cats_g722__shr((int64_t)b->pole[1] * 127, 7);
  a2 = cats_g722__clip(a2, -12288, 12288);
  /* UPPOL1 with the stability limit 15360 - A2 */
  int lim = 15360 - a2;
  b->pole[1] = a2;
  b->pole[0] = cats_g722__clip(-192 * s0 + cats_g722__shr((int64_t)b->pole[0] * 255, 8), -lim, lim);
  /* UPZERO and FILTEZ: six-tap zero predictor, newest difference d*2 */
  int zsum = 0;
  for (int k = 5; k >= 0; k--) {
    int old = b->diff[k], cur = k ? b->diff[k - 1] : d * 2;
    int step = d ? ((old < 0) != (d < 0) ? -128 : 128) : 0;
    b->coef[k] = cats_g722__shr((int64_t)b->coef[k] * 255, 8) + step;
    b->diff[k] = cur;
    zsum += cats_g722__shr((int64_t)cur * b->coef[k], 15);
  }
  /* FILTEP and PREDIC */
  int rec = cats_g722__s16((b->pred + d) * 2);
  b->zero = zsum;
  b->pred = cats_g722__s16(zsum + cats_g722__shr((int64_t)b->pole[0] * rec, 15) + cats_g722__shr((int64_t)b->pole[1] * b->last, 15));
  b->last = rec;
}
static inline int cats_g722__linear(int log)
{
  int v = cats_g722_exp[(unsigned)cats_g722__shr(log, 6) & 31], sh = cats_g722__shr(log, 11);
  return sh < 0 ? v >> -sh : v << sh;
}
static inline int cats_g722__delta(const cats_g722_band *b, int value)
{
  return cats_g722__shr((int64_t)b->scale * value, 10);
}
static inline void cats_g722__update(cats_g722_band *b, unsigned code, unsigned high)
{
  int d = cats_g722__delta(b, high ? cats_g722_hi[code] : cats_g722_lo4[code]);
  cats_g722__predict(b, d);
  b->log = cats_g722__clip(cats_g722__shr((int64_t)b->log * 127, 7) + (high ? (code & 1 ? -214 : 798) : cats_g722_loadapt[code]), 0, high ? 22528 : 18432);
  b->scale = cats_g722__linear(b->log - (high ? 20480 : 16384));
}
static inline unsigned cats_g722__greedy(const cats_g722_band *b, int x, unsigned high)
{
  int diff = cats_g722__s16(x - b->pred), mag = diff < 0 ? -diff - 1 : diff;
  if (high)return (unsigned)((mag < cats_g722__shr((int64_t)141 * b->scale, 8)) + (diff >= 0 ? 2 : 0));
  unsigned i = 0;
  while (i < 29 && ((mag + 1) * 1024) > cats_g722_threshold[i]*b->scale)i++;
  return (unsigned)((diff < 0 ? (i < 2 ? 63 : 33) : 61) - (int)i);
}
static inline const int16_t *cats_g722__lowtab(unsigned bits)
{
  return bits == 8 ? cats_g722_lo6 : bits == 7 ? cats_g722_lo5 : cats_g722_lo4;
}
static inline int cats_g722__reconstruct(const cats_g722_band *b, unsigned code, unsigned bits, unsigned high)
{
  return cats_g722__s15(b->pred + cats_g722__delta(b, high ? cats_g722_hi[code] : cats_g722__lowtab(bits)[code]));
}
static inline void cats_g722__analyse(cats_g722_state *s, const int16_t *p, int *lo, int *hi)
{
  int a, b;
  cats_g722__qmf(s, p[0], p[1], &a, &b);
  *lo = cats_g722__shr((int64_t)a + b, 14);
  *hi = cats_g722__shr((int64_t)a - b, 14);
}
/* Encode exactly an even number of samples. State is unchanged on rejection.
 * Buffers must not overlap each other or state. quality 0 = ITU-style scalar
 * thresholds; quality 1 = independently searched low/high subband trellises.
 */
typedef struct {
  cats_g722_band band;
  uint64_t cost;
  uint8_t path[32];
} cats_g722__node;
static inline void cats_g722__beam(cats_g722_band *band, const int *x, unsigned n, unsigned bits, unsigned high, uint8_t *out)
{
  cats_g722__node a[8], b[8];
  unsigned na = 1, shift = bits - 6, groups = high ? 4 : 16, choices = high ? 1 : 1u << shift;
  cats_g722_band greedy = *band;
  uint64_t gcost = 0;
  uint8_t gpath[32];
  for (unsigned i = 0; i < n; i++) {
    unsigned c = cats_g722__greedy(&greedy, x[i], high);
    if (!high)c >>= 8 - bits;
    int64_t err = (int64_t)x[i] - cats_g722__reconstruct(&greedy, c, bits, high);
    gcost += (uint64_t)(err * err);
    gpath[i] = (uint8_t)c;
    cats_g722__update(&greedy, high ? c : c >> shift, high);
  }
  a[0].band = *band;
  a[0].cost = 0;
  memset(a[0].path, 0, sizeof(a[0].path));
  for (unsigned i = 0; i < n; i++) {
    unsigned nb = 0;
    for (unsigned j = 0; j < na; j++)for (unsigned group = 0; group < groups; group++) {
        unsigned code = group * choices;
        uint64_t local = UINT64_MAX;
        /* Lower refinement bits share the same predictor transition. Retain only
         * the least-error refinement for each adaptive-state branch. */
        for (unsigned k = 0; k < choices; k++) {
          unsigned c = group * choices + k;
          int64_t err = (int64_t)x[i] - cats_g722__reconstruct(&a[j].band, c, bits, high);
          uint64_t e = (uint64_t)(err * err);
          if (e < local) {
            local = e;
            code = c;
          }
        }
        uint64_t score = a[j].cost + local;
        if (nb == 8 && score >= b[7].cost)continue;
        unsigned pos = nb < 8 ? nb++ : 7;
        while (pos && score < b[pos - 1].cost) {
          b[pos] = b[pos - 1];
          pos--;
        }
        b[pos] = a[j];
        b[pos].cost = score;
        b[pos].path[i] = (uint8_t)code;
        cats_g722__update(&b[pos].band, group, high);
      }
    memcpy(a, b, nb * sizeof(a[0]));
    na = nb;
  }
  if (a[0].cost < gcost) {
    *band = a[0].band;
    memcpy(out, a[0].path, n);
  } else {
    *band = greedy;
    memcpy(out, gpath, n);
  }
}
static inline int cats_g722_encode(cats_g722_state *s, const int16_t *pcm, size_t samples, unsigned quality, uint8_t *out, size_t cap, size_t *written)
{
  if (!s || !pcm || !out || !written || s->bits < 6 || s->bits > 8 || quality > 1 || samples % 2 || samples / 2 > cap)return -1;
  unsigned bits = s->bits, skip = 8 - bits;
  if (!quality) {
    for (size_t i = 0; i < samples / 2; i++) {
      int lo, hi;
      cats_g722__analyse(s, pcm + 2 * i, &lo, &hi);
      unsigned l = cats_g722__greedy(s->band, lo, 0), h = cats_g722__greedy(s->band + 1, hi, 1);
      cats_g722__update(s->band, l >> 2, 0);
      cats_g722__update(s->band + 1, h, 1);
      out[i] = (uint8_t)((h << 6)|((l>>skip) << skip));
    }
  } else for (size_t i = 0; i < samples / 2;) {
      unsigned n = (samples / 2 - i) > 32 ? 32 : (unsigned)(samples / 2 - i);
      int lo[32], hi[32];
      uint8_t l[32], h[32];
      for (unsigned j = 0; j < n; j++)cats_g722__analyse(s, pcm + 2 * (i + j), lo + j, hi + j);
      cats_g722__beam(s->band, lo, n, bits, 0, l);
      cats_g722__beam(s->band + 1, hi, n, bits, 1, h);
      for (unsigned j = 0; j < n; j++)out[i + j] = (uint8_t)((h[j] << 6) | (l[j] << skip));
      i += n;
    }
  *written = samples / 2;
  return 0;
}
static inline int cats_g722_decode(cats_g722_state *s, const uint8_t *in, size_t bytes, int16_t *pcm, size_t cap, size_t *written)
{
  if (!s || !in || !pcm || !written || s->bits < 6 || s->bits > 8 || bytes > cap / 2)return -1;
  unsigned bits = s->bits, skip = 8 - bits;
  for (size_t i = 0; i < bytes; i++) {
    unsigned h = in[i] >> 6, l = (in[i] & 63) >> skip;
    int lo = cats_g722__reconstruct(s->band, l, bits, 0), hi = cats_g722__reconstruct(s->band + 1, h, bits, 1), a, b;
    cats_g722__update(s->band, l >> (bits - 6), 0);
    cats_g722__update(s->band + 1, h, 1);
    cats_g722__qmf(s, lo + hi, lo - hi, &a, &b);
    pcm[2 * i] = (int16_t)cats_g722__s16(cats_g722__shr(a, 11));
    pcm[2 * i + 1] = (int16_t)cats_g722__s16(cats_g722__shr(b, 11));
  }
  *written = bytes * 2;
  return 0;
}
/* Canonical WAVE_FORMAT_G722 (0x028f) for 64 kbit/s octets only. The fact
 * count preserves a final odd sample in native decoding. */
static inline uint32_t cats_g722__le32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline int cats_g722_encode_wav(const int16_t *pcm, size_t samples, unsigned quality, uint8_t **out, size_t *bytes)
{
  if (!pcm || !samples || !out || !bytes || quality > 1 || samples > UINT32_MAX)return -1;
  size_t n = samples / 2 + (samples & 1), total;
  if (n > UINT32_MAX - 60u || n > SIZE_MAX - 60u)return -1;
  total = 58 + n + (n & 1);
  uint8_t *p = (uint8_t*)calloc(total, 1);
  if (!p)return -2;
  memcpy(p, "RIFF", 4);
  cats_ms_adpcm__put32(p + 4, (uint32_t)(total - 8));
  memcpy(p + 8, "WAVEfmt ", 8);
  cats_ms_adpcm__put32(p + 16, 18);
  cats_ms_adpcm__put16(p + 20, 0x028f);
  cats_ms_adpcm__put16(p + 22, 1);
  cats_ms_adpcm__put32(p + 24, 16000);
  cats_ms_adpcm__put32(p + 28, 8000);
  cats_ms_adpcm__put16(p + 32, 1);
  cats_ms_adpcm__put16(p + 34, 4);
  memcpy(p + 38, "fact", 4);
  cats_ms_adpcm__put32(p + 42, 4);
  cats_ms_adpcm__put32(p + 46, (uint32_t)samples);
  memcpy(p + 50, "data", 4);
  cats_ms_adpcm__put32(p + 54, (uint32_t)n);
  cats_g722_state s;
  size_t written = 0;
  cats_g722_init(&s, 8);
  size_t whole = (samples / 64) * 64;
  if (cats_g722_encode(&s, pcm, whole, quality, p + 58, n, &written)) {
    free(p);
    return -1;
  }
  if (whole < samples) {
    int16_t tail[64];
    size_t k, left = samples - whole;
    memcpy(tail, pcm + whole, left * 2);
    if (left & 1) {
      tail[left] = tail[left - 1];
      left++;
    }
    if (cats_g722_encode(&s, tail, left, quality, p + 58 + written, n - written, &k)) {
      free(p);
      return -1;
    }
  }
  *out = p;
  *bytes = total;
  return 0;
}
static inline int cats_g722_decode_wav(const uint8_t *p, size_t bytes, size_t max_samples, int16_t **out, size_t *samples)
{
  if (!p || !out || !samples || bytes < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4))return -1;
  size_t end = (size_t)cats_g722__le32(p + 4);
  if (end > bytes - 8 || end < 4)return -1;
  end += 8;
  size_t pos = 12, n = 0;
  const uint8_t *data = NULL;
  uint32_t fact = 0;
  unsigned fmt = 0, have_fact = 0;
  while (pos < end) {
    if (end - pos < 8)return -1;
    uint32_t sz = cats_g722__le32(p + pos + 4);
    const uint8_t *q = p + pos + 8;
    if (sz > end - pos - 8 || ((sz & 1) && sz == end - pos - 8))return -1;
    if (!memcmp(p + pos, "fmt ", 4)) {
      if (fmt || sz < 16 || cats_ms_adpcm__get16(q) != 0x028f || cats_ms_adpcm__get16(q + 2) != 1 || cats_g722__le32(q + 4) != 16000 || cats_ms_adpcm__get16(q + 12) != 1 || cats_ms_adpcm__get16(q + 14) != 4)return -1;
      fmt = 1;
    } else if (!memcmp(p + pos, "fact", 4)) {
      if (have_fact || sz < 4)return -1;
      fact = cats_g722__le32(q);
      have_fact = 1;
    } else if (!memcmp(p + pos, "data", 4)) {
      if (data)return -1;
      data = q;
      n = sz;
    }
    pos += 8 + (size_t)sz + (sz & 1);
  }
  if (!fmt || !data || !n || n > SIZE_MAX / 4)return -1;
  size_t full = n * 2, valid = full;
  if (have_fact && fact) {
    if (fact > full || full - fact > 1)return -1;
    valid = fact;
  }
  if (valid > max_samples)return -2;
  int16_t *pcm = (int16_t*)malloc(full * sizeof(int16_t));
  if (!pcm)return -2;
  cats_g722_state s;
  size_t w;
  cats_g722_init(&s, 8);
  if (cats_g722_decode(&s, data, n, pcm, full, &w)) {
    free(pcm);
    return -1;
  }
  *out = pcm;
  *samples = valid;
  return 0;
}

#ifdef __cplusplus
}
#endif
#endif /* CATS_ADPCM_G722_V1415_H */

/* SPDX-License-Identifier: MPL-2.0
 * v1711: standalone IMA4 packet-array API shared by AIFF-C and other containers.
 * The existing v1413 adaptive seed/trellis engine performs all coding.
 */
#ifndef CATS_IMA4_PACKET_ARRAY_V1711_H
#define CATS_IMA4_PACKET_ARRAY_V1711_H
static inline int cats_ima4_encode_packets_v1711(const int16_t *pcm, size_t frames,
    unsigned ch, unsigned rate, unsigned quality, uint8_t **out, size_t *bytes, cats_ima4_info *info)
{
  size_t packets, n;
  uint64_t sse;
  uint8_t *p;
  if (!pcm || !out || !bytes || cats_ima4__layout(frames, ch, rate, quality, &packets, &n))return -1;
  p = (uint8_t*)malloc(n);
  if (!p)return -2;
  if (cats_ima4__encode_all(pcm, frames, ch, quality, p, packets, &sse)) {
    free(p);
    return -1;
  }
  *out = p;
  *bytes = n;
  if (info) {
    info->rate = rate;
    info->channels = ch;
    info->frames = frames;
    info->packets = packets;
    info->padded_frames = packets * 64 - frames;
    info->sse = sse;
  }
  return 0;
}
static inline int cats_ima4_decode_packets_v1711(const uint8_t *data, size_t bytes,
    unsigned ch, size_t max_samples, int16_t **out, size_t *samples)
{
  size_t packets, ns;
  int16_t *p;
  cats_ima4_state state[2];
  if (!data || !out || !samples || !bytes || ch < 1 || ch > 2 || bytes % (34u * ch))return -1;
  packets = bytes / (34u * ch);
  if (packets > SIZE_MAX / (128u * ch) || packets > max_samples / (64u * ch))return -2;
  ns = packets * 64u * ch;
  p = (int16_t*)malloc(ns * sizeof(int16_t));
  if (!p)return -2;
  cats_ima4_init(state);
  cats_ima4_init(state + 1);
  for (size_t i = 0; i < packets; i++)if (cats_ima4_decode_packet(data + i * 34u * ch, 34u * ch, ch, state, p + i * 64u * ch, 64u * ch)) {
      free(p);
      return -1;
    }
  *out = p;
  *samples = ns;
  return 0;
}
#endif /* CATS_IMA4_PACKET_ARRAY_V1711_H */

/* SPDX-License-Identifier: MPL-2.0
 * v1716: Yamaha WAV ADPCM and SWF/FLV ADPCM (2..5 bits).
 * Native integer arithmetic; no codec libraries or external process calls.
 */
#ifndef CATS_ADPCM_YAMAHA_SWF_V1716_H
#define CATS_ADPCM_YAMAHA_SWF_V1716_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Yamaha WAVE (low nibble first), not the high-nibble-first chip ROM variant. */
typedef struct {
  int pred[2], step[2];
  unsigned channels;
} cats_yamaha_state_v1716;
static inline int cats_yamaha_init_v1716(cats_yamaha_state_v1716 *s, unsigned ch)
{
  if (!s || ch < 1 || ch > 2)return -1;
  memset(s, 0, sizeof(*s));
  s->channels = ch;
  s->step[0] = s->step[1] = 127;
  return 0;
}
static inline int cats_yamaha__valid1716(const cats_yamaha_state_v1716 *s)
{
  if (!s || s->channels < 1 || s->channels > 2)return 0;
  for (unsigned c = 0; c < s->channels; c++)if (s->pred[c] < -32768||s->pred[c]>32767||s->step[c]<127 || s->step[c] > 24576)return 0;
  return 1;
}
static inline int cats_yamaha__step1716(int *pred, int *step, unsigned q)
{
  static const unsigned scale[8] = {230, 230, 230, 230, 307, 409, 512, 614};
  unsigned m = q & 7u;
  int d = *step * (int)(2 * m + 1) / 8;
  *pred = cats_native_ima_clamp16(*pred + ((q & 8u) ? -d : d));
  int z = *step * (int)scale[m] / 256;
  *step = z < 127 ? 127 : z > 24576 ? 24576 : z;
  return *pred;
}
static inline unsigned cats_yamaha__choose1716(int *pred, int *step, int x)
{
  unsigned best = 0;
  uint64_t error = UINT64_MAX;
  int bp = *pred, bs = *step;
  for (unsigned q = 0; q < 16; q++) {
    int p = *pred, s = *step;
    int d = x - cats_yamaha__step1716(&p, &s, q);
    uint64_t e = (uint64_t)((int64_t)d * d);
    if (e < error) {
      error = e;
      best = q;
      bp = p;
      bs = s;
    }
  }
  *pred = bp;
  *step = bs;
  return best;
}
/* Stateful byte-aligned coding. Mono accepts even frame counts; stereo any.
 * All buffer/capacity errors leave state and output untouched. */
static inline int cats_yamaha_encode_v1716(cats_yamaha_state_v1716 *s, const int16_t *pcm, size_t frames, uint8_t *out, size_t cap, size_t *written)
{
  if (!cats_yamaha__valid1716(s) || !pcm || !out || !written || !frames || frames > SIZE_MAX / (2u * s->channels) || (s->channels == 1 && (frames & 1u)))return -1;
  size_t samples = frames * s->channels, n = samples / 2;
  if (cap < n)return -2;
  for (size_t i = 0; i < samples; i += 2) {
    unsigned c = (unsigned)(i % s->channels), d = (unsigned)((i + 1) % s->channels);
    unsigned lo = cats_yamaha__choose1716(s->pred + c, s->step + c, pcm[i]), hi = cats_yamaha__choose1716(s->pred + d, s->step + d, pcm[i + 1]);
    out[i / 2] = (uint8_t)(lo | (hi << 4));
  }
  *written = n;
  return 0;
}
static inline int cats_yamaha_decode_v1716(cats_yamaha_state_v1716 *s, const uint8_t *in, size_t n, int16_t *pcm, size_t cap, size_t *frames)
{
  if (!cats_yamaha__valid1716(s) || !in || !n || !pcm || !frames || n > SIZE_MAX / 4)return -1;
  if (cap < 2 * n)return -2;
  for (size_t i = 0; i < n; i++) {
    unsigned d = s->channels - 1;
    pcm[2 * i] = (int16_t)cats_yamaha__step1716(s->pred, s->step, in[i] & 15u);
    pcm[2 * i + 1] = (int16_t)cats_yamaha__step1716(s->pred + d, s->step + d, in[i] >> 4);
  }
  *frames = n * 2 / s->channels;
  return 0;
}
static inline int cats_yamaha__rate1716(unsigned rate)
{
  return rate == 5125 || rate == 7350 || rate == 9600 || rate == 11025 || rate == 22050 || rate == 44100;
}
/* Strict historical Yamaha WAVE rate set; parser accepts common wider rates. */
static inline int cats_yamaha_wav_header_v1716(unsigned rate, unsigned ch, uint32_t frames, uint8_t h[58], size_t *payload)
{
  if (!h || !payload || !cats_yamaha__rate1716(rate) || ch < 1 || ch > 2 || !frames)return -1;
  uint64_t n = ((uint64_t)frames * ch + 1) / 2, sz = 58 + n + (n & 1u);
  if (sz - 8 > UINT32_MAX || sz > SIZE_MAX)return -1;
  memset(h, 0, 58);
  memcpy(h, "RIFF", 4);
  cats_native_ima_write32(h + 4, (uint32_t)(sz - 8));
  memcpy(h + 8, "WAVEfmt ", 8);
  cats_native_ima_write32(h + 16, 18);
  cats_native_ima_write16(h + 20, 0x20);
  cats_native_ima_write16(h + 22, ch);
  cats_native_ima_write32(h + 24, rate);
  cats_native_ima_write32(h + 28, rate * ch / 2);
  cats_native_ima_write16(h + 32, 1);
  cats_native_ima_write16(h + 34, 4);
  memcpy(h + 38, "fact", 4);
  cats_native_ima_write32(h + 42, 4);
  cats_native_ima_write32(h + 46, frames);
  memcpy(h + 50, "data", 4);
  cats_native_ima_write32(h + 54, (uint32_t)n);
  *payload = (size_t)n;
  return 0;
}
typedef struct {
  const uint8_t *data;
  size_t bytes, frames;
  unsigned rate, channels;
} cats_yamaha_wav_view_v1716;
static inline int cats_yamaha_parse_wav_v1716(const uint8_t *p, size_t n, cats_yamaha_wav_view_v1716 *view)
{
  if (!p || !view || n < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4))return -1;
  uint64_t end64 = (uint64_t)cats_native_ima_le32(p + 4) +8;
  if (end64 < 12 || end64 > n)return -1;
  size_t end = (size_t)end64, pos = 12;
  unsigned flags = 0;
  uint32_t fact = 0;
  cats_yamaha_wav_view_v1716 v;
  memset(&v, 0, sizeof(v));
  while (pos < end) {
    if (end - pos < 8)return -1;
    size_t z = cats_native_ima_le32(p + pos + 4);
    const uint8_t *q = p + pos + 8;
    if (z > end - pos - 8 || (z & 1u) > end - pos - 8 - z)return -1;
    if (!memcmp(p + pos, "fmt ", 4)) {
      if ((flags & 1) || z < 16 || cats_native_ima_le16(q) != 0x20 || cats_native_ima_le16(q + 14) != 4)return -1;
      v.channels = cats_native_ima_le16(q + 2);
      v.rate = cats_native_ima_le32(q + 4);
      if (v.channels < 1 || v.channels > 2 || !v.rate || v.rate > 384000 || !cats_native_ima_le16(q + 12))return -1;
      flags |= 1;
    } else if (!memcmp(p + pos, "data", 4)) {
      if (flags & 2)return -1;
      v.data = q;
      v.bytes = z;
      flags |= 2;
    } else if (!memcmp(p + pos, "fact", 4)) {
      if ((flags & 4) || z < 4)return -1;
      fact = cats_native_ima_le32(q);
      flags |= 4;
    }
    pos += 8 + z + (z & 1u);
  }
  if ((flags & 3) != 3 || !v.bytes || v.bytes > SIZE_MAX / 4)return -1;
  v.frames = v.bytes * 2 / v.channels;
  /* Some external WAVE writers report decoded samples including block padding;
   * allow a valid shorter fact count, never read beyond the payload. */
  if (flags & 4) {
    if (!fact || fact > v.frames)return -1;
    v.frames = fact;
  }
  *view = v;
  return 0;
}
/* SWF ADPCM packet: 2-bit width selector; per-channel signed16 seed and
 * 6-bit step index; MSB-first interleaved codes. At most 4096 frames. */
static inline size_t cats_swf_adpcm_packet_bytes_v1716(unsigned frames, unsigned ch, unsigned bits)
{
  if (!frames || frames > 4096 || ch < 1 || ch > 2 || bits < 2 || bits > 5)return 0;
  return (2u+22u * ch + (frames - 1u) * ch * bits + 7u) / 8u;
}
static inline unsigned cats_swf_adpcm_packet_frames_v1716(size_t bytes, unsigned ch, unsigned bits)
{
  if (ch < 1 || ch > 2 || bits < 2||bits>5 || bytes > cats_swf_adpcm_packet_bytes_v1716(4096, ch, bits) || bytes * 8 < 2u+22u * ch)return 0;
  unsigned n = 1 + (unsigned)(bytes * 8 - 2u-22u * ch) / (ch * bits);
  return n > 4096 ? 4096 : n;
}
static inline void cats_swf__put1716(uint8_t *p, size_t *at, unsigned v, unsigned bits)
{
  for (unsigned i = bits; i; i--) {
    size_t k = (*at)++;
    p[k / 8] |= (uint8_t)(((v >> (i - 1)) & 1u) << (7 - k % 8));
  }
}
static inline unsigned cats_swf__get1716(const uint8_t *p, size_t *at, unsigned bits)
{
  unsigned v = 0;
  while (bits--) {
    size_t k = (*at)++;
    v = (v << 1)|((p[k/8]>>(7 - k % 8)) & 1u);
  }
  return v;
}
static inline int cats_swf__step1716(cats_native_ima_state *s, unsigned q, unsigned bits)
{
  static const int adj[4][16] = {{-1, 2}, {-1, -1, 2, 4}, {-1, -1, -1, -1, 2, 4, 6, 8}, {-1, -1, -1, -1, -1, -1, -1, -1, 1, 2, 4, 6, 8, 10, 13, 16}};
  unsigned sign = 1u << (bits - 1), m = q & (sign - 1);
  int step = cats_native_ima_steps[s->index], d = 0;
  /* SWF uses a sum of separately truncated terms, unlike WAV IMA. */
  for (unsigned mask = sign >> 1; mask; mask >>= 1) {
    if (m & mask)d += step;
    step >>= 1;
  }
  d += step;
  s->pred = cats_native_ima_clamp16(s->pred + ((q & sign) ? -d : d));
  int i = s->index + adj[bits - 2][m];
  s->index = i < 0 ? 0 : i > 88 ? 88 : i;
  return s->pred;
}
static inline unsigned cats_swf__choose1716(cats_native_ima_state *s, int x, unsigned bits)
{
  unsigned best = 0;
  uint64_t error = UINT64_MAX;
  cats_native_ima_state b = *s;
  for (unsigned q = 0; q < (1u << bits); q++) {
    cats_native_ima_state t = *s;
    int d = x - cats_swf__step1716(&t, q, bits);
    uint64_t e = (uint64_t)((int64_t)d * d);
    if (e < error) {
      error = e;
      best = q;
      b = t;
    }
  }
  *s = b;
  return best;
}
/* Search all 64 legal initial indices over the first 64 samples, then
 * compare the winning seed and index zero over the full packet. */
static inline uint64_t cats_swf__seed_error1716(const int16_t *pcm, unsigned frames, unsigned ch, unsigned c, unsigned bits, unsigned seed)
{
  cats_native_ima_state s = {pcm[c], (int)seed};
  uint64_t e = 0;
  for (unsigned i = 1; i < frames; i++) {
    int x = pcm[i * ch + c];
    (void)cats_swf__choose1716(&s, x, bits);
    int d = x - s.pred;
    e += (uint64_t)((int64_t)d * d);
  }
  return e;
}
static inline unsigned cats_swf__seed1716(const int16_t *pcm, unsigned frames, unsigned ch, unsigned c, unsigned bits)
{
  unsigned best = 0;
  uint64_t err = UINT64_MAX;
  unsigned window = frames < 64 ? frames : 64;
  for (unsigned i = 0; i < 64; i++) {
    uint64_t e = cats_swf__seed_error1716(pcm, window, ch, c, bits, i);
    if (e < err) {
      err = e;
      best = i;
    }
  }
  if (best && cats_swf__seed_error1716(pcm, frames, ch, c, bits, 0) < cats_swf__seed_error1716(pcm, frames, ch, c, bits, best))best = 0;
  return best;
}
static inline int cats_swf_adpcm_encode_packet_v1716(const int16_t *pcm, unsigned frames, unsigned ch, unsigned bits, unsigned adaptive, uint8_t *out, size_t cap, size_t *written)
{
  size_t n = cats_swf_adpcm_packet_bytes_v1716(frames, ch, bits);
  if (!n || !pcm || !out || !written || adaptive > 1)return -1;
  if (cap < n)return -2;
  cats_native_ima_state s[2];
  size_t at = 0;
  memset(out, 0, n);
  cats_swf__put1716(out, &at, bits - 2, 2);
  for (unsigned c = 0; c < ch; c++) {
    unsigned seed = adaptive ? cats_swf__seed1716(pcm, frames, ch, c, bits) : 0;
    s[c].pred = pcm[c];
    s[c].index = (int)seed;
    cats_swf__put1716(out, &at, (uint16_t)pcm[c], 16);
    cats_swf__put1716(out, &at, seed, 6);
  }
  for (unsigned i = 1; i < frames; i++)for (unsigned c = 0; c < ch; c++)cats_swf__put1716(out, &at, cats_swf__choose1716(s + c, pcm[i * ch + c], bits), bits);
  *written = n;
  return 0;
}
static inline int cats_swf_adpcm_decode_packet_v1716(const uint8_t *p, size_t n, unsigned frames, unsigned ch, int16_t *pcm, size_t cap)
{
  if (!p || !n || !pcm || ch < 1 || ch > 2)return -1;
  unsigned bits = (p[0] >> 6) +2;
  if (n != cats_swf_adpcm_packet_bytes_v1716(frames, ch, bits))return -1;
  if (cap < (size_t)frames * ch)return -2;
  size_t valid = 2u+22u * ch + (frames - 1u) * ch * bits;
  for (size_t k = valid; k < n * 8; k++)if ((p[k / 8] >> (7 - k % 8)) & 1u)return -1;
  size_t at = 2;
  cats_native_ima_state s[2];
  for (unsigned c = 0; c < ch; c++) {
    unsigned v = cats_swf__get1716(p, &at, 16);
    s[c].pred = v < 32768 ? (int)v : (int)v - 65536;
    s[c].index = (int)cats_swf__get1716(p, &at, 6);
    pcm[c] = (int16_t)s[c].pred;
  }
  for (unsigned i = 1; i < frames; i++)for (unsigned c = 0; c < ch; c++)pcm[i * ch + c] = (int16_t)cats_swf__step1716(s + c, cats_swf__get1716(p, &at, bits), bits);
  return 0;
}
/* FLV audio-only stream: one independent SWF ADPCM packet per tag. */
static inline void cats_swf__be24_1716(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 16);
  p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)v;
}
static inline void cats_swf__be32_1716(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24);
  cats_swf__be24_1716(p + 1, v);
}
static inline uint32_t cats_swf__get24_1716(const uint8_t *p)
{
  return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
}
static inline uint32_t cats_swf__get32_1716(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | cats_swf__get24_1716(p + 1);
}
static inline int cats_swf_flv_rate_v1716(unsigned rate)
{
  return rate == 5512 ? 0 : rate == 11025 ? 1 : rate == 22050 ? 2 : rate == 44100 ? 3 : -1;
}
static inline void cats_swf_flv_header_v1716(uint8_t p[13])
{
  memcpy(p, "FLV\1\4\0\0\0\11\0\0\0\0", 13);
}
/* FLV cannot signal exact final sample count for sub-byte packets. Pad only
 * to the count inferred from packet length (at most 3 frames), not a whole block. */
static inline int cats_swf_flv_tag_v1716(const int16_t *pcm, unsigned frames, unsigned ch, unsigned bits, unsigned adaptive, unsigned rate, uint64_t start, uint8_t *out, size_t cap, size_t *written, unsigned *padded)
{
  int ri = cats_swf_flv_rate_v1716(rate);
  size_t n = cats_swf_adpcm_packet_bytes_v1716(frames, ch, bits);
  if (ri < 0 || !n || !pcm || !out || !written || !padded || adaptive > 1 || start > UINT64_MAX / 1000 || start * 1000 / rate > UINT32_MAX)return -1;
  if (cap < n + 16)return -2;
  unsigned full = cats_swf_adpcm_packet_frames_v1716(n, ch, bits);
  int16_t tmp[8192];
  const int16_t *src = pcm;
  if (full > frames) {
    memcpy(tmp, pcm, (size_t)frames * ch * sizeof(*pcm));
    for (unsigned i = frames; i < full; i++)for (unsigned c = 0; c < ch; c++)tmp[i * ch + c] = pcm[(frames - 1) * ch + c];
    src = tmp;
  }
  size_t got;
  if (cats_swf_adpcm_encode_packet_v1716(src, full, ch, bits, adaptive, out + 12, cap - 16, &got) || got != n)return -1;
  uint32_t ts = (uint32_t)(start * 1000 / rate);
  out[0] = 8;
  cats_swf__be24_1716(out + 1, (uint32_t)n + 1);
  cats_swf__be24_1716(out + 4, ts);
  out[7] = (uint8_t)(ts >> 24);
  memset(out + 8, 0, 3);
  out[11] = (uint8_t)(0x12 | (ri << 2) | (ch - 1));
  cats_swf__be32_1716(out + 12 + n, (uint32_t)n + 12);
  *written = n + 16;
  *padded = full - frames;
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif /* CATS_ADPCM_YAMAHA_SWF_V1716_H */

#endif /* CATS_IMA_ADPCM_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_IMA_ADPCM_API_V1
#define CATS_IMA_ADPCM_API_V1

static inline int cats_ima_adpcm_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  (void)src;
  (void)n;
  if (out) {
    memset(out, 0, sizeof *out);
  }
  return CATS_ERR_UNSUPPORTED;
}

static inline int cats_ima_adpcm_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)in;
  (void)opt;
  (void)out;
  (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_IMA_ADPCM_API_V1 */

/* ==== cats common API (end) ==== */
