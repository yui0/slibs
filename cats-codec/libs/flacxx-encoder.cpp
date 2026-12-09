/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <FLAC++/encoder.h>

#include <cassert>
#include <memory>
#include <new>

namespace FLAC {
namespace Encoder {

Stream::Stream() : encoder_(FLAC__stream_encoder_new()) {}

Stream::~Stream()
{
  if (encoder_) {
    FLAC__stream_encoder_finish(encoder_);
    FLAC__stream_encoder_delete(encoder_);
  }
}

bool Stream::is_valid() const
{
  return encoder_ != nullptr;
}

Stream::State Stream::get_state() const
{
  return encoder_ ? FLAC__stream_encoder_get_state(encoder_) : FLAC__STREAM_ENCODER_MEMORY_ALLOCATION_ERROR;
}

bool Stream::set_ogg_serial_number(long value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_ogg_serial_number(encoder_, value);
}

bool Stream::set_verify(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_verify(encoder_, value);
}

bool Stream::set_streamable_subset(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_streamable_subset(encoder_, value);
}

bool Stream::set_channels(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_channels(encoder_, value);
}

bool Stream::set_bits_per_sample(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_bits_per_sample(encoder_, value);
}

bool Stream::set_sample_rate(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_sample_rate(encoder_, value);
}

bool Stream::set_compression_level(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_compression_level(encoder_, value);
}

bool Stream::set_blocksize(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_blocksize(encoder_, value);
}

bool Stream::set_do_mid_side_stereo(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_do_mid_side_stereo(encoder_, value);
}

bool Stream::set_loose_mid_side_stereo(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_loose_mid_side_stereo(encoder_, value);
}

bool Stream::set_apodization(const char *specification)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_apodization(encoder_, specification);
}

bool Stream::set_max_lpc_order(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_max_lpc_order(encoder_, value);
}

bool Stream::set_qlp_coeff_precision(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_qlp_coeff_precision(encoder_, value);
}

bool Stream::set_do_qlp_coeff_prec_search(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_do_qlp_coeff_prec_search(encoder_, value);
}

bool Stream::set_do_escape_coding(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_do_escape_coding(encoder_, value);
}

bool Stream::set_do_exhaustive_model_search(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_do_exhaustive_model_search(encoder_, value);
}

bool Stream::set_min_residual_partition_order(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_min_residual_partition_order(encoder_, value);
}

bool Stream::set_max_residual_partition_order(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_max_residual_partition_order(encoder_, value);
}

bool Stream::set_rice_parameter_search_dist(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_rice_parameter_search_dist(encoder_, value);
}

bool Stream::set_total_samples_estimate(FLAC__uint64 value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_total_samples_estimate(encoder_, value);
}

bool Stream::set_limit_min_bitrate(bool value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_limit_min_bitrate(encoder_, value);
}

uint32_t Stream::set_num_threads(uint32_t value)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_num_threads(encoder_, value);
}

Decoder::Stream::State Stream::get_verify_decoder_state() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_verify_decoder_state(encoder_);
}

void Stream::get_verify_decoder_error_stats(FLAC__uint64 *absolute_sample, uint32_t *frame_number, uint32_t *channel, uint32_t *sample, FLAC__int32 *expected, FLAC__int32 *got)
{
  assert(is_valid());
  FLAC__stream_encoder_get_verify_decoder_error_stats(encoder_, absolute_sample, frame_number, channel, sample, expected, got);
}

bool Stream::get_verify() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_verify(encoder_);
}

bool Stream::get_streamable_subset() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_streamable_subset(encoder_);
}

bool Stream::get_do_mid_side_stereo() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_do_mid_side_stereo(encoder_);
}

bool Stream::get_loose_mid_side_stereo() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_loose_mid_side_stereo(encoder_);
}

uint32_t Stream::get_channels() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_channels(encoder_);
}

uint32_t Stream::get_bits_per_sample() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_bits_per_sample(encoder_);
}

uint32_t Stream::get_sample_rate() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_sample_rate(encoder_);
}

uint32_t Stream::get_blocksize() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_blocksize(encoder_);
}

uint32_t Stream::get_max_lpc_order() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_max_lpc_order(encoder_);
}

uint32_t Stream::get_qlp_coeff_precision() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_qlp_coeff_precision(encoder_);
}

bool Stream::get_do_qlp_coeff_prec_search() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_do_qlp_coeff_prec_search(encoder_);
}

bool Stream::get_do_escape_coding() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_do_escape_coding(encoder_);
}

bool Stream::get_do_exhaustive_model_search() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_do_exhaustive_model_search(encoder_);
}

uint32_t Stream::get_min_residual_partition_order() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_min_residual_partition_order(encoder_);
}

uint32_t Stream::get_max_residual_partition_order() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_max_residual_partition_order(encoder_);
}

uint32_t Stream::get_rice_parameter_search_dist() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_rice_parameter_search_dist(encoder_);
}

FLAC__uint64 Stream::get_total_samples_estimate() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_total_samples_estimate(encoder_);
}

bool Stream::get_limit_min_bitrate() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_limit_min_bitrate(encoder_);
}

uint32_t Stream::get_num_threads() const
{
  assert(is_valid());
  return FLAC__stream_encoder_get_num_threads(encoder_);
}

bool Stream::finish()
{
  assert(is_valid());
  return FLAC__stream_encoder_finish(encoder_);
}

bool Stream::process(const FLAC__int32 * const buffer[], uint32_t samples)
{
  assert(is_valid());
  return FLAC__stream_encoder_process(encoder_, buffer, samples);
}

bool Stream::process_interleaved(const FLAC__int32 buffer[], uint32_t samples)
{
  assert(is_valid());
  return FLAC__stream_encoder_process_interleaved(encoder_, buffer, samples);
}

bool Stream::set_metadata(FLAC__StreamMetadata **blocks, uint32_t count)
{
  assert(is_valid());
  return FLAC__stream_encoder_set_metadata(encoder_, blocks, count);
}

bool Stream::set_metadata(Metadata::Prototype **blocks, uint32_t count)
{
  assert(is_valid());
  if (!count) return FLAC__stream_encoder_set_metadata(encoder_, nullptr, 0);
  if (!blocks || count > SIZE_MAX / sizeof(FLAC__StreamMetadata *)) return false;

  std::unique_ptr<FLAC__StreamMetadata *[]> raw(
      new (std::nothrow) FLAC__StreamMetadata *[count]);
  if (!raw) return false;
  for (uint32_t i = 0; i < count; ++i) {
    if (!blocks[i] || !blocks[i]->is_valid()) return false;
    const FLAC__StreamMetadata *block = *blocks[i];
    raw[i] = const_cast<FLAC__StreamMetadata *>(block);
  }
  return FLAC__stream_encoder_set_metadata(encoder_, raw.get(), count);
}

FLAC__StreamEncoderInitStatus Stream::init()
{
  assert(is_valid());
  return FLAC__stream_encoder_init_stream(
      encoder_, write_callback_, seek_callback_, tell_callback_, metadata_callback_, this);
}

FLAC__StreamEncoderInitStatus Stream::init_ogg()
{
  assert(is_valid());
  return FLAC__stream_encoder_init_ogg_stream(encoder_, read_callback_, write_callback_,
      seek_callback_, tell_callback_, metadata_callback_, this);
}

FLAC__StreamEncoderReadStatus Stream::read_callback(FLAC__byte[], size_t *)
{
  return FLAC__STREAM_ENCODER_READ_STATUS_UNSUPPORTED;
}

FLAC__StreamEncoderSeekStatus Stream::seek_callback(FLAC__uint64)
{
  return FLAC__STREAM_ENCODER_SEEK_STATUS_UNSUPPORTED;
}

FLAC__StreamEncoderTellStatus Stream::tell_callback(FLAC__uint64 *)
{
  return FLAC__STREAM_ENCODER_TELL_STATUS_UNSUPPORTED;
}

void Stream::metadata_callback(const FLAC__StreamMetadata *) {}

FLAC__StreamEncoderReadStatus Stream::read_callback_(
    const FLAC__StreamEncoder *, FLAC__byte buffer[], size_t *bytes, void *client)
{
  return static_cast<Stream *>(client)->read_callback(buffer, bytes);
}

FLAC__StreamEncoderWriteStatus Stream::write_callback_(
    const FLAC__StreamEncoder *, const FLAC__byte buffer[], size_t bytes,
    uint32_t samples, uint32_t current_frame, void *client)
{
  return static_cast<Stream *>(client)->write_callback(buffer, bytes, samples, current_frame);
}

FLAC__StreamEncoderSeekStatus Stream::seek_callback_(
    const FLAC__StreamEncoder *, FLAC__uint64 offset, void *client)
{
  return static_cast<Stream *>(client)->seek_callback(offset);
}

FLAC__StreamEncoderTellStatus Stream::tell_callback_(
    const FLAC__StreamEncoder *, FLAC__uint64 *offset, void *client)
{
  return static_cast<Stream *>(client)->tell_callback(offset);
}

void Stream::metadata_callback_(
    const FLAC__StreamEncoder *, const FLAC__StreamMetadata *metadata, void *client)
{
  static_cast<Stream *>(client)->metadata_callback(metadata);
}

FLAC__StreamEncoderWriteStatus File::write_callback(
    const FLAC__byte[], size_t, uint32_t, uint32_t)
{
  // The C file API supplies its own writer.
  assert(false);
  return FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
}

void File::progress_callback(FLAC__uint64, FLAC__uint64, uint32_t, uint32_t) {}

void File::progress_callback_(const FLAC__StreamEncoder *, FLAC__uint64 bytes,
    FLAC__uint64 samples, uint32_t frames, uint32_t estimated_frames, void *client)
{
  static_cast<File *>(client)->progress_callback(bytes, samples, frames, estimated_frames);
}

File::File() = default;

File::~File() = default;

FLAC__StreamEncoderInitStatus File::init(FILE *file)
{
  assert(is_valid());
  return FLAC__stream_encoder_init_FILE(
      encoder_, file, progress_callback_, this);
}

FLAC__StreamEncoderInitStatus File::init(const char *filename)
{
  assert(is_valid());
  return FLAC__stream_encoder_init_file(
      encoder_, filename, progress_callback_, this);
}

FLAC__StreamEncoderInitStatus File::init(const std::string &filename)
{
  return init(filename.c_str());
}

FLAC__StreamEncoderInitStatus File::init_ogg(FILE *file)
{
  assert(is_valid());
  return FLAC__stream_encoder_init_ogg_FILE(
      encoder_, file, progress_callback_, this);
}

FLAC__StreamEncoderInitStatus File::init_ogg(const char *filename)
{
  assert(is_valid());
  return FLAC__stream_encoder_init_ogg_file(
      encoder_, filename, progress_callback_, this);
}

FLAC__StreamEncoderInitStatus File::init_ogg(const std::string &filename)
{
  return init_ogg(filename.c_str());
}

} // namespace Encoder
} // namespace FLAC
