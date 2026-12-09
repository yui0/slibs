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
typedef uint8_t png_byte, *png_bytep;
typedef const char *png_const_charp;
typedef void *png_voidp;
typedef FILE *png_FILE_p;
typedef struct png_color_struct { png_byte red, green, blue; } png_color, *png_colorp;

enum {
  PNG_COLOR_TYPE_RGB = 2, PNG_COLOR_TYPE_PALETTE = 3, PNG_COLOR_TYPE_RGB_ALPHA = 6,
  PNG_COMPRESSION_TYPE_DEFAULT = 0, PNG_FILTER_TYPE_DEFAULT = 0, PNG_INTERLACE_NONE = 0,
  PNG_INFO_PLTE = 8
};

typedef struct png_struct_def png_struct, *png_structp, **png_structpp;
typedef void (*png_error_ptr)(png_structp, png_const_charp);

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
png_infop png_create_info_struct(png_structp png);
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
void png_write_end(png_structp png, png_infop info);

#ifdef __cplusplus
}
#endif
#endif
