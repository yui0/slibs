/* Copyright © 2026 Yuichiro Nakada / Project cats-codec
 * SPDX-License-Identifier: MPL-2.0
 *
 * OpenJPH 0.25 public ABI for the CATS codestream adapter.
 */
#ifndef CATS_OJPH_COMPAT_H
#define CATS_OJPH_COMPAT_H

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace ojph {

using ui8 = std::uint8_t;
using ui32 = std::uint32_t;
using si32 = std::int32_t;
using si64 = std::int64_t;

struct point {
  explicit point(ui32 x = 0, ui32 y = 0) : x(x), y(y) {}
  ui32 x, y;
};
struct size {
  explicit size(ui32 w = 0, ui32 h = 0) : w(w), h(h) {}
  ui32 w, h;
  std::uint64_t area() const { return std::uint64_t(w) * h; }
};

namespace local {
struct param_siz;
struct param_cod;
struct codestream;
}

class param_siz {
public:
  explicit param_siz(local::param_siz *state) : state(state) {}
  void set_image_extent(point);
  void set_image_offset(point);
  void set_tile_size(size);
  void set_tile_offset(point);
  void set_num_components(ui32);
  void set_component(ui32, const point &, ui32, bool);
  point get_image_extent() const;
  point get_image_offset() const;
  size get_tile_size() const;
  point get_tile_offset() const;
  ui32 get_num_components() const;
  ui32 get_bit_depth(ui32) const;
  bool is_signed(ui32) const;
  point get_downsampling(ui32) const;
  ui32 get_recon_width(ui32) const;
  ui32 get_recon_height(ui32) const;

private:
  local::param_siz *state;
};

class param_cod {
public:
  explicit param_cod(local::param_cod *state) : state(state) {}
  void set_num_decomposition(ui32);
  void set_block_dims(ui32, ui32);
  void set_progression_order(const char *);
  void set_color_transform(bool);
  void set_reversible(bool);
  ui32 get_num_decompositions() const;
  size get_block_dims() const;
  size get_log_block_dims() const;
  bool is_reversible() const;
  int get_progression_order() const;
  const char *get_progression_order_as_string() const;
  int get_num_layers() const;
  bool is_using_color_transform() const;

private:
  local::param_cod *state;
};

class line_buf {
public:
  enum : ui32 { LFT_32BIT = 4, LFT_64BIT = 8, LFT_INTEGER = 16 };
  std::size_t size = 0;
  ui32 pre_size = 0, flags = 0;
  union {
    si32 *i32;
    si64 *i64;
    float *f32;
    void *p;
  };
  line_buf() : p(nullptr) {}
};

class outfile_base {
public:
  enum seek : int { OJPH_SEEK_SET = SEEK_SET, OJPH_SEEK_CUR = SEEK_CUR, OJPH_SEEK_END = SEEK_END };
  virtual ~outfile_base() = default;
  virtual std::size_t write(const void *, std::size_t) = 0;
  virtual si64 tell() { return 0; }
  virtual int seek(si64, enum seek) { return -1; }
  virtual void flush() {}
  virtual void close() {}
};

class mem_outfile : public outfile_base {
public:
  mem_outfile();
  ~mem_outfile() override;
  void open(std::size_t initial_size = 65536, bool clear = false);
  std::size_t write(const void *, std::size_t) override;
  si64 tell() override { return buf ? cur_ptr - buf : 0; }
  int seek(si64, enum outfile_base::seek) override;
  void close() override;
  const ui8 *get_data() { return buf; }
  const ui8 *get_data() const { return buf; }
  std::size_t get_used_size() const { return used_size; }
  std::size_t get_buf_size() const { return buf_size; }
  void write_to_file(const char *) const;

private:
  void reserve(std::size_t);
  bool is_open, clear_mem;
  std::size_t buf_size, used_size;
  ui8 *buf, *cur_ptr;
};

class infile_base {
public:
  enum seek : int { OJPH_SEEK_SET = SEEK_SET, OJPH_SEEK_CUR = SEEK_CUR, OJPH_SEEK_END = SEEK_END };
  virtual ~infile_base() = default;
  virtual std::size_t read(void *, std::size_t) = 0;
  virtual int seek(si64, enum seek) = 0;
  virtual si64 tell() = 0;
  virtual bool eof() = 0;
  virtual void close() {}
};

class mem_infile : public infile_base {
public:
  mem_infile() { close(); }
  ~mem_infile() override = default;
  void open(const ui8 *, std::size_t);
  std::size_t read(void *, std::size_t) override;
  int seek(si64, enum infile_base::seek) override;
  si64 tell() override { return data ? cur_ptr - data : 0; }
  bool eof() override { return std::size_t(tell()) == size; }
  void close() override { data = cur_ptr = nullptr; size = 0; }

private:
  const ui8 *data, *cur_ptr;
  std::size_t size;
};

class comment_exchange;
class codestream {
public:
  codestream();
  ~codestream();
  codestream(const codestream &) = delete;
  codestream &operator=(const codestream &) = delete;
  void restart();
  void set_planar(bool);
  bool is_planar() const;
  param_siz access_siz();
  param_cod access_cod();
  void write_headers(outfile_base *, const comment_exchange * = nullptr, ui32 = 0);
  line_buf *exchange(line_buf *, ui32 &);
  void flush();
  void read_headers(infile_base *);
  void restrict_input_resolution(ui32, ui32);
  void create();
  line_buf *pull(ui32 &);
  void close();

private:
  local::codestream *state;
};

}
#endif
