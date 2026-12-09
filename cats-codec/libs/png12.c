/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <libpng12/png.h>
#include "cats_png.h"

typedef struct {
  png_struct abi;
  FILE *file;
  uint8_t *pixels;
  uint8_t palette[768];
  size_t stride, output_size, scratch_size;
  uint32_t rows, width, height;
  unsigned channels, num_palette;
  int bgr, finished;
} CatsPngWriter;

static CatsPngWriter *writer(png_structp png)
{
  return (CatsPngWriter *)png;
}

void png_error(png_structp png, png_const_charp message)
{
  if (png && png->error_fn)
    png->error_fn(png, message);
  fprintf(stderr, "libpng12: %s\n", message);
  static const unsigned char unset[sizeof(jmp_buf)];
  if (png && memcmp(png_jmpbuf(png), unset, sizeof unset))
    longjmp(png_jmpbuf(png), 1);
  abort();
}

png_structp png_create_write_struct(png_const_charp version, png_voidp context,
                                   png_error_ptr error, png_error_ptr warning)
{
  if (!version || strncmp(version, "1.2.", 4))
    return NULL;
  CatsPngWriter *w = calloc(1, sizeof *w);
  if (!w)
    return NULL;
  w->abi.error_fn = error;
  w->abi.warning_fn = warning;
  w->abi.error_ptr = context;
  return &w->abi;
}

png_infop png_create_info_struct(png_structp png)
{
  return png ? calloc(1, sizeof(png_info)) : NULL;
}

void png_destroy_write_struct(png_structpp png, png_infopp info)
{
  if (info && *info) {
    free((*info)->palette);
    free(*info);
    *info = NULL;
  }
  if (png && *png) {
    free(writer(*png)->pixels);
    free(*png);
    *png = NULL;
  }
}

void png_init_io(png_structp png, png_FILE_p file)
{
  writer(png)->file = file;
}

png_voidp png_get_error_ptr(png_structp png)
{
  return png ? png->error_ptr : NULL;
}

void png_set_IHDR(png_structp png, png_infop info, png_uint_32 width,
                  png_uint_32 height, int depth, int color, int interlace,
                  int compression, int filter)
{
  if (!info || !width || !height || width > UINT32_MAX || height > UINT32_MAX || depth != 8 ||
      (color != PNG_COLOR_TYPE_PALETTE && color != PNG_COLOR_TYPE_RGB &&
       color != PNG_COLOR_TYPE_RGB_ALPHA) ||
      interlace || compression || filter)
    png_error(png, "unsupported PNG header");
  info->width = width;
  info->height = height;
  info->bit_depth = depth;
  info->color_type = color;
  info->channels = color == PNG_COLOR_TYPE_PALETTE ? 1 :
                   color == PNG_COLOR_TYPE_RGB ? 3 : 4;
  info->pixel_depth = info->channels * 8;
  info->rowbytes = width * info->channels;
}

void png_set_PLTE(png_structp png, png_infop info, png_colorp palette, int count)
{
  if (!info || !palette || count < 1 || count > 256)
    png_error(png, "invalid palette");
  png_colorp copy = malloc((size_t)count * sizeof *copy);
  if (!copy)
    png_error(png, "out of memory");
  memcpy(copy, palette, (size_t)count * sizeof *copy);
  free(info->palette);
  info->palette = copy;
  info->num_palette = count;
  info->valid |= PNG_INFO_PLTE;
}

void png_set_bgr(png_structp png)
{
  writer(png)->bgr = 1;
}

/* CATS chooses its DEFLATE parameters. Accept the settings used by DOSBox. */
void png_set_compression_level(png_structp png, int level)
{
  if (level != -1 && level != 9)
    png_error(png, "unsupported compression level");
}

void png_set_compression_mem_level(png_structp png, int level)
{
  if (level != 8)
    png_error(png, "unsupported compression memory level");
}

void png_set_compression_strategy(png_structp png, int strategy)
{
  if (strategy != 0) /* DEFLATE default strategy */
    png_error(png, "unsupported compression strategy");
}

void png_set_compression_window_bits(png_structp png, int bits)
{
  if (bits != 15)
    png_error(png, "unsupported compression window");
}

void png_set_compression_method(png_structp png, int method)
{
  if (method != 8) /* DEFLATE method */
    png_error(png, "unsupported compression method");
}

void png_set_compression_buffer_size(png_structp png, png_uint_32 size)
{
  if (!size)
    png_error(png, "invalid compression buffer size");
}

void png_write_info(png_structp png, png_infop info)
{
  CatsPngWriter *w = writer(png);
  if (w->pixels || w->finished || !w->file || !info || !info->channels)
    png_error(png, "invalid PNG writer state");
  if (info->color_type == PNG_COLOR_TYPE_PALETTE) {
    if (!info->palette)
      png_error(png, "palette is missing");
    w->output_size = cats_native_png_indexed_bound(info->width, info->height, 8, 0);
    w->scratch_size = cats_native_png_indexed_scratch_bound(info->width, info->height, 8, 0);
  } else {
    w->output_size = cats_native_png_deflate_bound(info->width, info->height, info->channels);
    w->scratch_size = cats_native_png_deflate_scratch_bound(info->width, info->height, info->channels);
  }
  if (!w->output_size || !w->scratch_size)
    png_error(png, "unsupported PNG dimensions");
  w->stride = (size_t)info->width * info->channels;
  w->pixels = malloc(w->stride * info->height);
  if (!w->pixels)
    png_error(png, "out of memory");
  w->width = info->width;
  w->height = info->height;
  w->channels = info->channels;
  w->num_palette = info->num_palette;
  for (unsigned i = 0; i < info->num_palette; i++) {
    w->palette[3 * i] = info->palette[i].red;
    w->palette[3 * i + 1] = info->palette[i].green;
    w->palette[3 * i + 2] = info->palette[i].blue;
  }
}

void png_write_row(png_structp png, png_bytep row)
{
  CatsPngWriter *w = writer(png);
  if (!w->pixels || !row || w->rows == w->height)
    png_error(png, "unexpected PNG row");
  uint8_t *out = w->pixels + w->rows++ * w->stride;
  memcpy(out, row, w->stride);
  if (w->bgr && w->channels >= 3) {
    for (size_t i = 0; i < w->stride; i += w->channels) {
      out[i] = row[i + 2];
      out[i + 2] = row[i];
    }
  }
}

void png_write_end(png_structp png, png_infop info)
{
  (void)info;
  CatsPngWriter *w = writer(png);
  if (!w->pixels || w->rows != w->height)
    png_error(png, "incomplete PNG image");
  uint8_t *out = malloc(w->output_size);
  uint8_t *scratch = malloc(w->scratch_size);
  int32_t *hash = malloc(CATS_NATIVE_PNG_DEFLATE_HASH_SIZE * sizeof *hash);
  size_t used = 0;
  int result = CATS_NATIVE_PNG_NOSPACE;
  if (out && scratch && hash) {
    if (w->channels == 1) {
      result = cats_native_png_encode_indexed(w->pixels, w->stride, w->width, w->height,
          w->palette, w->num_palette, NULL, 0, 8, 0, out, w->output_size, &used,
          scratch, w->scratch_size, hash, CATS_NATIVE_PNG_DEFLATE_HASH_SIZE);
    } else {
      result = cats_native_png_encode_deflate(w->pixels, w->stride, w->width, w->height,
          w->channels, out, w->output_size, &used, scratch, w->scratch_size,
          hash, CATS_NATIVE_PNG_DEFLATE_HASH_SIZE);
    }
  }
  int written = !result && fwrite(out, 1, used, w->file) == used && !fflush(w->file);
  free(hash);
  free(scratch);
  free(out);
  if (!written)
    png_error(png, result ? "PNG encoding failed" : "PNG write failed");
  free(w->pixels);
  w->pixels = NULL;
  w->finished = 1;
}
