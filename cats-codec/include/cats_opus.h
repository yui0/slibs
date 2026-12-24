/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * cats-codec-lib v986: consolidated C99 single-header distribution for opus; source includes preserved.
 *
 * include-only: implementation is enabled automatically
 *
 * Ogg Opus mono/stereo using the supported native SILK and CELT profiles.
 * The common encoder remains unsupported.
 *
 * Same API in every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_opus_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 *	int cats_opus_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
 */
#ifndef CATS_CAF_IMPLEMENTATION
#define CATS_CAF_IMPLEMENTATION
#endif
#ifndef CATS_NATIVE_CAF_IMPLEMENTATION
#define CATS_NATIVE_CAF_IMPLEMENTATION
#endif
#ifndef CATS_OPUS_SINGLE_DISTRIBUTION_V961
#define CATS_OPUS_SINGLE_DISTRIBUTION_V961
#include <stddef.h>
#include <stdint.h>
#include <stdint.h>
#include <stddef.h>

#ifndef CATS_OPUS_UNIFIED_H_P1
#define CATS_OPUS_UNIFIED_H_P1


#endif /* CATS_OPUS_UNIFIED_H_P1 */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_OPUS_UNIFIED_H_P2
#define CATS_OPUS_UNIFIED_H_P2

#endif /* CATS_OPUS_UNIFIED_H_P2 */

#ifndef CATS_OPUS_UNIFIED_H_P3
#define CATS_OPUS_UNIFIED_H_P3

static inline int cats_opus_encode_stereo_ogg_profile2p5_group_f32(const float *, size_t, unsigned, unsigned, unsigned, uint32_t, uint8_t *, size_t, size_t *);
#endif /* CATS_OPUS_UNIFIED_H_P3 */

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

#ifndef CATS_NATIVE_OPUS_H_P1
#define CATS_NATIVE_OPUS_H_P1
typedef struct {
  unsigned channels, pre_skip, input_rate, mapping_family, streams, coupled;
  int gain_q8;
} cats_native_opus_head;

static inline int cats_native_opus_parse_head(const uint8_t *p, size_t n, cats_native_opus_head *h)
{
  if (!p || !h || n < 19 || memcmp(p, "OpusHead", 8) || p[8] >> 4 || !p[9])return -1;
  h->channels = p[9];
  h->pre_skip = (unsigned)p[10] | ((unsigned)p[11] << 8);
  h->input_rate = (unsigned)p[12] | ((unsigned)p[13] << 8) | ((unsigned)p[14] << 16) | ((unsigned)p[15] << 24);
  h->gain_q8 = (int16_t)((unsigned)p[16] | ((unsigned)p[17] << 8));
  h->mapping_family = p[18];
  if (h->mapping_family == 0) {
    if (h->channels > 2)return -1;
    h->streams = 1;
    h->coupled = h->channels - 1;
  } else {
    if (n < (size_t)21 + h->channels)return -1;
    h->streams = p[19];
    h->coupled = p[20];
    if (!h->streams || h->coupled > h->streams)return -1;
  }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_H_P1 */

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

#ifndef CATS_NATIVE_OGG_OPUS_H_P1
#define CATS_NATIVE_OGG_OPUS_H_P1
#define CATS_NATIVE_OGG_OPUS_INVALID (-1)
#define CATS_NATIVE_OGG_OPUS_UNSET UINT64_MAX
#endif /* CATS_NATIVE_OGG_OPUS_H_P1 */

#ifndef CATS_NATIVE_OGG_OPUS_H_P2
#define CATS_NATIVE_OGG_OPUS_H_P2
typedef struct {
  cats_native_opus_head head;
  uint64_t decoded, emitted, previous_granule;
  unsigned header_count;
  int has_last_granule;
} cats_native_ogg_opus_timing;

typedef struct {
  uint64_t decode_start;
  uint32_t duration, skip_front, trim_end;
  uint64_t play_start, play_samples;
} cats_native_ogg_opus_position;

/* Caller feeds the first OpusHead packet to initialize the timing struct. */
static inline int cats_native_ogg_opus_init(cats_native_ogg_opus_timing *t, const uint8_t *header, size_t n)
{
  if (!t || cats_native_opus_parse_head(header, n, &t->head))return -1;
  t->decoded = 0;
  t->emitted = 0;
  t->previous_granule = 0;
  t->header_count = 1;
  t->has_last_granule = 0;
  return 0;
}

/* Calculate packet duration (48 kHz), accounting for initial pre-skip.
   `end_granule`: -1 except packet ending a page with valid granule.
   For packets on a page with multiple completed packets, only final packet
   has page granule; this API trims END only when eos=true, and asserts the
   final packet's end aligns with the page granule (no seeking/discontinuity).
   Stream starts from first audio packet; for mid-stream seeking, resync via
   the container's granule timeline before using this helper. */
static inline int cats_native_ogg_opus_step(cats_native_ogg_opus_timing *t, const uint8_t *packet, size_t n, int64_t end_granule, int eos, cats_native_ogg_opus_position *p)
{
  unsigned duration, frames;
  uint64_t start, end, skip = 0, trim = 0, kept;
  if (!t || !p || !packet || !t->header_count || cats_native_opus_packet_samples(packet, n, &duration, &frames))return -1;
  (void)frames;
  start = t->decoded;
  if (UINT64_MAX - start < duration)return -1;
  end = start + duration;
  if (start < t->head.pre_skip)skip = (uint64_t)t->head.pre_skip - start < duration ? (uint64_t)t->head.pre_skip - start : duration;
  if (end_granule >= 0) {
    uint64_t gp = (uint64_t)end_granule;
    /* For initial Ogg page, granule may be larger than decoded due to file
       starting from a nonzero packet count. Only support continuous start here. */
    if (gp > end)return -1;
    if (eos) {
      if (gp < start)return -1;
      trim = end - gp;
      if (trim > duration)return -1;
    } else if (gp != end)return -1;
    t->previous_granule = gp;
    t->has_last_granule = 1;
  }
  if (skip + trim > duration)return -1;
  kept = duration - skip - trim;
  p->decode_start = start;
  p->duration = duration;
  p->skip_front = (uint32_t)skip;
  p->trim_end = (uint32_t)trim;
  p->play_start = t->emitted;
  p->play_samples = kept;
  t->decoded = end;
  t->emitted += kept;
  return 0;
}
#endif /* CATS_NATIVE_OGG_OPUS_H_P2 */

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

#ifndef CATS_NATIVE_OPUS_RANGE_H_P1
#define CATS_NATIVE_OPUS_RANGE_H_P1
#define CATS_NATIVE_OPUS_RANGE_BITRES 3u
#endif /* CATS_NATIVE_OPUS_RANGE_H_P1 */

#ifndef CATS_NATIVE_OPUS_RANGE_H_P2
#define CATS_NATIVE_OPUS_RANGE_H_P2
typedef struct {
  const uint8_t *buf;
  size_t storage, offs, end_offs;
  uint32_t end_window, rng, val, rem;
  int32_t nend_bits, nbits_total;
  int error;
} cats_native_opus_range;
#endif /* CATS_NATIVE_OPUS_RANGE_H_P2 */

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

#ifndef CATS_NATIVE_OPUS_RANGE_H_P4
#define CATS_NATIVE_OPUS_RANGE_H_P4

static inline uint32_t cats_native_opus_range_read(cats_native_opus_range*d)
{
  if (d->offs < d->storage)return d->buf[d->offs++];
  return 0;
}

static inline uint32_t cats_native_opus_range_read_end(cats_native_opus_range*d)
{
  if (d->end_offs < d->storage)return d->buf[d->storage - (++d->end_offs)];
  return 0;
}

static inline void cats_native_opus_range_normalize(cats_native_opus_range*d)
{
  while (d->rng <= (UINT32_C(1) << 23)) {
    uint32_t sym;
    d->nbits_total += 8;
    d->rng <<= 8;
    sym = d->rem;
    d->rem = cats_native_opus_range_read(d);
    sym = ((sym << 8)|d->rem)>>1;
    d->val = ((d->val << 8) + (255u & ~sym)) & UINT32_C(0x7fffffff);
  }
}

static inline int cats_native_opus_range_init(cats_native_opus_range*d, const uint8_t*buf, size_t len)
{
  if (!d || (!buf && len) || len > SIZE_MAX / 8)return -1;
  d->buf = buf;
  d->storage = len;
  d->offs = d->end_offs = 0;
  d->end_window = 0;
  d->nend_bits = 0;
  d->nbits_total = 9;
  d->rng = 128;
  d->val = 0;
  d->rem = 0;
  d->error = 0;
  d->rem = cats_native_opus_range_read(d);
  d->val = d->rng - 1 - (d->rem >> 1);
  cats_native_opus_range_normalize(d);
  return 0;
}

static inline unsigned cats_native_opus_range_tell(const cats_native_opus_range*d)
{
  return d && d->nbits_total >= (int)cats_native_opus_range_ilog(d->rng) ?
         (unsigned)(d->nbits_total - (int)cats_native_opus_range_ilog(d->rng)) : 0u;
}

static inline unsigned cats_native_opus_range_tell_frac(const cats_native_opus_range*d)
{
  unsigned n, l, r, k;
  if (!d || !d->rng)return 0;
  n = (unsigned)d->nbits_total << 3;
  l = cats_native_opus_range_ilog(d->rng);
  r = d->rng >> (l - 16);
  for (k = 0; k < 3; k++) {
    unsigned b;
    r = (r * r) >> 15;
    b = r >> 16;
    l = (l << 1) | b;
    r >>= b;
  }
  return n - l;
}

static inline uint32_t cats_native_opus_range_decode(cats_native_opus_range*d, uint32_t ft)
{
  uint32_t ext, s;
  if (!d || ft < 2 || ft > d->rng) {
    if (d)d->error = 1;
    return 0;
  }
  ext = d->rng / ft;
  s = d->val / ext;
  return ft - (s + 1 < ft ? s + 1 : ft);
}

static inline void cats_native_opus_range_update(cats_native_opus_range*d, uint32_t fl, uint32_t fh, uint32_t ft)
{
  uint32_t ext, s;
  if (!d || ft < 2 || ft > d->rng || fl >= fh || fh > ft) {
    if (d)d->error = 1;
    return;
  }
  ext = d->rng / ft;
  s = ext * (ft - fh);
  if (s > d->val) {
    d->error = 1;
    return;
  }
  d->val -= s;
  d->rng = fl > 0 ? ext * (fh - fl) : d->rng - s;
  cats_native_opus_range_normalize(d);
}

static inline uint32_t cats_native_opus_range_decode_bin(cats_native_opus_range*d, unsigned bits)
{
  uint32_t ft, ext, s;
  if (!d || bits == 0 || bits > 15 || !(ext = d->rng >> bits)) {
    if (d)d->error = 1;
    return 0;
  }
  ft = 1u << bits;
  s = d->val / ext;
  return ft - (s + 1 < ft ? s + 1 : ft);
}

static inline void cats_native_opus_range_update_bin(cats_native_opus_range*d, uint32_t fl, uint32_t fh, unsigned bits)
{
  uint32_t ft, ext, s;
  if (!d || bits == 0 || bits > 15 || !(ext = d->rng >> bits) || fl >= fh || fh > (1u << bits)) {
    if (d)d->error = 1;
    return;
  }
  ft = 1u << bits;
  s = ext * (ft - fh);
  if (s > d->val) {
    d->error = 1;
    return;
  }
  d->val -= s;
  d->rng = fl > 0 ? ext * (fh - fl) : d->rng - s;
  cats_native_opus_range_normalize(d);
}

static inline int cats_native_opus_range_bit_logp(cats_native_opus_range*d, unsigned logp)
{
  uint32_t s, r;
  int ret;
  if (!d || logp < 1 || logp > 15) {
    if (d)d->error = 1;
    return 0;
  }
  r = d->rng;
  s = r >> logp;
  ret = d->val < s;
  if (!ret)d->val -= s;
  d->rng = ret ? s : r - s;
  cats_native_opus_range_normalize(d);
  return ret;
}

static inline unsigned cats_native_opus_range_icdf(cats_native_opus_range*d, const uint8_t *icdf, size_t n, unsigned ftb)
{
  uint32_t s, r, t;
  size_t i = 0;
  if (!d || !icdf || n == 0 || ftb < 1 || ftb > 8 || !(r = d->rng >> ftb)) {
    if (d)d->error = 1;
    return 0;
  }
  s = d->rng;
  t = s;
  for (;;) {
    t = s;
    s = r * (uint32_t)icdf[i];
    if (d->val >= s || i + 1 >= n)break;
    ++i;
  }
  if (d->val < s) {
    d->error = 1;
    s = 0;
  }
  d->val -= s;
  d->rng = t - s;
  cats_native_opus_range_normalize(d);
  return (unsigned)i;
}

static inline uint32_t cats_native_opus_range_bits(cats_native_opus_range*d, unsigned bits)
{
  uint32_t w, ret;
  int avail;
  if (!d || bits > 25) {
    if (d)d->error = 1;
    return 0;
  }
  if (!bits)return 0;
  w = d->end_window;
  avail = d->nend_bits;
  if (avail < (int)bits) {
    do {
      w |= cats_native_opus_range_read_end(d) << avail;
      avail += 8;
    } while (avail <= 24);
  }
  ret = w & ((1u << bits) -1u);
  w >>= bits;
  avail -= (int)bits;
  d->end_window = w;
  d->nend_bits = avail;
  d->nbits_total += (int32_t)bits;
  return ret;
}

static inline uint32_t cats_native_opus_range_uint(cats_native_opus_range*d, uint32_t ft)
{
  uint32_t ft1, ftb, top, s, t;
  if (!d || ft < 2) {
    if (d)d->error = 1;
    return 0;
  }
  ft1 = ft - 1;
  ftb = cats_native_opus_range_ilog(ft1);
  if (ftb > 8) {
    ftb -= 8;
    top = (ft1 >> ftb) +1;
    s = cats_native_opus_range_decode(d, top);
    cats_native_opus_range_update(d, s, s + 1, top);
    t = (s << ftb) | cats_native_opus_range_bits(d, ftb);
    if (t <= ft1)return t;
    d->error = 1;
    return ft1;
  }
  s = cats_native_opus_range_decode(d, ft);
  cats_native_opus_range_update(d, s, s + 1, ft);
  return s;
}

static inline void cats_native_opus_range_skip_to_end(cats_native_opus_range*d, unsigned bits)
{
  if (!d)return;
  if (bits > INT32_MAX || bits < cats_native_opus_range_tell(d)) {
    d->error = 1;
    return;
  }
  d->nbits_total += (int32_t)(bits - cats_native_opus_range_tell(d));
}

static inline int cats_native_opus_range_ok(const cats_native_opus_range*d)
{
  return d && !d->error && d->nbits_total >= 0 &&
         cats_native_opus_range_tell(d) <= d->storage * 8u+8u;
}
#endif /* CATS_NATIVE_OPUS_RANGE_H_P4 */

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

#ifndef CATS_NATIVE_OPUS_CELT_H_P1
#define CATS_NATIVE_OPUS_CELT_H_P1
#define CATS_NATIVE_OPUS_CELT_BANDS 21
#endif /* CATS_NATIVE_OPUS_CELT_H_P1 */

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

#ifndef CATS_NATIVE_OPUS_CELT_H_P3
#define CATS_NATIVE_OPUS_CELT_H_P3

/* Decompress a signed, Laplace-distributed CELT coarse energy symbol. */
static inline int cats_native_opus_celt_laplace(cats_native_opus_range*d, uint32_t fs, uint32_t decay)
{
  uint32_t fm, fl = 0, ft;
  int val = 0;
  if (!d || fs == 0 || fs >= 32768 || decay >= 16384) {
    if (d)d->error = 1;
    return 0;
  }
  fm = cats_native_opus_range_decode_bin(d, 15);
  ft = 32768;
  if (fm >= fs) {
    val = 1;
    fl = fs;
    fs = ((ft - 32 - fs) * (16384u-decay) >> 15) +1;
    while (fs > 1 && fm >= fl + 2 * fs) {
      fs *= 2;
      fl += fs;
      fs = (((fs - 2) * decay) >> 15) +1;
      ++val;
      if (val > 30000) {
        d->error = 1;
        break;
      }
    }
    if (fs <= 1) {
      uint32_t di = (fm - fl) >> 1;
      val += (int)di;
      fl += 2 * di;
    }
    if (fm < fl + fs)val = -val;
    else fl += fs;
  }
  if (fl > 32768 || fs > 32768 - fl) {
    d->error = 1;
    return 0;
  }
  cats_native_opus_range_update_bin(d, fl, fl + fs, 15);
  return val;
}

/* old_e is two planes, 21 floats each; channels = 1/2.
 * start, end band range from CELT mode; lm=0..3 (2.5,5,10,20ms).
 */
static inline int cats_native_opus_celt_coarse(cats_native_opus_range*d, float old_e[42],
    unsigned start, unsigned end, unsigned channels, unsigned lm, int intra)
{
  const uint8_t*prob;
  const float coef = intra ? 0.f : cats_native_opus_celt_pred_coef[lm < 4 ? lm : 0];
  const float beta = intra ? (4915.f / 32768.f) : cats_native_opus_celt_beta_coef[lm < 4 ? lm : 0];
  float prev[2] = {0.f, 0.f};
  unsigned i, ch;
  int budget;
  if (!d || !old_e || start >= end || end > 21 || channels < 1 || channels > 2 || lm > 3) {
    if (d)d->error = 1;
    return -1;
  }
  prob = cats_native_opus_celt_prob[lm][intra != 0];
  budget = (int)d->storage * 8;
  for (i = start; i < end; i++)for (ch = 0; ch < channels; ch++) {
      int qi;
      unsigned pi = 2 * (i < 20 ? i : 20);
      int left = budget - (int)cats_native_opus_range_tell(d);
      float x, q, tmp;
      if (left >= 15) qi = cats_native_opus_celt_laplace(d, (uint32_t)prob[pi] << 7, (uint32_t)prob[pi + 1] << 6);
      else if (left >= 2) {
        static const uint8_t icdf[] = {2, 1, 0};
        int k = (int)cats_native_opus_range_icdf(d, icdf, 3, 2);
        qi = (k >> 1) ^ -(k & 1);
      } else if (left >= 1) qi = -cats_native_opus_range_bit_logp(d, 1);
      else qi = -1;
      q = (float)qi;
      x = old_e[i + ch * 21];
      if (x < -9.f)x = -9.f;
      tmp = coef * x + prev[ch] + q;
      old_e[i + ch * 21] = tmp;
      prev[ch] += q - beta * q;
    }
  return d->error ? -1 : 0;
}

static inline int cats_native_opus_celt_fine(cats_native_opus_range*d, float old_e[42],
    const int fine[21], unsigned start, unsigned end, unsigned channels)
{
  unsigned i, ch;
  if (!d || !old_e || !fine || start >= end || end > 21 || channels < 1 || channels > 2) {
    if (d)d->error = 1;
    return -1;
  }
  for (i = start; i < end; i++) {
    int fq = fine[i];
    if (fq <= 0)continue;
    if (fq > 14) {
      d->error = 1;
      return -1;
    }
    for (ch = 0; ch < channels; ch++) {
      uint32_t q = cats_native_opus_range_bits(d, (unsigned)fq);
      float offset = ((float)q + 0.5f) / (float)(1u << fq) -0.5f;
      old_e[i + ch * 21] += offset;
    }
  }
  return d->error ? -1 : 0;
}

static inline int cats_native_opus_celt_fine_final(cats_native_opus_range*d, float old_e[42],
    const int fine[21], const int priority[21], unsigned start, unsigned end,
    unsigned channels, int bits_left)
{
  unsigned i, ch;
  int prio;
  if (!d || !old_e || !fine || !priority || start >= end || end > 21 || channels < 1 || channels > 2) {
    if (d)d->error = 1;
    return -1;
  }
  for (prio = 0; prio < 2; prio++)for (i = start; i < end && bits_left >= (int)channels; i++) {
      int fq = fine[i];
      if (fq >= CATS_NATIVE_OPUS_CELT_MAX_FINE_BITS || priority[i] != prio)continue;
      if (fq < 0 || fq > 13) {
        d->error = 1;
        return -1;
      }
      for (ch = 0; ch < channels; ch++) {
        uint32_t q = cats_native_opus_range_bits(d, 1);
        old_e[i + ch * 21] += (q ? 0.5f : -0.5f) / (float)(1u << (fq + 1));
        --bits_left;
      }
    }
  return d->error ? -1 : 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P3 */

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

#ifndef CATS_NATIVE_OPUS_CELT_H_P5
#define CATS_NATIVE_OPUS_CELT_H_P5

/* Decode the CELT canonical PVQ index without entropy coding. The separate
 * index routine permits exhaustive tests without depending on encoder tables.
 * Returns 0 on success or -1 for an invalid/unrepresentable vector.
 */
static inline int cats_native_opus_celt_pvq_index(unsigned n, unsigned k, uint32_t index,
    int *y, float *squared_norm)
{
  uint64_t row[CATS_NATIVE_OPUS_CELT_PVQ_MAX_K + 1], prior[CATS_NATIVE_OPUS_CELT_PVQ_MAX_K + 1];
  uint64_t *cur = row,*prev = prior,*swp;
  unsigned i, j, kk = k;
  uint64_t total;
  float norm = 0.f;
  if (!y || !n || n > CATS_NATIVE_OPUS_CELT_PVQ_MAX_N || k > CATS_NATIVE_OPUS_CELT_PVQ_MAX_K)return -1;
  for (j = 0; j <= k; j++)cur[j] = (j == 0);
  for (i = 1; i <= n; i++) {
    prev[0] = 1;
    for (j = 1; j <= k; j++) {
      uint64_t v = cur[j] + prev[j - 1] + cur[j - 1];
      prev[j] = v > UINT64_C(0x100000000) ? UINT64_C(0x100000000) : v;
    }
    swp = cur;
    cur = prev;
    prev = swp;
  }
  total = cur[k];
  if (!total || total > UINT32_MAX || index >= total)return -1;
  for (i = 0; i < n; i++) {
    uint64_t p, iv = index;
    int neg;
    unsigned k0 = kk, mag;
    if (!kk) {
      y[i] = 0;
      continue;
    }
    /* Recover V(rem-1, *) from the unsaturated V(rem, *) row. */
    prev[0] = 1;
    for (j = 1; j <= kk; j++)prev[j] = cur[j] - cur[j - 1] - prev[j - 1];
    p = (prev[kk] + cur[kk]) / 2;
    neg = (iv >= p);
    if (neg)iv -= p;
    p -= prev[kk];
    while (p > iv && kk) {
      --kk;
      p -= prev[kk];
    }
    mag = k0 - kk;
    y[i] = neg ? -(int)mag : (int)mag;
    iv -= p < iv ? p : iv;
    index = (uint32_t)iv;
    norm += (float)(mag * mag);
    swp = cur;
    cur = prev;
    prev = swp;
  }
  if (squared_norm) * squared_norm = norm;
  return kk ? -1 : 0;
}

static inline int cats_native_opus_celt_pvq_decode(cats_native_opus_range *r, unsigned n,
    unsigned k, int *y, float *squared_norm)
{
  uint64_t total;
  uint32_t idx;
  if (!r || !y) {
    if (r)r->error = 1;
    return -1;
  }
  total = cats_native_opus_celt_pvq_count(n, k);
  if (total == 0 || total > UINT32_MAX) {
    r->error = 1;
    return -1;
  }
  idx = total >= 2 ? cats_native_opus_range_uint(r, (uint32_t)total) : 0;
  if (r->error || cats_native_opus_celt_pvq_index(n, k, idx, y, squared_norm)) {
    r->error = 1;
    return -1;
  }
  return 0;
}

static inline int cats_native_opus_celt_renormalise(float *x, unsigned n, float gain)
{
  double e = 1e-15, g;
  unsigned i;
  if (!x || !n || n > CATS_NATIVE_OPUS_CELT_PVQ_MAX_N || !isfinite(gain))return -1;
  for (i = 0; i < n; i++) {
    if (!isfinite(x[i]))return -1;
    e += (double)x[i] * (double)x[i];
  }
  g = (double)gain / sqrt(e);
  for (i = 0; i < n; i++)x[i] = (float)((double)x[i] * g);
  return 0;
}

static inline void cats_native_opus_celt_rotate1(float*x, unsigned len, unsigned stride,
    float c, float s)
{
  unsigned i;
  if (len <= stride)return;
  for (i = 0; i < len - stride; i++) {
    float a = x[i], b = x[i + stride];
    x[i + stride] = c * b + s * a;
    x[i] = c * a - s * b;
  }
  if (len >= 2 * stride + 1) {
    for (i = len - 2 * stride; i-->0;) {
      float a = x[i], b = x[i + stride];
      x[i + stride] = c * b + s * a;
      x[i] = c * a - s * b;
    }
  }
}

static inline int cats_native_opus_celt_spread(float *x, unsigned n, unsigned stride,
    unsigned k, unsigned spread)
{
  static const unsigned factors[3] = {15, 10, 5};
  unsigned st = 0, i, sub;
  float gain, theta, c, s;
  if (!x || !stride || n > CATS_NATIVE_OPUS_CELT_PVQ_MAX_N || n % stride || spread > 3)return -1;
  if (!spread || 2 * k >= n)return 0;
  gain = (float)n / (float)(n + factors[spread - 1] * k);
  theta = .5f * gain * gain;
  c = cosf(1.5707963267948966192f * theta);
  s = cosf(1.5707963267948966192f * (1.f-theta));
  if (n >= 8 * stride) {
    st = 1;
    while ((st * st + st) * stride + (stride >> 2) < n)st++;
  }
  sub = n / stride;
  for (i = 0; i < stride; i++) {
    float *p = x + i * sub;
    if (st)cats_native_opus_celt_rotate1(p, sub, st, s, c);
    cats_native_opus_celt_rotate1(p, sub, 1, c, s);
  }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P5 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P6
#define CATS_NATIVE_OPUS_CELT_H_P6


#endif /* CATS_NATIVE_OPUS_CELT_H_P6 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P7
#define CATS_NATIVE_OPUS_CELT_H_P7

/* RFC 6716 CELT bandwidth end-band by TOC config (NB/WB/SWB/FB). */
static inline unsigned cats_native_opus_celt_end_band(unsigned config)
{
  if (config >= 16 && config < 20)return 13;
  if (config >= 20 && config < 24)return 17;
  if (config >= 24 && config < 28)return 19;
  if (config >= 28 && config < 32)return 21;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P7 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P8
#define CATS_NATIVE_OPUS_CELT_H_P8

static const uint8_t cats_native_opus_celt_ebands[22] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 20, 24, 28, 34, 40, 48, 60, 78, 100};

static const float cats_native_opus_celt_e_means[21] = {
  6.4375f, 6.25f, 5.75f, 5.3125f, 5.0625f, 4.8125f, 4.5f, 4.375f, 4.875f,
  4.6875f, 4.5625f, 4.4375f, 4.875f, 4.625f, 4.3125f, 4.5f, 4.375f,
  4.625f, 4.75f, 4.4375f, 3.75f
};
#endif /* CATS_NATIVE_OPUS_CELT_H_P8 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P9
#define CATS_NATIVE_OPUS_CELT_H_P9


#endif /* CATS_NATIVE_OPUS_CELT_H_P9 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P10
#define CATS_NATIVE_OPUS_CELT_H_P10

/* Middle-half inverse MDCT. This is the actual standard
 * unwindowed IMDCT equation. Full CELT synthesis still needs its 120-sample
 * low-overlap window, TDAC state, optional comb postfilter and deemphasis.
 * Input N/2 frequency coefficients; output middle N/2 time samples, where
 * N=240,480,960,1920. Not a finished Opus playback function.
 */
/* The same equation through a DCT-IV and one complex FFT of bins / 2 points
 * (60, 120, 240 or 480: radix 4, 2, 3 and 5), O(N log N). Double precision.
 * The first use of a size fills its tables; threads that race on it write
 * identical values, and `ready` is only published when they are complete. */
typedef struct {
  int ready;
  double tw[960];               /* exp(-i pi (k + 1/8) / bins), k < bins / 2 */
  double root[960];             /* exp(-2 pi i k / h), k < h = bins / 2 */
} cats_native_opus_celt_fft_plan;

#if defined(__GNUC__) || defined(__clang__)
#define CATS_NATIVE_OPUS_FFT_LOAD(p) __atomic_load_n(p, __ATOMIC_ACQUIRE)
#define CATS_NATIVE_OPUS_FFT_STORE(p, v) __atomic_store_n(p, v, __ATOMIC_RELEASE)
#else
#define CATS_NATIVE_OPUS_FFT_LOAD(p) (*(volatile int *)(p))
#define CATS_NATIVE_OPUS_FFT_STORE(p, v) (*(volatile int *)(p) = (v))
#endif

static inline const cats_native_opus_celt_fft_plan *cats_native_opus_celt_fft_get(unsigned bins)
{
  static cats_native_opus_celt_fft_plan plans[4];
  cats_native_opus_celt_fft_plan *p = &plans[bins == 120 ? 0 : bins == 240 ? 1 : bins == 480 ? 2 : 3];
  if (!CATS_NATIVE_OPUS_FFT_LOAD(&p->ready)) {
    const double pi = 3.14159265358979323846264338327950288;
    const unsigned h = bins / 2;
    unsigned k;
    for (k = 0; k < h; k++) {
      p->tw[2 * k] = cos(-pi * (k + 0.125) / bins);
      p->tw[2 * k + 1] = sin(-pi * (k + 0.125) / bins);
      p->root[2 * k] = cos(-2.0 * pi * k / h);
      p->root[2 * k + 1] = sin(-2.0 * pi * k / h);
    }
    CATS_NATIVE_OPUS_FFT_STORE(&p->ready, 1);
  }
  return p;
}

/* out[0..n) = DFT of in[0], in[step], ...; root holds the powers for n * step points. */
static inline void cats_native_opus_celt_fft(const double *in, unsigned step, unsigned n, const double *root, double *out)
{
  const unsigned r = n % 4 == 0 ? 4 : n % 2 == 0 ? 2 : n % 3 == 0 ? 3 : 5, m = n / r;
  unsigned i, j;
  if (n == 1) {
    out[0] = in[0];
    out[1] = in[1];
    return;
  }
  for (i = 0; i < r; i++) cats_native_opus_celt_fft(in + 2 * i * step, step * r, m, root, out + 2 * i * m);
  for (j = 0; j < m; j++) {
    double x[10], *o = out + 2 * j;
    x[0] = o[0];
    x[1] = o[1];
    for (i = 1; i < r; i++) {
      const double *w = root + 2 * i * j * step, a = o[2 * i * m], b = o[2 * i * m + 1];
      x[2 * i] = a * w[0] - b * w[1];
      x[2 * i + 1] = a * w[1] + b * w[0];
    }
    if (r == 4) {
      const double ar = x[0] + x[4], ai = x[1] + x[5], br = x[0] - x[4], bi = x[1] - x[5];
      const double cr = x[2] + x[6], ci = x[3] + x[7], dr = x[2] - x[6], di = x[3] - x[7];
      o[0] = ar + cr; o[1] = ai + ci;
      o[2 * m] = br + di; o[2 * m + 1] = bi - dr;
      o[4 * m] = ar - cr; o[4 * m + 1] = ai - ci;
      o[6 * m] = br - di; o[6 * m + 1] = bi + dr;
    } else if (r == 2) {
      o[0] = x[0] + x[2]; o[1] = x[1] + x[3];
      o[2 * m] = x[0] - x[2]; o[2 * m + 1] = x[1] - x[3];
    } else if (r == 3) {
      const double q = 0.86602540378443864676;
      const double sr = x[2] + x[4], si = x[3] + x[5], tr = x[0] - 0.5 * sr, ti = x[1] - 0.5 * si;
      const double ur = q * (x[3] - x[5]), ui = q * (x[2] - x[4]);
      o[0] = x[0] + sr; o[1] = x[1] + si;
      o[2 * m] = tr + ur; o[2 * m + 1] = ti - ui;
      o[4 * m] = tr - ur; o[4 * m + 1] = ti + ui;
    } else {
      const double c1 = 0.30901699437494742410, c2 = -0.80901699437494742410;
      const double s1 = 0.95105651629515357212, s2 = 0.58778525229247312917;
      const double ar = x[2] + x[8], ai = x[3] + x[9], br = x[4] + x[6], bi = x[5] + x[7];
      const double cr = x[2] - x[8], ci = x[3] - x[9], dr = x[4] - x[6], di = x[5] - x[7];
      const double pr = x[0] + c1 * ar + c2 * br, pi = x[1] + c1 * ai + c2 * bi;
      const double qr = x[0] + c2 * ar + c1 * br, qi = x[1] + c2 * ai + c1 * bi;
      const double er = s1 * ci + s2 * di, ei = s1 * cr + s2 * dr;
      const double fr = s2 * ci - s1 * di, fi = s2 * cr - s1 * dr;
      o[0] = x[0] + ar + br; o[1] = x[1] + ai + bi;
      o[2 * m] = pr + er; o[2 * m + 1] = pi - ei;
      o[8 * m] = pr - er; o[8 * m + 1] = pi + ei;
      o[4 * m] = qr + fr; o[4 * m + 1] = qi - fi;
      o[6 * m] = qr - fr; o[6 * m + 1] = qi + fi;
    }
  }
}

static inline int cats_native_opus_celt_imdct(const float *freq, unsigned bins, float *middle)
{
  const cats_native_opus_celt_fft_plan *p;
  double in[960], out[960];
  const unsigned h = bins / 2;
  unsigned k;
  if (!freq || !middle || (bins != 120 && bins != 240 && bins != 480 && bins != 960))return -1;
  p = cats_native_opus_celt_fft_get(bins);
  for (k = 0; k < h; k++) {
    const double re = freq[2 * k], im = freq[bins - 1 - 2 * k];
    in[2 * k] = re * p->tw[2 * k] - im * p->tw[2 * k + 1];
    in[2 * k + 1] = re * p->tw[2 * k + 1] + im * p->tw[2 * k];
  }
  cats_native_opus_celt_fft(in, 1, h, p->root, out);
  /* the DCT-IV y; middle[t] = -y[bins - 1 - t] */
  for (k = 0; k < h; k++) {
    const double re = out[2 * k], im = out[2 * k + 1];
    middle[bins - 1 - 2 * k] = (float)(im * p->tw[2 * k + 1] - re * p->tw[2 * k]);
    middle[2 * k] = (float)(re * p->tw[2 * k + 1] + im * p->tw[2 * k]);
  }
  return 0;
}

/* Parse the RFC 6716 CELT frame preamble and decode real coarse-energy symbols
 * from a 1-frame CELT-only Opus packet. This is an inspectable intermediate
 * step for audible CELT, not PCM playback. `energy` persists across frames.
 * Output channels is the *encoded* mono/stereo count, not renderer channels.
 * Return 0 for parsed packet, -1 invalid, -2 unsupported packet packing.
 */
typedef struct {
  float energy[42];
  unsigned lm, channels, frame_samples;
  unsigned consumed_bits;
  int silence, transient, intra, postfilter;
} cats_native_opus_celt_probe_result;

static inline void cats_native_opus_celt_probe_init(cats_native_opus_celt_probe_result *result)
{
  if (result)memset(result, 0, sizeof(*result));
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P10 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P11
#define CATS_NATIVE_OPUS_CELT_H_P11

#endif /* CATS_NATIVE_OPUS_CELT_H_P11 */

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

#ifndef CATS_NATIVE_OPUS_CELT_H_P13
#define CATS_NATIVE_OPUS_CELT_H_P13

static const uint8_t cats_native_opus_celt_tf_select[4][8] = {
  {0, 255, 0, 255, 0, 255, 0, 255},
  {0, 255, 0, 254, 1, 0, 1, 255},
  {0, 254, 0, 253, 2, 0, 1, 255},
  {0, 254, 0, 253, 3, 0, 1, 255}
};
#endif /* CATS_NATIVE_OPUS_CELT_H_P13 */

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

#ifndef CATS_NATIVE_OPUS_CELT_H_P15
#define CATS_NATIVE_OPUS_CELT_H_P15

/* Bitstream TF-resolution flags (before CELT spreading and allocation). */
static inline int cats_native_opus_celt_tf_decode(cats_native_opus_range *r, unsigned lm, int transient,
    unsigned start, unsigned end, int tf[21])
{
  int budget, tell, logp, changed = 0, curr = 0, select = 0, select_reserved;
  unsigned i, ti;
  if (!r || !tf || start >= end || end > 21 || lm > 3) {
    if (r)r->error = 1;
    return -1;
  }
  budget = (int)r->storage * 8;
  tell = (int)cats_native_opus_range_tell(r);
  logp = transient ? 2 : 4;
  select_reserved = (lm > 0 && tell + logp + 1 <= budget);
  budget -= select_reserved;
  for (i = start; i < end; i++) {
    if (tell + logp <= budget) {
      curr ^= cats_native_opus_range_bit_logp(r, (unsigned)logp);
      tell = (int)cats_native_opus_range_tell(r);
      changed |= curr;
    }
    tf[i] = curr;
    logp = transient ? 4 : 5;
  }
  ti = transient ? 4 : 0;
  if (select_reserved && cats_native_opus_celt_tf_select[lm][ti + changed] != cats_native_opus_celt_tf_select[lm][ti + 2 + changed])
    select = cats_native_opus_range_bit_logp(r, 1);
  for (i = start; i < end; i++)tf[i] = (int)(int8_t)cats_native_opus_celt_tf_select[lm][ti + 2 * (unsigned)select + (unsigned)tf[i]];
  return cats_native_opus_range_ok(r) ? 0 : -1;
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P15 */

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

#ifndef CATS_NATIVE_OPUS_CELT_H_P17
#define CATS_NATIVE_OPUS_CELT_H_P17

/* Decoder-side coded-band and fine-energy budget allocator. */
static inline int cats_native_opus_celt_allocate(cats_native_opus_range *r, unsigned start, unsigned end,
    const int offsets[21], const int caps[21], int alloc_trim, int total,
    unsigned channels, unsigned lm, cats_native_opus_celt_allocation *a)
{
  int bits1[21] = {0}, bits2[21] = {0}, thresh[21] = {0}, trim[21] = {0}, bits[21] = {0};
  int c = (int)channels, lmi = (int)lm, lo, hi, psum, mid, done, skip_rsv, intensity_rsv = 0, dual_rsv = 0;
  int skip_start = (int)start, alloc_floor, stereo, logm, balance = 0;
  int j, k, left, span, percoeff, rem, bandbits, excess, den, n, nclogn, offset, eb, extra_fine, extra_bits;
  unsigned coded;
  if (!r || !offsets || !caps || !a || start >= end || end > 21 || channels < 1 || channels > 2 || lm > 3 ||
      alloc_trim < 0 || alloc_trim > 10) {
    if (r)r->error = 1;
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
    {
      int tilt = c * w * (alloc_trim - 5 - lmi) * ((int)end - j - 1) * (1 << (lmi + 3));
      trim[j] = tilt >= 0 ? tilt / 64 : -((-tilt + 63) / 64);
    }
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
      r->error = 1;
      return -1;
    }
    percoeff = left / span;
    left -= span * percoeff;
    rem = cats_native_opus_celt_max_i(0, left - ((int)cats_native_opus_celt_ebands[j] - cats_native_opus_celt_ebands[start]));
    n = (int)cats_native_opus_celt_ebands[coded] - cats_native_opus_celt_ebands[j];
    bandbits = bits[j] + percoeff * n + rem;
    if (bandbits >= cats_native_opus_celt_max_i(thresh[j], alloc_floor + 8)) {
      if (cats_native_opus_range_bit_logp(r, 1))break;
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
  a->intensity = intensity_rsv ? start + cats_native_opus_range_uint(r, coded + 1 - start) : 0;
  if (a->intensity <= start) {
    total += dual_rsv;
    dual_rsv = 0;
  }
  a->dual_stereo = dual_rsv ? cats_native_opus_range_bit_logp(r, 1) : 0;
  left = total - psum;
  span = (int)cats_native_opus_celt_ebands[coded] - cats_native_opus_celt_ebands[start];
  if (span <= 0) {
    r->error = 1;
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
  return cats_native_opus_range_ok(r) ? 0 : -1;
}

/* Parse a one-frame CELT-only packet through TF, dynamic allocation and the
 * normative per-band pulse/fine energy budget. This does not synthesize PCM.
 * Returns 0 on success, -1 on corrupt input, -2 on unsupported Opus packing.
 * Caller can preserve `energy` to analyze consecutive frames.
 */
static inline int cats_native_opus_celt_packet_allocation_state(const uint8_t *packet, size_t len,
    cats_native_opus_celt_probe_result *p, cats_native_opus_celt_allocation *a,
    cats_native_opus_range *out_range)
{
  cats_native_opus_range local_range;
  cats_native_opus_range *rr = out_range ? out_range : &local_range;
  unsigned start = 0, end = 21, i, ch, lm, channels, tell, total_bits;
  unsigned config;
  int budget, total, dynalloc_logp, old_tell;
  static const uint8_t tapset_icdf[3] = {2, 1, 0};
  static const uint8_t spread_icdf[4] = {25, 23, 2, 0};
  static const uint8_t trim_icdf[11] = {126, 124, 119, 109, 87, 41, 19, 9, 4, 2, 0};
  int caps[21];
  if (!packet || !p || !a || len < 3 || len > 1276)return -1;
  config = (unsigned)packet[0] >> 3;
  if (config < 16 || config > 31 || (packet[0] & 3) != 0)return -2;
  end = cats_native_opus_celt_end_band(config);
  lm = config & 3;
  channels = (packet[0] & 4) ? 2u : 1u;
  if (cats_native_opus_range_init(rr, packet + 1, len - 1))return -1;
  memset(a, 0, sizeof(*a));
  total_bits = (unsigned)(len - 1) * 8u;
  tell = cats_native_opus_range_tell(rr);
  p->lm = lm;
  p->channels = channels;
  p->frame_samples = 120u << lm;
  p->silence = (tell >= total_bits) ? 1 : ((tell == 1) ? cats_native_opus_range_bit_logp(rr, 15) : 0);
  p->transient = p->intra = p->postfilter = 0;
  if (p->silence) {
    for (i = 0; i < 42; i++)p->energy[i] = -28.f;
    cats_native_opus_range_skip_to_end(rr, total_bits);
    p->consumed_bits = cats_native_opus_range_tell(rr);
    a->tell_bits = p->consumed_bits;
    return cats_native_opus_range_ok(rr) ? 0 : -1;
  }
  if (channels == 1)for (i = 0; i < 21; i++)
      if (p->energy[i] < p->energy[i + 21])p->energy[i] = p->energy[i + 21];
  tell = cats_native_opus_range_tell(rr);
  if (tell + 16 <= total_bits) {
    p->postfilter = cats_native_opus_range_bit_logp(rr, 1);
    if (p->postfilter) {
      unsigned octave = cats_native_opus_range_uint(rr, 6);
      if (octave > 5)return -1;
      (void)cats_native_opus_range_bits(rr, 4 + octave);
      (void)cats_native_opus_range_bits(rr, 3);
      if (cats_native_opus_range_tell(rr) +2 <= total_bits)
        (void)cats_native_opus_range_icdf(rr, tapset_icdf, 3, 2);
    }
    tell = cats_native_opus_range_tell(rr);
  }
  if (lm > 0 && tell + 3 <= total_bits) {
    p->transient = cats_native_opus_range_bit_logp(rr, 3);
    tell = cats_native_opus_range_tell(rr);
  }
  if (tell + 3 <= total_bits)p->intra = cats_native_opus_range_bit_logp(rr, 3);
  if (cats_native_opus_celt_coarse(rr, p->energy, start, end, channels, lm, p->intra))return -1;
  if (cats_native_opus_celt_tf_decode(rr, lm, p->transient, start, end, a->tf))return -1;
  tell = cats_native_opus_range_tell(rr);
  a->spread = 2;
  if (tell + 4 <= total_bits)a->spread = (int)cats_native_opus_range_icdf(rr, spread_icdf, 4, 5);
  if (cats_native_opus_celt_caps(lm, channels, caps))return -1;
  dynalloc_logp = 6;
  total = (int)total_bits << 3;
  old_tell = (int)cats_native_opus_range_tell_frac(rr);
  for (i = start; i < end; i++) {
    int width = (int)channels * (cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]) * (1 << (int)lm);
    int quanta = cats_native_opus_celt_min_i(width << 3, cats_native_opus_celt_max_i(48, width));
    int loop_logp = dynalloc_logp, boost = 0;
    while (old_tell + (loop_logp << 3) < total && boost < caps[i]) {
      int flag = cats_native_opus_range_bit_logp(rr, (unsigned)loop_logp);
      old_tell = (int)cats_native_opus_range_tell_frac(rr);
      if (!flag)break;
      boost += quanta;
      total -= quanta;
      loop_logp = 1;
    }
    a->offsets[i] = boost;
    if (boost > 0)dynalloc_logp = cats_native_opus_celt_max_i(2, dynalloc_logp - 1);
  }
  a->alloc_trim = (old_tell + 48 <= total) ?
                  (int)cats_native_opus_range_icdf(rr, trim_icdf, 11, 7) : 5;
  /* Boosts reserve allocation, not physical bits. Restore full frame
   * capacity after the gated boost and trim symbols (RFC 6716 4.3.3). */
  budget = ((int)total_bits << 3) - (int)cats_native_opus_range_tell_frac(rr) -1;
  if (budget < 0)budget = 0;
  /* CELT reserves one raw bit for anti-collapse on LM=2/3 transients.
   * It must be excluded from the shape/allocation budget, not merely read
   * after PVQ: otherwise range symbols are assigned the wrong bit totals. */
  a->anti_collapse_reserved = (p->transient && lm >= 2u && budget >= ((int)lm + 2) * 8);
  if (a->anti_collapse_reserved)budget -= 8;
  if (cats_native_opus_celt_allocate(rr, start, end, a->offsets, caps, a->alloc_trim,
                                     budget, channels, lm, a))return -1;
  a->tell_bits = cats_native_opus_range_tell(rr);
  p->consumed_bits = a->tell_bits;
  if (!cats_native_opus_range_ok(rr) || a->tell_bits > total_bits + 8)return -1;
  for (ch = 0; ch < channels; ch++)for (i = 0; i < 21; i++)
      if (!isfinite(p->energy[ch * 21 + i]))return -1;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_H_P17 */

#ifndef CATS_NATIVE_OPUS_CELT_H_P18
#define CATS_NATIVE_OPUS_CELT_H_P18


#endif /* CATS_NATIVE_OPUS_CELT_H_P18 */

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

#ifndef CATS_NATIVE_OPUS_CELT_PCM_H_P1
#define CATS_NATIVE_OPUS_CELT_PCM_H_P1
#define CATS_NATIVE_OPUS_CELT_MONO_SAMPLES 120
#endif /* CATS_NATIVE_OPUS_CELT_PCM_H_P1 */

#ifndef CATS_NATIVE_OPUS_CELT_PCM_H_P2
#define CATS_NATIVE_OPUS_CELT_PCM_H_P2
#define CATS_NATIVE_OPUS_CELT_MONO_OVERLAP 60
/* Single-frame PCM function: CELT-only mono 48 kHz 2.5ms. The v140
 * decode_packet() wrapper supports RFC 6716 multi-frame packing. CELT stereo,
 * TF changes, and SILK/Hybrid are unsupported. Recursive PVQ/theta
 * splitting is implemented for this limited LM=0 mono configuration.
 * Unsupported conditions return -2 WITHOUT updating decoder state. */
typedef struct {
  float energy[42];
  float prev_log_energy[42], prev2_log_energy[42];
  float overlap[CATS_NATIVE_OPUS_CELT_MONO_OVERLAP];
  float deemph;
  float history[2048];
  int period, period_old, tapset, tapset_old;
  float gain, gain_old;
  uint32_t seed;
  unsigned split_count; /* diagnostic: successful recursive PVQ band splits */
  unsigned anti_collapse_reserved_count, anti_collapse_applied_count;
} cats_native_opus_celt_mono_state;

static inline void cats_native_opus_celt_mono_init(cats_native_opus_celt_mono_state *d)
{
  if (d) {
    unsigned i;
    memset(d, 0, sizeof(*d));
    for (i = 0; i < 42; i++)d->prev_log_energy[i] = d->prev2_log_energy[i] = -28.f;
  }
}
#endif /* CATS_NATIVE_OPUS_CELT_PCM_H_P2 */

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

#ifndef CATS_NATIVE_OPUS_CELT_PCM_H_P4
#define CATS_NATIVE_OPUS_CELT_PCM_H_P4

static inline uint32_t cats_native_opus_celt_mono_rand(uint32_t *seed)
{
  *seed = (*seed) * UINT32_C(1664525) + UINT32_C(1013904223);
  return *seed;
}

/* v130: RFC 6716 CELT recursive PVQ band splitting with theta coding.
 * The initial supported subset remains LM=0, mono CELT (2.5 ms). These
 * helpers deliberately maintain the normative range-decoder bit order.
 * Integer math is explicit to avoid undefined negative left shifts in C99.
 */
static inline uint32_t cats_native_opus_celt_mono_isqrt(uint32_t n)
{
  uint32_t r = (uint32_t)sqrt((double)n);
  while ((uint64_t)r * r > n)--r;
  while ((uint64_t)(r + 1u) * (r + 1u) <= n)++r;
  return r;
}

static inline int cats_native_opus_celt_mono_fracmul16(int a, int b)
{
  return (16384 + (int)(int16_t)a * (int)(int16_t)b) >> 15;
}

static inline int cats_native_opus_celt_mono_bitcos(int x)
{
  int x2 = (4096 + x * x) >> 13;
  return 1 + 32767 - x2 + cats_native_opus_celt_mono_fracmul16(x2,
         -7651 + cats_native_opus_celt_mono_fracmul16(x2,
             8277 + cats_native_opus_celt_mono_fracmul16(-626, x2)));
}

static inline int cats_native_opus_celt_mono_logtan(int sine, int cosine)
{
  int lc = (int)cats_native_opus_range_ilog((uint32_t)cosine);
  int ls = (int)cats_native_opus_range_ilog((uint32_t)sine);
  int ic, is;
  if (lc < 1 || ls < 1||lc>15 || ls > 15)return 0;
  ic = cosine << (15 - lc);
  is = sine << (15 - ls);
  return (ls - lc) * 2048 + cats_native_opus_celt_mono_fracmul16(is,
         cats_native_opus_celt_mono_fracmul16(is, -2597) +7932)
         - cats_native_opus_celt_mono_fracmul16(ic,
             cats_native_opus_celt_mono_fracmul16(ic, -2597) +7932);
}

static inline int cats_native_opus_celt_mono_theta(cats_native_opus_range *r, unsigned band,
    unsigned half, int *budget, int *remain,
    unsigned *fill, int *angle, int *mid, int *side, int *delta)
{
  static const int exp2tab[8] = {16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048};
  const int n = (int)half;
  int pulse_cap, offset, n2, qb, qn, theta = 0, qalloc;
  unsigned tell;
  if (!r || !budget || !remain || !fill || !angle || !mid || !side || !delta ||
      band >= 21 || half < 1 || half > 60)return -1;
  pulse_cap = cats_native_opus_celt_log2_frac(
                (unsigned)(cats_native_opus_celt_ebands[band + 1] - cats_native_opus_celt_ebands[band]), 3) -8;
  offset = pulse_cap / 2 - 4; /* LM=-1 on first recursive split */
  n2 = 2 * n - 1;
  qb = (*budget + n2 * offset) / n2;
  tell = cats_native_opus_range_tell_frac(r);
  qb = cats_native_opus_celt_min_i(qb, *budget - pulse_cap - 32);
  qb = cats_native_opus_celt_min_i(qb, 64);
  if (qb < 4)qn = 1;
  else {
    int v = exp2tab[qb & 7] >> (14 - (qb >> 3));
    qn = ((v + 1) >> 1) << 1;
  }
  if (qn < 1 || qn > 256)return -1;
  if (qn != 1) {
    /* Mono, one time block: triangular range distribution. */
    uint32_t h = (unsigned)qn >> 1;
    uint32_t ft = (h + 1u) * (h + 1u), fm = cats_native_opus_range_decode(r, ft);
    uint32_t fl, fs;
    if (fm < (h * (h + 1u)) >> 1) {
      uint32_t it = (cats_native_opus_celt_mono_isqrt(8u * fm + 1u) -1u) >> 1;
      fs = it + 1u;
      fl = (it * (it + 1u)) >> 1;
      theta = (int)it;
    } else {
      uint32_t q = (unsigned)qn;
      uint32_t it = (2u * (q + 1u) - cats_native_opus_celt_mono_isqrt(8u * (ft - fm - 1u) +1u)) >> 1;
      fs = q + 1u-it;
      fl = ft - ((q + 1u-it) * (q + 2u-it) >> 1);
      theta = (int)it;
    }
    cats_native_opus_range_update(r, fl, fl + fs, ft);
    if (r->error)return -1;
    theta = (theta * 16384) / qn;
  }
  qalloc = (int)cats_native_opus_range_tell_frac(r) - (int)tell;
  *budget -= qalloc;
  *remain -= qalloc;
  *angle = theta;
  if (theta == 0) {
    *mid = 32767;
    *side = 0;
    *fill &= 1u;
    *delta = -16384;
  } else if (theta == 16384) {
    *mid = 0;
    *side = 32767;
    *fill &= 2u;
    *delta = 16384;
  } else {
    *mid = cats_native_opus_celt_mono_bitcos(theta);
    *side = cats_native_opus_celt_mono_bitcos(16384 - theta);
    *delta = cats_native_opus_celt_mono_fracmul16((n - 1) * 128,
             cats_native_opus_celt_mono_logtan(*side, *mid));
  }
  return 0;
}

static inline int cats_native_opus_celt_mono_partition(cats_native_opus_range *r,
    float *x, const float *lb, unsigned n, unsigned band,
    int b, int lm, float gain, unsigned fill, unsigned spread,
    int *remain, uint32_t *seed, unsigned *mask, unsigned *split_count)
{
  int rate, q;
  unsigned i;
  if (!r || !x || !remain || !seed || !mask || !split_count || !n || n > 120 || band >= 21 || !isfinite(gain))return -1;
  /* Recurse if bits exceed the largest safe unsigned-32-bit PVQ codebook. */
  if (lm != -1 && n > 2 && !(n & 1)) {
    int maxbits;
    unsigned t;
    maxbits = -1;
    for (t = 0; t < 10; t++)if (cats_native_opus_celt_mono_cache_width[t] == n) {
        unsigned j = 40;
        while (j > 0 && cats_native_opus_celt_mono_cache_bits[t][j] < 0)--j;
        maxbits = cats_native_opus_celt_mono_cache_bits[t][j];
        break;
      }
    if (maxbits < 0)maxbits = cats_native_opus_celt_pvq_rate(n,
                                cats_native_opus_celt_get_pulses((int)cats_native_opus_celt_max_pseudo(n)));
    if (maxbits >= 0 && b > maxbits + 11) {
      unsigned h = n / 2, cm1 = 0, cm2 = 0;
      if (*split_count != UINT_MAX)++*split_count;
      int theta, mid, side, delta, mb, sb, rebalance;
      unsigned splitfill = (fill & 1u) | ((fill & 1u) << 1);
      if (cats_native_opus_celt_mono_theta(r, band, h, &b, remain, &splitfill,
                                           &theta, &mid, &side, &delta))return -1;
      mb = cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(b, (b - delta) / 2));
      sb = b - mb;
      rebalance = *remain;
      if (mb >= sb) {
        if (cats_native_opus_celt_mono_partition(r, x, lb, h, band, mb, -1,
            gain * (float)mid / 32768.f, splitfill & 1u, spread,
            remain, seed, &cm1, split_count))return -1;
        rebalance = mb - (rebalance - *remain);
        if (rebalance > 24 && theta != 0)sb += rebalance - 24;
        if (cats_native_opus_celt_mono_partition(r, x + h, lb ? lb + h : NULL, h, band, sb, -1,
            gain * (float)side / 32768.f, (splitfill >> 1) & 1u, spread,
            remain, seed, &cm2, split_count))return -1;
      } else {
        if (cats_native_opus_celt_mono_partition(r, x + h, lb ? lb + h : NULL, h, band, sb, -1,
            gain * (float)side / 32768.f, (splitfill >> 1) & 1u, spread,
            remain, seed, &cm2, split_count))return -1;
        rebalance = sb - (rebalance - *remain);
        if (rebalance > 24 && theta != 16384)mb += rebalance - 24;
        if (cats_native_opus_celt_mono_partition(r, x, lb, h, band, mb, -1,
            gain * (float)mid / 32768.f, splitfill & 1u, spread,
            remain, seed, &cm1, split_count))return -1;
      }
      *mask = cm1 | cm2;
      return 0;
    }
  }
  if (n == 1) {
    if (*remain >= 8) {
      x[0] = cats_native_opus_range_bits(r, 1) ? -gain : gain;
      *remain -= 8;
    } else x[0] = gain;
    *mask = 1u;
    return cats_native_opus_range_ok(r) ? 0 : -1;
  }
  q = cats_native_opus_celt_rate_to_index(n, b);
  rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
  *remain -= rate;
  while (q > 0 && *remain < 0) {
    *remain += rate;
    --q;
    rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
    *remain -= rate;
  }
  if (q) {
    int y[120];
    float e = 0.f, sc;
    unsigned k = cats_native_opus_celt_get_pulses(q);
    if (k > CATS_NATIVE_OPUS_CELT_PVQ_MAX_K || cats_native_opus_celt_pvq_decode(r, n, k, y, &e) || e <= 0.f)
      return -1;
    sc = gain / sqrtf(e);
    for (i = 0; i < n; i++)x[i] = sc * (float)y[i];
    if (cats_native_opus_celt_spread(x, n, 1, k, spread))return -1;
    *mask = 1u;
  } else if (!fill) {
    memset(x, 0, n * sizeof(float));
    *mask = 0;
  } else {
    for (i = 0; i < n; i++) {
      uint32_t rnd = cats_native_opus_celt_mono_rand(seed);
      x[i] = lb ? lb[i] + ((rnd & 0x8000u) ? (1.f / 256.f) : (-1.f / 256.f)) :
             (float)((int32_t)rnd >> 20);
    }
    if (cats_native_opus_celt_renormalise(x, n, gain))return -1;
    *mask = 1;
  }
  return cats_native_opus_range_ok(r) ? 0 : -1;
}

/* CELT comb postfilter (RFC 6716 sec. 4.3.7), with previous-block gains. */
static inline void cats_native_opus_celt_mono_comb(float mem[2048 + 180],
    int old_p, int new_p, float g0, float g1, int ts0, int ts1,
    unsigned samples)
{
  static const float taps[3][3] = {
    {0.30664062f, 0.21704102f, 0.12963867f},
    {0.4638672f, 0.2680664f, 0.f},
    {0.7998047f, 0.100097656f, 0.f}
  };
  int i, overlap;
  float g00, g01, g02, g10, g11, g12, x1, x2, x3, x4;
  if (g0 == 0.f && g1 == 0.f)return;
  if (old_p < 15)old_p = 15;
  if (new_p < 15)new_p = 15;
  if (old_p > 1022 || new_p > 1022 || ts0 < 0 || ts0 > 2 || ts1 < 0 || ts1 > 2)return;
  g00 = g0 * taps[ts0][0];
  g01 = g0 * taps[ts0][1];
  g02 = g0 * taps[ts0][2];
  g10 = g1 * taps[ts1][0];
  g11 = g1 * taps[ts1][1];
  g12 = g1 * taps[ts1][2];
  x1 = mem[2048 + 1 - new_p];
  x2 = mem[2048 - new_p];
  x3 = mem[2048 - new_p - 1];
  x4 = mem[2048 - new_p - 2];
  overlap = (g0 == g1 && old_p == new_p && ts0 == ts1) ? 0 : 120;
  for (i = 0; i < overlap; i++) {
    const int pos = 2048 + i;
    const float sine = sinf(1.57079632679489661923f * ((float)i + 0.5f) / 120.f);
    const float w = sinf(1.57079632679489661923f * sine * sine), f = w * w, a = 1.f-f;
    const float x0 = mem[pos + 2 - new_p];
    mem[pos] = mem[pos] + a * g00 * mem[pos - old_p]
               + a * g01 * (mem[pos + 1 - old_p] + mem[pos - old_p - 1])
               + a * g02 * (mem[pos + 2 - old_p] + mem[pos - old_p - 2])
               + f * g10 * x2 + f * g11 * (x1 + x3) + f * g12 * (x0 + x4);
    x4 = x3;
    x3 = x2;
    x2 = x1;
    x1 = x0;
  }
  if (g1 == 0.f)return;
  for (i = overlap; i < (int)samples; i++) {
    const int pos = 2048 + i;
    mem[pos] += g10 * mem[pos - new_p]
                + g11 * (mem[pos + 1 - new_p] + mem[pos - new_p - 1])
                + g12 * (mem[pos + 2 - new_p] + mem[pos - new_p - 2]);
  }
}

/* Read CELT comb parameters independently, keeping the standard bit sequence. */
static inline int cats_native_opus_celt_mono_pitch(const uint8_t *packet, size_t len,
    int *pitch, float *gain, int *tapset)
{
  static const uint8_t icdf[3] = {2, 1, 0};
  cats_native_opus_range d;
  unsigned tell, bits;
  if (!packet || !pitch || !gain || !tapset || len < 3)return -1;
  *pitch = 0;
  *gain = 0.f;
  *tapset = 0;
  if (cats_native_opus_range_init(&d, packet + 1, len - 1))return -1;
  bits = (unsigned)(len - 1) * 8;
  tell = cats_native_opus_range_tell(&d);
  if (tell >= bits || (tell == 1 && cats_native_opus_range_bit_logp(&d, 15)))return 0;
  tell = cats_native_opus_range_tell(&d);
  if (tell + 16 <= bits && cats_native_opus_range_bit_logp(&d, 1)) {
    unsigned octave = cats_native_opus_range_uint(&d, 6);
    if (octave > 5)return -1;
    *pitch = (int)((16u << octave) + cats_native_opus_range_bits(&d, 4u+octave)) - 1;
    *gain = 0.09375f * (float)(cats_native_opus_range_bits(&d, 3) +1u);
    if (cats_native_opus_range_tell(&d) +2 <= bits)
      *tapset = (int)cats_native_opus_range_icdf(&d, icdf, 3, 2);
  }
  return cats_native_opus_range_ok(&d) ? 0 : -1;
}

/* Produce one 120-sample mono block; state is committed only on success.
 * Output remains untouched on errors. -2 means a valid but unsupported mode.
 * The direct reference IMDCT is deliberately O(N^2), independent of libopus.
 */
static inline int cats_native_opus_celt_mono_decode(cats_native_opus_celt_mono_state *state,
    const uint8_t *packet, size_t len, float pcm[120])
{
  cats_native_opus_celt_probe_result probe;
  cats_native_opus_celt_allocation a;
  cats_native_opus_celt_mono_state working;
  cats_native_opus_range r;
  float x[120] = {0}, norm[100] = {0}, freq[120] = {0}, mid[120], v[180], out[120];
  float mem[2048 + 180];
  int pitch = 0, tapset = 0;
  float pitch_gain = 0.f;
  unsigned collapse[21] = {0}, i, k, lowband_offset = 0, end;
  int balance, update_lowband = 1;
  const int total_bits = (int)((len > 0 ? len - 1 : 0) * 64);
  if (!state || !packet || !pcm || len < 3 || len > 1276)return -1;
  if ((packet[0] >> 3) != 16 && (packet[0] >> 3) != 20 &&
      (packet[0] >> 3) != 24 && (packet[0] >> 3) != 28)return -2;
  if ((packet[0] & 7) != 0)return -2;
  end = cats_native_opus_celt_end_band(packet[0] >> 3);
  working = *state;
  cats_native_opus_celt_probe_init(&probe);
  memcpy(probe.energy, working.energy, sizeof(probe.energy));
  if (cats_native_opus_celt_packet_allocation_state(packet, len, &probe, &a, &r))return -1;
  if (probe.lm != 0 || probe.channels != 1)return -2;
  if (cats_native_opus_celt_mono_pitch(packet, len, &pitch, &pitch_gain, &tapset))return -1;
  if (probe.silence) {
    memset(out, 0, sizeof(out));
    memset(working.overlap, 0, sizeof(working.overlap));
    working.deemph = 0.f;
    for (i = 0; i < 42; i++)working.energy[i] = -28.f;
    memcpy(pcm, out, sizeof(out));
    *state = working;
    return 0;
  }
  for (i = 0; i < 21; i++)if (a.tf[i] != 0)return -2;
  if (cats_native_opus_celt_fine(&r, probe.energy, a.fine, 0, end, 1))return -1;
  balance = a.balance;
  for (i = 0; i < end; i++) {
    const unsigned lo = cats_native_opus_celt_ebands[i], hi = cats_native_opus_celt_ebands[i + 1], n = hi - lo;
    const int tell = (int)cats_native_opus_range_tell_frac(&r);
    int remaining, b;
    unsigned fill = 1, eff = 0;
    if (i > 0)balance -= tell;
    remaining = total_bits - tell - 1;
    b = i < a.coded_bands ?
        cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(16383,
                                    cats_native_opus_celt_min_i(remaining + 1, a.pulses[i] + balance /
                                      cats_native_opus_celt_min_i(3, (int)a.coded_bands - (int)i)))) : 0;
    if ((lo >= n || i == 1) && (update_lowband || !lowband_offset))lowband_offset = i;
    if (lowband_offset && a.spread != 3) {
      unsigned idx, mask = 0, from, to;
      eff = cats_native_opus_celt_ebands[lowband_offset] > n ?
            cats_native_opus_celt_ebands[lowband_offset] - n : 0;
      from = lowband_offset;
      while (from > 0 && cats_native_opus_celt_ebands[from] > eff)--from;
      to = lowband_offset;
      while (to < i && cats_native_opus_celt_ebands[to] < eff + n)++to;
      for (idx = from; idx < to; idx++)mask |= collapse[idx];
      fill = mask;
    }
    {
      const float *lb = (lowband_offset && a.spread != 3) ? norm + eff : NULL;
      if (cats_native_opus_celt_mono_partition(&r, x + lo, lb, n, i, b, 0, 1.f, fill,
          (unsigned)a.spread, &remaining,
          &working.seed, &collapse[i], &working.split_count))return -1;
    }
    if (i < 20) {
      for (k = 0; k < n; k++)norm[lo + k] = sqrtf((float)n) * x[lo + k];
    }
    balance += a.pulses[i] + tell;
    update_lowband = b > ((int)n << 3);
  }
  if (cats_native_opus_celt_fine_final(&r, probe.energy, a.fine, a.priority, 0, end, 1,
                                       (int)(len - 1) * 8 - (int)cats_native_opus_range_tell(&r)))return -1;
  if (!cats_native_opus_range_ok(&r))return -1;
  for (i = 0; i < end; i++) {
    float gain = exp2f(fminf(32.f, probe.energy[i] + cats_native_opus_celt_e_means[i]));
    for (k = cats_native_opus_celt_ebands[i]; k < cats_native_opus_celt_ebands[i + 1]; k++)
      freq[k] = x[k] * gain;
  }
  if (cats_native_opus_celt_imdct(freq, 120, mid))return -1;
  memcpy(v, working.overlap, 60 * sizeof(float));
  memcpy(v + 60, mid, 120 * sizeof(float));
  for (i = 0; i < 60; i++) {
    const double t = 1.57079632679489661923 * ((double)i + 0.5) / 120.0;
    const float s = (float)sin(t);
    const float w1 = (float)sin(1.57079632679489661923 * (double)s * s);
    const double tr = 1.57079632679489661923 * ((double)(119 - i) +0.5) / 120.0;
    const float s2 = (float)sin(tr);
    const float w2 = (float)sin(1.57079632679489661923 * (double)s2 * s2);
    const float x1 = v[119 - i], x2 = v[i];
    v[i] = x2 * w2 - x1 * w1;
    v[119 - i] = x2 * w1 + x1 * w2;
  }
  memcpy(working.overlap, v + 120, 60 * sizeof(float));
  memcpy(mem, working.history, sizeof(working.history));
  memcpy(mem + 2048, v, sizeof(v));
  cats_native_opus_celt_mono_comb(mem, working.period_old, working.period,
                                  working.gain_old, working.gain,
                                  working.tapset_old, working.tapset, 120u);
  memcpy(working.history, mem + 120, 2048 * sizeof(float));
  working.period_old = working.period;
  working.gain_old = working.gain;
  working.tapset_old = working.tapset;
  working.period = pitch;
  working.gain = pitch_gain;
  working.tapset = tapset;
  for (i = 0; i < 120; i++) {
    float y = mem[2048 + i] + working.deemph + 1e-30f;
    working.deemph = 0.8500061f * y;
    out[i] = y / 32768.f;
    if (!isfinite(out[i]) || fabsf(out[i]) > 32.f)return -1;
  }
  if (!probe.transient) {
    memcpy(working.prev2_log_energy, working.prev_log_energy, sizeof(working.prev_log_energy));
    memcpy(working.prev_log_energy, probe.energy, sizeof(probe.energy));
  } else for (i = 0; i < 42; i++)working.prev_log_energy[i] =
        fminf(working.prev_log_energy[i], probe.energy[i]);
  memcpy(working.energy, probe.energy, sizeof(probe.energy));
  for (i = end; i < 21; i++)working.energy[i] = 0.f;
  for (i = 0; i < 21; i++)working.energy[i + 21] = working.energy[i];
  working.seed = r.rng;
  memcpy(pcm, out, sizeof(out));
  *state = working;
  return 0;
}

/* v140: native CELT 2.5ms mono Opus packet/frame packing (RFC 6716 3.2).
 * Supports TOC code 0/1/2/3, padded code3 CBR/VBR, up to 48 frames.
 * All frames share the same decoder state and reset their arithmetic range
 * state, but NOT overlap, energy, postfilter, or deemphasis memory.
 * The entire packet is transactional: malformed subframes, insufficient
 * capacity, and unsupported codecs leave decoder/output unchanged.
 * Maximum result: 5760 float samples (120 ms at 48 kHz).
 */
static inline int cats_native_opus_celt_mono_decode_packet(
  cats_native_opus_celt_mono_state *state, const uint8_t *packet, size_t len,
  float *pcm, size_t capacity, size_t *samples_written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_mono_state next;
  float staged[5760];
  uint8_t single[1276];
  unsigned i;
  size_t n;
  int rc;
  if (!state || !packet || !pcm || !samples_written || len < 2)return -1;
  if ((packet[0] & 4u) != 0 || (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u ||
      ((packet[0] >> 3) & 3u) != 0u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 1 || frames.samples_per_frame != 120u ||
      frames.count > 48u)return -2;
  n = 120u * (size_t)frames.count;
  if (capacity < n)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    size_t size = frames.frame[i].bytes;
    if (!size || size > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, size);
    rc = cats_native_opus_celt_mono_decode(&next, single, size + 1u, staged + 120u * i);
    if (rc)return rc;
  }
  memcpy(pcm, staged, n * sizeof(float));
  *state = next;
  *samples_written = n;
  return 0;
}

/* v143: CELT 5ms reads the comb postfilter parameters (pitch/gain/tapset),
 * retaining postfilter memory across frames. Prior to v143 these values were
 * silently forced to zero; tonal sources were attenuated by roughly 9 dB.
 * The result is still experimental, especially for noise/transient content.
 * v142: native 5ms (LM=1), mono, long-block CELT PCM. Experimental.
 * Shares 2.5ms state layout but uses 240-sample MDCT and a 60-sample overlap.
 * Unsupported transient/TF modes return -2 without committing state.
 * Low-bitrate 5ms is an incremental native extension, not full CELT. */
/* In a time-divided band, the two recursive halves each describe
 * half the collapse-mask bits.  Theta endpoints must retain ALL short
 * blocks of the corresponding half, not just the first bit. */
static inline unsigned cats_native_opus_celt_mono_theta_fill(unsigned fill,
    unsigned blocks,
    unsigned theta)
{
  unsigned half = (blocks + 1u) >> 1u;
  unsigned lo = (1u << half) -1u;
  if (theta == 0u)return fill & lo;
  if (theta == 16384u)return fill & (lo << half);
  return fill;
}

static inline int cats_native_opus_celt_mono_lm_partition(cats_native_opus_range *r,
    float *x, const float *lb, unsigned n, unsigned band, int b, int lm,
    float gain, unsigned fill, unsigned spread, unsigned blocks, int *remain,
    uint32_t *seed, unsigned *mask, unsigned *split_count)
{
  int rate, q;
  unsigned i;
  if (!r || !x || !remain || !seed || !mask || !split_count || !n || n > 960u ||
      band >= 21 || lm < -1 || lm > 3 || (blocks != 1 && blocks != 2 && blocks != 4 && blocks != 8 && blocks != 16) ||
      n % blocks || !isfinite(gain))return -1;
  if (lm != -1 && n > 2 && !(n & 1u)) {
    int maxbits;
    unsigned t;
    maxbits = -1;
    for (t = 0; t < 10; t++)if (cats_native_opus_celt_mono_cache_width[t] == n) {
        unsigned j = 40;
        while (j > 0 && cats_native_opus_celt_mono_cache_bits[t][j] < 0)--j;
        maxbits = cats_native_opus_celt_mono_cache_bits[t][j];
        break;
      }
    if (maxbits < 0) {
      unsigned maxq = cats_native_opus_celt_max_pseudo(n);
      maxbits = cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses((int)maxq));
    }
    if (maxbits >= 0 && b > maxbits + 11) {
      unsigned half = n / 2, cm1 = 0, cm2 = 0;
      int mid, side, delta, mb, sb, rebalance;
      unsigned splitfill = blocks == 1 ? ((fill & 1u) | ((fill & 1u) << 1)) : fill;
      int theta_budget = b;
      unsigned sub_blocks = (blocks + 1u) / 2u;
      /* Generalized compute_qn with normative LM in CELT band splitting. */
      static const int exp2tab[8] = {16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048};
      int pulse_cap = cats_native_opus_celt_log2_frac((unsigned)
                      (cats_native_opus_celt_ebands[band + 1] - cats_native_opus_celt_ebands[band]), 3)
                      + (lm - 1) * 8;   /* compute_theta runs after LM is decremented for the split */
      int offset = pulse_cap / 2 - 4;
      int n2 = 2 * (int)half - 1;
      int qb = (b + n2 * offset) / n2;
      int qn, theta = 0, qalloc;
      unsigned tell = cats_native_opus_range_tell_frac(r);
      qb = cats_native_opus_celt_min_i(qb, b - pulse_cap - 32);
      qb = cats_native_opus_celt_min_i(qb, 64);
      if (qb < 4)qn = 1;
      else {
        int v = exp2tab[qb & 7] >> (14 - (qb >> 3));
        qn = ((v + 1) >> 1) << 1;
      }
      if (qn < 1 || qn > 256)return -1;
      if (qn != 1) {
        uint32_t h = (unsigned)qn >> 1, ft = (h + 1u) * (h + 1u);
        uint32_t fm = 0, fl, fs;
        if (blocks > 1) {
          theta = (int)cats_native_opus_range_uint(r, (unsigned)qn + 1u);
          if (!cats_native_opus_range_ok(r))return -1;
        } else {
          fm = cats_native_opus_range_decode(r, ft);
          if (fm < (h * (h + 1u) >> 1)) {
            uint32_t it = (cats_native_opus_celt_mono_isqrt(8u * fm + 1u) -1u) >> 1;
            fs = it + 1u;
            fl = it * (it + 1u) >> 1;
            theta = (int)it;
          } else {
            uint32_t q = (unsigned)qn;
            uint32_t it = (2u * (q + 1u) - cats_native_opus_celt_mono_isqrt(8u * (ft - fm - 1u) +1u)) >> 1;
            fs = q + 1u-it;
            fl = ft - ((q + 1u-it) * (q + 2u-it) >> 1);
            theta = (int)it;
          }
          cats_native_opus_range_update(r, fl, fl + fs, ft);
          if (r->error)return -1;
        }
        theta = theta * 16384 / qn;
      }
      qalloc = (int)cats_native_opus_range_tell_frac(r) - (int)tell;
      theta_budget -= qalloc;
      *remain -= qalloc;
      if (theta == 0) {
        mid = 32767;
        side = 0;
        splitfill = cats_native_opus_celt_mono_theta_fill(splitfill, blocks, 0u);
        delta = -16384;
      } else if (theta == 16384) {
        mid = 0;
        side = 32767;
        splitfill = cats_native_opus_celt_mono_theta_fill(splitfill, blocks, 16384u);
        delta = 16384;
      } else {
        mid = cats_native_opus_celt_mono_bitcos(theta);
        side = cats_native_opus_celt_mono_bitcos(16384 - theta);
        delta = cats_native_opus_celt_mono_fracmul16(((int)half - 1) * 128,
                cats_native_opus_celt_mono_logtan(side, mid));
      }
      if (blocks > 1 && (theta & 0x3fff)) {         /* more bits to low-energy short blocks (pre-echo / forward masking) */
        if (theta > 8192)delta -= delta >> (4 - (lm - 1));
        else {
          int t = delta + (int)(((unsigned)half << 3) >> (5 - (lm - 1)));
          delta = t < 0 ? t : 0;
        }
      }
      mb = cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(theta_budget, (theta_budget - delta) / 2));
      sb = theta_budget - mb;
      rebalance = *remain;
      if (*split_count != UINT_MAX)++*split_count;
      if (mb >= sb) {
        if (cats_native_opus_celt_mono_lm_partition(r, x, lb, half, band, mb, lm - 1,
            gain * (float)mid / 32768.f, splitfill & ((1u << sub_blocks) -1u), spread, sub_blocks,
            remain, seed, &cm1, split_count))return -1;
        rebalance = mb - (rebalance - *remain);
        if (rebalance > 24 && theta != 0)sb += rebalance - 24;
        if (cats_native_opus_celt_mono_lm_partition(r, x + half, lb ? lb + half : NULL,
            half, band, sb, lm - 1, gain * (float)side / 32768.f,
            splitfill >> sub_blocks, spread, sub_blocks, remain, seed, &cm2, split_count))return -1;
      } else {
        if (cats_native_opus_celt_mono_lm_partition(r, x + half, lb ? lb + half : NULL,
            half, band, sb, lm - 1, gain * (float)side / 32768.f,
            splitfill >> sub_blocks, spread, sub_blocks, remain, seed, &cm2, split_count))return -1;
        rebalance = sb - (rebalance - *remain);
        if (rebalance > 24 && theta != 16384)mb += rebalance - 24;
        if (cats_native_opus_celt_mono_lm_partition(r, x, lb, half, band, mb, lm - 1,
            gain * (float)mid / 32768.f, splitfill & ((1u << sub_blocks) -1u), spread, sub_blocks,
            remain, seed, &cm1, split_count))return -1;
      }
      *mask = cm1 | (cm2 << (blocks>>1));
      return 0;
    }
  }
  if (n == 1) {
    if (*remain >= 8) {
      x[0] = cats_native_opus_range_bits(r, 1) ? -gain : gain;
      *remain -= 8;
    } else x[0] = gain;
    *mask = 1;
    return cats_native_opus_range_ok(r) ? 0 : -1;
  }
  q = cats_native_opus_celt_rate_to_index(n, b);
  rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
  *remain -= rate;
  while (q > 0 && *remain < 0) {
    *remain += rate;
    --q;
    rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
    *remain -= rate;
  }
  if (q) {
    int y[960];
    float e = 0.f, sc;
    unsigned k = cats_native_opus_celt_get_pulses(q);
    if (k > CATS_NATIVE_OPUS_CELT_PVQ_MAX_K || cats_native_opus_celt_pvq_decode(r, n, k, y, &e) || e <= 0.f)return -1;
    sc = gain / sqrtf(e);
    for (i = 0; i < n; i++)x[i] = sc * (float)y[i];
    if (cats_native_opus_celt_spread(x, n, blocks, k, spread))return -1;
    if (blocks > 1) {
      unsigned w = n / blocks;
      *mask = 0;
      if (w == 0u)return -1;
      for (i = 0; i < n; i++)if (y[i] != 0) * mask |= 1u << (i / w);
    } else *mask = 1u;
  } else if (!fill) {
    memset(x, 0, n * sizeof(float));
    *mask = 0;
  } else {
    for (i = 0; i < n; i++) {
      uint32_t rnd = cats_native_opus_celt_mono_rand(seed);
      x[i] = lb ? lb[i] + ((rnd & 0x8000u) ? (1.f / 256.f) : (-1.f / 256.f)) : (float)((int32_t)rnd >> 20);
    }
    if (cats_native_opus_celt_renormalise(x, n, gain))return -1;
    *mask = fill;
  }
  return cats_native_opus_range_ok(r) ? 0 : -1;
}

/* v145: CELT LM=1 mono TF conversion: 1/2/4 PVQ partitions and Haar
 * time resolution changes. The output is always 2.5/5ms MDCT-domain shape,
 * irrespective of the temporary PVQ partition stride.
 */
static inline void cats_native_opus_celt_haar_stride(float *x, unsigned n0, unsigned stride)
{
  unsigned j, i;
  const float inv = 0.7071067811865475244f;
  for (i = 0; i < stride; i++)for (j = 0; j < n0 / 2u; j++) {
      unsigned aidx = stride * (2u * j) + i, bidx = aidx + stride;
      float a = x[aidx] * inv, b = x[bidx] * inv;
      x[aidx] = a + b;
      x[bidx] = a - b;
    }
}

/* CELT Hadamard permutations from RFC 6716 / Filmcraft celt/tables.rs.
 * The sequence is indexed at (stride-2), for strides 2,4,8,16.
 * For non-transient long blocks, the permutation is normative (not identity).
 */
static const uint8_t cats_native_opus_celt_ordery[30] = {
  1, 0, 3, 0, 2, 1, 7, 0, 4, 3, 6, 1, 5, 2,
  15, 0, 8, 7, 12, 3, 11, 4, 14, 1, 9, 6, 13, 2, 10, 5
};

static inline unsigned cats_native_opus_celt_shape_perm(unsigned stride, unsigned i, int hadamard)
{
  return hadamard ? cats_native_opus_celt_ordery[stride - 2u+i] : i;
}

static inline void cats_native_opus_celt_interleave_shape(float *x, unsigned n,
    unsigned stride, int hadamard)
{
  float tmp[960];
  unsigned j, i, h = n / stride;
  for (j = 0; j < h; j++)for (i = 0; i < stride; i++) {
      unsigned ord = cats_native_opus_celt_shape_perm(stride, i, hadamard);
      tmp[j * stride + i] = x[ord * h + j];
    }
  memcpy(x, tmp, n * sizeof(float));
}

static inline void cats_native_opus_celt_deinterleave_shape(float *x, unsigned n,
    unsigned stride, int hadamard)
{
  float tmp[960];
  unsigned j, i, h = n / stride;
  for (j = 0; j < h; j++)for (i = 0; i < stride; i++) {
      unsigned ord = cats_native_opus_celt_shape_perm(stride, i, hadamard);
      tmp[ord * h + j] = x[j * stride + i];
    }
  memcpy(x, tmp, n * sizeof(float));
}

/* Reverse CELT's per-band time-frequency transform around PVQ decoding.
 * B = number of time blocks (1 for long MDCT, 2/4/8 for short blocks).
 * A positive tf merges time blocks; a negative tf subdivides until the
 * available frequency bins become odd, precisely as in Filmcraft bands.rs.
 */
static inline int cats_native_opus_celt_mono_band_tf(cats_native_opus_range *r, float *x,
    const float *lowband, unsigned n, unsigned band, int b, int lm, int tf,
    unsigned B, unsigned fill, unsigned spread, int *remain, uint32_t *seed,
    unsigned *mask, unsigned *split_count)
{
  static const unsigned bit_interleave[16] = {0, 1, 1, 1, 2, 3, 3, 3, 2, 3, 3, 3, 2, 3, 3, 3};
  static const unsigned bit_deinterleave[16] = {
    0x00, 0x03, 0x0c, 0x0f, 0x30, 0x33, 0x3c, 0x3f,
    0xc0, 0xc3, 0xcc, 0xcf, 0xf0, 0xf3, 0xfc, 0xff
  };
  unsigned nb, bb, rec = 0, div = 0, k, cb, cm = 0, orig = n;
  const int longblocks = B == 1u;
  float lbcopy[960];
  const float *lb = lowband;
  if (!n || n > 960 || B == 0 || B > 8 || n % B || tf < -(int)lm || tf > (int)lm)return -2;
  if (lowband) {
    memcpy(lbcopy, lowband, n * sizeof(float));
    lb = lbcopy;
  }
  nb = n / B;
  bb = B;
  if (tf > 0)rec = (unsigned)tf;
  if (rec && rec > cats_native_opus_range_ilog(B) -1u)return -2;
  for (k = 0; k < rec; k++) {
    if (lb)cats_native_opus_celt_haar_stride(lbcopy, n >> k, 1u << k);
    fill = bit_interleave[fill & 15u] | (bit_interleave[(fill >> 4) & 15u] << 2);
  }
  bb >>= rec;
  nb <<= rec;
  while ((nb & 1u) == 0u && tf < 0) {
    if (lb)cats_native_opus_celt_haar_stride(lbcopy, nb, bb);
    fill |= fill << bb;
    bb <<= 1u;
    nb >>= 1u;
    ++div;
    ++tf;
  }
  cb = bb << rec;
  if (cb > 16u || n % cb)return -2;
  if (bb > 1 && lb)cats_native_opus_celt_deinterleave_shape(lbcopy, n, cb, longblocks);
  if (cats_native_opus_celt_mono_lm_partition(r, x, lb, n, band, b, lm, 1.f, fill, spread,
      bb, remain, seed, &cm, split_count))return -1;
  if (bb > 1)cats_native_opus_celt_interleave_shape(x, n, cb, longblocks);
  nb = n / B;
  bb = B;
  nb = (nb << rec)>>div;
  bb = (bb >> rec) << div;
  for (k = 0; k < div; k++) {
    bb >>= 1u;
    nb <<= 1u;
    cm |= cm >> bb;
    cats_native_opus_celt_haar_stride(x, nb, bb);
  }
  for (k = 0; k < rec; k++) {
    cm = bit_deinterleave[cm & 15u];
    cats_native_opus_celt_haar_stride(x, orig >> k, 1u << k);
  }
  bb <<= rec;
  *mask = cm & ((1u << bb) -1u);
  return 0;
}

/* RFC 6716 4.3.5 transient anti-collapse: refill empty time blocks
 * using low-amplitude noise and renormalize each reconstructed band.
 * The RNG for this synthesis operation is local, as in filmcraft CELT.
 * Only invoked when the explicitly coded anti-collapse raw bit is set. */
static inline int cats_native_opus_celt_mono_anti_collapse(float *x,
    const unsigned collapse[21], unsigned lm, unsigned end,
    const float current_e[42], const float old_e[42], const float older_e[42],
    const int pulses[21], uint32_t seed)
{
  unsigned i, k, j, mm = 1u << lm;
  if (!x || !collapse || !current_e || !old_e || !older_e || !pulses || lm < 2 || lm > 3 || end > 21)return -1;
  for (i = 0; i < end; i++) {
    unsigned n0 = cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i];
    unsigned depth = (unsigned)(pulses[i] + 1) / (n0 ? n0 : 1u);
    depth >>= lm;
    float thresh = 0.5f * exp2f(-0.125f * (float)depth);
    float p1 = fmaxf(old_e[i], old_e[i + 21]);
    float p2 = fmaxf(older_e[i], older_e[i + 21]);
    float ediff = fmaxf(0.f, current_e[i] - fminf(p1, p2));
    float amp = 2.f * exp2f(-ediff);
    int filled = 0;
    if (lm == 3u)amp *= 1.4142135623730951f;
    amp = fminf(amp, thresh) / sqrtf((float)(n0 * mm));
    if (!isfinite(amp))return -1;
    for (k = 0; k < mm; k++)if (!(collapse[i] & (1u << k))) {
        for (j = 0; j < n0; j++) {
          seed = cats_native_opus_celt_mono_rand(&seed);
          x[(cats_native_opus_celt_ebands[i] << lm) + (j << lm) + k] = (seed & 0x8000u) ? amp : -amp;
        }
        filled = 1;
      }
    if (filled && cats_native_opus_celt_renormalise(
          x + (cats_native_opus_celt_ebands[i] << lm), n0 * mm, 1.f))return -1;
  }
  return 0;
}

/* RFC 6716 4.3.5 anti-collapse for any channel count: the LCG runs band by band, channel inside band. */
static inline int cats_native_opus_celt_anti_collapse_n(float *const xc[2], unsigned nch,
    const unsigned collapse[21], unsigned lm, unsigned end,
    const float cur[42], const float old[42], const float older[42],
    const int pulses[21], uint32_t seed)
{
  unsigned i, c, k, j, mm = 1u << lm;
  if (!xc || !collapse || !cur || !old || !older || !pulses || lm < 2 || lm > 3 || end > 21 || nch < 1 || nch > 2)return -1;
  for (i = 0; i < end; i++) {
    unsigned n0 = cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i];
    unsigned depth = (unsigned)(pulses[i] + 1) / (n0 ? n0 : 1u);
    float thresh;
    depth >>= lm;
    thresh = 0.5f * exp2f(-0.125f * (float)depth);
    for (c = 0; c < nch; c++) {
      float p1 = old[c * 21 + i], p2 = older[c * 21 + i], ediff, amp;
      int filled = 0;
      float *x = xc[c] + (cats_native_opus_celt_ebands[i] << lm);
      if (nch == 1) {
        p1 = fmaxf(p1, old[21 + i]);
        p2 = fmaxf(p2, older[21 + i]);
      }
      ediff = fmaxf(0.f, cur[c * 21 + i] - fminf(p1, p2));
      amp = 2.f * exp2f(-ediff);
      if (lm == 3u)amp *= 1.4142135623730951f;
      amp = fminf(amp, thresh) / sqrtf((float)(n0 * mm));
      if (!isfinite(amp))return -1;
      for (k = 0; k < mm; k++)if (!(collapse[i] & (1u << k))) {
          for (j = 0; j < n0; j++) {
            seed = cats_native_opus_celt_mono_rand(&seed);
            x[(j << lm) + k] = (seed & 0x8000u) ? amp : -amp;
          }
          filled = 1;
        }
      if (filled && cats_native_opus_celt_renormalise(x, n0 * mm, 1.f))return -1;
    }
  }
  return 0;
}

/* Native 5/10/20ms mono CELT, 240/480/960 float samples. Error preserves output/state.
 * Supports limited LM=1 TF/Haar modes and both long/short 2.5ms blocks;
 * this is not a general-purpose Opus decoder. */
/* Native mono LM=1 (5ms), LM=2 (10ms), LM=3 (20ms).
 * v156 supports positive and negative TF resolution changes through multi-level
 * Haar and Hadamard steps; the long-frame decoder remains experimental. */
static inline int cats_native_opus_celt_mono_decode_lm123(cats_native_opus_celt_mono_state *state,
    const uint8_t *packet, size_t len, float *pcm, unsigned want_lm)
{
  cats_native_opus_celt_probe_result probe;
  cats_native_opus_celt_allocation a;
  cats_native_opus_celt_mono_state working;
  cats_native_opus_range r;
  float x[960] = {0}, norm[960] = {0}, freq[960] = {0}, mid[960], v[1020], out[960];
  const unsigned ns = 120u << want_lm;
  float mem[2048 + 1020];
  unsigned collapse[21] = {0}, i, k, lowband_offset = 0, end;
  int balance, update_lowband = 1, pitch = 0, tapset = 0;
  float pitch_gain = 0.f;
  int total_bits;
  if (!state || !packet || !pcm || len < 3 || len > 1276 || want_lm < 1 || want_lm > 3)return -1;
  /* The 20ms path is only validated for short low-rate packets.
   * Do not accept larger payloads that produce misleading PCM. */
  if (((packet[0] >> 3) & 3) != want_lm || ((packet[0] >> 3) < 16) ||
      ((packet[0] >> 3) > 31) || (packet[0] & 7) != 0)return -2;
  end = cats_native_opus_celt_end_band(packet[0] >> 3);
  total_bits = (int)(len - 1) * 64;
  working = *state;
  cats_native_opus_celt_probe_init(&probe);
  memcpy(probe.energy, working.energy, sizeof(probe.energy));
  if (cats_native_opus_celt_packet_allocation_state(packet, len, &probe, &a, &r))return -1;
  if (probe.lm != want_lm || probe.channels != 1)return -2;
  if (a.anti_collapse_reserved) {
    total_bits -= 8;
    if (working.anti_collapse_reserved_count != UINT_MAX)working.anti_collapse_reserved_count++;
  }
  if (cats_native_opus_celt_mono_pitch(packet, len, &pitch, &pitch_gain, &tapset))return -1;
  if (probe.silence) {
    memset(out, 0, ns * sizeof(float));
    memset(working.overlap, 0, sizeof(working.overlap));
    working.deemph = 0.f;
    for (i = 0; i < 42; i++) {
      working.energy[i] = -28.f;
      working.prev_log_energy[i] = -28.f;
      working.prev2_log_energy[i] = -28.f;
    }
    memcpy(pcm, out, ns * sizeof(float));
    *state = working;
    return 0;
  }
  /* LM=1..3 time-frequency resolution adjustments. The mono band
   * path now handles multi-level Haar and Hadamard permutations, with
   * transactionality retained. Unverified PCM remains opt-in only. */
  for (i = 0; i < end; i++)if (a.tf[i] < -(int)want_lm || a.tf[i] > (int)want_lm ||
                                 (a.tf[i] > 0 && !probe.transient))return -2;
  if (cats_native_opus_celt_fine(&r, probe.energy, a.fine, 0, end, 1))return -1;
  balance = a.balance;
  for (i = 0; i < end; i++) {
    unsigned lo = (unsigned)cats_native_opus_celt_ebands[i] * (1u << want_lm);
    unsigned hi = (unsigned)cats_native_opus_celt_ebands[i + 1] * (1u << want_lm), n = hi - lo;
    int tell = (int)cats_native_opus_range_tell_frac(&r);
    int remaining, b, use_lb;
    unsigned fill = probe.transient ? ((1u << (1u << want_lm)) - 1u) : 1u, eff = 0;
    if (i > 0)balance -= tell;
    remaining = total_bits - tell - 1;
    b = i < a.coded_bands ? cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(16383,
        cats_native_opus_celt_min_i(remaining + 1, a.pulses[i] + balance /
                                    cats_native_opus_celt_min_i(3, (int)a.coded_bands - (int)i)))) : 0;
    if ((lo >= n || i == 1) && (update_lowband || !lowband_offset))lowband_offset = i;
    use_lb = lowband_offset && (a.spread != 3 || probe.transient || a.tf[i] < 0);
    if (use_lb) {
      unsigned idx, mask = 0, from, to;
      eff = cats_native_opus_celt_ebands[lowband_offset] * (1u << want_lm) > n ?
            cats_native_opus_celt_ebands[lowband_offset] * (1u << want_lm) - n : 0;
      from = lowband_offset;
      while (from > 0 && cats_native_opus_celt_ebands[from] * (1u << want_lm) > eff)--from;
      to = lowband_offset;
      while (to < i && cats_native_opus_celt_ebands[to] * (1u << want_lm) < eff + n)++to;
      for (idx = from; idx < to; idx++)mask |= collapse[idx];
      fill = mask;
    }
    {
      const float *lb = use_lb ? norm + eff : NULL;
      const unsigned blocks = probe.transient ? (1u << want_lm) : 1u;
      int rc = cats_native_opus_celt_mono_band_tf(&r, x + lo, lb, n, i, b, (int)want_lm,
               a.tf[i], blocks, fill, (unsigned)a.spread, &remaining,
               &working.seed, &collapse[i], &working.split_count);
      if (rc)return rc;
    }
    if (i < 20)for (k = 0; k < n; k++)norm[lo + k] = sqrtf((float)n) * x[lo + k];
    balance += a.pulses[i] + tell;
    update_lowband = b > ((int)n << 3);
  }
  unsigned anti_collapse_enabled = 0;
  if (a.anti_collapse_reserved) {
    anti_collapse_enabled = cats_native_opus_range_bits(&r, 1u);
    if (!cats_native_opus_range_ok(&r))return -1;
  }
  if (cats_native_opus_celt_fine_final(&r, probe.energy, a.fine, a.priority, 0, end, 1,
                                       (int)(len - 1) * 8 - (int)cats_native_opus_range_tell(&r)))return -1;
  if (anti_collapse_enabled) {
    if (cats_native_opus_celt_mono_anti_collapse(x, collapse, want_lm, end,
        probe.energy, working.prev_log_energy, working.prev2_log_energy,
        a.pulses, working.seed))return -1;
    if (working.anti_collapse_applied_count != UINT_MAX)working.anti_collapse_applied_count++;
  }
  if (!cats_native_opus_range_ok(&r))return -1;
  for (i = 0; i < end; i++) {
    float gain = exp2f(fminf(32.f, probe.energy[i] + cats_native_opus_celt_e_means[i]));
    for (k = (unsigned)cats_native_opus_celt_ebands[i] * (1u << want_lm); k < (unsigned)cats_native_opus_celt_ebands[i + 1] * (1u << want_lm); k++)freq[k] = x[k] * gain;
  }
  memcpy(v, working.overlap, 60 * sizeof(float));
  for (unsigned block = 0; block < (probe.transient ? (1u << want_lm) : 1u); block++) {
    unsigned length = probe.transient ? 120u : ns;
    if (probe.transient) {
      float short_freq[120];
      for (k = 0; k < 120; k++)short_freq[k] = freq[(1u << want_lm) * k + block];
      if (cats_native_opus_celt_imdct(short_freq, 120, mid))return -1;
    } else if (cats_native_opus_celt_imdct(freq, ns, mid))return -1;
    memcpy(v + 60 + block * 120u, mid, length * sizeof(float));
    for (i = 0; i < 60; i++) {
      const unsigned offset = block * 120u;
      const double t = 1.57079632679489661923 * ((double)i + 0.5) / 120.0;
      const float sn = (float)sin(t), w1 = (float)sin(1.57079632679489661923 * (double)sn * sn);
      const double tr = 1.57079632679489661923 * ((double)(119 - i) +0.5) / 120.0;
      const float sn2 = (float)sin(tr), w2 = (float)sin(1.57079632679489661923 * (double)sn2 * sn2);
      const float x1 = v[offset + 119u-i], x2 = v[offset + i];
      v[offset + i] = x2 * w2 - x1 * w1;
      v[offset + 119u-i] = x2 * w1 + x1 * w2;
    }
  }
  memcpy(working.overlap, v + ns, 60 * sizeof(float));
  memcpy(mem, working.history, sizeof(working.history));
  memcpy(mem + 2048, v, sizeof(v));
  /* Like libopus: the first short block is filtered with the two previous parameter sets, the rest of the
   * frame crossfades from the previous set to the one just decoded. */
  cats_native_opus_celt_mono_comb(mem, working.period_old, working.period,
                                  working.gain_old, working.gain, working.tapset_old, working.tapset, 120);
  if (ns > 120u)cats_native_opus_celt_mono_comb(mem + 120, working.period, pitch,
                                  working.gain, pitch_gain, working.tapset, tapset, ns - 120u);
  memcpy(working.history, mem + ns, 2048 * sizeof(float));
  working.period_old = working.period;
  working.gain_old = working.gain;
  working.tapset_old = working.tapset;
  working.period = pitch;
  working.gain = pitch_gain;
  working.tapset = tapset;
  /* libopus: with more than one short block the 'old' parameters are replaced by the new ones */
  working.period_old = pitch;
  working.gain_old = pitch_gain;
  working.tapset_old = tapset;
  for (i = 0; i < ns; i++) {
    float y = mem[2048 + i] + working.deemph + 1e-30f;
    working.deemph = 0.8500061f * y;
    out[i] = y / 32768.f;
    if (!isfinite(out[i]) || fabsf(out[i]) > 32.f)return -1;
  }
  memcpy(working.energy, probe.energy, sizeof(probe.energy));
  for (i = end; i < 21; i++)working.energy[i] = 0.f;
  for (i = 0; i < 21; i++)working.energy[i + 21] = working.energy[i];
  /* The anti-collapse histories persist across 5/10/20ms frames.
   * For transients, RFC 6716 keeps the smaller recent energy; for a
   * non-transient it advances both prior-frame histories. */
  if (!probe.transient) {
    memcpy(working.prev2_log_energy, working.prev_log_energy,
           sizeof(working.prev_log_energy));
    memcpy(working.prev_log_energy, working.energy,
           sizeof(working.prev_log_energy));
  } else for (i = 0; i < 42; i++)working.prev_log_energy[i] =
        fminf(working.prev_log_energy[i], working.energy[i]);
  working.seed = r.rng;
  memcpy(pcm, out, ns * sizeof(float));
  *state = working;
  return 0;
}

/* Experimental CELT-only mono 20 ms synthesis; not a production decoder. */
static inline int cats_native_opus_celt_mono_decode_20ms(cats_native_opus_celt_mono_state *state,
    const uint8_t *packet, size_t len, float pcm[960])
{
  return cats_native_opus_celt_mono_decode_lm123(state, packet, len, pcm, 3u);
}

static inline int cats_native_opus_celt_mono_decode_5ms(cats_native_opus_celt_mono_state *state,
    const uint8_t *packet, size_t len, float pcm[240])
{
  return cats_native_opus_celt_mono_decode_lm123(state, packet, len, pcm, 1u);
}

static inline int cats_native_opus_celt_mono_decode_10ms(cats_native_opus_celt_mono_state *state,
    const uint8_t *packet, size_t len, float pcm[480])
{
  return cats_native_opus_celt_mono_decode_lm123(state, packet, len, pcm, 2u);
}

/* v143: one full Opus packet containing 1..24 mono 5ms CELT frames.
 * All TOC frame-count modes (RFC 6716 3.2) are supported using the shared
 * framing parser. No heap allocation, no external decoder dependency.
 * A failing or unsupported subframe does not touch state, output, or count.
 * -1 corrupt, -2 unsupported, -3 insufficient output capacity. */
static inline int cats_native_opus_celt_mono_decode_packet_5ms(
  cats_native_opus_celt_mono_state *state, const uint8_t *packet, size_t len,
  float *pcm, size_t capacity, size_t *samples_written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_mono_state next;
  float staged[5760];
  uint8_t single[1276];
  unsigned i;
  size_t n;
  int rc;
  if (!state || !packet || !pcm || !samples_written || len < 2)return -1;
  if ((packet[0] & 4u) != 0 || (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u ||
      ((packet[0] >> 3) & 3u) != 1u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 1 || frames.samples_per_frame != 240u ||
      frames.count > 24u)return -2;
  n = 240u * (size_t)frames.count;
  if (capacity < n)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    size_t size = frames.frame[i].bytes;
    if (!size || size > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, size);
    rc = cats_native_opus_celt_mono_decode_5ms(&next, single, size + 1u,
         staged + 240u * i);
    if (rc)return rc;
  }
  memcpy(pcm, staged, n * sizeof(float));
  *state = next;
  *samples_written = n;
  return 0;
}

/* v149: RFC 6716 packed mono CELT 10ms packets, 1-12 frames. */
static inline int cats_native_opus_celt_mono_decode_packet_10ms(
  cats_native_opus_celt_mono_state *state, const uint8_t *packet, size_t len,
  float *pcm, size_t capacity, size_t *samples_written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_mono_state next;
  float staged[5760];
  uint8_t single[1276];
  unsigned i;
  size_t n;
  int rc;
  if (!state || !packet || !pcm || !samples_written || len < 2)return -1;
  if ((packet[0] & 4u) != 0 || (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u ||
      ((packet[0] >> 3) & 3u) != 2u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 1 || frames.samples_per_frame != 480u ||
      frames.count > 12u)return -2;
  n = 480u * (size_t)frames.count;
  if (capacity < n)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    size_t size = frames.frame[i].bytes;
    if (!size || size > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, size);
    rc = cats_native_opus_celt_mono_decode_10ms(&next, single, size + 1u,
         staged + 480u * i);
    if (rc)return rc;
  }
  memcpy(pcm, staged, n * sizeof(float));
  *state = next;
  *samples_written = n;
  return 0;
}

/* Complete Opus packet, 1..6 CELT-only mono 20ms frames. Transactional. */
static inline int cats_native_opus_celt_mono_decode_packet_20ms(
  cats_native_opus_celt_mono_state *state, const uint8_t *packet, size_t len,
  float *pcm, size_t capacity, size_t *samples_written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_mono_state next;
  float staged[5760];
  uint8_t single[1276];
  unsigned i;
  size_t count;
  int rc;
  if (!state || !packet || !pcm || !samples_written || len < 2)return -1;
  if ((packet[0] & 4u) != 0 || (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u ||
      ((packet[0] >> 3) & 3u) != 3u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 1 || frames.samples_per_frame != 960u || frames.count > 6u)return -2;
  count = 960u * (size_t)frames.count;
  if (capacity < count)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    const size_t bytes = frames.frame[i].bytes;
    if (!bytes || bytes > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, bytes);
    rc = cats_native_opus_celt_mono_decode_20ms(&next, single, bytes + 1u, staged + 960u * i);
    if (rc)return rc;
  }
  memcpy(pcm, staged, count * sizeof(float));
  *state = next;
  *samples_written = count;
  return 0;
}

/* v175-v178: opt-in CELT 2.5/5/10ms stereo experiments.
 * v177 supports CELT LM=1 TF/Haar time-frequency transitions for mono and
 * joint/dual stereo bands, including transient 2x120-block synthesis.
 * LM=1 remains LIMITED to <=35-byte CELT payload; accuracy is experimental.
 * Complex sound and high-rate stereo remain insufficiently accurate. */
typedef struct {
  cats_native_opus_celt_mono_state ch[2];
  float energy[42];
  unsigned frames_decoded;
  /* v194: previous 10ms interleaved 48kHz PCM for deterministic packet-loss
   * concealment; plc_valid is sample frames, capped at 480. */
  float plc_pcm[960];
  unsigned plc_valid, plc_losses;
} cats_native_opus_celt_stereo_state;

static inline void cats_native_opus_celt_stereo_init(cats_native_opus_celt_stereo_state *s)
{
  if (!s)return;
  memset(s, 0, sizeof(*s));
  cats_native_opus_celt_mono_init(&s->ch[0]);
  cats_native_opus_celt_mono_init(&s->ch[1]);
}

/* Stereo band angular symbol uses one range-code (one-stage CELT theta). */
static inline int cats_native_opus_celt_stereo_theta(cats_native_opus_range*r, unsigned band, unsigned n,
    int *bits, int *remaining, unsigned intensity, unsigned lm, int *theta, int *mid, int *side,
    int *delta, int *inverted)
{
  static const int exp2tab[8] = {16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048};
  int pulse_cap, offset, n2, qb, qn = 1, qalloc;
  unsigned tell;
  if (!r || band >= 21 || !bits || !remaining || !theta || !mid || !side || !delta || !inverted || n < 2)return -1;
  pulse_cap = cats_native_opus_celt_log2_frac((unsigned)(cats_native_opus_celt_ebands[band + 1] - cats_native_opus_celt_ebands[band]), 3) + (int)(8u * lm);
  offset = pulse_cap / 2 - (n == 2 ? 16 : 4);
  n2 = (int)(2u * n - 1u) - (n == 2 ? 1 : 0);
  qb = (*bits + n2 * offset) / n2;
  qb = cats_native_opus_celt_min_i(qb, *bits - pulse_cap - 32);
  qb = cats_native_opus_celt_min_i(qb, 64);
  if (qb >= 4) {
    int z = exp2tab[qb & 7] >> (14 - (qb >> 3));
    qn = ((z + 1) >> 1) << 1;
  }
  if (band >= intensity)qn = 1;
  tell = cats_native_opus_range_tell_frac(r);
  *theta = 0;
  *inverted = 0;
  if (qn != 1) {
    unsigned v;
    if (n > 2) {
      uint32_t h = (uint32_t)qn / 2u, ft = 3u * (h + 1u) + h, fs = cats_native_opus_range_decode(r, ft);
      uint32_t x = fs < (h + 1u) * 3u ? fs / 3u : h + 1u+(fs - (h + 1u) * 3u);
      if (x <= h)cats_native_opus_range_update(r, 3u * x, 3u * (x + 1u), ft);
      else cats_native_opus_range_update(r, (x - 1u-h) + (h + 1u) * 3u, (x - h) + (h + 1u) * 3u, ft);
      v = x;
    } else v = cats_native_opus_range_uint(r, (uint32_t)qn + 1u);
    *theta = (int)((v * 16384u) / (unsigned)qn);
  } else if (*bits > 16 && *remaining > 16) {
    *inverted = (int)cats_native_opus_range_bit_logp(r, 2);
  }
  qalloc = (int)cats_native_opus_range_tell_frac(r) - (int)tell;
  *bits -= qalloc;
  *remaining -= qalloc;
  if (*theta == 0) {
    *mid = 32767;
    *side = 0;
    *delta = -16384;
  } else if (*theta == 16384) {
    *mid = 0;
    *side = 32767;
    *delta = 16384;
  } else {
    *mid = cats_native_opus_celt_mono_bitcos(*theta);
    *side = cats_native_opus_celt_mono_bitcos(16384 - *theta);
    *delta = cats_native_opus_celt_mono_fracmul16(((int)n - 1) * 128,
             cats_native_opus_celt_mono_logtan(*side, *mid));
  }
  return cats_native_opus_range_ok(r) ? 0 : -1;
}

static inline void cats_native_opus_celt_stereo_merge(float*x, float*y, unsigned n, float mid)
{
  float xp = 0.f, side = 0.f, el, er, lg, rg;
  unsigned j;
  for (j = 0; j < n; j++) {
    xp += x[j] * y[j];
    side += y[j] * y[j];
  }
  xp *= mid;
  el = mid * mid + side - 2.f * xp;
  er = mid * mid + side + 2.f * xp;
  if (er < 6e-4f || el < 6e-4f) {
    memcpy(y, x, n * sizeof(float));
    return;
  }
  lg = 1.f / sqrtf(el);
  rg = 1.f / sqrtf(er);
  for (j = 0; j < n; j++) {
    float l = mid * x[j], v = y[j];
    x[j] = lg * (l - v);
    y[j] = rg * (l + v);
  }
}

/* Stereo CELT LM=0..3 uses 120/240/480/960-bin MDCT. */
static inline int cats_native_opus_celt_stereo_partition(cats_native_opus_range*r, float*x,
    const float*low, unsigned n, unsigned band, int bits, unsigned lm, float gain,
    unsigned fill, unsigned spread, int*remain, uint32_t*seed, unsigned*cm, unsigned*splits, unsigned blocks, int tf)
{
  float lowcopy[960];
  if (lm == 0u)return cats_native_opus_celt_mono_partition(r, x, low, n, band, bits, 0, gain,
                        fill, spread, remain, seed, cm, splits);
  if (tf != 0) {
    unsigned j;
    if (cats_native_opus_celt_mono_band_tf(r, x, low, n, band, bits, (int)lm, tf, blocks, fill, spread, remain, seed, cm, splits))return -1;
    if (gain != 1.f)for (j = 0; j < n; j++)x[j] *= gain;
    return 0;
  }
  if (blocks > 1u && low) {
    if (n > 960u)return -1;
    memcpy(lowcopy, low, n * sizeof(float));
    cats_native_opus_celt_deinterleave_shape(lowcopy, n, blocks, 0);
    low = lowcopy;
  }
  return cats_native_opus_celt_mono_lm_partition(r, x, low, n, band, bits, (int)lm, gain,
         fill, spread, blocks, remain, seed, cm, splits);
}

static inline int cats_native_opus_celt_stereo_band(cats_native_opus_range*r,
    float*x, float*y, const float*lowband, unsigned n, unsigned band,
    int b, int *remaining, unsigned intensity, unsigned dual, unsigned spread,
    unsigned fill, unsigned*cm, float*lowout, cats_native_opus_celt_stereo_state*s, unsigned lm, unsigned blocks, int tf)
{
  unsigned j, cmx = 0, cmy = 0;
  int mid, side, theta, delta, inv, mb, sb, rebalance;
  unsigned ofill = fill, bmask;
  if (n == 1) {
    x[0] = (*remaining >= 8 && cats_native_opus_range_bits(r, 1)) ? -1.f : 1.f;
    if (*remaining >= 8) * remaining -= 8;
    y[0] = (*remaining >= 8 && cats_native_opus_range_bits(r, 1)) ? -1.f : 1.f;
    if (*remaining >= 8) * remaining -= 8;
    if (lowout)lowout[0] = x[0];
    *cm = 1;
    return cats_native_opus_range_ok(r) ? 0 : -1;
  }
  if (dual) {
    if (cats_native_opus_celt_stereo_partition(r, x, lowband, n, band, b / 2, lm, 1.f, fill, spread,
        remaining, &s->ch[0].seed, &cmx, &s->ch[0].split_count, blocks, tf))return -1;
    if (cats_native_opus_celt_stereo_partition(r, y, NULL, n, band, b / 2, lm, 1.f, fill, spread,
        remaining, &s->ch[1].seed, &cmy, &s->ch[1].split_count, blocks, tf))return -1;
    *cm = cmx | cmy;
    return 0;
  }
  if (cats_native_opus_celt_stereo_theta(r, band, n, &b, remaining, intensity, lm, &theta, &mid, &side, &delta, &inv))return -1;
  bmask = (1u << blocks) - 1u;   /* compute_theta restricts the fill bits to the surviving channel */
  if (theta == 0)fill &= bmask;
  else if (theta == 16384)fill &= bmask << blocks;
  if (n == 2) {
    const int sidebits = (theta != 0 && theta != 16384) ? 8 : 0;
    const int first = theta > 8192;
    int sign = 0;
    b -= sidebits;
    *remaining -= sidebits;
    if (sidebits)sign = cats_native_opus_range_bits(r, 1) ? -1 : 1;
    if (first) {
      if (cats_native_opus_celt_stereo_partition(r, y, lowband, n, band, b, lm, 1.f, ofill, spread,
          remaining, &s->ch[0].seed, &cmx, &s->ch[0].split_count, blocks, tf))return -1;
      x[0] = -(float)sign * y[1];
      x[1] = (float)sign * y[0];
    } else {
      if (cats_native_opus_celt_stereo_partition(r, x, lowband, n, band, b, lm, 1.f, ofill, spread,
          remaining, &s->ch[0].seed, &cmx, &s->ch[0].split_count, blocks, tf))return -1;
      y[0] = -(float)sign * x[1];
      y[1] = (float)sign * x[0];
    }

    if (lowout)for (j = 0; j < 2; j++)lowout[j] = sqrtf(2.f) * (first ? y[j] : x[j]);
    for (j = 0; j < 2; j++) {
      float t = x[j] * (float)mid / 32768.f, v = y[j] * (float)side / 32768.f;
      x[j] = t - v;
      y[j] = t + v;
    }
  } else {
    mb = cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(b, (b - delta) / 2));
    sb = b - mb;
    rebalance = *remaining;
    if (mb >= sb) {
      if (cats_native_opus_celt_stereo_partition(r, x, lowband, n, band, mb, lm, 1.f, fill, spread,
          remaining, &s->ch[0].seed, &cmx, &s->ch[0].split_count, blocks, tf))return -1;
      rebalance = mb - (rebalance - *remaining);
      if (rebalance > 24 && theta != 0)sb += rebalance - 24;
      if (cats_native_opus_celt_stereo_partition(r, y, NULL, n, band, sb, lm, (float)side / 32768.f, fill >> blocks, spread,
          remaining, &s->ch[0].seed, &cmy, &s->ch[0].split_count, blocks, tf))return -1;
    } else {
      if (cats_native_opus_celt_stereo_partition(r, y, NULL, n, band, sb, lm, (float)side / 32768.f, fill >> blocks, spread,
          remaining, &s->ch[0].seed, &cmy, &s->ch[0].split_count, blocks, tf))return -1;
      rebalance = sb - (rebalance - *remaining);
      if (rebalance > 24 && theta != 16384)mb += rebalance - 24;
      if (cats_native_opus_celt_stereo_partition(r, x, lowband, n, band, mb, lm, 1.f, fill, spread,
          remaining, &s->ch[0].seed, &cmx, &s->ch[0].split_count, blocks, tf))return -1;
    }

  }
  if (blocks > 1u && tf == 0) {
    cats_native_opus_celt_interleave_shape(x, n, blocks, 0);
    cats_native_opus_celt_interleave_shape(y, n, blocks, 0);
  }
  /* CELT stores the pre-merge mid-band vector for spectral folding. */
  if (lowout && n > 2)for (j = 0; j < n; j++)lowout[j] = sqrtf((float)n) * x[j];
  if (n > 2)cats_native_opus_celt_stereo_merge(x, y, n, (float)mid / 32768.f);
  if (inv)for (j = 0; j < n; j++)y[j] = -y[j];
  *cm = cmx | cmy;
  return cats_native_opus_range_ok(r) ? 0 : -1;
}

/* Returns interleaved stereo output (120/240/480/960 samples); LM=3 is opt-in, low-rate only. Unsupported codes -2.
 * Neither the public state nor PCM buffer changes on error. */
static inline int cats_native_opus_celt_stereo_decode_lm(cats_native_opus_celt_stereo_state *state,
    const uint8_t *packet, size_t len, float *pcm, unsigned lm)
{
  cats_native_opus_celt_stereo_state next;
  cats_native_opus_celt_probe_result p;
  cats_native_opus_celt_allocation a;
  cats_native_opus_range r;
  float x[2][960] = {{0}}, norm[960] = {0}, norm2[960] = {0};
  float freq[960], mid[960], v[1020], mem[2048 + 1020], out[1920];
  const unsigned ns = 120u << lm;
  unsigned i, j, ch, lowband = 0, collapse[21] = {0}, end;
  int balance, update = 1, pitch = 0, tapset = 0;
  unsigned anti_collapse_on = 0;
  float pitchgain = 0.f;
  int total_bits;
  if (!state || !packet || !pcm || len < 3 || len > 1276)return -1;
  /* v178: only the 10ms low-rate path has passed real stereo audio tests. */
  if (lm > 3u)return -2;
  /* Experimental 20ms stereo: restrict to short payloads where native PVQ
   * allocation has sufficient fidelity. This is not full libopus parity. */
  /* High-rate stereo PVQ shape decoding is not bit-exact yet. Never emit plausible but wrong audio. */
  if ((packet[0] & 7u) != 4u || ((packet[0] >> 3) & 3u) != lm || (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u)return -2;
  end = cats_native_opus_celt_end_band(packet[0] >> 3);
  next = *state;
  cats_native_opus_celt_probe_init(&p);
  memcpy(p.energy, next.energy, sizeof(p.energy));
  if (cats_native_opus_celt_packet_allocation_state(packet, len, &p, &a, &r))return -1;
  if (p.channels != 2 || p.lm != lm)return -2;
  if (cats_native_opus_celt_mono_pitch(packet, len, &pitch, &pitchgain, &tapset))return -1;
  if (p.silence) {
    memset(out, 0, 2u * ns * sizeof(float));
    for (ch = 0; ch < 2; ch++) {
      memset(next.ch[ch].overlap, 0, sizeof(next.ch[ch].overlap));
      next.ch[ch].deemph = 0.f;
    }
    for (i = 0; i < 42; i++)next.energy[i] = -28.f;
    if (ns <= 480u) {
      memmove(next.plc_pcm, next.plc_pcm + 2u * ns, (960u-2u * ns)*sizeof(float));
      memset(next.plc_pcm + 960u-2u * ns, 0, 2u * ns * sizeof(float));
      next.plc_valid = next.plc_valid + ns > 480u ? 480u : next.plc_valid + ns;
      next.plc_losses = 0;
    }
    memcpy(pcm, out, 2u * ns * sizeof(float));
    *state = next;
    return 0;
  }
  /* TF-coded bands are reconstructed in the corresponding PVQ resolution
   * and transformed back to the frequency layout before synthesis. */
  if (cats_native_opus_celt_fine(&r, p.energy, a.fine, 0, end, 2))return -1;
  balance = a.balance;
  total_bits = (int)(len - 1) * 64;
  if (a.anti_collapse_reserved)total_bits -= 8;
  for (i = 0; i < end; i++) {
    unsigned lo = cats_native_opus_celt_ebands[i] << lm, hi = cats_native_opus_celt_ebands[i + 1] << lm, n = hi - lo;
    unsigned fill = (lm && p.transient) ? ((1u << (1u << lm)) - 1u) : 1u, eff = 0, cm = 0;
    int tell = (int)cats_native_opus_range_tell_frac(&r), remaining, b, use_lb;
    if (i > 0)balance -= tell;
    remaining = total_bits - tell - 1;
    b = i < a.coded_bands ? cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(16383,
        cats_native_opus_celt_min_i(remaining + 1, a.pulses[i] + balance /
                                    cats_native_opus_celt_min_i(3, (int)a.coded_bands - (int)i)))) : 0;
    if ((lo >= n || i == 1) && (update || !lowband))lowband = i;
    use_lb = lowband && (a.spread != 3 || (lm && p.transient) || a.tf[i] < 0);
    if (use_lb) {
      unsigned from, to, mask = 0, k;
      eff = ((unsigned)cats_native_opus_celt_ebands[lowband] << lm) > n ? ((unsigned)cats_native_opus_celt_ebands[lowband] << lm) - n : 0;
      from = lowband;
      while (from > 0 && ((unsigned)cats_native_opus_celt_ebands[from] << lm) > eff)--from;
      to = lowband;
      while (to < i && ((unsigned)cats_native_opus_celt_ebands[to] << lm) < eff + n)++to;
      for (k = from; k < to; k++) {
        mask |= collapse[k];
      }
      fill = mask;
    }
    if (a.dual_stereo && i < a.intensity) {
      unsigned cm0 = 0, cm1 = 0;
      if (cats_native_opus_celt_stereo_partition(&r, x[0] + lo, use_lb ? norm + eff : NULL, n, i, b / 2, lm, 1.f, fill,
          (unsigned)a.spread, &remaining, &next.ch[0].seed, &cm0, &next.ch[0].split_count, (lm && p.transient) ? (1u << lm) : 1u, a.tf[i]))return -1;
      if (cats_native_opus_celt_stereo_partition(&r, x[1] + lo, use_lb ? norm2 + eff : NULL, n, i, b / 2, lm, 1.f, fill,
          (unsigned)a.spread, &remaining, &next.ch[1].seed, &cm1, &next.ch[1].split_count, (lm && p.transient) ? (1u << lm) : 1u, a.tf[i]))return -1;
      cm = cm0 | cm1;
      if (lm && p.transient && a.tf[i] == 0) {
        cats_native_opus_celt_interleave_shape(x[0] + lo, n, 1u << lm, 0);
        cats_native_opus_celt_interleave_shape(x[1] + lo, n, 1u << lm, 0);
      }
    } else {
      if (a.dual_stereo && i == a.intensity) {
        for (j = 0; j < lo; j++)norm[j] = 0.5f * (norm[j] + norm2[j]);
      }
      if (cats_native_opus_celt_stereo_band(&r, x[0] + lo, x[1] + lo, use_lb ? norm + eff : NULL,
                                            n, i, b, &remaining, a.intensity, 0u, (unsigned)a.spread, fill, &cm, i < 20 ? norm + lo : NULL, &next, lm, (lm && p.transient) ? (1u << lm) : 1u, a.tf[i]))return -1;
    }
    collapse[i] = cm;
    if (i < 20 && a.dual_stereo && i < a.intensity)for (j = 0; j < n; j++) {
        norm[lo + j] = sqrtf((float)n) * x[0][lo + j];
        norm2[lo + j] = sqrtf((float)n) * x[1][lo + j];
      }
    balance += a.pulses[i] + tell;
    update = b > ((int)n << 3);
  }
  if (a.anti_collapse_reserved) {
    anti_collapse_on = cats_native_opus_range_bits(&r, 1u);
    if (!cats_native_opus_range_ok(&r))return -1;
  }
  if (cats_native_opus_celt_fine_final(&r, p.energy, a.fine, a.priority, 0, end, 2,
                                       (int)(len - 1) * 8 - (int)cats_native_opus_range_tell(&r)))return -1;
  if (!cats_native_opus_range_ok(&r))return -1;
  if (anti_collapse_on) {
    float *xc[2];
    xc[0] = x[0];
    xc[1] = x[1];
    if (cats_native_opus_celt_anti_collapse_n(xc, 2, collapse, lm, end, p.energy,
        next.ch[0].prev_log_energy, next.ch[0].prev2_log_energy, a.pulses, next.ch[0].seed))return -1;
  }
  for (ch = 0; ch < 2; ch++) {
    for (i = 0; i < ns; i++)freq[i] = 0.f;
    for (i = 0; i < end; i++) {
      float gain = exp2f(fminf(32.f, p.energy[ch * 21 + i] + cats_native_opus_celt_e_means[i]));
      for (j = cats_native_opus_celt_ebands[i] << lm; j < ((unsigned)cats_native_opus_celt_ebands[i + 1] << lm); j++)freq[j] = x[ch][j] * gain;
    }
    memcpy(v, next.ch[ch].overlap, 60 * sizeof(float));
    if (lm && p.transient) {
      unsigned blk, k;
      for (blk = 0; blk < (1u << lm); blk++) {
        float shortfreq[120];
        for (k = 0; k < 120u; k++)shortfreq[k] = freq[(1u << lm) * k + blk];
        if (cats_native_opus_celt_imdct(shortfreq, 120u, mid))return -1;
        memcpy(v + 60u+blk * 120u, mid, 120u * sizeof(float));
      }
    } else {
      if (cats_native_opus_celt_imdct(freq, ns, mid))return -1;
      memcpy(v + 60, mid, ns * sizeof(float));
    }
    for (unsigned blk = 0; blk < (lm && p.transient ? (1u << lm) : 1u); blk++)for (i = 0; i < 60; i++) {
        unsigned off = blk * 120u;
        double t = 1.57079632679489661923 * ((double)i + 0.5) / 120.0;
        double tr = 1.57079632679489661923 * ((double)(119 - i) +0.5) / 120.0;
        float sn = (float)sin(t), sn2 = (float)sin(tr);
        float w1 = (float)sin(1.57079632679489661923 * (double)sn * sn);
        float w2 = (float)sin(1.57079632679489661923 * (double)sn2 * sn2);
        float v1 = v[off + 119 - i], v2 = v[off + i];
        v[off + i] = v2 * w2 - v1 * w1;
        v[off + 119 - i] = v2 * w1 + v1 * w2;
      }
    memcpy(next.ch[ch].overlap, v + ns, 60 * sizeof(float));
    memcpy(mem, next.ch[ch].history, sizeof(next.ch[ch].history));
    memcpy(mem + 2048, v, sizeof(v));
    cats_native_opus_celt_mono_comb(mem, next.ch[ch].period_old, next.ch[ch].period,
                                    next.ch[ch].gain_old, next.ch[ch].gain, next.ch[ch].tapset_old, next.ch[ch].tapset, ns < 120u ? ns : 120u);
    if (ns > 120u)cats_native_opus_celt_mono_comb(mem + 120, next.ch[ch].period, pitch,
                                    next.ch[ch].gain, pitchgain, next.ch[ch].tapset, tapset, ns - 120u);
    memcpy(next.ch[ch].history, mem + ns, 2048 * sizeof(float));
    next.ch[ch].period_old = next.ch[ch].period;
    next.ch[ch].gain_old = next.ch[ch].gain;
    next.ch[ch].tapset_old = next.ch[ch].tapset;
    next.ch[ch].period = pitch;
    next.ch[ch].gain = pitchgain;
    next.ch[ch].tapset = tapset;
    if (lm) {
      next.ch[ch].period_old = pitch;
      next.ch[ch].gain_old = pitchgain;
      next.ch[ch].tapset_old = tapset;
    }
    for (i = 0; i < ns; i++) {
      float y = mem[2048 + i] + next.ch[ch].deemph + 1e-30f;
      next.ch[ch].deemph = 0.8500061f * y;
      out[2 * i + ch] = y / 32768.f;
      if (!isfinite(out[2 * i + ch]) || fabsf(out[2 * i + ch]) > 32.f)return -1;
    }
  }
  memcpy(next.energy, p.energy, sizeof(next.energy));
  for (ch = 0; ch < 2; ch++)for (i = end; i < 21; i++)next.energy[ch * 21 + i] = 0.f;
  if (!p.transient) {
    memcpy(next.ch[0].prev2_log_energy, next.ch[0].prev_log_energy, sizeof(next.ch[0].prev_log_energy));
    memcpy(next.ch[0].prev_log_energy, next.energy, sizeof(next.energy));
  } else for (i = 0; i < 42; i++)next.ch[0].prev_log_energy[i] = fminf(next.ch[0].prev_log_energy[i], next.energy[i]);
  next.ch[0].seed = next.ch[1].seed = r.rng;
  next.frames_decoded++;
  /* Maintain the rolling decoded PCM window, regardless of frame duration. */
  if (ns <= 480u) {
    memmove(next.plc_pcm, next.plc_pcm + 2u * ns, (960u-2u * ns)*sizeof(float));
    memcpy(next.plc_pcm + 960u-2u * ns, out, 2u * ns * sizeof(float));
    next.plc_valid = next.plc_valid + ns > 480u ? 480u : next.plc_valid + ns;
    next.plc_losses = 0;
  }
  memcpy(pcm, out, 2u * ns * sizeof(float));
  *state = next;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_PCM_H_P4 */

#ifndef CATS_NATIVE_OPUS_CELT_PCM_H_P5
#define CATS_NATIVE_OPUS_CELT_PCM_H_P5


#endif /* CATS_NATIVE_OPUS_CELT_PCM_H_P5 */

#ifndef CATS_NATIVE_OPUS_CELT_PCM_H_P6
#define CATS_NATIVE_OPUS_CELT_PCM_H_P6

/* Opt-in experimental 2.5/5ms CELT stereo, 48kHz interleaved float PCM. */
static inline int cats_native_opus_celt_stereo_decode(cats_native_opus_celt_stereo_state*s,
    const uint8_t*p, size_t bytes, float pcm[240])
{
  return cats_native_opus_celt_stereo_decode_lm(s, p, bytes, pcm, 0u);
}

static inline int cats_native_opus_celt_stereo_decode_5ms(cats_native_opus_celt_stereo_state*s,
    const uint8_t*p, size_t bytes, float pcm[480])
{
  return cats_native_opus_celt_stereo_decode_lm(s, p, bytes, pcm, 1u);
}

static inline int cats_native_opus_celt_stereo_decode_10ms(cats_native_opus_celt_stereo_state*s,
    const uint8_t*p, size_t bytes, float pcm[960])
{
  return cats_native_opus_celt_stereo_decode_lm(s, p, bytes, pcm, 2u);
}

/* RFC 6716 codes 0/1/2/3, all CELT 2.5 ms stereo; output is
 * interleaved samples. A malformed subframe never commits earlier frames. */
static inline int cats_native_opus_celt_stereo_decode_packet(cats_native_opus_celt_stereo_state *state,
    const uint8_t *packet, size_t len, float *pcm, size_t capacity, size_t *written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_stereo_state next;
  float stage[11520];
  uint8_t single[1276];
  unsigned i;
  size_t count;
  int rc;
  if (!state || !packet || !pcm || !written || len < 2)return -1;
  if ((packet[0] & 4u) == 0u || ((packet[0] >> 3) & 3u) != 0u ||
      (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 2u || frames.samples_per_frame != 120u || frames.count > 48u)return -2;
  count = (size_t)frames.count * 240u;
  if (capacity < count)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    size_t bytes = frames.frame[i].bytes;
    if (!bytes || bytes > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, bytes);
    rc = cats_native_opus_celt_stereo_decode(&next, single, bytes + 1u, stage + i * 240u);
    if (rc)return rc;
  }
  memcpy(pcm, stage, count * sizeof(float));
  *state = next;
  *written = count / 2u;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_PCM_H_P6 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_OPUS_CELT_PCM_H_P7
#define CATS_NATIVE_OPUS_CELT_PCM_H_P7
/* v176: transactional RFC 6716 5ms CELT stereo multi-frame packet.
 * Only non-transient TF=0 frames are decoded; other modes return -2.
 * 'written' is per-channel sample frames, not interleaved float count. */
static inline int cats_native_opus_celt_stereo_decode_packet_5ms(cats_native_opus_celt_stereo_state*state,
    const uint8_t*packet, size_t len, float*pcm, size_t capacity, size_t*written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_stereo_state next;
  float stage[11520];
  uint8_t single[1276];
  unsigned i;
  size_t count;
  int rc;
  if (!state || !packet || !pcm || !written || len < 2)return -1;
  if ((packet[0] & 4u) == 0u || ((packet[0] >> 3) & 3u) != 1u ||
      (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 2u || frames.samples_per_frame != 240u || frames.count > 24u)return -2;
  count = (size_t)frames.count * 480u;
  if (capacity < count)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    size_t bytes = frames.frame[i].bytes;
    if (!bytes || bytes > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, bytes);
    rc = cats_native_opus_celt_stereo_decode_5ms(&next, single, bytes + 1u, stage + i * 480u);
    if (rc)return rc;
  }
  memcpy(pcm, stage, count * sizeof(float));
  *state = next;
  *written = count / 2u;
  return 0;
}

/* v178: transactional experimental 10ms CELT-only stereo Opus packets.
 * Sample capacity counts interleaved floats; written counts per-channel samples. */
static inline int cats_native_opus_celt_stereo_decode_packet_10ms(cats_native_opus_celt_stereo_state*state,
    const uint8_t*packet, size_t len, float*pcm, size_t capacity, size_t*written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_stereo_state next;
  float stage[11520];
  uint8_t single[1276];
  unsigned i;
  size_t count;
  int rc;
  if (!state || !packet || !pcm || !written || len < 2)return -1;
  if ((packet[0] & 4u) == 0u || ((packet[0] >> 3) & 3u) != 2u ||
      (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 2u || frames.samples_per_frame != 480u || frames.count > 12u)return -2;
  count = (size_t)frames.count * 960u;
  if (capacity < count)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    size_t bytes = frames.frame[i].bytes;
    if (!bytes || bytes > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, bytes);
    rc = cats_native_opus_celt_stereo_decode_10ms(&next, single, bytes + 1u, stage + i * 960u);
    if (rc)return rc;
  }
  memcpy(pcm, stage, count * sizeof(float));
  *state = next;
  *written = count / 2u;
  return 0;
}

/* Experimental 20ms CELT-only stereo. As with 10ms this decodes the
 * compressed PVQ coefficients, energies and MDCT to actual PCM. It is NOT
 * a general CELT decoder: complex/high-rate layouts return unsupported.
 * Transactional on malformed packet and insufficient capacity. */
static inline int cats_native_opus_celt_stereo_decode_20ms(cats_native_opus_celt_stereo_state*s,
    const uint8_t*p, size_t bytes, float pcm[1920])
{
  return cats_native_opus_celt_stereo_decode_lm(s, p, bytes, pcm, 3u);
}

static inline int cats_native_opus_celt_stereo_decode_packet_20ms(cats_native_opus_celt_stereo_state*state,
    const uint8_t*packet, size_t len, float*pcm, size_t capacity, size_t*written)
{
  cats_native_opus_frame_views frames;
  cats_native_opus_celt_stereo_state next;
  float stage[11520];
  uint8_t single[1276];
  unsigned i;
  size_t count;
  int rc;
  if (!state || !packet || !pcm || !written || len < 2)return -1;
  if ((packet[0] & 4u) == 0u || ((packet[0] >> 3) & 3u) != 3u ||
      (packet[0] >> 3) < 16u || (packet[0] >> 3) > 31u)return -2;
  if (cats_native_opus_split_packet(packet, len, &frames))return -1;
  if (frames.channels != 2u || frames.samples_per_frame != 960u || frames.count > 6u)return -2;
  count = (size_t)frames.count * 1920u;
  if (capacity < count)return -3;
  next = *state;
  single[0] = packet[0] & 0xfcu;
  for (i = 0; i < frames.count; i++) {
    size_t bytes = frames.frame[i].bytes;
    if (!bytes || bytes > 1275u)return -1;
    memcpy(single + 1, frames.frame[i].data, bytes);
    rc = cats_native_opus_celt_stereo_decode_20ms(&next, single, bytes + 1u, stage + i * 1920u);
    if (rc)return rc;
  }
  memcpy(pcm, stage, count * sizeof(float));
  *state = next;
  *written = count / 2u;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_CELT_PCM_H_P7 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_SILK_CORE_H_P1
#define CATS_NATIVE_OPUS_SILK_CORE_H_P1
#define CATS_NATIVE_OPUS_SILK_MAX_FRAME 320u
#define CATS_NATIVE_OPUS_SILK_MAX_SUBFRAME 80u
#endif /* CATS_NATIVE_OPUS_SILK_CORE_H_P1 */

#ifndef CATS_NATIVE_OPUS_SILK_CORE_H_P2
#define CATS_NATIVE_OPUS_SILK_CORE_H_P2
#define CATS_NATIVE_OPUS_SILK_MAX_ORDER 16u
#define CATS_NATIVE_OPUS_SILK_MAX_HISTORY 640u
#endif /* CATS_NATIVE_OPUS_SILK_CORE_H_P2 */

#ifndef CATS_NATIVE_OPUS_SILK_CORE_H_P3
#define CATS_NATIVE_OPUS_SILK_CORE_H_P3
/* Explicit floor division for negative fixed-point products; C division by
 * powers of two otherwise rounds toward zero, not the SILK arithmetic shift. */
static inline int32_t cats_native_opus_silk_qmul(int32_t a, int32_t b, unsigned shift)
{
  int64_t v = (int64_t)a * (int64_t)b;
  int64_t q;
  if (shift > 32u)return 0;
  if (v >= 0)q = v >> shift;
  else q = -(((-v) + ((INT64_C(1) << shift)-1))>>shift);
  if (q > INT32_MAX)return INT32_MAX;
  if (q < INT32_MIN)return INT32_MIN;
  return (int32_t)q;
}

static inline int32_t cats_native_opus_silk_saturate32(int64_t v)
{
  return v > INT32_MAX ? INT32_MAX : v < INT32_MIN ? INT32_MIN : (int32_t)v;
}

static inline int16_t cats_native_opus_silk_sat16(int32_t v)
{
  return v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v;
}

static inline int32_t cats_native_opus_silk_rshift_round(int32_t a, unsigned shift)
{
  int64_t v;
  if (!shift)return a;
  if (shift >= 32)return a >= 0 ? 0 : -1;
  v = (int64_t)a + (INT64_C(1) << (shift - 1));
  return (int32_t)(v >= 0 ? v >> shift : -(((-v) + ((INT64_C(1) << shift)-1))>>shift));
}

/* Convert signed SILK excitation pulses to Q14 with the RFC quantizer offset.
 * signal_type 0..3, quant_offset 0/1. Seed is decoder's entropy-coded seed. */
static inline int cats_native_opus_silk_excitation(const int16_t *pulses, size_t n,
    unsigned signal_type, unsigned quant_offset, uint32_t seed, int32_t *q14)
{
  static const int32_t offsets[2][2] = {{100, 240}, {32, 100}};
  size_t i;
  if (!pulses || !q14 || n > CATS_NATIVE_OPUS_SILK_MAX_FRAME || signal_type > 3 || quant_offset > 1)return -1;
  for (i = 0; i < n; i++) {
    int64_t e = (int64_t)pulses[i] * 16384;
    seed = seed * UINT32_C(196314165) + UINT32_C(907633515);
    if (e > 0)e -= 1280;
    else if (e < 0)e += 1280;
    e += (int64_t)offsets[signal_type >> 1][quant_offset] * 16;
    if ((seed & UINT32_C(0x80000000)) != 0)e = -e;
    if (e < INT32_MIN || e > INT32_MAX)return -1;
    q14[i] = (int32_t)e;
    seed += (uint32_t)(int32_t)pulses[i];
  }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_SILK_CORE_H_P3 */

#ifndef CATS_NATIVE_OPUS_SILK_CORE_H_P4
#define CATS_NATIVE_OPUS_SILK_CORE_H_P4


#endif /* CATS_NATIVE_OPUS_SILK_CORE_H_P4 */

#ifndef CATS_NATIVE_OPUS_SILK_CORE_H_P5
#define CATS_NATIVE_OPUS_SILK_CORE_H_P5

/* Short-term LPC: 10- or 16-tap signed Q12 coefficients, excitation Q14,
 * state Q14. Q16 gain is the SILK transmitted gain; output PCM16.
 * In-place state and output are transactional (unchanged on invalid input). */
static inline int cats_native_opus_silk_lpc_synthesize(int32_t state_q14[16],
    const int16_t *coef_q12, unsigned order, uint32_t gain_q16,
    const int32_t *res_q14, size_t n, int16_t *pcm)
{
  int32_t buf[CATS_NATIVE_OPUS_SILK_MAX_SUBFRAME + 16];
  int16_t out[CATS_NATIVE_OPUS_SILK_MAX_SUBFRAME];
  size_t i, j;
  int32_t gain_q10;
  if (!state_q14 || !coef_q12 || !res_q14 || !pcm ||
      (order != 10 && order != 16) || n > CATS_NATIVE_OPUS_SILK_MAX_SUBFRAME || !n ||
      gain_q16 == 0 || gain_q16 > INT32_MAX)return -1;
  gain_q10 = (int32_t)(gain_q16 >> 6);
  memcpy(buf, state_q14, 16 * sizeof(int32_t));
  for (i = 0; i < n; i++) {
    int64_t pred = (int64_t)order / 2;
    int64_t v;
    for (j = 0; j < order; j++)pred += cats_native_opus_silk_qmul(buf[16 + i - 1 - j], coef_q12[j], 16);
    v = (int64_t)res_q14[i] + pred * 16;
    if (v > INT32_MAX || v < INT32_MIN)return -1;
    buf[16 + i] = (int32_t)v;
    out[i] = cats_native_opus_silk_sat16(cats_native_opus_silk_rshift_round(
                                           cats_native_opus_silk_qmul((int32_t)v, gain_q10, 16), 8));
  }
  memcpy(state_q14, buf + n, 16 * sizeof(int32_t));
  memcpy(pcm, out, n * sizeof(int16_t));
  return 0;
}

/* Stable, valid SILK NLSF Q15 spacing primitive. dmin has order+1 entries.
 * This function is needed before converting decoded spectral frequencies to
 * LPC coefficients. It is NOT a full NLSF entropy decoder. */
static inline int cats_native_opus_silk_nlsf_stabilize(int32_t *nlsf,
    const int16_t *dmin, unsigned order)
{
  unsigned i, iter;
  int32_t local[16];
  if (!nlsf || !dmin || (order != 10 && order != 16))return -1;
  {
    int32_t sum = 0;
    for (i = 0; i <= order; i++) {
      if (dmin[i] < 0)return -1;
      sum += dmin[i];
    }
    if (sum > 32768)return -1;
  }
  for (i = 0; i < order; i++)if (nlsf[i] < -32768 || nlsf[i] > 65536)return -1;
  memcpy(local, nlsf, order * sizeof(int32_t));
  for (iter = 0; iter < 20; iter++) {
    int32_t min_diff = local[0] - dmin[0], v;
    unsigned idx = 0;
    for (i = 1; i < order; i++) {
      v = local[i] - local[i - 1] - dmin[i];
      if (v < min_diff) {
        min_diff = v;
        idx = i;
      }
    }
    v = 32768 - local[order - 1] - dmin[order];
    if (v < min_diff) {
      min_diff = v;
      idx = order;
    }
    if (min_diff >= 0)break;
    if (idx == 0)local[0] = dmin[0];
    else if (idx == order)local[order - 1] = 32768 - dmin[order];
    else {
      int32_t minc = 0, maxc = 32768, center;
      for (i = 0; i < idx; i++)minc += dmin[i];
      minc += dmin[idx] / 2;
      for (i = idx + 1; i <= order; i++)maxc -= dmin[i];
      maxc -= dmin[idx] / 2;
      center = cats_native_opus_silk_rshift_round(local[idx - 1] + local[idx], 1);
      if (center < minc)center = minc;
      if (center > maxc)center = maxc;
      local[idx - 1] = center - dmin[idx] / 2;
      local[idx] = local[idx - 1] + dmin[idx];
    }
  }
  /* Stable monotonic projection if iterations were insufficient. */
  if (iter == 20) {
    for (i = 1; i < order; i++) {
      int32_t v = local[i];
      unsigned j = i;
      while (j > 0 && local[j - 1] > v) {
        local[j] = local[j - 1];
        --j;
      }
      local[j] = v;
    }
    if (local[0] < dmin[0])local[0] = dmin[0];
    for (i = 1; i < order; i++)if (local[i] < local[i - 1] + dmin[i])
        local[i] = local[i - 1] + dmin[i];
    if (local[order - 1] > 32768 - dmin[order])local[order - 1] = 32768 - dmin[order];
    for (i = order - 1; i > 0; i--)if (local[i - 1] > local[i] - dmin[i])
        local[i - 1] = local[i] - dmin[i];
  }
  memcpy(nlsf, local, order * sizeof(int32_t));
  return 0;
}
#endif /* CATS_NATIVE_OPUS_SILK_CORE_H_P5 */

#ifdef __cplusplus
}
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
/* The range decoder is already included above. */
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_SILK_ENTROPY_H_P1
#define CATS_NATIVE_OPUS_SILK_ENTROPY_H_P1
#define CATS_NATIVE_OPUS_SILK_ENTROPY_MAX_SAMPLES 320u
#define CATS_NATIVE_OPUS_SILK_ENTROPY_MAX_SHELLS 20u
/* Inverse-CDF source tables stored as PDFs: each row sums to 256.
 * Convert to the RFC 6716 inverse CDF before passing to range decoder. */
static const uint8_t cats_native_silk_rate_pdf[2][9] = {
  {15, 51, 12, 46, 45, 13, 33, 27, 14},
  {33, 30, 36, 17, 34, 49, 18, 21, 18}
};

static const uint8_t cats_native_silk_count_pdf[11][18] = {
  {131, 74, 25, 8, 3, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
  {58, 93, 60, 23, 7, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
  {43, 51, 46, 33, 24, 16, 11, 8, 6, 3, 3, 3, 2, 1, 1, 2, 1, 2},
  {17, 52, 71, 57, 31, 12, 5, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
  {6, 21, 41, 53, 49, 35, 21, 11, 6, 3, 2, 2, 1, 1, 1, 1, 1, 1},
  {7, 14, 22, 28, 29, 28, 25, 20, 17, 13, 11, 9, 7, 5, 4, 4, 3, 10},
  {2, 5, 14, 29, 42, 46, 41, 31, 19, 11, 6, 3, 2, 1, 1, 1, 1, 1},
  {1, 2, 4, 10, 19, 29, 35, 37, 34, 28, 20, 14, 8, 5, 4, 2, 2, 2},
  {1, 2, 2, 5, 9, 14, 20, 24, 27, 28, 26, 23, 20, 15, 11, 8, 6, 15},
  {1, 1, 1, 6, 27, 58, 56, 39, 25, 14, 10, 6, 3, 3, 2, 1, 1, 2},
  {2, 1, 6, 27, 58, 56, 39, 25, 14, 10, 6, 3, 3, 2, 1, 1, 2, 0}
};

/* Four shell-tree probability models, indexed by tree depth and total-1.
 * Models: 16, 8, 4, 2 dimensional split, 1<=total<=16. */
static const uint8_t cats_native_silk_shell_pdf[4][16][17] = {
  {
    {126, 130},
    {56, 142, 58},
    {25, 101, 104, 26},
    {12, 60, 108, 64, 12},
    {7, 35, 84, 87, 37, 6},
    {4, 20, 59, 86, 63, 21, 3},
    {3, 12, 38, 72, 75, 42, 12, 2},
    {2, 8, 25, 54, 73, 59, 27, 7, 1},
    {2, 5, 17, 39, 63, 65, 42, 18, 4, 1},
    {1, 4, 12, 28, 49, 63, 54, 30, 11, 3, 1},
    {1, 4, 8, 20, 37, 55, 57, 41, 22, 8, 2, 1},
    {1, 3, 7, 15, 28, 44, 53, 48, 33, 16, 6, 1, 1},
    {1, 2, 6, 12, 21, 35, 47, 48, 40, 25, 12, 5, 1, 1},
    {1, 1, 4, 10, 17, 27, 37, 47, 43, 33, 21, 9, 4, 1, 1},
    {1, 1, 1, 8, 14, 22, 33, 40, 43, 38, 28, 16, 8, 1, 1, 1},
    {1, 1, 1, 1, 13, 18, 27, 36, 41, 41, 34, 24, 14, 1, 1, 1, 1}
  }, {
    {127, 129},
    {53, 149, 54},
    {22, 105, 106, 23},
    {11, 61, 111, 63, 10},
    {6, 35, 86, 88, 36, 5},
    {4, 20, 59, 87, 62, 21, 3},
    {3, 13, 40, 71, 73, 41, 13, 2},
    {3, 9, 27, 53, 70, 56, 28, 9, 1},
    {3, 8, 19, 37, 57, 61, 44, 20, 6, 1},
    {3, 7, 15, 28, 44, 54, 49, 33, 17, 5, 1},
    {1, 7, 13, 22, 34, 46, 48, 38, 28, 14, 4, 1},
    {1, 1, 11, 22, 27, 35, 42, 47, 33, 25, 10, 1, 1},
    {1, 1, 6, 14, 26, 37, 43, 43, 37, 26, 14, 6, 1, 1},
    {1, 1, 4, 10, 20, 31, 40, 42, 40, 31, 20, 10, 4, 1, 1},
    {1, 1, 3, 8, 16, 26, 35, 38, 38, 35, 26, 16, 8, 3, 1, 1},
    {1, 1, 2, 6, 12, 21, 30, 36, 38, 36, 30, 21, 12, 6, 2, 1, 1}
  }, {
    {127, 129},
    {49, 157, 50},
    {20, 107, 109, 20},
    {11, 60, 113, 62, 10},
    {7, 36, 84, 87, 36, 6},
    {6, 24, 57, 82, 60, 23, 4},
    {5, 18, 39, 64, 68, 42, 16, 4},
    {6, 14, 29, 47, 61, 52, 30, 14, 3},
    {1, 15, 23, 35, 51, 50, 40, 30, 10, 1},
    {1, 1, 21, 32, 42, 52, 46, 41, 18, 1, 1},
    {1, 6, 16, 27, 36, 42, 42, 36, 27, 16, 6, 1},
    {1, 5, 12, 21, 31, 38, 40, 38, 31, 21, 12, 5, 1},
    {1, 3, 9, 17, 26, 34, 38, 38, 34, 26, 17, 9, 3, 1},
    {1, 3, 7, 14, 22, 29, 34, 36, 34, 29, 22, 14, 7, 3, 1},
    {1, 2, 5, 11, 18, 25, 31, 35, 35, 31, 25, 18, 11, 5, 2, 1},
    {1, 1, 4, 9, 15, 21, 28, 32, 34, 32, 28, 21, 15, 9, 4, 1, 1}
  }, {
    {128, 128},
    {42, 172, 42},
    {21, 107, 107, 21},
    {12, 60, 112, 61, 11},
    {8, 34, 86, 86, 35, 7},
    {8, 23, 55, 90, 55, 20, 5},
    {5, 15, 38, 72, 72, 36, 15, 3},
    {6, 12, 27, 52, 77, 47, 20, 10, 5},
    {6, 19, 28, 35, 40, 40, 35, 28, 19, 6},
    {4, 14, 22, 31, 37, 40, 37, 31, 22, 14, 4},
    {3, 10, 18, 26, 33, 38, 38, 33, 26, 18, 10, 3},
    {2, 8, 13, 21, 29, 36, 38, 36, 29, 21, 13, 8, 2},
    {1, 5, 10, 17, 25, 32, 38, 38, 32, 25, 17, 10, 5, 1},
    {1, 4, 7, 13, 21, 29, 35, 36, 35, 29, 21, 13, 7, 4, 1},
    {1, 2, 5, 10, 17, 25, 32, 36, 36, 32, 25, 17, 10, 5, 2, 1},
    {1, 2, 4, 7, 13, 21, 28, 34, 36, 34, 28, 21, 13, 7, 4, 2, 1}
  }
};

static const uint8_t cats_native_silk_sign_pdf0[42] = {
  2, 207, 189, 179, 174, 163, 157,
  58, 245, 238, 232, 225, 220, 211,
  1, 210, 190, 178, 169, 162, 152,
  48, 242, 235, 224, 214, 205, 190,
  1, 162, 152, 147, 144, 141, 138,
  8, 203, 187, 176, 168, 161, 154
};

/* Convert a PDF row summing to 256 to the inverse CDF consumed by Opus. */
static inline unsigned cats_native_opus_silk_pdf_symbol(cats_native_opus_range *d,
    const uint8_t *pdf, size_t n)
{
  uint8_t icdf[18];
  unsigned sum = 0;
  size_t i;
  if (!d || !pdf || n < 2 || n > 18) {
    if (d)d->error = 1;
    return 0;
  }
  for (i = 0; i < n; i++) {
    sum += pdf[i];
    if (sum > 256) {
      d->error = 1;
      return 0;
    }
    icdf[i] = (uint8_t)(256u-sum);
  }
  if (sum != 256) {
    d->error = 1;
    return 0;
  }
  return cats_native_opus_range_icdf(d, icdf, n, 8);
}

/* SHELL decoder consumes only the bits of one 16-sample pulse block.
 * Output has 16 nonnegative signed integers; total <=16. */
static inline int cats_native_opus_silk_shell_tree(cats_native_opus_range *d, int32_t *out,
    unsigned n, unsigned count)
{
  unsigned layer, sym;
  if (!d || !out || n == 0 || n > 16 || count > 16)return -1;
  if (!count) {
    memset(out, 0, n * sizeof(*out));
    return 0;
  }
  if (n == 1) {
    out[0] = (int32_t)count;
    return 0;
  }
  layer = n == 16 ? 0u : n == 8 ? 1u : n == 4 ? 2u : 3u;
  sym = cats_native_opus_silk_pdf_symbol(d, cats_native_silk_shell_pdf[layer][count - 1], count + 1);
  if (d->error || sym > count)return -1;
  if (cats_native_opus_silk_shell_tree(d, out, n / 2, sym))return -1;
  return cats_native_opus_silk_shell_tree(d, out + n / 2, n / 2, count - sym);
}

/* Decode fully signed SILK excitation pulses from the already-positioned
 * arithmetic range decoder. `pulse_capacity` MUST hold round_up(frame,16).
 * SILK signals: 0 inactive, 1 unvoiced, 2 voiced (3 is invalid).
 * On failure output buffer is not modified (range decoder may advance).
 * Returns 0 on success; -1 on malformed/unsupported input.
 */
static inline int cats_native_opus_silk_decode_pulses(cats_native_opus_range *d,
    unsigned signal_type, unsigned quant_offset, unsigned frame_length,
    int16_t *pulse_out, size_t pulse_capacity)
{
  int32_t pulses[CATS_NATIVE_OPUS_SILK_ENTROPY_MAX_SAMPLES];
  unsigned totals[CATS_NATIVE_OPUS_SILK_ENTROPY_MAX_SHELLS];
  unsigned lshifts[CATS_NATIVE_OPUS_SILK_ENTROPY_MAX_SHELLS];
  unsigned frames, rate, blocks, i, j, base;
  if (!d || !pulse_out || signal_type > 2 || quant_offset > 1 ||
      (frame_length != 80 && frame_length != 120 && frame_length != 160 &&
       frame_length != 240 && frame_length != 320))return -1;
  frames = (frame_length + 15u) / 16u;
  blocks = (frame_length + 8u) / 16u;
  if (frames != blocks || pulse_capacity < (size_t)frames * 16u || d->error)return -1;
  memset(pulses, 0, sizeof(pulses));
  rate = cats_native_opus_silk_pdf_symbol(d, cats_native_silk_rate_pdf[signal_type >> 1], 9);
  if (d->error || rate > 8)return -1;
  for (i = 0; i < frames; i++) {
    unsigned cnt = cats_native_opus_silk_pdf_symbol(d, cats_native_silk_count_pdf[rate], 18);
    unsigned ls = 0;
    while (cnt == 17) {
      ++ls;
      if (ls > 10)return -1;
      cnt = cats_native_opus_silk_pdf_symbol(d, cats_native_silk_count_pdf[ls == 10 ? 10 : 9], 18);
    }
    if (d->error || cnt > 16)return -1;
    totals[i] = cnt;
    lshifts[i] = ls;
  }
  for (i = 0; i < frames; i++) {
    if (cats_native_opus_silk_shell_tree(d, pulses + 16 * i, 16, totals[i]))return -1;
  }
  for (i = 0; i < frames; i++) {
    if (lshifts[i]) {
      for (j = 0; j < 16; j++) {
        unsigned k;
        for (k = 0; k < lshifts[i]; k++) {
          static const uint8_t lsb_pdf[2] = {136, 120};
          unsigned sym = cats_native_opus_silk_pdf_symbol(d, lsb_pdf, 2);
          pulses[16 * i + j] = pulses[16 * i + j] * 2 + (int32_t)sym;
        }
        if (d->error || pulses[16 * i + j] > 32767)return -1;
      }
      totals[i] |= lshifts[i] << 5;
    }
  }
  base = 7u * (quant_offset + 2u * signal_type);
  for (i = 0; i < blocks; i++) {
    unsigned total = totals[i];
    if (total > 0) {
      uint8_t sign_pdf[2];
      unsigned b = base + ((total & 31u) < 6u ? (total & 31u) : 6u);
      sign_pdf[0] = cats_native_silk_sign_pdf0[b];
      sign_pdf[1] = (uint8_t)(256u-sign_pdf[0]);
      /* probability of symbol 0 is the negative sign */
      for (j = 0; j < 16; j++) {
        if (pulses[16 * i + j] > 0 && cats_native_opus_silk_pdf_symbol(d, sign_pdf, 2) == 0)
          pulses[16 * i + j] = -pulses[16 * i + j];
      }
    }
  }
  if (!cats_native_opus_range_ok(d))return -1;
  for (i = 0; i < frames * 16u; i++) {
    if (pulses[i] > 32767 || pulses[i] < -32768)return -1;
    pulse_out[i] = (int16_t)pulses[i];
  }
  return 0;
}
#endif /* CATS_NATIVE_OPUS_SILK_ENTROPY_H_P1 */

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_SILK_SINGLE_H_P1
#define CATS_NATIVE_OPUS_SILK_SINGLE_H_P1

#endif /* CATS_NATIVE_OPUS_SILK_SINGLE_H_P1 */

#ifdef __cplusplus
}
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_SILK_INDICES_H_P1
#define CATS_NATIVE_OPUS_SILK_INDICES_H_P1
/* SPDX-License-Identifier: MIT. SILK probability models (RFC 6716; Filmcraft MIT). */
static const uint8_t cats_native_silk_type_active_pdf[4] = {24, 74, 148, 10};

static const uint8_t cats_native_silk_type_inactive_pdf[2] = {26, 230};

static const uint8_t cats_native_silk_gain_pdf[3][8] = {
  {32, 112, 68, 29, 12, 1, 1, 1},
  {2, 17, 45, 60, 62, 47, 19, 4},
  {1, 3, 26, 71, 94, 50, 9, 2}
};

static const uint8_t cats_native_silk_delta_gain_pdf[41] = {
  6, 5, 11, 31, 132, 21, 8, 4, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1
};

static const uint8_t cats_native_silk_uniform8_pdf[8] = {32, 32, 32, 32, 32, 32, 32, 32};

static const uint8_t cats_native_silk_uniform4_pdf[4] = {64, 64, 64, 64};

static const uint8_t cats_native_silk_stage1_pdf[4][32] = {
  {44, 34, 30, 19, 21, 12, 11, 3, 3, 2, 16, 2, 2, 1, 5, 2, 1, 3, 3, 1, 1, 2, 2, 2, 3, 1, 9, 9, 2, 7, 2, 1},
  {1, 10, 1, 8, 3, 8, 8, 14, 13, 14, 1, 14, 12, 13, 11, 11, 12, 11, 10, 10, 11, 8, 9, 8, 7, 8, 1, 1, 6, 1, 6, 5},
  {31, 21, 3, 17, 1, 8, 17, 4, 1, 18, 16, 4, 2, 3, 1, 10, 1, 3, 16, 11, 16, 2, 2, 3, 2, 11, 1, 4, 9, 8, 7, 3},
  {1, 4, 16, 5, 18, 11, 5, 14, 15, 1, 3, 12, 13, 14, 14, 6, 14, 12, 2, 6, 1, 12, 12, 11, 10, 3, 10, 5, 1, 1, 1, 3}
};

static const uint8_t cats_native_silk_stage2_pdf[16][9] = {
  {1, 1, 1, 15, 224, 11, 1, 1, 1}, {1, 1, 2, 34, 183, 32, 1, 1, 1},
  {1, 1, 4, 42, 149, 55, 2, 1, 1}, {1, 1, 8, 52, 123, 61, 8, 1, 1},
  {1, 3, 16, 53, 101, 74, 6, 1, 1}, {1, 3, 17, 55, 90, 73, 15, 1, 1},
  {1, 7, 24, 53, 74, 67, 26, 3, 1}, {1, 1, 18, 63, 78, 58, 30, 6, 1},
  {1, 1, 1, 9, 232, 9, 1, 1, 1}, {1, 1, 2, 28, 186, 35, 1, 1, 1},
  {1, 1, 3, 42, 152, 53, 2, 1, 1}, {1, 1, 10, 49, 126, 65, 2, 1, 1},
  {1, 4, 19, 48, 100, 77, 5, 1, 1}, {1, 1, 14, 54, 100, 72, 12, 1, 1},
  {1, 1, 15, 61, 87, 61, 25, 4, 1}, {1, 7, 21, 50, 77, 81, 17, 1, 1}
};

static const uint8_t cats_native_silk_nlsf_ext_pdf[7] = {156, 60, 24, 9, 4, 2, 1};

static const uint8_t cats_native_silk_nlsf_interp_pdf[5] = {13, 22, 29, 11, 181};

static const uint8_t cats_native_silk_selector_nb[32][10] = {
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {1, 3, 1, 2, 2, 1, 2, 1, 1, 1},
  {2, 1, 1, 1, 1, 1, 1, 1, 1, 1},
  {1, 2, 2, 2, 2, 1, 2, 1, 1, 1},
  {2, 3, 3, 3, 3, 2, 2, 2, 2, 2},
  {0, 5, 3, 3, 2, 2, 2, 2, 1, 1},
  {0, 2, 2, 2, 2, 2, 2, 2, 2, 1},
  {2, 3, 6, 4, 4, 4, 5, 4, 5, 5},
  {2, 4, 5, 5, 4, 5, 4, 6, 4, 4},
  {2, 4, 4, 7, 4, 5, 4, 5, 5, 4},
  {4, 3, 3, 3, 2, 3, 2, 2, 2, 2},
  {1, 5, 5, 6, 4, 5, 4, 5, 5, 5},
  {2, 7, 4, 6, 5, 5, 5, 5, 5, 5},
  {2, 7, 5, 5, 5, 5, 5, 6, 5, 4},
  {3, 3, 5, 4, 4, 5, 4, 5, 4, 4},
  {2, 3, 3, 5, 5, 4, 4, 4, 4, 4},
  {2, 4, 4, 6, 4, 5, 4, 5, 5, 5},
  {2, 5, 4, 6, 5, 5, 5, 4, 5, 4},
  {2, 7, 4, 5, 4, 5, 4, 5, 5, 5},
  {2, 5, 4, 6, 7, 6, 5, 6, 5, 4},
  {3, 6, 7, 4, 6, 5, 5, 6, 4, 5},
  {2, 7, 6, 4, 4, 4, 5, 4, 5, 5},
  {4, 5, 5, 4, 6, 6, 5, 6, 5, 4},
  {2, 5, 5, 6, 5, 6, 4, 6, 4, 4},
  {4, 5, 5, 5, 3, 7, 4, 5, 5, 4},
  {2, 3, 4, 5, 5, 6, 4, 5, 5, 4},
  {2, 3, 2, 3, 3, 4, 2, 3, 3, 3},
  {1, 1, 2, 2, 2, 2, 2, 3, 2, 2},
  {4, 5, 5, 6, 6, 6, 5, 6, 4, 5},
  {3, 5, 5, 4, 4, 4, 4, 3, 3, 2},
  {2, 5, 3, 7, 5, 5, 4, 4, 5, 4},
  {4, 4, 5, 4, 5, 6, 5, 6, 5, 4}
};

static const uint8_t cats_native_silk_selector_wb[32][16] = {
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {2, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 1, 1, 1, 0, 3},
  {2, 5, 5, 3, 7, 4, 4, 5, 2, 5, 4, 5, 5, 4, 3, 3},
  {0, 2, 1, 2, 2, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1},
  {0, 6, 5, 4, 6, 4, 7, 5, 4, 4, 4, 5, 5, 4, 4, 3},
  {0, 3, 5, 5, 4, 3, 3, 5, 3, 3, 3, 3, 3, 3, 2, 4},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 2, 6, 3, 7, 2, 5, 3, 4, 5, 5, 4, 3, 3, 2, 3},
  {0, 6, 2, 6, 6, 4, 5, 4, 6, 5, 4, 4, 5, 3, 3, 3},
  {2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
  {2, 2, 3, 4, 5, 3, 3, 3, 3, 3, 3, 3, 2, 2, 1, 3},
  {2, 2, 3, 3, 4, 3, 3, 3, 3, 3, 3, 3, 3, 2, 1, 3},
  {3, 4, 4, 4, 6, 4, 4, 5, 3, 5, 4, 4, 5, 4, 3, 4},
  {0, 6, 4, 5, 4, 7, 5, 2, 6, 5, 7, 4, 4, 3, 5, 3},
  {0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 0},
  {1, 6, 5, 7, 5, 4, 5, 3, 4, 5, 4, 4, 4, 3, 3, 4},
  {1, 3, 3, 4, 4, 3, 3, 5, 2, 3, 3, 5, 5, 5, 3, 4},
  {2, 3, 3, 2, 2, 2, 3, 2, 1, 2, 1, 2, 1, 1, 1, 4},
  {0, 2, 3, 5, 3, 3, 2, 2, 2, 1, 1, 0, 0, 0, 0, 0},
  {3, 4, 3, 5, 3, 3, 2, 2, 1, 1, 1, 1, 1, 2, 2, 4},
  {2, 6, 3, 7, 7, 4, 5, 4, 5, 3, 5, 3, 3, 2, 3, 3},
  {2, 3, 5, 6, 6, 3, 5, 3, 4, 4, 3, 3, 3, 3, 2, 4},
  {1, 3, 3, 4, 4, 4, 4, 3, 5, 5, 5, 3, 1, 1, 1, 1},
  {2, 5, 3, 6, 6, 4, 7, 4, 4, 5, 3, 4, 4, 3, 3, 3},
  {0, 6, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 6, 6, 3, 5, 2, 5, 5, 3, 4, 4, 7, 7, 4, 4, 4},
  {3, 3, 7, 3, 5, 4, 3, 3, 3, 2, 2, 3, 3, 3, 2, 3},
  {0, 0, 1, 0, 0, 0, 2, 1, 2, 1, 1, 2, 2, 2, 1, 1},
  {0, 3, 2, 5, 3, 3, 2, 3, 2, 1, 0, 0, 1, 0, 0, 1},
  {3, 5, 5, 4, 7, 5, 3, 3, 2, 3, 2, 2, 1, 0, 1, 0},
  {2, 3, 5, 3, 4, 3, 3, 3, 2, 1, 2, 6, 4, 0, 0, 0}
};

static const uint8_t cats_native_silk_pitch_high_pdf[32] = {3, 3, 6, 11, 21, 30, 32, 19, 11, 10, 12, 13, 13, 12, 11, 9, 8, 7, 6, 4, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1};

static const uint8_t cats_native_silk_pitch_delta_pdf[21] = {46, 2, 2, 3, 4, 6, 10, 15, 26, 38, 30, 22, 15, 10, 7, 6, 4, 4, 2, 2, 2};

static const uint8_t cats_native_silk_pitch_low_pdf[3][8] = {{64, 64, 64, 64}, {43, 42, 43, 43, 42, 43}, {32, 32, 32, 32, 32, 32, 32, 32}};

static const uint8_t cats_native_silk_pitch_low_len[3] = {4, 6, 8};

static const uint8_t cats_native_silk_pitch_contour_pdf[4][34] = {
  {143, 50, 63},
  {68, 12, 21, 17, 19, 22, 30, 24, 17, 16, 10},
  {91, 46, 39, 19, 14, 12, 8, 7, 6, 5, 5, 4},
  {33, 22, 18, 16, 15, 14, 14, 13, 13, 10, 9, 9, 8, 6, 6, 6, 5, 4, 4, 4, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1}
};

static const uint8_t cats_native_silk_pitch_contour_len[4] = {3, 11, 12, 34};

static const uint8_t cats_native_silk_ltp_per_pdf[3] = {77, 80, 99};

static const uint8_t cats_native_silk_ltp_filter_pdf[3][32] = {
  {185, 15, 13, 13, 9, 9, 6, 6},
  {57, 34, 21, 20, 15, 13, 12, 13, 10, 10, 9, 10, 9, 8, 7, 8},
  {15, 16, 14, 12, 12, 12, 11, 11, 11, 10, 9, 9, 9, 9, 8, 8, 8, 8, 7, 7, 6, 6, 5, 4, 5, 4, 4, 4, 3, 4, 3, 2}
};

static const uint8_t cats_native_silk_ltp_filter_len[3] = {8, 16, 32};

static const uint8_t cats_native_silk_ltp_scale_pdf[3] = {128, 64, 64};

/* Unlike the SILK pulse tables, parameter distributions can have up to 41
 * entries. Preconvert PDF to inverse CDF, carefully checking sum=256. */
static inline unsigned cats_native_opus_silk_param_symbol(cats_native_opus_range*d,
    const uint8_t*pdf, unsigned n)
{
  uint8_t icdf[41];
  unsigned i, sum = 0;
  if (!d || !pdf || n < 2 || n > 41) {
    if (d)d->error = 1;
    return 0;
  }
  for (i = 0; i < n; i++) {
    sum += (unsigned)pdf[i];
    if (sum > 256) {
      d->error = 1;
      return 0;
    }
    icdf[i] = (uint8_t)(256u-sum);
  }
  if (sum != 256) {
    d->error = 1;
    return 0;
  }
  return cats_native_opus_range_icdf(d, icdf, n, 8);
}

typedef struct {
  unsigned signal_type, quant_offset, subframes, fs_khz, order, seed;
  unsigned gain_index[4];
  int nlsf_indices[17];
  unsigned nlsf_interp_q2;
  int lag_index;
  unsigned contour_index, periodicity, ltp_index[4], ltp_scale_index;
  unsigned vad_flag, lbrr_flag, conditional;
} cats_native_opus_silk_indices;

/* 8 / 12 / 16kHz internal sampling, 10/20ms one-channel SILK payload.
 * `conditional` means dependent SILK frame (e.g. 2nd frame in same packet).
 * The caller must supply the previous encoded pitch index & signal type.
 * No output changes on failure. On success `d` advances through the
 * parameter symbols, just before rate/shell excitation coding. */
static inline int cats_native_opus_silk_read_indices(cats_native_opus_range*d,
    unsigned fs_khz, unsigned frame_ms, unsigned vad_flag, unsigned conditional,
    unsigned previous_signal_type, int previous_lag_index,
    cats_native_opus_silk_indices*out)
{
  cats_native_opus_silk_indices ix;
  unsigned i, sub, cb, s1, code, wb;
  unsigned pitch_contour, pitch_low;
  if (!d || !out || d->error || (fs_khz != 8 && fs_khz != 12 && fs_khz != 16) ||
      (frame_ms != 10 && frame_ms != 20) || vad_flag > 1 || conditional > 1 || previous_signal_type > 2)
    return -1;
  memset(&ix, 0, sizeof(ix));
  sub = frame_ms == 20 ? 4u : 2u;
  wb = (fs_khz == 16);
  ix.fs_khz = fs_khz;
  ix.subframes = sub;
  ix.order = wb ? 16u : 10u;
  ix.vad_flag = vad_flag;
  ix.conditional = conditional;
  code = cats_native_opus_silk_param_symbol(d,
         vad_flag ? cats_native_silk_type_active_pdf : cats_native_silk_type_inactive_pdf,
         vad_flag ? 4u : 2u);
  code += vad_flag ? 2u : 0u;
  ix.signal_type = code >> 1;
  ix.quant_offset = code & 1u;
  if (conditional)ix.gain_index[0] = cats_native_opus_silk_param_symbol(d, cats_native_silk_delta_gain_pdf, 41);
  else {
    ix.gain_index[0] = cats_native_opus_silk_param_symbol(d, cats_native_silk_gain_pdf[ix.signal_type], 8) << 3;
    ix.gain_index[0] += cats_native_opus_silk_param_symbol(d, cats_native_silk_uniform8_pdf, 8);
  }
  for (i = 1; i < sub; i++)
    ix.gain_index[i] = cats_native_opus_silk_param_symbol(d, cats_native_silk_delta_gain_pdf, 41);
  s1 = (ix.signal_type >> 1) + (wb ? 2u : 0u);
  code = cats_native_opus_silk_param_symbol(d, cats_native_silk_stage1_pdf[s1], 32);
  ix.nlsf_indices[0] = (int)code;
  for (i = 0; i < ix.order; i++) {
    cb = wb ? 8u+cats_native_silk_selector_wb[code][i] : cats_native_silk_selector_nb[code][i];
    {
      int v = (int)cats_native_opus_silk_param_symbol(d, cats_native_silk_stage2_pdf[cb], 9);
      if (v == 0)v -= (int)cats_native_opus_silk_param_symbol(d, cats_native_silk_nlsf_ext_pdf, 7);
      else if (v == 8)v += (int)cats_native_opus_silk_param_symbol(d, cats_native_silk_nlsf_ext_pdf, 7);
      ix.nlsf_indices[i + 1] = v - 4;
    }
  }
  ix.nlsf_interp_q2 = sub == 4 ?
                      cats_native_opus_silk_param_symbol(d, cats_native_silk_nlsf_interp_pdf, 5) : 4u;
  if (ix.signal_type == 2) {
    int absolute = 1;
    if (conditional && previous_signal_type == 2) {
      int delta = (int)cats_native_opus_silk_param_symbol(d, cats_native_silk_pitch_delta_pdf, 21);
      if (delta > 0) {
        ix.lag_index = previous_lag_index + delta - 9;
        absolute = 0;
      }
    }
    if (absolute) {
      ix.lag_index = (int)cats_native_opus_silk_param_symbol(d, cats_native_silk_pitch_high_pdf, 32)
                     * (int)(fs_khz >> 1);
      pitch_low = fs_khz == 8 ? 0u : fs_khz == 12 ? 1u : 2u;
      ix.lag_index += (int)cats_native_opus_silk_param_symbol(d, cats_native_silk_pitch_low_pdf[pitch_low],
                      cats_native_silk_pitch_low_len[pitch_low]);
    }
    pitch_contour = fs_khz == 8 ? (sub == 2 ? 0u : 1u) : (sub == 2 ? 2u : 3u);
    ix.contour_index = cats_native_opus_silk_param_symbol(d,
                       cats_native_silk_pitch_contour_pdf[pitch_contour], cats_native_silk_pitch_contour_len[pitch_contour]);
    ix.periodicity = cats_native_opus_silk_param_symbol(d, cats_native_silk_ltp_per_pdf, 3);
    for (i = 0; i < sub; i++)ix.ltp_index[i] = cats_native_opus_silk_param_symbol(d,
        cats_native_silk_ltp_filter_pdf[ix.periodicity],
        cats_native_silk_ltp_filter_len[ix.periodicity]);
    ix.ltp_scale_index = conditional ? 0u : cats_native_opus_silk_param_symbol(d, cats_native_silk_ltp_scale_pdf, 3);
  }
  ix.seed = cats_native_opus_silk_param_symbol(d, cats_native_silk_uniform4_pdf, 4);
  if (!cats_native_opus_range_ok(d))return -1;
  *out = ix;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_SILK_INDICES_H_P1 */

#ifndef CATS_NATIVE_OPUS_SILK_INDICES_H_P2
#define CATS_NATIVE_OPUS_SILK_INDICES_H_P2


#endif /* CATS_NATIVE_OPUS_SILK_INDICES_H_P2 */

#ifndef CATS_NATIVE_OPUS_SILK_INDICES_H_P3
#define CATS_NATIVE_OPUS_SILK_INDICES_H_P3

/* SILK decoded control indices -> usable Q16 gains & pitch lags (RFC 6716).
 * This does not yet include full NLSF stage codebooks / LPC conversion. */
static const int8_t cats_native_silk_cb_nb_10[3][2] = {{0, 0}, {1, 0}, {0, 1}};

static const int8_t cats_native_silk_cb_nb_20[11][4] = {
  {0, 0, 0, 0}, {2, 1, 0, -1}, {-1, 0, 1, 2}, {-1, 0, 0, 1}, {-1, 0, 0, 0},
  {0, 0, 0, 1}, {0, 0, 1, 1}, {1, 1, 0, 0}, {1, 0, 0, 0}, {0, 0, 0, -1}, {1, 0, 0, -1}
};

static const int8_t cats_native_silk_cb_wb_10[12][2] = {
  {0, 0}, {0, 1}, {1, 0}, {-1, 1}, {1, -1}, {-1, 2}, {2, -1},
  {-2, 2}, {2, -2}, {-2, 3}, {3, -2}, {-3, 3}
};

static const int8_t cats_native_silk_cb_wb_20[34][4] = {
  {0, 0, 0, 0}, {0, 0, 1, 1}, {1, 1, 0, 0}, {-1, 0, 0, 0}, {0, 0, 0, 1},
  {1, 0, 0, 0}, {-1, 0, 0, 1}, {0, 0, 0, -1}, {-1, 0, 1, 2}, {1, 0, 0, -1},
  {-2, -1, 1, 2}, {2, 1, 0, -1}, {-2, 0, 0, 2}, {-2, 0, 1, 3},
  {2, 1, -1, -2}, {-3, -1, 1, 3}, {2, 0, 0, -2}, {3, 1, 0, -2},
  {-3, -1, 2, 4}, {-4, -1, 1, 4}, {3, 1, -1, -3}, {-4, -1, 2, 5},
  {4, 2, -1, -3}, {4, 1, -1, -4}, {-5, -1, 2, 6}, {5, 2, -1, -4},
  {-6, -2, 2, 6}, {-5, -2, 2, 5}, {6, 2, -1, -5}, {-7, -2, 3, 8},
  {6, 2, -2, -6}, {5, 2, -2, -5}, {8, 3, -2, -7}, {-9, -3, 3, 9}
};

/* SILK voiced long-term predictor 5-tap Q7 codebooks (RFC 6716). */
static const int8_t cats_native_silk_ltp_taps_0[8][5] = {
  {4, 6, 24, 7, 5}, {0, 0, 2, 0, 0}, {12, 28, 41, 13, -4}, {-9, 15, 42, 25, 14},
  {1, -2, 62, 41, -9}, {-10, 37, 65, -4, 3}, {-6, 4, 66, 7, -8}, {16, 14, 38, -3, 33}
};

static const int8_t cats_native_silk_ltp_taps_1[16][5] = {
  {13, 22, 39, 23, 12}, {-1, 36, 64, 27, -6}, {-7, 10, 55, 43, 17}, {1, 1, 8, 1, 1},
  {6, -11, 74, 53, -9}, {-12, 55, 76, -12, 8}, {-3, 3, 93, 27, -4}, {26, 39, 59, 3, -8},
  {2, 0, 77, 11, 9}, {-8, 22, 44, -6, 7}, {40, 9, 26, 3, 9}, {-7, 20, 101, -7, 4},
  {3, -8, 42, 26, 0}, {-15, 33, 68, 2, 23}, {-2, 55, 46, -2, 15}, {3, -1, 21, 16, 41}
};

static const int8_t cats_native_silk_ltp_taps_2[32][5] = {
  {-6, 27, 61, 39, 5}, {-11, 42, 88, 4, 1}, {-2, 60, 65, 6, -4}, {-1, -5, 73, 56, 1},
  {-9, 19, 94, 29, -9}, {0, 12, 99, 6, 4}, {8, -19, 102, 46, -13}, {3, 2, 13, 3, 2},
  {9, -21, 84, 72, -18}, {-11, 46, 104, -22, 8}, {18, 38, 48, 23, 0}, {-16, 70, 83, -21, 11},
  {5, -11, 117, 22, -8}, {-6, 23, 117, -12, 3}, {3, -8, 95, 28, 4}, {-10, 15, 77, 60, -15},
  {-1, 4, 124, 2, -4}, {3, 38, 84, 24, -25}, {2, 13, 42, 13, 31}, {21, -4, 56, 46, -1},
  {-1, 35, 79, -13, 19}, {-7, 65, 88, -9, -14}, {20, 4, 81, 49, -29}, {20, 0, 75, 3, -17},
  {5, -9, 44, 92, -8}, {1, -3, 22, 69, 31}, {-6, 95, 41, -12, 5}, {39, 67, 16, -4, 1},
  {0, -6, 120, 55, -36}, {-13, 44, 122, 4, -24}, {81, 5, 11, 3, 7}, {2, 0, 9, 10, 88}
};

/* Signal control data usable by the existing cats_native_opus_silk_lpc_synthesize
 * and cats_native_opus_silk_ltp5 functions after LPC/LTP tables are also decoded. */
typedef struct {
  uint32_t gain_q16[4];
  unsigned pitch_lag[4];
  int16_t ltp_taps_q14[4][5];
  unsigned ltp_scale_q14;
  unsigned count;
  unsigned last_gain_index;
} cats_native_opus_silk_control;

static inline uint32_t cats_native_opus_silk_log2lin(int32_t log_q7)
{
  int32_t frac, adjust, out;
  if (log_q7 < 0)return 0;
  if (log_q7 >= 3967)return INT32_MAX;
  out = INT32_C(1) << (log_q7>>7);
  frac = log_q7 & 127;
  adjust = frac + (int32_t)(((int64_t)frac * (128 - frac) * (-174)) >> 16);
  if (log_q7 < 2048)return (uint32_t)(out + (((int64_t)out * adjust) >> 7));
  return (uint32_t)(out + ((out >> 7) * (int64_t)adjust));
}

static inline int cats_native_opus_silk_indices_to_control(const cats_native_opus_silk_indices*ix,
    unsigned previous_gain_index, cats_native_opus_silk_control*out)
{
  cats_native_opus_silk_control c;
  unsigned k;
  int32_t prev = (int32_t)previous_gain_index;
  if (!ix || !out || previous_gain_index > 63 || ix->signal_type > 2 ||
      (ix->subframes != 2 && ix->subframes != 4) ||
      (ix->fs_khz != 8 && ix->fs_khz != 12 && ix->fs_khz != 16) || ix->conditional > 1)return -1;
  memset(&c, 0, sizeof(c));
  for (k = 0; k < ix->subframes; k++) {
    int32_t ind = (int32_t)ix->gain_index[k];
    if (k == 0 && !ix->conditional) {
      if (ind > 63)return -1;
      /* RFC 6716 4.2.7.4: clamp to previous minus 16, not previous. */
      prev = ind > prev - 16 ? ind : prev - 16;
    } else {
      int32_t diff = ind - 4, thr = 8 + prev;
      if (ind > 40)return -1;
      if (diff > thr)prev += 2 * diff - thr;
      else prev += diff;
    }
    if (prev < 0)prev = 0;
    if (prev > 63)prev = 63;
    c.gain_q16[k] = cats_native_opus_silk_log2lin(
                      (int32_t)(((int64_t)INT32_C(0x1D1C71) * prev) >> 16) +2090);
  }
  if (ix->signal_type == 2) {
    const int8_t (*table4)[4] = NULL;
    const int8_t (*table2)[2] = NULL;
    unsigned rows = 0;
    int32_t min_lag = 2 * (int32_t)ix->fs_khz, max_lag = 18 * (int32_t)ix->fs_khz;
    int32_t lag = min_lag + ix->lag_index;
    if (ix->subframes == 2) {
      if (ix->fs_khz == 8) {
        table2 = cats_native_silk_cb_nb_10;
        rows = 3;
      } else {
        table2 = cats_native_silk_cb_wb_10;
        rows = 12;
      }
    } else {
      if (ix->fs_khz == 8) {
        table4 = cats_native_silk_cb_nb_20;
        rows = 11;
      } else {
        table4 = cats_native_silk_cb_wb_20;
        rows = 34;
      }
    }
    if (ix->contour_index >= rows || ix->periodicity > 2 || ix->ltp_scale_index > 2)return -1;
    for (k = 0; k < ix->subframes; k++) {
      int32_t v = lag + (ix->subframes == 2 ? table2[ix->contour_index][k] : table4[ix->contour_index][k]);
      if (v < min_lag)v = min_lag;
      if (v > max_lag)v = max_lag;
      c.pitch_lag[k] = (unsigned)v;
    }
    c.ltp_scale_q14 = (unsigned)(ix->ltp_scale_index == 0 ? 15565 :
                                 ix->ltp_scale_index == 1 ? 12288 : 8192);
    for (k = 0; k < ix->subframes; k++) {
      unsigned j, code = ix->ltp_index[k];
      const int8_t*tp;
      if (code >= (ix->periodicity == 0 ? 8u : ix->periodicity == 1 ? 16u : 32u))return -1;
      tp = ix->periodicity == 0 ? cats_native_silk_ltp_taps_0[code] :
           ix->periodicity == 1 ? cats_native_silk_ltp_taps_1[code] : cats_native_silk_ltp_taps_2[code];
      for (j = 0; j < 5; j++)c.ltp_taps_q14[k][j] = (int16_t)((int)tp[j] * 128);
    }
  }
  c.last_gain_index = (unsigned)prev;
  c.count = ix->subframes;
  *out = c;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_SILK_INDICES_H_P3 */

#ifndef CATS_NATIVE_OPUS_SILK_INDICES_H_P4
#define CATS_NATIVE_OPUS_SILK_INDICES_H_P4


#endif /* CATS_NATIVE_OPUS_SILK_INDICES_H_P4 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <limits.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_SILK_LPC_H_P1
#define CATS_NATIVE_OPUS_SILK_LPC_H_P1
static const uint8_t cats_native_silk_nlsf_cb_nb[32][10] = {
  {12, 35, 60, 83, 108, 132, 157, 180, 206, 228}, {15, 32, 55, 77, 101, 125, 151, 175, 201, 225},
  {19, 42, 66, 89, 114, 137, 162, 184, 209, 230}, {12, 25, 50, 72, 97, 120, 147, 172, 200, 223},
  {26, 44, 69, 90, 114, 135, 159, 180, 205, 225}, {13, 22, 53, 80, 106, 130, 156, 180, 205, 228},
  {15, 25, 44, 64, 90, 115, 142, 168, 196, 222}, {19, 24, 62, 82, 100, 120, 145, 168, 190, 214},
  {22, 31, 50, 79, 103, 120, 151, 170, 203, 227}, {21, 29, 45, 65, 106, 124, 150, 171, 196, 224},
  {30, 49, 75, 97, 121, 142, 165, 186, 209, 229}, {19, 25, 52, 70, 93, 116, 143, 166, 192, 219},
  {26, 34, 62, 75, 97, 118, 145, 167, 194, 217}, {25, 33, 56, 70, 91, 113, 143, 165, 196, 223},
  {21, 34, 51, 72, 97, 117, 145, 171, 196, 222}, {20, 29, 50, 67, 90, 117, 144, 168, 197, 221},
  {22, 31, 48, 66, 95, 117, 146, 168, 196, 222}, {24, 33, 51, 77, 116, 134, 158, 180, 200, 224},
  {21, 28, 70, 87, 106, 124, 149, 170, 194, 217}, {26, 33, 53, 64, 83, 117, 152, 173, 204, 225},
  {27, 34, 65, 95, 108, 129, 155, 174, 210, 225}, {20, 26, 72, 99, 113, 131, 154, 176, 200, 219},
  {34, 43, 61, 78, 93, 114, 155, 177, 205, 229}, {23, 29, 54, 97, 124, 138, 163, 179, 209, 229},
  {30, 38, 56, 89, 118, 129, 158, 178, 200, 231}, {21, 29, 49, 63, 85, 111, 142, 163, 193, 222},
  {27, 48, 77, 103, 133, 158, 179, 196, 215, 232}, {29, 47, 74, 99, 124, 151, 176, 198, 220, 237},
  {33, 42, 61, 76, 93, 121, 155, 174, 207, 225}, {29, 53, 87, 112, 136, 154, 170, 188, 208, 227},
  {24, 30, 52, 84, 131, 150, 166, 186, 203, 229}, {37, 48, 64, 84, 104, 118, 156, 177, 201, 230}
};

static const uint8_t cats_native_silk_nlsf_cb_wb[32][16] = {
  {7, 23, 38, 54, 69, 85, 100, 116, 131, 147, 162, 178, 193, 208, 223, 239},
  {13, 25, 41, 55, 69, 83, 98, 112, 127, 142, 157, 171, 187, 203, 220, 236},
  {15, 21, 34, 51, 61, 78, 92, 106, 126, 136, 152, 167, 185, 205, 225, 240},
  {10, 21, 36, 50, 63, 79, 95, 110, 126, 141, 157, 173, 189, 205, 221, 237},
  {17, 20, 37, 51, 59, 78, 89, 107, 123, 134, 150, 164, 184, 205, 224, 240},
  {10, 15, 32, 51, 67, 81, 96, 112, 129, 142, 158, 173, 189, 204, 220, 236},
  {8, 21, 37, 51, 65, 79, 98, 113, 126, 138, 155, 168, 179, 192, 209, 218},
  {12, 15, 34, 55, 63, 78, 87, 108, 118, 131, 148, 167, 185, 203, 219, 236},
  {16, 19, 32, 36, 56, 79, 91, 108, 118, 136, 154, 171, 186, 204, 220, 237},
  {11, 28, 43, 58, 74, 89, 105, 120, 135, 150, 165, 180, 196, 211, 226, 241},
  {6, 16, 33, 46, 60, 75, 92, 107, 123, 137, 156, 169, 185, 199, 214, 225},
  {11, 19, 30, 44, 57, 74, 89, 105, 121, 135, 152, 169, 186, 202, 218, 234},
  {12, 19, 29, 46, 57, 71, 88, 100, 120, 132, 148, 165, 182, 199, 216, 233},
  {17, 23, 35, 46, 56, 77, 92, 106, 123, 134, 152, 167, 185, 204, 222, 237},
  {14, 17, 45, 53, 63, 75, 89, 107, 115, 132, 151, 171, 188, 206, 221, 240},
  {9, 16, 29, 40, 56, 71, 88, 103, 119, 137, 154, 171, 189, 205, 222, 237},
  {16, 19, 36, 48, 57, 76, 87, 105, 118, 132, 150, 167, 185, 202, 218, 236},
  {12, 17, 29, 54, 71, 81, 94, 104, 126, 136, 149, 164, 182, 201, 221, 237},
  {15, 28, 47, 62, 79, 97, 115, 129, 142, 155, 168, 180, 194, 208, 223, 238},
  {8, 14, 30, 45, 62, 78, 94, 111, 127, 143, 159, 175, 192, 207, 223, 239},
  {17, 30, 49, 62, 79, 92, 107, 119, 132, 145, 160, 174, 190, 204, 220, 235},
  {14, 19, 36, 45, 61, 76, 91, 108, 121, 138, 154, 172, 189, 205, 222, 238},
  {12, 18, 31, 45, 60, 76, 91, 107, 123, 138, 154, 171, 187, 204, 221, 236},
  {13, 17, 31, 43, 53, 70, 83, 103, 114, 131, 149, 167, 185, 203, 220, 237},
  {17, 22, 35, 42, 58, 78, 93, 110, 125, 139, 155, 170, 188, 206, 224, 240},
  {8, 15, 34, 50, 67, 83, 99, 115, 131, 146, 162, 178, 193, 209, 224, 239},
  {13, 16, 41, 66, 73, 86, 95, 111, 128, 137, 150, 163, 183, 206, 225, 241},
  {17, 25, 37, 52, 63, 75, 92, 102, 119, 132, 144, 160, 175, 191, 212, 231},
  {19, 31, 49, 65, 83, 100, 117, 133, 147, 161, 174, 187, 200, 213, 227, 242},
  {18, 31, 52, 68, 88, 103, 117, 126, 138, 149, 163, 177, 192, 207, 223, 239},
  {16, 29, 47, 61, 76, 90, 106, 119, 133, 147, 161, 176, 193, 209, 224, 240},
  {15, 21, 35, 50, 61, 73, 86, 97, 110, 119, 129, 141, 175, 198, 218, 237}
};

static const uint8_t cats_native_silk_nlsf_psel_nb[32][9] = {
  {0, 1, 0, 0, 0, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0, 0, 0, 0, 0}, {1, 1, 1, 0, 0, 0, 0, 1, 0},
  {0, 1, 0, 0, 0, 0, 0, 0, 0}, {0, 1, 0, 0, 0, 0, 0, 0, 0},
  {1, 0, 1, 1, 0, 0, 0, 1, 0}, {0, 1, 1, 0, 0, 1, 1, 0, 0},
  {0, 0, 1, 1, 0, 1, 0, 1, 1}, {0, 0, 1, 1, 0, 0, 1, 1, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 1, 0, 1, 1, 1, 1, 1, 0},
  {0, 1, 0, 1, 1, 1, 1, 1, 0}, {0, 1, 1, 1, 1, 1, 1, 1, 0},
  {1, 0, 1, 1, 0, 1, 1, 1, 1}, {0, 1, 1, 1, 1, 1, 0, 1, 0},
  {0, 0, 1, 1, 0, 1, 0, 1, 0}, {0, 0, 1, 1, 1, 0, 1, 1, 1},
  {0, 1, 1, 0, 0, 1, 1, 1, 0}, {0, 0, 0, 1, 1, 1, 0, 1, 0},
  {0, 1, 1, 0, 0, 1, 0, 1, 0}, {0, 1, 1, 0, 0, 0, 1, 1, 0},
  {0, 0, 0, 0, 0, 1, 1, 1, 1}, {0, 0, 1, 1, 0, 0, 0, 1, 1},
  {0, 0, 0, 1, 0, 1, 1, 1, 1}, {0, 1, 1, 1, 1, 1, 1, 1, 0},
  {0, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 0, 1, 0, 1, 1, 0, 1, 0}, {1, 0, 0, 1, 0, 0, 0, 0, 0},
  {0, 0, 0, 1, 1, 0, 1, 0, 1}, {1, 0, 1, 1, 0, 1, 1, 1, 1}
};

static const uint8_t cats_native_silk_nlsf_psel_wb[32][15] = {
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 0, 1, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1, 0, 0},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0},
  {0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0},
  {0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0},
  {0, 1, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1, 0, 1},
  {0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
  {0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1, 0, 1, 0, 0},
  {0, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0},
  {0, 0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0},
  {0, 1, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 1, 1, 1},
  {0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0},
  {0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 0, 1, 0, 0},
  {0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 1, 1, 1, 0, 0},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  {0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1, 1, 0},
  {0, 0, 1, 1, 1, 1, 0, 1, 1, 0, 0, 1, 1, 0, 0},
  {0, 1, 1, 0, 1, 0, 1, 0, 1, 0, 0, 0, 0, 1, 0},
  {0, 0, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
  {0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 1, 1},
  {0, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 1, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
  {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
  {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0},
  {0, 0, 1, 0, 0, 1, 1, 1, 0, 0, 1, 0, 0, 1, 0}
};

static const uint8_t cats_native_silk_nlsf_pred_nb[2][9] = {{179, 138, 140, 148, 151, 149, 153, 151, 163}, {116, 67, 82, 59, 92, 72, 100, 89, 92}};

static const uint8_t cats_native_silk_nlsf_pred_wb[2][15] = {{175, 148, 160, 176, 178, 173, 174, 164, 177, 174, 196, 182, 198, 192, 182}, {68, 62, 66, 60, 72, 117, 85, 90, 118, 136, 151, 142, 160, 142, 155}};

static const int16_t cats_native_silk_nlsf_spacing_nb[11] = {250, 3, 6, 3, 3, 3, 4, 3, 3, 3, 461};

static const int16_t cats_native_silk_nlsf_spacing_wb[17] = {100, 3, 40, 3, 3, 3, 5, 14, 14, 10, 11, 3, 8, 9, 7, 3, 347};

static const uint8_t cats_native_silk_lsf_order_nb[10] = {0, 9, 6, 3, 4, 5, 8, 1, 2, 7};

static const uint8_t cats_native_silk_lsf_order_wb[16] = {0, 15, 8, 7, 4, 11, 12, 3, 2, 13, 10, 5, 6, 9, 14, 1};

static const int16_t cats_native_silk_cos_q12[129] = {
  4096, 4095, 4091, 4085, 4076, 4065, 4052, 4036, 4017, 3997, 3973, 3948, 3920, 3889, 3857, 3822, 3784, 3745, 3703, 3659, 3613, 3564, 3513, 3461, 3406, 3349,
  3290, 3229, 3166, 3102, 3035, 2967, 2896, 2824, 2751, 2676, 2599, 2520, 2440, 2359, 2276, 2191, 2106, 2019, 1931, 1842, 1751, 1660, 1568, 1474, 1380, 1285,
  1189, 1093, 995, 897, 799, 700, 601, 501, 401, 301, 201, 101, 0, -101, -201, -301, -401, -501, -601, -700, -799, -897, -995, -1093, -1189, -1285, -1380,
  -1474, -1568, -1660, -1751, -1842, -1931, -2019, -2106, -2191, -2276, -2359, -2440, -2520, -2599, -2676, -2751, -2824, -2896, -2967, -3035, -3102, -3166,
  -3229, -3290, -3349, -3406, -3461, -3513, -3564, -3613, -3659, -3703, -3745, -3784, -3822, -3857, -3889, -3920, -3948, -3973, -3997, -4017, -4036, -4052,
  -4065, -4076, -4085, -4091, -4095, -4096
};

/* Q15 stabilized NLSF from the two-stage compressed indices, transactional. */
static inline int cats_native_opus_silk_decode_nlsf(const int indices[17], unsigned order, int32_t nlsf[16])
{
  int32_t res[16], out_q10 = 0, loc[16];
  unsigned j, k, i1;
  const uint8_t *cb,*ps,*pred;
  int32_t w_q9;
  if (!indices || !nlsf || (order != 10 && order != 16) || indices[0] < 0 || indices[0] > 31)return -1;
  i1 = (unsigned)indices[0];
  cb = (order == 16) ? cats_native_silk_nlsf_cb_wb[i1] : cats_native_silk_nlsf_cb_nb[i1];
  ps = (order == 16) ? cats_native_silk_nlsf_psel_wb[i1] : cats_native_silk_nlsf_psel_nb[i1];
  for (j = 0; j < order; j++)if (indices[j + 1] < -50 || indices[j + 1] > 50)return -1;
  for (j = order; j > 0; j--) {
    int32_t v = indices[j] * 1024;
    unsigned p = j < order ? ps[j - 1] : 0;
    pred = (order == 16) ? cats_native_silk_nlsf_pred_wb[p] : cats_native_silk_nlsf_pred_nb[p];
    int32_t predicted = j < order ? (int32_t)(((int64_t)out_q10 * pred[j - 1]) >> 8) : 0;
    if (v > 0)v -= 102;
    else if (v < 0)v += 102;
    out_q10 = predicted + (int32_t)(((int64_t)v * (order == 16 ? 9830 : 11796)) >> 16);
    res[j - 1] = out_q10;
  }
  for (k = 0; k < order; k++) {
    int32_t left = k == 0 ? 0 : cb[k - 1], right = k + 1 == order ? 256 : cb[k + 1];
    int32_t w = (1024 / ((int32_t)cb[k] - left > 1 ? (int32_t)cb[k] - left : 1)) +
                (1024 / (right - (int32_t)cb[k] > 1 ? right - (int32_t)cb[k] : 1));
    int32_t x, lz, rot, y, frac, v;
    if (w > 32767)w = 32767;
    x = w * 65536;
    lz = 0;
    for (i1 = 0; i1 < 32 && !((uint32_t)x & (UINT32_C(0x80000000) >> i1)); i1++)lz++;
    rot = (24 - lz) & 31;
    frac = (int32_t)((((uint32_t)x >> rot) | ((uint32_t)x << ((32 - rot) & 31))) & 127u);
    /* avoid <<32 for rot=0, which is undefined in C99 */
    if (!rot)frac = x & 127;
    y = (lz & 1) ? 32768 : 46214;
    y >>= (lz >> 1);
    w_q9 = y + (int32_t)(((int64_t)y * 213 * frac) >> 16);
    v = ((int32_t)cb[k] * 128) + (int32_t)(((int64_t)res[k] * 16384) / (w_q9 ? w_q9 : 1));
    loc[k] = v < 0 ? 0 : v > 32767 ? 32767 : v;
  }
  if (cats_native_opus_silk_nlsf_stabilize(loc, (order == 16) ? cats_native_silk_nlsf_spacing_wb : cats_native_silk_nlsf_spacing_nb, order))return -1;
  memcpy(nlsf, loc, order * sizeof(*loc));
  return 0;
}

/* Fixed-point NLSF to polynomial LPC: first nominal Q17, then Q12.
 * Saturating output means malformed indices cannot generate unbounded coeffs. */
static inline int cats_native_opus_silk_nlsf_to_lpc(const int32_t nlsf[16], unsigned order, int16_t a_q12[16])
{
  int64_t p[10] = {0}, q[10] = {0};
  int32_t c[16] = {0}, a[16] = {0};
  unsigned k, j, d2;
  const uint8_t*ordering;
  if (!nlsf || !a_q12 || (order != 10 && order != 16))return -1;
  ordering = order == 16 ? cats_native_silk_lsf_order_wb : cats_native_silk_lsf_order_nb;
  for (k = 0; k < order; k++) {
    int i, f;
    int32_t cv;
    if (nlsf[k] < 0 || nlsf[k] > 32767 || (k && nlsf[k] <= nlsf[k - 1]))return -1;
    i = nlsf[k] >> 8;
    f = nlsf[k] & 255;
    cv = ((int32_t)cats_native_silk_cos_q12[i] * 256 +
          ((int32_t)cats_native_silk_cos_q12[i + 1] - cats_native_silk_cos_q12[i]) * f + 4) >> 3;
    c[ordering[k]] = cv;
  }
  d2 = order / 2;
  p[0] = q[0] = 65536;
  p[1] = -c[0];
  q[1] = -c[1];
  for (j = 1; j < d2; j++) {
    int64_t ft = c[2 * j];
    p[j + 1] = 2 * p[j - 1] - ((ft * p[j] + 32768) >> 16);
    for (k = j; k >= 2; k--) {
      p[k] += p[k - 2] - ((ft * p[k - 1] + 32768) >> 16);
    }
    p[1] -= ft;
    ft = c[2 * j + 1];
    q[j + 1] = 2 * q[j - 1] - ((ft * q[j] + 32768) >> 16);
    for (k = j; k >= 2; k--) {
      q[k] += q[k - 2] - ((ft * q[k - 1] + 32768) >> 16);
    }
    q[1] -= ft;
  }
  for (k = 0; k < d2; k++) {
    int64_t pv = p[k + 1] + p[k], qv = q[k + 1] - q[k];
    int64_t lo = -qv - pv, hi = qv - pv;
    a[k] = cats_native_opus_silk_saturate32(lo);
    a[order - k - 1] = cats_native_opus_silk_saturate32(hi);
  }
  /* Numerical stability: bounded LPC coefficients and a mild bandwidth
   * expander when the LPC sum risks a non-stable predictor. */
  for (j = 0; j < 20; j++) {
    int64_t sum = 0;
    int maxabs = 0;
    for (k = 0; k < order; k++) {
      int32_t v = a[k];
      int32_t av = v == INT32_MIN ? INT32_MAX : v < 0 ? -v : v;
      if (av > maxabs)maxabs = av;
      sum += ((int64_t)v >> 5);
    }
    if (maxabs <= (INT32_C(32767) << 5) && sum < 4096)break;
    for (k = 0; k < order; k++)a[k] = (int32_t)(((int64_t)a[k] * 64512) >> 16);
  }
  for (k = 0; k < order; k++) {
    int32_t v = cats_native_opus_silk_rshift_round(a[k], 5);
    a_q12[k] = cats_native_opus_silk_sat16(v);
  }
  for (; k < 16; k++)a_q12[k] = 0;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_SILK_LPC_H_P1 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_OPUS_SILK_SINGLE_H_P2
#define CATS_NATIVE_OPUS_SILK_SINGLE_H_P2

/* SILK mono PCM synthesis, including voiced 5-tap long-term prediction.
 * Reference: RFC 6716, Filmcraft crates/opus/src/silk/mod.rs decode_core.
 * This is intentionally for independent, one-frame, mono 10/20ms packets.
 * Unsupported LBRR, stereo, packed multi-frame packets return errors.
 */
typedef struct {
  unsigned fs_khz;
  uint32_t last_range;
  unsigned last_gain_index;
  unsigned first_frame;
  uint32_t last_gain_q16;
  unsigned last_pitch_lag;
  int32_t nlsf_q15[16];
  int32_t lpc_state_q14[16];
  int16_t pcm_history[320]; /* Most recent 20ms, oldest first */
  /* v139: PLC uses previous decoded LPC coefficients and voiced pitch history. */
  int16_t plc_lpc_q12[16];
  uint32_t plc_rand, loss_count;
  unsigned plc_voiced;
} cats_native_opus_silk_mono_state;

static inline int cats_native_opus_silk_mono_init(cats_native_opus_silk_mono_state *s, unsigned fs_khz)
{
  if (!s || (fs_khz != 8 && fs_khz != 12 && fs_khz != 16))return -1;
  memset(s, 0, sizeof(*s));
  s->fs_khz = fs_khz;
  s->last_gain_index = 10;
  s->last_gain_q16 = 65536;
  s->last_pitch_lag = 100;
  s->first_frame = 1;
  s->plc_rand = 22222u;
  return 0;
}

/* Fixed-point gain inverse and gain ratio (Q31 and Q16). Rounding is
 * conservative; normative SILK uses an approximate reciprocal. */
static inline int32_t cats_native_opus_silk_gain_inv_q31(uint32_t gain)
{
  uint64_t x;
  if (!gain)return 0;
  x = (UINT64_C(1) << 47) / gain;
  return x > (uint64_t)INT32_MAX ? INT32_MAX : (int32_t)x;
}

static inline int32_t cats_native_opus_silk_gain_ratio_q16(uint32_t prior, uint32_t now)
{
  uint64_t v;
  if (!now)return 0;
  v = ((uint64_t)prior << 16) / now;
  return v > (uint64_t)INT32_MAX ? INT32_MAX : (int32_t)v;
}

/* SILK predictor Q12 analysis residual. The initial filter order positions
 * of each analyzed window are zero by specification. */
static inline void cats_native_opus_silk_analyse_history(int16_t *dst,
    const int16_t *src, size_t len, const int16_t *a, unsigned order)
{
  size_t i, j;
  for (i = 0; i < len; i++) {
    int64_t acc = 0, v;
    if (i < order) {
      dst[i] = 0;
      continue;
    }
    for (j = 0; j < order; j++)acc += (int64_t)src[i - 1 - j] * a[j];
    v = ((int64_t)src[i] * 4096) - acc;
    dst[i] = cats_native_opus_silk_sat16(cats_native_opus_silk_rshift_round(
                                           cats_native_opus_silk_saturate32(v), 12));
  }
}

/* Voiced subframe with reference-compatible temporal filtering, without
 * mutating the state until the entire packet finishes successfully. */
static inline int cats_native_opus_silk_voiced_subframe(
  int32_t *ltp_q15, size_t len, size_t at, unsigned lag,
  const int16_t taps_q14[5], const int32_t *exc, size_t n, int32_t *res)
{
  size_t i, j;
  if (!ltp_q15 || !taps_q14 || !exc || !res || lag < 3 || at + n > len || n > 80)return -1;
  for (i = 0; i < n; i++) {
    int64_t pred = 2, r;
    size_t p;
    if (at + i + 2 < lag)return -1;
    p = at + i - lag + 2;
    for (j = 0; j < 5; j++) {
      if (p >= j) {
        int64_t v = (int64_t)ltp_q15[p - j] * taps_q14[j];
        pred += v >= 0 ? v >> 16 : -(((-v) +65535) >> 16);
      }
    }
    r = (int64_t)exc[i] + 2 * pred;
    if (r < INT32_MIN / 2 || r > INT32_MAX / 2)return -1;
    res[i] = (int32_t)r;
    ltp_q15[at + i] = (int32_t)(r * 2);
  }
  return 0;
}

/* Return >=0 number of PCM16 samples on success;
 * -1 malformed/unsupported (including LBRR). Fully transactional. */
static inline int cats_native_opus_silk_mono_synth_frame(cats_native_opus_silk_mono_state*s,
    const cats_native_opus_silk_indices*ix, const int16_t *pulses,
    uint32_t rng, int16_t*out, size_t cap)
{
  cats_native_opus_silk_mono_state st;
  cats_native_opus_silk_control c;
  int16_t pcm[320], a0[16], a1[16];
  int16_t hist_pcm[640], analysed[320];
  int32_t ltp_q15[640] = {0}, res[80];
  int32_t nlsf[16], interp[16], exc[320];
  size_t n, sub, mem;
  unsigned i, k, j;
  if (!s || !ix || !pulses || !out || (ix->subframes != 2 && ix->subframes != 4) ||
      (s->fs_khz != 8 && s->fs_khz != 12 && s->fs_khz != 16) ||
      ix->fs_khz != s->fs_khz || ix->order != (s->fs_khz == 16 ? 16u : 10u) ||
      ix->signal_type > 2 || ix->quant_offset > 1)return -1;
  n = (size_t)s->fs_khz * (ix->subframes == 2 ? 10u : 20u);
  sub = n / ix->subframes;
  mem = (size_t)s->fs_khz * 20u;
  if (cap < n || n > 320 || mem > 320 || sub > 80)return -1;
  st = *s;
  if (cats_native_opus_silk_indices_to_control(ix, st.last_gain_index, &c) ||
      cats_native_opus_silk_decode_nlsf(ix->nlsf_indices, ix->order, nlsf) ||
      cats_native_opus_silk_nlsf_to_lpc(nlsf, ix->order, a1) ||
      cats_native_opus_silk_excitation(pulses, n, ix->signal_type, ix->quant_offset, ix->seed, exc))return -1;
  memcpy(interp, nlsf, sizeof(interp));
  if (!st.first_frame && ix->nlsf_interp_q2 < 4 && ix->subframes == 4) {
    for (i = 0; i < ix->order; i++)interp[i] = st.nlsf_q15[i] + (
          (int32_t)ix->nlsf_interp_q2 * (nlsf[i] - st.nlsf_q15[i]) >> 2);
    if (cats_native_opus_silk_nlsf_to_lpc(interp, ix->order, a0))return -1;
  } else memcpy(a0, a1, sizeof(a0));
  memcpy(hist_pcm, st.pcm_history, mem * sizeof(int16_t));
  for (k = 0; k < ix->subframes; k++) {
    const int16_t *coef = k < (ix->subframes / 2) ? a0 : a1;
    int32_t ratio = cats_native_opus_silk_gain_ratio_q16(st.last_gain_q16, c.gain_q16[k]);
    const int32_t *sub_res = exc + k * sub;
    if (!ratio)return -1;
    if (ratio != 65536) {
      for (j = 0; j < 16; j++)st.lpc_state_q14[j] = cats_native_opus_silk_qmul(st.lpc_state_q14[j], ratio, 16);
    }
    if (ix->signal_type == 2) {
      unsigned lag = c.pitch_lag[k];
      if (!lag || lag > mem)return -1;
      if (k == 0 || (k == 2 && ix->nlsf_interp_q2 < 4 && ix->subframes == 4)) {
        size_t start = mem > lag + ix->order + 2 ? mem - lag - ix->order - 2 : 0;
        size_t source = start + k * sub;
        int32_t inv = cats_native_opus_silk_gain_inv_q31(c.gain_q16[k]);
        if (k == 0) {
          int64_t tmp = ((int64_t)inv * c.ltp_scale_q14 >> 16) * 4;
          inv = cats_native_opus_silk_saturate32(tmp);
        }
        if (source + mem - start > mem + n)return -1;
        cats_native_opus_silk_analyse_history(analysed + start, hist_pcm + source, mem - start, coef, ix->order);
        for (i = 0; i < (size_t)lag + 2 && i < mem; i++) {
          int16_t v = analysed[mem - i - 1];
          ltp_q15[mem + k * sub - i - 1] = cats_native_opus_silk_qmul(inv, v, 16);
        }
      } else if (ratio != 65536) {
        for (i = 0; i < (size_t)lag + 2 && i < mem + k * sub; i++) {
          size_t p = mem + k * sub - i - 1;
          ltp_q15[p] = cats_native_opus_silk_qmul(ltp_q15[p], ratio, 16);
        }
      }
      if (cats_native_opus_silk_voiced_subframe(ltp_q15, 640, mem + k * sub, lag,
          c.ltp_taps_q14[k], exc + k * sub, sub, res))return -1;
      sub_res = res;
    }
    if (cats_native_opus_silk_lpc_synthesize(st.lpc_state_q14, coef, ix->order,
        c.gain_q16[k], sub_res, sub, pcm + k * sub))return -1;
    /* For NLSF interpolation, second-half history is referenced by pitch. */
    memcpy(hist_pcm + mem + k * sub, pcm + k * sub, sub * sizeof(int16_t));
    st.last_gain_q16 = c.gain_q16[k];
  }
  memmove(st.pcm_history, hist_pcm + n, mem * sizeof(int16_t));
  memcpy(st.nlsf_q15, nlsf, sizeof(nlsf));
  st.first_frame = 0;
  memcpy(st.plc_lpc_q12, a1, sizeof(st.plc_lpc_q12));
  st.plc_voiced = ix->signal_type == 2;
  st.loss_count = 0;
  st.last_gain_index = c.last_gain_index;
  st.last_range = rng;
  if (ix->signal_type == 2)st.last_pitch_lag = c.pitch_lag[ix->subframes - 1];
  memcpy(out, pcm, n * sizeof(int16_t));
  *s = st;
  return (int)n;
}

/* RFC 6716 LBRR: redundancy is entropy-coded ahead of the normal packet.
 * Skip (do NOT output) the previous packet's correction data, so the normal
 * audio remains decodable without implementing packet loss concealment. */
static const uint8_t cats_native_silk_lbrr_2_pdf[3] = {53, 53, 150};

static const uint8_t cats_native_silk_lbrr_3_pdf[7] = {41, 20, 29, 41, 15, 28, 82};

static inline int cats_native_opus_silk_lbrr_mask(cats_native_opus_range*d, unsigned nf,
    unsigned have_lbrr, unsigned *mask)
{
  unsigned sym;
  if (!d || !mask || nf < 1 || nf > 3)return -1;
  if (!have_lbrr) {
    *mask = 0;
    return 0;
  }
  if (nf == 1) {
    *mask = 1;
    return 0;
  }
  sym = cats_native_opus_silk_param_symbol(d, nf == 2 ? cats_native_silk_lbrr_2_pdf : cats_native_silk_lbrr_3_pdf,
        nf == 2 ? 3 : 7);
  if (!cats_native_opus_range_ok(d))return -1;
  *mask = sym + 1;
  return 0;
}

static inline int cats_native_opus_silk_skip_lbrr_one(cats_native_opus_range*d,
    unsigned fs_khz, unsigned frame_ms, unsigned cond,
    unsigned *prev_sig, int*prev_lag)
{
  cats_native_opus_silk_indices ix;
  int16_t pulses[320];
  if (!prev_sig || !prev_lag ||
      cats_native_opus_silk_read_indices(d, fs_khz, frame_ms, 1, cond,
                                         *prev_sig, *prev_lag, &ix) ||
      cats_native_opus_silk_decode_pulses(d, ix.signal_type, ix.quant_offset,
                                          fs_khz * frame_ms, pulses, 320))return -1;
  *prev_sig = ix.signal_type;
  if (ix.signal_type == 2) * prev_lag = ix.lag_index;
  return cats_native_opus_range_ok(d) ? 0 : -1;
}

/* An SILK Opus packet may encode 1, 2 or 3 successive 20-ms frames.
 * Packet-header VAD flags and LBRR flag precede the coded frames in a
 * SINGLE shared range-coded payload. The second/third frames use dependent
 * gain and conditional pitch indexing. No state/output mutation on failure.
 * LBRR data is decoded and discarded before normal stream decoding;
 * it is not output as reconstructed frames. */
static inline int cats_native_opus_silk_mono_decode_packet_pcm(cats_native_opus_silk_mono_state*s,
    const uint8_t *payload, size_t bytes, unsigned packet_ms,
    int16_t*out, size_t cap)
{
  cats_native_opus_silk_mono_state st;
  cats_native_opus_range d;
  cats_native_opus_silk_indices ix;
  int16_t pulses[320], pcm[960];
  unsigned flags[3] = {0}, nf, frame_ms, prev_sig = 0, i, lbrr, lbrr_mask = 0;
  unsigned lbrr_prev_sig = 0;
  int lbrr_prev_lag = 0;
  int prev_lag = 0;
  size_t per, total;
  if (!s || !payload || !out || (packet_ms != 10 && packet_ms != 20 &&
                                 packet_ms != 40 && packet_ms != 60) || bytes < 2 || bytes > 1275 ||
      (s->fs_khz != 8 && s->fs_khz != 12 && s->fs_khz != 16))return -1;
  nf = packet_ms >= 40 ? packet_ms / 20 : 1;
  frame_ms = packet_ms >= 40 ? 20 : packet_ms;
  per = (size_t)s->fs_khz * frame_ms;
  total = per * nf;
  if (cap < total || total > 960 || cats_native_opus_range_init(&d, payload, bytes))return -1;
  for (i = 0; i < nf; i++)flags[i] = (unsigned)cats_native_opus_range_bit_logp(&d, 1);
  lbrr = (unsigned)cats_native_opus_range_bit_logp(&d, 1);
  if (d.error || cats_native_opus_silk_lbrr_mask(&d, nf, lbrr, &lbrr_mask))return -1;
  for (i = 0; i < nf; i++)if (lbrr_mask & (1u << i)) {
      if (cats_native_opus_silk_skip_lbrr_one(&d, s->fs_khz, frame_ms,
                                              i != 0 && (lbrr_mask & (1u << (i - 1))) != 0, &lbrr_prev_sig, &lbrr_prev_lag))return -1;
    }
  st = *s;
  for (i = 0; i < nf; i++) {
    if (cats_native_opus_silk_read_indices(&d, st.fs_khz, frame_ms, flags[i], i != 0,
                                           prev_sig, prev_lag, &ix) ||
        cats_native_opus_silk_decode_pulses(&d, ix.signal_type, ix.quant_offset,
                                            (unsigned)per, pulses, 320) || !cats_native_opus_range_ok(&d))return -1;
    prev_sig = ix.signal_type;
    if (ix.signal_type == 2)prev_lag = ix.lag_index;
    if (cats_native_opus_silk_mono_synth_frame(&st, &ix, pulses, d.rng,
        pcm + i * per, per) < 0)return -1;
  }
  memcpy(out, pcm, total * sizeof(int16_t));
  *s = st;
  return (int)total;
}
#endif /* CATS_NATIVE_OPUS_SILK_SINGLE_H_P2 */

#ifndef CATS_NATIVE_OPUS_SILK_SINGLE_H_P3
#define CATS_NATIVE_OPUS_SILK_SINGLE_H_P3


#endif /* CATS_NATIVE_OPUS_SILK_SINGLE_H_P3 */

#ifndef CATS_NATIVE_OPUS_SILK_SINGLE_H_P4
#define CATS_NATIVE_OPUS_SILK_SINGLE_H_P4

/* SILK stereo predictive decorrelation (RFC 6716 section 4.2.8).
 * This remains a SILK-only path. Every range symbol is decoded natively.
 * The two independent LPC/LTP channel states are maintained across frames. */
static const uint8_t cats_native_silk_stereo_joint_pdf[25] = {
  7, 2, 1, 1, 1, 10, 24, 8, 1, 1, 3, 23, 92, 23, 3, 1, 1, 8, 24, 10, 1, 1, 1, 2, 7
};

static const uint8_t cats_native_silk_stereo_uniform3_pdf[3] = {85, 86, 85};

static const uint8_t cats_native_silk_stereo_uniform5_pdf[5] = {51, 51, 52, 51, 51};

static const uint8_t cats_native_silk_stereo_midonly_pdf[2] = {192, 64};

static const int16_t cats_native_silk_stereo_weights_q13[16] = {
  -13732, -10050, -8266, -7526, -6500, -5000, -2950, -820,
  820, 2950, 5000, 6500, 7526, 8266, 10050, 13732
};

typedef struct {
  cats_native_opus_silk_mono_state ch[2];
  int16_t s_mid[2], s_side[2];
  int32_t pred_prev[2];
  unsigned fs_khz, prev_middle_only;
  uint32_t last_range;
} cats_native_opus_silk_stereo_state;

static inline int cats_native_opus_silk_stereo_init(cats_native_opus_silk_stereo_state*s, unsigned fs_khz)
{
  if (!s || (fs_khz != 8 && fs_khz != 12 && fs_khz != 16))return -1;
  memset(s, 0, sizeof(*s));
  s->fs_khz = fs_khz;
  if (cats_native_opus_silk_mono_init(&s->ch[0], fs_khz) || cats_native_opus_silk_mono_init(&s->ch[1], fs_khz))return -1;
  return 0;
}

static inline int cats_native_opus_silk_stereo_read_predictor(cats_native_opus_range*d, int32_t pred[2])
{
  unsigned j0, j1, k, ix[2][3];
  int32_t v[2];
  if (!d || !pred)return -1;
  j0 = cats_native_opus_silk_param_symbol(d, cats_native_silk_stereo_joint_pdf, 25);
  ix[0][2] = j0 / 5;
  ix[1][2] = j0 % 5;
  for (k = 0; k < 2; k++) {
    ix[k][0] = cats_native_opus_silk_param_symbol(d, cats_native_silk_stereo_uniform3_pdf, 3) +3 * ix[k][2];
    ix[k][1] = cats_native_opus_silk_param_symbol(d, cats_native_silk_stereo_uniform5_pdf, 5);
    if (ix[k][0] >= 15)return -1;
    j1 = (unsigned)ix[k][0];
    v[k] = (int32_t)cats_native_silk_stereo_weights_q13[j1] + cats_native_opus_silk_qmul(
             (int32_t)cats_native_silk_stereo_weights_q13[j1 + 1] - cats_native_silk_stereo_weights_q13[j1], 6554, 16)
           * (int32_t)(2 * ix[k][1] + 1);
  }
  if (!cats_native_opus_range_ok(d))return -1;
  pred[0] = v[0] - v[1];
  pred[1] = v[1];
  return 0;
}

/* Mono-coded M and S to L/R, with 2-sample signal memory and 8ms smoothing.
 * Pre-delay in native synthesis is 1 sample; no resampler is applied here. */
static inline void cats_native_opus_silk_stereo_mix_frame(cats_native_opus_silk_stereo_state*st,
    const int16_t *mid, const int16_t *side, size_t n, const int32_t pred[2],
    int16_t *interleaved)
{
  int16_t x1[322], x2[322];
  int32_t p0 = st->pred_prev[0], p1 = st->pred_prev[1];
  int32_t denom = 65536 / (8 * (int32_t)st->fs_khz);
  int32_t d0 = cats_native_opus_silk_rshift_round(((int16_t)(pred[0] - p0)) * ((int16_t)denom), 16);
  int32_t d1 = cats_native_opus_silk_rshift_round(((int16_t)(pred[1] - p1)) * ((int16_t)denom), 16);
  size_t i;
  unsigned interp = 8 * st->fs_khz;
  x1[0] = st->s_mid[0];
  x1[1] = st->s_mid[1];
  x2[0] = st->s_side[0];
  x2[1] = st->s_side[1];
  memcpy(x1 + 2, mid, n * sizeof(int16_t));
  memcpy(x2 + 2, side, n * sizeof(int16_t));
  st->s_mid[0] = x1[n];
  st->s_mid[1] = x1[n + 1];
  st->s_side[0] = x2[n];
  st->s_side[1] = x2[n + 1];
  for (i = 0; i < n; i++) {
    int32_t value, a, b;
    int64_t sum, acc;
    if (i < interp) {
      p0 += d0;
      p1 += d1;
    } else if (i == interp) {
      p0 = pred[0];
      p1 = pred[1];
    }
    sum = ((int64_t)x1[i] + x1[i + 2] + 2 * (int64_t)x1[i + 1]) * 512;
    acc = (int64_t)x2[i + 1] * 256;
    acc += cats_native_opus_silk_qmul((int32_t)sum, p0, 16);
    acc += cats_native_opus_silk_qmul((int32_t)x1[i + 1] * 2048, p1, 16);
    value = cats_native_opus_silk_rshift_round(cats_native_opus_silk_saturate32(acc), 8);
    b = cats_native_opus_silk_sat16(value);
    a = x1[i + 1];
    interleaved[2 * i] = cats_native_opus_silk_sat16(a + b);
    interleaved[2 * i + 1] = cats_native_opus_silk_sat16(a - b);
  }
  st->pred_prev[0] = pred[0];
  st->pred_prev[1] = pred[1];
}

/* The SILK stereo payload contains all VAD/LBRR headers, then a shared
 * sequence of stereo predictor, middle-frame, side-frame entropy symbols.
 * Accept only mapping-family 0, two independent channels, 10/20/40/60ms.
 * No state or output mutation on parse/synthesis failure. */
static inline int cats_native_opus_silk_stereo_decode_packet_pcm(cats_native_opus_silk_stereo_state*s,
    const uint8_t*payload, size_t bytes, unsigned packet_ms, int16_t*out, size_t cap)
{
  cats_native_opus_silk_stereo_state st;
  cats_native_opus_range d;
  cats_native_opus_silk_indices ix;
  int16_t pulses[320], mid[320], side[320], pcm[1920];
  unsigned flags[2][3] = {{0}}, lbrr[2] = {0}, lbrr_mask[2] = {0}, nf, ms, i, ch, prev_sig[2] = {0};
  int lag[2] = {0};
  size_t per, total;
  if (!s || !payload || !out || (packet_ms != 10 && packet_ms != 20 && packet_ms != 40 && packet_ms != 60) ||
      bytes < 2 || bytes > 1275 || (s->fs_khz != 8 && s->fs_khz != 12 && s->fs_khz != 16))return -1;
  nf = packet_ms >= 40 ? packet_ms / 20 : 1;
  ms = packet_ms >= 40 ? 20 : packet_ms;
  per = s->fs_khz * ms;
  total = nf * per;
  if (total > 960 || cap < 2 * total || cats_native_opus_range_init(&d, payload, bytes))return -1;
  for (ch = 0; ch < 2; ch++) {
    for (i = 0; i < nf; i++)flags[ch][i] = (unsigned)cats_native_opus_range_bit_logp(&d, 1);
    lbrr[ch] = (unsigned)cats_native_opus_range_bit_logp(&d, 1);
  }
  if (d.error)return -1;
  for (ch = 0; ch < 2; ch++)if (cats_native_opus_silk_lbrr_mask(&d, nf, lbrr[ch], &lbrr_mask[ch]))return -1;
  {
    unsigned lbrr_sig[2] = {0};
    int lbrr_lag[2] = {0};
    for (i = 0; i < nf; i++) {
      if (lbrr_mask[0] & (1u << i)) {
        int32_t ignored[2];
        if (cats_native_opus_silk_stereo_read_predictor(&d, ignored))return -1;
        if (!(lbrr_mask[1] & (1u << i)))
          (void)cats_native_opus_silk_param_symbol(&d, cats_native_silk_stereo_midonly_pdf, 2);
      }
      for (ch = 0; ch < 2; ch++)if (lbrr_mask[ch] & (1u << i)) {
          if (cats_native_opus_silk_skip_lbrr_one(&d, s->fs_khz, ms,
                                                  i != 0 && (lbrr_mask[ch] & (1u << (i - 1))) != 0,
                                                  &lbrr_sig[ch], &lbrr_lag[ch]))return -1;
        }
    }
  }
  if (!cats_native_opus_range_ok(&d))return -1;
  st = *s;
  for (i = 0; i < nf; i++) {
    int32_t pred[2];
    unsigned middle_only, side_inactive = (flags[1][i] == 0);
    if (cats_native_opus_silk_stereo_read_predictor(&d, pred))return -1;
    middle_only = side_inactive ? (unsigned)cats_native_opus_silk_param_symbol(&d,
                  cats_native_silk_stereo_midonly_pdf, 2) : 0;
    if (!cats_native_opus_range_ok(&d))return -1;
    if (cats_native_opus_silk_read_indices(&d, st.fs_khz, ms, flags[0][i], i != 0,
                                           prev_sig[0], lag[0], &ix) ||
        cats_native_opus_silk_decode_pulses(&d, ix.signal_type, ix.quant_offset,
                                            (unsigned)per, pulses, 320))return -1;
    prev_sig[0] = ix.signal_type;
    if (ix.signal_type == 2)lag[0] = ix.lag_index;
    if (cats_native_opus_silk_mono_synth_frame(&st.ch[0], &ix, pulses, d.rng, mid, per) < 0)return -1;
    if (middle_only) {
      memset(side, 0, per * sizeof(*side));
    } else {
      unsigned conditional = i > 0 && !st.prev_middle_only;
      if (st.prev_middle_only) {
        /* Reset side predictors on transition back from middle-only. */
        if (cats_native_opus_silk_mono_init(&st.ch[1], st.fs_khz))return -1;
      }
      if (cats_native_opus_silk_read_indices(&d, st.fs_khz, ms, flags[1][i], conditional,
                                             prev_sig[1], lag[1], &ix) ||
          cats_native_opus_silk_decode_pulses(&d, ix.signal_type, ix.quant_offset,
                                              (unsigned)per, pulses, 320))return -1;
      prev_sig[1] = ix.signal_type;
      if (ix.signal_type == 2)lag[1] = ix.lag_index;
      if (cats_native_opus_silk_mono_synth_frame(&st.ch[1], &ix, pulses, d.rng, side, per) < 0)return -1;
    }
    cats_native_opus_silk_stereo_mix_frame(&st, mid, side, per, pred, pcm + i * per * 2);
    st.prev_middle_only = middle_only;
  }
  if (!cats_native_opus_range_ok(&d))return -1;
  st.last_range = d.rng;
  memcpy(out, pcm, 2 * total * sizeof(int16_t));
  *s = st;
  return (int)total;
}
#endif /* CATS_NATIVE_OPUS_SILK_SINGLE_H_P4 */

#ifndef CATS_NATIVE_OPUS_SILK_SINGLE_H_P5
#define CATS_NATIVE_OPUS_SILK_SINGLE_H_P5


#endif /* CATS_NATIVE_OPUS_SILK_SINGLE_H_P5 */

/* v139: stand-alone SILK packet-loss concealment (PLC), based on the
 * pitch-periodic repetition / LPC-shaped noise strategy used by Filmcraft
 * crates/opus/src/silk/mod.rs::Channel::conceal (MIT), RFC 6716 §4.2.11.
 * This is NOT in-band FEC and does not claim sample-exact libopus parity.
 * The prior 20-ms output history is used for 10/20/40/60-ms gaps.
 * Output and state are transactional for invalid arguments. No heap use.
 */
#include <math.h>

#ifndef CATS_NATIVE_OPUS_SILK_SINGLE_H_P6
#define CATS_NATIVE_OPUS_SILK_SINGLE_H_P6


#endif /* CATS_NATIVE_OPUS_SILK_SINGLE_H_P6 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P1
#define CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P1
#define CATS_NATIVE_SILK_RESAMPLE_TAPS 24
#endif /* CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P1 */

#ifndef CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P2
#define CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P2
#define CATS_NATIVE_SILK_RESAMPLE_MAX_CHANNELS 2
#endif /* CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P2 */

#ifndef CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P3
#define CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P3
/* row order: x3 (16k), x4 (12k), x6 (8k) */
static const int32_t cats_native_silk_resample_fir_q15[3][6][24] = {
  {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32768, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 8, -39, 110, -254, 526, -1024, 1974, -4097, 12384, 28045, -7456, 4261, -2805, 1905, -1280, 831, -512, 294, -154, 71, -26, 6, 0 },
    { 0, 9, -42, 121, -282, 590, -1174, 2351, -5337, 25812, 14616, -6217, 3886, -2657, 1844, -1256, 823, -511, 295, -155, 72, -26, 6, 0 }
  },
  {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32768, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 6, -31, 88, -203, 418, -810, 1548, -3156, 8905, 30251, -6434, 3574, -2327, 1572, -1052, 681, -419, 241, -126, 58, -21, 5, 0 },
    { 0, 10, -47, 133, -309, 642, -1264, 2480, -5361, 19448, 22021, -7806, 4684, -3146, 2161, -1462, 954, -590, 340, -179, 82, -30, 7, 0 },
    { 0, 7, -35, 101, -236, 497, -995, 2014, -4702, 28427, 10730, -4890, 3112, -2146, 1496, -1022, 671, -417, 241, -127, 59, -22, 5, 0 }
  },
  {
    { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32768, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { 0, 4, -21, 61, -140, 288, -555, 1053, -2112, 5618, 31804, -4832, 2602, -1674, 1124, -749, 484, -297, 170, -89, 41, -15, 3, 0 },
    { 0, 8, -39, 110, -254, 526, -1024, 1974, -4097, 12384, 28045, -7456, 4261, -2805, 1905, -1280, 831, -512, 294, -154, 71, -26, 6, 0 },
    { 0, 10, -47, 133, -309, 642, -1264, 2480, -5361, 19448, 22021, -7806, 4684, -3146, 2161, -1462, 954, -590, 340, -179, 82, -30, 7, 0 },
    { 0, 9, -42, 121, -282, 590, -1174, 2351, -5337, 25812, 14616, -6217, 3886, -2657, 1844, -1256, 823, -511, 295, -155, 72, -26, 6, 0 },
    { 0, 5, -25, 73, -172, 363, -730, 1496, -3605, 30513, 6910, -3340, 2161, -1502, 1052, -721, 474, -295, 171, -90, 42, -15, 3, 0 }
  }
};

typedef struct {
  int16_t history[2][CATS_NATIVE_SILK_RESAMPLE_TAPS];
  unsigned channels, input_rate, factor, table;
  unsigned phase_advance_taps; /* 0..8: optional FIR phase advance for SILK timing alignment */
} cats_native_silk_resample48;

static inline int cats_native_silk_resample48_init(cats_native_silk_resample48 *s, unsigned src_rate, unsigned channels)
{
  if (!s || !(src_rate == 8000 || src_rate == 12000 || src_rate == 16000) || (channels != 1 && channels != 2))return -1;
  memset(s, 0, sizeof(*s));
  s->channels = channels;
  s->input_rate = src_rate;
  s->factor = 48000 / src_rate;
  s->table = src_rate == 16000 ? 0 : src_rate == 12000 ? 1 : 2;
  return 0;
}

/* src_frames and dst_cap are frames (not interleaved sample values).
 * Atomic failure, output/state untouched if arguments invalid.
 * Aliasing src and dst is forbidden. */
static inline int cats_native_silk_resample48_process(cats_native_silk_resample48 *s,
    const int16_t *src, size_t src_frames, int16_t *dst, size_t dst_cap)
{
  size_t i;
  unsigned p, ch, t;
  if (!s || (!src && src_frames) || (!dst && src_frames) ||
      (s->channels != 1 && s->channels != 2) ||
      !(s->factor == 3 || s->factor == 4 || s->factor == 6) ||
      s->table > 2 || s->phase_advance_taps > 8u || src_frames > (size_t)INT_MAX / s->factor || dst_cap < src_frames * s->factor)return -1;
  for (i = 0; i < src_frames; i++) {
    for (ch = 0; ch < s->channels; ch++) {
      memmove(&s->history[ch][1], &s->history[ch][0],
              (CATS_NATIVE_SILK_RESAMPLE_TAPS - 1)*sizeof(int16_t));
      s->history[ch][0] = src[i * s->channels + ch];
    }
    for (p = 0; p < s->factor; p++) {
      const int32_t *q = cats_native_silk_resample_fir_q15[s->table][p];
      for (ch = 0; ch < s->channels; ch++) {
        int64_t acc = 0;
        int32_t sample;
        for (t = 0; t < CATS_NATIVE_SILK_RESAMPLE_TAPS; t++)
          acc += (int32_t)((t + s->phase_advance_taps < 24u) ? q[t + s->phase_advance_taps] : 0) * s->history[ch][t];
        sample = (int32_t)((acc + 16384) >> 15);
        if (sample > 32767)sample = 32767;
        if (sample < -32768)sample = -32768;
        dst[(i * s->factor + p)*s->channels + ch] = (int16_t)sample;
      }
    }
  }
  return (int)(src_frames * s->factor);
}
#endif /* CATS_NATIVE_OPUS_SILK_RESAMPLE_H_P3 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_silk_resample.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_SILK_OGG_NATIVE_H_P1
#define CATS_NATIVE_OPUS_SILK_OGG_NATIVE_H_P1
#define CATS_NATIVE_SO_INVALID (-1)
#define CATS_NATIVE_SO_UNSUPPORTED (-2)
#define CATS_NATIVE_SO_CAPACITY (-3)
#define CATS_NATIVE_SO_CORRUPT (-4)
typedef struct cats_native_so_decoder {
  cats_native_ogg_opus_timing timing;
  cats_native_opus_silk_mono_state mono;
  cats_native_opus_silk_stereo_state stereo;
  cats_native_silk_resample48 resample;
  int16_t delay[2][9]; /* per-channel alignment for 8/12/16-kHz SILK */
  unsigned channels, coded_channels, fs_khz, opened;
} cats_native_so_decoder;

static inline int cats_native_so_open(cats_native_so_decoder *d, const uint8_t *head, size_t bytes)
{
  cats_native_so_decoder next;
  if (!d || !head)return CATS_NATIVE_SO_INVALID;
  memset(&next, 0, sizeof(next));
  if (cats_native_ogg_opus_init(&next.timing, head, bytes))return CATS_NATIVE_SO_INVALID;
  if (next.timing.head.mapping_family || (next.timing.head.channels != 1u && next.timing.head.channels != 2u))return CATS_NATIVE_SO_UNSUPPORTED;
  next.channels = next.timing.head.channels;
  next.opened = 1;
  *d = next;
  return 0;
}

/* Output capacity and written are PCM frames (not interleaved values).
 * On failure decoder/output are unchanged and *written is zero.
 * A granule position of -1 means no page granule assigned to this packet.
 */
static inline int cats_native_so_packet(cats_native_so_decoder *d, const uint8_t *packet, size_t bytes,
                                        int64_t granule, int eos, int16_t *out, size_t capacity, unsigned *written)
{
  cats_native_so_decoder next;
  cats_native_ogg_opus_position pos;
  cats_native_opus_frame_views views;
  int16_t native[960 * 2], upsampled[5760 * 2];
  unsigned config, fs, frame_ms, native_frames, i, per;
  int got, expanded;
  if (written) * written = 0;
  if (!d || !d->opened || !packet || !bytes || !out || !written)return CATS_NATIVE_SO_INVALID;
  config = packet[0] >> 3;
  /* 0..11: SILK NB/MB/WB; 12..15 Hybrid; 16..31 CELT. */
  if (config >= 12u || cats_native_opus_split_packet(packet, bytes, &views))return CATS_NATIVE_SO_UNSUPPORTED;
  if (views.channels != 1u && views.channels != d->channels)return CATS_NATIVE_SO_UNSUPPORTED;
  fs = 8u+4u * (config / 4u);
  frame_ms = 10u; /* 10,20,40,60 ms are defined explicitly. */
  {
    static const unsigned duration[4] = {10, 20, 40, 60};
    frame_ms = duration[config & 3u];
  }
  next = *d;
  /* SILK may change NB/MB/WB, or the coded mono/stereo configuration,
   * at a packet boundary. Never reuse the LPC/LTP or resampler state from
   * another sampling rate/channel layout. Keep the Opus granule clock.
   * Decoder quality at the transition is restricted: PLC/crossfade is not
   * implemented, but correctly parses the new compressed frames. */
  if (next.fs_khz && (next.fs_khz != fs || next.coded_channels != views.channels)) {
    memset(&next.mono, 0, sizeof(next.mono));
    memset(&next.stereo, 0, sizeof(next.stereo));
    memset(&next.resample, 0, sizeof(next.resample));
    memset(next.delay, 0, sizeof(next.delay));
    next.fs_khz = 0u;
    next.coded_channels = 0u;
  }
  if (!next.fs_khz) {
    if (views.channels == 1u) {
      if (cats_native_opus_silk_mono_init(&next.mono, fs))return CATS_NATIVE_SO_INVALID;
    } else if (cats_native_opus_silk_stereo_init(&next.stereo, fs))return CATS_NATIVE_SO_INVALID;
    if (cats_native_silk_resample48_init(&next.resample, fs * 1000u, views.channels))return CATS_NATIVE_SO_INVALID;
    /* Band-/channel-specific FIR group-delay correction (48kHz output). */
    if (fs == 8u)next.resample.phase_advance_taps = views.channels == 2u ? 7u : 5u;
    if (fs == 12u)next.resample.phase_advance_taps = views.channels == 2u ? 3u : 2u;
    next.coded_channels = views.channels;
    next.fs_khz = fs;
  }
  if (cats_native_ogg_opus_step(&next.timing, packet, bytes, granule, eos, &pos))return CATS_NATIVE_SO_CORRUPT;
  if (pos.duration != (uint32_t)frame_ms * 48u * views.count || pos.play_samples > capacity)return CATS_NATIVE_SO_CAPACITY;
  native_frames = fs * frame_ms;
  per = frame_ms * 48u;
  for (i = 0; i < views.count; i++) {
    if (next.coded_channels == 1u)
      got = cats_native_opus_silk_mono_decode_packet_pcm(&next.mono, views.frame[i].data, views.frame[i].bytes, frame_ms, native, native_frames);
    else got = cats_native_opus_silk_stereo_decode_packet_pcm(&next.stereo, views.frame[i].data, views.frame[i].bytes, frame_ms, native, native_frames * 2u);
    if (got < 0 || (unsigned)got != native_frames)return CATS_NATIVE_SO_CORRUPT;
    expanded = cats_native_silk_resample48_process(&next.resample, native, native_frames, upsampled + (size_t)i * per * next.coded_channels, 5760u-i * per);
    if (expanded < 0 || (unsigned)expanded != per)return CATS_NATIVE_SO_CORRUPT;
  }
  if (pos.skip_front + pos.play_samples > pos.duration)return CATS_NATIVE_SO_CORRUPT;
  if (pos.play_samples) {
    unsigned j, k;
    for (j = 0; j < pos.play_samples; j++) {
      unsigned ch;
      for (ch = 0; ch < next.channels; ch++) {
        /* Stereo SILK synthesis has a different inherent sample alignment. */
        unsigned delay_index = next.fs_khz == 16u ? (next.coded_channels == 2u ? 6u : 0u) :
                               next.fs_khz == 12u ? (next.coded_channels == 2u ? 5u : 1u) : 3u;
        out[(size_t)j * next.channels + ch] = next.delay[ch][delay_index];
        for (k = 0; k < 8; k++)next.delay[ch][k] = next.delay[ch][k + 1];
        next.delay[ch][8] = upsampled[((size_t)pos.skip_front + j) * next.coded_channels + (next.coded_channels == 1u ? 0u : ch)];
      }
    }
  }
  *written = (unsigned)pos.play_samples;
  *d = next;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_SILK_OGG_NATIVE_H_P1 */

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

#ifndef CATS_NATIVE_OPUS_AUDIO_H_P2
#define CATS_NATIVE_OPUS_AUDIO_H_P2
#define CATS_NATIVE_OPUS_AUDIO_CELT_MONO_10MS 1u /* experimental, explicit opt-in */
#define CATS_NATIVE_OPUS_AUDIO_CELT_MONO_20MS 2u /* experimental, explicit opt-in */
#define CATS_NATIVE_OPUS_AUDIO_CELT_STEREO_20MS 4u /* experimental, opt-in */
#define CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES 5760u
#define CATS_NATIVE_OPUS_AUDIO_OK 0
#define CATS_NATIVE_OPUS_AUDIO_INVALID (-1)
#define CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED (-2)
#define CATS_NATIVE_OPUS_AUDIO_CAPACITY (-3)
typedef struct {
  cats_native_opus_silk_mono_state silk_mono;
  cats_native_opus_silk_stereo_state silk_stereo;
  cats_native_silk_resample48 resampler;
  cats_native_opus_celt_mono_state celt;
  cats_native_opus_celt_stereo_state celt_stereo; /* v195: unified 2.5/5/10ms stereo CELT */
  unsigned channels, coded_channels, fs_khz, frame_ms, mode;
  unsigned experimental_flags; /* CELT duration flags, never enabled implicitly */
  unsigned webm_8khz_phase_fix; /* opt-in; preserve legacy Ogg resampling */
} cats_native_opus_audio;

/* channels is the decoder OUTPUT channel count (OpusHead family 0: 1/2).
 * Stereo output retains independent synthesis histories across coding changes.
 */
static inline int cats_native_opus_audio_init(cats_native_opus_audio *d, unsigned channels)
{
  if (!d || (channels != 1 && channels != 2))return CATS_NATIVE_OPUS_AUDIO_INVALID;
  memset(d, 0, sizeof(*d));
  d->channels = channels;
  /* The CELT decoder now matches libopus 1.6 (SNR > 100 dB, 2.5-20 ms, mono/stereo), so all durations are on. */
  d->experimental_flags = CATS_NATIVE_OPUS_AUDIO_CELT_MONO_10MS | CATS_NATIVE_OPUS_AUDIO_CELT_MONO_20MS |
                          CATS_NATIVE_OPUS_AUDIO_CELT_STEREO_20MS;
  cats_native_opus_celt_mono_init(&d->celt);
  cats_native_opus_celt_stereo_init(&d->celt_stereo);
  return 0;
}

static inline int cats_native_opus_audio_mono_frame(cats_native_opus_celt_mono_state *state,
    unsigned cfg, unsigned flags, const uint8_t *p, size_t n, float *mono, size_t *actual)
{
  int rc;
  if ((cfg & 3u) == 3u) {
    if (!(flags & CATS_NATIVE_OPUS_AUDIO_CELT_MONO_20MS))return CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED;
    rc = cats_native_opus_celt_mono_decode_packet_20ms(state, p, n, mono, CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES, actual);
  } else if ((cfg & 3u) == 2u) {
    if (!(flags & CATS_NATIVE_OPUS_AUDIO_CELT_MONO_10MS))return CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED;
    rc = cats_native_opus_celt_mono_decode_packet_10ms(state, p, n, mono, CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES, actual);
  } else if (cfg & 1u)rc = cats_native_opus_celt_mono_decode_packet_5ms(state, p, n, mono, CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES, actual);
  else rc = cats_native_opus_celt_mono_decode_packet(state, p, n, mono, CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES, actual);
  return rc;
}

/* Accept one COMPLETE Opus packet (including the TOC byte).
 * out capacity is per-channel sample frames, not interleaved float count.
 * Maximum is 5760 frames (120 ms). On failure, reset state with init().
 */
static inline int cats_native_opus_audio_decode_packet(cats_native_opus_audio *d,
    const uint8_t *p, size_t n, float *out, size_t cap_frames, size_t *frames)
{
  unsigned cfg, mode;
  if (!d || !p || n < 2 || n > 61261u || !out || !frames || !d->channels)return CATS_NATIVE_OPUS_AUDIO_INVALID;
  cfg = (unsigned)p[0] >> 3;
  mode = cfg < 12u ? 1u : (cfg >= 16u && cfg < 32u ? 2u : 0u);
  if (!mode || (d->mode && d->mode != mode))return CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED;
  if (mode == 1) {
    cats_native_opus_frame_views v;
    int16_t native[CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES * 2u], up[CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES * 2u];
    unsigned ch = (p[0] & 4u) ? 2u : 1u;
    unsigned fs = cfg < 4u ? 8u : cfg < 8u ? 12u : 16u;
    unsigned ms = (cfg & 3u) == 0u ? 10u : (cfg & 3u) == 1u ? 20u : (cfg & 3u) == 2u ? 40u : 60u;
    size_t written = 0;
    unsigned k;
    int count;
    if (cats_native_opus_split_packet(p, n, &v) || v.channels != ch || ch > d->channels)return CATS_NATIVE_OPUS_AUDIO_INVALID;
    if ((size_t)v.samples_per_frame * v.count > cap_frames)return CATS_NATIVE_OPUS_AUDIO_CAPACITY;
    if (!d->fs_khz) {
      d->fs_khz = fs;
      d->frame_ms = ms;
      d->coded_channels = ch;
      if ((ch == 1u ? cats_native_opus_silk_mono_init(&d->silk_mono, fs) :
           cats_native_opus_silk_stereo_init(&d->silk_stereo, fs)) ||
          cats_native_silk_resample48_init(&d->resampler, fs * 1000u, ch))return CATS_NATIVE_OPUS_AUDIO_INVALID;
      if (d->webm_8khz_phase_fix && fs == 8u)d->resampler.phase_advance_taps = 4u;
    } else if (d->fs_khz != fs || d->frame_ms != ms || d->coded_channels != ch)return CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED;
    for (k = 0; k < v.count; k++) {
      size_t capacity = CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES - written;
      int16_t *dst = native + written * ch;
      count = ch == 1 ? cats_native_opus_silk_mono_decode_packet_pcm(&d->silk_mono,
              v.frame[k].data, v.frame[k].bytes, ms, dst, capacity) :
              cats_native_opus_silk_stereo_decode_packet_pcm(&d->silk_stereo,
                v.frame[k].data, v.frame[k].bytes, ms, dst, capacity * ch);
      if (count < 0 || written + (size_t)count > CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES)return CATS_NATIVE_OPUS_AUDIO_INVALID;
      written += (size_t)count;
    }
    count = cats_native_silk_resample48_process(&d->resampler, native, written, up, CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES);
    if (count < 0)return CATS_NATIVE_OPUS_AUDIO_INVALID;
    *frames = (size_t)count;
    for (k = 0; k < (unsigned)count; k++) {
      unsigned c;
      for (c = 0; c < d->channels; c++) {
        int16_t s = up[(size_t)k * ch + (ch == 1u ? 0u : c)];
        out[(size_t)k * d->channels + c] = (float)s * (1.f / 32768.f);
      }
    }
  } else {
    float mono[CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES];
    size_t actual = 0;
    int rc;
    size_t k;
    if (p[0] & 4u) {
      /* Stereo CELT decoder has its own coupled mid/side energy/PVQ state.
       * Reuse that implementation instead of incorrectly duplicating mono.
       * This is a quality-limited path, not an unrestricted Opus decoder. */
      cats_native_opus_celt_stereo_state next;
      float stereo[CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES * 2u];
      if (d->channels != 2u || ((cfg & 3u) == 3u &&
                                !(d->experimental_flags & CATS_NATIVE_OPUS_AUDIO_CELT_STEREO_20MS)))return CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED;
      next = d->celt_stereo;
      if ((cfg & 3u) == 0u)rc = cats_native_opus_celt_stereo_decode_packet(&next, p, n, stereo,
                                  CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES * 2u, &actual);
      else if ((cfg & 3u) == 1u)rc = cats_native_opus_celt_stereo_decode_packet_5ms(&next, p, n, stereo,
                                       CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES * 2u, &actual);
      else if ((cfg & 3u) == 2u)rc = cats_native_opus_celt_stereo_decode_packet_10ms(&next, p, n, stereo,
                                       CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES * 2u, &actual);
      else rc = cats_native_opus_celt_stereo_decode_packet_20ms(&next, p, n, stereo,
                  CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES * 2u, &actual);
      if (rc)return rc == -3 ? CATS_NATIVE_OPUS_AUDIO_CAPACITY : rc == -2 ? CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED : CATS_NATIVE_OPUS_AUDIO_INVALID;
      if (actual > cap_frames)return CATS_NATIVE_OPUS_AUDIO_CAPACITY;
      memcpy(out, stereo, 2u * actual * sizeof(float));
      d->celt_stereo = next;
      d->coded_channels = 2;
      *frames = actual;
      d->mode = mode;
      return CATS_NATIVE_OPUS_AUDIO_OK;
    }
    /* CELT may switch coding channels within a stereo stream. The mono
     * predictor starts from the larger band energy, while the overlap,
     * comb filter and de-emphasis histories remain channel-specific. */
    if (d->channels == 2 && d->coded_channels == 2) {
      cats_native_opus_celt_mono_state left = d->celt_stereo.ch[0];
      cats_native_opus_celt_mono_state right = d->celt_stereo.ch[1];
      float other[CATS_NATIVE_OPUS_AUDIO_MAX_FRAMES];
      size_t nr = 0;
      for (k = 0; k < 21; ++k) {
        float peak = fmaxf(d->celt_stereo.energy[k], d->celt_stereo.energy[21+k]);
        left.energy[21+k] = right.energy[21+k] = left.energy[k] = right.energy[k] = peak;
        right.prev_log_energy[k] = left.prev_log_energy[k];
        right.prev2_log_energy[k] = left.prev2_log_energy[k];
      }
      rc = cats_native_opus_audio_mono_frame(&left, cfg, d->experimental_flags, p, n, mono, &actual);
      if (rc)return rc;
      if (actual > cap_frames)return CATS_NATIVE_OPUS_AUDIO_CAPACITY;
      rc = cats_native_opus_audio_mono_frame(&right, cfg, d->experimental_flags, p, n, other, &nr);
      if (rc || nr != actual)return rc ? rc : CATS_NATIVE_OPUS_AUDIO_INVALID;
      for (k = 0; k < actual; ++k) {
        out[2*k] = mono[k];
        out[2*k+1] = other[k];
      }
      d->celt_stereo.ch[0] = left;
      d->celt_stereo.ch[1] = right;
    } else {
      rc = cats_native_opus_audio_mono_frame(&d->celt, cfg, d->experimental_flags, p, n, mono, &actual);
      if (rc)return rc;
      if (actual > cap_frames)return CATS_NATIVE_OPUS_AUDIO_CAPACITY;
      for (k = 0; k < actual; k++) {
        unsigned ch;
        for (ch = 0; ch < d->channels; ch++)out[k * d->channels + ch] = mono[k];
      }
      if (d->channels == 2) d->celt_stereo.ch[0] = d->celt_stereo.ch[1] = d->celt;
    }
    if (d->channels == 2) {
      cats_native_opus_celt_mono_state *left = &d->celt_stereo.ch[0];
      for (k = 0; k < 21; ++k) {
        d->celt_stereo.energy[k] = d->celt_stereo.energy[21+k] = left->energy[k];
        left->prev_log_energy[21+k] = left->prev_log_energy[k];
        left->prev2_log_energy[21+k] = left->prev2_log_energy[k];
      }
    }
    *frames = actual;
  }
  d->mode = mode;
  return CATS_NATIVE_OPUS_AUDIO_OK;
}
#endif /* CATS_NATIVE_OPUS_AUDIO_H_P2 */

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

#ifndef CATS_NATIVE_OPUS_PCM_NATIVE_H_P1
#define CATS_NATIVE_OPUS_PCM_NATIVE_H_P1
#define CATS_NATIVE_OPUS_PN_OK 0
#define CATS_NATIVE_OPUS_PN_INVALID (-1)
#define CATS_NATIVE_OPUS_PN_UNSUPPORTED (-2)
#define CATS_NATIVE_OPUS_PN_CAPACITY (-3)
#define CATS_NATIVE_OPUS_PN_CORRUPT (-4)
#define CATS_NATIVE_OPUS_PN_CELT_5MS 1u /* experimental, limited-fidelity decoder */
#define CATS_NATIVE_OPUS_PN_CELT_STEREO_10MS 2u /* restricted, opt-in CELT stereo */
#define CATS_NATIVE_OPUS_PN_CELT_MONO_10MS 4u /* experimental CELT mono */
#define CATS_NATIVE_OPUS_PN_CELT_MONO_20MS 8u /* experimental CELT mono */
#define CATS_NATIVE_OPUS_PN_SILK_CELT_SWITCH 16u
#define CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS 32u /* experimental, restricted low-rate */ /* experimental packet-boundary mode switching */
typedef struct cats_native_opus_pcm_native {
  cats_native_ogg_opus_timing timing;
  cats_native_so_decoder silk;
  cats_native_opus_audio celt;
  unsigned channels, mode, flags, opened;
  float gain;
} cats_native_opus_pcm_native;

/* Do not modify a live decoder on invalid new headers. */
static inline int cats_native_opus_pn_open(cats_native_opus_pcm_native *d, const uint8_t *head,
    size_t n, unsigned flags)
{
  cats_native_opus_pcm_native next;
  if (!d || !head || (flags & ~(CATS_NATIVE_OPUS_PN_CELT_5MS | CATS_NATIVE_OPUS_PN_CELT_STEREO_10MS | CATS_NATIVE_OPUS_PN_CELT_MONO_10MS | CATS_NATIVE_OPUS_PN_CELT_MONO_20MS | CATS_NATIVE_OPUS_PN_SILK_CELT_SWITCH | CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS)))return CATS_NATIVE_OPUS_PN_INVALID;
  memset(&next, 0, sizeof(next));
  if (cats_native_ogg_opus_init(&next.timing, head, n))return CATS_NATIVE_OPUS_PN_INVALID;
  if (next.timing.head.mapping_family != 0u ||
      (next.timing.head.channels != 1u && next.timing.head.channels != 2u))
    return CATS_NATIVE_OPUS_PN_UNSUPPORTED;
  next.channels = next.timing.head.channels;
  if (cats_native_so_open(&next.silk, head, n) || cats_native_opus_audio_init(&next.celt, next.channels))
    return CATS_NATIVE_OPUS_PN_INVALID;
  next.gain = powf(10.f, (float)next.timing.head.gain_q8 / (20.f * 256.f));
  if (!isfinite(next.gain))return CATS_NATIVE_OPUS_PN_INVALID;
  next.celt.experimental_flags = ((flags & CATS_NATIVE_OPUS_PN_CELT_MONO_10MS) ? CATS_NATIVE_OPUS_AUDIO_CELT_MONO_10MS : 0u) |
                                 ((flags & CATS_NATIVE_OPUS_PN_CELT_MONO_20MS) ? CATS_NATIVE_OPUS_AUDIO_CELT_MONO_20MS : 0u) |
                                 ((flags & CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS) ? CATS_NATIVE_OPUS_AUDIO_CELT_STEREO_20MS : 0u);
  next.flags = flags;
  next.opened = 1u;
  *d = next;
  return 0;
}

/* out_capacity = float samples (frames * output channels), not bytes.
 * Input is ONE COMPLETE Opus packet, not a whole Ogg page. Pass granule=-1
 * for packets not at page boundary, and eos=1 only for the EOS packet.
 * On error, decoder/output are unchanged and *written is zero.
 */
static inline int cats_native_opus_pn_packet(cats_native_opus_pcm_native *d,
    const uint8_t *packet, size_t bytes, int64_t granule, int eos,
    float *out, size_t out_capacity, unsigned *written)
{
  cats_native_opus_pcm_native next;
  float pcm[5760u * 2u];
  int16_t s16[5760u * 2u];
  cats_native_ogg_opus_position pos;
  size_t decoded = 0, count, i;
  unsigned mode, cfg, ms;
  int rc;
  if (written) * written = 0;
  if (!d || !d->opened || !packet || bytes < 2u || !out || !written ||
      out_capacity < d->channels)return CATS_NATIVE_OPUS_PN_INVALID;
  cfg = (unsigned)packet[0] >> 3u;
  mode = cfg < 12u ? 1u : (cfg >= 16u ? 2u : 0u);
  if (!mode || (d->mode && mode != d->mode &&
                !(d->flags & CATS_NATIVE_OPUS_PN_SILK_CELT_SWITCH)))return CATS_NATIVE_OPUS_PN_UNSUPPORTED;
  /* SILK backend applies pre-skip and end trimming itself. */
  if (mode == 1u) {
    unsigned nframes = 0;
    next = *d;
    if (d->mode == 2u) {
      /* Only the timing clock survives a transition from CELT to SILK.
       * Reset the stale SILK predictor and FIR state before decoding the next
       * independently packetized SILK frame. This is an experimental reset:
       * the full libopus decoder uses additional transition smoothing. */
      memset(&next.silk.mono, 0, sizeof(next.silk.mono));
      memset(&next.silk.stereo, 0, sizeof(next.silk.stereo));
      memset(&next.silk.resample, 0, sizeof(next.silk.resample));
      memset(next.silk.delay, 0, sizeof(next.silk.delay));
      next.silk.fs_khz = 0u;
      next.silk.coded_channels = 0u;
      next.silk.timing = next.timing;
    }
    rc = cats_native_so_packet(&next.silk, packet, bytes, granule, eos, s16, 5760u, &nframes);
    if (rc)return rc == CATS_NATIVE_SO_UNSUPPORTED ? CATS_NATIVE_OPUS_PN_UNSUPPORTED : CATS_NATIVE_OPUS_PN_CORRUPT;
    if ((size_t)nframes > out_capacity / d->channels)return CATS_NATIVE_OPUS_PN_CAPACITY;
    for (i = 0; i < (size_t)nframes * d->channels; i++)
      pcm[i] = (float)s16[i] * (next.gain / 32768.f);
    count = nframes;
    /* Keep the public and SILK clocks identical across successful packets. */
    next.timing = next.silk.timing;
  } else {
    unsigned duration, frame_count;
    if (cats_native_opus_packet_samples(packet, bytes, &duration, &frame_count))return CATS_NATIVE_OPUS_PN_INVALID;
    ms = (cfg & 3u) == 0u ? 25u : (cfg & 3u) == 1u ? 50u : (cfg & 3u) == 2u ? 100u : 200u;
    if (ms != 25u &&
        !(ms == 50u && (d->flags & CATS_NATIVE_OPUS_PN_CELT_5MS)) &&
        !(ms == 100u && d->channels == 2u && (packet[0] & 4u) &&
          (d->flags & CATS_NATIVE_OPUS_PN_CELT_STEREO_10MS)) &&
        !(ms == 100u && !(packet[0] & 4u) && (d->flags & CATS_NATIVE_OPUS_PN_CELT_MONO_10MS)) &&
        !(ms == 200u && !(packet[0] & 4u) && (d->flags & CATS_NATIVE_OPUS_PN_CELT_MONO_20MS)) &&
        !(ms == 200u && d->channels == 2u && (packet[0] & 4u) &&
          (d->flags & CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS)))
      return CATS_NATIVE_OPUS_PN_UNSUPPORTED;
    next = *d;
    if (d->mode == 1u) {
      /* Reset the transform overlap and range decode history at the transition.
       * Native CELT is only a restricted low-rate subset. */
      if (cats_native_opus_audio_init(&next.celt, d->channels))return CATS_NATIVE_OPUS_PN_INVALID;
      next.celt.experimental_flags = ((d->flags & CATS_NATIVE_OPUS_PN_CELT_MONO_10MS) ? CATS_NATIVE_OPUS_AUDIO_CELT_MONO_10MS : 0u) |
                                     ((d->flags & CATS_NATIVE_OPUS_PN_CELT_MONO_20MS) ? CATS_NATIVE_OPUS_AUDIO_CELT_MONO_20MS : 0u) |
                                     ((d->flags & CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS) ? CATS_NATIVE_OPUS_AUDIO_CELT_STEREO_20MS : 0u);
    }
    if (cats_native_ogg_opus_step(&next.timing, packet, bytes, granule, eos, &pos))return CATS_NATIVE_OPUS_PN_CORRUPT;
    rc = cats_native_opus_audio_decode_packet(&next.celt, packet, bytes, pcm, 5760u, &decoded);
    if (rc)return rc == CATS_NATIVE_OPUS_AUDIO_UNSUPPORTED ? CATS_NATIVE_OPUS_PN_UNSUPPORTED : CATS_NATIVE_OPUS_PN_CORRUPT;
    if (decoded != pos.duration || pos.skip_front + pos.play_samples > decoded)return CATS_NATIVE_OPUS_PN_CORRUPT;
    if (pos.play_samples > out_capacity / d->channels)return CATS_NATIVE_OPUS_PN_CAPACITY;
    count = (size_t)pos.play_samples;
    if (count)memmove(pcm, pcm + (size_t)pos.skip_front * d->channels,
                        count * d->channels * sizeof(float));
    for (i = 0; i < count * d->channels; i++)pcm[i] *= next.gain;
  }
  memcpy(out, pcm, count * d->channels * sizeof(float));
  next.mode = mode;
  *d = next;
  *written = (unsigned)count;
  return CATS_NATIVE_OPUS_PN_OK;
}
#endif /* CATS_NATIVE_OPUS_PCM_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>

/* ---- inlined from cats_native_opus_pcm_native.h ---- */
/* dependency provided above: cats_native_opus_pcm_native.h */

/* ---- end cats_native_opus_pcm_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_MULTISTREAM_NATIVE_H_P1
#define CATS_NATIVE_OPUS_MULTISTREAM_NATIVE_H_P1
#define CATS_NATIVE_OPUS_MS_OK 0
#define CATS_NATIVE_OPUS_MS_INVALID (-1)
#define CATS_NATIVE_OPUS_MS_UNSUPPORTED (-2)
#define CATS_NATIVE_OPUS_MS_CAPACITY (-3)
#define CATS_NATIVE_OPUS_MS_CORRUPT (-4)
#define CATS_NATIVE_OPUS_MS_MAX_STREAMS 8u
#define CATS_NATIVE_OPUS_MS_MAX_PACKET 65536u

typedef struct cats_native_opus_multistream_native {
  cats_native_opus_pcm_native dec[CATS_NATIVE_OPUS_MS_MAX_STREAMS];
  cats_native_ogg_opus_timing timing;
  unsigned channels, streams, coupled, flags, opened;
  uint8_t map[8]; /* output in conventional WAVE/FFmpeg channel order */
} cats_native_opus_multistream_native;

/* Strictly read RFC 6716 1/2-byte frame length without out-of-bounds reads. */
static inline int cats_native_opus_ms_frame_len(const uint8_t *p, size_t n, size_t *pos, size_t *val)
{
  unsigned b;
  size_t v;
  if (!p || !pos || !val || *pos >= n)return -1;
  b = p[(*pos)++];
  v = b;
  if (b >= 252u) {
    if (*pos >= n)return -1;
    v += 4u * p[(*pos)++];
  }
  if (v > 1275u)return -1;
  *val = v;
  return 0;
}

/* Extract ONE stream packet. For all except the final stream, remove the
 * Appendix-B self-delimiting last-frame length. Return bytes consumed from
 * src, and a standard RFC 6716 packet in dst. No counters modified on failure; dst may change if input is corrupt.
 * The caller must supply dst capacity >= n, and the source is not aliased.
 */
static inline int cats_native_opus_ms_unpack(const uint8_t *src, size_t n, int self_delimited,
    uint8_t *dst, size_t cap, size_t *used, size_t *written)
{
  size_t at = 1, pad = 0, last = 0, frame_sum = 0, extra_at = 0, extra_end = 0;
  size_t total, header_size, needed, i;
  unsigned code, frames = 1, vbr = 0, padding = 0;
  cats_native_opus_frame_views test;
  if (!src || !dst || !used || !written || n < 2u || n > CATS_NATIVE_OPUS_MS_MAX_PACKET || !cap)return CATS_NATIVE_OPUS_MS_INVALID;
  code = src[0] & 3u;
  if (code == 1u || code == 2u)frames = 2u;
  if (code == 3u) {
    uint8_t ctrl;
    if (at >= n)return CATS_NATIVE_OPUS_MS_CORRUPT;
    ctrl = src[at++];
    frames = ctrl & 63u;
    vbr = ctrl >> 7u;
    padding = (ctrl >> 6u) & 1u;
    if (!frames || frames > 48u)return CATS_NATIVE_OPUS_MS_CORRUPT;
    if (padding) {
      for (;;) {
        unsigned b;
        if (at >= n)return CATS_NATIVE_OPUS_MS_CORRUPT;
        b = src[at++];
        if ((b == 255u ? 254u : (size_t)b) > n - pad)return CATS_NATIVE_OPUS_MS_CORRUPT;
        pad += b == 255u ? 254u : (size_t)b;
        if (b != 255u)break;
      }
    }
  }
  if (code == 2u || (code == 3u && vbr)) {
    for (i = 0; i < frames - 1u; i++) {
      size_t len;
      if (cats_native_opus_ms_frame_len(src, n, &at, &len))return CATS_NATIVE_OPUS_MS_CORRUPT;
      if (frame_sum > CATS_NATIVE_OPUS_MS_MAX_PACKET - len)return CATS_NATIVE_OPUS_MS_CORRUPT;
      frame_sum += len;
    }
  }
  if (self_delimited) {
    extra_at = at;
    if (cats_native_opus_ms_frame_len(src, n, &at, &last))return CATS_NATIVE_OPUS_MS_CORRUPT;
    extra_end = at;
    if (code == 1u || (code == 3u && !vbr)) {
      if (last && frames > SIZE_MAX / last)return CATS_NATIVE_OPUS_MS_CORRUPT;
      frame_sum = last * frames;
    } else if (code == 0u)frame_sum = last;
    else if (frame_sum > SIZE_MAX - last)return CATS_NATIVE_OPUS_MS_CORRUPT;
    else frame_sum += last;
    if (frame_sum > n - at || pad > n - at - frame_sum)return CATS_NATIVE_OPUS_MS_CORRUPT;
    total = at + frame_sum + pad;
    header_size = extra_at;
    needed = header_size + frame_sum + pad;
    if (needed > cap)return CATS_NATIVE_OPUS_MS_CAPACITY;
    memcpy(dst, src, header_size);
    memcpy(dst + header_size, src + extra_end, frame_sum + pad);
  } else {
    /* Final stream is conventionally delimited by the transport packet size. */
    if (n > cap)return CATS_NATIVE_OPUS_MS_CAPACITY;
    if (pad > n - at)return CATS_NATIVE_OPUS_MS_CORRUPT;
    total = n;
    needed = n;
    memcpy(dst, src, n);
  }
  /* Independently check normal Opus frame sizes, packet padding and timing. */
  if (cats_native_opus_split_packet(dst, needed, &test))return CATS_NATIVE_OPUS_MS_CORRUPT;
  *used = total;
  *written = needed;
  return CATS_NATIVE_OPUS_MS_OK;
}

/* OpusHead channel mapping family 1: validated 2..8 channels, 1-8 streams.
 * Coupled streams come first; mapping value 255 produces a silent output.
 * A per-stream family-0 OpusHead feeds the already-native PCM synthesizer.
 */
static inline int cats_native_opus_ms_open(cats_native_opus_multistream_native *d,
    const uint8_t *head, size_t bytes, unsigned flags)
{
  cats_native_opus_multistream_native next;
  cats_native_opus_head h;
  uint8_t local[19];
  unsigned s, i, total;
  if (!d || !head || cats_native_opus_parse_head(head, bytes, &h))return CATS_NATIVE_OPUS_MS_INVALID;
  if (h.mapping_family != 1u || (h.channels < 2u || h.channels > 8u) ||
      h.streams == 0u || h.streams > 8u || h.coupled > h.streams ||
      bytes < (size_t)21 + h.channels ||
      (flags & ~(CATS_NATIVE_OPUS_PN_CELT_5MS | CATS_NATIVE_OPUS_PN_CELT_STEREO_10MS)))return CATS_NATIVE_OPUS_MS_UNSUPPORTED;
  /* Only the independently coded two-mono stereo layout is verified.
   * Do not silently treat other legal mapping-family-1 stereo layouts as
   * the same codec profile. */
  if (h.channels == 2u && (h.streams != 2u || h.coupled != 0u ||
                           head[21] != 0u || head[22] != 1u))return CATS_NATIVE_OPUS_MS_UNSUPPORTED;
  total = h.streams + h.coupled;
  if (total > 8u)return CATS_NATIVE_OPUS_MS_UNSUPPORTED;
  memset(&next, 0, sizeof(next));
  next.channels = h.channels;
  next.streams = h.streams;
  next.coupled = h.coupled;
  next.flags = flags;
  for (i = 0; i < h.channels; i++) {
    unsigned ch = head[21u+i];
    if (ch != 255u && ch >= total)return CATS_NATIVE_OPUS_MS_INVALID;
    next.map[i] = (uint8_t)ch;
  }
  /* Mapping family 1 identifies Vorbis-order channels; exposed floats use
   * conventional wave channel order (FL,FR,FC,LFE,BL,BR,SL,SR).
   * This is the order emitted by FFmpeg into plain f32le files.
   * 5ch: FL,FR,FC,BL,BR. 7.1ch: BL/BR precede SL/SR.
   */
  if (h.channels == 3u) {
    static const uint8_t permutation[3] = {0, 2, 1};
    uint8_t original[8];
    memcpy(original, next.map, 8);
    for (i = 0; i < 3u; i++)next.map[i] = original[permutation[i]];
  } else if (h.channels == 5u) {
    static const uint8_t permutation[5] = {0, 2, 1, 3, 4};
    uint8_t original[8];
    memcpy(original, next.map, 8);
    for (i = 0; i < 5u; i++)next.map[i] = original[permutation[i]];
  } else if (h.channels == 6u) {
    static const uint8_t permutation[6] = {0, 2, 1, 5, 3, 4};
    uint8_t original[8];
    memcpy(original, next.map, 8);
    for (i = 0; i < 6u; i++)next.map[i] = original[permutation[i]];
  } else if (h.channels == 7u) {
    static const uint8_t permutation[7] = {0, 2, 1, 6, 5, 3, 4};
    uint8_t original[8];
    memcpy(original, next.map, 8);
    for (i = 0; i < 7u; i++)next.map[i] = original[permutation[i]];
  } else if (h.channels == 8u) {
    static const uint8_t permutation[8] = {0, 2, 1, 7, 5, 6, 3, 4};
    uint8_t original[8];
    memcpy(original, next.map, 8);
    for (i = 0; i < 8u; i++)next.map[i] = original[permutation[i]];
  }
  memcpy(local, head, 19u);
  local[18] = 0;
  for (s = 0; s < h.streams; s++) {
    int rc;
    local[9] = (uint8_t)(s < h.coupled ? 2u : 1u);
    rc = cats_native_opus_pn_open(&next.dec[s], local, sizeof(local), flags);
    if (rc)return rc == CATS_NATIVE_OPUS_PN_UNSUPPORTED ? CATS_NATIVE_OPUS_MS_UNSUPPORTED : CATS_NATIVE_OPUS_MS_INVALID;
  }
  if (cats_native_ogg_opus_init(&next.timing, head, bytes))return CATS_NATIVE_OPUS_MS_INVALID;
  next.opened = 1u;
  *d = next;
  return CATS_NATIVE_OPUS_MS_OK;
}

/* Strictly transactional: on any stream error decoder and output unchanged.
 * out_capacity measures floats (samples_per_channel * output channels).
 */
static inline int cats_native_opus_ms_packet(cats_native_opus_multistream_native *d,
    const uint8_t *packet, size_t bytes, int64_t granule, int eos,
    float *out, size_t out_capacity, unsigned *written)
{
  cats_native_opus_multistream_native next;
  cats_native_ogg_opus_position position;
  float interleaved[5760u * 8u], pcm[5760u * 2u];
  uint8_t single[CATS_NATIVE_OPUS_MS_MAX_PACKET];
  unsigned s, i, j, frames = 0;
  size_t at = 0, consumed, unpacked;
  int rc;
  if (written) * written = 0;
  if (!d || !d->opened || !packet || !out || !written || bytes < 2u ||
      bytes > CATS_NATIVE_OPUS_MS_MAX_PACKET)return CATS_NATIVE_OPUS_MS_INVALID;
  next = *d;
  /* Opus packet_samples only uses the TOC: duration of each stream must match. */
  if (cats_native_ogg_opus_step(&next.timing, packet, bytes, granule, eos, &position))return CATS_NATIVE_OPUS_MS_CORRUPT;
  if (position.play_samples > out_capacity / d->channels)return CATS_NATIVE_OPUS_MS_CAPACITY;
  memset(interleaved, 0, (size_t)position.play_samples * d->channels * sizeof(float));
  for (s = 0; s < d->streams; s++) {
    unsigned got = 0;
    size_t begin = at;
    if (begin >= bytes)return CATS_NATIVE_OPUS_MS_CORRUPT;
    rc = cats_native_opus_ms_unpack(packet + begin, bytes - begin, s + 1u < d->streams,
                                    single, sizeof(single), &consumed, &unpacked);
    if (rc)return rc;
    at += consumed;
    rc = cats_native_opus_pn_packet(&next.dec[s], single, unpacked, granule, eos, pcm, 5760u * 2u, &got);
    if (rc)return rc == CATS_NATIVE_OPUS_PN_UNSUPPORTED ? CATS_NATIVE_OPUS_MS_UNSUPPORTED :
                    rc == CATS_NATIVE_OPUS_PN_CAPACITY ? CATS_NATIVE_OPUS_MS_CAPACITY : CATS_NATIVE_OPUS_MS_CORRUPT;
    if (got != position.play_samples)return CATS_NATIVE_OPUS_MS_CORRUPT;
    if (s == 0u)frames = got;
    for (i = 0; i < d->channels; i++) {
      unsigned map = d->map[i], base = s < d->coupled ? 2u * s : d->coupled + s;
      unsigned stream_ch = s < d->coupled ? 2u : 1u;
      if (map == 255u || map < base || map >= base + stream_ch)continue;
      for (j = 0; j < got; j++)interleaved[(size_t)j * d->channels + i] = pcm[(size_t)j * stream_ch + map - base];
    }
  }
  if (at != bytes)return CATS_NATIVE_OPUS_MS_CORRUPT;
  if (frames)memcpy(out, interleaved, (size_t)frames * d->channels * sizeof(float));
  *d = next;
  *written = frames;
  return CATS_NATIVE_OPUS_MS_OK;
}
#endif /* CATS_NATIVE_OPUS_MULTISTREAM_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_multistream_native.h ---- */

/* The default decoder is native. For intentionally external libopus
 * integration include optional/cats_native_opus_libopus_decode.h explicitly. */
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_PCM_H_P1
#define CATS_NATIVE_OPUS_PCM_H_P1
#define CATS_NATIVE_OPUS_PCM_RATE 48000
#define CATS_NATIVE_OPUS_PCM_MAX_SAMPLES 5760
#define CATS_NATIVE_OPUS_PCM_MAX_CHANNELS 8
#define CATS_NATIVE_OPUS_PCM_MISSING_RUNTIME (-90)
#endif /* CATS_NATIVE_OPUS_PCM_H_P1 */

#ifndef CATS_NATIVE_OPUS_PCM_H_P2
#define CATS_NATIVE_OPUS_PCM_H_P2
#define CATS_NATIVE_OPUS_PCM_INVALID (-91)
#define CATS_NATIVE_OPUS_PCM_DECODE_ERROR (-92)
#define CATS_NATIVE_OPUS_PCM_UNSUPPORTED (-93)

typedef struct {
  cats_native_ogg_opus_timing timing;
  cats_native_opus_pcm_native native;
  cats_native_opus_multistream_native *msnative;
  unsigned channels, native_mode, initialized;
} cats_native_opus_pcm;

static inline void cats_native_opus_pcm_close(cats_native_opus_pcm *p)
{
  if (!p)return;
  if (p->native_mode == 2u)free(p->msnative);
  memset(p, 0, sizeof(*p));
}
#endif /* CATS_NATIVE_OPUS_PCM_H_P2 */

#ifndef CATS_NATIVE_OPUS_PCM_H_P3
#define CATS_NATIVE_OPUS_PCM_H_P3


#endif /* CATS_NATIVE_OPUS_PCM_H_P3 */

#ifndef CATS_NATIVE_OPUS_PCM_H_P4
#define CATS_NATIVE_OPUS_PCM_H_P4

/* Explicit opt-in native-only playback using the SAME cats_native_opus_pcm_packet API.
 * Unsupported Hybrid/multistream/CELT-long files return an error instead of
 * silently loading libopus. Struct layout changes; recompile applications.
 * Call cats_native_opus_pcm_close before reopening a live decoder.
 */
static inline int cats_native_opus_pcm_open_native(cats_native_opus_pcm *p,
    const uint8_t *head, size_t n, unsigned native_flags)
{
  cats_native_opus_pcm stage;
  int rc;
  if (!p)return CATS_NATIVE_OPUS_PCM_INVALID;
  memset(&stage, 0, sizeof(stage));
  if (n >= 19u && head && head[18] == 1u) {
    stage.msnative = (cats_native_opus_multistream_native*)malloc(sizeof(*stage.msnative));
    if (!stage.msnative)return CATS_NATIVE_OPUS_PCM_INVALID;
    rc = cats_native_opus_ms_open(stage.msnative, head, n, native_flags);
    if (rc) {
      free(stage.msnative);
      return rc == CATS_NATIVE_OPUS_MS_UNSUPPORTED ? CATS_NATIVE_OPUS_PCM_UNSUPPORTED : CATS_NATIVE_OPUS_PCM_INVALID;
    }
    stage.timing = stage.msnative->timing;
    stage.channels = stage.msnative->channels;
    stage.native_mode = 2u;
    stage.initialized = 1u;
    *p = stage;
    return 0;
  }
  rc = cats_native_opus_pn_open(&stage.native, head, n, native_flags);
  if (rc)return rc == CATS_NATIVE_OPUS_PN_UNSUPPORTED ? CATS_NATIVE_OPUS_PCM_UNSUPPORTED : CATS_NATIVE_OPUS_PCM_INVALID;
  stage.timing = stage.native.timing;
  stage.channels = stage.native.channels;
  stage.native_mode = 1u;
  stage.initialized = 1;
  *p = stage;
  return 0;
}
#endif /* CATS_NATIVE_OPUS_PCM_H_P4 */

#ifndef CATS_NATIVE_OPUS_PCM_H_P5
#define CATS_NATIVE_OPUS_PCM_H_P5


#endif /* CATS_NATIVE_OPUS_PCM_H_P5 */

#ifndef CATS_NATIVE_OPUS_PCM_H_P6
#define CATS_NATIVE_OPUS_PCM_H_P6

/* `out` is interleaved PCM and must hold 5760 * channels floats.
 * Returned n samples are PER CHANNEL, after Ogg pre-skip and EOS trim.
 * Only continuous Ogg Opus logical streams starting from BOS are supported.
 * Decode and the timing state advance atomically upon valid packets.
 */
static inline int cats_native_opus_pcm_packet(cats_native_opus_pcm *p, const uint8_t *packet, size_t n,
    int64_t granule, int eos, float *out, size_t out_capacity,
    unsigned *frames_written)
{
  if (frames_written) * frames_written = 0;
  if (!p || !p->initialized || !packet || !n || !out || !frames_written)return CATS_NATIVE_OPUS_PCM_INVALID;
  if (p->native_mode == 2u) {
    int rc = cats_native_opus_ms_packet(p->msnative, packet, n, granule, eos,
                                        out, out_capacity, frames_written);
    if (!rc)p->timing = p->msnative->timing;
    return rc == 0 ? 0 : rc == CATS_NATIVE_OPUS_MS_UNSUPPORTED ? CATS_NATIVE_OPUS_PCM_UNSUPPORTED :
           rc == CATS_NATIVE_OPUS_MS_CAPACITY ? CATS_NATIVE_OPUS_PCM_INVALID : CATS_NATIVE_OPUS_PCM_DECODE_ERROR;
  }
  if (p->native_mode == 1u) {
    int rc = cats_native_opus_pn_packet(&p->native, packet, n, granule, eos,
                                        out, out_capacity, frames_written);
    if (!rc)p->timing = p->native.timing;
    return rc == 0 ? 0 : rc == CATS_NATIVE_OPUS_PN_UNSUPPORTED ? CATS_NATIVE_OPUS_PCM_UNSUPPORTED :
           rc == CATS_NATIVE_OPUS_PN_CAPACITY ? CATS_NATIVE_OPUS_PCM_INVALID : CATS_NATIVE_OPUS_PCM_DECODE_ERROR;
  }
  return CATS_NATIVE_OPUS_PCM_INVALID; /* no external back-end */
}
#endif /* CATS_NATIVE_OPUS_PCM_H_P6 */

#ifndef CATS_NATIVE_OPUS_PCM_H_P7
#define CATS_NATIVE_OPUS_PCM_H_P7

/* v454: standalone, strict-subset Opus -> float32 PCM API.
 * No libopus, no dynamic loader, no external decoder required.
 * Decodes CELT-only mono, 48kHz, 2.5ms (120 samples) per frame,
 * including RFC 6716 multi-frame packetization where supported.
 * Explicitly rejects SILK/Hybrid, stereo, and CELT 5/10/20ms.
 * Distinct names avoid silently reducing the capabilities of the general
 * No dynamic-libopus backend is linked by the public API.
 */
#define CATS_NATIVE_OPUS_NATIVE_OK 0
#define CATS_NATIVE_OPUS_NATIVE_INVALID (-1)
#define CATS_NATIVE_OPUS_NATIVE_UNSUPPORTED (-2)
#define CATS_NATIVE_OPUS_NATIVE_CAPACITY (-3)
#define CATS_NATIVE_OPUS_NATIVE_CORRUPT (-4)


/* Experimental CELT mono decoding: 5ms or low-bitrate 20ms (v461).
 * Audio accuracy is NOT guaranteed on music, high frequencies or transients.
 * The original cats_native_opus_mono_native_open remains strict and unchanged.
 * Unknown flags fail without changing an initialized decoder.
 */
#define CATS_NATIVE_OPUS_NATIVE_EXPERIMENTAL_5MS 1u
#define CATS_NATIVE_OPUS_NATIVE_EXPERIMENTAL_20MS 4u
#define CATS_NATIVE_OPUS_NATIVE_SILK_WB 8u
#define CATS_NATIVE_OPUS_NATIVE_SILK_ALL 16u /* also NB/MB; no CELT/Hybrid */


#endif /* CATS_NATIVE_OPUS_PCM_H_P7 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_UNIFIED_H_P4
#define CATS_OPUS_UNIFIED_H_P4

/* Native Ogg Opus encoder for *silence only*, RFC 6716 CELT silence packet.
 * This is a real, independently decodable Opus bitstream, NOT a general
 * substitute for libopus, which remains optional for arbitrary nonzero PCM.
 * The encoded audio is exactly zero; input is a duration, not PCM samples.
 * No heap allocations, libopus, libogg, dlopen, libm or external tools.
 * `frames` counts 48kHz PCM frames (1 to 48kHz*3600); the final Opus packet
 * is granule-trimmed if the duration isn't divisible by 960 samples. */
#define CATS_OPUS_SILENCE_OK 0
#endif /* CATS_OPUS_UNIFIED_H_P4 */

#ifndef CATS_OPUS_UNIFIED_H_P5
#define CATS_OPUS_UNIFIED_H_P5
#define CATS_OPUS_SILENCE_INVALID (-1)
#endif /* CATS_OPUS_UNIFIED_H_P5 */

#ifndef CATS_OPUS_UNIFIED_H_P6
#define CATS_OPUS_UNIFIED_H_P6
#define CATS_OPUS_SILENCE_CAPACITY (-2)


#endif /* CATS_OPUS_UNIFIED_H_P6 */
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

#ifndef CATS_OPUS_OGG_NATIVE_H_P2
#define CATS_OPUS_OGG_NATIVE_H_P2
#define CATS_OPUS_OGG_UNSUPPORTED (-3)
#endif /* CATS_OPUS_OGG_NATIVE_H_P2 */

#ifndef CATS_OPUS_OGG_NATIVE_H_P3
#define CATS_OPUS_OGG_NATIVE_H_P3

typedef struct cats_opus_packet {
  const uint8_t *data;
  size_t bytes;
} cats_opus_packet;
#endif /* CATS_OPUS_OGG_NATIVE_H_P3 */

#ifndef CATS_OPUS_OGG_NATIVE_H_P4
#define CATS_OPUS_OGG_NATIVE_H_P4

typedef struct cats_opus_ogg_item {
  size_t offset, bytes; /* [offset, offset+bytes) in caller-owned packet_storage */
  int64_t page_granule; /* -1 except for the last completed packet on its page */
  unsigned eos; /* true for the last packet of an EOS page */
} cats_opus_ogg_item;

typedef struct cats_opus_ogg_info {
  unsigned channels, pre_skip, input_rate;
  int gain_q8;
  uint32_t serial;
  uint64_t decoded_samples, final_granule;
  size_t packets, packet_bytes;
  /* RFC 7845 mapping-family-1 metadata for native 5.0/5.1/7.1 playback. */
  unsigned mapping_family, streams, coupled;
  uint8_t channel_map[8];
} cats_opus_ogg_info;
#endif /* CATS_OPUS_OGG_NATIVE_H_P4 */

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

#ifndef CATS_OPUS_OGG_NATIVE_H_P6
#define CATS_OPUS_OGG_NATIVE_H_P6

static inline uint64_t cats_opus__ogg_rd64(const uint8_t *p)
{
  return (uint64_t)cats_opus__ogg_rd32(p) | ((uint64_t)cats_opus__ogg_rd32(p + 4u) << 32);
}
#endif /* CATS_OPUS_OGG_NATIVE_H_P6 */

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

#ifndef CATS_OPUS_OGG_NATIVE_H_P9
#define CATS_OPUS_OGG_NATIVE_H_P9

/* Full OpusHead variant: write family-0 or restricted family-1 Ogg without
 * libogg. A caller can preserve an existing OpusHead (including surround
 * channel mapping and gain) when remuxing compressed packets. The OpusHead
 * bytes must remain alive and must not alias the output buffer.
 * Validation is strict, as in cats_opus_ogg_demux. */
static inline int cats_opus_ogg_mux_head(const cats_opus_packet *packets, size_t count,
    const uint8_t *opus_head, size_t head_bytes, uint32_t serial, uint64_t end_granule,
    uint8_t *dst, size_t capacity, size_t *written)
{
  static const uint8_t tags[20] = { 'O', 'p', 'u', 's', 'T', 'a', 'g', 's', 4, 0, 0, 0, 'c', 'a', 't', 's', 0, 0, 0, 0 };
  cats_native_opus_head h;
  size_t i, needed, at = 0;
  unsigned duration = 0, nframes;
  uint64_t total = 0, final;
  unsigned ch;
  if (written) * written = 0;
  if (!written || !packets || !count || !opus_head || count > UINT32_MAX - 2u ||
      head_bytes < 19u || head_bytes > 29u ||
      cats_native_opus_parse_head(opus_head, head_bytes, &h) || opus_head[8] != 1u)
    return CATS_OPUS_OGG_INVALID;
  if (h.mapping_family == 0u) {
    if (head_bytes != 19u)return CATS_OPUS_OGG_UNSUPPORTED;
  } else if (h.mapping_family == 1u) {
    if ((h.channels < 2u || h.channels > 8u) ||
        head_bytes != 21u+h.channels || h.streams + h.coupled > 8u)
      return CATS_OPUS_OGG_UNSUPPORTED;
    if (h.channels == 2u && (h.streams != 2u || h.coupled != 0u ||
                             opus_head[21u] != 0u || opus_head[22u] != 1u))
      return CATS_OPUS_OGG_UNSUPPORTED;
    for (ch = 0; ch < h.channels; ch++)
      if (opus_head[21u+ch] != 255u && opus_head[21u+ch] >= h.streams + h.coupled)
        return CATS_OPUS_OGG_UNSUPPORTED;
  } else return CATS_OPUS_OGG_UNSUPPORTED;
  needed = cats_opus__ogg_page_size(head_bytes) + cats_opus__ogg_page_size(sizeof(tags));
  for (i = 0; i < count; i++) {
    size_t page = cats_opus__ogg_page_size(packets[i].bytes);
    if (!page || !packets[i].data || !packets[i].bytes ||
        cats_native_opus_packet_samples(packets[i].data, packets[i].bytes, &duration, &nframes) ||
        total > INT64_MAX - (uint64_t)duration || page > SIZE_MAX - needed)
      return CATS_OPUS_OGG_INVALID;
    total += (uint64_t)duration;
    needed += page;
  }
  final = end_granule == UINT64_MAX ? total : end_granule;
  if (final > total || final < total - duration || final < h.pre_skip)return CATS_OPUS_OGG_INVALID;
  *written = needed;
  if (!dst)return CATS_OPUS_OGG_OK;
  if (capacity < needed) {
    *written = 0;
    return CATS_OPUS_OGG_CAPACITY;
  }
  cats_opus__ogg_page(dst, serial, 0u, 2u, 0u, opus_head, head_bytes);
  at += cats_opus__ogg_page_size(head_bytes);
  cats_opus__ogg_page(dst + at, serial, 1u, 0u, 0u, tags, sizeof(tags));
  at += cats_opus__ogg_page_size(sizeof(tags));
  total = 0;
  for (i = 0; i < count; i++) {
    cats_native_opus_packet_samples(packets[i].data, packets[i].bytes, &duration, &nframes);
    total += duration;
    cats_opus__ogg_page(dst + at, serial, (uint32_t)i + 2u, i + 1u == count ? 4u : 0u,
                        i + 1u == count ? final : total, packets[i].data, packets[i].bytes);
    at += cats_opus__ogg_page_size(packets[i].bytes);
  }
  return CATS_OPUS_OGG_OK;
}

/* Parse real Ogg lacing, including multi-packet pages and packets continued
 * across pages. Two-pass validation means bad CRCs/capacity do not alter
 * caller buffers. Full Opus payloads are copied to caller-owned packet_storage;
 * the first two header packets are excluded. Only a single, continuous,
 * mono/stereo mapping-family-0 logical stream starting at BOS is supported.
 * Query: pass both packet_storage=NULL and items=NULL. */
static inline int cats_opus__ogg_walk(const uint8_t *src, size_t bytes,
                                      uint8_t *storage, cats_opus_ogg_item *items, cats_opus_ogg_info *out)
{
  size_t at = 0, pending = 0, packet_start = 0, packet_count = 0, total_bytes = 0;
  unsigned packet_kind = 0, last_duration = 0, seq = 0;
  uint8_t head[29] = {0}, tag[8] = {0}, first[2] = {0}, map[8] = {0};
  unsigned first_count = 0, channels = 0, pre_skip = 0, input_rate = 0, family = 0, streams = 0, coupled = 0;
  int gain = 0;
  uint32_t serial = 0;
  uint64_t decoded = 0, final_gp = 0;
  int eos_seen = 0;
  size_t pages = 0;
  if (!src || !out || bytes < 27u)return CATS_OPUS_OGG_INVALID;
  while (at < bytes) {
    size_t i, page_len, payload_at, off, seg_count, page_last = (size_t) -1;
    uint32_t got_crc, computed;
    uint64_t gp;
    unsigned type;
    if (eos_seen || bytes - at < 27u || memcmp(src + at, "OggS", 4) != 0 || src[at + 4] != 0)
      return CATS_OPUS_OGG_INVALID;
    type = src[at + 5];
    seg_count = src[at + 26];
    if (type & ~7u || seg_count > bytes - at - 27u)return CATS_OPUS_OGG_INVALID;
    if (pages == 0u) {
      if (!(type & 2u) || (type & 1u) || cats_opus__ogg_rd32(src + at + 18u) != 0u)
        return CATS_OPUS_OGG_INVALID;
      serial = cats_opus__ogg_rd32(src + at + 14u);
    } else if ((type & 2u) || cats_opus__ogg_rd32(src + at + 14u) != serial ||
               cats_opus__ogg_rd32(src + at + 18u) != (uint32_t)seq ||
               ((type & 1u) != 0u) != (pending != 0u))return CATS_OPUS_OGG_INVALID;
    off = at + 27u+seg_count;
    if (off > bytes)return CATS_OPUS_OGG_INVALID;
    page_len = 27u+seg_count;
    for (i = 0; i < seg_count; i++) {
      if ((size_t)src[at + 27u+i] > bytes - at - page_len)return CATS_OPUS_OGG_INVALID;
      page_len += src[at + 27u+i];
    }
    got_crc = cats_opus__ogg_rd32(src + at + 22u);
    computed = cats_opus__ogg_crc(src + at, page_len);
    if (got_crc != computed)return CATS_OPUS_OGG_INVALID;
    gp = cats_opus__ogg_rd64(src + at + 6u);
    payload_at = off;
    for (i = 0; i < seg_count; i++) {
      size_t n = src[at + 27u+i];
      unsigned finished = n < 255u;
      if (pending > SIZE_MAX - n)return CATS_OPUS_OGG_INVALID;
      if (packet_kind >= 2u) {
        if (pending == 0u)packet_start = total_bytes;
        if (total_bytes > SIZE_MAX - n)return CATS_OPUS_OGG_INVALID;
        if (storage && n)memcpy(storage + total_bytes, src + payload_at, n);
        total_bytes += n;
        if (pending + n > 65024u)return CATS_OPUS_OGG_UNSUPPORTED;
      } else {
        size_t j;
        for (j = 0; j < n; j++) {
          if (packet_kind == 0u && pending + j < sizeof(head))head[pending + j] = src[payload_at + j];
          if (packet_kind == 1u && pending + j < 8u)tag[pending + j] = src[payload_at + j];
        }
      }
      if (packet_kind >= 2u && first_count < 2u) {
        size_t j;
        for (j = 0; j < n && first_count < 2u; j++)first[first_count++] = src[payload_at + j];
      }
      pending += n;
      payload_at += n;
      if (finished) {
        if (packet_kind == 0u) {
          cats_native_opus_head h;
          unsigned j;
          if (pending < 19u || pending > sizeof(head) || head[8] != 1u ||
              cats_native_opus_parse_head(head, pending, &h))return CATS_OPUS_OGG_UNSUPPORTED;
          /* The native family-1 decoder supports uncoupled stereo or
           * restricted 5.0/5.1/7.1 layouts. Reject all other layouts. */
          if (h.mapping_family == 0u) {
            if (pending != 19u)return CATS_OPUS_OGG_UNSUPPORTED;
          } else if (h.mapping_family == 1u) {
            unsigned total = h.streams + h.coupled;
            if ((h.channels < 2u || h.channels > 8u) ||
                pending != (size_t)21u+h.channels || total > 8u)return CATS_OPUS_OGG_UNSUPPORTED;
            if (h.channels == 2u && (h.streams != 2u || h.coupled != 0u ||
                                     head[21u] != 0u || head[22u] != 1u))return CATS_OPUS_OGG_UNSUPPORTED;
            for (j = 0; j < h.channels; j++) {
              if (head[21u+j] != 255u && head[21u+j] >= total)
                return CATS_OPUS_OGG_UNSUPPORTED;
              map[j] = head[21u+j];
            }
          } else return CATS_OPUS_OGG_UNSUPPORTED;
          channels = h.channels;
          pre_skip = h.pre_skip;
          input_rate = h.input_rate;
          gain = h.gain_q8;
          family = h.mapping_family;
          streams = h.streams;
          coupled = h.coupled;
        } else if (packet_kind == 1u) {
          if (pending < 16u || memcmp(tag, "OpusTags", 8))return CATS_OPUS_OGG_INVALID;
        } else {
          unsigned d = 0, f = 0;
          if (pending < 2u || cats_native_opus_packet_samples(first, pending, &d, &f) ||
              decoded > INT64_MAX - (uint64_t)d)return CATS_OPUS_OGG_INVALID;
          decoded += d;
          last_duration = d;
          if (items) {
            cats_opus_ogg_item *p = &items[packet_count];
            p->offset = packet_start;
            p->bytes = pending;
            p->page_granule = -1;
            p->eos = 0;
          }
          page_last = packet_count++;
          first_count = 0u;
        }
        packet_kind++;
        pending = 0;
      }
    }
    if (pages == 0u && packet_kind != 1u)return CATS_OPUS_OGG_INVALID;
    if (packet_kind >= 2u && page_last != (size_t) -1) {
      if (gp == UINT64_MAX || gp > decoded ||
          ((type & 4u) ? (gp < decoded - last_duration) : (gp != decoded)))
        return CATS_OPUS_OGG_INVALID;
      if (items) {
        items[page_last].page_granule = (int64_t)gp;
        items[page_last].eos = (type & 4u) != 0u;
      }
    } else if (gp != UINT64_MAX && gp != 0u)return CATS_OPUS_OGG_INVALID;
    if (type & 4u) {
      if (pending || packet_count == 0u || page_last == (size_t) -1)return CATS_OPUS_OGG_INVALID;
      eos_seen = 1;
      final_gp = gp;
    }
    seq++;
    pages++;
    at += page_len;
  }
  if (!eos_seen || pending || packet_kind < 3u || final_gp < pre_skip)
    return CATS_OPUS_OGG_INVALID;
  out->channels = channels;
  out->pre_skip = pre_skip;
  out->input_rate = input_rate;
  out->gain_q8 = gain;
  out->serial = serial;
  out->decoded_samples = decoded;
  out->final_granule = final_gp;
  out->packets = packet_count;
  out->packet_bytes = total_bytes;
  out->mapping_family = family;
  out->streams = streams;
  out->coupled = coupled;
  memcpy(out->channel_map, map, sizeof(map));
  return CATS_OPUS_OGG_OK;
}

static inline int cats_opus_ogg_demux(const uint8_t *src, size_t bytes,
                                      uint8_t *packet_storage, size_t storage_capacity,
                                      cats_opus_ogg_item *items, size_t item_capacity, cats_opus_ogg_info *info)
{
  cats_opus_ogg_info next;
  int rc;
  if (!info || ((packet_storage == NULL) != (items == NULL)))return CATS_OPUS_OGG_INVALID;
  rc = cats_opus__ogg_walk(src, bytes, NULL, NULL, &next);
  if (rc)return rc;
  if (!packet_storage) {
    *info = next;
    return 0;
  }
  if (storage_capacity < next.packet_bytes || item_capacity < next.packets)
    return CATS_OPUS_OGG_CAPACITY;
  rc = cats_opus__ogg_walk(src, bytes, packet_storage, items, &next);
  if (!rc) * info = next;
  return rc;
}
#endif /* CATS_OPUS_OGG_NATIVE_H_P9 */

#ifdef __cplusplus
}
#endif

/* Canonical cats_* entry points for the existing restricted native Opus PCM
 * decoder. Requires a supported elementary Opus profile; no dynamic loader. */
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_OPUS_UNIFIED_H_P7
#define CATS_OPUS_UNIFIED_H_P7
typedef cats_native_opus_pcm cats_opus_decoder;
#endif /* CATS_OPUS_UNIFIED_H_P7 */

#ifndef CATS_OPUS_UNIFIED_H_P8
#define CATS_OPUS_UNIFIED_H_P8

/* Public cats_* names for the existing opt-in restricted CELT durations.
 * Default opening remains strict. Hybrid and arbitrary CELT frames are NOT
 * enabled by these flags. SILK band/channel switches require no opt-in.
 * SILK/CELT packet-boundary switching is opt-in; only native-supported
 * profiles are accepted, with decoder state reset at transitions. */
#define CATS_OPUS_CELT_5MS CATS_NATIVE_OPUS_PN_CELT_5MS
#define CATS_OPUS_CELT_STEREO_10MS CATS_NATIVE_OPUS_PN_CELT_STEREO_10MS
#define CATS_OPUS_CELT_MONO_10MS CATS_NATIVE_OPUS_PN_CELT_MONO_10MS
#define CATS_OPUS_CELT_MONO_20MS CATS_NATIVE_OPUS_PN_CELT_MONO_20MS
#define CATS_OPUS_CELT_STEREO_20MS CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS
#define CATS_OPUS_SILK_CELT_SWITCH CATS_NATIVE_OPUS_PN_SILK_CELT_SWITCH


#endif /* CATS_OPUS_UNIFIED_H_P8 */

#ifndef CATS_OPUS_UNIFIED_H_P9
#define CATS_OPUS_UNIFIED_H_P9

static inline int cats_opus_decode(cats_opus_decoder *decoder,
                                   const uint8_t *packet, size_t bytes, int64_t page_granule, int eos,
                                   float *samples, size_t capacity, unsigned *frames_written)
{
  return cats_native_opus_pcm_packet(decoder, packet, bytes, page_granule, eos,
                                     samples, capacity, frames_written);
}

static inline void cats_opus_decoder_close(cats_opus_decoder *decoder)
{
  cats_native_opus_pcm_close(decoder);
}

/* Single-call native Ogg Opus -> interleaved 48kHz float PCM. This integrates
 * the native Ogg CRC/lacing parser and restricted CELT/SILK decoder. No
 * libopus, libogg, FFmpeg, dynamic loader, platform audio API, or I/O.
 * Channels: 1..8 (mapping-family-1 is uncoupled); CELT 2.5ms and supported SILK
 * modes only, with optional experimental flags for other CELT modes.
 * Query: pcm==NULL returns required number of PCM frames and stream metadata,
 * but does not verify that the Opus audio mode is decodable by the native
 * subset. Non-NULL output is transactional for invalid/unsupported streams:
 * the first pass decodes and validates *before* the second pass writes PCM.
 * For memory bounded applications use cats_opus_ogg_demux + cats_opus_decode.
 * `capacity` is number of float elements (frames * channels).
 * Input and output buffers must not overlap. */
#define CATS_OPUS_FILE_OK 0
#define CATS_OPUS_FILE_INVALID (-1)
#define CATS_OPUS_FILE_CAPACITY (-2)
#define CATS_OPUS_FILE_UNSUPPORTED (-3)
#define CATS_OPUS_FILE_MEMORY (-4)
static inline int cats_opus_ogg_decode_f32_ex(const uint8_t *ogg, size_t bytes,
    float *pcm, size_t capacity, unsigned native_flags,
    size_t *frames_written, cats_opus_ogg_info *metadata)
{
  cats_opus_ogg_info info;
  cats_opus_ogg_item *items = NULL;
  cats_opus_decoder *decoder = NULL;
  uint8_t *packets = NULL;
  float *scratch = NULL;
  uint8_t head[29] = {0};
  size_t required = 0, off = 0, i, pass, packet_bytes, items_bytes;
  int rc, result = CATS_OPUS_FILE_INVALID;
  if (frames_written) * frames_written = 0;
  if (!ogg || !frames_written || !metadata)return CATS_OPUS_FILE_INVALID;
  rc = cats_opus_ogg_demux(ogg, bytes, NULL, 0, NULL, 0, &info);
  if (rc)return rc == CATS_OPUS_OGG_UNSUPPORTED ? CATS_OPUS_FILE_UNSUPPORTED : CATS_OPUS_FILE_INVALID;
  if (info.final_granule < info.pre_skip ||
      info.final_granule - info.pre_skip > SIZE_MAX / info.channels ||
      info.final_granule - info.pre_skip > SIZE_MAX / (sizeof(float) * info.channels))
    return CATS_OPUS_FILE_INVALID;
  required = (size_t)(info.final_granule - info.pre_skip);
  if (!pcm) {
    *frames_written = required;
    *metadata = info;
    return CATS_OPUS_FILE_OK;
  }
  if (capacity / info.channels < required)return CATS_OPUS_FILE_CAPACITY;
  if (info.packets > SIZE_MAX / sizeof(*items))return CATS_OPUS_FILE_INVALID;
  packet_bytes = info.packet_bytes;
  items_bytes = info.packets * sizeof(*items);
  items = (cats_opus_ogg_item*)malloc(items_bytes);
  packets = (uint8_t*)malloc(packet_bytes);
  decoder = (cats_opus_decoder*)calloc(1u, sizeof(*decoder));
  scratch = (float*)malloc(5760u * info.channels * sizeof(*scratch));
  if (!items || !packets || !decoder || !scratch) {
    result = CATS_OPUS_FILE_MEMORY;
    goto cleanup;
  }
  rc = cats_opus_ogg_demux(ogg, bytes, packets, packet_bytes, items, info.packets, &info);
  if (rc) {
    result = CATS_OPUS_FILE_INVALID;
    goto cleanup;
  }
  memcpy(head, "OpusHead", 8);
  head[8] = 1u;
  head[9] = (uint8_t)info.channels;
  head[10] = (uint8_t)info.pre_skip;
  head[11] = (uint8_t)(info.pre_skip >> 8);
  cats_opus__ogg_wr32(head + 12u, info.input_rate);
  head[16] = (uint8_t)info.gain_q8;
  head[17] = (uint8_t)((uint16_t)info.gain_q8 >> 8);
  head[18] = (uint8_t)info.mapping_family;
  if (info.mapping_family == 1u) {
    head[19] = (uint8_t)info.streams;
    head[20] = (uint8_t)info.coupled;
    memcpy(head + 21, info.channel_map, info.channels);
  }
  for (pass = 0; pass < 2u; pass++) {
    size_t decoded_frames = 0;
    if (pass)cats_opus_decoder_close(decoder);
    rc = cats_native_opus_pcm_open_native(decoder, head,
                                          info.mapping_family == 1u ? 21u+info.channels : 19u, native_flags);
    if (rc) {
      result = rc == CATS_NATIVE_OPUS_PCM_UNSUPPORTED ? CATS_OPUS_FILE_UNSUPPORTED :
               CATS_OPUS_FILE_INVALID;
      goto cleanup;
    }
    for (i = 0; i < info.packets; i++) {
      unsigned got = 0;
      const cats_opus_ogg_item *p = &items[i];
      if (p->offset > packet_bytes || p->bytes > packet_bytes - p->offset) {
        result = CATS_OPUS_FILE_INVALID;
        goto cleanup;
      }
      rc = cats_opus_decode(decoder, packets + p->offset, p->bytes, p->page_granule,
                            (int)p->eos, scratch, 5760u * info.channels, &got);
      if (rc) {
        result = rc == CATS_NATIVE_OPUS_PCM_UNSUPPORTED ? CATS_OPUS_FILE_UNSUPPORTED :
                 CATS_OPUS_FILE_INVALID;
        goto cleanup;
      }
      if (got > required - decoded_frames) {
        result = CATS_OPUS_FILE_INVALID;
        goto cleanup;
      }
      if (pass && got)memcpy(pcm + decoded_frames * info.channels, scratch,
                               (size_t)got * info.channels * sizeof(*pcm));
      decoded_frames += got;
    }
    if (decoded_frames != required) {
      result = CATS_OPUS_FILE_INVALID;
      goto cleanup;
    }
  }
  off = required;
  result = CATS_OPUS_FILE_OK;
cleanup:
  if (decoder) {
    cats_opus_decoder_close(decoder);
    free(decoder);
  }
  free(items);
  free(packets);
  free(scratch);
  if (result == CATS_OPUS_FILE_OK) {
    *metadata = info;
    *frames_written = off;
  }
  return result;
}

static inline int cats_opus_ogg_decode_f32(const uint8_t *ogg, size_t bytes,
    float *pcm, size_t capacity, size_t *frames_written, cats_opus_ogg_info *metadata)
{
  return cats_opus_ogg_decode_f32_ex(ogg, bytes, pcm, capacity, 0u,
                                     frames_written, metadata);
}
#endif /* CATS_OPUS_UNIFIED_H_P9 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_UNIFIED_H_P10
#define CATS_OPUS_UNIFIED_H_P10

/* v728: actual PCM input accepted only for exact digital silence, emitted
 * as a valid RFC 7845 Ogg Opus CELT stream. Arbitrary/nonzero PCM remains
 * UNSUPPORTED (NOT replaced with silence). No libopus; use libopus adapter
 * explicitly for the still-unimplemented general-purpose PCM encoder. */
#define CATS_OPUS_PCM_ENCODE_UNSUPPORTED (-3)


#endif /* CATS_OPUS_UNIFIED_H_P10 */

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

#ifndef CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P2
#define CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P2


#endif /* CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P2 */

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

#ifndef CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P4
#define CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P4

#endif /* CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P4 */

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

#ifndef CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P6
#define CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P6


#endif /* CATS_NATIVE_OPUS_CELT_PVQ_ENCODE_H_P6 */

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

#ifndef CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P1
#define CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P1
#define CATS_OPUS_PREFIX_INVALID (-1)
#define CATS_OPUS_PREFIX_CAPACITY (-2)
#define CATS_OPUS_PREFIX_ENTROPY (-3)
#endif /* CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P1 */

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

#ifndef CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P3
#define CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P3


#endif /* CATS_NATIVE_OPUS_CELT_FRAME_PREFIX_ENCODE_H_P3 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_UNIFIED_H_P12
#define CATS_OPUS_UNIFIED_H_P12

/* ---- end cats_native_opus_celt_frame_prefix_encode.h ---- */


#endif /* CATS_OPUS_UNIFIED_H_P12 */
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

#ifndef CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P2
#define CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P2

/* Preserve original narrowband packet encoding semantics. */
static inline int cats_opus_celt_encode_mono_2p5ms_nb(
  const float *pcm, size_t samples, unsigned payload_bytes,
  float old_energy[42], uint8_t *packet, size_t capacity, size_t *written)
{
  return cats_opus_celt_encode_mono_2p5ms_profile(pcm, samples, payload_bytes,
         13u, old_energy, packet, capacity, written);
}
#endif /* CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P2 */

#ifndef CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P3
#define CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P3


#endif /* CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P3 */

#ifndef CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P4
#define CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P4

/* Single-call mono float PCM (48 kHz) -> Ogg Opus, without libopus.
 * The native encoder outputs CELT 2.5ms NB packet(s) of the selected size.
 * One extra frame flushes the 120-sample analysis delay. The Ogg Opus
 * pre-skip trims that delay, and the last granule trims final padding.
 * If dst==NULL, only determine required bytes; no input samples read.
 * The output is transactional, and each packet has an RFC 6716 TOC.
 * Up to one minute is supported by this one-shot API; callers needing
 * long-running recordings should segment or use the packet interface.
 */
static inline int cats_opus_encode_mono_ogg_nb2p5_f32(
  const float *pcm, size_t samples, unsigned payload_bytes, uint32_t serial,
  uint8_t *dst, size_t capacity, size_t *written)
{
  size_t blocks, count, i, k, total, one_page, pkbytes, got;
  cats_opus_packet *items = NULL;
  uint8_t *storage = NULL;
  float old_e[42] = {0}, previous[120] = {0}, window[240];
  int rc = -1;
  if (written) * written = 0;
  if (!written || !pcm || samples < 1u || samples > 48000u * 60u ||
      payload_bytes < 32u || payload_bytes > 160u)return -1;
  blocks = (samples + 119u) / 120u;
  count = blocks + 1u;
  one_page = cats_opus__ogg_page_size((size_t)payload_bytes + 1u);
  if (!one_page || count > (SIZE_MAX - 95u) / one_page)return -1;
  total = 95u+count * one_page;
  if (!dst) {
    *written = total;
    return 0;
  }
  if (capacity < total)return -2;
  for (i = 0; i < samples; i++)if (!isfinite(pcm[i]))return -1;
  if (count > SIZE_MAX / sizeof(*items) || count > SIZE_MAX / ((size_t)payload_bytes + 1u))return -1;
  pkbytes = count * ((size_t)payload_bytes + 1u);
  items = (cats_opus_packet*)malloc(count * sizeof(*items));
  storage = (uint8_t*)malloc(pkbytes);
  if (!items || !storage)goto cleanup;
  for (i = 0; i < count; i++) {
    for (k = 0; k < 120u; k++) {
      const size_t pos = i * 120u+k;
      const float x = pos < samples ? pcm[pos] : 0.f;
      window[k] = previous[k];
      window[120u+k] = x;
      previous[k] = x;
    }
    rc = cats_opus_celt_encode_mono_2p5ms_nb(window, 240u, payload_bytes,
         old_e, storage + i * ((size_t)payload_bytes + 1u), (size_t)payload_bytes + 1u, &got);
    if (rc)goto cleanup;
    items[i].data = storage + i * ((size_t)payload_bytes + 1u);
    items[i].bytes = got;
  }
  rc = cats_opus_ogg_mux(items, count, 1u, 120u, serial, 120u+(uint64_t)samples,
                         dst, capacity, written);
cleanup:
  free(items);
  free(storage);
  if (rc && written) * written = 0;
  return rc;
}
#endif /* CATS_NATIVE_OPUS_CELT_MONO_PACKET_ENCODE_H_P4 */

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

#ifndef CATS_NATIVE_OPUS_CELT_NB2P5_GROUP_ENCODE_H_P2
#define CATS_NATIVE_OPUS_CELT_NB2P5_GROUP_ENCODE_H_P2


#endif /* CATS_NATIVE_OPUS_CELT_NB2P5_GROUP_ENCODE_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_celt_nb2p5_group_encode.h ---- */

/* ---- inlined from cats_native_opus_celt_vbr_group_native.h ---- */
/* SPDX-License-Identifier: MIT
 * Native Opus CELT-only 2.5ms-subframe group with RFC 6716 code-3 VBR.
 * Builds standard 5/10/20ms MONO packets from individually entropy-coded
 * 2.5ms CELT frames with different byte budgets. The payloads are genuine
 * compressed CELT frames and decodable by libopus/FFmpeg. This is NOT a
 * generic LM=1/2/3 CELT or SILK/Hybrid encoder. No external codec SDK.
 */
#ifndef CATS_NATIVE_OPUS_CELT_VBR_GROUP_NATIVE_H
#define CATS_NATIVE_OPUS_CELT_VBR_GROUP_NATIVE_H

/* ---- inlined from cats_native_opus_celt_nb2p5_group_encode.h ---- */
/* dependency provided above: cats_native_opus_celt_nb2p5_group_encode.h */

/* ---- end cats_native_opus_celt_nb2p5_group_encode.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_celt_vbr_group_native.h ---- */

/* ---- inlined from cats_native_opus_celt_vbr_adaptive_native.h ---- */
/* SPDX-License-Identifier: MIT
 * Opus standard CELT 2.5 ms VBR packet: perceptual-energy-based byte budget.
 * Shares the validated frame writer of cats_native_opus_celt_vbr_group_native.h.
 * Not a SILK/Hybrid or general Opus encoder; mono CELT restricted subset.
 */
#ifndef CATS_NATIVE_OPUS_CELT_VBR_ADAPTIVE_NATIVE_H
#define CATS_NATIVE_OPUS_CELT_VBR_ADAPTIVE_NATIVE_H

/* ---- inlined from cats_native_opus_celt_vbr_group_native.h ---- */
/* dependency provided above: cats_native_opus_celt_vbr_group_native.h */

/* ---- end cats_native_opus_celt_vbr_group_native.h ---- */

#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CELT_STEREO_MULTISTREAM_ENCODE_H_P1
#define CATS_NATIVE_OPUS_CELT_STEREO_MULTISTREAM_ENCODE_H_P1

/* `energy` and `previous_pcm` contain independent per-channel states.
 * `samples_per_channel` is frames * 120. Failure is transactional: packet,
 * state arrays and *written (except the initial zero) are unchanged.
 * The first logical mono stream is self-delimiting per RFC 6716 Appendix B.
 */
static inline int cats_opus_celt_encode_stereo_profile2p5_group(
  const float *pcm, size_t samples_per_channel, unsigned frames, unsigned payload_bytes,
  unsigned end_band, float energy[2][42], float previous_pcm[2][120],
  uint8_t *packet, size_t capacity, size_t *written)
{
  float separated[2][960], new_energy[2][42], new_previous[2][120];
  uint8_t mono[2][1275], packed[2551];
  size_t i, mono_len, expected, needed;
  if (written) * written = 0;
  if (!pcm || !energy || !previous_pcm || !packet || !written ||
      (frames != 2u && frames != 4u && frames != 8u) ||
      samples_per_channel != (size_t)frames * 120u ||
      payload_bytes < 32u || payload_bytes > 160u ||
      (end_band != 13u && end_band != 17u && end_band != 19u && end_band != 21u))return -1;
  mono_len = 2u+(size_t)frames * payload_bytes;
  if (mono_len > 1275u)return -1;
  needed = 2u * mono_len + 1u;
  if (capacity < needed)return -2;
  for (i = 0; i < samples_per_channel; i++) {
    if (!isfinite(pcm[2u * i]) || !isfinite(pcm[2u * i + 1u]))return -1;
    separated[0][i] = pcm[2u * i];
    separated[1][i] = pcm[2u * i + 1u];
  }
  memcpy(new_energy, energy, sizeof(new_energy));
  memcpy(new_previous, previous_pcm, sizeof(new_previous));
  for (i = 0; i < 2u; i++) {
    expected = 0u;
    if (cats_opus_celt_encode_mono_profile2p5_group(
          separated[i], samples_per_channel, frames, payload_bytes,
          end_band, new_energy[i], new_previous[i], mono[i], sizeof(mono[i]), &expected) ||
        expected != mono_len || mono[i][0] != (uint8_t)((((end_band == 13u ? 16u : end_band == 17u ? 20u :
            end_band == 19u ? 24u : 28u) << 3u) | 3u)) || mono[i][1] != (uint8_t)frames)return -2;
  }
  /* Self-delimiting last-frame size follows the CBR code-3 header. */
  packed[0] = mono[0][0];
  packed[1] = mono[0][1];
  packed[2] = (uint8_t)payload_bytes;
  memcpy(packed + 3u, mono[0] + 2u, mono_len - 2u);
  memcpy(packed + mono_len + 1u, mono[1], mono_len);
  /* Verify the two independent streams are exactly delimited. */
  {
    uint8_t unpacked[1275];
    size_t consumed = 0u, decoded_bytes = 0u;
    if (cats_native_opus_ms_unpack(packed, needed, 1, unpacked, sizeof(unpacked), &consumed, &decoded_bytes) ||
        consumed != mono_len + 1u || decoded_bytes != mono_len ||
        memcmp(unpacked, mono[0], mono_len) ||
        cats_native_opus_ms_unpack(packed + consumed, needed - consumed, 0,
                                   unpacked, sizeof(unpacked), &consumed, &decoded_bytes) ||
        decoded_bytes != mono_len || consumed != mono_len ||
        memcmp(unpacked, mono[1], mono_len))return -2;
  }
  memcpy(packet, packed, needed);
  memcpy(energy, new_energy, sizeof(new_energy));
  memcpy(previous_pcm, new_previous, sizeof(new_previous));
  *written = needed;
  return 0;
}

/* Standard Ogg Opus mapping family 1, 2 output channels, 2 uncoupled
 * mono streams. Channel mapping [0,1] preserves L/R separately.
 * `samples_per_channel` is the number of stereo frames, NOT total floats.
 * Supports sizing with dst==NULL. Output untouched on capacity errors.
 * Nonempty streams <=60 s; no codec SDK, Ogg implementation is in-tree.
 */
static inline int cats_opus_encode_stereo_ogg_profile2p5_group_f32(
  const float *interleaved, size_t samples_per_channel,
  unsigned frames, unsigned payload_bytes, unsigned end_band, uint32_t serial,
  uint8_t *dst, size_t capacity, size_t *written)
{
  /* OpusHead version=1, channels=2, pre_skip=120, input_rate=48000,
   * gain=0, mapping_family=1, streams=2, coupled=0, mapping=[0,1]. */
  static const uint8_t head[23] = {
    'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1u, 2u, 120u, 0u,
    0x80u, 0xbbu, 0u, 0u, 0u, 0u, 1u, 2u, 0u, 0u, 1u
  };
  cats_opus_packet *packets = NULL;
  uint8_t *storage = NULL;
  float buf[1920], energy[2][42] = {{0}}, previous[2][120] = {{0}};
  size_t count, subframes, packet_len, needed, i, j, got, packet_size;
  int result = -1;
  if (written) * written = 0;
  if (!written || !interleaved || !samples_per_channel ||
      samples_per_channel > 48000u * 60u ||
      (frames != 2u && frames != 4u && frames != 8u) ||
      payload_bytes < 32u || payload_bytes > 160u ||
      (end_band != 13u && end_band != 17u && end_band != 19u && end_band != 21u))return -1;
  packet_len = 2u+(size_t)frames * payload_bytes;
  if (packet_len > 1275u)return -1;
  packet_size = 2u * packet_len + 1u;
  subframes = (samples_per_channel + 119u) / 120u+1u;
  count = (subframes + frames - 1u) / frames;
  if (!count || count > UINT32_MAX - 2u || count > SIZE_MAX / packet_size ||
      count > SIZE_MAX / sizeof(*packets))return -1;
  needed = cats_opus__ogg_page_size(sizeof(head)) + cats_opus__ogg_page_size(20u);
  if (!cats_opus__ogg_page_size(packet_size) ||
      count > (SIZE_MAX - needed) / cats_opus__ogg_page_size(packet_size))return -1;
  needed += count * cats_opus__ogg_page_size(packet_size);
  if (!dst) {
    *written = needed;
    return 0;
  }
  if (capacity < needed)return -2;
  for (i = 0; i < 2u * samples_per_channel; i++)if (!isfinite(interleaved[i]))return -1;
  packets = (cats_opus_packet*)malloc(count * sizeof(*packets));
  storage = (uint8_t*)malloc(count * packet_size);
  if (!packets || !storage)goto cleanup;
  for (i = 0; i < count; i++) {
    for (j = 0; j < (size_t)frames * 120u; j++) {
      size_t idx = i * (size_t)frames * 120u+j;
      buf[2u * j] = idx < samples_per_channel ? interleaved[2u * idx] : 0.f;
      buf[2u * j + 1u] = idx < samples_per_channel ? interleaved[2u * idx + 1u] : 0.f;
    }
    if (cats_opus_celt_encode_stereo_profile2p5_group(buf, (size_t)frames * 120u,
        frames, payload_bytes, end_band, energy, previous, storage + i * packet_size,
        packet_size, &got) || got != packet_size) {
      result = -2;
      goto cleanup;
    }
    packets[i].data = storage + i * packet_size;
    packets[i].bytes = packet_size;
  }
  result = cats_opus_ogg_mux_head(packets, count, head, sizeof(head), serial,
                                  120u+(uint64_t)samples_per_channel, dst, capacity, written);
cleanup:
  free(storage);
  free(packets);
  if (result && written) * written = 0;
  return result;
}
#endif /* CATS_NATIVE_OPUS_CELT_STEREO_MULTISTREAM_ENCODE_H_P1 */

#ifndef CATS_NATIVE_OPUS_CELT_STEREO_MULTISTREAM_ENCODE_H_P2
#define CATS_NATIVE_OPUS_CELT_STEREO_MULTISTREAM_ENCODE_H_P2


#endif /* CATS_NATIVE_OPUS_CELT_STEREO_MULTISTREAM_ENCODE_H_P2 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_UNIFIED_H_P13
#define CATS_OPUS_UNIFIED_H_P13

/* ---- end cats_native_opus_celt_stereo_multistream_encode.h ---- */


/* v742: public native PCM16/float Opus encoder with a unified call shape.
 * ISO C99, no libopus, no dlopen. Accepts any *finite* mono/stereo 48-kHz
 * signal (mono, stereo or 5.0/5.1/7.1), and uses the native CELT encoder, grouped
 * into RFC 6716 20-ms packets. It does not implement SILK/Hybrid, automatic
 * rate control, or an unrestricted/high-fidelity Opus encoder. Stereo is
 * mapping-family 1 with two independent mono streams (not coupled stereo).
 * The Ogg granule trims padding; sizing: dst==NULL and *written returned.
 * Output is committed only on full success. Input frames <= 60 seconds. */
#define CATS_OPUS_NATIVE_RATE 48000u
#endif /* CATS_OPUS_UNIFIED_H_P13 */

#ifndef CATS_OPUS_UNIFIED_H_P14
#define CATS_OPUS_UNIFIED_H_P14
#define CATS_OPUS_NATIVE_INVALID (-1)
#endif /* CATS_OPUS_UNIFIED_H_P14 */

#ifndef CATS_OPUS_UNIFIED_H_P15
#define CATS_OPUS_UNIFIED_H_P15
#define CATS_OPUS_NATIVE_CAPACITY (-2)


#endif /* CATS_OPUS_UNIFIED_H_P15 */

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

#ifndef CATS_OPUS_UNIFIED_H_P17
#define CATS_OPUS_UNIFIED_H_P17


#endif /* CATS_OPUS_UNIFIED_H_P17 */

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

#ifndef CATS_OPUS_UNIFIED_H_P19
#define CATS_OPUS_UNIFIED_H_P19


#endif /* CATS_OPUS_UNIFIED_H_P19 */

#ifndef CATS_OPUS_UNIFIED_H_P20
#define CATS_OPUS_UNIFIED_H_P20

/* v841: optional packet-level adaptive CELT rate control. Per-packet sizes
 * change the real encoded CELT bitstream, not metadata or container padding.
 * Predictors remain continuous between 20-ms packets. The simple amplitude
 * heuristic does not claim parity with libopus psychoacoustics/SILK/Hybrid.
 * Must be configured after opening and before the first PCM push. */
static inline int cats_opus_pcm_stream_enable_adaptive_vbr(
  cats_opus_pcm_stream *s, unsigned min_bytes, unsigned max_bytes,
  unsigned end_band)
{
  unsigned minimum;
  if (!s || !s->opened || s->finished || s->broken || s->input_frames ||
      s->output_frames || s->packets || s->filled ||
      (end_band != 13u && end_band != 17u && end_band != 19u && end_band != 21u) ||
      min_bytes > max_bytes || max_bytes > 96u ||
      (s->channel_allocation &&
       (min_bytes < s->channel_min_bytes || max_bytes > s->channel_max_bytes)))
    return CATS_OPUS_NATIVE_INVALID;
  minimum = end_band == 21u ? 56u : (end_band == 17u || end_band == 19u ? 48u : 32u);
  if (min_bytes < minimum)return CATS_OPUS_NATIVE_INVALID;
  s->adaptive_vbr = 1u;
  s->vbr_min_bytes = min_bytes;
  s->vbr_max_bytes = max_bytes;
  s->end_band = end_band;
  return 0;
}
#endif /* CATS_OPUS_UNIFIED_H_P20 */

#ifndef CATS_OPUS_UNIFIED_H_P21
#define CATS_OPUS_UNIFIED_H_P21


#endif /* CATS_OPUS_UNIFIED_H_P21 */

#ifndef CATS_OPUS_UNIFIED_H_P22
#define CATS_OPUS_UNIFIED_H_P22

/* v843: average bitrate control of the actual standalone CELT/Ogg payload.
 * 20-ms packets, each with 8 independent 2.5-ms CELT frames per channel.
 * No external SDK, no padding-only "bitrate" adjustment: the CELT frame
 * budget is changed, and the reservoir records the actual output size.
 * This is an approximate ABR controller, not reference-quality libopus VBR.
 * Nominal target must be representable with the chosen CELT min/max frame
 * sizes; the emitted OpusHeaders/Tags are not included in the target. */
static inline int cats_opus_pcm_stream_enable_target_bitrate(
  cats_opus_pcm_stream *s, unsigned target_bps, unsigned min_bytes,
  unsigned max_bytes, unsigned end_band)
{
  uint64_t lo, hi;
  unsigned overhead;
  if (!s || !s->opened || s->finished || s->broken || s->input_frames ||
      s->output_frames || s->packets || s->filled || !target_bps ||
      min_bytes > max_bytes || max_bytes > 96u)return CATS_OPUS_NATIVE_INVALID;
  overhead = 2u * s->channels + (s->channels - 1u);
  lo = ((uint64_t)overhead + 8u * s->channels * min_bytes) * 400u;
  hi = ((uint64_t)overhead + 8u * s->channels * max_bytes) * 400u;
  if ((uint64_t)target_bps < lo || (uint64_t)target_bps > hi)return CATS_OPUS_NATIVE_INVALID;
  if (cats_opus_pcm_stream_enable_adaptive_vbr(s, min_bytes, max_bytes, end_band))
    return CATS_OPUS_NATIVE_INVALID;
  s->adaptive_vbr = 3u;
  s->vbr_target_bps = target_bps;
  s->vbr_balance_bits = 0;
  s->vbr_fraction = 0u;
  return 0;
}
#endif /* CATS_OPUS_UNIFIED_H_P22 */

#ifndef CATS_OPUS_UNIFIED_H_P23
#define CATS_OPUS_UNIFIED_H_P23


#endif /* CATS_OPUS_UNIFIED_H_P23 */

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

#ifndef CATS_OPUS_UNIFIED_H_P25
#define CATS_OPUS_UNIFIED_H_P25


#endif /* CATS_OPUS_UNIFIED_H_P25 */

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

#ifndef CATS_OPUS_UNIFIED_H_P27
#define CATS_OPUS_UNIFIED_H_P27


#endif /* CATS_OPUS_UNIFIED_H_P27 */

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

#ifndef CATS_OPUS_UNIFIED_H_P29
#define CATS_OPUS_UNIFIED_H_P29

#endif /* CATS_OPUS_UNIFIED_H_P29 */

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

#ifndef CATS_OPUS_HQ_ABR_V846_P1
#define CATS_OPUS_HQ_ABR_V846_P1
/* Native PCM 8..192kHz -> band-limited 48kHz -> bitrate-controlled CELT/Ogg.
 * Configure immediately after cats_opus_hq_stream_open(), before any push.
 * The already existing 32-tap HQ resampler keeps chunk boundaries identical;
 * the ABR controller changes real CELT packet bytes. Not SILK/Hybrid. */
static inline int cats_opus_hq_stream_enable_target_bitrate(
  cats_opus_hq_stream *s, unsigned target_bps, unsigned min_celt_bytes,
  unsigned max_celt_bytes, unsigned end_band)
{
  if (!s || !s->opened || s->finished || s->broken || s->received || s->emitted)
    return CATS_OPUS_NATIVE_INVALID;
  return cats_opus_pcm_stream_enable_target_bitrate(&s->core, target_bps,
         min_celt_bytes, max_celt_bytes, end_band);
}
#endif /* CATS_OPUS_HQ_ABR_V846_P1 */

#ifndef CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P2
#define CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P2

static inline int cats_opus_hq_stream_push_f32(cats_opus_hq_stream *s,
    const float *pcm, size_t frames)
{
  return cats_opus_hq_stream__push(s, pcm, frames, 0);
}
#endif /* CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P2 */

#ifndef CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P3
#define CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P3


#endif /* CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P3 */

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

#ifndef CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P5
#define CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P5


#endif /* CATS_NATIVE_OPUS_RESAMPLE_HQ_H_P5 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_opus_pcm_be_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v753: big-endian packed PCM16/24/32 -> native restricted-CELT Ogg Opus.
 * Includes no codec SDK, and accepts unaligned input. All dimensions are
 * expressed in interleaved *frames*, not individual channel samples.
 * The stream must have been opened as float (s16=0). This API shares the
 * underlying windowed-sinc resampling and 1..8-channel encoder.
 */
#ifndef CATS_NATIVE_OPUS_PCM_BE_NATIVE_H
#define CATS_NATIVE_OPUS_PCM_BE_NATIVE_H
#include <stdint.h>
#include <stddef.h>


#endif

/* ---- end cats_native_opus_resample_hq.h ---- */

/* ---- inlined from cats_native_opus_packet_dynamic_vbr_native.h ---- */
/* SPDX-License-Identifier: MIT
 * Native standard Ogg Opus CELT-only mono VBR with varying packet sizes.
 * Unlike cats_native_opus_celt_vbr_adaptive_native.h, THIS also adjusts each
 * packet's total payload budget to the PCM signal. Restricted 2.5-ms
 * CELT frame codec, NOT a generic SILK/Hybrid or full Opus encoder.
 */
#ifndef CATS_NATIVE_OPUS_PACKET_DYNAMIC_VBR_NATIVE_H
#define CATS_NATIVE_OPUS_PACKET_DYNAMIC_VBR_NATIVE_H

/* ---- inlined from cats_native_opus_celt_vbr_adaptive_native.h ---- */
/* dependency provided above: cats_native_opus_celt_vbr_adaptive_native.h */

/* ---- end cats_native_opus_celt_vbr_adaptive_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_packet_dynamic_vbr_native.h ---- */

/* ---- inlined from cats_native_opus_packet_abr_native.h ---- */
/* SPDX-License-Identifier: MIT
 * v808: also supports one 2.5ms CELT frame per ABR packet.
 * SDK-free mono CELT profile 2.5ms, variable-size RFC 6716 packets with
 * a bounded byte reservoir, aimed at an approximate average bit budget.
 * Not generic SILK/Hybrid encoding, not a psychoacoustic quality guarantee.
 */
#ifndef CATS_NATIVE_OPUS_PACKET_ABR_NATIVE_H
#define CATS_NATIVE_OPUS_PACKET_ABR_NATIVE_H

/* ---- inlined from cats_native_opus_packet_dynamic_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_packet_dynamic_vbr_native.h */

/* ---- end cats_native_opus_packet_dynamic_vbr_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_packet_abr_native.h ---- */

/* ---- inlined from cats_native_opus_surround_vbr_native.h ---- */
/* SPDX-License-Identifier: MIT
 * Native restricted CELT 20ms surround packet VBR, Ogg mapping family 1.
 * Uncoupled channel streams; 3..8 channels, not SILK/Hybrid or coupled CELT.
 * Independent packet budgets per channel, with self-delimiting stream sizes.
 */
#ifndef CATS_NATIVE_OPUS_SURROUND_VBR_NATIVE_H
#define CATS_NATIVE_OPUS_SURROUND_VBR_NATIVE_H

/* ---- inlined from cats_native_opus_packet_dynamic_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_packet_dynamic_vbr_native.h */

/* ---- end cats_native_opus_packet_dynamic_vbr_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_surround_vbr_native.h ---- */

/* ---- inlined from cats_native_opus_surround_rate_vbr_native.h ---- */
/* SPDX-License-Identifier: MIT
 * Native PCM 8..48kHz to family-1 Ogg Opus 3..8ch restricted CELT VBR.
 * Uses 32-tap, DC-normalized windowed-sinc resampling (no libsamplerate).
 * 48-kHz input is passed through without changing its bitstream.
 * Does NOT implement SILK/Hybrid or coupled CELT.
 */
#ifndef CATS_NATIVE_OPUS_SURROUND_RATE_VBR_NATIVE_H
#define CATS_NATIVE_OPUS_SURROUND_RATE_VBR_NATIVE_H

/* ---- inlined from cats_native_opus_surround_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_surround_vbr_native.h */

/* ---- end cats_native_opus_surround_vbr_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_surround_rate_vbr_native.h ---- */

/* v771: 8..48-kHz interleaved signed PCM16 to 3..8 channel native Ogg VBR. */

/* ---- inlined from cats_native_opus_surround_s16_vbr_native.h ---- */
/* SPDX-License-Identifier: MIT
 * v771: interleaved signed PCM16 -> native 3..8 channel Ogg Opus VBR.
 * No libopus/libsamplerate or external runtime. The underlying encoder is
 * the project's restricted 2.5-ms CELT profile (NOT SILK/Hybrid).
 */
#ifndef CATS_NATIVE_OPUS_SURROUND_S16_VBR_NATIVE_H
#define CATS_NATIVE_OPUS_SURROUND_S16_VBR_NATIVE_H

/* ---- inlined from cats_native_opus_surround_rate_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_surround_rate_vbr_native.h */

/* ---- end cats_native_opus_surround_rate_vbr_native.h ---- */

#include <stdint.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_surround_s16_vbr_native.h ---- */

/* ---- inlined from cats_native_opus_surround_pcm_vbr_native.h ---- */
/* SPDX-License-Identifier: MIT
 * v773: packed little- or big-endian PCM 16/24/32-bit -> restricted CELT multistream
 * VBR Ogg Opus, 3..8 channels and 8..48 kHz.  Conversion is performed in
 * native C99, without libopus/libsamplerate/libogg. NOT SILK/Hybrid.
 */
#ifndef CATS_NATIVE_OPUS_SURROUND_PCM_VBR_NATIVE_H
#define CATS_NATIVE_OPUS_SURROUND_PCM_VBR_NATIVE_H

/* ---- inlined from cats_native_opus_surround_s16_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_surround_s16_vbr_native.h */

/* ---- end cats_native_opus_surround_s16_vbr_native.h ---- */

#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_surround_pcm_vbr_native.h ---- */

/* ---- inlined from cats_native_opus_pcm_all_channels_native.h ---- */
/* SPDX-License-Identifier: MIT
 * All-channel PCM16/24/32 input to SDK-free, restricted RFC 6716 Ogg Opus.
 * 1/2 channels: 8..48kHz with 32-tap sinc resampling into CELT 2.5-ms
 * grouped frames; 3..8 channels: native resampling and uncoupled
 * mapping-family-1 CELT. Ogg input-rate hint records original PCM rate.
 * NOT a general SILK/Hybrid or full CELT implementation.
 */
#ifndef CATS_NATIVE_OPUS_PCM_ALL_CHANNELS_NATIVE_H
#define CATS_NATIVE_OPUS_PCM_ALL_CHANNELS_NATIVE_H

/* ---- inlined from cats_native_opus_surround_pcm_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_surround_pcm_vbr_native.h */

/* ---- end cats_native_opus_surround_pcm_vbr_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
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

#ifndef CATS_NATIVE_OPUS_WAV_NATIVE_H_P1
#define CATS_NATIVE_OPUS_WAV_NATIVE_H_P1


#endif /* CATS_NATIVE_OPUS_WAV_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_wav_native.h ---- */

/* ---- inlined from cats_native_opus_packed_stream_native.h ---- */
/* SPDX-License-Identifier: MIT
 * v777: bounded-memory PCM -> Ogg Opus, SDK-free restricted CELT profile.
 * Pushes up to 256 source frames at a time, no full-file PCM conversion or
 * compressed output allocation.  Signed PCM: 16/24/32; IEEE float: 32/64.
 * Packed samples may be little- or big-endian.  1..8 channels, 8..48 kHz.
 * A sink can have already received pages on a later invalid sample/error.
 * Output is standard Ogg Opus, but the codec profile is restricted CELT.
 */
#ifndef CATS_NATIVE_OPUS_PACKED_STREAM_NATIVE_H
#define CATS_NATIVE_OPUS_PACKED_STREAM_NATIVE_H

/* ---- inlined from cats_wav.h ---- */
/* dependency provided above: cats_wav.h */

/* ---- end cats_wav.h ---- */

#include <math.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_packed_stream_native.h ---- */

/* ---- inlined from cats_native_opus_stream_tags_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v778: standards-conforming RFC 7845 OpusTags metadata for native
 * PCM->Ogg Opus streaming. No libopus/libogg SDK required.
 * The user callback is invoked synchronously during open and receives
 * OpusHead followed by a complete OpusTags page. It may have received the
 * header if a later sink error occurs. The current one-page implementation
 * intentionally limits total comment data to 4 KiB.
 */
#ifndef CATS_NATIVE_OPUS_STREAM_TAGS_NATIVE_H
#define CATS_NATIVE_OPUS_STREAM_TAGS_NATIVE_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_stream_tags_native.h ---- */

/* ---- inlined from cats_native_opus_tags_pages_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v779: RFC7845 OpusTags spanning multiple Ogg pages without libogg.
 * Unlike the legacy one-page tags path, comments can total 1 MiB.
 * Continuation, packet termination, CRC, granule and the subsequent audio
 * page sequence numbers are all emitted by this native C99 implementation.
 */
#ifndef CATS_NATIVE_OPUS_TAGS_PAGES_NATIVE_H
#define CATS_NATIVE_OPUS_TAGS_PAGES_NATIVE_H
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_tags_pages_native.h ---- */

/* ---- inlined from cats_native_opus_hq_tags_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v780: combine band-limited streaming PCM resampling with arbitrary-sized
 * RFC 7845 OpusTags. The original sample rate remains in OpusHead. The
 * restricted CELT encoder is unchanged. No libopus, libogg, or DSP SDK.
 */
#ifndef CATS_NATIVE_OPUS_HQ_TAGS_NATIVE_H
#define CATS_NATIVE_OPUS_HQ_TAGS_NATIVE_H
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_hq_tags_native.h ---- */

/* ---- inlined from cats_native_opus_vbr_stream_native.h ---- */
/* SPDX-License-Identifier: MIT
 * v782: constant-memory standard Ogg Opus CELT-only variable-rate PCM stream.
 * Real RFC6716 code-3 CELT packets, not proprietary frames. The in-tree
 * 2.5ms CELT encoder remains restricted; no SILK/Hybrid and no coupling.
 * FFmpeg/libopus are used for optional tests only, never linked.
 */
#ifndef CATS_NATIVE_OPUS_VBR_STREAM_NATIVE_H
#define CATS_NATIVE_OPUS_VBR_STREAM_NATIVE_H

/* ---- inlined from cats_native_opus_packet_dynamic_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_packet_dynamic_vbr_native.h */

/* ---- end cats_native_opus_packet_dynamic_vbr_native.h ---- */

#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_vbr_stream_native.h ---- */

/* ---- inlined from cats_native_opus_surround_vbr_stream_native.h ---- */
/* SPDX-License-Identifier: MIT
 * v783: native constant-memory 2..8 channel CELT-only variable-rate Ogg
 * Opus encoder. Each channel is an independent Opus stream using RFC7845
 * mapping family 1 (zero coupled streams). This is NOT unrestricted Opus,
 * SILK, hybrid, nor a psychoacoustically optimized surround encoder.
 */
#ifndef CATS_NATIVE_OPUS_SURROUND_VBR_STREAM_NATIVE_H
#define CATS_NATIVE_OPUS_SURROUND_VBR_STREAM_NATIVE_H

/* ---- inlined from cats_native_opus_surround_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_surround_vbr_native.h */

/* ---- end cats_native_opus_surround_vbr_native.h ---- */

#include <math.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


/* Delayed last packet enables accurate final Ogg granule trim. */


#ifdef __cplusplus
}
#endif
#endif

#ifndef CATS_OPUS_SURROUND_BITRATE_V812
#define CATS_OPUS_SURROUND_BITRATE_V812


#endif /* CATS_OPUS_SURROUND_BITRATE_V812 */

/* ---- end cats_native_opus_surround_vbr_stream_native.h ---- */

/* ---- inlined from cats_native_opus_surround_hq_vbr_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v784: bounded-memory band-limited resampling, 8..192 kHz interleaved
 * PCM -> 48-kHz 2..8-channel native CELT-only variable-rate Ogg Opus.
 * High-rate resampling consumes all 64 taps (v796 fix).
 * Per-channel independent streams; this is NOT a generic SILK/Hybrid encoder
 * or a perceptually optimized surround encoder. FFmpeg is test-only.
 */
#ifndef CATS_NATIVE_OPUS_SURROUND_HQ_VBR_NATIVE_H
#define CATS_NATIVE_OPUS_SURROUND_HQ_VBR_NATIVE_H

/* ---- inlined from cats_native_opus_surround_vbr_stream_native.h ---- */
/* dependency provided above: cats_native_opus_surround_vbr_stream_native.h */

/* ---- end cats_native_opus_surround_vbr_stream_native.h ---- */

#include <math.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_surround_hq_vbr_native.h ---- */

/* ---- inlined from cats_native_opus_surround_hq_packed_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v785: bounded-memory packed PCM -> native CELT VBR multistream Ogg Opus.
 * Source sampling 8..192kHz, channels 2..8; signed PCM16/24/32 or
 * IEEE 32/64; LE or BE. Codec profile is restricted CELT, NOT SILK/Hybrid.
 */
#ifndef CATS_NATIVE_OPUS_SURROUND_HQ_PACKED_NATIVE_H
#define CATS_NATIVE_OPUS_SURROUND_HQ_PACKED_NATIVE_H

/* ---- inlined from cats_native_opus_surround_hq_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_surround_hq_vbr_native.h */

/* ---- end cats_native_opus_surround_hq_vbr_native.h ---- */

#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_surround_hq_packed_native.h ---- */

/* ---- inlined from cats_native_opus_mono_hq_vbr_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v786: genuine RFC6716 CELT-only mono Ogg Opus from arbitrary-rate PCM.
 * Reuses native packet VBR encoder and 32-tap anti-aliasing resampler.
 * Unlike the surround API this emits mapping family 0, channels=1.
 * Codec limitation: restricted CELT 2.5ms analysis, no SILK/Hybrid.
 * No external encoder, resampler, FFmpeg runtime, or libopus SDK.
 */
#ifndef CATS_NATIVE_OPUS_MONO_HQ_VBR_NATIVE_H
#define CATS_NATIVE_OPUS_MONO_HQ_VBR_NATIVE_H

/* ---- inlined from cats_native_opus_vbr_stream_native.h ---- */
/* dependency provided above: cats_native_opus_vbr_stream_native.h */

/* ---- end cats_native_opus_vbr_stream_native.h ---- */

#include <math.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_mono_hq_vbr_native.h ---- */

/* ---- inlined from cats_native_opus_pcm_vbr_unified_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v787: Unified caller-facing SDK-free PCM -> Ogg Opus stream (1..8 ch).
 * 8..192 kHz, packed signed PCM16/24/32 and IEEE float32/64 LE/BE.
 * low/high budgets are bytes per 2.5-ms CELT unit, 32..159 (mono
 * core uses their 20-ms equivalents, capped at 1271).
 * Actual standard CELT-only Opus packets; SILK/Hybrid remains unsupported.
 */
#ifndef CATS_NATIVE_OPUS_PCM_VBR_UNIFIED_NATIVE_H
#define CATS_NATIVE_OPUS_PCM_VBR_UNIFIED_NATIVE_H

/* ---- inlined from cats_native_opus_mono_hq_vbr_native.h ---- */
/* dependency provided above: cats_native_opus_mono_hq_vbr_native.h */

/* ---- end cats_native_opus_mono_hq_vbr_native.h ---- */

/* ---- inlined from cats_native_opus_surround_hq_packed_native.h ---- */
/* dependency provided above: cats_native_opus_surround_hq_packed_native.h */

/* ---- end cats_native_opus_surround_hq_packed_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_pcm_vbr_unified_native.h ---- */

/* ---- inlined from cats_native_opus_planar_pcm_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v789 native planar (per-channel) floating PCM -> existing 1..8 channel
 * streaming CELT/Ogg encoder. No libopus. Entire caller chunk is preflighted
 * before any stream mutation; conversion storage is <= 128*8 floats.
 */
#ifndef CATS_NATIVE_OPUS_PLANAR_PCM_NATIVE_H
#define CATS_NATIVE_OPUS_PLANAR_PCM_NATIVE_H
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_planar_pcm_native.h ---- */

/* ---- inlined from cats_native_opus_planar_packed_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Opus: planar strided PCM16/24/32 or float32/64 -> native Ogg Opus.
 * Uses a bounded 128-frame intermediate buffer and the real CELT encoder.
 */
#ifndef CATS_NATIVE_OPUS_PLANAR_PACKED_NATIVE_H
#define CATS_NATIVE_OPUS_PLANAR_PACKED_NATIVE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_PLANAR_PACKED_NATIVE_H_P1
#define CATS_NATIVE_PCM_PLANAR_PACKED_NATIVE_H_P1
/* Returns zero only when every plane has the specified frames and all
 * floating samples are finite. Does not touch source or destination data. */
static inline int cats_pcm_planar_packed_preflight(
  const uint8_t *const planes[8], const size_t capacities[8],
  const size_t strides[8], unsigned channels, size_t frames,
  unsigned bits, unsigned big_endian, unsigned ieee_float)
{
  size_t bps;
  unsigned c;
  if (!planes || !capacities || !strides || !channels || channels > 8u ||
      big_endian > 1u || ieee_float > 1u ||
      (ieee_float ? (bits != 32u && bits != 64u) : (bits != 16u && bits != 24u && bits != 32u)))return -1;
  bps = bits / 8u;
  for (c = 0u; c < channels; c++) {
    size_t i;
    if (!frames)continue;
    if (!planes[c] || strides[c] < bps ||
        (frames - 1u) > (SIZE_MAX - bps) / strides[c] ||
        (frames - 1u) * strides[c] + bps > capacities[c])return -1;
    if (ieee_float)for (i = 0u; i < frames; i++) {
        const uint8_t *p = planes[c] + i * strides[c];
        uint64_t raw = 0u;
        unsigned j;
        double v;
        for (j = 0u; j < bps; j++)raw |= (uint64_t)p[big_endian ? bps - 1u-j : j] << (8u * j);
        if (bits == 32u) {
          uint32_t u = (uint32_t)raw;
          float f;
          memcpy(&f, &u, sizeof(f));
          v = f;
        } else memcpy(&v, &raw, sizeof(v));
        if (!isfinite(v))return -1;
      }
  }
  return 0;
}

static inline void cats_pcm_planar_packed_interleave(
  const uint8_t *const planes[8], const size_t strides[8],
  unsigned channels, size_t first, size_t frames, unsigned bits,
  uint8_t *dst)
{
  size_t k;
  unsigned c;
  size_t bps = bits / 8u;
  for (k = 0u; k < frames; k++)for (c = 0u; c < channels; c++)
      memcpy(dst + (k * channels + c) * bps, planes[c] + (first + k) * strides[c], bps);
}
#endif /* CATS_NATIVE_PCM_PLANAR_PACKED_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_pcm_planar_packed_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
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

#ifndef CATS_NATIVE_OPUS_BYTE_CHUNKS_NATIVE_H_P1
#define CATS_NATIVE_OPUS_BYTE_CHUNKS_NATIVE_H_P1


#endif /* CATS_NATIVE_OPUS_BYTE_CHUNKS_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_UNIFIED_H_P30
#define CATS_OPUS_UNIFIED_H_P30

/* ---- end cats_native_opus_byte_chunks_native.h ---- */

/* v803: high-rate WAV PCM/IEEE float to standard Ogg Opus CELT VBR. */
/* v813: RFC 6716 lossless re-packetization of native CELT packets.
 * Splits already encoded packets into individual frames, then assembles 2..48
 * frames into one valid code-1/2/3 Opus packet (max 120ms). Thus two 20ms
 * CELT packets can form a standard 40ms packet without re-encoding PCM.
 * All sources must share the TOC configuration, channel flag and duration.
 * This is an actual codec packet operation, not a new container format.
 * Preflight is transactional for invalid/capacity errors. */
static inline int cats_opus_repacketize(const cats_opus_packet *src,
                                        unsigned count, uint8_t *dst, size_t capacity, size_t *written)
{
  cats_native_opus_frame_view frame[CATS_NATIVE_OPUS_MAX_FRAMES];
  size_t payload = 0u, overhead = 2u, bytes, at = 0u, i, j;
  unsigned samples = 0u, frame_count = 0u, config = 0u, cbrrun = 1u;
  if (written) * written = 0u;
  if (!written || !src || count < 2u || count > 48u)return CATS_OPUS_OGG_INVALID;
  for (i = 0u; i < count; i++) {
    cats_native_opus_frame_views view;
    unsigned dur, nframes;
    if (!src[i].data || src[i].bytes < 2u || src[i].bytes > 65024u ||
        cats_native_opus_split_packet(src[i].data, src[i].bytes, &view) ||
        cats_native_opus_packet_samples(src[i].data, src[i].bytes, &dur, &nframes) ||
        frame_count > CATS_NATIVE_OPUS_MAX_FRAMES - view.count)return CATS_OPUS_OGG_INVALID;
    if (!i) {
      config = src[i].data[0] & 0xfcu;
      samples = view.samples_per_frame;
    } else if ((src[i].data[0] & 0xfcu) != config || view.samples_per_frame != samples)
      return CATS_OPUS_OGG_INVALID;
    for (j = 0u; j < view.count; j++) {
      size_t n = view.frame[j].bytes;
      if (!view.frame[j].data || !n || n > 1275u || payload > SIZE_MAX - n)
        return CATS_OPUS_OGG_INVALID;
      if (frame_count && n != frame[0].bytes)cbrrun = 0u;
      frame[frame_count++] = view.frame[j];
      payload += n;
    }
  }
  if (frame_count < 2u || samples > 5760u / frame_count)return CATS_OPUS_OGG_INVALID;
  if (frame_count == 2u) {
    if (cbrrun)overhead = 1u;
    else overhead = 1u+(frame[0].bytes < 252u ? 1u : 2u);
  } else {
    overhead = 2u;
    if (!cbrrun)for (i = 0u; i < frame_count - 1u; i++) {
        unsigned n = frame[i].bytes;
        if (overhead > SIZE_MAX - (n < 252u ? 1u : 2u))return CATS_OPUS_OGG_INVALID;
        overhead += n < 252u ? 1u : 2u;
      }
  }
  if (payload > SIZE_MAX - overhead)return CATS_OPUS_OGG_INVALID;
  bytes = overhead + payload;
  if (bytes > 65024u)return CATS_OPUS_OGG_INVALID;
  *written = bytes;
  if (!dst)return CATS_OPUS_OGG_OK;
  if (capacity < bytes)return CATS_OPUS_OGG_CAPACITY;
  for (i = 0u; i < frame_count; i++) {
    uintptr_t a = (uintptr_t)frame[i].data, b = (uintptr_t)dst;
    if ((a <= b && b - a < frame[i].bytes) || (b < a && a - b < bytes))
      return CATS_OPUS_OGG_INVALID;
  }
  if (frame_count == 2u) {
    dst[at++] = (uint8_t)(config | (cbrrun ? 1u : 2u));
    if (!cbrrun) {
      unsigned n = frame[0].bytes;
      if (n < 252u)dst[at++] = (uint8_t)n;
      else {
        dst[at++] = (uint8_t)(252u+(n - 252u) % 4u);
        dst[at++] = (uint8_t)((n - 252u) / 4u);
      }
    }
  } else {
    dst[at++] = (uint8_t)(config | 3u);
    dst[at++] = (uint8_t)((cbrrun ? 0u : 0x80u) | frame_count);
    if (!cbrrun)for (i = 0u; i < frame_count - 1u; i++) {
        unsigned n = frame[i].bytes;
        if (n < 252u)dst[at++] = (uint8_t)n;
        else {
          dst[at++] = (uint8_t)(252u+(n - 252u) % 4u);
          dst[at++] = (uint8_t)((n - 252u) / 4u);
        }
      }
  }
  for (i = 0u; i < frame_count; i++) {
    memcpy(dst + at, frame[i].data, frame[i].bytes);
    at += frame[i].bytes;
  }
  return at == bytes ? CATS_OPUS_OGG_OK : CATS_OPUS_OGG_INVALID;
}


#endif /* CATS_OPUS_UNIFIED_H_P30 */

#ifndef CATS_OPUS_ADAPTIVE_GROUP_V816
#define CATS_OPUS_ADAPTIVE_GROUP_V816

#endif

#ifndef CATS_OPUS_UNIFIED_H_P31
#define CATS_OPUS_UNIFIED_H_P31


#endif /* CATS_OPUS_UNIFIED_H_P31 */

/* ---- inlined from cats_native_opus_wav_vbr_stream_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v803: SDK-free RIFF/WAVE PCM8/16/24/32 and float32/64 directly to native
 * Ogg Opus CELT VBR, with 2.5/5/10/20-ms packets and 8..192-kHz input.
 * WAVEFORMATEXTENSIBLE is supported when all container bits are valid;
 * channel order is preserved and multistream mapping is selected by codec.
 * No whole-wave temporary PCM buffer. Valid PCM bits may be smaller than
 * the storage word if the unused low-order padding bits are zero.
 * The entire float input is validated
 * before the first Ogg callback, but callback errors can leave partial output.
 * Does NOT implement Opus SILK/Hybrid or unrestricted CELT.
 */
#ifndef CATS_NATIVE_OPUS_WAV_VBR_STREAM_NATIVE_H
#define CATS_NATIVE_OPUS_WAV_VBR_STREAM_NATIVE_H

/* ---- inlined from cats_wav.h ---- */
/* dependency provided above: cats_wav.h */

/* ---- end cats_wav.h ---- */

/* ---- inlined from cats_native_opus_pcm_vbr_unified_native.h ---- */
/* dependency provided above: cats_native_opus_pcm_vbr_unified_native.h */

/* ---- end cats_native_opus_pcm_vbr_unified_native.h ---- */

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
/* v756: Q12 SILK LPC analysis from PCM16 (not a SILK packet encoder). */

/* ---- inlined from cats_native_opus_silk_lpc_analyze_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Native PCM -> SILK-style short-term LPC analysis primitive for a future
 * Opus SILK encoder. No SILK entropy-coded packet is generated here.
 * Uses regularized Levinson-Durbin autocorrelation and Q12 coefficients.
 */
#ifndef CATS_NATIVE_OPUS_SILK_LPC_ANALYZE_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_LPC_ANALYZE_NATIVE_H
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_lpc_analyze_native.h ---- */

/* v757: native CELP open-loop pitch analysis, not a codec packet. */

/* ---- inlined from cats_native_opus_silk_pitch_search_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Native open-loop lag analysis for the future SILK adaptive codebook.
 * This is analysis only: no Opus SILK bitstream or rate-control data is emitted.
 */
#ifndef CATS_NATIVE_OPUS_SILK_PITCH_SEARCH_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_PITCH_SEARCH_NATIVE_H
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_pitch_search_native.h ---- */

/* v758: 5-tap SILK long-term predictor analysis (no SILK packet writer). */

/* ---- inlined from cats_native_opus_silk_ltp5_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * SDK-free 5-tap open-loop LTP analysis for the SILK encoder front end.
 * This fits an adaptive excitation predictor; it does NOT emit a SILK packet,
 * choose one of the normative LTP codebooks, or implement NSQ/range coding.
 */
#ifndef CATS_NATIVE_OPUS_SILK_LTP5_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_LTP5_NATIVE_H
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_ltp5_native.h ---- */

/* v759: SDK-free state-consistent SILK scalar NSQ encode/decode stage. */

/* ---- inlined from cats_native_opus_silk_nsq_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * SILK encoder-side noise-shaping quantiser (scalar, state-consistent).
 * Uses quantised RECONSTRUCTED excitation as both short-term LPC history
 * and 5-tap LTP history; no signal lookahead or decoder-side untransmitted
 * source samples. Actual SILK uses a far richer delayed-decision NSQ,
 * spectral shaping, NLSF/LTP VQ and range-coded pulse symbols. This is a
 * functional PCM-to-pulses-to-PCM stage, NOT a standards-compliant packet.
 */
#ifndef CATS_NATIVE_OPUS_SILK_NSQ_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_NSQ_NATIVE_H
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_nsq_native.h ---- */

/* v760: SDK-free chunk-continuous SILK NSQ front end (not packet encoding). */

/* ---- inlined from cats_native_opus_silk_nsq_stream_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * SILK encoder-front-end NSQ with reconstructed-sample history across PCM
 * chunks. This is NOT a SILK packet/range coder: pulses remain signed PCM-like
 * quantized residuals, and coefficients must be transmitted separately.
 */
#ifndef CATS_NATIVE_OPUS_SILK_NSQ_STREAM_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_NSQ_STREAM_NATIVE_H

/* ---- inlined from cats_native_opus_silk_nsq_native.h ---- */
/* dependency provided above: cats_native_opus_silk_nsq_native.h */

/* ---- end cats_native_opus_silk_nsq_native.h ---- */

#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_nsq_stream_native.h ---- */

/* v761: stabilized SILK-side LPC analysis; packet entropy remains pending. */

/* ---- inlined from cats_native_opus_silk_lpc_stable_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Native SILK-front-end LPC analysis for PCM16. Levinson-Durbin prediction,
 * diagonal loading, reflection clipping and bandwidth expansion produce
 * stable LPC filters. This is NOT an Opus SILK packet/NLSF encoder: quantised
 * LPC coefficients still need normative NLSF conversion and entropy coding.
 */
#ifndef CATS_NATIVE_OPUS_SILK_LPC_STABLE_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_LPC_STABLE_NATIVE_H
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_lpc_stable_native.h ---- */

/* v762: RFC 6716 SILK pulse entropy writer, no complete frame packet. */

/* ---- inlined from cats_native_opus_silk_pulse_encode_native.h ---- */
/* SPDX-License-Identifier: MIT
 * Opus SILK excitation entropy writer (RFC 6716 section 4.2.7).
 * Encodes a restricted but genuine SILK excitation substream: rate level,
 * per-shell pulse counts, recursive shell splits, and signed pulses.
 * Requires a range encoder positioned after SILK frame parameters; does NOT
 * generate a full SILK frame, LTP/NLSF indices or Opus packets.
 * PDF/codebook data is shared with the native SILK entropy decoder.
 */
#ifndef CATS_NATIVE_OPUS_SILK_PULSE_ENCODE_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_PULSE_ENCODE_NATIVE_H

/* ---- end cats_native_opus_silk_entropy.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_pulse_encode_native.h ---- */

/* v763: PCM -> RFC6716 SILK excitation entropy substream, not full packet. */

/* ---- inlined from cats_native_opus_silk_excitation_bridge_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Connect a PCM16 SILK NSQ front end to RFC 6716 shell/pulse entropy.
 * This is an excitation SUBSTREAM, NOT an Opus packet: rate indices, LPC,
 * pitch/LTP, and step are still side information and must be coded in a
 * complete SILK frame implementation. No external libopus is used.
 */
#ifndef CATS_NATIVE_OPUS_SILK_EXCITATION_BRIDGE_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_EXCITATION_BRIDGE_NATIVE_H

/* ---- inlined from cats_native_opus_silk_nsq_stream_native.h ---- */
/* dependency provided above: cats_native_opus_silk_nsq_stream_native.h */

/* ---- end cats_native_opus_silk_nsq_stream_native.h ---- */

/* ---- inlined from cats_native_opus_silk_pulse_encode_native.h ---- */
/* dependency provided above: cats_native_opus_silk_pulse_encode_native.h */

/* ---- end cats_native_opus_silk_pulse_encode_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_excitation_bridge_native.h ---- */

/* v764: analyzed SILK LPC/LTP -> excitation entropy; side information is not a packet. */

/* ---- inlined from cats_native_opus_silk_frontend_bridge_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Native 8/12/16kHz mono SILK analysis -> NSQ -> RFC SILK excitation range
 * payload. Analysis side information is returned to the caller and MUST be
 * encoded through normative NLSF/LTP/voicing/frame syntax before this can
 * become a valid Opus SILK packet. No libopus required.
 */
#ifndef CATS_NATIVE_OPUS_SILK_FRONTEND_BRIDGE_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_FRONTEND_BRIDGE_NATIVE_H

/* ---- inlined from cats_native_opus_silk_excitation_bridge_native.h ---- */
/* dependency provided above: cats_native_opus_silk_excitation_bridge_native.h */

/* ---- end cats_native_opus_silk_excitation_bridge_native.h ---- */

/* ---- inlined from cats_native_opus_silk_lpc_stable_native.h ---- */
/* dependency provided above: cats_native_opus_silk_lpc_stable_native.h */

/* ---- end cats_native_opus_silk_lpc_stable_native.h ---- */

/* ---- inlined from cats_native_opus_silk_ltp5_native.h ---- */
/* dependency provided above: cats_native_opus_silk_ltp5_native.h */

/* ---- end cats_native_opus_silk_ltp5_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_frontend_bridge_native.h ---- */

/* v823: true-byte-rate vs NSQ sample error SILK excitation RDO. */

/* ---- inlined from cats_native_opus_silk_pcm_rdo_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v823: Native SILK PCM -> NSQ excitation rate/distortion candidate search.
 * Uses the actual RFC 6716 pulse range encoder to measure each candidate;
 * decoder-reproducible samples supply the distortion. The LPC/LTP, step,
 * mode and other mandatory SILK side information still require a complete
 * frame encoder. This is NOT a standalone SILK or Hybrid Opus packet writer.
 */
#ifndef CATS_NATIVE_OPUS_SILK_PCM_RDO_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_PCM_RDO_NATIVE_H

/* ---- inlined from cats_native_opus_silk_excitation_bridge_native.h ---- */
/* dependency provided above: cats_native_opus_silk_excitation_bridge_native.h */

/* ---- end cats_native_opus_silk_excitation_bridge_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_pcm_rdo_native.h ---- */

#ifndef CATS_OPUS_SILK_ANALYZED_BUDGET_V825
#define CATS_OPUS_SILK_ANALYZED_BUDGET_V825

#endif /* CATS_OPUS_SILK_ANALYZED_BUDGET_V825 */

#ifndef CATS_OPUS_BANDLIMITED_PCM_V826
#define CATS_OPUS_BANDLIMITED_PCM_V826
#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_WINDOWED_SINC_NATIVE_H_P1
#define CATS_NATIVE_PCM_WINDOWED_SINC_NATIVE_H_P1
static inline int cats_pcm_windowed_sinc_f32(
  const float *source, size_t source_frames, unsigned source_rate,
  unsigned destination_rate, unsigned channels,
  float *destination, size_t destination_capacity, size_t *destination_frames)
{
  const double pi = 3.1415926535897932384626433832795;
  const unsigned radius = 24u;
  double cutoff;
  size_t frames, j;
  unsigned ch, k;
  if (!source || !destination_frames || !source_frames ||
      source_rate < 8000u || source_rate > 192000u ||
      destination_rate < 8000u || destination_rate > 192000u ||
      !channels || channels > 8u || source_frames > SIZE_MAX / channels || source_frames > (size_t)PTRDIFF_MAX - 24u ||
      source_frames > (UINT64_MAX - source_rate / 2u) / destination_rate)return -1;
  frames = (size_t)(((uint64_t)source_frames * destination_rate + source_rate / 2u) / source_rate);
  if (!frames || frames > SIZE_MAX / channels)return -1;
  if (!destination) {
    *destination_frames = frames;
    return 0;
  }
  if (destination_capacity < frames * channels || source == destination)return -2;
  for (j = 0u; j < source_frames * channels; j++)if (!isfinite(source[j]))return -1;
  cutoff = destination_rate < source_rate ? (double)destination_rate / source_rate : 1.0;
  for (j = 0u; j < frames; j++) {
    double x = (double)j * (double)source_rate / (double)destination_rate;
    /* Source is size-limited above; this index cannot overflow ptrdiff_t
     * for practical images/audio, but explicitly cap indices for safety. */
    size_t left = (size_t)x;
    double base = (double)left;
    double sum = 0.0, acc[8] = {0};
    for (k = 0u; k <= 2u * radius; k++) {
      int delta = (int)k - (int)radius;
      size_t at;
      double t = (base + (double)delta) - x, window, weight;
      {
        ptrdiff_t src_index = (ptrdiff_t)left + (ptrdiff_t)delta;
        at = src_index < 0 ? 0u : (size_t)src_index >= source_frames ? source_frames - 1u : (size_t)src_index;
      }
      if (fabs(t) > radius)continue;
      window = 0.42 + 0.5 * cos(pi * t / radius) +0.08 * cos(2.0 * pi * t / radius);
      weight = cutoff * (fabs(t) < 1e-12 ? 1.0 : sin(pi * cutoff * t) / (pi * cutoff * t)) * window;
      sum += weight;
      for (ch = 0u; ch < channels; ch++)acc[ch] += weight * source[at * channels + ch];
    }
    if (!isfinite(sum) || fabs(sum) < 1e-10)return -1;
    for (ch = 0u; ch < channels; ch++)destination[j * channels + ch] = (float)(acc[ch] / sum);
  }
  *destination_frames = frames;
  return 0;
}
#endif /* CATS_NATIVE_PCM_WINDOWED_SINC_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_pcm_windowed_sinc_native.h ---- */


#endif /* CATS_OPUS_BANDLIMITED_PCM_V826 */

#ifndef CATS_OPUS_S24LE_PCM_V827
#define CATS_OPUS_S24LE_PCM_V827

#endif /* CATS_OPUS_S24LE_PCM_V827 */

#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)
#ifndef CATS_OPUS_S24LE_STREAM_V828
#define CATS_OPUS_S24LE_STREAM_V828


#endif /* CATS_OPUS_S24LE_STREAM_V828 */
#endif /* CATS_OPUS_PCM_STREAM_DECLARED_V828 */

#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)
#ifndef CATS_OPUS_S32LE_STREAM_V829
#define CATS_OPUS_S32LE_STREAM_V829


#endif /* CATS_OPUS_S32LE_STREAM_V829 */
#endif /* CATS_OPUS_PCM_STREAM_DECLARED_V828 */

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

#ifndef CATS_NATIVE_G711_H_P2
#define CATS_NATIVE_G711_H_P2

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
#endif /* CATS_NATIVE_G711_H_P2 */

#ifndef CATS_NATIVE_G711_H_P3
#define CATS_NATIVE_G711_H_P3


#endif /* CATS_NATIVE_G711_H_P3 */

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

#ifndef CATS_PCM_SAMPLES_H_P2
#define CATS_PCM_SAMPLES_H_P2

static inline int cats_pcm_sample_read_s16(const uint8_t *src,
    unsigned format, int16_t *value)
{
  float x;
  double scaled;
  int result;
  if (!value || cats_pcm_sample_read_f32(src, format, &x))return -1;
  scaled = (double)x * 32768.0;
  if (scaled > 32767.0)scaled = 32767.0;
  if (scaled < -32768.0)scaled = -32768.0;
  result = (int)(scaled < 0.0 ? scaled - 0.5 : scaled + 0.5);
  *value = (int16_t)result;
  return 0;
}
#endif /* CATS_PCM_SAMPLES_H_P2 */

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

#ifndef CATS_NATIVE_PCM_CLIP_V838_H_P2
#define CATS_NATIVE_PCM_CLIP_V838_H_P2

static inline int cats_pcm_sample_read_s16_clipped(const uint8_t *src,
    unsigned format, int16_t *out)
{
  float f;
  double scaled;
  if (!out || cats_pcm_sample_read_f32_clipped(src, format, &f))return -1;
  scaled = (double)f * 32768.0;
  if (scaled > 32767.0)scaled = 32767.0;
  if (scaled < -32768.0)scaled = -32768.0;
  *out = (int16_t)(int)(scaled < 0.0 ? scaled - 0.5 : scaled + 0.5);
  return 0;
}
#endif /* CATS_NATIVE_PCM_CLIP_V838_H_P2 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_OPUS_GENERIC_PCM_BYTES_V830_P1
#define CATS_OPUS_GENERIC_PCM_BYTES_V830_P1

/* ---- end cats_pcm_samples.h ---- */


#endif /* CATS_OPUS_GENERIC_PCM_BYTES_V830_P1 */
#endif /* CATS_OPUS_PCM_STREAM_DECLARED_V828 */

/* v833: channel-planar float PCM -> native standards Ogg Opus. */
#if defined(CATS_NATIVE_OPUS_BYTE_CHUNKS_NATIVE_H)

/* ---- inlined from cats_native_opus_planar_f32_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CATS_NATIVE_OPUS_PLANAR_F32_NATIVE_H
#define CATS_NATIVE_OPUS_PLANAR_F32_NATIVE_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_PLANAR_FLOAT_NATIVE_H_P1
#define CATS_NATIVE_PCM_PLANAR_FLOAT_NATIVE_H_P1
typedef int (*cats_pcm_planar_chunk_sink)(void *, const uint8_t *, size_t);

static inline int cats_pcm_planar_f32_interleave_push(
  const float *const planes[], unsigned channels, size_t stride, size_t frames,
  cats_pcm_planar_chunk_sink sink, void *user)
{
  uint8_t stage[128u * 8u * 4u];
  size_t i, at = 0u, n;
  unsigned c;
  if (!sink || !channels || channels > 8u || sizeof(float) != 4u ||
      (frames && (!planes || !stride || frames - 1u > SIZE_MAX / stride)))return -1;
  if (frames) {
    for (c = 0u; c < channels; c++)if (!planes[c])return -1;
    /* The whole request is preflighted: NaN/Inf must not commit partial Ogg pages. */
    for (c = 0u; c < channels; c++)for (i = 0u; i < frames; i++)
        if (!isfinite(planes[c][i * stride]))return -1;
  }
  while (at < frames) {
    n = frames - at;
    if (n > 128u)n = 128u;
    for (i = 0u; i < n; i++)for (c = 0u; c < channels; c++) {
        uint32_t bits;
        size_t pos = (i * channels + c) * 4u;
        unsigned b;
        memcpy(&bits, &planes[c][(at + i)*stride], 4u);
        for (b = 0u; b < 4u; b++)stage[pos + b] = (uint8_t)(bits >> (b * 8u));
      }
    if (sink(user, stage, n * channels * 4u))return -1;
    at += n;
  }
  return 0;
}
#endif /* CATS_NATIVE_PCM_PLANAR_FLOAT_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_pcm_planar_float_native.h ---- */


#endif

/* ---- end cats_native_opus_planar_f32_native.h ---- */

/* ---- inlined from cats_native_opus_planar_bytes_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0 */
#ifndef CATS_NATIVE_OPUS_PLANAR_BYTES_NATIVE_H
#define CATS_NATIVE_OPUS_PLANAR_BYTES_NATIVE_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ---- inlined from cats_pcm_samples.h ---- */
/* dependency provided above: cats_pcm_samples.h */

/* ---- end cats_pcm_samples.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_PCM_PLANAR_BYTES_NATIVE_H_P1
#define CATS_NATIVE_PCM_PLANAR_BYTES_NATIVE_H_P1
typedef int (*cats_pcm_planar_bytes_sink)(void *, const uint8_t *, size_t);

/* The opened byte-stream PCM layout must match the caller's format. */
static inline int cats_pcm_planar_bytes_layout(unsigned fmt, unsigned bits,
    unsigned big_endian, unsigned ieee_float)
{
  unsigned b = cats_pcm_sample_bytes(fmt), be, ieee;
  if (!b)return -1;
  be = (fmt == CATS_PCM_FMT_S16BE || fmt == CATS_PCM_FMT_S24BE ||
        fmt == CATS_PCM_FMT_S32BE || fmt == CATS_PCM_FMT_F32BE ||
        fmt == CATS_PCM_FMT_F64BE);
  ieee = (fmt == CATS_PCM_FMT_F32LE || fmt == CATS_PCM_FMT_F64LE ||
          fmt == CATS_PCM_FMT_F32BE || fmt == CATS_PCM_FMT_F64BE);
  return (b * 8u == bits && be == big_endian && ieee == ieee_float) ? 0 : -1;
}

/* Only IEEE exponents are inspected: very large finite values remain
 * available to the existing encoder's clipping rules, as in packed PCM. */
static inline int cats_pcm_planar_bytes_finite(const uint8_t *p, unsigned fmt)
{
  unsigned be = (fmt == CATS_PCM_FMT_F32BE || fmt == CATS_PCM_FMT_F64BE);
  if (fmt == CATS_PCM_FMT_F32LE || fmt == CATS_PCM_FMT_F32BE) {
    unsigned msb = p[be ? 0u : 3u], next = p[be ? 1u : 2u];
    return ((msb & 127u) == 127u && (next & 128u) != 0u) ? -1 : 0;
  }
  if (fmt == CATS_PCM_FMT_F64LE || fmt == CATS_PCM_FMT_F64BE) {
    unsigned msb = p[be ? 0u : 7u], next = p[be ? 1u : 6u];
    return ((msb & 127u) == 127u && (next & 240u) == 240u) ? -1 : 0;
  }
  return 0;
}

/* stride_bytes is the spacing between two samples in EACH channel plane.
 * It can be greater than sample_bytes (interleaved DSP views). Caller must
 * provide sufficient backing bytes for the declared frames and stride.
 * The entire push is validated before output, never copies a full stream. */
static inline int cats_pcm_planar_bytes_interleave_push(
  const uint8_t *const planes[], unsigned channels, size_t stride_bytes,
  size_t frames, unsigned fmt, cats_pcm_planar_bytes_sink sink, void *user)
{
  uint8_t stage[128u * 8u * 8u];
  size_t i, at = 0u, n;
  unsigned c, b = cats_pcm_sample_bytes(fmt);
  if (!sink || !b || !channels || channels > 8u ||
      (frames && (!planes || stride_bytes < b ||
                  frames - 1u > (SIZE_MAX - b) / stride_bytes)))return -1;
  for (c = 0u; c < channels && frames; c++) {
    if (!planes[c])return -1;
    for (i = 0u; i < frames; i++)
      if (cats_pcm_planar_bytes_finite(planes[c] + i * stride_bytes, fmt))return -1;
  }
  while (at < frames) {
    n = frames - at;
    if (n > 128u)n = 128u;
    for (i = 0u; i < n; i++)for (c = 0u; c < channels; c++)
        memcpy(stage + (i * channels + c) * b,
               planes[c] + (at + i) * stride_bytes, b);
    if (sink(user, stage, n * channels * b))return -1;
    at += n;
  }
  return 0;
}
#endif /* CATS_NATIVE_PCM_PLANAR_BYTES_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_pcm_planar_bytes_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_planar_bytes_native.h ---- */

#endif
/* v835 SILK learned LPC/LTP + actual entropy-budget RDO (substream only). */

/* ---- inlined from cats_native_opus_silk_autopredict_rdo_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v835 native PCM -> learned SILK NSQ predictors -> RFC 6716 pulse entropy.
 * The emitted bytes are only a SILK excitation substream.  Model parameters
 * MUST be coded separately by a complete SILK frame encoder; this is NOT
 * an Opus packet or an Ogg Opus encoder. No external codec SDK.
 */
#ifndef CATS_NATIVE_OPUS_SILK_AUTOPREDICT_RDO_NATIVE_H
#define CATS_NATIVE_OPUS_SILK_AUTOPREDICT_RDO_NATIVE_H

/* ---- inlined from cats_native_opus_silk_pcm_rdo_native.h ---- */
/* dependency provided above: cats_native_opus_silk_pcm_rdo_native.h */

/* ---- end cats_native_opus_silk_pcm_rdo_native.h ---- */

/* ---- inlined from cats_native_opus_silk_pitch_search_native.h ---- */
/* dependency provided above: cats_native_opus_silk_pitch_search_native.h */

/* ---- end cats_native_opus_silk_pitch_search_native.h ---- */

#include <float.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_silk_autopredict_rdo_native.h ---- */

/* v837: finite full-scale-clipped native CELT/Ogg input, without libopus. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828) && defined(CATS_NATIVE_OPUS_RESAMPLE_HQ_H)

/* ---- inlined from cats_native_opus_pcm_clip_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v837: full-scale-saturating planar/interleaved float input for the native
 * streaming Opus CELT encoder. Prevents out-of-range finite float PCM from
 * amplifying into non-finite transform intermediates. Never uses libopus.
 */
#ifndef CATS_NATIVE_OPUS_PCM_CLIP_NATIVE_H
#define CATS_NATIVE_OPUS_PCM_CLIP_NATIVE_H
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_pcm_clip_native.h ---- */

#endif
/* v838 standard CELT/Ogg Opus: clipped PCM byte formats, including huge F64. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)
/* SPDX-License-Identifier: MPL-2.0
 * v838: native Ogg Opus from endian-identified PCM bytes, full-scale-clipped.
 * Handles finite F64 up to DBL_MAX. No libopus or external codec backend.
 */
#ifndef CATS_NATIVE_OPUS_PCM_CLIP_BYTES_V838_H
#define CATS_NATIVE_OPUS_PCM_CLIP_BYTES_V838_H

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* v839: genuine SDK-free Ogg Opus CELT from strided planar float64 PCM.
 * All samples in the call are checked before changing encoder state.
 * Large finite values saturate to +/-1; all conversions use <=1024 floats.
 * This is a restricted native CELT encoder, not SILK/Hybrid. */
#ifndef CATS_OPUS_V839_PLANAR_F64_ONCE
#define CATS_OPUS_V839_PLANAR_F64_ONCE


#endif /* CATS_OPUS_V839_PLANAR_F64_ONCE */

/* v844 NATIVE: Exact fractional bit target statistics for the native Opus
 * CELT stream. The target may be any bps integer; each packet gets the
 * fractional 1/50-s remainder carried, instead of always rounding down.
 * The stream payload still has a 2.5 ms frame-size granularity and is only
 * an approximate ABR encoder; this does not implement SILK/Hybrid. */
#ifndef CATS_OPUS_V844_BITRATE_STATS_H
#define CATS_OPUS_V844_BITRATE_STATS_H
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* v847: SDK-free HQ 8..192kHz, planar float64 PCM -> real CELT/Ogg Opus.
 * Validate the *entire chunk* before changing the Ogg stream. Large finite
 * values saturate to [-1,1]; NaNs/Infs are rejected without output.
 * Conversion uses bounded stack storage (64 interleaved frames). */
#ifndef CATS_OPUS_HQ_PLANAR_F64_V847
#define CATS_OPUS_HQ_PLANAR_F64_V847

#endif /* CATS_OPUS_HQ_PLANAR_F64_V847 */

/* v848: High-sample-rate, interleaved 8/16/24/32-bit or IEEE float PCM.
 * Uses the same 32-tap native resampler/CELT/Ogg path as f32 input.
 * The full submitted chunk is preflighted before any state/output changes;
 * an invalid late sample cannot produce a partial Ogg page. Only a small
 * fixed interleaved staging buffer is used. Does not implement SILK/Hybrid.
 */
#ifndef CATS_OPUS_HQ_PCM_BYTES_V848
#define CATS_OPUS_HQ_PCM_BYTES_V848

#endif /* CATS_OPUS_HQ_PCM_BYTES_V848 */

/* v849: 11-format planar PCM byte ingestion into SDK-free high-rate Opus
 * CELT/Ogg. Strides are in BYTES, independently per channel. Validate the
 * complete push (including a late nonfinite sample) before writing any Ogg.
 * The encoder is the existing native 32-tap HQ resampler and CELT writer.
 * Unsupported Opus SILK/Hybrid profiles are NOT synthesized. */
#ifndef CATS_OPUS_HQ_PLANAR_PCM_BYTES_V849
#define CATS_OPUS_HQ_PLANAR_PCM_BYTES_V849
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_HQ_PLANAR_PCM_BYTES_V849 */

/* v850: interleaved signal processing before the actual native CELT/Ogg
 * encoder.  Per-channel gains, including attenuation and channel mute, are
 * applied in double precision before saturating into the codec's f32
 * analysis.  This is an input-stage feature for PCM encoding, not SILK.
 * Every sample and gain is checked before the first output/state mutation.
 * Planar channel samples may use different element strides. */
#ifndef CATS_OPUS_HQ_PLANAR_GAIN_V850
#define CATS_OPUS_HQ_PLANAR_GAIN_V850
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_HQ_PLANAR_GAIN_V850 */

/* v853: multichannel planar F64 matrix -> native Ogg Opus CELT PCM stream.
 * Allows an arbitrary 1..8-channel input to feed an existing 1..8-channel
 * output stream. Matrix rows are output channels, columns are input channels.
 * PCM is full-scale clipped BEFORE applying the matrix, then clipped again;
 * all coefficients/inputs are preflighted before emitting any audio page.
 * This is a channel downmix/upmix for the existing restricted CELT encoder,
 * not a new SILK/Hybrid codec or a reference-quality surround mixer. */
#ifndef CATS_OPUS_MATRIX_F64_V853
#define CATS_OPUS_MATRIX_F64_V853
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_MATRIX_F64_V853 */

/* v856: genuine native Ogg Opus from interleaved 64-bit PCM. Each push
 * preflights the ENTIRE supplied chunk (finite numbers, bounds) before
 * changing CELT state. Out-of-range finite samples saturate; 128-frame
 * working set, no external SDK. Existing restricted CELT codec, not SILK. */
#ifndef CATS_OPUS_F64_INTERLEAVED_V856
#define CATS_OPUS_F64_INTERLEAVED_V856
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_F64_INTERLEAVED_V856 */

/* ---- inlined from cats_wav.h ---- */
/* dependency provided above: cats_wav.h */

/* ---- end cats_wav.h ---- */

/* ---- inlined from cats_pcm_samples.h ---- */
/* dependency provided above: cats_pcm_samples.h */

/* ---- end cats_pcm_samples.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_WAV_PCM_NATIVE_H_P1
#define CATS_WAV_PCM_NATIVE_H_P1


#endif /* CATS_WAV_PCM_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_wav_pcm_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_OPUS_WAVE_NATIVE_V857_P1
#define CATS_OPUS_WAVE_NATIVE_V857_P1

#endif /* CATS_OPUS_WAVE_NATIVE_V857_P1 */

#ifdef __cplusplus
}
#endif

/* v859: Any supported WAV PCM source rate 8..192 kHz -> real Ogg Opus.
 * The existing native bandlimited sinc resampler converts to the 48 kHz
 * CELT clock; this API deliberately does not invoke an SDK or subprocess.
 * Validate the entire input BEFORE opening the output callback. This is
 * the restricted native CELT encoder, not full libopus/SILK/Hybrid parity. */
#ifndef CATS_OPUS_WAV_HQ_NATIVE_V859
#define CATS_OPUS_WAV_HQ_NATIVE_V859
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_WAV_HQ_NATIVE_V859 */

#ifndef CATS_OPUS_HQ_F64_NATIVE_V860
#define CATS_OPUS_HQ_F64_NATIVE_V860
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_OPUS_HQ_F64_NATIVE_V860_P1
#define CATS_OPUS_HQ_F64_NATIVE_V860_P1


#endif /* CATS_OPUS_HQ_F64_NATIVE_V860_P1 */

#ifdef __cplusplus
}
#endif

#endif

#if defined(CATS_OPUS_HQ_F64_NATIVE_V860)
/* v861: SDK-free arbitrary interleaved PCM channel mixing before native
 * 48kHz CELT/Ogg Opus HQ encoding. Channel gains are a row-major matrix
 * [out_channels][matrix_stride] with input_channels used entries per row.
 * Entire source and matrix are preflighted before Ogg output callbacks.
 * Produces STANDARD Ogg Opus (restricted CELT, not SILK/Hybrid parity).
 * On a sink failure, already emitted pages cannot be retracted. */
#ifndef CATS_OPUS_F64_HQ_MATRIX_V861
#define CATS_OPUS_F64_HQ_MATRIX_V861
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_F64_HQ_MATRIX_V861 */

#endif /* CATS_OPUS_HQ_F64_NATIVE_V860 */

/* v862 standalone 24-bit integer PCM encoder. Recursive includes in the
 * legacy CELT assembly must not instantiate it before the HQ stream type. */
#ifdef CATS_OPUS_HQ_F64_NATIVE_V860

/* ---- inlined from cats_native_opus_s24le_hq_native.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Portable signed 24-bit packed PCM -> native Ogg Opus (restricted CELT).
 * No libopus/FFmpeg/DSP dependencies.  Inputs may have padded frame strides.
 * Every pointer, length and stride is checked before the first page is sent.
 */
#ifndef CATS_NATIVE_OPUS_S24LE_HQ_NATIVE_H
#define CATS_NATIVE_OPUS_S24LE_HQ_NATIVE_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_s24le_hq_native.h ---- */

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

/* ---- end cats_native_pcm_planar_ogg_v864.h ---- */

/* v885: avoid instantiating the rate adapter during recursive CELT includes. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)

/* ---- inlined from cats_native_opus_pcm_sinc_v885.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v885: Native, bounded-workspace PCM f32 -> real Ogg Opus CELT.
 * Accepts interleaved 8..192 kHz/1..8-channel PCM, including rates >48 kHz.
 * A windowed-sinc anti-alias filter resamples directly into the existing
 * 48-kHz CELT stream without constructing a whole-file PCM copy.
 * The restricted CELT model is NOT an unrestricted SILK/Hybrid encoder.
 * All samples are checked before any callback; sink errors are non-atomic.
 */
#ifndef CATS_NATIVE_OPUS_PCM_SINC_V885_H
#define CATS_NATIVE_OPUS_PCM_SINC_V885_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_pcm_sinc_v885.h ---- */

#endif

/* v886: native planar float32, all channels, anti-aliased rate conversion. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)

/* ---- inlined from cats_native_opus_planar_sinc_v886.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v886: direct arbitrary-rate, planar f32 PCM -> SDK-free, standards-compliant
 * Ogg Opus using the restricted native CELT encoder. Uses bounded workspace;
 * frame/sample preflight happens before the first sink callback. This does
 * not implement unrestricted Opus SILK/Hybrid or guarantee libopus quality.
 * Plane pointers remain owned by the caller. stride is in FLOAT elements.
 */
#ifndef CATS_NATIVE_OPUS_PLANAR_SINC_V886_H
#define CATS_NATIVE_OPUS_PLANAR_SINC_V886_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_planar_sinc_v886.h ---- */

#endif

/* v887: planar signed PCM16 to native CELT Ogg Opus. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)

/* ---- inlined from cats_native_opus_planar_s16_v887.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v887: direct arbitrary-rate, planar signed PCM16 -> SDK-free, standards-compliant
 * Ogg Opus using the restricted native CELT encoder. Uses bounded workspace;
 * frame/sample preflight happens before the first sink callback. This does
 * not implement unrestricted Opus SILK/Hybrid or guarantee libopus quality.
 * Plane pointers remain owned by the caller. stride is in int16 elements.
 */
#ifndef CATS_NATIVE_OPUS_PLANAR_S16_V887_H
#define CATS_NATIVE_OPUS_PLANAR_S16_V887_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_planar_s16_v887.h ---- */

#endif

/* v887: planar PCM16, HQ resampling, restricted native CELT. */
#if defined(CATS_OPUS_PAGE_SINK_READY_V887) && defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)

/* ---- inlined from cats_native_opus_planar_s16_v887.h ---- */
/* dependency provided above: cats_native_opus_planar_s16_v887.h */

/* ---- end cats_native_opus_planar_s16_v887.h ---- */

#endif

#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828)

/* ---- inlined from cats_native_opus_planar_s32_v888.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v888: strided planar signed 32-bit integer PCM to standard Ogg Opus.
 * Input samples use the full signed 32-bit range; rate conversion uses a
 * 33-tap anti-aliased windowed sinc. Only native restricted CELT is used,
 * not an unrestricted Opus SILK/Hybrid encoder.
 */
#ifndef CATS_NATIVE_OPUS_PLANAR_S32_V888_H
#define CATS_NATIVE_OPUS_PLANAR_S32_V888_H
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_planar_s32_v888.h ---- */

#endif

/* v889: SDK-free native opus extension. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828) && defined(CATS_OPUS_HQ_F64_NATIVE_V860)

/* ---- inlined from cats_native_opus_s24be_v889.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * v889: packed interleaved signed S24BE -> native high-quality restricted CELT
 * Ogg Opus; bounded per-block conversion and complete layout preflight.
 */
#ifndef CATS_NATIVE_OPUS_S24BE_V889_H
#define CATS_NATIVE_OPUS_S24BE_V889_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_native_opus_s24be_v889.h ---- */

#endif
/* v890: one zero-copy PCM view for all supported native CELT PCM formats. */
#if defined(CATS_OPUS_PCM_STREAM_DECLARED_V828) && defined(CATS_NATIVE_OPUS_RESAMPLE_HQ_H)

#ifndef CATS_NATIVE_OPUS_PCM_VIEW_V890_H
#define CATS_NATIVE_OPUS_PCM_VIEW_V890_H
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

/* ---- inlined from cats_pcm_samples.h ---- */
/* dependency provided above: cats_pcm_samples.h */

/* ---- end cats_pcm_samples.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_VIEW_V890_H_P1
#define CATS_PCM_VIEW_V890_H_P1

typedef struct cats_pcm_view_v890 {
  const uint8_t *planes[8];
  size_t plane_bytes[8];
  size_t strides[8]; /* bytes between consecutive samples of one channel */
  size_t frames;
  unsigned channels, format;
} cats_pcm_view_v890;

/* The optional frame padding is controlled by frame_stride. Never infer
 * sample byte order from the host architecture. */
static inline int cats_pcm_view_interleaved_v890(
  cats_pcm_view_v890 *out, const uint8_t *src, size_t bytes,
  size_t frame_stride, size_t frames, unsigned channels, unsigned format)
{
  cats_pcm_view_v890 v;
  unsigned c, b = cats_pcm_sample_bytes(format);
  if (!out || !src || !frames || !b || channels < 1u || channels > 8u ||
      (size_t)channels > SIZE_MAX / b || frame_stride < (size_t)channels * b ||
      (frames - 1u) > (SIZE_MAX - (size_t)channels * b) / frame_stride ||
      bytes < (frames - 1u) * frame_stride + (size_t)channels * b)return -1;
  memset(&v, 0, sizeof(v));
  v.frames = frames;
  v.channels = channels;
  v.format = format;
  for (c = 0u; c < channels; c++) {
    v.planes[c] = src + (size_t)c * b;
    v.plane_bytes[c] = bytes - (size_t)c * b;
    v.strides[c] = frame_stride;
  }
  *out = v;
  return 0;
}
#endif /* CATS_PCM_VIEW_V890_H_P1 */

#ifndef CATS_PCM_VIEW_V890_H_P2
#define CATS_PCM_VIEW_V890_H_P2

/* Reject invalid/late nonfinite samples before any stream headers/pages.
 * Unaligned native 24-bit / big-endian integer and IEEE floats are read
 * exclusively through the existing defined byte-order PCM reader. */
static inline int cats_pcm_view_preflight_v890(const cats_pcm_view_v890 *v)
{
  unsigned c, b;
  size_t i;
  if (!v || !v->frames || v->channels < 1u || v->channels > 8u ||
      !(b = cats_pcm_sample_bytes(v->format)))return -1;
  for (c = 0u; c < v->channels; c++) {
    float dummy;
    if (!v->planes[c] || v->strides[c] < b ||
        (v->frames - 1u) > (SIZE_MAX - b) / v->strides[c] ||
        v->plane_bytes[c] < (v->frames - 1u) * v->strides[c] + b)return -1;
    for (i = 0u; i < v->frames; i++)if (cats_pcm_sample_read_f32_clipped(
                                            v->planes[c] + i * v->strides[c], v->format, &dummy))return -1;
  }
  return 0;
}

static inline int cats_pcm_view_read_v890(
  const cats_pcm_view_v890 *v, size_t frame, unsigned ch, float *out)
{
  if (!v || !out || ch >= v->channels || frame >= v->frames)return -1;
  return cats_pcm_sample_read_f32_clipped(
           v->planes[ch] + frame * v->strides[ch], v->format, out);
}
#endif /* CATS_PCM_VIEW_V890_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_view_v890.h ---- */

#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_PCM_VIEW_V890_H_P1
#define CATS_NATIVE_OPUS_PCM_VIEW_V890_H_P1

#endif /* CATS_NATIVE_OPUS_PCM_VIEW_V890_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_pcm_view_v890.h ---- */

#endif

/* v891 WAV PCM/G.711 front end; shares the generic PCM view. */
#if defined(CATS_NATIVE_OPUS_PCM_VIEW_V890_H)

/* ---- inlined from cats_pcm_view_v890.h ---- */
/* dependency provided above: cats_pcm_view_v890.h */

/* ---- end cats_pcm_view_v890.h ---- */

#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_WAV_PCM_VIEW_V891_H_P1
#define CATS_WAV_PCM_VIEW_V891_H_P1
static inline uint16_t cats_wav_pcm__u16(const uint8_t *p)
{
  return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8u));
}

static inline uint32_t cats_wav_pcm__u32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8u) | ((uint32_t)p[2] << 16u) | ((uint32_t)p[3] << 24u);
}


#endif /* CATS_WAV_PCM_VIEW_V891_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_wav_pcm_view_v891.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_WAV_VIEW_V891_H_P1
#define CATS_NATIVE_OPUS_WAV_VIEW_V891_H_P1

#endif /* CATS_NATIVE_OPUS_WAV_VIEW_V891_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_wav_view_v891.h ---- */

#endif
/* v892: SDK-free native AIFF/AIFC -> CELT, deferred past recursive assembly. */
#if defined(CATS_NATIVE_OPUS_PCM_VIEW_V890_H)
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <limits.h>

#ifndef CATS_NATIVE_AIFF_H_P1
#define CATS_NATIVE_AIFF_H_P1

/* ---- inlined from cats_native_g711.h ---- */
/* dependency provided above: cats_native_g711.h */

/* ---- end cats_native_g711.h ---- */

#define CATS_NATIVE_AIFF_OK 0
#define CATS_NATIVE_AIFF_INVALID (-1)
#endif /* CATS_NATIVE_AIFF_H_P1 */

#ifndef CATS_NATIVE_AIFF_H_P2
#define CATS_NATIVE_AIFF_H_P2
#define CATS_NATIVE_AIFF_TRUNCATED (-2)
#endif /* CATS_NATIVE_AIFF_H_P2 */

#ifndef CATS_NATIVE_AIFF_H_P3
#define CATS_NATIVE_AIFF_H_P3
#define CATS_NATIVE_AIFF_CAPACITY (-3)
#endif /* CATS_NATIVE_AIFF_H_P3 */

#ifndef CATS_NATIVE_AIFF_H_P4
#define CATS_NATIVE_AIFF_H_P4
#define CATS_NATIVE_AIFF_UNSUPPORTED (-4)
#endif /* CATS_NATIVE_AIFF_H_P4 */

#ifndef CATS_NATIVE_AIFF_H_P5
#define CATS_NATIVE_AIFF_H_P5
#define CATS_NATIVE_AIFF_HEADER_SIZE 54u
#endif /* CATS_NATIVE_AIFF_H_P5 */

#ifndef CATS_NATIVE_AIFF_H_P6
#define CATS_NATIVE_AIFF_H_P6
#define CATS_NATIVE_AIFF_PCM 1
#define CATS_NATIVE_AIFF_FLOAT 3
#define CATS_NATIVE_AIFF_ULAW 6
#define CATS_NATIVE_AIFF_ALAW 7
#endif /* CATS_NATIVE_AIFF_H_P6 */

#ifndef CATS_NATIVE_AIFF_H_P7
#define CATS_NATIVE_AIFF_H_P7
#define CATS_NATIVE_AIFF_AIFC_G711_HEADER_BYTES 72u
#endif /* CATS_NATIVE_AIFF_H_P7 */

#ifndef CATS_NATIVE_AIFF_H_P8
#define CATS_NATIVE_AIFF_H_P8

#endif /* CATS_NATIVE_AIFF_H_P8 */

#ifndef CATS_NATIVE_AIFF_H_P9
#define CATS_NATIVE_AIFF_H_P9

static inline uint16_t cats_native_aiff_be16(const uint8_t *p)
{
  return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static inline uint32_t cats_native_aiff_be32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
#endif /* CATS_NATIVE_AIFF_H_P9 */

#ifndef CATS_NATIVE_AIFF_H_P10
#define CATS_NATIVE_AIFF_H_P10

static inline void cats_native_aiff_put16(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)v;
}

static inline void cats_native_aiff_put32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}
#endif /* CATS_NATIVE_AIFF_H_P10 */

#ifndef CATS_NATIVE_AIFF_H_P11
#define CATS_NATIVE_AIFF_H_P11

/* Decode the 80-bit extended integer sample-rate commonly used in AIFF.
 * Only integral values in 1..384000 Hz are supported; invalid encodings fail. */
static inline uint32_t cats_native_aiff_rate(const uint8_t *p)
{
  unsigned ex = cats_native_aiff_be16(p), e;
  uint64_t m = 0;
  uint64_t v;
  unsigned i, shift;
  if (ex & 0x8000u || ex < 16383u || ex > 16401u)return 0;
  e = ex - 16383u;
  for (i = 0; i < 8; i++)m = (m << 8) | p[2 + i];
  if (!(m & UINT64_C(0x8000000000000000)))return 0;
  shift = 63u-e;
  v = m >> shift;
  if (!v || v > 384000u || m != (v << shift))return 0;
  return (uint32_t)v;
}
#endif /* CATS_NATIVE_AIFF_H_P11 */

#ifndef CATS_NATIVE_AIFF_H_P12
#define CATS_NATIVE_AIFF_H_P12

static inline int cats_native_aiff_put_rate(uint8_t *p, uint32_t rate)
{
  unsigned e = 0, i;
  uint32_t t = rate;
  uint64_t m;
  if (!rate || rate > 384000u)return CATS_NATIVE_AIFF_INVALID;
  while (t >> 1) {
    t >>= 1;
    e++;
  }
  m = (uint64_t)rate << (63u-e);
  cats_native_aiff_put16(p, 16383u+e);
  for (i = 0; i < 8; i++)p[2 + i] = (uint8_t)(m >> (56u-8u * i));
  return CATS_NATIVE_AIFF_OK;
}
#endif /* CATS_NATIVE_AIFF_H_P12 */

#ifndef CATS_NATIVE_AIFF_H_P13
#define CATS_NATIVE_AIFF_H_P13


#endif /* CATS_NATIVE_AIFF_H_P13 */

#ifndef CATS_NATIVE_AIFF_H_P14
#define CATS_NATIVE_AIFF_H_P14


#endif /* CATS_NATIVE_AIFF_H_P14 */

/* ---- end cats_native_aiff.h ---- */

/* ---- inlined from cats_pcm_view_v890.h ---- */
/* dependency provided above: cats_pcm_view_v890.h */

/* ---- end cats_pcm_view_v890.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_AIFF_PCM_VIEW_V892_H_P1
#define CATS_AIFF_PCM_VIEW_V892_H_P1

#endif /* CATS_AIFF_PCM_VIEW_V892_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_aiff_pcm_view_v892.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_AIFF_VIEW_V892_H_P1
#define CATS_NATIVE_OPUS_AIFF_VIEW_V892_H_P1

#endif /* CATS_NATIVE_OPUS_AIFF_VIEW_V892_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_aiff_view_v892.h ---- */

#endif

/* v894: CAF audio via shared PCM view (single-header CAF implementation convention). */
#if defined(CATS_NATIVE_OPUS_PCM_VIEW_V890_H)
#include <stddef.h>
#include <stdint.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_IMA_QT_H_P1
#define CATS_NATIVE_IMA_QT_H_P1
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
#endif /* CATS_NATIVE_IMA_QT_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_ima_qt.h ---- */

/* ---- inlined from cats_native_g711.h ---- */
/* dependency provided above: cats_native_g711.h */

/* ---- end cats_native_g711.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_CAF_H_P1
#define CATS_NATIVE_CAF_H_P1
#define CATS_NATIVE_CAF_OK 0
#define CATS_NATIVE_CAF_INVALID (-1)
#define CATS_NATIVE_CAF_TRUNCATED (-2)
#define CATS_NATIVE_CAF_UNSUPPORTED (-3)
#define CATS_NATIVE_CAF_CAPACITY (-4)
#endif /* CATS_NATIVE_CAF_H_P1 */

#ifndef CATS_NATIVE_CAF_H_P2
#define CATS_NATIVE_CAF_H_P2
#define CATS_NATIVE_CAF_FORMAT_LPCM 1u
#define CATS_NATIVE_CAF_FORMAT_IMA4 2u
#define CATS_NATIVE_CAF_FORMAT_ULAW 3u
#define CATS_NATIVE_CAF_FORMAT_ALAW 4u
#endif /* CATS_NATIVE_CAF_H_P2 */

#ifndef CATS_NATIVE_CAF_H_P3
#define CATS_NATIVE_CAF_H_P3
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
#endif /* CATS_NATIVE_CAF_H_P3 */

#ifdef __cplusplus
}
#endif
#ifdef CATS_NATIVE_CAF_IMPLEMENTATION
#include <string.h>
#include <math.h>

#ifndef CATS_NATIVE_CAF_IMPLEMENTED_P1
#define CATS_NATIVE_CAF_IMPLEMENTED_P1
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
#endif /* CATS_NATIVE_CAF_IMPLEMENTED_P1 */
#endif

/* ---- end cats_native_caf.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_CAF_H_P1
#define CATS_CAF_H_P1
typedef cats_native_caf_info cats_caf_info;
#endif /* CATS_CAF_H_P1 */

#ifndef CATS_CAF_H_P2
#define CATS_CAF_H_P2

enum { CATS_CAF_LPCM = CATS_NATIVE_CAF_FORMAT_LPCM, CATS_CAF_IMA4 = CATS_NATIVE_CAF_FORMAT_IMA4,
       CATS_CAF_ULAW = CATS_NATIVE_CAF_FORMAT_ULAW, CATS_CAF_ALAW = CATS_NATIVE_CAF_FORMAT_ALAW
     };
#endif /* CATS_CAF_H_P2 */

#ifndef CATS_CAF_H_P3
#define CATS_CAF_H_P3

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
#endif /* CATS_CAF_H_P3 */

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

#ifndef CATS_NATIVE_CAF_PCM_OGG_V894_H_P1
#define CATS_NATIVE_CAF_PCM_OGG_V894_H_P1
/* Ownership: owned_pcm=NULL for zero-copy, else caller must free() it.
 * On failure all outputs are unchanged; no pages have been emitted.
 * The returned view is valid only while the CAF source and owned storage live. */
static inline int cats_caf_pcm_view_native_v894(
  const uint8_t *source, size_t bytes, cats_pcm_view_v890 *view,
  unsigned *rate, uint8_t **owned_pcm)
{
  cats_caf_info info;
  cats_pcm_view_v890 v;
  uint8_t *heap = NULL;
  unsigned fmt = 0u, n;
  size_t count, frames = 0u, per;
  if (!source || !view || !rate || !owned_pcm ||
      cats_caf_probe(source, bytes, &info) ||
      info.channels < 1u || info.channels > 8u ||
      info.sample_rate < 8000u || info.sample_rate > 192000u ||
      !info.bytes_per_packet || !info.frames_per_packet ||
      info.audio_bytes % info.bytes_per_packet)return -1;
  n = info.channels;
  if (info.audio_bytes / info.bytes_per_packet > SIZE_MAX / info.frames_per_packet)return -1;
  frames = (info.audio_bytes / info.bytes_per_packet) * info.frames_per_packet;
  if (!frames || frames > SIZE_MAX / n)return -1;
  if (info.format == CATS_CAF_LPCM) {
    unsigned big = (info.format_flags & 2u) == 0u, is_float = (info.format_flags & 1u) != 0u;
    unsigned signed_pcm = (info.format_flags & 4u) != 0u;
    if (is_float) {
      if (info.bits == 32u)fmt = big ? CATS_PCM_FMT_F32BE : CATS_PCM_FMT_F32LE;
      else if (info.bits == 64u)fmt = big ? CATS_PCM_FMT_F64BE : CATS_PCM_FMT_F64LE;
    } else if (info.bits == 8u) {
      fmt = signed_pcm ? CATS_PCM_FMT_S8 : CATS_PCM_FMT_U8;
    } else if (signed_pcm || info.bits > 8u) {
      if (info.bits == 16u)fmt = big ? CATS_PCM_FMT_S16BE : CATS_PCM_FMT_S16LE;
      else if (info.bits == 24u)fmt = big ? CATS_PCM_FMT_S24BE : CATS_PCM_FMT_S24LE;
      else if (info.bits == 32u)fmt = big ? CATS_PCM_FMT_S32BE : CATS_PCM_FMT_S32LE;
    }
  } else if (info.format == CATS_CAF_ULAW)fmt = CATS_PCM_FMT_G711_MULAW;
  else if (info.format == CATS_CAF_ALAW)fmt = CATS_PCM_FMT_G711_ALAW;
  per = cats_pcm_sample_bytes(fmt);
  if (per) {
    if ((size_t)n > SIZE_MAX / per || frames > SIZE_MAX / ((size_t)n * per) ||
        info.audio_bytes < frames * (size_t)n * per ||
        cats_pcm_view_interleaved_v890(&v, info.audio, info.audio_bytes,
                                       (size_t)n * per, frames, n, fmt) ||
        cats_pcm_view_preflight_v890(&v))return -1;
  } else if (info.format == CATS_CAF_IMA4) {
    int16_t *samples = NULL;
    size_t decoded = 0u, i;
    if (frames > SIZE_MAX / n / sizeof(int16_t))return -1;
    count = frames * n;
    samples = (int16_t*)malloc(count * sizeof(*samples));
    heap = (uint8_t*)malloc(count * 2u);
    if (!samples || !heap) {
      free(samples);
      free(heap);
      return -1;
    }
    if (cats_caf_decode(source, bytes, samples, count, &decoded, NULL) || decoded != frames) {
      free(samples);
      free(heap);
      return -1;
    }
    for (i = 0u; i < count; i++) {
      uint16_t s = (uint16_t)samples[i];
      heap[2u * i] = (uint8_t)s;
      heap[2u * i + 1u] = (uint8_t)(s >> 8u);
    }
    free(samples);
    if (cats_pcm_view_interleaved_v890(&v, heap, count * 2u, (size_t)n * 2u,
                                       frames, n, CATS_PCM_FMT_S16LE) || cats_pcm_view_preflight_v890(&v)) {
      free(heap);
      return -1;
    }
  } else return -1;
  *view = v;
  *rate = info.sample_rate;
  *owned_pcm = heap;
  return 0;
}
#endif /* CATS_NATIVE_CAF_PCM_OGG_V894_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_caf_pcm_ogg_v894.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_OPUS_CAF_V894_H_P1
#define CATS_NATIVE_OPUS_CAF_V894_H_P1

#endif /* CATS_NATIVE_OPUS_CAF_V894_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_opus_caf_v894.h ---- */

#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P1
#define CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P1

enum { CATS_NATIVE_THREP_OK = 0, CATS_NATIVE_THREP_INVALID = -1, CATS_NATIVE_THREP_MEMORY = -2,
       CATS_NATIVE_THREP_CORRUPT = -3, CATS_NATIVE_THREP_OUTPUT = -4, CATS_NATIVE_THREP_UNSUPPORTED = -5
     };
#endif /* CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P1 */

#ifndef CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P2
#define CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P2


#endif /* CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P2 */

#ifndef CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P4
#define CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P4

#endif /* CATS_NATIVE_THEORA_REPEAT_ENCODE_H_P4 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_theora_repeat_encode.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

/* v728: forward/inverse 8x8 pixel transform, enabling native pixel-domain
 * analysis. Floating reference DCT (not the normative Theora integer DCT,
 * quant matrices, entropy coding or a compliant Theora frame encoder).
 * Input/output are contiguous 8x8, block centered around 128. */
#include <math.h>

#ifdef __cplusplus
}
#endif

#ifndef CATS_THEORA_PIXEL_FORMATS_V828_P1
#define CATS_THEORA_PIXEL_FORMATS_V828_P1
/* Encoder-side BGR24 / RGBA32 / BGRA32 adapters for the restricted native
 * q3 Theora key-picture coefficient packet. Output is NOT an OGV file;
 * the alpha byte in 32-bit inputs is intentionally dropped. */
enum {CATS_THEORA_PIX_RGB24 = 0, CATS_THEORA_PIX_BGR24 = 1,
      CATS_THEORA_PIX_RGBA32 = 2, CATS_THEORA_PIX_BGRA32 = 3
     };
#endif /* CATS_THEORA_PIXEL_FORMATS_V828_P1 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_Y4M_H_P4
#define CATS_NATIVE_Y4M_H_P4
#define CATS_NATIVE_Y4M_420 0
#define CATS_NATIVE_Y4M_422 1
#define CATS_NATIVE_Y4M_444 2
#define CATS_NATIVE_Y4M_MONO 3
#endif /* CATS_NATIVE_Y4M_H_P4 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_y4m.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_Y4M_H_P2
#define CATS_Y4M_H_P2

enum { CATS_Y4M_420 = CATS_NATIVE_Y4M_420, CATS_Y4M_422 = CATS_NATIVE_Y4M_422,
       CATS_Y4M_444 = CATS_NATIVE_Y4M_444, CATS_Y4M_MONO = CATS_NATIVE_Y4M_MONO
     };
#endif /* CATS_Y4M_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_y4m.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_THEORA_PLANAR8_CHROMA_V890_H
#define CATS_NATIVE_THEORA_PLANAR8_CHROMA_V890_H
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_theora_p01x_sequence_v895.h ---- */

/* ---- end cats_theora.h ---- */

#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_SHA256_V901_H_P1
#define CATS_SHA256_V901_H_P1


#endif /* CATS_SHA256_V901_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_sha256_v901.h ---- */

#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

/* v901 verified two-pass PNG sequence. A changed file cannot be silently
 * encoded; failures after emission may still leave partial sink output. */
#ifdef __cplusplus
}
#endif

/* ---- end cats_theora_png_stream_v901.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_theora_png_transaction_v902.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_theora_png_limit_v903.h ---- */

#include <ctype.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_theora_ppm_v904.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_theora_pgm_v905.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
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

#ifndef CATS_SPEEX_H_P2
#define CATS_SPEEX_H_P2

typedef int (*cats_speex_frame_sink)(void *user, const uint8_t *data, size_t bytes,
                                     unsigned index, uint64_t end_sample, int eos);
#endif /* CATS_SPEEX_H_P2 */

#ifndef CATS_SPEEX_H_P4
#define CATS_SPEEX_H_P4

typedef struct cats_speex_info {
  unsigned sample_rate, frame_samples, frame_count;
  uint64_t valid_samples;
  uint32_t serial;
} cats_speex_info;
#endif /* CATS_SPEEX_H_P4 */

#ifndef CATS_SPEEX_H_P5
#define CATS_SPEEX_H_P5

static inline uint32_t cats_speex__le32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t cats_speex__le64(const uint8_t *p)
{
  return (uint64_t)cats_speex__le32(p) | ((uint64_t)cats_speex__le32(p + 4) << 32);
}
#endif /* CATS_SPEEX_H_P5 */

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

#ifndef CATS_SPEEX_H_P8
#define CATS_SPEEX_H_P8

/* v819: standard Ogg Speex multi-packet pages, with a bounded 16KiB
 * pending page.  One 20-ms CELP packet per Ogg page is legal but costly,
 * particularly at Speex NB bitrates.  This muxer batches complete packets
 * in laced pages (no continued packets), retaining per-page granule, CRC,
 * EOS and exact last-frame trimming.  No libogg or libspeex is required.
 * Audio packet bitstreams still come from native Speex CELP functions.
 * Sink callback failures are nontransactional, as with the older writer.
 */
#define CATS_SPEEX_PACKED_PAGE_PAYLOAD 16384u
typedef struct cats_speex_ogg_packed_writer {
  cats_speex_page_sink sink;
  void *user;
  uint8_t payload[CATS_SPEEX_PACKED_PAGE_PAYLOAD], lacing[255];
  size_t pending_bytes;
  unsigned pending_segments, frames_on_page, max_frames_per_page;
  unsigned sample_rate, frame_samples, packets, opened, finished, pending_short, failed;
  uint32_t serial, sequence;
  uint64_t total_samples;
} cats_speex_ogg_packed_writer;

static inline int cats_speex_ogg_packed__flush(cats_speex_ogg_packed_writer *w,
    unsigned eos)
{
  uint8_t page[27u+255u+CATS_SPEEX_PACKED_PAGE_PAYLOAD];
  size_t size, header;
  int rc;
  if (!w || w->failed || !w->frames_on_page || w->sequence == UINT32_MAX)return CATS_SPEEX_INVALID;
  header = 27u+w->pending_segments;
  size = header + w->pending_bytes;
  memset(page, 0, header);
  memcpy(page, "OggS", 4u);
  page[5] = (uint8_t)(eos ? 4u : 0u);
  cats_speex__put64(page + 6u, w->total_samples);
  cats_speex__put32(page + 14u, w->serial);
  cats_speex__put32(page + 18u, w->sequence);
  page[26] = (uint8_t)w->pending_segments;
  memcpy(page + 27u, w->lacing, w->pending_segments);
  memcpy(page + header, w->payload, w->pending_bytes);
  cats_speex__put32(page + 22u, cats_speex__crc(page, size));
  rc = w->sink(w->user, page, size) ? CATS_SPEEX_CALLBACK : CATS_SPEEX_OK;
  if (rc) {
    w->failed = 1u;
    return rc;
  }
  w->sequence++;
  w->pending_bytes = 0u;
  w->pending_segments = 0u;
  w->frames_on_page = 0u;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_ogg_packed_writer_open(
  cats_speex_ogg_packed_writer *w, unsigned rate, uint32_t serial,
  unsigned max_frames_per_page, cats_speex_page_sink sink, void *user)
{
  cats_speex_ogg_writer base;
  cats_speex_ogg_packed_writer next;
  int rc;
  if (!w || !sink || !max_frames_per_page || max_frames_per_page > 255u ||
      cats_speex__rate_mode(rate) == UINT_MAX)return CATS_SPEEX_INVALID;
  memset(&next, 0, sizeof(next));
  rc = cats_speex_ogg_writer_open(&base, rate, serial, sink, user);
  if (rc)return rc;
  next.sink = sink;
  next.user = user;
  next.serial = base.serial;
  next.sequence = base.sequence;
  next.opened = 1u;
  next.sample_rate = rate;
  next.frame_samples = base.frame_samples;
  next.max_frames_per_page = max_frames_per_page;
  *w = next;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_ogg_packed_writer_write(
  cats_speex_ogg_packed_writer *w, const uint8_t *packet,
  size_t bytes, unsigned valid_samples)
{
  size_t segments, remaining, i;
  if (!w || !w->opened || w->finished || w->failed || !packet || !bytes ||
      bytes > CATS_SPEEX_PACKET_MAX || !valid_samples ||
      valid_samples > w->frame_samples || w->pending_short ||
      w->packets >= UINT32_MAX - 2u || w->total_samples > UINT64_MAX - valid_samples)
    return CATS_SPEEX_INVALID;
  segments = bytes / 255u+1u;
  if (w->frames_on_page &&
      (w->frames_on_page >= w->max_frames_per_page ||
       w->pending_segments + segments > 255u ||
       w->pending_bytes > CATS_SPEEX_PACKED_PAGE_PAYLOAD - bytes)) {
    int rc = cats_speex_ogg_packed__flush(w, 0u);
    if (rc)return rc;
  }
  memcpy(w->payload + w->pending_bytes, packet, bytes);
  w->pending_bytes += bytes;
  remaining = bytes;
  for (i = 0u; i < segments; i++) {
    size_t n = remaining >= 255u ? 255u : remaining;
    w->lacing[w->pending_segments++] = (uint8_t)n;
    remaining -= n;
  }
  w->frames_on_page++;
  w->packets++;
  w->total_samples += valid_samples;
  if (valid_samples < w->frame_samples)w->pending_short = 1u;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_ogg_packed_writer_finish(
  cats_speex_ogg_packed_writer *w, cats_speex_info *info)
{
  int rc;
  if (!w || !w->opened || w->finished || w->failed || !w->packets)return CATS_SPEEX_INVALID;
  rc = cats_speex_ogg_packed__flush(w, 1u);
  if (rc)return rc;
  w->finished = 1u;
  if (info) {
    info->sample_rate = w->sample_rate;
    info->frame_samples = w->frame_samples;
    info->frame_count = w->packets;
    info->valid_samples = w->total_samples;
    info->serial = w->serial;
  }
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P8 */

#ifndef CATS_SPEEX_H_P10
#define CATS_SPEEX_H_P10

/* General one-logical-stream Ogg Speex packet decoder. Unlike the historical
 * subset, packets may share pages or span pages (continued lacing), and pages
 * may contain up to 255 segments. Speex *compressed packets* are returned;
 * there is no CELP/PCM decoder hidden behind this transport interface.
 *
 * For a standard encoder-delay adjustment, the first non-EOS audio page can
 * have a granule smaller than the nominal Speex frame count. This constant
 * offset is applied to following audio packet end positions. On an EOS page,
 * the final packet may also be shorter (trimmed). The callback sees the
 * stream's Ogg granule timeline, not an invented fixed-rate timeline.
 *
 * A packet must fit CATS_SPEEX_PACKET_MAX, even if it spans pages. Only
 * 1..16 Speex frames per audio packet, mono NB/WB/UWB, and one Ogg logical
 * stream are supported. Input and callback buffers never alias. One invalid
 * page cannot trigger callbacks from *that* page; callbacks from earlier
 * valid pages cannot be rolled back on a later error. */
static inline int cats_speex_ogg_decode(const uint8_t *src, size_t bytes,
                                        cats_speex_frame_sink sink, void *user, cats_speex_info *info)
{
  uint8_t packet[CATS_SPEEX_PACKET_MAX];
  size_t pos = 0u, pending = 0u;
  unsigned pages = 0u, packet_index = 0u, extras = 0u;
  unsigned rate = 0u, per = 0u, frames_per_packet = 0u, audio_count = 0u;
  uint32_t serial = 0u, sequence = 0u;
  uint64_t last_end = 0u, bias = 0u, nominal = 0u;
  int bias_known = 0, continued = 0, had_eos = 0;
  if (!src || !sink || bytes < 28u)return CATS_SPEEX_INVALID;
  while (pos < bytes) {
    const uint8_t *p = src + pos,*laces,*data;
    unsigned nseg, flags, i, completed = 0u;
    size_t head, payload = 0u, at = 0u, last_end_seg = SIZE_MAX;
    uint64_t gp;
    uint32_t seq, ser;
    if (bytes - pos < 27u || memcmp(p, "OggS", 4) || p[4] || p[5] & ~7u)
      return CATS_SPEEX_CORRUPT;
    flags = p[5];
    nseg = p[26];
    if (nseg > bytes - pos - 27u)return CATS_SPEEX_CORRUPT;
    head = 27u+nseg;
    laces = p + 27u;
    for (i = 0u; i < nseg; i++) {
      if (payload > bytes - pos - head || laces[i] > bytes - pos - head - payload)
        return CATS_SPEEX_CORRUPT;
      payload += laces[i];
      if (laces[i] < 255u) {
        completed++;
        last_end_seg = i;
      }
    }
    if (payload > bytes - pos - head ||
        cats_speex__le32(p + 22) != cats_speex__crc(p, head + payload))
      return CATS_SPEEX_CORRUPT;
    ser = cats_speex__le32(p + 14);
    seq = cats_speex__le32(p + 18);
    gp = cats_speex__le64(p + 6);
    data = p + head;
    if (!pages) {
      if (!(flags & 2u) || (flags & 1u) || seq != 0u || gp != 0u)
        return CATS_SPEEX_CORRUPT;
      serial = ser;
    } else if ((flags & 2u) || ser != serial || seq != sequence ||
               (!!(flags & 1u) != continued))return CATS_SPEEX_CORRUPT;
    if (pages == UINT_MAX || seq == UINT32_MAX)return CATS_SPEEX_UNSUPPORTED;
    sequence = seq + 1u;
    pages++;
    /* Establish the Ogg encoder-delay offset before dispatching any audio
     * from this page. The two headers and optional extra headers count as
     * completed packets but do not advance the sample timeline. */
    if (rate && completed && !bias_known && !(flags & 4u) && gp != UINT64_MAX) {
      unsigned head_left = packet_index < 2u+extras ? 2u+extras - packet_index : 0u;
      unsigned data_packets = completed > head_left ? completed - head_left : 0u;
      if (data_packets) {
        uint64_t frame_duration = (uint64_t)per * frames_per_packet;
        uint64_t total_packets = (uint64_t)audio_count + data_packets;
        if (total_packets > UINT64_MAX / frame_duration)return CATS_SPEEX_CORRUPT;
        {
          uint64_t expected = total_packets * frame_duration;
          if (gp > expected || expected - gp >= frame_duration)return CATS_SPEEX_CORRUPT;
          bias = expected - gp;
          bias_known = 1;
        }
      }
    }
    for (i = 0u; i < nseg; i++) {
      unsigned count = laces[i];
      if (count > CATS_SPEEX_PACKET_MAX - pending)return CATS_SPEEX_UNSUPPORTED;
      if (count)memcpy(packet + pending, data + at, count);
      pending += count;
      at += count;
      if (count < 255u) {
        /* One complete packet is present, potentially carried across pages. */
        if (packet_index == 0u) {
          if (pending != 80u || memcmp(packet, "Speex   ", 8) ||
              cats_speex__le32(packet + 28) != 1u ||
              cats_speex__le32(packet + 32) != 80u ||
              cats_speex__le32(packet + 48) != 1u ||
              cats_speex__le32(packet + 44) != 4u)
            return CATS_SPEEX_UNSUPPORTED;
          rate = cats_speex__le32(packet + 36);
          per = rate / 50u;
          if (cats_speex__rate_mode(rate) != cats_speex__le32(packet + 40) ||
              cats_speex__le32(packet + 56) != per)return CATS_SPEEX_UNSUPPORTED;
          frames_per_packet = cats_speex__le32(packet + 64);
          extras = cats_speex__le32(packet + 68);
          if (!frames_per_packet || frames_per_packet > 16u || extras > 16u)
            return CATS_SPEEX_UNSUPPORTED;
        } else if (packet_index == 1u) {
          /* Speex comments use the Vorbis vendor and comment length fields. */
          size_t cursor = 0u, remaining;
          unsigned j, ncomment;
          if (pending < 8u)return CATS_SPEEX_CORRUPT;
          remaining = cats_speex__le32(packet);
          if (remaining > pending - 8u)return CATS_SPEEX_CORRUPT;
          cursor = 4u+remaining;
          ncomment = cats_speex__le32(packet + cursor);
          cursor += 4u;
          if (ncomment > (pending - cursor) / 4u)return CATS_SPEEX_CORRUPT;
          for (j = 0u; j < ncomment; j++) {
            size_t length;
            if (pending - cursor < 4u)return CATS_SPEEX_CORRUPT;
            length = cats_speex__le32(packet + cursor);
            cursor += 4u;
            if (length > pending - cursor)return CATS_SPEEX_CORRUPT;
            cursor += length;
          }
          if (cursor != pending)return CATS_SPEEX_CORRUPT;
        } else if (packet_index >= 2u+extras) {
          uint64_t duration = (uint64_t)per * frames_per_packet, end;
          int last = (i == (unsigned)last_end_seg);
          if (had_eos || !pending || audio_count == UINT_MAX ||
              nominal > UINT64_MAX - duration)return CATS_SPEEX_CORRUPT;
          nominal += duration;
          if (!bias_known && last && !(flags & 4u) && gp != UINT64_MAX) {
            if (gp > nominal || nominal - gp >= duration)return CATS_SPEEX_CORRUPT;
            bias = nominal - gp;
            bias_known = 1;
          }
          if (bias >= nominal)return CATS_SPEEX_CORRUPT;
          end = nominal - bias;
          if (last && gp != UINT64_MAX) {
            if (flags & 4u) {
              if (gp > end || end - gp >= duration || gp <= last_end)
                return CATS_SPEEX_CORRUPT;
              end = gp;
            } else if (end != gp)return CATS_SPEEX_CORRUPT;
          }
          if (end <= last_end)return CATS_SPEEX_CORRUPT;
          if (sink(user, packet, pending, audio_count, end,
                   !!((flags & 4u) && last)))return CATS_SPEEX_CALLBACK;
          audio_count++;
          last_end = end;
        }
        if (packet_index == UINT_MAX)return CATS_SPEEX_UNSUPPORTED;
        packet_index++;
        pending = 0u;
      }
    }
    continued = pending != 0u;
    if ((flags & 4u)) {
      if (continued || pending || packet_index < 3u+extras || !audio_count ||
          last_end != gp || pos + head + payload != bytes)return CATS_SPEEX_CORRUPT;
      had_eos = 1;
    }
    pos += head + payload;
  }
  if (!had_eos || continued || pending || packet_index < 3u+extras)
    return CATS_SPEEX_UNSUPPORTED;
  if (info) {
    info->sample_rate = rate;
    info->frame_samples = per;
    info->frame_count = audio_count;
    info->valid_samples = last_end;
    info->serial = serial;
  }
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P10 */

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

#ifndef CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P1
#define CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P1

  /* One decoded packet produces exactly 160 samples (20ms at 8000Hz).
   * Packet validation is complete before modifying *state or *dst.
   * The caller must initialize a state once before decoding a stream.
   */
  typedef struct cats_speex_nb1_decoder {
    /* Stateful NB mode-1 vocoder: one 40-sample synthesis lookahead. */
    double old_lsf[10], old_lpc[10], history[10];
    double vocal_prev, vocal_noise, vocal_mean;
    double prev_exc[40], hp[2];
    int voc_offset;
    uint32_t seed;
    unsigned frames;
  } cats_speex_nb1_decoder;

  static inline void cats_speex_nb1_decoder_init(cats_speex_nb1_decoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10u; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1u) / 11.0;
    s->seed = 1000u;
  }

  static inline unsigned cats_speex_nb1__bits(const uint8_t *p, unsigned offset, unsigned count)
  {
    unsigned i, x = 0;
    for (i = 0; i < count; i++)x = (x << 1)|((p[(offset+i)>>3] >> (7u-((offset + i) & 7u))) & 1u);
    return x;
  }
#endif /* CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P1 */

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

#ifndef CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P3
#define CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P3

  /* Packet-level native CELP synthesis. Returns 0 on success, -1 malformed,
   * -2 valid Speex mode not implemented. Decode never silently returns zeros
   * for unsupported speech modes. A digital-silence DTX packet is supported.
   * Playback accuracy is limited to the low-rate mode-1 vocoder profile.
   */
  /* Speex-derived deterministic PRNG sequence for the vocoder's
   * stochastic excitation. The mantissa mapping is normalized to the scale
   * confirmed by independent libspeex PCM comparisons on the supported path.
   * The byte pattern is interpreted as IEEE-754 float using memcpy, avoiding
   * strict-aliasing violations and signed-overflow UB. C99 float must be IEEE-754
   * 32-bit for exact PRNG parity; other implementations return a bounded fallback. */
  static inline double cats_speex_nb1__noise(uint32_t *seed)
  {
    uint32_t bits;
    float number;
    *seed = *seed * 1664525u+1013904223u;
    bits = 0x3f800000u | (*seed & 0x007fffffu);
    if (sizeof(number) == 4u) {
      memcpy(&number, &bits, 4u);
      return ((double)number - 1.5);
    }
    return (double)((*seed >> 8u) & 0xffffffu) / 16777216.0 - 0.5;
  }

  /* Exact structure of floating-point narrowband output HPF, coefficients from
   * Speex BSD-3. This is a 2-pole transposed direct-form II filter. */
  static inline double cats_speex_nb1__hpf(cats_speex_nb1_decoder *s, double sample)
  {
    const double z0 = 0.96446, z1 = -1.92879, z2 = 0.96446;
    const double p1 = -1.92683, p2 = 0.93071;
    const double out = z0 * sample + s->hp[0];
    s->hp[0] = z1 * sample - p1 * out + s->hp[1];
    s->hp[1] = z2 * sample - p2 * out;
    return out;
  }
#endif /* CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P3 */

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

#ifndef CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P5
#define CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P5

  /* Reference-compatible Mode-1 synthesis stages: LSP inverse VQ, vocoder
   * periodic+stochastic excitation, 40-sample excitation latency, subframe
   * interpolation, LPC synthesis and output highpass. Does not implement Speex
   * enhancement or packet-loss concealment; floating arithmetic differs from
   * libspeex, so sample/bit exact equality is not promised. */
  static inline int cats_speex_nb1_decode_packet(cats_speex_nb1_decoder *state,
      const uint8_t *packet, size_t bytes, int16_t dst[160])
  {
    cats_speex_nb1_decoder next;
    int16_t sample[160];
    unsigned mode, pitch, pitch_gain, exc_gain, i, sub;
    double lsf[10], interp[10], lpc[10], exc[160], delay[160], gain, g;
    if (!state || !packet || !dst || !bytes)return -1;
    if (packet[0] & 0x80u)return -2;
    mode = (packet[0] >> 3) & 15u;
    if (mode == 0u) {
      if (bytes != 1u)return -1;
      memset(sample, 0, sizeof(sample));
      next = *state;
      next.frames++;
      memcpy(dst, sample, sizeof(sample));
      *state = next;
      return 0;
    }
    if (mode != 1u)return -2;
    if (bytes != 6u)return -1;
    pitch = 17u+cats_speex_nb1__bits(packet, 23u, 7u);
    pitch_gain = cats_speex_nb1__bits(packet, 30u, 4u);
    exc_gain = cats_speex_nb1__bits(packet, 34u, 5u);
    if (pitch < 17u || pitch > 144u)return -1;
    next = *state;
    cats_speex_nb1__lsf(cats_speex_nb1__bits(packet, 5u, 18u), lsf);
    /* Frame initial LSP state follows the first frame rather than an invented
     * transition from the initial identity filter. */
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    gain = exp((double)exc_gain / 3.5);
    g = 1.5 * ((double)pitch_gain / 15.0 - 0.2);
    if (g < 0.0)g = 0.0;
    else if (g > 1.0)g = 1.0;
    for (sub = 0; sub < 4u; sub++) {
      double pulses[40] = {0.0};
      while (next.voc_offset < 40) {
        if (next.voc_offset >= 0)pulses[next.voc_offset] = g * sqrt(2.0 * pitch) * gain;
        next.voc_offset += (int)pitch;
      }
      next.voc_offset -= 40;
      for (i = 0; i < 40u; i++) {
        unsigned index = sub * 40u+i;
        double innovation = cats_speex_nb1__noise(&next.seed) * gain;
        double raw = pulses[i], shaped;
        shaped = 0.7 * raw + 0.3 * next.vocal_prev +
                 (1.0 - 0.85 * g) * innovation - (0.15 * g) * next.vocal_noise;
        next.vocal_prev = raw;
        next.vocal_noise = innovation;
        next.vocal_mean = 0.8 * next.vocal_mean + 0.2 * shaped;
        exc[index] = shaped - next.vocal_mean;
      }
    }
    /* The floating reference writes a 40-sample delayed excitation signal to
     * its LPC synthesis filter. Persist the 40-sample tail for the next packet. */
    memcpy(delay, next.prev_exc, 40u * sizeof(double));
    memcpy(delay + 40u, exc, 120u * sizeof(double));
    memcpy(next.prev_exc, exc + 120u, 40u * sizeof(double));
    for (sub = 0u; sub < 4u; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lpc);
      for (i = 0u; i < 40u; i++) {
        unsigned k, idx = sub * 40u+i;
        double y = delay[idx] + next.history[0], hp;
        for (k = 0u; k < 9u; k++)next.history[k] = next.history[k + 1u] - next.old_lpc[k] * y;
        next.history[9u] = -next.old_lpc[9u] * y;
        hp = cats_speex_nb1__hpf(&next, y);
        if (!isfinite(hp))return -1;
        if (hp > 30000.0)hp = 30000.0;
        if (hp < -30000.0)hp = -30000.0;
        sample[idx] = (int16_t)(hp >= 0.0 ? hp + 0.5 : hp - 0.5);
      }
      memcpy(next.old_lpc, lpc, sizeof(lpc));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    next.frames++;
    memcpy(dst, sample, sizeof(sample));
    *state = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB1_NATIVE_DECODE_H_P5 */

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

#ifndef CATS_NATIVE_SPEEX_NB8_NATIVE_H_P2
#define CATS_NATIVE_SPEEX_NB8_NATIVE_H_P2

  typedef struct cats_speex_nb8_decoder {
    double old_lsf[10], old_lpc[10], history[10], prev_exc[40];
    double exc_history[144], hp[2];
    unsigned frames;
  } cats_speex_nb8_decoder;
#endif /* CATS_NATIVE_SPEEX_NB8_NATIVE_H_P2 */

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

#ifndef CATS_NATIVE_SPEEX_NB8_NATIVE_H_P5
#define CATS_NATIVE_SPEEX_NB8_NATIVE_H_P5

  static inline void cats_speex_nb8_decoder_init(cats_speex_nb8_decoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB8_NATIVE_H_P5 */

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

#ifndef CATS_NATIVE_SPEEX_NB8_NATIVE_H_P7
#define CATS_NATIVE_SPEEX_NB8_NATIVE_H_P7

  /* Decode only NB Mode 8, plus explicit DTX mode 0. Each successful frame
   * advances state atomically; unsupported packet modes fail closed.
   * The 40-sample pipeline delay and interpolated LPC match the NB family.
   * Numeric results can differ from the official libspeex decoder. */
  static inline int cats_speex_nb8_decode_packet(cats_speex_nb8_decoder *dec,
      const uint8_t *packet, size_t bytes, int16_t out[160])
  {
    cats_speex_nb8_decoder next;
    int16_t samples[160];
    double lsf[10], interp[10], lpc[10], exc[160], delay[160];
    unsigned i, j, sub, lag, pg, qe, mode, code[8];
    double gain, g;
    if (!dec || !packet || !bytes || !out)return -1;
    if (packet[0] & 0x80u)return -2;
    mode = (packet[0] >> 3) & 15u;
    if (mode == 0u) {
      if (bytes != 1u)return -1;
      next = *dec;
      memset(samples, 0, sizeof(samples));
      next.frames++;
      memcpy(out, samples, sizeof(samples));
      *dec = next;
      return 0;
    }
    if (mode != 8u)return -2;
    if (bytes != 10u)return -1;
    lag = 17u+cats_speex_nb1__bits(packet, 23u, 7u);
    pg = cats_speex_nb1__bits(packet, 30u, 4u);
    qe = cats_speex_nb1__bits(packet, 34u, 5u);
    for (i = 0; i < 8; i++)code[i] = cats_speex_nb1__bits(packet, 39u+5u * i, 5u);
    if (lag < 17u || lag > 144u)return -1;
    next = *dec;
    gain = exp((double)qe / 3.5) / 32.0;
    g = (double)pg / 15.;
    cats_speex_nb1__lsf(cats_speex_nb1__bits(packet, 5u, 18u), lsf);
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    for (i = 0; i < 160; i++) {
      const unsigned b = code[i / 20u], k = i % 20u;
      double past = next.exc_history[144u-lag];
      double v = g * past + gain * (double)cats_spx__exc_20_32[b * 20u+k];
      for (j = 0; j < 143; j++)next.exc_history[j] = next.exc_history[j + 1u];
      next.exc_history[143] = v;
      exc[i] = v;
    }
    memcpy(delay, next.prev_exc, 40u * sizeof(double));
    memcpy(delay + 40u, exc, 120u * sizeof(double));
    memcpy(next.prev_exc, exc + 120u, 40u * sizeof(double));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lpc);
      for (i = 0; i < 40; i++) {
        unsigned idx = sub * 40u+i;
        double y = delay[idx] + next.history[0], hp;
        for (j = 0; j < 9; j++)next.history[j] = next.history[j + 1u] - next.old_lpc[j] * y;
        next.history[9] = -next.old_lpc[9] * y;
        hp = 0.96446 * y + next.hp[0];
        next.hp[0] = -1.92879 * y + 1.92683 * hp + next.hp[1];
        next.hp[1] = 0.96446 * y - 0.93071 * hp;
        if (!isfinite(hp))return -1;
        if (hp > 32767.)hp = 32767.;
        if (hp < -32768.)hp = -32768.;
        samples[idx] = (int16_t)(hp >= 0 ? hp + 0.5 : hp - 0.5);
      }
      memcpy(next.old_lpc, lpc, sizeof(lpc));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    next.frames++;
    memcpy(out, samples, sizeof(samples));
    *dec = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB8_NATIVE_H_P7 */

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

#ifndef CATS_NATIVE_SPEEX_NB2_NATIVE_H_P2
#define CATS_NATIVE_SPEEX_NB2_NATIVE_H_P2

  typedef struct cats_speex_nb2_decoder {
    double old_lsf[10], old_lpc[10], history[10], excitation[160];
    double delay[40], highpass[2];
    unsigned frames;
  } cats_speex_nb2_decoder;
#endif /* CATS_NATIVE_SPEEX_NB2_NATIVE_H_P2 */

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

#ifndef CATS_NATIVE_SPEEX_NB2_NATIVE_H_P4
#define CATS_NATIVE_SPEEX_NB2_NATIVE_H_P4

  static inline void cats_speex_nb2_decoder_init(cats_speex_nb2_decoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB2_NATIVE_H_P4 */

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

#ifndef CATS_NATIVE_SPEEX_NB2_NATIVE_H_P6
#define CATS_NATIVE_SPEEX_NB2_NATIVE_H_P6

  /* Constrained independent CELP synthesizer. Shape, gains, timing and packet
   * bits follow the Speex standard; no bit-exact match to the libspeex
   * postfilter or perceptual enhancement is claimed. Invalid data leaves
   * output and state untouched. */
  static inline int cats_speex_nb2_decode_packet(cats_speex_nb2_decoder *s,
      const uint8_t *packet, size_t bytes, int16_t dst[160])
  {
    cats_speex_nb2_decoder next;
    int16_t out[160];
    double lsf[10], exc[160], delayed[160], interp[10], lp[10];
    unsigned i, j, sub, mode, lag, level, pg[4], cb[16];
    if (!s || !packet || !bytes || !dst)return -1;
    if (packet[0] & 0x80u)return -2;
    mode = (packet[0] >> 3u) & 15u;
    if (mode == 0u) {
      if (bytes != 1u)return -1;
      next = *s;
      next.frames++;
      memset(out, 0, sizeof(out));
      memcpy(dst, out, sizeof(out));
      *s = next;
      return 0;
    }
    if (mode != 2u)return -2;
    if (bytes != 15u)return -1;
    lag = 17u+cats_speex_nb1__bits(packet, 23u, 7u);
    level = cats_speex_nb1__bits(packet, 30u, 5u);
    if (lag < 17u || lag > 144u)return -1;
    for (sub = 0; sub < 4; sub++) {
      pg[sub] = cats_speex_nb1__bits(packet, 35u+21u * sub, 5u);
      for (j = 0; j < 4; j++)cb[4u * sub + j] = cats_speex_nb1__bits(packet, 40u+21u * sub + 4u * j, 4u);
    }
    next = *s;
    cats_speex_nb1__lsf(cats_speex_nb1__bits(packet, 5u, 18u), lsf);
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    for (sub = 0; sub < 4; sub++) {
      double hist[160], predicted[40];
      double gain = exp((double)level / 3.5) / 32.0;
      memcpy(hist, next.excitation, sizeof(hist));
      cats_speex_nb2_pitch(hist, lag, pg[sub], predicted);
      for (i = 0; i < 40; i++) {
        double v = predicted[i] + gain * cats_spx2_exc[cb[4u * sub + i / 10u] * 10u+i % 10u];
        if (!isfinite(v) || fabs(v) > 1e9)return -1;
        exc[sub * 40u+i] = v;
      }
      memmove(next.excitation, next.excitation + 40, 120u * sizeof(double));
      memcpy(next.excitation + 120u, exc + sub * 40u, 40u * sizeof(double));
    }
    memcpy(delayed, next.delay, sizeof(next.delay));
    memcpy(delayed + 40u, exc, 120u * sizeof(double));
    memcpy(next.delay, exc + 120u, sizeof(next.delay));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lp);
      for (i = 0; i < 40; i++) {
        unsigned at = sub * 40u+i;
        double y = delayed[at] + next.history[0], hp;
        for (j = 0; j < 9; j++)next.history[j] = next.history[j + 1u] - next.old_lpc[j] * y;
        next.history[9] = -next.old_lpc[9] * y;
        hp = 0.96446 * y + next.highpass[0];
        next.highpass[0] = -1.92879 * y + 1.92683 * hp + next.highpass[1];
        next.highpass[1] = 0.96446 * y - 0.93071 * hp;
        if (!isfinite(hp))return -1;
        if (hp > 32767)hp = 32767;
        if (hp < -32768)hp = -32768;
        out[at] = (int16_t)(hp >= 0 ? hp + 0.5 : hp - 0.5);
      }
      memcpy(next.old_lpc, lp, sizeof(lp));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    next.frames++;
    memcpy(dst, out, sizeof(out));
    *s = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB2_NATIVE_H_P6 */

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

#ifndef CATS_NATIVE_SPEEX_NB3_NATIVE_H_P2
#define CATS_NATIVE_SPEEX_NB3_NATIVE_H_P2

  typedef struct cats_speex_nb3_decoder {
    double old_lsf[10], old_lpc[10], history[10], excitation[160];
    double delay[40], highpass[2];
    unsigned frames;
  } cats_speex_nb3_decoder;
#endif /* CATS_NATIVE_SPEEX_NB3_NATIVE_H_P2 */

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

#ifndef CATS_NATIVE_SPEEX_NB3_NATIVE_H_P4
#define CATS_NATIVE_SPEEX_NB3_NATIVE_H_P4

  static inline void cats_speex_nb3_decoder_init(cats_speex_nb3_decoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB3_NATIVE_H_P4 */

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

#ifndef CATS_NATIVE_SPEEX_NB3_NATIVE_H_P6
#define CATS_NATIVE_SPEEX_NB3_NATIVE_H_P6

  static inline int cats_speex_nb3_decode_packet(cats_speex_nb3_decoder *s,
      const uint8_t *packet, size_t bytes, int16_t pcm[160])
  {
    cats_speex_nb3_decoder next;
    int16_t out[160];
    double lsf[10], delayed[160], interp[10], lp[10], exc[160];
    unsigned mode, level, sub, i, j, lag, pg, sg, cb[4];
    if (!s || !packet || !pcm || !bytes)return -1;
    if (packet[0] & 0x80u)return -2;
    mode = (packet[0] >> 3u) & 15u;
    if (!mode) {
      if (bytes != 1u)return -1;
      next = *s;
      next.frames++;
      memset(out, 0, sizeof(out));
      memcpy(pcm, out, sizeof(out));
      *s = next;
      return 0;
    }
    if (mode != 3u)return -2;
    if (bytes != 20u)return -1;
    next = *s;
    cats_speex_nb1__lsf(cats_speex_nb1__bits(packet, 5u, 18u), lsf);
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    level = cats_speex_nb1__bits(packet, 23u, 5u);
    for (sub = 0; sub < 4; sub++) {
      unsigned off = 28u+sub * 33u;
      double pitch[40], gain;
      lag = 17u+cats_speex_nb1__bits(packet, off, 7u);
      pg = cats_speex_nb1__bits(packet, off + 7u, 5u);
      sg = cats_speex_nb1__bits(packet, off + 12u, 1u);
      if (lag < 17u || lag > 144u || pg > 31u || sg > 1u)return -1;
      gain = exp((double)level / 3.5) / 32.0 * cats_spx3_subgain[sg];
      for (j = 0; j < 4; j++)cb[j] = cats_speex_nb1__bits(packet, off + 13u+j * 5u, 5u);
      cats_speex_nb2_pitch(next.excitation, lag, pg, pitch);
      for (i = 0; i < 40; i++) {
        double e = pitch[i] + gain * cats_spx3_exc[cb[i / 10u] * 10u+i % 10u];
        if (!isfinite(e) || fabs(e) > 1e9)return -1;
        exc[sub * 40u+i] = e;
      }
      memmove(next.excitation, next.excitation + 40u, 120u * sizeof(double));
      memcpy(next.excitation + 120u, exc + sub * 40u, 40u * sizeof(double));
    }
    memcpy(delayed, next.delay, sizeof(next.delay));
    memcpy(delayed + 40u, exc, 120u * sizeof(double));
    memcpy(next.delay, exc + 120u, sizeof(next.delay));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lp);
      for (i = 0; i < 40; i++) {
        unsigned at = sub * 40u+i;
        double y = delayed[at] + next.history[0], hp;
        for (j = 0; j < 9; j++)next.history[j] = next.history[j + 1u] - next.old_lpc[j] * y;
        next.history[9] = -next.old_lpc[9] * y;
        hp = 0.96446 * y + next.highpass[0];
        next.highpass[0] = -1.92879 * y + 1.92683 * hp + next.highpass[1];
        next.highpass[1] = 0.96446 * y - 0.93071 * hp;
        if (!isfinite(hp))return -1;
        if (hp > 32767.)hp = 32767.;
        if (hp < -32768.)hp = -32768.;
        out[at] = (int16_t)(hp >= 0 ? hp + 0.5 : hp - 0.5);
      }
      memcpy(next.old_lpc, lp, sizeof(lp));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    next.frames++;
    memcpy(pcm, out, sizeof(out));
    *s = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB3_NATIVE_H_P6 */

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

#ifndef CATS_NATIVE_SPEEX_NB4_NATIVE_H_P2
#define CATS_NATIVE_SPEEX_NB4_NATIVE_H_P2

  typedef struct cats_speex_nb4_decoder {
    double old_lsf[10], old_lpc[10], history[10], excitation[160];
    double delay[40], highpass[2];
    unsigned frames;
  } cats_speex_nb4_decoder;
#endif /* CATS_NATIVE_SPEEX_NB4_NATIVE_H_P2 */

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

#ifndef CATS_NATIVE_SPEEX_NB4_NATIVE_H_P4
#define CATS_NATIVE_SPEEX_NB4_NATIVE_H_P4

  static inline void cats_speex_nb4_decoder_init(cats_speex_nb4_decoder *s)
  {
    unsigned i;
    if (!s)return;
    memset(s, 0, sizeof(*s));
    for (i = 0; i < 10; i++)s->old_lsf[i] = 3.14159265358979323846 * (i + 1) / 11.;
  }
#endif /* CATS_NATIVE_SPEEX_NB4_NATIVE_H_P4 */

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

#ifndef CATS_NATIVE_SPEEX_NB4_NATIVE_H_P6
#define CATS_NATIVE_SPEEX_NB4_NATIVE_H_P6

  static inline int cats_speex_nb4_decode_packet(cats_speex_nb4_decoder *s,
      const uint8_t *packet, size_t bytes, int16_t pcm[160])
  {
    cats_speex_nb4_decoder next;
    int16_t out[160];
    double lsf[10], delayed[160], interp[10], lp[10], exc[160];
    unsigned mode, level, sub, i, j, lag, pg, sg, cb[5];
    if (!s || !packet || !pcm || !bytes)return -1;
    if (packet[0] & 0x80u)return -2;
    mode = (packet[0] >> 3u) & 15u;
    if (!mode) {
      if (bytes != 1u)return -1;
      next = *s;
      next.frames++;
      memset(out, 0, sizeof(out));
      memcpy(pcm, out, sizeof(out));
      *s = next;
      return 0;
    }
    if (mode != 4u)return -2;
    if (bytes != 28u)return -1;
    next = *s;
    cats_speex_nb1__lsf(cats_speex_nb1__bits(packet, 5u, 18u), lsf);
    if (!next.frames)memcpy(next.old_lsf, lsf, sizeof(lsf));
    level = cats_speex_nb1__bits(packet, 23u, 5u);
    for (sub = 0; sub < 4; sub++) {
      unsigned off = 28u+sub * 48u;
      double pitch[40], gain;
      lag = 17u+cats_speex_nb1__bits(packet, off, 7u);
      pg = cats_speex_nb1__bits(packet, off + 7u, 5u);
      sg = cats_speex_nb1__bits(packet, off + 12u, 1u);
      if (lag < 17u || lag > 144u || pg > 31u || sg > 1u)return -1;
      gain = exp((double)level / 3.5) / 32.0 * cats_spx4_subgain[sg];
      for (j = 0; j < 5; j++)cb[j] = cats_speex_nb1__bits(packet, off + 13u+j * 7u, 7u);
      cats_speex_nb2_pitch(next.excitation, lag, pg, pitch);
      for (i = 0; i < 40; i++) {
        double e = pitch[i] + gain * cats_spx4_exc[cb[i / 8u] * 8u+i % 8u];
        if (!isfinite(e) || fabs(e) > 1e9)return -1;
        exc[sub * 40u+i] = e;
      }
      memmove(next.excitation, next.excitation + 40u, 120u * sizeof(double));
      memcpy(next.excitation + 120u, exc + sub * 40u, 40u * sizeof(double));
    }
    memcpy(delayed, next.delay, sizeof(next.delay));
    memcpy(delayed + 40u, exc, 120u * sizeof(double));
    memcpy(next.delay, exc + 120u, sizeof(next.delay));
    for (sub = 0; sub < 4; sub++) {
      cats_speex_nb1__lsp_interp(next.old_lsf, lsf, interp, sub);
      cats_speex_nb1__lsp_to_lpc(interp, lp);
      for (i = 0; i < 40; i++) {
        unsigned at = sub * 40u+i;
        double y = delayed[at] + next.history[0], hp;
        for (j = 0; j < 9; j++)next.history[j] = next.history[j + 1u] - next.old_lpc[j] * y;
        next.history[9] = -next.old_lpc[9] * y;
        hp = 0.96446 * y + next.highpass[0];
        next.highpass[0] = -1.92879 * y + 1.92683 * hp + next.highpass[1];
        next.highpass[1] = 0.96446 * y - 0.93071 * hp;
        if (!isfinite(hp))return -1;
        if (hp > 32767.)hp = 32767.;
        if (hp < -32768.)hp = -32768.;
        out[at] = (int16_t)(hp >= 0 ? hp + 0.5 : hp - 0.5);
      }
      memcpy(next.old_lpc, lp, sizeof(lp));
    }
    memcpy(next.old_lsf, lsf, sizeof(lsf));
    next.frames++;
    memcpy(pcm, out, sizeof(out));
    *s = next;
    return 0;
  }
#endif /* CATS_NATIVE_SPEEX_NB4_NATIVE_H_P6 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_SPEEX_H_P15
#define CATS_SPEEX_H_P15

/* ---- end cats_native_speex_nb4_native.h ---- */

/* v732: restricted 3.95-kbps Speex NB Mode 8 Ogg -> signed PCM.
 * Two-pass validation keeps caller output intact for invalid Ogg/packets.
 * This does not accept arbitrary higher-rate NB/WB/UWB Speex modes. */
typedef struct cats_speex_nb8_ogg_context {
  cats_speex_nb8_decoder dec;
  int16_t *dst;
  size_t count, capacity;
  uint64_t previous;
  int error;
} cats_speex_nb8_ogg_context;

static inline int cats_speex_nb8_ogg_callback(void *user, const uint8_t *p,
    size_t bytes, unsigned index, uint64_t end_sample, int eos)
{
  cats_speex_nb8_ogg_context *ctx = (cats_speex_nb8_ogg_context*)user;
  int16_t frame[160];
  size_t valid;
  int rc;
  (void)index;
  if (end_sample <= ctx->previous || end_sample - ctx->previous > 160u ||
      (!eos && end_sample - ctx->previous != 160u)) {
    ctx->error = CATS_SPEEX_UNSUPPORTED;
    return -1;
  }
  valid = (size_t)(end_sample - ctx->previous);
  if (valid > ctx->capacity - ctx->count) {
    ctx->error = CATS_SPEEX_INVALID;
    return -1;
  }
  rc = cats_speex_nb8_decode_packet(&ctx->dec, p, bytes, frame);
  if (rc) {
    ctx->error = rc == -2 ? CATS_SPEEX_UNSUPPORTED : CATS_SPEEX_CORRUPT;
    return -1;
  }
  if (ctx->dst)memcpy(ctx->dst + ctx->count, frame, valid * sizeof(int16_t));
  ctx->count += valid;
  ctx->previous = end_sample;
  return 0;
}

static inline int cats_speex_nb8_decode_ogg(const uint8_t *ogg, size_t n,
    int16_t *pcm, size_t capacity, size_t *written)
{
  cats_speex_nb8_ogg_context c;
  cats_speex_info info;
  int rc;
  if (written) * written = 0;
  if (!ogg || !written || (!pcm && capacity))return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = SIZE_MAX;
  cats_speex_nb8_decoder_init(&c.dec);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb8_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  if (info.sample_rate != 8000u || info.valid_samples != c.count)return CATS_SPEEX_UNSUPPORTED;
  if (!pcm) {
    *written = c.count;
    return CATS_SPEEX_OK;
  }
  if (capacity < c.count)return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = capacity;
  c.dst = pcm;
  cats_speex_nb8_decoder_init(&c.dec);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb8_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  *written = c.count;
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P15 */

#ifndef CATS_SPEEX_H_P17
#define CATS_SPEEX_H_P17

/* v730: Ogg Speex NB Mode 1 -> signed 16-bit 8kHz PCM, no codec SDK.
 * A validation/size pass precedes writing. Unsupported modes fail closed;
 * output remains unchanged if any packet or Ogg page is invalid.
 * The decoder is a low-bitrate vocoder approximation, NOT bit-exact Speex.
 */
typedef struct cats_speex_nb1__ogg_ctx {
  cats_speex_nb1_decoder decoder;
  int16_t *output;
  size_t count, capacity;
  uint64_t prev_end;
  int error;
} cats_speex_nb1__ogg_ctx;

static inline int cats_speex_nb1__ogg_sink(void *user, const uint8_t *data,
    size_t bytes, unsigned index, uint64_t end_sample, int eos)
{
  cats_speex_nb1__ogg_ctx *ctx = (cats_speex_nb1__ogg_ctx*)user;
  int16_t frame[160];
  size_t valid;
  (void)index;
  if (end_sample <= ctx->prev_end || end_sample - ctx->prev_end > 160u ||
      (!eos && end_sample - ctx->prev_end != 160u)) {
    ctx->error = CATS_SPEEX_UNSUPPORTED;
    return -1;
  }
  valid = (size_t)(end_sample - ctx->prev_end);
  if (valid > SIZE_MAX - ctx->count || valid > ctx->capacity - ctx->count) {
    ctx->error = CATS_SPEEX_INVALID;
    return -1;
  }
  {
    int rc = cats_speex_nb1_decode_packet(&ctx->decoder, data, bytes, frame);
    if (rc) {
      ctx->error = rc == -2 ? CATS_SPEEX_UNSUPPORTED : CATS_SPEEX_CORRUPT;
      return -1;
    }
  }
  if (ctx->output)memcpy(ctx->output + ctx->count, frame, valid * sizeof(int16_t));
  ctx->count += valid;
  ctx->prev_end = end_sample;
  return 0;
}

static inline int cats_speex_nb1_decode_ogg(const uint8_t *src, size_t size,
    int16_t *pcm, size_t sample_capacity, size_t *samples_written)
{
  cats_speex_nb1__ogg_ctx ctx;
  cats_speex_info info;
  int rc;
  if (samples_written) * samples_written = 0;
  if (!src || !samples_written || (!pcm && sample_capacity))return CATS_SPEEX_INVALID;
  memset(&ctx, 0, sizeof(ctx));
  memset(&info, 0, sizeof(info));
  ctx.capacity = SIZE_MAX;
  cats_speex_nb1_decoder_init(&ctx.decoder);
  rc = cats_speex_ogg_decode(src, size, cats_speex_nb1__ogg_sink, &ctx, &info);
  if (rc)return ctx.error ? ctx.error : rc;
  if (info.sample_rate != 8000u || info.valid_samples != ctx.count)
    return CATS_SPEEX_UNSUPPORTED;
  if (!pcm) {
    *samples_written = ctx.count;
    return CATS_SPEEX_OK;
  }
  if (sample_capacity < ctx.count)return CATS_SPEEX_INVALID;
  memset(&ctx, 0, sizeof(ctx));
  ctx.output = pcm;
  ctx.capacity = sample_capacity;
  cats_speex_nb1_decoder_init(&ctx.decoder);
  rc = cats_speex_ogg_decode(src, size, cats_speex_nb1__ogg_sink, &ctx, &info);
  if (rc)return ctx.error ? ctx.error : rc;
  *samples_written = ctx.count;
  return CATS_SPEEX_OK;
}

/* v734: native Speex Narrowband Mode 2 (5.95 kbps) encoder/decoder,
 * one restricted standard-conformant 119-bit frame at a time. This is
 * not a general Speex Narrowband/Wideband implementation. */
typedef struct cats_speex_nb2_ogg_context {
  cats_speex_nb2_decoder decoder;
  int16_t *dst;
  size_t count, capacity;
  uint64_t previous;
  int error;
} cats_speex_nb2_ogg_context;

static inline int cats_speex_nb2_ogg_callback(void *user, const uint8_t *p,
    size_t bytes, unsigned index, uint64_t end_sample, int eos)
{
  cats_speex_nb2_ogg_context *ctx = (cats_speex_nb2_ogg_context*)user;
  int16_t frame[160];
  size_t valid;
  int rc;
  (void)index;
  if (end_sample <= ctx->previous || end_sample - ctx->previous > 160u ||
      (!eos && end_sample - ctx->previous != 160u)) {
    ctx->error = CATS_SPEEX_UNSUPPORTED;
    return -1;
  }
  valid = (size_t)(end_sample - ctx->previous);
  if (valid > ctx->capacity - ctx->count) {
    ctx->error = CATS_SPEEX_INVALID;
    return -1;
  }
  rc = cats_speex_nb2_decode_packet(&ctx->decoder, p, bytes, frame);
  if (rc) {
    ctx->error = rc == -2 ? CATS_SPEEX_UNSUPPORTED : CATS_SPEEX_CORRUPT;
    return -1;
  }
  if (ctx->dst)memcpy(ctx->dst + ctx->count, frame, valid * sizeof(int16_t));
  ctx->count += valid;
  ctx->previous = end_sample;
  return 0;
}

/* When pcm is NULL, only count/validate the audio; neither the destination
 * nor *written is modified on failure except that *written is set to zero. */
static inline int cats_speex_nb2_decode_ogg(const uint8_t *ogg, size_t n,
    int16_t *pcm, size_t capacity, size_t *written)
{
  cats_speex_nb2_ogg_context c;
  cats_speex_info info;
  int rc;
  if (written) * written = 0;
  if (!ogg || !written || (!pcm && capacity))return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = SIZE_MAX;
  cats_speex_nb2_decoder_init(&c.decoder);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb2_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  if (info.sample_rate != 8000u || info.valid_samples != c.count)return CATS_SPEEX_UNSUPPORTED;
  if (!pcm) {
    *written = c.count;
    return CATS_SPEEX_OK;
  }
  if (capacity < c.count)return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = capacity;
  c.dst = pcm;
  cats_speex_nb2_decoder_init(&c.decoder);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb2_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  *written = c.count;
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P17 */

#ifndef CATS_SPEEX_H_P19
#define CATS_SPEEX_H_P19

/* v735: Restricted Speex NB Mode 3 (8kbps), actual PCM16 encode/decode. */
typedef struct cats_speex_nb3_ogg_context {
  cats_speex_nb3_decoder decoder;
  int16_t *dst;
  size_t count, capacity;
  uint64_t previous;
  int error;
} cats_speex_nb3_ogg_context;

static inline int cats_speex_nb3_ogg_callback(void *user, const uint8_t *p,
    size_t bytes, unsigned index, uint64_t end_sample, int eos)
{
  cats_speex_nb3_ogg_context *ctx = (cats_speex_nb3_ogg_context*)user;
  int16_t frame[160];
  size_t valid;
  int rc;
  (void)index;
  if (end_sample <= ctx->previous || end_sample - ctx->previous > 160u ||
      (!eos && end_sample - ctx->previous != 160u)) {
    ctx->error = CATS_SPEEX_UNSUPPORTED;
    return -1;
  }
  valid = (size_t)(end_sample - ctx->previous);
  if (valid > ctx->capacity - ctx->count) {
    ctx->error = CATS_SPEEX_INVALID;
    return -1;
  }
  rc = cats_speex_nb3_decode_packet(&ctx->decoder, p, bytes, frame);
  if (rc) {
    ctx->error = rc == -2 ? CATS_SPEEX_UNSUPPORTED : CATS_SPEEX_CORRUPT;
    return -1;
  }
  if (ctx->dst)memcpy(ctx->dst + ctx->count, frame, valid * sizeof(int16_t));
  ctx->count += valid;
  ctx->previous = end_sample;
  return 0;
}

static inline int cats_speex_nb3_decode_ogg(const uint8_t *ogg, size_t n,
    int16_t *pcm, size_t capacity, size_t *written)
{
  cats_speex_nb3_ogg_context c;
  cats_speex_info info;
  int rc;
  if (written) * written = 0;
  if (!ogg || !written || (!pcm && capacity))return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = SIZE_MAX;
  cats_speex_nb3_decoder_init(&c.decoder);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb3_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  if (info.sample_rate != 8000u || info.valid_samples != c.count)return CATS_SPEEX_UNSUPPORTED;
  if (!pcm) {
    *written = c.count;
    return CATS_SPEEX_OK;
  }
  if (capacity < c.count)return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = capacity;
  c.dst = pcm;
  cats_speex_nb3_decoder_init(&c.decoder);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb3_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  *written = c.count;
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P19 */

#ifndef CATS_SPEEX_H_P21
#define CATS_SPEEX_H_P21

/* v740: Restricted Speex NB Mode 4 (11kbps), actual PCM16 encode/decode. */
typedef struct cats_speex_nb4_ogg_context {
  cats_speex_nb4_decoder decoder;
  int16_t *dst;
  size_t count, capacity;
  uint64_t previous;
  int error;
} cats_speex_nb4_ogg_context;

static inline int cats_speex_nb4_ogg_callback(void *user, const uint8_t *p,
    size_t bytes, unsigned index, uint64_t end_sample, int eos)
{
  cats_speex_nb4_ogg_context *ctx = (cats_speex_nb4_ogg_context*)user;
  int16_t frame[160];
  size_t valid;
  int rc;
  (void)index;
  if (end_sample <= ctx->previous || end_sample - ctx->previous > 160u ||
      (!eos && end_sample - ctx->previous != 160u)) {
    ctx->error = CATS_SPEEX_UNSUPPORTED;
    return -1;
  }
  valid = (size_t)(end_sample - ctx->previous);
  if (valid > ctx->capacity - ctx->count) {
    ctx->error = CATS_SPEEX_INVALID;
    return -1;
  }
  rc = cats_speex_nb4_decode_packet(&ctx->decoder, p, bytes, frame);
  if (rc) {
    ctx->error = rc == -2 ? CATS_SPEEX_UNSUPPORTED : CATS_SPEEX_CORRUPT;
    return -1;
  }
  if (ctx->dst)memcpy(ctx->dst + ctx->count, frame, valid * sizeof(int16_t));
  ctx->count += valid;
  ctx->previous = end_sample;
  return 0;
}

static inline int cats_speex_nb4_decode_ogg(const uint8_t *ogg, size_t n,
    int16_t *pcm, size_t capacity, size_t *written)
{
  cats_speex_nb4_ogg_context c;
  cats_speex_info info;
  int rc;
  if (written) * written = 0;
  if (!ogg || !written || (!pcm && capacity))return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = SIZE_MAX;
  cats_speex_nb4_decoder_init(&c.decoder);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb4_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  if (info.sample_rate != 8000u || info.valid_samples != c.count)return CATS_SPEEX_UNSUPPORTED;
  if (!pcm) {
    *written = c.count;
    return CATS_SPEEX_OK;
  }
  if (capacity < c.count)return CATS_SPEEX_INVALID;
  memset(&c, 0, sizeof(c));
  c.capacity = capacity;
  c.dst = pcm;
  cats_speex_nb4_decoder_init(&c.decoder);
  rc = cats_speex_ogg_decode(ogg, n, cats_speex_nb4_ogg_callback, &c, &info);
  if (rc)return c.error ? c.error : rc;
  *written = c.count;
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_H_P21 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_SPEEX_H_P23
#define CATS_SPEEX_H_P23

/* v742: coherent restricted native Speex CELP mode dispatch.
 * Mode 1: 2.15 kbit/s (limited LPC/VQ); mode 8: 3.95 kbit/s;
 * modes 2,3,4: 5.95/8.0/11.0 kbit/s. 8-kHz mono PCM only.
 * Unlike the legacy per-mode wrappers, the encoder accepts a short final
 * frame (Ogg EOS granule gives the exact input sample count); mode 1 is
 * also supports a short padded/truncated final frame. No libspeex.
 * Sink calls may have side effects on an error; sink failure is propagated. */
static inline int cats_speex_encode(const int16_t *pcm, size_t samples,
                                    unsigned mode, uint32_t serial, cats_speex_page_sink sink, void *user)
{
  cats_speex_ogg_writer writer;
  cats_speex_nb2_encoder nb2;
  cats_speex_nb3_encoder nb3;
  cats_speex_nb4_encoder nb4;
  cats_speex_nb8_encoder nb8;
  size_t count, i, n = 0;
  int rc;
  if (!pcm || !samples || samples > (size_t)65535u * 160u || !sink ||
      (mode != 1u && mode != 2u && mode != 3u && mode != 4u && mode != 8u))
    return CATS_SPEEX_INVALID;
  count = (samples + 159u) / 160u;
  if (mode == 1u) {
    rc = cats_speex_ogg_writer_open(&writer, 8000u, serial, sink, user);
    if (rc)return rc;
    for (i = 0; i < count; i++) {
      int16_t padded[160] = {0};
      uint8_t packet[6];
      size_t valid = samples - i * 160u;
      if (valid > 160u)valid = 160u;
      memcpy(padded, pcm + i * 160u, valid * sizeof(int16_t));
      if (cats_speex_nb1_encode_pcm_packet(padded, packet, &n))return CATS_SPEEX_INVALID;
      rc = cats_speex_ogg_writer_write(&writer, packet, n, (unsigned)valid);
      if (rc)return rc;
    }
    return cats_speex_ogg_writer_finish(&writer, NULL);
  }
  cats_speex_nb2_encoder_init(&nb2);
  cats_speex_nb3_encoder_init(&nb3);
  cats_speex_nb4_encoder_init(&nb4);
  cats_speex_nb8_encoder_init(&nb8);
  rc = cats_speex_ogg_writer_open(&writer, 8000u, serial, sink, user);
  if (rc)return rc;
  for (i = 0; i < count; i++) {
    int16_t padded[160] = {0};
    uint8_t packet[28];
    size_t valid = samples - i * 160u;
    if (valid > 160u)valid = 160u;
    memcpy(padded, pcm + i * 160u, valid * sizeof(int16_t));
    if (mode == 2u)rc = cats_speex_nb2_encode_packet(&nb2, padded, packet, &n);
    else if (mode == 3u)rc = cats_speex_nb3_encode_packet(&nb3, padded, packet, &n);
    else if (mode == 4u)rc = cats_speex_nb4_encode_packet(&nb4, padded, packet, &n);
    else rc = cats_speex_nb8_encode_packet(&nb8, padded, packet, &n);
    if (rc)return CATS_SPEEX_INVALID;
    rc = cats_speex_ogg_writer_write(&writer, packet, n, (unsigned)valid);
    if (rc)return rc;
  }
  return cats_speex_ogg_writer_finish(&writer, NULL);
}

/* Explicit mode is intentional: mixed-mode packets, wideband and UWB
 * are not supported by these narrowband CELP implementations. Query sample
 * count by passing pcm==NULL and capacity==0. */
static inline int cats_speex_decode(const uint8_t *ogg, size_t bytes,
                                    unsigned mode, int16_t *pcm, size_t capacity, size_t *written)
{
  if (written) * written = 0;
  if (!ogg || !written)return CATS_SPEEX_INVALID;
  switch (mode) {
  case 1u:
    return cats_speex_nb1_decode_ogg(ogg, bytes, pcm, capacity, written);
  case 2u:
    return cats_speex_nb2_decode_ogg(ogg, bytes, pcm, capacity, written);
  case 3u:
    return cats_speex_nb3_decode_ogg(ogg, bytes, pcm, capacity, written);
  case 4u:
    return cats_speex_nb4_decode_ogg(ogg, bytes, pcm, capacity, written);
  case 8u:
    return cats_speex_nb8_decode_ogg(ogg, bytes, pcm, capacity, written);
  default:
    return CATS_SPEEX_UNSUPPORTED;
  }
}
#endif /* CATS_SPEEX_H_P23 */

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

#ifndef CATS_NATIVE_SPEEX_RATE_STREAM_H_P2
#define CATS_NATIVE_SPEEX_RATE_STREAM_H_P2

static inline void cats_speex_rate_stream_close(cats_speex_rate_stream *s)
{
  if (s)memset(s, 0, sizeof(*s));
}
#endif /* CATS_NATIVE_SPEEX_RATE_STREAM_H_P2 */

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
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_VBR_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_VBR_NATIVE_H_P1
/* Select a valid Speex narrowband mode from a 160-sample window.
 * quality 0..10 sets the maximum bitrate: 1/8/2/3/4 as quality rises.
 * The RMS estimate and transient peak help avoid spending bits on silence. */
static inline unsigned cats_speex_vbr_choose_mode(const int16_t pcm[160],
    unsigned quality)
{
  uint64_t sum = 0u;
  unsigned peak = 0u, mean, limit, rank, maximum;
  static const unsigned modes[5] = {1u, 8u, 2u, 3u, 4u};
  unsigned i;
  if (!pcm || quality > 10u)return 0u;
  for (i = 0; i < 160u; i++) {
    unsigned v = pcm[i] < 0 ? (unsigned)(-(int32_t)pcm[i]) : (unsigned)pcm[i];
    sum += v;
    if (v > peak)peak = v;
  }
  mean = (unsigned)(sum / 160u);
  rank = mean < 90u ? 0u : mean < 450u ? 1u : mean < 1250u ? 2u :
         mean < 3000u ? 3u : 4u;
  if (peak > 11000u && rank < 3u)rank = 3u;
  maximum = quality / 2u; /* 0..10 -> 0..5, capped at rank 4 */
  if (maximum > 4u)maximum = 4u;
  if (rank > maximum)rank = maximum;
  limit = modes[rank];
  return limit;
}
#endif /* CATS_NATIVE_SPEEX_VBR_NATIVE_H_P1 */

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

#ifndef CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P5
#define CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P5

static inline void cats_speex_multiband_rate_stream_close(
  cats_speex_multiband_rate_stream *s)
{
  if (s)memset(s, 0, sizeof(*s));
}
#endif /* CATS_NATIVE_SPEEX_MULTIBAND_RATE_STREAM_NATIVE_H_P5 */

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

#ifndef CATS_SPEEX_WB_BEAM_RDO_V815_P2
#define CATS_SPEEX_WB_BEAM_RDO_V815_P2

static inline int cats_speex_wb1_packet_beam_gain_rdo(
  const uint8_t *nb, size_t nb_bytes, unsigned nb_mode,
  const float low[160], const float high[160],
  uint8_t out[40], size_t *out_bytes, double *proxy_sse)
{
  cats_speex_wb_beam_v815 curr[8], next[8];
  cats_speex_wb1_params params;
  uint8_t base[40], stage[40];
  double lsp[8], co[8];
  unsigned sub, k, g, i, ncur = 1u;
  size_t n = 0;
  if (!nb || !low || !high || !out || !out_bytes)return -1;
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
        candidate.cost += err;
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
  return 0;
}
#endif /* CATS_SPEEX_WB_BEAM_RDO_V815_P2 */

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

#ifndef CATS_SPEEX_WB_BEAM_RDO_V815_P4
#define CATS_SPEEX_WB_BEAM_RDO_V815_P4

static inline int cats_speex_wb1__beam_gain_builder(
  const uint8_t *nb, size_t nb_bytes, unsigned nb_mode,
  const float low[160], const float high[160],
  uint8_t out[40], size_t *out_bytes)
{
  return cats_speex_wb1_packet_beam_gain_rdo(nb, nb_bytes, nb_mode,
         low, high, out, out_bytes, NULL);
}
#endif /* CATS_SPEEX_WB_BEAM_RDO_V815_P4 */

#ifndef CATS_SPEEX_WB_VBR_STREAM_V817_P1
#define CATS_SPEEX_WB_VBR_STREAM_V817_P1
/* v817: Fixed-memory, chunk-independent, native WB CELP VBR streamer.
 * Uses the same NB 1/2/3/4/8 encoders, QMF history and highband beam as
 * the v816 batch encoder. No allocation proportional to source duration.
 * The underlying Ogg writer still limits each logical stream to 65535
 * packets. Do not reuse after callback failure; its output is partial.
 */
typedef struct cats_speex_wb_vbr_stream {
  cats_speex_qmf_analysis qmf;
  cats_speex_ogg_writer ogg;
  cats_speex_nb2_encoder nb2;
  cats_speex_nb3_encoder nb3;
  cats_speex_nb4_encoder nb4;
  cats_speex_nb8_encoder nb8;
  int16_t pending[320];
  unsigned buffered, quality, opened, finished, failed;
} cats_speex_wb_vbr_stream;
#endif /* CATS_SPEEX_WB_VBR_STREAM_V817_P1 */

#ifndef CATS_SPEEX_WB_VBR_STREAM_V817_P3
#define CATS_SPEEX_WB_VBR_STREAM_V817_P3

static inline int cats_speex_wb_vbr_stream__packet(
  cats_speex_wb_vbr_stream *s, uint8_t wb[40], size_t *out_bytes)
{
  int16_t nbpcm[160];
  float low[160], high[160];
  uint8_t nb[28];
  size_t nbs = 0u, wbs = 0u, j;
  unsigned mode;
  int rc;
  if (cats_speex_qmf_analyze(&s->qmf, s->pending, 320u, low, high))return CATS_SPEEX_INVALID;
  for (j = 0u; j < 160u; j++) {
    double v = low[j];
    if (v > 32767.)v = 32767.;
    if (v < -32768.)v = -32768.;
    nbpcm[j] = (int16_t)(v < 0. ? v - .5 : v + .5);
  }
  mode = cats_speex_vbr_choose_mode(nbpcm, s->quality);
  switch (mode) {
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
  case 8u:
    rc = cats_speex_nb8_encode_packet(&s->nb8, nbpcm, nb, &nbs);
    break;
  default:
    return CATS_SPEEX_INVALID;
  }
  if (rc)return CATS_SPEEX_INVALID;
  if (nbs == 1u && ((nb[0] >> 3u) & 15u) == 0u) {
    uint8_t compact[32];
    if (cats_speex_wb__packet(nb, nbs, mode, 1u, compact, &wbs))return CATS_SPEEX_INVALID;
    memcpy(wb, compact, wbs);
  } else if (cats_speex_wb1__beam_gain_builder(nb, nbs, mode, low, high, wb, &wbs))
    return CATS_SPEEX_INVALID;
  *out_bytes = wbs;
  return CATS_SPEEX_OK;
}
#endif /* CATS_SPEEX_WB_VBR_STREAM_V817_P3 */

#ifndef CATS_SPEEX_WB_VBR_STREAM_V817_P5
#define CATS_SPEEX_WB_VBR_STREAM_V817_P5

/* v820: fixed-memory native WB VBR -> packed standard Ogg Speex pages.
 * The CELP packet builder is shared with v817's one-packet/page stream;
 * only Ogg lacing and page finalization change. A failed sink is terminal. */
typedef struct cats_speex_wb_vbr_packed_stream {
  cats_speex_wb_vbr_stream codec;
  cats_speex_ogg_packed_writer ogg;
  unsigned opened, finished, failed;
  /* v844 optional native WB ABR based on measured Speex CELP bytes. */
  unsigned abr_target_bytes, abr_base_quality;
  int64_t abr_reservoir;
} cats_speex_wb_vbr_packed_stream;

static inline int cats_speex_wb_vbr_packed_stream_open(
  cats_speex_wb_vbr_packed_stream *s, unsigned quality, uint32_t serial,
  unsigned page_frames, cats_speex_page_sink sink, void *user)
{
  cats_speex_wb_vbr_packed_stream next;
  int rc;
  if (!s || quality > 10u || !sink)return CATS_SPEEX_INVALID;
  memset(&next, 0, sizeof(next));
  next.codec.quality = quality;
  cats_speex_qmf_analysis_init(&next.codec.qmf);
  cats_speex_nb2_encoder_init(&next.codec.nb2);
  cats_speex_nb3_encoder_init(&next.codec.nb3);
  cats_speex_nb4_encoder_init(&next.codec.nb4);
  cats_speex_nb8_encoder_init(&next.codec.nb8);
  rc = cats_speex_ogg_packed_writer_open(&next.ogg, 16000u, serial,
                                         page_frames, sink, user);
  if (rc)return rc;
  next.opened = 1u;
  *s = next;
  return 0;
}

static inline int cats_speex_wb_vbr_packed_stream__frame(
  cats_speex_wb_vbr_packed_stream *s, unsigned valid)
{
  uint8_t wb[40];
  size_t n = 0u;
  int rc;
  if (s->abr_target_bytes) {
    int64_t adjust = s->abr_reservoir / 8;
    int64_t quality = (int64_t)s->abr_base_quality + adjust;
    if (quality < 0)quality = 0;
    if (quality > 10)quality = 10;
    s->codec.quality = (unsigned)quality;
  }
  rc = cats_speex_wb_vbr_stream__packet(&s->codec, wb, &n);
  if (rc)return rc;
  rc = cats_speex_ogg_packed_writer_write(&s->ogg, wb, n, valid);
  if (!rc && s->abr_target_bytes) {
    int64_t balance = s->abr_reservoir + (int64_t)s->abr_target_bytes - (int64_t)n;
    if (balance > 256)balance = 256;
    if (balance < -256)balance = -256;
    s->abr_reservoir = balance;
  }
  return rc;
}

static inline int cats_speex_wb_vbr_packed_stream_can_push(
  const cats_speex_wb_vbr_packed_stream *s, size_t samples)
{
  size_t frames;
  if (!s || !s->opened || s->finished || s->failed ||
      s->codec.buffered >= 320u ||
      samples > SIZE_MAX - s->codec.buffered - 319u ||
      s->ogg.packets > UINT32_MAX - 2u)return CATS_SPEEX_INVALID;
  frames = (samples + s->codec.buffered + 319u) / 320u;
  if (frames > (size_t)(UINT32_MAX - 2u-s->ogg.packets))
    return CATS_SPEEX_UNSUPPORTED;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_wb_vbr_packed_stream_push_s16(
  cats_speex_wb_vbr_packed_stream *s, const int16_t *pcm, size_t samples)
{
  size_t i = 0u;
  int rc;
  if ((!pcm && samples) ||
      cats_speex_wb_vbr_packed_stream_can_push(s, samples))
    return CATS_SPEEX_INVALID;
  while (i < samples) {
    size_t n = 320u-s->codec.buffered;
    if (n > samples - i)n = samples - i;
    memcpy(s->codec.pending + s->codec.buffered, pcm + i, n * sizeof(int16_t));
    s->codec.buffered += (unsigned)n;
    i += n;
    if (s->codec.buffered == 320u) {
      rc = cats_speex_wb_vbr_packed_stream__frame(s, 320u);
      if (rc) {
        s->failed = 1u;
        return rc;
      }
      s->codec.buffered = 0u;
    }
  }
  return 0;
}

static inline int cats_speex_wb_vbr_packed_stream_finish(
  cats_speex_wb_vbr_packed_stream *s, cats_speex_info *info)
{
  int rc;
  if (!s || !s->opened || s->finished || s->failed)return CATS_SPEEX_INVALID;
  if (s->codec.buffered) {
    unsigned i, valid = s->codec.buffered;
    for (i = valid; i < 320u; i++)s->codec.pending[i] = s->codec.pending[valid - 1u];
    rc = cats_speex_wb_vbr_packed_stream__frame(s, valid);
    if (rc) {
      s->failed = 1u;
      return rc;
    }
    s->codec.buffered = 0u;
  }
  rc = cats_speex_ogg_packed_writer_finish(&s->ogg, info);
  if (rc) {
    s->failed = 1u;
    return rc;
  }
  s->finished = 1u;
  return 0;
}
#endif /* CATS_SPEEX_WB_VBR_STREAM_V817_P5 */

#ifndef CATS_SPEEX_RATE_PUSH_S16_V829_P1
#define CATS_SPEEX_RATE_PUSH_S16_V829_P1
/* Fully incrementally fed, bounded-memory 49-tap sinc resampler -> native
 * Speex wideband CELP Ogg. Unlike *_encode_s16_rate_long, caller can discard
 * each input chunk immediately. Holds 64 * 2 int16 samples in a ring and
 * 320 converted samples inside the existing WB packet encoder. Clamps
 * start/end samples to the nearest endpoint, like the v828 one-shot path.
 * This is still the project's restricted native WB CELP codec, not libspeex. */
typedef struct cats_speex_wb_rate_s16_stream {
  cats_speex_wb_vbr_packed_stream packed;
  int16_t ring[64u * 2u];
  uint64_t received, emitted;
  unsigned rate, channels, opened, finished, failed;
} cats_speex_wb_rate_s16_stream;

static inline int cats_speex_wb_rate_s16_stream_open(
  cats_speex_wb_rate_s16_stream *s, unsigned rate, unsigned channels,
  unsigned quality, uint32_t serial, unsigned page_frames,
  cats_speex_page_sink sink, void *user)
{
  int rc;
  /* 49-tap windowed-sinc resampler supports capture rates up to 192k;
   * all output is still standard Speex WB at 16kHz (not 192kHz Speex). */
  if (!s || rate < 8000u || rate > 192000u ||
      (channels != 1u && channels != 2u) || quality > 10u || !sink)return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  s->rate = rate;
  s->channels = channels;
  rc = cats_speex_wb_vbr_packed_stream_open(&s->packed, quality, serial,
       page_frames, sink, user);
  if (rc) {
    s->failed = 1u;
    return rc;
  }
  s->opened = 1u;
  return 0;
}

static inline int cats_speex_wb_rate_s16_stream__emit(
  cats_speex_wb_rate_s16_stream *s)
{
  const double pi = 3.1415926535897932384626433832795;
  const double cutoff = s->rate > 16000u ? 16000.0 / s->rate : 1.0;
  double x = (double)s->emitted * s->rate / 16000.0;
  uint64_t left = (uint64_t)x;
  double base = (double)left, acc = 0.0, sum = 0.0, v;
  unsigned k;
  int16_t output;
  float f;
  for (k = 0u; k < 49u; k++) {
    int delta = (int)k - 24;
    double t = base + (double)delta - x, win, w;
    uint64_t idx;
    int64_t at = (int64_t)left + (int64_t)delta;
    if (fabs(t) > 24.0)continue;
    idx = at < 0 ? 0u : (uint64_t)at >= s->received ? s->received - 1u : (uint64_t)at;
    /* When an output tap is used, all required older values remain in ring. */
    if (s->received - idx > 64u)return CATS_SPEEX_INVALID;
    win = 0.42 + 0.5 * cos(pi * t / 24.0) +0.08 * cos(2.0 * pi * t / 24.0);
    w = cutoff * (fabs(t) < 1.e-12 ? 1.0 : sin(pi * cutoff * t) / (pi * cutoff * t)) * win;
    sum += w;
    v = s->channels == 1u ? (double)s->ring[(idx % 64u) * 2u] / 32768.0 :
        0.5 * ((double)s->ring[(idx % 64u) * 2u] +
               (double)s->ring[(idx % 64u) * 2u+1u]) / 32768.0;
    acc += w * (float)v;
  }
  if (!isfinite(sum) || fabs(sum) < 1.e-10)return CATS_SPEEX_INVALID;
  f = (float)(acc / sum);
  v = (double)f * 32768.0;
  if (v > 32767.0)v = 32767.0;
  if (v < -32768.0)v = -32768.0;
  output = (int16_t)(v < 0.0 ? v - 0.5 : v + 0.5);
  if (cats_speex_wb_vbr_packed_stream_push_s16(&s->packed, &output, 1u))return CATS_SPEEX_INVALID;
  s->emitted++;
  return 0;
}

static inline int cats_speex_wb_rate_s16_stream_push(
  cats_speex_wb_rate_s16_stream *s, const int16_t *pcm, size_t frames)
{
  size_t i;
  int rc;
  if (!s || !s->opened || s->finished || s->failed || (!pcm && frames) ||
      frames > SIZE_MAX / s->channels ||
      (uint64_t)frames > (uint64_t)s->rate * 3600u-s->received)return CATS_SPEEX_INVALID;
  for (i = 0u; i < frames; i++) {
    size_t slot = (size_t)(s->received % 64u) * 2u;
    s->ring[slot] = pcm[i * s->channels];
    if (s->channels == 2u)s->ring[slot + 1u] = pcm[i * 2u+1u];
    s->received++;
    for (;;) {
      double x = (double)s->emitted * s->rate / 16000.0;
      uint64_t left = (uint64_t)x;
      if (left + 24u >= s->received)break;
      rc = cats_speex_wb_rate_s16_stream__emit(s);
      if (rc) {
        s->failed = 1u;
        return rc;
      }
    }
  }
  return 0;
}

static inline int cats_speex_wb_rate_s16_stream_finish(
  cats_speex_wb_rate_s16_stream *s, cats_speex_info *info)
{
  uint64_t total;
  int rc;
  if (!s || !s->opened || s->finished || s->failed || !s->received)return CATS_SPEEX_INVALID;
  total = (s->received * 16000u+s->rate / 2u) / s->rate;
  if (!total) {
    s->failed = 1u;
    return CATS_SPEEX_INVALID;
  }
  while (s->emitted < total) {
    rc = cats_speex_wb_rate_s16_stream__emit(s);
    if (rc) {
      s->failed = 1u;
      return rc;
    }
  }
  rc = cats_speex_wb_vbr_packed_stream_finish(&s->packed, info);
  if (rc)s->failed = 1u;
  else s->finished = 1u;
  return rc;
}

static inline void cats_speex_wb_rate_s16_stream_close(cats_speex_wb_rate_s16_stream *s)
{
  if (s)memset(s, 0, sizeof(*s));
}
#endif /* CATS_SPEEX_RATE_PUSH_S16_V829_P1 */

/* ---- inlined from cats_native_speex_nb8_native.h ---- */
/* dependency provided above: cats_native_speex_nb8_native.h */

/* ---- end cats_native_speex_nb8_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB8_FEEDBACK_RDO_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB8_FEEDBACK_RDO_NATIVE_H_P1
typedef struct cats_speex_nb8_feedback_encoder {
  cats_speex_nb8_encoder encoder;
  cats_speex_nb8_decoder decoder;
} cats_speex_nb8_feedback_encoder;

static inline void cats_speex_nb8_feedback_init(cats_speex_nb8_feedback_encoder *s)
{
  if (!s)return;
  cats_speex_nb8_encoder_init(&s->encoder);
  cats_speex_nb8_decoder_init(&s->decoder);
}

/* try_wide=0 compares pitch strategies 1/2; =1 also strategy 3.
 * The decoder state is evaluated and committed together with encoder state.
 * If no candidate is valid, state and all outputs remain untouched. */
static inline int cats_speex_nb8_feedback_encode(
  cats_speex_nb8_feedback_encoder *s, const int16_t pcm[160], unsigned try_wide,
  uint8_t packet[10], size_t *bytes, unsigned *strategy, uint64_t *sse)
{
  cats_speex_nb8_encoder candidate_encoder, best_encoder;
  cats_speex_nb8_decoder candidate_decoder, best_decoder;
  int16_t decoded[160];
  uint8_t trial[10], best[10];
  size_t n = 0u, best_n = 0u;
  unsigned mode, chosen = 0u, i;
  uint64_t best_error = UINT64_MAX;
  int found = 0;
  if (!s || !pcm || !packet || !bytes || !strategy || !sse || try_wide > 1u)return -1;
  for (mode = 1u; mode <= (try_wide ? 3u : 2u); mode++) {
    uint64_t error = 0u;
    candidate_encoder = s->encoder;
    candidate_decoder = s->decoder;
    candidate_encoder.adaptive_pitch = mode;
    if (cats_speex_nb8_encode_packet(&candidate_encoder, pcm, trial, &n) ||
        (n != 1u && n != 10u) ||
        cats_speex_nb8_decode_packet(&candidate_decoder, trial, n, decoded))continue;
    for (i = 0u; i < 160u; i++) {
      int32_t d = (int32_t)pcm[i] - (int32_t)decoded[i];
      error += (uint64_t)((int64_t)d * (int64_t)d);
    }
    if (!found || error < best_error || (error == best_error && mode < chosen)) {
      best_error = error;
      chosen = mode;
      best_n = n;
      memcpy(best, trial, n);
      best_encoder = candidate_encoder;
      best_decoder = candidate_decoder;
      found = 1;
    }
  }
  if (!found)return -2;
  memcpy(packet, best, best_n);
  *bytes = best_n;
  *strategy = chosen;
  *sse = best_error;
  s->encoder = best_encoder;
  s->decoder = best_decoder;
  return 0;
}
#endif /* CATS_NATIVE_SPEEX_NB8_FEEDBACK_RDO_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_speex_nb8_feedback_rdo_native.h ---- */
/* dependency provided above: cats_native_speex_nb8_feedback_rdo_native.h */

/* ---- end cats_native_speex_nb8_feedback_rdo_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_SPEEX_NB8_FEEDBACK_STREAM_NATIVE_H_P1
#define CATS_NATIVE_SPEEX_NB8_FEEDBACK_STREAM_NATIVE_H_P1
typedef struct cats_speex_nb8_feedback_stream {
  cats_speex_nb8_feedback_encoder codec;
  cats_speex_ogg_writer ogg;
  int16_t pending[160];
  unsigned buffered, wide, opened, finished, broken;
  uint64_t input_samples, total_sse;
} cats_speex_nb8_feedback_stream;

static inline int cats_speex_nb8_feedback_stream_open(
  cats_speex_nb8_feedback_stream *s, unsigned search_wide, uint32_t serial,
  cats_speex_page_sink sink, void *user)
{
  int rc;
  if (!s || !sink || search_wide > 1u)return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  cats_speex_nb8_feedback_init(&s->codec);
  s->wide = search_wide;
  rc = cats_speex_ogg_writer_open(&s->ogg, 8000u, serial, sink, user);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->opened = 1u;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_nb8_feedback_stream__frame(
  cats_speex_nb8_feedback_stream *s, const int16_t *pcm, unsigned valid)
{
  uint8_t packet[10];
  size_t n = 0u;
  unsigned strategy = 0u;
  uint64_t sse = 0u;
  int rc;
  if (!s || valid == 0u || valid > 160u)return CATS_SPEEX_INVALID;
  rc = cats_speex_nb8_feedback_encode(&s->codec, pcm, s->wide, packet,
                                      &n, &strategy, &sse);
  if (rc)return CATS_SPEEX_INVALID;
  rc = cats_speex_ogg_writer_write(&s->ogg, packet, n, valid);
  if (rc)return rc;
  if (UINT64_MAX - s->total_sse < sse)return CATS_SPEEX_INVALID;
  s->total_sse += sse;
  return CATS_SPEEX_OK;
}

/* Up to 1 hour; invalid size is rejected before emitting any new packets.
 * Sink errors may leave already emitted pages incomplete (cannot roll back).
 * An internal codec error makes this stream unusable until reopened. */
static inline int cats_speex_nb8_feedback_stream_push(
  cats_speex_nb8_feedback_stream *s, const int16_t *pcm, size_t samples)
{
  size_t at = 0u, n;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || (!pcm && samples) ||
      s->input_samples > UINT64_C(28800000) ||
      samples > UINT64_C(28800000) - s->input_samples ||
      samples > SIZE_MAX - s->buffered - 159u ||
      (samples + s->buffered + 159u) / 160u > UINT32_MAX - 2u-s->ogg.packets)
    return CATS_SPEEX_INVALID;
  while (at < samples) {
    n = 160u-s->buffered;
    if (n > samples - at)n = samples - at;
    memcpy(s->pending + s->buffered, pcm + at, n * sizeof(int16_t));
    s->buffered += (unsigned)n;
    at += n;
    if (s->buffered == 160u) {
      rc = cats_speex_nb8_feedback_stream__frame(s, s->pending, 160u);
      if (rc) {
        s->broken = 1u;
        return rc;
      }
      s->buffered = 0u;
    }
  }
  s->input_samples += samples;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_nb8_feedback_stream_finish(
  cats_speex_nb8_feedback_stream *s, cats_speex_info *info)
{
  int rc;
  if (!s || !s->opened || s->finished || s->broken || !s->input_samples)
    return CATS_SPEEX_INVALID;
  if (s->buffered) {
    unsigned n = s->buffered;
    memset(s->pending + n, 0, (160u-n)*sizeof(int16_t));
    rc = cats_speex_nb8_feedback_stream__frame(s, s->pending, n);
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

static inline void cats_speex_nb8_feedback_stream_close(
  cats_speex_nb8_feedback_stream *s)
{
  if (s)memset(s, 0, sizeof(*s));
}
#endif /* CATS_NATIVE_SPEEX_NB8_FEEDBACK_STREAM_NATIVE_H_P1 */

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

#ifndef CATS_NATIVE_SPEEX_NB8_RATE_V838_H_P1
#define CATS_NATIVE_SPEEX_NB8_RATE_V838_H_P1
typedef struct cats_speex_nb8_rate_stream {
  cats_speex_nb8_feedback_stream encoded;
  int16_t ring[64u * 2u];
  uint64_t received, emitted;
  unsigned rate, channels, opened, finished, broken;
} cats_speex_nb8_rate_stream;

static inline int cats_speex_nb8_rate_stream_open(
  cats_speex_nb8_rate_stream *s, unsigned input_rate, unsigned channels,
  unsigned search_wide, uint32_t serial, cats_speex_page_sink sink, void *user)
{
  int rc;
  if (!s || input_rate < 8000u || input_rate > 48000u ||
      (channels != 1u && channels != 2u) || search_wide > 1u || !sink)
    return CATS_SPEEX_INVALID;
  memset(s, 0, sizeof(*s));
  s->rate = input_rate;
  s->channels = channels;
  rc = cats_speex_nb8_feedback_stream_open(&s->encoded, search_wide,
       serial, sink, user);
  if (rc) {
    s->broken = 1u;
    return rc;
  }
  s->opened = 1u;
  return 0;
}

static inline int cats_speex_nb8_rate_stream__emit(
  cats_speex_nb8_rate_stream *s)
{
  const double pi = 3.1415926535897932384626433832795;
  const double cutoff = s->rate > 8000u ? 8000.0 / s->rate : 1.0;
  double x = (double)s->emitted * s->rate / 8000.0;
  uint64_t left = (uint64_t)x;
  double acc = 0.0, sum = 0.0, v;
  unsigned k;
  int16_t value;
  float f;
  if (s->rate == 8000u) {
    if (left >= s->received || s->received - left > 64u)return CATS_SPEEX_INVALID;
    if (s->channels == 1u)value = s->ring[(left % 64u) * 2u];
    else {
      v = 0.5 * ((double)s->ring[(left % 64u) * 2u] + s->ring[(left % 64u) * 2u+1u]);
      value = (int16_t)(v < 0.0 ? v - 0.5 : v + 0.5);
    }
  } else {
    for (k = 0u; k < 49u; k++) {
      int delta = (int)k - 24;
      double t = (double)left + (double)delta - x, w, win;
      int64_t at = (int64_t)left + (int64_t)delta;
      uint64_t idx;
      if (fabs(t) > 24.0)continue;
      idx = at < 0 ? 0u : (uint64_t)at >= s->received ? s->received - 1u : (uint64_t)at;
      if (s->received - idx > 64u)return CATS_SPEEX_INVALID;
      win = 0.42 + 0.5 * cos(pi * t / 24.0) +0.08 * cos(2.0 * pi * t / 24.0);
      w = cutoff * (fabs(t) < 1.e-12 ? 1.0 : sin(pi * cutoff * t) / (pi * cutoff * t)) * win;
      sum += w;
      v = s->channels == 1u ? (double)s->ring[(idx % 64u) * 2u] / 32768.0 :
          0.5 * ((double)s->ring[(idx % 64u) * 2u] + s->ring[(idx % 64u) * 2u+1u]) / 32768.0;
      acc += w * (float)v;
    }
    if (!isfinite(sum) || fabs(sum) < 1.e-10)return CATS_SPEEX_INVALID;
    f = (float)(acc / sum);
    v = (double)f * 32768.0;
    if (v > 32767.0)v = 32767.0;
    if (v < -32768.0)v = -32768.0;
    value = (int16_t)(v < 0.0 ? v - 0.5 : v + 0.5);
  }
  if (cats_speex_nb8_feedback_stream_push(&s->encoded, &value, 1u))
    return CATS_SPEEX_INVALID;
  s->emitted++;
  return CATS_SPEEX_OK;
}

static inline int cats_speex_nb8_rate_stream_push_s16(
  cats_speex_nb8_rate_stream *s, const int16_t *pcm, size_t frames)
{
  size_t i;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || (!pcm && frames) ||
      frames > SIZE_MAX / s->channels ||
      s->received > (uint64_t)s->rate * 3600u ||
      (uint64_t)frames > (uint64_t)s->rate * 3600u-s->received)
    return CATS_SPEEX_INVALID;
  for (i = 0u; i < frames; i++) {
    size_t slot = (size_t)(s->received % 64u) * 2u;
    s->ring[slot] = pcm[i * s->channels];
    if (s->channels == 2u)s->ring[slot + 1u] = pcm[i * 2u+1u];
    s->received++;
    for (;;) {
      double x = (double)s->emitted * s->rate / 8000.0;
      uint64_t left = (uint64_t)x;
      if (left + 24u >= s->received)break;
      rc = cats_speex_nb8_rate_stream__emit(s);
      if (rc) {
        s->broken = 1u;
        return rc;
      }
    }
  }
  return CATS_SPEEX_OK;
}

static inline int cats_speex_nb8_rate_stream_finish(
  cats_speex_nb8_rate_stream *s, cats_speex_info *info)
{
  uint64_t target;
  int rc;
  if (!s || !s->opened || s->finished || s->broken || !s->received)
    return CATS_SPEEX_INVALID;
  target = (s->received * 8000u+s->rate / 2u) / s->rate;
  if (!target) {
    s->broken = 1u;
    return CATS_SPEEX_INVALID;
  }
  while (s->emitted < target) {
    rc = cats_speex_nb8_rate_stream__emit(s);
    if (rc) {
      s->broken = 1u;
      return rc;
    }
  }
  rc = cats_speex_nb8_feedback_stream_finish(&s->encoded, info);
  if (rc)s->broken = 1u;
  else s->finished = 1u;
  return rc;
}
#endif /* CATS_NATIVE_SPEEX_NB8_RATE_V838_H_P1 */

#ifndef CATS_NATIVE_SPEEX_NB8_RATE_V838_H_P3
#define CATS_NATIVE_SPEEX_NB8_RATE_V838_H_P3

static inline void cats_speex_nb8_rate_stream_close(
  cats_speex_nb8_rate_stream *s)
{
  if (s) {
    cats_speex_nb8_feedback_stream_close(&s->encoded);
    memset(s, 0, sizeof(*s));
  }
}
#endif /* CATS_NATIVE_SPEEX_NB8_RATE_V838_H_P3 */

#ifdef __cplusplus
}
#endif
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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_FILE_STREAM_H_P4
#define CATS_PCM_FILE_STREAM_H_P4

typedef int (*cats_pcm_file_sink)(void *, const uint8_t *, size_t);
#endif /* CATS_PCM_FILE_STREAM_H_P4 */

#ifndef CATS_PCM_FILE_STREAM_H_P5
#define CATS_PCM_FILE_STREAM_H_P5

enum { CATS_PCM_FILE_OPUS = 1, CATS_PCM_FILE_SPEEX_WB = 2 };
#endif /* CATS_PCM_FILE_STREAM_H_P5 */

#ifndef CATS_PCM_FILE_STREAM_H_P6
#define CATS_PCM_FILE_STREAM_H_P6

/* Read a raw file in chunks. Exact frame alignment and all floating-point
 * samples are checked before the encoder writes its first Ogg page.
 * Accepts at most 1 hour of audio, 8..192 kHz input, 1..8 channels.
 * Speex output is currently always wideband (16kHz mono).
 * The source must be a seekable FILE* opened for binary reading.
 * On return, source position is unspecified (normally EOF).
 */
static inline int cats_pcm_file_encode_native_v897(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  unsigned codec, uint32_t serial, cats_pcm_file_sink sink, void *user)
{
  enum { FRAMES = 256 };
  uint8_t *chunk = NULL;
  cats_opus_hq_stream *opus = NULL;
  cats_speex_wb_rate_s16_stream *speex = NULL;
  unsigned b;
  size_t bpf, bytes, n, i, total = 0u, processed = 0u;
  float f32[FRAMES * 8u];
  int16_t mono[FRAMES];
  int rc = -1, phase;
  if (!source || !sink || input_rate < 8000u || input_rate > 192000u ||
      channels < 1u || channels > 8u ||
      (codec != CATS_PCM_FILE_OPUS && codec != CATS_PCM_FILE_SPEEX_WB) ||
      !(b = cats_pcm_sample_bytes(format)))return -1;
  bpf = (size_t)channels * b;
  chunk = (uint8_t*)malloc(FRAMES * bpf);
  if (!chunk)return -1;
  /* Two passes intentionally avoid an input-size ceiling or staging the
   * entire recording; both passes have the same 256-frame memory bound. */
  for (phase = 0; phase < 2; phase++) {
    if (fseek(source, 0L, SEEK_SET))goto done;
    clearerr(source);
    processed = 0u;
    if (phase == 1) {
      if (codec == CATS_PCM_FILE_OPUS) {
        opus = (cats_opus_hq_stream*)malloc(sizeof(*opus));
        if (!opus)goto done;
        if (cats_opus_hq_stream_open(opus, input_rate, channels, 0, serial, sink, user))goto done;
      } else {
        speex = (cats_speex_wb_rate_s16_stream*)malloc(sizeof(*speex));
        if (!speex)goto done;
        if (cats_speex_wb_rate_s16_stream_open(speex, input_rate, 1u, 7u, serial, 2u, sink, user))goto done;
      }
    }
    for (;;) {
      n = fread(chunk, 1u, FRAMES * bpf, source);
      if (!n) {
        if (ferror(source))goto done;
        break;
      }
      if (n % bpf || n / bpf > (size_t)input_rate * 3600u-processed)goto done;
      bytes = n / bpf;
      for (i = 0u; i < bytes * (size_t)channels; i++) {
        float v;
        if (cats_pcm_sample_read_f32_clipped(chunk + i * b, format, &v))goto done;
        if (phase == 1 && codec == CATS_PCM_FILE_OPUS)f32[i] = v;
        if (phase == 1 && codec == CATS_PCM_FILE_SPEEX_WB)f32[i] = v;
      }
      if (phase == 1) {
        if (codec == CATS_PCM_FILE_OPUS) {
          if (cats_opus_hq_stream_push_f32(opus, f32, bytes))goto done;
        } else {
          size_t j;
          unsigned ch;
          for (j = 0u; j < bytes; j++) {
            double mix = 0.0;
            int q;
            for (ch = 0u; ch < channels; ch++)mix += (double)f32[j * channels + ch];
            mix = mix / (double)channels * 32768.0;
            if (mix > 32767.0)mix = 32767.0;
            if (mix < -32768.0)mix = -32768.0;
            q = (int)(mix < 0.0 ? mix - 0.5 : mix + 0.5);
            mono[j] = (int16_t)q;
          }
          if (cats_speex_wb_rate_s16_stream_push(speex, mono, bytes))goto done;
        }
      }
      processed += bytes;
    }
    if (!processed)goto done;
    if (phase == 0)total = processed;
    else if (processed != total)goto done;
  }
  if (codec == CATS_PCM_FILE_OPUS) {
    if (cats_opus_hq_stream_finish(opus))goto done;
  } else {
    if (cats_speex_wb_rate_s16_stream_finish(speex, NULL))goto done;
  }
  rc = 0;
done:
  if (opus) {
    cats_opus_hq_stream_close(opus);
    free(opus);
  }
  if (speex) {
    cats_speex_wb_rate_s16_stream_close(speex);
    free(speex);
  }
  free(chunk);
  return rc;
}
#endif /* CATS_PCM_FILE_STREAM_H_P6 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_file_stream.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_PIPE_V901_H_P1
#define CATS_PCM_PIPE_V901_H_P1
/* target_rate: 0 for Opus, or 8000/16000/32000 for Speex. */
/* v900: optional per-channel nonnegative weights for Speex downmix and
 * gain for both formats. NULL weights = equal-power legacy averaging;
 * gain=1 preserves old PCM behaviour. Weight normalization is performed
 * in double precision to avoid overflow and avoid bias for 8 channels. */
/* v902: shared implementation of the original PCM path with an optional
 * genuine CELT packet bitrate controller. A zero target keeps v901 output.
 * Validated inputs are still spooled before writing output. */
static inline int cats_pcm_pipe__encode_with_bitrate_v902(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  unsigned target_rate, uint32_t serial, const float *weights, const float *channel_gains, float gain,
  unsigned nb_mode, unsigned opus_bps, unsigned min_celt_bytes, unsigned max_celt_bytes,
  unsigned end_band, cats_pcm_file_sink sink, void *user)
{
  enum { BATCH = 256 };
  unsigned b;
  size_t bpf, n, tail = 0u, total = 0u, frames, i, j;
  uint64_t limit;
  FILE *temp = NULL;
  uint8_t *buf = NULL;
  cats_opus_hq_stream *opus = NULL;
  cats_speex_rate_stream *nb = NULL;
  cats_speex_multiband_rate_stream *band = NULL;
  float f32[BATCH * 8u];
  int16_t mono[BATCH];
  double weight_total = 0.0;
  int rc = -1;
  /* The configured bitrate is a real native CELT frame budget, not a
   * container hint. No Speex input may silently ignore this parameter. */
  if ((opus_bps && (target_rate != 0u || min_celt_bytes > max_celt_bytes ||
                    max_celt_bytes > 96u || !(end_band == 13u || end_band == 17u ||
                        end_band == 19u || end_band == 21u))) ||
      (!opus_bps && (min_celt_bytes || max_celt_bytes || end_band)))return -1;
  if (!channels || channels > 8u)return -1;
  if (opus_bps) {
    unsigned minimum = end_band == 21u ? 56u :
                       (end_band == 17u || end_band == 19u ? 48u : 32u);
    unsigned overhead = 2u * channels + (channels - 1u);
    uint64_t lo = ((uint64_t)overhead + 8u * channels * min_celt_bytes) * 400u;
    uint64_t hi = ((uint64_t)overhead + 8u * channels * max_celt_bytes) * 400u;
    if (min_celt_bytes < minimum || (uint64_t)opus_bps < lo ||
        (uint64_t)opus_bps > hi)return -1;
  }
  if (!source || !sink || input_rate < 8000u || input_rate > 192000u ||
      channels < 1u || channels > 8u ||
      (target_rate != 0u && target_rate != 8000u && target_rate != 16000u && target_rate != 32000u) ||
      !(b = cats_pcm_sample_bytes(format)) || !(gain >= 0.0f && gain <= 4.0f) ||
      !((nb_mode >= 1u && nb_mode <= 4u) || nb_mode == 8u))return -1;
  for (j = 0u; j < channels; j++) {
    float weight = weights ? weights[j] : 1.0f;
    if (!(weight >= 0.0f && weight <= 16.0f) ||
        (channel_gains && !(channel_gains[j] >= 0.0f && channel_gains[j] <= 4.0f)))return -1;
    weight_total += (double)weight;
  }
  if (!(weight_total > 0.0))return -1;
  bpf = (size_t)b * channels;
  limit = (uint64_t)input_rate * 3600u;
  if (target_rate == 16000u || target_rate == 32000u) {
    uint64_t speex_limit = UINT64_C(65535) * (target_rate / 50u) * input_rate / target_rate;
    if (limit > speex_limit)limit = speex_limit;
  }
  temp = tmpfile();
  buf = (uint8_t*)malloc((BATCH + 1u) * bpf);
  if (!temp || !buf)goto done;
  /* Always spool the validated input. This supports stdin/pipe sources AND
     avoids a changing seekable input between preflight and encode. */
  for (;;) {
    n = fread(buf + tail, 1u, BATCH * bpf - tail, source);
    if (!n && ferror(source))goto done;
    n += tail;
    frames = n / bpf;
    tail = n % bpf;
    if ((uint64_t)frames > limit - (uint64_t)total)goto done;
    for (i = 0u; i < frames * (size_t)channels; i++) {
      float sample;
      if (cats_pcm_sample_read_f32_clipped(buf + i * b, format, &sample))goto done;
    }
    if (frames && fwrite(buf, bpf, frames, temp) != frames)goto done;
    total += frames;
    if (tail)memmove(buf, buf + frames * bpf, tail);
    if (!n || feof(source))break;
  }
  if (!total || tail || fflush(temp) || fseek(temp, 0L, SEEK_SET))goto done;
  if (target_rate == 0u) {
    opus = (cats_opus_hq_stream*)calloc(1u, sizeof(*opus));
    if (!opus || cats_opus_hq_stream_open(opus, input_rate, channels, 0u, serial, sink, user))goto done;
    if (opus_bps && cats_opus_hq_stream_enable_target_bitrate(opus,
        opus_bps, min_celt_bytes, max_celt_bytes, end_band))goto done;
  } else if (target_rate == 8000u) {
    /* NB 1/2/3/4/8 are *different standard CELP modes*, not a
     * narrow/wide search flag on a mode-8-only packet stream. */
    nb = (cats_speex_rate_stream*)calloc(1u, sizeof(*nb));
    if (!nb || cats_speex_rate_stream_open(nb, input_rate, nb_mode, serial, sink, user))goto done;
  } else {
    band = (cats_speex_multiband_rate_stream*)calloc(1u, sizeof(*band));
    if (!band || cats_speex_multiband_rate_stream_open(band, input_rate,
        target_rate, nb_mode, 1u, serial, sink, user))goto done;
  }
  for (;;) {
    n = fread(buf, bpf, BATCH, temp);
    if (!n) {
      if (ferror(temp))goto done;
      break;
    }
    for (i = 0u; i < n; i++) {
      double sum = 0.0;
      for (j = 0u; j < channels; j++) {
        float v;
        if (cats_pcm_sample_read_f32_clipped(buf + (i * channels + j) * b, format, &v))goto done;
        if (opus) {
          double scaled = (double)v * (double)gain *
                          (double)(channel_gains ? channel_gains[j] : 1.0f);
          if (scaled > 1.0)scaled = 1.0;
          if (scaled < -1.0)scaled = -1.0;
          f32[i * channels + j] = (float)scaled;
        } else sum += (double)v * (double)(weights ? weights[j] : 1.0f) *
                        (double)(channel_gains ? channel_gains[j] : 1.0f);
      }
      if (!opus) {
        double scaled = sum / weight_total * (double)gain * 32768.0;
        if (scaled > 32767.0)scaled = 32767.0;
        if (scaled < -32768.0)scaled = -32768.0;
        mono[i] = (int16_t)(scaled < 0.0 ? scaled - 0.5 : scaled + 0.5);
      }
    }
    if (opus) {
      if (cats_opus_hq_stream_push_f32(opus, f32, n))goto done;
    } else if (nb) {
      if (cats_speex_rate_stream_push_s16(nb, mono, n))goto done;
    } else if (cats_speex_multiband_rate_stream_push_s16(band, mono, n))goto done;
  }
  if (opus) {
    if (cats_opus_hq_stream_finish(opus))goto done;
  } else if (nb) {
    if (cats_speex_rate_stream_finish(nb, NULL))goto done;
  } else if (cats_speex_multiband_rate_stream_finish(band, NULL))goto done;
  rc = 0;
done:
  if (opus) {
    cats_opus_hq_stream_close(opus);
    free(opus);
  }
  if (nb) {
    cats_speex_rate_stream_close(nb);
    free(nb);
  }
  if (band) {
    cats_speex_multiband_rate_stream_close(band);
    free(band);
  }
  if (temp)fclose(temp);
  free(buf);
  return rc;
}

/* Source-compatible old signature and Ogg output bytes. */
static inline int cats_pcm_pipe_encode_channels_native_v901(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  unsigned target_rate, uint32_t serial, const float *weights, const float *channel_gains, float gain,
  unsigned nb_mode, cats_pcm_file_sink sink, void *user)
{
  return cats_pcm_pipe__encode_with_bitrate_v902(source, input_rate, channels, format,
         target_rate, serial, weights, channel_gains, gain, nb_mode, 0u, 0u, 0u, 0u, sink, user);
}
#endif /* CATS_PCM_PIPE_V901_H_P1 */

/* New API is opt-in. Existing v898/v900 entry points stay unchanged.
 * Channel gains: 0..4 each, NULL means unity; gain: global 0..4.
 * NB 8k mode: 8 broadens feedback search; WB/UWB: 1,2,3,4,8.
 * The original 3600s/speex frame limits remain in effect. */
#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_pipe_v901.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_PIPE_V902_H_P1
#define CATS_PCM_PIPE_V902_H_P1
static inline int cats_pcm_pipe_encode_opus_abr_native_v902(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  uint32_t serial, const float *channel_gains, float global_gain,
  unsigned target_bps, unsigned min_celt_bytes, unsigned max_celt_bytes,
  unsigned end_band, cats_pcm_file_sink sink, void *user)
{
  if (!target_bps)return -1;
  return cats_pcm_pipe__encode_with_bitrate_v902(source, input_rate, channels, format,
         0u, serial, NULL, channel_gains, global_gain, 8u, target_bps,
         min_celt_bytes, max_celt_bytes, end_band, sink, user);
}
#endif /* CATS_PCM_PIPE_V902_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_pipe_v902.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_PRESET_V903_H_P1
#define CATS_PCM_PRESET_V903_H_P1
/* Opus CELT restricted: preset 1/2/3 chooses a valid target and byte
 * reservoir for mono/stereo. Values are tuned for 2.5-ms native packets;
 * not generic libopus bitrates and not supported on all channel counts. */
static inline int cats_pcm_pipe_encode_opus_preset_v903(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  uint32_t serial, unsigned preset, cats_pcm_file_sink sink, void *user)
{
  const unsigned target[3] = {120000u, 160000u, 208000u};
  if (!source || !sink || !channels || channels > 2u || preset < 1u || preset > 3u)return -1;
  /* end_band 13, minimum 32 bytes per coded channel, maximum 96. */
  return cats_pcm_pipe_encode_opus_abr_native_v902(source, input_rate, channels,
         format, serial, NULL, 1.0f, target[preset - 1u] * channels,
         32u, 96u, 13u, sink, user);
}

/* Quality 1..5 maps to five distinct actual narrowband CELP modes.
 * Wide/ultrawide use the same low-band mode with their own high bands. */
static inline int cats_pcm_pipe_encode_speex_quality_v903(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  unsigned target_rate, uint32_t serial, unsigned quality,
  cats_pcm_file_sink sink, void *user)
{
  static const unsigned modes[5] = {1u, 2u, 3u, 4u, 8u};
  if (!source || !sink || quality < 1u || quality > 5u ||
      (target_rate != 8000u && target_rate != 16000u && target_rate != 32000u))return -1;
  return cats_pcm_pipe_encode_channels_native_v901(source, input_rate, channels,
         format, target_rate, serial, NULL, NULL, 1.0f, modes[quality - 1u], sink, user);
}
#endif /* CATS_PCM_PRESET_V903_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_preset_v903.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_PROFILE_V904_H_P1
#define CATS_PCM_PROFILE_V904_H_P1
typedef struct cats_pcm_profile_v904 {
  unsigned input_rate, channels, format;
  unsigned target_rate; /* 0=Opus; Speex=8000,16000,32000 */
  unsigned preset;      /* Opus 1..3, Speex 1..5 */
  uint32_t serial;
  float global_gain;
  const float *channel_gains;
  const float *speex_weights;
} cats_pcm_profile_v904;

static inline int cats_pcm_profile_encode_v904(
  FILE *source, const cats_pcm_profile_v904 *cfg,
  cats_pcm_file_sink sink, void *user)
{
  static const unsigned opus_rates[3] = {120000u, 160000u, 208000u};
  static const unsigned speex_modes[5] = {1u, 2u, 3u, 4u, 8u};
  unsigned channels;
  if (!source || !cfg || !sink || !cfg->preset ||
      cfg->channels < 1u || cfg->channels > 8u ||
      cfg->input_rate < 8000u || cfg->input_rate > 192000u ||
      !cats_pcm_sample_bytes(cfg->format))return -1;
  channels = cfg->channels;
  if (!cfg->target_rate) {
    if (cfg->preset > 3u || cfg->speex_weights)return -1;
    return cats_pcm_pipe__encode_with_bitrate_v902(source, cfg->input_rate,
           channels, cfg->format, 0u, cfg->serial, NULL, cfg->channel_gains,
           cfg->global_gain, 8u, opus_rates[cfg->preset - 1u] * channels,
           32u, 96u, 13u, sink, user);
  }
  if (cfg->target_rate != 8000u && cfg->target_rate != 16000u &&
      cfg->target_rate != 32000u)return -1;
  if (cfg->preset > 5u)return -1;
  return cats_pcm_pipe_encode_channels_native_v901(source, cfg->input_rate,
         channels, cfg->format, cfg->target_rate, cfg->serial, cfg->speex_weights,
         cfg->channel_gains, cfg->global_gain, speex_modes[cfg->preset - 1u], sink, user);
}
#endif /* CATS_PCM_PROFILE_V904_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_profile_v904.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_PROFILE_ATOMIC_V905_H_P1
#define CATS_PCM_PROFILE_ATOMIC_V905_H_P1
typedef struct cats_pcm_profile_spool_v905 {
  FILE *file;
  uint64_t written, max_bytes;
  unsigned error;
} cats_pcm_profile_spool_v905;

static inline int cats_pcm_profile_spool_sink_v905(
  void *user, const uint8_t *data, size_t bytes)
{
  cats_pcm_profile_spool_v905 *s = (cats_pcm_profile_spool_v905*)user;
  if (!s || !s->file || s->error || (!data && bytes) ||
      s->written > s->max_bytes || (uint64_t)bytes > s->max_bytes - s->written ||
      (bytes && fwrite(data, 1u, bytes, s->file) != bytes)) {
    if (s)s->error = 1u;
    return -1;
  }
  s->written += (uint64_t)bytes;
  return 0;
}
#endif /* CATS_PCM_PROFILE_ATOMIC_V905_H_P1 */

#ifndef CATS_PCM_PROFILE_ATOMIC_V905_H_P2
#define CATS_PCM_PROFILE_ATOMIC_V905_H_P2

static inline int cats_pcm_profile_encode_atomic_v905(
  FILE *source, const cats_pcm_profile_v904 *profile, uint64_t max_ogg_bytes,
  cats_pcm_file_sink sink, void *user)
{
  cats_pcm_profile_spool_v905 s;
  uint8_t chunk[16384];
  int rc = -1;
  size_t n;
  if (!source || !profile || !sink || !max_ogg_bytes ||
      max_ogg_bytes > UINT64_C(1073741824))return -1;
  memset(&s, 0, sizeof(s));
  s.max_bytes = max_ogg_bytes;
  s.file = tmpfile();
  if (!s.file)return -1;
  if (cats_pcm_profile_encode_v904(source, profile, cats_pcm_profile_spool_sink_v905, &s) ||
      s.error || !s.written || fflush(s.file) || fseek(s.file, 0L, SEEK_SET))goto done;
  for (;;) {
    n = fread(chunk, 1u, sizeof(chunk), s.file);
    if (n && sink(user, chunk, n))goto done;
    if (n < sizeof(chunk)) {
      if (ferror(s.file))goto done;
      if (feof(s.file))break;
    }
  }
  rc = 0;
done: if (fclose(s.file))rc = -1;
  return rc;
}
#endif /* CATS_PCM_PROFILE_ATOMIC_V905_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_profile_atomic_v905.h ---- */

#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_PCM_NORMALIZE_V906_H_P1
#define CATS_PCM_NORMALIZE_V906_H_P1
static inline int cats_pcm_profile_normalize_v906(
  FILE *source, const cats_pcm_profile_v904 *profile,
  float target_peak, float max_gain, uint64_t max_pcm_bytes,
  uint64_t max_ogg_bytes, cats_pcm_file_sink sink, void *user,
  float *applied_gain)
{
  enum { CHUNK = 32768 };
  uint8_t buffer[CHUNK];
  size_t tail = 0u, got, i, frames, bpf;
  FILE *copy = NULL;
  cats_pcm_profile_v904 cfg;
  float gains[8], weights[8];
  unsigned j, bytes_per_sample;
  double peak = 0.0, weight_sum = 0.0, chosen;
  uint64_t total = 0u;
  int rc = -1;
  if (!source || !profile || !sink || !applied_gain ||
      !(target_peak > 0.0f && target_peak <= 1.0f) ||
      !(max_gain > 0.0f && max_gain <= 4.0f) ||
      !max_pcm_bytes || max_pcm_bytes > UINT64_C(1073741824) ||
      !max_ogg_bytes || max_ogg_bytes > UINT64_C(1073741824) ||
      profile->channels < 1u || profile->channels > 8u ||
      !(bytes_per_sample = cats_pcm_sample_bytes(profile->format)))return -1;
  bpf = (size_t)bytes_per_sample * profile->channels;
  for (j = 0; j < profile->channels; j++) {
    float a = profile->channel_gains ? profile->channel_gains[j] : 1.0f;
    float w = profile->speex_weights ? profile->speex_weights[j] : 1.0f;
    if (!(a >= 0.0f && a <= 4.0f) || !(w >= 0.0f && w <= 16.0f))return -1;
    gains[j] = a;
    weights[j] = w;
    weight_sum += w;
  }
  if (profile->target_rate && !(weight_sum > 0.0))return -1;
  if (!profile->target_rate && profile->speex_weights)return -1;
  copy = tmpfile();
  if (!copy)return -1;
  for (;;) {
    got = fread(buffer + tail, 1u, CHUNK - tail, source);
    if (!got && ferror(source))goto done;
    got += tail;
    frames = got / bpf;
    tail = got % bpf;
    if ((uint64_t)(frames * bpf) > max_pcm_bytes - total)goto done;
    for (i = 0; i < frames; i++) {
      double mixed = 0.0;
      for (j = 0; j < profile->channels; j++) {
        float sample;
        double v;
        if (cats_pcm_sample_read_f32_clipped(
              buffer + (i * profile->channels + j) * bytes_per_sample,
              profile->format, &sample))goto done;
        v = (double)sample * (double)gains[j];
        if (profile->target_rate)mixed += v * (double)weights[j];
        else if (fabs(v) > peak)peak = fabs(v);
      }
      if (profile->target_rate) {
        mixed /= weight_sum;
        if (fabs(mixed) > peak)peak = fabs(mixed);
      }
    }
    if (frames && fwrite(buffer, bpf, frames, copy) != frames)goto done;
    total += (uint64_t)(frames * bpf);
    if (tail)memmove(buffer, buffer + frames * bpf, tail);
    if (feof(source))break;
  }
  if (!total || tail || fflush(copy) || fseek(copy, 0L, SEEK_SET))goto done;
  chosen = peak > 0.0 ? (double)target_peak / peak : 1.0;
  if (chosen > max_gain)chosen = max_gain;
  if (chosen > 4.0)chosen = 4.0;
  if (!(chosen >= 0.0 && chosen <= 4.0))goto done;
  cfg = *profile;
  cfg.global_gain = (float)chosen;
  cfg.channel_gains = gains;
  cfg.speex_weights = profile->target_rate ? weights : NULL;
  if (cats_pcm_profile_encode_atomic_v905(copy, &cfg, max_ogg_bytes, sink, user))goto done;
  *applied_gain = (float)chosen;
  rc = 0;
done: if (fclose(copy))rc = -1;
  return rc;
}
#endif /* CATS_PCM_NORMALIZE_V906_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_pcm_normalize_v906.h ---- */

#include <stdio.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_OGG_VERIFIED_V907_H_P1
#define CATS_OGG_VERIFIED_V907_H_P1
#define CATS_OGG_VERIFIED_OPUS_V907 1u
#define CATS_OGG_VERIFIED_SPEEX_V907 2u
#define CATS_OGG_VERIFIED_THEORA_V907 3u
#endif /* CATS_OGG_VERIFIED_V907_H_P1 */

#ifndef CATS_OGG_VERIFIED_V907_H_P2
#define CATS_OGG_VERIFIED_V907_H_P2
typedef struct cats_ogg_verified_v907 {
  unsigned kind;
  uint32_t serial, pages;
  uint64_t bytes, last_granule;
} cats_ogg_verified_v907;

static inline uint32_t cats_ogg_verified__read32_v907(const uint8_t *b)
{
  return (uint32_t)b[0] | ((uint32_t)b[1] << 8u) |
         ((uint32_t)b[2] << 16u) | ((uint32_t)b[3] << 24u);
}

static inline uint64_t cats_ogg_verified__read64_v907(const uint8_t *b)
{
  return (uint64_t)cats_ogg_verified__read32_v907(b) |
         ((uint64_t)cats_ogg_verified__read32_v907(b + 4u) << 32u);
}

static inline uint32_t cats_ogg_verified__crc_v907(const uint8_t *b, size_t n)
{
  uint32_t crc = 0u;
  size_t i;
  unsigned j;
  for (i = 0; i < n; i++) {
    uint8_t x = (i >= 22u && i < 26u) ? 0u : b[i];
    crc ^= (uint32_t)x << 24u;
    for (j = 0; j < 8u; j++)crc = (crc << 1u) ^ ((crc & UINT32_C(0x80000000)) ? UINT32_C(0x04c11db7) : 0u);
  }
  return crc;
}
#endif /* CATS_OGG_VERIFIED_V907_H_P2 */

#ifndef CATS_OGG_VERIFIED_V907_H_P3
#define CATS_OGG_VERIFIED_V907_H_P3

static inline int cats_ogg_verify_file_v907(
  FILE *source, unsigned kind, uint64_t max_bytes, cats_ogg_verified_v907 *result)
{
  uint8_t page[27u+255u+65025u], head[27];
  uint32_t serial = 0u, seq = 0u;
  uint64_t used = 0u, granule = 0u;
  unsigned pages = 0u, last = 0u;
  cats_ogg_verified_v907 out;
  int rc = -1;
  if (!source || !result || (kind != 1u && kind != 2u && kind != 3u) ||
      !max_bytes || max_bytes > UINT64_C(1073741824) || fseek(source, 0L, SEEK_SET))return -1;
  for (;;) {
    size_t count, i, payload = 0u, n, total;
    uint8_t flags;
    n = fread(head, 1u, sizeof(head), source);
    if (!n) {
      if (ferror(source) || !last)goto done;
      break;
    }
    if (n != sizeof(head) || memcmp(head, "OggS", 4u) || head[4] != 0u ||
        (head[5] & ~7u) || pages >= UINT32_MAX || last)goto done;
    count = head[26];
    flags = head[5];
    memcpy(page, head, 27u);
    if (fread(page + 27u, 1u, count, source) != count)goto done;
    for (i = 0; i < count; i++)payload += page[27u+i];
    total = 27u+count + payload;
    if ((uint64_t)total > max_bytes - used ||
        fread(page + 27u+count, 1u, payload, source) != payload)goto done;
    if (cats_ogg_verified__crc_v907(page, total) != cats_ogg_verified__read32_v907(page + 22u))goto done;
    if (!pages) {
      const uint8_t *data = page + 27u+count;
      if (!(flags & 2u) || (flags & 1u) || cats_ogg_verified__read32_v907(page + 18u) != 0u)goto done;
      if ((kind == 1u && (payload < 8u || memcmp(data, "OpusHead", 8u))) ||
          (kind == 2u && (payload < 8u || memcmp(data, "Speex   ", 8u))) ||
          (kind == 3u && (payload < 7u || data[0] != 0x80u || memcmp(data + 1u, "theora", 6u))))goto done;
      serial = cats_ogg_verified__read32_v907(page + 14u);
    } else if ((flags & 2u) || cats_ogg_verified__read32_v907(page + 14u) != serial ||
               cats_ogg_verified__read32_v907(page + 18u) != seq)goto done;
    if ((flags & 4u) && (!count || page[27u+count - 1u] == 255u))goto done;
    {
      uint64_t gp = cats_ogg_verified__read64_v907(page + 6u);
      if (gp != UINT64_MAX) {
        if (pages && gp < granule)goto done;
        granule = gp;
      }
    }
    used += total;
    pages++;
    seq++;
    if (flags & 4u)last = 1u;
  }
  out.kind = kind;
  out.serial = serial;
  out.pages = pages;
  out.bytes = used;
  out.last_granule = granule;
  *result = out;
  rc = 0;
done: if (fseek(source, 0L, SEEK_SET))rc = -1;
  return rc;
}
#endif /* CATS_OGG_VERIFIED_V907_H_P3 */

#ifndef CATS_OGG_VERIFIED_V907_H_P4
#define CATS_OGG_VERIFIED_V907_H_P4

static inline int cats_ogg_verified__publish_v907(
  FILE *spool, cats_pcm_file_sink sink, void *user)
{
  uint8_t buf[16384];
  size_t n;
  if (fseek(spool, 0L, SEEK_SET))return -1;
  for (;;) {
    n = fread(buf, 1u, sizeof(buf), spool);
    if (n && sink(user, buf, n))return -1;
    if (n < sizeof(buf)) {
      if (ferror(spool))return -1;
      if (feof(spool))break;
    }
  }
  return 0;
}
#endif /* CATS_OGG_VERIFIED_V907_H_P4 */

#ifndef CATS_OGG_VERIFIED_V907_H_P5
#define CATS_OGG_VERIFIED_V907_H_P5

static inline int cats_pcm_profile_encode_verified_v907(
  FILE *source, const cats_pcm_profile_v904 *profile, uint64_t max_ogg_bytes,
  cats_pcm_file_sink sink, void *user, cats_ogg_verified_v907 *verified)
{
  FILE *staged;
  cats_ogg_verified_v907 check;
  int rc = -1;
  if (!source || !profile || !sink || !verified)return -1;
  staged = tmpfile();
  if (!staged)return -1;
  /* Invoke the native profile encoder through an Ogg spool with bounded size. */
  {
    cats_pcm_profile_spool_v905 s;
    memset(&s, 0, sizeof(s));
    s.file = staged;
    s.max_bytes = max_ogg_bytes;
    if (cats_pcm_profile_encode_v904(source, profile, cats_pcm_profile_spool_sink_v905, &s) ||
        s.error || !s.written || fflush(staged) ||
        cats_ogg_verify_file_v907(staged, profile->target_rate ? 2u : 1u,
                                  max_ogg_bytes, &check) ||
        cats_ogg_verified__publish_v907(staged, sink, user))goto done;
  }
  *verified = check;
  rc = 0;
done: if (fclose(staged))rc = -1;
  return rc;
}
#endif /* CATS_OGG_VERIFIED_V907_H_P5 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_ogg_verified_v907.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_OGG_VERIFIED_V908_H_P1
#define CATS_OGG_VERIFIED_V908_H_P1
static inline int cats_ogg_verify_file_v908(FILE *source, unsigned kind,
    uint64_t max_bytes, cats_ogg_verified_v907 *result)
{
  uint8_t page[27u+255u+65025u], head[27];
  uint32_t serial = 0, seq = 0;
  uint64_t consumed = 0, granule = 0;
  unsigned pages = 0u, had_eos = 0u, continued = 0u;
  cats_ogg_verified_v907 staged;
  int rc = -1;
  if (!source || !result || (kind != 1u && kind != 2u && kind != 3u) ||
      !max_bytes || max_bytes > UINT64_C(1073741824) ||
      fseek(source, 0L, SEEK_SET))return -1;
  for (;;) {
    size_t n, count, payload = 0u, total, i;
    unsigned flags;
    n = fread(head, 1u, 27u, source);
    if (!n) {
      if (ferror(source) || !had_eos)goto done;
      break;
    }
    if (n != 27u || memcmp(head, "OggS", 4u) || head[4] ||
        (head[5] & ~7u) || had_eos || pages == UINT32_MAX)goto done;
    flags = head[5];
    count = head[26];
    if (!!(flags & 1u) != continued)goto done;
    if ((!pages && (!(flags & 2u) || (flags & 4u))) ||
        (pages && (flags & 2u)) ||
        cats_ogg_verified__read32_v907(head + 18u) != seq)goto done;
    if (!pages)serial = cats_ogg_verified__read32_v907(head + 14u);
    else if (serial != cats_ogg_verified__read32_v907(head + 14u))goto done;
    memcpy(page, head, 27u);
    if (fread(page + 27u, 1u, count, source) != count)goto done;
    for (i = 0; i < count; i++)payload += page[27u+i];
    total = 27u+count + payload;
    if ((uint64_t)total > max_bytes - consumed ||
        fread(page + 27u+count, 1u, payload, source) != payload)goto done;
    if (cats_ogg_verified__crc_v907(page, total) !=
        cats_ogg_verified__read32_v907(page + 22u))goto done;
    if (!pages) {
      const uint8_t *start = page + 27u+count;
      /* All supported native streams carry a complete ID packet on BOS page. */
      if (!count || page[27u] == 255u ||
          (kind == 1u && (payload < 8u || memcmp(start, "OpusHead", 8u))) ||
          (kind == 2u && (payload < 8u || memcmp(start, "Speex   ", 8u))) ||
          (kind == 3u && (payload < 7u || start[0] != 0x80u || memcmp(start + 1, "theora", 6u))))
        goto done;
    }
    continued = (count && page[27u+count - 1u] == 255u) ? 1u : 0u;
    if ((flags & 4u) && (!count || continued))goto done;
    {
      uint64_t gp = cats_ogg_verified__read64_v907(page + 6u);
      if (gp != UINT64_MAX) {
        if (pages && gp < granule)goto done;
        granule = gp;
      }
    }
    consumed += total;
    pages++;
    seq++;
    if (flags & 4u)had_eos = 1u;
  }
  staged.kind = kind;
  staged.serial = serial;
  staged.pages = pages;
  staged.bytes = consumed;
  staged.last_granule = granule;
  *result = staged;
  rc = 0;
done: if (fseek(source, 0L, SEEK_SET))rc = -1;
  return rc;
}
#endif /* CATS_OGG_VERIFIED_V908_H_P1 */

#ifndef CATS_OGG_VERIFIED_V908_H_P2
#define CATS_OGG_VERIFIED_V908_H_P2

/* Encoders produce a standard Ogg stream into temporary storage and publish
 * only after v908 validates every page and packet continuation transition. */
static inline int cats_pcm_profile_encode_verified_v908(
  FILE *source, const cats_pcm_profile_v904 *profile, uint64_t max_ogg_bytes,
  cats_pcm_file_sink sink, void *user, cats_ogg_verified_v907 *verified)
{
  cats_pcm_profile_spool_v905 spool;
  cats_ogg_verified_v907 checked;
  int rc = -1;
  if (!source || !profile || !sink || !verified || !max_ogg_bytes ||
      max_ogg_bytes > UINT64_C(1073741824))return -1;
  memset(&spool, 0, sizeof(spool));
  spool.max_bytes = max_ogg_bytes;
  spool.file = tmpfile();
  if (!spool.file)return -1;
  if (cats_pcm_profile_encode_v904(source, profile,
                                   cats_pcm_profile_spool_sink_v905, &spool) || spool.error || !spool.written ||
      fflush(spool.file) || cats_ogg_verify_file_v908(spool.file,
          profile->target_rate ? 2u : 1u, max_ogg_bytes, &checked) ||
      cats_ogg_verified__publish_v907(spool.file, sink, user))goto done;
  *verified = checked;
  rc = 0;
done: if (fclose(spool.file))rc = -1;
  return rc;
}
#endif /* CATS_OGG_VERIFIED_V908_H_P2 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_ogg_verified_v908.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_AUDIO_PCM_MEMORY_V917_H_P1
#define CATS_AUDIO_PCM_MEMORY_V917_H_P1

#endif /* CATS_AUDIO_PCM_MEMORY_V917_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_audio_pcm_memory_v917.h ---- */

#include <stdint.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_AUDIO_PLANAR_S24_V923_H_P1
#define CATS_AUDIO_PLANAR_S24_V923_H_P1

#endif /* CATS_AUDIO_PLANAR_S24_V923_H_P1 */

#ifdef __cplusplus
}
#endif

/* entry: cats_opus_g711_v926.h */
/* SPDX-License-Identifier: MPL-2.0
 * v926 G.711 PCMU/PCMA -> restricted native CELT encoder -> real Ogg Opus.
 * This decodes G.711, not the full Opus SILK/Hybrid modes.
 */
#ifndef CATS_OPUS_G711_V926_H
#define CATS_OPUS_G711_V926_H
#include <stdint.h>

#ifndef CATS_G711_PCM_V926_H_P1
#define CATS_G711_PCM_V926_H_P1
static inline int16_t cats_g711_decode_sample_v926(uint8_t code, unsigned format)
{
  unsigned v, seg;
  int sample;
  if (format == 0u) {
    v = (unsigned)(uint8_t)~code;
    sample = (((int)(v & 15u) << 3)+132)<<(int)((v >> 4) & 7u);
    sample -= 132;
    return (int16_t)((v & 128u) ? -sample : sample);
  }
  v = (unsigned)(code ^ 0x55u);
  seg = (v >> 4) & 7u;
  sample = (int)(v & 15u) << 4;
  if (seg == 0u)sample += 8;
  else {
    sample += 264;
    if (seg > 1u)sample <<= (int)(seg - 1u);
  }
  return (int16_t)((v & 128u) ? sample : -sample);
}
#endif /* CATS_G711_PCM_V926_H_P1 */

/* ---- end cats_g711_pcm_v926.h ---- */

#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_g711_surround_v927.h */
/* SPDX-License-Identifier: MPL-2.0
 * G.711 PCMU/PCMA, 1..8 interleaved channels -> restricted native CELT Ogg Opus.
 * The standard 8/16kHz G.711 capture rates are windowed-sinc resampled to
 * 48kHz by the SDK-free in-tree encoder. No SILK/Hybrid implementation.
 */
#ifndef CATS_OPUS_G711_SURROUND_V927_H
#define CATS_OPUS_G711_SURROUND_V927_H

/* ---- inlined from cats_opus_g711_v926.h ---- */
/* dependency provided above: cats_opus_g711_v926.h */

/* ---- end cats_opus_g711_v926.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_g711_stream_v928.h */
/* SPDX-License-Identifier: MPL-2.0
 * Bounded-memory G.711 (mu-law / A-law) to native restricted CELT Ogg Opus.
 * Pushes 256 PCM frames at a time, with no full-recording buffer.
 * This is not an Opus SILK/Hybrid encoder.
 */
#ifndef CATS_OPUS_G711_STREAM_V928_H
#define CATS_OPUS_G711_STREAM_V928_H

/* ---- inlined from cats_opus_g711_surround_v927.h ---- */
/* dependency provided above: cats_opus_g711_surround_v927.h */

/* ---- end cats_opus_g711_surround_v927.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_planar_f32_v929.h */
/* SPDX-License-Identifier: MPL-2.0
 * Native restricted CELT: planar IEEE float PCM -> Ogg Opus, SDK-free.
 * Existing resampler supports capture rates 8..192k, output remains 48 kHz.
 * Entire source is checked for NaN/Inf BEFORE opening the output sink.
 * Ogg output may be partial if the user sink fails during encoding.
 */
#ifndef CATS_OPUS_PLANAR_F32_V929_H
#define CATS_OPUS_PLANAR_F32_V929_H

/* ---- inlined from cats_opus_g711_stream_v928.h ---- */
/* dependency provided above: cats_opus_g711_stream_v928.h */

/* ---- end cats_opus_g711_stream_v928.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_s32_interleaved_v930.h */
/* SPDX-License-Identifier: MPL-2.0
 * SDK-free signed-32 PCM -> restricted CELT -> standard Ogg Opus.
 * Uses fixed 256-frame blocks irrespective of audio duration; no audio SDK.
 * The output sink may receive partial Ogg data if a later sink write fails.
 */
#ifndef CATS_OPUS_S32_INTERLEAVED_V930_H
#define CATS_OPUS_S32_INTERLEAVED_V930_H
#include <stddef.h>
#include <stdint.h>
#include <limits.h>

#ifndef CATS_AUDIO_S32_INTERLEAVED_V930_H_P1
#define CATS_AUDIO_S32_INTERLEAVED_V930_H_P1


#endif /* CATS_AUDIO_S32_INTERLEAVED_V930_H_P1 */

/* ---- end cats_audio_s32_interleaved_v930.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_wav_v931.h */
/* SPDX-License-Identifier: MPL-2.0 — WAV PCM -> standard Ogg Opus, restricted CELT mode. */
#ifndef CATS_OPUS_WAV_V931_H
#define CATS_OPUS_WAV_V931_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_AUDIO_WAV_V931_H_P1
#define CATS_AUDIO_WAV_V931_H_P1


#endif /* CATS_AUDIO_WAV_V931_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_audio_wav_v931.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_wav_highrate_v933.h */
/* SPDX-License-Identifier: MPL-2.0
 * v933 WAV PCM 8..192kHz -> native 32-tap sinc -> CELT/Ogg Opus.
 * Corrects the <=48kHz limitation of the v931 direct stream route.
 * Header+all samples preflighted BEFORE touching the sink.
 * True SILK/Hybrid is not implemented.
 */
#ifndef CATS_OPUS_WAV_HIGHRATE_V933_H
#define CATS_OPUS_WAV_HIGHRATE_V933_H

/* ---- inlined from cats_opus_wav_v931.h ---- */
/* dependency provided above: cats_opus_wav_v931.h */

/* ---- end cats_opus_wav_v931.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_aiff_v934.h */
/* SPDX-License-Identifier: MPL-2.0. Strict AIFF/AIFC signed PCM -> native
 * high-quality resampler + restricted standard CELT/Ogg Opus encoder. */
#ifndef CATS_OPUS_AIFF_V934_H
#define CATS_OPUS_AIFF_V934_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_AUDIO_AIFF_V934_H_P1
#define CATS_AUDIO_AIFF_V934_H_P1


#endif /* CATS_AUDIO_AIFF_V934_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_audio_aiff_v934.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pull_v935.h */
/* SPDX-License-Identifier: MPL-2.0
 * Generic 8..192kHz float PCM pull -> native 48kHz restricted CELT/Ogg Opus.
 * Streams 128 input frames per read, supporting 1..8 channels. SILK/Hybrid
 * generation is not implemented. Output sink is non-transactional.
 */
#ifndef CATS_OPUS_PULL_V935_H
#define CATS_OPUS_PULL_V935_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_AUDIO_PULL_V935_H_P1
#define CATS_AUDIO_PULL_V935_H_P1

#endif /* CATS_AUDIO_PULL_V935_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_audio_pull_v935.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_bytes_v936.h */
/* SPDX-License-Identifier: MPL-2.0
 * Generic interleaved/planar PCM -> actual restricted CELT / standard Ogg.
 * This does not implement SILK or Hybrid. Sink is non-transactional.
 */
#ifndef CATS_OPUS_PCM_BYTES_V936_H
#define CATS_OPUS_PCM_BYTES_V936_H

/* ---- inlined from cats_opus_pull_v935.h ---- */
/* dependency provided above: cats_opus_pull_v935.h */

/* ---- end cats_opus_pull_v935.h ---- */

/* ---- inlined from cats_audio_pcm_bytes_v936.h ---- */
/* SPDX-License-Identifier: MPL-2.0
 * Arbitrary interleaved or planar PCM -> bounded-memory float PCM pull.
 * No external codec SDK, no whole-file conversion; samples can be 8-bit
 * unsigned, 16/24/32-bit signed or IEEE754 float32/float64, little/big endian.
 * Per-plane source capacities and frame strides are checked before reading.
 */
#ifndef CATS_AUDIO_PCM_BYTES_V936_H
#define CATS_AUDIO_PCM_BYTES_V936_H

/* ---- inlined from cats_audio_pull_v935.h ---- */
/* dependency provided above: cats_audio_pull_v935.h */

/* ---- end cats_audio_pull_v935.h ---- */

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { CATS_PCM_U8_V936 = 1, CATS_PCM_S16_V936 = 2,
       CATS_PCM_S24_V936 = 3, CATS_PCM_S32_V936 = 4,
       CATS_PCM_F32_V936 = 5, CATS_PCM_F64_V937 = 6,
       CATS_PCM_F16_V984 = 7, CATS_PCM_S20_V985 = 8,
       CATS_PCM_S24_IN32_LEFT = 9, CATS_PCM_S24_IN32_RIGHT = 10,
       CATS_PCM_S8_V988 = 11, CATS_PCM_U16_V988 = 12,
       CATS_PCM_S12_IN16_LEFT_V988 = 13, CATS_PCM_S12_IN16_RIGHT_V988 = 14,
       CATS_PCM_G711_MULAW_V989 = 15, CATS_PCM_G711_ALAW_V989 = 16,
       CATS_PCM_S20_IN32_LEFT_V990 = 17, CATS_PCM_S20_IN32_RIGHT_V990 = 18,
       CATS_PCM_S18_IN24_LEFT_V991 = 19, CATS_PCM_S18_IN24_RIGHT_V991 = 20
     };
typedef struct cats_pcm_bytes_source_v936 {
  const uint8_t *plane[8];
  size_t capacity[8], frame_stride[8], total_frames;
  unsigned channels, format, planar, big_endian;
} cats_pcm_bytes_source_v936;
static inline unsigned cats_pcm_bytes_width_v936(unsigned format)
{
  if (format == CATS_PCM_U8_V936 || format == CATS_PCM_S8_V988 ||
      format == CATS_PCM_G711_MULAW_V989 || format == CATS_PCM_G711_ALAW_V989)return 1u;
  if (format == CATS_PCM_S16_V936 || format == CATS_PCM_F16_V984 ||
      format == CATS_PCM_U16_V988 || format == CATS_PCM_S12_IN16_LEFT_V988 ||
      format == CATS_PCM_S12_IN16_RIGHT_V988)return 2u;
  if (format == CATS_PCM_S24_V936 || format == CATS_PCM_S20_V985 ||
      format == CATS_PCM_S18_IN24_LEFT_V991 || format == CATS_PCM_S18_IN24_RIGHT_V991)return 3u;
  if (format == CATS_PCM_S32_V936 || format == CATS_PCM_F32_V936 ||
      format == CATS_PCM_S24_IN32_LEFT || format == CATS_PCM_S24_IN32_RIGHT ||
      format == CATS_PCM_S20_IN32_LEFT_V990 || format == CATS_PCM_S20_IN32_RIGHT_V990)return 4u;
  if (format == CATS_PCM_F64_V937)return 8u;
  return 0u;
}
static inline int cats_pcm_bytes_validate_v936(
  const cats_pcm_bytes_source_v936 *s)
{
  unsigned c, bps;
  size_t minimum;
  if (!s || !s->total_frames || !s->channels || s->channels > 8u ||
      s->planar > 1u || s->big_endian > 1u ||
      !(bps = cats_pcm_bytes_width_v936(s->format)))return -1;
  minimum = s->planar ? bps : (size_t)bps * s->channels;
  for (c = 0u; c < (s->planar ? s->channels : 1u); c++) {
    if (!s->plane[c] || s->frame_stride[c] < minimum ||
        (s->total_frames - 1u) > (SIZE_MAX - minimum) / s->frame_stride[c] ||
        s->capacity[c] < (s->total_frames - 1u) * s->frame_stride[c] + minimum)return -1;
  }
  return 0;
}
static inline uint32_t cats_pcm_bytes_word_v936(const uint8_t *p,
    unsigned bytes, unsigned big)
{
  uint32_t v = 0u;
  unsigned k;
  if (big)for (k = 0u; k < bytes; k++)v = (v << 8u) | p[k];
  else for (k = 0u; k < bytes; k++)v |= (uint32_t)p[k] << (8u * k);
  return v;
}
static inline int cats_pcm_bytes_read_v936(void *user, size_t first,
    float *output, size_t frames, unsigned channels)
{
  const cats_pcm_bytes_source_v936 *s = (const cats_pcm_bytes_source_v936*)user;
  size_t i;
  unsigned c, bps;
  float v;
  if (!output || !s || channels != s->channels ||
      cats_pcm_bytes_validate_v936(s) || first > s->total_frames ||
      frames > s->total_frames - first)return -1;
  bps = cats_pcm_bytes_width_v936(s->format);
  /* Preflight the ENTIRE requested PCM block before writing the first
   * float. Earlier versions returned after partially modifying output when
   * a later sample contained NaN, Inf, or a binary64 value outside float.
   * No allocation, no codec SDK, and no changes to the numeric conversion. */
  if (s->format == CATS_PCM_F16_V984 || s->format == CATS_PCM_F32_V936 ||
      s->format == CATS_PCM_F64_V937) {
    for (i = 0u; i < frames; i++)for (c = 0u; c < channels; c++) {
        const uint8_t *p = s->planar ?
                           s->plane[c] + (first + i) * s->frame_stride[c] :
                           s->plane[0] + (first + i) * s->frame_stride[0] + c * bps;
        if (s->format == CATS_PCM_F64_V937) {
          uint64_t word = 0u;
          double d;
          unsigned j;
          if (s->big_endian)for (j = 0u; j < 8u; j++)word = (word << 8u) | p[j];
          else for (j = 0u; j < 8u; j++)word |= (uint64_t)p[j] << (8u * j);
          memcpy(&d, &word, sizeof(d));
          if (!isfinite(d) || d > (double)FLT_MAX || d < -(double)FLT_MAX)return -1;
        } else {
          uint32_t word = cats_pcm_bytes_word_v936(p, bps, s->big_endian);
          if (s->format == CATS_PCM_F16_V984) {
            if ((word & UINT32_C(0x7c00)) == UINT32_C(0x7c00))return -1;
          } else if ((word & UINT32_C(0x7f800000)) == UINT32_C(0x7f800000))return -1;
        }
      }
  }
  for (i = 0u; i < frames; i++)for (c = 0u; c < channels; c++) {
      const uint8_t *p = s->planar ?
                         s->plane[c] + (first + i) * s->frame_stride[c] :
                         s->plane[0] + (first + i) * s->frame_stride[0] + c * bps;
      uint32_t bits = bps == 8u ? 0u : cats_pcm_bytes_word_v936(p, bps, s->big_endian);
      if (s->format == CATS_PCM_U8_V936)v = ((float)(int)bits - 128.0f) / 128.0f;
      else if (s->format == CATS_PCM_S8_V988) {
        int signed8 = (int)(bits & 127u) - (int)(bits & 128u);
        v = (float)signed8 / 128.0f;
      } else if (s->format == CATS_PCM_G711_MULAW_V989) {
        /* ITU-T G.711 mu-law, defined on the original octet. 0xFF and 0x7F
         * both decode to digital silence. Sign and segment math is bounded. */
        unsigned u = (bits ^ 255u) & 255u;
        unsigned magnitude = (((u & 15u) << 3u)+132u)<<((u >> 4u) & 7u);
        int sample = (u & 128u) ? (132 - (int)magnitude) : ((int)magnitude - 132);
        v = (float)sample / 32768.0f;
      } else if (s->format == CATS_PCM_G711_ALAW_V989) {
        /* ITU-T G.711 A-law, including the mandatory even-bit toggle. */
        unsigned u = (bits ^ 0x55u) & 255u;
        unsigned seg = (u >> 4u) & 7u;
        int sample = (int)((u & 15u) << 4u);
        if (!seg)sample += 8;
        else if (seg == 1u)sample += 264;
        else sample = (sample + 264) << (seg - 1u);
        v = (float)((u & 128u) ? sample : -sample) / 32768.0f;
      } else if (s->format == CATS_PCM_U16_V988)
        v = ((float)bits - 32768.0f) / 32768.0f;
      else if (s->format == CATS_PCM_S12_IN16_LEFT_V988 ||
               s->format == CATS_PCM_S12_IN16_RIGHT_V988) {
        unsigned n = s->format == CATS_PCM_S12_IN16_LEFT_V988 ?
                     ((bits >> 4u) & 4095u) : (bits & 4095u);
        int signed12 = (int)(n & 2047u) - (int)(n & 2048u);
        v = (float)signed12 / 2048.0f;
      } else if (s->format == CATS_PCM_S16_V936)v = (float)(int16_t)bits / 32768.0f;
      else if (s->format == CATS_PCM_S24_V936) {
        int32_t signed24 = (int32_t)(bits & 0x7fffffu) - (int32_t)(bits & 0x800000u);
        v = (float)signed24 / 8388608.0f;
      } else if (s->format == CATS_PCM_S20_V985) {
        /* Signed 20-bit little/right justified, packed in three bytes.
         * Top four bits are padding and ignored (not a 24-bit sample). */
        int32_t signed20 = (int32_t)(bits & 0x7ffffu) - (int32_t)(bits & 0x80000u);
        v = (float)signed20 / 524288.0f;
      } else if (s->format == CATS_PCM_S18_IN24_LEFT_V991 ||
                 s->format == CATS_PCM_S18_IN24_RIGHT_V991) {
        /* Packed signed 18-bit in a three-octet slot, either bit-alignment.
         * Ignore unused padding, without relying on signed shifts. */
        uint32_t n = s->format == CATS_PCM_S18_IN24_LEFT_V991 ?
                     ((bits >> 6u)&UINT32_C(0x3ffff)) : (bits & UINT32_C(0x3ffff));
        int32_t sample = (int32_t)(n & UINT32_C(0x1ffff)) -
                         (int32_t)(n & UINT32_C(0x20000));
        v = (float)sample / 131072.0f;
      } else if (s->format == CATS_PCM_S20_IN32_LEFT_V990 ||
                 s->format == CATS_PCM_S20_IN32_RIGHT_V990) {
        /* Signed 20 bits left-aligned (MSB 31) or right-aligned (LSB 0).
         * Unused bits may be arbitrary. No signed right shifts/UB. */
        uint32_t n = s->format == CATS_PCM_S20_IN32_LEFT_V990 ?
                     (bits >> 12u) : (bits & UINT32_C(0xfffff));
        int32_t sample = (int32_t)(n & UINT32_C(0x7ffff)) -
                         (int32_t)(n & UINT32_C(0x80000));
        v = (float)sample / 524288.0f;
      } else if (s->format == CATS_PCM_S24_IN32_LEFT) {
        /* Signed 24-bit sample left-aligned in a 32-bit container. */
        int64_t t = (int64_t)(bits & UINT32_C(0x7fffffff)) -
                    (int64_t)(bits & UINT32_C(0x80000000));
        v = (float)((double)t / 2147483648.0);
      } else if (s->format == CATS_PCM_S24_IN32_RIGHT) {
        /* Right-aligned signed 24-bit sample. Ignore upper padding bits. */
        int32_t t = (int32_t)(bits & 0x7fffffu) - (int32_t)(bits & 0x800000u);
        v = (float)t / 8388608.0f;
      } else if (s->format == CATS_PCM_S32_V936) {
        int64_t signed32 = (int64_t)(bits & UINT32_C(0x7fffffff)) -
                           (int64_t)(bits & UINT32_C(0x80000000));
        v = (float)((double)signed32 / 2147483648.0);
      } else if (s->format == CATS_PCM_F16_V984) {
        /* IEEE-754 binary16: decode exactly, reject NaN/Inf. No SDK needed. */
        unsigned h = bits & 65535u, exp = (h >> 10u) & 31u, fract = h & 1023u;
        float sign = (h & 32768u) ? -1.0f : 1.0f;
        if (exp == 31u)return -1;
        if (exp == 0u)v = fract ? sign * ldexpf((float)fract, -24) : sign * 0.0f;
        else v = sign * ldexpf((float)(1024u+fract), (int)exp - 25);
      } else if (s->format == CATS_PCM_F32_V936) {
        memcpy(&v, &bits, sizeof(v));
        if (!isfinite(v))return -1;
      } else {
        uint64_t word = 0u;
        double d;
        unsigned j;
        if (s->big_endian)for (j = 0u; j < 8u; j++)word = (word << 8u) | p[j];
        else for (j = 0u; j < 8u; j++)word |= (uint64_t)p[j] << (8u * j);
        memcpy(&d, &word, sizeof(d));
        if (!isfinite(d))return -1;
        v = (float)d;
        if (!isfinite(v))return -1;
      }
      output[i * channels + c] = v;
    }
  return 0;
}
#ifdef __cplusplus
}
#endif
#endif

/* ---- end cats_audio_pcm_bytes_v936.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_ima_v938.h */
/* SPDX-License-Identifier: MPL-2.0: SDK-free IMA WAV -> native restricted CELT/Ogg Opus. */
#ifndef CATS_OPUS_IMA_V938_H
#define CATS_OPUS_IMA_V938_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---- inlined from cats_audio_pull_v935.h ---- */
/* dependency provided above: cats_audio_pull_v935.h */

/* ---- end cats_audio_pull_v935.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_AUDIO_IMA_PULL_V938_H_P1
#define CATS_AUDIO_IMA_PULL_V938_H_P1


#endif /* CATS_AUDIO_IMA_PULL_V938_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_audio_ima_pull_v938.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_checked_v939.h */
/* SPDX-License-Identifier: MPL-2.0
 * SDK-free preflight of generic planar/interleaved PCM before emitting Ogg Opus.
 * Output pages are never emitted for malformed memory/sample sources.
 * The codec is the existing restricted CELT encoder, NOT full SILK/Hybrid.
 */
#ifndef CATS_OPUS_PCM_CHECKED_V939_H
#define CATS_OPUS_PCM_CHECKED_V939_H

/* ---- inlined from cats_opus_pcm_bytes_v936.h ---- */
/* dependency provided above: cats_opus_pcm_bytes_v936.h */

/* ---- end cats_opus_pcm_bytes_v936.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_matrix_v940.h */
/* SPDX-License-Identifier: MPL-2.0
 * v940: bounded-memory, arbitrary 1..8 channel PCM matrix -> standard Ogg
 * Opus restricted-CELT encode. Independent of libopus and libsamplerate.
 * Rows of the matrix are output channels, columns are input channels;
 * matrix[row * input_channels + column]. No implicit speaker assumptions.
 * A complete preflight catches non-finite output before the first Ogg page.
 * Full SILK/Hybrid Opus is still not implemented.
 */
#ifndef CATS_OPUS_PCM_MATRIX_V940_H
#define CATS_OPUS_PCM_MATRIX_V940_H

/* ---- inlined from cats_opus_pcm_checked_v939.h ---- */
/* dependency provided above: cats_opus_pcm_checked_v939.h */

/* ---- end cats_opus_pcm_checked_v939.h ---- */

#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_sinc_resample_v941.h */
/* SPDX-License-Identifier: MPL-2.0
 * v941: Native C99 windowed-sinc anti-alias PCM resampling to 48kHz before
 * restricted CELT/Ogg Opus encoding. Supports 8..192kHz U8/S16/S24/S24-in-32/S32/F32/F64
 * via the existing checked PCM source. No external sample-rate converter.
 * This DOES NOT add Opus SILK/Hybrid encoding.
 */
#ifndef CATS_OPUS_SINC_RESAMPLE_V941_H
#define CATS_OPUS_SINC_RESAMPLE_V941_H

/* ---- inlined from cats_opus_pcm_matrix_v940.h ---- */
/* dependency provided above: cats_opus_pcm_matrix_v940.h */

/* ---- end cats_opus_pcm_matrix_v940.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_SINC_TAPS_V941 48u
#define CATS_OPUS_SINC_RADIUS_V941 24
#define CATS_OPUS_PI_V941 3.1415926535897932384626433832795


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_hq_resample_v942.h */
/* SPDX-License-Identifier: MPL-2.0
 * v942 C99 native PCM->48k Ogg Opus high-rejection bandlimited resampling.
 * The underlying Opus encoder remains the restricted native CELT encoder.
 * Filter is 96-tap Hann-windowed sinc; no external resampler/codec SDK.
 */
#ifndef CATS_OPUS_HQ_RESAMPLE_V942_H
#define CATS_OPUS_HQ_RESAMPLE_V942_H

/* ---- inlined from cats_opus_sinc_resample_v941.h ---- */
/* dependency provided above: cats_opus_sinc_resample_v941.h */

/* ---- end cats_opus_sinc_resample_v941.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_HQ_TAPS_V942 96u


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_hq_matrix_v943.h */
/* SPDX-License-Identifier: MPL-2.0
 * v943: SDK-free Opus PCM mixing matrix AND 96-tap anti-alias resampling.
 * PCM -> standard Ogg Opus through the restricted native CELT backend.
 * The matrix is rows of output channels by columns of source channels.
 * This is not a full SILK/Hybrid encoder.
 */
#ifndef CATS_OPUS_HQ_MATRIX_V943_H
#define CATS_OPUS_HQ_MATRIX_V943_H

/* ---- inlined from cats_opus_hq_resample_v942.h ---- */
/* dependency provided above: cats_opus_hq_resample_v942.h */

/* ---- end cats_opus_hq_resample_v942.h ---- */

/* ---- inlined from cats_opus_pcm_matrix_v940.h ---- */
/* dependency provided above: cats_opus_pcm_matrix_v940.h */

/* ---- end cats_opus_pcm_matrix_v940.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_autogain_v944.h */
/* SPDX-License-Identifier: MPL-2.0
 * v944: two-pass SDK-free PCM peak-normalized Opus CELT Ogg encoding.
 * Computes the UNCLIPPED peak of the v943 mixed 48-kHz samples, then
 * applies a bounded common scalar to all matrix rows. No output is emitted
 * on invalid PCM/matrix. This is a limited CELT encoder, not SILK/Hybrid.
 */
#ifndef CATS_OPUS_AUTOGAIN_V944_H
#define CATS_OPUS_AUTOGAIN_V944_H

/* ---- inlined from cats_opus_hq_matrix_v943.h ---- */
/* dependency provided above: cats_opus_hq_matrix_v943.h */

/* ---- end cats_opus_hq_matrix_v943.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_rms_v945.h */
/* SPDX-License-Identifier: MPL-2.0
 * v945: RMS loudness-targeted, peak-safe, SDK-free PCM -> standard Ogg Opus.
 * Uses the restricted native CELT backend. This is NOT SILK/Hybrid support.
 * Peak/RMS are calculated before any output-channel clipping. All samples
 * are preflighted before the first output page.
 */
#ifndef CATS_OPUS_RMS_V945_H
#define CATS_OPUS_RMS_V945_H

/* ---- inlined from cats_opus_hq_matrix_v943.h ---- */
/* dependency provided above: cats_opus_hq_matrix_v943.h */

/* ---- end cats_opus_hq_matrix_v943.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_layout_v946.h */
/* SPDX-License-Identifier: MPL-2.0
 * v946: layout-aware multichannel PCM -> native restricted CELT Ogg Opus.
 * Speaker order follows common WAV: FL FR FC LFE BL BR SL SR for 8 channels,
 * and compact WAV layouts for fewer channels. ITU-inspired coefficients,
 * not an EBU R128 loudness processor or full SILK/Hybrid Opus encoder.
 */
#ifndef CATS_OPUS_LAYOUT_V946_H
#define CATS_OPUS_LAYOUT_V946_H

/* ---- inlined from cats_opus_rms_v945.h ---- */
/* dependency provided above: cats_opus_rms_v945.h */

/* ---- end cats_opus_rms_v945.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_abr_v947.h */
/* SPDX-License-Identifier: MPL-2.0
 * v947: generic 1..8 channel PCM -> native bitrate-controlled CELT packets
 * in standards-conformant Ogg Opus. REAL CELT packet budgets are adjusted;
 * this is NOT an implementation of SILK/Hybrid or a reference Opus encoder.
 * Input is preflighted through the 96-tap bandlimited resampler before BOS.
 */
#ifndef CATS_OPUS_PCM_ABR_V947_H
#define CATS_OPUS_PCM_ABR_V947_H

/* ---- inlined from cats_opus_rms_v945.h ---- */
/* dependency provided above: cats_opus_rms_v945.h */

/* ---- end cats_opus_rms_v945.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_abr_highpass_v948.h */
/* SPDX-License-Identifier: MPL-2.0
 * v948: source-rate PCM to restricted, genuine Opus CELT ABR with an opt-in
 * 48 kHz 5..180 Hz first-order highpass/DC blocker before CELT analysis.
 * Full-input preflight before first Ogg page; no codec SDK dependencies.
 * SILK and Hybrid Opus are not implemented.
 */
#ifndef CATS_OPUS_PCM_ABR_HIGHPASS_V948_H
#define CATS_OPUS_PCM_ABR_HIGHPASS_V948_H

/* ---- inlined from cats_opus_pcm_abr_v947.h ---- */
/* dependency provided above: cats_opus_pcm_abr_v947.h */

/* ---- end cats_opus_pcm_abr_v947.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_abr_highpass_v949.h */
/* SPDX-License-Identifier: MPL-2.0
 * v949: source-rate PCM to restricted, genuine Opus CELT ABR with an opt-in
 * 48 kHz 5..180 Hz first-order highpass/DC blocker before CELT analysis.
 * Full-input preflight before first Ogg page; no codec SDK dependencies.
 * SILK and Hybrid Opus are not implemented.
 */
#ifndef CATS_OPUS_PCM_ABR_HIGHPASS_V949_H
#define CATS_OPUS_PCM_ABR_HIGHPASS_V949_H

/* ---- inlined from cats_opus_pcm_abr_highpass_v948.h ---- */
/* dependency provided above: cats_opus_pcm_abr_highpass_v948.h */

/* ---- end cats_opus_pcm_abr_highpass_v948.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_abr_softclip_v950.h */
/* SPDX-License-Identifier: MPL-2.0
 * v950: source-rate PCM to restricted, genuine Opus CELT ABR with an opt-in
 * 48 kHz highpass plus opt-in smooth peak saturation before CELT analysis.
 * Full-input preflight before first Ogg page; no codec SDK dependencies.
 * SILK and Hybrid Opus are not implemented.
 */
#ifndef CATS_OPUS_PCM_ABR_SOFTCLIP_V950_H
#define CATS_OPUS_PCM_ABR_SOFTCLIP_V950_H

/* ---- inlined from cats_opus_pcm_abr_highpass_v949.h ---- */
/* dependency provided above: cats_opus_pcm_abr_highpass_v949.h */

/* ---- end cats_opus_pcm_abr_highpass_v949.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_abr_level_v951.h */
/* SPDX-License-Identifier: MPL-2.0
 * v951: PCM -> restricted native CELT Opus ABR with source-rate resampling,
 * two-pass RMS normalization and a strict peak cap. No codec SDK linkage.
 * This does not implement SILK/Hybrid or the entire Opus encoder.
 */
#ifndef CATS_OPUS_PCM_ABR_LEVEL_V951_H
#define CATS_OPUS_PCM_ABR_LEVEL_V951_H

/* ---- inlined from cats_opus_pcm_abr_softclip_v950.h ---- */
/* dependency provided above: cats_opus_pcm_abr_softclip_v950.h */

/* ---- end cats_opus_pcm_abr_softclip_v950.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_fade_v952.h */
/* SPDX-License-Identifier: MPL-2.0
 * PCM -> restricted native CELT Opus, integrated two-pass level matching,
 * high-quality resampling and deterministic frame-accurate fades.
 * No SILK or Hybrid support; the bitstream is standard Opus/Ogg.
 */
#ifndef CATS_OPUS_PCM_FADE_V952_H
#define CATS_OPUS_PCM_FADE_V952_H

/* ---- inlined from cats_opus_pcm_abr_level_v951.h ---- */
/* dependency provided above: cats_opus_pcm_abr_level_v951.h */

/* ---- end cats_opus_pcm_abr_level_v951.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_fade_curve_v953.h */
/* SPDX-License-Identifier: MPL-2.0
 * PCM -> restricted native CELT/Ogg Opus, 2-pass level matching with
 * selectable frame-accurate linear/smoothstep/raised-cosine fades.
 * No SILK or Hybrid support; the bitstream is standard Opus/Ogg.
 */
#ifndef CATS_OPUS_PCM_FADE_CURVE_V953_H
#define CATS_OPUS_PCM_FADE_CURVE_V953_H

/* ---- inlined from cats_opus_pcm_fade_v952.h ---- */
/* dependency provided above: cats_opus_pcm_fade_v952.h */

/* ---- end cats_opus_pcm_fade_v952.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_truepeak_v954.h */
/* SPDX-License-Identifier: MPL-2.0
 * Pre-encode four-times Catmull-Rom interpolated PCM peak check for a
 * restricted native CELT/Ogg encoder. Interpolation is an approximation of
 * intersample peaks BEFORE encoder highpass / reconstruction, not a formal
 * ITU-R BS.1770 true-peak measurement or decoded-output guarantee.
 */
#ifndef CATS_OPUS_PCM_TRUEPEAK_V954_H
#define CATS_OPUS_PCM_TRUEPEAK_V954_H

/* ---- inlined from cats_opus_pcm_fade_curve_v953.h ---- */
/* dependency provided above: cats_opus_pcm_fade_curve_v953.h */

/* ---- end cats_opus_pcm_fade_curve_v953.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_pcm_guard_v955.h */
/* SPDX-License-Identifier: MPL-2.0
 * v955: Guard native two-pass CELT PCM encoding against caller-owned PCM
 * being changed by a sink callback during output. FNV-1a is a non-security
 * consistency checksum; on failure DISCARD partial output.
 */
#ifndef CATS_OPUS_PCM_GUARD_V955_H
#define CATS_OPUS_PCM_GUARD_V955_H

/* ---- inlined from cats_opus_pcm_truepeak_v954.h ---- */
/* dependency provided above: cats_opus_pcm_truepeak_v954.h */

/* ---- end cats_opus_pcm_truepeak_v954.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_transient_vbr_v956.h */
/* SPDX-License-Identifier: MPL-2.0
 * v956: SDK-free, restricted CELT Opus VBR with transient-sensitive *actual*
 * encoded packet budgets (not zero padding), 96-tap PCM resampling,
 * two-pass RMS/peak control and source-integrity guard.
 * SILK/Hybrid and unrestricted CELT modes remain unsupported.
 */
#ifndef CATS_OPUS_TRANSIENT_VBR_V956_H
#define CATS_OPUS_TRANSIENT_VBR_V956_H

/* ---- inlined from cats_opus_pcm_guard_v955.h ---- */
/* dependency provided above: cats_opus_pcm_guard_v955.h */

/* ---- end cats_opus_pcm_guard_v955.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_spectral_vbr_v957.h */
/* SPDX-License-Identifier: MPL-2.0
 * v957: SDK-independent content-sensitive native CELT packet-size control.
 * Uses 4 x 5ms signal windows, spectral activity and temporal dynamics.
 * Still restricted CELT; SILK/Hybrid are NOT implemented.
 */
#ifndef CATS_OPUS_SPECTRAL_VBR_V957_H
#define CATS_OPUS_SPECTRAL_VBR_V957_H

/* ---- inlined from cats_opus.h ---- */
/* dependency provided above: cats_opus.h */

/* ---- end cats_opus.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_opus_spectral_abr_v958.h */
/* SPDX-License-Identifier: MPL-2.0
 * v958: mean-rate spectral transient driven SDK-free CELT packet sizing.
 * Both the content cue and signed reservoir change actual CELT bytes.
 * This does NOT implement SILK, Hybrid or full reference Opus.
 */
#ifndef CATS_OPUS_SPECTRAL_ABR_V958_H
#define CATS_OPUS_SPECTRAL_ABR_V958_H

/* ---- inlined from cats_opus_spectral_vbr_v957.h ---- */
/* dependency provided above: cats_opus_spectral_vbr_v957.h */

/* ---- end cats_opus_spectral_vbr_v957.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_pcm_file_stream.h */
/* dependency provided above: cats_pcm_file_stream.h */
/* entry: cats_pcm_pipe_v898.h */
/* SPDX-License-Identifier: MPL-2.0
 * cats_pcm_pipe_v898.h: SDK-free RAW PCM -> Ogg Opus or Speex NB/WB/UWB.
 * Accepts seekable files and non-seekable pipes. Finite PCM samples are
 * validated and copied to a bounded-RAM C99 temporary file BEFORE the first
 * sink callback. The temp file may require as much space as the input.
 * No audio duration > 3600 seconds; Ogg Speex is also limited by its
 * historical 65535-frame native encoder limit.
 * On sink failure, previously emitted pages cannot be rolled back.
 */
#ifndef CATS_PCM_PIPE_V898_H
#define CATS_PCM_PIPE_V898_H

/* ---- inlined from cats_pcm_file_stream.h ---- */
/* dependency provided above: cats_pcm_file_stream.h */

/* ---- end cats_pcm_file_stream.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
/* target_rate: 0 for Opus, or 8000/16000/32000 for Speex. */
/* v900: optional per-channel nonnegative weights for Speex downmix and
 * gain for both formats. NULL weights = equal-power legacy averaging;
 * gain=1 preserves old PCM behaviour. Weight normalization is performed
 * in double precision to avoid overflow and avoid bias for 8 channels. */
static inline int cats_pcm_pipe_encode_mix_native_v900(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  unsigned target_rate, uint32_t serial, const float *weights, float gain,
  cats_pcm_file_sink sink, void *user)
{
  enum { BATCH = 256 };
  unsigned b;
  size_t bpf, n, tail = 0u, total = 0u, frames, i, j;
  uint64_t limit;
  FILE *temp = NULL;
  uint8_t *buf = NULL;
  cats_opus_hq_stream *opus = NULL;
  cats_speex_nb8_rate_stream *nb = NULL;
  cats_speex_multiband_rate_stream *band = NULL;
  float f32[BATCH * 8u];
  int16_t mono[BATCH];
  double weight_total = 0.0;
  int rc = -1;
  if (!source || !sink || input_rate < 8000u || input_rate > 192000u ||
      channels < 1u || channels > 8u ||
      (target_rate != 0u && target_rate != 8000u && target_rate != 16000u && target_rate != 32000u) ||
      (target_rate == 8000u && input_rate > 48000u) ||
      !(b = cats_pcm_sample_bytes(format)) || !(gain >= 0.0f && gain <= 4.0f))return -1;
  for (j = 0u; j < channels; j++) {
    float weight = weights ? weights[j] : 1.0f;
    if (!(weight >= 0.0f && weight <= 16.0f))return -1;
    weight_total += (double)weight;
  }
  if (!(weight_total > 0.0))return -1;
  bpf = (size_t)b * channels;
  limit = (uint64_t)input_rate * 3600u;
  if (target_rate == 16000u || target_rate == 32000u) {
    uint64_t speex_limit = UINT64_C(65535) * (target_rate / 50u) * input_rate / target_rate;
    if (limit > speex_limit)limit = speex_limit;
  }
  temp = tmpfile();
  buf = (uint8_t*)malloc((BATCH + 1u) * bpf);
  if (!temp || !buf)goto done;
  /* Always spool the validated input. This supports stdin/pipe sources AND
     avoids a changing seekable input between preflight and encode. */
  for (;;) {
    n = fread(buf + tail, 1u, BATCH * bpf - tail, source);
    if (!n && ferror(source))goto done;
    n += tail;
    frames = n / bpf;
    tail = n % bpf;
    if ((uint64_t)frames > limit - (uint64_t)total)goto done;
    for (i = 0u; i < frames * (size_t)channels; i++) {
      float sample;
      if (cats_pcm_sample_read_f32_clipped(buf + i * b, format, &sample))goto done;
    }
    if (frames && fwrite(buf, bpf, frames, temp) != frames)goto done;
    total += frames;
    if (tail)memmove(buf, buf + frames * bpf, tail);
    if (!n || feof(source))break;
  }
  if (!total || tail || fflush(temp) || fseek(temp, 0L, SEEK_SET))goto done;
  if (target_rate == 0u) {
    opus = (cats_opus_hq_stream*)calloc(1u, sizeof(*opus));
    if (!opus || cats_opus_hq_stream_open(opus, input_rate, channels, 0u, serial, sink, user))goto done;
  } else if (target_rate == 8000u) {
    nb = (cats_speex_nb8_rate_stream*)calloc(1u, sizeof(*nb));
    if (!nb || cats_speex_nb8_rate_stream_open(nb, input_rate, 1u, 1u, serial, sink, user))goto done;
  } else {
    band = (cats_speex_multiband_rate_stream*)calloc(1u, sizeof(*band));
    if (!band || cats_speex_multiband_rate_stream_open(band, input_rate,
        target_rate, 4u, 1u, serial, sink, user))goto done;
  }
  for (;;) {
    n = fread(buf, bpf, BATCH, temp);
    if (!n) {
      if (ferror(temp))goto done;
      break;
    }
    for (i = 0u; i < n; i++) {
      double sum = 0.0;
      for (j = 0u; j < channels; j++) {
        float v;
        if (cats_pcm_sample_read_f32_clipped(buf + (i * channels + j) * b, format, &v))goto done;
        if (opus) {
          double scaled = (double)v * (double)gain;
          if (scaled > 1.0)scaled = 1.0;
          if (scaled < -1.0)scaled = -1.0;
          f32[i * channels + j] = (float)scaled;
        } else sum += (double)v * (double)(weights ? weights[j] : 1.0f);
      }
      if (!opus) {
        double scaled = sum / weight_total * (double)gain * 32768.0;
        if (scaled > 32767.0)scaled = 32767.0;
        if (scaled < -32768.0)scaled = -32768.0;
        mono[i] = (int16_t)(scaled < 0.0 ? scaled - 0.5 : scaled + 0.5);
      }
    }
    if (opus) {
      if (cats_opus_hq_stream_push_f32(opus, f32, n))goto done;
    } else if (nb) {
      if (cats_speex_nb8_rate_stream_push_s16(nb, mono, n))goto done;
    } else if (cats_speex_multiband_rate_stream_push_s16(band, mono, n))goto done;
  }
  if (opus) {
    if (cats_opus_hq_stream_finish(opus))goto done;
  } else if (nb) {
    if (cats_speex_nb8_rate_stream_finish(nb, NULL))goto done;
  } else if (cats_speex_multiband_rate_stream_finish(band, NULL))goto done;
  rc = 0;
done:
  if (opus) {
    cats_opus_hq_stream_close(opus);
    free(opus);
  }
  if (nb) {
    cats_speex_nb8_rate_stream_close(nb);
    free(nb);
  }
  if (band) {
    cats_speex_multiband_rate_stream_close(band);
    free(band);
  }
  if (temp)fclose(temp);
  free(buf);
  return rc;
}
/* Historical API remains source-compatible. */
static inline int cats_pcm_pipe_encode_native_v898(
  FILE *source, unsigned input_rate, unsigned channels, unsigned format,
  unsigned target_rate, uint32_t serial, cats_pcm_file_sink sink, void *user)
{
  return cats_pcm_pipe_encode_mix_native_v900(source, input_rate, channels,
         format, target_rate, serial, NULL, 1.0f, sink, user);
}
#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_pcm_pipe_v901.h */
/* dependency provided above: cats_pcm_pipe_v901.h */
/* entry: cats_pcm_pipe_v902.h */
/* dependency provided above: cats_pcm_pipe_v902.h */
/* entry: cats_pcm_preset_v903.h */
/* dependency provided above: cats_pcm_preset_v903.h */
/* entry: cats_pcm_profile_v904.h */
/* dependency provided above: cats_pcm_profile_v904.h */
/* entry: cats_pcm_profile_atomic_v905.h */
/* dependency provided above: cats_pcm_profile_atomic_v905.h */
/* entry: cats_pcm_normalize_v906.h */
/* dependency provided above: cats_pcm_normalize_v906.h */
/* entry: cats_aiff_profile_v914.h */
/* SPDX-License-Identifier: MPL-2.0
 * AIFF / AIFF-C PCM, IEEE float or G.711 file/pipe -> native restricted
 * Opus CELT / Speex CELP -> independently decodable verified Ogg.
 * No libopus, libspeex, libogg or other codec SDK; source is bounded to
 * max_source_bytes and checked in full before publication.
 */
#ifndef CATS_AIFF_PROFILE_V914_H
#define CATS_AIFF_PROFILE_V914_H

/* ---- inlined from cats_aiff_pcm_view_v892.h ---- */
/* dependency provided above: cats_aiff_pcm_view_v892.h */

/* ---- end cats_aiff_pcm_view_v892.h ---- */

/* ---- inlined from cats_ogg_verified_v908.h ---- */
/* dependency provided above: cats_ogg_verified_v908.h */

/* ---- end cats_ogg_verified_v908.h ---- */

#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_audio_auto_v915.h */
/* SPDX-License-Identifier: MPL-2.0
 * SDK-free autodetecting RIFF/RF64/RIFX WAVE and AIFF/AIFF-C PCM input
 * (including pipes). Native restricted CELT/CELP encoders, verified Ogg.
 * Complete input is bounded and preflighted before publishing any bytes.
 * No libopus, libspeex, libogg, libavcodec or external codec dependency.
 */
#ifndef CATS_AUDIO_AUTO_V915_H
#define CATS_AUDIO_AUTO_V915_H

/* ---- inlined from cats_ogg_verified_v908.h ---- */
/* dependency provided above: cats_ogg_verified_v908.h */

/* ---- end cats_ogg_verified_v908.h ---- */

/* ---- inlined from cats_wav_pcm_view_v891.h ---- */
/* dependency provided above: cats_wav_pcm_view_v891.h */

/* ---- end cats_wav_pcm_view_v891.h ---- */

#include <stdio.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_WAV_PCM_STREAM_V909_H_P1
#define CATS_WAV_PCM_STREAM_V909_H_P1
typedef struct cats_wav_stream_info_v909 {
  unsigned rate, channels, format;
  uint64_t data_bytes, frames;
  long data_offset;
} cats_wav_stream_info_v909;
#endif /* CATS_WAV_PCM_STREAM_V909_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_wav_pcm_stream_v909.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_WAV_RF64_V911_H_P1
#define CATS_WAV_RF64_V911_H_P1
static inline uint64_t cats_wav__le64_v911(const uint8_t *p)
{
  return (uint64_t)cats_wav_pcm__u32(p) | ((uint64_t)cats_wav_pcm__u32(p + 4u) << 32);
}

static inline int cats_wav_stream_scan_v911(FILE *source, uint64_t max_bytes,
    cats_wav_stream_info_v909 *info)
{
  static const uint8_t tail[12] = {0, 0, 0x10, 0, 0x80, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
  uint8_t head[12], chunk[8], fmt[40], ds64[28];
  long end, pos, data_at = -1;
  uint64_t data_bytes = 0, ds_data = 0, ds_frames = 0, ds_riff = 0;
  unsigned rf64, have_ds = 0, have_fmt = 0, have_data = 0, fmt_size = 0;
  unsigned tag, channels, rate, bits, block, format = 0;
  cats_wav_stream_info_v909 stage;
  if (!source || !info || !max_bytes || max_bytes > UINT64_C(1073741824) ||
      fseek(source, 0L, SEEK_END) || (end = ftell(source)) < 44L ||
      (uint64_t)end > max_bytes || fseek(source, 0L, SEEK_SET) ||
      fread(head, 1u, sizeof(head), source) != sizeof(head) ||
      memcmp(head + 8, "WAVE", 4u))return -1;
  rf64 = !memcmp(head, "RF64", 4u);
  if (!rf64 && memcmp(head, "RIFF", 4u))return -1;
  if (rf64) {
    if (cats_wav_pcm__u32(head + 4) != UINT32_MAX)return -1;
  } else if ((uint64_t)cats_wav_pcm__u32(head + 4) +8u != (uint64_t)end)return -1;
  pos = 12L;
  while (pos < end) {
    uint32_t raw;
    uint64_t n;
    long payload, next;
    if (end - pos < 8L || fread(chunk, 1u, 8u, source) != 8u)return -1;
    raw = cats_wav_pcm__u32(chunk + 4u);
    payload = pos + 8L;
    n = raw;
    if (!memcmp(chunk, "ds64", 4u)) {
      if (!rf64 || have_ds++ || raw < 28u || raw == UINT32_MAX)return -1;
      if ((uint64_t)raw > (uint64_t)(end - payload) ||
          fread(ds64, 1u, 28u, source) != 28u)return -1;
      ds_riff = cats_wav__le64_v911(ds64);
      ds_data = cats_wav__le64_v911(ds64 + 8);
      ds_frames = cats_wav__le64_v911(ds64 + 16);
      /* A 64-bit table for other oversized chunks is outside this bounded subset. */
      if (cats_wav_pcm__u32(ds64 + 24) != 0u ||
          ds_riff != (uint64_t)end - 8u || !ds_data)return -1;
    } else if (!memcmp(chunk, "data", 4u)) {
      if (have_data++ || !raw || (!have_ds && rf64))return -1;
      if (rf64) {
        if (raw != UINT32_MAX || ds_data > max_bytes)return -1;
        n = ds_data;
      }
      if (!n)return -1;
      data_at = payload;
      data_bytes = n;
    } else if (!memcmp(chunk, "fmt ", 4u)) {
      if (have_fmt++ || raw < 16u || raw == UINT32_MAX)return -1;
      if ((uint64_t)raw > (uint64_t)(end - payload))return -1;
      memset(fmt, 0, sizeof(fmt));
      fmt_size = raw;
      if (fread(fmt, 1u, raw < 40u ? raw : 40u, source) != (raw < 40u ? raw : 40u))return -1;
    } else if (raw == UINT32_MAX)return -1;
    if (n > (uint64_t)(end - payload) || n + (n & 1u) > (uint64_t)(end - payload))return -1;
    next = payload + (long)n + (long)(n & 1u);
    if (next < pos || fseek(source, next, SEEK_SET))return -1;
    pos = next;
  }
  if (pos != end || !have_fmt || !have_data || (rf64 && !have_ds))return -1;
  tag = cats_wav_pcm__u16(fmt);
  channels = cats_wav_pcm__u16(fmt + 2);
  rate = cats_wav_pcm__u32(fmt + 4);
  block = cats_wav_pcm__u16(fmt + 12);
  bits = cats_wav_pcm__u16(fmt + 14);
  if (channels < 1u || channels > 8u || rate < 8000u || rate > 192000u)return -1;
  if (tag == 0xfffeu) {
    if (fmt_size < 40u || cats_wav_pcm__u16(fmt + 16) < 22u ||
        cats_wav_pcm__u16(fmt + 18) != bits || memcmp(fmt + 28, tail, 12u) ||
        fmt[26] > 3u || fmt[27])return -1;
    tag = cats_wav_pcm__u16(fmt + 24);
  }
  if (tag == 1u) {
    if (bits == 8u)format = CATS_PCM_FMT_U8;
    else if (bits == 16u)format = CATS_PCM_FMT_S16LE;
    else if (bits == 24u)format = CATS_PCM_FMT_S24LE;
    else if (bits == 32u)format = CATS_PCM_FMT_S32LE;
  } else if (tag == 3u) {
    if (bits == 32u)format = CATS_PCM_FMT_F32LE;
    else if (bits == 64u)format = CATS_PCM_FMT_F64LE;
  } else if (tag == 6u && bits == 8u)format = CATS_PCM_FMT_G711_ALAW;
  else if (tag == 7u && bits == 8u)format = CATS_PCM_FMT_G711_MULAW;
  if (!format || block != channels * cats_pcm_sample_bytes(format) ||
      cats_wav_pcm__u32(fmt + 8) != (uint64_t)rate * block ||
      data_bytes % block || !data_bytes || data_at < 0 ||
      (rf64 && ds_frames && ds_frames != data_bytes / block))return -1;
  stage.rate = rate;
  stage.channels = channels;
  stage.format = format;
  stage.data_bytes = data_bytes;
  stage.frames = data_bytes / block;
  stage.data_offset = data_at;
  *info = stage;
  return 0;
}


#endif /* CATS_WAV_RF64_V911_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_wav_rf64_v911.h ---- */

#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_WAV_RIFX_V912_H_P1
#define CATS_WAV_RIFX_V912_H_P1


#endif /* CATS_WAV_RIFX_V912_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_wav_rifx_v912.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_WAV_RIFX_EXT_V913_H_P1
#define CATS_WAV_RIFX_EXT_V913_H_P1


#endif /* CATS_WAV_RIFX_EXT_V913_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_wav_rifx_ext_v913.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_AUDIO_WAVE_V915 1u
#define CATS_AUDIO_AIFF_V915 2u

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_audio_au_v916.h */
/* SPDX-License-Identifier: MPL-2.0
 * Sun/NeXT .au/.snd PCM, IEEE float and G.711 (A-law/mu-law) input for the
 * in-tree restricted Opus CELT / Speex CELP encoders. Header-only C99.
 * Validates the complete AU payload before any standard Ogg output appears.
 * No codec SDK is linked. This is a complete, bounded seekable AU parser.
 */
#ifndef CATS_AUDIO_AU_V916_H
#define CATS_AUDIO_AU_V916_H

/* ---- inlined from cats_audio_auto_v915.h ---- */
/* dependency provided above: cats_audio_auto_v915.h */

/* ---- end cats_audio_auto_v915.h ---- */

#ifdef __cplusplus
extern "C" {
#endif
#define CATS_AUDIO_AU_V916 3u


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_standard_prefix_v916.h */
/* SPDX-License-Identifier: MPL-2.0
 * Standards-syntax building blocks for the two unfinished native encoders.
 * Each generated prefix is bit-accurate and checked by an independent
 * in-tree parser. They are NOT complete JPEG XL images or AV1 frames.
 */
#ifndef CATS_STANDARD_PREFIX_V916_H
#define CATS_STANDARD_PREFIX_V916_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_JXL_PREDICTORS_NATIVE_H_P1
#define CATS_NATIVE_JXL_PREDICTORS_NATIVE_H_P1

enum {CATS_JXL_PRED_ZERO = 0, CATS_JXL_PRED_WEST = 1,
      CATS_JXL_PRED_NORTH = 2, CATS_JXL_PRED_AVERAGE = 3,
      CATS_JXL_PRED_GRADIENT = 4
     };
#endif /* CATS_NATIVE_JXL_PREDICTORS_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_JXL_SIZE_HEADER_NATIVE_H_P1
#define CATS_NATIVE_JXL_SIZE_HEADER_NATIVE_H_P1


#endif /* CATS_NATIVE_JXL_SIZE_HEADER_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_jxl_bitdepth_native.h ---- */
/* dependency provided above: cats_native_jxl_bitdepth_native.h */

/* ---- end cats_native_jxl_bitdepth_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_JXL_INTRINSIC_SIZE_NATIVE_H_P1
#define CATS_NATIVE_JXL_INTRINSIC_SIZE_NATIVE_H_P1


#endif /* CATS_NATIVE_JXL_INTRINSIC_SIZE_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- inlined from cats_native_jxl_intrinsic_size_native.h ---- */
/* dependency provided above: cats_native_jxl_intrinsic_size_native.h */

/* ---- end cats_native_jxl_intrinsic_size_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_JXL_METADATA_WRITE_NATIVE_H_P1
#define CATS_NATIVE_JXL_METADATA_WRITE_NATIVE_H_P1


#endif /* CATS_NATIVE_JXL_METADATA_WRITE_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_Y4M_PLANE_ROI_NATIVE_H_P1
#define CATS_NATIVE_Y4M_PLANE_ROI_NATIVE_H_P1

#endif /* CATS_NATIVE_Y4M_PLANE_ROI_NATIVE_H_P1 */

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_y4m_plane_roi_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#include <stdint.h>
#include <stddef.h>

#ifndef CATS_NATIVE_NATIVE_BUFFER_RANGES_V878_H_P1
#define CATS_NATIVE_NATIVE_BUFFER_RANGES_V878_H_P1
static inline int cats_native_native_ranges_overlap_v878(const void *a, size_t an,
    const void *b, size_t bn)
{
  uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;
  if (!an || !bn)return 0;
  return x <= y ? (y - x < an) : (x - y < bn);
}
#endif /* CATS_NATIVE_NATIVE_BUFFER_RANGES_V878_H_P1 */

/* ---- end cats_native_native_buffer_ranges_v878.h ---- */

#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_AV1_H
#define CATS_NATIVE_AV1_H
#endif
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#ifndef CATS_NATIVE_AV1_H_P1
#define CATS_NATIVE_AV1_H_P1

/* ---- inlined from cats_native_native_buffer_ranges_v878.h ---- */
/* dependency provided above: cats_native_native_buffer_ranges_v878.h */

/* ---- end cats_native_native_buffer_ranges_v878.h ---- */

typedef struct {
  unsigned type, spatial_id, temporal_id, has_size, extension_flag;
  const uint8_t *payload;
  size_t payload_size, obu_bytes;
} cats_native_av1_obu;

static inline int cats_native_av1_parse_obu(const uint8_t *p, size_t n, cats_native_av1_obu *h)
{
  size_t at = 1, sz = 0;
  unsigned i;
  if (!p || !h || n < 1 || (p[0] & 0x81))return -1;
  h->type = (p[0] >> 3) & 15;
  h->has_size = (p[0] >> 1) & 1;
  h->extension_flag = (p[0] >> 2) & 1;
  h->spatial_id = h->temporal_id = 0;
  if (p[0] & 4) {
    if (n < 2 || (p[1] & 7))return -1;
    h->temporal_id = p[1] >> 5;
    h->spatial_id = (p[1] >> 3) & 3;
    at++;
  }
  if (h->has_size) {
    for (i = 0; i < 8; i++) {
      uint8_t c;
      if (at >= n)return -1;
      c = p[at++];
      if (7 * i >= sizeof(size_t) * 8) {
        if (c & 127)return -1;
      } else {
        if ((size_t)(c & 127) > SIZE_MAX >> (7 * i))return -1;
        sz |= (size_t)(c & 127) << (7 * i);
      }
      if (!(c & 128))break;
    }
    if (i == 8 || sz > n - at)return -1;
  } else sz = n - at;
  h->payload = p + at;
  h->payload_size = sz;
  h->obu_bytes = at + sz;
  return h->type ? 0 : -1;
}
#endif /* CATS_NATIVE_AV1_H_P1 */

#ifndef CATS_NATIVE_AV1_H_P3
#define CATS_NATIVE_AV1_H_P3


#endif /* CATS_NATIVE_AV1_H_P3 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_COEFF_ENTROPY_H_P1
#define CATS_NATIVE_AV1_COEFF_ENTROPY_H_P1

enum {
  CATS_NATIVE_AV1_COEFF_SKIP = 0, CATS_NATIVE_AV1_COEFF_EOB16, CATS_NATIVE_AV1_COEFF_EOB32,
  CATS_NATIVE_AV1_COEFF_EOB64, CATS_NATIVE_AV1_COEFF_EOB128, CATS_NATIVE_AV1_COEFF_EOB256,
  CATS_NATIVE_AV1_COEFF_EOB512, CATS_NATIVE_AV1_COEFF_EOB1024, CATS_NATIVE_AV1_COEFF_EOB_EXTRA,
  CATS_NATIVE_AV1_COEFF_BASE_EOB, CATS_NATIVE_AV1_COEFF_BASE, CATS_NATIVE_AV1_COEFF_BR,
  CATS_NATIVE_AV1_COEFF_DC_SIGN
};
#endif /* CATS_NATIVE_AV1_COEFF_ENTROPY_H_P1 */

#ifdef __cplusplus
}
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_COMPOUND_H_P1
#define CATS_NATIVE_AV1_COMPOUND_H_P1

enum {
  CATS_NATIVE_AV1_COMPOUND_AVERAGE = 0,
  CATS_NATIVE_AV1_COMPOUND_DISTANCE = 1,
  CATS_NATIVE_AV1_COMPOUND_MASK = 2
};
#endif /* CATS_NATIVE_AV1_COMPOUND_H_P1 */

#ifdef __cplusplus
}
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_INTERINTRA_H_P1
#define CATS_NATIVE_AV1_INTERINTRA_H_P1

enum { CATS_NATIVE_AV1_II_DC = 0, CATS_NATIVE_AV1_II_V = 1, CATS_NATIVE_AV1_II_H = 2, CATS_NATIVE_AV1_II_SMOOTH = 3 };
#endif /* CATS_NATIVE_AV1_INTERINTRA_H_P1 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_AV1_ANNEXB_H
#define CATS_NATIVE_AV1_ANNEXB_H
#endif

/* ---- inlined from cats_av1.h ---- */
/* recursive dependency already active: cats_av1.h */

/* ---- end cats_av1.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_ANNEXB_H_P2
#define CATS_NATIVE_AV1_ANNEXB_H_P2

#define CATS_AV1_ANNEXB_TYPES_READY_V853 1
#endif /* CATS_NATIVE_AV1_ANNEXB_H_P2 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_AV1_IVF_INDEX_H
#define CATS_NATIVE_AV1_IVF_INDEX_H
#endif

/* ---- inlined from cats_av1.h ---- */
/* recursive dependency already active: cats_av1.h */

/* ---- end cats_av1.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_IVF_INDEX_H_P2
#define CATS_NATIVE_AV1_IVF_INDEX_H_P2

#define CATS_AV1_IVF_INDEX_READY_V869 1
#endif /* CATS_NATIVE_AV1_IVF_INDEX_H_P2 */
#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_AV1_IVF_MUX_H
#define CATS_NATIVE_AV1_IVF_MUX_H
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

/* ---- inlined from cats_av1.h ---- */
/* recursive dependency already active: cats_av1.h */

/* ---- end cats_av1.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_REPEAT_ENCODE_H_P1
#define CATS_NATIVE_AV1_REPEAT_ENCODE_H_P1

enum {CATS_NATIVE_AV1_REPEAT_OK = 0, CATS_NATIVE_AV1_REPEAT_INVALID = -1,
      CATS_NATIVE_AV1_REPEAT_UNSUPPORTED = -2, CATS_NATIVE_AV1_REPEAT_MEMORY = -3
     };
#endif /* CATS_NATIVE_AV1_REPEAT_ENCODE_H_P1 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_AV1_UNIFIED_H_P3
#define CATS_AV1_UNIFIED_H_P3

#define CATS_AV1_IVF_STREAM_DECLARED_V827 1
#endif /* CATS_AV1_UNIFIED_H_P3 */

#ifndef CATS_NATIVE_AV1_INTRA_FRAME_NATIVE_H
#define CATS_NATIVE_AV1_INTRA_FRAME_NATIVE_H
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
/* v751: validated IVF -> compressed AV1 OBU frame views (no pixel decoding).
 * cats_av1.h is recursively included by merged historical sections; only
 * expose the demux helper after the IVF index/mux declarations exist. */
#if defined(CATS_NATIVE_AV1_IVF_INDEX_H) && defined(CATS_NATIVE_AV1_IVF_MUX_H)

#ifndef CATS_NATIVE_AV1_IVF_DEMUX_NATIVE_H
#define CATS_NATIVE_AV1_IVF_DEMUX_NATIVE_H
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_av1_ivf_demux_native.h ---- */

#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_SEQUENCE_HEADER_NATIVE_H_P2
#define CATS_NATIVE_AV1_SEQUENCE_HEADER_NATIVE_H_P2


#endif /* CATS_NATIVE_AV1_SEQUENCE_HEADER_NATIVE_H_P2 */

#ifdef __cplusplus
}
#endif

#ifndef CATS_NATIVE_AV1_ANNEXB_NATIVE_H
#define CATS_NATIVE_AV1_ANNEXB_NATIVE_H
#endif
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

#ifndef CATS_AV1_STRICT_OBU_V821
#define CATS_AV1_STRICT_OBU_V821
#endif

/* ---- inlined from cats_native_av1_sequence_header_native.h ---- */
/* dependency provided above: cats_native_av1_sequence_header_native.h */

/* ---- end cats_native_av1_sequence_header_native.h ---- */

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CATS_NATIVE_AV1_COLOR_SEQUENCE_V873_H_P1
#define CATS_NATIVE_AV1_COLOR_SEQUENCE_V873_H_P1


#endif /* CATS_NATIVE_AV1_COLOR_SEQUENCE_V873_H_P1 */

#ifdef __cplusplus
}
#endif

/* v885: native av1C codec configuration from verified standard AV1 OBUs. */
#if defined(CATS_AV1_IVF_INDEX_READY_V869)

#ifndef CATS_NATIVE_AV1_CODEC_CONFIG_V885_H
#define CATS_NATIVE_AV1_CODEC_CONFIG_V885_H
#endif
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_av1_codec_config_v885.h ---- */

#endif

/* ---- end cats_native_av1_yuv_stage_v889.h ---- */

/* v890: standards-compliant AV1 OBU -> MP4 mux (no codec SDK).
 * Accepts already-compressed frames; NOT a raw-pixel AV1 encoder. */
#if defined(CATS_NATIVE_AV1_CODEC_CONFIG_V885_H)

#ifndef CATS_NATIVE_AV1_MP4_MUX_V890_H
#define CATS_NATIVE_AV1_MP4_MUX_V890_H
#endif
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif

/* ---- end cats_native_av1_mp4_mux_v890.h ---- */

#endif

/* ---- end cats_av1.h ---- */

#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_audio_pcm_memory_v917.h */
/* dependency provided above: cats_audio_pcm_memory_v917.h */
/* entry: cats_audio_planar_f32_v918.h */
/* SPDX-License-Identifier: MPL-2.0
 * v918: planar float PCM samples -> standard Ogg Opus / Ogg Speex via
 * existing SDK-free in-tree CELT/CELP encoders. All samples preflighted.
 * Linear PCM float samples are clipped to [-1,1] and converted to S16LE.
 */
#ifndef CATS_AUDIO_PLANAR_F32_V918_H
#define CATS_AUDIO_PLANAR_F32_V918_H

/* ---- inlined from cats_audio_pcm_memory_v917.h ---- */
/* dependency provided above: cats_audio_pcm_memory_v917.h */

/* ---- end cats_audio_pcm_memory_v917.h ---- */

#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_audio_planar_f64_v919.h */
/* SPDX-License-Identifier: MPL-2.0
 * SDK-free float64 planar PCM -> standard Ogg Opus (CELT subset) / Speex
 * (CELP subset). Full preflight before handing frames to the native encoder.
 * This is an actual Ogg encoder, not a custom audio payload.
 */
#ifndef CATS_AUDIO_PLANAR_F64_V919_H
#define CATS_AUDIO_PLANAR_F64_V919_H

/* ---- inlined from cats_audio_pcm_memory_v917.h ---- */
/* dependency provided above: cats_audio_pcm_memory_v917.h */

/* ---- end cats_audio_pcm_memory_v917.h ---- */

#include <math.h>
#include <stdlib.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_audio_strided_pcm_v920.h */
/* SPDX-License-Identifier: MPL-2.0
 * v920: arbitrary frame-pitch interleaved PCM memory into the actual SDK-free
 * restricted CELT/Speex CELP encoders, producing verified Ogg pages.
 * Includes integer and IEEE-754 endian formats as defined in cats_pcm_samples.h.
 */
#ifndef CATS_AUDIO_STRIDED_PCM_V920_H
#define CATS_AUDIO_STRIDED_PCM_V920_H

/* ---- inlined from cats_audio_pcm_memory_v917.h ---- */
/* dependency provided above: cats_audio_pcm_memory_v917.h */

/* ---- end cats_audio_pcm_memory_v917.h ---- */

#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_audio_planar_s16_v921.h */
/* SPDX-License-Identifier: MPL-2.0
 * v921: strided planar host-endian signed 16-bit PCM -> independently
 * verified native Ogg Opus (restricted CELT) or Ogg Speex (restricted CELP).
 * The byte counts in available_samples[] are element counts, not bytes.
 * No external codec SDK. Failure before sink publication is transactional.
 */
#ifndef CATS_AUDIO_PLANAR_S16_V921_H
#define CATS_AUDIO_PLANAR_S16_V921_H

/* ---- inlined from cats_audio_pcm_memory_v917.h ---- */
/* dependency provided above: cats_audio_pcm_memory_v917.h */

/* ---- end cats_audio_pcm_memory_v917.h ---- */

#include <stdlib.h>
#include <stdint.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* entry: cats_audio_planar_s32_v922.h */
/* SPDX-License-Identifier: MPL-2.0
 * Planar host-endian signed-32 PCM -> native restricted Opus CELT/Speex CELP.
 * No SDK; entire input is checked before the Ogg verification/publish sink.
 */
#ifndef CATS_AUDIO_PLANAR_S32_V922_H
#define CATS_AUDIO_PLANAR_S32_V922_H

/* ---- inlined from cats_audio_pcm_memory_v917.h ---- */
/* dependency provided above: cats_audio_pcm_memory_v917.h */

/* ---- end cats_audio_pcm_memory_v917.h ---- */

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif

/* v963: genuine native CELT streaming from packed signed 24-bit LE PCM.
 * Arbitrary frame padding; bounded stack conversion (<=128 frames), no SDK.
 * Preflight entire span before emitting data.  Stream uses f32 mode (s16=0).
 * Sink failures after a successful preflight are not transactional. */
#ifndef CATS_OPUS_S24LE_STREAM_V963
#define CATS_OPUS_S24LE_STREAM_V963
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_S24LE_STREAM_V963 */

/* v964: any-rate planar/interleaved PCM -> genuine restricted CELT Ogg Opus.
 * 8..192 kHz input, all cats_pcm_bytes_source_v936 PCM formats and up to
 * eight channels.  A 32-tap windowed sinc low-pass filters before the native
 * 48 kHz CELT path; it is intentionally not reference libopus SILK/Hybrid.
 * Constant-size workspace, read-only input and validation BEFORE any output.
 * A sink failure may leave partial output. */
#ifndef CATS_OPUS_SINC_PCM_V964
#define CATS_OPUS_SINC_PCM_V964
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_SINC_PCM_V964 */

/* v965: actual SDK-free CELT average-rate control for 8..192kHz PCM.
 * Unlike packet padding, the target affects CELT frame bit allocations.
 * Exact output-byte cap is enforced by a deterministic count-only dry run.
 * This is restricted CELT (not full SILK/Hybrid Opus). Input must not change
 * between the two passes; a failing client sink can still leave partial data. */
#ifndef CATS_OPUS_PCM_ABR_SINC_V965
#define CATS_OPUS_PCM_ABR_SINC_V965
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PCM_ABR_SINC_V965 */

/* v966: native ABR schedule for each 20-ms PCM frame, not page padding.
 * Supports the standard C99 PCM source (planar/interleaved, S16/S24/F32).
 * Output remains restricted CELT, NOT the complete Opus SILK/Hybrid encoder.
 * The input PCM and target array must remain unchanged during two-pass encode. */
#ifndef CATS_OPUS_PCM_RATE_SCHEDULE_V966
#define CATS_OPUS_PCM_RATE_SCHEDULE_V966
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PCM_RATE_SCHEDULE_V966 */

/* v967: actual restricted CELT content-dependent transient rate allocation.
 * This is not a complete SILK/Hybrid codec.  The per-frame spectral/energy
 * decision changes the real coded CELT bit budget, not merely Ogg padding.
 * Requires a 48 kHz PCM bytes view; sink publication is two-pass bounded. */
#ifndef CATS_OPUS_TRANSIENT_SCHEDULE_V967
#define CATS_OPUS_TRANSIENT_SCHEDULE_V967
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_TRANSIENT_SCHEDULE_V967 */

/* v968: genuine CELT packet budget allocation, with one 20ms lookahead.
 * The rate schedule influences coded CELT payload bytes, not Ogg padding.
 * Requires 48 kHz PCM, 1..8 channels. This is not SILK/Hybrid support.
 * Output is two-pass bounded and is not published on validation failure. */
#ifndef CATS_OPUS_LOOKAHEAD_V968
#define CATS_OPUS_LOOKAHEAD_V968
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_LOOKAHEAD_V968 */

/* v969: native Opus CELT adaptive three-tier PCM scheduler.
 * Uses both per-frame RMS and average adjacent-sample difference to assign
 * low/nominal/attack *actual coded bitrate* before bounded Ogg publication.
 * 48 kHz input; this does NOT implement generic SILK/Hybrid encoding. */
#ifndef CATS_OPUS_SPECTRAL_TIERS_V969
#define CATS_OPUS_SPECTRAL_TIERS_V969
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_SPECTRAL_TIERS_V969 */

/* v970: native Opus CELT PCM adaptive bitrate schedule with bounded
 * *coded packet* transitions. Increases are allowed one tier per frame;
 * a short release-hold avoids chattering at level boundaries. Neither
 * a SILK/Hybrid encoder nor psychoacoustic transparent rate control. */
#ifndef CATS_OPUS_RATE_SMOOTH_V970
#define CATS_OPUS_RATE_SMOOTH_V970
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_RATE_SMOOTH_V970 */

/* v971: actual 44.1/96k/etc PCM -> standard Ogg Opus, dynamically
 * selected CELT packet rate with high-quality bounded 96-tap resampling.
 * Restricted CELT remains distinct from SILK/Hybrid Opus.
 * Two-pass output capacity check; stable/repeatable source required. */
#ifndef CATS_OPUS_RESAMPLED_VBR_V971
#define CATS_OPUS_RESAMPLED_VBR_V971
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_RESAMPLED_VBR_V971 */

/* v972: endian-independent signed integer PCM front-end to REAL Ogg Opus.
 * Allows s16/s24/s32 interleaved big- or little-endian PCM to flow through
 * the existing high-quality resampler and native CELT rate-control encoder.
 * Maximum input is bounded to avoid unbounded temporary allocations. */
#ifndef CATS_OPUS_PCM_ENDIAN_V972
#define CATS_OPUS_PCM_ENDIAN_V972
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PCM_ENDIAN_V972 */

/* v973: public zero-copy PCM front end; accepts all native PCM formats,
 * planar/interleaved layouts, 1..8 channels and both byte orders.
 * Output is real Ogg Opus using the existing native CELT encoder. */
#ifndef CATS_OPUS_PCM_GENERAL_V973
#define CATS_OPUS_PCM_GENERAL_V973
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PCM_GENERAL_V973 */

/* v974: configurable native CELT/Opus PCM encoder. Standard Ogg output.
 * This is NOT the full SILK/Hybrid encoder; the profile and packet bounds
 * must be supported by cats_opus_pcm_stream_enable_target_bitrate. */
#ifndef CATS_OPUS_PCM_CONFIGURABLE_V974
#define CATS_OPUS_PCM_CONFIGURABLE_V974
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PCM_CONFIGURABLE_V974 */

/* v975: strict, preflighted general-PCM configuration (standard Ogg Opus).
 * The restricted native CELT encoder remains distinct from SILK/Hybrid. */
#ifndef CATS_OPUS_CONFIG_CHECK_V975
#define CATS_OPUS_CONFIG_CHECK_V975
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_CONFIG_CHECK_V975 */

/* v976: transactional in-memory STANDARD Ogg Opus from general PCM.
 * The existing native CELT-only encoder is run once to count and once to
 * encode. A too-small destination is never modified. Input must remain
 * stable for both passes. SILK/Hybrid are still not implemented. */
#ifndef CATS_OPUS_MEMORY_V976
#define CATS_OPUS_MEMORY_V976
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_MEMORY_V976 */

/* v977: easy native standard Ogg Opus from arbitrary validated PCM.
 * This invokes the restricted CELT path, NOT the unimplemented SILK/Hybrid
 * encoder. Caller supplies a nominal VBR target; source stays stable across
 * the size and encode passes. No external codec SDK. */
#ifndef CATS_OPUS_CELT_TARGET_V977
#define CATS_OPUS_CELT_TARGET_V977
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_CELT_TARGET_V977 */

/* v978: zero-copy interleaved S16 PCM to interoperable Ogg Opus.
 * 8..192 kHz, 1..8 channels, LE/BE, restricted CELT only.
 * Caller-owned PCM stays alive for both transactional encoding passes. */
#ifndef CATS_OPUS_S16_MEMORY_V978
#define CATS_OPUS_S16_MEMORY_V978
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_S16_MEMORY_V978 */

/* v979: zero-interleave-copy planar IEEE-float PCM to native CELT Ogg Opus.
 * The input is borrowed in-place on both encoding passes. No libopus SDK. */
#ifndef CATS_OPUS_PLANAR_F32_V979
#define CATS_OPUS_PLANAR_F32_V979
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PLANAR_F32_V979 */

/* v980: zero-copy planar S16 PCM -> standard Ogg Opus restricted CELT.
 * Both LE and BE byte planes are accepted; no whole-audio interleaving.
 * Capacity query and short-buffer paths preserve destination bytes. */
#ifndef CATS_OPUS_PLANAR_S16_V980
#define CATS_OPUS_PLANAR_S16_V980
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PLANAR_S16_V980 */

/* v981: one zero-copy entry for all supported planar PCM sample formats.
 * Supports padded per-plane frame strides. This is restricted native CELT,
 * not full SILK/Hybrid Opus. Two-pass v977 output publication is atomic. */
#ifndef CATS_OPUS_PLANAR_GENERIC_V981
#define CATS_OPUS_PLANAR_GENERIC_V981
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PLANAR_GENERIC_V981 */

/* v982: arbitrary-stride interleaved integer/float PCM -> real native CELT
 * Ogg Opus.  No intermediate interleave buffer; the caller's source remains
 * immutable across the two output-sizing and publication passes.
 * Restricted CELT, not a complete SILK/Hybrid Opus encoder. */
#ifndef CATS_OPUS_INTERLEAVED_GENERIC_V982
#define CATS_OPUS_INTERLEAVED_GENERIC_V982
#ifdef __cplusplus
extern "C" {
#endif

#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_INTERLEAVED_GENERIC_V982 */

/* v983: canonical PCM -> standard Ogg Opus convenience surface.
 * The native encoder implements a CELT subset; SILK/Hybrid are not claimed.
 * The PCM view allows packed/planar U8/S16/S24/S24-in-32/S32/F32/F64 in LE/BE and
 * arbitrary strides without an interleaving copy. Output is transactional. */
#ifndef CATS_OPUS_CANONICAL_ENCODE_V983
#define CATS_OPUS_CANONICAL_ENCODE_V983
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif

/* v1403/v1406: native SILK-only PCM encoder, original packet/quantizer logic.
 * Uses the existing RFC 6716 SILK numeric tables, range coder and synthesis.
 * No external codec calls. Opt-in voiced five-tap LTP and unvoiced LPC.
 * No FEC, DTX or Hybrid. Constant pitch contour.
 * Input at the SILK clock (8/12/16 kHz), 10/20/40/60ms mono/stereo. */
#ifndef CATS_OPUS_SILK_ENCODER_V1403
#define CATS_OPUS_SILK_ENCODER_V1403
#include <math.h>
#include <stdlib.h>
#ifdef __cplusplus
extern "C" {
#endif


/* Bounded live SILK with LBRR, native-rate PCM, 48kHz granule clock. */
#define CATS_OPUS_SILK_LIVE_WINDOW_V1626 256u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_SILK_ENCODER_V1403 */

/* v1428: native Opus hybrid mono / dual stereo, RFC 6716 configurations 12..15.
 * Original implementation (MPL-2.0); reuses the existing SILK and CELT primitives.
 * One shared range coder, actual wideband LPC/pulses and upper-band MDCT/PVQ.
 * No mode switching, redundancy, FEC or transient short blocks in this profile. */
#ifndef CATS_OPUS_HYBRID_V1428
#define CATS_OPUS_HYBRID_V1428
#ifdef __cplusplus
extern "C" {
#endif
 


/* Encode the inverse of the long-block recursive mono CELT partition.
 * All TF changes disabled (long block); spreading disabled, real PVQ shape.
 * theta uses the normative triangular CDF; each child gets its actual budget. */
/* v1624: inverse of CELT synthesis spreading (RFC 6716, 4.3.4.3).
 * Reverse the ordered plane rotations, not just the coefficient signs. */
static inline void cats_opus_celt_unrotate_v1624(float*x, unsigned n, unsigned step, float c, float sn)
{
  if (n <= step)return;
  for (unsigned i = 0; i + 2u * step < n; i++) {
    float a = x[i], b = x[i + step];
    x[i] = c * a + sn * b;
    x[i + step] = c * b - sn * a;
  }
  for (unsigned i = n - step; i-->0;) {
    float a = x[i], b = x[i + step];
    x[i] = c * a + sn * b;
    x[i + step] = c * b - sn * a;
  }
}
static inline int cats_opus_celt_unspread_v1624(float*x, unsigned n, unsigned blocks, unsigned k, unsigned spread)
{
  static const unsigned factor[3] = {15, 10, 5};
  if (!x || !n || n > CATS_NATIVE_OPUS_CELT_PVQ_MAX_N || !blocks || n % blocks || spread > 3)return -1;
  if (!spread || k >= ((n + 1u) / 2u))return 0;
  float g = (float)n / ((float)n + factor[spread - 1] * (float)k), angle = .7853981633974483096f * g * g;
  float c = cosf(angle), sn = cosf(1.5707963267948966192f-angle);
  unsigned stride = 0;
  if (n >= 8u * blocks) {
    stride = 1;
    while ((stride * stride + stride) * blocks + (blocks >> 2) < n)stride++;
  }
  for (unsigned b = 0; b < blocks; b++) {
    float*v = x + b * (n / blocks);
    cats_opus_celt_unrotate_v1624(v, n / blocks, 1, c, sn);
    if (stride)cats_opus_celt_unrotate_v1624(v, n / blocks, stride, sn, c);
  }
  return 0;
}
static inline int cats_opus_celt_partition_v1624(cats_native_opus_range_encoder*e, const float*x, unsigned n, unsigned band, int b, int lm, unsigned blocks, int*remain, size_t*pulses, size_t*splits, unsigned spread)
{
  int q, rate;
  if (lm != -1 && n > 2 && !(n & 1)) {
    unsigned maxq = cats_native_opus_celt_max_pseudo(n);
    int maxbits = cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses((int)maxq));
    if (maxbits >= 0 && b > maxbits + 11) {
      static const int exp2tab[8] = {16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048};
      unsigned half = n / 2, theta = 0;
      int pulse_cap = cats_native_opus_celt_log2_frac((unsigned)(cats_native_opus_celt_ebands[band + 1] - cats_native_opus_celt_ebands[band]), 3) + (lm - 1) * 8;
      int offset = pulse_cap / 2 - 4, n2 = 2 * (int)half - 1, qb = (b + n2 * offset) / n2, qn, delta, mb, sb, rebalance, qa;
      unsigned tell = cats_opus_celt_encoder_tell_frac(e);
      double a = 0, d = 0;
      qb = cats_native_opus_celt_min_i(qb, b - pulse_cap - 32);
      qb = cats_native_opus_celt_min_i(qb, 64);
      if (qb < 4)qn = 1;
      else {
        int v = exp2tab[qb & 7] >> (14 - (qb >> 3));
        qn = ((v + 1) >> 1) << 1;
      }
      if (qn != 1) {
        for (unsigned i = 0; i < half; i++) {
          a += (double)x[i] * x[i];
          d += (double)x[i + half] * x[i + half];
        }
        unsigned t = (unsigned)floor(.5 + qn * atan2(sqrt(d), sqrt(a)) * (2.0 / 3.14159265358979323846));
        if (t > (unsigned)qn)t = (unsigned)qn;
        unsigned h = (unsigned)qn / 2, ft = (h + 1) * (h + 1), fl, fs;
        if (t <= h) {
          fl = t * (t + 1) / 2;
          fs = t + 1;
        } else {
          unsigned v = (unsigned)qn + 1 - t;
          fl = ft - v * (v + 1) / 2;
          fs = v;
        }
        if (blocks > 1) {
          if (cats_native_opus_range_encode_uint(e, t, (unsigned)qn + 1u))return -1;
        } else if (cats_native_opus_range_encode(e, fl, fl + fs, ft))return -1;
        theta = t * 16384 / (unsigned)qn;
      }
      qa = (int)cats_opus_celt_encoder_tell_frac(e) - (int)tell;
      b -= qa;
      *remain -= qa;
      if (theta == 0)delta = -16384;
      else if (theta == 16384)delta = 16384;
      else {
        int mid = cats_native_opus_celt_mono_bitcos((int)theta), side = cats_native_opus_celt_mono_bitcos(16384 - (int)theta);
        delta = cats_native_opus_celt_mono_fracmul16(((int)half - 1) * 128, cats_native_opus_celt_mono_logtan(side, mid));
      }
      /* Time partitions use the standard masking adjustment, with child LM. */
      if (blocks > 1 && theta > 0 && theta < 16384) {
        if (theta > 8192) {
          int den = 1 << (5 - lm);
          int qd = delta >= 0 ? delta / den : -((-delta + den - 1) / den);
          delta -= qd;
        } else delta = cats_native_opus_celt_min_i(0, delta + ((int)half * 8 >> (6 - lm)));
      }
      mb = cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(b, (b - delta) / 2));
      sb = b - mb;
      rebalance = *remain;
      (*splits)++;
      if (mb >= sb) {
        if (cats_opus_celt_partition_v1624(e, x, half, band, mb, lm - 1, (blocks + 1u) / 2u, remain, pulses, splits, spread))return -1;
        rebalance = mb - (rebalance - *remain);
        if (rebalance > 24 && theta != 0)sb += rebalance - 24;
        return cats_opus_celt_partition_v1624(e, x + half, half, band, sb, lm - 1, (blocks + 1u) / 2u, remain, pulses, splits, spread);
      }
      if (cats_opus_celt_partition_v1624(e, x + half, half, band, sb, lm - 1, (blocks + 1u) / 2u, remain, pulses, splits, spread))return -1;
      rebalance = sb - (rebalance - *remain);
      if (rebalance > 24 && theta != 16384)mb += rebalance - 24;
      return cats_opus_celt_partition_v1624(e, x, half, band, mb, lm - 1, (blocks + 1u) / 2u, remain, pulses, splits, spread);
    }
  }
  if (n == 1) {
    if (*remain >= 8) {
      *remain -= 8;
      return cats_native_opus_range_encode_bits(e, x[0] < 0, 1);
    }
    return 0;
  }
  q = cats_native_opus_celt_rate_to_index(n, b);
  rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
  *remain -= rate;
  while (q > 0 && *remain < 0) {
    *remain += rate;
    --q;
    rate = q ? cats_native_opus_celt_pvq_rate(n, cats_native_opus_celt_get_pulses(q)) : 0;
    *remain -= rate;
  }
  if (q) {
    unsigned k = cats_native_opus_celt_get_pulses(q);
    int16_t y[176];
    if (n > 176 || k > CATS_OPUS_PVQ_MAX_K)return -1;
    float rotated[176];
    const float*shape = x;
    if (spread && 2u * k < n) {
      memcpy(rotated, x, n * sizeof(float));
      if (cats_opus_celt_unspread_v1624(rotated, n, blocks, k, spread))return -1;
      shape = rotated;
    }
    if (cats_opus_pvq_quantize_rd(shape, n, k, y) || cats_opus_pvq_encode(e, y, n, k))return -1;
    *pulses += k;
  }
  return 0;
}


/* The legacy CELT 2.5ms allocator is also inlined in older aggregate
 * headers. Give the generalized hybrid allocator its own name so that
 * either header inclusion order selects the same new implementation. */
static inline int cats_opus_celt_allocate_v1624(cats_native_opus_range_encoder *e, unsigned start, unsigned end,
    const int offsets[21], const int caps[21], int alloc_trim, int total,
    unsigned channels, unsigned lm, cats_native_opus_celt_allocation *a, unsigned intensity_limit, unsigned dual, unsigned keep_end)
{
  int bits1[21] = {0}, bits2[21] = {0}, thresh[21] = {0}, trim[21] = {0}, bits[21] = {0};
  int c = (int)channels, lmi = (int)lm, lo, hi, psum, mid, done, skip_rsv, intensity_rsv = 0, dual_rsv = 0;
  int skip_start = (int)start, alloc_floor, stereo, logm, balance = 0;
  int j, k, left, span, percoeff, rem, bandbits, excess, den, n, nclogn, offset, eb, extra_fine, extra_bits;
  unsigned coded;
  if (!e || !offsets || !caps || !a || start >= end || end > 21 || (channels != 1 && channels != 2) || lm > 3 ||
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
    /* Signed allocation tilt uses floor, not C truncation toward zero. */
    {
      int tilt = c * w * (alloc_trim - 5 - lmi) * ((int)end - j - 1) * (1 << (lmi + 3));
      trim[j] = tilt >= 0 ? tilt / 64 : -((-tilt + 63) / 64);
    }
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
      unsigned keep = (unsigned)j < keep_end;
      if (cats_native_opus_range_encode_bit_logp(e, keep, 1u))return -1;
      if (keep)break;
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
  a->intensity = intensity_rsv ? (intensity_limit < coded ? intensity_limit : coded) : 0;
  if (a->intensity < start && intensity_rsv)a->intensity = start;
  if (intensity_rsv && cats_native_opus_range_encode_uint(e, a->intensity - start, coded + 1 - start))return -1;
  if (a->intensity <= start) {
    total += dual_rsv;
    dual_rsv = 0;
  }
  a->dual_stereo = dual_rsv ? (int)dual : 0;
  if (dual_rsv && cats_native_opus_range_encode_bit_logp(e, dual, 1))return -1;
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


/* Finish a shared arithmetic/raw-bit packet. The final partially occupied
 * raw byte may share the unused low bits of the last arithmetic byte. */
static inline int cats_hybrid1428_finish(cats_native_opus_range_encoder*e)
{
  if (!e || e->error || cats_opus_celt_encoder_tell(e) > e->size * 8)return -1;
  int n = 32 - (int)cats_native_opus_range_ilog(e->rng), used = e->nend_bits;
  uint32_t mask = UINT32_C(0x7fffffff) >> n, end = (e->low + mask) & ~mask, w = e->end_window;
  if ((end | mask) >= e->low + e->rng) {
    ++n;
    mask >>= 1;
    end = (e->low + mask) & ~mask;
  }
  while (n > 0) {
    cats_native_opus_range_carry(e, end >> 23);
    end = (end << 8)&UINT32_C(0x7fffffff);
    n -= 8;
  }
  if (e->rem >= 0 || e->ext)cats_native_opus_range_carry(e, 0);
  while (used >= 8) {
    if (e->offs + e->end_offs >= e->size)return -1;
    e->buf[e->size - 1 - e->end_offs++] = (uint8_t)w;
    w >>= 8;
    used -= 8;
  }
  if (e->error || e->offs + e->end_offs > e->size)return -1;
  if (used) {
    if (e->end_offs >= e->size || (e->offs + e->end_offs == e->size && used > -n))return -1;
    e->buf[e->size - 1 - e->end_offs] |= (uint8_t)w;
  }
  return 0;
}


#ifdef __cplusplus
}
#endif
#endif

/* v1505: native Hybrid packet plans and offline average-rate Ogg encoding.
 * SPDX-License-Identifier: MPL-2.0. No external codec runtime. */
#ifndef CATS_OPUS_HYBRID_RATE_V1505
#define CATS_OPUS_HYBRID_RATE_V1505
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_HYBRID_RATE_V1505 */

/* v1613: incremental native Hybrid Opus, fixed packet duration, bounded
 * packet/window payload, sample-exact stream length metadata. No I/O or
 * allocation. State is caller-owned; do not mutate fields or alias buffers.
 * SPDX-License-Identifier: MPL-2.0 */
#ifndef CATS_OPUS_HYBRID_STREAM_V1613
#define CATS_OPUS_HYBRID_STREAM_V1613
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_HYBRID_STREAM_MAX_WINDOW_V1613 256u
#define CATS_OPUS_HYBRID_STREAM_PRESKIP_V1613 120u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_HYBRID_STREAM_V1613 */

/* v1614: adaptive-duration/bandwidth/rate incremental Hybrid Opus.
 * All entropy coding remains in the native Hybrid packet-plan encoder.
 * Time-window cap charges the entire packet to its first 10 ms tick.
 * Rate credit units: 8000 units/byte, bitrate * packet_ms per packet.
 * SPDX-License-Identifier: MPL-2.0 */
#ifndef CATS_OPUS_HYBRID_ADAPTIVE_STREAM_V1614
#define CATS_OPUS_HYBRID_ADAPTIVE_STREAM_V1614
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_ADAPTIVE_MAX_TICKS_V1614 256u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_HYBRID_ADAPTIVE_STREAM_V1614 */

/* v1615: true single-frame CELT-only long-block encoder (RFC 6716).
 * Reuses the shared native CELT entropy/PVQ and Hybrid allocation helpers.
 * No SILK, external codec, grouped 2.5ms frames, or multistream stereo.
 * Long blocks, intra energies, dual stereo, no postfilter or transient TF.
 * SPDX-License-Identifier: MPL-2.0 */
#ifndef CATS_OPUS_CELT_LONG_V1615
#define CATS_OPUS_CELT_LONG_V1615
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_CELT_LONG_MAX_BYTES_V1615 1276u
typedef struct {
  unsigned channels, packet_ms, bandwidth, packet_bytes;
} cats_opus_celt_long_config_v1615;
typedef struct {
  cats_opus_celt_long_config_v1615 cfg;
  float overlap[2][120], preemph[2], energy[42];
  uint64_t packets;
} cats_opus_celt_long_encoder_v1615;
typedef struct {
  unsigned packet_bytes, packet_samples, bandwidth, packet_ms;
  uint32_t final_range;
  size_t pulses, splits;
} cats_opus_celt_long_packet_v1615;
static inline int cats_opus_celt_long_config_ok_v1615(const cats_opus_celt_long_config_v1615*c)
{
  return c && (c->channels == 1 || c->channels == 2) && (c->packet_ms == 10 || c->packet_ms == 20) &&
         (c->bandwidth == 4000 || c->bandwidth == 8000 || c->bandwidth == 12000 || c->bandwidth == 20000) &&
         c->packet_bytes >= 40u * c->channels && c->packet_bytes <= CATS_OPUS_CELT_LONG_MAX_BYTES_V1615;
}

/* CELT uses a 120-sample lapped analysis for all supported transform sizes.
 * Intra energies allow independent duration and bandwidth choices. */
/* Internal PCM units are 32768 per normalized full scale. */
static inline float cats_opus_celt_input_v1731(const void*p, size_t i, unsigned fp)
{
  return fp ? ((const float*)p)[i] : (float)((const int16_t*)p)[i];
}
static inline void cats_opus_celt_long_mdct_input_v1731(cats_opus_celt_long_encoder_v1615*s, const void*p, unsigned fp, unsigned n, float*x, float*target, unsigned end, unsigned ch)
{
  const double pi = 3.14159265358979323846;
  float w[1080];
  memcpy(w, s->overlap[ch], 120 * sizeof(float));
  for (unsigned i = 0; i < n; i++) {
    float v = cats_opus_celt_input_v1731(p, (size_t)i * s->cfg.channels + ch, fp);
    w[i + 120] = v - .85f * s->preemph[ch];
    s->preemph[ch] = v;
  }
  memcpy(s->overlap[ch], w + n, 120 * sizeof(float));
  for (unsigned i = 0; i < 120; i++) {
    double a = sin(pi * (i + .5) / 240.0), win = sin(.5 * pi * a * a);
    w[i] *= (float)win;
    w[n + 119 - i] *= (float)win;
  }
  memset(x, 0, n * sizeof(float));
  for (unsigned b = 0; b < end; b++) {
    unsigned lo = cats_native_opus_celt_ebands[b] * (n / 120), hi = cats_native_opus_celt_ebands[b + 1] * (n / 120);
    double sumsq = 0;
    for (unsigned k = lo; k < hi; k++) {
      double d = pi * (k + .5) / n, phase = d * (n - 60 + .5), c = cos(phase), q = sin(phase), cd = cos(d), sd = sin(d), sum = 0;
      for (unsigned i = 0; i < n + 120; i++) {
        double z = c * cd - q * sd;
        sum += w[i] * c;
        q = q * cd + c * sd;
        c = z;
      }
      x[k] = (float)(sum * (2.0 / n));
      sumsq += (double)x[k] * x[k];
    }
    target[b] = fmaxf(-25.f, 0.5f * log2f((float)sumsq + 1e-15f) - cats_native_opus_celt_e_means[b]);
  }
}


/* v1620: short MDCTs, interleaved frequency-major within each band. */
static inline void cats_opus_celt_short_mdct_input_v1731(cats_opus_celt_long_encoder_v1615*s, const void*p, unsigned fp, unsigned n, float*x, float*target, unsigned end, unsigned ch)
{
  unsigned blocks = n / 120u;
  float tmp[120], unused[21];
  for (unsigned j = 0; j < blocks; j++) {
    cats_opus_celt_long_mdct_input_v1731(s, (const uint8_t*)p + (size_t)j * 120u * s->cfg.channels * (fp ? sizeof(float) : sizeof(int16_t)), fp, 120, tmp, unused, end, ch);
    for (unsigned k = 0; k < 120; k++)x[k * blocks + j] = tmp[k];
  }
  for (unsigned b = 0; b < end; b++) {
    double e = 0.;
    for (unsigned k = cats_native_opus_celt_ebands[b] * blocks; k < cats_native_opus_celt_ebands[b + 1]*blocks; k++)e += (double)x[k] * x[k];
    target[b] = fmaxf(-25.f, 0.5f * log2f((float)e + 1e-15f) - cats_native_opus_celt_e_means[b]);
  }
}


/* Compare local energy before and after a sharp onset, including lapped history.
 * Fixed bounded detector, not a psychoacoustic model. */
static inline int cats_opus_celt_attack_input_v1731(const cats_opus_celt_long_encoder_v1615*s, const void*p, unsigned fp, unsigned n, unsigned impulsive_only)
{
  if (n < 240)return 0;
  for (unsigned ch = 0; ch < s->cfg.channels; ch++) {
    double prev = 0.;
    for (unsigned i = 60; i < 120; i++)prev += (double)s->overlap[ch][i] * s->overlap[ch][i];
    float last = s->preemph[ch];
    for (unsigned j = 0; j < n; j += 60) {
      double now = 0., peak = 0.;
      for (unsigned i = j; i < j + 60; i++) {
        float v = cats_opus_celt_input_v1731(p, (size_t)i * s->cfg.channels + ch, fp), d = v - .85f * last;
        last = v;
        double e = (double)d * d;
        now += e;
        if (e > peak)peak = e;
      }
      /* A sustained signal at a frame boundary is not by itself evidence of
       * an internal attack. A high-crest-factor boundary impulse still is. */
      if (now > 60.*128.*128. && now > 8.*(prev + 60.*32.*32.) && ((j > 0 && !impulsive_only) || peak * 5. > now))return 1;
      prev = now;
    }
  }
  return 0;
}


/* Budget-aware coarse energies: mirrors the range decoder's 15/2/1/0-bit
 * fallbacks. Avoids coding a full Laplace symbol after the decoder would
 * switch to the small alphabet. Intra prediction only. */
static inline int cats_opus_celt_long_coarse_predict_v1619(cats_native_opus_range_encoder*e, float energy[42], const float target[42], unsigned end, unsigned lm, unsigned channels, unsigned intra)
{
  float prev[2] = {0, 0};
  const float beta = intra ? 4915.f / 32768.f : cats_native_opus_celt_beta_coef[lm], coef = intra ? 0.f : cats_native_opus_celt_pred_coef[lm];
  const uint8_t*prob = cats_native_opus_celt_prob[lm][intra];
  for (unsigned i = 0; i < end; i++)for (unsigned ch = 0; ch < channels; ch++) {
      unsigned at = i + 21 * ch;
      float prediction = intra ? prev[ch] : coef * fmaxf(-9.f, energy[at]) + prev[ch];
      float v = target[at] - prediction;
      int q = (int)(v >= 0 ? v + .5f : v - .5f), rc = 0;
      int left = (int)(e->size * 8) - (int)cats_opus_celt_encoder_tell(e);
      if (left >= 15) {
        unsigned pi = 2 * i;
        do {
          rc = cats_opus_celt_laplace_encode(e, q, (uint32_t)prob[pi] << 7, (uint32_t)prob[pi + 1] << 6);
          if (rc != CATS_OPUS_CELT_COARSE_OUT_OF_RANGE)break;
          if (q > 0)q--;
          else if (q < 0)q++;
          else return -1;
        } while (1);
      } else if (left >= 2) {
        static const uint8_t icdf[3] = {2, 1, 0};
        if (q < -1)q = -1;
        if (q > 1)q = 1;
        rc = cats_native_opus_range_encode_icdf(e, q == 0 ? 0u : q < 0 ? 1u : 2u, icdf, 3, 2);
      } else if (left >= 1) {
        q = q < 0 ? -1 : 0;
        rc = cats_native_opus_range_encode_bit_logp(e, q < 0, 1);
      } else q = -1;
      if (rc)return -1;
      energy[at] = prediction + q;
      if (intra)prev[ch] += (1.f-beta) * q;
      else prev[ch] += q - beta * q;
    }
  return 0;
}

/* v1618: small, bounded beam search for low-rate coarse energies.
 * The nodes use actual range-coder states; every branch consumes exactly
 * the syntax bits the decoder will consume, including the budget fallback.
 * Spectral amplitude error (not PCM peak) and coarse bit cost guide search.
 * Restrict to the new low-byte path; old/high-rate packets stay unchanged.
 */
#ifndef CATS_OPUS_CELT_LOW_ENERGY_SEARCH_V1618
#define CATS_OPUS_CELT_LOW_ENERGY_SEARCH_V1618 1
#endif
#define CATS_OPUS_CELT_ENERGY_BEAM_V1618 4u
typedef struct {
  cats_native_opus_range_encoder e;
  uint8_t buf[80];
  float energy[42], prev[2];
  double loss, score;
} cats_opus_celt_energy_node_v1618;
static inline void cats_opus_celt_energy_copy_v1618(cats_opus_celt_energy_node_v1618*d, const cats_opus_celt_energy_node_v1618*s)
{
  *d = *s;
  d->e.buf = d->buf;
}
static inline int cats_opus_celt_low_coarse_predict_v1619(cats_native_opus_range_encoder*e, float energy[42], const float target[42], unsigned end, unsigned lm, unsigned channels, unsigned intra)
{
  if (e->size > 80u)return -1;
  cats_opus_celt_energy_node_v1618 beam[CATS_OPUS_CELT_ENERGY_BEAM_V1618], next[CATS_OPUS_CELT_ENERGY_BEAM_V1618], trial;
  const float beta = intra ? 4915.f / 32768.f : cats_native_opus_celt_beta_coef[lm], coef = intra ? 0.f : cats_native_opus_celt_pred_coef[lm];
  const uint8_t*prob = cats_native_opus_celt_prob[lm][intra];
  float norm[2] = {-30.f, -30.f};
  unsigned count = 1;
  memset(beam, 0, sizeof(beam));
  beam[0].e = *e;
  beam[0].e.buf = beam[0].buf;
  memcpy(beam[0].buf, e->buf, e->size);
  memcpy(beam[0].energy, energy, 42 * sizeof(float));
  for (unsigned ch = 0; ch < channels; ch++)for (unsigned i = 0; i < end; i++)norm[ch] = fmaxf(norm[ch], target[ch * 21 + i] + cats_native_opus_celt_e_means[i]);
  for (unsigned i = 0; i < end; i++)for (unsigned ch = 0; ch < channels; ch++) {
      unsigned at = i + 21 * ch, nnext = 0;
      for (unsigned j = 0; j < count; j++) {
        const cats_opus_celt_energy_node_v1618*p = &beam[j];
        int left = (int)(e->size * 8) - (int)cats_opus_celt_encoder_tell(&p->e);
        float prediction = intra ? p->prev[ch] : coef * fmaxf(-9.f, p->energy[at]) + p->prev[ch];
        float v = target[at] - prediction;
        int q = (int)(v >= 0 ? v + .5f : v - .5f);
        float vn = i + 1 < end ? (target[at + 1] - p->prev[ch] - (intra ? 0.f : coef * fmaxf(-9.f, p->energy[at + 1]))) / (1.f-beta) : v;
        int qn = (int)(vn >= 0 ? vn + .5f : vn - .5f);
        int candidates[13] = {q, q - 1, q + 1, q / 2, 0, -1, 1, -2, 2, qn, qn / 2, -4, 4};
        if (left < 15) {
          candidates[0] = -1;
          candidates[1] = 0;
          candidates[2] = 1;
        }
        unsigned nc = left >= 15 ? 13u : left >= 2 ? 3u : left >= 1 ? 2u : 1u;
        for (unsigned k = 0; k < nc; k++) {
          int a = candidates[k];
          int duplicate = 0, rc = 0;
          for (unsigned t = 0; t < k; t++)if (candidates[t] == a)duplicate = 1;
          if (duplicate)continue;
          cats_opus_celt_energy_copy_v1618(&trial, p);
          if (left >= 15)rc = cats_opus_celt_laplace_encode(&trial.e, a, (uint32_t)prob[2 * i] << 7, (uint32_t)prob[2 * i + 1] << 6);
          else if (left >= 2) {
            static const uint8_t icdf[3] = {2, 1, 0};
            rc = cats_native_opus_range_encode_icdf(&trial.e, a == 0 ? 0u : a < 0 ? 1u : 2u, icdf, 3, 2);
          } else if (left >= 1)rc = cats_native_opus_range_encode_bit_logp(&trial.e, a < 0, 1);
          if (rc)continue;
          trial.energy[at] = prediction + a;
          if (intra)trial.prev[ch] += (1.f-beta) * a;
          else trial.prev[ch] += a - beta * a;
          /* Asymmetric amplitude-domain distortion discourages inflated bands;
           * the small log term retains some pressure on quiet-band accuracy. */
          double x = exp2((double)target[at] + cats_native_opus_celt_e_means[i] - norm[ch]);
          double y = exp2((double)trial.energy[at] + cats_native_opus_celt_e_means[i] - norm[ch]);
          double d = y - x, l = (double)trial.energy[at] - target[at];
          trial.loss += (d > 0 ? 2.0 : 1.0) * d * d + 0.00005 * l * l;
          trial.score = trial.loss + 0.0015 * (double)cats_opus_celt_encoder_tell_frac(&trial.e) / 8.0;
          unsigned pos = 0;
          while (pos < nnext && next[pos].score <= trial.score)pos++;
          if (pos >= CATS_OPUS_CELT_ENERGY_BEAM_V1618)continue;
          if (nnext < CATS_OPUS_CELT_ENERGY_BEAM_V1618)nnext++;
          for (unsigned t = nnext - 1; t > pos; t--)cats_opus_celt_energy_copy_v1618(&next[t], &next[t - 1]);
          cats_opus_celt_energy_copy_v1618(&next[pos], &trial);
        }
      }
      if (!nnext)return -1;
      count = nnext;
      for (unsigned j = 0; j < count; j++)cats_opus_celt_energy_copy_v1618(&beam[j], &next[j]);
    }
  uint8_t*buf = e->buf;
  *e = beam[0].e;
  e->buf = buf;
  memcpy(buf, beam[0].buf, e->size);
  memcpy(energy, beam[0].energy, 42 * sizeof(float));
  return 0;
}

/* v1621: select a frequency-oriented Haar basis for a short-MDCT band
 * if it concentrates the shape better than the original short blocks.
 * The L1 norm is a PVQ sparsity proxy, not a decoded waveform metric.
 * Normalize each channel separately to avoid a loud channel dominating. */
static inline int cats_opus_celt_tf_prefer_merge_v1621(const float*x, const float*y, unsigned n, unsigned lm, unsigned channels, int previous)
{
  double delta = 0.;
  unsigned active = 0;
  float w[960];
  for (unsigned ch = 0; ch < channels; ch++) {
    const float*z = ch ? y : x;
    double a = 0., b = 0., e = 0.;
    memcpy(w, z, n * sizeof(float));
    for (unsigned i = 0; i < n; i++) {
      a += fabs((double)z[i]);
      e += (double)z[i] * z[i];
    }
    if (e < 1e-12)continue;
    for (unsigned k = 0; k < lm; k++)cats_native_opus_celt_haar_stride(w, n >> k, 1u << k);
    for (unsigned i = 0; i < n; i++)b += fabs((double)w[i]);
    delta += (a - b) / (a + 1e-20);
    active++;
  }
  /* Hysteresis limits expensive changes between neighboring bands. */
  return active ? delta / active > (previous ? 0.025 : 0.10) : previous;
}
/* v1622: intensity stereo shares a contiguous high-frequency suffix only.
 * Correlation is measured before the orthonormal TF transform. Keep the
 * original per-channel log energies, and preserve independent low bands.
 * The heuristic is intentionally conservative; not a perceptual metric. */
static inline unsigned cats_opus_celt_intensity_limit_v1622(const float*x, const float*y, unsigned lm, unsigned end, unsigned bytes)
{
  unsigned first = end;
  double threshold = bytes * 384000.0 / (120u << lm) / 2.0 < 48000.0 ? .90 : .98;
  for (unsigned i = end; i > 12u;) {
    --i;
    unsigned lo = cats_native_opus_celt_ebands[i] << lm, hi = cats_native_opus_celt_ebands[i + 1] << lm;
    double a = 0., b = 0., dot = 0.;
    for (unsigned j = lo; j < hi; j++) {
      a += (double)x[j] * x[j];
      b += (double)y[j] * y[j];
      dot += (double)x[j] * y[j];
    }
    /* With a negligible channel, its shape has negligible audible weight. */
    if (fmin(a, b) > 1e-6 * fmax(a, b) && fabs(dot) < threshold * sqrt(a * b))break;
    first = i;
  }
  return first;
}
/* Encode the qn=1 intensity branch of stereo theta. The independent decoder
 * consumes the inversion flag only if both the band and remaining budget
 * exceed two bits. No side pulses are coded. */
static inline int cats_opus_celt_intensity_band_v1624(cats_native_opus_range_encoder*e, const float*x, const float*y, unsigned n, unsigned band, int b, int lm, unsigned blocks, int*remaining, size_t*pulses, size_t*splits, unsigned spread)
{
  float shape[960];
  double a = 0., d = 0., dot = 0.;
  for (unsigned i = 0; i < n; i++) {
    a += (double)x[i] * x[i];
    d += (double)y[i] * y[i];
    dot += (double)x[i] * y[i];
  }
  int inv = 0;
  if (b > 16 && *remaining > 16) {
    unsigned tell = cats_opus_celt_encoder_tell_frac(e);
    inv = dot < 0.;
    if (cats_native_opus_range_encode_bit_logp(e, (unsigned)inv, 2))return -1;
    int qa = (int)cats_opus_celt_encoder_tell_frac(e) - (int)tell;
    b -= qa;
    *remaining -= qa;
  }
  /* The input vectors are unnormalized MDCT coefficients, so the sum is
   * already amplitude weighted. Avoid cancellation if inversion is absent. */
  double norm = 0.;
  for (unsigned i = 0; i < n; i++) {
    shape[i] = x[i] + (inv ? -y[i] : y[i]);
    norm += (double)shape[i] * shape[i];
  }
  if (norm < 1e-6 * fmax(a, d))memcpy(shape, a >= d ? x : y, n * sizeof(float));
  return cats_opus_celt_partition_v1624(e, shape, n, band, b, lm, blocks, remaining, pulses, splits, spread);
}

/* Joint stereo below the intensity boundary: compare normalized shape
 * sparsity in LR and MS, ignoring silent and one-bin bands. Requiring a
 * sizeable reduction avoids spending theta bits on unrelated channels. */
static inline unsigned cats_opus_celt_prefer_dual_v1622(const float*x, const float*y, unsigned lm, unsigned end)
{
  double lr = 0., ms = 0.;
  unsigned active = 0;
  for (unsigned b = 0; b < end && b < 13u; b++) {
    unsigned lo = cats_native_opus_celt_ebands[b] << lm, hi = cats_native_opus_celt_ebands[b + 1] << lm;
    if (hi - lo < 2u)continue;
    double a = 0., d = 0.;
    for (unsigned i = lo; i < hi; i++) {
      a += (double)x[i] * x[i];
      d += (double)y[i] * y[i];
    }
    if (fmin(a, d) < 1e-8 || fmin(a, d) < 1e-6 * fmax(a, d))continue;
    double ia = 1. / sqrt(a), id = 1. / sqrt(d);
    active++;
    for (unsigned i = lo; i < hi; i++) {
      double l = x[i] * ia, r = y[i] * id;
      lr += fabs(l) + fabs(r);
      ms += (fabs(l + r) + fabs(r - l)) * 0.7071067811865475244;
    }
  }
  return !(active >= 2u && ms < .90 * lr);
}
/* Encode the inverse of the standard stereo theta/shape allocation. The
 * shape inputs have independent channel energies, so normalize before MS.
 * All recursive PVQ code is shared with the mono and dual-stereo paths. */
static inline int cats_opus_celt_joint_band_v1624(cats_native_opus_range_encoder*e, const float*x, const float*y, unsigned n, unsigned band, int b, int lm, unsigned blocks, int*remaining, size_t*pulses, size_t*splits, unsigned spread)
{
  static const int exp2tab[8] = {16384, 17866, 19483, 21247, 23170, 25267, 27554, 30048};
  if (n == 1)return cats_opus_celt_partition_v1624(e, x, n, band, b / 2, lm, blocks, remaining, pulses, splits, spread) || cats_opus_celt_partition_v1624(e, y, n, band, b / 2, lm, blocks, remaining, pulses, splits, spread) ? -1 : 0;
  int pulse_cap = cats_native_opus_celt_log2_frac((unsigned)(cats_native_opus_celt_ebands[band + 1] - cats_native_opus_celt_ebands[band]), 3) +8 * lm;
  int offset = pulse_cap / 2 - (n == 2 ? 16 : 4), n2 = (int)(2u * n - 1u) - (n == 2 ? 1 : 0), qb = (b + n2 * offset) / n2, qn = 1;
  qb = cats_native_opus_celt_min_i(qb, b - pulse_cap - 32);
  qb = cats_native_opus_celt_min_i(qb, 64);
  if (qb >= 4) {
    int z = exp2tab[qb & 7] >> (14 - (qb >> 3));
    qn = ((z + 1) >> 1) << 1;
  }
  if (qn == 1)return cats_opus_celt_intensity_band_v1624(e, x, y, n, band, b, lm, blocks, remaining, pulses, splits, spread);
  float mid[960], side[960];
  double a = 0., d = 0., m = 0., v = 0.;
  for (unsigned i = 0; i < n; i++) {
    a += (double)x[i] * x[i];
    d += (double)y[i] * y[i];
  }
  double ia = 1. / sqrt(a + 1e-30), id = 1. / sqrt(d + 1e-30);
  for (unsigned i = 0; i < n; i++) {
    double l = x[i] * ia, r = y[i] * id;
    mid[i] = (float)(l + r);
    side[i] = (float)(r - l);
    m += (double)mid[i] * mid[i];
    v += (double)side[i] * side[i];
  }
  unsigned q = (unsigned)floor(.5 + qn * atan2(sqrt(v), sqrt(m)) * (2.0 / 3.14159265358979323846));
  if (q > (unsigned)qn)q = (unsigned)qn;
  unsigned tell = cats_opus_celt_encoder_tell_frac(e);
  if (n > 2) {
    unsigned h = (unsigned)qn / 2u, ft = 3u * (h + 1u) + h, fl = q <= h ? 3u * q : 3u * (h + 1u) + q - h - 1u;
    if (cats_native_opus_range_encode(e, fl, fl + (q <= h ? 3u : 1u), ft))return -1;
  } else if (cats_native_opus_range_encode_uint(e, q, (unsigned)qn + 1u))return -1;
  int qa = (int)cats_opus_celt_encoder_tell_frac(e) - (int)tell, theta = (int)(q * 16384u / (unsigned)qn);
  b -= qa;
  *remaining -= qa;
  if (n == 2) {
    int sidebits = theta != 0 && theta != 16384 ? 8 : 0, first = theta > 8192;
    if (sidebits) {
      double cross = first ? (double)side[0] * mid[1] - (double)side[1] * mid[0] : (double)mid[0] * side[1] - (double)mid[1] * side[0];
      if (cats_native_opus_range_encode_bits(e, cross < 0., 1))return -1;
    }
    b -= sidebits;
    *remaining -= sidebits;
    return cats_opus_celt_partition_v1624(e, first ? side : mid, n, band, b, lm, blocks, remaining, pulses, splits, spread);
  }
  int delta = theta == 0 ? -16384 : theta == 16384 ? 16384 : cats_native_opus_celt_mono_fracmul16(((int)n - 1) * 128, cats_native_opus_celt_mono_logtan(cats_native_opus_celt_mono_bitcos(16384 - theta), cats_native_opus_celt_mono_bitcos(theta)));
  int mb = cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(b, (b - delta) / 2)), sb = b - mb, rebalance = *remaining;
  if (mb >= sb) {
    if (cats_opus_celt_partition_v1624(e, mid, n, band, mb, lm, blocks, remaining, pulses, splits, spread))return -1;
    rebalance = mb - (rebalance - *remaining);
    if (rebalance > 24 && theta != 0)sb += rebalance - 24;
    return cats_opus_celt_partition_v1624(e, side, n, band, sb, lm, blocks, remaining, pulses, splits, spread);
  }
  if (cats_opus_celt_partition_v1624(e, side, n, band, sb, lm, blocks, remaining, pulses, splits, spread))return -1;
  rebalance = sb - (rebalance - *remaining);
  if (rebalance > 24 && theta != 16384)mb += rebalance - 24;
  return cats_opus_celt_partition_v1624(e, mid, n, band, mb, lm, blocks, remaining, pulses, splits, spread);
}

/* v1623: opt-in spectral tilt and bounded band boosts. The energy target
 * excludes the codec's per-band means, so restore those before comparing.
 * A boost is a reservation in eighth-bit units, not extra packet bytes.
 * Conservative policy: use only sufficiently energetic local peaks and
 * leave at least 15/16 of the initial range budget for regular allocation. */
static inline int cats_opus_celt_alloc_policy_v1623(const float target[42], unsigned end, unsigned lm, unsigned ch, unsigned bytes, unsigned want[21])
{
  float logamp[21], peak = -100.f;
  double lo = 0., hi = 0.;
  unsigned ln = 0, hn = 0;
  memset(want, 0, 21 * sizeof(*want));
  for (unsigned i = 0; i < end; i++) {
    float a = target[i] + cats_native_opus_celt_e_means[i];
    if (ch == 2)a = fmaxf(a, target[21 + i] + cats_native_opus_celt_e_means[i]);
    logamp[i] = a;
    peak = fmaxf(peak, a);
  }
  if (bytes < 40u * ch || end < 4)return 5;
  /* Prefer a small tilt towards the more energetic spectral region. The
   * existing normative allocator gives a larger low-band offset as trim rises. */
  for (unsigned i = 0; i < end / 2; i++) {
    lo += fmaxf(peak - 10.f, logamp[i]);
    ln++;
  }
  for (unsigned i = end / 2; i < end; i++) {
    hi += fmaxf(peak - 10.f, logamp[i]);
    hn++;
  }
  double tilt = lo / ln - hi / hn;
  int trim = tilt > 4. ? 7 : tilt > 1.5 ? 6 : tilt < -4. ? 3 : tilt < -1.5 ? 4 : 5;
  if (bytes >= 64u * ch) {
    for (unsigned i = 1; i + 1 < end; i++) {
      float d = 2.f * logamp[i] - logamp[i - 1] - logamp[i + 1];
      float threshold = lm ? 2.f : 3.f;
      if (logamp[i] > peak - 5.f && d > threshold)want[i] = d > threshold + 2.f ? 2u : 1u;
    }
  }
  return trim;
}
/* Encode dynamic offsets with the same gated loop and accounting as the
 * CELT decoder. Return the unreserved total for trim/shape allocation. */
static inline int cats_opus_celt_boost_v1623(cats_native_opus_range_encoder*e, unsigned end, unsigned lm, unsigned ch, const int caps[21], const unsigned want[21], int offsets[21], int*total)
{
  int room = *total / 16, logp = 6;
  for (unsigned i = 0; i < end; i++) {
    int width = (int)(ch * (cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]) * (1u << lm));
    int quanta = cats_native_opus_celt_min_i(width * 8, cats_native_opus_celt_max_i(48, width));
    int lp = logp, boost = 0;
    unsigned n = 0;
    while ((int)cats_opus_celt_encoder_tell_frac(e) + lp * 8 < *total && boost < caps[i]) {
      unsigned flag = n < want[i] && room >= quanta && boost + quanta <= caps[i];
      if (cats_native_opus_range_encode_bit_logp(e, flag, (unsigned)lp))return -1;
      if (!flag)break;
      n++;
      boost += quanta;
      room -= quanta;
      *total -= quanta;
      lp = 1;
    }
    offsets[i] = boost;
    if (boost)logp = cats_native_opus_celt_max_i(2, logp - 1);
  }
  return 0;
}
/* Frame-wide spreading preference for diffuse spectral shapes. Tonal
 * frames retain NONE, transient frames limit to LIGHT to reduce smearing.
 * This is an encoder heuristic; no extra syntax beyond the standard symbol. */
static inline unsigned cats_opus_celt_spread_policy_v1624(const float*x, const float*y, unsigned lm, unsigned end, unsigned channels, unsigned transient)
{
  double score = 0., weight = 0.;
  for (unsigned ch = 0; ch < channels; ch++)for (unsigned i = 0; i < end; i++) {
      unsigned lo = cats_native_opus_celt_ebands[i] << lm, n = (cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]) << lm;
      if (n < 4)continue;
      const float*v = (ch ? y : x) + lo;
      double l1 = 0., l2 = 0.;
      for (unsigned j = 0; j < n; j++) {
        l1 += fabs(v[j]);
        l2 += (double)v[j] * v[j];
      }
      if (l2 < 1e-12)continue;
      double w = sqrt(l2);
      score += w * l1 / sqrt(n * l2);
      weight += w;
    }
  if (!weight)return 0;
  double density = score / weight;
  if (density < .48)return 0;
  if (transient || density < .66)return 1;
  return density > .81 ? 3u : 2u;
}
/* Opt-in shape-only high-band skipping, not a bandwidth/TOC change.
 * A quiet contiguous spectral tail can donate allocation to lower bands.
 * Keep at least eight bands, skip at most five, and never force a skip
 * past the allocator's boosted-band boundary. Preserve transient spectra. */
static inline unsigned cats_opus_celt_keep_end_v1624(const float target[42], unsigned end, unsigned ch, unsigned lm, unsigned bytes, unsigned transient)
{
  if (transient || end <= 8u || bytes * 384000u / (120u << lm) / ch > 128000u)return end;
  float peak = -100.f, amp[21];
  for (unsigned i = 0; i < end; i++) {
    float a = target[i] + cats_native_opus_celt_e_means[i];
    if (ch == 2)a = fmaxf(a, target[21 + i] + cats_native_opus_celt_e_means[i]);
    amp[i] = a;
    peak = fmaxf(peak, a);
  }
  unsigned keep = end;
  while (keep > 8u && end - keep < 5u && amp[keep - 1] < peak - 8.f)keep--;
  return end - keep >= 2u ? keep : end;
}
/* Complete CELT range stream. CELT-only prefix differs from Hybrid:
 * silence, postfilter, transient, intra. All bands from 0 are coded. */
static inline int cats_opus_celt_write_blocks_core_v1621(cats_native_opus_range_encoder*e, unsigned lm, unsigned end, const float*x, const float*y, unsigned channels, float energy[42], const float target[42], size_t*pulses, size_t*splits, unsigned lowrate, unsigned intra, unsigned transient, unsigned adaptive_tf)
{
  const unsigned total = (unsigned)e->size * 8;
  int caps[21], left, balance;
  cats_native_opus_celt_allocation a;
  memset(&a, 0, sizeof(a));
  static const uint8_t spread[4] = {25, 23, 2, 0}, trim[11] = {126, 124, 119, 109, 87, 41, 19, 9, 4, 2, 0};
  if (cats_native_opus_range_encode_bit_logp(e, 0, 15) || cats_native_opus_range_encode_bit_logp(e, 0, 1) || (lm > 0 && cats_native_opus_range_encode_bit_logp(e, transient, 3)) || cats_native_opus_range_encode_bit_logp(e, intra, 3))return -1;
  if ((lowrate ? cats_opus_celt_low_coarse_predict_v1619(e, energy, target, end, lm, channels, intra) : cats_opus_celt_long_coarse_predict_v1619(e, energy, target, end, lm, channels, intra)))return -1;
  unsigned lp0 = transient ? 2u : 4u;
  unsigned reserved = lm > 0 && cats_opus_celt_encoder_tell(e) + lp0 + 1 <= total, tfbudget = total - reserved;
  int tf[21] = {0};
  if (transient && adaptive_tf) {
    unsigned curr = 0, changed = 0;
    for (unsigned i = 0; i < end; i++) {
      unsigned lp = i ? 4u : lp0, lo = cats_native_opus_celt_ebands[i] << lm, n = (cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]) << lm;
      unsigned desired = !cats_opus_celt_tf_prefer_merge_v1621(x + lo, y + lo, n, lm, channels, !curr);
      if (cats_opus_celt_encoder_tell(e) + lp <= tfbudget) {
        /* A change costs more bits than a repeat. Leave margin for allocation. */
        if (i && desired != curr && cats_opus_celt_encoder_tell(e) + lp + 8u > tfbudget)desired = curr;
        if (cats_native_opus_range_encode_bit_logp(e, curr ^ desired, lp))return -1;
        curr = desired;
        changed |= curr;
      }
      tf[i] = (int)(int8_t)cats_native_opus_celt_tf_select[lm][4u+curr];
    }
    if (reserved && cats_native_opus_celt_tf_select[lm][4u+changed] != cats_native_opus_celt_tf_select[lm][6u+changed] && cats_native_opus_range_encode_bit_logp(e, 0, 1))return -1;
  } else {
    if (transient && cats_opus_celt_encoder_tell(e) + lp0 > tfbudget)return -1;
    for (unsigned i = 0; i < end; i++) {
      unsigned lp = i == 0 ? lp0 : transient ? 4u : 5u;
      if (cats_opus_celt_encoder_tell(e) + lp <= tfbudget && cats_native_opus_range_encode_bit_logp(e, transient && i == 0, lp))return -1;
    }
    /* Legacy fixed TF flags, selector zero. */
    if (transient && reserved && cats_native_opus_range_encode_bit_logp(e, 0, 1))return -1;
  }
  unsigned spread_code = 0;
  if (cats_opus_celt_encoder_tell(e) +4 <= total) {
    if (adaptive_tf >= 9u)spread_code = cats_opus_celt_spread_policy_v1624(x, y, lm, end, channels, transient);
    if (cats_native_opus_range_encode_icdf(e, spread_code, spread, 4, 5))return -1;
  } else if (adaptive_tf >= 9u)spread_code = 2; /* normative implicit default */
  if (cats_native_opus_celt_caps(lm, channels, caps))return -1;
  int alloc_total = (int)total * 8, alloc_trim = 5;
  if (adaptive_tf >= 7u) {
    unsigned want[21];
    alloc_trim = cats_opus_celt_alloc_policy_v1623(target, end, lm, channels, (unsigned)e->size + 1u, want);
    if (cats_opus_celt_boost_v1623(e, end, lm, channels, caps, want, a.offsets, &alloc_total))return -1;
  } else for (unsigned i = 0; i < end; i++)if ((int)cats_opus_celt_encoder_tell_frac(e) +48 < (int)total * 8 && caps[i] > 0 && cats_native_opus_range_encode_bit_logp(e, 0, 6))return -1;
  if ((int)cats_opus_celt_encoder_tell_frac(e) +48 <= alloc_total) {
    if (cats_native_opus_range_encode_icdf(e, (unsigned)alloc_trim, trim, 11, 7))return -1;
  } else alloc_trim = 5;
  /* Boosts reduce the budget for signaling, but are included in the
   * allocation search: offsets already account for the reserved capacity. */
  left = (int)total * 8 - (int)cats_opus_celt_encoder_tell_frac(e) -1;
  if (left < 0)return -1;
  unsigned anti = transient && lm >= 2u && left >= ((int)lm + 2) * 8;
  if (anti)left -= 8;
  unsigned intensity_limit = adaptive_tf >= 3u && channels == 2 ? cats_opus_celt_intensity_limit_v1622(x, y, lm, end, (unsigned)e->size + 1u) : 21u;
  unsigned dual = adaptive_tf >= 5u && channels == 2 ? cats_opus_celt_prefer_dual_v1622(x, y, lm, end) : 1u;
  unsigned keep_end = adaptive_tf >= 11u ? cats_opus_celt_keep_end_v1624(target, end, channels, lm, (unsigned)e->size + 1u, transient) : end;
  if (cats_opus_celt_allocate_v1624(e, 0, end, a.offsets, caps, alloc_trim, left, channels, lm, &a, intensity_limit, dual, keep_end) || cats_opus_celt_fine_encode(e, energy, target, a.fine, 0, end, channels))return -1;
  if (channels == 2 && adaptive_tf < 5u && (!a.dual_stereo || (adaptive_tf < 3u && a.intensity != a.coded_bands)))return -1;
  balance = a.balance;
  for (unsigned i = 0; i < end; i++) {
    int tell = (int)cats_opus_celt_encoder_tell_frac(e), remaining = (int)total * 8 - tell - 1 - (int)anti * 8, b;
    if (i)balance -= tell;
    b = i < a.coded_bands ? cats_native_opus_celt_max_i(0, cats_native_opus_celt_min_i(16383, cats_native_opus_celt_min_i(remaining + 1, a.pulses[i] + balance / cats_native_opus_celt_min_i(3, (int)a.coded_bands - (int)i)))) : 0;
    unsigned lo = cats_native_opus_celt_ebands[i] << lm, n = (cats_native_opus_celt_ebands[i + 1] - cats_native_opus_celt_ebands[i]) << lm;
    const float *xx = x + lo,*yy = y + lo;
    float xt[960], yt[960];
    unsigned blocks = transient ? 1u << lm : 1u;
    if (transient) {
      unsigned rec = (unsigned)tf[i], stride = blocks;
      blocks >>= rec;
      memcpy(xt, xx, n * sizeof(float));
      for (unsigned k = 0; k < rec; k++)cats_native_opus_celt_haar_stride(xt, n >> k, 1u << k);
      if (blocks > 1)cats_native_opus_celt_deinterleave_shape(xt, n, stride, 0);
      xx = xt;
      if (channels == 2) {
        memcpy(yt, yy, n * sizeof(float));
        for (unsigned k = 0; k < rec; k++)cats_native_opus_celt_haar_stride(yt, n >> k, 1u << k);
        if (blocks > 1)cats_native_opus_celt_deinterleave_shape(yt, n, stride, 0);
        yy = yt;
      }
    }
    if (channels == 2 && i < a.intensity) {
      if (!a.dual_stereo) {
        if (cats_opus_celt_joint_band_v1624(e, xx, yy, n, i, b, (int)lm, blocks, &remaining, pulses, splits, spread_code))return -1;
      } else if (cats_opus_celt_partition_v1624(e, xx, n, i, b / 2, (int)lm, blocks, &remaining, pulses, splits, spread_code) || cats_opus_celt_partition_v1624(e, yy, n, i, b / 2, (int)lm, blocks, &remaining, pulses, splits, spread_code))return -1;
    } else if (channels == 2 && adaptive_tf >= 5u && n == 1) {
      if (cats_opus_celt_joint_band_v1624(e, xx, yy, n, i, b, (int)lm, blocks, &remaining, pulses, splits, spread_code))return -1;
    } else if (channels == 2 && adaptive_tf >= 3u && i < a.coded_bands && n > 1) {
      if (cats_opus_celt_intensity_band_v1624(e, xx, yy, n, i, b, (int)lm, blocks, &remaining, pulses, splits, spread_code))return -1;
    } else if (cats_opus_celt_partition_v1624(e, xx, n, i, b, (int)lm, blocks, &remaining, pulses, splits, spread_code))return -1;
    balance += a.pulses[i] + tell;
  }
  if (anti && cats_native_opus_range_encode_bits(e, (adaptive_tf == 2u || adaptive_tf == 4u || adaptive_tf == 6u || adaptive_tf == 8u || adaptive_tf == 10u || adaptive_tf == 12u), 1))return -1;
  left = (int)total - (int)cats_opus_celt_encoder_tell(e);
  if (left < 0)return -1;
  return cats_opus_celt_fine_final_encode(e, energy, target, a.fine, a.priority, 0, end, channels, left);
}
static inline int cats_opus_celt_write_blocks_v1620(cats_native_opus_range_encoder*e, unsigned lm, unsigned end, const float*x, const float*y, unsigned channels, float energy[42], const float target[42], size_t*pulses, size_t*splits, unsigned lowrate, unsigned intra, unsigned transient)
{
  return cats_opus_celt_write_blocks_core_v1621(e, lm, end, x, y, channels, energy, target, pulses, splits, lowrate, intra, transient, 0);
}
static inline int cats_opus_celt_long_write_predict_v1619(cats_native_opus_range_encoder*e, unsigned lm, unsigned end, const float*x, const float*y, unsigned channels, float energy[42], const float target[42], size_t*pulses, size_t*splits, unsigned lowrate, unsigned intra)
{
  return cats_opus_celt_write_blocks_v1620(e, lm, end, x, y, channels, energy, target, pulses, splits, lowrate, intra, 0);
}

static inline int cats_opus_celt_long_write_v1615(cats_native_opus_range_encoder*e, unsigned lm, unsigned end, const float*x, const float*y, unsigned channels, float energy[42], const float target[42], size_t*pulses, size_t*splits)
{
  return cats_opus_celt_long_write_predict_v1619(e, lm, end, x, y, channels, energy, target, pulses, splits, 0, 1);
}
static inline int cats_opus_celt_finishable_v1619(const cats_native_opus_range_encoder*e)
{
  uint8_t buf[1275];
  cats_native_opus_range_encoder t = *e;
  if (e->size > sizeof(buf))return 0;
  memcpy(buf, e->buf, e->size);
  t.buf = buf;
  return cats_hybrid1428_finish(&t) == 0;
}
/* v1619: compare reconstructed band amplitudes at the same fixed payload.
 * Normalization avoids overflow and keeps channel weights comparable.
 * Pulse count is a modest shape-budget proxy, not decoded PCM distortion. */
static inline double cats_opus_celt_temporal_score_v1619(const float energy[42], const float target[42], unsigned end, unsigned ch, size_t pulses)
{
  double score = 0.;
  for (unsigned k = 0; k < ch; k++) {
    float norm = -30.f;
    for (unsigned i = 0; i < end; i++)norm = fmaxf(norm, target[k * 21 + i] + cats_native_opus_celt_e_means[i]);
    for (unsigned i = 0; i < end; i++) {
      unsigned at = k * 21 + i;
      double a = exp2((double)target[at] + cats_native_opus_celt_e_means[i] - norm), b = exp2((double)energy[at] + cats_native_opus_celt_e_means[i] - norm), d = b - a, l = (double)energy[at] - target[at];
      score += (d > 0 ? 2. : 1.) * d * d + 0.00005 * l * l;
    }
  }
  return score + 0.04 / (1. + (double)pulses);
}
/* Optional plan changes duration, bandwidth and byte budget, never channel
 * count. All outputs and persistent state unchanged on failure. */
/* Accept true LM=1 only in the opt-in v1616 entry points. */
static inline int cats_opus_celt_long_config_ok_core_v1616(const cats_opus_celt_long_config_v1615*c, unsigned allow5)
{
  /* v1618 opt-in: restricted dual-stereo/mono low-rate CELT. */
  if (allow5 >= 3 && allow5 <= 17)return c && (c->channels == 1 || c->channels == 2) &&
                                           (c->packet_ms == 0 || c->packet_ms == 5 || c->packet_ms == 10 || c->packet_ms == 20) &&
                                           (c->bandwidth == 4000 || c->bandwidth == 8000 || c->bandwidth == 12000 || c->bandwidth == 20000) &&
                                           c->packet_bytes >= 16u * c->channels && c->packet_bytes <= CATS_OPUS_CELT_LONG_MAX_BYTES_V1615;
  if (c && ((allow5 && c->packet_ms == 5) || (allow5 == 2 && c->packet_ms == 0))) {
    cats_opus_celt_long_config_v1615 t = *c;
    t.packet_ms = 10;
    return cats_opus_celt_long_config_ok_v1615(&t);
  }
  return cats_opus_celt_long_config_ok_v1615(c);
}
/* v1625: exact silence only; preserve the full lapped analysis tail. */
static inline int cats_opus_celt_exact_quiet_input_v1731(const cats_opus_celt_long_encoder_v1615*s, const void*pcm, unsigned fp, size_t frames)
{
  unsigned ch = s->cfg.channels;
  for (unsigned k = 0; k < ch; k++) {
    if (s->preemph[k] != 0.f)return 0;
    for (unsigned i = 0; i < 120; i++)if (s->overlap[k][i] != 0.f)return 0;
  }
  for (size_t i = 0; i < frames * ch; i++)if (cats_opus_celt_input_v1731(pcm, i, fp) != 0.f)return 0;
  return 1;
}


/* DTX: one TOC byte, after a real silence packet in the same configuration.
 * A conservative 380 ms grid bounds refresh spacing to 400 ms for mixed lengths. */
static inline unsigned cats_opus_celt_quiet_bytes_v1625(const cats_opus_celt_long_encoder_v1615*s, const cats_opus_celt_long_config_v1615*q, unsigned frames, uint64_t start, unsigned dtx)
{
  if (dtx && s->packets && s->cfg.bandwidth == q->bandwidth && s->cfg.packet_ms == q->packet_ms && start % 18240u+frames < 18240u) {
    unsigned k = 0;
    while (k < 42 && s->energy[k] == -28.f)k++;
    if (k == 42)return 1;
  }
  return 3;
}
/* Caller validates the ordinary budget and exact quietness. A 2-byte range
 * payload is necessary; smaller payloads mean PLC. Retain requested config. */
static inline int cats_opus_celt_quiet_encode_v1625(cats_opus_celt_long_encoder_v1615*s, const cats_opus_celt_long_config_v1615*q, unsigned frames, unsigned bytes, uint8_t*out, size_t cap, cats_opus_celt_long_packet_v1615*meta)
{
  if (cap < bytes || s->packets == UINT64_MAX)return -2;
  unsigned lm = q->packet_ms == 0 ? 0u : q->packet_ms == 5 ? 1u : q->packet_ms == 10 ? 2u : 3u, base = q->bandwidth == 4000 ? 16u : q->bandwidth == 8000 ? 20u : q->bandwidth == 12000 ? 24u : 28u;
  uint8_t pkt[3];
  pkt[0] = (uint8_t)(((base + lm) << 3) | (q->channels == 2 ? 4 : 0));
  cats_opus_celt_long_packet_v1615 m;
  memset(&m, 0, sizeof(m));
  if (bytes == 3) {
    cats_native_opus_range_encoder e;
    if (cats_native_opus_range_encoder_init(&e, pkt + 1, 2) || cats_native_opus_range_encode_bit_logp(&e, 1, 15))return -2;
    m.final_range = e.rng;
    if (cats_hybrid1428_finish(&e))return -2;
  } else if (bytes != 1)return -1;
  m.packet_bytes = bytes;
  m.packet_samples = frames;
  m.bandwidth = q->bandwidth;
  m.packet_ms = q->packet_ms;
  s->cfg = *q;
  for (unsigned i = 0; i < 42; i++)s->energy[i] = -28.f;
  s->packets++;
  memcpy(out, pkt, bytes);
  *meta = m;
  return 0;
}
static inline int cats_opus_celt_long_encode_input_v1731(cats_opus_celt_long_encoder_v1615*s, const void*pcm, unsigned fp, size_t frames, const cats_opus_celt_long_config_v1615*plan, uint8_t*out, size_t cap, cats_opus_celt_long_packet_v1615*meta, unsigned allow5, unsigned attenuation_db)
{
  if (!s || !pcm || !out || !meta || !cats_opus_celt_long_config_ok_core_v1616(&s->cfg, allow5) || s->packets == UINT64_MAX || attenuation_db > 24)return -1;
  const cats_opus_celt_long_config_v1615*c = plan ? plan : &s->cfg;
  if (!cats_opus_celt_long_config_ok_core_v1616(c, allow5) || c->channels != s->cfg.channels || frames != (c->packet_ms ? c->packet_ms * 48u : 120u))return -1;
  unsigned bytes = c->packet_bytes, lm = c->packet_ms == 0 ? 0u : c->packet_ms == 5 ? 1u : c->packet_ms == 10 ? 2u : 3u, base = c->bandwidth == 4000 ? 16u : c->bandwidth == 8000 ? 20u : c->bandwidth == 12000 ? 24u : 28u, end = cats_native_opus_celt_end_band(base), ch = c->channels;
  if (cap < bytes)return -2;
  cats_opus_celt_long_encoder_v1615 t = *s;
  t.cfg = *c;
  float x[2][960] = {{0}}, target[42] = {0};
  uint8_t pkt[1276];
  cats_native_opus_range_encoder e;
  size_t pulses = 0, splits = 0;
  pkt[0] = (uint8_t)(((base + lm) << 3) | (ch == 2 ? 4 : 0));
  if (cats_native_opus_range_encoder_init(&e, pkt + 1, bytes - 1))return -2;
  /* Only emit entropy-coded silence when there is no input, preemphasis
   * or lapped analysis tail to preserve. Otherwise code the actual MDCT. */
  int quiet = cats_opus_celt_exact_quiet_input_v1731(s, pcm, fp, frames);
  if (quiet) {
    if (cats_native_opus_range_encode_bit_logp(&e, 1, 15))return -2;
    for (unsigned i = 0; i < 42; i++)t.energy[i] = -28.f;
  } else {
    for (unsigned k = 0; k < ch; k++)cats_opus_celt_long_mdct_input_v1731(&t, pcm, fp, (unsigned)frames, x[k], target + 21 * k, end, k);
    /* Optional explicit output headroom, applied to log amplitude only.
     * Leave the pre-emphasis and lapped input history unscaled. */
    if (attenuation_db) {
      float shift = (float)attenuation_db / 6.020599913f;
      for (unsigned k = 0; k < ch; k++)for (unsigned b = 0; b < end; b++)target[k * 21 + b] = fmaxf(-25.f, target[k * 21 + b] - shift);
    }
    unsigned opt = CATS_OPUS_CELT_LOW_ENERGY_SEARCH_V1618 && allow5 >= 3 && bytes < 40u * ch;
    if (cats_opus_celt_write_blocks_core_v1621(&e, lm, end, x[0], x[1], ch, t.energy, target, &pulses, &splits, opt, 1, 0, allow5 >= 8 ? allow5 - 5u : 0u) ||
        (allow5 >= 8 && !cats_opus_celt_finishable_v1619(&e))) {
      if ((!opt && allow5 < 8) || cats_native_opus_range_encoder_init(&e, pkt + 1, bytes - 1))return -2;
      memcpy(t.energy, s->energy, sizeof(t.energy));
      pulses = splits = 0;
      /* New stereo mode is optional. If its candidate fails, retry the
       * established dual-stereo intra path before the non-search fallback. */
      if (allow5 < 8 || cats_opus_celt_long_write_predict_v1619(&e, lm, end, x[0], x[1], ch, t.energy, target, &pulses, &splits, opt, 1) || !cats_opus_celt_finishable_v1619(&e)) {
        if (allow5 >= 8 && cats_native_opus_range_encoder_init(&e, pkt + 1, bytes - 1))return -2;
        memcpy(t.energy, s->energy, sizeof(t.energy));
        pulses = splits = 0;
        if (cats_opus_celt_long_write_v1615(&e, lm, end, x[0], x[1], ch, t.energy, target, &pulses, &splits))return -2;
      }
    }
    /* Refresh at least once every 32 packets and whenever bandwidth changes.
     * A silence packet sets the predictor floor; prefer a fresh intra next. */
    if (allow5 >= 4 && s->packets && s->packets % 32u && s->cfg.bandwidth == c->bandwidth && s->energy[0] != -28.f) {
      uint8_t alt[1276];
      cats_native_opus_range_encoder ae;
      float en[42];
      size_t ap = 0, as = 0;
      alt[0] = pkt[0];
      memcpy(en, s->energy, sizeof(en));
      if (!cats_native_opus_range_encoder_init(&ae, alt + 1, bytes - 1) &&
          !cats_opus_celt_write_blocks_core_v1621(&ae, lm, end, x[0], x[1], ch, en, target, &ap, &as, opt, 0, 0, allow5 >= 8 ? allow5 - 5u : 0u) &&
          cats_opus_celt_finishable_v1619(&ae) &&
          cats_opus_celt_temporal_score_v1619(en, target, end, ch, ap) < cats_opus_celt_temporal_score_v1619(t.energy, target, end, ch, pulses)) {
        memcpy(pkt, alt, bytes);
        e = ae;
        e.buf = pkt + 1;
        memcpy(t.energy, en, sizeof(en));
        pulses = ap;
        splits = as;
      }
    }
  }
  /* v1620: prefer short analysis for an onset at sufficient payload.
   * The short candidate starts from the unmodified input/predictor state. */
  if (allow5 >= 5 && !quiet && lm > 0 && (allow5 >= 6 || bytes >= 40u * ch) && cats_opus_celt_attack_input_v1731(s, pcm, fp, (unsigned)frames, allow5 >= 6 && bytes < 40u * ch)) {
    cats_opus_celt_long_encoder_v1615 st = *s;
    st.cfg = *c;
    float sx[2][960] = {{0}}, se[42] = {0};
    uint8_t alt[1276];
    cats_native_opus_range_encoder ae;
    size_t ap = 0, as = 0;
    alt[0] = pkt[0];
    for (unsigned k = 0; k < ch; k++)cats_opus_celt_short_mdct_input_v1731(&st, pcm, fp, (unsigned)frames, sx[k], se + 21 * k, end, k);
    if (attenuation_db) {
      float shift = (float)attenuation_db / 6.020599913f;
      for (unsigned k = 0; k < ch; k++)for (unsigned b = 0; b < end; b++)se[k * 21 + b] = fmaxf(-25.f, se[k * 21 + b] - shift);
    }
    if (!cats_native_opus_range_encoder_init(&ae, alt + 1, bytes - 1) &&
        !cats_opus_celt_write_blocks_core_v1621(&ae, lm, end, sx[0], sx[1], ch, st.energy, se, &ap, &as, allow5 >= 6 && CATS_OPUS_CELT_LOW_ENERGY_SEARCH_V1618 && bytes<40u * ch, 1, 1, allow5 >= 6 ? allow5 - 5u : 0u) && cats_opus_celt_finishable_v1619(&ae)) {
      memcpy(pkt, alt, bytes);
      e = ae;
      e.buf = pkt + 1;
      t = st;
      pulses = ap;
      splits = as;
    }
  }
  uint32_t range = e.rng;
  if (cats_hybrid1428_finish(&e))return -2;
  cats_opus_celt_long_packet_v1615 m;
  memset(&m, 0, sizeof(m));
  m.packet_bytes = bytes;
  m.packet_samples = (unsigned)frames;
  m.bandwidth = c->bandwidth;
  m.packet_ms = c->packet_ms;
  m.final_range = range;
  m.pulses = pulses;
  m.splits = splits;
  t.packets++;
  memcpy(out, pkt, bytes);
  *meta = m;
  *s = t;
  return 0;
}


/* v1617 sample-count API: 120/240/480/960 samples at 48 kHz.
 * The internal packet_ms=0 sentinel is never accepted by prior public APIs. */
typedef struct {
  unsigned channels, frame_samples, bandwidth, packet_bytes;
} cats_opus_celt_frame_config_v1617;
typedef struct {
  cats_opus_celt_long_encoder_v1615 core;
} cats_opus_celt_frame_encoder_v1617;
typedef struct {
  unsigned packet_bytes, packet_samples, bandwidth, duration_us;
  uint32_t final_range;
  size_t pulses, splits;
} cats_opus_celt_frame_packet_v1617;
static inline unsigned cats_opus_celt_samples_v1617(unsigned ms)
{
  return ms ? ms * 48u : 120u;
}
static inline int cats_opus_celt_ms_v1617(unsigned samples, unsigned *ms)
{
  if (samples != 120 && samples != 240 && samples != 480 && samples != 960)return -1;
  *ms = samples == 120 ? 0 : samples / 48u;
  return 0;
}


typedef cats_opus_celt_frame_config_v1617 cats_opus_celt_frame_config_v1622;
typedef cats_opus_celt_frame_encoder_v1617 cats_opus_celt_frame_encoder_v1622;
typedef cats_opus_celt_frame_packet_v1617 cats_opus_celt_frame_packet_v1622;
static inline int cats_opus_celt_frame_config_core_v1622(const cats_opus_celt_frame_config_v1622*c, cats_opus_celt_long_config_v1615*q)
{
  if (!c || cats_opus_celt_ms_v1617(c->frame_samples, &q->packet_ms))return -1;
  q->channels = c->channels;
  q->bandwidth = c->bandwidth;
  q->packet_bytes = c->packet_bytes;
  return cats_opus_celt_long_config_ok_core_v1616(q, 8) ? 0 : -1;
}
static inline int cats_opus_celt_frame_init_v1622(cats_opus_celt_frame_encoder_v1622*s, const cats_opus_celt_frame_config_v1622*c)
{
  cats_opus_celt_long_config_v1615 q;
  if (!s || cats_opus_celt_frame_config_core_v1622(c, &q))return -1;
  memset(s, 0, sizeof(*s));
  s->core.cfg = q;
  return 0;
}


/* v1624 adaptive spreading retains the v1622 state and plan layout. */
typedef cats_opus_celt_frame_config_v1622 cats_opus_celt_frame_config_v1624;
typedef cats_opus_celt_frame_encoder_v1622 cats_opus_celt_frame_encoder_v1624;
typedef cats_opus_celt_frame_packet_v1622 cats_opus_celt_frame_packet_v1624;
static inline int cats_opus_celt_frame_init_v1624(cats_opus_celt_frame_encoder_v1624*s, const cats_opus_celt_frame_config_v1624*c)
{
  return cats_opus_celt_frame_init_v1622(s, c);
}

static inline int cats_opus_celt_frame_encode_spectral_input_v1731(cats_opus_celt_frame_encoder_v1624*s, const void*pcm, unsigned fp, size_t frames, const cats_opus_celt_frame_config_v1624*plan, unsigned attenuation_db, unsigned anti_collapse, uint8_t*out, size_t cap, cats_opus_celt_frame_packet_v1624*meta)
{
  cats_opus_celt_long_config_v1615 q;
  cats_opus_celt_long_packet_v1615 m;
  if (anti_collapse > 1 || !s || !meta || (plan && cats_opus_celt_frame_config_core_v1622(plan, &q)))return -1;
  int rc = cats_opus_celt_long_encode_input_v1731(&s->core, pcm, fp, frames, plan ? &q : NULL, out, cap, &m, 16u+anti_collapse, attenuation_db);
  if (rc)return rc;
  cats_opus_celt_frame_packet_v1624 t;
  memset(&t, 0, sizeof(t));
  t.packet_bytes = m.packet_bytes;
  t.packet_samples = m.packet_samples;
  t.duration_us = m.packet_samples * 125u / 6u;
  t.bandwidth = m.bandwidth;
  t.final_range = m.final_range;
  t.pulses = m.pulses;
  t.splits = m.splits;
  *meta = t;
  return 0;
}


/* v1625 opt-in compact silence / DTX. Non-silent coding is v1624 spectral.
 * packet_bytes is the ordinary requested length, not a CBR promise. */
typedef cats_opus_celt_frame_config_v1624 cats_opus_celt_frame_config_v1625;
typedef cats_opus_celt_frame_packet_v1624 cats_opus_celt_frame_packet_v1625;
typedef struct {
  cats_opus_celt_frame_encoder_v1624 core;
  uint64_t coded_samples;
} cats_opus_celt_frame_encoder_v1625;
static inline int cats_opus_celt_frame_init_v1625(cats_opus_celt_frame_encoder_v1625*s, const cats_opus_celt_frame_config_v1625*c)
{
  if (!s)return -1;
  cats_opus_celt_frame_encoder_v1625 t;
  memset(&t, 0, sizeof(t));
  if (cats_opus_celt_frame_init_v1624(&t.core, c))return -1;
  *s = t;
  return 0;
}
static inline int cats_opus_celt_frame_encode_input_v1731(cats_opus_celt_frame_encoder_v1625*s, const void*pcm, unsigned fp, size_t frames, const cats_opus_celt_frame_config_v1625*plan, unsigned attenuation_db, unsigned anti_collapse, unsigned dtx, uint8_t*out, size_t cap, cats_opus_celt_frame_packet_v1625*meta)
{
  cats_opus_celt_long_config_v1615 q;
  cats_opus_celt_long_packet_v1615 m;
  if (!s || !pcm || !out || !meta || anti_collapse > 1 || dtx > 1 || attenuation_db > 24 || s->coded_samples > UINT64_MAX - frames || s->core.core.packets == UINT64_MAX)return -1;
  if (plan) {
    if (cats_opus_celt_frame_config_core_v1622(plan, &q))return -1;
  } else q = s->core.core.cfg;
  if (!cats_opus_celt_long_config_ok_core_v1616(&q, 16) || q.channels != s->core.core.cfg.channels || frames != cats_opus_celt_samples_v1617(q.packet_ms))return -1;
  if (cats_opus_celt_exact_quiet_input_v1731(&s->core.core, pcm, fp, frames)) {
    unsigned bytes = cats_opus_celt_quiet_bytes_v1625(&s->core.core, &q, (unsigned)frames, s->coded_samples, dtx);
    int rc = cats_opus_celt_quiet_encode_v1625(&s->core.core, &q, (unsigned)frames, bytes, out, cap, &m);
    if (rc)return rc;
    cats_opus_celt_frame_packet_v1625 t;
    memset(&t, 0, sizeof(t));
    t.packet_bytes = m.packet_bytes;
    t.packet_samples = m.packet_samples;
    t.duration_us = m.packet_samples * 125u / 6u;
    t.bandwidth = m.bandwidth;
    t.final_range = m.final_range;
    *meta = t;
  } else {
    int rc = cats_opus_celt_frame_encode_spectral_input_v1731(&s->core, pcm, fp, frames, plan, attenuation_db, anti_collapse, out, cap, meta);
    if (rc)return rc;
  }
  s->coded_samples += frames;
  return 0;
}


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_CELT_LONG_V1615 */

/* v1615: bounded, zero-heap CELT-only stream. Same packet timestamps,
 * pre-skip and 10 ms time-bin semantics as the Hybrid streaming API. */
#ifndef CATS_OPUS_CELT_LIVE_V1615
#define CATS_OPUS_CELT_LIVE_V1615
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_CELT_LIVE_V1615 */

/* v1629: native coupled CELT multichannel encoder. RFC 6716 Appendix B,
 * RFC 7845 sections 3 and 5.1.1. Input: interleaved WAVE-order PCM16,
 * 48 kHz, 1..8 channels; 2.5/5/10/20 ms. No external codec or heap.
 * All budgets include self-delimiting length bytes. LFE input must be
 * prefiltered by caller if desired; no speaker-dependent psychoacoustics. */
#ifndef CATS_OPUS_COUPLED_V1629
#define CATS_OPUS_COUPLED_V1629
#define CATS_OPUS_COUPLED_MAX_STREAMS_V1629 5u
#define CATS_OPUS_COUPLED_MAX_PACKET_V1629 6388u
#ifdef __cplusplus
extern "C" {
#endif


/* Vorbis order -> coded channel, and Vorbis order -> WAVE input index.
 * Family 0 for mono/stereo; conventional family-1 maps for 3..8. */
static inline int cats_opus_coupled_layout_v1629(unsigned ch, unsigned *streams, unsigned *coupled, uint8_t map[8], uint8_t input[8])
{
  static const uint8_t ns[8] = {1, 1, 2, 2, 3, 4, 4, 5}, nc[8] = {0, 1, 1, 2, 2, 2, 3, 3};
  static const uint8_t mapping[8][8] = {{0}, {0, 1}, {0, 2, 1}, {0, 1, 2, 3}, {0, 4, 1, 2, 3}, {0, 4, 1, 2, 3, 5}, {0, 4, 1, 2, 3, 5, 6}, {0, 6, 1, 2, 3, 4, 5, 7}};
  static const uint8_t wave[8][8] = {{0}, {0, 1}, {0, 2, 1}, {0, 1, 2, 3}, {0, 2, 1, 3, 4}, {0, 2, 1, 4, 5, 3}, {0, 2, 1, 5, 6, 4, 3}, {0, 2, 1, 6, 7, 4, 5, 3}};
  if (ch < 1 || ch > 8 || !streams || !coupled || !map || !input)return -1;
  *streams = ns[ch - 1];
  *coupled = nc[ch - 1];
  memset(map, 0, 8);
  memset(input, 0, 8);
  for (unsigned i = 0; i < ch; i++) {
    map[i] = mapping[ch - 1][i];
    input[map[i]] = wave[ch - 1][i];
  }
  return 0;
}


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_COUPLED_V1629 */

/* v1630: native multistream CELT grouped VBR/CBR packets, RFC 6716
 * sections 3.2 and Appendix B. Fixed frame and group duration per state;
 * energy-weighted bit budgets and optional rolling packet-count cap.
 * No external codec or heap allocation. 48 kHz WAVE-order PCM16. */
#ifndef CATS_OPUS_GROUP_V1630
#define CATS_OPUS_GROUP_V1630
#define CATS_OPUS_GROUP_MAX_PACKET_V1630 61440u
#define CATS_OPUS_GROUP_MAX_FRAMES_V1630 48u
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_GROUP_V1630 */

/* v1631: multistream Hybrid + per-logical-stream SILK LBRR, RFC 6716 B.
 * No external encoder SDK, no allocation; caller owns state. */
#ifndef CATS_OPUS_HYBRID_MULTI_V1631
#define CATS_OPUS_HYBRID_MULTI_V1631
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_HYBRID_MULTI_MAX_PACKET_V1631 1928u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_HYBRID_MULTI_V1631 */

/* v1632: multistream SILK + per-logical-stream SILK LBRR, RFC 6716 B.
 * No external encoder SDK, no allocation; caller owns state. */
#ifndef CATS_OPUS_SILK_MULTI_V1632
#define CATS_OPUS_SILK_MULTI_V1632
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_SILK_MULTI_MAX_PACKET_V1632 6388u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_SILK_MULTI_V1632 */

/* SPDX-License-Identifier: MPL-2.0
 * v1633: native rational anti-alias FIR and SILK streaming input.
 * 2 ms causal delay, Blackman window, 80% of target Nyquist cutoff.
 */
#ifndef CATS_OPUS_SILK_RESAMPLE_V1633
#define CATS_OPUS_SILK_RESAMPLE_V1633
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_RS_TAPS_V1633 385u
#define CATS_OPUS_RS_PHASES_V1633 160u
/* Worst actual pair is 44.1 -> 16 kHz: 160 phases x 178 taps. */
#define CATS_OPUS_RS_COEFFS_V1633 (160u*178u)
#define CATS_OPUS_RS_HISTORY_V1633 (384u*8u)
#define CATS_OPUS_RS_MAX_INPUT_V1633 (5760u*8u)
#define CATS_OPUS_RS_MAX_OUTPUT_V1633 (960u*8u)


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_SILK_RESAMPLE_V1633 */

/* v1634: native grouped multistream Hybrid encoding, RFC 6716 section 3
 * and Appendix B. Fixed frame configuration; 48 kHz WAVE-order PCM16.
 * Grouping does not carry LBRR: use v1631 for single-frame packet FEC.
 * State/output/metadata are transactional; no allocator or external SDK. */
#ifndef CATS_OPUS_HYBRID_GROUP_V1634
#define CATS_OPUS_HYBRID_GROUP_V1634
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_HYBRID_GROUP_MAX_FRAMES_V1634 12u
#define CATS_OPUS_HYBRID_GROUP_MAX_PACKET_V1634 11600u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_HYBRID_GROUP_V1634 */

/* SPDX-License-Identifier: MPL-2.0
 * v1635: rational-rate PCM input for native grouped CELT, grouped Hybrid,
 * and single-frame Hybrid with LBRR. No external resampler or codec SDK.
 * Integer phase across packets; 48 kHz bypass; 2.5 ms FIR delay otherwise.
 */
#ifndef CATS_OPUS_RATE_INPUT_V1635
#define CATS_OPUS_RATE_INPUT_V1635
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_RATE_TAPS_V1635 481u
#define CATS_OPUS_RATE_COEFFS_V1635 (160u*222u)
#define CATS_OPUS_RATE_HISTORY_V1635 (480u*8u)
#define CATS_OPUS_RATE_MAX_INPUT_V1635 (11520u*8u)
#define CATS_OPUS_RATE_MAX_OUTPUT_V1635 (5760u*8u)
#define CATS_OPUS_RATE_CELT_V1635 0u
#define CATS_OPUS_RATE_HYBRID_V1635 1u
#define CATS_OPUS_RATE_HYBRID_FEC_V1635 2u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_RATE_INPUT_V1635 */

/* SPDX-License-Identifier: MPL-2.0
 * v1636: expanded nine-rate SILK FIR and streaming input.
 * 2 ms causal delay, Blackman window, 80% of the lesser Nyquist.
 * Exact bypass for equal input and SILK rates.
 */
#ifndef CATS_OPUS_SILK_RESAMPLE_V1636
#define CATS_OPUS_SILK_RESAMPLE_V1636
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_RS_TAPS_V1636 385u
#define CATS_OPUS_RS_PHASES_V1636 160u
/* Worst actual pair is 44.1 -> 16 kHz: 160 phases x 178 taps. */
#define CATS_OPUS_RS_COEFFS_V1636 (160u*178u)
#define CATS_OPUS_RS_HISTORY_V1636 (384u*8u)
#define CATS_OPUS_RS_MAX_INPUT_V1636 (5760u*8u)
#define CATS_OPUS_RS_MAX_OUTPUT_V1636 (960u*8u)


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_SILK_RESAMPLE_V1636 */

/* SPDX-License-Identifier: MPL-2.0
 * v1636 unified native Opus encoder: select mode before emitting OpusHead.
 * Aggregate bitrate ceiling, no runtime SDK. */
#ifndef CATS_OPUS_GENERAL_V1636
#define CATS_OPUS_GENERAL_V1636
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_AUTO_V1636 0u
#define CATS_OPUS_CELT_V1636 1u
#define CATS_OPUS_SILK_V1636 2u
#define CATS_OPUS_HYBRID_V1636 3u
#define CATS_OPUS_HYBRID_FEC_V1636 4u
#define CATS_OPUS_AUDIO_V1636 0u
#define CATS_OPUS_VOICE_V1636 1u
#define CATS_OPUS_MUSIC_V1636 2u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_GENERAL_V1636 */

/* SPDX-License-Identifier: MPL-2.0
 * v1637: continuous grouped native Opus with per-packet duration/rate
 * reconfiguration, and bounded, allocation-free audio-only WebM mux.
 * RFC 6716 / RFC 7845 / RFC 9559, Matroska A_OPUS mapping. */
#ifndef CATS_OPUS_FLEX_WEBM_V1637
#define CATS_OPUS_FLEX_WEBM_V1637
#ifdef __cplusplus
extern "C" {
#endif


#define CATS_OPUS_WEBM_HEADER_MAX_V1637 512u
#define CATS_OPUS_WEBM_PACKET_MAX_V1637 (CATS_OPUS_GROUP_MAX_PACKET_V1630+128u)
#define CATS_OPUS_WEBM_SCALE_NS_V1637 500000u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_FLEX_WEBM_V1637 */

/* SPDX-License-Identifier: MPL-2.0
 * v1731: high precision input for native grouped CELT. Uses the shared
 * CELT encoder, resampling coefficients and packet/timestamp machinery.
 * Float32 CELT analysis is intentional; no PCM16 conversion or rounding.
 * SILK and Hybrid retain their original PCM16 API. */
#ifndef CATS_OPUS_CELT_PRECISION_V1731
#define CATS_OPUS_CELT_PRECISION_V1731
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_CELT_PRECISION_V1731 */

/* SPDX-License-Identifier: MPL-2.0
 * v1776: shared precision input for all four native Opus modes. SILK is
 * still a fixed-point codec: round once at its native sample rate. Hybrid
 * retains fractional history through both its anti-alias FIR and CELT MDCT.
 * The existing CELT path is unchanged. */
#ifndef CATS_OPUS_PRECISION_V1776
#define CATS_OPUS_PRECISION_V1776
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_PRECISION_V1776 */

/* SPDX-License-Identifier: MPL-2.0
 * v1759 duration-weighted, prefix-bounded native Opus packet ABR.
 * Clock unit: one aggregate packet byte = 384000 units, one coded
 * 48 kHz sample earns target_bps units. Container overhead excluded. */
#ifndef CATS_OPUS_ABR_V1759
#define CATS_OPUS_ABR_V1759
#ifdef __cplusplus
extern "C" {
#endif
#define CATS_OPUS_ABR_BYTE_UNITS_V1759 UINT64_C(384000)
#define CATS_OPUS_ABR_MAX_CREDIT_MS_V1759 60000u


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_ABR_V1759 */

/* SPDX-License-Identifier: MPL-2.0
 * v1775: exact duration-weighted Opus wire-payload CBR. The underlying
 * encoder still uses its native rate control; padding never alters audio. */
#ifndef CATS_OPUS_CBR_V1775
#define CATS_OPUS_CBR_V1775
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif
#endif /* CATS_OPUS_CBR_V1775 */

/* v1776 generic precision rate-control entry points. */
#ifdef __cplusplus
extern "C" {
#endif


#ifdef __cplusplus
}
#endif

#endif /* CATS_OPUS_SINGLE_DISTRIBUTION_V961 */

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
#ifndef CATS_OPUS_API_V1
#define CATS_OPUS_API_V1

static inline int cats_opus_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
  cats_opus_ogg_info info;
  size_t frames = 0;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (n < 4 || memcmp(src, "OggS", 4)) return CATS_ERR_FORMAT;
  int rc = cats_opus_ogg_decode_f32(src, n, NULL, 0, &frames, &info);
  if (rc) return rc == CATS_OPUS_FILE_UNSUPPORTED ? CATS_ERR_UNSUPPORTED : CATS_ERR_DECODE;
  if (!info.channels || info.channels > 2) return CATS_ERR_UNSUPPORTED;
  if (!frames || frames > ((size_t)1 << 28) / info.channels) return CATS_ERR_DECODE;
  size_t count = frames * info.channels;
  float *pcm = (float *)malloc(count * sizeof *pcm);
  if (!pcm) return CATS_ERR_NOMEM;
  size_t got = 0;
  /* Enable the longer CELT frames only for the single-stream player API.
   * Mapping family 1 has a separate, more restricted flag set. */
  unsigned flags = info.mapping_family ? 0u :
      CATS_OPUS_CELT_5MS | CATS_OPUS_CELT_MONO_10MS | CATS_OPUS_CELT_STEREO_10MS |
      CATS_OPUS_CELT_MONO_20MS | CATS_OPUS_CELT_STEREO_20MS;
  rc = cats_opus_ogg_decode_f32_ex(src, n, pcm, count, flags, &got, &info);
  if (rc || got != frames) {
    free(pcm);
    if (rc == CATS_OPUS_FILE_MEMORY) return CATS_ERR_NOMEM;
    return rc == CATS_OPUS_FILE_UNSUPPORTED ? CATS_ERR_UNSUPPORTED : CATS_ERR_DECODE;
  }
  out->pcm = (int32_t *)malloc(count * sizeof *out->pcm);
  if (!out->pcm) {
    free(pcm);
    return CATS_ERR_NOMEM;
  }
  /* The native reader already applies OpusHead gain, pre-skip and EOS trim. */
#ifdef CATS_AUDIO_DECODE_BITS
  out->bits = CATS_AUDIO_DECODE_BITS;
#else
  out->bits = 32;
#endif
  const double scale = ldexp(1.0, (int)out->bits - 1);
  for (size_t i = 0; i < count; i++) {
    double q = floor(pcm[i] * scale + 0.5);
    out->pcm[i] = (int32_t)(q >= scale ? scale - 1 : q < -scale ? -scale : q == q ? q : 0);
  }
  free(pcm);
  out->channels = info.channels;
  out->sample_rate = 48000;
  out->frames = frames;
  return CATS_OK;
}

/* One Opus packet (120..2880 frames of 48 kHz, mono or stereo) holding CELT frames. The encoder state only moves on success.
 * Returns the packet size, -1 for bad input, -2 when limit is too small, -3 on an internal error. */
static inline int cats_opus_celt_packet_encode(cats_opus_celt_frame_encoder_v1625 *core, unsigned channels, const float *pcm, int frames,
                                               int limit, uint8_t *out, size_t cap)
{
  /* Prefer 5 ms CELT subframes where the packet budget permits. Longer
   * subframes give the entropy coder enough bytes at lower rates. */
  static const int sizes[] = {120, 240, 480, 960};
  int chunk = 0, count = 0, each = 0, ch = (int)channels;
  if (!core || !pcm || !out || (ch != 1 && ch != 2)) return -1;
  for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
    if (frames % sizes[i]) continue;
    count = frames / sizes[i];
    if (count > 24) continue;
    each = (limit - 2) / count + 1;
    if (each >= 16 * ch) {
      chunk = sizes[i];
      break;
    }
  }
  if (!chunk) return -2;
  if (count == 1) each = limit;
  if (each > 1276) each = 1276;
  if (ch == 2 && chunk == 240 && each > 36) each = 36;
  if (ch == 2 && chunk == 480 && each > 45) each = 45;
  if (chunk == 960 && each > (ch == 1 ? 41 : 49)) each = ch == 1 ? 41 : 49;
  if (ch == 1 && chunk == 480 && each > 31) each = 31;
  cats_opus_celt_frame_encoder_v1625 next = *core;
  cats_opus_celt_frame_config_v1625 config = {channels, (unsigned)chunk, 20000, (unsigned)each};
  uint8_t packets[24][1276];
  cats_opus_packet pieces[24];
  for (int i = 0; i < count; i++) {
    cats_opus_celt_frame_packet_v1625 info;
    float scaled[960 * 2];
    for (int j = 0; j < chunk * ch; j++) {
      float x = pcm[i * chunk * ch + j];
      if (!isfinite(x)) return -1;
      scaled[j] = fmaxf(-1, fminf(1, x)) * 32768;
    }
    if (cats_opus_celt_frame_encode_input_v1731(&next, scaled, 1, (size_t)chunk, &config, 0, 1, 0, packets[i], sizeof(packets[i]), &info))
      return -3;
    pieces[i].data = packets[i];
    pieces[i].bytes = info.packet_bytes;
  }
  size_t bytes = pieces[0].bytes;
  if (count == 1) {
    if (bytes > cap) return -2;
    memcpy(out, packets[0], bytes);
  } else if (cats_opus_repacketize(pieces, (unsigned)count, out, cap, &bytes)) return -2;
  *core = next;
  return (int)bytes;
}

/* Windowed-sinc conversion of interleaved PCM to 48 kHz float (64 taps, exact rational phase). */
static inline float *cats_opus__to_48k(const cats_audio *a, size_t *frames)
{
  enum { HALF = 32 };
  const double pi = 3.14159265358979323846, gain = 1.0 / ldexp(1.0, (int)a->bits - 1);
  unsigned rate = a->sample_rate, x = rate, y = 48000, ch = a->channels;
  while (y) {
    unsigned t = x % y;
    x = y;
    y = t;
  }
  const unsigned up = 48000 / x, down = rate / x;
  if (a->frames > SIZE_MAX / 64 / up) return NULL;
  size_t n = (a->frames * up + down - 1) / down;
  float *out = (float *)malloc((n + 1920) * ch * sizeof *out);
  if (!out) return NULL;
  if (up == down) {
    for (size_t i = 0; i < n * ch; i++) out[i] = (float)(a->pcm[i] * gain);
  } else {
    const double cut = up < down ? 0.97 * up / down : 0.97;
    const int half = up < down ? (int)((uint64_t)HALF * down / up) + 1 : HALF;
    float *table = up <= 48000 / 50 ? (float *)malloc((size_t)up * 2 * half * sizeof *table) : NULL;
    float *line = (float *)malloc((size_t)2 * half * sizeof *line);
    if (!line) {
      free(table);
      free(out);
      return NULL;
    }
    for (size_t i = 0; i < n; i++) {
      uint64_t pos = (uint64_t)i * down;
      size_t base = (size_t)(pos / up);
      unsigned phase = (unsigned)(pos % up);
      float *w = table ? table + (size_t)phase * 2 * half : line;
      if (!table || i < up) { /* the first `up` outputs visit every phase once */
        double sum = 0;
        for (int k = 0; k < 2 * half; k++) {
          double d = (double)phase / up - (k - half + 1), v = d == 0 ? cut : sin(pi * cut * d) / (pi * d), t = d / half;
          v *= fabs(t) >= 1 ? 0 : 0.42 + 0.5 * cos(pi * t) + 0.08 * cos(2 * pi * t);
          w[k] = (float)v;
          sum += v;
        }
        for (int k = 0; k < 2 * half; k++) w[k] = (float)(w[k] / sum * gain);
      }
      for (unsigned c = 0; c < ch; c++) {
        float acc = 0;
        for (int k = 0; k < 2 * half; k++) {
          ptrdiff_t j = (ptrdiff_t)base + k - half + 1;
          if (j >= 0 && (size_t)j < a->frames) acc += w[k] * (float)a->pcm[(size_t)j * ch + c];
        }
        out[i * ch + c] = acc;
      }
    }
    free(table);
    free(line);
  }
  *frames = n;
  return out;
}

/* Ogg Opus, mono or stereo, any sample rate up to 192 kHz (coded at 48 kHz). Default bit rate: 128 kbit/s per channel. */
static inline int cats_opus_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  if (!in || !in->pcm || !in->frames || !in->channels || !in->sample_rate || in->bits < 8 || in->bits > 32 || !out || !out_n) return CATS_ERR_ARG;
  if (in->channels > 2 || in->sample_rate > 192000) return CATS_ERR_UNSUPPORTED;
  const unsigned ch = in->channels, skip = 120;
  int64_t bitrate = opt && opt->bitrate > 0 ? opt->bitrate : 128000 * (int64_t)ch;
  if (bitrate < 32000 * (int64_t)ch) bitrate = 32000 * (int64_t)ch;
  if (bitrate > 510000) bitrate = 510000;
  const int limit = (int)(bitrate / 400);
  size_t frames = 0, used = 0, cap, bytes = 0;
  float *pcm = cats_opus__to_48k(in, &frames);
  if (!pcm) return CATS_ERR_NOMEM;
  size_t count = (frames + skip + 959) / 960;
  memset(pcm + frames * ch, 0, (count * 960 - frames) * ch * sizeof *pcm);
  cats_opus_packet *packets = (cats_opus_packet *)calloc(count, sizeof *packets);
  cats_opus_celt_frame_encoder_v1625 *core = (cats_opus_celt_frame_encoder_v1625 *)calloc(1, sizeof *core);
  cats_opus_celt_frame_config_v1625 config = {ch, 480, 20000, 80u * ch};
  cap = count * (size_t)(limit + 16) + 4096;
  uint8_t *data = (uint8_t *)malloc(cap), *file = NULL;
  int rc = packets && core && data ? CATS_OK : CATS_ERR_NOMEM;
  if (!rc && cats_opus_celt_frame_init_v1625(core, &config)) rc = CATS_ERR_ENCODE;
  for (size_t i = 0; i < count && !rc; i++) {
    int n = cats_opus_celt_packet_encode(core, ch, pcm + i * 960 * ch, 960, limit, data + used, cap - used);
    if (n < 0) {
      rc = CATS_ERR_ENCODE;
      break;
    }
    packets[i].data = data + used;
    packets[i].bytes = (size_t)n;
    used += (size_t)n;
  }
  free(pcm);
  free(core);
  if (!rc) {
    cap = used + count * 64 + 4096;
    file = (uint8_t *)malloc(cap);
    if (!file) rc = CATS_ERR_NOMEM;
    else if (cats_opus_ogg_mux(packets, count, ch, skip, 1, frames + skip, file, cap, &bytes)) rc = CATS_ERR_ENCODE;
  }
  free(packets);
  free(data);
  if (rc) {
    free(file);
    return rc;
  }
  *out = file;
  *out_n = bytes;
  return CATS_OK;
}
#endif /* CATS_OPUS_API_V1 */

/* ==== cats common API (end) ==== */
