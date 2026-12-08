/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 */
#include "FLAC/all.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { FIRST = 1197, SECOND = 674, RATE = 44100 };

typedef struct {
  FILE *input;
  uint64_t in_link, written;
  unsigned links, tag, errors;
  bool check_data;
} Reader;

static int32_t signal_sample(uint64_t sample, unsigned tag)
{
  return ((int32_t)((sample * 17 + tag * 131) % 20000) - 10000) * 2;
}

static FLAC__StreamEncoderWriteStatus write_packet(const FLAC__StreamEncoder *e,
    const FLAC__byte *buffer, size_t size, uint32_t samples, uint32_t frame, void *user)
{
  (void)e;
  (void)samples;
  (void)frame;
  return fwrite(buffer, 1, size, user) == size ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK :
         FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
}

static void encode_mode(const char *path, int serial, unsigned count, unsigned tag, bool ogg, bool stream)
{
  FLAC__StreamEncoder *e = FLAC__stream_encoder_new();
  assert(e && FLAC__stream_encoder_set_channels(e, 1));
  assert(FLAC__stream_encoder_set_sample_rate(e, RATE));
  assert(FLAC__stream_encoder_set_bits_per_sample(e, 16));
  assert(FLAC__stream_encoder_set_blocksize(e, 256));
  assert(FLAC__stream_encoder_set_verify(e, true));
  if (ogg) {
    assert(FLAC__stream_encoder_set_ogg_serial_number(e, serial));
  }

  FLAC__StreamMetadata *tags = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
  FLAC__StreamMetadata *padding = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING);
  assert(tags && padding);
  padding->length = 70000;  /* Span multiple Ogg pages. */
  char title[] = {'0' + tag, 0};
  FLAC__StreamMetadata_VorbisComment_Entry entry;
  assert(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&entry, "TITLE", title));
  assert(FLAC__metadata_object_vorbiscomment_append_comment(tags, entry, false));
  FLAC__StreamMetadata *blocks[] = {padding, tags};
  assert(FLAC__stream_encoder_set_metadata(e, blocks, 2));
  FILE *out = stream ? fopen(path, "wb") : NULL;
  FLAC__StreamEncoderInitStatus init;
  if (stream) {
    assert(out && ogg);
    /* Sample estimates are advisory. A streaming encoder cannot seek back. */
    assert(FLAC__stream_encoder_set_total_samples_estimate(e, count + 25));
    init = FLAC__stream_encoder_init_ogg_stream(e, NULL, write_packet, NULL, NULL, NULL, out);
  } else {
    init = ogg ? FLAC__stream_encoder_init_ogg_file(e, path, NULL, NULL) :
           FLAC__stream_encoder_init_file(e, path, NULL, NULL);
  }
  assert(init == FLAC__STREAM_ENCODER_INIT_STATUS_OK);
  int32_t pcm[FIRST];
  assert(count <= FIRST);
  for (unsigned i = 0; i < count; i++) {
    pcm[i] = signal_sample(i, tag);
  }
  assert(FLAC__stream_encoder_process_interleaved(e, pcm, count));
  assert(FLAC__stream_encoder_finish(e));
  FLAC__stream_encoder_delete(e);
  if (out) {
    assert(!fclose(out));
  }
  FLAC__metadata_object_delete(tags);
  FLAC__metadata_object_delete(padding);
}

static void encode(const char *path, int serial, unsigned count, unsigned tag, bool ogg)
{
  encode_mode(path, serial, count, tag, ogg, false);
}

static FLAC__StreamDecoderReadStatus read_short(const FLAC__StreamDecoder *d,
    FLAC__byte *out, size_t *bytes, void *user)
{
  (void)d;
  Reader *r = user;
  size_t count = *bytes > 317 ? 317 : *bytes;
  *bytes = fread(out, 1, count, r->input);
  return *bytes ? FLAC__STREAM_DECODER_READ_STATUS_CONTINUE :
         ferror(r->input) ? FLAC__STREAM_DECODER_READ_STATUS_ABORT : FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
}

static void metadata(const FLAC__StreamDecoder *d, const FLAC__StreamMetadata *m, void *user)
{
  (void)d;
  Reader *r = user;
  if (m->type == FLAC__METADATA_TYPE_STREAMINFO) {
    assert(m->data.stream_info.sample_rate == RATE && m->data.stream_info.channels == 1);
    r->links++;
    r->in_link = 0;
  } else if (m->type == FLAC__METADATA_TYPE_VORBIS_COMMENT) {
    int index = FLAC__metadata_object_vorbiscomment_find_entry_from(m, 0, "TITLE");
    assert(index >= 0);
    const FLAC__StreamMetadata_VorbisComment_Entry *entry = &m->data.vorbis_comment.comments[index];
    assert(entry->length == 7 && !memcmp(entry->entry, "TITLE=", 6));
    r->tag = entry->entry[6] - '0';
  } else if (m->type == FLAC__METADATA_TYPE_PADDING) {
    assert(m->length == 70000);
  }
}

static FLAC__StreamDecoderWriteStatus consume(const FLAC__StreamDecoder *d, const FLAC__Frame *f,
    const FLAC__int32 *const *data, void *user)
{
  (void)d;
  Reader *r = user;
  assert(f->header.channels == 1 && f->header.bits_per_sample == 16);
  if (r->check_data) {
    assert(f->header.number.sample_number == r->in_link);
  }
  for (uint32_t i = 0; i < f->header.blocksize; i++) {
    assert(data[0][i] == signal_sample(f->header.number.sample_number + i, r->tag));
  }
  r->in_link = f->header.number.sample_number + f->header.blocksize;
  r->written += f->header.blocksize;
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static void error(const FLAC__StreamDecoder *d, FLAC__StreamDecoderErrorStatus status, void *user)
{
  (void)d;
  (void)status;
  ((Reader *)user)->errors++;
}

static FLAC__StreamDecoder *reader_new(void)
{
  FLAC__StreamDecoder *d = FLAC__stream_decoder_new();
  assert(d && FLAC__stream_decoder_set_metadata_respond_all(d));
  assert(FLAC__stream_decoder_set_md5_checking(d, true));
  return d;
}

static void concatenate(const char *dest, const char *first, const char *second)
{
  FILE *out = fopen(dest, "wb");
  assert(out);
  const char *links[] = {first, second};
  for (unsigned i = 0; i < 2; i++) {
    FILE *input = fopen(links[i], "rb");
    assert(input);
    char buffer[4096];
    size_t count;
    while ((count = fread(buffer, 1, sizeof(buffer), input))) {
      assert(fwrite(buffer, 1, count, out) == count);
    }
    assert(!ferror(input));
    fclose(input);
  }
  assert(!fclose(out));
}

static void read_single(const char *path, unsigned frames)
{
  FLAC__StreamDecoder *d = reader_new();
  Reader r = {.input = fopen(path, "rb"), .check_data = true};
  assert(r.input);
  assert(FLAC__stream_decoder_init_ogg_stream(d, read_short, NULL, NULL, NULL, NULL, consume, metadata, error,
         &r) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(r.written == frames && r.links == 1 && !r.errors);
  assert(FLAC__stream_decoder_finish(d));
  FLAC__stream_decoder_delete(d);
  fclose(r.input);
}

static void read_chained(const char *path, bool ogg)
{
  FLAC__StreamDecoder *d = reader_new();
  Reader r = {.check_data = true};
  assert(FLAC__stream_decoder_set_decode_chained_stream(d, true));
  assert(FLAC__stream_decoder_get_decode_chained_stream(d));
  FLAC__StreamDecoderInitStatus init = ogg ? FLAC__stream_decoder_init_ogg_file(d, path, consume, metadata, error, &r) :
                                       FLAC__stream_decoder_init_file(d, path, consume, metadata, error, &r);
  assert(init == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(FLAC__stream_decoder_get_link_lengths(d, NULL) == FLAC__STREAM_DECODER_GET_LINK_LENGTHS_NOT_INDEXED);
  assert(FLAC__stream_decoder_process_until_end_of_link(d));
  assert(FLAC__stream_decoder_get_state(d) == FLAC__STREAM_DECODER_END_OF_LINK);
  assert(r.links == 1 && r.written == FIRST && !r.errors);
  assert(FLAC__stream_decoder_finish_link(d));
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(r.links == 2 && r.written == FIRST + SECOND && !r.errors);
  uint64_t *lengths = NULL;
  assert(FLAC__stream_decoder_get_link_lengths(d, &lengths) == 2);
  assert(lengths && lengths[0] == FIRST && lengths[1] == SECOND);
  free(lengths);
  assert(FLAC__stream_decoder_finish(d));
  FLAC__stream_decoder_delete(d);
}

static void seek_chained(const char *path)
{
  FLAC__StreamDecoder *d = reader_new();
  Reader r = {0};
  assert(FLAC__stream_decoder_set_decode_chained_stream(d, true));
  assert(FLAC__stream_decoder_init_ogg_file(d, path, consume, metadata, error, &r) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(FLAC__stream_decoder_find_total_samples(d) == FIRST + SECOND);
  assert(FLAC__stream_decoder_get_link_lengths(d, NULL) == 2);
  assert(!r.links && !r.written && !r.errors);
  assert(FLAC__stream_decoder_seek_absolute(d, FIRST + 117));
  assert(r.links == 1 && r.tag == 2 && r.written && r.in_link == 117 + r.written);
  assert(FLAC__stream_decoder_reset(d));
  r = (Reader) {
    .check_data = true
  };
  assert(FLAC__stream_decoder_process_until_end_of_metadata(d) && r.links == 1);
  assert(FLAC__stream_decoder_skip_single_link(d) && !r.written);
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(r.written == SECOND && r.links == 2 && !r.errors);
  assert(FLAC__stream_decoder_finish(d));
  FLAC__stream_decoder_delete(d);
}

int main(int argc, char **argv)
{
  assert(FLAC_API_SUPPORTS_OGG_FLAC);
  if (argc == 3 && !strcmp(argv[1], "write")) {
    encode(argv[2], 123, FIRST, 1, true);
    return 0;
  }
  if (argc == 3 && !strcmp(argv[1], "read")) {
    read_single(argv[2], FIRST);
    return 0;
  }
  if (argc == 3 && !strcmp(argv[1], "write-empty")) {
    encode(argv[2], 123, 0, 0, true);
    return 0;
  }
  if (argc == 3 && !strcmp(argv[1], "read-empty")) {
    read_single(argv[2], 0);
    return 0;
  }
  char first[] = "/tmp/cats-ogg-first-XXXXXX";
  char second[] = "/tmp/cats-ogg-second-XXXXXX";
  char chain[] = "/tmp/cats-ogg-chain-XXXXXX";
  int a = mkstemp(first), b = mkstemp(second), c = mkstemp(chain);
  assert(a >= 0 && b >= 0 && c >= 0);
  close(a);
  close(b);
  close(c);
  encode(first, 7, FIRST, 1, true);
  encode(second, 42, SECOND, 2, true);
  concatenate(chain, first, second);
  read_single(first, FIRST);
  read_chained(chain, true);
  seek_chained(chain);

  Reader r = {.check_data = true};
  FLAC__StreamDecoder *d = reader_new();
  assert(FLAC__stream_decoder_set_ogg_serial_number(d, 42));
  assert(FLAC__stream_decoder_init_ogg_file(d, chain, consume, metadata, error, &r) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(r.links == 1 && r.tag == 2 && r.written == SECOND && !r.errors);
  FLAC__stream_decoder_delete(d);

  FILE *damaged = fopen(first, "r+b");
  assert(damaged && !fseek(damaged, 22, SEEK_SET));
  int byte = fgetc(damaged);
  assert(byte != EOF && !fseek(damaged, 22, SEEK_SET));
  assert(fputc(byte ^ 1, damaged) != EOF && !fclose(damaged));
  d = reader_new();
  r = (Reader) {
    0
  };
  assert(FLAC__stream_decoder_init_ogg_file(d, first, consume, metadata, error, &r) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(!FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(!r.written && r.errors);
  FLAC__stream_decoder_delete(d);

  encode(first, 0, FIRST, 1, false);
  encode(second, 0, SECOND, 2, false);
  concatenate(chain, first, second);
  read_chained(chain, false);

  encode_mode(first, 7, FIRST, 1, true, true);
  read_single(first, FIRST);
  encode(first, 7, 0, 0, true);
  read_single(first, 0);
  unlink(first);
  unlink(second);
  unlink(chain);
  return 0;
}
