/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <cats_mpeg_audio.h>
#include <lame/lame.h>
#include <limits.h>
#include <strings.h>

enum { MAX_TAG_BYTES = 2048, SEEK_POINTS = 256, DECODER_DELAY = 529,
       ENCODER_DELAY = 1057 - DECODER_DELAY };
enum { TITLE, ARTIST, ALBUM, YEAR, COMMENT, TRACK, GENRE, TEXT_FIELDS };

struct lame_global_struct {
  cats_mpeg_audio_mp3_stream_v1641 stream;
  double pcm[CATS_MP3_STREAM_PCM_V1641];
  unsigned buffered, started, flushed, music_crc, varying, first_kbps;
  unsigned seek_count;
  uint64_t frame_count, seek_step, seek[SEEK_POINTS];
  unsigned char tag[MAX_TAG_BYTES];
  size_t tag_size, tag_offset, auto_id3_size;
  int input_rate, output_rate, channels, kbps, quality, average, write_tag, auto_id3;
  int initialized, padding, disable_reservoir;
  MPEG_mode mode;
  vbr_mode vbr;
  float vbr_quality;
  char *text[TEXT_FIELDS];
};

static int rate_index(int rate)
{
  static const int rates[] = {44100, 48000, 32000, 22050, 24000, 16000, 11025, 12000, 8000};
  for (int i = 0; i < 9; i++)
    if (rates[i] == rate)
      return i;
  return -1;
}

static unsigned indexed_rate(int index, int requested)
{
  static const unsigned high[] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
  static const unsigned low[] = {8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
  const unsigned *rates = index < 3 ? high : low;
  int count = index >= 6 ? 8 : 14;
  for (int i = 1; i < count; i++) {
    if (requested <= (int)rates[i - 1])
      return rates[i - 1];
    if (requested < (int)rates[i]) {
      if (requested - (int)rates[i - 1] >= (int)rates[i] - requested)
        return rates[i];
      return rates[i - 1];
    }
  }
  return rates[count - 1];
}

lame_t lame_init(void)
{
  lame_t enc = calloc(1, sizeof(*enc));
  if (enc) {
    enc->input_rate = 44100;
    enc->channels = 2;
    enc->quality = -1;
    enc->mode = NOT_SET;
    enc->average = 128;
    enc->vbr_quality = 4;
    enc->write_tag = enc->auto_id3 = 1;
    enc->seek_step = 1;
    enc->disable_reservoir = 1;
  }
  return enc;
}

int lame_close(lame_t enc)
{
  if (!enc)
    return -3;
  id3tag_init(enc);
  free(enc);
  return 0;
}

const char *get_lame_version(void)
{
  return "CATS MP3 encoder";
}

#define INT_PARAMETER(api, member, valid)                                      \
  int lame_set_##api(lame_t enc, int value)                                    \
  {                                                                            \
    if (!enc || enc->initialized || !(valid))                                  \
      return -1;                                                               \
    enc->member = value;                                                       \
    return 0;                                                                  \
  }                                                                            \
  int lame_get_##api(const lame_global_flags *enc)                              \
  {                                                                            \
    return enc ? enc->member : 0;                                               \
  }

INT_PARAMETER(in_samplerate, input_rate, value > 0)
INT_PARAMETER(out_samplerate, output_rate, value == 0 || rate_index(value) >= 0)
INT_PARAMETER(num_channels, channels, value == 1 || value == 2)
INT_PARAMETER(brate, kbps, value >= 0 && value <= 320)
INT_PARAMETER(quality, quality, value >= 0 && value <= 9)
INT_PARAMETER(VBR_mean_bitrate_kbps, average, value >= 8 && value <= 320)
INT_PARAMETER(bWriteVbrTag, write_tag, value == 0 || value == 1)
INT_PARAMETER(disable_reservoir, disable_reservoir, value == 0 || value == 1)
#undef INT_PARAMETER

int lame_set_mode(lame_t enc, MPEG_mode mode)
{
  if (!enc || enc->initialized || mode < STEREO || mode >= MAX_INDICATOR || mode == DUAL_CHANNEL)
    return -1;
  enc->mode = mode;
  return 0;
}

MPEG_mode lame_get_mode(const lame_global_flags *enc) { return enc ? enc->mode : NOT_SET; }

int lame_set_VBR(lame_t enc, vbr_mode mode)
{
  if (!enc || enc->initialized || mode < vbr_off || mode >= vbr_max_indicator)
    return -1;
  enc->vbr = mode;
  return 0;
}

vbr_mode lame_get_VBR(const lame_global_flags *enc) { return enc ? enc->vbr : vbr_off; }

int lame_set_VBR_quality(lame_t enc, float value)
{
  if (!enc || enc->initialized || !(value >= 0 && value <= 10))
    return -1;
  enc->vbr_quality = fminf(value, 9.999f);
  return 0;
}

int lame_set_VBR_q(lame_t enc, int value) { return lame_set_VBR_quality(enc, (float)value); }
int lame_get_VBR_q(const lame_global_flags *enc) { return enc ? (int)enc->vbr_quality : 0; }
float lame_get_VBR_quality(const lame_global_flags *enc) { return enc ? enc->vbr_quality : 0; }

void lame_set_write_id3tag_automatic(lame_t enc, int value)
{
  if (enc && !enc->started)
    enc->auto_id3 = !!value;
}

int lame_get_write_id3tag_automatic(const lame_global_flags *enc) { return enc && enc->auto_id3; }
int lame_get_version(const lame_global_flags *enc)
{
  if (!enc || !enc->initialized)
    return 0;
  return enc->stream.ver == 3 ? 1 : enc->stream.ver == 0 ? 2 : 0;
}
int lame_get_framesize(const lame_global_flags *enc) { return enc ? (int)enc->stream.fs : 0; }
int lame_get_encoder_delay(const lame_global_flags *enc) { return enc && enc->initialized ? ENCODER_DELAY : 0; }
int lame_get_encoder_padding(const lame_global_flags *enc) { return enc ? enc->padding : 0; }

static int prepare_tag(lame_t enc)
{
  const cats_mpeg_audio_mp3_stream_v1641 *s = &enc->stream;
  unsigned ch = s->cfg.codec.channels;
  enc->tag_offset = 4 + (s->ver == 3 ? (ch == 1 ? 17 : 32) : (ch == 1 ? 9 : 17));
  for (unsigned i = s->lo; i < 15; i++) {
    if (s->lengths[i] < enc->tag_offset + 152 || s->lengths[i] > sizeof(enc->tag))
      continue;
    enc->tag_size = s->lengths[i];
    enc->tag[0] = 0xff;
    enc->tag[1] = (uint8_t)(0xe3 | (s->ver << 3));
    enc->tag[2] = (uint8_t)((i << 4) | (s->ri % 3 << 2));
    enc->tag[3] = ch == 1 ? 0xc0 : 0;
    return 0;
  }
  return -1;
}

int lame_init_params(lame_t enc)
{
  if (!enc || enc->initialized)
    return -3;
  int rate = enc->output_rate ? enc->output_rate : enc->input_rate;
  int index = rate_index(rate);
  if (index < 0 || rate != enc->input_rate)
    return -1;
  MPEG_mode mode = enc->channels == 1 ? MONO : enc->mode == NOT_SET ? JOINT_STEREO : enc->mode;
  unsigned channels = mode == MONO ? 1 : 2;
  unsigned max = indexed_rate(index, 320);
  unsigned min = indexed_rate(index, index < 3 ? 32 : 8);
  unsigned kbps = indexed_rate(index, enc->kbps ? enc->kbps : (index < 3 ? 128 : 64));
  unsigned abr = (unsigned)enc->average;
  if (abr > max)
    abr = max;
  if (abr < min)
    abr = min;
  unsigned quality = enc->quality < 0 ? 3 : (unsigned)enc->quality;
  cats_mpeg_audio_mp3_stream_config_v1641 config = {
    { (unsigned)rate, channels, (enc->vbr == vbr_off ? kbps : max) * 1000 },
    { enc->vbr == vbr_off ? 0 : min * 1000,
      (unsigned)(56.f - 3.5f * enc->vbr_quality), enc->disable_reservoir ? 0 : 511,
      quality <= 6, quality <= 7, 0 }
  };
  if (cats_mpeg_audio_mp3_stream_init_v1641(&enc->stream, &config))
    return -1;
  if (enc->vbr == vbr_abr && cats_mpeg_audio_mp3_stream_set_abr_v1758(&enc->stream, abr * 1000, 16))
    return -1;
  enc->stream.independent_stereo = mode == STEREO;
  if (enc->write_tag && prepare_tag(enc))
    return -1;
  enc->kbps = (int)(enc->vbr == vbr_off ? kbps : min);
  enc->average = (int)abr;
  enc->output_rate = rate;
  enc->quality = (int)quality;
  enc->mode = mode;
  enc->initialized = 1;
  return 0;
}

static void record_frames(lame_t enc, const uint8_t *data, size_t bytes, uint64_t offset)
{
  if (!enc->write_tag)
    return;
  enc->music_crc = cats_mpeg_audio__mp3_music_crc_v1642(enc->music_crc, data, bytes);
  for (size_t pos = 0; pos < bytes; enc->frame_count++) {
    cats_mpeg_audio_mp3_info frame;
    if (cats_mpeg_audio_mp3_header(data + pos, bytes - pos, &frame) || frame.frame_bytes > bytes - pos)
      break;
    if (enc->frame_count == 0)
      enc->first_kbps = frame.bitrate;
    else if (enc->first_kbps != frame.bitrate)
      enc->varying = 1;
    if (enc->frame_count % enc->seek_step == 0) {
      if (enc->seek_count == SEEK_POINTS) {
        for (size_t i = 0; i < SEEK_POINTS / 2; i++)
          enc->seek[i] = enc->seek[2 * i];
        enc->seek_count /= 2;
        enc->seek_step *= 2;
      }
      enc->seek[enc->seek_count++] = enc->tag_size + offset + pos;
    }
    pos += frame.frame_bytes;
  }
}

static void finish_tag(lame_t enc)
{
  uint64_t bytes = enc->tag_size + enc->stream.total_bytes;
  if (!enc->write_tag || bytes > UINT32_MAX || enc->frame_count > UINT32_MAX || !enc->seek_count)
    return;
  size_t off = enc->tag_offset;
  uint8_t *p = enc->tag;
  memcpy(p + off, enc->varying || enc->vbr != vbr_off ? "Xing" : "Info", 4);
  cats_mpeg_audio__mp3_putbe32(p + off + 4, 7);
  cats_mpeg_audio__mp3_putbe32(p + off + 8, (uint32_t)enc->frame_count);
  cats_mpeg_audio__mp3_putbe32(p + off + 12, (uint32_t)bytes);
  for (unsigned i = 1; i < 100; i++) {
    uint64_t frame = enc->frame_count * i / 100;
    uint64_t index = frame / enc->seek_step;
    uint64_t left = enc->seek[index];
    uint64_t right = index + 1 < enc->seek_count ? enc->seek[index + 1] : bytes;
    uint64_t steps = enc->frame_count - index * enc->seek_step;
    if (steps > enc->seek_step)
      steps = enc->seek_step;
    uint64_t pos = left + (right - left) * (frame % enc->seek_step) / steps;
    p[off + 16 + i] = (uint8_t)(pos * 256 / bytes);
  }
  uint8_t *v = p + off + 116;
  memcpy(v, "CATS MP3 ", 9);
  v[9] = enc->vbr == vbr_off ? 1 : enc->vbr == vbr_abr ? 2 : 4;
  int tag_kbps = enc->vbr == vbr_abr ? enc->average : enc->kbps;
  v[20] = (uint8_t)(tag_kbps > 255 ? 255 : tag_kbps);
  unsigned trim = ((unsigned)ENCODER_DELAY << 12) | (unsigned)enc->padding;
  v[21] = (uint8_t)(trim >> 16);
  v[22] = (uint8_t)(trim >> 8);
  v[23] = (uint8_t)trim;
  cats_mpeg_audio__mp3_putbe32(v + 28, (uint32_t)bytes);
  v[32] = (uint8_t)(enc->music_crc >> 8);
  v[33] = (uint8_t)enc->music_crc;
  unsigned crc = cats_mpeg_audio__mp3_music_crc_v1642(0, p, (size_t)(v + 34 - p));
  v[34] = (uint8_t)(crc >> 8);
  v[35] = (uint8_t)crc;
}

size_t lame_get_lametag_frame(const lame_global_flags *enc, unsigned char *out, size_t capacity)
{
  if (!enc || !enc->flushed || !enc->write_tag || !enc->tag[enc->tag_offset])
    return 0;
  if (out && capacity >= enc->tag_size)
    memcpy(out, enc->tag, enc->tag_size);
  return enc->tag_size;
}

void lame_mp3_tags_fid(lame_t enc, FILE *file)
{
  size_t size = lame_get_lametag_frame(enc, NULL, 0);
  if (!file || !size || enc->auto_id3_size > LONG_MAX)
    return;
  long position = ftell(file);
  if (position < 0 || (uint64_t)position < enc->tag_size + enc->stream.total_bytes)
    return;
  long offset = (long)enc->auto_id3_size;
  if (!enc->auto_id3 && !offset) {
    uint8_t header[10];
    if (fseek(file, 0, SEEK_SET))
      return;
    size_t length = fread(header, 1, sizeof(header), file);
    if (length != sizeof(header)) {
      clearerr(file);
      fseek(file, position, SEEK_SET);
      return;
    }
    if (!memcmp(header, "ID3", 3)) {
      for (unsigned i = 6; i < 10; i++)
        offset = (offset << 7) | (header[i] & 127);
      offset += header[3] == 4 && (header[5] & 16) ? 20 : 10;
    }
  }
  if ((uint64_t)position >= (uint64_t)offset + size && !fseek(file, offset, SEEK_SET))
    fwrite(enc->tag, 1, size, file);
  fseek(file, position, SEEK_SET);
}

typedef struct {
  uint8_t *data;
  size_t capacity, used;
} Output;

static int emit(lame_t enc, Output *out, int last, cats_mpeg_audio_mp3_stream_packet_v1641 *packet)
{
  uint64_t offset = enc->stream.total_bytes;
  int result = cats_mpeg_audio_mp3_stream_push_f64_v1730(&enc->stream, enc->pcm, enc->buffered,
      (unsigned)last, out->data + out->used, out->capacity - out->used, packet);
  if (result)
    return result == -3 ? -1 : -4;
  record_frames(enc, out->data + out->used, packet->bytes, offset);
  out->used += packet->bytes;
  enc->buffered = 0;
  return 0;
}

static int start(lame_t enc, Output *out)
{
  if (enc->started)
    return 0;
  size_t id3 = enc->auto_id3 ? lame_get_id3v2_tag(enc, NULL, 0) : 0;
  if (id3 > out->capacity || enc->tag_size > out->capacity - id3)
    return -1;
  if (id3)
    lame_get_id3v2_tag(enc, out->data, id3);
  if (enc->tag_size)
    memcpy(out->data + id3, enc->tag, enc->tag_size);
  out->used = id3 + enc->tag_size;
  enc->auto_id3_size = id3;
  enc->started = 1;
  return 0;
}

enum PcmType { PCM_SHORT, PCM_INT, PCM_FLOAT_PCM16, PCM_FLOAT, PCM_DOUBLE };

static double input_sample(const void *data, size_t i, enum PcmType type)
{
  switch (type) {
    case PCM_SHORT: return ((const short *)data)[i] / 32768.0;
    case PCM_INT: return ((const int *)data)[i] / 2147483648.0;
    case PCM_FLOAT_PCM16: return ((const float *)data)[i] / 32768.0;
    case PCM_FLOAT: return ((const float *)data)[i];
    case PCM_DOUBLE: return ((const double *)data)[i];
  }
  return 0;
}

static int encode(lame_t enc, const void *left, const void *right, int frames,
                  uint8_t *data, int capacity, enum PcmType type, int interleaved)
{
  if (!enc || !enc->initialized || enc->flushed)
    return -3;
  if (!frames)
    return 0;
  if (frames < 0 || capacity < 0 || !data || !left ||
      (!interleaved && enc->channels == 2 && !right))
    return -1;
  /* The API allows a zero size when the caller has sized the buffer itself. */
  Output out = {data, capacity ? (size_t)capacity : INT_MAX, 0};
  lame_global_flags next = *enc;
  int result = start(&next, &out);
  if (result)
    return result;
  unsigned ch = next.stream.cfg.codec.channels;
  for (size_t i = 0; i < (size_t)frames; i++) {
    double l = input_sample(left, interleaved ? i * next.channels : i, type), r = l;
    if (next.channels == 2)
      r = interleaved ? input_sample(left, i * 2 + 1, type) : input_sample(right, i, type);
    if (!isfinite(l) || !isfinite(r))
      return -1;
    l = fmax(-1, fmin(1, l));
    r = fmax(-1, fmin(1, r));
    size_t pos = (size_t)next.buffered++ * ch;
    next.pcm[pos] = ch == 1 ? (l + r) * .5 : l;
    if (ch == 2)
      next.pcm[pos + 1] = r;
    if (next.buffered == next.stream.fs) {
      cats_mpeg_audio_mp3_stream_packet_v1641 packet;
      result = emit(&next, &out, 0, &packet);
      if (result)
        return result;
    }
  }
  *enc = next;
  return (int)out.used;
}

#define PLANAR(suffix, ctype, format)                                          \
  int lame_encode_buffer##suffix(lame_t enc, const ctype *l, const ctype *r,   \
                                  int n, unsigned char *out, int size)        \
  { return encode(enc, l, r, n, out, size, format, 0); }
PLANAR(, short, PCM_SHORT)
PLANAR(_int, int, PCM_INT)
PLANAR(_float, float, PCM_FLOAT_PCM16)
PLANAR(_ieee_float, float, PCM_FLOAT)
PLANAR(_ieee_double, double, PCM_DOUBLE)
#undef PLANAR

#define INTERLEAVED(suffix, ctype, format)                                     \
  int lame_encode_buffer_interleaved##suffix(lame_t enc, ctype *data, int n,   \
                                              unsigned char *out, int size)   \
  { return encode(enc, data, NULL, n, out, size, format, 1); }
INTERLEAVED(, short, PCM_SHORT)
INTERLEAVED(_int, const int, PCM_INT)
INTERLEAVED(_ieee_float, const float, PCM_FLOAT)
INTERLEAVED(_ieee_double, const double, PCM_DOUBLE)
#undef INTERLEAVED

int lame_encode_flush(lame_t enc, unsigned char *data, int capacity)
{
  if (!enc || !enc->initialized)
    return -3;
  if (enc->flushed)
    return 0;
  if (!data || capacity < 0)
    return -1;
  lame_global_flags next = *enc;
  Output out = {data, capacity ? (size_t)capacity : INT_MAX, 0};
  int result = start(&next, &out);
  if (result)
    return result;
  int empty = !next.buffered && !next.stream.source_frames;
  if (empty)
    next.buffered = 1;
  cats_mpeg_audio_mp3_stream_packet_v1641 packet;
  do {
    result = emit(&next, &out, 1, &packet);
    if (result)
      return result;
  } while (!packet.final_packet);
  next.padding = (int)packet.end_padding + DECODER_DELAY + empty;
  finish_tag(&next);
  size_t id3 = next.auto_id3 ? lame_get_id3v1_tag(&next, NULL, 0) : 0;
  if (id3 > out.capacity - out.used)
    return -1;
  if (id3)
    lame_get_id3v1_tag(&next, out.data + out.used, id3);
  next.flushed = 1;
  *enc = next;
  return (int)(out.used + id3);
}

/* ID3v1 numeric genre codes and their conventional labels. */
static const struct { int code; const char *name; } genres[] = {
  {123, "A Cappella"}, {34, "Acid"}, {74, "Acid Jazz"},
  {73, "Acid Punk"}, {99, "Acoustic"}, {20, "Alternative"},
  {40, "Alternative Rock"}, {26, "Ambient"}, {145, "Anime"},
  {90, "Avantgarde"}, {116, "Ballad"}, {41, "Bass"},
  {135, "Beat"}, {85, "Bebob"}, {96, "Big Band"},
  {138, "Black Metal"}, {89, "Bluegrass"}, {0, "Blues"},
  {107, "Booty Bass"}, {132, "BritPop"}, {65, "Cabaret"},
  {88, "Celtic"}, {104, "Chamber Music"}, {102, "Chanson"},
  {97, "Chorus"}, {136, "Christian Gangsta"}, {61, "Christian Rap"},
  {141, "Christian Rock"}, {32, "Classical"}, {1, "Classic Rock"},
  {112, "Club"}, {128, "Club-House"}, {57, "Comedy"},
  {140, "Contemporary Christian"}, {2, "Country"}, {139, "Crossover"},
  {58, "Cult"}, {3, "Dance"}, {125, "Dance Hall"},
  {50, "Darkwave"}, {22, "Death Metal"}, {4, "Disco"},
  {55, "Dream"}, {127, "Drum & Bass"}, {122, "Drum Solo"},
  {120, "Duet"}, {98, "Easy Listening"}, {52, "Electronic"},
  {48, "Ethnic"}, {54, "Eurodance"}, {124, "Euro-House"},
  {25, "Euro-Techno"}, {84, "Fast Fusion"}, {80, "Folk"},
  {115, "Folklore"}, {81, "Folk-Rock"}, {119, "Freestyle"},
  {5, "Funk"}, {30, "Fusion"}, {36, "Game"},
  {59, "Gangsta"}, {126, "Goa"}, {38, "Gospel"},
  {49, "Gothic"}, {91, "Gothic Rock"}, {6, "Grunge"},
  {129, "Hardcore"}, {79, "Hard Rock"}, {137, "Heavy Metal"},
  {7, "Hip-Hop"}, {35, "House"}, {100, "Humour"},
  {131, "Indie"}, {19, "Industrial"}, {33, "Instrumental"},
  {46, "Instrumental Pop"}, {47, "Instrumental Rock"}, {8, "Jazz"},
  {29, "Jazz+Funk"}, {146, "JPop"}, {63, "Jungle"},
  {86, "Latin"}, {71, "Lo-Fi"}, {45, "Meditative"},
  {142, "Merengue"}, {9, "Metal"}, {77, "Musical"},
  {82, "National Folk"}, {64, "Native US"}, {133, "Negerpunk"},
  {10, "New Age"}, {66, "New Wave"}, {39, "Noise"},
  {11, "Oldies"}, {103, "Opera"}, {12, "Other"},
  {75, "Polka"}, {134, "Polsk Punk"}, {13, "Pop"},
  {53, "Pop-Folk"}, {62, "Pop/Funk"}, {109, "Porn Groove"},
  {117, "Power Ballad"}, {23, "Pranks"}, {108, "Primus"},
  {92, "Progressive Rock"}, {67, "Psychedelic"}, {93, "Psychedelic Rock"},
  {43, "Punk"}, {121, "Punk Rock"}, {15, "Rap"},
  {68, "Rave"}, {14, "R&B"}, {16, "Reggae"},
  {76, "Retro"}, {87, "Revival"}, {118, "Rhythmic Soul"},
  {17, "Rock"}, {78, "Rock & Roll"}, {143, "Salsa"},
  {114, "Samba"}, {110, "Satire"}, {69, "Showtunes"},
  {21, "Ska"}, {111, "Slow Jam"}, {95, "Slow Rock"},
  {105, "Sonata"}, {42, "Soul"}, {37, "Sound Clip"},
  {24, "Soundtrack"}, {56, "Southern Rock"}, {44, "Space"},
  {101, "Speech"}, {83, "Swing"}, {94, "Symphonic Rock"},
  {106, "Symphony"}, {147, "SynthPop"}, {113, "Tango"},
  {18, "Techno"}, {51, "Techno-Industrial"}, {130, "Terror"},
  {144, "Thrash Metal"}, {60, "Top 40"}, {70, "Trailer"},
  {31, "Trance"}, {72, "Tribal"}, {27, "Trip-Hop"},
  {28, "Vocal"},
};

void id3tag_genre_list(void (*visit)(int, const char *, void *), void *context)
{
  if (visit)
    for (size_t i = 0; i < sizeof(genres) / sizeof(genres[0]); i++)
      visit(genres[i].code, genres[i].name, context);
}

void id3tag_init(lame_t enc)
{
  if (!enc)
    return;
  for (unsigned i = 0; i < TEXT_FIELDS; i++) {
    free(enc->text[i]);
    enc->text[i] = NULL;
  }
}

static int tag_text(lame_t enc, unsigned field, const char *text)
{
  if (!enc)
    return -1;
  char *copy = NULL;
  if (text && *text) {
    size_t size = strlen(text);
    if (size >= 1u << 20 || !(copy = malloc(size + 1)))
      return -1;
    memcpy(copy, text, size + 1);
  }
  free(enc->text[field]);
  enc->text[field] = copy;
  return 0;
}

void id3tag_set_title(lame_t e, const char *s) { tag_text(e, TITLE, s); }
void id3tag_set_artist(lame_t e, const char *s) { tag_text(e, ARTIST, s); }
void id3tag_set_album(lame_t e, const char *s) { tag_text(e, ALBUM, s); }
void id3tag_set_year(lame_t e, const char *s) { tag_text(e, YEAR, s); }
void id3tag_set_comment(lame_t e, const char *s) { tag_text(e, COMMENT, s); }

static long track_number(const char *text)
{
  if (!text || !*text)
    return 0;
  char *end;
  long track = strtol(text, &end, 10);
  return end != text && (!*end || *end == '/') && track > 0 && track < 256 ? track : 0;
}

int id3tag_set_track(lame_t enc, const char *text)
{
  if (tag_text(enc, TRACK, text))
    return -1;
  return !text || !*text || track_number(text) ? 0 : -1;
}

static int genre_number(const char *text)
{
  if (text)
    for (size_t i = 0; i < sizeof(genres) / sizeof(genres[0]); i++)
      if (!strcasecmp(text, genres[i].name))
        return genres[i].code;
  return -1;
}

int id3tag_set_genre(lame_t enc, const char *text)
{
  if (!text || !*text)
    return tag_text(enc, GENRE, NULL);
  char *end;
  long code = strtol(text, &end, 10);
  if (end != text && !*end) {
    for (size_t i = 0; i < sizeof(genres) / sizeof(genres[0]); i++)
      if (genres[i].code == code)
        return tag_text(enc, GENRE, genres[i].name);
    return -1;
  }
  if (tag_text(enc, GENRE, text))
    return -1;
  return genre_number(text) < 0 ? -2 : 0;
}

static void put_syncsafe(uint8_t *out, size_t value)
{
  for (int i = 3; i >= 0; i--) {
    out[i] = (uint8_t)(value & 127);
    value >>= 7;
  }
}

size_t lame_get_id3v2_tag(lame_t enc, unsigned char *out, size_t capacity)
{
  static const char keys[TEXT_FIELDS][5] = {"TIT2", "TPE1", "TALB", "TDRC", "COMM", "TRCK", "TCON"};
  if (!enc)
    return 0;
  size_t size = 10;
  for (unsigned i = 0; i < TEXT_FIELDS; i++)
    if (enc->text[i])
      size += 11 + (i == COMMENT ? 4 : 0) + strlen(enc->text[i]);
  if (size == 10)
    return 0;
  if (!out || capacity < size)
    return size;
  memcpy(out, "ID3\x04\0\0", 6);
  put_syncsafe(out + 6, size - 10);
  uint8_t *frame = out + 10;
  for (unsigned i = 0; i < TEXT_FIELDS; i++) {
    if (!enc->text[i])
      continue;
    size_t length = strlen(enc->text[i]);
    size_t prefix = i == COMMENT ? 5 : 1;
    memcpy(frame, keys[i], 4);
    put_syncsafe(frame + 4, prefix + length);
    frame[8] = frame[9] = 0;
    frame[10] = 3;  /* UTF-8, as carried by ID3v2.4. */
    if (i == COMMENT)
      memcpy(frame + 11, "eng\0", 4);
    memcpy(frame + 10 + prefix, enc->text[i], length);
    frame += 10 + prefix + length;
  }
  return size;
}

static void copy_id3v1(uint8_t *dest, const char *text, size_t max)
{
  if (!text)
    return;
  size_t size = strlen(text);
  for (size_t i = 0; i < size; i++)
    if ((unsigned char)text[i] > 127)
      return;
  memcpy(dest, text, size < max ? size : max);
}

size_t lame_get_id3v1_tag(lame_t enc, unsigned char *out, size_t capacity)
{
  if (!lame_get_id3v2_tag(enc, NULL, 0))
    return 0;
  if (!out || capacity < 128)
    return 128;
  memset(out, 0, 128);
  memcpy(out, "TAG", 3);
  copy_id3v1(out + 3, enc->text[TITLE], 30);
  copy_id3v1(out + 33, enc->text[ARTIST], 30);
  copy_id3v1(out + 63, enc->text[ALBUM], 30);
  copy_id3v1(out + 93, enc->text[YEAR], 4);
  long track = track_number(enc->text[TRACK]);
  copy_id3v1(out + 97, enc->text[COMMENT], track ? 28 : 30);
  if (track)
    out[126] = (uint8_t)track;
  int genre = genre_number(enc->text[GENRE]);
  out[127] = genre >= 0 ? (uint8_t)genre : enc->text[GENRE] ? 12 : 255;
  return 128;
}
