/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_HEIF_H
#define CATS_HEIF_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* A primary HEIF item's independently decodable bytes. Codec configuration
 * refers to the input buffer, while payload is owned by this structure. */
typedef struct {
  uint32_t id, type;
  unsigned width, height, components, depth;
  uint8_t *payload;
  size_t payload_size;
  const uint8_t *config;
  size_t config_size;
  unsigned matrix, full_range, has_nclx;
} cats_heif_item;

static inline void cats_heif_item_free(cats_heif_item *item)
{
  if (item) {
    free(item->payload);
    memset(item, 0, sizeof(*item));
  }
}

#define CATS_HEIF__TAG(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | \
                                   ((uint32_t)(c) << 8) | (uint32_t)(d))

typedef struct {
  const uint8_t *p;
  size_t n;
} cats_heif__span;

typedef struct {
  uint32_t type;
  cats_heif__span data;
} cats_heif__box;

static inline uint32_t cats_heif__big32(const uint8_t *p)
{
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static inline int cats_heif__get(cats_heif__span *s, unsigned bytes, uint64_t *value)
{
  if (bytes > 8 || bytes > s->n) return -1;
  *value = 0;
  for (unsigned i = 0; i < bytes; i++) *value = (*value << 8) | s->p[i];
  s->p += bytes;
  s->n -= bytes;
  return 0;
}

static inline int cats_heif__next(cats_heif__span *s, cats_heif__box *box)
{
  if (s->n < 8) return -1;
  uint64_t size = cats_heif__big32(s->p);
  unsigned head = 8;
  if (size == 1) {
    if (s->n < 16) return -1;
    size = ((uint64_t)cats_heif__big32(s->p + 8) << 32) | cats_heif__big32(s->p + 12);
    head = 16;
  } else if (!size) {
    size = s->n;
  }
  if (size < head || size > s->n) return -1;
  box->type = cats_heif__big32(s->p + 4);
  box->data = (cats_heif__span){s->p + head, (size_t)size - head};
  s->p += (size_t)size;
  s->n -= (size_t)size;
  return 0;
}

static inline int cats_heif__brand(uint32_t brand)
{
  return brand == CATS_HEIF__TAG('m','i','f','1') || brand == CATS_HEIF__TAG('m','i','f','2') ||
         brand == CATS_HEIF__TAG('h','e','i','c') || brand == CATS_HEIF__TAG('h','e','i','x') ||
         brand == CATS_HEIF__TAG('a','v','i','f') || brand == CATS_HEIF__TAG('j','2','k','i') ||
         brand == CATS_HEIF__TAG('j','p','g','i') || brand == CATS_HEIF__TAG('m','i','a','f');
}

static inline int cats_heif__type(cats_heif__span s, uint32_t wanted, uint32_t *type)
{
  uint64_t full, count;
  if (cats_heif__get(&s, 4, &full) || (full >> 24) > 1 ||
      cats_heif__get(&s, (full >> 24) ? 4 : 2, &count) || count > s.n / 8) return -1;
  for (uint64_t i = 0; i < count; i++) {
    cats_heif__box b;
    if (cats_heif__next(&s, &b)) return -1;
    if (b.type != CATS_HEIF__TAG('i','n','f','e')) continue;
    uint64_t version, id, protection, code;
    if (cats_heif__get(&b.data, 4, &version)) return -1;
    version >>= 24;
    if (version != 2 && version != 3) continue;
    if (cats_heif__get(&b.data, version == 3 ? 4 : 2, &id) ||
        cats_heif__get(&b.data, 2, &protection) || cats_heif__get(&b.data, 4, &code)) return -1;
    if (id == wanted) {
      if (protection || !code) return -1;
      *type = (uint32_t)code;
      return 0;
    }
  }
  return -1;
}

typedef struct {
  size_t offset, length;
} cats_heif__extent;

static inline int cats_heif__location(cats_heif__span s, uint32_t wanted, cats_heif__span source,
                                     cats_heif__span idat, size_t max, cats_heif_item *item)
{
  uint64_t version, fields, count;
  if (cats_heif__get(&s, 4, &version) || (version >>= 24) > 2 ||
      cats_heif__get(&s, 2, &fields) || cats_heif__get(&s, version == 2 ? 4 : 2, &count) ||
      count > s.n / 6) return -1;
  unsigned off_bits = (unsigned)(fields >> 12), length_bits = (unsigned)(fields >> 8 & 15);
  unsigned base_bits = (unsigned)(fields >> 4 & 15), index_bits = version ? (unsigned)fields & 15 : 0;
  if (off_bits > 8 || length_bits > 8 || base_bits > 8 || index_bits > 8) return -1;
  for (uint64_t i = 0; i < count; i++) {
    uint64_t id, method = 0, ref, base, n;
    if (cats_heif__get(&s, version == 2 ? 4 : 2, &id) ||
        (version && cats_heif__get(&s, 2, &method)) || cats_heif__get(&s, 2, &ref) ||
        cats_heif__get(&s, base_bits, &base) || cats_heif__get(&s, 2, &n)) return -1;
    if (id != wanted) {
      size_t bytes = (size_t)n * (index_bits + off_bits + length_bits);
      if (bytes > s.n) return -1;
      s.p += bytes;
      s.n -= bytes;
      continue;
    }
    if (ref || method > 1 || !n || n > 256 || (!length_bits && n != 1)) return -1;
    cats_heif__span payload = method ? idat : source;
    if (!payload.p || base > payload.n) return -1;
    cats_heif__extent extents[256];
    size_t sum = 0;
    for (uint64_t j = 0; j < n; j++) {
      uint64_t index, offset, length;
      if (cats_heif__get(&s, index_bits, &index) || cats_heif__get(&s, off_bits, &offset) ||
          cats_heif__get(&s, length_bits, &length) || offset > payload.n - base) return -1;
      size_t start = (size_t)(base + offset), available = payload.n - start;
      if (!length_bits) length = available;
      if (length > available || length > max - sum) return -1;
      extents[j] = (cats_heif__extent){start, (size_t)length};
      sum += (size_t)length;
    }
    if (!sum) return -1;
    uint8_t *p = (uint8_t*)malloc(sum);
    if (!p) return -2;
    item->payload = p;
    item->payload_size = sum;
    for (uint64_t j = 0; j < n; j++) {
      memcpy(p, payload.p + extents[j].offset, extents[j].length);
      p += extents[j].length;
    }
    return 0;
  }
  return -1;
}

static inline int cats_heif__property(const cats_heif__box *b, cats_heif_item *item)
{
  const uint8_t *p = b->data.p;
  size_t n = b->data.n;
  switch (b->type) {
    case CATS_HEIF__TAG('i','s','p','e'):
      if (n != 12 || cats_heif__big32(p)) return -1;
      item->width = cats_heif__big32(p + 4);
      item->height = cats_heif__big32(p + 8);
      return item->width && item->height ? 0 : -1;
    case CATS_HEIF__TAG('p','i','x','i'):
      if (n < 6 || cats_heif__big32(p) || n != (size_t)(5u + p[4])) return -1;
      item->components = p[4];
      item->depth = p[5];
      return 0;
    case CATS_HEIF__TAG('a','v','1','C'):
    case CATS_HEIF__TAG('h','v','c','C'):
    case CATS_HEIF__TAG('j','2','k','H'):
      item->config = p;
      item->config_size = n;
      return 0;
    case CATS_HEIF__TAG('c','o','l','r'):
      if (n < 4) return -1;
      if (cats_heif__big32(p) == CATS_HEIF__TAG('n','c','l','x')) {
        if (n < 11) return -1;
        item->matrix = ((unsigned)p[8] << 8) | p[9];
        item->full_range = p[10] >> 7;
        item->has_nclx = 1;
      }
      return 0;
    default:
      return 1;
  }
}

static inline int cats_heif__properties(cats_heif__span s, uint32_t wanted, cats_heif_item *item)
{
  cats_heif__span container = {NULL, 0};
  cats_heif__span associations = {NULL, 0};
  while (s.n) {
    cats_heif__box b;
    if (cats_heif__next(&s, &b)) return -1;
    if (b.type == CATS_HEIF__TAG('i','p','c','o')) container = b.data;
    else if (b.type == CATS_HEIF__TAG('i','p','m','a')) associations = b.data;
  }
  if (!container.p || !associations.p) return -1;
  uint64_t full, entries;
  if (cats_heif__get(&associations, 4, &full) || full >> 24 > 1 ||
      cats_heif__get(&associations, 4, &entries) || entries > associations.n / 3) return -1;
  unsigned wide = (unsigned)full & 1, large_id = (unsigned)(full >> 24);
  for (uint64_t i = 0; i < entries; i++) {
    uint64_t id, count;
    if (cats_heif__get(&associations, large_id ? 4 : 2, &id) ||
        cats_heif__get(&associations, 1, &count) || count > associations.n / (1u + wide)) return -1;
    for (uint64_t j = 0; j < count; j++) {
      uint64_t index;
      if (cats_heif__get(&associations, 1u + wide, &index)) return -1;
      if (id != wanted) continue;
      uint64_t essential = index >> (wide ? 15 : 7);
      index &= wide ? 32767u : 127u;
      if (!index) continue;
      cats_heif__span p = container;
      cats_heif__box b;
      while (index--) if (cats_heif__next(&p, &b)) return -1;
      int ret = cats_heif__property(&b, item);
      if (ret < 0 || (ret && essential)) return -1;
    }
  }
  return 0;
}

/* Extract the primary item of a local HEIF image. The result can be a
 * coded image or a derived-item descriptor. External references and unknown
 * essential properties are rejected. The result is unchanged on failure. */
static inline int cats_heif_primary(const uint8_t *data, size_t size, size_t max_payload,
                                    cats_heif_item *out)
{
  if (!data || !out || !max_payload) return -1;
  cats_heif__span source = {data, size}, file = source;
  cats_heif__span meta = {NULL, 0};
  int known = 0;
  while (file.n) {
    cats_heif__box b;
    if (cats_heif__next(&file, &b)) return -1;
    if (b.type == CATS_HEIF__TAG('f','t','y','p')) {
      if (b.data.n < 8) return -1;
      known = cats_heif__brand(cats_heif__big32(b.data.p));
      for (size_t i = 8; !known && b.data.n - i >= 4; i += 4)
        known = cats_heif__brand(cats_heif__big32(b.data.p + i));
    } else if (b.type == CATS_HEIF__TAG('m','e','t','a')) {
      if (meta.p || b.data.n < 4 || cats_heif__big32(b.data.p)) return -1;
      meta = (cats_heif__span){b.data.p + 4, b.data.n - 4};
    }
  }
  if (!meta.p || !known) return -1;
  cats_heif__span iinf = {NULL, 0}, iloc = {NULL, 0}, iprp = {NULL, 0}, idat = {NULL, 0};
  cats_heif_item item = {0};
  while (meta.n) {
    cats_heif__box b;
    if (cats_heif__next(&meta, &b)) return -1;
    switch (b.type) {
      case CATS_HEIF__TAG('p','i','t','m'): {
        uint64_t full, id;
        if (cats_heif__get(&b.data, 4, &full) || full >> 24 > 1 ||
            cats_heif__get(&b.data, (full >> 24) ? 4 : 2, &id) || !id || item.id) return -1;
        item.id = (uint32_t)id;
        break;
      }
      case CATS_HEIF__TAG('i','i','n','f'): iinf = b.data; break;
      case CATS_HEIF__TAG('i','l','o','c'): iloc = b.data; break;
      case CATS_HEIF__TAG('i','p','r','p'): iprp = b.data; break;
      case CATS_HEIF__TAG('i','d','a','t'): idat = b.data; break;
      default: break;
    }
  }
  if (!item.id || !iinf.p || !iloc.p || !iprp.p || cats_heif__type(iinf, item.id, &item.type) ||
      cats_heif__properties(iprp, item.id, &item) || !item.width || !item.height) return -1;
  int result = cats_heif__location(iloc, item.id, source, idat, max_payload, &item);
  if (!result) *out = item;
  return result;
}

#undef CATS_HEIF__TAG
#endif /* CATS_HEIF_H */
