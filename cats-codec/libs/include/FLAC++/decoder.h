/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libFLAC / libFLAC++ compatible declarations: FLAC++/decoder.h
 * Only the interface (types, constants, prototypes) is declared here.
 */

#ifndef FLACPP__DECODER_H
#define FLACPP__DECODER_H

#include "export.h"

#include <string>
#include "FLAC/stream_decoder.h"

namespace FLAC {
	namespace Decoder {

		class FLACPP_API Stream {
		public:

			class FLACPP_API State {
			public:
				inline State(::FLAC__StreamDecoderState state): state_(state) { }
				inline operator ::FLAC__StreamDecoderState() const { return state_; }
				inline const char *as_cstring() const { return ::FLAC__StreamDecoderStateString[state_]; }
				inline const char *resolved_as_cstring(const Stream &decoder) const { return ::FLAC__stream_decoder_get_resolved_state_string(decoder.decoder_); }
			protected:
				::FLAC__StreamDecoderState state_;
			};

			Stream();
			virtual ~Stream();

			virtual bool is_valid() const;
			inline operator bool() const { return is_valid(); }

			virtual bool set_ogg_serial_number(long value);
			virtual bool set_decode_chained_stream(bool value);
			virtual bool set_md5_checking(bool value);
			virtual bool set_metadata_respond(::FLAC__MetadataType type);
			virtual bool set_metadata_respond_application(const FLAC__byte id[4]);
			virtual bool set_metadata_respond_all();
			virtual bool set_metadata_ignore(::FLAC__MetadataType type);
			virtual bool set_metadata_ignore_application(const FLAC__byte id[4]);
			virtual bool set_metadata_ignore_all();

			State get_state() const;
			virtual bool get_decode_chained_stream() const;
			virtual bool get_md5_checking() const;
			virtual FLAC__uint64 get_total_samples() const;
			virtual FLAC__uint64 find_total_samples();
			virtual uint32_t get_channels() const;
			virtual ::FLAC__ChannelAssignment get_channel_assignment() const;
			virtual uint32_t get_bits_per_sample() const;
			virtual uint32_t get_sample_rate() const;
			virtual uint32_t get_blocksize() const;
			virtual bool get_decode_position(FLAC__uint64 *position) const;
			virtual int32_t get_link_lengths(FLAC__uint64 **link_lengths);

			virtual ::FLAC__StreamDecoderInitStatus init();
			virtual ::FLAC__StreamDecoderInitStatus init_ogg();

			virtual bool finish();
			virtual bool finish_link();

			virtual bool flush();
			virtual bool reset();

			virtual bool process_single();
			virtual bool process_until_end_of_metadata();
			virtual bool process_until_end_of_link();
			virtual bool process_until_end_of_stream();
			virtual bool skip_single_frame();
			virtual bool skip_single_link();

			virtual bool seek_absolute(FLAC__uint64 sample);
		protected:

			virtual ::FLAC__StreamDecoderReadStatus read_callback(FLAC__byte buffer[], size_t *bytes) = 0;

			virtual ::FLAC__StreamDecoderSeekStatus seek_callback(FLAC__uint64 absolute_byte_offset);

			virtual ::FLAC__StreamDecoderTellStatus tell_callback(FLAC__uint64 *absolute_byte_offset);

			virtual ::FLAC__StreamDecoderLengthStatus length_callback(FLAC__uint64 *stream_length);

			virtual bool eof_callback();

			virtual ::FLAC__StreamDecoderWriteStatus write_callback(const ::FLAC__Frame *frame, const FLAC__int32 * const buffer[]) = 0;

			virtual void metadata_callback(const ::FLAC__StreamMetadata *metadata);

			virtual void error_callback(::FLAC__StreamDecoderErrorStatus status) = 0;

#if (defined __BORLANDC__) || (defined __GNUG__ && (__GNUG__ < 2 || (__GNUG__ == 2 && __GNUC_MINOR__ < 96))) || (defined __SUNPRO_CC)

			friend State;
#endif
			::FLAC__StreamDecoder *decoder_;

			static ::FLAC__StreamDecoderReadStatus read_callback_(const ::FLAC__StreamDecoder *decoder, FLAC__byte buffer[], size_t *bytes, void *client_data);
			static ::FLAC__StreamDecoderSeekStatus seek_callback_(const ::FLAC__StreamDecoder *decoder, FLAC__uint64 absolute_byte_offset, void *client_data);
			static ::FLAC__StreamDecoderTellStatus tell_callback_(const ::FLAC__StreamDecoder *decoder, FLAC__uint64 *absolute_byte_offset, void *client_data);
			static ::FLAC__StreamDecoderLengthStatus length_callback_(const ::FLAC__StreamDecoder *decoder, FLAC__uint64 *stream_length, void *client_data);
			static FLAC__bool eof_callback_(const ::FLAC__StreamDecoder *decoder, void *client_data);
			static ::FLAC__StreamDecoderWriteStatus write_callback_(const ::FLAC__StreamDecoder *decoder, const ::FLAC__Frame *frame, const FLAC__int32 * const buffer[], void *client_data);
			static void metadata_callback_(const ::FLAC__StreamDecoder *decoder, const ::FLAC__StreamMetadata *metadata, void *client_data);
			static void error_callback_(const ::FLAC__StreamDecoder *decoder, ::FLAC__StreamDecoderErrorStatus status, void *client_data);
		private:

			Stream(const Stream &);
			void operator=(const Stream &);
		};

		class FLACPP_API File: public Stream {
		public:
			File();
			virtual ~File();

			using Stream::init;
			virtual ::FLAC__StreamDecoderInitStatus init(FILE *file);
			virtual ::FLAC__StreamDecoderInitStatus init(const char *filename);
			virtual ::FLAC__StreamDecoderInitStatus init(const std::string &filename);
			using Stream::init_ogg;
			virtual ::FLAC__StreamDecoderInitStatus init_ogg(FILE *file);
			virtual ::FLAC__StreamDecoderInitStatus init_ogg(const char *filename);
			virtual ::FLAC__StreamDecoderInitStatus init_ogg(const std::string &filename);
		protected:

			virtual ::FLAC__StreamDecoderReadStatus read_callback(FLAC__byte buffer[], size_t *bytes);
		private:

			File(const File &);
			void operator=(const File &);
		};

	}
}

#endif
