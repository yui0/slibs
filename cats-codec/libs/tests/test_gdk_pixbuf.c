/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <unistd.h>
#include <glib/gstdio.h>
#include "gdk-pixbuf/gdk-pixbuf.h"
#include "gdk-pixbuf/gdk-pixdata.h"

G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static const guint8 animated_gif[] = {
  0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x02, 0x00, 0x01, 0x00, 0x81, 0x00,
  0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x21, 0xff, 0x0b, 0x4e, 0x45, 0x54, 0x53, 0x43, 0x41, 0x50, 0x45,
  0x32, 0x2e, 0x30, 0x03, 0x01, 0x01, 0x00, 0x00, 0x21, 0xf9, 0x04, 0x08,
  0x06, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x01,
  0x00, 0x00, 0x08, 0x05, 0x00, 0x01, 0x00, 0x08, 0x08, 0x00, 0x21, 0xf9,
  0x04, 0x04, 0x0c, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x02,
  0x00, 0x01, 0x00, 0x81, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x08, 0x05, 0x00, 0x01, 0x00, 0x08, 0x08, 0x00,
  0x3b,
};

static void test_animation(void)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new();
  for (guint i = 0; i < sizeof(animated_gif); i++) {
    g_assert_true(gdk_pixbuf_loader_write(loader, animated_gif + i, 1, &error));
    g_assert_no_error(error);
  }
  g_assert_true(gdk_pixbuf_loader_close(loader, &error));
  g_assert_no_error(error);
  GdkPixbufAnimation *a = gdk_pixbuf_loader_get_animation(loader);
  g_assert_false(gdk_pixbuf_animation_is_static_image(a));
  g_assert_cmpint(gdk_pixbuf_animation_get_width(a), ==, 2);
  GTimeVal start = {100, 0}, now = {100, 60000};
  g_autoptr(GdkPixbufAnimationIter) iter = gdk_pixbuf_animation_get_iter(a, &start);
  g_clear_object(&loader);
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, 60);
  g_assert_cmpuint(gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter))[0], ==, 255);
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  g_assert_cmpuint(gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter))[1], ==, 255);
  now.tv_usec = 180000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, 60);
  now.tv_usec = 360000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, -1);

  g_autoptr(GInputStream) stream = g_memory_input_stream_new_from_data(animated_gif, sizeof(animated_gif) - 2, NULL);
  g_assert_null(gdk_pixbuf_animation_new_from_stream(stream, NULL, &error));
  g_assert_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE);
}
/* Two frames at 60 and 120 ms. The APNG has a separate blue poster. */
static const guint8 animated_apng[] = {
  0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
  0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01,
  0x08, 0x06, 0x00, 0x00, 0x00, 0xf4, 0x22, 0x7f, 0x8a, 0x00, 0x00, 0x00,
  0x08, 0x61, 0x63, 0x54, 0x4c, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
  0x02, 0x1d, 0x83, 0xf2, 0x5c, 0x00, 0x00, 0x00, 0x11, 0x49, 0x44, 0x41,
  0x54, 0x78, 0x9c, 0x63, 0x64, 0x60, 0xf8, 0xff, 0x9f, 0x81, 0x81, 0x81,
  0x01, 0x00, 0x0b, 0x07, 0x02, 0x00, 0xa5, 0xc9, 0x22, 0xe3, 0x00, 0x00,
  0x00, 0x1a, 0x66, 0x63, 0x54, 0x4c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x03, 0x00, 0x32, 0x00, 0x00, 0xa9, 0x91, 0x51, 0x31,
  0x00, 0x00, 0x00, 0x15, 0x66, 0x64, 0x41, 0x54, 0x00, 0x00, 0x00, 0x01,
  0x78, 0x9c, 0x63, 0xfc, 0xcf, 0xc0, 0xf0, 0x9f, 0x81, 0x81, 0x81, 0x01,
  0x00, 0x0d, 0x05, 0x02, 0x00, 0xe7, 0x5b, 0x27, 0xce, 0x00, 0x00, 0x00,
  0x1a, 0x66, 0x63, 0x54, 0x4c, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
  0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x03, 0x00, 0x19, 0x00, 0x00, 0x70, 0x1f, 0x2b, 0xd9, 0x00,
  0x00, 0x00, 0x15, 0x66, 0x64, 0x41, 0x54, 0x00, 0x00, 0x00, 0x03, 0x78,
  0x9c, 0x63, 0x64, 0xf8, 0xcf, 0xf0, 0x9f, 0x81, 0x81, 0x81, 0x01, 0x00,
  0x0c, 0x06, 0x02, 0x00, 0x86, 0x73, 0x2c, 0xcf, 0x00, 0x00, 0x00, 0x00,
  0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82,
};

static const guint8 animated_webp[] = {
  0x52, 0x49, 0x46, 0x46, 0x84, 0x00, 0x00, 0x00, 0x57, 0x45, 0x42, 0x50,
  0x56, 0x50, 0x38, 0x58, 0x0a, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
  0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0x4e, 0x49, 0x4d, 0x06, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x41, 0x4e, 0x4d, 0x46,
  0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x3c, 0x00, 0x00, 0x02, 0x56, 0x50, 0x38, 0x4c,
  0x0f, 0x00, 0x00, 0x00, 0x2f, 0x01, 0x00, 0x00, 0x00, 0x07, 0x10, 0xfd,
  0x8f, 0xfe, 0x07, 0x22, 0xa2, 0xff, 0x01, 0x00, 0x41, 0x4e, 0x4d, 0x46,
  0x28, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x78, 0x00, 0x00, 0x02, 0x56, 0x50, 0x38, 0x4c,
  0x0f, 0x00, 0x00, 0x00, 0x2f, 0x01, 0x00, 0x00, 0x00, 0x07, 0xd0, 0xff,
  0x88, 0xfe, 0x07, 0x22, 0xa2, 0xff, 0x01, 0x00,
};

static void test_other_animation(const guint8 *data, gsize size, const char *mime, guint poster_channel)
{
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new_with_mime_type(mime, &error);
  g_assert_no_error(error);
  g_assert_nonnull(loader);
  gdk_pixbuf_loader_set_size(loader, 4, 2);
  for (gsize i = 0; i < size;) {
    gsize chunk = MIN(size - i, 7);
    g_assert_true(gdk_pixbuf_loader_write(loader, data + i, chunk, &error));
    g_assert_no_error(error);
    i += chunk;
  }
  g_assert_true(gdk_pixbuf_loader_close(loader, &error));
  g_assert_no_error(error);
  GdkPixbufAnimation *animation = gdk_pixbuf_loader_get_animation(loader);
  g_assert_false(gdk_pixbuf_animation_is_static_image(animation));
  g_assert_cmpint(gdk_pixbuf_animation_get_width(animation), ==, 4);
  g_assert_cmpint(gdk_pixbuf_animation_get_height(animation), ==, 2);
  GTimeVal start = {100, 0}, now = {100, 60000};
  g_autoptr(GdkPixbufAnimationIter) iter = gdk_pixbuf_animation_get_iter(animation, &start);
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, 60);
  g_assert_cmpuint(gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter))[0], ==, 255);
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, 120);
  g_assert_cmpuint(gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter))[1], ==, 255);
  now.tv_usec = 180000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  g_assert_cmpuint(gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter))[0], ==, 255);
  now.tv_usec = 360000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, -1);

  g_autofree gchar *path = NULL;
  int fd = g_file_open_tmp("cats-pixbuf-animation-XXXXXX", &path, &error);
  g_assert_no_error(error);
  g_assert_cmpint(fd, >=, 0);
  close(fd);
  g_assert_true(g_file_set_contents(path, (const char *)data, size, &error));
  g_autoptr(GdkPixbufAnimation) from_file = gdk_pixbuf_animation_new_from_file(path, &error);
  g_assert_no_error(error);
  g_assert_false(gdk_pixbuf_animation_is_static_image(from_file));
  g_autoptr(GdkPixbuf) poster = gdk_pixbuf_new_from_file(path, &error);
  g_unlink(path);
  g_assert_no_error(error);
  g_assert_nonnull(poster);
  g_assert_cmpint(gdk_pixbuf_get_width(poster), ==, 2);
  g_assert_cmpuint(gdk_pixbuf_read_pixels(poster)[poster_channel], ==, 255);

  g_autoptr(GInputStream) truncated = g_memory_input_stream_new_from_data(data, size - 2, NULL);
  g_assert_null(gdk_pixbuf_animation_new_from_stream(truncated, NULL, &error));
  g_assert_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE);
}

G_GNUC_END_IGNORE_DEPRECATIONS

static void on_size(GdkPixbufLoader *loader, int w, int h, gpointer user)
{
  guint *signals = user;
  g_assert_cmpuint((*signals)++, ==, 0);
  g_assert_cmpint(w, ==, 2);
  g_assert_cmpint(h, ==, 1);
  gdk_pixbuf_loader_set_size(loader, 4, 3);
}

static void on_prepared(GdkPixbufLoader *loader, gpointer user)
{
  guint *signals = user;
  g_assert_cmpuint((*signals)++, ==, 1);
  g_assert_nonnull(gdk_pixbuf_loader_get_pixbuf(loader));
}

static void on_updated(GdkPixbufLoader *loader, int x, int y, int w, int h, gpointer user)
{
  (void)loader;
  guint *signals = user;
  g_assert_cmpuint((*signals)++, ==, 2);
  g_assert_cmpint(x, ==, 0);
  g_assert_cmpint(y, ==, 0);
  g_assert_cmpint(w, ==, 4);
  g_assert_cmpint(h, ==, 3);
}

static void on_closed(GdkPixbufLoader *loader, gpointer user)
{
  (void)loader;
  guint *signals = user;
  g_assert_cmpuint((*signals)++, ==, 3);
}

static void test_module(const char *module)
{
  g_autoptr(GError) error = NULL;
  g_autofree gchar *directory = g_dir_make_tmp("cats-pixbuf-modules-XXXXXX", &error);
  g_assert_no_error(error);
  g_autofree gchar *path = g_build_filename(directory, "loaders.cache", NULL);
  g_autofree gchar *contents = g_strdup_printf(
                                 "\"%s\"\n\"catp\" 5 \"\" \"CATS test image\" \"MPL-2.0\"\n"
                                 "\"image/x-cats-test\" \"\"\n\"catp\" \"\"\n\"CATP\" \"\" 100\n", module);
  g_assert_true(g_file_set_contents(path, contents, -1, &error));
  g_assert_true(gdk_pixbuf_init_modules(directory, &error));
  g_assert_true(gdk_pixbuf_init_modules(directory, &error));
  g_assert_no_error(error);
  g_unlink(path);
  g_rmdir(directory);

  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new();
  guint signals = 0;
  g_signal_connect(loader, "size-prepared", G_CALLBACK(on_size), &signals);
  g_signal_connect(loader, "area-prepared", G_CALLBACK(on_prepared), &signals);
  g_signal_connect(loader, "area-updated", G_CALLBACK(on_updated), &signals);
  g_signal_connect(loader, "closed", G_CALLBACK(on_closed), &signals);
  const guint8 data[] = {'C', 'A', 'T', 'P', 0x45};
  g_assert_true(gdk_pixbuf_loader_write(loader, data, 2, &error));
  g_assert_null(gdk_pixbuf_loader_get_format(loader));
  g_autoptr(GBytes) tail = g_bytes_new_static(data + 2, 3);
  g_assert_true(gdk_pixbuf_loader_write_bytes(loader, tail, &error));
  g_assert_no_error(error);
  g_assert_cmpuint(signals, ==, 3);
  GdkPixbuf *p = gdk_pixbuf_loader_get_pixbuf(loader);
  g_assert_cmpuint(gdk_pixbuf_read_pixels(p)[0], ==, 0x45);
  g_assert_true(gdk_pixbuf_loader_close(loader, &error));
  g_assert_true(gdk_pixbuf_loader_close(loader, &error));
  g_assert_cmpuint(signals, ==, 4);
  g_autofree gchar *encoded = NULL;
  gsize length;
  g_assert_true(gdk_pixbuf_save_to_bufferv(p, &encoded, &length, "catp", NULL, NULL, &error));
  g_assert_cmpmem(data, sizeof(data), encoded, length);

  g_autoptr(GdkPixbufLoader) bad = gdk_pixbuf_loader_new_with_mime_type("image/x-cats-test", &error);
  g_assert_no_error(error);
  g_assert_false(gdk_pixbuf_loader_write(bad, (const guint8 *)"FAIL", 4, &error));
  g_assert_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE);
  g_clear_error(&error);
  g_assert_false(gdk_pixbuf_loader_close(bad, &error));
  g_assert_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE);
}

static void test_pixdata_csource(void)
{
  guint8 encoded[] = {130, 0x11, 0x22, 0x33};
  GdkPixdata data = {GDK_PIXBUF_MAGIC_NUMBER, GDK_PIXDATA_HEADER_LENGTH + sizeof(encoded),
                     GDK_PIXDATA_COLOR_TYPE_RGB | GDK_PIXDATA_SAMPLE_WIDTH_8 | GDK_PIXDATA_ENCODING_RLE,
                     6, 2, 1, encoded
                    };
  GString *source = gdk_pixdata_to_csource(&data, "sample", GDK_PIXDATA_DUMP_MACROS |
                    GDK_PIXDATA_DUMP_RLE_DECODER | GDK_PIXDATA_DUMP_CTYPES);
  g_assert_nonnull(source);
  g_assert_nonnull(strstr(source->str, "SAMPLE_RLE_PIXEL_DATA"));
  g_assert_nonnull(strstr(source->str, "SAMPLE_RUN_LENGTH_DECODE"));
  g_assert_nonnull(strstr(source->str, "\\202\\021\\042\\063"));
  g_string_free(source, TRUE);
}

static void test_jpeg_metadata(void)
{
  const guint8 metadata[] = {
    0xff, 0xe1, 0, 34, 'E','x','i','f',0,0,
    'I','I',42,0,8,0,0,0,1,0,0x12,1,3,0,1,0,0,0,6,0,0,0,0,0,0,0,
    0xff, 0xe0, 0, 16, 'J','F','I','F',0,1,2,1,0,72,0,96,0,0
  };
  g_autoptr(GdkPixbuf) pic = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, 4, 2);
  gdk_pixbuf_fill(pic, 0x2080e0ff);
  g_autofree gchar *jpeg = NULL;
  gsize length = 0;
  g_autoptr(GError) error = NULL;
  g_assert_true(gdk_pixbuf_save_to_buffer(pic, &jpeg, &length, "jpeg", &error, NULL));
  g_assert_no_error(error);
  g_autoptr(GByteArray) input = g_byte_array_new();
  g_byte_array_append(input, (guint8 *)jpeg, 2);
  g_byte_array_append(input, metadata, sizeof metadata);
  g_byte_array_append(input, (guint8 *)jpeg + 2, length - 2);
  g_autoptr(GInputStream) stream = g_memory_input_stream_new_from_data(input->data, input->len, NULL);
  g_autoptr(GdkPixbuf) scaled = gdk_pixbuf_new_from_stream_at_scale(stream, 8, 4, TRUE, NULL, &error);
  g_assert_no_error(error);
  g_assert_nonnull(scaled);
  g_assert_cmpstr(gdk_pixbuf_get_option(scaled, "orientation"), ==, "6");
  g_assert_cmpstr(gdk_pixbuf_get_option(scaled, "x-dpi"), ==, "72");
  g_assert_cmpstr(gdk_pixbuf_get_option(scaled, "y-dpi"), ==, "96");
  g_autoptr(GdkPixbuf) rotated = gdk_pixbuf_apply_embedded_orientation(scaled);
  g_assert_cmpint(gdk_pixbuf_get_width(rotated), ==, 4);
  g_assert_cmpint(gdk_pixbuf_get_height(rotated), ==, 8);
  g_assert_null(gdk_pixbuf_get_option(rotated, "orientation"));
  g_assert_cmpstr(gdk_pixbuf_get_option(rotated, "x-dpi"), ==, "72");
}

/* Compare the multi-band path with one continuous transform. Odd dimensions
   force fractional filter positions on both sides of every band boundary. */
static void test_icon_scale_mutation(void)
{
  g_autoptr(GdkPixbuf) src = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 64, 64);
  gdk_pixbuf_fill(src, 0xff0000ff);
  g_autoptr(GdkPixbuf) first = gdk_pixbuf_scale_simple(src, 32, 32, GDK_INTERP_BILINEAR);
  gdk_pixbuf_fill(first, 0);
  g_autoptr(GdkPixbuf) second = gdk_pixbuf_scale_simple(src, 32, 32, GDK_INTERP_BILINEAR);
  g_assert_cmpint(gdk_pixbuf_read_pixels(second)[0], ==, 255);
  gdk_pixbuf_get_pixels(src)[0] = 0;
  g_autoptr(GdkPixbuf) third = gdk_pixbuf_scale_simple(src, 32, 32, GDK_INTERP_BILINEAR);
  g_assert_cmpint(gdk_pixbuf_read_pixels(third)[0], ==, 191);
}

static void test_large_downscale(void)
{
  for (int alpha = 0; alpha <= 1; alpha++) {
    GdkPixbuf *src = gdk_pixbuf_new(GDK_COLORSPACE_RGB, alpha, 8, 1051, 1001);
    guint8 *pixels = gdk_pixbuf_get_pixels(src);
    for (gsize i = 0; i < gdk_pixbuf_get_byte_length(src); i++)
      pixels[i] = (guint8)(i * 37 + i / 113);
    GdkPixbuf *expected = gdk_pixbuf_new(GDK_COLORSPACE_RGB, alpha, 8, 251, 197);
    gdk_pixbuf_scale(src, expected, 0, 0, 251, 197, 0, 0, 251.0 / 1051, 197.0 / 1001, GDK_INTERP_BILINEAR);
    GdkPixbuf *actual = gdk_pixbuf_scale_simple(src, 251, 197, GDK_INTERP_BILINEAR);
    g_assert_cmpmem(gdk_pixbuf_read_pixels(actual), gdk_pixbuf_get_byte_length(actual),
                    gdk_pixbuf_read_pixels(expected), gdk_pixbuf_get_byte_length(expected));
    g_object_unref(actual);
    g_object_unref(expected);

    /* One-row calls use the uncached sampler. Check thumbnail reductions
       both inside and beyond the weight cache limit. */
    for (int w = 20; w <= 40; w += 20) {
      g_autoptr(GdkPixbuf) ref = gdk_pixbuf_new(GDK_COLORSPACE_RGB, alpha, 8, w, 39);
      for (int y = 0; y < 39; y++)
        gdk_pixbuf_scale(src, ref, 0, y, w, 1, 0, 0, w / 1051.0, 39.0 / 1001, GDK_INTERP_TILES);
      g_autoptr(GdkPixbuf) thumb = gdk_pixbuf_scale_simple(src, w, 39, GDK_INTERP_TILES);
      g_assert_cmpmem(gdk_pixbuf_read_pixels(thumb), gdk_pixbuf_get_byte_length(thumb),
                      gdk_pixbuf_read_pixels(ref), gdk_pixbuf_get_byte_length(ref));
    }
    g_object_unref(src);
  }
}

static void test_interpolation(void)
{
  g_autoptr(GdkPixbuf) source = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 8, 1);
  guchar *pixels = gdk_pixbuf_get_pixels(source);
  for (int i = 0; i < 8; i++) {
    const guchar value[] = {i & 1 ? 255 : 0, 0, i & 1 ? 0 : 255, i & 1 ? 0 : 255};
    memcpy(pixels + i * 4, value, sizeof value);
  }
  const guchar average[] = {0, 0, 255, 127};
  for (int interpolation = GDK_INTERP_TILES; interpolation <= GDK_INTERP_HYPER; interpolation++) {
    g_autoptr(GdkPixbuf) small = gdk_pixbuf_scale_simple(source, 1, 1, interpolation);
    g_assert_nonnull(small);
    g_assert_cmpmem(gdk_pixbuf_read_pixels(small), 4, average, 4);
  }
  g_autoptr(GdkPixbuf) fractional = gdk_pixbuf_scale_simple(source, 10, 1, GDK_INTERP_BILINEAR);
  g_assert_nonnull(fractional);
  const guchar *fractional_row = gdk_pixbuf_read_pixels(fractional);
  g_assert_cmpint(ABS((int)fractional_row[11] - 111), <=, 1);
  g_autoptr(GdkPixbuf) direct = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 8, 1);
  gdk_pixbuf_scale(source, direct, 0, 0, 8, 1, 0, 0, 1, 1, GDK_INTERP_NEAREST);
  g_assert_cmpmem(gdk_pixbuf_read_pixels(direct), 32, pixels, 32);
  gdk_pixbuf_scale(source, direct, 0, 0, 8, 1, 0, 0, 1, 1, GDK_INTERP_HYPER);
  const guchar *row = gdk_pixbuf_read_pixels(direct);
  g_assert_cmpint(row[3], <, 255);
  g_assert_cmpint(row[7], >, 0);
  g_assert_cmpint(row[0], ==, 0);
  g_assert_cmpint(row[4], ==, 0);
}

static void test_ico(void)
{
  GError *error = NULL;
  /* 2x2 8-bit DIB icon: palette red/green, bottom-up rows, AND mask makes pixel (1,0) transparent */
  const guint8 ico[] = {0,0,1,0,1,0, 2,2,2,0,1,0,8,0, 0,0,0,0, 22,0,0,0};
  guint8 dib[40 + 8 + 8 + 8] = {40,0,0,0, 2,0,0,0, 4,0,0,0, 1,0, 8,0};
  guint8 *q = dib + 40;
  q[0]=0; q[1]=0; q[2]=255; q[3]=0;  q[4]=0; q[5]=255; q[6]=0; q[7]=0;   /* 0 red, 1 green (BGRA) */
  q += 8;
  q[0]=0; q[1]=1; q[4]=1; q[5]=1;   /* bottom row: R G ; top row: G G */
  q += 8;
  q[0]=0x40; q[4]=0;                /* mask: bottom row pixel 1 transparent */
  /* rows are bottom-up: first stored row is the bottom row */
  guint8 file[sizeof ico + sizeof dib];
  memcpy(file, ico, sizeof ico);
  file[14] = sizeof dib; dib[32] = 2;
  memcpy(file + sizeof ico, dib, sizeof dib);
  g_autoptr(GInputStream) st = g_memory_input_stream_new_from_data(file, sizeof file, NULL);
  GdkPixbuf *pb = gdk_pixbuf_new_from_stream(st, NULL, &error);
  g_assert_no_error(error);
  g_assert_nonnull(pb);
  g_assert_cmpint(gdk_pixbuf_get_width(pb), ==, 2);
  const guint8 *px = gdk_pixbuf_read_pixels(pb);
  g_assert_cmpuint(px[0], ==, 0);   g_assert_cmpuint(px[1], ==, 255); /* top-left green */
  g_assert_cmpuint(px[8], ==, 255); g_assert_cmpuint(px[11], ==, 255); /* bottom-left red */
  g_assert_cmpuint(px[15], ==, 0);                                      /* bottom-right transparent */
  g_object_unref(pb);

  /* PNG-payload round trip */
  GdkPixbuf *src = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 16, 16);
  gdk_pixbuf_fill(src, 0x11223344u);
  gchar *buf; gsize len;
  g_assert_true(gdk_pixbuf_save_to_buffer(src, &buf, &len, "ico", &error, NULL));
  g_assert_no_error(error);
  g_autoptr(GInputStream) st2 = g_memory_input_stream_new_from_data(buf, len, NULL);
  GdkPixbuf *back = gdk_pixbuf_new_from_stream(st2, NULL, &error);
  g_assert_no_error(error);
  g_assert_cmpmem(gdk_pixbuf_read_pixels(back), 16*16*4, gdk_pixbuf_read_pixels(src), 16*16*4);
  g_object_unref(back); g_object_unref(src); g_free(buf);
}

static GdkPixbuf *load_svg_string(const char *svg)
{
  GError *error = NULL;
  g_autoptr(GInputStream) st = g_memory_input_stream_new_from_data(g_strdup(svg), strlen(svg), g_free);
  GdkPixbuf *pb = gdk_pixbuf_new_from_stream(st, NULL, &error);
  g_assert_no_error(error);
  g_assert_nonnull(pb);
  return pb;
}

static const guint8 *pixel_at(GdkPixbuf *pb, int x, int y)
{
  return gdk_pixbuf_read_pixels(pb) + y * gdk_pixbuf_get_rowstride(pb) + x * gdk_pixbuf_get_n_channels(pb);
}

static guint svg_ink(GdkPixbuf *pb, int left, int top, int right, int bottom)
{
  guint count = 0;
  for (int y = top; y < bottom; y++)
    for (int x = left; x < right; x++)
      count += pixel_at(pb, x, y)[3] >= 64;
  return count;
}

static void test_svg_filter_noise_morphology(void)
{
  g_autoptr(GdkPixbuf) pb = load_svg_string(
    "<svg xmlns='http://www.w3.org/2000/svg' width='120' height='80'>"
    "<filter id='f' x='0' y='0' width='1' height='1'><feTurbulence type='fractalNoise' baseFrequency='0.05' numOctaves='2' seed='3'/></filter>"
    "<filter id='m' x='-1' y='-1' width='3' height='3'><feMorphology operator='dilate' radius='4'/></filter>"
    "<rect width='60' height='80' filter='url(#f)'/>"
    "<rect x='90' y='30' width='4' height='4' fill='black' filter='url(#m)'/></svg>");
  g_assert_nonnull(pb);
  g_assert_cmpuint(svg_ink(pb, 0, 0, 60, 80), >, 4000);       /* noise covers its rect */
  g_assert_cmpuint(svg_ink(pb, 60, 0, 86, 80), ==, 0);
  g_assert_cmpuint(svg_ink(pb, 86, 26, 98, 38), >=, 100);     /* 4x4 square dilated to ~12x12 */
}

static void test_svg_text_path(void)
{
  g_autoptr(GdkPixbuf) pb = load_svg_string(
    "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' width='144' height='120'>"
    "<defs>"
    "<path id='h' d='M10 24 H130'/><path id='q' d='M10 80 Q70 12 130 80' />"
    "<path id='v' d='M0 0 H60' transform='translate(119 42) rotate(90)'/>"
    "<path id='short' d='M10 112 H65' pathLength='110'/>"
    "</defs>"
    "<g font-family='DejaVu Sans' font-size='16'>"
    "<text text-anchor='middle' fill='red'><textPath href='#h' startOffset='50%'>ABCDE</textPath></text>"
    "<text text-anchor='middle' fill='blue'><textPath xlink:href='#q' startOffset='50%'><tspan fill='green'>ABC</tspan><tspan>DEF</tspan></textPath></text>"
    "<text fill='black'><textPath href='#v' startOffset='10'>X<tspan dy='3'>Y</tspan></textPath></text>"
    "<text fill='darkred'><textPath href='#short' startOffset='22'>ABCDEF</textPath></text>"
    "</g>"
    "</svg>");
  /* The top text is centered at distance 50% along a horizontal path. */
  g_assert_cmpuint(svg_ink(pb, 41, 10, 98, 24), >, 150);
  g_assert_cmpuint(svg_ink(pb, 0, 0, 39, 30), ==, 0);
  g_assert_cmpuint(svg_ink(pb, 102, 0, 144, 30), ==, 0);
  /* A curved path, a transformed vertical path, and a calibrated pathLength. */
  g_assert_cmpuint(svg_ink(pb, 35, 32, 110, 56), >, 150);
  g_assert_cmpuint(svg_ink(pb, 114, 52, 132, 75), >, 35);
  g_assert_cmpuint(svg_ink(pb, 0, 98, 20, 113), ==, 0);
  g_assert_cmpuint(svg_ink(pb, 21, 98, 31, 113), >, 20);
  g_assert_cmpuint(svg_ink(pb, 70, 98, 110, 113), ==, 0);

  g_clear_object(&pb);
  pb = load_svg_string(
    "<svg xmlns='http://www.w3.org/2000/svg' width='140' height='70'>"
    "<path id='h' d='M10 20H130'/>"
    "<text font-family='DejaVu Sans' font-size='14' x='8' y='65' dy='-2' fill='blue'><textPath href='#h' startOffset='20'>ABCDE</textPath></text>"
    "<text font-family='DejaVu Sans' font-size='14' fill='red'><textPath path='M10 46H130' side='right' startOffset='10'>ABC</textPath></text>"
    "<text font-family='DejaVu Sans' font-size='14' fill='black'><textPath href='#h'>A</textPath><tspan>B</tspan></text>"
    "</svg>");
  /* Inline data and side=right put the inverted glyphs below the path. */
  g_assert_cmpuint(svg_ink(pb, 85, 34, 130, 46), ==, 0);
  g_assert_cmpuint(svg_ink(pb, 87, 46, 123, 58), >, 65);
  g_assert_cmpuint(svg_ink(pb, 0, 33, 80, 65), ==, 0);
  /* Text following a textPath starts at the end of the path. */
  g_assert_cmpuint(svg_ink(pb, 130, 8, 140, 22), >, 25);
  g_assert_cmpuint(svg_ink(pb, 100, 2, 129, 25), ==, 0);
}

static void test_svg_markers(void)
{
  g_autoptr(GdkPixbuf) pb = load_svg_string(
    "<svg xmlns='http://www.w3.org/2000/svg' width='54' height='33'>"
    "<defs>"
    "<marker id='auto' viewBox='0 0 4 4' refX='1' refY='2' markerWidth='4' markerHeight='4' orient='auto-start-reverse'>"
    "<path d='M1 1h2v2H1z' fill='context-stroke'/>"
    "</marker>"
    "<marker id='explicit' viewBox='0 0 8 4' refX='2' refY='2' markerWidth='4' markerHeight='4' orient='.25turn' markerUnits='userSpaceOnUse'>"
    "<path d='M0 0h12v4H0z' fill='blue'/>"
    "</marker>"
    "<marker id='mid' markerWidth='4' markerHeight='4' refX='1' refY='1' orient='auto' markerUnits='userSpaceOnUse'>"
    "<path d='M1 0h3v2H1z' fill='lime'/>"
    "</marker>"
    "</defs>"
    "<style>.ends { marker: url(#auto); marker-mid: none; }</style>"
    "<g fill='none' stroke='red' stroke-width='2'>"
    "<path class='ends' d='M10 8C15 8 20 14 20 20'/>"
    "<path d='M24 8A6 6 0 0 1 36 8' marker-start='url(#auto)' marker-end='url(#auto)'/>"
    "<polyline points='8 22 14 22 14 28' marker-mid='url(#mid)'/>"
    "<line x1='40' x2='48' y1='21' y2='21' marker-end='url(#explicit)'/>"
    "</g>"
    "</svg>");
  g_assert_cmpuint(pixel_at(pb, 6, 8)[0], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 5, 8)[3], ==, 0);
  g_assert_cmpuint(pixel_at(pb, 20, 23)[0], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 36, 10)[0], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 24, 12)[3], ==, 0);
  g_assert_cmpuint(pixel_at(pb, 14, 22)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 48, 23)[2], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 48, 24)[3], ==, 0);

  g_clear_object(&pb);
  pb = load_svg_string(
    "<svg xmlns='http://www.w3.org/2000/svg' width='48' height='24'>"
    "<defs>"
    "<marker id='s' markerWidth='4' markerHeight='4' refX='2' refY='2' markerUnits='userSpaceOnUse'><rect width='4' height='4' fill='red'/></marker>"
    "<marker id='m' markerWidth='4' markerHeight='4' refX='2' refY='2' markerUnits='userSpaceOnUse'><rect width='4' height='4' fill='lime'/></marker>"
    "<marker id='e' markerWidth='4' markerHeight='4' refX='2' refY='2' markerUnits='userSpaceOnUse'><rect width='4' height='4' fill='blue'/></marker>"
    "</defs>"
    "<path d='M4 4L10 4L16 4M22 4L28 4L34 4M42 4' fill='none' marker-start='url(#s)' marker-mid='url(#m)' marker-end='url(#e)'/>"
    "<path d='M4 12L10 12L10 17Z M20 12L26 12L26 17Z' fill='none' marker-start='url(#s)' marker-mid='url(#m)' marker-end='url(#e)'/>"
    "<rect x='36' y='14' width='8' height='5' fill='none' marker-start='url(#s)' marker-mid='url(#m)' marker-end='url(#e)'/>"
    "<circle cx='31' cy='19' r='3' fill='none' marker-start='url(#s)' marker-mid='url(#m)' marker-end='url(#e)'/>"
    "</svg>");
  g_assert_cmpuint(pixel_at(pb, 4, 4)[0], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 10, 4)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 16, 4)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 22, 4)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 34, 4)[2], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 4, 12)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 20, 12)[2], ==, 255);

  g_clear_object(&pb);
  pb = load_svg_string(
    "<svg xmlns='http://www.w3.org/2000/svg' width='36' height='18'>"
    "<defs>"
    "<linearGradient id='g' gradientUnits='userSpaceOnUse' x1='0' x2='36'><stop stop-color='red'/><stop offset='1' stop-color='blue'/></linearGradient>"
    "<marker id='m' refX='2' refY='2' markerWidth='6' markerHeight='4' markerUnits='userSpaceOnUse' orient='auto' overflow='visible'>"
    "<path d='M0 0h9v4H0z' fill='context-stroke'/>"
    "</marker>"
    "<marker id='loop' refX='2' refY='2' markerWidth='4' markerHeight='4' markerUnits='userSpaceOnUse'>"
    "<path d='M0 0h4v4H0z' fill='lime' marker-end='url(#loop)'/>"
    "</marker>"
    "</defs>"
    "<path d='M5 5L30 5' marker-start='url(#m)' marker-end='url(#m)' stroke='url(#g)' stroke-width='2'/>"
    "<path d='M5 13L24 13' marker-end='url(#loop)' stroke='red'/>"
    "</svg>");
  g_assert_cmpuint(pixel_at(pb, 34, 3)[3], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 24, 13)[1], ==, 255);
  /* The gradient continues from the line into both markers in line coordinates. */
  g_assert_cmpmem(pixel_at(pb, 5, 3), 4, pixel_at(pb, 5, 5), 4);
  g_assert_cmpmem(pixel_at(pb, 30, 3), 4, pixel_at(pb, 30, 5), 4);
  g_assert_cmpuint(pixel_at(pb, 5, 3)[0], >, pixel_at(pb, 30, 3)[0]);
}

static void test_svg_patterns(void)
{
  g_autoptr(GdkPixbuf) pb = load_svg_string(
    "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' width='24' height='12'>"
    "<defs fill='red'>"
    "<pattern id='base' patternUnits='userSpaceOnUse' width='4' height='4' viewBox='0 0 2 4' "
      "preserveAspectRatio='xMaxYMin meet'><rect width='2' height='4'/></pattern>"
    "<pattern id='via' xlink:href='#base' patternTransform='translate(1 2)' fill='blue'/>"
    "<pattern id='box' x='.25' width='.5' height='1' patternContentUnits='objectBoundingBox'>"
      "<rect width='.25' height='.5' fill='lime'/></pattern>"
    "<pattern id='square' width='.5' height='1' viewBox='0 0 4 4'>"
      "<rect width='4' height='4' fill='blue'/></pattern>"
    "<pattern id='loop' href='#loop' width='.5' height='1'/>"
    "<pattern id='solid' patternUnits='userSpaceOnUse' width='4' height='4'>"
      "<rect width='4' height='4' fill='blue'/></pattern>"
    "<pattern id='nested' patternUnits='userSpaceOnUse' width='4' height='4'>"
      "<rect width='2' height='4' fill='url(#solid)'/></pattern>"
    "</defs>"
    "<rect width='24' height='4' fill='url(#via)' fill-opacity='.5'/>"
    "<rect x='4' y='4' width='16' height='4' fill='url(#box)'/>"
    "<rect y='8' width='8' height='4' fill='url(#square)'/>"
    "<rect x='8' y='8' width='4' height='4' fill='url(#loop) lime'/>"
    "<rect x='14' y='9' width='8' height='2' fill='none' stroke='url(#nested)' stroke-width='2'/>"
    "</svg>");
  g_assert_cmpuint(pixel_at(pb, 0, 1)[0], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 0, 1)[2], ==, 0);
  g_assert_cmpuint(pixel_at(pb, 0, 1)[3], ==, 128);
  g_assert_cmpuint(pixel_at(pb, 1, 1)[3], ==, 0);
  g_assert_cmpuint(pixel_at(pb, 4, 1)[3], ==, 128);
  g_assert_cmpuint(pixel_at(pb, 8, 4)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 10, 4)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 12, 4)[3], ==, 0);
  g_assert_cmpuint(pixel_at(pb, 8, 6)[3], ==, 0);
  g_assert_cmpuint(pixel_at(pb, 2, 8)[2], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 6, 11)[2], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 9, 9)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 16, 8)[2], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 18, 8)[3], ==, 0);
}

static void test_svg_features(void)
{
  /* CSS class and descendant selectors */
  GdkPixbuf *pb = load_svg_string("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
    "<style>.a{fill:#ff0000} g > rect.b{fill:#0000ff}</style>"
    "<rect class='a' width='8' height='16'/><g><rect class='b' x='8' width='8' height='16'/></g></svg>");
  g_assert_cmpuint(pixel_at(pb, 2, 8)[0], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 2, 8)[2], ==, 0);
  g_assert_cmpuint(pixel_at(pb, 12, 8)[2], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 12, 8)[0], ==, 0);
  g_object_unref(pb);

  /* luminance mask: left half opaque, right half hidden */
  pb = load_svg_string("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
    "<mask id='m'><rect width='8' height='16' fill='#fff'/></mask>"
    "<rect width='16' height='16' fill='#00ff00' mask='url(#m)'/></svg>");
  g_assert_cmpuint(pixel_at(pb, 2, 8)[3], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 13, 8)[3], ==, 0);
  g_object_unref(pb);

  /* filter: blur spreads alpha outside the shape; offset moves it */
  pb = load_svg_string("<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32'>"
    "<filter id='b'><feGaussianBlur stdDeviation='2'/></filter>"
    "<filter id='o' x='-1' y='-1' width='3' height='3'><feOffset dx='8' dy='0'/></filter>"
    "<rect x='12' y='12' width='8' height='8' fill='#000' filter='url(#b)'/></svg>");
  g_assert_cmpuint(pixel_at(pb, 11, 16)[3], >, 0);
  g_assert_cmpuint(pixel_at(pb, 11, 16)[3], <, 255);
  g_assert_cmpuint(pixel_at(pb, 16, 16)[3], >, 200);
  g_object_unref(pb);

  pb = load_svg_string("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
    "<image width='16' height='16' href='data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+KAAAADklEQVR4nGP4z8DwH4QBEfcD/ePF9e8AAAAASUVORK5CYII= '/></svg>");
  g_assert_cmpuint(pixel_at(pb, 8, 8)[0], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 8, 1)[3], ==, 0);
  g_object_unref(pb);

  pb = load_svg_string("<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16'>"
    "<filter id='x' color-interpolation-filters='sRGB'><feComponentTransfer>"
    "<feFuncR type='table' tableValues='1 0'/><feFuncG type='discrete' tableValues='0 1'/>"
    "<feFuncB type='gamma' exponent='2'/><feFuncA type='linear' slope='.5'/>"
    "</feComponentTransfer></filter><rect width='16' height='16' fill='#408080' filter='url(#x)'/></svg>");
  g_assert_cmpuint(pixel_at(pb, 8, 8)[0], >=, 189);
  g_assert_cmpuint(pixel_at(pb, 8, 8)[1], ==, 255);
  g_assert_cmpuint(pixel_at(pb, 8, 8)[2], >=, 63);
  g_assert_cmpuint(pixel_at(pb, 8, 8)[3], ==, 128);
  g_object_unref(pb);

  /* text draws some ink */
  pb = load_svg_string("<svg xmlns='http://www.w3.org/2000/svg' width='64' height='24'>"
    "<text x='2' y='18' font-size='20' fill='#000'>MMM</text></svg>");
  int ink = 0;
  for (int y = 0; y < 24; y++)
    for (int x = 0; x < 64; x++)
      ink += pixel_at(pb, x, y)[3] > 128;
  g_assert_cmpint(ink, >, 100);
  g_object_unref(pb);
}

static void test_thumbnail_text(void)
{
  g_autoptr(GdkPixbuf) src = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, 2, 2);
  gdk_pixbuf_fill(src, 0x123456ff);
  g_autofree gchar *buf = NULL;
  gsize len;
  GError *error = NULL;
  g_assert_true(gdk_pixbuf_save_to_buffer(src, &buf, &len, "png", &error,
                "tEXt::Thumb::URI", "file:///a%20b.jpg", "tEXt::Thumb::MTime", "123", NULL));
  g_assert_no_error(error);
  g_autoptr(GInputStream) stream = g_memory_input_stream_new_from_data(buf, len, NULL);
  g_autoptr(GdkPixbuf) back = gdk_pixbuf_new_from_stream(stream, NULL, &error);
  g_assert_no_error(error);
  g_assert_cmpstr(gdk_pixbuf_get_option(back, "tEXt::Thumb::URI"), ==, "file:///a%20b.jpg");
  g_assert_cmpstr(gdk_pixbuf_get_option(back, "tEXt::Thumb::MTime"), ==, "123");
}

static void test_float_formats(void)
{
  GError *error = NULL;
  GdkPixbuf *src = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 21, 13);
  guint8 *q = gdk_pixbuf_get_pixels(src);
  int stride = gdk_pixbuf_get_rowstride(src);
  for (int y = 0; y < 13; y++) {
    for (int x = 0; x < 21; x++) {
      guint8 *d = q + y * stride + x * 4;
      d[0] = x * 12; d[1] = y * 19; d[2] = 255 - x * 5; d[3] = 200 + y;
    }
  }
  const char *types[] = {"exr", "hdr"};
  for (int t = 0; t < 2; t++) {
    gchar *buf; gsize len;
    g_assert_true(gdk_pixbuf_save_to_buffer(src, &buf, &len, types[t], &error, NULL));
    g_assert_no_error(error);
    g_autoptr(GInputStream) st = g_memory_input_stream_new_from_data(buf, len, NULL);
    GdkPixbuf *back = gdk_pixbuf_new_from_stream(st, NULL, &error);
    g_assert_no_error(error);
    g_assert_nonnull(back);
    g_assert_cmpint(gdk_pixbuf_get_width(back), ==, 21);
    g_assert_cmpint(gdk_pixbuf_get_height(back), ==, 13);
    int bs = gdk_pixbuf_get_rowstride(back), nc = gdk_pixbuf_get_n_channels(back);
    const guint8 *b = gdk_pixbuf_read_pixels(back);
    for (int y = 0; y < 13; y++) {
      for (int x = 0; x < 21; x++) {
        for (int k = 0; k < (t == 0 ? 4 : 3); k++) {
          int e = (int)b[y * bs + x * nc + k] - (int)q[y * stride + x * 4 + k];
          int lim = t == 0 ? 1 : 24; /* RGBE shares one exponent per pixel */
          g_assert_cmpint(e < 0 ? -e : e, <=, lim);
        }
      }
    }
    g_object_unref(back);
    g_free(buf);
  }
  g_object_unref(src);
}

G_GNUC_BEGIN_IGNORE_DEPRECATIONS
static void test_jxl_animation(void)
{
  const char *path = "../tests/fixtures/jxl-animation.jxl";
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkPixbufAnimation) animation = gdk_pixbuf_animation_new_from_file(path, &error);
  g_assert_no_error(error);
  g_assert_nonnull(animation);
  g_assert_false(gdk_pixbuf_animation_is_static_image(animation));
  g_assert_cmpint(gdk_pixbuf_animation_get_width(animation), ==, 4);
  GTimeVal now = {1, 0};
  g_autoptr(GdkPixbufAnimationIter) iter = gdk_pixbuf_animation_get_iter(animation, &now);
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, 100);
  const guint8 *pixel = gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter));
  g_assert_cmpuint(pixel[0], ==, 230);
  now.tv_usec = 100000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(iter), ==, 200);
  pixel = gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter));
  g_assert_cmpuint(pixel[1], ==, 230);
  now.tv_usec = 300000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  pixel = gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter));
  g_assert_cmpuint(pixel[2], ==, 230);
  now.tv_usec = 600000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  pixel = gdk_pixbuf_read_pixels(gdk_pixbuf_animation_iter_get_pixbuf(iter));
  g_assert_cmpuint(pixel[0], ==, 230);
  g_autoptr(GdkPixbuf) still = gdk_pixbuf_new_from_file(path, &error);
  g_assert_no_error(error);
  g_assert_nonnull(still);
  g_assert_cmpuint(gdk_pixbuf_read_pixels(still)[0], ==, 230);
}
static void test_jxl_composite(void)
{
  const char *path = "../tests/fixtures/jxl-animation-composite.jxl";
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkPixbufAnimation) animation = gdk_pixbuf_animation_new_from_file(path, &error);
  g_assert_no_error(error);
  g_assert_nonnull(animation);
  g_assert_cmpint(gdk_pixbuf_animation_get_width(animation), ==, 5);
  g_assert_cmpint(gdk_pixbuf_animation_get_height(animation), ==, 4);
  GTimeVal now = {1, 0};
  g_autoptr(GdkPixbufAnimationIter) iter = gdk_pixbuf_animation_get_iter(animation, &now);
  now.tv_usec = 100000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  GdkPixbuf *pixels = gdk_pixbuf_animation_iter_get_pixbuf(iter);
  const guint8 *p = gdk_pixbuf_read_pixels(pixels);
  g_assert_cmpuint(p[0], ==, 16);
  g_assert_cmpuint(p[1], ==, 70);
  g_assert_cmpuint(p[2], ==, 220);
  g_assert_cmpuint(p[3], ==, 180);
  p += gdk_pixbuf_get_rowstride(pixels) + 4;
  g_assert_cmpuint(p[0], ==, 131);
  g_assert_cmpuint(p[3], ==, 218);
}
static void test_jxl_xyb(void)
{
  const char *path = "../tests/fixtures/jxl-animation-xyb-vardct.jxl";
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkPixbufAnimation) anim = gdk_pixbuf_animation_new_from_file(path, &error);
  g_assert_no_error(error);
  g_assert_nonnull(anim);
  g_assert_cmpint(gdk_pixbuf_animation_get_width(anim), ==, 5);
  g_assert_cmpint(gdk_pixbuf_animation_get_height(anim), ==, 4);
  GTimeVal now = {1, 0};
  g_autoptr(GdkPixbufAnimationIter) iter = gdk_pixbuf_animation_get_iter(anim, &now);
  now.tv_usec = 100000;
  g_assert_true(gdk_pixbuf_animation_iter_advance(iter, &now));
  GdkPixbuf *frame = gdk_pixbuf_animation_iter_get_pixbuf(iter);
  const guint8 *bg = pixel_at(frame, 0, 0);
  const guint8 *over = pixel_at(frame, 1, 1);
  const guint8 expected_bg[] = {14, 69, 220, 180}, expected_over[] = {131, 52, 103, 217};
  for (guint c = 0; c < 4; c++) {
    g_assert_cmpint(ABS((int)bg[c] - expected_bg[c]), <=, 1);
    g_assert_cmpint(ABS((int)over[c] - expected_over[c]), <=, 1);
  }
}
G_GNUC_END_IGNORE_DEPRECATIONS

/* libjxl 0.11 encodes with its own decode output as the reference: P3 modular must stay unconverted,
 * photon noise VarDCT must match within 1. */
static void test_jxl_libjxl_reference(void)
{
  static const char *names[] = {"jxl-libjxl-p3-modular", "jxl-libjxl-noise"};
  for (guint i = 0; i < G_N_ELEMENTS(names); i++) {
    g_autoptr(GError) error = NULL;
    g_autofree gchar *path = g_strdup_printf("../tests/fixtures/%s.jxl", names[i]);
    g_autofree gchar *ref_path = g_strdup_printf("../tests/fixtures/%s.rgba", names[i]);
    g_autofree gchar *ref = NULL;
    gsize ref_n = 0;
    g_assert_true(g_file_get_contents(ref_path, &ref, &ref_n, &error));
    g_assert_cmpuint(ref_n, ==, 96 * 64 * 4);
    GdkPixbuf *pb = gdk_pixbuf_new_from_file(path, &error);
    g_assert_no_error(error);
    g_assert_cmpint(gdk_pixbuf_get_width(pb), ==, 96);
    g_assert_cmpint(gdk_pixbuf_get_height(pb), ==, 64);
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 96; x++)
        for (int c = 0; c < 3; c++)
          g_assert_cmpint(ABS((int)pixel_at(pb, x, y)[c] - (guint8)ref[(y * 96 + x) * 4 + c]), <=, 1);
    g_object_unref(pb);
  }
}

static void test_raw_preview(void)
{
  static const char *const names[] = {"raw-cr2-like.cr2", "raw-nef-like.nef", "raw-raf-like.raf"};
  for (guint i = 0; i < G_N_ELEMENTS(names); i++) {
    g_autoptr(GError) error = NULL;
    g_autofree gchar *path = g_strconcat("../tests/fixtures/", names[i], NULL);
    GdkPixbufFormat *format = gdk_pixbuf_get_file_info(path, NULL, NULL);
    g_assert_nonnull(format);
    g_assert_cmpstr(gdk_pixbuf_format_get_name(format), ==, "raw");
    GdkPixbuf *pb = gdk_pixbuf_new_from_file(path, &error);
    g_assert_no_error(error);
    g_assert_cmpint(gdk_pixbuf_get_width(pb), ==, 160);
    g_assert_cmpint(gdk_pixbuf_get_height(pb), ==, 120);
    g_object_unref(pb);
  }
}

static void test_avif(void)
{
  /* fixtures: libavif/libaom encodes; plain 4:2:0, 10-bit 4:4:4 with a separate alpha item, grid, irot+premultiplied alpha */
  static const struct { const char *name; int w, h, alpha; } cases[] = {
    {"avif-420-8.avif", 96, 64, 0}, {"avif-444-10-alpha.avif", 64, 48, 1},
    {"avif-grid-420.avif", 160, 144, 0}, {"avif-irot-alpha.avif", 48, 80, 1}, {"avif-intrabc.avif", 160, 96, 0}, {"avif-filmgrain.avif", 144, 80, 0},
  };
  for (guint i = 0; i < G_N_ELEMENTS(cases); i++) {
    g_autoptr(GError) error = NULL;
    g_autofree gchar *path = g_strconcat("../tests/fixtures/", cases[i].name, NULL);
    GdkPixbufFormat *format = gdk_pixbuf_get_file_info(path, NULL, NULL);
    g_assert_nonnull(format);
    g_assert_cmpstr(gdk_pixbuf_format_get_name(format), ==, "avif");
    g_assert_false(gdk_pixbuf_format_is_writable(format));
    GdkPixbuf *pb = gdk_pixbuf_new_from_file(path, &error);
    g_assert_no_error(error);
    g_assert_nonnull(pb);
    g_assert_cmpint(gdk_pixbuf_get_width(pb), ==, cases[i].w);
    g_assert_cmpint(gdk_pixbuf_get_height(pb), ==, cases[i].h);
    g_assert_cmpint(gdk_pixbuf_get_has_alpha(pb), ==, cases[i].alpha);
    g_object_unref(pb);
  }
  {
    /* animated AVIF (avis, inter frames): 8 frames of 96x64, 33 ms apiece (the fixture has an alpha track) */
    g_autoptr(GError) error = NULL;
    GdkPixbufAnimation *an = gdk_pixbuf_animation_new_from_file("../tests/fixtures/avif-anim.avif", &error);
    g_assert_no_error(error);
    g_assert_nonnull(an);
    g_assert_false(gdk_pixbuf_animation_is_static_image(an));
    g_assert_cmpint(gdk_pixbuf_animation_get_width(an), ==, 96);
    g_assert_cmpint(gdk_pixbuf_animation_get_height(an), ==, 64);
    GdkPixbufAnimationIter *it = gdk_pixbuf_animation_get_iter(an, NULL);
    g_assert_cmpint(gdk_pixbuf_animation_iter_get_delay_time(it), ==, 33 < 20 ? 20 : 33);
    g_object_unref(it);
    g_object_unref(an);
  }
}

static void test_svg(void)
{
  static const char svg[] =
    "<?xml version='1.0'?><!-- scalable fixture -->"
    "<s:svg xmlns:s='http://www.w3.org/2000/svg' viewBox='0 0 12 8'>"
    "<s:defs>"
    "<s:linearGradient id='green'><s:stop offset='0' stop-color='lime'/>"
    "<s:stop offset='100%' style='stop-color:#0f0'/></s:linearGradient>"
    "<s:radialGradient id='inherited' href='#green'/>"
    "<s:clipPath id='clip'><s:rect x='1' y='1' width='4' height='4'/></s:clipPath>"
    "<s:path id='arc' d='M3 1a2 2 0 110 4a2 2 0 110-4Z'/>"
    "</s:defs>"
    "<s:use href='#arc' style='fill:url(#inherited);clip-path:url(#clip)'/>"
    "<s:g transform='translate(6 2) scale(2)' opacity='.5' color='red'>"
    "<s:rect width='2' height='2' fill='currentColor'/><s:rect width='1' height='1' fill='currentColor'/>"
    "</s:g></s:svg>";
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new();
  for (gsize i = 0; i < sizeof(svg) - 1; i++)
    g_assert_true(gdk_pixbuf_loader_write(loader, (const guint8 *)svg + i, 1, &error));
  g_assert_true(gdk_pixbuf_loader_close(loader, &error));
  g_assert_no_error(error);
  GdkPixbufFormat *format = gdk_pixbuf_loader_get_format(loader);
  g_assert_nonnull(format);
  g_autofree char *name = gdk_pixbuf_format_get_name(format);
  g_assert_cmpstr(name, ==, "svg");
  g_assert_true(gdk_pixbuf_format_is_scalable(format));
  g_assert_false(gdk_pixbuf_format_is_writable(format));
  GdkPixbuf *p = gdk_pixbuf_loader_get_pixbuf(loader);
  g_assert_nonnull(p);
  g_assert_cmpint(gdk_pixbuf_get_width(p), ==, 12);
  g_assert_cmpint(gdk_pixbuf_get_height(p), ==, 8);
  g_assert_true(gdk_pixbuf_get_has_alpha(p));
  const guchar *base = gdk_pixbuf_read_pixels(p);
  int stride = gdk_pixbuf_get_rowstride(p);
  const guint8 green[] = {0, 255, 0, 255};
  const guint8 red[] = {255, 0, 0, 128};
  const guint8 clear[] = {0, 0, 0, 0};
  g_assert_cmpmem(base + 2 * stride + 3 * 4, 4, green, 4);
  g_assert_cmpmem(base + 3 * stride + 7 * 4, 4, red, 4);
  g_assert_cmpmem(base, 4, clear, 4);

  g_autofree char *path = NULL;
  int fd = g_file_open_tmp("cats-svg-XXXXXX", &path, &error);
  g_assert_no_error(error);
  g_assert_cmpint(fd, >=, 0);
  close(fd);
  g_assert_true(g_file_set_contents(path, svg, sizeof(svg) - 1, &error));
  int width, height;
  GdkPixbufFormat *info = gdk_pixbuf_get_file_info(path, &width, &height);
  g_assert_true(info == format);
  g_assert_cmpint(width, ==, 12);
  g_assert_cmpint(height, ==, 8);
  g_autoptr(GdkPixbuf) file = gdk_pixbuf_new_from_file_at_scale(path, 60, 60, TRUE, &error);
  g_unlink(path);
  g_assert_no_error(error);
  g_assert_nonnull(file);
  g_assert_cmpint(gdk_pixbuf_get_width(file), ==, 60);
  g_assert_cmpint(gdk_pixbuf_get_height(file), ==, 40);

  const guint8 *file_pixels = gdk_pixbuf_read_pixels(file);
  int file_stride = gdk_pixbuf_get_rowstride(file);
  g_assert_cmpmem(file_pixels + 20 * file_stride + 29 * 4, 4, clear, 4);
  g_assert_cmpmem(file_pixels + 20 * file_stride + 30 * 4, 4, red, 4);

  g_autoptr(GOutputStream) memory = g_memory_output_stream_new_resizable();
  g_autoptr(GZlibCompressor) compressor = g_zlib_compressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP, 6);
  g_autoptr(GOutputStream) gzip = g_converter_output_stream_new(memory, G_CONVERTER(compressor));
  g_assert_true(g_output_stream_write_all(gzip, svg, sizeof(svg) - 1, NULL, NULL, &error));
  g_assert_true(g_output_stream_close(gzip, NULL, &error));
  g_autoptr(GBytes) compressed = g_memory_output_stream_steal_as_bytes(G_MEMORY_OUTPUT_STREAM(memory));
  g_autoptr(GInputStream) stream = g_memory_input_stream_new_from_bytes(compressed);
  g_autoptr(GdkPixbuf) scaled = gdk_pixbuf_new_from_stream_at_scale(stream, 60, -1, TRUE, NULL, &error);
  g_assert_no_error(error);
  g_assert_nonnull(scaled);
  g_assert_cmpint(gdk_pixbuf_get_width(scaled), ==, 60);
  g_assert_cmpint(gdk_pixbuf_get_height(scaled), ==, 40);
  g_assert_cmpmem(gdk_pixbuf_read_pixels(scaled), gdk_pixbuf_get_byte_length(scaled),
                  gdk_pixbuf_read_pixels(file), gdk_pixbuf_get_byte_length(file));

  const char *invalid[] = {
    "<svg xmlns='http://www.w3.org/2000/svg'><g></svg>",
    "<!DOCTYPE svg [<!ENTITY forbidden SYSTEM 'file:///not-an-svg'>]>"
    "<svg xmlns='http://www.w3.org/2000/svg' width='1' height='1'>&forbidden;</svg>"
  };
  for (guint i = 0; i < G_N_ELEMENTS(invalid); i++) {
    g_autoptr(GInputStream) input = g_memory_input_stream_new_from_data(invalid[i], -1, NULL);
    g_assert_null(gdk_pixbuf_new_from_stream(input, NULL, &error));
    g_assert_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE);
    g_clear_error(&error);
  }
}

static void test_dng(void)
{
  static const struct {
    const char *path;
    int width, height;
    guint8 top[3], bottom[3];
  } files[] = {
    {"../tests/fixtures/dng-bayer16.dng", 2, 4, {255, 137, 0}, {255, 137, 0}},
    {"../tests/fixtures/dng-bayer12-deflate.dng", 2, 4, {255, 137, 0}, {255, 137, 0}},
    {"../tests/fixtures/dng-bayer12-jpeg.dng", 16, 16, {255, 0, 25}, {255, 0, 25}},
    {"../tests/fixtures/dng-xtrans16-tiled.dng", 11, 10, {107, 109, 79}, {41, 133, 163}},
    {"../tests/fixtures/dng-profile-forward.dng", 10, 10, {131, 162, 133}, {167, 165, 129}},
    {"../tests/fixtures/dng-profile-color.dng", 10, 10, {115, 191, 121}, {221, 179, 62}},
  };
  for (unsigned i = 0; i < G_N_ELEMENTS(files); i++) {
    g_autoptr(GError) error = NULL;
    GdkPixbufFormat *format = gdk_pixbuf_get_file_info(files[i].path, NULL, NULL);
    g_assert_nonnull(format);
    g_autofree char *name = gdk_pixbuf_format_get_name(format);
    g_assert_cmpstr(name, ==, "dng");
    g_autoptr(GdkPixbuf) pixbuf = gdk_pixbuf_new_from_file(files[i].path, &error);
    g_assert_no_error(error);
    g_assert_nonnull(pixbuf);
    g_assert_cmpint(gdk_pixbuf_get_width(pixbuf), ==, files[i].width);
    g_assert_cmpint(gdk_pixbuf_get_height(pixbuf), ==, files[i].height);
    g_assert_cmpint(gdk_pixbuf_get_n_channels(pixbuf), ==, 3);
    g_assert_cmpmem(pixel_at(pixbuf, 0, 0), 3, files[i].top, sizeof files[i].top);
    g_assert_cmpmem(pixel_at(pixbuf, files[i].width - 1, files[i].height - 1), 3,
                    files[i].bottom, sizeof files[i].bottom);
  }
}

static void test_heic(void)
{
  g_autoptr(GError) error = NULL;
  const char *path = "../tests/fixtures/heic-grid-alpha.heic";
  GdkPixbufFormat *format = gdk_pixbuf_get_file_info(path, NULL, NULL);
  g_assert_nonnull(format);
  g_autofree char *name = gdk_pixbuf_format_get_name(format);
  g_assert_cmpstr(name, ==, "heic");
  g_autoptr(GdkPixbuf) pixbuf = gdk_pixbuf_new_from_file(path, &error);
  g_assert_no_error(error);
  g_assert_nonnull(pixbuf);
  g_assert_cmpint(gdk_pixbuf_get_width(pixbuf), ==, 24);
  g_assert_cmpint(gdk_pixbuf_get_height(pixbuf), ==, 60);
  g_assert_true(gdk_pixbuf_get_has_alpha(pixbuf));
  g_assert_cmpuint(gdk_pixbuf_get_pixels(pixbuf)[3], ==, 31);
}

int main(int argc, char **argv)
{
  g_setenv("GDK_PIXBUF_MODULE_FILE", "/dev/null", TRUE);
  test_svg();
  test_avif();
  test_jxl_animation();
  test_jxl_composite();
  test_jxl_xyb();
  test_jxl_libjxl_reference();
  test_raw_preview();
  test_heic();
  test_dng();
  test_ico();
  test_thumbnail_text();
  test_float_formats();
  test_svg_features();
  test_svg_patterns();
  test_svg_markers();
  test_svg_filter_noise_morphology();
  test_svg_text_path();
  test_pixdata_csource();
  test_jpeg_metadata();
  test_interpolation();
  test_icon_scale_mutation();
  test_large_downscale();
  GError *error = NULL;
  GdkPixbuf *p = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 3, 2);
  g_assert_true(GDK_IS_PIXBUF(p));
  gdk_pixbuf_fill(p, 0x245678bcu);
  gchar *path = NULL;
  int fd = g_file_open_tmp("cats-pixbuf-XXXXXX", &path, &error);
  g_assert_no_error(error);
  g_assert_cmpint(fd, >=, 0);
  close(fd);
  g_assert_true(gdk_pixbuf_save(p, path, "png", &error, NULL));
  g_assert_no_error(error);
  GdkPixbuf *loaded = gdk_pixbuf_new_from_file_at_size(path, 6, 6, &error);
  g_unlink(path);
  g_free(path);
  g_assert_no_error(error);
  g_assert_nonnull(loaded);
  g_assert_cmpint(gdk_pixbuf_get_width(loaded), ==, 6);
  g_assert_cmpint(gdk_pixbuf_get_height(loaded), ==, 4);
  g_assert_true(gdk_pixbuf_get_has_alpha(loaded));
  const guint8 *px = gdk_pixbuf_read_pixels(loaded);
  const guint8 expected[] = {0x24, 0x56, 0x78, 0xbc};
  g_assert_cmpmem(px, 4, expected, 4);
  gchar *encoded = NULL;
  gsize size = 0;
  g_assert_true(gdk_pixbuf_save_to_buffer(loaded, &encoded, &size, "jpeg", &error, "quality", "85", NULL));
  g_assert_no_error(error);
  g_assert_cmpuint(size, >, 2);
  g_assert_cmpint((guint8)encoded[0], ==, 0xff);
  g_assert_cmpint((guint8)encoded[1], ==, 0xd8);
  g_free(encoded);
  g_object_unref(loaded);
  g_object_unref(p);
  test_animation();
  test_other_animation(animated_apng, sizeof(animated_apng), "image/apng", 2);
  test_other_animation(animated_webp, sizeof(animated_webp), "image/webp", 0);
  if (argc > 1) {
    test_module(argv[1]);
  }
  return 0;
}
