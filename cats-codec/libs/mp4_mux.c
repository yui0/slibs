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
#include <string.h>
#include "avformat_internal.h"

typedef struct {
  uint64_t pos;
  uint32_t size, duration;
  int64_t offset; /* PTS minus DTS */
  int key;
} Mp4Sample;

typedef struct {
  Mp4Sample *samples;
  unsigned count, capacity;
  int64_t first_dts, last_dts, max_end;
} Mp4Track;

typedef struct {
  Mp4Track *tracks;
  unsigned count, total;
  int64_t mdat;
  int finalized;
} Mp4Output;

typedef struct {
  uint8_t *data;
  size_t size, capacity;
  int error;
} Boxes;

static void put(Boxes *b, const void *data, size_t size)
{
  if (b->error)
    return;
  if (size > INT_MAX - b->size) {
    b->error = AVERROR(EFBIG);
    return;
  }
  if (b->size + size > b->capacity) {
    size_t capacity = b->capacity ? b->capacity * 2 : 4096;
    if (capacity < b->size + size)
      capacity = b->size + size;
    uint8_t *p = av_realloc(b->data, capacity);
    if (!p) {
      b->error = AVERROR(ENOMEM);
      return;
    }
    b->data = p;
    b->capacity = capacity;
  }
  memcpy(b->data + b->size, data, size);
  b->size += size;
}

static void u8(Boxes *b, unsigned n)
{
  uint8_t data[] = {n};
  put(b, data, sizeof data);
}

static void u16(Boxes *b, unsigned n)
{
  uint8_t data[] = {n >> 8, n};
  put(b, data, sizeof data);
}

static void write32(uint8_t *p, uint32_t n)
{
  p[0] = n >> 24; p[1] = n >> 16; p[2] = n >> 8; p[3] = n;
}

static void u32(Boxes *b, uint32_t n)
{
  uint8_t data[4];
  write32(data, n);
  put(b, data, sizeof data);
}

static void u64(Boxes *b, uint64_t n)
{
  u32(b, n >> 32);
  u32(b, n);
}

static void zeros(Boxes *b, size_t size)
{
  uint8_t data[32] = {0};
  while (size) {
    size_t count = size < sizeof data ? size : sizeof data;
    put(b, data, count);
    size -= count;
  }
}

static size_t box(Boxes *b, const char *name)
{
  size_t pos = b->size;
  u32(b, 0);
  put(b, name, 4);
  return pos;
}

static void endbox(Boxes *b, size_t pos)
{
  if (!b->error)
    write32(b->data + pos, b->size - pos);
}

static void identity(Boxes *b)
{
  u32(b, 65536); zeros(b, 12); u32(b, 65536); zeros(b, 12); u32(b, 0x40000000);
}

static void descriptor(Boxes *b, unsigned tag, unsigned size)
{
  u8(b, tag);
  /* Four length bytes also accommodate large AudioSpecificConfig records. */
  for (int shift = 21; shift > 0; shift -= 7)
    u8(b, ((size >> shift) & 127) | 128);
  u8(b, size & 127);
}

static void sample_description(Boxes *b, const AVCodecParameters *par, unsigned id)
{
  int video = par->codec_type == AVMEDIA_TYPE_VIDEO;
  size_t sd = box(b, "stsd");
  u32(b, 0); u32(b, 1);
  size_t entry = box(b, video ? "avc1" : "mp4a");
  zeros(b, 6); u16(b, 1);
  if (video) {
    zeros(b, 16); u16(b, par->width); u16(b, par->height);
    u32(b, 72 << 16); u32(b, 72 << 16); u32(b, 0); u16(b, 1);
    zeros(b, 32); u16(b, 24); u16(b, 0xffff);
    size_t conf = box(b, "avcC");
    put(b, par->extradata, par->extradata_size);
    endbox(b, conf);
  } else {
    zeros(b, 8);
    u16(b, par->channels); u16(b, 16); u32(b, 0);
    u32(b, par->sample_rate <= 65535 ? (uint32_t)par->sample_rate << 16 : 0);
    unsigned size = par->extradata_size;
    size_t esds = box(b, "esds");
    u32(b, 0);
    descriptor(b, 3, 32 + size);
    u16(b, id); u8(b, 0);
    descriptor(b, 4, 18 + size);
    u8(b, 0x40); u8(b, 0x15); zeros(b, 11);
    descriptor(b, 5, size);
    put(b, par->extradata, size);
    descriptor(b, 6, 1); u8(b, 2);
    endbox(b, esds);
  }
  endbox(b, entry);
  endbox(b, sd);
}

static void timing(Boxes *b, const Mp4Track *track, int composition)
{
  int signed_offsets = 0;
  for (unsigned i = 0; composition && i < track->count; i++)
    signed_offsets |= track->samples[i].offset < 0;
  size_t table = box(b, composition ? "ctts" : "stts");
  u32(b, signed_offsets ? 1 << 24 : 0);
  size_t count_pos = b->size;
  u32(b, 0);
  unsigned runs = 0, index = 0;
  while (index < track->count) {
    unsigned first = index++;
    int64_t value = composition ? track->samples[first].offset : track->samples[first].duration;
    if (signed_offsets && value > INT32_MAX) {
      b->error = AVERROR(EINVAL);
      return;
    }
    while (index < track->count &&
           value == (composition ? track->samples[index].offset : track->samples[index].duration))
      index++;
    u32(b, index - first); u32(b, value);
    runs++;
  }
  if (!b->error)
    write32(b->data + count_pos, runs);
  endbox(b, table);
}

static void sample_tables(Boxes *b, const AVStream *stream, const Mp4Track *track, unsigned id)
{
  size_t table = box(b, "stbl");
  sample_description(b, stream->codecpar, id);
  timing(b, track, 0);
  unsigned keys = 0;
  int composition = 0;
  for (unsigned i = 0; i < track->count; i++) {
    keys += track->samples[i].key;
    composition |= track->samples[i].offset != 0;
  }
  if (composition)
    timing(b, track, 1);
  if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && keys != track->count) {
    size_t sync = box(b, "stss");
    u32(b, 0); u32(b, keys);
    for (unsigned i = 0; i < track->count; i++)
      if (track->samples[i].key)
        u32(b, i + 1);
    endbox(b, sync);
  }
  size_t sc = box(b, "stsc");
  u32(b, 0); u32(b, 1); u32(b, 1); u32(b, 1); u32(b, 1);
  endbox(b, sc);
  size_t sz = box(b, "stsz");
  u32(b, 0); u32(b, 0); u32(b, track->count);
  for (unsigned i = 0; i < track->count; i++)
    u32(b, track->samples[i].size);
  endbox(b, sz);
  size_t co = box(b, "co64");
  u32(b, 0); u32(b, track->count);
  for (unsigned i = 0; i < track->count; i++)
    u64(b, track->samples[i].pos);
  endbox(b, co);
  endbox(b, table);
}

typedef struct {
  uint64_t media_duration, leading, presentation;
  int64_t media_start;
} TrackTime;

static int movie_time(const AVStream *stream, const Mp4Track *track, TrackTime *time)
{
  int64_t start = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
  if (start < 0 || start < track->first_dts || start >= track->max_end)
    return AVERROR(EINVAL);
  uint64_t span = (uint64_t)track->max_end - (uint64_t)track->first_dts;
  uint64_t skip = (uint64_t)start - (uint64_t)track->first_dts;
  if (span > INT64_MAX)
    return AVERROR(EOVERFLOW);
  time->media_start = (int64_t)skip;
  time->media_duration = span;
  int64_t duration = track->max_end - start;
  if (stream->duration > 0 && stream->duration < duration)
    duration = stream->duration;
  int64_t leading = av_rescale(start, AV_TIME_BASE, stream->time_base.den);
  int64_t presentation = av_rescale(duration, AV_TIME_BASE, stream->time_base.den);
  if (leading < 0 || presentation <= 0 || leading > INT64_MAX - presentation)
    return AVERROR(EOVERFLOW);
  time->leading = leading;
  time->presentation = presentation;
  return 0;
}

static void write_track(Boxes *b, const AVStream *stream, const Mp4Track *track, TrackTime time, unsigned id)
{
  int video = stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO;
  size_t tr = box(b, "trak");
  size_t tk = box(b, "tkhd");
  u32(b, (1 << 24) | 7); zeros(b, 16);
  u32(b, id); u32(b, 0); u64(b, time.leading + time.presentation);
  zeros(b, 12); u16(b, video ? 0 : 256); u16(b, 0); identity(b);
  u32(b, (uint32_t)stream->codecpar->width << 16);
  u32(b, (uint32_t)stream->codecpar->height << 16);
  endbox(b, tk);
  size_t ed = box(b, "edts"), el = box(b, "elst");
  u32(b, 1 << 24); u32(b, time.leading ? 2 : 1);
  if (time.leading) {
    u64(b, time.leading); u64(b, UINT64_MAX); u32(b, 65536);
  }
  u64(b, time.presentation); u64(b, time.media_start); u32(b, 65536);
  endbox(b, el); endbox(b, ed);
  size_t md = box(b, "mdia"), mh = box(b, "mdhd");
  u32(b, 1 << 24); zeros(b, 16);
  u32(b, stream->time_base.den); u64(b, time.media_duration);
  u16(b, 0x55c4); u16(b, 0);
  endbox(b, mh);
  size_t hd = box(b, "hdlr");
  zeros(b, 8); put(b, video ? "vide" : "soun", 4); zeros(b, 13);
  endbox(b, hd);
  size_t mi = box(b, "minf");
  size_t media_header = box(b, video ? "vmhd" : "smhd");
  u32(b, video ? 1 : 0); zeros(b, video ? 8 : 4);
  endbox(b, media_header);
  size_t di = box(b, "dinf"), dr = box(b, "dref");
  u32(b, 0); u32(b, 1);
  size_t url = box(b, "url ");
  u32(b, 1);
  endbox(b, url); endbox(b, dr); endbox(b, di);
  sample_tables(b, stream, track, id);
  endbox(b, mi); endbox(b, md); endbox(b, tr);
}

static void close_mp4_output(AVFormatContext *ctx)
{
  Mp4Output *mp4 = ctx->priv_data;
  if (!mp4)
    return;
  for (unsigned i = 0; i < mp4->count; i++)
    av_free(mp4->tracks[i].samples);
  av_free(mp4->tracks);
  av_freep(&ctx->priv_data);
}

static int write_mp4_header(AVFormatContext *ctx, AVDictionary **opts)
{
  static const uint8_t header[] = {
    0,0,0,24,'f','t','y','p','i','s','o','m',0,0,2,0,'i','s','o','m','m','p','4','2',
    0,0,0,1,'m','d','a','t',0,0,0,0,0,0,0,0
  };
  (void)opts;
  if (ctx->priv_data || !ctx->pb || !ctx->pb->write_flag ||
      !(ctx->pb->seekable & AVIO_SEEKABLE_NORMAL) || !ctx->nb_streams || ctx->nb_streams > 128)
    return AVERROR(EINVAL);
  for (unsigned i = 0; i < ctx->nb_streams; i++) {
    const AVStream *s = ctx->streams[i];
    const AVCodecParameters *p = s->codecpar;
    if (!p->extradata || p->extradata_size < 1 || p->extradata_size > (1 << 20) ||
        s->time_base.num != 1 || s->time_base.den <= 0)
      return AVERROR(EINVAL);
    if (p->codec_id == AV_CODEC_ID_H264 && p->codec_type == AVMEDIA_TYPE_VIDEO) {
      if (p->width < 1 || p->width > UINT16_MAX || p->height < 1 || p->height > UINT16_MAX ||
          p->extradata_size < 7 || p->extradata[0] != 1)
        return AVERROR(EINVAL);
    } else if (p->codec_id == AV_CODEC_ID_AAC && p->codec_type == AVMEDIA_TYPE_AUDIO) {
      if (p->sample_rate <= 0 || p->channels < 1 || p->channels > 64)
        return AVERROR(EINVAL);
    } else {
      return AVERROR_PATCHWELCOME;
    }
  }
  if (avio_tell(ctx->pb) != 0)
    return AVERROR(EINVAL);
  Mp4Output *mp4 = av_mallocz(sizeof *mp4);
  if (!mp4)
    return AVERROR(ENOMEM);
  mp4->tracks = av_mallocz(ctx->nb_streams * sizeof(*mp4->tracks));
  if (!mp4->tracks) {
    av_free(mp4);
    return AVERROR(ENOMEM);
  }
  mp4->count = ctx->nb_streams;
  mp4->mdat = 24;
  ctx->priv_data = mp4;
  avio_write(ctx->pb, header, sizeof header);
  return ctx->pb->error;
}

static int write_mp4_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  Mp4Output *mp4 = ctx->priv_data;
  if (mp4->finalized)
    return AVERROR(EINVAL);
  if (!pkt)
    return ctx->pb->error;
  if (pkt->stream_index < 0 || (unsigned)pkt->stream_index >= mp4->count ||
      !pkt->data || pkt->size <= 0 || pkt->dts == AV_NOPTS_VALUE || pkt->pts == AV_NOPTS_VALUE ||
      pkt->duration < 0 || pkt->duration > UINT32_MAX || pkt->pts > INT64_MAX - pkt->duration)
    return AVERROR(EINVAL);
  /* A zero-duration fragment sample contributes no time to the output track. */
  if (!pkt->duration)
    return 0;
  int64_t offset;
  if (pkt->pts >= pkt->dts) {
    uint64_t d = (uint64_t)pkt->pts - (uint64_t)pkt->dts;
    if (d > UINT32_MAX)
      return AVERROR(EINVAL);
    offset = d;
  } else {
    uint64_t d = (uint64_t)pkt->dts - (uint64_t)pkt->pts;
    if (d > (uint64_t)INT32_MAX + 1)
      return AVERROR(EINVAL);
    offset = -(int64_t)d;
  }
  Mp4Track *track = &mp4->tracks[pkt->stream_index];
  uint64_t step = 0;
  if (track->count) {
    step = (uint64_t)pkt->dts - (uint64_t)track->last_dts;
    if (pkt->dts <= track->last_dts || step > UINT32_MAX)
      return AVERROR(EINVAL);
  }
  if (mp4->total >= 8000000)
    return AVERROR(EFBIG);
  if (track->count == track->capacity) {
    unsigned capacity = track->capacity ? track->capacity * 2 : 64;
    Mp4Sample *samples = av_realloc(track->samples, (size_t)capacity * sizeof(*samples));
    if (!samples)
      return AVERROR(ENOMEM);
    track->capacity = capacity;
    track->samples = samples;
  }
  int64_t position = avio_tell(ctx->pb);
  avio_write(ctx->pb, pkt->data, pkt->size);
  if (ctx->pb->error)
    return ctx->pb->error;
  if (track->count)
    track->samples[track->count - 1].duration = (uint32_t)step;
  else {
    track->first_dts = pkt->dts;
    track->max_end = INT64_MIN;
  }
  track->samples[track->count++] = (Mp4Sample){
    position, pkt->size, pkt->duration, offset, !!(pkt->flags & AV_PKT_FLAG_KEY)
  };
  track->last_dts = pkt->dts;
  if (pkt->pts + pkt->duration > track->max_end)
    track->max_end = pkt->pts + pkt->duration;
  mp4->total++;
  return 0;
}

static int write_mp4_trailer(AVFormatContext *ctx)
{
  Mp4Output *mp4 = ctx->priv_data;
  if (ctx->pb->error)
    return ctx->pb->error;
  if (mp4->finalized)
    return 0;
  TrackTime times[128];
  uint64_t length = 0;
  for (unsigned i = 0; i < mp4->count; i++) {
    if (!mp4->tracks[i].count)
      return AVERROR(EINVAL);
    int ret = movie_time(ctx->streams[i], &mp4->tracks[i], &times[i]);
    if (ret < 0)
      return ret;
    uint64_t end = times[i].leading + times[i].presentation;
    if (end > length)
      length = end;
  }
  Boxes b = {0};
  size_t moov = box(&b, "moov"), mvhd = box(&b, "mvhd");
  u32(&b, 1 << 24); zeros(&b, 16); u32(&b, AV_TIME_BASE); u64(&b, length);
  u32(&b, 65536); u16(&b, 256); zeros(&b, 10); identity(&b); zeros(&b, 24);
  u32(&b, mp4->count + 1);
  endbox(&b, mvhd);
  for (unsigned i = 0; i < mp4->count; i++)
    write_track(&b, ctx->streams[i], &mp4->tracks[i], times[i], i + 1);
  endbox(&b, moov);
  int ret = b.error;
  if (ret >= 0) {
    int64_t end = avio_tell(ctx->pb);
    uint64_t size = end - mp4->mdat;
    uint8_t field[8];
    write32(field, size >> 32);
    write32(field + 4, size);
    if (avio_seek(ctx->pb, mp4->mdat + 8, SEEK_SET) != mp4->mdat + 8)
      ret = AVERROR(EIO);
    else {
      avio_write(ctx->pb, field, sizeof field);
      if (ctx->pb->error)
        ret = ctx->pb->error;
      else if (avio_seek(ctx->pb, end, SEEK_SET) != end)
        ret = AVERROR(EIO);
      else {
        avio_write(ctx->pb, b.data, (int)b.size);
        avio_flush(ctx->pb);
        ret = ctx->pb->error;
        if (!ret)
          mp4->finalized = 1;
      }
    }
  }
  av_free(b.data);
  return ret;
}

const AVOutputFormat cats_mp4_muxer = {
  .name = "mp4", .long_name = "ISO base media (AVC and AAC)", .extensions = "mp4,m4a",
  .audio_codec = AV_CODEC_ID_AAC, .video_codec = AV_CODEC_ID_H264,
  .write_header = write_mp4_header, .write_packet = write_mp4_packet,
  .write_trailer = write_mp4_trailer, .close = close_mp4_output
};
