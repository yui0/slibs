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

#include <algorithm>
#include <cassert>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <vector>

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

class MemoryWriter : public FLAC::Encoder::Stream
{
public:
  std::vector<FLAC__byte> bytes;
  FLAC__uint64 total_samples = 0;

protected:
  FLAC__StreamEncoderWriteStatus write_callback(
      const FLAC__byte data[], size_t size, uint32_t, uint32_t) override
  {
    bytes.insert(bytes.end(), data, data + size);
    return FLAC__STREAM_ENCODER_WRITE_STATUS_OK;
  }

  void metadata_callback(const FLAC__StreamMetadata *block) override
  {
    if (block->type == FLAC__METADATA_TYPE_STREAMINFO)
      total_samples = block->data.stream_info.total_samples;
  }
};

class MemoryReader : public FLAC::Decoder::Stream
{
public:
  explicit MemoryReader(const std::vector<FLAC__byte> &encoded) : bytes(encoded) {}

  std::vector<FLAC__int32> samples;
  unsigned metadata_blocks = 0;

protected:
  FLAC__StreamDecoderReadStatus read_callback(FLAC__byte buffer[], size_t *count) override
  {
    if (position == bytes.size()) {
      *count = 0;
      return FLAC__STREAM_DECODER_READ_STATUS_END_OF_STREAM;
    }
    *count = std::min(*count, bytes.size() - position);
    std::memcpy(buffer, bytes.data() + position, *count);
    position += *count;
    return FLAC__STREAM_DECODER_READ_STATUS_CONTINUE;
  }

  FLAC__StreamDecoderWriteStatus write_callback(
      const FLAC__Frame *frame, const FLAC__int32 *const data[]) override
  {
    samples.insert(samples.end(), data[0], data[0] + frame->header.blocksize);
    return FLAC__STREAM_DECODER_WRITE_STATUS_CONTINUE;
  }

  void metadata_callback(const FLAC__StreamMetadata *block) override
  {
    if (block->type == FLAC__METADATA_TYPE_STREAMINFO)
      ++metadata_blocks;
  }

  void error_callback(FLAC__StreamDecoderErrorStatus) override { assert(false); }

private:
  const std::vector<FLAC__byte> &bytes;
  size_t position = 0;
};

static void check_callbacks(bool ogg)
{
  std::vector<FLAC__int32> input(4111);
  for (size_t i = 0; i < input.size(); ++i)
    input[i] = static_cast<int>((61 * i) % 65536) - 32768;

  MemoryWriter writer;
  assert(writer.set_channels(1));
  assert(writer.set_total_samples_estimate(input.size()));
  assert((ogg ? writer.init_ogg() : writer.init()) == FLAC__STREAM_ENCODER_INIT_STATUS_OK);
  assert(writer.process_interleaved(input.data(), input.size()));
  assert(writer.finish());
  assert(writer.total_samples == input.size());

  MemoryReader reader(writer.bytes);
  assert((ogg ? reader.init_ogg() : reader.init()) == FLAC__STREAM_DECODER_INIT_STATUS_OK);
  assert(reader.process_until_end_of_stream());
  assert(reader.samples == input);
  assert(reader.metadata_blocks == 1);
  assert(reader.finish());
}

int main()
{
  check_callbacks(false);
  check_callbacks(true);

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
