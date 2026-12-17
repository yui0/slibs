/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#define GDK_PIXBUF_ENABLE_BACKEND
#include "gdk-pixbuf/gdk-pixbuf.h"
#include "gdk-pixbuf/gdk-pixdata.h"
#include "libcats/codec.h"
#include "cats_gif.h"
#include "cats_png.h"
#include "cats_webp.h"
#include "cats_svg.h"
#include "cats_dng.h"
#include "cats_raw.h"
#include <errno.h>
#include <math.h>
#include <stdarg.h>

static GdkPixbuf *cats_pixbuf_decode(const guint8 *, gsize, const char *, const char *, GError **);
typedef struct {
  int width, height;
  gboolean preserve;
  gboolean scalable_only, applied;
} LoadScale;

static GdkPixbufAnimation *cats_pixbuf_load_file(const char *, gboolean, LoadScale *, GError **);
static void request_scale(GdkPixbufLoader *, int, int, gpointer);
static GdkPixbufFormat *cats_pixbuf_format_find(const char *, gboolean);
static gboolean format_is_plugin(GdkPixbufFormat *);
static gboolean cats_pixbuf_plugin_save(GdkPixbufFormat *, GdkPixbuf *, gchar **, gsize *,
                                        gchar **, gchar **, GError **);


struct _GdkPixbuf {
  GObject parent;
  guchar *pixels;
  int width, height, stride, channels;
  GdkPixbufDestroyNotify destroy;
  gpointer user_data;
  GBytes *bytes;
  GHashTable *options;
};
typedef struct {
  GObjectClass parent;
} GdkPixbufClass;

static void icon_init(GIconIface *iface);
static void loadable_icon_init(GLoadableIconIface *iface);
G_DEFINE_TYPE_WITH_CODE(GdkPixbuf, gdk_pixbuf, G_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(G_TYPE_ICON, icon_init)
                        G_IMPLEMENT_INTERFACE(G_TYPE_LOADABLE_ICON, loadable_icon_init))

enum { PROP_0, PROP_COLORSPACE, PROP_CHANNELS, PROP_ALPHA, PROP_BITS,
       PROP_WIDTH, PROP_HEIGHT, PROP_STRIDE, PROP_PIXELS, PROP_BYTES, N_PROPERTIES
     };

static void pixbuf_get_property(GObject *object, guint id, GValue *value, GParamSpec *spec)
{
  GdkPixbuf *p = GDK_PIXBUF(object);
  switch (id) {
  case PROP_COLORSPACE:
    g_value_set_enum(value, GDK_COLORSPACE_RGB);
    break;
  case PROP_CHANNELS:
    g_value_set_int(value, p->channels);
    break;
  case PROP_ALPHA:
    g_value_set_boolean(value, p->channels == 4);
    break;
  case PROP_BITS:
    g_value_set_int(value, 8);
    break;
  case PROP_WIDTH:
    g_value_set_int(value, p->width);
    break;
  case PROP_HEIGHT:
    g_value_set_int(value, p->height);
    break;
  case PROP_STRIDE:
    g_value_set_int(value, p->stride);
    break;
  case PROP_PIXELS:
    g_value_set_pointer(value, gdk_pixbuf_get_pixels(p));
    break;
  case PROP_BYTES:
    g_value_take_boxed(value, gdk_pixbuf_read_pixel_bytes(p));
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
  }
}

static void pixbuf_set_property(GObject *object, guint id, const GValue *value, GParamSpec *spec)
{
  GdkPixbuf *p = GDK_PIXBUF(object);
  switch (id) {
  case PROP_COLORSPACE:
  case PROP_BITS:
  case PROP_CHANNELS:
    break;
  case PROP_ALPHA:
    p->channels = g_value_get_boolean(value) ? 4 : 3;
    break;
  case PROP_WIDTH:
    p->width = g_value_get_int(value);
    break;
  case PROP_HEIGHT:
    p->height = g_value_get_int(value);
    break;
  case PROP_STRIDE:
    p->stride = g_value_get_int(value);
    break;
  case PROP_PIXELS:
    p->pixels = g_value_get_pointer(value);
    break;
  case PROP_BYTES:
    p->bytes = g_value_dup_boxed(value);
    break;
  default:
    G_OBJECT_WARN_INVALID_PROPERTY_ID(object, id, spec);
  }
}

static void pixbuf_finalize(GObject *object)
{
  GdkPixbuf *p = GDK_PIXBUF(object);
  if (p->destroy) {
    p->destroy(p->pixels, p->user_data);
  }
  g_clear_pointer(&p->bytes, g_bytes_unref);
  g_clear_pointer(&p->options, g_hash_table_unref);
  G_OBJECT_CLASS(gdk_pixbuf_parent_class)->finalize(object);
}

static void gdk_pixbuf_class_init(GdkPixbufClass *klass)
{
  GObjectClass *object = G_OBJECT_CLASS(klass);
  GParamFlags flags = G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS;
  GParamSpec *specs[N_PROPERTIES] = {NULL,
                                     g_param_spec_enum("colorspace", "Colorspace", "Colorspace", GDK_TYPE_COLORSPACE, GDK_COLORSPACE_RGB, flags),
                                     g_param_spec_int("n-channels", "Channels", "Channels", 0, G_MAXINT, 3, flags),
                                     g_param_spec_boolean("has-alpha", "Alpha", "Alpha", FALSE, flags),
                                     g_param_spec_int("bits-per-sample", "Bits", "Bits", 1, 16, 8, flags),
                                     g_param_spec_int("width", "Width", "Width", 0, G_MAXINT, 0, flags),
                                     g_param_spec_int("height", "Height", "Height", 0, G_MAXINT, 0, flags),
                                     g_param_spec_int("rowstride", "Rowstride", "Rowstride", 0, G_MAXINT, 0, flags),
                                     g_param_spec_pointer("pixels", "Pixels", "Pixels", flags),
                                     g_param_spec_boxed("pixel-bytes", "Pixel bytes", "Pixel bytes", G_TYPE_BYTES, flags)
                                    };
  object->finalize = pixbuf_finalize;
  object->get_property = pixbuf_get_property;
  object->set_property = pixbuf_set_property;
  g_object_class_install_properties(object, N_PROPERTIES, specs);
}

static void gdk_pixbuf_init(GdkPixbuf *p)
{
  (void)p;
}

GQuark gdk_pixbuf_error_quark(void)
{
  return g_quark_from_static_string("gdk-pixbuf-error-quark");
}

static void free_glib_pixels(guchar *pixels, gpointer user_data)
{
  (void)user_data;
  g_free(pixels);
}

static void free_pixels(guchar *pixels, gpointer user_data)
{
  (void)user_data;
  free(pixels);
}

int gdk_pixbuf_calculate_rowstride(GdkColorspace colorspace, gboolean alpha, int bits, int width, int height)
{
  int channels = alpha ? 4 : 3;
  if (colorspace != GDK_COLORSPACE_RGB || bits != 8 || width <= 0 || height <= 0 ||
      width > (G_MAXINT - 3) / channels) {
    return -1;
  }
  int stride = (width * channels + 3) & ~3;
  return (gsize)height > G_MAXSIZE / (gsize)stride ? -1 : stride;
}

GdkPixbuf *gdk_pixbuf_new_from_data(const guchar *pixels, GdkColorspace colorspace, gboolean alpha,
                                    int bits, int width, int height, int stride,
                                    GdkPixbufDestroyNotify destroy, gpointer user_data)
{
  int channels = alpha ? 4 : 3;
  if (!pixels || gdk_pixbuf_calculate_rowstride(colorspace, alpha, bits, width, height) < 0 ||
      stride < width * channels || (gsize)height > G_MAXSIZE / (gsize)stride) {
    return NULL;
  }
  GdkPixbuf *p = g_object_new(GDK_TYPE_PIXBUF, NULL);
  p->pixels = (guchar *)pixels;
  p->width = width;
  p->height = height;
  p->channels = channels;
  p->stride = stride;
  p->destroy = destroy;
  p->user_data = user_data;
  return p;
}

GdkPixbuf *gdk_pixbuf_new(GdkColorspace colorspace, gboolean alpha, int bits, int width, int height)
{
  int stride = gdk_pixbuf_calculate_rowstride(colorspace, alpha, bits, width, height);
  if (stride < 0) {
    return NULL;
  }
  guchar *pixels = (guchar *)calloc((size_t)height, (size_t)stride);
  return gdk_pixbuf_new_from_data(pixels, colorspace, alpha, bits, width, height, stride, free_pixels, NULL);
}

GdkColorspace gdk_pixbuf_get_colorspace(const GdkPixbuf *p)
{
  (void)p;
  return GDK_COLORSPACE_RGB;
}
int gdk_pixbuf_get_n_channels(const GdkPixbuf *p)
{
  return p->channels;
}
gboolean gdk_pixbuf_get_has_alpha(const GdkPixbuf *p)
{
  return p->channels == 4;
}
int gdk_pixbuf_get_bits_per_sample(const GdkPixbuf *p)
{
  (void)p;
  return 8;
}
guchar *gdk_pixbuf_get_pixels(const GdkPixbuf *pixbuf)
{
  GdkPixbuf *p = (GdkPixbuf *)pixbuf;
  if (p->bytes) {
    gsize size;
    const void *data = g_bytes_get_data(p->bytes, &size);
    p->pixels = g_memdup2(data, size);
    p->destroy = free_glib_pixels;
    g_clear_pointer(&p->bytes, g_bytes_unref);
  }
  return p->pixels;
}

const guint8 *gdk_pixbuf_read_pixels(const GdkPixbuf *p)
{
  return p->bytes ? g_bytes_get_data(p->bytes, NULL) : p->pixels;
}
int gdk_pixbuf_get_width(const GdkPixbuf *p)
{
  return p->width;
}
int gdk_pixbuf_get_height(const GdkPixbuf *p)
{
  return p->height;
}
int gdk_pixbuf_get_rowstride(const GdkPixbuf *p)
{
  return p->stride;
}
GdkPixbuf *gdk_pixbuf_ref(GdkPixbuf *p)
{
  return p ? g_object_ref(p) : NULL;
}
void gdk_pixbuf_unref(GdkPixbuf *p)
{
  if (p) g_object_unref(p);
}

gsize gdk_pixbuf_get_byte_length(const GdkPixbuf *p)
{
  return p->height <= 0 ? 0 : (gsize)(p->height - 1) * p->stride + (gsize)p->width * p->channels;
}

GdkPixbuf *gdk_pixbuf_copy(const GdkPixbuf *p)
{
  GdkPixbuf *copy = gdk_pixbuf_new(GDK_COLORSPACE_RGB, p->channels == 4, 8, p->width, p->height);
  if (copy) {
    const guchar *source = gdk_pixbuf_read_pixels(p);
    for (int y = 0; y < p->height; y++) {
      memcpy(copy->pixels + (size_t)y * copy->stride, source + (size_t)y * p->stride, (size_t)p->width * p->channels);
    }
  }
  return copy;
}

void gdk_pixbuf_fill(GdkPixbuf *p, guint32 rgba)
{
  guchar *pixels = gdk_pixbuf_get_pixels(p);
  const guchar color[] = {rgba >> 24, rgba >> 16, rgba >> 8, rgba};
  for (int y = 0; y < p->height; y++) {
    guchar *row = pixels + (size_t)y * p->stride;
    for (int x = 0; x < p->width; x++) {
      memcpy(row + (size_t)x * p->channels, color, p->channels);
    }
  }
}

typedef struct {
  const char *name;
  int (*decode)(const uint8_t *, size_t, cats_image *);
  int (*encode)(const cats_image *, const cats_options *, uint8_t **, size_t *);
} ImageCodec;


/* ICO / CUR: PNG payloads and BMP DIB payloads (1/4/8/24/32 bit, AND mask). */
static unsigned ico_u16(const uint8_t *p) { return p[0] | (p[1] << 8); }
static uint32_t ico_u32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

static int ico_decode_dib(const uint8_t *d, size_t n, cats_image *out)
{
  if (n < 40 || ico_u32(d) < 40 || ico_u32(d) > n) {
    return CATS_ERR_DECODE;
  }
  uint32_t hdr = ico_u32(d);
  int32_t w = (int32_t)ico_u32(d + 4), h2 = (int32_t)ico_u32(d + 8);
  unsigned bpp = ico_u16(d + 14);
  uint32_t comp = ico_u32(d + 16), used = ico_u32(d + 32);
  if (w <= 0 || w > 4096 || h2 == 0 || abs(h2) > 8192 || (comp != 0 && !(comp == 3 && bpp == 32))) {
    return CATS_ERR_DECODE;
  }
  gboolean top_down = h2 < 0;
  unsigned width = w, height = (unsigned)(abs(h2) / 2);
  if (!height || (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32)) {
    return CATS_ERR_DECODE;
  }
  uint32_t ncolors = bpp <= 8 ? (used ? used : 1u << bpp) : 0;
  if (ncolors > 256) {
    return CATS_ERR_DECODE;
  }
  size_t pal = hdr + (comp == 3 ? 12 : 0), xor_off = pal + (size_t)ncolors * 4;
  size_t xor_stride = (((size_t)width * bpp + 31) / 32) * 4, and_stride = ((width + 31) / 32) * 4;
  size_t and_off = xor_off + xor_stride * height;
  if (xor_off > n || and_off > n) {
    return CATS_ERR_DECODE;
  }
  gboolean have_and = and_off + and_stride * height <= n;
  uint8_t *rgba = malloc((size_t)width * height * 4);
  if (!rgba) {
    return CATS_ERR_NOMEM;
  }
  gboolean any_alpha = FALSE;
  for (unsigned y = 0; y < height; y++) {
    unsigned sy = top_down ? y : height - 1 - y;
    const uint8_t *row = d + xor_off + xor_stride * sy, *mask = d + and_off + and_stride * sy;
    uint8_t *o = rgba + (size_t)y * width * 4;
    for (unsigned x = 0; x < width; x++, o += 4) {
      const uint8_t *c;
      uint8_t tmp[4];
      if (bpp == 32) {
        c = row + x * 4;
      } else if (bpp == 24) {
        tmp[0] = row[x * 3]; tmp[1] = row[x * 3 + 1]; tmp[2] = row[x * 3 + 2]; tmp[3] = 255; c = tmp;
      } else {
        unsigned idx = bpp == 8 ? row[x] : (row[x * bpp / 8] >> (8 - bpp - (x * bpp % 8))) & ((1u << bpp) - 1);
        c = idx < ncolors ? d + pal + idx * 4 : (memset(tmp, 0, 4), tmp);
      }
      o[0] = c[2]; o[1] = c[1]; o[2] = c[0];
      o[3] = bpp == 32 ? c[3] : 255;
      if (bpp == 32 && c[3]) {
        any_alpha = TRUE;
      }
      if (bpp != 32 && have_and && (mask[x >> 3] >> (7 - (x & 7)) & 1)) {
        o[3] = 0;
      }
    }
  }
  if (bpp == 32 && !any_alpha) {
    for (unsigned y = 0; y < height; y++) {
      unsigned sy = top_down ? y : height - 1 - y;
      const uint8_t *mask = d + and_off + and_stride * sy;
      for (unsigned x = 0; x < width; x++) {
        rgba[((size_t)y * width + x) * 4 + 3] = have_and && (mask[x >> 3] >> (7 - (x & 7)) & 1) ? 0 : 255;
      }
    }
  }
  out->width = width;
  out->height = height;
  out->rgba = rgba;
  return CATS_OK;
}

static int cats_shared_ico_decode(const uint8_t *src, size_t n, cats_image *out)
{
  if (n < 6 || src[0] || src[1] || (src[2] != 1 && src[2] != 2) || src[3]) {
    return CATS_ERR_FORMAT;
  }
  unsigned count = ico_u16(src + 4), best = count;
  if (!count || n < 6 + (size_t)count * 16) {
    return CATS_ERR_DECODE;
  }
  unsigned best_area = 0, best_bpp = 0;
  for (unsigned i = 0; i < count; i++) {
    const uint8_t *e = src + 6 + i * 16;
    uint32_t size = ico_u32(e + 8), off = ico_u32(e + 12);
    if (off > n || size > n - off) {
      continue;
    }
    unsigned area = (e[0] ? e[0] : 256) * (e[1] ? e[1] : 256), bpp = ico_u16(e + 6);
    if (area > best_area || (area == best_area && bpp > best_bpp)) {
      best = i; best_area = area; best_bpp = bpp;
    }
  }
  if (best == count) {
    return CATS_ERR_DECODE;
  }
  const uint8_t *e = src + 6 + best * 16, *d = src + ico_u32(e + 12);
  size_t size = ico_u32(e + 8);
  if (size >= 8 && !memcmp(d, "\211PNG\r\n\032\n", 8)) {
    return cats_shared_png_decode(d, size, out);
  }
  return ico_decode_dib(d, size, out);
}

static int cats_shared_ico_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  if (!in || !in->rgba || !in->width || !in->height || in->width > 256 || in->height > 256) {
    return CATS_ERR_ARG;
  }
  uint8_t *png;
  size_t png_n;
  int rc = cats_shared_png_encode(in, opt, &png, &png_n);
  if (rc != CATS_OK) {
    return rc;
  }
  uint8_t *buf = malloc(22 + png_n);
  if (!buf) {
    free(png);
    return CATS_ERR_NOMEM;
  }
  const uint8_t head[22] = {0, 0, 1, 0, 1, 0, in->width & 255, in->height & 255, 0, 0, 1, 0, 32, 0,
                            png_n & 255, (png_n >> 8) & 255, (png_n >> 16) & 255, (png_n >> 24) & 255, 22, 0, 0, 0};
  memcpy(buf, head, 22);
  memcpy(buf + 22, png, png_n);
  free(png);
  *out = buf;
  *out_n = 22 + png_n;
  return CATS_OK;
}

#define IMAGE(name) {#name, cats_shared_##name##_decode, cats_shared_##name##_encode}
static const ImageCodec codecs[] = {
  IMAGE(png), IMAGE(jpeg), IMAGE(gif), IMAGE(bmp), IMAGE(dng), IMAGE(raw), IMAGE(tiff), IMAGE(pnm),
  IMAGE(qoi), IMAGE(webp), IMAGE(dds), IMAGE(tga), IMAGE(jpeg2000), IMAGE(ico), IMAGE(jxl), IMAGE(hdr), IMAGE(exr), IMAGE(avif), IMAGE(heic)
};
#undef IMAGE

GdkPixbuf *gdk_pixbuf_new_from_file(const char *filename, GError **error)
{
  g_autoptr(GdkPixbufAnimation) animation = cats_pixbuf_load_file(filename, FALSE, NULL, error);
  GdkPixbuf *pixbuf = animation ? gdk_pixbuf_animation_get_static_image(animation) : NULL;
  return pixbuf ? g_object_ref(pixbuf) : NULL;
}

static guint16 metadata_u16(const guint8 *p, gboolean be)
{
  return be ? ((guint16)p[0] << 8) | p[1] : ((guint16)p[1] << 8) | p[0];
}

static guint32 metadata_u32(const guint8 *p, gboolean be)
{
  guint32 first = metadata_u16(p, be), second = metadata_u16(p + 2, be);
  return be ? (first << 16) | second : (second << 16) | first;
}

static void set_density(GdkPixbuf *pixbuf, const char *key, double dpi)
{
  if (dpi >= 0.5 && dpi <= G_MAXINT) {
    char number[16];
    g_snprintf(number, sizeof number, "%u", (unsigned)round(dpi));
    gdk_pixbuf_set_option(pixbuf, key, number);
  }
}

static void read_tiff_metadata(GdkPixbuf *pixbuf, const guint8 *data, gsize size, gboolean density)
{
  if (size < 8 || (memcmp(data, "II", 2) && memcmp(data, "MM", 2)))
    return;
  gboolean be = data[0] == 'M';
  if (metadata_u16(data + 2, be) != 42)
    return;
  guint32 offset = metadata_u32(data + 4, be);
  if (offset < 8 || offset > size - 2)
    return;
  unsigned count = metadata_u16(data + offset, be);
  if (count > (size - offset - 2) / 12)
    return;
  unsigned unit = 2;
  double resolution[2] = {0, 0};
  const guint8 *entry = data + offset + 2;
  for (unsigned i = 0; i < count; i++, entry += 12) {
    unsigned tag = metadata_u16(entry, be), type = metadata_u16(entry + 2, be);
    if (metadata_u32(entry + 4, be) != 1)
      continue;
    if (tag == 0x112 && type == 3) {
      unsigned orientation = metadata_u16(entry + 8, be);
      if (orientation >= 1 && orientation <= 8) {
        char value[] = {'0' + orientation, 0};
        gdk_pixbuf_set_option(pixbuf, "orientation", value);
      }
    } else if (density && tag == 0x128 && type == 3) {
      unit = metadata_u16(entry + 8, be);
    } else if (density && (tag == 0x11a || tag == 0x11b) && type == 5) {
      guint32 value = metadata_u32(entry + 8, be);
      if (size >= 8 && value <= size - 8) {
        guint32 denominator = metadata_u32(data + value + 4, be);
        if (denominator)
          resolution[tag - 0x11a] = (double)metadata_u32(data + value, be) / denominator;
      }
    }
  }
  if (density && (unit == 2 || unit == 3)) {
    double scale = unit == 3 ? 2.54 : 1;
    set_density(pixbuf, "x-dpi", resolution[0] * scale);
    set_density(pixbuf, "y-dpi", resolution[1] * scale);
  }
}

static void set_profile(GdkPixbuf *pixbuf, const guint8 *profile, gsize size)
{
  if (size) {
    g_autofree gchar *encoded = g_base64_encode(profile, size);
    gdk_pixbuf_set_option(pixbuf, "icc-profile", encoded);
  }
}

enum { MAX_PROFILE_SIZE = 16 * 1024 * 1024 };

static void read_jpeg_metadata(GdkPixbuf *pixbuf, const guint8 *data, gsize size)
{
  struct { const guint8 *data; gsize size; } icc[256] = {{0}};
  const guint8 *exif = NULL;
  gsize exif_size = 0, profile_size = 0;
  unsigned parts = 0, received = 0;
  gboolean bad_profile = FALSE;
  for (gsize pos = 2; size - pos >= 4 && data[pos++] == 0xff;) {
    while (pos < size && data[pos] == 0xff)
      pos++;
    if (size - pos < 3)
      break;
    unsigned marker = data[pos++];
    unsigned length = metadata_u16(data + pos, TRUE);
    if (marker == 0xda || marker == 0xd9 || length < 2 || length > size - pos)
      break;
    const guint8 *payload = data + pos + 2;
    gsize bytes = length - 2;
    if (marker == 0xe0 && bytes >= 14 && !memcmp(payload, "JFIF\0", 5)) {
      unsigned unit = payload[7];
      if (unit == 1 || unit == 2) {
        double scale = unit == 2 ? 2.54 : 1;
        set_density(pixbuf, "x-dpi", metadata_u16(payload + 8, TRUE) * scale);
        set_density(pixbuf, "y-dpi", metadata_u16(payload + 10, TRUE) * scale);
      }
    } else if (marker == 0xe1 && bytes >= 14 && !memcmp(payload, "Exif\0\0", 6) && !exif) {
      exif = payload + 6;
      exif_size = bytes - 6;
    } else if (marker == 0xe2 && bytes >= 14 && !memcmp(payload, "ICC_PROFILE\0", 12)) {
      unsigned part = payload[12], total = payload[13];
      if (!part || part > total || (parts && parts != total) || icc[part].data ||
          bytes - 14 > MAX_PROFILE_SIZE - profile_size) {
        bad_profile = TRUE;
      } else {
        parts = total;
        received++;
        icc[part].data = payload + 14;
        icc[part].size = bytes - 14;
        profile_size += bytes - 14;
      }
    }
    pos += length;
  }
  if (exif)
    read_tiff_metadata(pixbuf, exif, exif_size, TRUE);
  if (!bad_profile && parts == received && profile_size) {
    g_autofree guint8 *profile = g_try_malloc(profile_size);
    if (profile) {
      gsize offset = 0;
      for (unsigned i = 1; i <= parts; i++) {
        memcpy(profile + offset, icc[i].data, icc[i].size);
        offset += icc[i].size;
      }
      set_profile(pixbuf, profile, profile_size);
    }
  }
}

static void read_png_profile(GdkPixbuf *pixbuf, const guint8 *data, gsize size)
{
  const guint8 *end = memchr(data, 0, size);
  gsize name = end ? (gsize)(end - data) : 0;
  if (!name || name > 79 || size <= name + 2 || end[1] != 0)
    return;
  g_autoptr(GInputStream) compressed = g_memory_input_stream_new_from_data(end + 2, size - name - 2, NULL);
  g_autoptr(GZlibDecompressor) zlib = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_ZLIB);
  g_autoptr(GInputStream) stream = g_converter_input_stream_new(compressed, G_CONVERTER(zlib));
  g_autoptr(GByteArray) profile = g_byte_array_new();
  guint8 buffer[4096];
  gssize n;
  while ((n = g_input_stream_read(stream, buffer, sizeof buffer, NULL, NULL)) > 0) {
    if ((gsize)n > MAX_PROFILE_SIZE - profile->len)
      return;
    g_byte_array_append(profile, buffer, n);
  }
  if (!n)
    set_profile(pixbuf, profile->data, profile->len);
}

static void read_png_metadata(GdkPixbuf *pixbuf, const guint8 *data, gsize size)
{
  gboolean found_profile = FALSE;
  for (gsize pos = 8; size - pos >= 12;) {
    guint32 length = metadata_u32(data + pos, TRUE);
    const guint8 *type = data + pos + 4, *payload = type + 4;
    if (length > size - pos - 12 || !memcmp(type, "IEND", 4))
      break;
    if (length == 9 && !memcmp(type, "pHYs", 4) && payload[8] == 1) {
      set_density(pixbuf, "x-dpi", metadata_u32(payload, TRUE) * 0.0254);
      set_density(pixbuf, "y-dpi", metadata_u32(payload + 4, TRUE) * 0.0254);
    } else if (!memcmp(type, "tEXt", 4) && length <= MAX_PROFILE_SIZE) {
      const guint8 *sep = memchr(payload, 0, MIN(length, 80u));
      if (sep && sep != payload && !memchr(sep + 1, 0, length - (sep + 1 - payload))) {
        g_autofree char *key = g_strdup_printf("tEXt::%.*s", (int)(sep - payload), payload);
        g_autofree char *value = g_convert((const char *)sep + 1, length - (sep + 1 - payload),
                                         "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
        if (value && g_utf8_validate(key, -1, NULL))
          gdk_pixbuf_set_option(pixbuf, key, value);
      }
    } else if (!memcmp(type, "eXIf", 4)) {
      read_tiff_metadata(pixbuf, payload, length, FALSE);
    } else if (!found_profile && !memcmp(type, "iCCP", 4)) {
      read_png_profile(pixbuf, payload, length);
      found_profile = TRUE;
    }
    pos += (gsize)length + 12;
  }
}

GdkPixbuf *cats_pixbuf_decode(const guint8 *contents, gsize bytes, const char *filename,
                              const char *type, GError **error)
{
  if (!bytes) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_UNKNOWN_TYPE, "Empty image data");
    return NULL;
  }
  cats_image image = {0};
  const gchar *extension = filename ? strrchr(filename, '.') : NULL;
  int failure = CATS_ERR_FORMAT;
  const char *decoded_type = NULL;
  for (size_t i = 0; i < G_N_ELEMENTS(codecs); i++) {
    if (type ? strcmp(codecs[i].name, type) != 0 :
        (!cats_pixbuf_format_find(codecs[i].name, FALSE) ||
         (!strcmp(codecs[i].name, "tga") && (!extension || g_ascii_strcasecmp(extension, ".tga"))))) {
      continue;
    }
    int rc;
    if (!strcmp(codecs[i].name, "jpeg")) {
      unsigned w, h, channels;
      guint8 *pixels;
      rc = cats_shared_jpeg_decode_native(contents, bytes, &w, &h, &channels, &pixels);
      if (rc == CATS_OK) {
        GdkPixbuf *p;
        /* Adopt aligned RGB rows directly. Preserve the usual pixbuf stride
           and zero padding for odd widths, and expand gray to RGB. */
        if (channels == 3 && !(w & 3)) {
          p = gdk_pixbuf_new_from_data(pixels, GDK_COLORSPACE_RGB, FALSE, 8,
                                       w, h, w * 3, free_pixels, NULL);
          if (p) pixels = NULL;
        } else {
          p = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, w, h);
          for (unsigned y = 0; p && y < h; y++) {
            guint8 *row = p->pixels + (gsize)y * p->stride;
            const guint8 *src = pixels + (gsize)y * w * channels;
            if (channels == 3)
              memcpy(row, src, (gsize)w * 3);
            else
              for (unsigned x = 0; x < w; x++)
                memset(row + x * 3, src[x], 3);
          }
        }
        cats_free(pixels);
        if (p)
          read_jpeg_metadata(p, contents, bytes);
        else
          g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot allocate pixel buffer");
        return p;
      }
    } else {
      rc = codecs[i].decode((const uint8_t *)contents, bytes, &image);
    }
    if (rc == CATS_OK) {
      decoded_type = codecs[i].name;
      break;
    }
    if (rc != CATS_ERR_FORMAT && failure == CATS_ERR_FORMAT) {
      failure = rc;
    }
  }
  gboolean alpha = bytes >= 26 && !memcmp(contents, "\x89PNG\r\n\x1a\n", 8) &&
                   ((guchar)contents[25] == 4 || (guchar)contents[25] == 6);
  if (!image.rgba) {
    GdkPixbufError code = failure == CATS_ERR_NOMEM ? GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY :
                          failure == CATS_ERR_DECODE ? GDK_PIXBUF_ERROR_CORRUPT_IMAGE :
                          failure == CATS_ERR_UNSUPPORTED ? GDK_PIXBUF_ERROR_UNSUPPORTED_OPERATION : GDK_PIXBUF_ERROR_UNKNOWN_TYPE;
    g_set_error_literal(error, GDK_PIXBUF_ERROR, code, "Cannot decode the image");
    return NULL;
  }
  size_t count = (size_t)image.width * image.height;
  if (!g_strcmp0(decoded_type, "gif")) alpha = TRUE; /* gdk-pixbuf's GIF loader always returns RGBA */
  for (size_t i = 0; i < count && !alpha; i++) {
    alpha = image.rgba[4 * i + 3] != 255;
  }
  GdkPixbuf *p;
  if (alpha) {
    p = gdk_pixbuf_new_from_data(image.rgba, GDK_COLORSPACE_RGB, TRUE, 8, image.width, image.height,
                                 (int)image.width * 4, free_pixels, NULL);
    if (p) {
      image.rgba = NULL;
    }
  } else {
    p = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, image.width, image.height);
    if (p) {
      for (int y = 0; y < p->height; y++) {
        guchar *row = p->pixels + (size_t)y * p->stride;
        for (int x = 0; x < p->width; x++) {
          memcpy(row + (size_t)x * 3, image.rgba + ((size_t)y * p->width + x) * 4, 3);
        }
      }
    }
  }
  cats_image_free(&image);
  if (!p) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot allocate pixel buffer");
  } else if (!g_strcmp0(decoded_type, "png") && bytes >= 8) {
    read_png_metadata(p, contents, bytes);
  } else if (!g_strcmp0(decoded_type, "tiff")) {
    read_tiff_metadata(p, contents, bytes, TRUE);
  } else if (!g_strcmp0(decoded_type, "jxl")) {
    uint8_t *profile;
    size_t size;
    int xyb;
    if (cats_shared_jxl_read_icc(contents, bytes, &profile, &size, &xyb) == CATS_OK) {
      if (!xyb && size >= 128 && size <= MAX_PROFILE_SIZE && !memcmp(profile + 16, "RGB ", 4)) {
        set_profile(p, profile, size);
      }
      cats_free(profile);
    }
  }
  return p;
}

typedef struct {
  const GdkPixbuf *src;
  GdkPixbuf *dst;
  int first, last;
  GdkInterpType interp;
} ScaleRows;

static gpointer scale_rows(gpointer data)
{
  ScaleRows *r = data;
  gdk_pixbuf_scale(r->src, r->dst, 0, r->first, r->dst->width, r->last - r->first, 0, 0,
                   (double)r->dst->width / r->src->width, (double)r->dst->height / r->src->height, r->interp);
  return NULL;
}

/* Lists often resize the same placeholder icon to a few different sizes.
   Keep private copies per thread. A pixbuf can change through a raw pixel
   pointer, so identity alone cannot establish a cache hit. */
typedef struct {
  GdkPixbuf *source, *scaled[2];
  unsigned next;
} IconScales;

static void free_icon_scales(gpointer data)
{
  IconScales *icons = data;
  g_clear_object(&icons->source);
  for (unsigned i = 0; i < G_N_ELEMENTS(icons->scaled); i++)
    g_clear_object(&icons->scaled[i]);
  g_free(icons);
}

static GPrivate icon_scales = G_PRIVATE_INIT(free_icon_scales);

GdkPixbuf *gdk_pixbuf_scale_simple(const GdkPixbuf *p, int width, int height, GdkInterpType interp)
{
  if (!p || interp < GDK_INTERP_NEAREST || interp > GDK_INTERP_HYPER) {
    return NULL;
  }
  if (p->width == width && p->height == height) {
    return gdk_pixbuf_copy(p);
  }
  IconScales *icons = NULL;
  if (interp == GDK_INTERP_BILINEAR && p->channels == 4 &&
      p->width <= 128 && p->height <= 128 && p->stride == 4 * p->width &&
      width > 0 && height > 0 && width <= 128 && height <= 128) {
    icons = g_private_get(&icon_scales);
    if (!icons) {
      icons = g_new0(IconScales, 1);
      g_private_set(&icon_scales, icons);
    }
    GdkPixbuf *saved = icons->source;
    if (!saved || saved->width != p->width || saved->height != p->height ||
        memcmp(saved->pixels, gdk_pixbuf_read_pixels(p), gdk_pixbuf_get_byte_length(p))) {
      g_clear_object(&icons->source);
      for (unsigned i = 0; i < G_N_ELEMENTS(icons->scaled); i++)
        g_clear_object(&icons->scaled[i]);
      icons->source = gdk_pixbuf_copy(p);
    } else {
      for (unsigned i = 0; i < G_N_ELEMENTS(icons->scaled); i++) {
        GdkPixbuf *hit = icons->scaled[i];
        if (hit && hit->width == width && hit->height == height)
          return gdk_pixbuf_copy(hit);
      }
    }
  }
  GdkPixbuf *dst = gdk_pixbuf_new(GDK_COLORSPACE_RGB, p->channels == 4, 8, width, height);
  if (!dst) {
    return NULL;
  }
  /* The new destination owns writable storage. Bands can share the source
     and use absolute coordinates so filtering is identical at boundaries. */
  int bands = 1;
  if (interp != GDK_INTERP_NEAREST && height >= 64 && width < p->width && height < p->height &&
      (gsize)p->width * p->height >= 1048576)
    bands = MIN(4u, g_get_num_processors());
  ScaleRows rows[4];
  GThread *threads[3] = {NULL};
  for (int i = 0; i < bands; i++) {
    rows[i] = (ScaleRows){p, dst, (gint64)height * i / bands, (gint64)height * (i + 1) / bands, interp};
    if (i + 1 < bands) {
      threads[i] = g_thread_try_new("pixbuf-scale", scale_rows, &rows[i], NULL);
      if (threads[i]) continue;
    }
    scale_rows(&rows[i]);
  }
  for (int i = 0; i + 1 < bands; i++)
    if (threads[i]) g_thread_join(threads[i]);
  if (icons && icons->source) {
    unsigned slot = icons->next++ % G_N_ELEMENTS(icons->scaled);
    g_clear_object(&icons->scaled[slot]);
    icons->scaled[slot] = gdk_pixbuf_copy(dst);
  }
  return dst;
}

GdkPixbuf *gdk_pixbuf_new_from_file_at_scale(const char *filename, int width, int height, gboolean preserve_aspect, GError **error)
{
  if (!width || !height || width < -1 || height < -1) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Invalid image dimensions");
    return NULL;
  }
  LoadScale scale = {.width = width, .height = height, .preserve = preserve_aspect, .scalable_only = TRUE};
  g_autoptr(GdkPixbufAnimation) animation = cats_pixbuf_load_file(filename, FALSE, &scale, error);
  GdkPixbuf *frame = animation ? gdk_pixbuf_animation_get_static_image(animation) : NULL;
  GdkPixbuf *p = frame ? g_object_ref(frame) : NULL;
  if (!p || scale.applied || (width == -1 && height == -1)) {
    return p;
  }
  if (preserve_aspect || width == -1 || height == -1) {
    double sx = width > 0 ? (double)width / p->width : G_MAXDOUBLE;
    double sy = height > 0 ? (double)height / p->height : G_MAXDOUBLE;
    double ratio = MIN(sx, sy);
    double w = p->width * ratio, h = p->height * ratio;
    if (w > G_MAXINT || h > G_MAXINT) {
      g_object_unref(p);
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Scaled dimensions are too large");
      return NULL;
    }
    width = MAX(1, (int)round(w));
    height = MAX(1, (int)round(h));
  }
  GdkPixbuf *result = gdk_pixbuf_scale_simple(p, width, height, GDK_INTERP_BILINEAR);
  if (result)
    gdk_pixbuf_copy_options(p, result);
  g_object_unref(p);
  if (!result) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot scale the image");
  }
  return result;
}

GdkPixbuf *gdk_pixbuf_new_from_file_at_size(const char *filename, int width, int height, GError **error)
{
  return gdk_pixbuf_new_from_file_at_scale(filename, width, height, TRUE, error);
}

gboolean gdk_pixbuf_save_to_bufferv(GdkPixbuf *p, gchar **buffer, gsize *length, const char *type,
                                    char **keys, char **values, GError **error)
{
  if (!p || !buffer || !length || !type) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Missing image, output buffer or type");
    return FALSE;
  }
  *buffer = NULL;
  *length = 0;
  size_t codec = 0;
  while (codec < G_N_ELEMENTS(codecs) && strcmp(codecs[codec].name, type)) {
    codec++;
  }
  GdkPixbufFormat *format = cats_pixbuf_format_find(type, FALSE);
  if (!format) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_UNKNOWN_TYPE, "Unknown output image type");
    return FALSE;
  }
  if (!gdk_pixbuf_format_is_writable(format)) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_UNSUPPORTED_OPERATION, "Image type is read-only");
    return FALSE;
  }
  if (format_is_plugin(format) || codec == G_N_ELEMENTS(codecs)) {
    return cats_pixbuf_plugin_save(format, p, buffer, length, keys, values, error);
  }
  g_autoptr(GByteArray) text = NULL;
  cats_options opt = {0};
  for (size_t i = 0; keys && keys[i]; i++) {
    const char *value = values ? values[i] : NULL;
    if (value && !strcmp(type, "png") && g_str_has_prefix(keys[i], "tEXt::")) {
      const char *key = keys[i] + 6;
      gsize k = strlen(key), n;
      g_autofree char *latin = g_convert(value, -1, "ISO-8859-1", "UTF-8", NULL, &n, NULL);
      if (!k || k > 79 || !g_str_is_ascii(key) || key[0] == ' ' || key[k-1] == ' ' ||
          strstr(key, "  ") || strpbrk(key, "\r\n\t") || !latin || n > MAX_PROFILE_SIZE - k - 1 ||
          (text && text->len > G_MAXUINT - n - k - 13)) {
        g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Invalid PNG text");
        return FALSE;
      }
      if (!text) text = g_byte_array_new();
      guint32 len = k + 1 + n;
      guint offset = text->len;
      g_byte_array_set_size(text, offset + len + 12);
      guint8 *chunk = text->data + offset;
      cats_native_png__put32(chunk, len);
      memcpy(chunk + 4, "tEXt", 4);
      memcpy(chunk + 8, key, k + 1);
      memcpy(chunk + 9 + k, latin, n);
      cats_native_png__put32(chunk + 8 + len, cats_native_png__crc(chunk + 4, len + 4));
      continue;
    }
    char *end = NULL;
    guint64 quality = value ? g_ascii_strtoull(value, &end, 10) : 0;
    if (!value || !end || end == value || *end || quality < 1 || quality > 100 || strcmp(keys[i], "quality") ||
        (strcmp(type, "jpeg") && strcmp(type, "webp"))) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Unsupported image save option");
      return FALSE;
    }
    opt.quality = (int)quality;
  }
  cats_image image;
  if (cats__image_alloc(&image, (unsigned)p->width, (unsigned)p->height)) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot prepare image for encoding");
    return FALSE;
  }
  for (int y = 0; y < p->height; y++) {
    cats__expand_rgba(&(cats_image) {
      image.width, 1, image.rgba + (size_t)y * image.width * 4
    },
    gdk_pixbuf_read_pixels(p) + (size_t)y * p->stride, (unsigned)p->channels);
  }
  uint8_t *encoded = NULL;
  size_t size = 0;
  int rc = codecs[codec].encode(&image, &opt, &encoded, &size);
  cats_image_free(&image);
  if (rc != CATS_OK) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Cannot encode the image");
    return FALSE;
  }
  if (text) {
    /* Insert ancillary chunks immediately before IEND. */
    guint8 *out = size >= 12 && size <= G_MAXSIZE - text->len ?
                  g_try_realloc(encoded, size + text->len) : NULL;
    if (!out) {
      g_free(encoded);
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot add PNG text");
      return FALSE;
    }
    encoded = out;
    memmove(out + size - 12 + text->len, out + size - 12, 12);
    memcpy(out + size - 12, text->data, text->len);
    size += text->len;
  }
  *buffer = (gchar *)encoded;
  *length = size;
  return TRUE;
}

gboolean gdk_pixbuf_savev(GdkPixbuf *p, const char *filename, const char *type,
                          char **keys, char **values, GError **error)
{
  gchar *buffer;
  gsize length;
  if (!gdk_pixbuf_save_to_bufferv(p, &buffer, &length, type, keys, values, error)) {
    return FALSE;
  }
  gboolean ok = g_file_set_contents(filename, buffer, (gssize)length, error);
  g_free(buffer);
  return ok;
}

static void save_options(va_list args, GPtrArray *keys, GPtrArray *values)
{
  const char *key;
  while ((key = va_arg(args, const char *)) != NULL) {
    g_ptr_array_add(keys, (gpointer)key);
    const char *value = va_arg(args, const char *);
    g_ptr_array_add(values, (gpointer)value);
    if (!value) {
      break;
    }
  }
  g_ptr_array_add(keys, NULL);
  g_ptr_array_add(values, NULL);
}

gboolean gdk_pixbuf_save(GdkPixbuf *p, const char *filename, const char *type, GError **error, ...)
{
  GPtrArray *keys = g_ptr_array_new();
  GPtrArray *values = g_ptr_array_new();
  va_list args;
  va_start(args, error);
  save_options(args, keys, values);
  va_end(args);
  gboolean ok = gdk_pixbuf_savev(p, filename, type, (char **)keys->pdata, (char **)values->pdata, error);
  g_ptr_array_unref(values);
  g_ptr_array_unref(keys);
  return ok;
}

gboolean gdk_pixbuf_save_to_buffer(GdkPixbuf *p, gchar **buffer, gsize *length, const char *type, GError **error, ...)
{
  GPtrArray *keys = g_ptr_array_new();
  GPtrArray *values = g_ptr_array_new();
  va_list args;
  va_start(args, error);
  save_options(args, keys, values);
  va_end(args);
  gboolean ok = gdk_pixbuf_save_to_bufferv(p, buffer, length, type, (char **)keys->pdata, (char **)values->pdata, error);
  g_ptr_array_unref(values);
  g_ptr_array_unref(keys);
  return ok;
}

guchar *gdk_pixbuf_get_pixels_with_length(const GdkPixbuf *p, guint *length)
{
  if (length) {
    *length = gdk_pixbuf_get_byte_length(p);
  }
  return gdk_pixbuf_get_pixels(p);
}

GBytes *gdk_pixbuf_read_pixel_bytes(const GdkPixbuf *p)
{
  return p->bytes ? g_bytes_ref(p->bytes) : g_bytes_new(p->pixels, gdk_pixbuf_get_byte_length(p));
}

GdkPixbuf *gdk_pixbuf_new_from_bytes(GBytes *bytes, GdkColorspace colorspace, gboolean alpha,
                                     int bits, int width, int height, int stride)
{
  gsize size;
  const guchar *pixels = g_bytes_get_data(bytes, &size);
  int channels = alpha ? 4 : 3;
  if (gdk_pixbuf_calculate_rowstride(colorspace, alpha, bits, width, height) < 0 ||
      stride < width * channels || (gsize)height > G_MAXSIZE / (gsize)stride ||
      size < (gsize)(height - 1) * stride + (gsize)width * channels) {
    return NULL;
  }
  GdkPixbuf *p = gdk_pixbuf_new_from_data(pixels, colorspace, alpha, bits, width, height, stride, NULL, NULL);
  if (p) {
    p->bytes = g_bytes_ref(bytes);
  }
  return p;
}

static void unref_source(guchar *pixels, gpointer source)
{
  (void)pixels;
  g_object_unref(source);
}

GdkPixbuf *gdk_pixbuf_new_subpixbuf(GdkPixbuf *p, int x, int y, int width, int height)
{
  if (x < 0 || y < 0 || width <= 0 || height <= 0 || x > p->width - width || y > p->height - height) {
    return NULL;
  }
  guchar *pixels = gdk_pixbuf_get_pixels(p) + (size_t)y * p->stride + (size_t)x * p->channels;
  GdkPixbuf *child = gdk_pixbuf_new_from_data(pixels, GDK_COLORSPACE_RGB, p->channels == 4, 8,
                     width, height, p->stride, unref_source, p);
  if (child) {
    g_object_ref(p);
  }
  return child;
}

GHashTable *gdk_pixbuf_get_options(GdkPixbuf *p)
{
  if (!p->options) {
    p->options = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  }
  return p->options;
}

const gchar *gdk_pixbuf_get_option(GdkPixbuf *p, const gchar *key)
{
  return p->options ? g_hash_table_lookup(p->options, key) : NULL;
}

gboolean gdk_pixbuf_set_option(GdkPixbuf *p, const gchar *key, const gchar *value)
{
  g_return_val_if_fail(key != NULL && value != NULL, FALSE);
  GHashTable *options = gdk_pixbuf_get_options(p);
  if (g_hash_table_contains(options, key)) {
    return FALSE;
  }
  g_hash_table_insert(options, g_strdup(key), g_strdup(value));
  return TRUE;
}

gboolean gdk_pixbuf_remove_option(GdkPixbuf *p, const gchar *key)
{
  return p->options && g_hash_table_remove(p->options, key);
}

gboolean gdk_pixbuf_copy_options(GdkPixbuf *src, GdkPixbuf *dst)
{
  if (src == dst) {
    return TRUE;
  }
  if (src->options) {
    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init(&iter, src->options);
    while (g_hash_table_iter_next(&iter, &key, &value)) {
      g_hash_table_replace(gdk_pixbuf_get_options(dst), g_strdup(key), g_strdup(value));
    }
  }
  return TRUE;
}

gboolean gdk_pixbuf_save_to_callbackv(GdkPixbuf *p, GdkPixbufSaveFunc save, gpointer user,
                                      const char *type, char **keys, char **values, GError **error)
{
  g_autofree gchar *data = NULL;
  gsize length;
  return gdk_pixbuf_save_to_bufferv(p, &data, &length, type, keys, values, error) && save(data, length, error, user);
}

gboolean gdk_pixbuf_save_to_callback(GdkPixbuf *p, GdkPixbufSaveFunc save, gpointer user,
                                     const char *type, GError **error, ...)
{
  g_autoptr(GPtrArray) keys = g_ptr_array_new();
  g_autoptr(GPtrArray) values = g_ptr_array_new();
  va_list args;
  va_start(args, error);
  save_options(args, keys, values);
  va_end(args);
  return gdk_pixbuf_save_to_callbackv(p, save, user, type, (char **)keys->pdata, (char **)values->pdata, error);
}

gboolean gdk_pixbuf_save_to_streamv(GdkPixbuf *p, GOutputStream *stream, const char *type,
                                    char **keys, char **values, GCancellable *cancel, GError **error)
{
  g_autofree gchar *data = NULL;
  gsize length;
  return !g_cancellable_set_error_if_cancelled(cancel, error) &&
         gdk_pixbuf_save_to_bufferv(p, &data, &length, type, keys, values, error) &&
         g_output_stream_write_all(stream, data, length, NULL, cancel, error);
}

gboolean gdk_pixbuf_save_to_stream(GdkPixbuf *p, GOutputStream *stream, const char *type,
                                   GCancellable *cancel, GError **error, ...)
{
  g_autoptr(GPtrArray) keys = g_ptr_array_new();
  g_autoptr(GPtrArray) values = g_ptr_array_new();
  va_list args;
  va_start(args, error);
  save_options(args, keys, values);
  va_end(args);
  return gdk_pixbuf_save_to_streamv(p, stream, type, (char **)keys->pdata, (char **)values->pdata, cancel, error);
}

typedef struct {
  GdkPixbuf *pixbuf;
  char *type;
  char **keys, **values;
} SaveTask;

static void save_task_free(gpointer data)
{
  SaveTask *save = data;
  g_object_unref(save->pixbuf);
  g_free(save->type);
  g_strfreev(save->keys);
  g_strfreev(save->values);
  g_free(save);
}

static void save_worker(GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  SaveTask *save = data;
  GError *error = NULL;
  if (gdk_pixbuf_save_to_streamv(save->pixbuf, source, save->type, save->keys, save->values, cancel, &error)) {
    g_task_return_boolean(task, TRUE);
  } else if (error) {
    g_task_return_error(task, error);
  } else {
    g_task_return_new_error(task, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Cannot save image");
  }
}

void gdk_pixbuf_save_to_streamv_async(GdkPixbuf *p, GOutputStream *stream, const char *type,
                                      char **keys, char **values, GCancellable *cancel,
                                      GAsyncReadyCallback callback, gpointer user)
{
  g_autoptr(GTask) task = g_task_new(stream, cancel, callback, user);
  SaveTask *save = g_new0(SaveTask, 1);
  save->pixbuf = g_object_ref(p);
  save->type = g_strdup(type);
  save->keys = g_strdupv(keys);
  save->values = g_strdupv(values);
  g_task_set_task_data(task, save, save_task_free);
  g_task_run_in_thread(task, save_worker);
}

void gdk_pixbuf_save_to_stream_async(GdkPixbuf *p, GOutputStream *stream, const char *type,
                                     GCancellable *cancel, GAsyncReadyCallback callback, gpointer user, ...)
{
  g_autoptr(GPtrArray) keys = g_ptr_array_new();
  g_autoptr(GPtrArray) values = g_ptr_array_new();
  va_list args;
  va_start(args, user);
  save_options(args, keys, values);
  va_end(args);
  gdk_pixbuf_save_to_streamv_async(p, stream, type, (char **)keys->pdata, (char **)values->pdata, cancel, callback, user);
}

gboolean gdk_pixbuf_save_to_stream_finish(GAsyncResult *result, GError **error)
{
  return g_task_propagate_boolean(G_TASK(result), error);
}

static GInputStream *icon_load(GLoadableIcon *icon, int size, char **type, GCancellable *cancel, GError **error)
{
  (void)size;
  gchar *data = NULL;
  gsize length;
  if (g_cancellable_set_error_if_cancelled(cancel, error) ||
      !gdk_pixbuf_save_to_bufferv(GDK_PIXBUF(icon), &data, &length, "png", NULL, NULL, error)) {
    return NULL;
  }
  if (type) {
    *type = g_strdup("image/png");
  }
  return g_memory_input_stream_new_from_data(data, length, g_free);
}

static void icon_worker(GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  GError *error = NULL;
  GInputStream *stream = icon_load(source, GPOINTER_TO_INT(data), NULL, cancel, &error);
  if (stream) {
    g_task_return_pointer(task, stream, g_object_unref);
  } else {
    g_task_return_error(task, error);
  }
}

static void icon_load_async(GLoadableIcon *icon, int size, GCancellable *cancel, GAsyncReadyCallback callback, gpointer user)
{
  g_autoptr(GTask) task = g_task_new(icon, cancel, callback, user);
  g_task_set_task_data(task, GINT_TO_POINTER(size), NULL);
  g_task_run_in_thread(task, icon_worker);
}

static GInputStream *icon_load_finish(GLoadableIcon *icon, GAsyncResult *result, char **type, GError **error)
{
  g_return_val_if_fail(g_task_is_valid(result, icon), NULL);
  GInputStream *stream = g_task_propagate_pointer(G_TASK(result), error);
  if (stream && type) {
    *type = g_strdup("image/png");
  }
  return stream;
}

static GVariant *icon_serialize(GIcon *icon)
{
  gchar *data = NULL;
  gsize length;
  if (!gdk_pixbuf_save_to_bufferv(GDK_PIXBUF(icon), &data, &length, "png", NULL, NULL, NULL)) {
    return NULL;
  }
  GVariant *bytes = g_variant_new_from_data(G_VARIANT_TYPE("ay"), data, length, TRUE, g_free, data);
  return g_variant_new("(sv)", "bytes", bytes);
}

static guint icon_hash(GIcon *icon)
{
  return g_direct_hash(icon);
}
static gboolean icon_equal(GIcon *a, GIcon *b)
{
  return a == b;
}
static void icon_init(GIconIface *iface)
{
  iface->hash = icon_hash;
  iface->equal = icon_equal;
  iface->serialize = icon_serialize;
}

static void loadable_icon_init(GLoadableIconIface *iface)
{
  iface->load = icon_load;
  iface->load_async = icon_load_async;
  iface->load_finish = icon_load_finish;
}

/* Enumeration types */
const guint gdk_pixbuf_major_version = 2, gdk_pixbuf_minor_version = 0, gdk_pixbuf_micro_version = 0;
const char *gdk_pixbuf_version = "2.0.0";

#define REGISTER_ENUM(function, name, ...) \
GType function(void) { \
  static gsize type; \
  if (g_once_init_enter(&type)) { \
    static const GEnumValue values[] = { __VA_ARGS__, {0, NULL, NULL} }; \
    g_once_init_leave(&type, g_enum_register_static(name, values)); \
  } \
  return type; \
}
#define VALUE(value, nick) {value, #value, nick}

REGISTER_ENUM(gdk_colorspace_get_type, "GdkColorspace", VALUE(GDK_COLORSPACE_RGB, "rgb"))
REGISTER_ENUM(gdk_interp_type_get_type, "GdkInterpType",
              VALUE(GDK_INTERP_NEAREST, "nearest"), VALUE(GDK_INTERP_TILES, "tiles"),
              VALUE(GDK_INTERP_BILINEAR, "bilinear"), VALUE(GDK_INTERP_HYPER, "hyper"))
REGISTER_ENUM(gdk_pixbuf_alpha_mode_get_type, "GdkPixbufAlphaMode",
              VALUE(GDK_PIXBUF_ALPHA_BILEVEL, "bilevel"), VALUE(GDK_PIXBUF_ALPHA_FULL, "full"))
REGISTER_ENUM(gdk_pixbuf_rotation_get_type, "GdkPixbufRotation",
              VALUE(GDK_PIXBUF_ROTATE_NONE, "none"), VALUE(GDK_PIXBUF_ROTATE_COUNTERCLOCKWISE, "counterclockwise"),
              VALUE(GDK_PIXBUF_ROTATE_UPSIDEDOWN, "upsidedown"), VALUE(GDK_PIXBUF_ROTATE_CLOCKWISE, "clockwise"))
REGISTER_ENUM(gdk_pixbuf_error_get_type, "GdkPixbufError",
              VALUE(GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "corrupt-image"),
              VALUE(GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "insufficient-memory"),
              VALUE(GDK_PIXBUF_ERROR_BAD_OPTION, "bad-option"), VALUE(GDK_PIXBUF_ERROR_UNKNOWN_TYPE, "unknown-type"),
              VALUE(GDK_PIXBUF_ERROR_UNSUPPORTED_OPERATION, "unsupported-operation"), VALUE(GDK_PIXBUF_ERROR_FAILED, "failed"),
              VALUE(GDK_PIXBUF_ERROR_INCOMPLETE_ANIMATION, "incomplete-animation"))

/* Loader formats and modules */
#define PATTERNS(id, ...) static GdkPixbufModulePattern id[] = {__VA_ARGS__, {NULL, NULL, 0}}
PATTERNS(png, {"\211PNG\r\n\032\n", NULL, 100});
PATTERNS(jpeg, {"\377\330", NULL, 100});
PATTERNS(jpeg2000, {"   \014jP  \015\012\207\012", "zzz         ", 100},
         {"\377\117\377\121", NULL, 100});
PATTERNS(gif, {"GIF87a", NULL, 100}, {"GIF89a", NULL, 100});
PATTERNS(bmp, {"BM", NULL, 100});
PATTERNS(tiff, {"II\052 ", "   z", 100}, {"MM \052", "  z ", 100});
PATTERNS(pnm, {"P1", NULL, 100}, {"P2", NULL, 100}, {"P3", NULL, 100},
{"P4", NULL, 100}, {"P5", NULL, 100}, {"P6", NULL, 100}, {"P7", NULL, 100});
PATTERNS(qoi, {"qoif", NULL, 100});
PATTERNS(webp, {"RIFF    WEBP", "    xxxx    ", 100});
PATTERNS(dds, {"DDS ", NULL, 100});
PATTERNS(ico, {"  \001 ", "zz z", 100}, {"  \002 ", "zz z", 100});
PATTERNS(jxl, {"\377\012", NULL, 100}, {"   \014JXL \015\012\207\012", "zzz         ", 100});
PATTERNS(hdr, {"#?RADIANCE", NULL, 100}, {"#?RGBE", NULL, 100});
PATTERNS(exr, {"v/1\001", NULL, 100});
PATTERNS(heic, {"    ftypheic", "xxxx        ", 100}, {"    ftypheix", "xxxx        ", 100},
         {"    ftypheim", "xxxx        ", 100}, {"    ftypheis", "xxxx        ", 100});
PATTERNS(avif, {"    ftypavif", "xxxx        ", 100}, {"    ftypavis", "xxxx        ", 100});
#undef PATTERNS

#define BUILTIN(id, patterns, desc, mimes, exts) { \
  .info = {#id, patterns, NULL, desc, mimes, exts, \
    GDK_PIXBUF_FORMAT_WRITABLE | GDK_PIXBUF_FORMAT_THREADSAFE, FALSE, "MPL-2.0"} }
#define LIST(...) ((char *[]){__VA_ARGS__, NULL})

typedef struct {
  GdkPixbufFormat info;
  GdkPixbufModule *module;
  char *path;
} Format;

static Format builtins[] = {
  BUILTIN(png, png, "PNG", LIST("image/png", "image/apng"), LIST("png", "apng")),
  BUILTIN(jpeg, jpeg, "JPEG", LIST("image/jpeg"), LIST("jpeg", "jpg", "jpe")),
  BUILTIN(jpeg2000, jpeg2000, "JPEG 2000", LIST("image/jp2", "image/j2c"), LIST("jp2", "j2k", "j2c", "jpc")),
  BUILTIN(gif, gif, "GIF", LIST("image/gif"), LIST("gif")),
  BUILTIN(bmp, bmp, "BMP", LIST("image/bmp", "image/x-bmp", "image/x-MS-bmp"), LIST("bmp")),
  { .info = {"dng", NULL, NULL, "Digital Negative RAW", LIST("image/x-adobe-dng"), LIST("dng"),
             GDK_PIXBUF_FORMAT_THREADSAFE, FALSE, "MPL-2.0"} },
  { .info = {"raw", NULL, NULL, "Camera RAW preview", LIST("image/x-canon-cr2", "image/x-canon-cr3", "image/x-nikon-nef", "image/x-sony-arw",
             "image/x-olympus-orf", "image/x-panasonic-rw2", "image/x-pentax-pef", "image/x-fuji-raf", "image/x-samsung-srw", "image/x-hasselblad-3fr",
             "image/x-raw"), LIST("cr2", "cr3", "nef", "nrw", "arw", "srf", "sr2", "orf", "rw2", "raw", "pef", "raf", "srw", "3fr", "rwl", "kdc", "dcr"),
             GDK_PIXBUF_FORMAT_THREADSAFE, FALSE, "MPL-2.0"} },
  BUILTIN(tiff, tiff, "TIFF", LIST("image/tiff"), LIST("tiff", "tif")),
  BUILTIN(pnm, pnm, "Portable anymap", LIST("image/x-portable-anymap", "image/x-portable-bitmap",
  "image/x-portable-graymap", "image/x-portable-pixmap"), LIST("pnm", "pbm", "pgm", "ppm", "pam")),
  BUILTIN(qoi, qoi, "Quite OK Image", LIST("image/qoi"), LIST("qoi")),
  BUILTIN(webp, webp, "WebP", LIST("image/webp"), LIST("webp")),
  BUILTIN(dds, dds, "DirectDraw Surface", LIST("image/x-dds"), LIST("dds")),
  BUILTIN(ico, ico, "Windows icon", LIST("image/x-icon", "image/x-ico", "image/vnd.microsoft.icon"), LIST("ico", "cur")),
  BUILTIN(jxl, jxl, "JPEG XL", LIST("image/jxl"), LIST("jxl")),
  BUILTIN(hdr, hdr, "Radiance RGBE", LIST("image/vnd.radiance"), LIST("hdr", "pic")),
  BUILTIN(exr, exr, "OpenEXR", LIST("image/aces", "image/x-exr"), LIST("exr")),
  { .info = {"heic", heic, NULL, "HEVC Image File", LIST("image/heic", "image/heif"), LIST("heic", "heif"),
             GDK_PIXBUF_FORMAT_THREADSAFE, FALSE, "MPL-2.0"} },
  { .info = {"avif", avif, NULL, "AV1 Image File Format", LIST("image/avif"), LIST("avif"),
             GDK_PIXBUF_FORMAT_THREADSAFE, FALSE, "MPL-2.0"} },
  { .info = {"svg", NULL, NULL, "Scalable Vector Graphics", LIST("image/svg+xml"), LIST("svg", "svgz"),
             GDK_PIXBUF_FORMAT_SCALABLE | GDK_PIXBUF_FORMAT_THREADSAFE, FALSE, "MPL-2.0"} },
  BUILTIN(tga, NULL, "Targa", LIST("image/x-tga"), LIST("tga"))
};
#undef BUILTIN
#undef LIST

G_LOCK_DEFINE_STATIC(registry);
static GSList *modules;
static gsize defaults_read;

static void free_patterns(GdkPixbufModulePattern *patterns)
{
  for (GdkPixbufModulePattern *p = patterns; p && p->prefix; p++) {
    g_free(p->prefix);
    g_free(p->mask);
  }
  g_free(patterns);
}

GdkPixbufFormat *gdk_pixbuf_format_copy(const GdkPixbufFormat *src)
{
  GdkPixbufFormat *dest = g_new0(GdkPixbufFormat, 1);
  dest->name = g_strdup(src->name);
  dest->description = g_strdup(src->description);
  dest->domain = g_strdup(src->domain);
  dest->mime_types = g_strdupv(src->mime_types);
  dest->extensions = g_strdupv(src->extensions);
  dest->license = g_strdup(src->license);
  dest->flags = src->flags;
  dest->disabled = g_atomic_int_get(&src->disabled);
  return dest;
}

void gdk_pixbuf_format_free(GdkPixbufFormat *info)
{
  if (!info) {
    return;
  }
  g_free(info->name);
  free_patterns(info->signature);
  g_free(info->description);
  g_free(info->domain);
  g_strfreev(info->mime_types);
  g_strfreev(info->extensions);
  g_free(info->license);
  g_free(info);
}

G_DEFINE_BOXED_TYPE(GdkPixbufFormat, gdk_pixbuf_format, gdk_pixbuf_format_copy, gdk_pixbuf_format_free)
gchar *gdk_pixbuf_format_get_name(GdkPixbufFormat *f)
{
  return g_strdup(f->name);
}
gchar *gdk_pixbuf_format_get_description(GdkPixbufFormat *f)
{
  return g_strdup(g_dgettext(f->domain, f->description));
}
gchar **gdk_pixbuf_format_get_mime_types(GdkPixbufFormat *f)
{
  return g_strdupv(f->mime_types);
}
gchar **gdk_pixbuf_format_get_extensions(GdkPixbufFormat *f)
{
  return g_strdupv(f->extensions);
}
gchar *gdk_pixbuf_format_get_license(GdkPixbufFormat *f)
{
  return g_strdup(f->license);
}
gboolean gdk_pixbuf_format_is_writable(GdkPixbufFormat *f)
{
  return !!(f->flags & GDK_PIXBUF_FORMAT_WRITABLE);
}
gboolean gdk_pixbuf_format_is_scalable(GdkPixbufFormat *f)
{
  return !!(f->flags & GDK_PIXBUF_FORMAT_SCALABLE);
}
gboolean gdk_pixbuf_format_is_disabled(GdkPixbufFormat *f)
{
  return g_atomic_int_get(&f->disabled);
}
void gdk_pixbuf_format_set_disabled(GdkPixbufFormat *f, gboolean disabled)
{
  g_atomic_int_set(&f->disabled, !!disabled);
}

static void format_free(gpointer entry)
{
  Format *f = entry;
  g_free(f->path);
  gdk_pixbuf_format_free(&f->info); /* info is the first member */
}

static gchar **cache_strings(const char *line, guint *count)
{
  GPtrArray *tokens = g_ptr_array_new_with_free_func(g_free);
  while (*line) {
    if (g_ascii_isspace(*line)) {
      line++;
      continue;
    }
    const char *start = line;
    if (*line == '"') {
      start = ++line;
      while (*line && *line != '"') {
        if (*line == '\\' && line[1]) {
          line++;
        }
        line++;
      }
      if (!*line) {
        g_ptr_array_unref(tokens);
        return NULL;
      }
      char *escaped = g_strndup(start, line++ - start);
      g_ptr_array_add(tokens, g_strcompress(escaped));
      g_free(escaped);
    } else {
      while (*line && !g_ascii_isspace(*line)) {
        line++;
      }
      g_ptr_array_add(tokens, g_strndup(start, line - start));
    }
  }
  *count = tokens->len;
  g_ptr_array_add(tokens, NULL);
  return (gchar **)g_ptr_array_free(tokens, FALSE);
}

static gboolean parse_integer(const char *value, guint64 max, guint64 *number)
{
  char *end;
  *number = g_ascii_strtoull(value, &end, 10);
  return end != value && !*end && *number <= max;
}

static gboolean read_cache(const char *path, GError **error)
{
  g_autofree char *text = NULL;
  if (!g_file_get_contents(path, &text, NULL, error)) {
    return FALSE;
  }
  g_auto(GStrv) lines = g_strsplit(text, "\n", -1);
  g_autoptr(GPtrArray) entries = g_ptr_array_new_with_free_func(format_free);
  g_autofree char *directory = g_path_get_dirname(path);
  g_autofree char *absolute_directory = g_canonicalize_filename(directory, NULL);
  for (guint i = 0; lines[i];) {
    const char *line = g_strstrip(lines[i++]);
    if (!*line || *line == '#') {
      continue;
    }
    guint count;
    g_auto(GStrv) filename = cache_strings(line, &count);
    if (!filename || count != 1 || !*filename[0] || !lines[i]) {
      goto invalid;
    }
    g_auto(GStrv) info = cache_strings(lines[i++], &count);
    guint64 flags;
    if (!info || count != 5 || !parse_integer(info[1], G_MAXUINT32, &flags) || !lines[i]) {
      goto invalid;
    }
    g_auto(GStrv) mimes = cache_strings(lines[i++], &count);
    if (!mimes || !count || *mimes[count - 1] || !lines[i]) {
      goto invalid;
    }
    g_clear_pointer(&mimes[count - 1], g_free);
    g_auto(GStrv) extensions = cache_strings(lines[i++], &count);
    if (!extensions || !count || *extensions[count - 1]) {
      goto invalid;
    }
    g_clear_pointer(&extensions[count - 1], g_free);
    Format *f = g_new0(Format, 1);
    g_ptr_array_add(entries, f);
    f->path = g_canonicalize_filename(filename[0], absolute_directory);
    f->info.name = g_strdup(info[0]);
    f->info.flags = flags;
    f->info.domain = *info[2] ? g_strdup(info[2]) : NULL;
    f->info.description = g_strdup(info[3]);
    f->info.license = g_strdup(info[4]);
    f->info.mime_types = g_steal_pointer(&mimes);
    f->info.extensions = g_steal_pointer(&extensions);
    g_autoptr(GArray) patterns = g_array_new(TRUE, TRUE, sizeof(GdkPixbufModulePattern));
    while (lines[i] && *(line = g_strstrip(lines[i])) && *line != '#') {
      g_auto(GStrv) pattern = cache_strings(line, &count);
      guint64 relevance;
      if (!pattern || count != 3 || !*pattern[0] ||
          (*pattern[1] && strlen(pattern[1]) != strlen(pattern[0])) ||
          !parse_integer(pattern[2], 100, &relevance)) {
        f->info.signature = (GdkPixbufModulePattern *)g_array_free(g_steal_pointer(&patterns), FALSE);
        goto invalid;
      }
      GdkPixbufModulePattern entry = {g_strdup(pattern[0]), *pattern[1] ? g_strdup(pattern[1]) : NULL, relevance};
      g_array_append_val(patterns, entry);
      i++;
    }
    f->info.signature = (GdkPixbufModulePattern *)g_array_free(g_steal_pointer(&patterns), FALSE);
  }
  G_LOCK(registry);
  for (guint i = 0; i < entries->len; i++) {
    Format *f = g_ptr_array_index(entries, i);
    gboolean duplicate = FALSE;
    for (GSList *item = modules; item; item = item->next) {
      Format *registered = item->data;
      if (!strcmp(registered->path, f->path)) {
        duplicate = TRUE;
        break;
      }
    }
    if (!duplicate && (f->info.flags & GDK_PIXBUF_FORMAT_THREADSAFE)) {
      modules = g_slist_append(modules, g_ptr_array_steal_index(entries, i--));
    }
  }
  G_UNLOCK(registry);
  return TRUE;

invalid:
  g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Invalid loader cache: %s", path);
  return FALSE;
}

static void read_defaults(void)
{
  if (g_once_init_enter(&defaults_read)) {
    const char *path = g_getenv("GDK_PIXBUF_MODULE_FILE");
    read_cache(path ? path : CATS_PIXBUF_MODULE_FILE, NULL);
    g_once_init_leave(&defaults_read, 1);
  }
}

gboolean gdk_pixbuf_init_modules(const char *directory, GError **error)
{
  g_return_val_if_fail(directory != NULL, FALSE);
  read_defaults();
  g_autofree char *path = g_build_filename(directory, "loaders.cache", NULL);
  return read_cache(path, error);
}

GSList *gdk_pixbuf_get_formats(void)
{
  GSList *formats = NULL;
  read_defaults();
  G_LOCK(registry);
  for (GSList *item = modules; item; item = item->next) {
    formats = g_slist_prepend(formats, &((Format *)item->data)->info);
  }
  G_UNLOCK(registry);
  for (guint i = 0; i < G_N_ELEMENTS(builtins); i++) {
    formats = g_slist_prepend(formats, &builtins[i].info);
  }
  return g_slist_reverse(formats);
}

static Format *plugin_entry(GdkPixbufFormat *info)
{
  Format *entry = NULL;
  G_LOCK(registry);
  for (GSList *item = modules; item; item = item->next) {
    Format *f = item->data;
    if (&f->info == info) {
      entry = f;
      break;
    }
  }
  G_UNLOCK(registry);
  return entry;
}

static gboolean format_is_plugin(GdkPixbufFormat *format)
{
  return plugin_entry(format) != NULL;
}

static GdkPixbufModule *cats_pixbuf_format_module(GdkPixbufFormat *info, GError **error)
{
  Format *f = plugin_entry(info);
  if (!f) {
    return NULL;
  }
  GdkPixbufModule *result = g_atomic_pointer_get(&f->module);
  if (result) {
    return result;
  }
  GModule *handle = g_module_open(f->path, G_MODULE_BIND_LOCAL);
  gpointer symbol = NULL;
  if (!handle || !g_module_symbol(handle, "fill_vtable", &symbol) || !symbol) {
    g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Cannot load %s: %s",
                f->path, g_module_error());
    if (handle) {
      g_module_close(handle);
    }
    return NULL;
  }
  GdkPixbufModule *module = g_new0(GdkPixbufModule, 1);
  module->module_path = f->path;
  module->module_name = info->name;
  module->module = handle;
  module->info = info;
  ((GdkPixbufModuleFillVtableFunc)symbol)(module);
  if (g_atomic_pointer_compare_and_exchange(&f->module, NULL, module)) {
    g_module_make_resident(handle);
    return module;
  }
  g_module_close(handle);
  g_free(module);
  return g_atomic_pointer_get(&f->module);
}

GdkPixbufFormat *cats_pixbuf_format_find(const char *name, gboolean mime)
{
  g_autoptr(GSList) formats = gdk_pixbuf_get_formats();
  for (GSList *item = formats; item; item = item->next) {
    GdkPixbufFormat *f = item->data;
    if (!gdk_pixbuf_format_is_disabled(f) &&
        (mime ? g_strv_contains((const gchar * const *)f->mime_types, name) : !strcmp(f->name, name))) {
      return f;
    }
  }
  return NULL;
}

static gboolean pattern_matches(const GdkPixbufModulePattern *p, const guint8 *data, gsize size)
{
  gsize length = strlen(p->prefix);
  if (length > size) {
    return FALSE;
  }
  gboolean unanchored = p->mask && p->mask[0] == '*';
  gsize last = unanchored ? size - length : 0;
  for (gsize offset = 0; offset <= last; offset++) {
    gsize i;
    for (i = 0; i < length; i++) {
      guint8 byte = data[offset + i];
      gboolean equal = byte == (guint8)p->prefix[i];
      char mask = p->mask ? p->mask[i] : ' ';
      if ((mask == ' ' && !equal) || (mask == '!' && equal) ||
          (mask == 'z' && byte) || (mask == 'n' && !byte)) {
        break;
      }
    }
    if (i == length) {
      return TRUE;
    }
  }
  return FALSE;
}

/* Generic HEIF major brands can advertise HEVC in the compatible brand list. */
static gboolean is_heic_brand(const guint8 *data, gsize size)
{
  if (size < 16 || memcmp(data + 4, "ftyp", 4)) return FALSE;
  guint32 length = ((guint32)data[0] << 24) | ((guint32)data[1] << 16) | ((guint32)data[2] << 8) | data[3];
  if (length < 16) return FALSE;
  size = MIN(size, length);
  for (gsize i = 8; i + 4 <= size; i += i == 8 ? 8 : 4)
    if (!memcmp(data + i, "heic", 4) || !memcmp(data + i, "heix", 4) ||
        !memcmp(data + i, "heim", 4) || !memcmp(data + i, "heis", 4))
      return TRUE;
  return FALSE;
}

static GdkPixbufFormat *cats_pixbuf_format_detect(const guint8 *data, gsize size, const char *filename, gboolean final)
{
  g_autoptr(GSList) formats = gdk_pixbuf_get_formats();
  GdkPixbufFormat *best = NULL;
  int relevance = 0;
  if (cats_dng_detect(data, size)) {
    GdkPixbufFormat *dng = cats_pixbuf_format_find("dng", FALSE);
    if (dng) return dng;
  }
  if (cats_raw_detect(data, size)) {
    GdkPixbufFormat *raw = cats_pixbuf_format_find("raw", FALSE);
    if (raw) return raw;
  }
  size = MIN(size, 4096);
  for (GSList *item = formats; item; item = item->next) {
    GdkPixbufFormat *f = item->data;
    if (gdk_pixbuf_format_is_disabled(f)) {
      continue;
    }
    if (relevance < 100 && !f->signature && !strcmp(f->name, "svg") &&
        cats_svg_detect(data, size)) {
      return f;
    }
    if (relevance < 100 && !strcmp(f->name, "heic") && is_heic_brand(data, size))
      return f;
    for (GdkPixbufModulePattern *p = f->signature; p && p->prefix; p++) {
      if (p->relevance > relevance && pattern_matches(p, data, size)) {
        best = f;
        relevance = p->relevance;
      }
    }
  }
  if ((final || relevance == 100) && best) {
    return best;
  }
  if (final && filename) {
    const char *extension = strrchr(filename, '.');
    for (GSList *item = formats; extension && item; item = item->next) {
      GdkPixbufFormat *f = item->data;
      for (char **ext = f->extensions; !gdk_pixbuf_format_is_disabled(f) && ext && *ext; ext++) {
        if (!g_ascii_strcasecmp(*ext, extension + 1)) {
          return f;
        }
      }
    }
  }
  return NULL;
}

gboolean gdk_pixbuf_format_is_save_option_supported(GdkPixbufFormat *f, const gchar *key)
{
  if (!gdk_pixbuf_format_is_writable(f)) {
    return FALSE;
  }
  GdkPixbufModule *module = cats_pixbuf_format_module(f, NULL);
  if (module) {
    return module->is_save_option_supported && module->is_save_option_supported(key);
  }
  return !strcmp(key, "quality") && (!strcmp(f->name, "jpeg") || !strcmp(f->name, "webp"));
}

static gboolean collect(const gchar *data, gsize size, GError **error, gpointer user)
{
  (void)error;
  g_string_append_len(user, data, size);
  return TRUE;
}

gboolean cats_pixbuf_plugin_save(GdkPixbufFormat *f, GdkPixbuf *p, gchar **buffer, gsize *length,
                                 gchar **keys, gchar **values, GError **error)
{
  GdkPixbufModule *module = cats_pixbuf_format_module(f, error);
  if (!module) {
    return FALSE;
  }
  GString *out = g_string_new(NULL);
  gboolean ok = FALSE;
  if (module->save_to_callback) {
    ok = module->save_to_callback(collect, out, p, keys, values, error);
  } else if (module->save) {
    FILE *file = tmpfile();
    if (file) {
      ok = module->save(file, p, keys, values, error) && !fflush(file) && !fseek(file, 0, SEEK_SET);
      if (ok) {
        char data[8192];
        size_t size;
        while ((size = fread(data, 1, sizeof(data), file))) {
          g_string_append_len(out, data, size);
        }
        ok = !ferror(file);
      }
      fclose(file);
    }
  }
  if (ok) {
    *length = out->len;
    *buffer = g_string_free(out, FALSE);
  } else {
    g_string_free(out, TRUE);
    if (!error || !*error) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Cannot save image with loader module");
    }
  }
  return ok;
}

/* Animations */
G_GNUC_BEGIN_IGNORE_DEPRECATIONS
G_DEFINE_ABSTRACT_TYPE(GdkPixbufAnimation, gdk_pixbuf_animation, G_TYPE_OBJECT)
G_DEFINE_ABSTRACT_TYPE(GdkPixbufAnimationIter, gdk_pixbuf_animation_iter, G_TYPE_OBJECT)

static void gdk_pixbuf_animation_init(GdkPixbufAnimation *a)
{
  (void)a;
}
static void gdk_pixbuf_animation_class_init(GdkPixbufAnimationClass *c)
{
  (void)c;
}
static void gdk_pixbuf_animation_iter_init(GdkPixbufAnimationIter *i)
{
  (void)i;
}
static void gdk_pixbuf_animation_iter_class_init(GdkPixbufAnimationIterClass *c)
{
  (void)c;
}

GdkPixbufAnimation *gdk_pixbuf_animation_ref(GdkPixbufAnimation *a)
{
  return g_object_ref(a);
}
void gdk_pixbuf_animation_unref(GdkPixbufAnimation *a)
{
  g_object_unref(a);
}

int gdk_pixbuf_animation_get_width(GdkPixbufAnimation *a)
{
  int width = 0, height = 0;
  GDK_PIXBUF_ANIMATION_GET_CLASS(a)->get_size(a, &width, &height);
  return width;
}

int gdk_pixbuf_animation_get_height(GdkPixbufAnimation *a)
{
  int width = 0, height = 0;
  GDK_PIXBUF_ANIMATION_GET_CLASS(a)->get_size(a, &width, &height);
  return height;
}

gboolean gdk_pixbuf_animation_is_static_image(GdkPixbufAnimation *a)
{
  return GDK_PIXBUF_ANIMATION_GET_CLASS(a)->is_static_image(a);
}

GdkPixbuf *gdk_pixbuf_animation_get_static_image(GdkPixbufAnimation *a)
{
  return GDK_PIXBUF_ANIMATION_GET_CLASS(a)->get_static_image(a);
}

GdkPixbufAnimationIter *gdk_pixbuf_animation_get_iter(GdkPixbufAnimation *a, const GTimeVal *start)
{
  GTimeVal now;
  if (!start) {
    g_get_current_time(&now);
    start = &now;
  }
  return GDK_PIXBUF_ANIMATION_GET_CLASS(a)->get_iter(a, start);
}

int gdk_pixbuf_animation_iter_get_delay_time(GdkPixbufAnimationIter *i)
{
  return GDK_PIXBUF_ANIMATION_ITER_GET_CLASS(i)->get_delay_time(i);
}

GdkPixbuf *gdk_pixbuf_animation_iter_get_pixbuf(GdkPixbufAnimationIter *i)
{
  return GDK_PIXBUF_ANIMATION_ITER_GET_CLASS(i)->get_pixbuf(i);
}

gboolean gdk_pixbuf_animation_iter_on_currently_loading_frame(GdkPixbufAnimationIter *i)
{
  return GDK_PIXBUF_ANIMATION_ITER_GET_CLASS(i)->on_currently_loading_frame(i);
}

gboolean gdk_pixbuf_animation_iter_advance(GdkPixbufAnimationIter *i, const GTimeVal *current)
{
  GTimeVal now;
  if (!current) {
    g_get_current_time(&now);
    current = &now;
  }
  return GDK_PIXBUF_ANIMATION_ITER_GET_CLASS(i)->advance(i, current);
}

typedef struct {
  GdkPixbuf *pixbuf;
  guint64 end;
} Frame;

struct _GdkPixbufSimpleAnim {
  GdkPixbufAnimation parent;
  GArray *frames;
  int width, height, delay;
  guint plays;
};

struct _GdkPixbufSimpleAnimClass {
  GdkPixbufAnimationClass parent;
};

typedef struct {
  GdkPixbufAnimationIter parent;
  GdkPixbufSimpleAnim *animation;
  GTimeVal start;
  guint frame;
  int remaining;
} GdkPixbufSimpleAnimIter;

typedef struct {
  GdkPixbufAnimationIterClass parent;
} GdkPixbufSimpleAnimIterClass;
typedef struct {
  GdkPixbufSimpleAnim parent;
} GdkPixbufNonAnim;
typedef struct {
  GdkPixbufSimpleAnimClass parent;
} GdkPixbufNonAnimClass;

G_DEFINE_TYPE(GdkPixbufSimpleAnim, gdk_pixbuf_simple_anim, GDK_TYPE_PIXBUF_ANIMATION)
G_DEFINE_TYPE(GdkPixbufSimpleAnimIter, gdk_pixbuf_simple_anim_iter, GDK_TYPE_PIXBUF_ANIMATION_ITER)
G_DEFINE_TYPE(GdkPixbufNonAnim, gdk_pixbuf_non_anim, GDK_TYPE_PIXBUF_SIMPLE_ANIM)

static Frame *frame_at(GdkPixbufSimpleAnim *a, guint index)
{
  return &g_array_index(a->frames, Frame, index);
}

static void append_frame(GdkPixbufSimpleAnim *a, GdkPixbuf *pixels, int delay)
{
  guint len = a->frames->len;
  Frame frame = {g_object_ref(pixels), (len ? frame_at(a, len - 1)->end : 0) + delay};
  g_array_append_val(a->frames, frame);
}

static void frame_clear(gpointer data)
{
  g_object_unref(((Frame *)data)->pixbuf);
}

static void simple_finalize(GObject *object)
{
  g_array_unref(GDK_PIXBUF_SIMPLE_ANIM(object)->frames);
  G_OBJECT_CLASS(gdk_pixbuf_simple_anim_parent_class)->finalize(object);
}

static void iter_finalize(GObject *object)
{
  g_object_unref(((GdkPixbufSimpleAnimIter *)object)->animation);
  G_OBJECT_CLASS(gdk_pixbuf_simple_anim_iter_parent_class)->finalize(object);
}

static gboolean simple_static(GdkPixbufAnimation *a)
{
  return GDK_PIXBUF_SIMPLE_ANIM(a)->frames->len == 1;
}

static GdkPixbuf *simple_image(GdkPixbufAnimation *a)
{
  GdkPixbufSimpleAnim *simple = GDK_PIXBUF_SIMPLE_ANIM(a);
  return simple->frames->len ? frame_at(simple, 0)->pixbuf : NULL;
}

static void simple_size(GdkPixbufAnimation *a, int *width, int *height)
{
  GdkPixbufSimpleAnim *simple = GDK_PIXBUF_SIMPLE_ANIM(a);
  *width = simple->width;
  *height = simple->height;
}

static GdkPixbufAnimationIter *simple_iter(GdkPixbufAnimation *a, const GTimeVal *start)
{
  GdkPixbufSimpleAnimIter *i = g_object_new(gdk_pixbuf_simple_anim_iter_get_type(), NULL);
  i->animation = g_object_ref(GDK_PIXBUF_SIMPLE_ANIM(a));
  i->start = *start;
  i->remaining = i->animation->frames->len > 1 ? (int)frame_at(i->animation, 0)->end : -1;
  return GDK_PIXBUF_ANIMATION_ITER(i);
}

static int iter_delay(GdkPixbufAnimationIter *i)
{
  return ((GdkPixbufSimpleAnimIter *)i)->remaining;
}

static GdkPixbuf *iter_pixbuf(GdkPixbufAnimationIter *i)
{
  GdkPixbufSimpleAnimIter *iter = (GdkPixbufSimpleAnimIter *)i;
  return iter->animation->frames->len ? frame_at(iter->animation, iter->frame)->pixbuf : NULL;
}

static gboolean iter_loading(GdkPixbufAnimationIter *i)
{
  (void)i;
  return FALSE;
}

static gboolean iter_advance(GdkPixbufAnimationIter *i, const GTimeVal *current)
{
  GdkPixbufSimpleAnimIter *iter = (GdkPixbufSimpleAnimIter *)i;
  GdkPixbufSimpleAnim *a = iter->animation;
  guint count = a->frames->len;
  if (count < 2) {
    return FALSE;
  }

  long double elapsed = ((long double)current->tv_sec - iter->start.tv_sec) * 1000 +
                        ((long double)current->tv_usec - iter->start.tv_usec) / 1000;
  if (elapsed < 0) {
    iter->start = *current;
    elapsed = 0;
  }
  guint64 total = frame_at(a, count - 1)->end;
  guint previous = iter->frame;
  if (a->plays && elapsed >= (long double)total * a->plays) {
    iter->frame = count - 1;
    iter->remaining = -1;
  } else {
    guint64 position = (guint64)fmodl(elapsed, total);
    guint first = 0, last = count - 1;
    while (first < last) {
      guint middle = first + (last - first) / 2;
      if (position < frame_at(a, middle)->end) {
        last = middle;
      } else {
        first = middle + 1;
      }
    }
    iter->frame = first;
    iter->remaining = (int)(frame_at(a, first)->end - position);
  }
  return previous != iter->frame;
}

static void gdk_pixbuf_simple_anim_init(GdkPixbufSimpleAnim *a)
{
  a->frames = g_array_new(FALSE, FALSE, sizeof(Frame));
  g_array_set_clear_func(a->frames, frame_clear);
  a->plays = 1;
}

static void gdk_pixbuf_simple_anim_class_init(GdkPixbufSimpleAnimClass *klass)
{
  GdkPixbufAnimationClass *animation = GDK_PIXBUF_ANIMATION_CLASS(klass);
  G_OBJECT_CLASS(klass)->finalize = simple_finalize;
  animation->is_static_image = simple_static;
  animation->get_static_image = simple_image;
  animation->get_size = simple_size;
  animation->get_iter = simple_iter;
}

static void gdk_pixbuf_simple_anim_iter_init(GdkPixbufSimpleAnimIter *i)
{
  (void)i;
}
static void gdk_pixbuf_simple_anim_iter_class_init(GdkPixbufSimpleAnimIterClass *klass)
{
  GdkPixbufAnimationIterClass *iter = GDK_PIXBUF_ANIMATION_ITER_CLASS(klass);
  G_OBJECT_CLASS(klass)->finalize = iter_finalize;
  iter->get_delay_time = iter_delay;
  iter->get_pixbuf = iter_pixbuf;
  iter->on_currently_loading_frame = iter_loading;
  iter->advance = iter_advance;
}

static void gdk_pixbuf_non_anim_init(GdkPixbufNonAnim *a)
{
  (void)a;
}
static void gdk_pixbuf_non_anim_class_init(GdkPixbufNonAnimClass *klass)
{
  (void)klass;
}

GdkPixbufAnimation *gdk_pixbuf_non_anim_new(GdkPixbuf *pixbuf)
{
  GdkPixbufSimpleAnim *a = g_object_new(GDK_TYPE_PIXBUF_NON_ANIM, NULL);
  a->width = gdk_pixbuf_get_width(pixbuf);
  a->height = gdk_pixbuf_get_height(pixbuf);
  append_frame(a, pixbuf, 1);
  return GDK_PIXBUF_ANIMATION(a);
}

GdkPixbufSimpleAnim *gdk_pixbuf_simple_anim_new(gint width, gint height, gfloat rate)
{
  g_return_val_if_fail(width > 0 && height > 0 && isfinite(rate) && rate > 0, NULL);
  GdkPixbufSimpleAnim *a = g_object_new(GDK_TYPE_PIXBUF_SIMPLE_ANIM, NULL);
  a->width = width;
  a->height = height;
  a->delay = (int)CLAMP(1000.0 / rate, 1.0, G_MAXINT);
  return a;
}

void gdk_pixbuf_simple_anim_add_frame(GdkPixbufSimpleAnim *a, GdkPixbuf *pixbuf)
{
  g_return_if_fail(GDK_IS_PIXBUF_SIMPLE_ANIM(a) && GDK_IS_PIXBUF(pixbuf));
  append_frame(a, pixbuf, MAX(1, a->delay));
}

void gdk_pixbuf_simple_anim_set_loop(GdkPixbufSimpleAnim *a, gboolean loop)
{
  a->plays = loop ? 0 : 1;
}

gboolean gdk_pixbuf_simple_anim_get_loop(GdkPixbufSimpleAnim *a)
{
  return !a->plays;
}

static gboolean store_animation_frame(GdkPixbufSimpleAnim *a, const guint8 *rgba,
                                      int width, int height, gboolean rgba16, int delay)
{
  g_autoptr(GdkPixbuf) pixels = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, width, height);
  if (!pixels) {
    return FALSE;
  }
  gsize bytes = gdk_pixbuf_get_byte_length(pixels);
  guint8 *output = gdk_pixbuf_get_pixels(pixels);
  if (rgba16) {
    for (gsize i = 0; i < bytes; i++) {
      output[i] = rgba[2 * i];
    }
  } else {
    memcpy(output, rgba, bytes);
  }
  if (a->width != width || a->height != height) {
    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(pixels, a->width, a->height, GDK_INTERP_BILINEAR);
    if (!scaled) {
      return FALSE;
    }
    g_object_unref(pixels);
    pixels = scaled;
  }
  append_frame(a, pixels, delay);
  return TRUE;
}

static int gif_frame(void *user, const cats_gif_info_v1751 *info, const cats_gif_frame_v1751 *frame,
                     const uint8_t *rgba, size_t bytes)
{
  (void)bytes;
  int delay = frame->delay_centiseconds * 10;
  return store_animation_frame(user, rgba, info->width, info->height, FALSE, delay ? MAX(20, delay) : 100) ? 0 : -1;
}

static GdkPixbufAnimation *cats_pixbuf_decode_gif(const guint8 *data, gsize size, int width, int height, GError **error)
{
  GdkPixbufSimpleAnim *a = g_object_new(GDK_TYPE_PIXBUF_SIMPLE_ANIM, NULL);
  a->width = width;
  a->height = height;
  cats_gif_info_v1751 info;
  /* Budget for retained frames at both source and requested resolution. */
  gsize limit = CATS_GIF_MAX_BYTES_V1751;
  int stride = gdk_pixbuf_calculate_rowstride(GDK_COLORSPACE_RGB, TRUE, 8, width, height);
  gsize source = size >= 10 ? (gsize)cats_gif__get16_v1751(data + 6) * cats_gif__get16_v1751(data + 8) : 0;
  if (stride > 0 && source) {
    gsize target = (gsize)stride / 4 * height;
    if (target > source) {
      limit = (limit / 4 / target) * source * 4;
    }
  }
  if (stride <= 0 || !source || !limit ||
      cats_gif_decode_rgba_animation_v1751(data, size, 0, limit, gif_frame, a, &info)) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "Cannot decode GIF animation");
    g_object_unref(a);
    return NULL;
  }
  a->plays = info.loop_count < 0 ? 1 : info.loop_count ? (guint)info.loop_count + 1 : 0;
  return GDK_PIXBUF_ANIMATION(a);
}

#define MAX_ANIMATION_BYTES ((gsize)128u * 1024u * 1024u)

static gsize animation_decode_limit(int width, int height, int out_width, int out_height,
                                    gboolean rgba16, gsize limit)
{
  int stride = gdk_pixbuf_calculate_rowstride(GDK_COLORSPACE_RGB, TRUE, 8, width, height);
  int out_stride = gdk_pixbuf_calculate_rowstride(GDK_COLORSPACE_RGB, TRUE, 8, out_width, out_height);
  if (stride < 0 || out_stride < 0) {
    return 0;
  }
  guint64 src_bytes = (guint64)stride * height * (rgba16 ? 2 : 1);
  gsize out_bytes = (gsize)out_stride * out_height;
  if (src_bytes > limit || out_bytes > limit) {
    return 0;
  }
  return out_bytes > src_bytes ? (limit / out_bytes) * (gsize)src_bytes : limit;
}

typedef struct {
  GdkPixbufSimpleAnim *animation;
  int width, height;
  gboolean rgba16, failed;
} ApngFrames;

static int apng_frame(void *user, uint32_t index, const cats_apng_frame_v1752 *frame,
                      const guint8 *rgba, gsize bytes)
{
  (void)index;
  (void)bytes;
  ApngFrames *frames = user;
  unsigned denominator = frame->delay_den ? frame->delay_den : 100;
  int delay = (1000u * frame->delay_num + denominator / 2) / denominator;
  frames->failed = !store_animation_frame(frames->animation, rgba, frames->width, frames->height,
                                          frames->rgba16, MAX(1, delay));
  return frames->failed ? -1 : 0;
}

static GdkPixbufAnimation *decode_apng(const guint8 *data, gsize size, int width, int height,
                                       int out_width, int out_height, GError **error)
{
  g_autoptr(GdkPixbufSimpleAnim) animation = g_object_new(GDK_TYPE_PIXBUF_SIMPLE_ANIM, NULL);
  animation->width = out_width;
  animation->height = out_height;
  ApngFrames frames = {animation, width, height, data[24] == 16, FALSE};
  cats_apng_info_v1752 info;
  gsize limit = animation_decode_limit(width, height, out_width, out_height,
                                       frames.rgba16, MAX_ANIMATION_BYTES);
  int status = limit ? cats_apng_decode_v1752(data, size, limit, apng_frame, &frames, &info) : CATS_NATIVE_PNG_NOSPACE;
  if (status) {
    GdkPixbufError code = frames.failed || status == CATS_NATIVE_PNG_NOSPACE ? GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY :
                          status == CATS_NATIVE_PNG_UNSUPPORTED ? GDK_PIXBUF_ERROR_UNSUPPORTED_OPERATION :
                          GDK_PIXBUF_ERROR_CORRUPT_IMAGE;
    g_set_error_literal(error, GDK_PIXBUF_ERROR, code, "Cannot decode APNG animation");
    return NULL;
  }
  animation->plays = info.plays;
  return GDK_PIXBUF_ANIMATION(g_steal_pointer(&animation));
}

static GdkPixbufAnimation *decode_webp_animation(const guint8 *data, gsize size, int width, int height,
    int out_width, int out_height, gboolean still, GError **error)
{
  gsize limit = animation_decode_limit(width, height, out_width, out_height, FALSE, MAX_ANIMATION_BYTES);
  cats_webp_anim_result_v1736 decoded;
  int status = limit ? cats_webp_decode_animation_v1736(data, size, limit, &decoded) : -4;
  if (status) {
    GdkPixbufError code = status == -3 ? GDK_PIXBUF_ERROR_UNSUPPORTED_OPERATION :
                          (status == -2 || status == -4) ? GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY :
                          GDK_PIXBUF_ERROR_CORRUPT_IMAGE;
    g_set_error_literal(error, GDK_PIXBUF_ERROR, code, "Cannot decode WebP animation");
    return NULL;
  }
  g_autoptr(GdkPixbufSimpleAnim) animation = g_object_new(GDK_TYPE_PIXBUF_SIMPLE_ANIM, NULL);
  animation->width = out_width;
  animation->height = out_height;
  animation->plays = decoded.loop;
  gsize frame_bytes = decoded.rgba_bytes / decoded.frames;
  for (gsize i = 0; i < (still ? 1 : decoded.frames); i++) {
    if (!store_animation_frame(animation, decoded.rgba + i * frame_bytes, decoded.width, decoded.height,
                               FALSE, MAX(1u, decoded.duration_ms[i]))) {
      cats_webp_anim_free_v1736(&decoded);
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot store WebP frame");
      return NULL;
    }
  }
  cats_webp_anim_free_v1736(&decoded);
  return GDK_PIXBUF_ANIMATION(g_steal_pointer(&animation));
}

GdkPixbufAnimation *gdk_pixbuf_animation_new_from_file(const char *filename, GError **error)
{
  return cats_pixbuf_load_file(filename, TRUE, NULL, error);
}
G_GNUC_END_IGNORE_DEPRECATIONS

/* Incremental loaders and input streams */
typedef struct {
  GByteArray *buffer;
  GdkPixbufFormat *format;
  GdkPixbufModule *module;
  gpointer context;
  GdkPixbuf *pixbuf;
  GdkPixbufAnimation *animation;
  GError *failure;
  const char *filename;
  int width, height;
  int requested_width, requested_height;
  gboolean closed, busy, sized, size_only, still, finalizing, invalid_size;
} Loader;

enum { SIZE_PREPARED, AREA_PREPARED, AREA_UPDATED, CLOSED, NUM_SIGNALS };
static guint signals[NUM_SIGNALS];

G_DEFINE_TYPE(GdkPixbufLoader, gdk_pixbuf_loader, G_TYPE_OBJECT)

static void stop_context(Loader *l, GError **error)
{
  if (l->context) {
    gpointer context = g_steal_pointer(&l->context);
    if (!l->module->stop_load(context, error) && error && !*error) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "Loader could not finish decoding");
    }
  }
}

static void loader_finalize(GObject *object)
{
  GdkPixbufLoader *loader = GDK_PIXBUF_LOADER(object);
  Loader *l = loader->priv;
  l->finalizing = TRUE;
  stop_context(l, NULL);
  g_clear_object(&l->pixbuf);
  g_clear_object(&l->animation);
  g_clear_error(&l->failure);
  g_byte_array_unref(l->buffer);
  g_free(l);
  G_OBJECT_CLASS(gdk_pixbuf_loader_parent_class)->finalize(object);
}

static void gdk_pixbuf_loader_init(GdkPixbufLoader *loader)
{
  Loader *l = g_new0(Loader, 1);
  l->buffer = g_byte_array_new();
  l->requested_width = -1;
  l->requested_height = -1;
  loader->priv = l;
}

static void gdk_pixbuf_loader_class_init(GdkPixbufLoaderClass *klass)
{
  GType type = G_TYPE_FROM_CLASS(klass);
  G_OBJECT_CLASS(klass)->finalize = loader_finalize;
  signals[SIZE_PREPARED] = g_signal_new("size-prepared", type, G_SIGNAL_RUN_LAST,
                                        G_STRUCT_OFFSET(GdkPixbufLoaderClass, size_prepared), NULL, NULL, NULL, G_TYPE_NONE, 2, G_TYPE_INT, G_TYPE_INT);
  signals[AREA_PREPARED] = g_signal_new("area-prepared", type, G_SIGNAL_RUN_LAST,
                                        G_STRUCT_OFFSET(GdkPixbufLoaderClass, area_prepared), NULL, NULL, NULL, G_TYPE_NONE, 0);
  signals[AREA_UPDATED] = g_signal_new("area-updated", type, G_SIGNAL_RUN_LAST,
                                       G_STRUCT_OFFSET(GdkPixbufLoaderClass, area_updated), NULL, NULL, NULL, G_TYPE_NONE, 4,
                                       G_TYPE_INT, G_TYPE_INT, G_TYPE_INT, G_TYPE_INT);
  signals[CLOSED] = g_signal_new("closed", type, G_SIGNAL_RUN_LAST,
                                 G_STRUCT_OFFSET(GdkPixbufLoaderClass, closed), NULL, NULL, NULL, G_TYPE_NONE, 0);
}

GdkPixbufLoader *gdk_pixbuf_loader_new(void)
{
  return g_object_new(GDK_TYPE_PIXBUF_LOADER, NULL);
}

static GdkPixbufLoader *loader_new_for(const char *name, gboolean mime, GError **error)
{
  GdkPixbufFormat *format = cats_pixbuf_format_find(name, mime);
  if (!format) {
    g_set_error(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_UNKNOWN_TYPE, "Unknown image format: %s", name);
    return NULL;
  }
  GdkPixbufLoader *loader = gdk_pixbuf_loader_new();
  ((Loader *)loader->priv)->format = format;
  return loader;
}

GdkPixbufLoader *gdk_pixbuf_loader_new_with_type(const char *type, GError **error)
{
  g_return_val_if_fail(type != NULL, NULL);
  return loader_new_for(type, FALSE, error);
}

GdkPixbufLoader *gdk_pixbuf_loader_new_with_mime_type(const char *mime, GError **error)
{
  g_return_val_if_fail(mime != NULL, NULL);
  return loader_new_for(mime, TRUE, error);
}

void gdk_pixbuf_loader_set_size(GdkPixbufLoader *loader, int width, int height)
{
  Loader *l = loader->priv;
  g_return_if_fail((width == 0 && height == 0) || (width > 0 && height > 0));
  if (!l->closed && !l->sized) {
    l->requested_width = width;
    l->requested_height = height;
  }
}

GdkPixbuf *gdk_pixbuf_loader_get_pixbuf(GdkPixbufLoader *loader)
{
  return ((Loader *)loader->priv)->pixbuf;
}
GdkPixbufAnimation *gdk_pixbuf_loader_get_animation(GdkPixbufLoader *loader)
{
  return ((Loader *)loader->priv)->animation;
}
GdkPixbufFormat *gdk_pixbuf_loader_get_format(GdkPixbufLoader *loader)
{
  return ((Loader *)loader->priv)->format;
}

static void size_prepared(int *width, int *height, gpointer user)
{
  GdkPixbufLoader *loader = user;
  Loader *l = loader->priv;
  if (l->finalizing) {
    *width = *height = 0;
    return;
  }
  if (*width > 0 && *height > 0 && !l->sized) {
    l->width = *width;
    l->height = *height;
    g_signal_emit(loader, signals[SIZE_PREPARED], 0, *width, *height);
    l->sized = TRUE;
  }
  if (l->requested_width >= 0) {
    *width = l->requested_width;
    *height = l->requested_height;
  }
}

static void area_prepared(GdkPixbuf *pixbuf, GdkPixbufAnimation *animation, gpointer user)
{
  GdkPixbufLoader *loader = user;
  Loader *l = loader->priv;
  if (!l->finalizing && !l->pixbuf) {
    l->pixbuf = g_object_ref(pixbuf);
    l->animation = animation ? g_object_ref(animation) : gdk_pixbuf_non_anim_new(pixbuf);
    g_signal_emit(loader, signals[AREA_PREPARED], 0);
  }
}

static void area_updated(GdkPixbuf *pixbuf, int x, int y, int width, int height, gpointer user)
{
  (void)pixbuf;
  GdkPixbufLoader *loader = user;
  if (!((Loader *)loader->priv)->finalizing) {
    g_signal_emit(loader, signals[AREA_UPDATED], 0, x, y, width, height);
  }
}

static gboolean is_apng(const guint8 *data, gsize size)
{
  if (size < 33 || memcmp(data, "\211PNG\r\n\032\n", 8)) {
    return FALSE;
  }
  for (gsize offset = 8; size - offset >= 12;) {
    const guint8 *chunk = data + offset;
    if (!memcmp(chunk + 4, "acTL", 4)) {
      return TRUE;
    }
    if (!memcmp(chunk + 4, "IEND", 4)) {
      break;
    }
    guint32 length = cats_native_png__u32(chunk);
    if (length > size - offset - 12) {
      break;
    }
    offset += (gsize)length + 12;
  }
  return FALSE;
}

static gboolean is_avis(const guint8 *data, gsize size)
{
  if (size < 16 || memcmp(data + 4, "ftyp", 4)) {
    return FALSE;
  }
  gsize end = ((gsize)data[0] << 24 | data[1] << 16 | data[2] << 8 | data[3]);
  if (end > size) {
    end = size;
  }
  for (gsize i = 8; i + 4 <= end; i += 4) {
    if (i != 12 && !memcmp(data + i, "avis", 4)) {
      return TRUE;
    }
  }
  return FALSE;
}

static int jxl_animation_frame(void *user, const cats_image *image, unsigned delay, unsigned loops)
{
  GdkPixbufSimpleAnim *animation = user;
  if (image->width > G_MAXINT || image->height > G_MAXINT) return CATS_ERR_NOMEM;
  if (!animation->width) animation->width = (int)image->width;
  if (!animation->height) animation->height = (int)image->height;
  if (!animation->frames->len) animation->plays = loops;
  int out_stride = gdk_pixbuf_calculate_rowstride(GDK_COLORSPACE_RGB, TRUE, 8,
                                                 animation->width, animation->height);
  if (out_stride <= 0 ||
      (guint64)out_stride * animation->height > MAX_ANIMATION_BYTES / (1u + animation->frames->len))
    return CATS_ERR_NOMEM;
  if (!store_animation_frame(animation, image->rgba, image->width, image->height, FALSE, (int)delay))
    return CATS_ERR_NOMEM;
  return CATS_OK;
}

static GdkPixbufAnimation *decode_jxl_animation(const guint8 *data, gsize size,
                                                int width, int height, GError **error)
{
  g_autoptr(GdkPixbufSimpleAnim) animation = g_object_new(GDK_TYPE_PIXBUF_SIMPLE_ANIM, NULL);
  animation->width = MAX(0, width);
  animation->height = MAX(0, height);
  int rc = cats_shared_jxl_anim_decode(data, size, jxl_animation_frame, animation);
  if (rc == CATS_ERR_FORMAT) return NULL;
  if (rc != CATS_OK) {
    GdkPixbufError code = rc == CATS_ERR_NOMEM ? GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY :
                          rc == CATS_ERR_UNSUPPORTED ? GDK_PIXBUF_ERROR_UNSUPPORTED_OPERATION :
                          GDK_PIXBUF_ERROR_CORRUPT_IMAGE;
    g_set_error_literal(error, GDK_PIXBUF_ERROR, code, "Cannot decode JPEG XL animation");
    return NULL;
  }
  uint8_t *profile = NULL;
  size_t profile_size = 0;
  int xyb;
  if (cats_shared_jxl_read_icc(data, size, &profile, &profile_size, &xyb) == CATS_OK &&
      profile_size && !xyb)
    for (guint i = 0; i < animation->frames->len; i++)
      set_profile(frame_at(animation, i)->pixbuf, profile, profile_size);
  free(profile);
  return GDK_PIXBUF_ANIMATION(g_steal_pointer(&animation));
}

static GdkPixbufAnimation *decode_avif_animation(const guint8 *data, gsize size, int out_width, int out_height, GError **error)
{
  unsigned w = 0, h = 0, count = 0, *delays = NULL;
  uint8_t *rgba = NULL;
  int rc = cats_shared_avif_anim_decode(data, size, &w, &h, &count, &rgba, &delays);
  if (rc != CATS_OK) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, rc == CATS_ERR_NOMEM ? GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY :
                        GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "Cannot decode AVIF animation");
    return NULL;
  }
  GdkPixbufSimpleAnim *a = g_object_new(GDK_TYPE_PIXBUF_SIMPLE_ANIM, NULL);
  a->width = out_width > 0 ? out_width : (int)w;
  a->height = out_height > 0 ? out_height : (int)h;
  a->plays = 0;
  for (unsigned i = 0; i < count; i++) {
    if (!store_animation_frame(a, rgba + (gsize)i * w * h * 4, (int)w, (int)h, FALSE, delays[i] ? MAX(20, (int)delays[i]) : 100)) {
      g_object_unref(a);
      a = NULL;
      break;
    }
  }
  free(rgba);
  free(delays);
  if (!a) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot store AVIF animation");
    return NULL;
  }
  return GDK_PIXBUF_ANIMATION(a);
}

static gboolean is_extended_webp(const guint8 *data, gsize size)
{
  return size >= 30 && !memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WEBPVP8X", 8) &&
         cats_webp_read32(data + 16) == 10;
}

static void sniff_size(GdkPixbufLoader *loader)
{
  Loader *l = loader->priv;
  const guint8 *p = l->buffer->data;
  guint n = l->buffer->len;
  int width = 0, height = 0;
  const char *name = l->format->name;
  if (!strcmp(name, "gif") && n >= 10 && !memcmp(p, "GIF", 3)) {
    width = p[6] | p[7] << 8;
    height = p[8] | p[9] << 8;
  } else if ((!strcmp(name, "png") && n >= 24 && !memcmp(p, "\211PNG\r\n\032\n", 8) &&
              !memcmp(p + 12, "IHDR", 4)) ||
             (!strcmp(name, "qoi") && n >= 12 && !memcmp(p, "qoif", 4))) {
    const guint8 *dimensions = p + (name[0] == 'p' ? 16 : 4);
    guint32 w, h;
    memcpy(&w, dimensions, sizeof(w));
    memcpy(&h, dimensions + 4, sizeof(h));
    w = GUINT32_FROM_BE(w);
    h = GUINT32_FROM_BE(h);
    if (w <= G_MAXINT && h <= G_MAXINT) {
      width = w;
      height = h;
    }
  } else if (!strcmp(name, "webp") && is_extended_webp(p, n)) {
    width = 1 + cats_webp_anim_read24_v1736(p + 24);
    height = 1 + cats_webp_anim_read24_v1736(p + 27);
  } else if (!strcmp(name, "jpeg") && n > 2 && p[0] == 0xff && p[1] == 0xd8) {
    guint i = 2;
    while (n - i >= 4 && p[i++] == 0xff) {
      while (i < n && p[i] == 0xff) {
        i++;
      }
      if (n - i < 3) {
        break;
      }
      guint marker = p[i++];
      guint length = (p[i] << 8) | p[i + 1];
      if (marker == 0xda || marker == 0xd9 || length < 2 || length > n - i) {
        break;
      }
      if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc && length >= 7) {
        height = (p[i + 3] << 8) | p[i + 4];
        width = (p[i + 5] << 8) | p[i + 6];
        break;
      }
      i += length;
    }
  }
  if (width > 0 && height > 0) {
    size_prepared(&width, &height, loader);
  }
}

static gboolean start_module(GdkPixbufLoader *loader, GError **error)
{
  Loader *l = loader->priv;
  l->module = cats_pixbuf_format_module(l->format, error);
  if (*error) {
    return FALSE;
  }
  if (l->module && l->module->begin_load && l->module->stop_load && l->module->load_increment) {
    l->context = l->module->begin_load(size_prepared, area_prepared, area_updated, loader, error);
    if (!l->context && !*error) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Cannot initialize loader module");
    }
  }
  return !*error;
}

static gboolean append_input(GdkPixbufLoader *loader, const guchar *data, gsize count, GError **error)
{
  Loader *l = loader->priv;
  if (l->context) {
    while (count) {
      guint chunk = MIN(count, G_MAXUINT);
      if (!l->module->load_increment(l->context, data, chunk, error)) {
        return FALSE;
      }
      data += chunk;
      count -= chunk;
    }
    return TRUE;
  }
  if (count > G_MAXUINT - l->buffer->len) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Image input is too large");
    return FALSE;
  }
  if (count) {
    g_byte_array_append(l->buffer, data, (guint)count);
  }
  if (!l->format) {
    l->format = cats_pixbuf_format_detect(l->buffer->data, l->buffer->len, NULL, l->buffer->len >= 4096);
  }
  if (l->format && !l->module && !l->sized && !start_module(loader, error)) {
    return FALSE;
  }
  if (l->context) {
    gboolean ok = !l->buffer->len || l->module->load_increment(l->context, l->buffer->data, l->buffer->len, error);
    g_byte_array_set_size(l->buffer, 0);
    return ok;
  }
  if (l->format && !l->module && !l->sized) {
    sniff_size(loader);
  }
  return TRUE;
}

gboolean gdk_pixbuf_loader_write(GdkPixbufLoader *loader, const guchar *data, gsize count, GError **error)
{
  g_return_val_if_fail(GDK_IS_PIXBUF_LOADER(loader), FALSE);
  g_return_val_if_fail(data || !count, FALSE);
  Loader *l = loader->priv;
  if (l->closed || l->busy) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Loader is closed or busy");
    return FALSE;
  }
  if (!l->failure) {
    g_autoptr(GdkPixbufLoader) keep = g_object_ref(loader);
    l->busy = TRUE;
    if (!append_input(loader, data, count, &l->failure) && !l->failure) {
      g_set_error_literal(&l->failure, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "Loader rejected image data");
    }
    l->busy = FALSE;
    if (!l->failure) {
      return TRUE;
    }
    g_propagate_error(error, g_error_copy(l->failure));
    return FALSE;
  }
  g_propagate_error(error, g_error_copy(l->failure));
  return FALSE;
}

gboolean gdk_pixbuf_loader_write_bytes(GdkPixbufLoader *loader, GBytes *bytes, GError **error)
{
  gsize size;
  const guchar *data = g_bytes_get_data(bytes, &size);
  return gdk_pixbuf_loader_write(loader, data, size, error);
}

static GdkPixbufAnimation *atomic_module_load(Loader *l, GError **error)
{
  GdkPixbufModule *module = l->module;
  FILE *file = tmpfile();
  if (!file) {
    int reason = errno;
    g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(reason), "%s", g_strerror(reason));
    return NULL;
  }
  GdkPixbufAnimation *animation = NULL;
  if (fwrite(l->buffer->data, 1, l->buffer->len, file) == l->buffer->len && !fseek(file, 0, SEEK_SET)) {
    if (module->load_animation && (!l->still || !module->load)) {
      animation = module->load_animation(file, error);
    } else if (module->load) {
      g_autoptr(GdkPixbuf) p = module->load(file, error);
      if (p) {
        animation = gdk_pixbuf_non_anim_new(p);
      }
    }
  }
  fclose(file);
  return animation;
}

static GdkPixbuf *load_svg(GdkPixbufLoader *loader, const guint8 *data, gsize size, GError **error)
{
  g_autoptr(GError) svg_error = NULL;
  CatsSvg *svg = cats_svg_open(data, size, &svg_error);
  GdkPixbuf *pixbuf = NULL;
  if (svg) {
    double natural_w, natural_h;
    cats_svg_size(svg, &natural_w, &natural_h);
    if (natural_w > G_MAXINT || natural_h > G_MAXINT) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "SVG dimensions are too large");
    } else {
      int width = MAX(1, (int)ceil(natural_w)), height = MAX(1, (int)ceil(natural_h));
      size_prepared(&width, &height, loader);
      if (width > 0 && height > 0) {
        guint8 *rgba = cats_svg_render(svg, width, height, &svg_error);
        if (rgba) {
          pixbuf = gdk_pixbuf_new_from_data(rgba, GDK_COLORSPACE_RGB, TRUE, 8,
                                            width, height, width * 4, free_glib_pixels, NULL);
          if (!pixbuf) g_free(rgba);
        }
      }
    }
    cats_svg_free(svg);
  }
  if (svg_error) {
    int code = svg_error->code == CATS_SVG_ERROR_LIMIT ? GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY :
               GDK_PIXBUF_ERROR_CORRUPT_IMAGE;
    g_set_error_literal(error, GDK_PIXBUF_ERROR, code, svg_error->message);
  }
  return pixbuf;
}

static void finish_buffer(GdkPixbufLoader *loader, GError **error)
{
  Loader *l = loader->priv;
  if (l->format && !l->module && !strcmp(l->format->name, "tiff") &&
      cats_dng_detect(l->buffer->data, l->buffer->len)) {
    GdkPixbufFormat *dng = cats_pixbuf_format_find("dng", FALSE);
    if (dng) l->format = dng;
  }
  if (l->format && !l->module && !strcmp(l->format->name, "tiff") && cats_raw_detect(l->buffer->data, l->buffer->len)) {
    GdkPixbufFormat *raw = cats_pixbuf_format_find("raw", FALSE);
    if (raw) l->format = raw;
  }
  if (!l->format) {
    l->format = cats_pixbuf_format_detect(l->buffer->data, l->buffer->len, l->filename, TRUE);
    if (l->format && !append_input(loader, NULL, 0, error)) {
      stop_context(l, NULL);
      return;
    }
    if (l->context) {
      stop_context(l, error);
      return;
    }
  }
  if (l->requested_width == 0 && l->sized) {
    return;
  }
  g_autoptr(GdkPixbufAnimation) animation = NULL;
  g_autoptr(GdkPixbuf) pixbuf = NULL;
  if (l->module) {
    animation = atomic_module_load(l, error);
  } else {
    const guint8 *data = l->buffer->data;
    gsize size = l->buffer->len;
    const char *type = l->format ? l->format->name : "";
    int width = l->requested_width > 0 ? l->requested_width : l->width;
    int height = l->requested_height > 0 ? l->requested_height : l->height;
    if (!strcmp(type, "svg")) {
      pixbuf = load_svg(loader, data, size, error);
    } else if (l->sized && !l->still && !strcmp(type, "gif")) {
      animation = cats_pixbuf_decode_gif(data, size, width, height, error);
    } else if (l->sized && !l->still && !strcmp(type, "png") && is_apng(data, size)) {
      animation = decode_apng(data, size, l->width, l->height, width, height, error);
    } else if (!l->still && !strcmp(type, "avif") && is_avis(data, size)) {
      animation = decode_avif_animation(data, size, l->requested_width > 0 ? l->requested_width : 0,
                                        l->requested_height > 0 ? l->requested_height : 0, error);
    } else if (!l->still && !strcmp(type, "jxl")) {
      g_autoptr(GError) animation_error = NULL;
      animation = decode_jxl_animation(data, size, l->requested_width, l->requested_height, &animation_error);
      if (animation_error) g_propagate_error(error, g_steal_pointer(&animation_error));
      else if (!animation) pixbuf = cats_pixbuf_decode(data, size, l->filename, type, error);
    } else if (l->sized && !strcmp(type, "webp") && is_extended_webp(data, size) && (data[20] & 2)) {
      animation = decode_webp_animation(data, size, l->width, l->height, width, height, l->still, error);
    } else {
      pixbuf = cats_pixbuf_decode(data, size, l->filename, l->format ? type : NULL, error);
    }
  }
  if (animation) {
    GdkPixbuf *first = gdk_pixbuf_animation_get_static_image(animation);
    if (first) {
      g_set_object(&pixbuf, first);
    }
  }
  if (!pixbuf) {
    return;
  }
  int width = gdk_pixbuf_get_width(pixbuf), height = gdk_pixbuf_get_height(pixbuf);
  size_prepared(&width, &height, loader);
  if (!width || !height) {
    return;
  }
  if ((!animation || gdk_pixbuf_animation_is_static_image(animation)) &&
      (width != gdk_pixbuf_get_width(pixbuf) || height != gdk_pixbuf_get_height(pixbuf))) {
    GdkPixbuf *scaled = gdk_pixbuf_scale_simple(pixbuf, width, height, GDK_INTERP_BILINEAR);
    if (!scaled) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot scale image");
      return;
    }
    gdk_pixbuf_copy_options(pixbuf, scaled);
    g_clear_object(&animation);
    g_object_unref(pixbuf);
    pixbuf = scaled;
  }
  area_prepared(pixbuf, animation, loader);
  area_updated(pixbuf, 0, 0, gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf), loader);
}

gboolean gdk_pixbuf_loader_close(GdkPixbufLoader *loader, GError **error)
{
  g_return_val_if_fail(GDK_IS_PIXBUF_LOADER(loader), FALSE);
  Loader *l = loader->priv;
  if (l->busy) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Loader is busy");
    return FALSE;
  }
  g_autoptr(GdkPixbufLoader) keep = g_object_ref(loader);
  if (l->closed) {
    return TRUE;
  }
  {
    l->busy = TRUE;
    if (l->context) {
      stop_context(l, l->failure || (l->sized && l->requested_width == 0) ? NULL : &l->failure);
    } else if (!l->failure) {
      finish_buffer(loader, &l->failure);
    }
    if (!l->failure && !l->pixbuf && !(l->sized && l->requested_width == 0)) {
      g_set_error_literal(&l->failure, GDK_PIXBUF_ERROR,
                          l->format ? GDK_PIXBUF_ERROR_CORRUPT_IMAGE : GDK_PIXBUF_ERROR_UNKNOWN_TYPE,
                          "Loader produced no image");
    }
    g_byte_array_set_size(l->buffer, 0);
    l->busy = FALSE;
    l->closed = TRUE;
    g_signal_emit(loader, signals[CLOSED], 0);
  }
  if (l->failure) {
    g_propagate_error(error, g_error_copy(l->failure));
    return FALSE;
  }
  return TRUE;
}

static gboolean feed_stream(GdkPixbufLoader *loader, GInputStream *stream, GCancellable *cancel, GError **error)
{
  Loader *l = loader->priv;
  guint8 data[8192];
  gboolean first = TRUE;
  while (!(l->size_only && l->sized)) {
    gssize count = g_input_stream_read(stream, data, sizeof(data), cancel, error);
    /* Avoid buffering entire QuickTime movies during directory scans. */
    if (l->size_only && first &&
        count >= 20 && !memcmp(data, "\0\0\0\024ftypqt  ", 12) && !memcmp(data + 16, "qt  ", 4))
      return FALSE;
    first = FALSE;
    if (count < 0 || (count > 0 && !gdk_pixbuf_loader_write(loader, data, count, error))) {
      return FALSE;
    }
    if (!count) {
      break;
    }
  }
  return gdk_pixbuf_loader_close(loader, error);
}

GdkPixbufAnimation *cats_pixbuf_load_file(const char *filename, gboolean animation, LoadScale *scale, GError **error)
{
  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new();
  Loader *l = loader->priv;
  l->filename = filename;
  l->still = !animation;
  if (scale) g_signal_connect(loader, "size-prepared", G_CALLBACK(request_scale), scale);
  g_autofree gchar *data = NULL;
  gsize size;
  if (!g_file_get_contents(filename, &data, &size, error) ||
      !gdk_pixbuf_loader_write(loader, (const guchar *)data, size, error) ||
      !gdk_pixbuf_loader_close(loader, error)) {
    return NULL;
  }
  if (l->invalid_size) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Scaled dimensions are too large");
    return NULL;
  }
  return l->animation ? g_object_ref(l->animation) : NULL;
}

GdkPixbufAnimation *gdk_pixbuf_animation_new_from_stream(GInputStream *stream, GCancellable *cancel, GError **error)
{
  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new();
  Loader *l = loader->priv;
  return feed_stream(loader, stream, cancel, error) && l->animation ? g_object_ref(l->animation) : NULL;
}

GdkPixbufAnimation *gdk_pixbuf_animation_new_from_resource(const char *path, GError **error)
{
  g_autoptr(GInputStream) stream = g_resources_open_stream(path, G_RESOURCE_LOOKUP_FLAGS_NONE, error);
  return stream ? gdk_pixbuf_animation_new_from_stream(stream, NULL, error) : NULL;
}

static void query_size(GdkPixbufLoader *loader, int width, int height, gpointer user)
{
  (void)width;
  (void)height;
  (void)user;
  gdk_pixbuf_loader_set_size(loader, 0, 0);
}

GdkPixbufFormat *gdk_pixbuf_get_file_info(const gchar *filename, gint *width, gint *height)
{
  g_autoptr(GFile) file = g_file_new_for_path(filename);
  g_autoptr(GFileInputStream) stream = g_file_read(file, NULL, NULL);
  if (!stream) {
    return NULL;
  }
  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new();
  Loader *l = loader->priv;
  l->filename = filename;
  l->size_only = TRUE;
  g_signal_connect(loader, "size-prepared", G_CALLBACK(query_size), NULL);
  if (!feed_stream(loader, G_INPUT_STREAM(stream), NULL, NULL) && !l->sized) {
    return NULL;
  }
  if (!l->sized) {
    return NULL;
  }
  if (width) {
    *width = l->width;
  }
  if (height) {
    *height = l->height;
  }
  return l->format;
}

static void request_scale(GdkPixbufLoader *loader, int width, int height, gpointer user)
{
  LoadScale *scale = user;
  Loader *l = loader->priv;
  if (scale->scalable_only && (!l->format || !gdk_pixbuf_format_is_scalable(l->format))) return;
  int w = scale->width, h = scale->height;
  if (w == -1 && h == -1) {
    return;
  }
  if (scale->preserve || w == -1 || h == -1) {
    double ratio = MIN(w > 0 ? (double)w / width : G_MAXDOUBLE, h > 0 ? (double)h / height : G_MAXDOUBLE);
    double sw = round(width * ratio), sh = round(height * ratio);
    if (sw > G_MAXINT || sh > G_MAXINT) {
      l->invalid_size = TRUE;
      gdk_pixbuf_loader_set_size(loader, 0, 0);
      return;
    }
    w = MAX(1, (int)sw);
    h = MAX(1, (int)sh);
  }
  gdk_pixbuf_loader_set_size(loader, w, h);
  scale->applied = TRUE;
}

GdkPixbuf *gdk_pixbuf_new_from_stream_at_scale(GInputStream *stream, gint width, gint height, gboolean preserve,
    GCancellable *cancel, GError **error)
{
  if (!width || !height || width < -1 || height < -1) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Invalid image dimensions");
    return NULL;
  }
  g_autoptr(GdkPixbufLoader) loader = gdk_pixbuf_loader_new();
  Loader *l = loader->priv;
  l->still = TRUE;
  LoadScale scale = {.width = width, .height = height, .preserve = preserve};
  g_signal_connect(loader, "size-prepared", G_CALLBACK(request_scale), &scale);
  if (!feed_stream(loader, stream, cancel, error)) {
    return NULL;
  }
  if (l->invalid_size) {
    g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_BAD_OPTION, "Scaled dimensions are too large");
    return NULL;
  }
  return l->pixbuf ? g_object_ref(l->pixbuf) : NULL;
}

GdkPixbuf *gdk_pixbuf_new_from_stream(GInputStream *stream, GCancellable *cancel, GError **error)
{
  return gdk_pixbuf_new_from_stream_at_scale(stream, -1, -1, TRUE, cancel, error);
}

GdkPixbuf *gdk_pixbuf_new_from_resource_at_scale(const char *path, int width, int height, gboolean preserve, GError **error)
{
  g_autoptr(GInputStream) stream = g_resources_open_stream(path, G_RESOURCE_LOOKUP_FLAGS_NONE, error);
  return stream ? gdk_pixbuf_new_from_stream_at_scale(stream, width, height, preserve, NULL, error) : NULL;
}

GdkPixbuf *gdk_pixbuf_new_from_resource(const char *path, GError **error)
{
  return gdk_pixbuf_new_from_resource_at_scale(path, -1, -1, TRUE, error);
}

static void load_worker(GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  GError *error = NULL;
  LoadScale *scale = data;
  gpointer object = scale ?
                    (gpointer)gdk_pixbuf_new_from_stream_at_scale(source, scale->width, scale->height, scale->preserve, cancel, &error) :
                    gdk_pixbuf_animation_new_from_stream(source, cancel, &error);
  if (object) {
    g_task_return_pointer(task, object, g_object_unref);
  } else if (error) {
    g_task_return_error(task, error);
  } else {
    g_task_return_new_error(task, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_FAILED, "Cannot load image");
  }
}

void gdk_pixbuf_new_from_stream_at_scale_async(GInputStream *stream, gint width, gint height, gboolean preserve,
    GCancellable *cancel, GAsyncReadyCallback callback, gpointer user)
{
  g_autoptr(GTask) task = g_task_new(stream, cancel, callback, user);
  LoadScale *scale = g_new(LoadScale, 1);
  *scale = (LoadScale){.width = width, .height = height, .preserve = preserve};
  g_task_set_task_data(task, scale, g_free);
  g_task_run_in_thread(task, load_worker);
}

void gdk_pixbuf_new_from_stream_async(GInputStream *stream, GCancellable *cancel, GAsyncReadyCallback callback, gpointer user)
{
  gdk_pixbuf_new_from_stream_at_scale_async(stream, -1, -1, TRUE, cancel, callback, user);
}

GdkPixbuf *gdk_pixbuf_new_from_stream_finish(GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer(G_TASK(result), error);
}

void gdk_pixbuf_animation_new_from_stream_async(GInputStream *stream, GCancellable *cancel,
    GAsyncReadyCallback callback, gpointer user)
{
  g_autoptr(GTask) task = g_task_new(stream, cancel, callback, user);
  g_task_run_in_thread(task, load_worker);
}

GdkPixbufAnimation *gdk_pixbuf_animation_new_from_stream_finish(GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer(G_TASK(result), error);
}

typedef struct {
  GdkPixbufFormat *format;
  int width, height;
} FileInfo;

static void info_worker(GTask *task, gpointer source, gpointer data, GCancellable *cancel)
{
  (void)source;
  (void)cancel;
  FileInfo *info = g_new0(FileInfo, 1);
  info->format = gdk_pixbuf_get_file_info(data, &info->width, &info->height);
  g_task_return_pointer(task, info, g_free);
}

void gdk_pixbuf_get_file_info_async(const gchar *filename, GCancellable *cancel, GAsyncReadyCallback callback, gpointer user)
{
  g_autoptr(GTask) task = g_task_new(NULL, cancel, callback, user);
  g_task_set_task_data(task, g_strdup(filename), g_free);
  g_task_run_in_thread(task, info_worker);
}

GdkPixbufFormat *gdk_pixbuf_get_file_info_finish(GAsyncResult *result, gint *width, gint *height, GError **error)
{
  g_autofree FileInfo *info = g_task_propagate_pointer(G_TASK(result), error);
  if (!info || !info->format) {
    return NULL;
  }
  if (width) {
    *width = info->width;
  }
  if (height) {
    *height = info->height;
  }
  return info->format;
}

GdkPixbuf *gdk_pixbuf_new_from_xpm_data(const char **data)
{
  GdkPixbufFormat *format = cats_pixbuf_format_find("xpm", FALSE);
  GdkPixbufModule *module = format ? cats_pixbuf_format_module(format, NULL) : NULL;
  return module && module->load_xpm_data ? module->load_xpm_data(data) : NULL;
}

/* Pixel transforms */
static gboolean inside(const GdkPixbuf *p, int x, int y, int width, int height)
{
  return x >= 0 && y >= 0 && width >= 0 && height >= 0 &&
         x <= gdk_pixbuf_get_width(p) - width && y <= gdk_pixbuf_get_height(p) - height;
}

void gdk_pixbuf_copy_area(const GdkPixbuf *src, int x, int y, int width, int height, GdkPixbuf *dst, int dx, int dy)
{
  g_return_if_fail(inside(src, x, y, width, height) && inside(dst, dx, dy, width, height));
  if (!width || !height) {
    return;
  }
  int sc = gdk_pixbuf_get_n_channels(src), dc = gdk_pixbuf_get_n_channels(dst);
  g_return_if_fail(sc <= dc);
  int ss = gdk_pixbuf_get_rowstride(src), ds = gdk_pixbuf_get_rowstride(dst);
  guint8 *output = gdk_pixbuf_get_pixels(dst) + (gsize)dy * ds + (gsize)dx * dc;
  const guint8 *input = gdk_pixbuf_read_pixels(src) + (gsize)y * ss + (gsize)x * sc;
  if (sc == dc) {
    /* Subpixbufs can share storage with their parents. */
    gboolean reverse = (guintptr)output > (guintptr)input;
    for (int i = 0; i < height; i++) {
      int row = reverse ? height - i - 1 : i;
      memmove(output + (gsize)row * ds, input + (gsize)row * ss, (gsize)width * sc);
    }
  } else {
    for (int row = 0; row < height; row++) {
      for (int col = 0; col < width; col++) {
        guint8 *dest = output + (gsize)row * ds + (gsize)col * dc;
        memcpy(dest, input + (gsize)row * ss + (gsize)col * sc, 3);
        dest[3] = 255;
      }
    }
  }
}

GdkPixbuf *gdk_pixbuf_add_alpha(const GdkPixbuf *p, gboolean substitute, guchar r, guchar g, guchar b)
{
  gboolean alpha = gdk_pixbuf_get_has_alpha(p);
  int width = gdk_pixbuf_get_width(p), height = gdk_pixbuf_get_height(p);
  GdkPixbuf *out = alpha ? gdk_pixbuf_copy(p) : gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, width, height);
  if (!out) {
    return NULL;
  }
  if (!alpha) {
    gdk_pixbuf_copy_area(p, 0, 0, width, height, out, 0, 0);
  }
  if (substitute) {
    guint8 *pixels = gdk_pixbuf_get_pixels(out);
    int stride = gdk_pixbuf_get_rowstride(out);
    for (int y = 0; y < height; y++) {
      for (int x = 0; x < width; x++) {
        guint8 *px = pixels + (gsize)y * stride + (gsize)x * 4;
        if (px[0] == r && px[1] == g && px[2] == b) {
          px[3] = 0;
        }
      }
    }
  }
  return out;
}

GdkPixbuf *gdk_pixbuf_rotate_simple(const GdkPixbuf *p, GdkPixbufRotation rotation)
{
  g_return_val_if_fail(rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270, NULL);
  if (rotation == 0) {
    return gdk_pixbuf_copy(p);
  }
  int width = gdk_pixbuf_get_width(p), height = gdk_pixbuf_get_height(p);
  gboolean swap = rotation == 90 || rotation == 270;
  GdkPixbuf *out = gdk_pixbuf_new(GDK_COLORSPACE_RGB, gdk_pixbuf_get_has_alpha(p), 8,
                                  swap ? height : width, swap ? width : height);
  if (!out) {
    return NULL;
  }
  int ss = gdk_pixbuf_get_rowstride(p), ds = gdk_pixbuf_get_rowstride(out);
  int channels = gdk_pixbuf_get_n_channels(p);
  const guint8 *src = gdk_pixbuf_read_pixels(p);
  guint8 *dst = gdk_pixbuf_get_pixels(out);
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      int dx = rotation == 90 ? y : rotation == 180 ? width - 1 - x : height - 1 - y;
      int dy = rotation == 90 ? width - 1 - x : rotation == 180 ? height - 1 - y : x;
      memcpy(dst + (gsize)dy * ds + (gsize)dx * channels, src + (gsize)y * ss + (gsize)x * channels, channels);
    }
  }
  return out;
}

GdkPixbuf *gdk_pixbuf_flip(const GdkPixbuf *p, gboolean horizontal)
{
  int width = gdk_pixbuf_get_width(p), height = gdk_pixbuf_get_height(p);
  GdkPixbuf *out = gdk_pixbuf_new(GDK_COLORSPACE_RGB, gdk_pixbuf_get_has_alpha(p), 8, width, height);
  if (!out) {
    return NULL;
  }
  int ss = gdk_pixbuf_get_rowstride(p), ds = gdk_pixbuf_get_rowstride(out);
  int channels = gdk_pixbuf_get_n_channels(p);
  const guint8 *src = gdk_pixbuf_read_pixels(p);
  guint8 *dst = gdk_pixbuf_get_pixels(out);
  for (int y = 0; y < height; y++) {
    const guint8 *row = src + (gsize)y * ss;
    guint8 *dest = dst + (gsize)(horizontal ? y : height - 1 - y) * ds;
    if (horizontal) {
      for (int x = 0; x < width; x++) {
        memcpy(dest + (gsize)(width - 1 - x) * channels, row + (gsize)x * channels, channels);
      }
    } else {
      memcpy(dest, row, (gsize)width * channels);
    }
  }
  return out;
}

GdkPixbuf *gdk_pixbuf_apply_embedded_orientation(GdkPixbuf *p)
{
  const char *option = gdk_pixbuf_get_option(p, "orientation");
  if (!option || !option[0] || option[1] || option[0] < '2' || option[0] > '8') {
    return g_object_ref(p);
  }
  static const GdkPixbufRotation rotations[] = {0, 180, 0, 270, 270, 90, 90};
  int orientation = option[0] - '2';
  gboolean flip = orientation == 0 || orientation == 2 || orientation == 3 || orientation == 5;
  g_autoptr(GdkPixbuf) rotated = gdk_pixbuf_rotate_simple(p, rotations[orientation]);
  GdkPixbuf *out = rotated && flip ? gdk_pixbuf_flip(rotated, orientation != 2) : g_steal_pointer(&rotated);
  if (out) {
    gdk_pixbuf_copy_options(p, out);
    gdk_pixbuf_remove_option(out, "orientation");
  }
  return out;
}

void gdk_pixbuf_saturate_and_pixelate(const GdkPixbuf *src, GdkPixbuf *dst, gfloat saturation, gboolean pixelate)
{
  int width = gdk_pixbuf_get_width(src), height = gdk_pixbuf_get_height(src);
  int channels = gdk_pixbuf_get_n_channels(src);
  g_return_if_fail(isfinite(saturation) && width == gdk_pixbuf_get_width(dst) &&
                   height == gdk_pixbuf_get_height(dst) && channels == gdk_pixbuf_get_n_channels(dst));
  int ss = gdk_pixbuf_get_rowstride(src), ds = gdk_pixbuf_get_rowstride(dst);
  guint8 *output = gdk_pixbuf_get_pixels(dst);
  const guint8 *input = gdk_pixbuf_read_pixels(src);
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      const guint8 *p = input + (gsize)y * ss + (gsize)x * channels;
      guint8 *q = output + (gsize)y * ds + (gsize)x * channels;
      double intensity = 0.30 * p[0] + 0.59 * p[1] + 0.11 * p[2];
      for (int c = 0; c < 3; c++) {
        double value = CLAMP(intensity + saturation * (p[c] - intensity), 0, 255);
        q[c] = pixelate ? ((x ^ y) & 1 ? value / 2 : 127 + value / 2) : value;
      }
      if (channels == 4) {
        q[3] = p[3];
      }
    }
  }
}

typedef struct {
  const guint8 *pixels;
  int width, height, stride, channels;
} Raster;

typedef enum { FILTER_POINT, FILTER_LINEAR, FILTER_BOX, FILTER_HYPER } AxisFilter;

typedef struct {
  AxisFilter filter;
  double coordinate, scale;
  int first, last, edge;
} Axis;

static int clamp_index(double value, int last)
{
  return value <= 0 ? 0 : value >= last ? last : (int)value;
}

static Axis axis_filter(int pixel, double offset, double scale, int size, GdkInterpType interp)
{
  Axis axis = {.coordinate = pixel - floor(offset + 0.5), .scale = scale, .edge = size - 1};
  double step = floor(65536.0 / scale) / 65536.0;
  if (size == 1 || interp == GDK_INTERP_NEAREST) {
    double point = isfinite(step) ? (axis.coordinate + 0.5) * step : (axis.coordinate + 0.5) / scale;
    axis.first = axis.last = clamp_index(point, axis.edge);
    return axis;
  }
  double left = axis.coordinate / scale, right = (axis.coordinate + 1) / scale;
  /* Pixops samples a table with sixteen fractional positions per pixel. */
  double position = isfinite(step) && fabs(left) <= G_MAXINT ? axis.coordinate * step : left;
  gboolean hyper = interp == GDK_INTERP_HYPER && scale > 1e-6;
  if (hyper || interp == GDK_INTERP_TILES || scale < 1) {
    axis.filter = hyper ? FILTER_HYPER : FILTER_BOX;
    if (isfinite(position) && fabs(position) <= G_MAXINT) {
      left = floor(position * 16) / 16;
      right = left + 1 / scale;
      axis.coordinate = left * scale;
    }
    axis.first = clamp_index(floor(left - (hyper ? 1.5 : 0)), axis.edge);
    axis.last = clamp_index(hyper ? floor(right + 0.5) : ceil(right) - 1, axis.edge);
  } else {
    axis.filter = FILTER_LINEAR;
    double center = position + 0.5 / scale - 0.5;
    axis.coordinate = floor(center * 16) / 16;
    axis.first = clamp_index(floor(axis.coordinate), axis.edge);
    axis.last = clamp_index(ceil(axis.coordinate), axis.edge);
  }
  /* Constant extrapolation outside the image collapses to the edge pixel. */
  if (axis.first >= axis.last) {
    axis.last = axis.first;
    axis.filter = FILTER_POINT;
  }
  return axis;
}

static double tent_integral(double x)
{
  if (x <= -1)
    return 0;
  if (x >= 1)
    return 1;
  if (x <= 0)
    return (x + 1) * (x + 1) / 2;
  return 1 - (1 - x) * (1 - x) / 2;
}

/* The edge sample extends as a constant past the end of the image. */
static double edge_integral(double x)
{
  if (x <= 0)
    return x;
  return x < 1 ? x * (1 - x / 2) : 0.5;
}

static double axis_weight(const Axis *axis, int index)
{
  switch (axis->filter) {
  case FILTER_POINT:
    return 1;
  case FILTER_LINEAR:
    return fmax(0, 1 - fabs(axis->coordinate - index));
  case FILTER_BOX: {
    double lo = index ? CLAMP(index * axis->scale - axis->coordinate, 0, 1) : 0;
    double hi = index < axis->edge ? CLAMP((index + 1) * axis->scale - axis->coordinate, 0, 1) : 1;
    return hi - lo;
  }
  case FILTER_HYPER: {
    double lo = axis->coordinate / axis->scale - 0.5 - index;
    double hi = (axis->coordinate + 1) / axis->scale - 0.5 - index;
    if (!index)
      return (edge_integral(hi) - edge_integral(lo)) * axis->scale;
    if (index == axis->edge)
      return (edge_integral(-lo) - edge_integral(-hi)) * axis->scale;
    return (tent_integral(hi) - tent_integral(lo)) * axis->scale;
  }
  }
  return 0;
}

static const guint8 *raster_pixel(const Raster *src, int x, int y)
{
  return src->pixels + (gsize)y * src->stride + (gsize)x * src->channels;
}

/* Reuse horizontal weights across rows for common downscales. Longer
   filters and allocation failures use the general sampler below. */
enum { MAX_FILTER_TAPS = 48 };

static void sample_weighted(const Raster *src, const Axis *x, const Axis *y,
                            const double *wx, const double *wy,
                            double rgba[4])
{
  double r = 0, g = 0, b = 0, a = 0;
  for (int j = y->first; j <= y->last; j++) {
    const guint8 *p = raster_pixel(src, x->first, j);
    double vertical = wy[j - y->first];
    for (int i = 0; i <= x->last - x->first; i++, p += src->channels) {
      double alpha = (src->channels == 4 ? p[3] / 255.0 : 1) * vertical * wx[i];
      r += p[0] * alpha;
      g += p[1] * alpha;
      b += p[2] * alpha;
      a += alpha;
    }
  }
  rgba[0] = r;
  rgba[1] = g;
  rgba[2] = b;
  rgba[3] = a;
}

static void sample(const Raster *src, const Axis *x, const Axis *y, double rgba[4])
{
  for (int j = y->first; j <= y->last; j++) {
    double wy = axis_weight(y, j);
    for (int i = x->first; i <= x->last; i++) {
      const guint8 *p = raster_pixel(src, i, j);
      double alpha = (src->channels == 4 ? p[3] / 255.0 : 1) * wy * axis_weight(x, i);
      for (int c = 0; c < 3; c++)
        rgba[c] += p[c] * alpha;
      rgba[3] += alpha;
    }
  }
}

typedef struct {
  int size, x, y;
  guint32 colors[2];
} Checker;

static void transform(const GdkPixbuf *src, GdkPixbuf *dst, int x, int y, int width, int height,
                      double ox, double oy, double sx, double sy, GdkInterpType interp,
                      int opacity, gboolean blend, const Checker *checker)
{
  g_return_if_fail(inside(dst, x, y, width, height) && isfinite(ox) && isfinite(oy) &&
                   isfinite(sx) && isfinite(sy) && sx > 0 && sy > 0 && opacity >= 0 && opacity <= 255 &&
                   interp >= GDK_INTERP_NEAREST && interp <= GDK_INTERP_HYPER);
  g_autoptr(GdkPixbuf) copy = NULL;
  guint8 *dst_pixels = gdk_pixbuf_get_pixels(dst);
  const guint8 *src_pixels = gdk_pixbuf_read_pixels(src);
  guintptr a = (guintptr)src_pixels, b = (guintptr)dst_pixels;
  if (a <= b ? b - a < gdk_pixbuf_get_byte_length(src) : a - b < gdk_pixbuf_get_byte_length(dst)) {
    copy = gdk_pixbuf_copy(src);
    if (!copy) {
      return;
    }
    src = copy;
    src_pixels = gdk_pixbuf_read_pixels(src);
  }
  Raster raster = {src_pixels, gdk_pixbuf_get_width(src), gdk_pixbuf_get_height(src),
                   gdk_pixbuf_get_rowstride(src), gdk_pixbuf_get_n_channels(src)
                  };
  int stride = gdk_pixbuf_get_rowstride(dst), channels = gdk_pixbuf_get_n_channels(dst);
  g_autofree Axis *horizontal_filters = g_try_new(Axis, width);
  if (horizontal_filters) {
    for (int i = 0; i < width; i++)
      horizontal_filters[i] = axis_filter(x + i, ox, sx, raster.width, interp);
  }
  g_autofree double *weights = NULL;
  int taps = 0;
  if (horizontal_filters && height > 1 && sx < 1 && interp != GDK_INTERP_NEAREST) {
    /* A thumbnail can cover dozens of source pixels per destination pixel.
       Pack the table to the actual filter width for smaller reductions. */
    for (int i = 0; i < width; i++) {
      const Axis *axis = &horizontal_filters[i];
      taps = MAX(taps, axis->last - axis->first + 1);
    }
    if (taps > 0 && taps <= MAX_FILTER_TAPS)
      weights = g_try_malloc_n(width, taps * sizeof(double));
    for (int i = 0; weights && i < width; i++) {
      const Axis *axis = &horizontal_filters[i];
      for (int k = axis->first; k <= axis->last; k++)
        weights[(gsize)i * taps + (k - axis->first)] = axis_weight(axis, k);
    }
  }
  for (int j = y; j < y + height; j++) {
    Axis vertical = axis_filter(j, oy, sy, raster.height, interp);
    double wy[MAX_FILTER_TAPS];
    gboolean cached = weights && vertical.last - vertical.first < MAX_FILTER_TAPS;
    if (cached)
      for (int k = vertical.first; k <= vertical.last; k++)
        wy[k - vertical.first] = axis_weight(&vertical, k);
    for (int i = x; i < x + width; i++) {
      guint8 *p = dst_pixels + (gsize)j * stride + (gsize)i * channels;
      Axis horizontal = horizontal_filters ? horizontal_filters[i - x] :
                                              axis_filter(i, ox, sx, raster.width, interp);
      if (!blend && interp == GDK_INTERP_NEAREST) {
        const guint8 *source = raster_pixel(&raster, horizontal.first, vertical.first);
        memcpy(p, source, 3);
        if (channels == 4)
          p[3] = raster.channels == 4 ? source[3] : 255;
        continue;
      }
      double rgba[4] = {0};
      if (cached)
        sample_weighted(&raster, &horizontal, &vertical, weights + (gsize)(i - x) * taps, wy, rgba);
      else
        sample(&raster, &horizontal, &vertical, rgba);
      double coverage = opacity / 255.0;
      double alpha = rgba[3] * coverage;
      double under = blend ? (1 - alpha) * (channels == 4 && !checker ? p[3] / 255.0 : 1) : 0;
      guint32 color = 0;
      if (checker) {
        gint64 col = (gint64)floor(((double)i + checker->x) / checker->size);
        gint64 row = (gint64)floor(((double)j + checker->y) / checker->size);
        color = checker->colors[(col ^ row) & 1];
      }
      for (int c = 0; c < 3; c++) {
        guint8 background = checker ? (guint8)(color >> (16 - c * 8)) : under > 0 ? p[c] : 0;
        p[c] = alpha + under > 0 ? (guint8)CLAMP(round((rgba[c] * coverage + background * under) / (alpha + under)), 0, 255) : 0;
      }
      if (channels == 4) {
        p[3] = (guint8)CLAMP(floor((alpha + under) * 255 + 1e-9), 0, 255);
      }
    }
  }
}

void gdk_pixbuf_scale(const GdkPixbuf *src, GdkPixbuf *dst, int x, int y, int width, int height,
                      double ox, double oy, double sx, double sy, GdkInterpType interp)
{
  transform(src, dst, x, y, width, height, ox, oy, sx, sy, interp, 255, FALSE, NULL);
}

void gdk_pixbuf_composite(const GdkPixbuf *src, GdkPixbuf *dst, int x, int y, int width, int height,
                          double ox, double oy, double sx, double sy, GdkInterpType interp, int opacity)
{
  transform(src, dst, x, y, width, height, ox, oy, sx, sy, interp, opacity, TRUE, NULL);
}

void gdk_pixbuf_composite_color(const GdkPixbuf *src, GdkPixbuf *dst, int x, int y, int width, int height,
                                double ox, double oy, double sx, double sy, GdkInterpType interp,
                                int opacity, int check_x, int check_y, int check_size, guint32 c1, guint32 c2)
{
  g_return_if_fail(check_size > 0);
  Checker checker = {check_size, check_x, check_y, {c1, c2}};
  transform(src, dst, x, y, width, height, ox, oy, sx, sy, interp, opacity, TRUE, &checker);
}

GdkPixbuf *gdk_pixbuf_composite_color_simple(const GdkPixbuf *src, int width, int height, GdkInterpType interp,
    int opacity, int checker, guint32 c1, guint32 c2)
{
  GdkPixbuf *dst = gdk_pixbuf_new(GDK_COLORSPACE_RGB, gdk_pixbuf_get_has_alpha(src), 8, width, height);
  if (dst) {
    gdk_pixbuf_composite_color(src, dst, 0, 0, width, height, 0, 0, (double)width / gdk_pixbuf_get_width(src),
                               (double)height / gdk_pixbuf_get_height(src), interp, opacity, 0, 0, checker, c1, c2);
  }
  return dst;
}

/* Serialized pixel data */
static gboolean layout(const GdkPixdata *p, guint *channels, gsize *size)
{
  guint32 type = p->pixdata_type & GDK_PIXDATA_COLOR_TYPE_MASK;
  guint32 encoding = p->pixdata_type & GDK_PIXDATA_ENCODING_MASK;
  *channels = type == GDK_PIXDATA_COLOR_TYPE_RGBA ? 4 : 3;
  if (p->magic != GDK_PIXBUF_MAGIC_NUMBER ||
      (type != GDK_PIXDATA_COLOR_TYPE_RGB && type != GDK_PIXDATA_COLOR_TYPE_RGBA) ||
      (p->pixdata_type & GDK_PIXDATA_SAMPLE_WIDTH_MASK) != GDK_PIXDATA_SAMPLE_WIDTH_8 ||
      (encoding != GDK_PIXDATA_ENCODING_RAW && encoding != GDK_PIXDATA_ENCODING_RLE) ||
      !p->width || !p->height || p->width > G_MAXINT / *channels || p->height > G_MAXINT ||
      p->rowstride > G_MAXINT || p->rowstride < p->width * *channels ||
      p->height > G_MAXSIZE / p->rowstride) {
    return FALSE;
  }
  *size = (gsize)(p->height - 1) * p->rowstride + (gsize)p->width * *channels;
  return TRUE;
}

static void corrupt(GError **error)
{
  g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_CORRUPT_IMAGE, "Invalid serialized pixel data");
}

static guint32 read_u32(const guint8 *data)
{
  guint32 value;
  memcpy(&value, data, sizeof(value));
  return GUINT32_FROM_BE(value);
}

gboolean gdk_pixdata_deserialize(GdkPixdata *p, guint length, const guint8 *data, GError **error)
{
  if (length < GDK_PIXDATA_HEADER_LENGTH) {
    corrupt(error);
    return FALSE;
  }
  GdkPixdata image = {read_u32(data), (gint32)read_u32(data + 4), read_u32(data + 8), read_u32(data + 12),
                      read_u32(data + 16), read_u32(data + 20), (guint8 *)data + GDK_PIXDATA_HEADER_LENGTH
                     };
  guint channels;
  gsize size;
  if (image.length < GDK_PIXDATA_HEADER_LENGTH || (guint)image.length > length ||
      !layout(&image, &channels, &size) ||
      ((image.pixdata_type & GDK_PIXDATA_ENCODING_MASK) == GDK_PIXDATA_ENCODING_RAW &&
       size > (gsize)(image.length - GDK_PIXDATA_HEADER_LENGTH))) {
    corrupt(error);
    return FALSE;
  }
  *p = image;
  return TRUE;
}

guint8 *gdk_pixdata_serialize(const GdkPixdata *p, guint *length)
{
  guint channels;
  gsize size;
  if (!layout(p, &channels, &size) || p->length < GDK_PIXDATA_HEADER_LENGTH || !p->pixel_data) {
    return NULL;
  }
  guint8 *data = g_malloc(p->length);
  guint32 header[] = {GUINT32_TO_BE(p->magic), GUINT32_TO_BE((guint32)p->length),
                      GUINT32_TO_BE(p->pixdata_type), GUINT32_TO_BE(p->rowstride),
                      GUINT32_TO_BE(p->width), GUINT32_TO_BE(p->height)
                     };
  memcpy(data, header, sizeof(header));
  memcpy(data + sizeof(header), p->pixel_data, p->length - sizeof(header));
  if (length) {
    *length = p->length;
  }
  return data;
}

static void pixdata_source_literal(GString *source, const guint8 *data, gsize size, const char *next_line)
{
  g_string_append_c(source, '"');
  for (gsize i = 0; i < size; ++i) {
    if (i && i % 20 == 0) {
      g_string_append(source, next_line);
    }
    g_string_append_printf(source, "\\%03o", (unsigned)data[i]);
  }
  g_string_append_c(source, '"');
}

GString *gdk_pixdata_to_csource(GdkPixdata *p, const gchar *name, GdkPixdataDumpType flags)
{
  guint channels;
  gsize raw_size;
  unsigned mode = flags & 0xff;
  if (!p || !name || !*name || !p->pixel_data || !layout(p, &channels, &raw_size) || mode > GDK_PIXDATA_DUMP_MACROS) {
    return NULL;
  }
  for (const char *c = name; *c; ++c) {
    if (*c != '_' && !g_ascii_isalpha(*c) && (c == name || !g_ascii_isdigit(*c))) {
      return NULL;
    }
  }

  gboolean rle = (p->pixdata_type & GDK_PIXDATA_ENCODING_MASK) == GDK_PIXDATA_ENCODING_RLE;
  if ((p->length > 0 && p->length < GDK_PIXDATA_HEADER_LENGTH) ||
      (rle && p->length <= GDK_PIXDATA_HEADER_LENGTH)) {
    return NULL;
  }
  gsize size = p->length > 0 ? (gsize)p->length - GDK_PIXDATA_HEADER_LENGTH : raw_size;
  if ((!rle && size < raw_size) || size > G_MAXINT - GDK_PIXDATA_HEADER_LENGTH) {
    return NULL;
  }
  const char *scope = flags & GDK_PIXDATA_DUMP_STATIC ? "static " : "";
  const char *qualifier = flags & GDK_PIXDATA_DUMP_CONST ? "const " : "";
  const char *byte = flags & GDK_PIXDATA_DUMP_CTYPES ? "unsigned char" : "guint8";
  gchar *macro = g_ascii_strup(name, -1);
  GString *source = g_string_new("/* GdkPixbuf C source image */\n\n");

  if (mode == GDK_PIXDATA_DUMP_PIXDATA_STREAM) {
    GdkPixdata serial = *p;
    serial.length = size + GDK_PIXDATA_HEADER_LENGTH;
    guint length;
    guint8 *stream = gdk_pixdata_serialize(&serial, &length);
    g_string_append_printf(source, "#if defined(__GNUC__)\n"
                           "%s%s%s %s[] __attribute__((aligned(4))) =\n#else\n"
                           "%s%s%s %s[] =\n#endif\n  ", scope, qualifier, byte, name,
                           scope, qualifier, byte, name);
    pixdata_source_literal(source, stream, length, "\"\n  \"");
    g_free(stream);
    g_string_append(source, ";\n");
  } else if (mode == GDK_PIXDATA_DUMP_PIXDATA_STRUCT) {
    g_string_append_printf(source, "%s%sGdkPixdata %s = {\n  0x%x, %d, 0x%x, %u, %u, %u, (guint8 *)\n  ",
                           scope, qualifier, name, p->magic, (int)(size + GDK_PIXDATA_HEADER_LENGTH),
                           p->pixdata_type, p->rowstride, p->width, p->height);
    pixdata_source_literal(source, p->pixel_data, size, "\"\n  \"");
    g_string_append(source, "\n};\n");
  } else {
    g_string_append_printf(source, "#define %s_ROWSTRIDE (%u)\n#define %s_WIDTH (%u)\n"
                           "#define %s_HEIGHT (%u)\n#define %s_BYTES_PER_PIXEL (%u)\n"
                           "#define %s_%sPIXEL_DATA ((%s%s *) \\\n  ",
                           macro, p->rowstride, macro, p->width, macro, p->height, macro, channels,
                           macro, rle ? "RLE_" : "", qualifier, byte);
    pixdata_source_literal(source, p->pixel_data, size, "\" \\\n  \"");
    g_string_append(source, ")\n");
  }
  if (rle && (flags & GDK_PIXDATA_DUMP_RLE_DECODER)) {
    g_string_append_printf(source, "\n#define %s_RUN_LENGTH_DECODE(dst, src, size, bpp) do { \\\n"
                           "  unsigned char *gdk_out = (unsigned char *)(dst); \\\n"
                           "  const unsigned char *gdk_in = (const unsigned char *)(src); \\\n"
                           "  unsigned gdk_bpp = (bpp), gdk_remaining = (size); \\\n"
                           "  while (gdk_remaining) { \\\n"
                           "    unsigned gdk_run = *gdk_in++, gdk_count = gdk_run & 127; \\\n"
                           "    if (!gdk_count || gdk_count > gdk_remaining) break; \\\n"
                           "    gdk_remaining -= gdk_count; \\\n"
                           "    while (gdk_count--) { \\\n"
                           "      for (unsigned gdk_i = 0; gdk_i < gdk_bpp; ++gdk_i) *gdk_out++ = gdk_in[gdk_i]; \\\n"
                           "      if (!(gdk_run & 128)) gdk_in += gdk_bpp; \\\n"
                           "    } \\\n"
                           "    if (gdk_run & 128) gdk_in += gdk_bpp; \\\n"
                           "  } \\\n"
                           "} while (0)\n", macro);
  }
  g_free(macro);
  return source;
}

gpointer gdk_pixdata_from_pixbuf(GdkPixdata *p, const GdkPixbuf *pixbuf, gboolean rle)
{
  guint channels = gdk_pixbuf_get_n_channels(pixbuf);
  guint width = gdk_pixbuf_get_width(pixbuf), height = gdk_pixbuf_get_height(pixbuf);
  guint stride = gdk_pixbuf_get_rowstride(pixbuf);
  const guint8 *src = gdk_pixbuf_read_pixels(pixbuf);
  gsize size = gdk_pixbuf_get_byte_length(pixbuf);
  if (size > G_MAXINT32 - GDK_PIXDATA_HEADER_LENGTH) {
    return NULL;
  }
  *p = (GdkPixdata) {
    GDK_PIXBUF_MAGIC_NUMBER, size + GDK_PIXDATA_HEADER_LENGTH,
                             GDK_PIXDATA_SAMPLE_WIDTH_8 | GDK_PIXDATA_ENCODING_RAW |
                             (channels == 4 ? GDK_PIXDATA_COLOR_TYPE_RGBA : GDK_PIXDATA_COLOR_TYPE_RGB),
                             stride, width, height, (guint8 *)src
  };
  if (!rle && stride != width * channels) {
    /* the stored image has no row padding */
    gsize packed_size = (gsize)width * channels * height;
    guint8 *copy = g_malloc(packed_size ? packed_size : 1);
    for (guint y = 0; y < height; y++)
      memcpy(copy + (gsize)y * width * channels, src + (gsize)y * stride, (gsize)width * channels);
    p->length = packed_size + GDK_PIXDATA_HEADER_LENGTH;
    p->rowstride = width * channels;
    p->pixel_data = copy;
    return copy;
  }
  if (!rle || size > (G_MAXINT32 - GDK_PIXDATA_HEADER_LENGTH) / 2) {
    return NULL;
  }
  /* Runs are counted over the whole image as one pixel sequence, as the GdkPixbuf encoder does. */
  GByteArray *encoded = g_byte_array_new();
  const gsize total = (gsize)width * height;
  guint8 *packed = NULL;
  const guint8 *flat = src;
  if (stride != width * channels) {
    packed = g_malloc(total * channels + 1);
    for (guint y = 0; y < height; y++)
      memcpy(packed + (gsize)y * width * channels, src + (gsize)y * stride, (gsize)width * channels);
    flat = packed;
  }
  for (gsize x = 0; x < total;) {
    guint count = 1;
    const guint8 *first = flat + x * channels;
    while (count < 127 && x + count < total && !memcmp(first, first + (gsize)count * channels, channels)) {
      count++;
    }
    if (count > 1) {
      guint8 control = count | 128;
      g_byte_array_append(encoded, &control, 1);
      g_byte_array_append(encoded, first, channels);
    } else {
      while (count < 127 && x + count < total) {
        const guint8 *next = first + (gsize)count * channels;
        if (x + count + 1 < total && !memcmp(next, next + channels, channels)) {
          break;
        }
        count++;
      }
      guint8 control = count;
      g_byte_array_append(encoded, &control, 1);
      g_byte_array_append(encoded, first, (gsize)count * channels);
    }
    x += count;
  }
  g_free(packed);
  p->length = encoded->len + GDK_PIXDATA_HEADER_LENGTH;
  p->pixdata_type = (p->pixdata_type & ~GDK_PIXDATA_ENCODING_MASK) | GDK_PIXDATA_ENCODING_RLE;
  p->rowstride = width * channels;
  p->pixel_data = g_byte_array_free(encoded, FALSE);
  return p->pixel_data;
}

static void pixdata_free(guchar *pixels, gpointer unused)
{
  (void)unused;
  g_free(pixels);
}

GdkPixbuf *gdk_pixbuf_from_pixdata(const GdkPixdata *p, gboolean copy, GError **error)
{
  guint channels;
  gsize size;
  if (!layout(p, &channels, &size) || !p->pixel_data) {
    corrupt(error);
    return NULL;
  }
  gboolean rle = (p->pixdata_type & GDK_PIXDATA_ENCODING_MASK) == GDK_PIXDATA_ENCODING_RLE;
  gsize available = p->length <= 0 ? G_MAXSIZE :
                    (p->length >= GDK_PIXDATA_HEADER_LENGTH ? (gsize)p->length - GDK_PIXDATA_HEADER_LENGTH : 0);
  if ((!rle && available < size) ||
      (rle && (p->rowstride % channels || (available != G_MAXSIZE && size / (127 * channels) > available)))) {
    corrupt(error);
    return NULL;
  }
  guint8 *pixels = p->pixel_data;
  if (rle || copy) {
    pixels = g_try_malloc(size);
    if (!pixels) {
      g_set_error_literal(error, GDK_PIXBUF_ERROR, GDK_PIXBUF_ERROR_INSUFFICIENT_MEMORY, "Cannot allocate pixel data");
      return NULL;
    }
  }
  if (rle) {
    gsize in = 0, out = 0;
    while (out < size && in < available) {
      guint control = p->pixel_data[in++];
      guint count = control & 127;
      guint output = count * channels, input = control & 128 ? channels : output;
      if (!count || output > size - out || input > available - in) {
        break;
      }
      if (control & 128) {
        for (guint i = 0; i < count; i++) {
          memcpy(pixels + out + i * channels, p->pixel_data + in, channels);
        }
      } else {
        memcpy(pixels + out, p->pixel_data + in, output);
      }
      out += output;
      in += input;
    }
    if (out != size) {
      g_free(pixels);
      corrupt(error);
      return NULL;
    }
  } else if (copy) {
    memcpy(pixels, p->pixel_data, size);
  }
  GdkPixbuf *result = gdk_pixbuf_new_from_data(pixels, GDK_COLORSPACE_RGB, channels == 4, 8,
                      p->width, p->height, p->rowstride, rle || copy ? pixdata_free : NULL, NULL);
  if (!result) {
    if (rle || copy) {
      g_free(pixels);
    }
    corrupt(error);
  }
  return result;
}

GdkPixbuf *gdk_pixbuf_new_from_inline(gint length, const guint8 *data, gboolean copy, GError **error)
{
  if (length == -1) {
    length = (gint32)read_u32(data + 4);
  }
  GdkPixdata p;
  if (length < GDK_PIXDATA_HEADER_LENGTH) {
    corrupt(error);
    return NULL;
  }
  return gdk_pixdata_deserialize(&p, length, data, error) ? gdk_pixbuf_from_pixdata(&p, copy, error) : NULL;
}
