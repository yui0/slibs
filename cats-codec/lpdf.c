/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * lpdf: PDF viewer and annotator with a luna-ui (HTML/CSS + OpenGL) front end.
 * Pages are drawn by cats_pdf.h (cairo), edits are appended to the file as
 * incremental updates, so the original bytes are always kept.
 *
 * Optional verification build (cairo / GLib / FreeType reference renderer); it is
 * not part of `make all`, `make test` or the RPM. luna-shell's luna-pdf uses a
 * dependency-free copy of the renderer and can be compared against this build.
 *
 * Build:   make lpdf        (or)
 *   cc -O2 -std=gnu11 -Iinclude -Ithird_party/luna-ui lpdf.c -o build/lpdf \
 *      $(pkg-config --cflags --libs glfw3 gio-2.0 cairo cairo-ft freetype2) -lGL -lm
 *
 * Usage: lpdf [file.pdf]      (a PDF can also be dropped on the window)
 * Keys:  PageUp/PageDown, Left/Right, Space, Home/End  pages      + - 0  zoom (0 = fit width)
 *        Ctrl+wheel zoom   Ctrl+O open   Ctrl+S save   Ctrl+F find   F3 / Shift+F3 next/previous hit
 *        Ctrl+C copy selected text   Ctrl+Z undo last annotation   Delete remove selected annotation
 *        H pan  S select text  X text box  R rectangle  E ellipse  L line  A arrow  P pen
 *        M highlight  U underline  K strike-out      Ctrl+Q quit
 */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <limits.h>

#define CATS_PDF_WITH_FREETYPE
#include "cats_pdf.h"

#define LUNA_UI_IMPLEMENTATION
#include "luna-ui.h"

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

enum { T_HAND, T_SEL, T_TEXT, T_RECT, T_ELL, T_LINE, T_ARROW, T_PEN, T_HL, T_UL, T_ST, T__N };
static const char *const tool_ids[T__N] = {"t_hand", "t_sel", "t_text", "t_rect", "t_ell", "t_line", "t_arrow", "t_pen", "t_hl", "t_ul", "t_st"};
static const char *const tool_names[T__N] = {"移動", "文字選択", "テキスト", "四角", "楕円", "直線", "矢印", "ペン", "蛍光ペン", "下線", "取消線"};
static const double palette[8][3] = {{0.90, 0.10, 0.10}, {0.97, 0.55, 0.05}, {1.00, 0.90, 0.00}, {0.10, 0.70, 0.25},
                                     {0.10, 0.75, 0.90}, {0.15, 0.35, 0.90}, {1.00, 0.45, 0.75}, {0.08, 0.08, 0.08}};
static const double zoom_steps[] = {0.25, 0.33, 0.5, 0.67, 0.75, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 4.0, 6.0, 8.0};
static const double width_steps[] = {1, 2, 3, 5, 8};
static const double font_steps[] = {10, 12, 14, 18, 24, 32, 48};

typedef enum { DLG_NONE, DLG_OPEN, DLG_SAVEAS, DLG_TEXT, DLG_CONFIRM_DELETE, DLG_CONFIRM_QUIT, DLG_CONFIRM_OPEN } DlgMode;

typedef struct { CatsPdfChar *c; int n; gunichar *k; int *map; int nk; gboolean ready; } PgText;
typedef struct { int i0, i1; } Hit;
typedef struct { int page, count; } Undo;

typedef struct {
  CatsPdf *pdf;
  char path[PATH_MAX];
  int npages, page;
  gboolean dirty;
  /* view */
  double zoom;             /* 1.0 = 100 % (96 dpi) */
  int fit;                 /* 0 none, 1 width, 2 page */
  double scx, scy;         /* scroll offset of the page in css px */
  double vw, vh, sx0, sy0; /* stage size / origin in css px */
  double dpr;
  double pw_pt, ph_pt;     /* page size in points */
  double ox, oy;           /* page origin inside the stage, css px */
  double sdev;             /* device px per point */
  gboolean view_dirty, base_dirty;
  cairo_surface_t *cache, *base, *view;
  int cache_page, cache_w, cache_h;
  guint cache_rev;
  guint rev;               /* bumped on every document change */
  guint8 *flip;
  gsize flip_cap;
  int tex_w, tex_h;
  /* tools */
  int tool, color, width_i, font_i;
  gboolean dragging, panning, moving;
  double px0, py0, px1, py1;      /* drag start / current, page points */
  double mx_last, my_last;
  GArray *pen;
  int sel_page, sel_annot;        /* selected annotation */
  double move_dx, move_dy;
  int sel_a, sel_b;               /* selected text range, char indices (or -1) */
  int sel_anchor;
  PgText *text;                   /* per page text cache */
  CatsPdfChar *cur_chars; int cur_n;
  /* find */
  char query[256];
  GArray *hits;
  int hit_cur;
  /* undo */
  GArray *undo;
  /* thumbnails */
  int th_start, th_n;
  guint8 *th_done;
  int th_cursor;
  /* dialog */
  DlgMode dlg;
  double dlg_x, dlg_y;
  int dlg_page;
  double wheel_acc;
  gboolean quit, ctrl;
  /* elements */
  int e_stage, e_view, e_pageno, e_pagecnt, e_zoom, e_find, e_findinfo, e_msg, e_info, e_dlg, e_dlgtitle, e_dlginput,
      e_dlgtext, e_dlgmsg, e_thumbs, e_widthb, e_fontb, e_side, e_save;
} App;

static App A;
static const char *const VIEWKEY = "lpdf://view";

static void request_redraw(void) { luna_app_request_redraw(); }

/* ------------------------------------------------------------------ helpers */

static void msg(const char *fmt, ...) G_GNUC_PRINTF(1, 2);
static void msg(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  char *s = g_strdup_vprintf(fmt, ap);
  va_end(ap);
  if (A.e_msg >= 0) luna_set_text(A.e_msg, s);
  g_free(s);
}

static const char *base_name(const char *p)
{
  const char *s = strrchr(p, '/');
  return s ? s + 1 : p;
}

static void update_title(void)
{
  char *t = g_strdup_printf("%s%s - lpdf", A.dirty ? "● " : "", A.pdf ? base_name(A.path) : "lpdf");
  luna_platform_set_title(t);
  g_free(t);
}

static void mark_changed(void)
{
  A.rev++;
  A.dirty = TRUE;
  A.base_dirty = A.view_dirty = TRUE;
  update_title();
  if (A.e_save >= 0) luna_add_class(A.e_save, "hot");
  request_redraw();
}

static void clear_text_cache(void)
{
  if (A.text) {
    for (int i = 0; i < A.npages; i++) { g_free(A.text[i].c); g_free(A.text[i].k); g_free(A.text[i].map); }
    g_free(A.text);
    A.text = NULL;
  }
  A.cur_chars = NULL;
  A.cur_n = 0;
}

static PgText *get_text(int page)
{
  if (!A.pdf || page < 0 || page >= A.npages) return NULL;
  if (!A.text) A.text = g_new0(PgText, A.npages);
  PgText *t = &A.text[page];
  if (t->ready) return t;
  int n = 0;
  t->c = cats_pdf_page_text(A.pdf, page, &n);
  t->n = n;
  t->k = g_new(gunichar, n + 1);
  t->map = g_new(int, n + 1);
  int k = 0;
  for (int i = 0; i < n; i++) {
    gunichar u = t->c[i].ch;
    if (!u || g_unichar_isspace(u)) continue;
    t->k[k] = g_unichar_tolower(u);
    t->map[k++] = i;
  }
  t->nk = k;
  t->ready = TRUE;
  return t;
}

static void load_cur_text(void)
{
  PgText *t = get_text(A.page);
  A.cur_chars = t ? t->c : NULL;
  A.cur_n = t ? t->n : 0;
}

static char *chars_utf8(const CatsPdfChar *c, int i0, int i1)
{
  GString *s = g_string_new(NULL);
  for (int i = i0; i <= i1; i++) {
    if (i > i0) {
      if (c[i].line != c[i - 1].line) g_string_append_c(s, '\n');
      else {
        double h = MAX(c[i].y1 - c[i].y0, 1), gap = c[i].x0 - c[i - 1].x1;
        if (gap > h * 0.25 && c[i].ch != ' ' && c[i - 1].ch != ' ') g_string_append_c(s, ' ');
      }
    }
    if (c[i].ch && g_unichar_validate(c[i].ch)) g_string_append_unichar(s, c[i].ch);
  }
  return g_string_free(s, FALSE);
}

/* ------------------------------------------------------------------ geometry */

static void page_metrics(void)
{
  if (!A.pdf) return;
  cats_pdf_page_size(A.pdf, A.page, &A.pw_pt, &A.ph_pt);
}

static void fit_zoom(void)
{
  if (!A.pdf || A.fit == 0 || A.vw < 50) return;
  double zw = (A.vw - 24) / (A.pw_pt * 4.0 / 3.0), zh = (A.vh - 24) / (A.ph_pt * 4.0 / 3.0);
  double z = A.fit == 1 ? zw : MIN(zw, zh);
  A.zoom = CLAMP(z, 0.1, 8.0);
}

static void layout(void)
{
  page_metrics();
  fit_zoom();
  double s = A.zoom * 4.0 / 3.0, pw = A.pw_pt * s, ph = A.ph_pt * s;
  double maxx = MAX(0, pw - A.vw + 24), maxy = MAX(0, ph - A.vh + 24);
  A.scx = CLAMP(A.scx, 0, maxx);
  A.scy = CLAMP(A.scy, 0, maxy);
  A.ox = pw + 24 <= A.vw ? (A.vw - pw) / 2 : 12 - A.scx;
  A.oy = ph + 24 <= A.vh ? (A.vh - ph) / 2 : 12 - A.scy;
  A.sdev = s * A.dpr;
}

static void to_page(double mx, double my, double *px, double *py)
{
  double s = A.zoom * 4.0 / 3.0;
  *px = (mx - A.sx0 - A.ox) / s;
  *py = (my - A.sy0 - A.oy) / s;
}

static gboolean in_stage(double mx, double my)
{
  return mx >= A.sx0 && my >= A.sy0 && mx < A.sx0 + A.vw && my < A.sy0 + A.vh;
}

static void scroll_to_rect(double x0, double y0, double x1, double y1)
{
  double s = A.zoom * 4.0 / 3.0;
  double cx = (x0 + x1) / 2 * s, cy = (y0 + y1) / 2 * s;
  double ax = A.scx, ay = A.scy;
  if (cx - A.scx < 40 || cx - A.scx > A.vw - 40) ax = cx - A.vw / 2;
  if (cy - A.scy < 40 || cy - A.scy > A.vh - 40) ay = cy - A.vh / 2;
  A.scx = MAX(ax, 0);
  A.scy = MAX(ay, 0);
}

/* ------------------------------------------------------------------ page cache and drawing */

static void free_surfaces(void)
{
  if (A.cache) { cairo_surface_destroy(A.cache); A.cache = NULL; }
  if (A.base) { cairo_surface_destroy(A.base); A.base = NULL; }
  A.cache_page = -1;
}

static cairo_surface_t *surface_from_rgba(guint8 *rgba, int w, int h)
{
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  if (cairo_surface_status(s)) return s;
  guint32 *d = (guint32 *)cairo_image_surface_get_data(s);
  int st = cairo_image_surface_get_stride(s) / 4;
  for (int y = 0; y < h; y++) {
    const guint8 *q = rgba + (gsize)y * w * 4;
    for (int x = 0; x < w; x++, q += 4) d[(gsize)y * st + x] = 0xFF000000u | ((guint32)q[0] << 16) | ((guint32)q[1] << 8) | q[2];
  }
  cairo_surface_mark_dirty(s);
  return s;
}

static void build_base(int VW, int VH)
{
  if (A.base) cairo_surface_destroy(A.base);
  A.base = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, VW, VH);
  cairo_t *cr = cairo_create(A.base);
  cairo_set_source_rgb(cr, 0.231, 0.247, 0.275);
  cairo_paint(cr);
  int PWd = MAX(1, (int)lround(A.pw_pt * A.sdev)), PHd = MAX(1, (int)lround(A.ph_pt * A.sdev));
  int ox = (int)lround(A.ox * A.dpr), oy = (int)lround(A.oy * A.dpr);
  GError *err = NULL;
  gboolean full = (gint64)PWd * PHd <= 24 * 1000 * 1000;
  /* shadow */
  cairo_set_source_rgba(cr, 0, 0, 0, 0.35);
  cairo_rectangle(cr, ox + 3, oy + 3, PWd, PHd);
  cairo_fill(cr);
  if (full) {
    if (!A.cache || A.cache_page != A.page || A.cache_w != PWd || A.cache_h != PHd || A.cache_rev != A.rev) {
      if (A.cache) { cairo_surface_destroy(A.cache); A.cache = NULL; }
      guint8 *rgba = cats_pdf_render(A.pdf, A.page, PWd, PHd, &err);
      if (rgba) { A.cache = surface_from_rgba(rgba, PWd, PHd); g_free(rgba); }
      else { msg("描画できません: %s", err ? err->message : "?"); g_clear_error(&err); }
      A.cache_page = A.page; A.cache_w = PWd; A.cache_h = PHd; A.cache_rev = A.rev;
    }
    if (A.cache) {
      cairo_set_source_surface(cr, A.cache, ox, oy);
      cairo_paint(cr);
    }
  } else {
    int rx = MAX(0, -ox), ry = MAX(0, -oy);
    int rw = MIN(PWd, VW - ox) - rx, rh = MIN(PHd, VH - oy) - ry;
    if (rw > 0 && rh > 0) {
      guint8 *rgba = cats_pdf_render_rect(A.pdf, A.page, PWd, PHd, rx, ry, rw, rh, &err);
      if (rgba) {
        cairo_surface_t *t = surface_from_rgba(rgba, rw, rh);
        cairo_set_source_surface(cr, t, ox + rx, oy + ry);
        cairo_paint(cr);
        cairo_surface_destroy(t);
        g_free(rgba);
      } else { msg("描画できません: %s", err ? err->message : "?"); g_clear_error(&err); }
    }
  }
  cairo_destroy(cr);
  A.base_dirty = FALSE;
}

static void rect_path(cairo_t *cr, double x0, double y0, double x1, double y1) { cairo_rectangle(cr, MIN(x0, x1), MIN(y0, y1), fabs(x1 - x0), fabs(y1 - y0)); }

static void draw_chars_rect(cairo_t *cr, const CatsPdfChar *c, int i0, int i1)
{
  int i = i0;
  while (i <= i1) {
    int j = i;
    double x0 = c[i].x0, y0 = c[i].y0, x1 = c[i].x1, y1 = c[i].y1;
    while (j + 1 <= i1 && c[j + 1].line == c[i].line) { j++; x0 = MIN(x0, c[j].x0); y0 = MIN(y0, c[j].y0); x1 = MAX(x1, c[j].x1); y1 = MAX(y1, c[j].y1); }
    cairo_rectangle(cr, x0, y0, x1 - x0, y1 - y0);
    i = j + 1;
  }
}

static void draw_overlay(cairo_t *cr)
{
  int ox = (int)lround(A.ox * A.dpr), oy = (int)lround(A.oy * A.dpr);
  cairo_save(cr);
  cairo_translate(cr, ox, oy);
  cairo_scale(cr, A.sdev, A.sdev);
  double px = 1.0 / A.sdev;
  /* search hits */
  for (guint i = 0; A.hits && i < A.hits->len; i++) {
    Hit h = g_array_index(A.hits, Hit, i);
    if (h.i1 >= A.cur_n) continue;
    cairo_new_path(cr);
    draw_chars_rect(cr, A.cur_chars, h.i0, h.i1);
    if ((int)i == A.hit_cur) cairo_set_source_rgba(cr, 1, 0.45, 0, 0.55); else cairo_set_source_rgba(cr, 1, 0.85, 0, 0.45);
    cairo_fill(cr);
  }
  if (A.sel_a >= 0 && A.sel_b >= A.sel_a && A.sel_b < A.cur_n) {
    cairo_new_path(cr);
    draw_chars_rect(cr, A.cur_chars, A.sel_a, A.sel_b);
    cairo_set_source_rgba(cr, 0.2, 0.45, 1, 0.35);
    cairo_fill(cr);
  }
  /* selected annotation */
  if (A.sel_annot >= 0 && A.sel_page == A.page) {
    CatsPdfAnnotInfo ai;
    if (cats_pdf_annot_info(A.pdf, A.page, A.sel_annot, &ai)) {
      double dx = A.moving ? A.move_dx : 0, dy = A.moving ? A.move_dy : 0;
      double d[2] = {5 * px, 3 * px};
      cairo_set_dash(cr, d, 2, 0);
      cairo_set_line_width(cr, 1.5 * px);
      cairo_set_source_rgba(cr, 0.1, 0.4, 1, 0.95);
      rect_path(cr, ai.x0 + dx, ai.y0 + dy, ai.x1 + dx, ai.y1 + dy);
      cairo_stroke(cr);
      cairo_set_dash(cr, NULL, 0, 0);
      g_free(ai.contents);
    }
  }
  /* drag preview */
  if (A.dragging && !A.panning && !A.moving) {
    double w = width_steps[A.width_i];
    const double *col = palette[A.color];
    cairo_set_line_width(cr, w);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    switch (A.tool) {
    case T_RECT: cairo_set_source_rgba(cr, col[0], col[1], col[2], 1); rect_path(cr, A.px0, A.py0, A.px1, A.py1); cairo_stroke(cr); break;
    case T_ELL:
      cairo_set_source_rgba(cr, col[0], col[1], col[2], 1);
      cairo_save(cr);
      cairo_translate(cr, (A.px0 + A.px1) / 2, (A.py0 + A.py1) / 2);
      cairo_scale(cr, MAX(fabs(A.px1 - A.px0) / 2, 0.01), MAX(fabs(A.py1 - A.py0) / 2, 0.01));
      cairo_arc(cr, 0, 0, 1, 0, 2 * M_PI);
      cairo_restore(cr);
      cairo_stroke(cr);
      break;
    case T_LINE: case T_ARROW: cairo_set_source_rgba(cr, col[0], col[1], col[2], 1); cairo_move_to(cr, A.px0, A.py0); cairo_line_to(cr, A.px1, A.py1); cairo_stroke(cr); break;
    case T_PEN:
      cairo_set_source_rgba(cr, col[0], col[1], col[2], 1);
      for (guint i = 0; A.pen && i + 1 < A.pen->len; i += 2) {
        double x = g_array_index(A.pen, double, i), y = g_array_index(A.pen, double, i + 1);
        if (i == 0) cairo_move_to(cr, x, y); else cairo_line_to(cr, x, y);
      }
      cairo_stroke(cr);
      break;
    case T_HL: case T_UL: case T_ST:
      if (A.sel_a < 0) { cairo_set_source_rgba(cr, col[0], col[1], col[2], 0.35); rect_path(cr, A.px0, A.py0, A.px1, A.py1); cairo_fill(cr); }
      break;
    case T_TEXT: cairo_set_source_rgba(cr, 0.1, 0.4, 1, 0.8); cairo_set_line_width(cr, px); rect_path(cr, A.px0, A.py0, A.px1, A.py1); cairo_stroke(cr); break;
    default: break;
    }
  }
  cairo_restore(cr);
}

static void upload_view(cairo_surface_t *s, int VW, int VH)
{
  gsize need = (gsize)VW * VH * 4;
  if (A.flip_cap < need) {
    g_free(A.flip);
    A.flip = g_malloc(need);
    A.flip_cap = need;
  }
  cairo_surface_flush(s);
  const guint8 *d = cairo_image_surface_get_data(s);
  int st = cairo_image_surface_get_stride(s);
  for (int y = 0; y < VH; y++) {
    const guint32 *src = (const guint32 *)(d + (gsize)(VH - 1 - y) * st);
    guint8 *dst = A.flip + (gsize)y * VW * 4;
    for (int x = 0; x < VW; x++, dst += 4) {
      guint32 v = src[x];
      dst[0] = (guint8)(v >> 16); dst[1] = (guint8)(v >> 8); dst[2] = (guint8)v; dst[3] = 255;
    }
  }
  luna_update_texture_rgba(VIEWKEY, VW, VH, A.flip);
}

static void refresh_stage_style(void)
{
  char st[256];
  snprintf(st, sizeof st, "left:0px;top:0px;width:%dpx;height:%dpx;background-image:url('%s');", (int)A.vw, (int)A.vh, VIEWKEY);
  luna_dom_set_attr(A.e_view, "style", st);
}

static void set_text_cached(int idx, char *last, gsize cap, const char *text)
{
  if (strcmp(last, text)) { g_strlcpy(last, text, cap); luna_set_text(idx, text); }
}

static void update_labels(void)
{
  if (!A.pdf) return;
  static char l_cnt[32], l_zoom[32], l_w[32], l_f[32], l_info[64], l_page[32];
  char b[64];
  snprintf(b, sizeof b, "%d", A.page + 1);
  if (strcmp(l_page, b) && luna_focused_element() != A.e_pageno) { g_strlcpy(l_page, b, sizeof l_page); luna_set_value(A.e_pageno, b); }
  snprintf(b, sizeof b, "/ %d", A.npages);
  set_text_cached(A.e_pagecnt, l_cnt, sizeof l_cnt, b);
  snprintf(b, sizeof b, "%d%%", (int)lround(A.zoom * 100));
  set_text_cached(A.e_zoom, l_zoom, sizeof l_zoom, b);
  snprintf(b, sizeof b, "線 %g", width_steps[A.width_i]);
  set_text_cached(A.e_widthb, l_w, sizeof l_w, b);
  snprintf(b, sizeof b, "文字 %g", font_steps[A.font_i]);
  set_text_cached(A.e_fontb, l_f, sizeof l_f, b);
  snprintf(b, sizeof b, "%.0f × %.0f pt", A.pw_pt, A.ph_pt);
  set_text_cached(A.e_info, l_info, sizeof l_info, b);
}

static void render_view(void)
{
  if (!A.pdf) {
    luna_dom_set_attr(A.e_view, "style", "width:0px;height:0px;");
    return;
  }
  layout();
  int VW = MAX(1, (int)ceil(A.vw * A.dpr)), VH = MAX(1, (int)ceil(A.vh * A.dpr));
  if (!A.view || cairo_image_surface_get_width(A.view) != VW || cairo_image_surface_get_height(A.view) != VH) {
    if (A.view) cairo_surface_destroy(A.view);
    A.view = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, VW, VH);
    A.base_dirty = TRUE;
    refresh_stage_style();
  }
  if (A.base_dirty || !A.base || cairo_image_surface_get_width(A.base) != VW || cairo_image_surface_get_height(A.base) != VH) build_base(VW, VH);
  cairo_t *cr = cairo_create(A.view);
  cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
  cairo_set_source_surface(cr, A.base, 0, 0);
  cairo_paint(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
  draw_overlay(cr);
  cairo_destroy(cr);
  upload_view(A.view, VW, VH);
  update_labels();
  A.view_dirty = FALSE;
  request_redraw();
}

/* ------------------------------------------------------------------ thumbnails */

static void thumbs_rebuild(void)
{
  if (!A.pdf) { luna_dom_set_inner_html(A.e_thumbs, ""); return; }
  int win = MIN(A.npages, 240);
  A.th_start = CLAMP(A.page - win / 3, 0, MAX(A.npages - win, 0));
  A.th_n = win;
  GString *h = g_string_new(NULL);
  for (int i = A.th_start; i < A.th_start + win; i++) {
    double w = 100, ht = 140;
    cats_pdf_page_size(A.pdf, i, &w, &ht);
    int tw = 96, th = (int)lround(96 * ht / w);
    g_string_append_printf(h, "<div id=\"th%d\" class=\"th%s\" onclick=\"lp_thumb\"><div id=\"ti%d\" class=\"ti\" style=\"width:%dpx;height:%dpx;background-image:url('lpdf://t%d');\"></div><div class=\"tn\">%d</div></div>",
                           i, i == A.page ? " cur" : "", i, tw, MIN(th, 200), i, i + 1);
  }
  luna_dom_set_inner_html(A.e_thumbs, h->str);
  g_string_free(h, TRUE);
  g_free(A.th_done);
  A.th_done = g_new0(guint8, A.npages);
  A.th_cursor = 0;
}

static void thumbs_mark_current(void)
{
  if (!A.pdf) return;
  if (A.page < A.th_start || A.page >= A.th_start + A.th_n) { thumbs_rebuild(); return; }
  for (int i = A.th_start; i < A.th_start + A.th_n; i++) {
    char id[24];
    snprintf(id, sizeof id, "th%d", i);
    int e = luna_get_element_by_id(id);
    if (e < 0) continue;
    if (i == A.page) luna_add_class(e, "cur"); else luna_remove_class(e, "cur");
  }
}

static void thumb_tick(void)
{
  if (!A.pdf || !A.th_done) return;
  /* nearest to the current page first */
  for (int step = 0; step < A.th_n; step++) {
    int d = (step + 1) / 2, i = A.page + ((step & 1) ? d : -d);
    if (step == 0) i = A.page;
    if (i < A.th_start || i >= A.th_start + A.th_n || A.th_done[i]) continue;
    double w, h;
    cats_pdf_page_size(A.pdf, i, &w, &h);
    int tw = (int)(96 * A.dpr), th = (int)lround(tw * h / w);
    if (th > 200 * A.dpr) th = (int)(200 * A.dpr);
    guint8 *rgba = cats_pdf_render(A.pdf, i, tw, (int)lround(tw * h / w), NULL);
    A.th_done[i] = 1;
    if (!rgba) return;
    int rh = (int)lround(tw * h / w);
    guint8 *f = g_malloc((gsize)tw * rh * 4);
    for (int y = 0; y < rh; y++) memcpy(f + (gsize)y * tw * 4, rgba + (gsize)(rh - 1 - y) * tw * 4, (gsize)tw * 4);
    char key[32];
    snprintf(key, sizeof key, "lpdf://t%d", i);
    luna_update_texture_rgba(key, tw, rh, f);
    g_free(f);
    g_free(rgba);
    request_redraw();
    return;
  }
}

static void thumbs_invalidate(void)
{
  if (A.th_done) memset(A.th_done, 0, (gsize)A.npages);
}

/* ------------------------------------------------------------------ document */

static void set_tool(int t);
static void clear_selection(void);

static void search_update_hits(void);

static void goto_page(int p)
{
  if (!A.pdf) return;
  p = CLAMP(p, 0, A.npages - 1);
  if (p != A.page) {
    A.page = p;
    A.scx = A.scy = 0;
    A.sel_annot = -1;
    clear_selection();
    A.base_dirty = TRUE;
    load_cur_text();
    search_update_hits();
    thumbs_mark_current();
  }
  A.view_dirty = TRUE;
  request_redraw();
}

static void close_doc(void)
{
  free_surfaces();
  clear_text_cache();
  if (A.pdf) cats_pdf_free(A.pdf);
  A.pdf = NULL;
  A.npages = 0;
  A.dirty = FALSE;
  if (A.hits) g_array_set_size(A.hits, 0);
  g_array_set_size(A.undo, 0);
}

static gboolean open_data(const char *path, guint8 *data, gsize len, int page, gboolean keep_view)
{
  GError *err = NULL;
  CatsPdf *p = cats_pdf_open(data, len, &err);
  if (!p) {
    msg("開けません: %s", err ? err->message : "?");
    g_clear_error(&err);
    return FALSE;
  }
  double zoom = A.zoom, scx = A.scx, scy = A.scy;
  int fit = A.fit;
  close_doc();
  A.pdf = p;
  g_strlcpy(A.path, path, sizeof A.path);
  A.npages = cats_pdf_page_count(p);
  A.page = CLAMP(page, 0, A.npages - 1);
  A.dirty = FALSE;
  A.sel_annot = -1;
  A.sel_a = A.sel_b = -1;
  A.rev++;
  if (keep_view) { A.zoom = zoom; A.scx = scx; A.scy = scy; A.fit = fit; }
  else { A.scx = A.scy = 0; A.fit = 1; }
  A.base_dirty = A.view_dirty = TRUE;
  load_cur_text();
  thumbs_rebuild();
  update_title();
  if (A.e_save >= 0) luna_remove_class(A.e_save, "hot");
  return TRUE;
}

static gboolean open_file(const char *path)
{
  gchar *data = NULL;
  gsize len = 0;
  GError *err = NULL;
  if (!g_file_get_contents(path, &data, &len, &err)) {
    msg("読み込めません: %s", err->message);
    g_error_free(err);
    return FALSE;
  }
  char *abs = realpath(path, NULL);
  gboolean ok = open_data(abs ? abs : path, (guint8 *)data, len, 0, FALSE);
  free(abs);
  g_free(data);
  if (ok) {
    char *t = cats_pdf_info(A.pdf, "Title");
    msg("%s を開きました（%d ページ）%s%s", base_name(A.path), A.npages, t ? " — " : "", t ? t : "");
    g_free(t);
  }
  return ok;
}

static gboolean save_to(const char *path)
{
  if (!A.pdf) return FALSE;
  gsize n;
  GError *err = NULL;
  guint8 *out = cats_pdf_save(A.pdf, &n, &err);
  if (!out) { msg("保存できません"); return FALSE; }
  if (!g_file_set_contents(path, (const char *)out, (gssize)n, &err)) {
    msg("保存できません: %s", err->message);
    g_error_free(err);
    g_free(out);
    return FALSE;
  }
  gboolean ok = open_data(path, out, n, A.page, TRUE);
  g_free(out);
  if (ok) msg("%s に保存しました", base_name(path));
  return ok;
}

static void do_save(void)
{
  if (!A.pdf) return;
  if (!A.dirty) { msg("変更はありません"); return; }
  save_to(A.path);
}

/* ------------------------------------------------------------------ search */

static void search_update_hits(void)
{
  g_array_set_size(A.hits, 0);
  A.hit_cur = -1;
  if (!A.pdf || !A.query[0]) return;
  PgText *t = get_text(A.page);
  if (!t) return;
  glong ql = 0;
  gunichar *q = g_utf8_to_ucs4_fast(A.query, -1, &ql);
  int m = 0;
  for (glong i = 0; i < ql; i++) if (!g_unichar_isspace(q[i])) q[m++] = g_unichar_tolower(q[i]);
  for (int i = 0; m > 0 && i + m <= t->nk; i++) {
    int j = 0;
    while (j < m && t->k[i + j] == q[j]) j++;
    if (j == m) {
      Hit h = {t->map[i], t->map[i + m - 1]};
      g_array_append_val(A.hits, h);
      i += m - 1;
    }
  }
  g_free(q);
}

static void find_set_page(int p)
{
  A.page = p;
  A.scx = A.scy = 0;
  A.base_dirty = TRUE;
  clear_selection();
  load_cur_text();
  search_update_hits();
}

static void find_step(int dir)
{
  if (!A.pdf) return;
  const char *v = luna_get_value(A.e_find);
  gboolean changed = strcmp(v ? v : "", A.query) != 0;
  g_strlcpy(A.query, v ? v : "", sizeof A.query);
  if (!A.query[0]) {
    search_update_hits();
    luna_set_text(A.e_findinfo, "");
    A.view_dirty = TRUE;
    request_redraw();
    return;
  }
  if (changed) search_update_hits();
  int page = A.page, idx = changed ? (dir > 0 ? -1 : (int)A.hits->len) : A.hit_cur;
  for (int tries = 0; tries <= A.npages; tries++) {
    int next = idx + dir;
    if (next >= 0 && next < (int)A.hits->len) {
      A.hit_cur = next;
      Hit h = g_array_index(A.hits, Hit, next);
      layout();
      scroll_to_rect(A.cur_chars[h.i0].x0, A.cur_chars[h.i0].y0, A.cur_chars[h.i1].x1, A.cur_chars[h.i1].y1);
      char b[96];
      snprintf(b, sizeof b, "%d/%d", next + 1, (int)A.hits->len);
      luna_set_text(A.e_findinfo, b);
      thumbs_mark_current();
      A.base_dirty = A.view_dirty = TRUE;
      request_redraw();
      return;
    }
    page = (page + dir + A.npages) % A.npages;
    find_set_page(page);
    idx = dir > 0 ? -1 : (int)A.hits->len;
  }
  luna_set_text(A.e_findinfo, "見つかりません");
  A.view_dirty = TRUE;
  request_redraw();
}

/* ------------------------------------------------------------------ selection / annotations */

static void clear_selection(void)
{
  A.sel_a = A.sel_b = -1;
  A.sel_anchor = -1;
}

static int char_at(double px, double py)
{
  int best = -1;
  double bd = 1e30;
  for (int i = 0; i < A.cur_n; i++) {
    const CatsPdfChar *c = &A.cur_chars[i];
    double h = MAX(c->y1 - c->y0, 1);
    if (py < c->y0 - h * 0.4 || py > c->y1 + h * 0.4) continue;
    double dx = px < c->x0 ? c->x0 - px : (px > c->x1 ? px - c->x1 : 0);
    double dy = py < c->y0 ? c->y0 - py : (py > c->y1 ? py - c->y1 : 0);
    double d = dx * dx + dy * dy * 4;
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}

static int annot_at(double px, double py)
{
  int n = cats_pdf_annot_count(A.pdf, A.page);
  for (int i = n - 1; i >= 0; i--) {
    CatsPdfAnnotInfo ai;
    if (!cats_pdf_annot_info(A.pdf, A.page, i, &ai)) continue;
    gboolean skip = !strcmp(ai.subtype, "Link") || !strcmp(ai.subtype, "Popup") || !strcmp(ai.subtype, "Widget");
    g_free(ai.contents);
    if (skip) continue;
    if (px >= ai.x0 - 3 && px <= ai.x1 + 3 && py >= ai.y0 - 3 && py <= ai.y1 + 3) return i;
  }
  return -1;
}

static void undo_push(int count)
{
  Undo u = {A.page, count};
  g_array_append_val(A.undo, u);
}

static void hl_color(double *c)
{
  if (A.color == 0 || A.color == 5 || A.color == 7) { c[0] = 1; c[1] = 0.92; c[2] = 0.1; }
  else memcpy(c, palette[A.color], 3 * sizeof(double));
}

static gboolean add_annot(CatsPdfAnnot *a)
{
  GError *err = NULL;
  if (!cats_pdf_annot_add(A.pdf, A.page, a, &err)) {
    msg("注釈を追加できません: %s", err ? err->message : "?");
    g_clear_error(&err);
    return FALSE;
  }
  return TRUE;
}

static void add_text_markup(int tool)
{
  if (A.sel_a < 0 || A.sel_b < A.sel_a) return;
  int added = 0;
  int i = A.sel_a;
  while (i <= A.sel_b) {
    int j = i;
    const CatsPdfChar *c = A.cur_chars;
    double x0 = c[i].x0, y0 = c[i].y0, x1 = c[i].x1, y1 = c[i].y1;
    while (j + 1 <= A.sel_b && c[j + 1].line == c[i].line) { j++; x0 = MIN(x0, c[j].x0); y0 = MIN(y0, c[j].y0); x1 = MAX(x1, c[j].x1); y1 = MAX(y1, c[j].y1); }
    CatsPdfAnnot a = {0};
    a.type = tool == T_HL ? CATS_PDF_ANNOT_HIGHLIGHT : (tool == T_UL ? CATS_PDF_ANNOT_UNDERLINE : CATS_PDF_ANNOT_STRIKEOUT);
    a.x0 = x0; a.y0 = y0; a.x1 = x1; a.y1 = y1;
    if (tool == T_HL) { double c3[3]; hl_color(c3); a.r = c3[0]; a.g = c3[1]; a.b = c3[2]; a.opacity = 1; }
    else { a.r = palette[A.color][0]; a.g = palette[A.color][1]; a.b = palette[A.color][2]; a.width = width_steps[A.width_i]; }
    if (add_annot(&a)) added++;
    i = j + 1;
  }
  if (added) { undo_push(added); mark_changed(); msg("注釈を追加しました"); }
  clear_selection();
}

static void finish_drag(void)
{
  double x0 = A.px0, y0 = A.py0, x1 = A.px1, y1 = A.py1;
  double dist = hypot(x1 - x0, y1 - y0);
  CatsPdfAnnot a = {0};
  a.r = palette[A.color][0]; a.g = palette[A.color][1]; a.b = palette[A.color][2];
  a.width = width_steps[A.width_i];
  a.x0 = x0; a.y0 = y0; a.x1 = x1; a.y1 = y1;
  gboolean ok = FALSE;
  switch (A.tool) {
  case T_RECT: case T_ELL:
    if (fabs(x1 - x0) > 2 && fabs(y1 - y0) > 2) { a.type = A.tool == T_RECT ? CATS_PDF_ANNOT_RECT : CATS_PDF_ANNOT_ELLIPSE; ok = add_annot(&a); }
    break;
  case T_LINE: case T_ARROW:
    if (dist > 3) { a.type = A.tool == T_LINE ? CATS_PDF_ANNOT_LINE : CATS_PDF_ANNOT_ARROW; ok = add_annot(&a); }
    break;
  case T_PEN:
    if (A.pen && A.pen->len >= 2) {
      a.type = CATS_PDF_ANNOT_INK;
      a.points = (const double *)A.pen->data;
      a.npoints = (int)A.pen->len / 2;
      ok = add_annot(&a);
    }
    break;
  case T_HL: case T_UL: case T_ST:
    if (A.sel_a >= 0) { add_text_markup(A.tool); return; }
    if (A.tool == T_HL && fabs(x1 - x0) > 2 && fabs(y1 - y0) > 2) {
      double c3[3]; hl_color(c3);
      a.type = CATS_PDF_ANNOT_HIGHLIGHT; a.r = c3[0]; a.g = c3[1]; a.b = c3[2]; a.opacity = 1;
      ok = add_annot(&a);
    }
    break;
  default: break;
  }
  if (ok) { undo_push(1); mark_changed(); msg("注釈を追加しました（Ctrl+Z で取り消し）"); }
}

static void undo_last(void)
{
  if (!A.pdf || !A.undo->len) { msg("取り消す操作がありません"); return; }
  Undo u = g_array_index(A.undo, Undo, A.undo->len - 1);
  g_array_set_size(A.undo, A.undo->len - 1);
  if (u.page < 0 || u.page >= A.npages) return;
  for (int k = 0; k < u.count; k++) {
    int n = cats_pdf_annot_count(A.pdf, u.page);
    if (n > 0) cats_pdf_annot_delete(A.pdf, u.page, n - 1);
  }
  A.sel_annot = -1;
  mark_changed();
  msg("取り消しました");
}

/* ------------------------------------------------------------------ dialogs */

static void dlg_show(DlgMode mode, const char *title, const char *msgtext, const char *initial, gboolean multiline)
{
  A.dlg = mode;
  luna_set_text(A.e_dlgtitle, title);
  luna_set_text(A.e_dlgmsg, msgtext ? msgtext : "");
  gboolean input = mode == DLG_OPEN || mode == DLG_SAVEAS || mode == DLG_TEXT;
  if (input && !multiline) { luna_remove_class(A.e_dlginput, "hidden"); luna_set_value(A.e_dlginput, initial ? initial : ""); }
  else luna_add_class(A.e_dlginput, "hidden");
  if (input && multiline) { luna_remove_class(A.e_dlgtext, "hidden"); luna_set_value(A.e_dlgtext, initial ? initial : ""); }
  else luna_add_class(A.e_dlgtext, "hidden");
  luna_remove_class(A.e_dlg, "hidden");
  if (input) luna_focus_element(multiline ? A.e_dlgtext : A.e_dlginput);
  request_redraw();
}

static void dlg_hide(void)
{
  A.dlg = DLG_NONE;
  luna_add_class(A.e_dlg, "hidden");
  luna_focus_element(-1);
  request_redraw();
}

static void open_dialog(void)
{
  char *dir = A.path[0] ? g_path_get_dirname(A.path) : g_get_current_dir();
  char *init = g_strdup_printf("%s/", dir);
  dlg_show(DLG_OPEN, "PDF を開く", "ファイルのパスを入力してください（ウィンドウにドロップしても開けます）", init, FALSE);
  g_free(init);
  g_free(dir);
}

static void quit_request(void)
{
  if (A.pdf && A.dirty) dlg_show(DLG_CONFIRM_QUIT, "終了", "保存されていない変更があります。破棄して終了しますか？", NULL, FALSE);
  else A.quit = TRUE;
}

static void dlg_ok(void)
{
  DlgMode m = A.dlg;
  const char *v = luna_get_value(A.e_dlginput);
  char val[PATH_MAX];
  g_strlcpy(val, v ? v : "", sizeof val);
  char *text = NULL;
  if (m == DLG_TEXT) { const char *t = luna_get_value(A.e_dlgtext); text = g_strdup(t ? t : ""); }
  double x = A.dlg_x, y = A.dlg_y;
  int page = A.dlg_page;
  dlg_hide();
  switch (m) {
  case DLG_OPEN: {
    char *p = g_strstrip(val);
    if (p[0] == '~' && p[1] == '/') { char *h = g_strdup_printf("%s%s", g_get_home_dir(), p + 1); open_file(h); g_free(h); }
    else if (*p) open_file(p);
    break;
  }
  case DLG_SAVEAS: if (val[0] && A.pdf) save_to(g_strstrip(val)); break;
  case DLG_TEXT:
    if (text && *g_strstrip(text) && A.pdf && page == A.page) {
      CatsPdfAnnot a = {0};
      a.type = CATS_PDF_ANNOT_TEXT;
      a.x0 = x; a.y0 = y;
      double fs = font_steps[A.font_i];
      int lines = 1;
      double maxc = 1;
      int cur = 0;
      for (const char *p = text; *p; p = g_utf8_next_char(p)) {
        if (*p == '\n') { lines++; cur = 0; } else { cur += g_unichar_iswide(g_utf8_get_char(p)) ? 2 : 1; maxc = MAX(maxc, cur); }
      }
      a.x1 = x + maxc * fs * 0.55 + 6;
      a.y1 = y + lines * fs * 1.25 + 4;
      a.font_size = fs;
      a.r = palette[A.color][0]; a.g = palette[A.color][1]; a.b = palette[A.color][2];
      a.text = text;
      if (add_annot(&a)) { undo_push(1); mark_changed(); msg("テキストを追加しました"); }
    }
    break;
  case DLG_CONFIRM_DELETE:
    if (A.pdf && A.npages > 1 && cats_pdf_page_delete(A.pdf, A.page)) {
      A.npages = cats_pdf_page_count(A.pdf);
      A.page = MIN(A.page, A.npages - 1);
      clear_text_cache();
      g_array_set_size(A.undo, 0);
      A.sel_annot = -1;
      clear_selection();
      load_cur_text();
      thumbs_rebuild();
      mark_changed();
      msg("ページを削除しました");
    }
    break;
  case DLG_CONFIRM_QUIT: A.quit = TRUE; break;
  case DLG_CONFIRM_OPEN: break;
  default: break;
  }
  g_free(text);
}

/* ------------------------------------------------------------------ tools and handlers */

static void set_tool(int t)
{
  A.tool = t;
  for (int i = 0; i < T__N; i++) {
    int e = luna_get_element_by_id(tool_ids[i]);
    if (e >= 0) { if (i == t) luna_add_class(e, "on"); else luna_remove_class(e, "on"); }
  }
  A.dragging = A.panning = A.moving = FALSE;
  if (t != T_SEL && t != T_HL && t != T_UL && t != T_ST) clear_selection();
  A.view_dirty = TRUE;
  msg("%s", tool_names[t]);
  request_redraw();
}

static void set_color(int c)
{
  A.color = c;
  for (int i = 0; i < 8; i++) {
    char id[8];
    snprintf(id, sizeof id, "c%d", i);
    int e = luna_get_element_by_id(id);
    if (e >= 0) { if (i == c) luna_add_class(e, "on"); else luna_remove_class(e, "on"); }
  }
  /* recolour the selected annotation is not supported: annotations keep their appearance */
}

static void zoom_by(int dir, double cx, double cy)
{
  if (!A.pdf) return;
  double old = A.zoom, z = old;
  if (dir > 0) { for (guint i = 0; i < G_N_ELEMENTS(zoom_steps); i++) if (zoom_steps[i] > old * 1.01) { z = zoom_steps[i]; break; } if (z == old) z = zoom_steps[G_N_ELEMENTS(zoom_steps) - 1]; }
  else { z = zoom_steps[0]; for (guint i = 0; i < G_N_ELEMENTS(zoom_steps); i++) if (zoom_steps[i] < old * 0.99) z = zoom_steps[i]; }
  if (z == old) return;
  layout();
  /* keep the point under (cx, cy) fixed */
  double s0 = old * 4.0 / 3.0, s1 = z * 4.0 / 3.0;
  double px = (cx - A.sx0 - A.ox) / s0, py = (cy - A.sy0 - A.oy) / s0;
  A.fit = 0;
  A.zoom = z;
  if (A.pw_pt * s1 + 24 > A.vw) A.scx = 12 + px * s1 - (cx - A.sx0);
  if (A.ph_pt * s1 + 24 > A.vh) A.scy = 12 + py * s1 - (cy - A.sy0);
  A.base_dirty = A.view_dirty = TRUE;
  request_redraw();
}

#define H(name) static void name(LunaElement *e)
H(lp_open) { (void)e; open_dialog(); }
H(lp_save) { (void)e; do_save(); }
H(lp_saveas) { (void)e; if (A.pdf) dlg_show(DLG_SAVEAS, "名前を付けて保存", "保存先のパスを入力してください", A.path, FALSE); }
H(lp_prev) { (void)e; goto_page(A.page - 1); }
H(lp_next) { (void)e; goto_page(A.page + 1); }
H(lp_zin) { (void)e; zoom_by(1, A.sx0 + A.vw / 2, A.sy0 + A.vh / 2); }
H(lp_zout) { (void)e; zoom_by(-1, A.sx0 + A.vw / 2, A.sy0 + A.vh / 2); }
H(lp_fitw) { (void)e; A.fit = 1; A.scx = 0; A.base_dirty = A.view_dirty = TRUE; request_redraw(); }
H(lp_fitp) { (void)e; A.fit = 2; A.scx = A.scy = 0; A.base_dirty = A.view_dirty = TRUE; request_redraw(); }
H(lp_rotl) { (void)e; if (A.pdf && cats_pdf_page_rotate(A.pdf, A.page, cats_pdf_page_rotation(A.pdf, A.page) - 90)) { clear_text_cache(); load_cur_text(); thumbs_invalidate(); g_array_set_size(A.undo, 0); mark_changed(); } }
H(lp_rotr) { (void)e; if (A.pdf && cats_pdf_page_rotate(A.pdf, A.page, cats_pdf_page_rotation(A.pdf, A.page) + 90)) { clear_text_cache(); load_cur_text(); thumbs_invalidate(); g_array_set_size(A.undo, 0); mark_changed(); } }
H(lp_findnext) { (void)e; find_step(1); }
H(lp_findprev) { (void)e; find_step(-1); }
H(lp_width) { (void)e; A.width_i = (A.width_i + 1) % (int)G_N_ELEMENTS(width_steps); update_labels(); }
H(lp_font) { (void)e; A.font_i = (A.font_i + 1) % (int)G_N_ELEMENTS(font_steps); update_labels(); }
H(lp_dlg_ok) { (void)e; dlg_ok(); }
H(lp_dlg_cancel) { (void)e; dlg_hide(); }

H(lp_addpage)
{
  (void)e;
  if (!A.pdf) return;
  if (cats_pdf_page_insert_blank(A.pdf, A.page, A.pw_pt, A.ph_pt)) {
    A.npages = cats_pdf_page_count(A.pdf);
    clear_text_cache();
    g_array_set_size(A.undo, 0);
    thumbs_rebuild();
    mark_changed();
    goto_page(A.page + 1);
    msg("白紙のページを追加しました");
  }
}

H(lp_delpage)
{
  (void)e;
  if (!A.pdf) return;
  if (A.npages < 2) { msg("最後のページは削除できません"); return; }
  char *m = g_strdup_printf("%d ページ目を削除しますか？（保存するまで元のファイルは変わりません）", A.page + 1);
  dlg_show(DLG_CONFIRM_DELETE, "ページを削除", m, NULL, FALSE);
  g_free(m);
}

static void move_page(int dir)
{
  if (!A.pdf) return;
  int to = A.page + dir;
  if (to < 0 || to >= A.npages) return;
  if (cats_pdf_page_move(A.pdf, A.page, to)) {
    A.page = to;
    clear_text_cache();
    g_array_set_size(A.undo, 0);
    load_cur_text();
    thumbs_rebuild();
    mark_changed();
    msg("ページを移動しました（%d ページ目）", to + 1);
  }
}
H(lp_pageup) { (void)e; move_page(-1); }
H(lp_pagedown) { (void)e; move_page(1); }

H(lp_delannot)
{
  (void)e;
  if (A.pdf && A.sel_annot >= 0 && cats_pdf_annot_delete(A.pdf, A.page, A.sel_annot)) {
    A.sel_annot = -1;
    g_array_set_size(A.undo, 0);
    mark_changed();
    msg("注釈を削除しました");
  } else msg("削除する注釈を「移動」ツールでクリックして選択してください");
}

H(lp_copy)
{
  (void)e;
  if (A.sel_a >= 0 && A.sel_b >= A.sel_a && A.sel_b < A.cur_n) {
    char *t = chars_utf8(A.cur_chars, A.sel_a, A.sel_b);
    luna_clipboard_set(t);
    msg("%d 文字をコピーしました", (int)g_utf8_strlen(t, -1));
    g_free(t);
  } else if (A.pdf) {
    char *t = cats_pdf_page_text_utf8(A.pdf, A.page);
    luna_clipboard_set(t);
    msg("ページのテキストをコピーしました");
    g_free(t);
  }
}

static int which(const char *prefix, int n, LunaElement *e)
{
  for (int i = 0; i < n; i++) {
    char id[24];
    snprintf(id, sizeof id, "%s%d", prefix, i);
    int idx = luna_get_element_by_id(id);
    if (idx >= 0 && luna_element_at(idx) == e) return i;
  }
  return -1;
}

H(lp_tool)
{
  for (int k = 0; k < T__N; k++) {
    int idx = luna_get_element_by_id(tool_ids[k]);
    if (idx >= 0 && luna_element_at(idx) == e) { set_tool(k); return; }
  }
}
H(lp_color) { int i = which("c", 8, e); if (i >= 0) set_color(i); }
H(lp_thumb)
{
  for (int k = A.th_start; k < A.th_start + A.th_n; k++) {
    char id[24];
    snprintf(id, sizeof id, "th%d", k);
    int idx = luna_get_element_by_id(id);
    if (idx >= 0 && luna_element_at(idx) == e) { goto_page(k); return; }
  }
}
#undef H

/* ------------------------------------------------------------------ input */

static gboolean text_focus(void)
{
  int f = luna_focused_element();
  return f >= 0 && (f == A.e_find || f == A.e_pageno || f == A.e_dlginput || f == A.e_dlgtext);
}

static int on_mouse_button(int button, int action, int mods, double x, double y, void *ud)
{
  (void)mods; (void)ud;
  A.mx_last = x; A.my_last = y;
  if (A.dlg != DLG_NONE || !A.pdf) return 0;
  if (action == LUNA_RELEASE) {
    if (!A.dragging) return 0;
    A.dragging = FALSE;
    if (A.panning) { A.panning = FALSE; return 1; }
    if (A.moving) {
      A.moving = FALSE;
      if (A.sel_annot >= 0 && (fabs(A.move_dx) > 0.5 || fabs(A.move_dy) > 0.5)) {
        CatsPdfAnnotInfo ai;
        if (cats_pdf_annot_info(A.pdf, A.page, A.sel_annot, &ai)) {
          cats_pdf_annot_set_rect(A.pdf, A.page, A.sel_annot, ai.x0 + A.move_dx, ai.y0 + A.move_dy, ai.x1 + A.move_dx, ai.y1 + A.move_dy);
          g_free(ai.contents);
          g_array_set_size(A.undo, 0);
          mark_changed();
        }
      }
      A.view_dirty = TRUE;
      request_redraw();
      return 1;
    }
    switch (A.tool) {
    case T_HAND: case T_SEL: break;
    case T_TEXT:
      if (fabs(A.px1 - A.px0) < 4 && fabs(A.py1 - A.py0) < 4) {
        A.dlg_x = A.px0; A.dlg_y = A.py0; A.dlg_page = A.page;
        dlg_show(DLG_TEXT, "テキストを追加", "挿入するテキストを入力してください（改行できます）", "", TRUE);
      } else {
        A.dlg_x = MIN(A.px0, A.px1); A.dlg_y = MIN(A.py0, A.py1); A.dlg_page = A.page;
        dlg_show(DLG_TEXT, "テキストを追加", "挿入するテキストを入力してください（改行できます）", "", TRUE);
      }
      break;
    default: finish_drag(); break;
    }
    if (A.pen) g_array_set_size(A.pen, 0);
    A.view_dirty = TRUE;
    request_redraw();
    return 1;
  }
  if (action != LUNA_PRESS || button != LUNA_MOUSE_BUTTON_LEFT || !in_stage(x, y)) {
    return 0;
  }
  luna_focus_element(-1);
  double px, py;
  to_page(x, y, &px, &py);
  A.px0 = A.px1 = px; A.py0 = A.py1 = py;
  A.dragging = TRUE;
  A.panning = A.moving = FALSE;
  A.move_dx = A.move_dy = 0;
  if (A.tool == T_HAND) {
    int hit = annot_at(px, py);
    if (hit >= 0) {
      A.sel_annot = hit; A.sel_page = A.page;
      A.moving = TRUE;
      A.view_dirty = TRUE;
    } else {
      A.sel_annot = -1;
      A.panning = TRUE;
      A.view_dirty = TRUE;
    }
  } else if (A.tool == T_SEL || A.tool == T_HL || A.tool == T_UL || A.tool == T_ST) {
    int i = char_at(px, py);
    A.sel_anchor = i;
    A.sel_a = A.sel_b = i;
    if (i < 0) clear_selection();
    A.sel_annot = -1;
  } else if (A.tool == T_PEN) {
    g_array_set_size(A.pen, 0);
    g_array_append_val(A.pen, px);
    g_array_append_val(A.pen, py);
  }
  request_redraw();
  return 1;
}

static int on_mouse_move(double x, double y, void *ud)
{
  (void)ud;
  double dx = x - A.mx_last, dy = y - A.my_last;
  A.mx_last = x; A.my_last = y;
  if (!A.dragging) return 0;
  double px, py;
  to_page(x, y, &px, &py);
  A.px1 = px; A.py1 = py;
  double s = A.zoom * 4.0 / 3.0;
  if (A.panning) {
    A.scx -= dx; A.scy -= dy;
    A.view_dirty = A.base_dirty = TRUE;
  } else if (A.moving) {
    A.move_dx = px - A.px0; A.move_dy = py - A.py0;
    A.view_dirty = TRUE;
  } else if (A.tool == T_SEL || A.tool == T_HL || A.tool == T_UL || A.tool == T_ST) {
    int i = char_at(px, py);
    if (i >= 0 && A.sel_anchor < 0) A.sel_anchor = i;
    if (i >= 0 && A.sel_anchor >= 0) { A.sel_a = MIN(i, A.sel_anchor); A.sel_b = MAX(i, A.sel_anchor); }
    A.view_dirty = TRUE;
  } else if (A.tool == T_PEN) {
    if (A.pen->len >= 2) {
      double lx = g_array_index(A.pen, double, A.pen->len - 2), ly = g_array_index(A.pen, double, A.pen->len - 1);
      if (hypot(px - lx, py - ly) * s < 1.5) return 1;
    }
    g_array_append_val(A.pen, px);
    g_array_append_val(A.pen, py);
    A.view_dirty = TRUE;
  } else A.view_dirty = TRUE;
  (void)s;
  request_redraw();
  return 1;
}

static int on_scroll(double xoff, double yoff, void *ud)
{
  (void)ud;
  if (!A.pdf || A.dlg != DLG_NONE || !in_stage(A.mx_last, A.my_last)) return 0;
  gboolean ctrl = A.ctrl;
  if (ctrl) { zoom_by(yoff > 0 ? 1 : -1, A.mx_last, A.my_last); return 1; }
  layout();
  double s = A.zoom * 4.0 / 3.0, ph = A.ph_pt * s;
  double maxy = MAX(0, ph - A.vh + 24);
  double step = 60;
  if (xoff != 0) A.scx -= xoff * step;
  if (yoff != 0) {
    double ny = A.scy - yoff * step;
    if (maxy <= 0 || (ny > maxy + 1 && A.scy >= maxy - 1) || (ny < -1 && A.scy <= 1)) {
      A.wheel_acc += yoff;
      if (A.wheel_acc <= -2) { A.wheel_acc = 0; if (A.page + 1 < A.npages) { goto_page(A.page + 1); A.scy = 0; } }
      else if (A.wheel_acc >= 2) {
        A.wheel_acc = 0;
        if (A.page > 0) { goto_page(A.page - 1); layout(); A.scy = MAX(0, A.ph_pt * A.zoom * 4.0 / 3.0 - A.vh + 24); }
      }
    } else { A.wheel_acc = 0; A.scy = ny; }
  }
  A.base_dirty = A.view_dirty = TRUE;
  request_redraw();
  return 1;
}

static int on_key(int key, int scancode, int action, int mods, void *ud)
{
  (void)scancode; (void)ud;
  if (key == LUNA_KEY_LEFT_CONTROL || key == 345) A.ctrl = action != LUNA_RELEASE;
  if (action == LUNA_RELEASE) return 0;
  gboolean ctrl = (mods & LUNA_MOD_CONTROL) != 0, shift = (mods & LUNA_MOD_SHIFT) != 0;
  int focus = luna_focused_element();
  if (A.dlg != DLG_NONE) {
    if (key == LUNA_KEY_ESCAPE) { dlg_hide(); return 1; }
    if ((key == LUNA_KEY_ENTER || key == LUNA_KEY_KP_ENTER) && focus != A.e_dlgtext) { dlg_ok(); return 1; }
    if ((key == LUNA_KEY_ENTER || key == LUNA_KEY_KP_ENTER) && focus == A.e_dlgtext && ctrl) { dlg_ok(); return 1; }
    return 0;
  }
  if (focus == A.e_find && (key == LUNA_KEY_ENTER || key == LUNA_KEY_KP_ENTER)) { find_step(shift ? -1 : 1); return 1; }
  if (focus == A.e_pageno && (key == LUNA_KEY_ENTER || key == LUNA_KEY_KP_ENTER)) {
    const char *v = luna_get_value(A.e_pageno);
    goto_page(atoi(v ? v : "1") - 1);
    luna_focus_element(-1);
    return 1;
  }
  if (text_focus()) {
    if (key == LUNA_KEY_ESCAPE) { luna_focus_element(-1); return 1; }
    return 0;
  }
  if (ctrl) {
    switch (key) {
    case 'O': open_dialog(); return 1;
    case 'S': if (shift) { if (A.pdf) dlg_show(DLG_SAVEAS, "名前を付けて保存", "保存先のパスを入力してください", A.path, FALSE); } else do_save(); return 1;
    case 'F': luna_focus_element(A.e_find); return 1;
    case 'G': luna_focus_element(A.e_pageno); return 1;
    case 'C': lp_copy(NULL); return 1;
    case 'Z': undo_last(); return 1;
    case 'Q': quit_request(); return 1;
    case 'A': if (A.cur_n) { A.sel_a = 0; A.sel_b = A.cur_n - 1; A.view_dirty = TRUE; request_redraw(); } return 1;
    case '=': case LUNA_KEY_KP_ADD: zoom_by(1, A.sx0 + A.vw / 2, A.sy0 + A.vh / 2); return 1;
    case '-': case LUNA_KEY_KP_SUBTRACT: zoom_by(-1, A.sx0 + A.vw / 2, A.sy0 + A.vh / 2); return 1;
    case '0': lp_fitw(NULL); return 1;
    }
    return 0;
  }
  switch (key) {
  case LUNA_KEY_PAGE_DOWN: case LUNA_KEY_RIGHT: goto_page(A.page + 1); return 1;
  case LUNA_KEY_PAGE_UP: case LUNA_KEY_LEFT: goto_page(A.page - 1); return 1;
  case LUNA_KEY_SPACE: goto_page(A.page + (shift ? -1 : 1)); return 1;
  case LUNA_KEY_HOME: goto_page(0); return 1;
  case LUNA_KEY_END: goto_page(A.npages - 1); return 1;
  case LUNA_KEY_DOWN: A.scy += 50; A.view_dirty = A.base_dirty = TRUE; request_redraw(); return 1;
  case LUNA_KEY_UP: A.scy -= 50; A.view_dirty = A.base_dirty = TRUE; request_redraw(); return 1;
  case LUNA_KEY_F3: find_step(shift ? -1 : 1); return 1;
  case LUNA_KEY_DELETE: case LUNA_KEY_BACKSPACE: lp_delannot(NULL); return 1;
  case LUNA_KEY_ESCAPE:
    A.sel_annot = -1; clear_selection(); A.dragging = FALSE;
    A.view_dirty = TRUE; request_redraw();
    return 1;
  case '=': case '+': case LUNA_KEY_KP_ADD: zoom_by(1, A.sx0 + A.vw / 2, A.sy0 + A.vh / 2); return 1;
  case '-': case LUNA_KEY_KP_SUBTRACT: zoom_by(-1, A.sx0 + A.vw / 2, A.sy0 + A.vh / 2); return 1;
  case '0': lp_fitw(NULL); return 1;
  case '9': lp_fitp(NULL); return 1;
  case 'H': set_tool(T_HAND); return 1;
  case 'S': set_tool(T_SEL); return 1;
  case 'X': set_tool(T_TEXT); return 1;
  case 'R': set_tool(T_RECT); return 1;
  case 'E': set_tool(T_ELL); return 1;
  case 'L': set_tool(T_LINE); return 1;
  case 'A': set_tool(T_ARROW); return 1;
  case 'P': set_tool(T_PEN); return 1;
  case 'M': set_tool(T_HL); return 1;
  case 'U': set_tool(T_UL); return 1;
  case 'K': set_tool(T_ST); return 1;
  }
  return 0;
}

static void on_drop(int count, const char **paths, void *ud)
{
  (void)ud;
  for (int i = 0; i < count; i++) {
    gchar *c = g_content_type_guess(paths[i], NULL, 0, NULL);
    gboolean pdf = c && strstr(c, "pdf");
    g_free(c);
    if (pdf || g_str_has_suffix(paths[i], ".pdf") || g_str_has_suffix(paths[i], ".PDF")) { open_file(paths[i]); return; }
  }
  msg("PDF ファイルをドロップしてください");
}

static void on_frame(double dt, void *ud)
{
  (void)dt; (void)ud;
  if (A.quit) { luna_app_quit(); return; }
  float x, y, w, h;
  if (luna_element_bounds(A.e_stage, &x, &y, &w, &h) && w > 0 && h > 0) {
    if (fabs(w - A.vw) > 0.5 || fabs(h - A.vh) > 0.5 || fabs(x - A.sx0) > 0.5 || fabs(y - A.sy0) > 0.5) {
      A.vw = w; A.vh = h; A.sx0 = x; A.sy0 = y;
      A.base_dirty = A.view_dirty = TRUE;
    }
  }
  float dpr = luna_platform_scale();
  if (dpr > 0 && fabs(dpr - A.dpr) > 0.01) { A.dpr = dpr; A.base_dirty = A.view_dirty = TRUE; thumbs_invalidate(); }
  if (A.view_dirty && A.vw > 0) render_view();
  else thumb_tick();
}

static const char *html =
  "<body>"
  "<div id=\"app\">"
  "  <div id=\"bar1\">"
  "    <button onclick=\"lp_open\">開く</button><button id=\"save\" onclick=\"lp_save\">保存</button><button onclick=\"lp_saveas\">別名保存</button>"
  "    <span class=\"sep\"></span>"
  "    <button onclick=\"lp_prev\">◀</button><input id=\"pageno\" type=\"text\" value=\"1\" /><span id=\"pagecnt\">/ 0</span><button onclick=\"lp_next\">▶</button>"
  "    <span class=\"sep\"></span>"
  "    <button onclick=\"lp_zout\">－</button><span id=\"zoom\">100%</span><button onclick=\"lp_zin\">＋</button>"
  "    <button onclick=\"lp_fitw\">幅に合わせる</button><button onclick=\"lp_fitp\">全体</button>"
  "    <span class=\"sep\"></span>"
  "    <button onclick=\"lp_rotl\">⟲</button><button onclick=\"lp_rotr\">⟳</button>"
  "    <span class=\"sp\"></span>"
  "    <input id=\"find\" type=\"text\" placeholder=\"検索 (Ctrl+F)\" /><button onclick=\"lp_findprev\">↑</button><button onclick=\"lp_findnext\">↓</button><span id=\"findinfo\"></span>"
  "  </div>"
  "  <div id=\"bar2\">"
  "    <button id=\"t_hand\" class=\"tool on\" onclick=\"lp_tool\">✋ 移動</button><button id=\"t_sel\" class=\"tool\" onclick=\"lp_tool\">Ａ 文字選択</button>"
  "    <button id=\"t_text\" class=\"tool\" onclick=\"lp_tool\">Ｔ テキスト</button><button id=\"t_rect\" class=\"tool\" onclick=\"lp_tool\">□ 四角</button>"
  "    <button id=\"t_ell\" class=\"tool\" onclick=\"lp_tool\">○ 楕円</button><button id=\"t_line\" class=\"tool\" onclick=\"lp_tool\">／ 直線</button>"
  "    <button id=\"t_arrow\" class=\"tool\" onclick=\"lp_tool\">➚ 矢印</button><button id=\"t_pen\" class=\"tool\" onclick=\"lp_tool\">✎ ペン</button>"
  "    <button id=\"t_hl\" class=\"tool\" onclick=\"lp_tool\">▮ 蛍光ペン</button><button id=\"t_ul\" class=\"tool\" onclick=\"lp_tool\">Ｕ 下線</button>"
  "    <button id=\"t_st\" class=\"tool\" onclick=\"lp_tool\">Ｓ 取消線</button>"
  "    <span class=\"sep\"></span>"
  "    <button id=\"c0\" class=\"sw on\" style=\"background:#e61a1a;\" onclick=\"lp_color\"></button><button id=\"c1\" class=\"sw\" style=\"background:#f78c0d;\" onclick=\"lp_color\"></button>"
  "    <button id=\"c2\" class=\"sw\" style=\"background:#ffe600;\" onclick=\"lp_color\"></button><button id=\"c3\" class=\"sw\" style=\"background:#1ab340;\" onclick=\"lp_color\"></button>"
  "    <button id=\"c4\" class=\"sw\" style=\"background:#1ac0e6;\" onclick=\"lp_color\"></button><button id=\"c5\" class=\"sw\" style=\"background:#265ae6;\" onclick=\"lp_color\"></button>"
  "    <button id=\"c6\" class=\"sw\" style=\"background:#ff73bf;\" onclick=\"lp_color\"></button><button id=\"c7\" class=\"sw\" style=\"background:#141414;\" onclick=\"lp_color\"></button>"
  "    <button id=\"widthb\" onclick=\"lp_width\">線 2</button><button id=\"fontb\" onclick=\"lp_font\">文字 14</button>"
  "    <span class=\"sp\"></span>"
  "    <button onclick=\"lp_delannot\">注釈を削除</button>"
  "    <span class=\"sep\"></span>"
  "    <button onclick=\"lp_addpage\">＋白紙</button><button onclick=\"lp_pageup\">ページ↑</button><button onclick=\"lp_pagedown\">ページ↓</button><button onclick=\"lp_delpage\">ページ削除</button>"
  "  </div>"
  "  <div id=\"main\">"
  "    <div id=\"side\"><div id=\"thumbs\"></div></div>"
  "    <div id=\"stage\"><div id=\"view\"></div></div>"
  "  </div>"
  "  <div id=\"statusbar\"><span id=\"msg\">PDF を開いてください（ウィンドウにドロップ / Ctrl+O）</span><span id=\"info\"></span></div>"
  "  <div id=\"dlg\" class=\"hidden\"><div id=\"card\">"
  "    <div id=\"dlgtitle\">Open</div><div id=\"dlgmsg\"></div>"
  "    <input id=\"dlginput\" type=\"text\" /><textarea id=\"dlgtext\" class=\"hidden\"></textarea>"
  "    <div id=\"dlgbtn\"><button onclick=\"lp_dlg_cancel\">キャンセル</button><button class=\"ok\" onclick=\"lp_dlg_ok\">OK</button></div>"
  "  </div></div>"
  "</div>"
  "</body>";

static const char *css =
  "body{margin:0;width:100%;height:100%;background:#1e222a;color:#d8dde8;}"
  "#app{display:flex;flex-direction:column;width:100%;height:100%;}"
  "#bar1,#bar2{display:flex;align-items:center;flex-wrap:wrap;padding:4px 8px;background:linear-gradient(180deg,#2b3a4f,#1f2b3b);border-bottom:1px solid #3d4f69;}"
  "#bar2{background:#1c2530;}"
  "button{min-width:30px;height:26px;padding:0 9px;margin:1px 3px 1px 0;border-radius:5px;border:1px solid #475a76;"
  "background:linear-gradient(180deg,#3d506b,#26354a);color:#e8eef8;cursor:pointer;font-size:13px;}"
  "button:hover{background:linear-gradient(180deg,#4d6585,#2f4361);}"
  "button.on{border:1px solid #6fb0f0;background:linear-gradient(180deg,#2f5f94,#1c3d63);}"
  "button.hot{border:1px solid #f0b46f;}"
  "button.sw{min-width:20px;width:20px;height:20px;padding:0;border-radius:10px;border:2px solid #2b3a4f;}"
  "button.sw.on{border:2px solid #ffffff;}"
  "input{height:24px;padding:0 7px;border:1px solid #475a76;border-radius:5px;background:#0f151d;color:#e8eef8;font-size:13px;caret-color:#6fb0f0;}"
  "input:focus,textarea:focus{border-color:#6fb0f0;}"
  "#pageno{width:46px;text-align:right;margin-right:4px;}"
  "#pagecnt{margin-right:6px;font-size:13px;color:#9fb0cb;}"
  "#zoom{min-width:48px;text-align:center;font-size:13px;color:#cfe3ff;margin:0 4px;}"
  "#find{width:170px;margin-right:3px;}"
  "#findinfo{font-size:12px;color:#9fb0cb;margin-left:4px;min-width:54px;}"
  ".sep{width:1px;height:20px;background:#3d4f69;margin:0 8px;}"
  ".sp{flex:1;}"
  "#main{flex:1;display:flex;min-height:0;}"
  "#side{width:124px;background:#171d26;border-right:1px solid #2a384a;overflow:auto;}"
  "#thumbs{padding:6px 0;}"
  ".th{margin:4px 6px;padding:4px;border-radius:5px;cursor:pointer;display:flex;flex-direction:column;align-items:center;border:1px solid transparent;}"
  ".th:hover{background:#22314a;}"
  ".th.cur{background:#2b5a8f;border:1px solid #6fb0f0;}"
  ".ti{background-size:100% 100%;background-color:#fff;}"
  ".tn{font-size:11px;color:#9fb0cb;margin-top:2px;}"
  "#stage{position:relative;flex:1;min-width:0;overflow:hidden;background:#3b3f46;}"
  "#view{position:absolute;left:0;top:0;width:0;height:0;background-size:100% 100%;}"
  "#statusbar{display:flex;background:#10171f;border-top:1px solid #2a384a;padding:3px 10px;font-size:12px;color:#8fa2bd;}"
  "#msg{flex:1;}"
  "#dlg{position:absolute;left:0;top:0;width:100%;height:100%;background:rgba(0,0,0,0.5);display:flex;align-items:center;justify-content:center;}"
  "#card{width:520px;padding:16px;background:#1b2636;border:1px solid #4a5f80;border-radius:8px;}"
  "#dlgtitle{font-size:15px;font-weight:bold;color:#cfe3ff;margin-bottom:6px;}"
  "#dlgmsg{font-size:12px;color:#9fb0cb;margin-bottom:10px;}"
  "#dlginput{width:100%;height:32px;}"
  "#dlgtext{width:100%;height:120px;padding:6px 8px;border:1px solid #475a76;border-radius:5px;background:#0f151d;color:#e8eef8;font-size:14px;}"
  "#dlgbtn{display:flex;justify-content:flex-end;margin-top:12px;}"
  "#dlgbtn button{height:30px;min-width:84px;}"
  "#dlgbtn button.ok{border:1px solid #6fb0f0;background:linear-gradient(180deg,#4a9be8,#2468b0);}"
  "#dlg.hidden{display:none;}"
  ".hidden{display:none;}";

static void on_init(void *ud)
{
  (void)ud;
  struct { const char *n; LunaEventHandler f; } hs[] = {
    {"lp_open", lp_open}, {"lp_save", lp_save}, {"lp_saveas", lp_saveas}, {"lp_prev", lp_prev}, {"lp_next", lp_next}, {"lp_zin", lp_zin},
    {"lp_zout", lp_zout}, {"lp_fitw", lp_fitw}, {"lp_fitp", lp_fitp}, {"lp_rotl", lp_rotl}, {"lp_rotr", lp_rotr},
    {"lp_findnext", lp_findnext}, {"lp_findprev", lp_findprev}, {"lp_width", lp_width}, {"lp_font", lp_font},
    {"lp_dlg_ok", lp_dlg_ok}, {"lp_dlg_cancel", lp_dlg_cancel}, {"lp_addpage", lp_addpage}, {"lp_delpage", lp_delpage},
    {"lp_pageup", lp_pageup}, {"lp_pagedown", lp_pagedown}, {"lp_delannot", lp_delannot}, {"lp_tool", lp_tool},
    {"lp_color", lp_color}, {"lp_thumb", lp_thumb}};
  for (size_t i = 0; i < sizeof hs / sizeof *hs; i++) luna_register_js_handler(hs[i].n, hs[i].f);
  A.e_stage = luna_get_element_by_id("stage");
  A.e_view = luna_get_element_by_id("view");
  A.e_pageno = luna_get_element_by_id("pageno");
  A.e_pagecnt = luna_get_element_by_id("pagecnt");
  A.e_zoom = luna_get_element_by_id("zoom");
  A.e_find = luna_get_element_by_id("find");
  A.e_findinfo = luna_get_element_by_id("findinfo");
  A.e_msg = luna_get_element_by_id("msg");
  A.e_info = luna_get_element_by_id("info");
  A.e_dlg = luna_get_element_by_id("dlg");
  A.e_dlgtitle = luna_get_element_by_id("dlgtitle");
  A.e_dlginput = luna_get_element_by_id("dlginput");
  A.e_dlgtext = luna_get_element_by_id("dlgtext");
  A.e_dlgmsg = luna_get_element_by_id("dlgmsg");
  A.e_thumbs = luna_get_element_by_id("thumbs");
  A.e_widthb = luna_get_element_by_id("widthb");
  A.e_fontb = luna_get_element_by_id("fontb");
  A.e_side = luna_get_element_by_id("side");
  A.e_save = luna_get_element_by_id("save");
  int *track[] = {&A.e_stage, &A.e_view, &A.e_pageno, &A.e_pagecnt, &A.e_zoom, &A.e_find, &A.e_findinfo, &A.e_msg, &A.e_info,
                  &A.e_dlg, &A.e_dlgtitle, &A.e_dlginput, &A.e_dlgtext, &A.e_dlgmsg, &A.e_thumbs, &A.e_widthb, &A.e_fontb,
                  &A.e_side, &A.e_save};
  for (size_t i = 0; i < sizeof track / sizeof *track; i++) luna_dom_track(track[i]);
  luna_platform_set_drop_handler(on_drop, NULL);
  A.dpr = luna_platform_scale() > 0 ? luna_platform_scale() : 1;
  set_color(0);
  update_labels();
  update_title();
  if (A.path[0]) {
    char *p = g_strdup(A.path);
    A.path[0] = 0;
    open_file(p);
    g_free(p);
  }
}

static void on_shutdown(void *ud)
{
  (void)ud;
  close_doc();
  if (A.base) cairo_surface_destroy(A.base);
  if (A.view) cairo_surface_destroy(A.view);
  g_free(A.flip);
  g_free(A.th_done);
}

int main(int argc, char **argv)
{
  A.zoom = 1.0;
  A.fit = 1;
  A.tool = T_HAND;
  A.width_i = 1;
  A.font_i = 2;
  A.sel_annot = -1;
  A.sel_a = A.sel_b = A.sel_anchor = -1;
  A.hits = g_array_new(FALSE, FALSE, sizeof(Hit));
  A.undo = g_array_new(FALSE, FALSE, sizeof(Undo));
  A.pen = g_array_new(FALSE, FALSE, sizeof(double));
  A.dpr = 1;
  A.cache_page = -1;
  if (argc > 1) {
    if (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")) {
      printf("usage: lpdf [file.pdf]\n");
      return 0;
    }
    g_strlcpy(A.path, argv[1], sizeof A.path);
  }
  LunaAppConfig cfg = {0};
  cfg.title = "lpdf";
  cfg.width = 1180;
  cfg.height = 800;
  cfg.resizable = 1;
  cfg.vsync = 1;
  cfg.frame_interval = 1.0 / 120;
  cfg.html = html;
  cfg.css = css;
  cfg.on_init = on_init;
  cfg.on_frame = on_frame;
  cfg.on_shutdown = on_shutdown;
  cfg.on_mouse_button = on_mouse_button;
  cfg.on_mouse_move = on_mouse_move;
  cfg.on_scroll = on_scroll;
  cfg.on_key = on_key;
  return luna_app_run(&cfg);
}
