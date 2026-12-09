/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libFLAC++ metadata classes: thin C++ owners around the libFLAC objects.
 */
#include <FLAC++/metadata.h>
#include <cstdlib>
#include <cstring>

namespace FLAC {
namespace Metadata {

typedef ::FLAC__StreamMetadata Raw;

/* ---------------- Prototype ---------------- */

Prototype::Prototype(const Prototype &o) : object_(::FLAC__metadata_object_clone(o.object_)), is_reference_(false) {}
Prototype::Prototype(const Raw &o) : object_(::FLAC__metadata_object_clone(&o)), is_reference_(false) {}
Prototype::Prototype(const Raw *o) : object_(::FLAC__metadata_object_clone(o)), is_reference_(false) {}
Prototype::Prototype(Raw *o, bool copy) : object_(copy ? ::FLAC__metadata_object_clone(o) : o), is_reference_(false) {}
Prototype::~Prototype() { clear(); }

void Prototype::clear()
{
  if (object_ && !is_reference_) ::FLAC__metadata_object_delete(object_);
  object_ = 0;
}

Prototype &Prototype::assign_object(Raw *o, bool copy)
{
  clear();
  object_ = copy ? ::FLAC__metadata_object_clone(o) : o;
  is_reference_ = false;
  return *this;
}

Prototype &Prototype::operator=(const Prototype &o) { return assign_object(o.object_, true); }
Prototype &Prototype::operator=(const Raw &o) { return assign_object(const_cast<Raw *>(&o), true); }
Prototype &Prototype::operator=(const Raw *o) { return assign_object(const_cast<Raw *>(o), true); }

bool Prototype::get_is_last() const { return object_->is_last != 0; }
::FLAC__MetadataType Prototype::get_type() const { return object_->type; }
uint32_t Prototype::get_length() const { return object_->length; }
void Prototype::set_is_last(bool v) { object_->is_last = v; }

/* ---------------- StreamInfo ---------------- */

StreamInfo::StreamInfo() : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_STREAMINFO), false) {}
StreamInfo::~StreamInfo() {}

#define SI object_->data.stream_info
uint32_t StreamInfo::get_min_blocksize() const { return SI.min_blocksize; }
uint32_t StreamInfo::get_max_blocksize() const { return SI.max_blocksize; }
uint32_t StreamInfo::get_min_framesize() const { return SI.min_framesize; }
uint32_t StreamInfo::get_max_framesize() const { return SI.max_framesize; }
uint32_t StreamInfo::get_sample_rate() const { return SI.sample_rate; }
uint32_t StreamInfo::get_channels() const { return SI.channels; }
uint32_t StreamInfo::get_bits_per_sample() const { return SI.bits_per_sample; }
FLAC__uint64 StreamInfo::get_total_samples() const { return SI.total_samples; }
const FLAC__byte *StreamInfo::get_md5sum() const { return SI.md5sum; }
void StreamInfo::set_min_blocksize(uint32_t v) { SI.min_blocksize = v; }
void StreamInfo::set_max_blocksize(uint32_t v) { SI.max_blocksize = v; }
void StreamInfo::set_min_framesize(uint32_t v) { SI.min_framesize = v; }
void StreamInfo::set_max_framesize(uint32_t v) { SI.max_framesize = v; }
void StreamInfo::set_sample_rate(uint32_t v) { SI.sample_rate = v; }
void StreamInfo::set_channels(uint32_t v) { SI.channels = v; }
void StreamInfo::set_bits_per_sample(uint32_t v) { SI.bits_per_sample = v; }
void StreamInfo::set_total_samples(FLAC__uint64 v) { SI.total_samples = v; }
void StreamInfo::set_md5sum(const FLAC__byte v[16]) { std::memcpy(SI.md5sum, v, 16); }
#undef SI

/* ---------------- Padding ---------------- */

Padding::Padding() : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING), false) {}
Padding::Padding(uint32_t length) : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_PADDING), false)
{
  set_length(length);
}
Padding::~Padding() {}
void Padding::set_length(uint32_t length) { object_->length = length; }

/* ---------------- Application ---------------- */

Application::Application() : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_APPLICATION), false) {}
Application::~Application() {}
const FLAC__byte *Application::get_id() const { return object_->data.application.id; }
const FLAC__byte *Application::get_data() const { return object_->data.application.data; }
void Application::set_id(const FLAC__byte v[4]) { std::memcpy(object_->data.application.id, v, 4); }
bool Application::set_data(const FLAC__byte *data, uint32_t length)
{
  return set_data(const_cast<FLAC__byte *>(data), length, true);
}
bool Application::set_data(FLAC__byte *data, uint32_t length, bool copy)
{
  return ::FLAC__metadata_object_application_set_data(object_, data, length, copy);
}

/* ---------------- SeekTable ---------------- */

SeekTable::SeekTable() : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_SEEKTABLE), false) {}
SeekTable::~SeekTable() {}
uint32_t SeekTable::get_num_points() const { return object_->data.seek_table.num_points; }
::FLAC__StreamMetadata_SeekPoint SeekTable::get_point(uint32_t i) const { return object_->data.seek_table.points[i]; }
bool SeekTable::resize_points(uint32_t n) { return ::FLAC__metadata_object_seektable_resize_points(object_, n); }
void SeekTable::set_point(uint32_t i, const ::FLAC__StreamMetadata_SeekPoint &p) { ::FLAC__metadata_object_seektable_set_point(object_, i, p); }
bool SeekTable::insert_point(uint32_t i, const ::FLAC__StreamMetadata_SeekPoint &p) { return ::FLAC__metadata_object_seektable_insert_point(object_, i, p); }
bool SeekTable::delete_point(uint32_t i) { return ::FLAC__metadata_object_seektable_delete_point(object_, i); }
bool SeekTable::is_legal() const { return ::FLAC__metadata_object_seektable_is_legal(object_); }
bool SeekTable::template_append_placeholders(uint32_t n) { return ::FLAC__metadata_object_seektable_template_append_placeholders(object_, n); }
bool SeekTable::template_append_point(FLAC__uint64 s) { return ::FLAC__metadata_object_seektable_template_append_point(object_, s); }
bool SeekTable::template_append_points(FLAC__uint64 s[], uint32_t n) { return ::FLAC__metadata_object_seektable_template_append_points(object_, s, n); }
bool SeekTable::template_append_spaced_points(uint32_t n, FLAC__uint64 total) { return ::FLAC__metadata_object_seektable_template_append_spaced_points(object_, n, total); }
bool SeekTable::template_append_spaced_points_by_samples(uint32_t samples, FLAC__uint64 total) { return ::FLAC__metadata_object_seektable_template_append_spaced_points_by_samples(object_, samples, total); }
bool SeekTable::template_sort(bool compact) { return ::FLAC__metadata_object_seektable_template_sort(object_, compact); }

/* ---------------- VorbisComment::Entry ---------------- */

static char *copy_bytes(const char *src, uint32_t length)
{
  char *out = static_cast<char *>(std::malloc(length + 1));
  if (out) {
    if (length) std::memcpy(out, src, length);
    out[length] = 0;
  }
  return out;
}

void VorbisComment::Entry::zero()
{
  is_valid_ = true;
  entry_.length = 0;
  entry_.entry = 0;
  field_name_ = field_value_ = 0;
  field_name_length_ = field_value_length_ = 0;
}

void VorbisComment::Entry::clear_entry()
{
  std::free(entry_.entry);
  entry_.entry = 0;
  entry_.length = 0;
}

void VorbisComment::Entry::clear_field_name()
{
  std::free(field_name_);
  field_name_ = 0;
  field_name_length_ = 0;
}

void VorbisComment::Entry::clear_field_value()
{
  std::free(field_value_);
  field_value_ = 0;
  field_value_length_ = 0;
}

void VorbisComment::Entry::clear()
{
  clear_entry();
  clear_field_name();
  clear_field_value();
}

/* Splits the stored "NAME=value" field into its two parts. */
void VorbisComment::Entry::parse_field()
{
  clear_field_name();
  clear_field_value();
  const char *field = reinterpret_cast<const char *>(entry_.entry);
  const char *eq = field ? static_cast<const char *>(std::memchr(field, '=', entry_.length)) : 0;
  if (!eq) {
    is_valid_ = false;
    return;
  }
  field_name_length_ = static_cast<uint32_t>(eq - field);
  field_name_ = copy_bytes(field, field_name_length_);
  field_value_length_ = entry_.length - field_name_length_ - 1;
  field_value_ = copy_bytes(eq + 1, field_value_length_);
  is_valid_ = field_name_ && field_value_;
}

/* Rebuilds the stored field from the separate name and value. */
void VorbisComment::Entry::compose_field()
{
  clear_entry();
  if (!field_name_ || !field_value_) {
    is_valid_ = false;
    return;
  }
  uint32_t length = field_name_length_ + 1 + field_value_length_;
  entry_.entry = static_cast<FLAC__byte *>(std::malloc(length + 1));
  if (!entry_.entry) {
    is_valid_ = false;
    return;
  }
  std::memcpy(entry_.entry, field_name_, field_name_length_);
  entry_.entry[field_name_length_] = '=';
  if (field_value_length_) std::memcpy(entry_.entry + field_name_length_ + 1, field_value_, field_value_length_);
  entry_.entry[length] = 0;
  entry_.length = length;
  is_valid_ = true;
}

void VorbisComment::Entry::construct(const char *field, uint32_t length)
{
  zero();
  set_field(field, length);
}

void VorbisComment::Entry::construct(const char *field) { construct(field, field ? static_cast<uint32_t>(std::strlen(field)) : 0); }

void VorbisComment::Entry::construct(const char *name, const char *value, uint32_t value_length)
{
  zero();
  set_field_name(name);
  set_field_value(value, value_length);
}

void VorbisComment::Entry::construct(const char *name, const char *value)
{
  construct(name, value, value ? static_cast<uint32_t>(std::strlen(value)) : 0);
}

VorbisComment::Entry::Entry() { zero(); }
VorbisComment::Entry::Entry(const char *field, uint32_t length) { construct(field, length); }
VorbisComment::Entry::Entry(const char *field) { construct(field); }
VorbisComment::Entry::Entry(const char *name, const char *value, uint32_t length) { construct(name, value, length); }
VorbisComment::Entry::Entry(const char *name, const char *value) { construct(name, value); }

VorbisComment::Entry::Entry(const Entry &o)
{
  zero();
  if (o.entry_.entry) construct(reinterpret_cast<const char *>(o.entry_.entry), o.entry_.length);
  is_valid_ = o.is_valid_;
}

VorbisComment::Entry &VorbisComment::Entry::operator=(const Entry &o)
{
  if (this != &o) {
    clear();
    zero();
    if (o.entry_.entry) construct(reinterpret_cast<const char *>(o.entry_.entry), o.entry_.length);
    is_valid_ = o.is_valid_;
  }
  return *this;
}

VorbisComment::Entry::~Entry() { clear(); }

bool VorbisComment::Entry::is_valid() const { return is_valid_; }
uint32_t VorbisComment::Entry::get_field_length() const { return entry_.length; }
uint32_t VorbisComment::Entry::get_field_name_length() const { return field_name_length_; }
uint32_t VorbisComment::Entry::get_field_value_length() const { return field_value_length_; }
::FLAC__StreamMetadata_VorbisComment_Entry VorbisComment::Entry::get_entry() const { return entry_; }
const char *VorbisComment::Entry::get_field() const { return reinterpret_cast<const char *>(entry_.entry); }
const char *VorbisComment::Entry::get_field_name() const { return field_name_; }
const char *VorbisComment::Entry::get_field_value() const { return field_value_; }

bool VorbisComment::Entry::set_field(const char *field, uint32_t length)
{
  if (!field || !::FLAC__format_vorbiscomment_entry_is_legal(reinterpret_cast<const FLAC__byte *>(field), length)) {
    is_valid_ = false;
    return false;
  }
  clear_entry();
  entry_.entry = reinterpret_cast<FLAC__byte *>(copy_bytes(field, length));
  if (!entry_.entry) {
    is_valid_ = false;
    return false;
  }
  entry_.length = length;
  parse_field();
  return is_valid_;
}

bool VorbisComment::Entry::set_field(const char *field) { return set_field(field, field ? static_cast<uint32_t>(std::strlen(field)) : 0); }

bool VorbisComment::Entry::set_field_name(const char *name)
{
  if (!name || !::FLAC__format_vorbiscomment_entry_name_is_legal(name)) {
    is_valid_ = false;
    return false;
  }
  clear_field_name();
  field_name_length_ = static_cast<uint32_t>(std::strlen(name));
  field_name_ = copy_bytes(name, field_name_length_);
  if (field_value_) compose_field();
  else is_valid_ = field_name_ != 0;
  return field_name_ != 0;
}

bool VorbisComment::Entry::set_field_value(const char *value, uint32_t length)
{
  if (!value || !::FLAC__format_vorbiscomment_entry_value_is_legal(reinterpret_cast<const FLAC__byte *>(value), length)) {
    is_valid_ = false;
    return false;
  }
  clear_field_value();
  field_value_length_ = length;
  field_value_ = copy_bytes(value, length);
  if (field_name_) compose_field();
  return field_value_ != 0;
}

bool VorbisComment::Entry::set_field_value(const char *value) { return set_field_value(value, value ? static_cast<uint32_t>(std::strlen(value)) : 0); }

/* ---------------- VorbisComment ---------------- */

VorbisComment::VorbisComment() : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT), false) {}
VorbisComment::~VorbisComment() {}

uint32_t VorbisComment::get_num_comments() const { return object_->data.vorbis_comment.num_comments; }
const FLAC__byte *VorbisComment::get_vendor_string() const { return object_->data.vorbis_comment.vendor_string.entry; }

VorbisComment::Entry VorbisComment::get_comment(uint32_t index) const
{
  if (index >= get_num_comments()) {
    Entry invalid;
    invalid.set_field(0, 0);
    return invalid;
  }
  const ::FLAC__StreamMetadata_VorbisComment_Entry &e = object_->data.vorbis_comment.comments[index];
  return Entry(reinterpret_cast<const char *>(e.entry), e.length);
}

bool VorbisComment::set_vendor_string(const FLAC__byte *string)
{
  ::FLAC__StreamMetadata_VorbisComment_Entry e;
  e.entry = const_cast<FLAC__byte *>(string);
  e.length = string ? static_cast<uint32_t>(std::strlen(reinterpret_cast<const char *>(string))) : 0;
  return ::FLAC__metadata_object_vorbiscomment_set_vendor_string(object_, e, true);
}

bool VorbisComment::resize_comments(uint32_t n) { return ::FLAC__metadata_object_vorbiscomment_resize_comments(object_, n); }
bool VorbisComment::set_comment(uint32_t i, const Entry &e) { return ::FLAC__metadata_object_vorbiscomment_set_comment(object_, i, e.get_entry(), true); }
bool VorbisComment::insert_comment(uint32_t i, const Entry &e) { return ::FLAC__metadata_object_vorbiscomment_insert_comment(object_, i, e.get_entry(), true); }
bool VorbisComment::append_comment(const Entry &e) { return ::FLAC__metadata_object_vorbiscomment_append_comment(object_, e.get_entry(), true); }
bool VorbisComment::replace_comment(const Entry &e, bool all) { return ::FLAC__metadata_object_vorbiscomment_replace_comment(object_, e.get_entry(), all, true); }
bool VorbisComment::delete_comment(uint32_t i) { return ::FLAC__metadata_object_vorbiscomment_delete_comment(object_, i); }
int VorbisComment::find_entry_from(uint32_t offset, const char *name) { return ::FLAC__metadata_object_vorbiscomment_find_entry_from(object_, offset, name); }
int VorbisComment::remove_entry_matching(const char *name) { return ::FLAC__metadata_object_vorbiscomment_remove_entry_matching(object_, name); }
int VorbisComment::remove_entries_matching(const char *name) { return ::FLAC__metadata_object_vorbiscomment_remove_entries_matching(object_, name); }

/* ---------------- CueSheet::Track ---------------- */

CueSheet::Track::Track() : object_(::FLAC__metadata_object_cuesheet_track_new()) {}
CueSheet::Track::Track(const ::FLAC__StreamMetadata_CueSheet_Track *t) : object_(::FLAC__metadata_object_cuesheet_track_clone(t)) {}
CueSheet::Track::Track(const Track &t) : object_(::FLAC__metadata_object_cuesheet_track_clone(t.object_)) {}

CueSheet::Track &CueSheet::Track::operator=(const Track &t)
{
  if (this != &t) {
    ::FLAC__metadata_object_cuesheet_track_delete(object_);
    object_ = ::FLAC__metadata_object_cuesheet_track_clone(t.object_);
  }
  return *this;
}

CueSheet::Track::~Track() { ::FLAC__metadata_object_cuesheet_track_delete(object_); }
bool CueSheet::Track::is_valid() const { return object_ != 0; }
::FLAC__StreamMetadata_CueSheet_Index CueSheet::Track::get_index(uint32_t i) const { return object_->indices[i]; }
void CueSheet::Track::set_isrc(const char v[12]) { std::memcpy(object_->isrc, v, 12); }
void CueSheet::Track::set_type(uint32_t v) { object_->type = v; }
void CueSheet::Track::set_index(uint32_t i, const ::FLAC__StreamMetadata_CueSheet_Index &index) { object_->indices[i] = index; }

/* ---------------- CueSheet ---------------- */

#define CS object_->data.cue_sheet
CueSheet::CueSheet() : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_CUESHEET), false) {}
CueSheet::~CueSheet() {}
const char *CueSheet::get_media_catalog_number() const { return CS.media_catalog_number; }
FLAC__uint64 CueSheet::get_lead_in() const { return CS.lead_in; }
bool CueSheet::get_is_cd() const { return CS.is_cd != 0; }
uint32_t CueSheet::get_num_tracks() const { return CS.num_tracks; }
CueSheet::Track CueSheet::get_track(uint32_t i) const { return Track(&CS.tracks[i]); }
void CueSheet::set_media_catalog_number(const char v[128]) { std::memcpy(CS.media_catalog_number, v, 128); }
void CueSheet::set_lead_in(FLAC__uint64 v) { CS.lead_in = v; }
void CueSheet::set_is_cd(bool v) { CS.is_cd = v; }
void CueSheet::set_index(uint32_t track, uint32_t index, const ::FLAC__StreamMetadata_CueSheet_Index &v) { CS.tracks[track].indices[index] = v; }
bool CueSheet::resize_indices(uint32_t track, uint32_t n) { return ::FLAC__metadata_object_cuesheet_track_resize_indices(object_, track, n); }
bool CueSheet::insert_index(uint32_t track, uint32_t index, const ::FLAC__StreamMetadata_CueSheet_Index &v) { return ::FLAC__metadata_object_cuesheet_track_insert_index(object_, track, index, v); }
bool CueSheet::insert_blank_index(uint32_t track, uint32_t index) { return ::FLAC__metadata_object_cuesheet_track_insert_blank_index(object_, track, index); }
bool CueSheet::delete_index(uint32_t track, uint32_t index) { return ::FLAC__metadata_object_cuesheet_track_delete_index(object_, track, index); }
bool CueSheet::resize_tracks(uint32_t n) { return ::FLAC__metadata_object_cuesheet_resize_tracks(object_, n); }
bool CueSheet::set_track(uint32_t i, const Track &t) { return ::FLAC__metadata_object_cuesheet_set_track(object_, i, const_cast< ::FLAC__StreamMetadata_CueSheet_Track *>(t.get_track()), true); }
bool CueSheet::insert_track(uint32_t i, const Track &t) { return ::FLAC__metadata_object_cuesheet_insert_track(object_, i, const_cast< ::FLAC__StreamMetadata_CueSheet_Track *>(t.get_track()), true); }
bool CueSheet::insert_blank_track(uint32_t i) { return ::FLAC__metadata_object_cuesheet_insert_blank_track(object_, i); }
bool CueSheet::delete_track(uint32_t i) { return ::FLAC__metadata_object_cuesheet_delete_track(object_, i); }
bool CueSheet::is_legal(bool cd, const char **violation) const { return ::FLAC__metadata_object_cuesheet_is_legal(object_, cd, violation); }
FLAC__uint32 CueSheet::calculate_cddb_id() const { return ::FLAC__metadata_object_cuesheet_calculate_cddb_id(object_); }
#undef CS

/* ---------------- Picture ---------------- */

#define PIC object_->data.picture
Picture::Picture() : Prototype(::FLAC__metadata_object_new(FLAC__METADATA_TYPE_PICTURE), false) {}
Picture::~Picture() {}
::FLAC__StreamMetadata_Picture_Type Picture::get_type() const { return PIC.type; }
const char *Picture::get_mime_type() const { return PIC.mime_type; }
const FLAC__byte *Picture::get_description() const { return PIC.description; }
FLAC__uint32 Picture::get_width() const { return PIC.width; }
FLAC__uint32 Picture::get_height() const { return PIC.height; }
FLAC__uint32 Picture::get_depth() const { return PIC.depth; }
FLAC__uint32 Picture::get_colors() const { return PIC.colors; }
FLAC__uint32 Picture::get_data_length() const { return PIC.data_length; }
const FLAC__byte *Picture::get_data() const { return PIC.data; }
void Picture::set_type(::FLAC__StreamMetadata_Picture_Type v) { PIC.type = v; }
bool Picture::set_mime_type(const char *s) { return ::FLAC__metadata_object_picture_set_mime_type(object_, const_cast<char *>(s), true); }
bool Picture::set_description(const FLAC__byte *s) { return ::FLAC__metadata_object_picture_set_description(object_, const_cast<FLAC__byte *>(s), true); }
void Picture::set_width(FLAC__uint32 v) const { PIC.width = v; }
void Picture::set_height(FLAC__uint32 v) const { PIC.height = v; }
void Picture::set_depth(FLAC__uint32 v) const { PIC.depth = v; }
void Picture::set_colors(FLAC__uint32 v) const { PIC.colors = v; }
bool Picture::set_data(const FLAC__byte *data, FLAC__uint32 length) { return ::FLAC__metadata_object_picture_set_data(object_, const_cast<FLAC__byte *>(data), length, true); }
bool Picture::is_legal(const char **violation) { return ::FLAC__metadata_object_picture_is_legal(object_, violation); }
#undef PIC

/* ---------------- Unknown ---------------- */

Unknown::Unknown() : Prototype(::FLAC__metadata_object_new(static_cast< ::FLAC__MetadataType>(FLAC__MAX_METADATA_TYPE_CODE)), false) {}
Unknown::~Unknown() {}
const FLAC__byte *Unknown::get_data() const { return object_->data.unknown.data; }

bool Unknown::set_data(const FLAC__byte *data, uint32_t length)
{
  return set_data(const_cast<FLAC__byte *>(data), length, true);
}

bool Unknown::set_data(FLAC__byte *data, uint32_t length, bool copy)
{
  if (!data && length) return false;
  FLAC__byte *owned = data;
  if (copy) {
    owned = static_cast<FLAC__byte *>(std::malloc(length ? length : 1));
    if (!owned) return false;
    if (length) std::memcpy(owned, data, length);
  }
  std::free(object_->data.unknown.data);
  object_->data.unknown.data = length ? owned : 0;
  if (!length && copy) std::free(owned);
  object_->length = length;
  return true;
}

/* ---------------- factories ---------------- */

namespace local {
Prototype *construct_block(Raw *object)
{
  if (!object) return 0;
  switch (object->type) {
    case FLAC__METADATA_TYPE_STREAMINFO: return new StreamInfo(object, false);
    case FLAC__METADATA_TYPE_PADDING: return new Padding(object, false);
    case FLAC__METADATA_TYPE_APPLICATION: return new Application(object, false);
    case FLAC__METADATA_TYPE_SEEKTABLE: return new SeekTable(object, false);
    case FLAC__METADATA_TYPE_VORBIS_COMMENT: return new VorbisComment(object, false);
    case FLAC__METADATA_TYPE_CUESHEET: return new CueSheet(object, false);
    case FLAC__METADATA_TYPE_PICTURE: return new Picture(object, false);
    default: return new Unknown(object, false);
  }
}
}

Prototype *clone(const Prototype *object)
{
  if (!object) return 0;
  switch (object->get_type()) {
    case FLAC__METADATA_TYPE_STREAMINFO: return new StreamInfo(*static_cast<const StreamInfo *>(object));
    case FLAC__METADATA_TYPE_PADDING: return new Padding(*static_cast<const Padding *>(object));
    case FLAC__METADATA_TYPE_APPLICATION: return new Application(*static_cast<const Application *>(object));
    case FLAC__METADATA_TYPE_SEEKTABLE: return new SeekTable(*static_cast<const SeekTable *>(object));
    case FLAC__METADATA_TYPE_VORBIS_COMMENT: return new VorbisComment(*static_cast<const VorbisComment *>(object));
    case FLAC__METADATA_TYPE_CUESHEET: return new CueSheet(*static_cast<const CueSheet *>(object));
    case FLAC__METADATA_TYPE_PICTURE: return new Picture(*static_cast<const Picture *>(object));
    default: return new Unknown(*static_cast<const Unknown *>(object));
  }
}

/* ---------------- level 0 ---------------- */

bool get_streaminfo(const char *filename, StreamInfo &streaminfo)
{
  Raw raw;
  if (!::FLAC__metadata_get_streaminfo(filename, &raw)) return false;
  streaminfo = raw;
  return true;
}

template <class T, class Fn>
static bool level0(const char *filename, T *&out, Fn fn)
{
  Raw *raw = 0;
  out = 0;
  if (!fn(filename, &raw) || !raw) return false;
  out = new T(raw, false);
  return true;
}

template <class T, class Fn>
static bool level0_ref(const char *filename, T &out, Fn fn)
{
  Raw *raw = 0;
  if (!fn(filename, &raw) || !raw) return false;
  out.assign(raw, false);
  return true;
}

static bool tags_fn(const char *f, Raw **o) { return ::FLAC__metadata_get_tags(f, o); }
static bool cue_fn(const char *f, Raw **o) { return ::FLAC__metadata_get_cuesheet(f, o); }

bool get_tags(const char *filename, VorbisComment *&tags) { return level0(filename, tags, tags_fn); }
bool get_tags(const char *filename, VorbisComment &tags) { return level0_ref(filename, tags, tags_fn); }
bool get_cuesheet(const char *filename, CueSheet *&cuesheet) { return level0(filename, cuesheet, cue_fn); }
bool get_cuesheet(const char *filename, CueSheet &cuesheet) { return level0_ref(filename, cuesheet, cue_fn); }

bool get_picture(const char *filename, Picture *&picture, ::FLAC__StreamMetadata_Picture_Type type, const char *mime,
                 const FLAC__byte *description, uint32_t w, uint32_t h, uint32_t d, uint32_t c)
{
  Raw *raw = 0;
  picture = 0;
  if (!::FLAC__metadata_get_picture(filename, &raw, type, mime, description, w, h, d, c) || !raw) return false;
  picture = new Picture(raw, false);
  return true;
}

bool get_picture(const char *filename, Picture &picture, ::FLAC__StreamMetadata_Picture_Type type, const char *mime,
                 const FLAC__byte *description, uint32_t w, uint32_t h, uint32_t d, uint32_t c)
{
  Raw *raw = 0;
  if (!::FLAC__metadata_get_picture(filename, &raw, type, mime, description, w, h, d, c) || !raw) return false;
  picture.assign(raw, false);
  return true;
}

/* ---------------- level 1 ---------------- */

SimpleIterator::SimpleIterator() : iterator_(::FLAC__metadata_simple_iterator_new()) {}
SimpleIterator::~SimpleIterator() { clear(); }

void SimpleIterator::clear()
{
  if (iterator_) ::FLAC__metadata_simple_iterator_delete(iterator_);
  iterator_ = 0;
}

bool SimpleIterator::is_valid() const { return iterator_ != 0; }
bool SimpleIterator::init(const char *f, bool ro, bool preserve) { return ::FLAC__metadata_simple_iterator_init(iterator_, f, ro, preserve); }
SimpleIterator::Status SimpleIterator::status() { return Status(::FLAC__metadata_simple_iterator_status(iterator_)); }
bool SimpleIterator::is_writable() const { return ::FLAC__metadata_simple_iterator_is_writable(iterator_); }
bool SimpleIterator::next() { return ::FLAC__metadata_simple_iterator_next(iterator_); }
bool SimpleIterator::prev() { return ::FLAC__metadata_simple_iterator_prev(iterator_); }
bool SimpleIterator::is_last() const { return ::FLAC__metadata_simple_iterator_is_last(iterator_); }
off_t SimpleIterator::get_block_offset() const { return ::FLAC__metadata_simple_iterator_get_block_offset(iterator_); }
::FLAC__MetadataType SimpleIterator::get_block_type() const { return ::FLAC__metadata_simple_iterator_get_block_type(iterator_); }
uint32_t SimpleIterator::get_block_length() const { return ::FLAC__metadata_simple_iterator_get_block_length(iterator_); }
bool SimpleIterator::get_application_id(FLAC__byte *id) { return ::FLAC__metadata_simple_iterator_get_application_id(iterator_, id); }
Prototype *SimpleIterator::get_block() { return local::construct_block(::FLAC__metadata_simple_iterator_get_block(iterator_)); }
bool SimpleIterator::set_block(Prototype *b, bool pad) { return b && ::FLAC__metadata_simple_iterator_set_block(iterator_, b->object_, pad); }
bool SimpleIterator::insert_block_after(Prototype *b, bool pad) { return b && ::FLAC__metadata_simple_iterator_insert_block_after(iterator_, b->object_, pad); }
bool SimpleIterator::delete_block(bool pad) { return ::FLAC__metadata_simple_iterator_delete_block(iterator_, pad); }

/* ---------------- level 2 ---------------- */

Chain::Chain() : chain_(::FLAC__metadata_chain_new()) {}
Chain::~Chain() { clear(); }

void Chain::clear()
{
  if (chain_) ::FLAC__metadata_chain_delete(chain_);
  chain_ = 0;
}

bool Chain::is_valid() const { return chain_ != 0; }
Chain::Status Chain::status() { return Status(::FLAC__metadata_chain_status(chain_)); }

bool Chain::read(const char *filename, bool is_ogg)
{
  return is_ogg ? ::FLAC__metadata_chain_read_ogg(chain_, filename) : ::FLAC__metadata_chain_read(chain_, filename);
}

bool Chain::read(FLAC__IOHandle handle, FLAC__IOCallbacks callbacks, bool is_ogg)
{
  return is_ogg ? ::FLAC__metadata_chain_read_ogg_with_callbacks(chain_, handle, callbacks)
                : ::FLAC__metadata_chain_read_with_callbacks(chain_, handle, callbacks);
}

bool Chain::check_if_tempfile_needed(bool pad) { return ::FLAC__metadata_chain_check_if_tempfile_needed(chain_, pad); }
bool Chain::write(bool pad, bool preserve) { return ::FLAC__metadata_chain_write(chain_, pad, preserve); }
bool Chain::write(const char *filename, bool pad) { return ::FLAC__metadata_chain_write_new_file(chain_, filename, pad); }
bool Chain::write(bool pad, ::FLAC__IOHandle h, ::FLAC__IOCallbacks cb) { return ::FLAC__metadata_chain_write_with_callbacks(chain_, pad, h, cb); }
bool Chain::write(bool pad, ::FLAC__IOHandle h, ::FLAC__IOCallbacks cb, ::FLAC__IOHandle th, ::FLAC__IOCallbacks tcb)
{
  return ::FLAC__metadata_chain_write_with_callbacks_and_tempfile(chain_, pad, h, cb, th, tcb);
}
void Chain::merge_padding() { ::FLAC__metadata_chain_merge_padding(chain_); }
void Chain::sort_padding() { ::FLAC__metadata_chain_sort_padding(chain_); }

Iterator::Iterator() : iterator_(::FLAC__metadata_iterator_new()) {}
Iterator::~Iterator() { clear(); }

void Iterator::clear()
{
  if (iterator_) ::FLAC__metadata_iterator_delete(iterator_);
  iterator_ = 0;
}

bool Iterator::is_valid() const { return iterator_ != 0; }
void Iterator::init(Chain &chain) { ::FLAC__metadata_iterator_init(iterator_, chain.chain_); }
bool Iterator::next() { return ::FLAC__metadata_iterator_next(iterator_); }
bool Iterator::prev() { return ::FLAC__metadata_iterator_prev(iterator_); }
::FLAC__MetadataType Iterator::get_block_type() const { return ::FLAC__metadata_iterator_get_block_type(iterator_); }

/* Blocks inside a chain stay owned by the chain, so the wrapper is a reference. */
Prototype *Iterator::get_block()
{
  Prototype *block = local::construct_block(::FLAC__metadata_iterator_get_block(iterator_));
  if (block) block->set_reference(true);
  return block;
}

bool Iterator::set_block(Prototype *block)
{
  if (!block || !::FLAC__metadata_iterator_set_block(iterator_, block->object_)) return false;
  block->set_reference(true);
  return true;
}

bool Iterator::delete_block(bool replace) { return ::FLAC__metadata_iterator_delete_block(iterator_, replace); }

bool Iterator::insert_block_before(Prototype *block)
{
  if (!block || !::FLAC__metadata_iterator_insert_block_before(iterator_, block->object_)) return false;
  block->set_reference(true);
  return true;
}

bool Iterator::insert_block_after(Prototype *block)
{
  if (!block || !::FLAC__metadata_iterator_insert_block_after(iterator_, block->object_)) return false;
  block->set_reference(true);
  return true;
}

}  // namespace Metadata
}  // namespace FLAC
