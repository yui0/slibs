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
#include <opus/opus_multistream.h>

enum { FRAMES = 960, RATE = 48000 };

static void roundtrip(int channels)
{
  unsigned char map[8], packet[16000];
  int streams, coupled, error = 0;
  OpusMSEncoder *enc = opus_multistream_surround_encoder_create(RATE, channels,
      channels > 2, &streams, &coupled, map, OPUS_APPLICATION_RESTRICTED_LOWDELAY, &error);
  assert(enc && error == OPUS_OK);
  OpusMSDecoder *dec = opus_multistream_decoder_create(RATE, channels, streams, coupled, map, &error);
  assert(dec && error == OPUS_OK);
  int delay = 0, rate = 0;
  assert(opus_multistream_encoder_ctl(enc, OPUS_GET_LOOKAHEAD(&delay)) == 0 && delay == 120);
  assert(opus_multistream_decoder_ctl(dec, OPUS_GET_SAMPLE_RATE(&rate)) == 0 && rate == RATE);
  float input[FRAMES * 8], output[FRAMES * 8];
  const double tau = 6.283185307179586;
  for (int block = 0; block < 6; block++) {
    for (int j = 0; j < FRAMES; j++)
      for (int c = 0; c < channels; c++) {
        int hz = channels == 6 && c == 5 ? 60 : 500 + c * 150;
        input[j * channels + c] = (float)(.2 * sin(tau * hz * (block * FRAMES + j) / RATE));
      }
    int n = opus_multistream_encode_float(enc, input, FRAMES, packet, sizeof(packet));
    assert(n > 0);
    assert(opus_packet_get_nb_samples(packet, n, RATE) == FRAMES);
    assert(opus_multistream_decode_float(dec, packet, n, output, FRAMES - 1, 0) == OPUS_BUFFER_TOO_SMALL);
    assert(opus_multistream_decode_float(dec, packet, n, output, FRAMES, 0) == FRAMES);
    if (block != 5)
      continue;
    for (int c = 0; c < channels; c++) {
      int hz = channels == 6 && c == 5 ? 60 : 500 + c * 150;
      double cross = 0, xx = 0, yy = 0;
      for (int j = 0; j < FRAMES; j++) {
        double x = output[j * channels + c];
        double y = .2 * sin(tau * hz * (block * FRAMES + j - delay) / RATE);
        cross += x*y;
        xx += x*x;
        yy += y*y;
      }
      assert(xx > yy * .2 && xx < yy * 3);
      assert(cross > sqrt(xx * yy) * .93);
    }
  }
  opus_multistream_encoder_destroy(enc);
  opus_multistream_decoder_destroy(dec);
}

int main(void)
{
  assert(opus_encoder_get_size(0) == 0);
  assert(opus_packet_get_nb_samples((const unsigned char *)"\x03", 1, RATE) == OPUS_INVALID_PACKET);
  roundtrip(1);
  roundtrip(2);
  roundtrip(6);
  return 0;
}
