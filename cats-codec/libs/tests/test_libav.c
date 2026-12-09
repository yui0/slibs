/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Round trip through the ffmpeg-like API: frames -> encoder -> muxer -> file -> demuxer
 * -> decoder -> frames. Lossless codecs must give back identical samples/pixels.
 *
 * Basic usage:
 *	make -C libs test
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "libavformat/avformat.h"
#include "libswscale/swscale.h"
#include "libswresample/swresample.h"
#include "libavresample/avresample.h"
#include "libpostproc/postprocess.h"

static int failed;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); failed++; return; } } while (0)

static void write_file_with(AVCodecContext *ec, const AVFrame *frames, int nf, const char *path)
{
  AVFormatContext *oc = NULL;
  AVStream *st;
  AVPacket *pkt = av_packet_alloc();
  int i, rc;
  CHECK(avformat_alloc_output_context2(&oc, NULL, NULL, path) == 0, "output context for %s", path);
  st = avformat_new_stream(oc, ec->codec);
  CHECK(st != NULL, "new stream");
  avcodec_parameters_from_context(st->codecpar, ec);
  CHECK(avio_open(&oc->pb, path, AVIO_FLAG_WRITE) == 0, "avio_open %s", path);
  CHECK(avformat_write_header(oc, NULL) == 0, "write_header");
  for (i = 0; i <= nf; i++) {
    rc = avcodec_send_frame(ec, i < nf ? &frames[i] : NULL);
    CHECK(rc == 0, "send_frame %d", rc);
    while ((rc = avcodec_receive_packet(ec, pkt)) == 0) {
      CHECK(av_interleaved_write_frame(oc, pkt) == 0, "write packet");
      av_packet_unref(pkt);
    }
    CHECK(rc == AVERROR(EAGAIN) || rc == AVERROR_EOF, "receive_packet %d", rc);
  }
  av_write_trailer(oc);
  avio_closep(&oc->pb);
  avformat_free_context(oc);
  av_packet_free(&pkt);
}
static int read_first_frame(const char *path, AVFrame *out, int *codec_id)
{
  AVFormatContext *ic = NULL;
  AVCodecContext *dc;
  AVPacket *pkt = av_packet_alloc();
  const AVCodec *decoder = NULL;
  int rc = avformat_open_input(&ic, path, NULL, NULL);
  if (rc < 0) {
    return rc;
  }
  rc = avformat_find_stream_info(ic, NULL);
  if (rc < 0 || ic->nb_streams != 1) {
    return -1;
  }
  *codec_id = ic->streams[0]->codecpar->codec_id;
  if (av_find_best_stream(ic, ic->streams[0]->codecpar->codec_type, -1, -1, &decoder, 0) != 0 ||
      av_find_best_stream(ic, ic->streams[0]->codecpar->codec_type, 1, -1, NULL, 0) != AVERROR_STREAM_NOT_FOUND) {
    avformat_close_input(&ic);
    av_packet_free(&pkt);
    return -1;
  }
  dc = avcodec_alloc_context3(decoder);
  avcodec_parameters_to_context(dc, ic->streams[0]->codecpar);
  rc = avcodec_open2(dc, NULL, NULL);
  if (rc < 0) {
    return rc;
  }
  rc = av_read_frame(ic, pkt);
  if (rc < 0) {
    return rc;
  }
  rc = avcodec_send_packet(dc, pkt);
  if (rc == 0) {
    rc = avcodec_receive_frame(dc, out);
  }
  av_packet_free(&pkt);
  avcodec_free_context(&dc);
  avformat_close_input(&ic);
  return rc;
}

static void test_image(enum AVCodecID id, const char *path)
{
  const AVCodec *c = avcodec_find_encoder(id);
  AVCodecContext *ec;
  AVFrame *src = av_frame_alloc(), *dst = av_frame_alloc();
  int x, y, cid = 0, rc;
  CHECK(c != NULL, "encoder %s", avcodec_get_name(id));
  ec = avcodec_alloc_context3(c);
  ec->width = 37;
  ec->height = 23;
  ec->pix_fmt = AV_PIX_FMT_RGBA;
  CHECK(avcodec_open2(ec, c, NULL) == 0, "open encoder %s", c->name);
  src->format = AV_PIX_FMT_RGBA;
  src->width = 37;
  src->height = 23;
  av_frame_get_buffer(src, 0);
  for (y = 0; y < 23; y++) {
    for (x = 0; x < 37; x++) {
      uint8_t *p = src->data[0] + y * src->linesize[0] + x * 4;
      p[0] = (uint8_t)(x * 7);
      p[1] = (uint8_t)(y * 11);
      p[2] = (uint8_t)(x ^ y);
      p[3] = 255;
    }
  }
  write_file_with(ec, src, 1, path);
  rc = read_first_frame(path, dst, &cid);
  CHECK(rc == 0, "decode %s: %d", c->name, rc);
  CHECK(cid == (int)id, "probe %s gave %s", c->name, avcodec_get_name((enum AVCodecID)cid));
  CHECK(dst->width == 37 && dst->height == 23 && dst->format == AV_PIX_FMT_RGBA, "frame shape %s", c->name);
  for (y = 0; y < 23; y++) {
    CHECK(!memcmp(src->data[0] + y * src->linesize[0], dst->data[0] + y * dst->linesize[0], 37 * 4), "pixels %s row %d", c->name, y);
  }
  printf("image %-10s ok\n", c->name);
  avcodec_free_context(&ec);
  av_frame_free(&src);
  av_frame_free(&dst);
}
static void test_audio(enum AVCodecID id, const char *path, int exact)
{
  const AVCodec *c = avcodec_find_encoder(id);
  AVCodecContext *ec;
  AVFrame fr[3], *dst = av_frame_alloc();
  int i, k, cid = 0, rc, total = 0;
  CHECK(c != NULL, "encoder %s", avcodec_get_name(id));
  ec = avcodec_alloc_context3(c);
  ec->sample_rate = 44100;
  ec->channels = 2;
  ec->sample_fmt = AV_SAMPLE_FMT_S16;
  CHECK(avcodec_open2(ec, c, NULL) == 0, "open encoder %s", c->name);
  for (k = 0; k < 3; k++) {   /* three frames: the encoder must collect them */
    memset(&fr[k], 0, sizeof fr[k]);
    fr[k].format = AV_SAMPLE_FMT_S16;
    fr[k].nb_samples = 1500 + k * 100;
    fr[k].channels = 2;
    fr[k].sample_rate = 44100;
    av_frame_get_buffer(&fr[k], 0);
    for (i = 0; i < fr[k].nb_samples * 2; i++) {
      ((int16_t *)fr[k].data[0])[i] = (int16_t)(((total + i / 2) * 37 % 4001) * (i & 1 ? -3 : 5));
    }
    total += fr[k].nb_samples;
  }
  write_file_with(ec, fr, 3, path);
  rc = read_first_frame(path, dst, &cid);
  CHECK(rc == 0, "decode %s: %d", c->name, rc);
  CHECK(cid == (int)id, "probe %s gave %s", c->name, avcodec_get_name((enum AVCodecID)cid));
  CHECK(dst->nb_samples == total && dst->channels == 2 && dst->sample_rate == 44100 && dst->format == AV_SAMPLE_FMT_S16,
        "audio shape %s: %d samples %d ch", c->name, dst->nb_samples, dst->channels);
  {
    int off = 0;
    for (k = 0; k < 3; k++) {
      if (exact) {
        CHECK(!memcmp(fr[k].data[0], (int16_t *)dst->data[0] + off * 2, (size_t)fr[k].nb_samples * 4), "samples %s frame %d", c->name, k);
      }
      off += fr[k].nb_samples;
      av_frame_unref(&fr[k]);
    }
  }
  printf("audio %-10s ok\n", c->name);
  avcodec_free_context(&ec);
  av_frame_free(&dst);
}
static void test_wav_packets(const char *path)
{
  AVFormatContext *ctx = NULL;
  AVPacket *pkt = av_packet_alloc();
  CHECK(pkt && !avformat_open_input(&ctx, path, NULL, NULL), "open waveform packets");
  CHECK(!strcmp(ctx->iformat->name, "wav") && ctx->streams[0]->duration == 4800,
        "PCM WAV demux and sample count");
  CHECK(!av_seek_frame(ctx, 0, 4799, 0) && !av_read_frame(ctx, pkt) &&
        pkt->pts == 4799 && pkt->duration == 1 && pkt->size == 4,
        "seek to final sample");
  CHECK(av_read_frame(ctx, pkt) == AVERROR_EOF, "stop at end of PCM data");
  CHECK(!av_seek_frame(ctx, -1, 0, AVSEEK_FLAG_BACKWARD) && !av_read_frame(ctx, pkt) &&
        pkt->pts == 0 && (pkt->flags & AV_PKT_FLAG_CATS_RAW_PCM), "rewind waveform");
  av_packet_free(&pkt);
  avformat_close_input(&ctx);
  puts("WAV PCM packet seek ok");
}
static void test_errors(void)
{
  AVFormatContext *ic = NULL;
  char buf[AV_ERROR_MAX_STRING_SIZE];
  CHECK(avformat_open_input(&ic, "/nonexistent/file.png", NULL, NULL) < 0, "missing file must fail");
  CHECK(avcodec_find_encoder(AV_CODEC_ID_NONE) == NULL, "no encoder for NONE");
  CHECK(avcodec_find_decoder_by_name("mp3") != NULL, "mp3 decoder is provided");
  CHECK(avcodec_find_encoder_by_name("libmp3lame") == avcodec_find_encoder(AV_CODEC_ID_MP3), "mp3 encoder alias");
  CHECK(avcodec_find_decoder_by_name("ac3") == avcodec_find_decoder(AV_CODEC_ID_AC3) &&
        avcodec_find_decoder(AV_CODEC_ID_AC3) != NULL, "ac3 decoder is provided");
  CHECK(avcodec_find_decoder_by_name("eac3") == avcodec_find_decoder(AV_CODEC_ID_EAC3) &&
        avcodec_find_decoder(AV_CODEC_ID_EAC3) != NULL, "eac3 decoder is provided");
  CHECK(avcodec_find_decoder_by_name("vorbis") != NULL, "vorbis decoder is provided");
  CHECK(avcodec_find_decoder_by_name("webp") != NULL, "lossless WebP decoder is provided");
  CHECK(avcodec_find_encoder_by_name("mp3") != NULL, "mp3 encoder is provided");
  av_strerror(AVERROR_EOF, buf, sizeof buf);
  CHECK(!strcmp(buf, "End of file"), "strerror: %s", buf);
  CHECK(av_rescale_q(48000, av_make_q(1, 48000), av_make_q(1, 1000)) == 1000, "rescale");
  printf("errors      ok\n");
}

static void test_sws(void)
{
  uint8_t src[8 * 8 * 4], mid[8 * 8 * 3], back[8 * 8 * 4], small[4 * 4 * 4], big[16 * 16 * 4];
  const uint8_t *sp[1] = {src};
  uint8_t *mp[1] = {mid}, *bp[1] = {back}, *smp[1] = {small}, *bgp[1] = {big};
  int ss[1] = {8 * 4}, ms[1] = {8 * 3}, sms[1] = {4 * 4}, bgs[1] = {16 * 4}, i;
  struct SwsContext *c;
  for (i = 0; i < 8 * 8; i++) {
    src[i * 4] = (uint8_t)i;
    src[i * 4 + 1] = (uint8_t)(i * 3);
    src[i * 4 + 2] = (uint8_t)(255 - i);
    src[i * 4 + 3] = 255;
  }
  c = sws_getContext(8, 8, AV_PIX_FMT_RGBA, 8, 8, AV_PIX_FMT_BGR24, SWS_BILINEAR, NULL, NULL, NULL);
  CHECK(c && sws_scale(c, sp, ss, 0, 8, mp, ms) == 8, "sws RGBA->BGR24");
  sws_freeContext(c);
  CHECK(mid[0] == src[2] && mid[2] == src[0], "BGR24 channel order");
  {
    const uint8_t *mq[1] = {mid};
    c = sws_getContext(8, 8, AV_PIX_FMT_BGR24, 8, 8, AV_PIX_FMT_RGBA, SWS_BILINEAR, NULL, NULL, NULL);
    CHECK(c && sws_scale(c, mq, ms, 0, 8, bp, ss) == 8, "sws BGR24->RGBA");
    sws_freeContext(c);
  }
  CHECK(!memcmp(src, back, sizeof src), "RGBA -> BGR24 -> RGBA is exact");
  c = sws_getContext(8, 8, AV_PIX_FMT_RGBA, 4, 4, AV_PIX_FMT_RGBA, SWS_AREA, NULL, NULL, NULL);
  CHECK(c && sws_scale(c, sp, ss, 0, 8, smp, sms) == 4, "sws area");
  sws_freeContext(c);
  {
    int sum = (src[0] + src[4] + src[32] + src[36] + 2) / 4;
    CHECK(small[0] == sum, "area average %d vs %d", small[0], sum);
  }
  c = sws_getContext(8, 8, AV_PIX_FMT_RGBA, 16, 16, AV_PIX_FMT_RGBA, SWS_POINT, NULL, NULL, NULL);
  CHECK(c && sws_scale(c, sp, ss, 0, 8, bgp, bgs) == 16, "sws point");
  sws_freeContext(c);
  CHECK(!memcmp(big, big + 4, 4) && !memcmp(big, big + 16 * 4, 4) && !memcmp(big, src, 4), "point upscale replicates");
  c = sws_getContext(8, 8, AV_PIX_FMT_RGBA, 3, 5, AV_PIX_FMT_GRAY8, SWS_BICUBIC, NULL, NULL, NULL);
  CHECK(c != NULL, "sws gray");
  {
    uint8_t g[3 * 5];
    uint8_t *gp[1] = {g};
    int gs[1] = {3};
    CHECK(sws_scale(c, sp, ss, 0, 8, gp, gs) == 5, "sws gray scale");
  }
  sws_freeContext(c);
  CHECK(sws_getContext(0, 8, AV_PIX_FMT_RGBA, 8, 8, AV_PIX_FMT_RGBA, 0, NULL, NULL, NULL) == NULL, "reject zero width");
  printf("swscale     ok\n");
}
static void test_swr(void)
{
  enum { N = 4410 };
  static int16_t in[N * 2], out[N * 2 + 16], a[N + 64], b[N + 64];
  static float fl[N * 2];
  struct SwrContext *s;
  const uint8_t *ip[1];
  uint8_t *op[1];
  int i, n, na = 0, nb = 0, pos;
  for (i = 0; i < N; i++) {
    in[i * 2] = (int16_t)(12000 * sin(i * 0.05));
    in[i * 2 + 1] = (int16_t)(-9000 * sin(i * 0.031));
  }
  /* same layout, same rate: exact */
  s = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100, 0, NULL);
  CHECK(s && swr_init(s) == 0, "swr init");
  ip[0] = (const uint8_t *)in;
  op[0] = (uint8_t *)out;
  CHECK(swr_convert(s, op, N, ip, N) == N && !memcmp(in, out, sizeof in), "S16 passthrough exact");
  swr_free(&s);
  /* S16 -> FLT -> S16 is exact */
  s = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_FLT, 44100, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100, 0, NULL);
  swr_init(s);
  op[0] = (uint8_t *)fl;
  CHECK(swr_convert(s, op, N, ip, N) == N, "S16->FLT");
  swr_free(&s);
  s = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_FLT, 44100, 0, NULL);
  swr_init(s);
  ip[0] = (const uint8_t *)fl;
  op[0] = (uint8_t *)out;
  CHECK(swr_convert(s, op, N, ip, N) == N && !memcmp(in, out, sizeof in), "S16->FLT->S16 exact");
  swr_free(&s);
  /* stereo -> mono average, mono -> stereo duplicate */
  s = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_MONO, AV_SAMPLE_FMT_S16, 44100, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100, 0, NULL);
  swr_init(s);
  ip[0] = (const uint8_t *)in;
  op[0] = (uint8_t *)a;
  CHECK(swr_convert(s, op, N, ip, N) == N, "downmix");
  CHECK(abs(a[100] - (in[200] + in[201]) / 2) <= 1, "downmix is the average");
  swr_free(&s);
  s = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100, AV_CH_LAYOUT_MONO, AV_SAMPLE_FMT_S16, 44100, 0, NULL);
  swr_init(s);
  ip[0] = (const uint8_t *)a;
  op[0] = (uint8_t *)out;
  CHECK(swr_convert(s, op, N, ip, N) == N && out[200] == a[100] && out[201] == a[100], "upmix duplicates");
  swr_free(&s);
  /* 44100 -> 22050: chunked input must equal one-shot input */
  s = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_MONO, AV_SAMPLE_FMT_S16, 22050, AV_CH_LAYOUT_MONO, AV_SAMPLE_FMT_S16, 44100, 0, NULL);
  swr_init(s);
  for (i = 0; i < N; i++) {
    a[i] = in[i * 2];
  }
  ip[0] = (const uint8_t *)a;
  op[0] = (uint8_t *)b;
  na = swr_convert(s, op, N, ip, N);
  op[0] = (uint8_t *)(b + na);
  na += swr_convert(s, op, 64, NULL, 0);
  swr_free(&s);
  s = swr_alloc_set_opts(NULL, AV_CH_LAYOUT_MONO, AV_SAMPLE_FMT_S16, 22050, AV_CH_LAYOUT_MONO, AV_SAMPLE_FMT_S16, 44100, 0, NULL);
  swr_init(s);
  for (pos = 0; pos < N; pos += 333) {
    int len = N - pos < 333 ? N - pos : 333;
    ip[0] = (const uint8_t *)(a + pos);
    op[0] = (uint8_t *)(out + nb);
    nb += swr_convert(s, op, 400, ip, len);
  }
  op[0] = (uint8_t *)(out + nb);
  nb += swr_convert(s, op, 64, NULL, 0);
  swr_free(&s);
  CHECK(na == nb && na >= N / 2 - 1 && na <= N / 2 + 1, "resampled length %d vs %d (expect ~%d)", na, nb, N / 2);
  CHECK(!memcmp(b, out, (size_t)na * 2), "chunked == one-shot");
  /* the resampled sine must follow the source sine: compare with the analytic value */
  n = 0;
  for (i = 10; i < na - 10; i++) {
    double want = 12000 * sin(i * 2 * 0.05);
    if (fabs(want - b[i]) > 60) {
      n++;
    }
  }
  CHECK(n == 0, "%d resampled samples off the sine", n);
  printf("swresample  ok\n");
}

static void test_avresample(void)
{
  AVAudioResampleContext *ctx = avresample_alloc_context();
  int16_t left[] = {100, 300, 500}, right[] = {-100, -300, -500};
  int16_t output[12] = {0};
  uint8_t *in[] = {(uint8_t *)left, (uint8_t *)right};
  uint8_t *out[] = {(uint8_t *)output};
  int64_t rate = 0;
  CHECK(ctx && !avresample_is_open(ctx), "allocate avresample");
  CHECK(avresample_open(ctx) == AVERROR(EINVAL), "require channel layouts");
  CHECK(!av_opt_set_int(ctx, "in_channel_layout", AV_CH_LAYOUT_STEREO, 0) &&
        !av_opt_set_int(ctx, "out_channel_layout", AV_CH_LAYOUT_STEREO, 0) &&
        !av_opt_set_int(ctx, "in_sample_rate", 24000, 0) &&
        !av_opt_set_int(ctx, "out_sample_rate", 48000, 0) &&
        !av_opt_set_sample_fmt(ctx, "in_sample_fmt", AV_SAMPLE_FMT_S16P, 0),
        "configure avresample");
  CHECK(!av_opt_get_int(ctx, "in_sample_rate", 0, &rate) && rate == 24000,
        "read resampling option");
  CHECK(av_opt_set_int(ctx, "unsupported_option", 0, 0) == AVERROR_OPTION_NOT_FOUND,
        "unknown option fails");
  CHECK(!avresample_open(ctx) && avresample_is_open(ctx), "open avresample");
  CHECK(avresample_convert(ctx, NULL, 0, 0, in, 2, 3) == AVERROR(EINVAL),
        "reject undersized input plane");
  CHECK(!avresample_convert(ctx, NULL, 0, 0, in, sizeof(left), 3),
        "buffer planar input without output");
  CHECK(avresample_available(ctx) == 4 && avresample_get_delay(ctx) == 1,
        "separate ready samples from interpolation tail");
  CHECK(avresample_read(ctx, out, 2) == 2 &&
        output[0] == 100 && output[1] == -100 && output[2] == 200 && output[3] == -200,
        "read interpolated packed stereo");
  CHECK(avresample_read(ctx, NULL, 1) == 1 && avresample_available(ctx) == 1,
        "discard one queued sample");
  CHECK(avresample_convert(ctx, out, sizeof(output), 6, NULL, 0, 0) == 3 &&
        output[0] == 400 && output[1] == -400 &&
        output[2] == 500 && output[3] == -500 && output[4] == 500 && output[5] == -500,
        "flush FIFO and interpolation tail in order");
  CHECK(!avresample_available(ctx) && !avresample_get_delay(ctx), "flush completes");
  avresample_close(ctx);
  CHECK(!avresample_is_open(ctx) && !avresample_open(ctx), "close and reopen");
  avresample_close(ctx);
  double matrix[] = {0, 1, 0.5, 0}, roundtrip[4];
  const int mapping[] = {1, 0}, bad_mapping[] = {2, 0};
  CHECK(avresample_set_channel_mapping(ctx, bad_mapping) == AVERROR(EINVAL),
        "reject out-of-range channel map");
  CHECK(!av_opt_set_int(ctx, "in_sample_rate", 48000, 0) &&
        !avresample_set_channel_mapping(ctx, mapping) &&
        !avresample_set_matrix(ctx, matrix, 2) && !avresample_open(ctx),
        "configure matrix and map before opening");
  CHECK(!avresample_get_matrix(ctx, roundtrip, 2) &&
        !memcmp(matrix, roundtrip, sizeof matrix), "read custom matrix");
  CHECK(avresample_convert(ctx, out, sizeof output, 6, in, sizeof left, 3) == 3 &&
        output[0] == 100 && output[1] == -50 && output[2] == 300 && output[3] == -150,
        "combine custom matrix and channel map");
  avresample_close(ctx);
  CHECK(!av_opt_set_int(ctx, "force_resampling", 1, 0) && !avresample_open(ctx) &&
        !avresample_set_compensation(ctx, 1, 4), "enable compensation at equal rates");
  CHECK(avresample_convert(ctx, out, sizeof output, 6, in, sizeof left, 3) == 3 &&
        output[0] == 100 && output[2] == 250 && output[4] == 400,
        "sample compensation adjusts the interpolation phase");
  CHECK(avresample_convert(ctx, out, sizeof output, 6, NULL, 0, 0) == 1 &&
        output[0] == 500, "flush compensated stream");
  avresample_free(&ctx);
  CHECK(!ctx, "free nulls context");
  printf("avresample  ok\n");
}

static void test_avresample_filter(void)
{
  enum { SAMPLES = 4800, OUTPUT = SAMPLES / 4 };
  int16_t input[SAMPLES], output[OUTPUT];
  uint8_t *src[] = {(uint8_t *)input}, *dst[] = {(uint8_t *)output};
  for (int high = 0; high <= 1; high++) {
    AVAudioResampleContext *ctx = avresample_alloc_context();
    CHECK(ctx && !av_opt_set_int(ctx, "in_channel_layout", AV_CH_LAYOUT_MONO, 0) &&
          !av_opt_set_int(ctx, "out_channel_layout", AV_CH_LAYOUT_MONO, 0) &&
          !av_opt_set_int(ctx, "out_sample_rate", 12000, 0) &&
          !av_opt_set_int(ctx, "filter_size", 16, 0) && !avresample_open(ctx),
          "open anti-aliasing resampler");
    for (int i = 0; i < SAMPLES; i++)
      input[i] = (int16_t)(12000 * sin(i * (high ? 1.178097245096172 : 0.130899693899575)));
    int count = avresample_convert(ctx, dst, sizeof output, OUTPUT, src, sizeof input, SAMPLES);
    CHECK(count > 0 && count < OUTPUT && avresample_get_delay(ctx) > 0, "FIR lookahead");
    dst[0] = (uint8_t *)(output + count);
    int tail = avresample_convert(ctx, dst, (OUTPUT - count) * 2, OUTPUT - count, NULL, 0, 0);
    CHECK(count + tail == OUTPUT && !avresample_available(ctx), "FIR flush sample count");
    for (int i = 32; i < OUTPUT - 32; i++) {
      double expected = high ? 0 : 12000 * sin(i * 0.523598775598299);
      CHECK(fabs(output[i] - expected) < 30, "FIR frequency response at %d", i);
    }
    avresample_free(&ctx);
    dst[0] = (uint8_t *)output;
  }
  puts("avresample FIR ok");
}

static void test_postproc(void)
{
  uint8_t input[3][3][20], output[3][3][20];
  const uint8_t *src[3] = {input[0][0], input[1][0], input[2][0]};
  uint8_t *dst[3] = {output[0][0], output[1][0], output[2][0]};
  int strides[3] = {20, 20, 20};
  int8_t qp[2] = {12, 12};
  pp_context *ctx = pp_get_context(18, 3, PP_FORMAT_444 | PP_CPU_CAPS_AUTO);
  pp_mode *mode = pp_get_mode_by_name_and_quality("hb:y", PP_QUALITY_MAX);
  CHECK(ctx && mode, "postproc context and mode");
  CHECK(!pp_get_mode_by_name_and_quality("unknown", PP_QUALITY_MAX), "reject unknown filter");
  memset(output, 0xa5, sizeof output);
  for (int p = 0; p < 3; p++) {
    for (int y = 0; y < 3; y++) {
      for (int x = 0; x < 20; x++)
        input[p][y][x] = x < 8 ? 60 : x < 16 ? 72 : 180;
    }
  }
  pp_postprocess(src, strides, dst, strides, 18, 3, qp, 2, mode, ctx, 0);
  CHECK(output[0][1][7] == 63 && output[0][1][8] == 69, "deblock low-contrast seam");
  CHECK(output[0][1][15] == 72 && output[0][1][16] == 180, "preserve strong edge");
  CHECK(output[1][1][7] == 60 && output[1][1][8] == 72 && output[0][1][18] == 0xa5,
        "preserve chroma and row padding");
  pp_free_mode(mode);
  mode = pp_get_mode_by_name_and_quality("linipoldeint", PP_QUALITY_MAX);
  CHECK(mode, "postproc deinterlacer mode");
  memset(input[0][1], 150, sizeof input[0][1]);
  pp_postprocess(src, strides, dst, strides, 18, 3, NULL, 0, mode, ctx, 0);
  CHECK(output[0][1][8] == 72, "interpolate odd lines");
  pp_free_mode(mode);
  mode = pp_get_mode_by_name_and_quality("md|y", 0);
  CHECK(mode, "postproc median accepts legacy option separator");
  input[0][0][8] = 50;
  input[0][1][8] = 60;
  input[0][2][8] = 90;
  input[0][1][9] = 150;
  pp_postprocess(src, strides, dst, strides, 18, 3, NULL, 0, mode, ctx, 0);
  CHECK(output[0][1][8] == 60 && output[0][1][9] == 72, "median preserves samples within neighbor range");
  pp_free_mode(mode);
  mode = pp_get_mode_by_name_and_quality("al:f", PP_QUALITY_MAX);
  CHECK(mode, "postproc full-range levels mode");
  pp_postprocess(src, strides, dst, strides, 24, 3, NULL, 0, mode, ctx, 0);
  CHECK(output[0][0][8] == 0 && output[0][0][16] == 255, "stretch luma to full range");
  CHECK(output[1][0][8] == 72 && output[0][0][18] == 0xa5, "levels preserve chroma and padding");
  pp_free_mode(mode);
  pp_free_context(ctx);
  printf("postproc    ok\n");
}

typedef struct {
  uint8_t data[32];
  int size, offset, error;
} MemoryStream;

static int read_memory(void *opaque, uint8_t *buf, int size)
{
  MemoryStream *stream = opaque;
  int remaining = stream->size - stream->offset;
  if (!remaining)
    return stream->error ? stream->error : AVERROR_EOF;
  if (size > remaining)
    size = remaining;
  memcpy(buf, stream->data + stream->offset, (size_t)size);
  stream->offset += size;
  return size;
}

static int write_memory(void *opaque, uint8_t *buf, int size)
{
  MemoryStream *stream = opaque;
  if (stream->error)
    return stream->error;
  if (size > (int)sizeof stream->data - stream->offset)
    return AVERROR(ENOSPC);
  memcpy(stream->data + stream->offset, buf, (size_t)size);
  stream->offset += size;
  stream->size = stream->offset;
  return size;
}

static int64_t seek_memory(void *opaque, int64_t offset, int whence)
{
  MemoryStream *stream = opaque;
  if (whence == AVSEEK_SIZE)
    return stream->size;
  if (whence != SEEK_SET || offset < 0 || offset > stream->size)
    return AVERROR(EINVAL);
  stream->offset = (int)offset;
  return offset;
}

static void test_avio(void)
{
  static const char sample[] = "P6\n1 1\n255\nabc";
  MemoryStream memory = {{0}, 0, 0, 0};
  uint8_t work_buffer[4];
  AVFormatContext *fmt = NULL;
  AVIOContext *io = avio_alloc_context(work_buffer, sizeof work_buffer, 1, &memory,
                                        NULL, write_memory, NULL);
  AVPacket *pkt = av_packet_alloc();
  CHECK(io && pkt && avformat_alloc_output_context2(&fmt, NULL, "ppm", NULL) == 0,
        "allocate callback muxer");
  fmt->pb = io;
  CHECK(avformat_new_stream(fmt, NULL) && avformat_write_header(fmt, NULL) == 0,
        "initialize callback muxer");
  CHECK(av_new_packet(pkt, sizeof sample - 1) == 0, "allocate AVIO test packet");
  memcpy(pkt->data, sample, sizeof sample - 1);
  CHECK(av_write_frame(fmt, pkt) == 0 && av_write_trailer(fmt) == 0 &&
        avio_tell(io) == sizeof sample - 1 && !memcmp(memory.data, sample, sizeof sample - 1),
        "mux to memory");
  memory.error = AVERROR(ENOSPC);
  CHECK(av_write_frame(fmt, pkt) == AVERROR(ENOSPC), "preserve write error");
  avformat_free_context(fmt);
  avio_context_free(&io);

  memory.error = 0;
  memory.offset = 0;
  fmt = avformat_alloc_context();
  io = avio_alloc_context(work_buffer, sizeof work_buffer, 0, &memory,
                           read_memory, NULL, seek_memory);
  CHECK(fmt && io && avio_size(io) == sizeof sample - 1, "allocate callback demuxer");
  fmt->pb = io;
  CHECK(avformat_open_input(&fmt, NULL, NULL, NULL) == 0 &&
        av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0) == 0 &&
        av_read_frame(fmt, pkt) == 0 && pkt->size == sizeof sample - 1 &&
        !memcmp(pkt->data, sample, sizeof sample - 1), "demux from memory");
  avformat_close_input(&fmt);
  CHECK(!fmt && avio_feof(io) && avio_seek(io, 0, SEEK_SET) == 0 && !avio_feof(io),
        "caller retains custom IO and can seek after EOF");
  fmt = avformat_alloc_context();
  CHECK(fmt, "allocate callback error test");
  fmt->pb = io;
  memory.error = AVERROR(EIO);
  CHECK(avformat_open_input(&fmt, NULL, NULL, NULL) == AVERROR(EIO) && !fmt,
        "callback error invalidates format context");
  avio_context_free(&io);
  av_packet_free(&pkt);
  printf("avio        ok\n");
}

int main(void)
{
  char p[64];
  enum AVCodecID img[] = {AV_CODEC_ID_PNG, AV_CODEC_ID_BMP, AV_CODEC_ID_TIFF, AV_CODEC_ID_QOI, AV_CODEC_ID_PPM, AV_CODEC_ID_TARGA, AV_CODEC_ID_DDS};
  enum AVCodecID aud[] = {AV_CODEC_ID_PCM_S16LE, AV_CODEC_ID_FLAC, AV_CODEC_ID_PCM_S16BE, AV_CODEC_ID_WAVPACK, AV_CODEC_ID_TTA, AV_CODEC_ID_ALAC, AV_CODEC_ID_MP3};
  const char *ie[] = {"png", "bmp", "tif", "qoi", "ppm", "tga", "dds"}, *ae[] = {"wav", "flac", "caf", "wv", "tta", "m4a", "mp3"};
  unsigned i;
  for (i = 0; i < sizeof img / sizeof img[0]; i++) {
    snprintf(p, sizeof p, "/tmp/cats_libav_t.%s", ie[i]);
    test_image(img[i], p);
    remove(p);
  }
  for (i = 0; i < sizeof aud / sizeof aud[0]; i++) {
    snprintf(p, sizeof p, "/tmp/cats_libav_t.%s", ae[i]);
    test_audio(aud[i], p, aud[i] != AV_CODEC_ID_MP3);
    if (aud[i] == AV_CODEC_ID_PCM_S16LE)
      test_wav_packets(p);
    remove(p);
  }
  test_errors();
  test_sws();
  test_swr();
  test_avresample();
  test_avresample_filter();
  test_postproc();
  test_avio();
  printf(failed ? "FAILED (%d)\n" : "all ok\n", failed);
  return failed != 0;
}
