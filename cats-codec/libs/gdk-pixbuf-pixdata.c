/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * gdk-pixbuf-pixdata and gdk-pixbuf-csource command-line tools.
 */
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk-pixbuf/gdk-pixdata.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef CATS_GDK_CSOURCE

static void pixdata_usage(FILE *out)
{
  fputs("Usage: gdk-pixbuf-pixdata [options] [input-file] [output-file]\n"
        "  -r, --rle                  compress the image data using RLE\n"
        "  -h, --help                 show this help message\n"
        "  -v, --version              print version informations\n"
        "  --g-fatal-warnings         make warnings fatal (abort)\n", out);
}

static int read_all(const char *path, guint8 **data, size_t *size)
{
  FILE *f = !strcmp(path, "-") ? stdin : fopen(path, "rb");
  size_t cap = 4096, n = 0;
  guint8 *buf = malloc(cap);
  if (!f || !buf)
    return -1;
  for (;;) {
    size_t got = fread(buf + n, 1, cap - n, f);
    n += got;
    if (n < cap)
      break;
    buf = realloc(buf, cap *= 2);
    if (!buf)
      return -1;
  }
  if (f != stdin)
    fclose(f);
  *data = buf;
  *size = n;
  return 0;
}

int main(int argc, char **argv)
{
  const char *in = NULL, *out = NULL;
  int rle = 0, i;
  for (i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
      pixdata_usage(stdout);
      return 0;
    } else if (!strcmp(a, "-v") || !strcmp(a, "--version")) {
      puts("gdk-pixbuf-pixdata (cats-codec)");
      return 0;
    } else if (!strcmp(a, "-r") || !strcmp(a, "--rle")) rle = 1;
    else if (!strcmp(a, "--g-fatal-warnings")) { }
    else if (a[0] == '-' && a[1]) {
      pixdata_usage(stderr);
      return 1;
    } else if (!in) in = a;
    else if (!out) out = a;
    else {
      pixdata_usage(stderr);
      return 1;
    }
  }
  if (!in || !out) {
    pixdata_usage(stderr);
    return 1;
  }
  guint8 *data;
  size_t size;
  if (read_all(in, &data, &size)) {
    fprintf(stderr, "failed to read \"%s\"\n", in);
    return 1;
  }
  GError *error = NULL;
  GdkPixdata pixdata;
  if (size >= 4 && !memcmp(data, "GdkP", 4)) {
    /* pixdata -> image (format from the output extension, PNG by default) */
    if (!gdk_pixdata_deserialize(&pixdata, (guint)size, data, &error)) {
      fprintf(stderr, "failed to deserialize \"%s\": %s\n", in, error ? error->message : "unknown error");
      return 1;
    }
    GdkPixbuf *pixbuf = gdk_pixbuf_from_pixdata(&pixdata, TRUE, &error);
    if (!pixbuf) {
      fprintf(stderr, "failed to convert \"%s\": %s\n", in, error ? error->message : "unknown error");
      return 1;
    }
    const char *dot = strrchr(out, '.');
    const char *type = dot && !strcmp(dot, ".jpg") ? "jpeg" : dot && dot[1] ? dot + 1 : "png";
    if (!gdk_pixbuf_save(pixbuf, out, type, &error, NULL)) {
      fprintf(stderr, "failed to save \"%s\": %s\n", out, error ? error->message : "unknown error");
      return 1;
    }
    return 0;
  }
  GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file(in, &error);
  if (!pixbuf) {
    fprintf(stderr, "failed to load \"%s\": %s\n", in, error ? error->message : "unknown error");
    return 1;
  }
  gpointer stream = gdk_pixdata_from_pixbuf(&pixdata, pixbuf, rle);
  guint length;
  guint8 *serial = gdk_pixdata_serialize(&pixdata, &length);
  FILE *f = !strcmp(out, "-") ? stdout : fopen(out, "wb");
  if (!f || fwrite(serial, 1, length, f) != length) {
    fprintf(stderr, "failed to write \"%s\"\n", out);
    return 1;
  }
  if (f != stdout)
    fclose(f);
  g_free(serial);
  g_free(stream);
  return 0;
}

#else

static void csource_usage(FILE *out)
{
  fputs("Usage: gdk-pixbuf-csource [options] [image]\n"
        "       gdk-pixbuf-csource [options] --build-list [[name image]...]\n"
        "  --stream                   generate pixbuf data stream\n"
        "  --struct                   generate GdkPixdata structure\n"
        "  --macros                   generate image size/pixel macros\n"
        "  --rle                      use one byte run-length-encoding\n"
        "  --raw                      provide raw image data copy\n"
        "  --extern                   generate extern symbols\n"
        "  --static                   generate static symbols\n"
        "  --decoder                  provide rle decoder\n"
        "  --name=identifier          C macro/variable name\n"
        "  --build-list               parse (name, image) pairs\n"
        "  -h, --help                 show this help message\n"
        "  -v, --version              print version informations\n"
        "  --g-fatal-warnings         make warnings fatal (abort)\n", out);
}

static int dump(const char *name, const char *file, int rle, int decoder, int is_static, GdkPixdataDumpType kind)
{
  GError *error = NULL;
  GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file(file, &error);
  if (!pixbuf) {
    fprintf(stderr, "failed to load \"%s\": %s\n", file, error ? error->message : "unknown error");
    return 1;
  }
  GdkPixdata pixdata = {0};
  gpointer stream = gdk_pixdata_from_pixbuf(&pixdata, pixbuf, rle);
  GdkPixdataDumpType flags = kind;
  if (kind != GDK_PIXDATA_DUMP_MACROS) {
    flags |= GDK_PIXDATA_DUMP_CONST;
  }
  if (is_static) {
    flags |= GDK_PIXDATA_DUMP_STATIC;
  }
  if (decoder && kind != GDK_PIXDATA_DUMP_PIXDATA_STREAM) {
    flags |= GDK_PIXDATA_DUMP_RLE_DECODER;
  }
  GString *text = gdk_pixdata_to_csource(&pixdata, name, flags);
  if (!text) {
    fprintf(stderr, "failed to generate C source for \"%s\"\n", file);
    g_free(stream);
    g_object_unref(pixbuf);
    return 1;
  }
  fputs(text->str, stdout);
  fputc('\n', stdout);
  g_string_free(text, TRUE);
  g_free(stream);
  g_object_unref(pixbuf);
  return 0;
}

int main(int argc, char **argv)
{
  const char *name = "my_pixbuf";
  int rle = 1, decoder = 0, is_static = 1, build_list = 0, i, status = 0;
  GdkPixdataDumpType kind = GDK_PIXDATA_DUMP_PIXDATA_STREAM;
  const char *args[argc + 1];
  int count = 0;
  for (i = 1; i < argc; i++) {
    const char *a = argv[i];
    if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
      csource_usage(stdout);
      return 0;
    } else if (!strcmp(a, "-v") || !strcmp(a, "--version")) {
      puts("gdk-pixbuf-csource (cats-codec)");
      return 0;
    } else if (!strcmp(a, "--stream")) kind = GDK_PIXDATA_DUMP_PIXDATA_STREAM;
    else if (!strcmp(a, "--struct")) kind = GDK_PIXDATA_DUMP_PIXDATA_STRUCT;
    else if (!strcmp(a, "--macros")) kind = GDK_PIXDATA_DUMP_MACROS;
    else if (!strcmp(a, "--rle")) rle = 1;
    else if (!strcmp(a, "--raw")) rle = 0;
    else if (!strcmp(a, "--extern")) is_static = 0;
    else if (!strcmp(a, "--static")) is_static = 1;
    else if (!strcmp(a, "--decoder")) decoder = 1;
    else if (!strcmp(a, "--build-list")) build_list = 1;
    else if (!strcmp(a, "--g-fatal-warnings")) { /* accepted for compatibility */ }
    else if (!strncmp(a, "--name=", 7)) name = a + 7;
    else if (!strcmp(a, "--name") && i + 1 < argc) name = argv[++i];
    else if (a[0] == '-' && a[1]) {
      fprintf(stderr, "gdk-pixbuf-csource: unknown option '%s'\n", a);
      csource_usage(stderr);
      return 1;
    } else args[count++] = a;
  }
  if (build_list) {
    if (count < 2 || count % 2) {
      csource_usage(stderr);
      return 1;
    }
    for (i = 0; i < count && !status; i += 2)
      status = dump(args[i], args[i + 1], rle, decoder, is_static, kind);
  } else {
    if (count != 1) {
      csource_usage(stderr);
      return 1;
    }
    status = dump(name, args[0], rle, decoder, is_static, kind);
  }
  return status;
}

#endif
