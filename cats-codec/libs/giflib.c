/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#include <gif_lib.h>
#include "cats_gif.h"

typedef struct {
  InputFunc input;
  OutputFunc output;
  bool screen, gif89, image, extension, ended;
  GifRecordType record;
  GifByteType block[256];
  GifPixelType *pixels;
  size_t position, count, total_pixels;
  unsigned min_bits;
} GifState;

static int gif_error(GifFileType *gif, int error)
{
  if (gif)
    gif->Error = error;
  return GIF_ERROR;
}

static GifFileType *gif_open(void *user, int *error, int no_mem)
{
  GifFileType *gif = calloc(1, sizeof *gif);
  GifState *state = calloc(1, sizeof *state);
  if (!gif || !state) {
    free(gif);
    free(state);
    if (error)
      *error = no_mem;
    return NULL;
  }
  if (error)
    *error = 0;
  gif->UserData = user;
  gif->Private = state;
  return gif;
}

int GifBitSize(int colors)
{
  int bits = 1;
  while (bits < 31 && ((uint32_t)1 << bits) < (uint32_t)(colors > 0 ? colors : 0))
    bits++;
  return bits;
}

ColorMapObject *GifMakeMapObject(int colors, const GifColorType *data)
{
  if (colors < 2 || colors > 256 || (colors & (colors - 1)))
    return NULL;
  ColorMapObject *map = calloc(1, sizeof *map);
  if (!map)
    return NULL;
  map->Colors = calloc((size_t)colors, sizeof *map->Colors);
  if (!map->Colors) {
    free(map);
    return NULL;
  }
  map->ColorCount = colors;
  map->BitsPerPixel = GifBitSize(colors);
  if (data)
    memcpy(map->Colors, data, (size_t)colors * sizeof *data);
  return map;
}

void GifFreeMapObject(ColorMapObject *map)
{
  if (map) {
    free(map->Colors);
    free(map);
  }
}

int GifAddExtensionBlock(int *count, ExtensionBlock **blocks, int function,
                         unsigned length, unsigned char data[])
{
  if (!count || !blocks || *count < 0 || *count >= 65536 || length > 255 ||
      (length && !data))
    return GIF_ERROR;
  uint8_t *copy = length ? malloc(length) : NULL;
  if (length && !copy)
    return GIF_ERROR;
  ExtensionBlock *grown = realloc(*blocks, ((size_t)*count + 1) * sizeof **blocks);
  if (!grown) {
    free(copy);
    return GIF_ERROR;
  }
  if (length)
    memcpy(copy, data, length);
  grown[(*count)++] = (ExtensionBlock){(int)length, copy, function};
  *blocks = grown;
  return GIF_OK;
}

void GifFreeExtensions(int *count, ExtensionBlock **blocks)
{
  for (int i = 0; i < *count; i++)
    free((*blocks)[i].Bytes);
  free(*blocks);
  *blocks = NULL;
  *count = 0;
}

void GifFreeSavedImages(GifFileType *gif)
{
  if (!gif || !gif->SavedImages)
    return;
  for (int i = 0; i < gif->ImageCount; i++) {
    SavedImage *saved = &gif->SavedImages[i];
    GifFreeMapObject(saved->ImageDesc.ColorMap);
    GifFreeExtensions(&saved->ExtensionBlockCount, &saved->ExtensionBlocks);
    free(saved->RasterBits);
  }
  free(gif->SavedImages);
  gif->SavedImages = NULL;
  gif->ImageCount = 0;
}

static void gif_free(GifFileType *gif)
{
  GifState *state = gif->Private;
  free(state->pixels);
  free(state);
  GifFreeMapObject(gif->SColorMap);
  GifFreeMapObject(gif->Image.ColorMap);
  GifFreeSavedImages(gif);
  GifFreeExtensions(&gif->ExtensionBlockCount, &gif->ExtensionBlocks);
  free(gif);
}

static int gif_read(GifFileType *gif, uint8_t *buf, size_t bytes)
{
  GifState *state = gif->Private;
  while (bytes) {
    int got = state->input(gif, buf, (int)bytes);
    if (got <= 0 || (size_t)got > bytes)
      return gif_error(gif, D_GIF_ERR_READ_FAILED);
    bytes -= (size_t)got;
    buf += got;
  }
  return GIF_OK;
}

static ColorMapObject *read_map(GifFileType *gif, unsigned flags, unsigned sort_bit)
{
  unsigned colors = 2u << (flags & 7u);
  ColorMapObject *map = GifMakeMapObject((int)colors, NULL);
  if (!map) {
    gif_error(gif, D_GIF_ERR_NOT_ENOUGH_MEM);
    return NULL;
  }
  if (!gif_read(gif, (uint8_t *)map->Colors, colors * sizeof *map->Colors)) {
    GifFreeMapObject(map);
    return NULL;
  }
  map->SortFlag = !!(flags & sort_bit);
  return map;
}

int DGifGetScreenDesc(GifFileType *gif)
{
  if (!gif)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!state->input || state->screen)
    return gif_error(gif, D_GIF_ERR_NOT_READABLE);
  uint8_t screen[7];
  if (!gif_read(gif, screen, sizeof screen))
    return GIF_ERROR;
  gif->SWidth = (int)cats_gif__get16_v1751(screen);
  gif->SHeight = (int)cats_gif__get16_v1751(screen + 2);
  gif->SColorResolution = 1 + ((screen[4] >> 4) & 7);
  gif->SBackGroundColor = screen[5];
  gif->AspectByte = screen[6];
  if (screen[4] & 0x80) {
    gif->SColorMap = read_map(gif, screen[4], 8);
    if (!gif->SColorMap)
      return GIF_ERROR;
  }
  state->screen = true;
  return GIF_OK;
}

GifFileType *DGifOpen(void *user, InputFunc read_func, int *error)
{
  if (!read_func) {
    if (error)
      *error = D_GIF_ERR_OPEN_FAILED;
    return NULL;
  }
  GifFileType *gif = gif_open(user, error, D_GIF_ERR_NOT_ENOUGH_MEM);
  if (!gif)
    return NULL;
  GifState *state = gif->Private;
  state->input = read_func;
  uint8_t signature[6];
  if (gif_read(gif, signature, sizeof signature)) {
    state->gif89 = !memcmp(signature, GIF89_STAMP, sizeof signature);
    if (state->gif89 || !memcmp(signature, GIF87_STAMP, sizeof signature)) {
      if (DGifGetScreenDesc(gif))
        return gif;
    } else {
      gif->Error = D_GIF_ERR_NOT_GIF_FILE;
    }
  }
  if (error)
    *error = gif->Error;
  gif_free(gif);
  return NULL;
}

int DGifCloseFile(GifFileType *gif, int *error)
{
  if (!gif || !((GifState *)gif->Private)->input) {
    if (error)
      *error = D_GIF_ERR_NOT_READABLE;
    return GIF_ERROR;
  }
  gif_free(gif);
  if (error)
    *error = 0;
  return GIF_OK;
}

const char *DGifGetGifVersion(GifFileType *gif)
{
  return gif && ((GifState *)gif->Private)->gif89 ? GIF89_STAMP : GIF87_STAMP;
}

int DGifGetRecordType(GifFileType *gif, GifRecordType *record)
{
  if (!gif || !record)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!state->input || state->image || state->pixels || state->extension || state->ended ||
      state->record != UNDEFINED_RECORD_TYPE)
    return gif_error(gif, D_GIF_ERR_WRONG_RECORD);
  uint8_t mark;
  *record = UNDEFINED_RECORD_TYPE;
  if (!gif_read(gif, &mark, 1))
    return GIF_ERROR;
  switch (mark) {
  case ',': *record = IMAGE_DESC_RECORD_TYPE; break;
  case '!': *record = EXTENSION_RECORD_TYPE; break;
  case ';': *record = TERMINATE_RECORD_TYPE; state->ended = true; break;
  default: return gif_error(gif, D_GIF_ERR_WRONG_RECORD);
  }
  state->record = *record;
  return GIF_OK;
}

int DGifGetImageHeader(GifFileType *gif)
{
  if (!gif)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (state->record != IMAGE_DESC_RECORD_TYPE)
    return gif_error(gif, D_GIF_ERR_WRONG_RECORD);
  uint8_t frame[9], code;
  if (!gif_read(gif, frame, sizeof frame))
    return GIF_ERROR;
  GifImageDesc image = {
    (int)cats_gif__get16_v1751(frame), (int)cats_gif__get16_v1751(frame + 2),
    (int)cats_gif__get16_v1751(frame + 4), (int)cats_gif__get16_v1751(frame + 6),
    !!(frame[8] & 0x40), NULL
  };
  if (!image.Width || !image.Height ||
      (size_t)image.Width * image.Height > CATS_GIF_MAX_PIXELS_V1751)
    return gif_error(gif, D_GIF_ERR_DATA_TOO_BIG);
  if (frame[8] & 0x80) {
    image.ColorMap = read_map(gif, frame[8], 0x20);
    if (!image.ColorMap)
      return GIF_ERROR;
  }
  if (!gif_read(gif, &code, 1) || code < 2 || code > 8) {
    GifFreeMapObject(image.ColorMap);
    return gif_error(gif, D_GIF_ERR_IMAGE_DEFECT);
  }
  GifFreeMapObject(gif->Image.ColorMap);
  gif->Image = image;
  state->min_bits = code;
  state->count = (size_t)image.Width * image.Height;
  state->position = 0;
  state->record = UNDEFINED_RECORD_TYPE;
  state->image = true;
  return GIF_OK;
}

int DGifGetImageDesc(GifFileType *gif)
{
  if (!DGifGetImageHeader(gif))
    return GIF_ERROR;
  if (gif->ImageCount >= (int)CATS_GIF_MAX_FRAMES_V1751)
    return gif_error(gif, D_GIF_ERR_DATA_TOO_BIG);
  GifImageDesc image = gif->Image;
  if (image.ColorMap) {
    image.ColorMap = GifMakeMapObject(image.ColorMap->ColorCount, image.ColorMap->Colors);
    if (!image.ColorMap)
      return gif_error(gif, D_GIF_ERR_NOT_ENOUGH_MEM);
    image.ColorMap->SortFlag = gif->Image.ColorMap->SortFlag;
  }
  SavedImage *images = realloc(gif->SavedImages, ((size_t)gif->ImageCount + 1) * sizeof *images);
  if (!images) {
    GifFreeMapObject(image.ColorMap);
    return gif_error(gif, D_GIF_ERR_NOT_ENOUGH_MEM);
  }
  images[gif->ImageCount++] = (SavedImage){ .ImageDesc = image };
  gif->SavedImages = images;
  return GIF_OK;
}

static int read_block(GifFileType *gif, GifByteType **data)
{
  GifState *state = gif->Private;
  if (!gif_read(gif, state->block, 1))
    return GIF_ERROR;
  if (!state->block[0]) {
    *data = NULL;
    return GIF_OK;
  }
  if (!gif_read(gif, state->block + 1, state->block[0]))
    return GIF_ERROR;
  *data = state->block;
  return GIF_OK;
}

int DGifGetCodeNext(GifFileType *gif, GifByteType **data)
{
  if (!gif || !data)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!state->image || state->pixels)
    return gif_error(gif, D_GIF_ERR_NO_IMAG_DSCR);
  if (!read_block(gif, data))
    return GIF_ERROR;
  if (!*data)
    state->image = false;
  return GIF_OK;
}

int DGifGetCode(GifFileType *gif, int *code, GifByteType **data)
{
  if (!gif || !code)
    return GIF_ERROR;
  *code = (int)((GifState *)gif->Private)->min_bits;
  return DGifGetCodeNext(gif, data);
}

int DGifGetExtensionNext(GifFileType *gif, GifByteType **data)
{
  if (!gif || !data)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!state->extension)
    return gif_error(gif, D_GIF_ERR_WRONG_RECORD);
  if (!read_block(gif, data))
    return GIF_ERROR;
  if (!*data)
    state->extension = false;
  return GIF_OK;
}

int DGifGetExtension(GifFileType *gif, int *code, GifByteType **data)
{
  if (!gif || !code)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (state->record != EXTENSION_RECORD_TYPE)
    return gif_error(gif, D_GIF_ERR_WRONG_RECORD);
  uint8_t label;
  if (!gif_read(gif, &label, 1))
    return GIF_ERROR;
  *code = label;
  state->record = UNDEFINED_RECORD_TYPE;
  state->extension = true;
  return DGifGetExtensionNext(gif, data);
}

static GifPixelType *load_raster(GifFileType *gif, bool deinterlace)
{
  GifState *state = gif->Private;
  ColorMapObject *map = gif->Image.ColorMap ? gif->Image.ColorMap : gif->SColorMap;
  cats_gif__buf_v1751 packed = {.limit = CATS_GIF_MAX_BYTES_V1751};
  GifByteType *block;
  GifPixelType *pixels = NULL;
  int error = D_GIF_ERR_IMAGE_DEFECT;
  if (!map) {
    gif->Error = D_GIF_ERR_NO_COLOR_MAP;
    return NULL;
  }
  do {
    if (!DGifGetCodeNext(gif, &block)) {
      error = gif->Error;
      goto done;
    }
    if (block && cats_gif__append_v1751(&packed, block + 1, *block)) {
      error = D_GIF_ERR_NOT_ENOUGH_MEM;
      goto done;
    }
  } while (block);
  pixels = malloc(state->count);
  if (!pixels) {
    error = D_GIF_ERR_NOT_ENOUGH_MEM;
  } else if (!cats_gif__unlzw_v1751(packed.p, packed.n, state->min_bits, (unsigned)map->ColorCount,
                                    pixels, (unsigned)gif->Image.Width, (unsigned)gif->Image.Height,
                                    deinterlace && gif->Image.Interlace)) {
    error = 0;
  }
done:
  free(packed.p);
  gif->Error = error;
  if (error) {
    free(pixels);
    return NULL;
  }
  return pixels;
}

int DGifGetLine(GifFileType *gif, GifPixelType *line, int length)
{
  if (!gif || !line || length < 0)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!length)
    length = gif->Image.Width;
  if ((!state->image && !state->pixels) || (size_t)length > state->count - state->position)
    return gif_error(gif, D_GIF_ERR_DATA_TOO_BIG);
  if (!state->pixels) {
    state->pixels = load_raster(gif, false);
    if (!state->pixels)
      return GIF_ERROR;
  }
  memcpy(line, state->pixels + state->position, (size_t)length);
  state->position += (size_t)length;
  if (state->position == state->count) {
    free(state->pixels);
    state->pixels = NULL;
  }
  return GIF_OK;
}

int DGifSlurp(GifFileType *gif)
{
  if (!gif)
    return GIF_ERROR;
  GifState *state = gif->Private;
  GifRecordType record;
  while (DGifGetRecordType(gif, &record)) {
    if (record == TERMINATE_RECORD_TYPE)
      return gif->ImageCount ? GIF_OK : gif_error(gif, D_GIF_ERR_NO_IMAG_DSCR);
    if (record == IMAGE_DESC_RECORD_TYPE) {
      if (!DGifGetImageDesc(gif))
        return GIF_ERROR;
      if (state->count > CATS_GIF_MAX_PIXELS_V1751 - state->total_pixels)
        return gif_error(gif, D_GIF_ERR_DATA_TOO_BIG);
      SavedImage *saved = &gif->SavedImages[gif->ImageCount - 1];
      saved->RasterBits = load_raster(gif, true);
      if (!saved->RasterBits)
        return GIF_ERROR;
      saved->ExtensionBlockCount = gif->ExtensionBlockCount;
      saved->ExtensionBlocks = gif->ExtensionBlocks;
      gif->ExtensionBlocks = NULL;
      gif->ExtensionBlockCount = 0;
      state->total_pixels += state->count;
    } else {
      GifByteType *block;
      int code;
      if (!DGifGetExtension(gif, &code, &block))
        return GIF_ERROR;
      while (block) {
        if (!GifAddExtensionBlock(&gif->ExtensionBlockCount, &gif->ExtensionBlocks,
                                  code, *block, block + 1))
          return gif_error(gif, D_GIF_ERR_NOT_ENOUGH_MEM);
        code = CONTINUE_EXT_FUNC_CODE;
        if (!DGifGetExtensionNext(gif, &block))
          return GIF_ERROR;
      }
    }
  }
  return GIF_ERROR;
}

GifFileType *EGifOpen(void *user, OutputFunc write_func, int *error)
{
  if (!write_func) {
    if (error)
      *error = E_GIF_ERR_OPEN_FAILED;
    return NULL;
  }
  GifFileType *gif = gif_open(user, error, E_GIF_ERR_NOT_ENOUGH_MEM);
  if (gif)
    ((GifState *)gif->Private)->output = write_func;
  return gif;
}

const char *EGifGetGifVersion(GifFileType *gif)
{
  return DGifGetGifVersion(gif);
}

void EGifSetGifVersion(GifFileType *gif, bool gif89)
{
  if (gif)
    ((GifState *)gif->Private)->gif89 = gif89;
}

static int gif_write(GifFileType *gif, const void *data, size_t bytes)
{
  GifState *state = gif->Private;
  if (!state->output || gif->Error == E_GIF_ERR_WRITE_FAILED)
    return GIF_ERROR;
  if (state->output(gif, data, (int)bytes) != (int)bytes)
    return gif_error(gif, E_GIF_ERR_WRITE_FAILED);
  return GIF_OK;
}

static bool valid_map(const ColorMapObject *map)
{
  return map && map->Colors && map->BitsPerPixel >= 1 && map->BitsPerPixel <= 8 &&
      map->ColorCount == (1 << map->BitsPerPixel);
}

int EGifPutScreenDesc(GifFileType *gif, int width, int height, int resolution, int bg,
                      const ColorMapObject *map)
{
  if (!gif)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (state->screen)
    return gif_error(gif, E_GIF_ERR_HAS_SCRN_DSCR);
  if (width < 1 || height < 1 || width > 65535 || height > 65535 ||
      resolution < 1 || resolution > 8 || bg < 0 || bg > 255 || (map && !valid_map(map)))
    return gif_error(gif, E_GIF_ERR_DATA_TOO_BIG);
  uint8_t desc[13];
  memcpy(desc, EGifGetGifVersion(gif), 6);
  cats_gif__put16_v1751(desc + 6, (unsigned)width);
  cats_gif__put16_v1751(desc + 8, (unsigned)height);
  desc[10] = (uint8_t)((resolution - 1) << 4);
  desc[11] = (uint8_t)bg;
  desc[12] = gif->AspectByte;
  if (map) {
    gif->SColorMap = GifMakeMapObject(map->ColorCount, map->Colors);
    if (!gif->SColorMap)
      return gif_error(gif, E_GIF_ERR_NOT_ENOUGH_MEM);
    gif->SColorMap->SortFlag = map->SortFlag;
    desc[10] |= (uint8_t)(0x80 | (map->SortFlag ? 8 : 0) | (map->BitsPerPixel - 1));
  }
  state->screen = true;
  gif->SWidth = width;
  gif->SHeight = height;
  gif->SBackGroundColor = bg;
  gif->SColorResolution = resolution;
  return gif_write(gif, desc, sizeof desc) &&
      (!map || gif_write(gif, map->Colors, (size_t)map->ColorCount * sizeof *map->Colors));
}

int EGifPutImageDesc(GifFileType *gif, int left, int top, int width, int height,
                     bool interlace, const ColorMapObject *map)
{
  if (!gif)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!state->screen || state->image || state->extension)
    return gif_error(gif, E_GIF_ERR_HAS_IMAG_DSCR);
  if ((map && !valid_map(map)) || (!map && !gif->SColorMap))
    return gif_error(gif, E_GIF_ERR_NO_COLOR_MAP);
  if (left < 0 || top < 0 || left > 65535 || top > 65535 || width < 1 || height < 1 ||
      width > 65535 || height > 65535 ||
      (size_t)width * height > CATS_GIF_MAX_PIXELS_V1751)
    return gif_error(gif, E_GIF_ERR_DATA_TOO_BIG);
  size_t count = (size_t)width * height;
  GifPixelType *pixels = malloc(count);
  if (!pixels)
    return gif_error(gif, E_GIF_ERR_NOT_ENOUGH_MEM);
  ColorMapObject *local = map ? GifMakeMapObject(map->ColorCount, map->Colors) : NULL;
  if (map && !local) {
    free(pixels);
    return gif_error(gif, E_GIF_ERR_NOT_ENOUGH_MEM);
  }
  if (local)
    local->SortFlag = map->SortFlag;
  GifFreeMapObject(gif->Image.ColorMap);
  gif->Image = (GifImageDesc){left, top, width, height, interlace, local};
  uint8_t desc[10] = {','};
  cats_gif__put16_v1751(desc + 1, (unsigned)left);
  cats_gif__put16_v1751(desc + 3, (unsigned)top);
  cats_gif__put16_v1751(desc + 5, (unsigned)width);
  cats_gif__put16_v1751(desc + 7, (unsigned)height);
  desc[9] = (uint8_t)(interlace ? 0x40 : 0);
  if (local)
    desc[9] |= (uint8_t)(0x80 | (local->SortFlag ? 0x20 : 0) | (local->BitsPerPixel - 1));
  state->pixels = pixels;
  state->position = 0;
  state->count = count;
  state->image = true;
  return gif_write(gif, desc, sizeof desc) &&
      (!local || gif_write(gif, local->Colors, (size_t)local->ColorCount * sizeof *local->Colors));
}

static int write_lzw(void *user, const uint8_t *data, size_t bytes)
{
  return gif_write(user, data, bytes) ? 0 : -1;
}

int EGifPutLine(GifFileType *gif, GifPixelType *line, int length)
{
  if (!gif || !line || length < 0)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!length)
    length = gif->Image.Width;
  if (!state->image || (size_t)length > state->count - state->position)
    return gif_error(gif, E_GIF_ERR_DATA_TOO_BIG);
  ColorMapObject *map = gif->Image.ColorMap ? gif->Image.ColorMap : gif->SColorMap;
  for (int i = 0; i < length; i++)
    if (line[i] >= map->ColorCount)
      return gif_error(gif, E_GIF_ERR_DATA_TOO_BIG);
  memcpy(state->pixels + state->position, line, (size_t)length);
  state->position += (size_t)length;
  if (state->position < state->count)
    return GIF_OK;
  unsigned bits = (unsigned)map->BitsPerPixel;
  /* GIFLIB accepts lines in storage order for interlaced images. */
  int rc = cats_gif__lzw_v1751(state->pixels, (size_t)gif->Image.Width,
      (unsigned)gif->Image.Width, (unsigned)gif->Image.Height, 0,
      bits < 2 ? 2 : bits, write_lzw, gif);
  free(state->pixels);
  state->pixels = NULL;
  state->image = false;
  if (rc)
    return gif_error(gif, E_GIF_ERR_WRITE_FAILED);
  gif->ImageCount++;
  return GIF_OK;
}

int EGifPutPixel(GifFileType *gif, GifPixelType pixel)
{
  return EGifPutLine(gif, &pixel, 1);
}

int EGifPutExtensionLeader(GifFileType *gif, int code)
{
  if (!gif)
    return GIF_ERROR;
  GifState *state = gif->Private;
  if (!state->screen || state->image || state->extension || code < 0 || code > 255)
    return gif_error(gif, E_GIF_ERR_WRITE_FAILED);
  const uint8_t begin[] = {'!', (uint8_t)code};
  state->extension = true;
  return gif_write(gif, begin, sizeof begin);
}

int EGifPutExtensionBlock(GifFileType *gif, int length, const void *data)
{
  if (!gif || !data || length < 1 || length > 255 || !((GifState *)gif->Private)->extension)
    return gif_error(gif, E_GIF_ERR_WRITE_FAILED);
  uint8_t count = (uint8_t)length;
  return gif_write(gif, &count, 1) && gif_write(gif, data, (size_t)length);
}

int EGifPutExtensionTrailer(GifFileType *gif)
{
  if (!gif || !((GifState *)gif->Private)->extension)
    return gif_error(gif, E_GIF_ERR_WRITE_FAILED);
  const uint8_t end = 0;
  ((GifState *)gif->Private)->extension = false;
  return gif_write(gif, &end, 1);
}

int EGifPutExtension(GifFileType *gif, int code, int length, const void *data)
{
  if (length < 0 || length > 255 || (length && !data))
    return gif_error(gif, E_GIF_ERR_WRITE_FAILED);
  return EGifPutExtensionLeader(gif, code) &&
      (!length || EGifPutExtensionBlock(gif, length, data)) && EGifPutExtensionTrailer(gif);
}

int EGifPutComment(GifFileType *gif, const char *comment)
{
  if (!comment || !EGifPutExtensionLeader(gif, COMMENT_EXT_FUNC_CODE))
    return GIF_ERROR;
  for (size_t length = strlen(comment); length;) {
    int block = length > 255 ? 255 : (int)length;
    if (!EGifPutExtensionBlock(gif, block, comment))
      return GIF_ERROR;
    length -= (size_t)block;
    comment += block;
  }
  return EGifPutExtensionTrailer(gif);
}

int EGifCloseFile(GifFileType *gif, int *error)
{
  if (!gif || !((GifState *)gif->Private)->output) {
    if (error)
      *error = E_GIF_ERR_NOT_WRITEABLE;
    return GIF_ERROR;
  }
  GifState *state = gif->Private;
  const uint8_t trailer = ';';
  int ok = state->screen && !state->image && !state->extension && gif_write(gif, &trailer, 1);
  if (error)
    *error = ok ? 0 : E_GIF_ERR_CLOSE_FAILED;
  gif_free(gif);
  return ok;
}
