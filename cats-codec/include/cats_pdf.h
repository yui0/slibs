/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */

#ifndef CATS_PDF_H
#define CATS_PDF_H

/* Single-header PDF reader, renderer and incremental editor for C99.
 * Compile and link with pkg-config --cflags --libs gio-2.0 cairo (add cairo-ft and
 * define CATS_PDF_WITH_FREETYPE to draw embedded TrueType/CFF/Type 1 fonts) and -lm.
 * Same shape as cats_svg.h: cats_pdf_open() parses a document held in memory,
 * cats_pdf_page_size() gives a page's size in points, cats_pdf_render() draws a
 * page into a new tightly packed RGBA8 buffer (straight alpha, free with g_free)
 * and cats_pdf_free() releases the document.
 *
 * Reading: classic and stream cross references, object streams, hybrid files,
 * damaged-file reconstruction, Flate/LZW/ASCII85/ASCIIHex/RunLength, PNG/TIFF
 * predictors, DCT images (through cats_jpeg.h unless CATS_PDF_NO_JPEG), paths,
 * clipping, DeviceGray/RGB/CMYK, CalRGB, Lab, ICCBased, Indexed, Separation,
 * DeviceN, PostScript/sampled/exponential/stitching functions, axial and radial
 * shadings, tiling patterns, soft masks, blend modes, image masks, Type 0/1/3 and
 * TrueType fonts (substituted through cairo's font selection when not embedded),
 * form XObjects, annotation appearances and optional-content visibility.
 * Not supported: encryption, JPX/JBIG2/CCITT images, mesh shadings.
 *
 * Editing (always appended as an incremental update, the original bytes are kept):
 * annotations (free text, rectangle, ellipse, line, ink, highlight, underline,
 * strike-out) with appearance streams, moving and deleting annotations, deleting,
 * moving, rotating and inserting pages, and cats_pdf_save().
 * All editing coordinates are "view" points: origin top-left of the page as it is
 * displayed (rotation applied), y down, 1 unit = 1 point (see cats_pdf_page_size). */
#include <cairo.h>
#include <gio/gio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef CATS_PDF_WITH_FREETYPE
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#endif

#ifndef CATS_PDF_NO_JPEG
#ifndef CATS_JPEG_IMPLEMENTATION
#define CATS_JPEG_IMPLEMENTATION
#endif
#include "cats_jpeg.h"
#endif

typedef enum {
  CATS_PDF_ERROR_DATA,
  CATS_PDF_ERROR_LIMIT,
  CATS_PDF_ERROR_ENCRYPTED,
  CATS_PDF_ERROR_RANGE
} CatsPdfError;

#define CATS_PDF_ERROR (g_quark_from_static_string("cats-pdf-error"))

typedef struct CatsPdf CatsPdf;

typedef struct {
  double x0, y0, x1, y1; /* view points */
  guint32 ch;            /* Unicode code point, 0 when unknown */
  int line;              /* text line number on the page, in reading order of the content stream */
} CatsPdfChar;

typedef enum {
  CATS_PDF_ANNOT_TEXT,      /* FreeText */
  CATS_PDF_ANNOT_RECT,      /* Square */
  CATS_PDF_ANNOT_ELLIPSE,   /* Circle */
  CATS_PDF_ANNOT_LINE,      /* Line (x0,y0)-(x1,y1) */
  CATS_PDF_ANNOT_INK,       /* Ink: points[] */
  CATS_PDF_ANNOT_HIGHLIGHT, /* Highlight over the rectangle */
  CATS_PDF_ANNOT_UNDERLINE,
  CATS_PDF_ANNOT_STRIKEOUT,
  CATS_PDF_ANNOT_ARROW      /* Line with an arrow head at (x1,y1) */
} CatsPdfAnnotType;

typedef struct {
  CatsPdfAnnotType type;
  double x0, y0, x1, y1;     /* view points */
  const double *points;      /* ink: x,y pairs in view points */
  int npoints;
  double r, g, b;            /* stroke / text colour, 0..1 */
  gboolean fill;             /* rect/ellipse/text box: fill with fill_r/g/b */
  double fill_r, fill_g, fill_b;
  double width;              /* line width in points */
  double opacity;            /* 0..1, 0 means 1 */
  double font_size;          /* free text, points */
  const char *text;          /* free text, UTF-8 */
} CatsPdfAnnot;

typedef struct {
  char subtype[24];
  double x0, y0, x1, y1;     /* view points */
  char *contents;            /* UTF-8, g_free; may be NULL */
  gboolean editable;         /* created by cats_pdf_annot_add */
} CatsPdfAnnotInfo;

static inline gboolean cats_pdf_detect(const guint8 *data, gsize size);
static inline CatsPdf *cats_pdf_open(const guint8 *data, gsize size, GError **error);
static inline int cats_pdf_page_count(const CatsPdf *pdf);
static inline gboolean cats_pdf_page_size(CatsPdf *pdf, int page, double *width, double *height);
static inline gboolean cats_pdf_page_matrix(CatsPdf *pdf, int page, double width, double height, cairo_matrix_t *m);
static inline guint8 *cats_pdf_render(CatsPdf *pdf, int page, int width, int height, GError **error);
/* Draws only the rectangle (rx, ry, rw, rh) of the width x height raster of the page. */
static inline guint8 *cats_pdf_render_rect(CatsPdf *pdf, int page, int width, int height, int rx, int ry, int rw, int rh, GError **error);
static inline CatsPdfChar *cats_pdf_page_text(CatsPdf *pdf, int page, int *count);
static inline char *cats_pdf_page_text_utf8(CatsPdf *pdf, int page);
static inline char *cats_pdf_info(CatsPdf *pdf, const char *key);
static inline gboolean cats_pdf_modified(const CatsPdf *pdf);
static inline guint8 *cats_pdf_save(CatsPdf *pdf, gsize *size, GError **error);
static inline void cats_pdf_free(CatsPdf *pdf);
static inline gboolean cats_pdf_annot_add(CatsPdf *pdf, int page, const CatsPdfAnnot *annot, GError **error);
static inline int cats_pdf_annot_count(CatsPdf *pdf, int page);
static inline gboolean cats_pdf_annot_info(CatsPdf *pdf, int page, int index, CatsPdfAnnotInfo *info);
static inline gboolean cats_pdf_annot_set_rect(CatsPdf *pdf, int page, int index, double x0, double y0, double x1, double y1);
static inline gboolean cats_pdf_annot_delete(CatsPdf *pdf, int page, int index);
static inline gboolean cats_pdf_page_delete(CatsPdf *pdf, int page);
static inline gboolean cats_pdf_page_move(CatsPdf *pdf, int from, int to);
static inline gboolean cats_pdf_page_rotate(CatsPdf *pdf, int page, int degrees);
static inline gboolean cats_pdf_page_insert_blank(CatsPdf *pdf, int after, double width, double height);
static inline int cats_pdf_page_rotation(CatsPdf *pdf, int page);

enum { CATS_PDF__MAX_FILE = 1 << 30, CATS_PDF__MAX_OBJECTS = 8 << 20, CATS_PDF__MAX_DEPTH = 24,
       CATS_PDF__MAX_OPS = 6 << 20, CATS_PDF__MAX_STREAM = 512 << 20 };

/* ------------------------------------------------------------------ objects */

typedef struct CatsPdfObj PObj;
enum { PO_NULL, PO_BOOL, PO_INT, PO_REAL, PO_STR, PO_NAME, PO_ARR, PO_DICT, PO_REF, PO_KW };
struct CatsPdfObj {
  guint8 type;
  guint8 hex;
  gboolean has_stream;
  guint num;                  /* object number when loaded as an indirect object */
  union {
    gboolean b;
    gint64 i;
    double r;
    struct { guint8 *p; gsize n; } s;
    char *name;
    GPtrArray *a;
    GHashTable *d;
    struct { guint num, gen; } ref;
  } v;
  const guint8 *sp;           /* raw (still encoded) stream bytes */
  gsize slen;
  guint8 *sown;               /* owned copy of the stream bytes, when not inside the file */
};

static void pdf__obj_destroy(gpointer p)
{
  PObj *o = p;
  switch (o->type) {
  case PO_STR: g_free(o->v.s.p); break;
  case PO_NAME: case PO_KW: g_free(o->v.name); break;
  case PO_ARR: g_ptr_array_free(o->v.a, TRUE); break;
  case PO_DICT: g_hash_table_destroy(o->v.d); break;
  default: break;
  }
  g_free(o->sown);
  g_free(o);
}

static GPtrArray *pdf__arena_new(void) { return g_ptr_array_new_with_free_func(pdf__obj_destroy); }

static PObj *pdf__new(GPtrArray *ar, int type)
{
  PObj *o = g_new0(PObj, 1);
  o->type = (guint8)type;
  if (type == PO_ARR) o->v.a = g_ptr_array_new();
  else if (type == PO_DICT) o->v.d = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  g_ptr_array_add(ar, o);
  return o;
}

static PObj *pdf__new_int(GPtrArray *ar, gint64 i) { PObj *o = pdf__new(ar, PO_INT); o->v.i = i; return o; }
static PObj *pdf__new_real(GPtrArray *ar, double r) { PObj *o = pdf__new(ar, PO_REAL); o->v.r = r; return o; }
static PObj *pdf__new_name(GPtrArray *ar, const char *n) { PObj *o = pdf__new(ar, PO_NAME); o->v.name = g_strdup(n); return o; }
static PObj *pdf__new_ref(GPtrArray *ar, guint num) { PObj *o = pdf__new(ar, PO_REF); o->v.ref.num = num; return o; }
static PObj *pdf__new_str(GPtrArray *ar, const void *p, gsize n)
{
  PObj *o = pdf__new(ar, PO_STR);
  o->v.s.p = g_malloc(n + 1);
  if (n) memcpy(o->v.s.p, p, n);
  o->v.s.p[n] = 0;
  o->v.s.n = n;
  return o;
}
static void pdf__dset(PObj *d, const char *key, PObj *val) { g_hash_table_insert(d->v.d, g_strdup(key), val); }
static void pdf__apush(PObj *a, PObj *val) { g_ptr_array_add(a->v.a, val); }
static PObj *pdf__new_nums(GPtrArray *ar, const double *v, int n)
{
  PObj *a = pdf__new(ar, PO_ARR);
  for (int i = 0; i < n; i++) pdf__apush(a, pdf__new_real(ar, v[i]));
  return a;
}

static gboolean pdf__is_num(const PObj *o) { return o && (o->type == PO_INT || o->type == PO_REAL); }
static double pdf__num(const PObj *o, double def)
{
  if (!o) return def;
  if (o->type == PO_INT) return (double)o->v.i;
  if (o->type == PO_REAL) return o->v.r;
  return def;
}
static gboolean pdf__is_name(const PObj *o, const char *n) { return o && o->type == PO_NAME && !strcmp(o->v.name, n); }

/* ------------------------------------------------------------------ lexer */

typedef struct {
  const guint8 *d;
  gsize n, pos;
  GPtrArray *ar;
  gboolean refs;
} PLex;

static gboolean pdf__ws(int c) { return c == 0 || c == 9 || c == 10 || c == 12 || c == 13 || c == 32; }
static gboolean pdf__delim(int c) { return c && strchr("()<>[]{}/%", c) != NULL; }
static int pdf__hexval(int c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static void pdf__skip(PLex *L)
{
  while (L->pos < L->n) {
    int c = L->d[L->pos];
    if (pdf__ws(c)) L->pos++;
    else if (c == '%') { while (L->pos < L->n && L->d[L->pos] != 10 && L->d[L->pos] != 13) L->pos++; }
    else break;
  }
}

static PObj *pdf__lex_obj(PLex *L, int depth);

static PObj *pdf__lex_ref_tail(PLex *L, PObj *num_obj)
{
  gsize save = L->pos;
  pdf__skip(L);
  gsize p = L->pos, q = p;
  while (q < L->n && L->d[q] >= '0' && L->d[q] <= '9') q++;
  if (q == p || q - p > 6) { L->pos = save; return num_obj; }
  guint gen = (guint)g_ascii_strtoull((const char *)L->d + p, NULL, 10);
  L->pos = q;
  pdf__skip(L);
  if (L->pos < L->n && L->d[L->pos] == 'R' && (L->pos + 1 >= L->n || pdf__ws(L->d[L->pos + 1]) || pdf__delim(L->d[L->pos + 1]))) {
    L->pos++;
    num_obj->type = PO_REF;
    num_obj->v.ref.num = (guint)num_obj->v.i;
    num_obj->v.ref.gen = gen;
    return num_obj;
  }
  L->pos = save;
  return num_obj;
}

static PObj *pdf__lex_obj(PLex *L, int depth)
{
  pdf__skip(L);
  if (L->pos >= L->n || depth > 200) return NULL;
  int c = L->d[L->pos];
  if (c == '/') {
    L->pos++;
    GString *s = g_string_new(NULL);
    while (L->pos < L->n && !pdf__ws(L->d[L->pos]) && !pdf__delim(L->d[L->pos])) {
      int ch = L->d[L->pos++];
      if (ch == '#' && L->pos + 1 < L->n && pdf__hexval(L->d[L->pos]) >= 0 && pdf__hexval(L->d[L->pos + 1]) >= 0) {
        ch = pdf__hexval(L->d[L->pos]) * 16 + pdf__hexval(L->d[L->pos + 1]);
        L->pos += 2;
      }
      g_string_append_c(s, (char)ch);
    }
    PObj *o = pdf__new(L->ar, PO_NAME);
    o->v.name = g_string_free(s, FALSE);
    return o;
  }
  if (c == '(') {
    L->pos++;
    GByteArray *s = g_byte_array_new();
    int level = 1;
    while (L->pos < L->n) {
      int ch = L->d[L->pos++];
      if (ch == '\\') {
        if (L->pos >= L->n) break;
        int e = L->d[L->pos++];
        switch (e) {
        case 'n': ch = '\n'; break;
        case 'r': ch = '\r'; break;
        case 't': ch = '\t'; break;
        case 'b': ch = '\b'; break;
        case 'f': ch = '\f'; break;
        case '\r': if (L->pos < L->n && L->d[L->pos] == '\n') L->pos++; continue;
        case '\n': continue;
        default:
          if (e >= '0' && e <= '7') {
            int v = e - '0';
            for (int k = 0; k < 2 && L->pos < L->n && L->d[L->pos] >= '0' && L->d[L->pos] <= '7'; k++) v = v * 8 + (L->d[L->pos++] - '0');
            ch = v & 255;
          } else ch = e;
        }
      } else if (ch == '(') level++;
      else if (ch == ')') { if (--level == 0) break; }
      guint8 b = (guint8)ch;
      g_byte_array_append(s, &b, 1);
    }
    PObj *o = pdf__new_str(L->ar, s->data, s->len);
    g_byte_array_free(s, TRUE);
    return o;
  }
  if (c == '<') {
    if (L->pos + 1 < L->n && L->d[L->pos + 1] == '<') {
      L->pos += 2;
      PObj *o = pdf__new(L->ar, PO_DICT);
      for (;;) {
        pdf__skip(L);
        if (L->pos >= L->n) break;
        if (L->d[L->pos] == '>') { L->pos++; if (L->pos < L->n && L->d[L->pos] == '>') L->pos++; break; }
        PObj *k = pdf__lex_obj(L, depth + 1);
        if (!k) break;
        if (k->type == PO_KW && (!strcmp(k->v.name, "endobj") || !strcmp(k->v.name, "stream") || !strcmp(k->v.name, "endstream"))) {
          L->pos -= strlen(k->v.name);
          break;
        }
        if (k->type != PO_NAME) continue;
        pdf__skip(L);
        if (L->pos + 1 < L->n && L->d[L->pos] == '>' && L->d[L->pos + 1] == '>') { pdf__dset(o, k->v.name, pdf__new(L->ar, PO_NULL)); continue; }
        PObj *v = pdf__lex_obj(L, depth + 1);
        if (!v) break;
        if (v->type == PO_KW) { if (v->v.name[0] == 0 || strlen(v->v.name) < 12) continue; }
        pdf__dset(o, k->v.name, v);
      }
      return o;
    }
    L->pos++;
    GByteArray *s = g_byte_array_new();
    int hi = -1;
    while (L->pos < L->n && L->d[L->pos] != '>') {
      int h = pdf__hexval(L->d[L->pos++]);
      if (h < 0) continue;
      if (hi < 0) hi = h;
      else { guint8 b = (guint8)(hi * 16 + h); g_byte_array_append(s, &b, 1); hi = -1; }
    }
    if (hi >= 0) { guint8 b = (guint8)(hi * 16); g_byte_array_append(s, &b, 1); }
    if (L->pos < L->n) L->pos++;
    PObj *o = pdf__new_str(L->ar, s->data, s->len);
    o->hex = 1;
    g_byte_array_free(s, TRUE);
    return o;
  }
  if (c == '[') {
    L->pos++;
    PObj *o = pdf__new(L->ar, PO_ARR);
    for (;;) {
      pdf__skip(L);
      if (L->pos >= L->n) break;
      if (L->d[L->pos] == ']') { L->pos++; break; }
      PObj *e = pdf__lex_obj(L, depth + 1);
      if (!e) break;
      if (e->type == PO_KW && (!strcmp(e->v.name, "endobj") || !strcmp(e->v.name, "stream"))) break;
      if (e->type == PO_KW && strlen(e->v.name) < 3 && !g_ascii_isalpha(e->v.name[0])) continue;
      pdf__apush(o, e);
    }
    return o;
  }
  if (c == ']' || c == ')' || c == '>' || c == '{' || c == '}') {
    L->pos++;
    if (c == '>' && L->pos < L->n && L->d[L->pos] == '>') L->pos++;
    PObj *o = pdf__new(L->ar, PO_KW);
    char one[2] = {(char)c, 0};
    o->v.name = g_strdup(one);
    return o;
  }
  /* number or keyword */
  gsize st = L->pos;
  while (L->pos < L->n && !pdf__ws(L->d[L->pos]) && !pdf__delim(L->d[L->pos])) L->pos++;
  if (L->pos == st) { L->pos++; return pdf__lex_obj(L, depth); }
  gsize len = L->pos - st;
  const char *t = (const char *)L->d + st;
  int c0 = (guchar)t[0];
  if (g_ascii_isdigit(c0) || c0 == '-' || c0 == '+' || c0 == '.') {
    gboolean isint = TRUE, ok = FALSE;
    for (gsize i = 0; i < len; i++) {
      if (g_ascii_isdigit(t[i])) ok = TRUE;
      else if (t[i] == '.') isint = FALSE;
      else if (!((t[i] == '-' || t[i] == '+') && i == 0) && t[i] != '-') { ok = FALSE; break; }
    }
    if (ok) {
      char buf[64];
      gsize m = len < 63 ? len : 63;
      memcpy(buf, t, m);
      buf[m] = 0;
      /* "--5" and "1-2" style damage: take the leading sign and digits like most readers */
      const char *b = buf;
      while (b[0] == '-' && b[1] == '-') b++;
      if (isint && strchr(b + 1, '-') == NULL) {
        PObj *o = pdf__new(L->ar, PO_INT);
        gint64 v = g_ascii_strtoll(b, NULL, 10);
        o->v.i = v;
        if (L->refs && v >= 0 && b[0] != '+' && b[0] != '-') return pdf__lex_ref_tail(L, o);
        return o;
      }
      PObj *o = pdf__new(L->ar, PO_REAL);
      double v = g_ascii_strtod(b, NULL);
      o->v.r = isfinite(v) ? v : 0;
      return o;
    }
  }
  if (len == 4 && !memcmp(t, "true", 4)) { PObj *o = pdf__new(L->ar, PO_BOOL); o->v.b = TRUE; return o; }
  if (len == 5 && !memcmp(t, "false", 5)) return pdf__new(L->ar, PO_BOOL);
  if (len == 4 && !memcmp(t, "null", 4)) return pdf__new(L->ar, PO_NULL);
  PObj *o = pdf__new(L->ar, PO_KW);
  o->v.name = g_strndup(t, len);
  return o;
}

/* ------------------------------------------------------------------ filters */

static GByteArray *pdf__flate(const guint8 *in, gsize n, GZlibCompressorFormat fmt)
{
  GByteArray *out = g_byte_array_new();
  GConverter *c = G_CONVERTER(g_zlib_decompressor_new(fmt));
  guint8 buf[16384];
  gsize pos = 0;
  for (;;) {
    gsize rd = 0, wr = 0;
    GError *err = NULL;
    GConverterResult r = g_converter_convert(c, in + pos, n - pos, buf, sizeof buf,
                                             pos >= n ? G_CONVERTER_INPUT_AT_END : G_CONVERTER_NO_FLAGS, &rd, &wr, &err);
    if (wr) g_byte_array_append(out, buf, (guint)wr);
    pos += rd;
    if (err) { g_error_free(err); break; }
    if (r == G_CONVERTER_FINISHED || r == G_CONVERTER_ERROR) break;
    if (!rd && !wr && pos >= n) break;
    if (out->len > CATS_PDF__MAX_STREAM) break;
  }
  g_object_unref(c);
  return out;
}

static GByteArray *pdf__flate_auto(const guint8 *in, gsize n)
{
  GByteArray *out = pdf__flate(in, n, G_ZLIB_COMPRESSOR_FORMAT_ZLIB);
  if (!out->len && n > 2) {
    g_byte_array_free(out, TRUE);
    out = pdf__flate(in + 2, n - 2, G_ZLIB_COMPRESSOR_FORMAT_RAW);
  }
  return out;
}

static guint8 *pdf__deflate(const guint8 *in, gsize n, gsize *outlen)
{
  GByteArray *out = g_byte_array_new();
  GConverter *c = G_CONVERTER(g_zlib_compressor_new(G_ZLIB_COMPRESSOR_FORMAT_ZLIB, 6));
  guint8 buf[16384];
  gsize pos = 0;
  for (;;) {
    gsize rd = 0, wr = 0;
    GError *err = NULL;
    GConverterResult r = g_converter_convert(c, in + pos, n - pos, buf, sizeof buf,
                                             G_CONVERTER_INPUT_AT_END, &rd, &wr, &err);
    if (wr) g_byte_array_append(out, buf, (guint)wr);
    pos += rd;
    if (err) { g_error_free(err); break; }
    if (r == G_CONVERTER_FINISHED || r == G_CONVERTER_ERROR) break;
  }
  g_object_unref(c);
  *outlen = out->len;
  return g_byte_array_free(out, FALSE);
}

static GByteArray *pdf__lzw(const guint8 *in, gsize n, int early)
{
  GByteArray *out = g_byte_array_new();
  struct { int prev; guint8 ch; guint16 len; } tab[4096];
  int next = 258, bits = 9, prev = -1;
  guint32 acc = 0;
  int nacc = 0;
  gsize pos = 0;
  guint8 tmp[4096];
  for (;;) {
    while (nacc < bits && pos < n) { acc = (acc << 8) | in[pos++]; nacc += 8; }
    if (nacc < bits) break;
    int code = (int)((acc >> (nacc - bits)) & ((1u << bits) - 1));
    nacc -= bits;
    if (code == 256) { next = 258; bits = 9; prev = -1; continue; }
    if (code == 257) break;
    guint8 first;
    if (prev < 0) {
      if (code > 255) break;
      guint8 b = (guint8)code;
      g_byte_array_append(out, &b, 1);
      first = b;
      prev = code;
      continue;
    }
    int cur = code;
    gsize len = 0;
    if (code >= next) {
      if (code != next || next >= 4096) break;
      cur = prev;
    }
    while (cur >= 258) { if (len >= sizeof tmp) goto done; tmp[len++] = tab[cur].ch; cur = tab[cur].prev; }
    tmp[len++] = (guint8)cur;
    first = tmp[len - 1];
    for (gsize i = len; i > 0; i--) g_byte_array_append(out, &tmp[i - 1], 1);
    if (code >= next) g_byte_array_append(out, &first, 1);
    if (next < 4096) { tab[next].prev = prev; tab[next].ch = first; next++; }
    prev = code;
    if (next + early >= 2048) bits = 12;
    else if (next + early >= 1024) bits = 11;
    else if (next + early >= 512) bits = 10;
    else bits = 9;
    if (out->len > CATS_PDF__MAX_STREAM) break;
  }
done:
  return out;
}

static GByteArray *pdf__a85(const guint8 *in, gsize n)
{
  GByteArray *out = g_byte_array_new();
  guint32 v = 0;
  int cnt = 0;
  for (gsize i = 0; i < n; i++) {
    int c = in[i];
    if (c == '~') break;
    if (pdf__ws(c)) continue;
    if (c == 'z' && cnt == 0) { guint8 z[4] = {0, 0, 0, 0}; g_byte_array_append(out, z, 4); continue; }
    if (c < '!' || c > 'u') continue;
    v = v * 85 + (guint32)(c - '!');
    if (++cnt == 5) {
      guint8 b[4] = {(guint8)(v >> 24), (guint8)(v >> 16), (guint8)(v >> 8), (guint8)v};
      g_byte_array_append(out, b, 4);
      v = 0; cnt = 0;
    }
  }
  if (cnt > 1) {
    for (int k = cnt; k < 5; k++) v = v * 85 + 84;
    guint8 b[4] = {(guint8)(v >> 24), (guint8)(v >> 16), (guint8)(v >> 8), (guint8)v};
    g_byte_array_append(out, b, (guint)(cnt - 1));
  }
  return out;
}

static GByteArray *pdf__ahex(const guint8 *in, gsize n)
{
  GByteArray *out = g_byte_array_new();
  int hi = -1;
  for (gsize i = 0; i < n && in[i] != '>'; i++) {
    int h = pdf__hexval(in[i]);
    if (h < 0) continue;
    if (hi < 0) hi = h;
    else { guint8 b = (guint8)(hi * 16 + h); g_byte_array_append(out, &b, 1); hi = -1; }
  }
  if (hi >= 0) { guint8 b = (guint8)(hi * 16); g_byte_array_append(out, &b, 1); }
  return out;
}

static GByteArray *pdf__rl(const guint8 *in, gsize n)
{
  GByteArray *out = g_byte_array_new();
  gsize i = 0;
  while (i < n) {
    int l = in[i++];
    if (l == 128) break;
    if (l < 128) { gsize c = (gsize)l + 1; if (i + c > n) c = n - i; g_byte_array_append(out, in + i, (guint)c); i += c; }
    else if (i < n) { guint8 b = in[i++]; for (int k = 0; k < 257 - l; k++) g_byte_array_append(out, &b, 1); }
    if (out->len > CATS_PDF__MAX_STREAM) break;
  }
  return out;
}

static void pdf__predict(GByteArray *d, int pred, int colors, int bpc, int cols)
{
  if (pred < 2) return;
  if (colors < 1) colors = 1;
  if (bpc < 1) bpc = 8;
  if (cols < 1) cols = 1;
  gsize bpp = ((gsize)colors * bpc + 7) / 8;
  gsize row = ((gsize)colors * bpc * cols + 7) / 8;
  if (!row) return;
  if (pred == 2) {
    if (bpc != 8) return;
    for (gsize r = 0; r + row <= d->len; r += row)
      for (gsize i = bpp; i < row; i++) d->data[r + i] = (guint8)(d->data[r + i] + d->data[r + i - bpp]);
    return;
  }
  gsize rows = (d->len + row) / (row + 1);
  GByteArray *o = g_byte_array_sized_new((guint)(rows * row));
  g_byte_array_set_size(o, (guint)(rows * row));
  memset(o->data, 0, o->len);
  guint8 *prev = NULL;
  gsize outn = 0;
  for (gsize r = 0; r < rows; r++) {
    gsize base = r * (row + 1);
    if (base >= d->len) break;
    int ft = d->data[base];
    gsize avail = d->len - base - 1;
    if (avail > row) avail = row;
    guint8 *cur = o->data + r * row;
    memcpy(cur, d->data + base + 1, avail);
    for (gsize i = 0; i < row; i++) {
      int a = i >= bpp ? cur[i - bpp] : 0, b = prev ? prev[i] : 0, c = (prev && i >= bpp) ? prev[i - bpp] : 0;
      switch (ft) {
      case 1: cur[i] = (guint8)(cur[i] + a); break;
      case 2: cur[i] = (guint8)(cur[i] + b); break;
      case 3: cur[i] = (guint8)(cur[i] + (a + b) / 2); break;
      case 4: {
        int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
        cur[i] = (guint8)(cur[i] + ((pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c)));
        break;
      }
      default: break;
      }
    }
    prev = cur;
    outn = (r + 1) * row;
  }
  g_byte_array_set_size(d, (guint)outn);
  memcpy(d->data, o->data, outn);
  g_byte_array_free(o, TRUE);
}

/* ------------------------------------------------------------------ document */

typedef struct { guint8 type; guint64 a; guint32 b; } PXEnt; /* type 0 free, 1 offset, 2 in object stream, 255 unset */

typedef struct {
  guint num;
  PObj *dict;
  double box[4];
  int rotate;
  PObj *res;
} PPage;

typedef struct {
  guint8 *dec;
  gsize n, first;
  int count;
  guint *nums;
  gsize *offs;
} PObjStm;

struct CatsPdf {
  guint8 *data;
  gsize size, base;
  PXEnt *x;
  guint nx;
  PObj **cache;
  guint8 *loading;
  GPtrArray *arena;
  PObj *trailer, *root;
  GArray *pages;
  GHashTable *objstms;
  GHashTable *dirty;
  gboolean xs, rebuilt, pages_valid;
  gsize startxref;
  guint nx_orig, next;
  GHashTable *fonts, *cspaces, *fns, *pats, *ocoff;
  gboolean ocinit;
  GPtrArray *keep; /* everything that must outlive a render: objects made while editing */
#ifdef CATS_PDF_WITH_FREETYPE
  FT_Library ft;
#endif
};

static PObj *pdf__get(CatsPdf *pdf, guint num);

static PObj *pdf__res(CatsPdf *pdf, PObj *o)
{
  for (int i = 0; o && o->type == PO_REF && i < 32; i++) o = pdf__get(pdf, o->v.ref.num);
  if (o && o->type == PO_REF) return NULL;
  return o;
}

static PObj *pdf__dget(CatsPdf *pdf, PObj *d, const char *k)
{
  if (!d || d->type != PO_DICT) return NULL;
  PObj *o = pdf__res(pdf, g_hash_table_lookup(d->v.d, k));
  return (o && o->type == PO_NULL) ? NULL : o;
}

static PObj *pdf__dget2(CatsPdf *pdf, PObj *d, const char *k1, const char *k2)
{
  PObj *o = pdf__dget(pdf, d, k1);
  return o ? o : pdf__dget(pdf, d, k2);
}

static PObj *pdf__aget(CatsPdf *pdf, PObj *a, guint i)
{
  if (!a || a->type != PO_ARR || i >= a->v.a->len) return NULL;
  return pdf__res(pdf, g_ptr_array_index(a->v.a, i));
}

static guint pdf__alen(PObj *a) { return (a && a->type == PO_ARR) ? a->v.a->len : 0; }

static double pdf__dnum(CatsPdf *pdf, PObj *d, const char *k, double def) { return pdf__num(pdf__dget(pdf, d, k), def); }

static const char *pdf__dname(CatsPdf *pdf, PObj *d, const char *k)
{
  PObj *o = pdf__dget(pdf, d, k);
  return (o && o->type == PO_NAME) ? o->v.name : NULL;
}

static int pdf__nums(CatsPdf *pdf, PObj *a, double *out, int max)
{
  int n = 0;
  for (guint i = 0; i < pdf__alen(a) && n < max; i++) {
    PObj *o = pdf__aget(pdf, a, i);
    if (!pdf__is_num(o)) return n;
    out[n++] = pdf__num(o, 0);
  }
  return n;
}

static const char *pdf__fname(const char *n)
{
  static const char *ab[][2] = {{"AHx", "ASCIIHexDecode"}, {"A85", "ASCII85Decode"}, {"LZW", "LZWDecode"},
                                {"Fl", "FlateDecode"}, {"RL", "RunLengthDecode"}, {"CCF", "CCITTFaxDecode"},
                                {"DCT", "DCTDecode"}};
  for (guint i = 0; i < G_N_ELEMENTS(ab); i++) if (!strcmp(n, ab[i][0])) return ab[i][1];
  return n;
}

/* Decodes a stream through its filters. Stops in front of image codecs and reports them. */
static guint8 *pdf__stream(CatsPdf *pdf, PObj *s, gsize *len, const char **stop, PObj **stopparms)
{
  *len = 0;
  if (stop) *stop = NULL;
  if (stopparms) *stopparms = NULL;
  if (!s || !s->has_stream) return NULL;
  const guint8 *in = s->sp;
  gsize n = s->slen;
  GByteArray *own = NULL;
  PObj *f = pdf__dget2(pdf, s, "Filter", "F");
  PObj *dp = pdf__dget2(pdf, s, "DecodeParms", "DP");
  guint nf = 0;
  if (f && f->type == PO_NAME) nf = 1;
  else if (f && f->type == PO_ARR) nf = f->v.a->len;
  for (guint i = 0; i < nf; i++) {
    PObj *fo = f->type == PO_NAME ? f : pdf__aget(pdf, f, i);
    PObj *parms = dp ? (dp->type == PO_ARR ? pdf__aget(pdf, dp, i) : (i == 0 ? dp : NULL)) : NULL;
    if (parms && parms->type != PO_DICT) parms = NULL;
    if (!fo || fo->type != PO_NAME) continue;
    const char *name = pdf__fname(fo->v.name);
    GByteArray *out = NULL;
    if (!strcmp(name, "FlateDecode")) out = pdf__flate_auto(in, n);
    else if (!strcmp(name, "LZWDecode")) out = pdf__lzw(in, n, (int)pdf__dnum(pdf, parms, "EarlyChange", 1));
    else if (!strcmp(name, "ASCII85Decode")) out = pdf__a85(in, n);
    else if (!strcmp(name, "ASCIIHexDecode")) out = pdf__ahex(in, n);
    else if (!strcmp(name, "RunLengthDecode")) out = pdf__rl(in, n);
    else if (!strcmp(name, "Crypt")) continue;
    else {
      if (stop) *stop = name;
      if (stopparms) *stopparms = parms;
      break;
    }
    if (own) g_byte_array_free(own, TRUE);
    own = out;
    if (!strcmp(name, "FlateDecode") || !strcmp(name, "LZWDecode"))
      pdf__predict(own, (int)pdf__dnum(pdf, parms, "Predictor", 1), (int)pdf__dnum(pdf, parms, "Colors", 1),
                   (int)pdf__dnum(pdf, parms, "BitsPerComponent", 8), (int)pdf__dnum(pdf, parms, "Columns", 1));
    in = own->data;
    n = own->len;
  }
  guint8 *res;
  if (own) {
    *len = own->len;
    res = g_byte_array_free(own, FALSE);
    if (!res) res = g_malloc0(1);
  } else {
    res = g_malloc(n + 1);
    if (n) memcpy(res, in, n);
    res[n] = 0;
    *len = n;
  }
  return res;
}

static gsize pdf__find(const guint8 *d, gsize n, gsize from, const char *key)
{
  gsize kl = strlen(key);
  if (n < kl) return (gsize)-1;
  for (gsize i = from; i + kl <= n; i++) {
    const guint8 *p = memchr(d + i, key[0], n - kl - i + 1);
    if (!p) return (gsize)-1;
    i = (gsize)(p - d);
    if (!memcmp(p, key, kl)) return i;
  }
  return (gsize)-1;
}

static PObj *pdf__parse_indirect(CatsPdf *pdf, gsize off, guint expect, GPtrArray *ar, guint *gen_out)
{
  if (off + pdf->base >= pdf->size) return NULL;
  PLex L = {pdf->data, pdf->size, off + pdf->base, ar, TRUE};
  L.refs = FALSE;
  PObj *n = pdf__lex_obj(&L, 0), *g = pdf__lex_obj(&L, 0), *k = pdf__lex_obj(&L, 0);
  if (!n || !g || !k || n->type != PO_INT || g->type != PO_INT || k->type != PO_KW || strcmp(k->v.name, "obj")) return NULL;
  if (expect && (guint)n->v.i != expect) return NULL;
  if (gen_out) *gen_out = (guint)g->v.i;
  L.refs = TRUE;
  PObj *o = pdf__lex_obj(&L, 0);
  if (!o) return NULL;
  o->num = (guint)n->v.i;
  if (o->type == PO_DICT) {
    pdf__skip(&L);
    if (L.pos + 6 <= L.n && !memcmp(L.d + L.pos, "stream", 6)) {
      gsize p = L.pos + 6;
      if (p < L.n && L.d[p] == '\r') p++;
      if (p < L.n && L.d[p] == '\n') p++;
      gsize start = p, end = (gsize)-1;
      PObj *lo = g_hash_table_lookup(o->v.d, "Length");
      if (lo && lo->type == PO_REF) {
        if ((guint)lo->v.ref.num < pdf->nx && !(pdf->loading && pdf->loading[lo->v.ref.num]) && lo->v.ref.num != o->num) lo = pdf__res(pdf, lo);
        else lo = NULL;
      }
      if (lo && lo->type == PO_INT && lo->v.i >= 0 && start + (gsize)lo->v.i <= pdf->size) {
        gsize q = start + (gsize)lo->v.i;
        while (q < pdf->size && pdf__ws(pdf->data[q])) q++;
        if (q + 9 <= pdf->size && !memcmp(pdf->data + q, "endstream", 9)) end = start + (gsize)lo->v.i;
      }
      if (end == (gsize)-1) {
        gsize e = pdf__find(pdf->data, pdf->size, start, "endstream");
        if (e == (gsize)-1) e = pdf__find(pdf->data, pdf->size, start, "endobj");
        if (e == (gsize)-1) e = pdf->size;
        if (e > start && pdf->data[e - 1] == '\n') e--;
        if (e > start && pdf->data[e - 1] == '\r') e--;
        end = e;
      }
      o->has_stream = TRUE;
      o->sp = pdf->data + start;
      o->slen = end - start;
    }
  }
  return o;
}

static PObjStm *pdf__objstm(CatsPdf *pdf, guint snum)
{
  PObjStm *st = g_hash_table_lookup(pdf->objstms, GUINT_TO_POINTER(snum));
  if (st) return st;
  PObj *s = pdf__get(pdf, snum);
  if (!s || !s->has_stream) return NULL;
  gsize n;
  const char *stop;
  guint8 *dec = pdf__stream(pdf, s, &n, &stop, NULL);
  if (!dec) return NULL;
  int count = (int)pdf__dnum(pdf, s, "N", 0);
  gsize first = (gsize)pdf__dnum(pdf, s, "First", 0);
  if (count < 0 || count > 1 << 22 || first > n) { g_free(dec); return NULL; }
  st = g_new0(PObjStm, 1);
  st->dec = dec; st->n = n; st->first = first; st->count = count;
  st->nums = g_new0(guint, count + 1);
  st->offs = g_new0(gsize, count + 1);
  GPtrArray *tmp = pdf__arena_new();
  PLex L = {dec, n, 0, tmp, FALSE};
  for (int i = 0; i < count; i++) {
    PObj *a = pdf__lex_obj(&L, 0), *b = pdf__lex_obj(&L, 0);
    if (!a || !b || a->type != PO_INT || b->type != PO_INT) { st->count = i; break; }
    st->nums[i] = (guint)a->v.i;
    st->offs[i] = (gsize)b->v.i;
  }
  g_ptr_array_free(tmp, TRUE);
  g_hash_table_insert(pdf->objstms, GUINT_TO_POINTER(snum), st);
  return st;
}

static void pdf__objstm_free(gpointer p)
{
  PObjStm *st = p;
  g_free(st->dec); g_free(st->nums); g_free(st->offs); g_free(st);
}

static PObj *pdf__get(CatsPdf *pdf, guint num)
{
  if (num == 0 || num >= pdf->nx) return NULL;
  PObj *dirty = pdf->dirty ? g_hash_table_lookup(pdf->dirty, GUINT_TO_POINTER(num)) : NULL;
  if (dirty) return dirty;
  if (pdf->cache[num]) return pdf->cache[num];
  if (pdf->loading[num]) return NULL;
  PXEnt *e = &pdf->x[num];
  PObj *o = NULL;
  pdf->loading[num] = 1;
  if (e->type == 1) {
    o = pdf__parse_indirect(pdf, (gsize)e->a, num, pdf->arena, NULL);
  } else if (e->type == 2 && e->a < pdf->nx && e->a != num) {
    PObjStm *st = pdf__objstm(pdf, (guint)e->a);
    if (st) {
      int idx = -1;
      if (e->b < (guint)st->count && st->nums[e->b] == num) idx = (int)e->b;
      else for (int i = 0; i < st->count; i++) if (st->nums[i] == num) { idx = i; break; }
      if (idx >= 0 && st->first + st->offs[idx] < st->n) {
        PLex L = {st->dec, st->n, st->first + st->offs[idx], pdf->arena, TRUE};
        o = pdf__lex_obj(&L, 0);
        if (o) o->num = num;
      }
    }
  }
  pdf->loading[num] = 0;
  pdf->cache[num] = o;
  return o;
}

static void pdf__grow(CatsPdf *pdf, guint n)
{
  if (n <= pdf->nx) return;
  guint cap = n + n / 4 + 16;
  pdf->x = g_realloc(pdf->x, cap * sizeof(PXEnt));
  pdf->cache = g_realloc(pdf->cache, cap * sizeof(PObj *));
  pdf->loading = g_realloc(pdf->loading, cap);
  for (guint i = pdf->nx; i < cap; i++) { pdf->x[i].type = 255; pdf->x[i].a = 0; pdf->x[i].b = 0; pdf->cache[i] = NULL; pdf->loading[i] = 0; }
  pdf->nx = cap;
}

static void pdf__merge_trailer(CatsPdf *pdf, PObj *t)
{
  if (!t || t->type != PO_DICT) return;
  if (!pdf->trailer) { pdf->trailer = t; return; }
  GHashTableIter it;
  gpointer k, v;
  g_hash_table_iter_init(&it, t->v.d);
  while (g_hash_table_iter_next(&it, &k, &v))
    if (!g_hash_table_contains(pdf->trailer->v.d, k)) g_hash_table_insert(pdf->trailer->v.d, g_strdup(k), v);
}

static void pdf__xset(CatsPdf *pdf, guint64 num, guint8 type, guint64 a, guint32 b)
{
  if (num >= CATS_PDF__MAX_OBJECTS) return;
  if (num >= pdf->nx) pdf__grow(pdf, (guint)num + 1);
  if (pdf->x[num].type != 255) return;
  pdf->x[num].type = type; pdf->x[num].a = a; pdf->x[num].b = b;
}

static gboolean pdf__read_xrefs(CatsPdf *pdf, gsize off)
{
  GHashTable *seen = g_hash_table_new(g_direct_hash, g_direct_equal);
  gboolean first = TRUE, ok = TRUE;
  GPtrArray *tmp = pdf__arena_new();
  while (off != (gsize)-1 && ok && g_hash_table_size(seen) < 4096) {
    if (g_hash_table_contains(seen, GSIZE_TO_POINTER(off + 1))) break;
    g_hash_table_add(seen, GSIZE_TO_POINTER(off + 1));
    PLex L = {pdf->data, pdf->size, off + pdf->base, tmp, FALSE};
    if (L.pos >= L.n) { ok = FALSE; break; }
    pdf__skip(&L);
    PObj *trailer = NULL;
    gsize xrefstm = (gsize)-1;
    if (L.pos + 4 <= L.n && !memcmp(L.d + L.pos, "xref", 4)) {
      L.pos += 4;
      for (;;) {
        pdf__skip(&L);
        if (L.pos >= L.n) { ok = FALSE; break; }
        if (L.d[L.pos] == 't') { L.pos += 7; L.ar = pdf->arena; L.refs = TRUE; trailer = pdf__lex_obj(&L, 0); break; }
        PObj *a = pdf__lex_obj(&L, 0), *b = pdf__lex_obj(&L, 0);
        if (!a || !b || a->type != PO_INT || b->type != PO_INT || b->v.i < 0 || b->v.i > CATS_PDF__MAX_OBJECTS) { ok = FALSE; break; }
        gint64 start = a->v.i;
        for (gint64 i = 0; i < b->v.i; i++) {
          PObj *o1 = pdf__lex_obj(&L, 0), *o2 = pdf__lex_obj(&L, 0), *o3 = pdf__lex_obj(&L, 0);
          if (!o1 || !o2 || !o3 || o1->type != PO_INT || o2->type != PO_INT || o3->type != PO_KW) { ok = FALSE; break; }
          if (i == 0 && start == 1 && o3->v.name[0] == 'f' && o2->v.i == 65535) start = 0;
          if (o3->v.name[0] == 'n') pdf__xset(pdf, (guint64)(start + i), 1, (guint64)o1->v.i, (guint32)o2->v.i);
          else pdf__xset(pdf, (guint64)(start + i), 0, 0, 0);
        }
        if (!ok) break;
        g_ptr_array_set_size(tmp, 0);
        if (pdf->base) { /* keep L valid after the arena reset: nothing in L points into it */ }
      }
      if (ok && trailer && trailer->type == PO_DICT) {
        PObj *xs = g_hash_table_lookup(trailer->v.d, "XRefStm");
        if (xs && xs->type == PO_INT) xrefstm = (gsize)xs->v.i;
      } else ok = FALSE;
    } else {
      guint gen;
      PObj *s = pdf__parse_indirect(pdf, off, 0, pdf->arena, &gen);
      if (!s || !s->has_stream) { ok = FALSE; break; }
      PObj *type = pdf__dget(pdf, s, "Type");
      if (!pdf__is_name(type, "XRef")) { ok = FALSE; break; }
      gsize n;
      const char *stop;
      guint8 *dec = pdf__stream(pdf, s, &n, &stop, NULL);
      double w[3] = {0, 0, 0}, idx[256];
      int nw = pdf__nums(pdf, pdf__dget(pdf, s, "W"), w, 3);
      int ni = pdf__nums(pdf, pdf__dget(pdf, s, "Index"), idx, 256) & ~1;
      if (nw != 3 || w[0] < 0 || w[1] < 0 || w[2] < 0 || w[0] > 8 || w[1] > 8 || w[2] > 8) { g_free(dec); ok = FALSE; break; }
      if (!ni) { idx[0] = 0; idx[1] = pdf__dnum(pdf, s, "Size", 0); ni = 2; }
      gsize rowlen = (gsize)(w[0] + w[1] + w[2]), pos = 0;
      for (int k = 0; k < ni && rowlen; k += 2) {
        for (gint64 i = 0; i < (gint64)idx[k + 1] && pos + rowlen <= n; i++, pos += rowlen) {
          guint64 f[3] = {1, 0, 0};
          gsize p = pos;
          for (int c = 0; c < 3; c++) {
            if (w[c] == 0) continue;
            guint64 v = 0;
            for (int j = 0; j < (int)w[c]; j++) v = (v << 8) | dec[p++];
            f[c] = v;
          }
          guint64 num = (guint64)idx[k] + (guint64)i;
          if (f[0] == 0) pdf__xset(pdf, num, 0, 0, 0);
          else if (f[0] == 1) pdf__xset(pdf, num, 1, f[1], (guint32)f[2]);
          else if (f[0] == 2) pdf__xset(pdf, num, 2, f[1], (guint32)f[2]);
        }
      }
      g_free(dec);
      trailer = s;
      if (first) pdf->xs = TRUE;
    }
    if (!trailer) { ok = FALSE; break; }
    if (first) pdf->startxref = off;
    pdf__merge_trailer(pdf, trailer);
    first = FALSE;
    if (xrefstm != (gsize)-1) { gsize save = pdf->startxref; gboolean sx = pdf->xs; pdf__read_xrefs(pdf, xrefstm); pdf->startxref = save; pdf->xs = sx; }
    PObj *prev = g_hash_table_lookup(trailer->v.d, "Prev");
    off = (prev && prev->type == PO_INT && prev->v.i >= 0) ? (gsize)prev->v.i : (gsize)-1;
    if (prev && prev->type == PO_REAL) off = (gsize)prev->v.r;
  }
  g_ptr_array_free(tmp, TRUE);
  g_hash_table_destroy(seen);
  return ok;
}

static void pdf__rebuild(CatsPdf *pdf)
{
  pdf->rebuilt = TRUE;
  for (guint i = 0; i < pdf->nx; i++) { pdf->x[i].type = 255; pdf->cache[i] = NULL; pdf->loading[i] = 0; }
  pdf->trailer = NULL;
  pdf->xs = FALSE;
  GPtrArray *tmp = pdf__arena_new();
  GArray *specials = g_array_new(FALSE, FALSE, sizeof(guint)); /* object streams and xref streams */
  GArray *trailers = g_array_new(FALSE, FALSE, sizeof(gsize));
  guint catalog = 0;
  const guint8 *d = pdf->data;
  gsize n = pdf->size;
  for (gsize p = pdf->base; p < n; p++) {
    int c = d[p];
    if (c >= '0' && c <= '9' && (p == 0 || pdf__ws(d[p - 1]) || pdf__delim(d[p - 1]))) {
      gsize q = p;
      guint64 num = 0;
      while (q < n && d[q] >= '0' && d[q] <= '9' && q - p < 10) num = num * 10 + (guint64)(d[q++] - '0');
      gsize q2 = q;
      while (q2 < n && pdf__ws(d[q2])) q2++;
      if (q2 == q || q2 >= n || !(d[q2] >= '0' && d[q2] <= '9')) { p = q > p ? q - 1 : p; continue; }
      guint64 gen = 0;
      gsize q3 = q2;
      while (q3 < n && d[q3] >= '0' && d[q3] <= '9' && q3 - q2 < 6) gen = gen * 10 + (guint64)(d[q3++] - '0');
      gsize q4 = q3;
      while (q4 < n && pdf__ws(d[q4])) q4++;
      if (q4 > q3 && q4 + 3 <= n && !memcmp(d + q4, "obj", 3) && (q4 + 3 >= n || !g_ascii_isalpha(d[q4 + 3]))) {
        if (num < CATS_PDF__MAX_OBJECTS) {
          if (num >= pdf->nx) pdf__grow(pdf, (guint)num + 1);
          pdf->x[num].type = 1; pdf->x[num].a = p - pdf->base; pdf->x[num].b = (guint32)gen;
          pdf->cache[num] = NULL;
          gsize w = q4 + 3, we = MIN(n, w + 400);
          gsize ss = pdf__find(d, we, w, "stream");
          if (ss != (gsize)-1) we = ss;
          char win[420];
          gsize wl = we - w;
          memcpy(win, d + w, wl);
          win[wl] = 0;
          for (gsize i = 0; i < wl; i++) if (!win[i]) win[i] = ' ';
          if (strstr(win, "/ObjStm") || strstr(win, "/XRef")) { guint u = (guint)num; g_array_append_val(specials, u); }
          else if (strstr(win, "/Catalog")) catalog = (guint)num;
        }
        p = q4 + 2;
      } else p = q > p ? q - 1 : p;
    } else if (c == 't' && p + 7 <= n && !memcmp(d + p, "trailer", 7)) {
      gsize u = p + 7;
      g_array_append_val(trailers, u);
      p += 6;
    }
  }
  for (guint i = trailers->len; i > 0; i--) {
    PLex L = {d, n, g_array_index(trailers, gsize, i - 1), pdf->arena, TRUE};
    PObj *t = pdf__lex_obj(&L, 0);
    if (t && t->type == PO_DICT) pdf__merge_trailer(pdf, t);
  }
  for (guint i = 0; i < specials->len; i++) {
    guint num = g_array_index(specials, guint, i);
    PObj *o = pdf__get(pdf, num);
    if (!o || !o->has_stream) continue;
    PObj *type = pdf__dget(pdf, o, "Type");
    if (pdf__is_name(type, "XRef")) pdf__merge_trailer(pdf, o);
    else if (pdf__is_name(type, "ObjStm")) {
      PObjStm *st = pdf__objstm(pdf, num);
      for (int k = 0; st && k < st->count; k++)
        if (st->nums[k] < CATS_PDF__MAX_OBJECTS) {
          if (st->nums[k] >= pdf->nx) pdf__grow(pdf, st->nums[k] + 1);
          if (pdf->x[st->nums[k]].type == 255) { pdf->x[st->nums[k]].type = 2; pdf->x[st->nums[k]].a = num; pdf->x[st->nums[k]].b = (guint32)k; }
        }
    }
  }
  if (!catalog) {
    for (guint num = 1; num < pdf->nx && !catalog; num++) {
      if (pdf->x[num].type == 255 || pdf->x[num].type == 0) continue;
      PObj *o = pdf__get(pdf, num);
      if (o && o->type == PO_DICT && pdf__is_name(pdf__dget(pdf, o, "Type"), "Catalog")) catalog = num;
    }
  }
  if (!pdf->trailer || !pdf__dget(pdf, pdf->trailer, "Root")) {
    if (!pdf->trailer) pdf->trailer = pdf__new(pdf->arena, PO_DICT);
    if (catalog) pdf__dset(pdf->trailer, "Root", pdf__new_ref(pdf->arena, catalog));
  }
  for (guint i = 0; i < pdf->nx; i++) if (pdf->x[i].type == 255) pdf->x[i].type = 0;
  g_array_free(specials, TRUE);
  g_array_free(trailers, TRUE);
  g_ptr_array_free(tmp, TRUE);
}

/* ------------------------------------------------------------------ pages */

static void pdf__box(CatsPdf *pdf, PObj *o, double *out)
{
  double v[4];
  if (pdf__nums(pdf, o, v, 4) == 4) {
    out[0] = MIN(v[0], v[2]); out[1] = MIN(v[1], v[3]);
    out[2] = MAX(v[0], v[2]); out[3] = MAX(v[1], v[3]);
  }
}

typedef struct { PObj *res; double mb[4], cb[4]; gboolean has_cb; int rotate; } PInherit;

static void pdf__collect_pages(CatsPdf *pdf, PObj *node, PInherit inh, int depth, GHashTable *seen)
{
  if (depth > 40 || pdf->pages->len > 100000) return;
  guint num = (node && node->type == PO_REF) ? node->v.ref.num : 0;
  PObj *n = pdf__res(pdf, node);
  if (!n || n->type != PO_DICT) return;
  if (num) {
    if (g_hash_table_contains(seen, GUINT_TO_POINTER(num))) return;
    g_hash_table_add(seen, GUINT_TO_POINTER(num));
  }
  PObj *r = pdf__dget(pdf, n, "Resources");
  if (r) inh.res = r;
  PObj *mb = pdf__dget(pdf, n, "MediaBox");
  if (mb) pdf__box(pdf, mb, inh.mb);
  PObj *cb = pdf__dget(pdf, n, "CropBox");
  if (cb) { pdf__box(pdf, cb, inh.cb); inh.has_cb = TRUE; }
  PObj *ro = pdf__dget(pdf, n, "Rotate");
  if (pdf__is_num(ro)) inh.rotate = ((int)pdf__num(ro, 0) % 360 + 360) % 360;
  PObj *kids = pdf__dget(pdf, n, "Kids");
  if (kids && kids->type == PO_ARR && !pdf__is_name(pdf__dget(pdf, n, "Type"), "Page")) {
    for (guint i = 0; i < kids->v.a->len; i++) pdf__collect_pages(pdf, g_ptr_array_index(kids->v.a, i), inh, depth + 1, seen);
    return;
  }
  PPage pg = {0};
  pg.num = num ? num : n->num;
  pg.dict = n;
  pg.res = inh.res;
  pg.rotate = inh.rotate;
  memcpy(pg.box, inh.mb, sizeof pg.box);
  if (inh.has_cb) {
    double *b = pg.box, *c = inh.cb;
    double x0 = MAX(b[0], c[0]), y0 = MAX(b[1], c[1]), x1 = MIN(b[2], c[2]), y1 = MIN(b[3], c[3]);
    if (x1 > x0 && y1 > y0) { b[0] = x0; b[1] = y0; b[2] = x1; b[3] = y1; }
  }
  if (pg.box[2] - pg.box[0] < 1 || pg.box[3] - pg.box[1] < 1) { pg.box[0] = pg.box[1] = 0; pg.box[2] = 612; pg.box[3] = 792; }
  g_array_append_val(pdf->pages, pg);
}

static void pdf__load_pages(CatsPdf *pdf)
{
  g_array_set_size(pdf->pages, 0);
  PObj *pages = pdf__dget(pdf, pdf->root, "Pages");
  PInherit inh = {NULL, {0, 0, 612, 792}, {0, 0, 0, 0}, FALSE, 0};
  GHashTable *seen = g_hash_table_new(g_direct_hash, g_direct_equal);
  PObj *ref = pdf->root ? g_hash_table_lookup(pdf->root->v.d, "Pages") : NULL;
  if (pages) pdf__collect_pages(pdf, ref && ref->type == PO_REF ? ref : pages, inh, 0, seen);
  g_hash_table_destroy(seen);
  pdf->pages_valid = TRUE;
}

static inline gboolean cats_pdf_detect(const guint8 *data, gsize size)
{
  if (!data || size < 8) return FALSE;
  gsize lim = MIN(size - 5, (gsize)1024);
  for (gsize i = 0; i <= lim; i++) if (!memcmp(data + i, "%PDF-", 5)) return TRUE;
  return FALSE;
}

static void pdf__free_font(gpointer p);
static void pdf__free_cs(gpointer p);
static void pdf__free_fn(gpointer p);
static void pdf__free_pat(gpointer p);

static inline void cats_pdf_free(CatsPdf *pdf)
{
  if (!pdf) return;
  if (pdf->fonts) g_hash_table_destroy(pdf->fonts);
  if (pdf->cspaces) g_hash_table_destroy(pdf->cspaces);
  if (pdf->fns) g_hash_table_destroy(pdf->fns);
  if (pdf->pats) g_hash_table_destroy(pdf->pats);
  if (pdf->ocoff) g_hash_table_destroy(pdf->ocoff);
  if (pdf->objstms) g_hash_table_destroy(pdf->objstms);
  if (pdf->dirty) g_hash_table_destroy(pdf->dirty);
  if (pdf->pages) g_array_free(pdf->pages, TRUE);
#ifdef CATS_PDF_WITH_FREETYPE
  if (pdf->ft) FT_Done_FreeType(pdf->ft);
#endif
  if (pdf->arena) g_ptr_array_free(pdf->arena, TRUE);
  g_free(pdf->x); g_free(pdf->cache); g_free(pdf->loading); g_free(pdf->data);
  g_free(pdf);
}

static inline CatsPdf *cats_pdf_open(const guint8 *data, gsize size, GError **error)
{
  if (!cats_pdf_detect(data, size)) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_DATA, "Not a PDF document");
    return NULL;
  }
  if (size > CATS_PDF__MAX_FILE) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_LIMIT, "PDF document is too large");
    return NULL;
  }
  CatsPdf *pdf = g_new0(CatsPdf, 1);
  pdf->data = g_malloc(size + 1);
  memcpy(pdf->data, data, size);
  pdf->data[size] = 0;
  pdf->size = size;
  for (gsize i = 0; i + 5 <= MIN(size, (gsize)1029); i++) if (!memcmp(data + i, "%PDF-", 5)) { pdf->base = i; break; }
  pdf->arena = pdf__arena_new();
  pdf->pages = g_array_new(FALSE, TRUE, sizeof(PPage));
  pdf->objstms = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, pdf__objstm_free);
  pdf->dirty = g_hash_table_new(g_direct_hash, g_direct_equal);
  pdf__grow(pdf, 64);
  gsize sx = (gsize)-1;
  gsize tail = size > 4096 ? size - 4096 : 0;
  for (gsize p = size; p > tail + 9;) {
    p--;
    if (data[p] == 's' && p + 9 <= size && !memcmp(data + p, "startxref", 9)) {
      PLex L = {data, size, p + 9, pdf->arena, FALSE};
      PObj *o = pdf__lex_obj(&L, 0);
      if (o && o->type == PO_INT && o->v.i >= 0) sx = (gsize)o->v.i;
      break;
    }
  }
  gboolean ok = sx != (gsize)-1 && pdf__read_xrefs(pdf, sx);
  if (ok) {
    pdf->root = pdf__dget(pdf, pdf->trailer, "Root");
    if (!pdf->root || pdf->root->type != PO_DICT || !pdf__dget(pdf, pdf->root, "Pages")) ok = FALSE;
  }
  if (ok) {
    pdf__load_pages(pdf);
    if (!pdf->pages->len) ok = FALSE;
  }
  if (!ok) {
    pdf__rebuild(pdf);
    pdf->root = pdf->trailer ? pdf__dget(pdf, pdf->trailer, "Root") : NULL;
    if (pdf->root && pdf->root->type == PO_DICT) pdf__load_pages(pdf);
  }
  if (pdf->trailer && pdf__dget(pdf, pdf->trailer, "Encrypt")) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_ENCRYPTED, "Encrypted PDF documents are not supported");
    cats_pdf_free(pdf);
    return NULL;
  }
  if (!pdf->root || pdf->root->type != PO_DICT || !pdf->pages->len) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_DATA, "PDF document has no readable pages");
    cats_pdf_free(pdf);
    return NULL;
  }
  pdf->nx_orig = 0;
  for (guint i = pdf->nx; i > 0; i--) if (pdf->x[i - 1].type != 255 && pdf->x[i - 1].type != 0) { pdf->nx_orig = i; break; }
  PObj *sz = pdf->trailer ? pdf__dget(pdf, pdf->trailer, "Size") : NULL;
  if (sz && sz->type == PO_INT && sz->v.i > (gint64)pdf->nx_orig && sz->v.i < CATS_PDF__MAX_OBJECTS) pdf->nx_orig = (guint)sz->v.i;
  pdf__grow(pdf, pdf->nx_orig + 1);
  pdf->nx_orig = MAX(pdf->nx_orig, 1u);
  pdf->next = pdf->nx_orig;
  pdf->fonts = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, pdf__free_font);
  pdf->cspaces = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, pdf__free_cs);
  pdf->fns = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, pdf__free_fn);
  pdf->pats = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, pdf__free_pat);
  return pdf;
}

static inline int cats_pdf_page_count(const CatsPdf *pdf) { return pdf ? (int)pdf->pages->len : 0; }

static PPage *pdf__page(CatsPdf *pdf, int i)
{
  if (!pdf || i < 0 || i >= (int)pdf->pages->len) return NULL;
  return &g_array_index(pdf->pages, PPage, i);
}

static inline int cats_pdf_page_rotation(CatsPdf *pdf, int page)
{
  PPage *p = pdf__page(pdf, page);
  return p ? p->rotate : 0;
}

static inline gboolean cats_pdf_page_size(CatsPdf *pdf, int page, double *width, double *height)
{
  PPage *p = pdf__page(pdf, page);
  if (!p) return FALSE;
  double w = p->box[2] - p->box[0], h = p->box[3] - p->box[1];
  if (p->rotate == 90 || p->rotate == 270) { double t = w; w = h; h = t; }
  if (width) *width = w;
  if (height) *height = h;
  return TRUE;
}

/* user space -> device matrix for a width x height raster of the whole page */
static inline gboolean cats_pdf_page_matrix(CatsPdf *pdf, int page, double width, double height, cairo_matrix_t *m)
{
  PPage *p = pdf__page(pdf, page);
  if (!p) return FALSE;
  double x0 = p->box[0], y0 = p->box[1], x1 = p->box[2], y1 = p->box[3], bw = x1 - x0, bh = y1 - y0;
  switch (p->rotate) {
  case 90: { double sx = width / bh, sy = height / bw; cairo_matrix_init(m, 0, sy, sx, 0, -y0 * sx, -x0 * sy); break; }
  case 180: { double sx = width / bw, sy = height / bh; cairo_matrix_init(m, -sx, 0, 0, sy, x1 * sx, -y0 * sy); break; }
  case 270: { double sx = width / bh, sy = height / bw; cairo_matrix_init(m, 0, -sy, -sx, 0, y1 * sx, x1 * sy); break; }
  default: { double sx = width / bw, sy = height / bh; cairo_matrix_init(m, sx, 0, 0, -sy, -x0 * sx, y1 * sy); break; }
  }
  return TRUE;
}

/* ------------------------------------------------------------------ functions */

typedef struct { gint8 op; double val; int jmp; } PIns;

typedef struct PFn {
  int type, m, n;
  double dom[32], rng[32];
  gboolean has_rng;
  int size[8], bps;
  double enc[16], dec[16];
  guint8 *samp;
  gsize nsamp;
  double c0[16], c1[16], N;
  int k;
  struct PFn **fns;
  double bounds[64], enc3[130];
  PIns *prog;
  int nprog;
} PFn;

enum { PS_NUM, PS_ABS, PS_ADD, PS_ATAN, PS_CEIL, PS_COS, PS_CVI, PS_CVR, PS_DIV, PS_EXP, PS_FLOOR, PS_IDIV, PS_LN,
       PS_LOG, PS_MOD, PS_MUL, PS_NEG, PS_ROUND, PS_SIN, PS_SQRT, PS_SUB, PS_TRUNC, PS_AND, PS_BITSHIFT, PS_EQ,
       PS_FALSE, PS_GE, PS_GT, PS_LE, PS_LT, PS_NE, PS_NOT, PS_OR, PS_TRUE, PS_XOR, PS_COPY, PS_DUP, PS_EXCH,
       PS_INDEX, PS_POP, PS_ROLL, PS_JZ, PS_JMP };

static const char *const pdf__ps_names[] = {"", "abs", "add", "atan", "ceiling", "cos", "cvi", "cvr", "div", "exp", "floor",
  "idiv", "ln", "log", "mod", "mul", "neg", "round", "sin", "sqrt", "sub", "truncate", "and", "bitshift", "eq", "false",
  "ge", "gt", "le", "lt", "ne", "not", "or", "true", "xor", "copy", "dup", "exch", "index", "pop", "roll"};

static gboolean pdf__ps_block(PLex *L, GArray *code, int depth)
{
  if (depth > 32) return FALSE;
  for (;;) {
    PObj *t = pdf__lex_obj(L, 0);
    if (!t) return FALSE;
    if (t->type == PO_KW && !strcmp(t->v.name, "}")) return TRUE;
    if (t->type == PO_KW && !strcmp(t->v.name, "{")) {
      GArray *a = g_array_new(FALSE, FALSE, sizeof(PIns)), *b = NULL;
      gboolean ok = pdf__ps_block(L, a, depth + 1);
      pdf__skip(L);
      if (ok && L->pos < L->n && L->d[L->pos] == '{') {
        L->pos++;
        b = g_array_new(FALSE, FALSE, sizeof(PIns));
        ok = pdf__ps_block(L, b, depth + 1);
      }
      PObj *kw = ok ? pdf__lex_obj(L, 0) : NULL;
      if (!kw || kw->type != PO_KW) ok = FALSE;
      if (ok) {
        PIns jz = {PS_JZ, 0, 0};
        guint jzpos = code->len;
        g_array_append_val(code, jz);
        { int base = (int)code->len; for (guint i = 0; i < a->len; i++) { PIns x = g_array_index(a, PIns, i); if (x.op == PS_JZ || x.op == PS_JMP) x.jmp += base; g_array_append_val(code, x); } }
        if (b) {
          PIns jm = {PS_JMP, 0, 0};
          guint jmpos = code->len;
          g_array_append_val(code, jm);
          g_array_index(code, PIns, jzpos).jmp = (int)code->len;
          { int base = (int)code->len; for (guint i = 0; i < b->len; i++) { PIns x = g_array_index(b, PIns, i); if (x.op == PS_JZ || x.op == PS_JMP) x.jmp += base; g_array_append_val(code, x); } }
          g_array_index(code, PIns, jmpos).jmp = (int)code->len;
        } else g_array_index(code, PIns, jzpos).jmp = (int)code->len;
      }
      g_array_free(a, TRUE);
      if (b) g_array_free(b, TRUE);
      if (!ok) return FALSE;
      continue;
    }
    if (pdf__is_num(t)) { PIns x = {PS_NUM, pdf__num(t, 0), 0}; g_array_append_val(code, x); continue; }
    if (t->type == PO_BOOL) { PIns x = {t->v.b ? PS_TRUE : PS_FALSE, 0, 0}; g_array_append_val(code, x); continue; }
    if (t->type == PO_KW) {
      int op = -1;
      for (guint i = 1; i < G_N_ELEMENTS(pdf__ps_names); i++) if (!strcmp(pdf__ps_names[i], t->v.name)) { op = (int)i; break; }
      if (op < 0) return FALSE;
      PIns x = {(gint8)op, 0, 0};
      g_array_append_val(code, x);
    }
  }
}

static void pdf__ps_run(const PFn *f, const double *in, double *out)
{
  double st[128];
  int sp = 0;
  for (int i = 0; i < f->m && sp < 100; i++) st[sp++] = in[i];
#define POP() (sp > 0 ? st[--sp] : 0.0)
#define PUSH(v) do { if (sp < 120) st[sp++] = (v); } while (0)
  int budget = 100000;
  for (int pc = 0; pc < f->nprog && budget-- > 0; pc++) {
    const PIns *x = &f->prog[pc];
    double a, b;
    switch (x->op) {
    case PS_NUM: PUSH(x->val); break;
    case PS_ABS: a = POP(); PUSH(fabs(a)); break;
    case PS_ADD: b = POP(); a = POP(); PUSH(a + b); break;
    case PS_SUB: b = POP(); a = POP(); PUSH(a - b); break;
    case PS_MUL: b = POP(); a = POP(); PUSH(a * b); break;
    case PS_DIV: b = POP(); a = POP(); PUSH(b != 0 ? a / b : 0); break;
    case PS_IDIV: b = POP(); a = POP(); PUSH((long)b ? (double)((long)a / (long)b) : 0); break;
    case PS_MOD: b = POP(); a = POP(); PUSH((long)b ? (double)((long)a % (long)b) : 0); break;
    case PS_NEG: a = POP(); PUSH(-a); break;
    case PS_ATAN: b = POP(); a = POP(); { double r = atan2(a, b) * 180 / M_PI; if (r < 0) r += 360; PUSH(r); } break;
    case PS_CEIL: a = POP(); PUSH(ceil(a)); break;
    case PS_FLOOR: a = POP(); PUSH(floor(a)); break;
    case PS_ROUND: a = POP(); PUSH(floor(a + 0.5)); break;
    case PS_TRUNC: case PS_CVI: a = POP(); PUSH(trunc(a)); break;
    case PS_CVR: break;
    case PS_COS: a = POP(); PUSH(cos(a * M_PI / 180)); break;
    case PS_SIN: a = POP(); PUSH(sin(a * M_PI / 180)); break;
    case PS_EXP: b = POP(); a = POP(); PUSH(pow(a, b)); break;
    case PS_LN: a = POP(); PUSH(a > 0 ? log(a) : 0); break;
    case PS_LOG: a = POP(); PUSH(a > 0 ? log10(a) : 0); break;
    case PS_SQRT: a = POP(); PUSH(a > 0 ? sqrt(a) : 0); break;
    case PS_AND: b = POP(); a = POP(); PUSH((double)((long)a & (long)b)); break;
    case PS_OR: b = POP(); a = POP(); PUSH((double)((long)a | (long)b)); break;
    case PS_XOR: b = POP(); a = POP(); PUSH((double)((long)a ^ (long)b)); break;
    case PS_NOT: a = POP(); PUSH(a == 0 || a == 1 ? 1 - a : (double)(~(long)a)); break;
    case PS_BITSHIFT: b = POP(); a = POP(); PUSH((double)((long)b >= 0 ? (long)a << ((long)b & 31) : (long)a >> ((long)-b & 31))); break;
    case PS_EQ: b = POP(); a = POP(); PUSH(a == b); break;
    case PS_NE: b = POP(); a = POP(); PUSH(a != b); break;
    case PS_GE: b = POP(); a = POP(); PUSH(a >= b); break;
    case PS_GT: b = POP(); a = POP(); PUSH(a > b); break;
    case PS_LE: b = POP(); a = POP(); PUSH(a <= b); break;
    case PS_LT: b = POP(); a = POP(); PUSH(a < b); break;
    case PS_TRUE: PUSH(1); break;
    case PS_FALSE: PUSH(0); break;
    case PS_POP: (void)POP(); break;
    case PS_DUP: a = POP(); PUSH(a); PUSH(a); break;
    case PS_EXCH: b = POP(); a = POP(); PUSH(b); PUSH(a); break;
    case PS_COPY: { int n = (int)POP(); if (n > 0 && n <= sp && sp + n < 120) { memmove(st + sp, st + sp - n, (size_t)n * sizeof(double)); sp += n; } break; }
    case PS_INDEX: { int n = (int)POP(); if (n >= 0 && n < sp) { double v = st[sp - 1 - n]; PUSH(v); } break; }
    case PS_ROLL: {
      int j = (int)POP(), n = (int)POP();
      if (n > 0 && n <= sp) {
        j = ((j % n) + n) % n;
        double tmp[128];
        for (int i = 0; i < n; i++) tmp[(i + j) % n] = st[sp - n + i];
        memcpy(st + sp - n, tmp, (size_t)n * sizeof(double));
      }
      break;
    }
    case PS_JZ: a = POP(); if (a == 0) pc = x->jmp - 1; break;
    case PS_JMP: pc = x->jmp - 1; break;
    default: break;
    }
  }
#undef POP
#undef PUSH
  for (int i = 0; i < f->n; i++) {
    int k = sp - f->n + i;
    out[i] = k >= 0 ? st[k] : 0;
  }
}

static double pdf__clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void pdf__fn_eval(const PFn *f, const double *in, double *out)
{
  double x[16];
  if (f->type == 100) { /* array of single-output functions */
    for (int i = 0; i < f->k; i++) { double o[16] = {0}; pdf__fn_eval(f->fns[i], in, o); out[i] = o[0]; }
    return;
  }
  for (int i = 0; i < f->m && i < 8; i++) x[i] = pdf__clampd(in[i], f->dom[2 * i], f->dom[2 * i + 1]);
  switch (f->type) {
  case 0: {
    int m = MIN(f->m, 6);
    double e[8];
    int i0[8];
    double fr[8];
    for (int i = 0; i < m; i++) {
      double d0 = f->dom[2 * i], d1 = f->dom[2 * i + 1];
      double t = d1 != d0 ? (x[i] - d0) / (d1 - d0) : 0;
      e[i] = pdf__clampd(f->enc[2 * i] + t * (f->enc[2 * i + 1] - f->enc[2 * i]), 0, f->size[i] - 1);
      i0[i] = (int)floor(e[i]);
      if (i0[i] >= f->size[i] - 1) i0[i] = MAX(f->size[i] - 2, 0);
      fr[i] = e[i] - i0[i];
    }
    for (int j = 0; j < f->n; j++) {
      double acc = 0;
      for (int corner = 0; corner < (1 << m); corner++) {
        double wgt = 1;
        gsize idx = 0, stride = 1;
        for (int i = 0; i < m; i++) {
          int bit = (corner >> i) & 1;
          int pos = i0[i] + bit;
          if (pos >= f->size[i]) pos = f->size[i] - 1;
          wgt *= bit ? fr[i] : 1 - fr[i];
          idx += (gsize)pos * stride;
          stride *= (gsize)f->size[i];
        }
        if (wgt == 0) continue;
        gsize sidx = idx * (gsize)f->n + (gsize)j, bitpos = sidx * (gsize)f->bps;
        double s = 0;
        gsize byte = bitpos >> 3;
        if (byte < f->nsamp) {
          switch (f->bps) {
          case 8: s = f->samp[byte]; break;
          case 16: s = byte + 1 < f->nsamp ? (f->samp[byte] << 8) | f->samp[byte + 1] : 0; break;
          case 32: s = byte + 3 < f->nsamp ? ((guint32)f->samp[byte] << 24 | f->samp[byte + 1] << 16 | f->samp[byte + 2] << 8 | f->samp[byte + 3]) : 0; break;
          case 24: s = byte + 2 < f->nsamp ? (f->samp[byte] << 16 | f->samp[byte + 1] << 8 | f->samp[byte + 2]) : 0; break;
          case 12: { guint v = byte + 1 < f->nsamp ? (f->samp[byte] << 8 | f->samp[byte + 1]) : 0; s = (bitpos & 7) ? (v & 0xfff) : (v >> 4); break; }
          default: s = (f->samp[byte] >> (8 - f->bps - (bitpos & 7))) & ((1 << f->bps) - 1);
          }
        }
        acc += wgt * s;
      }
      double mx = f->bps == 32 ? 4294967295.0 : (double)((1u << f->bps) - 1);
      out[j] = f->dec[2 * j] + acc / mx * (f->dec[2 * j + 1] - f->dec[2 * j]);
    }
    break;
  }
  case 2:
    for (int j = 0; j < f->n; j++) out[j] = f->c0[j] + (f->N == 1 ? x[0] : pow(x[0], f->N)) * (f->c1[j] - f->c0[j]);
    break;
  case 3: {
    int i = 0;
    while (i < f->k - 1 && x[0] >= f->bounds[i + 1] && f->bounds[i + 1] < f->dom[1]) i++;
    double lo = f->bounds[i], hi = f->bounds[i + 1];
    double e0 = f->enc3[2 * i], e1 = f->enc3[2 * i + 1];
    double t = hi != lo ? e0 + (x[0] - lo) / (hi - lo) * (e1 - e0) : e0;
    pdf__fn_eval(f->fns[i], &t, out);
    break;
  }
  case 4:
    pdf__ps_run(f, x, out);
    break;
  default:
    for (int j = 0; j < f->n; j++) out[j] = 0;
  }
  if (f->has_rng && f->type != 3) for (int j = 0; j < f->n; j++) out[j] = pdf__clampd(out[j], f->rng[2 * j], f->rng[2 * j + 1]);
}

static void pdf__free_fn(gpointer p)
{
  PFn *f = p;
  if (!f) return;
  for (int i = 0; i < f->k && f->fns; i++) pdf__free_fn(f->fns[i]);
  g_free(f->fns); g_free(f->samp); g_free(f->prog); g_free(f);
}

static PFn *pdf__fn_make(CatsPdf *pdf, PObj *o, int depth)
{
  o = pdf__res(pdf, o);
  if (!o || depth > 8) return NULL;
  if (o->type == PO_ARR) {
    PFn *f = g_new0(PFn, 1);
    f->type = 100;
    f->k = (int)MIN(o->v.a->len, 16u);
    f->fns = g_new0(PFn *, f->k + 1);
    for (int i = 0; i < f->k; i++) {
      f->fns[i] = pdf__fn_make(pdf, g_ptr_array_index(o->v.a, i), depth + 1);
      if (!f->fns[i]) { f->k = i; pdf__free_fn(f); return NULL; }
      f->m = f->fns[i]->m;
    }
    f->n = f->k;
    return f;
  }
  if (o->type != PO_DICT) return NULL;
  PFn *f = g_new0(PFn, 1);
  f->type = (int)pdf__dnum(pdf, o, "FunctionType", -1);
  int nd = pdf__nums(pdf, pdf__dget(pdf, o, "Domain"), f->dom, 32) / 2;
  f->m = MAX(nd, 1);
  if (nd < 1) { f->dom[0] = 0; f->dom[1] = 1; }
  int nr = pdf__nums(pdf, pdf__dget(pdf, o, "Range"), f->rng, 32) / 2;
  f->has_rng = nr > 0;
  f->n = nr;
  if (f->m > 8) goto fail;
  switch (f->type) {
  case 0: {
    gsize len;
    const char *stop;
    if (!f->has_rng) goto fail;
    double sz[8];
    int ns = pdf__nums(pdf, pdf__dget(pdf, o, "Size"), sz, 8);
    if (ns < f->m) goto fail;
    gsize total = 1;
    for (int i = 0; i < f->m; i++) { f->size[i] = MAX((int)sz[i], 1); total *= (gsize)f->size[i]; if (total > (1u << 26)) goto fail; }
    f->bps = (int)pdf__dnum(pdf, o, "BitsPerSample", 8);
    if (f->bps < 1 || f->bps > 32) goto fail;
    if (pdf__nums(pdf, pdf__dget(pdf, o, "Encode"), f->enc, 16) < 2 * f->m) for (int i = 0; i < f->m; i++) { f->enc[2 * i] = 0; f->enc[2 * i + 1] = f->size[i] - 1; }
    if (pdf__nums(pdf, pdf__dget(pdf, o, "Decode"), f->dec, 32) < 2 * f->n) memcpy(f->dec, f->rng, sizeof f->dec);
    f->samp = pdf__stream(pdf, o, &len, &stop, NULL);
    f->nsamp = len;
    if (!f->samp) goto fail;
    break;
  }
  case 2: {
    for (int i = 0; i < 16; i++) { f->c0[i] = 0; f->c1[i] = 1; }
    int a = pdf__nums(pdf, pdf__dget(pdf, o, "C0"), f->c0, 16), b = pdf__nums(pdf, pdf__dget(pdf, o, "C1"), f->c1, 16);
    f->N = pdf__dnum(pdf, o, "N", 1);
    if (!f->n) f->n = MAX(MAX(a, b), 1);
    if (f->n > 16) goto fail;
    break;
  }
  case 3: {
    PObj *fa = pdf__dget(pdf, o, "Functions");
    f->k = (int)MIN(pdf__alen(fa), 60u);
    if (f->k < 1) goto fail;
    f->fns = g_new0(PFn *, f->k + 1);
    for (int i = 0; i < f->k; i++) {
      f->fns[i] = pdf__fn_make(pdf, g_ptr_array_index(fa->v.a, i), depth + 1);
      if (!f->fns[i]) { f->k = i; goto fail; }
    }
    f->n = f->fns[0]->n;
    f->bounds[0] = f->dom[0];
    double bd[64];
    int nb = pdf__nums(pdf, pdf__dget(pdf, o, "Bounds"), bd, 64);
    for (int i = 0; i < f->k - 1; i++) f->bounds[i + 1] = i < nb ? bd[i] : f->dom[1];
    f->bounds[f->k] = f->dom[1];
    if (pdf__nums(pdf, pdf__dget(pdf, o, "Encode"), f->enc3, 130) < 2 * f->k) for (int i = 0; i < f->k; i++) { f->enc3[2 * i] = 0; f->enc3[2 * i + 1] = 1; }
    break;
  }
  case 4: {
    gsize len;
    const char *stop;
    guint8 *src = pdf__stream(pdf, o, &len, &stop, NULL);
    if (!src || !f->has_rng) { g_free(src); goto fail; }
    GPtrArray *tmp = pdf__arena_new();
    PLex L = {src, len, 0, tmp, FALSE};
    PObj *open = pdf__lex_obj(&L, 0);
    GArray *code = g_array_new(FALSE, FALSE, sizeof(PIns));
    gboolean ok = open && open->type == PO_KW && !strcmp(open->v.name, "{") && pdf__ps_block(&L, code, 0);
    if (ok) {
      f->nprog = (int)code->len;
      f->prog = g_memdup2(code->data, code->len * sizeof(PIns) + 1);
    }
    g_array_free(code, TRUE);
    g_ptr_array_free(tmp, TRUE);
    g_free(src);
    if (!ok) goto fail;
    break;
  }
  default: goto fail;
  }
  if (f->n < 1 || f->n > 16) goto fail;
  return f;
fail:
  pdf__free_fn(f);
  return NULL;
}

static PFn *pdf__fn_load(CatsPdf *pdf, PObj *o)
{
  o = pdf__res(pdf, o);
  if (!o) return NULL;
  if (g_hash_table_contains(pdf->fns, o)) return g_hash_table_lookup(pdf->fns, o);
  PFn *f = pdf__fn_make(pdf, o, 0);
  g_hash_table_insert(pdf->fns, o, f);
  return f;
}

/* ------------------------------------------------------------------ colour spaces */

enum { CS_GRAY, CS_RGB, CS_CMYK, CS_LAB, CS_INDEXED, CS_SEP, CS_PATTERN };

typedef struct PCS {
  int kind, n;
  struct PCS *base;
  PFn *tint;
  guint8 *lut;
  int hival;
  double wp[3], lab[4];
  gboolean none;
} PCS;

static PCS pdf__cs_gray = {CS_GRAY, 1, NULL, NULL, NULL, 0, {0}, {0}, FALSE};
static PCS pdf__cs_rgb = {CS_RGB, 3, NULL, NULL, NULL, 0, {0}, {0}, FALSE};
static PCS pdf__cs_cmyk = {CS_CMYK, 4, NULL, NULL, NULL, 0, {0}, {0}, FALSE};
static PCS pdf__cs_pattern = {CS_PATTERN, 0, NULL, NULL, NULL, 0, {0}, {0}, FALSE};

static void pdf__free_cs(gpointer p)
{
  PCS *c = p;
  if (c && c != &pdf__cs_gray && c != &pdf__cs_rgb && c != &pdf__cs_cmyk && c != &pdf__cs_pattern) { g_free(c->lut); g_free(c); }
}

static void pdf__cmyk_rgb(double c, double m, double y, double k, double *rgb)
{
  c = pdf__clampd(c, 0, 1); m = pdf__clampd(m, 0, 1); y = pdf__clampd(y, 0, 1); k = pdf__clampd(k, 0, 1);
  double r = 255 + c * (-4.387332384609988 * c + 54.48615194189176 * m + 18.82290502165302 * y + 212.25662451639585 * k - 285.2331026137004) +
             m * (1.7149763477362134 * m - 5.6096736904047315 * y - 17.873870861415444 * k - 5.497006427196366) +
             y * (-2.5217340131683033 * y - 21.248923337353073 * k + 17.5119270841813) + k * (-21.86122147463605 * k - 189.48180835922747);
  double g = 255 + c * (8.841041422036149 * c + 60.118027045597366 * m + 6.871425592049007 * y + 31.159100130055922 * k - 79.2970844816548) +
             m * (-15.310361306967817 * m + 17.575251261109482 * y + 131.35250912493976 * k - 190.9453302588951) +
             y * (4.444339102852739 * y + 9.8632861493405 * k - 24.86741582555878) + k * (-20.737325471181034 * k - 187.80453709719578);
  double b = 255 + c * (0.8842522430003296 * c + 8.078677503112928 * m + 30.89978309703729 * y - 0.23883238689178934 * k - 14.183576799673286) +
             m * (10.49593273432072 * m + 63.02378494754052 * y + 50.606957656360734 * k - 112.23884253719248) +
             y * (0.03296041114873217 * y + 115.60384449646641 * k - 193.58209356861505) + k * (-22.33816807309886 * k - 180.12613974708367);
  rgb[0] = pdf__clampd(r / 255, 0, 1); rgb[1] = pdf__clampd(g / 255, 0, 1); rgb[2] = pdf__clampd(b / 255, 0, 1);
}

static void pdf__cs_rgb_of(const PCS *cs, const double *c, double *rgb)
{
  switch (cs->kind) {
  case CS_GRAY: rgb[0] = rgb[1] = rgb[2] = pdf__clampd(c[0], 0, 1); break;
  case CS_RGB: for (int i = 0; i < 3; i++) rgb[i] = pdf__clampd(c[i], 0, 1); break;
  case CS_CMYK: pdf__cmyk_rgb(c[0], c[1], c[2], c[3], rgb); break;
  case CS_LAB: {
    double L = pdf__clampd(c[0], 0, 100), a = pdf__clampd(c[1], cs->lab[0], cs->lab[1]), b = pdf__clampd(c[2], cs->lab[2], cs->lab[3]);
    double M = (L + 16) / 116, Lx = M + a / 500, Nz = M - b / 200;
#define LF(t) ((t) >= 6.0 / 29 ? (t) * (t) * (t) : 108.0 / 841 * ((t) - 4.0 / 29))
    double X = cs->wp[0] * LF(Lx), Y = cs->wp[1] * LF(M), Z = cs->wp[2] * LF(Nz);
#undef LF
    double lin[3] = {3.2406 * X - 1.5372 * Y - 0.4986 * Z, -0.9689 * X + 1.8758 * Y + 0.0415 * Z, 0.0557 * X - 0.2040 * Y + 1.0570 * Z};
    for (int i = 0; i < 3; i++) {
      double v = pdf__clampd(lin[i], 0, 1);
      rgb[i] = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1 / 2.4) - 0.055;
    }
    break;
  }
  case CS_INDEXED: {
    int i = (int)pdf__clampd(floor(c[0] + 0.5), 0, cs->hival);
    double comp[8] = {0};
    for (int k = 0; k < cs->base->n && k < 8; k++) comp[k] = cs->lut[(gsize)i * (gsize)cs->base->n + (gsize)k] / 255.0;
    if (cs->base->kind == CS_LAB) { comp[0] *= 100; comp[1] = cs->base->lab[0] + comp[1] * (cs->base->lab[1] - cs->base->lab[0]); comp[2] = cs->base->lab[2] + comp[2] * (cs->base->lab[3] - cs->base->lab[2]); }
    pdf__cs_rgb_of(cs->base, comp, rgb);
    break;
  }
  case CS_SEP: {
    double out[16] = {0};
    if (cs->tint) pdf__fn_eval(cs->tint, c, out);
    else out[0] = 1 - c[0];
    pdf__cs_rgb_of(cs->base, out, rgb);
    break;
  }
  default: rgb[0] = rgb[1] = rgb[2] = 0;
  }
}

static PCS *pdf__cs_load(CatsPdf *pdf, PObj *o, PObj *res, int depth)
{
  if (depth > 6) return NULL;
  PObj *raw = o;
  o = pdf__res(pdf, o);
  if (!o) return NULL;
  if (o->type == PO_NAME) {
    const char *n = o->v.name;
    if (!strcmp(n, "DeviceGray") || !strcmp(n, "G") || !strcmp(n, "CalGray")) return &pdf__cs_gray;
    if (!strcmp(n, "DeviceRGB") || !strcmp(n, "RGB") || !strcmp(n, "CalRGB")) return &pdf__cs_rgb;
    if (!strcmp(n, "DeviceCMYK") || !strcmp(n, "CMYK")) return &pdf__cs_cmyk;
    if (!strcmp(n, "Pattern")) return &pdf__cs_pattern;
    PObj *tab = pdf__dget(pdf, res, "ColorSpace");
    PObj *e = tab ? g_hash_table_lookup(tab->v.d, n) : NULL;
    if (e && !(pdf__res(pdf, e) == o)) return pdf__cs_load(pdf, e, res, depth + 1);
    return NULL;
  }
  if (o->type != PO_ARR || !o->v.a->len) return NULL;
  if (g_hash_table_contains(pdf->cspaces, o)) return g_hash_table_lookup(pdf->cspaces, o);
  (void)raw;
  PObj *h = pdf__aget(pdf, o, 0);
  if (!h || h->type != PO_NAME) return NULL;
  const char *n = h->v.name;
  PCS *cs = NULL;
  if (!strcmp(n, "ICCBased")) {
    PObj *s = pdf__aget(pdf, o, 1);
    int nn = (int)pdf__dnum(pdf, s, "N", 3);
    return nn == 1 ? &pdf__cs_gray : (nn == 4 ? &pdf__cs_cmyk : &pdf__cs_rgb);
  } else if (!strcmp(n, "CalGray") || !strcmp(n, "DeviceGray") || !strcmp(n, "G")) return &pdf__cs_gray;
  else if (!strcmp(n, "CalRGB") || !strcmp(n, "DeviceRGB") || !strcmp(n, "RGB")) return &pdf__cs_rgb;
  else if (!strcmp(n, "DeviceCMYK") || !strcmp(n, "CMYK")) return &pdf__cs_cmyk;
  else if (!strcmp(n, "Lab")) {
    cs = g_new0(PCS, 1);
    cs->kind = CS_LAB; cs->n = 3;
    PObj *d = pdf__aget(pdf, o, 1);
    double wp[3] = {0.9505, 1, 1.089}, rg[4] = {-100, 100, -100, 100};
    pdf__nums(pdf, pdf__dget(pdf, d, "WhitePoint"), wp, 3);
    pdf__nums(pdf, pdf__dget(pdf, d, "Range"), rg, 4);
    memcpy(cs->wp, wp, sizeof wp); memcpy(cs->lab, rg, sizeof rg);
  } else if (!strcmp(n, "Indexed") || !strcmp(n, "I")) {
    PCS *base = pdf__cs_load(pdf, g_ptr_array_index(o->v.a, MIN(1u, o->v.a->len - 1)), res, depth + 1);
    PObj *hv = pdf__aget(pdf, o, 2), *lk = pdf__aget(pdf, o, 3);
    if (!base || !lk || base->kind == CS_INDEXED || base->kind == CS_PATTERN) return NULL;
    int hival = (int)pdf__clampd(pdf__num(hv, 0), 0, 255);
    cs = g_new0(PCS, 1);
    cs->kind = CS_INDEXED; cs->n = 1; cs->base = base; cs->hival = hival;
    gsize need = (gsize)(hival + 1) * (gsize)base->n;
    cs->lut = g_malloc0(need + 1);
    if (lk->type == PO_STR) memcpy(cs->lut, lk->v.s.p, MIN(need, lk->v.s.n));
    else if (lk->has_stream) { gsize l; const char *st; guint8 *dd = pdf__stream(pdf, lk, &l, &st, NULL); if (dd) { memcpy(cs->lut, dd, MIN(need, l)); g_free(dd); } }
  } else if (!strcmp(n, "Separation") || !strcmp(n, "DeviceN")) {
    PCS *alt = pdf__cs_load(pdf, g_ptr_array_index(o->v.a, MIN(2u, o->v.a->len - 1)), res, depth + 1);
    PObj *names = pdf__aget(pdf, o, 1);
    if (!alt || alt->kind == CS_PATTERN) return NULL;
    cs = g_new0(PCS, 1);
    cs->kind = CS_SEP; cs->base = alt;
    cs->n = !strcmp(n, "DeviceN") ? (int)MIN(pdf__alen(names), 16u) : 1;
    if (cs->n < 1) { g_free(cs); return NULL; }
    cs->tint = o->v.a->len > 3 ? pdf__fn_load(pdf, g_ptr_array_index(o->v.a, 3)) : NULL;
    cs->none = names && names->type == PO_NAME && !strcmp(names->v.name, "None");
  } else if (!strcmp(n, "Pattern")) {
    cs = g_new0(PCS, 1);
    cs->kind = CS_PATTERN; cs->n = 0;
    if (o->v.a->len > 1) cs->base = pdf__cs_load(pdf, g_ptr_array_index(o->v.a, 1), res, depth + 1);
  } else return NULL;
  g_hash_table_insert(pdf->cspaces, o, cs);
  return cs;
}

/* ------------------------------------------------------------------ CMaps */

typedef struct { guint32 lo, hi, v; } PCMRange;

typedef struct {
  GArray *space; /* v = byte length */
  GArray *rg;
  gboolean ident, vertical;
} PCMap;

static void pdf__cmap_free(PCMap *c)
{
  if (!c) return;
  g_array_free(c->space, TRUE); g_array_free(c->rg, TRUE); g_free(c);
}

static PCMap *pdf__cmap_new(void)
{
  PCMap *c = g_new0(PCMap, 1);
  c->space = g_array_new(FALSE, FALSE, sizeof(PCMRange));
  c->rg = g_array_new(FALSE, FALSE, sizeof(PCMRange));
  return c;
}

static guint32 pdf__str_code(const PObj *s)
{
  guint32 v = 0;
  for (gsize i = 0; i < s->v.s.n && i < 4; i++) v = (v << 8) | s->v.s.p[i];
  return v;
}

static guint32 pdf__utf16_first(const PObj *s)
{
  if (s->type == PO_NAME) return 0;
  if (s->v.s.n >= 4 && (s->v.s.p[0] & 0xFC) == 0xD8) {
    guint32 hi = (guint32)(s->v.s.p[0] << 8 | s->v.s.p[1]), lo = (guint32)(s->v.s.p[2] << 8 | s->v.s.p[3]);
    return 0x10000 + ((hi - 0xD800) << 10) + (lo - 0xDC00);
  }
  if (s->v.s.n >= 2) return (guint32)(s->v.s.p[0] << 8 | s->v.s.p[1]);
  if (s->v.s.n == 1) return s->v.s.p[0];
  return 0;
}

static int pdf__cmrange_cmp(gconstpointer a, gconstpointer b)
{
  const PCMRange *x = a, *y = b;
  return x->lo < y->lo ? -1 : (x->lo > y->lo ? 1 : 0);
}

static PCMap *pdf__cmap_parse(const guint8 *d, gsize n)
{
  GPtrArray *ar = pdf__arena_new();
  PCMap *cm = pdf__cmap_new();
  PLex L = {d, n, 0, ar, FALSE};
  PObj *prev = NULL;
  int budget = 400000;
  while (budget-- > 0) {
    PObj *t = pdf__lex_obj(&L, 0);
    if (!t) break;
    if (t->type == PO_INT && prev && prev->type == PO_NAME && !strcmp(prev->v.name, "WMode")) cm->vertical = t->v.i == 1;
    if (t->type == PO_KW) {
      const char *k = t->v.name;
      int mode = !strcmp(k, "begincodespacerange") ? 1 : !strcmp(k, "beginbfchar") ? 2 : !strcmp(k, "beginbfrange") ? 3
                 : !strcmp(k, "begincidrange") ? 4 : !strcmp(k, "begincidchar") ? 5 : 0;
      if (mode) {
        gsize imark = ar->len;
        for (;;) {
          PObj *a = pdf__lex_obj(&L, 0);
          if (!a || a->type == PO_KW) break;
          PObj *b = pdf__lex_obj(&L, 0), *c = NULL;
          if (!b) break;
          if (mode == 1 && a->type == PO_STR && b->type == PO_STR) {
            PCMRange r = {pdf__str_code(a), pdf__str_code(b), (guint32)a->v.s.n};
            g_array_append_val(cm->space, r);
          } else if (mode == 2 && a->type == PO_STR) {
            PCMRange r = {pdf__str_code(a), pdf__str_code(a), pdf__utf16_first(b)};
            g_array_append_val(cm->rg, r);
          } else if (mode == 5 && a->type == PO_STR && b->type == PO_INT) {
            PCMRange r = {pdf__str_code(a), pdf__str_code(a), (guint32)b->v.i};
            g_array_append_val(cm->rg, r);
          } else if ((mode == 3 || mode == 4) && a->type == PO_STR && b->type == PO_STR) {
            c = pdf__lex_obj(&L, 0);
            if (!c) break;
            guint32 lo = pdf__str_code(a), hi = pdf__str_code(b);
            if (mode == 4 && c->type == PO_INT) { PCMRange r = {lo, hi, (guint32)c->v.i}; g_array_append_val(cm->rg, r); }
            else if (mode == 3 && c->type == PO_STR) { PCMRange r = {lo, hi, pdf__utf16_first(c)}; g_array_append_val(cm->rg, r); }
            else if (mode == 3 && c->type == PO_ARR) {
              for (guint i = 0; i < c->v.a->len && lo + i <= hi; i++) {
                PObj *e = g_ptr_array_index(c->v.a, i);
                PCMRange r = {lo + i, lo + i, e->type == PO_STR ? pdf__utf16_first(e) : 0};
                g_array_append_val(cm->rg, r);
              }
            }
          }
          g_ptr_array_set_size(ar, imark);
        }
      }
    }
    prev = t;
    if (ar->len > 4096) { prev = NULL; g_ptr_array_set_size(ar, 0); }
  }
  g_array_sort(cm->rg, pdf__cmrange_cmp);
  g_ptr_array_free(ar, TRUE);
  return cm;
}

static gboolean pdf__cmap_lookup(const PCMap *cm, guint32 code, guint32 *out)
{
  if (!cm) return FALSE;
  int lo = 0, hi = (int)cm->rg->len - 1, best = -1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (g_array_index(cm->rg, PCMRange, mid).lo <= code) { best = mid; lo = mid + 1; } else hi = mid - 1;
  }
  /* ranges may overlap a little: scan back a few */
  for (int i = best; i >= 0 && i > best - 8; i--) {
    const PCMRange *r = &g_array_index(cm->rg, PCMRange, i);
    if (code >= r->lo && code <= r->hi) { *out = r->v + (code - r->lo); return TRUE; }
  }
  return FALSE;
}

/* next character code of a string for a CMap with codespace ranges */
static int pdf__cmap_next(const PCMap *cm, const guint8 *s, gsize n, gsize *pos, guint32 *code)
{
  gsize p = *pos;
  if (!cm || !cm->space->len) {
    if (p + 2 <= n) { *code = (guint32)(s[p] << 8 | s[p + 1]); *pos = p + 2; return 2; }
    *code = s[p]; *pos = p + 1;
    return 1;
  }
  guint32 v = 0;
  for (int len = 1; len <= 4 && p + (gsize)len <= n; len++) {
    v = (v << 8) | s[p + (gsize)len - 1];
    for (guint i = 0; i < cm->space->len; i++) {
      const PCMRange *r = &g_array_index(cm->space, PCMRange, i);
      if ((int)r->v != len) continue;
      gboolean ok = TRUE;
      for (int b = 0; b < len; b++) {
        guint32 sh = (guint32)(8 * (len - 1 - b));
        guint32 x = (v >> sh) & 255, l = (r->lo >> sh) & 255, h = (r->hi >> sh) & 255;
        if (x < l || x > h) { ok = FALSE; break; }
      }
      if (ok) { *code = v; *pos = p + (gsize)len; return len; }
    }
  }
  *code = s[p]; *pos = p + 1;
  return 1;
}

/* ------------------------------------------------------------------ fonts */

static const guint16 pdf__winansi_hi[32] = {0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
  0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};

static const guint16 pdf__macroman_hi[128] = {
  0xC4, 0xC5, 0xC7, 0xC9, 0xD1, 0xD6, 0xDC, 0xE1, 0xE0, 0xE2, 0xE4, 0xE3, 0xE5, 0xE7, 0xE9, 0xE8,
  0xEA, 0xEB, 0xED, 0xEC, 0xEE, 0xEF, 0xF1, 0xF3, 0xF2, 0xF4, 0xF6, 0xF5, 0xFA, 0xF9, 0xFB, 0xFC,
  0x2020, 0xB0, 0xA2, 0xA3, 0xA7, 0x2022, 0xB6, 0xDF, 0xAE, 0xA9, 0x2122, 0xB4, 0xA8, 0x2260, 0xC6, 0xD8,
  0x221E, 0xB1, 0x2264, 0x2265, 0xA5, 0xB5, 0x2202, 0x2211, 0x220F, 0x3C0, 0x222B, 0xAA, 0xBA, 0x3A9, 0xE6, 0xF8,
  0xBF, 0xA1, 0xAC, 0x221A, 0x192, 0x2248, 0x2206, 0xAB, 0xBB, 0x2026, 0xA0, 0xC0, 0xC3, 0xD5, 0x152, 0x153,
  0x2013, 0x2014, 0x201C, 0x201D, 0x2018, 0x2019, 0xF7, 0x25CA, 0xFF, 0x178, 0x2044, 0x20AC, 0x2039, 0x203A, 0xFB01, 0xFB02,
  0x2021, 0xB7, 0x201A, 0x201E, 0x2030, 0xC2, 0xCA, 0xC1, 0xCB, 0xC8, 0xCD, 0xCE, 0xCF, 0xCC, 0xD3, 0xD4,
  0xF8FF, 0xD2, 0xDA, 0xDB, 0xD9, 0x131, 0x2C6, 0x2DC, 0xAF, 0x2D8, 0x2D9, 0x2DA, 0xB8, 0x2DD, 0x2DB, 0x2C7};

static const struct { guint8 c; guint16 u; } pdf__std_hi[] = {
  {0x27, 0x2019}, {0x60, 0x2018}, {0xA1, 0xA1}, {0xA2, 0xA2}, {0xA3, 0xA3}, {0xA4, 0x2044}, {0xA5, 0xA5}, {0xA6, 0x192},
  {0xA7, 0xA7}, {0xA8, 0xA4}, {0xA9, 0x27}, {0xAA, 0x201C}, {0xAB, 0xAB}, {0xAC, 0x2039}, {0xAD, 0x203A}, {0xAE, 0xFB01},
  {0xAF, 0xFB02}, {0xB1, 0x2013}, {0xB2, 0x2020}, {0xB3, 0x2021}, {0xB4, 0xB7}, {0xB6, 0xB6}, {0xB7, 0x2022}, {0xB8, 0x201A},
  {0xB9, 0x201E}, {0xBA, 0x201D}, {0xBB, 0xBB}, {0xBC, 0x2026}, {0xBD, 0x2030}, {0xBF, 0xBF}, {0xC1, 0x60}, {0xC2, 0xB4},
  {0xC3, 0x2C6}, {0xC4, 0x2DC}, {0xC5, 0xAF}, {0xC6, 0x2D8}, {0xC7, 0x2D9}, {0xC8, 0xA8}, {0xCA, 0x2DA}, {0xCB, 0xB8},
  {0xCD, 0x2DD}, {0xCE, 0x2DB}, {0xCF, 0x2C7}, {0xD0, 0x2014}, {0xE1, 0xC6}, {0xE3, 0xAA}, {0xE8, 0x141}, {0xE9, 0xD8},
  {0xEA, 0x152}, {0xEB, 0xBA}, {0xF1, 0xE6}, {0xF5, 0x131}, {0xF8, 0x142}, {0xF9, 0xF8}, {0xFA, 0x153}, {0xFB, 0xDF}};

static const struct { const char *n; guint16 u; } pdf__agl[] = {
  {"space", 32}, {"exclam", 33}, {"quotedbl", 34}, {"numbersign", 35}, {"dollar", 36}, {"percent", 37}, {"ampersand", 38},
  {"quotesingle", 39}, {"parenleft", 40}, {"parenright", 41}, {"asterisk", 42}, {"plus", 43}, {"comma", 44}, {"hyphen", 45},
  {"period", 46}, {"slash", 47}, {"zero", 48}, {"one", 49}, {"two", 50}, {"three", 51}, {"four", 52}, {"five", 53}, {"six", 54},
  {"seven", 55}, {"eight", 56}, {"nine", 57}, {"colon", 58}, {"semicolon", 59}, {"less", 60}, {"equal", 61}, {"greater", 62},
  {"question", 63}, {"at", 64}, {"bracketleft", 91}, {"backslash", 92}, {"bracketright", 93}, {"asciicircum", 94},
  {"underscore", 95}, {"grave", 96}, {"braceleft", 123}, {"bar", 124}, {"braceright", 125}, {"asciitilde", 126},
  {"exclamdown", 0xA1}, {"cent", 0xA2}, {"sterling", 0xA3}, {"currency", 0xA4}, {"yen", 0xA5}, {"brokenbar", 0xA6},
  {"section", 0xA7}, {"dieresis", 0xA8}, {"copyright", 0xA9}, {"ordfeminine", 0xAA}, {"guillemotleft", 0xAB},
  {"logicalnot", 0xAC}, {"registered", 0xAE}, {"macron", 0xAF}, {"degree", 0xB0}, {"plusminus", 0xB1}, {"twosuperior", 0xB2},
  {"threesuperior", 0xB3}, {"acute", 0xB4}, {"mu", 0xB5}, {"paragraph", 0xB6}, {"periodcentered", 0xB7}, {"cedilla", 0xB8},
  {"onesuperior", 0xB9}, {"ordmasculine", 0xBA}, {"guillemotright", 0xBB}, {"onequarter", 0xBC}, {"onehalf", 0xBD},
  {"threequarters", 0xBE}, {"questiondown", 0xBF}, {"Agrave", 0xC0}, {"Aacute", 0xC1}, {"Acircumflex", 0xC2}, {"Atilde", 0xC3},
  {"Adieresis", 0xC4}, {"Aring", 0xC5}, {"AE", 0xC6}, {"Ccedilla", 0xC7}, {"Egrave", 0xC8}, {"Eacute", 0xC9},
  {"Ecircumflex", 0xCA}, {"Edieresis", 0xCB}, {"Igrave", 0xCC}, {"Iacute", 0xCD}, {"Icircumflex", 0xCE}, {"Idieresis", 0xCF},
  {"Eth", 0xD0}, {"Ntilde", 0xD1}, {"Ograve", 0xD2}, {"Oacute", 0xD3}, {"Ocircumflex", 0xD4}, {"Otilde", 0xD5},
  {"Odieresis", 0xD6}, {"multiply", 0xD7}, {"Oslash", 0xD8}, {"Ugrave", 0xD9}, {"Uacute", 0xDA}, {"Ucircumflex", 0xDB},
  {"Udieresis", 0xDC}, {"Yacute", 0xDD}, {"Thorn", 0xDE}, {"germandbls", 0xDF}, {"agrave", 0xE0}, {"aacute", 0xE1},
  {"acircumflex", 0xE2}, {"atilde", 0xE3}, {"adieresis", 0xE4}, {"aring", 0xE5}, {"ae", 0xE6}, {"ccedilla", 0xE7},
  {"egrave", 0xE8}, {"eacute", 0xE9}, {"ecircumflex", 0xEA}, {"edieresis", 0xEB}, {"igrave", 0xEC}, {"iacute", 0xED},
  {"icircumflex", 0xEE}, {"idieresis", 0xEF}, {"eth", 0xF0}, {"ntilde", 0xF1}, {"ograve", 0xF2}, {"oacute", 0xF3},
  {"ocircumflex", 0xF4}, {"otilde", 0xF5}, {"odieresis", 0xF6}, {"divide", 0xF7}, {"oslash", 0xF8}, {"ugrave", 0xF9},
  {"uacute", 0xFA}, {"ucircumflex", 0xFB}, {"udieresis", 0xFC}, {"yacute", 0xFD}, {"thorn", 0xFE}, {"ydieresis", 0xFF},
  {"quoteleft", 0x2018}, {"quoteright", 0x2019}, {"quotesinglbase", 0x201A}, {"quotedblleft", 0x201C},
  {"quotedblright", 0x201D}, {"quotedblbase", 0x201E}, {"bullet", 0x2022}, {"endash", 0x2013}, {"emdash", 0x2014},
  {"ellipsis", 0x2026}, {"dagger", 0x2020}, {"daggerdbl", 0x2021}, {"perthousand", 0x2030}, {"guilsinglleft", 0x2039},
  {"guilsinglright", 0x203A}, {"trademark", 0x2122}, {"fi", 0xFB01}, {"fl", 0xFB02}, {"ff", 0xFB00}, {"ffi", 0xFB03},
  {"ffl", 0xFB04}, {"Euro", 0x20AC}, {"florin", 0x192}, {"circumflex", 0x2C6}, {"tilde", 0x2DC}, {"breve", 0x2D8},
  {"dotaccent", 0x2D9}, {"ring", 0x2DA}, {"ogonek", 0x2DB}, {"caron", 0x2C7}, {"hungarumlaut", 0x2DD}, {"OE", 0x152},
  {"oe", 0x153}, {"Scaron", 0x160}, {"scaron", 0x161}, {"Zcaron", 0x17D}, {"zcaron", 0x17E}, {"Ydieresis", 0x178},
  {"fraction", 0x2044}, {"minus", 0x2212}, {"Lslash", 0x141}, {"lslash", 0x142}, {"dotlessi", 0x131}, {"nbspace", 0xA0},
  {"sfthyphen", 0xAD}, {"softhyphen", 0xAD}, {"mu1", 0xB5}, {"Delta", 0x394}, {"Omega", 0x3A9}, {"pi", 0x3C0},
  {"alpha", 0x3B1}, {"beta", 0x3B2}, {"gamma", 0x3B3}, {"delta", 0x3B4}, {"epsilon", 0x3B5}, {"lambda", 0x3BB},
  {"sigma", 0x3C3}, {"theta", 0x3B8}, {"omega", 0x3C9}, {"summation", 0x2211}, {"product", 0x220F}, {"radical", 0x221A},
  {"infinity", 0x221E}, {"integral", 0x222B}, {"notequal", 0x2260}, {"lessequal", 0x2264}, {"greaterequal", 0x2265},
  {"approxequal", 0x2248}, {"partialdiff", 0x2202}, {"lozenge", 0x25CA}, {"arrowleft", 0x2190}, {"arrowright", 0x2192},
  {"arrowup", 0x2191}, {"arrowdown", 0x2193}, {"check", 0x2713}, {"checkmark", 0x2713}};

static guint32 pdf__glyph_uni(const char *n)
{
  if (!n || !*n) return 0;
  size_t l = strlen(n);
  if (l == 1) return (guchar)n[0];
  for (guint i = 0; i < G_N_ELEMENTS(pdf__agl); i++) if (!strcmp(pdf__agl[i].n, n)) return pdf__agl[i].u;
  if (l == 7 && !strncmp(n, "uni", 3)) return (guint32)g_ascii_strtoull(n + 3, NULL, 16);
  if (l >= 5 && l <= 7 && n[0] == 'u' && g_ascii_isxdigit(n[1])) return (guint32)g_ascii_strtoull(n + 1, NULL, 16);
  const char *dot = strchr(n, '.');
  if (dot && dot != n) { char *b = g_strndup(n, (gsize)(dot - n)); guint32 u = pdf__glyph_uni(b); g_free(b); return u; }
  return 0;
}

typedef struct { guint32 lo, hi; double w; } PWRange;

typedef struct PFont {
  int kind; /* 0 simple, 1 Type0, 2 Type3 */
  gboolean embedded, symbolic, truetype, has_widths;
  char *family;
  gboolean bold, italic;
  double w[256];
  double mw, dw, asc, desc;
  guint32 uni[256];
  const char *gname[256];
  GArray *wr;
  PCMap *enc, *tou;
  gboolean ident, uni_enc;
  const char *legacy;
  GHashTable *lcache;
  guint8 *c2g;
  gsize nc2g;
  PObj *cprocs, *res3, *dict;
  double fm[6];
  cairo_font_face_t *tface;
#ifdef CATS_PDF_WITH_FREETYPE
  cairo_font_face_t *cface;
  FT_Face face;
  FT_CharMap cm_uni, cm_sym, cm_mac;
  gint32 gidc[256];
#endif
} PFont;

typedef struct { guint32 code; int nbytes; } PCode;

typedef struct {
  guint32 gid, uni, cid;
  double w; /* 1000 units */
  gboolean space;
} PGlyph;

static void pdf__free_font(gpointer p)
{
  PFont *f = p;
  if (!f) return;
  g_free(f->family);
  if (f->wr) g_array_free(f->wr, TRUE);
  pdf__cmap_free(f->enc); pdf__cmap_free(f->tou);
  if (f->lcache) g_hash_table_destroy(f->lcache);
  g_free(f->c2g);
  if (f->tface) cairo_font_face_destroy(f->tface);
#ifdef CATS_PDF_WITH_FREETYPE
  if (f->cface) cairo_font_face_destroy(f->cface);
#endif
  g_free(f);
}

#ifdef CATS_PDF_WITH_FREETYPE
static FT_Library pdf__ft_lib;
static void pdf__ft_done(void *p)
{
  void **d = p;
  FT_Done_Face((FT_Face)d[0]);
  g_free(d[1]);
  g_free(d);
}
static cairo_user_data_key_t pdf__ft_key;
#endif

static void pdf__font_style(PFont *f, const char *name, double flags)
{
  char *l = g_ascii_strdown(name ? name : "", -1);
  int fl = (int)flags;
  f->bold = strstr(l, "bold") || strstr(l, "black") || strstr(l, "heavy") || strstr(l, "demi") || (fl & 262144);
  f->italic = strstr(l, "italic") || strstr(l, "oblique") || (fl & 64);
  const char *fam = "sans-serif";
  if (strstr(l, "mono") || strstr(l, "courier") || strstr(l, "consolas") || strstr(l, "typewriter") || (fl & 1)) fam = "monospace";
  else if (strstr(l, "gothic") || strstr(l, "sans") || strstr(l, "arial") || strstr(l, "helvetica") || strstr(l, "verdana") || strstr(l, "calibri")) fam = "sans-serif";
  else if (strstr(l, "times") || strstr(l, "serif") || strstr(l, "minion") || strstr(l, "georgia") || strstr(l, "garamond") ||
           strstr(l, "mincho") || strstr(l, "ming") || strstr(l, "song") || strstr(l, "palatino") || strstr(l, "century") ||
           strstr(l, "book") || (fl & 2)) fam = "serif";
  f->family = g_strdup(fam);
  g_free(l);
}

static void pdf__set_enc_base(PFont *f, const char *name)
{
  if (!name) return;
  if (!strcmp(name, "WinAnsiEncoding")) {
    for (int c = 32; c < 256; c++) f->uni[c] = (c >= 0x80 && c < 0xA0) ? pdf__winansi_hi[c - 0x80] : (guint32)c;
    f->uni[127] = 0x2022;
  } else if (!strcmp(name, "MacRomanEncoding")) {
    for (int c = 32; c < 128; c++) f->uni[c] = (guint32)c;
    for (int c = 128; c < 256; c++) f->uni[c] = pdf__macroman_hi[c - 128];
  } else if (!strcmp(name, "StandardEncoding")) {
    for (int c = 32; c < 127; c++) f->uni[c] = (guint32)c;
    for (guint i = 0; i < G_N_ELEMENTS(pdf__std_hi); i++) f->uni[pdf__std_hi[i].c] = pdf__std_hi[i].u;
  }
}

static const char *pdf__legacy_charset(const char *cmap)
{
  if (strstr(cmap, "RKSJ")) return "CP932";
  if (!strncmp(cmap, "EUC-", 4) || strstr(cmap, "-EUC-")) {
    if (strstr(cmap, "GBK") || strstr(cmap, "GB")) return "GBK";
    if (strstr(cmap, "KSC")) return "UHC";
    return "EUC-JP";
  }
  if (strstr(cmap, "GBK") || strstr(cmap, "GBpc") || strstr(cmap, "GB-")) return "GBK";
  if (strstr(cmap, "B5") || strstr(cmap, "ETen")) return "BIG5";
  if (strstr(cmap, "KSC")) return "UHC";
  return NULL;
}

static PFont *pdf__font_make(CatsPdf *pdf, PObj *fd)
{
  PFont *f = g_new0(PFont, 1);
  f->dict = fd;
  for (int i = 0; i < 256; i++) f->w[i] = -1;
  const char *sub = pdf__dname(pdf, fd, "Subtype");
  const char *base = pdf__dname(pdf, fd, "BaseFont");
  if (base && strlen(base) > 7 && base[6] == '+') base += 7;
  PObj *cid = NULL, *desc;
  if (sub && !strcmp(sub, "Type0")) {
    f->kind = 1;
    PObj *df = pdf__aget(pdf, pdf__dget(pdf, fd, "DescendantFonts"), 0);
    if (!df || df->type != PO_DICT) { pdf__free_font(f); return NULL; }
    cid = df;
    desc = pdf__dget(pdf, cid, "FontDescriptor");
    f->dw = pdf__dnum(pdf, cid, "DW", 1000);
    f->wr = g_array_new(FALSE, FALSE, sizeof(PWRange));
    PObj *W = pdf__dget(pdf, cid, "W");
    for (guint i = 0; i < pdf__alen(W);) {
      PObj *a = pdf__aget(pdf, W, i), *b = pdf__aget(pdf, W, i + 1);
      if (!pdf__is_num(a) || !b) break;
      guint32 c0 = (guint32)pdf__num(a, 0);
      if (b->type == PO_ARR) {
        for (guint k = 0; k < b->v.a->len; k++) { PWRange r = {c0 + k, c0 + k, pdf__num(pdf__aget(pdf, b, k), 0)}; g_array_append_val(f->wr, r); }
        i += 2;
      } else {
        PObj *c = pdf__aget(pdf, W, i + 2);
        PWRange r = {c0, (guint32)pdf__num(b, 0), pdf__num(c, 0)};
        g_array_append_val(f->wr, r);
        i += 3;
      }
    }
    PObj *enc = pdf__dget(pdf, fd, "Encoding");
    if (enc && enc->type == PO_NAME) {
      const char *en = enc->v.name;
      if (!strncmp(en, "Identity", 8)) f->ident = TRUE;
      else if (strstr(en, "UCS2") || strstr(en, "UTF16")) { f->uni_enc = TRUE; f->ident = TRUE; }
      else if ((f->legacy = pdf__legacy_charset(en)) != NULL) {
        f->lcache = g_hash_table_new(g_direct_hash, g_direct_equal);
        f->enc = pdf__cmap_new();
      } else f->ident = TRUE;
      f->tou = NULL;
      if (en[strlen(en) - 1] == 'V') { /* vertical writing: positions are approximated horizontally */ }
    } else if (enc && enc->has_stream) {
      gsize l; const char *st;
      guint8 *d = pdf__stream(pdf, enc, &l, &st, NULL);
      if (d) { f->enc = pdf__cmap_parse(d, l); g_free(d); }
      const PObj *uc = pdf__dget(pdf, enc, "UseCMap");
      if (!f->enc || (!f->enc->rg->len && uc && uc->type == PO_NAME)) f->ident = TRUE;
    } else f->ident = TRUE;
    PObj *c2g = pdf__dget(pdf, cid, "CIDToGIDMap");
    if (c2g && c2g->has_stream) { f->c2g = pdf__stream(pdf, c2g, &f->nc2g, &(const char *){NULL}, NULL); }
    f->truetype = pdf__is_name(pdf__dget(pdf, cid, "Subtype"), "CIDFontType2");
  } else if (sub && !strcmp(sub, "Type3")) {
    f->kind = 2;
    desc = NULL;
  } else {
    desc = pdf__dget(pdf, fd, "FontDescriptor");
    f->truetype = sub && !strcmp(sub, "TrueType");
  }
  double flags = pdf__dnum(pdf, desc, "Flags", 0);
  f->symbolic = ((int)flags & 4) && !((int)flags & 32);
  f->asc = pdf__dnum(pdf, desc, "Ascent", 800) / 1000;
  f->desc = pdf__dnum(pdf, desc, "Descent", -200) / 1000;
  if (f->desc > 0) f->desc = -f->desc;
  if (f->asc <= 0 || f->asc > 2) f->asc = 0.8;
  if (f->desc < -1 || f->desc == 0) f->desc = -0.2;
  pdf__font_style(f, base, flags);
  PObj *tu = pdf__dget(pdf, fd, "ToUnicode");
  if (tu && tu->has_stream) {
    gsize l; const char *st;
    guint8 *d = pdf__stream(pdf, tu, &l, &st, NULL);
    if (d) { f->tou = pdf__cmap_parse(d, l); g_free(d); }
  }
  if (f->kind == 2) {
    f->cprocs = pdf__dget(pdf, fd, "CharProcs");
    f->res3 = pdf__dget(pdf, fd, "Resources");
    double fm[6] = {0.001, 0, 0, 0.001, 0, 0};
    pdf__nums(pdf, pdf__dget(pdf, fd, "FontMatrix"), fm, 6);
    memcpy(f->fm, fm, sizeof fm);
  }
  if (f->kind != 1) {
    /* encoding */
    PObj *enc = pdf__dget(pdf, fd, "Encoding");
    PObj *diff = NULL;
    const char *baseenc = NULL;
    if (enc && enc->type == PO_NAME) baseenc = enc->v.name;
    else if (enc && enc->type == PO_DICT) { baseenc = pdf__dname(pdf, enc, "BaseEncoding"); diff = pdf__dget(pdf, enc, "Differences"); }
    PObj *ff = desc ? (pdf__dget(pdf, desc, "FontFile2") ? pdf__dget(pdf, desc, "FontFile2") : (pdf__dget(pdf, desc, "FontFile3") ? pdf__dget(pdf, desc, "FontFile3") : pdf__dget(pdf, desc, "FontFile"))) : NULL;
    f->embedded = ff && ff->has_stream;
    if (!baseenc && f->kind == 0 && (!f->embedded || !f->symbolic) && !(f->truetype && f->symbolic)) baseenc = f->truetype ? "WinAnsiEncoding" : "StandardEncoding";
    pdf__set_enc_base(f, baseenc);
    guint code = 0;
    for (guint i = 0; i < pdf__alen(diff); i++) {
      PObj *e = pdf__aget(pdf, diff, i);
      if (!e) continue;
      if (pdf__is_num(e)) code = (guint)pdf__num(e, 0);
      else if (e->type == PO_NAME && code < 256) { f->gname[code] = e->v.name; guint32 u = pdf__glyph_uni(e->v.name); if (u) f->uni[code] = u; code++; }
    }
    int first = (int)pdf__dnum(pdf, fd, "FirstChar", 0);
    PObj *wa = pdf__dget(pdf, fd, "Widths");
    f->mw = pdf__dnum(pdf, desc, "MissingWidth", 0);
    double scale = f->kind == 2 ? f->fm[0] * 1000 : 1;
    for (guint i = 0; i < pdf__alen(wa); i++) {
      int c = first + (int)i;
      if (c < 0 || c > 255) continue;
      f->w[c] = pdf__num(pdf__aget(pdf, wa, i), 0) * scale;
      f->has_widths = TRUE;
    }
    if (f->kind == 0 && f->embedded) {
#ifdef CATS_PDF_WITH_FREETYPE
      gsize l; const char *st;
      guint8 *d = pdf__stream(pdf, ff, &l, &st, NULL);
      if (d && l > 4) {
        if (!pdf__ft_lib) FT_Init_FreeType(&pdf__ft_lib);
        FT_Face face;
        if (pdf__ft_lib && !FT_New_Memory_Face(pdf__ft_lib, d, (FT_Long)l, 0, &face)) {
          void **ud = g_new0(void *, 2);
          ud[0] = face; ud[1] = d;
          f->face = face;
          f->cface = cairo_ft_font_face_create_for_ft_face(face, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP);
          cairo_font_face_set_user_data(f->cface, &pdf__ft_key, ud, pdf__ft_done);
          d = NULL;
        }
      }
      g_free(d);
#endif
    }
  } else if (f->embedded == FALSE) {
    PObj *ff = desc ? (pdf__dget(pdf, desc, "FontFile2") ? pdf__dget(pdf, desc, "FontFile2") : (pdf__dget(pdf, desc, "FontFile3") ? pdf__dget(pdf, desc, "FontFile3") : pdf__dget(pdf, desc, "FontFile"))) : NULL;
    f->embedded = ff && ff->has_stream;
#ifdef CATS_PDF_WITH_FREETYPE
    if (f->embedded) {
      gsize l; const char *st;
      guint8 *d = pdf__stream(pdf, ff, &l, &st, NULL);
      if (d && l > 4) {
        if (!pdf__ft_lib) FT_Init_FreeType(&pdf__ft_lib);
        FT_Face face;
        if (pdf__ft_lib && !FT_New_Memory_Face(pdf__ft_lib, d, (FT_Long)l, 0, &face)) {
          void **ud = g_new0(void *, 2);
          ud[0] = face; ud[1] = d;
          f->face = face;
          f->cface = cairo_ft_font_face_create_for_ft_face(face, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP);
          cairo_font_face_set_user_data(f->cface, &pdf__ft_key, ud, pdf__ft_done);
          d = NULL;
        }
      }
      g_free(d);
    }
#endif
  }
#ifdef CATS_PDF_WITH_FREETYPE
  if (f->face) {
    for (int i = 0; i < f->face->num_charmaps; i++) {
      FT_CharMap cm = f->face->charmaps[i];
      if (cm->encoding == FT_ENCODING_UNICODE && !f->cm_uni) f->cm_uni = cm;
      if (cm->platform_id == 3 && cm->encoding_id == 0 && !f->cm_sym) f->cm_sym = cm;
      if (cm->platform_id == 1 && cm->encoding_id == 0 && !f->cm_mac) f->cm_mac = cm;
    }
    for (int i = 0; i < 256; i++) f->gidc[i] = -1;
  }
#endif
  return f;
}

static PFont *pdf__font_load(CatsPdf *pdf, PObj *fd)
{
  if (!fd || fd->type != PO_DICT) return NULL;
  if (g_hash_table_contains(pdf->fonts, fd)) return g_hash_table_lookup(pdf->fonts, fd);
  PFont *f = pdf__font_make(pdf, fd);
  g_hash_table_insert(pdf->fonts, fd, f);
  return f;
}

static guint32 pdf__legacy_uni(PFont *f, guint32 code, int nbytes)
{
  if (!f->legacy) return 0;
  gpointer hit = g_hash_table_lookup(f->lcache, GUINT_TO_POINTER(code + 1));
  if (hit) return GPOINTER_TO_UINT(hit) - 1;
  guint8 b[2] = {(guint8)(code >> 8), (guint8)code};
  gsize rd = 0, wr = 0;
  char *u = g_convert((const char *)(nbytes == 2 ? b : b + 1), nbytes, "UTF-8", f->legacy, &rd, &wr, NULL);
  guint32 r = 0;
  if (u) { r = (guint32)g_utf8_get_char(u); if (wr == 0) r = 0; g_free(u); }
  g_hash_table_insert(f->lcache, GUINT_TO_POINTER(code + 1), GUINT_TO_POINTER(r + 1));
  return r;
}

static PCode pdf__font_next(PFont *f, const guint8 *s, gsize n, gsize *pos)
{
  PCode c = {0, 1};
  if (f->kind != 1) { c.code = s[(*pos)++]; return c; }
  if (f->legacy) {
    guint8 b = s[*pos];
    gboolean two = (b >= 0x81 && b <= 0xFE) && !(!strcmp(f->legacy, "CP932") && b >= 0xA0 && b <= 0xDF) && *pos + 1 < n;
    if (two) { c.code = (guint32)(b << 8 | s[*pos + 1]); c.nbytes = 2; *pos += 2; }
    else { c.code = b; c.nbytes = 1; (*pos)++; }
    return c;
  }
  c.nbytes = pdf__cmap_next(f->enc && f->enc->space->len ? f->enc : NULL, s, n, pos, &c.code);
  return c;
}

static double pdf__fallback_advance(PFont *f, guint32 u)
{
  static cairo_surface_t *surf;
  static cairo_t *cr;
  if (!cr) { surf = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1); cr = cairo_create(surf); }
  cairo_select_font_face(cr, f->family ? f->family : "sans-serif", f->italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                         f->bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(cr, 1000);
  char ch[8] = {0};
  g_unichar_to_utf8(u, ch);
  cairo_text_extents_t e;
  cairo_text_extents(cr, ch, &e);
  return e.x_advance;
}

#ifdef CATS_PDF_WITH_FREETYPE
static guint pdf__ft_simple_gid(PFont *f, guint32 code)
{
  if (f->gidc[code] >= 0) return (guint)f->gidc[code];
  guint g = 0;
  FT_Face face = f->face;
  if (f->gname[code] && FT_HAS_GLYPH_NAMES(face)) g = FT_Get_Name_Index(face, (FT_String *)f->gname[code]);
  if (!g && f->uni[code] && f->cm_uni) { FT_Set_Charmap(face, f->cm_uni); g = FT_Get_Char_Index(face, f->uni[code]); }
  if (!g && f->cm_sym) {
    FT_Set_Charmap(face, f->cm_sym);
    g = FT_Get_Char_Index(face, code);
    if (!g) g = FT_Get_Char_Index(face, 0xF000 + code);
    if (!g) g = FT_Get_Char_Index(face, 0xF100 + code);
  }
  if (!g && f->cm_mac) { FT_Set_Charmap(face, f->cm_mac); g = FT_Get_Char_Index(face, code); }
  if (!g && !FT_Select_Charmap(face, FT_ENCODING_ADOBE_CUSTOM)) g = FT_Get_Char_Index(face, code);
  if (!g && !FT_Select_Charmap(face, FT_ENCODING_ADOBE_STANDARD)) g = FT_Get_Char_Index(face, code);
  if (!g && f->cm_uni) { FT_Set_Charmap(face, f->cm_uni); g = FT_Get_Char_Index(face, code); }
  f->gidc[code] = (gint32)g;
  return g;
}
#endif

static void pdf__font_glyph(PFont *f, PCode c, PGlyph *g)
{
  memset(g, 0, sizeof *g);
  guint32 code = c.code;
  if (f->kind == 1) {
    guint32 cid = code;
    if (f->enc && f->enc->rg->len && !f->legacy) { guint32 v; if (pdf__cmap_lookup(f->enc, code, &v)) cid = v; else cid = 0; }
    g->cid = cid;
    g->w = f->dw;
    for (guint i = 0; i < f->wr->len; i++) {
      const PWRange *r = &g_array_index(f->wr, PWRange, i);
      if (cid >= r->lo && cid <= r->hi) { g->w = r->w; break; }
    }
    if (f->legacy && c.nbytes == 1) g->w = 500;
    guint32 u = 0;
    if (f->tou) pdf__cmap_lookup(f->tou, code, &u);
    if (!u && f->uni_enc) u = code;
    if (!u && f->legacy) u = pdf__legacy_uni(f, code, c.nbytes);
    g->uni = u;
#ifdef CATS_PDF_WITH_FREETYPE
    if (f->face) {
      if (f->c2g) g->gid = (cid * 2 + 1 < f->nc2g) ? (guint32)(f->c2g[cid * 2] << 8 | f->c2g[cid * 2 + 1]) : 0;
      else g->gid = cid;
    }
#endif
    g->space = (c.nbytes == 1 && code == 32) || u == 32;
    return;
  }
  code &= 255;
  g->uni = f->uni[code];
  if (!g->uni && f->tou) pdf__cmap_lookup(f->tou, code, &g->uni);
  if (f->w[code] >= 0) g->w = f->w[code];
  else if (f->kind == 0 && !f->has_widths && g->uni) g->w = f->w[code] = pdf__fallback_advance(f, g->uni);
  else g->w = f->mw;
  g->space = code == 32;
#ifdef CATS_PDF_WITH_FREETYPE
  if (f->face) g->gid = pdf__ft_simple_gid(f, code);
#endif
}

/* Adds the glyph outline to the current path of cr, whose CTM maps one em to one unit with y down. */
static void pdf__font_path(cairo_t *cr, PFont *f, const PGlyph *g)
{
#ifdef CATS_PDF_WITH_FREETYPE
  if (f->face && f->cface) {
    if (g->gid) {
      cairo_glyph_t gl = {g->gid, 0, 0};
      cairo_set_font_face(cr, f->cface);
      cairo_set_font_size(cr, 1);
      cairo_glyph_path(cr, &gl, 1);
    }
    return;
  }
#endif
  if (!g->uni || g->uni < 33 || g->uni == 0xA0) return;
  if (!f->tface) {
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
    cairo_t *t = cairo_create(s);
    cairo_select_font_face(t, f->family ? f->family : "sans-serif", f->italic ? CAIRO_FONT_SLANT_ITALIC : CAIRO_FONT_SLANT_NORMAL,
                           f->bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    f->tface = cairo_font_face_reference(cairo_get_font_face(t));
    cairo_destroy(t);
    cairo_surface_destroy(s);
  }
  char ch[8] = {0};
  g_unichar_to_utf8(g->uni, ch);
  cairo_set_font_face(cr, f->tface);
  cairo_set_font_size(cr, 1);
  if (f->kind == 1 && g->uni >= 0x2E80) { /* CJK substitute: let fontconfig choose */
    cairo_select_font_face(cr, "Noto Sans CJK JP", CAIRO_FONT_SLANT_NORMAL, f->bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 1);
  }
  cairo_text_path(cr, ch);
}

/* ------------------------------------------------------------------ interpreter */

typedef struct {
  double fill[3], stroke[3];
  PCS *fcs, *scs;
  PObj *fpat, *spat;
  double fa, sa;
  double Tc, Tw, Th, Tl, Tfs, Trise;
  int Tmode;
  PFont *font;
  cairo_pattern_t *smask;
} PGS;

typedef struct PCtx {
  CatsPdf *pdf;
  cairo_t *cr;
  PGS gs;
  GArray *stack;
  PObj *res;
  int depth;
  cairo_matrix_t tm, tlm, base;
  gboolean dry, nocolor, clip_pending, clip_eo;
  int hide, W, H;
  GArray *chars;
  int line;
  double last_y, last_h;
  gint64 ops;
  GArray *oc_stack;
  GHashTable *patcache;
  int pat_depth;
} PCtx;

static double pdf__arg(GPtrArray *a, guint i)
{
  if (i >= a->len) return 0;
  double v = pdf__num(g_ptr_array_index(a, i), 0);
  if (!isfinite(v)) return 0;
  return pdf__clampd(v, -1e9, 1e9);
}

static void pdf__gs_init(PGS *g)
{
  memset(g, 0, sizeof *g);
  g->fcs = g->scs = &pdf__cs_gray;
  g->fa = g->sa = 1;
  g->Th = 1;
}

static void pdf__gs_release(PGS *g)
{
  if (g->smask) { cairo_pattern_destroy(g->smask); g->smask = NULL; }
}

static void pdf__gs_copy(PGS *dst, const PGS *src)
{
  *dst = *src;
  if (dst->smask) cairo_pattern_reference(dst->smask);
}

static gboolean pdf__invertible(const cairo_matrix_t *m)
{
  double det = m->xx * m->yy - m->xy * m->yx;
  return isfinite(det) && fabs(det) > 1e-14 && isfinite(m->x0) && isfinite(m->y0);
}

static void pdf__ensure_ocoff(CatsPdf *pdf)
{
  if (pdf->ocinit) return;
  pdf->ocinit = TRUE;
  pdf->ocoff = g_hash_table_new(g_direct_hash, g_direct_equal);
  PObj *ocp = pdf__dget(pdf, pdf->root, "OCProperties");
  PObj *d = pdf__dget(pdf, ocp, "D");
  if (!d) return;
  const char *bs = pdf__dname(pdf, d, "BaseState");
  if (bs && !strcmp(bs, "OFF")) {
    PObj *all = pdf__dget(pdf, ocp, "OCGs");
    for (guint i = 0; i < pdf__alen(all); i++) { PObj *o = pdf__aget(pdf, all, i); if (o && o->num) g_hash_table_add(pdf->ocoff, GUINT_TO_POINTER(o->num)); }
    PObj *on = pdf__dget(pdf, d, "ON");
    for (guint i = 0; i < pdf__alen(on); i++) { PObj *o = pdf__aget(pdf, on, i); if (o && o->num) g_hash_table_remove(pdf->ocoff, GUINT_TO_POINTER(o->num)); }
  }
  PObj *off = pdf__dget(pdf, d, "OFF");
  for (guint i = 0; i < pdf__alen(off); i++) { PObj *o = pdf__aget(pdf, off, i); if (o && o->num) g_hash_table_add(pdf->ocoff, GUINT_TO_POINTER(o->num)); }
}

static gboolean pdf__oc_visible(CatsPdf *pdf, PObj *oc)
{
  if (!oc || oc->type != PO_DICT) return TRUE;
  pdf__ensure_ocoff(pdf);
  if (pdf__is_name(pdf__dget(pdf, oc, "Type"), "OCMD")) {
    PObj *g = pdf__dget(pdf, oc, "OCGs");
    if (!g) return TRUE;
    const char *pol = pdf__dname(pdf, oc, "P");
    if (g->type == PO_DICT) return !g->num || !g_hash_table_contains(pdf->ocoff, GUINT_TO_POINTER(g->num));
    int on = 0, off = 0;
    for (guint i = 0; i < pdf__alen(g); i++) {
      PObj *o = pdf__aget(pdf, g, i);
      if (!o || !o->num) continue;
      if (g_hash_table_contains(pdf->ocoff, GUINT_TO_POINTER(o->num))) off++; else on++;
    }
    if (!pol || !strcmp(pol, "AnyOn")) return on > 0 || !(on + off);
    if (!strcmp(pol, "AllOn")) return off == 0;
    if (!strcmp(pol, "AnyOff")) return off > 0;
    return on == 0;
  }
  return !oc->num || !g_hash_table_contains(pdf->ocoff, GUINT_TO_POINTER(oc->num));
}

static gboolean pdf__vis(const PCtx *x) { return !x->dry && !x->hide; }

static void pdf__run(PCtx *x, const guint8 *d, gsize n, PObj *res);
static void pdf__draw_form(PCtx *x, PObj *form);

static void pdf__paint_begin(PCtx *x) { if (x->gs.smask) cairo_push_group(x->cr); }
static void pdf__paint_end(PCtx *x)
{
  if (!x->gs.smask) return;
  cairo_pop_group_to_source(x->cr);
  cairo_save(x->cr);
  cairo_identity_matrix(x->cr);
  cairo_mask(x->cr, x->gs.smask);
  cairo_restore(x->cr);
}

/* ---- shadings and patterns */

static cairo_pattern_t *pdf__shading_pattern(PCtx *x, PObj *sh, PObj *res)
{
  CatsPdf *pdf = x->pdf;
  int type = (int)pdf__dnum(pdf, sh, "ShadingType", 0);
  PCS *cs = pdf__cs_load(pdf, g_hash_table_lookup(sh->v.d, "ColorSpace"), res, 0);
  if (!cs || cs->kind == CS_PATTERN) cs = &pdf__cs_rgb;
  if (type == 2 || type == 3) {
    double co[6], dom[2] = {0, 1};
    int nc = pdf__nums(pdf, pdf__dget(pdf, sh, "Coords"), co, 6);
    if (nc < (type == 2 ? 4 : 6)) return NULL;
    pdf__nums(pdf, pdf__dget(pdf, sh, "Domain"), dom, 2);
    PFn *fn = pdf__fn_load(pdf, g_hash_table_lookup(sh->v.d, "Function"));
    if (!fn) return NULL;
    gboolean e0 = FALSE, e1 = FALSE;
    PObj *ex = pdf__dget(pdf, sh, "Extend");
    if (ex && ex->type == PO_ARR) {
      PObj *a = pdf__aget(pdf, ex, 0), *b = pdf__aget(pdf, ex, 1);
      e0 = a && a->type == PO_BOOL && a->v.b;
      e1 = b && b->type == PO_BOOL && b->v.b;
    }
    cairo_pattern_t *p = type == 2 ? cairo_pattern_create_linear(co[0], co[1], co[2], co[3])
                                   : cairo_pattern_create_radial(co[0], co[1], co[2], co[3], co[4], co[5]);
    const int N = 64;
    for (int i = 0; i <= N; i++) {
      double t = dom[0] + (dom[1] - dom[0]) * i / N, out[16] = {0}, rgb[3];
      pdf__fn_eval(fn, &t, out);
      pdf__cs_rgb_of(cs, out, rgb);
      cairo_pattern_add_color_stop_rgb(p, (double)i / N, rgb[0], rgb[1], rgb[2]);
    }
    cairo_pattern_set_extend(p, (e0 || e1) ? CAIRO_EXTEND_PAD : CAIRO_EXTEND_NONE);
    return p;
  }
  if (type == 1) {
    double dom[4] = {0, 1, 0, 1}, mt[6] = {1, 0, 0, 1, 0, 0};
    pdf__nums(pdf, pdf__dget(pdf, sh, "Domain"), dom, 4);
    pdf__nums(pdf, pdf__dget(pdf, sh, "Matrix"), mt, 6);
    PFn *fn = pdf__fn_load(pdf, g_hash_table_lookup(sh->v.d, "Function"));
    if (!fn) return NULL;
    const int S = 128;
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, S, S);
    guint32 *px = (guint32 *)cairo_image_surface_get_data(s);
    int stride = cairo_image_surface_get_stride(s) / 4;
    for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) {
      double in[2] = {dom[0] + (dom[1] - dom[0]) * (i + 0.5) / S, dom[2] + (dom[3] - dom[2]) * (j + 0.5) / S}, out[16] = {0}, rgb[3];
      pdf__fn_eval(fn, in, out);
      pdf__cs_rgb_of(cs, out, rgb);
      px[j * stride + i] = 0xFF000000u | ((guint32)(rgb[0] * 255 + 0.5) << 16) | ((guint32)(rgb[1] * 255 + 0.5) << 8) | (guint32)(rgb[2] * 255 + 0.5);
    }
    cairo_surface_mark_dirty(s);
    cairo_pattern_t *p = cairo_pattern_create_for_surface(s);
    cairo_surface_destroy(s);
    /* pattern space = sample grid; domain -> unit via matrix */
    cairo_matrix_t dm, mm, inv;
    cairo_matrix_init(&dm, (dom[1] - dom[0]) / S, 0, 0, (dom[3] - dom[2]) / S, dom[0], dom[2]);
    cairo_matrix_init(&mm, mt[0], mt[1], mt[2], mt[3], mt[4], mt[5]);
    cairo_matrix_multiply(&inv, &dm, &mm); /* grid -> user */
    if (!pdf__invertible(&inv)) { cairo_pattern_destroy(p); return NULL; }
    cairo_matrix_invert(&inv);
    cairo_pattern_set_matrix(p, &inv);
    cairo_pattern_set_filter(p, CAIRO_FILTER_BILINEAR);
    return p;
  }
  return NULL;
}

static void pdf__child_init(PCtx *c, PCtx *parent, cairo_t *cr);

static gboolean pdf__pattern_source(PCtx *x, PObj *pat, const double *rgb, double alpha)
{
  CatsPdf *pdf = x->pdf;
  if (!pat || pat->type != PO_DICT) return FALSE;
  int pt = (int)pdf__dnum(pdf, pat, "PatternType", 0);
  double mt[6] = {1, 0, 0, 1, 0, 0};
  pdf__nums(pdf, pdf__dget(pdf, pat, "Matrix"), mt, 6);
  cairo_matrix_t pm, pb, ctm, inv, T;
  cairo_matrix_init(&pm, mt[0], mt[1], mt[2], mt[3], mt[4], mt[5]);
  cairo_matrix_multiply(&pb, &pm, &x->base);
  if (!pdf__invertible(&pb)) return FALSE;
  cairo_get_matrix(x->cr, &ctm);
  inv = pb;
  cairo_matrix_invert(&inv);
  cairo_matrix_multiply(&T, &ctm, &inv);
  cairo_pattern_t *p = NULL;
  if (pt == 2) {
    PObj *sh = pdf__dget(pdf, pat, "Shading");
    if (!sh || sh->type != PO_DICT) return FALSE;
    p = pdf__shading_pattern(x, sh, x->res);
    if (!p) return FALSE;
    if (pdf__invertible(&T)) cairo_pattern_set_matrix(p, &T);
    cairo_set_source(x->cr, p);
    cairo_pattern_destroy(p);
    return TRUE;
  }
  if (pt == 1 && pat->has_stream && x->pat_depth < 3) {
    double bb[4] = {0, 0, 0, 0};
    if (pdf__nums(pdf, pdf__dget(pdf, pat, "BBox"), bb, 4) < 4) return FALSE;
    double xs = pdf__dnum(pdf, pat, "XStep", bb[2] - bb[0]), ys = pdf__dnum(pdf, pat, "YStep", bb[3] - bb[1]);
    if (fabs(xs) < 1e-6 || fabs(ys) < 1e-6) return FALSE;
    int paint = (int)pdf__dnum(pdf, pat, "PaintType", 1);
    gboolean cacheable = paint == 1;
    if (cacheable && x->patcache && g_hash_table_contains(x->patcache, pat)) p = cairo_pattern_reference(g_hash_table_lookup(x->patcache, pat));
    if (!p) {
      cairo_rectangle_t ext = {MIN(bb[0], bb[2]), MIN(bb[1], bb[3]), fabs(xs), fabs(ys)};
      cairo_surface_t *rec = cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, &ext);
      cairo_t *cr2 = cairo_create(rec);
      PCtx c;
      pdf__child_init(&c, x, cr2);
      c.pat_depth = x->pat_depth + 1;
      cairo_matrix_init_identity(&c.base);
      cairo_rectangle(cr2, MIN(bb[0], bb[2]), MIN(bb[1], bb[3]), fabs(bb[2] - bb[0]), fabs(bb[3] - bb[1]));
      cairo_clip(cr2);
      if (paint == 2) {
        for (int i = 0; i < 3; i++) c.gs.fill[i] = c.gs.stroke[i] = rgb[i];
        c.nocolor = TRUE;
      }
      gsize l; const char *st;
      guint8 *data = pdf__stream(pdf, pat, &l, &st, NULL);
      PObj *pres = pdf__dget(pdf, pat, "Resources");
      if (data) pdf__run(&c, data, l, pres ? pres : x->res);
      g_free(data);
      pdf__gs_release(&c.gs);
      g_array_free(c.stack, TRUE);
      g_array_free(c.oc_stack, TRUE);
      cairo_destroy(cr2);
      p = cairo_pattern_create_for_surface(rec);
      cairo_surface_destroy(rec);
      cairo_pattern_set_extend(p, CAIRO_EXTEND_REPEAT);
      cairo_pattern_set_filter(p, CAIRO_FILTER_BILINEAR);
      if (cacheable) {
        if (!x->patcache) x->patcache = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, (GDestroyNotify)cairo_pattern_destroy);
        g_hash_table_insert(x->patcache, pat, cairo_pattern_reference(p));
      }
    }
    if (pdf__invertible(&T)) cairo_pattern_set_matrix(p, &T);
    cairo_set_source(x->cr, p);
    cairo_pattern_destroy(p);
    return TRUE;
  }
  (void)alpha;
  return FALSE;
}

static gboolean pdf__set_source(PCtx *x, gboolean stroke)
{
  PGS *g = &x->gs;
  PCS *cs = stroke ? g->scs : g->fcs;
  PObj *pat = stroke ? g->spat : g->fpat;
  const double *c = stroke ? g->stroke : g->fill;
  double a = stroke ? g->sa : g->fa;
  if (cs && cs->kind == CS_PATTERN) return pdf__pattern_source(x, pat, c, a);
  cairo_set_source_rgba(x->cr, c[0], c[1], c[2], a);
  return TRUE;
}

/* ---- images */

typedef struct { cairo_surface_t *surf; gboolean mask; int w, h; } PImg;

static guint8 *pdf__samples_to_8(const guint8 *src, gsize srclen, int w, int h, int ncomp, int bpc, gsize *outlen)
{
  gsize row = ((gsize)w * ncomp * bpc + 7) / 8;
  gsize cnt = (gsize)w * ncomp;
  guint8 *out = g_try_malloc0(cnt * (gsize)h + 1);
  if (!out) return NULL;
  *outlen = cnt * (gsize)h;
  for (int y = 0; y < h; y++) {
    gsize base = (gsize)y * row;
    if (base >= srclen) break;
    guint8 *o = out + (gsize)y * cnt;
    if (bpc == 8) memcpy(o, src + base, MIN(cnt, srclen - base));
    else if (bpc == 16) { for (gsize i = 0; i < cnt && base + i * 2 < srclen; i++) o[i] = src[base + i * 2]; }
    else {
      for (gsize i = 0; i < cnt; i++) {
        gsize bit = i * (gsize)bpc, byte = base + (bit >> 3);
        if (byte >= srclen) break;
        int v = (src[byte] >> (8 - bpc - (int)(bit & 7))) & ((1 << bpc) - 1);
        o[i] = (guint8)(v * 255 / ((1 << bpc) - 1));
      }
    }
  }
  return out;
}

/* decodes the pixels of an image dictionary into 8 bit samples; maxv is the sample range before expansion */
static guint8 *pdf__image_samples(CatsPdf *pdf, PObj *img, int *w, int *h, int *ncomp, int *bpc_out, gboolean *jpeg)
{
  gsize len;
  const char *stop = NULL;
  PObj *sp = NULL;
  *jpeg = FALSE;
  guint8 *data = pdf__stream(pdf, img, &len, &stop, &sp);
  if (!data) return NULL;
  if (stop) {
#ifndef CATS_PDF_NO_JPEG
    if (!strcmp(stop, "DCTDecode")) {
      cats_jpeg_image ji;
      memset(&ji, 0, sizeof ji);
      int rc = cats_jpeg_decode(data, len, &ji);
      g_free(data);
      if (rc != 0 || !ji.pixels || ji.width > 32767 || ji.height > 32767) return NULL;
      gsize nbytes = (gsize)ji.width * ji.height * ji.channels;
      guint8 *out = g_try_malloc(nbytes + 1);
      if (out) memcpy(out, ji.pixels, nbytes);
      *w = (int)ji.width; *h = (int)ji.height; *ncomp = (int)ji.channels; *bpc_out = 8; *jpeg = TRUE;
      cats_jpeg_free(ji.pixels);
      return out;
    }
#endif
    g_free(data);
    return NULL;
  }
  return data;
}

static PImg pdf__image_surface(PCtx *x, PObj *img, gboolean inline_img)
{
  CatsPdf *pdf = x->pdf;
  PImg r = {NULL, FALSE, 0, 0};
  int w = (int)pdf__dnum(pdf, img, "Width", 0), h = (int)pdf__dnum(pdf, img, "Height", 0);
  PObj *imo = pdf__dget(pdf, img, "ImageMask");
  gboolean mask = imo && imo->type == PO_BOOL && imo->v.b;
  int bpc = mask ? 1 : (int)pdf__dnum(pdf, img, "BitsPerComponent", 8);
  if (w <= 0 || h <= 0 || (gint64)w * h > (64 << 20)) return r;
  PCS *cs = mask ? &pdf__cs_gray : pdf__cs_load(pdf, g_hash_table_lookup(img->v.d, "ColorSpace"), x->res, 0);
  gboolean jpeg;
  int jw = w, jh = h, jn = 0, jb = 8;
  guint8 *raw = pdf__image_samples(pdf, img, &jw, &jh, &jn, &jb, &jpeg);
  (void)inline_img;
  if (!raw) return r;
  if (jpeg) {
    w = jw; h = jh; bpc = 8;
    if (!cs || cs->n != jn) cs = jn == 1 ? &pdf__cs_gray : (jn == 4 ? &pdf__cs_cmyk : &pdf__cs_rgb);
  }
  if (!cs) { g_free(raw); return r; }
  int nc = cs->n ? cs->n : 1;
  gsize rawlen = jpeg ? (gsize)w * h * nc : ((gsize)w * nc * bpc + 7) / 8 * (gsize)h;
  double dec[32];
  int nd = pdf__nums(pdf, pdf__dget(pdf, img, "Decode"), dec, 32);
  gboolean invert_mask = FALSE;
  if (mask && nd >= 2 && dec[0] > dec[1]) invert_mask = TRUE;
  gboolean idx = cs->kind == CS_INDEXED;
  /* raw 8-bit components (indexed images keep the index) */
  guint8 *s8;
  gsize s8len;
  if (jpeg) { s8 = raw; s8len = rawlen; raw = NULL; }
  else if (idx || mask) {
    gsize row = ((gsize)w * bpc + 7) / 8;
    s8 = g_try_malloc0((gsize)w * h + 1);
    if (!s8) { g_free(raw); return r; }
    s8len = (gsize)w * h;
    for (int y = 0; y < h; y++) for (int xx = 0; xx < w; xx++) {
      gsize bit = (gsize)xx * bpc, byte = (gsize)y * row + (bit >> 3);
      int v = 0;
      if (bpc == 8) v = byte < rawlen ? raw[byte] : 0;
      else if (bpc == 16) v = byte < rawlen ? raw[byte] : 0;
      else v = byte < rawlen ? (raw[byte] >> (8 - bpc - (int)(bit & 7))) & ((1 << bpc) - 1) : 0;
      s8[(gsize)y * w + xx] = (guint8)v;
    }
    g_free(raw);
  } else {
    s8 = pdf__samples_to_8(raw, rawlen, w, h, nc, bpc, &s8len);
    g_free(raw);
    if (!s8) return r;
  }
  /* soft mask / stencil mask */
  guint8 *alpha = NULL;
  int aw = 0, ah = 0;
  PObj *sm = pdf__dget(pdf, img, "SMask");
  PObj *mk = pdf__dget(pdf, img, "Mask");
  if (!mask && sm && sm->has_stream) {
    int mw = (int)pdf__dnum(pdf, sm, "Width", 0), mh = (int)pdf__dnum(pdf, sm, "Height", 0), mb = (int)pdf__dnum(pdf, sm, "BitsPerComponent", 8);
    gboolean j2;
    int a1, a2, a3;
    guint8 *mraw = (mw > 0 && mh > 0 && (gint64)mw * mh < (64 << 20)) ? pdf__image_samples(pdf, sm, &a1, &a2, &a3, &a3, &j2) : NULL;
    if (mraw) {
      gsize l8;
      if (j2) { mw = a1; mh = a2; alpha = g_memdup2(mraw, (gsize)mw * mh * (gsize)MAX(a3, 1)); g_free(mraw); }
      else { alpha = pdf__samples_to_8(mraw, ((gsize)mw * mb + 7) / 8 * (gsize)mh, mw, mh, 1, mb, &l8); g_free(mraw); }
      aw = mw; ah = mh;
      /* a /Matte or a decode inversion is ignored */
    }
  } else if (!mask && mk && mk->has_stream) {
    int mw = (int)pdf__dnum(pdf, mk, "Width", 0), mh = (int)pdf__dnum(pdf, mk, "Height", 0);
    gboolean j2;
    int a1, a2, a3;
    guint8 *mraw = (mw > 0 && mh > 0 && (gint64)mw * mh < (64 << 20)) ? pdf__image_samples(pdf, mk, &a1, &a2, &a3, &a3, &j2) : NULL;
    if (mraw && !j2) {
      gsize l8, rowb = ((gsize)mw + 7) / 8;
      guint8 *m8 = g_try_malloc0((gsize)mw * mh + 1);
      double md[2] = {0, 1};
      pdf__nums(pdf, pdf__dget(pdf, mk, "Decode"), md, 2);
      (void)l8;
      if (m8) {
        for (int y = 0; y < mh; y++) for (int xx = 0; xx < mw; xx++) {
          gsize byte = (gsize)y * rowb + (gsize)xx / 8;
          int bit = byte < G_MAXSIZE ? ((mraw[byte] >> (7 - (xx & 7))) & 1) : 0;
          if (md[0] > md[1]) bit = !bit;
          m8[(gsize)y * mw + xx] = bit ? 0 : 255; /* sample 1 = masked out */
        }
        alpha = m8; aw = mw; ah = mh;
      }
    }
    g_free(mraw);
  }
  PObj *ck = (!mask && mk && mk->type == PO_ARR) ? mk : NULL;
  double key[32];
  int nk = ck ? pdf__nums(pdf, ck, key, 32) : 0;
  int ow = w, oh = h;
  if (alpha && (aw > w || ah > h)) { ow = MAX(w, aw); oh = MAX(h, ah); }
  if ((gint64)ow * oh > (64 << 20)) { ow = w; oh = h; }
  cairo_surface_t *surf = cairo_image_surface_create(mask ? CAIRO_FORMAT_A8 : CAIRO_FORMAT_ARGB32, ow, oh);
  if (cairo_surface_status(surf)) { cairo_surface_destroy(surf); g_free(s8); g_free(alpha); return r; }
  guint8 *px = cairo_image_surface_get_data(surf);
  int stride = cairo_image_surface_get_stride(surf);
  double maxv = bpc == 16 ? 255 : (double)((1 << MIN(bpc, 8)) - 1);
  guint8 lut[256][3];
  gboolean useLut = FALSE;
  if (!mask && (idx || nc == 1)) {
    useLut = TRUE;
    for (int v = 0; v < 256; v++) {
      double c[8] = {0}, rgb[3];
      if (idx) c[0] = v;
      else { double t = v / (jpeg ? 255.0 : (bpc >= 8 ? 255.0 : maxv)); if (!jpeg && bpc < 8) t = v / 255.0; c[0] = nd >= 2 ? dec[0] + t * (dec[1] - dec[0]) : t; if (cs->kind == CS_LAB) c[0] *= 100; }
      if (cs->kind == CS_SEP && !idx) { c[0] = nd >= 2 ? dec[0] + v / 255.0 * (dec[1] - dec[0]) : v / 255.0; }
      pdf__cs_rgb_of(cs, c, rgb);
      lut[v][0] = (guint8)(rgb[0] * 255 + 0.5); lut[v][1] = (guint8)(rgb[1] * 255 + 0.5); lut[v][2] = (guint8)(rgb[2] * 255 + 0.5);
    }
  }
  gboolean simple_rgb = cs->kind == CS_RGB && !nd;
  for (int y = 0; y < oh; y++) {
    int sy = oh == h ? y : (int)((gint64)y * h / oh);
    for (int xx = 0; xx < ow; xx++) {
      int sx = ow == w ? xx : (int)((gint64)xx * w / ow);
      gsize si = ((gsize)sy * w + sx);
      if (mask) {
        int v = si < s8len ? s8[si] : 0;
        gboolean paintit = invert_mask ? v != 0 : v == 0;
        px[(gsize)y * stride + xx] = paintit ? 255 : 0;
        continue;
      }
      guint8 rr, gg, bb, aa = 255;
      if (useLut) { guint8 v = si < s8len ? s8[si] : 0; rr = lut[v][0]; gg = lut[v][1]; bb = lut[v][2]; }
      else {
        const guint8 *p = s8 + si * (gsize)nc;
        if (si * (gsize)nc + (gsize)nc > s8len) { rr = gg = bb = 0; }
        else if (simple_rgb) { rr = p[0]; gg = p[1]; bb = p[2]; }
        else {
          double c[16], rgb[3];
          for (int k = 0; k < nc && k < 16; k++) {
            double t = p[k] / 255.0;
            if (nd >= 2 * (k + 1)) t = dec[2 * k] + t * (dec[2 * k + 1] - dec[2 * k]);
            c[k] = t;
            if (cs->kind == CS_LAB) { if (k == 0) c[k] = t * 100; else c[k] = cs->lab[(k - 1) * 2] + t * (cs->lab[(k - 1) * 2 + 1] - cs->lab[(k - 1) * 2]); }
          }
          pdf__cs_rgb_of(cs, c, rgb);
          rr = (guint8)(rgb[0] * 255 + 0.5); gg = (guint8)(rgb[1] * 255 + 0.5); bb = (guint8)(rgb[2] * 255 + 0.5);
        }
      }
      if (nk >= 2 * nc && !jpeg && bpc <= 8 && !idx) {
        const guint8 *p = s8 + si * (gsize)nc;
        gboolean hit = TRUE;
        for (int k = 0; k < nc; k++) { double v = p[k] * maxv / 255.0; if (v < key[2 * k] - 0.5 || v > key[2 * k + 1] + 0.5) { hit = FALSE; break; } }
        if (hit) aa = 0;
      } else if (nk >= 2 && idx) { if (si < s8len && s8[si] >= key[0] && s8[si] <= key[1]) aa = 0; }
      if (alpha) {
        int ax = aw == ow ? xx : (int)((gint64)xx * aw / ow), ay = ah == oh ? y : (int)((gint64)y * ah / oh);
        aa = alpha[(gsize)ay * aw + ax];
      }
      guint32 v = ((guint32)aa << 24) | ((guint32)(rr * aa / 255) << 16) | ((guint32)(gg * aa / 255) << 8) | (guint32)(bb * aa / 255);
      *(guint32 *)(px + (gsize)y * stride + (gsize)xx * 4) = v;
    }
  }
  cairo_surface_mark_dirty(surf);
  g_free(s8);
  g_free(alpha);
  r.surf = surf; r.mask = mask; r.w = ow; r.h = oh;
  return r;
}

static void pdf__draw_image(PCtx *x, PObj *img, gboolean inl)
{
  if (!pdf__vis(x)) return;
  PImg im = pdf__image_surface(x, img, inl);
  if (!im.surf) return;
  cairo_t *cr = x->cr;
  cairo_save(cr);
  cairo_matrix_t m;
  cairo_matrix_init(&m, 1.0 / im.w, 0, 0, -1.0 / im.h, 0, 1);
  cairo_transform(cr, &m);
  pdf__paint_begin(x);
  if (im.mask) {
    if (pdf__set_source(x, FALSE)) {
      cairo_pattern_t *mp = cairo_pattern_create_for_surface(im.surf);
      cairo_pattern_set_filter(mp, CAIRO_FILTER_GOOD);
      cairo_pattern_set_extend(mp, CAIRO_EXTEND_PAD);
      /* the source (if a pattern) is positioned in the user space of the call, which is now the pixel grid */
      cairo_new_path(cr);
      cairo_rectangle(cr, 0, 0, im.w, im.h);
      cairo_clip(cr);
      cairo_mask(cr, mp);
      cairo_pattern_destroy(mp);
    }
  } else {
    cairo_set_source_surface(cr, im.surf, 0, 0);
    cairo_pattern_t *p = cairo_get_source(cr);
    cairo_pattern_set_filter(p, CAIRO_FILTER_GOOD);
    cairo_pattern_set_extend(p, CAIRO_EXTEND_PAD);
    cairo_new_path(cr);
    cairo_rectangle(cr, 0, 0, im.w, im.h);
    cairo_clip(cr);
    cairo_paint_with_alpha(cr, x->gs.fa);
  }
  pdf__paint_end(x);
  cairo_restore(cr);
  cairo_surface_destroy(im.surf);
}

/* ---- forms, soft masks */

static void pdf__child_init(PCtx *c, PCtx *parent, cairo_t *cr)
{
  memset(c, 0, sizeof *c);
  c->pdf = parent->pdf;
  c->cr = cr;
  c->stack = g_array_new(FALSE, FALSE, sizeof(PGS));
  c->oc_stack = g_array_new(FALSE, FALSE, sizeof(gboolean));
  c->res = parent->res;
  c->depth = parent->depth + 1;
  c->base = parent->base;
  c->W = parent->W; c->H = parent->H;
  c->dry = parent->dry;
  c->ops = parent->ops;
  pdf__gs_init(&c->gs);
  cairo_matrix_init_identity(&c->tm);
  cairo_matrix_init_identity(&c->tlm);
}

static void pdf__apply_extgstate(PCtx *x, PObj *eg);

static cairo_pattern_t *pdf__make_smask(PCtx *x, PObj *sm)
{
  CatsPdf *pdf = x->pdf;
  PObj *g = pdf__dget(pdf, sm, "G");
  if (!g || !g->has_stream || x->depth > 8 || x->W <= 0) return NULL;
  gboolean lum = !pdf__is_name(pdf__dget(pdf, sm, "S"), "Alpha");
  cairo_surface_t *ms = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, x->W, x->H);
  cairo_t *cr2 = cairo_create(ms);
  if (lum) {
    double bc[8] = {0}, rgb[3] = {0, 0, 0};
    PObj *grp = pdf__dget(pdf, g, "Group");
    PCS *cs = grp ? pdf__cs_load(pdf, g_hash_table_lookup(grp->v.d, "CS"), x->res, 0) : NULL;
    if (cs && pdf__nums(pdf, pdf__dget(pdf, sm, "BC"), bc, 8) >= cs->n && cs->n) pdf__cs_rgb_of(cs, bc, rgb);
    cairo_set_source_rgb(cr2, rgb[0], rgb[1], rgb[2]);
    cairo_paint(cr2);
  }
  cairo_matrix_t m;
  cairo_get_matrix(x->cr, &m);
  cairo_set_matrix(cr2, &m);
  PCtx c;
  pdf__child_init(&c, x, cr2);
  c.base = x->base;
  pdf__draw_form(&c, g);
  pdf__gs_release(&c.gs);
  g_array_free(c.stack, TRUE);
  g_array_free(c.oc_stack, TRUE);
  if (c.patcache) g_hash_table_destroy(c.patcache);
  x->ops = c.ops;
  cairo_destroy(cr2);
  cairo_surface_flush(ms);
  cairo_surface_t *a8 = cairo_image_surface_create(CAIRO_FORMAT_A8, x->W, x->H);
  guint8 *dst = cairo_image_surface_get_data(a8);
  int ds = cairo_image_surface_get_stride(a8), ss = cairo_image_surface_get_stride(ms);
  const guint8 *src = cairo_image_surface_get_data(ms);
  for (int y = 0; y < x->H; y++) {
    const guint32 *s = (const guint32 *)(src + (gsize)y * ss);
    for (int xx = 0; xx < x->W; xx++) {
      guint32 v = s[xx];
      guint a = v >> 24;
      if (lum) {
        guint r = (v >> 16) & 255, gg = (v >> 8) & 255, b = v & 255;
        dst[(gsize)y * ds + xx] = (guint8)((r * 77 + gg * 151 + b * 28) >> 8);
      } else dst[(gsize)y * ds + xx] = (guint8)a;
    }
  }
  cairo_surface_mark_dirty(a8);
  cairo_surface_destroy(ms);
  cairo_pattern_t *p = cairo_pattern_create_for_surface(a8);
  cairo_surface_destroy(a8);
  return p;
}

static void pdf__apply_extgstate(PCtx *x, PObj *eg)
{
  CatsPdf *pdf = x->pdf;
  if (!eg || eg->type != PO_DICT) return;
  cairo_t *cr = x->cr;
  PObj *o;
  if ((o = pdf__dget(pdf, eg, "LW")) && pdf__is_num(o)) cairo_set_line_width(cr, MAX(pdf__num(o, 1), 0));
  if ((o = pdf__dget(pdf, eg, "LC")) && pdf__is_num(o)) cairo_set_line_cap(cr, pdf__num(o, 0) == 1 ? CAIRO_LINE_CAP_ROUND : (pdf__num(o, 0) == 2 ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT));
  if ((o = pdf__dget(pdf, eg, "LJ")) && pdf__is_num(o)) cairo_set_line_join(cr, pdf__num(o, 0) == 1 ? CAIRO_LINE_JOIN_ROUND : (pdf__num(o, 0) == 2 ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER));
  if ((o = pdf__dget(pdf, eg, "ML")) && pdf__is_num(o)) cairo_set_miter_limit(cr, MAX(pdf__num(o, 10), 1));
  if ((o = pdf__dget(pdf, eg, "CA")) && pdf__is_num(o)) x->gs.sa = pdf__clampd(pdf__num(o, 1), 0, 1);
  if ((o = pdf__dget(pdf, eg, "ca")) && pdf__is_num(o)) x->gs.fa = pdf__clampd(pdf__num(o, 1), 0, 1);
  if ((o = pdf__dget(pdf, eg, "D")) && o->type == PO_ARR) {
    PObj *da = pdf__aget(pdf, o, 0);
    double d[16], sum = 0;
    int n = pdf__nums(pdf, da, d, 16);
    gboolean ok = n > 0;
    for (int i = 0; i < n; i++) { if (d[i] < 0) ok = FALSE; sum += d[i]; }
    if (ok && sum > 0) cairo_set_dash(cr, d, n, pdf__num(pdf__aget(pdf, o, 1), 0)); else cairo_set_dash(cr, NULL, 0, 0);
  }
  if ((o = pdf__dget(pdf, eg, "BM"))) {
    const char *bm = o->type == PO_NAME ? o->v.name : (o->type == PO_ARR && pdf__aget(pdf, o, 0) && pdf__aget(pdf, o, 0)->type == PO_NAME ? pdf__aget(pdf, o, 0)->v.name : "Normal");
    static const struct { const char *n; cairo_operator_t op; } bms[] = {
      {"Multiply", CAIRO_OPERATOR_MULTIPLY}, {"Screen", CAIRO_OPERATOR_SCREEN}, {"Overlay", CAIRO_OPERATOR_OVERLAY},
      {"Darken", CAIRO_OPERATOR_DARKEN}, {"Lighten", CAIRO_OPERATOR_LIGHTEN}, {"ColorDodge", CAIRO_OPERATOR_COLOR_DODGE},
      {"ColorBurn", CAIRO_OPERATOR_COLOR_BURN}, {"HardLight", CAIRO_OPERATOR_HARD_LIGHT}, {"SoftLight", CAIRO_OPERATOR_SOFT_LIGHT},
      {"Difference", CAIRO_OPERATOR_DIFFERENCE}, {"Exclusion", CAIRO_OPERATOR_EXCLUSION}, {"Hue", CAIRO_OPERATOR_HSL_HUE},
      {"Saturation", CAIRO_OPERATOR_HSL_SATURATION}, {"Color", CAIRO_OPERATOR_HSL_COLOR}, {"Luminosity", CAIRO_OPERATOR_HSL_LUMINOSITY}};
    cairo_operator_t op = CAIRO_OPERATOR_OVER;
    for (guint i = 0; i < G_N_ELEMENTS(bms); i++) if (!strcmp(bms[i].n, bm)) op = bms[i].op;
    cairo_set_operator(cr, op);
  }
  if ((o = pdf__dget(pdf, eg, "SMask"))) {
    pdf__gs_release(&x->gs);
    if (o->type == PO_DICT) x->gs.smask = pdf__make_smask(x, o);
  }
  if ((o = pdf__dget(pdf, eg, "Font")) && o->type == PO_ARR) {
    PObj *fr = pdf__aget(pdf, o, 0);
    x->gs.font = pdf__font_load(pdf, fr);
    x->gs.Tfs = pdf__num(pdf__aget(pdf, o, 1), 0);
  }
}

static void pdf__draw_form(PCtx *x, PObj *form)
{
  CatsPdf *pdf = x->pdf;
  if (!form || !form->has_stream || x->depth > CATS_PDF__MAX_DEPTH) return;
  gsize l;
  const char *st;
  guint8 *data = pdf__stream(pdf, form, &l, &st, NULL);
  if (!data) return;
  cairo_t *cr = x->cr;
  guint depth_stack = x->stack->len;
  cairo_save(cr);
  PGS saved;
  pdf__gs_copy(&saved, &x->gs);
  cairo_matrix_t tm = x->tm, tlm = x->tlm, base = x->base;
  double mt[6] = {1, 0, 0, 1, 0, 0}, bb[4];
  pdf__nums(pdf, pdf__dget(pdf, form, "Matrix"), mt, 6);
  cairo_matrix_t fm;
  cairo_matrix_init(&fm, mt[0], mt[1], mt[2], mt[3], mt[4], mt[5]);
  if (pdf__invertible(&fm)) cairo_transform(cr, &fm);
  if (pdf__nums(pdf, pdf__dget(pdf, form, "BBox"), bb, 4) == 4) {
    cairo_new_path(cr);
    cairo_rectangle(cr, MIN(bb[0], bb[2]), MIN(bb[1], bb[3]), fabs(bb[2] - bb[0]), fabs(bb[3] - bb[1]));
    cairo_clip(cr);
  }
  cairo_get_matrix(cr, &x->base);
  /* the form's own transparency group is approximated by painting it directly */
  PObj *fres = pdf__dget(pdf, form, "Resources");
  x->depth++;
  pdf__run(x, data, l, fres ? fres : x->res);
  x->depth--;
  while (x->stack->len > depth_stack) {
    PGS *top = &g_array_index(x->stack, PGS, x->stack->len - 1);
    pdf__gs_release(top);
    g_array_set_size(x->stack, x->stack->len - 1);
    cairo_restore(cr);
  }
  pdf__gs_release(&x->gs);
  x->gs = saved;
  x->tm = tm; x->tlm = tlm; x->base = base;
  cairo_restore(cr);
  g_free(data);
}

/* ---- text */

static void pdf__text_record(PCtx *x, PFont *f, const PGlyph *g, double adv_em)
{
  if (!x->chars || !g->uni) return;
  PGS *s = &x->gs;
  cairo_matrix_t M, S, ctm;
  cairo_matrix_init(&S, s->Tfs * s->Th, 0, 0, s->Tfs, 0, s->Trise);
  cairo_get_matrix(x->cr, &ctm);
  cairo_matrix_multiply(&M, &S, &x->tm);
  cairo_matrix_multiply(&M, &M, &ctm);
  double w = adv_em > 0 ? adv_em : g->w / 1000;
  double px[4] = {0, w, 0, w}, py[4] = {f->desc, f->desc, f->asc, f->asc};
  double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
  for (int i = 0; i < 4; i++) {
    cairo_matrix_transform_point(&M, &px[i], &py[i]);
    x0 = MIN(x0, px[i]); x1 = MAX(x1, px[i]); y0 = MIN(y0, py[i]); y1 = MAX(y1, py[i]);
  }
  double h = y1 - y0, cy = (y0 + y1) / 2;
  if (x->chars->len && fabs(cy - x->last_y) > MAX(x->last_h, h) * 0.5) x->line++;
  x->last_y = cy; x->last_h = h;
  CatsPdfChar c = {x0, y0, x1, y1, g->uni, x->line};
  g_array_append_val(x->chars, c);
}

static void pdf__fill_stroke_current(PCtx *x, int mode)
{
  cairo_t *cr = x->cr;
  gboolean fill = mode == 0 || mode == 2 || mode == 4 || mode == 6, stroke = mode == 1 || mode == 2 || mode == 5 || mode == 6;
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_WINDING);
  pdf__paint_begin(x);
  if (fill && pdf__set_source(x, FALSE)) { if (stroke) cairo_fill_preserve(cr); else cairo_fill(cr); }
  if (stroke && pdf__set_source(x, TRUE)) cairo_stroke(cr);
  pdf__paint_end(x);
  cairo_new_path(cr);
}

static void pdf__show_string(PCtx *x, const guint8 *s, gsize n)
{
  PGS *g = &x->gs;
  PFont *f = g->font;
  if (!f) return;
  cairo_t *cr = x->cr;
  gsize pos = 0;
  while (pos < n && x->ops < CATS_PDF__MAX_OPS) {
    x->ops++;
    PCode c = pdf__font_next(f, s, n, &pos);
    PGlyph gl;
    pdf__font_glyph(f, c, &gl);
    double adv = gl.w / 1000;
    if (!x->dry && !x->hide && g->Tmode != 3) {
      if (f->kind == 2) {
        const char *gn = f->gname[c.code & 255];
        PObj *proc = (gn && f->cprocs) ? pdf__dget(x->pdf, f->cprocs, gn) : NULL;
        if (proc && proc->has_stream && x->depth < CATS_PDF__MAX_DEPTH) {
          gsize l; const char *st;
          guint8 *data = pdf__stream(x->pdf, proc, &l, &st, NULL);
          if (data) {
            guint depth_stack = x->stack->len;
            cairo_save(cr);
            PGS saved;
            pdf__gs_copy(&saved, &x->gs);
            cairo_matrix_t tm = x->tm, tlm = x->tlm;
            cairo_matrix_t S, F;
            cairo_matrix_init(&S, g->Tfs * g->Th, 0, 0, g->Tfs, 0, g->Trise);
            cairo_matrix_init(&F, f->fm[0], f->fm[1], f->fm[2], f->fm[3], f->fm[4], f->fm[5]);
            cairo_transform(cr, &x->tm);
            cairo_transform(cr, &S);
            cairo_transform(cr, &F);
            gboolean nc = x->nocolor;
            x->depth++;
            pdf__run(x, data, l, f->res3 ? f->res3 : x->res);
            x->depth--;
            x->nocolor = nc;
            while (x->stack->len > depth_stack) {
              pdf__gs_release(&g_array_index(x->stack, PGS, x->stack->len - 1));
              g_array_set_size(x->stack, x->stack->len - 1);
              cairo_restore(cr);
            }
            pdf__gs_release(&x->gs);
            x->gs = saved;
            x->tm = tm; x->tlm = tlm;
            cairo_restore(cr);
            g_free(data);
          }
        }
      } else {
        cairo_save(cr);
        cairo_matrix_t S;
        cairo_matrix_init(&S, g->Tfs * g->Th, 0, 0, g->Tfs, 0, g->Trise);
        cairo_transform(cr, &x->tm);
        cairo_transform(cr, &S);
        cairo_scale(cr, 1, -1);
        cairo_new_path(cr);
        pdf__font_path(cr, f, &gl);
        cairo_restore(cr);
        if (cairo_has_current_point(cr)) pdf__fill_stroke_current(x, g->Tmode);
        else cairo_new_path(cr);
      }
    }
    if (x->dry || x->chars) pdf__text_record(x, f, &gl, adv);
    double tx = (adv * g->Tfs + g->Tc + ((gl.space && c.nbytes == 1) ? g->Tw : 0)) * g->Th;
    cairo_matrix_translate(&x->tm, tx, 0);
  }
}

/* ---- operators */

static void pdf__set_color(PCtx *x, gboolean stroke, GPtrArray *a)
{
  if (x->nocolor) return;
  PGS *g = &x->gs;
  PCS *cs = stroke ? g->scs : g->fcs;
  double *dst = stroke ? g->stroke : g->fill;
  if (!cs) return;
  if (cs->kind == CS_PATTERN) {
    PObj *last = a->len ? g_ptr_array_index(a, a->len - 1) : NULL;
    PObj *pat = NULL;
    if (last && last->type == PO_NAME) {
      PObj *tab = pdf__dget(x->pdf, x->res, "Pattern");
      pat = pdf__dget(x->pdf, tab, last->v.name);
    }
    if (stroke) g->spat = pat; else g->fpat = pat;
    if (cs->base && a->len > 1) {
      double c[8] = {0};
      for (guint i = 0; i + 1 < a->len && i < 8; i++) c[i] = pdf__arg(a, i);
      pdf__cs_rgb_of(cs->base, c, dst);
    }
    return;
  }
  double c[16] = {0};
  for (guint i = 0; i < a->len && i < 16; i++) c[i] = pdf__arg(a, i);
  pdf__cs_rgb_of(cs, c, dst);
}

static void pdf__init_color(PCtx *x, gboolean stroke)
{
  if (x->nocolor) return;
  PGS *g = &x->gs;
  PCS *cs = stroke ? g->scs : g->fcs;
  double c[16] = {0};
  if (cs->kind == CS_CMYK) c[3] = 1;
  else if (cs->kind == CS_SEP) for (int i = 0; i < 16; i++) c[i] = 1;
  if (cs->kind == CS_PATTERN) { c[0] = c[1] = c[2] = 0; memset(stroke ? g->stroke : g->fill, 0, 3 * sizeof(double)); return; }
  pdf__cs_rgb_of(cs, c, stroke ? g->stroke : g->fill);
}

static void pdf__end_path(PCtx *x)
{
  if (x->clip_pending) {
    cairo_set_fill_rule(x->cr, x->clip_eo ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
    cairo_clip(x->cr);
    x->clip_pending = FALSE;
  }
  cairo_new_path(x->cr);
}

static void pdf__paint_path(PCtx *x, gboolean fill, gboolean stroke, gboolean eo, gboolean close)
{
  cairo_t *cr = x->cr;
  if (close && cairo_has_current_point(cr)) cairo_close_path(cr);
  if (pdf__vis(x) && (fill || stroke)) {
    pdf__paint_begin(x);
    if (fill && pdf__set_source(x, FALSE)) {
      cairo_set_fill_rule(cr, eo ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING);
      cairo_fill_preserve(cr);
    }
    if (stroke && pdf__set_source(x, TRUE)) {
      double w = cairo_get_line_width(cr), ux = 1, uy = 0;
      cairo_device_to_user_distance(cr, &ux, &uy);
      double minw = hypot(ux, uy);
      if (w < minw) cairo_set_line_width(cr, minw);
      cairo_stroke_preserve(cr);
      cairo_set_line_width(cr, w);
    }
    pdf__paint_end(x);
  }
  pdf__end_path(x);
}

static void pdf__exec(PCtx *x, const char *op, GPtrArray *a, PLex *L);

static const guint8 *pdf__find_ei(const guint8 *d, gsize n, gsize from, gsize *end_pos)
{
  for (gsize i = from; i + 2 <= n; i++) {
    if (d[i] == 'E' && d[i + 1] == 'I' && (i == from || pdf__ws(d[i - 1])) && (i + 2 == n || pdf__ws(d[i + 2]) || pdf__delim(d[i + 2]))) {
      /* the next bytes should look like content, not binary */
      gboolean ok = TRUE;
      for (gsize k = i + 2; k < MIN(n, i + 12); k++) if (d[k] > 127 || (d[k] < 32 && !pdf__ws(d[k]))) { ok = FALSE; break; }
      if (ok) { *end_pos = i; return d + i; }
    }
  }
  return NULL;
}

static void pdf__inline_image(PCtx *x, PLex *L)
{
  CatsPdf *pdf = x->pdf;
  static const char *const keys[][2] = {{"BPC", "BitsPerComponent"}, {"CS", "ColorSpace"}, {"D", "Decode"}, {"DP", "DecodeParms"},
                                        {"F", "Filter"}, {"H", "Height"}, {"IM", "ImageMask"}, {"I", "Interpolate"}, {"W", "Width"}};
  PObj *dict = pdf__new(L->ar, PO_DICT);
  for (;;) {
    PObj *k = pdf__lex_obj(L, 0);
    if (!k) return;
    if (k->type == PO_KW && !strcmp(k->v.name, "ID")) break;
    if (k->type != PO_NAME) continue;
    PObj *v = pdf__lex_obj(L, 0);
    if (!v) return;
    const char *key = k->v.name;
    for (guint i = 0; i < G_N_ELEMENTS(keys); i++) if (!strcmp(keys[i][0], key)) key = keys[i][1];
    pdf__dset(dict, key, v);
  }
  if (L->pos < L->n && pdf__ws(L->d[L->pos])) L->pos++;
  gsize start = L->pos, len = 0, endpos = 0;
  PObj *filt = pdf__dget(pdf, dict, "Filter");
  if (!filt) {
    int w = (int)pdf__dnum(pdf, dict, "Width", 0), h = (int)pdf__dnum(pdf, dict, "Height", 0);
    PObj *imo = pdf__dget(pdf, dict, "ImageMask");
    gboolean mask = imo && imo->type == PO_BOOL && imo->v.b;
    int bpc = mask ? 1 : (int)pdf__dnum(pdf, dict, "BitsPerComponent", 8);
    PCS *cs = mask ? &pdf__cs_gray : pdf__cs_load(pdf, g_hash_table_lookup(dict->v.d, "ColorSpace"), x->res, 0);
    if (cs && w > 0 && h > 0) len = (((gsize)w * (gsize)(cs->n ? cs->n : 1) * (gsize)bpc + 7) / 8) * (gsize)h;
    if (start + len <= L->n) {
      gsize p = start + len;
      while (p < L->n && pdf__ws(L->d[p])) p++;
      if (p + 2 <= L->n && L->d[p] == 'E' && L->d[p + 1] == 'I') { endpos = p; goto have; }
    }
  }
  if (!pdf__find_ei(L->d, L->n, start, &endpos)) { L->pos = L->n; return; }
  len = endpos - start;
  if (len && pdf__ws(L->d[start + len - 1])) len--;
have:
  dict->has_stream = TRUE;
  dict->sp = L->d + start;
  dict->slen = len;
  L->pos = endpos + 2;
  pdf__draw_image(x, dict, TRUE);
}

static void pdf__exec(PCtx *x, const char *op, GPtrArray *a, PLex *L)
{
  cairo_t *cr = x->cr;
  CatsPdf *pdf = x->pdf;
  PGS *g = &x->gs;
  guint n = a->len;
#define A(i) pdf__arg(a, (i))
  switch (op[0]) {
  case 'q':
    if (!op[1]) {
      PGS c;
      pdf__gs_copy(&c, g);
      g_array_append_val(x->stack, c);
      cairo_save(cr);
      return;
    }
    break;
  case 'Q':
    if (!op[1]) {
      if (!x->stack->len) return;
      pdf__gs_release(g);
      *g = g_array_index(x->stack, PGS, x->stack->len - 1);
      g_array_set_size(x->stack, x->stack->len - 1);
      cairo_restore(cr);
      return;
    }
    break;
  case 'c':
    if (op[1] == 'm' && !op[2]) {
      cairo_matrix_t m;
      cairo_matrix_init(&m, A(0), A(1), A(2), A(3), A(4), A(5));
      if (pdf__invertible(&m)) cairo_transform(cr, &m);
      return;
    }
    if (!op[1]) { if (n >= 6) cairo_curve_to(cr, A(0), A(1), A(2), A(3), A(4), A(5)); return; }
    if (op[1] == 's' && !op[2]) {
      PObj *nm = n ? g_ptr_array_index(a, 0) : NULL;
      if (nm && nm->type == PO_NAME) { PCS *cs = pdf__cs_load(pdf, nm, x->res, 0); if (cs) { g->fcs = cs; g->fpat = NULL; pdf__init_color(x, FALSE); } }
      return;
    }
    break;
  case 'C':
    if (op[1] == 'S' && !op[2]) {
      PObj *nm = n ? g_ptr_array_index(a, 0) : NULL;
      if (nm && nm->type == PO_NAME) { PCS *cs = pdf__cs_load(pdf, nm, x->res, 0); if (cs) { g->scs = cs; g->spat = NULL; pdf__init_color(x, TRUE); } }
      return;
    }
    break;
  case 'w': if (!op[1]) { cairo_set_line_width(cr, MAX(A(0), 0)); return; } break;
  case 'J': if (!op[1]) { int v = (int)A(0); cairo_set_line_cap(cr, v == 1 ? CAIRO_LINE_CAP_ROUND : (v == 2 ? CAIRO_LINE_CAP_SQUARE : CAIRO_LINE_CAP_BUTT)); return; } break;
  case 'j': if (!op[1]) { int v = (int)A(0); cairo_set_line_join(cr, v == 1 ? CAIRO_LINE_JOIN_ROUND : (v == 2 ? CAIRO_LINE_JOIN_BEVEL : CAIRO_LINE_JOIN_MITER)); return; } break;
  case 'M': if (!op[1]) { cairo_set_miter_limit(cr, MAX(A(0), 1)); return; } break;
  case 'd':
    if (!op[1]) {
      PObj *arr = n ? g_ptr_array_index(a, 0) : NULL;
      double d[16], sum = 0;
      int k = arr && arr->type == PO_ARR ? pdf__nums(pdf, arr, d, 16) : 0;
      gboolean ok = k > 0;
      for (int i = 0; i < k; i++) { if (d[i] < 0) ok = FALSE; sum += d[i]; }
      if (ok && sum > 0) cairo_set_dash(cr, d, k, A(1)); else cairo_set_dash(cr, NULL, 0, 0);
      return;
    }
    if (op[1] == '0' || op[1] == '1') { if (op[1] == '1') x->nocolor = TRUE; return; }
    break;
  case 'i': if (!op[1]) return; break;
  case 'r':
    if (op[1] == 'e' && !op[2]) { if (n >= 4) { cairo_rectangle(cr, A(0), A(1), A(2), A(3)); } return; }
    if (op[1] == 'g' && !op[2]) { if (!x->nocolor) { g->fcs = &pdf__cs_rgb; g->fpat = NULL; pdf__set_color(x, FALSE, a); } return; }
    if (op[1] == 'i' && !op[2]) return;
    break;
  case 'R': if (op[1] == 'G' && !op[2]) { if (!x->nocolor) { g->scs = &pdf__cs_rgb; g->spat = NULL; pdf__set_color(x, TRUE, a); } return; } break;
  case 'g':
    if (!op[1]) { if (!x->nocolor) { g->fcs = &pdf__cs_gray; g->fpat = NULL; pdf__set_color(x, FALSE, a); } return; }
    if (op[1] == 's' && !op[2]) {
      PObj *nm = n ? g_ptr_array_index(a, 0) : NULL;
      if (nm && nm->type == PO_NAME) pdf__apply_extgstate(x, pdf__dget(pdf, pdf__dget(pdf, x->res, "ExtGState"), nm->v.name));
      return;
    }
    break;
  case 'G': if (!op[1]) { if (!x->nocolor) { g->scs = &pdf__cs_gray; g->spat = NULL; pdf__set_color(x, TRUE, a); } return; } break;
  case 'k': if (!op[1]) { if (!x->nocolor) { g->fcs = &pdf__cs_cmyk; g->fpat = NULL; pdf__set_color(x, FALSE, a); } return; } break;
  case 'K': if (!op[1]) { if (!x->nocolor) { g->scs = &pdf__cs_cmyk; g->spat = NULL; pdf__set_color(x, TRUE, a); } return; } break;
  case 's':
    if (op[1] == 'c' && (!op[2] || (op[2] == 'n' && !op[3]))) { pdf__set_color(x, FALSE, a); return; }
    if (!op[1]) { pdf__paint_path(x, FALSE, TRUE, FALSE, TRUE); return; }
    if (op[1] == 'h' && !op[2]) {
      PObj *nm = n ? g_ptr_array_index(a, 0) : NULL;
      if (nm && nm->type == PO_NAME && pdf__vis(x)) {
        PObj *sh = pdf__dget(pdf, pdf__dget(pdf, x->res, "Shading"), nm->v.name);
        cairo_pattern_t *p = sh ? pdf__shading_pattern(x, sh, x->res) : NULL;
        if (p) {
          pdf__paint_begin(x);
          cairo_set_source(cr, p);
          cairo_paint_with_alpha(cr, g->fa);
          pdf__paint_end(x);
          cairo_pattern_destroy(p);
        }
      }
      return;
    }
    break;
  case 'S':
    if (!op[1]) { pdf__paint_path(x, FALSE, TRUE, FALSE, FALSE); return; }
    if (op[1] == 'C' && (!op[2] || (op[2] == 'N' && !op[3]))) { pdf__set_color(x, TRUE, a); return; }
    break;
  case 'm': if (!op[1]) { if (n >= 2) cairo_move_to(cr, A(0), A(1)); return; } if (op[1] == 'p' && !op[2]) return; break;
  case 'l': if (!op[1]) { if (n >= 2) { if (cairo_has_current_point(cr)) cairo_line_to(cr, A(0), A(1)); else cairo_move_to(cr, A(0), A(1)); } return; } break;
  case 'v':
    if (!op[1] && n >= 4) { double cx, cy; if (!cairo_has_current_point(cr)) return; cairo_get_current_point(cr, &cx, &cy); cairo_curve_to(cr, cx, cy, A(0), A(1), A(2), A(3)); return; }
    break;
  case 'y': if (!op[1] && n >= 4) { if (cairo_has_current_point(cr)) cairo_curve_to(cr, A(0), A(1), A(2), A(3), A(2), A(3)); return; } break;
  case 'h': if (!op[1]) { if (cairo_has_current_point(cr)) cairo_close_path(cr); return; } break;
  case 'f':
    if (!op[1] || (op[1] == '*' && !op[2])) { pdf__paint_path(x, TRUE, FALSE, op[1] == '*', FALSE); return; }
    break;
  case 'F': if (!op[1]) { pdf__paint_path(x, TRUE, FALSE, FALSE, FALSE); return; } break;
  case 'B':
    if (!op[1]) { pdf__paint_path(x, TRUE, TRUE, FALSE, FALSE); return; }
    if (op[1] == '*' && !op[2]) { pdf__paint_path(x, TRUE, TRUE, TRUE, FALSE); return; }
    if (op[1] == 'T' && !op[2]) { cairo_matrix_init_identity(&x->tm); cairo_matrix_init_identity(&x->tlm); return; }
    if (op[1] == 'I' && !op[2]) { if (L) pdf__inline_image(x, L); return; }
    if (op[1] == 'M' && op[2] == 'C' && !op[3]) { gboolean h = FALSE; g_array_append_val(x->oc_stack, h); return; }
    if (op[1] == 'D' && op[2] == 'C' && !op[3]) {
      gboolean hid = FALSE;
      PObj *tag = n ? g_ptr_array_index(a, 0) : NULL, *prop = n > 1 ? g_ptr_array_index(a, 1) : NULL;
      if (pdf__is_name(tag, "OC") && prop) {
        PObj *oc = prop->type == PO_NAME ? pdf__dget(pdf, pdf__dget(pdf, x->res, "Properties"), prop->v.name) : (prop->type == PO_DICT ? prop : NULL);
        hid = !pdf__oc_visible(pdf, oc);
      }
      if (hid) x->hide++;
      g_array_append_val(x->oc_stack, hid);
      return;
    }
    if (op[1] == 'X' && !op[2]) return;
    break;
  case 'b':
    if (!op[1]) { pdf__paint_path(x, TRUE, TRUE, FALSE, TRUE); return; }
    if (op[1] == '*' && !op[2]) { pdf__paint_path(x, TRUE, TRUE, TRUE, TRUE); return; }
    break;
  case 'n': if (!op[1]) { pdf__end_path(x); return; } break;
  case 'W':
    if (!op[1]) { x->clip_pending = TRUE; x->clip_eo = FALSE; return; }
    if (op[1] == '*' && !op[2]) { x->clip_pending = TRUE; x->clip_eo = TRUE; return; }
    break;
  case 'E':
    if (op[1] == 'T' && !op[2]) return;
    if (op[1] == 'M' && op[2] == 'C' && !op[3]) {
      if (x->oc_stack->len) { gboolean h = g_array_index(x->oc_stack, gboolean, x->oc_stack->len - 1); g_array_set_size(x->oc_stack, x->oc_stack->len - 1); if (h && x->hide > 0) x->hide--; }
      return;
    }
    if (op[1] == 'X' && !op[2]) return;
    break;
  case 'D':
    if (op[1] == 'o' && !op[2]) {
      PObj *nm = n ? g_ptr_array_index(a, 0) : NULL;
      if (!nm || nm->type != PO_NAME) return;
      PObj *xo = pdf__dget(pdf, pdf__dget(pdf, x->res, "XObject"), nm->v.name);
      if (!xo || !xo->has_stream) return;
      PObj *oc = pdf__dget(pdf, xo, "OC");
      if (oc && !pdf__oc_visible(pdf, oc)) return;
      const char *st = pdf__dname(pdf, xo, "Subtype");
      if (st && !strcmp(st, "Image")) pdf__draw_image(x, xo, FALSE);
      else if (st && !strcmp(st, "Form")) { if (!x->hide) pdf__draw_form(x, xo); else { x->hide++; pdf__draw_form(x, xo); x->hide--; } }
      return;
    }
    if (op[1] == 'P' && !op[2]) return;
    break;
  case 'T':
    switch (op[1]) {
    case 'c': g->Tc = A(0); return;
    case 'w': g->Tw = A(0); return;
    case 'z': g->Th = A(0) / 100; return;
    case 'L': g->Tl = A(0); return;
    case 'r': g->Tmode = (int)A(0); return;
    case 's': g->Trise = A(0); return;
    case 'f': {
      PObj *nm = n ? g_ptr_array_index(a, 0) : NULL;
      if (nm && nm->type == PO_NAME) g->font = pdf__font_load(pdf, pdf__dget(pdf, pdf__dget(pdf, x->res, "Font"), nm->v.name));
      g->Tfs = A(1);
      return;
    }
    case 'd': case 'D': {
      if (op[1] == 'D') g->Tl = -A(1);
      cairo_matrix_translate(&x->tlm, A(0), A(1));
      x->tm = x->tlm;
      return;
    }
    case 'm': cairo_matrix_init(&x->tm, A(0), A(1), A(2), A(3), A(4), A(5)); x->tlm = x->tm; return;
    case '*': cairo_matrix_translate(&x->tlm, 0, -g->Tl); x->tm = x->tlm; return;
    case 'j': {
      PObj *s = n ? g_ptr_array_index(a, 0) : NULL;
      if (s && s->type == PO_STR) pdf__show_string(x, s->v.s.p, s->v.s.n);
      return;
    }
    case 'J': {
      PObj *arr = n ? g_ptr_array_index(a, 0) : NULL;
      if (!arr || arr->type != PO_ARR) return;
      for (guint i = 0; i < arr->v.a->len; i++) {
        PObj *e = g_ptr_array_index(arr->v.a, i);
        if (e->type == PO_STR) pdf__show_string(x, e->v.s.p, e->v.s.n);
        else if (pdf__is_num(e)) cairo_matrix_translate(&x->tm, -pdf__num(e, 0) / 1000 * g->Tfs * g->Th, 0);
      }
      return;
    }
    }
    break;
  }
  if (op[0] == '\'' && !op[1]) {
    cairo_matrix_translate(&x->tlm, 0, -g->Tl); x->tm = x->tlm;
    PObj *s = n ? g_ptr_array_index(a, 0) : NULL;
    if (s && s->type == PO_STR) pdf__show_string(x, s->v.s.p, s->v.s.n);
    return;
  }
  if (op[0] == '"' && !op[1]) {
    g->Tw = A(0); g->Tc = A(1);
    cairo_matrix_translate(&x->tlm, 0, -g->Tl); x->tm = x->tlm;
    PObj *s = n > 2 ? g_ptr_array_index(a, 2) : NULL;
    if (s && s->type == PO_STR) pdf__show_string(x, s->v.s.p, s->v.s.n);
    return;
  }
#undef A
}

static void pdf__run(PCtx *x, const guint8 *d, gsize n, PObj *res)
{
  PObj *saved_res = x->res;
  if (res) x->res = res;
  GPtrArray *ar = pdf__arena_new();
  GPtrArray *args = g_ptr_array_new();
  PLex L = {d, n, 0, ar, FALSE};
  gboolean saved_nocolor = x->nocolor;
  while (x->ops < CATS_PDF__MAX_OPS) {
    PObj *t = pdf__lex_obj(&L, 0);
    if (!t) break;
    if (t->type != PO_KW) {
      if (args->len < 64) g_ptr_array_add(args, t);
      continue;
    }
    x->ops++;
    if (t->v.name[0] && cairo_status(x->cr) == CAIRO_STATUS_SUCCESS) {
      gsize mark = 0;
      (void)mark;
      pdf__exec(x, t->v.name, args, &L);
    }
    g_ptr_array_set_size(args, 0);
    g_ptr_array_set_size(ar, 0);
  }
  /* unbalanced q at the end of a stream is the caller's business; unbalanced BDC is not */
  x->nocolor = saved_nocolor;
  g_ptr_array_free(args, TRUE);
  g_ptr_array_free(ar, TRUE);
  x->res = saved_res;
}

/* ------------------------------------------------------------------ page rendering */

static void pdf__page_contents(CatsPdf *pdf, PPage *pg, GByteArray *out)
{
  PObj *c = pdf__dget(pdf, pg->dict, "Contents");
  if (!c) return;
  guint cnt = c->type == PO_ARR ? c->v.a->len : 1;
  for (guint i = 0; i < cnt && i < 4096; i++) {
    PObj *s = c->type == PO_ARR ? pdf__aget(pdf, c, i) : c;
    if (!s || !s->has_stream) continue;
    gsize l;
    const char *st;
    guint8 *d = pdf__stream(pdf, s, &l, &st, NULL);
    if (!d) continue;
    g_byte_array_append(out, d, (guint)l);
    g_byte_array_append(out, (const guint8 *)"\n", 1);
    g_free(d);
    if (out->len > CATS_PDF__MAX_STREAM) break;
  }
}

static void pdf__draw_annots(PCtx *x, PPage *pg)
{
  CatsPdf *pdf = x->pdf;
  PObj *an = pdf__dget(pdf, pg->dict, "Annots");
  for (guint i = 0; i < pdf__alen(an); i++) {
    PObj *a = pdf__aget(pdf, an, i);
    if (!a || a->type != PO_DICT) continue;
    int flags = (int)pdf__dnum(pdf, a, "F", 0);
    if ((flags & 2) || (flags & 32)) continue;
    const char *sub = pdf__dname(pdf, a, "Subtype");
    if (sub && !strcmp(sub, "Popup")) continue;
    PObj *oc = pdf__dget(pdf, a, "OC");
    if (oc && !pdf__oc_visible(pdf, oc)) continue;
    PObj *ap = pdf__dget(pdf, a, "AP");
    PObj *n = pdf__dget(pdf, ap, "N");
    if (n && n->type == PO_DICT && !n->has_stream) {
      const char *as = pdf__dname(pdf, a, "AS");
      n = as ? pdf__dget(pdf, n, as) : NULL;
    }
    if (!n || !n->has_stream) continue;
    double rect[4], bb[4] = {0, 0, 1, 1}, mt[6] = {1, 0, 0, 1, 0, 0};
    if (pdf__nums(pdf, pdf__dget(pdf, a, "Rect"), rect, 4) < 4) continue;
    pdf__nums(pdf, pdf__dget(pdf, n, "BBox"), bb, 4);
    pdf__nums(pdf, pdf__dget(pdf, n, "Matrix"), mt, 6);
    double rx0 = MIN(rect[0], rect[2]), ry0 = MIN(rect[1], rect[3]), rx1 = MAX(rect[0], rect[2]), ry1 = MAX(rect[1], rect[3]);
    double cx[4] = {bb[0], bb[2], bb[0], bb[2]}, cy[4] = {bb[1], bb[1], bb[3], bb[3]};
    double tx0 = 1e30, ty0 = 1e30, tx1 = -1e30, ty1 = -1e30;
    for (int k = 0; k < 4; k++) {
      double px = mt[0] * cx[k] + mt[2] * cy[k] + mt[4], py = mt[1] * cx[k] + mt[3] * cy[k] + mt[5];
      tx0 = MIN(tx0, px); tx1 = MAX(tx1, px); ty0 = MIN(ty0, py); ty1 = MAX(ty1, py);
    }
    if (tx1 - tx0 < 1e-9 || ty1 - ty0 < 1e-9) continue;
    double sx = (rx1 - rx0) / (tx1 - tx0), sy = (ry1 - ry0) / (ty1 - ty0);
    cairo_matrix_t A;
    cairo_matrix_init(&A, sx, 0, 0, sy, rx0 - tx0 * sx, ry0 - ty0 * sy);
    if (!pdf__invertible(&A)) continue;
    cairo_save(x->cr);
    cairo_transform(x->cr, &A);
    pdf__draw_form(x, n);
    cairo_restore(x->cr);
  }
}

static void pdf__ctx_init(PCtx *x, CatsPdf *pdf, cairo_t *cr, PPage *pg, const cairo_matrix_t *m, int W, int H)
{
  memset(x, 0, sizeof *x);
  x->pdf = pdf;
  x->cr = cr;
  x->stack = g_array_new(FALSE, FALSE, sizeof(PGS));
  x->oc_stack = g_array_new(FALSE, FALSE, sizeof(gboolean));
  x->res = pg->res;
  x->base = *m;
  x->W = W; x->H = H;
  pdf__gs_init(&x->gs);
  cairo_matrix_init_identity(&x->tm);
  cairo_matrix_init_identity(&x->tlm);
  cairo_set_matrix(cr, m);
  cairo_set_line_width(cr, 1);
  cairo_set_miter_limit(cr, 10);
  cairo_font_options_t *fo = cairo_font_options_create();
  cairo_font_options_set_hint_metrics(fo, CAIRO_HINT_METRICS_OFF);
  cairo_font_options_set_hint_style(fo, CAIRO_HINT_STYLE_NONE);
  cairo_set_font_options(cr, fo);
  cairo_font_options_destroy(fo);
  cairo_rectangle(cr, pg->box[0], pg->box[1], pg->box[2] - pg->box[0], pg->box[3] - pg->box[1]);
  cairo_clip(cr);
}

static void pdf__ctx_free(PCtx *x)
{
  while (x->stack->len) { pdf__gs_release(&g_array_index(x->stack, PGS, x->stack->len - 1)); g_array_set_size(x->stack, x->stack->len - 1); }
  pdf__gs_release(&x->gs);
  g_array_free(x->stack, TRUE);
  g_array_free(x->oc_stack, TRUE);
  if (x->patcache) g_hash_table_destroy(x->patcache);
}

static inline guint8 *cats_pdf_render(CatsPdf *pdf, int page, int width, int height, GError **error)
{
  return cats_pdf_render_rect(pdf, page, width, height, 0, 0, width, height, error);
}

static inline guint8 *cats_pdf_render_rect(CatsPdf *pdf, int page, int width, int height, int rx, int ry, int rw, int rh, GError **error)
{
  PPage *pg = pdf__page(pdf, page);
  if (!pg) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_RANGE, "No such PDF page");
    return NULL;
  }
  if (width <= 0 || height <= 0 || width > 1000000 || height > 1000000 || rw <= 0 || rh <= 0 || rw > 32767 || rh > 32767 ||
      (gsize)rw * rh > 32 * (gsize)1024 * 1024) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_LIMIT, "PDF raster size is invalid or exceeds the pixel limit");
    return NULL;
  }
  cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, rw, rh);
  cairo_t *cr = cairo_create(surface);
  cairo_set_source_rgb(cr, 1, 1, 1);
  cairo_paint(cr);
  cairo_matrix_t m;
  cats_pdf_page_matrix(pdf, page, width, height, &m);
  m.x0 -= rx;
  m.y0 -= ry;
  PCtx x;
  pdf__ctx_init(&x, pdf, cr, pg, &m, rw, rh);
  GByteArray *content = g_byte_array_new();
  pdf__page_contents(pdf, pg, content);
  pdf__run(&x, content->data, content->len, pg->res);
  while (x.stack->len) { pdf__gs_release(&x.gs); x.gs = g_array_index(x.stack, PGS, x.stack->len - 1); g_array_set_size(x.stack, x.stack->len - 1); cairo_restore(cr); }
  x.hide = 0;
  x.nocolor = FALSE;
  pdf__gs_release(&x.gs);
  pdf__gs_init(&x.gs);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
  cairo_reset_clip(cr);
  cairo_set_matrix(cr, &m);
  cairo_set_line_width(cr, 1);
  cairo_set_dash(cr, NULL, 0, 0);
  x.res = pg->res;
  pdf__draw_annots(&x, pg);
  pdf__ctx_free(&x);
  g_byte_array_free(content, TRUE);
  cairo_status_t status = cairo_status(cr);
  cairo_destroy(cr);
  guint8 *rgba = NULL;
  gsize pixels = (gsize)rw * rh;
  if (status != CAIRO_STATUS_SUCCESS && status != CAIRO_STATUS_NO_MEMORY && status != CAIRO_STATUS_INVALID_MATRIX) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_DATA, cairo_status_to_string(status));
  } else if (!(rgba = g_try_malloc_n(pixels, 4))) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_LIMIT, "Cannot allocate PDF raster");
  } else {
    cairo_surface_flush(surface);
    const guint8 *data = cairo_image_surface_get_data(surface);
    int stride = cairo_image_surface_get_stride(surface);
    for (int y = 0; y < rh; y++) {
      const guint32 *src = (const guint32 *)(data + (gsize)y * stride);
      guint8 *dst = rgba + (gsize)y * rw * 4;
      for (int xx = 0; xx < rw; xx++, dst += 4) {
        guint32 argb = src[xx];
        guint a = argb >> 24;
        dst[3] = 255;
        for (guint c = 0; c < 3; c++) {
          guint channel = (argb >> ((2 - c) * 8)) & 255;
          dst[c] = a ? (guint8)MIN(255u, (channel * 255 + a / 2) / a) : 255;
        }
      }
    }
  }
  cairo_surface_destroy(surface);
  return rgba;
}

static inline CatsPdfChar *cats_pdf_page_text(CatsPdf *pdf, int page, int *count)
{
  if (count) *count = 0;
  PPage *pg = pdf__page(pdf, page);
  if (!pg) return NULL;
  double w, h;
  cats_pdf_page_size(pdf, page, &w, &h);
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
  cairo_t *cr = cairo_create(s);
  cairo_matrix_t m;
  cats_pdf_page_matrix(pdf, page, w, h, &m);
  PCtx x;
  pdf__ctx_init(&x, pdf, cr, pg, &m, 1, 1);
  cairo_reset_clip(cr);
  x.dry = TRUE;
  x.chars = g_array_new(FALSE, FALSE, sizeof(CatsPdfChar));
  x.last_y = -1e9;
  GByteArray *content = g_byte_array_new();
  pdf__page_contents(pdf, pg, content);
  pdf__run(&x, content->data, content->len, pg->res);
  g_byte_array_free(content, TRUE);
  GArray *chars = x.chars;
  x.chars = NULL;
  pdf__ctx_free(&x);
  cairo_destroy(cr);
  cairo_surface_destroy(s);
  int n = (int)chars->len;
  CatsPdfChar *out = n ? (CatsPdfChar *)g_array_free(chars, FALSE) : (g_array_free(chars, TRUE), NULL);
  if (count) *count = n;
  return out;
}

static inline char *cats_pdf_page_text_utf8(CatsPdf *pdf, int page)
{
  int n;
  CatsPdfChar *c = cats_pdf_page_text(pdf, page, &n);
  GString *s = g_string_new(NULL);
  for (int i = 0; i < n; i++) {
    if (i) {
      if (c[i].line != c[i - 1].line) g_string_append_c(s, '\n');
      else {
        double h = MAX(c[i].y1 - c[i].y0, 1), gap = c[i].x0 - c[i - 1].x1;
        if (gap > h * 0.25 && c[i].ch != ' ' && c[i - 1].ch != ' ') g_string_append_c(s, ' ');
      }
    }
    if (c[i].ch && g_unichar_validate(c[i].ch)) g_string_append_unichar(s, c[i].ch);
  }
  g_free(c);
  return g_string_free(s, FALSE);
}

static char *pdf__str_utf8(const PObj *o)
{
  if (!o || o->type != PO_STR) return NULL;
  const guint8 *p = o->v.s.p;
  gsize n = o->v.s.n;
  if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF) return g_convert((const char *)p + 2, (gssize)n - 2, "UTF-8", "UTF-16BE", NULL, NULL, NULL);
  if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) return g_convert((const char *)p + 2, (gssize)n - 2, "UTF-8", "UTF-16LE", NULL, NULL, NULL);
  if (n >= 3 && p[0] == 0xEF && p[1] == 0xBB && p[2] == 0xBF) return g_strndup((const char *)p + 3, n - 3);
  char *s = g_convert((const char *)p, (gssize)n, "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
  return s;
}

static inline char *cats_pdf_info(CatsPdf *pdf, const char *key)
{
  PObj *info = pdf->trailer ? pdf__dget(pdf, pdf->trailer, "Info") : NULL;
  return pdf__str_utf8(pdf__dget(pdf, info, key));
}

/* ------------------------------------------------------------------ writing */

static void pdf__wf(GByteArray *out, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
static void pdf__wf(GByteArray *out, const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  char *s = g_strdup_vprintf(fmt, ap);
  va_end(ap);
  g_byte_array_append(out, (const guint8 *)s, (guint)strlen(s));
  g_free(s);
}

static void pdf__wnum(GByteArray *out, double v)
{
  char buf[64];
  if (!isfinite(v)) v = 0;
  g_ascii_formatd(buf, sizeof buf, "%.5f", v);
  char *e = buf + strlen(buf);
  while (e > buf && e[-1] == '0') *--e = 0;
  if (e > buf && e[-1] == '.') *--e = 0;
  if (!strcmp(buf, "-0") || !*buf) strcpy(buf, "0");
  g_byte_array_append(out, (const guint8 *)buf, (guint)strlen(buf));
}

static void pdf__wobj(GByteArray *out, const PObj *o, int depth)
{
  if (depth > 64) { pdf__wf(out, "null"); return; }
  switch (o->type) {
  case PO_NULL: pdf__wf(out, "null"); break;
  case PO_BOOL: pdf__wf(out, o->v.b ? "true" : "false"); break;
  case PO_INT: pdf__wf(out, "%" G_GINT64_FORMAT, o->v.i); break;
  case PO_REAL: pdf__wnum(out, o->v.r); break;
  case PO_STR: {
    gboolean plain = !o->hex;
    for (gsize i = 0; i < o->v.s.n && plain; i++) if (o->v.s.p[i] < 32 || o->v.s.p[i] > 126) plain = FALSE;
    if (plain) {
      g_byte_array_append(out, (const guint8 *)"(", 1);
      for (gsize i = 0; i < o->v.s.n; i++) {
        guint8 c = o->v.s.p[i];
        if (c == '(' || c == ')' || c == '\\') g_byte_array_append(out, (const guint8 *)"\\", 1);
        g_byte_array_append(out, &c, 1);
      }
      g_byte_array_append(out, (const guint8 *)")", 1);
    } else {
      pdf__wf(out, "<");
      for (gsize i = 0; i < o->v.s.n; i++) pdf__wf(out, "%02X", o->v.s.p[i]);
      pdf__wf(out, ">");
    }
    break;
  }
  case PO_NAME:
    pdf__wf(out, "/");
    for (const guint8 *p = (const guint8 *)o->v.name; *p; p++) {
      if (*p <= 32 || *p > 126 || pdf__delim(*p) || *p == '#') pdf__wf(out, "#%02X", *p);
      else g_byte_array_append(out, p, 1);
    }
    break;
  case PO_ARR:
    pdf__wf(out, "[");
    for (guint i = 0; i < o->v.a->len; i++) { if (i) pdf__wf(out, " "); pdf__wobj(out, g_ptr_array_index(o->v.a, i), depth + 1); }
    pdf__wf(out, "]");
    break;
  case PO_DICT: {
    pdf__wf(out, "<<");
    GHashTableIter it;
    gpointer k, v;
    g_hash_table_iter_init(&it, o->v.d);
    while (g_hash_table_iter_next(&it, &k, &v)) {
      PObj key = {0};
      key.type = PO_NAME;
      key.v.name = k;
      pdf__wobj(out, &key, depth + 1);
      pdf__wf(out, " ");
      pdf__wobj(out, v, depth + 1);
      pdf__wf(out, " ");
    }
    pdf__wf(out, ">>");
    break;
  }
  case PO_REF: pdf__wf(out, "%u %u R", o->v.ref.num, o->v.ref.gen); break;
  default: pdf__wf(out, "null");
  }
}

static void pdf__wind(CatsPdf *pdf, GByteArray *out, PObj *o, guint num, guint gen, gsize base, gsize *off)
{
  *off = out->len - base;
  pdf__wf(out, "%u %u obj\n", num, gen);
  if (o->type == PO_DICT && o->has_stream) {
    pdf__dset(o, "Length", pdf__new_int(pdf->arena, (gint64)o->slen));
    pdf__wobj(out, o, 0);
    pdf__wf(out, "\nstream\n");
    if (o->slen) g_byte_array_append(out, o->sp, (guint)o->slen);
    pdf__wf(out, "\nendstream\nendobj\n");
  } else {
    pdf__wobj(out, o, 0);
    pdf__wf(out, "\nendobj\n");
  }
}

static gint pdf__uint_cmp(gconstpointer a, gconstpointer b)
{
  guint x = *(const guint *)a, y = *(const guint *)b;
  return x < y ? -1 : (x > y ? 1 : 0);
}

static void pdf__w_trailer_keys(CatsPdf *pdf, GByteArray *out)
{
  static const char *const keys[] = {"Root", "Info", "ID"};
  for (guint i = 0; i < G_N_ELEMENTS(keys); i++) {
    PObj *v = pdf->trailer ? g_hash_table_lookup(pdf->trailer->v.d, keys[i]) : NULL;
    if (!v) continue;
    pdf__wf(out, "/%s ", keys[i]);
    pdf__wobj(out, v, 0);
    pdf__wf(out, " ");
  }
}

static inline gboolean cats_pdf_modified(const CatsPdf *pdf) { return pdf && g_hash_table_size(pdf->dirty) > 0; }

static inline guint8 *cats_pdf_save(CatsPdf *pdf, gsize *size, GError **error)
{
  if (!pdf) return NULL;
  GByteArray *out = g_byte_array_new();
  GArray *nums = g_array_new(FALSE, FALSE, sizeof(guint));
  gsize base = 0, maxnum = 0;
  gboolean full = pdf->rebuilt;
  if (!full) {
    g_byte_array_append(out, pdf->data, (guint)pdf->size);
    if (pdf->size && pdf->data[pdf->size - 1] != '\n') g_byte_array_append(out, (const guint8 *)"\n", 1);
    base = pdf->base;
    GHashTableIter it;
    gpointer k;
    g_hash_table_iter_init(&it, pdf->dirty);
    while (g_hash_table_iter_next(&it, &k, NULL)) { guint n = GPOINTER_TO_UINT(k); g_array_append_val(nums, n); }
  } else {
    pdf__wf(out, "%%PDF-1.7\n%%\xE2\xE3\xCF\xD3\n");
    for (guint n = 1; n < pdf->nx; n++) {
      PObj *dirty = g_hash_table_lookup(pdf->dirty, GUINT_TO_POINTER(n));
      if (dirty || pdf->x[n].type == 1 || pdf->x[n].type == 2) {
        PObj *o = pdf__get(pdf, n);
        if (!o) continue;
        PObj *t = o->has_stream ? pdf__dget(pdf, o, "Type") : NULL;
        if (t && t->type == PO_NAME && (!strcmp(t->v.name, "ObjStm") || !strcmp(t->v.name, "XRef"))) continue;
        g_array_append_val(nums, n);
      }
    }
  }
  g_array_sort(nums, pdf__uint_cmp);
  GHashTable *offs = g_hash_table_new(g_direct_hash, g_direct_equal);
  for (guint i = 0; i < nums->len; i++) {
    guint n = g_array_index(nums, guint, i);
    PObj *o = pdf__get(pdf, n);
    if (!o) continue;
    gsize off;
    guint gen = (pdf->x[n].type == 1 && !full) ? pdf->x[n].b : 0;
    pdf__wind(pdf, out, o, n, gen, base, &off);
    g_hash_table_insert(offs, GUINT_TO_POINTER(n), GSIZE_TO_POINTER(off + 1));
    maxnum = MAX(maxnum, n);
  }
  guint size_entry = (guint)MAX(maxnum + 1, (gsize)pdf->next);
  if (!full) size_entry = MAX(size_entry, pdf->nx_orig);
  gsize xref_off = out->len - base;
  if (!full && pdf->xs) {
    guint xnum = size_entry++;
    GByteArray *rows = g_byte_array_new();
    GString *index = g_string_new(NULL);
    guint i = 0;
    GArray *all = g_array_new(FALSE, FALSE, sizeof(guint));
    for (i = 0; i < nums->len; i++) g_array_append_val(all, g_array_index(nums, guint, i));
    g_array_append_val(all, xnum);
    for (i = 0; i < all->len;) {
      guint start = g_array_index(all, guint, i), j = i;
      while (j + 1 < all->len && g_array_index(all, guint, j + 1) == g_array_index(all, guint, j) + 1) j++;
      g_string_append_printf(index, "%u %u ", start, j - i + 1);
      for (guint k = i; k <= j; k++) {
        guint n = g_array_index(all, guint, k);
        gsize off = n == xnum ? xref_off : (gsize)GPOINTER_TO_SIZE(g_hash_table_lookup(offs, GUINT_TO_POINTER(n))) - 1;
        guint gen = (n != xnum && pdf->x[n].type == 1) ? pdf->x[n].b : 0;
        guint8 row[7] = {1, (guint8)(off >> 24), (guint8)(off >> 16), (guint8)(off >> 8), (guint8)off, (guint8)(gen >> 8), (guint8)gen};
        g_byte_array_append(rows, row, 7);
      }
      i = j + 1;
    }
    g_array_free(all, TRUE);
    pdf__wf(out, "%u 0 obj\n<< /Type /XRef /Size %u /W [1 4 2] /Index [%s] /Length %u ", xnum, size_entry, index->str, rows->len);
    pdf__w_trailer_keys(pdf, out);
    if (pdf->startxref || pdf->size) pdf__wf(out, "/Prev %" G_GSIZE_FORMAT " ", pdf->startxref);
    pdf__wf(out, ">>\nstream\n");
    g_byte_array_append(out, rows->data, rows->len);
    pdf__wf(out, "\nendstream\nendobj\n");
    g_byte_array_free(rows, TRUE);
    g_string_free(index, TRUE);
  } else {
    pdf__wf(out, "xref\n");
    if (full) {
      pdf__wf(out, "0 %u\n0000000000 65535 f \n", size_entry);
      for (guint n = 1; n < size_entry; n++) {
        gpointer p = g_hash_table_lookup(offs, GUINT_TO_POINTER(n));
        if (p) pdf__wf(out, "%010" G_GSIZE_FORMAT " 00000 n \n", (gsize)GPOINTER_TO_SIZE(p) - 1);
        else pdf__wf(out, "0000000000 65535 f \n");
      }
    } else {
      pdf__wf(out, "0 1\n0000000000 65535 f \n");
      for (guint i = 0; i < nums->len;) {
        guint start = g_array_index(nums, guint, i), j = i;
        while (j + 1 < nums->len && g_array_index(nums, guint, j + 1) == g_array_index(nums, guint, j) + 1) j++;
        pdf__wf(out, "%u %u\n", start, j - i + 1);
        for (guint k = i; k <= j; k++) {
          guint n = g_array_index(nums, guint, k);
          guint gen = pdf->x[n].type == 1 ? pdf->x[n].b : 0;
          pdf__wf(out, "%010" G_GSIZE_FORMAT " %05u n \n", (gsize)GPOINTER_TO_SIZE(g_hash_table_lookup(offs, GUINT_TO_POINTER(n))) - 1, gen);
        }
        i = j + 1;
      }
    }
    pdf__wf(out, "trailer\n<< /Size %u ", size_entry);
    pdf__w_trailer_keys(pdf, out);
    if (!full) pdf__wf(out, "/Prev %" G_GSIZE_FORMAT " ", pdf->startxref);
    pdf__wf(out, ">>\n");
  }
  pdf__wf(out, "startxref\n%" G_GSIZE_FORMAT "\n%%%%EOF\n", xref_off);
  g_hash_table_destroy(offs);
  g_array_free(nums, TRUE);
  (void)error;
  *size = out->len;
  return g_byte_array_free(out, FALSE);
}

/* ------------------------------------------------------------------ editing */

static guint pdf__add_obj(CatsPdf *pdf, PObj *o)
{
  guint num = pdf->next++;
  if (num >= CATS_PDF__MAX_OBJECTS) return 0;
  pdf__grow(pdf, num + 1);
  o->num = num;
  pdf->cache[num] = o;
  pdf->x[num].type = 1; pdf->x[num].a = 0; pdf->x[num].b = 0;
  g_hash_table_insert(pdf->dirty, GUINT_TO_POINTER(num), o);
  return num;
}

static void pdf__touch(CatsPdf *pdf, PObj *o)
{
  if (o && o->num) g_hash_table_insert(pdf->dirty, GUINT_TO_POINTER(o->num), o);
}

static PObj *pdf__new_stream(CatsPdf *pdf, PObj *dict, const void *data, gsize n, gboolean compress)
{
  dict->has_stream = TRUE;
  if (compress && n > 64) {
    gsize cl;
    guint8 *c = pdf__deflate(data, n, &cl);
    if (cl < n) {
      dict->sown = c; dict->sp = c; dict->slen = cl;
      pdf__dset(dict, "Filter", pdf__new_name(pdf->arena, "FlateDecode"));
      return dict;
    }
    g_free(c);
  }
  dict->sown = g_memdup2(data, n + 1);
  dict->sp = dict->sown;
  dict->slen = n;
  return dict;
}

/* array stored at dict[key], created if requested; returns the array to modify and touches whatever owns it */
static PObj *pdf__edit_array(CatsPdf *pdf, PObj *owner, const char *key, gboolean create)
{
  PObj *raw = g_hash_table_lookup(owner->v.d, key);
  if (raw && raw->type == PO_REF) {
    PObj *a = pdf__res(pdf, raw);
    if (a && a->type == PO_ARR) { pdf__touch(pdf, a); return a; }
  } else if (raw && raw->type == PO_ARR) {
    pdf__touch(pdf, owner);
    return raw;
  }
  if (!create) return NULL;
  PObj *a = pdf__new(pdf->arena, PO_ARR);
  pdf__dset(owner, key, a);
  pdf__touch(pdf, owner);
  return a;
}

static gboolean pdf__view_matrix(CatsPdf *pdf, int page, cairo_matrix_t *v, cairo_matrix_t *inv)
{
  double w, h;
  if (!cats_pdf_page_size(pdf, page, &w, &h)) return FALSE;
  cats_pdf_page_matrix(pdf, page, w, h, v);
  *inv = *v;
  return cairo_matrix_invert(inv) == CAIRO_STATUS_SUCCESS;
}

static void pdf__view_bounds_to_user(const cairo_matrix_t *inv, double x0, double y0, double x1, double y1, double *r)
{
  double px[4] = {x0, x1, x0, x1}, py[4] = {y0, y0, y1, y1};
  double ux0 = 1e30, uy0 = 1e30, ux1 = -1e30, uy1 = -1e30;
  for (int i = 0; i < 4; i++) {
    cairo_matrix_transform_point(inv, &px[i], &py[i]);
    ux0 = MIN(ux0, px[i]); ux1 = MAX(ux1, px[i]); uy0 = MIN(uy0, py[i]); uy1 = MAX(uy1, py[i]);
  }
  r[0] = ux0; r[1] = uy0; r[2] = ux1; r[3] = uy1;
}

static PObj *pdf__text_string(CatsPdf *pdf, const char *utf8)
{
  gboolean ascii = TRUE;
  for (const guchar *p = (const guchar *)utf8; *p; p++) if (*p > 126 || *p < 32) { ascii = FALSE; break; }
  if (ascii) return pdf__new_str(pdf->arena, utf8, strlen(utf8));
  gsize wr = 0;
  char *u = g_convert(utf8, -1, "UTF-16BE", "UTF-8", NULL, &wr, NULL);
  GByteArray *b = g_byte_array_new();
  guint8 bom[2] = {0xFE, 0xFF};
  g_byte_array_append(b, bom, 2);
  if (u) g_byte_array_append(b, (guint8 *)u, (guint)wr);
  PObj *o = pdf__new_str(pdf->arena, b->data, b->len);
  o->hex = 1;
  g_byte_array_free(b, TRUE);
  g_free(u);
  return o;
}

static gboolean pdf__winansi_byte(guint32 u, guint8 *out)
{
  if (u < 0x80 || (u >= 0xA0 && u <= 0xFF)) { *out = (guint8)u; return TRUE; }
  for (int i = 0; i < 32; i++) if (pdf__winansi_hi[i] == u && u) { *out = (guint8)(0x80 + i); return TRUE; }
  return FALSE;
}

static void pdf__w_pdf_string_winansi(GString *s, const char *utf8)
{
  g_string_append_c(s, '(');
  for (const char *p = utf8; *p; p = g_utf8_next_char(p)) {
    guint8 b = '?';
    pdf__winansi_byte((guint32)g_utf8_get_char(p), &b);
    if (b == '(' || b == ')' || b == '\\') g_string_append_c(s, '\\');
    if (b < 32 || b > 126) g_string_append_printf(s, "\\%03o", b);
    else g_string_append_c(s, (char)b);
  }
  g_string_append_c(s, ')');
}

static gboolean pdf__text_is_winansi(const char *utf8)
{
  guint8 b;
  for (const char *p = utf8; *p; p = g_utf8_next_char(p)) {
    guint32 u = (guint32)g_utf8_get_char(p);
    if (u == '\n' || u == '\r' || u == '\t') continue;
    if (!pdf__winansi_byte(u, &b)) return FALSE;
  }
  return TRUE;
}

static PObj *pdf__text_image(CatsPdf *pdf, const char *text, double size, const double *rgb, double *wpt, double *hpt)
{
  const double S = 4;
  gboolean cjk = FALSE;
  for (const char *p = text; *p; p = g_utf8_next_char(p)) if (g_utf8_get_char(p) >= 0x2E80) cjk = TRUE;
  gchar **lines = g_strsplit(text, "\n", -1);
  int nl = (int)g_strv_length(lines);
  cairo_surface_t *ms = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
  cairo_t *mc = cairo_create(ms);
  cairo_select_font_face(mc, cjk ? "Noto Sans CJK JP" : "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(mc, size * S);
  double maxw = 1;
  for (int i = 0; i < nl; i++) {
    cairo_text_extents_t e;
    cairo_text_extents(mc, lines[i], &e);
    maxw = MAX(maxw, e.x_advance);
  }
  cairo_destroy(mc);
  cairo_surface_destroy(ms);
  double lh = size * S * 1.3;
  int W = (int)ceil(maxw) + 4, H = (int)ceil(lh * nl) + 4;
  if (W > 8192 || H > 8192 || nl < 1) { g_strfreev(lines); return NULL; }
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_A8, W, H);
  cairo_t *cr = cairo_create(s);
  cairo_select_font_face(cr, cjk ? "Noto Sans CJK JP" : "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
  cairo_set_font_size(cr, size * S);
  cairo_set_source_rgba(cr, 0, 0, 0, 1);
  for (int i = 0; i < nl; i++) {
    cairo_move_to(cr, 2, 2 + lh * i + size * S * 1.0);
    cairo_show_text(cr, lines[i]);
  }
  cairo_destroy(cr);
  cairo_surface_flush(s);
  guint8 *alpha = g_malloc((gsize)W * H), *color = g_malloc((gsize)W * H * 3);
  const guint8 *src = cairo_image_surface_get_data(s);
  int stride = cairo_image_surface_get_stride(s);
  for (int y = 0; y < H; y++) memcpy(alpha + (gsize)y * W, src + (gsize)y * stride, (gsize)W);
  for (gsize i = 0; i < (gsize)W * H; i++) { color[i * 3] = (guint8)(rgb[0] * 255 + 0.5); color[i * 3 + 1] = (guint8)(rgb[1] * 255 + 0.5); color[i * 3 + 2] = (guint8)(rgb[2] * 255 + 0.5); }
  cairo_surface_destroy(s);
  g_strfreev(lines);
  PObj *md = pdf__new(pdf->arena, PO_DICT);
  pdf__dset(md, "Type", pdf__new_name(pdf->arena, "XObject"));
  pdf__dset(md, "Subtype", pdf__new_name(pdf->arena, "Image"));
  pdf__dset(md, "Width", pdf__new_int(pdf->arena, W));
  pdf__dset(md, "Height", pdf__new_int(pdf->arena, H));
  pdf__dset(md, "ColorSpace", pdf__new_name(pdf->arena, "DeviceGray"));
  pdf__dset(md, "BitsPerComponent", pdf__new_int(pdf->arena, 8));
  pdf__new_stream(pdf, md, alpha, (gsize)W * H, TRUE);
  guint mnum = pdf__add_obj(pdf, md);
  PObj *id = pdf__new(pdf->arena, PO_DICT);
  pdf__dset(id, "Type", pdf__new_name(pdf->arena, "XObject"));
  pdf__dset(id, "Subtype", pdf__new_name(pdf->arena, "Image"));
  pdf__dset(id, "Width", pdf__new_int(pdf->arena, W));
  pdf__dset(id, "Height", pdf__new_int(pdf->arena, H));
  pdf__dset(id, "ColorSpace", pdf__new_name(pdf->arena, "DeviceRGB"));
  pdf__dset(id, "BitsPerComponent", pdf__new_int(pdf->arena, 8));
  pdf__dset(id, "SMask", pdf__new_ref(pdf->arena, mnum));
  pdf__new_stream(pdf, id, color, (gsize)W * H * 3, TRUE);
  pdf__add_obj(pdf, id);
  g_free(alpha);
  g_free(color);
  *wpt = W / S;
  *hpt = H / S;
  return id;
}

static void pdf__ap_color(GString *s, const double *c, gboolean stroke) { g_string_append_printf(s, "%.4f %.4f %.4f %s\n", c[0], c[1], c[2], stroke ? "RG" : "rg"); }

static inline gboolean cats_pdf_annot_add(CatsPdf *pdf, int page, const CatsPdfAnnot *an, GError **error)
{
  PPage *pg = pdf__page(pdf, page);
  cairo_matrix_t V, U;
  if (!pg || !an || !pdf__view_matrix(pdf, page, &V, &U)) {
    g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_RANGE, "No such PDF page");
    return FALSE;
  }
  double x0 = MIN(an->x0, an->x1), y0 = MIN(an->y0, an->y1), x1 = MAX(an->x0, an->x1), y1 = MAX(an->y0, an->y1);
  double lw = an->width > 0 ? an->width : (an->type == CATS_PDF_ANNOT_HIGHLIGHT ? 0 : 1.5);
  double op = an->opacity > 0 ? MIN(an->opacity, 1) : 1;
  double col[3] = {an->r, an->g, an->b};
  GString *c = g_string_new(NULL);
  const char *subtype = "Square";
  PObj *res = pdf__new(pdf->arena, PO_DICT);
  PObj *gsd = pdf__new(pdf->arena, PO_DICT), *g1 = pdf__new(pdf->arena, PO_DICT);
  pdf__dset(g1, "Type", pdf__new_name(pdf->arena, "ExtGState"));
  pdf__dset(g1, "CA", pdf__new_real(pdf->arena, op));
  pdf__dset(g1, "ca", pdf__new_real(pdf->arena, op));
  if (an->type == CATS_PDF_ANNOT_HIGHLIGHT) pdf__dset(g1, "BM", pdf__new_name(pdf->arena, "Multiply"));
  pdf__dset(gsd, "G", g1);
  pdf__dset(res, "ExtGState", gsd);
  double pad = lw / 2 + 1;
  double bx0 = x0, by0 = y0, bx1 = x1, by1 = y1;
  PObj *extra = pdf__new(pdf->arena, PO_DICT); /* subtype specific keys */
  cairo_matrix_t u2 = U;
  g_string_append_printf(c, "q /G gs %.6f %.6f %.6f %.6f %.6f %.6f cm\n", u2.xx, u2.yx, u2.xy, u2.yy, u2.x0, u2.y0);
  switch (an->type) {
  case CATS_PDF_ANNOT_RECT:
  case CATS_PDF_ANNOT_ELLIPSE: {
    subtype = an->type == CATS_PDF_ANNOT_RECT ? "Square" : "Circle";
    g_string_append_printf(c, "%.3f w\n", lw);
    pdf__ap_color(c, col, TRUE);
    if (an->fill) { double f[3] = {an->fill_r, an->fill_g, an->fill_b}; pdf__ap_color(c, f, FALSE); pdf__dset(extra, "IC", pdf__new_nums(pdf->arena, f, 3)); }
    double rx0 = x0, ry0 = y0, rx1 = x1, ry1 = y1;
    if (an->type == CATS_PDF_ANNOT_RECT) g_string_append_printf(c, "%.3f %.3f %.3f %.3f re\n", rx0, ry0, rx1 - rx0, ry1 - ry0);
    else {
      double cx = (rx0 + rx1) / 2, cy = (ry0 + ry1) / 2, rx = (rx1 - rx0) / 2, ry = (ry1 - ry0) / 2, k = 0.5522847498;
      g_string_append_printf(c, "%.3f %.3f m\n%.3f %.3f %.3f %.3f %.3f %.3f c\n%.3f %.3f %.3f %.3f %.3f %.3f c\n%.3f %.3f %.3f %.3f %.3f %.3f c\n%.3f %.3f %.3f %.3f %.3f %.3f c\nh\n",
        cx + rx, cy, cx + rx, cy + ry * k, cx + rx * k, cy + ry, cx, cy + ry, cx - rx * k, cy + ry, cx - rx, cy + ry * k, cx - rx, cy,
        cx - rx, cy - ry * k, cx - rx * k, cy - ry, cx, cy - ry, cx + rx * k, cy - ry, cx + rx, cy - ry * k, cx + rx, cy);
    }
    g_string_append(c, an->fill ? "B\n" : "S\n");
    bx0 -= pad; by0 -= pad; bx1 += pad; by1 += pad;
    break;
  }
  case CATS_PDF_ANNOT_LINE:
  case CATS_PDF_ANNOT_ARROW: {
    subtype = "Line";
    double lx0 = an->x0, ly0 = an->y0, lx1 = an->x1, ly1 = an->y1;
    g_string_append_printf(c, "%.3f w 1 J 1 j\n", lw);
    pdf__ap_color(c, col, TRUE);
    pdf__ap_color(c, col, FALSE);
    g_string_append_printf(c, "%.3f %.3f m %.3f %.3f l S\n", lx0, ly0, lx1, ly1);
    double head = MAX(lw * 4, 8);
    if (an->type == CATS_PDF_ANNOT_ARROW) {
      double ang = atan2(ly1 - ly0, lx1 - lx0);
      g_string_append_printf(c, "%.3f %.3f m %.3f %.3f l %.3f %.3f l h f\n", lx1, ly1, lx1 - head * cos(ang - 0.45), ly1 - head * sin(ang - 0.45),
                             lx1 - head * cos(ang + 0.45), ly1 - head * sin(ang + 0.45));
      PObj *le = pdf__new(pdf->arena, PO_ARR);
      pdf__apush(le, pdf__new_name(pdf->arena, "None"));
      pdf__apush(le, pdf__new_name(pdf->arena, "OpenArrow"));
      pdf__dset(extra, "LE", le);
    }
    double ev = (an->type == CATS_PDF_ANNOT_ARROW ? head : 0) + pad;
    bx0 = MIN(lx0, lx1) - ev; by0 = MIN(ly0, ly1) - ev; bx1 = MAX(lx0, lx1) + ev; by1 = MAX(ly0, ly1) + ev;
    double L[4];
    double a0 = lx0, b0 = ly0, a1 = lx1, b1 = ly1;
    cairo_matrix_transform_point(&U, &a0, &b0);
    cairo_matrix_transform_point(&U, &a1, &b1);
    L[0] = a0; L[1] = b0; L[2] = a1; L[3] = b1;
    pdf__dset(extra, "L", pdf__new_nums(pdf->arena, L, 4));
    break;
  }
  case CATS_PDF_ANNOT_INK: {
    subtype = "Ink";
    if (!an->points || an->npoints < 1) { g_string_free(c, TRUE); g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_DATA, "Ink annotation has no points"); return FALSE; }
    g_string_append_printf(c, "%.3f w 1 J 1 j\n", lw);
    pdf__ap_color(c, col, TRUE);
    double mx0 = 1e30, my0 = 1e30, mx1 = -1e30, my1 = -1e30;
    PObj *list = pdf__new(pdf->arena, PO_ARR), *stroke = pdf__new(pdf->arena, PO_ARR);
    for (int i = 0; i < an->npoints; i++) {
      double px = an->points[2 * i], py = an->points[2 * i + 1];
      mx0 = MIN(mx0, px); mx1 = MAX(mx1, px); my0 = MIN(my0, py); my1 = MAX(my1, py);
      g_string_append_printf(c, "%.2f %.2f %s\n", px, py, i ? "l" : "m");
      double ux = px, uy = py;
      cairo_matrix_transform_point(&U, &ux, &uy);
      pdf__apush(stroke, pdf__new_real(pdf->arena, ux));
      pdf__apush(stroke, pdf__new_real(pdf->arena, uy));
    }
    if (an->npoints == 1) g_string_append_printf(c, "%.2f %.2f l\n", an->points[0] + 0.01, an->points[1]);
    g_string_append(c, "S\n");
    pdf__apush(list, stroke);
    pdf__dset(extra, "InkList", list);
    bx0 = mx0 - pad; by0 = my0 - pad; bx1 = mx1 + pad; by1 = my1 + pad;
    break;
  }
  case CATS_PDF_ANNOT_HIGHLIGHT:
  case CATS_PDF_ANNOT_UNDERLINE:
  case CATS_PDF_ANNOT_STRIKEOUT: {
    subtype = an->type == CATS_PDF_ANNOT_HIGHLIGHT ? "Highlight" : (an->type == CATS_PDF_ANNOT_UNDERLINE ? "Underline" : "StrikeOut");
    if (an->type == CATS_PDF_ANNOT_HIGHLIGHT) {
      pdf__ap_color(c, col, FALSE);
      g_string_append_printf(c, "%.3f %.3f %.3f %.3f re f\n", x0, y0, x1 - x0, y1 - y0);
    } else {
      double yy = an->type == CATS_PDF_ANNOT_UNDERLINE ? y1 - 1 : (y0 + y1) / 2;
      g_string_append_printf(c, "%.3f w\n", MAX(lw, 1));
      pdf__ap_color(c, col, TRUE);
      g_string_append_printf(c, "%.3f %.3f m %.3f %.3f l S\n", x0, yy, x1, yy);
      by0 -= 1; by1 += 1;
    }
    double q[8], pts[8] = {x0, y0, x1, y0, x0, y1, x1, y1};
    for (int i = 0; i < 4; i++) { double px = pts[2 * i], py = pts[2 * i + 1]; cairo_matrix_transform_point(&U, &px, &py); q[2 * i] = px; q[2 * i + 1] = py; }
    /* QuadPoints order used by viewers: top-left, top-right, bottom-left, bottom-right in user space */
    double qq[8] = {q[0], q[1], q[2], q[3], q[4], q[5], q[6], q[7]};
    pdf__dset(extra, "QuadPoints", pdf__new_nums(pdf->arena, qq, 8));
    break;
  }
  case CATS_PDF_ANNOT_TEXT: {
    subtype = "FreeText";
    const char *text = an->text ? an->text : "";
    double size = an->font_size > 0 ? an->font_size : 12;
    if (an->fill) {
      double f[3] = {an->fill_r, an->fill_g, an->fill_b};
      pdf__ap_color(c, f, FALSE);
      g_string_append_printf(c, "%.3f %.3f %.3f %.3f re f\n", x0, y0, MAX(x1 - x0, 4), MAX(y1 - y0, size * 1.3));
    }
    if (pdf__text_is_winansi(text)) {
      pdf__ap_color(c, col, FALSE);
      gchar **lines = g_strsplit(text, "\n", -1);
      double ytop = y0, maxw = 4, lh = size * 1.2;
      g_string_append_printf(c, "BT /Helv %.2f Tf\n", size);
      for (int i = 0; lines[i]; i++) {
        g_string_append_printf(c, "1 0 0 -1 %.3f %.3f Tm\n", x0 + 2, ytop + size + lh * i);
        pdf__w_pdf_string_winansi(c, lines[i]);
        g_string_append(c, " Tj\n");
        maxw = MAX(maxw, (double)g_utf8_strlen(lines[i], -1) * size * 0.55);
      }
      g_string_append(c, "ET\n");
      bx0 = x0; by0 = y0; bx1 = MAX(x1, x0 + maxw + 4); by1 = MAX(y1, y0 + lh * g_strv_length(lines) + 4);
      g_strfreev(lines);
      PObj *fonts = pdf__new(pdf->arena, PO_DICT), *helv = pdf__new(pdf->arena, PO_DICT);
      pdf__dset(helv, "Type", pdf__new_name(pdf->arena, "Font"));
      pdf__dset(helv, "Subtype", pdf__new_name(pdf->arena, "Type1"));
      pdf__dset(helv, "BaseFont", pdf__new_name(pdf->arena, "Helvetica"));
      pdf__dset(helv, "Encoding", pdf__new_name(pdf->arena, "WinAnsiEncoding"));
      pdf__dset(fonts, "Helv", helv);
      pdf__dset(res, "Font", fonts);
    } else {
      double wpt, hpt;
      PObj *img = pdf__text_image(pdf, text, size, col, &wpt, &hpt);
      if (!img) { g_string_free(c, TRUE); g_set_error_literal(error, CATS_PDF_ERROR, CATS_PDF_ERROR_LIMIT, "Text is too large"); return FALSE; }
      g_string_append_printf(c, "q %.3f 0 0 %.3f %.3f %.3f cm /Im0 Do Q\n", wpt, -hpt, x0, y0 + hpt);
      PObj *xo = pdf__new(pdf->arena, PO_DICT);
      pdf__dset(xo, "Im0", pdf__new_ref(pdf->arena, img->num));
      pdf__dset(res, "XObject", xo);
      bx0 = x0; by0 = y0; bx1 = x0 + wpt; by1 = y0 + hpt;
    }
    PObj *da = pdf__new_str(pdf->arena, "", 0);
    char *das = g_strdup_printf("/Helv %.1f Tf %.3f %.3f %.3f rg", size, col[0], col[1], col[2]);
    g_free(da->v.s.p);
    da->v.s.p = (guint8 *)das; da->v.s.n = strlen(das);
    pdf__dset(extra, "DA", da);
    break;
  }
  }
  g_string_append(c, "Q\n");
  double rect[4];
  pdf__view_bounds_to_user(&U, bx0, by0, bx1, by1, rect);
  PObj *form = pdf__new(pdf->arena, PO_DICT);
  pdf__dset(form, "Type", pdf__new_name(pdf->arena, "XObject"));
  pdf__dset(form, "Subtype", pdf__new_name(pdf->arena, "Form"));
  pdf__dset(form, "BBox", pdf__new_nums(pdf->arena, rect, 4));
  pdf__dset(form, "Resources", res);
  pdf__new_stream(pdf, form, c->str, c->len, TRUE);
  guint fnum = pdf__add_obj(pdf, form);
  g_string_free(c, TRUE);
  PObj *annot = extra;
  pdf__dset(annot, "Type", pdf__new_name(pdf->arena, "Annot"));
  pdf__dset(annot, "Subtype", pdf__new_name(pdf->arena, subtype));
  pdf__dset(annot, "Rect", pdf__new_nums(pdf->arena, rect, 4));
  pdf__dset(annot, "F", pdf__new_int(pdf->arena, 4));
  pdf__dset(annot, "C", pdf__new_nums(pdf->arena, col, 3));
  pdf__dset(annot, "CA", pdf__new_real(pdf->arena, op));
  pdf__dset(annot, "P", pdf__new_ref(pdf->arena, pg->num));
  char *nm = g_strdup_printf("cats-pdf-%u", pdf->next);
  pdf__dset(annot, "NM", pdf__new_str(pdf->arena, nm, strlen(nm)));
  g_free(nm);
  if (an->text && *an->text) pdf__dset(annot, "Contents", pdf__text_string(pdf, an->text));
  PObj *bs = pdf__new(pdf->arena, PO_DICT);
  pdf__dset(bs, "W", pdf__new_real(pdf->arena, lw));
  pdf__dset(annot, "BS", bs);
  PObj *ap = pdf__new(pdf->arena, PO_DICT);
  pdf__dset(ap, "N", pdf__new_ref(pdf->arena, fnum));
  pdf__dset(annot, "AP", ap);
  guint anum = pdf__add_obj(pdf, annot);
  PObj *arr = pdf__edit_array(pdf, pg->dict, "Annots", TRUE);
  pdf__apush(arr, pdf__new_ref(pdf->arena, anum));
  return TRUE;
}

static PObj *pdf__annot_at(CatsPdf *pdf, int page, int index, PObj **arr_out)
{
  PPage *pg = pdf__page(pdf, page);
  if (!pg || index < 0) return NULL;
  PObj *arr = pdf__dget(pdf, pg->dict, "Annots");
  if (!arr || arr->type != PO_ARR || (guint)index >= arr->v.a->len) return NULL;
  if (arr_out) *arr_out = arr;
  PObj *a = pdf__aget(pdf, arr, (guint)index);
  return (a && a->type == PO_DICT) ? a : NULL;
}

static inline int cats_pdf_annot_count(CatsPdf *pdf, int page)
{
  PPage *pg = pdf__page(pdf, page);
  if (!pg) return 0;
  return (int)pdf__alen(pdf__dget(pdf, pg->dict, "Annots"));
}

static inline gboolean cats_pdf_annot_info(CatsPdf *pdf, int page, int index, CatsPdfAnnotInfo *info)
{
  PObj *a = pdf__annot_at(pdf, page, index, NULL);
  cairo_matrix_t V, U;
  if (!a || !pdf__view_matrix(pdf, page, &V, &U)) return FALSE;
  memset(info, 0, sizeof *info);
  const char *st = pdf__dname(pdf, a, "Subtype");
  g_strlcpy(info->subtype, st ? st : "", sizeof info->subtype);
  double r[4] = {0, 0, 0, 0};
  pdf__nums(pdf, pdf__dget(pdf, a, "Rect"), r, 4);
  double px[4] = {r[0], r[2], r[0], r[2]}, py[4] = {r[1], r[1], r[3], r[3]};
  double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30;
  for (int i = 0; i < 4; i++) { cairo_matrix_transform_point(&V, &px[i], &py[i]); x0 = MIN(x0, px[i]); x1 = MAX(x1, px[i]); y0 = MIN(y0, py[i]); y1 = MAX(y1, py[i]); }
  info->x0 = x0; info->y0 = y0; info->x1 = x1; info->y1 = y1;
  info->contents = pdf__str_utf8(pdf__dget(pdf, a, "Contents"));
  PObj *nm = pdf__dget(pdf, a, "NM");
  info->editable = nm && nm->type == PO_STR && nm->v.s.n > 9 && !memcmp(nm->v.s.p, "cats-pdf-", 9);
  return TRUE;
}

static inline gboolean cats_pdf_annot_set_rect(CatsPdf *pdf, int page, int index, double x0, double y0, double x1, double y1)
{
  PObj *a = pdf__annot_at(pdf, page, index, NULL);
  cairo_matrix_t V, U;
  if (!a || !pdf__view_matrix(pdf, page, &V, &U)) return FALSE;
  double r[4];
  pdf__view_bounds_to_user(&U, MIN(x0, x1), MIN(y0, y1), MAX(x0, x1), MAX(y0, y1), r);
  pdf__dset(a, "Rect", pdf__new_nums(pdf->arena, r, 4));
  PObj *q = pdf__dget(pdf, a, "QuadPoints");
  if (q) g_hash_table_remove(a->v.d, "QuadPoints");
  pdf__touch(pdf, a);
  if (!a->num) {
    /* annotation stored directly inside the Annots array: the owner is the page */
    PPage *pg = pdf__page(pdf, page);
    pdf__touch(pdf, pg->dict);
    PObj *arr = pdf__dget(pdf, pg->dict, "Annots");
    pdf__touch(pdf, arr);
  }
  return TRUE;
}

static inline gboolean cats_pdf_annot_delete(CatsPdf *pdf, int page, int index)
{
  PPage *pg = pdf__page(pdf, page);
  PObj *arr = NULL;
  PObj *a = pdf__annot_at(pdf, page, index, &arr);
  if (!pg || !a || !arr) return FALSE;
  arr = pdf__edit_array(pdf, pg->dict, "Annots", FALSE);
  if (!arr || (guint)index >= arr->v.a->len) return FALSE;
  g_ptr_array_remove_index(arr->v.a, (guint)index);
  return TRUE;
}

static inline gboolean cats_pdf_page_rotate(CatsPdf *pdf, int page, int degrees)
{
  PPage *pg = pdf__page(pdf, page);
  if (!pg) return FALSE;
  int d = ((degrees % 360) + 360) % 360;
  d = (d / 90) * 90;
  pdf__dset(pg->dict, "Rotate", pdf__new_int(pdf->arena, d));
  pdf__touch(pdf, pg->dict);
  pg->rotate = d;
  return TRUE;
}

static void pdf__count_add(CatsPdf *pdf, PObj *node, int delta)
{
  for (int guard = 0; node && node->type == PO_DICT && guard < 64; guard++) {
    PObj *cnt = pdf__dget(pdf, node, "Count");
    int v = (int)pdf__num(cnt, 0) + delta;
    pdf__dset(node, "Count", pdf__new_int(pdf->arena, MAX(v, 0)));
    pdf__touch(pdf, node);
    node = pdf__dget(pdf, node, "Parent");
  }
}

static gboolean pdf__page_detach(CatsPdf *pdf, PPage *pg)
{
  PObj *parent = pdf__dget(pdf, pg->dict, "Parent");
  if (!parent || parent->type != PO_DICT) return FALSE;
  PObj *kids = pdf__edit_array(pdf, parent, "Kids", FALSE);
  if (!kids) return FALSE;
  for (guint i = 0; i < kids->v.a->len; i++) {
    PObj *k = g_ptr_array_index(kids->v.a, i);
    if (k->type == PO_REF && k->v.ref.num == pg->num) {
      g_ptr_array_remove_index(kids->v.a, i);
      pdf__count_add(pdf, parent, -1);
      return TRUE;
    }
  }
  return FALSE;
}

/* inserts the page object before the kid `anchor` (0 = at the end) of parent */
static gboolean pdf__page_attach(CatsPdf *pdf, PObj *parent, guint anchor, guint pagenum)
{
  PObj *kids = pdf__edit_array(pdf, parent, "Kids", FALSE);
  if (!kids) return FALSE;
  guint at = kids->v.a->len;
  for (guint i = 0; i < kids->v.a->len && anchor; i++) {
    PObj *k = g_ptr_array_index(kids->v.a, i);
    if (k->type == PO_REF && k->v.ref.num == anchor) { at = i; break; }
  }
  g_ptr_array_insert(kids->v.a, (int)at, pdf__new_ref(pdf->arena, pagenum));
  pdf__count_add(pdf, parent, +1);
  return TRUE;
}

static inline gboolean cats_pdf_page_delete(CatsPdf *pdf, int page)
{
  PPage *pg = pdf__page(pdf, page);
  if (!pg || pdf->pages->len < 2) return FALSE;
  if (!pdf__page_detach(pdf, pg)) return FALSE;
  pdf__load_pages(pdf);
  return TRUE;
}

static inline gboolean cats_pdf_page_move(CatsPdf *pdf, int from, int to)
{
  int n = (int)pdf->pages->len;
  PPage *pg = pdf__page(pdf, from);
  if (!pg || to < 0 || to >= n || to == from) return FALSE;
  PPage moved = *pg;
  /* anchor: the page that should follow the moved one in the final order */
  guint anchor = 0;
  PObj *parent = NULL;
  if (to < n - 1) {
    int idx = to >= from ? to + 1 : to;
    PPage *a = pdf__page(pdf, idx);
    anchor = a->num;
    parent = pdf__dget(pdf, a->dict, "Parent");
  } else {
    PPage *a = pdf__page(pdf, n - 1);
    parent = pdf__dget(pdf, a->dict, "Parent");
  }
  if (!parent || !pdf__page_detach(pdf, &moved)) return FALSE;
  if (!pdf__page_attach(pdf, parent, anchor, moved.num)) return FALSE;
  if (parent->num) pdf__dset(moved.dict, "Parent", pdf__new_ref(pdf->arena, parent->num));
  pdf__touch(pdf, moved.dict);
  pdf__load_pages(pdf);
  return TRUE;
}

static inline gboolean cats_pdf_page_insert_blank(CatsPdf *pdf, int after, double width, double height)
{
  int n = (int)pdf->pages->len;
  if (n < 1 || after < -1 || after >= n || width < 1 || height < 1) return FALSE;
  PPage *at = pdf__page(pdf, after < n - 1 ? after + 1 : n - 1);
  guint anchor = after < n - 1 ? at->num : 0;
  PObj *parent = pdf__dget(pdf, at->dict, "Parent");
  if (!parent || !parent->num) return FALSE;
  PObj *p = pdf__new(pdf->arena, PO_DICT);
  pdf__dset(p, "Type", pdf__new_name(pdf->arena, "Page"));
  pdf__dset(p, "Parent", pdf__new_ref(pdf->arena, parent->num));
  double mb[4] = {0, 0, width, height};
  pdf__dset(p, "MediaBox", pdf__new_nums(pdf->arena, mb, 4));
  pdf__dset(p, "Resources", pdf__new(pdf->arena, PO_DICT));
  guint num = pdf__add_obj(pdf, p);
  if (!num || !pdf__page_attach(pdf, parent, anchor, num)) return FALSE;
  pdf__load_pages(pdf);
  return TRUE;
}

static void pdf__free_pat(gpointer p) { (void)p; }

#endif
