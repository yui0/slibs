/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include "shared_codec_headers.h"
#include "packet_codec.h"

#define CATS_CODEC(name, header, media, decoder, encoder) \
  int cats_shared_##name##_decode(const uint8_t *src, size_t n, cats_##media *out) { \
    return decoder(src, n, out); \
  } \
  int cats_shared_##name##_encode(const cats_##media *in, const cats_options *opt, uint8_t **out, size_t *out_n) { \
    return encoder(in, opt, out, out_n); \
  }
#include "libcats/codecs.def"
#undef CATS_CODEC

int cats_packet_aac_open(struct cats_aac_decoder **decoder, const uint8_t *config,
                         size_t config_size, int *rate, int *channels)
{
  cats_aac_decode_info info;
  int ret = cats_aac_decoder_create(config, config_size, decoder);
  if (ret)
    return ret == -2 ? CATS_ERR_NOMEM : CATS_ERR_UNSUPPORTED;
  cats_aac_decoder_info(*decoder, &info);
  *rate = (int)info.sample_rate;
  *channels = (int)info.channels;
  return CATS_OK;
}

void cats_packet_aac_close(struct cats_aac_decoder *decoder)
{
  cats_aac_decoder_free(decoder);
}

int cats_packet_aac_decode(struct cats_aac_decoder *decoder, const uint8_t *data,
                           size_t size, cats_audio *audio)
{
  cats_aac_decode_info info;
  float samples[8192];
  size_t written = 0;
  cats_aac_decoder_info(decoder, &info);
  memset(audio, 0, sizeof(*audio));
  audio->pcm = malloc(1024u * info.channels * sizeof(*audio->pcm));
  if (!audio->pcm)
    return CATS_ERR_NOMEM;
  int ret = cats_aac_decode_raw_packet(decoder, data, size, samples, sizeof(samples) / sizeof(*samples), &written);
  if (ret) {
    cats_audio_free(audio);
    return ret == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  }
  audio->frames = written / info.channels;
  audio->channels = info.channels;
  audio->sample_rate = info.sample_rate;
  audio->bits = 16;
  for (size_t i = 0; i < written; i++) {
    double pcm = samples[i] * 32768.0;
    audio->pcm[i] = (int32_t)(pcm > 32767 ? 32767 : pcm < -32768 ? -32768 : floor(pcm + 0.5));
  }
  return CATS_OK;
}

struct CatsAvcPacketDecoder {
  cats_h264__mp4_track config;
  cats_h264__mp4_buf1474 annexb;
  uint8_t *avcc;
};

int cats_packet_avc_open(CatsAvcPacketDecoder **decoder, const uint8_t *avcc, size_t length)
{
  CatsAvcPacketDecoder *d = calloc(1, sizeof(*d));
  if (!d)
    return CATS_ERR_NOMEM;
  d->avcc = malloc(length);
  if (!d->avcc) {
    free(d);
    return CATS_ERR_NOMEM;
  }
  memcpy(d->avcc, avcc, length);
  if (cats_h264__mp4_parse_avcc((cats_h264__mp4_span1474){d->avcc, length}, &d->config)) {
    cats_packet_avc_close(d);
    return CATS_ERR_UNSUPPORTED;
  }
  *decoder = d;
  return CATS_OK;
}

int cats_packet_avc_push(CatsAvcPacketDecoder *decoder, const uint8_t *data, size_t size, int first)
{
  size_t previous = decoder->annexb.n;
  const size_t max_gop_bytes = 32u * 1024u * 1024u;
  if (size > max_gop_bytes || previous > max_gop_bytes - size)
    return CATS_ERR_UNSUPPORTED;
  if (cats_h264__mp4_append_sample(&decoder->annexb, &decoder->config,
                                 (cats_h264__mp4_span1474){data, size}, first))
    goto discard;
  if (decoder->annexb.n > max_gop_bytes)
    goto discard;
  return CATS_OK;
discard:
  decoder->annexb.n = previous;
  return CATS_ERR_DECODE;
}

int cats_packet_avc_decode(CatsAvcPacketDecoder *decoder, size_t frames, cats_video *video)
{
  int ret = cats_h264_video_decode(decoder->annexb.p, decoder->annexb.n, video);
  if (ret)
    return ret;
  if (video->frames != frames) {
    cats_video_free(video);
    return CATS_ERR_DECODE;
  }
  decoder->annexb.n = 0;
  return CATS_OK;
}

void cats_packet_avc_reset(CatsAvcPacketDecoder *decoder)
{
  if (decoder)
    decoder->annexb.n = 0;
}

void cats_packet_avc_close(CatsAvcPacketDecoder *decoder)
{
  if (decoder) {
    free(decoder->annexb.p);
    free(decoder->avcc);
    free(decoder);
  }
}
