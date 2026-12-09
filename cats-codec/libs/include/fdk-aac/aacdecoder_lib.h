/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_FDK_AAC_DECODER_ABI_H
#define CATS_FDK_AAC_DECODER_ABI_H

#include "FDK_audio.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int AAC_DECODER_ERROR;
enum {
  AAC_DEC_ANC_DATA_ERROR = 32769,
  AAC_DEC_DECODE_FRAME_ERROR = 16388,
  AAC_DEC_INVALID_HANDLE = 8193,
  AAC_DEC_NOT_ENOUGH_BITS = 4098,
  AAC_DEC_OK = 0,
  AAC_DEC_OUTPUT_BUFFER_TOO_SMALL = 8204,
  AAC_DEC_OUT_OF_MEMORY = 2,
  AAC_DEC_PARSE_ERROR = 16386,
  AAC_DEC_SET_PARAM_FAIL = 8202,
  AAC_DEC_TRANSPORT_ERROR = 16385,
  AAC_DEC_TRANSPORT_SYNC_ERROR = 4097,
  AAC_DEC_UNSUPPORTED_AOT = 8194,
  AAC_DEC_UNSUPPORTED_CHANNELCONFIG = 8199,
  AAC_DEC_UNSUPPORTED_FORMAT = 8195,
};
typedef int AACDEC_PARAM;
enum {
  AAC_DRC_ATTENUATION_FACTOR = 513,
  AAC_DRC_BOOST_FACTOR = 512,
  AAC_PCM_LIMITER_ENABLE = 4,
  AAC_PCM_MAX_OUTPUT_CHANNELS = 18,
  AAC_PCM_MIN_OUTPUT_CHANNELS = 17,
  AAC_PCM_OUTPUT_CHANNEL_MAPPING = 3,
  AAC_TPDEC_CLEAR_BUFFER = 1539,
};
enum { AACDEC_CONCEAL = 1, AACDEC_FLUSH = 2, AACDEC_INTR = 4, AACDEC_CLRHIST = 8 };

typedef struct AAC_DECODER_INSTANCE *HANDLE_AACDECODER;
typedef struct {
  INT sampleRate, frameSize, numChannels;
  AUDIO_CHANNEL_TYPE *pChannelType;
  UCHAR *pChannelIndices;
  INT aacSampleRate, profile;
  AUDIO_OBJECT_TYPE aot;
  INT channelConfig, bitRate, aacSamplesPerFrame, aacNumChannels;
  AUDIO_OBJECT_TYPE extAot;
  INT extSamplingRate;
  UINT outputDelay, flags;
  SCHAR epConfig;
  INT numLostAccessUnits;
  INT64 numTotalBytes, numBadBytes, numTotalAccessUnits, numBadAccessUnits;
  SCHAR drcProgRefLev, drcPresMode;
  INT outputLoudness;
} CStreamInfo;

HANDLE_AACDECODER aacDecoder_Open(TRANSPORT_TYPE transport, UINT layers);
void aacDecoder_Close(HANDLE_AACDECODER decoder);
AAC_DECODER_ERROR aacDecoder_ConfigRaw(HANDLE_AACDECODER decoder, UCHAR *conf[], const UINT length[]);
AAC_DECODER_ERROR aacDecoder_GetFreeBytes(HANDLE_AACDECODER decoder, UINT *space);
AAC_DECODER_ERROR aacDecoder_Fill(HANDLE_AACDECODER decoder, UCHAR *input[], const UINT size[], UINT *valid);
AAC_DECODER_ERROR aacDecoder_SetParam(HANDLE_AACDECODER decoder, AACDEC_PARAM param, INT value);
CStreamInfo *aacDecoder_GetStreamInfo(HANDLE_AACDECODER decoder);
AAC_DECODER_ERROR aacDecoder_AncDataInit(HANDLE_AACDECODER decoder, UCHAR *buffer, int size);
AAC_DECODER_ERROR aacDecoder_AncDataGet(HANDLE_AACDECODER decoder, int index, UCHAR **data, int *size);
AAC_DECODER_ERROR aacDecoder_DecodeFrame(HANDLE_AACDECODER decoder, INT_PCM *output, INT capacity, UINT flags);
INT aacDecoder_GetLibInfo(LIB_INFO *info);

#ifdef __cplusplus
}
#endif
#endif
