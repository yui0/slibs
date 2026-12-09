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
  int64_t offset, size, cursor;
  int stride, filled;
  AVPacket pending;
} WavInput;

static unsigned le16(const uint8_t *p)
{
  return p[0] | (unsigned)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
  return le16(p) | (uint32_t)le16(p + 2) << 16;
}

static uint64_t le64(const uint8_t *p)
{
  return le32(p) | (uint64_t)le32(p + 4) << 32;
}

static int read_exact(AVIOContext *io, uint8_t *data, int size)
{
  int n = avio_read(io, data, size);
  return n == size ? 0 : n < 0 && n != AVERROR_EOF ? n : AVERROR_INVALIDDATA;
}

static int skip_to(AVIOContext *io, int64_t target)
{
  if (io->seekable & AVIO_SEEKABLE_NORMAL) {
    int64_t pos = avio_seek(io, target, SEEK_SET);
    return pos == target ? 0 : pos < 0 ? (int)pos : AVERROR(EIO);
  }
  int64_t left = target - avio_tell(io);
  uint8_t scratch[4096];
  if (left < 0)
    return AVERROR(ENOSYS);
  while (left) {
    int n = left > (int64_t)sizeof scratch ? (int)sizeof scratch : (int)left;
    int ret = read_exact(io, scratch, n);
    if (ret < 0)
      return ret;
    left -= n;
  }
  return 0;
}

static int read_format(AVIOContext *io, uint64_t size, AVCodecParameters *par)
{
  uint8_t fmt[40];
  static const uint8_t pcm_guid[] = {1,0,0,0,0,0,16,0,128,0,0,170,0,56,155,113};
  if (size < 16)
    return AVERROR_INVALIDDATA;
  int ret = read_exact(io, fmt, 16);
  if (ret < 0)
    return ret;
  unsigned tag = le16(fmt), channels = le16(fmt + 2), rate = le32(fmt + 4);
  uint64_t layout = 0;
  if (tag == 0xfffe) {
    if (size < sizeof fmt)
      return AVERROR_INVALIDDATA;
    ret = read_exact(io, fmt + 16, sizeof fmt - 16);
    if (ret < 0)
      return ret;
    unsigned extension = le16(fmt + 16);
    if (extension < 22 || extension > size - 18)
      return AVERROR_INVALIDDATA;
    if (le16(fmt + 18) != 16 || memcmp(fmt + 24, pcm_guid, sizeof pcm_guid))
      return AVERROR_PATCHWELCOME;
    layout = le32(fmt + 20);
    tag = 1;
  }
  if (tag != 1 || le16(fmt + 14) != 16)
    return AVERROR_PATCHWELCOME;
  if (!channels || channels > 64 || !rate || rate > INT_MAX || le16(fmt + 12) != channels * 2 ||
      (layout && av_get_channel_layout_nb_channels(layout) != (int)channels))
    return AVERROR_INVALIDDATA;
  *par = (AVCodecParameters){
    .codec_type = AVMEDIA_TYPE_AUDIO, .codec_id = AV_CODEC_ID_PCM_S16LE, .format = AV_SAMPLE_FMT_S16,
    .channels = channels, .sample_rate = rate, .bit_rate = (int64_t)rate * channels * 16
  };
  return 0;
}

int cats_wav_open(AVFormatContext *ctx)
{
  AVIOContext *io = ctx->pb;
  int64_t start = avio_tell(io), file_size = avio_size(io);
  uint8_t head[28];
  int ret = avio_read(io, head, 12);
  if (ret < 0 && ret != AVERROR_EOF)
    return ret;
  if (ret < 12 || memcmp(head + 8, "WAVE", 4) ||
      (memcmp(head, "RIFF", 4) && memcmp(head, "RF64", 4)))
    return AVERROR_DEMUXER_NOT_FOUND;

  int rf64 = !memcmp(head, "RF64", 4);
  uint64_t riff_size = le32(head + 4), rf64_data_size = 0;
  if (rf64) {
    if (riff_size != UINT32_MAX)
      return AVERROR_INVALIDDATA;
    ret = read_exact(io, head, 8);
    if (ret < 0)
      return ret;
    uint64_t ds64 = le32(head + 4);
    if (memcmp(head, "ds64", 4) || ds64 < 28)
      return AVERROR_INVALIDDATA;
    ret = read_exact(io, head, sizeof head);
    if (ret < 0)
      return ret;
    riff_size = le64(head);
    rf64_data_size = le64(head + 8);
    if (riff_size < 12 || ds64 + (ds64 & 1) > riff_size - 12)
      return AVERROR_INVALIDDATA;
    if (start > INT64_MAX - 20 - (int64_t)(ds64 + (ds64 & 1)))
      return AVERROR_INVALIDDATA;
    int64_t next = start + 20 + (int64_t)(ds64 + (ds64 & 1));
    if (file_size >= 0 && next > file_size)
      return AVERROR_INVALIDDATA;
    ret = skip_to(io, next);
    if (ret < 0)
      return ret;
  }
  if (start < 0 || start > INT64_MAX - 8 || riff_size > (uint64_t)(INT64_MAX - start - 8))
    return AVERROR_INVALIDDATA;
  int64_t end = start + 8 + (int64_t)riff_size;
  if (file_size >= 0 && end > file_size)
    return AVERROR_INVALIDDATA;

  AVCodecParameters par = {0};
  int64_t data_offset = -1, data_size = 0;
  for (unsigned chunks = 0; chunks < 1000000 && end - avio_tell(io) >= 8; chunks++) {
    ret = read_exact(io, head, 8);
    if (ret < 0)
      return ret;
    int is_data = !memcmp(head, "data", 4);
    uint64_t size = le32(head + 4);
    if (rf64 && size == UINT32_MAX) {
      if (!is_data)
        return AVERROR_PATCHWELCOME;
      size = rf64_data_size;
    }
    int64_t offset = avio_tell(io);
    uint64_t remaining = (uint64_t)(end - offset);
    if (size > remaining || (size & 1) > remaining - size)
      return AVERROR_INVALIDDATA;
    if (is_data && data_offset < 0) {
      data_offset = offset;
      data_size = (int64_t)size;
      if (par.channels)
        break;
      if (!(io->seekable & AVIO_SEEKABLE_NORMAL))
        return AVERROR_INVALIDDATA;
    } else if (!memcmp(head, "fmt ", 4) && !par.channels) {
      ret = read_format(io, size, &par);
      if (ret < 0)
        return ret;
      if (data_offset >= 0)
        break;
    }
    ret = skip_to(io, offset + (int64_t)size + (size & 1));
    if (ret < 0)
      return ret;
  }
  if (data_offset < 0 || !par.channels || data_size % (par.channels * 2))
    return AVERROR_INVALIDDATA;
  if (avio_tell(io) != data_offset) {
    ret = skip_to(io, data_offset);
    if (ret < 0)
      return ret;
  }

  WavInput *wav = av_mallocz(sizeof *wav);
  if (!wav)
    return AVERROR(ENOMEM);
  AVStream *stream = avformat_new_stream(ctx, NULL);
  if (!stream) {
    av_free(wav);
    return AVERROR(ENOMEM);
  }
  wav->stride = par.channels * 2;
  wav->offset = data_offset;
  wav->size = data_size;
  *stream->codecpar = par;
  stream->time_base = av_make_q(1, par.sample_rate);
  stream->duration = wav->size / wav->stride;
  stream->start_time = 0;
  ctx->duration = av_rescale(stream->duration, AV_TIME_BASE, par.sample_rate);
  ctx->start_time = 0;
  ctx->priv_data = wav;
  ctx->iformat = &cats_wav_demuxer;
  return 0;
}

static void close_wav(AVFormatContext *ctx)
{
  WavInput *wav = ctx->priv_data;
  if (wav)
    av_packet_unref(&wav->pending);
  av_freep(&ctx->priv_data);
}

static int read_wav_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  WavInput *wav = ctx->priv_data;
  if (wav->cursor == wav->size)
    return AVERROR_EOF;
  AVPacket *pending = &wav->pending;
  if (!pending->data) {
    int limit = 32768 / wav->stride * wav->stride;
    int64_t left = wav->size - wav->cursor;
    int ret = av_new_packet(pending, left < limit ? (int)left : limit);
    if (ret < 0)
      return ret;
  }
  while (wav->filled < pending->size) {
    int n = avio_read(ctx->pb, pending->data + wav->filled, pending->size - wav->filled);
    if (n < 0)
      return n == AVERROR_EOF ? AVERROR_INVALIDDATA : n;
    wav->filled += n;
  }
  pending->stream_index = 0;
  pending->pts = pending->dts = wav->cursor / wav->stride;
  pending->duration = pending->size / wav->stride;
  pending->pos = wav->offset + wav->cursor;
  pending->flags = AV_PKT_FLAG_KEY | AV_PKT_FLAG_CATS_RAW_PCM;
  wav->cursor += pending->size;
  av_packet_unref(pkt);
  *pkt = *pending;
  memset(pending, 0, sizeof *pending);
  wav->filled = 0;
  return 0;
}

static int seek_wav(AVFormatContext *ctx, int stream, int64_t timestamp, int flags)
{
  WavInput *wav = ctx->priv_data;
  if (stream > 0 || timestamp < 0 || (flags & (AVSEEK_FLAG_BYTE | AVSEEK_FLAG_FRAME)))
    return AVERROR(EINVAL);
  if (!(ctx->pb->seekable & AVIO_SEEKABLE_NORMAL))
    return AVERROR(ENOSYS);
  if (stream < 0)
    timestamp = av_rescale(timestamp, ctx->streams[0]->codecpar->sample_rate, AV_TIME_BASE);
  if (timestamp < 0 || timestamp > wav->size / wav->stride)
    return AVERROR(EINVAL);
  int64_t cursor = timestamp * wav->stride;
  int ret = skip_to(ctx->pb, wav->offset + cursor);
  if (ret < 0)
    return ret;
  av_packet_unref(&wav->pending);
  wav->filled = 0;
  wav->cursor = cursor;
  return 0;
}

const AVInputFormat cats_wav_demuxer = {
  .name = "wav", .long_name = "RIFF/RF64 WAVE", .extensions = "wav",
  .read_packet = read_wav_packet, .read_seek = seek_wav, .close = close_wav
};
