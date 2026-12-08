/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_GDK_PIXDATA_H
#define CATS_GDK_PIXDATA_H
#include "gdk-pixbuf.h"

G_BEGIN_DECLS
#define GDK_PIXBUF_MAGIC_NUMBER 0x47646b50u
#define GDK_PIXDATA_HEADER_LENGTH 24
typedef enum {
  GDK_PIXDATA_COLOR_TYPE_RGB = 1, GDK_PIXDATA_COLOR_TYPE_RGBA = 2,
  GDK_PIXDATA_COLOR_TYPE_MASK = 0xff, GDK_PIXDATA_SAMPLE_WIDTH_8 = 1 << 16,
  GDK_PIXDATA_SAMPLE_WIDTH_MASK = 0x0f << 16,
  GDK_PIXDATA_ENCODING_RAW = 1 << 24, GDK_PIXDATA_ENCODING_RLE = 2 << 24,
  GDK_PIXDATA_ENCODING_MASK = 0x0f << 24
} GdkPixdataType;
typedef struct _GdkPixdata {
  guint32 magic;
  gint32 length;
  guint32 pixdata_type, rowstride, width, height;
  guint8 *pixel_data;
} GdkPixdata;
guint8 *gdk_pixdata_serialize(const GdkPixdata *, guint *);
gboolean gdk_pixdata_deserialize(GdkPixdata *, guint, const guint8 *, GError **);
gpointer gdk_pixdata_from_pixbuf(GdkPixdata *, const GdkPixbuf *, gboolean);
GdkPixbuf *gdk_pixbuf_from_pixdata(const GdkPixdata *, gboolean, GError **);
typedef enum {
  GDK_PIXDATA_DUMP_PIXDATA_STREAM = 0,
  GDK_PIXDATA_DUMP_PIXDATA_STRUCT = 1,
  GDK_PIXDATA_DUMP_MACROS = 2,
  GDK_PIXDATA_DUMP_GTYPES = 0,
  GDK_PIXDATA_DUMP_CTYPES = 1 << 8,
  GDK_PIXDATA_DUMP_STATIC = 1 << 9,
  GDK_PIXDATA_DUMP_CONST = 1 << 10,
  GDK_PIXDATA_DUMP_RLE_DECODER = 1 << 16
} GdkPixdataDumpType;
GString *gdk_pixdata_to_csource(GdkPixdata *, const gchar *, GdkPixdataDumpType);
G_END_DECLS
#endif
