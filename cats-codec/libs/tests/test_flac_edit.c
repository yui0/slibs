/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <FLAC/all.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#define FRAMES 20000

static uint64_t hash;
static FLAC__StreamDecoderWriteStatus on_write(const FLAC__StreamDecoder *d, const FLAC__Frame *f,
                                               const FLAC__int32 *const b[], void *u)
{
  (void)d; (void)u;
  for (uint32_t i = 0; i < f->header.blocksize; i++)
    for (uint32_t c = 0; c < f->header.channels; c++) hash = hash * 1099511628211ull + (uint32_t)b[c][i] + 1;
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}
static void on_error(const FLAC__StreamDecoder *d, FLAC__StreamDecoderErrorStatus s, void *u) { (void)d; (void)s; (void)u; assert(0); }

static uint64_t audio_hash(const char *path, int ogg)
{
  FLAC__StreamDecoder *d = FLAC__stream_decoder_new();
  hash = 1469598103934665603ull;
  assert((ogg ? FLAC__stream_decoder_init_ogg_file(d, path, on_write, NULL, on_error, NULL)
              : FLAC__stream_decoder_init_file(d, path, on_write, NULL, on_error, NULL)) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(FLAC__stream_decoder_finish(d));
  FLAC__stream_decoder_delete(d);
  return hash;
}

static void make(const char *path, int ogg, int padding)
{
  FLAC__StreamEncoder *e = FLAC__stream_encoder_new();
  FLAC__stream_encoder_set_channels(e, 2);
  FLAC__stream_encoder_set_bits_per_sample(e, 16);
  FLAC__stream_encoder_set_sample_rate(e, 44100);
  FLAC__stream_encoder_set_total_samples_estimate(e, FRAMES);
  FLAC__StreamMetadata *m[2];
  uint32_t n = 0;
  m[n] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
  FLAC__StreamMetadata_VorbisComment_Entry t;
  assert(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&t, "TITLE", "one"));
  assert(FLAC__metadata_object_vorbiscomment_append_comment(m[n++], t, false));
  if (padding) {
    m[n] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING);
    m[n++]->length = padding;
  }
  assert(FLAC__stream_encoder_set_metadata(e, m, n));
  assert((ogg ? FLAC__stream_encoder_init_ogg_file(e, path, NULL, NULL) : FLAC__stream_encoder_init_file(e, path, NULL, NULL)) == FLAC__STREAM_ENCODER_INIT_STATUS_OK);
  static FLAC__int32 pcm[FRAMES * 2];
  FLAC__int32 *p = pcm;
  for (uint32_t i = 0; i < FRAMES; i++) {
    *p++ = (FLAC__int32)(8000 * ((i % 100) / 50.0 - 1)) + (i % 7);
    *p++ = (FLAC__int32)(i * 3 % 5000) - 2500;
  }
  assert(FLAC__stream_encoder_process_interleaved(e, pcm, FRAMES));
  assert(FLAC__stream_encoder_finish(e));
  FLAC__stream_encoder_delete(e);
  for (uint32_t i = 0; i < n; i++) FLAC__metadata_object_delete(m[i]);
}

static FLAC__StreamMetadata *comment(const char *name, const char *value)
{
  FLAC__StreamMetadata *c = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
  FLAC__StreamMetadata_VorbisComment_Entry e;
  assert(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&e, name, value));
  assert(FLAC__metadata_object_vorbiscomment_append_comment(c, e, false));
  return c;
}

static FLAC__StreamMetadata *app(const char *id, uint32_t size)
{
  FLAC__StreamMetadata *a = FLAC__metadata_object_new(FLAC__METADATA_TYPE_APPLICATION);
  memcpy(a->data.application.id, id, 4);
  uint8_t *d = malloc(size);
  memset(d, 0x5a, size);
  assert(FLAC__metadata_object_application_set_data(a, d, size, false));
  return a;
}

static off_t file_size(const char *p) { struct stat st; assert(!stat(p, &st)); return st.st_size; }

static int count_types(const char *path, FLAC__MetadataType type, int *total)
{
  FLAC__Metadata_SimpleIterator *it = FLAC__metadata_simple_iterator_new();
  assert(FLAC__metadata_simple_iterator_init(it, path, true, false));
  int n = 0, all = 0, last_seen = 0;
  do {
    all++;
    if (FLAC__metadata_simple_iterator_get_block_type(it) == type) n++;
    if (FLAC__metadata_simple_iterator_is_last(it)) last_seen++;
  } while (FLAC__metadata_simple_iterator_next(it));
  assert(last_seen == 1);
  FLAC__metadata_simple_iterator_delete(it);
  if (total) *total = all;
  return n;
}

static void simple(void)
{
  const char *path = "/tmp/cats_edit_simple.flac";
  make(path, 0, 0);
  uint64_t ref = audio_hash(path, 0);
  FLAC__Metadata_SimpleIterator *it = FLAC__metadata_simple_iterator_new();
  assert(FLAC__metadata_simple_iterator_init(it, path, false, true));
  assert(FLAC__metadata_simple_iterator_is_writable(it));
  assert(FLAC__metadata_simple_iterator_get_block_type(it) == FLAC__METADATA_TYPE_STREAMINFO);
  assert(FLAC__metadata_simple_iterator_get_block_offset(it) == 4);
  assert(!FLAC__metadata_simple_iterator_prev(it));
  /* insert without padding rewrites the file */
  FLAC__StreamMetadata *a = app("test", 100);
  assert(FLAC__metadata_simple_iterator_insert_block_after(it, a, false));
  assert(FLAC__metadata_simple_iterator_get_block_type(it) == FLAC__METADATA_TYPE_APPLICATION);
  uint8_t id[4];
  assert(FLAC__metadata_simple_iterator_get_application_id(it, id) && !memcmp(id, "test", 4));
  FLAC__metadata_object_delete(a);
  /* STREAMINFO rules */
  FLAC__StreamMetadata *si = FLAC__metadata_object_new(FLAC__METADATA_TYPE_STREAMINFO);
  assert(!FLAC__metadata_simple_iterator_insert_block_after(it, si, false));
  assert(!FLAC__metadata_simple_iterator_set_block(it, si, false));
  FLAC__metadata_object_delete(si);
  /* append padding right after the application block */
  FLAC__StreamMetadata *pad = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING);
  pad->length = 1000;
  off_t before = file_size(path);
  assert(FLAC__metadata_simple_iterator_insert_block_after(it, pad, false));
  FLAC__metadata_object_delete(pad);
  assert(file_size(path) == before + 1004);
  assert(!FLAC__metadata_simple_iterator_is_last(it));
  /* move to application block and grow it using padding: size must not change */
  assert(FLAC__metadata_simple_iterator_prev(it));
  assert(FLAC__metadata_simple_iterator_get_block_type(it) == FLAC__METADATA_TYPE_APPLICATION);
  before = file_size(path);
  a = app("test", 300);
  assert(FLAC__metadata_simple_iterator_set_block(it, a, true));
  FLAC__metadata_object_delete(a);
  assert(file_size(path) == before);
  assert(FLAC__metadata_simple_iterator_get_block_length(it) == 304);
  /* shrink back: padding grows */
  a = app("test", 50);
  assert(FLAC__metadata_simple_iterator_set_block(it, a, true));
  FLAC__metadata_object_delete(a);
  assert(file_size(path) == before);
  /* insert a comment into padding */
  FLAC__StreamMetadata *c = comment("ARTIST", "cat");
  assert(FLAC__metadata_simple_iterator_insert_block_after(it, c, true));
  assert(file_size(path) == before);
  FLAC__metadata_object_delete(c);
  FLAC__StreamMetadata *got = FLAC__metadata_simple_iterator_get_block(it);
  assert(got && got->type == FLAC__METADATA_TYPE_VORBIS_COMMENT && got->data.vorbis_comment.num_comments == 1);
  FLAC__metadata_object_delete(got);
  /* shrinking created a second padding block, the comment consumed part of the first */
  assert(count_types(path, FLAC__METADATA_TYPE_PADDING, NULL) == 2);
  assert(audio_hash(path, 0) == ref);
  /* delete with padding keeps the size, without shrinks it */
  assert(FLAC__metadata_simple_iterator_delete_block(it, true));
  assert(file_size(path) == before);
  assert(FLAC__metadata_simple_iterator_get_block_type(it) == FLAC__METADATA_TYPE_APPLICATION);
  assert(FLAC__metadata_simple_iterator_delete_block(it, false));
  assert(file_size(path) == before - 58);
  assert(!FLAC__metadata_simple_iterator_delete_block(it, false) || FLAC__metadata_simple_iterator_get_block_type(it) != FLAC__METADATA_TYPE_STREAMINFO);
  /* delete the last block: previous becomes last */
  while (FLAC__metadata_simple_iterator_next(it)) {}
  while (!FLAC__metadata_simple_iterator_is_last(it)) assert(0);
  int total;
  count_types(path, FLAC__METADATA_TYPE_PADDING, &total);
  assert(FLAC__metadata_simple_iterator_get_block_type(it) != FLAC__METADATA_TYPE_STREAMINFO);
  assert(FLAC__metadata_simple_iterator_delete_block(it, false));
  int total2;
  count_types(path, FLAC__METADATA_TYPE_PADDING, &total2);
  assert(total2 == total - 1);
  assert(audio_hash(path, 0) == ref);
  FLAC__metadata_simple_iterator_delete(it);
  /* level 0 */
  FLAC__StreamMetadata info, *tags;
  assert(FLAC__metadata_get_streaminfo(path, &info) && info.data.stream_info.sample_rate == 44100 &&
         info.data.stream_info.total_samples == FRAMES);
  assert(!FLAC__metadata_get_tags(path, &tags) && !tags);
  FLAC__StreamMetadata *pic;
  assert(!FLAC__metadata_get_picture(path, &pic, (FLAC__StreamMetadata_Picture_Type)-1, NULL, NULL, -1, -1, -1, -1));
  assert(!FLAC__metadata_get_cuesheet(path, &pic));
  unlink(path);
}

static size_t cb_read(void *p, size_t s, size_t n, FLAC__IOHandle h) { return fread(p, s, n, h); }
static size_t cb_write(const void *p, size_t s, size_t n, FLAC__IOHandle h) { return fwrite(p, s, n, h); }
static int cb_seek(FLAC__IOHandle h, FLAC__int64 o, int w) { return fseeko(h, o, w); }
static FLAC__int64 cb_tell(FLAC__IOHandle h) { return ftello(h); }
static int cb_eof(FLAC__IOHandle h) { return feof(h); }

static void chain(void)
{
  const char *path = "/tmp/cats_edit_chain.flac", *copy = "/tmp/cats_edit_chain2.flac";
  make(path, 0, 2000);
  uint64_t ref = audio_hash(path, 0);
  off_t size0 = file_size(path);
  FLAC__Metadata_Chain *c = FLAC__metadata_chain_new();
  FLAC__Metadata_Iterator *it = FLAC__metadata_iterator_new();
  assert(FLAC__metadata_chain_read(c, path));
  FLAC__metadata_iterator_init(it, c);
  assert(FLAC__metadata_iterator_get_block_type(it) == FLAC__METADATA_TYPE_STREAMINFO);
  assert(!FLAC__metadata_iterator_prev(it));
  assert(FLAC__metadata_iterator_next(it));
  FLAC__StreamMetadata *vc = FLAC__metadata_iterator_get_block(it);
  assert(vc->type == FLAC__METADATA_TYPE_VORBIS_COMMENT);
  FLAC__StreamMetadata_VorbisComment_Entry e;
  assert(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&e, "ALBUM", "cats album with a long name"));
  assert(FLAC__metadata_object_vorbiscomment_append_comment(vc, e, false));
  assert(!FLAC__metadata_chain_check_if_tempfile_needed(c, true));
  assert(FLAC__metadata_chain_check_if_tempfile_needed(c, false));
  assert(FLAC__metadata_chain_write(c, true, true));
  assert(file_size(path) == size0);
  assert(audio_hash(path, 0) == ref);
  /* insert a block bigger than the padding: rewrite */
  FLAC__StreamMetadata *big = app("bigg", 5000);
  assert(FLAC__metadata_iterator_insert_block_after(it, big));
  assert(FLAC__metadata_chain_check_if_tempfile_needed(c, true));
  assert(FLAC__metadata_chain_write(c, true, false));
  assert(file_size(path) > size0);
  assert(audio_hash(path, 0) == ref);
  /* delete: sort padding then write */
  assert(FLAC__metadata_iterator_delete_block(it, true));
  FLAC__metadata_chain_sort_padding(c);
  FLAC__metadata_chain_merge_padding(c);
  assert(FLAC__metadata_chain_write(c, true, false));
  FLAC__metadata_iterator_delete(it);
  FLAC__metadata_chain_delete(c);
  assert(audio_hash(path, 0) == ref);
  int total;
  assert(count_types(path, FLAC__METADATA_TYPE_PADDING, &total) == 1);
  /* new file, then callbacks */
  c = FLAC__metadata_chain_new();
  assert(FLAC__metadata_chain_read(c, path));
  assert(FLAC__metadata_chain_write_new_file(c, copy, false));
  assert(audio_hash(copy, 0) == ref);
  assert(file_size(copy) == file_size(path));
  FLAC__metadata_chain_delete(c);

  c = FLAC__metadata_chain_new();
  FILE *f = fopen(copy, "r+b");
  FLAC__IOCallbacks cb = {cb_read, cb_write, cb_seek, cb_tell, cb_eof, NULL};
  assert(FLAC__metadata_chain_read_with_callbacks(c, f, cb));
  assert(!FLAC__metadata_chain_write(c, true, false));
  assert(FLAC__metadata_chain_status(c) == FLAC__METADATA_CHAIN_STATUS_READ_WRITE_MISMATCH);
  it = FLAC__metadata_iterator_new();
  FLAC__metadata_iterator_init(it, c);
  FLAC__metadata_iterator_next(it);
  FLAC__StreamMetadata *t = comment("GENRE", "x");
  assert(FLAC__metadata_iterator_insert_block_before(it, t));
  assert(!FLAC__metadata_chain_check_if_tempfile_needed(c, true));
  assert(FLAC__metadata_chain_write_with_callbacks(c, true, f, cb));
  FLAC__metadata_iterator_delete(it);
  FLAC__metadata_chain_delete(c);
  fclose(f);
  assert(audio_hash(copy, 0) == ref);
  assert(count_types(copy, FLAC__METADATA_TYPE_VORBIS_COMMENT, NULL) == 2);
  FLAC__StreamMetadata *tags;
  assert(FLAC__metadata_get_tags(copy, &tags) && tags->data.vorbis_comment.num_comments == 1);
  FLAC__metadata_object_delete(tags);

  /* tempfile write through callbacks */
  c = FLAC__metadata_chain_new();
  f = fopen(copy, "rb");
  assert(FLAC__metadata_chain_read_with_callbacks(c, f, cb));
  it = FLAC__metadata_iterator_new();
  FLAC__metadata_iterator_init(it, c);
  FLAC__metadata_iterator_next(it);
  big = app("bigg", 9000);
  assert(FLAC__metadata_iterator_insert_block_after(it, big));
  assert(FLAC__metadata_chain_check_if_tempfile_needed(c, true));
  assert(!FLAC__metadata_chain_write_with_callbacks(c, true, f, cb));
  assert(FLAC__metadata_chain_status(c) == FLAC__METADATA_CHAIN_STATUS_WRONG_WRITE_CALL);
  FILE *tmp = fopen(path, "wb");
  FLAC__IOCallbacks tcb = {NULL, cb_write, NULL, NULL, NULL, NULL};
  assert(FLAC__metadata_chain_write_with_callbacks_and_tempfile(c, true, f, cb, tmp, tcb));
  fclose(tmp);
  fclose(f);
  FLAC__metadata_iterator_delete(it);
  FLAC__metadata_chain_delete(c);
  assert(audio_hash(path, 0) == ref);
  assert(count_types(path, FLAC__METADATA_TYPE_APPLICATION, NULL) == 1);
  unlink(path);
  unlink(copy);
}

static void ogg(void)
{
  const char *path = "/tmp/cats_edit_ogg.oga";
  make(path, 1, 300);
  FLAC__Metadata_Chain *c = FLAC__metadata_chain_new();
  assert(!FLAC__metadata_chain_read(c, path));
  assert(FLAC__metadata_chain_read_ogg(c, path));
  FLAC__Metadata_Iterator *it = FLAC__metadata_iterator_new();
  FLAC__metadata_iterator_init(it, c);
  int n = 1;
  assert(FLAC__metadata_iterator_get_block_type(it) == FLAC__METADATA_TYPE_STREAMINFO);
  while (FLAC__metadata_iterator_next(it)) n++;
  assert(n == 3);
  assert(!FLAC__metadata_chain_write(c, true, false));
  FLAC__metadata_iterator_delete(it);
  FLAC__metadata_chain_delete(c);
  FLAC__StreamMetadata info, *tags;
  assert(FLAC__metadata_get_streaminfo(path, &info) && info.data.stream_info.channels == 2);
  assert(FLAC__metadata_get_tags(path, &tags));
  FLAC__metadata_object_delete(tags);
  unlink(path);
}

static void id3(void)
{
  const char *path = "/tmp/cats_edit_id3.flac", *src = "/tmp/cats_edit_id3src.flac";
  make(src, 0, 0);
  FILE *in = fopen(src, "rb"), *out = fopen(path, "wb");
  uint8_t tag[10 + 130] = {'I', 'D', '3', 3, 0, 0, 0, 0, 1, 2};
  assert(fwrite(tag, 1, sizeof(tag), out) == sizeof(tag));
  int ch;
  while ((ch = fgetc(in)) != EOF) fputc(ch, out);
  fclose(in);
  fclose(out);
  uint64_t ref = audio_hash(src, 0);
  FLAC__Metadata_SimpleIterator *it = FLAC__metadata_simple_iterator_new();
  assert(FLAC__metadata_simple_iterator_init(it, path, false, false));
  assert(FLAC__metadata_simple_iterator_get_block_offset(it) == 144);
  FLAC__StreamMetadata *a = app("test", 10);
  assert(FLAC__metadata_simple_iterator_insert_block_after(it, a, false));
  FLAC__metadata_object_delete(a);
  FLAC__metadata_simple_iterator_delete(it);
  FLAC__Metadata_Chain *c = FLAC__metadata_chain_new();
  assert(FLAC__metadata_chain_read(c, path));
  assert(FLAC__metadata_chain_write(c, false, false));
  FLAC__metadata_chain_delete(c);
  /* garbage and truncated input */
  FILE *f = fopen(path, "wb");
  fputs("not flac at all", f);
  fclose(f);
  c = FLAC__metadata_chain_new();
  assert(!FLAC__metadata_chain_read(c, path));
  assert(FLAC__metadata_chain_status(c) == FLAC__METADATA_CHAIN_STATUS_NOT_A_FLAC_FILE);
  assert(!FLAC__metadata_chain_read(c, "/nonexistent/x.flac"));
  assert(FLAC__metadata_chain_status(c) == FLAC__METADATA_CHAIN_STATUS_ERROR_OPENING_FILE);
  FLAC__metadata_chain_delete(c);
  it = FLAC__metadata_simple_iterator_new();
  assert(!FLAC__metadata_simple_iterator_init(it, path, true, false));
  assert(FLAC__metadata_simple_iterator_status(it) == FLAC__METADATA_SIMPLE_ITERATOR_STATUS_NOT_A_FLAC_FILE);
  FLAC__metadata_simple_iterator_delete(it);
  assert(!strcmp(FLAC__Metadata_ChainStatusString[FLAC__METADATA_CHAIN_STATUS_WRONG_WRITE_CALL], "FLAC__METADATA_CHAIN_STATUS_WRONG_WRITE_CALL"));
  (void)ref;
  unlink(path);
  unlink(src);
}

int main(void)
{
  simple();
  chain();
  ogg();
  id3();
  puts("flac edit ok");
  return 0;
}
