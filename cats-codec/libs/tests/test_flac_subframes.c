/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 */
#include "FLAC/all.h"
#include "cats_flac.h"

#include <unistd.h>

enum { BLOCK = 16, FRAMES = 4 };

typedef struct {
  int32_t pcm[FRAMES][BLOCK];
  unsigned delivered;
} Analysis;

static void bits(cats_native_flac_bw *w, unsigned count, uint64_t value)
{
  assert(cats_native_flac_w(w, count, value & ((UINT64_C(1) << count) - 1)) == CATS_NATIVE_FLAC_OK);
}

static void write_frame(FILE *file, unsigned frame, Analysis *analysis)
{
  uint8_t data[256] = {0xff, 0xf9, 0x60, 0, frame * BLOCK, BLOCK - 1};
  data[6] = cats_native_flac_crc8(data, 6);
  cats_native_flac_bw w = {data, sizeof(data), 56};
  int32_t *pcm = analysis->pcm[frame];

  if (frame == 0) {
    bits(&w, 8, 1);             /* CONSTANT, one wasted bit */
    bits(&w, 1, 1);
    bits(&w, 15, -5);
    for (unsigned i = 0; i < BLOCK; i++) {
      pcm[i] = -10;
    }
  } else if (frame == 1) {
    bits(&w, 8, 2);             /* VERBATIM */
    for (unsigned i = 0; i < BLOCK; i++) {
      pcm[i] = i * 1777 - 12345;
      bits(&w, 16, pcm[i]);
    }
  } else if (frame == 2) {
    bits(&w, 8, 18);            /* FIXED, order 1 */
    pcm[0] = 10;
    bits(&w, 16, pcm[0]);
    bits(&w, 2, 0);             /* Rice with 4-bit parameters */
    bits(&w, 4, 1);             /* Two partitions */
    bits(&w, 4, 1);
    for (unsigned i = 1; i < BLOCK / 2; i++) {
      pcm[i] = pcm[i - 1] + 1;
      bits(&w, 3, 2);           /* Quotient 1, remainder 0 */
    }
    bits(&w, 4, 15);            /* Escape-coded partition */
    bits(&w, 5, 3);
    for (unsigned i = BLOCK / 2; i < BLOCK; i++) {
      pcm[i] = pcm[i - 1] - 2;
      bits(&w, 3, -2);
    }
  } else {
    bits(&w, 8, 66);            /* LPC, order 2 */
    pcm[0] = 2;
    pcm[1] = 3;
    bits(&w, 16, pcm[0]);
    bits(&w, 16, pcm[1]);
    bits(&w, 4, 3);             /* 4-bit coefficients */
    bits(&w, 5, 0);
    bits(&w, 4, 2);
    bits(&w, 4, -1);
    bits(&w, 2, 1);             /* Rice2 with 5-bit parameters */
    bits(&w, 4, 0);
    bits(&w, 5, 0);
    for (unsigned i = 2; i < BLOCK; i++) {
      pcm[i] = 2 * pcm[i - 1] - pcm[i - 2] + 1;
      bits(&w, 3, 1);           /* Quotient 2, zero remainder bits */
    }
  }
  while (w.bit & 7) {
    bits(&w, 1, 0);
  }
  bits(&w, 16, cats_native_flac_crc16(data, w.bit / 8));
  assert(fwrite(data, 1, w.bit / 8, file) == w.bit / 8);
}

static FLAC__StreamDecoderWriteStatus inspect(const FLAC__StreamDecoder *pub, const FLAC__Frame *frame,
    const FLAC__int32 *const *pcm, void *user)
{
  (void)pub;
  Analysis *analysis = user;
  unsigned index = analysis->delivered++;
  assert(index < FRAMES);
  assert(frame->header.blocksize == BLOCK && frame->header.number.sample_number == index * BLOCK);
  assert(!memcmp(analysis->pcm[index], pcm[0], BLOCK * sizeof(int32_t)));
  const FLAC__Subframe *sub = frame->subframes;
  assert(sub->type == (FLAC__SubframeType)index);
  if (index == 0) {
    assert(sub->data.constant.value == -5 && sub->wasted_bits == 1);
  } else if (index == 1) {
    assert(sub->data.verbatim.data_type == FLAC__VERBATIM_SUBFRAME_DATA_TYPE_INT32);
    assert(!memcmp(sub->data.verbatim.data.int32, pcm[0], BLOCK * sizeof(int32_t)));
  } else if (index == 2) {
    const FLAC__Subframe_Fixed *fixed = &sub->data.fixed;
    const FLAC__EntropyCodingMethod *method = &fixed->entropy_coding_method;
    assert(fixed->order == 1 && fixed->warmup[0] == 10);
    assert(method->type == FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE);
    assert(method->data.partitioned_rice.order == 1);
    const FLAC__EntropyCodingMethod_PartitionedRiceContents *rice = method->data.partitioned_rice.contents;
    assert(rice->parameters[0] == 1 && rice->parameters[1] == 15);
    assert(rice->raw_bits[0] == 0 && rice->raw_bits[1] == 3);
    for (unsigned i = 1; i < BLOCK; i++) {
      assert(fixed->residual[i - 1] == (i < BLOCK / 2 ? 1 : -2));
    }
  } else {
    const FLAC__Subframe_LPC *lpc = &sub->data.lpc;
    assert(lpc->order == 2 && lpc->qlp_coeff_precision == 4 && !lpc->quantization_level);
    assert(lpc->qlp_coeff[0] == 2 && lpc->qlp_coeff[1] == -1 && lpc->warmup[0] == 2 && lpc->warmup[1] == 3);
    assert(lpc->entropy_coding_method.type == FLAC__ENTROPY_CODING_METHOD_PARTITIONED_RICE2);
    assert(!lpc->entropy_coding_method.data.partitioned_rice.order);
    assert(!lpc->entropy_coding_method.data.partitioned_rice.contents->parameters[0]);
    for (unsigned i = 2; i < BLOCK; i++) {
      assert(lpc->residual[i - 2] == 1);
    }
  }
  return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
}

static void error(const FLAC__StreamDecoder *pub, FLAC__StreamDecoderErrorStatus status, void *user)
{
  (void)pub;
  (void)status;
  (void)user;
  assert(false);
}

int main(void)
{
  FILE *file = tmpfile();
  assert(file);
  Analysis analysis = {0};
  uint8_t streaminfo[42];
  assert(cats_native_flac_streaminfo(streaminfo, 44100, 1, 16, FRAMES * BLOCK, BLOCK) == CATS_NATIVE_FLAC_OK);
  assert(fwrite(streaminfo, 1, sizeof(streaminfo), file) == sizeof(streaminfo));
  for (unsigned i = 0; i < FRAMES; i++) {
    write_frame(file, i, &analysis);
  }
  assert(!fseek(file, 0, SEEK_SET));
  FLAC__StreamDecoder *d = FLAC__stream_decoder_new();
  assert(d);
  assert(FLAC__stream_decoder_init_FILE(d, file, inspect, NULL, error, &analysis) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(FLAC__stream_decoder_process_until_end_of_stream(d));
  assert(analysis.delivered == FRAMES && FLAC__stream_decoder_finish(d));
  FLAC__stream_decoder_delete(d);
  return 0;
}
