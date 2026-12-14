/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Declarations for the cats-codec libvisual-0.4 compatible library. Written independently:
 * the structure layouts, enumerator values and function signatures follow the libvisual-0.4
 * binary interface (needed so that existing binaries and plugins keep working); all text,
 * names of helper macros and documentation are original. Only the API implemented by
 * libs/visual.c is declared here. Every lv_*.h header of the original is a forwarder to this file.
 */
#ifndef CATS_LIBVISUAL_H
#define CATS_LIBVISUAL_H

#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <libvisual/lvconfig.h>

#ifdef __cplusplus
#define VISUAL_C_LINKAGE extern "C"
#define VISUAL_BEGIN_DECLS extern "C" {
#define VISUAL_END_DECLS }
#else
#define VISUAL_C_LINKAGE
#define VISUAL_BEGIN_DECLS
#define VISUAL_END_DECLS
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef TRUE
#define TRUE 1
#endif
#define VISUAL_CHECK_CAST(obj, type) ((type *)(obj))
#define VISUAL_TABLESIZE(t) (sizeof(t) / sizeof((t)[0]))
#define VISUAL_API_VERSION 4000

VISUAL_BEGIN_DECLS

/* ---- object model ---- */
typedef struct _VisObject VisObject;
typedef int (*VisObjectDtorFunc)(VisObject *object);
struct _VisObject {
  int allocated;
  int refcount;
  VisObjectDtorFunc dtor;
  void *priv;
};
#define VISUAL_OBJECT(o) VISUAL_CHECK_CAST((o), VisObject)
int visual_object_collection_destroyer(void *data);
VisObject *visual_object_new(void);
int visual_object_free(VisObject *object);
int visual_object_destroy(VisObject *object);
int visual_object_initialize(VisObject *object, int allocated, VisObjectDtorFunc dtor);
int visual_object_clear(VisObject *object);
int visual_object_set_dtor(VisObject *object, VisObjectDtorFunc dtor);
int visual_object_set_allocated(VisObject *object, int allocated);
int visual_object_set_refcount(VisObject *object, int refcount);
int visual_object_ref(VisObject *object);
int visual_object_unref(VisObject *object);
int visual_object_set_private(VisObject *object, void *priv);
void *visual_object_get_private(VisObject *object);

/* ---- memory ---- */
typedef void *(*VisMemCopyFunc)(void *dest, const void *src, visual_size_t n);
typedef void *(*VisMemSet8Func)(void *dest, int c, visual_size_t n);
typedef void *(*VisMemSet16Func)(void *dest, int c, visual_size_t n);
typedef void *(*VisMemSet32Func)(void *dest, int c, visual_size_t n);
int visual_mem_initialize(void);
void *visual_mem_malloc(visual_size_t nbytes);
void *visual_mem_malloc0(visual_size_t nbytes);
void *visual_mem_realloc(void *ptr, visual_size_t nbytes);
int visual_mem_free(void *ptr);
extern VisMemCopyFunc visual_mem_copy;
extern VisMemSet8Func visual_mem_set;
extern VisMemSet16Func visual_mem_set16;
extern VisMemSet32Func visual_mem_set32;
#define visual_mem_new0(type, n) ((type *)visual_mem_malloc0(((visual_size_t)sizeof(type)) * ((visual_size_t)(n))))
#define visual_object_clean(object, type) visual_mem_set((uint8_t *)(object) + sizeof(VisObject), 0, sizeof(type) - sizeof(VisObject))
#define visual_object_copy_data(dest, src, type) \
  visual_mem_copy((uint8_t *)(dest) + sizeof(VisObject), (uint8_t *)(src) + sizeof(VisObject), sizeof(type) - sizeof(VisObject))

/* ---- errors ---- */
enum {
  VISUAL_OK,
  VISUAL_ERROR_GENERAL,
  VISUAL_ERROR_NULL,
  VISUAL_ERROR_IMPOSSIBLE,
  VISUAL_ERROR_ACTOR_NULL,
  VISUAL_ERROR_ACTOR_VIDEO_NULL,
  VISUAL_ERROR_ACTOR_PLUGIN_NULL,
  VISUAL_ERROR_ACTOR_GL_NEGOTIATE,
  VISUAL_ERROR_AUDIO_NULL,
  VISUAL_ERROR_AUDIO_SAMPLEPOOL_NULL,
  VISUAL_ERROR_AUDIO_SAMPLEPOOL_CHANNEL_NULL,
  VISUAL_ERROR_AUDIO_SAMPLE_NULL,
  VISUAL_ERROR_BMP_NO_BMP,
  VISUAL_ERROR_BMP_NOT_FOUND,
  VISUAL_ERROR_BMP_NOT_SUPPORTED,
  VISUAL_ERROR_BMP_CORRUPTED,
  VISUAL_ERROR_BUFFER_NULL,
  VISUAL_ERROR_BUFFER_OUT_OF_BOUNDS,
  VISUAL_ERROR_CACHE_NULL,
  VISUAL_ERROR_COLLECTION_NULL,
  VISUAL_ERROR_COLLECTION_ITER_NULL,
  VISUAL_ERROR_COLOR_NULL,
  VISUAL_ERROR_CONFIG_REGISTRY_NULL,
  VISUAL_ERROR_CONFIG_REGISTRY_SECTION_NULL,
  VISUAL_ERROR_CPU_INVALID_CODE,
  VISUAL_ERROR_CPU_FEATURE_NOT_SUPPORTED,
  VISUAL_ERROR_ERROR_HANDLER_NULL,
  VISUAL_ERROR_EVENT_NULL,
  VISUAL_ERROR_EVENT_QUEUE_NULL,
  VISUAL_ERROR_FOURIER_NULL,
  VISUAL_ERROR_FOURIER_NOT_INITIALIZED,
  VISUAL_ERROR_GL_FUNCTION_NOT_SUPPORTED,
  VISUAL_ERROR_HASHLIST_NULL,
  VISUAL_ERROR_HASHMAP_NULL,
  VISUAL_ERROR_HASHMAP_NOT_IN_MAP,
  VISUAL_ERROR_HASHMAP_INVALID_KEY_TYPE,
  VISUAL_ERROR_INPUT_NULL,
  VISUAL_ERROR_INPUT_PLUGIN_NULL,
  VISUAL_ERROR_LIBVISUAL_NO_PATHS,
  VISUAL_ERROR_LIBVISUAL_ALREADY_INITIALIZED,
  VISUAL_ERROR_LIBVISUAL_NOT_INITIALIZED,
  VISUAL_ERROR_LIBVISUAL_NO_REGISTRY,
  VISUAL_ERROR_LIST_NULL,
  VISUAL_ERROR_LIST_ENTRY_NULL,
  VISUAL_ERROR_LIST_ENTRY_INVALID,
  VISUAL_ERROR_MEM_NULL,
  VISUAL_ERROR_MORPH_NULL,
  VISUAL_ERROR_MORPH_PLUGIN_NULL,
  VISUAL_ERROR_OS_SCHED,
  VISUAL_ERROR_OS_SCHED_NOT_SUPPORTED,
  VISUAL_ERROR_PALETTE_NULL,
  VISUAL_ERROR_PALETTE_SIZE,
  VISUAL_ERROR_PARAM_NULL,
  VISUAL_ERROR_PARAM_CONTAINER_NULL,
  VISUAL_ERROR_PARAM_NOT_FOUND,
  VISUAL_ERROR_PARAM_CALLBACK_NULL,
  VISUAL_ERROR_PARAM_CALLBACK_TOO_MANY,
  VISUAL_ERROR_PARAM_INVALID_TYPE,
  VISUAL_ERROR_PLUGIN_NULL,
  VISUAL_ERROR_PLUGIN_INFO_NULL,
  VISUAL_ERROR_PLUGIN_REF_NULL,
  VISUAL_ERROR_PLUGIN_ENVIRON_NULL,
  VISUAL_ERROR_PLUGIN_NO_EVENT_HANDLER,
  VISUAL_ERROR_PLUGIN_HANDLE_NULL,
  VISUAL_ERROR_PLUGIN_ALREADY_REALIZED,
  VISUAL_ERROR_PLUGIN_NO_LIST,
  VISUAL_ERROR_RANDOM_CONTEXT_NULL,
  VISUAL_ERROR_RECTANGLE_NULL,
  VISUAL_ERROR_RECTANGLE_OUT_OF_BOUNDS,
  VISUAL_ERROR_RINGBUFFER_NULL,
  VISUAL_ERROR_RINGBUFFER_ENTRY_NULL,
  VISUAL_ERROR_RINGBUFFER_DATAFUNC_NULL,
  VISUAL_ERROR_SONGINFO_NULL,
  VISUAL_ERROR_THREAD_NULL,
  VISUAL_ERROR_THREAD_NOT_INITIALIZED,
  VISUAL_ERROR_THREAD_NOT_SUPPORTED,
  VISUAL_ERROR_THREAD_NOT_ENABLED,
  VISUAL_ERROR_MUTEX_NULL,
  VISUAL_ERROR_MUTEX_LOCK_FAILURE,
  VISUAL_ERROR_MUTEX_TRYLOCK_FAILURE,
  VISUAL_ERROR_MUTEX_UNLOCK_FAILURE,
  VISUAL_ERROR_TRANSFORM_NULL,
  VISUAL_ERROR_TRANSFORM_NEGOTIATE,
  VISUAL_ERROR_TRANSFORM_PLUGIN_NULL,
  VISUAL_ERROR_TRANSFORM_VIDEO_NULL,
  VISUAL_ERROR_TRANSFORM_PALETTE_NULL,
  VISUAL_ERROR_OBJECT_DTOR_FAILED,
  VISUAL_ERROR_OBJECT_NULL,
  VISUAL_ERROR_OBJECT_NOT_ALLOCATED,
  VISUAL_ERROR_TIME_NULL,
  VISUAL_ERROR_TIME_NO_USLEEP,
  VISUAL_ERROR_TIMER_NULL,
  VISUAL_ERROR_UI_WIDGET_NULL,
  VISUAL_ERROR_UI_CONTAINER_NULL,
  VISUAL_ERROR_UI_BOX_NULL,
  VISUAL_ERROR_UI_TABLE_NULL,
  VISUAL_ERROR_UI_NOTEBOOK_NULL,
  VISUAL_ERROR_UI_FRAME_NULL,
  VISUAL_ERROR_UI_LABEL_NULL,
  VISUAL_ERROR_UI_IMAGE_NULL,
  VISUAL_ERROR_UI_SEPARATOR_NULL,
  VISUAL_ERROR_UI_MUTATOR_NULL,
  VISUAL_ERROR_UI_RANGE_NULL,
  VISUAL_ERROR_UI_ENTRY_NULL,
  VISUAL_ERROR_UI_SLIDER_NULL,
  VISUAL_ERROR_UI_NUMERIC_NULL,
  VISUAL_ERROR_UI_COLOR_NULL,
  VISUAL_ERROR_UI_CHOICE_NULL,
  VISUAL_ERROR_UI_POPUP_NULL,
  VISUAL_ERROR_UI_LIST_NULL,
  VISUAL_ERROR_UI_RADIO_NULL,
  VISUAL_ERROR_UI_CHECKBOX_NULL,
  VISUAL_ERROR_UI_CHOICE_ENTRY_NULL,
  VISUAL_ERROR_UI_CHOICE_NONE_ACTIVE,
  VISUAL_ERROR_VIDEO_ATTRIBUTE_OPTIONS_NULL,
  VISUAL_ERROR_VIDEO_NULL,
  VISUAL_ERROR_VIDEO_HAS_ALLOCATED,
  VISUAL_ERROR_VIDEO_BUFFER_NULL,
  VISUAL_ERROR_VIDEO_PIXELS_NULL,
  VISUAL_ERROR_VIDEO_NO_ALLOCATED,
  VISUAL_ERROR_VIDEO_HAS_PIXELS,
  VISUAL_ERROR_VIDEO_INVALID_BPP,
  VISUAL_ERROR_VIDEO_INVALID_DEPTH,
  VISUAL_ERROR_VIDEO_INVALID_SCALE_METHOD,
  VISUAL_ERROR_VIDEO_INVALID_ROTATE,
  VISUAL_ERROR_VIDEO_OUT_OF_BOUNDS,
  VISUAL_ERROR_VIDEO_NOT_INDENTICAL,
  VISUAL_ERROR_VIDEO_NOT_TRANSFORMED,
  VISUAL_ERROR_LIST_END
};
typedef int (*VisErrorHandlerFunc)(void *priv);
int visual_error_raise(void);
int visual_error_set_handler(VisErrorHandlerFunc handler, void *priv);
const char *visual_error_to_string(int err);

/* ---- logging ---- */
extern char *__lv_progname;
typedef enum { VISUAL_LOG_DEBUG, VISUAL_LOG_INFO, VISUAL_LOG_WARNING, VISUAL_LOG_CRITICAL, VISUAL_LOG_ERROR } VisLogSeverity;
typedef enum { VISUAL_LOG_VERBOSENESS_NONE, VISUAL_LOG_VERBOSENESS_LOW, VISUAL_LOG_VERBOSENESS_MEDIUM, VISUAL_LOG_VERBOSENESS_HIGH } VisLogVerboseness;
typedef void (*VisLogMessageHandlerFunc)(const char *message, const char *funcname, void *priv);
void visual_log_set_verboseness(VisLogVerboseness verboseness);
VisLogVerboseness visual_log_get_verboseness(void);
void visual_log_set_info_handler(VisLogMessageHandlerFunc handler, void *priv);
void visual_log_set_warning_handler(VisLogMessageHandlerFunc handler, void *priv);
void visual_log_set_critical_handler(VisLogMessageHandlerFunc handler, void *priv);
void visual_log_set_error_handler(VisLogMessageHandlerFunc handler, void *priv);
void visual_log_set_all_messages_handler(VisLogMessageHandlerFunc handler, void *priv);
void _lv_log(VisLogSeverity severity, const char *file, int line, const char *funcname, const char *fmt, ...) __attribute__((__format__(__printf__, 5, 6)));
#define visual_log(severity, ...) _lv_log(severity, __FILE__, __LINE__, __func__, __VA_ARGS__)
#define visual_log_return_if_fail(expr) \
  do { if (!(expr)) { visual_log(VISUAL_LOG_CRITICAL, "assertion `%s' failed", #expr); return; } } while (0)
#define visual_log_return_val_if_fail(expr, val) \
  do { if (!(expr)) { visual_log(VISUAL_LOG_CRITICAL, "assertion `%s' failed", #expr); return (val); } } while (0)

/* ---- time ---- */
typedef struct _VisTime VisTime;
typedef struct _VisTimer VisTimer;
struct _VisTime { VisObject object; long tv_sec; long tv_usec; };
struct _VisTimer { VisObject object; VisTime start; VisTime stop; int active; };
VisTime *visual_time_new(void);
int visual_time_init(VisTime *time_);
int visual_time_get(VisTime *time_);
int visual_time_set(VisTime *time_, long sec, long usec);
int visual_time_difference(VisTime *dest, VisTime *time1, VisTime *time2);
int visual_time_past(VisTime *time_, VisTime *past);
int visual_time_copy(VisTime *dest, VisTime *src);
int visual_time_usleep(unsigned long microseconds);
VisTimer *visual_timer_new(void);
int visual_timer_init(VisTimer *timer);
int visual_timer_reset(VisTimer *timer);
int visual_timer_is_active(VisTimer *timer);
int visual_timer_start(VisTimer *timer);
int visual_timer_stop(VisTimer *timer);
int visual_timer_continue(VisTimer *timer);
int visual_timer_elapsed(VisTimer *timer, VisTime *time_);
int visual_timer_elapsed_msecs(VisTimer *timer);
int visual_timer_elapsed_usecs(VisTimer *timer);
int visual_timer_has_passed(VisTimer *timer, VisTime *time_);
int visual_timer_has_passed_by_values(VisTimer *timer, long sec, long usec);

/* ---- collections and lists ---- */
typedef struct _VisCollection VisCollection;
typedef struct _VisCollectionIter VisCollectionIter;
typedef int (*VisCollectionDestroyerFunc)(void *data);
typedef int (*VisCollectionDestroyFunc)(VisCollection *collection);
typedef int (*VisCollectionSizeFunc)(VisCollection *collection);
typedef VisCollectionIter *(*VisCollectionIterFunc)(VisCollection *collection);
typedef void (*VisCollectionIterAssignFunc)(VisCollectionIter *iter, VisCollection *collection, VisObject *context, int index);
typedef void (*VisCollectionIterNextFunc)(VisCollectionIter *iter, VisCollection *collection, VisObject *context);
typedef int (*VisCollectionIterHasMoreFunc)(VisCollectionIter *iter, VisCollection *collection, VisObject *context);
typedef void *(*VisCollectionIterGetDataFunc)(VisCollectionIter *iter, VisCollection *collection, VisObject *context);
struct _VisCollection {
  VisObject object;
  VisCollectionDestroyerFunc destroyer;
  VisCollectionDestroyFunc destroyfunc;
  VisCollectionSizeFunc sizefunc;
  VisCollectionIterFunc iterfunc;
};
struct _VisCollectionIter {
  VisObject object;
  VisCollectionIterAssignFunc assignfunc;
  VisCollectionIterNextFunc nextfunc;
  VisCollectionIterHasMoreFunc hasmorefunc;
  VisCollectionIterGetDataFunc getdatafunc;
  VisCollection *collection;
  VisObject *context;
};
#define VISUAL_COLLECTION(o) VISUAL_CHECK_CAST((o), VisCollection)
#define VISUAL_COLLECTIONITER(o) VISUAL_CHECK_CAST((o), VisCollectionIter)
int visual_collection_set_destroyer(VisCollection *collection, VisCollectionDestroyerFunc destroyer);
VisCollectionDestroyerFunc visual_collection_get_destroyer(VisCollection *collection);
int visual_collection_set_destroy_func(VisCollection *collection, VisCollectionDestroyFunc destroyfunc);
VisCollectionDestroyFunc visual_collection_get_destroy_func(VisCollection *collection);
int visual_collection_set_size_func(VisCollection *collection, VisCollectionSizeFunc sizefunc);
VisCollectionSizeFunc visual_collection_get_size_func(VisCollection *collection);
int visual_collection_set_iter_func(VisCollection *collection, VisCollectionIterFunc iterfunc);
VisCollectionIterFunc visual_collection_get_iter_func(VisCollection *collection);
int visual_collection_dtor(VisObject *object);
int visual_collection_destroy(VisCollection *collection);
int visual_collection_size(VisCollection *collection);
VisCollectionIter *visual_collection_get_iter(VisCollection *collection);
VisCollectionIter *visual_collection_iter_new(VisCollectionIterAssignFunc assignfunc, VisCollectionIterNextFunc nextfunc,
    VisCollectionIterHasMoreFunc hasmorefunc, VisCollectionIterGetDataFunc getdatafunc, VisCollection *collection, VisObject *context);
int visual_collection_iter_init(VisCollectionIter *iter, VisCollectionIterAssignFunc assignfunc, VisCollectionIterNextFunc nextfunc,
    VisCollectionIterHasMoreFunc hasmorefunc, VisCollectionIterGetDataFunc getdatafunc, VisCollection *collection, VisObject *context);
void visual_collection_iter_assign(VisCollectionIter *iter, int index);
void visual_collection_iter_next(VisCollectionIter *iter);
int visual_collection_iter_has_more(VisCollectionIter *iter);
void *visual_collection_iter_get_data(VisCollectionIter *iter);

typedef struct _VisListEntry VisListEntry;
typedef struct _VisList VisList;
struct _VisListEntry { VisListEntry *prev; VisListEntry *next; void *data; };
struct _VisList { VisCollection collection; VisListEntry *head; VisListEntry *tail; int count; };
#define VISUAL_LIST(o) VISUAL_CHECK_CAST((o), VisList)
VisList *visual_list_new(VisCollectionDestroyerFunc destroyer);
int visual_list_init(VisList *list, VisCollectionDestroyerFunc destroyer);
void *visual_list_next(VisList *list, VisListEntry **le);
void *visual_list_prev(VisList *list, VisListEntry **le);
void *visual_list_get(VisList *list, int index);
int visual_list_add_at_begin(VisList *list, void *data);
int visual_list_add(VisList *list, void *data);
int visual_list_chain_at_begin(VisList *list, VisListEntry *le);
int visual_list_chain(VisList *list, VisListEntry *le);
int visual_list_unchain(VisList *list, VisListEntry *le);
int visual_list_insert(VisList *list, VisListEntry **le, void *data);
int visual_list_delete(VisList *list, VisListEntry **le);
int visual_list_destroy(VisList *list, VisListEntry **le);
int visual_list_count(VisList *list);

/* ---- buffers ---- */
typedef struct _VisBuffer VisBuffer;
typedef void (*VisBufferDestroyerFunc)(VisBuffer *buffer);
struct _VisBuffer {
  VisObject object;
  int allocated;
  VisBufferDestroyerFunc destroyer;
  void *data;
  visual_size_t datasize;
};
#define VISUAL_BUFFER(o) VISUAL_CHECK_CAST((o), VisBuffer)
VisBuffer *visual_buffer_new(void);
int visual_buffer_init(VisBuffer *buffer, void *data, visual_size_t datasize, VisBufferDestroyerFunc destroyer);
VisBuffer *visual_buffer_new_with_buffer(void *data, visual_size_t datasize, VisBufferDestroyerFunc destroyer);
VisBuffer *visual_buffer_new_allocate(visual_size_t datasize, VisBufferDestroyerFunc destroyer);
int visual_buffer_init_allocate(VisBuffer *buffer, visual_size_t datasize, VisBufferDestroyerFunc destroyer);
int visual_buffer_destroy_content(VisBuffer *buffer);
int visual_buffer_set_destroyer(VisBuffer *buffer, VisBufferDestroyerFunc destroyer);
VisBufferDestroyerFunc visual_buffer_get_destroyer(VisBuffer *buffer);
int visual_buffer_set_data_pair(VisBuffer *buffer, void *data, visual_size_t datasize);
int visual_buffer_set_size(VisBuffer *buffer, visual_size_t datasize);
int visual_buffer_set_data(VisBuffer *buffer, void *data);
int visual_buffer_allocate_data(VisBuffer *buffer);
void *visual_buffer_get_data(VisBuffer *buffer);
void *visual_buffer_get_data_offset(VisBuffer *buffer, int byteoffset);
int visual_buffer_get_size(VisBuffer *buffer);
int visual_buffer_get_allocated(VisBuffer *buffer);
int visual_buffer_clone(VisBuffer *dest, VisBuffer *src);
VisBuffer *visual_buffer_clone_new(VisBuffer *src);
int visual_buffer_copy_data_to(VisBuffer *src, void *dest);
int visual_buffer_put(VisBuffer *dest, VisBuffer *src, int byteoffset);
int visual_buffer_put_data(VisBuffer *dest, void *data, visual_size_t size, int byteoffset);
int visual_buffer_put_atomic(VisBuffer *dest, VisBuffer *src, int byteoffset);
int visual_buffer_put_data_atomic(VisBuffer *dest, void *data, visual_size_t size, int byteoffset);
int visual_buffer_append(VisBuffer *dest, VisBuffer *src);
int visual_buffer_append_data(VisBuffer *dest, void *data, visual_size_t size);
int visual_buffer_fill(VisBuffer *buffer, char value);
int visual_buffer_fill_with_pattern(VisBuffer *buffer, void *data, visual_size_t size);
void visual_buffer_destroyer_free(VisBuffer *buffer);

/* ---- colours, palettes, rectangles ---- */
typedef struct _VisColor VisColor;
typedef struct _VisPalette VisPalette;
typedef struct _VisRectangle VisRectangle;
struct _VisColor { VisObject object; uint8_t r; uint8_t g; uint8_t b; uint8_t unused; };
struct _VisPalette { VisObject object; int ncolors; VisColor *colors; };
struct _VisRectangle { VisObject object; int x; int y; int width; int height; };
#define VISUAL_COLOR(o) VISUAL_CHECK_CAST((o), VisColor)
#define VISUAL_PALETTE(o) VISUAL_CHECK_CAST((o), VisPalette)
#define VISUAL_RECTANGLE(o) VISUAL_CHECK_CAST((o), VisRectangle)
VisColor *visual_color_new(void);
int visual_color_set(VisColor *color, uint8_t r, uint8_t g, uint8_t b);
int visual_color_compare(VisColor *src1, VisColor *src2);
int visual_color_from_hsv(VisColor *color, float h, float s, float v);
int visual_color_to_hsv(VisColor *color, float *h, float *s, float *v);
int visual_color_copy(VisColor *dest, VisColor *src);
int visual_color_from_uint32(VisColor *color, uint32_t rgb);
int visual_color_from_uint16(VisColor *color, uint16_t rgb);
uint32_t visual_color_to_uint32(VisColor *color);
uint16_t visual_color_to_uint16(VisColor *color);
VisColor *visual_color_black(void);
VisColor *visual_color_white(void);
VisPalette *visual_palette_new(int ncolors);
int visual_palette_init(VisPalette *pal);
int visual_palette_copy(VisPalette *dest, VisPalette *src);
int visual_palette_allocate_colors(VisPalette *pal, int ncolors);
int visual_palette_free_colors(VisPalette *pal);
int visual_palette_blend(VisPalette *dest, VisPalette *src1, VisPalette *src2, float rate);
int visual_palette_find_color(VisPalette *pal, VisColor *color);

/* ---- video ---- */
typedef struct _VisVideo VisVideo;
typedef struct _VisVideoAttributeOptions VisVideoAttributeOptions;
typedef enum {
  VISUAL_VIDEO_DEPTH_NONE = 0,
  VISUAL_VIDEO_DEPTH_8BIT = 1,
  VISUAL_VIDEO_DEPTH_16BIT = 2,
  VISUAL_VIDEO_DEPTH_24BIT = 4,
  VISUAL_VIDEO_DEPTH_32BIT = 8,
  VISUAL_VIDEO_DEPTH_GL = 16,
  VISUAL_VIDEO_DEPTH_ENDLIST = 32,
  VISUAL_VIDEO_DEPTH_ERROR = -1,
  VISUAL_VIDEO_DEPTH_ALL = 1 | 2 | 4 | 8 | 16
} VisVideoDepth;
typedef enum { VISUAL_VIDEO_ROTATE_NONE, VISUAL_VIDEO_ROTATE_90, VISUAL_VIDEO_ROTATE_180, VISUAL_VIDEO_ROTATE_270 } VisVideoRotateDegrees;
typedef enum { VISUAL_VIDEO_MIRROR_NONE, VISUAL_VIDEO_MIRROR_X, VISUAL_VIDEO_MIRROR_Y } VisVideoMirrorOrient;
typedef enum { VISUAL_VIDEO_SCALE_NEAREST, VISUAL_VIDEO_SCALE_BILINEAR } VisVideoScaleMethod;
typedef enum {
  VISUAL_VIDEO_COMPOSITE_TYPE_NONE,
  VISUAL_VIDEO_COMPOSITE_TYPE_SRC,
  VISUAL_VIDEO_COMPOSITE_TYPE_COLORKEY,
  VISUAL_VIDEO_COMPOSITE_TYPE_SURFACE,
  VISUAL_VIDEO_COMPOSITE_TYPE_SURFACECOLORKEY,
  VISUAL_VIDEO_COMPOSITE_TYPE_CUSTOM
} VisVideoCompositeType;
typedef enum {
  VISUAL_GL_ATTRIBUTE_NONE,
  VISUAL_GL_ATTRIBUTE_BUFFER_SIZE,
  VISUAL_GL_ATTRIBUTE_LEVEL,
  VISUAL_GL_ATTRIBUTE_RGBA,
  VISUAL_GL_ATTRIBUTE_DOUBLEBUFFER,
  VISUAL_GL_ATTRIBUTE_STEREO,
  VISUAL_GL_ATTRIBUTE_AUX_BUFFERS,
  VISUAL_GL_ATTRIBUTE_RED_SIZE,
  VISUAL_GL_ATTRIBUTE_GREEN_SIZE,
  VISUAL_GL_ATTRIBUTE_BLUE_SIZE,
  VISUAL_GL_ATTRIBUTE_ALPHA_SIZE,
  VISUAL_GL_ATTRIBUTE_DEPTH_SIZE,
  VISUAL_GL_ATTRIBUTE_STENCIL_SIZE,
  VISUAL_GL_ATTRIBUTE_ACCUM_RED_SIZE,
  VISUAL_GL_ATTRIBUTE_ACCUM_GREEN_SIZE,
  VISUAL_GL_ATTRIBUTE_ACCUM_BLUE_SIZE,
  VISUAL_GL_ATTRIBUTE_ACCUM_ALPHA_SIZE,
  VISUAL_GL_ATTRIBUTE_LAST
} VisGLAttribute;
typedef struct _VisGLAttributeEntry VisGLAttributeEntry;
struct _VisGLAttributeEntry { VisGLAttribute attribute; int value; int mutated; };
typedef int (*VisVideoCustomCompositeFunc)(VisVideo *dest, VisVideo *src);
struct _VisVideo {
  VisObject object;
  VisVideoDepth depth;
  int width;
  int height;
  int bpp;
  int pitch;
  VisBuffer *buffer;
  void **pixel_rows;
  VisPalette *pal;
  VisVideo *parent;
  VisRectangle rect;
  VisVideoCompositeType compositetype;
  VisVideoCustomCompositeFunc compfunc;
  VisColor colorkey;
  uint8_t density;
};
struct _VisVideoAttributeOptions {
  VisObject object;
  int depth;
  VisGLAttributeEntry gl_attributes[VISUAL_GL_ATTRIBUTE_LAST];
};
#define VISUAL_VIDEO(o) VISUAL_CHECK_CAST((o), VisVideo)
#define VISUAL_VIDEO_ATTRIBUTE_OPTIONS(o) VISUAL_CHECK_CAST((o), VisVideoAttributeOptions)
VisVideo *visual_video_new(void);
int visual_video_init(VisVideo *video);
VisVideo *visual_video_new_with_buffer(int width, int height, VisVideoDepth depth);
int visual_video_free_buffer(VisVideo *video);
int visual_video_allocate_buffer(VisVideo *video);
int visual_video_have_allocated_buffer(VisVideo *video);
int visual_video_clone(VisVideo *dest, VisVideo *src);
int visual_video_compare(VisVideo *src1, VisVideo *src2);
int visual_video_compare_ignore_pitch(VisVideo *src1, VisVideo *src2);
int visual_video_set_palette(VisVideo *video, VisPalette *pal);
int visual_video_set_buffer(VisVideo *video, void *buffer);
int visual_video_set_dimension(VisVideo *video, int width, int height);
int visual_video_set_pitch(VisVideo *video, int pitch);
int visual_video_set_depth(VisVideo *video, VisVideoDepth depth);
int visual_video_set_attributes(VisVideo *video, int width, int height, int pitch, VisVideoDepth depth);
int visual_video_get_size(VisVideo *video);
void *visual_video_get_pixels(VisVideo *video);
VisBuffer *visual_video_get_buffer(VisVideo *video);
int visual_video_depth_is_supported(int depthflag, VisVideoDepth depth);
VisVideoDepth visual_video_depth_get_next(int depthflag, VisVideoDepth depth);
VisVideoDepth visual_video_depth_get_prev(int depthflag, VisVideoDepth depth);
VisVideoDepth visual_video_depth_get_lowest(int depthflag);
VisVideoDepth visual_video_depth_get_highest(int depthflag);
VisVideoDepth visual_video_depth_get_highest_nogl(int depthflag);
int visual_video_depth_is_sane(VisVideoDepth depth);
int visual_video_depth_value_from_enum(VisVideoDepth depth);
VisVideoDepth visual_video_depth_enum_from_value(int depthvalue);
int visual_video_bpp_from_depth(VisVideoDepth depth);
int visual_video_get_boundary(VisVideo *video, VisRectangle *rect);
int visual_video_composite_set_type(VisVideo *video, VisVideoCompositeType type);
int visual_video_composite_set_colorkey(VisVideo *video, VisColor *color);
int visual_video_composite_set_surface(VisVideo *video, uint8_t alpha);
int visual_video_composite_set_function(VisVideo *video, VisVideoCustomCompositeFunc compfunc);
int visual_video_blit_overlay(VisVideo *dest, VisVideo *src, int x, int y, int alpha);
int visual_video_fill_color(VisVideo *video, VisColor *color);
int visual_video_color_bgr_to_rgb(VisVideo *dest, VisVideo *src);

/* ---- random ---- */
typedef struct _VisRandomContext VisRandomContext;
struct _VisRandomContext { VisObject object; uint32_t seed; uint32_t seed_state; };
VisRandomContext *visual_random_context_new(uint32_t seed);
int visual_random_context_init(VisRandomContext *rcontext, uint32_t seed);
int visual_random_context_set_seed(VisRandomContext *rcontext, uint32_t seed);
uint32_t visual_random_context_get_seed(VisRandomContext *rcontext);
uint32_t visual_random_context_get_seed_state(VisRandomContext *rcontext);
uint32_t visual_random_context_int(VisRandomContext *rcontext);
uint32_t visual_random_context_int_range(VisRandomContext *rcontext, int min, int max);
float visual_random_context_float(VisRandomContext *rcontext);

/* ---- audio ---- */
typedef struct _VisAudio VisAudio;
typedef struct _VisAudioSamplePool VisAudioSamplePool;
typedef struct _VisAudioSamplePoolChannel VisAudioSamplePoolChannel;
typedef struct _VisAudioSample VisAudioSample;
typedef struct _VisRingBuffer VisRingBuffer;
#define VISUAL_AUDIO_CHANNEL_LEFT "front left 1"
#define VISUAL_AUDIO_CHANNEL_RIGHT "front right 1"
#define VISUAL_AUDIO_CHANNEL_CATEGORY_FRONT "front"
#define VISUAL_AUDIO_CHANNEL_CATEGORY_REAR "rear"
typedef enum {
  VISUAL_AUDIO_SAMPLE_RATE_NONE,
  VISUAL_AUDIO_SAMPLE_RATE_8000,
  VISUAL_AUDIO_SAMPLE_RATE_11250,
  VISUAL_AUDIO_SAMPLE_RATE_22500,
  VISUAL_AUDIO_SAMPLE_RATE_32000,
  VISUAL_AUDIO_SAMPLE_RATE_44100,
  VISUAL_AUDIO_SAMPLE_RATE_48000,
  VISUAL_AUDIO_SAMPLE_RATE_96000,
  VISUAL_AUDIO_SAMPLE_RATE_LAST
} VisAudioSampleRateType;
typedef enum {
  VISUAL_AUDIO_SAMPLE_FORMAT_NONE,
  VISUAL_AUDIO_SAMPLE_FORMAT_U8,
  VISUAL_AUDIO_SAMPLE_FORMAT_S8,
  VISUAL_AUDIO_SAMPLE_FORMAT_U16,
  VISUAL_AUDIO_SAMPLE_FORMAT_S16,
  VISUAL_AUDIO_SAMPLE_FORMAT_U32,
  VISUAL_AUDIO_SAMPLE_FORMAT_S32,
  VISUAL_AUDIO_SAMPLE_FORMAT_FLOAT,
  VISUAL_AUDIO_SAMPLE_FORMAT_LAST
} VisAudioSampleFormatType;
typedef enum { VISUAL_AUDIO_SAMPLE_CHANNEL_NONE, VISUAL_AUDIO_SAMPLE_CHANNEL_STEREO } VisAudioSampleChannelType;
struct _VisAudio {
  VisObject object;
  VisAudioSamplePool *samplepool;
  short plugpcm[2][512];
  int energy;
};
struct _VisAudioSamplePool { VisObject object; VisList *channels; };
struct _VisAudioSamplePoolChannel {
  VisObject object;
  VisRingBuffer *samples; /* cats-codec: points to a private float history, not a ring buffer */
  VisTime samples_timeout;
  char *channelid;
  float factor;
};
struct _VisAudioSample {
  VisObject object;
  VisTime timestamp;
  VisAudioSampleRateType rate;
  VisAudioSampleFormatType format;
  VisBuffer *buffer;
  VisBuffer *processed;
};
#define VISUAL_AUDIO(o) VISUAL_CHECK_CAST((o), VisAudio)
VisAudio *visual_audio_new(void);
int visual_audio_init(VisAudio *audio);
int visual_audio_analyze(VisAudio *audio);
int visual_audio_get_sample(VisAudio *audio, VisBuffer *buffer, char *channelid);
int visual_audio_get_spectrum(VisAudio *audio, VisBuffer *buffer, int samplelen, char *channelid, int normalised);
int visual_audio_get_spectrum_multiplied(VisAudio *audio, VisBuffer *buffer, int samplelen, char *channelid, int normalised, float multiplier);
int visual_audio_get_spectrum_for_sample(VisBuffer *buffer, VisBuffer *sample, int normalised);
int visual_audio_get_spectrum_for_sample_multiplied(VisBuffer *buffer, VisBuffer *sample, int normalised, float multiplier);
int visual_audio_normalise_spectrum(VisBuffer *buffer);
VisAudioSamplePool *visual_audio_samplepool_new(void);
int visual_audio_samplepool_init(VisAudioSamplePool *samplepool);
int visual_audio_samplepool_add_channel(VisAudioSamplePool *samplepool, VisAudioSamplePoolChannel *channel);
VisAudioSamplePoolChannel *visual_audio_samplepool_get_channel(VisAudioSamplePool *samplepool, char *channelid);
int visual_audio_samplepool_flush_old(VisAudioSamplePool *samplepool);
int visual_audio_samplepool_input(VisAudioSamplePool *samplepool, VisBuffer *buffer, VisAudioSampleRateType rate,
    VisAudioSampleFormatType format, VisAudioSampleChannelType channeltype);
int visual_audio_samplepool_input_channel(VisAudioSamplePool *samplepool, VisBuffer *buffer, VisAudioSampleRateType rate,
    VisAudioSampleFormatType format, char *channelid);
VisAudioSamplePoolChannel *visual_audio_samplepool_channel_new(char *channelid);
int visual_audio_samplepool_channel_init(VisAudioSamplePoolChannel *channel, char *channelid);
int visual_audio_samplepool_channel_flush_old(VisAudioSamplePoolChannel *channel);
int visual_audio_sample_rate_get_length(VisAudioSampleRateType rate);
int visual_audio_sample_format_get_size(VisAudioSampleFormatType format);
int visual_audio_sample_format_is_signed(VisAudioSampleFormatType format);

/* ---- song info, events, parameters ---- */
typedef struct _VisSongInfo VisSongInfo;
typedef enum { VISUAL_SONGINFO_TYPE_NULL, VISUAL_SONGINFO_TYPE_SIMPLE, VISUAL_SONGINFO_TYPE_ADVANCED } VisSongInfoType;
struct _VisSongInfo {
  VisObject object;
  VisSongInfoType type;
  int length;
  int elapsed;
  char *songname;
  char *artist;
  char *album;
  char *song;
  VisTimer timer;
  VisVideo *cover;
};
VisSongInfo *visual_songinfo_new(VisSongInfoType type);
int visual_songinfo_init(VisSongInfo *songinfo, VisSongInfoType type);

typedef enum {
  VISUAL_EVENT_NOEVENT, VISUAL_EVENT_KEYDOWN, VISUAL_EVENT_KEYUP, VISUAL_EVENT_MOUSEMOTION, VISUAL_EVENT_MOUSEBUTTONDOWN,
  VISUAL_EVENT_MOUSEBUTTONUP, VISUAL_EVENT_NEWSONG, VISUAL_EVENT_RESIZE, VISUAL_EVENT_PARAM, VISUAL_EVENT_QUIT,
  VISUAL_EVENT_GENERIC, VISUAL_EVENT_VISIBILITY, VISUAL_EVENT_LAST = 0xffffff
} VisEventType;
typedef enum { VISUAL_KEY_DOWN, VISUAL_KEY_UP } VisKeyState;
typedef enum { VISUAL_MOUSE_DOWN, VISUAL_MOUSE_UP } VisMouseState;
typedef struct { int sym; int mod; } VisKeySym;
typedef struct { VisKeySym keysym; } VisEventKeyboard;
typedef struct { VisMouseState state; int x; int y; int xrel; int yrel; } VisEventMouseMotion;
typedef struct { VisMouseState state; int button; int x; int y; } VisEventMouseButton;
typedef struct { VisVideo *video; int width; int height; } VisEventResize;
typedef struct { VisSongInfo *songinfo; } VisEventNewSong;
typedef struct { int dummy; } VisEventQuit;
typedef struct { int dummy; int is_visible; } VisEventVisibility;
typedef struct { int event_id; int data_int; void *data_ptr; } VisEventGeneric;
typedef struct { void *param; } VisEventParam;
typedef struct _VisEvent VisEvent;
typedef struct _VisEventQueue VisEventQueue;
struct _VisEvent {
  VisObject object;
  VisEventType type;
  union {
    VisEventKeyboard keyboard;
    VisEventMouseMotion mousemotion;
    VisEventMouseButton mousebutton;
    VisEventResize resize;
    VisEventNewSong newsong;
    VisEventQuit quit;
    VisEventVisibility visibility;
    VisEventGeneric generic;
    VisEventParam param;
  } event;
};
struct _VisEventQueue {
  VisObject object;
  VisList events;
  VisEvent lastresize;
  int resizenew;
  int eventcount;
  int mousex;
  int mousey;
  VisMouseState mousestate;
};
VisEventQueue *visual_event_queue_new(void);
int visual_event_queue_init(VisEventQueue *eventqueue);

typedef struct _VisParamContainer VisParamContainer;
typedef struct _VisParamEntry VisParamEntry;
typedef struct _VisParamEntryCallback VisParamEntryCallback;
typedef enum {
  VISUAL_PARAM_ENTRY_TYPE_NULL, VISUAL_PARAM_ENTRY_TYPE_STRING, VISUAL_PARAM_ENTRY_TYPE_INTEGER, VISUAL_PARAM_ENTRY_TYPE_FLOAT,
  VISUAL_PARAM_ENTRY_TYPE_DOUBLE, VISUAL_PARAM_ENTRY_TYPE_COLOR, VISUAL_PARAM_ENTRY_TYPE_PALETTE, VISUAL_PARAM_ENTRY_TYPE_OBJECT,
  VISUAL_PARAM_ENTRY_TYPE_END
} VisParamEntryType;
typedef void (*VisParamChangedCallbackFunc)(VisParamEntry *param, void *priv);
struct _VisParamContainer { VisObject object; VisList entries; VisEventQueue *eventqueue; };
struct _VisParamEntryCallback { VisObject object; int id; VisParamChangedCallbackFunc callback; void *priv; };
struct _VisParamEntry {
  VisObject object;
  VisParamContainer *parent;
  char *name;
  VisParamEntryType type;
  char *string;
  struct { int integer; float floating; double doubleflt; } numeric;
  VisColor color;
  VisPalette pal;
  VisObject *objdata;
  VisList callbacks;
};
VisParamContainer *visual_param_container_new(void);
typedef struct _VisUIWidget VisUIWidget;

/* ---- plugins ---- */
#define VISUAL_PLUGIN_API_VERSION 3004
#define VISUAL_PLUGIN_TYPE_NULL "Libvisual:core:null"
#define VISUAL_PLUGIN_LICENSE_GPL "GPL"
#define VISUAL_PLUGIN_LICENSE_LGPL "LGPL"
#define VISUAL_PLUGIN_LICENSE_BSD "BSD"
#define VISUAL_PLUGIN_VERSION_TAG "__lv_plugin_libvisual_api_version"
#define VISUAL_PLUGIN_API_VERSION_VALIDATOR VISUAL_C_LINKAGE const int __lv_plugin_libvisual_api_version = VISUAL_PLUGIN_API_VERSION;
typedef enum { VISUAL_PLUGIN_FLAG_NONE = 0, VISUAL_PLUGIN_FLAG_NOT_REENTRANT = 1, VISUAL_PLUGIN_FLAG_SPECIAL = 2 } VisPluginFlags;
typedef enum {
  VISUAL_PLUGIN_TYPE_DEPTH_NONE, VISUAL_PLUGIN_TYPE_DEPTH_DOMAIN, VISUAL_PLUGIN_TYPE_DEPTH_PACKAGE, VISUAL_PLUGIN_TYPE_DEPTH_TYPE
} VisPluginTypeDepth;
typedef struct _VisPluginRef VisPluginRef;
typedef struct _VisPluginInfo VisPluginInfo;
typedef struct _VisPluginData VisPluginData;
typedef struct _VisPluginEnviron VisPluginEnviron;
typedef const VisPluginInfo *(*VisPluginGetInfoFunc)(int *count);
typedef int (*VisPluginInitFunc)(VisPluginData *plugin);
typedef int (*VisPluginCleanupFunc)(VisPluginData *plugin);
typedef int (*VisPluginEventsFunc)(VisPluginData *plugin, VisEventQueue *events);
struct _VisPluginRef { VisObject object; char *file; int index; int usecount; VisPluginInfo *info; };
struct _VisPluginInfo {
  VisObject object;
  char *type;
  char *plugname;
  char *name;
  char *author;
  char *version;
  char *about;
  char *help;
  char *license;
  VisPluginInitFunc init;
  VisPluginCleanupFunc cleanup;
  VisPluginEventsFunc events;
  int flags;
  VisObject *plugin;
};
struct _VisPluginData {
  VisObject object;
  VisPluginRef *ref;
  VisPluginInfo *info;
  VisEventQueue eventqueue;
  VisParamContainer *params;
  VisUIWidget *userinterface;
  int plugflags;
  VisRandomContext random;
  int realized;
  void *handle;
  VisList environment;
};
struct _VisPluginEnviron { VisObject object; const char *type; VisObject *environment; };
#define VISUAL_PLUGINREF(o) VISUAL_CHECK_CAST((o), VisPluginRef)
#define VISUAL_PLUGININFO(o) VISUAL_CHECK_CAST((o), VisPluginInfo)
#define VISUAL_PLUGINDATA(o) VISUAL_CHECK_CAST((o), VisPluginData)
VisPluginInfo *visual_plugin_info_new(void);
int visual_plugin_info_copy(VisPluginInfo *dest, VisPluginInfo *src);
int visual_plugin_events_pump(VisPluginData *plugin);
VisEventQueue *visual_plugin_get_eventqueue(VisPluginData *plugin);
int visual_plugin_set_userinterface(VisPluginData *plugin, VisUIWidget *widget);
VisUIWidget *visual_plugin_get_userinterface(VisPluginData *plugin);
VisPluginInfo *visual_plugin_get_info(VisPluginData *plugin);
VisParamContainer *visual_plugin_get_params(VisPluginData *plugin);
VisRandomContext *visual_plugin_get_random_context(VisPluginData *plugin);
void *visual_plugin_get_specific(VisPluginData *plugin);
VisPluginRef *visual_plugin_ref_new(void);
VisPluginData *visual_plugin_new(void);
VisList *visual_plugin_get_registry(void);
VisList *visual_plugin_registry_filter(VisList *pluglist, const char *domain);
const char *visual_plugin_get_next_by_name(VisList *list, const char *name);
const char *visual_plugin_get_prev_by_name(VisList *list, const char *name);
int visual_plugin_unload(VisPluginData *plugin);
VisPluginData *visual_plugin_load(VisPluginRef *ref);
int visual_plugin_realize(VisPluginData *plugin);
VisPluginRef **visual_plugin_get_references(const char *pluginpath, int *count);
VisList *visual_plugin_get_list(const char **paths, int ignore_non_existing);
VisPluginRef *visual_plugin_find(VisList *list, const char *name);
int visual_plugin_get_api_version(void);
const char *visual_plugin_type_get_domain(const char *type);
const char *visual_plugin_type_get_package(const char *type);
const char *visual_plugin_type_get_type(const char *type);
VisPluginTypeDepth visual_plugin_type_get_depth(const char *type);
int visual_plugin_type_member_of(const char *domain, const char *type);
const char *visual_plugin_type_get_flags(const char *type);
int visual_plugin_type_has_flag(const char *type, const char *flag);
VisPluginEnviron *visual_plugin_environ_new(const char *type, VisObject *envobj);
int visual_plugin_environ_add(VisPluginData *plugin, VisPluginEnviron *enve);
int visual_plugin_environ_remove(VisPluginData *plugin, const char *type);
VisObject *visual_plugin_environ_get(VisPluginData *plugin, const char *type);

/* ---- actors ---- */
#define VISUAL_PLUGIN_TYPE_ACTOR "Libvisual:core:actor"
#define VISUAL_ACTOR_PLUGIN_ENVIRON "Libvisual:core:actor:environ"
typedef struct _VisActor VisActor;
typedef struct _VisActorPluginEnviron VisActorPluginEnviron;
typedef struct _VisActorPlugin VisActorPlugin;
typedef int (*VisPluginActorRequisitionFunc)(VisPluginData *plugin, int *width, int *height);
typedef VisPalette *(*VisPluginActorPaletteFunc)(VisPluginData *plugin);
typedef int (*VisPluginActorRenderFunc)(VisPluginData *plugin, VisVideo *video, VisAudio *audio);
struct _VisActor {
  VisObject object;
  VisPluginData *plugin;
  VisVideo *video;
  VisVideo *transform;
  VisVideo *fitting;
  VisPalette *ditherpal;
  VisSongInfo songcompare;
};
struct _VisActorPluginEnviron { VisObject object; int fps; };
struct _VisActorPlugin {
  VisObject object;
  VisPluginActorRequisitionFunc requisition;
  VisPluginActorPaletteFunc palette;
  VisPluginActorRenderFunc render;
  VisSongInfo songinfo;
  VisVideoAttributeOptions vidoptions;
};
#define VISUAL_ACTOR(o) VISUAL_CHECK_CAST((o), VisActor)
#define VISUAL_ACTOR_PLUGIN(o) VISUAL_CHECK_CAST((o), VisActorPlugin)
VisPluginData *visual_actor_get_plugin(VisActor *actor);
VisList *visual_actor_get_list(void);
const char *visual_actor_get_next_by_name_gl(const char *name);
const char *visual_actor_get_prev_by_name_gl(const char *name);
const char *visual_actor_get_next_by_name_nogl(const char *name);
const char *visual_actor_get_prev_by_name_nogl(const char *name);
const char *visual_actor_get_next_by_name(const char *name);
const char *visual_actor_get_prev_by_name(const char *name);
int visual_actor_valid_by_name(const char *name);
VisActor *visual_actor_new(const char *actorname);
int visual_actor_init(VisActor *actor, const char *actorname);
int visual_actor_realize(VisActor *actor);
VisSongInfo *visual_actor_get_songinfo(VisActor *actor);
VisPalette *visual_actor_get_palette(VisActor *actor);
int visual_actor_video_negotiate(VisActor *actor, int rundepth, int noevent, int forced);
int visual_actor_get_supported_depth(VisActor *actor);
VisVideoAttributeOptions *visual_actor_get_video_attribute_options(VisActor *actor);
int visual_actor_set_video(VisActor *actor, VisVideo *video);
int visual_actor_run(VisActor *actor, VisAudio *audio);

/* ---- rectangles, utils, cpu, threads, math ---- */
typedef int VisKey;
int visual_rectangle_set(VisRectangle *rect, int x, int y, int width, int height);
VisRectangle *visual_rectangle_new(int x, int y, int width, int height);
int visual_rectangle_copy(VisRectangle *dest, VisRectangle *src);
int visual_rectangle_clip(VisRectangle *dest, VisRectangle *within, VisRectangle *src);
int visual_rectangle_is_empty(VisRectangle *rect);
int visual_rectangle_within(VisRectangle *dest, VisRectangle *src);
int visual_rectangle_within_partially(VisRectangle *dest, VisRectangle *src);
int visual_rectangle_position_within(VisRectangle *rect, int x, int y);
int visual_rectangle_normalise(VisRectangle *rect);
int visual_rectangle_normalise_to(VisRectangle *dest, VisRectangle *src);
int visual_rectangle_denormalise_values(VisRectangle *rect, float fx, float fy, int32_t *x, int32_t *y);
int visual_rectangle_denormalise_values_neg(VisRectangle *rect, float fx, float fy, int32_t *x, int32_t *y);
int visual_rectangle_denormalise_many_values(VisRectangle *rect, float *fxlist, float *fylist, int32_t *xlist, int32_t *ylist, int size);
int visual_rectangle_denormalise_many_values_neg(VisRectangle *rect, float *fxlist, float *fylist, int32_t *xlist, int32_t *ylist, int size);
int visual_utils_is_power_of_2(int n);
typedef enum { VISUAL_CPU_TYPE_MIPS, VISUAL_CPU_TYPE_ALPHA, VISUAL_CPU_TYPE_SPARC, VISUAL_CPU_TYPE_X86, VISUAL_CPU_TYPE_POWERPC, VISUAL_CPU_TYPE_OTHER } VisCPUType;
typedef struct _VisCPU VisCPU;
struct _VisCPU {
  VisObject object;
  VisCPUType type;
  int nrcpu;
  int x86cpuType;
  int cacheline;
  int hasTSC, hasMMX, hasMMX2, hasSSE, hasSSE2, has3DNow, has3DNowExt, hasAltiVec;
  int enabledTSC, enabledMMX, enabledMMX2, enabledSSE, enabledSSE2, enabled3DNow, enabled3DNowExt, enabledAltiVec;
};
void visual_cpu_initialize(void);
VisCPU *visual_cpu_get_caps(void);
int visual_cpu_get_tsc(void);
int visual_cpu_get_mmx(void);
int visual_cpu_get_mmx2(void);
int visual_cpu_get_sse(void);
int visual_cpu_get_sse2(void);
int visual_cpu_get_3dnow(void);
int visual_cpu_get_3dnow2(void);
int visual_cpu_get_altivec(void);
int visual_cpu_set_tsc(int enabled);
int visual_cpu_set_mmx(int enabled);
int visual_cpu_set_mmx2(int enabled);
int visual_cpu_set_sse(int enabled);
int visual_cpu_set_sse2(int enabled);
int visual_cpu_set_3dnow(int enabled);
int visual_cpu_set_3dnow2(int enabled);
int visual_cpu_set_altivec(int enabled);
typedef struct _VisThread VisThread;
typedef struct _VisMutex VisMutex;
typedef void *(*VisThreadFunc)(void *data);
int visual_thread_initialize(void);
int visual_thread_is_initialized(void);
int visual_thread_is_supported(void);
void visual_thread_enable(int enabled);
int visual_thread_is_enabled(void);
VisThread *visual_thread_create(VisThreadFunc func, void *data, int joinable);
int visual_thread_free(VisThread *thread);
void *visual_thread_join(VisThread *thread);
void visual_thread_exit(void *retval);
void visual_thread_yield(void);
VisMutex *visual_mutex_new(void);
int visual_mutex_init(VisMutex *mutex);
int visual_mutex_free(VisMutex *mutex);
int visual_mutex_lock(VisMutex *mutex);
int visual_mutex_trylock(VisMutex *mutex);
int visual_mutex_unlock(VisMutex *mutex);
int visual_os_scheduler_yield(void);
int visual_os_scheduler_realtime_start(void);
int visual_os_scheduler_realtime_stop(void);
void *visual_gl_get_proc_address(char *procname);
int visual_math_vectorized_floats_to_int32s(int32_t *ints, float *flts, visual_size_t n);
int visual_math_vectorized_floats_to_int32s_multiply(int32_t *ints, float *flts, visual_size_t n, float multiplier);
int visual_math_vectorized_floats_to_int32s_multiply_denormalise(int32_t *ints, float *flts, visual_size_t n, float multiplier);
int visual_math_vectorized_int32s_to_floats(float *flts, int32_t *ints, visual_size_t n);
int visual_math_vectorized_int32s_to_floats_multiply(float *flts, int32_t *ints, visual_size_t n, float multiplier);
int visual_math_vectorized_multiplier_floats_const_float(float *dest, float *src, visual_size_t n, float multiplier);
int visual_math_vectorized_multiplier_floats_floats(float *dest, float *src1, float *src2, visual_size_t n);
int visual_math_vectorized_add_floats_const_float(float *dest, float *src, visual_size_t n, float adder);
int visual_math_vectorized_substract_floats_const_float(float *dest, float *src, visual_size_t n, float substracter);
int visual_math_vectorized_sqrt_floats(float *dest, float *src, visual_size_t n);
int visual_math_vectorized_complex_to_norm(float *dest, float *real, float *imag, visual_size_t n);
int visual_math_vectorized_complex_to_norm_scale(float *dest, float *real, float *imag, visual_size_t n, float scaler);
typedef struct _VisDFT VisDFT;
struct _VisDFT { VisObject object; unsigned int samples_in; unsigned int spectrum_size; float *real; float *imag; int brute_force; };
int visual_fourier_initialize(void);
int visual_fourier_deinitialize(void);
int visual_fourier_is_initialized(void);
VisDFT *visual_dft_new(unsigned int samples_out, unsigned int samples_in);
int visual_dft_init(VisDFT *fourier, unsigned int samples_out, unsigned int samples_in);
int visual_dft_perform(VisDFT *fourier, float *output, float *input);
int visual_dft_log_scale(float *output, float *input, int size);
int visual_dft_log_scale_standard(float *output, float *input, int size);
int visual_dft_log_scale_custom(float *output, float *input, int size, float log_scale_divisor);

/* ---- hash tables, ring buffers, caches, config ---- */
typedef struct _VisHashmap VisHashmap;
typedef struct _VisHashmapEntry VisHashmapEntry;
typedef struct _VisHashmapChainEntry VisHashmapChainEntry;
typedef enum { VISUAL_HASHMAP_KEY_TYPE_NONE = 0, VISUAL_HASHMAP_KEY_TYPE_INTEGER = 1, VISUAL_HASHMAP_KEY_TYPE_STRING = 2 } VisHashmapKeyType;
struct _VisHashmap { VisCollection collection; int tablesize; int size; VisHashmapEntry *table; };
struct _VisHashmapEntry { VisList list; };
struct _VisHashmapChainEntry { VisHashmapKeyType keytype; void *data; union { uint32_t integer; char *string; } key; };
VisHashmap *visual_hashmap_new(VisCollectionDestroyerFunc destroyer);
int visual_hashmap_init(VisHashmap *hashmap, VisCollectionDestroyerFunc destroyer);
int visual_hashmap_put(VisHashmap *hashmap, void *key, VisHashmapKeyType keytype, void *data);
int visual_hashmap_put_integer(VisHashmap *hashmap, uint32_t key, void *data);
int visual_hashmap_put_string(VisHashmap *hashmap, char *key, void *data);
void *visual_hashmap_get(VisHashmap *hashmap, void *key, VisHashmapKeyType keytype);
void *visual_hashmap_get_integer(VisHashmap *hashmap, uint32_t key);
void *visual_hashmap_get_string(VisHashmap *hashmap, char *key);
int visual_hashmap_remove(VisHashmap *hashmap, void *key, VisHashmapKeyType keytype, int destroy);
int visual_hashmap_remove_integer(VisHashmap *hashmap, uint32_t key, int destroy);
int visual_hashmap_remove_string(VisHashmap *hashmap, char *key, int destroy);
int visual_hashmap_set_table_size(VisHashmap *hashmap, int tablesize);
int visual_hashmap_get_table_size(VisHashmap *hashmap);

typedef struct _VisHashlist VisHashlist;
typedef struct _VisHashlistEntry VisHashlistEntry;
struct _VisHashlist { VisCollection collection; int size; VisList *list; VisHashmap *index; };
struct _VisHashlistEntry { char *key; void *data; };
VisHashlist *visual_hashlist_new(VisCollectionDestroyerFunc destroyer, int size);
int visual_hashlist_init(VisHashlist *hashlist, VisCollectionDestroyerFunc destroyer, int size);
int visual_hashlist_set_size(VisHashlist *hashlist, int size);
int visual_hashlist_put(VisHashlist *hashlist, char *key, void *data);
void *visual_hashlist_get(VisHashlist *hashlist, char *key);
int visual_hashlist_remove(VisHashlist *hashlist, char *key);
int visual_hashlist_remove_list_entry(VisHashlist *hashlist, VisListEntry *le);
int visual_hashlist_clear(VisHashlist *hashlist);
VisList *visual_hashlist_get_list(VisHashlist *hashlist);

typedef struct _VisRingBufferEntry VisRingBufferEntry;
typedef VisBuffer *(*VisRingBufferDataFunc)(VisRingBuffer *ringbuffer, VisRingBufferEntry *entry);
typedef void (*VisRingBufferDestroyFunc)(VisRingBufferEntry *entry);
typedef int (*VisRingBufferSizeFunc)(VisRingBuffer *ringbuffer, VisRingBufferEntry *entry);
typedef enum { VISUAL_RINGBUFFER_ENTRY_TYPE_NONE = 0, VISUAL_RINGBUFFER_ENTRY_TYPE_BUFFER = 1, VISUAL_RINGBUFFER_ENTRY_TYPE_FUNCTION = 2 } VisRingBufferEntryType;
struct _VisRingBufferEntry {
  VisObject object;
  VisRingBufferEntryType type;
  VisRingBufferDataFunc datafunc;
  VisRingBufferDestroyFunc destroyfunc;
  VisRingBufferSizeFunc sizefunc;
  VisBuffer *buffer;
  void *functiondata;
};
struct _VisRingBuffer { VisObject object; VisList *entries; };
VisRingBuffer *visual_ringbuffer_new(void);
int visual_ringbuffer_init(VisRingBuffer *ringbuffer);
VisRingBufferEntry *visual_ringbuffer_entry_new(VisBuffer *buffer);
VisRingBufferEntry *visual_ringbuffer_entry_new_function(VisRingBufferDataFunc datafunc, VisRingBufferDestroyFunc destroyfunc, VisRingBufferSizeFunc sizefunc, void *functiondata);
int visual_ringbuffer_entry_init(VisRingBufferEntry *entry, VisBuffer *buffer);
int visual_ringbuffer_entry_init_function(VisRingBufferEntry *entry, VisRingBufferDataFunc datafunc, VisRingBufferDestroyFunc destroyfunc, VisRingBufferSizeFunc sizefunc, void *functiondata);
void *visual_ringbuffer_entry_get_functiondata(VisRingBufferEntry *entry);
VisList *visual_ringbuffer_get_list(VisRingBuffer *ringbuffer);
int visual_ringbuffer_add_entry(VisRingBuffer *ringbuffer, VisRingBufferEntry *entry);
int visual_ringbuffer_add_buffer(VisRingBuffer *ringbuffer, VisBuffer *buffer);
int visual_ringbuffer_add_buffer_by_data(VisRingBuffer *ringbuffer, void *data, int nbytes);
int visual_ringbuffer_add_function(VisRingBuffer *ringbuffer, VisRingBufferDataFunc datafunc, VisRingBufferDestroyFunc destroyfunc, VisRingBufferSizeFunc sizefunc, void *functiondata);
int visual_ringbuffer_get_size(VisRingBuffer *ringbuffer);
int visual_ringbuffer_get_data(VisRingBuffer *ringbuffer, VisBuffer *data, int nbytes);
int visual_ringbuffer_get_data_from_end(VisRingBuffer *ringbuffer, VisBuffer *data, int nbytes);
int visual_ringbuffer_get_data_without_wrap(VisRingBuffer *ringbuffer, VisBuffer *data, int nbytes);
int visual_ringbuffer_get_data_offset(VisRingBuffer *ringbuffer, VisBuffer *data, int offset, int nbytes);
VisBuffer *visual_ringbuffer_get_data_new(VisRingBuffer *ringbuffer, int nbytes);
VisBuffer *visual_ringbuffer_get_data_new_without_wrap(VisRingBuffer *ringbuffer, int nbytes);

typedef struct _VisCache VisCache;
typedef struct _VisCacheEntry VisCacheEntry;
struct _VisCache {
  VisObject object;
  VisCollectionDestroyerFunc destroyer;
  int size;
  int withmaxage;
  VisTime maxage;
  int reqreset;
  VisList *list;
  VisHashmap *index;
};
struct _VisCacheEntry { VisTimer timer; char *key; void *data; };
VisCache *visual_cache_new(VisCollectionDestroyerFunc destroyer, int size, VisTime *maxage, int reqreset);
int visual_cache_init(VisCache *cache, VisCollectionDestroyerFunc destroyer, int size, VisTime *maxage, int reqreset);
int visual_cache_set_limits(VisCache *cache, int size, VisTime *maxage);
int visual_cache_put(VisCache *cache, char *key, void *data);
int visual_cache_remove(VisCache *cache, char *key);
void *visual_cache_get(VisCache *cache, char *key);
int visual_cache_clear(VisCache *cache);
int visual_cache_flush_outdated(VisCache *cache);
VisList *visual_cache_get_list(VisCache *cache);

typedef struct _VisConfigRegistry VisConfigRegistry;
typedef struct _VisConfigRegistrySection VisConfigRegistrySection;
struct _VisConfigRegistry { VisObject object; char *filename; VisList sections; };
struct _VisConfigRegistrySection { VisObject object; char *name; char *data; int datalength; };
VisConfigRegistry *visual_config_registry_new(void);
VisConfigRegistry *visual_config_registry_open(const char *configfile);
VisConfigRegistrySection *visual_config_registry_section_new(void);
VisConfigRegistrySection *visual_config_registry_section_open(const char *name, const char *configfile);
int visual_config_registry_add(VisConfigRegistry *registry, VisConfigRegistrySection *rsection);
VisConfigRegistrySection *visual_config_registry_find(VisConfigRegistry *registry, const char *name);
int visual_config_registry_remove(VisConfigRegistry *registry, const char *name);
int visual_config_registry_write(VisConfigRegistry *registry, VisConfigRegistrySection *rsection);
int visual_config_registry_write_by_data(VisConfigRegistry *registry, const char *name, const char *data, int datalength);
int visual_config_registry_sync(VisConfigRegistry *registry);
int visual_bitmap_load(VisVideo *video, const char *filename);
VisVideo *visual_bitmap_load_new_video(const char *filename);

/* ---- events, parameters, song info ---- */
int visual_event_init(VisEvent *event);
VisEvent *visual_event_new(void);
int visual_event_copy(VisEvent *dest, VisEvent *src);
int visual_event_queue_poll(VisEventQueue *eventqueue, VisEvent *event);
int visual_event_queue_poll_by_reference(VisEventQueue *eventqueue, VisEvent **event);
int visual_event_queue_add(VisEventQueue *eventqueue, VisEvent *event);
int visual_event_queue_add_keyboard(VisEventQueue *eventqueue, VisKey keysym, int keymod, VisKeyState state);
int visual_event_queue_add_mousemotion(VisEventQueue *eventqueue, int x, int y);
int visual_event_queue_add_mousebutton(VisEventQueue *eventqueue, int button, VisMouseState state, int x, int y);
int visual_event_queue_add_resize(VisEventQueue *eventqueue, VisVideo *video, int width, int height);
int visual_event_queue_add_newsong(VisEventQueue *eventqueue, VisSongInfo *songinfo);
int visual_event_queue_add_param(VisEventQueue *eventqueue, void *param);
int visual_event_queue_add_visibility(VisEventQueue *eventqueue, int is_visible);
int visual_event_queue_add_quit(VisEventQueue *eventqueue, int pass_zero_please);
int visual_event_queue_add_generic(VisEventQueue *eventqueue, int eid, int param_int, void *param_ptr);

VisParamEntry *visual_param_entry_new(char *name);
int visual_param_entry_set_name(VisParamEntry *param, char *name);
char *visual_param_entry_get_name(VisParamEntry *param);
int visual_param_entry_is(VisParamEntry *param, const char *name);
VisParamEntryType visual_param_entry_get_type(VisParamEntry *param);
int visual_param_entry_add_callback(VisParamEntry *param, VisParamChangedCallbackFunc callback, void *priv);
int visual_param_entry_remove_callback(VisParamEntry *param, int id);
int visual_param_entry_notify_callbacks(VisParamEntry *param);
int visual_param_entry_changed(VisParamEntry *param);
int visual_param_entry_compare(VisParamEntry *src1, VisParamEntry *src2);
int visual_param_entry_set_from_param(VisParamEntry *param, VisParamEntry *src);
int visual_param_entry_set_string(VisParamEntry *param, char *string);
int visual_param_entry_set_integer(VisParamEntry *param, int integer);
int visual_param_entry_set_float(VisParamEntry *param, float floating);
int visual_param_entry_set_double(VisParamEntry *param, double doubleflt);
int visual_param_entry_set_color(VisParamEntry *param, uint8_t r, uint8_t g, uint8_t b);
int visual_param_entry_set_color_by_color(VisParamEntry *param, VisColor *color);
int visual_param_entry_set_palette(VisParamEntry *param, VisPalette *pal);
int visual_param_entry_set_object(VisParamEntry *param, VisObject *object);
char *visual_param_entry_get_string(VisParamEntry *param);
int visual_param_entry_get_integer(VisParamEntry *param);
float visual_param_entry_get_float(VisParamEntry *param);
double visual_param_entry_get_double(VisParamEntry *param);
VisColor *visual_param_entry_get_color(VisParamEntry *param);
VisPalette *visual_param_entry_get_palette(VisParamEntry *param);
VisObject *visual_param_entry_get_object(VisParamEntry *param);
int visual_param_container_set_eventqueue(VisParamContainer *paramcontainer, VisEventQueue *eventqueue);
VisEventQueue *visual_param_container_get_eventqueue(VisParamContainer *paramcontainer);
int visual_param_container_add(VisParamContainer *paramcontainer, VisParamEntry *param);
int visual_param_container_add_many(VisParamContainer *paramcontainer, VisParamEntry *params);
int visual_param_container_remove(VisParamContainer *paramcontainer, const char *name);
int visual_param_container_copy(VisParamContainer *destcont, VisParamContainer *srccont);
int visual_param_container_copy_match(VisParamContainer *destcont, VisParamContainer *srccont);
VisParamEntry *visual_param_container_get(VisParamContainer *paramcontainer, const char *name);

int visual_songinfo_set_type(VisSongInfo *songinfo, VisSongInfoType type);
int visual_songinfo_free_strings(VisSongInfo *songinfo);
int visual_songinfo_set_length(VisSongInfo *songinfo, int length);
int visual_songinfo_set_elapsed(VisSongInfo *songinfo, int elapsed);
int visual_songinfo_set_simple_name(VisSongInfo *songinfo, char *name);
int visual_songinfo_set_artist(VisSongInfo *songinfo, char *artist);
int visual_songinfo_set_album(VisSongInfo *songinfo, char *album);
int visual_songinfo_set_song(VisSongInfo *songinfo, char *song);
int visual_songinfo_set_cover(VisSongInfo *songinfo, VisVideo *cover);
int visual_songinfo_mark(VisSongInfo *songinfo);
long visual_songinfo_age(VisSongInfo *songinfo);
int visual_songinfo_copy(VisSongInfo *dest, VisSongInfo *src);
int visual_songinfo_compare(VisSongInfo *s1, VisSongInfo *s2);

/* ---- audio, video and palette extras ---- */
int visual_audio_samplepool_add(VisAudioSamplePool *samplepool, VisAudioSample *sample, char *channelid);
int visual_audio_samplepool_channel_add(VisAudioSamplePoolChannel *channel, VisAudioSample *sample);
VisAudioSample *visual_audio_sample_new(VisBuffer *buffer, VisTime *timestamp, VisAudioSampleFormatType format, VisAudioSampleRateType rate);
int visual_audio_sample_init(VisAudioSample *sample, VisBuffer *buffer, VisTime *timestamp, VisAudioSampleFormatType format, VisAudioSampleRateType rate);
int visual_audio_sample_has_internal(VisAudioSample *sample);
int visual_audio_sample_transform_format(VisAudioSample *dest, VisAudioSample *src, VisAudioSampleFormatType format);
int visual_audio_sample_transform_rate(VisAudioSample *dest, VisAudioSample *src, VisAudioSampleRateType rate);
int visual_audio_sample_buffer_mix(VisBuffer *dest, VisBuffer *src, int divide, float multiplier);
int visual_audio_sample_buffer_mix_many(VisBuffer *dest, int divide, int channels, ...);
int visual_audio_get_sample_mixed(VisAudio *audio, VisBuffer *buffer, int divide, int channels, ...);
int visual_audio_get_sample_mixed_simple(VisAudio *audio, VisBuffer *buffer, int channels, ...);
int visual_audio_get_sample_mixed_category(VisAudio *audio, VisBuffer *buffer, char *category, int divide);
int visual_audio_get_sample_mixed_all(VisAudio *audio, VisBuffer *buffer, int divide);
VisColor *visual_palette_color_cycle(VisPalette *pal, float rate);
int visual_random_context_decide(VisRandomContext *rcontext, float a);
double visual_random_context_double(VisRandomContext *rcontext);
int visual_video_blit_overlay_rectangle(VisVideo *dest, VisRectangle *drect, VisVideo *src, VisRectangle *srect, int alpha);
int visual_video_blit_overlay_rectangle_custom(VisVideo *dest, VisRectangle *drect, VisVideo *src, VisRectangle *srect, VisVideoCustomCompositeFunc compfunc);
int visual_video_blit_overlay_rectangle_scale(VisVideo *dest, VisRectangle *drect, VisVideo *src, VisRectangle *srect, int alpha, VisVideoScaleMethod scale_method);
int visual_video_blit_overlay_rectangle_scale_custom(VisVideo *dest, VisRectangle *drect, VisVideo *src, VisRectangle *srect, VisVideoScaleMethod scale_method, VisVideoCustomCompositeFunc compfunc);
int visual_video_blit_overlay_custom(VisVideo *dest, VisVideo *src, int x, int y, VisVideoCustomCompositeFunc compfunc);
VisVideoCustomCompositeFunc visual_video_composite_get_function(VisVideo *dest, VisVideo *src, int alpha);
int visual_video_depth_transform(VisVideo *viddest, VisVideo *vidsrc);
int visual_video_fill_alpha(VisVideo *video, uint8_t density);
int visual_video_fill_alpha_color(VisVideo *video, VisColor *color, uint8_t density);
int visual_video_fill_alpha_rectangle(VisVideo *video, uint8_t density, VisRectangle *rect);
int visual_video_fill_color_rectangle(VisVideo *video, VisColor *color, VisRectangle *rect);
int visual_video_mirror(VisVideo *dest, VisVideo *src, VisVideoMirrorOrient orient);
VisVideo *visual_video_mirror_new(VisVideo *src, VisVideoMirrorOrient orient);
int visual_video_region_sub(VisVideo *dest, VisVideo *src, VisRectangle *rect);
int visual_video_region_sub_all(VisVideo *dest, VisVideo *src);
int visual_video_region_sub_by_values(VisVideo *dest, VisVideo *src, int x, int y, int width, int height);
int visual_video_region_sub_with_boundary(VisVideo *dest, VisRectangle *drect, VisVideo *src, VisRectangle *srect);
int visual_video_rotate(VisVideo *dest, VisVideo *src, VisVideoRotateDegrees degrees);
VisVideo *visual_video_rotate_new(VisVideo *src, VisVideoRotateDegrees degrees);
int visual_video_scale(VisVideo *dest, VisVideo *src, VisVideoScaleMethod scale_method);
int visual_video_scale_depth(VisVideo *dest, VisVideo *src, VisVideoScaleMethod scale_method);
VisVideo *visual_video_scale_new(VisVideo *src, int width, int height, VisVideoScaleMethod scale_method);
VisVideo *visual_video_scale_depth_new(VisVideo *src, int width, int height, VisVideoDepth depth, VisVideoScaleMethod scale_method);
int visual_video_zoom_double(VisVideo *dest, VisVideo *src);

/* ---- input, morph, transform and bin plugins ---- */
#define VISUAL_PLUGIN_TYPE_INPUT "Libvisual:core:input"
#define VISUAL_PLUGIN_TYPE_MORPH "Libvisual:core:morph"
#define VISUAL_PLUGIN_TYPE_TRANSFORM "Libvisual:core:transform"
typedef struct _VisInput VisInput;
typedef struct _VisInputPlugin VisInputPlugin;
typedef int (*VisInputUploadCallbackFunc)(VisInput *input, VisAudio *audio, void *priv);
typedef int (*VisPluginInputUploadFunc)(VisPluginData *plugin, VisAudio *audio);
struct _VisInput { VisObject object; VisPluginData *plugin; VisAudio *audio; VisInputUploadCallbackFunc callback; };
struct _VisInputPlugin { VisObject object; VisPluginInputUploadFunc upload; };
#define VISUAL_INPUT(o) VISUAL_CHECK_CAST((o), VisInput)
#define VISUAL_INPUT_PLUGIN(o) VISUAL_CHECK_CAST((o), VisInputPlugin)
VisList *visual_input_get_list(void);
const char *visual_input_get_next_by_name(const char *name);
const char *visual_input_get_prev_by_name(const char *name);
int visual_input_valid_by_name(const char *name);
VisInput *visual_input_new(const char *inputname);
int visual_input_init(VisInput *input, const char *inputname);
VisPluginData *visual_input_get_plugin(VisInput *input);
int visual_input_set_callback(VisInput *input, VisInputUploadCallbackFunc callback, void *priv);
int visual_input_realize(VisInput *input);
int visual_input_run(VisInput *input);

typedef enum { VISUAL_MORPH_MODE_SET, VISUAL_MORPH_MODE_STEPS, VISUAL_MORPH_MODE_TIME } VisMorphMode;
typedef struct _VisMorph VisMorph;
typedef struct _VisMorphPlugin VisMorphPlugin;
typedef int (*VisPluginMorphPaletteFunc)(VisPluginData *plugin, float rate, VisAudio *audio, VisPalette *pal, VisVideo *src1, VisVideo *src2);
typedef int (*VisPluginMorphApplyFunc)(VisPluginData *plugin, float rate, VisAudio *audio, VisVideo *dest, VisVideo *src1, VisVideo *src2);
struct _VisMorph {
  VisObject object;
  VisPluginData *plugin;
  VisVideo *dest;
  float rate;
  VisPalette morphpal;
  VisTime morphtime;
  VisTimer timer;
  int steps;
  int stepsdone;
  VisMorphMode mode;
};
struct _VisMorphPlugin {
  VisObject object;
  VisPluginMorphPaletteFunc palette;
  VisPluginMorphApplyFunc apply;
  int requests_audio;
  VisVideoAttributeOptions vidoptions;
};
#define VISUAL_MORPH(o) VISUAL_CHECK_CAST((o), VisMorph)
#define VISUAL_MORPH_PLUGIN(o) VISUAL_CHECK_CAST((o), VisMorphPlugin)
VisList *visual_morph_get_list(void);
const char *visual_morph_get_next_by_name(const char *name);
const char *visual_morph_get_prev_by_name(const char *name);
int visual_morph_valid_by_name(const char *name);
VisMorph *visual_morph_new(const char *morphname);
int visual_morph_init(VisMorph *morph, const char *morphname);
VisPluginData *visual_morph_get_plugin(VisMorph *morph);
int visual_morph_realize(VisMorph *morph);
int visual_morph_set_video(VisMorph *morph, VisVideo *video);
int visual_morph_set_rate(VisMorph *morph, float rate);
int visual_morph_set_steps(VisMorph *morph, int steps);
int visual_morph_set_mode(VisMorph *morph, VisMorphMode mode);
int visual_morph_set_time(VisMorph *morph, VisTime *time_);
VisPalette *visual_morph_get_palette(VisMorph *morph);
int visual_morph_requests_audio(VisMorph *morph);
int visual_morph_get_supported_depth(VisMorph *morph);
VisVideoAttributeOptions *visual_morph_get_video_attribute_options(VisMorph *morph);
int visual_morph_is_done(VisMorph *morph);
int visual_morph_run(VisMorph *morph, VisAudio *audio, VisVideo *src1, VisVideo *src2);

typedef struct _VisTransform VisTransform;
typedef struct _VisTransformPlugin VisTransformPlugin;
typedef int (*VisPluginTransformPaletteFunc)(VisPluginData *plugin, VisPalette *pal, VisAudio *audio);
typedef int (*VisPluginTransformVideoFunc)(VisPluginData *plugin, VisVideo *video, VisAudio *audio);
struct _VisTransform { VisObject object; VisPluginData *plugin; VisVideo *video; VisPalette *pal; };
struct _VisTransformPlugin {
  VisObject object;
  VisPluginTransformPaletteFunc palette;
  VisPluginTransformVideoFunc video;
  int requests_audio;
  VisVideoAttributeOptions vidoptions;
};
#define VISUAL_TRANSFORM(o) VISUAL_CHECK_CAST((o), VisTransform)
#define VISUAL_TRANSFORM_PLUGIN(o) VISUAL_CHECK_CAST((o), VisTransformPlugin)
VisList *visual_transform_get_list(void);
const char *visual_transform_get_next_by_name(const char *name);
const char *visual_transform_get_prev_by_name(const char *name);
int visual_transform_valid_by_name(const char *name);
VisTransform *visual_transform_new(const char *transformname);
int visual_transform_init(VisTransform *transform, const char *transformname);
VisPluginData *visual_transform_get_plugin(VisTransform *transform);
int visual_transform_realize(VisTransform *transform);
int visual_transform_set_video(VisTransform *transform, VisVideo *video);
int visual_transform_set_palette(VisTransform *transform, VisPalette *palette);
int visual_transform_get_supported_depth(VisTransform *transform);
VisVideoAttributeOptions *visual_transform_get_video_attribute_options(VisTransform *transform);
int visual_transform_video_negotiate(VisTransform *transform);
int visual_transform_run(VisTransform *transform, VisAudio *audio);
int visual_transform_run_video(VisTransform *transform, VisAudio *audio);
int visual_transform_run_palette(VisTransform *transform, VisAudio *audio);

typedef enum { VISUAL_SWITCH_STYLE_DIRECT, VISUAL_SWITCH_STYLE_MORPH } VisBinSwitchStyle;
typedef enum { VISUAL_BIN_DEPTH_LOWEST, VISUAL_BIN_DEPTH_HIGHEST } VisBinDepth;
typedef struct _VisBin VisBin;
struct _VisBin {
  VisObject object;
  int managed;
  VisActor *actor;
  VisVideo *actvideo;
  VisVideo *privvid;
  int actmorphmanaged;
  VisVideo *actmorphvideo;
  VisActor *actmorph;
  int inputmanaged;
  VisInput *input;
  int morphmanaged;
  VisMorph *morph;
  int morphstyle;
  int morphing;
  int morphautomatic;
  int morphsteps;
  int morphstepsdone;
  float morphrate;
  VisMorphMode morphmode;
  VisTime morphtime;
  int depthpreferred;
  int depthflag;
  int depthold;
  int depth;
  int depthchanged;
  int depthfromGL;
  int depthforced;
  int depthforcedmain;
};
#define VISUAL_BIN(o) VISUAL_CHECK_CAST((o), VisBin)
VisBin *visual_bin_new(void);
int visual_bin_realize(VisBin *bin);
int visual_bin_set_video(VisBin *bin, VisVideo *video);
int visual_bin_set_supported_depth(VisBin *bin, int depthflag);
int visual_bin_set_preferred_depth(VisBin *bin, VisBinDepth depthpreferred);
int visual_bin_set_depth(VisBin *bin, int depth);
int visual_bin_get_depth(VisBin *bin);
int visual_bin_depth_changed(VisBin *bin);
int visual_bin_connect(VisBin *bin, VisActor *actor, VisInput *input);
int visual_bin_connect_by_names(VisBin *bin, char *actname, char *inname);
VisActor *visual_bin_get_actor(VisBin *bin);
int visual_bin_set_actor(VisBin *bin, VisActor *actor);
VisInput *visual_bin_get_input(VisBin *bin);
int visual_bin_set_input(VisBin *bin, VisInput *input);
VisMorph *visual_bin_get_morph(VisBin *bin);
int visual_bin_set_morph(VisBin *bin, VisMorph *morph);
int visual_bin_set_morph_by_name(VisBin *bin, char *morphname);
VisPalette *visual_bin_get_palette(VisBin *bin);
int visual_bin_switch_actor(VisBin *bin, VisActor *actor);
int visual_bin_switch_actor_by_name(VisBin *bin, char *actname);
int visual_bin_switch_finalize(VisBin *bin);
int visual_bin_switch_set_style(VisBin *bin, VisBinSwitchStyle style);
int visual_bin_switch_set_automatic(VisBin *bin, int automatic);
int visual_bin_switch_set_steps(VisBin *bin, int steps);
int visual_bin_switch_set_mode(VisBin *bin, VisMorphMode mode);
int visual_bin_switch_set_rate(VisBin *bin, float rate);
int visual_bin_switch_set_time(VisBin *bin, long sec, long usec);
int visual_bin_sync(VisBin *bin, int noevent);
int visual_bin_run(VisBin *bin);

/* ---- user interface descriptions ---- */
typedef enum {
  VISUAL_WIDGET_TYPE_NULL = 0, VISUAL_WIDGET_TYPE_WIDGET, VISUAL_WIDGET_TYPE_CONTAINER, VISUAL_WIDGET_TYPE_BOX, VISUAL_WIDGET_TYPE_TABLE,
  VISUAL_WIDGET_TYPE_NOTEBOOK, VISUAL_WIDGET_TYPE_FRAME, VISUAL_WIDGET_TYPE_LABEL, VISUAL_WIDGET_TYPE_IMAGE, VISUAL_WIDGET_TYPE_SEPARATOR,
  VISUAL_WIDGET_TYPE_MUTATOR, VISUAL_WIDGET_TYPE_RANGE, VISUAL_WIDGET_TYPE_ENTRY, VISUAL_WIDGET_TYPE_SLIDER, VISUAL_WIDGET_TYPE_NUMERIC,
  VISUAL_WIDGET_TYPE_COLOR, VISUAL_WIDGET_TYPE_COLORBUTTON, VISUAL_WIDGET_TYPE_COLORPALETTE, VISUAL_WIDGET_TYPE_CHOICE, VISUAL_WIDGET_TYPE_POPUP,
  VISUAL_WIDGET_TYPE_LIST, VISUAL_WIDGET_TYPE_RADIO, VISUAL_WIDGET_TYPE_CHECKBOX
} VisUIWidgetType;
typedef enum { VISUAL_ORIENT_TYPE_NONE, VISUAL_ORIENT_TYPE_HORIZONTAL, VISUAL_ORIENT_TYPE_VERTICAL } VisUIOrientType;
typedef struct _VisUIContainer VisUIContainer;
typedef struct _VisUIBox VisUIBox;
typedef struct _VisUITable VisUITable;
typedef struct _VisUINotebook VisUINotebook;
typedef struct _VisUIFrame VisUIFrame;
typedef struct _VisUILabel VisUILabel;
typedef struct _VisUIImage VisUIImage;
typedef struct _VisUISeparator VisUISeparator;
typedef struct _VisUIMutator VisUIMutator;
typedef struct _VisUIRange VisUIRange;
typedef struct _VisUIEntry VisUIEntry;
typedef struct _VisUISlider VisUISlider;
typedef struct _VisUINumeric VisUINumeric;
typedef struct _VisUIColor VisUIColor;
typedef struct _VisUIColorButton VisUIColorButton;
typedef struct _VisUIColorPalette VisUIColorPalette;
typedef struct _VisUIChoice VisUIChoice;
typedef struct _VisUIPopup VisUIPopup;
typedef struct _VisUIList VisUIList;
typedef struct _VisUIRadio VisUIRadio;
typedef struct _VisUICheckbox VisUICheckbox;
typedef struct _VisUITableEntry VisUITableEntry;
typedef struct _VisUIChoiceList VisUIChoiceList;
typedef struct _VisUIChoiceEntry VisUIChoiceEntry;
struct _VisUIWidget { VisObject object; VisUIWidget *parent; VisUIWidgetType type; const char *tooltip; int width; int height; };
struct _VisUIContainer { VisUIWidget widget; VisUIWidget *child; };
struct _VisUIBox { VisUIContainer container; VisUIOrientType orient; VisList childs; };
struct _VisUITableEntry { VisObject object; int row; int col; VisUIWidget *widget; };
struct _VisUITable { VisUIContainer container; int rows; int cols; VisList childs; };
struct _VisUINotebook { VisUIContainer container; VisList labels; VisList childs; };
struct _VisUIFrame { VisUIContainer container; const char *name; };
struct _VisUILabel { VisUIWidget widget; const char *text; int bold; };
struct _VisUIImage { VisUIWidget widget; VisVideo *image; };
struct _VisUISeparator { VisUIWidget widget; VisUIOrientType orient; };
struct _VisUIMutator { VisUIWidget widget; VisParamEntry *param; };
struct _VisUIRange { VisUIMutator mutator; double min; double max; double step; int precision; };
struct _VisUIEntry { VisUIMutator mutator; int length; };
struct _VisUISlider { VisUIRange range; int showvalue; };
struct _VisUINumeric { VisUIRange range; };
struct _VisUIColor { VisUIMutator mutator; };
struct _VisUIColorButton { VisUIMutator mutator; };
struct _VisUIColorPalette { VisUITable table; };
struct _VisUIChoiceList { VisObject object; int count; VisList choices; };
struct _VisUIChoiceEntry { VisObject object; const char *name; VisParamEntry *value; };
struct _VisUIChoice { VisUIMutator mutator; VisParamEntry *param; VisUIChoiceList choices; };
struct _VisUIPopup { VisUIChoice choice; };
struct _VisUIList { VisUIChoice choice; };
struct _VisUIRadio { VisUIChoice choice; VisUIOrientType orient; };
struct _VisUICheckbox { VisUIChoice choice; const char *name; };
#define VISUAL_UI_WIDGET(o) VISUAL_CHECK_CAST((o), VisUIWidget)
#define VISUAL_UI_CONTAINER(o) VISUAL_CHECK_CAST((o), VisUIContainer)
#define VISUAL_UI_BOX(o) VISUAL_CHECK_CAST((o), VisUIBox)
#define VISUAL_UI_TABLE(o) VISUAL_CHECK_CAST((o), VisUITable)
#define VISUAL_UI_NOTEBOOK(o) VISUAL_CHECK_CAST((o), VisUINotebook)
#define VISUAL_UI_FRAME(o) VISUAL_CHECK_CAST((o), VisUIFrame)
#define VISUAL_UI_LABEL(o) VISUAL_CHECK_CAST((o), VisUILabel)
#define VISUAL_UI_IMAGE(o) VISUAL_CHECK_CAST((o), VisUIImage)
#define VISUAL_UI_SEPARATOR(o) VISUAL_CHECK_CAST((o), VisUISeparator)
#define VISUAL_UI_MUTATOR(o) VISUAL_CHECK_CAST((o), VisUIMutator)
#define VISUAL_UI_RANGE(o) VISUAL_CHECK_CAST((o), VisUIRange)
#define VISUAL_UI_ENTRY(o) VISUAL_CHECK_CAST((o), VisUIEntry)
#define VISUAL_UI_SLIDER(o) VISUAL_CHECK_CAST((o), VisUISlider)
#define VISUAL_UI_NUMERIC(o) VISUAL_CHECK_CAST((o), VisUINumeric)
#define VISUAL_UI_COLOR(o) VISUAL_CHECK_CAST((o), VisUIColor)
#define VISUAL_UI_COLORBUTTON(o) VISUAL_CHECK_CAST((o), VisUIColorButton)
#define VISUAL_UI_COLORPALETTE(o) VISUAL_CHECK_CAST((o), VisUIColorPalette)
#define VISUAL_UI_CHOICE(o) VISUAL_CHECK_CAST((o), VisUIChoice)
#define VISUAL_UI_POPUP(o) VISUAL_CHECK_CAST((o), VisUIPopup)
#define VISUAL_UI_LIST(o) VISUAL_CHECK_CAST((o), VisUIList)
#define VISUAL_UI_RADIO(o) VISUAL_CHECK_CAST((o), VisUIRadio)
#define VISUAL_UI_CHECKBOX(o) VISUAL_CHECK_CAST((o), VisUICheckbox)
#define VISUAL_UI_TABLE_ENTRY(o) VISUAL_CHECK_CAST((o), VisUITableEntry)
#define VISUAL_UI_CHOICE_ENTRY(o) VISUAL_CHECK_CAST((o), VisUIChoiceEntry)
VisList * visual_ui_box_get_childs(VisUIBox *box);
VisUIOrientType visual_ui_box_get_orient(VisUIBox *box);
VisUIWidget * visual_ui_box_new(VisUIOrientType orient);
int visual_ui_box_pack(VisUIBox *box, VisUIWidget *widget);
VisUIWidget * visual_ui_checkbox_new(const char *name, int boolcheck);
int visual_ui_choice_add(VisUIChoice *choice, const char *name, VisParamEntry *value);
int visual_ui_choice_add_many(VisUIChoice *choice, VisParamEntry *paramchoices);
VisUIChoiceEntry * visual_ui_choice_entry_new(const char *name, VisParamEntry *value);
int visual_ui_choice_free_choices(VisUIChoice *choice);
int visual_ui_choice_get_active(VisUIChoice *choice);
VisUIChoiceEntry * visual_ui_choice_get_choice(VisUIChoice *choice, int index);
VisUIChoiceList * visual_ui_choice_get_choices(VisUIChoice *choice);
int visual_ui_choice_set_active(VisUIChoice *choice, int index);
VisUIWidget * visual_ui_color_new(void);
VisUIWidget * visual_ui_colorbutton_new(void);
VisUIWidget * visual_ui_colorpalette_new(void);
int visual_ui_container_add(VisUIContainer *container, VisUIWidget *widget);
VisUIWidget * visual_ui_container_get_child(VisUIContainer *container);
VisUIWidget * visual_ui_entry_new(void);
int visual_ui_entry_set_length(VisUIEntry *entry, int length);
VisUIWidget * visual_ui_frame_new(const char *name);
VisVideo * visual_ui_image_get_video(VisUIImage *image);
VisUIWidget * visual_ui_image_new(VisVideo *video);
int visual_ui_image_set_video(VisUIImage *image, VisVideo *video);
const char * visual_ui_label_get_text(VisUILabel *label);
VisUIWidget * visual_ui_label_new(const char *text, int bold);
int visual_ui_label_set_bold(VisUILabel *label, int bold);
int visual_ui_label_set_text(VisUILabel *label, const char *text);
VisUIWidget * visual_ui_list_new(void);
VisParamEntry * visual_ui_mutator_get_param(VisUIMutator *mutator);
int visual_ui_mutator_set_param(VisUIMutator *mutator, VisParamEntry *param);
int visual_ui_notebook_add(VisUINotebook *notebook, VisUIWidget *widget, char *label);
VisList * visual_ui_notebook_get_childlabels(VisUINotebook *notebook);
VisList * visual_ui_notebook_get_childs(VisUINotebook *notebook);
VisUIWidget * visual_ui_notebook_new(void);
VisUIWidget * visual_ui_numeric_new(void);
VisUIWidget * visual_ui_popup_new(void);
VisUIWidget * visual_ui_radio_new(VisUIOrientType orient);
int visual_ui_range_set_max(VisUIRange *range, double max);
int visual_ui_range_set_min(VisUIRange *range, double min);
int visual_ui_range_set_precision(VisUIRange *range, int precision);
int visual_ui_range_set_properties(VisUIRange *range, double min, double max, double step, int precision);
int visual_ui_range_set_step(VisUIRange *range, double step);
VisUIOrientType visual_ui_separator_get_orient(VisUISeparator *separator);
VisUIWidget * visual_ui_separator_new(VisUIOrientType orient);
VisUIWidget * visual_ui_slider_new(int showvalue);
int visual_ui_table_attach(VisUITable *table, VisUIWidget *widget, int row, int col);
VisUITableEntry * visual_ui_table_entry_new(VisUIWidget *widget, int row, int col);
VisList * visual_ui_table_get_childs(VisUITable *table);
VisUIWidget * visual_ui_table_new(int rows, int cols);
VisUIWidget * visual_ui_widget_get_parent(VisUIWidget *widget);
const char * visual_ui_widget_get_tooltip(VisUIWidget *widget);
VisUIWidget * visual_ui_widget_get_top(VisUIWidget *widget);
VisUIWidgetType visual_ui_widget_get_type(VisUIWidget *widget);
VisUIWidget * visual_ui_widget_new(void);
int visual_ui_widget_set_size_request(VisUIWidget *widget, int width, int height);
int visual_ui_widget_set_tooltip(VisUIWidget *widget, const char *tooltip);

int visual_cache_get_size(VisCache *cache);
int visual_hashlist_get_size(VisHashlist *hashlist);

/* ---- library ---- */
const char *visual_get_version(void);
int visual_get_api_version(void);
VisParamContainer *visual_get_params(void);
VisUIWidget *visual_get_userinterface(void);
int visual_init_path_add(char *pathadd);
int visual_init(int *argc, char ***argv);
int visual_is_initialized(void);
int visual_quit(void);

VISUAL_END_DECLS
#endif /* CATS_LIBVISUAL_H */
