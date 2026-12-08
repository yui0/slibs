/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_GDK_PIXBUF_IO_H
#define CATS_GDK_PIXBUF_IO_H
#include "gdk-pixbuf.h"

G_BEGIN_DECLS
gboolean gdk_pixbuf_init_modules(const char *, GError **);
GType gdk_pixbuf_format_get_type(void);
#define GDK_TYPE_PIXBUF_FORMAT (gdk_pixbuf_format_get_type())
GSList *gdk_pixbuf_get_formats(void);
GdkPixbufFormat *gdk_pixbuf_format_copy(const GdkPixbufFormat *);
void gdk_pixbuf_format_free(GdkPixbufFormat *);
gchar *gdk_pixbuf_format_get_name(GdkPixbufFormat *);
gchar *gdk_pixbuf_format_get_description(GdkPixbufFormat *);
gchar **gdk_pixbuf_format_get_mime_types(GdkPixbufFormat *);
gchar **gdk_pixbuf_format_get_extensions(GdkPixbufFormat *);
gchar *gdk_pixbuf_format_get_license(GdkPixbufFormat *);
gboolean gdk_pixbuf_format_is_writable(GdkPixbufFormat *);
gboolean gdk_pixbuf_format_is_scalable(GdkPixbufFormat *);
gboolean gdk_pixbuf_format_is_disabled(GdkPixbufFormat *);
void gdk_pixbuf_format_set_disabled(GdkPixbufFormat *, gboolean);
gboolean gdk_pixbuf_format_is_save_option_supported(GdkPixbufFormat *, const gchar *);
GdkPixbufFormat *gdk_pixbuf_get_file_info(const gchar *, gint *, gint *);
void gdk_pixbuf_get_file_info_async(const gchar *, GCancellable *, GAsyncReadyCallback, gpointer);
GdkPixbufFormat *gdk_pixbuf_get_file_info_finish(GAsyncResult *, gint *, gint *, GError **);

#ifdef GDK_PIXBUF_ENABLE_BACKEND
#include <stdio.h>
#include <gmodule.h>
#include "gdk-pixbuf-animation.h"
typedef void (*GdkPixbufModuleSizeFunc)(gint *, gint *, gpointer);
typedef void (*GdkPixbufModulePreparedFunc)(GdkPixbuf *, GdkPixbufAnimation *, gpointer);
typedef void (*GdkPixbufModuleUpdatedFunc)(GdkPixbuf *, int, int, int, int, gpointer);
typedef struct _GdkPixbufModulePattern {
  char *prefix, *mask;
  int relevance;
} GdkPixbufModulePattern;
typedef GdkPixbuf *(*GdkPixbufModuleLoadFunc)(FILE *, GError **);
typedef GdkPixbuf *(*GdkPixbufModuleLoadXpmDataFunc)(const char **);
typedef GdkPixbufAnimation *(*GdkPixbufModuleLoadAnimationFunc)(FILE *, GError **);
typedef gpointer (*GdkPixbufModuleBeginLoadFunc)(GdkPixbufModuleSizeFunc, GdkPixbufModulePreparedFunc,
    GdkPixbufModuleUpdatedFunc, gpointer, GError **);
typedef gboolean (*GdkPixbufModuleStopLoadFunc)(gpointer, GError **);
typedef gboolean (*GdkPixbufModuleIncrementLoadFunc)(gpointer, const guchar *, guint, GError **);
typedef gboolean (*GdkPixbufModuleSaveFunc)(FILE *, GdkPixbuf *, gchar **, gchar **, GError **);
typedef gboolean (*GdkPixbufModuleSaveCallbackFunc)(GdkPixbufSaveFunc, gpointer, GdkPixbuf *, gchar **, gchar **, GError **);
typedef gboolean (*GdkPixbufModuleSaveOptionSupportedFunc)(const gchar *);
typedef struct _GdkPixbufModule {
  char *module_name, *module_path;
  GModule *module;
  GdkPixbufFormat *info;
  GdkPixbufModuleLoadFunc load;
  GdkPixbufModuleLoadXpmDataFunc load_xpm_data;
  GdkPixbufModuleBeginLoadFunc begin_load;
  GdkPixbufModuleStopLoadFunc stop_load;
  GdkPixbufModuleIncrementLoadFunc load_increment;
  GdkPixbufModuleLoadAnimationFunc load_animation;
  GdkPixbufModuleSaveFunc save;
  GdkPixbufModuleSaveCallbackFunc save_to_callback;
  GdkPixbufModuleSaveOptionSupportedFunc is_save_option_supported;
  void (*_reserved1)(void);
  void (*_reserved2)(void);
  void (*_reserved3)(void);
  void (*_reserved4)(void);
} GdkPixbufModule;
typedef void (*GdkPixbufModuleFillVtableFunc)(GdkPixbufModule *);
typedef void (*GdkPixbufModuleFillInfoFunc)(GdkPixbufFormat *);
typedef enum {
  GDK_PIXBUF_FORMAT_WRITABLE = 1 << 0,
  GDK_PIXBUF_FORMAT_SCALABLE = 1 << 1,
  GDK_PIXBUF_FORMAT_THREADSAFE = 1 << 2
} GdkPixbufFormatFlags;
struct _GdkPixbufFormat {
  gchar *name;
  GdkPixbufModulePattern *signature;
  gchar *domain;
  gchar *description;
  gchar **mime_types;
  gchar **extensions;
  guint32 flags;
  gboolean disabled;
  gchar *license;
};
#endif

G_END_DECLS
#endif
