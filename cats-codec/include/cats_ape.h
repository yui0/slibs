/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Monkey's Audio (.ape) decoder, C99/C++11 single header: file versions 3.95 to 3.99
 * (compression levels fast..insane, 16/24 bit, mono/stereo).  Independent implementation of the
 * published format: range coder with the 3.99 pivot Rice hybrid, cascaded sign-LMS NN filters,
 * stage 1/2 predictor, mid/side output.  Every frame resets the coder, so frames are decoded
 * independently.  Older (< 3.95) files return CATS_ERR_UNSUPPORTED.  Decode only.
 * Verified against the per-frame CRC stored in the file (crc32 of the frame's PCM bytes >> 1).
 *
 * Basic usage:
 *	cats_audio au;
 *	if (cats_ape_audio_decode(data, size, &au) == CATS_OK) {   // au.pcm: interleaved int32, au.bits significant bits
 *		... au.frames, au.channels, au.sample_rate ...
 *	}
 *	cats_audio_free(&au);
 *
 * Same API as every cats_*.h audio codec (CATS_OK = 0, errors are CATS_ERR_* < 0):
 *	int cats_ape_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
 */
#ifndef CATS_APE_H
#define CATS_APE_H
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CATS_APE_MODEL_ELEMENTS 64
static const uint16_t cats_ape__counts_3980[22] = {
	0, 19578, 36160, 48417, 56323, 60899, 63265, 64435, 64971, 65232, 65351,
	65416, 65447, 65466, 65476, 65482, 65485, 65488, 65490, 65491, 65492, 65493,
};
static const uint16_t cats_ape__counts_diff_3980[21] = {
	19578, 16582, 12257, 7906, 4576, 2366, 1170, 536, 261, 119, 65, 31, 19, 10, 6, 3, 3, 2, 1, 1, 1,
};
/* file versions < 3.98 use this model */
static const uint16_t cats_ape__counts_3970[22] = {
	0, 14824, 28224, 39348, 47855, 53994, 58171, 60926, 62682, 63786, 64463,
	64878, 65126, 65276, 65365, 65419, 65450, 65469, 65480, 65487, 65491, 65493,
};
static const uint16_t cats_ape__counts_diff_3970[21] = {
	14824, 13400, 11124, 8507, 6139, 4177, 2755, 1756, 1104, 677, 415, 248, 150, 89, 54, 31, 19, 11, 7, 4, 2,
};
static const uint16_t cats_ape__filter_orders[5][3] = {{0, 0, 0}, {16, 0, 0}, {64, 0, 0}, {32, 256, 0}, {16, 256, 1280}};
static const uint8_t cats_ape__filter_fracbits[5][3] = {{0, 0, 0}, {11, 0, 0}, {11, 0, 0}, {10, 13, 0}, {11, 13, 15}};

#define CATS_APE_SIGN(x) (((x) < 0) - ((x) > 0))
#define CATS_APE_HIST 4096

typedef struct {
	int order, fracbits, pos, avg, old;   /* old: file version < 3.98 (sign only adapt values) */
	int16_t *coef, *hist, *adapt;
} cats_ape_nn;

typedef struct { int k; unsigned ksum; } cats_ape_rice;

typedef struct {
	const uint8_t *ptr, *end;
	uint32_t low, range, help, buffer;
	int error;
} cats_ape_rc;

#define CATS_APE_PRED_ORDER 8
#define CATS_APE_PRED_SIZE 50
#define CATS_APE_PHIST 512
#define CATS_APE_YDELAYA (18 + CATS_APE_PRED_ORDER * 4)
#define CATS_APE_YDELAYB (18 + CATS_APE_PRED_ORDER * 3)
#define CATS_APE_XDELAYA (18 + CATS_APE_PRED_ORDER * 2)
#define CATS_APE_XDELAYB (18 + CATS_APE_PRED_ORDER)
#define CATS_APE_YADAPTA 18
#define CATS_APE_XADAPTA 14
#define CATS_APE_YADAPTB 10
#define CATS_APE_XADAPTB 5

typedef struct {
	int32_t hist[CATS_APE_PHIST + CATS_APE_PRED_SIZE];
	int32_t *buf;
	int32_t lastA[2], filterA[2], filterB[2];
	int32_t coeffsA[2][4], coeffsB[2][5];
} cats_ape_pred;

static inline void cats_ape__rc_start(cats_ape_rc *r)
{
	r->buffer = r->ptr < r->end ? *r->ptr++ : 0;
	r->low = r->buffer >> 1;
	r->range = 1u << 7;
}
static inline void cats_ape__rc_norm(cats_ape_rc *r)
{
	while (r->range <= 0x800000u) {
		if (!r->range) { r->error = 1; r->range = 0x1000000u; break; }   /* damaged stream: do not spin */
		r->buffer <<= 8;
		if (r->ptr < r->end) r->buffer += *r->ptr++;
		r->low = (r->low << 8) | ((r->buffer >> 1) & 0xff);
		r->range <<= 8;
	}
}
static inline int cats_ape__rc_culshift(cats_ape_rc *r, int shift)
{
	cats_ape__rc_norm(r);
	r->help = r->range >> shift;
	if (!r->help) { r->error = 1; return 0; }
	return (int)(r->low / r->help);
}
static inline void cats_ape__rc_update(cats_ape_rc *r, int sy, int lt)
{
	r->low -= r->help * (uint32_t)lt;
	r->range = r->help * (uint32_t)sy;
}
static inline int cats_ape__rc_bits(cats_ape_rc *r, int n)
{
	int sym = cats_ape__rc_culshift(r, n);
	cats_ape__rc_update(r, 1, sym);
	return sym;
}
static inline int cats_ape__rc_symbol_t(cats_ape_rc *r, const uint16_t *counts, const uint16_t *diff)
{
	int sym, cf = cats_ape__rc_culshift(r, 16);
	if (cf > 65492) {
		sym = cf - 65535 + 63;
		cats_ape__rc_update(r, 1, cf);
		if (cf > 65535) r->error = 1;
		return sym;
	}
	sym = 0;
	while (counts[sym + 1] <= (unsigned)cf) sym++;
	cats_ape__rc_update(r, diff[sym], counts[sym]);
	return sym;
}
static inline int cats_ape__rc_symbol(cats_ape_rc *r) { return cats_ape__rc_symbol_t(r, cats_ape__counts_3980, cats_ape__counts_diff_3980); }
static inline void cats_ape__update_rice(cats_ape_rice *rc, unsigned x)
{
	int lim = rc->k ? (1 << (rc->k + 4)) : 0;
	rc->ksum += ((x + 1) / 2) - ((rc->ksum + 16) >> 5);
	if ((int)rc->ksum < lim) rc->k--;
	else if ((int)rc->ksum >= (1 << (rc->k + 5)) && rc->k < 24) rc->k++;
}
static inline int cats_ape__rc_culfreq(cats_ape_rc *r, int tot)
{
	cats_ape__rc_norm(r);
	r->help = r->range / (uint32_t)tot;
	if (!r->help) { r->error = 1; return 0; }
	return (int)(r->low / r->help);
}
/* file version >= 3.99: pivot based Rice/range hybrid */
static inline int cats_ape__value(cats_ape_rc *r, cats_ape_rice *rice)
{
	unsigned x, overflow, base;
	int pivot = (int)(rice->ksum >> 5);
	if (pivot == 0) pivot = 1;
	overflow = (unsigned)cats_ape__rc_symbol(r);
	if (overflow == CATS_APE_MODEL_ELEMENTS - 1) {
		overflow = (unsigned)cats_ape__rc_bits(r, 16) << 16;
		overflow |= (unsigned)cats_ape__rc_bits(r, 16);
	}
	if (pivot < 0x10000) {
		base = (unsigned)cats_ape__rc_culfreq(r, pivot);
		cats_ape__rc_update(r, 1, (int)base);
	} else {
		int base_hi = pivot, base_lo, bbits = 0;
		while (base_hi & ~0xffff) {
			base_hi >>= 1;
			bbits++;
		}
		base_hi = cats_ape__rc_culfreq(r, base_hi + 1);
		cats_ape__rc_update(r, 1, base_hi);
		base_lo = cats_ape__rc_culfreq(r, 1 << bbits);
		cats_ape__rc_update(r, 1, base_lo);
		base = ((unsigned)base_hi << bbits) + (unsigned)base_lo;
	}
	x = base + overflow * (unsigned)pivot;
	cats_ape__update_rice(rice, x);
	return (x & 1) ? (int)(x >> 1) + 1 : -(int)(x >> 1);
}

/* file versions 3.95 .. 3.97: the 3.97 model, then the low bits of a value coded with k - 1 bits (the escape
 * symbol carries the bit count itself); no pivot */
static inline int cats_ape__value_old(cats_ape_rc *r, cats_ape_rice *rice)
{
	unsigned x, overflow;
	int tmpk;
	overflow = (unsigned)cats_ape__rc_symbol_t(r, cats_ape__counts_3970, cats_ape__counts_diff_3970);
	if (overflow == CATS_APE_MODEL_ELEMENTS - 1) {
		tmpk = cats_ape__rc_bits(r, 5);
		overflow = 0;
	} else tmpk = rice->k < 1 ? 0 : rice->k - 1;
	if (tmpk > 24) { r->error = 1; return 0; }
	if (tmpk <= 16) x = (unsigned)cats_ape__rc_bits(r, tmpk);
	else {
		x = (unsigned)cats_ape__rc_bits(r, 16);
		x |= (unsigned)cats_ape__rc_bits(r, tmpk - 16) << 16;
	}
	x += overflow << tmpk;
	cats_ape__update_rice(rice, x);
	return (x & 1) ? (int)(x >> 1) + 1 : -(int)(x >> 1);
}

static inline int cats_ape__nn_init(cats_ape_nn *f, int order, int fracbits, int old)
{
	f->old = old;
	f->order = order;
	f->fracbits = fracbits;
	f->pos = order * 2;
	f->avg = 0;
	f->coef = (int16_t *)calloc((size_t)order, sizeof(int16_t));
	f->hist = (int16_t *)calloc(CATS_APE_HIST + (size_t)order * 2, sizeof(int16_t));
	f->adapt = (int16_t *)calloc(CATS_APE_HIST + (size_t)order * 2, sizeof(int16_t));
	return f->coef && f->hist && f->adapt ? 0 : -1;
}
static inline void cats_ape__nn_free(cats_ape_nn *f)
{
	free(f->coef);
	free(f->hist);
	free(f->adapt);
	memset(f, 0, sizeof *f);
}
static inline void cats_ape__nn_run(cats_ape_nn *f, int32_t *data, int count)
{
	const int order = f->order, fb = f->fracbits;
	while (count--) {
		const int16_t *d = f->hist + f->pos - order, *a = f->adapt + f->pos - order;
		int32_t in = *data, res;
		int sgn = CATS_APE_SIGN(in), i, absres;
		uint32_t acc = 0;
		for (i = 0; i < order; i++) acc += (uint32_t)((int32_t)f->coef[i] * (int32_t)d[i]);
		if (sgn > 0) for (i = 0; i < order; i++) f->coef[i] = (int16_t)(f->coef[i] + a[i]);
		else if (sgn < 0) for (i = 0; i < order; i++) f->coef[i] = (int16_t)(f->coef[i] - a[i]);
		res = (int32_t)acc;
		res = (res + (1 << (fb - 1))) >> fb;
		res += in;
		*data++ = res;
		f->hist[f->pos] = (int16_t)(res > 32767 ? 32767 : res < -32768 ? -32768 : res);
		absres = res < 0 ? -res : res;
		if (f->old) {
			f->adapt[f->pos] = (int16_t)(res == 0 ? 0 : ((res >> 28) & 8) - 4);
			f->adapt[f->pos - 4] >>= 1;
			f->adapt[f->pos - 8] >>= 1;
		} else {
		if (absres)
			f->adapt[f->pos] = (int16_t)(CATS_APE_SIGN(res) * (8 << ((absres > f->avg * 3) + (absres > f->avg * 4 / 3))));
		else
			f->adapt[f->pos] = 0;
		f->avg += (absres - f->avg) / 16;
		f->adapt[f->pos - 1] >>= 1;
		f->adapt[f->pos - 2] >>= 1;
		f->adapt[f->pos - 8] >>= 1;
		}
		f->pos++;
		if (f->pos == CATS_APE_HIST + order * 2) {
			memmove(f->hist, f->hist + f->pos - order * 2, (size_t)order * 2 * sizeof(int16_t));
			memmove(f->adapt, f->adapt + f->pos - order * 2, (size_t)order * 2 * sizeof(int16_t));
			f->pos = order * 2;
		}
	}
}

static inline void cats_ape__pred_init(cats_ape_pred *p)
{
	memset(p, 0, sizeof *p);
	p->buf = p->hist;
	for (int c = 0; c < 2; c++) {
		p->coeffsA[c][0] = 360;
		p->coeffsA[c][1] = 317;
		p->coeffsA[c][2] = -109;
		p->coeffsA[c][3] = 98;
	}
}
static inline int32_t cats_ape__pred_update(cats_ape_pred *p, int32_t decoded, int filter, int delayA, int delayB, int adaptA, int adaptB)
{
	int32_t predictionA, predictionB, sign;
	int32_t *b = p->buf;
	b[delayA] = p->lastA[filter];
	b[adaptA] = CATS_APE_SIGN(b[delayA]);
	b[delayA - 1] = b[delayA] - b[delayA - 1];
	b[adaptA - 1] = CATS_APE_SIGN(b[delayA - 1]);
	predictionA = b[delayA] * p->coeffsA[filter][0] + b[delayA - 1] * p->coeffsA[filter][1] +
	              b[delayA - 2] * p->coeffsA[filter][2] + b[delayA - 3] * p->coeffsA[filter][3];
	b[delayB] = p->filterA[filter ^ 1] - (((int32_t)((uint32_t)p->filterB[filter] * 31u)) >> 5);
	b[adaptB] = CATS_APE_SIGN(b[delayB]);
	b[delayB - 1] = b[delayB] - b[delayB - 1];
	b[adaptB - 1] = CATS_APE_SIGN(b[delayB - 1]);
	p->filterB[filter] = p->filterA[filter ^ 1];
	predictionB = b[delayB] * p->coeffsB[filter][0] + b[delayB - 1] * p->coeffsB[filter][1] +
	              b[delayB - 2] * p->coeffsB[filter][2] + b[delayB - 3] * p->coeffsB[filter][3] +
	              b[delayB - 4] * p->coeffsB[filter][4];
	p->lastA[filter] = decoded + ((int32_t)((uint32_t)predictionA + (uint32_t)(predictionB >> 1)) >> 10);
	p->filterA[filter] = p->lastA[filter] + (((int32_t)((uint32_t)p->filterA[filter] * 31u)) >> 5);
	sign = CATS_APE_SIGN(decoded);
	p->coeffsA[filter][0] += b[adaptA] * sign;
	p->coeffsA[filter][1] += b[adaptA - 1] * sign;
	p->coeffsA[filter][2] += b[adaptA - 2] * sign;
	p->coeffsA[filter][3] += b[adaptA - 3] * sign;
	p->coeffsB[filter][0] += b[adaptB] * sign;
	p->coeffsB[filter][1] += b[adaptB - 1] * sign;
	p->coeffsB[filter][2] += b[adaptB - 2] * sign;
	p->coeffsB[filter][3] += b[adaptB - 3] * sign;
	p->coeffsB[filter][4] += b[adaptB - 4] * sign;
	return p->filterA[filter];
}
static inline void cats_ape__pred_advance(cats_ape_pred *p)
{
	p->buf++;
	if (p->buf == p->hist + CATS_APE_PHIST) {
		memmove(p->hist, p->buf, CATS_APE_PRED_SIZE * sizeof *p->hist);
		p->buf = p->hist;
	}
}

/* Seek offsets are relative to the MAC header, after any ID3v2 prefix. */
static inline int cats_ape__skip_id3(const uint8_t **file, size_t *bytes)
{
	const uint8_t *p = *file;
	if (!p) return -1;
	if (*bytes < 10 || memcmp(p, "ID3", 3)) return 0;
	if (p[3] < 2 || p[3] > 4 || p[4] == 255 || ((p[6] | p[7] | p[8] | p[9]) & 128)) return -1;
	size_t n = 10 + ((size_t)p[6] << 21) + ((size_t)p[7] << 14) + ((size_t)p[8] << 7) + p[9];
	if (n > *bytes) return -1;
	if (p[3] == 4 && (p[5] & 16)) {
		if (*bytes - n < 10 || memcmp(p + n, "3DI", 3) || memcmp(p + n + 3, p + 3, 7)) return -1;
		n += 10;
	}
	*file += n;
	*bytes -= n;
	return 0;
}

static inline uint32_t cats_ape__le32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline unsigned cats_ape__le16(const uint8_t *p) { return p[0] | (p[1] << 8); }

typedef struct {
	unsigned version, level, flags, blocks_per_frame, final_blocks, total_frames, bps, channels, rate;
	size_t seek_off;
	uint32_t wav_header_bytes, wav_tail_bytes;
	const uint8_t *md5;
	uint32_t *seek;
	size_t first;
} cats_ape_info;

/* file versions 3.95 .. 3.97: 'MAC ' version level flags channels rate wavheader wavtail frames finalblocks
 * [peak level] [seek element count], the stored wav header, then one 32 bit offset per frame */
static inline int cats_ape__parse_old(const uint8_t *d, size_t n, cats_ape_info *a)
{
	size_t p = 32, wavhdr, i, cand[2];
	uint32_t nseek;
	int t;
	if (n < 48) return -1;
	a->level = cats_ape__le16(d + 6);
	a->flags = cats_ape__le16(d + 8);
	a->channels = cats_ape__le16(d + 10);
	a->rate = cats_ape__le32(d + 12);
	a->wav_header_bytes = cats_ape__le32(d + 16);
	a->wav_tail_bytes = cats_ape__le32(d + 20);
	a->total_frames = cats_ape__le32(d + 24);
	a->final_blocks = cats_ape__le32(d + 28);
	a->blocks_per_frame = 73728u * 4u;
	a->bps = (a->flags & 1) ? 8 : (a->flags & 8) ? 24 : 16;
	if (a->flags & 4) p += 4;
	nseek = a->total_frames;
	if (a->flags & 16) {
		if (p + 4 > n) return -1;
		nseek = cats_ape__le32(d + p);
		p += 4;
	}
	if (!a->total_frames || a->total_frames > (1u << 24) || a->channels < 1 || a->channels > 2 ||
	    a->level < 1000 || a->level > 5000 || a->level % 1000) return -3;
	if (!a->final_blocks || a->final_blocks > a->blocks_per_frame) return -3;
	if (a->bps != 16 && a->bps != 24 && a->bps != 8) return -3;
	if (nseek < a->total_frames || nseek > (1u << 24)) return -1;
	wavhdr = (a->flags & 32) ? 0 : a->wav_header_bytes;
	cand[0] = p + wavhdr;   /* the stored wav header comes first ... */
	cand[1] = p;            /* ... or the seek table does */
	for (t = 0; t < 2; t++) {
		size_t end = cand[t] + (size_t)nseek * 4, first, prev;
		if (end > n) continue;
		first = prev = cats_ape__le32(d + cand[t]);
		if (first < end || first >= n) continue;
		for (i = 1; i < a->total_frames; i++) {
			size_t v = cats_ape__le32(d + cand[t] + i * 4);
			if (v < prev || v > n) break;
			prev = v;
		}
		if (i < a->total_frames) continue;
		a->seek_off = cand[t];
		return 0;
	}
	return -3;
}

static inline int cats_ape__parse(const uint8_t *d, size_t n, cats_ape_info *a)
{
	uint32_t desc, hdr, seekbytes, desc_off;
	memset(a, 0, sizeof *a);
	if (n < 76 || memcmp(d, "MAC ", 4)) return -1;
	a->version = cats_ape__le16(d + 4);
	if (a->version < 3950) return -2; /* formats before 3.95 are not supported */
	if (a->version < 3980) return cats_ape__parse_old(d, n, a);
	desc = desc_off = cats_ape__le32(d + 8);
	hdr = cats_ape__le32(d + 12);
	seekbytes = cats_ape__le32(d + 16);
	a->wav_header_bytes = cats_ape__le32(d + 20);
	a->wav_tail_bytes = cats_ape__le32(d + 32);
	a->md5 = d + 36;
	if (desc < 52 || hdr < 24 || (size_t)desc + hdr > n) return -1;
	d += desc;
	a->level = cats_ape__le16(d);
	a->flags = cats_ape__le16(d + 2);
	a->blocks_per_frame = cats_ape__le32(d + 4);
	a->final_blocks = cats_ape__le32(d + 8);
	a->total_frames = cats_ape__le32(d + 12);
	a->bps = cats_ape__le16(d + 16);
	a->channels = cats_ape__le16(d + 18);
	a->rate = cats_ape__le32(d + 20);
	if (!a->total_frames || a->total_frames > (1u << 24) || !a->blocks_per_frame || a->channels < 1 || a->channels > 2 ||
	    a->level < 1000 || a->level > 5000 || a->level % 1000) return -3;
	if (!a->final_blocks || a->final_blocks > a->blocks_per_frame) return -3;
	if (a->bps != 16 && a->bps != 24 && a->bps != 8) return -3;
	if ((size_t)seekbytes / 4 < a->total_frames) return -1;
	a->seek_off = (size_t)desc_off + hdr;
	return 0;
}

typedef struct {
	const uint8_t *file;
	size_t n, seek_off, total;
	cats_ape_info a;
	int fset, nlev;
	int32_t *pcm;
	size_t wbase; /* first block held in pcm (streaming: pcm holds one frame) */
} cats_ape_job;

/* One frame, decoded in pieces of up to 4608 blocks so that a caller can interleave playback with it (the frame
 * of a 3.99 file is up to 6.7 s of audio: decoding it in one go would stall a player for the whole time). */
typedef struct {
	cats_ape_rc r;
	cats_ape_rice riceX, riceY;
	uint32_t frameflags;
	unsigned done_blocks, nblocks;
	size_t written;
	int active;
} cats_ape_fs;

static inline void cats_ape__frame_end(cats_ape_fs *fs, cats_ape_nn nn[3][2])
{
	int l, c;
	for (l = 0; l < 3; l++)
		for (c = 0; c < 2; c++) cats_ape__nn_free(&nn[l][c]);
	fs->active = 0;
}

static inline int cats_ape__frame_begin(cats_ape_job *J, size_t fi, cats_ape_fs *fs, uint8_t **fbufp, size_t *fcapp, cats_ape_pred *pred, cats_ape_nn nn[3][2])
{
	const cats_ape_info *a = &J->a;
	const uint8_t *file = J->file;
	size_t n = J->n, seek_off = J->seek_off;
	size_t pos = cats_ape__le32(file + seek_off + fi * 4), first = cats_ape__le32(file + seek_off),
	       nxt = fi + 1 < a->total_frames ? cats_ape__le32(file + seek_off + (fi + 1) * 4) : n, skip, sz, i;
	const uint8_t *p;
	uint8_t *fbuf;
	uint32_t crc;
	int l, c;
	fs->active = 0;
	if (pos > n || nxt > n || nxt < pos || pos < first) return -1;
	skip = (pos - first) & 3;
	sz = nxt - pos + skip;
	if (sz + 16 > *fcapp) {
		uint8_t *nb = (uint8_t *)realloc(*fbufp, sz + 16);
		if (!nb) return -5;
		*fbufp = nb;
		*fcapp = sz + 16;
	}
	fbuf = *fbufp;
	memset(fbuf, 0, sz + 8);
	memcpy(fbuf, file + pos - skip, sz);
	/* the stream is read as big-endian 32-bit words from a little-endian file */
	for (i = 0; i + 4 <= sz + 8; i += 4) {
		uint8_t t0 = fbuf[i], t1 = fbuf[i + 1];
		fbuf[i] = fbuf[i + 3];
		fbuf[i + 1] = fbuf[i + 2];
		fbuf[i + 2] = t1;
		fbuf[i + 3] = t0;
	}
	p = fbuf + skip;
	fs->r.error = 0;
	fs->r.ptr = p;
	fs->r.end = fbuf + sz;
	if (fs->r.end - fs->r.ptr < 6) return -1;
	crc = (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
	fs->r.ptr += 4;
	fs->frameflags = 0;
	if (crc & 0x80000000u) {
		fs->frameflags = (uint32_t)fs->r.ptr[0] << 24 | fs->r.ptr[1] << 16 | fs->r.ptr[2] << 8 | fs->r.ptr[3];
		fs->r.ptr += 4;
	}
	fs->riceX.k = fs->riceY.k = 10;
	fs->riceX.ksum = fs->riceY.ksum = (1u << 10) * 16;
	fs->r.ptr++; /* first 8 bits are ignored */
	cats_ape__rc_start(&fs->r);
	memset(nn, 0, sizeof(cats_ape_nn) * 6);
	for (l = 0; l < J->nlev; l++)
		for (c = 0; c < (int)a->channels; c++)
			if (cats_ape__nn_init(&nn[l][c], cats_ape__filter_orders[J->fset][l], cats_ape__filter_fracbits[J->fset][l], a->version < 3980)) {
				cats_ape__frame_end(fs, nn);
				return -5;
			}
	cats_ape__pred_init(pred);
	fs->nblocks = fi + 1 == a->total_frames ? a->final_blocks : a->blocks_per_frame;
	fs->done_blocks = 0;
	fs->written = fi * (size_t)a->blocks_per_frame - J->wbase;
	fs->active = 1;
	return 0;
}

/* the next piece (<= 4608 blocks) of the frame into J->pcm; 0 on success */
static inline int cats_ape__frame_step(cats_ape_job *J, cats_ape_fs *fs, int32_t *dec[2], cats_ape_pred *pred, cats_ape_nn nn[3][2])
{
	const cats_ape_info *a = &J->a;
	cats_ape_rc r = fs->r;
	cats_ape_rice riceX = fs->riceX, riceY = fs->riceY;
	const uint32_t frameflags = fs->frameflags;
	unsigned cnt = fs->nblocks - fs->done_blocks < 4608 ? fs->nblocks - fs->done_blocks : 4608, k;
	size_t written = fs->written;
	int l;
#define VAL(r, rice) (a->version < 3980 ? cats_ape__value_old(r, rice) : cats_ape__value(r, rice))
	if (!cnt) return 0;
	{
		const int mono = a->channels == 1 || (frameflags & 4);
		int32_t *d0 = dec[0], *d1 = dec[1];
		if (frameflags & 3) { /* silence */
			for (k = 0; k < cnt; k++) { d0[k] = 0; d1[k] = 0; }
		} else if (mono) {
			for (k = 0; k < cnt; k++) d0[k] = VAL(&r, &riceY);
			for (l = 0; l < J->nlev; l++) cats_ape__nn_run(&nn[l][0], d0, (int)cnt);
			{
				int32_t cur = pred->lastA[0];
				for (k = 0; k < cnt; k++) {
					int32_t *b = pred->buf, A = d0[k], predA, sign;
					b[CATS_APE_YDELAYA] = cur;
					b[CATS_APE_YDELAYA - 1] = b[CATS_APE_YDELAYA] - b[CATS_APE_YDELAYA - 1];
					predA = b[CATS_APE_YDELAYA] * pred->coeffsA[0][0] + b[CATS_APE_YDELAYA - 1] * pred->coeffsA[0][1] +
					        b[CATS_APE_YDELAYA - 2] * pred->coeffsA[0][2] + b[CATS_APE_YDELAYA - 3] * pred->coeffsA[0][3];
					cur = A + (predA >> 10);
					b[CATS_APE_YADAPTA] = CATS_APE_SIGN(b[CATS_APE_YDELAYA]);
					b[CATS_APE_YADAPTA - 1] = CATS_APE_SIGN(b[CATS_APE_YDELAYA - 1]);
					sign = CATS_APE_SIGN(A);
					pred->coeffsA[0][0] += b[CATS_APE_YADAPTA] * sign;
					pred->coeffsA[0][1] += b[CATS_APE_YADAPTA - 1] * sign;
					pred->coeffsA[0][2] += b[CATS_APE_YADAPTA - 2] * sign;
					pred->coeffsA[0][3] += b[CATS_APE_YADAPTA - 3] * sign;
					cats_ape__pred_advance(pred);
					pred->filterA[0] = cur + (((int32_t)((uint32_t)pred->filterA[0] * 31u)) >> 5);
					d0[k] = pred->filterA[0];
				}
				pred->lastA[0] = cur;
			}
			for (k = 0; k < cnt; k++) d1[k] = d0[k];
		} else {
			for (k = 0; k < cnt; k++) {
				d0[k] = VAL(&r, &riceY);
				d1[k] = VAL(&r, &riceX);
			}
			for (l = 0; l < J->nlev; l++) {
				cats_ape__nn_run(&nn[l][0], d0, (int)cnt);
				cats_ape__nn_run(&nn[l][1], d1, (int)cnt);
			}
			for (k = 0; k < cnt; k++) {
				int32_t left, right;
				d0[k] = cats_ape__pred_update(pred, d0[k], 0, CATS_APE_YDELAYA, CATS_APE_YDELAYB, CATS_APE_YADAPTA, CATS_APE_YADAPTB);
				d1[k] = cats_ape__pred_update(pred, d1[k], 1, CATS_APE_XDELAYA, CATS_APE_XDELAYB, CATS_APE_XADAPTA, CATS_APE_XADAPTB);
				cats_ape__pred_advance(pred);
				left = d1[k] - (d0[k] / 2);
				right = left + d0[k];
				d0[k] = left;
				d1[k] = right;
			}
		}
		fs->r = r; fs->riceX = riceX; fs->riceY = riceY;
		if (r.error) return -4;
		for (k = 0; k < cnt; k++) {
			if (a->channels == 2) {
				J->pcm[(written + k) * 2] = dec[0][k];
				J->pcm[(written + k) * 2 + 1] = dec[1][k];
			} else J->pcm[written + k] = dec[0][k];
		}
		fs->written += cnt;
		fs->done_blocks += cnt;
	}
#undef VAL
	return 0;
}

static inline int cats_ape__frame(cats_ape_job *J, size_t fi, int32_t *dec[2], uint8_t **fbufp, size_t *fcapp, cats_ape_pred *pred, cats_ape_nn nn[3][2])
{
	cats_ape_fs fs;
	int rc = cats_ape__frame_begin(J, fi, &fs, fbufp, fcapp, pred, nn);
	if (rc) return rc;
	while (!rc && fs.done_blocks < fs.nblocks) rc = cats_ape__frame_step(J, &fs, dec, pred, nn);
	cats_ape__frame_end(&fs, nn);
	return rc;
}


/* Decode a whole file; frames run in order (each one is independent of the others). */
static inline int cats_ape_decode(const uint8_t *file, size_t n, int32_t **pcm_out, size_t *frames_out,
                                  unsigned *ch_out, unsigned *rate_out, unsigned *bits_out)
{
	cats_ape_job J;
	cats_ape_pred *pred;
	cats_ape_nn nn[3][2];
	int32_t *dec[2];
	uint8_t *fbuf = NULL;
	size_t fcap = 0, fi;
	int rc;
	memset(&J, 0, sizeof J);
	if (cats_ape__skip_id3(&file, &n)) return -1;
	rc = cats_ape__parse(file, n, &J.a);
	if (rc) return rc;
	J.file = file;
	J.n = n;
	J.seek_off = J.a.seek_off;
	if (J.seek_off + (size_t)J.a.total_frames * 4 > n) return -1;
	J.total = (size_t)(J.a.total_frames - 1) * J.a.blocks_per_frame + J.a.final_blocks;
	if (J.total > ((size_t)1 << 31) / (J.a.channels * sizeof(int32_t))) return -5;
	J.fset = (int)(J.a.level / 1000) - 1;
	for (fi = 0; fi < 3; fi++)
		if (cats_ape__filter_orders[J.fset][fi]) J.nlev++;
	J.pcm = (int32_t *)malloc((J.total * J.a.channels + 1) * sizeof *J.pcm);
	pred = (cats_ape_pred *)malloc(sizeof *pred);
	dec[0] = (int32_t *)malloc(4608 * sizeof(int32_t) + 64);
	dec[1] = (int32_t *)malloc(4608 * sizeof(int32_t) + 64);
	memset(nn, 0, sizeof nn);
	if (!J.pcm || !pred || !dec[0] || !dec[1]) rc = -5;
	for (fi = 0; !rc && fi < J.a.total_frames; fi++)
		rc = cats_ape__frame(&J, fi, dec, &fbuf, &fcap, pred, nn);
	free(pred);
	free(dec[0]);
	free(dec[1]);
	free(fbuf);
	if (rc) {
		free(J.pcm);
		return rc;
	}
	*pcm_out = J.pcm;
	*frames_out = J.total;
	*ch_out = J.a.channels;
	*rate_out = J.a.rate;
	*bits_out = J.a.bps;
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
#ifndef CATS_APE_API_V1
#define CATS_APE_API_V1

static inline int cats_ape_audio_decode(const uint8_t *src, size_t n, cats_audio *out)
{
	int32_t *p = NULL;
	size_t frames = 0;
	unsigned ch = 0, rate = 0, bits = 0;
	int rc;
	if (!src || !out) {
		return CATS_ERR_ARG;
	}
	memset(out, 0, sizeof *out);
	if (cats_ape__skip_id3(&src, &n) || n < 4 || memcmp(src, "MAC ", 4)) {
		return CATS_ERR_FORMAT;
	}
	rc = cats_ape_decode(src, n, &p, &frames, &ch, &rate, &bits);
	if (rc == -2 || (rc == -3 && n > 8 && src[4] + 256u * src[5] < 3950)) {
		return CATS_ERR_UNSUPPORTED;
	}
	if (rc == -5) {
		return CATS_ERR_NOMEM;
	}
	if (rc) {
		return CATS_ERR_DECODE;
	}
	if (bits == 8) {          /* 8 bit files are not verified */
		free(p);
		return CATS_ERR_UNSUPPORTED;
	}
	out->pcm = p;
	out->frames = frames;
	out->channels = ch;
	out->sample_rate = rate;
	out->bits = bits;
	return CATS_OK;
}
/* There is no encoder: use FLAC, WavPack or TTA. */
static inline int cats_ape_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
	(void)in;
	(void)opt;
	(void)out;
	(void)out_n;
	return CATS_ERR_UNSUPPORTED;
}

/* Streaming: APE frames are independent, so one frame (<= blocks_per_frame) is decoded on demand.
 *   cats_ape_stream *s = cats_ape_stream_open(data, n, &info);   // borrows data; info.frames/channels/sample_rate/bits
 *   cats_ape_stream_seek(s, frame); cats_ape_stream_read(s, frames, int32 *out); cats_ape_stream_close(s); */
typedef struct {
	cats_ape_job J;
	cats_ape_pred *pred;
	cats_ape_nn nn[3][2];
	cats_ape_fs fs;         /* the frame being decoded (it is decoded piece by piece, as far as playback needs) */
	int32_t *dec[2];
	uint8_t *fbuf;
	size_t fcap;
	int32_t *pcm;          /* decoded frame `cur` */
	long cur;              /* -1: none */
	size_t cur_blocks;
	uint64_t pos;
} cats_ape_stream;

static inline void cats_ape_stream_close(cats_ape_stream *s)
{
	if (!s) return;
	if (s->fs.active) cats_ape__frame_end(&s->fs, s->nn);
	free(s->pred); free(s->dec[0]); free(s->dec[1]); free(s->fbuf); free(s->pcm);
	free(s);
}

static inline cats_ape_stream *cats_ape_stream_open(const uint8_t *file, size_t n, cats_audio *info)
{
	cats_ape_stream *s;
	unsigned i;
	if (!info || cats_ape__skip_id3(&file, &n) || n < 76 || memcmp(file, "MAC ", 4)) return NULL;
	s = (cats_ape_stream *)calloc(1, sizeof *s);
	if (!s) return NULL;
	if (cats_ape__parse(file, n, &s->J.a) || s->J.a.bps == 8) goto fail;
	s->J.file = file;
	s->J.n = n;
	s->J.seek_off = s->J.a.seek_off;
	if (s->J.seek_off + (size_t)s->J.a.total_frames * 4 > n) goto fail;
	s->J.total = (size_t)(s->J.a.total_frames - 1) * s->J.a.blocks_per_frame + s->J.a.final_blocks;
	s->J.fset = (int)(s->J.a.level / 1000) - 1;
	for (i = 0; i < 3; i++)
		if (cats_ape__filter_orders[s->J.fset][i]) s->J.nlev++;
	s->pcm = (int32_t *)malloc(((size_t)s->J.a.blocks_per_frame * s->J.a.channels + 1) * sizeof *s->pcm);
	s->pred = (cats_ape_pred *)malloc(sizeof *s->pred);
	s->dec[0] = (int32_t *)malloc(4608 * sizeof(int32_t) + 64);
	s->dec[1] = (int32_t *)malloc(4608 * sizeof(int32_t) + 64);
	if (!s->pcm || !s->pred || !s->dec[0] || !s->dec[1]) goto fail;
	s->J.pcm = s->pcm;
	s->cur = -1;
	memset(info, 0, sizeof *info);
	info->frames = s->J.total;
	info->channels = s->J.a.channels;
	info->sample_rate = s->J.a.rate;
	info->bits = s->J.a.bps;
	return s;
fail:
	cats_ape_stream_close(s);
	return NULL;
}

static inline void cats_ape_stream_seek(cats_ape_stream *s, uint64_t frame)
{
	s->pos = frame > s->J.total ? s->J.total : frame;
}

static inline uint64_t cats_ape_stream_tell(const cats_ape_stream *s) { return s->pos; }

static inline size_t cats_ape_stream_read(cats_ape_stream *s, size_t frames, int32_t *out)
{
	size_t done = 0;
	const unsigned ch = s->J.a.channels;
	while (done < frames && s->pos < s->J.total) {
		size_t fi = (size_t)(s->pos / s->J.a.blocks_per_frame), off, n;
		if (s->cur != (long)fi) {
			if (s->fs.active) cats_ape__frame_end(&s->fs, s->nn);
			s->J.wbase = fi * (size_t)s->J.a.blocks_per_frame;
			if (cats_ape__frame_begin(&s->J, fi, &s->fs, &s->fbuf, &s->fcap, s->pred, s->nn)) { s->cur = -1; break; }
			s->cur = (long)fi;
			s->cur_blocks = s->fs.nblocks;
		}
		off = (size_t)(s->pos - s->J.wbase);
		n = s->cur_blocks - off;
		if (n > frames - done) n = frames - done;
		while (s->fs.done_blocks < off + n)   /* decode only as far as this read needs */
			if (cats_ape__frame_step(&s->J, &s->fs, s->dec, s->pred, s->nn)) {
				cats_ape__frame_end(&s->fs, s->nn);
				s->cur = -1;
				return done;
			}
		memcpy(out + done * ch, s->pcm + off * ch, n * ch * sizeof *out);
		done += n;
		s->pos += n;
	}
	return done;
}
#endif /* CATS_APE_API_V1 */

/* ==== cats common API (end) ==== */
