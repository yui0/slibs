/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#define _GNU_SOURCE
#include <dlfcn.h>
#include <png.h>
#include <pthread.h>
#include "cats_png.h"

typedef struct Png12 Png12;
typedef void (*Error12)(Png12 *, const char *);
typedef void (*Rw12)(Png12 *, png_bytep, size_t);
typedef void (*Flush12)(Png12 *);
typedef unsigned long UInt12;

/* Qt4 and DOSBox pass the address of the png_struct directly to setjmp. */
struct Png12 {
  jmp_buf jmpbuf;
  Error12 error_fn, warning_fn;
  void *error_ptr;
  png_structp backend;
  void *io_ptr;
  Rw12 read_fn, write_fn;
  Flush12 flush_fn;
  FILE *file;
  uint8_t *pixels;
  size_t stride, output_size, scratch_size;
  png_uint_32 rows, width, height;
  png_color palette[256];
  int channels, num_palette;
  int bgr, native_candidate, use_backend, native_write, finished;
};

/* The libpng 1.2 build used by Qt4 has the four-field text structure. */
typedef struct {
  int compression;
  char *key, *text;
  size_t text_length;
} Text12;

typedef struct {
  UInt12 width, height, valid, rowbytes;
  png_colorp palette;
  png_uint_16 num_palette, num_trans;
  png_byte bit_depth, color_type, compression_type, filter_type, interlace_type;
  png_byte channels, pixel_depth, spare_byte, signature[8];
  png_infop backend;
  Text12 *text;
} Info12;

/* Resolve by library and version because both ABIs use the same names. */
#define PNG16_FUNCTIONS(X) \
  X(png_create_info_struct) \
  X(png_create_read_struct) \
  X(png_create_write_struct) \
  X(png_destroy_read_struct) \
  X(png_destroy_write_struct) \
  X(png_get_IHDR) \
  X(png_get_PLTE) \
  X(png_get_channels) \
  X(png_get_error_ptr) \
  X(png_get_gAMA) \
  X(png_get_image_height) \
  X(png_get_image_width) \
  X(png_get_rowbytes) \
  X(png_get_tRNS) \
  X(png_get_text) \
  X(png_get_valid) \
  X(png_get_x_pixels_per_meter) \
  X(png_get_y_pixels_per_meter) \
  X(png_init_io) \
  X(png_read_end) \
  X(png_read_image) \
  X(png_read_info) \
  X(png_read_update_info) \
  X(png_set_IHDR) \
  X(png_set_PLTE) \
  X(png_set_bgr) \
  X(png_set_compression_buffer_size) \
  X(png_set_compression_level) \
  X(png_set_compression_mem_level) \
  X(png_set_compression_method) \
  X(png_set_compression_strategy) \
  X(png_set_compression_window_bits) \
  X(png_set_expand) \
  X(png_set_filler) \
  X(png_set_gAMA) \
  X(png_set_gamma) \
  X(png_set_gray_to_rgb) \
  X(png_set_interlace_handling) \
  X(png_set_invert_mono) \
  X(png_set_oFFs) \
  X(png_set_pHYs) \
  X(png_set_packing) \
  X(png_set_packswap) \
  X(png_set_read_fn) \
  X(png_set_sBIT) \
  X(png_set_sig_bytes) \
  X(png_set_strip_16) \
  X(png_set_tRNS) \
  X(png_set_text) \
  X(png_set_write_fn) \
  X(png_write_chunk) \
  X(png_write_end) \
  X(png_write_image) \
  X(png_write_info) \
  X(png_write_row) \
  X(png_write_rows)

#define DECLARE(name) static __typeof__(&name) backend_##name;
PNG16_FUNCTIONS(DECLARE)
#undef DECLARE

static pthread_once_t backend_once = PTHREAD_ONCE_INIT;
static int backend_ready;

static void load_backend(void)
{
  void *library = dlopen("libpng16.so.16", RTLD_LAZY | RTLD_LOCAL | RTLD_NOLOAD);
  if (!library)
    return;

#define LOAD(name) \
  backend_##name = (__typeof__(backend_##name))dlvsym(library, #name, "PNG16_0"); \
  if (!backend_##name) { dlclose(library); return; }
  PNG16_FUNCTIONS(LOAD)
#undef LOAD
  dlclose(library); /* The DT_NEEDED dependency keeps the library loaded. */
  backend_ready = 1;
}

#define EXPORT(result, name, args) \
  result legacy_##name args __asm__(#name); \
  result legacy_##name args

EXPORT(void, png_error, (Png12 *png, const char *message))
{
  if (png && png->error_fn)
    png->error_fn(png, message);
  fprintf(stderr, "libpng12: %s\n", message);
  static const unsigned char unset[sizeof(jmp_buf)];
  if (png && memcmp(png->jmpbuf, unset, sizeof unset))
    longjmp(png->jmpbuf, 1);
  abort();
}

static void backend_error(png_structp backend, const char *message)
{
  legacy_png_error(backend_png_get_error_ptr(backend), message);
}

static void backend_warning(png_structp backend, const char *message)
{
  Png12 *png = backend_png_get_error_ptr(backend);
  if (png->warning_fn)
    png->warning_fn(png, message);
  else
    fprintf(stderr, "libpng12 warning: %s\n", message);
}

EXPORT(void, png_set_error_fn,
       (Png12 *png, void *context, Error12 error, Error12 warning))
{
  if (png) {
    png->error_ptr = context;
    png->error_fn = error;
    png->warning_fn = warning;
  }
}

static Png12 *create(const char *version, void *context, Error12 error,
                     Error12 warning, int reading)
{
  if (!version || strncmp(version, "1.2.", 4))
    return NULL;
  pthread_once(&backend_once, load_backend);
  if (!backend_ready)
    return NULL;
  Png12 *png = calloc(1, sizeof *png);
  if (!png)
    return NULL;
  legacy_png_set_error_fn(png, context, error, warning);
  png->backend = reading
      ? backend_png_create_read_struct(PNG_LIBPNG_VER_STRING, png, backend_error, backend_warning)
      : backend_png_create_write_struct(PNG_LIBPNG_VER_STRING, png, backend_error, backend_warning);
  if (!png->backend) {
    free(png);
    return NULL;
  }
  return png;
}

EXPORT(Png12 *, png_create_read_struct,
       (const char *version, void *context, Error12 error, Error12 warning))
{
  return create(version, context, error, warning, 1);
}

EXPORT(Png12 *, png_create_write_struct,
       (const char *version, void *context, Error12 error, Error12 warning))
{
  return create(version, context, error, warning, 0);
}

EXPORT(Info12 *, png_create_info_struct, (Png12 *png))
{
  Info12 *info = png ? calloc(1, sizeof *info) : NULL;
  if (info) {
    info->backend = backend_png_create_info_struct(png->backend);
    if (!info->backend) {
      free(info);
      return NULL;
    }
  }
  return info;
}

static void free_info(Info12 **info)
{
  if (info && *info) {
    free((*info)->text);
    free(*info);
    *info = NULL;
  }
}

EXPORT(void, png_destroy_read_struct, (Png12 **png, Info12 **info, Info12 **end))
{
  Png12 *p = png ? *png : NULL;
  if (!p)
    return;
  backend_png_destroy_read_struct(&p->backend,
      info && *info ? &(*info)->backend : NULL, end && *end ? &(*end)->backend : NULL);
  free_info(info);
  free_info(end);
  free(p);
  *png = NULL;
}

EXPORT(void, png_destroy_write_struct, (Png12 **png, Info12 **info))
{
  Png12 *p = png ? *png : NULL;
  if (!p)
    return;
  backend_png_destroy_write_struct(&p->backend, info && *info ? &(*info)->backend : NULL);
  free_info(info);
  free(p->pixels);
  free(p);
  *png = NULL;
}

EXPORT(void *, png_get_error_ptr, (Png12 *png))
{
  return png ? png->error_ptr : NULL;
}

EXPORT(void *, png_get_io_ptr, (Png12 *png))
{
  return png ? png->io_ptr : NULL;
}

EXPORT(void, png_init_io, (Png12 *png, FILE *file))
{
  backend_png_init_io(png->backend, file);
  png->file = file;
  png->io_ptr = file;
}

static void read_callback(png_structp backend, png_bytep bytes, size_t length)
{
  Png12 *png = backend_png_get_error_ptr(backend);
  png->read_fn(png, bytes, length);
}

static void write_callback(png_structp backend, png_bytep bytes, size_t length)
{
  Png12 *png = backend_png_get_error_ptr(backend);
  png->write_fn(png, bytes, length);
}

static void flush_callback(png_structp backend)
{
  Png12 *png = backend_png_get_error_ptr(backend);
  png->flush_fn(png);
}

EXPORT(void, png_set_read_fn, (Png12 *png, void *context, Rw12 read))
{
  png->io_ptr = context;
  png->read_fn = read;
  backend_png_set_read_fn(png->backend, context, read ? read_callback : NULL);
}

EXPORT(void, png_set_write_fn, (Png12 *png, void *context, Rw12 write, Flush12 flush))
{
  png->use_backend = 1;
  png->io_ptr = context;
  png->write_fn = write;
  png->flush_fn = flush;
  backend_png_set_write_fn(png->backend, context,
      write ? write_callback : NULL, flush ? flush_callback : NULL);
}

EXPORT(UInt12, png_get_IHDR, (Png12 *png, Info12 *info, UInt12 *width, UInt12 *height,
                             int *depth, int *color, int *interlace, int *compression,
                             int *filter))
{
  png_uint_32 w, h;
  if (!png || !info ||
      !backend_png_get_IHDR(png->backend, info->backend, &w, &h, depth, color,
                            interlace, compression, filter))
    return 0;
  if (width)
    *width = w;
  if (height)
    *height = h;
  return 1;
}

static void update_info(Png12 *png, Info12 *info)
{
  int depth, color, interlace, compression, filter;
  if (!legacy_png_get_IHDR(png, info, &info->width, &info->height, &depth, &color,
                           &interlace, &compression, &filter))
    return;
  info->bit_depth = depth;
  info->color_type = color;
  info->interlace_type = interlace;
  info->compression_type = compression;
  info->filter_type = filter;
  info->valid = backend_png_get_valid(png->backend, info->backend, PNG_UINT_32_MAX);
  info->channels = backend_png_get_channels(png->backend, info->backend);
  info->pixel_depth = info->channels * depth;
  info->rowbytes = backend_png_get_rowbytes(png->backend, info->backend);
  int count;
  info->palette = NULL;
  info->num_palette = backend_png_get_PLTE(png->backend, info->backend, &info->palette, &count)
      ? count : 0;
}

EXPORT(void, png_set_IHDR, (Png12 *png, Info12 *info, UInt12 width, UInt12 height,
                            int depth, int color, int interlace, int compression, int filter))
{
  if (width > PNG_UINT_31_MAX || height > PNG_UINT_31_MAX)
    legacy_png_error(png, "invalid PNG dimensions");
  backend_png_set_IHDR(png->backend, info->backend, width, height, depth, color,
                       interlace, compression, filter);
  update_info(png, info);
}

EXPORT(void, png_set_PLTE, (Png12 *png, Info12 *info, png_colorp palette, int count))
{
  backend_png_set_PLTE(png->backend, info->backend, palette, count);
  update_info(png, info);
}

EXPORT(void, png_read_info, (Png12 *png, Info12 *info))
{
  backend_png_read_info(png->backend, info->backend);
  update_info(png, info);
}

EXPORT(void, png_read_update_info, (Png12 *png, Info12 *info))
{
  /* Qt4 uses png_read_image even for Adam7, without setting up the passes. */
  backend_png_set_interlace_handling(png->backend);
  backend_png_read_update_info(png->backend, info->backend);
  update_info(png, info);
}

EXPORT(void, png_read_image, (Png12 *png, png_bytepp rows))
{
  backend_png_read_image(png->backend, rows);
}

EXPORT(void, png_read_end, (Png12 *png, Info12 *info))
{
  backend_png_read_end(png->backend, info ? info->backend : NULL);
}

EXPORT(void, png_set_text, (Png12 *png, Info12 *info, const Text12 *text, int count))
{
  png->use_backend = 1;
  for (int i = 0; i < count; i++) {
    png_text entry = {
      .compression = text[i].compression,
      .key = text[i].key,
      .text = text[i].text,
      .text_length = text[i].text_length,
    };
    backend_png_set_text(png->backend, info->backend, &entry, 1);
  }
}

EXPORT(UInt12, png_get_text, (Png12 *png, Info12 *info, Text12 **text, int *count))
{
  png_textp entries = NULL;
  int n = 0;
  backend_png_get_text(png->backend, info->backend, &entries, &n);
  if (text) {
    free(info->text);
    info->text = NULL;
    if (n) {
      info->text = calloc((size_t)n, sizeof *info->text);
      if (!info->text)
        legacy_png_error(png, "out of memory");
      for (int i = 0; i < n; i++) {
        info->text[i] = (Text12){entries[i].compression, entries[i].key, entries[i].text,
                                entries[i].text_length};
      }
    }
    *text = info->text;
  }
  if (count)
    *count = n;
  return n;
}

EXPORT(void, png_set_bgr, (Png12 *png))
{
  png->bgr = 1;
  backend_png_set_bgr(png->backend);
}

#define SET_TRANSFORM(name) \
  EXPORT(void, name, (Png12 *png)) { \
    png->use_backend = 1; \
    backend_##name(png->backend); \
  }

SET_TRANSFORM(png_set_expand)
SET_TRANSFORM(png_set_gray_to_rgb)
SET_TRANSFORM(png_set_invert_mono)
SET_TRANSFORM(png_set_packing)
SET_TRANSFORM(png_set_packswap)
SET_TRANSFORM(png_set_strip_16)

#define SET_COMPRESSION(name, type, cats_setting) \
  EXPORT(void, name, (Png12 *png, type value)) { \
    if (!(cats_setting)) \
      png->use_backend = 1; \
    backend_##name(png->backend, value); \
  }

EXPORT(void, png_set_compression_buffer_size, (Png12 *png, UInt12 size))
{
  /* DOSBox selects its screenshot buffer explicitly before writing headers. */
  png->native_candidate = size == 8192;
  backend_png_set_compression_buffer_size(png->backend, size);
}
SET_COMPRESSION(png_set_compression_level, int, value == -1 || value == 9)
SET_COMPRESSION(png_set_compression_mem_level, int, value == 8)
SET_COMPRESSION(png_set_compression_strategy, int, value == 0)
SET_COMPRESSION(png_set_compression_window_bits, int, value == 15)
SET_COMPRESSION(png_set_compression_method, int, value == 8)

#define GET_INFO(result, name, args, call) \
  EXPORT(result, name, args) { \
    return png && info ? backend_##name call : 0; \
  }

#define GET_VALUE(result, name) \
  GET_INFO(result, name, (Png12 *png, Info12 *info), (png->backend, info->backend))

GET_VALUE(png_byte, png_get_channels)
GET_VALUE(UInt12, png_get_image_height)
GET_VALUE(UInt12, png_get_image_width)
GET_VALUE(UInt12, png_get_rowbytes)
GET_VALUE(UInt12, png_get_x_pixels_per_meter)
GET_VALUE(UInt12, png_get_y_pixels_per_meter)
GET_INFO(UInt12, png_get_valid, (Png12 *png, Info12 *info, UInt12 flag),
         (png->backend, info->backend, flag))
GET_INFO(UInt12, png_get_PLTE, (Png12 *png, Info12 *info, png_colorp *palette, int *count),
         (png->backend, info->backend, palette, count))
GET_INFO(UInt12, png_get_tRNS,
         (Png12 *png, Info12 *info, png_bytepp alpha, int *count, png_color_16p *color),
         (png->backend, info->backend, alpha, count, color))
GET_INFO(UInt12, png_get_gAMA, (Png12 *png, Info12 *info, double *gamma),
         (png->backend, info->backend, gamma))

#define SET_INFO(name, args, call) \
  EXPORT(void, name, args) { \
    png->use_backend = 1; \
    backend_##name call; \
  }

SET_INFO(png_set_gAMA, (Png12 *png, Info12 *info, double gamma),
         (png->backend, info->backend, gamma))
SET_INFO(png_set_oFFs, (Png12 *png, Info12 *info, long x, long y, int unit),
         (png->backend, info->backend, x, y, unit))
SET_INFO(png_set_pHYs, (Png12 *png, Info12 *info, UInt12 x, UInt12 y, int unit),
         (png->backend, info->backend, x, y, unit))
SET_INFO(png_set_sBIT, (Png12 *png, Info12 *info, png_color_8p bits),
         (png->backend, info->backend, bits))
SET_INFO(png_set_tRNS, (Png12 *png, Info12 *info, png_bytep alpha, int count, png_color_16p color),
         (png->backend, info->backend, alpha, count, color))
SET_INFO(png_set_filler, (Png12 *png, UInt12 filler, int flags), (png->backend, filler, flags))
SET_INFO(png_set_gamma, (Png12 *png, double screen, double image), (png->backend, screen, image))

EXPORT(void, png_set_sig_bytes, (Png12 *png, int count))
{
  backend_png_set_sig_bytes(png->backend, count);
}

EXPORT(void, png_write_chunk, (Png12 *png, png_bytep chunk, png_bytep data, size_t length))
{
  if (png->native_write)
    legacy_png_error(png, "custom chunk after native PNG write started");
  png->use_backend = 1;
  backend_png_write_chunk(png->backend, chunk, data, length);
}

EXPORT(void, png_write_info, (Png12 *w, Info12 *info))
{
  if (w->native_write || w->finished)
    legacy_png_error(w, "invalid PNG writer state");
  if (!w->native_candidate || w->use_backend || !w->file || info->bit_depth != 8 || info->interlace_type ||
      (info->color_type != PNG_COLOR_TYPE_PALETTE && info->color_type != PNG_COLOR_TYPE_RGB &&
       info->color_type != PNG_COLOR_TYPE_RGB_ALPHA)) {
    backend_png_write_info(w->backend, info->backend);
    return;
  }
  if (info->color_type == PNG_COLOR_TYPE_PALETTE) {
    if (!info->palette)
      legacy_png_error(w, "palette is missing");
    w->output_size = cats_native_png_indexed_bound(info->width, info->height, 8, 0);
    w->scratch_size = cats_native_png_indexed_scratch_bound(info->width, info->height, 8, 0);
  } else {
    w->output_size = cats_native_png_deflate_bound(info->width, info->height, info->channels);
    w->scratch_size = cats_native_png_deflate_scratch_bound(info->width, info->height, info->channels);
  }
  if (!w->output_size || !w->scratch_size) {
    backend_png_write_info(w->backend, info->backend);
    return;
  }
  w->stride = info->rowbytes;
  if (w->stride > SIZE_MAX / info->height)
    legacy_png_error(w, "unsupported PNG dimensions");
  w->pixels = malloc(w->stride * info->height);
  if (!w->pixels)
    legacy_png_error(w, "out of memory");
  w->native_write = 1;
  w->width = info->width;
  w->height = info->height;
  w->channels = info->channels;
  w->num_palette = info->num_palette;
  if (w->num_palette)
    memcpy(w->palette, info->palette, w->num_palette * sizeof *w->palette);
}

EXPORT(void, png_write_row, (Png12 *w, png_bytep row))
{
  if (!w->native_write) {
    backend_png_write_row(w->backend, row);
    return;
  }
  if (!w->pixels || !row || w->rows == w->height)
    legacy_png_error(w, "unexpected PNG row");
  uint8_t *out = w->pixels + w->rows++ * w->stride;
  memcpy(out, row, w->stride);
  if (w->bgr && w->channels >= 3) {
    for (size_t i = 0; i < w->stride; i += w->channels) {
      out[i] = row[i + 2];
      out[i + 2] = row[i];
    }
  }
}

EXPORT(void, png_write_rows, (Png12 *w, png_bytepp rows, UInt12 count))
{
  if (!w->native_write) {
    backend_png_write_rows(w->backend, rows, count);
    return;
  }
  for (UInt12 i = 0; i < count; i++)
    legacy_png_write_row(w, rows[i]);
}

EXPORT(void, png_write_image, (Png12 *w, png_bytepp rows))
{
  if (w->native_write)
    legacy_png_write_rows(w, rows, w->height);
  else
    backend_png_write_image(w->backend, rows);
}

EXPORT(void, png_write_end, (Png12 *w, Info12 *info))
{
  if (!w->native_write) {
    backend_png_write_end(w->backend, info ? info->backend : NULL);
    return;
  }
  if (!w->pixels || w->rows != w->height)
    legacy_png_error(w, "incomplete PNG image");
  uint8_t *out = malloc(w->output_size);
  uint8_t *scratch = malloc(w->scratch_size);
  int32_t *hash = malloc(CATS_NATIVE_PNG_DEFLATE_HASH_SIZE * sizeof *hash);
  size_t used = 0;
  int result = CATS_NATIVE_PNG_NOSPACE;
  if (out && scratch && hash) {
    if (w->channels == 1) {
      result = cats_native_png_encode_indexed(w->pixels, w->stride, w->width, w->height,
          (const uint8_t *)w->palette, w->num_palette, NULL, 0, 8, 0, out, w->output_size, &used,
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
    legacy_png_error(w, result ? "PNG encoding failed" : "PNG write failed");
  free(w->pixels);
  w->pixels = NULL;
  w->finished = 1;
}
