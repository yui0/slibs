/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include "packet_codec.h"
#include "gst/gst.h"
#include "libcats/codec.h"
#include <glib/gstdio.h>
#include <gobject/gvaluecollector.h>
#include <time.h>
#include <stdarg.h>

struct _GstObject {
  GInitiallyUnowned instance;
  GMutex lock;
  gchar *name;
  GstObject *parent;
};
typedef struct {
  GInitiallyUnownedClass parent;
} GstObjectClass;
struct _GstElement {
  GstObject parent;
  const struct Factory *factory;
  gchar *location;
  gboolean sync;
  GstState state;
  GstStateChangeReturn state_result;
  GstPad *src_pad, *sink_pad;
  GHashTable *contexts;
  GWeakRef up, next, previous;
};
typedef struct {
  GstObjectClass parent;
} GstElementClass;
struct _GstBin {
  GstElement parent;
  GPtrArray *children;
};
typedef struct {
  GstElementClass parent;
} GstBinClass;
struct _GstPipeline {
  GstBin parent;
  GstBus *bus;
  gint64 bytes_read;
  guint32 requested_eos;
  gboolean eos;
  GRecMutex lock;
};
typedef struct {
  GstBinClass parent;
} GstPipelineClass;
typedef struct {
  gatomicrefcount refs;
  GstBusSyncHandler func;
  gpointer user;
  GDestroyNotify destroy;
} BusHandler;

static void bus_handler_unref(BusHandler *);

struct _GstBus {
  GstObject parent;
  GMutex lock;
  GCond changed;
  GQueue messages;
  gboolean flushing;
  BusHandler *sync;
  GSource *watch;
  guint signal_watch_refs;
};
typedef struct {
  GstObjectClass parent;
} GstBusClass;

struct _GstClock {
  GstObject parent;
};
typedef struct {
  GstObjectClass parent;
} GstClockClass;
typedef struct {
  GstClock parent;
} GstSystemClock;
typedef struct {
  GstClockClass parent;
} GstSystemClockClass;

struct _GstPad {
  GstObject parent;
  GstPadDirection direction;
  GWeakRef owner;
};

typedef struct {
  GstObjectClass parent;
} GstPadClass;

G_DEFINE_TYPE(GstObject, gst_object, G_TYPE_INITIALLY_UNOWNED)
G_DEFINE_TYPE(GstElement, gst_element, GST_TYPE_OBJECT)
G_DEFINE_TYPE(GstBin, gst_bin, GST_TYPE_ELEMENT)
G_DEFINE_TYPE(GstPipeline, gst_pipeline, GST_TYPE_BIN)
G_DEFINE_TYPE(GstBus, gst_bus, GST_TYPE_OBJECT)
G_DEFINE_TYPE(GstPad, gst_pad, GST_TYPE_OBJECT)
G_DEFINE_TYPE(GstClock, gst_clock, GST_TYPE_OBJECT)
G_DEFINE_TYPE(GstSystemClock, gst_system_clock, GST_TYPE_CLOCK)

static void gst_clock_class_init(GstClockClass *klass) { (void)klass; }
static void gst_clock_init(GstClock *clock) { (void)clock; }
static void gst_system_clock_class_init(GstSystemClockClass *klass) { (void)klass; }
static void gst_system_clock_init(GstSystemClock *clock) { (void)clock; }

static gint initialized, names, sequence;
static guint bus_message_signal;
static guint object_deep_notify_signal;
static void object_notify(GObject *, GParamSpec *);
GType _gst_message_type, _gst_mini_object_type, _gst_structure_type;

GType _gst_date_time_type, _gst_tag_list_type, _gst_value_list_type;

GType _gst_buffer_type, _gst_memory_type, _gst_caps_type, _gst_sample_type;
gsize gst_memory_alignment = sizeof(gsize) - 1;

GType _gst_context_type, _gst_toc_type;

GType _gst_event_type;

gboolean gst_init_check(int *argc, char ***argv, GError **error)
{
  (void)argc;
  (void)argv;
  (void)error;
  gst_mini_object_get_type();
  gst_structure_get_type();
  gst_date_time_get_type();
  gst_buffer_get_type();
  gst_memory_get_type();
  gst_caps_get_type();
  gst_sample_get_type();
  gst_event_get_type();
  gst_context_get_type();
  gst_toc_get_type();
  gst_tag_list_get_type();
  gst_value_list_get_type();
  gst_message_get_type();
  g_atomic_int_set(&initialized, TRUE);
  return TRUE;
}

void gst_init(int *argc, char ***argv)
{
  gst_init_check(argc, argv, NULL);
}
static gboolean init_option_group(GOptionContext *context, GOptionGroup *group, gpointer user, GError **error)
{
  (void)context;
  (void)group;
  (void)user;
  return gst_init_check(NULL, NULL, error);
}

GOptionGroup *gst_init_get_option_group(void)
{
  GOptionGroup *group = g_option_group_new("gst", "GStreamer Options", "Show GStreamer Options", NULL, NULL);
  g_option_group_set_parse_hooks(group, NULL, init_option_group);
  return group;
}

GstClockTime gst_util_get_timestamp(void)
{
  return (GstClockTime)g_get_monotonic_time() * 1000;
}

void gst_print(const gchar *format, ...)
{
  va_list args;
  va_start(args, format);
  g_autofree gchar *message = g_strdup_vprintf(format, args);
  va_end(args);
  g_print("%s", message);
}

void gst_printerr(const gchar *format, ...)
{
  va_list args;
  va_start(args, format);
  g_autofree gchar *message = g_strdup_vprintf(format, args);
  va_end(args);
  g_printerr("%s", message);
}

gboolean gst_is_initialized(void)
{
  return g_atomic_int_get(&initialized);
}
void gst_deinit(void)
{
  g_atomic_int_set(&initialized, FALSE);
}
void gst_version(guint *major, guint *minor, guint *micro, guint *nano)
{
  if (major) *major = 1;
  if (minor) *minor = 0;
  if (micro) *micro = 0;
  if (nano) *nano = 0;
}
gchar *gst_version_string(void)
{
  return g_strdup("GStreamer 1.0.0 (cats-codec compatibility)");
}
GQuark gst_parse_error_quark(void)
{
  return g_quark_from_static_string("gst_parse_error");
}
GQuark gst_resource_error_quark(void)
{
  return g_quark_from_static_string("gst-resource-error-quark");
}
GQuark gst_stream_error_quark(void)
{
  return g_quark_from_static_string("gst-stream-error-quark");
}

gpointer gst_object_ref(gpointer object)
{
  return g_object_ref(object);
}
void gst_object_unref(gpointer object)
{
  g_object_unref(object);
}
gpointer gst_object_ref_sink(gpointer object)
{
  return g_object_ref_sink(object);
}
gchar *gst_object_get_name(GstObject *object)
{
  g_mutex_lock(&object->lock);
  gchar *name = g_strdup(object->name);
  g_mutex_unlock(&object->lock);
  return name;
}
gboolean gst_object_set_name(GstObject *object, const gchar *name)
{
  g_mutex_lock(&object->lock);
  if (object->parent) {
    g_mutex_unlock(&object->lock);
    return FALSE;
  }
  gchar *copy = name ? g_strdup(name) : g_strdup_printf("object%d", g_atomic_int_add(&names, 1));
  g_free(object->name);
  object->name = copy;
  g_mutex_unlock(&object->lock);
  return TRUE;
}

static void object_finalize(GObject *object)
{
  GstObject *gst = GST_OBJECT(object);
  g_free(gst->name);
  g_mutex_clear(&gst->lock);
  G_OBJECT_CLASS(gst_object_parent_class)->finalize(object);
}

static void object_get(GObject *object, guint id, GValue *value, GParamSpec *spec)
{
  if (id == 1) g_value_take_string(value, gst_object_get_name(GST_OBJECT(object)));
  else G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
}

static void object_set(GObject *object, guint id, const GValue *value, GParamSpec *spec)
{
  if (id == 1) gst_object_set_name(GST_OBJECT(object), g_value_get_string(value));
  else G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
}

static void gst_object_init(GstObject *object)
{
  g_mutex_init(&object->lock);
}
static void gst_object_class_init(GstObjectClass *klass)
{
  GObjectClass *type = G_OBJECT_CLASS(klass);
  type->notify = object_notify;
  object_deep_notify_signal = g_signal_new("deep-notify", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_FIRST | G_SIGNAL_DETAILED,
                                          0, NULL, NULL, NULL, G_TYPE_NONE, 2, GST_TYPE_OBJECT, G_TYPE_PARAM);
  type->finalize = object_finalize;
  type->get_property = object_get;
  type->set_property = object_set;
  g_object_class_install_property(type, 1, g_param_spec_string("name", "Name", "Object name", NULL,
                                  G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
}

static void element_finalize(GObject *object)
{
  GstElement *e = GST_ELEMENT(object);
  GstPad *pads[] = {e->src_pad, e->sink_pad};
  for (guint i = 0; i < G_N_ELEMENTS(pads); i++) {
    if (pads[i]) {
      g_weak_ref_set(&pads[i]->owner, NULL);
      GST_OBJECT(pads[i])->parent = NULL;
      gst_object_unref(pads[i]);
    }
  }
  g_hash_table_unref(e->contexts);
  g_free(e->location);
  g_weak_ref_clear(&e->up);
  g_weak_ref_clear(&e->next);
  g_weak_ref_clear(&e->previous);
  G_OBJECT_CLASS(gst_element_parent_class)->finalize(object);
}

static void element_get(GObject *object, guint id, GValue *value, GParamSpec *spec)
{
  GstElement *e = GST_ELEMENT(object);
  if (id == 2) g_value_set_string(value, e->location);
  else if (id == 3) g_value_set_boolean(value, e->sync);
  else G_OBJECT_CLASS(gst_element_parent_class)->get_property(object, id, value, spec);
}

static void element_set(GObject *object, guint id, const GValue *value, GParamSpec *spec)
{
  GstElement *e = GST_ELEMENT(object);
  if (id == 2) {
    g_free(e->location);
    e->location = g_value_dup_string(value);
  } else if (id == 3) {
    e->sync = g_value_get_boolean(value);
  } else {
    G_OBJECT_CLASS(gst_element_parent_class)->set_property(object, id, value, spec);
  }
}

static void gst_element_init(GstElement *e)
{
  e->contexts = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)gst_context_unref);
  g_weak_ref_init(&e->up, NULL);
  g_weak_ref_init(&e->next, NULL);
  g_weak_ref_init(&e->previous, NULL);
  e->state = GST_STATE_NULL;
  e->state_result = GST_STATE_CHANGE_SUCCESS;
  e->sync = TRUE;
}

static void gst_element_class_init(GstElementClass *klass)
{
  GObjectClass *type = G_OBJECT_CLASS(klass);
  type->finalize = element_finalize;
  type->get_property = element_get;
  type->set_property = element_set;
  GParamFlags flags = G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS;
  g_object_class_install_property(type, 2, g_param_spec_string("location", "Location", "File path", NULL, flags));
  g_object_class_install_property(type, 3, g_param_spec_boolean("sync", "Sync", "Sink synchronization", TRUE, flags));
}

static void bin_finalize(GObject *object)
{
  GstBin *bin = GST_BIN(object);
  for (guint i = 0; i < bin->children->len; i++) {
    GstObject *child = g_ptr_array_index(bin->children, i);
    g_mutex_lock(&child->lock);
    child->parent = NULL;
    g_mutex_unlock(&child->lock);
  }
  g_ptr_array_unref(bin->children);
  G_OBJECT_CLASS(gst_bin_parent_class)->finalize(object);
}

static void gst_bin_init(GstBin *bin)
{
  bin->children = g_ptr_array_new_with_free_func(g_object_unref);
}
static void gst_bin_class_init(GstBinClass *klass)
{
  G_OBJECT_CLASS(klass)->finalize = bin_finalize;
}

static void pipeline_finalize(GObject *object)
{
  GstPipeline *p = GST_PIPELINE(object);
  gst_bus_set_flushing(p->bus, TRUE);
  g_object_unref(p->bus);
  g_rec_mutex_clear(&p->lock);
  G_OBJECT_CLASS(gst_pipeline_parent_class)->finalize(object);
}

static void gst_pipeline_init(GstPipeline *p)
{
  p->bus = g_object_ref_sink(gst_bus_new());
  g_rec_mutex_init(&p->lock);
}

static void gst_pipeline_class_init(GstPipelineClass *klass)
{
  G_OBJECT_CLASS(klass)->finalize = pipeline_finalize;
}

static void bus_finalize(GObject *object)
{
  GstBus *bus = (GstBus *)object;
  g_queue_clear_full(&bus->messages, (GDestroyNotify)gst_message_unref);
  bus_handler_unref(g_steal_pointer(&bus->sync));
  g_mutex_clear(&bus->lock);
  g_cond_clear(&bus->changed);
  G_OBJECT_CLASS(gst_bus_parent_class)->finalize(object);
}

static void gst_bus_init(GstBus *bus)
{
  g_mutex_init(&bus->lock);
  g_cond_init(&bus->changed);
  g_queue_init(&bus->messages);
}

static void gst_bus_class_init(GstBusClass *klass)
{
  G_OBJECT_CLASS(klass)->finalize = bus_finalize;
  bus_message_signal = g_signal_new("message", G_TYPE_FROM_CLASS(klass), G_SIGNAL_RUN_LAST | G_SIGNAL_DETAILED,
                                    0, NULL, NULL, NULL, G_TYPE_NONE, 1, GST_TYPE_MESSAGE);
}

GstBus *gst_bus_new(void)
{
  return g_object_new(GST_TYPE_BUS, "name", NULL, NULL);
}
GstElement *gst_pipeline_new(const gchar *name)
{
  return g_object_new(GST_TYPE_PIPELINE, "name", name, NULL);
}
GstElement *gst_bin_new(const gchar *name)
{
  return g_object_new(GST_TYPE_BIN, "name", name, NULL);
}

static GstMiniObject *mini_copy(GstMiniObject *obj)
{
  return gst_mini_object_ref(obj);
}
GType gst_mini_object_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_mini_object_type = g_boxed_type_register_static("GstMiniObject", (GBoxedCopyFunc)mini_copy,
                            (GBoxedFreeFunc)gst_mini_object_unref);
    g_once_init_leave(&type, _gst_mini_object_type);
  }
  return type;
}

GType gst_message_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_message_type = g_boxed_type_register_static("GstMessage", (GBoxedCopyFunc)gst_message_ref,
                        (GBoxedFreeFunc)gst_message_unref);
    g_once_init_leave(&type, _gst_message_type);
  }
  return type;
}

GType gst_state_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    static const GEnumValue values[] = {
      {GST_STATE_VOID_PENDING, "GST_STATE_VOID_PENDING", "void-pending"}, {GST_STATE_NULL, "GST_STATE_NULL", "null"},
      {GST_STATE_READY, "GST_STATE_READY", "ready"}, {GST_STATE_PAUSED, "GST_STATE_PAUSED", "paused"},
      {GST_STATE_PLAYING, "GST_STATE_PLAYING", "playing"}, {0, NULL, NULL}
    };
    g_once_init_leave(&type, g_enum_register_static("GstState", values));
  }
  return type;
}

static const GFlagsValue message_types[] = {
  {GST_MESSAGE_EOS, "GST_MESSAGE_EOS", "eos"},
  {GST_MESSAGE_ERROR, "GST_MESSAGE_ERROR", "error"},
  {GST_MESSAGE_WARNING, "GST_MESSAGE_WARNING", "warning"},
  {GST_MESSAGE_INFO, "GST_MESSAGE_INFO", "info"},
  {GST_MESSAGE_TAG, "GST_MESSAGE_TAG", "tag"},
  {GST_MESSAGE_BUFFERING, "GST_MESSAGE_BUFFERING", "buffering"},
  {GST_MESSAGE_STATE_CHANGED, "GST_MESSAGE_STATE_CHANGED", "state-changed"},
  {GST_MESSAGE_NEW_CLOCK, "GST_MESSAGE_NEW_CLOCK", "new-clock"},
  {GST_MESSAGE_APPLICATION, "GST_MESSAGE_APPLICATION", "application"},
  {GST_MESSAGE_LATENCY, "GST_MESSAGE_LATENCY", "latency"},
  {GST_MESSAGE_ASYNC_DONE, "GST_MESSAGE_ASYNC_DONE", "async-done"},
  {GST_MESSAGE_REQUEST_STATE, "GST_MESSAGE_REQUEST_STATE", "request-state"},
  {GST_MESSAGE_PROGRESS, "GST_MESSAGE_PROGRESS", "progress"},
  {GST_MESSAGE_TOC, "GST_MESSAGE_TOC", "toc"},
  {GST_MESSAGE_NEED_CONTEXT, "GST_MESSAGE_NEED_CONTEXT", "need-context"},
  {GST_MESSAGE_HAVE_CONTEXT, "GST_MESSAGE_HAVE_CONTEXT", "have-context"},
  {GST_MESSAGE_EXTENDED, "GST_MESSAGE_EXTENDED", "extended"},
  {GST_MESSAGE_PROPERTY_NOTIFY, "GST_MESSAGE_PROPERTY_NOTIFY", "property-notify"},
  {GST_MESSAGE_ANY, "GST_MESSAGE_ANY", "any"},
  {0, NULL, NULL}
};

GType gst_message_type_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    g_once_init_leave(&type, g_flags_register_static("GstMessageType", message_types));
  }
  return type;
}

typedef enum { DATE_YEAR, DATE_MONTH, DATE_DAY, DATE_MINUTE, DATE_SECOND } DatePrecision;
struct _GstDateTime {
  gatomicrefcount refs;
  GDateTime *date;
  DatePrecision precision;
};

GType gst_date_time_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_date_time_type = g_boxed_type_register_static("GstDateTime", (GBoxedCopyFunc)gst_date_time_ref,
                                                       (GBoxedFreeFunc)gst_date_time_unref);
    g_once_init_leave(&type, _gst_date_time_type);
  }
  return type;
}

static GstDateTime *date_take(GDateTime *value, DatePrecision precision)
{
  if (!value) return NULL;
  GstDateTime *dt = g_new(GstDateTime, 1);
  g_atomic_ref_count_init(&dt->refs);
  dt->date = value;
  dt->precision = precision;
  return dt;
}

GstDateTime *gst_date_time_ref(GstDateTime *dt)
{
  g_return_val_if_fail(dt, NULL);
  g_atomic_ref_count_inc(&dt->refs);
  return dt;
}

void gst_date_time_unref(GstDateTime *dt)
{
  g_return_if_fail(dt);
  if (g_atomic_ref_count_dec(&dt->refs)) {
    g_date_time_unref(dt->date);
    g_free(dt);
  }
}

GstDateTime *gst_date_time_new_from_g_date_time(GDateTime *dt)
{
  return date_take(dt, DATE_SECOND);
}

GDateTime *gst_date_time_to_g_date_time(GstDateTime *dt)
{
  return dt && dt->precision == DATE_SECOND ? g_date_time_ref(dt->date) : NULL;
}

gboolean gst_date_time_has_year(const GstDateTime *dt) { return dt != NULL; }
gboolean gst_date_time_has_month(const GstDateTime *dt) { return dt && dt->precision >= DATE_MONTH; }
gboolean gst_date_time_has_day(const GstDateTime *dt) { return dt && dt->precision >= DATE_DAY; }
gboolean gst_date_time_has_time(const GstDateTime *dt) { return dt && dt->precision >= DATE_MINUTE; }
gboolean gst_date_time_has_second(const GstDateTime *dt) { return dt && dt->precision == DATE_SECOND; }

#define DATE_GET(name, has) \
gint gst_date_time_get_##name(const GstDateTime *dt) \
{ \
  return gst_date_time_has_##has(dt) ? g_date_time_get_##name(dt->date) : -1; \
}
DATE_GET(year, year)
DATE_GET(month, month)
DATE_GET(hour, time)
DATE_GET(minute, time)
DATE_GET(second, second)
DATE_GET(microsecond, second)
#undef DATE_GET

gint gst_date_time_get_day(const GstDateTime *dt)
{
  return gst_date_time_has_day(dt) ? g_date_time_get_day_of_month(dt->date) : -1;
}

gfloat gst_date_time_get_time_zone_offset(const GstDateTime *dt)
{
  return gst_date_time_has_time(dt) ? g_date_time_get_utc_offset(dt->date) / (3600.0 * G_TIME_SPAN_SECOND) : G_MAXFLOAT;
}

static GstDateTime *date_new(GTimeZone *zone, gint year, gint month, gint day, gint hour, gint minute, gdouble seconds)
{
  if (year < 1 || year > 9999 || month < -1 || day < -1 || hour < -1 || minute < -1) return NULL;
  DatePrecision precision = month == -1 ? DATE_YEAR : day == -1 ? DATE_MONTH : hour == -1 ? DATE_DAY :
                            seconds == -1 ? DATE_MINUTE : DATE_SECOND;
  if (precision < DATE_MONTH) month = 1;
  if (precision < DATE_DAY) day = 1;
  if (precision < DATE_MINUTE) hour = minute = 0;
  if (precision < DATE_SECOND) seconds = 0;
  if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 ||
      minute < 0 || minute > 59 || !(seconds >= 0 && seconds < 60)) return NULL;
  return date_take(g_date_time_new(zone, year, month, day, hour, minute, seconds), precision);
}

GstDateTime *gst_date_time_new(gfloat offset, gint year, gint month, gint day, gint hour, gint minute, gdouble seconds)
{
  if (!(offset >= -12 && offset <= 12)) return NULL;
  gint minutes = (gint)(offset * 60.0f);
  g_autoptr(GTimeZone) tz = g_time_zone_new_offset(minutes * 60);
  return date_new(tz, year, month, day, hour, minute, seconds);
}

GstDateTime *gst_date_time_new_local_time(gint year, gint month, gint day, gint hour, gint minute, gdouble seconds)
{
  g_autoptr(GTimeZone) tz = g_time_zone_new_local();
  return date_new(tz, year, month, day, hour, minute, seconds);
}

GstDateTime *gst_date_time_new_y(gint year) { return gst_date_time_new(0, year, -1, -1, -1, -1, -1); }
GstDateTime *gst_date_time_new_ym(gint year, gint month) { return gst_date_time_new(0, year, month, -1, -1, -1, -1); }
GstDateTime *gst_date_time_new_ymd(gint year, gint month, gint day) { return gst_date_time_new(0, year, month, day, -1, -1, -1); }

GstDateTime *gst_date_time_new_now_local_time(void) { return date_take(g_date_time_new_now_local(), DATE_SECOND); }
GstDateTime *gst_date_time_new_now_utc(void) { return date_take(g_date_time_new_now_utc(), DATE_SECOND); }

GstDateTime *gst_date_time_new_from_unix_epoch_local_time(gint64 secs)
{
  return date_take(g_date_time_new_from_unix_local(secs), DATE_SECOND);
}

GstDateTime *gst_date_time_new_from_unix_epoch_utc(gint64 secs)
{
  return date_take(g_date_time_new_from_unix_utc(secs), DATE_SECOND);
}

static GstDateTime *date_from_usecs(gint64 usecs, gboolean utc)
{
  g_autoptr(GDateTime) epoch = utc ? g_date_time_new_from_unix_utc(0) : g_date_time_new_from_unix_local(0);
  return date_take(g_date_time_add(epoch, usecs), DATE_SECOND);
}

GstDateTime *gst_date_time_new_from_unix_epoch_local_time_usecs(gint64 usecs) { return date_from_usecs(usecs, FALSE); }
GstDateTime *gst_date_time_new_from_unix_epoch_utc_usecs(gint64 usecs) { return date_from_usecs(usecs, TRUE); }

static gint date_digits(const gchar *text, gsize size)
{
  gint number = 0;
  for (gsize i = 0; i < size; i++) {
    if (!g_ascii_isdigit(text[i])) return -1;
    number = number * 10 + text[i] - '0';
  }
  return number;
}

GstDateTime *gst_date_time_new_from_iso8601_string(const gchar *text)
{
  if (!text || strlen(text) < 4) return NULL;
  gsize n = strlen(text);
  gint y = date_digits(text, 4);
  if (n == 4) return gst_date_time_new_y(y);
  if (n == 7 && text[4] == '-') {
    gint m = date_digits(text + 5, 2);
    return m > 0 ? gst_date_time_new_ym(y, m) : NULL;
  }
  if (n >= 10 && text[4] == '-' && text[7] == '-') {
    gint m = date_digits(text + 5, 2), d = date_digits(text + 8, 2);
    if (y < 1 || m < 1 || d < 1) return NULL;
    if (n == 10 || (n == 11 && text[10] == 'Z')) return gst_date_time_new_ymd(y, m, d);
    if (text[10] == 'T' || text[10] == ' ') {
      if (n == 13 && date_digits(text + 11, 2) >= 0) return gst_date_time_new_ymd(y, m, d);
      if (n >= 16 && text[13] == ':' && (n == 16 || text[16] != ':')) {
        g_autofree gchar *with_seconds = g_strdup_printf("%.*s:00%s", 16, text, text + 16);
        g_autoptr(GTimeZone) local = g_time_zone_new_local();
        return date_take(g_date_time_new_from_iso8601(with_seconds, local), DATE_MINUTE);
      }
    }
  }
  g_autoptr(GTimeZone) local = g_time_zone_new_local();
  return date_take(g_date_time_new_from_iso8601(text, local), DATE_SECOND);
}

static gchar *date_format(GstDateTime *dt, gboolean fraction)
{
  if (!dt) return NULL;
  GString *out = g_string_new(NULL);
  g_string_append_printf(out, "%04d", gst_date_time_get_year(dt));
  if (gst_date_time_has_month(dt)) g_string_append_printf(out, "-%02d", gst_date_time_get_month(dt));
  if (gst_date_time_has_day(dt)) g_string_append_printf(out, "-%02d", gst_date_time_get_day(dt));
  if (gst_date_time_has_time(dt)) {
    g_string_append_printf(out, "T%02d:%02d", gst_date_time_get_hour(dt), gst_date_time_get_minute(dt));
    if (gst_date_time_has_second(dt)) {
      g_string_append_printf(out, ":%02d", gst_date_time_get_second(dt));
      gint usecs = fraction ? gst_date_time_get_microsecond(dt) : 0;
      if (usecs) {
        gchar decimal[8];
        g_snprintf(decimal, sizeof decimal, ".%06d", usecs);
        size_t len = strlen(decimal);
        while (decimal[len - 1] == '0') decimal[--len] = 0;
        g_string_append(out, decimal);
      }
    }
    if (g_date_time_get_utc_offset(dt->date)) {
      g_autofree gchar *offset = g_date_time_format(dt->date, "%z");
      g_string_append(out, offset);
    } else {
      g_string_append_c(out, 'Z');
    }
  }
  return g_string_free(out, FALSE);
}

gchar *gst_date_time_to_iso8601_string(GstDateTime *dt)
{
  return date_format(dt, FALSE);
}

static void value_array_clear(gpointer p)
{
  g_value_unset(p);
}

static GArray *value_array_new(guint size)
{
  GArray *a = g_array_sized_new(FALSE, FALSE, sizeof(GValue), size);
  g_array_set_clear_func(a, value_array_clear);
  return a;
}

static GValue value_duplicate(const GValue *value)
{
  GValue copy = G_VALUE_INIT;
  g_value_init(&copy, G_VALUE_TYPE(value));
  g_value_copy(value, &copy);
  return copy;
}

static GArray *value_array_copy(const GArray *source)
{
  if (!source) return NULL;
  GArray *copy = value_array_new(source->len);
  for (guint i = 0; i < source->len; i++) {
    GValue value = value_duplicate(&g_array_index(source, GValue, i));
    g_array_append_val(copy, value);
  }
  return copy;
}

static void value_list_free(GValue *value)
{
  if (value->data[0].v_pointer && !(value->data[1].v_uint & G_VALUE_NOCOPY_CONTENTS)) {
    g_array_unref(value->data[0].v_pointer);
  }
}

static void value_list_init(GValue *value) { value->data[0].v_pointer = NULL; }

static void value_list_copy(const GValue *src, GValue *dst)
{
  dst->data[0].v_pointer = value_array_copy(src->data[0].v_pointer);
}

static gpointer value_list_peek(const GValue *value) { return value->data[0].v_pointer; }

static gchar *value_list_collect(GValue *value, guint count, GTypeCValue *args, guint flags)
{
  (void)count;
  const GArray *array = args[0].v_pointer;
  value->data[0].v_pointer = flags & G_VALUE_NOCOPY_CONTENTS ? args[0].v_pointer : value_array_copy(array);
  value->data[1].v_uint = flags & G_VALUE_NOCOPY_CONTENTS;
  return NULL;
}

static gchar *value_list_lcopy(const GValue *value, guint count, GTypeCValue *args, guint flags)
{
  (void)count;
  gpointer *dest = args[0].v_pointer;
  if (!dest) return g_strdup("value list destination is NULL");
  *dest = flags & G_VALUE_NOCOPY_CONTENTS ? value->data[0].v_pointer : value_array_copy(value->data[0].v_pointer);
  return NULL;
}

GType gst_value_list_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    static const GTypeValueTable value_table = {
      value_list_init, value_list_free, value_list_copy, value_list_peek,
      "p", value_list_collect, "p", value_list_lcopy
    };
    static const GTypeInfo info = {.value_table = &value_table};
    static const GTypeFundamentalInfo fundamental = {0};
    _gst_value_list_type = g_type_register_fundamental(g_type_fundamental_next(), "GstValueList", &info, &fundamental, 0);
    g_once_init_leave(&type, _gst_value_list_type);
  }
  return type;
}

GValue *gst_value_list_init(GValue *value, guint prealloc)
{
  g_value_init(value, gst_value_list_get_type());
  value->data[0].v_pointer = value_array_new(prealloc);
  return value;
}

static GArray *value_list_mutable(GValue *value)
{
  GArray *a = value->data[0].v_pointer;
  if (value->data[1].v_uint & G_VALUE_NOCOPY_CONTENTS) {
    a = value_array_copy(a);
    value->data[1].v_uint = 0;
  }
  if (!a) a = value_array_new(0);
  value->data[0].v_pointer = a;
  return a;
}

void gst_value_list_append_value(GValue *list, const GValue *value)
{
  g_return_if_fail(GST_VALUE_HOLDS_LIST(list) && G_IS_VALUE(value) && list != value);
  GValue copy = value_duplicate(value);
  GArray *a = value_list_mutable(list);
  g_array_append_val(a, copy);
}

void gst_value_list_prepend_value(GValue *list, const GValue *value)
{
  g_return_if_fail(GST_VALUE_HOLDS_LIST(list) && G_IS_VALUE(value) && list != value);
  GValue copy = value_duplicate(value);
  GArray *a = value_list_mutable(list);
  g_array_prepend_val(a, copy);
}

void gst_value_list_append_and_take_value(GValue *list, GValue *value)
{
  g_return_if_fail(GST_VALUE_HOLDS_LIST(list) && G_IS_VALUE(value) && list != value);
  GArray *a = value_list_mutable(list);
  g_array_append_val(a, *value);
  *value = (GValue)G_VALUE_INIT;
}

guint gst_value_list_get_size(const GValue *value)
{
  const GArray *a = GST_VALUE_HOLDS_LIST(value) ? value->data[0].v_pointer : NULL;
  return a ? a->len : 0;
}

const GValue *gst_value_list_get_value(const GValue *value, guint index)
{
  const GArray *a = GST_VALUE_HOLDS_LIST(value) ? value->data[0].v_pointer : NULL;
  return a && index < a->len ? &g_array_index(a, GValue, index) : NULL;
}

typedef struct {
  GQuark name;
  GValue value;
} StructureField;

struct _GstStructure {
  GType type;
  GQuark name;
  GArray *fields;
  gint *parent_refcount;
};

static void structure_field_clear(gpointer data)
{
  g_value_unset(&((StructureField *)data)->value);
}

GType gst_structure_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_structure_type = g_boxed_type_register_static("GstStructure", (GBoxedCopyFunc)gst_structure_copy,
                                                       (GBoxedFreeFunc)gst_structure_free);
    g_once_init_leave(&type, _gst_structure_type);
  }
  return type;
}

GstStructure *gst_structure_new_empty(const gchar *name)
{
  g_return_val_if_fail(name && g_ascii_isalpha(name[0]), NULL);
  GstStructure *s = g_new0(GstStructure, 1);
  s->type = gst_structure_get_type();
  s->name = g_quark_from_string(name);
  s->fields = g_array_new(FALSE, FALSE, sizeof(StructureField));
  g_array_set_clear_func(s->fields, structure_field_clear);
  return s;
}

static StructureField *structure_lookup(const GstStructure *s, GQuark key)
{
  for (guint i = 0; i < s->fields->len; i++) {
    StructureField *field = &g_array_index(s->fields, StructureField, i);
    if (field->name == key) return field;
  }
  return NULL;
}

static gboolean structure_mutable(const GstStructure *s)
{
  return !s->parent_refcount || g_atomic_int_get(s->parent_refcount) == 1;
}

static void structure_take_value(GstStructure *s, const gchar *name, GValue *value)
{
  GQuark key = g_quark_from_string(name);
  StructureField *field = structure_lookup(s, key);
  if (field) {
    g_value_unset(&field->value);
    field->value = *value;
  } else {
    StructureField new_field = {key, *value};
    g_array_append_val(s->fields, new_field);
  }
}

void gst_structure_set_value(GstStructure *s, const gchar *field, const GValue *value)
{
  g_return_if_fail(s && field && G_IS_VALUE(value) && structure_mutable(s));
  GValue copy = G_VALUE_INIT;
  g_value_init(&copy, G_VALUE_TYPE(value));
  g_value_copy(value, &copy);
  structure_take_value(s, field, &copy);
}

void gst_structure_set_valist(GstStructure *s, const gchar *field, va_list args)
{
  g_return_if_fail(s && structure_mutable(s));
  while (field) {
    GType type = va_arg(args, GType);
    GValue value = G_VALUE_INIT;
    gchar *error;
    G_VALUE_COLLECT_INIT(&value, type, args, 0, &error);
    if (error) {
      g_warning("%s", error);
      g_free(error);
      g_value_unset(&value);
      return;
    }
    structure_take_value(s, field, &value);
    field = va_arg(args, const gchar *);
  }
}

void gst_structure_set(GstStructure *s, const gchar *field, ...)
{
  va_list args;
  va_start(args, field);
  gst_structure_set_valist(s, field, args);
  va_end(args);
}

GstStructure *gst_structure_new_valist(const gchar *name, const gchar *field, va_list args)
{
  GstStructure *s = gst_structure_new_empty(name);
  if (s) gst_structure_set_valist(s, field, args);
  return s;
}

GstStructure *gst_structure_new(const gchar *name, const gchar *field, ...)
{
  va_list args;
  va_start(args, field);
  GstStructure *s = gst_structure_new_valist(name, field, args);
  va_end(args);
  return s;
}

GstStructure *gst_structure_copy(const GstStructure *s)
{
  g_return_val_if_fail(s, NULL);
  GstStructure *copy = gst_structure_new_empty(g_quark_to_string(s->name));
  for (guint i = 0; i < s->fields->len; i++) {
    const StructureField *field = &g_array_index(s->fields, StructureField, i);
    gst_structure_set_value(copy, g_quark_to_string(field->name), &field->value);
  }
  return copy;
}

void gst_structure_free(GstStructure *s)
{
  g_return_if_fail(s && !s->parent_refcount);
  g_array_free(s->fields, TRUE);
  g_free(s);
}

const gchar *gst_structure_get_name(const GstStructure *s)
{
  return s ? g_quark_to_string(s->name) : NULL;
}

gboolean gst_structure_has_name(const GstStructure *s, const gchar *name)
{
  return s && name && s->name == g_quark_try_string(name);
}

const GValue *gst_structure_get_value(const GstStructure *s, const gchar *name)
{
  const StructureField *field = s && name ? structure_lookup(s, g_quark_try_string(name)) : NULL;
  return field ? &field->value : NULL;
}

const gchar *gst_structure_get_string(const GstStructure *s, const gchar *name)
{
  const GValue *value = gst_structure_get_value(s, name);
  return G_VALUE_HOLDS_STRING(value) ? g_value_get_string(value) : NULL;
}

gint gst_structure_n_fields(const GstStructure *s)
{
  return s ? (gint)s->fields->len : 0;
}

const gchar *gst_structure_nth_field_name(const GstStructure *s, guint n)
{
  return s && n < s->fields->len ? g_quark_to_string(g_array_index(s->fields, StructureField, n).name) : NULL;
}

static gboolean value_string_char(guchar c)
{
  return g_ascii_isalnum(c) || (c && strchr("_-+./:", c));
}

static gchar *value_serialize_string(const gchar *text)
{
  if (!text) return g_strdup("NULL");
  if (*text && strcmp(text, "NULL")) {
    const gchar *p = text;
    while (value_string_char(*p)) p++;
    if (!*p) return g_strdup(text);
  }
  GString *out = g_string_new("\"");
  for (const guchar *p = (const guchar *)text; *p; p++) {
    if (*p < 32 || *p >= 127) {
      g_string_append_printf(out, "\\%03o", *p);
    } else {
      if (!value_string_char(*p)) g_string_append_c(out, '\\');
      g_string_append_c(out, (gchar)*p);
    }
  }
  g_string_append_c(out, '"');
  return g_string_free(out, FALSE);
}

static gchar *value_serialize_list(const GValue *value)
{
  GString *s = g_string_new("{ ");
  guint count = gst_value_list_get_size(value);
  for (guint i = 0; i < count; i++) {
    const GValue *item = gst_value_list_get_value(value, i);
    g_autofree gchar *str = gst_value_serialize(item);
    if (i) g_string_append(s, ", ");
    g_string_append(s, str ? str : "NULL");
  }
  g_string_append(s, " }");
  return g_string_free(s, FALSE);
}

static gchar *buffer_serialize(GstBuffer *);
static gchar *sample_serialize(GstSample *);

static gchar *value_serialize_flags(const GValue *value)
{
  guint remaining = g_value_get_flags(value);
  GFlagsClass *klass = g_type_class_ref(G_VALUE_TYPE(value));
  GString *out = g_string_new(NULL);
  do {
    const GFlagsValue *entry = g_flags_get_first_value(klass, remaining);
    if (!entry) {
      if (!remaining) g_string_append_c(out, '0');
      else g_string_append_printf(out, "%u", remaining);
      break;
    }
    g_string_append(out, entry->value_name);
    remaining &= ~entry->value;
    if (remaining) g_string_append_c(out, '+');
  } while (remaining);
  g_type_class_unref(klass);
  return g_string_free(out, FALSE);
}

gchar *gst_value_serialize(const GValue *value)
{
  g_return_val_if_fail(G_IS_VALUE(value), NULL);
  GType type = G_VALUE_TYPE(value);
  if (type == GST_TYPE_BUFFER) return buffer_serialize(g_value_get_boxed(value));
  if (type == GST_TYPE_SAMPLE) return sample_serialize(g_value_get_boxed(value));
  if (type == GST_TYPE_CAPS) {
    const GstCaps *caps = g_value_get_boxed(value);
    if (!caps) return value_serialize_string("NULL");
    g_autofree gchar *text = gst_caps_to_string(caps);
    return value_serialize_string(text);
  }
  if (type == GST_TYPE_LIST) return value_serialize_list(value);
  if (type == GST_TYPE_DATE_TIME) return date_format(g_value_get_boxed(value), TRUE);
  if (type == GST_TYPE_TAG_LIST) {
    g_autofree gchar *tags = gst_tag_list_to_string(g_value_get_boxed(value));
    return value_serialize_string(tags);
  }
  if (type == G_TYPE_DATE) {
    const GDate *date = g_value_get_boxed(value);
    return date && g_date_valid(date) ? g_strdup_printf("%04u-%02u-%02u", g_date_get_year(date),
                                                       g_date_get_month(date), g_date_get_day(date)) : g_strdup("NULL");
  }
  gchar decimal[G_ASCII_DTOSTR_BUF_SIZE];
  switch (G_TYPE_FUNDAMENTAL(G_VALUE_TYPE(value))) {
  case G_TYPE_STRING: return value_serialize_string(g_value_get_string(value));
  case G_TYPE_BOOLEAN: return g_strdup(g_value_get_boolean(value) ? "true" : "false");
  case G_TYPE_INT: return g_strdup_printf("%d", g_value_get_int(value));
  case G_TYPE_UINT: return g_strdup_printf("%u", g_value_get_uint(value));
  case G_TYPE_LONG: return g_strdup_printf("%ld", g_value_get_long(value));
  case G_TYPE_ULONG: return g_strdup_printf("%lu", g_value_get_ulong(value));
  case G_TYPE_INT64: return g_strdup_printf("%" G_GINT64_FORMAT, g_value_get_int64(value));
  case G_TYPE_UINT64: return g_strdup_printf("%" G_GUINT64_FORMAT, g_value_get_uint64(value));
  case G_TYPE_DOUBLE: return g_strdup(g_ascii_dtostr(decimal, sizeof decimal, g_value_get_double(value)));
  case G_TYPE_FLOAT: return g_strdup(g_ascii_dtostr(decimal, sizeof decimal, g_value_get_float(value)));
  case G_TYPE_OBJECT: {
    GstObject *object = g_value_get_object(value);
    if (!object || !G_TYPE_CHECK_INSTANCE_TYPE(object, GST_TYPE_OBJECT)) return NULL;
    g_autofree gchar *name = gst_object_get_name(object);
    g_autofree gchar *description = g_strdup_printf("(%s) %s", G_OBJECT_TYPE_NAME(object), name ? name : "");
    return value_serialize_string(description);
  }
  case G_TYPE_FLAGS: return value_serialize_flags(value);
  case G_TYPE_ENUM: {
    GEnumClass *klass = g_type_class_ref(G_VALUE_TYPE(value));
    gint n = g_value_get_enum(value);
    GEnumValue *entry = g_enum_get_value(klass, n);
    gchar *serialized = entry ? g_strdup(entry->value_nick) : g_strdup_printf("%d", n);
    g_type_class_unref(klass);
    return serialized;
  }
  default:
    return NULL;
  }
}

static const gchar *structure_type_name(GType type)
{
  if (type == GST_TYPE_BUFFER) return "buffer";
  if (type == GST_TYPE_SAMPLE) return "sample";
  if (type == GST_TYPE_CAPS) return "caps";
  if (type == GST_TYPE_TAG_LIST) return "taglist";
  if (type == GST_TYPE_DATE_TIME) return "datetime";
  if (type == G_TYPE_DATE) return "date";
  switch (type) {
  case G_TYPE_STRING: return "string";
  case G_TYPE_INT: return "int";
  case G_TYPE_UINT: return "uint";
  case G_TYPE_DOUBLE: return "double";
  case G_TYPE_FLOAT: return "float";
  case G_TYPE_BOOLEAN: return "boolean";
  default: return g_type_name(type);
  }
}

gchar *gst_structure_to_string(const GstStructure *s)
{
  g_return_val_if_fail(s, NULL);
  GString *out = g_string_new(gst_structure_get_name(s));
  for (guint i = 0; i < s->fields->len; i++) {
    const StructureField *field = &g_array_index(s->fields, StructureField, i);
    const GValue *value = &field->value;
    const GValue *first = GST_VALUE_HOLDS_LIST(value) ? gst_value_list_get_value(value, 0) : value;
    GType type = first ? G_VALUE_TYPE(first) : G_TYPE_STRING;
    g_autofree gchar *serialized = gst_value_serialize(value);
    const gchar *type_name = structure_type_name(type);
    g_string_append_printf(out, ", %s=(%s)%s", g_quark_to_string(field->name), type_name,
                           serialized ? serialized : "NULL");
  }
  g_string_append_c(out, ';');
  return g_string_free(out, FALSE);
}

G_LOCK_DEFINE_STATIC(mini_parents);

/* Owners hold references to their children and unlink them before dropping those references. */
static void mini_add_parent(GstMiniObject *child, GstMiniObject *parent)
{
  G_LOCK(mini_parents);
  if (!child->priv_pointer) child->priv_pointer = g_ptr_array_new();
  g_ptr_array_add(child->priv_pointer, parent);
  G_UNLOCK(mini_parents);
}

static void mini_remove_parent(GstMiniObject *child, GstMiniObject *parent)
{
  G_LOCK(mini_parents);
  GPtrArray *parents = child->priv_pointer;
  if (parents && g_ptr_array_remove_fast(parents, parent) && !parents->len) {
    child->priv_pointer = NULL;
    g_ptr_array_unref(parents);
  }
  G_UNLOCK(mini_parents);
}

static gboolean mini_writable_locked(const GstMiniObject *object)
{
  if (g_atomic_int_get(&object->refcount) != 1) return FALSE;
  const GPtrArray *parents = object->priv_pointer;
  if (parents && parents->len > 1) return FALSE;
  if (parents && parents->len == 1) return mini_writable_locked(g_ptr_array_index(parents, 0));
  return TRUE;
}

typedef struct {
  GstMemory memory;
  guint8 *data;
  gpointer owner;
  GDestroyNotify destroy;
  GRWLock mapped;
} Memory;

typedef struct {
  GstBuffer buffer;
  GstMemory *memory;
} Buffer;

GType gst_memory_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_memory_type = g_boxed_type_register_static("GstMemory", (GBoxedCopyFunc)gst_memory_ref,
                                                   (GBoxedFreeFunc)gst_memory_unref);
    g_once_init_leave(&type, _gst_memory_type);
  }
  return type;
}

GstMemory *gst_memory_ref(GstMemory *mem)
{
  return (GstMemory *)gst_mini_object_ref(GST_MINI_OBJECT(mem));
}

void gst_memory_unref(GstMemory *mem)
{
  gst_mini_object_unref(GST_MINI_OBJECT(mem));
}

static void memory_free(GstMiniObject *object)
{
  Memory *mem = (Memory *)object;
  if (mem->destroy) mem->destroy(mem->owner);
  g_rw_lock_clear(&mem->mapped);
  g_free(mem);
}

static GstMemory *memory_wrap(GstMemoryFlags flags, gpointer data, gsize maxsize, gsize offset, gsize size,
                              gsize align, gpointer owner, GDestroyNotify destroy)
{
  Memory *mem = g_new0(Memory, 1);
  mem->memory.mini_object = (GstMiniObject){
    .type = gst_memory_get_type(), .refcount = 1, .flags = flags | 1u, .free = memory_free
  };
  mem->memory.maxsize = maxsize;
  mem->memory.align = align;
  mem->memory.offset = offset;
  mem->memory.size = size;
  mem->data = data;
  mem->owner = owner;
  mem->destroy = destroy;
  g_rw_lock_init(&mem->mapped);
  return &mem->memory;
}

gsize gst_memory_get_sizes(GstMemory *mem, gsize *offset, gsize *maxsize)
{
  g_return_val_if_fail(mem, 0);
  if (offset) *offset = mem->offset;
  if (maxsize) *maxsize = mem->maxsize;
  return mem->size;
}

gboolean gst_memory_map(GstMemory *mem, GstMapInfo *map, GstMapFlags flags)
{
  g_return_val_if_fail(mem && map && flags & GST_MAP_READWRITE, FALSE);
  *map = (GstMapInfo)GST_MAP_INFO_INIT;
  if (mem->mini_object.flags & GST_MEMORY_FLAG_NOT_MAPPABLE) return FALSE;
  Memory *storage = (Memory *)mem;
  gboolean write = flags & GST_MAP_WRITE;
  if (write && ((mem->mini_object.flags & GST_MEMORY_FLAG_READONLY) ||
                !gst_mini_object_is_writable(GST_MINI_OBJECT(mem)))) return FALSE;
  if (!(write ? g_rw_lock_writer_trylock(&storage->mapped) : g_rw_lock_reader_trylock(&storage->mapped))) return FALSE;
  map->memory = gst_memory_ref(mem);
  map->data = storage->data ? storage->data + mem->offset : NULL;
  map->size = mem->size;
  map->maxsize = mem->maxsize - mem->offset;
  map->flags = flags;
  return TRUE;
}

void gst_memory_unmap(GstMemory *mem, GstMapInfo *map)
{
  g_return_if_fail(mem && map && map->memory == mem);
  Memory *storage = (Memory *)mem;
  if (map->flags & GST_MAP_WRITE) g_rw_lock_writer_unlock(&storage->mapped);
  else g_rw_lock_reader_unlock(&storage->mapped);
  *map = (GstMapInfo)GST_MAP_INFO_INIT;
  gst_memory_unref(mem);
}

static GstMemory *memory_allocate(GstMemoryFlags flags, gsize maxsize, gsize offset, gsize size, gsize align)
{
  align |= gst_memory_alignment;
  if (align == G_MAXSIZE || (align & (align + 1)) || maxsize > G_MAXSIZE - align ||
      flags & (GST_MEMORY_FLAG_PHYSICALLY_CONTIGUOUS | GST_MEMORY_FLAG_NOT_MAPPABLE)) return NULL;
  gsize capacity = maxsize + align;
  guint8 *allocation = g_try_malloc0(MAX((gsize)1, capacity));
  if (!allocation) return NULL;
  gsize shift = ((align + 1) - ((guintptr)allocation & align)) & align;
  return memory_wrap(flags, allocation + shift, capacity - shift, offset, size, align, allocation, g_free);
}

static GstMemory *memory_copy_data(GstMemory *mem)
{
  GstMapInfo src;
  if (!gst_memory_map(mem, &src, GST_MAP_READ)) return NULL;
  GstMemory *copy = memory_allocate(0, mem->maxsize, mem->offset, mem->size, mem->align);
  if (copy && src.size) memcpy(((Memory *)copy)->data + copy->offset, src.data, src.size);
  gst_memory_unmap(mem, &src);
  return copy;
}

void gst_allocation_params_init(GstAllocationParams *params)
{
  g_return_if_fail(params);
  memset(params, 0, sizeof(*params));
}

GType gst_buffer_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_buffer_type = g_boxed_type_register_static("GstBuffer", (GBoxedCopyFunc)gst_buffer_ref,
                                                   (GBoxedFreeFunc)gst_buffer_unref);
    g_once_init_leave(&type, _gst_buffer_type);
  }
  return type;
}

GstBuffer *gst_buffer_ref(GstBuffer *buffer)
{
  return (GstBuffer *)gst_mini_object_ref(GST_MINI_OBJECT(buffer));
}

void gst_buffer_unref(GstBuffer *buffer)
{
  gst_mini_object_unref(GST_MINI_OBJECT(buffer));
}

static void buffer_free(GstMiniObject *object)
{
  Buffer *buffer = (Buffer *)object;
  if (buffer->memory) {
    mini_remove_parent(GST_MINI_OBJECT(buffer->memory), &buffer->buffer.mini_object);
    gst_memory_unref(buffer->memory);
  }
  g_free(buffer);
}

static GstMiniObject *buffer_copy_object(const GstMiniObject *object)
{
  return GST_MINI_OBJECT(gst_buffer_copy((const GstBuffer *)object));
}

static GstBuffer *buffer_take_memory(GstMemory *mem)
{
  Buffer *buffer = g_new0(Buffer, 1);
  buffer->buffer.mini_object = (GstMiniObject){
    .type = gst_buffer_get_type(), .refcount = 1, .copy = buffer_copy_object, .free = buffer_free
  };
  buffer->buffer.pts = buffer->buffer.dts = buffer->buffer.duration = GST_CLOCK_TIME_NONE;
  buffer->buffer.offset = buffer->buffer.offset_end = GST_BUFFER_OFFSET_NONE;
  buffer->memory = mem;
  if (mem) mini_add_parent(GST_MINI_OBJECT(mem), &buffer->buffer.mini_object);
  return &buffer->buffer;
}

GstBuffer *gst_buffer_new(void)
{
  return buffer_take_memory(NULL);
}

GstBuffer *gst_buffer_new_allocate(GstAllocator *allocator, gsize size, GstAllocationParams *params)
{
  if (allocator) return NULL;
  if (!size) return gst_buffer_new();
  const GstAllocationParams defaults = {0};
  const GstAllocationParams *options = params ? params : &defaults;
  if (options->prefix > G_MAXSIZE - size || options->padding > G_MAXSIZE - size - options->prefix) return NULL;
  GstMemory *mem = memory_allocate(options->flags, options->prefix + size + options->padding,
                                   options->prefix, size, options->align);
  return mem ? buffer_take_memory(mem) : NULL;
}

GstBuffer *gst_buffer_new_wrapped_full(GstMemoryFlags flags, gpointer data, gsize maxsize, gsize offset,
                                       gsize size, gpointer user, GDestroyNotify destroy)
{
  g_return_val_if_fail((data || !maxsize) && offset <= maxsize && size <= maxsize - offset, NULL);
  return buffer_take_memory(memory_wrap(flags, data, maxsize, offset, size, 0, user, destroy));
}

GstBuffer *gst_buffer_new_wrapped(gpointer data, gsize size)
{
  return gst_buffer_new_wrapped_full(0, data, size, 0, size, data, g_free);
}

GstBuffer *gst_buffer_new_wrapped_bytes(GBytes *bytes)
{
  g_return_val_if_fail(bytes, NULL);
  gsize size;
  gconstpointer data = g_bytes_get_data(bytes, &size);
  return gst_buffer_new_wrapped_full(GST_MEMORY_FLAG_READONLY, (gpointer)data, size, 0, size,
                                     g_bytes_ref(bytes), (GDestroyNotify)g_bytes_unref);
}

GstBuffer *gst_buffer_new_memdup(gconstpointer data, gsize size)
{
  g_return_val_if_fail(data || !size, NULL);
  if (!size) return gst_buffer_new();
  gpointer copy = g_try_malloc(size);
  if (!copy) return NULL;
  memcpy(copy, data, size);
  return gst_buffer_new_wrapped(copy, size);
}

static GstBuffer *buffer_copy(const GstBuffer *buffer, gboolean deep)
{
  const Buffer *src = (const Buffer *)buffer;
  GstMemory *mem = src->memory;
  if (mem) {
    mem = deep || (mem->mini_object.flags & GST_MEMORY_FLAG_NO_SHARE) ? memory_copy_data(mem) : gst_memory_ref(mem);
    if (!mem) return NULL;
  }
  GstBuffer *copy = buffer_take_memory(mem);
  copy->mini_object.flags = buffer->mini_object.flags;
  copy->pts = buffer->pts;
  copy->dts = buffer->dts;
  copy->duration = buffer->duration;
  copy->offset = buffer->offset;
  copy->offset_end = buffer->offset_end;
  return copy;
}

GstBuffer *gst_buffer_copy(const GstBuffer *buffer)
{
  return buffer ? buffer_copy(buffer, FALSE) : NULL;
}

GstBuffer *gst_buffer_copy_deep(const GstBuffer *buffer)
{
  return buffer ? buffer_copy(buffer, TRUE) : NULL;
}

gsize gst_buffer_get_sizes(GstBuffer *buffer, gsize *offset, gsize *maxsize)
{
  GstMemory *mem = buffer ? ((Buffer *)buffer)->memory : NULL;
  if (mem) return gst_memory_get_sizes(mem, offset, maxsize);
  if (offset) *offset = 0;
  if (maxsize) *maxsize = 0;
  return 0;
}

gsize gst_buffer_get_size(GstBuffer *buffer) { return gst_buffer_get_sizes(buffer, NULL, NULL); }
guint gst_buffer_n_memory(GstBuffer *buffer) { return buffer && ((Buffer *)buffer)->memory; }

GstMemory *gst_buffer_peek_memory(GstBuffer *buffer, guint index)
{
  return !index && buffer ? ((Buffer *)buffer)->memory : NULL;
}

GstMemory *gst_buffer_get_memory(GstBuffer *buffer, guint index)
{
  GstMemory *mem = gst_buffer_peek_memory(buffer, index);
  return mem ? gst_memory_ref(mem) : NULL;
}

gboolean gst_buffer_map(GstBuffer *buffer, GstMapInfo *map, GstMapFlags flags)
{
  g_return_val_if_fail(buffer && map && flags & GST_MAP_READWRITE, FALSE);
  *map = (GstMapInfo)GST_MAP_INFO_INIT;
  Buffer *storage = (Buffer *)buffer;
  GstMemory *mem = storage->memory;
  if (flags & GST_MAP_WRITE) {
    if (!gst_mini_object_is_writable(GST_MINI_OBJECT(buffer))) return FALSE;
    if (mem && (!gst_mini_object_is_writable(GST_MINI_OBJECT(mem)) ||
                mem->mini_object.flags & GST_MEMORY_FLAG_READONLY)) {
      GstMemory *copy = memory_copy_data(mem);
      if (!copy) return FALSE;
      mini_add_parent(GST_MINI_OBJECT(copy), &buffer->mini_object);
      mini_remove_parent(GST_MINI_OBJECT(mem), &buffer->mini_object);
      storage->memory = copy;
      gst_memory_unref(mem);
      mem = copy;
    }
  }
  return !mem || gst_memory_map(mem, map, flags);
}

void gst_buffer_unmap(GstBuffer *buffer, GstMapInfo *map)
{
  g_return_if_fail(buffer && map);
  if (map->memory) gst_memory_unmap(map->memory, map);
}

gsize gst_buffer_fill(GstBuffer *buffer, gsize offset, gconstpointer data, gsize size)
{
  if (!size || !data) return 0;
  GstMapInfo map;
  if (!gst_buffer_map(buffer, &map, GST_MAP_WRITE)) return 0;
  size = offset < map.size ? MIN(size, map.size - offset) : 0;
  if (size) memmove(map.data + offset, data, size);
  gst_buffer_unmap(buffer, &map);
  return size;
}

gsize gst_buffer_extract(GstBuffer *buffer, gsize offset, gpointer data, gsize size)
{
  if (!size || !data) return 0;
  GstMapInfo map;
  if (!gst_buffer_map(buffer, &map, GST_MAP_READ)) return 0;
  size = offset < map.size ? MIN(size, map.size - offset) : 0;
  if (size) memmove(data, map.data + offset, size);
  gst_buffer_unmap(buffer, &map);
  return size;
}

gint gst_buffer_memcmp(GstBuffer *buffer, gsize offset, gconstpointer data, gsize size)
{
  GstMapInfo map;
  if ((size && !data) || !gst_buffer_map(buffer, &map, GST_MAP_READ)) return -1;
  gint result = -1;
  if (offset <= map.size && size <= map.size - offset) result = size ? memcmp(map.data + offset, data, size) : 0;
  gst_buffer_unmap(buffer, &map);
  return result;
}

typedef struct {
  GstCaps caps;
  GPtrArray *structures;
} Caps;

enum { CAPS_FLAG_ANY = 1u << 4 };

GType gst_caps_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_caps_type = g_boxed_type_register_static("GstCaps", (GBoxedCopyFunc)gst_caps_ref,
                                                  (GBoxedFreeFunc)gst_caps_unref);
    g_once_init_leave(&type, _gst_caps_type);
  }
  return type;
}

GstCaps *gst_caps_ref(GstCaps *caps) { return (GstCaps *)gst_mini_object_ref(GST_MINI_OBJECT(caps)); }
void gst_caps_unref(GstCaps *caps) { gst_mini_object_unref(GST_MINI_OBJECT(caps)); }

static void free_parented_structure(gpointer data)
{
  GstStructure *s = data;
  if (!s) return;
  s->parent_refcount = NULL;
  gst_structure_free(s);
}

static void caps_free(GstMiniObject *object)
{
  Caps *caps = (Caps *)object;
  g_ptr_array_unref(caps->structures);
  g_free(caps);
}

static GstMiniObject *caps_copy_object(const GstMiniObject *object)
{
  return GST_MINI_OBJECT(gst_caps_copy((const GstCaps *)object));
}

GstCaps *gst_caps_new_empty(void)
{
  Caps *caps = g_new0(Caps, 1);
  caps->caps.mini_object = (GstMiniObject){
    .type = gst_caps_get_type(), .refcount = 1, .copy = caps_copy_object, .free = caps_free
  };
  caps->structures = g_ptr_array_new_with_free_func(free_parented_structure);
  return &caps->caps;
}

GstCaps *gst_caps_new_any(void)
{
  GstCaps *caps = gst_caps_new_empty();
  caps->mini_object.flags |= CAPS_FLAG_ANY;
  return caps;
}

gboolean gst_caps_is_any(const GstCaps *caps)
{
  return caps && (caps->mini_object.flags & CAPS_FLAG_ANY);
}

guint gst_caps_get_size(const GstCaps *caps)
{
  return caps ? ((const Caps *)caps)->structures->len : 0;
}

gboolean gst_caps_is_empty(const GstCaps *caps)
{
  return caps && !gst_caps_is_any(caps) && !gst_caps_get_size(caps);
}

GstStructure *gst_caps_get_structure(const GstCaps *caps, guint index)
{
  return index < gst_caps_get_size(caps) ? g_ptr_array_index(((const Caps *)caps)->structures, index) : NULL;
}

void gst_caps_append_structure(GstCaps *caps, GstStructure *s)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(caps)));
  if (!s) return;
  g_return_if_fail(!s->parent_refcount);
  if (gst_caps_is_any(caps)) {
    gst_structure_free(s);
    return;
  }
  s->parent_refcount = &caps->mini_object.refcount;
  g_ptr_array_add(((Caps *)caps)->structures, s);
}

GstCaps *gst_caps_new_empty_simple(const gchar *type)
{
  GstStructure *s = gst_structure_new_empty(type);
  if (!s) return NULL;
  GstCaps *caps = gst_caps_new_empty();
  gst_caps_append_structure(caps, s);
  return caps;
}

GstCaps *gst_caps_new_simple(const gchar *type, const gchar *field, ...)
{
  va_list args;
  va_start(args, field);
  GstStructure *s = gst_structure_new_valist(type, field, args);
  va_end(args);
  if (!s) return NULL;
  GstCaps *caps = gst_caps_new_empty();
  gst_caps_append_structure(caps, s);
  return caps;
}

GstCaps *gst_caps_new_full_valist(GstStructure *s, va_list args)
{
  GstCaps *caps = gst_caps_new_empty();
  for (; s; s = va_arg(args, GstStructure *)) gst_caps_append_structure(caps, s);
  return caps;
}

GstCaps *gst_caps_new_full(GstStructure *s, ...)
{
  va_list args;
  va_start(args, s);
  GstCaps *caps = gst_caps_new_full_valist(s, args);
  va_end(args);
  return caps;
}

GstCaps *gst_caps_copy(const GstCaps *caps)
{
  if (!caps) return NULL;
  GstCaps *copy = gst_caps_new_empty();
  copy->mini_object.flags = caps->mini_object.flags;
  for (guint i = 0; i < gst_caps_get_size(caps); i++) {
    gst_caps_append_structure(copy, gst_structure_copy(gst_caps_get_structure(caps, i)));
  }
  return copy;
}

void gst_caps_append(GstCaps *into, GstCaps *from)
{
  g_return_if_fail(into && from && into != from && gst_mini_object_is_writable(GST_MINI_OBJECT(into)));
  if (gst_caps_is_any(from)) {
    g_ptr_array_set_size(((Caps *)into)->structures, 0);
    into->mini_object.flags |= CAPS_FLAG_ANY;
  } else if (!gst_caps_is_any(into)) {
    for (guint i = 0; i < gst_caps_get_size(from); i++) {
      gst_caps_append_structure(into, gst_structure_copy(gst_caps_get_structure(from, i)));
    }
  }
  gst_caps_unref(from);
}

gchar *gst_caps_to_string(const GstCaps *caps)
{
  if (!caps) return g_strdup("NULL");
  if (gst_caps_is_any(caps)) return g_strdup("ANY");
  if (gst_caps_is_empty(caps)) return g_strdup("EMPTY");
  GString *text = g_string_new(NULL);
  for (guint i = 0; i < gst_caps_get_size(caps); i++) {
    g_autofree gchar *s = gst_structure_to_string(gst_caps_get_structure(caps, i));
    gsize n = strlen(s);
    if (i) g_string_append(text, "; ");
    g_string_append_len(text, s, n && s[n - 1] == ';' ? n - 1 : n);
  }
  return g_string_free(text, FALSE);
}

GType gst_format_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    static const GEnumValue values[] = {
      {GST_FORMAT_UNDEFINED, "GST_FORMAT_UNDEFINED", "undefined"},
      {GST_FORMAT_DEFAULT, "GST_FORMAT_DEFAULT", "default"},
      {GST_FORMAT_BYTES, "GST_FORMAT_BYTES", "bytes"},
      {GST_FORMAT_TIME, "GST_FORMAT_TIME", "time"},
      {GST_FORMAT_BUFFERS, "GST_FORMAT_BUFFERS", "buffers"},
      {GST_FORMAT_PERCENT, "GST_FORMAT_PERCENT", "percent"},
      {0, NULL, NULL}
    };
    g_once_init_leave(&type, g_enum_register_static("GstFormat", values));
  }
  return type;
}

GType gst_segment_flags_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    static const GFlagsValue values[] = {
      {GST_SEGMENT_FLAG_NONE, "GST_SEGMENT_FLAG_NONE", "none"},
      {GST_SEGMENT_FLAG_RESET, "GST_SEGMENT_FLAG_RESET", "reset"},
      {GST_SEGMENT_FLAG_TRICKMODE, "GST_SEGMENT_FLAG_TRICKMODE", "trickmode"},
      {GST_SEGMENT_FLAG_SEGMENT, "GST_SEGMENT_FLAG_SEGMENT", "segment"},
      {GST_SEGMENT_FLAG_TRICKMODE_KEY_UNITS, "GST_SEGMENT_FLAG_TRICKMODE_KEY_UNITS", "trickmode-key-units"},
      {GST_SEGMENT_FLAG_TRICKMODE_NO_AUDIO, "GST_SEGMENT_FLAG_TRICKMODE_NO_AUDIO", "trickmode-no-audio"},
      {GST_SEGMENT_FLAG_TRICKMODE_FORWARD_PREDICTED, "GST_SEGMENT_FLAG_TRICKMODE_FORWARD_PREDICTED", "trickmode-forward-predicted"},
      {0, NULL, NULL}
    };
    g_once_init_leave(&type, g_flags_register_static("GstSegmentFlags", values));
  }
  return type;
}

GType gst_segment_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    GType boxed = g_boxed_type_register_static("GstSegment", (GBoxedCopyFunc)gst_segment_copy,
                                              (GBoxedFreeFunc)gst_segment_free);
    g_once_init_leave(&type, boxed);
  }
  return type;
}

void gst_segment_init(GstSegment *segment, GstFormat format)
{
  g_return_if_fail(segment);
  *segment = (GstSegment){.rate = 1.0, .applied_rate = 1.0, .format = format,
                          .stop = GST_CLOCK_TIME_NONE, .duration = GST_CLOCK_TIME_NONE};
}

GstSegment *gst_segment_new(void)
{
  GstSegment *segment = g_new(GstSegment, 1);
  gst_segment_init(segment, GST_FORMAT_UNDEFINED);
  return segment;
}

GstSegment *gst_segment_copy(const GstSegment *segment)
{
  return segment ? g_memdup2(segment, sizeof(*segment)) : NULL;
}

void gst_segment_copy_into(const GstSegment *src, GstSegment *dest)
{
  g_return_if_fail(src && dest);
  *dest = *src;
}

void gst_segment_free(GstSegment *segment)
{
  g_free(segment);
}

struct _GstSample {
  GstMiniObject mini_object;
  GstBuffer *buffer;
  GstCaps *caps;
  GstSegment segment;
  GstStructure *info;
};

GType gst_sample_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_sample_type = g_boxed_type_register_static("GstSample", (GBoxedCopyFunc)gst_sample_ref,
                                                    (GBoxedFreeFunc)gst_sample_unref);
    g_once_init_leave(&type, _gst_sample_type);
  }
  return type;
}

GstSample *gst_sample_ref(GstSample *sample) { return (GstSample *)gst_mini_object_ref(GST_MINI_OBJECT(sample)); }
void gst_sample_unref(GstSample *sample) { gst_mini_object_unref(GST_MINI_OBJECT(sample)); }

static void sample_free(GstMiniObject *object)
{
  GstSample *sample = (GstSample *)object;
  if (sample->buffer) {
    mini_remove_parent(GST_MINI_OBJECT(sample->buffer), &sample->mini_object);
    gst_buffer_unref(sample->buffer);
  }
  if (sample->caps) {
    mini_remove_parent(GST_MINI_OBJECT(sample->caps), &sample->mini_object);
    gst_caps_unref(sample->caps);
  }
  free_parented_structure(sample->info);
  g_free(sample);
}

static GstMiniObject *sample_copy_object(const GstMiniObject *object)
{
  return GST_MINI_OBJECT(gst_sample_copy((const GstSample *)object));
}

GstSample *gst_sample_new(GstBuffer *buffer, GstCaps *caps, const GstSegment *segment, GstStructure *info)
{
  g_return_val_if_fail(!info || !info->parent_refcount, NULL);
  GstSample *sample = g_new0(GstSample, 1);
  sample->mini_object = (GstMiniObject){
    .type = gst_sample_get_type(), .refcount = 1, .copy = sample_copy_object, .free = sample_free
  };
  gst_sample_set_buffer(sample, buffer);
  gst_sample_set_caps(sample, caps);
  gst_sample_set_segment(sample, segment);
  gst_sample_set_info(sample, info);
  return sample;
}

GstSample *gst_sample_copy(const GstSample *sample)
{
  if (!sample) return NULL;
  GstStructure *info = sample->info ? gst_structure_copy(sample->info) : NULL;
  return gst_sample_new(sample->buffer, sample->caps, &sample->segment, info);
}

GstBuffer *gst_sample_get_buffer(GstSample *sample) { return sample ? sample->buffer : NULL; }
GstCaps *gst_sample_get_caps(GstSample *sample) { return sample ? sample->caps : NULL; }
GstSegment *gst_sample_get_segment(GstSample *sample) { return sample ? &sample->segment : NULL; }
const GstStructure *gst_sample_get_info(GstSample *sample) { return sample ? sample->info : NULL; }

void gst_sample_set_buffer(GstSample *sample, GstBuffer *buffer)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(sample)));
  if (sample->buffer == buffer) return;
  if (buffer) {
    gst_buffer_ref(buffer);
    mini_add_parent(GST_MINI_OBJECT(buffer), &sample->mini_object);
  }
  if (sample->buffer) {
    mini_remove_parent(GST_MINI_OBJECT(sample->buffer), &sample->mini_object);
    gst_buffer_unref(sample->buffer);
  }
  sample->buffer = buffer;
}

void gst_sample_set_caps(GstSample *sample, GstCaps *caps)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(sample)));
  if (sample->caps == caps) return;
  if (caps) {
    gst_caps_ref(caps);
    mini_add_parent(GST_MINI_OBJECT(caps), &sample->mini_object);
  }
  if (sample->caps) {
    mini_remove_parent(GST_MINI_OBJECT(sample->caps), &sample->mini_object);
    gst_caps_unref(sample->caps);
  }
  sample->caps = caps;
}

void gst_sample_set_segment(GstSample *sample, const GstSegment *segment)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(sample)));
  if (segment) sample->segment = *segment;
  else gst_segment_init(&sample->segment, GST_FORMAT_TIME);
}

gboolean gst_sample_set_info(GstSample *sample, GstStructure *info)
{
  g_return_val_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(sample)), FALSE);
  if (sample->info == info) return TRUE;
  g_return_val_if_fail(!info || !info->parent_refcount, FALSE);
  free_parented_structure(sample->info);
  sample->info = info;
  if (info) info->parent_refcount = &sample->mini_object.refcount;
  return TRUE;
}

static gchar *buffer_serialize(GstBuffer *buffer)
{
  if (!buffer) return NULL;
  GstMapInfo map;
  if (!gst_buffer_map(buffer, &map, GST_MAP_READ)) return NULL;
  gchar *hex = NULL;
  if (map.size <= (G_MAXSIZE - 1) / 2) {
    hex = g_try_malloc(map.size * 2 + 1);
    if (hex) {
      static const gchar digits[] = "0123456789abcdef";
      for (gsize i = 0; i < map.size; i++) {
        hex[2 * i] = digits[map.data[i] >> 4];
        hex[2 * i + 1] = digits[map.data[i] & 15];
      }
      hex[2 * map.size] = 0;
    }
  }
  gst_buffer_unmap(buffer, &map);
  return hex;
}

static gchar *segment_serialize(const GstSegment *seg)
{
  g_autoptr(GstStructure) fields = gst_structure_new("segment",
    "flags", gst_segment_flags_get_type(), seg->flags, "rate", G_TYPE_DOUBLE, seg->rate,
    "applied-rate", G_TYPE_DOUBLE, seg->applied_rate, "format", gst_format_get_type(), seg->format,
    "base", G_TYPE_UINT64, seg->base, "offset", G_TYPE_UINT64, seg->offset, "start", G_TYPE_UINT64, seg->start,
    "stop", G_TYPE_UINT64, seg->stop, "time", G_TYPE_UINT64, seg->time, "position", G_TYPE_UINT64, seg->position,
    "duration", G_TYPE_UINT64, seg->duration, NULL);
  return gst_structure_to_string(fields);
}

static gchar *sample_encode_field(const gchar *text)
{
  if (!text) return g_strdup("None");
  gchar *encoded = g_base64_encode((const guchar *)text, strlen(text) + 1);
  for (gchar *p = encoded; *p; p++) {
    if (*p == '=') *p = '_';
  }
  return encoded;
}

static gchar *sample_serialize(GstSample *sample)
{
  if (!sample) return g_strdup("None:None:None:None");
  g_autofree gchar *buffer = buffer_serialize(sample->buffer);
  if (sample->buffer && !buffer) return NULL;
  g_autofree gchar *caps_text = sample->caps ? gst_caps_to_string(sample->caps) : NULL;
  g_autofree gchar *segment_text = segment_serialize(&sample->segment);
  g_autofree gchar *info_text = sample->info ? gst_structure_to_string(sample->info) : NULL;
  g_autofree gchar *caps = sample_encode_field(caps_text);
  g_autofree gchar *segment = sample_encode_field(segment_text);
  g_autofree gchar *info = sample_encode_field(info_text);
  return g_strjoin(":", buffer ? buffer : "None", caps, segment, info, NULL);
}

typedef struct {
  GstTagList list;
  GstStructure *tags;
  GstTagScope scope;
} TagList;

typedef struct {
  GType type;
  GstTagFlag flag;
  const gchar *nick;
  GstTagMergeFunc merge;
} TagInfo;

static GHashTable *tag_registry;
G_LOCK_DEFINE_STATIC(tag_registry);

static void tag_registry_init(void)
{
  static gsize ready;
  if (g_once_init_enter(&ready)) {
    tag_registry = g_hash_table_new(g_direct_hash, g_direct_equal);
    gst_sample_get_type();
    gst_date_time_get_type();
    gst_value_list_get_type();
#define TAG(name, type, nick, flag, merge) do { \
    TagInfo *info = g_new(TagInfo, 1); \
    *info = (TagInfo){type, flag, nick, merge}; \
    g_hash_table_insert(tag_registry, GUINT_TO_POINTER(g_quark_from_static_string(name)), info); \
  } while (0)
  /* Core scalar and date tags from the GStreamer 1.28 registry. */
  TAG("title", G_TYPE_STRING, "title", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("title-sortname", G_TYPE_STRING, "title sortname", GST_TAG_FLAG_META, NULL);
  TAG("artist", G_TYPE_STRING, "artist", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("artist-sortname", G_TYPE_STRING, "artist sortname", GST_TAG_FLAG_META, NULL);
  TAG("album", G_TYPE_STRING, "album", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("album-sortname", G_TYPE_STRING, "album sortname", GST_TAG_FLAG_META, NULL);
  TAG("album-artist", G_TYPE_STRING, "album artist", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("album-artist-sortname", G_TYPE_STRING, "album artist sortname", GST_TAG_FLAG_META, NULL);
  TAG("composer", G_TYPE_STRING, "composer", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("conductor", G_TYPE_STRING, "conductor", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("date", G_TYPE_DATE, "date", GST_TAG_FLAG_META, NULL);
  TAG("datetime", GST_TYPE_DATE_TIME, "datetime", GST_TAG_FLAG_META, NULL);
  TAG("genre", G_TYPE_STRING, "genre", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("comment", G_TYPE_STRING, "comment", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("extended-comment", G_TYPE_STRING, "extended comment", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("track-number", G_TYPE_UINT, "track number", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("track-count", G_TYPE_UINT, "track count", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("album-disc-number", G_TYPE_UINT, "disc number", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("album-disc-count", G_TYPE_UINT, "disc count", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("location", G_TYPE_STRING, "location", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("homepage", G_TYPE_STRING, "homepage", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("description", G_TYPE_STRING, "description", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("version", G_TYPE_STRING, "version", GST_TAG_FLAG_META, NULL);
  TAG("isrc", G_TYPE_STRING, "ISRC", GST_TAG_FLAG_META, NULL);
  TAG("organization", G_TYPE_STRING, "organization", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("copyright", G_TYPE_STRING, "copyright", GST_TAG_FLAG_META, NULL);
  TAG("copyright-uri", G_TYPE_STRING, "copyright uri", GST_TAG_FLAG_META, NULL);
  TAG("encoded-by", G_TYPE_STRING, "encoded by", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("contact", G_TYPE_STRING, "contact", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("license", G_TYPE_STRING, "license", GST_TAG_FLAG_META, NULL);
  TAG("license-uri", G_TYPE_STRING, "license uri", GST_TAG_FLAG_META, NULL);
  TAG("performer", G_TYPE_STRING, "performer", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("duration", G_TYPE_UINT64, "duration", GST_TAG_FLAG_DECODED, NULL);
  TAG("codec", G_TYPE_STRING, "codec", GST_TAG_FLAG_ENCODED, gst_tag_merge_strings_with_comma);
  TAG("video-codec", G_TYPE_STRING, "video codec", GST_TAG_FLAG_ENCODED, NULL);
  TAG("audio-codec", G_TYPE_STRING, "audio codec", GST_TAG_FLAG_ENCODED, NULL);
  TAG("subtitle-codec", G_TYPE_STRING, "subtitle codec", GST_TAG_FLAG_ENCODED, NULL);
  TAG("container-format", G_TYPE_STRING, "container format", GST_TAG_FLAG_ENCODED, NULL);
  TAG("bitrate", G_TYPE_UINT, "bitrate", GST_TAG_FLAG_ENCODED, NULL);
  TAG("nominal-bitrate", G_TYPE_UINT, "nominal bitrate", GST_TAG_FLAG_ENCODED, NULL);
  TAG("minimum-bitrate", G_TYPE_UINT, "minimum bitrate", GST_TAG_FLAG_ENCODED, NULL);
  TAG("maximum-bitrate", G_TYPE_UINT, "maximum bitrate", GST_TAG_FLAG_ENCODED, NULL);
  TAG("serial", G_TYPE_UINT, "serial", GST_TAG_FLAG_ENCODED, NULL);
  TAG("encoder", G_TYPE_STRING, "encoder", GST_TAG_FLAG_ENCODED, NULL);
  TAG("encoder-version", G_TYPE_UINT, "encoder version", GST_TAG_FLAG_ENCODED, NULL);
  TAG("replaygain-track-gain", G_TYPE_DOUBLE, "replaygain track gain", GST_TAG_FLAG_META, NULL);
  TAG("r128-track-gain", G_TYPE_DOUBLE, "r128 track gain", GST_TAG_FLAG_META, NULL);
  TAG("replaygain-track-peak", G_TYPE_DOUBLE, "replaygain track peak", GST_TAG_FLAG_META, NULL);
  TAG("replaygain-album-gain", G_TYPE_DOUBLE, "replaygain album gain", GST_TAG_FLAG_META, NULL);
  TAG("r128-album-gain", G_TYPE_DOUBLE, "r128 album gain", GST_TAG_FLAG_META, NULL);
  TAG("replaygain-album-peak", G_TYPE_DOUBLE, "replaygain album peak", GST_TAG_FLAG_META, NULL);
  TAG("replaygain-reference-level", G_TYPE_DOUBLE, "replaygain reference level", GST_TAG_FLAG_META, NULL);
  TAG("language-code", G_TYPE_STRING, "language code", GST_TAG_FLAG_META, NULL);
  TAG("language-name", G_TYPE_STRING, "language name", GST_TAG_FLAG_META, NULL);
  TAG("beats-per-minute", G_TYPE_DOUBLE, "beats per minute", GST_TAG_FLAG_META, NULL);
  TAG("keywords", G_TYPE_STRING, "keywords", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("geo-location-name", G_TYPE_STRING, "geo location name", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-latitude", G_TYPE_DOUBLE, "geo location latitude", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-longitude", G_TYPE_DOUBLE, "geo location longitude", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-elevation", G_TYPE_DOUBLE, "geo location elevation", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-country", G_TYPE_STRING, "geo location country", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-city", G_TYPE_STRING, "geo location city", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-sublocation", G_TYPE_STRING, "geo location sublocation", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-horizontal-error", G_TYPE_DOUBLE, "geo location horizontal error", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-movement-speed", G_TYPE_DOUBLE, "geo location movement speed", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-movement-direction", G_TYPE_DOUBLE, "geo location movement direction", GST_TAG_FLAG_META, NULL);
  TAG("geo-location-capture-direction", G_TYPE_DOUBLE, "geo location capture direction", GST_TAG_FLAG_META, NULL);
  TAG("show-name", G_TYPE_STRING, "show name", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("show-sortname", G_TYPE_STRING, "show sortname", GST_TAG_FLAG_META, NULL);
  TAG("show-episode-number", G_TYPE_UINT, "episode number", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("show-season-number", G_TYPE_UINT, "season number", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("lyrics", G_TYPE_STRING, "lyrics", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("composer-sortname", G_TYPE_STRING, "composer sortname", GST_TAG_FLAG_META, NULL);
  TAG("grouping", G_TYPE_STRING, "grouping", GST_TAG_FLAG_META, NULL);
  TAG("user-rating", G_TYPE_UINT, "user rating", GST_TAG_FLAG_META, NULL);
  TAG("device-manufacturer", G_TYPE_STRING, "device manufacturer", GST_TAG_FLAG_META, NULL);
  TAG("device-model", G_TYPE_STRING, "device model", GST_TAG_FLAG_META, NULL);
  TAG("application-name", G_TYPE_STRING, "application name", GST_TAG_FLAG_META, NULL);
  TAG("image", GST_TYPE_SAMPLE, "image", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("preview-image", GST_TYPE_SAMPLE, "preview image", GST_TAG_FLAG_META, NULL);
  TAG("attachment", GST_TYPE_SAMPLE, "attachment", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("application-data", GST_TYPE_SAMPLE, "application data", GST_TAG_FLAG_META, NULL);
  TAG("private-data", GST_TYPE_SAMPLE, "private-data", GST_TAG_FLAG_META, gst_tag_merge_use_first);
  TAG("image-orientation", G_TYPE_STRING, "image orientation", GST_TAG_FLAG_META, NULL);
  TAG("publisher", G_TYPE_STRING, "publisher", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("interpreted-by", G_TYPE_STRING, "interpreted-by", GST_TAG_FLAG_META, gst_tag_merge_strings_with_comma);
  TAG("midi-base-note", G_TYPE_UINT, "midi-base-note", GST_TAG_FLAG_META, NULL);
  TAG("container-specific-track-id", G_TYPE_STRING, "container-specific-track-id", GST_TAG_FLAG_META, NULL);
#undef TAG
    g_once_init_leave(&ready, TRUE);
  }
}

static const TagInfo *tag_info(const gchar *tag)
{
  if (!tag) return NULL;
  tag_registry_init();
  GQuark name = g_quark_try_string(tag);
  G_LOCK(tag_registry);
  const TagInfo *info = g_hash_table_lookup(tag_registry, GUINT_TO_POINTER(name));
  G_UNLOCK(tag_registry);
  return info;
}

void gst_tag_register(const gchar *name, GstTagFlag flag, GType type, const gchar *nick,
                      const gchar *blurb, GstTagMergeFunc merge)
{
  g_return_if_fail(name && *name && nick && blurb && G_TYPE_IS_VALUE_TYPE(type) &&
                   flag > GST_TAG_FLAG_UNDEFINED && flag < GST_TAG_FLAG_COUNT);
  tag_registry_init();
  GQuark quark = g_quark_from_string(name);
  G_LOCK(tag_registry);
  TagInfo *info = g_hash_table_lookup(tag_registry, GUINT_TO_POINTER(quark));
  if (!info) {
    info = g_new(TagInfo, 1);
    *info = (TagInfo){type, flag, g_intern_string(nick), merge};
    g_hash_table_insert(tag_registry, GUINT_TO_POINTER(quark), info);
  }
  G_UNLOCK(tag_registry);
}

void gst_tag_register_static(const gchar *name, GstTagFlag flag, GType type, const gchar *nick,
                             const gchar *blurb, GstTagMergeFunc merge)
{
  gst_tag_register(name, flag, type, nick, blurb, merge);
}

gboolean gst_tag_exists(const gchar *name) { return tag_info(name) != NULL; }

GType gst_tag_get_type(const gchar *name)
{
  const TagInfo *info = tag_info(name);
  return info ? info->type : G_TYPE_INVALID;
}

GstTagFlag gst_tag_get_flag(const gchar *name)
{
  const TagInfo *info = tag_info(name);
  return info ? info->flag : GST_TAG_FLAG_UNDEFINED;
}

const gchar *gst_tag_get_nick(const gchar *name)
{
  const TagInfo *info = tag_info(name);
  return info ? info->nick : NULL;
}

gboolean gst_tag_is_fixed(const gchar *name)
{
  const TagInfo *info = tag_info(name);
  return info && !info->merge;
}

void gst_tag_merge_use_first(GValue *dest, const GValue *src)
{
  const GValue *v = GST_VALUE_HOLDS_LIST(src) ? gst_value_list_get_value(src, 0) : src;
  if (v) *dest = value_duplicate(v);
}

void gst_tag_merge_strings_with_comma(GValue *dest, const GValue *src)
{
  if (!GST_VALUE_HOLDS_LIST(src)) {
    gst_tag_merge_use_first(dest, src);
    return;
  }
  GString *out = g_string_new(NULL);
  for (guint i = 0; i < gst_value_list_get_size(src); i++) {
    const GValue *v = gst_value_list_get_value(src, i);
    const gchar *text = G_VALUE_HOLDS_STRING(v) ? g_value_get_string(v) : NULL;
    if (!text) continue;
    if (out->len) g_string_append(out, ", ");
    g_string_append(out, text);
  }
  g_value_init(dest, G_TYPE_STRING);
  g_value_take_string(dest, g_string_free(out, FALSE));
}

static void tag_list_free(GstMiniObject *object)
{
  GstTagList *list = (GstTagList *)object;
  ((TagList *)list)->tags->parent_refcount = NULL;
  gst_structure_free(((TagList *)list)->tags);
  g_free(list);
}

static GstMiniObject *tag_list_copy_object(const GstMiniObject *object)
{
  return GST_MINI_OBJECT(gst_tag_list_copy((const GstTagList *)object));
}

GType gst_tag_list_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_tag_list_type = g_boxed_type_register_static("GstTagList", (GBoxedCopyFunc)gst_tag_list_ref,
                                                      (GBoxedFreeFunc)gst_tag_list_unref);
    g_once_init_leave(&type, _gst_tag_list_type);
  }
  return type;
}

static GstTagList *tag_list_take_structure(GstStructure *s, GstTagScope scope)
{
  TagList *storage = g_new0(TagList, 1);
  GstTagList *list = &storage->list;
  list->mini_object.type = gst_tag_list_get_type();
  list->mini_object.refcount = 1;
  list->mini_object.free = tag_list_free;
  list->mini_object.copy = tag_list_copy_object;
  storage->scope = scope;
  storage->tags = s;
  s->parent_refcount = &list->mini_object.refcount;
  return list;
}

GstTagList *gst_tag_list_new_empty(void)
{
  return tag_list_take_structure(gst_structure_new_empty("taglist"), GST_TAG_SCOPE_STREAM);
}

GstTagList *gst_tag_list_ref(GstTagList *list)
{
  return (GstTagList *)gst_mini_object_ref(GST_MINI_OBJECT(list));
}

void gst_tag_list_unref(GstTagList *list) { gst_mini_object_unref(GST_MINI_OBJECT(list)); }

GstTagList *gst_tag_list_copy(const GstTagList *list)
{
  return list ? tag_list_take_structure(gst_structure_copy(((const TagList *)list)->tags), ((const TagList *)list)->scope) : NULL;
}

gboolean gst_tag_list_is_writable(const GstTagList *list)
{
  return list && structure_mutable(((const TagList *)list)->tags);
}

GstTagList *gst_tag_list_make_writable(GstTagList *list)
{
  if (!list || gst_tag_list_is_writable(list)) return list;
  GstTagList *copy = gst_tag_list_copy(list);
  gst_tag_list_unref(list);
  return copy;
}

void gst_tag_list_set_scope(GstTagList *list, GstTagScope scope)
{
  g_return_if_fail(gst_tag_list_is_writable(list) && (scope == GST_TAG_SCOPE_STREAM || scope == GST_TAG_SCOPE_GLOBAL));
  ((TagList *)list)->scope = scope;
}

GstTagScope gst_tag_list_get_scope(const GstTagList *list)
{
  return list ? ((const TagList *)list)->scope : GST_TAG_SCOPE_STREAM;
}

gint gst_tag_list_n_tags(const GstTagList *list)
{
  return list ? gst_structure_n_fields(((const TagList *)list)->tags) : 0;
}

const gchar *gst_tag_list_nth_tag_name(const GstTagList *list, guint index)
{
  return list ? gst_structure_nth_field_name(((const TagList *)list)->tags, index) : NULL;
}

gboolean gst_tag_list_is_empty(const GstTagList *list) { return gst_tag_list_n_tags(list) == 0; }

gchar *gst_tag_list_to_string(const GstTagList *list)
{
  return list ? gst_structure_to_string(((const TagList *)list)->tags) : NULL;
}

void gst_tag_list_foreach(const GstTagList *list, GstTagForeachFunc func, gpointer user)
{
  g_return_if_fail(list && func);
  for (guint i = 0; i < ((const TagList *)list)->tags->fields->len; i++) {
    func(list, gst_tag_list_nth_tag_name(list, i), user);
  }
}

static const GValue *tag_value(const GstTagList *list, const gchar *name)
{
  return list ? gst_structure_get_value(((const TagList *)list)->tags, name) : NULL;
}

guint gst_tag_list_get_tag_size(const GstTagList *list, const gchar *name)
{
  const GValue *v = tag_value(list, name);
  return GST_VALUE_HOLDS_LIST(v) ? gst_value_list_get_size(v) : v != NULL;
}

const GValue *gst_tag_list_get_value_index(const GstTagList *list, const gchar *name, guint index)
{
  const GValue *v = tag_value(list, name);
  return GST_VALUE_HOLDS_LIST(v) ? gst_value_list_get_value(v, index) : index == 0 ? v : NULL;
}

gboolean gst_tag_list_copy_value(GValue *dest, const GstTagList *list, const gchar *name)
{
  g_return_val_if_fail(dest, FALSE);
  const GValue *v = tag_value(list, name);
  if (!v) return FALSE;
  if (GST_VALUE_HOLDS_LIST(v)) {
    const TagInfo *info = tag_info(name);
    if (!info || !info->merge) return FALSE;
    info->merge(dest, v);
  } else {
    *dest = value_duplicate(v);
  }
  return G_IS_VALUE(dest);
}

static gboolean tag_merge_valid(GstTagMergeMode mode)
{
  return mode > GST_TAG_MERGE_UNDEFINED && mode < GST_TAG_MERGE_COUNT;
}

static GstTagMergeMode tag_start_add(GstTagList *list, GstTagMergeMode mode)
{
  if (mode == GST_TAG_MERGE_REPLACE_ALL) {
    g_array_set_size(((TagList *)list)->tags->fields, 0);
    return GST_TAG_MERGE_REPLACE;
  }
  return mode;
}

static void tag_append_values(GValue *dest, const GValue *src)
{
  if (GST_VALUE_HOLDS_LIST(src)) {
    for (guint i = 0; i < gst_value_list_get_size(src); i++) {
      gst_value_list_append_value(dest, gst_value_list_get_value(src, i));
    }
  } else {
    gst_value_list_append_value(dest, src);
  }
}

static void tag_add(GstTagList *list, GstTagMergeMode mode, const gchar *name, const TagInfo *info, const GValue *value)
{
  const GValue *old = tag_value(list, name);
  if (mode == GST_TAG_MERGE_KEEP_ALL || (old && mode == GST_TAG_MERGE_KEEP)) return;
  if (old && (mode == GST_TAG_MERGE_APPEND || mode == GST_TAG_MERGE_PREPEND)) {
    if (info->merge) {
      GValue collection = G_VALUE_INIT;
      gst_value_list_init(&collection, gst_tag_list_get_tag_size(list, name) + 1);
      tag_append_values(&collection, mode == GST_TAG_MERGE_APPEND ? old : value);
      tag_append_values(&collection, mode == GST_TAG_MERGE_APPEND ? value : old);
      structure_take_value(((TagList *)list)->tags, name, &collection);
      return;
    }
    if (mode == GST_TAG_MERGE_APPEND) return;
  }
  gst_structure_set_value(((TagList *)list)->tags, name, value);
}

static gboolean tag_value_valid(const TagInfo *info, const GValue *value)
{
  if (!GST_VALUE_HOLDS_LIST(value)) return G_VALUE_HOLDS(value, info->type);
  guint count = gst_value_list_get_size(value);
  if (!count) return FALSE;
  for (guint i = 0; i < count; i++) {
    if (!G_VALUE_HOLDS(gst_value_list_get_value(value, i), info->type)) return FALSE;
  }
  return TRUE;
}

void gst_tag_list_add_value(GstTagList *list, GstTagMergeMode mode, const gchar *name, const GValue *value)
{
  g_return_if_fail(gst_tag_list_is_writable(list) && tag_merge_valid(mode));
  const TagInfo *info = tag_info(name);
  g_return_if_fail(info && tag_value_valid(info, value));
  /* value may point into list, which REPLACE_ALL clears. */
  GValue copy = value_duplicate(value);
  mode = tag_start_add(list, mode);
  tag_add(list, mode, name, info, &copy);
  g_value_unset(&copy);
}

static void tag_add_valist(GstTagList *list, GstTagMergeMode mode, const gchar *name, va_list args, gboolean values)
{
  g_return_if_fail(gst_tag_list_is_writable(list) && tag_merge_valid(mode));
  g_autoptr(GArray) entries = g_array_new(FALSE, FALSE, sizeof(StructureField));
  g_array_set_clear_func(entries, structure_field_clear);
  while (name) {
    const TagInfo *info = tag_info(name);
    g_return_if_fail(info);
    StructureField entry = {.name = g_quark_try_string(name)};
    if (values) {
      const GValue *value = va_arg(args, const GValue *);
      g_return_if_fail(tag_value_valid(info, value));
      entry.value = value_duplicate(value);
    } else {
      gchar *error;
      G_VALUE_COLLECT_INIT(&entry.value, info->type, args, 0, &error);
      if (error) {
        g_warning("%s", error);
        g_free(error);
        g_value_unset(&entry.value);
        return;
      }
    }
    g_array_append_val(entries, entry);
    name = va_arg(args, const gchar *);
  }
  mode = tag_start_add(list, mode);
  for (guint i = 0; i < entries->len; i++) {
    const StructureField *entry = &g_array_index(entries, StructureField, i);
    const gchar *tag = g_quark_to_string(entry->name);
    tag_add(list, mode, tag, tag_info(tag), &entry->value);
  }
}

void gst_tag_list_add_valist(GstTagList *list, GstTagMergeMode mode, const gchar *name, va_list args)
{
  tag_add_valist(list, mode, name, args, FALSE);
}

void gst_tag_list_add_valist_values(GstTagList *list, GstTagMergeMode mode, const gchar *name, va_list args)
{
  tag_add_valist(list, mode, name, args, TRUE);
}

void gst_tag_list_add(GstTagList *list, GstTagMergeMode mode, const gchar *name, ...)
{
  va_list args;
  va_start(args, name);
  gst_tag_list_add_valist(list, mode, name, args);
  va_end(args);
}

void gst_tag_list_add_values(GstTagList *list, GstTagMergeMode mode, const gchar *name, ...)
{
  va_list args;
  va_start(args, name);
  gst_tag_list_add_valist_values(list, mode, name, args);
  va_end(args);
}

GstTagList *gst_tag_list_new(const gchar *name, ...)
{
  GstTagList *list = gst_tag_list_new_empty();
  va_list args;
  va_start(args, name);
  gst_tag_list_add_valist(list, GST_TAG_MERGE_APPEND, name, args);
  va_end(args);
  return list;
}

GstTagList *gst_tag_list_new_valist(va_list args)
{
  GstTagList *list = gst_tag_list_new_empty();
  va_list copy;
  va_copy(copy, args);
  const gchar *name = va_arg(copy, const gchar *);
  gst_tag_list_add_valist(list, GST_TAG_MERGE_APPEND, name, copy);
  va_end(copy);
  return list;
}

void gst_tag_list_remove_tag(GstTagList *list, const gchar *name)
{
  g_return_if_fail(gst_tag_list_is_writable(list) && name);
  GQuark key = g_quark_try_string(name);
  StructureField *field = structure_lookup(((TagList *)list)->tags, key);
  if (field) {
    guint index = (guint)(field - &g_array_index(((TagList *)list)->tags->fields, StructureField, 0));
    g_array_remove_index(((TagList *)list)->tags->fields, index);
  }
}

void gst_tag_list_insert(GstTagList *into, const GstTagList *from, GstTagMergeMode mode)
{
  g_return_if_fail(from && gst_tag_list_is_writable(into) && tag_merge_valid(mode));
  g_autoptr(GstTagList) snapshot = NULL;
  if (into == from) {
    snapshot = gst_tag_list_copy(from);
    from = snapshot;
  }
  mode = tag_start_add(into, mode);
  for (guint i = 0; i < ((const TagList *)from)->tags->fields->len; i++) {
    const StructureField *f = &g_array_index(((const TagList *)from)->tags->fields, StructureField, i);
    const gchar *tag = g_quark_to_string(f->name);
    tag_add(into, mode, tag, tag_info(tag), &f->value);
  }
}

GstTagList *gst_tag_list_merge(const GstTagList *a, const GstTagList *b, GstTagMergeMode mode)
{
  g_return_val_if_fail(tag_merge_valid(mode), NULL);
  if (!a) return gst_tag_list_copy(b);
  GstTagList *result = gst_tag_list_copy(a);
  if (b) gst_tag_list_insert(result, b, mode);
  return result;
}

#define TAG_GET(name, ctype, is_type, read) \
gboolean gst_tag_list_get_##name(const GstTagList *list, const gchar *tag, ctype *result) \
{ \
  if (!result) return FALSE; \
  GValue merged = G_VALUE_INIT; \
  if (!gst_tag_list_copy_value(&merged, list, tag)) return FALSE; \
  gboolean ok = is_type(&merged); \
  if (ok) *result = read(&merged); \
  g_value_unset(&merged); \
  return ok; \
} \
gboolean gst_tag_list_get_##name##_index(const GstTagList *list, const gchar *tag, guint index, ctype *result) \
{ \
  const GValue *value = gst_tag_list_get_value_index(list, tag, index); \
  if (!result || !value || !is_type(value)) return FALSE; \
  *result = read(value); \
  return TRUE; \
}

TAG_GET(boolean, gboolean, G_VALUE_HOLDS_BOOLEAN, g_value_get_boolean)
TAG_GET(int, gint, G_VALUE_HOLDS_INT, g_value_get_int)
TAG_GET(uint, guint, G_VALUE_HOLDS_UINT, g_value_get_uint)
TAG_GET(int64, gint64, G_VALUE_HOLDS_INT64, g_value_get_int64)
TAG_GET(uint64, guint64, G_VALUE_HOLDS_UINT64, g_value_get_uint64)
TAG_GET(float, gfloat, G_VALUE_HOLDS_FLOAT, g_value_get_float)
TAG_GET(double, gdouble, G_VALUE_HOLDS_DOUBLE, g_value_get_double)
TAG_GET(string, gchar *, G_VALUE_HOLDS_STRING, g_value_dup_string)
TAG_GET(pointer, gpointer, G_VALUE_HOLDS_POINTER, g_value_get_pointer)
#define TAG_HOLDS_DATE(v) G_VALUE_HOLDS(v, G_TYPE_DATE)
#define TAG_HOLDS_DATE_TIME(v) G_VALUE_HOLDS(v, GST_TYPE_DATE_TIME)
TAG_GET(date, GDate *, TAG_HOLDS_DATE, g_value_dup_boxed)
TAG_GET(date_time, GstDateTime *, TAG_HOLDS_DATE_TIME, g_value_dup_boxed)
#define TAG_HOLDS_SAMPLE(v) G_VALUE_HOLDS(v, GST_TYPE_SAMPLE)
TAG_GET(sample, GstSample *, TAG_HOLDS_SAMPLE, g_value_dup_boxed)
#undef TAG_HOLDS_SAMPLE
#undef TAG_HOLDS_DATE_TIME
#undef TAG_HOLDS_DATE
#undef TAG_GET

gboolean gst_tag_list_peek_string_index(const GstTagList *list, const gchar *tag, guint index, const gchar **result)
{
  const GValue *value = gst_tag_list_get_value_index(list, tag, index);
  if (!result || !value || !G_VALUE_HOLDS_STRING(value)) return FALSE;
  *result = g_value_get_string(value);
  return TRUE;
}

struct _GstContext {
  GstMiniObject mini;
  gchar *context_type;
  GstStructure *structure;
  gboolean persistent;
};

GType gst_context_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_context_type = g_boxed_type_register_static("GstContext", (GBoxedCopyFunc)gst_context_ref,
                                                     (GBoxedFreeFunc)gst_context_unref);
    g_once_init_leave(&type, _gst_context_type);
  }
  return type;
}

GstContext *gst_context_ref(GstContext *context)
{
  return (GstContext *)gst_mini_object_ref(GST_MINI_OBJECT(context));
}

void gst_context_unref(GstContext *context)
{
  gst_mini_object_unref(GST_MINI_OBJECT(context));
}

static void context_free(GstMiniObject *object)
{
  GstContext *context = (GstContext *)object;
  free_parented_structure(context->structure);
  g_free(context->context_type);
  g_free(context);
}

static GstMiniObject *context_copy_object(const GstMiniObject *object)
{
  return GST_MINI_OBJECT(gst_context_copy((const GstContext *)object));
}

static GstContext *context_new(const gchar *type, gboolean persistent, GstStructure *fields)
{
  GstContext *context = g_new0(GstContext, 1);
  context->mini = (GstMiniObject){
    .type = gst_context_get_type(), .refcount = 1, .copy = context_copy_object, .free = context_free
  };
  context->context_type = g_strdup(type);
  context->persistent = !!persistent;
  context->structure = fields;
  fields->parent_refcount = &context->mini.refcount;
  return context;
}

GstContext *gst_context_new(const gchar *type, gboolean persistent)
{
  g_return_val_if_fail(type && *type, NULL);
  return context_new(type, persistent, gst_structure_new_empty("context"));
}

GstContext *gst_context_copy(const GstContext *context)
{
  if (!context) return NULL;
  return context_new(context->context_type, context->persistent, gst_structure_copy(context->structure));
}

GstContext *gst_context_make_writable(GstContext *context)
{
  return (GstContext *)gst_mini_object_make_writable(GST_MINI_OBJECT(context));
}

const gchar *gst_context_get_context_type(const GstContext *context)
{
  return context ? context->context_type : NULL;
}

gboolean gst_context_has_context_type(const GstContext *context, const gchar *type)
{
  return context && type && !strcmp(context->context_type, type);
}

gboolean gst_context_is_persistent(const GstContext *context)
{
  return context && context->persistent;
}

const GstStructure *gst_context_get_structure(const GstContext *context)
{
  return context ? context->structure : NULL;
}

GstStructure *gst_context_writable_structure(GstContext *context)
{
  g_return_val_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(context)), NULL);
  return context->structure;
}

void gst_element_set_context(GstElement *element, GstContext *context)
{
  g_return_if_fail(GST_IS_ELEMENT(element) && context);
  const gchar *type = gst_context_get_context_type(context);
  GstContext *old = NULL;
  GstObject *object = GST_OBJECT(element);
  g_mutex_lock(&object->lock);
  GHashTable *contexts = element->contexts;
  gpointer key, value;
  if (g_hash_table_steal_extended(contexts, type, &key, &value)) {
    g_free(key);
    old = value;
  }
  g_hash_table_insert(contexts, g_strdup(type), gst_context_ref(context));
  g_mutex_unlock(&object->lock);
  if (old) gst_context_unref(old);
}

GstContext *gst_element_get_context_unlocked(GstElement *element, const gchar *type)
{
  g_return_val_if_fail(GST_IS_ELEMENT(element) && type, NULL);
  GstContext *context = g_hash_table_lookup(element->contexts, type);
  return context ? gst_context_ref(context) : NULL;
}

GstContext *gst_element_get_context(GstElement *element, const gchar *type)
{
  g_return_val_if_fail(GST_IS_ELEMENT(element) && type, NULL);
  GstObject *object = GST_OBJECT(element);
  g_mutex_lock(&object->lock);
  GstContext *context = gst_element_get_context_unlocked(element, type);
  g_mutex_unlock(&object->lock);
  return context;
}

GList *gst_element_get_contexts(GstElement *element)
{
  g_return_val_if_fail(GST_IS_ELEMENT(element), NULL);
  GstObject *object = GST_OBJECT(element);
  g_mutex_lock(&object->lock);
  GList *contexts = g_hash_table_get_values(element->contexts);
  for (GList *p = contexts; p; p = p->next) gst_context_ref(p->data);
  g_mutex_unlock(&object->lock);
  return contexts;
}

static void element_clear_transient_contexts(GstElement *element)
{
  GstObject *object = GST_OBJECT(element);
  GList *removed = NULL;
  g_mutex_lock(&object->lock);
  GHashTableIter iter;
  g_hash_table_iter_init(&iter, element->contexts);
  gpointer key, value;
  while (g_hash_table_iter_next(&iter, &key, &value)) {
    if (!gst_context_is_persistent(value)) {
      g_hash_table_iter_steal(&iter);
      g_free(key);
      removed = g_list_prepend(removed, value);
    }
  }
  g_mutex_unlock(&object->lock);
  g_list_free_full(removed, (GDestroyNotify)gst_context_unref);
}

G_LOCK_DEFINE_STATIC(system_clock);
static GstClock *default_clock;

GstClock *gst_system_clock_obtain(void)
{
  G_LOCK(system_clock);
  if (!default_clock) {
    default_clock = g_object_ref_sink(g_object_new(gst_system_clock_get_type(), "name", "GstSystemClock", NULL));
  }
  GstClock *clock = g_object_ref(default_clock);
  G_UNLOCK(system_clock);
  return clock;
}

void gst_system_clock_set_default(GstClock *clock)
{
  g_return_if_fail(!clock || G_TYPE_CHECK_INSTANCE_TYPE(clock, GST_TYPE_CLOCK));
  if (clock) gst_object_ref(clock);
  G_LOCK(system_clock);
  GstClock *old = default_clock;
  default_clock = clock;
  G_UNLOCK(system_clock);
  if (old) gst_object_unref(old);
}

GstClockTime gst_clock_get_internal_time(GstClock *clock)
{
  g_return_val_if_fail(G_TYPE_CHECK_INSTANCE_TYPE(clock, GST_TYPE_CLOCK), GST_CLOCK_TIME_NONE);
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) return (GstClockTime)ts.tv_sec * GST_SECOND + ts.tv_nsec;
  return gst_util_get_timestamp();
}

GstClockTime gst_clock_get_time(GstClock *clock)
{
  return gst_clock_get_internal_time(clock);
}

GstClockTime gst_clock_get_resolution(GstClock *clock)
{
  g_return_val_if_fail(G_TYPE_CHECK_INSTANCE_TYPE(clock, GST_TYPE_CLOCK), GST_CLOCK_TIME_NONE);
  struct timespec ts;
  if (clock_getres(CLOCK_MONOTONIC, &ts) == 0) return (GstClockTime)ts.tv_sec * GST_SECOND + ts.tv_nsec;
  return 1000;
}

struct _GstToc {
  GstMiniObject mini;
  GstTocScope scope;
  GstTagList *tags;
  GList *entries;
};

struct _GstTocEntry {
  GstMiniObject mini;
  gchar *uid;
  GstTocEntryType type;
  GstToc *toc;
  GstTocEntry *parent;
  GList *children;
  GstTagList *tags;
  gint64 start, stop;
  GstTocLoopType loop;
  gint repeat;
};

static void toc_entry_set_root(GstTocEntry *entry, GstToc *toc)
{
  entry->toc = toc;
  for (GList *p = entry->children; p; p = p->next) toc_entry_set_root(p->data, toc);
}

static void toc_entry_release(GstTocEntry *entry, GstMiniObject *owner)
{
  mini_remove_parent(&entry->mini, owner);
  entry->parent = NULL;
  toc_entry_set_root(entry, NULL);
  gst_toc_entry_unref(entry);
}

static void toc_replace_tags(GstMiniObject *owner, GstTagList **dest, GstTagList *tags)
{
  if (*dest) {
    mini_remove_parent(GST_MINI_OBJECT(*dest), owner);
    gst_tag_list_unref(*dest);
  }
  *dest = tags;
  if (tags) mini_add_parent(GST_MINI_OBJECT(tags), owner);
}

static void toc_free(GstMiniObject *object)
{
  GstToc *toc = (GstToc *)object;
  for (GList *p = toc->entries; p; p = p->next) toc_entry_release(p->data, object);
  g_list_free(toc->entries);
  toc_replace_tags(object, &toc->tags, NULL);
  g_free(toc);
}

static void toc_entry_free(GstMiniObject *object)
{
  GstTocEntry *entry = (GstTocEntry *)object;
  for (GList *p = entry->children; p; p = p->next) toc_entry_release(p->data, object);
  g_list_free(entry->children);
  toc_replace_tags(object, &entry->tags, NULL);
  g_free(entry->uid);
  g_free(entry);
}

static GstMiniObject *toc_copy_object(const GstMiniObject *object)
{
  const GstToc *toc = (const GstToc *)object;
  GstToc *copy = gst_toc_new(toc->scope);
  for (GList *p = toc->entries; p; p = p->next) gst_toc_append_entry(copy, gst_toc_entry_copy(p->data));
  if (toc->tags) gst_toc_set_tags(copy, gst_tag_list_copy(toc->tags));
  return &copy->mini;
}

static GstMiniObject *toc_entry_copy_object(const GstMiniObject *object)
{
  const GstTocEntry *entry = (const GstTocEntry *)object;
  GstTocEntry *copy = gst_toc_entry_new(entry->type, entry->uid);
  copy->start = entry->start;
  copy->stop = entry->stop;
  copy->loop = entry->loop;
  copy->repeat = entry->repeat;
  for (GList *p = entry->children; p; p = p->next) gst_toc_entry_append_sub_entry(copy, gst_toc_entry_copy(p->data));
  if (entry->tags) gst_toc_entry_set_tags(copy, gst_tag_list_copy(entry->tags));
  return &copy->mini;
}

GType gst_toc_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_toc_type = g_boxed_type_register_static("GstToc", (GBoxedCopyFunc)gst_mini_object_ref,
                                                 (GBoxedFreeFunc)gst_mini_object_unref);
    g_once_init_leave(&type, _gst_toc_type);
  }
  return type;
}

GType gst_toc_entry_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    GType boxed = g_boxed_type_register_static("GstTocEntry", (GBoxedCopyFunc)gst_mini_object_ref,
                                                (GBoxedFreeFunc)gst_mini_object_unref);
    g_once_init_leave(&type, boxed);
  }
  return type;
}

GstToc *gst_toc_new(GstTocScope scope)
{
  g_return_val_if_fail(scope == GST_TOC_SCOPE_GLOBAL || scope == GST_TOC_SCOPE_CURRENT, NULL);
  GstToc *toc = g_new0(GstToc, 1);
  toc->mini = (GstMiniObject){.type = gst_toc_get_type(), .refcount = 1, .copy = toc_copy_object, .free = toc_free};
  toc->scope = scope;
  return toc;
}

GstTocEntry *gst_toc_entry_new(GstTocEntryType type, const gchar *uid)
{
  g_return_val_if_fail(type >= GST_TOC_ENTRY_TYPE_ANGLE && type <= GST_TOC_ENTRY_TYPE_CHAPTER && uid, NULL);
  GstTocEntry *entry = g_new0(GstTocEntry, 1);
  entry->mini = (GstMiniObject){
    .type = gst_toc_entry_get_type(), .refcount = 1, .copy = toc_entry_copy_object, .free = toc_entry_free
  };
  entry->uid = g_strdup(uid);
  entry->type = type;
  entry->start = entry->stop = -1;
  return entry;
}

GstTocScope gst_toc_get_scope(const GstToc *toc) { return toc ? toc->scope : 0; }
GList *gst_toc_get_entries(const GstToc *toc) { return toc ? toc->entries : NULL; }
GList *gst_toc_entry_get_sub_entries(const GstTocEntry *entry) { return entry ? entry->children : NULL; }
const gchar *gst_toc_entry_get_uid(const GstTocEntry *entry) { return entry ? entry->uid : NULL; }
GstToc *gst_toc_entry_get_toc(GstTocEntry *entry) { return entry ? entry->toc : NULL; }
GstTocEntry *gst_toc_entry_get_parent(GstTocEntry *entry) { return entry ? entry->parent : NULL; }
GstTocEntryType gst_toc_entry_get_entry_type(const GstTocEntry *entry)
{
  return entry ? entry->type : GST_TOC_ENTRY_TYPE_INVALID;
}

const gchar *gst_toc_entry_type_get_nick(GstTocEntryType type)
{
  static const gchar *const nicks[] = {"angle", "version", "edition", "invalid", "title", "track", "chapter"};
  return type >= GST_TOC_ENTRY_TYPE_ANGLE && type <= GST_TOC_ENTRY_TYPE_CHAPTER ? nicks[type + 3] : "invalid";
}

gboolean gst_toc_entry_is_alternative(const GstTocEntry *entry) { return entry && entry->type < 0; }
gboolean gst_toc_entry_is_sequence(const GstTocEntry *entry) { return entry && entry->type > 0; }

void gst_toc_append_entry(GstToc *toc, GstTocEntry *entry)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(toc)) && entry && !entry->parent && !entry->toc);
  toc_entry_set_root(entry, toc);
  mini_add_parent(&entry->mini, &toc->mini);
  toc->entries = g_list_append(toc->entries, entry);
}

void gst_toc_entry_append_sub_entry(GstTocEntry *entry, GstTocEntry *child)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(entry)) && child && !child->parent && !child->toc);
  for (GstTocEntry *parent = entry; parent; parent = parent->parent) g_return_if_fail(parent != child);
  child->parent = entry;
  toc_entry_set_root(child, entry->toc);
  mini_add_parent(&child->mini, &entry->mini);
  entry->children = g_list_append(entry->children, child);
}

static GstTocEntry *toc_find_entry(const GList *entries, const gchar *uid)
{
  for (const GList *p = entries; p; p = p->next) {
    GstTocEntry *entry = p->data;
    if (!strcmp(entry->uid, uid)) return entry;
    GstTocEntry *found = toc_find_entry(entry->children, uid);
    if (found) return found;
  }
  return NULL;
}

GstTocEntry *gst_toc_find_entry(const GstToc *toc, const gchar *uid)
{
  return toc && uid ? toc_find_entry(toc->entries, uid) : NULL;
}

GstTagList *gst_toc_get_tags(const GstToc *toc) { return toc ? toc->tags : NULL; }
GstTagList *gst_toc_entry_get_tags(const GstTocEntry *entry) { return entry ? entry->tags : NULL; }

void gst_toc_set_tags(GstToc *toc, GstTagList *tags)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(toc)));
  toc_replace_tags(&toc->mini, &toc->tags, tags);
}

void gst_toc_entry_set_tags(GstTocEntry *entry, GstTagList *tags)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(entry)));
  toc_replace_tags(&entry->mini, &entry->tags, tags);
}

void gst_toc_merge_tags(GstToc *toc, GstTagList *tags, GstTagMergeMode mode)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(toc)) && tag_merge_valid(mode));
  gst_toc_set_tags(toc, gst_tag_list_merge(toc->tags, tags, mode));
}

void gst_toc_entry_merge_tags(GstTocEntry *entry, GstTagList *tags, GstTagMergeMode mode)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(entry)) && tag_merge_valid(mode));
  gst_toc_entry_set_tags(entry, gst_tag_list_merge(entry->tags, tags, mode));
}

void gst_toc_entry_set_start_stop_times(GstTocEntry *entry, gint64 start, gint64 stop)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(entry)));
  entry->start = start;
  entry->stop = stop;
}

gboolean gst_toc_entry_get_start_stop_times(const GstTocEntry *entry, gint64 *start, gint64 *stop)
{
  if (!entry) return FALSE;
  if (start) *start = entry->start;
  if (stop) *stop = entry->stop;
  return TRUE;
}

void gst_toc_entry_set_loop(GstTocEntry *entry, GstTocLoopType loop, gint repeat)
{
  g_return_if_fail(gst_mini_object_is_writable(GST_MINI_OBJECT(entry)) &&
                   loop >= GST_TOC_LOOP_NONE && loop <= GST_TOC_LOOP_PING_PONG && repeat >= -1);
  entry->loop = loop;
  entry->repeat = repeat;
}

gboolean gst_toc_entry_get_loop(const GstTocEntry *entry, GstTocLoopType *loop, gint *repeat)
{
  if (!entry) return FALSE;
  if (loop) *loop = entry->loop;
  if (repeat) *repeat = entry->repeat;
  return TRUE;
}

typedef struct {
  GstMessage message;
  GstStructure *structure;
  GstStructure *details;
  gboolean async_waiting;
} Message;

static void message_free_structure(GstStructure *s)
{
  if (s) {
    s->parent_refcount = NULL;
    gst_structure_free(s);
  }
}

static void message_free(GstMiniObject *object)
{
  Message *m = (Message *)object;
  g_clear_object(&m->message.src);
  g_mutex_clear(&m->message.lock);
  g_cond_clear(&m->message.cond);
  message_free_structure(m->structure);
  message_free_structure(m->details);
  g_free(m);
}

/* The posting thread owns the message again after the last consumer releases it. */
static gboolean message_dispose(GstMiniObject *object)
{
  Message *m = (Message *)object;
  g_mutex_lock(&m->message.lock);
  gboolean waiting = m->async_waiting;
  if (waiting) {
    gst_mini_object_ref(object);
    m->async_waiting = FALSE;
    g_cond_signal(&m->message.cond);
  }
  g_mutex_unlock(&m->message.lock);
  return !waiting;
}

GstMiniObject *gst_mini_object_ref(GstMiniObject *object)
{
  g_atomic_int_inc(&object->refcount);
  return object;
}

void gst_mini_object_unref(GstMiniObject *object)
{
  if (g_atomic_int_dec_and_test(&object->refcount) && (!object->dispose || object->dispose(object))) {
    object->free(object);
  }
}

GstMiniObject *gst_mini_object_copy(const GstMiniObject *object)
{
  return object && object->copy ? object->copy(object) : NULL;
}

gboolean gst_mini_object_is_writable(const GstMiniObject *object)
{
  if (!object) return FALSE;
  G_LOCK(mini_parents);
  gboolean writable = mini_writable_locked(object);
  G_UNLOCK(mini_parents);
  return writable;
}

GstMiniObject *gst_mini_object_make_writable(GstMiniObject *object)
{
  if (!object || gst_mini_object_is_writable(object)) return object;
  GstMiniObject *copy = gst_mini_object_copy(object);
  gst_mini_object_unref(object);
  return copy;
}

GstMessage *gst_message_ref(GstMessage *message)
{
  return (GstMessage *)gst_mini_object_ref(&message->mini_object);
}

void gst_message_unref(GstMessage *message)
{
  gst_mini_object_unref(&message->mini_object);
}

GstMessage *gst_message_new_custom(GstMessageType type, GstObject *src, GstStructure *structure)
{
  g_return_val_if_fail(!structure || !structure->parent_refcount, NULL);
  Message *m = g_new0(Message, 1);
  m->message.mini_object.type = GST_TYPE_MESSAGE;
  m->message.mini_object.refcount = 1;
  m->message.mini_object.dispose = message_dispose;
  m->message.mini_object.free = message_free;
  m->message.type = type;
  m->message.timestamp = GST_CLOCK_TIME_NONE;
  do {
    m->message.seqnum = g_atomic_int_add(&sequence, 1) + 1u;
  } while (!m->message.seqnum);
  m->message.src = src ? g_object_ref(src) : NULL;
  g_mutex_init(&m->message.lock);
  g_cond_init(&m->message.cond);
  m->structure = structure;
  if (structure) structure->parent_refcount = &m->message.mini_object.refcount;
  return &m->message;
}

GstMessage *gst_message_new_eos(GstObject *src)
{
  return gst_message_new_custom(GST_MESSAGE_EOS, src, NULL);
}

GstMessage *gst_message_new_application(GstObject *src, GstStructure *s)
{
  return gst_message_new_custom(GST_MESSAGE_APPLICATION, src, s);
}

GstMessage *gst_message_new_tag(GstObject *src, GstTagList *tags)
{
  g_return_val_if_fail(tags, NULL);
  GstStructure *s = gst_structure_new("GstMessageTag", "taglist", gst_tag_list_get_type(), tags, NULL);
  gst_tag_list_unref(tags);
  return gst_message_new_custom(GST_MESSAGE_TAG, src, s);
}

void gst_message_parse_tag(GstMessage *m, GstTagList **tags)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_TAG);
  const GValue *value = gst_structure_get_value(gst_message_get_structure(m), "taglist");
  if (tags) *tags = G_VALUE_HOLDS(value, GST_TYPE_TAG_LIST) ? g_value_dup_boxed(value) : NULL;
}

const GstStructure *gst_message_get_structure(GstMessage *m)
{
  return m ? ((Message *)m)->structure : NULL;
}

const GstStructure *gst_message_get_details(GstMessage *m)
{
  return m ? ((Message *)m)->details : NULL;
}

void gst_message_set_details(GstMessage *m, GstStructure *details)
{
  g_return_if_fail(m && g_atomic_int_get(&m->mini_object.refcount) == 1);
  g_return_if_fail(!details || !details->parent_refcount);
  Message *msg = (Message *)m;
  message_free_structure(msg->details);
  msg->details = details;
  if (details) details->parent_refcount = &m->mini_object.refcount;
}

guint32 gst_message_get_seqnum(GstMessage *m)
{
  return m ? m->seqnum : 0;
}

void gst_message_set_seqnum(GstMessage *m, guint32 seqnum)
{
  g_return_if_fail(m && seqnum != 0);
  m->seqnum = seqnum;
}

static GstMessage *message_diagnostic(GstMessageType type, GstObject *src, const gchar *name,
                                      GError *error, const gchar *debug)
{
  GstStructure *s = gst_structure_new(name, "gerror", G_TYPE_ERROR, error, "debug", G_TYPE_STRING, debug, NULL);
  return gst_message_new_custom(type, src, s);
}

GstMessage *gst_message_new_error(GstObject *src, GError *error, const gchar *debug)
{
  return message_diagnostic(GST_MESSAGE_ERROR, src, "GstMessageError", error, debug);
}

GstMessage *gst_message_new_warning(GstObject *src, GError *error, const gchar *debug)
{
  return message_diagnostic(GST_MESSAGE_WARNING, src, "GstMessageWarning", error, debug);
}

GstMessage *gst_message_new_info(GstObject *src, GError *error, const gchar *debug)
{
  return message_diagnostic(GST_MESSAGE_INFO, src, "GstMessageInfo", error, debug);
}

static void message_parse_diagnostic(GstMessage *m, GstMessageType type, GError **error, gchar **debug)
{
  g_return_if_fail(m && m->type == type);
  const GstStructure *s = gst_message_get_structure(m);
  const GValue *value = gst_structure_get_value(s, "gerror");
  if (error) *error = G_VALUE_HOLDS(value, G_TYPE_ERROR) ? g_value_dup_boxed(value) : NULL;
  if (debug) *debug = g_strdup(gst_structure_get_string(s, "debug"));
}

void gst_message_parse_error(GstMessage *m, GError **error, gchar **debug)
{
  message_parse_diagnostic(m, GST_MESSAGE_ERROR, error, debug);
}

void gst_message_parse_warning(GstMessage *m, GError **error, gchar **debug)
{
  message_parse_diagnostic(m, GST_MESSAGE_WARNING, error, debug);
}

void gst_message_parse_info(GstMessage *m, GError **error, gchar **debug)
{
  message_parse_diagnostic(m, GST_MESSAGE_INFO, error, debug);
}

GstMessage *gst_message_new_state_changed(GstObject *src, GstState old, GstState next, GstState pending)
{
  GType state = gst_state_get_type();
  GstStructure *s = gst_structure_new("GstMessageStateChanged", "old-state", state, old,
                                     "new-state", state, next, "pending-state", state, pending, NULL);
  return gst_message_new_custom(GST_MESSAGE_STATE_CHANGED, src, s);
}

void gst_message_parse_state_changed(GstMessage *m, GstState *old, GstState *next, GstState *pending)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_STATE_CHANGED);
  const GstStructure *s = gst_message_get_structure(m);
  const GValue *v;
  if (old && (v = gst_structure_get_value(s, "old-state")) && G_VALUE_HOLDS_ENUM(v)) *old = g_value_get_enum(v);
  if (next && (v = gst_structure_get_value(s, "new-state")) && G_VALUE_HOLDS_ENUM(v)) *next = g_value_get_enum(v);
  if (pending && (v = gst_structure_get_value(s, "pending-state")) && G_VALUE_HOLDS_ENUM(v)) *pending = g_value_get_enum(v);
}

GType gst_buffering_mode_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    static const GEnumValue values[] = {
      {GST_BUFFERING_STREAM, "GST_BUFFERING_STREAM", "stream"},
      {GST_BUFFERING_DOWNLOAD, "GST_BUFFERING_DOWNLOAD", "download"},
      {GST_BUFFERING_TIMESHIFT, "GST_BUFFERING_TIMESHIFT", "timeshift"},
      {GST_BUFFERING_LIVE, "GST_BUFFERING_LIVE", "live"},
      {0, NULL, NULL}
    };
    g_once_init_leave(&type, g_enum_register_static("GstBufferingMode", values));
  }
  return type;
}

GType gst_progress_type_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    static const GEnumValue values[] = {
      {GST_PROGRESS_TYPE_START, "GST_PROGRESS_TYPE_START", "start"},
      {GST_PROGRESS_TYPE_CONTINUE, "GST_PROGRESS_TYPE_CONTINUE", "continue"},
      {GST_PROGRESS_TYPE_COMPLETE, "GST_PROGRESS_TYPE_COMPLETE", "complete"},
      {GST_PROGRESS_TYPE_CANCELED, "GST_PROGRESS_TYPE_CANCELED", "canceled"},
      {GST_PROGRESS_TYPE_ERROR, "GST_PROGRESS_TYPE_ERROR", "error"},
      {0, NULL, NULL}
    };
    g_once_init_leave(&type, g_enum_register_static("GstProgressType", values));
  }
  return type;
}

GstMessage *gst_message_new_have_context(GstObject *src, GstContext *context)
{
  g_return_val_if_fail(context, NULL);
  GstStructure *s = gst_structure_new("GstMessageHaveContext", "context", gst_context_get_type(), context, NULL);
  gst_context_unref(context);
  return gst_message_new_custom(GST_MESSAGE_HAVE_CONTEXT, src, s);
}

void gst_message_parse_have_context(GstMessage *message, GstContext **context)
{
  g_return_if_fail(message && message->type == GST_MESSAGE_HAVE_CONTEXT);
  const GValue *v = gst_structure_get_value(gst_message_get_structure(message), "context");
  if (context) *context = G_VALUE_HOLDS(v, gst_context_get_type()) ? g_value_dup_boxed(v) : NULL;
}

GstMessage *gst_message_new_need_context(GstObject *src, const gchar *type)
{
  g_return_val_if_fail(type && *type, NULL);
  GstStructure *s = gst_structure_new("GstMessageNeedContext", "context-type", G_TYPE_STRING, type, NULL);
  return gst_message_new_custom(GST_MESSAGE_NEED_CONTEXT, src, s);
}

gboolean gst_message_parse_context_type(GstMessage *m, const gchar **type)
{
  g_return_val_if_fail(m && m->type == GST_MESSAGE_NEED_CONTEXT, FALSE);
  const gchar *name = gst_structure_get_string(gst_message_get_structure(m), "context-type");
  if (type) *type = name;
  return name != NULL;
}

GstMessage *gst_message_new_request_state(GstObject *src, GstState state)
{
  GstStructure *s = gst_structure_new("GstMessageRequestState", "new-state", gst_state_get_type(), state, NULL);
  return gst_message_new_custom(GST_MESSAGE_REQUEST_STATE, src, s);
}

void gst_message_parse_request_state(GstMessage *m, GstState *state)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_REQUEST_STATE);
  const GValue *v = gst_structure_get_value(gst_message_get_structure(m), "new-state");
  if (state && G_VALUE_HOLDS(v, gst_state_get_type())) *state = g_value_get_enum(v);
}

GstMessage *gst_message_new_buffering(GstObject *src, gint percent)
{
  g_return_val_if_fail(percent >= 0 && percent <= 100, NULL);
  GstStructure *s = gst_structure_new("GstMessageBuffering", "buffer-percent", G_TYPE_INT, percent,
                                     "buffering-mode", gst_buffering_mode_get_type(), GST_BUFFERING_STREAM,
                                     "avg-in-rate", G_TYPE_INT, -1, "avg-out-rate", G_TYPE_INT, -1,
                                     "buffering-left", G_TYPE_INT64, (gint64)-1, NULL);
  return gst_message_new_custom(GST_MESSAGE_BUFFERING, src, s);
}

static gint message_int(const GstStructure *s, const gchar *key)
{
  const GValue *v = gst_structure_get_value(s, key);
  return G_VALUE_HOLDS_INT(v) ? g_value_get_int(v) : -1;
}

void gst_message_parse_buffering(GstMessage *m, gint *percent)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_BUFFERING);
  if (percent) *percent = message_int(gst_message_get_structure(m), "buffer-percent");
}

void gst_message_set_buffering_stats(GstMessage *m, GstBufferingMode mode, gint avg_in, gint avg_out, gint64 left)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_BUFFERING);
  GstStructure *s = ((Message *)m)->structure;
  gst_structure_set(s, "buffering-mode", gst_buffering_mode_get_type(), mode,
                    "avg-in-rate", G_TYPE_INT, avg_in, "avg-out-rate", G_TYPE_INT, avg_out,
                    "buffering-left", G_TYPE_INT64, left, NULL);
}

void gst_message_parse_buffering_stats(GstMessage *m, GstBufferingMode *mode, gint *avg_in, gint *avg_out, gint64 *left)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_BUFFERING);
  const GstStructure *s = gst_message_get_structure(m);
  const GValue *v;
  if (mode && (v = gst_structure_get_value(s, "buffering-mode")) && G_VALUE_HOLDS(v, gst_buffering_mode_get_type())) {
    *mode = g_value_get_enum(v);
  }
  if (avg_in) *avg_in = message_int(s, "avg-in-rate");
  if (avg_out) *avg_out = message_int(s, "avg-out-rate");
  if (left) {
    v = gst_structure_get_value(s, "buffering-left");
    *left = G_VALUE_HOLDS_INT64(v) ? g_value_get_int64(v) : -1;
  }
}

GstMessage *gst_message_new_progress(GstObject *src, GstProgressType type, const gchar *code, const gchar *text)
{
  g_return_val_if_fail(code && text && type >= GST_PROGRESS_TYPE_START && type <= GST_PROGRESS_TYPE_ERROR, NULL);
  gint percent = type >= GST_PROGRESS_TYPE_COMPLETE ? 100 : 0;
  GstStructure *s = gst_structure_new("GstMessageProgress", "type", gst_progress_type_get_type(), type,
                                     "code", G_TYPE_STRING, code, "text", G_TYPE_STRING, text,
                                     "percent", G_TYPE_INT, percent, "timeout", G_TYPE_INT, -1, NULL);
  return gst_message_new_custom(GST_MESSAGE_PROGRESS, src, s);
}

void gst_message_parse_progress(GstMessage *m, GstProgressType *type, gchar **code, gchar **text)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_PROGRESS);
  const GstStructure *s = gst_message_get_structure(m);
  const GValue *v = gst_structure_get_value(s, "type");
  if (type && G_VALUE_HOLDS(v, gst_progress_type_get_type())) *type = g_value_get_enum(v);
  if (code) *code = g_strdup(gst_structure_get_string(s, "code"));
  if (text) *text = g_strdup(gst_structure_get_string(s, "text"));
}

GstMessage *gst_message_new_new_clock(GstObject *src, GstClock *clock)
{
  g_return_val_if_fail(G_TYPE_CHECK_INSTANCE_TYPE(clock, GST_TYPE_CLOCK), NULL);
  GstStructure *s = gst_structure_new("GstMessageNewClock", "clock", GST_TYPE_CLOCK, clock, NULL);
  return gst_message_new_custom(GST_MESSAGE_NEW_CLOCK, src, s);
}

void gst_message_parse_new_clock(GstMessage *m, GstClock **clock)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_NEW_CLOCK);
  const GValue *v = gst_structure_get_value(gst_message_get_structure(m), "clock");
  if (clock) *clock = G_VALUE_HOLDS(v, GST_TYPE_CLOCK) ? g_value_get_object(v) : NULL;
}

GstMessage *gst_message_new_toc(GstObject *src, GstToc *toc, gboolean updated)
{
  g_return_val_if_fail(toc, NULL);
  GstStructure *s = gst_structure_new("GstMessageToc", "toc", gst_toc_get_type(), toc,
                                     "updated", G_TYPE_BOOLEAN, updated, NULL);
  return gst_message_new_custom(GST_MESSAGE_TOC, src, s);
}

void gst_message_parse_toc(GstMessage *m, GstToc **toc, gboolean *updated)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_TOC);
  const GstStructure *s = gst_message_get_structure(m);
  if (toc) {
    const GValue *v = gst_structure_get_value(s, "toc");
    *toc = G_VALUE_HOLDS(v, gst_toc_get_type()) ? g_value_dup_boxed(v) : NULL;
  }
  if (updated) {
    const GValue *v = gst_structure_get_value(s, "updated");
    *updated = G_VALUE_HOLDS_BOOLEAN(v) && g_value_get_boolean(v);
  }
}

GstMessage *gst_message_new_property_notify(GstObject *src, const gchar *name, GValue *value)
{
  g_return_val_if_fail(src && name && (!value || G_IS_VALUE(value)), NULL);
  GstStructure *s = gst_structure_new("GstMessagePropertyNotify", "property-name", G_TYPE_STRING, name, NULL);
  if (value) {
    structure_take_value(s, "property-value", value);
    g_free(value);
  }
  return gst_message_new_custom(GST_MESSAGE_PROPERTY_NOTIFY, src, s);
}

void gst_message_parse_property_notify(GstMessage *m, GstObject **object, const gchar **name, const GValue **value)
{
  g_return_if_fail(m && m->type == GST_MESSAGE_PROPERTY_NOTIFY);
  const GstStructure *s = gst_message_get_structure(m);
  if (object) *object = m->src;
  if (name) *name = gst_structure_get_string(s, "property-name");
  if (value) *value = gst_structure_get_value(s, "property-value");
}

const gchar *gst_message_type_get_name(GstMessageType type)
{
  for (const GFlagsValue *item = message_types; item->value_nick; item++) {
    if (item->value == (guint)type) return item->value_nick;
  }
  return "unknown";
}

const gchar *gst_element_state_get_name(GstState state)
{
  static const gchar *names[] = {"VOID_PENDING", "NULL", "READY", "PAUSED", "PLAYING"};
  return (guint)state < G_N_ELEMENTS(names) ? names[state] : "UNKNOWN";
}

const gchar *gst_state_get_name(GstState state)
{
  return gst_element_state_get_name(state);
}

static void bus_update_watch(GstBus *bus)
{
  if (bus->watch) g_source_set_ready_time(bus->watch, g_queue_is_empty(&bus->messages) ? -1 : 0);
}

static void bus_handler_unref(BusHandler *handler)
{
  if (handler && g_atomic_ref_count_dec(&handler->refs)) {
    if (handler->destroy) handler->destroy(handler->user);
    g_free(handler);
  }
}

void gst_bus_set_sync_handler(GstBus *bus, GstBusSyncHandler func, gpointer user, GDestroyNotify destroy)
{
  g_return_if_fail(bus);
  BusHandler *replacement = NULL;
  if (func) {
    replacement = g_new0(BusHandler, 1);
    g_atomic_ref_count_init(&replacement->refs);
    replacement->func = func;
    replacement->user = user;
    replacement->destroy = destroy;
  }
  g_mutex_lock(&bus->lock);
  BusHandler *old = bus->sync;
  bus->sync = replacement;
  g_mutex_unlock(&bus->lock);
  bus_handler_unref(old);
}

gboolean gst_bus_post(GstBus *bus, GstMessage *m)
{
  g_return_val_if_fail(bus && m, FALSE);
  g_mutex_lock(&bus->lock);
  gboolean accepted = !bus->flushing;
  BusHandler *handler = accepted ? bus->sync : NULL;
  if (handler) g_atomic_ref_count_inc(&handler->refs);
  g_mutex_unlock(&bus->lock);

  if (!accepted) {
    gst_message_unref(m);
    return FALSE;
  }
  GstBusSyncReply reply = GST_BUS_PASS;
  if (handler) {
    reply = handler->func(bus, m, handler->user);
    bus_handler_unref(handler);
  }
  if (reply == GST_BUS_DROP) return TRUE;

  Message *msg = (Message *)m;
  g_mutex_lock(&bus->lock);
  accepted = !bus->flushing;
  if (accepted) {
    if (reply == GST_BUS_ASYNC) {
      g_mutex_lock(&m->lock);
      msg->async_waiting = TRUE;
      g_mutex_unlock(&m->lock);
    }
    g_queue_push_tail(&bus->messages, m);
    bus_update_watch(bus);
    g_cond_broadcast(&bus->changed);
  }
  g_mutex_unlock(&bus->lock);

  if (accepted && reply == GST_BUS_ASYNC) {
    g_mutex_lock(&m->lock);
    while (msg->async_waiting) g_cond_wait(&m->cond, &m->lock);
    g_mutex_unlock(&m->lock);
    gst_message_unref(m);
  } else if (!accepted) {
    gst_message_unref(m);
  }
  return accepted;
}

gboolean gst_bus_have_pending(GstBus *bus)
{
  g_mutex_lock(&bus->lock);
  gboolean pending = !g_queue_is_empty(&bus->messages);
  g_mutex_unlock(&bus->lock);
  return pending;
}

GstMessage *gst_bus_peek(GstBus *bus)
{
  g_mutex_lock(&bus->lock);
  GstMessage *m = g_queue_peek_head(&bus->messages);
  if (m) gst_message_ref(m);
  g_mutex_unlock(&bus->lock);
  return m;
}

GstMessage *gst_bus_timed_pop_filtered(GstBus *bus, GstClockTime timeout, GstMessageType types)
{
  gint64 deadline = g_get_monotonic_time() + (gint64)(timeout / 1000);
  g_mutex_lock(&bus->lock);
  while (!bus->flushing) {
    GstMessage *m = g_queue_pop_head(&bus->messages);
    if (m) {
      bus_update_watch(bus);
      g_mutex_unlock(&bus->lock);
      guint match = m->type & GST_MESSAGE_EXTENDED ? (guint)GST_MESSAGE_EXTENDED : (guint)m->type;
      if (match & types) return m;
      gst_message_unref(m);
      g_mutex_lock(&bus->lock);
      continue;
    }
    if (!timeout) break;
    if (timeout == GST_CLOCK_TIME_NONE) g_cond_wait(&bus->changed, &bus->lock);
    else if (!g_cond_wait_until(&bus->changed, &bus->lock, deadline)) break;
  }
  g_mutex_unlock(&bus->lock);
  return NULL;
}

GstMessage *gst_bus_timed_pop(GstBus *bus, GstClockTime timeout)
{
  return gst_bus_timed_pop_filtered(bus, timeout, GST_MESSAGE_ANY);
}
GstMessage *gst_bus_pop(GstBus *bus)
{
  return gst_bus_timed_pop(bus, 0);
}
GstMessage *gst_bus_pop_filtered(GstBus *bus, GstMessageType types)
{
  return gst_bus_timed_pop_filtered(bus, 0, types);
}

void gst_bus_set_flushing(GstBus *bus, gboolean flushing)
{
  GQueue discarded = G_QUEUE_INIT;
  g_mutex_lock(&bus->lock);
  bus->flushing = !!flushing;
  if (flushing) {
    discarded = bus->messages;
    g_queue_init(&bus->messages);
  }
  bus_update_watch(bus);
  g_cond_broadcast(&bus->changed);
  g_mutex_unlock(&bus->lock);
  g_queue_clear_full(&discarded, (GDestroyNotify)gst_message_unref);
}

typedef struct {
  GSource source;
  GstBus *bus;
} BusWatch;

static gboolean watch_dispatch(GSource *source, GSourceFunc callback, gpointer user)
{
  GstBus *bus = ((BusWatch *)source)->bus;
  g_autoptr(GstMessage) m = gst_bus_pop(bus);
  return callback ? (!m || ((GstBusFunc)(void (*)(void))callback)(bus, m, user)) : G_SOURCE_REMOVE;
}

static void watch_finalize(GSource *source)
{
  GstBus *bus = ((BusWatch *)source)->bus;
  g_mutex_lock(&bus->lock);
  if (bus->watch == source) {
    bus->watch = NULL;
    bus->signal_watch_refs = 0;
  }
  g_mutex_unlock(&bus->lock);
  g_object_unref(bus);
}

GSource *gst_bus_create_watch(GstBus *bus)
{
  static GSourceFuncs funcs = {.dispatch = watch_dispatch, .finalize = watch_finalize};
  g_mutex_lock(&bus->lock);
  GSource *source = NULL;
  if (!bus->watch || g_source_is_destroyed(bus->watch)) {
    source = g_source_new(&funcs, sizeof(BusWatch));
    ((BusWatch *)source)->bus = g_object_ref(bus);
    bus->watch = source;
    bus_update_watch(bus);
  }
  g_mutex_unlock(&bus->lock);
  return source;
}

guint gst_bus_add_watch_full(GstBus *bus, gint priority, GstBusFunc callback, gpointer user, GDestroyNotify notify)
{
  g_autoptr(GSource) source = gst_bus_create_watch(bus);
  if (!source) return 0;
  g_source_set_priority(source, priority);
  g_source_set_callback(source, G_SOURCE_FUNC(callback), user, notify);
  return g_source_attach(source, g_main_context_get_thread_default());
}

guint gst_bus_add_watch(GstBus *bus, GstBusFunc callback, gpointer user)
{
  return gst_bus_add_watch_full(bus, G_PRIORITY_DEFAULT, callback, user, NULL);
}

gboolean gst_bus_remove_watch(GstBus *bus)
{
  g_mutex_lock(&bus->lock);
  GSource *source = bus->watch ? g_source_ref(bus->watch) : NULL;
  g_mutex_unlock(&bus->lock);
  if (!source) return FALSE;
  g_source_destroy(source);
  g_source_unref(source);
  return TRUE;
}

gboolean gst_bus_async_signal_func(GstBus *bus, GstMessage *m, gpointer user)
{
  (void)user;
  g_signal_emit(bus, bus_message_signal, g_quark_from_string(GST_MESSAGE_TYPE_NAME(m)), m);
  return G_SOURCE_CONTINUE;
}

void gst_bus_add_signal_watch_full(GstBus *bus, gint priority)
{
  g_mutex_lock(&bus->lock);
  if (bus->signal_watch_refs) {
    bus->signal_watch_refs++;
    g_mutex_unlock(&bus->lock);
    return;
  }
  g_mutex_unlock(&bus->lock);
  g_autoptr(GSource) source = gst_bus_create_watch(bus);
  if (!source) return;
  g_source_set_priority(source, priority);
  g_source_set_callback(source, G_SOURCE_FUNC(gst_bus_async_signal_func), NULL, NULL);
  g_mutex_lock(&bus->lock);
  bus->signal_watch_refs = 1;
  g_mutex_unlock(&bus->lock);
  g_source_attach(source, g_main_context_get_thread_default());
}

void gst_bus_add_signal_watch(GstBus *bus)
{
  gst_bus_add_signal_watch_full(bus, G_PRIORITY_DEFAULT);
}

void gst_bus_remove_signal_watch(GstBus *bus)
{
  g_mutex_lock(&bus->lock);
  GSource *source = NULL;
  if (bus->signal_watch_refs && --bus->signal_watch_refs == 0 && bus->watch) {
    source = g_source_ref(bus->watch);
  }
  g_mutex_unlock(&bus->lock);
  if (source) {
    g_source_destroy(source);
    g_source_unref(source);
  }
}

typedef enum { FILE_SOURCE, FILE_SINK, FAKE_SINK, IDENTITY, IMAGE_DECODE, IMAGE_ENCODE, AUDIO_DECODE, AUDIO_ENCODE, VIDEO_DECODE, VIDEO_ENCODE } Operation;
typedef union {
  int (*image_decode)(const guint8 *, gsize, cats_image *);
  int (*image_encode)(const cats_image *, const cats_options *, guint8 **, gsize *);
  int (*audio_decode)(const guint8 *, gsize, cats_audio *);
  int (*audio_encode)(const cats_audio *, const cats_options *, guint8 **, gsize *);
  int (*video_decode)(const guint8 *, gsize, cats_video *);
  int (*video_encode)(const cats_video *, const cats_options *, guint8 **, gsize *);
} Codec;
typedef struct Factory {
  const char *name;
  Operation op;
  Codec codec;
} Factory;

/* AV1 in an IVF container: 32-byte header, then [u32 size][u64 pts][temporal unit]. */
static int av1_ivf_decode(const uint8_t *src, size_t n, cats_video *out)
{
  struct cats_av1_decoder *dec = NULL;
  size_t pos = 32, count = 0, cap = 0, fb = 0;
  uint8_t *buf = NULL;
  unsigned w = 0, h = 0;
  int r = CATS_OK;
  if (n < 32 || memcmp(src, "DKIF", 4) || memcmp(src + 8, "AV01", 4)) return CATS_ERR_FORMAT;
  memset(out, 0, sizeof *out);
  out->fps_num = src[16] | src[17] << 8 | src[18] << 16 | (uint32_t)src[19] << 24;
  out->fps_den = src[20] | src[21] << 8 | src[22] << 16 | (uint32_t)src[23] << 24;
  if (!out->fps_num || !out->fps_den) { out->fps_num = 30; out->fps_den = 1; }
  if (cats_packet_av1_open(&dec, NULL, 0)) return CATS_ERR_NOMEM;
  while (pos + 12 <= n && r == CATS_OK) {
    size_t sz = src[pos] | src[pos + 1] << 8 | src[pos + 2] << 16 | (size_t)src[pos + 3] << 24;
    cats_image im;
    int dr;
    pos += 12;
    if (sz > n - pos) { r = CATS_ERR_DECODE; break; }
    memset(&im, 0, sizeof im);
    dr = cats_packet_av1_decode(dec, src + pos, sz, &im);
    pos += sz;
    if (dr == 1) continue;
    if (dr) { r = CATS_ERR_DECODE; break; }
    if (!w) { w = im.width; h = im.height; fb = (size_t)w * h * 4; }
    else if (im.width != w || im.height != h) { cats_image_free(&im); r = CATS_ERR_UNSUPPORTED; break; }
    if (count == cap) {
      uint8_t *nb;
      cap = cap ? cap * 2 : 8;
      nb = (uint8_t *)realloc(buf, cap * fb);
      if (!nb) { cats_image_free(&im); r = CATS_ERR_NOMEM; break; }
      buf = nb;
    }
    memcpy(buf + count * fb, im.rgba, fb);
    count++;
    cats_image_free(&im);
  }
  cats_packet_av1_close(dec);
  if (r == CATS_OK && !count) r = CATS_ERR_DECODE;
  if (r) { free(buf); return r; }
  out->width = w; out->height = h; out->frames = count; out->rgba = buf;
  return CATS_OK;
}

static int hevc_video_decode(const uint8_t *src, size_t n, cats_video *out)
{
  int r = cats_shared_hevc_mov_decode(src, n, out);
  if (r == CATS_ERR_FORMAT) r = cats_shared_hevc_video_decode(src, n, out);
  return r;
}

#define IMAGE_DEC(element, codec) {element, IMAGE_DECODE, {.image_decode = cats_shared_##codec##_decode}}
#define IMAGE_ENC(element, codec) {element, IMAGE_ENCODE, {.image_encode = cats_shared_##codec##_encode}}
#define AUDIO_DEC(element, codec) {element, AUDIO_DECODE, {.audio_decode = cats_shared_##codec##_decode}}
#define AUDIO_ENC(element, codec) {element, AUDIO_ENCODE, {.audio_encode = cats_shared_##codec##_encode}}
#define VIDEO_DEC(element, codec) {element, VIDEO_DECODE, {.video_decode = cats_shared_##codec##_decode}}
#define VIDEO_ENC(element, codec) {element, VIDEO_ENCODE, {.video_encode = cats_shared_##codec##_encode}}
static const Factory factories[] = {
  {"filesrc", FILE_SOURCE, {0}}, {"filesink", FILE_SINK, {0}}, {"fakesink", FAKE_SINK, {0}},
  {"identity", IDENTITY, {0}}, IMAGE_DEC("pngdec", png), IMAGE_ENC("pngenc", png),
  IMAGE_DEC("jpegdec", jpeg), IMAGE_ENC("jpegenc", jpeg), AUDIO_DEC("wavparse", wav),
  AUDIO_ENC("wavenc", wav), AUDIO_DEC("flacdec", flac), AUDIO_ENC("flacenc", flac),
  IMAGE_DEC("bmpdec", bmp), IMAGE_ENC("bmpenc", bmp), IMAGE_DEC("gifdec", gif), IMAGE_ENC("gifenc", gif),
  IMAGE_DEC("tiffdec", tiff), IMAGE_ENC("tiffenc", tiff), IMAGE_DEC("webpdec", webp), IMAGE_ENC("webpenc", webp),
  IMAGE_DEC("pnmdec", pnm), IMAGE_ENC("pnmenc", pnm), IMAGE_DEC("tgadec", tga), IMAGE_ENC("tgaenc", tga),
  IMAGE_DEC("jp2kdecimage", jpeg2000), IMAGE_ENC("jp2kenc", jpeg2000),
  AUDIO_DEC("wavpackparse", wavpack), AUDIO_ENC("wavpackenc", wavpack),
  AUDIO_DEC("vorbisdec", vorbis), AUDIO_ENC("vorbisenc", vorbis),
  AUDIO_DEC("mpg123audiodec", mp3), AUDIO_ENC("lamemp3enc", mp3),
  AUDIO_DEC("faad", aac), AUDIO_ENC("avenc_aac", aac), AUDIO_DEC("alacdec", alac), AUDIO_ENC("avenc_alac", alac),
  AUDIO_DEC("ttadec", tta), AUDIO_ENC("ttaenc", tta),
  IMAGE_DEC("jxldec", jxl), IMAGE_ENC("jxlenc", jxl), IMAGE_DEC("qoidec", qoi), IMAGE_ENC("qoienc", qoi),
  IMAGE_DEC("ddsdec", dds), IMAGE_ENC("ddsenc", dds), IMAGE_DEC("hdrdec", hdr), IMAGE_ENC("hdrenc", hdr),
  IMAGE_DEC("exrdec", exr), IMAGE_ENC("exrenc", exr),
  IMAGE_DEC("avifdec", avif), IMAGE_DEC("heifdec", heic), IMAGE_DEC("dngdec", dng), IMAGE_DEC("rawdec", raw),
  VIDEO_DEC("avdec_h264", h264), {"avdec_h265", VIDEO_DECODE, {.video_decode = hevc_video_decode}},
  {"avdec_av1", VIDEO_DECODE, {.video_decode = av1_ivf_decode}}, {"dav1ddec", VIDEO_DECODE, {.video_decode = av1_ivf_decode}},
  VIDEO_DEC("avdec_huffyuv", huffyuv),
  VIDEO_DEC("avdec_utvideo", utvideo), VIDEO_DEC("avdec_qtrle", qtrle),
  VIDEO_ENC("y4menc", y4m),
  AUDIO_DEC("cafparse", caf), AUDIO_ENC("cafenc", caf), AUDIO_DEC("qoadec", qoa), AUDIO_ENC("qoaenc", qoa),
  AUDIO_DEC("a52dec", ac3), AUDIO_ENC("avenc_ac3", ac3), AUDIO_DEC("avdec_eac3", eac3), AUDIO_ENC("avenc_eac3", eac3)
};
#undef IMAGE_DEC
#undef IMAGE_ENC
#undef AUDIO_DEC
#undef AUDIO_ENC
#undef VIDEO_DEC
#undef VIDEO_ENC

GstElement *gst_element_factory_make(const gchar *factory, const gchar *name)
{
  for (guint i = 0; i < G_N_ELEMENTS(factories); i++) {
    if (!g_strcmp0(factory, factories[i].name)) {
      g_autofree gchar *generated = name ? NULL : g_strdup_printf("%s%d", factory, g_atomic_int_add(&names, 1));
      GstElement *e = g_object_new(GST_TYPE_ELEMENT, "name", name ? name : generated, NULL);
      e->factory = &factories[i];
      return e;
    }
  }
  return NULL;
}

static void pad_finalize(GObject *object)
{
  g_weak_ref_clear(&((GstPad *)object)->owner);
  G_OBJECT_CLASS(gst_pad_parent_class)->finalize(object);
}

static void gst_pad_class_init(GstPadClass *klass) { G_OBJECT_CLASS(klass)->finalize = pad_finalize; }
static void gst_pad_init(GstPad *pad) { g_weak_ref_init(&pad->owner, NULL); }

GstPad *gst_pad_new(const gchar *name, GstPadDirection direction)
{
  g_return_val_if_fail(direction == GST_PAD_SRC || direction == GST_PAD_SINK, NULL);
  GstPad *pad = g_object_new(gst_pad_get_type(), "name", name, NULL);
  pad->direction = direction;
  return pad;
}

GstPadDirection gst_pad_get_direction(GstPad *pad) { return pad ? pad->direction : GST_PAD_UNKNOWN; }

GstElement *gst_pad_get_parent_element(GstPad *pad)
{
  return pad ? g_weak_ref_get(&pad->owner) : NULL;
}

GstPad *gst_element_get_static_pad(GstElement *element, const gchar *name)
{
  if (!element || !element->factory || !name) return NULL;
  Operation op = element->factory->op;
  GstPad **slot;
  GstPadDirection direction;
  if (!strcmp(name, "src") && op != FILE_SINK && op != FAKE_SINK) {
    direction = GST_PAD_SRC;
    slot = &element->src_pad;
  } else if (!strcmp(name, "sink") && op != FILE_SOURCE) {
    direction = GST_PAD_SINK;
    slot = &element->sink_pad;
  } else {
    return NULL;
  }
  GstObject *object = GST_OBJECT(element);
  g_mutex_lock(&object->lock);
  if (!*slot) {
    *slot = gst_object_ref_sink(gst_pad_new(name, direction));
    g_weak_ref_set(&(*slot)->owner, element);
    GST_OBJECT(*slot)->parent = object;
  }
  GstPad *pad = gst_object_ref(*slot);
  g_mutex_unlock(&object->lock);
  return pad;
}

GstPad *gst_pad_get_peer(GstPad *pad)
{
  g_autoptr(GstElement) parent = gst_pad_get_parent_element(pad);
  if (!parent) return NULL;
  gboolean forward = pad->direction == GST_PAD_SRC;
  g_autoptr(GstElement) peer = g_weak_ref_get(forward ? &parent->next : &parent->previous);
  return peer ? gst_element_get_static_pad(peer, forward ? "sink" : "src") : NULL;
}

gboolean gst_pad_is_linked(GstPad *pad)
{
  g_autoptr(GstPad) peer = gst_pad_get_peer(pad);
  return peer != NULL;
}

GstPadLinkReturn gst_pad_link(GstPad *src, GstPad *sink)
{
  if (!src || !sink || src->direction != GST_PAD_SRC || sink->direction != GST_PAD_SINK) {
    return GST_PAD_LINK_WRONG_DIRECTION;
  }
  g_autoptr(GstElement) from = gst_pad_get_parent_element(src);
  g_autoptr(GstElement) to = gst_pad_get_parent_element(sink);
  if (!from || !to) return GST_PAD_LINK_WRONG_HIERARCHY;
  if (gst_pad_is_linked(src) || gst_pad_is_linked(sink)) return GST_PAD_LINK_WAS_LINKED;
  return gst_element_link(from, to) ? GST_PAD_LINK_OK : GST_PAD_LINK_REFUSED;
}

gboolean gst_pad_unlink(GstPad *src, GstPad *sink)
{
  if (!src || !sink || src->direction != GST_PAD_SRC || sink->direction != GST_PAD_SINK) return FALSE;
  g_autoptr(GstPad) peer = gst_pad_get_peer(src);
  if (peer != sink) return FALSE;
  g_autoptr(GstElement) from = gst_pad_get_parent_element(src);
  g_autoptr(GstElement) to = gst_pad_get_parent_element(sink);
  if (!from || !to) return FALSE;
  gst_element_unlink(from, to);
  return TRUE;
}

GType gst_event_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    _gst_event_type = g_boxed_type_register_static("GstEvent", (GBoxedCopyFunc)gst_mini_object_ref,
                                                   (GBoxedFreeFunc)gst_mini_object_unref);
    g_once_init_leave(&type, _gst_event_type);
  }
  return type;
}

static void event_free(GstMiniObject *object) { g_free(object); }

static GstMiniObject *event_copy(const GstMiniObject *object)
{
  const GstEvent *event = (const GstEvent *)object;
  GstEvent *copy = gst_event_new_eos();
  copy->type = event->type;
  copy->seqnum = event->seqnum;
  copy->timestamp = event->timestamp;
  return &copy->mini_object;
}

GstEvent *gst_event_new_eos(void)
{
  GstEvent *event = g_new0(GstEvent, 1);
  event->mini_object = (GstMiniObject){.type = gst_event_get_type(), .refcount = 1, .copy = event_copy, .free = event_free};
  event->type = GST_EVENT_EOS;
  event->timestamp = GST_CLOCK_TIME_NONE;
  do {
    event->seqnum = g_atomic_int_add(&sequence, 1) + 1u;
  } while (!event->seqnum);
  return event;
}

GstEvent *gst_event_ref(GstEvent *event)
{
  return (GstEvent *)gst_mini_object_ref(GST_MINI_OBJECT(event));
}

void gst_event_unref(GstEvent *event) { gst_mini_object_unref(GST_MINI_OBJECT(event)); }
guint32 gst_event_get_seqnum(GstEvent *event) { return event ? event->seqnum : 0; }

void gst_event_set_seqnum(GstEvent *event, guint32 seqnum)
{
  g_return_if_fail(event && seqnum);
  event->seqnum = seqnum;
}

const gchar *gst_event_type_get_name(GstEventType type)
{
  return type == GST_EVENT_EOS ? "eos" : "unknown";
}

static GstPipeline *element_pipeline(GstElement *element)
{
  if (GST_IS_PIPELINE(element)) return gst_object_ref(element);
  g_autoptr(GstElement) parent = g_weak_ref_get(&element->up);
  return parent && GST_IS_PIPELINE(parent) ? gst_object_ref(parent) : NULL;
}

gboolean gst_element_send_event(GstElement *element, GstEvent *event)
{
  g_return_val_if_fail(GST_IS_ELEMENT(element) && event, FALSE);
  guint32 seqnum = event->seqnum;
  GstEventType type = event->type;
  gst_event_unref(event);
  if (type != GST_EVENT_EOS) return FALSE;
  g_autoptr(GstElement) parent = GST_ELEMENT(element_pipeline(element));
  if (!parent) return FALSE;
  GstPipeline *p = GST_PIPELINE(parent);
  g_rec_mutex_lock(&p->lock);
  gboolean accepted = GST_ELEMENT(p)->state >= GST_STATE_PAUSED;
  if (accepted && !p->eos) p->requested_eos = seqnum;
  g_rec_mutex_unlock(&p->lock);
  return accepted;
}

static gint64 element_file_size(GstElement *element)
{
  GstObject *object = GST_OBJECT(element);
  g_mutex_lock(&object->lock);
  gchar *location = g_strdup(element->location);
  g_mutex_unlock(&object->lock);
  GStatBuf st;
  gboolean ok = location && g_stat(location, &st) == 0 && S_ISREG(st.st_mode);
  g_free(location);
  return ok ? st.st_size : -1;
}

gboolean gst_element_query_duration(GstElement *element, GstFormat format, gint64 *duration)
{
  g_return_val_if_fail(GST_IS_ELEMENT(element) && duration, FALSE);
  if (format != GST_FORMAT_BYTES) return FALSE;
  gint64 bytes = -1;
  if (GST_IS_PIPELINE(element)) {
    GstPipeline *pipeline = GST_PIPELINE(element);
    g_rec_mutex_lock(&pipeline->lock);
    GstBin *bin = GST_BIN(pipeline);
    for (guint i = 0; i < bin->children->len; i++) {
      GstElement *child = g_ptr_array_index(bin->children, i);
      if (child->factory && child->factory->op == FILE_SOURCE) {
        if (bytes >= 0) {
          bytes = -1;
          break;
        }
        bytes = element_file_size(child);
        if (bytes < 0) break;
      }
    }
    g_rec_mutex_unlock(&pipeline->lock);
  } else if (element->factory && element->factory->op == FILE_SOURCE) {
    bytes = element_file_size(element);
  }
  if (bytes < 0) return FALSE;
  *duration = bytes;
  return TRUE;
}

gboolean gst_element_query_position(GstElement *element, GstFormat format, gint64 *position)
{
  g_return_val_if_fail(GST_IS_ELEMENT(element) && position, FALSE);
  if (format != GST_FORMAT_BYTES ||
      (!GST_IS_PIPELINE(element) && (!element->factory || element->factory->op != FILE_SOURCE))) return FALSE;
  GstPipeline *p = element_pipeline(element);
  if (!p) return FALSE;
  g_rec_mutex_lock(&p->lock);
  gboolean active = GST_ELEMENT(p)->state >= GST_STATE_PAUSED;
  if (active) *position = p->bytes_read;
  g_rec_mutex_unlock(&p->lock);
  gst_object_unref(p);
  return active;
}

gboolean gst_bin_recalculate_latency(GstBin *bin)
{
  g_return_val_if_fail(bin && G_TYPE_CHECK_INSTANCE_TYPE(bin, GST_TYPE_BIN), FALSE);
  /* File-chain elements process synchronously and have no scheduled latency. */
  for (guint i = 0; i < bin->children->len; i++) {
    GstElement *child = g_ptr_array_index(bin->children, i);
    if (G_TYPE_CHECK_INSTANCE_TYPE(child, GST_TYPE_BIN)) {
      if (!gst_bin_recalculate_latency(GST_BIN(child))) return FALSE;
    } else if (!child->factory) {
      return FALSE;
    }
  }
  return TRUE;
}

static void object_notify(GObject *object, GParamSpec *spec)
{
  GObjectClass *parent_class = G_OBJECT_CLASS(gst_object_parent_class);
  if (parent_class->notify) parent_class->notify(object, spec);
  GstObject *leaf = GST_OBJECT(object);
  GPtrArray *visited = g_ptr_array_new_with_free_func(gst_object_unref);
  GQuark detail = g_quark_from_string(spec->name);
  for (GstObject *at = gst_object_ref(leaf); at; at = gst_object_get_parent(at)) {
    if (g_ptr_array_find(visited, at, NULL)) {
      gst_object_unref(at);
      break;
    }
    g_ptr_array_add(visited, at);
    g_signal_emit(at, object_deep_notify_signal, detail, leaf, spec);
  }
  g_ptr_array_unref(visited);
}

static void element_property_changed(GstElement *element, GstObject *source, GParamSpec *spec, gpointer watch_value)
{
  GValue *value = NULL;
  if (GPOINTER_TO_INT(watch_value) && spec->flags & G_PARAM_READABLE) {
    value = g_new0(GValue, 1);
    g_value_init(value, G_PARAM_SPEC_VALUE_TYPE(spec));
    g_object_get_property(G_OBJECT(source), spec->name, value);
  }
  gst_element_post_message(element, gst_message_new_property_notify(source, spec->name, value));
}

gulong gst_element_add_property_deep_notify_watch(GstElement *element, const gchar *name, gboolean include_value)
{
  g_return_val_if_fail(GST_IS_ELEMENT(element), 0);
  g_autofree gchar *signal = name ? g_strdup_printf("deep-notify::%s", name) : NULL;
  return g_signal_connect(element, signal ? signal : "deep-notify",
                          G_CALLBACK(element_property_changed), GINT_TO_POINTER(include_value));
}

void gst_element_remove_property_notify_watch(GstElement *element, gulong id)
{
  g_return_if_fail(GST_IS_ELEMENT(element));
  if (g_signal_handler_is_connected(element, id)) g_signal_handler_disconnect(element, id);
}

static void dot_collect(GstBin *bin, GPtrArray *nodes, GHashTable *seen)
{
  for (guint i = 0; i < bin->children->len; i++) {
    GstElement *e = g_ptr_array_index(bin->children, i);
    if (!g_hash_table_add(seen, e)) continue;
    g_ptr_array_add(nodes, gst_object_ref(e));
    if (G_TYPE_CHECK_INSTANCE_TYPE(e, GST_TYPE_BIN)) dot_collect(GST_BIN(e), nodes, seen);
  }
}

static void dot_node(GString *graph, GstElement *element, GstDebugGraphDetails details)
{
  g_autofree gchar *name = gst_object_get_name(GST_OBJECT(element));
  const gchar *kind = element->factory ? element->factory->name : G_OBJECT_TYPE_NAME(element);
  GString *label = g_string_new(kind);
  g_string_append_printf(label, "\n%s", name ? name : "");
  if (details & GST_DEBUG_GRAPH_SHOW_STATES) {
    GstState state = GST_STATE_NULL;
    gst_element_get_state(element, &state, NULL, 0);
    g_string_append_printf(label, "\n%s", gst_state_get_name(state));
  }
  if (details & (GST_DEBUG_GRAPH_SHOW_NON_DEFAULT_PARAMS | GST_DEBUG_GRAPH_SHOW_FULL_PARAMS)) {
    g_autofree gchar *path = NULL;
    gboolean sync;
    g_object_get(element, "location", &path, "sync", &sync, NULL);
    if (path) g_string_append_printf(label, "\nlocation=%s", path);
    if (!sync || (details & GST_DEBUG_GRAPH_SHOW_FULL_PARAMS)) {
      g_string_append_printf(label, "\nsync=%s", sync ? "true" : "false");
    }
  }
  g_autofree gchar *escaped = g_strescape(label->str, NULL);
  g_string_free(label, TRUE);
  g_string_append_printf(graph, "  n%" G_GUINTPTR_FORMAT " [label=\"%s\"];\n", (guintptr)element, escaped);
}

gchar *gst_debug_bin_to_dot_data(GstBin *bin, GstDebugGraphDetails details)
{
  g_return_val_if_fail(bin && G_TYPE_CHECK_INSTANCE_TYPE(bin, GST_TYPE_BIN), NULL);
  g_autoptr(GPtrArray) nodes = g_ptr_array_new_with_free_func(gst_object_unref);
  g_autoptr(GHashTable) seen = g_hash_table_new(g_direct_hash, g_direct_equal);
  g_hash_table_add(seen, bin);
  dot_collect(bin, nodes, seen);
  GString *graph = g_string_new("digraph pipeline {\n  rankdir=LR;\n  node [shape=box];\n");
  for (guint i = 0; i < nodes->len; i++) {
    GstElement *e = g_ptr_array_index(nodes, i);
    dot_node(graph, e, details);
    g_autoptr(GstElement) next = g_weak_ref_get(&e->next);
    if (next && g_hash_table_contains(seen, next)) {
      g_string_append_printf(graph, "  n%" G_GUINTPTR_FORMAT " -> n%" G_GUINTPTR_FORMAT ";\n",
                             (guintptr)e, (guintptr)next);
    }
  }
  g_string_append(graph, "}\n");
  return g_string_free(graph, FALSE);
}

static void debug_dot_write(GstBin *bin, GstDebugGraphDetails details, const gchar *name, gboolean stamp)
{
  const gchar *dir = g_getenv("GST_DEBUG_DUMP_DOT_DIR");
  if (!dir || !*dir || !name || !*name) return;
  g_autofree gchar *graph = gst_debug_bin_to_dot_data(bin, details);
  if (!graph) return;
  g_autofree gchar *basename = g_path_get_basename(name);
  g_autofree gchar *file = stamp ? g_strdup_printf("%" G_GUINT64_FORMAT "-%s.dot", gst_util_get_timestamp(), basename) :
                                 g_strdup_printf("%s.dot", basename);
  g_autofree gchar *path = g_build_filename(dir, file, NULL);
  g_file_set_contents(path, graph, -1, NULL);
}

void gst_debug_bin_to_dot_file(GstBin *bin, GstDebugGraphDetails details, const gchar *name)
{
  debug_dot_write(bin, details, name, FALSE);
}

void gst_debug_bin_to_dot_file_with_ts(GstBin *bin, GstDebugGraphDetails details, const gchar *name)
{
  debug_dot_write(bin, details, name, TRUE);
}

GstElement *gst_bin_get_by_name(GstBin *bin, const gchar *name)
{
  for (guint i = 0; i < bin->children->len; i++) {
    GstElement *e = g_ptr_array_index(bin->children, i);
    if (!g_strcmp0(GST_OBJECT(e)->name, name)) return g_object_ref(e);
  }
  return NULL;
}

gboolean gst_bin_add(GstBin *bin, GstElement *e)
{
  g_autoptr(GstElement) parent = g_weak_ref_get(&e->up);
  g_autoptr(GstElement) duplicate = gst_bin_get_by_name(bin, GST_OBJECT(e)->name);
  if (!e->factory || parent || duplicate || GST_ELEMENT(bin)->state > GST_STATE_READY) return FALSE;
  g_mutex_lock(&GST_OBJECT(e)->lock);
  GST_OBJECT(e)->parent = GST_OBJECT(bin);
  g_weak_ref_set(&e->up, bin);
  g_mutex_unlock(&GST_OBJECT(e)->lock);
  g_ptr_array_add(bin->children, g_object_ref_sink(e));
  return TRUE;
}

void gst_bin_add_many(GstBin *bin, GstElement *first, ...)
{
  va_list args;
  va_start(args, first);
  for (GstElement *e = first; e; e = va_arg(args, GstElement *)) gst_bin_add(bin, e);
  va_end(args);
}

gboolean gst_bin_remove(GstBin *bin, GstElement *e)
{
  g_autoptr(GstElement) parent = g_weak_ref_get(&e->up);
  if (parent != GST_ELEMENT(bin) || GST_ELEMENT(bin)->state > GST_STATE_READY) return FALSE;
  g_autoptr(GstElement) next = g_weak_ref_get(&e->next);
  g_autoptr(GstElement) previous = g_weak_ref_get(&e->previous);
  if (next) gst_element_unlink(e, next);
  if (previous) gst_element_unlink(previous, e);
  g_mutex_lock(&GST_OBJECT(e)->lock);
  GST_OBJECT(e)->parent = NULL;
  g_weak_ref_set(&e->up, NULL);
  g_mutex_unlock(&GST_OBJECT(e)->lock);
  return g_ptr_array_remove(bin->children, e);
}

gboolean gst_element_link(GstElement *src, GstElement *dst)
{
  if (src == dst || !src->factory || !dst->factory || src->factory->op == FAKE_SINK ||
      src->factory->op == FILE_SINK || dst->factory->op == FILE_SOURCE ||
      src->state > GST_STATE_READY || dst->state > GST_STATE_READY) return FALSE;
  g_autoptr(GstElement) from_bin = g_weak_ref_get(&src->up);
  g_autoptr(GstElement) to_bin = g_weak_ref_get(&dst->up);
  g_autoptr(GstElement) linked_to = g_weak_ref_get(&src->next);
  g_autoptr(GstElement) linked_from = g_weak_ref_get(&dst->previous);
  if (linked_to || linked_from || from_bin != to_bin) return FALSE;
  g_weak_ref_set(&src->next, dst);
  g_weak_ref_set(&dst->previous, src);
  return TRUE;
}

void gst_element_unlink(GstElement *src, GstElement *dst)
{
  g_autoptr(GstElement) next = g_weak_ref_get(&src->next);
  if (next == dst) {
    g_weak_ref_set(&src->next, NULL);
    g_weak_ref_set(&dst->previous, NULL);
  }
}

gboolean gst_element_link_many(GstElement *first, GstElement *second, ...)
{
  va_list args;
  va_start(args, second);
  gboolean linked = TRUE;
  for (GstElement *next = second; next; next = va_arg(args, GstElement *)) {
    if (!gst_element_link(first, next)) {
      linked = FALSE;
      break;
    }
    first = next;
  }
  va_end(args);
  return linked;
}

GstBus *gst_pipeline_get_bus(GstPipeline *p)
{
  return g_object_ref(p->bus);
}
GstBus *gst_element_get_bus(GstElement *e)
{
  if (GST_IS_PIPELINE(e)) return gst_pipeline_get_bus(GST_PIPELINE(e));
  g_autoptr(GstElement) parent = g_weak_ref_get(&e->up);
  return parent && GST_IS_PIPELINE(parent) ? gst_pipeline_get_bus(GST_PIPELINE(parent)) : NULL;
}

GstObject *gst_object_get_parent(GstObject *object)
{
  if (GST_IS_ELEMENT(object)) return g_weak_ref_get(&GST_ELEMENT(object)->up);
  if (G_TYPE_CHECK_INSTANCE_TYPE(object, GST_TYPE_PAD)) return GST_OBJECT(gst_pad_get_parent_element((GstPad *)object));
  return NULL;
}

gchar *gst_object_get_path_string(GstObject *object)
{
  g_return_val_if_fail(object, NULL);
  GPtrArray *parents = g_ptr_array_new_with_free_func(gst_object_unref);
  for (GstObject *entry = gst_object_ref(object); entry; entry = gst_object_get_parent(entry)) {
    if (g_ptr_array_find(parents, entry, NULL)) {
      gst_object_unref(entry);
      break;
    }
    g_ptr_array_add(parents, entry);
  }
  GString *path = g_string_new(NULL);
  for (guint i = parents->len; i > 0; i--) {
    GstObject *entry = g_ptr_array_index(parents, i - 1);
    g_autofree gchar *name = gst_object_get_name(entry);
    g_string_append_printf(path, "/%s:%s", G_OBJECT_TYPE_NAME(entry), name ? name : "");
  }
  g_ptr_array_unref(parents);
  return g_string_free(path, FALSE);
}

gboolean gst_element_post_message(GstElement *element, GstMessage *message)
{
  g_autoptr(GstBus) bus = gst_element_get_bus(element);
  if (bus) return gst_bus_post(bus, message);
  gst_message_unref(message);
  return FALSE;
}

typedef enum { ENCODED_BYTES, RAW_IMAGE, RAW_AUDIO, RAW_VIDEO } MediaType;
typedef struct {
  MediaType type;
  const guint8 *bytes;
  guint8 *encoded;
  gsize length;
  cats_image image;
  cats_audio audio;
  cats_video video;
} Media;

static int transcode(const Factory *f, Media *m)
{
  if (f->op == IDENTITY) return CATS_OK;
  guint8 *out = NULL;
  gsize length = 0;
  int result = CATS_ERR_ARG;
  switch (f->op) {
  case IMAGE_DECODE:
    if (m->type != ENCODED_BYTES) break;
    result = f->codec.image_decode(m->bytes, m->length, &m->image);
    if (result == CATS_OK) m->type = RAW_IMAGE;
    return result;
  case AUDIO_DECODE:
    if (m->type != ENCODED_BYTES) break;
    result = f->codec.audio_decode(m->bytes, m->length, &m->audio);
    if (result == CATS_OK) m->type = RAW_AUDIO;
    return result;
  case VIDEO_DECODE:
    if (m->type != ENCODED_BYTES) break;
    result = f->codec.video_decode(m->bytes, m->length, &m->video);
    if (result == CATS_OK) m->type = RAW_VIDEO;
    return result;
  case VIDEO_ENCODE:
    if (m->type == RAW_VIDEO) result = f->codec.video_encode(&m->video, NULL, &out, &length);
    break;
  case IMAGE_ENCODE:
    if (m->type == RAW_IMAGE) result = f->codec.image_encode(&m->image, NULL, &out, &length);
    break;
  case AUDIO_ENCODE:
    if (m->type == RAW_AUDIO) result = f->codec.audio_encode(&m->audio, NULL, &out, &length);
    break;
  default:
    break;
  }
  if (result == CATS_OK) {
    free(m->encoded);
    m->encoded = out;
    m->bytes = out;
    m->length = length;
    m->type = ENCODED_BYTES;
    cats_image_free(&m->image);
    cats_audio_free(&m->audio);
    cats_video_free(&m->video);
  }
  return result;
}

static GstMessage *run_pipeline(GstPipeline *p)
{
  if (p->requested_eos) {
    GstMessage *eos = gst_message_new_eos(GST_OBJECT(p));
    gst_message_set_seqnum(eos, p->requested_eos);
    p->requested_eos = 0;
    return eos;
  }
  GstBin *bin = GST_BIN(p);
  GstElement *src = NULL;
  guint sources = 0;
  for (guint i = 0; i < bin->children->len; i++) {
    GstElement *e = g_ptr_array_index(bin->children, i);
    if (e->factory && e->factory->op == FILE_SOURCE) {
      sources++;
      src = e;
    }
  }
  GstElement *reported = src;
  g_autoptr(GError) error = NULL;
  Media media = {0};
  g_autofree gchar *input = NULL;
  g_autoptr(GstElement) next = NULL;
  if (sources != 1 || !src->location || !*src->location) {
    g_set_error_literal(&error, GST_STREAM_ERROR, 1, "Pipeline requires one filesrc with a location");
    goto done;
  }
  if (!g_file_get_contents(src->location, &input, &media.length, &error)) goto done;
  if (media.length <= G_MAXINT64) p->bytes_read = (gint64)media.length;
  media.bytes = (const guint8 *)input;
  next = g_weak_ref_get(&src->next);
  guint count = 1;
  while (next && ++count <= bin->children->len) {
    reported = next;
    const Factory *f = next->factory;
    g_autoptr(GstElement) owner = g_weak_ref_get(&next->up);
    if (!f || owner != GST_ELEMENT(bin)) break;
    if (f->op == FILE_SINK || f->op == FAKE_SINK) {
      if (count != bin->children->len) break;
      if (f->op == FILE_SINK) {
        if (media.type != ENCODED_BYTES || !next->location || !*next->location) {
          g_set_error_literal(&error, GST_STREAM_ERROR, 1, "filesink requires encoded data and a location");
        } else if (g_file_set_contents(next->location, (const char *)media.bytes, media.length, &error)) {
          goto done;
        }
      }
      goto done;
    }
    if (transcode(f, &media) != CATS_OK) {
      g_set_error(&error, GST_STREAM_ERROR, 1, "Element %s could not convert the input", f->name);
      goto done;
    }
    GstElement *following = g_weak_ref_get(&next->next);
    g_object_unref(next);
    next = following;
  }
  g_set_error_literal(&error, GST_STREAM_ERROR, 1, "Pipeline must be one connected chain ending in a sink");

done:
  free(media.encoded);
  cats_image_free(&media.image);
  cats_audio_free(&media.audio);
  cats_video_free(&media.video);
  GstObject *origin = reported ? GST_OBJECT(reported) : GST_OBJECT(p);
  return error ? gst_message_new_error(origin, error, NULL) : gst_message_new_eos(GST_OBJECT(p));
}

static void element_commit_state(GstElement *element, GstState next, GstState pending)
{
  GstState old = element->state;
  if (old == next) return;
  element->state = next;
  if (next == GST_STATE_NULL) element_clear_transient_contexts(element);
  gst_element_post_message(element, gst_message_new_state_changed(GST_OBJECT(element), old, next, pending));
}

GstStateChangeReturn gst_element_set_state(GstElement *e, GstState state)
{
  if (!GST_IS_ELEMENT(e) || state < GST_STATE_NULL || state > GST_STATE_PLAYING) return GST_STATE_CHANGE_FAILURE;
  if (!GST_IS_PIPELINE(e)) {
    element_commit_state(e, state, GST_STATE_VOID_PENDING);
    return GST_STATE_CHANGE_SUCCESS;
  }
  GstPipeline *p = GST_PIPELINE(e);
  g_rec_mutex_lock(&p->lock);
  gst_bus_set_flushing(p->bus, state == GST_STATE_NULL);
  e->state_result = GST_STATE_CHANGE_SUCCESS;

  gint steps = (gint)state - (gint)e->state;
  gint direction = steps < 0 ? -1 : 1;
  guint remaining = (guint)ABS(steps);
  for (guint i = 0; i < remaining && e->state != state; i++) {
    GstState next = (GstState)((gint)e->state + direction);
    GstMessage *outcome = NULL;
    if (next <= GST_STATE_READY) {
      p->bytes_read = 0;
      p->eos = FALSE;
      p->requested_eos = 0;
    } else if (next == GST_STATE_PLAYING && !p->eos) {
      outcome = run_pipeline(p);
      if (outcome->type == GST_MESSAGE_ERROR) {
        e->state_result = GST_STATE_CHANGE_FAILURE;
        gst_bus_post(p->bus, outcome);
        break;
      }
      p->eos = TRUE;
      g_autoptr(GstClock) clock = gst_system_clock_obtain();
      gst_bus_post(p->bus, gst_message_new_new_clock(GST_OBJECT(p), clock));
    }

    GstBin *bin = GST_BIN(e);
    for (guint j = 0; j < bin->children->len; j++) {
      element_commit_state(g_ptr_array_index(bin->children, j), next, GST_STATE_VOID_PENDING);
    }
    element_commit_state(e, next, next == state ? GST_STATE_VOID_PENDING : state);
    if (outcome) gst_bus_post(p->bus, outcome);
  }
  GstStateChangeReturn result = e->state_result;
  g_rec_mutex_unlock(&p->lock);
  return result;
}

GstStateChangeReturn gst_element_get_state(GstElement *e, GstState *state, GstState *pending, GstClockTime timeout)
{
  (void)timeout;
  GstPipeline *p = GST_IS_PIPELINE(e) ? GST_PIPELINE(e) : NULL;
  if (p) g_rec_mutex_lock(&p->lock);
  if (state) *state = e->state;
  if (pending) *pending = GST_STATE_VOID_PENDING;
  GstStateChangeReturn result = e->state_result;
  if (p) g_rec_mutex_unlock(&p->lock);
  return result;
}

static gboolean parse_property(GstElement *e, gchar *option, GError **error)
{
  gchar *value = strchr(option, '=');
  if (!value) {
    g_set_error(error, GST_PARSE_ERROR, GST_PARSE_ERROR_SYNTAX, "Invalid element option: %s", option);
    return FALSE;
  }
  *value++ = 0;
  if (!strcmp(option, "location") || !strcmp(option, "name")) {
    g_object_set(e, option, value, NULL);
    return TRUE;
  }
  if (!strcmp(option, "sync")) {
    gboolean on = !g_ascii_strcasecmp(value, "true") || !strcmp(value, "1");
    if (on || !g_ascii_strcasecmp(value, "false") || !strcmp(value, "0")) {
      g_object_set(e, option, on, NULL);
      return TRUE;
    }
    g_set_error(error, GST_PARSE_ERROR, GST_PARSE_ERROR_COULD_NOT_SET_PROPERTY, "Invalid sync value: %s", value);
    return FALSE;
  }
  g_set_error(error, GST_PARSE_ERROR, GST_PARSE_ERROR_NO_SUCH_PROPERTY, "Unknown element property: %s", option);
  return FALSE;
}

static GstElement *parse_element(const char *text, GError **error)
{
  g_auto(GStrv) argv = NULL;
  g_autoptr(GError) cause = NULL;
  if (!g_shell_parse_argv(text, NULL, &argv, &cause)) {
    g_set_error_literal(error, GST_PARSE_ERROR, GST_PARSE_ERROR_SYNTAX, cause->message);
    return NULL;
  }
  g_autoptr(GstElement) e = gst_element_factory_make(argv[0], NULL);
  if (!e) {
    g_set_error(error, GST_PARSE_ERROR, GST_PARSE_ERROR_NO_SUCH_ELEMENT, "Unknown element: %s", argv[0]);
    return NULL;
  }
  for (gchar **arg = argv + 1; *arg; arg++) {
    if (!parse_property(e, *arg, error)) return NULL;
  }
  return g_steal_pointer(&e);
}

static const char *segment_end(const char *start)
{
  char quote = 0;
  for (; *start; start++) {
    if (*start == '\\' && quote != '\'' && start[1]) {
      start++;
    } else if (quote) {
      if (*start == quote) quote = 0;
    } else if (*start == '"' || *start == '\'') {
      quote = *start;
    } else if (*start == '!') {
      break;
    }
  }
  return start;
}

GstElement *gst_parse_launch(const gchar *text, GError **error)
{
  while (text && g_ascii_isspace(*text)) text++;
  if (!text || !*text) {
    g_set_error_literal(error, GST_PARSE_ERROR, GST_PARSE_ERROR_EMPTY, "Empty pipeline");
    return NULL;
  }
  g_autoptr(GstElement) pipeline = gst_pipeline_new(NULL);
  GstElement *last = NULL;
  while (TRUE) {
    const char *end = segment_end(text);
    g_autofree gchar *segment = g_strndup(text, end - text);
    GstElement *e = parse_element(segment, error);
    if (!e) return NULL;
    if (!*end && !last) return e;
    if (!gst_bin_add(GST_BIN(pipeline), e)) {
      gst_object_unref(e);
      g_set_error_literal(error, GST_PARSE_ERROR, GST_PARSE_ERROR_LINK, "Duplicate element name");
      return NULL;
    }
    if (last && !gst_element_link(last, e)) {
      g_set_error_literal(error, GST_PARSE_ERROR, GST_PARSE_ERROR_LINK, "Cannot link elements");
      return NULL;
    }
    if (!*end) break;
    last = e;
    text = end + 1;
  }
  return g_steal_pointer(&pipeline);
}

GstElement *gst_parse_launchv(const gchar **tokens, GError **error)
{
  g_autoptr(GString) text = g_string_new(NULL);
  for (const gchar **token = tokens; token && *token; token++) {
    g_autofree gchar *quoted = !strcmp(*token, "!") ? NULL : g_shell_quote(*token);
    g_string_append(text, quoted ? quoted : "!");
    g_string_append_c(text, ' ');
  }
  return gst_parse_launch(text->str, error);
}
