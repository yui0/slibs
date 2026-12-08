/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#define GDK_PIXBUF_ENABLE_BACKEND
#include "gdk-pixbuf/gdk-pixbuf.h"

typedef struct {
  GdkPixbufModuleSizeFunc size;
  GdkPixbufModulePreparedFunc prepared;
  GdkPixbufModuleUpdatedFunc updated;
  gpointer user;
  guint consumed;
  GdkPixbuf *pixbuf;
} Context;

static gpointer begin(GdkPixbufModuleSizeFunc size, GdkPixbufModulePreparedFunc prepared,
                      GdkPixbufModuleUpdatedFunc updated, gpointer user, GError **error)
{
  (void)error;
  Context *state = g_new0(Context, 1);
  *state = (Context) {
    size, prepared, updated, user, 0, NULL
  };
  return state;
}

static gboolean increment(gpointer context, const guchar *data, guint length, GError **error)
{
  Context *state = context;
  for (guint i = 0; i < length; i++) {
    guint pos = state->consumed++;
    if (pos < 4 && data[i] == "CATP"[pos]) {
      continue;
    }
    if (pos != 4) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "Invalid CATP data");
      return FALSE;
    }
    int width = 2, height = 1;
    state->size(&width, &height, state->user);
    if (!width && !height) {
      return TRUE;
    }
    state->pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, width, height);
    state->prepared(state->pixbuf, NULL, state->user);
    gdk_pixbuf_fill(state->pixbuf, (guint32)data[i] << 24 | 255);
    state->updated(state->pixbuf, 0, 0, width, height, state->user);
  }
  return TRUE;
}

static gboolean stop(gpointer context, GError **error)
{
  Context *state = context;
  gboolean done = state->consumed == 5;
  g_clear_object(&state->pixbuf);
  g_free(state);
  if (!done) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "Truncated CATP data");
  }
  return done;
}

static gboolean save(GdkPixbufSaveFunc callback, gpointer user, GdkPixbuf *pixbuf,
                     gchar **keys, gchar **values, GError **error)
{
  (void)keys;
  (void)values;
  char data[] = {'C', 'A', 'T', 'P', gdk_pixbuf_read_pixels(pixbuf)[0]};
  return callback(data, sizeof(data), error, user);
}

G_MODULE_EXPORT void fill_vtable(GdkPixbufModule *module)
{
  module->begin_load = begin;
  module->load_increment = increment;
  module->stop_load = stop;
  module->save_to_callback = save;
}

G_MODULE_EXPORT void fill_info(GdkPixbufFormat *format)
{
  static GdkPixbufModulePattern signature[] = {{"CATP", NULL, 100}, {NULL, NULL, 0}};
  static char *mimes[] = {"image/x-cats-test", NULL};
  static char *extensions[] = {"catp", NULL};
  *format = (GdkPixbufFormat) {
    "catp", signature, NULL, "CATS test image", mimes, extensions,
    GDK_PIXBUF_FORMAT_WRITABLE | GDK_PIXBUF_FORMAT_THREADSAFE, FALSE, "MPL-2.0"
  };
}
