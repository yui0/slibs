/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "libavformat/avformat.h"
#include "libcats/codec.h"
#include "cats_h264.h"

#define CHECK(x) do { \
  if (!(x)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); \
    exit(1); \
  } \
} while (0)

typedef struct {
  uint8_t *bytes;
  size_t length, offset;
} File;

static File load_file(const char *path)
{
  File file = {0};
  FILE *f = fopen(path, "rb");
  CHECK(f && !fseek(f, 0, SEEK_END));
  long n = ftell(f);
  CHECK(n > 0 && !fseek(f, 0, SEEK_SET));
  file.length = (size_t)n;
  file.bytes = av_malloc(file.length);
  CHECK(file.bytes && fread(file.bytes, 1, file.length, f) == file.length);
  CHECK(!fclose(f));
  return file;
}

static int read_chunk(void *opaque, uint8_t *out, int capacity)
{
  File *file = opaque;
  size_t remaining = file->length - file->offset;
  size_t count = remaining < (size_t)capacity ? remaining : (size_t)capacity;
  if (!count)
    return AVERROR_EOF;
  memcpy(out, file->bytes + file->offset, count);
  file->offset += count;
  return (int)count;
}

static AVFormatContext *open_custom(File *file, AVIOContext **io, const AVInputFormat *fmt)
{
  AVFormatContext *ctx = avformat_alloc_context();
  uint8_t *buf = av_malloc(256);
  CHECK(ctx && buf);
  file->offset = 0;
  *io = avio_alloc_context(buf, 256, 0, file, read_chunk, NULL, NULL);
  CHECK(*io);
  ctx->pb = *io;
  CHECK(!avformat_open_input(&ctx, NULL, fmt, NULL));
  return ctx;
}

typedef struct {
  unsigned video_frames, audio_frames;
  int64_t audio_pts;
  cats_video video;
  cats_audio audio;
} DecodeResult;

static int drain(AVCodecContext *codec, AVFrame *frame, DecodeResult *got)
{
  int ret;
  while (!(ret = avcodec_receive_frame(codec, frame))) {
    if (codec->codec_type == AVMEDIA_TYPE_VIDEO) {
      unsigned i = got->video_frames++;
      CHECK(frame->width == 32 && frame->height == 32 && frame->format == AV_PIX_FMT_RGBA);
      CHECK(i < got->video.frames && frame->pts == (int64_t)i * 1024 && frame->key_frame == !i);
      CHECK(!memcmp(frame->data[0], got->video.rgba + (size_t)i * 32 * 32 * 4, 32 * 32 * 4));
    } else {
      CHECK(frame->format == AV_SAMPLE_FMT_S16 && frame->channels == 1 && frame->sample_rate == 44100);
      CHECK(frame->nb_samples == 1024 && frame->pts == got->audio_pts);
      CHECK(got->audio_frames < got->audio.frames);
      const int16_t *samples = (const int16_t *)frame->data[0];
      size_t count = got->audio.frames - got->audio_frames;
      if (count > 1024)
        count = 1024;
      for (unsigned i = 0; i < count; i++)
        CHECK(samples[i] == got->audio.pcm[got->audio_frames + i]);
      got->audio_frames += 1024;
    }
  }
  CHECK(ret == AVERROR(EAGAIN) || ret == AVERROR_EOF);
  return ret;
}

static AVCodecContext *open_decoder(const AVStream *stream)
{
  const AVCodec *decoder = avcodec_find_decoder(stream->codecpar->codec_id);
  AVCodecContext *codec = avcodec_alloc_context3(decoder);
  CHECK(decoder && codec && !avcodec_parameters_to_context(codec, stream->codecpar));
  CHECK(codec->extradata != stream->codecpar->extradata && codec->extradata_size == stream->codecpar->extradata_size);
  CHECK(!avcodec_open2(codec, decoder, NULL));
  return codec;
}

static void check_decode(const char *path, File *file)
{
  AVFormatContext *ctx = NULL;
  AVPacket *pkt = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  DecodeResult got = {0};
  AVCodecContext *codecs[2];
  unsigned packets[2] = {0, 0};
  CHECK(pkt && frame);
  CHECK(!cats_shared_h264_mp4_decode(file->bytes, file->length, &got.video));
  CHECK(!cats_shared_aac_m4a_decode(file->bytes, file->length, &got.audio));
  CHECK(!avformat_open_input(&ctx, path, NULL, NULL));
  CHECK(!avformat_find_stream_info(ctx, NULL) && ctx->nb_streams == 2);
  CHECK(av_find_best_stream(ctx, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0) == 0);
  CHECK(av_find_best_stream(ctx, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0) == 1);
  CHECK(ctx->streams[0]->codecpar->codec_id == AV_CODEC_ID_H264 &&
        ctx->streams[0]->time_base.den == 10240 && ctx->streams[0]->nb_frames == 8 &&
        ctx->streams[0]->duration == 8192 && ctx->streams[0]->start_time == 0);
  CHECK(ctx->streams[1]->codecpar->codec_id == AV_CODEC_ID_AAC &&
        ctx->streams[1]->time_base.den == 44100 && ctx->streams[1]->nb_frames == 32 &&
        ctx->streams[1]->duration == 32918 && ctx->streams[1]->start_time == 0);
  codecs[0] = open_decoder(ctx->streams[0]);
  codecs[1] = open_decoder(ctx->streams[1]);
  int r;
  while (!(r = av_read_frame(ctx, pkt))) {
    int stream = pkt->stream_index;
    CHECK(stream == 0 || stream == 1);
    CHECK(pkt->pos >= 0 && pkt->size > 0 && (uint64_t)pkt->pos + pkt->size <= file->length);
    CHECK(!memcmp(pkt->data, file->bytes + pkt->pos, (size_t)pkt->size));
    printf("packet|stream_index=%d|pts=%" PRId64 "|dts=%" PRId64 "|duration=%" PRId64
           "|size=%d|pos=%" PRId64 "|flags=%c\n", stream, pkt->pts, pkt->dts,
           pkt->duration, pkt->size, pkt->pos, pkt->flags & AV_PKT_FLAG_KEY ? 'K' : '_');
    CHECK(pkt->pts == (int64_t)packets[stream]++ * 1024 && pkt->dts == pkt->pts);
    got.audio_pts = pkt->pts;
    r = avcodec_send_packet(codecs[stream], pkt);
    if (r == AVERROR(EAGAIN)) {
      drain(codecs[stream], frame, &got);
      r = avcodec_send_packet(codecs[stream], pkt);
    }
    CHECK(!r);
    drain(codecs[stream], frame, &got);
  }
  CHECK(r == AVERROR_EOF && packets[0] == 8 && packets[1] == 32);
  avformat_close_input(&ctx);
  for (unsigned i = 0; i < 2; i++) {
    CHECK(!avcodec_send_packet(codecs[i], NULL));
    CHECK(drain(codecs[i], frame, &got) == AVERROR_EOF);
    avcodec_free_context(&codecs[i]);
  }
  CHECK(got.audio_frames == 32 * 1024 && got.video_frames == 8);
  cats_video_free(&got.video);
  cats_audio_free(&got.audio);
  av_packet_free(&pkt);
  av_frame_free(&frame);
}

static void check_seek(File *file)
{
  AVIOContext *io = NULL;
  const AVInputFormat *fmt = av_find_input_format("mp4");
  CHECK(fmt && fmt == av_find_input_format("mov"));
  AVFormatContext *ctx = open_custom(file, &io, fmt);
  AVPacket *pkt = av_packet_alloc();
  CHECK(pkt);
  CHECK(!av_seek_frame(ctx, 0, 4096, AVSEEK_FLAG_BACKWARD));
  CHECK(!av_read_frame(ctx, pkt) && pkt->stream_index == 0 && pkt->pts == 0 && (pkt->flags & AV_PKT_FLAG_KEY));
  CHECK(!av_seek_frame(ctx, 0, 2048, AVSEEK_FLAG_ANY));
  do {
    CHECK(!av_read_frame(ctx, pkt));
  } while (pkt->stream_index != 0);
  CHECK(pkt->pts == 2048 && !(pkt->flags & AV_PKT_FLAG_KEY));
  CHECK(av_seek_frame(ctx, 2, 0, 0) == AVERROR(EINVAL));
  CHECK(!cats_avformat_seek_track(ctx, 1, 0, 0));
  CHECK(!cats_avformat_read_track(ctx, 1, pkt) && pkt->stream_index == 1 && !pkt->pts);
  CHECK(!cats_avformat_seek_track(ctx, 0, 0, AVSEEK_FLAG_BACKWARD));
  CHECK(!cats_avformat_read_track(ctx, 0, pkt) && pkt->stream_index == 0 && !pkt->pts);
  CHECK(!cats_avformat_read_track(ctx, 1, pkt) && pkt->stream_index == 1 && pkt->pts == 1024);
  CHECK(cats_avformat_seek_track(ctx, 0, AV_NOPTS_VALUE, 0) == AVERROR(EINVAL));
  CHECK(av_seek_frame(ctx, 0, 1, AVSEEK_FLAG_BYTE) == AVERROR(ENOSYS));
  avformat_close_input(&ctx);
  av_free(io->buffer);
  avio_context_free(&io);
  av_packet_free(&pkt);
}

static unsigned drain_reordered(AVCodecContext *codec, AVFrame *frame, const cats_video *video,
                                unsigned index, int eos)
{
  int ret;
  while (!(ret = avcodec_receive_frame(codec, frame))) {
    CHECK(index < video->frames && frame->pts == (int64_t)index);
    CHECK(!memcmp(frame->data[0], video->rgba + (size_t)index * 32 * 32 * 4, 32 * 32 * 4));
    index++;
  }
  CHECK(ret == (eos ? AVERROR_EOF : AVERROR(EAGAIN)));
  return index;
}

static int collect_fragment(void *opaque, const uint8_t *bytes, size_t size)
{
  File *file = opaque;
  CHECK(size <= SIZE_MAX - file->length);
  uint8_t *grown = av_realloc(file->bytes, file->length + size);
  if (!grown)
    return -1;
  file->bytes = grown;
  memcpy(grown + file->length, bytes, size);
  file->length += size;
  return 0;
}

static void check_video_packets(AVFormatContext *ctx, const cats_video *decoded)
{
  AVPacket *pkt = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  unsigned count = 0, boundary = 0, reordered = 0;
  CHECK(pkt && frame && ctx->nb_streams == 1 && ctx->streams[0]->time_base.den == 25);
  AVCodecContext *codec = open_decoder(ctx->streams[0]);
  int ret;
  while (!(ret = av_read_frame(ctx, pkt))) {
    if (pkt->pts != pkt->dts)
      reordered++;
    CHECK(pkt->duration == 1);
    /* The decoder streams: pictures come out in display order as the reorder window allows. */
    ret = avcodec_send_packet(codec, pkt);
    if (ret == AVERROR(EAGAIN)) {
      count = drain_reordered(codec, frame, decoded, count, 0);
      boundary++;
      ret = avcodec_send_packet(codec, pkt);
    }
    CHECK(!ret);
    count = drain_reordered(codec, frame, decoded, count, 0);
  }
  CHECK(ret == AVERROR_EOF && reordered && !boundary);
  CHECK(!avcodec_send_packet(codec, NULL));
  CHECK(drain_reordered(codec, frame, decoded, count, 1) == decoded->frames);
  CHECK(!av_seek_frame(ctx, 0, 5, AVSEEK_FLAG_BACKWARD));
  avcodec_flush_buffers(codec);
  CHECK(!av_read_frame(ctx, pkt) && pkt->pts == 4 && (pkt->flags & AV_PKT_FLAG_KEY));
  CHECK(!avcodec_send_packet(codec, pkt));
  avcodec_free_context(&codec);
  av_frame_free(&frame);
  av_packet_free(&pkt);
}

typedef struct {
  FILE *file;
  uint64_t length;
  size_t bytes_read;
  int would_block;
} SparseFile;

static int read_sparse(void *opaque, uint8_t *buf, int size)
{
  SparseFile *sparse = opaque;
  if (sparse->would_block) {
    sparse->would_block = 0;
    return AVERROR(EAGAIN);
  }
  size_t got = fread(buf, 1, (size_t)size, sparse->file);
  sparse->bytes_read += got;
  if (!got)
    return ferror(sparse->file) ? AVERROR(EIO) : AVERROR_EOF;
  return (int)got;
}

static int64_t seek_sparse(void *opaque, int64_t offset, int whence)
{
  SparseFile *sparse = opaque;
  if (whence == AVSEEK_SIZE)
    return (int64_t)sparse->length;
  if (fseeko(sparse->file, (off_t)offset, whence))
    return AVERROR(errno);
  return ftello(sparse->file);
}

static void write_u64(uint8_t *p, uint64_t value)
{
  for (int i = 7; i >= 0; i--) {
    p[i] = value & 255;
    value >>= 8;
  }
}

static void check_sparse_mp4(const File *original, const cats_video *decoded)
{
  const uint64_t gap = (UINT64_C(1) << 32) + 4096;
  uint8_t free_box[16] = {0, 0, 0, 1, 'f', 'r', 'e', 'e'};
  uint8_t *bytes = av_malloc(original->length);
  cats_h264__mp4_span1474 root = {bytes, original->length}, movie, track, mdia, minf, stbl, table;
  CHECK(bytes);
  memcpy(bytes, original->bytes, original->length);
  CHECK(!cats_h264__mp4_child1474(root, "moov", &movie) &&
        !cats_h264__mp4_child1474(movie, "trak", &track) &&
        !cats_h264__mp4_child1474(track, "mdia", &mdia) &&
        !cats_h264__mp4_child1474(mdia, "minf", &minf) &&
        !cats_h264__mp4_child1474(minf, "stbl", &stbl) &&
        !cats_h264__mp4_child1474(stbl, "co64", &table));
  unsigned chunks = cats_h264__mp4_read1474(table.p + 4, 4);
  CHECK(chunks == 2 && table.n >= 8 + chunks * 8);
  for (unsigned i = 0; i < chunks; i++) {
    uint8_t *offset = bytes + (table.p - bytes) + 8 + i * 8;
    write_u64(offset, cats_h264__mp4_read1474(offset, 8) + gap);
  }
  size_t ftyp_size = (size_t)cats_h264__mp4_read1474(bytes, 4);
  CHECK(ftyp_size >= 8 && ftyp_size < original->length && !memcmp(bytes + 4, "ftyp", 4));
  write_u64(free_box + 8, gap);
  char path[] = "/tmp/cats-mov-co64-XXXXXX";
  int fd = mkstemp(path);
  CHECK(fd >= 0);
  FILE *file = fdopen(fd, "w+b");
  CHECK(file);
  CHECK(fwrite(bytes, 1, ftyp_size, file) == ftyp_size &&
        fwrite(free_box, 1, sizeof(free_box), file) == sizeof(free_box) &&
        !fseeko(file, (off_t)(ftyp_size + gap), SEEK_SET) &&
        fwrite(bytes + ftyp_size, 1, original->length - ftyp_size, file) == original->length - ftyp_size &&
        !fflush(file) && !fseeko(file, 0, SEEK_SET));
  av_free(bytes);

  AVFormatContext *ctx = NULL;
  AVPacket *pkt = av_packet_alloc();
  CHECK(pkt && !avformat_open_input(&ctx, path, NULL, NULL));
  CHECK(!unlink(path));
  CHECK(!av_read_frame(ctx, pkt) && pkt->pos > (INT64_C(1) << 32) && pkt->pts == 0);
  CHECK(!av_seek_frame(ctx, 0, 0, AVSEEK_FLAG_BACKWARD));
  check_video_packets(ctx, decoded);
  avformat_close_input(&ctx);

  uint8_t *buf = av_malloc(32);
  SparseFile sparse = {.file = file, .length = original->length + gap};
  CHECK(buf);
  AVIOContext *io = avio_alloc_context(buf, 32, 0, &sparse, read_sparse, NULL, seek_sparse);
  ctx = avformat_alloc_context();
  CHECK(io && ctx);
  ctx->pb = io;
  CHECK(!avformat_open_input(&ctx, NULL, NULL, NULL));
  CHECK(sparse.bytes_read < 4096);
  sparse.would_block = 1;
  CHECK(av_read_frame(ctx, pkt) == AVERROR(EAGAIN));
  check_video_packets(ctx, decoded);
  CHECK(sparse.bytes_read < 8192);
  avformat_close_input(&ctx);
  av_free(io->buffer);
  avio_context_free(&io);
  av_packet_free(&pkt);
  CHECK(!fclose(file));
}

static void check_reordered_gops(void)
{
  enum { W = 32, H = 32, FRAMES = 8, GOP = 4, FRAME_SIZE = W * H * 3 / 2 };
  uint8_t yuv[FRAMES * FRAME_SIZE];
  File file = {0}, fragments = {0};
  cats_video decoded = {0};
  AVIOContext *io = NULL;
  cats_h264_fmp4_stream_v1475 encoder;
  memset(yuv, 128, sizeof yuv);
  for (unsigned i = 0; i < FRAMES; i++) {
    for (unsigned y = 0; y < H; y++) {
      for (unsigned x = 0; x < W; x++)
        yuv[i * FRAME_SIZE + y * W + x] = (uint8_t)(40 + (x * 3 + y + i * 7) % 160);
    }
  }
  CHECK(!cats_h264_encode_mp4_b_v1474(yuv, sizeof yuv, FRAME_SIZE, W, H, FRAMES,
                                    GOP, 1, 4, 4, NULL, 0, 0, 25, 1, 0,
                                    &file.bytes, &file.length, NULL));
  CHECK(!cats_shared_h264_mp4_decode(file.bytes, file.length, &decoded) && decoded.frames == FRAMES);
  AVFormatContext *ctx = open_custom(&file, &io, NULL);
  check_video_packets(ctx, &decoded);
  avformat_close_input(&ctx);
  av_free(io->buffer);
  avio_context_free(&io);

  CHECK(!cats_h264_fmp4_init_v1475(&encoder, collect_fragment, &fragments, W, H, GOP, 1, 4, 4, 0, 25, 1, 0));
  for (unsigned i = 0; i < FRAMES; i += GOP)
    CHECK(!cats_h264_fmp4_push_v1475(&encoder, yuv + i * FRAME_SIZE, GOP * FRAME_SIZE,
                                   FRAME_SIZE, GOP, NULL, 0, NULL));
  CHECK(!cats_h264_fmp4_finish_v1475(&encoder));
  ctx = open_custom(&fragments, &io, NULL);
  check_video_packets(ctx, &decoded);
  avformat_close_input(&ctx);
  av_free(io->buffer);
  avio_context_free(&io);
  check_sparse_mp4(&file, &decoded);

  cats_video_free(&decoded);
  av_free(fragments.bytes);
  av_free(file.bytes);
}

static void check_interleaved_fragments(const char *path)
{
  AVFormatContext *ctx = NULL;
  AVPacket *pkt = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  AVCodecContext *codecs[2];
  File file = load_file(path);
  unsigned packets[2] = {0}, frames[2] = {0};
  int64_t prior_dts[2] = {AV_NOPTS_VALUE, AV_NOPTS_VALUE};
  CHECK(pkt && frame && !avformat_open_input(&ctx, path, NULL, NULL));
  CHECK(!avformat_find_stream_info(ctx, NULL) && ctx->nb_streams == 2);
  CHECK(ctx->streams[0]->codecpar->codec_id == AV_CODEC_ID_H264 &&
        ctx->streams[0]->nb_frames == 8 && ctx->streams[0]->time_base.den == 10240);
  CHECK(ctx->streams[1]->codecpar->codec_id == AV_CODEC_ID_AAC &&
        ctx->streams[1]->nb_frames == 32 && ctx->streams[1]->time_base.den == 44100);
  codecs[0] = open_decoder(ctx->streams[0]);
  codecs[1] = open_decoder(ctx->streams[1]);
  int ret;
  while (!(ret = av_read_frame(ctx, pkt))) {
    int stream = pkt->stream_index;
    CHECK((stream == 0 || stream == 1) && pkt->pos >= 0 && pkt->size > 0 &&
          (uint64_t)pkt->pos + pkt->size <= file.length);
    CHECK(!memcmp(pkt->data, file.bytes + pkt->pos, (size_t)pkt->size));
    unsigned index = packets[stream]++;
    if (!stream) {
      CHECK(pkt->pts == (index ? 787 + (int64_t)(index - 1) * 1024 : 0));
      CHECK(pkt->duration == (index ? 1024 : 787));
      CHECK(!!(pkt->flags & AV_PKT_FLAG_KEY) == !index);
    } else {
      CHECK(pkt->pts == (index ? (int64_t)(index - 1) * 1024 : 0));
      CHECK(pkt->duration == (!index ? 0 : index == 31 ? 1174 : 1024));
    }
    CHECK(pkt->pts == pkt->dts && pkt->dts >= prior_dts[stream]);
    prior_dts[stream] = pkt->dts;
    CHECK(!avcodec_send_packet(codecs[stream], pkt));
    while (!(ret = avcodec_receive_frame(codecs[stream], frame))) {
      CHECK(stream == 1 && frame->sample_rate == 44100 && frame->nb_samples == 1024);
      frames[stream]++;
    }
    CHECK(ret == AVERROR(EAGAIN));
  }
  CHECK(ret == AVERROR_EOF);
  for (unsigned i = 0; i < 2; i++) {
    CHECK(!avcodec_send_packet(codecs[i], NULL));
    while (!(ret = avcodec_receive_frame(codecs[i], frame))) {
      CHECK(!i && frame->width == 32 && frame->height == 32 && frame->format == AV_PIX_FMT_RGBA);
      CHECK(frame->pts == (frames[i] ? 787 + (int64_t)(frames[i] - 1) * 1024 : 0));
      frames[i]++;
    }
    CHECK(ret == AVERROR_EOF);
    avcodec_free_context(&codecs[i]);
  }
  CHECK(packets[0] == 8 && packets[1] == 32 && frames[0] == 8 && frames[1] == 32);
  avformat_close_input(&ctx);
  av_packet_free(&pkt);
  av_frame_free(&frame);
  av_free(file.bytes);
}

static void test_hevc(void)
{
  AVFormatContext *format = NULL;
  AVPacket *packet = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  File raw = load_file("../tests/fixtures/hevc-intra.hevc");
  cats_image expected = {0};
  CHECK(packet && frame && !cats_shared_hevc_decode(raw.bytes, raw.length, &expected));
  av_free(raw.bytes);
  CHECK(!avformat_open_input(&format, "../tests/fixtures/hevc-intra.mp4", NULL, NULL));
  CHECK(format->nb_streams == 1);
  const AVCodecParameters *par = format->streams[0]->codecpar;
  CHECK(par->codec_id == AV_CODEC_ID_HEVC && par->extradata_size > 23);
  const AVCodec *decoder = avcodec_find_decoder_by_name("hevc");
  CHECK(decoder && decoder == avcodec_find_decoder(AV_CODEC_ID_HEVC));
  AVCodecContext *codec = avcodec_alloc_context3(decoder);
  CHECK(codec && !avcodec_parameters_to_context(codec, par) && !avcodec_open2(codec, decoder, NULL));
  CHECK(!av_read_frame(format, packet) && !avcodec_send_packet(codec, packet));
  CHECK(!avcodec_receive_frame(codec, frame));
  CHECK(frame->format == AV_PIX_FMT_RGBA && frame->pts == packet->pts && frame->key_frame);
  CHECK(frame->width == (int)expected.width && frame->height == (int)expected.height);
  for (unsigned y = 0; y < expected.height; y++)
    CHECK(!memcmp(frame->data[0] + y * frame->linesize[0],
                  expected.rgba + (size_t)y * expected.width * 4, (size_t)expected.width * 4));
  CHECK(av_read_frame(format, packet) == AVERROR_EOF);
  av_packet_free(&packet);
  av_frame_free(&frame);
  avcodec_free_context(&codec);
  avformat_close_input(&format);
  cats_image_free(&expected);
}

int main(int argc, char **argv)
{
  test_hevc();
  CHECK(argc == 3);
  File file = load_file(argv[1]);
  check_decode(argv[1], &file);
  check_seek(&file);
  check_reordered_gops();
  check_interleaved_fragments(argv[2]);
  av_free(file.bytes);
  puts("MP4 packet read, seek and H.264/AAC decode OK (including fragmented and sparse co64 inputs)");
  return 0;
}
