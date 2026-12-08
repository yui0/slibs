/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_GDK_PIXBUF_H
#define CATS_GDK_PIXBUF_H
#include <gio/gio.h>

G_BEGIN_DECLS

typedef struct _GdkPixbufFormat GdkPixbufFormat;
typedef struct _GdkPixbufAnimation GdkPixbufAnimation;
typedef gboolean (*GdkPixbufSaveFunc)(const gchar *, gsize, GError **, gpointer);

typedef struct _GdkPixbuf GdkPixbuf;
typedef enum { GDK_PIXBUF_ALPHA_BILEVEL, GDK_PIXBUF_ALPHA_FULL } GdkPixbufAlphaMode;
typedef enum {
  GDK_PIXBUF_ROTATE_NONE = 0, GDK_PIXBUF_ROTATE_COUNTERCLOCKWISE = 90,
  GDK_PIXBUF_ROTATE_UPSIDEDOWN = 180, GDK_PIXBUF_ROTATE_CLOCKWISE = 270
} GdkPixbufRotation;
typedef enum { GDK_COLORSPACE_RGB } GdkColorspace;
typedef enum { GDK_INTERP_NEAREST, GDK_INTERP_TILES, GDK_INTERP_BILINEAR, GDK_INTERP_HYPER } GdkInterpType;
typedef enum {
  GDK_PIXBUF_ERROR_CORRUPT_IMAGE, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY,
  GDK_PIXBUF_ERROR_BAD_OPTION, GDK_PIXBUF_ERROR_UNKNOWN_TYPE,
  GDK_PIXBUF_ERROR_UNSUPPORTED_OPERATION, GDK_PIXBUF_ERROR_FAILED,
  GDK_PIXBUF_ERROR_INCOMPLETE_ANIMATION
} GdkPixbufError;
typedef void (*GdkPixbufDestroyNotify)(guchar *, gpointer);

#define GDK_TYPE_PIXBUF (gdk_pixbuf_get_type())
#define GDK_PIXBUF(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), GDK_TYPE_PIXBUF, GdkPixbuf))
#define GDK_IS_PIXBUF(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), GDK_TYPE_PIXBUF))
#define GDK_PIXBUF_ERROR (gdk_pixbuf_error_quark())
#define GDK_TYPE_COLORSPACE (gdk_colorspace_get_type())
#define GDK_TYPE_INTERP_TYPE (gdk_interp_type_get_type())
#define GDK_TYPE_PIXBUF_ALPHA_MODE (gdk_pixbuf_alpha_mode_get_type())
#define GDK_TYPE_PIXBUF_ROTATION (gdk_pixbuf_rotation_get_type())
#define GDK_TYPE_PIXBUF_ERROR (gdk_pixbuf_error_get_type())
GType gdk_colorspace_get_type(void);
GType gdk_interp_type_get_type(void);
GType gdk_pixbuf_alpha_mode_get_type(void);
GType gdk_pixbuf_rotation_get_type(void);
GType gdk_pixbuf_error_get_type(void);
extern const guint gdk_pixbuf_major_version, gdk_pixbuf_minor_version, gdk_pixbuf_micro_version;
extern const char *gdk_pixbuf_version;

GType gdk_pixbuf_get_type(void);
GQuark gdk_pixbuf_error_quark(void);
GdkPixbuf *gdk_pixbuf_new(GdkColorspace colorspace, gboolean alpha, int bits, int width, int height);
GdkPixbuf *gdk_pixbuf_new_from_data(const guchar *pixels, GdkColorspace colorspace, gboolean alpha,
                                    int bits, int width, int height, int stride,
                                    GdkPixbufDestroyNotify destroy, gpointer user_data);
GdkPixbuf *gdk_pixbuf_new_from_file(const char *filename, GError **error);
GdkPixbuf *gdk_pixbuf_new_from_file_at_size(const char *filename, int width, int height, GError **error);
GdkPixbuf *gdk_pixbuf_new_from_file_at_scale(const char *filename, int width, int height, gboolean preserve_aspect, GError **error);
GdkPixbuf *gdk_pixbuf_copy(const GdkPixbuf *pixbuf);
GdkPixbuf *gdk_pixbuf_ref(GdkPixbuf *pixbuf);
void gdk_pixbuf_unref(GdkPixbuf *pixbuf);
GdkColorspace gdk_pixbuf_get_colorspace(const GdkPixbuf *pixbuf);
int gdk_pixbuf_get_n_channels(const GdkPixbuf *pixbuf);
gboolean gdk_pixbuf_get_has_alpha(const GdkPixbuf *pixbuf);
int gdk_pixbuf_get_bits_per_sample(const GdkPixbuf *pixbuf);
guchar *gdk_pixbuf_get_pixels(const GdkPixbuf *pixbuf);
const guint8 *gdk_pixbuf_read_pixels(const GdkPixbuf *pixbuf);
int gdk_pixbuf_get_width(const GdkPixbuf *pixbuf);
int gdk_pixbuf_get_height(const GdkPixbuf *pixbuf);
int gdk_pixbuf_get_rowstride(const GdkPixbuf *pixbuf);
gsize gdk_pixbuf_get_byte_length(const GdkPixbuf *pixbuf);
int gdk_pixbuf_calculate_rowstride(GdkColorspace colorspace, gboolean alpha, int bits, int width, int height);
void gdk_pixbuf_fill(GdkPixbuf *pixbuf, guint32 rgba);
GdkPixbuf *gdk_pixbuf_scale_simple(const GdkPixbuf *pixbuf, int width, int height, GdkInterpType interp);
gboolean gdk_pixbuf_save(GdkPixbuf *pixbuf, const char *filename, const char *type, GError **error, ...);
gboolean gdk_pixbuf_savev(GdkPixbuf *pixbuf, const char *filename, const char *type,
                          char **keys, char **values, GError **error);
gboolean gdk_pixbuf_save_to_buffer(GdkPixbuf *pixbuf, gchar **buffer, gsize *length, const char *type, GError **error, ...);
gboolean gdk_pixbuf_save_to_bufferv(GdkPixbuf *pixbuf, gchar **buffer, gsize *length, const char *type,
                                    char **keys, char **values, GError **error);

GdkPixbuf *gdk_pixbuf_new_from_bytes(GBytes *, GdkColorspace, gboolean, int, int, int, int);
GdkPixbuf *gdk_pixbuf_new_subpixbuf(GdkPixbuf *, int, int, int, int);
GdkPixbuf *gdk_pixbuf_new_from_xpm_data(const char **);
GdkPixbuf *gdk_pixbuf_new_from_inline(gint, const guint8 *, gboolean, GError **);
guchar *gdk_pixbuf_get_pixels_with_length(const GdkPixbuf *, guint *);
GBytes *gdk_pixbuf_read_pixel_bytes(const GdkPixbuf *);
const gchar *gdk_pixbuf_get_option(GdkPixbuf *, const gchar *);
GHashTable *gdk_pixbuf_get_options(GdkPixbuf *);
gboolean gdk_pixbuf_set_option(GdkPixbuf *, const gchar *, const gchar *);
gboolean gdk_pixbuf_remove_option(GdkPixbuf *, const gchar *);
gboolean gdk_pixbuf_copy_options(GdkPixbuf *, GdkPixbuf *);
void gdk_pixbuf_copy_area(const GdkPixbuf *, int, int, int, int, GdkPixbuf *, int, int);
GdkPixbuf *gdk_pixbuf_add_alpha(const GdkPixbuf *, gboolean, guchar, guchar, guchar);
GdkPixbuf *gdk_pixbuf_rotate_simple(const GdkPixbuf *, GdkPixbufRotation);
GdkPixbuf *gdk_pixbuf_flip(const GdkPixbuf *, gboolean);
GdkPixbuf *gdk_pixbuf_apply_embedded_orientation(GdkPixbuf *);
void gdk_pixbuf_saturate_and_pixelate(const GdkPixbuf *, GdkPixbuf *, gfloat, gboolean);
void gdk_pixbuf_scale(const GdkPixbuf *, GdkPixbuf *, int, int, int, int, double, double, double, double, GdkInterpType);
void gdk_pixbuf_composite(const GdkPixbuf *, GdkPixbuf *, int, int, int, int, double, double, double, double, GdkInterpType, int);
void gdk_pixbuf_composite_color(const GdkPixbuf *, GdkPixbuf *, int, int, int, int, double, double, double, double,
                                GdkInterpType, int, int, int, int, guint32, guint32);
GdkPixbuf *gdk_pixbuf_composite_color_simple(const GdkPixbuf *, int, int, GdkInterpType, int, int, guint32, guint32);

GdkPixbuf *gdk_pixbuf_new_from_stream(GInputStream *, GCancellable *, GError **);
GdkPixbuf *gdk_pixbuf_new_from_stream_at_scale(GInputStream *, gint, gint, gboolean, GCancellable *, GError **);
void gdk_pixbuf_new_from_stream_async(GInputStream *, GCancellable *, GAsyncReadyCallback, gpointer);
void gdk_pixbuf_new_from_stream_at_scale_async(GInputStream *, gint, gint, gboolean, GCancellable *, GAsyncReadyCallback, gpointer);
GdkPixbuf *gdk_pixbuf_new_from_stream_finish(GAsyncResult *, GError **);
GdkPixbuf *gdk_pixbuf_new_from_resource(const char *, GError **);
GdkPixbuf *gdk_pixbuf_new_from_resource_at_scale(const char *, int, int, gboolean, GError **);
gboolean gdk_pixbuf_save_to_callback(GdkPixbuf *, GdkPixbufSaveFunc, gpointer, const char *, GError **, ...);
gboolean gdk_pixbuf_save_to_callbackv(GdkPixbuf *, GdkPixbufSaveFunc, gpointer, const char *, char **, char **, GError **);
gboolean gdk_pixbuf_save_to_stream(GdkPixbuf *, GOutputStream *, const char *, GCancellable *, GError **, ...);
gboolean gdk_pixbuf_save_to_streamv(GdkPixbuf *, GOutputStream *, const char *, char **, char **, GCancellable *, GError **);
void gdk_pixbuf_save_to_stream_async(GdkPixbuf *, GOutputStream *, const char *, GCancellable *, GAsyncReadyCallback, gpointer, ...);
void gdk_pixbuf_save_to_streamv_async(GdkPixbuf *, GOutputStream *, const char *, char **, char **, GCancellable *, GAsyncReadyCallback, gpointer);
gboolean gdk_pixbuf_save_to_stream_finish(GAsyncResult *, GError **);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(GdkPixbuf, g_object_unref)

G_END_DECLS

#include "gdk-pixbuf-animation.h"
#include "gdk-pixbuf-simple-anim.h"
#include "gdk-pixbuf-io.h"
#include "gdk-pixbuf-loader.h"
#endif
