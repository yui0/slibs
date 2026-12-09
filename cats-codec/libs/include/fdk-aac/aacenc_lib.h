/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_FDK_AAC_ENCODER_ABI_H
#define CATS_FDK_AAC_ENCODER_ABI_H

#include "FDK_audio.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef int AACENC_ERROR;
typedef int AACENC_PARAM;
enum {
  AACENC_AFTERBURNER = 512,
  AACENC_AOT = 256,
  AACENC_AUDIOMUXVER = 772,
  AACENC_BITRATE = 257,
  AACENC_BITRATEMODE = 258,
  AACENC_CHANNELMODE = 262,
  AACENC_CHANNELORDER = 263,
  AACENC_ENCODE_EOF = 128,
  AACENC_ENCODE_ERROR = 96,
  AACENC_GRANULE_LENGTH = 261,
  AACENC_HEADER_PERIOD = 769,
  AACENC_INIT_ERROR = 64,
  AACENC_INVALID_CONFIG = 35,
  AACENC_INVALID_HANDLE = 32,
  AACENC_MEMORY_ERROR = 33,
  AACENC_OK = 0,
  AACENC_PEAK_BITRATE = 519,
  AACENC_SAMPLERATE = 259,
  AACENC_SBR_MODE = 260,
  AACENC_SIGNALING_MODE = 770,
  AACENC_TRANSMUX = 768,
  AACENC_UNSUPPORTED_PARAMETER = 34,
};
enum { IN_AUDIO_DATA = 0, OUT_BITSTREAM_DATA = 3 };

typedef struct AACENCODER *HANDLE_AACENCODER;
typedef struct {
  UINT maxOutBufBytes, maxAncBytes, inBufFillLevel, inputChannels;
  UINT frameLength, nDelay, nDelayCore;
  UCHAR confBuf[64];
  UINT confSize;
} AACENC_InfoStruct;

typedef struct {
  INT numBufs;
  void **bufs;
  INT *bufferIdentifiers, *bufSizes, *bufElSizes;
} AACENC_BufDesc;
typedef struct { INT numInSamples, numAncBytes; } AACENC_InArgs;
typedef struct { INT numOutBytes, numInSamples, numAncBytes, bitResState; } AACENC_OutArgs;

AACENC_ERROR aacEncOpen(HANDLE_AACENCODER *encoder, UINT modules, UINT max_channels);
AACENC_ERROR aacEncClose(HANDLE_AACENCODER *encoder);
AACENC_ERROR aacEncoder_SetParam(HANDLE_AACENCODER encoder, AACENC_PARAM param, UINT value);
UINT aacEncoder_GetParam(HANDLE_AACENCODER encoder, AACENC_PARAM param);
AACENC_ERROR aacEncInfo(HANDLE_AACENCODER encoder, AACENC_InfoStruct *info);
AACENC_ERROR aacEncEncode(HANDLE_AACENCODER encoder, const AACENC_BufDesc *input,
                          const AACENC_BufDesc *output, const AACENC_InArgs *in,
                          AACENC_OutArgs *out);
AACENC_ERROR aacEncGetLibInfo(LIB_INFO *info);

#ifdef __cplusplus
}
#endif
#endif
