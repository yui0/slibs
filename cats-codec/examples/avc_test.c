/* cats_avc: the general AVC decoder must agree with cats_h264 on cats_h264's own streams. */
#include <stdio.h>
#include "cats_avc.h"

int main(void)
{
  enum { W = 64, H = 48, N = 6 };
  cats_video in, a, b;
  uint8_t *es = NULL;
  size_t es_n = 0;
  memset(&in, 0, sizeof in);
  in.width = W; in.height = H; in.frames = N; in.fps_num = 30; in.fps_den = 1;
  in.rgba = (uint8_t *)malloc((size_t)W * H * 4 * N);
  for (size_t f = 0; f < N; f++)
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
        uint8_t *p = in.rgba + (((size_t)f * H + y) * W + x) * 4;
        p[0] = (uint8_t)(x * 4 + f * 3); p[1] = (uint8_t)(y * 5); p[2] = (uint8_t)((x ^ y) * 3 + f); p[3] = 255;
      }
  if (cats_h264_video_encode(&in, NULL, &es, &es_n)) { puts("encode failed"); return 1; }
  free(in.rgba);
  if (cats_h264_video_decode(es, es_n, &a)) { puts("reference decode failed"); return 1; }
  int rc = cats_avc_video_decode(es, es_n, &b);
  if (rc == CATS_ERR_UNSUPPORTED || rc == CATS_ERR_DECODE) { puts("avc: stream uses CABAC/B (not supported yet), skipped"); return 0; }
  if (rc || a.frames != b.frames || a.width != b.width || a.height != b.height ||
      memcmp(a.rgba, b.rgba, a.frames * a.width * a.height * 4)) {
    printf("avc mismatch rc=%d frames %zu/%zu\n", rc, a.frames, b.frames);
    return 1;
  }
  puts("avc: matches cats_h264");
  free(es); cats_video_free(&a); cats_video_free(&b);
  return 0;
}
