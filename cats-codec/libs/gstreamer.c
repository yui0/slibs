/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include "gst/gst.h"
#include "libcats/codec.h"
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
  GRecMutex lock;
};
typedef struct {
  GstBinClass parent;
} GstPipelineClass;
struct _GstBus {
  GstObject parent;
  GMutex lock;
  GCond changed;
  GQueue messages;
  gboolean flushing;
  GSource *watch;
  guint signal_watch_refs;
};
typedef struct {
  GstObjectClass parent;
} GstBusClass;

G_DEFINE_TYPE(GstObject, gst_object, G_TYPE_INITIALLY_UNOWNED)
G_DEFINE_TYPE(GstElement, gst_element, GST_TYPE_OBJECT)
G_DEFINE_TYPE(GstBin, gst_bin, GST_TYPE_ELEMENT)
G_DEFINE_TYPE(GstPipeline, gst_pipeline, GST_TYPE_BIN)
G_DEFINE_TYPE(GstBus, gst_bus, GST_TYPE_OBJECT)

static gint initialized, names, sequence;
static guint bus_message_signal;
GType _gst_message_type, _gst_mini_object_type;

gboolean gst_init_check(int *argc, char ***argv, GError **error)
{
  (void)argc;
  (void)argv;
  (void)error;
  gst_mini_object_get_type();
  gst_message_get_type();
  g_atomic_int_set(&initialized, TRUE);
  return TRUE;
}

void gst_init(int *argc, char ***argv)
{
  gst_init_check(argc, argv, NULL);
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
  type->finalize = object_finalize;
  type->get_property = object_get;
  type->set_property = object_set;
  g_object_class_install_property(type, 1, g_param_spec_string("name", "Name", "Object name", NULL,
                                  G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS));
}

static void element_finalize(GObject *object)
{
  GstElement *e = GST_ELEMENT(object);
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

GType gst_message_type_get_type(void)
{
  static gsize type;
  if (g_once_init_enter(&type)) {
    static const GFlagsValue values[] = {
      {GST_MESSAGE_EOS, "GST_MESSAGE_EOS", "eos"}, {GST_MESSAGE_ERROR, "GST_MESSAGE_ERROR", "error"},
      {GST_MESSAGE_WARNING, "GST_MESSAGE_WARNING", "warning"}, {GST_MESSAGE_INFO, "GST_MESSAGE_INFO", "info"},
      {GST_MESSAGE_STATE_CHANGED, "GST_MESSAGE_STATE_CHANGED", "state-changed"},
      {GST_MESSAGE_ASYNC_DONE, "GST_MESSAGE_ASYNC_DONE", "async-done"}, {GST_MESSAGE_ANY, "GST_MESSAGE_ANY", "any"},
      {0, NULL, NULL}
    };
    g_once_init_leave(&type, g_flags_register_static("GstMessageType", values));
  }
  return type;
}

typedef struct {
  GstMessage message;
  GError *error;
  gchar *debug;
} Message;

static void message_free(GstMiniObject *object)
{
  Message *m = (Message *)object;
  g_clear_object(&m->message.src);
  g_mutex_clear(&m->message.lock);
  g_cond_clear(&m->message.cond);
  g_clear_error(&m->error);
  g_free(m->debug);
  g_free(m);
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

GstMessage *gst_message_ref(GstMessage *message)
{
  return (GstMessage *)gst_mini_object_ref(&message->mini_object);
}
void gst_message_unref(GstMessage *message)
{
  gst_mini_object_unref(&message->mini_object);
}

static GstMessage *new_message(GstObject *src, GstMessageType type, const GError *error, const gchar *debug)
{
  Message *m = g_new0(Message, 1);
  m->message.mini_object.type = GST_TYPE_MESSAGE;
  m->message.mini_object.refcount = 1;
  m->message.mini_object.free = message_free;
  m->message.type = type;
  m->message.timestamp = GST_CLOCK_TIME_NONE;
  m->message.seqnum = g_atomic_int_add(&sequence, 1) + 1u;
  m->message.src = src ? g_object_ref(src) : NULL;
  g_mutex_init(&m->message.lock);
  g_cond_init(&m->message.cond);
  m->error = error ? g_error_copy(error) : NULL;
  m->debug = g_strdup(debug);
  return &m->message;
}

GstMessage *gst_message_new_eos(GstObject *src)
{
  return new_message(src, GST_MESSAGE_EOS, NULL, NULL);
}
GstMessage *gst_message_new_error(GstObject *src, GError *error, const gchar *debug)
{
  return new_message(src, GST_MESSAGE_ERROR, error, debug);
}

void gst_message_parse_error(GstMessage *message, GError **error, gchar **debug)
{
  Message *m = (Message *)message;
  if (error) *error = m->error ? g_error_copy(m->error) : NULL;
  if (debug) *debug = g_strdup(m->debug);
}

const gchar *gst_message_type_get_name(GstMessageType type)
{
  switch (type) {
  case GST_MESSAGE_EOS:
    return "eos";
  case GST_MESSAGE_ERROR:
    return "error";
  case GST_MESSAGE_WARNING:
    return "warning";
  case GST_MESSAGE_INFO:
    return "info";
  case GST_MESSAGE_STATE_CHANGED:
    return "state-changed";
  case GST_MESSAGE_ASYNC_DONE:
    return "async-done";
  default:
    return "unknown";
  }
}

const gchar *gst_element_state_get_name(GstState state)
{
  static const gchar *names[] = {"VOID_PENDING", "NULL", "READY", "PAUSED", "PLAYING"};
  return (guint)state < G_N_ELEMENTS(names) ? names[state] : "UNKNOWN";
}

static void bus_update_watch(GstBus *bus)
{
  if (bus->watch) g_source_set_ready_time(bus->watch, g_queue_is_empty(&bus->messages) ? -1 : 0);
}

gboolean gst_bus_post(GstBus *bus, GstMessage *m)
{
  g_mutex_lock(&bus->lock);
  gboolean accepted = !bus->flushing;
  if (accepted) {
    g_queue_push_tail(&bus->messages, m);
    bus_update_watch(bus);
    g_cond_broadcast(&bus->changed);
  }
  g_mutex_unlock(&bus->lock);
  if (!accepted) gst_message_unref(m);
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
      if (m->type & types) return m;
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

typedef enum { FILE_SOURCE, FILE_SINK, FAKE_SINK, IDENTITY, IMAGE_DECODE, IMAGE_ENCODE, AUDIO_DECODE, AUDIO_ENCODE } Operation;
typedef union {
  int (*image_decode)(const guint8 *, gsize, cats_image *);
  int (*image_encode)(const cats_image *, const cats_options *, guint8 **, gsize *);
  int (*audio_decode)(const guint8 *, gsize, cats_audio *);
  int (*audio_encode)(const cats_audio *, const cats_options *, guint8 **, gsize *);
} Codec;
typedef struct Factory {
  const char *name;
  Operation op;
  Codec codec;
} Factory;

#define IMAGE_DEC(element, codec) {element, IMAGE_DECODE, {.image_decode = cats_shared_##codec##_decode}}
#define IMAGE_ENC(element, codec) {element, IMAGE_ENCODE, {.image_encode = cats_shared_##codec##_encode}}
#define AUDIO_DEC(element, codec) {element, AUDIO_DECODE, {.audio_decode = cats_shared_##codec##_decode}}
#define AUDIO_ENC(element, codec) {element, AUDIO_ENCODE, {.audio_encode = cats_shared_##codec##_encode}}
static const Factory factories[] = {
  {"filesrc", FILE_SOURCE, {0}}, {"filesink", FILE_SINK, {0}}, {"fakesink", FAKE_SINK, {0}},
  {"identity", IDENTITY, {0}}, IMAGE_DEC("pngdec", png), IMAGE_ENC("pngenc", png),
  IMAGE_DEC("jpegdec", jpeg), IMAGE_ENC("jpegenc", jpeg), AUDIO_DEC("wavparse", wav),
  AUDIO_ENC("wavenc", wav), AUDIO_DEC("flacdec", flac), AUDIO_ENC("flacenc", flac)
};
#undef IMAGE_DEC
#undef IMAGE_ENC
#undef AUDIO_DEC
#undef AUDIO_ENC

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
  return G_TYPE_CHECK_INSTANCE_TYPE(object, GST_TYPE_ELEMENT) ? g_weak_ref_get(&GST_ELEMENT(object)->up) : NULL;
}

gboolean gst_element_post_message(GstElement *element, GstMessage *message)
{
  g_autoptr(GstBus) bus = gst_element_get_bus(element);
  if (bus) return gst_bus_post(bus, message);
  gst_message_unref(message);
  return FALSE;
}

typedef enum { ENCODED_BYTES, RAW_IMAGE, RAW_AUDIO } MediaType;
typedef struct {
  MediaType type;
  const guint8 *bytes;
  guint8 *encoded;
  gsize length;
  cats_image image;
  cats_audio audio;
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
  }
  return result;
}

static gboolean run_pipeline(GstPipeline *p)
{
  GstBin *bin = GST_BIN(p);
  GstElement *src = NULL;
  guint sources = 0;
  for (guint i = 0; i < bin->children->len; i++) {
    GstElement *e = g_ptr_array_index(bin->children, i);
    if (e->factory->op == FILE_SOURCE) {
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
  media.bytes = (const guint8 *)input;
  next = g_weak_ref_get(&src->next);
  guint count = 1;
  while (next && ++count <= bin->children->len) {
    reported = next;
    const Factory *f = next->factory;
    g_autoptr(GstElement) owner = g_weak_ref_get(&next->up);
    if (owner != GST_ELEMENT(bin)) break;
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
  GstObject *origin = reported ? GST_OBJECT(reported) : NULL;
  gst_bus_post(p->bus, error ? gst_message_new_error(origin, error, NULL) : gst_message_new_eos(origin));
  return !error;
}

GstStateChangeReturn gst_element_set_state(GstElement *e, GstState state)
{
  if (state < GST_STATE_NULL || state > GST_STATE_PLAYING) return GST_STATE_CHANGE_FAILURE;
  if (!GST_IS_PIPELINE(e)) {
    e->state = state;
    return GST_STATE_CHANGE_SUCCESS;
  }
  GstPipeline *p = GST_PIPELINE(e);
  g_rec_mutex_lock(&p->lock);
  if (state != e->state || state == GST_STATE_NULL) {
    gst_bus_set_flushing(p->bus, state == GST_STATE_NULL);
    e->state_result = GST_STATE_CHANGE_SUCCESS;
    if (state == GST_STATE_PLAYING && !run_pipeline(p)) {
      e->state_result = GST_STATE_CHANGE_FAILURE;
    } else {
      e->state = state;
      GstBin *bin = GST_BIN(e);
      for (guint i = 0; i < bin->children->len; i++) gst_element_set_state(g_ptr_array_index(bin->children, i), state);
    }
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
