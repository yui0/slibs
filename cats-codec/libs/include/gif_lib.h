/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_GIFLIB_ABI_H
#define CATS_GIFLIB_ABI_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GIF_ERROR 0
#define GIF_OK 1
#define GIF87_STAMP "GIF87a"
#define GIF89_STAMP "GIF89a"

#define CONTINUE_EXT_FUNC_CODE 0x00
#define COMMENT_EXT_FUNC_CODE 0xfe
#define GRAPHICS_EXT_FUNC_CODE 0xf9
#define PLAINTEXT_EXT_FUNC_CODE 0x01
#define APPLICATION_EXT_FUNC_CODE 0xff

enum {
  E_GIF_ERR_OPEN_FAILED = 201, E_GIF_ERR_WRITE_FAILED, E_GIF_ERR_HAS_SCRN_DSCR,
  E_GIF_ERR_HAS_IMAG_DSCR, E_GIF_ERR_NO_COLOR_MAP, E_GIF_ERR_DATA_TOO_BIG,
  E_GIF_ERR_NOT_ENOUGH_MEM, E_GIF_ERR_DISK_IS_FULL, E_GIF_ERR_CLOSE_FAILED,
  E_GIF_ERR_NOT_WRITEABLE
};

enum {
  D_GIF_ERR_OPEN_FAILED = 101, D_GIF_ERR_READ_FAILED, D_GIF_ERR_NOT_GIF_FILE,
  D_GIF_ERR_NO_SCRN_DSCR, D_GIF_ERR_NO_IMAG_DSCR, D_GIF_ERR_NO_COLOR_MAP,
  D_GIF_ERR_WRONG_RECORD, D_GIF_ERR_DATA_TOO_BIG, D_GIF_ERR_NOT_ENOUGH_MEM,
  D_GIF_ERR_CLOSE_FAILED, D_GIF_ERR_NOT_READABLE, D_GIF_ERR_IMAGE_DEFECT,
  D_GIF_ERR_EOF_TOO_SOON
};

typedef unsigned char GifByteType, GifPixelType, *GifRowType;
typedef unsigned int GifPrefixType;
typedef int GifWord;

typedef struct GifColorType {
  GifByteType Red, Green, Blue;
} GifColorType;

typedef struct ColorMapObject {
  int ColorCount, BitsPerPixel;
  bool SortFlag;
  GifColorType *Colors;
} ColorMapObject;

typedef struct GifImageDesc {
  GifWord Left, Top, Width, Height;
  bool Interlace;
  ColorMapObject *ColorMap;
} GifImageDesc;

typedef struct ExtensionBlock {
  int ByteCount;
  GifByteType *Bytes;
  int Function;
} ExtensionBlock;

typedef struct SavedImage {
  GifImageDesc ImageDesc;
  GifByteType *RasterBits;
  int ExtensionBlockCount;
  ExtensionBlock *ExtensionBlocks;
} SavedImage;

typedef struct GifFileType {
  GifWord SWidth, SHeight, SColorResolution, SBackGroundColor;
  GifByteType AspectByte;
  ColorMapObject *SColorMap;
  int ImageCount;
  GifImageDesc Image;
  SavedImage *SavedImages;
  int ExtensionBlockCount;
  ExtensionBlock *ExtensionBlocks;
  int Error;
  void *UserData, *Private;
} GifFileType;

typedef enum {
  UNDEFINED_RECORD_TYPE = 0, SCREEN_DESC_RECORD_TYPE, IMAGE_DESC_RECORD_TYPE,
  EXTENSION_RECORD_TYPE, TERMINATE_RECORD_TYPE
} GifRecordType;

typedef int (*InputFunc)(GifFileType *gif, GifByteType *data, int size);
typedef int (*OutputFunc)(GifFileType *gif, const GifByteType *data, int size);

GifFileType *DGifOpen(void *user, InputFunc read, int *error);
int DGifCloseFile(GifFileType *gif, int *error);
int DGifSlurp(GifFileType *gif);
const char *DGifGetGifVersion(GifFileType *gif);
int DGifGetScreenDesc(GifFileType *gif);
int DGifGetRecordType(GifFileType *gif, GifRecordType *record);
int DGifGetImageHeader(GifFileType *gif);
int DGifGetImageDesc(GifFileType *gif);
int DGifGetLine(GifFileType *gif, GifPixelType *line, int length);
int DGifGetCode(GifFileType *gif, int *code, GifByteType **data);
int DGifGetCodeNext(GifFileType *gif, GifByteType **data);
int DGifGetExtension(GifFileType *gif, int *code, GifByteType **data);
int DGifGetExtensionNext(GifFileType *gif, GifByteType **data);

GifFileType *EGifOpen(void *user, OutputFunc write, int *error);
int EGifCloseFile(GifFileType *gif, int *error);
const char *EGifGetGifVersion(GifFileType *gif);
void EGifSetGifVersion(GifFileType *gif, bool gif89);
int EGifPutScreenDesc(GifFileType *gif, int width, int height, int resolution, int bg,
                      const ColorMapObject *map);
int EGifPutImageDesc(GifFileType *gif, int left, int top, int width, int height,
                     bool interlace, const ColorMapObject *map);
int EGifPutLine(GifFileType *gif, GifPixelType *line, int length);
int EGifPutPixel(GifFileType *gif, GifPixelType pixel);
int EGifPutComment(GifFileType *gif, const char *comment);
int EGifPutExtensionLeader(GifFileType *gif, int code);
int EGifPutExtensionBlock(GifFileType *gif, int length, const void *data);
int EGifPutExtensionTrailer(GifFileType *gif);
int EGifPutExtension(GifFileType *gif, int code, int length, const void *data);

int GifBitSize(int colors);
ColorMapObject *GifMakeMapObject(int colors, const GifColorType *data);
void GifFreeMapObject(ColorMapObject *map);
int GifAddExtensionBlock(int *count, ExtensionBlock **blocks, int function,
                         unsigned length, unsigned char data[]);
void GifFreeExtensions(int *count, ExtensionBlock **blocks);
void GifFreeSavedImages(GifFileType *gif);

#ifdef __cplusplus
}
#endif
#endif
