/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "avformat_internal.h"
#include "cats_aac.h"

/* Local ISO BMFF. Media offsets are relative to the supplied input origin. */
typedef cats_aac__mp4_span Box;
#define u16 cats_aac__mp4_u16
#define u32 cats_aac__mp4_u32
#define u64 cats_aac__mp4_u64
#define next_box cats_aac__mp4_next
#define find_box cats_aac__mp4_find

typedef struct {
  uint64_t begin, end, header;
} Range;

typedef struct {
  Range *ranges;
  size_t count, capacity;
} RangeList;

typedef struct {
  uint8_t *data;
  AVIOContext *io;
  int64_t base;
  uint64_t size;
} MovSource;

typedef struct {
  uint64_t pos;
  uint32_t size, duration;
  int key;
  int64_t dts, pts;
} MovSample;

typedef struct {
  MovSample *samples;
  unsigned count, cursor, capacity;
  int rate;
  uint32_t id;
  int64_t next_dts;
  Box header;
} MovTrack;

typedef struct {
  MovSource source;
  uint8_t *data;
  MovTrack *tracks;
  unsigned count, indexed_samples;
} MovInput;

typedef struct {
  Box offsets, chunks, sizes, times, composition, sync;
  unsigned offset_width, chunk_count, chunk_runs, fixed_size, sample_count;
} SampleTables;


static int read_at(const MovSource *source, uint64_t offset, uint8_t *buf, size_t size)
{
  if (offset > source->size || size > source->size - offset || size > INT_MAX)
    return AVERROR_INVALIDDATA;
  if (!size)
    return 0;
  if (source->data) {
    memcpy(buf, source->data + (size_t)offset, size);
    return 0;
  }
  int64_t position = source->base + (int64_t)offset;
  if (avio_tell(source->io) != position) {
    int64_t actual = avio_seek(source->io, position, SEEK_SET);
    if (actual != position)
      return actual < 0 ? (int)actual : AVERROR(EIO);
  }
  int read = avio_read(source->io, buf, (int)size);
  if (read == (int)size)
    return 0;
  if (read == AVERROR_EOF || avio_feof(source->io))
    return AVERROR_INVALIDDATA;
  if (source->io->error)
    return source->io->error;
  return read < 0 ? read : AVERROR(EAGAIN);
}

static int load_box(const MovSource *source, Range range, Box *box, uint8_t **owned)
{
  const unsigned max_metadata_size = 128u * 1024u * 1024u;
  uint64_t size = range.end - range.begin;
  *owned = NULL;
  if (size > max_metadata_size)
    return AVERROR(EFBIG);
  box->n = (size_t)size;
  if (source->data) {
    box->p = source->data + (size_t)range.begin;
    return 0;
  }
  uint8_t *buf = av_malloc(box->n);
  if (!buf)
    return AVERROR(ENOMEM);
  int ret = read_at(source, range.begin, buf, box->n);
  if (ret < 0) {
    av_free(buf);
    return ret;
  }
  *owned = buf;
  box->p = buf;
  return 0;
}

static int append_range(RangeList *list, Range range)
{
  if (list->count == list->capacity) {
    const size_t max_capacity = 1000000;
    size_t capacity = list->capacity ? list->capacity * 2 : 16;
    if (list->count == max_capacity)
      return AVERROR(EFBIG);
    if (capacity > max_capacity)
      capacity = max_capacity;
    Range *ranges = av_realloc(list->ranges, capacity * sizeof(*ranges));
    if (!ranges)
      return AVERROR(ENOMEM);
    list->ranges = ranges;
    list->capacity = capacity;
  }
  list->ranges[list->count++] = range;
  return 0;
}

static int scan_boxes(const MovSource *source, Range *movie, RangeList *media, RangeList *fragments)
{
  uint64_t offset = 0;
  if (source->size < 8)
    return AVERROR_DEMUXER_NOT_FOUND;
  unsigned box_count = 0;
  while (offset < source->size) {
    if (++box_count > 1000000)
      return AVERROR(EFBIG);
    uint8_t bytes[16];
    unsigned head = 8;
    int ret = read_at(source, offset, bytes, head);
    if (ret < 0)
      return ret;
    const uint8_t *type = bytes + 4;
    if (!offset && memcmp(type, "ftyp", 4) && memcmp(type, "moov", 4) &&
        memcmp(type, "mdat", 4) && memcmp(type, "free", 4) && memcmp(type, "wide", 4) &&
        memcmp(type, "skip", 4) && memcmp(type, "pdin", 4) && memcmp(type, "sidx", 4))
      return AVERROR_DEMUXER_NOT_FOUND;
    uint64_t length = u32(bytes);
    if (length == 1) {
      ret = read_at(source, offset + head, bytes + head, 8);
      if (ret < 0)
        return ret;
      head += 8;
      length = u64(bytes + 8);
    } else if (!length)
      length = source->size - offset;
    if (length < head || length > source->size - offset)
      return AVERROR_INVALIDDATA;
    Range box = {offset + head, offset + length, offset};
    if (!memcmp(type, "moov", 4)) {
      if (movie->end)
        return AVERROR_INVALIDDATA;
      *movie = box;
    } else if (!memcmp(type, "mdat", 4)) {
      ret = append_range(media, box);
      if (ret < 0)
        return ret;
    } else if (!memcmp(type, "moof", 4)) {
      ret = append_range(fragments, box);
      if (ret < 0)
        return ret;
    }
    offset += length;
  }
  return movie->end && media->count ? 0 : AVERROR_DEMUXER_NOT_FOUND;
}

enum { MAX_INDEXED_SAMPLES = 8000000 };

static int reserve_samples(MovInput *mov, MovTrack *track, unsigned count)
{
  if (count > MAX_INDEXED_SAMPLES - mov->indexed_samples ||
      (uint64_t)(track->count + count) * sizeof(*track->samples) > SIZE_MAX)
    return AVERROR(EFBIG);
  unsigned needed = track->count + count;
  if (needed <= track->capacity)
    return 0;
  unsigned capacity = track->capacity && track->capacity <= MAX_INDEXED_SAMPLES / 2
                    ? track->capacity * 2 : needed;
  if (capacity < needed || (uint64_t)capacity * sizeof(*track->samples) > SIZE_MAX)
    capacity = needed;
  MovSample *samples = av_realloc(track->samples, (size_t)capacity * sizeof(*samples));
  if (!samples)
    return AVERROR(ENOMEM);
  track->samples = samples;
  track->capacity = capacity;
  return 0;
}

static int read_tables(Box table, SampleTables *t, int fragmented)
{
  t->offset_width = 4;
  if (find_box(table, "stco", &t->offsets)) {
    t->offset_width = 8;
    if (find_box(table, "co64", &t->offsets))
      return -1;
  }
  if (find_box(table, "stsc", &t->chunks) || find_box(table, "stsz", &t->sizes) ||
      find_box(table, "stts", &t->times) ||
      t->offsets.n < 8 || t->chunks.n < 8 || t->sizes.n < 12 || t->times.n < 8 ||
      u32(t->offsets.p) || u32(t->chunks.p) || u32(t->sizes.p) || u32(t->times.p))
    return -1;
  t->sample_count = u32(t->sizes.p + 8);
  t->fixed_size = u32(t->sizes.p + 4);
  t->chunk_count = u32(t->offsets.p + 4);
  t->chunk_runs = u32(t->chunks.p + 4);
  if (!t->sample_count)
    return fragmented && !t->chunk_count && !t->chunk_runs && !u32(t->times.p + 4) ? 0 : -1;
  if (!t->chunk_count || !t->chunk_runs ||
      t->chunk_count > (t->offsets.n - 8) / t->offset_width ||
      t->chunk_runs > (t->chunks.n - 8) / 12 ||
      (!t->fixed_size && t->sample_count > (t->sizes.n - 12) / 4))
    return -1;
  unsigned previous = 0;
  for (unsigned i = 0; i < t->chunk_runs; i++) {
    const uint8_t *entry = t->chunks.p + 8 + (size_t)i * 12;
    unsigned first = u32(entry);
    if ((!i && first != 1) || first <= previous || first > t->chunk_count ||
        !u32(entry + 4) || u32(entry + 8) != 1)
      return -1;
    previous = first;
  }
  find_box(table, "ctts", &t->composition);
  find_box(table, "stss", &t->sync);
  return 0;
}

static uint64_t mdat_end(uint64_t offset, const RangeList *media)
{
  size_t lo = 0, hi = media->count;
  while (lo < hi) {
    size_t mid = lo + (hi - lo) / 2;
    Range range = media->ranges[mid];
    if (offset < range.begin)
      hi = mid;
    else if (offset >= range.end)
      lo = mid + 1;
    else
      return range.end;
  }
  return 0;
}

static int index_offsets(const SampleTables *t, MovSample *out, const RangeList *media)
{
  unsigned run = 0, sample = 0;
  for (unsigned chunk = 0; chunk < t->chunk_count; chunk++) {
    if (run + 1 < t->chunk_runs && u32(t->chunks.p + 8 + (size_t)(run + 1) * 12) == chunk + 1)
      run++;
    unsigned count = u32(t->chunks.p + 12 + (size_t)run * 12);
    const uint8_t *entry = t->offsets.p + 8 + (size_t)chunk * t->offset_width;
    uint64_t offset = t->offset_width == 8 ? u64(entry) : u32(entry);
    uint64_t end = mdat_end(offset, media);
    if (!end || count > t->sample_count - sample)
      return -1;
    for (unsigned i = 0; i < count; i++, sample++) {
      unsigned size = t->fixed_size ? t->fixed_size : u32(t->sizes.p + 12 + (size_t)sample * 4);
      if (!size || size > INT_MAX || size > end - offset)
        return -1;
      out[sample].size = size;
      out[sample].pos = offset;
      offset += size;
    }
  }
  return sample == t->sample_count ? 0 : -1;
}

static int add_timestamp(int64_t left, int64_t right, int64_t *sum)
{
  if ((right > 0 && left > INT64_MAX - right) ||
      (right < 0 && left <= INT64_MIN - right))
    return -1;
  *sum = left + right;
  return 0;
}

static int index_timestamps(const SampleTables *t, MovSample *samples,
                            int64_t *next_dts)
{
  unsigned count = u32(t->times.p + 4), index = 0;
  int64_t dts = 0;
  if (!count || count > (t->times.n - 8) / 8)
    return -1;
  for (unsigned i = 0; i < count; i++) {
    const uint8_t *entry = t->times.p + 8 + (size_t)i * 8;
    unsigned run = u32(entry), duration = u32(entry + 4);
    if (!run || run > t->sample_count - index)
      return -1;
    for (unsigned j = 0; j < run; j++, index++) {
      samples[index].pts = samples[index].dts = dts;
      samples[index].duration = duration;
      if (add_timestamp(dts, duration, &dts))
        return -1;
    }
  }
  if (index != t->sample_count)
    return -1;
  if (t->composition.p) {
    const Box box = t->composition;
    index = 0;
    if (box.n < 8 || box.p[0] > 1 || (u32(box.p) & 0xffffff))
      return -1;
    count = u32(box.p + 4);
    if (!count || count > (box.n - 8) / 8)
      return -1;
    for (unsigned i = 0; i < count; i++) {
      const uint8_t *entry = box.p + 8 + (size_t)i * 8;
      unsigned run = u32(entry), raw = u32(entry + 4);
      int64_t delay = box.p[0] && raw > INT32_MAX ? (int64_t)raw - (INT64_C(1) << 32) : raw;
      if (!run || run > t->sample_count - index)
        return -1;
      for (unsigned j = 0; j < run; j++, index++) {
        if (add_timestamp(samples[index].dts, delay, &samples[index].pts))
          return -1;
      }
    }
    if (index != t->sample_count)
      return -1;
  }

  *next_dts = dts;
  return 0;
}

static int index_sync(const SampleTables *t, MovSample *samples)
{
  for (unsigned i = 0; i < t->sample_count; i++)
    samples[i].key = !t->sync.p;
  if (!t->sync.p)
    return 0;
  if (t->sync.n < 8 || u32(t->sync.p))
    return -1;
  unsigned count = u32(t->sync.p + 4), previous = 0;
  if (count > (t->sync.n - 8) / 4)
    return -1;
  for (unsigned i = 0; i < count; i++) {
    unsigned index = u32(t->sync.p + 8 + (size_t)i * 4);
    if (index <= previous || index > t->sample_count)
      return -1;
    samples[index - 1].key = 1;
    previous = index;
  }
  return 0;
}

static int rescale_positive(uint64_t value, unsigned num, unsigned den, int64_t *out)
{
  uint64_t fraction = ((value % den) * num + den / 2) / den;
  uint64_t whole = value / den;
  if (whole > (INT64_MAX - fraction) / num)
    return -1;
  *out = (int64_t)(whole * num + fraction);
  return 0;
}

static int apply_edit(Box track, unsigned movie_rate, MovTrack *index,
                      int64_t first, int64_t end, AVStream *stream)
{
  Box edts = {0}, elst = {0};
  if (find_box(track, "edts", &edts)) {
    stream->start_time = first;
    return add_timestamp(end, -first, &stream->duration);
  }
  if (!movie_rate || find_box(edts, "elst", &elst) || elst.n < 8 || elst.p[0] > 1 ||
      (u32(elst.p) & 0xffffff))
    return -1;
  unsigned count = u32(elst.p + 4), wide = elst.p[0], stride = wide ? 20 : 12;
  if (!count || count > 2 || count > (elst.n - 8) / stride)
    return -1;

  int64_t leading = 0, duration = 0, start = 0;
  for (unsigned i = 0; i < count; i++) {
    const uint8_t *p = elst.p + 8 + (size_t)i * stride;
    uint64_t segment = wide ? u64(p) : u32(p);
    uint64_t media_time = wide ? u64(p + 8) : u32(p + 4);
    int empty = media_time == (wide ? UINT64_MAX : UINT32_MAX);
    if (u32(p + stride - 4) != 65536)
      return -1;
    if (empty && !i && count == 2) {
      if (rescale_positive(segment, index->rate, movie_rate, &leading))
        return -1;
    } else {
      if (i + 1 != count || media_time > (wide ? INT64_MAX : INT32_MAX) ||
          media_time >= (uint64_t)(end > 0 ? end : 0) ||
          rescale_positive(segment, index->rate, movie_rate, &duration))
        return -1;
      start = (int64_t)media_time;
      if (!segment || duration > end - start)
        duration = end - start;
    }
  }
  int64_t shift = leading - start;
  for (unsigned i = 0; i < index->count; i++) {
    MovSample *sample = &index->samples[i];
    if (add_timestamp(sample->pts, shift, &sample->pts) ||
        add_timestamp(sample->dts, shift, &sample->dts))
      return -1;
  }
  stream->start_time = leading;
  stream->duration = duration;
  return 0;
}

static int read_description(Box table, AVCodecParameters *par, Box *config)
{
  Box sd = {0}, entry = {0};
  const uint8_t *tag;
  size_t offset = 8;
  if (find_box(table, "stsd", &sd) || sd.n < 8 || u32(sd.p) || !u32(sd.p + 4) ||
      next_box(sd, &offset, &entry, &tag))
    return AVERROR_INVALIDDATA;
  if (par->codec_type == AVMEDIA_TYPE_VIDEO &&
      (!memcmp(tag, "avc1", 4) || !memcmp(tag, "avc3", 4))) {
    if (u32(sd.p + 4) != 1 || entry.n < 78 || u16(entry.p + 6) != 1 ||
        find_box((Box){entry.p + 78, entry.n - 78}, "avcC", config))
      return AVERROR_INVALIDDATA;
    par->codec_id = AV_CODEC_ID_H264;
    par->width = (int)u16(entry.p + 24);
    par->height = (int)u16(entry.p + 26);
    par->format = AV_PIX_FMT_RGBA;
  } else if (par->codec_type == AVMEDIA_TYPE_AUDIO && !memcmp(tag, "mp4a", 4)) {
    Box esds = {0}, wave = {0}, children;
    if (u32(sd.p + 4) != 1 || entry.n < 28 || u16(entry.p + 6) != 1)
      return AVERROR_INVALIDDATA;
    unsigned version = u16(entry.p + 8);
    size_t skip = version == 0 ? 28 : version == 1 ? 44 : 0;
    if (!skip || entry.n < skip)
      return AVERROR_PATCHWELCOME;
    children = (Box){entry.p + skip, entry.n - skip};
    if (find_box(children, "esds", &esds) &&
        (find_box(children, "wave", &wave) || find_box(wave, "esds", &esds)))
      return AVERROR_INVALIDDATA;
    if (cats_aac__mp4_esds(esds, config))
      return AVERROR_PATCHWELCOME;
    par->codec_id = AV_CODEC_ID_AAC;
    par->channels = (int)u16(entry.p + 16);
    par->sample_rate = (int)(u32(entry.p + 24) >> 16);
    par->format = AV_SAMPLE_FMT_S16;
    cats_aac_decoder *aac = NULL;
    if (!cats_aac_decoder_create(config->p, config->n, &aac)) {
      cats_aac_decode_info info;
      cats_aac_decoder_info(aac, &info);
      par->sample_rate = (int)info.sample_rate;
      par->channels = (int)info.channels;
      cats_aac_decoder_free(aac);
    }
  } else
    return AVERROR_PATCHWELCOME;
  return config->n && config->n <= INT_MAX ? 0 : AVERROR_INVALIDDATA;
}

static int open_track(AVFormatContext *ctx, MovInput *mov, Box track,
                      const RangeList *media, int fragmented)
{
  Box mdia, hdlr, mdhd, minf, table, config = {0}, tkhd = {0};
  unsigned rate;
  AVCodecParameters par = {0};
  SampleTables tables = {0};
  MovTrack index = {0};
  if (find_box(track, "mdia", &mdia) || find_box(mdia, "hdlr", &hdlr) || hdlr.n < 12)
    return AVERROR_INVALIDDATA;
  if (!memcmp(hdlr.p + 8, "vide", 4))
    par.codec_type = AVMEDIA_TYPE_VIDEO;
  else if (!memcmp(hdlr.p + 8, "soun", 4))
    par.codec_type = AVMEDIA_TYPE_AUDIO;
  else
    return AVERROR_PATCHWELCOME;
  if (find_box(mdia, "mdhd", &mdhd) || cats_aac__mp4_timescale(mdhd, &rate) || rate > INT_MAX ||
      find_box(mdia, "minf", &minf) || find_box(minf, "stbl", &table))
    return AVERROR_INVALIDDATA;
  int ret = read_description(table, &par, &config);
  if (ret < 0)
    return ret;
  if (find_box(track, "tkhd", &tkhd) || tkhd.n < 16 || tkhd.p[0] > 1 || (tkhd.p[0] && tkhd.n < 24))
    return AVERROR_INVALIDDATA;
  index.id = u32(tkhd.p + (tkhd.p[0] ? 20 : 12));
  if (!index.id)
    return AVERROR_INVALIDDATA;
  for (unsigned i = 0; i < mov->count; i++) {
    if (mov->tracks[i].id == index.id)
      return AVERROR_INVALIDDATA;
  }
  if (mov->count >= 128)
    return AVERROR(EFBIG);
  index.rate = (int)rate;
  index.header = track;
  if (read_tables(table, &tables, fragmented) || tables.sample_count > mov->source.size)
    return AVERROR_INVALIDDATA;
  if (tables.sample_count) {
    ret = reserve_samples(mov, &index, tables.sample_count);
    if (ret < 0)
      return ret;
    index.count = tables.sample_count;
    ret = AVERROR_INVALIDDATA;
    if (index_offsets(&tables, index.samples, media) ||
        index_timestamps(&tables, index.samples, &index.next_dts) ||
        index_sync(&tables, index.samples))
      goto fail;
  }

  ret = AVERROR(ENOMEM);
  MovTrack *tracks = av_realloc(mov->tracks, (mov->count + 1) * sizeof(*tracks));
  if (!tracks)
    goto fail;
  mov->tracks = tracks;
  par.extradata = av_mallocz(config.n + AV_INPUT_BUFFER_PADDING_SIZE);
  if (!par.extradata)
    goto fail;
  memcpy(par.extradata, config.p, config.n);
  par.extradata_size = (int)config.n;
  if (par.codec_type == AVMEDIA_TYPE_AUDIO && !par.sample_rate)
    par.sample_rate = (int)rate;
  AVStream *stream = avformat_new_stream(ctx, NULL);
  if (!stream) {
    av_free(par.extradata);
    goto fail;
  }
  *stream->codecpar = par;
  stream->time_base = av_make_q(1, index.rate);
  mov->tracks[mov->count++] = index;
  mov->indexed_samples += index.count;
  return 0;

fail:
  av_free(index.samples);
  return ret;
}

static int finish_tracks(AVFormatContext *ctx, MovInput *mov, unsigned movie_rate)
{
  int64_t end_us = INT64_MIN;
  ctx->start_time = INT64_MAX;
  for (unsigned i = 0; i < mov->count; i++) {
    MovTrack *track = &mov->tracks[i];
    AVStream *stream = ctx->streams[i];
    int64_t first = INT64_MAX, end = INT64_MIN, start_us, duration_us, stream_end;
    if (!track->count) {
      track->header = (Box){0};
      continue;
    }
    for (unsigned j = 0; j < track->count; j++) {
      MovSample *sample = &track->samples[j];
      int64_t stop;
      if (add_timestamp(sample->pts, sample->duration, &stop))
        return AVERROR_INVALIDDATA;
      if (sample->pts < first)
        first = sample->pts;
      if (stop > end)
        end = stop;
    }
    if (apply_edit(track->header, movie_rate, track, first, end, stream) ||
        rescale_positive((uint64_t)stream->duration, AV_TIME_BASE, track->rate, &duration_us) ||
        rescale_positive(stream->start_time < 0 ? (uint64_t)-stream->start_time : (uint64_t)stream->start_time,
                         AV_TIME_BASE, track->rate, &start_us))
      return AVERROR_INVALIDDATA;
    if (stream->start_time < 0)
      start_us = -start_us;
    if (add_timestamp(start_us, duration_us, &stream_end))
      return AVERROR_INVALIDDATA;
    if (start_us < ctx->start_time)
      ctx->start_time = start_us;
    if (stream_end > end_us)
      end_us = stream_end;
    stream->nb_frames = track->count;
    track->header = (Box){0};
  }
  if (!mov->indexed_samples)
    return AVERROR_INVALIDDATA;
  return add_timestamp(end_us, -ctx->start_time, &ctx->duration) ? AVERROR_INVALIDDATA : 0;
}

typedef struct {
  uint32_t description, duration, size, flags;
} FragmentDefaults;

typedef struct {
  MovTrack *track;
  uint64_t base, next_offset;
  int64_t dts;
  FragmentDefaults defaults;
  int duration_empty;
} TrackFragment;

enum {
  TFHD_BASE_OFFSET = 0x000001, TFHD_DESCRIPTION = 0x000002,
  TFHD_DURATION = 0x000008, TFHD_SIZE = 0x000010, TFHD_FLAGS = 0x000020,
  TFHD_EMPTY = 0x010000, TFHD_BASE_MOOF = 0x020000
};
enum {
  TRUN_OFFSET = 0x000001, TRUN_FIRST_FLAGS = 0x000004,
  TRUN_DURATION = 0x000100, TRUN_SIZE = 0x000200,
  TRUN_FLAGS = 0x000400, TRUN_COMPOSITION = 0x000800
};

static int read_word(Box *box, uint32_t *out)
{
  if (box->n < 4)
    return -1;
  *out = u32(box->p);
  box->p += 4;
  box->n -= 4;
  return 0;
}

static int fragment_defaults(Box mvex, uint32_t id, FragmentDefaults *defaults)
{
  size_t offset = 0;
  while (offset < mvex.n) {
    Box box;
    const uint8_t *tag;
    if (next_box(mvex, &offset, &box, &tag))
      return -1;
    if (memcmp(tag, "trex", 4))
      continue;
    if (box.n < 24 || u32(box.p))
      return -1;
    if (u32(box.p + 4) != id)
      continue;
    defaults->description = u32(box.p + 8);
    defaults->duration = u32(box.p + 12);
    defaults->size = u32(box.p + 16);
    defaults->flags = u32(box.p + 20);
    return 0;
  }
  return -1;
}

static int read_tfhd(MovInput *mov, Box traf, Box mvex, uint64_t moof, uint64_t previous_end,
                     TrackFragment *fragment)
{
  Box box = {0}, tfdt = {0};
  uint32_t flags, id;
  if (find_box(traf, "tfhd", &box) || read_word(&box, &flags) || read_word(&box, &id) ||
      (flags & ~(TFHD_BASE_OFFSET | TFHD_DESCRIPTION | TFHD_DURATION | TFHD_SIZE |
                 TFHD_FLAGS | TFHD_EMPTY | TFHD_BASE_MOOF)) ||
      fragment_defaults(mvex, id, &fragment->defaults))
    return AVERROR_INVALIDDATA;
  for (unsigned i = 0; i < mov->count; i++) {
    if (mov->tracks[i].id == id) {
      fragment->track = &mov->tracks[i];
      fragment->dts = fragment->track->next_dts;
      break;
    }
  }
  fragment->base = flags & TFHD_BASE_MOOF ? moof : previous_end;
  if (flags & TFHD_BASE_OFFSET) {
    if (box.n < 8 || flags & TFHD_BASE_MOOF)
      return AVERROR_INVALIDDATA;
    fragment->base = u64(box.p);
    box.p += 8;
    box.n -= 8;
  }
  FragmentDefaults *defaults = &fragment->defaults;
  if (((flags & TFHD_DESCRIPTION) && read_word(&box, &defaults->description)) ||
      ((flags & TFHD_DURATION) && read_word(&box, &defaults->duration)) ||
      ((flags & TFHD_SIZE) && read_word(&box, &defaults->size)) ||
      ((flags & TFHD_FLAGS) && read_word(&box, &defaults->flags)))
    return AVERROR_INVALIDDATA;
  if (fragment->track && defaults->description != 1)
    return AVERROR_PATCHWELCOME;
  if (!find_box(traf, "tfdt", &tfdt)) {
    if (tfdt.n < 8 || tfdt.p[0] > 1 || (u32(tfdt.p) & 0xffffff) ||
        (tfdt.p[0] && tfdt.n < 12))
      return AVERROR_INVALIDDATA;
    uint64_t dts = tfdt.p[0] ? u64(tfdt.p + 4) : u32(tfdt.p + 4);
    if (dts > INT64_MAX || (fragment->track && fragment->track->count && dts < (uint64_t)fragment->dts))
      return AVERROR_INVALIDDATA;
    fragment->dts = (int64_t)dts;
  }
  if (fragment->base > mov->source.size)
    return AVERROR_INVALIDDATA;
  fragment->next_offset = fragment->base;
  fragment->duration_empty = !!(flags & TFHD_EMPTY);
  return 0;
}

static int read_trun(MovInput *mov, TrackFragment *fragment, Box box, const RangeList *media)
{
  uint32_t options, count, raw_offset, first_flags = fragment->defaults.flags;
  int64_t dts = fragment->dts;
  uint64_t offset = fragment->next_offset;
  if (read_word(&box, &options) || read_word(&box, &count) || (options >> 24) > 1)
    return AVERROR_INVALIDDATA;
  unsigned flags = options & 0xffffff;
  if (flags & ~(TRUN_OFFSET | TRUN_FIRST_FLAGS | TRUN_DURATION | TRUN_SIZE | TRUN_FLAGS | TRUN_COMPOSITION))
    return AVERROR_PATCHWELCOME;
  if (flags & TRUN_OFFSET) {
    if (read_word(&box, &raw_offset))
      return AVERROR_INVALIDDATA;
    int64_t real_offset;
    int64_t delta = raw_offset <= INT32_MAX ? (int64_t)raw_offset : (int64_t)raw_offset - (INT64_C(1) << 32);
    if (add_timestamp((int64_t)fragment->base, delta, &real_offset) || real_offset < 0)
      return AVERROR_INVALIDDATA;
    offset = (uint64_t)real_offset;
  }
  if ((flags & TRUN_FIRST_FLAGS) && ((flags & TRUN_FLAGS) || read_word(&box, &first_flags)))
    return AVERROR_INVALIDDATA;

  unsigned words = !!(flags & TRUN_DURATION) + !!(flags & TRUN_SIZE) +
                   !!(flags & TRUN_FLAGS) + !!(flags & TRUN_COMPOSITION);
  if ((words && count > box.n / (words * 4)) || (fragment->duration_empty && count))
    return AVERROR_INVALIDDATA;
  if (!count) {
    fragment->next_offset = offset;
    return 0;
  }
  uint64_t end = mdat_end(offset, media);
  if (!end || count > end - offset)
    return AVERROR_INVALIDDATA;

  MovTrack *track = fragment->track;
  if (track) {
    int ret = reserve_samples(mov, track, count);
    if (ret < 0)
      return ret;
  } else if (count > MAX_INDEXED_SAMPLES)
    return AVERROR(EFBIG);

  for (unsigned i = 0; i < count; i++) {
    uint32_t duration = fragment->defaults.duration, size = fragment->defaults.size;
    uint32_t sample_flags = i ? fragment->defaults.flags : first_flags, composition = 0;
    if (((flags & TRUN_DURATION) && read_word(&box, &duration)) ||
        ((flags & TRUN_SIZE) && read_word(&box, &size)) ||
        ((flags & TRUN_FLAGS) && read_word(&box, &sample_flags)) ||
        ((flags & TRUN_COMPOSITION) && read_word(&box, &composition)) ||
        !size || size > INT_MAX || size > end - offset)
      return AVERROR_INVALIDDATA;
    int64_t cts = (options >> 24) && composition > INT32_MAX
                ? (int64_t)composition - (INT64_C(1) << 32) : composition;
    MovSample sample = {.pos = offset, .size = size, .duration = duration, .dts = dts,
                        .key = !(sample_flags & 0x10000) && ((sample_flags >> 24) & 3) != 1};
    if (add_timestamp(dts, cts, &sample.pts) || add_timestamp(dts, duration, &dts))
      return AVERROR_INVALIDDATA;
    if (track)
      track->samples[track->count + i] = sample;
    offset += size;
  }
  if (track) {
    track->count += count;
    mov->indexed_samples += count;
    track->next_dts = dts;
  }
  fragment->next_offset = offset;
  fragment->dts = dts;
  return 0;
}

static int read_fragment(MovInput *mov, Range range, Box mvex, const RangeList *media)
{
  Box moof = {0};
  uint8_t *owned = NULL;
  size_t offset = 0;
  uint64_t previous_end = range.header;
  int ret = load_box(&mov->source, range, &moof, &owned);
  if (ret < 0)
    return ret;
  while (offset < moof.n) {
    const uint8_t *tag;
    Box traf;
    if (next_box(moof, &offset, &traf, &tag)) {
      ret = AVERROR_INVALIDDATA;
      break;
    }
    if (memcmp(tag, "traf", 4))
      continue;
    TrackFragment fragment = {0};
    ret = read_tfhd(mov, traf, mvex, range.header, previous_end, &fragment);
    if (ret < 0)
      break;
    size_t inner = 0;
    while (inner < traf.n) {
      Box box;
      if (next_box(traf, &inner, &box, &tag)) {
        ret = AVERROR_INVALIDDATA;
        break;
      }
      if (memcmp(tag, "trun", 4))
        continue;
      ret = read_trun(mov, &fragment, box, media);
      if (ret < 0)
        break;
    }
    if (ret < 0)
      break;
    previous_end = fragment.next_offset;
  }
  av_free(owned);
  return ret;
}

static void destroy_mov(MovInput *mov)
{
  if (!mov)
    return;
  for (unsigned i = 0; i < mov->count; i++)
    av_free(mov->tracks[i].samples);
  av_free(mov->tracks);
  av_free(mov->data);
  av_free(mov);
}

static void close_mov(AVFormatContext *ctx)
{
  destroy_mov(ctx->priv_data);
  ctx->priv_data = NULL;
}

static int open_mov(AVFormatContext *ctx, MovSource source)
{
  Range movie_range = {0};
  RangeList media = {0}, fragments = {0};
  Box movie = {0}, header = {0}, mvex = {0}, box;
  uint8_t *owned = NULL;
  MovInput *mov = NULL;
  size_t offset = 0;
  unsigned movie_rate = 0;
  int ret = scan_boxes(&source, &movie_range, &media, &fragments);
  if (ret < 0)
    goto done;
  ret = load_box(&source, movie_range, &movie, &owned);
  if (ret < 0)
    goto done;
  if (!find_box(movie, "mvhd", &header))
    cats_aac__mp4_timescale(header, &movie_rate);
  find_box(movie, "mvex", &mvex);
  if (fragments.count && !mvex.p) {
    ret = AVERROR_INVALIDDATA;
    goto done;
  }

  mov = av_mallocz(sizeof(*mov));
  if (!mov) {
    ret = AVERROR(ENOMEM);
    goto done;
  }
  mov->source = source;
  while (offset < movie.n) {
    const uint8_t *tag;
    if (next_box(movie, &offset, &box, &tag)) {
      ret = AVERROR_INVALIDDATA;
      goto done;
    }
    if (memcmp(tag, "trak", 4))
      continue;
    ret = open_track(ctx, mov, box, &media, mvex.p != NULL);
    if (ret < 0 && (ret != AVERROR_PATCHWELCOME || (ctx->flags & AVFMT_FLAG_CATS_STRICT_TRACKS)))
      goto done;
  }
  if (!mov->count) {
    ret = AVERROR_PATCHWELCOME;
    goto done;
  }
  for (size_t i = 0; i < fragments.count; i++) {
    ret = read_fragment(mov, fragments.ranges[i], mvex, &media);
    if (ret < 0)
      goto done;
  }
  ret = finish_tracks(ctx, mov, movie_rate);
  if (ret < 0)
    goto done;

  mov->data = source.data;
  ctx->priv_data = mov;
  ctx->iformat = &cats_mov_demuxer;
  mov = NULL;

done:
  destroy_mov(mov);
  av_free(owned);
  av_free(media.ranges);
  av_free(fragments.ranges);
  return ret;
}

int cats_mov_open(AVFormatContext *ctx, uint8_t *data, size_t size)
{
  return open_mov(ctx, (MovSource){.data = data, .size = size});
}

int cats_mov_open_seekable(AVFormatContext *ctx)
{
  int64_t base = avio_tell(ctx->pb);
  int64_t end = avio_size(ctx->pb);
  if (end < 0)
    return AVERROR(ENOSYS);
  if (base < 0 || base > end)
    return AVERROR_INVALIDDATA;
  return open_mov(ctx, (MovSource){.io = ctx->pb, .base = base, .size = (uint64_t)(end - base)});
}

static int compare_time(int64_t a, int scale_a, int64_t b, int scale_b)
{
  int64_t first = a / scale_a, second = b / scale_b;
  if (first != second)
    return first < second ? -1 : 1;
  first = (a % scale_a) * scale_b;
  second = (b % scale_b) * scale_a;
  return first < second ? -1 : first > second;
}

static int read_track_packet(MovInput *mov, MovTrack *track, AVPacket *pkt)
{
  if (track->cursor == track->count)
    return AVERROR_EOF;
  const MovSample *sample = &track->samples[track->cursor];
  int ret = av_new_packet(pkt, (int)sample->size);
  if (ret < 0)
    return ret;
  ret = read_at(&mov->source, sample->pos, pkt->data, sample->size);
  if (ret < 0) {
    av_packet_unref(pkt);
    return ret;
  }
  pkt->stream_index = (int)(track - mov->tracks);
  pkt->pos = sample->pos;
  pkt->dts = sample->dts;
  pkt->pts = sample->pts;
  pkt->duration = sample->duration;
  pkt->flags = sample->key ? AV_PKT_FLAG_KEY : 0;
  track->cursor++;
  return 0;
}

int cats_avformat_read_track(AVFormatContext *ctx, int stream_index, AVPacket *pkt)
{
  if (!ctx || ctx->iformat != &cats_mov_demuxer || !ctx->priv_data || !pkt ||
      stream_index < 0 || (unsigned)stream_index >= ctx->nb_streams)
    return AVERROR(EINVAL);
  MovInput *mov = ctx->priv_data;
  return read_track_packet(mov, &mov->tracks[stream_index], pkt);
}

static int read_mov_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  MovInput *mov = ctx->priv_data;
  MovTrack *chosen = NULL;
  MovSample *sample = NULL;
  for (unsigned i = 0; i < mov->count; i++) {
    MovTrack *track = &mov->tracks[i];
    if (track->cursor == track->count)
      continue;
    MovSample *candidate = &track->samples[track->cursor];
    int cmp = sample ? compare_time(candidate->dts, track->rate, sample->dts, chosen->rate) : -1;
    if (cmp < 0 || (cmp == 0 && candidate->pos < sample->pos)) {
      sample = candidate;
      chosen = track;
    }
  }
  return chosen ? read_track_packet(mov, chosen, pkt) : AVERROR_EOF;
}

static int seek_tracks(AVFormatContext *ctx, int stream_index, int64_t time, int flags, int align_tracks)
{
  MovInput *mov = ctx->priv_data;
  int backward = !!(flags & AVSEEK_FLAG_BACKWARD);
  int scale;
  if (flags & ~(AVSEEK_FLAG_BACKWARD | AVSEEK_FLAG_ANY))
    return AVERROR(ENOSYS);
  if (stream_index < 0) {
    scale = AV_TIME_BASE;
    stream_index = av_find_best_stream(ctx, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    if (stream_index < 0)
      stream_index = 0;
  } else {
    if ((unsigned)stream_index >= mov->count)
      return AVERROR(EINVAL);
    scale = mov->tracks[stream_index].rate;
  }
  MovTrack *master = &mov->tracks[stream_index];
  unsigned index = master->count;
  for (unsigned i = 0; i < master->count; i++) {
    const MovSample *sample = &master->samples[i];
    if (!sample->key && !(flags & AVSEEK_FLAG_ANY))
      continue;
    int cmp = compare_time(sample->pts, master->rate, time, scale);
    if ((backward ? cmp <= 0 : cmp >= 0) &&
        (index == master->count ||
         (backward ? sample->pts > master->samples[index].pts : sample->pts < master->samples[index].pts)))
      index = i;
  }
  if (index == master->count)
    return AVERROR(EINVAL);
  master->cursor = index;
  if (!align_tracks)
    return 0;
  for (unsigned i = 0; i < mov->count; i++) {
    if ((int)i == stream_index)
      continue;
    MovTrack *track = &mov->tracks[i];
    unsigned lo = 0, hi = track->count;
    while (lo < hi) {
      unsigned mid = lo + (hi - lo) / 2;
      if (compare_time(track->samples[mid].dts, track->rate, master->samples[index].dts, master->rate) <= 0)
        lo = mid + 1;
      else
        hi = mid;
    }
    track->cursor = lo ? lo - 1 : 0;
    if (!(flags & AVSEEK_FLAG_ANY)) {
      while (track->cursor && !track->samples[track->cursor].key)
        track->cursor--;
    }
  }
  return 0;
}

static int seek_mov(AVFormatContext *ctx, int stream_index, int64_t time, int flags)
{
  return seek_tracks(ctx, stream_index, time, flags, 1);
}

int cats_avformat_seek_track(AVFormatContext *ctx, int stream_index, int64_t time, int flags)
{
  if (!ctx || ctx->iformat != &cats_mov_demuxer || !ctx->priv_data ||
      stream_index < 0 || time == AV_NOPTS_VALUE)
    return AVERROR(EINVAL);
  return seek_tracks(ctx, stream_index, time, flags, 0);
}

const AVInputFormat cats_mov_demuxer = {
  .name = "mov,mp4,m4a,3gp,3g2,mj2",
  .long_name = "QuickTime / ISO Base Media",
  .extensions = "mov,mp4,m4a,3gp,3g2,mj2",
  .read_packet = read_mov_packet,
  .close = close_mov,
  .read_seek = seek_mov,
};
