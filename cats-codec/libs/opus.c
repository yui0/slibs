/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <stdarg.h>
#include <opus/opus_multistream.h>
#include "cats_opus.h"

enum { MAX_FRAMES = 5760, MAX_CHANNELS = 8, MAX_PACKET = 65024 };
static const unsigned decode_flags = CATS_NATIVE_OPUS_PN_CELT_5MS |
    CATS_NATIVE_OPUS_PN_CELT_STEREO_10MS | CATS_NATIVE_OPUS_PN_CELT_MONO_10MS |
    CATS_NATIVE_OPUS_PN_CELT_MONO_20MS | CATS_NATIVE_OPUS_PN_CELT_STEREO_20MS |
    CATS_NATIVE_OPUS_PN_SILK_CELT_SWITCH;

struct OpusEncoder {
  int rate, channels, bitrate;
  cats_opus_celt_frame_encoder_v1625 core;
};

struct OpusDecoder {
  int rate, channels, gain, duration;
  cats_native_opus_pcm_native core;
};

struct OpusMSEncoder {
  int channels, streams, coupled;
  unsigned char mapping[MAX_CHANNELS];
  OpusEncoder codec[MAX_CHANNELS];
};

struct OpusMSDecoder {
  int channels, streams, coupled;
  unsigned char mapping[MAX_CHANNELS];
  OpusDecoder codec[MAX_CHANNELS];
};

const char *opus_get_version_string(void)
{
  return "libopus CATS";
}

const char *opus_strerror(int error)
{
  static const char *const messages[] = {
    "success", "invalid argument", "buffer too small", "internal error",
    "invalid packet", "request not implemented", "invalid state", "allocation failed"
  };
  return error <= 0 && error >= OPUS_ALLOC_FAIL ? messages[-error] : "unknown error";
}

static int valid_rate(int rate)
{
  return rate == 8000 || rate == 12000 || rate == 16000 || rate == 24000 || rate == 48000;
}

int opus_packet_get_nb_frames(const unsigned char *data, opus_int32 bytes)
{
  if (!data || bytes < 1)
    return OPUS_BAD_ARG;
  if ((data[0] & 3) == 3)
    return bytes < 2 ? OPUS_INVALID_PACKET : data[1] & 63;
  return (data[0] & 3) ? 2 : 1;
}

int opus_packet_get_nb_samples(const unsigned char *data, opus_int32 bytes, opus_int32 rate)
{
  unsigned samples, frames;
  if (!data || bytes < 1 || !valid_rate(rate))
    return OPUS_BAD_ARG;
  if (cats_native_opus_packet_samples(data, (size_t)bytes, &samples, &frames))
    return OPUS_INVALID_PACKET;
  return (int)samples / (48000 / rate);
}

int opus_packet_get_nb_channels(const unsigned char *data)
{
  return data[0] & 4 ? 2 : 1;
}

int opus_packet_get_samples_per_frame(const unsigned char *data, opus_int32 rate)
{
  unsigned samples, frames;
  unsigned char toc = data[0] & 252;
  cats_native_opus_packet_samples(&toc, 1, &samples, &frames);
  return (int)((int64_t)samples * rate / 48000);
}

int opus_encoder_get_size(int channels)
{
  return channels == 1 || channels == 2 ? (int)sizeof(OpusEncoder) : 0;
}

int opus_encoder_init(OpusEncoder *enc, opus_int32 rate, int channels, int application)
{
  if (!enc || !opus_encoder_get_size(channels) ||
      (application != OPUS_APPLICATION_VOIP && application != OPUS_APPLICATION_AUDIO &&
       application != OPUS_APPLICATION_RESTRICTED_LOWDELAY))
    return OPUS_BAD_ARG;
  if (rate != 48000)
    return valid_rate(rate) ? OPUS_UNIMPLEMENTED : OPUS_BAD_ARG;
  cats_opus_celt_frame_config_v1625 config = {(unsigned)channels, 480, 20000, 80u * channels};
  memset(enc, 0, sizeof(*enc));
  if (cats_opus_celt_frame_init_v1625(&enc->core, &config))
    return OPUS_INTERNAL_ERROR;
  enc->rate = rate;
  enc->channels = channels;
  enc->bitrate = 64000 * channels;
  return OPUS_OK;
}

OpusEncoder *opus_encoder_create(opus_int32 rate, int channels, int application, int *error)
{
  OpusEncoder *enc = malloc(sizeof(*enc));
  int ret = enc ? opus_encoder_init(enc, rate, channels, application) : OPUS_ALLOC_FAIL;
  if (error)
    *error = ret;
  if (ret) {
    free(enc);
    return NULL;
  }
  return enc;
}

void opus_encoder_destroy(OpusEncoder *enc)
{
  free(enc);
}

static int write_int(va_list ap, int value)
{
  int *out = va_arg(ap, int *);
  if (!out)
    return OPUS_BAD_ARG;
  *out = value;
  return OPUS_OK;
}

static int set_bitrate(OpusEncoder *enc, int value)
{
  if (value == OPUS_AUTO)
    value = 64000 * enc->channels;
  if (value == OPUS_BITRATE_MAX)
    value = 300000 * enc->channels;
  if (value < 500 || value > 512000 * enc->channels)
    return OPUS_BAD_ARG;
  enc->bitrate = value;
  return OPUS_OK;
}

static int encoder_ctl(OpusEncoder *enc, int request, va_list ap)
{
  if (!enc || !enc->rate)
    return OPUS_INVALID_STATE;
  switch (request) {
    case OPUS_SET_BITRATE_REQUEST: return set_bitrate(enc, va_arg(ap, int));
    case OPUS_GET_BITRATE_REQUEST: return write_int(ap, enc->bitrate);
    case OPUS_GET_SAMPLE_RATE_REQUEST: return write_int(ap, enc->rate);
    case OPUS_GET_LOOKAHEAD_REQUEST: return write_int(ap, 120);
    case OPUS_RESET_STATE: {
      cats_opus_celt_long_config_v1615 config = enc->core.core.core.cfg;
      memset(&enc->core, 0, sizeof(enc->core));
      enc->core.core.core.cfg = config;
      return OPUS_OK;
    }
    default: return OPUS_UNIMPLEMENTED;
  }
}

int opus_encoder_ctl(OpusEncoder *enc, int request, ...)
{
  va_list ap;
  va_start(ap, request);
  int ret = encoder_ctl(enc, request, ap);
  va_end(ap);
  return ret;
}

static int encode_packet(OpusEncoder *enc, const float *pcm, int frames,
                         unsigned char *out, int cap)
{
  if (!enc || !enc->rate)
    return OPUS_INVALID_STATE;
  if (!pcm || !out || cap < 1 || frames > 2880 || frames < 120 ||
      (frames != 120 && frames != 240 && frames != 480 && frames != 960 &&
       frames != 1920 && frames != 2880))
    return OPUS_BAD_ARG;
  int target = (int)((int64_t)enc->bitrate * frames / 384000);
  int limit = target < cap ? target : cap;
  if (limit < 16 * enc->channels)
    return OPUS_BUFFER_TOO_SMALL;

  /* Prefer 5 ms CELT subframes where the packet budget permits. Longer
   * subframes give the entropy coder enough bytes at lower rates. */
  static const int sizes[] = {120, 240, 480, 960};
  int chunk = 0, count = 0, each = 0;
  for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
    if (frames % sizes[i])
      continue;
    count = frames / sizes[i];
    each = (limit - 2) / count + 1;
    if (each >= 16 * enc->channels) {
      chunk = sizes[i];
      break;
    }
  }
  if (!chunk)
    return OPUS_BUFFER_TOO_SMALL;
  if (count == 1)
    each = limit;
  if (each > 1276)
    each = 1276;
  if (enc->channels == 2 && chunk == 240 && each > 36)
    each = 36;
  if (enc->channels == 2 && chunk == 480 && each > 45)
    each = 45;
  if (chunk == 960 && each > (enc->channels == 1 ? 41 : 49))
    each = enc->channels == 1 ? 41 : 49;
  if (enc->channels == 1 && chunk == 480 && each > 31)
    each = 31;
  cats_opus_celt_frame_encoder_v1625 next = enc->core;
  cats_opus_celt_frame_config_v1625 config = {(unsigned)enc->channels, (unsigned)chunk, 20000, (unsigned)each};
  uint8_t packets[24][1276];
  cats_opus_packet pieces[24];
  for (int i = 0; i < count; i++) {
    cats_opus_celt_frame_packet_v1625 info;
    float scaled[960 * 2];
    for (int j = 0; j < chunk * enc->channels; j++) {
      float x = pcm[i * chunk * enc->channels + j];
      if (!isfinite(x))
        return OPUS_BAD_ARG;
      scaled[j] = fmaxf(-1, fminf(1, x)) * 32768;
    }
    if (cats_opus_celt_frame_encode_input_v1731(&next, scaled,
        1, (size_t)chunk, &config, 0, 1, 0, packets[i], sizeof(packets[i]), &info))
      return OPUS_INTERNAL_ERROR;
    pieces[i].data = packets[i];
    pieces[i].bytes = info.packet_bytes;
  }
  size_t bytes = pieces[0].bytes;
  if (count == 1)
    memcpy(out, packets[0], bytes);
  else if (cats_opus_repacketize(pieces, (unsigned)count, out, (size_t)cap, &bytes))
    return OPUS_BUFFER_TOO_SMALL;
  enc->core = next;
  return (int)bytes;
}

opus_int32 opus_encode_float(OpusEncoder *enc, const float *pcm, int frames,
                             unsigned char *out, opus_int32 cap)
{
  return encode_packet(enc, pcm, frames, out, cap);
}

opus_int32 opus_encode(OpusEncoder *enc, const opus_int16 *pcm, int frames,
                       unsigned char *out, opus_int32 cap)
{
  if (!enc || !pcm || frames < 1 || frames > 2880 || !opus_encoder_get_size(enc->channels))
    return OPUS_BAD_ARG;
  float converted[2880 * 2];
  for (int i = 0; i < frames * enc->channels; i++)
    converted[i] = pcm[i] * (1.0f / 32768);
  return encode_packet(enc, converted, frames, out, cap);
}

int opus_decoder_get_size(int channels)
{
  return channels == 1 || channels == 2 ? (int)sizeof(OpusDecoder) : 0;
}

int opus_decoder_init(OpusDecoder *dec, opus_int32 rate, int channels)
{
  if (!dec || !valid_rate(rate) || !opus_decoder_get_size(channels))
    return OPUS_BAD_ARG;
  if (rate != 48000)
    return OPUS_UNIMPLEMENTED;
  uint8_t head[19] = {'O','p','u','s','H','e','a','d',1,2,0,0,128,187,0,0,0,0,0};
  /* Decode both channels internally so either API channel count accepts
   * coupled frames. Mono streams are duplicated by the native decoder. */
  if (cats_native_opus_pn_open(&dec->core, head, sizeof(head), decode_flags))
    return OPUS_INTERNAL_ERROR;
  dec->rate = rate;
  dec->channels = channels;
  dec->gain = 0;
  dec->duration = 0;
  return OPUS_OK;
}

OpusDecoder *opus_decoder_create(opus_int32 rate, int channels, int *error)
{
  OpusDecoder *dec = malloc(sizeof(*dec));
  int ret = dec ? opus_decoder_init(dec, rate, channels) : OPUS_ALLOC_FAIL;
  if (error)
    *error = ret;
  if (ret) {
    free(dec);
    return NULL;
  }
  return dec;
}

void opus_decoder_destroy(OpusDecoder *dec)
{
  free(dec);
}

static int decoder_ctl(OpusDecoder *dec, int request, va_list ap)
{
  if (!dec || !dec->rate)
    return OPUS_INVALID_STATE;
  switch (request) {
    case OPUS_GET_SAMPLE_RATE_REQUEST: return write_int(ap, dec->rate);
    case OPUS_GET_GAIN_REQUEST: return write_int(ap, dec->gain);
    case OPUS_GET_LAST_PACKET_DURATION_REQUEST: return write_int(ap, dec->duration);
    case OPUS_SET_GAIN_REQUEST: {
      int gain = va_arg(ap, int);
      if (gain < -32768 || gain > 32767)
        return OPUS_BAD_ARG;
      dec->gain = gain;
      dec->core.gain = powf(10, gain / 5120.0f);
      return OPUS_OK;
    }
    case OPUS_RESET_STATE: {
      int gain = dec->gain;
      int ret = opus_decoder_init(dec, dec->rate, dec->channels);
      if (!ret) {
        dec->gain = gain;
        dec->core.gain = powf(10, gain / 5120.0f);
      }
      return ret;
    }
    default: return OPUS_UNIMPLEMENTED;
  }
}

int opus_decoder_ctl(OpusDecoder *dec, int request, ...)
{
  va_list ap;
  va_start(ap, request);
  int ret = decoder_ctl(dec, request, ap);
  va_end(ap);
  return ret;
}

int opus_decoder_get_nb_samples(const OpusDecoder *dec, const unsigned char *data, opus_int32 bytes)
{
  return dec && dec->rate ? opus_packet_get_nb_samples(data, bytes, dec->rate) : OPUS_INVALID_STATE;
}

int opus_decode_float(OpusDecoder *dec, const unsigned char *data, opus_int32 bytes,
                      float *pcm, int capacity, int fec)
{
  if (!dec || !dec->rate)
    return OPUS_INVALID_STATE;
  if (!pcm || bytes < 0 || bytes > MAX_PACKET || capacity < 1 || fec < 0 || fec > 1)
    return OPUS_BAD_ARG;
  if (fec || !data || !bytes)
    return OPUS_UNIMPLEMENTED;
  int wanted = opus_decoder_get_nb_samples(dec, data, bytes);
  if (wanted < 0)
    return wanted;
  if (wanted > capacity)
    return OPUS_BUFFER_TOO_SMALL;
  float stereo[2 * MAX_FRAMES];
  unsigned frames;
  int ret = cats_native_opus_pn_packet(&dec->core, data, (size_t)bytes, -1, 0,
                                       stereo, 2 * MAX_FRAMES, &frames);
  if (ret)
    return ret == CATS_NATIVE_OPUS_PN_UNSUPPORTED ? OPUS_UNIMPLEMENTED : OPUS_INVALID_PACKET;
  if (dec->channels == 2)
    memcpy(pcm, stereo, frames * 2 * sizeof(float));
  else
    for (unsigned i = 0; i < frames; i++)
      pcm[i] = (stereo[2*i] + stereo[2*i+1]) * 0.5f;
  dec->duration = (int)frames;
  return (int)frames;
}

static void to_s16(const float *source, opus_int16 *dest, int n)
{
  for (int i = 0; i < n; i++)
    dest[i] = (opus_int16)lrintf(fmaxf(-32768, fminf(32767, source[i] * 32768)));
}

int opus_decode(OpusDecoder *dec, const unsigned char *data, opus_int32 bytes,
                opus_int16 *pcm, int capacity, int fec)
{
  if (!pcm)
    return OPUS_BAD_ARG;
  float converted[MAX_FRAMES * 2];
  int frames = opus_decode_float(dec, data, bytes, converted, capacity, fec);
  if (frames > 0)
    to_s16(converted, pcm, frames * dec->channels);
  return frames;
}

static int valid_mapping(int channels, int streams, int coupled,
                         const unsigned char *map, int encoding)
{
  if (!map || channels < 1 || channels > MAX_CHANNELS || streams < 1 ||
      streams > MAX_CHANNELS || coupled < 0 || coupled > streams ||
      streams + coupled > MAX_CHANNELS)
    return 0;
  unsigned seen = 0;
  for (int i = 0; i < channels; i++) {
    if (map[i] == 255)
      continue;
    if (map[i] >= streams + coupled)
      return 0;
    seen |= 1u << map[i];
  }
  return !encoding || seen == (1u << (streams + coupled)) - 1;
}

OpusMSEncoder *opus_multistream_encoder_create(opus_int32 rate, int channels, int streams,
    int coupled, const unsigned char *mapping, int application, int *error)
{
  OpusMSEncoder *enc = NULL;
  int ret = OPUS_BAD_ARG;
  if (valid_mapping(channels, streams, coupled, mapping, 1)) {
    enc = calloc(1, sizeof(*enc));
    ret = enc ? OPUS_OK : OPUS_ALLOC_FAIL;
  }
  if (enc) {
    enc->channels = channels;
    enc->streams = streams;
    enc->coupled = coupled;
    memcpy(enc->mapping, mapping, (size_t)channels);
    for (int i = 0; i < streams && !ret; i++)
      ret = opus_encoder_init(&enc->codec[i], rate, i < coupled ? 2 : 1, application);
  }
  if (error)
    *error = ret;
  if (ret) {
    free(enc);
    return NULL;
  }
  return enc;
}

OpusMSEncoder *opus_multistream_surround_encoder_create(opus_int32 rate, int channels, int family,
    int *streams, int *coupled, unsigned char *mapping, int application, int *error)
{
  unsigned ns = 0, nc = 0;
  uint8_t map[MAX_CHANNELS], input[MAX_CHANNELS];
  if (!streams || !coupled || !mapping || channels < 1 || channels > MAX_CHANNELS ||
      (family != 0 && family != 1 && family != 255) || (family == 0 && channels > 2)) {
    if (error)
      *error = OPUS_BAD_ARG;
    return NULL;
  }
  if (family == 255) {
    ns = (unsigned)channels;
    for (unsigned i = 0; i < ns; i++)
      map[i] = (uint8_t)i;
  } else if (cats_opus_coupled_layout_v1629((unsigned)channels, &ns, &nc, map, input)) {
    if (error)
      *error = OPUS_INTERNAL_ERROR;
    return NULL;
  }
  OpusMSEncoder *enc = opus_multistream_encoder_create(rate, channels, (int)ns, (int)nc, map,
                                                       application, error);
  if (enc) {
    *streams = (int)ns;
    *coupled = (int)nc;
    memcpy(mapping, map, (size_t)channels);
  }
  return enc;
}

void opus_multistream_encoder_destroy(OpusMSEncoder *enc)
{
  free(enc);
}

int opus_multistream_encoder_ctl(OpusMSEncoder *enc, int request, ...)
{
  if (!enc || !enc->streams)
    return OPUS_INVALID_STATE;
  va_list ap;
  va_start(ap, request);
  int ret = OPUS_OK;
  if (request == OPUS_SET_BITRATE_REQUEST) {
    int value = va_arg(ap, int);
    int coded = enc->streams + enc->coupled;
    if (value != OPUS_AUTO && value != OPUS_BITRATE_MAX && (value < 500 * coded || value > 512000 * coded))
      ret = OPUS_BAD_ARG;
    else
      for (int i = 0; i < enc->streams; i++) {
        int share = value > 0 ? value * enc->codec[i].channels / coded : value;
        set_bitrate(&enc->codec[i], share);
      }
  } else if (request == OPUS_GET_BITRATE_REQUEST) {
    int value = 0;
    for (int i = 0; i < enc->streams; i++)
      value += enc->codec[i].bitrate;
    ret = write_int(ap, value);
  } else if (request == OPUS_RESET_STATE) {
    for (int i = 0; i < enc->streams; i++)
      opus_encoder_ctl(&enc->codec[i], OPUS_RESET_STATE);
  } else {
    ret = encoder_ctl(&enc->codec[0], request, ap);
  }
  va_end(ap);
  return ret;
}

opus_int32 opus_multistream_encode_float(OpusMSEncoder *enc, const float *pcm, int frames,
                                        unsigned char *out, opus_int32 cap)
{
  if (!enc || !enc->streams)
    return OPUS_INVALID_STATE;
  if (!pcm || !out || frames < 1 || frames > 2880 || cap < 1)
    return OPUS_BAD_ARG;
  if (cap > MAX_PACKET)
    cap = MAX_PACKET;
  OpusMSEncoder *next = malloc(sizeof(*next));
  if (!next)
    return OPUS_ALLOC_FAIL;
  *next = *enc;
  unsigned char input[MAX_CHANNELS] = {0};
  for (int i = enc->channels - 1; i >= 0; i--)
    if (enc->mapping[i] != 255)
      input[enc->mapping[i]] = (unsigned char)i;
  int offset = 0;
  int error = OPUS_OK;
  for (int i = 0; i < next->streams; i++) {
    int base = i < next->coupled ? 2 * i : i + next->coupled;
    int channels = next->codec[i].channels;
    float local[2880 * 2];
    unsigned char packet[24 * 1276 + 2];
    for (int j = 0; j < frames; j++)
      for (int k = 0; k < channels; k++)
        local[j * channels + k] = pcm[j * enc->channels + input[base + k]];
    int remain = cap - offset;
    int budget = remain - 2 * (next->streams - i - 1);
    if (budget <= 0) {
      error = OPUS_BUFFER_TOO_SMALL;
      break;
    }
    int n = encode_packet(&next->codec[i], local, frames, packet,
                          budget < (int)sizeof(packet) ? budget : (int)sizeof(packet));
    if (n < 0) {
      error = n;
      break;
    }
    if (i + 1 == next->streams) {
      memcpy(out + offset, packet, (size_t)n);
      offset += n;
    } else {
      cats_native_opus_frame_views views;
      if (cats_native_opus_split_packet(packet, (size_t)n, &views)) {
        error = OPUS_INTERNAL_ERROR;
        break;
      }
      size_t header = (size_t)(views.frame[0].data - packet);
      unsigned last = (unsigned)views.frame[views.count - 1].bytes;
      memcpy(out + offset, packet, header);
      offset += (int)header;
      if (last < 252) {
        out[offset++] = (uint8_t)last;
      } else {
        unsigned first = 252 + (last & 3);
        out[offset++] = (uint8_t)first;
        out[offset++] = (uint8_t)((last - first) / 4);
      }
      memcpy(out + offset, packet + header, (size_t)n - header);
      offset += n - (int)header;
    }
  }
  if (!error)
    *enc = *next;
  free(next);
  return error ? error : offset;
}

opus_int32 opus_multistream_encode(OpusMSEncoder *enc, const opus_int16 *pcm, int frames,
                                  unsigned char *out, opus_int32 cap)
{
  if (!enc || !pcm || frames < 1 || frames > 2880 || enc->channels < 1 || enc->channels > MAX_CHANNELS)
    return OPUS_BAD_ARG;
  float converted[2880 * MAX_CHANNELS];
  for (int i = 0; i < frames * enc->channels; i++)
    converted[i] = pcm[i] * (1.0f / 32768);
  return opus_multistream_encode_float(enc, converted, frames, out, cap);
}

OpusMSDecoder *opus_multistream_decoder_create(opus_int32 rate, int channels, int streams,
    int coupled, const unsigned char *mapping, int *error)
{
  OpusMSDecoder *dec = NULL;
  int ret = OPUS_BAD_ARG;
  if (valid_mapping(channels, streams, coupled, mapping, 0)) {
    dec = calloc(1, sizeof(*dec));
    ret = dec ? OPUS_OK : OPUS_ALLOC_FAIL;
  }
  if (dec) {
    dec->channels = channels;
    dec->streams = streams;
    dec->coupled = coupled;
    memcpy(dec->mapping, mapping, (size_t)channels);
    for (int i = 0; i < streams && !ret; i++)
      ret = opus_decoder_init(&dec->codec[i], rate, i < coupled ? 2 : 1);
  }
  if (error)
    *error = ret;
  if (ret) {
    free(dec);
    return NULL;
  }
  return dec;
}

void opus_multistream_decoder_destroy(OpusMSDecoder *dec)
{
  free(dec);
}

int opus_multistream_decoder_ctl(OpusMSDecoder *dec, int request, ...)
{
  if (!dec || !dec->streams)
    return OPUS_INVALID_STATE;
  va_list ap;
  va_start(ap, request);
  int ret = OPUS_OK;
  if (request == OPUS_SET_GAIN_REQUEST) {
    int gain = va_arg(ap, int);
    for (int i = 0; i < dec->streams && !ret; i++)
      ret = opus_decoder_ctl(&dec->codec[i], request, gain);
  } else if (request == OPUS_RESET_STATE) {
    for (int i = 0; i < dec->streams && !ret; i++)
      ret = opus_decoder_ctl(&dec->codec[i], request);
  } else {
    ret = decoder_ctl(&dec->codec[0], request, ap);
  }
  va_end(ap);
  return ret;
}

int opus_multistream_decode_float(OpusMSDecoder *dec, const unsigned char *data, opus_int32 bytes,
                                 float *pcm, int capacity, int fec)
{
  if (!dec || !dec->streams)
    return OPUS_INVALID_STATE;
  if (!pcm || bytes < 0 || bytes > MAX_PACKET || capacity < 1 || fec < 0 || fec > 1)
    return OPUS_BAD_ARG;
  if (fec || !data || !bytes)
    return OPUS_UNIMPLEMENTED;
  OpusMSDecoder *next = malloc(sizeof(*next));
  if (!next)
    return OPUS_ALLOC_FAIL;
  *next = *dec;
  float result[MAX_FRAMES * MAX_CHANNELS] = {0};
  float local[MAX_FRAMES * 2];
  unsigned char packet[MAX_PACKET];
  size_t at = 0;
  int frames = 0, ret = OPUS_OK;
  for (int i = 0; i < next->streams; i++) {
    size_t used, n;
    if (at >= (size_t)bytes || cats_native_opus_ms_unpack(data + at, (size_t)bytes - at,
        i + 1 < next->streams, packet, sizeof(packet), &used, &n)) {
      ret = OPUS_INVALID_PACKET;
      break;
    }
    at += used;
    ret = opus_decode_float(&next->codec[i], packet, (opus_int32)n, local, capacity, fec);
    if (ret < 0)
      break;
    if (i == 0)
      frames = ret;
    else if (ret != frames) {
      ret = OPUS_INVALID_PACKET;
      break;
    }
    int base = i < next->coupled ? 2 * i : i + next->coupled;
    int channels = next->codec[i].channels;
    for (int c = 0; c < next->channels; c++) {
      int k = next->mapping[c] - base;
      if (k >= 0 && k < channels)
        for (int j = 0; j < frames; j++)
          result[j * next->channels + c] = local[j * channels + k];
    }
  }
  if (ret >= 0) {
    *dec = *next;
    memcpy(pcm, result, (size_t)frames * dec->channels * sizeof(float));
  }
  free(next);
  return ret;
}

int opus_multistream_decode(OpusMSDecoder *dec, const unsigned char *data, opus_int32 bytes,
                            opus_int16 *pcm, int capacity, int fec)
{
  if (!pcm)
    return OPUS_BAD_ARG;
  float converted[MAX_FRAMES * MAX_CHANNELS];
  int frames = opus_multistream_decode_float(dec, data, bytes, converted, capacity, fec);
  if (frames > 0)
    to_s16(converted, pcm, frames * dec->channels);
  return frames;
}

/* ---- custom modes: linked for ABI completeness, not supported ---- */

#include "opus/opus_custom.h"

static void *custom_unavailable(int *error)
{
  if (error)
    *error = OPUS_UNIMPLEMENTED;
  return NULL;
}

OpusCustomMode *opus_custom_mode_create(opus_int32 Fs, int frame_size, int *error)
{
  (void)Fs; (void)frame_size;
  return custom_unavailable(error);
}

void opus_custom_mode_destroy(OpusCustomMode *mode) { (void)mode; }

OpusCustomEncoder *opus_custom_encoder_create(const OpusCustomMode *mode, int channels, int *error)
{
  (void)mode; (void)channels;
  return custom_unavailable(error);
}

void opus_custom_encoder_destroy(OpusCustomEncoder *st) { (void)st; }

int opus_custom_encode_float(OpusCustomEncoder *st, const float *pcm, int frame_size,
                             unsigned char *compressed, int max_compressed_bytes)
{
  (void)st; (void)pcm; (void)frame_size; (void)compressed; (void)max_compressed_bytes;
  return OPUS_UNIMPLEMENTED;
}

int opus_custom_encoder_ctl(OpusCustomEncoder *st, int request, ...)
{
  (void)st; (void)request;
  return OPUS_UNIMPLEMENTED;
}

OpusCustomDecoder *opus_custom_decoder_create(const OpusCustomMode *mode, int channels, int *error)
{
  (void)mode; (void)channels;
  return custom_unavailable(error);
}

void opus_custom_decoder_destroy(OpusCustomDecoder *st) { (void)st; }

int opus_custom_decode_float(OpusCustomDecoder *st, const unsigned char *data, int len, float *pcm, int frame_size)
{
  (void)st; (void)data; (void)len; (void)pcm; (void)frame_size;
  return OPUS_UNIMPLEMENTED;
}
