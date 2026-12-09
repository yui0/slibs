/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * gdk-pixbuf-query-loaders: prints a loaders.cache for external GdkPixbuf
 * modules. With no arguments the modules of the default loader directory are
 * scanned; --update-cache writes the cache file next to that directory.
 */
#define GDK_PIXBUF_ENABLE_BACKEND
#include <gmodule.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gdk-pixbuf/gdk-pixbuf.h"
#include "gdk-pixbuf/gdk-pixbuf-io.h"

#ifndef CATS_PIXBUF_LOADER_DIR
#define CATS_PIXBUF_LOADER_DIR "/usr/lib64/gdk-pixbuf-2.0/2.10.0/loaders"
#endif

static void quote(GString *out, const char *s)
{
  g_string_append_c(out, '"');
  for (; s && *s; s++) {
    if (*s == '"' || *s == '\\') g_string_append_c(out, '\\');
    if (*s == '\n') g_string_append(out, "\\n");
    else if (*s == '\r') g_string_append(out, "\\r");
    else g_string_append_c(out, *s);
  }
  g_string_append_c(out, '"');
}

static void quote_list(GString *out, char **v)
{
  for (; v && *v; v++) {
    quote(out, *v);
    g_string_append_c(out, ' ');
  }
  g_string_append(out, "\"\"\n");
}

static gboolean describe(GString *out, const char *path)
{
  GModule *m = g_module_open(path, G_MODULE_BIND_LAZY);
  gpointer info_fn = NULL, vtable_fn = NULL;
  if (!m) {
    g_printerr("Cannot load loader %s: %s\n", path, g_module_error());
    return FALSE;
  }
  if (!g_module_symbol(m, "fill_info", &info_fn) || !g_module_symbol(m, "fill_vtable", &vtable_fn)) {
    g_printerr("Cannot load loader %s: not a GdkPixbuf module\n", path);
    g_module_close(m);
    return FALSE;
  }
  GdkPixbufFormat fmt;
  memset(&fmt, 0, sizeof(fmt));
  ((GdkPixbufModuleFillInfoFunc)info_fn)(&fmt);
  g_string_append_c(out, '"');
  g_string_append(out, path);
  g_string_append(out, "\"\n");
  quote(out, fmt.name);
  g_string_append_printf(out, " %u ", fmt.flags);
  quote(out, fmt.domain ? fmt.domain : "");
  g_string_append_c(out, ' ');
  quote(out, fmt.description);
  g_string_append_c(out, ' ');
  quote(out, fmt.license);
  g_string_append_c(out, '\n');
  quote_list(out, fmt.mime_types);
  quote_list(out, fmt.extensions);
  for (GdkPixbufModulePattern *p = fmt.signature; p && p->prefix; p++) {
    quote(out, p->prefix);
    g_string_append_c(out, ' ');
    quote(out, p->mask ? p->mask : "");
    g_string_append_printf(out, " %d\n", p->relevance);
  }
  g_string_append_c(out, '\n');
  g_module_close(m);
  return TRUE;
}

int main(int argc, char **argv)
{
  gboolean update = FALSE;
  const char *dir = g_getenv("GDK_PIXBUF_MODULEDIR");
  if (!dir) dir = CATS_PIXBUF_LOADER_DIR;
  GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--update-cache")) update = TRUE;
    else if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h")) {
      puts("Usage: gdk-pixbuf-query-loaders [--update-cache] [module ...]");
      return 0;
    } else g_ptr_array_add(paths, g_canonicalize_filename(argv[i], NULL));
  }
  if (!paths->len) {
    GDir *d = g_dir_open(dir, 0, NULL);
    const char *name;
    while (d && (name = g_dir_read_name(d)))
      if (g_str_has_suffix(name, G_MODULE_SUFFIX)) g_ptr_array_add(paths, g_build_filename(dir, name, NULL));
    if (d) g_dir_close(d);
    g_ptr_array_sort(paths, (GCompareFunc)g_strcmp0);
  }
  GString *out = g_string_new("# GdkPixbuf Image Loader Modules file\n# Automatically generated file, do not edit\n"
                              "# Created by gdk-pixbuf-query-loaders (cats-codec)\n#\n# LoaderDir = ");
  g_string_append(out, dir);
  g_string_append(out, "\n#\n");
  for (guint i = 0; i < paths->len; i++) describe(out, g_ptr_array_index(paths, i));
  if (update) {
    char *cache = g_build_filename(dir, "..", "loaders.cache", NULL);
    char *real = g_canonicalize_filename(cache, NULL);
    GError *err = NULL;
    if (!g_file_set_contents(real, out->str, (gssize)out->len, &err)) {
      g_printerr("Cannot write %s: %s\n", real, err->message);
      return 1;
    }
  } else {
    fputs(out->str, stdout);
  }
  return 0;
}
