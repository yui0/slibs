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
#include <fdk-aac/aacdecoder_lib.h>
#include <fdk-aac/aacenc_lib.h>
#include "cats_aac.h"

enum { AU_LIMIT = 8191, QUEUE_SIZE = 16384, LC_FRAME = 1024 };

struct AAC_DECODER_INSTANCE {
  TRANSPORT_TYPE transport;
  size_t size;
  unsigned min_channels, max_channels;
  uint8_t queue[QUEUE_SIZE];
  cats_aac_decoder *core;
  CStreamInfo info;
  AUDIO_CHANNEL_TYPE types[2];
  UCHAR indices[2];
};

static int transport_supported(TRANSPORT_TYPE t)
{
  return t == TT_MP4_RAW || t == TT_MP4_ADTS || t == TT_MP4_LATM_MCP1 || t == TT_MP4_LOAS;
}

static void describe_decoder(HANDLE_AACDECODER s)
{
  int channels = (int)s->core->core.layout.ch;
  int out = channels;
  if (s->max_channels && out > (int)s->max_channels)
    out = (int)s->max_channels;
  if (out < (int)s->min_channels)
    out = (int)s->min_channels;
  s->info.aacSampleRate = s->info.sampleRate = s->core->core.stats.sample_rate;
  s->info.aacSamplesPerFrame = s->info.frameSize = LC_FRAME;
  s->info.aot = AOT_AAC_LC;
  s->info.channelConfig = s->info.aacNumChannels = channels;
  s->info.numChannels = out;
}

HANDLE_AACDECODER aacDecoder_Open(TRANSPORT_TYPE transport, UINT layers)
{
  if (layers != 1 || !transport_supported(transport))
    return NULL;
  HANDLE_AACDECODER s = calloc(1, sizeof(*s));
  if (s) {
    s->transport = transport;
    s->types[0] = s->types[1] = ACT_FRONT;
    s->indices[1] = 1;
    s->info.pChannelType = s->types;
    s->info.pChannelIndices = s->indices;
    s->info.profile = s->info.epConfig = -1;
  }
  return s;
}

void aacDecoder_Close(HANDLE_AACDECODER s)
{
  if (s) {
    cats_aac_decoder_free(s->core);
    free(s);
  }
}

static AAC_DECODER_ERROR adopt_config(HANDLE_AACDECODER s, cats_aac_decoder *cfg)
{
  unsigned channels = cfg->core.stats.channels;
  if (!channels || channels > 2) {
    free(cfg);
    return AAC_DEC_UNSUPPORTED_CHANNELCONFIG;
  }
  if (!s->core || !cats_aac__same_layout(&s->core->core, &cfg->core)) {
    cats_aac_decoder_free(s->core);
    s->core = cfg;
  } else {
    free(cfg);
  }
  describe_decoder(s);
  return AAC_DEC_OK;
}

AAC_DECODER_ERROR aacDecoder_ConfigRaw(HANDLE_AACDECODER s, UCHAR *conf[], const UINT length[])
{
  if (!s)
    return AAC_DEC_INVALID_HANDLE;
  if (s->transport != TT_MP4_RAW || !conf || !length || !conf[0])
    return AAC_DEC_UNSUPPORTED_FORMAT;
  cats_aac_decoder *cfg = NULL;
  int rc = cats_aac_decoder_create(conf[0], length[0], &cfg);
  if (rc)
    return rc == -2 ? AAC_DEC_OUT_OF_MEMORY : AAC_DEC_UNSUPPORTED_FORMAT;
  AAC_DECODER_ERROR err = adopt_config(s, cfg);
  if (err == AAC_DEC_OK)
    s->size = 0;
  return err;
}

AAC_DECODER_ERROR aacDecoder_GetFreeBytes(const HANDLE_AACDECODER s, UINT *space)
{
  if (!s)
    return AAC_DEC_INVALID_HANDLE;
  if (!space)
    return AAC_DEC_SET_PARAM_FAIL;
  *space = QUEUE_SIZE - s->size;
  return AAC_DEC_OK;
}

AAC_DECODER_ERROR aacDecoder_Fill(HANDLE_AACDECODER s, UCHAR *input[], const UINT size[], UINT *valid)
{
  if (!s)
    return AAC_DEC_INVALID_HANDLE;
  if (!input || !size || !valid || *valid > size[0] || (*valid && !input[0]))
    return AAC_DEC_SET_PARAM_FAIL;
  size_t count = *valid;
  if (!count)
    return AAC_DEC_OK;
  if (s->transport == TT_MP4_RAW || s->transport == TT_MP4_LATM_MCP1) {
    if (s->size)
      return AAC_DEC_OK;
    if (count > AU_LIMIT)
      return AAC_DEC_TRANSPORT_ERROR;
  }
  if (count > QUEUE_SIZE - s->size)
    count = QUEUE_SIZE - s->size;
  memcpy(s->queue + s->size, input[0] + size[0] - *valid, count);
  s->size += count;
  *valid -= (UINT)count;
  return AAC_DEC_OK;
}

AAC_DECODER_ERROR aacDecoder_SetParam(const HANDLE_AACDECODER s, const AACDEC_PARAM param, const INT value)
{
  if (!s)
    return AAC_DEC_INVALID_HANDLE;
  switch (param) {
  case AAC_TPDEC_CLEAR_BUFFER:
    if (value)
      s->size = 0;
    return AAC_DEC_OK;
  case AAC_PCM_MIN_OUTPUT_CHANNELS:
  case AAC_PCM_MAX_OUTPUT_CHANNELS:
    if (value < -1 || value > 2)
      return AAC_DEC_SET_PARAM_FAIL;
    if (param == AAC_PCM_MIN_OUTPUT_CHANNELS)
      s->min_channels = value > 0 ? (unsigned)value : 0;
    else
      s->max_channels = value > 0 ? (unsigned)value : 0;
    if (s->min_channels > s->max_channels && s->max_channels) {
      if (param == AAC_PCM_MIN_OUTPUT_CHANNELS)
        s->max_channels = s->min_channels;
      else
        s->min_channels = s->max_channels;
    }
    if (s->core)
      describe_decoder(s);
    return AAC_DEC_OK;
  case AAC_PCM_OUTPUT_CHANNEL_MAPPING:
  case AAC_PCM_LIMITER_ENABLE:
    return value >= -1 && value <= 1 ? AAC_DEC_OK : AAC_DEC_SET_PARAM_FAIL;
  case AAC_DRC_ATTENUATION_FACTOR:
  case AAC_DRC_BOOST_FACTOR:
    return !value ? AAC_DEC_OK : AAC_DEC_SET_PARAM_FAIL;
  default:
    return AAC_DEC_SET_PARAM_FAIL;
  }
}

CStreamInfo *aacDecoder_GetStreamInfo(HANDLE_AACDECODER s)
{
  return s ? &s->info : NULL;
}

AAC_DECODER_ERROR aacDecoder_AncDataInit(HANDLE_AACDECODER s, UCHAR *buffer, int size)
{
  if (!s)
    return AAC_DEC_INVALID_HANDLE;
  return size < 0 || (size && !buffer) ? AAC_DEC_ANC_DATA_ERROR : AAC_DEC_OK;
}

AAC_DECODER_ERROR aacDecoder_AncDataGet(HANDLE_AACDECODER s, int index, UCHAR **data, int *size)
{
  if (!s)
    return AAC_DEC_INVALID_HANDLE;
  if (index < 0 || !data || !size)
    return AAC_DEC_ANC_DATA_ERROR;
  *data = NULL;
  *size = 0;
  return AAC_DEC_OK;
}

static unsigned latm_value(cats_aac__br *bits)
{
  unsigned bytes = 1 + cats_aac__get(bits, 2), value = 0;
  for (unsigned i = 0; i < bytes; i++)
    value = (value << 8) | cats_aac__get(bits, 8);
  return value;
}

static AAC_DECODER_ERROR mux_config(cats_aac__br *bits, cats_aac_decoder *cfg)
{
  int wide = cats_aac__get(bits, 1);
  if (wide) {
    if (cats_aac__get(bits, 1))
      return AAC_DEC_UNSUPPORTED_FORMAT;
    latm_value(bits); /* taraBufferFullness */
  }
  if (!cats_aac__get(bits, 1) || cats_aac__get(bits, 6) ||
      cats_aac__get(bits, 4) || cats_aac__get(bits, 3))
    return AAC_DEC_UNSUPPORTED_FORMAT;
  size_t asc_bits = wide ? latm_value(bits) : 0;
  size_t start = bits->pos;
  if (asc_bits > bits->bits - start || (wide && !asc_bits))
    return AAC_DEC_PARSE_ERROR;
  cats_aac__br asc = *bits;
  if (wide)
    asc.bits = start + asc_bits;
  if (cats_aac__asc_read_ga(&cfg->core, &asc))
    return AAC_DEC_UNSUPPORTED_AOT;
  bits->pos = wide ? start + asc_bits : asc.pos;
  if (cats_aac__get(bits, 3))
    return AAC_DEC_UNSUPPORTED_FORMAT;
  cats_aac__get(bits, 8); /* latmBufferFullness */
  if (cats_aac__get(bits, 1))
    return AAC_DEC_UNSUPPORTED_FORMAT;
  if (cats_aac__get(bits, 1))
    cats_aac__get(bits, 8); /* config checksum */
  return bits->bad ? AAC_DEC_PARSE_ERROR : AAC_DEC_OK;
}

static AAC_DECODER_ERROR unpack_latm(HANDLE_AACDECODER s, const uint8_t *data, size_t bytes,
                                     uint8_t *raw, size_t *size)
{
  cats_aac__br bits = {data, bytes * 8, 0, 0};
  if (!cats_aac__get(&bits, 1)) {
    cats_aac_decoder *cfg = calloc(1, sizeof(*cfg));
    if (!cfg)
      return AAC_DEC_OUT_OF_MEMORY;
    AAC_DECODER_ERROR err = mux_config(&bits, cfg);
    if (err != AAC_DEC_OK) {
      free(cfg);
      return err;
    }
    err = adopt_config(s, cfg);
    if (err != AAC_DEC_OK)
      return err;
  }
  unsigned chunk, total = 0;
  do {
    chunk = cats_aac__get(&bits, 8);
    total += chunk;
  } while (!bits.bad && chunk == 255 && total <= AU_LIMIT);
  if (bits.bad || !total || total > AU_LIMIT || total > (bits.bits - bits.pos) / 8)
    return AAC_DEC_PARSE_ERROR;
  for (unsigned i = 0; i < total; i++)
    raw[i] = cats_aac__get(&bits, 8);
  *size = total;
  return AAC_DEC_OK;
}

static void discard_input(HANDLE_AACDECODER s, size_t bytes)
{
  memmove(s->queue, s->queue + bytes, s->size - bytes);
  s->size -= bytes;
}

static void output_sample(HANDLE_AACDECODER s, INT_PCM *out, float left, float right)
{
  for (int c = 0; c < s->info.numChannels; c++) {
    float value = s->info.numChannels == 1 ? (left + right) * 0.5f : c ? right : left;
    float pcm = isnan(value) ? 0 : floorf(value * 32768.0f + 0.5f);
    out[c] = pcm > 32767 ? 32767 : pcm < -32768 ? -32768 : (INT_PCM)pcm;
  }
}

AAC_DECODER_ERROR aacDecoder_DecodeFrame(HANDLE_AACDECODER s, INT_PCM *out, const INT capacity, const UINT flags)
{
  if (!s)
    return AAC_DEC_INVALID_HANDLE;
  if (!out || capacity < 0)
    return AAC_DEC_OUTPUT_BUFFER_TOO_SMALL;
  if (flags & (AACDEC_CONCEAL | AACDEC_FLUSH)) {
    if (!s->core)
      return AAC_DEC_NOT_ENOUGH_BITS;
    size_t count = LC_FRAME * s->info.numChannels;
    if ((size_t)capacity < count)
      return AAC_DEC_OUTPUT_BUFFER_TOO_SMALL;
    for (int i = 0; i < LC_FRAME; i++) {
      float left = (float)(s->core->core.overlap[0][i] / 32768.0);
      float right = s->info.aacNumChannels == 2 ? (float)(s->core->core.overlap[1][i] / 32768.0) : left;
      output_sample(s, out + i * s->info.numChannels, left, right);
    }
    memset(s->core->core.overlap, 0, sizeof s->core->core.overlap);
    return AAC_DEC_OK;
  }
  if (!s->size)
    return AAC_DEC_NOT_ENOUGH_BITS;

  uint8_t latm[AU_LIMIT];
  const uint8_t *raw = s->queue;
  size_t bytes = s->size, consumed = bytes;
  AAC_DECODER_ERROR error = AAC_DEC_OK;
  if (s->transport == TT_MP4_ADTS) {
    if (bytes < 7)
      return AAC_DEC_NOT_ENOUGH_BITS;
    if (raw[0] != 255 || (raw[1] & 0xf6) != 0xf0) {
      discard_input(s, 1);
      return AAC_DEC_TRANSPORT_SYNC_ERROR;
    }
    consumed = ((size_t)(raw[3] & 3u) << 11) | ((size_t)raw[4] << 3) | (raw[5] >> 5);
    size_t header = raw[1] & 1 ? 7 : 9;
    if (consumed <= header) {
      discard_input(s, 1);
      return AAC_DEC_TRANSPORT_SYNC_ERROR;
    }
    if (bytes < consumed)
      return AAC_DEC_NOT_ENOUGH_BITS;
    unsigned fi = (raw[2] >> 2) & 15, channels = ((raw[2] & 1) << 2) | (raw[3] >> 6);
    if ((raw[2] >> 6) != 1 || fi >= 13 || (raw[6] & 3) || channels < 1 || channels > 2) {
      error = AAC_DEC_UNSUPPORTED_FORMAT;
    } else if (!s->core || s->core->core.fi != fi || s->core->core.layout.ch != channels) {
      uint8_t asc[] = {0x10 | (fi >> 1), ((fi & 1) << 7) | (channels << 3)};
      cats_aac_decoder *cfg = NULL;
      int rc = cats_aac_decoder_create(asc, sizeof asc, &cfg);
      error = rc ? (rc == -2 ? AAC_DEC_OUT_OF_MEMORY : AAC_DEC_UNSUPPORTED_FORMAT) : adopt_config(s, cfg);
    }
    raw += header;
    bytes = consumed - header;
  } else if (s->transport == TT_MP4_LOAS || s->transport == TT_MP4_LATM_MCP1) {
    if (s->transport == TT_MP4_LOAS) {
      if (bytes < 3)
        return AAC_DEC_NOT_ENOUGH_BITS;
      if (raw[0] != 0x56 || (raw[1] & 0xe0) != 0xe0) {
        discard_input(s, 1);
        return AAC_DEC_TRANSPORT_SYNC_ERROR;
      }
      consumed = (((raw[1] & 31u) << 8) | raw[2]) + 3u;
      if (bytes < consumed)
        return AAC_DEC_NOT_ENOUGH_BITS;
      raw += 3;
      bytes = consumed - 3;
    }
    error = unpack_latm(s, raw, bytes, latm, &bytes);
    raw = latm;
  }
  if (error != AAC_DEC_OK) {
    if (error != AAC_DEC_OUT_OF_MEMORY)
      discard_input(s, consumed);
    return error;
  }
  if (!s->core)
    return AAC_DEC_UNSUPPORTED_FORMAT;
  if (capacity < LC_FRAME * s->info.numChannels)
    return AAC_DEC_OUTPUT_BUFFER_TOO_SMALL;
  if (flags & (AACDEC_INTR | AACDEC_CLRHIST)) {
    unsigned fi = s->core->core.fi, channels = s->core->core.layout.ch;
    cats_aac__decoder_init(&s->core->core, fi, channels);
  }
  float samples[LC_FRAME * 2];
  size_t written;
  int rc = cats_aac_decode_raw_packet(s->core, raw, bytes, samples, sizeof(samples) / sizeof(*samples), &written);
  if (rc == -2)
    return AAC_DEC_OUT_OF_MEMORY;
  discard_input(s, consumed);
  s->info.numTotalBytes += consumed;
  s->info.numTotalAccessUnits++;
  if (rc) {
    s->info.numBadBytes += consumed;
    s->info.numBadAccessUnits++;
    memset(out, 0, (size_t)s->info.numChannels * LC_FRAME * sizeof(*out));
    return AAC_DEC_DECODE_FRAME_ERROR;
  }
  s->info.bitRate = (INT)(bytes * 8 * (unsigned)s->info.sampleRate / LC_FRAME);
  for (int i = 0; i < LC_FRAME; i++) {
    float left = samples[i * s->info.aacNumChannels];
    float right = s->info.aacNumChannels == 2 ? samples[i * 2 + 1] : left;
    output_sample(s, out + i * s->info.numChannels, left, right);
  }
  return AAC_DEC_OK;
}

static INT library_info(LIB_INFO *info, FDK_MODULE_ID module)
{
  if (!info)
    return -1;
  for (unsigned i = 0; i < FDK_MODULE_LAST; i++) {
    if (info[i].module_id == FDK_NONE) {
      info[i] = (LIB_INFO){.title = "CATS AAC", .build_date = "", .build_time = "",
                           .module_id = module, .version = 1 << 16,
                           .flags = CAPF_AAC_LC, .versionStr = "1.0.0"};
      return 0;
    }
  }
  return -1;
}

INT aacDecoder_GetLibInfo(LIB_INFO *info)
{
  return library_info(info, FDK_AACDEC);
}

struct AACENCODER {
  cats_aac_stream_v1638 stream;
  unsigned limit, channels, rate, bitrate, peak;
  unsigned mux, header_period, mux_version, signaling, afterburner;
  int16_t samples[LC_FRAME * 2];
  unsigned pending;
  int ready, ending;
};

AACENC_ERROR aacEncOpen(HANDLE_AACENCODER *handle, const UINT modules, const UINT max_channels)
{
  if (!handle)
    return AACENC_INVALID_HANDLE;
  *handle = NULL;
  if ((modules && !(modules & 1)) || max_channels > 2)
    return AACENC_UNSUPPORTED_PARAMETER;
  HANDLE_AACENCODER s = calloc(1, sizeof(*s));
  if (!s)
    return AACENC_MEMORY_ERROR;
  s->limit = max_channels ? max_channels : 2;
  s->mux = TT_MP4_RAW;
  *handle = s;
  return AACENC_OK;
}

AACENC_ERROR aacEncClose(HANDLE_AACENCODER *handle)
{
  if (!handle)
    return AACENC_INVALID_HANDLE;
  free(*handle);
  *handle = NULL;
  return AACENC_OK;
}

AACENC_ERROR aacEncoder_SetParam(const HANDLE_AACENCODER s, const AACENC_PARAM param, const UINT value)
{
  if (!s)
    return AACENC_INVALID_HANDLE;
  switch (param) {
  case AACENC_AOT:
    return value == AOT_AAC_LC ? AACENC_OK : AACENC_UNSUPPORTED_PARAMETER;
  case AACENC_BITRATE:
    if (!value || (s->ready && cats_aac_stream_set_bitrate_v1638(&s->stream, value)))
      return AACENC_INVALID_CONFIG;
    s->bitrate = value;
    return AACENC_OK;
  case AACENC_PEAK_BITRATE:
    if (s->ready && value != s->peak)
      return AACENC_INVALID_CONFIG;
    s->peak = value;
    return AACENC_OK;
  case AACENC_BITRATEMODE:
  case AACENC_CHANNELORDER: /* AAC and WAVE order are identical for mono and stereo. */
  case AACENC_SBR_MODE:
    return value <= (param == AACENC_CHANNELORDER ? 1u : 0u) ? AACENC_OK : AACENC_UNSUPPORTED_PARAMETER;
  default:
    break;
  }
  if (s->ready)
    return AACENC_INVALID_CONFIG;
  switch (param) {
  case AACENC_SAMPLERATE:
    if (!value)
      return AACENC_UNSUPPORTED_PARAMETER;
    s->rate = value;
    break;
  case AACENC_CHANNELMODE:
    if (!value || value > s->limit)
      return AACENC_UNSUPPORTED_PARAMETER;
    s->channels = value;
    break;
  case AACENC_TRANSMUX:
    if (!transport_supported((TRANSPORT_TYPE)value))
      return AACENC_UNSUPPORTED_PARAMETER;
    s->mux = value;
    break;
  case AACENC_HEADER_PERIOD:
    s->header_period = value;
    break;
  case AACENC_AUDIOMUXVER:
    if (value > 2)
      return AACENC_UNSUPPORTED_PARAMETER;
    s->mux_version = value;
    break;
  case AACENC_SIGNALING_MODE:
    if (value > 2)
      return AACENC_UNSUPPORTED_PARAMETER;
    s->signaling = value; /* LC has no extension object type to signal. */
    break;
  case AACENC_AFTERBURNER:
    if (value > 1)
      return AACENC_UNSUPPORTED_PARAMETER;
    s->afterburner = value;
    break;
  default:
    return AACENC_UNSUPPORTED_PARAMETER;
  }
  return AACENC_OK;
}

UINT aacEncoder_GetParam(const HANDLE_AACENCODER s, const AACENC_PARAM param)
{
  if (!s)
    return 0;
  switch (param) {
  case AACENC_AOT: return AOT_AAC_LC;
  case AACENC_BITRATE: return s->bitrate;
  case AACENC_PEAK_BITRATE: return s->peak;
  case AACENC_SAMPLERATE: return s->rate;
  case AACENC_CHANNELMODE: return s->channels;
  case AACENC_TRANSMUX: return s->mux;
  case AACENC_HEADER_PERIOD: return s->header_period;
  case AACENC_AUDIOMUXVER: return s->mux_version;
  case AACENC_SIGNALING_MODE: return s->signaling;
  case AACENC_AFTERBURNER: return s->afterburner;
  case AACENC_GRANULE_LENGTH: return LC_FRAME;
  default: return 0;
  }
}

static void put_asc(const HANDLE_AACENCODER s, cats_aac__bw *bits)
{
  cats_aac__put(bits, 5, AOT_AAC_LC);
  cats_aac__put(bits, 4, s->stream.fi);
  cats_aac__put(bits, 4, s->channels);
  cats_aac__put(bits, 3, 0);
}

static void put_mux_config(const HANDLE_AACENCODER s, cats_aac__bw *bits)
{
  cats_aac__put(bits, 1, !!s->mux_version);
  if (s->mux_version) {
    cats_aac__put(bits, 1, 0); /* audioMuxVersionA */
    cats_aac__put(bits, 10, 255); /* one-byte taraBufferFullness */
  }
  cats_aac__put(bits, 1, 1); /* allStreamsSameTimeFraming */
  cats_aac__put(bits, 13, 0); /* one subframe, program and layer */
  if (s->mux_version)
    cats_aac__put(bits, 10, 16); /* explicit length of ASC in bits */
  put_asc(s, bits);
  cats_aac__put(bits, 3, 0);
  cats_aac__put(bits, 8, 255);
  cats_aac__put(bits, 2, 0); /* otherDataPresent, crcCheckPresent */
}

static size_t put_latm(const HANDLE_AACENCODER s, const uint8_t *raw, size_t size,
                       unsigned config, uint8_t *out, size_t capacity)
{
  cats_aac__bw bits = {out, capacity, 0, 0};
  cats_aac__put(&bits, 1, !config);
  if (config)
    put_mux_config(s, &bits);
  size_t left = size;
  while (left >= 255) {
    cats_aac__put(&bits, 8, 255);
    left -= 255;
  }
  cats_aac__put(&bits, 8, (unsigned)left);
  for (size_t i = 0; i < size; i++)
    cats_aac__put(&bits, 8, raw[i]);
  if (bits.bits % 8)
    cats_aac__put(&bits, 8 - (unsigned)(bits.bits % 8), 0);
  return bits.bad ? 0 : bits.bits / 8;
}

AACENC_ERROR aacEncInfo(const HANDLE_AACENCODER s, AACENC_InfoStruct *info)
{
  if (!s)
    return AACENC_INVALID_HANDLE;
  if (!s->ready || !info)
    return AACENC_INIT_ERROR;
  memset(info, 0, sizeof *info);
  info->maxOutBufBytes = s->stream.maximum + 32;
  info->inBufFillLevel = s->pending / s->channels;
  info->inputChannels = s->channels;
  info->frameLength = LC_FRAME;
  info->nDelay = info->nDelayCore = LC_FRAME;
  cats_aac__bw bits = {info->confBuf, sizeof info->confBuf, 0, 0};
  if (s->mux == TT_MP4_LATM_MCP1 || s->mux == TT_MP4_LOAS)
    put_mux_config(s, &bits);
  else
    put_asc(s, &bits);
  info->confSize = (unsigned)((bits.bits + 7) / 8);
  return AACENC_OK;
}

static AACENC_ERROR init_encoder(HANDLE_AACENCODER s)
{
  if (s->ready)
    return AACENC_OK;
  if (!s->rate || !s->channels || !s->bitrate)
    return AACENC_INVALID_CONFIG;
  uint64_t max = s->peak ? (uint64_t)s->peak * LC_FRAME / (8ull * s->rate) : 0;
  if (max > 32)
    max -= (s->mux == TT_MP4_LATM_MCP1 || s->mux == TT_MP4_LOAS) ? 16 : 0;
  if (max > s->channels * 768 + 7)
    max = s->channels * 768 + 7;
  cats_aac_stream_config_v1638 config = {
    .codec = {.sample_rate = s->rate, .channels = s->channels, .bitrate = s->bitrate},
    .mode = s->afterburner, .max_au_bytes = (unsigned)max
  };
  if (cats_aac_stream_init_v1638(&s->stream, &config))
    return AACENC_INVALID_CONFIG;
  s->ready = 1;
  return AACENC_OK;
}

static int buffer_index(const AACENC_BufDesc *desc, int id)
{
  if (!desc || !desc->bufs || !desc->bufferIdentifiers || !desc->bufSizes || !desc->bufElSizes)
    return -1;
  for (int i = 0; i < desc->numBufs; i++)
    if (desc->bufferIdentifiers[i] == id && desc->bufs[i] && desc->bufSizes[i] >= 0)
      return i;
  return -1;
}

AACENC_ERROR aacEncEncode(const HANDLE_AACENCODER s, const AACENC_BufDesc *input,
                          const AACENC_BufDesc *output, const AACENC_InArgs *in,
                          AACENC_OutArgs *out)
{
  if (!s)
    return AACENC_INVALID_HANDLE;
  if (!input && !output && !in && !out)
    return init_encoder(s);
  if (!s->ready || !in || !out)
    return AACENC_INIT_ERROR;
  memset(out, 0, sizeof(*out));
  if (in->numAncBytes || in->numInSamples < -1)
    return AACENC_UNSUPPORTED_PARAMETER;
  int flushing = in->numInSamples < 0;
  if (s->stream.done || (flushing && !s->stream.input_blocks && !s->pending))
    return AACENC_ENCODE_EOF;
  if ((s->ending && !flushing) || (!flushing && (unsigned)in->numInSamples % s->channels))
    return AACENC_INVALID_CONFIG;

  int output_index = buffer_index(output, OUT_BITSTREAM_DATA);
  if (output_index < 0 || output->bufElSizes[output_index] != 1)
    return AACENC_UNSUPPORTED_PARAMETER;
  unsigned needed = LC_FRAME * s->channels - s->pending;
  unsigned take = flushing ? 0 : (unsigned)in->numInSamples;
  if (take > needed)
    take = needed;
  const void *pcm = NULL;
  if (take) {
    int input_index = buffer_index(input, IN_AUDIO_DATA);
    if (input_index < 0 || input->bufElSizes[input_index] != sizeof(INT_PCM) ||
        take > (unsigned)input->bufSizes[input_index] / sizeof(INT_PCM))
      return AACENC_UNSUPPORTED_PARAMETER;
    pcm = input->bufs[input_index];
  }
  if (take < needed && !flushing) {
    if (take)
      memcpy(s->samples + s->pending, pcm, (size_t)take * sizeof(INT_PCM));
    s->pending += take;
    out->numInSamples = take;
    return AACENC_OK;
  }
  int16_t frame[LC_FRAME * 2];
  memcpy(frame, s->samples, s->pending * sizeof(*frame));
  if (take)
    memcpy(frame + s->pending, pcm, (size_t)take * sizeof(*frame));
  size_t frames = (s->pending + take) / s->channels;
  cats_aac_stream_v1638 trial = s->stream;
  cats_aac_stream_packet_v1638 meta;
  uint8_t adts[AU_LIMIT + 1], latm[AU_LIMIT + 1];
  int rc = cats_aac_stream_push_v1638(&trial, frames ? frame : NULL, frames, flushing, 0, adts, sizeof adts, &meta);
  if (rc)
    return AACENC_ENCODE_ERROR;
  size_t size = meta.bytes;
  const uint8_t *data = adts;
  if (size && s->mux == TT_MP4_RAW) {
    data += 7;
    size -= 7;
  } else if (size && (s->mux == TT_MP4_LATM_MCP1 || s->mux == TT_MP4_LOAS)) {
    unsigned header = s->mux == TT_MP4_LOAS ? 3 : 0;
    unsigned config = !meta.index || (s->header_period && meta.index % s->header_period == 0);
    size = put_latm(s, adts + 7, size - 7, config, latm + header, sizeof latm - header);
    if (!size || size > AU_LIMIT)
      return AACENC_ENCODE_ERROR;
    if (header) {
      latm[0] = 0x56;
      latm[1] = 0xe0 | (size >> 8);
      latm[2] = size;
      size += header;
    }
    data = latm;
  }
  if (size > (size_t)output->bufSizes[output_index])
    return AACENC_UNSUPPORTED_PARAMETER;
  memcpy(output->bufs[output_index], data, size);
  s->stream = trial;
  s->pending = 0;
  s->ending = flushing;
  out->numOutBytes = (INT)size;
  out->numInSamples = (INT)take;
  return AACENC_OK;
}

AACENC_ERROR aacEncGetLibInfo(LIB_INFO *info)
{
  return library_info(info, FDK_AACENC) ? AACENC_INIT_ERROR : AACENC_OK;
}
