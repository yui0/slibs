/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats_vorbis.h - standalone Ogg Vorbis I decoder and encoder, C99/C++11.
 * Original implementation from the published Xiph.Org Vorbis I specification.
 * No libvorbis, libogg, codec SDK, dynamic loader or subprocess dependency.
 * Include this header directly and link the C standard library plus libm.
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_vorbis_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	uint8_t *out; size_t out_size;
 *	if (cats_vorbis_audio_encode(&au, NULL, &out, &out_size) == CATS_OK) {   // options may be NULL
 *		... out[0..out_size) ...
 *		cats_free(out);
 *	}
 *	cats_audio_free(&au);
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_vorbis_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_vorbis_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 * Encoder quality 0-10, default 5. For 16-bit playback see
 * cats_vorbis_decode_s16_ogg and cats_vorbis_stream_read_s16_bytes.
 */
#ifndef CATS_VORBIS_H
#define CATS_VORBIS_H
#ifndef CATS_VORBIS_PCM_BITS
#define CATS_VORBIS_PCM_BITS 24   /* significant bits of the int32 PCM this decoder returns: 24, or 32 for full-scale int32 */
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Interleaved PCM input, scalar_samples counts ALL channel values. Positive
 * sample count divisible by channels. f32: finite [-1,1]; s16: full signed
 * range. Output is lossy Vorbis I with exact sample count and no resampling.
 * sample_rate: 1..384000 Hz; channels: 1..8; quality: integer 0..10.
 * block_size: 0 selects 2048; otherwise a power of two in 64..8192.
 * serial: 0 selects deterministic 0x43415453; nonzero sets the Ogg serial.
 * One block size throughout a stream; no automatic transient block switching,
 * psychoacoustic masking model or target bitrate. The v1418 opt-in encoder
 * adds adaptive stereo coupling; native decoding is documented below.
 *
 * Canonical WAVE input channel order (reordered internally for Vorbis):
 * 1 FC; 2 FL FR; 3 FL FR FC; 4 FL FR BL BR (quad);
 * 5 FL FR FC BL BR; 6 FL FR FC LFE BL BR;
 * 7 FL FR FC LFE BC SL SR; 8 FL FR FC LFE BL BR SL SR.
 * F=front, B=back, S=side; C=center. No arbitrary speaker-mask parameter.
 */
typedef struct {
  unsigned sample_rate, channels, quality, block_size;
  uint32_t serial;
} cats_vorbis_config;
/* packets includes the first overlap-priming audio packet, excludes3headers.
 * pages includes all Ogg pages. samples is source PCM frames per channel.
 * nonzero_coefficients counts quantized spectral values, including priming
 * and flushing packets. zero_partitions counts skipped32-bin partitions of
 * active channels; a wholly silent channel has no residue partitions.
 * bytes is the whole returned Ogg size; block_size is the effective size. */
typedef struct {
  size_t packets, pages, bytes, samples, nonzero_coefficients, zero_partitions;
  unsigned block_size;
} cats_vorbis_stats;
/* Return0success,-1invalidinput,-2allocation/codingfailure. Required output
 * pointers must be non-null; stats is optional. All outputs remain untouched
 * on failure. On success caller frees the output with free(). The input is
 * unchanged. Complete input/output buffers remain in memory during encoding.
 * No global mutable state, so independent calls may run concurrently. */

/* Original Ogg page writer for Vorbis I, based on the Xiph framing spec.
 * One complete packet per page, or multiple continuation pages for a large
 * packet. Exact multiples of 255 bytes receive the required zero final lace.
 * All packet data is copied; the caller keeps ownership of packet. */
typedef struct {
  uint8_t *p;
  size_t n, cap;
  int bad;
} cats_vorbis__buffer;

static inline void cats_vorbis__append(cats_vorbis__buffer *b,
                                       const void *src, size_t n)
{
  size_t need, cap;
  uint8_t *p;
  if (b->bad || !n) return;
  if (n > SIZE_MAX - b->n) {
    b->bad = 1;
    return;
  }
  need = b->n + n;
  if (need > b->cap) {
    cap = b->cap ? b->cap : 512;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
        cap = need;
        break;
      }
      cap *= 2;
    }
    p = (uint8_t*)realloc(b->p, cap);
    if (!p) {
      b->bad = 1;
      return;
    }
    b->p = p;
    b->cap = cap;
  }
  memcpy(b->p + b->n, src, n);
  b->n = need;
}

static inline void cats_vorbis__write_le(uint8_t *p, uint64_t v, unsigned n)
{
  unsigned i;
  for (i = 0; i < n; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static inline uint32_t cats_vorbis__ogg_crc(const uint8_t *p, size_t n)
{
  uint32_t crc = 0;
  size_t i;
  unsigned bit;
  for (i = 0; i < n; i++) {
    crc ^= (uint32_t)p[i] << 24;
    for (bit = 0; bit < 8; bit++)
      crc = (crc << 1) ^ ((crc & UINT32_C(0x80000000)) ? UINT32_C(0x04c11db7) : 0);
  }
  return crc;
}

/* Ogg flags are supplied as booleans. Header packets use granule 0 on every
 * header-only page. Audio continuation pages without a completed packet use
 * granule -1; the completing page uses the packet's end PCM sample position.
 * For fixed-size Vorbis windows, first audio packet has granule 0 and primes
 * the overlap; subsequent packet granules advance by half the window size.
 * Set EOS on the last packet and its granule to the exact source frame count.
 * Page sequence wraps modulo 2^32 as an unsigned Ogg field. */
static int cats_vorbis__ogg_packet(cats_vorbis__buffer *out,
                                   const uint8_t *packet, size_t bytes, uint32_t serial, uint32_t *sequence,
                                   uint64_t granule, unsigned bos, unsigned eos, unsigned is_header)
{
  size_t at = 0;
  unsigned continued = 0;
  if (!out || !sequence || (!packet && bytes)) return -1;
  if (out->bad) return -2;
  for (;;) {
    uint8_t header[27 + 255] = {0};
    size_t left = bytes - at, whole = left / 255, body, start = out->n;
    unsigned full = whole >= 255 ? 255 : (unsigned)whole;
    unsigned finish = whole < 255, count = full, i;
    uint32_t crc;
    body = (size_t)full * 255;
    memcpy(header, "OggS", 4);
    header[5] = (uint8_t)((continued ? 1 : 0) | (!continued && bos ? 2 : 0) | (finish && eos ? 4 : 0));
    cats_vorbis__write_le(header + 6, is_header ? 0 : finish ? granule : UINT64_MAX, 8);
    cats_vorbis__write_le(header + 14, serial, 4);
    cats_vorbis__write_le(header + 18, *sequence, 4);
    for (i = 0; i < full; i++) header[27 + i] = 255;
    if (finish) {
      header[27 + count++] = (uint8_t)(left - body);
      body = left;
    }
    header[26] = (uint8_t)count;
    cats_vorbis__append(out, header, 27 + count);
    if (body) cats_vorbis__append(out, packet + at, body);
    if (out->bad) return -2;
    crc = cats_vorbis__ogg_crc(out->p + start, out->n - start);
    cats_vorbis__write_le(out->p + start + 22, crc, 4);
    ++*sequence;
    at += body;
    if (finish) return 0;
    continued = 1;
  }
}

/* Original Vorbis I syntax writer from the Xiph.Org specification.
 * Requires cats_vorbis__buffer and cats_vorbis__append from the Ogg fragment.
 * Book 0: binary partition classification; book 1: signed scalar residue;
 * book 2: floor1 prediction residual, 256 fixed-length codewords.
 * All Huffman trees are complete. Book order has nondecreasing lengths.
 */
typedef struct {
  cats_vorbis__buffer b;
  unsigned used;
} cats_vorbis__writer;

static inline void cats_vorbis__bits(cats_vorbis__writer *w, uint32_t value, unsigned count)
{
  while (count && !w->b.bad) {
    unsigned take, mask;
    if (!w->used) {
      static const uint8_t zero = 0;
      cats_vorbis__append(&w->b, &zero, 1);
      if (w->b.bad) return;
    }
    take = 8 - w->used;
    if (take > count) take = count;
    mask = (1u << take) -1u;
    w->b.p[w->b.n - 1] |= (uint8_t)((value & mask) << w->used);
    value >>= take;
    count -= take;
    w->used = (w->used + take) & 7u;
  }
}

static inline void cats_vorbis__reset(cats_vorbis__writer *w)
{
  w->b.n = 0;
  w->used = 0;
}

static inline unsigned cats_vorbis__ilog(unsigned value)
{
  unsigned n = 0;
  while (value) {
    value >>= 1;
    ++n;
  }
  return n;
}

static inline uint32_t cats_vorbis__reverse(uint32_t value, unsigned count)
{
  uint32_t result = 0;
  while (count--) {
    result = (result << 1) | (value & 1u);
    value >>= 1;
  }
  return result;
}

static inline void cats_vorbis__magic(cats_vorbis__writer *w, unsigned type)
{
  static const uint8_t signature[6] = {'v', 'o', 'r', 'b', 'i', 's'};
  unsigned i;
  cats_vorbis__bits(w, type, 8);
  for (i = 0; i < 6; i++) cats_vorbis__bits(w, signature[i], 8);
}

static inline void cats_vorbis__identification_ex(cats_vorbis__writer *w,
    unsigned rate, unsigned channels, unsigned short_log, unsigned long_log)
{
  cats_vorbis__reset(w);
  cats_vorbis__magic(w, 1);
  cats_vorbis__bits(w, 0, 32); /* Vorbis I version */
  cats_vorbis__bits(w, channels, 8);
  cats_vorbis__bits(w, rate, 32);
  cats_vorbis__bits(w, 0, 32); /* unspecified VBR maximum */
  cats_vorbis__bits(w, 0, 32); /* unspecified nominal bitrate */
  cats_vorbis__bits(w, 0, 32); /* unspecified minimum */
  cats_vorbis__bits(w, short_log, 4);
  cats_vorbis__bits(w, long_log, 4);
  cats_vorbis__bits(w, 1, 1);
}

static inline void cats_vorbis__identification(cats_vorbis__writer *w, unsigned rate, unsigned channels, unsigned block_log)
{
  cats_vorbis__identification_ex(w, rate, channels, block_log, block_log);
}

static inline void cats_vorbis__comment(cats_vorbis__writer *w)
{
  static const char vendor[] = "cats Vorbis v1390";
  size_t i;
  cats_vorbis__reset(w);
  cats_vorbis__magic(w, 3);
  cats_vorbis__bits(w, (uint32_t)(sizeof(vendor) -1), 32);
  for (i = 0; i < sizeof(vendor) -1; i++) cats_vorbis__bits(w, (uint8_t)vendor[i], 8);
  cats_vorbis__bits(w, 0, 32); /* no user comments */
  cats_vorbis__bits(w, 1, 1);
}

static inline unsigned cats_vorbis__scalar_length(unsigned magnitude)
{
  if (!magnitude) return 1;
  if (magnitude >= 128) return 16;
  return 2 * cats_vorbis__ilog(magnitude) +1;
}

/* Signed coefficient order: 0,+1,-1,+2,-2,...,+255,-255.
 * Lengths: zero=1; magnitudes 1..127 use 2*ilog(magnitude)+1;
 * magnitudes 128..255 use 16. The Kraft sum is exactly one.
 * Prefix assignment is in entry order, as required by Vorbis. */
static inline void cats_vorbis__scalar(cats_vorbis__writer *w, int value)
{
  unsigned magnitude, group, length, code, offset;
  if (value < -255 || value > 255) {
    w->b.bad = 1;
    return;
  }
  magnitude = (unsigned)(value < 0 ? -value : value);
  if (!magnitude) {
    cats_vorbis__bits(w, 0, 1);
    return;
  }
  group = cats_vorbis__ilog(magnitude);
  length = cats_vorbis__scalar_length(magnitude);
  offset = 2 * (magnitude - (1u << (group - 1))) + (value < 0);
  code = group == 8 ? 65280u : ((1u << group) -1u) << (group + 1);
  cats_vorbis__bits(w, cats_vorbis__reverse(code + offset, length), length);
}

static inline void cats_vorbis__floor_value(cats_vorbis__writer *w, unsigned value)
{
  if (value > 255) {
    w->b.bad = 1;
    return;
  }
  cats_vorbis__bits(w, cats_vorbis__reverse(value, 8), 8);
}

static inline void cats_vorbis__class(cats_vorbis__writer *w, unsigned nonzero)
{
  cats_vorbis__bits(w, nonzero != 0, 1);
}

/* Floor values[0/1] are absolute endpoints. The remaining 15 entries are
 * wrapped prediction differences in BFS X order, not absolute amplitudes. */
static inline void cats_vorbis__floor_packet(cats_vorbis__writer *w,
    unsigned present, const uint8_t values[17])
{
  unsigned i;
  cats_vorbis__bits(w, present != 0, 1);
  if (!present) return;
  cats_vorbis__bits(w, values[0], 8);
  cats_vorbis__bits(w, values[1], 8);
  for (i = 2; i < 17; i++) cats_vorbis__floor_value(w, values[i]);
}

/* A stream-specific scalar residue book, with positive pseudocounts so all
 * existing quantizer values remain representable. Prefix assignment follows
 * Vorbis entry order (not length-sorted canonical Huffman). */
typedef struct {
  uint8_t length[511];
  uint32_t code[511];
} cats_vorbis__encbook;
static inline unsigned cats_vorbis__scalar_entry(int v)
{
  return v > 0 ? (unsigned)(2 * v - 1) : (unsigned)(-2 * v);
}
static int cats_vorbis__train_book(const uint64_t hist[511], cats_vorbis__encbook *b)
{
  uint64_t weight[1021];
  int parent[1021];
  unsigned i, j;
  uint8_t available[33] = {0};
  uint32_t prefix[33] = {0};
  for (i = 0; i < 511; i++)weight[i] = hist[i] + 1;
  for (i = 0; i < 1021; i++)parent[i] = -1;
  for (i = 511; i < 1021; i++) {
    int a = -1, c = -1;
    for (j = 0; j < i; j++)if (parent[j] < 0) {
        if (a < 0 || weight[j] < weight[a]) {
          c = a;
          a = (int)j;
        } else if (c < 0 || weight[j] < weight[c])c = (int)j;
      }
    if (a < 0 || c < 0 || weight[a] > UINT64_MAX - weight[c])return -1;
    weight[i] = weight[a] + weight[c];
    parent[a] = parent[c] = (int)i;
  }
  available[0] = 1;
  for (i = 0; i < 511; i++) {
    unsigned n = 0, k = i, depth;
    uint32_t code;
    while (parent[k] >= 0) {
      n++;
      k = (unsigned)parent[k];
    }
    if (!n || n > 32)return -1;
    b->length[i] = (uint8_t)n;
    depth = n;
    while (depth && !available[depth])depth--;
    if (!available[depth])return -1;
    code = prefix[depth];
    available[depth] = 0;
    while (depth < n) {
      code <<= 1;
      depth++;
      prefix[depth] = code | 1u;
      available[depth] = 1;
    }
    b->code[i] = cats_vorbis__reverse(code, n);
  }
  return 0;
}
static inline void cats_vorbis__scalar_ex(cats_vorbis__writer *w, int v, const cats_vorbis__encbook *b, uint64_t *hist)
{
  unsigned e;
  if (v < -255 || v > 255) {
    w->b.bad = 1;
    return;
  }
  e = cats_vorbis__scalar_entry(v);
  if (hist && hist[e] < (UINT64_C(1) << 40))hist[e]++;
  if (b)cats_vorbis__bits(w, b->code[e], b->length[e]);
  else cats_vorbis__scalar(w, v);
}

static inline void cats_vorbis__book_ex(cats_vorbis__writer *w, unsigned book, const cats_vorbis__encbook *trained)
{
  unsigned i, entries = book == 0 ? 2 : book == 1 ? 511 : 256;
  cats_vorbis__bits(w, UINT32_C(0x564342), 24);
  cats_vorbis__bits(w, 1, 16); /* one scalar per vector */
  cats_vorbis__bits(w, entries, 24);
  cats_vorbis__bits(w, 0, 1); /* unordered length encoding */
  cats_vorbis__bits(w, 0, 1); /* every entry used */
  for (i = 0; i < entries; i++) {
    unsigned length = book == 0 ? 1 : book == 2 ? 8 : trained ? trained->length[i] : cats_vorbis__scalar_length((i + 1) / 2);
    cats_vorbis__bits(w, length - 1, 5);
  }
  /* With dimension1, lookup1 lists every scalar explicitly just as lookup2
   * would; use lookup1 because FFmpeg's native decoder rejects lookup2. */
  cats_vorbis__bits(w, book == 1 ? 1 : 0, 4);
  if (book == 1) {
    /* Vorbis float32_unpack = signed_mantissa * 2^(exponent-788).
     * These represent exactly -255 and 1; they are not IEEE floats. */
    cats_vorbis__bits(w, UINT32_C(0xe28000ff), 32);
    cats_vorbis__bits(w, UINT32_C(0x62800001), 32);
    cats_vorbis__bits(w, 8, 4); /* nine-bit multiplicands */
    cats_vorbis__bits(w, 0, 1); /* no cumulative sequence */
    for (i = 0; i < entries; i++) {
      int value = i & 1 ? (int)((i + 1) / 2) : -(int)(i / 2);
      cats_vorbis__bits(w, (uint32_t)(value + 255), 9);
    }
  }
}

static inline void cats_vorbis__book(cats_vorbis__writer *w, unsigned book)
{
  cats_vorbis__book_ex(w, book, NULL);
}

static inline void cats_vorbis__setup_ex(cats_vorbis__writer *w, unsigned block_log, unsigned coupled, const cats_vorbis__encbook *trained)
{
  static const unsigned fraction[15] = {8, 4, 12, 2, 6, 10, 14, 1, 3, 5, 7, 9, 11, 13, 15};
  unsigned i, half = 1u << (block_log - 1);
  cats_vorbis__reset(w);
  cats_vorbis__magic(w, 5);
  cats_vorbis__bits(w, 2, 8); /* three codebooks */
  for (i = 0; i < 3; i++) cats_vorbis__book_ex(w, i, trained);
  cats_vorbis__bits(w, 0, 6);
  cats_vorbis__bits(w, 0, 16); /* one time placeholder */
  cats_vorbis__bits(w, 0, 6);
  cats_vorbis__bits(w, 1, 16); /* one floor, type1 */
  cats_vorbis__bits(w, 5, 5); /* five partitions, three points each */
  for (i = 0; i < 5; i++) cats_vorbis__bits(w, 0, 4); /* same class */
  cats_vorbis__bits(w, 2, 3); /* class dimensions3 */
  cats_vorbis__bits(w, 0, 2); /* no masterbook or subclasses */
  cats_vorbis__bits(w, 3, 8); /* subclass book2 (wire value plus1) */
  cats_vorbis__bits(w, 0, 2); /* multiplier1 */
  cats_vorbis__bits(w, block_log - 1, 4);
  for (i = 0; i < 15; i++) cats_vorbis__bits(w, half * fraction[i] / 16, block_log - 1);
  cats_vorbis__bits(w, 0, 6);
  cats_vorbis__bits(w, 1, 16); /* one residue, type1 */
  cats_vorbis__bits(w, 0, 24);
  cats_vorbis__bits(w, half, 24);
  cats_vorbis__bits(w, 31, 24); /* partition_size32 */
  cats_vorbis__bits(w, 1, 6); /* two classifications */
  cats_vorbis__bits(w, 0, 8); /* classbook0 */
  cats_vorbis__bits(w, 0, 3);
  cats_vorbis__bits(w, 0, 1); /* class0 no passes */
  cats_vorbis__bits(w, 1, 3);
  cats_vorbis__bits(w, 0, 1); /* class1 pass0 only */
  cats_vorbis__bits(w, 1, 8); /* residue scalar book1 */
  cats_vorbis__bits(w, coupled, 6); /* one or two mappings */
  for (i = 0; i <= coupled; i++) {
    cats_vorbis__bits(w, 0, 16); /* mapping type0 */
    cats_vorbis__bits(w, 0, 1); /* one submap */
    cats_vorbis__bits(w, i, 1); /* optional magnitude/angle pair */
    if (i) {
      cats_vorbis__bits(w, 0, 8); /* one coupling step */
      cats_vorbis__bits(w, 0, 1);
      cats_vorbis__bits(w, 1, 1);
    }
    cats_vorbis__bits(w, 0, 2); /* reserved */
    cats_vorbis__bits(w, 0, 8);
    cats_vorbis__bits(w, 0, 8);
    cats_vorbis__bits(w, 0, 8);
  }
  cats_vorbis__bits(w, coupled, 6);
  for (i = 0; i <= coupled; i++) {
    cats_vorbis__bits(w, 0, 1); /* short/equal-size mode; no window flags */
    cats_vorbis__bits(w, 0, 16);
    cats_vorbis__bits(w, 0, 16);
    cats_vorbis__bits(w, i, 8);
  }
  cats_vorbis__bits(w, 1, 1);
}

static inline void cats_vorbis__setup(cats_vorbis__writer *w, unsigned block_log)
{
  cats_vorbis__setup_ex(w, block_log, 0, NULL);
}

/* v1418: two independent block-size configurations (floors/residues),
 * and optional coupled mappings for each size. */
static inline void cats_vorbis__setup_floor(cats_vorbis__writer *w, unsigned block_log)
{
  static const unsigned fraction[15] = {8, 4, 12, 2, 6, 10, 14, 1, 3, 5, 7, 9, 11, 13, 15};
  unsigned i, half = 1u << (block_log - 1);
  cats_vorbis__bits(w, 1, 16); /* floor type1 */
  cats_vorbis__bits(w, 5, 5); /* five partitions, three points each */
  for (i = 0; i < 5; i++) cats_vorbis__bits(w, 0, 4); /* same class */
  cats_vorbis__bits(w, 2, 3); /* class dimensions3 */
  cats_vorbis__bits(w, 0, 2); /* no masterbook or subclasses */
  cats_vorbis__bits(w, 3, 8); /* subclass book2 (wire value plus1) */
  cats_vorbis__bits(w, 0, 2); /* multiplier1 */
  cats_vorbis__bits(w, block_log - 1, 4);
  for (i = 0; i < 15; i++) cats_vorbis__bits(w, half * fraction[i] / 16, block_log - 1);
}
static inline void cats_vorbis__setup_residue(cats_vorbis__writer *w, unsigned half)
{
  cats_vorbis__bits(w, 1, 16); /* residue type1 */
  cats_vorbis__bits(w, 0, 24);
  cats_vorbis__bits(w, half, 24);
  cats_vorbis__bits(w, 31, 24); /* partition_size32 */
  cats_vorbis__bits(w, 1, 6); /* two classifications */
  cats_vorbis__bits(w, 0, 8); /* classbook0 */
  cats_vorbis__bits(w, 0, 3);
  cats_vorbis__bits(w, 0, 1); /* class0 no passes */
  cats_vorbis__bits(w, 1, 3);
  cats_vorbis__bits(w, 0, 1); /* class1 pass0 only */
  cats_vorbis__bits(w, 1, 8); /* residue scalar book1 */
}
static inline void cats_vorbis__setup_windows(cats_vorbis__writer *w, unsigned short_log, unsigned long_log, unsigned coupled, const cats_vorbis__encbook *trained)
{
  unsigned i, step = coupled + 1, count = 2 * step;
  cats_vorbis__reset(w);
  cats_vorbis__magic(w, 5);
  cats_vorbis__bits(w, 2, 8);
  for (i = 0; i < 3; i++)cats_vorbis__book_ex(w, i, trained);
  cats_vorbis__bits(w, 0, 6);
  cats_vorbis__bits(w, 0, 16);
  cats_vorbis__bits(w, 1, 6);
  cats_vorbis__setup_floor(w, short_log);
  cats_vorbis__setup_floor(w, long_log);
  cats_vorbis__bits(w, 1, 6);
  cats_vorbis__setup_residue(w, 1u << (short_log - 1));
  cats_vorbis__setup_residue(w, 1u << (long_log - 1));
  cats_vorbis__bits(w, count - 1, 6);
  for (i = 0; i < count; i++) {
    unsigned c = i % step, block = i / step;
    cats_vorbis__bits(w, 0, 16);
    cats_vorbis__bits(w, 0, 1);
    cats_vorbis__bits(w, c, 1);
    if (c) {
      cats_vorbis__bits(w, 0, 8);
      cats_vorbis__bits(w, 0, 1);
      cats_vorbis__bits(w, 1, 1);
    }
    cats_vorbis__bits(w, 0, 2);
    cats_vorbis__bits(w, 0, 8);
    cats_vorbis__bits(w, block, 8);
    cats_vorbis__bits(w, block, 8);
  }
  cats_vorbis__bits(w, count - 1, 6);
  for (i = 0; i < count; i++) {
    cats_vorbis__bits(w, i / step, 1);
    cats_vorbis__bits(w, 0, 16);
    cats_vorbis__bits(w, 0, 16);
    cats_vorbis__bits(w, i, 8);
  }
  cats_vorbis__bits(w, 1, 1);
}

/* Original radix-2 FFT implementation of the Vorbis forward MDCT.
 * n is a power of two in 64..8192. Input is normalized PCM, normally [-1,1].
 * table holds 3*n doubles; work holds 2*n doubles; output holds n/2 doubles.
 * Initialize the immutable table once and reuse it for all channels/packets.
 * This computes 4/n times the cosine transform. The Vorbis sine-squared
 * window is included; no extra caller window or amplitude scaling is used.
 */
static inline void cats_vorbis__mdct_init(double *table, unsigned n)
{
  const double pi = 3.14159265358979323846264338327950288;
  unsigned i;
  for (i = 0; i < n; i++) {
    double s = sin(pi * ((double)i + 0.5) / n);
    double window = sin(0.5 * pi * s * s), angle = pi * i / n;
    table[i] = window * cos(angle);
    table[n + i] = -window * sin(angle);
  }
  for (i = 0; i < n / 2; i++) {
    double angle = -2 * pi * ((double)n / 4 + 0.5) * ((double)i + 0.5) / n;
    table[2 * n + i] = (4.0 / n) * cos(angle);
    table[2 * n + n / 2 + i] = (4.0 / n) * sin(angle);
  }
}

static inline void cats_vorbis__mdct(const double *input, const double *table,
                                     unsigned n, double *output, double *work)
{
  const double pi = 3.14159265358979323846264338327950288;
  unsigned i, j, length;
  for (i = 0; i < n; i++) {
    work[2 * i] = input[i] * table[i];
    work[2 * i + 1] = input[i] * table[n + i];
  }
  for (i = 1, j = 0; i < n; i++) {
    unsigned bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      double r = work[2 * i], im = work[2 * i + 1];
      work[2 * i] = work[2 * j];
      work[2 * i + 1] = work[2 * j + 1];
      work[2 * j] = r;
      work[2 * j + 1] = im;
    }
  }
  for (length = 2; length <= n; length <<= 1) {
    unsigned half = length >> 1, base;
    double angle = -2 * pi / length, wr = cos(angle), wi = sin(angle);
    for (base = 0; base < n; base += length) {
      double zr = 1, zi = 0;
      for (j = 0; j < half; j++) {
        unsigned a = 2 * (base + j), b = 2 * (base + j + half);
        double br = work[b] * zr - work[b + 1] * zi;
        double bi = work[b] * zi + work[b + 1] * zr;
        double ar = work[a], ai = work[a + 1], next = zr * wr - zi * wi;
        work[a] = ar + br;
        work[a + 1] = ai + bi;
        work[b] = ar - br;
        work[b + 1] = ai - bi;
        zi = zr * wi + zi * wr;
        zr = next;
      }
    }
  }
  for (i = 0; i < n / 2; i++)
    output[i] = work[2 * i] * table[2 * n + i] - work[2 * i + 1] * table[2 * n + n / 2 + i];
}

/* Normative numeric floor1 inverse-dB table, Vorbis I section 10.1.
 * Source: https://xiph.org/vorbis/doc/Vorbis_I_spec.html
 * Numeric format data; no reference codec routines are incorporated. */
static const float cats_vorbis__floor_db[256] = {
  1.0649863e-07F, 1.1341951e-07F, 1.2079015e-07F, 1.2863978e-07F,
  1.3699951e-07F, 1.4590251e-07F, 1.5538408e-07F, 1.6548181e-07F,
  1.7623575e-07F, 1.8768855e-07F, 1.9988561e-07F, 2.128753e-07F,
  2.2670913e-07F, 2.4144197e-07F, 2.5713223e-07F, 2.7384213e-07F,
  2.9163793e-07F, 3.1059021e-07F, 3.3077411e-07F, 3.5226968e-07F,
  3.7516214e-07F, 3.9954229e-07F, 4.2550680e-07F, 4.5315863e-07F,
  4.8260743e-07F, 5.1396998e-07F, 5.4737065e-07F, 5.8294187e-07F,
  6.2082472e-07F, 6.6116941e-07F, 7.0413592e-07F, 7.4989464e-07F,
  7.9862701e-07F, 8.5052630e-07F, 9.0579828e-07F, 9.6466216e-07F,
  1.0273513e-06F, 1.0941144e-06F, 1.1652161e-06F, 1.2409384e-06F,
  1.3215816e-06F, 1.4074654e-06F, 1.4989305e-06F, 1.5963394e-06F,
  1.7000785e-06F, 1.8105592e-06F, 1.9282195e-06F, 2.0535261e-06F,
  2.1869758e-06F, 2.3290978e-06F, 2.4804557e-06F, 2.6416497e-06F,
  2.8133190e-06F, 2.9961443e-06F, 3.1908506e-06F, 3.3982101e-06F,
  3.6190449e-06F, 3.8542308e-06F, 4.1047004e-06F, 4.3714470e-06F,
  4.6555282e-06F, 4.9580707e-06F, 5.2802740e-06F, 5.6234160e-06F,
  5.9888572e-06F, 6.3780469e-06F, 6.7925283e-06F, 7.2339451e-06F,
  7.7040476e-06F, 8.2047000e-06F, 8.7378876e-06F, 9.3057248e-06F,
  9.9104632e-06F, 1.0554501e-05F, 1.1240392e-05F, 1.1970856e-05F,
  1.2748789e-05F, 1.3577278e-05F, 1.4459606e-05F, 1.5399272e-05F,
  1.6400004e-05F, 1.7465768e-05F, 1.8600792e-05F, 1.9809576e-05F,
  2.1096914e-05F, 2.2467911e-05F, 2.3928002e-05F, 2.5482978e-05F,
  2.7139006e-05F, 2.8902651e-05F, 3.0780908e-05F, 3.2781225e-05F,
  3.4911534e-05F, 3.7180282e-05F, 3.9596466e-05F, 4.2169667e-05F,
  4.4910090e-05F, 4.7828601e-05F, 5.0936773e-05F, 5.4246931e-05F,
  5.7772202e-05F, 6.1526565e-05F, 6.5524908e-05F, 6.9783085e-05F,
  7.4317983e-05F, 7.9147585e-05F, 8.4291040e-05F, 8.9768747e-05F,
  9.5602426e-05F, 0.00010181521F, 0.00010843174F, 0.00011547824F,
  0.00012298267F, 0.00013097477F, 0.00013948625F, 0.00014855085F,
  0.00015820453F, 0.00016848555F, 0.00017943469F, 0.00019109536F,
  0.00020351382F, 0.00021673929F, 0.00023082423F, 0.00024582449F,
  0.00026179955F, 0.00027881276F, 0.00029693158F, 0.00031622787F,
  0.00033677814F, 0.00035866388F, 0.00038197188F, 0.00040679456F,
  0.00043323036F, 0.00046138411F, 0.00049136745F, 0.00052329927F,
  0.00055730621F, 0.00059352311F, 0.00063209358F, 0.00067317058F,
  0.00071691700F, 0.00076350630F, 0.00081312324F, 0.00086596457F,
  0.00092223983F, 0.00098217216F, 0.0010459992F, 0.0011139742F,
  0.0011863665F, 0.0012634633F, 0.0013455702F, 0.0014330129F,
  0.0015261382F, 0.0016253153F, 0.0017309374F, 0.0018434235F,
  0.0019632195F, 0.0020908006F, 0.0022266726F, 0.0023713743F,
  0.0025254795F, 0.0026895994F, 0.0028643847F, 0.0030505286F,
  0.0032487691F, 0.0034598925F, 0.0036847358F, 0.0039241906F,
  0.0041792066F, 0.0044507950F, 0.0047400328F, 0.0050480668F,
  0.0053761186F, 0.0057254891F, 0.0060975636F, 0.0064938176F,
  0.0069158225F, 0.0073652516F, 0.0078438871F, 0.0083536271F,
  0.0088964928F, 0.009474637F, 0.010090352F, 0.010746080F,
  0.011444421F, 0.012188144F, 0.012980198F, 0.013823725F,
  0.014722068F, 0.015678791F, 0.016697687F, 0.017782797F,
  0.018938423F, 0.020169149F, 0.021479854F, 0.022875735F,
  0.024362330F, 0.025945531F, 0.027631618F, 0.029427276F,
  0.031339626F, 0.033376252F, 0.035545228F, 0.037855157F,
  0.040315199F, 0.042935108F, 0.045725273F, 0.048696758F,
  0.051861348F, 0.055231591F, 0.058820850F, 0.062643361F,
  0.066714279F, 0.071049749F, 0.075666962F, 0.080584227F,
  0.085821044F, 0.091398179F, 0.097337747F, 0.10366330F,
  0.11039993F, 0.11757434F, 0.12521498F, 0.13335215F,
  0.14201813F, 0.15124727F, 0.16107617F, 0.17154380F,
  0.18269168F, 0.19456402F, 0.20720788F, 0.22067342F,
  0.23501402F, 0.25028656F, 0.26655159F, 0.28387361F,
  0.30232132F, 0.32196786F, 0.34289114F, 0.36517414F,
  0.38890521F, 0.41417847F, 0.44109412F, 0.46975890F,
  0.50028648F, 0.53279791F, 0.56742212F, 0.60429640F,
  0.64356699F, 0.68538959F, 0.72993007F, 0.77736504F,
  0.82788260F, 0.88168307F, 0.9389798F, 1.F,
};

/* Five floor1 partitions of three values, one class with dimension3 and no
 * subclass selector, multiplier1 and a 256-entry scalar floor codebook.
 * Points are encoded in breadth-first order. The endpoints are implicit. */
static inline unsigned cats_vorbis__floor_x(unsigned point, unsigned bins)
{
  static const unsigned fraction[17] = {0, 16, 8, 4, 12, 2, 6, 10, 14, 1, 3, 5, 7, 9, 11, 13, 15};
  return fraction[point] * (bins / 16);
}

static inline int cats_vorbis__floor_predict(unsigned x0, unsigned x1,
    int y0, int y1, unsigned x)
{
  int dy = y1 - y0;
  unsigned magnitude = (unsigned)(dy < 0 ? -dy : dy);
  int offset = (int)(magnitude * (x - x0) / (x1 - x0));
  return dy < 0 ? y0 - offset : y0 + offset;
}

/* Inverse of the standard floor1 positive-residual unwrap. */
static inline unsigned cats_vorbis__floor_residual(unsigned predicted, unsigned value)
{
  unsigned hi = 256 - predicted, lo = predicted;
  if (value >= predicted) {
    unsigned delta = value - predicted;
    return hi > lo && delta >= lo ? delta + lo : 2 * delta;
  } else {
    unsigned delta = predicted - value;
    return hi <= lo && delta >= hi ? delta + hi - 1 : 2 * delta - 1;
  }
}

/* The integer line's accumulated error must restart at each active post.
 * A removed post can otherwise change the reconstructed floor by one index. */
static inline void cats_vorbis__floor_line(double *curve, unsigned x0, unsigned x1,
    int y0, int y1)
{
  int dy = y1 - y0, dx = (int)(x1 - x0), base = dy / dx;
  int magnitude = dy < 0 ? -dy : dy, step = dy < 0 ? base - 1 : base + 1;
  int remainder = magnitude - (base < 0 ? -base : base) * dx, error = 0, y = y0;
  unsigned x;
  for (x = x0; x < x1; x++) {
    curve[x] = cats_vorbis__floor_db[y];
    error += remainder;
    if (error >= dx) {
      error -= dx;
      y += step;
    } else y += base;
  }
}

/* bins=n/2 in32..4096. target is the desired peak residue magnitude; the
 * encoder uses4*2^(quality/2), quality0..10. Each post covers the maxima of
 * its adjacent spectral bands, so interpolation cannot cut through a peak.
 * This is a magnitude-based floor fit followed by lossy scalar residue
 * quantization, not a psychoacoustic masking estimator.
 *
 * Returns0 only for an exactly zero spectrum, otherwise1. values[0..1] are
 * the raw8bit endpoint values; values[2..16] are floor-codebook entry indices.
 * curve is the exact decoder floor, including active-point reconstruction.
 */
static inline int cats_vorbis__floor_fit(const double *spectrum, unsigned bins,
    double target, uint8_t values[17], double *curve)
{
  double peaks[16] = {0};
  unsigned level[17], x[17], y[17], active[17] = {1, 1};
  unsigned band, i, j, any = 0;
  for (band = 0; band < 16; band++) {
    for (i = band * (bins / 16); i < (band + 1) * (bins / 16); i++) {
      double a = fabs(spectrum[i]);
      if (a > peaks[band]) peaks[band] = a;
      any |= a != 0;
    }
  }
  if (!any) {
    memset(values, 0, 17 * sizeof(*values));
    memset(curve, 0, (size_t)bins * sizeof(*curve));
    return 0;
  }
  for (i = 0; i <= 16; i++) {
    double peak = i ? peaks[i - 1] : 0;
    unsigned lower = 0, upper = 255;
    if (i < 16 && peaks[i] > peak) peak = peaks[i];
    peak /= target;
    while (lower < upper) {
      unsigned mid = (lower + upper) / 2;
      if (cats_vorbis__floor_db[mid] < peak) lower = mid + 1;
      else upper = mid;
    }
    level[i] = lower;
  }
  for (i = 0; i < 17; i++) {
    x[i] = cats_vorbis__floor_x(i, bins);
    y[i] = level[x[i] / (bins / 16)];
  }
  values[0] = (uint8_t)y[0];
  values[1] = (uint8_t)y[1];
  for (i = 2; i < 17; i++) {
    unsigned lo = 0, hi = 1, predicted, code;
    for (j = 0; j < i; j++) {
      if (x[j] < x[i] && x[j] > x[lo]) lo = j;
      if (x[j] > x[i] && x[j] < x[hi]) hi = j;
    }
    predicted = (unsigned)cats_vorbis__floor_predict(x[lo], x[hi], (int)y[lo], (int)y[hi], x[i]);
    code = cats_vorbis__floor_residual(predicted, y[i]);
    values[i] = (uint8_t)code;
    if (code) {
      active[i] = 1;
      active[lo] = 1;
      active[hi] = 1;
    }
  }
  {
    unsigned previous = 0;
    for (band = 1; band <= 16; band++) {
      for (i = 1; i < 17; i++) if (x[i] == band * (bins / 16)) break;
      if (active[i]) {
        cats_vorbis__floor_line(curve, x[previous], x[i], (int)y[previous], (int)y[i]);
        previous = i;
      }
    }
  }
  return 1;
}

/* Internal complete-buffer encoder shared by float and signed-16 APIs. */
static int cats_vorbis__emit(cats_vorbis__buffer *out, cats_vorbis__writer *packet,
                             uint32_t serial, uint32_t *sequence, uint64_t granule, unsigned bos,
                             unsigned eos, unsigned header, cats_vorbis_stats *stats)
{
  if (packet->b.bad || cats_vorbis__ogg_packet(out, packet->b.p, packet->b.n,
      serial, sequence, granule, bos, eos, header)) return -2;
  stats->pages += packet->b.n / 65025 + 1;
  return 0;
}

/* Vorbis mapping-0 forward lossless coupling. The angle is signed; the
 * inverse transformation restores each original quantized residue exactly. */
static inline void cats_vorbis__couple(int l, int r, int *m, int *a)
{
  if (abs(l) > abs(r)) {
    *m = l;
    *a = l > 0 ? l - r : r - l;
  } else {
    *m = r;
    *a = r > 0 ? l - r : r - l;
  }
}
static inline unsigned cats_vorbis__part_cost(const int16_t *q, const cats_vorbis__encbook *book)
{
  unsigned i, bits = 0, nonzero = 0;
  for (i = 0; i < 32; i++) {
    unsigned v = (unsigned)abs((int)q[i]);
    bits += book ? book->length[cats_vorbis__scalar_entry(q[i])] : cats_vorbis__scalar_length(v);
    nonzero |= v;
  }
  return 1 + (nonzero ? bits : 0);
}
static int cats_vorbis__coupled_candidate(int16_t *q, unsigned half, const cats_vorbis__encbook *book)
{
  unsigned k, before = 0, after = 0;
  int16_t m[32], a[32];
  for (k = 0; k < half; k += 32) {
    unsigned j;
    before += cats_vorbis__part_cost(q + k, book) + cats_vorbis__part_cost(q + half + k, book);
    for (j = 0; j < 32; j++) {
      int mm, aa;
      cats_vorbis__couple(q[k + j], q[half + k + j], &mm, &aa);
      if (aa < -255 || aa > 255) return 0;
      m[j] = (int16_t)mm;
      a[j] = (int16_t)aa;
    }
    after += cats_vorbis__part_cost(m, book) + cats_vorbis__part_cost(a, book);
  }
  if (after >= before) return 0;
  for (k = 0; k < half; k++) {
    int mm, aa;
    cats_vorbis__couple(q[k], q[half + k], &mm, &aa);
    q[k] = (int16_t)mm;
    q[half + k] = (int16_t)aa;
  }
  return 1;
}

static int cats_vorbis__encode(const float *f32, const int16_t *s16,
                               size_t scalar_samples, const cats_vorbis_config *cfg, uint8_t **out,
                               size_t *bytes, cats_vorbis_stats *stats, unsigned enhanced, size_t *coupled_packets, const cats_vorbis__encbook *trained, uint64_t *hist)
{
  /* Canonical WAVE input -> Vorbis mapping-0 channel order. */
  static const uint8_t channel_map[8][8] = {
    {0}, {0, 1}, {0, 2, 1}, {0, 1, 2, 3}, {0, 2, 1, 3, 4}, {0, 2, 1, 4, 5, 3},
    {0, 2, 1, 5, 6, 4, 3}, {0, 2, 1, 6, 7, 4, 5, 3}
  };
  cats_vorbis__buffer result = {NULL, 0, 0, 0};
  cats_vorbis__writer packet = {{NULL, 0, 0, 0}, 0};
  cats_vorbis_stats st = {0, 0, 0, 0, 0, 0, 0};
  double *storage = NULL,*table,*signal,*work,*spectrum,*curve, target;
  int16_t *quantized = NULL;
  uint8_t values[8][17], present[8];
  uint32_t serial, sequence = 0;
  size_t frames, packets, p, i, used_coupling = 0;
  unsigned n, half, channels, block_log, c, k;
  int rc = -2;
  if ((!f32 && !s16) || !scalar_samples || !cfg || !out || !bytes ||
      scalar_samples > SIZE_MAX / (f32 ? sizeof(*f32) : sizeof(*s16))) return -1;
  n = cfg->block_size ? cfg->block_size : 2048;
  channels = cfg->channels;
  if (!cfg->sample_rate || cfg->sample_rate > 384000 || !channels || channels > 8 ||
      cfg->quality > 10 || n < 64 || n > 8192 || (n & (n - 1)) || scalar_samples % channels) return -1;
  frames = scalar_samples / channels;
  if (frames > INT64_MAX) return -1;
  if (f32) for (i = 0; i < scalar_samples; i++)
      if (!(f32[i] >= -1.0f && f32[i] <= 1.0f)) return -1; /* includes NaN/Inf */
  half = n / 2;
  block_log = cats_vorbis__ilog(n) -1;
  packets = frames / half + (frames % half != 0) +1; /* first packet primes overlap */
  serial = cfg->serial ? cfg->serial : UINT32_C(0x43415453);
  storage = (double*)malloc((size_t)n * 7 * sizeof(*storage));
  quantized = (int16_t*)malloc((size_t)channels * half * sizeof(*quantized));
  if (!storage || !quantized) goto done;
  table = storage;
  signal = table + 3 * n;
  work = signal + n;
  spectrum = work + 2 * n;
  curve = spectrum + half;
  target = 4.0 * pow(2.0, 0.5 * cfg->quality);
  cats_vorbis__mdct_init(table, n);
  st.samples = frames;
  st.block_size = n;

  cats_vorbis__identification(&packet, cfg->sample_rate, channels, block_log);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 1, 0, 1, &st)) goto done;
  cats_vorbis__comment(&packet);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 0, 0, 1, &st)) goto done;
  enhanced = enhanced && channels == 2;
  cats_vorbis__setup_ex(&packet, block_log, enhanced, trained);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 0, 0, 1, &st)) goto done;

  for (p = 0; p < packets; p++) {
    size_t center = p * half, start = center >= half ? center - half : 0;
    unsigned leading = center >= half ? 0 : half - (unsigned)center;
    for (c = 0; c < channels; c++) {
      unsigned input_channel = channel_map[channels - 1][c], nonzero = 0;
      int16_t *q = quantized + (size_t)c * half;
      for (k = 0; k < n; k++) {
        if (k < leading || start + (k - leading) >= frames) signal[k] = 0;
        else {
          size_t at = (start + (k - leading)) * channels + input_channel;
          signal[k] = f32 ? (double)f32[at] : (double)s16[at] / 32768.0;
        }
      }
      cats_vorbis__mdct(signal, table, n, spectrum, work);
      present[c] = (uint8_t)cats_vorbis__floor_fit(spectrum, half, target, values[c], curve);
      for (k = 0; k < half; k++) {
        double value = present[c] ? spectrum[k] / curve[k] : 0;
        int quant;
        /* The floor envelope bounds |value| by target<=128. Check
         * before conversion so an internal failure cannot be UB. */
        if (!(value >= -255.0 && value <= 255.0)) goto done;
        quant = (int)(value + (value < 0 ? -0.5 : 0.5));
        q[k] = (int16_t)quant;
        nonzero += quant != 0;
      }
      if (!nonzero) present[c] = 0;
      st.nonzero_coefficients += nonzero;
    }
    cats_vorbis__reset(&packet);
    cats_vorbis__bits(&packet, 0, 1); /* audio; only mode0, equal block sizes */
    if (enhanced) {
      unsigned use = (unsigned)(present[0] && present[1] && cats_vorbis__coupled_candidate(quantized, half, trained));
      cats_vorbis__bits(&packet, use, 1);
      used_coupling += use;
    }
    for (c = 0; c < channels; c++) cats_vorbis__floor_packet(&packet, present[c], values[c]);
    for (k = 0; k < half; k += 32) {
      unsigned nonzero[8] = {0};
      /* Residue1, one classification word per partition/channel. */
      for (c = 0; c < channels; c++) if (present[c]) {
          unsigned j;
          const int16_t *q = quantized + (size_t)c * half + k;
          for (j = 0; j < 32; j++) nonzero[c] |= q[j] != 0;
          cats_vorbis__class(&packet, nonzero[c]);
          st.zero_partitions += nonzero[c] == 0;
        }
      for (c = 0; c < channels; c++) if (present[c] && nonzero[c]) {
          unsigned j;
          const int16_t *q = quantized + (size_t)c * half + k;
          for (j = 0; j < 32; j++) cats_vorbis__scalar_ex(&packet, q[j], trained, hist);
        }
    }
    if (cats_vorbis__emit(&result, &packet, serial, &sequence,
                          center < frames ? center : frames, 0, p + 1 == packets, 0, &st)) goto done;
    st.packets++;
  }
  st.bytes = result.n;
  *out = result.p;
  *bytes = result.n;
  if (stats) *stats = st;
  result.p = NULL;
  if (coupled_packets) *coupled_packets = used_coupling;
  rc = 0;
done:
  free(storage);
  free(quantized);
  free(packet.b.p);
  free(result.p);
  return rc;
}

/* Float input must be finite and in [-1,1]. No resampling is performed. */
static inline int cats_vorbis_encode_f32_ogg(const float *pcm, size_t scalar_samples,
    const cats_vorbis_config *cfg, uint8_t **out, size_t *bytes, cats_vorbis_stats *stats)
{
  return cats_vorbis__encode(pcm, NULL, scalar_samples, cfg, out, bytes, stats, 0, NULL, NULL, NULL);
}

/* Signed PCM16 input is normalized by 32768, preserving the asymmetric
 * -32768..32767 input range before lossy spectral quantization. */
static inline int cats_vorbis_encode_s16_ogg(const int16_t *pcm, size_t scalar_samples,
    const cats_vorbis_config *cfg, uint8_t **out, size_t *bytes, cats_vorbis_stats *stats)
{
  return cats_vorbis__encode(NULL, pcm, scalar_samples, cfg, out, bytes, stats, 0, NULL, NULL, NULL);
}

/* New opt-in stereo encoder. Per-packet exact residue bit-cost selection,
 * followed by complete-file comparison (including mode/setup overhead).
 * For non-stereo the legacy encoder is used. Coupled packet count optional.
 * The transform is lossless with respect to the old quantized residues. */
static int cats_vorbis__adaptive(const float *f, const int16_t *s, size_t n,
                                 const cats_vorbis_config *cfg, uint8_t **out, size_t *bytes,
                                 cats_vorbis_stats *stats, size_t *coupled_packets)
{
  uint8_t *a = NULL,*b = NULL;
  size_t na = 0, nb = 0, cp = 0;
  cats_vorbis_stats sa, sb;
  int rc;
  if (!out || !bytes) return -1;
  rc = cats_vorbis__encode(f, s, n, cfg, &a, &na, &sa, 0, NULL, NULL, NULL);
  if (rc) return rc;
  if (cfg->channels == 2) {
    rc = cats_vorbis__encode(f, s, n, cfg, &b, &nb, &sb, 1, &cp, NULL, NULL);
    if (rc) {
      free(a);
      return rc;
    }
  }
  if (b && nb < na) {
    free(a);
    a = b;
    na = nb;
    sa = sb;
  } else {
    free(b);
    cp = 0;
  }
  *out = a;
  *bytes = na;
  if (stats) * stats = sa;
  if (coupled_packets) * coupled_packets = cp;
  return 0;
}
static inline int cats_vorbis_encode_s16_ogg_adaptive(const int16_t *pcm, size_t n,
    const cats_vorbis_config *cfg, uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, size_t *coupled_packets)
{
  return cats_vorbis__adaptive(NULL, pcm, n, cfg, out, bytes, stats, coupled_packets);
}
static inline int cats_vorbis_encode_f32_ogg_adaptive(const float *pcm, size_t n,
    const cats_vorbis_config *cfg, uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, size_t *coupled_packets)
{
  return cats_vorbis__adaptive(pcm, NULL, n, cfg, out, bytes, stats, coupled_packets);
}

/* Opt-in trained fixed-block encoder. It generates the baseline, optional
 * coupled fixed-book candidate, and trained-book versions of each using
 * measured symbol counts. The smallest complete Ogg stream wins. */
typedef struct {
  size_t baseline_bytes, coupled_bytes, trained_independent_bytes, trained_coupled_bytes, coupled_packets;
  unsigned learned_book;
} cats_vorbis_trained_stats;
static int cats_vorbis__trained(const float *f, const int16_t *s, size_t n, const cats_vorbis_config *cfg,
                                uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_trained_stats *trained_stats)
{
  uint64_t hist[2][511] = {{0}};
  cats_vorbis__encbook book;
  uint8_t *best = NULL,*candidate = NULL;
  size_t bn = 0, cn = 0, cp = 0;
  cats_vorbis_stats bs, cs;
  cats_vorbis_trained_stats ts = {0, 0, 0, 0, 0, 0};
  unsigned mode;
  int rc;
  if (!out || !bytes)return -1;
  rc = cats_vorbis__encode(f, s, n, cfg, &best, &bn, &bs, 0, NULL, NULL, hist[0]);
  if (rc)return rc;
  ts.baseline_bytes = bn;
  if (cfg->channels == 2) {
    rc = cats_vorbis__encode(f, s, n, cfg, &candidate, &cn, &cs, 1, &cp, NULL, hist[1]);
    if (rc)goto fail;
    ts.coupled_bytes = cn;
    if (cn < bn) {
      free(best);
      best = candidate;
      bn = cn;
      bs = cs;
      ts.coupled_packets = cp;
    } else free(candidate);
    candidate = NULL;
  }
  for (mode = 0; mode <= (unsigned)(cfg->channels == 2); mode++) {
    if (cats_vorbis__train_book(hist[mode], &book))continue;
    cp = 0;
    rc = cats_vorbis__encode(f, s, n, cfg, &candidate, &cn, &cs, mode, &cp, &book, NULL);
    if (rc)goto fail;
    if (mode)ts.trained_coupled_bytes = cn;
    else ts.trained_independent_bytes = cn;
    if (cn < bn) {
      free(best);
      best = candidate;
      bn = cn;
      bs = cs;
      ts.coupled_packets = cp;
      ts.learned_book = 1;
    } else free(candidate);
    candidate = NULL;
  }
  *out = best;
  *bytes = bn;
  if (stats) * stats = bs;
  if (trained_stats) * trained_stats = ts;
  return 0;
fail: free(candidate);
  free(best);
  return rc;
}
static inline int cats_vorbis_encode_s16_ogg_trained(const int16_t *pcm, size_t n, const cats_vorbis_config *cfg,
    uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_trained_stats *trained_stats)
{
  return cats_vorbis__trained(NULL, pcm, n, cfg, out, bytes, stats, trained_stats);
}
static inline int cats_vorbis_encode_f32_ogg_trained(const float *pcm, size_t n, const cats_vorbis_config *cfg,
    uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_trained_stats *trained_stats)
{
  return cats_vorbis__trained(pcm, NULL, n, cfg, out, bytes, stats, trained_stats);
}

/* Opt-in transient-adaptive standard window encoder. Long block is set by
 * cfg->block_size; short_block must be a smaller power of two (64..4096).
 * The detector uses short/4-sample energy increases across channels. It is
 * a simple transient heuristic, not a complete psychoacoustic model. */
typedef struct {
  size_t short_packets, long_packets, coupled_packets, transients;
} cats_vorbis_window_stats;
static void cats_vorbis__transition_init(double *table, unsigned n, unsigned small, unsigned prev, unsigned next)
{
  const double pi = 3.14159265358979323846264338327950288;
  unsigned ls = prev == n ? 0 : n / 4 - small / 4, le = prev == n ? n / 2 : n / 4 + small / 4;
  unsigned rs = next == n ? n / 2 : 3 * n / 4 - small / 4, re = next == n ? n : 3 * n / 4 + small / 4, i;
  cats_vorbis__mdct_init(table, n);
  if (prev == n && next == n)return;
  for (i = 0; i < n; i++) {
    double w = 0, ang = pi * i / n;
    if (i >= ls && i < re) {
      if (i < le) {
        double t = sin(0.5 * pi * (i - ls + 0.5) / (le - ls));
        w = sin(0.5 * pi * t * t);
      } else if (i >= rs) {
        double t = sin(0.5 * pi * (re - i - 0.5) / (re - rs));
        w = sin(0.5 * pi * t * t);
      } else w = 1;
    }
    table[i] = w * cos(ang);
    table[n + i] = -w * sin(ang);
  }
}
static inline double cats_vorbis__sample(const float *f, const int16_t *s, size_t i)
{
  return f ? (double)f[i] : (double)s[i] / 32768.0;
}
static unsigned cats_vorbis__choose_window(const uint8_t *marks, size_t count, unsigned step, size_t center, unsigned current, unsigned small, unsigned large)
{
  size_t lo = center > small ? (center - small) / step : 0, hi = (center + (current + large) / 4 + large / 2) / step, i;
  if (hi >= count)hi = count - 1;
  for (i = lo; i <= hi && i < count; i++)if (marks[i])return small;
  return large;
}
static int cats_vorbis__encode_windows(const float *f, const int16_t *s, size_t scalar_samples, const cats_vorbis_config *cfg,
                                       unsigned small, uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats, const cats_vorbis__encbook *trained, uint64_t *hist)
{
  static const uint8_t cmap[8][8] = {{0}, {0, 1}, {0, 2, 1}, {0, 1, 2, 3}, {0, 2, 1, 3, 4}, {0, 2, 1, 4, 5, 3}, {0, 2, 1, 5, 6, 4, 3}, {0, 2, 1, 6, 7, 4, 5, 3}};
  cats_vorbis__buffer result = {NULL, 0, 0, 0};
  cats_vorbis__writer packet = {{NULL, 0, 0, 0}, 0};
  cats_vorbis_stats st = {0, 0, 0, 0, 0, 0, 0};
  cats_vorbis_window_stats ws = {0, 0, 0, 0};
  unsigned large, ch, step, n, prev, next, c, k, sl, ll, coupled;
  size_t frames, center = 0, count, i;
  uint8_t *marks = NULL, values[8][17], present[8];
  int16_t *q = NULL;
  double *storage = NULL,*table,*signal,*work,*spectrum,*curve, target;
  double last[8] = {0};
  uint32_t serial, sequence = 0;
  int rc = -2;
  if ((!f && !s) || !cfg || !out || !bytes || !scalar_samples || scalar_samples > SIZE_MAX / (f ? sizeof(float) : sizeof(int16_t)))return -1;
  large = cfg->block_size ? cfg->block_size : 2048;
  ch = cfg->channels;
  if (!cfg->sample_rate || cfg->sample_rate > 384000 || !ch || ch > 8 || cfg->quality > 10 || large > 8192 || small < 64 || small >= large ||
      (small & (small - 1)) || (large & (large - 1)) || scalar_samples % ch)return -1;
  frames = scalar_samples / ch;
  if (frames > SIZE_MAX - large * 4u || frames > INT64_MAX)return -1;
  if (f)for (i = 0; i < scalar_samples; i++)if (!(f[i] >= -1 && f[i] <= 1))return -1;
  sl = cats_vorbis__ilog(small) -1;
  ll = cats_vorbis__ilog(large) -1;
  step = small / 4;
  count = (frames - 1) / step + 1;
  coupled = ch == 2;
  marks = (uint8_t*)calloc(count, 1);
  storage = (double*)malloc((size_t)large * 7 * sizeof(double));
  q = (int16_t*)malloc((size_t)ch * large / 2 * sizeof(*q));
  if (!marks || !storage || !q)goto done;
  for (i = 0; i < count; i++) {
    size_t start = i * step, end = frames - start < step ? frames : start + step, j;
    double e[8] = {0};
    for (j = start; j < end; j++)for (c = 0; c < ch; c++) {
        double x = cats_vorbis__sample(f, s, j * ch + c);
        e[c] += x * x;
      }
    for (c = 0; c < ch; c++) {
      e[c] /= (double)(end - start);
      if (i && e[c] > 0.0001 && e[c] > last[c] * 12 + 0.00001)marks[i] = 1;
      last[c] = 0.6 * last[c] + 0.4 * e[c];
    }
    ws.transients += marks[i] != 0;
  }
  table = storage;
  signal = table + 3 * large;
  work = signal + large;
  spectrum = work + 2 * large;
  curve = spectrum + large / 2;
  target = 4.0 * pow(2.0, 0.5 * cfg->quality);
  serial = cfg->serial ? cfg->serial : UINT32_C(0x43415453);
  st.samples = frames;
  st.block_size = large;
  cats_vorbis__identification_ex(&packet, cfg->sample_rate, ch, sl, ll);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 1, 0, 1, &st))goto done;
  cats_vorbis__comment(&packet);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 0, 0, 1, &st))goto done;
  cats_vorbis__setup_windows(&packet, sl, ll, coupled, trained);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 0, 0, 1, &st))goto done;
  n = cats_vorbis__choose_window(marks, count, step, 0, small, small, large);
  prev = n;
  for (;;) {
    unsigned half = n / 2, use = 0, mode;
    int final = center >= frames;
    size_t start = center >= half ? center - half : 0;
    unsigned leading = center >= half ? 0 : half - (unsigned)center;
    next = final ? n : cats_vorbis__choose_window(marks, count, step, center, n, small, large);
    cats_vorbis__transition_init(table, n, small, n == small ? small : prev, n == small ? small : next);
    for (c = 0; c < ch; c++) {
      unsigned nz = 0;
      int16_t *qc = q + (size_t)c * half;
      for (k = 0; k < n; k++)signal[k] = k < leading || start + (k - leading) >= frames ? 0 : cats_vorbis__sample(f, s, (start + k - leading) * ch + cmap[ch - 1][c]);
      cats_vorbis__mdct(signal, table, n, spectrum, work);
      present[c] = (uint8_t)cats_vorbis__floor_fit(spectrum, half, target, values[c], curve);
      for (k = 0; k < half; k++) {
        double v = present[c] ? spectrum[k] / curve[k] : 0;
        int quant;
        if (!(v >= -255 && v <= 255))goto done;
        quant = (int)(v + (v < 0 ? -0.5 : 0.5));
        qc[k] = (int16_t)quant;
        nz += quant != 0;
      }
      if (!nz)present[c] = 0;
      st.nonzero_coefficients += nz;
    }
    if (coupled && present[0] && present[1])use = (unsigned)cats_vorbis__coupled_candidate(q, half, trained);
    mode = (n == large ? coupled + 1 : 0) + use;
    ws.coupled_packets += use;
    if (n == large)ws.long_packets++;
    else ws.short_packets++;
    cats_vorbis__reset(&packet);
    cats_vorbis__bits(&packet, 0, 1);
    cats_vorbis__bits(&packet, mode, cats_vorbis__ilog(2 * (coupled + 1) -1));
    if (n == large) {
      cats_vorbis__bits(&packet, prev == large, 1);
      cats_vorbis__bits(&packet, next == large, 1);
    }
    for (c = 0; c < ch; c++)cats_vorbis__floor_packet(&packet, present[c], values[c]);
    for (k = 0; k < half; k += 32) {
      unsigned nz[8] = {0}, j;
      for (c = 0; c < ch; c++)if (present[c]) {
          for (j = 0; j < 32; j++)nz[c] |= q[(size_t)c * half + k + j] != 0;
          cats_vorbis__class(&packet, nz[c]);
          st.zero_partitions += !nz[c];
        }
      for (c = 0; c < ch; c++)if (present[c] && nz[c])for (j = 0; j < 32; j++)cats_vorbis__scalar_ex(&packet, q[(size_t)c * half + k + j], trained, hist);
    }
    if (cats_vorbis__emit(&result, &packet, serial, &sequence, final ? frames : center, 0, final, 0, &st))goto done;
    st.packets++;
    if (final)break;
    center += (n + next) / 4;
    prev = n;
    n = next;
  }
  st.bytes = result.n;
  *out = result.p;
  *bytes = result.n;
  if (stats) * stats = st;
  if (window_stats) * window_stats = ws;
  result.p = NULL;
  rc = 0;
done: free(marks);
  free(storage);
  free(q);
  free(packet.b.p);
  free(result.p);
  return rc;
}
static inline int cats_vorbis_encode_s16_ogg_windows(const int16_t *pcm, size_t n, const cats_vorbis_config *cfg,
    unsigned short_block, uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats)
{
  return cats_vorbis__encode_windows(NULL, pcm, n, cfg, short_block, out, bytes, stats, window_stats, NULL, NULL);
}
static inline int cats_vorbis_encode_f32_ogg_windows(const float *pcm, size_t n, const cats_vorbis_config *cfg,
    unsigned short_block, uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats)
{
  return cats_vorbis__encode_windows(pcm, NULL, n, cfg, short_block, out, bytes, stats, window_stats, NULL, NULL);
}

/* Transient-adaptive windows plus learned scalar residue book, preserving
 * exactly the reconstructed PCM of the ordinary variable-window encoder.
 * The fixed-book stream wins if the trained stream is not smaller. */
typedef struct {
  size_t fixed_bytes, trained_bytes;
  unsigned learned_book;
} cats_vorbis_window_trained_stats;
static int cats_vorbis__windows_trained(const float *f, const int16_t *s, size_t n, const cats_vorbis_config *cfg, unsigned small,
                                        uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats, cats_vorbis_window_trained_stats *trained_stats)
{
  uint64_t hist[511] = {0};
  cats_vorbis__encbook book;
  uint8_t *best = NULL,*candidate = NULL;
  size_t bn = 0, cn = 0;
  cats_vorbis_stats bs, cs;
  cats_vorbis_window_stats bw, cw;
  cats_vorbis_window_trained_stats ts = {0, 0, 0};
  int rc;
  if (!out || !bytes)return -1;
  rc = cats_vorbis__encode_windows(f, s, n, cfg, small, &best, &bn, &bs, &bw, NULL, hist);
  if (rc)return rc;
  ts.fixed_bytes = bn;
  if (!cats_vorbis__train_book(hist, &book)) {
    rc = cats_vorbis__encode_windows(f, s, n, cfg, small, &candidate, &cn, &cs, &cw, &book, NULL);
    if (rc) {
      free(best);
      return rc;
    }
    ts.trained_bytes = cn;
    if (cn < bn) {
      free(best);
      best = candidate;
      bn = cn;
      bs = cs;
      bw = cw;
      ts.learned_book = 1;
    } else free(candidate);
  }
  *out = best;
  *bytes = bn;
  if (stats) * stats = bs;
  if (window_stats) * window_stats = bw;
  if (trained_stats) * trained_stats = ts;
  return 0;
}
static inline int cats_vorbis_encode_s16_ogg_windows_trained(const int16_t *pcm, size_t n, const cats_vorbis_config *cfg, unsigned short_block,
    uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats, cats_vorbis_window_trained_stats *trained_stats)
{
  return cats_vorbis__windows_trained(NULL, pcm, n, cfg, short_block, out, bytes, stats, window_stats, trained_stats);
}
static inline int cats_vorbis_encode_f32_ogg_windows_trained(const float *pcm, size_t n, const cats_vorbis_config *cfg, unsigned short_block,
    uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats, cats_vorbis_window_trained_stats *trained_stats)
{
  return cats_vorbis__windows_trained(pcm, NULL, n, cfg, short_block, out, bytes, stats, window_stats, trained_stats);
}

/* v1509: native offline variable-window Vorbis rate planner (MPL-2.0).
 * cfg->quality is the inclusive upper quality bound (0..10); min_quality
 * is the lower bound. An optional exact-length plan narrows these bounds
 * for each coded packet (including overlap prime and final flush), with a
 * positive distortion weight. Window decisions depend only on the PCM.
 * max_bytes=0 is uncapped; otherwise includes every Ogg page and header.
 * The planner measures every allowed quality, finds the exact minimum cost
 * for its fixed-book/window candidate set, then uses a Lagrange multiplier
 * and a spare-budget pass to minimize weighted spectral error heuristically.
 * This is not a psychoacoustic model or an exact global knapsack optimizer.
 * On -3 the requested cap is below the measured feasible minimum. Other
 * returns: -1 invalid input, -2 allocation/coding failure. All caller
 * outputs untouched on failure. On success free(*out) and optional *trace.
 * trace length is rate_stats->packets (or stats->packets); provide one of
 * those stats outputs if requesting trace. No external codec library.
 */
typedef struct {
  unsigned min_quality, max_quality, weight;
} cats_vorbis_rate_frame;
typedef struct {
  size_t center, page_bytes;
  unsigned block_size, quality, weight;
  double spectral_sse;
} cats_vorbis_rate_trace;
typedef struct {
  size_t packets, candidates, header_bytes, minimum_bytes, selected_bytes;
  size_t quality_hist[11];
  double weighted_spectral_sse;
} cats_vorbis_rate_stats;
/* Preview the exact input-dependent short/long window schedule before
 * supplying per-packet quality bounds. Array is optional (count-only if
 * NULL); caller frees it. Includes prime and flush. No transform or coding. */
typedef struct {
  size_t center;
  unsigned block_size, prev_block_size, next_block_size;
} cats_vorbis_rate_window;
static int cats_vorbis__rate_schedule(const float *f, const int16_t *s, size_t scalar_samples,
                                      const cats_vorbis_config *cfg, unsigned small, cats_vorbis_rate_window **schedule, size_t *packet_count, size_t *transient_cells)
{
  unsigned large, ch, step, n, prev, next, c;
  size_t frames, center, count, i, p, packets = 0, transients = 0;
  double last[8] = {0};
  uint8_t *marks = NULL;
  cats_vorbis_rate_window *windows = NULL;
  if ((!f && !s) || !cfg || !packet_count || !scalar_samples || scalar_samples > SIZE_MAX / (f ? sizeof(float) : sizeof(int16_t)))return -1;
  large = cfg->block_size ? cfg->block_size : 2048;
  ch = cfg->channels;
  if (!cfg->sample_rate || cfg->sample_rate > 384000 || !ch || ch > 8 || cfg->quality > 10 || large > 8192 || small < 64 || small >= large ||
      (small & (small - 1)) || (large & (large - 1)) || scalar_samples % ch)return -1;
  frames = scalar_samples / ch;
  if (frames > SIZE_MAX - large * 4u || frames > INT64_MAX)return -1;
  if (f)for (i = 0; i < scalar_samples; i++)if (!(f[i] >= -1 && f[i] <= 1))return -1;
  step = small / 4;
  count = (frames - 1) / step + 1;
  marks = (uint8_t*)calloc(count, 1);
  if (!marks)return -2;
  /* Same input-only transient detector and window schedule as v1418. */
  for (i = 0; i < count; i++) {
    size_t start = i * step, end = frames - start < step ? frames : start + step, j;
    double e[8] = {0};
    for (j = start; j < end; j++)for (c = 0; c < ch; c++) {
        double x = cats_vorbis__sample(f, s, j * ch + c);
        e[c] += x * x;
      }
    for (c = 0; c < ch; c++) {
      e[c] /= (double)(end - start);
      if (i && e[c] > 0.0001 && e[c] > last[c] * 12 + 0.00001)marks[i] = 1;
      last[c] = 0.6 * last[c] + 0.4 * e[c];
    }
    transients += marks[i] != 0;
  }
  center = 0;
  n = cats_vorbis__choose_window(marks, count, step, 0, small, small, large);
  for (;;) {
    packets++;
    if (center >= frames)break;
    next = cats_vorbis__choose_window(marks, count, step, center, n, small, large);
    center += (n + next) / 4;
    n = next;
  }
  if (schedule) {
    if (packets > SIZE_MAX / sizeof(*windows)) {
      free(marks);
      return -2;
    }
    windows = (cats_vorbis_rate_window*)malloc(packets * sizeof(*windows));
    if (!windows) {
      free(marks);
      return -2;
    }
    center = 0;
    n = cats_vorbis__choose_window(marks, count, step, 0, small, small, large);
    prev = n;
    for (p = 0; p < packets; p++) {
      next = center >= frames ? n : cats_vorbis__choose_window(marks, count, step, center, n, small, large);
      windows[p].center = center;
      windows[p].block_size = n;
      windows[p].prev_block_size = prev;
      windows[p].next_block_size = next;
      if (p + 1 < packets) {
        center += (n + next) / 4;
        prev = n;
        n = next;
      }
    }
    *schedule = windows;
  }
  free(marks);
  *packet_count = packets;
  if (transient_cells) * transient_cells = transients;
  return 0;
}
static inline int cats_vorbis_rate_schedule_s16(const int16_t *pcm, size_t n, const cats_vorbis_config *cfg, unsigned short_block,
    cats_vorbis_rate_window **schedule, size_t *packet_count, size_t *transient_cells)
{
  return cats_vorbis__rate_schedule(NULL, pcm, n, cfg, short_block, schedule, packet_count, transient_cells);
}
static inline int cats_vorbis_rate_schedule_f32(const float *pcm, size_t n, const cats_vorbis_config *cfg, unsigned short_block,
    cats_vorbis_rate_window **schedule, size_t *packet_count, size_t *transient_cells)
{
  return cats_vorbis__rate_schedule(pcm, NULL, n, cfg, short_block, schedule, packet_count, transient_cells);
}
typedef struct {
  size_t cost;
  double error;
} cats_vorbis__rate_candidate;
typedef struct {
  size_t center;
  unsigned n, prev, next, lo, hi, weight, chosen;
  cats_vorbis__rate_candidate candidate[11];
} cats_vorbis__rate_row;

static inline size_t cats_vorbis__page_cost(size_t bytes)
{
  /* Packet sizes are bounded by 8 channels x 4096 scalar residues and
   * the fixed book. The terminal zero lace on multiples is included. */
  return bytes + bytes / 255 + 1 + 27 * (bytes / 65025 + 1);
}
static int cats_vorbis__rate_packet(cats_vorbis__writer *packet,
                                    const double *spectra, double *curve, int16_t *q, unsigned ch, unsigned small,
                                    unsigned large, const cats_vorbis__rate_row *row, unsigned quality,
                                    double *error, cats_vorbis_stats *st, cats_vorbis_window_stats *ws)
{
  uint8_t values[8][17], present[8];
  unsigned c, k, j, half = row->n / 2;
  unsigned coupled = ch == 2, use = 0, mode;
  double target = 4.0 * pow(2.0, 0.5 * quality), sse = 0;
  for (c = 0; c < ch; c++) {
    unsigned nz = 0;
    int16_t *qc = q + (size_t)c * half;
    const double *sp = spectra + (size_t)c * half;
    present[c] = (uint8_t)cats_vorbis__floor_fit(sp, half, target, values[c], curve);
    for (k = 0; k < half; k++) {
      double v = present[c] ? sp[k] / curve[k] : 0, d;
      int quant;
      if (!(v >= -255 && v <= 255))return -2;
      quant = (int)(v + (v < 0 ? -0.5 : 0.5));
      qc[k] = (int16_t)quant;
      nz += quant != 0;
      d = sp[k] - (double)quant * curve[k];
      sse += d * d;
    }
    if (!nz)present[c] = 0;
    if (st)st->nonzero_coefficients += nz;
  }
  if (coupled && present[0] && present[1])use = (unsigned)cats_vorbis__coupled_candidate(q, half, NULL);
  mode = (row->n == large ? coupled + 1 : 0) + use;
  if (ws) {
    ws->coupled_packets += use;
    if (row->n == large)ws->long_packets++;
    else ws->short_packets++;
  }
  cats_vorbis__reset(packet);
  cats_vorbis__bits(packet, 0, 1);
  cats_vorbis__bits(packet, mode, cats_vorbis__ilog(2 * (coupled + 1) -1));
  if (row->n == large) {
    cats_vorbis__bits(packet, row->prev != small, 1);
    cats_vorbis__bits(packet, row->next != small, 1);
  }
  for (c = 0; c < ch; c++)cats_vorbis__floor_packet(packet, present[c], values[c]);
  for (k = 0; k < half; k += 32) {
    unsigned nz[8] = {0};
    for (c = 0; c < ch; c++)if (present[c]) {
        for (j = 0; j < 32; j++)nz[c] |= q[(size_t)c * half + k + j] != 0;
        cats_vorbis__class(packet, nz[c]);
        if (st)st->zero_partitions += !nz[c];
      }
    for (c = 0; c < ch; c++)if (present[c] && nz[c])for (j = 0; j < 32; j++)
          cats_vorbis__scalar_ex(packet, q[(size_t)c * half + k + j], NULL, NULL);
  }
  /* Forward MDCT is scaled by 4/n. n/4 scales coefficient SSE to an
   * energy proxy across differing block sizes; not decoded PCM SSE. */
  *error = sse * (row->n / 4.0);
  return packet->b.bad ? -2 : 0;
}
static void cats_vorbis__rate_spectra(const float *f, const int16_t *s,
                                      size_t frames, unsigned ch, unsigned small, const cats_vorbis__rate_row *row,
                                      double *table, double *signal, double *work, double *spectra)
{
  static const uint8_t cmap[8][8] = {{0}, {0, 1}, {0, 2, 1}, {0, 1, 2, 3}, {0, 2, 1, 3, 4}, {0, 2, 1, 4, 5, 3}, {0, 2, 1, 5, 6, 4, 3}, {0, 2, 1, 6, 7, 4, 5, 3}};
  unsigned n = row->n, half = n / 2, c, k, leading = row->center >= half ? 0 : half - (unsigned)row->center;
  size_t start = row->center >= half ? row->center - half : 0;
  cats_vorbis__transition_init(table, n, small, n == small ? small : row->prev, n == small ? small : row->next);
  for (c = 0; c < ch; c++) {
    for (k = 0; k < n; k++)signal[k] = k < leading || start + (k - leading) >= frames ? 0 :
                                         cats_vorbis__sample(f, s, (start + (k - leading)) * ch + cmap[ch - 1][c]);
    cats_vorbis__mdct(signal, table, n, spectra + (size_t)c * half, work);
  }
}
static unsigned cats_vorbis__rate_pick(const cats_vorbis__rate_row *r, double lambda)
{
  unsigned q, best = r->lo;
  double score = r->weight * r->candidate[best].error + lambda * r->candidate[best].cost;
  for (q = r->lo + 1; q <= r->hi; q++) {
    double v = r->weight * r->candidate[q].error + lambda * r->candidate[q].cost;
    if (v < score || (v == score && r->candidate[q].cost < r->candidate[best].cost)) {
      best = q;
      score = v;
    }
  }
  return best;
}
static size_t cats_vorbis__rate_total(cats_vorbis__rate_row *rows, size_t count, double lambda, int commit)
{
  size_t i, total = 0;
  /* The caller has checked the sum of all per-row maximum costs. */
  for (i = 0; i < count; i++) {
    unsigned q = cats_vorbis__rate_pick(rows + i, lambda);
    total += rows[i].candidate[q].cost;
    if (commit)rows[i].chosen = q;
  }
  return total;
}
static size_t cats_vorbis__rate_minimum(cats_vorbis__rate_row *rows, size_t count)
{
  size_t i, total = 0;
  for (i = 0; i < count; i++) {
    cats_vorbis__rate_row *r = rows + i;
    unsigned q, best = r->lo;
    for (q = r->lo + 1; q <= r->hi; q++)if (r->candidate[q].cost < r->candidate[best].cost ||
                                              (r->candidate[q].cost == r->candidate[best].cost && r->candidate[q].error < r->candidate[best].error))best = q;
    r->chosen = best;
    total += r->candidate[best].cost;
  }
  return total;
}
static int cats_vorbis__rate_encode(const float *f, const int16_t *s, size_t scalar_samples,
                                    const cats_vorbis_config *cfg, unsigned small, unsigned min_quality, size_t max_bytes,
                                    const cats_vorbis_rate_frame *plan, size_t plan_count, uint8_t **out, size_t *bytes,
                                    cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats,
                                    cats_vorbis_rate_stats *rate_stats, cats_vorbis_rate_trace **trace)
{
  cats_vorbis__buffer result = {NULL, 0, 0, 0};
  cats_vorbis__writer packet = {{NULL, 0, 0, 0}, 0};
  cats_vorbis_stats st = {0, 0, 0, 0, 0, 0, 0};
  cats_vorbis_window_stats ws = {0, 0, 0, 0};
  cats_vorbis_rate_stats rs = {0, 0, 0, 0, 0, {0}, 0};
  cats_vorbis__rate_row *rows = NULL;
  cats_vorbis_rate_trace *tr = NULL;
  cats_vorbis_rate_window *windows = NULL;
  unsigned large, ch, sl, ll;
  size_t frames, p, packets = 0, minsum = 0, maxsum = 0, total, budget;
  int16_t *q = NULL;
  double *storage = NULL,*table,*signal,*work,*spectra,*curve;
  double upper = 1, lower = 0;
  uint32_t serial, sequence = 0;
  int rc = -2;
  if (!cfg || !out || !bytes || (!plan && plan_count) || (plan && !plan_count) || (trace && !stats && !rate_stats) || min_quality > cfg->quality)return -1;
  rc = cats_vorbis__rate_schedule(f, s, scalar_samples, cfg, small, &windows, &packets, &ws.transients);
  if (rc)return rc;
  rc = -2;
  large = cfg->block_size ? cfg->block_size : 2048;
  ch = cfg->channels;
  frames = scalar_samples / ch;
  sl = cats_vorbis__ilog(small) -1;
  ll = cats_vorbis__ilog(large) -1;
  if (plan && plan_count != packets) {
    rc = -1;
    goto done;
  }
  if (packets > SIZE_MAX / sizeof(*rows) || packets > SIZE_MAX / sizeof(*tr) || packets > SIZE_MAX / 11)goto done;
  rows = (cats_vorbis__rate_row*)calloc(packets, sizeof(*rows));
  storage = (double*)malloc((size_t)large * (7 + ch) * sizeof(double));
  q = (int16_t*)malloc((size_t)ch * large / 2 * sizeof(*q));
  if (!rows || !storage || !q)goto done;
  if (trace) {
    tr = (cats_vorbis_rate_trace*)malloc(packets * sizeof(*tr));
    if (!tr)goto done;
  }
  table = storage;
  signal = table + 3 * large;
  work = signal + large;
  spectra = work + 2 * large;
  curve = spectra + (size_t)ch * large / 2;
  for (p = 0; p < packets; p++) {
    cats_vorbis__rate_row *r = rows + p;
    r->center = windows[p].center;
    r->n = windows[p].block_size;
    r->prev = windows[p].prev_block_size;
    r->next = windows[p].next_block_size;
    r->lo = plan ? plan[p].min_quality : min_quality;
    r->hi = plan ? plan[p].max_quality : cfg->quality;
    r->weight = plan ? plan[p].weight : 1;
    if (r->lo < min_quality || r->hi > cfg->quality || r->lo > r->hi || !r->weight) {
      rc = -1;
      goto done;
    }
  }
  free(windows);
  windows = NULL;
  st.samples = frames;
  st.block_size = large;
  serial = cfg->serial ? cfg->serial : UINT32_C(0x43415453);
  cats_vorbis__identification_ex(&packet, cfg->sample_rate, ch, sl, ll);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 1, 0, 1, &st))goto done;
  cats_vorbis__comment(&packet);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 0, 0, 1, &st))goto done;
  cats_vorbis__setup_windows(&packet, sl, ll, ch == 2, NULL);
  if (cats_vorbis__emit(&result, &packet, serial, &sequence, 0, 0, 0, 1, &st))goto done;
  rs.header_bytes = result.n;
  rs.packets = packets;
  for (p = 0; p < packets; p++) {
    cats_vorbis__rate_row *r = rows + p;
    unsigned j;
    size_t mn = SIZE_MAX, mx = 0;
    cats_vorbis__rate_spectra(f, s, frames, ch, small, r, table, signal, work, spectra);
    for (j = r->lo; j <= r->hi; j++) {
      cats_vorbis__rate_candidate *v = &r->candidate[j];
      double w;
      if (cats_vorbis__rate_packet(&packet, spectra, curve, q, ch, small, large, r, j, &v->error, NULL, NULL))goto done;
      v->cost = cats_vorbis__page_cost(packet.b.n);
      if (v->cost < mn)mn = v->cost;
      if (v->cost > mx)mx = v->cost;
      w = r->weight * v->error;
      if (w + 1 > upper)upper = w + 1;
      rs.candidates++;
    }
    if (mx > SIZE_MAX - maxsum)goto done;
    minsum += mn;
    maxsum += mx;
  }
  if (maxsum > SIZE_MAX - rs.header_bytes)goto done;
  rs.minimum_bytes = rs.header_bytes + minsum;
  if (max_bytes && max_bytes < rs.minimum_bytes) {
    rc = -3;
    goto done;
  }
  budget = max_bytes ? max_bytes - rs.header_bytes : maxsum;
  total = cats_vorbis__rate_total(rows, packets, 0, 1);
  if (total > budget) {
    unsigned iteration;
    /* At upper every integer-byte saving dominates the full weighted
     * error of any one packet. Thus a feasible min-size choice exists. */
    if (cats_vorbis__rate_total(rows, packets, upper, 0) <= budget) {
      for (iteration = 0; iteration < 56; iteration++) {
        double mid = lower + (upper - lower) * 0.5;
        if (cats_vorbis__rate_total(rows, packets, mid, 0) > budget)lower = mid;
        else upper = mid;
      }
      total = cats_vorbis__rate_total(rows, packets, upper, 1);
    }
    /* Integer minimum fallback also protects the feasible-budget
     * guarantee from floating-point score ties/roundoff. */
    if (total > budget)total = cats_vorbis__rate_minimum(rows, packets);
  }
  /* Spend spare bytes on any individual improvement; never exceed cap. */
  for (p = 0; p < packets; p++) {
    cats_vorbis__rate_row *r = rows + p;
    unsigned j, best = r->chosen;
    size_t available = budget - total + r->candidate[best].cost;
    for (j = r->lo; j <= r->hi; j++)if (r->candidate[j].cost <= available &&
                                          (r->candidate[j].error < r->candidate[best].error ||
                                           (r->candidate[j].error == r->candidate[best].error && r->candidate[j].cost < r->candidate[best].cost)))best = j;
    total = total - r->candidate[r->chosen].cost + r->candidate[best].cost;
    r->chosen = best;
  }
  for (p = 0; p < packets; p++) {
    cats_vorbis__rate_row *r = rows + p;
    double err;
    size_t old = result.n;
    unsigned chosen = r->chosen;
    cats_vorbis__rate_spectra(f, s, frames, ch, small, r, table, signal, work, spectra);
    if (cats_vorbis__rate_packet(&packet, spectra, curve, q, ch, small, large, r, chosen, &err, &st, &ws))goto done;
    if (cats_vorbis__emit(&result, &packet, serial, &sequence, r->center >= frames ? frames : r->center, 0, p + 1 == packets, 0, &st))goto done;
    if (result.n - old != r->candidate[chosen].cost)goto done;
    if (tr) {
      tr[p].center = r->center;
      tr[p].page_bytes = result.n - old;
      tr[p].block_size = r->n;
      tr[p].quality = chosen;
      tr[p].weight = r->weight;
      tr[p].spectral_sse = err;
    }
    rs.weighted_spectral_sse += err * r->weight;
    rs.quality_hist[chosen]++;
    st.packets++;
  }
  if (result.n != rs.header_bytes + total || (max_bytes && result.n > max_bytes))goto done;
  st.bytes = rs.selected_bytes = result.n;
  *out = result.p;
  *bytes = result.n;
  result.p = NULL;
  if (stats) * stats = st;
  if (window_stats) * window_stats = ws;
  if (rate_stats) * rate_stats = rs;
  if (trace) {
    *trace = tr;
    tr = NULL;
  }
  rc = 0;
done: free(windows);
  free(rows);
  free(tr);
  free(storage);
  free(q);
  free(packet.b.p);
  free(result.p);
  return rc;
}
static inline int cats_vorbis_encode_s16_ogg_rate(const int16_t *pcm, size_t n, const cats_vorbis_config *cfg,
    unsigned short_block, unsigned min_quality, size_t max_bytes, const cats_vorbis_rate_frame *plan, size_t plan_count,
    uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats,
    cats_vorbis_rate_stats *rate_stats, cats_vorbis_rate_trace **trace)
{
  return cats_vorbis__rate_encode(NULL, pcm, n, cfg, short_block, min_quality, max_bytes, plan, plan_count, out, bytes, stats, window_stats, rate_stats, trace);
}
static inline int cats_vorbis_encode_f32_ogg_rate(const float *pcm, size_t n, const cats_vorbis_config *cfg,
    unsigned short_block, unsigned min_quality, size_t max_bytes, const cats_vorbis_rate_frame *plan, size_t plan_count,
    uint8_t **out, size_t *bytes, cats_vorbis_stats *stats, cats_vorbis_window_stats *window_stats,
    cats_vorbis_rate_stats *rate_stats, cats_vorbis_rate_trace **trace)
{
  return cats_vorbis__rate_encode(pcm, NULL, n, cfg, short_block, min_quality, max_bytes, plan, plan_count, out, bytes, stats, window_stats, rate_stats, trace);
}

/* v1418: independent Vorbis I decoder, Xiph specification sections 3,4,7,8.
 * Floor1, mapping0, residue0/1/2, all codebook layouts and short/long windows.
 * Strict packet integrity policy (no truncated-packet peeling/concealment).
 * The setup and PCM buffers have explicit resource limits. No library calls
 * beyond the C runtime and libm. Original implementation, MPL-2.0. */
typedef struct {
  unsigned sample_rate, channels, short_block, long_block;
  size_t packets, pages, frames, coupled_packets, short_packets, long_packets;
} cats_vorbis_decode_info;
typedef struct {
  const uint8_t *p;
  size_t n, pos;
  unsigned bit;
  int bad;
} cats_vorbis__reader;
static inline uint32_t cats_vorbis__read(cats_vorbis__reader *r, unsigned n)
{
  uint32_t v = 0;
  unsigned i;
  if (r->bad || n > 32) {
    r->bad = 1;
    return 0;
  }
  for (i = 0; i < n; i++) {
    if (r->pos >= r->n) {
      r->bad = 1;
      return 0;
    }
    v |= (uint32_t)((r->p[r->pos] >> r->bit) & 1u) << i;
    if (++r->bit == 8) {
      r->bit = 0;
      r->pos++;
    }
  }
  return v;
}
static inline uint64_t cats_vorbis__le(const uint8_t *p, unsigned n)
{
  uint64_t v = 0;
  unsigned i;
  for (i = 0; i < n; i++)v |= (uint64_t)p[i] << (8 * i);
  return v;
}
static inline int cats_vorbis__sig(const uint8_t *p, size_t n, unsigned type)
{
  return p && n >= 7 && p[0] == type && !memcmp(p + 1, "vorbis", 6);
}
typedef struct {
  int32_t child[2];
} cats_vorbis__node;
typedef struct {
  unsigned dim, entries, used, nodes, lookup, values, seq;
  double min, delta;
  cats_vorbis__node *tree;
  uint16_t *mult;
} cats_vorbis__decbook;
typedef struct {
  unsigned parts, n, mul;
  uint8_t pc[31], dim[16], bits[16], master[16], lo[65], hi[65], order[65];
  int16_t sub[16][8];
  uint16_t x[65];
} cats_vorbis__decfloor;
typedef struct {
  unsigned type, begin, end, part, classes, classbook;
  int16_t book[64][8];
} cats_vorbis__decres;
typedef struct {
  unsigned submaps, couples;
  uint8_t mag[256], ang[256], mux[8], floor[16], residue[16];
} cats_vorbis__decmap;
typedef struct {
  unsigned longblock, map;
} cats_vorbis__decmode;
static inline double cats_vorbis__win(unsigned i, unsigned n)
{
  double s = sin(1.57079632679489661923 * (i + 0.5) / n);
  return sin(1.57079632679489661923 * s * s);
}
/* Per-stream tables for short and long blocks. Keep phase expressions
 * identical to the direct transform, including the window rounding. */
static inline double *cats_vorbis__rotation(unsigned n)
{
  const double pi = 3.14159265358979323846264338327950288;
  double offset = (double)n / 4 + 0.5;
  double *p = (double *)malloc((size_t)(3 * n + n / 2) * sizeof(double));
  if (!p) return NULL;
  for (unsigned i = 0; i < n / 2; i++) {
    double a = 2 * pi * offset * i / n;
    p[2*i] = cos(a);
    p[2*i+1] = sin(a);
    p[3*n+i] = cats_vorbis__win(i, n / 2);
  }
  for (unsigned i = 0; i < n; i++) {
    double a = pi * (i + offset) / n;
    p[n+2*i] = cos(a);
    p[n+2*i+1] = sin(a);
  }
  return p;
}
typedef struct cats_vorbis_decoder {
  cats_vorbis_decode_info info;
  unsigned nb, nf, nr, nm, nd, prev_n, prev_next;
  size_t setup_bytes;
  cats_vorbis__decbook book[256];
  cats_vorbis__decfloor floor[64];
  cats_vorbis__decres res[64];
  cats_vorbis__decmap map[64];
  cats_vorbis__decmode mode[64];
  double *spec,*curve,*time,*prev,*fft, *rotation[2];
  uint8_t *classes;
} cats_vorbis_decoder;
static inline void cats_vorbis_decoder_free(cats_vorbis_decoder *d)
{
  unsigned i;
  if (!d)return;
  for (i = 0; i < d->nb; i++) {
    free(d->book[i].tree);
    free(d->book[i].mult);
  }
  free(d->spec);
  free(d->curve);
  free(d->time);
  free(d->prev);
  free(d->fft);
  free(d->rotation[0]);
  free(d->rotation[1]);
  free(d->classes);
  free(d);
}
static inline void *cats_vorbis__setup_alloc(cats_vorbis_decoder *d, size_t n, size_t size)
{
  void *p;
  const size_t cap = (size_t)64 * 1024 * 1024;
  if (!size || n > (cap - d->setup_bytes) / size)return NULL;
  p = calloc(n, size);
  if (p)d->setup_bytes += n * size;
  return p;
}
static inline double cats_vorbis__unpack(uint32_t u)
{
  double v = ldexp((double)(u & 0x1fffffu), (int)((u >> 21) & 1023u) -788);
  return u >> 31 ? -v : v;
}
static inline int cats_vorbis__pow_le(unsigned base, unsigned exp, unsigned limit)
{
  unsigned x = 1;
  while (exp--) {
    if (base && x > limit / base)return 0;
    x *= base;
  }
  return x <= limit;
}
static inline unsigned cats_vorbis__lookup1(unsigned entries, unsigned dim)
{
  unsigned lo = 1, hi = entries;
  while (lo < hi) {
    unsigned m = lo + (hi - lo + 1) / 2;
    if (cats_vorbis__pow_le(m, dim, entries))lo = m;
    else hi = m - 1;
  }
  return lo;
}
static int cats_vorbis__dec_book(cats_vorbis_decoder *d, cats_vorbis__reader *r, cats_vorbis__decbook *b)
{
  uint8_t *len = NULL, available[33] = {0};
  uint32_t prefix[33] = {0};
  unsigned i, j, used = 0;
  int rc = -1;
  if (cats_vorbis__read(r, 24) != 0x564342)return -1;
  b->dim = cats_vorbis__read(r, 16);
  b->entries = cats_vorbis__read(r, 24);
  if (r->bad || !b->dim || b->dim > 256 || !b->entries || b->entries > 1048576)return -1;
  len = (uint8_t*)calloc(b->entries, 1);
  if (!len)return -1;
  if (cats_vorbis__read(r, 1)) {
    unsigned l = cats_vorbis__read(r, 5) +1;
    i = 0;
    while (i < b->entries && !r->bad) {
      unsigned n;
      if (l > 32)goto done;
      n = cats_vorbis__read(r, cats_vorbis__ilog(b->entries - i));
      if (n > b->entries - i)goto done;
      memset(len + i, (int)l, n);
      i += n;
      l++;
    }
  } else {
    unsigned sparse = cats_vorbis__read(r, 1);
    for (i = 0; i < b->entries && !r->bad; i++)if (!sparse || cats_vorbis__read(r, 1))len[i] = (uint8_t)(cats_vorbis__read(r, 5) +1);
  }
  if (r->bad)goto done;
  for (i = 0; i < b->entries; i++)used += len[i] != 0;
  if (!used)goto done;
  b->used = used;
  /* A complete binary tree needs used-1 internal nodes. Reserve 32 more
   * for the single-entry exception and reject malformed overgrowth. */
  b->tree = (cats_vorbis__node*)cats_vorbis__setup_alloc(d, (size_t)used + 32, sizeof(*b->tree));
  if (!b->tree)goto done;
  b->nodes = 1;
  available[0] = 1;
  for (i = 0; i < b->entries; i++)if (len[i]) {
      unsigned l = len[i], depth = l, node = 0;
      uint32_t code;
      while (depth && !available[depth])depth--;
      if (!available[depth])goto done;
      code = prefix[depth];
      available[depth] = 0;
      while (depth < l) {
        code <<= 1;
        depth++;
        prefix[depth] = code | 1u;
        available[depth] = 1;
      }
      for (j = l; j > 0; j--) {
        unsigned bit = (code >> (j - 1)) & 1u;
        int32_t *child = &b->tree[node].child[bit];
        if (j == 1) {
          if (*child)goto done;
          *child = -(int32_t)(i + 1);
        } else {
          if (*child < 0)goto done;
          if (!*child) {
            if (b->nodes >= used + 32)goto done;
            *child = (int32_t)b->nodes++;
          }
          node = (unsigned) * child;
        }
      }
    }
  if (used != 1)for (i = 0; i <= 32; i++)if (available[i])goto done;
  b->lookup = cats_vorbis__read(r, 4);
  if (b->lookup > 2)goto done;
  if (b->lookup) {
    unsigned bits;
    b->min = cats_vorbis__unpack(cats_vorbis__read(r, 32));
    b->delta = cats_vorbis__unpack(cats_vorbis__read(r, 32));
    bits = cats_vorbis__read(r, 4) +1;
    b->seq = cats_vorbis__read(r, 1);
    if (b->lookup == 1)b->values = cats_vorbis__lookup1(b->entries, b->dim);
    else {
      if (b->entries > UINT32_MAX / b->dim)goto done;
      b->values = b->entries * b->dim;
    }
    if (r->bad || !isfinite(b->min) || !isfinite(b->delta) || b->values > 16777216)goto done;
    b->mult = (uint16_t*)cats_vorbis__setup_alloc(d, b->values, sizeof(*b->mult));
    if (!b->mult)goto done;
    for (i = 0; i < b->values && !r->bad; i++)b->mult[i] = (uint16_t)cats_vorbis__read(r, bits);
  }
  if (!r->bad)rc = 0;
done: free(len);
  return rc;
}
static inline int cats_vorbis__symbol(cats_vorbis__reader *r, const cats_vorbis__decbook *b)
{
  unsigned n = 0, i;
  for (i = 0; i < 32 && !r->bad; i++) {
    int32_t c = b->tree[n].child[cats_vorbis__read(r, 1)];
    if (r->bad || !c)break;
    if (c < 0)return (int)(-c - 1);
    n = (unsigned)c;
  }
  r->bad = 1;
  return -1;
}
static int cats_vorbis__vector(cats_vorbis__reader *r, const cats_vorbis__decbook *b, double *out)
{
  int entry = cats_vorbis__symbol(r, b);
  unsigned i, e;
  double last = 0;
  if (entry < 0 || !b->lookup)return -1;
  e = (unsigned)entry;
  for (i = 0; i < b->dim; i++) {
    unsigned ix = b->lookup == 1 ? e % b->values : e * b->dim + i;
    if (b->lookup == 1)e /= b->values;
    out[i] = b->min + b->mult[ix] * b->delta + last;
    if (!isfinite(out[i]) || fabs(out[i]) > 1e20)return -1;
    if (b->seq)last = out[i];
  }
  return 0;
}
static int cats_vorbis__dec_floor(cats_vorbis_decoder *d, cats_vorbis__reader *r, cats_vorbis__decfloor *f)
{
  unsigned i, j, maxc = 0, classes = 0, rangebits;
  if (cats_vorbis__read(r, 16) != 1)return -1; /* legacy floor0 not supported */
  f->parts = cats_vorbis__read(r, 5);
  for (i = 0; i < f->parts; i++) {
    f->pc[i] = (uint8_t)cats_vorbis__read(r, 4);
    if (f->pc[i] >= maxc)maxc = f->pc[i] + 1;
  }
  for (i = 0; i < maxc; i++) {
    f->dim[i] = (uint8_t)(cats_vorbis__read(r, 3) +1);
    f->bits[i] = (uint8_t)cats_vorbis__read(r, 2);
    if (f->bits[i]) {
      f->master[i] = (uint8_t)cats_vorbis__read(r, 8);
      if (f->master[i] >= d->nb)return -1;
    }
    for (j = 0; j < (1u << f->bits[i]); j++) {
      f->sub[i][j] = (int16_t)((int)cats_vorbis__read(r, 8) -1);
      if (f->sub[i][j] >= (int)d->nb)return -1;
    }
  }
  f->mul = cats_vorbis__read(r, 2) +1;
  rangebits = cats_vorbis__read(r, 4);
  f->x[0] = 0;
  f->x[1] = (uint16_t)(1u << rangebits);
  f->n = 2;
  for (i = 0; i < f->parts; i++)classes += f->dim[f->pc[i]];
  if (classes > 63)return -1;
  for (i = 0; i < classes; i++)f->x[f->n++] = (uint16_t)cats_vorbis__read(r, rangebits);
  for (i = 0; i < f->n; i++) {
    unsigned lo = 0, hi = 1, k;
    f->order[i] = (uint8_t)i;
    for (j = 0; j < i; j++) {
      if (f->x[i] == f->x[j])return -1;
      if (f->x[j] < f->x[i] && f->x[j] > f->x[lo])lo = j;
      if (f->x[j] > f->x[i] && f->x[j] < f->x[hi])hi = j;
    }
    f->lo[i] = (uint8_t)lo;
    f->hi[i] = (uint8_t)hi;
    k = i;
    while (k && f->x[f->order[k - 1]] > f->x[i]) {
      f->order[k] = f->order[k - 1];
      k--;
    }
    f->order[k] = (uint8_t)i;
  }
  return r->bad ? -1 : 0;
}
static int cats_vorbis__dec_res(cats_vorbis_decoder *d, cats_vorbis__reader *r, cats_vorbis__decres *z)
{
  unsigned i, j, mask[64];
  z->type = cats_vorbis__read(r, 16);
  z->begin = cats_vorbis__read(r, 24);
  z->end = cats_vorbis__read(r, 24);
  z->part = cats_vorbis__read(r, 24) +1;
  z->classes = cats_vorbis__read(r, 6) +1;
  z->classbook = cats_vorbis__read(r, 8);
  if (z->type > 2 || z->end < z->begin || z->classbook >= d->nb)return -1;
  for (i = 0; i < z->classes; i++) {
    mask[i] = cats_vorbis__read(r, 3);
    if (cats_vorbis__read(r, 1))mask[i] |= cats_vorbis__read(r, 5) << 3;
  }
  for (i = 0; i < z->classes; i++)for (j = 0; j < 8; j++) {
      z->book[i][j] = -1;
      if (mask[i] & (1u << j)) {
        unsigned b = cats_vorbis__read(r, 8);
        if (b >= d->nb || !d->book[b].lookup)return -1;
        z->book[i][j] = (int16_t)b;
      }
    }
  return r->bad ? -1 : 0;
}
static int cats_vorbis__dec_map(cats_vorbis_decoder *d, cats_vorbis__reader *r, cats_vorbis__decmap *m)
{
  unsigned i, ch = d->info.channels, bits = cats_vorbis__ilog(ch - 1);
  if (cats_vorbis__read(r, 16))return -1;
  m->submaps = cats_vorbis__read(r, 1) ? cats_vorbis__read(r, 4) +1 : 1;
  m->couples = cats_vorbis__read(r, 1) ? cats_vorbis__read(r, 8) +1 : 0;
  for (i = 0; i < m->couples; i++) {
    unsigned a = cats_vorbis__read(r, bits), b = cats_vorbis__read(r, bits);
    if (a == b || a >= ch || b >= ch)return -1;
    m->mag[i] = (uint8_t)a;
    m->ang[i] = (uint8_t)b;
  }
  if (cats_vorbis__read(r, 2))return -1;
  if (m->submaps > 1)for (i = 0; i < ch; i++) {
      m->mux[i] = (uint8_t)cats_vorbis__read(r, 4);
      if (m->mux[i] >= m->submaps)return -1;
    }
  for (i = 0; i < m->submaps; i++) {
    (void)cats_vorbis__read(r, 8);
    m->floor[i] = (uint8_t)cats_vorbis__read(r, 8);
    m->residue[i] = (uint8_t)cats_vorbis__read(r, 8);
    if (m->floor[i] >= d->nf || m->residue[i] >= d->nr)return -1;
  }
  return r->bad ? -1 : 0;
}
/* ID and setup are complete Vorbis header packets (including 7-byte prefix).
 * Returns 0 success; -1 unsupported/malformed/resource limit. *out untouched
 * on failure. One context per stream, no global mutable state. */
static inline int cats_vorbis_decoder_init(const uint8_t *id, size_t id_n, const uint8_t *setup, size_t setup_n, cats_vorbis_decoder **out)
{
  cats_vorbis_decoder *d;
  cats_vorbis__reader r;
  unsigned a, b, i, ch, n, nt;
  if (!out || !cats_vorbis__sig(id, id_n, 1) || id_n < 30 || !cats_vorbis__sig(setup, setup_n, 5) || setup_n > 16u * 1024 * 1024)return -1;
  ch = id[11];
  a = id[28] & 15;
  b = id[28] >> 4;
  if (cats_vorbis__le(id + 7, 4) || !ch || ch > 8 || !cats_vorbis__le(id + 12, 4) || cats_vorbis__le(id + 12, 4) > 384000 || a < 6 || b > 13 || a > b || !(id[29] & 1))return -1;
  d = (cats_vorbis_decoder*)calloc(1, sizeof(*d));
  if (!d)return -1;
  d->info.channels = ch;
  d->info.sample_rate = (unsigned)cats_vorbis__le(id + 12, 4);
  d->info.short_block = 1u << a;
  d->info.long_block = n = 1u << b;
  r.p = setup + 7;
  r.n = setup_n - 7;
  r.pos = 0;
  r.bit = 0;
  r.bad = 0;
  d->nb = cats_vorbis__read(&r, 8) +1;
  for (i = 0; i < d->nb; i++)if (cats_vorbis__dec_book(d, &r, &d->book[i]))goto fail;
  nt = cats_vorbis__read(&r, 6) +1;
  for (i = 0; i < nt; i++)if (cats_vorbis__read(&r, 16))goto fail;
  d->nf = cats_vorbis__read(&r, 6) +1;
  for (i = 0; i < d->nf; i++)if (cats_vorbis__dec_floor(d, &r, &d->floor[i]))goto fail;
  d->nr = cats_vorbis__read(&r, 6) +1;
  for (i = 0; i < d->nr; i++)if (cats_vorbis__dec_res(d, &r, &d->res[i]))goto fail;
  d->nm = cats_vorbis__read(&r, 6) +1;
  for (i = 0; i < d->nm; i++)if (cats_vorbis__dec_map(d, &r, &d->map[i]))goto fail;
  d->nd = cats_vorbis__read(&r, 6) +1;
  for (i = 0; i < d->nd; i++) {
    d->mode[i].longblock = cats_vorbis__read(&r, 1);
    if (cats_vorbis__read(&r, 16) || cats_vorbis__read(&r, 16))goto fail;
    d->mode[i].map = cats_vorbis__read(&r, 8);
    if (d->mode[i].map >= d->nm)goto fail;
  }
  if (!cats_vorbis__read(&r, 1) || r.bad)goto fail;
  d->spec = (double*)calloc((size_t)ch * n / 2, sizeof(double));
  d->curve = (double*)malloc((size_t)ch * n / 2 * sizeof(double));
  d->time = (double*)malloc((size_t)ch * n * sizeof(double));
  d->prev = (double*)malloc((size_t)ch * n / 2 * sizeof(double));
  d->rotation[0] = cats_vorbis__rotation(d->info.short_block);
  d->rotation[1] = cats_vorbis__rotation(n);
  if (!d->rotation[0] || !d->rotation[1]) goto fail;
  d->fft = (double*)malloc((size_t)2 * n * sizeof(double));
  d->classes = (uint8_t*)malloc((size_t)ch * (n / 2 + 256));
  if (!d->spec || !d->curve || !d->time || !d->prev || !d->fft || !d->classes)goto fail;
  *out = d;
  return 0;
fail: cats_vorbis_decoder_free(d);
  return -1;
}
static inline void cats_vorbis_decoder_info(const cats_vorbis_decoder *d, cats_vorbis_decode_info *info)
{
  if (d && info) * info = d->info;
}
static inline void cats_vorbis_decoder_reset(cats_vorbis_decoder *d)
{
  if (d) {
    d->prev_n = 0;
    d->prev_next = 0;
    d->info.frames = d->info.packets = d->info.coupled_packets = d->info.short_packets = d->info.long_packets = 0;
  }
}
static int cats_vorbis__floor_read(cats_vorbis_decoder *d, cats_vorbis__reader *r, const cats_vorbis__decfloor *f, unsigned n, double *curve)
{
  static const unsigned ranges[4] = {256, 128, 86, 64};
  unsigned range = ranges[f->mul - 1], i, j, k = 2;
  int y[65] = {0};
  uint8_t active[65] = {1, 1};
  if (!cats_vorbis__read(r, 1))return r->bad ? -1 : 0;
  y[0] = (int)cats_vorbis__read(r, cats_vorbis__ilog(range - 1));
  y[1] = (int)cats_vorbis__read(r, cats_vorbis__ilog(range - 1));
  if (y[0] >= (int)range || y[1] >= (int)range)return -1;
  for (i = 0; i < f->parts; i++) {
    unsigned c = f->pc[i], b = f->bits[c], mask = (1u << b) -1;
    int val = 0;
    if (b) {
      val = cats_vorbis__symbol(r, &d->book[f->master[c]]);
      if (val < 0)return -1;
    }
    for (j = 0; j < f->dim[c]; j++) {
      int bk = f->sub[c][(unsigned)val & mask];
      val = (int)((unsigned)val >> b);
      y[k] = bk < 0 ? 0 : cats_vorbis__symbol(r, &d->book[bk]);
      if (y[k] < 0 || y[k] >= (int)range)return -1;
      k++;
    }
  }
  if (r->bad)return -1;
  for (i = 2; i < f->n; i++) {
    unsigned l = f->lo[i], h = f->hi[i];
    int p = cats_vorbis__floor_predict(f->x[l], f->x[h], y[l], y[h], f->x[i]);
    int hi = (int)range - p, lo = p, room = 2 * (hi < lo ? hi : lo), v = y[i];
    if (v) {
      active[l] = active[h] = active[i] = 1;
      if (v >= room)y[i] = hi > lo ? v - lo + p : p - v + hi - 1;
      else y[i] = (v & 1) ? p - (v + 1) / 2 : p + v / 2;
    } else y[i] = p;
    if (y[i] < 0 || y[i] >= (int)range)return -1;
  }
  {
    unsigned prev = 0, x = 0;
    int last = y[0] * (int)f->mul;
    for (i = 1; i < f->n && x < n; i++) {
      unsigned at = f->order[i], x1 = f->x[at];
      int y1, dy, dx, base, rem, err = 0, step;
      if (!active[at])continue;
      y1 = y[at] * (int)f->mul;
      dy = y1 - last;
      dx = (int)(x1 - f->x[prev]);
      base = dy / dx;
      rem = abs(dy) - abs(base) * dx;
      step = dy < 0 ? base - 1 : base + 1;
      for (; x < x1 && x < n; x++) {
        curve[x] = cats_vorbis__floor_db[last];
        err += rem;
        if (err >= dx) {
          err -= dx;
          last += step;
        } else last += base;
      }
      prev = at;
      last = y1;
    }
    for (; x < n; x++)curve[x] = cats_vorbis__floor_db[last];
  }
  return 1;
}
/* Each submap operates on its own channel bundle. Residue2 is a single
 * interleaved vector; residue0 has strided VQ, residue1 sequential VQ. */
static int cats_vorbis__res_read(cats_vorbis_decoder *d, cats_vorbis__reader *r, const cats_vorbis__decres *z,
                                 unsigned bins, const unsigned *chan, unsigned count, const uint8_t *used)
{
  unsigned i, j, p, pass, dim = d->book[z->classbook].dim, vectors = z->type == 2 ? 1 : count;
  unsigned max = bins * (z->type == 2 ? count : 1), begin = z->begin < max ? z->begin : max, end = z->end < max ? z->end : max;
  unsigned parts = (end - begin) / z->part, stride = parts + dim;
  uint8_t active[8] = {0};
  double values[256];
  unsigned any = 0;
  if (!count || !parts)return 0;
  for (i = 0; i < count; i++) {
    active[z->type == 2 ? 0 : i] |= used[chan[i]];
    any |= used[chan[i]];
  }
  if (!any)return 0;
  for (pass = 0; pass < 8; pass++)for (p = 0; p < parts;) {
      if (!pass)for (j = 0; j < vectors; j++)if (active[j]) {
            int s = cats_vorbis__symbol(r, &d->book[z->classbook]);
            unsigned v;
            if (s < 0)return -1;
            v = (unsigned)s;
            for (i = dim; i > 0; i--) {
              d->classes[(size_t)j * stride + p + i - 1] = (uint8_t)(v % z->classes);
              v /= z->classes;
            }
            if (v)return -1;
          }
      for (i = 0; i < dim && p < parts; i++, p++)for (j = 0; j < vectors; j++)if (active[j]) {
            int bk = z->book[d->classes[(size_t)j * stride + p]][pass];
            unsigned off = begin + p * z->part, k, l;
            const cats_vorbis__decbook *b;
            if (bk < 0)continue;
            b = &d->book[bk];
            if (z->type == 0) {
              unsigned step = z->part / b->dim;
              for (k = 0; k < step; k++) {
                if (cats_vorbis__vector(r, b, values))return -1;
                for (l = 0; l < b->dim; l++)d->spec[(size_t)chan[j]*bins + off + k + l * step] += values[l];
              }
            } else {
              for (k = 0; k < z->part; k += b->dim) {
                if (cats_vorbis__vector(r, b, values))return -1;
                for (l = 0; l < b->dim && k + l < z->part; l++) {
                  unsigned at = off + k + l, c = z->type == 2 ? chan[at % count] : chan[j];
                  unsigned bin = z->type == 2 ? at / count : at;
                  d->spec[(size_t)c * bins + bin] += values[l];
                }
              }
            }
          }
    }
  return r->bad ? -1 : 0;
}
/* Inverse MDCT through a zero-padded, phase-rotated positive-sign FFT. */
static void cats_vorbis__imdct(const double *spec, unsigned n, double *out, double *w, const double *p)
{
  const double pi = 3.14159265358979323846264338327950288;
  unsigned i, j, len;
  memset(w + n, 0, (size_t)n * sizeof(*w));
  for (i = 0; i < n / 2; i++) {
    w[2*i] = spec[i] * p[2*i];
    w[2*i+1] = spec[i] * p[2*i+1];
  }
  for (i = 1, j = 0; i < n; i++) {
    unsigned bit = n >> 1;
    for (; j & bit; bit >>= 1)j ^= bit;
    j ^= bit;
    if (i < j) {
      double a = w[2 * i], b = w[2 * i + 1];
      w[2 * i] = w[2 * j];
      w[2 * i + 1] = w[2 * j + 1];
      w[2 * j] = a;
      w[2 * j + 1] = b;
    }
  }
  for (len = 2; len <= n; len <<= 1) {
    unsigned half = len / 2, base;
    double a = 2 * pi / len, wr = cos(a), wi = sin(a);
    for (base = 0; base < n; base += len) {
      double zr = 1, zi = 0;
      for (j = 0; j < half; j++) {
        unsigned u = 2 * (base + j), v = 2 * (base + j + half);
        double ar = w[u], ai = w[u + 1], br = w[v] * zr - w[v + 1] * zi, bi = w[v] * zi + w[v + 1] * zr, next = zr * wr - zi * wi;
        w[u] = ar + br;
        w[u + 1] = ai + bi;
        w[v] = ar - br;
        w[v + 1] = ai - bi;
        zi = zr * wi + zi * wr;
        zr = next;
      }
    }
  }
  for (i = 0; i < n; i++) {
    out[i] = w[2*i] * p[n+2*i] - w[2*i+1] * p[n+2*i+1];
  }
}
/* Decode one complete audio packet to canonical WAVE-order interleaved f32.
 * capacity is scalar floats, not frames; output_frames counts per channel.
 * First packet primes the overlap and returns zero frames. On any failure
 * the preceding overlap and statistics remain intact, output untouched.
 * Caller may reset then prime with an arbitrary packet for seeking. */
static inline int cats_vorbis_decode_packet(cats_vorbis_decoder *d, const uint8_t *packet, size_t bytes,
    double *out, size_t capacity, size_t *output_frames)
{
  static const uint8_t cmap[8][8] = {{0}, {0, 1}, {0, 2, 1}, {0, 1, 2, 3}, {0, 2, 1, 3, 4}, {0, 2, 1, 4, 5, 3}, {0, 2, 1, 5, 6, 4, 3}, {0, 2, 1, 6, 7, 4, 5, 3}};
  cats_vorbis__reader r;
  const cats_vorbis__decmap *m;
  unsigned ch, n, bins, mode, i, j, c, k, prevflag = 1, nextflag = 1, hop;
  unsigned ls, le, rs, re, small;
  uint8_t present[8] = {0}, used[8] = {0};
  if (!d || !packet || !bytes || !output_frames || bytes > 16u * 1024 * 1024)return -1;
  r.p = packet;
  r.n = bytes;
  r.pos = 0;
  r.bit = 0;
  r.bad = 0;
  if (cats_vorbis__read(&r, 1))return -1;
  mode = cats_vorbis__read(&r, cats_vorbis__ilog(d->nd - 1));
  if (mode >= d->nd)return -1;
  ch = d->info.channels;
  small = d->info.short_block;
  n = d->mode[mode].longblock ? d->info.long_block : small;
  bins = n / 2;
  if (d->mode[mode].longblock) {
    prevflag = cats_vorbis__read(&r, 1);
    nextflag = cats_vorbis__read(&r, 1);
  }
  if (r.bad)return -1;
  if (d->prev_n && small != d->info.long_block) {
    if (d->mode[mode].longblock && ((d->prev_n == d->info.long_block) != prevflag))return -1;
    if (d->prev_n == d->info.long_block && ((n == d->info.long_block) != d->prev_next))return -1;
  }
  hop = d->prev_n ? (d->prev_n + n) / 4 : 0;
  if ((hop && (!out || capacity < (size_t)hop * ch)) || hop > SIZE_MAX - d->info.frames)return -1;
  m = &d->map[d->mode[mode].map];
  memset(d->spec, 0, (size_t)ch * bins * sizeof(double));
  for (c = 0; c < ch; c++) {
    int f = cats_vorbis__floor_read(d, &r, &d->floor[m->floor[m->mux[c]]], bins, d->curve + (size_t)c * bins);
    if (f < 0)return -1;
    present[c] = used[c] = (uint8_t)f;
  }
  for (i = 0; i < m->couples; i++)if (used[m->mag[i]] || used[m->ang[i]])used[m->mag[i]] = used[m->ang[i]] = 1;
  for (i = 0; i < m->submaps; i++) {
    unsigned chan[8], count = 0;
    for (c = 0; c < ch; c++)if (m->mux[c] == i)chan[count++] = c;
    if (cats_vorbis__res_read(d, &r, &d->res[m->residue[i]], bins, chan, count, used))return -1;
  }
  for (i = m->couples; i > 0; i--) {
    double *mag = d->spec + (size_t)m->mag[i - 1] * bins,*ang = d->spec + (size_t)m->ang[i - 1] * bins;
    for (k = 0; k < bins; k++) {
      double x = mag[k], a = ang[k];
      if (x > 0) {
        if (a > 0) {
          mag[k] = x;
          ang[k] = x - a;
        } else {
          ang[k] = x;
          mag[k] = x + a;
        }
      } else {
        if (a > 0) {
          mag[k] = x;
          ang[k] = x + a;
        } else {
          ang[k] = x;
          mag[k] = x - a;
        }
      }
    }
  }
  ls = prevflag ? 0 : n / 4 - small / 4;
  le = prevflag ? bins : n / 4 + small / 4;
  rs = nextflag ? bins : 3 * n / 4 - small / 4;
  re = nextflag ? n : 3 * n / 4 + small / 4;
  for (c = 0; c < ch; c++) {
    double *t = d->time + (size_t)c * n,*x = d->spec + (size_t)c * bins;
    if (present[c]) {
      for (k = 0; k < bins; k++) {
        x[k] *= d->curve[(size_t)c * bins + k];
        if (!isfinite(x[k]) || fabs(x[k]) > 1e24)return -1;
      }
      const double *left = d->rotation[le - ls != small / 2] + 6 * (le - ls);
      const double *right = d->rotation[re - rs != small / 2] + 6 * (re - rs);
      cats_vorbis__imdct(x, n, t, d->fft, d->rotation[n != small]);
      memset(t, 0, ls * sizeof(*t));
      for (k = ls; k < le; k++) t[k] *= left[k - ls];
      for (k = rs; k < re; k++) t[k] *= right[re - 1 - k];
      memset(t + re, 0, (n - re) * sizeof(*t));
    } else memset(t, 0, (size_t)n * sizeof(double));
  }
  /* Between the two window centers, aligned across block-size changes. */
  for (c = 0; c < ch; c++)for (j = 0; j < hop; j++) {
      int ix = (int)bins - (int)hop + (int)j;
      double v = 0;
      if (j < d->prev_n / 2)v = d->prev[(size_t)c * (d->prev_n / 2) + j];
      if (ix >= 0 && ix < (int)n)v += d->time[(size_t)c * n + (unsigned)ix];
      out[(size_t)j * ch + cmap[ch - 1][c]] = (double)v;
    }
  for (c = 0; c < ch; c++)memcpy(d->prev + (size_t)c * bins, d->time + (size_t)c * n + bins, (size_t)bins * sizeof(double));
  d->prev_n = n;
  d->prev_next = nextflag;
  d->info.packets++;
  d->info.frames += hop;
  if (m->couples)d->info.coupled_packets++;
  if (d->mode[mode].longblock)d->info.long_packets++;
  else d->info.short_packets++;
  *output_frames = hop;
  return 0;
}

/* Bounded Ogg reader: one non-multiplexed logical Vorbis stream, continued
 * packets and pages containing multiple packets, CRC/sequence/BOS/EOS.
 * The exact EOS granule trims end padding; initial non-EOS granules may trim
 * leading samples. No chained/multiplexed streams, seeking or concealment. */
static inline uint32_t cats_vorbis__page_crc(const uint8_t *p, size_t n)
{
  uint32_t crc = 0;
  size_t i;
  unsigned k;
  for (i = 0; i < n; i++) {
    crc ^= (uint32_t)(i >= 22 && i < 26 ? 0 : p[i]) << 24;
    for (k = 0; k < 8; k++)crc = (crc << 1) ^ ((crc & 0x80000000u) ? 0x04c11db7u : 0);
  }
  return crc;
}
static int cats_vorbis__valid_comment(const uint8_t *p, size_t n)
{
  size_t at = 7;
  uint64_t v, count;
  if (!cats_vorbis__sig(p, n, 3) || n - at < 4)return 0;
  v = cats_vorbis__le(p + at, 4);
  at += 4;
  if (v > n - at)return 0;
  at += (size_t)v;
  if (n - at < 4)return 0;
  count = cats_vorbis__le(p + at, 4);
  at += 4;
  if (count > (n - at) / 4)return 0;
  while (count--) {
    if (n - at < 4)return 0;
    v = cats_vorbis__le(p + at, 4);
    at += 4;
    if (v > n - at)return 0;
    at += (size_t)v;
  }
  return at < n && (p[at] & 1);
}
/* max_frames bounds per-channel returned PCM, zero means 16M frames.
 * Outputs untouched on error. PCM ownership passes to caller on success. */
static inline int cats_vorbis_decode_ogg_f64(const uint8_t *data, size_t bytes, size_t max_frames,
    double **out, size_t *scalar_samples, cats_vorbis_decode_info *info)
{
  cats_vorbis__buffer pkt = {NULL, 0, 0, 0}, pcm = {NULL, 0, 0, 0};
  cats_vorbis_decoder *d = NULL;
  uint8_t id[30];
  double *tmp = NULL;
  size_t at = 0, headers = 0, pages = 0, frames = 0, limit = 0;
  uint32_t serial = 0, seq = 0;
  unsigned pending = 0, eos = 0, have_granule = 0, ch = 0;
  uint64_t goff = 0;
  int rc = -1;
  if (!data || !bytes || !out || !scalar_samples)return -1;
  if (!max_frames)max_frames = 16u * 1024 * 1024;
  while (at < bytes) {
    const uint8_t *p = data + at;
    unsigned seg, i, flags, complete = 0;
    size_t body = 0, head, cur, old_frames = frames;
    uint64_t gran;
    if (eos || bytes - at < 27 || memcmp(p, "OggS", 4) || p[4])goto done;
    flags = p[5];
    seg = p[26];
    head = 27 + seg;
    if (flags & ~7u || head > bytes - at)goto done;
    for (i = 0; i < seg; i++)body += p[27 + i];
    if (body > bytes - at - head)goto done;
    if (cats_vorbis__page_crc(p, head + body) != (uint32_t)cats_vorbis__le(p + 22, 4))goto done;
    if (!pages) {
      if (!(flags & 2) || flags & 1)goto done;
      serial = (uint32_t)cats_vorbis__le(p + 14, 4);
      seq = (uint32_t)cats_vorbis__le(p + 18, 4);
    } else if (flags & 2)goto done;
    if ((uint32_t)cats_vorbis__le(p + 14, 4) != serial || (uint32_t)cats_vorbis__le(p + 18, 4) != seq++ || !!(flags & 1) != pending)goto done;
    gran = cats_vorbis__le(p + 6, 8);
    cur = head;
    for (i = 0; i < seg; i++) {
      unsigned lace = p[27 + i];
      if (pkt.n > 16u * 1024 * 1024 - lace)goto done;
      cats_vorbis__append(&pkt, p + cur, lace);
      cur += lace;
      if (pkt.bad)goto done;
      pending = lace == 255;
      if (pending)continue;
      complete++;
      if (headers < 3) {
        if (headers == 0) {
          if (!cats_vorbis__sig(pkt.p, pkt.n, 1) || pkt.n < 30)goto done;
          memcpy(id, pkt.p, 30);
        } else if (headers == 1) {
          if (!cats_vorbis__valid_comment(pkt.p, pkt.n))goto done;
        } else {
          if (cats_vorbis_decoder_init(id, 30, pkt.p, pkt.n, &d))goto done;
          ch = d->info.channels;
          if (max_frames > SIZE_MAX / (ch * sizeof(double)))goto done;
          limit = max_frames * ch * sizeof(double);
          tmp = (double*)malloc((size_t)d->info.long_block / 2 * ch * sizeof(double));
          if (!tmp)goto done;
        }
        headers++;
      } else {
        size_t got = 0, add;
        if (cats_vorbis_decode_packet(d, pkt.p, pkt.n, tmp, (size_t)d->info.long_block / 2 * ch, &got))goto done;
        add = got * ch * sizeof(double);
        /* permit one page of padding above the requested output cap,
         * but never unbounded allocation. Trim before commit below. */
        if (pcm.n > limit || add > limit - pcm.n) {
          size_t slack = (size_t)d->info.long_block / 2 * ch * sizeof(double);
          if (!(flags & 4) || limit > SIZE_MAX - slack || pcm.n > limit + slack || add > limit + slack - pcm.n)goto done;
        }
        cats_vorbis__append(&pcm, tmp, add);
        if (pcm.bad)goto done;
        frames += got;
      }
      pkt.n = 0;
    }
    if (d && d->info.packets && complete && gran != UINT64_MAX) {
      /* A cut stream may retain a nonzero granule origin. Measure it only
       * on the first page that actually produces PCM, never on EOS. */
      if (!have_granule && frames && !(flags & 4) && gran > frames) goff = gran - frames;
      if (gran < goff) goto done;
      gran -= goff;
      if (gran > frames)gran = frames;
      if (gran < frames) {
        size_t trim = frames - (size_t)gran;
        if (flags & 4) {
          if (gran < old_frames)goto done;
          pcm.n = (size_t)gran * ch * sizeof(double);
        } else if (!have_granule) {
          memmove(pcm.p, pcm.p + trim * ch * sizeof(double), (size_t)gran * ch * sizeof(double));
          pcm.n = (size_t)gran * ch * sizeof(double);
        } else goto done;
        frames = (size_t)gran;
      }
      if (frames || old_frames) have_granule = 1;
    }
    if (pcm.n > limit && d)goto done;
    if (flags & 4) {
      if (pending || !d || !d->info.packets || gran == UINT64_MAX || gran != frames)goto done;
      eos = 1;
    }
    pages++;
    at += head + body;
  }
  if (!eos || headers != 3 || pending || !d)goto done;
  if (!pcm.p) {
    pcm.p = (uint8_t*)malloc(sizeof(double));
    if (!pcm.p)goto done;
  }
  d->info.frames = frames;
  d->info.pages = pages;
  *out = (double*)pcm.p;
  *scalar_samples = frames * ch;
  if (info) * info = d->info;
  pcm.p = NULL;
  rc = 0;
done: free(tmp);
  free(pkt.p);
  free(pcm.p);
  cats_vorbis_decoder_free(d);
  return rc;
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
#ifndef CATS_VORBIS_API_V1
#define CATS_VORBIS_API_V1

/* float32 flavour: rounded from the double result */
static inline int cats_vorbis_decode_ogg(const uint8_t *data, size_t bytes, size_t max_frames,
    float **out, size_t *scalar_samples, cats_vorbis_decode_info *info)
{
  double *d = NULL;
  size_t n = 0;
  if (!out || !scalar_samples)return -1;
  if (cats_vorbis_decode_ogg_f64(data, bytes, max_frames, &d, &n, info))return -1;
  float *f = (float*)malloc(n * sizeof(float) + sizeof(float));
  if (!f) {
    free(d);
    return -1;
  }
  for (size_t i = 0; i < n; i++)f[i] = (float)d[i];
  free(d);
  *out = f;
  *scalar_samples = n;
  return 0;
}

/* Whole-file lossy PCM output. Keep the legacy 16-bit default for callers. */
#ifndef CATS_AUDIO_DECODE_BITS
#define CATS_AUDIO_DECODE_BITS 16
#endif
#if CATS_AUDIO_DECODE_BITS != 16 && CATS_AUDIO_DECODE_BITS != 24 && CATS_AUDIO_DECODE_BITS != 32
#error "CATS_AUDIO_DECODE_BITS must be 16, 24 or 32"
#endif
static inline int cats_vorbis_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_vorbis_decode_info info;
  double *pcm = NULL;
  size_t count = 0, i;
  if (!src || !out) {
    return CATS_ERR_ARG;
  }
  memset(out, 0, sizeof *out);
  if (n < 28 || memcmp(src, "OggS", 4) || !src[26] ||
      (size_t)src[26] > n - 28 || src[27] < 7 ||
      !cats_vorbis__sig(src + 27 + src[26], n - 27 - src[26], 1)) {
    return CATS_ERR_FORMAT;
  }
  /* default cap is 16M frames (~6 min): allow long files (limit ~ 1G frames) */
  if (cats_vorbis_decode_ogg_f64(src, n, (size_t)1 << 30, &pcm, &count, &info)) {
    return CATS_ERR_DECODE;
  }
  out->pcm = (int32_t *)malloc((count ? count : 1) * sizeof *out->pcm);
  if (!out->pcm) {
    free(pcm);
    return CATS_ERR_NOMEM;
  }
  const double scale = (double)(1u << (CATS_AUDIO_DECODE_BITS - 1));
  for (i = 0; i < count; i++) {
    double q = floor((CATS_AUDIO_DECODE_BITS == 16 ? (double)(float)pcm[i] : pcm[i]) * scale + 0.5);
    int32_t sample = (int32_t)(q >= scale ? scale - 1 : q < -scale ? -scale : q == q ? q : 0);
    out->pcm[i] = sample;
  }
  free(pcm);
  out->frames = count / info.channels;
  out->channels = info.channels;
  out->sample_rate = info.sample_rate;
  out->bits = CATS_AUDIO_DECODE_BITS;
  return CATS_OK;
}

/* ---- Streaming decode of Ogg Vorbis: read what you need, seek anywhere ----
 *   cats_vorbis_stream *s = cats_vorbis_stream_open(data, size, &info);   // borrows data; bits = 24
 *   n = cats_vorbis_stream_read(s, 4096, buf);  cats_vorbis_stream_seek(s, frame);  cats_vorbis_stream_close(s);
 * Output equals cats_vorbis_decode_ogg (double) scaled to 24 bit.  The pages are indexed once at open
 * (granule positions, no decoding); a seek re-primes the overlap from the page before the target. */
typedef struct cats_vorbis_stream {
  const uint8_t *src;
  size_t n, npages, pcap, hdr_page, hdr_skip, next_page, prime_page;
  size_t *poff;                 /* page start */
  uint64_t *geff;               /* granule position at the end of the page (carried over -1) */
  uint8_t *pflag;               /* page header flags */
  cats_vorbis_decoder *d;
  cats_vorbis__buffer pkt;
  unsigned ch, rate;
  uint64_t total, pos, wpos, next_pos, goff;   /* goff: granule leads the decoded frame count by this much */
  double *tmp, *win;
  size_t winframes, wincap, tmpcap;
  int first_out;                /* next page decoded is the first one that yields audio */
} cats_vorbis_stream;
static inline void cats_vorbis_stream_close(cats_vorbis_stream *s)
{
  if (s) {
    free(s->poff);
    free(s->geff);
    free(s->pflag);
    free(s->tmp);
    free(s->win);
    free(s->pkt.p);
    cats_vorbis_decoder_free(s->d);
    free(s);
  }
}
/* decode the audio packets of page k (continuing s->pkt); appends raw double frames to *out (grown), returns frames */
static inline int cats_vorbis__stream_page(cats_vorbis_stream *s, size_t k, double **out, size_t *cap, size_t *frames)
{
  const uint8_t *p = s->src + s->poff[k];
  unsigned seg = p[26], i, skip = k == s->hdr_page ? (unsigned)s->hdr_skip : 0, done = 0;
  size_t cur = 27 + seg, got_total = 0;
  if (k == s->hdr_page)
    s->pkt.n = 0;
  for (i = 0; i < seg; i++) {
    unsigned lace = p[27 + i];
    cats_vorbis__append(&s->pkt, p + cur, lace);
    cur += lace;
    if (s->pkt.bad || s->pkt.n > 16u * 1024 * 1024)
      return -1;
    if (lace == 255)
      continue;
    if (done++ < skip) {
      s->pkt.n = 0;
      continue;
    }
    {
      size_t got = 0;
      if (s->pkt.n && cats_vorbis_decode_packet(s->d, s->pkt.p, s->pkt.n, s->tmp, s->tmpcap, &got))
        return -1;
      if ((got_total + got) * s->ch > *cap) {
        size_t nc = (got_total + got) * s->ch * 2 + 8192;
        double *t = (double *)realloc(*out, nc * sizeof(double));
        if (!t)
          return -1;
        *out = t;
        *cap = nc;
      }
      if (got) memcpy(*out + got_total * s->ch, s->tmp, got * s->ch * sizeof(double));
      got_total += got;
    }
    s->pkt.n = 0;
  }
  *frames = got_total;
  return 0;
}
static inline cats_vorbis_stream *cats_vorbis_stream_open(const uint8_t *data, size_t bytes, cats_audio *info)
{
  cats_vorbis_stream *s;
  cats_vorbis__buffer pkt = {NULL, 0, 0, 0};
  uint8_t id[30];
  size_t at = 0, headers = 0, np = 0;
  unsigned pending = 0;
  uint64_t lastg = 0;
  if (!data || bytes < 64 || memcmp(data, "OggS", 4))
    return NULL;
  s = (cats_vorbis_stream *)calloc(1, sizeof *s);
  if (!s)
    return NULL;
  s->src = data;
  s->n = bytes;
  while (at + 27 <= bytes) {
    const uint8_t *p = data + at;
    unsigned seg, i, cplt = 0;
    size_t body = 0, head, cur;
    uint64_t gran;
    if (memcmp(p, "OggS", 4) || p[4])
      break;
    seg = p[26];
    head = 27 + seg;
    if (head > bytes - at)
      break;
    for (i = 0; i < seg; i++)
      body += p[27 + i];
    if (body > bytes - at - head)
      break;
    if (np == s->pcap) {
      size_t nc = s->pcap ? s->pcap * 2 : 1024;
      size_t *a = (size_t *)realloc(s->poff, nc * sizeof *a);
      uint64_t *b;
      uint8_t *c;
      if (!a)
        goto fail;
      s->poff = a;
      b = (uint64_t *)realloc(s->geff, nc * sizeof *b);
      if (!b)
        goto fail;
      s->geff = b;
      c = (uint8_t *)realloc(s->pflag, nc);
      if (!c)
        goto fail;
      s->pflag = c;
      s->pcap = nc;
    }
    gran = cats_vorbis__le(p + 6, 8);
    if (gran != UINT64_MAX)
      lastg = gran;
    s->poff[np] = at;
    s->geff[np] = lastg;
    s->pflag[np] = p[5];
    cur = head;
    for (i = 0; i < seg; i++) {
      unsigned lace = p[27 + i];
      if (headers < 3) {
        cats_vorbis__append(&pkt, p + cur, lace);
        if (pkt.bad || pkt.n > 16u * 1024 * 1024)
          goto fail;
      }
      cur += lace;
      pending = lace == 255;
      if (pending)
        continue;
      cplt++;
      if (headers < 3) {
        if (headers == 0) {
          if (pkt.n < 30 || !cats_vorbis__sig(pkt.p, pkt.n, 1))
            goto fail;
          memcpy(id, pkt.p, 30);
        } else if (headers == 2) {
          if (cats_vorbis_decoder_init(id, 30, pkt.p, pkt.n, &s->d))
            goto fail;
          s->hdr_page = np;
          s->hdr_skip = cplt;      /* packets of that page that are still headers */
        }
        headers++;
        pkt.n = 0;
      }
    }
    np++;
    at += head + body;
    (void)pending;
  }
  free(pkt.p);
  pkt.p = NULL;
  if (headers < 3 || !s->d || np < 2)
    goto fail;
  s->npages = np;
  s->ch = s->d->info.channels;
  s->rate = s->d->info.sample_rate;
  s->total = s->geff[np - 1];
  s->tmpcap = (size_t)s->d->info.long_block / 2 * s->ch;
  s->tmp = (double *)malloc(s->tmpcap * sizeof(double));
  if (!s->tmp || !s->total || s->ch < 1 || s->ch > 8)
    goto fail;
  s->next_page = s->hdr_page;
  s->first_out = 1;
  /* some encoders' granules lead the decoded frame count: measure it on the first audio page */
  s->goff = 0;
  {
    size_t k, r = 0;
    double *raw = NULL, cap0 = 0;
    size_t cap = 0;
    (void)cap0;
    for (k = s->hdr_page; k + 1 < s->npages && !r; k++)
      if (cats_vorbis__stream_page(s, k, &raw, &cap, &r)) {
        free(raw);
        goto fail;
      }
    free(raw);
    if (r && k - 1 + 1 < s->npages && s->geff[k - 1] > r)
      s->goff = s->geff[k - 1] - r;
    cats_vorbis_decoder_reset(s->d);
    s->pkt.n = 0;
  }
  if (s->total <= s->goff || s->total - s->goff > SIZE_MAX)
    goto fail;
  /* The last page uses total directly, unlike intermediate pages. */
  s->total -= s->goff;
  if (info) {
    memset(info, 0, sizeof *info);
    info->frames = (size_t)s->total;
    info->channels = s->ch;
    info->sample_rate = s->rate;
    info->bits = CATS_VORBIS_PCM_BITS;
  }
  return s;
fail:
  free(pkt.p);
  cats_vorbis_stream_close(s);
  return NULL;
}
/* stream position at the end of page k (the last page ends at the stream's total) */
static inline uint64_t cats_vorbis__stream_end(const cats_vorbis_stream *s, size_t k)
{
  if (k + 1 >= s->npages)
    return s->total;
  return s->geff[k] > s->goff ? s->geff[k] - s->goff : 0;
}
/* decode page s->next_page into the window; place it on the stream timeline */
static inline int cats_vorbis__stream_fill(cats_vorbis_stream *s)
{
  double *raw = NULL;
  size_t cap = 0, r = 0, k = s->next_page, lo = 0, keep;
  uint64_t end, start = s->next_pos;
  if (k >= s->npages)
    return -1;
  if (cats_vorbis__stream_page(s, k, &raw, &cap, &r)) {
    free(raw);
    return -1;
  }
  end = cats_vorbis__stream_end(s, k);
  if (s->first_out && r) {
    /* A non-final first audio page can trim encoder priming. If this is
     * also the EOS page, its granule trims padding at the end instead. */
    start = 0;
    lo = !(s->pflag[k] & 4) && r > end ? (size_t)(r - end) : 0;
    s->first_out = 0;
  }
  keep = end > start ? (size_t)(end - start) : 0;
  if (keep > s->wincap) {
    double *t = (double *)realloc(s->win, keep * s->ch * sizeof(double));
    if (!t) {
      free(raw);
      return -1;
    }
    s->win = t;
    s->wincap = keep;
  }
  {
    size_t have = r > lo ? r - lo : 0;
    if (have > keep)
      have = keep;
    if (have)
      memcpy(s->win, raw + lo * s->ch, have * s->ch * sizeof(double));
    if (have < keep)
      memset(s->win + have * s->ch, 0, (keep - have) * s->ch * sizeof(double));
  }
  s->wpos = start;
  s->winframes = keep;
  s->next_pos = start + keep;
  s->next_page = k + 1;
  free(raw);
  return 0;
}
static inline int cats_vorbis_stream_seek(cats_vorbis_stream *s, uint64_t frame)
{
  size_t lo, hi, j, st;
  if (!s)
    return CATS_ERR_ARG;
  s->pos = frame > s->total ? s->total : frame;
  if (s->pos >= s->wpos && s->pos < s->wpos + s->winframes)
    return CATS_OK;
  if (s->pos == s->next_pos && s->next_page < s->npages)
    return CATS_OK;              /* sequential */
  /* first page whose end position is beyond the target */
  lo = s->hdr_page;
  hi = s->npages - 1;
  while (lo < hi) {
    size_t m = lo + (hi - lo) / 2;
    if (cats_vorbis__stream_end(s, m) > s->pos)
      hi = m;
    else
      lo = m + 1;
  }
  j = lo;
  st = j > s->hdr_page ? j - 1 : s->hdr_page;   /* one page of priming */
  while (st > s->hdr_page && (s->pflag[st] & 1))
    st--;                                       /* start on a page that begins a packet */
  cats_vorbis_decoder_reset(s->d);
  s->pkt.n = 0;
  s->winframes = 0;
  s->next_page = st;
  s->first_out = st == s->hdr_page;
  s->next_pos = s->first_out ? 0 : cats_vorbis__stream_end(s, st - 1);
  while (s->next_page < j) {                    /* priming pages: decoded, then discarded */
    if (cats_vorbis__stream_fill(s))
      return CATS_ERR_DECODE;
    if (s->next_page == st + 1 && j > st)
      s->next_pos = cats_vorbis__stream_end(s, st);   /* output of the priming page is not on the timeline */
  }
  s->winframes = 0;
  s->next_pos = j > s->hdr_page ? cats_vorbis__stream_end(s, j - 1) : 0;
  return CATS_OK;
}
static inline uint64_t cats_vorbis_stream_tell(const cats_vorbis_stream *s) { return s ? s->pos : 0; }
/* Returns frames written (< `frames` only at the end or on damaged data); out is interleaved int32, 24 bit. */
/* Read `frames` interleaved double frames (nominal +-1.0, the decoder's own precision); fewer at the end. */
static inline size_t cats_vorbis_stream_read_f64(cats_vorbis_stream *s, size_t frames, double *out)
{
  size_t done = 0;
  const unsigned ch = s ? s->ch : 0;
  while (s && done < frames && s->pos < s->total) {
    if (!(s->pos >= s->wpos && s->pos < s->wpos + s->winframes)) {
      if (s->pos != s->next_pos && cats_vorbis_stream_seek(s, s->pos))
        break;
      while (!(s->pos >= s->wpos && s->pos < s->wpos + s->winframes)) {
        if (s->next_page >= s->npages || cats_vorbis__stream_fill(s))
          return done;
        if (s->wpos > s->pos)
          return done;
      }
    }
    {
      size_t off = (size_t)(s->pos - s->wpos), take = s->winframes - off, i;
      if (take > frames - done)
        take = frames - done;
      for (i = 0; i < take * ch; i++)
        out[done * ch + i] = s->win[off * ch + i];
      done += take;
      s->pos += take;
    }
  }
  return done;
}
/* int32 flavour: CATS_VORBIS_PCM_BITS significant bits (24, or 32 = full-scale int32), rounded and clipped */
static inline size_t cats_vorbis_stream_read(cats_vorbis_stream *s, size_t frames, int32_t *out)
{
  double t[4096];
  const unsigned ch = s ? s->ch : 0;
  const double sc = ldexp(1.0, CATS_VORBIS_PCM_BITS - 1);
  size_t done = 0, per = ch ? sizeof t / sizeof *t / ch : 0;
  while (ch && done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_vorbis_stream_read_f64(s, n, t);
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
static inline size_t cats_vorbis_stream_read_i64(cats_vorbis_stream *s, size_t frames, int64_t *out)
{
  double t[4096];
  const unsigned ch = s ? s->ch : 0;
  size_t done = 0, per = ch ? sizeof t / sizeof *t / ch : 0;
  while (ch && done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_vorbis_stream_read_f64(s, n, t);
    for (size_t i = 0; i < g * ch; i++) {
      double v = t[i] * 9223372036854775808.0;
      out[done * ch + i] = v >= 9223372036854775807.0 ? INT64_MAX : v <= -9223372036854775808.0 ? INT64_MIN : (int64_t)floor(v + 0.5);
    }
    done += g;
    if (g < n) break;
  }
  return done;
}

/* Interleaved signed 16-bit PCM in host byte order. Default channel order
 * is WAVE, as for read_f64. NATIVE_ORDER selects Vorbis mapping-0 order.
 * LOOP rewinds at EOF for streaming reads only. */
enum { CATS_VORBIS_NATIVE_ORDER = 1, CATS_VORBIS_LOOP = 2 };

/* Byte-oriented playback buffer (may be unaligned). Returns actual audio
 * bytes, zero-filling any remainder including an incomplete final frame. */
static inline size_t cats_vorbis_stream_read_s16_bytes(cats_vorbis_stream *s, void *dst,
                                                       size_t bytes, unsigned flags)
{
  static const uint8_t order[8][8] = {
    {0}, {0,1}, {0,2,1}, {0,1,2,3}, {0,2,1,3,4}, {0,2,1,4,5,3},
    {0,2,1,5,6,4,3}, {0,2,1,6,7,4,5,3}
  };
  if (!s || !dst || !s->ch || s->ch > 8) return 0;
  double block[1024];
  unsigned ch = s->ch;
  size_t stride = ch * sizeof(int16_t), done = 0;
  unsigned char *out = (unsigned char *)dst;
  while (bytes - done >= stride) {
    size_t count = (bytes - done) / stride;
    if (count > 1024 / ch) count = 1024 / ch;
    if (s->pos == s->total && (!(flags & CATS_VORBIS_LOOP) || cats_vorbis_stream_seek(s, 0))) break;
    size_t got = cats_vorbis_stream_read_f64(s, count, block);
    if (!got) break;
    for (size_t i = 0; i < got; ++i) {
      for (unsigned c = 0; c < ch; ++c) {
        double x = block[i * ch + ((flags & CATS_VORBIS_NATIVE_ORDER) ? order[ch - 1][c] : c)] * 32768.0;
        int16_t value = x >= 32767 ? 32767 : x <= -32768 ? -32768 :
                      isnan(x) ? 0 : (int16_t)lrint(x);
        memcpy(out + done, &value, sizeof value);
        done += sizeof value;
      }
    }
  }
  if (done < bytes) memset(out + done, 0, bytes - done);
  return done;
}

/* Decode the complete stream, bounded by max_bytes. On success free(*pcm)
 * after use. Frame count is per channel. Only NATIVE_ORDER affects decoding. */
static inline int cats_vorbis_decode_s16_ogg(const uint8_t *data, size_t len, size_t max_bytes,
                                             unsigned flags, int16_t **pcm, size_t *frames,
                                             int *channels, int *rate)
{
  if (!pcm || !frames || !channels || !rate) return CATS_ERR_ARG;
  *pcm = NULL;
  *frames = 0;
  *channels = *rate = 0;
  cats_vorbis_stream *s = cats_vorbis_stream_open(data, len, NULL);
  if (!s) return CATS_ERR_DECODE;
  int rc = CATS_ERR_DECODE;
  if (s->ch && s->ch <= 8 && s->rate && s->rate <= INT32_MAX &&
      s->total <= max_bytes / sizeof(int16_t) / s->ch) {
    size_t bytes = (size_t)s->total * s->ch * sizeof(int16_t);
    int16_t *buf = (int16_t *)malloc(bytes);
    if (!buf) rc = CATS_ERR_NOMEM;
    else if (cats_vorbis_stream_read_s16_bytes(s, buf, bytes, flags & CATS_VORBIS_NATIVE_ORDER) == bytes) {
      *pcm = buf;
      *frames = (size_t)s->total;
      *channels = (int)s->ch;
      *rate = (int)s->rate;
      rc = CATS_OK;
    } else free(buf);
  }
  cats_vorbis_stream_close(s);
  return rc;
}

/* Ogg Vorbis. opt->quality 0-10 (default 5). */
static inline int cats_vorbis_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  cats_vorbis_config c;
  cats_vorbis_stats st;
  int16_t *s16;
  int rc;
  if (!in || !in->pcm || !out || !out_n || !in->channels) {
    return CATS_ERR_ARG;
  }
  memset(&c, 0, sizeof c);
  c.sample_rate = in->sample_rate;
  c.channels = in->channels;
  c.quality = (unsigned)(opt && opt->quality > 0 ? opt->quality : 5);
  c.block_size = 2048;
  c.serial = 0x43415453u;
  s16 = cats__audio_s16(in);
  if (!s16) {
    return CATS_ERR_NOMEM;
  }
  rc = cats_vorbis_encode_s16_ogg(s16, in->frames * in->channels, &c, out, out_n, &st);
  free(s16);
  return rc ? CATS_ERR_ENCODE : CATS_OK;
}

/* ---- Streaming Vorbis in Matroska/WebM (local files) ----
 * Incremental decode of the first A_VORBIS track; only the block table is built at open.
 *   cats_mkva *a = cats_mkva_open(file, n);        // NULL if there is no decodable Vorbis track
 *   cats_mkva_seek(a, frame);                      // exact PCM frame index
 *   size_t got = cats_mkva_read(a, floats, frames);// interleaved float32 (WAVE order), 0 at end */
typedef struct {
  const uint8_t *p;
  size_t n;
  uint64_t start;               /* PCM frames produced by the packets before this one */
} cats_mkva__pkt;

typedef struct {
  unsigned rate, ch;
  uint64_t length;              /* total PCM frames */
  cats_vorbis_decoder *d;
  cats_mkva__pkt *pk;
  size_t count, cap, next;
  double *buf;                  /* decoded output of the current packet */
  size_t bn, bo, skip;
  /* open-time state */
  int64_t track, cur_num;
  int cur_vorbis;
  const uint8_t *cur_priv; size_t cur_priv_n;
  const uint8_t *priv; size_t priv_n;
  uint8_t **own; size_t nown;   /* packets that span Ogg pages are copied; freed on close */
} cats_mkva;

static inline void cats_mkva_close(cats_mkva *a)
{
  if (!a) return;
  cats_vorbis_decoder_free(a->d);
  for (size_t i = 0; i < a->nown; i++) free(a->own[i]);
  free(a->own);
  free(a->pk); free(a->buf); free(a);
}

static inline uint64_t cats_mkva_frames(const cats_mkva *a) { return a->length; }

static inline int cats_mkva__vint(const uint8_t *p, size_t n, size_t *len, uint64_t *val, int keep)
{
  int l = 1;
  uint8_t m = 0x80;
  if (!n) return -1;
  while (l <= 8 && !(p[0] & m)) { l++; m >>= 1; }
  if (l > 8 || (size_t)l > n) return -1;
  uint64_t v = keep ? p[0] : (uint64_t)(p[0] & (m - 1));
  for (int i = 1; i < l; i++) v = (v << 8) | p[i];
  *len = (size_t)l;
  *val = v;
  return 0;
}

static inline int cats_mkva__walk(cats_mkva *a, const uint8_t *p, size_t n, int64_t cluster_tc, int depth)
{
  size_t pos = 0;
  while (pos < n) {
    size_t il, sl;
    uint64_t id, size;
    size_t body, end;
    if (cats_mkva__vint(p + pos, n - pos, &il, &id, 1)) return -1;
    if (cats_mkva__vint(p + pos + il, n - pos - il, &sl, &size, 0)) return -1;
    body = pos + il + sl;
    if (size == ((1ull << (7 * sl)) - 1) || size > n - body) end = n;
    else end = body + (size_t)size;
    if (id == 0x18538067u || id == 0x1F43B675u || id == 0xA0u || id == 0x1654AE6Bu || id == 0xAEu) {
      if (depth > 6) return -1;
      if (id == 0x1F43B675u) cluster_tc = 0;
      if (id == 0xAEu) { a->cur_num = -1; a->cur_vorbis = 0; a->cur_priv = NULL; a->cur_priv_n = 0; }
      if (cats_mkva__walk(a, p + body, end - body, cluster_tc, depth + 1)) return -1;
      if (id == 0xAEu && a->cur_vorbis && !a->priv && a->cur_priv) {
        a->track = a->cur_num; a->priv = a->cur_priv; a->priv_n = a->cur_priv_n;
      }
    } else if (id == 0xE7u) {
      uint64_t t = 0;
      for (size_t i = body; i < end; i++) t = (t << 8) | p[i];
      cluster_tc = (int64_t)t;
    } else if (id == 0xD7u) {
      uint64_t t = 0;
      for (size_t i = body; i < end; i++) t = (t << 8) | p[i];
      a->cur_num = (int64_t)t;
    } else if (id == 0x86u) {
      if (end - body >= 8 && !memcmp(p + body, "A_VORBIS", 8)) a->cur_vorbis = 1;
    } else if (id == 0x63A2u) {
      a->cur_priv = p + body; a->cur_priv_n = end - body;
    } else if (id == 0xA3u || id == 0xA1u) {
      size_t tl;
      uint64_t tr;
      if (a->priv && cats_mkva__vint(p + body, end - body, &tl, &tr, 0) == 0 && end - body > tl + 3 &&
          (int64_t)tr == a->track && !(p[body + tl + 2] & 0x06)) {
        if (a->count == a->cap) {
          size_t nc = a->cap ? a->cap * 2 : 1024;
          cats_mkva__pkt *np = (cats_mkva__pkt *)realloc(a->pk, nc * sizeof *np);
          if (!np) return -1;
          a->pk = np; a->cap = nc;
        }
        a->pk[a->count].p = p + body + tl + 3;
        a->pk[a->count].n = end - body - tl - 3;
        a->pk[a->count].start = 0;
        a->count++;
      }
    }
    pos = end;
  }
  return 0;
}

static inline int cats_mkva__finish(cats_mkva *a, const uint8_t *id, size_t nid, const uint8_t *setup, size_t nsetup)
{
  if (cats_vorbis_decoder_init(id, nid, setup, nsetup, &a->d)) return -1;
  a->rate = a->d->info.sample_rate;
  a->ch = a->d->info.channels;
  if (!a->rate || !a->ch || a->ch > 8) return -1;
  /* exact length: every packet yields (previous window + current window) / 4 frames */
  {
    unsigned prev = 0;
    uint64_t total = 0;
    for (size_t i = 0; i < a->count; i++) {
      cats_vorbis__reader r = {a->pk[i].p, a->pk[i].n, 0, 0, 0};
      a->pk[i].start = total;
      if (cats_vorbis__read(&r, 1)) continue;                /* not an audio packet */
      unsigned mode = (unsigned)cats_vorbis__read(&r, cats_vorbis__ilog(a->d->nd - 1));
      if (r.bad || mode >= a->d->nd) continue;
      unsigned nb = a->d->mode[mode].longblock ? a->d->info.long_block : a->d->info.short_block;
      if (prev) total += (prev + nb) / 4;
      prev = nb;
    }
    a->length = total;
  }
  a->buf = (double *)malloc((size_t)a->d->info.long_block / 2 * a->ch * sizeof(double));
  return !a->buf || !a->length ? -1 : 0;
}

static inline cats_mkva *cats_mkva_open(const uint8_t *src, size_t n)
{
  if (!src || n < 32 || src[0] != 0x1A || src[1] != 0x45 || src[2] != 0xDF || src[3] != 0xA3) return NULL;
  cats_mkva *a = (cats_mkva *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->track = -1;
  if (cats_mkva__walk(a, src, n, 0, 0) || !a->priv || !a->count) goto fail;
  /* CodecPrivate: Xiph-laced identification / comment / setup headers */
  {
    const uint8_t *q = a->priv, *e = a->priv + a->priv_n;
    if (a->priv_n < 3 || q[0] != 2) goto fail;
    q++;
    size_t sz[2];
    for (int i = 0; i < 2; i++) {
      size_t s = 0;
      while (q < e && *q == 255) { s += 255; q++; }
      if (q >= e) goto fail;
      s += *q++;
      sz[i] = s;
    }
    if (sz[0] + sz[1] >= (size_t)(e - q)) goto fail;
    if (cats_mkva__finish(a, q, sz[0], q + sz[0] + sz[1], (size_t)(e - (q + sz[0] + sz[1])))) goto fail;
  }
  return a;
fail:
  cats_mkva_close(a);
  return NULL;
}

/* Ogg Vorbis: same incremental reader over the packets of the first logical stream. */
static inline int cats_mkva__ogg_add(cats_mkva *a, const uint8_t *p, size_t n, int copy_from_parts, uint8_t *owned)
{
  (void)copy_from_parts;
  if (a->count == a->cap) {
    size_t nc = a->cap ? a->cap * 2 : 1024;
    cats_mkva__pkt *np = (cats_mkva__pkt *)realloc(a->pk, nc * sizeof *np);
    if (!np) return -1;
    a->pk = np; a->cap = nc;
  }
  a->pk[a->count].p = owned ? owned : p;
  a->pk[a->count].n = n;
  a->pk[a->count].start = 0;
  a->count++;
  return 0;
}

/* the Vorbis logical stream with the given serial number inside a (multiplexed) Ogg file */
static inline cats_mkva *cats_mkva_open_ogg_serial(const uint8_t *src, size_t n, uint32_t serial)
{
  if (!src || n < 64 || memcmp(src, "OggS", 4)) return NULL;
  cats_mkva *a = (cats_mkva *)calloc(1, sizeof *a);
  if (!a) return NULL;
  size_t at = 0;
  uint8_t *acc = NULL;                          /* copy of a packet that spans pages */
  size_t acc_n = 0, acc_cap = 0;
  int inprog = 0, span = 0;
  size_t pstart = 0, plen = 0, npk = 0;
  uint8_t *hdr[3] = {0, 0, 0};
  size_t hn[3] = {0, 0, 0};
  while (at + 27 <= n && !memcmp(src + at, "OggS", 4)) {
    unsigned ns = src[at + 26];
    if (at + 27 + ns > n) break;
    size_t body = at + 27 + ns, len = 0;
    for (unsigned i = 0; i < ns; i++) len += src[at + 27 + i];
    if (body + len > n) break;
    uint32_t sn = (uint32_t)src[at + 14] | (uint32_t)src[at + 15] << 8 | (uint32_t)src[at + 16] << 16 | (uint32_t)src[at + 17] << 24;
    if (sn == serial) {
      size_t o = body;
      for (unsigned i = 0; i < ns; i++) {
        unsigned sl = src[at + 27 + i];
        if (!inprog) { inprog = 1; span = 0; pstart = o; plen = 0; acc_n = 0; }
        if (span) {
          if (acc_n + sl > acc_cap) { acc_cap = (acc_n + sl) * 2 + 4096; uint8_t *t = (uint8_t *)realloc(acc, acc_cap); if (!t) goto fail; acc = t; }
          memcpy(acc + acc_n, src + o, sl); acc_n += sl;
        }
        plen += sl;
        o += sl;
        if (sl < 255) {                         /* packet complete */
          const uint8_t *pp = span ? acc : src + pstart;
          if (npk < 3) {
            hdr[npk] = (uint8_t *)malloc(plen ? plen : 1);
            if (!hdr[npk]) goto fail;
            memcpy(hdr[npk], pp, plen); hn[npk] = plen;
          } else if (!span) {
            if (cats_mkva__ogg_add(a, pp, plen, 0, NULL)) goto fail;
          } else {
            uint8_t *cp = (uint8_t *)malloc(plen ? plen : 1);
            if (!cp) goto fail;
            uint8_t **no = (uint8_t **)realloc(a->own, (a->nown + 1) * sizeof *no);
            if (!no) { free(cp); goto fail; }
            a->own = no;
            memcpy(cp, pp, plen);
            a->own[a->nown++] = cp;
            if (cats_mkva__ogg_add(a, cp, plen, 0, cp)) goto fail;
          }
          npk++;
          inprog = 0;
        }
      }
      if (inprog && !span) {                    /* continues on the next page: keep a private copy */
        if (plen > acc_cap) { acc_cap = plen * 2 + 4096; uint8_t *t = (uint8_t *)realloc(acc, acc_cap); if (!t) goto fail; acc = t; }
        memcpy(acc, src + pstart, plen); acc_n = plen; span = 1;
      }
    }
    at = body + len;
  }
  free(acc); acc = NULL;
  if (npk < 4 || !a->count || hn[0] < 30 || hn[2] < 8) goto fail;
  if (cats_mkva__finish(a, hdr[0], hn[0], hdr[2], hn[2])) goto fail;
  free(hdr[0]); free(hdr[1]); free(hdr[2]);
  return a;
fail:
  free(acc);
  free(hdr[0]); free(hdr[1]); free(hdr[2]);
  cats_mkva_close(a);
  return NULL;
}

static inline cats_mkva *cats_mkva_open_ogg(const uint8_t *src, size_t n)
{
  if (!src || n < 64 || memcmp(src, "OggS", 4) || src[26] < 1 || 27 + (size_t)src[26] + 7 > n) return NULL;
  const uint8_t *first = src + 27 + src[26];
  if (first[0] != 1 || memcmp(first + 1, "vorbis", 6)) return NULL;
  uint32_t serial = (uint32_t)src[14] | (uint32_t)src[15] << 8 | (uint32_t)src[16] << 16 | (uint32_t)src[17] << 24;
  return cats_mkva_open_ogg_serial(src, n, serial);
}

static inline void cats_mkva_seek(cats_mkva *a, uint64_t frame)
{
  size_t lo = 0, hi = a->count;
  a->bn = a->bo = a->skip = 0;
  cats_vorbis_decoder_reset(a->d);
  if (frame >= a->length) { a->next = a->count; return; }
  while (lo + 1 < hi) {                         /* last packet with start <= frame */
    size_t mid = (lo + hi) / 2;
    if (a->pk[mid].start <= frame) lo = mid; else hi = mid;
  }
  size_t cap = (size_t)a->d->info.long_block / 2 * a->ch, got = 0;
  if (lo > 0) cats_vorbis_decode_packet(a->d, a->pk[lo - 1].p, a->pk[lo - 1].n, a->buf, cap, &got);   /* prime the overlap */
  a->next = lo;
  a->skip = (size_t)(frame - a->pk[lo].start);
}

/* double output (nominal +-1.0, the decoder's own precision) */
static inline size_t cats_mkva_read_f64(cats_mkva *a, double *out, size_t frames)
{
  size_t done = 0, cap = (size_t)a->d->info.long_block / 2 * a->ch;
  while (done < frames) {
    if (a->bo >= a->bn) {
      if (a->next >= a->count) break;
      size_t got = 0;
      const cats_mkva__pkt *k = &a->pk[a->next++];
      a->bo = a->bn = 0;
      if (cats_vorbis_decode_packet(a->d, k->p, k->n, a->buf, cap, &got)) got = 0;
      a->bn = got;
      if (a->skip) { size_t s = a->skip < got ? a->skip : got; a->bo = s; a->skip -= s; }
      continue;
    }
    size_t c = a->bn - a->bo < frames - done ? a->bn - a->bo : frames - done;
    memcpy(out + done * a->ch, a->buf + a->bo * a->ch, c * a->ch * sizeof(double));
    a->bo += c;
    done += c;
  }
  return done;
}
/* float32 flavour: rounded from the double result */
static inline size_t cats_mkva_read(cats_mkva *a, float *out, size_t frames)
{
  double t[4096];
  size_t done = 0, per = sizeof t / sizeof *t / (a->ch ? a->ch : 1u);
  while (done < frames) {
    size_t n = frames - done < per ? frames - done : per, g = cats_mkva_read_f64(a, t, n);
    for (size_t i = 0; i < g * a->ch; i++)out[done * a->ch + i] = (float)t[i];
    done += g;
    if (g < n) break;
  }
  return done;
}

#endif /* CATS_VORBIS_API_V1 */

/* ==== cats common API (end) ==== */
