/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libavdevice/avdevice.h"
#include "libavutil/dict.h"

#define CHECK(test) do { \
  if (!(test)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); \
    exit(1); \
  } \
} while (0)

int main(void)
{
  const AVInputFormat *alsa_in;
  const AVOutputFormat *alsa_out;
  AVFormatContext *input = NULL, *output = NULL;
  AVDeviceInfoList *devices = NULL;
  AVDictionary *options = NULL;
  AVPacket *packet = av_packet_alloc();
  AVFrame *frame = av_frame_alloc();
  AVCodecContext *decoder;
  AVStream *stream;
  int64_t next_pts;
  CHECK(packet && frame);
  avdevice_register_all();
  avdevice_register_all();
  alsa_in = av_find_input_format("alsa");
  alsa_out = av_guess_format("alsa", NULL, NULL);
  CHECK(alsa_in && alsa_out && (alsa_in->flags & AVFMT_NOFILE) && (alsa_out->flags & AVFMT_NOFILE));
  CHECK(av_input_audio_device_next(NULL) == alsa_in && !av_input_audio_device_next(alsa_in));
  CHECK(av_output_audio_device_next(NULL) == alsa_out && !av_output_audio_device_next(alsa_out));
  CHECK(avdevice_list_input_sources(NULL, "alsa", NULL, &devices) >= 0 && devices);
  avdevice_free_list_devices(&devices);
  CHECK(avdevice_list_output_sinks(alsa_out, NULL, NULL, &devices) >= 0 && devices);
  avdevice_free_list_devices(&devices);
  CHECK(!devices);
  CHECK(!av_dict_set(&options, "sample_rate", "-1", 0));
  CHECK(avformat_open_input(&input, "null", alsa_in, &options) == AVERROR(EINVAL) && !input && options);
  CHECK(!av_dict_set_int(&options, "sample_rate", 16000, 0));
  CHECK(!av_dict_set(&options, "channels", "1", 0));
  CHECK(!av_dict_set(&options, "unused", "keep me", 0));
  CHECK(!avformat_open_input(&input, "null", alsa_in, &options));
  CHECK(av_dict_count(options) == 1 && !strcmp(av_dict_get(options, "unused", NULL, 0)->value, "keep me"));
  av_dict_free(&options);
  CHECK(!avformat_find_stream_info(input, NULL) && input->nb_streams == 1);
  stream = input->streams[0];
  CHECK(stream->codecpar->codec_id == AV_CODEC_ID_PCM_S16LE &&
        stream->codecpar->sample_rate == 16000 && stream->codecpar->channels == 1 && stream->time_base.den == 16000);
  CHECK(!avformat_alloc_output_context2(&output, alsa_out, NULL, "null"));
  AVStream *outstream = avformat_new_stream(output, NULL);
  CHECK(outstream);
  *outstream->codecpar = *stream->codecpar;
  CHECK(!avformat_write_header(output, NULL));

  decoder = avcodec_alloc_context3(avcodec_find_decoder(stream->codecpar->codec_id));
  CHECK(decoder && !avcodec_parameters_to_context(decoder, stream->codecpar) && !avcodec_open2(decoder, NULL, NULL));
  CHECK(!av_read_frame(input, packet) && packet->pts == 0 && packet->size > 0 && packet->size == 2 * packet->duration);
  next_pts = packet->duration;
  CHECK(!av_interleaved_write_frame(output, packet));
  CHECK(!av_read_frame(input, packet) && packet->pts == next_pts);
  /* Verify signed sample decoding independently of the capture plugin's PCM data. */
  packet->data[0] = 0x00;
  packet->data[1] = 0x80;
  CHECK(!avcodec_send_packet(decoder, packet) && !avcodec_receive_frame(decoder, frame));
  CHECK(frame->sample_rate == 16000 && frame->nb_samples == packet->duration &&
        frame->pts == packet->pts && ((int16_t *)frame->data[0])[0] == INT16_MIN);
  CHECK(!av_write_frame(output, packet) && !av_write_trailer(output));
  CHECK(av_write_frame(output, packet) == AVERROR(EINVAL));
  avformat_free_context(output);
  avformat_close_input(&input);
  CHECK(!input);
  avcodec_free_context(&decoder);
  av_frame_free(&frame);
  av_packet_free(&packet);
  puts("libavdevice ALSA listing, PCM capture, decode and playback OK");
  return 0;
}
