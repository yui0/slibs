/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libopenh264 ABI test, written against the real C++ class declarations (virtual calls through
 * ISVCEncoder / ISVCDecoder): encode -> decode round trips, parameter sets, flush and error paths.
 */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "wels/codec_api.h"
#include "wels/codec_ver.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void make(std::vector<unsigned char> &y, std::vector<unsigned char> &u, std::vector<unsigned char> &v, int w, int h, int t)
{
  y.resize((size_t)w * h);
  u.resize((size_t)(w / 2) * (h / 2));
  v.resize(u.size());
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int val = 128 + (int)(60 * sin((i + 3 * t) * 0.15) * cos(j * 0.11));
      if (i > 12 + t && i < 30 + t && j > 8 && j < 26) val = 220;
      y[(size_t)j * w + i] = (unsigned char)(val < 0 ? 0 : val > 255 ? 255 : val);
    }
  for (int j = 0; j < h / 2; j++)
    for (int i = 0; i < w / 2; i++) {
      u[(size_t)j * (w / 2) + i] = (unsigned char)(110 + i + t);
      v[(size_t)j * (w / 2) + i] = (unsigned char)(150 - j);
    }
}

static double psnr(const unsigned char *a, int sa, const unsigned char *b, int sb, int w, int h)
{
  double se = 0;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int d = a[(size_t)j * sa + i] - b[(size_t)j * sb + i];
      se += d * d;
    }
  se /= (double)w * h;
  return se < 1e-9 ? 99 : 10 * log10(255.0 * 255 / se);
}

static void roundtrip(int w, int h)
{
  ISVCEncoder *enc = NULL;
  ISVCDecoder *dec = NULL;
  SEncParamBase p;
  SDecodingParam dp;
  CHECK(WelsCreateSVCEncoder(&enc) == 0 && enc);
  CHECK(WelsCreateDecoder(&dec) == 0 && dec);
  memset(&p, 0, sizeof p);
  p.iUsageType = CAMERA_VIDEO_REAL_TIME;
  p.iPicWidth = w;
  p.iPicHeight = h;
  p.iTargetBitrate = 2000000;
  p.iRCMode = RC_QUALITY_MODE;
  p.fMaxFrameRate = 30;
  CHECK(enc->Initialize(&p) == 0);
  memset(&dp, 0, sizeof dp);
  dp.sVideoProperty.eVideoBsType = VIDEO_BITSTREAM_DEFAULT;
  CHECK(dec->Initialize(&dp) == 0);
  {
    SFrameBSInfo ps;
    memset(&ps, 0, sizeof ps);
    CHECK(enc->EncodeParameterSets(&ps) == 0);
    const SLayerBSInfo &layer = ps.sLayerInfo[0];
    CHECK(ps.iLayerNum == 1 && layer.iNalCount >= 2 && layer.pBsBuf && layer.pNalLengthInByte);
    if (layer.pBsBuf && layer.pNalLengthInByte && layer.pNalLengthInByte[0] >= 5) {
      const unsigned char *nal = layer.pBsBuf;
      const int start = nal[2] == 1 ? 3 : 4;
      CHECK(nal[0] == 0 && nal[1] == 0 && nal[start - 1] == 1 && (nal[start] & 31) == 7);
    } else {
      CHECK(false);
    }
  }
  double worst = 99;
  int got = 0;
  for (int t = 0; t < 4; t++) {
    std::vector<unsigned char> y, u, v;
    SSourcePicture pic;
    SFrameBSInfo bs;
    unsigned char *out[3] = {0, 0, 0};
    SBufferInfo info;
    std::vector<unsigned char> stream;
    make(y, u, v, w, h, t);
    memset(&pic, 0, sizeof pic);
    pic.iColorFormat = videoFormatI420;
    pic.iPicWidth = w;
    pic.iPicHeight = h;
    pic.iStride[0] = w;
    pic.iStride[1] = pic.iStride[2] = w / 2;
    pic.pData[0] = y.data();
    pic.pData[1] = u.data();
    pic.pData[2] = v.data();
    pic.uiTimeStamp = t * 33;
    memset(&bs, 0, sizeof bs);
    if (t == 2) CHECK(enc->ForceIntraFrame(true) == 0);
    CHECK(enc->EncodeFrame(&pic, &bs) == 0);
    CHECK(bs.eFrameType == (t % 2 == 0 ? videoFrameTypeIDR : videoFrameTypeP));
    CHECK(bs.iLayerNum >= 1 && bs.iFrameSizeInBytes > 0);
    for (int l = 0; l < bs.iLayerNum; l++) {
      int n = 0;
      for (int k = 0; k < bs.sLayerInfo[l].iNalCount; k++) n += bs.sLayerInfo[l].pNalLengthInByte[k];
      stream.insert(stream.end(), bs.sLayerInfo[l].pBsBuf, bs.sLayerInfo[l].pBsBuf + n);
    }
    CHECK((int)stream.size() == bs.iFrameSizeInBytes);
    memset(&info, 0, sizeof info);
    info.uiInBsTimeStamp = t * 33;
    DECODING_STATE st = dec->DecodeFrameNoDelay(stream.data(), (int)stream.size(), out, &info);
    CHECK(st == dsErrorFree);
    CHECK(info.iBufferStatus == 1);
    if (info.iBufferStatus == 1) {
      got++;
      CHECK(info.UsrData.sSystemBuffer.iWidth == w && info.UsrData.sSystemBuffer.iHeight == h);
      CHECK(info.UsrData.sSystemBuffer.iFormat == videoFormatI420);
      double q = psnr(y.data(), w, info.pDst[0], info.UsrData.sSystemBuffer.iStride[0], w, h);
      if (q < worst) worst = q;
      CHECK(info.uiOutYuvTimeStamp == (unsigned long long)(t * 33));
    }
  }
  printf("openh264 %dx%d: %d frames, worst Y psnr %.1f dB\n", w, h, got, worst);
  CHECK(got == 4);
  CHECK(worst > 28);
  {
    SBufferInfo info;
    unsigned char *out[3] = {0, 0, 0};
    memset(&info, 0, sizeof info);
    CHECK(dec->FlushFrame(out, &info) == dsErrorFree);
    CHECK(info.iBufferStatus == 0);
  }
  CHECK(dec->Uninitialize() == 0);
  CHECK(enc->Uninitialize() == 0);
  WelsDestroyDecoder(dec);
  WelsDestroySVCEncoder(enc);
}

int main()
{
  OpenH264Version v = WelsGetCodecVersion();
  SDecoderCapability cap;
  CHECK(v.uMajor == OPENH264_MAJOR && v.uMinor == OPENH264_MINOR && v.uRevision == OPENH264_REVISION);
  CHECK(WelsGetDecoderCapability(&cap) == 0 && cap.iProfileIdc >= 66);
  roundtrip(64, 48);
  roundtrip(176, 144);
  {
    ISVCDecoder *dec = NULL;
    unsigned char *out[3] = {0, 0, 0};
    SBufferInfo info;
    unsigned char junk[32] = {1, 2, 3, 4, 5};
    SDecodingParam dp;
    memset(&dp, 0, sizeof dp);
    memset(&info, 0, sizeof info);
    WelsCreateDecoder(&dec);
    CHECK(dec->DecodeFrameNoDelay(junk, sizeof junk, out, &info) == dsInitialOptExpected);
    dec->Initialize(&dp);
    CHECK(dec->DecodeFrameNoDelay(junk, sizeof junk, out, &info) != dsErrorFree || info.iBufferStatus == 0);
    CHECK(info.iBufferStatus == 0);
    int n = -1;
    CHECK(dec->GetOption(DECODER_OPTION_NUM_OF_FRAMES_REMAINING_IN_BUFFER, &n) == 0 && n == 0);
    WelsDestroyDecoder(dec);
  }
  printf(failures ? "test_openh264_abi: %d FAILURES\n" : "test_openh264_abi: ok (%d failures)\n", failures);
  return failures ? 1 : 0;
}
