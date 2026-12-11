/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_SVG_H
#define CATS_SVG_H

/* Single-header SVG/SVGZ loader for C99. Compile and link with
 * pkg-config --cflags --libs gio-2.0 cairo libxml-2.0 and -lm.
 * Opening parses the document. Use cats_svg_size() to query its intrinsic
 * dimensions and cats_svg_render() to draw into a new tightly packed RGBA8
 * buffer (straight alpha, free with g_free). Release documents with
 * cats_svg_free(). Only local fragment references are followed. */
#include <cairo.h>
#include <gio/gio.h>
#include <libxml/parser.h>
#include <math.h>
#include <string.h>

typedef enum {
  CATS_SVG_ERROR_DATA,
  CATS_SVG_ERROR_LIMIT
} CatsSvgError;

#define CATS_SVG_ERROR (g_quark_from_static_string("cats-svg-error"))

typedef struct {
  xmlDocPtr doc;
  double width, height;
} CatsSvg;

static inline gboolean cats_svg_detect(const guint8 *data, gsize size);
static inline CatsSvg *cats_svg_open(const guint8 *data, gsize size, GError **error);
static inline void cats_svg_size(const CatsSvg *svg, double *width, double *height);
static inline guint8 *cats_svg_render(const CatsSvg *svg, int width, int height, GError **error);
static inline void cats_svg_free(CatsSvg *svg);

#define CATS_SVG__NAMESPACE "http://www.w3.org/2000/svg"
#define CATS_SVG__XLINK_NAMESPACE "http://www.w3.org/1999/xlink"
enum { CATS_SVG__MAX_DOCUMENT = 16 * 1024 * 1024, CATS_SVG__MAX_NODES = 65536, CATS_SVG__MAX_DEPTH = 64,
       CATS_SVG__MAX_SEGMENTS = 524288 };
static const double cats_svg__max_value = 1e9;

static void cats_svg__skip_separator(const char **cursor)
{
  while (g_ascii_isspace(**cursor)) (*cursor)++;
  if (**cursor == ',') {
    (*cursor)++;
    while (g_ascii_isspace(**cursor)) (*cursor)++;
  }
}

static gboolean cats_svg__number(const char **cursor, double *number)
{
  cats_svg__skip_separator(cursor);
  if (!g_ascii_isdigit(**cursor) && **cursor != '+' && **cursor != '-' && **cursor != '.') return FALSE;
  char *end;
  double v = g_ascii_strtod(*cursor, &end);
  if (end == *cursor || !isfinite(v) || fabs(v) > cats_svg__max_value) return FALSE;
  *cursor = end;
  *number = v;
  return TRUE;
}

static gboolean cats_svg__numbers(const char **cursor, double *values, guint n)
{
  for (guint i = 0; i < n; i++) {
    if (!cats_svg__number(cursor, &values[i])) return FALSE;
  }
  return TRUE;
}

typedef struct {
  double x, y, incoming, outgoing;
  gboolean start, closed;
} CatsSvgVertex;

static double cats_svg__direction(double dx, double dy)
{
  return dx || dy ? atan2(dy, dx) : NAN;
}

static void cats_svg__vertex_move(GArray *vertices, double x, double y)
{
  if (!vertices) return;
  CatsSvgVertex vertex = {x, y, NAN, NAN, TRUE, FALSE};
  g_array_append_val(vertices, vertex);
}

static void cats_svg__vertex_end(GArray *vertices, double x, double y, double in, double out,
                                gboolean closed)
{
  if (!vertices || !vertices->len) return;
  g_array_index(vertices, CatsSvgVertex, vertices->len - 1).outgoing = out;
  CatsSvgVertex vertex = {x, y, in, NAN, FALSE, closed};
  g_array_append_val(vertices, vertex);
}

static void cats_svg__vertex_line(GArray *vertices, double x, double y, gboolean closed)
{
  if (!vertices || !vertices->len) return;
  const CatsSvgVertex *last = &g_array_index(vertices, CatsSvgVertex, vertices->len - 1);
  double angle = cats_svg__direction(x - last->x, y - last->y);
  cats_svg__vertex_end(vertices, x, y, angle, angle, closed);
}

static void cats_svg__curve(cairo_t *cr, GArray *vertices, double x, double y,
                           double p, double q, double r, double s, double ex, double ey)
{
  cairo_curve_to(cr, p, q, r, s, ex, ey);
  if (!vertices) return;
  double out = cats_svg__direction(p - x, q - y);
  if (isnan(out)) out = cats_svg__direction(r - x, s - y);
  if (isnan(out)) out = cats_svg__direction(ex - x, ey - y);
  double in = cats_svg__direction(ex - r, ey - s);
  if (isnan(in)) in = cats_svg__direction(ex - p, ey - q);
  if (isnan(in)) in = cats_svg__direction(ex - x, ey - y);
  cats_svg__vertex_end(vertices, ex, ey, in, out, FALSE);
}

/* Convert SVG's endpoint arc parameters to the ellipse's center and angles. */
static void cats_svg__arc(cairo_t *cr, GArray *vertices, double x, double y, double rx, double ry, double degrees,
                    gboolean large, gboolean sweep, double ex, double ey)
{
  if (x == ex && y == ey) {
    cats_svg__vertex_line(vertices, ex, ey, FALSE);
    return;
  }
  rx = fabs(rx);
  ry = fabs(ry);
  if (rx < 1e-9 || ry < 1e-9) {
    cairo_line_to(cr, ex, ey);
    cats_svg__vertex_line(vertices, ex, ey, FALSE);
    return;
  }
  double angle = fmod(degrees, 360.0) * (G_PI / 180.0);
  double ca = cos(angle), sa = sin(angle);
  double dx = (x - ex) * 0.5, dy = (y - ey) * 0.5;
  double xp = ca * dx + sa * dy, yp = ca * dy - sa * dx;
  double ux = xp / rx, uy = yp / ry, distance = hypot(ux, uy);
  if (distance > 1.0) {
    rx *= distance;
    ry *= distance;
    ux /= distance;
    uy /= distance;
    distance = 1.0;
  }
  if (distance <= 1e-15 || rx > cats_svg__max_value || ry > cats_svg__max_value) {
    cairo_line_to(cr, ex, ey);
    cats_svg__vertex_line(vertices, ex, ey, FALSE);
    return;
  }
  double sign = large == sweep ? -1 : 1;
  double factor = sign * sqrt(MAX(0.0, 1.0 - distance * distance)) / distance;
  double cxp = rx * factor * uy, cyp = -ry * factor * ux;
  double cx = (x + ex) * 0.5 + ca * cxp - sa * cyp;
  double cy = (y + ey) * 0.5 + sa * cxp + ca * cyp;
  double begin = atan2((yp - cyp) / ry, (xp - cxp) / rx);
  double end = atan2((-yp - cyp) / ry, (-xp - cxp) / rx);
  cairo_save(cr);
  cairo_translate(cr, cx, cy);
  cairo_rotate(cr, angle);
  cairo_scale(cr, rx, ry);
  if (sweep) cairo_arc(cr, 0, 0, 1, begin, end);
  else cairo_arc_negative(cr, 0, 0, 1, begin, end);
  cairo_restore(cr);
  if (vertices) {
    double direction = sweep ? 1 : -1;
    double out = angle + atan2(direction * ry * cos(begin), -direction * rx * sin(begin));
    double in = angle + atan2(direction * ry * cos(end), -direction * rx * sin(end));
    cats_svg__vertex_end(vertices, ex, ey, in, out, FALSE);
  }
}

static gboolean cats_svg__arc_flag(const char **p, double *out)
{
  cats_svg__skip_separator(p);
  if (**p != '0' && **p != '1') return FALSE;
  *out = *(*p)++ - '0';
  return TRUE;
}

static gboolean cats_svg__path(cairo_t *cr, const char *p, guint *segments, GArray *vertices)
{
  char command = 0, previous = 0;
  double x = 0, y = 0, sx = 0, sy = 0, cx = 0, cy = 0;
  if (!p) return TRUE;
  for (;;) {
    cats_svg__skip_separator(&p);
    if (!*p) return TRUE;
    if (g_ascii_isalpha(*p)) command = *p++;
    char op = g_ascii_toupper(command);
    if (!command || (!previous && op != 'M') || !*segments) return FALSE;
    (*segments)--;
    gboolean rel = g_ascii_islower(command);
    double dx = rel ? x : 0, dy = rel ? y : 0;
    double a[7];
    if (previous == 'Z' && op != 'M' && op != 'Z') cats_svg__vertex_move(vertices, x, y);
    switch (op) {
    case 'M':
    case 'L':
    case 'T': {
      if (!cats_svg__numbers(&p, a, 2)) return FALSE;
      double old_x = x, old_y = y;
      x = a[0] + dx;
      y = a[1] + dy;
      if (op == 'M') {
        sx = x;
        sy = y;
        cairo_move_to(cr, x, y);
        cats_svg__vertex_move(vertices, x, y);
        command = rel ? 'l' : 'L';
      } else if (op == 'L') {
        cairo_line_to(cr, x, y);
        cats_svg__vertex_line(vertices, x, y, FALSE);
      } else {
        cx = previous == 'Q' || previous == 'T' ? 2 * old_x - cx : old_x;
        cy = previous == 'Q' || previous == 'T' ? 2 * old_y - cy : old_y;
        cats_svg__curve(cr, vertices, old_x, old_y, (old_x + 2 * cx) / 3, (old_y + 2 * cy) / 3,
                       (x + 2 * cx) / 3, (y + 2 * cy) / 3, x, y);
      }
      break;
    }
    case 'H':
    case 'V':
      if (!cats_svg__number(&p, a)) return FALSE;
      if (op == 'H') x = a[0] + dx;
      else y = a[0] + dy;
      cairo_line_to(cr, x, y);
      cats_svg__vertex_line(vertices, x, y, FALSE);
      break;
    case 'C': {
      double old_x = x, old_y = y;
      if (!cats_svg__numbers(&p, a, 6)) return FALSE;
      cx = dx + a[2];
      cy = dy + a[3];
      x = dx + a[4];
      y = dy + a[5];
      cats_svg__curve(cr, vertices, old_x, old_y, dx + a[0], dy + a[1], cx, cy, x, y);
      break;
    }
    case 'S': {
      double old_x = x, old_y = y;
      if (!cats_svg__numbers(&p, a, 4)) return FALSE;
      double first_x = previous == 'C' || previous == 'S' ? 2 * x - cx : x;
      double first_y = previous == 'C' || previous == 'S' ? 2 * y - cy : y;
      cx = dx + a[0];
      cy = dy + a[1];
      x = dx + a[2];
      y = dy + a[3];
      cats_svg__curve(cr, vertices, old_x, old_y, first_x, first_y, cx, cy, x, y);
      break;
    }
    case 'Q': {
      if (!cats_svg__numbers(&p, a, 4)) return FALSE;
      cx = dx + a[0];
      cy = dy + a[1];
      double old_x = x, old_y = y;
      x = dx + a[2];
      y = dy + a[3];
      cats_svg__curve(cr, vertices, old_x, old_y, (old_x + 2 * cx) / 3, (old_y + 2 * cy) / 3,
                     (x + 2 * cx) / 3, (y + 2 * cy) / 3, x, y);
      break;
    }
    case 'A':
      if (!cats_svg__numbers(&p, a, 3) || !cats_svg__arc_flag(&p, a + 3) || !cats_svg__arc_flag(&p, a + 4) ||
          !cats_svg__numbers(&p, a + 5, 2)) return FALSE;
      cats_svg__arc(cr, vertices, x, y, a[0], a[1], a[2], a[3] != 0, a[4] != 0, dx + a[5], dy + a[6]);
      x = dx + a[5];
      y = dy + a[6];
      break;
    case 'Z':
      cairo_close_path(cr);
      if (previous != 'Z') cats_svg__vertex_line(vertices, sx, sy, TRUE);
      x = sx;
      y = sy;
      command = 0;
      break;
    default:
      return FALSE;
    }
    previous = op;
    if (fabs(x) > cats_svg__max_value || fabs(y) > cats_svg__max_value) return FALSE;
  }
}

static void cats_svg__transform(cairo_matrix_t *matrix, const char *p)
{
  cairo_matrix_init_identity(matrix);
  if (!p) return;
  for (guint count = 0; count < 128; count++) {
    cats_svg__skip_separator(&p);
    const char *name = p;
    while (g_ascii_isalpha(*p)) p++;
    gsize len = p - name;
    if (!len) return;
    while (g_ascii_isspace(*p)) p++;
    if (*p++ != '(') return;
    double a[6];
    guint n = 0;
    while (n < G_N_ELEMENTS(a) && cats_svg__number(&p, a + n)) n++;
    while (g_ascii_isspace(*p)) p++;
    if (*p++ != ')') return;
    cairo_matrix_t t;
    if (len == 6 && !strncmp(name, "matrix", len) && n == 6) {
      cairo_matrix_init(&t, a[0], a[1], a[2], a[3], a[4], a[5]);
    } else if (len == 9 && !strncmp(name, "translate", len) && (n == 1 || n == 2)) {
      cairo_matrix_init_translate(&t, a[0], n == 2 ? a[1] : 0);
    } else if (len == 5 && !strncmp(name, "scale", len) && (n == 1 || n == 2)) {
      cairo_matrix_init_scale(&t, a[0], n == 2 ? a[1] : a[0]);
    } else if (len == 6 && !strncmp(name, "rotate", len) && (n == 1 || n == 3)) {
      cairo_matrix_init_identity(&t);
      if (n == 3) cairo_matrix_translate(&t, a[1], a[2]);
      cairo_matrix_rotate(&t, fmod(a[0], 360) * G_PI / 180.0);
      if (n == 3) cairo_matrix_translate(&t, -a[1], -a[2]);
    } else if (len == 5 && !strncmp(name, "skew", 4) && (name[4] == 'X' || name[4] == 'Y') && n == 1) {
      double k = tan(fmod(a[0], 180) * G_PI / 180.0);
      cairo_matrix_init(&t, 1, name[4] == 'Y' ? k : 0, name[4] == 'X' ? k : 0, 1, 0, 0);
    } else {
      return;
    }
    cairo_matrix_t combined;
    cairo_matrix_multiply(&combined, &t, matrix);
    cairo_matrix_t inverse = combined;
    if (cairo_matrix_invert(&inverse) != CAIRO_STATUS_SUCCESS ||
        !isfinite(combined.x0) || !isfinite(combined.y0)) return;
    *matrix = combined;
  }
}


typedef struct {
  double width, height;
} CatsSvgViewport;

typedef struct CatsSvgContextPaint CatsSvgContextPaint;

typedef struct {
  GHashTable *ids;
  guint nodes, segments;
  gsize pixels, group_pixels;
  gboolean too_complex;
  GPtrArray *rules; /* CatsSvgRule*, sorted by specificity */
  xmlNodePtr active_patterns[CATS_SVG__MAX_DEPTH];
  guint pattern_depth;
  const CatsSvgContextPaint *context_paint;
} CatsSvgDocument;

static gboolean cats_svg__named(xmlNodePtr node, const char *name)
{
  return node && node->type == XML_ELEMENT_NODE && xmlStrEqual(node->name, BAD_CAST name);
}

static gboolean cats_svg__element(xmlNodePtr node)
{
  return node->type == XML_ELEMENT_NODE &&
         (!node->ns || xmlStrEqual(node->ns->href, BAD_CAST CATS_SVG__NAMESPACE));
}

typedef xmlChar CatsSvgXmlString;
G_DEFINE_AUTOPTR_CLEANUP_FUNC(CatsSvgXmlString, xmlFree)

static gboolean cats_svg__gzip(const guint8 *data, gsize length)
{
  return length >= 2 && data[0] == 0x1f && data[1] == 0x8b;
}

static GInputStream *cats_svg__gzip_stream(const guint8 *data, gsize length)
{
  g_autoptr(GInputStream) input = g_memory_input_stream_new_from_data(data, length, NULL);
  g_autoptr(GZlibDecompressor) decoder = g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_GZIP);
  return g_converter_input_stream_new(input, G_CONVERTER(decoder));
}

static inline gboolean cats_svg_detect(const guint8 *data, gsize size)
{
  if (!data) return FALSE;
  guint8 buffer[4096];
  size = MIN(size, sizeof(buffer));
  if (cats_svg__gzip(data, size)) {
    if (size < 18) return FALSE;
    g_autoptr(GInputStream) stream = cats_svg__gzip_stream(data, size);
    gsize read = 0;
    g_input_stream_read_all(stream, buffer, sizeof(buffer), &read, NULL, NULL);
    data = buffer;
    size = read;
  }
  if (!size) return FALSE;
  const char *p = (const char *)data, *end = p + size;
  if (size >= 3 && !memcmp(p, "\xef\xbb\xbf", 3)) p += 3;
  while (p < end) {
    if (g_ascii_isspace(*p)) {
      p++;
    } else if (end - p >= 2 && !memcmp(p, "<?", 2)) {
      const char *next = g_strstr_len(p + 2, end - p - 2, "?>");
      if (!next) return FALSE;
      p = next + 2;
    } else if (end - p >= 4 && !memcmp(p, "<!--", 4)) {
      const char *next = g_strstr_len(p + 4, end - p - 4, "-->");
      if (!next) return FALSE;
      p = next + 3;
    } else if (end - p >= 9 && !memcmp(p, "<!DOCTYPE", 9)) {
      char quote = 0;
      guint brackets = 0;
      for (p += 9; p < end; p++) {
        if (quote) {
          if (*p == quote) quote = 0;
        } else if (*p == '\'' || *p == '"') {
          quote = *p;
        } else if (*p == '[') {
          brackets++;
        } else if (*p == ']' && brackets) {
          brackets--;
        } else if (*p == '>' && !brackets) {
          p++;
          break;
        }
      }
    } else if (*p == '<') {
      const char *local = ++p;
      while (p < end && (g_ascii_isalnum(*p) || *p == '_' || *p == '-' || *p == '.' || *p == ':')) {
        if (*p == ':') local = p + 1;
        p++;
      }
      return p < end && p - local == 3 && !memcmp(local, "svg", 3) &&
             (g_ascii_isspace(*p) || *p == '>' || *p == '/');
    } else {
      return FALSE;
    }
  }
  return FALSE;
}

/* External subsets are never read. Stop before accepting custom XML entities. */
static void cats_svg__entity_decl(void *context, const xmlChar *name, int type,
                            const xmlChar *public_id, const xmlChar *system_id, xmlChar *content)
{
  (void)name;
  (void)type;
  (void)public_id;
  (void)system_id;
  (void)content;
  xmlStopParser(context);
}

static xmlParserInputPtr cats_svg__resolve_entity(void *context, const xmlChar *public_id,
                                           const xmlChar *system_id)
{
  (void)context;
  (void)public_id;
  (void)system_id;
  return NULL;
}

static xmlDocPtr cats_svg__read_document(const guint8 *data, gsize size, GError **error)
{
  if (size > CATS_SVG__MAX_DOCUMENT) {
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_LIMIT,
                        "SVG input exceeds the document size limit");
    return NULL;
  }
  g_autoptr(GByteArray) uncompressed = NULL;
  if (cats_svg__gzip(data, size)) {
    g_autoptr(GInputStream) stream = cats_svg__gzip_stream(data, size);
    uncompressed = g_byte_array_new();
    guint8 buffer[8192];
    gssize read;
    while ((read = g_input_stream_read(stream, buffer, sizeof(buffer), NULL, NULL)) > 0) {
      if ((gsize)read > CATS_SVG__MAX_DOCUMENT - uncompressed->len) {
        g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_LIMIT,
                            "SVGZ input exceeds the decompressed size limit");
        return NULL;
      }
      g_byte_array_append(uncompressed, buffer, read);
    }
    if (read < 0) {
      g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_DATA, "Invalid SVGZ stream");
      return NULL;
    }
    data = uncompressed->data;
    size = uncompressed->len;
  }
  xmlParserCtxtPtr context = xmlNewParserCtxt();
  if (!context) {
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_LIMIT, "Cannot allocate SVG parser");
    return NULL;
  }
  context->sax->entityDecl = cats_svg__entity_decl;
  context->sax->resolveEntity = cats_svg__resolve_entity;
  context->sax->externalSubset = NULL;
  int options = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_COMPACT;
#if LIBXML_VERSION >= 21300
  options |= XML_PARSE_NO_XXE;
#endif
  xmlDocPtr doc = data && size ? xmlCtxtReadMemory(context, (const char *)data, size, NULL, NULL, options) : NULL;
  xmlFreeParserCtxt(context);
  xmlNodePtr root = doc ? xmlDocGetRootElement(doc) : NULL;
  if (!cats_svg__named(root, "svg") || !cats_svg__element(root)) {
    if (doc) xmlFreeDoc(doc);
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_DATA, "Invalid SVG document");
    return NULL;
  }
  return doc;
}

static gboolean cats_svg__length(const char *p, double reference, double *value)
{
  if (!p || !cats_svg__number(&p, value)) return FALSE;
  static const struct { const char *unit; double scale; } units[] = {
    {"px", 1}, {"pt", 96.0 / 72}, {"pc", 16}, {"in", 96},
    {"cm", 96.0 / 2.54}, {"mm", 96.0 / 25.4}, {"q", 96.0 / 101.6},
    {"em", 16}, {"ex", 8}
  };
  if (*p == '%') {
    *value *= reference / 100;
    p++;
  } else if (g_ascii_isalpha(*p)) {
    guint i = 0;
    for (; i < G_N_ELEMENTS(units); i++) {
      gsize length = strlen(units[i].unit);
      if (!strncmp(p, units[i].unit, length) && !g_ascii_isalpha(p[length])) {
        *value *= units[i].scale;
        p += length;
        break;
      }
    }
    if (i == G_N_ELEMENTS(units)) return FALSE;
  }
  while (g_ascii_isspace(*p)) p++;
  return !*p && isfinite(*value) && fabs(*value) <= cats_svg__max_value;
}

static double cats_svg__node_length(xmlNodePtr node, const char *name, double reference, double fallback)
{
  g_autoptr(CatsSvgXmlString) text = xmlGetNoNsProp(node, BAD_CAST name);
  double number;
  return cats_svg__length((const char *)text, reference, &number) ? number : fallback;
}

static gboolean cats_svg__parse_view_box(const char *p, double box[4])
{
  if (!p || !cats_svg__numbers(&p, box, 4) || box[2] <= 0 || box[3] <= 0) return FALSE;
  while (g_ascii_isspace(*p)) p++;
  return !*p;
}

static gboolean cats_svg__view_box(xmlNodePtr node, double box[4])
{
  g_autoptr(CatsSvgXmlString) text = xmlGetNoNsProp(node, BAD_CAST "viewBox");
  return cats_svg__parse_view_box((const char *)text, box);
}

static void cats_svg__intrinsic_size(xmlNodePtr root, double *width, double *height)
{
  double box[4];
  gboolean has_box = cats_svg__view_box(root, box);
  double aspect = has_box ? box[2] / box[3] : 0;
  *width = cats_svg__node_length(root, "width", 0, 0);
  *height = cats_svg__node_length(root, "height", 0, 0);
  if (*width <= 0 && *height <= 0) {
    *width = has_box ? box[2] : 300;
    *height = has_box ? box[3] : 150;
  } else if (*width <= 0) {
    *width = has_box ? *height * aspect : 300;
  } else if (*height <= 0) {
    *height = has_box ? *width / aspect : 150;
  }
}

static cairo_matrix_t cats_svg__fit_matrix(const char *aspect, double width, double height, const double box[4])
{
  double sx = width / box[2], sy = height / box[3], tx = 0, ty = 0;
  const char *p = aspect ? aspect + strspn(aspect, " \t\r\n") : "";
  if (g_str_has_prefix(p, "defer") && g_ascii_isspace(p[5])) {
    p += 5;
    while (g_ascii_isspace(*p)) p++;
  }
  if (!g_str_has_prefix(p, "none")) {
    const char *align = p;
    while (*p && !g_ascii_isspace(*p)) p++;
    const char *mode = p + strspn(p, " \t\r\n");
    gboolean slice = g_str_has_prefix(mode, "slice") && (!mode[5] || g_ascii_isspace(mode[5]));
    double scale = slice ? MAX(sx, sy) : MIN(sx, sy);
    double x = g_str_has_prefix(align, "xMin") ? 0 : g_str_has_prefix(align, "xMax") ? 1 : 0.5;
    double y = strlen(align) >= 8 && !strncmp(align + 4, "YMin", 4) ? 0 :
               strlen(align) >= 8 && !strncmp(align + 4, "YMax", 4) ? 1 : 0.5;
    tx = (width - box[2] * scale) * x;
    ty = (height - box[3] * scale) * y;
    sx = sy = scale;
  }
  cairo_matrix_t matrix;
  cairo_matrix_init(&matrix, sx, 0, 0, sy, tx - sx * box[0], ty - sy * box[1]);
  return matrix;
}

static void cats_svg__fit(cairo_t *cr, const char *aspect, double width, double height, const double box[4])
{
  cairo_matrix_t matrix = cats_svg__fit_matrix(aspect, width, height, box);
  cairo_transform(cr, &matrix);
}

static CatsSvgViewport cats_svg__apply_view_box(cairo_t *cr, xmlNodePtr node, double width, double height)
{
  double box[4];
  if (!cats_svg__view_box(node, box)) return (CatsSvgViewport){width, height};
  g_autoptr(CatsSvgXmlString) aspect = xmlGetNoNsProp(node, BAD_CAST "preserveAspectRatio");
  cats_svg__fit(cr, (const char *)aspect, width, height, box);
  return (CatsSvgViewport){box[2], box[3]};
}

typedef struct {
  double red, green, blue, alpha;
} CatsSvgColor;

typedef struct {
  CatsSvgColor color;
  xmlNodePtr server;
  gboolean current;
  enum { CATS_SVG_CONTEXT_NONE, CATS_SVG_CONTEXT_FILL, CATS_SVG_CONTEXT_STROKE } context;
} CatsSvgPaint;

typedef struct {
  CatsSvgPaint fill, stroke;
  CatsSvgColor color;
  double opacity, fill_alpha, stroke_alpha, stroke_width, miter_limit, dash_offset;
  double dash[32];
  guint dash_count;
  cairo_fill_rule_t fill_rule;
  cairo_line_cap_t cap;
  cairo_line_join_t join;
  gboolean display, visible, overflow_visible;
  xmlNodePtr clip, mask, filter;
  xmlNodePtr markers[3];
  double font_size;
  char family[64];
  gboolean bold, italic;
  int anchor; /* -1 start, 0 middle, 1 end */
} CatsSvgStyle;

struct CatsSvgContextPaint {
  const CatsSvgContextPaint *parent;
  const CatsSvgStyle *style;
  CatsSvgViewport viewport;
  double left, top, right, bottom;
  cairo_matrix_t matrix;
  xmlNodePtr marker;
};

static const CatsSvgColor cats_svg__black = {0, 0, 0, 1};

static gboolean cats_svg__color(const char *p, CatsSvgColor *color)
{
  static const struct { const char *name; guint32 rgb; } colors[] = {
    {"aliceblue", 0xf0f8ff}, {"antiquewhite", 0xfaebd7}, {"aqua", 0x00ffff},
    {"aquamarine", 0x7fffd4}, {"azure", 0xf0ffff}, {"beige", 0xf5f5dc},
    {"bisque", 0xffe4c4}, {"black", 0x000000}, {"blanchedalmond", 0xffebcd},
    {"blue", 0x0000ff}, {"blueviolet", 0x8a2be2}, {"brown", 0xa52a2a},
    {"burlywood", 0xdeb887}, {"cadetblue", 0x5f9ea0}, {"chartreuse", 0x7fff00},
    {"chocolate", 0xd2691e}, {"coral", 0xff7f50}, {"cornflowerblue", 0x6495ed},
    {"cornsilk", 0xfff8dc}, {"crimson", 0xdc143c}, {"cyan", 0x00ffff},
    {"darkblue", 0x00008b}, {"darkcyan", 0x008b8b}, {"darkgoldenrod", 0xb8860b},
    {"darkgray", 0xa9a9a9}, {"darkgreen", 0x006400}, {"darkgrey", 0xa9a9a9},
    {"darkkhaki", 0xbdb76b}, {"darkmagenta", 0x8b008b}, {"darkolivegreen", 0x556b2f},
    {"darkorange", 0xff8c00}, {"darkorchid", 0x9932cc}, {"darkred", 0x8b0000},
    {"darksalmon", 0xe9967a}, {"darkseagreen", 0x8fbc8f}, {"darkslateblue", 0x483d8b},
    {"darkslategray", 0x2f4f4f}, {"darkslategrey", 0x2f4f4f}, {"darkturquoise", 0x00ced1},
    {"darkviolet", 0x9400d3}, {"deeppink", 0xff1493}, {"deepskyblue", 0x00bfff},
    {"dimgray", 0x696969}, {"dimgrey", 0x696969}, {"dodgerblue", 0x1e90ff},
    {"firebrick", 0xb22222}, {"floralwhite", 0xfffaf0}, {"forestgreen", 0x228b22},
    {"fuchsia", 0xff00ff}, {"gainsboro", 0xdcdcdc}, {"ghostwhite", 0xf8f8ff},
    {"gold", 0xffd700}, {"goldenrod", 0xdaa520}, {"gray", 0x808080},
    {"green", 0x008000}, {"greenyellow", 0xadff2f}, {"grey", 0x808080},
    {"honeydew", 0xf0fff0}, {"hotpink", 0xff69b4}, {"indianred", 0xcd5c5c},
    {"indigo", 0x4b0082}, {"ivory", 0xfffff0}, {"khaki", 0xf0e68c},
    {"lavender", 0xe6e6fa}, {"lavenderblush", 0xfff0f5}, {"lawngreen", 0x7cfc00},
    {"lemonchiffon", 0xfffacd}, {"lightblue", 0xadd8e6}, {"lightcoral", 0xf08080},
    {"lightcyan", 0xe0ffff}, {"lightgoldenrodyellow", 0xfafad2}, {"lightgray", 0xd3d3d3},
    {"lightgreen", 0x90ee90}, {"lightgrey", 0xd3d3d3}, {"lightpink", 0xffb6c1},
    {"lightsalmon", 0xffa07a}, {"lightseagreen", 0x20b2aa}, {"lightskyblue", 0x87cefa},
    {"lightslategray", 0x778899}, {"lightslategrey", 0x778899}, {"lightsteelblue", 0xb0c4de},
    {"lightyellow", 0xffffe0}, {"lime", 0x00ff00}, {"limegreen", 0x32cd32},
    {"linen", 0xfaf0e6}, {"magenta", 0xff00ff}, {"maroon", 0x800000},
    {"mediumaquamarine", 0x66cdaa}, {"mediumblue", 0x0000cd}, {"mediumorchid", 0xba55d3},
    {"mediumpurple", 0x9370db}, {"mediumseagreen", 0x3cb371}, {"mediumslateblue", 0x7b68ee},
    {"mediumspringgreen", 0x00fa9a}, {"mediumturquoise", 0x48d1cc}, {"mediumvioletred", 0xc71585},
    {"midnightblue", 0x191970}, {"mintcream", 0xf5fffa}, {"mistyrose", 0xffe4e1},
    {"moccasin", 0xffe4b5}, {"navajowhite", 0xffdead}, {"navy", 0x000080},
    {"oldlace", 0xfdf5e6}, {"olive", 0x808000}, {"olivedrab", 0x6b8e23},
    {"orange", 0xffa500}, {"orangered", 0xff4500}, {"orchid", 0xda70d6},
    {"palegoldenrod", 0xeee8aa}, {"palegreen", 0x98fb98}, {"paleturquoise", 0xafeeee},
    {"palevioletred", 0xdb7093}, {"papayawhip", 0xffefd5}, {"peachpuff", 0xffdab9},
    {"peru", 0xcd853f}, {"pink", 0xffc0cb}, {"plum", 0xdda0dd},
    {"powderblue", 0xb0e0e6}, {"purple", 0x800080}, {"rebeccapurple", 0x663399},
    {"red", 0xff0000}, {"rosybrown", 0xbc8f8f}, {"royalblue", 0x4169e1},
    {"saddlebrown", 0x8b4513}, {"salmon", 0xfa8072}, {"sandybrown", 0xf4a460},
    {"seagreen", 0x2e8b57}, {"seashell", 0xfff5ee}, {"sienna", 0xa0522d},
    {"silver", 0xc0c0c0}, {"skyblue", 0x87ceeb}, {"slateblue", 0x6a5acd},
    {"slategray", 0x708090}, {"slategrey", 0x708090}, {"snow", 0xfffafa},
    {"springgreen", 0x00ff7f}, {"steelblue", 0x4682b4}, {"tan", 0xd2b48c},
    {"teal", 0x008080}, {"thistle", 0xd8bfd8}, {"tomato", 0xff6347},
    {"turquoise", 0x40e0d0}, {"violet", 0xee82ee}, {"wheat", 0xf5deb3},
    {"white", 0xffffff}, {"whitesmoke", 0xf5f5f5}, {"yellow", 0xffff00},
    {"yellowgreen", 0x9acd32},
  };
  while (g_ascii_isspace(*p)) p++;
  guint32 rgb = 0, alpha = 255;
  if (*p == '#') {
    const char *start = ++p;
    while (g_ascii_isxdigit(*p)) p++;
    gsize n = p - start;
    gboolean short_hex = n == 3 || n == 4;
    if (!short_hex && n != 6 && n != 8) return FALSE;
    const char *end = p;
    while (g_ascii_isspace(*end)) end++;
    if (*end) return FALSE;
    guint32 hex = 0;
    for (; start < p; start++) hex = (hex << 4) | g_ascii_xdigit_value(*start);
    if (n == 4 || n == 8) {
      alpha = short_hex ? (hex & 15) * 17 : hex & 255;
      hex >>= short_hex ? 4 : 8;
    }
    rgb = short_hex ? (((hex >> 8) & 15) * 17 << 16) |
                      (((hex >> 4) & 15) * 17 << 8) | ((hex & 15) * 17) : hex;
  } else if (g_str_has_prefix(p, "rgb(") || g_str_has_prefix(p, "rgba(")) {
    gboolean has_alpha = p[3] == 'a';
    p += has_alpha ? 5 : 4;
    double a[4] = {0, 0, 0, 1};
    for (guint i = 0; i < 3; i++) {
      if (!cats_svg__number(&p, a + i)) return FALSE;
      if (*p == '%') {
        a[i] *= 255.0 / 100;
        p++;
      }
    }
    while (g_ascii_isspace(*p)) p++;
    if (*p == '/') {
      has_alpha = TRUE;
      p++;
    }
    if (has_alpha) {
      if (!cats_svg__number(&p, a + 3)) return FALSE;
      if (*p == '%') {
        a[3] /= 100;
        p++;
      }
    }
    while (g_ascii_isspace(*p)) p++;
    if (*p != ')') return FALSE;
    *color = (CatsSvgColor){CLAMP(a[0] / 255, 0, 1), CLAMP(a[1] / 255, 0, 1),
                        CLAMP(a[2] / 255, 0, 1), CLAMP(a[3], 0, 1)};
    return TRUE;
  } else if (!g_ascii_strcasecmp(p, "transparent")) {
    alpha = 0;
  } else {
    guint lo = 0, hi = G_N_ELEMENTS(colors);
    while (lo < hi) {
      guint mid = lo + (hi - lo) / 2;
      int cmp = g_ascii_strcasecmp(p, colors[mid].name);
      if (!cmp) {
        rgb = colors[mid].rgb;
        break;
      }
      if (cmp < 0) hi = mid;
      else lo = mid + 1;
    }
    if (lo == hi) return FALSE;
  }
  *color = (CatsSvgColor){(rgb >> 16) / 255.0, ((rgb >> 8) & 255) / 255.0,
                      (rgb & 255) / 255.0, alpha / 255.0};
  return TRUE;
}

static xmlNodePtr cats_svg__iri(CatsSvgDocument *svg, const char *p, const char **rest)
{
  if (!g_str_has_prefix(p, "url(")) return NULL;
  const char *end = strchr(p + 4, ')');
  if (!end) return NULL;
  g_autofree char *id = g_strndup(p + 4, end - p - 4);
  g_strstrip(id);
  gsize length = strlen(id);
  const char *ref = id;
  if (length >= 2 && (*id == '"' || *id == '\'') && id[length - 1] == *id) {
    id[length - 1] = '\0';
    ref++;
  }
  if (rest) {
    *rest = end + 1;
    while (g_ascii_isspace(**rest)) (*rest)++;
  }
  return *ref == '#' ? g_hash_table_lookup(svg->ids, ref + 1) : NULL;
}

static CatsSvgPaint cats_svg__paint(CatsSvgDocument *svg, const char *p, CatsSvgPaint fallback)
{
  CatsSvgPaint paint = {0};
  const char *color = p;
  paint.server = cats_svg__iri(svg, p, &color);
  if (!g_ascii_strcasecmp(color, "currentColor")) {
    paint.current = TRUE;
  } else if (!strcmp(color, "context-fill")) {
    paint.context = CATS_SVG_CONTEXT_FILL;
  } else if (!strcmp(color, "context-stroke")) {
    paint.context = CATS_SVG_CONTEXT_STROKE;
  } else if (*color && g_ascii_strcasecmp(color, "none") && !cats_svg__color(color, &paint.color)) {
    if (color == p && !g_str_has_prefix(p, "url(")) return fallback;
  }
  return paint;
}

static double cats_svg__opacity(const char *p, double fallback)
{
  double value;
  return cats_svg__length(p, 1, &value) ? CLAMP(value, 0, 1) : fallback;
}

static double cats_svg__diagonal(CatsSvgViewport viewport)
{
  return hypot(viewport.width, viewport.height) / sqrt(2.0);
}

static void cats_svg__dash_array(CatsSvgStyle *style, const char *p, double reference)
{
  double dash[G_N_ELEMENTS(style->dash)], sum = 0;
  guint count = 0;
  while (*p && count < G_N_ELEMENTS(dash)) {
    cats_svg__skip_separator(&p);
    if (!*p) break;
    const char *end = p + strcspn(p, " ,\t\r\n");
    g_autofree char *item = g_strndup(p, end - p);
    if (!cats_svg__length(item, reference, dash + count) || dash[count] < 0) return;
    sum += dash[count++];
    p = end;
  }
  if (!*p) {
    memcpy(style->dash, dash, count * sizeof(*dash));
    style->dash_count = sum > 0 ? count : 0;
  }
}

/* ---- CSS: <style> rules with type/class/id/attribute selectors and descendant/child combinators ---- */
typedef struct {
  char *tag, *id, *attr, *attrval, **classes;
  guint nclasses;
  char comb; /* relation to the previous compound: ' ' or '>' */
} CatsSvgCompound;

typedef struct {
  CatsSvgCompound *parts;
  guint n, spec, order;
  char *decls;
} CatsSvgRule;

static void cats_svg__css_free(GPtrArray *rules)
{
  if (!rules) return;
  for (guint i = 0; i < rules->len; i++) {
    CatsSvgRule *r = g_ptr_array_index(rules, i);
    for (guint j = 0; j < r->n; j++) {
      g_free(r->parts[j].tag); g_free(r->parts[j].id); g_free(r->parts[j].attr); g_free(r->parts[j].attrval);
      g_strfreev(r->parts[j].classes);
    }
    g_free(r->parts);
    g_free(r->decls);
    g_free(r);
  }
  g_ptr_array_free(rules, TRUE);
}

static gboolean cats_svg__css_ident_char(char c)
{
  return g_ascii_isalnum(c) || c == '-' || c == '_' || c == ':' || (guchar)c >= 0x80;
}

static char *cats_svg__css_ident(const char **p)
{
  const char *s = *p;
  while (cats_svg__css_ident_char(**p) && !(**p == ':' && s != *p)) (*p)++;
  return g_strndup(s, *p - s);
}

/* Returns FALSE for selectors that cannot match statically (pseudo-classes etc.). */
static gboolean cats_svg__css_selector(const char *s, CatsSvgRule *rule)
{
  GArray *parts = g_array_new(FALSE, TRUE, sizeof(CatsSvgCompound));
  char comb = 0;
  gboolean ok = TRUE;
  while (*s && ok) {
    while (g_ascii_isspace(*s)) { if (!comb && parts->len) comb = ' '; s++; }
    if (*s == '>') { comb = '>'; s++; continue; }
    if (!*s) break;
    CatsSvgCompound c = {0};
    c.comb = parts->len ? (comb ? comb : ' ') : 0;
    GPtrArray *classes = g_ptr_array_new();
    gboolean any = FALSE;
    while (*s && !g_ascii_isspace(*s) && *s != '>' && ok) {
      if (*s == '*') { s++; any = TRUE; }
      else if (*s == '.') { s++; g_ptr_array_add(classes, cats_svg__css_ident(&s)); any = TRUE; }
      else if (*s == '#') { s++; g_free(c.id); c.id = cats_svg__css_ident(&s); any = TRUE; }
      else if (*s == '[') {
        const char *e = strchr(s, ']');
        if (!e) { ok = FALSE; break; }
        g_autofree char *body = g_strndup(s + 1, e - s - 1);
        char *eq = strchr(body, '=');
        if (eq) {
          *eq++ = 0;
          g_strstrip(eq);
          gsize l = strlen(eq);
          if (l >= 2 && (*eq == '"' || *eq == '\'')) { eq[l - 1] = 0; eq++; }
          g_free(c.attrval); c.attrval = g_strdup(eq);
        }
        g_free(c.attr); c.attr = g_strdup(g_strstrip(body));
        s = e + 1; any = TRUE;
      } else if (cats_svg__css_ident_char(*s) && *s != ':') { c.tag = cats_svg__css_ident(&s); any = TRUE; }
      else ok = FALSE; /* pseudo-class/element or unknown syntax */
    }
    g_ptr_array_add(classes, NULL);
    c.nclasses = classes->len - 1;
    c.classes = (char **)g_ptr_array_free(classes, FALSE);
    g_array_append_val(parts, c);
    if (!any) ok = FALSE;
    comb = 0;
  }
  rule->n = parts->len;
  rule->parts = (CatsSvgCompound *)g_array_free(parts, FALSE);
  if (!rule->n) ok = FALSE;
  rule->spec = 0;
  for (guint i = 0; i < rule->n; i++) {
    CatsSvgCompound *c = &rule->parts[i];
    rule->spec += (c->id ? 10000 : 0) + (c->nclasses + (c->attr ? 1 : 0)) * 100 + (c->tag ? 1 : 0);
  }
  return ok;
}

static void cats_svg__css_parse(GPtrArray **rules, const char *css)
{
  g_autoptr(GString) text = g_string_new(NULL);
  for (const char *p = css; *p; p++) {
    if (p[0] == '/' && p[1] == '*') {
      const char *e = strstr(p + 2, "*/");
      if (!e) break;
      p = e + 1;
    } else g_string_append_c(text, *p);
  }
  const char *p = text->str;
  while (*p && (*rules)->len < 4096) {
    while (g_ascii_isspace(*p)) p++;
    if (!*p) break;
    const char *brace = strchr(p, '{');
    if (!brace) break;
    int depth = 1;
    const char *e = brace + 1;
    while (*e && depth) { if (*e == '{') depth++; else if (*e == '}') depth--; e++; }
    if (*p == '@') { p = e; continue; }
    g_autofree char *selectors = g_strndup(p, brace - p);
    g_autofree char *decls = g_strndup(brace + 1, e - brace - 2 > 0 ? e - brace - 2 : 0);
    g_auto(GStrv) list = g_strsplit(selectors, ",", -1);
    for (char **sel = list; *sel; sel++) {
      CatsSvgRule *r = g_new0(CatsSvgRule, 1);
      g_strstrip(*sel);
      if (!**sel || !cats_svg__css_selector(*sel, r)) {
        for (guint j = 0; j < r->n; j++) {
          g_free(r->parts[j].tag); g_free(r->parts[j].id); g_free(r->parts[j].attr); g_free(r->parts[j].attrval);
          g_strfreev(r->parts[j].classes);
        }
        g_free(r->parts);
        g_free(r);
        continue;
      }
      r->decls = g_strdup(decls);
      r->order = (*rules)->len;
      g_ptr_array_add(*rules, r);
    }
    p = e;
  }
}

static gint cats_svg__css_compare(gconstpointer a, gconstpointer b)
{
  const CatsSvgRule *x = *(CatsSvgRule *const *)a, *y = *(CatsSvgRule *const *)b;
  if (x->spec != y->spec) return x->spec < y->spec ? -1 : 1;
  return x->order < y->order ? -1 : x->order > y->order;
}

static gboolean cats_svg__css_compound_match(const CatsSvgCompound *c, xmlNodePtr node)
{
  if (c->tag && !xmlStrEqual(node->name, BAD_CAST c->tag)) return FALSE;
  if (c->id) {
    g_autoptr(CatsSvgXmlString) id = xmlGetNoNsProp(node, BAD_CAST "id");
    if (!id || strcmp((const char *)id, c->id)) return FALSE;
  }
  if (c->nclasses) {
    g_autoptr(CatsSvgXmlString) cls = xmlGetNoNsProp(node, BAD_CAST "class");
    if (!cls) return FALSE;
    g_auto(GStrv) tokens = g_strsplit_set((const char *)cls, " \t\r\n", -1);
    for (guint i = 0; i < c->nclasses; i++) {
      gboolean found = FALSE;
      for (char **t = tokens; *t && !found; t++) found = !strcmp(*t, c->classes[i]);
      if (!found) return FALSE;
    }
  }
  if (c->attr) {
    g_autoptr(CatsSvgXmlString) v = xmlGetNoNsProp(node, BAD_CAST c->attr);
    if (!v || (c->attrval && strcmp((const char *)v, c->attrval))) return FALSE;
  }
  return TRUE;
}

static gboolean cats_svg__css_match(const CatsSvgRule *r, guint idx, xmlNodePtr node)
{
  if (!cats_svg__css_compound_match(&r->parts[idx], node)) return FALSE;
  if (!idx) return TRUE;
  char comb = r->parts[idx].comb;
  for (xmlNodePtr up = node->parent; up && up->type == XML_ELEMENT_NODE; up = up->parent) {
    if (cats_svg__css_match(r, idx - 1, up)) return TRUE;
    if (comb == '>') break;
  }
  return FALSE;
}

static void cats_svg__css_collect(GPtrArray **rules, xmlNodePtr node, guint depth)
{
  if (depth > 64) return;
  for (; node; node = node->next) {
    if (node->type != XML_ELEMENT_NODE) continue;
    if (cats_svg__named(node, "style")) {
      g_autoptr(CatsSvgXmlString) type = xmlGetNoNsProp(node, BAD_CAST "type");
      xmlChar *content = xmlNodeGetContent(node);
      if (content && (!type || !*type || xmlStrEqual(type, BAD_CAST "text/css")) && strlen((char *)content) < (1u << 20))
        cats_svg__css_parse(rules, (const char *)content);
      xmlFree(content);
    }
    cats_svg__css_collect(rules, node->children, depth + 1);
  }
}

static void cats_svg__style_property(CatsSvgDocument *svg, CatsSvgStyle *style, CatsSvgViewport viewport,
                               const char *key, const char *value)
{
  double number;
  if (!strcmp(value, "inherit")) return;
  if (!strcmp(key, "fill")) {
    style->fill = cats_svg__paint(svg, value, style->fill);
  } else if (!strcmp(key, "stroke")) {
    style->stroke = cats_svg__paint(svg, value, style->stroke);
  } else if (!strcmp(key, "color")) {
    cats_svg__color(value, &style->color);
  } else if (!strcmp(key, "opacity")) {
    style->opacity = cats_svg__opacity(value, style->opacity);
  } else if (!strcmp(key, "fill-opacity")) {
    style->fill_alpha = cats_svg__opacity(value, style->fill_alpha);
  } else if (!strcmp(key, "stroke-opacity")) {
    style->stroke_alpha = cats_svg__opacity(value, style->stroke_alpha);
  } else if (!strcmp(key, "fill-rule") || !strcmp(key, "clip-rule")) {
    if (!strcmp(value, "evenodd")) style->fill_rule = CAIRO_FILL_RULE_EVEN_ODD;
    else if (!strcmp(value, "nonzero")) style->fill_rule = CAIRO_FILL_RULE_WINDING;
  } else if (!strcmp(key, "stroke-width")) {
    if (cats_svg__length(value, cats_svg__diagonal(viewport), &number) && number >= 0) style->stroke_width = number;
  } else if (!strcmp(key, "stroke-dashoffset")) {
    if (cats_svg__length(value, cats_svg__diagonal(viewport), &number)) style->dash_offset = number;
  } else if (!strcmp(key, "stroke-dasharray")) {
    if (!strcmp(value, "none")) style->dash_count = 0;
    else cats_svg__dash_array(style, value, cats_svg__diagonal(viewport));
  } else if (!strcmp(key, "stroke-miterlimit")) {
    if (cats_svg__length(value, 1, &number) && number >= 1) style->miter_limit = number;
  } else if (!strcmp(key, "stroke-linecap")) {
    if (!strcmp(value, "round")) style->cap = CAIRO_LINE_CAP_ROUND;
    else if (!strcmp(value, "square")) style->cap = CAIRO_LINE_CAP_SQUARE;
    else if (!strcmp(value, "butt")) style->cap = CAIRO_LINE_CAP_BUTT;
  } else if (!strcmp(key, "stroke-linejoin")) {
    if (!strcmp(value, "round")) style->join = CAIRO_LINE_JOIN_ROUND;
    else if (!strcmp(value, "bevel")) style->join = CAIRO_LINE_JOIN_BEVEL;
    else if (!strcmp(value, "miter")) style->join = CAIRO_LINE_JOIN_MITER;
  } else if (!strcmp(key, "display")) {
    style->display = strcmp(value, "none") != 0;
  } else if (!strcmp(key, "visibility")) {
    style->visible = strcmp(value, "hidden") && strcmp(value, "collapse");
  } else if (!strcmp(key, "overflow")) {
    style->overflow_visible = !strcmp(value, "visible");
  } else if (!strcmp(key, "marker")) {
    xmlNodePtr marker = cats_svg__iri(svg, value, NULL);
    for (guint i = 0; i < G_N_ELEMENTS(style->markers); i++) style->markers[i] = marker;
  } else if (!strcmp(key, "marker-start")) {
    style->markers[0] = cats_svg__iri(svg, value, NULL);
  } else if (!strcmp(key, "marker-mid")) {
    style->markers[1] = cats_svg__iri(svg, value, NULL);
  } else if (!strcmp(key, "marker-end")) {
    style->markers[2] = cats_svg__iri(svg, value, NULL);
  } else if (!strcmp(key, "clip-path")) {
    style->clip = cats_svg__iri(svg, value, NULL);
  } else if (!strcmp(key, "font-size")) {
    double v;
    gsize l = strlen(value);
    if (l > 2 && !strcmp(value + l - 2, "em")) { v = g_ascii_strtod(value, NULL) * style->font_size; if (v > 0) style->font_size = v; }
    else if (l > 0 && value[l - 1] == '%') { v = g_ascii_strtod(value, NULL) * style->font_size / 100; if (v > 0) style->font_size = v; }
    else if (cats_svg__length(value, style->font_size, &v) && v > 0) style->font_size = v;
  } else if (!strcmp(key, "font-family")) {
    g_autofree char *first = g_strdup(value);
    char *comma = strchr(first, ',');
    if (comma) *comma = 0;
    g_strstrip(first);
    gsize l = strlen(first);
    if (l >= 2 && (*first == '"' || *first == '\'') && first[l - 1] == *first) { first[l - 1] = 0; memmove(first, first + 1, l - 1); }
    g_strlcpy(style->family, first, sizeof style->family);
  } else if (!strcmp(key, "font-weight")) {
    style->bold = !strcmp(value, "bold") || !strcmp(value, "bolder") || g_ascii_strtod(value, NULL) >= 600;
  } else if (!strcmp(key, "font-style")) {
    style->italic = !strcmp(value, "italic") || !strcmp(value, "oblique");
  } else if (!strcmp(key, "text-anchor")) {
    style->anchor = !strcmp(value, "middle") ? 0 : !strcmp(value, "end") ? 1 : -1;
  } else if (!strcmp(key, "mask")) {
    style->mask = cats_svg__iri(svg, value, NULL);
  } else if (!strcmp(key, "filter")) {
    style->filter = cats_svg__iri(svg, value, NULL);
  }
}

static void cats_svg__declarations(CatsSvgDocument *svg, CatsSvgStyle *style, CatsSvgViewport viewport, const char *text)
{
  g_auto(GStrv) declarations = g_strsplit(text, ";", -1);
  for (char **entry = declarations; *entry; entry++) {
    char *value = strchr(*entry, ':');
    if (!value) continue;
    *value++ = '\0';
    char *important = strrchr(value, '!');
    if (important && !strcmp(g_strstrip(important + 1), "important")) *important = '\0';
    cats_svg__style_property(svg, style, viewport, g_strstrip(*entry), g_strstrip(value));
  }
}

static CatsSvgStyle cats_svg__style(CatsSvgDocument *svg, const CatsSvgStyle *parent, xmlNodePtr node, CatsSvgViewport viewport)
{
  static const char *properties[] = {
    "color", "fill", "stroke", "opacity", "fill-opacity", "stroke-opacity", "fill-rule",
    "stroke-width", "stroke-dashoffset", "stroke-dasharray", "stroke-miterlimit",
    "stroke-linecap", "stroke-linejoin", "display", "visibility", "clip-path", "mask", "filter", "font-size", "font-family",
    "font-weight", "font-style", "text-anchor", "overflow", "marker", "marker-start", "marker-mid", "marker-end"
  };
  CatsSvgStyle style = *parent;
  style.opacity = 1;
  style.display = TRUE;
  style.overflow_visible = FALSE;
  style.clip = style.mask = style.filter = NULL;
  for (guint i = 0; i < G_N_ELEMENTS(properties); i++) {
    g_autoptr(CatsSvgXmlString) value = xmlGetNoNsProp(node, BAD_CAST properties[i]);
    if (value) cats_svg__style_property(svg, &style, viewport, properties[i], g_strstrip((char *)value));
  }
  if (svg->rules) {
    for (guint i = 0; i < svg->rules->len; i++) {
      const CatsSvgRule *r = g_ptr_array_index(svg->rules, i);
      if (cats_svg__css_match(r, r->n - 1, node)) cats_svg__declarations(svg, &style, viewport, r->decls);
    }
  }
  g_autoptr(CatsSvgXmlString) inline_style = xmlGetNoNsProp(node, BAD_CAST "style");
  if (inline_style) cats_svg__declarations(svg, &style, viewport, (const char *)inline_style);
  return style;
}

static xmlNodePtr cats_svg__link(CatsSvgDocument *svg, xmlNodePtr node)
{
  g_autoptr(CatsSvgXmlString) link = xmlGetNoNsProp(node, BAD_CAST "href");
  if (!link) link = xmlGetNsProp(node, BAD_CAST "href", BAD_CAST CATS_SVG__XLINK_NAMESPACE);
  return link && *link == '#' ? g_hash_table_lookup(svg->ids, link + 1) : NULL;
}

static xmlChar *cats_svg__paint_attr(xmlNodePtr *chain, guint length, const char *key)
{
  for (guint i = 0; i < length; i++) {
    xmlChar *value = xmlGetNoNsProp(chain[i], BAD_CAST key);
    if (value) return value;
  }
  return NULL;
}

static double cats_svg__paint_length(xmlNodePtr *chain, guint length, const char *key,
                                  double reference, double fallback)
{
  g_autoptr(CatsSvgXmlString) value = cats_svg__paint_attr(chain, length, key);
  double number;
  return cats_svg__length((const char *)value, reference, &number) ? number : fallback;
}

static cairo_pattern_t *cats_svg__gradient(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node,
                                    CatsSvgViewport viewport, CatsSvgColor current, double alpha)
{
  gboolean radial = cats_svg__named(node, "radialGradient");
  if (!radial && !cats_svg__named(node, "linearGradient")) return NULL;
  xmlNodePtr chain[CATS_SVG__MAX_DEPTH];
  guint length = 0;
  xmlNodePtr stops = NULL;
  for (; node && length < G_N_ELEMENTS(chain); node = cats_svg__link(svg, node)) {
    if (!cats_svg__named(node, "linearGradient") && !cats_svg__named(node, "radialGradient")) break;
    for (guint i = 0; i < length; i++) if (chain[i] == node) return NULL;
    chain[length++] = node;
    for (xmlNodePtr child = node->children; !stops && child; child = child->next) {
      if (cats_svg__named(child, "stop") && cats_svg__element(child)) stops = child;
    }
  }
  if (!stops) return NULL;

  cairo_matrix_t matrix;
  cairo_matrix_init_identity(&matrix);
  g_autoptr(CatsSvgXmlString) units = cats_svg__paint_attr(chain, length, "gradientUnits");
  if (!xmlStrEqual(units, BAD_CAST "userSpaceOnUse")) {
    double x, y, right, bottom;
    cairo_path_extents(cr, &x, &y, &right, &bottom);
    if (!(right > x && bottom > y)) return NULL;
    cairo_matrix_init(&matrix, right - x, 0, 0, bottom - y, x, y);
    viewport = (CatsSvgViewport){1, 1};
  }
  g_autoptr(CatsSvgXmlString) transform = cats_svg__paint_attr(chain, length, "gradientTransform");
  cairo_matrix_t t;
  cats_svg__transform(&t, (const char *)transform);
  cairo_matrix_multiply(&matrix, &t, &matrix);
  if (cairo_matrix_invert(&matrix) != CAIRO_STATUS_SUCCESS) return NULL;

  double w = viewport.width, h = viewport.height, d = cats_svg__diagonal(viewport);
  cairo_pattern_t *pattern;
  if (radial) {
    double cx = cats_svg__paint_length(chain, length, "cx", w, w / 2);
    double cy = cats_svg__paint_length(chain, length, "cy", h, h / 2);
    double r = cats_svg__paint_length(chain, length, "r", d, d / 2);
    double fx = cats_svg__paint_length(chain, length, "fx", w, cx);
    double fy = cats_svg__paint_length(chain, length, "fy", h, cy);
    double fr = cats_svg__paint_length(chain, length, "fr", d, 0);
    if (r < 0 || fr < 0) return NULL;
    fr = MIN(r, fr);
    double distance = hypot(fx - cx, fy - cy);
    if (distance > 0 && distance > r - fr) {
      double scale = (r - fr) / distance;
      fx = cx + (fx - cx) * scale;
      fy = cy + (fy - cy) * scale;
    }
    pattern = cairo_pattern_create_radial(fx, fy, fr, cx, cy, r);
  } else {
    double x1 = cats_svg__paint_length(chain, length, "x1", w, 0);
    double y1 = cats_svg__paint_length(chain, length, "y1", h, 0);
    double x2 = cats_svg__paint_length(chain, length, "x2", w, w);
    double y2 = cats_svg__paint_length(chain, length, "y2", h, 0);
    pattern = cairo_pattern_create_linear(x1, y1, x2, y2);
  }
  cairo_pattern_set_matrix(pattern, &matrix);
  g_autoptr(CatsSvgXmlString) spread = cats_svg__paint_attr(chain, length, "spreadMethod");
  cairo_extend_t extend = xmlStrEqual(spread, BAD_CAST "repeat") ? CAIRO_EXTEND_REPEAT :
                          xmlStrEqual(spread, BAD_CAST "reflect") ? CAIRO_EXTEND_REFLECT : CAIRO_EXTEND_PAD;
  cairo_pattern_set_extend(pattern, extend);
  double last = 0;
  for (xmlNodePtr child = stops; child; child = child->next) {
    if (!cats_svg__named(child, "stop") || !cats_svg__element(child)) continue;
    if (!svg->nodes) {
      svg->too_complex = TRUE;
      break;
    }
    svg->nodes--;
    g_autoptr(CatsSvgXmlString) offset = xmlGetNoNsProp(child, BAD_CAST "offset");
    g_autoptr(CatsSvgXmlString) color = xmlGetNoNsProp(child, BAD_CAST "stop-color");
    g_autoptr(CatsSvgXmlString) opacity = xmlGetNoNsProp(child, BAD_CAST "stop-opacity");
    g_autoptr(CatsSvgXmlString) style = xmlGetNoNsProp(child, BAD_CAST "style");
    const char *stop_color = color ? g_strstrip((char *)color) : "";
    const char *stop_opacity = (const char *)opacity;
    g_auto(GStrv) declarations = style ? g_strsplit((const char *)style, ";", -1) : NULL;
    for (char **entry = declarations; entry && *entry; entry++) {
      char *value = strchr(*entry, ':');
      if (!value) continue;
      *value++ = '\0';
      const char *key = g_strstrip(*entry);
      if (!strcmp(key, "stop-color")) stop_color = g_strstrip(value);
      else if (!strcmp(key, "stop-opacity")) stop_opacity = g_strstrip(value);
    }
    CatsSvgColor rgba = cats_svg__black;
    if (!g_ascii_strcasecmp(stop_color, "currentColor")) rgba = current;
    else cats_svg__color(stop_color, &rgba);
    last = MAX(last, cats_svg__opacity((const char *)offset, 0));
    cairo_pattern_add_color_stop_rgba(pattern, last, rgba.red, rgba.green, rgba.blue,
                                      rgba.alpha * cats_svg__opacity(stop_opacity, 1) * alpha);
  }
  return pattern;
}

static void cats_svg__render_node(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node, const CatsSvgStyle *parent,
                                 CatsSvgViewport viewport, guint depth, gboolean instance);

static CatsSvgStyle cats_svg__initial_style(void)
{
  return (CatsSvgStyle){.fill = {.color = cats_svg__black}, .color = cats_svg__black, .opacity = 1,
                       .fill_alpha = 1, .stroke_alpha = 1, .stroke_width = 1, .miter_limit = 4,
                       .display = TRUE, .visible = TRUE, .font_size = 12, .anchor = -1};
}

static CatsSvgStyle cats_svg__definition_style(CatsSvgDocument *svg, xmlNodePtr node, CatsSvgViewport viewport)
{
  xmlNodePtr lineage[CATS_SVG__MAX_DEPTH];
  guint count = 0;
  CatsSvgStyle style = cats_svg__initial_style();
  for (; cats_svg__element(node) && count < G_N_ELEMENTS(lineage); node = node->parent)
    lineage[count++] = node;
  while (count)
    style = cats_svg__style(svg, &style, lineage[--count], viewport);
  return style;
}

static cairo_pattern_t *cats_svg__pattern(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node,
                                         CatsSvgViewport viewport, double alpha, guint depth)
{
  xmlNodePtr chain[CATS_SVG__MAX_DEPTH], content = NULL;
  guint length = 0;
  if (svg->pattern_depth >= G_N_ELEMENTS(svg->active_patterns)) return NULL;
  for (guint i = 0; i < svg->pattern_depth; i++)
    if (svg->active_patterns[i] == node) return NULL;
  for (xmlNodePtr p = node; cats_svg__named(p, "pattern"); p = cats_svg__link(svg, p)) {
    if (length == G_N_ELEMENTS(chain)) return NULL;
    for (guint i = 0; i < length; i++)
      if (chain[i] == p) return NULL;
    chain[length++] = p;
    for (xmlNodePtr c = p->children; !content && c; c = c->next)
      if (cats_svg__element(c) && !cats_svg__named(c, "title") && !cats_svg__named(c, "desc") &&
          !cats_svg__named(c, "metadata")) content = p;
  }
  if (!content) return NULL;

  g_autoptr(CatsSvgXmlString) units = cats_svg__paint_attr(chain, length, "patternUnits");
  g_autoptr(CatsSvgXmlString) content_units = cats_svg__paint_attr(chain, length, "patternContentUnits");
  g_autoptr(CatsSvgXmlString) view_box = cats_svg__paint_attr(chain, length, "viewBox");
  double box[4], bx = 0, by = 0, bw = 1, bh = 1;
  gboolean has_box = cats_svg__parse_view_box((const char *)view_box, box);
  gboolean bbox_tile = !xmlStrEqual(units, BAD_CAST "userSpaceOnUse");
  gboolean bbox_content = !has_box && xmlStrEqual(content_units, BAD_CAST "objectBoundingBox");
  if (bbox_tile || bbox_content) {
    cairo_path_extents(cr, &bx, &by, &bw, &bh);
    bw -= bx;
    bh -= by;
    if (!(bw > 0 && bh > 0)) return NULL;
  }
  CatsSvgViewport tile = bbox_tile ? (CatsSvgViewport){1, 1} : viewport;
  double x = cats_svg__paint_length(chain, length, "x", tile.width, 0);
  double y = cats_svg__paint_length(chain, length, "y", tile.height, 0);
  double w = cats_svg__paint_length(chain, length, "width", tile.width, 0);
  double h = cats_svg__paint_length(chain, length, "height", tile.height, 0);
  if (!(w > 0 && h > 0)) return NULL;

  g_autoptr(CatsSvgXmlString) transform = cats_svg__paint_attr(chain, length, "patternTransform");
  cairo_matrix_t transform_matrix, forward, to_device, inverse;
  cairo_matrix_init_identity(&forward);
  if (bbox_tile) cairo_matrix_init(&forward, bw, 0, 0, bh, bx, by);
  cats_svg__transform(&transform_matrix, (const char *)transform);
  cairo_matrix_multiply(&forward, &transform_matrix, &forward);
  cairo_matrix_translate(&forward, x, y);
  cairo_get_matrix(cr, &to_device);
  cairo_matrix_multiply(&to_device, &forward, &to_device);
  double pw = ceil(w * hypot(to_device.xx, to_device.yx));
  double ph = ceil(h * hypot(to_device.xy, to_device.yy));
  if (!isfinite(pw) || !isfinite(ph) || pw < 1 || ph < 1) return NULL;
  /* Keep one tile bounded while retaining its period in user coordinates. */
  int iw = (int)MIN(pw, 4096), ih = (int)MIN(ph, 4096);
  gsize pixels = (gsize)iw * ih;
  if (pixels > 32 * (gsize)1024 * 1024 - svg->group_pixels) return NULL;
  cairo_matrix_scale(&forward, w / iw, h / ih);
  inverse = forward;
  if (cairo_matrix_invert(&inverse) != CAIRO_STATUS_SUCCESS) return NULL;

  cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, iw, ih);
  cairo_t *tile_cr = cairo_create(surface);
  cairo_scale(tile_cr, iw / w, ih / h);
  if (has_box) {
    g_autoptr(CatsSvgXmlString) aspect = cats_svg__paint_attr(chain, length, "preserveAspectRatio");
    if (bbox_tile) cairo_scale(tile_cr, 1 / bw, 1 / bh);
    cats_svg__fit(tile_cr, (const char *)aspect, bbox_tile ? w * bw : w, bbox_tile ? h * bh : h, box);
    viewport = (CatsSvgViewport){box[2], box[3]};
  } else if (bbox_content != bbox_tile) {
    cairo_scale(tile_cr, bbox_content ? bw : 1 / bw, bbox_content ? bh : 1 / bh);
  }
  if (bbox_content) viewport = (CatsSvgViewport){1, 1};
  CatsSvgStyle style = cats_svg__definition_style(svg, content, viewport);
  gsize parent_pixels = svg->pixels;
  svg->active_patterns[svg->pattern_depth++] = node;
  svg->group_pixels += pixels;
  svg->pixels = pixels;
  if (style.display) {
    for (xmlNodePtr child = content->children; child && !svg->too_complex; child = child->next)
      cats_svg__render_node(svg, tile_cr, child, &style, viewport, depth + 1, FALSE);
  }
  svg->pixels = parent_pixels;
  svg->group_pixels -= pixels;
  svg->pattern_depth--;
  if (alpha < 1) {
    cairo_identity_matrix(tile_cr);
    cairo_set_operator(tile_cr, CAIRO_OPERATOR_DEST_IN);
    cairo_set_source_rgba(tile_cr, 0, 0, 0, alpha);
    cairo_paint(tile_cr);
  }
  cairo_status_t status = cairo_status(tile_cr);
  cairo_destroy(tile_cr);
  if (status != CAIRO_STATUS_SUCCESS) {
    cairo_surface_destroy(surface);
    return NULL;
  }
  cairo_pattern_t *pattern = cairo_pattern_create_for_surface(surface);
  cairo_surface_destroy(surface);
  cairo_pattern_set_matrix(pattern, &inverse);
  cairo_pattern_set_extend(pattern, CAIRO_EXTEND_REPEAT);
  return pattern;
}

static gboolean cats_svg__source(CatsSvgDocument *svg, cairo_t *cr, const CatsSvgPaint *paint,
                           CatsSvgViewport viewport, CatsSvgColor current, double alpha, guint depth)
{
  if (alpha <= 0) return FALSE;
  if (paint->server) {
    cairo_pattern_t *source = cats_svg__named(paint->server, "pattern") ?
        cats_svg__pattern(svg, cr, paint->server, viewport, alpha, depth) :
        cats_svg__gradient(svg, cr, paint->server, viewport, current, alpha);
    if (source) {
      cairo_set_source(cr, source);
      cairo_pattern_destroy(source);
      return TRUE;
    }
  }
  if (paint->context) {
    const CatsSvgContextPaint *ctx = svg->context_paint;
    const CatsSvgPaint *ref = paint;
    const CatsSvgContextPaint *owner = NULL;
    while (ref->context && ctx) {
      owner = ctx;
      ref = ref->context == CATS_SVG_CONTEXT_FILL ? &ctx->style->fill : &ctx->style->stroke;
      ctx = ctx->parent;
    }
    if (ref->context || !owner) return FALSE;
    if (!ref->server) {
      CatsSvgColor solid = ref->current ? owner->style->color : ref->color;
      if (!solid.alpha) return FALSE;
      cairo_set_source_rgba(cr, solid.red, solid.green, solid.blue, solid.alpha * alpha);
      return TRUE;
    }
    cairo_path_t *path = cairo_copy_path(cr);
    cairo_matrix_t matrix;
    cairo_get_matrix(cr, &matrix);
    cairo_new_path(cr);
    cairo_set_matrix(cr, &owner->matrix);
    cairo_move_to(cr, owner->left, owner->top);
    cairo_line_to(cr, owner->right, owner->bottom);
    ctx = svg->context_paint;
    svg->context_paint = owner->parent;
    gboolean applied = cats_svg__source(svg, cr, ref, owner->viewport, owner->style->color, alpha, depth);
    svg->context_paint = ctx;
    cairo_new_path(cr);
    cairo_set_matrix(cr, &matrix);
    cairo_append_path(cr, path);
    cairo_path_destroy(path);
    return applied;
  }
  CatsSvgColor color = paint->current ? current : paint->color;
  if (!color.alpha) return FALSE;
  cairo_set_source_rgba(cr, color.red, color.green, color.blue, color.alpha * alpha);
  return TRUE;
}

static void cats_svg__rect(cairo_t *cr, double x, double y, double w, double h, double rx, double ry)
{
  if (w <= 0 || h <= 0 || rx < 0 || ry < 0) return;
  if (!rx || !ry) {
    cairo_rectangle(cr, x, y, w, h);
    return;
  }
  rx = MIN(rx, w / 2);
  ry = MIN(ry, h / 2);
  cairo_save(cr);
  cairo_translate(cr, x, y);
  cairo_scale(cr, rx, ry);
  w /= rx;
  h /= ry;
  cairo_new_sub_path(cr);
  cairo_arc(cr, w - 1, 1, 1, -G_PI_2, 0);
  cairo_arc(cr, w - 1, h - 1, 1, 0, G_PI_2);
  cairo_arc(cr, 1, h - 1, 1, G_PI_2, G_PI);
  cairo_arc(cr, 1, 1, 1, G_PI, 3 * G_PI_2);
  cairo_close_path(cr);
  cairo_restore(cr);
}

static gboolean cats_svg__shape(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node,
                                CatsSvgViewport viewport, GArray *vertices)
{
  const char *name = (const char *)node->name;
  double w = viewport.width, h = viewport.height;
  if (!strcmp(name, "path")) {
    g_autoptr(CatsSvgXmlString) path = xmlGetNoNsProp(node, BAD_CAST "d");
    /* Render the valid prefix up to the first invalid command. */
    cats_svg__path(cr, (const char *)path, &svg->segments, vertices);
  } else if (!strcmp(name, "rect")) {
    double x = cats_svg__node_length(node, "x", w, 0), y = cats_svg__node_length(node, "y", h, 0);
    double rw = cats_svg__node_length(node, "width", w, 0), rh = cats_svg__node_length(node, "height", h, 0);
    double rx = cats_svg__node_length(node, "rx", w, NAN), ry = cats_svg__node_length(node, "ry", h, NAN);
    if (isnan(rx)) rx = isnan(ry) ? 0 : ry;
    if (isnan(ry)) ry = rx;
    cats_svg__rect(cr, x, y, rw, rh, rx, ry);
  } else if (!strcmp(name, "circle") || !strcmp(name, "ellipse")) {
    double x = cats_svg__node_length(node, "cx", w, 0), y = cats_svg__node_length(node, "cy", h, 0);
    double rx, ry;
    if (*name == 'c') {
      rx = ry = cats_svg__node_length(node, "r", cats_svg__diagonal(viewport), 0);
    } else {
      rx = cats_svg__node_length(node, "rx", w, 0);
      ry = cats_svg__node_length(node, "ry", h, 0);
    }
    if (rx > 0 && ry > 0) {
      cairo_save(cr);
      cairo_translate(cr, x, y);
      cairo_scale(cr, rx, ry);
      cairo_new_sub_path(cr);
      cairo_arc(cr, 0, 0, 1, 0, 2 * G_PI);
      cairo_close_path(cr);
      cairo_restore(cr);
    }
  } else if (!strcmp(name, "line")) {
    double x1 = cats_svg__node_length(node, "x1", w, 0), y1 = cats_svg__node_length(node, "y1", h, 0);
    double x2 = cats_svg__node_length(node, "x2", w, 0), y2 = cats_svg__node_length(node, "y2", h, 0);
    cairo_move_to(cr, x1, y1);
    cats_svg__vertex_move(vertices, x1, y1);
    cairo_line_to(cr, x2, y2);
    cats_svg__vertex_line(vertices, x2, y2, FALSE);
  } else if (!strcmp(name, "polyline") || !strcmp(name, "polygon")) {
    g_autoptr(CatsSvgXmlString) points = xmlGetNoNsProp(node, BAD_CAST "points");
    const char *p = (const char *)points;
    double xy[2];
    if (p && cats_svg__numbers(&p, xy, 2)) {
      double x = xy[0], y = xy[1];
      cairo_move_to(cr, x, y);
      cats_svg__vertex_move(vertices, x, y);
      while (svg->segments && cats_svg__numbers(&p, xy, 2)) {
        svg->segments--;
        cairo_line_to(cr, xy[0], xy[1]);
        cats_svg__vertex_line(vertices, xy[0], xy[1], FALSE);
      }
      if (!strcmp(name, "polygon")) {
        cairo_close_path(cr);
        cats_svg__vertex_line(vertices, x, y, TRUE);
      }
    }
  } else {
    return FALSE;
  }
  if (!svg->segments) svg->too_complex = TRUE;
  return TRUE;
}

static gboolean cats_svg__charge_node(CatsSvgDocument *svg, guint depth)
{
  if (svg->too_complex) return FALSE;
  if (depth >= CATS_SVG__MAX_DEPTH || !svg->nodes) {
    svg->too_complex = TRUE;
    return FALSE;
  }
  svg->nodes--;
  return TRUE;
}

static void cats_svg__clip_shapes(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node,
                            CatsSvgViewport viewport, guint depth)
{
  if (!node || !cats_svg__element(node) || !cats_svg__charge_node(svg, depth)) return;
  g_autoptr(CatsSvgXmlString) transform = xmlGetNoNsProp(node, BAD_CAST "transform");
  cairo_matrix_t matrix;
  cats_svg__transform(&matrix, (const char *)transform);
  cairo_save(cr);
  cairo_transform(cr, &matrix);
  if (cats_svg__named(node, "use")) {
    cairo_translate(cr, cats_svg__node_length(node, "x", viewport.width, 0),
                    cats_svg__node_length(node, "y", viewport.height, 0));
    cats_svg__clip_shapes(svg, cr, cats_svg__link(svg, node), viewport, depth + 1);
  } else if (cats_svg__named(node, "g") || cats_svg__named(node, "clipPath")) {
    for (xmlNodePtr child = node->children; child && !svg->too_complex; child = child->next)
      cats_svg__clip_shapes(svg, cr, child, viewport, depth + 1);
  } else {
    cats_svg__shape(svg, cr, node, viewport, NULL);
  }
  cairo_restore(cr);
}

static void cats_svg__apply_clip(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr clip, CatsSvgViewport viewport,
                           cairo_path_t *path, guint depth)
{
  if (!cats_svg__named(clip, "clipPath")) return;
  g_autoptr(CatsSvgXmlString) units = xmlGetNoNsProp(clip, BAD_CAST "clipPathUnits");
  gboolean bounding_box = xmlStrEqual(units, BAD_CAST "objectBoundingBox");
  double x, y, right, bottom;
  if (bounding_box) cairo_path_extents(cr, &x, &y, &right, &bottom);
  cairo_new_path(cr);
  cairo_save(cr);
  if (!bounding_box || (path && right > x && bottom > y)) {
    if (bounding_box) {
      cairo_translate(cr, x, y);
      cairo_scale(cr, right - x, bottom - y);
      viewport = (CatsSvgViewport){1, 1};
    }
    cats_svg__clip_shapes(svg, cr, clip, viewport, depth + 1);
  }
  cairo_restore(cr);
  g_autoptr(CatsSvgXmlString) rule = xmlGetNoNsProp(clip, BAD_CAST "clip-rule");
  cairo_set_fill_rule(cr, xmlStrEqual(rule, BAD_CAST "evenodd") ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
  cairo_clip(cr);
  if (path) cairo_append_path(cr, path);
}

/* ---- filters (feGaussianBlur, feOffset, feFlood, feColorMatrix, feMerge, feBlend, feComposite, feDropShadow) ---- */
#define CATS_SVG__MAX_FX 48

static float cats_svg__to_linear(float c)
{
  return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static float cats_svg__to_srgb(float c)
{
  c = CLAMP(c, 0.f, 1.f);
  return c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1 / 2.4f) - 0.055f;
}

static void cats_svg__recolor(float *p, gsize n, gboolean to_linear)
{
  for (gsize i = 0; i < n; i++, p += 4) {
    float a = p[3];
    if (a <= 0) continue;
    for (int c = 0; c < 3; c++) {
      float v = CLAMP(p[c] / a, 0.f, 1.f);
      p[c] = (to_linear ? cats_svg__to_linear(v) : cats_svg__to_srgb(v)) * a;
    }
  }
}

static void cats_svg__blur_axis(const float *src, float *dst, int w, int h, gboolean horizontal, double sigma)
{
  if (sigma < 0.05) {
    memcpy(dst, src, (gsize)w * h * 4 * sizeof(float));
    return;
  }
  int radius = MIN((int)ceil(sigma * 3), 256);
  float kernel[513], sum = 0;
  for (int i = -radius; i <= radius; i++) sum += kernel[i + radius] = expf(-(float)(i * i) / (2 * (float)(sigma * sigma)));
  for (int i = 0; i <= 2 * radius; i++) kernel[i] /= sum;
  int outer = horizontal ? h : w, inner = horizontal ? w : h;
  gsize step = horizontal ? 4 : (gsize)w * 4, line = horizontal ? (gsize)w * 4 : 4;
  for (int o = 0; o < outer; o++) {
    for (int i = 0; i < inner; i++) {
      float acc[4] = {0, 0, 0, 0};
      for (int k = -radius; k <= radius; k++) {
        int j = i + k;
        if (j < 0 || j >= inner) continue;
        const float *s = src + o * line + j * step;
        float f = kernel[k + radius];
        for (int c = 0; c < 4; c++) acc[c] += s[c] * f;
      }
      memcpy(dst + o * line + i * step, acc, sizeof acc);
    }
  }
}

static float *cats_svg__blur(const float *src, int w, int h, double sx, double sy)
{
  gsize bytes = (gsize)w * h * 4 * sizeof(float);
  float *tmp = g_try_malloc(bytes), *out = g_try_malloc(bytes);
  if (!tmp || !out) {
    g_free(tmp);
    g_free(out);
    return NULL;
  }
  cats_svg__blur_axis(src, tmp, w, h, TRUE, sx);
  cats_svg__blur_axis(tmp, out, w, h, FALSE, sy);
  g_free(tmp);
  return out;
}

static float *cats_svg__shift(const float *src, int w, int h, int dx, int dy)
{
  float *out = g_try_malloc0((gsize)w * h * 4 * sizeof(float));
  if (!out) return NULL;
  for (int y = 0; y < h; y++) {
    int sy = y - dy;
    if (sy < 0 || sy >= h) continue;
    for (int x = 0; x < w; x++) {
      int sx = x - dx;
      if (sx < 0 || sx >= w) continue;
      memcpy(out + ((gsize)y * w + x) * 4, src + ((gsize)sy * w + sx) * 4, 4 * sizeof(float));
    }
  }
  return out;
}

static double cats_svg__fx_number(xmlNodePtr node, const char *key, double fallback)
{
  g_autoptr(CatsSvgXmlString) value = xmlGetNoNsProp(node, BAD_CAST key);
  const char *p = (const char *)value;
  double v;
  return p && cats_svg__number(&p, &v) ? v : fallback;
}

static void cats_svg__fx_pair(xmlNodePtr node, const char *key, double a, double *x, double *y)
{
  g_autoptr(CatsSvgXmlString) value = xmlGetNoNsProp(node, BAD_CAST key);
  const char *p = (const char *)value;
  *x = *y = a;
  if (p && cats_svg__number(&p, x)) {
    *y = *x;
    cats_svg__number(&p, y);
  }
}

/* Property from a presentation attribute or the style attribute (style wins). Free with g_free. */
static char *cats_svg__prop(xmlNodePtr node, const char *key)
{
  char *found = NULL;
  g_autoptr(CatsSvgXmlString) attr = xmlGetNoNsProp(node, BAD_CAST key);
  if (attr) found = g_strdup((const char *)attr);
  g_autoptr(CatsSvgXmlString) style = xmlGetNoNsProp(node, BAD_CAST "style");
  if (style) {
    g_auto(GStrv) parts = g_strsplit((const char *)style, ";", -1);
    for (char **e = parts; *e; e++) {
      char *v = strchr(*e, ':');
      if (!v) continue;
      *v++ = 0;
      if (!strcmp(g_strstrip(*e), key)) {
        g_free(found);
        found = g_strdup(g_strstrip(v));
      }
    }
  }
  return found;
}

static void cats_svg__fx_flood_color(xmlNodePtr node, gboolean linear, float out[4])
{
  CatsSvgColor color = {0, 0, 0, 1};
  g_autofree char *c = cats_svg__prop(node, "flood-color");
  g_autofree char *o = cats_svg__prop(node, "flood-opacity");
  if (c) cats_svg__color(c, &color);
  double a = color.alpha * cats_svg__opacity(o, 1);
  double rgb[3] = {color.red, color.green, color.blue};
  for (int i = 0; i < 3; i++) out[i] = (float)((linear ? cats_svg__to_linear((float)rgb[i]) : rgb[i]) * a);
  out[3] = (float)a;
}

typedef struct {
  float *img[CATS_SVG__MAX_FX + 4];
  char *name[CATS_SVG__MAX_FX + 4];
  int count;
} CatsSvgFxSet;

static float *cats_svg__fx_add(CatsSvgFxSet *set, float *img, const char *name)
{
  if (!img || set->count >= CATS_SVG__MAX_FX + 4) {
    g_free(img);
    return NULL;
  }
  set->img[set->count] = img;
  set->name[set->count++] = name ? g_strdup(name) : NULL;
  return img;
}

static const float *cats_svg__fx_input(CatsSvgFxSet *set, xmlNodePtr node, const char *key, const float *prev,
                                       const float *source, const float *alpha)
{
  g_autoptr(CatsSvgXmlString) value = xmlGetNoNsProp(node, BAD_CAST key);
  if (!value) return prev;
  if (xmlStrEqual(value, BAD_CAST "SourceGraphic")) return source;
  if (xmlStrEqual(value, BAD_CAST "SourceAlpha")) return alpha;
  for (int i = set->count - 1; i >= 0; i--) {
    if (set->name[i] && !strcmp(set->name[i], (const char *)value)) return set->img[i];
  }
  return prev;
}

static void cats_svg__over(float *dst, const float *top, gsize n)
{
  for (gsize i = 0; i < n; i++, dst += 4, top += 4) {
    float k = 1 - top[3];
    for (int c = 0; c < 4; c++) dst[c] = top[c] + dst[c] * k;
  }
}

static float *cats_svg__fx_composite(xmlNodePtr node, const float *a, const float *b, gsize n)
{
  float *out = g_try_malloc_n(n * 4, sizeof(float));
  if (!out) return NULL;
  g_autoptr(CatsSvgXmlString) op = xmlGetNoNsProp(node, BAD_CAST "operator");
  double k1 = cats_svg__fx_number(node, "k1", 0), k2 = cats_svg__fx_number(node, "k2", 0),
         k3 = cats_svg__fx_number(node, "k3", 0), k4 = cats_svg__fx_number(node, "k4", 0);
  const char *o = op ? (const char *)op : "over";
  for (gsize i = 0; i < n; i++) {
    const float *pa = a + i * 4, *pb = b + i * 4;
    float *po = out + i * 4;
    for (int c = 0; c < 4; c++) {
      float r;
      if (!strcmp(o, "in")) r = pa[c] * pb[3];
      else if (!strcmp(o, "out")) r = pa[c] * (1 - pb[3]);
      else if (!strcmp(o, "atop")) r = pa[c] * pb[3] + pb[c] * (1 - pa[3]);
      else if (!strcmp(o, "xor")) r = pa[c] * (1 - pb[3]) + pb[c] * (1 - pa[3]);
      else if (!strcmp(o, "arithmetic")) r = (float)(k1 * pa[c] * pb[c] + k2 * pa[c] + k3 * pb[c] + k4);
      else r = pa[c] + pb[c] * (1 - pa[3]);
      po[c] = r;
    }
    if (!strcmp(o, "arithmetic")) {
      po[3] = CLAMP(po[3], 0.f, 1.f);
      for (int c = 0; c < 3; c++) po[c] = CLAMP(po[c], 0.f, po[3]);
    }
  }
  return out;
}

static float *cats_svg__fx_blend(xmlNodePtr node, const float *a, const float *b, gsize n)
{
  float *out = g_try_malloc_n(n * 4, sizeof(float));
  if (!out) return NULL;
  g_autoptr(CatsSvgXmlString) mode = xmlGetNoNsProp(node, BAD_CAST "mode");
  const char *m = mode ? (const char *)mode : "normal";
  for (gsize i = 0; i < n; i++) {
    const float *pa = a + i * 4, *pb = b + i * 4;
    float *po = out + i * 4;
    for (int c = 0; c < 3; c++) {
      float ca = pa[c], cb = pb[c], qa = pa[3], qb = pb[3];
      if (!strcmp(m, "multiply")) po[c] = (1 - qa) * cb + (1 - qb) * ca + ca * cb;
      else if (!strcmp(m, "screen")) po[c] = cb + ca - ca * cb;
      else if (!strcmp(m, "darken")) po[c] = MIN((1 - qa) * cb + ca, (1 - qb) * ca + cb);
      else if (!strcmp(m, "lighten")) po[c] = MAX((1 - qa) * cb + ca, (1 - qb) * ca + cb);
      else po[c] = (1 - qa) * cb + ca;
    }
    po[3] = 1 - (1 - pa[3]) * (1 - pb[3]);
  }
  return out;
}

static float *cats_svg__fx_matrix(xmlNodePtr node, const float *src, gsize n)
{
  float *out = g_try_malloc_n(n * 4, sizeof(float));
  if (!out) return NULL;
  g_autoptr(CatsSvgXmlString) type = xmlGetNoNsProp(node, BAD_CAST "type");
  g_autoptr(CatsSvgXmlString) values = xmlGetNoNsProp(node, BAD_CAST "values");
  const char *t = type ? (const char *)type : "matrix";
  double m[20] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0};
  const char *p = (const char *)values;
  if (!strcmp(t, "matrix")) {
    double v[20];
    if (p && cats_svg__numbers(&p, v, 20)) memcpy(m, v, sizeof m);
  } else if (!strcmp(t, "saturate")) {
    double s = 1;
    if (p) cats_svg__number(&p, &s);
    double r[20] = {0.213 + 0.787 * s, 0.715 - 0.715 * s, 0.072 - 0.072 * s, 0, 0,
                    0.213 - 0.213 * s, 0.715 + 0.285 * s, 0.072 - 0.072 * s, 0, 0,
                    0.213 - 0.213 * s, 0.715 - 0.715 * s, 0.072 + 0.928 * s, 0, 0, 0, 0, 0, 1, 0};
    memcpy(m, r, sizeof m);
  } else if (!strcmp(t, "hueRotate")) {
    double d = 0;
    if (p) cats_svg__number(&p, &d);
    double cs = cos(d * G_PI / 180), sn = sin(d * G_PI / 180);
    double r[20] = {0.213 + cs * 0.787 - sn * 0.213, 0.715 - cs * 0.715 - sn * 0.715, 0.072 - cs * 0.072 + sn * 0.928, 0, 0,
                    0.213 - cs * 0.213 + sn * 0.143, 0.715 + cs * 0.285 + sn * 0.140, 0.072 - cs * 0.072 - sn * 0.283, 0, 0,
                    0.213 - cs * 0.213 - sn * 0.787, 0.715 - cs * 0.715 + sn * 0.715, 0.072 + cs * 0.928 + sn * 0.072, 0, 0,
                    0, 0, 0, 1, 0};
    memcpy(m, r, sizeof m);
  } else if (!strcmp(t, "luminanceToAlpha")) {
    double r[20] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.2125, 0.7154, 0.0721, 0, 0};
    memcpy(m, r, sizeof m);
  }
  for (gsize i = 0; i < n; i++) {
    const float *s = src + i * 4;
    float *o = out + i * 4;
    float a = s[3], c[4] = {0, 0, 0, a};
    if (a > 0) for (int k = 0; k < 3; k++) c[k] = s[k] / a;
    float res[4];
    for (int k = 0; k < 4; k++)
      res[k] = CLAMP((float)(m[k * 5] * c[0] + m[k * 5 + 1] * c[1] + m[k * 5 + 2] * c[2] + m[k * 5 + 3] * c[3] + m[k * 5 + 4]), 0.f, 1.f);
    for (int k = 0; k < 3; k++) o[k] = res[k] * res[3];
    o[3] = res[3];
  }
  return out;
}

typedef enum {
  CATS_SVG_TRANSFER_IDENTITY, CATS_SVG_TRANSFER_TABLE, CATS_SVG_TRANSFER_DISCRETE,
  CATS_SVG_TRANSFER_LINEAR, CATS_SVG_TRANSFER_GAMMA
} CatsSvgTransferType;

typedef struct {
  CatsSvgTransferType type;
  double scale, exponent, offset;
  double table[256];
  unsigned count;
} CatsSvgTransfer;

static float cats_svg__transfer_value(const CatsSvgTransfer *t, float v)
{
  double r = v;
  if (t->type == CATS_SVG_TRANSFER_LINEAR) r = v * t->scale + t->offset;
  else if (t->type == CATS_SVG_TRANSFER_GAMMA) r = t->scale * pow(v, t->exponent) + t->offset;
  else if (t->count && t->type == CATS_SVG_TRANSFER_TABLE) {
    double x = v * (t->count - 1);
    unsigned i = (unsigned)x;
    r = t->table[i];
    if (i + 1 < t->count) r += (x - i) * (t->table[i + 1] - r);
  } else if (t->count && t->type == CATS_SVG_TRANSFER_DISCRETE) {
    r = t->table[MIN((unsigned)(v * t->count), t->count - 1)];
  }
  return isnan(r) ? 0.f : (float)CLAMP(r, 0., 1.);
}

static float *cats_svg__fx_transfer(xmlNodePtr node, const float *src, gsize n)
{
  CatsSvgTransfer fn[4] = {0};
  for (xmlNodePtr child = node->children; child; child = child->next) {
    unsigned channel;
    if (cats_svg__named(child, "feFuncR")) channel = 0;
    else if (cats_svg__named(child, "feFuncG")) channel = 1;
    else if (cats_svg__named(child, "feFuncB")) channel = 2;
    else if (cats_svg__named(child, "feFuncA")) channel = 3;
    else continue;
    CatsSvgTransfer *t = &fn[channel];
    g_autoptr(CatsSvgXmlString) type = xmlGetNoNsProp(child, BAD_CAST "type");
    t->type = CATS_SVG_TRANSFER_IDENTITY;
    t->count = 0;
    if (xmlStrEqual(type, BAD_CAST "linear")) {
      t->type = CATS_SVG_TRANSFER_LINEAR;
      t->scale = cats_svg__fx_number(child, "slope", 1);
      t->offset = cats_svg__fx_number(child, "intercept", 0);
    } else if (xmlStrEqual(type, BAD_CAST "gamma")) {
      t->type = CATS_SVG_TRANSFER_GAMMA;
      t->scale = cats_svg__fx_number(child, "amplitude", 1);
      t->exponent = cats_svg__fx_number(child, "exponent", 1);
      t->offset = cats_svg__fx_number(child, "offset", 0);
    } else if (xmlStrEqual(type, BAD_CAST "table") || xmlStrEqual(type, BAD_CAST "discrete")) {
      t->type = xmlStrEqual(type, BAD_CAST "table") ? CATS_SVG_TRANSFER_TABLE : CATS_SVG_TRANSFER_DISCRETE;
      g_autoptr(CatsSvgXmlString) values = xmlGetNoNsProp(child, BAD_CAST "tableValues");
      const char *p = (const char *)values;
      while (p && t->count < G_N_ELEMENTS(t->table) && cats_svg__number(&p, &t->table[t->count]))
        t->count++;
      if (p && *g_strstrip((char *)p)) t->count = 0;
    }
  }
  float *out = g_try_malloc_n(n * 4, sizeof(float));
  if (!out) return NULL;
  for (gsize i = 0; i < n; i++) {
    const float *s = src + i * 4;
    float *d = out + i * 4;
    d[3] = cats_svg__transfer_value(&fn[3], CLAMP(s[3], 0.f, 1.f));
    for (unsigned c = 0; c < 3; c++) {
      float v = s[3] > 0 ? CLAMP(s[c] / s[3], 0.f, 1.f) : 0;
      d[c] = cats_svg__transfer_value(&fn[c], v) * d[3];
    }
  }
  return out;
}

/* Runs the filter on the current group surface, in place. */

/* ---- feTurbulence (reference algorithm of the SVG 1.1 specification) and feMorphology ---- */
#define CATS_SVG__BSIZE 0x100
#define CATS_SVG__BM 0xff
#define CATS_SVG__PERLIN_N 0x1000
typedef struct {
  int lattice[CATS_SVG__BSIZE + CATS_SVG__BSIZE + 2];
  double gradient[4][CATS_SVG__BSIZE + CATS_SVG__BSIZE + 2][2];
} CatsSvgTurb;

static long cats_svg__turb_random(long seed)
{
  long result = 16807 * (seed % 127773) - 2836 * (seed / 127773);
  return result <= 0 ? result + 2147483647 : result;
}

static void cats_svg__turb_init(CatsSvgTurb *t, long seed)
{
  int i, j, k;
  if (seed <= 0) seed = -(seed % 2147483646) + 1;
  if (seed > 2147483646) seed = 2147483646;
  for (k = 0; k < 4; k++)
    for (i = 0; i < CATS_SVG__BSIZE; i++) {
      t->lattice[i] = i;
      for (j = 0; j < 2; j++) {
        seed = cats_svg__turb_random(seed);
        t->gradient[k][i][j] = (double)((seed % (CATS_SVG__BSIZE + CATS_SVG__BSIZE)) - CATS_SVG__BSIZE) / CATS_SVG__BSIZE;
      }
      {
        double s = sqrt(t->gradient[k][i][0] * t->gradient[k][i][0] + t->gradient[k][i][1] * t->gradient[k][i][1]);
        if (s > 0) { t->gradient[k][i][0] /= s; t->gradient[k][i][1] /= s; }
      }
    }
  for (i = CATS_SVG__BSIZE - 1; i > 0; i--) {
    k = t->lattice[i];
    seed = cats_svg__turb_random(seed);
    j = (int)(seed % CATS_SVG__BSIZE);
    t->lattice[i] = t->lattice[j];
    t->lattice[j] = k;
  }
  for (i = 0; i < CATS_SVG__BSIZE + 2; i++) {
    t->lattice[CATS_SVG__BSIZE + i] = t->lattice[i];
    for (k = 0; k < 4; k++)
      for (j = 0; j < 2; j++) t->gradient[k][CATS_SVG__BSIZE + i][j] = t->gradient[k][i][j];
  }
}

static double cats_svg__turb_noise2(const CatsSvgTurb *t, int ch, double vx, double vy)
{
  double tx = vx + CATS_SVG__PERLIN_N, ty = vy + CATS_SVG__PERLIN_N, rx0, rx1, ry0, ry1, sx, sy, a, b, u, v;
  int bx0 = ((int)tx) & CATS_SVG__BM, bx1 = (bx0 + 1) & CATS_SVG__BM, by0 = ((int)ty) & CATS_SVG__BM, by1 = (by0 + 1) & CATS_SVG__BM;
  int i = t->lattice[bx0], j = t->lattice[bx1], b00 = t->lattice[i + by0], b10 = t->lattice[j + by0], b01 = t->lattice[i + by1], b11 = t->lattice[j + by1];
  rx0 = tx - (int)tx; rx1 = rx0 - 1; ry0 = ty - (int)ty; ry1 = ry0 - 1;
  sx = rx0 * rx0 * (3 - 2 * rx0); sy = ry0 * ry0 * (3 - 2 * ry0);
  u = rx0 * t->gradient[ch][b00][0] + ry0 * t->gradient[ch][b00][1];
  v = rx1 * t->gradient[ch][b10][0] + ry0 * t->gradient[ch][b10][1];
  a = u + sx * (v - u);
  u = rx0 * t->gradient[ch][b01][0] + ry1 * t->gradient[ch][b01][1];
  v = rx1 * t->gradient[ch][b11][0] + ry1 * t->gradient[ch][b11][1];
  b = u + sx * (v - u);
  return a + sy * (b - a);
}

static double cats_svg__turb_value(const CatsSvgTurb *t, int ch, double px, double py, double fx, double fy, int octaves, gboolean fractal)
{
  double sum = 0, ratio = 1;
  px *= fx; py *= fy;
  for (int o = 0; o < octaves; o++) {
    double n = cats_svg__turb_noise2(t, ch, px, py);
    sum += (fractal ? n : fabs(n)) / ratio;
    px *= 2; py *= 2; ratio *= 2;
  }
  return sum;
}

static float *cats_svg__fx_turbulence(xmlNodePtr c, const cairo_matrix_t *m, double ox, double oy, int w, int h)
{
  double fx, fy;
  int octaves = (int)cats_svg__fx_number(c, "numOctaves", 1);
  long seed = (long)lround(cats_svg__fx_number(c, "seed", 0));
  g_autoptr(CatsSvgXmlString) type = xmlGetNoNsProp(c, BAD_CAST "type");
  gboolean fractal = type && xmlStrEqual(type, BAD_CAST "fractalNoise");
  cairo_matrix_t inv = *m;
  cats_svg__fx_pair(c, "baseFrequency", 0, &fx, &fy);
  if (fx < 0 || fy < 0 || octaves < 0 || octaves > 16 || cairo_matrix_invert(&inv) != CAIRO_STATUS_SUCCESS) return NULL;
  CatsSvgTurb *t = g_try_new(CatsSvgTurb, 1);
  float *out = g_try_malloc_n((gsize)w * h * 4, sizeof(float));
  if (!t || !out) { g_free(t); g_free(out); return NULL; }
  cats_svg__turb_init(t, seed);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      double ux = x - ox, uy = y - oy;
      float *p = out + ((gsize)y * w + x) * 4;
      cairo_matrix_transform_point(&inv, &ux, &uy);
      for (int k = 0; k < 4; k++) {
        double v = cats_svg__turb_value(t, k, ux, uy, fx, fy, octaves, fractal);
        p[k] = (float)CLAMP(fractal ? (v + 1) / 2 : v, 0.0, 1.0);
      }
      for (int k = 0; k < 3; k++) p[k] *= p[3];
    }
  g_free(t);
  return out;
}

static float *cats_svg__fx_morphology(xmlNodePtr c, const float *in, int w, int h, double sx, double sy)
{
  double rx, ry;
  g_autoptr(CatsSvgXmlString) op = xmlGetNoNsProp(c, BAD_CAST "operator");
  gboolean dilate = op && xmlStrEqual(op, BAD_CAST "dilate");
  cats_svg__fx_pair(c, "radius", 0, &rx, &ry);
  if (rx < 0 || ry < 0) return NULL;
  int irx = (int)lround(rx * sx), iry = (int)lround(ry * sy);
  float *tmp = g_try_malloc_n((gsize)w * h * 4, sizeof(float)), *out = g_try_malloc_n((gsize)w * h * 4, sizeof(float));
  if (!tmp || !out) { g_free(tmp); g_free(out); return NULL; }
  for (int pass = 0; pass < 2; pass++) {
    const float *src = pass ? tmp : in;
    float *dst = pass ? out : tmp;
    int r = pass ? iry : irx;
    for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++)
        for (int k = 0; k < 4; k++) {
          float v = dilate ? 0.f : 1.f;
          for (int d = -r; d <= r; d++) {
            int xx = pass ? x : x + d, yy = pass ? y + d : y;
            float s = (xx < 0 || yy < 0 || xx >= w || yy >= h) ? 0.f : src[((gsize)yy * w + xx) * 4 + k];
            v = dilate ? MAX(v, s) : MIN(v, s);
          }
          dst[((gsize)y * w + x) * 4 + k] = v;
        }
  }
  g_free(tmp);
  return out;
}

static void cats_svg__apply_filter(cairo_t *cr, xmlNodePtr filter)
{
  cairo_surface_t *surface = cairo_get_group_target(cr);
  if (cairo_surface_get_type(surface) != CAIRO_SURFACE_TYPE_IMAGE ||
      cairo_image_surface_get_format(surface) != CAIRO_FORMAT_ARGB32) return;
  cairo_surface_flush(surface);
  int w = cairo_image_surface_get_width(surface), h = cairo_image_surface_get_height(surface);
  int stride = cairo_image_surface_get_stride(surface);
  guint8 *data = cairo_image_surface_get_data(surface);
  gsize n = (gsize)w * h;
  if (!n || n > 32u * 1024 * 1024) return;
  cairo_matrix_t m;
  cairo_get_matrix(cr, &m);
  double ox = 0, oy = 0;
  cairo_surface_get_device_offset(surface, &ox, &oy);
  double scale_x = hypot(m.xx, m.yx), scale_y = hypot(m.xy, m.yy);

  g_autofree char *space = cats_svg__prop(filter, "color-interpolation-filters");
  g_autoptr(CatsSvgXmlString) units = xmlGetNoNsProp(filter, BAD_CAST "filterUnits");
  g_autoptr(CatsSvgXmlString) fx = xmlGetNoNsProp(filter, BAD_CAST "x");
  g_autoptr(CatsSvgXmlString) fy = xmlGetNoNsProp(filter, BAD_CAST "y");
  g_autoptr(CatsSvgXmlString) fw = xmlGetNoNsProp(filter, BAD_CAST "width");
  g_autoptr(CatsSvgXmlString) fh = xmlGetNoNsProp(filter, BAD_CAST "height");
  gboolean linear = g_strcmp0(space, "sRGB") != 0;
  CatsSvgFxSet set = {0};
  float *source = g_try_malloc_n(n * 4, sizeof(float)), *alpha = g_try_malloc0(n * 4 * sizeof(float));
  if (!source || !alpha) goto done;
  int x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (int y = 0; y < h; y++) {
    const guint32 *row = (const guint32 *)(data + (gsize)y * stride);
    for (int x = 0; x < w; x++) {
      guint32 v = row[x];
      float *p = source + ((gsize)y * w + x) * 4;
      p[0] = ((v >> 16) & 255) / 255.f;
      p[1] = ((v >> 8) & 255) / 255.f;
      p[2] = (v & 255) / 255.f;
      p[3] = (v >> 24) / 255.f;
      alpha[((gsize)y * w + x) * 4 + 3] = p[3];
      if (v >> 24) {
        x0 = MIN(x0, x); x1 = MAX(x1, x); y0 = MIN(y0, y); y1 = MAX(y1, y);
      }
    }
  }
  if (x1 < 0) goto done;
  if (linear) cats_svg__recolor(source, n, TRUE);

  /* filter region */
  double rx0, ry0, rx1, ry1;
  if (xmlStrEqual(units, BAD_CAST "userSpaceOnUse") && fx && fy && fw && fh) {
    double v[4] = {cats_svg__fx_number(filter, "x", 0), cats_svg__fx_number(filter, "y", 0),
                   cats_svg__fx_number(filter, "width", 0), cats_svg__fx_number(filter, "height", 0)};
    double px[4] = {v[0], v[0] + v[2], v[0], v[0] + v[2]}, py[4] = {v[1], v[1], v[1] + v[3], v[1] + v[3]};
    rx0 = ry0 = 1e30; rx1 = ry1 = -1e30;
    for (int i = 0; i < 4; i++) {
      double dx = px[i], dy = py[i];
      cairo_matrix_transform_point(&m, &dx, &dy);
      dx += ox; dy += oy;
      rx0 = MIN(rx0, dx); rx1 = MAX(rx1, dx); ry0 = MIN(ry0, dy); ry1 = MAX(ry1, dy);
    }
  } else {
    double bw = x1 - x0 + 1, bh = y1 - y0 + 1;
    double fr[4] = {-0.1, -0.1, 1.2, 1.2};
    const xmlChar *attrs[4] = {fx, fy, fw, fh};
    for (int i = 0; i < 4; i++) {
      const char *p = (const char *)attrs[i];
      double v;
      if (p && cats_svg__number(&p, &v)) fr[i] = *p == '%' ? v / 100 : v;
    }
    rx0 = x0 + fr[0] * bw; ry0 = y0 + fr[1] * bh;
    rx1 = rx0 + fr[2] * bw; ry1 = ry0 + fr[3] * bh;
  }

  const float *prev = source;
  const float *last = source;
  int prims = 0;
  for (xmlNodePtr c = filter->children; c && prims < CATS_SVG__MAX_FX; c = c->next) {
    if (c->type != XML_ELEMENT_NODE || !g_str_has_prefix((const char *)c->name, "fe")) continue;
    prims++;
    const char *kind = (const char *)c->name + 2;
    g_autoptr(CatsSvgXmlString) result = xmlGetNoNsProp(c, BAD_CAST "result");
    const float *in = cats_svg__fx_input(&set, c, "in", prev, source, alpha);
    float *out = NULL;
    if (!strcmp(kind, "GaussianBlur")) {
      double sx, sy;
      cats_svg__fx_pair(c, "stdDeviation", 0, &sx, &sy);
      out = sx < 0 || sy < 0 ? NULL : cats_svg__blur(in, w, h, sx * scale_x, sy * scale_y);
    } else if (!strcmp(kind, "Offset")) {
      double dx = cats_svg__fx_number(c, "dx", 0), dy = cats_svg__fx_number(c, "dy", 0);
      double ddx = m.xx * dx + m.xy * dy, ddy = m.yx * dx + m.yy * dy;
      out = cats_svg__shift(in, w, h, (int)lround(ddx), (int)lround(ddy));
    } else if (!strcmp(kind, "Flood")) {
      float col[4];
      cats_svg__fx_flood_color(c, linear, col);
      out = g_try_malloc_n(n * 4, sizeof(float));
      for (gsize i = 0; out && i < n; i++) memcpy(out + i * 4, col, sizeof col);
    } else if (!strcmp(kind, "Turbulence")) {
      out = cats_svg__fx_turbulence(c, &m, ox, oy, w, h);
    } else if (!strcmp(kind, "Morphology")) {
      out = cats_svg__fx_morphology(c, in, w, h, scale_x, scale_y);
    } else if (!strcmp(kind, "Tile")) {
      out = g_try_malloc_n(n * 4, sizeof(float));
      if (out) memcpy(out, in, n * 4 * sizeof(float));
    } else if (!strcmp(kind, "ComponentTransfer")) {
      out = cats_svg__fx_transfer(c, in, n);
    } else if (!strcmp(kind, "ColorMatrix")) {
      out = cats_svg__fx_matrix(c, in, n);
    } else if (!strcmp(kind, "Composite")) {
      out = cats_svg__fx_composite(c, in, cats_svg__fx_input(&set, c, "in2", prev, source, alpha), n);
    } else if (!strcmp(kind, "Blend")) {
      out = cats_svg__fx_blend(c, in, cats_svg__fx_input(&set, c, "in2", prev, source, alpha), n);
    } else if (!strcmp(kind, "Merge")) {
      out = g_try_malloc0(n * 4 * sizeof(float));
      for (xmlNodePtr k = c->children; out && k; k = k->next) {
        if (!cats_svg__named(k, "feMergeNode")) continue;
        cats_svg__over(out, cats_svg__fx_input(&set, k, "in", prev, source, alpha), n);
      }
    } else if (!strcmp(kind, "DropShadow")) {
      double sx, sy, dx = cats_svg__fx_number(c, "dx", 2), dy = cats_svg__fx_number(c, "dy", 2);
      cats_svg__fx_pair(c, "stdDeviation", 2, &sx, &sy);
      float col[4];
      cats_svg__fx_flood_color(c, linear, col);
      float *sh = g_try_malloc_n(n * 4, sizeof(float));
      for (gsize i = 0; sh && i < n; i++)
        for (int k = 0; k < 4; k++) sh[i * 4 + k] = col[k] * in[i * 4 + 3];
      float *bl = sh ? cats_svg__blur(sh, w, h, sx * scale_x, sy * scale_y) : NULL;
      g_free(sh);
      float *mv = bl ? cats_svg__shift(bl, w, h, (int)lround(m.xx * dx + m.xy * dy), (int)lround(m.yx * dx + m.yy * dy)) : NULL;
      g_free(bl);
      if (mv) cats_svg__over(mv, in, n);
      out = mv;
    } else {
      out = g_try_malloc_n(n * 4, sizeof(float));
      if (out) memcpy(out, in, n * 4 * sizeof(float));
    }
    if (!out) goto done;
    cats_svg__fx_add(&set, out, (const char *)result);
    prev = last = out;
  }

  if (prims) {
    float *res = (float *)last;
    if (linear) cats_svg__recolor(res, n, FALSE);
    int ix0 = MAX(0, (int)floor(rx0 + 0.5)), iy0 = MAX(0, (int)floor(ry0 + 0.5));
    int ix1 = MIN(w, (int)floor(rx1 + 0.5)), iy1 = MIN(h, (int)floor(ry1 + 0.5));
    for (int y = 0; y < h; y++) {
      guint32 *row = (guint32 *)(data + (gsize)y * stride);
      for (int x = 0; x < w; x++) {
        if (x < ix0 || x >= ix1 || y < iy0 || y >= iy1) {
          row[x] = 0;
          continue;
        }
        const float *p = res + ((gsize)y * w + x) * 4;
        float a = CLAMP(p[3], 0.f, 1.f);
        guint ia = (guint)(a * 255 + 0.5f);
        guint c[3];
        for (int k = 0; k < 3; k++) c[k] = MIN((guint)(CLAMP(p[k], 0.f, a) * 255 + 0.5f), ia);
        row[x] = (ia << 24) | (c[0] << 16) | (c[1] << 8) | c[2];
      }
    }
    cairo_surface_mark_dirty(surface);
  }
done:
  g_free(source);
  g_free(alpha);
  for (int i = 0; i < set.count; i++) {
    g_free(set.img[i]);
    g_free(set.name[i]);
  }
}

static void cats_svg__paint_path(CatsSvgDocument *svg, cairo_t *cr, const CatsSvgStyle *style, CatsSvgViewport viewport, guint depth)
{
  cairo_set_fill_rule(cr, style->fill_rule);
  if (cats_svg__source(svg, cr, &style->fill, viewport, style->color, style->fill_alpha, depth)) cairo_fill_preserve(cr);
  if (style->stroke_width && cats_svg__source(svg, cr, &style->stroke, viewport, style->color, style->stroke_alpha, depth)) {
    cairo_set_line_width(cr, style->stroke_width);
    cairo_set_line_cap(cr, style->cap);
    cairo_set_line_join(cr, style->join);
    cairo_set_miter_limit(cr, style->miter_limit);
    cairo_set_dash(cr, style->dash, style->dash_count, style->dash_offset);
    cairo_stroke(cr);
  }
  cairo_new_path(cr);
}

static double cats_svg__marker_angle(const char *orient, double tangent, gboolean start)
{
  if (!orient) return 0;
  if (!strcmp(orient, "auto")) return tangent;
  if (!strcmp(orient, "auto-start-reverse")) return start ? tangent + G_PI : tangent;
  double value;
  if (!cats_svg__number(&orient, &value)) return 0;
  orient += strspn(orient, " \t\r\n");
  if (!*orient || !strcmp(orient, "deg")) return fmod(value, 360) * (G_PI / 180);
  if (!strcmp(orient, "rad")) return fmod(value, 2 * G_PI);
  if (!strcmp(orient, "grad")) return fmod(value, 400) * (G_PI / 200);
  if (!strcmp(orient, "turn")) return fmod(value, 1) * (2 * G_PI);
  return 0;
}

static double cats_svg__marker_ref(xmlNodePtr node, const char *key, double origin, double size,
                                   const char *low, const char *high)
{
  g_autoptr(CatsSvgXmlString) value = xmlGetNoNsProp(node, BAD_CAST key);
  char *text = value ? g_strstrip((char *)value) : NULL;
  double coordinate;
  if (!text) return 0;
  if (!strcmp(text, low)) return origin;
  if (!strcmp(text, high)) return origin + size;
  if (!strcmp(text, "center")) return origin + size / 2;
  return cats_svg__length(text, size, &coordinate) ? coordinate : 0;
}

static void cats_svg__render_marker(CatsSvgDocument *svg, cairo_t *cr, CatsSvgContextPaint *context,
                                   xmlNodePtr node, const CatsSvgVertex *v, double tangent,
                                   gboolean start, guint depth)
{
  if (!cats_svg__named(node, "marker") || !cats_svg__element(node)) return;
  for (const CatsSvgContextPaint *active = context->parent; active; active = active->parent)
    if (active->marker == node) return;
  if (!cats_svg__charge_node(svg, depth)) return;

  CatsSvgViewport viewport = context->viewport;
  double w = cats_svg__node_length(node, "markerWidth", viewport.width, 3);
  double h = cats_svg__node_length(node, "markerHeight", viewport.height, 3);
  g_autoptr(CatsSvgXmlString) units = xmlGetNoNsProp(node, BAD_CAST "markerUnits");
  double scale = xmlStrEqual(units, BAD_CAST "userSpaceOnUse") ? 1 : context->style->stroke_width;
  if (!(w > 0 && h > 0 && scale > 0)) return;
  g_autoptr(CatsSvgXmlString) orient = xmlGetNoNsProp(node, BAD_CAST "orient");
  double angle = cats_svg__marker_angle(orient ? g_strstrip((char *)orient) : NULL, tangent, start);

  double box[4] = {0, 0, w, h};
  cairo_matrix_t view;
  cairo_matrix_init_identity(&view);
  if (cats_svg__view_box(node, box)) {
    g_autoptr(CatsSvgXmlString) aspect = xmlGetNoNsProp(node, BAD_CAST "preserveAspectRatio");
    view = cats_svg__fit_matrix((const char *)aspect, w, h, box);
  } else {
    box[0] = box[1] = 0;
    box[2] = w;
    box[3] = h;
  }
  viewport = (CatsSvgViewport){box[2], box[3]};
  double x = cats_svg__marker_ref(node, "refX", box[0], box[2], "left", "right");
  double y = cats_svg__marker_ref(node, "refY", box[1], box[3], "top", "bottom");
  cairo_matrix_transform_point(&view, &x, &y);
  CatsSvgStyle style = cats_svg__definition_style(svg, node, viewport);

  cairo_save(cr);
  cairo_translate(cr, v->x, v->y);
  cairo_rotate(cr, angle);
  cairo_scale(cr, scale, scale);
  cairo_translate(cr, -x, -y);
  if (!style.overflow_visible) {
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_clip(cr);
  }
  cairo_transform(cr, &view);
  context->marker = node;
  svg->context_paint = context;
  for (xmlNodePtr child = node->children; child && !svg->too_complex; child = child->next)
    cats_svg__render_node(svg, cr, child, &style, viewport, depth + 1, FALSE);
  svg->context_paint = context->parent;
  cairo_restore(cr);
}

static void cats_svg__draw_markers(CatsSvgDocument *svg, cairo_t *cr, GArray *vertices,
                                  CatsSvgContextPaint *context, guint depth)
{
  CatsSvgVertex *v = (CatsSvgVertex *)vertices->data;
  guint first = vertices->len, last = first;
  for (guint i = 1; i < vertices->len; i++) {
    if (v[i].start) continue;
    if (first == vertices->len) first = i - 1;
    last = i;
  }
  for (guint begin = 0, end; begin < vertices->len && !svg->too_complex; begin = end) {
    end = begin + 1;
    while (end < vertices->len && !v[end].start) end++;
    const gboolean closed = v[end - 1].closed;
    double forward = NAN, backward = NAN;
    for (guint i = begin; i < end && isnan(forward); i++) forward = v[i].outgoing;
    if (closed) {
      for (guint i = end; i > begin && isnan(backward); i--) backward = v[i - 1].incoming;
    }
    for (guint i = begin, next = begin; i < end && !svg->too_complex; i++) {
      if (!isnan(v[i].incoming)) backward = v[i].incoming;
      if (next < i) next = i;
      while (next < end && isnan(v[next].outgoing)) next++;
      double out = next < end ? v[next].outgoing : closed ? forward : NAN;
      double angle = 0;
      if (!isnan(backward)) angle = backward;
      if (!isnan(out)) angle = isnan(backward) ? out : backward + remainder(out - backward, 2 * G_PI) / 2;
      guint kind = i == first ? 0 : i == last ? 2 : 1;
      cats_svg__render_marker(svg, cr, context, context->style->markers[kind], &v[i], angle, kind == 0, depth);
    }
  }
}

typedef struct {
  double x, y, dy;
  gboolean leading, pending_space;
} CatsSvgTextPosition;

static char *cats_svg__collapse(const char *in, CatsSvgTextPosition *pos, gboolean on_path)
{
  GString *out = g_string_new(NULL);
  for (const char *p = in; *p; p++) {
    if (g_ascii_isspace(*p)) {
      if (pos->leading) continue;
      if (on_path) pos->pending_space = TRUE;
      else if (!out->len || out->str[out->len - 1] != ' ') g_string_append_c(out, ' ');
    } else {
      if (on_path && pos->pending_space) g_string_append_c(out, ' ');
      pos->pending_space = FALSE;
      g_string_append_c(out, *p);
      pos->leading = FALSE;
    }
  }
  return g_string_free(out, FALSE);
}

typedef struct {
  double x, y, dx, dy, length, end;
} CatsSvgTextSegment;

typedef struct {
  GArray *segments;
  double length, offset;
  int anchor;
  gboolean closed, reverse;
} CatsSvgTextPath;

static gboolean cats_svg__text_path_geometry(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node,
                                            CatsSvgViewport viewport, CatsSvgTextPath *path)
{
  g_autoptr(CatsSvgXmlString) inline_path = xmlGetNoNsProp(node, BAD_CAST "path");
  xmlNodePtr target = inline_path ? NULL : cats_svg__link(svg, node);
  if (!inline_path && (!target || !cats_svg__element(target))) return FALSE;
  cairo_surface_t *surface = cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, NULL);
  cairo_t *geometry = cairo_create(surface);
  cairo_surface_destroy(surface);
  cairo_matrix_t device;
  cairo_get_matrix(cr, &device);
  device.x0 = device.y0 = 0;
  cairo_set_matrix(geometry, &device);
  cairo_set_tolerance(geometry, 0.025);
  if (inline_path) {
    cats_svg__path(geometry, (const char *)inline_path, &svg->segments, NULL);
    if (!svg->segments) svg->too_complex = TRUE;
  } else {
    g_autoptr(CatsSvgXmlString) transform = xmlGetNoNsProp(target, BAD_CAST "transform");
    cairo_matrix_t matrix;
    cats_svg__transform(&matrix, (const char *)transform);
    cairo_transform(geometry, &matrix);
    cats_svg__shape(svg, geometry, target, viewport, NULL);
    cairo_set_matrix(geometry, &device);
  }
  cairo_path_t *flat = cairo_copy_path_flat(geometry);
  cairo_destroy(geometry);
  double x = 0, y = 0, first_x = 0, first_y = 0;
  guint subpaths = 0;
  gboolean new_subpath = TRUE;
  for (int i = 0; flat->status == CAIRO_STATUS_SUCCESS && i < flat->num_data && !svg->too_complex;) {
    const cairo_path_data_t *part = flat->data + i;
    i += part->header.length;
    if (part->header.type == CAIRO_PATH_MOVE_TO) {
      x = first_x = part[1].point.x;
      y = first_y = part[1].point.y;
      new_subpath = TRUE;
      continue;
    }
    gboolean close = part->header.type == CAIRO_PATH_CLOSE_PATH;
    if (!close && part->header.type != CAIRO_PATH_LINE_TO) continue;
    double ex = close ? first_x : part[1].point.x, ey = close ? first_y : part[1].point.y;
    double dx = ex - x, dy = ey - y, length = hypot(dx, dy);
    if (length > 0) {
      if (!svg->segments) { svg->too_complex = TRUE; break; }
      svg->segments--;
      if (new_subpath) subpaths++;
      new_subpath = FALSE;
      CatsSvgTextSegment segment = {x, y, dx, dy, length, path->length + length};
      path->length = segment.end;
      g_array_append_val(path->segments, segment);
    }
    path->closed = close;
    x = ex;
    y = ey;
  }
  cairo_path_destroy(flat);
  if (!path->segments->len || svg->too_complex) return FALSE;
  path->closed = path->closed && subpaths == 1;
  g_autoptr(CatsSvgXmlString) offset = xmlGetNoNsProp(node, BAD_CAST "startOffset");
  g_autoptr(CatsSvgXmlString) side = xmlGetNoNsProp(node, BAD_CAST "side");
  path->reverse = xmlStrEqual(side, BAD_CAST "right");
  double authored_length = target ? cats_svg__node_length(target, "pathLength", 0, 0) : 0;
  if (cats_svg__length((const char *)offset, path->length, &path->offset) &&
      authored_length > 0 && !strchr((const char *)offset, '%'))
    path->offset *= path->length / authored_length;
  return isfinite(path->offset);
}

static void cats_svg__text_path_point(const CatsSvgTextPath *path, double distance,
                                      double *x, double *y, double *angle)
{
  if (path->closed) {
    distance = fmod(distance, path->length);
    if (distance < 0) distance += path->length;
  }
  if (path->reverse) distance = path->length - distance;
  const CatsSvgTextSegment *segments = (const CatsSvgTextSegment *)path->segments->data;
  guint lo = 0, hi = path->segments->len - 1;
  while (lo < hi) {
    guint mid = lo + (hi - lo) / 2;
    if (distance <= segments[mid].end) hi = mid;
    else lo = mid + 1;
  }
  const CatsSvgTextSegment *seg = &segments[lo];
  double fraction = (distance - (seg->end - seg->length)) / seg->length;
  *x = seg->x + seg->dx * fraction;
  *y = seg->y + seg->dy * fraction;
  if (angle) *angle = atan2(seg->dy, seg->dx) + (path->reverse ? G_PI : 0);
}

static gboolean cats_svg__text_path_visible(const CatsSvgTextPath *path, double distance)
{
  if (!path->closed) return distance + path->offset >= 0 && distance + path->offset <= path->length;
  if (path->anchor < 0) return distance >= 0 && distance <= path->length;
  if (path->anchor > 0) return distance >= -path->length && distance <= 0;
  return fabs(distance) <= path->length / 2;
}

static void cats_svg__text_path_glyphs(CatsSvgDocument *svg, cairo_t *cr, const CatsSvgStyle *style,
                                     CatsSvgViewport viewport, const CatsSvgTextPath *path,
                                     const char *text, double x, double y, double advance, guint depth)
{
  cairo_scaled_font_t *font = cairo_get_scaled_font(cr);
  cairo_glyph_t *glyphs = NULL;
  int count = 0;
  if (cairo_scaled_font_text_to_glyphs(font, 0, 0, text, -1, &glyphs, &count, NULL, NULL, NULL) !=
      CAIRO_STATUS_SUCCESS) return;
  if ((guint)count > svg->segments) {
    svg->too_complex = TRUE;
    cairo_glyph_free(glyphs);
    return;
  }
  svg->segments -= (guint)count;
  cairo_new_path(cr);
  for (int i = 0; i < count; i++) {
    double width = (i + 1 < count ? glyphs[i + 1].x : advance) - glyphs[i].x;
    double mid = x + glyphs[i].x + width / 2;
    if (!cats_svg__text_path_visible(path, mid)) continue;
    double gx, gy, angle;
    cats_svg__text_path_point(path, path->offset + mid, &gx, &gy, &angle);
    cairo_glyph_t glyph = {glyphs[i].index, -width / 2, y + glyphs[i].y};
    cairo_save(cr);
    cairo_translate(cr, gx, gy);
    cairo_rotate(cr, angle);
    cairo_glyph_path(cr, &glyph, 1);
    cairo_restore(cr);
  }
  cairo_glyph_free(glyphs);
  cats_svg__paint_path(svg, cr, style, viewport, depth);
}

static void cats_svg__text_on_path(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node,
                                  const CatsSvgStyle *style, CatsSvgViewport viewport,
                                  CatsSvgTextPosition *pos, guint depth);

static void cats_svg__text_run(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node, const CatsSvgStyle *style,
                               CatsSvgViewport viewport, CatsSvgTextPosition *pos,
                               gboolean draw, guint depth, guint nesting, const CatsSvgTextPath *path)
{
  if (nesting > 16 || depth >= CATS_SVG__MAX_DEPTH) return;
  for (xmlNodePtr child = node->children; child && !svg->too_complex; child = child->next) {
    if (child->type == XML_TEXT_NODE || child->type == XML_CDATA_SECTION_NODE) {
      g_autofree char *text = cats_svg__collapse((const char *)child->content, pos, path != NULL);
      if (!*text) continue;
      cairo_select_font_face(cr, *style->family ? style->family : "sans",
                             style->italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                             style->bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
      cairo_set_font_size(cr, style->font_size);
      cairo_text_extents_t ext;
      cairo_text_extents(cr, text, &ext);
      if (draw && style->visible && path) {
        cats_svg__text_path_glyphs(svg, cr, style, viewport, path, text, pos->x, pos->y, ext.x_advance, depth);
      } else if (draw && style->visible) {
        cairo_new_path(cr);
        cairo_move_to(cr, pos->x, pos->y);
        cairo_text_path(cr, text);
        cats_svg__paint_path(svg, cr, style, viewport, depth);
      }
      pos->x += ext.x_advance;
    } else if (!path && cats_svg__named(child, "textPath") && cats_svg__element(child)) {
      if (!draw) return;
      CatsSvgStyle st = cats_svg__style(svg, style, child, viewport);
      if (st.display && st.opacity > 0) cats_svg__text_on_path(svg, cr, child, &st, viewport, pos, depth + 1);
    } else if (cats_svg__element(child) && (cats_svg__named(child, "tspan") || cats_svg__named(child, "a"))) {
      CatsSvgStyle st = cats_svg__style(svg, style, child, viewport);
      if (!st.display) continue;
      double dy = cats_svg__node_length(child, "dy", viewport.height, 0);
      pos->x = cats_svg__node_length(child, "x", viewport.width, pos->x)
             + cats_svg__node_length(child, "dx", viewport.width, 0);
      if (!path) pos->y = cats_svg__node_length(child, "y", viewport.height, pos->y);
      pos->y += dy;
      if (pos->leading) pos->dy += dy;
      cats_svg__text_run(svg, cr, child, &st, viewport, pos, draw, depth + 1, nesting + 1, path);
    }
  }
}

static void cats_svg__text_on_path(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node,
                                  const CatsSvgStyle *style, CatsSvgViewport viewport,
                                  CatsSvgTextPosition *pos, guint depth)
{
  g_autoptr(GArray) segments = g_array_new(FALSE, FALSE, sizeof(CatsSvgTextSegment));
  CatsSvgTextPath path = {.segments = segments, .anchor = style->anchor};
  if (!cats_svg__text_path_geometry(svg, cr, node, viewport, &path)) return;
  gboolean group = style->opacity < 1;
  if (group && svg->pixels > 32 * (gsize)1024 * 1024 - svg->group_pixels) { svg->too_complex = TRUE; return; }
  cairo_save(cr);
  cairo_font_options_t *options = cairo_font_options_create();
  cairo_get_font_options(cr, options);
  cairo_font_options_set_hint_metrics(options, CAIRO_HINT_METRICS_OFF);
  cairo_set_font_options(cr, options);
  cairo_font_options_destroy(options);
  CatsSvgTextPosition local = {.x = pos->leading ? pos->x : 0, .y = pos->leading ? pos->dy : 0, .leading = TRUE};
  if (style->anchor >= 0) {
    CatsSvgTextPosition measured = local;
    cats_svg__text_run(svg, cr, node, style, viewport, &measured, FALSE, depth, 0, &path);
    local.x -= (measured.x - local.x) * (style->anchor ? 1 : .5);
  }
  if (group) {
    svg->group_pixels += svg->pixels;
    cairo_push_group(cr);
  }
  cats_svg__text_run(svg, cr, node, style, viewport, &local, TRUE, depth, 0, &path);
  if (group) {
    cairo_pop_group_to_source(cr);
    cairo_paint_with_alpha(cr, style->opacity);
    svg->group_pixels -= svg->pixels;
  }
  cairo_restore(cr);
  cats_svg__text_path_point(&path, path.closed ? path.offset : path.length, &pos->x, &pos->y, NULL);
  pos->leading = pos->leading && local.leading;
}

static void cats_svg__text(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node, const CatsSvgStyle *style,
                           CatsSvgViewport viewport, guint depth)
{
  CatsSvgTextPosition pos = {.leading = TRUE};
  pos.x = cats_svg__node_length(node, "x", viewport.width, 0) + cats_svg__node_length(node, "dx", viewport.width, 0);
  pos.dy = cats_svg__node_length(node, "dy", viewport.height, 0);
  pos.y = cats_svg__node_length(node, "y", viewport.height, 0) + pos.dy;
  if (style->anchor >= 0) {
    CatsSvgTextPosition measured = pos;
    cats_svg__text_run(svg, cr, node, style, viewport, &measured, FALSE, depth, 0, NULL);
    if (!measured.leading) pos.x -= (measured.x - pos.x) * (style->anchor ? 1 : 0.5);
  }
  cats_svg__text_run(svg, cr, node, style, viewport, &pos, TRUE, depth, 0, NULL);
}

typedef struct {
  const guint8 *data;
  gsize remain;
} CatsSvgPngStream;

static cairo_status_t cats_svg__png_read(void *opaque, unsigned char *out, unsigned int n)
{
  CatsSvgPngStream *stream = opaque;
  if (n > stream->remain) return CAIRO_STATUS_READ_ERROR;
  memcpy(out, stream->data, n);
  stream->data += n;
  stream->remain -= n;
  return CAIRO_STATUS_SUCCESS;
}

static void cats_svg__image(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node, CatsSvgViewport viewport)
{
  static const char prefix[] = "data:image/png;base64,";
  g_autoptr(CatsSvgXmlString) href = xmlGetNoNsProp(node, BAD_CAST "href");
  if (!href) href = xmlGetNsProp(node, BAD_CAST "href", BAD_CAST CATS_SVG__XLINK_NAMESPACE);
  if (!href || !g_str_has_prefix((const char *)href, prefix)) return;
  gsize len;
  g_autofree guint8 *data = g_base64_decode((const char *)href + sizeof prefix - 1, &len);
  if (len < 24 || memcmp(data, "\211PNG\r\n\032\n\0\0\0\rIHDR", 16)) return;
  guint32 pw, ph;
  memcpy(&pw, data + 16, 4); pw = GUINT32_FROM_BE(pw);
  memcpy(&ph, data + 20, 4); ph = GUINT32_FROM_BE(ph);
  if (!pw || !ph || (guint64)pw * ph > 32 * (gsize)1024 * 1024 - svg->group_pixels) return;
  double x = cats_svg__node_length(node, "x", viewport.width, 0);
  double y = cats_svg__node_length(node, "y", viewport.height, 0);
  double w = cats_svg__node_length(node, "width", viewport.width, pw);
  double h = cats_svg__node_length(node, "height", viewport.height, ph);
  if (!(w > 0 && h > 0)) return;
  svg->group_pixels += (gsize)pw * ph;
  CatsSvgPngStream stream = {data, len};
  cairo_surface_t *image = cairo_image_surface_create_from_png_stream(cats_svg__png_read, &stream);
  if (cairo_surface_status(image) == CAIRO_STATUS_SUCCESS) {
    const double box[4] = {0, 0, pw, ph};
    cairo_save(cr);
    cairo_translate(cr, x, y);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_clip(cr);
    g_autoptr(CatsSvgXmlString) aspect = xmlGetNoNsProp(node, BAD_CAST "preserveAspectRatio");
    cats_svg__fit(cr, (const char *)aspect, w, h, box);
    cairo_set_source_surface(cr, image, 0, 0);
    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
    cairo_rectangle(cr, 0, 0, pw, ph);
    cairo_fill(cr);
    cairo_restore(cr);
  }
  cairo_surface_destroy(image);
}

static void cats_svg__render_node(CatsSvgDocument *svg, cairo_t *cr, xmlNodePtr node, const CatsSvgStyle *parent,
                            CatsSvgViewport viewport, guint depth, gboolean instance)
{
  if (!node || !cats_svg__element(node) || !cats_svg__charge_node(svg, depth)) return;
  const char *name = (const char *)node->name;
  gboolean container = !strcmp(name, "g") || !strcmp(name, "svg") || !strcmp(name, "a") ||
                       (instance && !strcmp(name, "symbol"));
  gboolean use = !strcmp(name, "use");
  gboolean text = !strcmp(name, "text");
  gboolean image = !strcmp(name, "image");
  CatsSvgStyle style = cats_svg__style(svg, parent, node, viewport);
  if (!style.display || style.opacity <= 0) return;
  g_autoptr(CatsSvgXmlString) transform = xmlGetNoNsProp(node, BAD_CAST "transform");
  cairo_matrix_t matrix;
  cats_svg__transform(&matrix, (const char *)transform);
  cairo_save(cr);
  cairo_transform(cr, &matrix);

  if (depth && (!strcmp(name, "svg") || (instance && !strcmp(name, "symbol")))) {
    double x = cats_svg__node_length(node, "x", viewport.width, 0);
    double y = cats_svg__node_length(node, "y", viewport.height, 0);
    double w = cats_svg__node_length(node, "width", viewport.width, viewport.width);
    double h = cats_svg__node_length(node, "height", viewport.height, viewport.height);
    if (!(w > 0 && h > 0)) {
      cairo_restore(cr);
      return;
    }
    cairo_translate(cr, x, y);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_clip(cr);
    viewport = cats_svg__apply_view_box(cr, node, w, h);
  }

  cairo_new_path(cr);
  g_autoptr(GArray) vertices = NULL;
  if (style.visible && (style.markers[0] || style.markers[1] || style.markers[2]) &&
      (!strcmp(name, "path") || !strcmp(name, "line") || !strcmp(name, "polyline") || !strcmp(name, "polygon")))
    vertices = g_array_new(FALSE, FALSE, sizeof(CatsSvgVertex));
  gboolean shape = style.visible && !container && !use && cats_svg__shape(svg, cr, node, viewport, vertices);
  if (!shape && !container && !use && !text && !image) {
    cairo_restore(cr);
    return;
  }
  if (style.clip) {
    cairo_path_t *path = shape ? cairo_copy_path(cr) : NULL;
    cats_svg__apply_clip(svg, cr, style.clip, viewport, path, depth);
    if (path) cairo_path_destroy(path);
  }
  if (style.mask && !cats_svg__named(style.mask, "mask")) style.mask = NULL;
  if (style.filter && !cats_svg__named(style.filter, "filter")) style.filter = NULL;
  gboolean group = style.opacity < 1 || style.mask || style.filter;
  if (group) {
    if (svg->pixels > 32 * (gsize)1024 * 1024 - svg->group_pixels) {
      svg->too_complex = TRUE;
      cairo_new_path(cr);
      cairo_restore(cr);
      return;
    }
    svg->group_pixels += svg->pixels;
    cairo_push_group(cr);
  }

  if (shape) {
    CatsSvgContextPaint context = {.parent = svg->context_paint, .style = &style, .viewport = viewport};
    gboolean has_markers = vertices && vertices->len;
    if (has_markers) {
      cairo_get_matrix(cr, &context.matrix);
      cairo_path_extents(cr, &context.left, &context.top, &context.right, &context.bottom);
    }
    cats_svg__paint_path(svg, cr, &style, viewport, depth);
    if (has_markers) cats_svg__draw_markers(svg, cr, vertices, &context, depth + 1);
  } else if (text) {
    cats_svg__text(svg, cr, node, &style, viewport, depth);
  } else if (image) {
    if (style.visible) cats_svg__image(svg, cr, node, viewport);
  } else if (use) {
    xmlNodePtr target = cats_svg__link(svg, node);
    cairo_translate(cr, cats_svg__node_length(node, "x", viewport.width, 0),
                    cats_svg__node_length(node, "y", viewport.height, 0));
    if (cats_svg__named(target, "symbol") || cats_svg__named(target, "svg")) {
      viewport.width = cats_svg__node_length(node, "width", viewport.width, viewport.width);
      viewport.height = cats_svg__node_length(node, "height", viewport.height, viewport.height);
    }
    cats_svg__render_node(svg, cr, target, &style, viewport, depth + 1, TRUE);
  } else {
    for (xmlNodePtr child = node->children; child && !svg->too_complex; child = child->next)
      cats_svg__render_node(svg, cr, child, &style, viewport, depth + 1, FALSE);
  }
  if (group) {
    if (style.filter) cats_svg__apply_filter(cr, style.filter);
    cairo_pattern_t *content = cairo_pop_group(cr);
    cairo_pattern_t *mask = NULL;
    if (style.mask && svg->pixels <= 32 * (gsize)1024 * 1024 - svg->group_pixels) {
      svg->group_pixels += svg->pixels;
      cairo_push_group(cr);
      for (xmlNodePtr child = style.mask->children; child && !svg->too_complex; child = child->next)
        cats_svg__render_node(svg, cr, child, parent, viewport, depth + 1, FALSE);
      cairo_surface_t *ms = cairo_get_group_target(cr);
      if (cairo_surface_get_type(ms) == CAIRO_SURFACE_TYPE_IMAGE &&
          cairo_image_surface_get_format(ms) == CAIRO_FORMAT_ARGB32) {
        cairo_surface_flush(ms);
        int mw = cairo_image_surface_get_width(ms), mh = cairo_image_surface_get_height(ms);
        int mstride = cairo_image_surface_get_stride(ms);
        guint8 *md = cairo_image_surface_get_data(ms);
        for (int y = 0; y < mh; y++) {
          guint32 *row = (guint32 *)(md + (gsize)y * mstride);
          for (int x = 0; x < mw; x++) {
            guint32 v = row[x];
            double l = 0.2125 * ((v >> 16) & 255) + 0.7154 * ((v >> 8) & 255) + 0.0721 * (v & 255);
            row[x] = (guint32)CLAMP(l * style.opacity + 0.5, 0, 255) << 24;
          }
        }
        cairo_surface_mark_dirty(ms);
      }
      mask = cairo_pop_group(cr);
      svg->group_pixels -= svg->pixels;
    }
    cairo_set_source(cr, content);
    if (mask) cairo_mask(cr, mask);
    else cairo_paint_with_alpha(cr, style.mask ? 0 : style.opacity);
    cairo_pattern_destroy(content);
    if (mask) cairo_pattern_destroy(mask);
    svg->group_pixels -= svg->pixels;
  }
  cairo_restore(cr);
}

static gboolean cats_svg__collect_ids(CatsSvgDocument *svg, xmlNodePtr node, guint *budget, guint depth)
{
  if (!cats_svg__element(node)) return TRUE;
  if (!*budget || depth >= CATS_SVG__MAX_DEPTH) return FALSE;
  (*budget)--;
  xmlChar *id = xmlGetNoNsProp(node, BAD_CAST "id");
  if (id && *id && !g_hash_table_contains(svg->ids, id)) g_hash_table_insert(svg->ids, id, node);
  else if (id) xmlFree(id);
  for (xmlNodePtr child = node->children; child; child = child->next) {
    if (!cats_svg__collect_ids(svg, child, budget, depth + 1)) return FALSE;
  }
  return TRUE;
}

static inline CatsSvg *cats_svg_open(const guint8 *data, gsize size, GError **error)
{
  xmlDocPtr doc = cats_svg__read_document(data, size, error);
  if (!doc) return NULL;
  CatsSvg *svg = g_try_new(CatsSvg, 1);
  if (!svg) {
    xmlFreeDoc(doc);
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_LIMIT, "Cannot allocate SVG document");
    return NULL;
  }
  svg->doc = doc;
  cats_svg__intrinsic_size(xmlDocGetRootElement(doc), &svg->width, &svg->height);
  return svg;
}

static inline void cats_svg_size(const CatsSvg *svg, double *width, double *height)
{
  if (width) *width = svg->width;
  if (height) *height = svg->height;
}

static inline void cats_svg_free(CatsSvg *svg)
{
  if (svg) {
    xmlFreeDoc(svg->doc);
    g_free(svg);
  }
}

static inline guint8 *cats_svg_render(const CatsSvg *document, int width, int height, GError **error)
{
  if (!document || width <= 0 || height <= 0) {
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_DATA, "Invalid SVG render arguments");
    return NULL;
  }
  if (width > 32767 || height > 32767 || (gsize)width * height > 32 * (gsize)1024 * 1024) {
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_LIMIT, "SVG raster exceeds the pixel limit");
    return NULL;
  }
  gsize pixels = (gsize)width * height;
  double natural_w = document->width, natural_h = document->height;
  g_autoptr(GHashTable) ids = g_hash_table_new_full(g_str_hash, g_str_equal, xmlFree, NULL);
  CatsSvgDocument svg = {.ids = ids, .nodes = CATS_SVG__MAX_NODES,
                         .segments = CATS_SVG__MAX_SEGMENTS, .pixels = pixels};
  xmlNodePtr root = xmlDocGetRootElement(document->doc);
  guint budget = CATS_SVG__MAX_NODES;
  if (!cats_svg__collect_ids(&svg, root, &budget, 0)) {
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_DATA, "SVG document is too complex");
    return NULL;
  }

  svg.rules = g_ptr_array_new();
  cats_svg__css_collect(&svg.rules, root, 0);
  g_ptr_array_sort(svg.rules, cats_svg__css_compare);
  cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
  cairo_t *cr = cairo_create(surface);
  cairo_scale(cr, width / natural_w, height / natural_h);
  CatsSvgViewport viewport = cats_svg__apply_view_box(cr, root, natural_w, natural_h);
  CatsSvgStyle initial = cats_svg__initial_style();
  cats_svg__render_node(&svg, cr, root, &initial, viewport, 0, FALSE);
  cairo_status_t status = cairo_status(cr);
  cairo_destroy(cr);
  cats_svg__css_free(svg.rules);

  guint8 *rgba = NULL;
  if (svg.too_complex || (status != CAIRO_STATUS_SUCCESS && status != CAIRO_STATUS_NO_MEMORY)) {
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_DATA,
                        svg.too_complex ? "SVG drawing is too complex" : cairo_status_to_string(status));
  } else if (status == CAIRO_STATUS_NO_MEMORY ||
             !(rgba = g_try_malloc_n(pixels, 4))) {
    g_set_error_literal(error, CATS_SVG_ERROR, CATS_SVG_ERROR_LIMIT, "Cannot allocate SVG raster");
  } else {
    cairo_surface_flush(surface);
    const guint8 *data = cairo_image_surface_get_data(surface);
    int stride = cairo_image_surface_get_stride(surface);
    for (int y = 0; y < height; y++) {
      const guint32 *src = (const guint32 *)(data + (gsize)y * stride);
      guint8 *dst = rgba + (gsize)y * width * 4;
      for (int x = 0; x < width; x++, dst += 4) {
        guint32 argb = src[x];
        guint a = argb >> 24;
        dst[3] = a;
        for (guint c = 0; c < 3; c++) {
          guint channel = (argb >> ((2 - c) * 8)) & 255;
          dst[c] = a ? (channel * 255 + a / 2) / a : 0;
        }
      }
    }
  }
  cairo_surface_destroy(surface);
  return rgba;
}

#undef CATS_SVG__NAMESPACE
#undef CATS_SVG__XLINK_NAMESPACE

#endif
