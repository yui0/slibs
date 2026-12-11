/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * libwebp ABI test: lossy/lossless decode against libwebp 1.6 references, the
 * encoder, demux/AnimDecoder against libwebp output, mux and the anim encoder.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "webp/decode.h"
#include "webp/encode.h"
#include "webp/demux.h"
#include "webp/mux.h"
#include "webp/sharpyuv/sharpyuv_csp.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static uint8_t *load(const char *name, size_t *n)
{
  char path[256];
  FILE *f;
  uint8_t *b;
  snprintf(path, sizeof path, "../tests/fixtures/%s", name);
  f = fopen(path, "rb");
  if (!f) { printf("cannot open %s\n", path); failures++; *n = 0; return NULL; }
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  b = (uint8_t *)malloc(*n + 1);
  if (fread(b, 1, *n, f) != *n) *n = 0;
  fclose(f);
  return b;
}

static void lossy_reference(const char *webp, const char *rgba, int w, int h)
{
  size_t n, rn;
  uint8_t *d = load(webp, &n), *ref = load(rgba, &rn), *o;
  int ow = 0, oh = 0;
  WebPBitstreamFeatures f;
  CHECK(d && ref && rn == (size_t)w * h * 4);
  CHECK(WebPGetInfo(d, n, &ow, &oh) && ow == w && oh == h);
  CHECK(WebPGetFeatures(d, n, &f) == VP8_STATUS_OK && f.format == 1);
  o = WebPDecodeRGBA(d, n, &ow, &oh);
  CHECK(o && ow == w && oh == h && !memcmp(o, ref, rn));   /* bit exact with libwebp */
  WebPFree(o);
  free(d); free(ref);
}

static void encoder_roundtrip(void)
{
  enum { W = 50, H = 38 };
  uint8_t px[W * H * 4], *out = NULL, *dec;
  size_t n;
  int i, j, w, h;
  for (j = 0; j < H; j++) for (i = 0; i < W; i++) {
    uint8_t *p = px + (j * W + i) * 4;
    p[0] = (uint8_t)(i * 5); p[1] = (uint8_t)(j * 6); p[2] = (uint8_t)((i + j) * 3); p[3] = (uint8_t)(i % 4 ? 255 : 90);
  }
  n = WebPEncodeLosslessRGBA(px, W, H, W * 4, &out);
  CHECK(n > 0);
  dec = WebPDecodeRGBA(out, n, &w, &h);
  CHECK(dec && w == W && h == H && !memcmp(dec, px, sizeof px));
  WebPFree(dec); WebPFree(out);
  n = WebPEncodeRGBA(px, W, H, W * 4, 80.f, &out);
  CHECK(n > 0);
  dec = WebPDecodeRGBA(out, n, &w, &h);
  CHECK(dec && w == W && h == H);
  if (dec) {
    double se = 0;
    for (i = 0; i < W * H; i++) { int k; for (k = 0; k < 3; k++) { int e = px[4 * i + k] - dec[4 * i + k]; se += e * e; } CHECK(px[4 * i + 3] == dec[4 * i + 3]); }
    CHECK(10 * log10(255. * 255 * W * H * 3 / se) > 28);
  }
  WebPFree(dec); WebPFree(out);
  /* config / picture API with a memory writer */
  {
    WebPConfig c;
    WebPPicture pic;
    WebPMemoryWriter wr;
    CHECK(WebPConfigInit(&c) && WebPPictureInit(&pic));
    c.quality = 60;
    pic.width = W; pic.height = H; pic.use_argb = 0;
    CHECK(WebPPictureImportRGBA(&pic, px, W * 4));
    WebPMemoryWriterInit(&wr);
    pic.writer = WebPMemoryWrite; pic.custom_ptr = &wr;
    CHECK(WebPEncode(&c, &pic) && wr.size > 0);
    dec = WebPDecodeRGBA(wr.mem, wr.size, &w, &h);
    CHECK(dec && w == W && h == H);
    WebPFree(dec);
    WebPMemoryWriterClear(&wr);
    WebPPictureFree(&pic);
    c.quality = 200;
    CHECK(!WebPValidateConfig(&c));
  }
}

static void decoder_config(void)
{
  size_t n;
  uint8_t *d = load("webp-libwebp-lossy-alpha.webp", &n);
  WebPDecoderConfig c;
  if (!d) return;
  CHECK(WebPInitDecoderConfig(&c));
  c.output.colorspace = MODE_rgbA;
  CHECK(WebPDecode(d, n, &c) == VP8_STATUS_OK && c.output.width == 33 && c.output.height == 17);
  WebPFreeDecBuffer(&c.output);
  CHECK(WebPInitDecoderConfig(&c));
  c.options.use_cropping = 1; c.options.crop_left = 4; c.options.crop_top = 2; c.options.crop_width = 20; c.options.crop_height = 10;
  c.output.colorspace = MODE_RGBA;
  CHECK(WebPDecode(d, n, &c) == VP8_STATUS_OK && c.output.width == 20 && c.output.height == 10);
  WebPFreeDecBuffer(&c.output);
  /* incremental */
  {
    WebPIDecoder *idec = WebPINewRGB(MODE_RGBA, NULL, 0, 0);
    size_t half = n / 2;
    CHECK(idec != NULL);
    CHECK(WebPIAppend(idec, d, half) == VP8_STATUS_SUSPENDED);
    CHECK(WebPIAppend(idec, d + half, n - half) == VP8_STATUS_OK);
    {
      int last_y, w, h, stride;
      uint8_t *p = WebPIDecGetRGB(idec, &last_y, &w, &h, &stride);
      CHECK(p && w == 33 && h == 17 && last_y == 17);
    }
    WebPIDelete(idec);
  }
  /* truncated data must fail */
  { int w, h; CHECK(WebPDecodeRGBA(d, n / 2, &w, &h) == NULL); }
  free(d);
}

static void animation(void)
{
  size_t n, rn;
  uint8_t *d = load("webp-libwebp-anim.webp", &n), *ref = load("webp-libwebp-anim.rgba", &rn);
  WebPData data;
  WebPAnimDecoderOptions opt;
  WebPAnimDecoder *dec;
  WebPAnimInfo info;
  int frame = 0, ts = 0, last_ts = 0;
  uint8_t *buf;
  if (!d || !ref) return;
  data.bytes = d; data.size = n;
  CHECK(WebPAnimDecoderOptionsInit(&opt));
  dec = WebPAnimDecoderNew(&data, &opt);
  CHECK(dec && WebPAnimDecoderGetInfo(dec, &info));
  CHECK(info.canvas_width == 40 && info.canvas_height == 30 && info.frame_count == 5 && info.loop_count == 3);
  while (WebPAnimDecoderHasMoreFrames(dec)) {
    CHECK(WebPAnimDecoderGetNext(dec, &buf, &ts));
    CHECK((size_t)(frame + 1) * 40 * 30 * 4 <= rn && !memcmp(buf, ref + (size_t)frame * 40 * 30 * 4, 40 * 30 * 4));
    last_ts = ts;
    frame++;
  }
  CHECK(frame == 5 && last_ts == 450);
  WebPAnimDecoderDelete(dec);
  /* demux */
  {
    WebPDemuxer *dm = WebPDemux(&data);
    WebPIterator it;
    CHECK(dm && WebPDemuxGetI(dm, WEBP_FF_FRAME_COUNT) == 5 && (WebPDemuxGetI(dm, WEBP_FF_FORMAT_FLAGS) & ANIMATION_FLAG));
    CHECK(WebPDemuxGetFrame(dm, 1, &it) && it.duration == 90 && it.frame_num == 1);
    WebPDemuxReleaseIterator(&it);
    WebPDemuxDelete(dm);
  }
  /* mux round trip */
  {
    WebPMux *m = WebPMuxCreate(&data, 1);
    WebPMuxAnimParams ap;
    WebPData out;
    int cw, ch;
    CHECK(m != NULL);
    CHECK(WebPMuxGetAnimationParams(m, &ap) == WEBP_MUX_OK && ap.loop_count == 3);
    CHECK(WebPMuxGetCanvasSize(m, &cw, &ch) == WEBP_MUX_OK && cw == 40 && ch == 30);
    {
      static const uint8_t xmp[] = "<x:xmpmeta/>";
      WebPData cd = {xmp, sizeof xmp - 1};
      CHECK(WebPMuxSetChunk(m, "XMP ", &cd, 1) == WEBP_MUX_OK);
    }
    WebPDataInit(&out);
    CHECK(WebPMuxAssemble(m, &out) == WEBP_MUX_OK);
    {
      WebPDemuxer *dm = WebPDemux(&out);
      WebPChunkIterator ci;
      CHECK(dm && WebPDemuxGetI(dm, WEBP_FF_FRAME_COUNT) == 5);
      CHECK(WebPDemuxGetChunk(dm, "XMP ", 1, &ci) && ci.chunk.size == 12);
      WebPDemuxReleaseChunkIterator(&ci);
      WebPDemuxDelete(dm);
    }
    WebPDataClear(&out);
    WebPMuxDelete(m);
  }
  /* anim encoder */
  {
    WebPAnimEncoderOptions eo;
    WebPAnimEncoder *e;
    WebPData out;
    int f;
    CHECK(WebPAnimEncoderOptionsInit(&eo));
    e = WebPAnimEncoderNew(40, 30, &eo);
    CHECK(e != NULL);
    for (f = 0; f < 3; f++) {
      WebPConfig c;
      WebPPicture pic;
      CHECK(WebPConfigInit(&c) && WebPPictureInit(&pic));
      c.lossless = 1;
      pic.width = 40; pic.height = 30; pic.use_argb = 1;
      CHECK(WebPPictureImportRGBA(&pic, ref + (size_t)f * 40 * 30 * 4, 40 * 4));
      CHECK(WebPAnimEncoderAdd(e, &pic, f * 100, &c));
      WebPPictureFree(&pic);
    }
    CHECK(WebPAnimEncoderAdd(e, NULL, 300, NULL));
    WebPDataInit(&out);
    CHECK(WebPAnimEncoderAssemble(e, &out));
    WebPAnimEncoderDelete(e);
    data.bytes = out.bytes; data.size = out.size;
    dec = WebPAnimDecoderNew(&data, &opt);
    CHECK(dec != NULL);
    f = 0;
    while (dec && WebPAnimDecoderHasMoreFrames(dec)) {
      CHECK(WebPAnimDecoderGetNext(dec, &buf, &ts));
      CHECK(!memcmp(buf, ref + (size_t)f * 40 * 30 * 4, 40 * 30 * 4));
      f++;
    }
    CHECK(f == 3 && ts == 300);
    WebPAnimDecoderDelete(dec);
    WebPDataClear(&out);
  }
  free(d); free(ref);
}

static void sharpyuv(void)
{
  uint8_t r[16 * 8], g[16 * 8], b[16 * 8], y[16 * 8], u[8 * 4], v[8 * 4];
  int i;
  const SharpYuvConversionMatrix *m = SharpYuvGetConversionMatrix(kSharpYuvMatrixWebp);
  for (i = 0; i < 16 * 8; i++) { r[i] = (uint8_t)(i * 3); g[i] = (uint8_t)(i * 5); b[i] = (uint8_t)(i * 7); }
  CHECK(m && m->rgb_to_y[0] == 16839);
  CHECK(SharpYuvConvert(r, g, b, 1, 16, 8, y, 16, u, 8, v, 8, 8, 16, 8, m));
  CHECK(SharpYuvGetVersion() != 0);
}

int main(void)
{
  lossy_reference("webp-libwebp-lossy-alpha.webp", "webp-libwebp-lossy-alpha.rgba", 33, 17);
  lossy_reference("webp-libwebp-lossy-opaque.webp", "webp-libwebp-lossy-opaque.rgba", 45, 31);
  encoder_roundtrip();
  decoder_config();
  animation();
  sharpyuv();
  if (failures) { printf("test_webp_abi: %d failure(s)\n", failures); return 1; }
  printf("test_webp_abi: ok\n");
  return 0;
}
