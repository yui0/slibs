/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_dsd.h - standalone DSD (Direct Stream Digital) decoder and encoder.
 * Reads and writes uncompressed DSF (Sony) and DSDIFF/DFF (Philips) containers
 * and converts between 1-bit DSD and multi-bit PCM. Header only, C99, no I/O,
 * no global state; link with -lm. Returned arrays are owned by the caller.
 * (DST-compressed DSDIFF is reported as CATS_ERR_UNSUPPORTED.)
 *
 * Design (derived from the slibs dsd.h / dsd_encoder.h pair, reworked for
 * accuracy and speed):
 *   DSD -> PCM  stage 1: 128-tap Kaiser FIR decimating by 8, evaluated with
 *               per-byte lookup tables (16 table reads per output sample and
 *               channel, no per-bit work), then cascaded Kaiser half-band
 *               decimators (110 dB stop band, 20 kHz pass band) down to the
 *               output rate. Output is 24-bit.
 *   PCM -> DSD  cascaded Kaiser half-band interpolators up to the DSD rate
 *               (power-of-two ratio), then a 5th-order 1-bit delta-sigma
 *               modulator (optimised-zero NTF, Hinf = 1.5, transposed form).
 *               About 87 dB in-band SNR at DSD64, better at DSD128 and up.
 *   Both directions compensate filter delay, so decode(encode(x)) is aligned
 *   with x and the frame count is preserved.
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_dsd_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_dsd_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // DSF, DSD64; options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_dsd_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_dsd_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Extras:
 *	int cats_dsd_probe(src, n, &info);                      // container info only
 *	int cats_dsd_audio_decode_ex(src, n, pcm_rate, gain, &au);
 *	int cats_dsd_audio_encode_ex(in, &params, &out, &out_n); // DSF/DFF, DSD64..DSD1024
 *	int cats_dsd_dff_audio_encode(in, opt, &out, &out_n);    // DSDIFF output
 *	cats_dsd_stream_open / _read / _seek / _close            // DSF/DFF file -> 24-bit PCM piece by piece
 *	cats_dsd_dop_read(...), cats_dsd_dop_pack(...)           // DSD over PCM (DoP) words
 *	cats_dsd_decimator / cats_dsd_modulator                  // streaming, no container
 * Note: lossy conversion (PCM <-> 1-bit); opt->quality is unused, opt->bitrate selects the
 * DSD multiple when it is 1, 2, 4, 8 (DSD64, DSD128, DSD256, DSD512).
 */
#ifndef CATS_DSD_H
#define CATS_DSD_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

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

#define CATS_DSD_MAX_CHANNELS 8
#define CATS_DSD_CONTAINER_DSF 0
#define CATS_DSD_CONTAINER_DFF 1
#define CATS_DSD_BLOCK 4096u          /* DSF block size per channel, bytes */
#define CATS_DSD_CHUNK 4096u          /* streaming chunk, bytes per channel */
#define CATS_DSD_FIR_BYTES 16         /* stage-1 FIR length in bytes (128 taps) */
#define CATS_DSD_SILENCE 0x69u        /* DSD idle pattern (MSB first) */
#define CATS_DSD_DEFAULT_GAIN 2.0     /* PCM full scale = 50% modulation */
#define CATS_DSD_MAX_STAGES 12
#define CATS_DSD_NTF_ORDER 5

/* Container description. samples is per channel, in DSD bits. */
typedef struct cats_dsd_info {
  int container;               /* CATS_DSD_CONTAINER_* */
  unsigned channels;
  unsigned dsd_rate;           /* 1-bit sample rate, e.g. 2822400 */
  uint64_t samples;            /* 1-bit samples per channel */
  unsigned block_bytes;        /* DSF block size per channel (DFF: 0) */
  int lsb_first;               /* DSF with bits_per_sample = 1 */
  size_t data_off, data_size;  /* payload inside the file, bytes */
} cats_dsd_info;

/* Encoder parameters; zero fields select defaults. */
typedef struct cats_dsd_params {
  unsigned dsd_rate;           /* 0: DSD64 of the 44.1k/48k family */
  unsigned multiple;           /* with dsd_rate == 0: 1,2,4,8,.. (DSD64 x multiple) */
  int container;               /* CATS_DSD_CONTAINER_* */
  double scale;                /* input scale 0.1..0.6, default 0.5 */
} cats_dsd_params;

/* ---------------------------------------------------------------- byte order */
static inline uint32_t cats_dsd__le32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint64_t cats_dsd__le64(const uint8_t *p)
{
  return (uint64_t)cats_dsd__le32(p) | ((uint64_t)cats_dsd__le32(p + 4) << 32);
}
static inline uint32_t cats_dsd__be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static inline uint64_t cats_dsd__be64(const uint8_t *p)
{
  return ((uint64_t)cats_dsd__be32(p) << 32) | cats_dsd__be32(p + 4);
}
static inline void cats_dsd__put_le32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline void cats_dsd__put_le64(uint8_t *p, uint64_t v)
{
  cats_dsd__put_le32(p, (uint32_t)v);
  cats_dsd__put_le32(p + 4, (uint32_t)(v >> 32));
}
static inline void cats_dsd__put_be16(uint8_t *p, unsigned v)
{
  p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v;
}
static inline void cats_dsd__put_be32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static inline void cats_dsd__put_be64(uint8_t *p, uint64_t v)
{
  cats_dsd__put_be32(p, (uint32_t)(v >> 32));
  cats_dsd__put_be32(p + 4, (uint32_t)v);
}
static inline uint8_t cats_dsd__brev(uint8_t b)
{
  b = (uint8_t)(((b & 0xF0u) >> 4) | ((b & 0x0Fu) << 4));
  b = (uint8_t)(((b & 0xCCu) >> 2) | ((b & 0x33u) << 2));
  return (uint8_t)(((b & 0xAAu) >> 1) | ((b & 0x55u) << 1));
}

/* ------------------------------------------------------------------ parsing */
static inline int cats_dsd__parse_dsf(const uint8_t *s, size_t n, cats_dsd_info *in)
{
  uint64_t fmt_size, samples, data_size;
  unsigned bits, block;
  size_t off;
  if (n < 28 + 52 + 12 || memcmp(s, "DSD ", 4) || memcmp(s + 28, "fmt ", 4)) {
    return CATS_ERR_FORMAT;
  }
  fmt_size = cats_dsd__le64(s + 32);
  if (fmt_size < 52 || fmt_size > 4096 || cats_dsd__le32(s + 40) != 1 || cats_dsd__le32(s + 44) != 0) {
    return CATS_ERR_UNSUPPORTED;
  }
  in->channels = cats_dsd__le32(s + 52);
  in->dsd_rate = cats_dsd__le32(s + 56);
  bits = cats_dsd__le32(s + 60);
  samples = cats_dsd__le64(s + 64);
  block = cats_dsd__le32(s + 72);
  if ((bits != 1 && bits != 8) || in->channels < 1 || in->channels > CATS_DSD_MAX_CHANNELS || !in->dsd_rate ||
      block < 1 || block > (1u << 20)) {
    return CATS_ERR_FORMAT;
  }
  off = 28 + (size_t)fmt_size;
  if (off + 12 > n || memcmp(s + off, "data", 4)) {
    return CATS_ERR_FORMAT;
  }
  data_size = cats_dsd__le64(s + off + 4);
  data_size = data_size >= 12 ? data_size - 12 : 0;
  off += 12;
  if (data_size > n - off) {
    data_size = n - off;
  }
  in->container = CATS_DSD_CONTAINER_DSF;
  in->lsb_first = bits == 1;
  in->block_bytes = block;
  in->data_off = off;
  in->data_size = (size_t)data_size;
  /* never trust the sample count beyond what the payload really holds */
  {
    uint64_t blocks = data_size / ((uint64_t)block * in->channels);
    uint64_t have = blocks * block * 8u;
    uint64_t tail = data_size - blocks * block * in->channels;
    uint64_t lead = (uint64_t)(in->channels - 1u) * block;
    if (tail > lead) {  /* a truncated final block: bytes every channel still has */
      uint64_t part = tail - lead;
      have += (part > block ? (uint64_t)block : part) * 8u;
    }
    in->samples = samples < have ? samples : have;
  }
  return CATS_OK;
}

static inline int cats_dsd__parse_dff(const uint8_t *s, size_t n, cats_dsd_info *in)
{
  size_t pos;
  uint64_t end;
  int got_fs = 0, got_ch = 0;
  if (n < 16 || memcmp(s, "FRM8", 4) || memcmp(s + 12, "DSD ", 4)) {
    return CATS_ERR_FORMAT;
  }
  end = cats_dsd__be64(s + 4) + 12;
  if (end > n) {
    end = n;
  }
  in->channels = in->dsd_rate = 0;
  pos = 16;
  while (pos + 12 <= end) {
    uint64_t size = cats_dsd__be64(s + pos + 4);
    size_t body = pos + 12;
    uint64_t avail = end - body;
    if (!memcmp(s + pos, "DSD ", 4)) {
      if (!got_fs || !got_ch) {
        return CATS_ERR_FORMAT;
      }
      if (size > avail) {
        size = avail;
      }
      in->container = CATS_DSD_CONTAINER_DFF;
      in->lsb_first = 0;
      in->block_bytes = 0;
      in->data_off = body;
      in->data_size = (size_t)size;
      in->samples = size / in->channels * 8u;
      return CATS_OK;
    }
    if (!memcmp(s + pos, "DST ", 4)) {
      return CATS_ERR_UNSUPPORTED;
    }
    if (!memcmp(s + pos, "PROP", 4) && size >= 4 && size <= avail && !memcmp(s + body, "SND ", 4)) {
      size_t p = body + 4, pe = body + (size_t)size;
      while (p + 12 <= pe) {
        uint64_t ss = cats_dsd__be64(s + p + 4);
        size_t sb = p + 12;
        if (ss > pe - sb) {
          break;
        }
        if (!memcmp(s + p, "FS  ", 4) && ss >= 4) {
          in->dsd_rate = cats_dsd__be32(s + sb);
          got_fs = 1;
        } else if (!memcmp(s + p, "CHNL", 4) && ss >= 2) {
          in->channels = ((unsigned)s[sb] << 8) | s[sb + 1];
          got_ch = 1;
        } else if (!memcmp(s + p, "CMPR", 4) && ss >= 4 && memcmp(s + sb, "DSD ", 4)) {
          return CATS_ERR_UNSUPPORTED;
        }
        p = sb + (size_t)ss + (size_t)(ss & 1u);
      }
      if (got_fs && (!in->dsd_rate || in->channels < 1 || in->channels > CATS_DSD_MAX_CHANNELS)) {
        return CATS_ERR_FORMAT;
      }
    }
    if (size > avail) {
      break;
    }
    pos = body + (size_t)size + (size_t)(size & 1u);
  }
  return CATS_ERR_FORMAT;
}

/* Identify and describe a DSF or DSDIFF file held in memory. */
static inline int cats_dsd_probe(const uint8_t *src, size_t n, cats_dsd_info *info)
{
  cats_dsd_info tmp;
  int rc;
  if (!src || !info) {
    return CATS_ERR_ARG;
  }
  memset(&tmp, 0, sizeof tmp);
  if (n >= 4 && !memcmp(src, "DSD ", 4)) {
    rc = cats_dsd__parse_dsf(src, n, &tmp);
  } else if (n >= 4 && !memcmp(src, "FRM8", 4)) {
    rc = cats_dsd__parse_dff(src, n, &tmp);
  } else {
    return CATS_ERR_FORMAT;
  }
  if (rc == CATS_OK) {
    *info = tmp;
  }
  return rc;
}

/* ------------------------------------------------------------ filter design */
static inline double cats_dsd__i0(double x)
{
  double sum = 1.0, term = 1.0, q = x * x * 0.25;
  int k;
  for (k = 1; k < 200; k++) {
    term *= q / ((double)k * k);
    sum += term;
    if (term < 1e-18 * sum) {
      break;
    }
  }
  return sum;
}

/* Kaiser half-band: N = 4M+3 taps, center tap c = 2M+1, non-zero taps at odd
 * distance from the center. hm[j] is the tap at distance 2j+1. Gain is 1. */
typedef struct cats_dsd_hb {
  int M;
  double hc;
  double hm[260];
} cats_dsd_hb;

static inline void cats_dsd__hb_design(cats_dsd_hb *h, double rate, double fpass, int decimate)
{
  const double A = 110.0, pi = 3.14159265358979323846;
  double beta = 0.1102 * (A - 8.7), delta, sum;
  int N, M, c, j;
  /* decimate: filter runs at `rate`, passes fpass, must reject rate/2-fpass.
   * interpolate: filter runs at `rate` (= output rate), rejects rate/2-fpass too. */
  delta = 0.5 - 2.0 * fpass / rate;
  if (!decimate) {
    delta = 0.5 - 2.0 * fpass / rate;
  }
  if (delta < 0.02) {
    delta = 0.02;
  }
  N = (int)ceil((A - 8.0) / (2.285 * 2.0 * pi * delta));
  M = (N - 3 + 3) / 4;
  if (M < 0) {
    M = 0;
  }
  if (M > 258) {
    M = 258;
  }
  h->M = M;
  c = 2 * M + 1;
  {
    double i0b = cats_dsd__i0(beta);
    double wc = c;
    h->hc = 0.5;
    sum = 0.5;
    for (j = 0; j <= M; j++) {
      int m = 2 * j + 1;
      double r = (double)m / wc, w, v;
      if (r > 1.0) {
        r = 1.0;
      }
      w = cats_dsd__i0(beta * sqrt(1.0 - r * r)) / i0b;
      v = sin(pi * m * 0.5) / (pi * m) * w;
      h->hm[j] = v;
      sum += 2.0 * v;
    }
    h->hc /= sum;
    for (j = 0; j <= M; j++) {
      h->hm[j] /= sum;
    }
  }
}

/* acc[i] += sum over j = 0..M of h[j] * (p[i - j] + p[i + 1 + j]) for i < n, with p unaliased to acc.
 * Several outputs run side by side; each one is summed in the same order whatever the vector width is. */
#if defined(__GNUC__) || defined(__clang__)
typedef double cats_dsd_v4 __attribute__((vector_size(32), aligned(8), may_alias));
#define CATS_DSD_SYM_BODY \
  for (; i + 8 <= n; i += 8) { \
    cats_dsd_v4 a = *(const cats_dsd_v4 *)(acc + i), b = *(const cats_dsd_v4 *)(acc + i + 4); \
    for (j = 0; j <= M; j++) { \
      const double *l = p + i - j, *r = p + i + 1 + j; \
      a += h[j] * (*(const cats_dsd_v4 *)l + *(const cats_dsd_v4 *)r); \
      b += h[j] * (*(const cats_dsd_v4 *)(l + 4) + *(const cats_dsd_v4 *)(r + 4)); \
    } \
    *(cats_dsd_v4 *)(acc + i) = a; \
    *(cats_dsd_v4 *)(acc + i + 4) = b; \
  }
#if defined(__x86_64__) && !defined(__AVX__)
__attribute__((target("avx")))
static size_t cats_dsd__sym_avx(const double *h, int M, const double *p, size_t n, double *acc)
{
  size_t i = 0;
  int j;
  CATS_DSD_SYM_BODY
  return i;
}
#endif
#endif
static inline void cats_dsd__sym(const double *h, int M, const double *p, size_t n, double *acc)
{
  size_t i = 0;
  int j;
#if defined(__GNUC__) || defined(__clang__)
#if defined(__x86_64__) && !defined(__AVX__)
  if (__builtin_cpu_supports("avx")) {
    i = cats_dsd__sym_avx(h, M, p, n, acc);
  }
#endif
  CATS_DSD_SYM_BODY
#endif
  for (; i < n; i++) {
    double a = acc[i];
    for (j = 0; j <= M; j++) {
      a += h[j] * (p[(ptrdiff_t)i - j] + p[i + 1 + (size_t)j]);
    }
    acc[i] = a;
  }
}

/* ---------------------------------------------------------------- decimator */
typedef struct cats_dsd_hb_state {
  double *buf;
  size_t len;
} cats_dsd_hb_state;

typedef struct cats_dsd_decimator {
  unsigned channels, dsd_rate, out_rate;
  int stages;                                  /* half-band stages after the FIR */
  double gain;
  cats_dsd_hb hb[CATS_DSD_MAX_STAGES];
  float lut[CATS_DSD_FIR_BYTES][256];
  uint8_t ring[CATS_DSD_MAX_CHANNELS][CATS_DSD_FIR_BYTES];
  cats_dsd_hb_state st[CATS_DSD_MAX_CHANNELS][CATS_DSD_MAX_STAGES];
  double *tmp[2], *even;
  size_t skip;                                 /* leading output samples still to drop */
  size_t decim;                                /* total DSD bits per output sample */
} cats_dsd_decimator;

static inline void cats_dsd_decimator_free(cats_dsd_decimator *d)
{
  unsigned c;
  int s;
  if (!d) {
    return;
  }
  for (c = 0; c < d->channels; c++) {
    for (s = 0; s < d->stages; s++) {
      free(d->st[c][s].buf);
    }
  }
  free(d->tmp[0]);
  free(d->tmp[1]);
  free(d->even);
  free(d);
}

/* Output rate must equal dsd_rate / (8 * 2^k). out_rate = 0 picks the first
 * rate <= 192 kHz (DSD64 -> 176.4 kHz). The gain scales the float output. */
static inline cats_dsd_decimator *cats_dsd_decimator_new(unsigned channels, unsigned dsd_rate, unsigned out_rate,
    double gain)
{
  cats_dsd_decimator *d;
  unsigned r1, c;
  int k = 0, s, j, i;
  double h[CATS_DSD_FIR_BYTES * 8], sum = 0.0, beta = 9.0, i0b;
  const double pi = 3.14159265358979323846;
  if (channels < 1 || channels > CATS_DSD_MAX_CHANNELS || dsd_rate < 8u || dsd_rate % 8u) {
    return NULL;
  }
  r1 = dsd_rate / 8u;
  if (!out_rate) {
    out_rate = r1;
    while (out_rate > 192000u && !(out_rate & 1u)) {
      out_rate >>= 1;
      k++;
    }
    if (!k && r1 > 8000u) {   /* always at least one half-band stage when possible */
      out_rate = r1 >> 1;
      k = 1;
    }
  } else {
    unsigned r = r1;
    while (r > out_rate && !(r & 1u)) {
      r >>= 1;
      k++;
    }
    if (r != out_rate) {
      return NULL;
    }
  }
  if (k > CATS_DSD_MAX_STAGES) {
    return NULL;
  }
  d = (cats_dsd_decimator *)calloc(1, sizeof *d);
  if (!d) {
    return NULL;
  }
  d->channels = channels;
  d->dsd_rate = dsd_rate;
  d->out_rate = out_rate;
  d->stages = k;
  d->gain = gain > 0.0 ? gain : CATS_DSD_DEFAULT_GAIN;
  d->decim = (size_t)8u << k;
  /* stage 1: Kaiser low-pass at the stage-1 output Nyquist (pi/8) */
  i0b = cats_dsd__i0(beta);
  for (i = 0; i < CATS_DSD_FIR_BYTES * 8; i++) {
    double m = (double)i - (CATS_DSD_FIR_BYTES * 8 - 1) * 0.5, r = m / ((CATS_DSD_FIR_BYTES * 8) * 0.5);
    double x = pi * m / 8.0;
    double sinc = fabs(x) < 1e-12 ? 1.0 : sin(x) / x;
    h[i] = sinc * cats_dsd__i0(beta * sqrt(fmax(0.0, 1.0 - r * r))) / i0b;
    sum += h[i];
  }
  for (i = 0; i < CATS_DSD_FIR_BYTES * 8; i++) {
    h[i] /= sum;
  }
  /* newest bit (bit 0 of the byte in MSB-first time order) meets tap 8j+0 */
  for (j = 0; j < CATS_DSD_FIR_BYTES; j++) {
    for (i = 0; i < 256; i++) {
      double a = 0.0;
      int b;
      for (b = 0; b < 8; b++) {
        a += ((i >> b) & 1) ? h[8 * j + b] : -h[8 * j + b];
      }
      d->lut[j][i] = (float)a;
    }
  }
  {
    double rate = (double)r1, fp;
    double delay = (CATS_DSD_FIR_BYTES * 8 - 1) * 0.5 - 7.0;  /* in DSD bits */
    double scale = 1.0 * 8.0;
    for (s = 0; s < k; s++) {
      double rout = rate * 0.5;
      fp = rout * 0.4535 < 20000.0 ? rout * 0.4535 : 20000.0;
      cats_dsd__hb_design(&d->hb[s], rate, fp, 1);
      delay += scale * (double)(2 * d->hb[s].M + 1);
      scale *= 2.0;
      rate = rout;
    }
    d->skip = delay > 0.0 ? (size_t)floor(delay / (double)d->decim + 0.5) : 0;
  }
  for (c = 0; c < channels; c++) {
    memset(d->ring[c], CATS_DSD_SILENCE, CATS_DSD_FIR_BYTES);
    for (s = 0; s < k; s++) {
      size_t cap = (size_t)(4 * d->hb[s].M + 3) + CATS_DSD_CHUNK + 4;
      d->st[c][s].buf = (double *)calloc(cap, sizeof(double));
      if (!d->st[c][s].buf) {
        cats_dsd_decimator_free(d);
        return NULL;
      }
      d->st[c][s].len = (size_t)(4 * d->hb[s].M + 2);   /* zero history: causal, delay is compensated */
    }
  }
  d->tmp[0] = (double *)malloc(CATS_DSD_CHUNK * sizeof(double));
  d->tmp[1] = (double *)malloc(CATS_DSD_CHUNK * sizeof(double));
  d->even = (double *)malloc((CATS_DSD_CHUNK / 2 + 2 * 260 + 4) * sizeof(double));
  if (!d->tmp[0] || !d->tmp[1] || !d->even) {
    cats_dsd_decimator_free(d);
    return NULL;
  }
  return d;
}

/* Number of frames to drop at the start / bits-per-frame, for drivers. */
static inline size_t cats_dsd_decimator_delay(const cats_dsd_decimator *d)
{
  return d->skip;
}
static inline size_t cats_dsd_decimator_ratio(const cats_dsd_decimator *d)
{
  return d->decim;
}

/* One half-band decimation step: consumes n inputs, returns outputs written. Only the center tap falls on the odd
 * inputs; `even` is scratch space for the others. */
static inline size_t cats_dsd__hb_decimate(const cats_dsd_hb *h, cats_dsd_hb_state *st, const double *in, size_t n,
    double *even, double *out)
{
  const size_t M = (size_t)h->M, N = 4 * M + 3;
  size_t i, cnt = 0;
  double *b = st->buf;
  memcpy(b + st->len, in, n * sizeof(double));
  st->len += n;
  if (st->len >= N) {
    cnt = (st->len - N) / 2 + 1;
    for (i = 0; i < cnt + 2 * M + 1; i++) {
      even[i] = b[2 * i];
    }
    for (i = 0; i < cnt; i++) {
      out[i] = h->hc * b[2 * i + 2 * M + 1];
    }
    cats_dsd__sym(h->hm, h->M, even + M, cnt, out);
    memmove(b, b + 2 * cnt, (st->len - 2 * cnt) * sizeof(double));
    st->len -= 2 * cnt;
  }
  return cnt;
}

/* Feed `nbytes` DSD bytes of channel `ch` (MSB = oldest bit) and receive float
 * samples (already scaled by gain). `out` must hold nbytes values. Delay
 * compensation is left to the caller via cats_dsd_decimator_delay(). */
static inline size_t cats_dsd_decimator_push(cats_dsd_decimator *d, unsigned ch, const uint8_t *bytes, size_t nbytes,
    double *out)
{
  size_t total = 0, off = 0;
  uint8_t hist[CATS_DSD_FIR_BYTES - 1 + 256];
  while (off < nbytes) {
    size_t n = nbytes - off, i, k, cnt;
    double *a = d->tmp[0], *b = d->tmp[1];
    uint8_t *ring = d->ring[ch];               /* the last bytes, oldest first */
    int s;
    if (n > CATS_DSD_CHUNK) {
      n = CATS_DSD_CHUNK;
    }
    for (k = 0; k < n; k += cnt) {
      cnt = n - k < 256 ? n - k : 256;
      memcpy(hist, ring, CATS_DSD_FIR_BYTES - 1);
      memcpy(hist + CATS_DSD_FIR_BYTES - 1, bytes + off + k, cnt);
      for (i = 0; i + 4 <= cnt; i += 4) {      /* four outputs side by side */
        const uint8_t *q = hist + CATS_DSD_FIR_BYTES - 1 + i;
        float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
        int j;
        for (j = 0; j < CATS_DSD_FIR_BYTES; j++) {
          const float *t = d->lut[j];
          a0 += t[q[-j]];
          a1 += t[q[1 - j]];
          a2 += t[q[2 - j]];
          a3 += t[q[3 - j]];
        }
        a[k + i] = a0;
        a[k + i + 1] = a1;
        a[k + i + 2] = a2;
        a[k + i + 3] = a3;
      }
      for (; i < cnt; i++) {
        float a0 = 0.0f;
        int j;
        for (j = 0; j < CATS_DSD_FIR_BYTES; j++) {
          a0 += d->lut[j][hist[CATS_DSD_FIR_BYTES - 1 + i - (size_t)j]];
        }
        a[k + i] = a0;
      }
      memcpy(ring, hist + cnt, CATS_DSD_FIR_BYTES - 1);
    }
    cnt = n;
    for (s = 0; s < d->stages; s++) {
      double *t;
      cnt = cats_dsd__hb_decimate(&d->hb[s], &d->st[ch][s], a, cnt, d->even, b);
      t = a; a = b; b = t;
    }
    for (i = 0; i < cnt; i++) {
      out[total + i] = a[i] * d->gain;
    }
    total += cnt;
    off += n;
  }
  return total;
}

/* --------------------------------------------------------------- PCM output */
static inline int32_t cats_dsd__to_s24(double v)
{
  double s = v * 8388608.0;
  s = s < 0.0 ? ceil(s - 0.5) : floor(s + 0.5);
  if (s > 8388607.0) {
    s = 8388607.0;
  }
  if (s < -8388608.0) {
    s = -8388608.0;
  }
  return (int32_t)s;
}

/* Choose the PCM rate used when none is requested. */
static inline unsigned cats_dsd_default_pcm_rate(unsigned dsd_rate)
{
  unsigned r = dsd_rate / 8u, k = 0;
  while (r > 192000u && !(r & 1u)) {
    r >>= 1;
    k++;
  }
  if (!k && r > 8000u && !(r & 1u)) {
    r >>= 1;
  }
  return r;
}

/* Copy n DSD bytes of channel ch from byte index `first`, first bit in time = MSB, whatever the container's
 * layout is. Whatever lies past the end of the stream reads as the idle pattern. */
static inline void cats_dsd_bytes(const uint8_t *src, const cats_dsd_info *in, unsigned ch, uint64_t first, size_t n,
    uint8_t *out)
{
  const uint8_t *data = src + in->data_off;
  const uint64_t whole = in->samples / 8u;
  const unsigned rest = (unsigned)(in->samples % 8u);
  size_t i = 0;
  while (i < n) {
    uint64_t b = first + i, avail = whole + (rest != 0);
    size_t take, k;
    if (b >= avail) {
      memset(out + i, CATS_DSD_SILENCE, n - i);
      return;
    }
    take = n - i;
    if (take > avail - b) {
      take = (size_t)(avail - b);
    }
    if (in->container == CATS_DSD_CONTAINER_DSF) {
      size_t inblk = (size_t)(b % in->block_bytes);
      const uint8_t *p = data + ((size_t)(b / in->block_bytes) * in->channels + ch) * in->block_bytes + inblk;
      if (take > in->block_bytes - inblk) {
        take = in->block_bytes - inblk;
      }
      if (in->lsb_first) {
        for (k = 0; k < take; k++) {
          out[i + k] = cats_dsd__brev(p[k]);
        }
      } else {
        memcpy(out + i, p, take);
      }
    } else {
      const uint8_t *p = data + (size_t)b * in->channels + ch;
      for (k = 0; k < take; k++, p += in->channels) {
        out[i + k] = *p;
      }
    }
    i += take;
    if (rest && first + i == avail) {   /* bits after the last sample */
      uint8_t keep = (uint8_t)(0xFF00u >> rest);
      out[i - 1] = (uint8_t)((out[i - 1] & keep) | (CATS_DSD_SILENCE & ~keep));
    }
  }
}

/* ---- streaming DSF/DSDIFF -> 24-bit PCM (borrows `src`, which must stay valid) ----
 * Seeking is exact: the frames read after a seek equal those of a decode from the start. */
typedef struct cats_dsd_stream {
  const uint8_t *src;
  cats_dsd_info info;
  cats_dsd_decimator *d;
  unsigned pcm_rate;
  uint64_t frames, pos;        /* PCM frames in total; next frame to deliver */
  uint64_t byte;               /* next DSD byte (per channel) to feed */
  size_t drop, have, at;       /* outputs to discard; decoded frames in out[], delivered so far */
  double *out[CATS_DSD_MAX_CHANNELS];
  uint8_t *tmp;
} cats_dsd_stream;

static inline void cats_dsd_stream_close(cats_dsd_stream *s)
{
  unsigned c;
  if (!s) {
    return;
  }
  for (c = 0; c < CATS_DSD_MAX_CHANNELS; c++) {
    free(s->out[c]);
  }
  free(s->tmp);
  cats_dsd_decimator_free(s->d);
  free(s);
}

static inline void cats_dsd_stream_seek(cats_dsd_stream *s, uint64_t frame)
{
  cats_dsd_decimator *d = s->d;
  /* the filters reach back twice their delay; start there with empty history and discard the run-in */
  uint64_t back = 2u * (uint64_t)d->skip + 32u, want, start;
  unsigned c;
  int k;
  s->pos = frame < s->frames ? frame : s->frames;
  want = s->pos + d->skip;
  start = want > back ? want - back : 0;
  s->byte = start * (d->decim / 8u);
  s->drop = (size_t)(want - start);
  s->have = s->at = 0;
  for (c = 0; c < d->channels; c++) {
    memset(d->ring[c], CATS_DSD_SILENCE, CATS_DSD_FIR_BYTES);
    for (k = 0; k < d->stages; k++) {
      d->st[c][k].len = (size_t)(4 * d->hb[k].M + 2);
      memset(d->st[c][k].buf, 0, d->st[c][k].len * sizeof(double));
    }
  }
}

/* pcm_rate = 0 selects the default (DSD64 -> 176.4 kHz); otherwise it must be dsd_rate / (8 * 2^k).
 * gain = 0 selects CATS_DSD_DEFAULT_GAIN (2.0: -6 dB modulation = full scale). */
static inline int cats_dsd_stream_open(const uint8_t *src, size_t n, unsigned pcm_rate, double gain,
    cats_dsd_stream **out)
{
  cats_dsd_info in;
  cats_dsd_stream *s;
  unsigned c;
  int rc, ok;
  if (!out) {
    return CATS_ERR_ARG;
  }
  *out = NULL;
  rc = cats_dsd_probe(src, n, &in);
  if (rc != CATS_OK) {
    return rc;
  }
  s = (cats_dsd_stream *)calloc(1, sizeof *s);
  if (!s) {
    return CATS_ERR_NOMEM;
  }
  s->src = src;
  s->info = in;
  s->d = cats_dsd_decimator_new(in.channels, in.dsd_rate, pcm_rate, gain);
  if (!s->d) {
    cats_dsd_stream_close(s);
    return CATS_ERR_ARG;
  }
  s->pcm_rate = s->d->out_rate;
  s->frames = in.samples / s->d->decim;
  s->tmp = (uint8_t *)malloc(CATS_DSD_CHUNK);
  ok = s->tmp != NULL;
  for (c = 0; c < in.channels; c++) {
    s->out[c] = (double *)malloc(CATS_DSD_CHUNK * sizeof(double));
    ok = ok && s->out[c];
  }
  if (!ok) {
    cats_dsd_stream_close(s);
    return CATS_ERR_NOMEM;
  }
  cats_dsd_stream_seek(s, 0);
  *out = s;
  return CATS_OK;
}

/* Interleaved int32 with 24 significant bits; returns the frames delivered, 0 at the end. */
static inline size_t cats_dsd_stream_read(cats_dsd_stream *s, size_t frames, int32_t *pcm)
{
  const unsigned ch = s->info.channels;
  size_t done = 0, i, k;
  unsigned c;
  if (frames > s->frames - s->pos) {
    frames = (size_t)(s->frames - s->pos);
  }
  while (done < frames) {
    if (s->at == s->have) {
      s->at = 0;
      for (c = 0; c < ch; c++) {
        cats_dsd_bytes(s->src, &s->info, c, s->byte, CATS_DSD_CHUNK, s->tmp);
        s->have = cats_dsd_decimator_push(s->d, c, s->tmp, CATS_DSD_CHUNK, s->out[c]);
      }
      s->byte += CATS_DSD_CHUNK;
    }
    k = s->have - s->at;
    if (s->drop) {
      k = k < s->drop ? k : s->drop;
      s->drop -= k;
      s->at += k;
      continue;
    }
    if (k > frames - done) {
      k = frames - done;
    }
    for (c = 0; c < ch; c++) {
      const double *o = s->out[c] + s->at;
      int32_t *p = pcm + done * ch + c;
      for (i = 0; i < k; i++) {
        p[i * ch] = cats_dsd__to_s24(o[i]);
      }
    }
    s->at += k;
    done += k;
  }
  s->pos += done;
  return done;
}

/* DSD file (DSF or DSDIFF) -> 24-bit PCM; pcm_rate and gain as in cats_dsd_stream_open(). */
static inline int cats_dsd_audio_decode_ex(const uint8_t *src, size_t n, unsigned pcm_rate, double gain, cats_audio *out)
{
  cats_dsd_stream *s;
  int rc;
  if (!out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  rc = cats_dsd_stream_open(src, n, pcm_rate, gain, &s);
  if (rc != CATS_OK) {
    return rc;
  }
  if (!s->frames || s->frames > ((uint64_t)1 << 31)) {
    rc = s->frames ? CATS_ERR_UNSUPPORTED : CATS_ERR_DECODE;
  } else if (!(out->pcm = (int32_t *)malloc((size_t)s->frames * s->info.channels * sizeof(int32_t) + 4))) {
    rc = CATS_ERR_NOMEM;
  } else {
    out->frames = cats_dsd_stream_read(s, (size_t)s->frames, out->pcm);
    out->channels = s->info.channels;
    out->sample_rate = s->pcm_rate;
    out->bits = 24;
  }
  cats_dsd_stream_close(s);
  return rc;
}

static inline int cats_dsd_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  return cats_dsd_audio_decode_ex(src, n, 0, 0.0, out);
}

/* ---------------------------------------------------------------- modulator */
/* NTF = B(z)/D(z): 5 zeros optimised over 0..22.05 kHz at DSD64, poles chosen
 * for Hinf = 1.5. Stable for inputs up to about +-0.6. */
static const double cats_dsd__ntf_d[CATS_DSD_NTF_ORDER] = {   /* b_i - a_i, i = 1..5 */
  -0.8063638169775444, 2.9104481011842793, -3.9675858060678024, 2.4189812168975817, -0.5561501545715959
};
static const double cats_dsd__ntf_a[CATS_DSD_NTF_ORDER] = {
  -4.1909592483893405, 7.081522476997094, -6.024384772113571, 2.5783418484693024, -0.44384984542840406
};

typedef struct cats_dsd_modulator {
  double s[CATS_DSD_NTF_ORDER];
} cats_dsd_modulator;

static inline void cats_dsd_modulator_reset(cats_dsd_modulator *m)
{
  memset(m, 0, sizeof *m);
}

/* Modulate n samples of `lanes` (1 or 2) channels, nominal range +-1, keep below ~0.6, to bits (0/1 bytes). Each
 * sample depends on the one before, so two channels in one loop cost little more than one. */
static inline void cats_dsd__modulate(cats_dsd_modulator *const *m, const double *const *u, uint8_t *const *bits,
    int lanes, size_t n)
{
  double z[2][CATS_DSD_NTF_ORDER + 1] = {{0}};
  const double *d = cats_dsd__ntf_d, *a = cats_dsd__ntf_a;
  size_t i;
  int c, k;
  for (c = 0; c < lanes; c++) {
    memcpy(z[c], m[c]->s, sizeof m[c]->s);
  }
#define CATS_DSD_MOD_STEP(c) do { \
    double *s = z[c], w = s[0], v = u[c][i] + w + 0.0, q = copysign(1.0, v), e = q - v; \
    s[0] = s[1] + d[0] * e - a[0] * w; \
    s[1] = s[2] + d[1] * e - a[1] * w; \
    s[2] = s[3] + d[2] * e - a[2] * w; \
    s[3] = s[4] + d[3] * e - a[3] * w; \
    s[4] = d[4] * e - a[4] * w; \
    bits[c][i] = (uint8_t)(q > 0.0); \
    if (fabs(w) > 40.0) {   /* overload: restart the loop rather than latch up */ \
      for (k = 0; k < CATS_DSD_NTF_ORDER; k++) { \
        s[k] = 0.0; \
      } \
    } \
  } while (0)
  if (lanes == 2) {
    for (i = 0; i < n; i++) {
      CATS_DSD_MOD_STEP(0);
      CATS_DSD_MOD_STEP(1);
    }
  } else {
    for (i = 0; i < n; i++) {
      CATS_DSD_MOD_STEP(0);
    }
  }
#undef CATS_DSD_MOD_STEP
  for (c = 0; c < lanes; c++) {
    memcpy(m[c]->s, z[c], sizeof m[c]->s);
  }
}
static inline void cats_dsd_modulator_run(cats_dsd_modulator *m, const double *u, size_t n, uint8_t *bits)
{
  cats_dsd__modulate(&m, &u, &bits, 1, n);
}

/* ------------------------------------------------------------- interpolator */
typedef struct cats_dsd_interp_state {
  double *buf;
} cats_dsd_interp_state;

typedef struct cats_dsd_encoder {
  unsigned channels, pcm_rate, dsd_rate, ratio;
  int stages;
  double scale;
  cats_dsd_hb hb[CATS_DSD_MAX_STAGES];
  cats_dsd_interp_state st[CATS_DSD_MAX_CHANNELS][CATS_DSD_MAX_STAGES];
  cats_dsd_modulator mod[CATS_DSD_MAX_CHANNELS];
  double *tmp[3];      /* two work buffers and the input of the second channel of a pair */
  uint8_t *bits;       /* 0/1 bytes; those of the second channel follow at chunk * ratio */
  size_t chunk;        /* PCM frames per call */
  size_t skip_bits;    /* leading DSD bits to drop (filter delay) */
  size_t delay_frames; /* PCM frames of silence needed at the end to flush */
} cats_dsd_encoder;

static inline void cats_dsd_encoder_free(cats_dsd_encoder *e)
{
  unsigned c;
  int s;
  if (!e) {
    return;
  }
  for (c = 0; c < e->channels; c++) {
    for (s = 0; s < e->stages; s++) {
      free(e->st[c][s].buf);
    }
  }
  free(e->tmp[0]);
  free(e->tmp[1]);
  free(e->tmp[2]);
  free(e->bits);
  free(e);
}

/* dsd_rate must be pcm_rate * 2^k (k >= 1). */
static inline cats_dsd_encoder *cats_dsd_encoder_new(unsigned channels, unsigned pcm_rate, unsigned dsd_rate,
    double scale)
{
  cats_dsd_encoder *e;
  unsigned ratio, c;
  int k = 0, s;
  double rate, delay = 0.0;
  if (channels < 1 || channels > CATS_DSD_MAX_CHANNELS || !pcm_rate || dsd_rate % pcm_rate) {
    return NULL;
  }
  ratio = dsd_rate / pcm_rate;
  if (ratio < 2u || (ratio & (ratio - 1u))) {
    return NULL;
  }
  while ((1u << k) < ratio) {
    k++;
  }
  if (k > CATS_DSD_MAX_STAGES) {
    return NULL;
  }
  e = (cats_dsd_encoder *)calloc(1, sizeof *e);
  if (!e) {
    return NULL;
  }
  e->channels = channels;
  e->pcm_rate = pcm_rate;
  e->dsd_rate = dsd_rate;
  e->ratio = ratio;
  e->stages = k;
  e->scale = scale >= 0.1 && scale <= 0.6 ? scale : 0.5;
  e->chunk = 32768u / ratio;
  if (e->chunk < 1) {
    e->chunk = 1;
  }
  rate = (double)pcm_rate;
  for (s = 0; s < k; s++) {
    double fp = rate * 0.4535 < 20000.0 ? rate * 0.4535 : 20000.0;
    /* the first stage must keep the audio band of the *PCM* rate */
    if (s > 0) {
      fp = (double)pcm_rate * 0.4535 < 20000.0 ? (double)pcm_rate * 0.4535 : 20000.0;
    }
    cats_dsd__hb_design(&e->hb[s], rate * 2.0, fp, 0);
    delay += (double)(2 * e->hb[s].M + 1) * (double)(ratio >> (s + 1));
    rate *= 2.0;
  }
  e->skip_bits = (size_t)floor(delay + 0.5);
  e->delay_frames = e->skip_bits / ratio + 2;
  for (c = 0; c < channels; c++) {
    cats_dsd_modulator_reset(&e->mod[c]);
    for (s = 0; s < k; s++) {
      size_t cap = (size_t)(2 * e->hb[s].M + 2) + e->chunk * ((size_t)1 << s) + 4;
      e->st[c][s].buf = (double *)calloc(cap, sizeof(double));
      if (!e->st[c][s].buf) {
        cats_dsd_encoder_free(e);
        return NULL;
      }
    }
  }
  e->tmp[0] = (double *)malloc(e->chunk * ratio * sizeof(double));
  e->tmp[1] = (double *)malloc(e->chunk * ratio * sizeof(double));
  e->tmp[2] = channels > 1 ? (double *)malloc(e->chunk * ratio * sizeof(double)) : NULL;
  e->bits = (uint8_t *)malloc(e->chunk * ratio * (channels > 1 ? 2 : 1));
  if (!e->tmp[0] || !e->tmp[1] || (channels > 1 && !e->tmp[2]) || !e->bits) {
    cats_dsd_encoder_free(e);
    return NULL;
  }
  return e;
}

/* n PCM samples of channel ch -> n * ratio samples at the DSD rate, in e->tmp[0] (tmp[1] is swapped with it). */
static inline size_t cats_dsd__interpolate(cats_dsd_encoder *e, unsigned ch, const double *x, size_t n)
{
  size_t cnt = n, i;
  int s;
  for (i = 0; i < n; i++) {
    e->tmp[0][i] = x[i] * e->scale;
  }
  for (s = 0; s < e->stages; s++) {
    const cats_dsd_hb *h = &e->hb[s];
    cats_dsd_interp_state *st = &e->st[ch][s];
    double *a = e->tmp[0], *b = e->tmp[1], *buf = st->buf;
    const size_t M = (size_t)h->M, hist = 2 * M + 1;
    const double hc2 = 2.0 * h->hc;
    /* buf holds the last `hist` inputs (index 0 oldest, zero at the start) followed by the new ones */
    memcpy(buf + hist, a, cnt * sizeof(double));
    memset(a, 0, cnt * sizeof(double));
    cats_dsd__sym(h->hm, h->M, buf + M, cnt, a);
    for (i = 0; i < cnt; i++) {
      b[2 * i] = 2.0 * a[i];
      b[2 * i + 1] = hc2 * buf[hist - M + i];
    }
    memmove(buf, buf + cnt, hist * sizeof(double));
    cnt *= 2;
    e->tmp[0] = b;
    e->tmp[1] = a;
  }
  return cnt;
}

/* Feed n PCM samples (float, +-1 full scale) of channel ch; returns the number
 * of DSD bits (0/1 bytes) written to enc->bits (n * ratio). The caller drops
 * the first cats_dsd_encoder_skip bits of the whole stream. */
static inline size_t cats_dsd_encoder_push(cats_dsd_encoder *e, unsigned ch, const double *x, size_t n)
{
  size_t cnt = cats_dsd__interpolate(e, ch, x, n);
  cats_dsd_modulator_run(&e->mod[ch], e->tmp[0], cnt, e->bits);
  return cnt;
}

/* The same for channels ch and ch + 1; the bits of the second one start at enc->bits + chunk * ratio. */
static inline size_t cats_dsd__encoder_push2(cats_dsd_encoder *e, unsigned ch, double *const *x, size_t n)
{
  cats_dsd_modulator *m[2];
  const double *u[2];
  uint8_t *bits[2];
  double *t;
  size_t cnt;
  cats_dsd__interpolate(e, ch + 1, x[1], n);
  t = e->tmp[0];
  e->tmp[0] = e->tmp[2];
  e->tmp[2] = t;
  cnt = cats_dsd__interpolate(e, ch, x[0], n);
  m[0] = &e->mod[ch];
  m[1] = &e->mod[ch + 1];
  u[0] = e->tmp[0];
  u[1] = e->tmp[2];
  bits[0] = e->bits;
  bits[1] = e->bits + e->chunk * e->ratio;
  cats_dsd__modulate(m, u, bits, 2, cnt);
  return cnt;
}

static inline size_t cats_dsd_encoder_skip(const cats_dsd_encoder *e)
{
  return e->skip_bits;
}

/* ----------------------------------------------------------------- encoding */
static inline unsigned cats_dsd__auto_rate(unsigned pcm_rate, unsigned multiple)
{
  unsigned base, r;
  if (!multiple) {
    multiple = 1;
  }
  if (pcm_rate % 44100u == 0) {
    base = 2822400u;
  } else if (pcm_rate % 48000u == 0) {
    base = 3072000u;
  } else {
    base = 2822400u;
  }
  r = base * multiple;
  if (r % pcm_rate == 0) {
    return r;
  }
  /* off-family rate: smallest power-of-two multiple reaching DSD64 */
  r = pcm_rate;
  while (r < base * multiple && r < 0x40000000u) {
    r <<= 1;
  }
  return r;
}

static inline int cats_dsd__channel_type(unsigned ch)
{
  static const int t[9] = {0, 1, 2, 3, 4, 6, 7, 7, 7};
  return t[ch > 8 ? 8 : ch];
}

/* Place bytes of channel c starting at byte index b into the container payload. */
static inline void cats_dsd__place(uint8_t *data, int container, unsigned ch, unsigned c, uint64_t b, uint8_t v)
{
  if (container == CATS_DSD_CONTAINER_DSF) {
    data[((size_t)(b / CATS_DSD_BLOCK) * ch + c) * CATS_DSD_BLOCK + (size_t)(b % CATS_DSD_BLOCK)] = v;
  } else {
    data[(size_t)b * ch + c] = v;
  }
}

/* Append n bits (0/1 bytes) to channel c of the container, up to `total` bits; *pos bits are there already and *acc
 * holds those of an unfinished byte. */
static inline void cats_dsd__put_bits(uint8_t *data, int container, unsigned ch, unsigned c, const uint8_t *bits,
    size_t n, uint64_t total, uint64_t *pos, uint8_t *acc)
{
  const int lsb = container == CATS_DSD_CONTAINER_DSF;
  const uint64_t mul = lsb ? 0x0102040810204080ULL : 0x8040201008040201ULL;   /* gathers eight 0/1 bytes */
  uint64_t ob = *pos;
  size_t i = 0;
  if (n > total - ob) {
    n = (size_t)(total - ob);
  }
  while (i < n) {
    if (!(ob & 7u) && n - i >= 8) {
      const uint8_t *p = bits + i;
      uint64_t v = (uint64_t)p[0] | (uint64_t)p[1] << 8 | (uint64_t)p[2] << 16 | (uint64_t)p[3] << 24 |
                   (uint64_t)p[4] << 32 | (uint64_t)p[5] << 40 | (uint64_t)p[6] << 48 | (uint64_t)p[7] << 56;
      cats_dsd__place(data, container, ch, c, ob >> 3, (uint8_t)((v * mul) >> 56));
      ob += 8;
      i += 8;
      continue;
    }
    *acc = (uint8_t)(*acc | (bits[i++] << (lsb ? ob & 7u : 7u - (ob & 7u))));
    if ((ob++ & 7u) == 7u) {
      cats_dsd__place(data, container, ch, c, (ob - 1) >> 3, *acc);
      *acc = 0;
    }
  }
  *pos = ob;
}

static inline int cats_dsd_audio_encode_ex(const cats_audio *in, const cats_dsd_params *prm, uint8_t **out,
    size_t *out_n)
{
  cats_dsd_params p;
  cats_dsd_encoder *e;
  unsigned ch, c, rate;
  uint64_t bits_total, bytes_ch, bytes_alloc;
  size_t hdr, payload, total, frames, chunk, i;
  uint8_t *file, *data;
  double *x[CATS_DSD_MAX_CHANNELS];
  uint64_t out_bit[CATS_DSD_MAX_CHANNELS];     /* bits emitted so far (after skip) */
  uint8_t acc[CATS_DSD_MAX_CHANNELS];
  size_t flush;
  int lsb;
  if (!in || !out || !out_n || !in->pcm) {
    return CATS_ERR_ARG;
  }
  *out = NULL;
  *out_n = 0;
  memset(&p, 0, sizeof p);
  if (prm) {
    p = *prm;
  }
  ch = in->channels;
  frames = in->frames;
  if (ch < 1 || ch > CATS_DSD_MAX_CHANNELS || !in->sample_rate || in->bits < 8 || in->bits > 32 || !frames) {
    return CATS_ERR_ARG;
  }
  rate = p.dsd_rate ? p.dsd_rate : cats_dsd__auto_rate(in->sample_rate, p.multiple);
  e = cats_dsd_encoder_new(ch, in->sample_rate, rate, p.scale);
  if (!e) {
    return CATS_ERR_ARG;
  }
  lsb = p.container == CATS_DSD_CONTAINER_DSF;
  bits_total = (uint64_t)frames * e->ratio;
  bytes_ch = (bits_total + 7u) / 8u;
  if (lsb) {
    bytes_alloc = (bytes_ch + CATS_DSD_BLOCK - 1u) / CATS_DSD_BLOCK * CATS_DSD_BLOCK;
  } else {
    bytes_alloc = bytes_ch;
  }
  if (bytes_alloc * ch > ((uint64_t)1 << 33)) {
    cats_dsd_encoder_free(e);
    return CATS_ERR_UNSUPPORTED;
  }
  hdr = lsb ? 92u : 192u + 4u * ch;   /* DFF: upper bound, exact size set below */
  payload = (size_t)(bytes_alloc * ch);
  total = hdr + payload + 16;
  file = (uint8_t *)calloc(1, total);
  chunk = e->chunk;
  for (c = 0; c < ch; c++) {
    x[c] = (double *)malloc(chunk * sizeof(double));
    out_bit[c] = 0;
    acc[c] = 0;
  }
  flush = e->delay_frames;
  {
    int bad = !file;
    for (c = 0; c < ch; c++) {
      bad |= !x[c];
    }
    if (bad) {
      for (c = 0; c < ch; c++) {
        free(x[c]);
      }
      free(file);
      cats_dsd_encoder_free(e);
      return CATS_ERR_NOMEM;
    }
  }
  /* container header; data pointer follows */
  if (lsb) {
    size_t fmt = 28;
    memcpy(file, "DSD ", 4);
    cats_dsd__put_le64(file + 4, 28);
    cats_dsd__put_le64(file + 12, (uint64_t)hdr + payload);
    cats_dsd__put_le64(file + 20, 0);
    memcpy(file + fmt, "fmt ", 4);
    cats_dsd__put_le64(file + fmt + 4, 52);
    cats_dsd__put_le32(file + fmt + 12, 1);
    cats_dsd__put_le32(file + fmt + 16, 0);
    cats_dsd__put_le32(file + fmt + 20, (uint32_t)cats_dsd__channel_type(ch));
    cats_dsd__put_le32(file + fmt + 24, ch);
    cats_dsd__put_le32(file + fmt + 28, rate);
    cats_dsd__put_le32(file + fmt + 32, 1);                 /* LSB first */
    cats_dsd__put_le64(file + fmt + 36, bits_total);
    cats_dsd__put_le32(file + fmt + 44, CATS_DSD_BLOCK);
    cats_dsd__put_le32(file + fmt + 48, 0);
    memcpy(file + 80, "data", 4);
    cats_dsd__put_le64(file + 84, 12 + payload);
    data = file + 92;
    hdr = 92;
  } else {
    size_t p0 = 0, prop_size, chnl_size;
    uint8_t *q = file;
    chnl_size = 2 + 4 * (size_t)ch;
    prop_size = 4 + (12 + 4) + (12 + chnl_size + (chnl_size & 1u)) + (12 + 4 + 15 + 1);
    memcpy(q, "FRM8", 4);
    q += 12;
    memcpy(q, "DSD ", 4);
    q += 4;
    memcpy(q, "FVER", 4);
    cats_dsd__put_be64(q + 4, 4);
    cats_dsd__put_be32(q + 12, 0x01050000u);
    q += 16;
    memcpy(q, "PROP", 4);
    cats_dsd__put_be64(q + 4, prop_size);
    memcpy(q + 12, "SND ", 4);
    q += 16;
    memcpy(q, "FS  ", 4);
    cats_dsd__put_be64(q + 4, 4);
    cats_dsd__put_be32(q + 12, rate);
    q += 16;
    memcpy(q, "CHNL", 4);
    cats_dsd__put_be64(q + 4, chnl_size);
    cats_dsd__put_be16(q + 12, ch);
    for (c = 0; c < ch; c++) {
      static const char *const st[2] = {"SLFT", "SRGT"};
      static const char *const mc[8] = {"MLFT", "MRGT", "C   ", "LFE ", "LS  ", "RS  ", "C006", "C007"};
      const char *id = ch == 1 ? "C   " : (ch == 2 ? st[c] : mc[c]);
      memcpy(q + 14 + 4 * c, id, 4);
    }
    q += 12 + chnl_size + (chnl_size & 1u);
    memcpy(q, "CMPR", 4);
    cats_dsd__put_be64(q + 4, 4 + 15);
    memcpy(q + 12, "DSD ", 4);
    q[16] = 14;
    memcpy(q + 17, "not compressed", 14);
    q += 12 + 4 + 15 + 1;
    memcpy(q, "DSD ", 4);
    cats_dsd__put_be64(q + 4, (uint64_t)bytes_ch * ch);
    q += 12;
    data = q;
    hdr = (size_t)(q - file);
    payload += payload & 1u;                      /* DSDIFF chunks are even-padded */
    p0 = hdr - 12 + payload;
    cats_dsd__put_be64(file + 4, p0);
  }
  /* silence-fill so a padded tail stays idle */
  {
    uint8_t idle = lsb ? cats_dsd__brev(CATS_DSD_SILENCE) : CATS_DSD_SILENCE;
    memset(data, idle, (size_t)(bytes_alloc * ch));
  }
  {
    uint64_t emitted_bits = 0;   /* per channel, counting from the aligned start */
    size_t src_frame = 0;
    const int shift = (int)in->bits - 1;
    const double inv = 1.0 / (double)(1ULL << shift);
    uint64_t seen = 0;           /* bits produced including the skipped head */
    while (emitted_bits < bits_total) {
      size_t n = chunk, got;
      for (c = 0; c < ch; c++) {
        for (i = 0; i < n; i++) {
          size_t fi = src_frame + i;
          x[c][i] = fi < frames ? (double)in->pcm[fi * ch + c] * inv : 0.0;
        }
      }
      src_frame += n;
      if (src_frame > frames + flush + chunk + 4) {
        break;
      }
      for (c = 0; c < ch; c += c + 1 < ch ? 2 : 1) {
        const unsigned pair = c + 1 < ch ? 2 : 1;
        unsigned k;
        size_t drop;
        got = pair == 2 ? cats_dsd__encoder_push2(e, c, x + c, n) : cats_dsd_encoder_push(e, c, x[c], n);
        drop = seen >= e->skip_bits ? 0 : (size_t)(e->skip_bits - seen);
        if (drop > got) {
          drop = got;
        }
        for (k = 0; k < pair; k++) {
          cats_dsd__put_bits(data, p.container, ch, c + k, e->bits + k * (e->chunk * e->ratio) + drop, got - drop,
                             bits_total, &out_bit[c + k], &acc[c + k]);
        }
      }
      seen += n * e->ratio;
      emitted_bits = out_bit[0];
    }
    /* final partial byte: pad with the idle pattern's remaining bits */
    for (c = 0; c < ch; c++) {
      uint64_t ob = out_bit[c];
      if (ob & 7u) {
        uint8_t idle = lsb ? cats_dsd__brev(CATS_DSD_SILENCE) : CATS_DSD_SILENCE;
        uint8_t keep = lsb ? (uint8_t)((1u << (ob & 7u)) - 1u) : (uint8_t)(0xFFu << (8u - (ob & 7u)));
        cats_dsd__place(data, p.container, ch, c, ob >> 3, (uint8_t)(acc[c] | (idle & (uint8_t)~keep)));
      }
    }
  }
  for (c = 0; c < ch; c++) {
    free(x[c]);
  }
  cats_dsd_encoder_free(e);
  *out = file;
  *out_n = hdr + payload;
  return CATS_OK;
}

static inline int cats_dsd_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_dsd_params p;
  memset(&p, 0, sizeof p);
  p.container = CATS_DSD_CONTAINER_DSF;
  if (opt && opt->bitrate > 0 && opt->bitrate <= 16 && !(opt->bitrate & (opt->bitrate - 1))) {
    p.multiple = (unsigned)opt->bitrate;
  }
  return cats_dsd_audio_encode_ex(in, &p, out, out_n);
}

static inline int cats_dsd_dff_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out,
    size_t *out_n)
{
  cats_dsd_params p;
  memset(&p, 0, sizeof p);
  p.container = CATS_DSD_CONTAINER_DFF;
  if (opt && opt->bitrate > 0 && opt->bitrate <= 16 && !(opt->bitrate & (opt->bitrate - 1))) {
    p.multiple = (unsigned)opt->bitrate;
  }
  return cats_dsd_audio_encode_ex(in, &p, out, out_n);
}

/* ---------------------------------------------------------------------- DoP */
/* Pack channel-interleaved-free DSD bytes (MSB = oldest bit, one array per
 * channel) into DoP 24-bit words: marker 0x05/0xFA alternating, two DSD bytes
 * per word. *phase carries the marker toggle between calls. Returns frames. */
static inline size_t cats_dsd_dop_pack(const uint8_t *const *dsd, unsigned channels, size_t bytes_per_ch,
    int32_t *out, int *phase)
{
  size_t frames = bytes_per_ch / 2, f;
  unsigned c;
  int ph = phase ? *phase : 0;
  for (f = 0; f < frames; f++) {
    int32_t marker = ph ? 0xFA : 0x05;
    ph ^= 1;
    for (c = 0; c < channels; c++) {
      out[f * channels + c] = (marker << 16) | ((int32_t)dsd[c][2 * f] << 8) | dsd[c][2 * f + 1];
    }
  }
  if (phase) {
    *phase = ph;
  }
  return frames;
}

/* DoP frames of a DSD file: 16 DSD bits per channel each, to be sent at dsd_rate / 16 frames per second. */
static inline uint64_t cats_dsd_dop_frames(const cats_dsd_info *in)
{
  return in->samples / 16u + (in->samples % 16u != 0);
}

/* DoP words (24 significant bits, interleaved) of `frames` frames from frame `first`. *phase keeps the 0x05 / 0xFA
 * alternation going from call to call, also across seeks. idle != 0 sends the DSD idle pattern instead of the file
 * (mute). Returns the frames written, 0 at the end. The words must reach the converter bit for bit. */
static inline size_t cats_dsd_dop_read(const uint8_t *src, const cats_dsd_info *in, uint64_t first, size_t frames,
    int idle, int32_t *out, int *phase)
{
  uint8_t buf[CATS_DSD_MAX_CHANNELS][512];
  const uint8_t *p[CATS_DSD_MAX_CHANNELS];
  const uint64_t total = cats_dsd_dop_frames(in);
  size_t done = 0, k;
  unsigned c;
  if (first >= total) {
    return 0;
  }
  if (frames > total - first) {
    frames = (size_t)(total - first);
  }
  while (done < frames) {
    k = frames - done < 256u ? frames - done : 256u;
    for (c = 0; c < in->channels; c++) {
      if (idle) {
        memset(buf[c], CATS_DSD_SILENCE, k * 2u);
      } else {
        cats_dsd_bytes(src, in, c, (first + done) * 2u, k * 2u, buf[c]);
      }
      p[c] = buf[c];
    }
    cats_dsd_dop_pack(p, in->channels, k * 2u, out + done * in->channels, phase);
    done += k;
  }
  return done;
}

#ifdef __cplusplus
}
#endif
#endif /* CATS_DSD_H */
