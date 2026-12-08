/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_GDK_PIXBUF_LOADER_H
#define CATS_GDK_PIXBUF_LOADER_H
#include "gdk-pixbuf-animation.h"
#include "gdk-pixbuf-io.h"

G_BEGIN_DECLS
#define GDK_TYPE_PIXBUF_LOADER (gdk_pixbuf_loader_get_type())
#define GDK_PIXBUF_LOADER(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), GDK_TYPE_PIXBUF_LOADER, GdkPixbufLoader))
#define GDK_IS_PIXBUF_LOADER(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), GDK_TYPE_PIXBUF_LOADER))
#define GDK_PIXBUF_LOADER_CLASS(klass) (G_TYPE_CHECK_CLASS_CAST((klass), GDK_TYPE_PIXBUF_LOADER, GdkPixbufLoaderClass))
#define GDK_IS_PIXBUF_LOADER_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE((klass), GDK_TYPE_PIXBUF_LOADER))
#define GDK_PIXBUF_LOADER_GET_CLASS(obj) (G_TYPE_INSTANCE_GET_CLASS((obj), GDK_TYPE_PIXBUF_LOADER, GdkPixbufLoaderClass))

typedef struct _GdkPixbufLoader GdkPixbufLoader;
typedef struct _GdkPixbufLoaderClass GdkPixbufLoaderClass;
struct _GdkPixbufLoader {
  GObject parent_instance;
  gpointer priv;
};
struct _GdkPixbufLoaderClass {
  GObjectClass parent_class;
  void (*size_prepared)(GdkPixbufLoader *, int, int);
  void (*area_prepared)(GdkPixbufLoader *);
  void (*area_updated)(GdkPixbufLoader *, int, int, int, int);
  void (*closed)(GdkPixbufLoader *);
};

GType gdk_pixbuf_loader_get_type(void);
GdkPixbufLoader *gdk_pixbuf_loader_new(void);
GdkPixbufLoader *gdk_pixbuf_loader_new_with_type(const char *, GError **);
GdkPixbufLoader *gdk_pixbuf_loader_new_with_mime_type(const char *, GError **);
void gdk_pixbuf_loader_set_size(GdkPixbufLoader *, int, int);
gboolean gdk_pixbuf_loader_write(GdkPixbufLoader *, const guchar *, gsize, GError **);
gboolean gdk_pixbuf_loader_write_bytes(GdkPixbufLoader *, GBytes *, GError **);
GdkPixbuf *gdk_pixbuf_loader_get_pixbuf(GdkPixbufLoader *);
GdkPixbufAnimation *gdk_pixbuf_loader_get_animation(GdkPixbufLoader *);
GdkPixbufFormat *gdk_pixbuf_loader_get_format(GdkPixbufLoader *);
gboolean gdk_pixbuf_loader_close(GdkPixbufLoader *, GError **);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GdkPixbufLoader, g_object_unref)
G_END_DECLS
#endif
