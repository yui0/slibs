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
#include <stdarg.h>

G_BEGIN_DECLS
typedef struct _GstObject GstObject;
typedef struct _GstElement GstElement;
typedef struct _GstBin GstBin;
typedef struct _GstPipeline GstPipeline;
typedef struct _GstBus GstBus;
typedef struct _GstMiniObject GstMiniObject;
typedef struct _GstMessage GstMessage;
typedef struct _GstStructure GstStructure;
typedef struct _GstContext GstContext;
typedef struct _GstClock GstClock;
typedef struct _GstToc GstToc;
typedef struct _GstTocEntry GstTocEntry;
typedef struct _GstDateTime GstDateTime;
typedef struct _GstTagList GstTagList;
typedef guint64 GstClockTime;
typedef struct _GstAllocator GstAllocator;
typedef struct _GstBuffer GstBuffer;
typedef struct _GstBufferPool GstBufferPool;
typedef struct _GstMemory GstMemory;
typedef struct _GstCaps GstCaps;
typedef struct _GstSample GstSample;

typedef enum {
  GST_FORMAT_UNDEFINED, GST_FORMAT_DEFAULT, GST_FORMAT_BYTES,
  GST_FORMAT_TIME, GST_FORMAT_BUFFERS, GST_FORMAT_PERCENT
} GstFormat;

typedef enum {
  GST_SEGMENT_FLAG_NONE = 0, GST_SEGMENT_FLAG_RESET = 1,
  GST_SEGMENT_FLAG_TRICKMODE = 1 << 4, GST_SEGMENT_FLAG_SEGMENT = 1 << 3,
  GST_SEGMENT_FLAG_TRICKMODE_KEY_UNITS = 1 << 7, GST_SEGMENT_FLAG_TRICKMODE_NO_AUDIO = 1 << 8,
  GST_SEGMENT_FLAG_TRICKMODE_FORWARD_PREDICTED = 1 << 9
} GstSegmentFlags;

typedef struct _GstSegment {
  GstSegmentFlags flags;
  gdouble rate, applied_rate;
  GstFormat format;
  guint64 base, offset, start, stop, time, position, duration;
  gpointer _gst_reserved[4];
} GstSegment;

typedef enum {
  GST_MEMORY_FLAG_READONLY = 1 << 1, GST_MEMORY_FLAG_NO_SHARE = 1 << 4,
  GST_MEMORY_FLAG_ZERO_PREFIXED = 1 << 5, GST_MEMORY_FLAG_ZERO_PADDED = 1 << 6,
  GST_MEMORY_FLAG_PHYSICALLY_CONTIGUOUS = 1 << 7, GST_MEMORY_FLAG_NOT_MAPPABLE = 1 << 8
} GstMemoryFlags;

typedef enum { GST_MAP_READ = 1, GST_MAP_WRITE = 2, GST_MAP_FLAG_LAST = 1 << 8 } GstMapFlags;
#define GST_MAP_READWRITE ((GstMapFlags)(GST_MAP_READ | GST_MAP_WRITE))

typedef struct _GstAllocationParams {
  GstMemoryFlags flags;
  gsize align, prefix, padding;
  gpointer _gst_reserved[4];
} GstAllocationParams;

typedef struct {
  GstMemory *memory;
  GstMapFlags flags;
  guint8 *data;
  gsize size, maxsize;
  gpointer user_data[4];
  gpointer _gst_reserved[4];
} GstMapInfo;
#define GST_MAP_INFO_INIT {NULL, (GstMapFlags)0, NULL, 0, 0, {NULL}, {NULL}}

typedef enum { GST_STATE_VOID_PENDING, GST_STATE_NULL, GST_STATE_READY, GST_STATE_PAUSED, GST_STATE_PLAYING } GstState;
typedef enum { GST_STATE_CHANGE_FAILURE, GST_STATE_CHANGE_SUCCESS, GST_STATE_CHANGE_ASYNC, GST_STATE_CHANGE_NO_PREROLL } GstStateChangeReturn;
typedef enum {
  GST_MESSAGE_UNKNOWN = 0, GST_MESSAGE_EOS = 1 << 0, GST_MESSAGE_ERROR = 1 << 1,
  GST_MESSAGE_WARNING = 1 << 2, GST_MESSAGE_INFO = 1 << 3,
  GST_MESSAGE_TAG = 1 << 4, GST_MESSAGE_BUFFERING = 1 << 5,
  GST_MESSAGE_STATE_CHANGED = 1 << 6, GST_MESSAGE_NEW_CLOCK = 1 << 11, GST_MESSAGE_APPLICATION = 1 << 14,
  GST_MESSAGE_LATENCY = 1 << 19, GST_MESSAGE_ASYNC_DONE = 1 << 21, GST_MESSAGE_REQUEST_STATE = 1 << 22,
  GST_MESSAGE_PROGRESS = 1 << 25, GST_MESSAGE_TOC = 1 << 26,
  GST_MESSAGE_NEED_CONTEXT = 1 << 29, GST_MESSAGE_HAVE_CONTEXT = 1 << 30,
  GST_MESSAGE_EXTENDED = (gint)(1u << 31), GST_MESSAGE_PROPERTY_NOTIFY = GST_MESSAGE_EXTENDED + 3,
  GST_MESSAGE_ANY = (gint)0xffffffffu
} GstMessageType;
typedef enum {
  GST_PARSE_ERROR_SYNTAX, GST_PARSE_ERROR_NO_SUCH_ELEMENT, GST_PARSE_ERROR_NO_SUCH_PROPERTY,
  GST_PARSE_ERROR_LINK, GST_PARSE_ERROR_COULD_NOT_SET_PROPERTY, GST_PARSE_ERROR_EMPTY_BIN,
  GST_PARSE_ERROR_EMPTY, GST_PARSE_ERROR_DELAYED_LINK
} GstParseError;

typedef enum { GST_BUFFERING_STREAM, GST_BUFFERING_DOWNLOAD, GST_BUFFERING_TIMESHIFT, GST_BUFFERING_LIVE } GstBufferingMode;
typedef enum {
  GST_PROGRESS_TYPE_START, GST_PROGRESS_TYPE_CONTINUE, GST_PROGRESS_TYPE_COMPLETE, GST_PROGRESS_TYPE_CANCELED,
  GST_PROGRESS_TYPE_ERROR
} GstProgressType;

typedef enum { GST_TOC_SCOPE_GLOBAL = 1, GST_TOC_SCOPE_CURRENT = 2 } GstTocScope;
typedef enum {
  GST_TOC_ENTRY_TYPE_ANGLE = -3, GST_TOC_ENTRY_TYPE_VERSION, GST_TOC_ENTRY_TYPE_EDITION,
  GST_TOC_ENTRY_TYPE_INVALID, GST_TOC_ENTRY_TYPE_TITLE, GST_TOC_ENTRY_TYPE_TRACK, GST_TOC_ENTRY_TYPE_CHAPTER
} GstTocEntryType;
typedef enum { GST_TOC_LOOP_NONE, GST_TOC_LOOP_FORWARD, GST_TOC_LOOP_REVERSE, GST_TOC_LOOP_PING_PONG } GstTocLoopType;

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

struct _GstMemory {
  GstMiniObject mini_object;
  GstAllocator *allocator;
  GstMemory *parent;
  gsize maxsize, align, offset, size;
};

struct _GstBuffer {
  GstMiniObject mini_object;
  GstBufferPool *pool;
  GstClockTime pts, dts, duration;
  guint64 offset, offset_end;
};

struct _GstCaps {
  GstMiniObject mini_object;
};

struct _GstTagList {
  GstMiniObject mini_object;
};

typedef enum {
  GST_TAG_MERGE_UNDEFINED, GST_TAG_MERGE_REPLACE_ALL, GST_TAG_MERGE_REPLACE,
  GST_TAG_MERGE_APPEND, GST_TAG_MERGE_PREPEND, GST_TAG_MERGE_KEEP,
  GST_TAG_MERGE_KEEP_ALL, GST_TAG_MERGE_COUNT
} GstTagMergeMode;

typedef enum {
  GST_TAG_FLAG_UNDEFINED, GST_TAG_FLAG_META, GST_TAG_FLAG_ENCODED,
  GST_TAG_FLAG_DECODED, GST_TAG_FLAG_COUNT
} GstTagFlag;

typedef enum { GST_TAG_SCOPE_STREAM, GST_TAG_SCOPE_GLOBAL } GstTagScope;
typedef void (*GstTagForeachFunc)(const GstTagList *, const gchar *, gpointer);
typedef void (*GstTagMergeFunc)(GValue *, const GValue *);

struct _GstMessage {
  GstMiniObject mini_object;
  GstMessageType type;
  GstClockTime timestamp;
  GstObject *src;
  guint32 seqnum;
  GMutex lock;
  GCond cond;
};

typedef enum { GST_BUS_DROP, GST_BUS_PASS, GST_BUS_ASYNC } GstBusSyncReply;
typedef GstBusSyncReply (*GstBusSyncHandler)(GstBus *, GstMessage *, gpointer);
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
#define GST_TYPE_STRUCTURE (gst_structure_get_type())
#define GST_TYPE_DATE_TIME (_gst_date_time_type)
#define GST_TYPE_TAG_LIST (_gst_tag_list_type)
#define GST_TYPE_LIST (_gst_value_list_type)
#define GST_VALUE_HOLDS_LIST(value) ((value) != NULL && G_VALUE_TYPE(value) == GST_TYPE_LIST)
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

extern GType _gst_date_time_type, _gst_tag_list_type, _gst_value_list_type;
extern GType _gst_structure_type;
GOptionGroup *gst_init_get_option_group(void);
GstClockTime gst_util_get_timestamp(void);
void gst_print(const gchar *, ...) G_GNUC_PRINTF(1, 2);
void gst_printerr(const gchar *, ...) G_GNUC_PRINTF(1, 2);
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
gchar *gst_object_get_path_string(GstObject *);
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
void gst_bus_set_sync_handler(GstBus *, GstBusSyncHandler, gpointer, GDestroyNotify);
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
GstMessage *gst_message_new_custom(GstMessageType, GstObject *, GstStructure *);
GstMessage *gst_message_new_application(GstObject *, GstStructure *);
GstMessage *gst_message_new_warning(GstObject *, GError *, const gchar *);
GstMessage *gst_message_new_info(GstObject *, GError *, const gchar *);
GstMessage *gst_message_new_state_changed(GstObject *, GstState, GstState, GstState);
void gst_message_parse_warning(GstMessage *, GError **, gchar **);
void gst_message_parse_info(GstMessage *, GError **, gchar **);
void gst_message_parse_state_changed(GstMessage *, GstState *, GstState *, GstState *);
guint32 gst_message_get_seqnum(GstMessage *);
void gst_message_set_seqnum(GstMessage *, guint32);
const GstStructure *gst_message_get_structure(GstMessage *);
const GstStructure *gst_message_get_details(GstMessage *);
void gst_message_set_details(GstMessage *, GstStructure *);
const gchar *gst_state_get_name(GstState);
GType gst_structure_get_type(void);
GstStructure *gst_structure_new_empty(const gchar *);
GstStructure *gst_structure_new(const gchar *, const gchar *, ...) G_GNUC_NULL_TERMINATED;
GstStructure *gst_structure_new_valist(const gchar *, const gchar *, va_list);
GstStructure *gst_structure_copy(const GstStructure *);
void gst_structure_free(GstStructure *);
void gst_structure_set(GstStructure *, const gchar *, ...) G_GNUC_NULL_TERMINATED;
void gst_structure_set_valist(GstStructure *, const gchar *, va_list);
void gst_structure_set_value(GstStructure *, const gchar *, const GValue *);
const gchar *gst_structure_get_name(const GstStructure *);
gboolean gst_structure_has_name(const GstStructure *, const gchar *);
const GValue *gst_structure_get_value(const GstStructure *, const gchar *);
const gchar *gst_structure_get_string(const GstStructure *, const gchar *);
gint gst_structure_n_fields(const GstStructure *);
const gchar *gst_structure_nth_field_name(const GstStructure *, guint);
gchar *gst_structure_to_string(const GstStructure *);
gchar *gst_value_serialize(const GValue *);
const gchar *gst_message_type_get_name(GstMessageType);
const gchar *gst_element_state_get_name(GstState);

GType gst_date_time_get_type(void);
GstDateTime *gst_date_time_ref(GstDateTime *);
void gst_date_time_unref(GstDateTime *);
GstDateTime *gst_date_time_new(gfloat, gint, gint, gint, gint, gint, gdouble);
GstDateTime *gst_date_time_new_local_time(gint, gint, gint, gint, gint, gdouble);
GstDateTime *gst_date_time_new_y(gint);
GstDateTime *gst_date_time_new_ym(gint, gint);
GstDateTime *gst_date_time_new_ymd(gint, gint, gint);
GstDateTime *gst_date_time_new_now_local_time(void);
GstDateTime *gst_date_time_new_now_utc(void);
GstDateTime *gst_date_time_new_from_unix_epoch_local_time(gint64);
GstDateTime *gst_date_time_new_from_unix_epoch_utc(gint64);
GstDateTime *gst_date_time_new_from_unix_epoch_local_time_usecs(gint64);
GstDateTime *gst_date_time_new_from_unix_epoch_utc_usecs(gint64);
GstDateTime *gst_date_time_new_from_g_date_time(GDateTime *);
GDateTime *gst_date_time_to_g_date_time(GstDateTime *);
GstDateTime *gst_date_time_new_from_iso8601_string(const gchar *);
gchar *gst_date_time_to_iso8601_string(GstDateTime *);
gboolean gst_date_time_has_year(const GstDateTime *);
gboolean gst_date_time_has_month(const GstDateTime *);
gboolean gst_date_time_has_day(const GstDateTime *);
gboolean gst_date_time_has_time(const GstDateTime *);
gboolean gst_date_time_has_second(const GstDateTime *);
gint gst_date_time_get_year(const GstDateTime *);
gint gst_date_time_get_month(const GstDateTime *);
gint gst_date_time_get_day(const GstDateTime *);
gint gst_date_time_get_hour(const GstDateTime *);
gint gst_date_time_get_minute(const GstDateTime *);
gint gst_date_time_get_second(const GstDateTime *);
gint gst_date_time_get_microsecond(const GstDateTime *);
gfloat gst_date_time_get_time_zone_offset(const GstDateTime *);

GType gst_value_list_get_type(void);
GValue *gst_value_list_init(GValue *, guint);
void gst_value_list_append_value(GValue *, const GValue *);
void gst_value_list_append_and_take_value(GValue *, GValue *);
void gst_value_list_prepend_value(GValue *, const GValue *);
guint gst_value_list_get_size(const GValue *);
const GValue *gst_value_list_get_value(const GValue *, guint);

#define GST_TAG_TITLE "title"
#define GST_TAG_ARTIST "artist"
#define GST_TAG_ALBUM "album"
#define GST_TAG_ALBUM_ARTIST "album-artist"
#define GST_TAG_COMMENT "comment"
#define GST_TAG_GENRE "genre"
#define GST_TAG_DATE "date"
#define GST_TAG_DATE_TIME "datetime"
#define GST_TAG_TRACK_NUMBER "track-number"
#define GST_TAG_TRACK_COUNT "track-count"
#define GST_TAG_DURATION "duration"
#define GST_TAG_LANGUAGE_CODE "language-code"
GType gst_tag_list_get_type(void);
void gst_tag_register(const gchar *, GstTagFlag, GType, const gchar *, const gchar *, GstTagMergeFunc);
void gst_tag_register_static(const gchar *, GstTagFlag, GType, const gchar *, const gchar *, GstTagMergeFunc);
gboolean gst_tag_exists(const gchar *);
GType gst_tag_get_type(const gchar *);
const gchar *gst_tag_get_nick(const gchar *);
GstTagFlag gst_tag_get_flag(const gchar *);
gboolean gst_tag_is_fixed(const gchar *);
void gst_tag_merge_use_first(GValue *, const GValue *);
void gst_tag_merge_strings_with_comma(GValue *, const GValue *);
GstTagList *gst_tag_list_new_empty(void);
GstTagList *gst_tag_list_new(const gchar *, ...) G_GNUC_NULL_TERMINATED;
GstTagList *gst_tag_list_new_valist(va_list);
GstTagList *gst_tag_list_copy(const GstTagList *);
GstTagList *gst_tag_list_ref(GstTagList *);
void gst_tag_list_unref(GstTagList *);
gboolean gst_tag_list_is_writable(const GstTagList *);
GstTagList *gst_tag_list_make_writable(GstTagList *);
void gst_tag_list_set_scope(GstTagList *, GstTagScope);
GstTagScope gst_tag_list_get_scope(const GstTagList *);
gint gst_tag_list_n_tags(const GstTagList *);
const gchar *gst_tag_list_nth_tag_name(const GstTagList *, guint);
gboolean gst_tag_list_is_empty(const GstTagList *);
void gst_tag_list_add_value(GstTagList *, GstTagMergeMode, const gchar *, const GValue *);
void gst_tag_list_add_values(GstTagList *, GstTagMergeMode, const gchar *, ...) G_GNUC_NULL_TERMINATED;
void gst_tag_list_add_valist_values(GstTagList *, GstTagMergeMode, const gchar *, va_list);
void gst_tag_list_add(GstTagList *, GstTagMergeMode, const gchar *, ...) G_GNUC_NULL_TERMINATED;
void gst_tag_list_add_valist(GstTagList *, GstTagMergeMode, const gchar *, va_list);
void gst_tag_list_remove_tag(GstTagList *, const gchar *);
void gst_tag_list_insert(GstTagList *, const GstTagList *, GstTagMergeMode);
GstTagList *gst_tag_list_merge(const GstTagList *, const GstTagList *, GstTagMergeMode);
void gst_tag_list_foreach(const GstTagList *, GstTagForeachFunc, gpointer);
const GValue *gst_tag_list_get_value_index(const GstTagList *, const gchar *, guint);
guint gst_tag_list_get_tag_size(const GstTagList *, const gchar *);
gboolean gst_tag_list_copy_value(GValue *, const GstTagList *, const gchar *);
gboolean gst_tag_list_peek_string_index(const GstTagList *, const gchar *, guint, const gchar **);
gchar *gst_tag_list_to_string(const GstTagList *);
GstMessage *gst_message_new_tag(GstObject *, GstTagList *);
void gst_message_parse_tag(GstMessage *, GstTagList **);

gboolean gst_tag_list_get_boolean(const GstTagList *, const gchar *, gboolean *);
gboolean gst_tag_list_get_boolean_index(const GstTagList *, const gchar *, guint, gboolean *);
gboolean gst_tag_list_get_int(const GstTagList *, const gchar *, gint *);
gboolean gst_tag_list_get_int_index(const GstTagList *, const gchar *, guint, gint *);
gboolean gst_tag_list_get_uint(const GstTagList *, const gchar *, guint *);
gboolean gst_tag_list_get_uint_index(const GstTagList *, const gchar *, guint, guint *);
gboolean gst_tag_list_get_int64(const GstTagList *, const gchar *, gint64 *);
gboolean gst_tag_list_get_int64_index(const GstTagList *, const gchar *, guint, gint64 *);
gboolean gst_tag_list_get_uint64(const GstTagList *, const gchar *, guint64 *);
gboolean gst_tag_list_get_uint64_index(const GstTagList *, const gchar *, guint, guint64 *);
gboolean gst_tag_list_get_float(const GstTagList *, const gchar *, gfloat *);
gboolean gst_tag_list_get_float_index(const GstTagList *, const gchar *, guint, gfloat *);
gboolean gst_tag_list_get_double(const GstTagList *, const gchar *, gdouble *);
gboolean gst_tag_list_get_double_index(const GstTagList *, const gchar *, guint, gdouble *);
gboolean gst_tag_list_get_string(const GstTagList *, const gchar *, gchar * *);
gboolean gst_tag_list_get_string_index(const GstTagList *, const gchar *, guint, gchar * *);
gboolean gst_tag_list_get_pointer(const GstTagList *, const gchar *, gpointer *);
gboolean gst_tag_list_get_pointer_index(const GstTagList *, const gchar *, guint, gpointer *);
gboolean gst_tag_list_get_date(const GstTagList *, const gchar *, GDate * *);
gboolean gst_tag_list_get_date_index(const GstTagList *, const gchar *, guint, GDate * *);
gboolean gst_tag_list_get_date_time(const GstTagList *, const gchar *, GstDateTime * *);
gboolean gst_tag_list_get_date_time_index(const GstTagList *, const gchar *, guint, GstDateTime * *);

GstMiniObject *gst_mini_object_copy(const GstMiniObject *);
gboolean gst_mini_object_is_writable(const GstMiniObject *);
GstMiniObject *gst_mini_object_make_writable(GstMiniObject *);

extern GType _gst_buffer_type, _gst_memory_type, _gst_caps_type, _gst_sample_type;
extern gsize gst_memory_alignment;
#define GST_TYPE_BUFFER (_gst_buffer_type)
#define GST_TYPE_MEMORY (_gst_memory_type)
#define GST_TYPE_CAPS (_gst_caps_type)
#define GST_TYPE_SAMPLE (_gst_sample_type)

#define GST_BUFFER_PTS(buffer) ((buffer)->pts)
#define GST_BUFFER_DTS(buffer) ((buffer)->dts)
#define GST_BUFFER_DURATION(buffer) ((buffer)->duration)
#define GST_BUFFER_OFFSET(buffer) ((buffer)->offset)
#define GST_BUFFER_OFFSET_END(buffer) ((buffer)->offset_end)
#define GST_BUFFER_OFFSET_NONE G_MAXUINT64
#define GST_TAG_IMAGE "image"
#define GST_TAG_PREVIEW_IMAGE "preview-image"
#define GST_TAG_ATTACHMENT "attachment"

GType gst_buffer_get_type(void);
GType gst_memory_get_type(void);
GType gst_caps_get_type(void);
GType gst_sample_get_type(void);
GType gst_segment_get_type(void);
GType gst_format_get_type(void);
GType gst_segment_flags_get_type(void);
void gst_segment_init(GstSegment *, GstFormat);
GstSegment *gst_segment_new(void);
GstSegment *gst_segment_copy(const GstSegment *);
void gst_segment_copy_into(const GstSegment *, GstSegment *);
void gst_segment_free(GstSegment *);

void gst_allocation_params_init(GstAllocationParams *);
GstMemory *gst_memory_ref(GstMemory *);
void gst_memory_unref(GstMemory *);
gsize gst_memory_get_sizes(GstMemory *, gsize *, gsize *);
gboolean gst_memory_map(GstMemory *, GstMapInfo *, GstMapFlags);
void gst_memory_unmap(GstMemory *, GstMapInfo *);

GstBuffer *gst_buffer_new(void);
GstBuffer *gst_buffer_new_allocate(GstAllocator *, gsize, GstAllocationParams *);
GstBuffer *gst_buffer_new_wrapped_full(GstMemoryFlags, gpointer, gsize, gsize, gsize, gpointer, GDestroyNotify);
GstBuffer *gst_buffer_new_wrapped(gpointer, gsize);
GstBuffer *gst_buffer_new_wrapped_bytes(GBytes *);
GstBuffer *gst_buffer_new_memdup(gconstpointer, gsize);
GstBuffer *gst_buffer_ref(GstBuffer *);
void gst_buffer_unref(GstBuffer *);
GstBuffer *gst_buffer_copy(const GstBuffer *);
GstBuffer *gst_buffer_copy_deep(const GstBuffer *);
gsize gst_buffer_get_size(GstBuffer *);
gsize gst_buffer_get_sizes(GstBuffer *, gsize *, gsize *);
guint gst_buffer_n_memory(GstBuffer *);
GstMemory *gst_buffer_peek_memory(GstBuffer *, guint);
GstMemory *gst_buffer_get_memory(GstBuffer *, guint);
gboolean gst_buffer_map(GstBuffer *, GstMapInfo *, GstMapFlags);
void gst_buffer_unmap(GstBuffer *, GstMapInfo *);
gsize gst_buffer_fill(GstBuffer *, gsize, gconstpointer, gsize);
gsize gst_buffer_extract(GstBuffer *, gsize, gpointer, gsize);
gint gst_buffer_memcmp(GstBuffer *, gsize, gconstpointer, gsize);

GstCaps *gst_caps_new_empty(void);
GstCaps *gst_caps_new_any(void);
GstCaps *gst_caps_new_empty_simple(const gchar *);
GstCaps *gst_caps_new_simple(const gchar *, const gchar *, ...) G_GNUC_NULL_TERMINATED;
GstCaps *gst_caps_new_full(GstStructure *, ...) G_GNUC_NULL_TERMINATED;
GstCaps *gst_caps_new_full_valist(GstStructure *, va_list);
GstCaps *gst_caps_ref(GstCaps *);
void gst_caps_unref(GstCaps *);
GstCaps *gst_caps_copy(const GstCaps *);
gboolean gst_caps_is_any(const GstCaps *);
gboolean gst_caps_is_empty(const GstCaps *);
guint gst_caps_get_size(const GstCaps *);
GstStructure *gst_caps_get_structure(const GstCaps *, guint);
void gst_caps_append_structure(GstCaps *, GstStructure *);
void gst_caps_append(GstCaps *, GstCaps *);
gchar *gst_caps_to_string(const GstCaps *);

GstSample *gst_sample_new(GstBuffer *, GstCaps *, const GstSegment *, GstStructure *);
GstSample *gst_sample_ref(GstSample *);
void gst_sample_unref(GstSample *);
GstSample *gst_sample_copy(const GstSample *);
GstBuffer *gst_sample_get_buffer(GstSample *);
GstCaps *gst_sample_get_caps(GstSample *);
GstSegment *gst_sample_get_segment(GstSample *);
const GstStructure *gst_sample_get_info(GstSample *);
void gst_sample_set_buffer(GstSample *, GstBuffer *);
void gst_sample_set_caps(GstSample *, GstCaps *);
void gst_sample_set_segment(GstSample *, const GstSegment *);
gboolean gst_sample_set_info(GstSample *, GstStructure *);
gboolean gst_tag_list_get_sample(const GstTagList *, const gchar *, GstSample **);
gboolean gst_tag_list_get_sample_index(const GstTagList *, const gchar *, guint, GstSample **);

#define gst_memory_is_writable(mem) gst_mini_object_is_writable(GST_MINI_OBJECT(mem))
#define gst_buffer_is_writable(buffer) gst_mini_object_is_writable(GST_MINI_OBJECT(buffer))
#define gst_caps_is_writable(caps) gst_mini_object_is_writable(GST_MINI_OBJECT(caps))
#define gst_sample_is_writable(sample) gst_mini_object_is_writable(GST_MINI_OBJECT(sample))
#define gst_buffer_make_writable(buffer) ((GstBuffer *)gst_mini_object_make_writable(GST_MINI_OBJECT(buffer)))
#define gst_caps_make_writable(caps) ((GstCaps *)gst_mini_object_make_writable(GST_MINI_OBJECT(caps)))
#define gst_sample_make_writable(sample) ((GstSample *)gst_mini_object_make_writable(GST_MINI_OBJECT(sample)))

G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstSegment, gst_segment_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstMemory, gst_memory_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstBuffer, gst_buffer_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstCaps, gst_caps_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstSample, gst_sample_unref)

G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstDateTime, gst_date_time_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstTagList, gst_tag_list_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstStructure, gst_structure_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstObject, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstElement, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstBus, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstMessage, gst_message_unref)

#define GST_TYPE_CONTEXT (_gst_context_type)
#define GST_TYPE_TOC (_gst_toc_type)
#define GST_TYPE_CLOCK (gst_clock_get_type())
#define GST_IS_ELEMENT(obj) (G_TYPE_CHECK_INSTANCE_TYPE((obj), GST_TYPE_ELEMENT))
extern GType _gst_context_type, _gst_toc_type;

GType gst_context_get_type(void);
GstContext *gst_context_new(const gchar *, gboolean);
GstContext *gst_context_ref(GstContext *);
void gst_context_unref(GstContext *);
GstContext *gst_context_copy(const GstContext *);
GstContext *gst_context_make_writable(GstContext *);
const gchar *gst_context_get_context_type(const GstContext *);
gboolean gst_context_has_context_type(const GstContext *, const gchar *);
gboolean gst_context_is_persistent(const GstContext *);
const GstStructure *gst_context_get_structure(const GstContext *);
GstStructure *gst_context_writable_structure(GstContext *);
void gst_element_set_context(GstElement *, GstContext *);
GstContext *gst_element_get_context(GstElement *, const gchar *);
GstContext *gst_element_get_context_unlocked(GstElement *, const gchar *);
GList *gst_element_get_contexts(GstElement *);

GType gst_clock_get_type(void);
GType gst_system_clock_get_type(void);
GstClock *gst_system_clock_obtain(void);
void gst_system_clock_set_default(GstClock *);
GstClockTime gst_clock_get_time(GstClock *);
GstClockTime gst_clock_get_internal_time(GstClock *);
GstClockTime gst_clock_get_resolution(GstClock *);

GType gst_toc_get_type(void);
GType gst_toc_entry_get_type(void);
GstToc *gst_toc_new(GstTocScope);
GstTocScope gst_toc_get_scope(const GstToc *);
void gst_toc_set_tags(GstToc *, GstTagList *);
void gst_toc_merge_tags(GstToc *, GstTagList *, GstTagMergeMode);
GstTagList *gst_toc_get_tags(const GstToc *);
void gst_toc_append_entry(GstToc *, GstTocEntry *);
GList *gst_toc_get_entries(const GstToc *);
GstTocEntry *gst_toc_entry_new(GstTocEntryType, const gchar *);
GstTocEntry *gst_toc_find_entry(const GstToc *, const gchar *);
GstTocEntryType gst_toc_entry_get_entry_type(const GstTocEntry *);
const gchar *gst_toc_entry_get_uid(const GstTocEntry *);
void gst_toc_entry_append_sub_entry(GstTocEntry *, GstTocEntry *);
GList *gst_toc_entry_get_sub_entries(const GstTocEntry *);
void gst_toc_entry_set_tags(GstTocEntry *, GstTagList *);
void gst_toc_entry_merge_tags(GstTocEntry *, GstTagList *, GstTagMergeMode);
GstTagList *gst_toc_entry_get_tags(const GstTocEntry *);
gboolean gst_toc_entry_is_alternative(const GstTocEntry *);
gboolean gst_toc_entry_is_sequence(const GstTocEntry *);
void gst_toc_entry_set_start_stop_times(GstTocEntry *, gint64, gint64);
gboolean gst_toc_entry_get_start_stop_times(const GstTocEntry *, gint64 *, gint64 *);
void gst_toc_entry_set_loop(GstTocEntry *, GstTocLoopType, gint);
gboolean gst_toc_entry_get_loop(const GstTocEntry *, GstTocLoopType *, gint *);
GstToc *gst_toc_entry_get_toc(GstTocEntry *);
GstTocEntry *gst_toc_entry_get_parent(GstTocEntry *);
const gchar *gst_toc_entry_type_get_nick(GstTocEntryType);
#define gst_toc_ref(toc) ((GstToc *)gst_mini_object_ref(GST_MINI_OBJECT(toc)))
#define gst_toc_copy(toc) ((GstToc *)gst_mini_object_copy(GST_MINI_OBJECT(toc)))
#define gst_toc_entry_ref(entry) ((GstTocEntry *)gst_mini_object_ref(GST_MINI_OBJECT(entry)))
#define gst_toc_entry_copy(entry) ((GstTocEntry *)gst_mini_object_copy(GST_MINI_OBJECT(entry)))
static inline void gst_toc_unref(GstToc *toc) { gst_mini_object_unref(GST_MINI_OBJECT(toc)); }
static inline void gst_toc_entry_unref(GstTocEntry *entry) { gst_mini_object_unref(GST_MINI_OBJECT(entry)); }

GType gst_buffering_mode_get_type(void);
GType gst_progress_type_get_type(void);
GstMessage *gst_message_new_have_context(GstObject *, GstContext *);
void gst_message_parse_have_context(GstMessage *, GstContext **);
GstMessage *gst_message_new_need_context(GstObject *, const gchar *);
gboolean gst_message_parse_context_type(GstMessage *, const gchar **);
GstMessage *gst_message_new_request_state(GstObject *, GstState);
void gst_message_parse_request_state(GstMessage *, GstState *);
GstMessage *gst_message_new_buffering(GstObject *, gint);
void gst_message_parse_buffering(GstMessage *, gint *);
void gst_message_set_buffering_stats(GstMessage *, GstBufferingMode, gint, gint, gint64);
void gst_message_parse_buffering_stats(GstMessage *, GstBufferingMode *, gint *, gint *, gint64 *);
GstMessage *gst_message_new_progress(GstObject *, GstProgressType, const gchar *, const gchar *);
void gst_message_parse_progress(GstMessage *, GstProgressType *, gchar **, gchar **);
GstMessage *gst_message_new_new_clock(GstObject *, GstClock *);
void gst_message_parse_new_clock(GstMessage *, GstClock **);
GstMessage *gst_message_new_toc(GstObject *, GstToc *, gboolean);
void gst_message_parse_toc(GstMessage *, GstToc **, gboolean *);
GstMessage *gst_message_new_property_notify(GstObject *, const gchar *, GValue *);
void gst_message_parse_property_notify(GstMessage *, GstObject **, const gchar **, const GValue **);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstContext, gst_context_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstClock, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstToc, gst_toc_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstTocEntry, gst_toc_entry_unref)

typedef struct _GstPad GstPad;
typedef struct _GstEvent GstEvent;
typedef enum { GST_PAD_UNKNOWN, GST_PAD_SRC, GST_PAD_SINK } GstPadDirection;
typedef enum {
  GST_PAD_LINK_OK = 0, GST_PAD_LINK_WRONG_HIERARCHY = -1, GST_PAD_LINK_WAS_LINKED = -2,
  GST_PAD_LINK_WRONG_DIRECTION = -3, GST_PAD_LINK_NOFORMAT = -4, GST_PAD_LINK_NOSCHED = -5,
  GST_PAD_LINK_REFUSED = -6
} GstPadLinkReturn;
typedef enum { GST_EVENT_UNKNOWN = 0, GST_EVENT_EOS = (110 << 8) | 14 } GstEventType;
struct _GstEvent {
  GstMiniObject mini_object;
  GstEventType type;
  guint64 timestamp;
  guint32 seqnum;
};
typedef enum {
  GST_DEBUG_GRAPH_SHOW_MEDIA_TYPE = 1 << 0,
  GST_DEBUG_GRAPH_SHOW_CAPS_DETAILS = 1 << 1,
  GST_DEBUG_GRAPH_SHOW_NON_DEFAULT_PARAMS = 1 << 2,
  GST_DEBUG_GRAPH_SHOW_STATES = 1 << 3,
  GST_DEBUG_GRAPH_SHOW_FULL_PARAMS = 1 << 4,
  GST_DEBUG_GRAPH_SHOW_ALL = (1 << 4) - 1,
  GST_DEBUG_GRAPH_SHOW_VERBOSE = -1
} GstDebugGraphDetails;
extern GType _gst_event_type;
#define GST_TYPE_EVENT (_gst_event_type)
#define GST_TYPE_PAD (gst_pad_get_type())
#define GST_EVENT_TYPE(event) ((event)->type)
#define GST_EVENT_SEQNUM(event) ((event)->seqnum)

GType gst_pad_get_type(void);
GstPad *gst_pad_new(const gchar *, GstPadDirection);
GstPadDirection gst_pad_get_direction(GstPad *);
GstElement *gst_pad_get_parent_element(GstPad *);
GstPad *gst_element_get_static_pad(GstElement *, const gchar *);
GstPad *gst_pad_get_peer(GstPad *);
gboolean gst_pad_is_linked(GstPad *);
GstPadLinkReturn gst_pad_link(GstPad *, GstPad *);
gboolean gst_pad_unlink(GstPad *, GstPad *);

GType gst_event_get_type(void);
GstEvent *gst_event_new_eos(void);
GstEvent *gst_event_ref(GstEvent *);
void gst_event_unref(GstEvent *);
guint32 gst_event_get_seqnum(GstEvent *);
void gst_event_set_seqnum(GstEvent *, guint32);
const gchar *gst_event_type_get_name(GstEventType);
gboolean gst_element_send_event(GstElement *, GstEvent *);

gboolean gst_element_query_position(GstElement *, GstFormat, gint64 *);
gboolean gst_element_query_duration(GstElement *, GstFormat, gint64 *);
gboolean gst_bin_recalculate_latency(GstBin *);
gulong gst_element_add_property_deep_notify_watch(GstElement *, const gchar *, gboolean);
void gst_element_remove_property_notify_watch(GstElement *, gulong);
gchar *gst_debug_bin_to_dot_data(GstBin *, GstDebugGraphDetails);
void gst_debug_bin_to_dot_file(GstBin *, GstDebugGraphDetails, const gchar *);
void gst_debug_bin_to_dot_file_with_ts(GstBin *, GstDebugGraphDetails, const gchar *);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstPad, gst_object_unref)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(GstEvent, gst_event_unref)

G_END_DECLS
#endif
