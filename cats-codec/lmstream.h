/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * lmstream: incremental audio for plain audio files (wav / flac / dsf / dff / mp3 / adts aac) held in memory.
 *   XA *a = xa_open(map, n);          NULL if the format is not handled here
 *   xa_seek(a, frame); xa_read(a, buf, frames);   interleaved 4-byte samples, returns 0 at end:
 *     a->bits != 0  lossless source: int32, left-justified, `bits` significant (nothing is rounded)
 *     a->bits == 0  float32
 * wav is converted on the fly. flac / mp3 / adts are indexed once (frame offsets), then short runs of
 * frames are handed to the whole-file libcats decoder, with a few frames of pre-roll where the codec
 * carries state between frames (mp3 bit reservoir, aac overlap). Use one thread per handle.
 */
#ifndef LMSTREAM_H
#define LMSTREAM_H

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "libcats/codec.h"
/* whole-file decoders used for the lossy slices; override with ones that keep more than 16 bits */
#ifndef XA_DECODE_MP3
#define XA_DECODE_MP3 cats_shared_mp3_decode
#endif
#ifndef XA_DECODE_AAC
#define XA_DECODE_AAC cats_shared_aac_decode
#endif
#ifndef XA_DECODE_AC3
#define XA_DECODE_AC3 cats_shared_ac3_decode
#endif
#ifndef XA_DECODE_EAC3
#define XA_DECODE_EAC3 cats_shared_eac3_decode
#endif
#include "cats_dsd.h"
#ifdef XA_WITH_OPUS
#include "cats_opus.h"                /* native CELT/SILK decoder: Ogg Opus is decoded packet by packet */
#endif

#ifndef XA_OPUS_DECODE
#define XA_OPUS_DECODE NULL           /* define to cats_opus_audio_decode (after including cats_opus.h) to play opus */
#endif
typedef enum { XA_WAV, XA_SLICE, XA_OPUS, XA_DSD } XAKind;

typedef struct {
  XAKind kind;
  const uint8_t *f;
  size_t n;
  unsigned rate, ch;
  unsigned bits;                  /* lossless source: significant bits of the int32 output; 0: float32 output */
  uint64_t frames, pos;           /* total PCM frames; next frame to deliver */
  /* wav */
  size_t data_off, data_len;
  unsigned bps, block, is_float;
  /* sliced codecs */
  int (*decode)(const uint8_t *, size_t, cats_audio *);
  uint8_t *head;                  /* prepended to every slice (flac stream header / ogg header pages) */
  size_t head_n;
  size_t *off;                    /* per frame: file offset; off[count] == end of data */
  uint64_t *spos;                 /* per frame: first PCM frame; spos[count] == total */
  int patch;                      /* mp3 layer III: zero main_data_begin of the first frame of a slice */
  size_t count;
  unsigned pre;                   /* pre-roll frames */
  unsigned run;                   /* frames per decode call */
  size_t next;                    /* next frame index to decode */
  uint64_t drop;                  /* leading PCM frames of the next decode to discard */
  float *buf;
  size_t buf_n, buf_i, buf_cap;   /* PCM frames */
  uint8_t *tmp;
  size_t tmp_cap;
  cats_dsd_stream *dsd;           /* dsf / dff */
  /* ogg opus: packets are copied into pool (off[] indexes it), decoded by odec */
  uint8_t *pool;
  void *odec;
  size_t pre_left;                /* pre-roll packets still to decode and discard after a seek */
  unsigned preskip;
} XA;

static void xa_close(XA *a)
{
  if (!a) return;
  free(a->off); free(a->spos); free(a->head); free(a->buf); free(a->tmp); free(a->pool); free(a->odec);
  cats_dsd_stream_close(a->dsd);
  free(a);
}

/* ---------------------------------------------------------------- wav */

static inline uint32_t xa_u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static inline unsigned xa_u16(const uint8_t *p) { return p[0] | p[1] << 8; }

static XA *xa_open_wav(const uint8_t *f, size_t n)
{
  if (n < 44 || memcmp(f, "RIFF", 4) || memcmp(f + 8, "WAVE", 4)) return NULL;
  unsigned tag = 0, ch = 0, bits = 0, rate = 0, align = 0;
  size_t at = 12, doff = 0, dlen = 0;
  while (at + 8 <= n) {
    size_t sz = xa_u32(f + at + 4);
    if (!memcmp(f + at, "fmt ", 4) && sz >= 16 && at + 8 + sz <= n) {
      tag = xa_u16(f + at + 8); ch = xa_u16(f + at + 10); rate = xa_u32(f + at + 12);
      align = xa_u16(f + at + 20); bits = xa_u16(f + at + 22);
      if (tag == 0xfffe && sz >= 26) tag = xa_u16(f + at + 32);
    } else if (!memcmp(f + at, "data", 4)) {
      doff = at + 8;
      dlen = sz > n - doff ? n - doff : sz;       /* streamed / truncated files */
      break;
    }
    at += 8 + sz + (sz & 1);
  }
  if (!doff || !rate || !ch || ch > 8 || (tag != 1 && tag != 3) || align != ch * ((bits + 7) / 8) ||
      !(bits == 8 || bits == 16 || bits == 24 || bits == 32 || (tag == 3 && bits == 64)))
    return NULL;
  XA *a = (XA *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->kind = XA_WAV; a->f = f; a->n = n;
  a->rate = rate; a->ch = ch; a->bps = bits; a->block = align; a->is_float = tag == 3;
  a->bits = a->is_float ? 0 : bits;
  a->data_off = doff; a->data_len = dlen / align * align;
  a->frames = a->data_len / align;
  return a;
}

static size_t xa_read_wav(XA *a, void *out, size_t frames)
{
  if (a->pos >= a->frames) return 0;
  if (frames > a->frames - a->pos) frames = (size_t)(a->frames - a->pos);
  const uint8_t *p = a->f + a->data_off + (size_t)a->pos * a->block;
  size_t cnt = frames * a->ch;
  int32_t *o = (int32_t *)out;
  float *fo = (float *)out;
  for (size_t i = 0; i < cnt; i++, p += a->bps / 8) {
    switch (a->bps) {
    case 8: o[i] = (int32_t)((uint32_t)(p[0] ^ 0x80) << 24); break;      /* unsigned */
    case 16: o[i] = (int32_t)((uint32_t)xa_u16(p) << 16); break;
    case 24: o[i] = (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24); break;
    default:
      if (!a->is_float) o[i] = (int32_t)xa_u32(p);
      else if (a->bps == 64) { double d; memcpy(&d, p, 8); fo[i] = (float)d; }
      else memcpy(&fo[i], p, 4);
    }
  }
  a->pos += frames;
  return frames;
}

/* ---------------------------------------------------------------- dsf / dff */

static XA *xa_open_dsd(const uint8_t *f, size_t n)
{
  cats_dsd_stream *s;
  if (cats_dsd_stream_open(f, n, 0, 0, &s) != CATS_OK) return NULL;
  XA *a = s->frames ? (XA *)calloc(1, sizeof *a) : NULL;
  if (!a) { cats_dsd_stream_close(s); return NULL; }
  a->kind = XA_DSD; a->f = f; a->n = n; a->dsd = s;
  a->rate = s->pcm_rate; a->ch = s->info.channels; a->bits = 24; a->frames = s->frames;
  return a;
}

static size_t xa_read_dsd(XA *a, int32_t *out, size_t frames)
{
  size_t n = cats_dsd_stream_read(a->dsd, frames, out);
  for (size_t i = 0; i < n * a->ch; i++) out[i] = (int32_t)((uint32_t)out[i] << 8);
  a->pos += n;
  return n;
}

/* ---------------------------------------------------------------- frame indexes */

typedef struct { size_t *off; uint64_t *spos; size_t n, cap; } XAIdx;

static int xa_idx_add(XAIdx *x, size_t off, uint64_t spos)
{
  if (x->n + 2 > x->cap) {
    size_t c = x->cap ? x->cap * 2 : 4096;
    size_t *o = (size_t *)realloc(x->off, c * sizeof *o);
    if (!o) return -1;
    x->off = o;
    uint64_t *s = (uint64_t *)realloc(x->spos, c * sizeof *s);
    if (!s) return -1;
    x->spos = s;
    x->cap = c;
  }
  x->off[x->n] = off;
  x->spos[x->n] = spos;
  x->n++;
  return 0;
}

/* mpeg audio frame header at p: returns frame bytes (0 if invalid) */
static size_t xa_mpa_hdr(const uint8_t *p, unsigned *rate, unsigned *spf, unsigned *layer, unsigned *ch)
{
  static const unsigned br1[3][15] = {{0,32,64,96,128,160,192,224,256,288,320,352,384,416,448},
                                      {0,32,48,56,64,80,96,112,128,160,192,224,256,320,384},
                                      {0,32,40,48,56,64,80,96,112,128,160,192,224,256,320}};
  static const unsigned br2[2][15] = {{0,32,48,56,64,80,96,112,128,144,160,176,192,224,256},
                                      {0,8,16,24,32,40,48,56,64,80,96,112,128,144,160}};
  static const unsigned sr[3] = {44100, 48000, 32000};
  if (p[0] != 0xff || (p[1] & 0xe0) != 0xe0) return 0;
  unsigned ver = p[1] >> 3 & 3, lay = p[1] >> 1 & 3, bi = p[2] >> 4, si = p[2] >> 2 & 3, pad = p[2] >> 1 & 1;
  if (ver == 1 || !lay || bi == 0 || bi == 15 || si == 3) return 0;
  unsigned L = 4 - lay;                      /* 1..3 */
  unsigned r = sr[si] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2);
  unsigned br = (ver == 3 ? br1[L - 1][bi] : br2[L == 1 ? 0 : 1][bi]) * 1000;
  size_t len;
  if (L == 1) { len = (size_t)(12 * br / r + pad) * 4; *spf = 384; }
  else if (L == 2) { len = (size_t)(144 * br / r + pad); *spf = 1152; }
  else { len = (size_t)((ver == 3 ? 144 : 72) * br / r + pad); *spf = ver == 3 ? 1152 : 576; }
  *rate = r; *layer = L; *ch = (p[3] >> 6) == 3 ? 1 : 2;
  return len;
}

static int xa_index_mp3(XA *a)
{
  const uint8_t *f = a->f;
  size_t n = a->n, at = 0;
  if (n > 10 && !memcmp(f, "ID3", 3)) at = 10 + ((size_t)(f[6] & 127) << 21 | (size_t)(f[7] & 127) << 14 | (size_t)(f[8] & 127) << 7 | (f[9] & 127));
  XAIdx x = {0};
  unsigned rate = 0, spf = 0, layer = 0, ch = 0, r2, s2, l2, c2;
  uint64_t pos = 0;
  int first = 1;
  while (at + 4 <= n) {
    size_t len = xa_mpa_hdr(f + at, &r2, &s2, &l2, &c2);
    if (!len || at + len > n) { at++; continue; }
    unsigned rr, ss, ll, cc;
    xa_mpa_hdr(f + at, &rr, &ss, &ll, &cc);
    if (at + len + 4 <= n && !xa_mpa_hdr(f + at + len, &r2, &s2, &l2, &c2)) { at++; continue; }   /* need two in a row */
    if (rate && (rr != rate || ll != layer)) { at++; continue; }
    if (first) {                              /* Xing/Info frame carries no audio */
      first = 0;
      rate = rr; spf = ss; layer = ll; ch = cc;
      size_t k = at + (ll == 3 ? ((f[at + 1] >> 3 & 3) == 3 ? (cc == 1 ? 21 : 36) : (cc == 1 ? 13 : 21)) : 36);
      if (k + 4 <= n && (!memcmp(f + k, "Xing", 4) || !memcmp(f + k, "Info", 4))) { at += len; continue; }
    }
    if (xa_idx_add(&x, at, pos)) goto fail;
    pos += spf;
    at += len;
  }
  if (!x.n) goto fail;
  x.off[x.n] = at; x.spos[x.n] = pos;
  a->off = x.off; a->spos = x.spos; a->count = x.n;
  a->rate = rate; a->ch = ch; a->frames = pos;
  a->patch = layer == 3;                    /* Layer III: first frame of a slice cannot borrow earlier bytes */
  a->decode = XA_DECODE_MP3;
  a->pre = 3; a->run = 40;
  return 0;
fail:
  free(x.off); free(x.spos);
  return -1;
}

static int xa_index_adts(XA *a)
{
  static const unsigned rates[13] = {96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350};
  const uint8_t *f = a->f;
  size_t n = a->n, at = 0;
  XAIdx x = {0};
  unsigned fi = 99, ch = 0;
  uint64_t pos = 0;
  while (at + 7 <= n) {
    const uint8_t *h = f + at;
    if (!(h[0] == 0xff && (h[1] & 0xf6) == 0xf0)) { at++; continue; }
    unsigned f2 = h[2] >> 2 & 15, c2 = (h[2] & 1) << 2 | h[3] >> 6;
    size_t len = (size_t)(h[3] & 3) << 11 | (size_t)h[4] << 3 | h[5] >> 5;
    if (f2 > 12 || len < 8 || at + len > n || (fi != 99 && (f2 != fi || c2 != ch)) ||
        (at + len + 2 <= n && !(f[at + len] == 0xff && (f[at + len + 1] & 0xf6) == 0xf0))) { at++; continue; }
    fi = f2; ch = c2;
    if (xa_idx_add(&x, at, pos)) goto fail;
    pos += 1024;
    at += len;
  }
  if (x.n < 4 || !ch) goto fail;
  x.off[x.n] = at; x.spos[x.n] = pos;
  a->off = x.off; a->spos = x.spos; a->count = x.n;
  a->rate = rates[fi]; a->ch = ch == 7 ? 8 : ch; a->frames = pos;
  a->decode = XA_DECODE_AAC;
  a->pre = 2; a->run = 24;
  return 0;
fail:
  free(x.off); free(x.spos);
  return -1;
}

static uint8_t xa_crc8(const uint8_t *p, size_t n)
{
  uint8_t c = 0;
  for (size_t i = 0; i < n; i++) {
    c ^= p[i];
    for (int k = 0; k < 8; k++) c = c & 0x80 ? (uint8_t)(c << 1 ^ 7) : (uint8_t)(c << 1);
  }
  return c;
}

/* flac frame header at p (n bytes available): returns header-derived start sample, or -1 */
static int64_t xa_flac_hdr(const uint8_t *p, size_t n, unsigned fixed_bs, unsigned *bs_out)
{
  if (n < 16 || p[0] != 0xff || (p[1] & 0xfe) != 0xf8 || (p[3] & 1)) return -1;
  unsigned bc = p[2] >> 4, rc = p[2] & 15, var = p[1] & 1;
  if (!bc || rc == 15) return -1;
  size_t i = 4;
  unsigned lead = p[i];
  int extra = lead < 0x80 ? 0 : lead < 0xc0 ? -1 : lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : lead < 0xf8 ? 3 : lead < 0xfc ? 4 : lead < 0xfe ? 5 : lead == 0xfe ? 6 : -1;
  if (extra < 0) return -1;
  uint64_t v = extra == 0 ? lead : lead & (0x3f >> extra);
  for (int k = 1; k <= extra; k++) {
    if ((p[i + k] & 0xc0) != 0x80) return -1;
    v = v << 6 | (p[i + k] & 0x3f);
  }
  i += 1 + extra;
  unsigned bs;
  static const unsigned bst[16] = {0, 192, 576, 1152, 2304, 4608, 0, 0, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768};
  if (bc == 6) { bs = p[i] + 1u; i += 1; } else if (bc == 7) { bs = (p[i] << 8 | p[i + 1]) + 1u; i += 2; } else bs = bst[bc];
  if (rc == 12) i += 1; else if (rc == 13 || rc == 14) i += 2;
  if (i + 1 > n || xa_crc8(p, i) != p[i]) return -1;
  *bs_out = bs;
  return (int64_t)(var ? v : v * fixed_bs);
}

static int xa_index_flac(XA *a)
{
  const uint8_t *f = a->f;
  size_t n = a->n, at = 4;
  if (n < 42 || memcmp(f, "fLaC", 4) || (f[4] & 127) != 0) return -1;
  const uint8_t *s = f + 8;
  unsigned minbs = s[0] << 8 | s[1], maxbs = s[2] << 8 | s[3];
  unsigned rate = s[10] << 12 | s[11] << 4 | s[12] >> 4, ch = (s[12] >> 1 & 7) + 1;
  uint64_t total = (uint64_t)(s[13] & 15) << 32 | (uint64_t)s[14] << 24 | s[15] << 16 | s[16] << 8 | s[17];
  if (!rate || !total) return -1;                 /* unknown length: leave it to the whole-file path */
  /* skip metadata blocks */
  for (;;) {
    if (at + 4 > n) return -1;
    unsigned last = f[at] >> 7;
    size_t len = (size_t)f[at + 1] << 16 | f[at + 2] << 8 | f[at + 3];
    at += 4 + len;
    if (last) break;
  }
  XAIdx x = {0};
  unsigned fixed_bs = minbs == maxbs ? minbs : 0, bs;
  for (; at + 16 <= n; at++) {
    if (f[at] != 0xff) continue;
    int64_t sp = xa_flac_hdr(f + at, n - at, fixed_bs ? fixed_bs : 1, &bs);
    if (sp < 0 || (uint64_t)sp >= total || (x.n && (uint64_t)sp <= x.spos[x.n - 1])) continue;
    if (xa_idx_add(&x, at, (uint64_t)sp)) goto fail;
    at += 8;                                      /* a frame is never shorter than its header + subframes */
  }
  if (x.n < 2 || x.spos[0] != 0) goto fail;
  x.off[x.n] = n; x.spos[x.n] = total;
  a->off = x.off; a->spos = x.spos; a->count = x.n;
  a->rate = rate; a->ch = ch; a->frames = total;
  a->bits = ((s[12] & 1u) << 4 | s[13] >> 4) + 1;
  /* stream header with unknown length and no md5, then the frames of each slice */
  a->head = (uint8_t *)malloc(42);
  if (!a->head) goto fail;
  memcpy(a->head, f, 42);
  a->head[4] |= 0x80;
  a->head[8 + 13] &= 0xf0;
  memset(a->head + 8 + 14, 0, 4 + 16);
  a->head_n = 42;
  a->decode = cats_shared_flac_decode;
  a->pre = 0; a->run = 16;
  return 0;
fail:
  free(x.off); free(x.spos);
  return -1;
}


/* AC-3 (and E-AC-3: an independent frame together with the dependent frames that follow it) */
static int xa_index_ac3(XA *a)
{
  static const unsigned w48[38] = {64,64,80,80,96,96,112,112,128,128,160,160,192,192,224,224,256,256,320,320,384,384,448,448,512,512,640,640,768,768,896,896,1024,1024,1152,1152,1280,1280};
  static const unsigned w44[38] = {69,70,87,88,104,105,121,122,139,140,174,175,208,209,243,244,278,279,348,349,417,418,487,488,557,558,696,697,835,836,975,976,1114,1115,1253,1254,1393,1394};
  static const unsigned w32[38] = {96,96,120,120,144,144,168,168,192,192,240,240,288,288,336,336,384,384,480,480,576,576,672,672,768,768,960,960,1152,1152,1344,1344,1536,1536,1728,1728,1920,1920};
  static const unsigned rates[3] = {48000, 44100, 32000};
  const uint8_t *f = a->f;
  size_t n = a->n, at = 0;
  XAIdx x = {0};
  uint64_t pos = 0, unit = 0;
  unsigned rate = 0, spf = 0;
  int eac3 = -1;
  while (at + 8 <= n) {
    const uint8_t *h = f + at;
    if (h[0] != 0x0b || h[1] != 0x77) { at++; continue; }
    unsigned bsid = h[5] >> 3;
    size_t len = 0;
    unsigned fs = 0, sp = 1536, strm = 0;
    if (bsid <= 8) {
      unsigned fscod = h[4] >> 6, fc = h[4] & 63;
      if (fscod == 3 || fc > 37) { at++; continue; }
      len = 2u * (fscod == 0 ? w48[fc] : fscod == 1 ? w44[fc] : w32[fc]);
      fs = rates[fscod];
    } else if (bsid >= 11 && bsid <= 16) {
      strm = h[2] >> 6;
      len = 2u * (((size_t)(h[2] & 7) << 8 | h[3]) + 1);
      unsigned fscod = h[4] >> 6;
      if (fscod == 3) { at++; continue; }
      fs = rates[fscod];
      sp = 256u * (fscod == 3 ? 6 : (unsigned[]){1, 2, 3, 6}[h[4] >> 4 & 3]);
    } else { at++; continue; }
    if (len < 8 || at + len > n || (eac3 >= 0 && eac3 != (bsid > 10)) ||
        (at + len + 2 <= n && !(f[at + len] == 0x0b && f[at + len + 1] == 0x77))) { at++; continue; }
    eac3 = bsid > 10;
    if (!rate) { rate = fs; spf = sp; }
    if (!(eac3 && strm == 1)) {                   /* a dependent E-AC-3 frame belongs to the previous unit */
      if (xa_idx_add(&x, at, pos)) goto fail;
      pos += sp;
      unit++;
    }
    at += len;
  }
  if (x.n < 4 || !rate) goto fail;
  x.off[x.n] = at; x.spos[x.n] = pos;
  a->off = x.off; a->spos = x.spos; a->count = x.n;
  a->rate = rate; a->frames = pos;
  a->ch = 0;                                      /* learned from the first decoded slice */
  a->decode = eac3 ? XA_DECODE_EAC3 : XA_DECODE_AC3;
  a->pre = 1; a->run = 16;
  (void)spf; (void)unit;
  {                                               /* channel count: decode one short run */
    size_t b = x.n < 4 ? x.n : 4;
    cats_audio au;
    memset(&au, 0, sizeof au);
    if (a->decode(f + x.off[0], x.off[b] - x.off[0], &au) != CATS_OK || !au.channels) { cats_audio_free(&au); goto fail2; }
    a->ch = au.channels;
    if (au.sample_rate) a->rate = au.sample_rate;
    cats_audio_free(&au);
  }
  return 0;
fail2:
  a->off = NULL; a->spos = NULL; a->count = 0;
fail:
  free(x.off); free(x.spos);
  return -1;
}

/* ---------------------------------------------------------------- sliced read */

/* Layer III frame at h: bytes of side information (0 if the frame carries a CRC, which we cannot patch) */
static unsigned xa_mp3_side(const uint8_t *h)
{
  if (!(h[1] & 1)) return 0;
  unsigned mono = (h[3] >> 6) == 3;
  return (h[1] >> 3 & 3) == 3 ? (mono ? 17 : 32) : (mono ? 9 : 17);
}

static int xa_fill(XA *a)
{
  while (a->next < a->count) {
    size_t k = a->next, b = k + a->run < a->count ? k + a->run : a->count, s = k >= a->pre ? k - a->pre : 0;
    const size_t start = s;                        /* first frame whose output is wanted (after the pre-roll) */
    a->next = b;
    if (a->patch && s > 0) {
      /* A slice cannot borrow from frames it does not contain. Add frames in front whose side info is blanked
       * (they decode to silence) but whose main-data bytes still fill the bit reservoir (<= 255 bytes). */
      unsigned need = 255;
      while (s > 0 && need > 0) {
        s--;
        unsigned side = xa_mp3_side(a->f + a->off[s]), ov = 4 + (side ? 0 : 2) + side;
        size_t len = a->off[s + 1] - a->off[s];
        unsigned pl = len > ov ? (unsigned)(len - ov) : 0;
        need = pl >= need ? 0 : need - pl;
      }
    }
    uint64_t want_from = a->spos[k] + a->drop;     /* first PCM frame we must deliver */
    a->drop = 0;
    if (want_from >= a->spos[b]) continue;
    cats_audio au;
    int ok = 0;
    for (int attempt = 0; attempt < 8; attempt++) {
      size_t bytes = a->off[b] - a->off[s], need = a->head_n + bytes;
      if (need > a->tmp_cap) {
        uint8_t *t = (uint8_t *)realloc(a->tmp, need);
        if (!t) return -1;
        a->tmp = t; a->tmp_cap = need;
      }
      memcpy(a->tmp, a->head, a->head_n);
      memcpy(a->tmp + a->head_n, a->f + a->off[s], bytes);
      for (size_t t = s; a->patch && t < start; t++) {            /* reservoir-fill frames: blank the side info */
        uint8_t *h = a->tmp + a->head_n + (a->off[t] - a->off[s]);
        unsigned side = xa_mp3_side(h);
        if (side) memset(h + 4, 0, side);
      }
      memset(&au, 0, sizeof au);
      if (a->decode(a->tmp, need, &au) == CATS_OK) { ok = 1; break; }
      cats_audio_free(&au);
      if (!a->patch || s == 0) break;
      s--;                                        /* a bad frame in front can trip the decoder: start earlier */
    }
    if (!ok) continue;
    uint64_t base = a->spos[s];                   /* PCM frame index of au.pcm[0] */
    uint64_t skip = want_from > base ? want_from - base : 0;
    uint64_t end = a->spos[b] - base;
    if (end > au.frames) end = au.frames;
    if (skip >= end || au.channels != a->ch) { cats_audio_free(&au); continue; }
    size_t m = (size_t)(end - skip);
    if (m > a->buf_cap) {
      float *nb = (float *)realloc(a->buf, m * a->ch * sizeof *nb);
      if (!nb) { cats_audio_free(&au); return -1; }
      a->buf = nb; a->buf_cap = m;
    }
    double sc = ldexp(1.0, -(int)(au.bits ? au.bits - 1 : 15));
    const int32_t *src = au.pcm + (size_t)skip * a->ch;
    if (a->bits) {
      int32_t *o = (int32_t *)(void *)a->buf;
      for (size_t i = 0; i < m * a->ch; i++) o[i] = (int32_t)((uint32_t)src[i] << (32 - au.bits));
    } else {
      for (size_t i = 0; i < m * a->ch; i++) a->buf[i] = (float)(src[i] * sc);
    }
    a->buf_n = m; a->buf_i = 0;
    cats_audio_free(&au);
    return 0;
  }
  return -1;
}

static size_t xa_read_slice(XA *a, void *out, size_t frames)
{
  size_t done = 0;
  while (done < frames) {
    if (a->buf_i >= a->buf_n) {
      a->buf_i = a->buf_n = 0;
      if (xa_fill(a)) break;
      if (!a->buf_n) continue;
    }
    size_t m = a->buf_n - a->buf_i;
    if (m > frames - done) m = frames - done;
    memcpy((float *)out + done * a->ch, a->buf + a->buf_i * a->ch, m * a->ch * sizeof(float));
    a->buf_i += m; done += m; a->pos += m;
  }
  return done;
}

/* ---------------------------------------------------------------- ogg opus */

#ifdef XA_WITH_OPUS
#define XA_OPUS_FLAGS (CATS_NATIVE_OPUS_PN_CELT_5MS | CATS_NATIVE_OPUS_PN_CELT_STEREO_10MS | CATS_NATIVE_OPUS_PN_CELT_MONO_10MS | \
                       CATS_NATIVE_OPUS_PN_CELT_MONO_20MS | CATS_NATIVE_OPUS_PN_SILK_CELT_SWITCH | CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS)

static int xa_opus_reset(XA *a)
{
  return cats_native_opus_pn_open((cats_native_opus_pcm_native *)a->odec, a->head, a->head_n, XA_OPUS_FLAGS);
}

static XA *xa_open_opus(const uint8_t *f, size_t n)
{
  if (n < 47 || memcmp(f, "OggS", 4)) return NULL;
  XA *a = (XA *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->kind = XA_OPUS; a->f = f; a->n = n;
  uint8_t *cur = NULL, *pool = NULL;
  size_t curn = 0, curcap = 0, pooln = 0, poolcap = 0, pk = 0, cap = 0;
  uint32_t serial = 0;
  uint64_t last_gran = 0, cum = 0;
  int have_serial = 0;
  for (size_t at = 0; at + 27 <= n && !memcmp(f + at, "OggS", 4);) {
    unsigned nseg = f[at + 26];
    if (at + 27 + nseg > n) break;
    uint32_t ser = xa_u32(f + at + 14);
    uint64_t gran = (uint64_t)xa_u32(f + at + 6) | (uint64_t)xa_u32(f + at + 10) << 32;
    size_t body = at + 27 + nseg, bsz = 0;
    for (unsigned i = 0; i < nseg; i++) bsz += f[at + 27 + i];
    if (body + bsz > n) bsz = n - body;
    if (!have_serial) { serial = ser; have_serial = 1; }
    if (ser == serial) {
      size_t seg_at = body;
      for (unsigned i = 0; i < nseg && seg_at < n; i++) {
        size_t l = f[at + 27 + i];
        if (seg_at + l > n) l = n - seg_at;
        if (curn + l > curcap) {
          size_t nc = (curn + l) * 2 + 4096;
          uint8_t *t = (uint8_t *)realloc(cur, nc);
          if (!t) goto fail;
          cur = t; curcap = nc;
        }
        memcpy(cur + curn, f + seg_at, l); curn += l; seg_at += l;
        if (f[at + 27 + i] < 255) {               /* packet complete */
          if (a->head == NULL) {
            if (curn < 19 || memcmp(cur, "OpusHead", 8)) goto fail;
            a->head = (uint8_t *)malloc(curn);
            if (!a->head) goto fail;
            memcpy(a->head, cur, curn); a->head_n = curn;
            a->ch = cur[9]; a->preskip = cur[10] | cur[11] << 8; a->rate = 48000;
            if (a->ch < 1 || a->ch > 2 || cur[18] != 0) goto fail;       /* mapping family 0 only */
          } else if (curn >= 8 && !memcmp(cur, "OpusTags", 8)) {
          } else if (curn >= 1) {
            unsigned dur, frm;
            if (cats_native_opus_packet_samples(cur, curn, &dur, &frm)) goto fail;
            if (pk + 2 > cap) {
              size_t nc = cap ? cap * 2 : 1024;
              size_t *no = (size_t *)realloc(a->off, nc * sizeof *no);
              if (!no) goto fail;
              a->off = no;
              uint64_t *ns = (uint64_t *)realloc(a->spos, nc * sizeof *ns);
              if (!ns) goto fail;
              a->spos = ns; cap = nc;
            }
            if (pooln + curn > poolcap) {
              size_t nc = (pooln + curn) * 2 + 65536;
              uint8_t *t = (uint8_t *)realloc(pool, nc);
              if (!t) goto fail;
              pool = t; poolcap = nc;
            }
            memcpy(pool + pooln, cur, curn);
            a->off[pk] = pooln; a->spos[pk] = cum > a->preskip ? cum - a->preskip : 0;
            pooln += curn; cum += dur; pk++;
          }
          curn = 0;
        }
      }
      if (gran != ~(uint64_t)0 && gran) last_gran = gran;
    }
    at = body + bsz;
  }
  if (!a->head || !pk) goto fail;
  a->off[pk] = pooln; a->spos[pk] = cum > a->preskip ? cum - a->preskip : 0;
  a->pool = pool; a->count = pk;
  a->frames = (last_gran && last_gran < cum ? last_gran : cum);
  a->frames = a->frames > a->preskip ? a->frames - a->preskip : 0;
  a->spos[pk] = a->frames;
  free(cur);
  a->odec = calloc(1, sizeof(cats_native_opus_pcm_native));
  a->buf = (float *)malloc(5760u * 2u * sizeof(float));
  if (!a->odec || !a->buf) { cur = NULL; goto fail2; }
  a->buf_cap = 5760;
  if (xa_opus_reset(a)) goto fail2;
  return a;
fail:
  free(cur); free(pool);
fail2:
  xa_close(a);
  return NULL;
}

static size_t xa_read_opus(XA *a, float *out, size_t frames)
{
  size_t done = 0;
  while (done < frames && a->pos < a->frames) {
    if (a->buf_i < a->buf_n) {
      size_t m = a->buf_n - a->buf_i;
      if (m > frames - done) m = frames - done;
      if (m > a->frames - a->pos) m = (size_t)(a->frames - a->pos);
      memcpy(out + done * a->ch, a->buf + a->buf_i * a->ch, m * a->ch * sizeof(float));
      a->buf_i += m; done += m; a->pos += m;
      continue;
    }
    if (a->next >= a->count) break;
    size_t k = a->next++;
    unsigned got = 0;
    if (cats_native_opus_pn_packet((cats_native_opus_pcm_native *)a->odec, a->pool + a->off[k], a->off[k + 1] - a->off[k],
                                   -1, 0, a->buf, 5760u * a->ch, &got)) got = 0;
    if (a->pre_left) { a->pre_left--; continue; }  /* pre-roll: only warms up the decoder state */
    if (got <= a->drop) { a->drop -= got; continue; }
    a->buf_i = (size_t)a->drop; a->buf_n = got; a->drop = 0;
  }
  return done;
}

static void xa_seek_opus(XA *a, uint64_t frame)
{
  size_t lo = 0, hi = a->count;                  /* packet containing frame */
  while (hi - lo > 1) {
    size_t mid = (lo + hi) / 2;
    if (a->spos[mid] <= frame) lo = mid; else hi = mid;
  }
  size_t s = lo;                                  /* ~80 ms of pre-roll, at least two packets */
  while (s > 0 && (lo - s < 2 || a->spos[lo] - a->spos[s] < 9600)) s--;
  xa_opus_reset(a);
  a->next = s; a->pre_left = lo - s;
  a->drop = frame - a->spos[lo];
  a->buf_i = a->buf_n = 0;
}
#endif

/* ---------------------------------------------------------------- api */

static XA *xa_open(const uint8_t *f, size_t n)
{
  if (!f || n < 64) return NULL;
  XA *a = xa_open_wav(f, n);
  if (a) return a;
  a = xa_open_dsd(f, n);
  if (a) return a;
#ifdef XA_WITH_OPUS
  a = xa_open_opus(f, n);
  if (a) return a;
#endif
  a = (XA *)calloc(1, sizeof *a);
  if (!a) return NULL;
  a->kind = XA_SLICE; a->f = f; a->n = n;
  if (!xa_index_flac(a) || !xa_index_ac3(a) || !xa_index_adts(a) || !xa_index_mp3(a)) {
    /* adts is tried before mp3 only when the file really starts like one: mp3 headers also match 0xfff */
    return a;
  }
  xa_close(a);
  return NULL;
}

static void xa_seek(XA *a, uint64_t frame)
{
  if (frame > a->frames) frame = a->frames;
  a->pos = frame;
  if (a->kind == XA_WAV) return;
  if (a->kind == XA_DSD) { cats_dsd_stream_seek(a->dsd, frame); return; }
#ifdef XA_WITH_OPUS
  if (a->kind == XA_OPUS) { xa_seek_opus(a, frame); return; }
#endif
  size_t lo = 0, hi = a->count;                  /* last frame with spos <= frame */
  while (hi - lo > 1) {
    size_t mid = (lo + hi) / 2;
    if (a->spos[mid] <= frame) lo = mid; else hi = mid;
  }
  a->next = lo;
  a->drop = frame - a->spos[lo];
  a->buf_i = a->buf_n = 0;
}

static size_t xa_read(XA *a, void *out, size_t frames)
{
#ifdef XA_WITH_OPUS
  if (a->kind == XA_OPUS) return xa_read_opus(a, (float *)out, frames);
#endif
  if (a->kind == XA_DSD) return xa_read_dsd(a, (int32_t *)out, frames);
  return a->kind == XA_WAV ? xa_read_wav(a, out, frames) : xa_read_slice(a, out, frames);
}

#endif /* LMSTREAM_H */
