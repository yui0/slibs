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

int main(int argc, char **argv)
{
  test_pixdata_csource();
  test_jpeg_metadata();
  test_interpolation();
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
