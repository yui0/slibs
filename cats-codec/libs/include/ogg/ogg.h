/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_OGG_ABI_H
#define CATS_OGG_ABI_H

#include <stddef.h>
#include "os_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  void *iov_base;
  size_t iov_len;
} ogg_iovec_t;

typedef struct {
  long endbyte;
  int endbit;
  unsigned char *buffer, *ptr;
  long storage;
} oggpack_buffer;

typedef struct {
  unsigned char *header;
  long header_len;
  unsigned char *body;
  long body_len;
} ogg_page;

typedef struct {
  unsigned char *body_data;
  long body_storage, body_fill, body_returned;
  int *lacing_vals;
  ogg_int64_t *granule_vals;
  long lacing_storage, lacing_fill, lacing_packet, lacing_returned;
  unsigned char header[282];
  int header_fill, e_o_s, b_o_s;
  long serialno, pageno;
  ogg_int64_t packetno, granulepos;
} ogg_stream_state;

typedef struct {
  unsigned char *packet;
  long bytes, b_o_s, e_o_s;
  ogg_int64_t granulepos, packetno;
} ogg_packet;

typedef struct {
  unsigned char *data;
  int storage, fill, returned, unsynced, headerbytes, bodybytes;
} ogg_sync_state;

void oggpack_writeinit(oggpack_buffer *buffer);
int oggpack_writecheck(oggpack_buffer *buffer);
void oggpack_writetrunc(oggpack_buffer *buffer, long bits);
void oggpack_writealign(oggpack_buffer *buffer);
void oggpack_writecopy(oggpack_buffer *buffer, void *data, long bits);
void oggpack_reset(oggpack_buffer *buffer);
void oggpack_writeclear(oggpack_buffer *buffer);
void oggpack_readinit(oggpack_buffer *buffer, unsigned char *data, int size);
void oggpack_write(oggpack_buffer *buffer, unsigned long value, int bits);
long oggpack_look(oggpack_buffer *buffer, int bits);
long oggpack_look1(oggpack_buffer *buffer);
void oggpack_adv(oggpack_buffer *buffer, int bits);
void oggpack_adv1(oggpack_buffer *buffer);
long oggpack_read(oggpack_buffer *buffer, int bits);
long oggpack_read1(oggpack_buffer *buffer);
long oggpack_bytes(oggpack_buffer *buffer);
long oggpack_bits(oggpack_buffer *buffer);
unsigned char *oggpack_get_buffer(oggpack_buffer *buffer);

void oggpackB_writeinit(oggpack_buffer *buffer);
int oggpackB_writecheck(oggpack_buffer *buffer);
void oggpackB_writetrunc(oggpack_buffer *buffer, long bits);
void oggpackB_writealign(oggpack_buffer *buffer);
void oggpackB_writecopy(oggpack_buffer *buffer, void *data, long bits);
void oggpackB_reset(oggpack_buffer *buffer);
void oggpackB_writeclear(oggpack_buffer *buffer);
void oggpackB_readinit(oggpack_buffer *buffer, unsigned char *data, int size);
void oggpackB_write(oggpack_buffer *buffer, unsigned long value, int bits);
long oggpackB_look(oggpack_buffer *buffer, int bits);
long oggpackB_look1(oggpack_buffer *buffer);
void oggpackB_adv(oggpack_buffer *buffer, int bits);
void oggpackB_adv1(oggpack_buffer *buffer);
long oggpackB_read(oggpack_buffer *buffer, int bits);
long oggpackB_read1(oggpack_buffer *buffer);
long oggpackB_bytes(oggpack_buffer *buffer);
long oggpackB_bits(oggpack_buffer *buffer);
unsigned char *oggpackB_get_buffer(oggpack_buffer *buffer);

int ogg_stream_init(ogg_stream_state *stream, int serial);
int ogg_stream_reset(ogg_stream_state *stream);
int ogg_stream_reset_serialno(ogg_stream_state *stream, int serial);
int ogg_stream_check(ogg_stream_state *stream);
int ogg_stream_clear(ogg_stream_state *stream);
int ogg_stream_destroy(ogg_stream_state *stream);
int ogg_stream_eos(ogg_stream_state *stream);
int ogg_stream_packetin(ogg_stream_state *stream, ogg_packet *packet);
int ogg_stream_iovecin(ogg_stream_state *stream, ogg_iovec_t *iov, int count,
                       long eos, ogg_int64_t granule);
int ogg_stream_pagein(ogg_stream_state *stream, ogg_page *page);
int ogg_stream_packetout(ogg_stream_state *stream, ogg_packet *packet);
int ogg_stream_packetpeek(ogg_stream_state *stream, ogg_packet *packet);
int ogg_stream_pageout(ogg_stream_state *stream, ogg_page *page);
int ogg_stream_pageout_fill(ogg_stream_state *stream, ogg_page *page, int fill);
int ogg_stream_flush(ogg_stream_state *stream, ogg_page *page);
int ogg_stream_flush_fill(ogg_stream_state *stream, ogg_page *page, int fill);

int ogg_sync_init(ogg_sync_state *sync);
int ogg_sync_reset(ogg_sync_state *sync);
int ogg_sync_check(ogg_sync_state *sync);
int ogg_sync_clear(ogg_sync_state *sync);
int ogg_sync_destroy(ogg_sync_state *sync);
char *ogg_sync_buffer(ogg_sync_state *sync, long size);
int ogg_sync_wrote(ogg_sync_state *sync, long bytes);
long ogg_sync_pageseek(ogg_sync_state *sync, ogg_page *page);
int ogg_sync_pageout(ogg_sync_state *sync, ogg_page *page);

int ogg_page_version(const ogg_page *page);
int ogg_page_continued(const ogg_page *page);
int ogg_page_bos(const ogg_page *page);
int ogg_page_eos(const ogg_page *page);
ogg_int64_t ogg_page_granulepos(const ogg_page *page);
int ogg_page_serialno(const ogg_page *page);
long ogg_page_pageno(const ogg_page *page);
int ogg_page_packets(const ogg_page *page);
void ogg_page_checksum_set(ogg_page *page);
void ogg_packet_clear(ogg_packet *packet);

#ifdef __cplusplus
}
#endif
#endif
