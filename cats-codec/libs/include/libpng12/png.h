/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_LIBPNG12_ABI_H
#define CATS_LIBPNG12_ABI_H

#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PNG_LIBPNG_VER_STRING "1.2.57"
#define png_jmpbuf(png) ((png)->jmpbuf)

typedef unsigned long png_uint_32;
typedef uint16_t png_uint_16;
typedef uint8_t png_byte, *png_bytep, **png_bytepp;
typedef long png_int_32;
typedef const char *png_const_charp;
typedef void *png_voidp;
typedef FILE *png_FILE_p;
typedef struct png_color_struct { png_byte red, green, blue; } png_color, *png_colorp;

typedef struct png_color_16_struct {
  png_byte index;
  png_uint_16 red, green, blue, gray;
} png_color_16, *png_color_16p;

typedef struct png_color_8_struct {
  png_byte red, green, blue, gray, alpha;
} png_color_8, *png_color_8p;

typedef struct png_text_struct {
  int compression;
  char *key, *text;
  size_t text_length;
} png_text, *png_textp;

enum {
  PNG_TEXT_COMPRESSION_NONE = -1, PNG_TEXT_COMPRESSION_zTXt = 0,
  PNG_COLOR_TYPE_GRAY = 0, PNG_COLOR_TYPE_GRAY_ALPHA = 4,
  PNG_COLOR_TYPE_RGB = 2, PNG_COLOR_TYPE_PALETTE = 3, PNG_COLOR_TYPE_RGB_ALPHA = 6,
  PNG_COMPRESSION_TYPE_DEFAULT = 0, PNG_FILTER_TYPE_DEFAULT = 0, PNG_INTERLACE_NONE = 0,
  PNG_INTERLACE_ADAM7 = 1, PNG_FILLER_BEFORE = 0, PNG_FILLER_AFTER = 1,
  PNG_OFFSET_PIXEL = 0, PNG_OFFSET_MICROMETER = 1,
  PNG_RESOLUTION_UNKNOWN = 0, PNG_RESOLUTION_METER = 1,
  PNG_INFO_gAMA = 1, PNG_INFO_sBIT = 2, PNG_INFO_PLTE = 8,
  PNG_INFO_tRNS = 16, PNG_INFO_pHYs = 128, PNG_INFO_oFFs = 256
};

typedef struct png_struct_def png_struct, *png_structp, **png_structpp;
typedef void (*png_error_ptr)(png_structp, png_const_charp);
typedef void (*png_rw_ptr)(png_structp, png_bytep, size_t);
typedef void (*png_flush_ptr)(png_structp);

/* This prefix is shared with 1.2 callers. In particular, png_jmpbuf is a macro. */
struct png_struct_def {
  jmp_buf jmpbuf;
  png_error_ptr error_fn, warning_fn;
  png_voidp error_ptr;
};

typedef struct png_info_struct {
  png_uint_32 width, height, valid, rowbytes;
  png_colorp palette;
  png_uint_16 num_palette, num_trans;
  png_byte bit_depth, color_type, compression_type, filter_type, interlace_type;
  png_byte channels, pixel_depth, spare_byte, signature[8];
} png_info, *png_infop, **png_infopp;

png_structp png_create_write_struct(png_const_charp version, png_voidp context,
                                   png_error_ptr error, png_error_ptr warning);
png_structp png_create_read_struct(png_const_charp version, png_voidp context,
                                  png_error_ptr error, png_error_ptr warning);
png_infop png_create_info_struct(png_structp png);
void png_destroy_read_struct(png_structpp png, png_infopp info, png_infopp end);
void png_set_error_fn(png_structp png, png_voidp context, png_error_ptr error, png_error_ptr warning);
void png_set_read_fn(png_structp png, png_voidp context, png_rw_ptr read);
void png_set_write_fn(png_structp png, png_voidp context, png_rw_ptr write, png_flush_ptr flush);
png_voidp png_get_io_ptr(png_structp png);
void png_set_sig_bytes(png_structp png, int count);
void png_read_info(png_structp png, png_infop info);
void png_read_update_info(png_structp png, png_infop info);
void png_read_image(png_structp png, png_bytepp rows);
void png_read_end(png_structp png, png_infop info);
void png_set_expand(png_structp png);
void png_set_gray_to_rgb(png_structp png);
void png_set_invert_mono(png_structp png);
void png_set_packing(png_structp png);
void png_set_packswap(png_structp png);
void png_set_strip_16(png_structp png);
void png_set_filler(png_structp png, png_uint_32 filler, int flags);
void png_set_gamma(png_structp png, double screen_gamma, double file_gamma);
png_uint_32 png_get_IHDR(png_structp png, png_infop info, png_uint_32 *width,
                         png_uint_32 *height, int *depth, int *color, int *interlace,
                         int *compression, int *filter);
png_uint_32 png_get_PLTE(png_structp png, png_infop info, png_colorp *palette, int *count);
png_uint_32 png_get_tRNS(png_structp png, png_infop info, png_bytepp alpha,
                         int *count, png_color_16p *color);
png_uint_32 png_get_gAMA(png_structp png, png_infop info, double *gamma);
png_uint_32 png_get_text(png_structp png, png_infop info, png_textp *text, int *count);
png_uint_32 png_get_image_width(png_structp png, png_infop info);
png_uint_32 png_get_image_height(png_structp png, png_infop info);
png_uint_32 png_get_rowbytes(png_structp png, png_infop info);
png_uint_32 png_get_valid(png_structp png, png_infop info, png_uint_32 flag);
png_byte png_get_channels(png_structp png, png_infop info);
png_uint_32 png_get_x_pixels_per_meter(png_structp png, png_infop info);
png_uint_32 png_get_y_pixels_per_meter(png_structp png, png_infop info);
void png_set_gAMA(png_structp png, png_infop info, double gamma);
void png_set_oFFs(png_structp png, png_infop info, png_int_32 x, png_int_32 y, int unit);
void png_set_pHYs(png_structp png, png_infop info, png_uint_32 x, png_uint_32 y, int unit);
void png_set_sBIT(png_structp png, png_infop info, png_color_8p bits);
void png_set_tRNS(png_structp png, png_infop info, png_bytep alpha, int count, png_color_16p color);
void png_set_text(png_structp png, png_infop info, png_textp text, int count);
void png_destroy_write_struct(png_structpp png, png_infopp info);
void png_error(png_structp png, png_const_charp message);
png_voidp png_get_error_ptr(png_structp png);
void png_init_io(png_structp png, png_FILE_p file);
void png_set_IHDR(png_structp png, png_infop info, png_uint_32 width, png_uint_32 height,
                  int depth, int color, int interlace, int compression, int filter);
void png_set_PLTE(png_structp png, png_infop info, png_colorp palette, int count);
void png_set_bgr(png_structp png);
void png_set_compression_level(png_structp png, int level);
void png_set_compression_mem_level(png_structp png, int level);
void png_set_compression_strategy(png_structp png, int strategy);
void png_set_compression_window_bits(png_structp png, int bits);
void png_set_compression_method(png_structp png, int method);
void png_set_compression_buffer_size(png_structp png, png_uint_32 size);
void png_write_info(png_structp png, png_infop info);
void png_write_row(png_structp png, png_bytep row);
void png_write_rows(png_structp png, png_bytepp rows, png_uint_32 count);
void png_write_image(png_structp png, png_bytepp rows);
void png_write_chunk(png_structp png, png_bytep chunk, png_bytep data, size_t length);
void png_write_end(png_structp png, png_infop info);

#ifdef __cplusplus
}
#endif
#endif
