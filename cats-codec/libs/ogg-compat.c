/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libogg ABI for the CATS Ogg container implementation.
 */

#include <ogg/ogg.h>
#include <limits.h>
#include "cats_flac.h"

static int reserve(void **memory, long *capacity, long required, size_t element)
{
  if (required <= *capacity) {
    return 0;
  }
  if ((unsigned long)required > SIZE_MAX / element) {
    return -1;
  }
  long next = required;
  if (*capacity <= LONG_MAX / 2 && next < *capacity * 2 &&
      (unsigned long)(*capacity * 2) <= SIZE_MAX / element) {
    next = *capacity * 2;
  }
  void *allocation = realloc(*memory, (size_t)next * element);
  if (!allocation) {
    return -1;
  }
  *memory = allocation;
  *capacity = next;
  return 0;
}

void oggpack_reset(oggpack_buffer *b)
{
  b->ptr = b->buffer;
  b->endbit = 0;
  b->endbyte = 0;
  if (b->ptr) {
    *b->ptr = 0;
  }
}

void oggpack_writeinit(oggpack_buffer *b)
{
  memset(b, 0, sizeof(*b));
  b->storage = 256;
  b->buffer = malloc((size_t)b->storage);
  if (!b->buffer) {
    b->storage = 0;
  }
  oggpack_reset(b);
}

int oggpack_writecheck(oggpack_buffer *b)
{
  return !b->ptr || !b->storage ? -1 : 0;
}

void oggpack_writeclear(oggpack_buffer *b)
{
  free(b->buffer);
  memset(b, 0, sizeof(*b));
}

void oggpack_readinit(oggpack_buffer *b, unsigned char *buffer, int length)
{
  *b = (oggpack_buffer) {
    .buffer = buffer, .ptr = buffer, .storage = length < 0 ? 0 : length
  };
}

long oggpack_bits(oggpack_buffer *b)
{
  return b->endbyte * 8 + b->endbit;
}

long oggpack_bytes(oggpack_buffer *b)
{
  return b->endbyte + (b->endbit != 0);
}

unsigned char *oggpack_get_buffer(oggpack_buffer *b)
{
  return b->buffer;
}

static int pack_room(oggpack_buffer *b, long bits)
{
  if (!b->ptr) {
    return 0;
  }
  long bytes = bits / 8;
  int tail = (int)(bits % 8) + b->endbit;
  if (bits < 0 || b->endbyte > LONG_MAX - bytes - 2) {
    oggpack_writeclear(b);
    return 0;
  }
  void *data = b->buffer;
  if (reserve(&data, &b->storage, b->endbyte + bytes + tail / 8 + 1, 1)) {
    oggpack_writeclear(b);
    return 0;
  }
  b->buffer = data;
  b->ptr = b->buffer + b->endbyte;
  return 1;
}

static void pack_append(oggpack_buffer *b, unsigned long value, int bits, int msb)
{
  while (bits) {
    int room = 8 - b->endbit;
    int n = bits < room ? bits : room;
    unsigned mask = (1u << n) - 1;
    unsigned part = msb ? (unsigned)(value >> (bits - n)) : (unsigned)value;
    int shift = msb ? room - n : b->endbit;
    *b->ptr |= (part & mask) << shift;
    if (!msb) {
      value >>= n;
    }
    bits -= n;
    b->endbit += n;
    if (b->endbit == 8) {
      b->endbit = 0;
      ++b->endbyte;
      *++b->ptr = 0;
    }
  }
}

static void pack_write(oggpack_buffer *b, unsigned long value, int bits, int msb)
{
  if (bits < 0 || bits > 32) {
    oggpack_writeclear(b);
  } else if (pack_room(b, bits)) {
    pack_append(b, value, bits, msb);
  }
}

static void pack_copy(oggpack_buffer *b, const unsigned char *source, long bits, int msb)
{
  if (!pack_room(b, bits)) {
    return;
  }
  long full = bits / 8;
  if (!b->endbit && full) {
    memmove(b->ptr, source, (size_t)full);
    b->endbyte += full;
    b->ptr += full;
    *b->ptr = 0;
  } else {
    for (long i = 0; i < full; ++i) {
      pack_append(b, source[i], 8, msb);
    }
  }
  int tail = bits % 8;
  if (tail) {
    unsigned value = source[full];
    pack_append(b, msb ? value >> (8 - tail) : value, tail, msb);
  }
}

static void pack_truncate(oggpack_buffer *b, long bits, int msb)
{
  if (!b->ptr || bits < 0 || bits > oggpack_bits(b)) {
    return;
  }
  b->endbyte = bits / 8;
  b->endbit = bits % 8;
  b->ptr = b->buffer + b->endbyte;
  unsigned mask = (1u << b->endbit) - 1;
  *b->ptr &= msb ? mask << (8 - b->endbit) : mask;
}

static int pack_available(const oggpack_buffer *b, int bits)
{
  return bits >= 0 && b->ptr && b->endbyte <= b->storage &&
         (bits + (long)b->endbit + 7) / 8 <= b->storage - b->endbyte;
}

static long pack_look(oggpack_buffer *b, int bits, int msb)
{
  if (bits > 32 || !pack_available(b, bits)) {
    return -1;
  }
  const unsigned char *p = b->ptr;
  int bit = b->endbit;
  unsigned long value = 0;
  int shift = 0;
  while (bits) {
    int room = 8 - bit;
    int n = bits < room ? bits : room;
    unsigned part = (*p >> (msb ? room - n : bit)) & ((1u << n) - 1);
    value = msb ? (value << n) | part : value | ((unsigned long)part << shift);
    shift += n;
    bits -= n;
    bit += n;
    if (bit == 8) {
      ++p;
      bit = 0;
    }
  }
  return (long)value;
}

void oggpack_adv(oggpack_buffer *b, int bits)
{
  if (pack_available(b, bits)) {
    long sum = (long)bits + b->endbit;
    b->endbyte += sum / 8;
    b->endbit = sum % 8;
    b->ptr = b->buffer + b->endbyte;
  } else {
    b->ptr = NULL;
    b->endbyte = b->storage;
    b->endbit = 1;
  }
}

static long pack_read(oggpack_buffer *b, int bits, int msb)
{
  long value = pack_look(b, bits, msb);
  oggpack_adv(b, bits > 32 ? -1 : bits);
  return value;
}

#define OGG_PACK_ORDER(prefix, msb) \
  void prefix##_write(oggpack_buffer *b, unsigned long v, int bits) { pack_write(b, v, bits, msb); } \
  void prefix##_writetrunc(oggpack_buffer *b, long bits) { pack_truncate(b, bits, msb); } \
  void prefix##_writealign(oggpack_buffer *b) { pack_write(b, 0, (8 - b->endbit) % 8, msb); } \
  void prefix##_writecopy(oggpack_buffer *b, void *source, long bits) { pack_copy(b, source, bits, msb); } \
  long prefix##_look(oggpack_buffer *b, int bits) { return pack_look(b, bits, msb); } \
  long prefix##_look1(oggpack_buffer *b) { return pack_look(b, 1, msb); } \
  long prefix##_read(oggpack_buffer *b, int bits) { return pack_read(b, bits, msb); } \
  long prefix##_read1(oggpack_buffer *b) { return pack_read(b, 1, msb); }

OGG_PACK_ORDER(oggpack, 0)
OGG_PACK_ORDER(oggpackB, 1)

void oggpack_adv1(oggpack_buffer *b)
{
  oggpack_adv(b, 1);
}
void oggpackB_adv1(oggpack_buffer *b)
{
  oggpack_adv(b, 1);
}
void oggpackB_adv(oggpack_buffer *b, int bits)
{
  oggpack_adv(b, bits);
}
void oggpackB_writeinit(oggpack_buffer *b)
{
  oggpack_writeinit(b);
}
int oggpackB_writecheck(oggpack_buffer *b)
{
  return oggpack_writecheck(b);
}
void oggpackB_reset(oggpack_buffer *b)
{
  oggpack_reset(b);
}
void oggpackB_writeclear(oggpack_buffer *b)
{
  oggpack_writeclear(b);
}
void oggpackB_readinit(oggpack_buffer *b, unsigned char *p, int size)
{
  oggpack_readinit(b, p, size);
}
long oggpackB_bytes(oggpack_buffer *b)
{
  return oggpack_bytes(b);
}
long oggpackB_bits(oggpack_buffer *b)
{
  return oggpack_bits(b);
}
unsigned char *oggpackB_get_buffer(oggpack_buffer *b)
{
  return oggpack_get_buffer(b);
}

static void ogg_put32(unsigned char *p, uint32_t value)
{
  for (int i = 0; i < 4; ++i) {
    p[i] = (unsigned char)(value >> (8 * i));
  }
}

void ogg_page_checksum_set(ogg_page *p)
{
  if (!p || p->header_len < 27 || p->body_len < 0) {
    return;
  }
  memset(p->header + 22, 0, 4);
  uint32_t checksum = cats_native_ogg_crc_update(0, p->header, (size_t)p->header_len);
  checksum = cats_native_ogg_crc_update(checksum, p->body, (size_t)p->body_len);
  ogg_put32(p->header + 22, checksum);
}

int ogg_page_version(const ogg_page *p)
{
  return p->header[4];
}
int ogg_page_continued(const ogg_page *p)
{
  return p->header[5] & 1;
}
int ogg_page_bos(const ogg_page *p)
{
  return p->header[5] & 2;
}
int ogg_page_eos(const ogg_page *p)
{
  return p->header[5] & 4;
}
int ogg_page_serialno(const ogg_page *p)
{
  return (int)cats_native_ogg_u32(p->header + 14);
}
long ogg_page_pageno(const ogg_page *p)
{
  return cats_native_ogg_u32(p->header + 18);
}
ogg_int64_t ogg_page_granulepos(const ogg_page *p)
{
  return (ogg_int64_t)cats_native_ogg_u64(p->header + 6);
}

int ogg_page_packets(const ogg_page *p)
{
  int count = 0;
  for (unsigned i = 0; i < p->header[26]; ++i) {
    count += p->header[27 + i] < 255;
  }
  return count;
}

int ogg_sync_init(ogg_sync_state *s)
{
  if (!s) {
    return -1;
  }
  memset(s, 0, sizeof(*s));
  return 0;
}

int ogg_sync_clear(ogg_sync_state *s)
{
  if (!s) {
    return -1;
  }
  free(s->data);
  return ogg_sync_init(s);
}

int ogg_sync_destroy(ogg_sync_state *s)
{
  ogg_sync_clear(s);
  free(s);
  return 0;
}

int ogg_sync_check(ogg_sync_state *s)
{
  return !s || s->storage < 0 ? -1 : 0;
}

int ogg_sync_reset(ogg_sync_state *s)
{
  if (ogg_sync_check(s)) {
    return -1;
  }
  s->fill = s->returned = s->unsynced = s->headerbytes = s->bodybytes = 0;
  return 0;
}

char *ogg_sync_buffer(ogg_sync_state *s, long size)
{
  if (ogg_sync_check(s) || size < 0) {
    return NULL;
  }
  if (s->returned) {
    s->fill -= s->returned;
    memmove(s->data, s->data + s->returned, (size_t)s->fill);
    s->returned = 0;
  }
  if (size > INT_MAX - s->fill) {
    return NULL;
  }
  int need = s->fill + (int)size;
  if (!s->data || need > s->storage) {
    int extra = INT_MAX - need < 4096 ? INT_MAX - need : 4096;
    unsigned char *data = realloc(s->data, (size_t)need + extra);
    if (!data) {
      ogg_sync_clear(s);
      s->storage = -1;
      return NULL;
    }
    s->data = data;
    s->storage = need + extra;
  }
  return (char *)s->data + s->fill;
}

int ogg_sync_wrote(ogg_sync_state *s, long size)
{
  if (ogg_sync_check(s) || size < 0 || size > s->storage - s->fill) {
    return -1;
  }
  s->fill += (int)size;
  return 0;
}

static long sync_skip(ogg_sync_state *s)
{
  const unsigned char *start = s->data + s->returned;
  int available = s->fill - s->returned;
  const unsigned char *next = memchr(start + 1, 'O', (size_t)(available - 1));
  int skipped = next ? (int)(next - start) : available;
  s->returned += skipped;
  s->headerbytes = s->bodybytes = 0;
  return -skipped;
}

long ogg_sync_pageseek(ogg_sync_state *s, ogg_page *p)
{
  if (ogg_sync_check(s) || s->fill - s->returned < 27) {
    return 0;
  }
  unsigned char *start = s->data + s->returned;
  int available = s->fill - s->returned;
  if (!s->headerbytes) {
    if (memcmp(start, "OggS", 4)) {
      return sync_skip(s);
    }
    int header = 27 + start[26];
    if (available < header) {
      return 0;
    }
    s->headerbytes = header;
    for (int i = 27; i < header; ++i) {
      s->bodybytes += start[i];
    }
  }
  int total = s->headerbytes + s->bodybytes;
  if (available < total) {
    return 0;
  }
  if (cats_native_ogg_crc(start, (size_t)total) != cats_native_ogg_u32(start + 22)) {
    return sync_skip(s);
  }
  if (p) {
    *p = (ogg_page) {
      start, s->headerbytes, start + s->headerbytes, s->bodybytes
    };
  }
  s->returned += total;
  s->headerbytes = s->bodybytes = s->unsynced = 0;
  return total;
}

int ogg_sync_pageout(ogg_sync_state *s, ogg_page *p)
{
  long result;
  while ((result = ogg_sync_pageseek(s, p)) < 0) {
    if (!s->unsynced) {
      s->unsynced = 1;
      return -1;
    }
  }
  return result > 0;
}

/* The lacing queue uses the low byte for length and the next three bits
 * for the start of the stream, the end of the stream, and a gap marker. */
enum { OGG_LACE_BOS = 0x100, OGG_LACE_EOS = 0x200, OGG_LACE_HOLE = 0x400 };

int ogg_stream_clear(ogg_stream_state *s)
{
  if (!s) {
    return -1;
  }
  free(s->body_data);
  free(s->lacing_vals);
  free(s->granule_vals);
  memset(s, 0, sizeof(*s));
  return 0;
}

int ogg_stream_init(ogg_stream_state *s, int serial)
{
  if (!s) {
    return -1;
  }
  memset(s, 0, sizeof(*s));
  s->serialno = serial;
  s->body_storage = 16384;
  s->lacing_storage = 1024;
  s->body_data = malloc((size_t)s->body_storage);
  s->lacing_vals = malloc((size_t)s->lacing_storage * sizeof(*s->lacing_vals));
  s->granule_vals = malloc((size_t)s->lacing_storage * sizeof(*s->granule_vals));
  if (!s->body_data || !s->lacing_vals || !s->granule_vals) {
    ogg_stream_clear(s);
    return -1;
  }
  return 0;
}

int ogg_stream_check(ogg_stream_state *s)
{
  return !s || !s->body_data ? -1 : 0;
}

int ogg_stream_reset(ogg_stream_state *s)
{
  if (ogg_stream_check(s)) {
    return -1;
  }
  s->body_fill = s->body_returned = 0;
  s->lacing_fill = s->lacing_packet = s->lacing_returned = 0;
  s->header_fill = s->b_o_s = s->e_o_s = 0;
  s->packetno = s->granulepos = 0;
  s->pageno = -1;
  return 0;
}

int ogg_stream_reset_serialno(ogg_stream_state *s, int serial)
{
  if (ogg_stream_reset(s)) {
    return -1;
  }
  s->serialno = serial;
  return 0;
}

int ogg_stream_destroy(ogg_stream_state *s)
{
  ogg_stream_clear(s);
  free(s);
  return 0;
}

int ogg_stream_eos(ogg_stream_state *s)
{
  return ogg_stream_check(s) || s->e_o_s;
}

void ogg_packet_clear(ogg_packet *p)
{
  if (p) {
    free(p->packet);
    memset(p, 0, sizeof(*p));
  }
}

static int stream_room(ogg_stream_state *s, long body, long laces)
{
  if (body > LONG_MAX - s->body_fill || laces > LONG_MAX - s->lacing_fill) {
    return -1;
  }
  void *bytes = s->body_data;
  if (reserve(&bytes, &s->body_storage, s->body_fill + body, 1)) {
    return -1;
  }
  s->body_data = bytes;
  void *values = s->lacing_vals;
  long capacity = s->lacing_storage;
  if (reserve(&values, &capacity, s->lacing_fill + laces, sizeof(*s->lacing_vals))) {
    return -1;
  }
  s->lacing_vals = values;
  void *granules = s->granule_vals;
  if (reserve(&granules, &s->lacing_storage, capacity, sizeof(*s->granule_vals))) {
    return -1;
  }
  s->granule_vals = granules;
  return 0;
}

static void stream_compact(ogg_stream_state *s)
{
  if (s->body_returned) {
    s->body_fill -= s->body_returned;
    memmove(s->body_data, s->body_data + s->body_returned, (size_t)s->body_fill);
    s->body_returned = 0;
  }
  if (s->lacing_returned) {
    s->lacing_fill -= s->lacing_returned;
    s->lacing_packet -= s->lacing_returned;
    memmove(s->lacing_vals, s->lacing_vals + s->lacing_returned,
            (size_t)s->lacing_fill * sizeof(*s->lacing_vals));
    memmove(s->granule_vals, s->granule_vals + s->lacing_returned,
            (size_t)s->lacing_fill * sizeof(*s->granule_vals));
    s->lacing_returned = 0;
  }
}

int ogg_stream_iovecin(ogg_stream_state *s, ogg_iovec_t *iov, int count, long eos, ogg_int64_t granule)
{
  if (ogg_stream_check(s) || count < 0) {
    return -1;
  }
  if (!iov) {
    return 0;
  }
  long bytes = 0;
  for (int i = 0; i < count; ++i) {
    if (iov[i].iov_len > (size_t)(LONG_MAX - bytes) || (iov[i].iov_len && !iov[i].iov_base)) {
      return -1;
    }
    bytes += (long)iov[i].iov_len;
  }
  stream_compact(s);
  long segments = bytes / 255 + 1;
  if (stream_room(s, bytes, segments)) {
    return -1;
  }
  for (int i = 0; i < count; ++i) {
    if (iov[i].iov_len) {
      memcpy(s->body_data + s->body_fill, iov[i].iov_base, iov[i].iov_len);
      s->body_fill += (long)iov[i].iov_len;
    }
  }
  long from = s->lacing_fill;
  for (long i = 0; i < segments; ++i) {
    int last = i == segments - 1;
    s->lacing_vals[from + i] = last ? (int)(bytes % 255) : 255;
    s->granule_vals[from + i] = last ? granule : s->granulepos;
  }
  s->granulepos = granule;
  s->lacing_vals[from] |= OGG_LACE_BOS;
  s->lacing_fill += segments;
  ++s->packetno;
  if (eos) {
    s->e_o_s = 1;
  }
  return 0;
}

int ogg_stream_packetin(ogg_stream_state *s, ogg_packet *p)
{
  if (!p || p->bytes < 0) {
    return -1;
  }
  ogg_iovec_t iov = {p->packet, (size_t)p->bytes};
  return ogg_stream_iovecin(s, &iov, 1, p->e_o_s, p->granulepos);
}

static int stream_page(ogg_stream_state *s, ogg_page *p, int force, int fill)
{
  if (ogg_stream_check(s) || s->lacing_fill == 0) {
    return 0;
  }
  long limit = s->lacing_fill < 255 ? s->lacing_fill : 255;
  long used = 0, bytes = 0;
  ogg_int64_t granule = -1;
  if (!s->b_o_s) {
    granule = 0;
    do {
      bytes += s->lacing_vals[used] & 255;
    } while ((s->lacing_vals[used++] & 255) == 255 && used < limit);
    force = 1;
  } else {
    int packets = 0;
    for (; used < limit; ++used) {
      int lace = s->lacing_vals[used] & 255;
      if (bytes > fill && packets >= 4 && (s->lacing_vals[used] & OGG_LACE_BOS)) {
        force = 1;
        break;
      }
      bytes += lace;
      if (lace < 255) {
        granule = s->granule_vals[used];
        ++packets;
      }
    }
    force |= used == 255 || s->e_o_s;
  }
  if (!force) {
    return 0;
  }
  unsigned char *header = s->header;
  memcpy(header, "OggS", 4);
  header[4] = 0;
  header[5] = (!(s->lacing_vals[0] & OGG_LACE_BOS) ? 1 : 0) |
              (!s->b_o_s ? 2 : 0) | (s->e_o_s && used == s->lacing_fill ? 4 : 0);
  s->b_o_s = 1;
  ogg_put32(header + 6, (uint32_t)granule);
  ogg_put32(header + 10, (uint32_t)((uint64_t)granule >> 32));
  ogg_put32(header + 14, (uint32_t)s->serialno);
  if (s->pageno == -1) {
    s->pageno = 0;
  }
  ogg_put32(header + 18, (uint32_t)s->pageno);
  s->pageno = (uint32_t)s->pageno + 1u;
  header[26] = (unsigned char)used;
  for (long i = 0; i < used; ++i) {
    header[27 + i] = (unsigned char)s->lacing_vals[i];
  }
  s->header_fill = (int)(27 + used);
  *p = (ogg_page) {
    header, s->header_fill, s->body_data + s->body_returned, bytes
  };
  ogg_page_checksum_set(p);
  s->body_returned += bytes;
  s->lacing_fill -= used;
  memmove(s->lacing_vals, s->lacing_vals + used, (size_t)s->lacing_fill * sizeof(*s->lacing_vals));
  memmove(s->granule_vals, s->granule_vals + used, (size_t)s->lacing_fill * sizeof(*s->granule_vals));
  return 1;
}

int ogg_stream_flush(ogg_stream_state *s, ogg_page *p)
{
  return stream_page(s, p, 1, 4096);
}
int ogg_stream_flush_fill(ogg_stream_state *s, ogg_page *p, int fill)
{
  return stream_page(s, p, 1, fill);
}
int ogg_stream_pageout(ogg_stream_state *s, ogg_page *p)
{
  return stream_page(s, p, 0, 4096);
}
int ogg_stream_pageout_fill(ogg_stream_state *s, ogg_page *p, int fill)
{
  return stream_page(s, p, 0, fill);
}

static int verify_layout(const ogg_page *p)
{
  if (!p || !p->header || p->header_len < 27 || p->body_len < 0 || (p->body_len && !p->body) ||
      p->header_len != 27 + p->header[26]) {
    return -1;
  }
  long length = 0;
  for (int i = 27; i < p->header_len; ++i) {
    length += p->header[i];
  }
  return length == p->body_len ? 0 : -1;
}

int ogg_stream_pagein(ogg_stream_state *s, ogg_page *p)
{
  if (ogg_stream_check(s) || verify_layout(p) || ogg_page_version(p) || ogg_page_serialno(p) != s->serialno) {
    return -1;
  }
  unsigned count = p->header[26], segment = 0;
  const unsigned char *laces = p->header + 27;
  long offset = 0;
  long page_number = ogg_page_pageno(p);
  stream_compact(s);
  if (stream_room(s, p->body_len, count + 1)) {
    return -1;
  }

  if (page_number != s->pageno || (!ogg_page_continued(p) && s->lacing_fill > s->lacing_packet)) {
    /* An incomplete packet from before the gap cannot be delivered. */
    while (s->lacing_fill > s->lacing_packet) {
      s->body_fill -= s->lacing_vals[--s->lacing_fill] & 255;
    }
    if (s->pageno != -1) {
      s->lacing_vals[s->lacing_fill] = OGG_LACE_HOLE;
      s->granule_vals[s->lacing_fill++] = -1;
      s->lacing_packet = s->lacing_fill;
    }
  }
  if (ogg_page_continued(p) && s->lacing_fill == s->lacing_packet) {
    while (segment < count) {
      unsigned length = laces[segment++];
      offset += length;
      if (length < 255) {
        break;
      }
    }
  }
  if (offset < p->body_len) {
    memcpy(s->body_data + s->body_fill, p->body + offset, (size_t)(p->body_len - offset));
    s->body_fill += p->body_len - offset;
  }
  long last_packet = -1;
  for (; segment < count; ++segment) {
    unsigned lace = laces[segment];
    s->lacing_vals[s->lacing_fill] = (int)lace | (segment == 0 && ogg_page_bos(p) ? OGG_LACE_BOS : 0);
    s->granule_vals[s->lacing_fill++] = -1;
    if (lace < 255) {
      s->lacing_packet = s->lacing_fill;
      last_packet = s->lacing_fill - 1;
    }
  }
  if (last_packet >= 0) {
    s->granule_vals[last_packet] = ogg_page_granulepos(p);
  }
  if (ogg_page_eos(p)) {
    s->e_o_s = 1;
    if (s->lacing_fill) {
      s->lacing_vals[s->lacing_fill - 1] |= OGG_LACE_EOS;
    }
  }
  s->pageno = (uint32_t)page_number + 1u;
  return 0;
}

static int stream_packet(ogg_stream_state *s, ogg_packet *packet, int consume)
{
  if (ogg_stream_check(s) || s->lacing_returned >= s->lacing_packet) {
    return 0;
  }
  long index = s->lacing_returned;
  int lace = s->lacing_vals[index];
  if (lace & OGG_LACE_HOLE) {
    ++s->lacing_returned;
    ++s->packetno;
    return -1;
  }
  if (!packet && !consume) {
    return 1;
  }
  int bos = lace & OGG_LACE_BOS, eos = lace & OGG_LACE_EOS;
  long bytes = lace & 255;
  while ((lace & 255) == 255) {
    lace = s->lacing_vals[++index];
    eos |= lace & OGG_LACE_EOS;
    bytes += lace & 255;
  }
  if (packet) {
    *packet = (ogg_packet) {
      s->body_data + s->body_returned, bytes, bos, eos,
      s->granule_vals[index], s->packetno
    };
  }
  if (consume) {
    s->body_returned += bytes;
    s->lacing_returned = index + 1;
    ++s->packetno;
  }
  return 1;
}

int ogg_stream_packetout(ogg_stream_state *s, ogg_packet *p)
{
  return stream_packet(s, p, 1);
}
int ogg_stream_packetpeek(ogg_stream_state *s, ogg_packet *p)
{
  return stream_packet(s, p, 0);
}
