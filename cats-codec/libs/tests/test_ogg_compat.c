/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ogg/ogg.h>

static const size_t length[] = {30, 0, 255, 65025, 2030, 255, 12500, 7, 2760, 0, 1, 4300};

static void packet_bytes(unsigned char *p, size_t size, unsigned number)
{
  for (size_t i = 0; i < size; ++i) {
    p[i] = (unsigned char)(i * 74 + number * 131 + i / 403);
  }
}

static unsigned packet_count(void)
{
  return sizeof(length) / sizeof(*length);
}

static void write_page(FILE *out, const ogg_page *page)
{
  assert(fwrite(page->header, 1, page->header_len, out) == (size_t)page->header_len);
  assert(fwrite(page->body, 1, page->body_len, out) == (size_t)page->body_len);
}

static void produce(FILE *out)
{
  ogg_stream_state stream;
  ogg_page page;
  assert(!ogg_stream_init(&stream, -21121));
  for (unsigned i = 0; i < packet_count(); ++i) {
    size_t n = length[i];
    unsigned char *data = malloc(n + 1);
    assert(data);
    packet_bytes(data, n, i);
    ogg_iovec_t part[2] = {{data, n / 2}, {data + n / 2, n - n / 2}};
    assert(!ogg_stream_iovecin(&stream, part, 2, i + 1 == packet_count(), i * 250));
    free(data);
    while (ogg_stream_pageout_fill(&stream, &page, 971)) {
      write_page(out, &page);
    }
  }
  while (ogg_stream_flush(&stream, &page)) {
    write_page(out, &page);
  }
  assert(ogg_stream_eos(&stream));
  assert(!ogg_stream_clear(&stream));
}

static void consume(FILE *in)
{
  ogg_sync_state sync;
  ogg_stream_state stream;
  ogg_page page;
  unsigned number = 0, pages = 0, count = 0;
  assert(!ogg_sync_init(&sync));
  assert(!ogg_stream_init(&stream, -21121));
  while (!feof(in)) {
    char *buffer = ogg_sync_buffer(&sync, 317);
    assert(buffer);
    size_t n = fread(buffer, 1, 317, in);
    assert(!ferror(in) && !ogg_sync_wrote(&sync, n));
    int has_page;
    while ((has_page = ogg_sync_pageout(&sync, &page))) {
      assert(has_page == 1 && !ogg_page_version(&page));
      assert(ogg_page_pageno(&page) == pages++);
      assert(!ogg_stream_pagein(&stream, &page));
      count += ogg_page_packets(&page);
      ogg_packet peek, packet;
      int has_packet;
      while ((has_packet = ogg_stream_packetpeek(&stream, &peek))) {
        assert(has_packet == 1 && ogg_stream_packetout(&stream, &packet) == 1);
        assert(number < packet_count() && packet.packetno == number);
        assert(peek.packet == packet.packet && peek.bytes == packet.bytes);
        assert(packet.bytes == (long)length[number]);
        assert(!!packet.b_o_s == !number && !!packet.e_o_s == (number == packet_count() - 1));
        assert(packet.granulepos == -1 || packet.granulepos == number * 250);
        unsigned char *expected = malloc(length[number] + 1);
        assert(expected);
        packet_bytes(expected, length[number], number);
        assert(!memcmp(packet.packet, expected, length[number]));
        free(expected);
        ++number;
      }
    }
  }
  assert(number == packet_count() && count == packet_count());
  assert(ogg_stream_eos(&stream));
  assert(!ogg_stream_clear(&stream) && !ogg_sync_clear(&sync));
}

static void test_holes(void)
{
  ogg_sync_state sync;
  assert(!ogg_sync_init(&sync));
  ogg_stream_state stream, decoder;
  assert(!ogg_stream_init(&stream, 128) && !ogg_stream_init(&decoder, 128));
  unsigned char bytes[] = {6, 7, 8, 9};
  ogg_packet packet = {bytes, sizeof(bytes), 0, 0, 0, 0};
  for (int i = 0; i < 3; ++i) {
    ogg_page page;
    packet.granulepos = i * 393;
    packet.e_o_s = i == 2;
    assert(!ogg_stream_packetin(&stream, &packet) && ogg_stream_flush(&stream, &page));
    char *buffer = ogg_sync_buffer(&sync, page.header_len + page.body_len);
    assert(buffer);
    memcpy(buffer, page.header, page.header_len);
    memcpy(buffer + page.header_len, page.body, page.body_len);
    if (i == 1) {
      buffer[page.header_len] ^= 32;
    }
    assert(!ogg_sync_wrote(&sync, page.header_len + page.body_len));
  }
  ogg_page p;
  assert(ogg_sync_pageout(&sync, &p) == 1 && !ogg_stream_pagein(&decoder, &p));
  assert(ogg_stream_packetout(&decoder, NULL) == 1);
  assert(ogg_sync_pageout(&sync, &p) == -1);
  assert(ogg_sync_pageout(&sync, &p) == 1 && !ogg_stream_pagein(&decoder, &p));
  assert(ogg_stream_packetpeek(&decoder, NULL) == -1);
  assert(ogg_stream_packetout(&decoder, &packet) == 1 && packet.e_o_s && packet.packetno == 2);
  assert(!ogg_stream_clear(&stream) && !ogg_stream_clear(&decoder) && !ogg_sync_clear(&sync));
}

#define CHECK_PACK(prefix, expected_byte) do { \
    oggpack_buffer writer, reader; \
    prefix##_writeinit(&writer); \
    assert(!prefix##_writecheck(&writer)); \
    prefix##_write(&writer, 6, 3); \
    prefix##_write(&writer, 0xabcdefu, 24); \
    prefix##_writetrunc(&writer, 3); \
    prefix##_write(&writer, 5, 3); \
    prefix##_writealign(&writer); \
    assert(prefix##_bytes(&writer) == 1 && prefix##_get_buffer(&writer)[0] == (expected_byte)); \
    unsigned char data[] = {0x31, 0x5e, 0x79}; \
    prefix##_writecopy(&writer, data, 24); \
    assert(prefix##_bits(&writer) == 32); \
    prefix##_readinit(&reader, prefix##_get_buffer(&writer), prefix##_bytes(&writer)); \
    assert(prefix##_look(&reader, 3) == 6 && prefix##_read(&reader, 3) == 6); \
    assert(prefix##_read(&reader, 3) == 5); \
    prefix##_adv(&reader, 2); \
    for (size_t i = 0; i < sizeof(data); ++i) { assert(prefix##_read(&reader, 8) == data[i]); } \
    assert(prefix##_look1(&reader) == -1 && prefix##_read1(&reader) == -1); \
    prefix##_reset(&writer); \
    assert(!prefix##_bits(&writer)); \
    prefix##_writeclear(&writer); \
  } while (0)

int main(int argc, char **argv)
{
  CHECK_PACK(oggpack, 46);
  CHECK_PACK(oggpackB, 212);
  test_holes();
  if (argc == 3) {
    if (!strcmp(argv[1], "write")) {
      FILE *out = fopen(argv[2], "wb");
      assert(out);
      produce(out);
      assert(!fclose(out));
    } else {
      FILE *in = fopen(argv[2], "rb");
      assert(in);
      consume(in);
      assert(!fclose(in));
    }
  } else {
    FILE *file = tmpfile();
    assert(file);
    produce(file);
    rewind(file);
    consume(file);
    assert(!fclose(file));
  }
  return 0;
}
