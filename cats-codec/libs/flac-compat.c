/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * FLAC stream ABI backed by the CATS native frame codec.
 */
#include "FLAC/all.h"
#include "private/stream_encoder_framing.h"
#include "cats_flac.h"

#include <errno.h>
#include <sys/stat.h>

FLAC_API int FLAC_API_SUPPORTS_OGG_FLAC = 1;

#define FLAC_FRAME_LIMIT (16u * 1024u * 1024u)
#define FLAC_SAMPLE_LIMIT UINT64_C(0xfffffffff)

FLAC__Metadata_SimpleIteratorStatus cats_flac_read_metadata_block(
  FLAC__IOHandle, FLAC__IOCallback_Read, FLAC__IOCallback_Seek, FLAC__StreamMetadata *);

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

static void streaminfo(const uint8_t *p, FLAC__StreamMetadata_StreamInfo *s)
{
  s->min_blocksize = be16(p);
  s->max_blocksize = be16(p + 2);
  s->min_framesize = be24(p + 4);
  s->max_framesize = be24(p + 7);
  uint64_t value = (uint64_t)be32(p + 10) << 32 | be32(p + 14);
  s->sample_rate = (uint32_t)(value >> 44);
  s->channels = ((value >> 41) & 7) + 1;
  s->bits_per_sample = ((value >> 36) & 31) + 1;
  s->total_samples = value & FLAC_SAMPLE_LIMIT;
  memcpy(s->md5sum, p + 18, sizeof(s->md5sum));
}

typedef struct {
  const uint8_t *data;
  size_t size, offset;
} MetadataInput;

static size_t metadata_read(void *dst, size_t size, size_t count, FLAC__IOHandle handle)
{
  MetadataInput *input = handle;
  if (!size) {
    return 0;
  }
  size_t available = (input->size - input->offset) / size;
  count = count < available ? count : available;
  if (count) {
    memcpy(dst, input->data + input->offset, count * size);
    input->offset += count * size;
  }
  return count;
}

static int metadata_seek(FLAC__IOHandle handle, FLAC__int64 offset, int whence)
{
  MetadataInput *input = handle;
  int64_t origin = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? (int64_t)input->offset :
                   whence == SEEK_END ? (int64_t)input->size : -1;
  if (origin < 0 || offset < -origin || offset > (int64_t)input->size - origin) {
    return -1;
  }
  input->offset = (size_t)(origin + offset);
  return 0;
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
    streaminfo(body, &d->info);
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
    MetadataInput input = {body, length, 0};
    FLAC__Metadata_SimpleIteratorStatus status = cats_flac_read_metadata_block(
        &input, metadata_read, metadata_seek, block);
    if (status == FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK) {
      d->metadata(pub, block, d->client);
    }
    FLAC__metadata_object_delete(block);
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

static FLAC__bool encoder_write_metadata(FLAC__StreamEncoder *pub, const FLAC__StreamMetadata *metadata)
{
  Encoder *e = encoder_data(pub);
  FLAC__BitWriter *writer = FLAC__bitwriter_new();
  const uint8_t *data;
  size_t bytes;
  if (!writer || !FLAC__bitwriter_init(writer) || !FLAC__add_metadata_block(metadata, writer, false) ||
      !FLAC__bitwriter_get_buffer(writer, &data, &bytes)) {
    if (writer) {
      FLAC__bitwriter_delete(writer);
    }
    e->state = FLAC__STREAM_ENCODER_FRAMING_ERROR;
    return false;
  }
  FLAC__bool ok = e->ogg ? encoder_ogg_packet(pub, data, bytes, &e->sequence, 0, false, false, 0, 0) :
                  encoder_write(pub, data, bytes, 0, 0);
  FLAC__bitwriter_release_buffer(writer);
  FLAC__bitwriter_delete(writer);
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
    streaminfo(header + 8, &block.data.stream_info);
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
