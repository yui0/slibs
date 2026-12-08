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

#include <string.h>
#include <stdlib.h>
#include <unistd.h>

enum { FRAMES = 9973, CHANNELS = 2 };

typedef struct {
  uint64_t sample;
  unsigned metadata, writes, errors;
  FILE *file;
} Reader;

static int32_t value(uint64_t i, unsigned channel)
{
  return ((int32_t)(i * (channel + 7) % 156077) - 58000) * 31;
}

static FLAC__StreamDecoderWriteStatus consume(const FLAC__StreamDecoder *d, const FLAC__Frame *f,
    const FLAC__int32 *const *data, void *client)
{
  Reader *reader = client;
  assert(FLAC__stream_decoder_get_channels(d) == CHANNELS);
  assert(f->header.bits_per_sample == 24);
  assert(f->header.number.sample_number == reader->sample);
  for (uint32_t i = 0; i < f->header.blocksize; i++) {
    assert(reader->sample < FRAMES);
    for (unsigned c = 0; c < CHANNELS; c++) {
      assert(data[c][i] == value(reader->sample, c));
    }
    reader->sample++;
  }
  reader->writes++;
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static void metadata(const FLAC__StreamDecoder *d, const FLAC__StreamMetadata *m, void *client)
{
  (void)d;
  Reader *reader = client;
  if (m->type == FLAC__METADATA_TYPE_STREAMINFO) {
    assert(m->data.stream_info.total_samples == FRAMES);
    reader->metadata++;
  } else if (m->type == FLAC__METADATA_TYPE_VORBIS_COMMENT) {
    assert(FLAC__metadata_object_vorbiscomment_find_entry_from(m, 0, "TITLE") == 0);
    reader->metadata++;
  }
}

static void failed(const FLAC__StreamDecoder *d, FLAC__StreamDecoderErrorStatus status, void *client)
{
  (void)d;
  (void)status;
  Reader *reader = client;
  reader->errors++;
}

static FLAC__StreamDecoderReadStatus read_short(const FLAC__StreamDecoder *d, FLAC__byte *out, size_t *bytes, void *client)
{
  (void)d;
  Reader *reader = client;
  size_t chunk = *bytes > 79 ? 79 : *bytes;
  *bytes = fread(out, 1, chunk, reader->file);
  return *bytes ? FLAC__STREAM_DECODER_READ_STATUS_CONTINUE :
         ferror(reader->file) ? FLAC__STREAM_DECODER_READ_STATUS_ABORT : FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
}

static void encode(const char *path)
{
  FLAC__StreamEncoder *e = FLAC__stream_encoder_new();
  assert(e);
  FLAC__StreamMetadata *tags = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
  FLAC__StreamMetadata *seek = FLAC__metadata_object_new(FLAC__METADATA_TYPE_SEEKTABLE);
  assert(tags && seek);
  FLAC__StreamMetadata_VorbisComment_Entry entry;
  assert(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&entry, "TITLE", "FLAC ABI test"));
  assert(FLAC__metadata_object_vorbiscomment_append_comment(tags, entry, false));
  assert(FLAC__metadata_object_seektable_template_append_point(seek, 6500));
  FLAC__StreamMetadata *blocks[] = {tags, seek};
  assert(FLAC__stream_encoder_set_metadata(e, blocks, 2));
  assert(FLAC__stream_encoder_set_channels(e, CHANNELS));
  assert(FLAC__stream_encoder_set_bits_per_sample(e, 24));
  assert(FLAC__stream_encoder_set_sample_rate(e, 48000));
  assert(FLAC__stream_encoder_set_total_samples_estimate(e, FRAMES + 100));
  assert(FLAC__stream_encoder_set_verify(e, true));
  assert(FLAC__stream_encoder_init_file(e, path, NULL, NULL) == FLAC__STREAM_ENCODER_INIT_STATUS_OK);
  for (unsigned first = 0; first < FRAMES;) {
    enum { BATCH = 257 };
    int32_t pcm[CHANNELS][BATCH];
    const int32_t *channels[] = {pcm[0], pcm[1]};
    unsigned count = FRAMES - first < BATCH ? FRAMES - first : BATCH;
    for (unsigned i = 0; i < count; i++) {
      for (unsigned c = 0; c < CHANNELS; c++) {
        pcm[c][i] = value(first + i, c);
      }
    }
    assert(FLAC__stream_encoder_process(e, channels, count));
    first += count;
  }
  assert(FLAC__stream_encoder_finish(e));
  FLAC__stream_encoder_delete(e);
  FLAC__metadata_object_delete(tags);
  FLAC__metadata_object_delete(seek);
}

int main(void)
{
  char path[] = "/tmp/cats-flac-compat-XXXXXX";
  int fd = mkstemp(path);
  assert(fd >= 0);
  close(fd);
  encode(path);
  FLAC__StreamMetadata info;
  assert(FLAC__metadata_get_streaminfo(path, &info));
  assert(info.data.stream_info.total_samples == FRAMES && info.data.stream_info.bits_per_sample == 24 &&
         info.data.stream_info.sample_rate == 48000);
  FLAC__Metadata_SimpleIterator *it = FLAC__metadata_simple_iterator_new();
  assert(it && FLAC__metadata_simple_iterator_init(it, path, true, false));
  while (FLAC__metadata_simple_iterator_get_block_type(it) != FLAC__METADATA_TYPE_SEEKTABLE) {
    assert(FLAC__metadata_simple_iterator_next(it));
  }
  FLAC__StreamMetadata *table = FLAC__metadata_simple_iterator_get_block(it);
  assert(table && table->data.seek_table.num_points == 1);
  assert(table->data.seek_table.points[0].sample_number == 4096);
  assert(table->data.seek_table.points[0].frame_samples == 4096);
  FLAC__metadata_object_delete(table);
  FLAC__metadata_simple_iterator_delete(it);

  FLAC__StreamDecoder *d = FLAC__stream_decoder_new();
  Reader reader = {.file = fopen(path, "rb")};
  assert(reader.file && d);
  assert(FLAC__stream_decoder_set_md5_checking(d, true));
  assert(FLAC__stream_decoder_set_metadata_respond_all(d));
  assert(FLAC__stream_decoder_init_stream(d, read_short, NULL, NULL, NULL, NULL, consume, metadata, failed, &reader)
         == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(FLAC__stream_decoder_process_until_end_of_metadata(d) && reader.metadata == 2 && !reader.writes);
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(reader.sample == FRAMES && reader.writes >= 3 && !reader.errors);
  assert(FLAC__stream_decoder_finish(d));
  fclose(reader.file);

  assert(FLAC__stream_decoder_init_file(d, path, consume, metadata, failed, &reader) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  reader.sample = 5600;
  assert(FLAC__stream_decoder_seek_absolute(d, reader.sample));
  assert(reader.sample > 5600);
  reader.sample = 97;
  assert(FLAC__stream_decoder_seek_absolute(d, reader.sample));
  assert(reader.sample > 97);
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(reader.sample == FRAMES && !reader.errors);
  assert(FLAC__stream_decoder_finish(d));
  FLAC__stream_decoder_delete(d);
  unlink(path);
  return 0;
}
