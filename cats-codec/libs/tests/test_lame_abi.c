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
#include <string.h>
#include <cats_mpeg_audio.h>
#include <lame/lame.h>

static void encode_mode(vbr_mode mode, int rate, int channels)
{
  enum { FRAMES = 3171 };
  float pcm[FRAMES * 2];
  for (int i = 0; i < FRAMES; i++)
    for (int c = 0; c < channels; c++)
      pcm[i * channels + c] = (float)(.28 * sin(6.283185307179586 * (555 + 113 * c) * i / rate));
  lame_t enc = lame_init();
  assert(enc);
  assert(lame_get_disable_reservoir(enc) == 1);
  assert(!lame_set_in_samplerate(enc, rate));
  assert(!lame_set_out_samplerate(enc, rate));
  assert(!lame_set_num_channels(enc, channels));
  assert(!lame_set_VBR(enc, mode));
  assert(!lame_set_brate(enc, 64));
  assert(!lame_set_VBR_mean_bitrate_kbps(enc, 64));
  lame_set_write_id3tag_automatic(enc, 0);
  id3tag_set_title(enc, "Berry 猫");
  assert(!id3tag_set_genre(enc, "Rock"));
  uint8_t id3[128];
  assert(lame_get_id3v2_tag(enc, id3, sizeof id3) > 10);
  assert(!memcmp(id3, "ID3\x04", 4));
  assert(lame_get_id3v1_tag(enc, id3, sizeof id3) == 128 && id3[127] == 17);
  assert(!lame_init_params(enc));
  assert(lame_get_framesize(enc) == (rate >= 32000 ? 1152 : 576));
  assert(lame_get_encoder_delay(enc) > 0);
  uint8_t packet[16000];
  assert(lame_encode_buffer_interleaved_ieee_float(enc, pcm, 379, packet, 1) == -1);
  size_t size = 0;
  for (int i = 0; i < FRAMES; i += 379) {
    int chunk = FRAMES - i < 379 ? FRAMES - i : 379;
    int bytes = lame_encode_buffer_interleaved_ieee_float(enc, pcm + i * channels,
        chunk, packet + size, (int)(sizeof(packet) - size));
    assert(bytes >= 0);
    size += (size_t)bytes;
  }
  int bytes = lame_encode_flush(enc, packet + size, (int)(sizeof(packet) - size));
  assert(bytes > 0);
  size += (size_t)bytes;
  assert(lame_encode_flush(enc, packet, sizeof(packet)) == 0);
  size_t tag = lame_get_lametag_frame(enc, NULL, 0);
  assert(tag && tag < size && lame_get_lametag_frame(enc, packet, tag) == tag);
  cats_mpeg_audio_mp3_gapless_info info;
  assert(!cats_mpeg_audio_mp3_gapless_metadata(packet, size, &info));
  assert(info.tag_bytes == tag && info.valid_delay);
  assert(info.encoder_delay == (unsigned)lame_get_encoder_delay(enc));
  assert(info.encoder_padding == (unsigned)lame_get_encoder_padding(enc));
  assert(info.frames * (unsigned)lame_get_framesize(enc) == FRAMES + info.encoder_delay + info.encoder_padding);
  for (size_t offset = tag; offset < size;) {
    cats_mpeg_audio_mp3_info frame;
    assert(!cats_mpeg_audio_mp3_header(packet + offset, size - offset, &frame));
    assert(frame.frame_bytes <= size - offset);
    assert(packet[offset + 4] == 0);
    if (frame.version == 3)
      assert((packet[offset + 5] & 128) == 0);
    offset += frame.frame_bytes;
  }
  assert(!lame_close(enc));
}

int main(void)
{
  encode_mode(vbr_off, 44100, 2);
  encode_mode(vbr_abr, 22050, 1);
  encode_mode(vbr_default, 8000, 2);
  return 0;
}
