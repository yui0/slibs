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
#include "FLAC++/all.h"

#include <cassert>
#include <cstdlib>
#include <unistd.h>

class Reader : public FLAC::Decoder::File
{
public:
  unsigned samples = 0;

protected:
  FLAC__StreamDecoderWriteStatus write_callback(const FLAC__Frame *frame, const FLAC__int32 *const data[]) override
  {
    for (unsigned i = 0; i < frame->header.blocksize; i++) {
      assert(data[0][i] == 6 * static_cast<int>(samples + i) - 10000);
    }
    samples += frame->header.blocksize;
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
  }

  void error_callback(FLAC__StreamDecoderErrorStatus status) override
  {
    (void)status;
    assert(false);
  }
};

int main()
{
  char path[] = "/tmp/cats-flacxx-compat-XXXXXX";
  int fd = mkstemp(path);
  assert(fd >= 0);
  close(fd);
  FLAC::Encoder::File writer;
  assert(writer && writer.set_channels(1));
  FLAC::Metadata::VorbisComment tags;
  FLAC::Metadata::VorbisComment::Entry title("TITLE", "C++ ABI");
  assert(tags.append_comment(title));
  FLAC::Metadata::Prototype *blocks[] = {&tags};
  assert(writer.set_metadata(blocks, 1));
  assert(writer.init(path) == FLAC__STREAM_ENCODER_INIT_STATUS_OK);
  FLAC__int32 data[53];
  for (unsigned i = 0; i < sizeof(data) / sizeof(*data); i++) {
    data[i] = 6 * static_cast<int>(i) - 10000;
  }
  assert(writer.process_interleaved(data, 53));
  assert(writer.finish());

  Reader decoder;
  assert(decoder.init(path) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(decoder.process_until_end_of_stream() && decoder.samples == 53);
  assert(decoder.finish());
  FLAC::Metadata::VorbisComment read_back;
  assert(FLAC::Metadata::get_tags(path, read_back));
  assert(read_back.get_num_comments() == 1);
  unlink(path);
  return 0;
}
