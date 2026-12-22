/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * TTA1 lossless PCM, C99/C++11 single header. Native predictor, hybrid
 * adaptive FIR and two-level Rice code; no external codec or libm.
 * Input/output: interleaved signed int32_t, right aligned (8/16/24 bits).
 * The public TTA1 syntax and FFmpeg TTA interoperability implementation
 * were consulted; this implementation uses explicit modulo-2^32 arithmetic.
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_tta_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_tta_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_tta_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_tta_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Note: lossless.
 */
#ifndef CATS_TTA_H
#define CATS_TTA_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  unsigned sample_rate, channels, bits;
} cats_tta_config;
typedef struct {
  size_t frames, packets, bytes;
} cats_tta_stats;
/* Return samples per channel per full packet, or zero for invalid config. */
static inline size_t cats_tta_packet_frames(const cats_tta_config *c)
{
  if (!c || c->sample_rate < 8000 || c->sample_rate > 192000 ||
      !c->channels || c->channels > 8 || (c->bits != 8 && c->bits != 16 && c->bits != 24)) return 0;
  return (size_t)c->sample_rate * 256u / 245u;
}
/* Output ownership: free() on success. Return -1 for invalid data/config,
 * -2 for resource failure. All output arguments are unchanged on failure. */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  unsigned bit;
  int bad;
} cats_tta__writer;
static inline int cats_tta__reserve(cats_tta__writer *w, size_t extra)
{
  if (w->bad || extra > SIZE_MAX - w->n || w->n + extra > UINT32_MAX) {
    w->bad = 1;
    return 0;
  }
  size_t need = w->n + extra;
  if (need > w->cap) {
    size_t cap = w->cap ? w->cap : 256;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        cap = need;
        break;
      }
      cap *= 2;
    }
    uint8_t *p = (uint8_t*)realloc(w->p, cap);
    if (!p) {
      w->bad = 1;
      return 0;
    }
    w->p = p;
    w->cap = cap;
  }
  return 1;
}
static inline void cats_tta__zero(cats_tta__writer *w, size_t n)
{
  if (cats_tta__reserve(w, n)) {
    memset(w->p + w->n, 0, n);
    w->n += n;
  }
}
static inline void cats_tta__store(uint8_t *p, uint32_t v, unsigned n)
{
  for (unsigned i = 0; i < n; i++)p[i] = (uint8_t)(v >> (8 * i));
}
static inline uint32_t cats_tta__load(const uint8_t *p, unsigned n)
{
  uint32_t v = 0;
  for (unsigned i = 0; i < n; i++)v |= (uint32_t)p[i] << (8 * i);
  return v;
}
static inline void cats_tta__put(cats_tta__writer*w, uint32_t v, unsigned n)
{
  if (cats_tta__reserve(w, n)) {
    cats_tta__store(w->p + w->n, v, n);
    w->n += n;
  }
}
static inline void cats_tta__bits(cats_tta__writer*w, uint32_t v, unsigned n)
{
  while (n && !w->bad) {
    if (!w->bit) {
      cats_tta__zero(w, 1);
      if (w->bad)return;
    }
    unsigned take = 8 - w->bit;
    if (take > n)take = n;
    w->p[w->n - 1] |= (uint8_t)((v & ((1u << take) -1)) << w->bit);
    w->bit = (w->bit + take) & 7u;
    v >>= take;
    n -= take;
  }
}
static inline void cats_tta__unary(cats_tta__writer*w, uint32_t u)
{
  if (w->bit && u) {
    unsigned k = 8 - w->bit;
    if (k > u)k = u;
    cats_tta__bits(w, 255, k);
    u -= k;
  }
  if (u >= 8 && !w->bad) {
    size_t n = u / 8;
    if (!cats_tta__reserve(w, n))return;
    memset(w->p + w->n, 255, n);
    w->n += n;
    u &= 7;
  }
  cats_tta__bits(w, 255, (unsigned)u);
  cats_tta__bits(w, 0, 1);
}
static inline uint32_t cats_tta__crc(const uint8_t*p, size_t n)
{
  uint32_t table[256], s = UINT32_MAX;
  for (unsigned i = 0; i < 256; i++) {
    uint32_t v = i;
    for (unsigned j = 0; j < 8; j++)v = (v >> 1) ^ (0xedb88320u * (v & 1));
    table[i] = v;
  }
  for (size_t i = 0; i < n; i++)s = (s >> 8)^table[(s ^ p[i]) & 255];
  return s ^ UINT32_MAX;
}
/* Explicit signed interpretation of a modular word and arithmetic shift. */
static inline int32_t cats_tta__signed(uint32_t v)
{
  return v <= INT32_MAX ? (int32_t)v : (int32_t)((int64_t)v - INT64_C(4294967296));
}
static inline uint32_t cats_tta__asr(uint32_t v, unsigned n)
{
  return (v >> n) | ((v >> 31) ? (UINT32_MAX << (32 - n)) : 0);
}
typedef struct {
  uint32_t coef[8], delta[8], hist[8], previous, err, avg[2];
  unsigned k[2];
} cats_tta__state;
static inline void cats_tta__reset(cats_tta__state*s)
{
  memset(s, 0, sizeof(*s));
  s->k[0] = s->k[1] = 10;
  s->avg[0] = s->avg[1] = 16384;
}
/* TTA's 8-tap LMS filter: compute prediction with prior history, then
 * update history from the unfiltered residual. Arithmetic wraps at 32 bits. */
static inline uint32_t cats_tta__filter(cats_tta__state*s, uint32_t v, unsigned shift, int inverse)
{
  uint32_t acc = 1u << (shift - 1);
  int direction = (s->err != 0) * (1 - 2 * (int)(s->err >> 31));
  for (unsigned i = 0; i < 8; i++) {
    if (direction > 0)s->coef[i] += s->delta[i];
    else if (direction < 0)s->coef[i] -= s->delta[i];
    acc += s->coef[i] * s->hist[i];
  }
  uint32_t prediction = cats_tta__asr(acc, shift);
  uint32_t x = inverse ? v + prediction : v;
  s->err = inverse ? v : v - prediction;
  for (unsigned i = 0; i < 4; i++) {
    s->delta[i] = s->delta[i + 1];
    s->hist[i] = s->hist[i + 1];
  }
  for (unsigned i = 4; i < 8; i++) {
    unsigned step = i == 4 ? 1 : i == 7 ? 4 : 2;
    s->delta[i] = (cats_tta__asr(s->hist[i], 30) | step) & ~(step - 1u);
  }
  uint32_t a = x - s->hist[7], b = a - s->hist[6], c = b - s->hist[5];
  s->hist[4] = c;
  s->hist[5] = b;
  s->hist[6] = a;
  s->hist[7] = x;
  return inverse ? x : s->err;
}
static inline uint32_t cats_tta__power(unsigned n)
{
  return n < 31 ? 1u << n : 0x80000000u;
}
static inline void cats_tta__adapt(cats_tta__state*s, unsigned tier, uint32_t v)
{
  unsigned k = s->k[tier];
  uint32_t a = s->avg[tier];
  a += v - (a >> 4);
  s->avg[tier] = a;
  if (k && a < cats_tta__power(k + 4))s->k[tier]--;
  else if (k < 31 && a > cats_tta__power(k + 5))s->k[tier]++;
}
static inline uint32_t cats_tta__predict(cats_tta__state*s, unsigned bits)
{
  unsigned k = bits == 8 ? 4 : 5;
  return cats_tta__asr((s->previous << k) - s->previous, k);
}
static inline int cats_tta__valid_sample(int32_t v, unsigned bits)
{
  int32_t lim = (int32_t)(1u << (bits - 1));
  return v >= -lim && v < lim;
}
static inline int cats_tta__encode_packet(cats_tta__writer*w, const int32_t*p, size_t frames, const cats_tta_config*c)
{
  cats_tta__state s[8];
  size_t start = w->n;
  unsigned ch = c->channels, shift = c->bits == 16 ? 9 : 10;
  for (unsigned i = 0; i < ch; i++)cats_tta__reset(s + i);
  for (size_t f = 0; f < frames && !w->bad; f++, p += ch) {
    int32_t diff = 0;
    for (unsigned j = 0; j < ch; j++) {
      int32_t x = p[j];
      if (j + 1 < ch) {
        diff = p[j + 1] - x;
        x = diff;
      } else x -= diff / 2;
      uint32_t v = (uint32_t)x - cats_tta__predict(s + j, c->bits);
      s[j].previous = (uint32_t)x;
      uint32_t e = cats_tta__filter(s + j, v, shift, 0);
      if (e == 0x80000000u)return -1;
      uint32_t u = (e >> 31) ? 0u-2u * e : e ? 2u * e - 1u : 0;
      unsigned k = s[j].k[0];
      uint32_t split = cats_tta__power(k), prefix = 0;
      cats_tta__adapt(s + j, 0, u);
      if (u >= split) {
        u -= split;
        k = s[j].k[1];
        cats_tta__adapt(s + j, 1, u);
        prefix = 1 + (u >> k);
      }
      cats_tta__unary(w, prefix);
      cats_tta__bits(w, u, k);
    }
  }
  w->bit = 0;
  if (w->bad)return -2;
  uint32_t crc = cats_tta__crc(w->p + start, w->n - start);
  cats_tta__put(w, crc, 4);
  return w->bad ? -2 : 0;
}
static inline int cats_tta_encode(const int32_t *pcm, size_t frames, const cats_tta_config *c, uint8_t **out, size_t *bytes, cats_tta_stats *stats)
{
  size_t full = cats_tta_packet_frames(c);
  if (!full || !pcm || !frames || frames > UINT32_MAX || !out || !bytes || frames > SIZE_MAX / c->channels / sizeof(*pcm))return -1;
  size_t packets = (frames - 1) / full + 1;
  if (packets > (SIZE_MAX - 26) / 4)return -1;
  for (size_t i = 0; i < frames * c->channels; i++)if (!cats_tta__valid_sample(pcm[i], c->bits))return -1;
  cats_tta__writer w = {NULL, 0, 0, 0, 0};
  cats_tta__put(&w, 0x31415454u, 4);
  cats_tta__put(&w, 1, 2);
  cats_tta__put(&w, c->channels, 2);
  cats_tta__put(&w, c->bits, 2);
  cats_tta__put(&w, c->sample_rate, 4);
  cats_tta__put(&w, (uint32_t)frames, 4);
  if (!w.bad)cats_tta__put(&w, cats_tta__crc(w.p, 18), 4);
  cats_tta__zero(&w, packets * 4 + 4);
  if (w.bad) {
    free(w.p);
    return -2;
  }
  for (size_t i = 0, pos = 0; i < packets; i++) {
    size_t n = frames - pos;
    if (n > full)n = full;
    size_t start = w.n;
    int rc = cats_tta__encode_packet(&w, pcm + pos * c->channels, n, c);
    if (rc) {
      free(w.p);
      return rc;
    }
    cats_tta__store(w.p + 22 + 4 * i, (uint32_t)(w.n - start), 4);
    pos += n;
  }
  cats_tta__store(w.p + 22 + 4 * packets, cats_tta__crc(w.p + 22, 4 * packets), 4);
  *out = w.p;
  *bytes = w.n;
  if (stats) {
    stats->frames = frames;
    stats->packets = packets;
    stats->bytes = w.n;
  }
  return 0;
}
/* TTA1 reader: validates all three CRC levels, table lengths, sample
 * ranges and padding; bounded skip of ID3v2/ID3v1/APEv2 metadata.
 * max_values bounds total int32_t output elements. */
typedef struct {
  const uint8_t*p;
  size_t n, pos;
  unsigned bit;
  int bad;
} cats_tta__reader;
static inline uint32_t cats_tta__getbits(cats_tta__reader*r, unsigned n)
{
  uint32_t v = 0;
  unsigned off = 0;
  while (n && !r->bad) {
    if (r->pos >= r->n) {
      r->bad = 1;
      break;
    }
    unsigned k = 8 - r->bit;
    if (k > n)k = n;
    v |= ((r->p[r->pos] >> r->bit) & ((1u << k) -1u)) << off;
    r->bit += k;
    if (r->bit == 8) {
      r->bit = 0;
      r->pos++;
    }
    off += k;
    n -= k;
  }
  return v;
}
static inline uint32_t cats_tta__getunary(cats_tta__reader*r)
{
  uint32_t n = 0;
  while (!r->bad) {
    if (!r->bit && r->pos < r->n && r->p[r->pos] == 255) {
      if (n > UINT32_MAX - 8) {
        r->bad = 1;
        break;
      }
      n += 8;
      r->pos++;
    } else if (!cats_tta__getbits(r, 1))break;
    else {
      if (n == UINT32_MAX) {
        r->bad = 1;
        break;
      }
      n++;
    }
  }
  return n;
}
static inline int cats_tta__decode_packet(const uint8_t *data, size_t bytes, int32_t *pcm, size_t frames, const cats_tta_config*c)
{
  if (bytes < 5 || cats_tta__crc(data, bytes - 4) != cats_tta__load(data + bytes - 4, 4))return -1;
  cats_tta__reader r = {data, bytes - 4, 0, 0, 0};
  cats_tta__state s[8];
  unsigned ch = c->channels, shift = c->bits == 16 ? 9 : 10;
  for (unsigned i = 0; i < ch; i++)cats_tta__reset(s + i);
  for (size_t i = 0; i < frames; i++, pcm += ch) {
    for (unsigned j = 0; j < ch; j++) {
      uint32_t unary = cats_tta__getunary(&r);
      unsigned tier = unary != 0, k = s[j].k[tier];
      uint64_t u = ((uint64_t)(unary - tier) << k) | cats_tta__getbits(&r, k);
      if (r.bad || u > UINT32_MAX)return -1;
      if (tier) {
        cats_tta__adapt(s + j, 1, (uint32_t)u);
        u += cats_tta__power(s[j].k[0]);
      }
      if (u > UINT32_MAX)return -1;
      cats_tta__adapt(s + j, 0, (uint32_t)u);
      uint32_t e = (u & 1) ? (uint32_t)(u / 2 + 1) : 0u-(uint32_t)(u / 2);
      uint32_t pred = cats_tta__predict(s + j, c->bits);
      s[j].previous = cats_tta__filter(s + j, e, shift, 1) + pred;
      pcm[j] = cats_tta__signed(s[j].previous);
    }
    if (ch > 1) {
      pcm[ch - 1] = cats_tta__signed((uint32_t)pcm[ch - 1] + (uint32_t)(pcm[ch - 2] / 2));
      for (unsigned j = ch - 1; j > 0; j--)pcm[j - 1] = cats_tta__signed((uint32_t)pcm[j] - (uint32_t)pcm[j - 1]);
    }
    for (unsigned j = 0; j < ch; j++)if (!cats_tta__valid_sample(pcm[j], c->bits))return -1;
  }
  if (r.bit) {
    if (cats_tta__getbits(&r, 8 - r.bit))return -1;
  }
  return r.bad || r.pos != r.n ? -1 : 0;
}
static inline int cats_tta__metadata_tail(const uint8_t *data, size_t n)
{
  if (n >= 128 && !memcmp(data + n - 128, "TAG", 3))n -= 128;
  if (!n)return 1;
  if (n < 32 || memcmp(data + n - 32, "APETAGEX", 8))return 0;
  const uint8_t *f = data + n - 32;
  uint32_t size = cats_tta__load(f + 12, 4), flags = cats_tta__load(f + 20, 4);
  if (cats_tta__load(f + 8, 4) != 2000 || size < 32 || size > n || (flags & 0x60000000u))return 0;
  if (flags & 0x80000000u) {
    if (n - size != 32 || memcmp(data, "APETAGEX", 8) || memcmp(data + 8, f + 8, 12) || cats_tta__load(data + 20, 4) != (flags | 0x20000000u))return 0;
  } else if (n != size)return 0;
  return 1;
}
/* Shared validated layout. Offsets are relative to the TTA1 header. */
typedef struct {
  const uint8_t *data;
  size_t frames, full, packets, pos;
  cats_tta_config cfg;
} cats_tta__layout;

static inline int cats_tta__parse(const uint8_t *data, size_t bytes, size_t max_values, cats_tta__layout *layout)
{
  if (!data) return -1;
  while (bytes >= 10 && !memcmp(data, "ID3", 3)) {
    if (data[3] < 2 || data[3] > 4 || data[4] == 255 || (data[6] | data[7] | data[8] | data[9]) & 128)return -1;
    size_t tag = 10u+((size_t)data[6] << 21) + ((size_t)data[7] << 14) + ((size_t)data[8] << 7) + data[9];
    if (tag > bytes)return -1;
    if (data[3] == 4 && (data[5] & 16)) {
      if (bytes - tag < 10 || memcmp(data + tag, "3DI", 3) || memcmp(data + tag + 3, data + 3, 7))return -1;
      tag += 10;
    }
    data += tag;
    bytes -= tag;
  }
  if (bytes < 26 || memcmp(data, "TTA1", 4) || cats_tta__load(data + 4, 2) != 1 || cats_tta__crc(data, 18) != cats_tta__load(data + 18, 4))return -1;
  cats_tta_config c = {cats_tta__load(data + 10, 4), cats_tta__load(data + 6, 2), cats_tta__load(data + 8, 2)};
  size_t full = cats_tta_packet_frames(&c), n = cats_tta__load(data + 14, 4);
  if (!full || !n || n > max_values / c.channels || n > SIZE_MAX / c.channels / sizeof(int32_t))return -1;
  size_t packets = (n - 1) / full + 1;
  if (packets > (bytes - 26) / 4)return -1;
  size_t pos = 26 + 4 * packets;
  if (cats_tta__crc(data + 22, 4 * packets) != cats_tta__load(data + pos - 4, 4))return -1;
  size_t total = pos;
  for (size_t i = 0; i < packets; i++) {
    size_t k = cats_tta__load(data + 22 + 4 * i, 4);
    if (k < 5 || k > bytes - total)return -1;
    total += k;
  }
  if (!cats_tta__metadata_tail(data + total, bytes - total))return -1;
  layout->data = data;
  layout->frames = n;
  layout->full = full;
  layout->packets = packets;
  layout->pos = pos;
  layout->cfg = c;
  return 0;
}
static inline int cats_tta_decode(const uint8_t *data, size_t bytes, size_t max_values, int32_t **out, size_t *frames, cats_tta_config *config)
{
  if (!data || !out || !frames || !config)return -1;
  cats_tta__layout layout;
  if (cats_tta__parse(data, bytes, max_values, &layout))return -1;
  data = layout.data;
  size_t n = layout.frames, full = layout.full, packets = layout.packets, pos = layout.pos;
  cats_tta_config c = layout.cfg;
  int32_t *pcm = (int32_t*)malloc(n * c.channels * sizeof(*pcm));
  if (!pcm)return -2;
  for (size_t i = 0, f = 0; i < packets; i++) {
    size_t k = cats_tta__load(data + 22 + 4 * i, 4), num = n - f;
    if (num > full)num = full;
    if (cats_tta__decode_packet(data + pos, k, pcm + f * c.channels, num, &c)) {
      free(pcm);
      return -1;
    }
    pos += k;
    f += num;
  }
  *out = pcm;
  *frames = n;
  *config = c;
  return 0;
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
#ifndef CATS_TTA_API_V1
#define CATS_TTA_API_V1

/* Borrow the input image and cache one independently CRC-checked packet.
 * The strict reader stops before corrupt audio. The caller may seek past it. */
typedef struct {
  cats_tta__layout layout;
  size_t *offset, pos, packet;
  int32_t *pcm;
} cats_tta_stream;

static inline void cats_tta_stream_close(cats_tta_stream *s)
{
  if (s) { free(s->pcm); free(s->offset); free(s); }
}

static inline cats_tta_stream *cats_tta_stream_open(const uint8_t *src, size_t n, cats_audio *info)
{
  cats_tta__layout l;
  if (cats_tta__parse(src, n, SIZE_MAX, &l))return NULL;
  cats_tta_stream *s = (cats_tta_stream *)calloc(1, sizeof *s);
  if (!s)return NULL;
  s->layout = l;
  s->packet = SIZE_MAX;
  size_t capacity = l.frames < l.full ? l.frames : l.full;
  s->pcm = (int32_t *)malloc(capacity * l.cfg.channels * sizeof *s->pcm);
  s->offset = (size_t *)calloc(l.packets + 1, sizeof *s->offset);
  if (!s->pcm || !s->offset) { cats_tta_stream_close(s); return NULL; }
  s->offset[0] = l.pos;
  for (size_t i = 0; i < l.packets; ++i)
    s->offset[i+1] = s->offset[i] + cats_tta__load(l.data + 22 + 4*i, 4);
  if (info) {
    memset(info, 0, sizeof *info);
    info->frames = l.frames;
    info->bits = l.cfg.bits;
    info->channels = l.cfg.channels;
    info->sample_rate = l.cfg.sample_rate;
  }
  return s;
}
static inline int cats_tta_stream_seek(cats_tta_stream *s, uint64_t frame)
{
  if (!s)return CATS_ERR_ARG;
  s->pos = frame < s->layout.frames ? (size_t)frame : s->layout.frames;
  return CATS_OK;
}
static inline uint64_t cats_tta_stream_tell(const cats_tta_stream *s) { return s ? s->pos : 0; }

static inline size_t cats_tta_stream_read(cats_tta_stream *s, size_t frames, int32_t *out)
{
  if (!s || !out)return 0;
  const cats_tta__layout *l = &s->layout;
  const unsigned ch = l->cfg.channels;
  size_t done = 0;
  while (done < frames && s->pos < l->frames) {
    size_t k = s->pos / l->full, start = k * l->full, len = l->frames - start;
    if (len > l->full)len = l->full;
    if (s->packet != k) {
      s->packet = SIZE_MAX;
      if (cats_tta__decode_packet(l->data + s->offset[k], s->offset[k+1] - s->offset[k],
                                  s->pcm, len, &l->cfg))break;
      s->packet = k;
    }
    size_t off = s->pos - start, take = len - off;
    if (take > frames - done)take = frames - done;
    memcpy(out + done * ch, s->pcm + off * ch, take * ch * sizeof *out);
    s->pos += take;
    done += take;
  }
  return done;
}

static inline int cats_tta_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_tta_config c;
  int32_t *p = NULL;
  size_t frames = 0;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 4 || (memcmp(src, "TTA1", 4) && memcmp(src, "ID3", 3))) {
    return CATS_ERR_FORMAT;
  }
  if (cats_tta_decode(src, n, (size_t)1 << 30, &p, &frames, &c)) {
    return CATS_ERR_DECODE;
  }
  out->pcm = p;
  out->frames = frames;
  out->channels = c.channels;
  out->sample_rate = c.sample_rate;
  out->bits = c.bits;
  return CATS_OK;
}
/* ---- bit-exact widening shared by the lossless encoders (identical in each header; defined once) ---- */
#ifndef CATS_COMMON_FIT_V1
#define CATS_COMMON_FIT_V1
/* PCM left-justified to a container of `bits` >= a->bits. Returns a->pcm itself when nothing has to move,
 * else a malloc'd copy to free with cats__audio_unfit(). NULL: out of memory or a->bits > bits. */
static inline const int32_t *cats__audio_fit(const cats_audio *a, unsigned bits)
{
  size_t i, n = a->frames * a->channels;
  int32_t *o;
  if (a->bits == bits) {
    return a->pcm;
  }
  if (!a->bits || a->bits > bits) {
    return NULL;
  }
  o = (int32_t *)malloc(n * sizeof *o + 4);
  if (o) {
    for (i = 0; i < n; i++) {
      o[i] = (int32_t)((uint32_t)a->pcm[i] << (bits - a->bits));
    }
  }
  return o;
}
static inline void cats__audio_unfit(const cats_audio *a, const int32_t *pcm)
{
  if (pcm != a->pcm) {
    free((void *)pcm);
  }
}
#endif /* CATS_COMMON_FIT_V1 */
static inline int cats_tta_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_tta_config c;
  cats_tta_stats st;
  (void)opt;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  c.sample_rate = in->sample_rate;
  c.channels = in->channels;
  c.bits = in->bits <= 8 ? 8 : in->bits <= 16 ? 16 : 24;
  if (in->bits > 24) {
    return CATS_ERR_ENCODE; /* TTA1 has no 32-bit integer mode: refuse instead of truncating */
  }
  const int32_t *pcm = cats__audio_fit(in, c.bits);
  if (!pcm) {
    return CATS_ERR_NOMEM;
  }
  int rc = cats_tta_encode(pcm, in->frames, &c, out, out_n, &st);
  cats__audio_unfit(in, pcm);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}
#endif /* CATS_TTA_API_V1 */

/* ==== cats common API (end) ==== */
