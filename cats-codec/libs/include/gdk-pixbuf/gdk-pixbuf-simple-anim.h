/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_GDK_PIXBUF_SIMPLE_ANIM_H
#define CATS_GDK_PIXBUF_SIMPLE_ANIM_H
#include "gdk-pixbuf-animation.h"

G_BEGIN_DECLS
typedef struct _GdkPixbufSimpleAnim GdkPixbufSimpleAnim;
typedef struct _GdkPixbufSimpleAnimClass GdkPixbufSimpleAnimClass;
#define GDK_TYPE_PIXBUF_SIMPLE_ANIM (gdk_pixbuf_simple_anim_get_type())
#define GDK_PIXBUF_SIMPLE_ANIM(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), GDK_TYPE_PIXBUF_SIMPLE_ANIM, GdkPixbufSimpleAnim))
#define GDK_IS_PIXBUF_SIMPLE_ANIM(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), GDK_TYPE_PIXBUF_SIMPLE_ANIM))
#define GDK_PIXBUF_SIMPLE_ANIM_CLASS(klass) (G_TYPE_CHECK_CLASS_CAST((klass), GDK_TYPE_PIXBUF_SIMPLE_ANIM, GdkPixbufSimpleAnimClass))
#define GDK_IS_PIXBUF_SIMPLE_ANIM_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE((klass), GDK_TYPE_PIXBUF_SIMPLE_ANIM))
#define GDK_PIXBUF_SIMPLE_ANIM_GET_CLASS(obj) (G_TYPE_INSTANCE_GET_CLASS((obj), GDK_TYPE_PIXBUF_SIMPLE_ANIM, GdkPixbufSimpleAnimClass))
GType gdk_pixbuf_simple_anim_get_type(void);
GType gdk_pixbuf_simple_anim_iter_get_type(void);
GdkPixbufSimpleAnim *gdk_pixbuf_simple_anim_new(gint, gint, gfloat);
void gdk_pixbuf_simple_anim_add_frame(GdkPixbufSimpleAnim *, GdkPixbuf *);
void gdk_pixbuf_simple_anim_set_loop(GdkPixbufSimpleAnim *, gboolean);
gboolean gdk_pixbuf_simple_anim_get_loop(GdkPixbufSimpleAnim *);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GdkPixbufSimpleAnim, g_object_unref)
G_END_DECLS
#endif
