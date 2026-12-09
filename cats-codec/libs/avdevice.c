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
#include <stdlib.h>
#include <string.h>

#include "libavdevice/avdevice.h"
#include "libavutil/dict.h"
#include "avformat_internal.h"

#if CATS_WITH_ALSA
#define SLIBS_ALSA_AVDEVICE
#include <alsa.h>
#undef SLIBS_ALSA_AVDEVICE

typedef struct AlsaPcm {
  AUDIO audio;
  unsigned channels;
  int64_t pts;
} AlsaPcm;

static int option_number(AVDictionary **options, const char *key, unsigned fallback,
                         unsigned max, unsigned *value)
{
  AVDictionaryEntry *entry = options ? av_dict_get(*options, key, NULL, 0) : NULL;
  char *end;
  unsigned long number;
  *value = fallback;
  if (!entry)
    return 0;
  errno = 0;
  number = strtoul(entry->value, &end, 10);
  if (errno || end == entry->value || *end || number < 1 || number > max)
    return AVERROR(EINVAL);
  *value = (unsigned)number;
  return 0;
}

static void alsa_close(AVFormatContext *ctx)
{
  AlsaPcm *state = ctx->priv_data;
  if (state) {
    AUDIO_close(&state->audio);
    av_freep(&ctx->priv_data);
  }
}

static int alsa_open(AVFormatContext *ctx, snd_pcm_stream_t direction, int rate, int channels,
                     snd_pcm_format_t format)
{
  AlsaPcm *state;
  int ret;
  if (ctx->priv_data || ctx->pb || rate <= 0 || channels <= 0 || channels > 64)
    return AVERROR(EINVAL);
  state = av_mallocz(sizeof *state);
  if (!state)
    return AVERROR(ENOMEM);
  ctx->priv_data = state;
  int flags = (direction == SND_PCM_STREAM_PLAYBACK ? AUDIO_PLAYBACK : AUDIO_CAPTURE) |
              ((ctx->flags & AVFMT_FLAG_NONBLOCK) ? AUDIO_NONBLOCK : 0);
  ret = AUDIO_init(&state->audio, ctx->url, (unsigned)rate, channels, 1024, flags, format);
  if (ret < 0) {
    alsa_close(ctx);
    return ret;
  }
  state->channels = (unsigned)channels;
  return 0;
}

static int alsa_capture_header(AVFormatContext *ctx, AVDictionary **options)
{
  unsigned rate, channels;
  int ret;
  AVStream *stream;
  if (option_number(options, "sample_rate", 48000, INT_MAX, &rate) < 0 ||
      option_number(options, "channels", 2, 64, &channels) < 0)
    return AVERROR(EINVAL);
  ret = alsa_open(ctx, SND_PCM_STREAM_CAPTURE, (int)rate, (int)channels, SND_PCM_FORMAT_S16_LE);
  if (ret < 0)
    return ret;
  stream = avformat_new_stream(ctx, NULL);
  if (!stream)
    return AVERROR(ENOMEM);
  stream->codecpar->codec_type = AVMEDIA_TYPE_AUDIO;
  stream->codecpar->codec_id = AV_CODEC_ID_PCM_S16LE;
  stream->codecpar->format = AV_SAMPLE_FMT_S16;
  stream->codecpar->channels = (int)channels;
  stream->codecpar->sample_rate = (int)rate;
  stream->codecpar->bit_rate = (int64_t)rate * channels * 16;
  stream->time_base = av_make_q(1, (int)rate);
  if (options) {
    av_dict_set(options, "sample_rate", NULL, 0);
    av_dict_set(options, "channels", NULL, 0);
  }
  return 0;
}

static int alsa_capture_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  AlsaPcm *state = ctx->priv_data;
  int max_frames = (int)state->audio.frames;
  int stride = (int)state->channels * 2;
  int ret;
  int frames;
  if (state->pts > INT64_MAX - max_frames)
    return AVERROR(EOVERFLOW);
  ret = av_new_packet(pkt, max_frames * stride);
  if (ret < 0)
    return ret;
  frames = AUDIO_frame(&state->audio);
  if (frames < 0) {
    av_packet_unref(pkt);
    return frames;
  }
  pkt->size = frames * stride;
  memcpy(pkt->data, state->audio.buffer, (size_t)pkt->size);
  pkt->stream_index = 0;
  pkt->pts = pkt->dts = state->pts;
  pkt->duration = frames;
  pkt->flags = AV_PKT_FLAG_KEY | AV_PKT_FLAG_CATS_RAW_PCM;
  state->pts += frames;
  memset(pkt->data + pkt->size, 0, 64);
  return 0;
}

static int alsa_playback_header(AVFormatContext *ctx, AVDictionary **options)
{
  AVStream *stream;
  AVCodecParameters *par;
  snd_pcm_format_t format;
  int ret;
  (void)options;
  if (ctx->nb_streams != 1)
    return AVERROR(EINVAL);
  stream = ctx->streams[0];
  par = stream->codecpar;
  if (par->codec_type != AVMEDIA_TYPE_AUDIO)
    return AVERROR(EINVAL);
  switch (par->codec_id) {
  case AV_CODEC_ID_PCM_S16LE: format = SND_PCM_FORMAT_S16_LE; break;
  case AV_CODEC_ID_PCM_S16BE: format = SND_PCM_FORMAT_S16_BE; break;
  default: return AVERROR(EINVAL);
  }
  ret = alsa_open(ctx, SND_PCM_STREAM_PLAYBACK, par->sample_rate, par->channels, format);
  if (ret >= 0)
    stream->time_base = av_make_q(1, par->sample_rate);
  return ret;
}

static int alsa_playback_packet(AVFormatContext *ctx, AVPacket *pkt)
{
  AlsaPcm *state = ctx->priv_data;
  if (!pkt)
    return 0;
  int stride = state->channels * 2;
  if (pkt->stream_index || !stride || pkt->size < 0 || pkt->size % stride)
    return AVERROR(EINVAL);
  int ret = AUDIO_play(&state->audio, (char *)pkt->data, pkt->size / stride);
  return ret < 0 ? ret : 0;
}

static int alsa_playback_trailer(AVFormatContext *ctx)
{
  AlsaPcm *state = ctx->priv_data;
  int ret = snd_pcm_drain(state->audio.handle);
  alsa_close(ctx);
  return ret;
}

static const AVInputFormat alsa_input = {
  .name = "alsa",
  .long_name = "ALSA PCM capture",
  .flags = AVFMT_NOFILE,
  .read_header = alsa_capture_header,
  .read_packet = alsa_capture_packet,
  .close = alsa_close
};

static const AVOutputFormat alsa_output = {
  .name = "alsa",
  .long_name = "ALSA PCM playback",
  .audio_codec = AV_CODEC_ID_PCM_S16LE,
  .flags = AVFMT_NOFILE,
  .write_header = alsa_playback_header,
  .write_packet = alsa_playback_packet,
  .write_trailer = alsa_playback_trailer,
  .close = alsa_close
};

static int list_alsa(AVDeviceInfoList **devices, int capture)
{
  AVDeviceInfoList *list = av_mallocz(sizeof *list);
  if (!list)
    return AVERROR(ENOMEM);
  list->default_device = -1;
  int ret = cats_list_alsa(list, capture);
  if (ret < 0) {
    avdevice_free_list_devices(&list);
    return ret;
  }
  *devices = list;
  return list->nb_devices;
}
#endif

unsigned avdevice_version(void)
{
  return LIBAVDEVICE_VERSION_INT;
}

const char *avdevice_configuration(void)
{
#if CATS_WITH_ALSA
  return "cats-codec --enable-alsa";
#else
  return "cats-codec --disable-alsa";
#endif
}

const char *avdevice_license(void)
{
  return "MPL-2.0";
}

void avdevice_register_all(void)
{
#if CATS_WITH_ALSA
  cats_register_device_formats(&alsa_input, &alsa_output);
#endif
}

const AVInputFormat *av_input_audio_device_next(const AVInputFormat *current)
{
#if CATS_WITH_ALSA
  if (!current)
    return &alsa_input;
#endif
  (void)current;
  return NULL;
}

const AVOutputFormat *av_output_audio_device_next(const AVOutputFormat *current)
{
#if CATS_WITH_ALSA
  if (!current)
    return &alsa_output;
#endif
  (void)current;
  return NULL;
}

int avdevice_list_input_sources(const AVInputFormat *device, const char *name,
                                AVDictionary *options, AVDeviceInfoList **devices)
{
  (void)options;
  if (!devices)
    return AVERROR(EINVAL);
  *devices = NULL;
#if CATS_WITH_ALSA
  if (device == &alsa_input || (!device && name && !strcmp(name, "alsa")))
    return list_alsa(devices, 1);
#endif
  (void)device;
  (void)name;
  return AVERROR(ENOSYS);
}

int avdevice_list_output_sinks(const AVOutputFormat *device, const char *name,
                               AVDictionary *options, AVDeviceInfoList **devices)
{
  (void)options;
  if (!devices)
    return AVERROR(EINVAL);
  *devices = NULL;
#if CATS_WITH_ALSA
  if (device == &alsa_output || (!device && name && !strcmp(name, "alsa")))
    return list_alsa(devices, 0);
#endif
  (void)device;
  (void)name;
  return AVERROR(ENOSYS);
}

int avdevice_list_devices(AVFormatContext *ctx, AVDeviceInfoList **devices)
{
  if (!ctx || !devices)
    return AVERROR(EINVAL);
  *devices = NULL;
  if (ctx->iformat)
    return avdevice_list_input_sources(ctx->iformat, NULL, NULL, devices);
  if (ctx->oformat)
    return avdevice_list_output_sinks(ctx->oformat, NULL, NULL, devices);
  return AVERROR(EINVAL);
}

void avdevice_free_list_devices(AVDeviceInfoList **devices)
{
  if (devices && *devices) {
    AVDeviceInfoList *list = *devices;
    for (int i = 0; i < list->nb_devices; i++) {
      AVDeviceInfo *item = list->devices[i];
      av_free(item->device_name);
      av_free(item->device_description);
      av_free(item);
    }
    av_free(list->devices);
    av_freep(devices);
  }
}
