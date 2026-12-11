/* Copyright © 2026 Yuichiro Nakada / Project cats-codec
 * SPDX-License-Identifier: MPL-2.0
 *
 * JPEG 2000 Part 15 HT cleanup coding, ITU-T T.814 §§7.1–7.3 and Annex F.
 * Included by cats_jpeg2000.h after the common byte buffer helpers.
 */
#ifndef CATS_HTJ2K_H
#define CATS_HTJ2K_H

typedef struct {
  uint8_t context, rho, offset, embedded, implicit, code, length;
} cats_ht_code;
#include "cats_htj2k_tables.h"

typedef enum { CATS_HT_MAG, CATS_HT_MEL, CATS_HT_VLC } cats_ht_order;
typedef struct {
  cats_j2k__buf data;
  unsigned value, used, previous;
  cats_ht_order order;
} cats_ht_writer;

static inline void cats_ht_emit(cats_ht_writer *w)
{
  cats_j2k__put(&w->data, w->value, 1);
  w->previous = w->value;
  w->value = w->used = 0;
}

static inline void cats_ht_write(cats_ht_writer *w, unsigned value, unsigned bits)
{
  for (unsigned i = 0; i < bits; i++) {
    unsigned bit = (value >> (w->order == CATS_HT_MEL ? bits - i - 1 : i)) & 1u;
    unsigned stuffed = w->order != CATS_HT_VLC && w->previous == 255;
    unsigned position = w->order == CATS_HT_MEL ? 7 - stuffed - w->used : w->used;
    w->value |= bit << position;
    ++w->used;
    if (w->order == CATS_HT_VLC)
      stuffed = w->previous > 0x8f && (w->value & 127u) == 127u;
    if (w->used == 8 - stuffed) cats_ht_emit(w);
  }
}

static const uint8_t cats_ht_mel_exp[13] = {0,0,0,1,1,1,2,2,2,3,3,4,5};

static inline void cats_ht_mel_write(cats_ht_writer *w, unsigned *k, unsigned *run, int event)
{
  unsigned exponent = cats_ht_mel_exp[*k];
  if (event) {
    cats_ht_write(w, 0, 1);
    cats_ht_write(w, *run, exponent);
    *run = 0;
    if (*k) --*k;
  } else if (++*run == (1u << exponent)) {
    cats_ht_write(w, 1, 1);
    *run = 0;
    if (*k < 12) ++*k;
  }
}

typedef struct { unsigned code, prefix, suffix, length; } cats_ht_uvlc;

static inline cats_ht_uvlc cats_ht_uvlc_value(unsigned u)
{
  cats_ht_uvlc v = {0, 0, 0, 0};
  if (u == 1) { v.code = 1; v.prefix = 1; }
  else if (u == 2) { v.code = 2; v.prefix = 2; }
  else if (u >= 3) {
    v.prefix = 3;
    v.code = u < 5 ? 4 : 0;
    v.suffix = u < 5 ? u - 3 : u - 5;
    v.length = u < 5 ? 1 : 5;
  }
  return v;
}

static inline void cats_ht_write_pair(cats_ht_writer *vlc, cats_ht_writer *mel,
                                       unsigned *k, unsigned *run, int first,
                                       unsigned a, unsigned b)
{
  int shortcut = first && a > 2 && b && b <= 2;
  if (first && a && b) {
    int both = a > 2 && b > 2;
    cats_ht_mel_write(mel, k, run, both);
    if (both) { a -= 2; b -= 2; }
  }
  cats_ht_uvlc x = cats_ht_uvlc_value(a), y = cats_ht_uvlc_value(b);
  cats_ht_write(vlc, x.code, x.prefix);
  if (shortcut) cats_ht_write(vlc, b - 1, 1);
  else cats_ht_write(vlc, y.code, y.prefix);
  cats_ht_write(vlc, x.suffix, x.length);
  if (!shortcut) cats_ht_write(vlc, y.suffix, y.length);
}

static inline unsigned cats_ht_exponent(uint32_t value)
{
  return value ? cats_j2k__log2(value | 1u) + 1 : 1;
}

static inline unsigned cats_ht_context(const uint8_t *above, unsigned x,
                                        unsigned west, int first)
{
  if (first) return (west >> 1) | (west & 1);
  return (above[x] || above[x + 1]) |
         ((west & 12) ? 2u : 0u) |
         ((above[x + 2] || above[x + 3]) ? 4u : 0u);
}

static inline unsigned cats_ht_kappa(const uint8_t *above, unsigned x,
                                      unsigned rho, int first)
{
  unsigned e = 1;
  if (!first && (rho & (rho - 1)))
    for (unsigned i = 0; i < 4; i++)
      if (above[x + i] > e + 1) e = above[x + i] - 1;
  return e;
}

static inline const cats_ht_code *cats_ht_find_code(int first, unsigned context,
                                                     unsigned rho, unsigned hint)
{
  const cats_ht_code *table = first ? cats_ht_codes_0 : cats_ht_codes_1;
  size_t count = first ? sizeof cats_ht_codes_0 / sizeof *table : sizeof cats_ht_codes_1 / sizeof *table;
  const cats_ht_code *best = NULL;
  for (size_t i = 0; i < count; i++) {
    const cats_ht_code *entry = table + i;
    if (entry->context > context) break;
    if (entry->context != context || entry->rho != rho || entry->offset != (hint != 0)) continue;
    if ((hint & entry->embedded) != entry->implicit) continue;
    if (!best || entry->length < best->length) best = entry;
  }
  return best;
}

static inline int cats_ht_encode(cats_j2k__buf *output, const int32_t *plane,
                                  unsigned pitch, unsigned width, unsigned height,
                                  unsigned discard, unsigned max_bits)
{
  cats_ht_writer mag = {{0}, 0, 0, 0, CATS_HT_MAG};
  cats_ht_writer mel = {{0}, 0, 0, 0, CATS_HT_MEL};
  cats_ht_writer vlc = {{0}, 15, 4, 255, CATS_HT_VLC};
  unsigned k = 0, run = 0;
  uint8_t above[67] = {0}, below[67];
  int result = -1;
  size_t suffix;
  cats_j2k__put(&vlc.data, 255, 1);
  for (unsigned y = 0; y < height; y += 2) {
    unsigned west = 0;
    memset(below, 0, sizeof below);
    for (unsigned x = 0; x < width; x += 4) {
      unsigned offsets[2] = {0, 0};
      for (unsigned q = 0; q < 2 && x + 2 * q < width; q++) {
        unsigned xx = x + 2 * q, rho = 0, exponents[4] = {0}, greatest = 0;
        uint32_t samples[4] = {0};
        unsigned context = cats_ht_context(above, xx, west, y == 0);
        for (unsigned s = 0; s < 4; s++) {
          unsigned px = xx + s / 2, py = y + s % 2;
          if (px >= width || py >= height) continue;
          int32_t value = plane[(size_t)py * pitch + px];
          uint32_t magnitude = cats_j2k__mag(value) >> discard;
          if (!magnitude) continue;
          if (magnitude >= (1u << max_bits)) goto done;
          rho |= 1u << s;
          samples[s] = 2 * (magnitude - 1) + (value < 0);
          exponents[s] = cats_ht_exponent(samples[s]);
          if (exponents[s] > greatest) greatest = exponents[s];
          if (s & 1) below[px + 1] = (uint8_t)exponents[s];
        }
        west = rho;
        if (!context) {
          cats_ht_mel_write(&mel, &k, &run, rho != 0);
          if (!rho) continue;
        }
        unsigned kappa = cats_ht_kappa(above, xx, rho, y == 0);
        unsigned u = greatest > kappa ? greatest : kappa;
        unsigned hint = 0;
        if (u > kappa)
          for (unsigned s = 0; s < 4; s++)
            if (exponents[s] == greatest) hint |= 1u << s;
        const cats_ht_code *code = cats_ht_find_code(y == 0, context, rho, hint);
        if (!code) goto done;
        cats_ht_write(&vlc, code->code, code->length);
        offsets[q] = u - kappa;
        for (unsigned s = 0; s < 4; s++)
          if (rho & (1u << s))
            cats_ht_write(&mag, samples[s], u - ((code->embedded >> s) & 1u));
      }
      cats_ht_write_pair(&vlc, &mel, &k, &run, y == 0, offsets[0], offsets[1]);
    }
    memcpy(above, below, sizeof above);
  }
  if (run) cats_ht_write(&mel, 1, 1);
  if (mel.used) cats_ht_emit(&mel);
  if (vlc.used) cats_ht_emit(&vlc);
  if (mag.used) {
    unsigned limit = mag.previous == 255 ? 7 : 8;
    cats_ht_write(&mag, 255, limit - mag.used);
  }
  if (mag.data.n && mag.data.p[mag.data.n - 1] == 255) --mag.data.n;
  suffix = mel.data.n + vlc.data.n;
  if (mag.data.bad || mel.data.bad || vlc.data.bad || suffix < 2 || suffix > 4079) goto done;
  vlc.data.p[0] = (uint8_t)(suffix >> 4);
  vlc.data.p[1] = (uint8_t)((vlc.data.p[1] & 0xf0) | (suffix & 15));
  cats_j2k__append(output, mag.data.p, mag.data.n);
  cats_j2k__append(output, mel.data.p, mel.data.n);
  for (size_t i = vlc.data.n; i; --i) cats_j2k__put(output, vlc.data.p[i - 1], 1);
  result = output->bad ? -1 : 0;
done:
  free(mag.data.p);
  free(mel.data.p);
  free(vlc.data.p);
  return result;
}

typedef struct {
  const uint8_t *data;
  size_t pos, size;
  unsigned value, used, limit, previous;
  cats_ht_order order;
} cats_ht_reader;

static inline unsigned cats_ht_read(cats_ht_reader *r, unsigned bits)
{
  unsigned value = 0;
  for (unsigned i = 0; i < bits; i++) {
    if (r->used == r->limit) {
      unsigned byte = r->pos < r->size ?
        r->data[r->order == CATS_HT_VLC ? r->size - 1 - r->pos : r->pos] :
        (r->order == CATS_HT_VLC ? 0 : 255);
      if (r->order == CATS_HT_MEL && r->pos + 1 == r->size) byte |= 15;
      if (r->pos < r->size) ++r->pos;
      unsigned stuffed = r->order == CATS_HT_VLC ?
        (r->previous > 0x8f && (byte & 127u) == 127) : r->previous == 255;
      r->previous = r->value = byte;
      r->limit = 8 - stuffed;
      r->used = 0;
    }
    unsigned pos = r->order == CATS_HT_MEL ? r->limit - 1 - r->used : r->used;
    unsigned bit = (r->value >> pos) & 1u;
    value |= bit << (r->order == CATS_HT_MEL ? bits - 1 - i : i);
    ++r->used;
  }
  return value;
}

static inline int cats_ht_mel_read(cats_ht_reader *r, unsigned *k,
                                   unsigned *run, int *event)
{
  if (!*run && !*event) {
    unsigned exponent = cats_ht_mel_exp[*k];
    if (cats_ht_read(r, 1)) {
      *run = 1u << exponent;
      if (*k < 12) ++*k;
    } else {
      *run = cats_ht_read(r, exponent);
      *event = 1;
      if (*k) --*k;
    }
  }
  if (*run) { --*run; return 0; }
  *event = 0;
  return 1;
}

static inline const cats_ht_code *cats_ht_decode_code(cats_ht_reader *r,
                                                       int first, unsigned context)
{
  const cats_ht_code *table = first ? cats_ht_codes_0 : cats_ht_codes_1;
  size_t count = first ? sizeof cats_ht_codes_0 / sizeof *table : sizeof cats_ht_codes_1 / sizeof *table;
  cats_ht_reader peek = *r;
  unsigned bits = cats_ht_read(&peek, 7);
  for (size_t i = 0; i < count; i++) {
    const cats_ht_code *entry = table + i;
    if (entry->context > context) break;
    if (entry->context == context && (bits & ((1u << entry->length) - 1)) == entry->code) {
      cats_ht_read(r, entry->length);
      return entry;
    }
  }
  return NULL;
}

static inline unsigned cats_ht_read_prefix(cats_ht_reader *r)
{
  if (cats_ht_read(r, 1)) return 1;
  if (cats_ht_read(r, 1)) return 2;
  return cats_ht_read(r, 1) ? 3 : 5;
}

static inline unsigned cats_ht_read_suffix(cats_ht_reader *r, unsigned prefix)
{
  return prefix == 3 ? cats_ht_read(r, 1) : prefix == 5 ? cats_ht_read(r, 5) : 0;
}

static inline int cats_ht_decode(const uint8_t *data, size_t count,
                                  int32_t *plane, uint8_t *precision, unsigned pitch,
                                  unsigned width, unsigned height, unsigned shift)
{
  if (count < 2 || shift > 25) return -1;
  size_t suffix = 16u * data[count - 1] + (data[count - 2] & 15u);
  if (suffix < 2 || suffix > count || suffix > 4079) return -1;
  cats_ht_reader mag = {data, 0, count - suffix, 0, 0, 0, 0, CATS_HT_MAG};
  cats_ht_reader mel = {data + count - suffix, 0, suffix - 1, 0, 0, 0, 0, CATS_HT_MEL};
  unsigned nibble = data[count - 2] >> 4;
  cats_ht_reader vlc = {data + count - suffix, 1, suffix - 1,
                        nibble, 0, 4u - ((nibble & 7) == 7), data[count - 2] | 15u, CATS_HT_VLC};
  uint8_t above[67] = {0}, below[67];
  unsigned k = 0, run = 0;
  int event = 0;
  for (unsigned y = 0; y < height; y += 2) {
    unsigned west = 0;
    memset(below, 0, sizeof below);
    for (unsigned x = 0; x < width; x += 4) {
      const cats_ht_code *code[2] = {NULL, NULL};
      for (unsigned q = 0; q < 2 && x + 2 * q < width; q++) {
        unsigned context = cats_ht_context(above, x + 2 * q, west, y == 0);
        west = 0;
        if (!context && !cats_ht_mel_read(&mel, &k, &run, &event)) continue;
        code[q] = cats_ht_decode_code(&vlc, y == 0, context);
        if (!code[q]) return -1;
        west = code[q]->rho;
      }
      int a = code[0] && code[0]->offset, b = code[1] && code[1]->offset;
      int both = !y && a && b && cats_ht_mel_read(&mel, &k, &run, &event);
      unsigned pre_a = a ? cats_ht_read_prefix(&vlc) : 0;
      int shortcut = !y && a && b && !both && pre_a > 2;
      unsigned pre_b = b ? (shortcut ? 1 + cats_ht_read(&vlc, 1) : cats_ht_read_prefix(&vlc)) : 0;
      unsigned offsets[2];
      offsets[0] = pre_a + cats_ht_read_suffix(&vlc, pre_a) + 2 * both;
      offsets[1] = pre_b + (shortcut ? 0 : cats_ht_read_suffix(&vlc, pre_b)) + 2 * both;
      for (unsigned q = 0; q < 2; q++) {
        if (!code[q]) continue;
        unsigned xx = x + 2 * q, rho = code[q]->rho;
        unsigned u = offsets[q] + cats_ht_kappa(above, xx, rho, y == 0);
        if (u > 30) return -1;
        for (unsigned s = 0; s < 4; s++) {
          if (!(rho & (1u << s))) continue;
          unsigned px = xx + s / 2, py = y + s % 2;
          if (px >= width || py >= height) return -1;
          unsigned embedded = (code[q]->embedded >> s) & 1;
          if (embedded > u) return -1;
          unsigned bits = u - embedded;
          unsigned value = cats_ht_read(&mag, bits);
          value |= ((code[q]->implicit >> s) & 1u) << bits;
          unsigned magnitude = (value >> 1) + 1;
          if (magnitude > ((1u << 25) >> shift)) return -1;
          size_t at = (size_t)py * pitch + px;
          int32_t scaled = (int32_t)(magnitude << shift);
          plane[at] = value & 1 ? -scaled : scaled;
          if (precision) precision[at] = (uint8_t)shift;
          if (s & 1) below[px + 1] = (uint8_t)cats_ht_exponent(value);
        }
      }
    }
    memcpy(above, below, sizeof above);
  }
  return 0;
}
#endif
