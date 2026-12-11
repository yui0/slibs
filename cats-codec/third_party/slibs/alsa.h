/* public domain Simple, Minimalistic, Audio library for ALSA
 *	©2017,2020,2026 Yuichiro Nakada
 *
 * Basic usage:
 *	AUDIO a;
 *	AUDIO_init(&a, "plughw:PCH,0", 48000, 2, 32, 1, 0); // device, 48000 samplerate, 2 channels, 32 frame
 *	...
 *	int f = AUDIO_frame(&a); // audio data in a.buffer
 *	...
 *	AUDIO_close(&a);
 *
 * */

#ifndef SLIBS_ALSA_AUDIO_H
#define SLIBS_ALSA_AUDIO_H

#include <alsa/asoundlib.h>
#include <string.h>
#include <limits.h>

#ifdef SLIBS_ALSA_AVDEVICE
#define SLIBS_AUDIO_API static inline
enum { AUDIO_CAPTURE = 0, AUDIO_PLAYBACK = 1, AUDIO_NONBLOCK = 2 };
#else
#define SLIBS_AUDIO_API
#endif

typedef struct {
	snd_pcm_t *handle;
	snd_pcm_uframes_t frames;
	char *buffer;
	int size;

	// Parameters AUDIO_init() was called with, saved so AUDIO_reopen() can
	// reopen the exact same device/config after AUDIO_release() lets it go.
	char dev[128];
	unsigned int freq;
	int ch;
	int req_frames;
	int flag;
	int format;
} AUDIO;

SLIBS_AUDIO_API int AUDIO_init(AUDIO *thiz, const char *dev, unsigned int freq, int ch, int frames, int flag, int format)
{
#ifndef SLIBS_ALSA_AVDEVICE
	// Remember the request so AUDIO_reopen() can recreate it later, after
	// a AUDIO_release() has closed the handle to free up the sound card.
	snprintf(thiz->dev, sizeof(thiz->dev), "%s", dev ? dev : "default");
	thiz->freq = freq;
	thiz->ch = ch;
	thiz->req_frames = frames;
	thiz->flag = flag;
	thiz->format = format;
#else
  thiz->ch = ch;
#endif

#ifdef SLIBS_ALSA_AVDEVICE
  /* libavdevice advertises the requested sample rate. Keep that contract by
   * using ALSA's exact-rate interleaved setup and preserving native errors. */
  thiz->handle = NULL;
  thiz->buffer = NULL;
  int playback = flag & AUDIO_PLAYBACK, nonblock = flag & AUDIO_NONBLOCK;
  if (!freq || ch < 1 || ch > 64 || frames < 1 || frames > INT_MAX / (ch * 2))
    return -EINVAL;
  if (playback && nonblock)
    return -ENOSYS;
  int ret = snd_pcm_open(&thiz->handle, dev && *dev ? dev : "default",
                        playback ? SND_PCM_STREAM_PLAYBACK : SND_PCM_STREAM_CAPTURE,
                        nonblock ? SND_PCM_NONBLOCK : 0);
  if (ret < 0)
    return ret;
  ret = snd_pcm_set_params(thiz->handle, (snd_pcm_format_t)format,
                          SND_PCM_ACCESS_RW_INTERLEAVED, (unsigned)ch, freq, 1, 50000);
  thiz->frames = (snd_pcm_uframes_t)frames;
  thiz->size = frames * ch * 2;
  if (ret >= 0 && !playback) {
    thiz->buffer = (char *)malloc((size_t)thiz->size);
    if (!thiz->buffer)
      ret = -ENOMEM;
  }
  if (ret < 0) {
    snd_pcm_close(thiz->handle);
    thiz->handle = NULL;
  }
  return ret;
#else
	// Open PCM device.
	thiz->handle = NULL;
	int rc = snd_pcm_open(&thiz->handle, dev, flag ? SND_PCM_STREAM_PLAYBACK : SND_PCM_STREAM_CAPTURE, 0);
	if (rc < 0) {
		thiz->handle = NULL;
		/* EBUSY is expected when another player holds the card — callers
		 * may wait and retry. Keep the log quiet for that case. */
		if (rc != -EBUSY)
			fprintf(stderr, "unable to open pcm device '%s' (%s)\n", dev, snd_strerror(rc));
		return 1;
	}

	// Allocate a hardware parameters object.
	snd_pcm_hw_params_t *params;
	if (snd_pcm_hw_params_malloc(&params) < 0) {
		fprintf(stderr, "cannot allocate hw params\n");
		snd_pcm_hw_params_free(params);
		snd_pcm_close(thiz->handle);
		thiz->handle = NULL;
		return 1;
	}

	// Fill it in with default values.
	snd_pcm_hw_params_any(thiz->handle, params);

	// Set the desired hardware parameters.
	// Interleaved mode
	rc = snd_pcm_hw_params_set_access(thiz->handle, params, SND_PCM_ACCESS_RW_INTERLEAVED);
	if (rc < 0) {
		fprintf(stderr, "cannot set access type (%s)\n", snd_strerror(rc));
		snd_pcm_hw_params_free(params);
		snd_pcm_close(thiz->handle);
		thiz->handle = NULL;
		return 1;
	}

	// Signed 16-bit little-endian format
	rc = snd_pcm_hw_params_set_format(thiz->handle, params, format ? format : SND_PCM_FORMAT_S16_LE);
	if (rc < 0) {
		fprintf(stderr, "cannot set sample format (%s)\n", snd_strerror(rc));
		snd_pcm_hw_params_free(params);
		snd_pcm_close(thiz->handle);
		thiz->handle = NULL;
		return 1;
	}

	// Channels
	rc = snd_pcm_hw_params_set_channels(thiz->handle, params, ch);
	if (rc < 0) {
		fprintf(stderr, "cannot set channel count (%s)\n", snd_strerror(rc));
		snd_pcm_hw_params_free(params);
		snd_pcm_close(thiz->handle);
		thiz->handle = NULL;
		return 1;
	}

	// 44100 bits/second sampling rate (CD quality)
	/* ALSA reads dir as well as writing it: 0 requests the nearest rate,
	 * including an exact match. An uninitialized direction can exclude the
	 * requested rate even when the device supports it. */
	int dir = 0;
	rc = snd_pcm_hw_params_set_rate_near(thiz->handle, params, &freq, &dir);
	if (rc < 0) {
		fprintf(stderr, "cannot set sample rate (%s)\n", snd_strerror(rc));
		snd_pcm_hw_params_free(params);
		snd_pcm_close(thiz->handle);
		thiz->handle = NULL;
		return 1;
	}
	// Persist the rate ALSA actually selected (may differ from the request
	// when the hardware cannot do the exact rate). Callers that need a
	// bit-exact match (DoP / DSD monitor) must compare against thiz->freq.
	thiz->freq = freq;

	// Set period size to 32 frames.
	thiz->frames = frames;
	dir = 0;
	snd_pcm_hw_params_set_period_size_near(thiz->handle, params, &thiz->frames, &dir);

	// And say how many periods the card should hold.  Left unset, ALSA picks
	// whatever the hardware's maximum happens to be: on one card that is tens
	// of milliseconds of slack, on the next it is half a second of latency.
	//
	// Four periods (~40 ms at the ~10 ms period this caller asks for) is not
	// enough slack against this emulator's own producer: the guest's mixer
	// callback runs on the frame-pump thread under the same execution lock as
	// the JIT (see drive_opensles_callbacks()), so a single slow frame — a
	// cold JIT compile, a DEX class load — stalls PCM production for longer
	// than 40 ms and the card underruns.  LUNARIA_ALSA_PERIODS raises that
	// margin; the default of 8 (~80 ms) is still short enough that sound
	// keeps up with the picture, but survives one slow frame instead of
	// crackling on it.
	{
		unsigned periods = 8u;
		const char *pe = getenv("LUNARIA_ALSA_PERIODS");
		if (pe && *pe) {
			char *end = NULL;
			long v = strtol(pe, &end, 10);
			if (end != pe && v >= 2 && v <= 64) periods = (unsigned)v;
		}
		snd_pcm_uframes_t buffer = thiz->frames * periods;
		snd_pcm_hw_params_set_buffer_size_near(thiz->handle, params, &buffer);
	}

	// Write the parameters to the driver
	rc = snd_pcm_hw_params(thiz->handle, params);
	if (rc < 0) {
		fprintf(stderr, "unable to set parameters (%s)\n", snd_strerror(rc));
		snd_pcm_hw_params_free(params);
		snd_pcm_close(thiz->handle);
		thiz->handle = NULL;
		return 1;
	}

	// Use a buffer large enough to hold one period
	snd_pcm_hw_params_get_period_size(params, &thiz->frames, &dir);
//	thiz->size = thiz->frames * 2 * ch; /* 2 bytes/sample, 2 channels */
	thiz->size = thiz->frames * 4 * ch; /* 4 bytes/sample, 2 channels */
	snd_pcm_hw_params_free(params);
	thiz->buffer = (char*)malloc(thiz->size);

	return 0;
#endif
}

SLIBS_AUDIO_API int AUDIO_frame(AUDIO *thiz)
{
#ifdef SLIBS_ALSA_AVDEVICE
  /* ALSA's null PCM reports frames without writing samples. */
  memset(thiz->buffer, 0, (size_t)thiz->size);
  snd_pcm_sframes_t frames = snd_pcm_readi(thiz->handle, thiz->buffer, thiz->frames);
  if (frames < 0 && frames != -EAGAIN) {
    int ret = snd_pcm_recover(thiz->handle, (int)frames, 1);
    frames = ret < 0 ? ret : snd_pcm_readi(thiz->handle, thiz->buffer, thiz->frames);
  }
  return frames ? (int)frames : -EAGAIN;
#else
	int rc = snd_pcm_readi(thiz->handle, thiz->buffer, thiz->frames);
	if (rc == -EPIPE) {
		// EPIPE means overrun
		fprintf(stderr, "overrun occurred\n");
		snd_pcm_prepare(thiz->handle);
	} else if (rc < 0) {
		fprintf(stderr, "read failed (%s)\n", snd_strerror(rc));
	} else if (rc != (int)thiz->frames) {
		fprintf(stderr, "short read, read %d frames\n", rc);
	}
	return rc;
#endif
}

SLIBS_AUDIO_API int AUDIO_play(AUDIO *thiz, char *data, int frames)
{
#ifdef SLIBS_ALSA_AVDEVICE
  if (!thiz || !thiz->handle || frames < 0 || (frames && !data))
    return -EINVAL;
  int done = 0;
  while (done < frames) {
    const char *at = data + (size_t)done * thiz->ch * 2;
    snd_pcm_sframes_t sent = snd_pcm_writei(thiz->handle, at, (unsigned)(frames - done));
    if (sent < 0) {
      int ret = snd_pcm_recover(thiz->handle, (int)sent, 1);
      sent = ret < 0 ? ret : snd_pcm_writei(thiz->handle, at, (unsigned)(frames - done));
    }
    if (sent <= 0)
      return sent ? (int)sent : -EIO;
    done += (int)sent;
  }
  return done;
#else
	if (!thiz || !thiz->handle) return -1;
	int done = 0;
	while (done < frames) {
		int rc = snd_pcm_writei(thiz->handle,
			data + (size_t)done * (size_t)thiz->ch * 2u, frames - done);
		if (rc == -EPIPE || rc == -ESTRPIPE) {
			/* Recovering only prepared the device and then returned the
			 * original error.  The caller consequently advanced past PCM
			 * which ALSA never accepted, producing a discontinuity at every
			 * xrun.  Recovery makes the same write retryable. */
			fprintf(stderr, "[audio] xrun (%s), recovering\n", snd_strerror(rc));
			rc = snd_pcm_recover(thiz->handle, rc, 1);
			if (rc >= 0) continue;
		}
		if (rc < 0) {
			fprintf(stderr, "[audio] write failed (%s) after %d/%d frames\n",
				snd_strerror(rc), done, frames);
			return done ? done : rc;
		}
		if (rc == 0) break;
		done += rc;
	}
	return done;
#endif
}

#ifndef SLIBS_ALSA_AVDEVICE
int AUDIO_play0(AUDIO *thiz)
{
	return AUDIO_play(thiz, thiz->buffer, thiz->frames);
}

void AUDIO_wait(AUDIO *thiz, int msec)
{
	if (!thiz || !thiz->handle) return;
	snd_pcm_wait(thiz->handle, msec);
}

#endif

SLIBS_AUDIO_API void AUDIO_close(AUDIO *thiz)
{
	if (thiz->handle) {
#ifndef SLIBS_ALSA_AVDEVICE
		snd_pcm_drain(thiz->handle);
#endif
		snd_pcm_close(thiz->handle);
		thiz->handle = NULL;
	}
	free(thiz->buffer);
	thiz->buffer = NULL;
}

#ifndef SLIBS_ALSA_AVDEVICE
// Fully lets go of the sound card: drains and snd_pcm_close()'s the handle,
// so another process can open the same device while we're "paused". Unlike
// snd_pcm_pause(), this actually releases the hardware. The AUDIO struct
// (buffer, saved params) stays intact so AUDIO_reopen() can bring it back.
// Safe to call more than once / on an already-released AUDIO.
void AUDIO_release(AUDIO *thiz)
{
	if (!thiz->handle) {
		return;
	}
	snd_pcm_drain(thiz->handle);
	snd_pcm_close(thiz->handle);
	thiz->handle = NULL;
}

// Reopens the device closed by AUDIO_release(), using the same dev/freq/
// channels/frames/flag/format that were passed to AUDIO_init(). Returns 0
// on success, matching AUDIO_init()'s return convention. A no-op (returns 0)
// if the handle is already open.
int AUDIO_reopen(AUDIO *thiz)
{
	if (thiz->handle) {
		return 0;
	}
	if (thiz->buffer) {
		free(thiz->buffer);
		thiz->buffer = NULL;
	}
	char dev[sizeof(thiz->dev)];
	snprintf(dev, sizeof(dev), "%s", thiz->dev);
	return AUDIO_init(thiz, dev, thiz->freq, thiz->ch, thiz->req_frames, thiz->flag, thiz->format);
}

// Normalize a PCM device string ("hw:7,0", "plughw:Kazane,0", ...) into an
// ALSA mixer card name ("hw:7", "hw:Kazane"). Returns 0 on success.
static int AUDIO_mixer_card_from_dev(const char *dev, char *out, size_t outsz)
{
	const char *p = dev ? dev : "default";
	if (!strncmp(p, "plug", 4)) {
		p += 4; /* plughw: -> hw: */
	}
	if (!strncmp(p, "hw:", 3) || !strncmp(p, "default", 7)) {
		snprintf(out, outsz, "%s", p);
	} else {
		/* surround51:CARD=..., sysdefault:CARD=Foo, etc. -> try as-is first */
		snprintf(out, outsz, "%s", p);
	}
	char *comma = strchr(out, ',');
	if (comma) {
		*comma = 0;
	}
	return 0;
}

// Pick a playback-volume mixer element. Prefers common names, then the first
// selem that exposes a playback volume (USB DACs often name it after the
// product, e.g. "Kazane+", rather than "Master"/"PCM").
static snd_mixer_elem_t *AUDIO_find_playback_volume(snd_mixer_t *mixer)
{
	static const char *prefer[] = {
		"Master", "PCM", "Speaker", "Headphone", "Playback", "Digital", NULL
	};
	snd_mixer_selem_id_t *sid;
	if (snd_mixer_selem_id_malloc(&sid) < 0) return NULL;
	snd_mixer_selem_id_set_index(sid, 0);

	for (int i = 0; prefer[i]; i++) {
		snd_mixer_selem_id_set_name(sid, prefer[i]);
		snd_mixer_elem_t *elem = snd_mixer_find_selem(mixer, sid);
		if (elem && snd_mixer_selem_has_playback_volume(elem)) {
			snd_mixer_selem_id_free(sid);
			return elem;
		}
	}
	for (snd_mixer_elem_t *elem = snd_mixer_first_elem(mixer); elem;
	     elem = snd_mixer_elem_next(elem)) {
		if (snd_mixer_selem_has_playback_volume(elem)) {
			snd_mixer_selem_id_free(sid);
			return elem;
		}
	}
	snd_mixer_selem_id_free(sid);
	return NULL;
}

// Sets playback volume (0.0-1.0) through the ALSA mixer instead of scaling
// PCM samples, so the decoded audio that reaches AUDIO_play() is left
// completely untouched. `card` may be a mixer card ("hw:7") or a full PCM
// device string ("hw:7,0" / "plughw:Kazane,0") - the latter is normalized.
// Returns 0 on success, -1 if no usable mixer control was found.
int AUDIO_set_volume(const char *card, float vol)
{
	snd_mixer_t *mixer;
	snd_mixer_elem_t *elem;
	char mixcard[128];

	if (vol < 0.0f) {
		vol = 0.0f;
	}
	if (vol > 1.0f) {
		vol = 1.0f;
	}

	AUDIO_mixer_card_from_dev(card, mixcard, sizeof(mixcard));

	if (snd_mixer_open(&mixer, 0) < 0) {
		return -1;
	}
	if (snd_mixer_attach(mixer, mixcard) < 0) {
		/* Last resort: walk every card and use the first that works. */
		snd_mixer_close(mixer);
		if (snd_mixer_open(&mixer, 0) < 0) {
			return -1;
		}
		int c = -1, attached = 0;
		while (snd_card_next(&c) >= 0 && c >= 0) {
			char hw[32];
			snprintf(hw, sizeof(hw), "hw:%d", c);
			if (snd_mixer_attach(mixer, hw) >= 0) {
				attached = 1;
				break;
			}
		}
		if (!attached) {
			snd_mixer_close(mixer);
			return -1;
		}
	}
	if (snd_mixer_selem_register(mixer, NULL, NULL) < 0) {
		snd_mixer_close(mixer);
		return -1;
	}
	if (snd_mixer_load(mixer) < 0) {
		snd_mixer_close(mixer);
		return -1;
	}

	elem = AUDIO_find_playback_volume(mixer);
	if (!elem) {
		snd_mixer_close(mixer);
		return -1;
	}

	long min, max;
	snd_mixer_selem_get_playback_volume_range(elem, &min, &max);
	long v = min + (long)((max - min) * vol + 0.5f);
	snd_mixer_selem_set_playback_volume_all(elem, v);
	if (snd_mixer_selem_has_playback_switch(elem)) {
		snd_mixer_selem_set_playback_switch_all(elem, vol > 0.0f ? 1 : 0);
	}

	snd_mixer_close(mixer);
	return 0;
}

#else

static int cats_add_alsa_device(AVDeviceInfoList *list, char *name, char *description)
{
  AVDeviceInfo *item;
  AVDeviceInfo **entries;
  if ((size_t)list->nb_devices >= INT_MAX / sizeof(*entries))
    return AVERROR(ENOMEM);
  item = av_mallocz(sizeof *item);
  if (!item)
    return AVERROR(ENOMEM);
  entries = av_realloc(list->devices, (list->nb_devices + 1) * sizeof(*entries));
  if (!entries) {
    av_free(item);
    return AVERROR(ENOMEM);
  }
  item->device_name = name;
  item->device_description = description;
  list->devices = entries;
  if (!strcmp(name, "default"))
    list->default_device = list->nb_devices;
  list->devices[list->nb_devices++] = item;
  return 0;
}

static int cats_list_alsa(AVDeviceInfoList *list, int capture)
{
  const char *direction = capture ? "Input" : "Output";
  void **hints = NULL;
  int ret = snd_device_name_hint(-1, "pcm", &hints);
  if (ret < 0)
    return ret;
  for (void **hint = hints; hint && *hint; hint++) {
    char *name = snd_device_name_get_hint(*hint, "NAME");
    char *description = snd_device_name_get_hint(*hint, "DESC");
    char *io = snd_device_name_get_hint(*hint, "IOID");
    if (name && (!io || !strcmp(io, direction))) {
      ret = cats_add_alsa_device(list, name, description);
      if (ret >= 0) {
        name = NULL;
        description = NULL;
      }
    }
    free(name);
    free(description);
    free(io);
    if (ret < 0)
      break;
  }
  snd_device_name_free_hint(hints);
  return ret;
}

#endif /* SLIBS_ALSA_AVDEVICE */

#undef SLIBS_AUDIO_API
#endif /* SLIBS_ALSA_AUDIO_H */
