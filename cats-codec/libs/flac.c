/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libFLAC 14 ABI backed by the CATS native codec, in one translation unit:
 *   1. format constants and validation        (FLAC/format.h)
 *   2. metadata objects and block parsing     (FLAC/metadata.h, objects)
 *   3. stream decoder and encoder             (FLAC/stream_*.h)
 *   4. metadata file editing: levels 0, 1, 2  (FLAC/metadata.h, iterators)
 */
#include "FLAC/all.h"
#include "cats_flac.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <utime.h>
#include <sys/stat.h>
#include <sys/types.h>

/* Shared by the stream decoder and the metadata editing interface. */
void cats_flac_read_streaminfo(const uint8_t *data, FLAC__StreamMetadata_StreamInfo *info);
FLAC__Metadata_SimpleIteratorStatus cats_flac_parse_metadata(const uint8_t *body, FLAC__StreamMetadata *block);
void FLAC__metadata_object_delete_data(FLAC__StreamMetadata *object);
void *cats_flac_alloc_array(size_t count, size_t size);

/* Public constants describe bit widths, marker values and enum labels in
 * the FLAC format and the libFLAC ABI. */
FLAC_API const uint32_t FLAC__STREAM_SYNC = 0x664c6143;
FLAC_API const uint32_t FLAC__STREAM_SYNC_LEN = 32;
FLAC_API const uint32_t FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE_ORDER_LEN = 4;
FLAC_API const uint32_t FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE_PARAMETER_LEN = 4;
FLAC_API const uint32_t FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE2_PARAMETER_LEN = 5;
FLAC_API const uint32_t FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE_RAW_LEN = 5;
FLAC_API const uint32_t FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE_ESCAPE_PARAMETER = 15;
FLAC_API const uint32_t FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE2_ESCAPE_PARAMETER = 31;
FLAC_API const uint32_t FLAC__ENTROPY_CODING_METHOD_TYPE_LEN = 2;
FLAC_API const uint32_t FLAC__SUBFRAME_LPC_QLP_COEFF_PRECISION_LEN = 4;
FLAC_API const uint32_t FLAC__SUBFRAME_LPC_QLP_SHIFT_LEN = 5;
FLAC_API const uint32_t FLAC__SUBFRAME_ZERO_PAD_LEN = 1;
FLAC_API const uint32_t FLAC__SUBFRAME_TYPE_LEN = 6;
FLAC_API const uint32_t FLAC__SUBFRAME_WASTED_BITS_FLAG_LEN = 1;
FLAC_API const uint32_t FLAC__SUBFRAME_TYPE_CONSTANT_BYTE_ALIGNED_MASK = 0;
FLAC_API const uint32_t FLAC__SUBFRAME_TYPE_VERBATIM_BYTE_ALIGNED_MASK = 2;
FLAC_API const uint32_t FLAC__SUBFRAME_TYPE_FIXED_BYTE_ALIGNED_MASK = 16;
FLAC_API const uint32_t FLAC__SUBFRAME_TYPE_LPC_BYTE_ALIGNED_MASK = 64;
FLAC_API const uint32_t FLAC__FRAME_HEADER_SYNC = 0x3ffe;
FLAC_API const uint32_t FLAC__FRAME_HEADER_SYNC_LEN = 14;
FLAC_API const uint32_t FLAC__FRAME_HEADER_RESERVED_LEN = 1;
FLAC_API const uint32_t FLAC__FRAME_HEADER_BLOCKING_STRATEGY_LEN = 1;
FLAC_API const uint32_t FLAC__FRAME_HEADER_BLOCK_SIZE_LEN = 4;
FLAC_API const uint32_t FLAC__FRAME_HEADER_SAMPLE_RATE_LEN = 4;
FLAC_API const uint32_t FLAC__FRAME_HEADER_CHANNEL_ASSIGNMENT_LEN = 4;
FLAC_API const uint32_t FLAC__FRAME_HEADER_BITS_PER_SAMPLE_LEN = 3;
FLAC_API const uint32_t FLAC__FRAME_HEADER_ZERO_PAD_LEN = 1;
FLAC_API const uint32_t FLAC__FRAME_HEADER_CRC_LEN = 8;
FLAC_API const uint32_t FLAC__FRAME_FOOTER_CRC_LEN = 16;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_MIN_BLOCK_SIZE_LEN = 16;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_MAX_BLOCK_SIZE_LEN = 16;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_MIN_FRAME_SIZE_LEN = 24;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_MAX_FRAME_SIZE_LEN = 24;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_SAMPLE_RATE_LEN = 20;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_CHANNELS_LEN = 3;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_BITS_PER_SAMPLE_LEN = 5;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_TOTAL_SAMPLES_LEN = 36;
FLAC_API const uint32_t FLAC__STREAM_METADATA_STREAMINFO_MD5SUM_LEN = 128;
FLAC_API const uint32_t FLAC__STREAM_METADATA_APPLICATION_ID_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_SEEKPOINT_SAMPLE_NUMBER_LEN = 64;
FLAC_API const uint32_t FLAC__STREAM_METADATA_SEEKPOINT_STREAM_OFFSET_LEN = 64;
FLAC_API const uint32_t FLAC__STREAM_METADATA_SEEKPOINT_FRAME_SAMPLES_LEN = 16;
FLAC_API const uint32_t FLAC__STREAM_METADATA_VORBIS_COMMENT_ENTRY_LENGTH_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_VORBIS_COMMENT_NUM_COMMENTS_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_INDEX_OFFSET_LEN = 64;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_INDEX_NUMBER_LEN = 8;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_INDEX_RESERVED_LEN = 24;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_TRACK_OFFSET_LEN = 64;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_TRACK_NUMBER_LEN = 8;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_TRACK_ISRC_LEN = 96;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_TRACK_TYPE_LEN = 1;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_TRACK_PRE_EMPHASIS_LEN = 1;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_TRACK_RESERVED_LEN = 110;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_TRACK_NUM_INDICES_LEN = 8;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_MEDIA_CATALOG_NUMBER_LEN = 0x400;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_LEAD_IN_LEN = 64;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_IS_CD_LEN = 1;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_RESERVED_LEN = 0x817;
FLAC_API const uint32_t FLAC__STREAM_METADATA_CUESHEET_NUM_TRACKS_LEN = 8;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_TYPE_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_MIME_TYPE_LENGTH_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_DESCRIPTION_LENGTH_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_WIDTH_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_HEIGHT_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_DEPTH_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_COLORS_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_PICTURE_DATA_LENGTH_LEN = 32;
FLAC_API const uint32_t FLAC__STREAM_METADATA_IS_LAST_LEN = 1;
FLAC_API const uint32_t FLAC__STREAM_METADATA_TYPE_LEN = 7;
FLAC_API const uint32_t FLAC__STREAM_METADATA_LENGTH_LEN = 24;
FLAC_API const FLAC__byte FLAC__STREAM_SYNC_STRING[4] = {'f', 'L', 'a', 'C'};
FLAC_API const FLAC__uint64 FLAC__STREAM_METADATA_SEEKPOINT_PLACEHOLDER = UINT64_MAX;
FLAC_API const char *FLAC__VERSION_STRING = "1.5.0";
FLAC_API const char *FLAC__VENDOR_STRING = "cats-codec FLAC ABI 1.5.0";

FLAC_API const char *const FLAC__EntropyCodingMethodTypeString[] = {
  "PARTITIONED_RICE",
  "PARTITIONED_RICE2",
};

FLAC_API const char *const FLAC__SubframeTypeString[] = {
  "CONSTANT",
  "VERBATIM",
  "FIXED",
  "LPC",
};

FLAC_API const char *const FLAC__ChannelAssignmentString[] = {
  "INDEPENDENT",
  "LEFT_SIDE",
  "RIGHT_SIDE",
  "MID_SIDE",
};

FLAC_API const char *const FLAC__FrameNumberTypeString[] = {
  "FRAME_NUMBER_TYPE_FRAME_NUMBER",
  "FRAME_NUMBER_TYPE_SAMPLE_NUMBER",
};

FLAC_API const char *const FLAC__MetadataTypeString[] = {
  "STREAMINFO",
  "PADDING",
  "APPLICATION",
  "SEEKTABLE",
  "VORBIS_COMMENT",
  "CUESHEET",
  "PICTURE",
};

FLAC_API const char *const FLAC__StreamMetadata_Picture_TypeString[] = {
  "Other",
  "32x32 pixels 'file icon' (PNG only)",
  "Other file icon",
  "Cover (front)",
  "Cover (back)",
  "Leaflet page",
  "Media (e.g. label side of CD)",
  "Lead artist/lead performer/soloist",
  "Artist/performer",
  "Conductor",
  "Band/Orchestra",
  "Composer",
  "Lyricist/text writer",
  "Recording Location",
  "During recording",
  "During performance",
  "Movie/video screen capture",
  "A bright coloured fish",
  "Illustration",
  "Band/artist logotype",
  "Publisher/Studio logotype",
};

FLAC__bool FLAC__format_sample_rate_is_valid(uint32_t rate)
{
  return rate <= FLAC__MAX_SAMPLE_RATE;
}

FLAC__bool FLAC__format_blocksize_is_subset(uint32_t block, uint32_t rate)
{
  return block <= (rate <= 48000 ? 4608 : 16384);
}

FLAC__bool FLAC__format_sample_rate_is_subset(uint32_t rate)
{
  return rate < 65536 || (rate < 655360 && rate % 10 == 0);
}

FLAC__bool FLAC__format_seektable_is_legal(const FLAC__StreamMetadata_SeekTable *table)
{
  if (!table || (uint64_t)table->num_points * FLAC__STREAM_METADATA_SEEKPOINT_LENGTH >= (UINT32_C(1) << 24) ||
      (table->num_points && !table->points))
    return false;
  for (uint32_t i = 1; i < table->num_points; i++) {
    uint64_t sample = table->points[i].sample_number;
    if (sample != UINT64_MAX && sample <= table->points[i - 1].sample_number)
      return false;
  }
  return true;
}

static int compare_seekpoints(const void *left, const void *right)
{
  const FLAC__StreamMetadata_SeekPoint *a = left, *b = right;
  return (a->sample_number > b->sample_number) - (a->sample_number < b->sample_number);
}

uint32_t FLAC__format_seektable_sort(FLAC__StreamMetadata_SeekTable *table)
{
  if (!table || !table->num_points || !table->points) return 0;
  FLAC__StreamMetadata_SeekPoint *points = table->points;
  qsort(points, table->num_points, sizeof(*points), compare_seekpoints);
  uint32_t used = 0;
  for (uint32_t i = 0; i < table->num_points; i++) {
    if (!used || points[i].sample_number == UINT64_MAX || points[i].sample_number != points[used - 1].sample_number)
      points[used++] = points[i];
  }
  for (uint32_t i = used; i < table->num_points; i++)
    points[i] = (FLAC__StreamMetadata_SeekPoint){UINT64_MAX, 0, 0};
  return used;
}

static bool legal_tag_name(const uint8_t *name, size_t length)
{
  for (size_t i = 0; i < length; i++)
    if (name[i] < 0x20 || name[i] > 0x7d || name[i] == '=') return false;
  return true;
}

FLAC__bool FLAC__format_vorbiscomment_entry_name_is_legal(const char *name)
{
  return name && legal_tag_name((const uint8_t *)name, strlen(name));
}

static bool valid_utf8(const uint8_t *p, size_t length)
{
  while (length) {
    uint8_t head = *p++;
    length--;
    if (head < 128) continue;
    if (head < 0xc2 || head > 0xf4) return false;
    unsigned next = head < 0xe0 ? 1 : head < 0xf0 ? 2 : 3;
    if (length < next) return false;
    if ((head == 0xe0 && p[0] < 0xa0) || (head == 0xed && p[0] >= 0xa0) ||
        (head == 0xf0 && p[0] < 0x90) || (head == 0xf4 && p[0] >= 0x90)) return false;
    for (unsigned i = 0; i < next; i++)
      if ((p[i] & 0xc0) != 0x80) return false;
    p += next;
    length -= next;
  }
  return true;
}

FLAC__bool FLAC__format_vorbiscomment_entry_value_is_legal(const FLAC__byte *value, uint32_t length)
{
  if (!value) return length == 0;
  return valid_utf8(value, length == UINT32_MAX ? strlen((const char *)value) : length);
}

FLAC__bool FLAC__format_vorbiscomment_entry_is_legal(const FLAC__byte *entry, uint32_t length)
{
  if (!entry || !length) return false;
  const uint8_t *split = memchr(entry, '=', length);
  return split && legal_tag_name(entry, (size_t)(split - entry)) &&
         valid_utf8(split + 1, length - (size_t)(split + 1 - entry));
}

static bool format_error(const char **violation, const char *message)
{
  if (violation) *violation = message;
  return false;
}

FLAC__bool FLAC__format_cuesheet_is_legal(const FLAC__StreamMetadata_CueSheet *cue,
                                        FLAC__bool cd, const char **violation)
{
  if (!cue) return format_error(violation, "Missing cue sheet");
  if (cd && (cue->lead_in < 88200 || cue->lead_in % 588))
    return format_error(violation, "CD-DA lead-in must be at least two seconds and sector-aligned");
  if (!cue->num_tracks || !cue->tracks)
    return format_error(violation, "Missing lead-out track");
  if (cd && cue->tracks[cue->num_tracks - 1].number != 170)
    return format_error(violation, "CD-DA lead-out must use track number 170");
  for (uint32_t i = 0; i < cue->num_tracks; i++) {
    const FLAC__StreamMetadata_CueSheet_Track *track = cue->tracks + i;
    if (!track->number || (cd && track->number > 99 && track->number != 170))
      return format_error(violation, "Invalid cue sheet track number");
    if (cd && track->offset % 588)
      return format_error(violation, "CD-DA track offsets must be sector-aligned");
    if ((track->num_indices && !track->indices) ||
        (i + 1 < cue->num_tracks && (!track->num_indices || track->indices[0].number > 1)))
      return format_error(violation, "Cue sheet tracks must start with index 0 or 1");
    for (unsigned j = 0; j < track->num_indices; j++) {
      if ((cd && track->indices[j].offset % 588) ||
          (j && track->indices[j].number != track->indices[j - 1].number + 1))
        return format_error(violation, "Invalid cue sheet index offset or sequence");
    }
  }
  return true;
}

FLAC__bool FLAC__format_picture_is_legal(const FLAC__StreamMetadata_Picture *picture,
                                       const char **violation)
{
  if (!picture || !picture->mime_type || !picture->description)
    return format_error(violation, "Missing picture MIME type or description");
  for (const uint8_t *p = (const uint8_t *)picture->mime_type; *p; p++)
    if (*p < 0x20 || *p > 0x7e) return format_error(violation, "Picture MIME type must use printable ASCII");
  if (!valid_utf8(picture->description, strlen((const char *)picture->description)))
    return format_error(violation, "Picture description must use UTF-8");
  return true;
}

/* ======== metadata objects ======== */

enum {
  MAX_METADATA = 0xffffff,
  CUESHEET_BYTES = 396,
  TRACK_BYTES = 36,
  INDEX_BYTES = 12,
  PICTURE_HEADER = 32
};

typedef FLAC__StreamMetadata Metadata;
typedef FLAC__StreamMetadata_VorbisComment_Entry Comment;
typedef FLAC__StreamMetadata_SeekTable SeekTable;
typedef FLAC__StreamMetadata_SeekPoint SeekPoint;
typedef FLAC__StreamMetadata_CueSheet CueSheet;
typedef FLAC__StreamMetadata_CueSheet_Track Track;
typedef FLAC__StreamMetadata_CueSheet_Index TrackIndex;
typedef FLAC__StreamMetadata_Picture Picture;
typedef FLAC__Metadata_SimpleIteratorStatus ParseStatus;

void *cats_flac_alloc_array(size_t count, size_t size)
{
  if (size && count > SIZE_MAX / size) return NULL;
  return malloc(count && size ? count * size : 1);
}

static void *duplicate(const void *source, size_t bytes, bool terminate)
{
  if (!source && bytes) return NULL;
  if (!bytes && !terminate) return NULL;
  if (bytes > SIZE_MAX - terminate) return NULL;
  uint8_t *result = malloc(bytes + terminate);
  if (result) {
    if (bytes) memcpy(result, source, bytes);
    if (terminate) result[bytes] = 0;
  }
  return result;
}

static bool is_type(const Metadata *object, FLAC__MetadataType type)
{
  return object && object->type == type;
}

Metadata *FLAC__metadata_object_new(FLAC__MetadataType type)
{
  if ((unsigned)type > FLAC__MAX_METADATA_TYPE) return NULL;
  Metadata *object = calloc(1, sizeof(*object));
  if (!object) return NULL;
  object->type = type;
  switch (type) {
    case FLAC__METADATA_TYPE_STREAMINFO:
      object->length = FLAC__STREAM_METADATA_STREAMINFO_LENGTH;
      break;
    case FLAC__METADATA_TYPE_APPLICATION:
      object->length = 4;
      break;
    case FLAC__METADATA_TYPE_VORBIS_COMMENT: {
      Comment *vendor = &object->data.vorbis_comment.vendor_string;
      vendor->length = (uint32_t)strlen(FLAC__VENDOR_STRING);
      vendor->entry = duplicate(FLAC__VENDOR_STRING, vendor->length, true);
      if (!vendor->entry) { free(object); return NULL; }
      object->length = 8 + vendor->length;
      break;
    }
    case FLAC__METADATA_TYPE_CUESHEET:
      object->length = CUESHEET_BYTES;
      break;
    case FLAC__METADATA_TYPE_PICTURE:
      object->data.picture.mime_type = duplicate(NULL, 0, true);
      object->data.picture.description = duplicate(NULL, 0, true);
      if (!object->data.picture.mime_type || !object->data.picture.description) {
        FLAC__metadata_object_delete(object);
        return NULL;
      }
      object->length = PICTURE_HEADER;
      break;
    default:
      break;
  }
  return object;
}

void FLAC__metadata_object_delete_data(Metadata *object)
{
  if (!object) return;
  switch (object->type) {
    case FLAC__METADATA_TYPE_APPLICATION:
      free(object->data.application.data);
      break;
    case FLAC__METADATA_TYPE_SEEKTABLE:
      free(object->data.seek_table.points);
      break;
    case FLAC__METADATA_TYPE_VORBIS_COMMENT: {
      FLAC__StreamMetadata_VorbisComment *v = &object->data.vorbis_comment;
      free(v->vendor_string.entry);
      for (uint32_t i = 0; i < v->num_comments; i++) free(v->comments[i].entry);
      free(v->comments);
      break;
    }
    case FLAC__METADATA_TYPE_CUESHEET: {
      CueSheet *cue = &object->data.cue_sheet;
      for (uint32_t i = 0; i < cue->num_tracks; i++) free(cue->tracks[i].indices);
      free(cue->tracks);
      break;
    }
    case FLAC__METADATA_TYPE_PICTURE:
      free(object->data.picture.mime_type);
      free(object->data.picture.description);
      free(object->data.picture.data);
      break;
    default:
      if ((unsigned)object->type >= FLAC__METADATA_TYPE_UNDEFINED) free(object->data.unknown.data);
      break;
  }
  memset(&object->data, 0, sizeof(object->data));
}

void FLAC__metadata_object_delete(Metadata *object)
{
  FLAC__metadata_object_delete_data(object);
  free(object);
}

static uint32_t from_be(const uint8_t *p, unsigned bytes)
{
  uint32_t result = 0;
  while (bytes--) result = (result << 8) | *p++;
  return result;
}

static uint64_t be64(const uint8_t *p)
{
  return (uint64_t)from_be(p, 4) << 32 | from_be(p + 4, 4);
}

void cats_flac_read_streaminfo(const uint8_t *p, FLAC__StreamMetadata_StreamInfo *s)
{
  s->min_blocksize = from_be(p, 2);
  s->max_blocksize = from_be(p + 2, 2);
  s->min_framesize = from_be(p + 4, 3);
  s->max_framesize = from_be(p + 7, 3);
  uint64_t value = be64(p + 10);
  s->sample_rate = (uint32_t)(value >> 44);
  s->channels = ((value >> 41) & 7) + 1;
  s->bits_per_sample = ((value >> 36) & 31) + 1;
  s->total_samples = value & UINT64_C(0xfffffffff);
  memcpy(s->md5sum, p + 18, sizeof(s->md5sum));
}

typedef struct {
  const uint8_t *p;
  size_t remaining;
  ParseStatus status;
} Reader;

static const uint8_t *take(Reader *r, size_t bytes)
{
  if (r->status != FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) return NULL;
  if (bytes > r->remaining) {
    r->status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_BAD_METADATA;
    return NULL;
  }
  const uint8_t *p = r->p;
  r->p += bytes;
  r->remaining -= bytes;
  return p;
}

static uint32_t number(Reader *r, bool little)
{
  const uint8_t *p = take(r, 4);
  if (!p) return 0;
  if (little) return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0];
  return from_be(p, 4);
}

static void *read_copy(Reader *r, size_t bytes, bool terminate)
{
  const uint8_t *p = take(r, bytes);
  if (!p || (!bytes && !terminate)) return NULL;
  void *out = duplicate(p, bytes, terminate);
  if (!out) r->status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_MEMORY_ALLOCATION_ERROR;
  return out;
}

static void *read_array(Reader *r, uint32_t count, unsigned min_bytes, size_t size)
{
  if (r->status != FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK || !count) return NULL;
  if (count > r->remaining / min_bytes) {
    r->status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_BAD_METADATA;
    return NULL;
  }
  void *p = calloc(count, size);
  if (!p) r->status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_MEMORY_ALLOCATION_ERROR;
  return p;
}

static void read_seektable(Reader *r, SeekTable *seek)
{
  if (r->remaining % FLAC__STREAM_METADATA_SEEKPOINT_LENGTH) {
    r->status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_BAD_METADATA;
    return;
  }
  uint32_t count = (uint32_t)(r->remaining / FLAC__STREAM_METADATA_SEEKPOINT_LENGTH);
  seek->points = read_array(r, count, FLAC__STREAM_METADATA_SEEKPOINT_LENGTH, sizeof(*seek->points));
  if (!seek->points) return;
  seek->num_points = count;
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t *p = take(r, FLAC__STREAM_METADATA_SEEKPOINT_LENGTH);
    seek->points[i] = (SeekPoint){be64(p), be64(p + 8), from_be(p + 16, 2)};
  }
}

static void read_comment(Reader *r, Comment *comment)
{
  comment->length = number(r, true);
  comment->entry = read_copy(r, comment->length, true);
}

static void read_comments(Reader *r, FLAC__StreamMetadata_VorbisComment *v)
{
  read_comment(r, &v->vendor_string);
  uint32_t count = number(r, true);
  v->comments = read_array(r, count, 4, sizeof(*v->comments));
  if (!v->comments) return;
  v->num_comments = count;
  for (uint32_t i = 0; i < count && r->status == FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK; i++)
    read_comment(r, &v->comments[i]);
}

static void read_cuesheet(Reader *r, CueSheet *cue)
{
  const uint8_t *p = take(r, CUESHEET_BYTES);
  if (!p) return;
  memcpy(cue->media_catalog_number, p, 128);
  cue->lead_in = be64(p + 128);
  cue->is_cd = (p[136] & 128) != 0;
  unsigned count = p[395];
  cue->tracks = read_array(r, count, TRACK_BYTES, sizeof(*cue->tracks));
  if (!cue->tracks) return;
  cue->num_tracks = count;
  for (uint32_t i = 0; i < count; i++) {
    Track *track = cue->tracks + i;
    p = take(r, TRACK_BYTES);
    if (!p) return;
    track->offset = be64(p);
    track->number = p[8];
    memcpy(track->isrc, p + 9, 12);
    track->type = p[21] >> 7;
    track->pre_emphasis = (p[21] >> 6) & 1;
    unsigned indices = p[35];
    track->indices = read_array(r, indices, INDEX_BYTES, sizeof(*track->indices));
    if (r->status != FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) return;
    track->num_indices = (uint8_t)indices;
    for (unsigned j = 0; j < indices; j++) {
      p = take(r, INDEX_BYTES);
      track->indices[j] = (TrackIndex){be64(p), p[8]};
    }
  }
}

static void read_picture(Reader *r, Picture *picture)
{
  picture->type = (FLAC__StreamMetadata_Picture_Type)number(r, false);
  uint32_t mime = number(r, false);
  picture->mime_type = read_copy(r, mime, true);
  uint32_t description = number(r, false);
  picture->description = read_copy(r, description, true);
  picture->width = number(r, false);
  picture->height = number(r, false);
  picture->depth = number(r, false);
  picture->colors = number(r, false);
  picture->data_length = number(r, false);
  picture->data = read_copy(r, picture->data_length, false);
}

ParseStatus cats_flac_parse_metadata(const uint8_t *body, Metadata *block)
{
  if (!body || !block || block->length > MAX_METADATA || (unsigned)block->type > FLAC__MAX_METADATA_TYPE)
    return FLAC__METADATA_SIMPLE_ITERATOR_STATUS_BAD_METADATA;
  Metadata parsed = {.type = block->type, .is_last = block->is_last, .length = block->length};
  Reader r = {body, block->length, FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK};
  switch (parsed.type) {
    case FLAC__METADATA_TYPE_STREAMINFO: {
      const uint8_t *p = take(&r, FLAC__STREAM_METADATA_STREAMINFO_LENGTH);
      if (p) cats_flac_read_streaminfo(p, &parsed.data.stream_info);
      break;
    }
    case FLAC__METADATA_TYPE_PADDING:
      take(&r, r.remaining);
      break;
    case FLAC__METADATA_TYPE_APPLICATION: {
      const uint8_t *p = take(&r, 4);
      if (p) {
        memcpy(parsed.data.application.id, p, 4);
        parsed.data.application.data = read_copy(&r, r.remaining, false);
      }
      break;
    }
    case FLAC__METADATA_TYPE_SEEKTABLE:
      read_seektable(&r, &parsed.data.seek_table);
      break;
    case FLAC__METADATA_TYPE_VORBIS_COMMENT:
      read_comments(&r, &parsed.data.vorbis_comment);
      /* Files in the wild pad the comment payload after the fields. */
      take(&r, r.remaining);
      break;
    case FLAC__METADATA_TYPE_CUESHEET:
      read_cuesheet(&r, &parsed.data.cue_sheet);
      break;
    case FLAC__METADATA_TYPE_PICTURE:
      read_picture(&r, &parsed.data.picture);
      break;
    default:
      parsed.data.unknown.data = read_copy(&r, r.remaining, false);
      break;
  }
  if (r.status == FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK && r.remaining)
    r.status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_BAD_METADATA;
  if (r.status != FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) {
    FLAC__metadata_object_delete_data(&parsed);
  } else {
    FLAC__metadata_object_delete_data(block);
    *block = parsed;
  }
  return r.status;
}

Metadata *FLAC__metadata_object_set_raw(FLAC__byte *buffer, uint32_t length)
{
  if (!buffer || length < 4 || from_be(buffer + 1, 3) != length - 4 || (buffer[0] & 127) == 127)
    return NULL;
  Metadata *object = calloc(1, sizeof(*object));
  if (!object) return NULL;
  object->is_last = (buffer[0] & 128) != 0;
  object->type = (FLAC__MetadataType)(buffer[0] & 127);
  object->length = length - 4;
  if (cats_flac_parse_metadata(buffer + 4, object) != FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) {
    FLAC__metadata_object_delete(object);
    return NULL;
  }
  return object;
}

static bool resize_plain(void **array, uint32_t old_count, uint32_t count, size_t size)
{
  if (!count) {
    free(*array);
    *array = NULL;
  } else if (count > old_count) {
    if (count > SIZE_MAX / size) return false;
    void *grown = realloc(*array, (size_t)count * size);
    if (!grown) return false;
    memset((uint8_t *)grown + (size_t)old_count * size, 0, (size_t)(count - old_count) * size);
    *array = grown;
  }
  return true;
}

static bool replace_data(uint8_t **dest, uint8_t *data, size_t bytes, bool copy)
{
  if (!data && bytes) return false;
  uint8_t *next = copy ? duplicate(data, bytes, false) : data;
  if (bytes && !next) return false;
  if (*dest != next) {
    free(*dest);
    *dest = next;
  }
  return true;
}

FLAC__bool FLAC__metadata_object_application_set_data(Metadata *object, FLAC__byte *data,
                                                      uint32_t length, FLAC__bool copy)
{
  if (!is_type(object, FLAC__METADATA_TYPE_APPLICATION) || length > MAX_METADATA - 4 ||
      !replace_data(&object->data.application.data, data, length, copy)) return false;
  object->length = 4 + length;
  return true;
}

FLAC__bool FLAC__metadata_object_seektable_resize_points(Metadata *object, uint32_t count)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE) || count > MAX_METADATA / FLAC__STREAM_METADATA_SEEKPOINT_LENGTH)
    return false;
  SeekTable *seek = &object->data.seek_table;
  void *p = seek->points;
  if (!resize_plain(&p, seek->num_points, count, sizeof(*seek->points))) return false;
  seek->points = p;
  for (uint32_t i = seek->num_points; i < count; i++) seek->points[i] = (SeekPoint){UINT64_MAX, 0, 0};
  seek->num_points = count;
  object->length = count * FLAC__STREAM_METADATA_SEEKPOINT_LENGTH;
  return true;
}

void FLAC__metadata_object_seektable_set_point(Metadata *object, uint32_t index, SeekPoint point)
{
  if (is_type(object, FLAC__METADATA_TYPE_SEEKTABLE) && index < object->data.seek_table.num_points)
    object->data.seek_table.points[index] = point;
}

FLAC__bool FLAC__metadata_object_seektable_insert_point(Metadata *object, uint32_t index, SeekPoint point)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE)) return false;
  SeekTable *seek = &object->data.seek_table;
  uint32_t old = seek->num_points;
  if (index > old || old == UINT32_MAX || !FLAC__metadata_object_seektable_resize_points(object, old + 1)) return false;
  memmove(seek->points + index + 1, seek->points + index, (size_t)(old - index) * sizeof(*seek->points));
  seek->points[index] = point;
  return true;
}

FLAC__bool FLAC__metadata_object_seektable_delete_point(Metadata *object, uint32_t index)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE)) return false;
  SeekTable *seek = &object->data.seek_table;
  if (index >= seek->num_points) return false;
  memmove(seek->points + index, seek->points + index + 1,
          (size_t)(seek->num_points - index - 1) * sizeof(*seek->points));
  return FLAC__metadata_object_seektable_resize_points(object, seek->num_points - 1);
}

FLAC__bool FLAC__metadata_object_seektable_is_legal(const Metadata *object)
{
  return is_type(object, FLAC__METADATA_TYPE_SEEKTABLE) && FLAC__format_seektable_is_legal(&object->data.seek_table);
}

FLAC__bool FLAC__metadata_object_seektable_template_append_placeholders(Metadata *object, uint32_t count)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE)) return false;
  uint32_t old = object->data.seek_table.num_points;
  return count <= UINT32_MAX - old && FLAC__metadata_object_seektable_resize_points(object, old + count);
}

FLAC__bool FLAC__metadata_object_seektable_template_append_point(Metadata *object, uint64_t sample)
{
  return is_type(object, FLAC__METADATA_TYPE_SEEKTABLE) && FLAC__metadata_object_seektable_insert_point(
      object, object->data.seek_table.num_points, (SeekPoint){sample, 0, 0});
}

FLAC__bool FLAC__metadata_object_seektable_template_append_points(Metadata *object, uint64_t samples[], uint32_t count)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE) || (count && !samples)) return false;
  uint32_t start = object->data.seek_table.num_points;
  if (!FLAC__metadata_object_seektable_template_append_placeholders(object, count)) return false;
  for (uint32_t i = 0; i < count; i++) object->data.seek_table.points[start + i].sample_number = samples[i];
  return true;
}

FLAC__bool FLAC__metadata_object_seektable_template_append_spaced_points(Metadata *object, uint32_t count, uint64_t samples)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE)) return false;
  if (!count || !samples) return true;
  uint32_t start = object->data.seek_table.num_points;
  if (!FLAC__metadata_object_seektable_template_append_placeholders(object, count)) return false;
  for (uint32_t i = 0; i < count; i++)
    object->data.seek_table.points[start + i].sample_number = samples < UINT64_MAX / count ? samples * i / count : samples / count * i;
  return true;
}

FLAC__bool FLAC__metadata_object_seektable_template_append_spaced_points_by_samples(Metadata *object, uint32_t interval, uint64_t samples)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE)) return false;
  if (!interval || !samples) return true;
  uint64_t count = 1 + (samples - 1) / interval;
  uint64_t step = interval;
  if (count > 32768) { count = 32768; step = samples / count; }
  uint32_t start = object->data.seek_table.num_points;
  if (!FLAC__metadata_object_seektable_template_append_placeholders(object, (uint32_t)count)) return false;
  for (uint32_t i = 0; i < count; i++) object->data.seek_table.points[start + i].sample_number = i * step;
  return true;
}

FLAC__bool FLAC__metadata_object_seektable_template_sort(Metadata *object, FLAC__bool compact)
{
  if (!is_type(object, FLAC__METADATA_TYPE_SEEKTABLE)) return false;
  uint32_t count = FLAC__format_seektable_sort(&object->data.seek_table);
  return !compact || FLAC__metadata_object_seektable_resize_points(object, count);
}

static uint64_t comments_length(const FLAC__StreamMetadata_VorbisComment *v)
{
  uint64_t length = 8u + (uint64_t)v->vendor_string.length + 4u * (uint64_t)v->num_comments;
  for (uint32_t i = 0; i < v->num_comments; i++) length += v->comments[i].length;
  return length;
}

static bool prepare_comment(Comment source, bool copy, Comment *out)
{
  if (!source.entry) {
    if (source.length) return false;
    *out = source;
    return true;
  }
  uint8_t *p = copy ? duplicate(source.entry, source.length, true) :
                     realloc(source.entry, (size_t)source.length + 1);
  if (!p) return false;
  p[source.length] = 0;
  *out = (Comment){source.length, p};
  return true;
}

static bool comment_set(Metadata *object, Comment *target, Comment source, bool copy)
{
  uint64_t length = comments_length(&object->data.vorbis_comment) - target->length + source.length;
  if (length > MAX_METADATA) return false;
  bool shared = target->entry == source.entry;
  Comment next;
  if (!prepare_comment(source, copy, &next)) return false;
  if (copy || !shared) free(target->entry);
  *target = next;
  object->length = (uint32_t)length;
  return true;
}

FLAC__bool FLAC__metadata_object_vorbiscomment_set_vendor_string(Metadata *object, Comment entry, FLAC__bool copy)
{
  return is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) &&
         FLAC__format_vorbiscomment_entry_value_is_legal(entry.entry, entry.length) &&
         comment_set(object, &object->data.vorbis_comment.vendor_string, entry, copy);
}

FLAC__bool FLAC__metadata_object_vorbiscomment_resize_comments(Metadata *object, uint32_t count)
{
  if (!is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) || count > MAX_METADATA / 4) return false;
  FLAC__StreamMetadata_VorbisComment *v = &object->data.vorbis_comment;
  uint32_t old = v->num_comments;
  if (count > old) {
    if (comments_length(v) + (uint64_t)(count - old) * 4 > MAX_METADATA) return false;
    Comment *grown = calloc(count, sizeof(*grown));
    if (!grown) return false;
    if (old) memcpy(grown, v->comments, (size_t)old * sizeof(*grown));
    for (uint32_t i = old; i < count; i++) {
      grown[i].entry = duplicate(NULL, 0, true);
      if (!grown[i].entry) {
        while (i > old) free(grown[--i].entry);
        free(grown);
        return false;
      }
    }
    free(v->comments);
    v->comments = grown;
  } else {
    for (uint32_t i = count; i < old; i++) free(v->comments[i].entry);
    if (!count) { free(v->comments); v->comments = NULL; }
  }
  v->num_comments = count;
  object->length = (uint32_t)comments_length(v);
  return true;
}

FLAC__bool FLAC__metadata_object_vorbiscomment_set_comment(Metadata *object, uint32_t index, Comment entry, FLAC__bool copy)
{
  return is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) && index < object->data.vorbis_comment.num_comments &&
         FLAC__format_vorbiscomment_entry_is_legal(entry.entry, entry.length) &&
         comment_set(object, object->data.vorbis_comment.comments + index, entry, copy);
}

FLAC__bool FLAC__metadata_object_vorbiscomment_insert_comment(Metadata *object, uint32_t index, Comment entry, FLAC__bool copy)
{
  if (!is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) ||
      !FLAC__format_vorbiscomment_entry_is_legal(entry.entry, entry.length)) return false;
  FLAC__StreamMetadata_VorbisComment *v = &object->data.vorbis_comment;
  uint32_t old = v->num_comments;
  uint64_t length = comments_length(v) + 4 + entry.length;
  if (index > old || old == UINT32_MAX || length > MAX_METADATA) return false;
  Comment *grown = cats_flac_alloc_array((size_t)old + 1, sizeof(*grown));
  if (!grown) return false;
  if (!prepare_comment(entry, copy, grown + index)) { free(grown); return false; }
  if (index) memcpy(grown, v->comments, (size_t)index * sizeof(*grown));
  if (index < old)
    memcpy(grown + index + 1, v->comments + index, (size_t)(old - index) * sizeof(*grown));
  free(v->comments);
  v->comments = grown;
  v->num_comments = old + 1;
  object->length = (uint32_t)length;
  return true;
}

FLAC__bool FLAC__metadata_object_vorbiscomment_append_comment(Metadata *object, Comment entry, FLAC__bool copy)
{
  return is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) &&
         FLAC__metadata_object_vorbiscomment_insert_comment(object, object->data.vorbis_comment.num_comments, entry, copy);
}

static uint8_t fold_ascii(uint8_t c)
{
  return c >= 'A' && c <= 'Z' ? (uint8_t)(c + ('a' - 'A')) : c;
}

FLAC__bool FLAC__metadata_object_vorbiscomment_entry_matches(Comment entry, const char *name, uint32_t length)
{
  if (!entry.entry || !name || length >= entry.length || entry.entry[length] != '=') return false;
  for (uint32_t i = 0; i < length; i++)
    if (entry.entry[i] == '=' || fold_ascii(entry.entry[i]) != fold_ascii((uint8_t)name[i])) return false;
  return true;
}

static int first_comment(const Metadata *object, uint32_t start, const char *name, uint32_t length)
{
  const FLAC__StreamMetadata_VorbisComment *v = &object->data.vorbis_comment;
  for (uint32_t i = start; i < v->num_comments; i++)
    if (FLAC__metadata_object_vorbiscomment_entry_matches(v->comments[i], name, length)) return (int)i;
  return -1;
}

int FLAC__metadata_object_vorbiscomment_find_entry_from(const Metadata *object, uint32_t offset, const char *name)
{
  return is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) && name ?
         first_comment(object, offset, name, (uint32_t)strlen(name)) : -1;
}

FLAC__bool FLAC__metadata_object_vorbiscomment_delete_comment(Metadata *object, uint32_t index)
{
  if (!is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT)) return false;
  FLAC__StreamMetadata_VorbisComment *v = &object->data.vorbis_comment;
  if (index >= v->num_comments) return false;
  free(v->comments[index].entry);
  v->num_comments--;
  memmove(v->comments + index, v->comments + index + 1, (size_t)(v->num_comments - index) * sizeof(*v->comments));
  if (!v->num_comments) { free(v->comments); v->comments = NULL; }
  object->length = (uint32_t)comments_length(v);
  return true;
}

static int remove_comments(Metadata *object, uint32_t start, const char *name, uint32_t length)
{
  FLAC__StreamMetadata_VorbisComment *v = &object->data.vorbis_comment;
  uint32_t end = v->num_comments, dest = start;
  for (uint32_t i = start; i < end; i++) {
    if (FLAC__metadata_object_vorbiscomment_entry_matches(v->comments[i], name, length))
      free(v->comments[i].entry);
    else
      v->comments[dest++] = v->comments[i];
  }
  v->num_comments = dest;
  if (!dest) { free(v->comments); v->comments = NULL; }
  object->length = (uint32_t)comments_length(v);
  return (int)(end - dest);
}

FLAC__bool FLAC__metadata_object_vorbiscomment_replace_comment(Metadata *object, Comment entry, FLAC__bool all, FLAC__bool copy)
{
  if (!is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) ||
      !FLAC__format_vorbiscomment_entry_is_legal(entry.entry, entry.length)) return false;
  uint32_t length = (uint32_t)((uint8_t *)memchr(entry.entry, '=', entry.length) - entry.entry);
  int first = first_comment(object, 0, (const char *)entry.entry, length);
  if (first < 0) return FLAC__metadata_object_vorbiscomment_append_comment(object, entry, copy);
  Comment *current = object->data.vorbis_comment.comments + first;
  if (!comment_set(object, current, entry, copy)) return false;
  if (all) remove_comments(object, (uint32_t)first + 1, (const char *)current->entry, length);
  return true;
}

int FLAC__metadata_object_vorbiscomment_remove_entry_matching(Metadata *object, const char *name)
{
  int index = FLAC__metadata_object_vorbiscomment_find_entry_from(object, 0, name);
  return index < 0 ? 0 : FLAC__metadata_object_vorbiscomment_delete_comment(object, (uint32_t)index) ? 1 : -1;
}

int FLAC__metadata_object_vorbiscomment_remove_entries_matching(Metadata *object, const char *name)
{
  if (!is_type(object, FLAC__METADATA_TYPE_VORBIS_COMMENT) || !name) return 0;
  return remove_comments(object, 0, name, (uint32_t)strlen(name));
}

FLAC__bool FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(Comment *entry,
                                                                          const char *name, const char *value)
{
  if (!entry || !FLAC__format_vorbiscomment_entry_name_is_legal(name) || !value ||
      !FLAC__format_vorbiscomment_entry_value_is_legal((const uint8_t *)value, UINT32_MAX)) return false;
  size_t a = strlen(name), b = strlen(value);
  if (a >= MAX_METADATA || b > MAX_METADATA - 1 - a) return false;
  uint8_t *text = malloc(a + b + 2);
  if (!text) return false;
  memcpy(text, name, a);
  text[a] = '=';
  memcpy(text + a + 1, value, b + 1);
  *entry = (Comment){(uint32_t)(a + b + 1), text};
  return true;
}

FLAC__bool FLAC__metadata_object_vorbiscomment_entry_to_name_value_pair(Comment entry, char **name, char **value)
{
  if (!name || !value || !entry.entry) return false;
  const uint8_t *eq = memchr(entry.entry, '=', entry.length);
  if (!eq) return false;
  size_t prefix = (size_t)(eq - entry.entry);
  char *a = duplicate(entry.entry, prefix, true);
  char *b = duplicate(eq + 1, entry.length - prefix - 1, true);
  if (!a || !b) { free(a); free(b); return false; }
  *name = a;
  *value = b;
  return true;
}

static void cue_length(Metadata *object)
{
  CueSheet *cue = &object->data.cue_sheet;
  uint32_t length = CUESHEET_BYTES + cue->num_tracks * TRACK_BYTES;
  for (uint32_t i = 0; i < cue->num_tracks; i++) length += cue->tracks[i].num_indices * INDEX_BYTES;
  object->length = length;
}

static bool prepare_track(const Track *source, bool copy, Track *out)
{
  if (!source || (source->num_indices && !source->indices)) return false;
  *out = *source;
  if (copy && source->num_indices) {
    out->indices = duplicate(source->indices, source->num_indices * sizeof(*source->indices), false);
    if (!out->indices) return false;
  }
  if (!source->num_indices) out->indices = NULL;
  return true;
}

Track *FLAC__metadata_object_cuesheet_track_new(void)
{
  return calloc(1, sizeof(Track));
}

Track *FLAC__metadata_object_cuesheet_track_clone(const Track *source)
{
  Track *track = FLAC__metadata_object_cuesheet_track_new();
  if (!track) return NULL;
  if (!prepare_track(source, true, track)) { free(track); return NULL; }
  return track;
}

void FLAC__metadata_object_cuesheet_track_delete(Track *track)
{
  if (track) { free(track->indices); free(track); }
}

static Track *cue_track(Metadata *object, uint32_t i)
{
  return is_type(object, FLAC__METADATA_TYPE_CUESHEET) && i < object->data.cue_sheet.num_tracks ?
         object->data.cue_sheet.tracks + i : NULL;
}

FLAC__bool FLAC__metadata_object_cuesheet_track_resize_indices(Metadata *object, uint32_t track_num, uint32_t count)
{
  Track *track = cue_track(object, track_num);
  if (!track || count > UINT8_MAX) return false;
  void *indices = track->indices;
  if (!resize_plain(&indices, track->num_indices, count, sizeof(*track->indices))) return false;
  track->indices = indices;
  track->num_indices = (uint8_t)count;
  cue_length(object);
  return true;
}

FLAC__bool FLAC__metadata_object_cuesheet_track_insert_index(Metadata *object, uint32_t track_num,
                                                              uint32_t at, TrackIndex index)
{
  Track *track = cue_track(object, track_num);
  if (!track) return false;
  unsigned old = track->num_indices;
  if (at > old || !FLAC__metadata_object_cuesheet_track_resize_indices(object, track_num, old + 1)) return false;
  memmove(track->indices + at + 1, track->indices + at, (old - at) * sizeof(*track->indices));
  track->indices[at] = index;
  return true;
}

FLAC__bool FLAC__metadata_object_cuesheet_track_insert_blank_index(Metadata *object, uint32_t track_num, uint32_t at)
{
  return FLAC__metadata_object_cuesheet_track_insert_index(object, track_num, at, (TrackIndex){0, 0});
}

FLAC__bool FLAC__metadata_object_cuesheet_track_delete_index(Metadata *object, uint32_t track_num, uint32_t at)
{
  Track *track = cue_track(object, track_num);
  if (!track || at >= track->num_indices) return false;
  memmove(track->indices + at, track->indices + at + 1, (track->num_indices - at - 1) * sizeof(*track->indices));
  return FLAC__metadata_object_cuesheet_track_resize_indices(object, track_num, track->num_indices - 1);
}

FLAC__bool FLAC__metadata_object_cuesheet_resize_tracks(Metadata *object, uint32_t count)
{
  if (!is_type(object, FLAC__METADATA_TYPE_CUESHEET) || count > UINT8_MAX) return false;
  CueSheet *cue = &object->data.cue_sheet;
  for (uint32_t i = count; i < cue->num_tracks; i++) free(cue->tracks[i].indices);
  void *tracks = cue->tracks;
  if (!resize_plain(&tracks, cue->num_tracks, count, sizeof(*cue->tracks))) return false;
  cue->tracks = tracks;
  cue->num_tracks = count;
  cue_length(object);
  return true;
}

FLAC__bool FLAC__metadata_object_cuesheet_set_track(Metadata *object, uint32_t at, Track *track, FLAC__bool copy)
{
  Track *target = cue_track(object, at), next;
  if (!target || !prepare_track(track, copy, &next)) return false;
  if (target->indices != next.indices) free(target->indices);
  *target = next;
  cue_length(object);
  return true;
}

FLAC__bool FLAC__metadata_object_cuesheet_insert_track(Metadata *object, uint32_t at, Track *track, FLAC__bool copy)
{
  if (!is_type(object, FLAC__METADATA_TYPE_CUESHEET)) return false;
  CueSheet *cue = &object->data.cue_sheet;
  uint32_t old = cue->num_tracks;
  Track next;
  if (at > old || old == UINT8_MAX || !prepare_track(track, copy, &next)) return false;
  if (!FLAC__metadata_object_cuesheet_resize_tracks(object, old + 1)) {
    if (copy) free(next.indices);
    return false;
  }
  memmove(cue->tracks + at + 1, cue->tracks + at, (size_t)(old - at) * sizeof(*cue->tracks));
  cue->tracks[at] = next;
  cue_length(object);
  return true;
}

FLAC__bool FLAC__metadata_object_cuesheet_insert_blank_track(Metadata *object, uint32_t at)
{
  Track track = {0};
  return FLAC__metadata_object_cuesheet_insert_track(object, at, &track, false);
}

FLAC__bool FLAC__metadata_object_cuesheet_delete_track(Metadata *object, uint32_t at)
{
  Track *track = cue_track(object, at);
  if (!track) return false;
  uint32_t count = object->data.cue_sheet.num_tracks;
  free(track->indices);
  memmove(track, track + 1, (size_t)(count - at - 1) * sizeof(*track));
  object->data.cue_sheet.tracks[count - 1].indices = NULL;
  return FLAC__metadata_object_cuesheet_resize_tracks(object, count - 1);
}

FLAC__bool FLAC__metadata_object_cuesheet_is_legal(const Metadata *object, FLAC__bool cd, const char **violation)
{
  return is_type(object, FLAC__METADATA_TYPE_CUESHEET) &&
         FLAC__format_cuesheet_is_legal(&object->data.cue_sheet, cd, violation);
}

static uint32_t cue_track_seconds(const CueSheet *cue, const Track *track)
{
  for (unsigned i = 0; i < track->num_indices && i < 2; i++)
    if (track->indices[i].number == 1)
      return (uint32_t)((cue->lead_in + track->offset + track->indices[i].offset) / 44100);
  return 0;
}

uint32_t FLAC__metadata_object_cuesheet_calculate_cddb_id(const Metadata *object)
{
  if (!is_type(object, FLAC__METADATA_TYPE_CUESHEET)) return 0;
  const CueSheet *cue = &object->data.cue_sheet;
  if (cue->num_tracks < 2 || !cue->tracks) return 0;
  uint32_t sum = 0, tracks = cue->num_tracks - 1;
  for (uint32_t i = 0; i < tracks; i++) {
    uint32_t seconds = cue_track_seconds(cue, cue->tracks + i);
    for (; seconds; seconds /= 10) sum += seconds % 10;
  }
  uint32_t end = (uint32_t)((cue->lead_in + cue->tracks[tracks].offset) / 44100);
  uint32_t duration = end - cue_track_seconds(cue, cue->tracks);
  return (sum % 255) << 24 | duration << 8 | tracks;
}

static size_t picture_length(const Picture *picture)
{
  size_t mime = picture->mime_type ? strlen(picture->mime_type) : 0;
  size_t description = picture->description ? strlen((const char *)picture->description) : 0;
  return PICTURE_HEADER + mime + description + picture->data_length;
}

FLAC__bool FLAC__metadata_object_picture_set_mime_type(Metadata *object, char *mime, FLAC__bool copy)
{
  if (!is_type(object, FLAC__METADATA_TYPE_PICTURE) || !mime) return false;
  Picture *picture = &object->data.picture;
  size_t old = picture->mime_type ? strlen(picture->mime_type) : 0, length = strlen(mime);
  if (length > MAX_METADATA || picture_length(picture) - old + length > MAX_METADATA) return false;
  uint8_t *ptr = (uint8_t *)picture->mime_type;
  if (!replace_data(&ptr, (uint8_t *)mime, length + 1, copy)) return false;
  picture->mime_type = (char *)ptr;
  object->length = (uint32_t)picture_length(picture);
  return true;
}

FLAC__bool FLAC__metadata_object_picture_set_description(Metadata *object, FLAC__byte *description, FLAC__bool copy)
{
  if (!is_type(object, FLAC__METADATA_TYPE_PICTURE) || !description) return false;
  Picture *picture = &object->data.picture;
  size_t old = picture->description ? strlen((const char *)picture->description) : 0;
  size_t length = strlen((const char *)description);
  if (length > MAX_METADATA || picture_length(picture) - old + length > MAX_METADATA ||
      !replace_data(&picture->description, description, length + 1, copy)) return false;
  object->length = (uint32_t)picture_length(picture);
  return true;
}

FLAC__bool FLAC__metadata_object_picture_set_data(Metadata *object, FLAC__byte *data, uint32_t length, FLAC__bool copy)
{
  if (!is_type(object, FLAC__METADATA_TYPE_PICTURE)) return false;
  Picture *picture = &object->data.picture;
  if (length > MAX_METADATA || picture_length(picture) - picture->data_length + length > MAX_METADATA ||
      !replace_data(&picture->data, data, length, copy)) return false;
  picture->data_length = length;
  object->length = (uint32_t)picture_length(picture);
  return true;
}

FLAC__bool FLAC__metadata_object_picture_is_legal(const Metadata *object, const char **violation)
{
  return is_type(object, FLAC__METADATA_TYPE_PICTURE) && FLAC__format_picture_is_legal(&object->data.picture, violation);
}

Metadata *FLAC__metadata_object_clone(const Metadata *object)
{
  if (!object || (unsigned)object->type > FLAC__MAX_METADATA_TYPE) return NULL;
  if (object->type == FLAC__METADATA_TYPE_STREAMINFO || object->type == FLAC__METADATA_TYPE_PADDING) {
    Metadata *out = malloc(sizeof(*out));
    if (out) *out = *object;
    return out;
  }
  uint8_t *bytes = FLAC__metadata_object_get_raw(object);
  if (!bytes) return NULL;
  Metadata *out = FLAC__metadata_object_set_raw(bytes, object->length + 4);
  free(bytes);
  return out;
}

FLAC__bool FLAC__metadata_object_is_equal(const Metadata *a, const Metadata *b)
{
  if (a == b) return true;
  if (!a || !b || a->type != b->type || a->length != b->length || a->is_last != b->is_last)
    return false;
  if (a->type == FLAC__METADATA_TYPE_PADDING) return true;
  if (a->type == FLAC__METADATA_TYPE_STREAMINFO) {
    const FLAC__StreamMetadata_StreamInfo *x = &a->data.stream_info, *y = &b->data.stream_info;
    return x->min_blocksize == y->min_blocksize && x->max_blocksize == y->max_blocksize &&
           x->min_framesize == y->min_framesize && x->max_framesize == y->max_framesize &&
           x->sample_rate == y->sample_rate && x->channels == y->channels &&
           x->bits_per_sample == y->bits_per_sample && x->total_samples == y->total_samples &&
           !memcmp(x->md5sum, y->md5sum, sizeof(x->md5sum));
  }
  uint8_t *x = FLAC__metadata_object_get_raw(a), *y = FLAC__metadata_object_get_raw(b);
  bool same = x && y && !memcmp(x, y, a->length + 4);
  free(x);
  free(y);
  return same;
}

/* ======== stream decoder and encoder ======== */

FLAC_API int FLAC_API_SUPPORTS_OGG_FLAC = 1;

#define FLAC_FRAME_LIMIT (16u * 1024u * 1024u)
#define FLAC_SAMPLE_LIMIT UINT64_C(0xfffffffff)

static uint32_t be16(const uint8_t *p)
{
  return (uint32_t)p[0] << 8 | p[1];
}

static uint32_t be24(const uint8_t *p)
{
  return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}

static uint32_t be32(const uint8_t *p)
{
  return (uint32_t)p[0] << 24 | be24(p + 1);
}

static FLAC__bool valid_metadata_size(FLAC__MetadataType type, const uint8_t *p, size_t size)
{
  if (type == FLAC__METADATA_TYPE_STREAMINFO) {
    return size == FLAC__STREAM_METADATA_STREAMINFO_LENGTH;
  }
  if (type == FLAC__METADATA_TYPE_APPLICATION) {
    return size >= 4;
  }
  if (type == FLAC__METADATA_TYPE_SEEKTABLE) {
    return size % FLAC__STREAM_METADATA_SEEKPOINT_LENGTH == 0;
  }
  if (type == FLAC__METADATA_TYPE_VORBIS_COMMENT) {
    if (size < 8) {
      return false;
    }
    uint32_t vendor = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    if (vendor > size - 8) {
      return false;
    }
    p += 4 + vendor;
    uint32_t entries = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    return entries <= (size - 8 - vendor) / 4;
  }
  if (type == FLAC__METADATA_TYPE_PICTURE) {
    if (size < 32) {
      return false;
    }
    uint32_t mime = be32(p + 4);
    if (mime > size - 32) {
      return false;
    }
    uint32_t description = be32(p + 8 + mime);
    return description <= size - 32 - mime &&
           be32(p + 28 + mime + description) == size - 32 - mime - description;
  }
  return true;
}

typedef struct {
  uint8_t id[4];
  FLAC__bool respond;
} ApplicationFilter;

typedef struct {
  cats_native_ogg_stream stream;
  uint8_t *page;
  uint64_t offset;
  bool physical_eof, selected, mapped, ended;
} OggInput;

typedef struct {
  uint64_t offset, samples;
} DecoderLink;

typedef struct FLAC__StreamDecoderPrivate {
  FLAC__StreamDecoderState state;
  FLAC__StreamDecoderReadCallback read;
  FLAC__StreamDecoderSeekCallback seek;
  FLAC__StreamDecoderTellCallback tell;
  FLAC__StreamDecoderLengthCallback length;
  FLAC__StreamDecoderEofCallback eof;
  FLAC__StreamDecoderWriteCallback write;
  FLAC__StreamDecoderMetadataCallback metadata;
  FLAC__StreamDecoderErrorCallback error;
  void *client;
  FILE *file;
  bool ogg, chained, serial_set, origin_set, suppress_callbacks, index_complete;
  uint32_t serial;
  uint64_t origin, link_offset;
  OggInput ogg_input;
  DecoderLink *links;
  size_t links_count, links_capacity, link_number;
  uint8_t *buffer;
  size_t begin, end, capacity;
  FLAC__bool at_eof, saw_streaminfo, md5_checking, check_md5;
  FLAC__bool respond[127];
  ApplicationFilter *applications;
  size_t num_applications;
  uint64_t offset, data_offset, sample;
  uint32_t blocksize;
  FLAC__ChannelAssignment assignment;
  FLAC__StreamMetadata_StreamInfo info;
  int64_t *scratch;
  int32_t *interleaved, *planar;
  int64_t *analysis_samples;
  uint32_t *rice_scratch;
  FLAC__Subframe subframes[FLAC__MAX_CHANNELS];
  FLAC__EntropyCodingMethod_PartitionedRiceContents rice[FLAC__MAX_CHANNELS];
  cats_native_flac_stream__md5 md5;
} Decoder;

static Decoder *decoder_data(const FLAC__StreamDecoder *d)
{
  return d->private_;
}

static void decoder_defaults(Decoder *d)
{
  d->state = FLAC__STREAM_DECODER_UNINITIALIZED;
  d->respond[FLAC__METADATA_TYPE_STREAMINFO] = true;
}

FLAC__StreamDecoder *FLAC__stream_decoder_new(void)
{
  FLAC__StreamDecoder *pub = calloc(1, sizeof(*pub));
  if (pub) {
    Decoder *d = calloc(1, sizeof(*d));
    if (d) {
      decoder_defaults(d);
      pub->private_ = d;
      return pub;
    }
    free(pub);
  }
  return NULL;
}

static void decoder_free_audio(Decoder *d)
{
  free(d->scratch);
  free(d->interleaved);
  free(d->planar);
  free(d->analysis_samples);
  d->scratch = d->analysis_samples = NULL;
  d->interleaved = d->planar = NULL;
}

static void decoder_release(Decoder *d)
{
  if (d->file && d->file != stdin) {
    fclose(d->file);
  }
  decoder_free_audio(d);
  free(d->rice_scratch);
  for (unsigned i = 0; i < FLAC__MAX_CHANNELS; i++) {
    free(d->rice[i].parameters);
  }
  free(d->buffer);
  free(d->ogg_input.page);
  free(d->ogg_input.stream.packet);
  free(d->links);
  free(d->applications);
  memset(d, 0, sizeof(*d));
  decoder_defaults(d);
}

void FLAC__stream_decoder_delete(FLAC__StreamDecoder *pub)
{
  if (pub) {
    decoder_release(decoder_data(pub));
    free(pub->private_);
    free(pub);
  }
}

static bool decoder_md5_matches(const Decoder *d)
{
  if (!d->check_md5) {
    return true;
  }
  cats_native_flac_stream__md5 copy = d->md5;
  uint8_t digest[16], zero[16] = {0};
  cats_native_flac_stream__md5_end(&copy, digest);
  return !memcmp(d->info.md5sum, zero, sizeof(zero)) || !memcmp(d->info.md5sum, digest, sizeof(digest));
}

FLAC__bool FLAC__stream_decoder_finish(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  bool complete = d->state == FLAC__STREAM_DECODER_END_OF_STREAM ||
                  d->state == FLAC__STREAM_DECODER_END_OF_LINK;
  bool ok = !complete || decoder_md5_matches(d);
  decoder_release(d);
  return ok;
}

FLAC__StreamDecoderInitStatus FLAC__stream_decoder_init_stream(
  FLAC__StreamDecoder *pub, FLAC__StreamDecoderReadCallback read, FLAC__StreamDecoderSeekCallback seek,
  FLAC__StreamDecoderTellCallback tell, FLAC__StreamDecoderLengthCallback length,
  FLAC__StreamDecoderEofCallback eof, FLAC__StreamDecoderWriteCallback write,
  FLAC__StreamDecoderMetadataCallback metadata, FLAC__StreamDecoderErrorCallback error, void *client)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_UNINITIALIZED) {
    return FLAC__STREAM_DECODER_INIT_STATUS_ALREADY_INITIALIZED;
  }
  if (!read || !write || !error || (seek && (!tell || !length || !eof))) {
    return FLAC__STREAM_DECODER_INIT_STATUS_INVALID_CALLBACKS;
  }
  d->read = read;
  d->seek = seek;
  d->tell = tell;
  d->length = length;
  d->eof = eof;
  d->write = write;
  d->metadata = metadata;
  d->error = error;
  d->client = client;
  d->state = FLAC__STREAM_DECODER_SEARCH_FOR_METADATA;
  return FLAC__STREAM_DECODER_INIT_STATUS_OK;
}

static FLAC__StreamDecoderReadStatus decoder_read_file(const FLAC__StreamDecoder *pub,
    uint8_t *buffer, size_t *size, void *client)
{
  (void)client;
  FILE *file = decoder_data(pub)->file;
  *size = fread(buffer, 1, *size, file);
  return ferror(file) ? FLAC__STREAM_DECODER_READ_STATUS_ABORT :
         *size ? FLAC__STREAM_DECODER_READ_STATUS_CONTINUE : FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
}

static FLAC__StreamDecoderSeekStatus decoder_seek_file(const FLAC__StreamDecoder *pub, uint64_t offset, void *client)
{
  (void)client;
  if (offset > INT64_MAX) {
    return FLAC__STREAM_DECODER_SEEK_STATUS_ERROR;
  }
  if (fseeko(decoder_data(pub)->file, (off_t)offset, SEEK_SET)) {
    return errno == ESPIPE ? FLAC__STREAM_DECODER_SEEK_STATUS_UNSUPPORTED : FLAC__STREAM_DECODER_SEEK_STATUS_ERROR;
  }
  return FLAC__STREAM_DECODER_SEEK_STATUS_OK;
}

static FLAC__StreamDecoderTellStatus decoder_tell_file(const FLAC__StreamDecoder *pub, uint64_t *offset, void *client)
{
  (void)client;
  off_t position = ftello(decoder_data(pub)->file);
  if (position < 0) {
    return errno == ESPIPE ? FLAC__STREAM_DECODER_TELL_STATUS_UNSUPPORTED : FLAC__STREAM_DECODER_TELL_STATUS_ERROR;
  }
  *offset = (uint64_t)position;
  return FLAC__STREAM_DECODER_TELL_STATUS_OK;
}

static FLAC__StreamDecoderLengthStatus decoder_length_file(const FLAC__StreamDecoder *pub,
    uint64_t *length, void *client)
{
  (void)client;
  struct stat info;
  if (fstat(fileno(decoder_data(pub)->file), &info)) {
    return FLAC__STREAM_DECODER_LENGTH_STATUS_ERROR;
  }
  if (!S_ISREG(info.st_mode) || info.st_size < 0) {
    return FLAC__STREAM_DECODER_LENGTH_STATUS_UNSUPPORTED;
  }
  *length = (uint64_t)info.st_size;
  return FLAC__STREAM_DECODER_LENGTH_STATUS_OK;
}

static FLAC__bool decoder_eof_file(const FLAC__StreamDecoder *pub, void *client)
{
  (void)client;
  return feof(decoder_data(pub)->file);
}

FLAC__StreamDecoderInitStatus FLAC__stream_decoder_init_FILE(FLAC__StreamDecoder *pub, FILE *file,
    FLAC__StreamDecoderWriteCallback write, FLAC__StreamDecoderMetadataCallback metadata,
    FLAC__StreamDecoderErrorCallback error, void *client)
{
  if (decoder_data(pub)->state != FLAC__STREAM_DECODER_UNINITIALIZED) {
    return FLAC__STREAM_DECODER_INIT_STATUS_ALREADY_INITIALIZED;
  }
  if (!file) {
    return FLAC__STREAM_DECODER_INIT_STATUS_ERROR_OPENING_FILE;
  }
  FLAC__StreamDecoderInitStatus status = FLAC__stream_decoder_init_stream(pub, decoder_read_file,
                                         decoder_seek_file, decoder_tell_file, decoder_length_file, decoder_eof_file, write, metadata, error, client);
  if (status == FLAC__STREAM_DECODER_INIT_STATUS_OK) {
    decoder_data(pub)->file = file;
  }
  return status;
}

FLAC__StreamDecoderInitStatus FLAC__stream_decoder_init_file(FLAC__StreamDecoder *pub, const char *filename,
    FLAC__StreamDecoderWriteCallback write, FLAC__StreamDecoderMetadataCallback metadata,
    FLAC__StreamDecoderErrorCallback error, void *client)
{
  if (decoder_data(pub)->state != FLAC__STREAM_DECODER_UNINITIALIZED) {
    return FLAC__STREAM_DECODER_INIT_STATUS_ALREADY_INITIALIZED;
  }
  FILE *file = filename ? fopen(filename, "rb") : stdin;
  FLAC__StreamDecoderInitStatus status = FLAC__stream_decoder_init_FILE(pub, file, write, metadata, error, client);
  if (file && file != stdin && status != FLAC__STREAM_DECODER_INIT_STATUS_OK) {
    fclose(file);
  }
  return status;
}

#define OGG_MAX_PAGE (27u + 255u + 255u * 255u)
#define OGG_FLAC_HEADER 51u

/* Returns 1 for a complete read, 0 for EOF before the first byte, and -1
 * for a failed or truncated read. No bytes past an Ogg page are consumed. */
static int ogg_read_exact(FLAC__StreamDecoder *pub, uint8_t *out, size_t size)
{
  Decoder *d = decoder_data(pub);
  OggInput *in = &d->ogg_input;
  size_t received = 0;
  while (received < size && !in->physical_eof) {
    size_t request = size - received;
    size_t bytes = request;
    FLAC__StreamDecoderReadStatus status = d->read(pub, out + received, &bytes, d->client);
    if (bytes > request || (status != FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM &&
                            (status != FLAC__STREAM_DECODER_READ_STATUS_CONTINUE || !bytes))) {
      return -1;
    }
    received += bytes;
    in->offset += bytes;
    in->physical_eof = status == FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM ||
                       (d->eof && d->eof(pub, d->client));
  }
  return received == size ? 1 : received ? -1 : 0;
}

static bool ogg_append(Decoder *d, const uint8_t *data, size_t size)
{
  size_t available = d->end - d->begin;
  if (size > FLAC_FRAME_LIMIT + OGG_MAX_PAGE - available) {
    return false;
  }
  if (size > d->capacity - d->end && d->begin) {
    memmove(d->buffer, d->buffer + d->begin, available);
    d->begin = 0;
    d->end = available;
  }
  if (size > d->capacity - d->end) {
    size_t capacity = d->capacity ? d->capacity : 8192;
    while (capacity < d->end + size) {
      capacity *= 2;
    }
    if (capacity > FLAC_FRAME_LIMIT + OGG_MAX_PAGE) {
      capacity = FLAC_FRAME_LIMIT + OGG_MAX_PAGE;
    }
    uint8_t *buffer = realloc(d->buffer, capacity);
    if (!buffer) {
      d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
    d->buffer = buffer;
    d->capacity = capacity;
  }
  if (size) {
    memcpy(d->buffer + d->end, data, size);
    d->end += size;
  }
  return true;
}

static int ogg_packet(void *opaque, const uint8_t *data, size_t size, int bos, int eos, int64_t granule)
{
  (void)eos;
  (void)granule;
  Decoder *d = opaque;
  OggInput *in = &d->ogg_input;
  if (!in->mapped) {
    if (!bos || size != OGG_FLAC_HEADER || memcmp(data, "\177FLAC\1\0", 7) ||
        memcmp(data + 9, "fLaC", 4)) {
      return -1;
    }
    in->mapped = true;
    data += 9;
    size -= 9;
  }
  return ogg_append(d, data, size) ? 0 : -1;
}

static bool ogg_fail(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR) {
    d->state = FLAC__STREAM_DECODER_OGG_ERROR;
    d->error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_LOST_SYNC, d->client);
  }
  return false;
}

static bool decoder_ogg_need(FLAC__StreamDecoder *pub, size_t bytes)
{
  Decoder *d = decoder_data(pub);
  OggInput *in = &d->ogg_input;
  if (!in->page) {
    in->page = malloc(OGG_MAX_PAGE);
    if (!in->page) {
      d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
  }
  while (d->end - d->begin < bytes && !in->ended) {
    uint8_t *data = in->page;
    uint64_t offset = in->offset;
    int status = ogg_read_exact(pub, data, 27);
    if (!status && !in->selected && d->link_number) {
      d->at_eof = d->index_complete = true;
      return false;
    }
    if (status != 1 || memcmp(data, "OggS", 4) || ogg_read_exact(pub, data + 27, data[26]) != 1) {
      return ogg_fail(pub);
    }
    size_t length = 0, header = 27u + data[26];
    for (unsigned i = 27; i < header; i++) {
      length += data[i];
    }
    cats_native_ogg_page page;
    if (ogg_read_exact(pub, data + header, length) != 1 ||
        cats_native_ogg_parse(data, header + length, &page, 1)) {
      return ogg_fail(pub);
    }

    if (!in->selected) {
      if (!(page.flags & 2) || page.payload_size < 5 || memcmp(page.payload, "\177FLAC", 5) ||
          (!d->link_number && d->serial_set && page.serial != d->serial)) {
        continue;
      }
      in->selected = true;
      d->link_offset = offset;
    } else if (in->stream.serial != page.serial) {
      continue;
    }
    if (!!(page.flags & 1) != !!in->stream.partial ||
        page.payload_size > FLAC_FRAME_LIMIT + OGG_MAX_PAGE - in->stream.used) {
      return ogg_fail(pub);
    }
    size_t needed = in->stream.used + page.payload_size;
    if (needed > in->stream.capacity) {
      size_t capacity = in->stream.capacity ? in->stream.capacity : 8192;
      while (capacity < needed) {
        capacity *= 2;
      }
      if (capacity > FLAC_FRAME_LIMIT + OGG_MAX_PAGE) {
        capacity = FLAC_FRAME_LIMIT + OGG_MAX_PAGE;
      }
      uint8_t *packet = realloc(in->stream.packet, capacity);
      if (!packet) {
        d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
        return false;
      }
      in->stream.packet = packet;
      in->stream.capacity = capacity;
    }
    if (cats_native_ogg_submit(&in->stream, &page, ogg_packet, d) ||
        ((page.flags & 4) && in->stream.partial)) {
      return ogg_fail(pub);
    }
    if (page.flags & 4) {
      in->ended = true;
      d->at_eof = true;
    }
  }
  return d->end - d->begin >= bytes;
}

static FLAC__bool decoder_need(FLAC__StreamDecoder *pub, size_t bytes)
{
  Decoder *d = decoder_data(pub);
  if (d->ogg) {
    return decoder_ogg_need(pub, bytes);
  }
  while (d->end - d->begin < bytes && !d->at_eof) {
    if (d->begin) {
      d->end -= d->begin;
      memmove(d->buffer, d->buffer + d->begin, d->end);
      d->begin = 0;
    }
    if (d->capacity - d->end < 8192) {
      size_t capacity = d->capacity ? d->capacity * 2 : 8192;
      if (capacity > FLAC_FRAME_LIMIT + 8192u) {
        capacity = FLAC_FRAME_LIMIT + 8192u;
      }
      if (capacity <= d->end) {
        break;
      }
      uint8_t *buffer = realloc(d->buffer, capacity);
      if (!buffer) {
        d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
        return false;
      }
      d->buffer = buffer;
      d->capacity = capacity;
    }
    size_t request = d->capacity - d->end;
    if (request > 8192) {
      request = 8192;
    }
    size_t received = request;
    FLAC__StreamDecoderReadStatus status = d->read(pub, d->buffer + d->end, &received, d->client);
    if (received > request || (status != FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM &&
                               (status != FLAC__STREAM_DECODER_READ_STATUS_CONTINUE || !received))) {
      d->state = FLAC__STREAM_DECODER_ABORTED;
      return false;
    }
    d->end += received;
    d->at_eof = status == FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM || (d->eof && d->eof(pub, d->client));
  }
  return d->end - d->begin >= bytes;
}

static void decoder_consume(Decoder *d, size_t bytes)
{
  d->offset += bytes;
  d->begin += bytes;
}

static FLAC__bool decoder_error(FLAC__StreamDecoder *pub, FLAC__StreamDecoderErrorStatus error)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR && d->state != FLAC__STREAM_DECODER_ABORTED &&
      d->state != FLAC__STREAM_DECODER_OGG_ERROR) {
    d->error(pub, error, d->client);
    d->state = FLAC__STREAM_DECODER_ABORTED;
  }
  return false;
}

static void decoder_origin(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (!d->origin_set) {
    uint64_t start;
    if (d->tell && d->tell(pub, &start, d->client) == FLAC__STREAM_DECODER_TELL_STATUS_OK) {
      d->origin = start;
    }
    d->ogg_input.offset = d->offset = d->origin;
    d->origin_set = true;
  }
}

static FLAC__bool decoder_marker(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  decoder_origin(pub);
  if (!decoder_need(pub, 4)) {
    return false;
  }
  if (!memcmp(d->buffer + d->begin, "ID3", 3)) {
    if (!decoder_need(pub, 10)) {
      return false;
    }
    const uint8_t *header = d->buffer + d->begin;
    size_t length = 0;
    for (unsigned i = 6; i < 10; i++) {
      if (header[i] & 128) {
        return false;
      }
      length = length << 7 | header[i];
    }
    length += header[5] & 16 ? 20 : 10;
    while (length) {
      size_t chunk = length > 8192 ? 8192 : length;
      if (!decoder_need(pub, chunk)) {
        return false;
      }
      decoder_consume(d, chunk);
      length -= chunk;
    }
    if (!decoder_need(pub, 4)) {
      return false;
    }
  }
  if (memcmp(d->buffer + d->begin, "fLaC", 4)) {
    return false;
  }
  if (!d->ogg) {
    d->link_offset = d->offset;
  }
  decoder_consume(d, 4);
  return true;
}

static FLAC__bool decoder_metadata(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (d->state == FLAC__STREAM_DECODER_SEARCH_FOR_METADATA && !decoder_marker(pub)) {
    if (d->at_eof && d->link_number && d->begin == d->end) {
      d->state = FLAC__STREAM_DECODER_END_OF_STREAM;
      d->index_complete = true;
      return true;
    }
    return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_LOST_SYNC);
  }
  d->state = FLAC__STREAM_DECODER_READ_METADATA;
  if (!decoder_need(pub, 4)) {
    return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_BAD_METADATA);
  }
  const uint8_t *header = d->buffer + d->begin;
  unsigned type = header[0] & 127;
  FLAC__bool last = !!(header[0] & 128);
  uint32_t length = be24(header + 1);
  if (type == 127 || ((type == FLAC__METADATA_TYPE_STREAMINFO) == d->saw_streaminfo) ||
      !decoder_need(pub, 4u + length)) {
    return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_BAD_METADATA);
  }
  const uint8_t *body = d->buffer + d->begin + 4;
  if (!valid_metadata_size((FLAC__MetadataType)type, body, length)) {
    return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_BAD_METADATA);
  }
  if (type == FLAC__METADATA_TYPE_STREAMINFO) {
    cats_flac_read_streaminfo(body, &d->info);
    if (!d->info.sample_rate || d->info.bits_per_sample < 4 || d->info.max_blocksize < 16 ||
        d->info.min_blocksize > d->info.max_blocksize) {
      return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_BAD_METADATA);
    }
    d->saw_streaminfo = true;
    d->check_md5 = d->md5_checking && !d->suppress_callbacks;
    cats_native_flac_stream__md5_init(&d->md5);
  }
  FLAC__bool respond = d->respond[type];
  if (type == FLAC__METADATA_TYPE_APPLICATION) {
    for (size_t i = 0; i < d->num_applications; i++) {
      if (!memcmp(body, d->applications[i].id, 4)) {
        respond = d->applications[i].respond;
        break;
      }
    }
  }
  if (respond && d->metadata && !d->suppress_callbacks) {
    FLAC__StreamMetadata *block = calloc(1, sizeof(*block));
    if (!block) {
      d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
    block->type = (FLAC__MetadataType)type;
    block->is_last = last;
    block->length = length;
    FLAC__Metadata_SimpleIteratorStatus status = cats_flac_parse_metadata(body, block);
    if (status == FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) {
      d->metadata(pub, block, d->client);
    }
    FLAC__metadata_object_delete(block);
    if (status == FLAC__METADATA_SIMPLE_ITERATOR_STATUS_MEMORY_ALLOCATION_ERROR) {
      d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
    if (status != FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) {
      return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_BAD_METADATA);
    }
  }
  decoder_consume(d, 4u + length);
  if (last) {
    d->data_offset = d->offset;
    d->state = FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC;
  }
  return true;
}

static FLAC__bool decoder_work(Decoder *d)
{
  if (d->scratch && d->interleaved && d->planar) {
    return true;
  }
  size_t samples = (size_t)d->info.max_blocksize * d->info.channels;
  d->scratch = malloc(samples * sizeof(*d->scratch));
  d->interleaved = malloc(samples * sizeof(*d->interleaved));
  d->planar = malloc(samples * sizeof(*d->planar));
  if (!d->scratch || !d->interleaved || !d->planar) {
    free(d->scratch);
    free(d->interleaved);
    free(d->planar);
    d->scratch = NULL;
    d->interleaved = d->planar = NULL;
    d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
    return false;
  }
  return true;
}

static void decoder_md5(Decoder *d, unsigned size)
{
  unsigned bytes = (d->info.bits_per_sample + 7) / 8;
  for (size_t i = 0; i < (size_t)size * d->info.channels; i++) {
    uint32_t sample = (uint32_t)d->interleaved[i];
    uint8_t le[4];
    for (unsigned j = 0; j < bytes; j++) {
      le[j] = (uint8_t)(sample >> (8 * j));
    }
    cats_native_flac_stream__md5_update(&d->md5, le, bytes);
  }
}

#define MAX_RICE_PARTITIONS (1u << 15)

static int capture_subframe(void *user, unsigned channel, unsigned blocksize,
                            const cats_native_flac_subframe_info *info)
{
  Decoder *d = user;
  FLAC__Subframe *out = &d->subframes[channel];
  memset(out, 0, sizeof(*out));
  out->wasted_bits = info->wasted_bits;

  if (info->type == 0) {
    out->type = FLAC__SUBFRAME_TYPE_CONSTANT;
    out->data.constant.value = info->samples[0];
    return 0;
  }

  int64_t *storage = d->analysis_samples + (size_t)channel * d->info.max_blocksize;
  if (info->type == 1) {
    out->type = FLAC__SUBFRAME_TYPE_VERBATIM;
    if (info->bits > 32) {
      memcpy(storage, info->samples, blocksize * sizeof(*storage));
      out->data.verbatim.data_type = FLAC__VERBATIM_SUBFRAME_DATA_TYPE_INT64;
      out->data.verbatim.data.int64 = storage;
    } else {
      int32_t *pcm = (int32_t *)storage;
      for (unsigned i = 0; i < blocksize; i++) {
        pcm[i] = (int32_t)info->samples[i];
      }
      out->data.verbatim.data_type = FLAC__VERBATIM_SUBFRAME_DATA_TYPE_INT32;
      out->data.verbatim.data.int32 = pcm;
    }
    return 0;
  }

  const cats_native_flac_rice_info *input = info->rice;
  FLAC__EntropyCodingMethod_PartitionedRiceContents *rice = &d->rice[channel];
  size_t partitions = (size_t)1 << input->order;
  if (!rice->parameters || input->order > rice->capacity_by_order) {
    uint32_t *parameters = realloc(rice->parameters, 2 * partitions * sizeof(*parameters));
    if (!parameters) {
      d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
      return -1;
    }
    rice->parameters = parameters;
    rice->raw_bits = parameters + partitions;
    rice->capacity_by_order = input->order;
  }
  memcpy(rice->parameters, input->parameters, partitions * sizeof(*rice->parameters));
  memcpy(rice->raw_bits, input->raw_bits, partitions * sizeof(*rice->raw_bits));
  FLAC__EntropyCodingMethod method = {
    input->method ? FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE2 : FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE,
    {.partitioned_rice = {input->order, rice}}
  };
  int32_t *residual = (int32_t *)storage;
  for (unsigned i = info->order; i < blocksize; i++) {
    residual[i - info->order] = (int32_t)info->samples[i];
  }
  if (info->type <= 12) {
    out->type = FLAC__SUBFRAME_TYPE_FIXED;
    FLAC__Subframe_Fixed *fixed = &out->data.fixed;
    fixed->entropy_coding_method = method;
    fixed->order = info->order;
    fixed->residual = residual;
    memcpy(fixed->warmup, info->samples, info->order * sizeof(*fixed->warmup));
  } else {
    out->type = FLAC__SUBFRAME_TYPE_LPC;
    FLAC__Subframe_LPC *lpc = &out->data.lpc;
    lpc->entropy_coding_method = method;
    lpc->order = info->order;
    lpc->qlp_coeff_precision = info->precision;
    lpc->quantization_level = info->shift;
    lpc->residual = residual;
    for (unsigned i = 0; i < info->order; i++) {
      lpc->qlp_coeff[i] = (int32_t)info->coefficients[i];
      lpc->warmup[i] = info->samples[i];
    }
  }
  return 0;
}

static bool decoder_end(FLAC__StreamDecoder *pub, bool more_links)
{
  Decoder *d = decoder_data(pub);
  if (d->info.total_samples && d->sample != d->info.total_samples) {
    return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_MISSING_FRAME);
  }
  if (d->chained) {
    if (d->link_number == d->links_count) {
      if (d->links_count == d->links_capacity) {
        size_t capacity = d->links_capacity ? d->links_capacity * 2 : 8;
        if (capacity > INT32_MAX || capacity > SIZE_MAX / sizeof(*d->links)) {
          d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
          return false;
        }
        DecoderLink *links = realloc(d->links, capacity * sizeof(*links));
        if (!links) {
          d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
          return false;
        }
        d->links = links;
        d->links_capacity = capacity;
      }
      d->links[d->links_count++] = (DecoderLink) {
        d->link_offset, d->sample
      };
    }
    if (more_links) {
      d->state = FLAC__STREAM_DECODER_END_OF_LINK;
      return true;
    }
    d->index_complete = true;
  }
  d->state = FLAC__STREAM_DECODER_END_OF_STREAM;
  return true;
}

static FLAC__bool decoder_frame(FLAC__StreamDecoder *pub, FLAC__bool deliver, uint64_t target)
{
  Decoder *d = decoder_data(pub);
  if (d->chained && !d->ogg && decoder_need(pub, 4) &&
      !memcmp(d->buffer + d->begin, "fLaC", 4)) {
    return decoder_end(pub, true);
  }
  if (!decoder_need(pub, 10)) {
    if (d->at_eof && d->begin == d->end) {
      return decoder_end(pub, d->ogg && d->ogg_input.ended);
    }
    return decoder_error(pub, FLAC__STREAM_DECODER_ERROR_STATUS_LOST_SYNC);
  }
  deliver = deliver && !d->suppress_callbacks;
  if (!decoder_work(d)) {
    return false;
  }
  unsigned count = 0;
  size_t bytes = 0;
  size_t capacity = (size_t)d->info.max_blocksize * d->info.channels;
  if (deliver) {
    if (!d->analysis_samples) {
      d->analysis_samples = malloc(capacity * sizeof(*d->analysis_samples));
    }
    if (!d->rice_scratch) {
      d->rice_scratch = malloc(2 * MAX_RICE_PARTITIONS * sizeof(*d->rice_scratch));
    }
    if (!d->analysis_samples || !d->rice_scratch) {
      d->state = FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
  }
  cats_native_flac_rice_info rice = {0, 0, MAX_RICE_PARTITIONS, d->rice_scratch,
                                     deliver ? d->rice_scratch + MAX_RICE_PARTITIONS : NULL
                                    };
  int status;
  do {
    const uint8_t *input = d->buffer + d->begin;
    status = cats_native_flac_decode_frame_inspect(input, d->end - d->begin, d->info.sample_rate,
             d->info.bits_per_sample, d->info.channels, d->scratch, capacity, d->interleaved,
             capacity, &count, &bytes, deliver ? capture_subframe : NULL, d, &rice);
    if (status != CATS_NATIVE_FLAC_TRUNCATED || d->at_eof || d->end - d->begin >= FLAC_FRAME_LIMIT) {
      break;
    }
    if (!decoder_need(pub, d->end - d->begin + 1) && !d->at_eof) {
      break;
    }
  } while (true);
  if (status) {
    return decoder_error(pub, status == CATS_NATIVE_FLAC_CRC ? FLAC__STREAM_DECODER_ERROR_STATUS_FRAME_CRC_MISMATCH :
                         FLAC__STREAM_DECODER_ERROR_STATUS_UNPARSEABLE_STREAM);
  }

  const uint8_t *input = d->buffer + d->begin;
  unsigned assignment = input[3] >> 4;
  d->assignment = assignment >= 8 ? (FLAC__ChannelAssignment)(assignment - 7) : FLAC__CHANNEL_ASSIGNMENT_INDEPENDENT;
  d->blocksize = count;
  uint64_t first = d->sample;
  d->sample += count;
  decoder_consume(d, bytes);
  d->state = FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC;
  if (d->check_md5) {
    decoder_md5(d, count);
  }
  if (deliver && target < d->sample) {
    unsigned trim = target > first ? (unsigned)(target - first) : 0;
    FLAC__Frame frame = {0};
    frame.header.blocksize = count - trim;
    frame.header.sample_rate = d->info.sample_rate;
    frame.header.channels = d->info.channels;
    frame.header.bits_per_sample = d->info.bits_per_sample;
    frame.header.channel_assignment = d->assignment;
    frame.header.number_type = FLAC__FRAME_NUMBER_TYPE_SAMPLE_NUMBER;
    frame.header.number.sample_number = first + trim;
    cats_native_flac_br header = {input, bytes, 32};
    uint64_t ignored;
    if (!cats_native_flac_utfr(&header, &ignored)) {
      unsigned block_code = input[2] >> 4;
      unsigned rate_code = input[2] & 15;
      size_t crc_offset = (header.bit >> 3) + (block_code == 6 ? 1 : block_code == 7 ? 2 : 0) +
                          (rate_code == 12 ? 1 : rate_code == 13 || rate_code == 14 ? 2 : 0);
      if (crc_offset < bytes - 2) {
        frame.header.crc = input[crc_offset];
      }
    }
    d->blocksize = frame.header.blocksize;
    frame.footer.crc = (uint16_t)be16(input + bytes - 2);
    memcpy(frame.subframes, d->subframes, (size_t)d->info.channels * sizeof(*frame.subframes));
    const int32_t *channels[FLAC__MAX_CHANNELS];
    for (unsigned c = 0; c < d->info.channels; c++) {
      int32_t *plane = d->planar + (size_t)c * count;
      channels[c] = plane + trim;
      for (unsigned i = trim; i < count; i++) {
        plane[i] = d->interleaved[(size_t)i * d->info.channels + c];
      }
    }
    if (d->write(pub, &frame, channels, d->client) != FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE) {
      d->state = FLAC__STREAM_DECODER_ABORTED;
      return false;
    }
  }
  return true;
}

FLAC__bool FLAC__stream_decoder_process_single(FLAC__StreamDecoder *pub)
{
  switch (decoder_data(pub)->state) {
  case FLAC__STREAM_DECODER_SEARCH_FOR_METADATA:
  case FLAC__STREAM_DECODER_READ_METADATA:
    return decoder_metadata(pub);
  case FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC:
    return decoder_frame(pub, true, decoder_data(pub)->sample);
  case FLAC__STREAM_DECODER_END_OF_LINK:
  case FLAC__STREAM_DECODER_END_OF_STREAM:
    return true;
  default:
    return false;
  }
}

FLAC__bool FLAC__stream_decoder_process_until_end_of_metadata(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  while (d->state == FLAC__STREAM_DECODER_SEARCH_FOR_METADATA || d->state == FLAC__STREAM_DECODER_READ_METADATA) {
    if (!decoder_metadata(pub)) {
      return false;
    }
  }
  return d->state == FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC ||
         d->state == FLAC__STREAM_DECODER_END_OF_LINK ||
         d->state == FLAC__STREAM_DECODER_END_OF_STREAM;
}

FLAC__bool FLAC__stream_decoder_process_until_end_of_stream(FLAC__StreamDecoder *pub)
{
  while (decoder_data(pub)->state != FLAC__STREAM_DECODER_END_OF_STREAM) {
    if (decoder_data(pub)->state == FLAC__STREAM_DECODER_END_OF_LINK) {
      if (!FLAC__stream_decoder_finish_link(pub)) {
        return false;
      }
    } else if (!FLAC__stream_decoder_process_single(pub)) {
      return false;
    }
  }
  return true;
}

FLAC__bool FLAC__stream_decoder_skip_single_frame(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (d->state == FLAC__STREAM_DECODER_END_OF_STREAM || d->state == FLAC__STREAM_DECODER_END_OF_LINK) {
    return true;
  }
  return d->state == FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC && decoder_frame(pub, false, 0);
}

static void decoder_rewind_buffer(Decoder *d, uint64_t position)
{
  d->begin = d->end = 0;
  d->at_eof = false;
  d->offset = position;
}

static void decoder_clear_link(Decoder *d)
{
  decoder_free_audio(d);
  memset(&d->info, 0, sizeof(d->info));
  d->sample = d->data_offset = 0;
  d->blocksize = 0;
  d->saw_streaminfo = d->check_md5 = false;
  d->state = FLAC__STREAM_DECODER_SEARCH_FOR_METADATA;
}

static void ogg_next(OggInput *ogg)
{
  cats_native_ogg_stream_init(&ogg->stream, ogg->stream.packet, ogg->stream.capacity);
  ogg->selected = ogg->mapped = ogg->ended = false;
}

static void decoder_reposition(Decoder *d, uint64_t offset, size_t link)
{
  decoder_clear_link(d);
  decoder_rewind_buffer(d, offset);
  d->link_number = link;
  ogg_next(&d->ogg_input);
  d->ogg_input.offset = offset;
  d->ogg_input.physical_eof = false;
}

static bool decoder_seek_input(FLAC__StreamDecoder *pub, uint64_t offset, size_t link)
{
  Decoder *d = decoder_data(pub);
  if (!d->seek || d->seek(pub, offset, d->client) != FLAC__STREAM_DECODER_SEEK_STATUS_OK) {
    return false;
  }
  if (!d->origin_set) {
    d->origin_set = true;
    d->origin = offset;
  }
  decoder_reposition(d, offset, link);
  return true;
}

static uint64_t indexed_total(const Decoder *d)
{
  uint64_t total = 0;
  for (size_t i = 0; i < d->links_count; i++) {
    if (d->links[i].samples > UINT64_MAX - total) {
      return 0;
    }
    total += d->links[i].samples;
  }
  return total;
}

static uint64_t decoder_scan(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (d->chained && d->index_complete) {
    return indexed_total(d);
  }
  if (d->state == FLAC__STREAM_DECODER_UNINITIALIZED || !d->seek) {
    return 0;
  }
  decoder_origin(pub);
  if (!decoder_seek_input(pub, d->origin, 0)) {
    return 0;
  }
  d->suppress_callbacks = true;
  bool ok = FLAC__stream_decoder_process_until_end_of_stream(pub);
  d->suppress_callbacks = false;
  return ok ? (d->chained ? indexed_total(d) : d->sample) : 0;
}

static bool decoder_seek_link(FLAC__StreamDecoder *pub, uint64_t target)
{
  Decoder *d = decoder_data(pub);
  if (!d->seek) {
    return false;
  }
  decoder_origin(pub);
  size_t link = 0;
  uint64_t offset = d->origin;
  if (d->chained) {
    if (!d->index_complete && !decoder_scan(pub)) {
      return false;
    }
    while (link < d->links_count && target >= d->links[link].samples) {
      target -= d->links[link++].samples;
    }
    if (link == d->links_count) {
      return false;
    }
    offset = d->links[link].offset;
  }
  if (!decoder_seek_input(pub, offset, link) ||
      !FLAC__stream_decoder_process_until_end_of_metadata(pub)) {
    d->state = FLAC__STREAM_DECODER_SEEK_ERROR;
    return false;
  }
  d->check_md5 = false;
  while (d->state == FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC) {
    if (!decoder_frame(pub, true, target)) {
      return false;
    }
    if (d->sample > target) {
      return true;
    }
  }
  return false;
}

FLAC__bool FLAC__stream_decoder_seek_absolute(FLAC__StreamDecoder *pub, uint64_t target)
{
  Decoder *d = decoder_data(pub);
  if (d->state == FLAC__STREAM_DECODER_UNINITIALIZED) {
    return false;
  }
  if (d->ogg || d->chained) {
    return decoder_seek_link(pub, target);
  }
  if (!d->seek || !FLAC__stream_decoder_process_until_end_of_metadata(pub) ||
      (d->info.total_samples && target >= d->info.total_samples)) {
    return false;
  }
  if (target < d->sample || d->state == FLAC__STREAM_DECODER_END_OF_STREAM) {
    if (d->seek(pub, d->data_offset, d->client) != FLAC__STREAM_DECODER_SEEK_STATUS_OK) {
      d->state = FLAC__STREAM_DECODER_SEEK_ERROR;
      return false;
    }
    decoder_rewind_buffer(d, d->data_offset);
    d->sample = 0;
    d->state = FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC;
  }
  d->check_md5 = false;
  while (d->state == FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC) {
    if (!decoder_frame(pub, true, target)) {
      return false;
    }
    if (d->sample > target) {
      return true;
    }
  }
  return false;
}

FLAC__bool FLAC__stream_decoder_flush(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (!d->saw_streaminfo || d->state == FLAC__STREAM_DECODER_UNINITIALIZED) {
    return false;
  }
  decoder_rewind_buffer(d, d->offset + d->end - d->begin);
  d->check_md5 = false;
  d->state = FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC;
  return true;
}

FLAC__bool FLAC__stream_decoder_reset(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (d->state == FLAC__STREAM_DECODER_UNINITIALIZED || (d->seek &&
      d->seek(pub, d->origin, d->client) == FLAC__STREAM_DECODER_SEEK_STATUS_ERROR)) {
    return false;
  }
  decoder_reposition(d, d->origin, 0);
  return true;
}

FLAC__StreamDecoderState FLAC__stream_decoder_get_state(const FLAC__StreamDecoder *pub)
{
  return decoder_data(pub)->state;
}

const char *FLAC__stream_decoder_get_resolved_state_string(const FLAC__StreamDecoder *pub)
{
  return FLAC__StreamDecoderStateString[FLAC__stream_decoder_get_state(pub)];
}

FLAC__bool FLAC__stream_decoder_get_decode_position(const FLAC__StreamDecoder *pub, uint64_t *position)
{
  Decoder *d = decoder_data(pub);
  uint64_t upstream;
  if (d->ogg || !d->tell || d->tell(pub, &upstream, d->client) != FLAC__STREAM_DECODER_TELL_STATUS_OK ||
      upstream < d->end - d->begin) {
    return false;
  }
  *position = upstream - (d->end - d->begin);
  return true;
}

const void *FLAC__stream_decoder_get_client_data(FLAC__StreamDecoder *pub)
{
  return decoder_data(pub)->client;
}

uint64_t FLAC__stream_decoder_find_total_samples(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (d->chained || d->ogg) {
    return decoder_scan(pub);
  }
  if (!FLAC__stream_decoder_process_until_end_of_metadata(pub)) {
    return 0;
  }
  if (d->info.total_samples || d->state == FLAC__STREAM_DECODER_END_OF_STREAM) {
    return d->info.total_samples ? d->info.total_samples : d->sample;
  }
  uint64_t position;
  if (!d->seek || !FLAC__stream_decoder_get_decode_position(pub, &position) ||
      d->seek(pub, position, d->client) != FLAC__STREAM_DECODER_SEEK_STATUS_OK) {
    return 0;
  }
  decoder_rewind_buffer(d, position);
  uint64_t sample = d->sample;
  uint32_t blocksize = d->blocksize;
  FLAC__ChannelAssignment assignment = d->assignment;
  FLAC__bool md5 = d->check_md5;
  d->check_md5 = false;
  FLAC__bool ok = true;
  while (d->state != FLAC__STREAM_DECODER_END_OF_STREAM && ok) {
    ok = decoder_frame(pub, false, 0);
  }
  uint64_t total = ok ? d->sample : 0;
  if (d->seek(pub, position, d->client) != FLAC__STREAM_DECODER_SEEK_STATUS_OK) {
    d->state = FLAC__STREAM_DECODER_SEEK_ERROR;
    return 0;
  }
  decoder_rewind_buffer(d, position);
  d->sample = sample;
  d->blocksize = blocksize;
  d->assignment = assignment;
  d->check_md5 = md5;
  d->state = FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC;
  return total;
}

#define DECODER_GET(type, name, field) \
  type FLAC__stream_decoder_get_##name(const FLAC__StreamDecoder *pub) { return decoder_data(pub)->field; }
DECODER_GET(uint64_t, total_samples, info.total_samples)
DECODER_GET(uint32_t, channels, info.channels)
DECODER_GET(uint32_t, bits_per_sample, info.bits_per_sample)
DECODER_GET(uint32_t, sample_rate, info.sample_rate)
DECODER_GET(uint32_t, blocksize, blocksize)
DECODER_GET(FLAC__ChannelAssignment, channel_assignment, assignment)
DECODER_GET(FLAC__bool, md5_checking, md5_checking)
#undef DECODER_GET

static FLAC__bool decoder_filter(FLAC__StreamDecoder *pub, FLAC__MetadataType type, FLAC__bool respond)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_UNINITIALIZED || (unsigned)type >= 127) {
    return false;
  }
  d->respond[type] = respond;
  if (type == FLAC__METADATA_TYPE_APPLICATION) {
    free(d->applications);
    d->applications = NULL;
    d->num_applications = 0;
  }
  return true;
}

FLAC__bool FLAC__stream_decoder_set_metadata_respond(FLAC__StreamDecoder *pub, FLAC__MetadataType type)
{
  return decoder_filter(pub, type, true);
}

FLAC__bool FLAC__stream_decoder_set_metadata_ignore(FLAC__StreamDecoder *pub, FLAC__MetadataType type)
{
  return decoder_filter(pub, type, false);
}

static FLAC__bool decoder_filter_all(FLAC__StreamDecoder *pub, FLAC__bool respond)
{
  if (!decoder_filter(pub, FLAC__METADATA_TYPE_APPLICATION, respond)) {
    return false;
  }
  Decoder *d = decoder_data(pub);
  for (size_t i = 0; i < sizeof(d->respond) / sizeof(d->respond[0]); i++) {
    d->respond[i] = respond;
  }
  return true;
}

FLAC__bool FLAC__stream_decoder_set_metadata_respond_all(FLAC__StreamDecoder *pub)
{
  return decoder_filter_all(pub, true);
}

FLAC__bool FLAC__stream_decoder_set_metadata_ignore_all(FLAC__StreamDecoder *pub)
{
  return decoder_filter_all(pub, false);
}

static FLAC__bool decoder_application_filter(FLAC__StreamDecoder *pub, const uint8_t id[4], FLAC__bool respond)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_UNINITIALIZED || !id) {
    return false;
  }
  for (size_t i = 0; i < d->num_applications; i++) {
    if (!memcmp(d->applications[i].id, id, 4)) {
      d->applications[i].respond = respond;
      return true;
    }
  }
  if (d->num_applications == SIZE_MAX / sizeof(*d->applications)) {
    return false;
  }
  ApplicationFilter *list = realloc(d->applications, (d->num_applications + 1) * sizeof(*list));
  if (!list) {
    return false;
  }
  d->applications = list;
  memcpy(list[d->num_applications].id, id, 4);
  list[d->num_applications++].respond = respond;
  return true;
}

FLAC__bool FLAC__stream_decoder_set_metadata_respond_application(FLAC__StreamDecoder *pub, const uint8_t id[4])
{
  return decoder_application_filter(pub, id, true);
}

FLAC__bool FLAC__stream_decoder_set_metadata_ignore_application(FLAC__StreamDecoder *pub, const uint8_t id[4])
{
  return decoder_application_filter(pub, id, false);
}

FLAC__bool FLAC__stream_decoder_set_md5_checking(FLAC__StreamDecoder *pub, FLAC__bool value)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_UNINITIALIZED) {
    return false;
  }
  d->md5_checking = !!value;
  return true;
}

FLAC__bool FLAC__stream_decoder_set_ogg_serial_number(FLAC__StreamDecoder *pub, long value)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_UNINITIALIZED) {
    return false;
  }
  d->serial_set = true;
  d->serial = (uint32_t)value;
  return true;
}

FLAC__bool FLAC__stream_decoder_set_decode_chained_stream(FLAC__StreamDecoder *pub, FLAC__bool value)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_UNINITIALIZED) {
    return false;
  }
  d->chained = !!value;
  return true;
}

FLAC__bool FLAC__stream_decoder_get_decode_chained_stream(const FLAC__StreamDecoder *pub)
{
  return decoder_data(pub)->chained;
}

int32_t FLAC__stream_decoder_get_link_lengths(FLAC__StreamDecoder *pub, uint64_t **lengths)
{
  Decoder *d = decoder_data(pub);
  if (lengths) {
    *lengths = NULL;
  }
  if (d->state == FLAC__STREAM_DECODER_UNINITIALIZED || !d->chained) {
    return FLAC__STREAM_DECODER_GET_LINK_LENGTHS_INVALID;
  }
  if (!d->index_complete) {
    return FLAC__STREAM_DECODER_GET_LINK_LENGTHS_NOT_INDEXED;
  }
  if (lengths && d->links_count) {
    uint64_t *result = malloc(d->links_count * sizeof(*result));
    if (!result) {
      return FLAC__STREAM_DECODER_GET_LINK_LENGTHS_MEMORY_ALLOCATION_ERROR;
    }
    for (size_t i = 0; i < d->links_count; i++) {
      result[i] = d->links[i].samples;
    }
    *lengths = result;
  }
  return (int32_t)d->links_count;
}

FLAC__StreamDecoderInitStatus FLAC__stream_decoder_init_ogg_stream(
  FLAC__StreamDecoder *pub, FLAC__StreamDecoderReadCallback read, FLAC__StreamDecoderSeekCallback seek,
  FLAC__StreamDecoderTellCallback tell, FLAC__StreamDecoderLengthCallback length,
  FLAC__StreamDecoderEofCallback eof, FLAC__StreamDecoderWriteCallback write,
  FLAC__StreamDecoderMetadataCallback metadata, FLAC__StreamDecoderErrorCallback error, void *client)
{
  FLAC__StreamDecoderInitStatus status = FLAC__stream_decoder_init_stream(pub, read, seek, tell,
                                         length, eof, write, metadata, error, client);
  if (status == FLAC__STREAM_DECODER_INIT_STATUS_OK) {
    decoder_data(pub)->ogg = true;
  }
  return status;
}

FLAC__StreamDecoderInitStatus FLAC__stream_decoder_init_ogg_FILE(FLAC__StreamDecoder *pub, FILE *file,
    FLAC__StreamDecoderWriteCallback write, FLAC__StreamDecoderMetadataCallback metadata,
    FLAC__StreamDecoderErrorCallback error, void *client)
{
  FLAC__StreamDecoderInitStatus status = FLAC__stream_decoder_init_FILE(pub, file, write, metadata, error, client);
  if (status == FLAC__STREAM_DECODER_INIT_STATUS_OK) {
    decoder_data(pub)->ogg = true;
  }
  return status;
}

FLAC__StreamDecoderInitStatus FLAC__stream_decoder_init_ogg_file(FLAC__StreamDecoder *pub, const char *filename,
    FLAC__StreamDecoderWriteCallback write, FLAC__StreamDecoderMetadataCallback metadata,
    FLAC__StreamDecoderErrorCallback error, void *client)
{
  FLAC__StreamDecoderInitStatus status = FLAC__stream_decoder_init_file(pub, filename, write, metadata, error, client);
  if (status == FLAC__STREAM_DECODER_INIT_STATUS_OK) {
    decoder_data(pub)->ogg = true;
  }
  return status;
}

FLAC__bool FLAC__stream_decoder_process_until_end_of_link(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  while (d->state != FLAC__STREAM_DECODER_END_OF_STREAM && d->state != FLAC__STREAM_DECODER_END_OF_LINK) {
    if (!FLAC__stream_decoder_process_single(pub)) {
      return false;
    }
  }
  return true;
}

FLAC__bool FLAC__stream_decoder_finish_link(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if (d->state != FLAC__STREAM_DECODER_END_OF_LINK) {
    return false;
  }
  bool ok = decoder_md5_matches(d);
  decoder_clear_link(d);
  if (d->ogg) {
    ogg_next(&d->ogg_input);
    decoder_rewind_buffer(d, d->ogg_input.offset);
  }
  d->link_number++;
  return ok;
}

FLAC__bool FLAC__stream_decoder_skip_single_link(FLAC__StreamDecoder *pub)
{
  Decoder *d = decoder_data(pub);
  if ((!d->chained && !d->ogg) || d->state == FLAC__STREAM_DECODER_UNINITIALIZED) {
    return false;
  }
  bool muted = d->suppress_callbacks;
  d->suppress_callbacks = true;
  bool ok = FLAC__stream_decoder_process_until_end_of_link(pub);
  d->suppress_callbacks = muted;
  if (ok && d->state == FLAC__STREAM_DECODER_END_OF_LINK) {
    return FLAC__stream_decoder_finish_link(pub);
  }
  return ok;
}

typedef struct FLAC__StreamEncoderPrivate {
  FLAC__StreamEncoderState state;
  uint32_t rate, channels, bits, blocksize, level, lpc, partition;
  FLAC__bool verify, subset, md5, mid_side, exhaustive;
  uint64_t estimate;
  cats_native_flac_stream_encoder native;
  FLAC__StreamEncoderWriteCallback write;
  FLAC__StreamEncoderSeekCallback seek;
  FLAC__StreamEncoderTellCallback tell;
  FLAC__StreamEncoderMetadataCallback metadata;
  FLAC__StreamEncoderProgressCallback progress;
  void *client;
  FILE *file;
  int32_t *pcm, *verified;
  int64_t *scratch;
  uint8_t *encoded;
  size_t capacity;
  unsigned used, min_frame, max_frame;
  FLAC__StreamMetadata **blocks;
  uint32_t num_blocks;
  FLAC__StreamMetadata *seektable;
  uint32_t next_seekpoint;
  uint64_t start, audio_offset, seektable_offset, offset, bytes;
  FLAC__bool active, seekable, ogg;
  uint32_t serial, sequence, pending_samples, pending_frame;
  uint64_t written_samples, pending_granule;
  uint16_t ogg_header_count;
  uint8_t *ogg_buffer, *pending;
  size_t ogg_capacity, pending_size, pending_capacity;
  uint64_t verify_sample;
  uint32_t verify_frame, verify_channel, verify_index;
  int32_t verify_expected, verify_got;
} Encoder;

static Encoder *encoder_data(const FLAC__StreamEncoder *pub)
{
  return pub->private_;
}

static void encoder_defaults(Encoder *e)
{
  e->state = FLAC__STREAM_ENCODER_UNINITIALIZED;
  e->rate = 44100;
  e->channels = 2;
  e->bits = 16;
  e->level = 5;
  e->lpc = 12;
  e->partition = 5;
  e->mid_side = e->subset = e->md5 = true;
}

FLAC__StreamEncoder *FLAC__stream_encoder_new(void)
{
  FLAC__StreamEncoder *pub = calloc(1, sizeof(*pub));
  if (pub) {
    Encoder *e = calloc(1, sizeof(*e));
    if (e) {
      encoder_defaults(e);
      pub->private_ = e;
      return pub;
    }
    free(pub);
  }
  return NULL;
}

static void delete_metadata(FLAC__StreamMetadata **blocks, uint32_t count)
{
  for (uint32_t i = 0; i < count; i++) {
    FLAC__metadata_object_delete(blocks[i]);
  }
  free(blocks);
}

static void encoder_release(Encoder *e)
{
  if (e->file && e->file != stdout) {
    fclose(e->file);
  }
  free(e->pcm);
  free(e->verified);
  free(e->scratch);
  free(e->encoded);
  free(e->ogg_buffer);
  free(e->pending);
  delete_metadata(e->blocks, e->num_blocks);
  memset(e, 0, sizeof(*e));
  encoder_defaults(e);
}

void FLAC__stream_encoder_delete(FLAC__StreamEncoder *pub)
{
  if (pub) {
    encoder_release(encoder_data(pub));
    free(pub->private_);
    free(pub);
  }
}

FLAC__bool FLAC__stream_encoder_set_metadata(FLAC__StreamEncoder *pub, FLAC__StreamMetadata **metadata, uint32_t count)
{
  Encoder *e = encoder_data(pub);
  if (e->state != FLAC__STREAM_ENCODER_UNINITIALIZED || (count && !metadata)) {
    return false;
  }
  FLAC__StreamMetadata **blocks = count ? calloc(count, sizeof(*blocks)) : NULL;
  if (count && !blocks) {
    return false;
  }
  for (uint32_t i = 0; i < count; i++) {
    if (!metadata[i] || !(blocks[i] = FLAC__metadata_object_clone(metadata[i]))) {
      delete_metadata(blocks, i);
      return false;
    }
  }
  delete_metadata(e->blocks, e->num_blocks);
  e->blocks = blocks;
  e->num_blocks = count;
  return true;
}

static FLAC__bool encoder_write(FLAC__StreamEncoder *pub, const uint8_t *data, size_t length,
                                uint32_t samples, uint32_t frame)
{
  Encoder *e = encoder_data(pub);
  if (e->write(pub, data, length, samples, frame, e->client) != FLAC__STREAM_ENCODER_WRITE_STATUS_OK) {
    e->state = e->file ? FLAC__STREAM_ENCODER_IO_ERROR : FLAC__STREAM_ENCODER_CLIENT_ERROR;
    return false;
  }
  e->offset += length;
  if (e->offset > e->bytes) {
    e->bytes = e->offset;
  }
  e->written_samples += samples;
  if (samples && e->progress) {
    uint64_t estimate = (e->estimate + e->blocksize - 1) / e->blocksize;
    e->progress(pub, e->bytes, e->written_samples, frame + 1,
                estimate > UINT32_MAX ? UINT32_MAX : (uint32_t)estimate, e->client);
  }
  return true;
}

static bool encoder_ogg_packet(FLAC__StreamEncoder *pub, const uint8_t *data, size_t bytes,
                               uint32_t *sequence, uint64_t granule, bool bos, bool eos, uint32_t samples, uint32_t frame)
{
  Encoder *e = encoder_data(pub);
  size_t segments = bytes / 255 + 1;
  size_t pages = (segments + 254) / 255;
  size_t needed = bytes + segments + 27 * pages;
  if (needed > e->ogg_capacity) {
    uint8_t *buffer = realloc(e->ogg_buffer, needed);
    if (!buffer) {
      e->state = FLAC__STREAM_ENCODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
    e->ogg_buffer = buffer;
    e->ogg_capacity = needed;
  }
  size_t written = 0;
  if (cats_native_ogg_flac__pages(data, bytes, e->serial, sequence, granule, bos, eos,
                                  e->ogg_buffer, e->ogg_capacity, &written)) {
    e->state = FLAC__STREAM_ENCODER_OGG_ERROR;
    return false;
  }
  return encoder_write(pub, e->ogg_buffer, written, samples, frame);
}

static bool encoder_ogg_streaminfo(FLAC__StreamEncoder *pub, const uint8_t header[42])
{
  Encoder *e = encoder_data(pub);
  uint8_t packet[OGG_FLAC_HEADER] = {0x7f, 'F', 'L', 'A', 'C', 1, 0};
  packet[7] = (uint8_t)(e->ogg_header_count >> 8);
  packet[8] = (uint8_t)e->ogg_header_count;
  memcpy(packet + 9, header, 42);
  uint32_t sequence = 0;
  return encoder_ogg_packet(pub, packet, sizeof(packet), &sequence, 0, true, false, 0, 0);
}

static bool encoder_ogg_queue(FLAC__StreamEncoder *pub, size_t bytes, uint32_t frame)
{
  Encoder *e = encoder_data(pub);
  if (e->pending_size && !encoder_ogg_packet(pub, e->pending, e->pending_size, &e->sequence,
      e->pending_granule, false, false, e->pending_samples, e->pending_frame)) {
    return false;
  }
  if (bytes > e->pending_capacity) {
    uint8_t *pending = realloc(e->pending, bytes);
    if (!pending) {
      e->state = FLAC__STREAM_ENCODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
    e->pending = pending;
    e->pending_capacity = bytes;
  }
  memcpy(e->pending, e->encoded, bytes);
  e->pending_size = bytes;
  e->pending_samples = e->used;
  e->pending_frame = frame;
  e->pending_granule = e->native.total_samples;
  return true;
}

static void write_ogg_u32(uint8_t *out, uint32_t num)
{
  for (unsigned i = 0; i < 4; i++) {
    out[i] = (uint8_t)(num >> (8 * i));
  }
}

static bool encoder_ogg_finish(FLAC__StreamEncoder *pub)
{
  Encoder *e = encoder_data(pub);
  if (e->pending_size) {
    return encoder_ogg_packet(pub, e->pending, e->pending_size, &e->sequence,
                              e->pending_granule, false, true, e->pending_samples, e->pending_frame);
  }
  /* An empty stream has no audio packet to carry the EOS flag. */
  uint8_t page[27] = {'O', 'g', 'g', 'S', 0, 4};
  write_ogg_u32(page + 14, e->serial);
  write_ogg_u32(page + 18, e->sequence++);
  write_ogg_u32(page + 22, cats_native_ogg_crc(page, sizeof(page)));
  return encoder_write(pub, page, sizeof(page), 0, 0);
}

typedef struct {
  uint8_t *p;
  size_t remaining;
  bool failed;
} MetadataOutput;

static void metadata_write(MetadataOutput *out, const void *data, size_t bytes)
{
  if (out->failed || !bytes) return;
  if (bytes > out->remaining || !data) {
    out->failed = true;
    return;
  }
  memcpy(out->p, data, bytes);
  out->p += bytes;
  out->remaining -= bytes;
}

static void metadata_zero(MetadataOutput *out, size_t bytes)
{
  if (out->failed || bytes > out->remaining) {
    out->failed = true;
    return;
  }
  memset(out->p, 0, bytes);
  out->p += bytes;
  out->remaining -= bytes;
}

static void metadata_be(MetadataOutput *out, uint64_t value, unsigned size)
{
  uint8_t buf[8];
  for (unsigned i = 0; i < size; i++) buf[size - i - 1] = (uint8_t)(value >> (8 * i));
  metadata_write(out, buf, size);
}

static void metadata_le32(MetadataOutput *out, uint32_t value)
{
  uint8_t buf[4];
  write_ogg_u32(buf, value);
  metadata_write(out, buf, sizeof(buf));
}

static void metadata_entry(MetadataOutput *out, FLAC__StreamMetadata_VorbisComment_Entry entry)
{
  metadata_le32(out, entry.length);
  metadata_write(out, entry.entry, entry.length);
}

static void metadata_string(MetadataOutput *out, const char *string)
{
  size_t size = string ? strlen(string) : 0;
  if (size > out->remaining) { out->failed = true; return; }
  metadata_be(out, size, 4);
  metadata_write(out, string, size);
}

static void metadata_streaminfo(MetadataOutput *out, const FLAC__StreamMetadata_StreamInfo *stream)
{
  metadata_be(out, stream->min_blocksize, 2);
  metadata_be(out, stream->max_blocksize, 2);
  metadata_be(out, stream->min_framesize, 3);
  metadata_be(out, stream->max_framesize, 3);
  uint64_t attributes = ((uint64_t)(stream->sample_rate & 0xfffffu) << 44) |
      ((uint64_t)((stream->channels - 1u) & 7u) << 41) |
      ((uint64_t)((stream->bits_per_sample - 1u) & 31u) << 36) |
      (stream->total_samples & FLAC_SAMPLE_LIMIT);
  metadata_be(out, attributes, 8);
  metadata_write(out, stream->md5sum, sizeof(stream->md5sum));
}

static void metadata_seektable(MetadataOutput *out, const FLAC__StreamMetadata_SeekTable *table)
{
  if (table->num_points > out->remaining / 18 || (table->num_points && !table->points)) {
    out->failed = true;
    return;
  }
  for (uint32_t i = 0; i < table->num_points; i++) {
    const FLAC__StreamMetadata_SeekPoint *point = table->points + i;
    metadata_be(out, point->sample_number, 8);
    metadata_be(out, point->stream_offset, 8);
    metadata_be(out, point->frame_samples, 2);
  }
}

static void metadata_vorbis_comment(MetadataOutput *out, const FLAC__StreamMetadata_VorbisComment *v)
{
  metadata_entry(out, v->vendor_string);
  metadata_le32(out, v->num_comments);
  if (v->num_comments > out->remaining / 4 || (v->num_comments && !v->comments)) {
    out->failed = true;
    return;
  }
  for (uint32_t i = 0; i < v->num_comments && !out->failed; i++) metadata_entry(out, v->comments[i]);
}

static void metadata_cuesheet(MetadataOutput *out, const FLAC__StreamMetadata_CueSheet *cue)
{
  if (cue->num_tracks > 255 || (cue->num_tracks && !cue->tracks)) {
    out->failed = true;
    return;
  }
  metadata_write(out, cue->media_catalog_number, 128);
  metadata_be(out, cue->lead_in, 8);
  metadata_be(out, cue->is_cd ? 128 : 0, 1);
  metadata_zero(out, 258);
  metadata_be(out, cue->num_tracks, 1);
  for (uint32_t i = 0; i < cue->num_tracks && !out->failed; i++) {
    const FLAC__StreamMetadata_CueSheet_Track *track = cue->tracks + i;
    metadata_be(out, track->offset, 8);
    metadata_be(out, track->number, 1);
    metadata_write(out, track->isrc, 12);
    metadata_be(out, (track->type << 7) | (track->pre_emphasis << 6), 1);
    metadata_zero(out, 13);
    metadata_be(out, track->num_indices, 1);
    if (track->num_indices && !track->indices) { out->failed = true; break; }
    for (unsigned j = 0; j < track->num_indices && !out->failed; j++) {
      metadata_be(out, track->indices[j].offset, 8);
      metadata_be(out, track->indices[j].number, 1);
      metadata_zero(out, 3);
    }
  }
}

static void metadata_picture(MetadataOutput *out, const FLAC__StreamMetadata_Picture *picture)
{
  metadata_be(out, picture->type, 4);
  metadata_string(out, picture->mime_type);
  metadata_string(out, (const char *)picture->description);
  metadata_be(out, picture->width, 4);
  metadata_be(out, picture->height, 4);
  metadata_be(out, picture->depth, 4);
  metadata_be(out, picture->colors, 4);
  metadata_be(out, picture->data_length, 4);
  metadata_write(out, picture->data, picture->data_length);
}

FLAC__byte *FLAC__metadata_object_get_raw(const FLAC__StreamMetadata *metadata)
{
  if (!metadata || metadata->length >= (1u << 24) || (unsigned)metadata->type > FLAC__MAX_METADATA_TYPE)
    return NULL;
  size_t size = metadata->length + FLAC__STREAM_METADATA_HEADER_LENGTH;
  uint8_t *data = malloc(size);
  if (!data) return NULL;
  MetadataOutput out = {data, size, false};
  metadata_be(&out, (metadata->is_last ? 128u : 0u) | metadata->type, 1);
  metadata_be(&out, metadata->length, 3);
  switch (metadata->type) {
    case FLAC__METADATA_TYPE_STREAMINFO:
      metadata_streaminfo(&out, &metadata->data.stream_info);
      break;
    case FLAC__METADATA_TYPE_PADDING:
      metadata_zero(&out, metadata->length);
      break;
    case FLAC__METADATA_TYPE_APPLICATION:
      metadata_write(&out, metadata->data.application.id, sizeof(metadata->data.application.id));
      if (!out.failed) metadata_write(&out, metadata->data.application.data, metadata->length - 4);
      break;
    case FLAC__METADATA_TYPE_SEEKTABLE:
      metadata_seektable(&out, &metadata->data.seek_table);
      break;
    case FLAC__METADATA_TYPE_VORBIS_COMMENT:
      metadata_vorbis_comment(&out, &metadata->data.vorbis_comment);
      metadata_zero(&out, out.remaining);
      break;
    case FLAC__METADATA_TYPE_CUESHEET:
      metadata_cuesheet(&out, &metadata->data.cue_sheet);
      break;
    case FLAC__METADATA_TYPE_PICTURE:
      metadata_picture(&out, &metadata->data.picture);
      break;
    default:
      metadata_write(&out, metadata->data.unknown.data, metadata->length);
      break;
  }
  if (out.failed || out.remaining) { free(data); return NULL; }
  return data;
}

static FLAC__bool encoder_write_metadata(FLAC__StreamEncoder *pub, const FLAC__StreamMetadata *metadata)
{
  Encoder *e = encoder_data(pub);
  uint8_t *data = FLAC__metadata_object_get_raw(metadata);
  if (!data) {
    e->state = FLAC__STREAM_ENCODER_FRAMING_ERROR;
    return false;
  }
  size_t bytes = metadata->length + FLAC__STREAM_METADATA_HEADER_LENGTH;
  bool ok = e->ogg ? encoder_ogg_packet(pub, data, bytes, &e->sequence, 0, false, false, 0, 0) :
                   encoder_write(pub, data, bytes, 0, 0);
  free(data);
  return ok;
}

static void seek_placeholder(FLAC__StreamMetadata_SeekPoint *point)
{
  *point = (FLAC__StreamMetadata_SeekPoint) {
    FLAC__STREAM_METADATA_SEEKPOINT_PLACEHOLDER, 0, 0
  };
}

static FLAC__StreamEncoderInitStatus validate_encoder(Encoder *e)
{
  if (e->channels < 1 || e->channels > FLAC__MAX_CHANNELS) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_NUMBER_OF_CHANNELS;
  }
  if (e->bits < 4 || e->bits > 32) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_BITS_PER_SAMPLE;
  }
  if (!e->rate || e->rate > 655350) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_SAMPLE_RATE;
  }
  uint32_t blocksize = e->blocksize ? e->blocksize : 4096;
  if (blocksize < 16 || blocksize > 65535) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_BLOCK_SIZE;
  }
  if (e->subset && (!FLAC__format_sample_rate_is_subset(e->rate) ||
                    !FLAC__format_blocksize_is_subset(blocksize, e->rate) ||
                    (e->bits != 8 && e->bits != 12 && e->bits != 16 && e->bits != 20 && e->bits != 24 && e->bits != 32))) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_NOT_STREAMABLE;
  }
  unsigned seek = 0, tags = 0;
  for (uint32_t i = 0; i < e->num_blocks; i++) {
    const FLAC__StreamMetadata *m = e->blocks[i];
    if (m->type == FLAC__METADATA_TYPE_STREAMINFO || (unsigned)m->type > FLAC__MAX_METADATA_TYPE ||
        m->length >= (1u << 24) ||
        (m->type == FLAC__METADATA_TYPE_SEEKTABLE &&
         (++seek > 1 || !FLAC__format_seektable_is_legal(&m->data.seek_table))) ||
        (m->type == FLAC__METADATA_TYPE_VORBIS_COMMENT && ++tags > 1)) {
      return FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_METADATA;
    }
  }
  return FLAC__STREAM_ENCODER_INIT_STATUS_OK;
}

static FLAC__bool encoder_header(FLAC__StreamEncoder *pub)
{
  Encoder *e = encoder_data(pub);
  uint8_t header[42];
  if (cats_native_flac_streaminfo(header, e->rate, e->channels, e->bits, e->ogg ? 0 : e->estimate, e->blocksize)) {
    return false;
  }
  FLAC__StreamMetadata *tags = NULL;
  for (uint32_t i = 0; i < e->num_blocks; i++) {
    if (e->blocks[i]->type == FLAC__METADATA_TYPE_VORBIS_COMMENT) {
      tags = e->blocks[i];
    }
  }
  uint32_t blocks = e->num_blocks + !tags;
  header[4] &= 127;
  if (e->ogg) {
    if (blocks > UINT16_MAX) {
      e->state = FLAC__STREAM_ENCODER_OGG_ERROR;
      return false;
    }
    e->ogg_header_count = (uint16_t)blocks;
    if (!encoder_ogg_streaminfo(pub, header)) {
      return false;
    }
    e->sequence = 1;
  } else if (!encoder_write(pub, header, 4, 0, 0) ||
             !encoder_write(pub, header + 4, sizeof(header) - 4, 0, 0)) {
    return false;
  }
  if (!tags) {
    FLAC__StreamMetadata *generated = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
    if (!generated) {
      e->state = FLAC__STREAM_ENCODER_MEMORY_ALLOCATION_ERROR;
      return false;
    }
    generated->is_last = --blocks == 0;
    FLAC__bool written = encoder_write_metadata(pub, generated);
    FLAC__metadata_object_delete(generated);
    if (!written) {
      return false;
    }
  } else if (e->ogg) {
    /* The first metadata packet after STREAMINFO is VORBIS_COMMENT. */
    tags->is_last = --blocks == 0;
    if (!encoder_write_metadata(pub, tags)) {
      return false;
    }
  }
  for (uint32_t i = 0; i < e->num_blocks; i++) {
    FLAC__StreamMetadata *m = e->blocks[i];
    if (e->ogg && m == tags) {
      continue;
    }
    m->is_last = --blocks == 0;
    if (m->type == FLAC__METADATA_TYPE_SEEKTABLE) {
      if (!e->ogg) {
        e->seektable_offset = e->offset;
        e->seektable = m;
      }
      if (e->ogg || !e->seekable) {
        for (uint32_t point = 0; point < m->data.seek_table.num_points; point++) {
          seek_placeholder(&m->data.seek_table.points[point]);
        }
      }
    }
    if (!encoder_write_metadata(pub, m)) {
      return false;
    }
  }
  e->audio_offset = e->offset;
  return true;
}

static FLAC__StreamEncoderInitStatus encoder_init(FLAC__StreamEncoder *pub,
    FLAC__StreamEncoderWriteCallback write, FLAC__StreamEncoderSeekCallback seek, FLAC__StreamEncoderTellCallback tell,
    FLAC__StreamEncoderMetadataCallback metadata, void *client, FILE *file, FLAC__StreamEncoderProgressCallback progress, bool ogg)
{
  Encoder *e = encoder_data(pub);
  if (e->state != FLAC__STREAM_ENCODER_UNINITIALIZED) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_ALREADY_INITIALIZED;
  }
  if (!write || (seek && !tell)) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_CALLBACKS;
  }
  FLAC__StreamEncoderInitStatus status = validate_encoder(e);
  if (status != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
    return status;
  }
  if (!e->blocksize) {
    e->blocksize = 4096;
  }
  unsigned flags = 0;
  if (e->level <= 1) {
    flags |= CATS_NATIVE_FLAC_ENCODE_FAST;
  }
  if (!e->mid_side) {
    flags |= CATS_NATIVE_FLAC_ENCODE_INDEPENDENT;
  }
  if (e->lpc) {
    flags |= CATS_NATIVE_FLAC_ENCODE_LPC;
  }
  if (e->partition) {
    flags |= CATS_NATIVE_FLAC_ENCODE_PARTITIONED;
  }
  if (e->level >= 3) {
    flags |= CATS_NATIVE_FLAC_ENCODE_WASTED;
  }
  if (e->exhaustive) {
    flags |= CATS_NATIVE_FLAC_ENCODE_EXACT;
  }
  size_t samples = (size_t)e->blocksize * e->channels;
  e->capacity = samples * 5 + 4096;
  e->pcm = malloc(samples * sizeof(*e->pcm));
  e->encoded = malloc(e->capacity);
  if (e->verify) {
    e->verified = malloc(samples * sizeof(*e->verified));
    e->scratch = malloc(samples * sizeof(*e->scratch));
  }
  if (!e->pcm || !e->encoded || (e->verify && (!e->verified || !e->scratch))) {
    e->state = FLAC__STREAM_ENCODER_MEMORY_ALLOCATION_ERROR;
    return FLAC__STREAM_ENCODER_INIT_STATUS_ENCODER_ERROR;
  }
  cats_native_flac_stream_init(&e->native, e->rate, e->channels, e->bits, e->blocksize, 0, flags);
  e->client = client;
  e->write = write;
  e->seek = seek;
  e->tell = tell;
  e->metadata = metadata;
  e->progress = progress;
  e->file = file;
  e->ogg = ogg;
  e->state = FLAC__STREAM_ENCODER_OK;
  if (seek) {
    FLAC__StreamEncoderTellStatus result = tell(pub, &e->start, client);
    if (result == FLAC__STREAM_ENCODER_TELL_STATUS_ERROR) {
      e->file = NULL;
      e->state = FLAC__STREAM_ENCODER_CLIENT_ERROR;
      return FLAC__STREAM_ENCODER_INIT_STATUS_ENCODER_ERROR;
    }
    e->seekable = result == FLAC__STREAM_ENCODER_TELL_STATUS_OK;
    e->offset = e->start;
  }
  if (!encoder_header(pub)) {
    e->file = NULL;
    return FLAC__STREAM_ENCODER_INIT_STATUS_ENCODER_ERROR;
  }
  e->active = true;
  return FLAC__STREAM_ENCODER_INIT_STATUS_OK;
}

FLAC__StreamEncoderInitStatus FLAC__stream_encoder_init_stream(FLAC__StreamEncoder *pub,
    FLAC__StreamEncoderWriteCallback write, FLAC__StreamEncoderSeekCallback seek, FLAC__StreamEncoderTellCallback tell,
    FLAC__StreamEncoderMetadataCallback metadata, void *client)
{
  return encoder_init(pub, write, seek, tell, metadata, client, NULL, NULL, false);
}

static FLAC__StreamEncoderWriteStatus encoder_write_file(const FLAC__StreamEncoder *pub, const uint8_t *buffer,
    size_t size, uint32_t samples, uint32_t frame, void *client)
{
  (void)samples;
  (void)frame;
  (void)client;
  return fwrite(buffer, 1, size, encoder_data(pub)->file) == size ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK :
         FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
}

static FLAC__StreamEncoderSeekStatus encoder_seek_file(const FLAC__StreamEncoder *pub, uint64_t offset, void *client)
{
  (void)client;
  if (offset > INT64_MAX) {
    return FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
  }
  if (!fseeko(encoder_data(pub)->file, (off_t)offset, SEEK_SET)) {
    return FLAC__STREAM_ENCODER_SEEK_STATUS_OK;
  }
  return errno == ESPIPE ? FLAC__STREAM_ENCODER_SEEK_STATUS_UNSUPPORTED : FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR;
}

static FLAC__StreamEncoderTellStatus encoder_tell_file(const FLAC__StreamEncoder *pub, uint64_t *offset, void *client)
{
  (void)client;
  off_t position = ftello(encoder_data(pub)->file);
  if (position < 0) {
    return errno == ESPIPE ? FLAC__STREAM_ENCODER_TELL_STATUS_UNSUPPORTED : FLAC__STREAM_ENCODER_TELL_STATUS_ERROR;
  }
  *offset = (uint64_t)position;
  return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
}

static FLAC__StreamEncoderInitStatus encoder_init_FILE(FLAC__StreamEncoder *pub, FILE *file,
    FLAC__StreamEncoderProgressCallback progress, void *client, bool ogg)
{
  if (encoder_data(pub)->state != FLAC__STREAM_ENCODER_UNINITIALIZED) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_ALREADY_INITIALIZED;
  }
  if (!file) {
    encoder_data(pub)->state = FLAC__STREAM_ENCODER_IO_ERROR;
    return FLAC__STREAM_ENCODER_INIT_STATUS_ENCODER_ERROR;
  }
  return encoder_init(pub, encoder_write_file, file == stdout ? NULL : encoder_seek_file,
                      file == stdout ? NULL : encoder_tell_file, NULL, client, file, progress, ogg);
}

static FLAC__StreamEncoderInitStatus encoder_init_filename(FLAC__StreamEncoder *pub, const char *filename,
    FLAC__StreamEncoderProgressCallback progress, void *client, bool ogg)
{
  Encoder *e = encoder_data(pub);
  if (e->state != FLAC__STREAM_ENCODER_UNINITIALIZED) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_ALREADY_INITIALIZED;
  }
  FLAC__StreamEncoderInitStatus status = validate_encoder(e);
  if (status != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
    return status;
  }
  FILE *file = filename ? fopen(filename, "wb") : stdout;
  status = encoder_init_FILE(pub, file, progress, client, ogg);
  if (file && file != stdout && status != FLAC__STREAM_ENCODER_INIT_STATUS_OK) {
    fclose(file);
  }
  return status;
}

FLAC__StreamEncoderInitStatus FLAC__stream_encoder_init_FILE(FLAC__StreamEncoder *pub, FILE *file,
    FLAC__StreamEncoderProgressCallback progress, void *client)
{
  return encoder_init_FILE(pub, file, progress, client, false);
}

FLAC__StreamEncoderInitStatus FLAC__stream_encoder_init_file(FLAC__StreamEncoder *pub, const char *filename,
    FLAC__StreamEncoderProgressCallback progress, void *client)
{
  return encoder_init_filename(pub, filename, progress, client, false);
}

static FLAC__bool encoder_verify(Encoder *e, size_t bytes, uint64_t first, uint32_t frame)
{
  if (!e->verify) {
    return true;
  }
  size_t capacity = (size_t)e->blocksize * e->channels, consumed;
  unsigned count;
  if (cats_native_flac_decode_frame(e->encoded, bytes, e->rate, e->bits, e->channels, e->scratch,
                                    capacity, e->verified, capacity, &count, &consumed) || count != e->used || consumed != bytes) {
    e->state = FLAC__STREAM_ENCODER_VERIFY_DECODER_ERROR;
    return false;
  }
  for (size_t i = 0; i < (size_t)count * e->channels; i++) {
    if (e->pcm[i] != e->verified[i]) {
      e->verify_sample = first + i / e->channels;
      e->verify_frame = frame;
      e->verify_channel = i % e->channels;
      e->verify_index = i / e->channels;
      e->verify_expected = e->pcm[i];
      e->verify_got = e->verified[i];
      e->state = FLAC__STREAM_ENCODER_VERIFY_MISMATCH_IN_AUDIO_DATA;
      return false;
    }
  }
  return true;
}

static void encoder_index(Encoder *e, uint64_t first)
{
  if (!e->seektable || !e->seekable) {
    return;
  }
  FLAC__StreamMetadata_SeekTable *table = &e->seektable->data.seek_table;
  FLAC__bool indexed = false;
  while (e->next_seekpoint < table->num_points &&
         table->points[e->next_seekpoint].sample_number < e->native.total_samples) {
    FLAC__StreamMetadata_SeekPoint *point = &table->points[e->next_seekpoint++];
    if (indexed) {
      seek_placeholder(point);
    } else {
      *point = (FLAC__StreamMetadata_SeekPoint) {
        first, e->offset - e->audio_offset, e->used
      };
      indexed = true;
    }
  }
}

static FLAC__bool encoder_frame(FLAC__StreamEncoder *pub)
{
  Encoder *e = encoder_data(pub);
  uint64_t first = e->native.total_samples;
  uint32_t frame = (uint32_t)e->native.blocks;
  size_t bytes;
  if (cats_native_flac_stream_push(&e->native, e->pcm, e->used, e->encoded, e->capacity, &bytes)) {
    e->state = FLAC__STREAM_ENCODER_FRAMING_ERROR;
    return false;
  }
  if (!encoder_verify(e, bytes, first, frame)) {
    return false;
  }
  if (!e->min_frame || bytes < e->min_frame) {
    e->min_frame = (unsigned)bytes;
  }
  if (bytes > e->max_frame) {
    e->max_frame = (unsigned)bytes;
  }
  encoder_index(e, first);
  bool written = e->ogg ? encoder_ogg_queue(pub, bytes, frame) :
                 encoder_write(pub, e->encoded, bytes, e->used, frame);
  if (!written) {
    return false;
  }
  e->used = 0;
  return true;
}

static FLAC__bool encoder_process(FLAC__StreamEncoder *pub, const int32_t *interleaved,
                                  const int32_t *const planes[], uint32_t samples)
{
  Encoder *e = encoder_data(pub);
  if (!e->active || e->state != FLAC__STREAM_ENCODER_OK ||
      (samples && !interleaved && !planes) || (uint64_t)e->native.total_samples + e->used + samples > FLAC_SAMPLE_LIMIT) {
    return false;
  }
  if (planes) {
    for (unsigned c = 0; c < e->channels; c++) {
      if (samples && !planes[c]) {
        return false;
      }
    }
  }
  size_t offset = 0;
  while (samples) {
    uint32_t count = e->blocksize - e->used;
    if (count > samples) {
      count = samples;
    }
    int32_t *out = e->pcm + (size_t)e->used * e->channels;
    if (interleaved) {
      memcpy(out, interleaved + offset * e->channels, (size_t)count * e->channels * sizeof(*out));
    } else {
      for (uint32_t i = 0; i < count; i++) {
        for (unsigned c = 0; c < e->channels; c++) {
          *out++ = planes[c][offset + i];
        }
      }
    }
    offset += count;
    e->used += count;
    samples -= count;
    if (e->used == e->blocksize && !encoder_frame(pub)) {
      return false;
    }
  }
  return true;
}

FLAC__bool FLAC__stream_encoder_process(FLAC__StreamEncoder *pub, const int32_t *const buffer[], uint32_t samples)
{
  return encoder_process(pub, NULL, buffer, samples);
}

FLAC__bool FLAC__stream_encoder_process_interleaved(FLAC__StreamEncoder *pub, const int32_t *buffer, uint32_t samples)
{
  return encoder_process(pub, buffer, NULL, samples);
}

static FLAC__bool encoder_jump(FLAC__StreamEncoder *pub, uint64_t position)
{
  Encoder *e = encoder_data(pub);
  if (e->seek(pub, position, e->client) != FLAC__STREAM_ENCODER_SEEK_STATUS_OK) {
    e->state = FLAC__STREAM_ENCODER_IO_ERROR;
    return false;
  }
  e->offset = position;
  return true;
}

static FLAC__bool encoder_finalize(FLAC__StreamEncoder *pub)
{
  Encoder *e = encoder_data(pub);
  uint8_t header[42];
  if (cats_native_flac_stream_finish(&e->native, header)) {
    return false;
  }
  for (unsigned i = 0; i < 3; i++) {
    header[12 + i] = (uint8_t)(e->min_frame >> ((2 - i) * 8));
    header[15 + i] = (uint8_t)(e->max_frame >> ((2 - i) * 8));
  }
  if (!e->md5) {
    memset(header + 26, 0, 16);
  }
  header[4] &= 127;
  if (e->ogg && !encoder_ogg_finish(pub)) {
    return false;
  }
  if (e->seekable) {
    uint64_t end = e->offset;
    if (!encoder_jump(pub, e->start + (e->ogg ? 0 : 4))) {
      return false;
    }
    if (e->ogg ? !encoder_ogg_streaminfo(pub, header) :
        !encoder_write(pub, header + 4, sizeof(header) - 4, 0, 0)) {
      return false;
    }
    if (e->seektable) {
      FLAC__StreamMetadata_SeekTable *table = &e->seektable->data.seek_table;
      for (uint32_t i = e->next_seekpoint; i < table->num_points; i++) {
        seek_placeholder(&table->points[i]);
      }
      FLAC__format_seektable_sort(table);
      if (!encoder_jump(pub, e->seektable_offset) || !encoder_write_metadata(pub, e->seektable)) {
        return false;
      }
    }
    if (!encoder_jump(pub, end)) {
      return false;
    }
  }
  if (e->metadata) {
    FLAC__StreamMetadata block = {0};
    block.type = FLAC__METADATA_TYPE_STREAMINFO;
    block.length = FLAC__STREAM_METADATA_STREAMINFO_LENGTH;
    cats_flac_read_streaminfo(header + 8, &block.data.stream_info);
    e->metadata(pub, &block, e->client);
  }
  return !e->file || !fflush(e->file);
}

FLAC__bool FLAC__stream_encoder_finish(FLAC__StreamEncoder *pub)
{
  Encoder *e = encoder_data(pub);
  FLAC__bool ok = e->state == FLAC__STREAM_ENCODER_UNINITIALIZED ||
                  (e->active && e->state == FLAC__STREAM_ENCODER_OK &&
                   (!e->used || encoder_frame(pub)) && encoder_finalize(pub));
  encoder_release(e);
  return ok;
}

FLAC__StreamEncoderState FLAC__stream_encoder_get_state(const FLAC__StreamEncoder *pub)
{
  return encoder_data(pub)->state;
}

const char *FLAC__stream_encoder_get_resolved_state_string(const FLAC__StreamEncoder *pub)
{
  return FLAC__StreamEncoderStateString[FLAC__stream_encoder_get_state(pub)];
}

FLAC__StreamDecoderState FLAC__stream_encoder_get_verify_decoder_state(const FLAC__StreamEncoder *pub)
{
  const Encoder *e = encoder_data(pub);
  if (!e->verify || !e->active) {
    return FLAC__STREAM_DECODER_UNINITIALIZED;
  }
  return e->state == FLAC__STREAM_ENCODER_VERIFY_DECODER_ERROR ? FLAC__STREAM_DECODER_ABORTED :
         FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC;
}

void FLAC__stream_encoder_get_verify_decoder_error_stats(const FLAC__StreamEncoder *pub,
    uint64_t *absolute, uint32_t *frame, uint32_t *channel, uint32_t *sample, int32_t *expected, int32_t *got)
{
  const Encoder *e = encoder_data(pub);
  if (absolute) *absolute = e->verify_sample;
  if (frame) *frame = e->verify_frame;
  if (channel) *channel = e->verify_channel;
  if (sample) *sample = e->verify_index;
  if (expected) *expected = e->verify_expected;
  if (got) *got = e->verify_got;
}

#define ENCODER_SETTING(type, name, field, condition, value) \
  FLAC_API FLAC__bool FLAC__stream_encoder_set_##name(FLAC__StreamEncoder *pub, type requested) \
  { \
    Encoder *e = encoder_data(pub); \
    if (e->state != FLAC__STREAM_ENCODER_UNINITIALIZED || !(condition)) return false; \
    e->field = (value); \
    return true; \
  } \
  FLAC_API type FLAC__stream_encoder_get_##name(const FLAC__StreamEncoder *pub) \
  { \
    return encoder_data(pub)->field; \
  }
ENCODER_SETTING(uint32_t, channels, channels, true, requested)
ENCODER_SETTING(uint32_t, bits_per_sample, bits, true, requested)
ENCODER_SETTING(uint32_t, sample_rate, rate, true, requested)
ENCODER_SETTING(uint32_t, blocksize, blocksize, true, requested)
ENCODER_SETTING(uint64_t, total_samples_estimate, estimate, requested <= FLAC_SAMPLE_LIMIT, requested)
ENCODER_SETTING(uint32_t, max_lpc_order, lpc, requested == 0 || requested == 12, requested)
ENCODER_SETTING(uint32_t, max_residual_partition_order, partition, requested == 0 || requested == 5, requested)
ENCODER_SETTING(FLAC__bool, verify, verify, true, !!requested)
ENCODER_SETTING(FLAC__bool, streamable_subset, subset, true, !!requested)
ENCODER_SETTING(FLAC__bool, do_md5, md5, true, !!requested)
ENCODER_SETTING(FLAC__bool, do_mid_side_stereo, mid_side, true, !!requested)
ENCODER_SETTING(FLAC__bool, do_exhaustive_model_search, exhaustive, true, !!requested)
#undef ENCODER_SETTING

FLAC__bool FLAC__stream_encoder_set_compression_level(FLAC__StreamEncoder *pub, uint32_t level)
{
  Encoder *e = encoder_data(pub);
  if (e->state != FLAC__STREAM_ENCODER_UNINITIALIZED) {
    return false;
  }
  e->level = level > 8 ? 8 : level;
  e->lpc = level >= 3 ? 12 : 0;
  e->partition = level >= 2 ? 5 : 0;
  e->mid_side = level >= 2;
  e->exhaustive = level >= 8;
  return true;
}

#define ENCODER_FIXED_SETTING(type, name) \
  FLAC__bool FLAC__stream_encoder_set_##name(FLAC__StreamEncoder *pub, type value) \
  { \
    return encoder_data(pub)->state == FLAC__STREAM_ENCODER_UNINITIALIZED && !value; \
  } \
  type FLAC__stream_encoder_get_##name(const FLAC__StreamEncoder *pub) \
  { \
    (void)pub; \
    return 0; \
  }
ENCODER_FIXED_SETTING(FLAC__bool, loose_mid_side_stereo)
ENCODER_FIXED_SETTING(FLAC__bool, do_qlp_coeff_prec_search)
ENCODER_FIXED_SETTING(FLAC__bool, do_escape_coding)
ENCODER_FIXED_SETTING(FLAC__bool, limit_min_bitrate)
ENCODER_FIXED_SETTING(uint32_t, qlp_coeff_precision)
ENCODER_FIXED_SETTING(uint32_t, min_residual_partition_order)
ENCODER_FIXED_SETTING(uint32_t, rice_parameter_search_dist)
#undef ENCODER_FIXED_SETTING

FLAC__bool FLAC__stream_encoder_set_apodization(FLAC__StreamEncoder *pub, const char *value)
{
  return encoder_data(pub)->state == FLAC__STREAM_ENCODER_UNINITIALIZED && (!value || !*value);
}

FLAC__bool FLAC__stream_encoder_set_ogg_serial_number(FLAC__StreamEncoder *pub, long value)
{
  Encoder *e = encoder_data(pub);
  if (e->state != FLAC__STREAM_ENCODER_UNINITIALIZED) {
    return false;
  }
  e->serial = (uint32_t)value;
  return true;
}

uint32_t FLAC__stream_encoder_set_num_threads(FLAC__StreamEncoder *pub, uint32_t threads)
{
  if (encoder_data(pub)->state != FLAC__STREAM_ENCODER_UNINITIALIZED) {
    return FLAC__STREAM_ENCODER_SET_NUM_THREADS_ALREADY_INITIALIZED;
  }
  return threads <= 1 ? FLAC__STREAM_ENCODER_SET_NUM_THREADS_OK :
         FLAC__STREAM_ENCODER_SET_NUM_THREADS_NOT_COMPILED_WITH_MULTITHREADING_ENABLED;
}

uint32_t FLAC__stream_encoder_get_num_threads(const FLAC__StreamEncoder *pub)
{
  (void)pub;
  return 1;
}

FLAC_API FLAC__bool FLAC__stream_encoder_disable_instruction_set(FLAC__StreamEncoder *pub, FLAC__bool value)
{
  (void)value;
  return encoder_data(pub)->state == FLAC__STREAM_ENCODER_UNINITIALIZED;
}

/* The native planner always retains these fallbacks for lossless output. */
#define ENCODER_CAN_KEEP_SUBFRAME(name) \
  FLAC_API FLAC__bool FLAC__stream_encoder_disable_##name##_subframes(FLAC__StreamEncoder *pub, FLAC__bool value) \
  { \
    return encoder_data(pub)->state == FLAC__STREAM_ENCODER_UNINITIALIZED && !value; \
  }
ENCODER_CAN_KEEP_SUBFRAME(constant)
ENCODER_CAN_KEEP_SUBFRAME(fixed)
ENCODER_CAN_KEEP_SUBFRAME(verbatim)
#undef ENCODER_CAN_KEEP_SUBFRAME

FLAC__StreamEncoderInitStatus FLAC__stream_encoder_init_ogg_stream(FLAC__StreamEncoder *pub,
    FLAC__StreamEncoderReadCallback read, FLAC__StreamEncoderWriteCallback write,
    FLAC__StreamEncoderSeekCallback seek, FLAC__StreamEncoderTellCallback tell,
    FLAC__StreamEncoderMetadataCallback metadata, void *client)
{
  if (encoder_data(pub)->state != FLAC__STREAM_ENCODER_UNINITIALIZED) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_ALREADY_INITIALIZED;
  }
  if (seek && !read) {
    return FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_CALLBACKS;
  }
  return encoder_init(pub, write, seek, tell, metadata, client, NULL, NULL, true);
}

FLAC__StreamEncoderInitStatus FLAC__stream_encoder_init_ogg_FILE(FLAC__StreamEncoder *pub, FILE *file,
    FLAC__StreamEncoderProgressCallback progress, void *client)
{
  return encoder_init_FILE(pub, file, progress, client, true);
}

FLAC__StreamEncoderInitStatus FLAC__stream_encoder_init_ogg_file(FLAC__StreamEncoder *pub, const char *filename,
    FLAC__StreamEncoderProgressCallback progress, void *client)
{
  return encoder_init_filename(pub, filename, progress, client, true);
}

const char * const FLAC__StreamDecoderStateString[] = {
  "FLAC__STREAM_DECODER_SEARCH_FOR_METADATA",
  "FLAC__STREAM_DECODER_READ_METADATA",
  "FLAC__STREAM_DECODER_SEARCH_FOR_FRAME_SYNC",
  "FLAC__STREAM_DECODER_READ_FRAME",
  "FLAC__STREAM_DECODER_END_OF_STREAM",
  "FLAC__STREAM_DECODER_OGG_ERROR",
  "FLAC__STREAM_DECODER_SEEK_ERROR",
  "FLAC__STREAM_DECODER_ABORTED",
  "FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR",
  "FLAC__STREAM_DECODER_UNINITIALIZED",
  "FLAC__STREAM_DECODER_END_OF_LINK",
};

const char * const FLAC__StreamDecoderInitStatusString[] = {
  "FLAC__STREAM_DECODER_INIT_STATUS_OK",
  "FLAC__STREAM_DECODER_INIT_STATUS_UNSUPPORTED_CONTAINER",
  "FLAC__STREAM_DECODER_INIT_STATUS_INVALID_CALLBACKS",
  "FLAC__STREAM_DECODER_INIT_STATUS_MEMORY_ALLOCATION_ERROR",
  "FLAC__STREAM_DECODER_INIT_STATUS_ERROR_OPENING_FILE",
  "FLAC__STREAM_DECODER_INIT_STATUS_ALREADY_INITIALIZED",
};

const char * const FLAC__StreamDecoderReadStatusString[] = {
  "FLAC__STREAM_DECODER_READ_STATUS_CONTINUE",
  "FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM",
  "FLAC__STREAM_DECODER_READ_STATUS_ABORT",
  "FLAC__STREAM_DECODER_READ_STATUS_END_OF_LINK",
};

const char * const FLAC__StreamDecoderSeekStatusString[] = {
  "FLAC__STREAM_DECODER_SEEK_STATUS_OK",
  "FLAC__STREAM_DECODER_SEEK_STATUS_ERROR",
  "FLAC__STREAM_DECODER_SEEK_STATUS_UNSUPPORTED",
};

const char * const FLAC__StreamDecoderTellStatusString[] = {
  "FLAC__STREAM_DECODER_TELL_STATUS_OK",
  "FLAC__STREAM_DECODER_TELL_STATUS_ERROR",
  "FLAC__STREAM_DECODER_TELL_STATUS_UNSUPPORTED",
};

const char * const FLAC__StreamDecoderLengthStatusString[] = {
  "FLAC__STREAM_DECODER_LENGTH_STATUS_OK",
  "FLAC__STREAM_DECODER_LENGTH_STATUS_ERROR",
  "FLAC__STREAM_DECODER_LENGTH_STATUS_UNSUPPORTED",
};

const char * const FLAC__StreamDecoderWriteStatusString[] = {
  "FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE",
  "FLAC__STREAM_DECODER_WRITE_STATUS_ABORT",
};

const char * const FLAC__StreamDecoderErrorStatusString[] = {
  "FLAC__STREAM_DECODER_ERROR_STATUS_LOST_SYNC",
  "FLAC__STREAM_DECODER_ERROR_STATUS_BAD_HEADER",
  "FLAC__STREAM_DECODER_ERROR_STATUS_FRAME_CRC_MISMATCH",
  "FLAC__STREAM_DECODER_ERROR_STATUS_UNPARSEABLE_STREAM",
  "FLAC__STREAM_DECODER_ERROR_STATUS_BAD_METADATA",
  "FLAC__STREAM_DECODER_ERROR_STATUS_OUT_OF_BOUNDS",
  "FLAC__STREAM_DECODER_ERROR_STATUS_MISSING_FRAME",
};

const char * const FLAC__StreamEncoderStateString[] = {
  "FLAC__STREAM_ENCODER_OK",
  "FLAC__STREAM_ENCODER_UNINITIALIZED",
  "FLAC__STREAM_ENCODER_OGG_ERROR",
  "FLAC__STREAM_ENCODER_VERIFY_DECODER_ERROR",
  "FLAC__STREAM_ENCODER_VERIFY_MISMATCH_IN_AUDIO_DATA",
  "FLAC__STREAM_ENCODER_CLIENT_ERROR",
  "FLAC__STREAM_ENCODER_IO_ERROR",
  "FLAC__STREAM_ENCODER_FRAMING_ERROR",
  "FLAC__STREAM_ENCODER_MEMORY_ALLOCATION_ERROR",
};

const char * const FLAC__StreamEncoderInitStatusString[] = {
  "FLAC__STREAM_ENCODER_INIT_STATUS_OK",
  "FLAC__STREAM_ENCODER_INIT_STATUS_ENCODER_ERROR",
  "FLAC__STREAM_ENCODER_INIT_STATUS_UNSUPPORTED_CONTAINER",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_CALLBACKS",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_NUMBER_OF_CHANNELS",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_BITS_PER_SAMPLE",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_SAMPLE_RATE",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_BLOCK_SIZE",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_MAX_LPC_ORDER",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_QLP_COEFF_PRECISION",
  "FLAC__STREAM_ENCODER_INIT_STATUS_BLOCK_SIZE_TOO_SMALL_FOR_LPC_ORDER",
  "FLAC__STREAM_ENCODER_INIT_STATUS_NOT_STREAMABLE",
  "FLAC__STREAM_ENCODER_INIT_STATUS_INVALID_METADATA",
  "FLAC__STREAM_ENCODER_INIT_STATUS_ALREADY_INITIALIZED",
};

const char * const FLAC__StreamEncoderReadStatusString[] = {
  "FLAC__STREAM_ENCODER_READ_STATUS_CONTINUE",
  "FLAC__STREAM_ENCODER_READ_STATUS_END_OF_STREAM",
  "FLAC__STREAM_ENCODER_READ_STATUS_ABORT",
  "FLAC__STREAM_ENCODER_READ_STATUS_UNSUPPORTED",
};

const char * const FLAC__StreamEncoderWriteStatusString[] = {
  "FLAC__STREAM_ENCODER_WRITE_STATUS_OK",
  "FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR",
};

const char * const FLAC__StreamEncoderSeekStatusString[] = {
  "FLAC__STREAM_ENCODER_SEEK_STATUS_OK",
  "FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR",
  "FLAC__STREAM_ENCODER_SEEK_STATUS_UNSUPPORTED",
};

const char * const FLAC__StreamEncoderTellStatusString[] = {
  "FLAC__STREAM_ENCODER_TELL_STATUS_OK",
  "FLAC__STREAM_ENCODER_TELL_STATUS_ERROR",
  "FLAC__STREAM_ENCODER_TELL_STATUS_UNSUPPORTED",
};

/* ------------------------------------------------------------------ */
/* Metadata editing: simple iterator (level 1), chain/iterator (level 2) */
/* ------------------------------------------------------------------ */

typedef FLAC__Metadata_ChainStatus ChainStatus;
typedef FLAC__Metadata_SimpleIteratorStatus SimpleStatus;

const char *const FLAC__Metadata_SimpleIteratorStatusString[] = {
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_ILLEGAL_INPUT",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_ERROR_OPENING_FILE",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_NOT_A_FLAC_FILE",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_NOT_WRITABLE",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_BAD_METADATA",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_READ_ERROR",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_SEEK_ERROR",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_WRITE_ERROR",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_RENAME_ERROR",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_UNLINK_ERROR",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_MEMORY_ALLOCATION_ERROR",
  "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_INTERNAL_ERROR"};

const char *const FLAC__Metadata_ChainStatusString[] = {
  "FLAC__METADATA_CHAIN_STATUS_OK",
  "FLAC__METADATA_CHAIN_STATUS_ILLEGAL_INPUT",
  "FLAC__METADATA_CHAIN_STATUS_ERROR_OPENING_FILE",
  "FLAC__METADATA_CHAIN_STATUS_NOT_A_FLAC_FILE",
  "FLAC__METADATA_CHAIN_STATUS_NOT_WRITABLE",
  "FLAC__METADATA_CHAIN_STATUS_BAD_METADATA",
  "FLAC__METADATA_CHAIN_STATUS_READ_ERROR",
  "FLAC__METADATA_CHAIN_STATUS_SEEK_ERROR",
  "FLAC__METADATA_CHAIN_STATUS_WRITE_ERROR",
  "FLAC__METADATA_CHAIN_STATUS_RENAME_ERROR",
  "FLAC__METADATA_CHAIN_STATUS_UNLINK_ERROR",
  "FLAC__METADATA_CHAIN_STATUS_MEMORY_ALLOCATION_ERROR",
  "FLAC__METADATA_CHAIN_STATUS_INTERNAL_ERROR",
  "FLAC__METADATA_CHAIN_STATUS_INVALID_CALLBACKS",
  "FLAC__METADATA_CHAIN_STATUS_READ_WRITE_MISMATCH",
  "FLAC__METADATA_CHAIN_STATUS_WRONG_WRITE_CALL"};

/* The simple iterator and chain share the numeric values of their common
 * statuses, so one set of helpers can report either. */
#define ST_OK 0
#define ST_ILLEGAL 1
#define ST_OPEN 2
#define ST_NOT_FLAC 3
#define ST_NOT_WRITABLE 4
#define ST_BAD 5
#define ST_READ 6
#define ST_SEEK 7
#define ST_WRITE 8
#define ST_RENAME 9
#define ST_UNLINK 10
#define ST_MEMORY 11
#define ST_INTERNAL 12
#define ST_INVALID_CALLBACKS 13
#define ST_MISMATCH 14
#define ST_WRONG_CALL 15

/* ---- I/O abstraction over stdio files and user callbacks ---- */

typedef struct {
  FLAC__IOHandle handle;
  FLAC__IOCallbacks cb;
} Io;

static size_t stdio_read(void *p, size_t s, size_t n, FLAC__IOHandle h) { return fread(p, s, n, (FILE *)h); }
static size_t stdio_write(const void *p, size_t s, size_t n, FLAC__IOHandle h) { return fwrite(p, s, n, (FILE *)h); }
static int stdio_seek(FLAC__IOHandle h, FLAC__int64 off, int whence) { return fseeko((FILE *)h, (off_t)off, whence); }
static FLAC__int64 stdio_tell(FLAC__IOHandle h) { return (FLAC__int64)ftello((FILE *)h); }
static int stdio_eof(FLAC__IOHandle h) { return feof((FILE *)h); }
static int stdio_close(FLAC__IOHandle h) { return fclose((FILE *)h); }

static Io stdio_io(FILE *f)
{
  Io io = {f, {stdio_read, stdio_write, stdio_seek, stdio_tell, stdio_eof, stdio_close}};
  return io;
}

static bool io_read(Io *io, void *buf, size_t n)
{
  return n == 0 || (io->cb.read && io->cb.read(buf, 1, n, io->handle) == n);
}

static bool io_write(Io *io, const void *buf, size_t n)
{
  return n == 0 || (io->cb.write && io->cb.write(buf, 1, n, io->handle) == n);
}

static bool io_seek(Io *io, int64_t off, int whence)
{
  return io->cb.seek && io->cb.seek(io->handle, off, whence) == 0;
}

static int64_t io_tell(Io *io) { return io->cb.tell ? io->cb.tell(io->handle) : -1; }

/* Copies from the current read position to end of stream. */
static bool io_copy_rest(Io *in, Io *out, int64_t limit)
{
  uint8_t buf[16384];
  while (limit != 0) {
    size_t want = sizeof(buf);
    if (limit > 0 && (int64_t)want > limit) want = (size_t)limit;
    size_t got = in->cb.read(buf, 1, want, in->handle);
    if (got && !io_write(out, buf, got)) return false;
    if (limit > 0) limit -= (int64_t)got;
    if (got < want) return limit <= 0;
  }
  return true;
}

/* Skips an ID3v2 tag if present and positions at the byte after "fLaC".
 * Returns a status; *first receives the offset of the first block header. */
static int locate_blocks(Io *io, int64_t *first)
{
  uint8_t h[10];
  if (!io_read(io, h, 4)) return ST_READ;
  if (!memcmp(h, "ID3", 3)) {
    if (!io_read(io, h + 4, 6)) return ST_READ;
    int64_t size = ((int64_t)(h[6] & 127) << 21) | ((int64_t)(h[7] & 127) << 14) |
                   ((int64_t)(h[8] & 127) << 7) | (h[9] & 127);
    if (h[5] & 0x10) size += 10;
    if (!io_seek(io, size, SEEK_CUR)) return ST_SEEK;
    if (!io_read(io, h, 4)) return ST_READ;
  }
  if (memcmp(h, "fLaC", 4)) return ST_NOT_FLAC;
  *first = io_tell(io);
  return *first < 0 ? ST_SEEK : ST_OK;
}

typedef struct {
  FLAC__MetadataType type;
  bool last;
  uint32_t length;
} BlockHeader;

static bool parse_header(const uint8_t *h, BlockHeader *out)
{
  out->last = (h[0] & 128) != 0;
  if ((h[0] & 127) == 127) return false;
  out->type = (FLAC__MetadataType)(h[0] & 127);
  out->length = ((uint32_t)h[1] << 16) | ((uint32_t)h[2] << 8) | h[3];
  return true;
}

/* Reads a block body at the current position and parses it. */
static Metadata *load_block(Io *io, const BlockHeader *hdr, int *status)
{
  uint8_t *body = malloc(hdr->length ? hdr->length : 1);
  Metadata *block = calloc(1, sizeof(*block));
  *status = ST_OK;
  if (!body || !block) {
    *status = ST_MEMORY;
  } else if (!io_read(io, body, hdr->length)) {
    *status = ST_READ;
  } else {
    block->type = hdr->type;
    block->is_last = hdr->last;
    block->length = hdr->length;
    if (cats_flac_parse_metadata(body, block) != FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) *status = ST_BAD;
  }
  free(body);
  if (*status != ST_OK) {
    free(block);
    return NULL;
  }
  return block;
}

static Metadata *padding_block(uint32_t length, bool last)
{
  Metadata *p = FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING);
  if (p) {
    p->length = length;
    p->is_last = last;
  }
  return p;
}

static uint8_t *raw_block(Metadata *block, bool last, size_t *size)
{
  block->is_last = last;
  uint8_t *raw = FLAC__metadata_object_get_raw(block);
  if (raw) *size = (size_t)block->length + 4;
  return raw;
}

/* ================= Level 2: chain ================= */

typedef struct Node {
  struct Node *prev, *next;
  Metadata *data;
} Node;

struct FLAC__Metadata_Chain {
  char *filename;
  bool callbacks, ogg;
  Io io;
  Node *head, *tail;
  int64_t first_offset, initial_length;
  ChainStatus status;
};

struct FLAC__Metadata_Iterator {
  FLAC__Metadata_Chain *chain;
  Node *current;
};

FLAC__Metadata_Chain *FLAC__metadata_chain_new(void) { return calloc(1, sizeof(FLAC__Metadata_Chain)); }

static void chain_clear(FLAC__Metadata_Chain *c)
{
  for (Node *n = c->head, *next; n; n = next) {
    next = n->next;
    FLAC__metadata_object_delete(n->data);
    free(n);
  }
  c->head = c->tail = NULL;
  free(c->filename);
  c->filename = NULL;
  c->callbacks = c->ogg = false;
  c->first_offset = c->initial_length = 0;
}

void FLAC__metadata_chain_delete(FLAC__Metadata_Chain *c)
{
  if (!c) return;
  chain_clear(c);
  free(c);
}

FLAC__Metadata_ChainStatus FLAC__metadata_chain_status(FLAC__Metadata_Chain *c)
{
  ChainStatus s = c->status;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  return s;
}

static bool node_link(FLAC__Metadata_Chain *c, Node *after, Metadata *data)
{
  Node *n = calloc(1, sizeof(*n));
  if (!n) return false;
  n->data = data;
  n->prev = after;
  n->next = after ? after->next : c->head;
  if (n->prev) n->prev->next = n; else c->head = n;
  if (n->next) n->next->prev = n; else c->tail = n;
  return true;
}

static void node_unlink(FLAC__Metadata_Chain *c, Node *n)
{
  if (n->prev) n->prev->next = n->next; else c->head = n->next;
  if (n->next) n->next->prev = n->prev; else c->tail = n->prev;
}

static int64_t chain_total(const FLAC__Metadata_Chain *c)
{
  int64_t total = 0;
  for (const Node *n = c->head; n; n = n->next) total += 4 + (int64_t)n->data->length;
  return total;
}

static bool chain_read_native(FLAC__Metadata_Chain *c, Io *io)
{
  chain_clear(c);
  int st = locate_blocks(io, &c->first_offset);
  uint8_t h[4];
  BlockHeader hdr;
  int64_t total = 0;
  for (bool last = false; st == ST_OK && !last;) {
    if (!io_read(io, h, 4)) { st = ST_READ; break; }
    if (!parse_header(h, &hdr) || (!c->head && hdr.type != FLAC__METADATA_TYPE_STREAMINFO)) { st = ST_BAD; break; }
    Metadata *block = load_block(io, &hdr, &st);
    if (!block) break;
    if (!node_link(c, c->tail, block)) {
      FLAC__metadata_object_delete(block);
      st = ST_MEMORY;
      break;
    }
    total += 4 + (int64_t)hdr.length;
    last = hdr.last;
  }
  if (st != ST_OK) {
    chain_clear(c);
    c->status = (ChainStatus)st;
    return false;
  }
  c->initial_length = total;
  return true;
}

typedef struct {
  Io *io;
  FLAC__Metadata_Chain *chain;
  bool failed;
} OggRead;

static FLAC__StreamDecoderReadStatus ogg_read_cb(const FLAC__StreamDecoder *d, FLAC__byte buffer[], size_t *bytes, void *user)
{
  (void)d;
  OggRead *o = user;
  if (!*bytes) return FLAC__STREAM_DECODER_READ_STATUS_ABORT;
  size_t got = o->io->cb.read(buffer, 1, *bytes, o->io->handle);
  *bytes = got;
  if (got) return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
  return FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
}

static FLAC__StreamDecoderWriteStatus ogg_write_cb(const FLAC__StreamDecoder *d, const FLAC__Frame *f, const FLAC__int32 *const b[], void *u)
{
  (void)d; (void)f; (void)b; (void)u;
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static void ogg_metadata_cb(const FLAC__StreamDecoder *d, const FLAC__StreamMetadata *m, void *user)
{
  (void)d;
  OggRead *o = user;
  if (o->failed) return;
  Metadata *copy = FLAC__metadata_object_clone(m);
  if (!copy || !node_link(o->chain, o->chain->tail, copy)) {
    FLAC__metadata_object_delete(copy);
    o->failed = true;
  }
}

static void ogg_error_cb(const FLAC__StreamDecoder *d, FLAC__StreamDecoderErrorStatus s, void *user)
{
  (void)d; (void)s;
  ((OggRead *)user)->failed = true;
}

static bool chain_read_ogg_io(FLAC__Metadata_Chain *c, Io *io)
{
  chain_clear(c);
  OggRead o = {io, c, false};
  FLAC__StreamDecoder *d = FLAC__stream_decoder_new();
  if (!d) { c->status = FLAC__METADATA_CHAIN_STATUS_MEMORY_ALLOCATION_ERROR; return false; }
  FLAC__stream_decoder_set_metadata_respond_all(d);
  bool ok = FLAC__stream_decoder_init_ogg_stream(d, ogg_read_cb, NULL, NULL, NULL, NULL, ogg_write_cb,
                                                 ogg_metadata_cb, ogg_error_cb, &o) == FLAC__STREAM_DECODER_INIT_STATUS_OK;
  if (ok) ok = FLAC__stream_decoder_process_until_end_of_metadata(d) && !o.failed;
  FLAC__stream_decoder_delete(d);
  if (ok && (!c->head || c->head->data->type != FLAC__METADATA_TYPE_STREAMINFO)) ok = false;
  if (!ok) {
    chain_clear(c);
    c->status = FLAC__METADATA_CHAIN_STATUS_NOT_A_FLAC_FILE;
    return false;
  }
  c->ogg = true;
  return true;
}

static bool chain_read_file(FLAC__Metadata_Chain *c, const char *filename, bool ogg)
{
  FILE *f = fopen(filename, "rb");
  if (!f) { c->status = FLAC__METADATA_CHAIN_STATUS_ERROR_OPENING_FILE; return false; }
  Io io = stdio_io(f);
  bool ok = ogg ? chain_read_ogg_io(c, &io) : chain_read_native(c, &io);
  fclose(f);
  if (ok) {
    c->filename = strdup(filename);
    c->ogg = ogg;
    if (!c->filename) {
      chain_clear(c);
      c->status = FLAC__METADATA_CHAIN_STATUS_MEMORY_ALLOCATION_ERROR;
      return false;
    }
  }
  return ok;
}

FLAC__bool FLAC__metadata_chain_read(FLAC__Metadata_Chain *c, const char *filename)
{
  if (!c || !filename) return false;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  return chain_read_file(c, filename, false);
}

FLAC__bool FLAC__metadata_chain_read_ogg(FLAC__Metadata_Chain *c, const char *filename)
{
  if (!c || !filename) return false;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  return chain_read_file(c, filename, true);
}

static bool chain_read_callbacks(FLAC__Metadata_Chain *c, FLAC__IOHandle handle, FLAC__IOCallbacks cb, bool ogg)
{
  if (!c) return false;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  if (!cb.read || (!ogg && (!cb.seek || !cb.tell))) {
    c->status = FLAC__METADATA_CHAIN_STATUS_INVALID_CALLBACKS;
    return false;
  }
  Io io = {handle, cb};
  if (!(ogg ? chain_read_ogg_io(c, &io) : chain_read_native(c, &io))) return false;
  c->callbacks = true;
  c->ogg = ogg;
  c->io = io;
  return true;
}

FLAC__bool FLAC__metadata_chain_read_with_callbacks(FLAC__Metadata_Chain *c, FLAC__IOHandle handle, FLAC__IOCallbacks cb)
{
  return chain_read_callbacks(c, handle, cb, false);
}

FLAC__bool FLAC__metadata_chain_read_ogg_with_callbacks(FLAC__Metadata_Chain *c, FLAC__IOHandle handle, FLAC__IOCallbacks cb)
{
  return chain_read_callbacks(c, handle, cb, true);
}

/* Decides how a chain of the current size fits the space it was read from.
 * Returns true when it can be written in place; with `apply`, the trailing
 * padding is adjusted (or created) so the size matches exactly. */
static bool plan_in_place(FLAC__Metadata_Chain *c, bool use_padding, bool apply)
{
  int64_t now = chain_total(c), old = c->initial_length;
  if (now == old) return true;
  if (!use_padding || !c->tail) return false;
  Metadata *last = c->tail->data;
  bool pad = last->type == FLAC__METADATA_TYPE_PADDING;
  if (now > old) {
    int64_t d = now - old;
    if (!pad || (int64_t)last->length < d) return false;
    if (apply) last->length -= (uint32_t)d;
    return true;
  }
  int64_t d = old - now;
  if (pad) {
    if (apply) last->length += (uint32_t)d;
    return true;
  }
  if (d < 4) return false;
  if (apply) {
    Metadata *p = padding_block((uint32_t)(d - 4), true);
    if (!p || !node_link(c, c->tail, p)) {
      FLAC__metadata_object_delete(p);
      return false;
    }
  }
  return true;
}

FLAC__bool FLAC__metadata_chain_check_if_tempfile_needed(FLAC__Metadata_Chain *c, FLAC__bool use_padding)
{
  if (!c) return true;
  return !plan_in_place(c, use_padding, false);
}

static bool chain_emit(FLAC__Metadata_Chain *c, Io *out)
{
  for (Node *n = c->head; n; n = n->next) {
    size_t size;
    uint8_t *raw = raw_block(n->data, n == c->tail, &size);
    if (!raw) { c->status = FLAC__METADATA_CHAIN_STATUS_MEMORY_ALLOCATION_ERROR; return false; }
    bool ok = io_write(out, raw, size);
    free(raw);
    if (!ok) { c->status = FLAC__METADATA_CHAIN_STATUS_WRITE_ERROR; return false; }
  }
  return true;
}

/* Writes the whole stream: bytes before the blocks, the chain, then the audio. */
static bool chain_rewrite(FLAC__Metadata_Chain *c, Io *in, Io *out)
{
  if (!io_seek(in, 0, SEEK_SET)) { c->status = FLAC__METADATA_CHAIN_STATUS_SEEK_ERROR; return false; }
  if (!io_copy_rest(in, out, c->first_offset)) { c->status = FLAC__METADATA_CHAIN_STATUS_WRITE_ERROR; return false; }
  if (!chain_emit(c, out)) return false;
  if (!io_seek(in, c->first_offset + c->initial_length, SEEK_SET)) {
    c->status = FLAC__METADATA_CHAIN_STATUS_SEEK_ERROR;
    return false;
  }
  if (!io_copy_rest(in, out, -1)) { c->status = FLAC__METADATA_CHAIN_STATUS_WRITE_ERROR; return false; }
  return true;
}

static void chain_committed(FLAC__Metadata_Chain *c)
{
  c->initial_length = chain_total(c);
}

static void restore_stats(const char *path, const struct stat *st)
{
  struct utimbuf t = {st->st_atime, st->st_mtime};
  utime(path, &t);
  if (chown(path, st->st_uid, st->st_gid)) { /* not permitted: keep the current owner */ }
}

FLAC__bool FLAC__metadata_chain_write(FLAC__Metadata_Chain *c, FLAC__bool use_padding, FLAC__bool preserve)
{
  if (!c) return false;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  if (c->callbacks) { c->status = FLAC__METADATA_CHAIN_STATUS_READ_WRITE_MISMATCH; return false; }
  if (c->ogg || !c->filename) { c->status = FLAC__METADATA_CHAIN_STATUS_NOT_WRITABLE; return false; }
  struct stat st;
  bool have_stat = stat(c->filename, &st) == 0;
  if (plan_in_place(c, use_padding, false)) {
    plan_in_place(c, use_padding, true);
    FILE *f = fopen(c->filename, "r+b");
    if (!f) { c->status = FLAC__METADATA_CHAIN_STATUS_ERROR_OPENING_FILE; return false; }
    Io io = stdio_io(f);
    bool ok = io_seek(&io, c->first_offset, SEEK_SET);
    if (!ok) c->status = FLAC__METADATA_CHAIN_STATUS_SEEK_ERROR;
    ok = ok && chain_emit(c, &io);
    if (fclose(f) && ok) { c->status = FLAC__METADATA_CHAIN_STATUS_WRITE_ERROR; ok = false; }
    if (ok) chain_committed(c);
    if (ok && preserve && have_stat) restore_stats(c->filename, &st);
    return ok;
  }
  size_t len = strlen(c->filename);
  char *tmp = malloc(len + 32);
  if (!tmp) { c->status = FLAC__METADATA_CHAIN_STATUS_MEMORY_ALLOCATION_ERROR; return false; }
  snprintf(tmp, len + 32, "%s.metadata_edit.XXXXXX", c->filename);
  int fd = mkstemp(tmp);
  FILE *src = fopen(c->filename, "rb"), *dst = fd >= 0 ? fdopen(fd, "wb") : NULL;
  bool ok = false;
  if (!src || !dst) {
    c->status = FLAC__METADATA_CHAIN_STATUS_ERROR_OPENING_FILE;
  } else {
    Io in = stdio_io(src), out = stdio_io(dst);
    ok = chain_rewrite(c, &in, &out);
  }
  if (src) fclose(src);
  if (dst && fclose(dst) && ok) { c->status = FLAC__METADATA_CHAIN_STATUS_WRITE_ERROR; ok = false; }
  if (ok && have_stat) fchmodat(AT_FDCWD, tmp, st.st_mode & 07777, 0);
  if (ok && rename(tmp, c->filename)) { c->status = FLAC__METADATA_CHAIN_STATUS_RENAME_ERROR; ok = false; }
  if (!ok && fd >= 0) unlink(tmp);
  free(tmp);
  if (ok) {
    chain_committed(c);
    if (preserve && have_stat) restore_stats(c->filename, &st);
  }
  return ok;
}

FLAC__bool FLAC__metadata_chain_write_new_file(FLAC__Metadata_Chain *c, const char *filename, FLAC__bool use_padding)
{
  if (!c || !filename) return false;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  if (c->callbacks) { c->status = FLAC__METADATA_CHAIN_STATUS_READ_WRITE_MISMATCH; return false; }
  if (c->ogg || !c->filename) { c->status = FLAC__METADATA_CHAIN_STATUS_NOT_WRITABLE; return false; }
  if (plan_in_place(c, use_padding, false)) plan_in_place(c, use_padding, true);
  FILE *src = fopen(c->filename, "rb"), *dst = fopen(filename, "wb");
  bool ok = false;
  if (!src || !dst) {
    c->status = FLAC__METADATA_CHAIN_STATUS_ERROR_OPENING_FILE;
  } else {
    Io in = stdio_io(src), out = stdio_io(dst);
    ok = chain_rewrite(c, &in, &out);
  }
  if (src) fclose(src);
  if (dst && fclose(dst) && ok) { c->status = FLAC__METADATA_CHAIN_STATUS_WRITE_ERROR; ok = false; }
  if (!ok && dst) unlink(filename);
  return ok;
}

FLAC__bool FLAC__metadata_chain_write_with_callbacks(FLAC__Metadata_Chain *c, FLAC__bool use_padding, FLAC__IOHandle handle, FLAC__IOCallbacks cb)
{
  if (!c) return false;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  if (!cb.write || !cb.seek) { c->status = FLAC__METADATA_CHAIN_STATUS_INVALID_CALLBACKS; return false; }
  if (!c->callbacks) { c->status = FLAC__METADATA_CHAIN_STATUS_READ_WRITE_MISMATCH; return false; }
  if (c->ogg) { c->status = FLAC__METADATA_CHAIN_STATUS_NOT_WRITABLE; return false; }
  if (!plan_in_place(c, use_padding, false)) { c->status = FLAC__METADATA_CHAIN_STATUS_WRONG_WRITE_CALL; return false; }
  plan_in_place(c, use_padding, true);
  Io io = {handle, cb};
  if (!io_seek(&io, c->first_offset, SEEK_SET)) { c->status = FLAC__METADATA_CHAIN_STATUS_SEEK_ERROR; return false; }
  if (!chain_emit(c, &io)) return false;
  chain_committed(c);
  return true;
}

FLAC__bool FLAC__metadata_chain_write_with_callbacks_and_tempfile(FLAC__Metadata_Chain *c, FLAC__bool use_padding,
    FLAC__IOHandle handle, FLAC__IOCallbacks cb, FLAC__IOHandle temp_handle, FLAC__IOCallbacks temp_cb)
{
  if (!c) return false;
  c->status = FLAC__METADATA_CHAIN_STATUS_OK;
  if (!cb.read || !cb.seek || !cb.eof || !temp_cb.write) { c->status = FLAC__METADATA_CHAIN_STATUS_INVALID_CALLBACKS; return false; }
  if (!c->callbacks) { c->status = FLAC__METADATA_CHAIN_STATUS_READ_WRITE_MISMATCH; return false; }
  if (c->ogg) { c->status = FLAC__METADATA_CHAIN_STATUS_NOT_WRITABLE; return false; }
  if (plan_in_place(c, use_padding, false)) plan_in_place(c, use_padding, true);
  Io in = {handle, cb}, out = {temp_handle, temp_cb};
  if (!chain_rewrite(c, &in, &out)) return false;
  chain_committed(c);
  return true;
}

static void merge_run(FLAC__Metadata_Chain *c, Node *a)
{
  while (a->next && a->next->data->type == FLAC__METADATA_TYPE_PADDING) {
    Node *b = a->next;
    a->data->length += 4 + b->data->length;
    node_unlink(c, b);
    FLAC__metadata_object_delete(b->data);
    free(b);
  }
}

void FLAC__metadata_chain_merge_padding(FLAC__Metadata_Chain *c)
{
  for (Node *n = c ? c->head : NULL; n; n = n->next)
    if (n->data->type == FLAC__METADATA_TYPE_PADDING) merge_run(c, n);
}

void FLAC__metadata_chain_sort_padding(FLAC__Metadata_Chain *c)
{
  if (!c) return;
  int64_t total = 0;
  uint32_t count = 0;
  for (Node *n = c->head, *next; n; n = next) {
    next = n->next;
    if (n->data->type != FLAC__METADATA_TYPE_PADDING) continue;
    total += 4 + (int64_t)n->data->length;
    count++;
    node_unlink(c, n);
    FLAC__metadata_object_delete(n->data);
    free(n);
  }
  if (!count) return;
  Metadata *p = padding_block((uint32_t)(total - 4), true);
  if (!p || !node_link(c, c->tail, p)) FLAC__metadata_object_delete(p);
}

/* ---- level 2 iterator ---- */

FLAC__Metadata_Iterator *FLAC__metadata_iterator_new(void) { return calloc(1, sizeof(FLAC__Metadata_Iterator)); }
void FLAC__metadata_iterator_delete(FLAC__Metadata_Iterator *it) { free(it); }

void FLAC__metadata_iterator_init(FLAC__Metadata_Iterator *it, FLAC__Metadata_Chain *c)
{
  it->chain = c;
  it->current = c->head;
}

FLAC__bool FLAC__metadata_iterator_next(FLAC__Metadata_Iterator *it)
{
  if (!it->current || !it->current->next) return false;
  it->current = it->current->next;
  return true;
}

FLAC__bool FLAC__metadata_iterator_prev(FLAC__Metadata_Iterator *it)
{
  if (!it->current || !it->current->prev) return false;
  it->current = it->current->prev;
  return true;
}

FLAC__MetadataType FLAC__metadata_iterator_get_block_type(const FLAC__Metadata_Iterator *it)
{
  return it->current->data->type;
}

FLAC__StreamMetadata *FLAC__metadata_iterator_get_block(FLAC__Metadata_Iterator *it)
{
  return it->current->data;
}

FLAC__bool FLAC__metadata_iterator_set_block(FLAC__Metadata_Iterator *it, FLAC__StreamMetadata *block)
{
  if (!block || !it->current || (it->current->prev == NULL) != (block->type == FLAC__METADATA_TYPE_STREAMINFO))
    return false;
  FLAC__metadata_object_delete(it->current->data);
  it->current->data = block;
  return true;
}

FLAC__bool FLAC__metadata_iterator_delete_block(FLAC__Metadata_Iterator *it, FLAC__bool replace_with_padding)
{
  Node *n = it->current;
  if (!n || !n->prev) return false; /* the STREAMINFO block stays */
  if (replace_with_padding) {
    Metadata *p = padding_block(n->data->length, n->data->is_last);
    if (!p) return false;
    FLAC__metadata_object_delete(n->data);
    n->data = p;
  } else {
    node_unlink(it->chain, n);
    FLAC__metadata_object_delete(n->data);
    it->current = n->prev;
    free(n);
    return true;
  }
  it->current = n->prev;
  return true;
}

static bool iterator_insert(FLAC__Metadata_Iterator *it, FLAC__StreamMetadata *block, bool before)
{
  if (!block || !it->current || block->type == FLAC__METADATA_TYPE_STREAMINFO) return false;
  if (before && !it->current->prev) return false;
  Node *after = before ? it->current->prev : it->current;
  if (!node_link(it->chain, after, block)) return false;
  it->current = after->next;
  return true;
}

FLAC__bool FLAC__metadata_iterator_insert_block_before(FLAC__Metadata_Iterator *it, FLAC__StreamMetadata *block)
{
  return iterator_insert(it, block, true);
}

FLAC__bool FLAC__metadata_iterator_insert_block_after(FLAC__Metadata_Iterator *it, FLAC__StreamMetadata *block)
{
  return iterator_insert(it, block, false);
}

/* ================= Level 1: simple iterator ================= */

struct FLAC__Metadata_SimpleIterator {
  FILE *file;
  char *filename;
  bool writable, preserve, have_stat;
  struct stat stat;
  SimpleStatus status;
  int64_t first_offset, offset;
  uint32_t index;
  BlockHeader hdr;
};

FLAC__Metadata_SimpleIterator *FLAC__metadata_simple_iterator_new(void)
{
  return calloc(1, sizeof(FLAC__Metadata_SimpleIterator));
}

static void simple_close(FLAC__Metadata_SimpleIterator *it)
{
  if (it->file) fclose(it->file);
  it->file = NULL;
}

void FLAC__metadata_simple_iterator_delete(FLAC__Metadata_SimpleIterator *it)
{
  if (!it) return;
  simple_close(it);
  free(it->filename);
  free(it);
}

FLAC__Metadata_SimpleIteratorStatus FLAC__metadata_simple_iterator_status(FLAC__Metadata_SimpleIterator *it)
{
  SimpleStatus s = it->status;
  it->status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK;
  return s;
}

static bool it_fail(FLAC__Metadata_SimpleIterator *it, int st)
{
  it->status = (SimpleStatus)st;
  return false;
}

/* Reads the header at it->offset into it->hdr. */
static bool it_load(FLAC__Metadata_SimpleIterator *it)
{
  Io io = stdio_io(it->file);
  uint8_t h[4];
  if (!io_seek(&io, it->offset, SEEK_SET)) return it_fail(it, ST_SEEK);
  if (!io_read(&io, h, 4)) return it_fail(it, ST_READ);
  if (!parse_header(h, &it->hdr)) return it_fail(it, ST_BAD);
  return true;
}

FLAC__bool FLAC__metadata_simple_iterator_init(FLAC__Metadata_SimpleIterator *it, const char *filename,
                                               FLAC__bool read_only, FLAC__bool preserve)
{
  simple_close(it);
  free(it->filename);
  it->filename = strdup(filename);
  it->status = FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK;
  it->preserve = preserve;
  it->have_stat = stat(filename, &it->stat) == 0;
  if (!it->filename) return it_fail(it, ST_MEMORY);
  it->file = fopen(filename, read_only ? "rb" : "r+b");
  if (!it->file) return it_fail(it, ST_OPEN);
  it->writable = !read_only;
  Io io = stdio_io(it->file);
  int st = locate_blocks(&io, &it->first_offset);
  if (st != ST_OK) {
    simple_close(it);
    return it_fail(it, st);
  }
  it->offset = it->first_offset;
  it->index = 0;
  if (!it_load(it)) {
    simple_close(it);
    return false;
  }
  if (it->hdr.type != FLAC__METADATA_TYPE_STREAMINFO) {
    simple_close(it);
    return it_fail(it, ST_NOT_FLAC);
  }
  return true;
}

FLAC__bool FLAC__metadata_simple_iterator_is_writable(const FLAC__Metadata_SimpleIterator *it) { return it->writable; }
FLAC__bool FLAC__metadata_simple_iterator_is_last(const FLAC__Metadata_SimpleIterator *it) { return it->hdr.last; }
off_t FLAC__metadata_simple_iterator_get_block_offset(const FLAC__Metadata_SimpleIterator *it) { return (off_t)it->offset; }
FLAC__MetadataType FLAC__metadata_simple_iterator_get_block_type(const FLAC__Metadata_SimpleIterator *it) { return it->hdr.type; }
uint32_t FLAC__metadata_simple_iterator_get_block_length(const FLAC__Metadata_SimpleIterator *it) { return it->hdr.length; }

FLAC__bool FLAC__metadata_simple_iterator_next(FLAC__Metadata_SimpleIterator *it)
{
  if (it->hdr.last) return false;
  int64_t saved = it->offset;
  BlockHeader saved_hdr = it->hdr;
  it->offset += 4 + (int64_t)it->hdr.length;
  if (!it_load(it)) {
    it->offset = saved;
    it->hdr = saved_hdr;
    return false;
  }
  it->index++;
  return true;
}

/* Moves to block number `index` by walking from the first block. */
static bool it_goto(FLAC__Metadata_SimpleIterator *it, uint32_t index)
{
  it->offset = it->first_offset;
  it->index = 0;
  if (!it_load(it)) return false;
  while (it->index < index) {
    it->offset += 4 + (int64_t)it->hdr.length;
    if (!it_load(it)) return false;
    it->index++;
  }
  return true;
}

FLAC__bool FLAC__metadata_simple_iterator_prev(FLAC__Metadata_SimpleIterator *it)
{
  if (!it->index) return false;
  return it_goto(it, it->index - 1);
}

FLAC__bool FLAC__metadata_simple_iterator_get_application_id(FLAC__Metadata_SimpleIterator *it, FLAC__byte *id)
{
  if (it->hdr.type != FLAC__METADATA_TYPE_APPLICATION) return it_fail(it, ST_ILLEGAL);
  Io io = stdio_io(it->file);
  if (!io_seek(&io, it->offset + 4, SEEK_SET)) return it_fail(it, ST_SEEK);
  return io_read(&io, id, 4) || it_fail(it, ST_READ);
}

FLAC__StreamMetadata *FLAC__metadata_simple_iterator_get_block(FLAC__Metadata_SimpleIterator *it)
{
  Io io = stdio_io(it->file);
  int st;
  if (!io_seek(&io, it->offset + 4, SEEK_SET)) {
    it_fail(it, ST_SEEK);
    return NULL;
  }
  Metadata *block = load_block(&io, &it->hdr, &st);
  if (!block) it_fail(it, st);
  return block;
}

/* Replaces `old_len` bytes at `start` with `data`. Equal sizes are written in
 * place; otherwise the file is rebuilt through a temporary file. `patch_at`
 * (when >= 0) is the offset of a block header whose last-block flag is set
 * to `patch_last` as part of the same edit. */
static bool it_splice(FLAC__Metadata_SimpleIterator *it, int64_t start, int64_t old_len,
                      const uint8_t *data, size_t n, int64_t patch_at, bool patch_last)
{
  Io io = stdio_io(it->file);
  uint8_t patched = 0;
  if (patch_at >= 0) {
    if (!io_seek(&io, patch_at, SEEK_SET)) return it_fail(it, ST_SEEK);
    if (!io_read(&io, &patched, 1)) return it_fail(it, ST_READ);
    patched = (uint8_t)((patched & 127) | (patch_last ? 128 : 0));
  }
  if ((int64_t)n == old_len) {
    if (patch_at >= 0 && (!io_seek(&io, patch_at, SEEK_SET) || !io_write(&io, &patched, 1))) return it_fail(it, ST_WRITE);
    if (!io_seek(&io, start, SEEK_SET) || !io_write(&io, data, n)) return it_fail(it, ST_WRITE);
    return fflush(it->file) == 0 || it_fail(it, ST_WRITE);
  }
  size_t len = strlen(it->filename);
  char *tmp = malloc(len + 32);
  if (!tmp) return it_fail(it, ST_MEMORY);
  snprintf(tmp, len + 32, "%s.metadata_edit.XXXXXX", it->filename);
  int fd = mkstemp(tmp);
  FILE *dst = fd >= 0 ? fdopen(fd, "wb") : NULL;
  bool ok = dst != NULL;
  if (!ok) it_fail(it, ST_OPEN);
  Io out = stdio_io(dst ? dst : stdout);
  if (ok && !io_seek(&io, 0, SEEK_SET)) ok = it_fail(it, ST_SEEK);
  if (ok && patch_at >= 0 && patch_at < start) {
    ok = io_copy_rest(&io, &out, patch_at) && io_write(&out, &patched, 1) && io_seek(&io, patch_at + 1, SEEK_SET) &&
         io_copy_rest(&io, &out, start - patch_at - 1);
  } else if (ok) {
    ok = io_copy_rest(&io, &out, start);
  }
  if (ok) ok = io_write(&out, data, n) && io_seek(&io, start + old_len, SEEK_SET) && io_copy_rest(&io, &out, -1);
  if (!ok && it->status == FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) it_fail(it, ST_WRITE);
  if (dst && fclose(dst) && ok) ok = it_fail(it, ST_WRITE);
  if (ok) {
    fclose(it->file);
    it->file = NULL;
    if (it->have_stat) fchmodat(AT_FDCWD, tmp, it->stat.st_mode & 07777, 0);
    if (rename(tmp, it->filename)) {
      ok = it_fail(it, ST_RENAME);
      unlink(tmp);
    }
    it->file = fopen(it->filename, "r+b");
    if (!it->file) ok = it_fail(it, ST_OPEN);
  } else if (fd >= 0) {
    unlink(tmp);
  }
  free(tmp);
  return ok;
}

static void it_finish(FLAC__Metadata_SimpleIterator *it)
{
  if (it->preserve && it->have_stat && it->file) {
    fflush(it->file);
    restore_stats(it->filename, &it->stat);
  }
}

/* Reads the header of the block after the current one, if any. */
static bool it_peek_next(FLAC__Metadata_SimpleIterator *it, BlockHeader *next, int64_t *offset)
{
  if (it->hdr.last) return false;
  Io io = stdio_io(it->file);
  uint8_t h[4];
  *offset = it->offset + 4 + (int64_t)it->hdr.length;
  return io_seek(&io, *offset, SEEK_SET) && io_read(&io, h, 4) && parse_header(h, next);
}

static void it_adopt(FLAC__Metadata_SimpleIterator *it, int64_t offset, uint32_t index, const Metadata *block, bool last)
{
  it->offset = offset;
  it->index = index;
  it->hdr.type = block->type;
  it->hdr.length = block->length;
  it->hdr.last = last;
}

FLAC__bool FLAC__metadata_simple_iterator_set_block(FLAC__Metadata_SimpleIterator *it, FLAC__StreamMetadata *block, FLAC__bool use_padding)
{
  if (!block || !it->writable) return it_fail(it, it->writable ? ST_ILLEGAL : ST_NOT_WRITABLE);
  if ((it->hdr.type == FLAC__METADATA_TYPE_STREAMINFO) != (block->type == FLAC__METADATA_TYPE_STREAMINFO))
    return it_fail(it, ST_ILLEGAL);
  int64_t old_total = 4 + (int64_t)it->hdr.length, new_total = 4 + (int64_t)block->length;
  bool last = it->hdr.last;
  int64_t region = old_total;
  size_t size = 0, pad_size = 0;
  uint8_t *raw = NULL, *pad = NULL;
  Metadata *tail = NULL;
  BlockHeader next;
  int64_t next_off;
  if (use_padding && new_total < old_total && old_total - new_total >= 4) {
    tail = padding_block((uint32_t)(old_total - new_total - 4), last);
    last = false;
  } else if (use_padding && new_total > old_total && it_peek_next(it, &next, &next_off) &&
             next.type == FLAC__METADATA_TYPE_PADDING) {
    int64_t need = new_total - old_total, avail = 4 + (int64_t)next.length;
    if (avail == need) {
      region += avail;
      last = next.last;
    } else if (avail - need >= 4) {
      region += avail;
      tail = padding_block((uint32_t)(avail - need - 4), next.last);
      last = false;
    }
  }
  raw = raw_block(block, last, &size);
  if (tail) pad = raw_block(tail, tail->is_last, &pad_size);
  bool ok = raw && (!tail || pad);
  uint8_t *all = ok ? malloc(size + pad_size) : NULL;
  if (all) {
    memcpy(all, raw, size);
    if (pad) memcpy(all + size, pad, pad_size);
  }
  free(raw);
  free(pad);
  FLAC__metadata_object_delete(tail);
  if (!all) return it_fail(it, ST_MEMORY);
  ok = it_splice(it, it->offset, region, all, size + pad_size, -1, false);
  free(all);
  if (!ok) return false;
  it_adopt(it, it->offset, it->index, block, last);
  it_finish(it);
  return true;
}

FLAC__bool FLAC__metadata_simple_iterator_insert_block_after(FLAC__Metadata_SimpleIterator *it, FLAC__StreamMetadata *block, FLAC__bool use_padding)
{
  if (!it->writable) return it_fail(it, ST_NOT_WRITABLE);
  if (!block || block->type == FLAC__METADATA_TYPE_STREAMINFO) return it_fail(it, ST_ILLEGAL);
  int64_t new_total = 4 + (int64_t)block->length;
  int64_t after = it->offset + 4 + (int64_t)it->hdr.length;
  BlockHeader next;
  int64_t next_off;
  size_t size = 0, pad_size = 0;
  uint8_t *raw, *pad = NULL;
  if (use_padding && it_peek_next(it, &next, &next_off) && next.type == FLAC__METADATA_TYPE_PADDING &&
      (4 + (int64_t)next.length == new_total || 4 + (int64_t)next.length - new_total >= 4)) {
    int64_t avail = 4 + (int64_t)next.length;
    bool exact = avail == new_total;
    raw = raw_block(block, exact ? next.last : false, &size);
    if (!exact) {
      Metadata *p = padding_block((uint32_t)(avail - new_total - 4), next.last);
      if (p) pad = raw_block(p, next.last, &pad_size);
      FLAC__metadata_object_delete(p);
      if (!pad) { free(raw); return it_fail(it, ST_MEMORY); }
    }
    if (!raw) { free(pad); return it_fail(it, ST_MEMORY); }
    uint8_t *all = malloc(size + pad_size);
    if (!all) { free(raw); free(pad); return it_fail(it, ST_MEMORY); }
    memcpy(all, raw, size);
    if (pad) memcpy(all + size, pad, pad_size);
    free(raw);
    free(pad);
    bool ok = it_splice(it, next_off, avail, all, size + pad_size, -1, false);
    free(all);
    if (!ok) return false;
    it_adopt(it, next_off, it->index + 1, block, exact ? next.last : false);
    it_finish(it);
    return true;
  }
  bool was_last = it->hdr.last;
  raw = raw_block(block, was_last, &size);
  if (!raw) return it_fail(it, ST_MEMORY);
  bool ok = it_splice(it, after, 0, raw, size, was_last ? it->offset : -1, false);
  free(raw);
  if (!ok) return false;
  it_adopt(it, after, it->index + 1, block, was_last);
  it_finish(it);
  return true;
}

FLAC__bool FLAC__metadata_simple_iterator_delete_block(FLAC__Metadata_SimpleIterator *it, FLAC__bool use_padding)
{
  if (!it->writable) return it_fail(it, ST_NOT_WRITABLE);
  if (!it->index) return it_fail(it, ST_ILLEGAL);
  int64_t total = 4 + (int64_t)it->hdr.length;
  uint32_t index = it->index;
  bool ok;
  if (use_padding) {
    Metadata *p = padding_block(it->hdr.length, it->hdr.last);
    size_t size = 0;
    uint8_t *raw = p ? raw_block(p, it->hdr.last, &size) : NULL;
    FLAC__metadata_object_delete(p);
    if (!raw) return it_fail(it, ST_MEMORY);
    ok = it_splice(it, it->offset, total, raw, size, -1, false);
    free(raw);
  } else {
    /* The block before the deleted one becomes last if the deleted one was. */
    int64_t prev_off = -1;
    if (it->hdr.last) {
      if (!it_goto(it, index - 1)) return false;
      prev_off = it->offset;
      if (!it_goto(it, index)) return false;
    }
    ok = it_splice(it, it->offset, total, NULL, 0, prev_off, true);
  }
  if (!ok) return false;
  if (!it_goto(it, index - 1)) return false;
  it_finish(it);
  return true;
}

/* ================= Level 0 ================= */

static bool level0_chain(const char *filename, FLAC__Metadata_Chain **out)
{
  FLAC__Metadata_Chain *c = FLAC__metadata_chain_new();
  if (!c) return false;
  if (!FLAC__metadata_chain_read(c, filename) && !FLAC__metadata_chain_read_ogg(c, filename)) {
    FLAC__metadata_chain_delete(c);
    return false;
  }
  *out = c;
  return true;
}

/* Finds the first block of `type` in a FLAC or Ogg FLAC file. */
static Metadata *level0_find(const char *filename, FLAC__MetadataType type)
{
  FLAC__Metadata_SimpleIterator *it = FLAC__metadata_simple_iterator_new();
  Metadata *found = NULL;
  if (!it) return NULL;
  if (FLAC__metadata_simple_iterator_init(it, filename, true, false)) {
    do {
      if (FLAC__metadata_simple_iterator_get_block_type(it) == type) {
        found = FLAC__metadata_simple_iterator_get_block(it);
        break;
      }
    } while (FLAC__metadata_simple_iterator_next(it));
    FLAC__metadata_simple_iterator_delete(it);
    return found;
  }
  FLAC__metadata_simple_iterator_delete(it);
  FLAC__Metadata_Chain *c;
  if (!level0_chain(filename, &c)) return NULL;
  for (Node *n = c->head; n && !found; n = n->next)
    if (n->data->type == type) found = FLAC__metadata_object_clone(n->data);
  FLAC__metadata_chain_delete(c);
  return found;
}

FLAC__bool FLAC__metadata_get_streaminfo(const char *filename, FLAC__StreamMetadata *streaminfo)
{
  if (!filename || !streaminfo) return false;
  Metadata *block = level0_find(filename, FLAC__METADATA_TYPE_STREAMINFO);
  if (!block) return false;
  *streaminfo = *block;
  free(block);
  return true;
}

static bool level0_get(const char *filename, Metadata **out, FLAC__MetadataType type)
{
  if (!filename || !out) return false;
  *out = level0_find(filename, type);
  return *out != NULL;
}

FLAC__bool FLAC__metadata_get_tags(const char *filename, FLAC__StreamMetadata **tags)
{
  return level0_get(filename, tags, FLAC__METADATA_TYPE_VORBIS_COMMENT);
}

FLAC__bool FLAC__metadata_get_cuesheet(const char *filename, FLAC__StreamMetadata **cuesheet)
{
  return level0_get(filename, cuesheet, FLAC__METADATA_TYPE_CUESHEET);
}

FLAC__bool FLAC__metadata_get_picture(const char *filename, FLAC__StreamMetadata **picture,
    FLAC__StreamMetadata_Picture_Type type, const char *mime_type, const FLAC__byte *description,
    uint32_t max_width, uint32_t max_height, uint32_t max_depth, uint32_t max_colors)
{
  if (!filename || !picture) return false;
  *picture = NULL;
  FLAC__Metadata_SimpleIterator *it = FLAC__metadata_simple_iterator_new();
  if (!it) return false;
  if (!FLAC__metadata_simple_iterator_init(it, filename, true, false)) {
    FLAC__metadata_simple_iterator_delete(it);
    return false;
  }
  uint64_t best_area = 0;
  do {
    if (FLAC__metadata_simple_iterator_get_block_type(it) != FLAC__METADATA_TYPE_PICTURE) continue;
    Metadata *block = FLAC__metadata_simple_iterator_get_block(it);
    if (!block) break;
    const Picture *p = &block->data.picture;
    uint64_t area = (uint64_t)p->width * p->height;
    bool match = ((int)type < 0 || p->type == type) &&
                 (!mime_type || (p->mime_type && !strcmp(p->mime_type, mime_type))) &&
                 (!description || (p->description && !strcmp((const char *)p->description, (const char *)description))) &&
                 p->width <= max_width && p->height <= max_height && p->depth <= max_depth && p->colors <= max_colors;
    if (match && (!*picture || area > best_area)) {
      FLAC__metadata_object_delete(*picture);
      *picture = block;
      best_area = area;
    } else {
      FLAC__metadata_object_delete(block);
    }
  } while (FLAC__metadata_simple_iterator_next(it));
  FLAC__metadata_simple_iterator_delete(it);
  return *picture != NULL;
}
