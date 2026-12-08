/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <glib/gstdio.h>
#include "gst/gst.h"
#include "libcats/codec.h"

static void watched(GstBus *bus, GstMessage *message, gpointer user)
{
  (void)bus;
  guint *count = user;
  if (GST_MESSAGE_TYPE(message) == GST_MESSAGE_EOS) {
    (*count)++;
  }
}

int main(void)
{
  gst_init(NULL, NULL);
  g_assert_true(gst_is_initialized());
  g_autoptr(GError) error = NULL;
  g_autofree gchar *dir = g_dir_make_tmp("cats-gst-XXXXXX", &error);
  g_assert_no_error(error);
  g_autofree gchar *input = g_build_filename(dir, "input! A.png", NULL);
  g_autofree gchar *output = g_build_filename(dir, "output B.png", NULL);
  const guint8 pixels[] = {100, 50, 150, 255, 255, 80, 0, 128};
  cats_image image = {2, 1, (guint8 *)pixels};
  guint8 *encoded;
  gsize length;
  g_assert_cmpint(cats_shared_png_encode(&image, NULL, &encoded, &length), ==, CATS_OK);
  g_assert_true(g_file_set_contents(input, (const char *)encoded, length, &error));
  g_assert_no_error(error);
  free(encoded);

  g_autofree gchar *in_quote = g_shell_quote(input);
  g_autofree gchar *out_quote = g_shell_quote(output);
  g_autofree gchar *description = g_strdup_printf("filesrc name=input location=%s !pngdec! pngenc !filesink location=%s",
                                  in_quote, out_quote);
  g_autoptr(GstElement) pipeline = gst_parse_launch(description, &error);
  g_assert_no_error(error);
  g_assert_true(GST_IS_PIPELINE(pipeline));
  g_autoptr(GstElement) source = gst_bin_get_by_name(GST_BIN(pipeline), "input");
  g_assert_nonnull(source);
  g_autoptr(GstBus) bus = gst_element_get_bus(pipeline);
  guint eos = 0;
  gst_bus_add_signal_watch(bus);
  g_signal_connect(bus, "message::eos", G_CALLBACK(watched), &eos);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PLAYING), ==, GST_STATE_CHANGE_SUCCESS);
  g_assert_true(g_main_context_iteration(NULL, FALSE));
  g_assert_cmpuint(eos, ==, 1);
  gst_bus_remove_signal_watch(bus);
  GstState state, pending;
  g_assert_cmpint(gst_element_get_state(pipeline, &state, &pending, 0), ==, GST_STATE_CHANGE_SUCCESS);
  g_assert_cmpint(state, ==, GST_STATE_PLAYING);
  g_assert_cmpint(pending, ==, GST_STATE_VOID_PENDING);
  g_autofree gchar *result = NULL;
  g_assert_true(g_file_get_contents(output, &result, &length, &error));
  g_assert_no_error(error);
  cats_image decoded = {0};
  g_assert_cmpint(cats_shared_png_decode((const guint8 *)result, length, &decoded), ==, CATS_OK);
  g_assert_cmpmem(decoded.rgba, sizeof(pixels), pixels, sizeof(pixels));
  cats_image_free(&decoded);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_NULL), ==, GST_STATE_CHANGE_SUCCESS);

  g_assert_false(gst_bus_have_pending(bus));
  g_object_set(source, "location", "/nonexistent/cats-gst/input.png", NULL);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PLAYING), ==, GST_STATE_CHANGE_FAILURE);
  g_autoptr(GstMessage) message = gst_bus_timed_pop_filtered(bus, GST_SECOND, GST_MESSAGE_ERROR | GST_MESSAGE_EOS);
  g_assert_nonnull(message);
  g_assert_cmpint(GST_MESSAGE_TYPE(message), ==, GST_MESSAGE_ERROR);
  g_autoptr(GError) failure = NULL;
  gst_message_parse_error(message, &failure, NULL);
  g_assert_nonnull(failure);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_NULL), ==, GST_STATE_CHANGE_SUCCESS);

  g_assert_null(gst_parse_launch("filesrc ! unsupported_decoder ! fakesink", &error));
  g_assert_error(error, GST_PARSE_ERROR, GST_PARSE_ERROR_NO_SUCH_ELEMENT);

  g_unlink(input);
  g_unlink(output);
  g_rmdir(dir);
  return 0;
}
