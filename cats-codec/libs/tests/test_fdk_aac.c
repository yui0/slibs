/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fdk-aac/aacdecoder_lib.h>
#include <fdk-aac/aacenc_lib.h>

static void encode(FILE *file, unsigned transport)
{
  HANDLE_AACENCODER enc = NULL;
  assert(aacEncOpen(&enc, 0, 2) == AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_AOT,AOT_AAC_LC)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_SAMPLERATE,48000)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_CHANNELMODE,MODE_2)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_BITRATE,96000)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_PEAK_BITRATE,192000)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_TRANSMUX,transport)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_AUDIOMUXVER,2)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_HEADER_PERIOD,1)==AACENC_OK);
  assert(aacEncoder_SetParam(enc,AACENC_AFTERBURNER,1)==AACENC_OK);
  assert(aacEncEncode(enc,NULL,NULL,NULL,NULL)==AACENC_OK);
  AACENC_InfoStruct info;
  assert(aacEncInfo(enc,&info)==AACENC_OK && info.frameLength == 1024 && info.inputChannels==2);
  assert(fwrite(&info.confSize, sizeof(unsigned), 1, file) == 1);
  assert(fwrite(info.confBuf, 1, info.confSize, file) == info.confSize);

  INT_PCM pcm[2048];
  UCHAR bytes[8192];
  void *in = pcm, *out = bytes;
  int in_id = IN_AUDIO_DATA, out_id = OUT_BITSTREAM_DATA;
  int in_size = sizeof pcm, out_size = sizeof bytes, in_el = sizeof(INT_PCM), out_el = 1;
  AACENC_BufDesc in_desc = {1, &in, &in_id, &in_size, &in_el};
  AACENC_BufDesc out_desc = {1, &out, &out_id, &out_size, &out_el};
  unsigned frames = 0;
  for (unsigned i = 0; i < 21; i++) {
    for (int k = 0; k < 1024; k++) {
      pcm[2*k] = (INT_PCM)(11000 * sin((i*1024+k)*0.125));
      pcm[2*k+1] = (INT_PCM)(-8000 * sin((i*1024+k)*0.2));
    }
    AACENC_InArgs args = {i < 16 ? 2048 : -1, 0};
    AACENC_OutArgs result = {0};
    AACENC_ERROR rc = aacEncEncode(enc, i < 16 ? &in_desc : NULL,&out_desc,&args,&result);
    if (rc == AACENC_ENCODE_EOF)
      break;
    if (rc != AACENC_OK)
      fprintf(stderr,"encode transport %u packet %u rc=%x\n",transport,i,rc);
    assert(rc == AACENC_OK);
    assert(i >= 16 || result.numInSamples == 2048);
    unsigned n = result.numOutBytes;
    if (n) {
      assert(fwrite(&n, sizeof(unsigned), 1, file) == 1);
      assert(fwrite(bytes,1,n,file)==n);
      frames++;
    }
  }
  assert(frames >= 16 && aacEncClose(&enc)==AACENC_OK && !enc);
  printf("encoded %u AAC-LC packets for transport %u\n",frames,transport);
}

static void decode(FILE *file, unsigned transport)
{
  HANDLE_AACDECODER dec=aacDecoder_Open(transport,1);
  assert(dec);
  assert(aacDecoder_SetParam(dec,AAC_PCM_MIN_OUTPUT_CHANNELS,2)==AAC_DEC_OK);
  assert(aacDecoder_SetParam(dec,AAC_PCM_MAX_OUTPUT_CHANNELS,2)==AAC_DEC_OK);
  unsigned n;
  UCHAR config[64], bytes[8192], *data=config;
  assert(fread(&n,sizeof n,1,file)==1 && n<=sizeof config && fread(config,1,n,file)==n);
  if (transport==TT_MP4_RAW)
    assert(aacDecoder_ConfigRaw(dec,&data,&n)==AAC_DEC_OK);
  unsigned frames=0;
  int peak=0;
  while(fread(&n,sizeof n,1,file)==1) {
    assert(n<=sizeof bytes && fread(bytes,1,n,file)==n);
    data=bytes;
    unsigned valid=n;
    assert(aacDecoder_Fill(dec,&data,&n,&valid)==AAC_DEC_OK && !valid);
    INT_PCM out[2048];
    AAC_DECODER_ERROR rc=aacDecoder_DecodeFrame(dec,out,2048,0);
    if (rc != AAC_DEC_OK)
      fprintf(stderr,"decode transport %u packet %u rc=%x\n",transport,frames,rc);
    assert(rc==AAC_DEC_OK);
    CStreamInfo *info=aacDecoder_GetStreamInfo(dec);
    assert(info && info->sampleRate==48000 && info->numChannels==2 && info->frameSize==1024);
    for(int i=0;i<2048;i++)
      if(abs(out[i])>peak)peak=abs(out[i]);
    frames++;
  }
  aacDecoder_Close(dec);
  assert(frames>=16 && peak>3000 && peak<20000);
  printf("decoded %u AAC-LC packets for transport %u, peak=%d\n",frames,transport,peak);
}

int main(int argc,char **argv)
{
  assert(argc==4);
  int enc=!strcmp(argv[1],"encode");
  FILE *file=fopen(argv[3], enc?"wb":"rb");
  assert(file);
  if(enc) encode(file,atoi(argv[2])); else decode(file,atoi(argv[2]));
  fclose(file);
}
