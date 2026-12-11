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
#include <math.h>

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

/* File metadata shared by AVIF and HEIC still images. */
#define CATS_HEIF_ITEMS_MAX_ITEMS 512
#define CATS_HEIF_ITEMS_MAX_REFS 1024
#define CATS_HEIF_ITEMS_MAX_REF_TARGETS 8192
#define CATS_HEIF_ITEMS_MAX_PIXELS ((uint64_t)1 << 28)

typedef struct {
  uint32_t kind; /* 'irot','imir','clap' */
  int a, b, c, d, e, f, g, h; /* irot: a=angle; imir: a=axis; clap: widthN/D heightN/D horizOffN/D vertOffN/D */
} cats_heif_items_xform;

typedef struct {
  uint32_t id, type;
  unsigned width, height, hidden, alpha;
  unsigned matrix, full_range, has_nclx, nclx_primaries, nclx_transfer;
  const uint8_t *config; size_t config_size;
  cats_heif_items_xform xf[6]; unsigned nxf;
} cats_heif_items_item;

typedef struct {
  uint32_t type, from, nto;
  uint32_t *to;
} cats_heif_items_ref;

typedef struct {
  cats_heif__span source, iinf, iloc, iprp, iref, idat;
  uint32_t primary;
  cats_heif_items_item items[CATS_HEIF_ITEMS_MAX_ITEMS]; unsigned nitems;
  cats_heif_items_ref refs[CATS_HEIF_ITEMS_MAX_REFS]; unsigned nrefs;
  uint32_t ref_targets[CATS_HEIF_ITEMS_MAX_REF_TARGETS]; unsigned nref_targets;
} cats_heif_items_ctx;

static inline cats_heif_items_item *cats_heif_items_find(cats_heif_items_ctx *c, uint32_t id)
{
  for (unsigned i = 0; i < c->nitems; i++) if (c->items[i].id == id) return &c->items[i];
  return NULL;
}

static inline int cats_heif_items_parse_iinf(cats_heif_items_ctx *c)
{
  cats_heif__span s = c->iinf;
  uint64_t full, count;
  if (cats_heif__get(&s, 4, &full) || (full >> 24) > 1 || cats_heif__get(&s, (full >> 24) ? 4 : 2, &count)) return -1;
  for (uint64_t i = 0; i < count; i++) {
    cats_heif__box b;
    if (cats_heif__next(&s, &b)) return -1;
    if (b.type != CATS_HEIF__TAG('i','n','f','e')) continue;
    uint64_t v, id, prot, code;
    if (cats_heif__get(&b.data, 4, &v)) return -1;
    unsigned flags = (unsigned)(v & 0xffffff);
    v >>= 24;
    if (v != 2 && v != 3) continue;
    if (cats_heif__get(&b.data, v == 3 ? 4 : 2, &id) || cats_heif__get(&b.data, 2, &prot) || cats_heif__get(&b.data, 4, &code)) return -1;
    if (c->nitems == CATS_HEIF_ITEMS_MAX_ITEMS) return -1;
    cats_heif_items_item *it = &c->items[c->nitems++];
    memset(it, 0, sizeof *it);
    it->id = (uint32_t)id; it->type = (uint32_t)code; it->hidden = flags & 1;
  }
  return 0;
}

static inline int cats_heif_items_parse_iref(cats_heif_items_ctx *c)
{
  cats_heif__span s = c->iref;
  uint64_t full;
  if (!s.p) return 0;
  if (cats_heif__get(&s, 4, &full) || (full >> 24) > 1) return -1;
  unsigned wide = (unsigned)(full >> 24) ? 4 : 2;
  while (s.n && c->nrefs < CATS_HEIF_ITEMS_MAX_REFS) {
    cats_heif__box b; uint64_t from, cnt;
    if (cats_heif__next(&s, &b)) return -1;
    if (cats_heif__get(&b.data, wide, &from) || cats_heif__get(&b.data, 2, &cnt)) return -1;
    if (cnt > CATS_HEIF_ITEMS_MAX_REF_TARGETS - c->nref_targets) return -1;
    cats_heif_items_ref *r = &c->refs[c->nrefs];
    r->type = b.type; r->from = (uint32_t)from; r->nto = (uint32_t)cnt;
    r->to = c->ref_targets + c->nref_targets;
    for (uint64_t i = 0; i < cnt; i++) {
      uint64_t t;
      if (cats_heif__get(&b.data, wide, &t)) return -1;
      r->to[i] = (uint32_t)t;
    }
    c->nref_targets += r->nto;
    c->nrefs++;
  }
  return s.n ? -1 : 0;
}

static inline int cats_heif_items_apply_prop(cats_heif_items_item *it, const cats_heif__box *b)
{
  const uint8_t *p = b->data.p; size_t n = b->data.n;
  switch (b->type) {
    case CATS_HEIF__TAG('i','s','p','e'):
      if (n < 12) return -1;
      it->width = cats_heif__big32(p + 4); it->height = cats_heif__big32(p + 8);
      break;
    case CATS_HEIF__TAG('a','v','1','C'):
    case CATS_HEIF__TAG('h','v','c','C'): it->config = p; it->config_size = n; break;
    case CATS_HEIF__TAG('c','o','l','r'):
      if (n >= 11 && cats_heif__big32(p) == CATS_HEIF__TAG('n','c','l','x')) {
        it->nclx_primaries = ((unsigned)p[4] << 8) | p[5]; it->nclx_transfer = ((unsigned)p[6] << 8) | p[7];
        it->matrix = ((unsigned)p[8] << 8) | p[9]; it->full_range = p[10] >> 7; it->has_nclx = 1;
      }
      break;
    case CATS_HEIF__TAG('a','u','x','C'):
      {
        static const char av1_alpha[] = "urn:mpeg:mpegB:cicp:systems:auxiliary:alpha";
        static const char hevc_alpha[] = "urn:mpeg:hevc:2015:auxid:1";
        if ((n >= 4 + sizeof av1_alpha && !memcmp(p + 4, av1_alpha, sizeof av1_alpha)) ||
            (n >= 4 + sizeof hevc_alpha && !memcmp(p + 4, hevc_alpha, sizeof hevc_alpha)))
          it->alpha = 1;
      }
      break;
    case CATS_HEIF__TAG('i','r','o','t'):
      if (n >= 1 && it->nxf < 6) { cats_heif_items_xform *x = &it->xf[it->nxf++]; x->kind = b->type; x->a = p[0] & 3; }
      break;
    case CATS_HEIF__TAG('i','m','i','r'):
      if (n >= 1 && it->nxf < 6) { cats_heif_items_xform *x = &it->xf[it->nxf++]; x->kind = b->type; x->a = p[0] & 1; }
      break;
    case CATS_HEIF__TAG('c','l','a','p'):
      if (n >= 32 && it->nxf < 6) {
        cats_heif_items_xform *x = &it->xf[it->nxf++]; x->kind = b->type;
        x->a = (int)cats_heif__big32(p); x->b = (int)cats_heif__big32(p + 4); x->c = (int)cats_heif__big32(p + 8); x->d = (int)cats_heif__big32(p + 12);
        x->e = (int)cats_heif__big32(p + 16); x->f = (int)cats_heif__big32(p + 20); x->g = (int)cats_heif__big32(p + 24); x->h = (int)cats_heif__big32(p + 28);
      }
      break;
    default: break;
  }
  return 0;
}

static inline int cats_heif_items_parse_props(cats_heif_items_ctx *c)
{
  cats_heif__span s = c->iprp, container = {NULL, 0}, assoc = {NULL, 0};
  while (s.n) {
    cats_heif__box b;
    if (cats_heif__next(&s, &b)) return -1;
    if (b.type == CATS_HEIF__TAG('i','p','c','o')) container = b.data;
    else if (b.type == CATS_HEIF__TAG('i','p','m','a')) assoc = b.data;
  }
  if (!container.p || !assoc.p) return -1;
  /* index the property boxes */
  enum { MAXP = 1024 };
  cats_heif__box *props = (cats_heif__box *)malloc(sizeof(cats_heif__box) * MAXP);
  if (!props) return -2;
  unsigned np = 0;
  while (container.n && np < MAXP) { if (cats_heif__next(&container, &props[np])) { free(props); return -1; } np++; }
  uint64_t full, entries;
  if (cats_heif__get(&assoc, 4, &full) || (full >> 24) > 1 || cats_heif__get(&assoc, 4, &entries)) { free(props); return -1; }
  unsigned wide = (unsigned)full & 1, large = (unsigned)(full >> 24);
  for (uint64_t i = 0; i < entries; i++) {
    uint64_t id, cnt;
    if (cats_heif__get(&assoc, large ? 4 : 2, &id) || cats_heif__get(&assoc, 1, &cnt)) { free(props); return -1; }
    cats_heif_items_item *it = cats_heif_items_find(c, (uint32_t)id);
    for (uint64_t j = 0; j < cnt; j++) {
      uint64_t idx;
      if (cats_heif__get(&assoc, 1u + wide, &idx)) { free(props); return -1; }
      idx &= wide ? 32767u : 127u;
      if (it && idx && idx <= np) cats_heif_items_apply_prop(it, &props[idx - 1]);
    }
  }
  free(props);
  return 0;
}

static inline int cats_heif_items_parse(cats_heif_items_ctx *c, const uint8_t *data, size_t size, int hevc)
{
  cats_heif__span file = {data, size}, meta = {NULL, 0};
  int known = 0;
  memset(c, 0, sizeof *c);
  c->source = file;
  while (file.n) {
    cats_heif__box b;
    if (cats_heif__next(&file, &b)) return -1;
    if (b.type == CATS_HEIF__TAG('f','t','y','p')) {
      if (b.data.n < 8) return -1;
      uint32_t br = cats_heif__big32(b.data.p);
      known = br == CATS_HEIF__TAG('m','i','f','1') || br == CATS_HEIF__TAG('m','i','a','f');
      for (size_t i = 0; !known && b.data.n - i >= 4; i += i ? 4 : 8) {
        uint32_t cb = cats_heif__big32(b.data.p + i);
        if (hevc)
          known = cb == CATS_HEIF__TAG('h','e','i','c') || cb == CATS_HEIF__TAG('h','e','i','x') ||
                  cb == CATS_HEIF__TAG('h','e','i','m') || cb == CATS_HEIF__TAG('h','e','i','s');
        else
          known = cb == CATS_HEIF__TAG('a','v','i','f') || cb == CATS_HEIF__TAG('a','v','i','s');
      }
    } else if (b.type == CATS_HEIF__TAG('m','e','t','a')) {
      if (meta.p || b.data.n < 4) return -1;
      meta = (cats_heif__span){b.data.p + 4, b.data.n - 4};
    }
  }
  if (!meta.p || !known) return -1;
  while (meta.n) {
    cats_heif__box b;
    if (cats_heif__next(&meta, &b)) return -1;
    switch (b.type) {
      case CATS_HEIF__TAG('p','i','t','m'): {
        uint64_t full, id;
        if (cats_heif__get(&b.data, 4, &full) || (full >> 24) > 1 || cats_heif__get(&b.data, (full >> 24) ? 4 : 2, &id)) return -1;
        c->primary = (uint32_t)id; break;
      }
      case CATS_HEIF__TAG('i','i','n','f'): c->iinf = b.data; break;
      case CATS_HEIF__TAG('i','l','o','c'): c->iloc = b.data; break;
      case CATS_HEIF__TAG('i','p','r','p'): c->iprp = b.data; break;
      case CATS_HEIF__TAG('i','r','e','f'): c->iref = b.data; break;
      case CATS_HEIF__TAG('i','d','a','t'): c->idat = b.data; break;
      default: break;
    }
  }
  if (!c->primary || !c->iinf.p || !c->iloc.p || !c->iprp.p) return -1;
  if (cats_heif_items_parse_iinf(c) || cats_heif_items_parse_iref(c)) return -1;
  return cats_heif_items_parse_props(c);
}

/* A grid payload and its ordered tile references. */
static inline int cats_heif_items_grid(cats_heif_items_ctx *c, uint32_t id, unsigned *w, unsigned *h,
                                unsigned *nr, unsigned *nc, const cats_heif_items_ref **tiles)
{
  cats_heif_item gi;
  memset(&gi, 0, sizeof gi);
  int rc = cats_heif__location(c->iloc, id, c->source, c->idat, 4096, &gi);
  if (rc) return rc;
  if (gi.payload_size < 8) { free(gi.payload); return -1; }
  unsigned flags = gi.payload[1], rows = gi.payload[2] + 1u, cols = gi.payload[3] + 1u, W, H;
  if (flags & 1) { if (gi.payload_size < 12) { free(gi.payload); return -1; } W = cats_heif__big32(gi.payload + 4); H = cats_heif__big32(gi.payload + 8); }
  else { W = ((unsigned)gi.payload[4] << 8) | gi.payload[5]; H = ((unsigned)gi.payload[6] << 8) | gi.payload[7]; }
  free(gi.payload);
  if (!W || !H || W > 65535 || H > 65535 || (uint64_t)W * H > CATS_HEIF_ITEMS_MAX_PIXELS) return -1;
  cats_heif_items_ref *ref = NULL;
  for (unsigned i = 0; i < c->nrefs; i++) if (c->refs[i].type == CATS_HEIF__TAG('d','i','m','g') && c->refs[i].from == id) ref = &c->refs[i];
  if (!ref || ref->nto != rows * cols) return -1;
  *w = W; *h = H; *nr = rows; *nc = cols; *tiles = ref;
  return 0;
}

/* The raster remains caller-owned, including after an allocation failure. */
static inline int cats_heif_items_transform(const cats_heif_items_item *it, uint8_t **px, unsigned *w, unsigned *h)
{
  for (unsigned i = 0; i < it->nxf; i++) {
    const cats_heif_items_xform *x = &it->xf[i];
    unsigned W = *w, H = *h;
    uint8_t *src = *px;
    if (x->kind == CATS_HEIF__TAG('c','l','a','p')) {
      if (!x->b || !x->d || !x->f || !x->h) continue;
      double cw = (double)(uint32_t)x->a / (uint32_t)x->b, ch = (double)(uint32_t)x->c / (uint32_t)x->d;
      double ox = (double)x->e / (uint32_t)x->f, oy = (double)x->g / (uint32_t)x->h;
      double left = (W - cw) / 2 + ox, top = (H - ch) / 2 + oy;
      if (cw > W || ch > H || left < -(double)W || left > W || top < -(double)H || top > H) continue;
      int l = (int)floor(left + 0.5), t = (int)floor(top + 0.5), nw = (int)floor(cw + 0.5), nh = (int)floor(ch + 0.5);
      if (l < 0) l = 0;
      if (t < 0) t = 0;
      if (nw <= 0 || nh <= 0 || l + nw > (int)W || t + nh > (int)H) continue;
      uint8_t *dst = (uint8_t *)malloc((size_t)nw * nh * 4);
      if (!dst) return -2;
      for (int y = 0; y < nh; y++) memcpy(dst + (size_t)y * nw * 4, src + ((size_t)(y + t) * W + l) * 4, (size_t)nw * 4);
      free(src); *px = dst; *w = (unsigned)nw; *h = (unsigned)nh;
    } else if (x->kind == CATS_HEIF__TAG('i','r','o','t') && x->a) {
      unsigned nw = (x->a & 1) ? H : W, nh = (x->a & 1) ? W : H;
      uint8_t *dst = (uint8_t *)malloc((size_t)nw * nh * 4);
      if (!dst) return -2;
      for (unsigned y = 0; y < H; y++)
        for (unsigned xx = 0; xx < W; xx++) {
          unsigned dx, dy; /* angle is anti-clockwise rotation by 90*a degrees */
          if (x->a == 1) { dx = y; dy = W - 1 - xx; }
          else if (x->a == 2) { dx = W - 1 - xx; dy = H - 1 - y; }
          else { dx = H - 1 - y; dy = xx; }
          memcpy(dst + ((size_t)dy * nw + dx) * 4, src + ((size_t)y * W + xx) * 4, 4);
        }
      free(src); *px = dst; *w = nw; *h = nh;
    } else if (x->kind == CATS_HEIF__TAG('i','m','i','r')) {
      if (x->a == 0) { /* vertical axis: flip top-bottom */
        for (unsigned y = 0; y < H / 2; y++)
          for (unsigned xx = 0; xx < W * 4; xx++) { uint8_t t = src[(size_t)y * W * 4 + xx]; src[(size_t)y * W * 4 + xx] = src[(size_t)(H - 1 - y) * W * 4 + xx]; src[(size_t)(H - 1 - y) * W * 4 + xx] = t; }
      } else {
        for (unsigned y = 0; y < H; y++)
          for (unsigned xx = 0; xx < W / 2; xx++)
            for (unsigned k = 0; k < 4; k++) { uint8_t *a = src + ((size_t)y * W + xx) * 4 + k, *b = src + ((size_t)y * W + (W - 1 - xx)) * 4 + k; uint8_t t = *a; *a = *b; *b = t; }
      }
    }
  }
  return 0;
}

#endif /* CATS_HEIF_H */
