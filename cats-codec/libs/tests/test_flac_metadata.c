/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <FLAC/metadata.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void roundtrip(FLAC__StreamMetadata *object)
{
  object->is_last = true;
  uint8_t *raw = FLAC__metadata_object_get_raw(object);
  assert(raw);
  uint32_t length = object->length + 4;
  FLAC__StreamMetadata *parsed = FLAC__metadata_object_set_raw(raw, length);
  assert(parsed && FLAC__metadata_object_is_equal(parsed, object));
  FLAC__metadata_object_delete(parsed);
  assert(!FLAC__metadata_object_set_raw(raw, length - 1));
  FLAC__StreamMetadata *clone = FLAC__metadata_object_clone(object);
  assert(clone && FLAC__metadata_object_is_equal(clone, object));
  FLAC__metadata_object_delete(clone);
  free(raw);
  FLAC__metadata_object_delete(object);
}

static void comments(void)
{
  FLAC__StreamMetadata *tags = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
  assert(tags);
  uint8_t *exact = malloc(7);
  assert(exact);
  memcpy(exact, "TITLE=A", 7);
  assert(FLAC__metadata_object_vorbiscomment_append_comment(tags,
      (FLAC__StreamMetadata_VorbisComment_Entry){7, exact}, false));
  assert(!strcmp((const char *)tags->data.vorbis_comment.comments[0].entry, "TITLE=A"));
  FLAC__StreamMetadata_VorbisComment_Entry entry;
  assert(FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&entry, "Title", "猫"));
  assert(FLAC__metadata_object_vorbiscomment_append_comment(tags, entry, true));
  assert(FLAC__metadata_object_vorbiscomment_replace_comment(tags, entry, true, false));
  assert(tags->data.vorbis_comment.num_comments == 1);
  assert(FLAC__metadata_object_vorbiscomment_find_entry_from(tags, 0, "title") == 0);
  assert(FLAC__metadata_object_vorbiscomment_resize_comments(tags, 3));
  assert(tags->data.vorbis_comment.comments[2].entry[0] == 0);
  assert(FLAC__metadata_object_vorbiscomment_resize_comments(tags, 1));
  const uint8_t incomplete[] = {'A', '=', 0xc2};
  assert(!FLAC__format_vorbiscomment_entry_is_legal(incomplete, sizeof incomplete));
  roundtrip(tags);
}

static void seektable(void)
{
  FLAC__StreamMetadata *table = FLAC__metadata_object_new(FLAC__METADATA_TYPE_SEEKTABLE);
  assert(table);
  uint64_t points[] = {48, 12, 48};
  assert(FLAC__metadata_object_seektable_template_append_points(table, points, 3));
  assert(FLAC__metadata_object_seektable_template_append_placeholders(table, 1));
  assert(!FLAC__metadata_object_seektable_is_legal(table));
  assert(FLAC__metadata_object_seektable_template_sort(table, true));
  assert(FLAC__metadata_object_seektable_is_legal(table));
  assert(table->data.seek_table.num_points == 3);
  assert(table->data.seek_table.points[0].sample_number == 12);
  assert(table->data.seek_table.points[2].sample_number == UINT64_MAX);
  roundtrip(table);
}

static void cuesheet(void)
{
  FLAC__StreamMetadata *object = FLAC__metadata_object_new(FLAC__METADATA_TYPE_CUESHEET);
  assert(object);
  assert(FLAC__metadata_object_cuesheet_insert_blank_track(object, 0));
  assert(FLAC__metadata_object_cuesheet_insert_blank_track(object, 1));
  assert(FLAC__metadata_object_cuesheet_track_insert_blank_index(object, 0, 0));
  FLAC__StreamMetadata_CueSheet *cue = &object->data.cue_sheet;
  cue->lead_in = 88200;
  cue->is_cd = true;
  cue->tracks[0].number = 1;
  cue->tracks[0].indices[0].number = 1;
  cue->tracks[1].number = 170;
  cue->tracks[1].offset = 44100;
  assert(FLAC__metadata_object_cuesheet_is_legal(object, true, NULL));
  assert(FLAC__metadata_object_cuesheet_calculate_cddb_id(object) == 0x02000101);
  roundtrip(object);
}

static void picture(void)
{
  FLAC__StreamMetadata *image = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PICTURE);
  assert(image);
  uint8_t png[] = {137, 'P', 'N', 'G'};
  assert(FLAC__metadata_object_picture_set_mime_type(image, "image/png", true));
  assert(FLAC__metadata_object_picture_set_description(image, (uint8_t *)"表紙", true));
  assert(FLAC__metadata_object_picture_set_data(image, png, sizeof png, true));
  assert(FLAC__metadata_object_picture_is_legal(image, NULL));
  roundtrip(image);
}

int main(void)
{
  comments();
  seektable();
  cuesheet();
  picture();
  FLAC__StreamMetadata *stream = FLAC__metadata_object_new(FLAC__METADATA_TYPE_STREAMINFO);
  assert(stream);
  stream->data.stream_info.channels = 2;
  stream->data.stream_info.bits_per_sample = 24;
  stream->data.stream_info.sample_rate = 48000;
  roundtrip(stream);
  return 0;
}
