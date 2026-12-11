/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 * SPDX-License-Identifier: MPL-2.0
 */
#include <cstdio>
#include <exception>

#include "ojph_codestream.h"
#include "ojph_file.h"
#include "ojph_mem.h"
#include "ojph_params.h"

static const unsigned width = 67, height = 39, depth = 12;

static int sample(unsigned x, unsigned y)
{
  return (x * 37 + y * 131 + x * y) & ((1 << depth) - 1);
}

static bool roundtrip()
{
  ojph::mem_outfile output;
  ojph::codestream encoder;
  auto siz = encoder.access_siz();
  siz.set_image_extent(ojph::point(width, height));
  siz.set_tile_size(ojph::size(35, 21));
  siz.set_num_components(1);
  siz.set_component(0, ojph::point(1, 1), depth, false);
  auto cod = encoder.access_cod();
  cod.set_reversible(true);
  cod.set_num_decomposition(2);
  encoder.set_planar(true);
  output.open();
  encoder.write_headers(&output);
  ojph::ui32 component = 0;
  auto *line = encoder.exchange(nullptr, component);
  for (unsigned y = 0; y < height; ++y) {
    if (!line || component != 0) return false;
    for (unsigned x = 0; x < width; ++x) line->i32[x] = sample(x, y);
    line = encoder.exchange(line, component);
  }
  encoder.flush();
  if (output.tell() < 4) return false;
  const auto *bytes = output.get_data();
  if (bytes[0] != 0xff || bytes[1] != 0x4f) return false;

  ojph::mem_infile input;
  input.open(bytes, static_cast<size_t>(output.tell()));
  ojph::codestream decoder;
  decoder.read_headers(&input);
  auto decoded = decoder.access_siz();
  if (decoded.get_num_components() != 1 || decoded.get_bit_depth(0) != depth ||
      decoded.get_recon_width(0) != width || decoded.get_recon_height(0) != height ||
      !decoder.access_cod().is_reversible()) return false;
  decoder.set_planar(true);
  decoder.create();
  for (unsigned y = 0; y < height; ++y) {
    line = decoder.pull(component);
    if (!line || component != 0) return false;
    for (unsigned x = 0; x < width; ++x)
      if (line->i32[x] != sample(x, y)) return false;
  }
  decoder.close();
  encoder.close();
  return true;
}

int main()
{
  try {
    if (roundtrip()) {
      std::puts("libopenjph ABI: tiled 12-bit HTJ2K lossless round trip passed");
      return 0;
    }
    std::fputs("libopenjph ABI: decoded samples or metadata differ\n", stderr);
  } catch (const std::exception &error) {
    std::fprintf(stderr, "libopenjph ABI: %s\n", error.what());
  }
  return 1;
}
