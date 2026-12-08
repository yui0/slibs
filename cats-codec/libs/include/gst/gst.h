/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_GST_H
#define CATS_GST_H
#include <glib-object.h>

G_BEGIN_DECLS
typedef struct _GstObject GstObject;
typedef struct _GstElement GstElement;
typedef struct _GstBin GstBin;
typedef struct _GstPipeline GstPipeline;
typedef struct _GstBus GstBus;
typedef struct _GstMiniObject GstMiniObject;
typedef struct _GstMessage GstMessage;
typedef guint64 GstClockTime;
typedef enum { GST_STATE_VOID_PENDING, GST_STATE_NULL, GST_STATE_READY, GST_STATE_PAUSED, GST_STATE_PLAYING } GstState;
typedef enum { GST_STATE_CHANGE_FAILURE, GST_STATE_CHANGE_SUCCESS, GST_STATE_CHANGE_ASYNC, GST_STATE_CHANGE_NO_PREROLL } GstStateChangeReturn;
typedef enum {
  GST_MESSAGE_UNKNOWN = 0, GST_MESSAGE_EOS = 1 << 0, GST_MESSAGE_ERROR = 1 << 1,
  GST_MESSAGE_WARNING = 1 << 2, GST_MESSAGE_INFO = 1 << 3,
  GST_MESSAGE_STATE_CHANGED = 1 << 6, GST_MESSAGE_ASYNC_DONE = 1 << 21,
  GST_MESSAGE_ANY = G_MAXUINT
} GstMessageType;
typedef enum {
  GST_PARSE_ERROR_SYNTAX, GST_PARSE_ERROR_NO_SUCH_ELEMENT, GST_PARSE_ERROR_NO_SUCH_PROPERTY,
  GST_PARSE_ERROR_LINK, GST_PARSE_ERROR_COULD_NOT_SET_PROPERTY, GST_PARSE_ERROR_EMPTY_BIN,
  GST_PARSE_ERROR_EMPTY, GST_PARSE_ERROR_DELAYED_LINK
} GstParseError;

typedef GstMiniObject *(*GstMiniObjectCopyFunction)(const GstMiniObject *);
typedef gboolean (*GstMiniObjectDisposeFunction)(GstMiniObject *);
typedef void (*GstMiniObjectFreeFunction)(GstMiniObject *);
struct _GstMiniObject {
  GType type;
  gint refcount, lockstate;
  guint flags;
  GstMiniObjectCopyFunction copy;
  GstMiniObjectDisposeFunction dispose;
  GstMiniObjectFreeFunction free;
  guint priv_uint;
  gpointer priv_pointer;
};

struct _GstMessage {
  GstMiniObject mini_object;
  GstMessageType type;
  GstClockTime timestamp;
  GstObject *src;
  guint32 seqnum;
  GMutex lock;
  GCond cond;
};

typedef gboolean (*GstBusFunc)(GstBus *, GstMessage *, gpointer);
#define GST_SECOND G_GUINT64_CONSTANT(1000000000)
#define GST_MSECOND G_GUINT64_CONSTANT(1000000)
#define GST_CLOCK_TIME_NONE G_MAXUINT64
#define GST_PARSE_ERROR (gst_parse_error_quark())
#define GST_RESOURCE_ERROR (gst_resource_error_quark())
#define GST_STREAM_ERROR (gst_stream_error_quark())
#define GST_TYPE_OBJECT (gst_object_get_type())
#define GST_TYPE_ELEMENT (gst_element_get_type())
#define GST_TYPE_BIN (gst_bin_get_type())
#define GST_TYPE_PIPELINE (gst_pipeline_get_type())
#define GST_TYPE_BUS (gst_bus_get_type())
#define GST_TYPE_MESSAGE (gst_message_get_type())
#define GST_OBJECT(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), GST_TYPE_OBJECT, GstObject))
#define GST_ELEMENT(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), GST_TYPE_ELEMENT, GstElement))
#define GST_BIN(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), GST_TYPE_BIN, GstBin))
#define GST_PIPELINE(obj) (G_TYPE_CHECK_INSTANCE_CAST((obj), GST_TYPE_PIPELINE, GstPipeline))
#define GST_IS_PIPELINE(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), GST_TYPE_PIPELINE))
#define GST_MESSAGE_TYPE(msg) ((msg)->type)
#define GST_MESSAGE_SRC(msg) ((msg)->src)
#define GST_MESSAGE_TYPE_NAME(msg) (gst_message_type_get_name(GST_MESSAGE_TYPE(msg)))
#define GST_MINI_OBJECT(obj) ((GstMiniObject *)(obj))

void gst_init(int *, char ***);
gboolean gst_init_check(int *, char ***, GError **);
void gst_deinit(void);
gboolean gst_is_initialized(void);
void gst_version(guint *, guint *, guint *, guint *);
gchar *gst_version_string(void);
GQuark gst_parse_error_quark(void);
GQuark gst_resource_error_quark(void);
GQuark gst_stream_error_quark(void);
GType gst_object_get_type(void);
GType gst_element_get_type(void);
GType gst_bin_get_type(void);
GType gst_pipeline_get_type(void);
GType gst_bus_get_type(void);
GType gst_message_get_type(void);
GType gst_mini_object_get_type(void);
GType gst_state_get_type(void);
GType gst_message_type_get_type(void);
gpointer gst_object_ref(gpointer);
void gst_object_unref(gpointer);
gpointer gst_object_ref_sink(gpointer);
gchar *gst_object_get_name(GstObject *);
GstObject *gst_object_get_parent(GstObject *);
gboolean gst_object_set_name(GstObject *, const gchar *);
GstElement *gst_pipeline_new(const gchar *);
GstElement *gst_bin_new(const gchar *);
GstElement *gst_element_factory_make(const gchar *, const gchar *);
GstElement *gst_parse_launch(const gchar *, GError **);
GstElement *gst_parse_launchv(const gchar **, GError **);
gboolean gst_bin_add(GstBin *, GstElement *);
gboolean gst_bin_remove(GstBin *, GstElement *);
void gst_bin_add_many(GstBin *, GstElement *, ...);
GstElement *gst_bin_get_by_name(GstBin *, const gchar *);
gboolean gst_element_link(GstElement *, GstElement *);
void gst_element_unlink(GstElement *, GstElement *);
gboolean gst_element_link_many(GstElement *, GstElement *, ...);
GstStateChangeReturn gst_element_set_state(GstElement *, GstState);
GstStateChangeReturn gst_element_get_state(GstElement *, GstState *, GstState *, GstClockTime);
GstBus *gst_element_get_bus(GstElement *);
gboolean gst_element_post_message(GstElement *, GstMessage *);
GstBus *gst_pipeline_get_bus(GstPipeline *);
GstBus *gst_bus_new(void);
gboolean gst_bus_post(GstBus *, GstMessage *);
gboolean gst_bus_have_pending(GstBus *);
GstMessage *gst_bus_pop(GstBus *);
GstMessage *gst_bus_pop_filtered(GstBus *, GstMessageType);
GstMessage *gst_bus_timed_pop(GstBus *, GstClockTime);
GstMessage *gst_bus_timed_pop_filtered(GstBus *, GstClockTime, GstMessageType);
GstMessage *gst_bus_peek(GstBus *);
void gst_bus_set_flushing(GstBus *, gboolean);
GSource *gst_bus_create_watch(GstBus *);
guint gst_bus_add_watch(GstBus *, GstBusFunc, gpointer);
guint gst_bus_add_watch_full(GstBus *, gint, GstBusFunc, gpointer, GDestroyNotify);
gboolean gst_bus_remove_watch(GstBus *);
gboolean gst_bus_async_signal_func(GstBus *, GstMessage *, gpointer);
void gst_bus_add_signal_watch(GstBus *);
void gst_bus_add_signal_watch_full(GstBus *, gint);
void gst_bus_remove_signal_watch(GstBus *);
GstMiniObject *gst_mini_object_ref(GstMiniObject *);
void gst_mini_object_unref(GstMiniObject *);
GstMessage *gst_message_ref(GstMessage *);
void gst_message_unref(GstMessage *);
GstMessage *gst_message_new_eos(GstObject *);
GstMessage *gst_message_new_error(GstObject *, GError *, const gchar *);
void gst_message_parse_error(GstMessage *, GError **, gchar **);
const gchar *gst_message_type_get_name(GstMessageType);
const gchar *gst_element_state_get_name(GstState);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstObject, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstElement, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstBus, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstMessage, gst_message_unref)
G_END_DECLS
#endif
