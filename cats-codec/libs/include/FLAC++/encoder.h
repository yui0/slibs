/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libFLAC / libFLAC++ compatible declarations: FLAC++/encoder.h
 * Only the interface (types, constants, prototypes) is declared here.
 */

#ifndef FLACPP__ENCODER_H
#define FLACPP__ENCODER_H

#include "export.h"

#include "FLAC/stream_encoder.h"
#include "decoder.h"
#include "metadata.h"

namespace FLAC {
	namespace Encoder {

		class FLACPP_API Stream {
		public:

			class FLACPP_API State {
			public:
				inline State(::FLAC__StreamEncoderState state): state_(state) { }
				inline operator ::FLAC__StreamEncoderState() const { return state_; }
				inline const char *as_cstring() const { return ::FLAC__StreamEncoderStateString[state_]; }
				inline const char *resolved_as_cstring(const Stream &encoder) const { return ::FLAC__stream_encoder_get_resolved_state_string(encoder.encoder_); }
			protected:
				::FLAC__StreamEncoderState state_;
			};

			Stream();
			virtual ~Stream();

			virtual bool is_valid() const;
			inline operator bool() const { return is_valid(); }

			virtual bool set_ogg_serial_number(long value);
			virtual bool set_verify(bool value);
			virtual bool set_streamable_subset(bool value);
			virtual bool set_channels(uint32_t value);
			virtual bool set_bits_per_sample(uint32_t value);
			virtual bool set_sample_rate(uint32_t value);
			virtual bool set_compression_level(uint32_t value);
			virtual bool set_blocksize(uint32_t value);
			virtual bool set_do_mid_side_stereo(bool value);
			virtual bool set_loose_mid_side_stereo(bool value);
			virtual bool set_apodization(const char *specification);
			virtual bool set_max_lpc_order(uint32_t value);
			virtual bool set_qlp_coeff_precision(uint32_t value);
			virtual bool set_do_qlp_coeff_prec_search(bool value);
			virtual bool set_do_escape_coding(bool value);
			virtual bool set_do_exhaustive_model_search(bool value);
			virtual bool set_min_residual_partition_order(uint32_t value);
			virtual bool set_max_residual_partition_order(uint32_t value);
			virtual bool set_rice_parameter_search_dist(uint32_t value);
			virtual bool set_total_samples_estimate(FLAC__uint64 value);
			virtual bool set_metadata(::FLAC__StreamMetadata **metadata, uint32_t num_blocks);
			virtual bool set_metadata(FLAC::Metadata::Prototype **metadata, uint32_t num_blocks);
			virtual bool set_limit_min_bitrate(bool value);
			virtual uint32_t set_num_threads(uint32_t value);

			State get_state() const;
			virtual Decoder::Stream::State get_verify_decoder_state() const;
			virtual void get_verify_decoder_error_stats(FLAC__uint64 *absolute_sample, uint32_t *frame_number, uint32_t *channel, uint32_t *sample, FLAC__int32 *expected, FLAC__int32 *got);
			virtual bool     get_verify() const;
			virtual bool     get_streamable_subset() const;
			virtual bool     get_do_mid_side_stereo() const;
			virtual bool     get_loose_mid_side_stereo() const;
			virtual uint32_t get_channels() const;
			virtual uint32_t get_bits_per_sample() const;
			virtual uint32_t get_sample_rate() const;
			virtual uint32_t get_blocksize() const;
			virtual uint32_t get_max_lpc_order() const;
			virtual uint32_t get_qlp_coeff_precision() const;
			virtual bool     get_do_qlp_coeff_prec_search() const;
			virtual bool     get_do_escape_coding() const;
			virtual bool     get_do_exhaustive_model_search() const;
			virtual uint32_t get_min_residual_partition_order() const;
			virtual uint32_t get_max_residual_partition_order() const;
			virtual uint32_t get_rice_parameter_search_dist() const;
			virtual FLAC__uint64 get_total_samples_estimate() const;
			virtual bool     get_limit_min_bitrate() const;
			virtual uint32_t get_num_threads() const;

			virtual ::FLAC__StreamEncoderInitStatus init();
			virtual ::FLAC__StreamEncoderInitStatus init_ogg();

			virtual bool finish();

			virtual bool process(const FLAC__int32 * const buffer[], uint32_t samples);
			virtual bool process_interleaved(const FLAC__int32 buffer[], uint32_t samples);
		protected:

			virtual ::FLAC__StreamEncoderReadStatus read_callback(FLAC__byte buffer[], size_t *bytes);

			virtual ::FLAC__StreamEncoderWriteStatus write_callback(const FLAC__byte buffer[], size_t bytes, uint32_t samples, uint32_t current_frame) = 0;

			virtual ::FLAC__StreamEncoderSeekStatus seek_callback(FLAC__uint64 absolute_byte_offset);

			virtual ::FLAC__StreamEncoderTellStatus tell_callback(FLAC__uint64 *absolute_byte_offset);

			virtual void metadata_callback(const ::FLAC__StreamMetadata *metadata);

#if (defined __BORLANDC__) || (defined __GNUG__ && (__GNUG__ < 2 || (__GNUG__ == 2 && __GNUC_MINOR__ < 96))) || (defined __SUNPRO_CC)

			friend State;
#endif
			::FLAC__StreamEncoder *encoder_;

			static ::FLAC__StreamEncoderReadStatus read_callback_(const ::FLAC__StreamEncoder *encoder, FLAC__byte buffer[], size_t *bytes, void *client_data);
			static ::FLAC__StreamEncoderWriteStatus write_callback_(const ::FLAC__StreamEncoder *encoder, const FLAC__byte buffer[], size_t bytes, uint32_t samples, uint32_t current_frame, void *client_data);
			static ::FLAC__StreamEncoderSeekStatus seek_callback_(const FLAC__StreamEncoder *encoder, FLAC__uint64 absolute_byte_offset, void *client_data);
			static ::FLAC__StreamEncoderTellStatus tell_callback_(const FLAC__StreamEncoder *encoder, FLAC__uint64 *absolute_byte_offset, void *client_data);
			static void metadata_callback_(const ::FLAC__StreamEncoder *encoder, const ::FLAC__StreamMetadata *metadata, void *client_data);
		private:

			Stream(const Stream &);
			void operator=(const Stream &);
		};

		class FLACPP_API File: public Stream {
		public:
			File();
			virtual ~File();

			using Stream::init;
			virtual ::FLAC__StreamEncoderInitStatus init(FILE *file);
			virtual ::FLAC__StreamEncoderInitStatus init(const char *filename);
			virtual ::FLAC__StreamEncoderInitStatus init(const std::string &filename);
			using Stream::init_ogg;
			virtual ::FLAC__StreamEncoderInitStatus init_ogg(FILE *file);
			virtual ::FLAC__StreamEncoderInitStatus init_ogg(const char *filename);
			virtual ::FLAC__StreamEncoderInitStatus init_ogg(const std::string &filename);
		protected:

			virtual void progress_callback(FLAC__uint64 bytes_written, FLAC__uint64 samples_written, uint32_t frames_written, uint32_t total_frames_estimate);

			virtual ::FLAC__StreamEncoderWriteStatus write_callback(const FLAC__byte buffer[], size_t bytes, uint32_t samples, uint32_t current_frame);
		private:
			static void progress_callback_(const ::FLAC__StreamEncoder *encoder, FLAC__uint64 bytes_written, FLAC__uint64 samples_written, uint32_t frames_written, uint32_t total_frames_estimate, void *client_data);

			File(const Stream &);
			void operator=(const Stream &);
		};

	}
}

#endif
