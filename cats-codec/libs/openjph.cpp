/* Copyright © 2026 Yuichiro Nakada / Project cats-codec
 * SPDX-License-Identifier: MPL-2.0
 */
#include "openjph/ojph_compat.h"
#include "cats_jpeg2000.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

namespace ojph {
namespace local {
struct component {
  point sampling{1, 1};
  ui32 bits = 8;
  bool signed_samples = false;
};
struct param_siz {
  point extent, origin, tile_origin;
  size tile;
  ui32 count = 0;
  std::array<component, 4> comp;
};
struct param_cod {
  ui32 levels = 5, order = 2;
  size block{64, 64};
  bool reversible = false, mct = false;
};
enum class mode { idle, writing, written, headers, reading };
struct codestream {
  param_siz siz;
  param_cod cod;
  outfile_base *output = nullptr;
  infile_base *input = nullptr;
  bool planar = false;
  mode phase = mode::idle;
  unsigned width = 0, height = 0;
  std::size_t next = 0;
  bool line_outstanding = false;
  line_buf line;
  std::vector<si32> row;
  std::vector<std::uint16_t> pixels;
  std::vector<ui8> compressed;

  void begin_rows()
  {
    row.resize(width);
    line.size = width;
    line.flags = line_buf::LFT_32BIT | line_buf::LFT_INTEGER;
    line.i32 = row.data();
    next = 0;
    line_outstanding = false;
  }

  bool select_row(ui32 &c, std::size_t &at) const
  {
    if (next == std::size_t(height) * siz.count) { c = 0; return false; }
    c = static_cast<ui32>(planar ? next / height : next % siz.count);
    std::size_t y = planar ? next % height : next / siz.count;
    at = y * width * siz.count + c;
    return true;
  }
};
}

static void require(bool condition, const char *message)
{
  if (!condition) throw std::runtime_error(message);
}

void param_siz::set_image_extent(point value) { state->extent = value; }
void param_siz::set_image_offset(point value) { state->origin = value; }
void param_siz::set_tile_size(size value) { state->tile = value; }
void param_siz::set_tile_offset(point value) { state->tile_origin = value; }

void param_siz::set_num_components(ui32 count)
{
  require(count && count <= state->comp.size(), "CATS HTJ2K supports one to four components");
  state->count = count;
}

void param_siz::set_component(ui32 c, const point &sampling, ui32 bits, bool is_signed)
{
  require(c < state->count && bits && bits <= 16 && sampling.x && sampling.y,
          "Invalid HTJ2K component");
  auto &component = state->comp[c];
  component.sampling = sampling;
  component.bits = bits;
  component.signed_samples = is_signed;
}

point param_siz::get_image_extent() const { return state->extent; }
point param_siz::get_image_offset() const { return state->origin; }
size param_siz::get_tile_size() const { return state->tile; }
point param_siz::get_tile_offset() const { return state->tile_origin; }
ui32 param_siz::get_num_components() const { return state->count; }
ui32 param_siz::get_bit_depth(ui32 c) const { return state->comp.at(c).bits; }
bool param_siz::is_signed(ui32 c) const { return state->comp.at(c).signed_samples; }
point param_siz::get_downsampling(ui32 c) const { return state->comp.at(c).sampling; }
ui32 param_siz::get_recon_width(ui32 c) const
{
  ui32 step = get_downsampling(c).x;
  return (state->extent.x + step - 1) / step - (state->origin.x + step - 1) / step;
}
ui32 param_siz::get_recon_height(ui32 c) const
{
  ui32 step = get_downsampling(c).y;
  return (state->extent.y + step - 1) / step - (state->origin.y + step - 1) / step;
}

static const char *const progression_orders[] = {"LRCP", "RLCP", "RPCL", "PCRL", "CPRL"};

void param_cod::set_num_decomposition(ui32 levels)
{
  require(levels <= 5, "CATS HTJ2K encoding supports up to five decomposition levels");
  state->levels = levels;
}
void param_cod::set_block_dims(ui32 w, ui32 h)
{
  require(w >= 4 && h >= 4 && w <= 64 && h <= 64 && !(w & (w - 1)) && !(h & (h - 1)),
          "Unsupported HTJ2K code-block dimensions");
  state->block = size(w, h);
}
void param_cod::set_progression_order(const char *value)
{
  for (ui32 i = 0; value && i < 5; ++i)
    if (!std::strcmp(progression_orders[i], value)) { state->order = i; return; }
  throw std::runtime_error("Invalid HTJ2K progression order");
}
void param_cod::set_color_transform(bool value) { state->mct = value; }
void param_cod::set_reversible(bool value) { state->reversible = value; }
ui32 param_cod::get_num_decompositions() const { return state->levels; }
size param_cod::get_block_dims() const { return state->block; }
size param_cod::get_log_block_dims() const
{
  return size(cats_j2k__log2(state->block.w), cats_j2k__log2(state->block.h));
}
bool param_cod::is_reversible() const { return state->reversible; }
int param_cod::get_progression_order() const { return state->order; }
const char *param_cod::get_progression_order_as_string() const { return progression_orders[state->order]; }
int param_cod::get_num_layers() const { return 1; }
bool param_cod::is_using_color_transform() const { return state->mct; }

mem_outfile::mem_outfile() : is_open(false), clear_mem(false), buf_size(0), used_size(0), buf(nullptr), cur_ptr(nullptr) {}
mem_outfile::~mem_outfile() { close(); }

void mem_outfile::reserve(std::size_t length)
{
  if (length <= buf_size) return;
  const std::size_t position = static_cast<std::size_t>(tell());
  const std::size_t capacity = std::max(length, buf_size + buf_size / 2);
  auto *next = static_cast<ui8 *>(std::realloc(buf, capacity));
  if (!next) throw std::bad_alloc();
  if (clear_mem) std::memset(next + buf_size, 0, capacity - buf_size);
  buf_size = capacity;
  buf = next;
  cur_ptr = buf + position;
}
void mem_outfile::open(std::size_t initial_size, bool clear)
{
  close();
  clear_mem = clear;
  reserve(std::max(std::size_t(1), initial_size));
  is_open = true;
}

static bool seek_position(si64 offset, int origin, std::size_t pos, std::size_t end, std::size_t &result)
{
  if (origin < SEEK_SET || origin > SEEK_END) return false;
  std::size_t base = origin == SEEK_SET ? 0 : origin == SEEK_CUR ? pos : end;
  if (offset < 0) {
    auto magnitude = std::uint64_t(-(offset + 1)) + 1;
    if (magnitude > base) return false;
    result = base - magnitude;
  } else {
    if (std::uint64_t(offset) > std::size_t(std::numeric_limits<si64>::max()) - base) return false;
    result = base + offset;
  }
  return true;
}

std::size_t mem_outfile::write(const void *data, std::size_t length)
{
  std::size_t pos = static_cast<std::size_t>(tell());
  if (!is_open || !length || length > std::size_t(std::numeric_limits<si64>::max()) - pos) return 0;
  reserve(pos + length);
  if (pos > used_size) std::memset(buf + used_size, 0, pos - used_size);
  std::memcpy(cur_ptr, data, length);
  cur_ptr += length;
  used_size = std::max(used_size, pos + length);
  return length;
}

int mem_outfile::seek(si64 offset, enum outfile_base::seek origin)
{
  std::size_t pos;
  if (!is_open || !seek_position(offset, origin, tell(), used_size, pos)) return -1;
  reserve(pos);
  cur_ptr = buf + pos;
  return 0;
}
void mem_outfile::close()
{
  std::free(buf);
  buf = cur_ptr = nullptr;
  buf_size = used_size = 0;
  is_open = false;
}
void mem_outfile::write_to_file(const char *name) const
{
  std::FILE *file = std::fopen(name, "wb");
  require(file != nullptr, "Unable to open HTJ2K output");
  std::size_t written = std::fwrite(buf, 1, used_size, file);
  int error = std::fclose(file);
  require(written == used_size && !error, "Unable to write HTJ2K output");
}

void mem_infile::open(const ui8 *bytes, std::size_t length)
{
  require(bytes || !length, "Missing HTJ2K input");
  data = cur_ptr = bytes;
  size = length;
}
std::size_t mem_infile::read(void *target, std::size_t length)
{
  std::size_t available = std::min(length, size - std::size_t(tell()));
  if (available) {
    std::memcpy(target, cur_ptr, available);
    cur_ptr += available;
  }
  return available;
}
int mem_infile::seek(si64 offset, enum infile_base::seek origin)
{
  std::size_t pos;
  if (!seek_position(offset, origin, tell(), size, pos) || pos > size) return -1;
  cur_ptr = data ? data + pos : nullptr;
  return 0;
}

codestream::codestream() : state(new local::codestream) {}
codestream::~codestream() { delete state; }
void codestream::restart() { *state = local::codestream{}; }
void codestream::set_planar(bool value) { state->planar = value; }
bool codestream::is_planar() const { return state->planar; }
param_siz codestream::access_siz() { return param_siz(&state->siz); }
param_cod codestream::access_cod() { return param_cod(&state->cod); }

void codestream::write_headers(outfile_base *file, const comment_exchange *, ui32 comments)
{
  const auto &siz = state->siz;
  const auto &cod = state->cod;
  require(file && state->phase == local::mode::idle && !comments && siz.count &&
          !siz.origin.x && !siz.origin.y && !siz.tile_origin.x && !siz.tile_origin.y &&
          siz.extent.x && siz.extent.y && siz.extent.x <= 16384 && siz.extent.y <= 16384,
          "Unsupported HTJ2K image geometry");
  for (unsigned i = 0; i < siz.count; i++)
    require(siz.comp[i].sampling.x == 1 && siz.comp[i].sampling.y == 1 &&
            siz.comp[i].bits == siz.comp[0].bits && !siz.comp[i].signed_samples,
            "CATS HTJ2K requires equally sized unsigned components with a common bit depth");
  require(!cod.mct || (!state->planar && siz.count >= 3), "HTJ2K colour transform requires interleaved RGB");
  state->width = siz.extent.x;
  state->height = siz.extent.y;
  const auto samples = std::size_t(state->width) * state->height * siz.count;
  require(samples <= 64u * 1024u * 1024u, "HTJ2K image exceeds the sample limit");
  state->pixels.resize(samples);
  state->begin_rows();
  state->output = file;
  state->phase = local::mode::writing;
}

line_buf *codestream::exchange(line_buf *line, ui32 &c)
{
  require(state->phase == local::mode::writing && (state->line_outstanding ? line == &state->line : !line),
          "Unexpected HTJ2K input row");
  std::size_t at = 0;
  ui32 component = 0;
  if (line) {
    state->select_row(component, at);
    unsigned bits = state->siz.comp[component].bits;
    for (unsigned x = 0; x < state->width; x++) {
      si32 sample = line->i32[x];
      require(sample >= 0 && unsigned(sample) < (1u << bits), "HTJ2K sample outside declared bit depth");
      state->pixels[at + std::size_t(x) * state->siz.count] = static_cast<std::uint16_t>(sample);
    }
    ++state->next;
  }
  state->line_outstanding = state->select_row(c, at);
  return state->line_outstanding ? &state->line : nullptr;
}

void codestream::flush()
{
  if (state->phase == local::mode::written) return;
  const auto &siz = state->siz;
  const auto &cod = state->cod;
  require(state->phase == local::mode::writing && state->next == std::size_t(state->height) * siz.count,
          "Incomplete HTJ2K raster");
  unsigned bits = siz.comp[0].bits;
  cats_j2k_config config = {state->width, state->height, siz.count, bits, cod.levels, 1024, 0,
                            cod.reversible ? 0u : 1u << std::max(8u, bits)};
  cats_htj2k_options options = {siz.tile.w ? siz.tile.w : state->width, siz.tile.h ? siz.tile.h : state->height,
                                cod.block.w, cod.block.h, cod.order, static_cast<unsigned>(cod.mct)};
  ui8 *data = nullptr;
  std::size_t length = 0;
  require(cats_htj2k_encode(state->pixels.data(), state->pixels.size(), &config, &options,
                           &data, &length, nullptr) == 0, "Unable to encode CATS HTJ2K codestream");
  std::unique_ptr<ui8, decltype(&std::free)> bytes(data, &std::free);
  require(state->output->write(data, length) == length, "Incomplete HTJ2K output write");
  state->output->flush();
  state->phase = local::mode::written;
}

void codestream::read_headers(infile_base *file)
{
  require(file && state->phase == local::mode::idle, "Unexpected HTJ2K input");
  std::array<ui8, 16384> buffer;
  constexpr std::size_t limit = 256u * 1024u * 1024u;
  state->compressed.clear();
  while (std::size_t count = file->read(buffer.data(), buffer.size())) {
    require(count <= buffer.size() && count <= limit - state->compressed.size(), "HTJ2K input too large");
    state->compressed.insert(state->compressed.end(), buffer.data(), buffer.data() + count);
  }
  const ui8 *bytes = nullptr;
  std::size_t length = 0;
  cats_j2k__picture picture = {};
  require(cats_j2k__codestream(state->compressed.data(), state->compressed.size(), &bytes, &length) == 1 &&
          length >= 4 && cats_j2k__be32(bytes) == 0xff4fff51u, "Invalid HTJ2K codestream");
  const ui8 *header = bytes + 2;
  require(!cats_j2k__read_header(&picture, &header, bytes + length, 0xff90, 0) &&
          picture.channels && picture.mode.layers && picture.quant[0].count, "Invalid HTJ2K headers");
  auto &siz = state->siz;
  siz.extent = point(picture.x1, picture.y1);
  siz.origin = point(picture.x0, picture.y0);
  siz.tile_origin = point(picture.tile_x, picture.tile_y);
  siz.tile = size(picture.tile_width, picture.tile_height);
  siz.count = picture.channels;
  for (unsigned i = 0; i < siz.count; i++) siz.comp[i].bits = picture.depth[i];
  state->cod.levels = picture.mode.levels;
  state->cod.order = picture.mode.progression;
  state->cod.block = size(1u << picture.mode.block_x, 1u << picture.mode.block_y);
  state->cod.reversible = picture.mode.transform != 0;
  state->cod.mct = picture.mode.mct != 0;
  state->width = picture.x1 - picture.x0;
  state->height = picture.y1 - picture.y0;
  state->input = file;
  state->phase = local::mode::headers;
}

void codestream::restrict_input_resolution(ui32 data, ui32 recon)
{
  require(data == 0 && recon == 0, "CATS HTJ2K decodes at full resolution");
}

void codestream::create()
{
  require(state->phase == local::mode::headers, "Missing HTJ2K headers");
  std::uint16_t *raster = nullptr;
  std::size_t samples = 0;
  cats_j2k_config config;
  require(cats_j2k_decode(state->compressed.data(), state->compressed.size(), 64u * 1024u * 1024u,
                         &raster, &samples, &config) == 0, "Unable to decode CATS HTJ2K codestream");
  std::unique_ptr<std::uint16_t, decltype(&std::free)> pixels(raster, &std::free);
  state->pixels.assign(raster, raster + samples);
  state->begin_rows();
  state->phase = local::mode::reading;
}

line_buf *codestream::pull(ui32 &c)
{
  require(state->phase == local::mode::reading, "HTJ2K raster is unavailable");
  std::size_t at = 0;
  if (!state->select_row(c, at)) return nullptr;
  for (unsigned x = 0; x < state->width; ++x)
    state->row[x] = state->pixels[at + std::size_t(x) * state->siz.count];
  ++state->next;
  return &state->line;
}

void codestream::close()
{
  if (state->input) state->input->close();
  if (state->output) state->output->close();
  restart();
}

}
