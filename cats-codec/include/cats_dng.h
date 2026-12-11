/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * DNG preview from rectangular Bayer and 6x6 X-Trans CFA TIFF images.
 */
#ifndef CATS_DNG_H
#define CATS_DNG_H
#include "cats_tiff.h"
#include "cats_jpeg.h"

enum {
  CATS_DNG_PHOTO_CFA = 32803
};

typedef struct {
  const uint8_t *data;
  size_t size;
  unsigned big;
  int be;
  uint64_t root;
} cats_dng__file;

static cats_tiff_tag_v1746 cats_dng__tag(const cats_dng__file *f, uint64_t ifd, unsigned id)
{
  uint64_t count, next;
  if (!cats_tiff_dir_v1746(f->data, f->size, ifd, f->big, f->be, &count, &next)) {
    size_t cs = f->big ? 8 : 2, es = f->big ? 20 : 12;
    for (size_t i = 0; i < count; i++) {
      size_t at = (size_t)ifd + cs + i * es;
      const uint8_t *p = f->data + at;
      if (cats_tiff__r16(p, f->be) == id) {
        cats_tiff_tag_v1746 t;
        t.type = cats_tiff__r16(p + 2, f->be);
        t.count = f->big ? cats_tiff_r64_v1746(p + 4, f->be) : cats_tiff__r32(p + 4, f->be);
        t.value = f->big ? cats_tiff_r64_v1746(p + 12, f->be) : cats_tiff__r32(p + 8, f->be);
        t.where = at;
        return t;
      }
    }
  }
  return (cats_tiff_tag_v1746){0, 0, 0, 0};
}

static int cats_dng__integer(const cats_dng__file *f, cats_tiff_tag_v1746 t, unsigned i, uint32_t *v)
{
  if (t.type != 1)
    return cats_tiff_array32_v1746(f->data, f->size, f->big, f->be, t, i, v);
  if (i >= t.count) return -1;
  uint64_t off = t.count <= (f->big ? 8u : 4u) ? t.where + (f->big ? 12u : 8u) : t.value;
  if (off > f->size || t.count > f->size - off) return -1;
  *v = f->data[(size_t)off + i];
  return 0;
}

static int cats_dng__number(const cats_dng__file *f, cats_tiff_tag_v1746 t, unsigned i, double *v)
{
  uint32_t u;
  if (t.type != 5 && t.type != 10) {
    if (cats_dng__integer(f, t, i, &u)) return -1;
    *v = u;
    return 0;
  }
  uint64_t off = f->big && t.count == 1 ? t.where + 12 : t.value;
  if (i >= t.count || off > f->size || t.count > (f->size - off) / 8) return -1;
  const uint8_t *p = f->data + (size_t)off + (size_t)i * 8;
  uint32_t num = cats_tiff__r32(p, f->be), den = cats_tiff__r32(p + 4, f->be);
  if (!den) return -1;
  *v = t.type == 10 ? (double)(int32_t)num / (int32_t)den : (double)num / den;
  return 0;
}

static uint64_t cats_dng__raw_ifd(const cats_dng__file *f, uint64_t ifd, unsigned depth)
{
  uint32_t photo;
  if (!cats_dng__integer(f, cats_dng__tag(f, ifd, 262), 0, &photo) && photo == CATS_DNG_PHOTO_CFA)
    return ifd;
  if (depth >= 2) return 0;
  cats_tiff_tag_v1746 sub = cats_dng__tag(f, ifd, 330);
  if (sub.type == 13) sub.type = 4; /* TIFF IFD offset */
  for (unsigned i = 0; i < sub.count && i < 16; i++) {
    uint64_t offset, raw;
    if (!cats_tiff_array_v1746(f->data, f->size, f->big, f->be, sub, i, &offset) &&
        offset != ifd && (raw = cats_dng__raw_ifd(f, offset, depth + 1)))
      return raw;
  }
  return 0;
}

static inline int cats_dng_detect(const uint8_t *src, size_t n)
{
  cats_dng__file f = {src, n, 0, 0, 0};
  return !cats_tiff_header_v1746(src, n, &f.big, &f.be, &f.root) &&
         cats_dng__tag(&f, f.root, 50706).count == 4;
}

static int cats_dng__jpeg_block(const uint8_t *data, size_t n, uint16_t *samples,
                                size_t count, unsigned precision)
{
  cats_jpeg_lossless_info info;
  if (cats_native_ljpeg_parse(data, n, &info) || info.precision != precision ||
      (uint64_t)info.width * info.height * info.components != count)
    return -1;
  return cats_jpeg_lossless_decode(data, n, samples, count, &info);
}

typedef struct {
  unsigned width, height;
  uint8_t color[36];
  unsigned channel[3];
} cats_dng__cfa;

static int cats_dng__read_cfa(const cats_dng__file *f, uint64_t raw, cats_dng__cfa *cfa)
{
  uint32_t cw, ch, layout, plane[3] = {0, 1, 2};
  unsigned histogram[3] = {0};
  cats_tiff_tag_v1746 repeat = cats_dng__tag(f, raw, 33421);
  cats_tiff_tag_v1746 pattern = cats_dng__tag(f, raw, 33422);
  cats_tiff_tag_v1746 colors = cats_dng__tag(f, raw, 50710);
  cats_tiff_tag_v1746 layout_tag = cats_dng__tag(f, raw, 50711);
  if (layout_tag.count && (cats_dng__integer(f, layout_tag, 0, &layout) || layout != 1))
    return CATS_ERR_UNSUPPORTED;
  if (repeat.count != 2 || cats_dng__integer(f, repeat, 0, &ch) ||
      cats_dng__integer(f, repeat, 1, &cw) || cw != ch || (ch != 2 && ch != 6) ||
      pattern.count != cw * ch || (colors.count && colors.count != 3))
    return CATS_ERR_UNSUPPORTED;
  for (unsigned i = 0; colors.count && i < 3; i++)
    if (cats_dng__integer(f, colors, i, &plane[i]) || plane[i] > 2) return CATS_ERR_UNSUPPORTED;
  for (unsigned i = 0; i < cw * ch; i++) {
    uint32_t index;
    if (cats_dng__integer(f, pattern, i, &index) || index > 2) return CATS_ERR_FORMAT;
    cfa->color[i] = (uint8_t)plane[index];
    histogram[plane[index]]++;
  }
  if (cw == 2) {
    if (histogram[0] != 1 || histogram[1] != 2 || histogram[2] != 1 ||
        (cfa->color[0] == 1) != (cfa->color[3] == 1)) return CATS_ERR_UNSUPPORTED;
  } else if (histogram[0] != 8 || histogram[1] != 20 || histogram[2] != 8) {
    return CATS_ERR_UNSUPPORTED;
  }
  cfa->width = cw;
  cfa->height = ch;
  for (unsigned i = 0; i < 3; i++) cfa->channel[i] = plane[i];
  return CATS_OK;
}

typedef struct {
  unsigned width, height, linear_count;
  double *black, *column, *row, scale;
  uint16_t *linear;
} cats_dng__levels;

static int cats_dng__read_deltas(const cats_dng__file *f, uint64_t raw, unsigned tag, unsigned count,
                                 double **out, double *max, unsigned period)
{
  cats_tiff_tag_v1746 delta = cats_dng__tag(f, raw, tag);
  if (!delta.count) return CATS_OK;
  if (delta.type != 10 || delta.count != count || count > f->size / 8) return CATS_ERR_FORMAT;
  *out = (double *)malloc((size_t)count * sizeof(double));
  if (!*out) return CATS_ERR_NOMEM;
  for (unsigned i = 0; i < count; i++) {
    double value;
    if (cats_dng__number(f, delta, i, &value)) return CATS_ERR_FORMAT;
    (*out)[i] = value;
    if (i < period || value > max[i % period]) max[i % period] = value;
  }
  return CATS_OK;
}

static int cats_dng__read_levels(const cats_dng__file *f, uint64_t raw, unsigned w, unsigned h,
                                unsigned bits, cats_dng__levels *levels)
{
  cats_tiff_tag_v1746 black = cats_dng__tag(f, raw, 50714);
  cats_tiff_tag_v1746 repeat = cats_dng__tag(f, raw, 50713);
  cats_tiff_tag_v1746 white = cats_dng__tag(f, raw, 50717);
  cats_tiff_tag_v1746 linear = cats_dng__tag(f, raw, 50712);
  /* Older Bayer previews accepted four BlackLevel entries without RepeatDim. */
  uint32_t bw = black.count == 4 ? 2 : 1, bh = bw;
  if (repeat.count && (repeat.count != 2 || cats_dng__integer(f, repeat, 0, &bh) ||
                       cats_dng__integer(f, repeat, 1, &bw))) return CATS_ERR_FORMAT;
  if (!bw || !bh || bw > 65535 || bh > 65535) return CATS_ERR_FORMAT;
  if (!black.count) bw = bh = 1;
  uint64_t count = (uint64_t)bw * bh;
  if (black.count && (black.count != count || count > f->size / 2 ||
                      count > SIZE_MAX / sizeof(double))) return CATS_ERR_FORMAT;
  levels->width = bw;
  levels->height = bh;
  if (black.count) {
    levels->black = (double *)malloc((size_t)count * sizeof(double));
    if (!levels->black) return CATS_ERR_NOMEM;
    for (size_t i = 0; i < count; i++)
      if (cats_dng__number(f, black, (unsigned)i, &levels->black[i])) return CATS_ERR_FORMAT;
  }
  if (linear.count) {
    if (linear.type != 3 || linear.count > 65536 || linear.count > f->size / 2)
      return CATS_ERR_FORMAT;
    levels->linear_count = (unsigned)linear.count;
    levels->linear = (uint16_t *)malloc((size_t)linear.count * sizeof(uint16_t));
    if (!levels->linear) return CATS_ERR_NOMEM;
    for (unsigned i = 0; i < levels->linear_count; i++) {
      uint32_t value;
      if (cats_dng__integer(f, linear, i, &value)) return CATS_ERR_FORMAT;
      levels->linear[i] = (uint16_t)value;
    }
  }

  double white_level = (1u << bits) - 1, peak = -INFINITY;
  if (white.count && (white.count != 1 || cats_dng__number(f, white, 0, &white_level)))
    return CATS_ERR_FORMAT;
  unsigned nx = bw < w ? bw : w, ny = bh < h ? bh : h;
  double *max = (double *)calloc((size_t)nx + ny, sizeof(double));
  if (!max) return CATS_ERR_NOMEM;
  int ret = cats_dng__read_deltas(f, raw, 50715, w, &levels->column, max, nx);
  if (!ret) ret = cats_dng__read_deltas(f, raw, 50716, h, &levels->row, max + nx, ny);
  if (!ret) {
    for (unsigned y = 0; y < ny; y++)
      for (unsigned x = 0; x < nx; x++) {
        double base = levels->black ? levels->black[(size_t)y * bw + x] : 0;
        peak = fmax(peak, base + max[x] + max[nx + y]);
      }
    if (!(white_level > peak)) ret = CATS_ERR_FORMAT;
    else levels->scale = 1.0 / (white_level - peak);
  }
  free(max);
  return ret;
}

static double cats_dng__sample(const uint8_t *samples, unsigned stride, unsigned step,
                               const cats_dng__levels *m, unsigned x, unsigned y)
{
  const uint8_t *p = samples + ((size_t)y * stride + x) * step;
  unsigned v = cats_tiff_sample_v1744(p, step, 0);
  if (m->linear_count) v = m->linear[v < m->linear_count ? v : m->linear_count - 1];
  double black = m->black ? m->black[(size_t)(y % m->height) * m->width + x % m->width] : 0;
  if (m->column) black += m->column[x];
  if (m->row) black += m->row[y];
  return fmin(1.0, fmax(0.0, (v - black) * m->scale));
}

static int cats_dng__default_crop(const cats_dng__file *f, uint64_t raw,
                                unsigned w, unsigned h, unsigned crop[4])
{
  cats_tiff_tag_v1746 origin = cats_dng__tag(f, raw, 50719);
  cats_tiff_tag_v1746 size = cats_dng__tag(f, raw, 50720);
  if ((origin.count && origin.count != 2) || (size.count && size.count != 2)) return CATS_ERR_FORMAT;
  unsigned dims[2] = {w, h};
  for (unsigned i = 0; i < 2; i++) {
    double start = 0, extent;
    if (origin.count && cats_dng__number(f, origin, i, &start)) return CATS_ERR_FORMAT;
    extent = dims[i] - start;
    if (size.count && cats_dng__number(f, size, i, &extent)) return CATS_ERR_FORMAT;
    if (start < 0 || extent <= 0 || start + extent > dims[i]) return CATS_ERR_FORMAT;
    unsigned left = (unsigned)(start + 0.5), right = (unsigned)(start + extent + 0.5);
    if (left >= right) return CATS_ERR_FORMAT;
    crop[i] = left;
    crop[i + 2] = right - left;
  }
  return CATS_OK;
}

static void cats_dng__demosaic(const uint8_t *samples, unsigned stride, unsigned step,
                              const cats_dng__levels *levels, const cats_dng__cfa *cfa,
                              unsigned w, unsigned h, unsigned x, unsigned y, double rgb[3])
{
  unsigned center = cfa->color[(y % cfa->height) * cfa->width + x % cfa->width];
  double sum[3] = {0}, weight[3] = {0};
  unsigned have = 1u << center;
  sum[center] = cats_dng__sample(samples, stride, step, levels, x, y);
  weight[center] = 1.0;
  /* Use the nearest populated ring per color, then weight by distance.
   * The 3x3 ring is bilinear for Bayer. X-Trans sometimes needs larger rings. */
  for (int radius = 1; radius < (int)cfa->width && have != 7; radius++) {
    unsigned found = have;
    for (int dy = -radius; dy <= radius; dy++) {
      unsigned ny = y + dy;
      if (ny >= h) continue;
      for (int dx = -radius; dx <= radius; dx++) {
        if (abs(dx) != radius && abs(dy) != radius) continue;
        unsigned nx = x + dx;
        if (nx >= w) continue;
        unsigned color = cfa->color[(ny % cfa->height) * cfa->width + nx % cfa->width];
        if (have & (1u << color)) continue;
        double factor = 1.0 / (dx * dx + dy * dy);
        sum[color] += cats_dng__sample(samples, stride, step, levels, nx, ny) * factor;
        weight[color] += factor;
        found |= 1u << color;
      }
    }
    have = found;
  }
  for (unsigned c = 0; c < 3; c++) rgb[c] = weight[c] ? sum[c] / weight[c] : 0;
}

typedef struct {
  double v[3][3];
} cats_dng__matrix;

static const cats_dng__matrix cats_dng__identity = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
static const double cats_dng__d50[3] = {0.3457 / 0.3585, 1, (1 - 0.3457 - 0.3585) / 0.3585};

static cats_dng__matrix cats_dng__mul(cats_dng__matrix a, cats_dng__matrix b)
{
  cats_dng__matrix r = {0};
  for (unsigned i = 0; i < 3; i++)
    for (unsigned j = 0; j < 3; j++)
      for (unsigned k = 0; k < 3; k++) r.v[i][j] += a.v[i][k] * b.v[k][j];
  return r;
}

static void cats_dng__mv(const cats_dng__matrix *m, const double in[3], double out[3])
{
  for (unsigned i = 0; i < 3; i++)
    out[i] = m->v[i][0] * in[0] + m->v[i][1] * in[1] + m->v[i][2] * in[2];
}

static int cats_dng__invert(cats_dng__matrix m, cats_dng__matrix *out)
{
  cats_dng__matrix c;
  double scale = 0, det = 0;
  for (unsigned i = 0; i < 3; i++) {
    unsigned j = (i + 1) % 3, k = (i + 2) % 3;
    for (unsigned n = 0; n < 3; n++) {
      unsigned p = (n + 1) % 3, q = (n + 2) % 3;
      c.v[n][i] = m.v[j][p] * m.v[k][q] - m.v[j][q] * m.v[k][p];
      scale = fmax(scale, fabs(m.v[i][n]));
    }
  }
  for (unsigned i = 0; i < 3; i++) det += m.v[0][i] * c.v[i][0];
  if (!isfinite(det) || fabs(det) <= 1e-12 * scale * scale * scale) return 0;
  for (unsigned i = 0; i < 3; i++)
    for (unsigned j = 0; j < 3; j++) out->v[i][j] = c.v[i][j] / det;
  return 1;
}

static int cats_dng__read_matrix(const cats_dng__file *f, unsigned tag, cats_dng__matrix *m)
{
  cats_tiff_tag_v1746 entry = cats_dng__tag(f, f->root, tag);
  if (entry.type != 10 || entry.count != 9) return 0;
  cats_dng__matrix value, inv;
  for (unsigned i = 0; i < 9; i++)
    if (cats_dng__number(f, entry, i, &value.v[i / 3][i % 3])) return 0;
  if (!cats_dng__invert(value, &inv)) return 0;
  *m = value;
  return 1;
}

static int cats_dng__matching_calibration(const cats_dng__file *f)
{
  cats_tiff_tag_v1746 sig[2] = {cats_dng__tag(f, f->root, 50931), cats_dng__tag(f, f->root, 50932)};
  const uint8_t *text[2] = {NULL, NULL};
  size_t length[2] = {0, 0};
  for (unsigned i = 0; i < 2; i++) {
    if (!sig[i].count) continue;
    uint64_t offset = sig[i].count <= (f->big ? 8u : 4u) ?
        sig[i].where + (f->big ? 12u : 8u) : sig[i].value;
    if ((sig[i].type != 1 && sig[i].type != 2) ||
        offset > f->size || sig[i].count > f->size - offset) return 0;
    text[i] = f->data + (size_t)offset;
    const uint8_t *end = (const uint8_t *)memchr(text[i], 0, (size_t)sig[i].count);
    length[i] = end ? (size_t)(end - text[i]) : (size_t)sig[i].count;
  }
  return length[0] == length[1] && (!length[0] || !memcmp(text[0], text[1], length[0]));
}

static double cats_dng__illuminant(const cats_dng__file *f, unsigned tag)
{
  static const unsigned temperature[] = {
    0, 5500, 4150, 2850, 5500, 0, 0, 0, 0, 5500, 6500, 7500, 6400,
    5050, 4150, 3525, 2925, 2850, 5500, 6500, 5500, 6500, 7500, 5000, 3200
  };
  uint32_t code;
  if (cats_dng__integer(f, cats_dng__tag(f, f->root, tag), 0, &code) ||
      code >= sizeof temperature / sizeof *temperature || !temperature[code]) return 0;
  return 1e6 / temperature[code];
}

/* Robertson's isotemperature lines in CIE 1960 UCS (doi:10.1364/JOSA.58.001528).
 * Return reciprocal megakelvin for interpolation of DNG calibration matrices. */
static double cats_dng__white_mired(const double xyz[3])
{
  static const double line[][4] = {
    {0, .18006, .26352, -.24341}, {10, .18066, .26589, -.25479},
    {20, .18133, .26846, -.26876}, {30, .18208, .27119, -.28539},
    {40, .18293, .27407, -.30470}, {50, .18388, .27709, -.32675},
    {60, .18494, .28021, -.35156}, {70, .18611, .28342, -.37915},
    {80, .18740, .28668, -.40955}, {90, .18880, .28997, -.44278},
    {100, .19032, .29326, -.47888}, {125, .19462, .30141, -.58204},
    {150, .19962, .30921, -.70471}, {175, .20525, .31647, -.84901},
    {200, .21142, .32312, -1.0182}, {225, .21807, .32909, -1.2168},
    {250, .22511, .33439, -1.4512}, {275, .23247, .33904, -1.7298},
    {300, .24010, .34308, -2.0637}, {325, .24792, .34655, -2.4681},
    {350, .25591, .34951, -2.9641}, {375, .26400, .35200, -3.5814},
    {400, .27218, .35407, -4.3633}, {425, .28039, .35577, -5.3762},
    {450, .28863, .35714, -6.7262}, {475, .29685, .35823, -8.5955},
    {500, .30505, .35907, -11.324}, {525, .31320, .35968, -15.628},
    {550, .32129, .36011, -23.325}, {575, .32931, .36038, -40.770},
    {600, .33724, .36051, -116.45}
  };
  double sum = xyz[0] + 15 * xyz[1] + 3 * xyz[2], previous = 0;
  if (!(xyz[0] > 0 && xyz[1] > 0 && xyz[2] > 0) || !isfinite(sum)) return NAN;
  double u = 4 * xyz[0] / sum, v = 6 * xyz[1] / sum;
  for (unsigned i = 0; i < sizeof line / sizeof *line; i++) {
    double slope = line[i][3];
    double distance = (v - line[i][2] - slope * (u - line[i][1])) / hypot(1, slope);
    if (distance <= 0) {
      if (!i) return 0;
      return line[i - 1][0] + (line[i][0] - line[i - 1][0]) * previous / (previous - distance);
    }
    previous = distance;
  }
  return 600;
}

static cats_dng__matrix cats_dng__mix(cats_dng__matrix a, cats_dng__matrix b, double weight)
{
  for (unsigned i = 0; i < 3; i++)
    for (unsigned j = 0; j < 3; j++) a.v[i][j] += weight * (b.v[i][j] - a.v[i][j]);
  return a;
}

static int cats_dng__xy_white(const cats_dng__file *f, double white[3])
{
  cats_tiff_tag_v1746 xy = cats_dng__tag(f, f->root, 50729);
  double x, y;
  if (xy.count != 2 || cats_dng__number(f, xy, 0, &x) || cats_dng__number(f, xy, 1, &y) ||
      !(x > 0 && y > 0 && x + y < 1)) return 0;
  white[0] = x / y;
  white[1] = 1;
  white[2] = (1 - x - y) / y;
  return 1;
}

static int cats_dng__adapt(const double from[3], const double to[3], cats_dng__matrix *out)
{
  static const cats_dng__matrix bradford = {
    {{.8951, .2664, -.1614}, {-.7502, 1.7135, .0367}, {.0389, -.0685, 1.0296}}
  };
  cats_dng__matrix inv, scaled = bradford;
  double a[3], b[3];
  if (!cats_dng__invert(bradford, &inv)) return 0;
  cats_dng__mv(&bradford, from, a);
  cats_dng__mv(&bradford, to, b);
  for (unsigned i = 0; i < 3; i++) {
    if (!(a[i] > 0)) return 0;
    for (unsigned j = 0; j < 3; j++) scaled.v[i][j] *= b[i] / a[i];
  }
  *out = cats_dng__mul(inv, scaled);
  return 1;
}

static void cats_dng__color_profile(const cats_dng__file *f, const double neutral[3], int have_neutral,
                                   const unsigned channel[3], cats_dng__matrix *out)
{
  /* D65 white and the XYZ D65 to linear sRGB matrix (IEC 61966-2-1 primaries). */
  static const double d65[3] = {0.3127 / 0.3290, 1, (1 - 0.3127 - 0.3290) / 0.3290};
  static const cats_dng__matrix xyz_to_rgb = {{{
      3.240969942, -1.537383178, -.498610760
    }, {-.969243636, 1.875967502, .041555057}, {.055630080, -.203976959, 1.056971514}}};
  cats_dng__matrix cm[2] = {cats_dng__identity, cats_dng__identity};
  cats_dng__matrix cc[2] = {cats_dng__identity, cats_dng__identity};
  cats_dng__matrix fm[2] = {cats_dng__identity, cats_dng__identity};
  cats_dng__matrix ab = cats_dng__identity, individual, inv, to_d50, adapt;
  int color[2], forward[2];
  double camera[3] = {neutral[0], neutral[1], neutral[2]}, white[3], weight = 0;
  double minimum = fmin(neutral[0], fmin(neutral[1], neutral[2]));
  for (unsigned c = 0; c < 3; c++) out->v[channel[c]][c] = minimum / neutral[c];
  int matching = cats_dng__matching_calibration(f);
  cats_tiff_tag_v1746 balance = cats_dng__tag(f, f->root, 50727);
  if (balance.count == 3) {
    for (unsigned i = 0; i < 3; i++) {
      double gain;
      if (cats_dng__number(f, balance, i, &gain) || !(gain > 0)) { ab = cats_dng__identity; break; }
      ab.v[i][i] = gain;
    }
  }
  for (unsigned i = 0; i < 2; i++) {
    color[i] = cats_dng__read_matrix(f, 50721 + i, &cm[i]);
    if (matching && !cats_dng__read_matrix(f, 50723 + i, &cc[i])) cc[i] = cats_dng__identity;
    forward[i] = cats_dng__read_matrix(f, 50964 + i, &fm[i]);
    if (forward[i]) {
      for (unsigned row = 0; row < 3; row++) {
        double sum = fm[i].v[row][0] + fm[i].v[row][1] + fm[i].v[row][2];
        if (!(sum > 0)) { forward[i] = 0; break; }
        for (unsigned col = 0; col < 3; col++) fm[i].v[row][col] *= cats_dng__d50[row] / sum;
      }
    }
  }
  if (!color[0] && !color[1] && !forward[0] && !forward[1]) return;
  if (!color[0] && (color[1] || !forward[0])) weight = 1;
  int from_xy = !have_neutral && cats_dng__xy_white(f, white);
  double first = cats_dng__illuminant(f, 50778), second = cats_dng__illuminant(f, 50779);
  if (color[0] && color[1] && first && second && first != second) {
    weight = 0.5;
    for (unsigned pass = 0; pass < 24; pass++) {
      if (!from_xy) {
        individual = cats_dng__mul(ab, cats_dng__mix(cc[0], cc[1], weight));
        if (!cats_dng__invert(cats_dng__mul(individual, cats_dng__mix(cm[0], cm[1], weight)), &inv)) return;
        cats_dng__mv(&inv, camera, white);
      }
      double mired = cats_dng__white_mired(white);
      if (!isfinite(mired)) return;
      double next = fmin(1.0, fmax(0.0, (mired - first) / (second - first)));
      if (from_xy || fabs(next - weight) < 1e-7) { weight = next; break; }
      weight = (weight + next) * 0.5;
    }
  }
  individual = cats_dng__mul(ab, cats_dng__mix(cc[0], cc[1], weight));
  cats_dng__matrix xyz_to_camera = cats_dng__mul(individual, cats_dng__mix(cm[0], cm[1], weight));
  if (from_xy && (color[0] || color[1])) cats_dng__mv(&xyz_to_camera, white, camera);
  double peak = fmax(camera[0], fmax(camera[1], camera[2]));
  for (unsigned c = 0; c < 3; c++) {
    if (!(camera[c] > 0) || !isfinite(peak)) return;
    camera[c] /= peak;
  }
  if (forward[0] || forward[1]) {
    cats_dng__matrix forward_matrix = forward[0] && forward[1] ? cats_dng__mix(fm[0], fm[1], weight)
                                                                : fm[!forward[0]];
    double reference[3];
    if (!cats_dng__invert(individual, &inv)) return;
    cats_dng__mv(&inv, camera, reference);
    for (unsigned i = 0; i < 3; i++) {
      if (!(reference[i] > 0)) return;
      for (unsigned j = 0; j < 3; j++) inv.v[i][j] /= reference[i];
    }
    to_d50 = cats_dng__mul(forward_matrix, inv);
  } else {
    if (!cats_dng__invert(xyz_to_camera, &inv)) return;
    cats_dng__mv(&inv, camera, white);
    if (!(white[0] > 0 && white[1] > 0 && white[2] > 0)) return;
    double luminance = white[1];
    for (unsigned i = 0; i < 3; i++) {
      white[i] /= luminance;
      for (unsigned j = 0; j < 3; j++) inv.v[i][j] /= luminance;
    }
    if (!cats_dng__adapt(white, cats_dng__d50, &adapt)) return;
    to_d50 = cats_dng__mul(adapt, inv);
  }
  if (!cats_dng__adapt(cats_dng__d50, d65, &adapt)) return;
  cats_dng__matrix rgb = cats_dng__mul(xyz_to_rgb, cats_dng__mul(adapt, to_d50));
  for (unsigned i = 0; i < 3; i++)
    for (unsigned j = 0; j < 3; j++)
      if (!isfinite(rgb.v[i][j])) return;
  *out = rgb;
}

static inline int cats_dng_image_decode(const uint8_t *src, size_t n, cats_image *out)
{
  cats_dng__file f = {src, n, 0, 0, 0};
  uint64_t raw;
  uint32_t version, orientation = 1, area[4];
  double neutral[3] = {1, 1, 1};
  uint8_t *samples;
  size_t bytes;
  cats_tiff_storage_info_v1745 info;
  cats_dng__cfa cfa;
  cats_dng__levels levels = {0};
  int ret;
  if (!src || !out) return CATS_ERR_ARG;
  memset(out, 0, sizeof *out);
  if (cats_tiff_header_v1746(src, n, &f.big, &f.be, &f.root) ||
      cats_dng__integer(&f, cats_dng__tag(&f, f.root, 50706), 0, &version))
    return CATS_ERR_FORMAT;
  if (version != 1 || !(raw = cats_dng__raw_ifd(&f, f.root, 0))) return CATS_ERR_UNSUPPORTED;
  ret = cats_dng__read_cfa(&f, raw, &cfa);
  if (ret) return ret;
  ret = cats_tiff__decode_ifd_photo(src, n, (size_t)raw, f.big, f.be, (size_t)1 << 27,
                                    CATS_DNG_PHOTO_CFA, cats_dng__jpeg_block, &samples, &bytes, &info);
  if (ret) return ret == -2 ? CATS_ERR_NOMEM : CATS_ERR_DECODE;
  unsigned stride = info.image.width, rows = info.image.height, bits = info.image.bits;
  unsigned step = bits == 8 && info.image.compression != 7 ? 1 : 2;
  area[0] = area[1] = 0; area[2] = rows; area[3] = stride;
  cats_tiff_tag_v1746 active = cats_dng__tag(&f, raw, 50829);
  cats_tiff_tag_v1746 balance = cats_dng__tag(&f, f.root, 50728);
  ret = CATS_ERR_FORMAT;
  if (active.count) {
    if (active.count != 4) goto done;
    for (unsigned i = 0; i < 4; i++)
      if (cats_dng__integer(&f, active, i, &area[i])) goto done;
  }
  if (area[2] > rows || area[3] > stride || area[0] >= area[2] || area[1] >= area[3]) goto done;
  if (balance.count)
    for (unsigned i = 0; i < 3; i++)
      if (cats_dng__number(&f, balance, i, &neutral[i]) || neutral[i] <= 0) goto done;
  cats_dng__matrix color = {0};
  cats_dng__color_profile(&f, neutral, balance.count != 0, cfa.channel, &color);
  cats_dng__integer(&f, cats_dng__tag(&f, f.root, 274), 0, &orientation);
  unsigned active_w = area[3] - area[1], active_h = area[2] - area[0], crop[4];
  unsigned available = 0;
  for (unsigned y = 0; y < active_h && y < cfa.height; y++)
    for (unsigned x = 0; x < active_w && x < cfa.width; x++)
      available |= 1u << cfa.color[y * cfa.width + x];
  if (available != 7) goto done;
  ret = cats_dng__default_crop(&f, raw, active_w, active_h, crop);
  if (ret) goto done;
  ret = cats_dng__read_levels(&f, raw, active_w, active_h, bits, &levels);
  if (ret) goto done;
  unsigned width = crop[2], height = crop[3];
  ret = cats__image_alloc(out, orientation >= 5 && orientation <= 8 ? height : width,
                        orientation >= 5 && orientation <= 8 ? width : height);
  if (ret) goto done;

  const uint8_t *mosaic = samples + ((size_t)area[0] * stride + area[1]) * step;
  for (unsigned y = 0; y < height; y++) {
    for (unsigned x = 0; x < width; x++) {
      double linear_rgb[3], ordered[3], rgb[3];
      cats_dng__demosaic(mosaic, stride, step, &levels, &cfa, active_w, active_h,
                        x + crop[0], y + crop[1], linear_rgb);
      for (unsigned c = 0; c < 3; c++) ordered[c] = linear_rgb[cfa.channel[c]];
      cats_dng__mv(&color, ordered, rgb);
      unsigned xx = x, yy = y;
      switch (orientation) {
        case 2: xx = width - 1 - x; break;
        case 3: xx = width - 1 - x; yy = height - 1 - y; break;
        case 4: yy = height - 1 - y; break;
        case 5: xx = y; yy = x; break;
        case 6: xx = height - 1 - y; yy = x; break;
        case 7: xx = height - 1 - y; yy = width - 1 - x; break;
        case 8: xx = y; yy = width - 1 - x; break;
      }
      uint8_t *rgba = out->rgba + ((size_t)yy * out->width + xx) * 4;
      for (unsigned c = 0; c < 3; c++) {
        double v = fmin(1.0, fmax(0.0, rgb[c]));
        double s = v <= 0.0031308 ? 12.92 * v : 1.055 * pow(v, 1.0 / 2.4) - 0.055;
        rgba[c] = (uint8_t)(s * 255 + 0.5);
      }
      rgba[3] = 255;
    }
  }
done:
  free(levels.linear);
  free(levels.row);
  free(levels.column);
  free(levels.black);
  free(samples);
  return ret;
}

static inline int cats_dng_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n)
{
  (void)in; (void)opt; (void)out; (void)out_n;
  return CATS_ERR_UNSUPPORTED;
}
#endif /* CATS_DNG_H */
