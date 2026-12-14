/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * Drives libvisual-0.4 the way gst-plugins-base does: init, list actors, load one, feed audio,
 * render frames into a 32-bit VisVideo.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libvisual/libvisual.h>

int main(int argc, char **argv)
{
  VisList *actors;
  VisActor *actor;
  VisVideo *video;
  VisAudio *audio;
  VisBuffer *buf;
  short pcm[1024 * 2];
  int i, f, lit = 0, found = 0;
  VisListEntry *le = NULL;
  VisPluginRef *ref;
  void *pix;

  assert(!visual_is_initialized());
  assert(visual_init(&argc, &argv) == VISUAL_OK);
  assert(visual_is_initialized());
  actors = visual_actor_get_list();
  assert(actors && visual_collection_size(VISUAL_COLLECTION(actors)) >= 4);
  while ((ref = (VisPluginRef *)visual_list_next(actors, &le)))
    if (!strcmp(ref->info->plugname, "cats_spectrum")) found = 1;
  assert(found && visual_actor_valid_by_name("cats_oscilloscope") && !visual_actor_valid_by_name("nonexistent"));
  assert(visual_video_depth_enum_from_value(32) == VISUAL_VIDEO_DEPTH_32BIT && visual_video_depth_value_from_enum(VISUAL_VIDEO_DEPTH_24BIT) == 24);

  actor = visual_actor_new("cats_spectrum");
  assert(actor);
  assert(visual_actor_realize(actor) == VISUAL_OK);
  assert(visual_actor_get_supported_depth(actor) & VISUAL_VIDEO_DEPTH_32BIT);

  video = visual_video_new();
  visual_video_set_depth(video, VISUAL_VIDEO_DEPTH_32BIT);
  visual_video_set_dimension(video, 160, 90);
  assert(visual_video_allocate_buffer(video) == VISUAL_OK);
  assert(video->pitch == 160 * 4 && video->bpp == 4);
  assert(visual_actor_set_video(actor, video) == VISUAL_OK);
  assert(visual_actor_video_negotiate(actor, 0, 0, 0) == VISUAL_OK);

  audio = visual_audio_new();
  for (f = 0; f < 5; f++) {
    for (i = 0; i < 1024; i++) {
      pcm[2 * i] = (short)(12000 * sin(6.2831853 * 1000 * (i + 1024 * f) / 44100.0));
      pcm[2 * i + 1] = (short)(12000 * sin(6.2831853 * 3000 * (i + 1024 * f) / 44100.0));
    }
    buf = visual_buffer_new_with_buffer(pcm, sizeof pcm, NULL);
    assert(visual_audio_samplepool_input(audio->samplepool, buf, VISUAL_AUDIO_SAMPLE_RATE_44100, VISUAL_AUDIO_SAMPLE_FORMAT_S16, VISUAL_AUDIO_SAMPLE_CHANNEL_STEREO) == VISUAL_OK);
    visual_object_unref(VISUAL_OBJECT(buf));
    assert(visual_audio_analyze(audio) == VISUAL_OK);
    assert(visual_actor_run(actor, audio) == VISUAL_OK);
  }
  assert(audio->plugpcm[0][100] != 0 || audio->plugpcm[0][101] != 0);
  pix = visual_video_get_pixels(video);
  for (i = 0; i < 160 * 90; i++) lit += ((unsigned char *)pix)[i * 4 + 3] == 255 && (((unsigned char *)pix)[i * 4] | ((unsigned char *)pix)[i * 4 + 1] | ((unsigned char *)pix)[i * 4 + 2]) > 40;
  assert(lit > 100);

  /* spectrum of a tone has its peak where it should */
  {
    VisBuffer *sample = visual_buffer_new_allocate(512 * sizeof(float), NULL), *spec = visual_buffer_new_allocate(256 * sizeof(float), NULL);
    float *s = (float *)visual_buffer_get_data(sample), *sp = (float *)visual_buffer_get_data(spec);
    int peak = 0;
    for (i = 0; i < 512; i++) s[i] = (float)sin(6.2831853 * 2756.25 * i / 44100.0); /* bin 32 */
    assert(visual_audio_get_spectrum_for_sample(spec, sample, FALSE) == VISUAL_OK);
    for (i = 1; i < 256; i++)
      if (sp[i] > sp[peak]) peak = i;
    assert(peak >= 31 && peak <= 33);
    visual_object_unref(VISUAL_OBJECT(sample));
    visual_object_unref(VISUAL_OBJECT(spec));
  }
  /* list / timer / palette sanity */
  {
    VisList *l = visual_list_new(NULL);
    VisTimer *t = visual_timer_new();
    VisPalette *pal = visual_palette_new(256);
    int a = 1, b = 2, c = 3;
    visual_list_add(l, &a);
    visual_list_add(l, &b);
    visual_list_add_at_begin(l, &c);
    assert(visual_list_count(l) == 3 && *(int *)visual_list_get(l, 0) == 3 && *(int *)visual_list_get(l, 2) == 2);
    visual_timer_start(t);
    visual_time_usleep(20000);
    assert(visual_timer_elapsed_msecs(t) >= 15);
    assert(pal->ncolors == 256);
    visual_object_unref(VISUAL_OBJECT(l));
    visual_object_unref(VISUAL_OBJECT(t));
    visual_object_unref(VISUAL_OBJECT(pal));
  }

  /* ---- extended families: containers, params, events, video ops, morph/input/bin, UI ---- */
  {
    VisHashmap *hm = visual_hashmap_new(NULL);
    VisHashlist *hl = visual_hashlist_new(NULL, 16);
    VisCache *cache = visual_cache_new(NULL, 2, NULL, FALSE);
    VisRingBuffer *rb = visual_ringbuffer_new();
    VisRectangle *ra = visual_rectangle_new(0, 0, 10, 10), *rbb = visual_rectangle_new(5, 5, 10, 10), rc;
    int one = 1, two = 2, three = 3, k;
    visual_hashmap_put_string(hm, "a", &one);
    visual_hashmap_put_integer(hm, 7, &two);
    assert(*(int *)visual_hashmap_get_string(hm, "a") == 1 && *(int *)visual_hashmap_get_integer(hm, 7) == 2);
    assert(visual_collection_size(VISUAL_COLLECTION(hm)) == 2);
    assert(visual_hashmap_remove_string(hm, "a", FALSE) == VISUAL_OK && !visual_hashmap_get_string(hm, "a"));
    visual_hashlist_put(hl, "x", &one);
    visual_hashlist_put(hl, "y", &two);
    assert(visual_hashlist_get_size(hl) == 2 && *(int *)visual_hashlist_get(hl, "y") == 2);
    visual_hashlist_remove(hl, "x");
    assert(visual_hashlist_get_size(hl) == 1);
    visual_cache_put(cache, "a", &one);
    visual_cache_put(cache, "b", &two);
    visual_cache_put(cache, "c", &three);
    assert(visual_cache_get_size(cache) == 2 && !visual_cache_get(cache, "a") && visual_cache_get(cache, "c"));
    visual_ringbuffer_add_buffer_by_data(rb, "abcd", 4);
    visual_ringbuffer_add_buffer_by_data(rb, "efgh", 4);
    {
      VisBuffer *b = visual_ringbuffer_get_data_new(rb, 10);
      assert(b && !memcmp(b->data, "abcdefghab", 10));
      visual_object_unref(VISUAL_OBJECT(b));
      b = visual_buffer_new_allocate(3, NULL);
      assert(visual_ringbuffer_get_data_from_end(rb, b, 3) == VISUAL_OK && !memcmp(b->data, "fgh", 3));
      visual_object_unref(VISUAL_OBJECT(b));
    }
    assert(visual_rectangle_clip(&rc, ra, rbb) == VISUAL_OK && rc.x == 5 && rc.width == 5);
    assert(visual_utils_is_power_of_2(64) && !visual_utils_is_power_of_2(65));
    assert(visual_cpu_get_caps() != NULL);
    for (k = 0; k < 2; k++) {
      VisMutex *m = visual_mutex_new();
      assert(visual_mutex_lock(m) == VISUAL_OK && visual_mutex_unlock(m) == VISUAL_OK);
      visual_mutex_free(m);
    }
    visual_object_unref(VISUAL_OBJECT(hm));
    visual_object_unref(VISUAL_OBJECT(hl));
    visual_object_unref(VISUAL_OBJECT(cache));
    visual_object_unref(VISUAL_OBJECT(rb));
    visual_object_unref(VISUAL_OBJECT(ra));
    visual_object_unref(VISUAL_OBJECT(rbb));
  }
  {
    VisParamContainer *pc = visual_param_container_new();
    VisParamEntry *p = visual_param_entry_new("level");
    VisEventQueue *q = visual_event_queue_new();
    VisEvent ev;
    VisSongInfo *si = visual_songinfo_new(VISUAL_SONGINFO_TYPE_ADVANCED);
    visual_param_container_add(pc, p);
    visual_param_container_set_eventqueue(pc, q);
    visual_param_entry_set_integer(p, 42);
    assert(visual_param_entry_get_integer(visual_param_container_get(pc, "level")) == 42);
    assert(visual_event_queue_poll(q, &ev) && ev.type == VISUAL_EVENT_PARAM);
    visual_event_queue_add_mousemotion(q, 3, 4);
    visual_event_queue_add_keyboard(q, (VisKey)97, 0, VISUAL_KEY_DOWN);
    assert(visual_event_queue_poll(q, &ev) && ev.type == VISUAL_EVENT_MOUSEMOTION && ev.event.mousemotion.x == 3);
    assert(visual_event_queue_poll(q, &ev) && ev.type == VISUAL_EVENT_KEYDOWN && !visual_event_queue_poll(q, &ev));
    visual_songinfo_set_artist(si, "artist");
    assert(!strcmp(si->artist, "artist"));
    visual_object_unref(VISUAL_OBJECT(si));
    visual_object_unref(VISUAL_OBJECT(q));
    visual_object_unref(VISUAL_OBJECT(pc));
  }
  {
    VisVideo *a = visual_video_new_with_buffer(8, 6, VISUAL_VIDEO_DEPTH_32BIT), *b, *c;
    VisColor red;
    visual_color_set(&red, 255, 0, 0);
    visual_video_fill_color(a, &red);
    b = visual_video_scale_new(a, 16, 12, VISUAL_VIDEO_SCALE_BILINEAR);
    assert(b && b->width == 16 && ((uint8_t *)visual_video_get_pixels(b))[2] == 255);
    c = visual_video_rotate_new(a, VISUAL_VIDEO_ROTATE_90);
    assert(c && c->width == 6 && c->height == 8);
    visual_object_unref(VISUAL_OBJECT(b));
    visual_object_unref(VISUAL_OBJECT(c));
    c = visual_video_new_with_buffer(8, 6, VISUAL_VIDEO_DEPTH_16BIT);
    assert(visual_video_depth_transform(c, a) == VISUAL_OK);
    visual_object_unref(VISUAL_OBJECT(c));
    visual_object_unref(VISUAL_OBJECT(a));
  }
  {
    /* morph + input + bin with the built-in plugins */
    VisMorph *m = visual_morph_new("cats_alphablend");
    VisVideo *v1 = visual_video_new_with_buffer(8, 8, VISUAL_VIDEO_DEPTH_24BIT), *v2 = visual_video_new_with_buffer(8, 8, VISUAL_VIDEO_DEPTH_24BIT), *d = visual_video_new_with_buffer(8, 8, VISUAL_VIDEO_DEPTH_24BIT);
    VisColor black, white;
    VisBin *bin;
    VisVideo *bv = visual_video_new_with_buffer(64, 48, VISUAL_VIDEO_DEPTH_32BIT);
    VisAudio *au = visual_audio_new();
    assert(m && visual_input_valid_by_name("cats_silence") && visual_morph_valid_by_name("cats_alphablend"));
    visual_color_set(&black, 0, 0, 0);
    visual_color_set(&white, 200, 200, 200);
    visual_video_fill_color(v1, &black);
    visual_video_fill_color(v2, &white);
    visual_morph_realize(m);
    visual_morph_set_video(m, d);
    visual_morph_set_mode(m, VISUAL_MORPH_MODE_SET);
    visual_morph_set_rate(m, 0.5f);
    assert(visual_morph_run(m, au, v1, v2) == VISUAL_OK && ((uint8_t *)visual_video_get_pixels(d))[0] == 100);
    bin = visual_bin_new();
    visual_bin_set_video(bin, bv);
    assert(visual_bin_connect_by_names(bin, "cats_spectrum", "cats_silence") == VISUAL_OK);
    visual_bin_realize(bin);
    assert(visual_bin_sync(bin, FALSE) == VISUAL_OK && visual_bin_run(bin) == VISUAL_OK);
    assert(visual_bin_switch_actor_by_name(bin, "cats_oscilloscope") == VISUAL_OK && visual_bin_run(bin) == VISUAL_OK);
    visual_object_unref(VISUAL_OBJECT(bin));
    visual_object_unref(VISUAL_OBJECT(m));
    visual_object_unref(VISUAL_OBJECT(au));
    visual_object_unref(VISUAL_OBJECT(v1));
    visual_object_unref(VISUAL_OBJECT(v2));
    visual_object_unref(VISUAL_OBJECT(d));
    visual_object_unref(VISUAL_OBJECT(bv));
  }
  {
    VisUIWidget *box = visual_ui_box_new(VISUAL_ORIENT_TYPE_VERTICAL), *lab = visual_ui_label_new("hi", TRUE), *sl = visual_ui_slider_new(TRUE), *cb = visual_ui_checkbox_new("on", TRUE);
    VisParamEntry *p = visual_param_entry_new("v");
    visual_ui_box_pack(VISUAL_UI_BOX(box), lab);
    visual_ui_box_pack(VISUAL_UI_BOX(box), sl);
    visual_ui_box_pack(VISUAL_UI_BOX(box), cb);
    visual_ui_range_set_properties(VISUAL_UI_RANGE(sl), 0, 10, 1, 0);
    visual_param_entry_set_integer(p, 1);
    visual_ui_mutator_set_param(VISUAL_UI_MUTATOR(cb), p);
    assert(visual_ui_choice_get_active(VISUAL_UI_CHOICE(cb)) == 1);
    visual_ui_choice_set_active(VISUAL_UI_CHOICE(cb), 0);
    assert(visual_param_entry_get_integer(p) == 0);
    assert(visual_ui_widget_get_top(lab) == box && visual_list_count(visual_ui_box_get_childs(VISUAL_UI_BOX(box))) == 3);
    assert(!strcmp(visual_ui_label_get_text(VISUAL_UI_LABEL(lab)), "hi"));
    visual_object_unref(VISUAL_OBJECT(box));
    visual_object_unref(VISUAL_OBJECT(p));
  }
  visual_object_unref(VISUAL_OBJECT(audio));
  visual_object_unref(VISUAL_OBJECT(actor));
  visual_object_unref(VISUAL_OBJECT(video));
  assert(visual_quit() == VISUAL_OK);
  puts("visual abi ok");
  return 0;
}
