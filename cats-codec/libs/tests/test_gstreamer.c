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

static void roundtrip(const char *dec, const char *enc, const char *dir, const guint8 *pixels)
{
  /* png -> dec/enc pair -> png, lossless formats must be bit exact */
  g_autofree gchar *in = g_build_filename(dir, "rt-in.png", NULL);
  g_autofree gchar *mid = g_build_filename(dir, "rt-mid.bin", NULL);
  g_autofree gchar *out = g_build_filename(dir, "rt-out.png", NULL);
  cats_image image = {2, 1, (guint8 *)pixels};
  guint8 *buf; gsize n;
  g_assert_cmpint(cats_shared_png_encode(&image, NULL, &buf, &n), ==, CATS_OK);
  g_assert_true(g_file_set_contents(in, (const char *)buf, n, NULL));
  free(buf);
  g_autofree gchar *d = g_strdup_printf("filesrc location='%s' ! pngdec ! %s ! filesink location='%s'", in, enc, mid);
  g_autofree gchar *d2 = g_strdup_printf("filesrc location='%s' ! %s ! pngenc ! filesink location='%s'", mid, dec, out);
  for (int k = 0; k < 2; k++) {
    GError *err = NULL;
    GstElement *p = gst_parse_launch(k ? d2 : d, &err);
    g_assert_no_error(err);
    g_assert_cmpint(gst_element_set_state(p, GST_STATE_PLAYING), ==, GST_STATE_CHANGE_SUCCESS);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
  }
  g_autofree gchar *r = NULL; gsize rl;
  g_assert_true(g_file_get_contents(out, &r, &rl, NULL));
  cats_image back = {0};
  g_assert_cmpint(cats_shared_png_decode((const guint8 *)r, rl, &back), ==, CATS_OK);
  g_assert_cmpmem(back.rgba, 8, pixels, 8);
  cats_image_free(&back);
}

static void test_messages(void)
{
  g_autoptr(GstStructure) s = gst_structure_new("example", "path", G_TYPE_STRING, "a b",
                                               "count", G_TYPE_INT, 17, NULL);
  g_assert_true(gst_structure_has_name(s, "example"));
  g_assert_cmpstr(gst_structure_get_string(s, "path"), ==, "a b");
  g_assert_cmpint(gst_structure_n_fields(s), ==, 2);
  g_autofree gchar *serialized = gst_structure_to_string(s);
  g_assert_cmpstr(serialized, ==, "example, path=(string)\"a\\ b\", count=(int)17;");
  g_autoptr(GstStructure) copy = gst_structure_copy(s);
  gst_structure_set(copy, "path", G_TYPE_STRING, "changed", NULL);
  g_assert_cmpstr(gst_structure_get_string(s, "path"), ==, "a b");
  g_assert_cmpstr(gst_structure_get_string(copy, "path"), ==, "changed");

  g_autoptr(GstMessage) app = gst_message_new_application(NULL, g_steal_pointer(&copy));
  g_assert_cmpint(GST_MESSAGE_TYPE(app), ==, GST_MESSAGE_APPLICATION);
  g_assert_true(gst_structure_has_name(gst_message_get_structure(app), "example"));
  g_assert_cmpuint(gst_message_get_seqnum(app), !=, 0);
  gst_message_set_seqnum(app, 42);
  g_assert_cmpuint(gst_message_get_seqnum(app), ==, 42);
  gst_message_set_details(app, gst_structure_new("details", "file", G_TYPE_STRING, "first", NULL));
  g_assert_cmpstr(gst_structure_get_string(gst_message_get_details(app), "file"), ==, "first");

  g_autoptr(GError) e = g_error_new_literal(GST_STREAM_ERROR, 1, "diagnostic");
  g_autoptr(GstMessage) warn = gst_message_new_warning(NULL, e, "debug text");
  g_autoptr(GError) parsed = NULL;
  g_autofree gchar *debug = NULL;
  gst_message_parse_warning(warn, &parsed, &debug);
  g_assert_error(parsed, GST_STREAM_ERROR, 1);
  g_assert_cmpstr(parsed->message, ==, "diagnostic");
  g_assert_cmpstr(debug, ==, "debug text");
  g_assert_true(gst_structure_has_name(gst_message_get_structure(warn), "GstMessageWarning"));

  g_autoptr(GstMessage) state = gst_message_new_state_changed(NULL, GST_STATE_NULL, GST_STATE_READY, GST_STATE_PLAYING);
  GstState old = GST_STATE_VOID_PENDING, next = GST_STATE_VOID_PENDING, pending = GST_STATE_VOID_PENDING;
  gst_message_parse_state_changed(state, &old, &next, &pending);
  g_assert_cmpint(old, ==, GST_STATE_NULL);
  g_assert_cmpint(next, ==, GST_STATE_READY);
  g_assert_cmpint(pending, ==, GST_STATE_PLAYING);
}

typedef struct {
  GstBus *bus;
  gint done;
  guint seen, destroyed;
  GstBusSyncReply reply;
} SyncPost;

static GstBusSyncReply bus_sync_handler(GstBus *bus, GstMessage *m, gpointer data)
{
  SyncPost *state = data;
  g_assert_true(bus == state->bus);
  state->seen++;
  if (state->reply == GST_BUS_DROP) gst_message_unref(m);
  return state->reply;
}

static void bus_sync_destroy(gpointer data)
{
  SyncPost *state = data;
  state->destroyed++;
}

static gpointer post_async_message(gpointer data)
{
  SyncPost *state = data;
  g_assert_true(gst_bus_post(state->bus, gst_message_new_eos(NULL)));
  g_atomic_int_set(&state->done, TRUE);
  return NULL;
}

static void test_sync_bus(void)
{
  g_autoptr(GstBus) bus = gst_bus_new();
  SyncPost state = {.bus = bus, .reply = GST_BUS_DROP};
  gst_bus_set_sync_handler(bus, bus_sync_handler, &state, bus_sync_destroy);
  g_assert_true(gst_bus_post(bus, gst_message_new_eos(NULL)));
  g_assert_false(gst_bus_have_pending(bus));
  g_assert_cmpuint(state.seen, ==, 1);

  state.reply = GST_BUS_ASYNC;
  GThread *thread = g_thread_new("gst-post", post_async_message, &state);
  GstMessage *message = gst_bus_timed_pop(bus, GST_SECOND);
  g_assert_nonnull(message);
  g_assert_false(g_atomic_int_get(&state.done));
  gst_message_unref(message);
  g_thread_join(thread);
  g_assert_true(g_atomic_int_get(&state.done));
  g_assert_cmpuint(state.seen, ==, 2);

  gst_bus_set_sync_handler(bus, NULL, NULL, NULL);
  g_assert_cmpuint(state.destroyed, ==, 1);
  g_assert_true(gst_bus_post(bus, gst_message_new_eos(NULL)));
  message = gst_bus_pop(bus);
  g_assert_nonnull(message);
  gst_message_unref(message);
  g_assert_cmpuint(state.seen, ==, 2);
}

static void test_tags_and_dates(void)
{
  g_autoptr(GstDateTime) date = gst_date_time_new_from_iso8601_string("2024-02-29T06:15:12.25+05:30");
  g_assert_nonnull(date);
  g_assert_true(gst_date_time_has_second(date));
  g_assert_cmpint(gst_date_time_get_microsecond(date), ==, 250000);
  g_assert_cmpfloat(gst_date_time_get_time_zone_offset(date), ==, 5.5f);
  g_autofree gchar *formatted = gst_date_time_to_iso8601_string(date);
  g_assert_cmpstr(formatted, ==, "2024-02-29T06:15:12+0530");
  g_autoptr(GstDateTime) month = gst_date_time_new_from_iso8601_string("2024-02");
  g_assert_true(gst_date_time_has_month(month));
  g_assert_false(gst_date_time_has_day(month));
  g_assert_null(gst_date_time_new_from_iso8601_string("2024-02-30"));
  g_autoptr(GstDateTime) before_epoch = gst_date_time_new_from_unix_epoch_utc_usecs(-1);
  g_assert_cmpint(gst_date_time_get_microsecond(before_epoch), ==, 999999);

  g_assert_cmpuint(gst_tag_get_type(GST_TAG_DATE_TIME), ==, GST_TYPE_DATE_TIME);
  g_assert_cmpstr(gst_tag_get_nick(GST_TAG_TRACK_NUMBER), ==, "track number");
  g_autoptr(GstTagList) tags = gst_tag_list_new(GST_TAG_ARTIST, "One", GST_TAG_DATE_TIME, date,
                                             GST_TAG_TRACK_NUMBER, (guint)3, NULL);
  gst_tag_list_add(tags, GST_TAG_MERGE_APPEND, GST_TAG_ARTIST, "Two", NULL);
  g_assert_cmpuint(gst_tag_list_get_tag_size(tags, GST_TAG_ARTIST), ==, 2);
  g_autofree gchar *merged = NULL;
  g_assert_true(gst_tag_list_get_string(tags, GST_TAG_ARTIST, &merged));
  g_assert_cmpstr(merged, ==, "One, Two");
  const gchar *second = NULL;
  g_assert_true(gst_tag_list_peek_string_index(tags, GST_TAG_ARTIST, 1, &second));
  g_assert_cmpstr(second, ==, "Two");
  g_assert_cmpstr(gst_tag_list_nth_tag_name(tags, 1), ==, GST_TAG_DATE_TIME);
  g_autofree gchar *serialized = gst_tag_list_to_string(tags);
  g_assert_cmpstr(serialized, ==, "taglist, artist=(string){ One, Two }, "
                  "datetime=(datetime)2024-02-29T06:15:12.25+0530, track-number=(uint)3;");

  gst_tag_register("cats-test-count", GST_TAG_FLAG_META, G_TYPE_INT, "test count", "Test count",
                   gst_tag_merge_use_first);
  gst_tag_list_add(tags, GST_TAG_MERGE_APPEND, "cats-test-count", (gint)1, "cats-test-count", (gint)2, NULL);
  gint count = 0;
  g_assert_cmpuint(gst_tag_list_get_tag_size(tags, "cats-test-count"), ==, 2);
  g_assert_true(gst_tag_list_get_int(tags, "cats-test-count", &count));
  g_assert_cmpint(count, ==, 1);
  guint track = 0;
  g_assert_true(gst_tag_list_get_uint(tags, GST_TAG_TRACK_NUMBER, &track));
  g_assert_cmpuint(track, ==, 3);

  g_autoptr(GstMessage) tag_message = gst_message_new_tag(NULL, gst_tag_list_ref(tags));
  g_assert_cmpint(GST_MESSAGE_TYPE(tag_message), ==, GST_MESSAGE_TAG);
  GstTagList *extracted = NULL;
  gst_message_parse_tag(tag_message, &extracted);
  g_assert_nonnull(extracted);
  extracted = gst_tag_list_make_writable(extracted);
  gst_tag_list_remove_tag(extracted, GST_TAG_ARTIST);
  g_assert_cmpuint(gst_tag_list_get_tag_size(tags, GST_TAG_ARTIST), ==, 2);
  g_assert_cmpuint(gst_tag_list_get_tag_size(extracted, GST_TAG_ARTIST), ==, 0);
  gst_tag_list_unref(extracted);

  g_autoptr(GstTagList) incoming = gst_tag_list_new(GST_TAG_ARTIST, "Zero", GST_TAG_TRACK_NUMBER, (guint)4, NULL);
  g_autoptr(GstTagList) joined = gst_tag_list_merge(tags, incoming, GST_TAG_MERGE_PREPEND);
  g_assert_cmpuint(gst_tag_list_get_tag_size(joined, GST_TAG_ARTIST), ==, 3);
  g_assert_true(gst_tag_list_peek_string_index(joined, GST_TAG_ARTIST, 0, &second));
  g_assert_cmpstr(second, ==, "Zero");
  g_assert_true(gst_tag_list_get_uint(joined, GST_TAG_TRACK_NUMBER, &track));
  g_assert_cmpuint(track, ==, 4);
  guint last_track = 0;
  g_assert_true(gst_tag_list_get_uint_index(joined, GST_TAG_TRACK_NUMBER, 1, &last_track));
  g_assert_cmpuint(last_track, ==, 3);

  g_clear_pointer(&tag_message, gst_message_unref);

  /* The values array points back into the list being replaced. */
  const GValue *borrowed = gst_tag_list_get_value_index(tags, GST_TAG_TRACK_NUMBER, 0);
  gst_tag_list_add_values(tags, GST_TAG_MERGE_REPLACE_ALL, GST_TAG_TRACK_NUMBER, borrowed, NULL);
  g_assert_cmpint(gst_tag_list_n_tags(tags), ==, 1);
  g_assert_true(gst_tag_list_get_uint(tags, GST_TAG_TRACK_NUMBER, &track));
  g_assert_cmpuint(track, ==, 3);
}

static void test_image_sample(const guint8 *image, gsize length)
{
  g_autoptr(GstBuffer) buffer = gst_buffer_new_memdup(image, length);
  g_assert_nonnull(buffer);
  GST_BUFFER_PTS(buffer) = 2 * GST_SECOND;
  g_autoptr(GstCaps) caps = gst_caps_new_simple("image/png", "width", G_TYPE_INT, 2, "height", G_TYPE_INT, 1, NULL);
  GstSegment segment;
  gst_segment_init(&segment, GST_FORMAT_TIME);
  segment.start = GST_SECOND;
  g_autoptr(GstSample) original = gst_sample_new(buffer, caps, &segment,
                                                gst_structure_new("image-details", "side", G_TYPE_STRING, "front", NULL));
  g_assert_nonnull(original);
  g_autoptr(GstTagList) tags = gst_tag_list_new(GST_TAG_IMAGE, original, NULL);
  g_autoptr(GstMessage) message = gst_message_new_tag(NULL, g_steal_pointer(&tags));
  GstTagList *parsed = NULL;
  gst_message_parse_tag(message, &parsed);
  g_assert_nonnull(parsed);
  g_assert_cmpuint(gst_tag_list_get_tag_size(parsed, GST_TAG_IMAGE), ==, 1);
  GstSample *sample = NULL;
  g_assert_true(gst_tag_list_get_sample_index(parsed, GST_TAG_IMAGE, 0, &sample));
  gst_tag_list_unref(parsed);
  g_clear_pointer(&message, gst_message_unref);
  g_clear_pointer(&original, gst_sample_unref);
  g_clear_pointer(&buffer, gst_buffer_unref);
  g_clear_pointer(&caps, gst_caps_unref);
  g_autoptr(GstSample) result = sample;
  g_autofree gchar *formatted = gst_caps_to_string(gst_sample_get_caps(result));
  g_assert_cmpstr(formatted, ==, "image/png, width=(int)2, height=(int)1");
  g_assert_cmpuint(gst_sample_get_segment(result)->start, ==, GST_SECOND);
  g_assert_cmpstr(gst_structure_get_string(gst_sample_get_info(result), "side"), ==, "front");

  GstBuffer *payload = gst_sample_get_buffer(result);
  g_assert_cmpuint(gst_buffer_get_size(payload), ==, length);
  g_assert_cmpuint(GST_BUFFER_PTS(payload), ==, 2 * GST_SECOND);
  GstMapInfo map = GST_MAP_INFO_INIT;
  g_assert_true(gst_buffer_map(payload, &map, GST_MAP_READ));
  g_assert_nonnull(map.memory);
  g_assert_cmpmem(map.data, map.size, image, length);
  gst_buffer_unmap(payload, &map);
  g_autoptr(GstSample) extra_ref = gst_sample_ref(result);
  g_assert_false(gst_buffer_is_writable(payload));
  g_assert_false(gst_caps_is_writable(gst_sample_get_caps(result)));
  g_assert_false(gst_memory_is_writable(gst_buffer_peek_memory(payload, 0)));

  g_autoptr(GstBuffer) writable = gst_buffer_copy(payload);
  guint8 replacement = image[0] ^ 0xff;
  g_assert_cmpuint(gst_buffer_fill(writable, 0, &replacement, 1), ==, 1);
  g_assert_cmpint(gst_buffer_memcmp(payload, 0, image, length), ==, 0);
  guint8 first = 0;
  g_assert_cmpuint(gst_buffer_extract(writable, 0, &first, 1), ==, 1);
  g_assert_cmpuint(first, ==, replacement);
  g_assert_cmpuint(GST_BUFFER_PTS(writable), ==, 2 * GST_SECOND);
}

static void test_context_and_toc(void)
{
  g_autoptr(GstContext) persistent = gst_context_new("test.software", TRUE);
  gst_structure_set(gst_context_writable_structure(persistent), "provider", G_TYPE_STRING, "CATS", NULL);
  g_autoptr(GstMessage) have = gst_message_new_have_context(NULL, gst_context_ref(persistent));
  GstContext *found = NULL;
  gst_message_parse_have_context(have, &found);
  g_assert_nonnull(found);
  g_assert_cmpstr(gst_context_get_context_type(found), ==, "test.software");
  g_assert_cmpstr(gst_structure_get_string(gst_context_get_structure(found), "provider"), ==, "CATS");
  gst_context_unref(found);

  g_autoptr(GstElement) pipeline = gst_pipeline_new("test-state");
  g_autoptr(GstContext) temporary = gst_context_new("test.temporary", FALSE);
  g_autoptr(GstContext) competing = gst_context_new("test.software", FALSE);
  gst_element_set_context(pipeline, persistent);
  gst_element_set_context(pipeline, temporary);
  gst_element_set_context(pipeline, competing);
  g_autoptr(GstContext) saved = gst_element_get_context(pipeline, "test.software");
  g_assert_true(saved == competing);
  gst_element_set_context(pipeline, persistent);
  g_autoptr(GstBus) bus = gst_element_get_bus(pipeline);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PAUSED), !=, GST_STATE_CHANGE_FAILURE);
  gboolean paused = FALSE;
  for (guint i = 0; !paused && i < 16; i++) {
    g_autoptr(GstMessage) state = gst_bus_timed_pop_filtered(bus, GST_SECOND, GST_MESSAGE_STATE_CHANGED);
    g_assert_nonnull(state);
    GstState next = GST_STATE_VOID_PENDING;
    gst_message_parse_state_changed(state, NULL, &next, NULL);
    paused = GST_MESSAGE_SRC(state) == GST_OBJECT(pipeline) && next == GST_STATE_PAUSED;
  }
  g_assert_true(paused);
  gst_element_set_state(pipeline, GST_STATE_NULL);
  g_assert_null(gst_element_get_context(pipeline, "test.temporary"));
  g_clear_pointer(&saved, gst_context_unref);
  saved = gst_element_get_context(pipeline, "test.software");
  g_assert_true(saved == persistent);

  g_autoptr(GstToc) toc = gst_toc_new(GST_TOC_SCOPE_GLOBAL);
  GstTocEntry *title = gst_toc_entry_new(GST_TOC_ENTRY_TYPE_TITLE, "title");
  GstTocEntry *chapter = gst_toc_entry_new(GST_TOC_ENTRY_TYPE_CHAPTER, "chapter");
  gst_toc_entry_set_start_stop_times(chapter, GST_SECOND, 2 * GST_SECOND);
  gst_toc_entry_set_tags(chapter, gst_tag_list_new(GST_TAG_TITLE, "Chapter 1", NULL));
  gst_toc_entry_append_sub_entry(title, chapter);
  gst_toc_append_entry(toc, title);
  g_autoptr(GstMessage) toc_message = gst_message_new_toc(NULL, toc, TRUE);
  GstToc *parsed = NULL;
  gboolean updated = FALSE;
  gst_message_parse_toc(toc_message, &parsed, &updated);
  g_assert_nonnull(parsed);
  g_assert_true(updated);
  GstTocEntry *found_chapter = gst_toc_find_entry(parsed, "chapter");
  gint64 from, to;
  g_assert_cmpint(gst_toc_entry_get_entry_type(found_chapter), ==, GST_TOC_ENTRY_TYPE_CHAPTER);
  g_assert_true(gst_toc_entry_get_start_stop_times(found_chapter, &from, &to));
  g_assert_cmpint(from, ==, GST_SECOND);
  g_assert_cmpint(to, ==, 2 * GST_SECOND);
  g_autofree gchar *chapter_title = NULL;
  g_assert_true(gst_tag_list_get_string(gst_toc_entry_get_tags(found_chapter), GST_TAG_TITLE, &chapter_title));
  g_assert_cmpstr(chapter_title, ==, "Chapter 1");
  gst_toc_unref(parsed);
}

static void test_launcher_api(void)
{
  g_autoptr(GstElement) pipeline = gst_pipeline_new("test-watches");
  GstElement *source = gst_element_factory_make("filesrc", "source");
  GstElement *sink = gst_element_factory_make("fakesink", "sink");
  g_assert_true(gst_bin_add(GST_BIN(pipeline), source));
  g_assert_true(gst_bin_add(GST_BIN(pipeline), sink));
  g_autoptr(GstPad) src_pad = gst_element_get_static_pad(source, "src");
  g_autoptr(GstPad) sink_pad = gst_element_get_static_pad(sink, "sink");
  g_assert_cmpint(gst_pad_link(src_pad, sink_pad), ==, GST_PAD_LINK_OK);
  g_autoptr(GstPad) peer = gst_pad_get_peer(src_pad);
  g_assert_true(peer == sink_pad);
  g_autofree gchar *graph = gst_debug_bin_to_dot_data(GST_BIN(pipeline), GST_DEBUG_GRAPH_SHOW_ALL);
  g_assert_nonnull(strstr(graph, "digraph"));
  g_assert_nonnull(strstr(graph, " -> "));

  g_autoptr(GstBus) bus = gst_element_get_bus(pipeline);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_READY), !=, GST_STATE_CHANGE_FAILURE);
  gulong watch = gst_element_add_property_deep_notify_watch(pipeline, "sync", TRUE);
  g_assert_cmpuint(watch, !=, 0);
  g_object_set(sink, "sync", TRUE, NULL);
  g_autoptr(GstMessage) notification = gst_bus_timed_pop_filtered(bus, GST_SECOND, GST_MESSAGE_EXTENDED);
  g_assert_nonnull(notification);
  g_assert_cmpint(GST_MESSAGE_TYPE(notification), ==, GST_MESSAGE_PROPERTY_NOTIFY);
  GstObject *sender = NULL;
  const gchar *property = NULL;
  const GValue *value = NULL;
  gst_message_parse_property_notify(notification, &sender, &property, &value);
  g_assert_true(sender == GST_OBJECT(sink));
  g_assert_cmpstr(property, ==, "sync");
  g_assert_true(g_value_get_boolean(value));
  gst_element_remove_property_notify_watch(pipeline, watch);
  gst_element_set_state(pipeline, GST_STATE_NULL);
}

static void test_video_decoder(const char *dir, const char *codec, const char *input, guint height,
                               gsize frames, guint fps_num, guint fps_den)
{
  g_autofree gchar *out = g_build_filename(dir, "video.y4m", NULL);
  g_autofree gchar *text = g_strdup_printf(
      "filesrc location='../tests/fixtures/%s' ! %s ! y4menc ! filesink location='%s'", input, codec, out);
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch(text, &error);
  g_assert_no_error(error);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PLAYING), ==, GST_STATE_CHANGE_SUCCESS);
  gst_element_set_state(pipeline, GST_STATE_NULL);
  g_autofree gchar *data = NULL;
  gsize n = 0;
  cats_video video = {0};
  g_assert_true(g_file_get_contents(out, &data, &n, &error));
  g_assert_no_error(error);
  g_assert_cmpint(cats_shared_y4m_decode((const guint8 *)data, n, &video), ==, CATS_OK);
  g_assert_cmpuint(video.width, ==, 32);
  g_assert_cmpuint(video.height, ==, height);
  g_assert_cmpuint(video.frames, >=, 2);
  if (frames) {
    g_assert_cmpuint(video.frames, ==, frames);
    g_assert_cmpuint(video.fps_num, ==, fps_num);
    g_assert_cmpuint(video.fps_den, ==, fps_den);
    size_t frame_bytes = (size_t)video.width * video.height * 4;
    g_assert_cmpint(memcmp(video.rgba, video.rgba + frame_bytes, frame_bytes), !=, 0);
  }
  cats_video_free(&video);
  g_assert_cmpint(g_unlink(out), ==, 0);
}

static void test_video_decoder96(const char *dir, const char *codec, const char *input, guint height,
                                 gsize frames, guint fps_num, guint fps_den)
{
  g_autofree gchar *out = g_build_filename(dir, "video96.y4m", NULL);
  g_autofree gchar *text = g_strdup_printf(
      "filesrc location='../tests/fixtures/%s' ! %s ! y4menc ! filesink location='%s'", input, codec, out);
  g_autoptr(GError) error = NULL;
  g_autoptr(GstElement) pipeline = gst_parse_launch(text, &error);
  g_assert_no_error(error);
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PLAYING), ==, GST_STATE_CHANGE_SUCCESS);
  gst_element_set_state(pipeline, GST_STATE_NULL);
  g_autofree gchar *data = NULL;
  gsize n = 0;
  cats_video video = {0};
  g_assert_true(g_file_get_contents(out, &data, &n, &error));
  g_assert_cmpint(cats_shared_y4m_decode((const guint8 *)data, n, &video), ==, CATS_OK);
  g_assert_cmpuint(video.width, ==, 96);
  g_assert_cmpuint(video.height, ==, height);
  g_assert_cmpuint(video.frames, ==, frames);
  g_assert_cmpuint(video.fps_num, ==, fps_num);
  g_assert_cmpuint(video.fps_den, ==, fps_den);
  cats_video_free(&video);
  g_assert_cmpint(g_unlink(out), ==, 0);
}

int main(void)
{
  gst_init(NULL, NULL);
  g_assert_true(gst_is_initialized());
  g_assert_cmpuint(sizeof(GstMessageType), ==, sizeof(gint));
  test_messages();
  test_tags_and_dates();
  test_context_and_toc();
  test_launcher_api();
  test_sync_bus();
  g_autoptr(GError) error = NULL;
  g_autofree gchar *dir = g_dir_make_tmp("cats-gst-XXXXXX", &error);
  g_assert_no_error(error);
  test_video_decoder(dir, "avdec_h264", "h264-aac-remux.mp4", 32, 0, 0, 0);
  test_video_decoder(dir, "avdec_h265", "hevc-intra-video.hevc", 24, 2, 30, 1);
  test_video_decoder96(dir, "avdec_av1", "av1-video.ivf", 64, 8, 30, 1);
  /* MP4 timescale differs from the SPS timing in this fixture. */
  test_video_decoder(dir, "avdec_h265", "hevc-intra-video.mp4", 24, 2, 30000, 1001);
  {
    const guint8 px[] = {100, 50, 150, 255, 255, 80, 0, 255};
    roundtrip("bmpdec", "bmpenc", dir, px); roundtrip("tiffdec", "tiffenc", dir, px);
    roundtrip("tgadec", "tgaenc", dir, px); roundtrip("pnmdec", "pnmenc", dir, px);
    roundtrip("qoidec", "qoienc", dir, px); roundtrip("exrdec", "exrenc", dir, px);
  }
  {
    /* AVIF (AV1 intra frame) -> pngdec-compatible path: avifdec ! pngenc, size must survive */
    g_autofree gchar *png = g_build_filename(dir, "avif-out.png", NULL);
    g_autofree gchar *d = g_strdup_printf("filesrc location='../tests/fixtures/avif-420-8.avif' ! avifdec ! pngenc ! filesink location='%s'", png);
    GError *err = NULL;
    GstElement *p = gst_parse_launch(d, &err);
    g_assert_no_error(err);
    g_assert_cmpint(gst_element_set_state(p, GST_STATE_PLAYING), ==, GST_STATE_CHANGE_SUCCESS);
    gst_element_set_state(p, GST_STATE_NULL);
    gst_object_unref(p);
    g_autofree gchar *r = NULL; gsize rl;
    g_assert_true(g_file_get_contents(png, &r, &rl, NULL));
    cats_image back = {0};
    g_assert_cmpint(cats_shared_png_decode((const guint8 *)r, rl, &back), ==, CATS_OK);
    g_assert_cmpuint(back.width, ==, 96);
    g_assert_cmpuint(back.height, ==, 64);
    cats_image_free(&back);
  }
  g_autofree gchar *input = g_build_filename(dir, "input! A.png", NULL);
  g_autofree gchar *output = g_build_filename(dir, "output B.png", NULL);
  const guint8 pixels[] = {100, 50, 150, 255, 255, 80, 0, 128};
  cats_image image = {2, 1, (guint8 *)pixels};
  guint8 *encoded;
  gsize length;
  g_assert_cmpint(cats_shared_png_encode(&image, NULL, &encoded, &length), ==, CATS_OK);
  test_image_sample(encoded, length);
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
  while (!eos && g_main_context_iteration(NULL, FALSE)) {}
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
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PAUSED), ==, GST_STATE_CHANGE_SUCCESS);
  gint64 total, position;
  g_assert_true(gst_element_query_duration(pipeline, GST_FORMAT_BYTES, &total));
  g_assert_cmpint(total, >, 0);
  g_assert_true(gst_element_query_position(pipeline, GST_FORMAT_BYTES, &position));
  g_assert_cmpint(position, ==, 0);
  GstEvent *event = gst_event_new_eos();
  guint32 seqnum = gst_event_get_seqnum(event);
  g_assert_true(gst_element_send_event(pipeline, event));
  g_assert_cmpint(gst_element_set_state(pipeline, GST_STATE_PLAYING), ==, GST_STATE_CHANGE_SUCCESS);
  g_autoptr(GstMessage) forced = gst_bus_timed_pop_filtered(bus, GST_SECOND, GST_MESSAGE_EOS);
  g_assert_nonnull(forced);
  g_assert_true(GST_MESSAGE_SRC(forced) == GST_OBJECT(pipeline));
  g_assert_cmpuint(gst_message_get_seqnum(forced), ==, seqnum);
  gst_element_set_state(pipeline, GST_STATE_NULL);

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
