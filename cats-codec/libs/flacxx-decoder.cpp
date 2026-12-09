/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <FLAC++/decoder.h>

#include <cassert>

namespace FLAC {
namespace Decoder {

Stream::Stream() : decoder_(FLAC__stream_decoder_new()) {}

Stream::~Stream()
{
  if (decoder_) {
    FLAC__stream_decoder_finish(decoder_);
    FLAC__stream_decoder_delete(decoder_);
  }
}

bool Stream::is_valid() const
{
  return decoder_ != nullptr;
}

Stream::State Stream::get_state() const
{
  return decoder_ ? FLAC__stream_decoder_get_state(decoder_) : FLAC__STREAM_DECODER_MEMORY_ALLOCATION_ERROR;
}

bool Stream::set_ogg_serial_number(long value)
{
  assert(is_valid());
  return FLAC__stream_decoder_set_ogg_serial_number(decoder_, value);
}

bool Stream::set_decode_chained_stream(bool value)
{
  assert(is_valid());
  return FLAC__stream_decoder_set_decode_chained_stream(decoder_, value);
}

bool Stream::set_md5_checking(bool value)
{
  assert(is_valid());
  return FLAC__stream_decoder_set_md5_checking(decoder_, value);
}

bool Stream::set_metadata_respond(::FLAC__MetadataType type)
{
  assert(is_valid());
  return FLAC__stream_decoder_set_metadata_respond(decoder_, type);
}

bool Stream::set_metadata_respond_application(const FLAC__byte id[4])
{
  assert(is_valid());
  return FLAC__stream_decoder_set_metadata_respond_application(decoder_, id);
}

bool Stream::set_metadata_respond_all()
{
  assert(is_valid());
  return FLAC__stream_decoder_set_metadata_respond_all(decoder_);
}

bool Stream::set_metadata_ignore(::FLAC__MetadataType type)
{
  assert(is_valid());
  return FLAC__stream_decoder_set_metadata_ignore(decoder_, type);
}

bool Stream::set_metadata_ignore_application(const FLAC__byte id[4])
{
  assert(is_valid());
  return FLAC__stream_decoder_set_metadata_ignore_application(decoder_, id);
}

bool Stream::set_metadata_ignore_all()
{
  assert(is_valid());
  return FLAC__stream_decoder_set_metadata_ignore_all(decoder_);
}

bool Stream::get_decode_chained_stream() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_decode_chained_stream(decoder_);
}

bool Stream::get_md5_checking() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_md5_checking(decoder_);
}

FLAC__uint64 Stream::get_total_samples() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_total_samples(decoder_);
}

FLAC__uint64 Stream::find_total_samples()
{
  assert(is_valid());
  return FLAC__stream_decoder_find_total_samples(decoder_);
}

uint32_t Stream::get_channels() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_channels(decoder_);
}

::FLAC__ChannelAssignment Stream::get_channel_assignment() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_channel_assignment(decoder_);
}

uint32_t Stream::get_bits_per_sample() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_bits_per_sample(decoder_);
}

uint32_t Stream::get_sample_rate() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_sample_rate(decoder_);
}

uint32_t Stream::get_blocksize() const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_blocksize(decoder_);
}

bool Stream::get_decode_position(FLAC__uint64 *position) const
{
  assert(is_valid());
  return FLAC__stream_decoder_get_decode_position(decoder_, position);
}

int32_t Stream::get_link_lengths(FLAC__uint64 **link_lengths)
{
  assert(is_valid());
  return FLAC__stream_decoder_get_link_lengths(decoder_, link_lengths);
}

bool Stream::finish()
{
  assert(is_valid());
  return FLAC__stream_decoder_finish(decoder_);
}

bool Stream::finish_link()
{
  assert(is_valid());
  return FLAC__stream_decoder_finish_link(decoder_);
}

bool Stream::flush()
{
  assert(is_valid());
  return FLAC__stream_decoder_flush(decoder_);
}

bool Stream::reset()
{
  assert(is_valid());
  return FLAC__stream_decoder_reset(decoder_);
}

bool Stream::process_single()
{
  assert(is_valid());
  return FLAC__stream_decoder_process_single(decoder_);
}

bool Stream::process_until_end_of_metadata()
{
  assert(is_valid());
  return FLAC__stream_decoder_process_until_end_of_metadata(decoder_);
}

bool Stream::process_until_end_of_link()
{
  assert(is_valid());
  return FLAC__stream_decoder_process_until_end_of_link(decoder_);
}

bool Stream::process_until_end_of_stream()
{
  assert(is_valid());
  return FLAC__stream_decoder_process_until_end_of_stream(decoder_);
}

bool Stream::skip_single_frame()
{
  assert(is_valid());
  return FLAC__stream_decoder_skip_single_frame(decoder_);
}

bool Stream::skip_single_link()
{
  assert(is_valid());
  return FLAC__stream_decoder_skip_single_link(decoder_);
}

bool Stream::seek_absolute(FLAC__uint64 sample)
{
  assert(is_valid());
  return FLAC__stream_decoder_seek_absolute(decoder_, sample);
}

FLAC__StreamDecoderInitStatus Stream::init()
{
  assert(is_valid());
  return FLAC__stream_decoder_init_stream(decoder_, read_callback_, seek_callback_,
      tell_callback_, length_callback_, eof_callback_, write_callback_,
      metadata_callback_, error_callback_, this);
}

FLAC__StreamDecoderInitStatus Stream::init_ogg()
{
  assert(is_valid());
  return FLAC__stream_decoder_init_ogg_stream(decoder_, read_callback_, seek_callback_,
      tell_callback_, length_callback_, eof_callback_, write_callback_,
      metadata_callback_, error_callback_, this);
}

FLAC__StreamDecoderSeekStatus Stream::seek_callback(FLAC__uint64)
{
  return FLAC__STREAM_DECODER_SEEK_STATUS_UNSUPPORTED;
}

FLAC__StreamDecoderTellStatus Stream::tell_callback(FLAC__uint64 *)
{
  return FLAC__STREAM_DECODER_TELL_STATUS_UNSUPPORTED;
}

FLAC__StreamDecoderLengthStatus Stream::length_callback(FLAC__uint64 *)
{
  return FLAC__STREAM_DECODER_LENGTH_STATUS_UNSUPPORTED;
}

bool Stream::eof_callback()
{
  return false;
}

void Stream::metadata_callback(const FLAC__StreamMetadata *) {}

FLAC__StreamDecoderReadStatus Stream::read_callback_(
    const FLAC__StreamDecoder *, FLAC__byte buffer[], size_t *bytes, void *client)
{
  return static_cast<Stream *>(client)->read_callback(buffer, bytes);
}

FLAC__StreamDecoderSeekStatus Stream::seek_callback_(
    const FLAC__StreamDecoder *, FLAC__uint64 offset, void *client)
{
  return static_cast<Stream *>(client)->seek_callback(offset);
}

FLAC__StreamDecoderTellStatus Stream::tell_callback_(
    const FLAC__StreamDecoder *, FLAC__uint64 *offset, void *client)
{
  return static_cast<Stream *>(client)->tell_callback(offset);
}

FLAC__StreamDecoderLengthStatus Stream::length_callback_(
    const FLAC__StreamDecoder *, FLAC__uint64 *length, void *client)
{
  return static_cast<Stream *>(client)->length_callback(length);
}

FLAC__bool Stream::eof_callback_(const FLAC__StreamDecoder *, void *client)
{
  return static_cast<Stream *>(client)->eof_callback();
}

FLAC__StreamDecoderWriteStatus Stream::write_callback_(
    const FLAC__StreamDecoder *, const FLAC__Frame *frame,
    const FLAC__int32 *const buffer[], void *client)
{
  return static_cast<Stream *>(client)->write_callback(frame, buffer);
}

void Stream::metadata_callback_(
    const FLAC__StreamDecoder *, const FLAC__StreamMetadata *metadata, void *client)
{
  static_cast<Stream *>(client)->metadata_callback(metadata);
}

void Stream::error_callback_(
    const FLAC__StreamDecoder *, FLAC__StreamDecoderErrorStatus status, void *client)
{
  static_cast<Stream *>(client)->error_callback(status);
}

FLAC__StreamDecoderReadStatus File::read_callback(FLAC__byte[], size_t *)
{
  // The C file API supplies its own reader.
  assert(false);
  return FLAC__STREAM_DECODER_READ_STATUS_ABORT;
}

File::File() = default;

File::~File() = default;

FLAC__StreamDecoderInitStatus File::init(FILE *file)
{
  assert(is_valid());
  return FLAC__stream_decoder_init_FILE(
      decoder_, file, write_callback_, metadata_callback_, error_callback_, this);
}

FLAC__StreamDecoderInitStatus File::init(const char *filename)
{
  assert(is_valid());
  return FLAC__stream_decoder_init_file(
      decoder_, filename, write_callback_, metadata_callback_, error_callback_, this);
}

FLAC__StreamDecoderInitStatus File::init(const std::string &filename)
{
  return init(filename.c_str());
}

FLAC__StreamDecoderInitStatus File::init_ogg(FILE *file)
{
  assert(is_valid());
  return FLAC__stream_decoder_init_ogg_FILE(
      decoder_, file, write_callback_, metadata_callback_, error_callback_, this);
}

FLAC__StreamDecoderInitStatus File::init_ogg(const char *filename)
{
  assert(is_valid());
  return FLAC__stream_decoder_init_ogg_file(
      decoder_, filename, write_callback_, metadata_callback_, error_callback_, this);
}

FLAC__StreamDecoderInitStatus File::init_ogg(const std::string &filename)
{
  return init_ogg(filename.c_str());
}

} // namespace Decoder
} // namespace FLAC
