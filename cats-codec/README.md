# cats-codec 🐱

🎞 Dependency-free **single-header codecs** for C99 (images, audio, video) and **cats-ffmpeg**, an ffmpeg-style converter built only on those headers.

Just `#include` a header: no implementation macro, no external library, only `-lm`. Every function is `static inline`, so the same header can be included from several `.c` files.

```
cc -std=c99 -O2 -Iinclude main.c -lm
```

## 🧩 Common API

Every image and audio header exposes the same functions; only the `<codec>` part changes.

```c
#include "cats_png.h"                       // same for cats_flac.h, cats_jpeg.h, ...

cats_image img;
if (cats_png_image_decode(data, size, &img) == CATS_OK) {   // img.rgba: RGBA8
  uint8_t *out; size_t out_size;
  if (cats_png_image_encode(&img, NULL, &out, &out_size) == CATS_OK) {
    /* out[0..out_size) */
    cats_free(out);
  }
  cats_image_free(&img);
}
```

```c
int cats_<codec>_image_decode(const uint8_t *src, size_t n, cats_image *out);
int cats_<codec>_image_encode(const cats_image *in, const cats_options *opt, uint8_t **out, size_t *out_n);
int cats_<codec>_audio_decode(const uint8_t *src, size_t n, cats_audio *out);
int cats_<codec>_audio_encode(const cats_audio *in, const cats_options *opt, uint8_t **out, size_t *out_n);
```

- Returns `CATS_OK` (0) or a negative `CATS_ERR_*` (`FORMAT`: not this format, `UNSUPPORTED`: the codec has no such function).
- `cats_image` is RGBA8; `cats_audio` is interleaved `int32` (`bits` = significant bits). Output buffers are `malloc`ed: free with `cats_free()`.
- `opt` may be `NULL` (`quality`: JPEG/WebP 1-100, `bitrate`: bit/s for lossy audio).
- Lossless audio is bit-exact at every depth: WAV, FLAC, ALAC, WavPack and CAF take up to 32 bits, TTA up to 24 (a depth between container sizes is stored left-justified, so 20-bit input comes back as 24). An unsupported depth is an error, never a truncation.
- Lossy encoders use every bit of 24/32-bit input. Lossy decoders return 16 bits by default; define `CATS_AUDIO_DECODE_BITS` as 24 or 32 before including the header (MP3: `cats_mpeg_audio_audio_decode24()`) to keep more.
- The top comment of each header has its own `Basic usage:`. The original low-level APIs remain available.

## 🖼 image
| library | license | LoC | description | common API |
| --- |:---:|:---:| --- |:---:|
| **[cats_png.h](include/cats_png.h)** | MPL-2.0 | 3071 | PNG decode/encode | ✅ decode + encode |
| **[cats_jpeg.h](include/cats_jpeg.h)** | MPL-2.0 | 3481 | JPEG decode/encode | ✅ decode + encode |
| **[cats_gif.h](include/cats_gif.h)** | MPL-2.0 | 1281 | GIF decode/encode (fixed 3-3-2 palette) | ✅ decode + encode |
| **[cats_bmp.h](include/cats_bmp.h)** | MPL-2.0 | 3301 | BMP decode/encode | ✅ decode + encode |
| **[cats_tga.h](include/cats_tga.h)** | MPL-2.0 | 489 | TGA decode/encode | ✅ decode + encode |
| **[cats_tiff.h](include/cats_tiff.h)** | MPL-2.0 | 1744 | TIFF decode/encode (raw, PackBits, LZW) | ✅ decode + encode |
| **[cats_pnm.h](include/cats_pnm.h)** | MPL-2.0 | 392 | PNM (PGM/PPM) decode/encode | ✅ decode + encode |
| **[cats_qoi.h](include/cats_qoi.h)** | MPL-2.0 | 516 | [QOI](https://qoiformat.org/) decode/encode | ✅ decode + encode |
| **[cats_webp.h](include/cats_webp.h)** | MPL-2.0 | 277 | WebP via cats_vpx.h | ✅ still VP8L decode, lossy VP8 encode |
| **[cats_jxl.h](include/cats_jxl.h)** | MPL-2.0 + BSD-2/3 | 31493 | JPEG XL lossless encode, decode (Modular with noise/splines, VarDCT incl. AFV/EPF/patches/noise/splines, alpha, JPEG transcodes) | ✅ encode + decode |
| **[cats_dds.h](include/cats_dds.h)** | MPL-2.0 | 1537 | DDS 2D textures: BGRA8, BC1-5, BC7 | ✅ decode base mip level, encode BGRA8 |
| **[cats_hdr.h](include/cats_hdr.h)** | MPL-2.0 | 3103 | Radiance RGBE (.hdr) and OpenEXR; common API tone-maps to 8-bit sRGB (gdk-pixbuf `hdr`/`exr` loaders) | ✅ decode + encode |
| **[cats_avif.h](include/cats_avif.h)** | MPL-2.0 | 821 | AVIF stills: ISOBMFF/HEIF parsing, alpha item, grids, clap/irot/imir, matrix/range handling (gdk-pixbuf `avif` loader) | ✅ decode |

## 🎶 audio
| library | license | LoC | description | common API |
| --- |:---:|:---:| --- |:---:|
| **[cats_wav.h](include/cats_wav.h)** | MPL-2.0 | 9087 | WAV: PCM 8-32 bit, float, A-law/µ-law/ADPCM | ✅ decode + encode |
| **[cats_flac.h](include/cats_flac.h)** | MPL-2.0 | 11309 | FLAC decode/encode | ✅ decode + encode |
| **[cats_alac.h](include/cats_alac.h)** | MPL-2.0 | 2940 | Apple Lossless in M4A | ✅ decode + encode |
| **[cats_wavpack.h](include/cats_wavpack.h)** | MPL-2.0 | 3327 | WavPack lossless/hybrid/DSD | ✅ decode + encode |
| **[cats_tta.h](include/cats_tta.h)** | MPL-2.0 | 807 | TTA lossless | ✅ decode + encode |
| **[cats_ape.h](include/cats_ape.h)** | MPL-2.0 | 981 | Monkey's Audio (.ape 3.98/3.99, all levels) | ✅ decode only |
| **[cats_caf.h](include/cats_caf.h)** | MPL-2.0 | 1336 | Core Audio Format PCM | ✅ decode + encode |
| **[cats_qoa.h](include/cats_qoa.h)** | MPL-2.0 | 539 | [QOA](https://qoaformat.org/) decode/encode | ✅ decode + encode |
| **[cats_aac.h](include/cats_aac.h)** | MPL-2.0 | 7313 | AAC-LC in ADTS and unfragmented M4A | ✅ decode + encode |
| **[cats_mpeg_audio.h](include/cats_mpeg_audio.h)** | MPL-2.0 | 4665 | MPEG Audio Layer I/II/III decode, MP3 encode with Xing/Info metadata | ✅ decode + encode |
| **[cats_vorbis.h](include/cats_vorbis.h)** | MPL-2.0 | 2751 | Vorbis I in a single Ogg logical stream | ✅ decode + encode |
| **[cats_ac3.h](include/cats_ac3.h)** | MPL-2.0 | 3106 | Dolby Digital (AC-3 and E-AC-3) | ✅ decode + encode |
| **[cats_dsd.h](include/cats_dsd.h)** | MPL-2.0 | 1657 | DSD (DSF/DFF): DSD→PCM via 128-tap FIR, PCM→DSD via 5th-order 1-bit delta-sigma | ✅ decode + encode |
| **[cats_wma.h](include/cats_wma.h)** | MPL-2.0 | 2679 | WMA Standard v1/v2 encode (ASF) | ✅ encode only |
| **[cats_mdct.h](include/cats_mdct.h)** | MPL-2.0 | 142 | FFT-based MDCT/IMDCT shared by the AAC, AC-3, Vorbis and WMA headers (keep it next to them) | – |
| **[cats_g711.h](include/cats_g711.h)** | MPL-2.0 | 389 | G.711 µ-law/A-law | `UNSUPPORTED` stub |
| **[cats_gsm.h](include/cats_gsm.h)** | MPL-2.0 | 716 | GSM 06.10 full-rate | `UNSUPPORTED` stub |
| **[cats_ima_adpcm.h](include/cats_ima_adpcm.h)** | MPL-2.0 | 2259 | IMA ADPCM, G.722, G.726 | `UNSUPPORTED` stub |
| **[cats_dts.h](include/cats_dts.h)** | MPL-2.0 | 11113 | DTS Coherent Acoustics core encode | `UNSUPPORTED` stub |
| **[cats_opus.h](include/cats_opus.h)** | MPL-2.0 + MIT | 24152 | Opus (CELT/SILK) | `UNSUPPORTED` stub |
| **[cats_speex.h](include/cats_speex.h)** | MPL-2.0 + BSD-3 | 19735 | Speex | `UNSUPPORTED` stub |

### Bit-perfect playback with lmplayer
Select a `hw:` device in the sound menu (or set `LMPLAYER_ALSA_DEVICE=hw:0,0`) and leave the volume at 100%. Lossless files then reach the converter unchanged, at their own sample rate, as 32, 24 or 16-bit PCM, and the status line says `bit-perfect`. `default` goes through the sound server, which may convert. When a conversion is unavoidable, `lmaudio.h` uses a 192-tap windowed-sinc resampler (stop band about -120 dB) and TPDF dither.

DSD files (DSF, uncompressed DSDIFF) are converted to 24-bit PCM, or sent untouched as DoP (DSD over PCM): switch it on with the `D` key, the context menu or `LMPLAYER_DOP=1`. DoP needs a converter that understands it, a `hw:` device that runs at 1/16 of the DSD rate (DSD64: 176.4 kHz, DSD128: 352.8 kHz, DSD256: 705.6 kHz) with 24 or 32-bit samples, and the volume at 100%; otherwise lmplayer falls back to PCM and says so. A converter without DoP support plays the DoP signal as faint noise. In your own code use `cats_dsd_dop_read()` for DoP words and `cats_dsd_stream_*` for piecewise PCM.

## 🎥 video
The top comment of each header describes the native API. Y4M, HuffYUV, Ut Video, H.264 and QuickTime Animation expose the common video API.

The H.264 (`cats_avc.h`), HEVC and VP9 decoders can use several threads ([cats_thread.h](include/cats_thread.h), POSIX threads or Win32): define `CATS_THREADS` before including them, link with `-pthread` and call `cats_avc_set_threads()`, `chd_set_threads()` or `cats_vp9d_set_threads()` before the first picture. H.264 and HEVC decode pictures in parallel, so with n threads a picture may come out up to n - 1 calls later; VP9 works inside each frame and adds no delay. Without `CATS_THREADS` nothing changes.

| library | license | LoC | description |
| --- |:---:|:---:| --- |
| **[cats_h264.h](include/cats_h264.h)** | MPL-2.0 | 10546 | H.264/AVC Annex B encode/decode |
| **[cats_hevc.h](include/cats_hevc.h)** | MPL-2.0 | 13215 | H.265/HEVC Main/Main10 encoder and decoder (I/P/B pictures, WPP, SAO; no tiles) |
| **[cats_av1.h](include/cats_av1.h)** | MPL-2.0 + BSD-2/MIT | 38229 | AV1 encode + AV1 intra-frame decoder (still images, IntraBC, film grain; bit-exact with dav1d; used by cats_avif.h) |
| **[cats_vpx.h](include/cats_vpx.h)** | MPL-2.0 | 12332 | VP8/VP9 and WebP encoders, VP9 decoder |
| **[cats_theoradec.h](include/cats_theoradec.h)** | MPL-2.0 | 1172 | Theora I decoder (intra + inter, 4:2:0/4:2:2/4:4:4, loop filter); bit-exact against libtheoradec; ABI shim `libs/theoradec.c` → `libtheoradec.so.1` | decode |
| **[cats_visual.h](include/cats_visual.h)** | MPL-2.0 | 520 | libvisual-style audio visualiser (oscilloscope/spectrum/lissajous/waterfall) with `cats_visual_render_y4m()` | – |
| **[cats_theoraenc.h](include/cats_theoraenc.h)** | MPL-2.0 + BSD-3 | 1197 | Theora I encoder (keyframes + half-pel motion compensated frames, scene-cut keyframes, standard VP3 setup, quality or per-frame bitrate fit; 4:2:0/4:2:2/4:4:4); ABI shims `libtheoraenc.so.1` and legacy `libtheora.so.0` in `libs/` | encode |
| **[cats_theora.h](include/cats_theora.h)** | MPL-2.0 + BSD-3 | 513 | Theora |
| **[cats_mpeg_video.h](include/cats_mpeg_video.h)** | MPL-2.0 | 5437 | MPEG video and VC-1 (see the header for the supported profiles) |
| **[cats_prores.h](include/cats_prores.h)** | MPL-2.0 | 2346 | ProRes 4:2:2 / 4:4:4 encoder |
| **[cats_dnx.h](include/cats_dnx.h)** | MPL-2.0 | 3385 | DNxHD / DNxHR |
| **[cats_apv.h](include/cats_apv.h)** | MPL-2.0 | 1778 | APV (RFC 9924) encoder |
| **[cats_ffv1.h](include/cats_ffv1.h)** | MPL-2.0 | 2286 | FFV1 v3 (RFC 9043) |
| **[cats_huffyuv.h](include/cats_huffyuv.h)** | MPL-2.0 | 1516 | HuffYUV / FFVHUFF |
| **[cats_utvideo.h](include/cats_utvideo.h)** | MPL-2.0 | 1481 | Ut Video |
| **[cats_qtrle.h](include/cats_qtrle.h)** | MPL-2.0 | 1133 | QuickTime Animation (RLE) |
| **[cats_y4m.h](include/cats_y4m.h)** | MPL-2.0 | 860 | YUV4MPEG2 reader/writer |

## 🔌 libs: ffmpeg-style libraries

The `libs/` build provides static archives for libavutil, libavcodec, libavformat, libavdevice, libavfilter, libavresample, libpostproc, libswscale and libswresample. Their `.so` link names, the standalone codec names and `libmpg123.so` resolve to one shared object with SONAME `libcats_media.so.2`. Applications linking more than one alias load one copy of the CATS implementation. Rebuild applications linked against `libcats_media.so.1` when moving to this release, which adds fields to the public libav structures.

```sh
make libs
cc app.c -Ilibs/include -Llibs/build -Wl,-rpath,"$PWD/libs/build" -lavformat -lavcodec -lavutil
```

For static linking, pass the `.a` files directly in dependency order and add `-lm`. When installing, set the application's runtime library search path to the installed `cats-libav` directory.

```c
#include <libavformat/avformat.h>           // the usual names: avformat_open_input(), avcodec_send_packet(), ...
```

- The libraries in `cats-libav` provide source compatibility. Recompile applications against these headers and their CATS structure layouts and enum values. The private libpostproc 52 and libavresample 1 builds described below also serve existing Berry Linux binaries.
- Covers the send/receive model for images and audio: `avcodec_find_{en,de}coder`, `avcodec_open2`, `avcodec_send_packet/receive_frame`, `avcodec_send_frame/receive_packet`, `AVFrame`/`AVPacket`, `avformat_open_input`, `av_find_best_stream`, `av_read_frame`, `avformat_alloc_output_context2`, `av_write_frame`, `av_rescale_q`, ...
- **Buffered standalone image and audio formats** retain whole-stream semantics: a file is one packet. Decoders return one RGBA frame (images) or one frame holding all samples (audio, `S16` for ≤16-bit sources, otherwise `S32`). Image encoders take one frame; audio encoders collect frames and emit the file on `avcodec_send_frame(ctx, NULL)`.
- Pixel formats: RGBA, BGRA, RGB24, BGR24, GRAY8. Sample formats: U8, S16, S32, FLT and DBL. The resamplers also accept their planar variants.
- `libswscale` provides scaling and conversion for packed pixels. `libswresample` and `libavresample` share a linear resampler for packed and planar samples.
- For `libavresample`, include `<libavresample/avresample.h>` and set the input and output channel layouts, sample rates and sample formats with `av_opt_set_int` before calling `avresample_open`. `avresample_convert` queues excess output, `avresample_read` drains it, and NULL input flushes the interpolation tail. For static linking use `-lavresample -lswresample -lavutil -lm`. Custom channel matrices, input channel maps and sample-count compensation are supported. Set `force_resampling` before opening to enable compensation for equal sample rates.
- On Berry Linux the runtime RPM supplies `/usr/lib64/cats-avresample/libavresample.so.1` with the `LIBAVRESAMPLE_1` symbols and an option class recognized by the system `libavutil.so.52`. Select it per application with `LD_LIBRARY_PATH=/usr/lib64/cats-avresample`. Rate conversion defaults to a polyphase Kaiser-windowed sinc filter. The ABI supports `filter_size`, `phase_shift` (0–12), `linear_interp`, `cutoff`/`resample_cutoff`, `filter_type` and `kaiser_beta`. Set `filter_size=0` for linear rate conversion. With the CATS source API, set `filter_size` to enable filtering. Dithering and the legacy internal numeric format and mixing precision options are pending.
- `libpostproc` processes 8-bit planar YUV 4:2:0, 4:2:2, 4:1:1 and 4:4:4. It supports horizontal and vertical deblocking, deringing, automatic level adjustment and linear blend, linear interpolation, cubic interpolation, median, FFmpeg-style and five-tap low-pass deinterlacing. These filters use CATS algorithms. See `pp_help` for supported modes and options.
- On Berry Linux the runtime RPM also provides `/usr/lib64/cats-postproc/libpostproc.so.52` with versioned `LIBPOSTPROC_52` exports. Select it per application with `LD_LIBRARY_PATH=/usr/lib64/cats-postproc /usr/bin/ffmpeg -i input.mp4 -vf pp=md output.mp4`. See `pp_help` for available modes. Temporal noise reduction and the alternate deblocking modes remain outside this subset.
- Seekable RIFF and RF64 with signed 16-bit little-endian PCM expose sample-aligned packets of up to 32 KiB with sample timestamps and seek support. Select the `wav` demuxer explicitly with a forward-only AVIO callback for packetized input. Other WAV codecs still use the buffered decoder when auto-detected. The `cats-ffprobe` command reads local PCM WAV metadata without decoding the audio.
- MP4 input exposes AVC and AAC streams with per-sample packets, positions, PTS/DTS and codec configuration. Seekable inputs read metadata and packets on demand, including files with 64-bit chunk offsets. Local fragmented MP4 also reads its track-fragment sample tables from a complete file. Non-seekable inputs still use a buffered file image. Use `av_seek_frame` to seek to a sync sample. AAC-LC decodes immediately. AVC uses the native decoder and emits pictures in display order when the next closed GOP starts or when the caller drains the decoder. Packet decoding supports the AVC subset implemented by CATS and callers must handle `EAGAIN` and send a NULL packet at end of stream. Edit lists support a unit-rate media segment with an optional leading empty segment.
- MP4 output writes H.264 and AAC packets to seekable files, with codec configuration, timestamps and 64-bit sample offsets. Copy each input stream's codec parameters and time base before writing the header and finish with `av_write_trailer()`. The `cats-ffmpeg -i input.mp4 -map 0 -c copy output.mp4` command remultiplexes these tracks without decoding. It accepts explicit stream maps and writes a regular MP4 from regular or fragmented inputs. Stream copy does not preserve container tags, subtitles or chapters.
- Use `avio_alloc_context` with a caller-owned buffer and callbacks to demux and mux through memory or a custom stream. Network protocols remain outside this subset.
- `libavfilter` connects a `buffer` or `abuffer` to a frame sink through a comma-separated filter chain. Video filters support packed pixels with `scale`, `crop`, `hflip`, `vflip` and `format`. Audio filters support `volume`, `aformat` and `aresample` for packed and planar samples. Filter links in this build have a single input and output per processing stage. For static linking use `-lavfilter -lswscale -lswresample -lavutil -lm`.
- `libavdevice` lists and opens ALSA devices for S16 PCM capture and playback. Call `avdevice_register_all()` before selecting `alsa` through `av_find_input_format()` or `av_guess_format()`. Capture accepts `sample_rate` and `channels` dictionary options and emits timestamped raw PCM packets. Playback accepts an interleaved S16 PCM stream. Static applications also link `-lasound`. Use `WITH_ALSA=0` to build without ALSA, or the `null` PCM to test without hardware.
- `make -C libs test` exercises demuxing, encoding and decoding, including exact MP3 sample counts and bit-exact lossless round trips. MP4 tests cover B-frame GOPs, a sparse file with 64-bit chunk offsets beyond 4 GiB, and interleaved fragments generated from `h264-aac-remux.mp4` using Berry Linux FFmpeg with `-map 0 -c copy -movflags empty_moov+frag_keyframe -frag_duration 200000`.
- The runtime RPM provides `/usr/lib64/cats-avdevice/libavdevice.so.55`. Select it per application with `LD_LIBRARY_PATH=/usr/lib64/cats-avdevice`. This build registers ALSA capture and playback with the system libavformat 55 and uses the same PCM engine as the CATS source API. Other FFmpeg 2.2 devices, including video capture and display, need their original libavdevice. Building the adapter requires the matching FFmpeg 2.2 headers and ABI libraries. Use `rpmbuild --without legacy_avdevice` to omit the adapter.
- The RPMs install the libav compatibility libraries under `/usr/lib64/cats-libav` and compatibility headers under `/usr/include/cats-libav`.

## Digital Negative RAW preview

`cats_dng_image_decode` demosaics rectangular Bayer and 6×6 X-Trans DNG
files with 8–16-bit samples in TIFF strips or tiles. It linearizes the stored
samples, applies the black-level pattern and row/column offsets, and uses the
white level and as-shot neutral values. The RGBA8 preview follows the active
area, default crop, and orientation. The TIFF storage decoders handle
uncompressed, PackBits, LZW, Deflate, and lossless JPEG input. Packed samples
use predictor 1. Embedded ForwardMatrix or ColorMatrix tags supply the camera
color transform for the preview. The decoder interpolates the first two
recognized calibration illuminants in reciprocal temperature, uses the
as-shot white balance, and applies the optional matching camera calibration
and analog gains. Advanced DNG profile adjustments remain outside this path.
DNG is registered with the CATS shared API, libavcodec, GdkPixbuf, and GStreamer.

`cats_raw_image_decode` (`cats_raw.h`) opens proprietary camera RAW files (Canon CR2/CR3, Nikon NEF,
Sony ARW, Olympus ORF, Panasonic RW2, Pentax PEF, Fujifilm RAF and other TIFF-based files) by decoding the
largest embedded JPEG preview; the sensor data itself is not demosaiced. It is registered as the `raw`
GdkPixbuf format and the `rawdec` GStreamer element.

## HEVC intra and HEIC still images

`cats_hevc_image_decode` returns the first Annex-B HEVC intra picture as RGBA8.
The planar API also accepts an `hvcC` record with length-prefixed NAL units and
returns cropped luma and chroma geometry with 8–12-bit samples.
`cats_heic_image_decode` reads coded items, derived grids, auxiliary alpha,
`nclx` matrix and range, and crop, rotation, and mirror properties.
GdkPixbuf exposes HEIC as a built-in image loader.
The CATS libavformat adapter recognizes `hvc1` and `hev1` MP4 tracks and passes
each intra access unit to libavcodec. Inter prediction, coded HEVC tiles, and
HEIC sequences remain outside this decoder's coverage.

## Standalone shared codecs

The shared build exposes the supported CATS codecs through `libcats_<codec>.so` aliases of the same shared object. Applications include `libcats/codec.h` and call `cats_shared_<codec>_decode` or `cats_shared_<codec>_encode`. These functions use the header-only API's data types, error codes and free helpers. A codec with only one direction implemented returns `CATS_ERR_UNSUPPORTED` for the other direction. See `libs/include/libcats/codecs.def` for the built codec list.

```sh
cc app.c -Iinclude -Ilibs/include -Llibs/build -Wl,-rpath,"$PWD/libs/build" \
  -lcats_png -lcats_mp3 -lcats_h264_mp4
```

For example, `cats_shared_png_decode(data, size, &image)` returns a `cats_image` that the caller releases with `cats_image_free(&image)`. The standalone `libcats_*.so` libraries expose the CATS API. The system ABI libraries listed in the RPM section serve applications linked against Ogg, PNG, TIFF and Vorbis.

## FDK AAC compatibility on Berry Linux

The runtime RPM installs `libfdk-aac.so.2` under `/usr/lib64/cats-fdk-aac`. Select it per application with `LD_LIBRARY_PATH=/usr/lib64/cats-fdk-aac`. The adapter implements mono and stereo AAC-LC with raw access units, ADTS, LATM MCP1 and LOAS. Its streaming encoder supports constant bitrate and exposes FDK encoder and decoder entry points. HE-AAC, AAC-LD/ELD, VBR, adjustable encoder bandwidth and the complete FDK parameter set are outside this build. The build uses the FDK AAC 2.0.3 ABI declarations in `libs/include/fdk-aac`. Use `rpmbuild --without fdk_aac` to build the other packages without them.

## PNG 1.2 screenshot and libsndfile WAV compatibility on Berry Linux

The runtime RPM installs `libpng12.so.0` under `/usr/lib64/cats-png12`. DOSBox can select it using `LD_LIBRARY_PATH=/usr/lib64/cats-png12 dosbox`. It buffers 8-bit indexed, RGB and RGBA screenshots until the final row and writes them with the CATS PNG compressor. The compatibility library also exports the `PNG12_0` symbols used by WPS Office's Qt4. PNG reading and writes using custom I/O, metadata, or additional image formats use libpng 1.6. Building the adapter requires the `libpng16` pkg-config module and its development headers.

The runtime RPM installs `libsndfile.so.1` under `/usr/lib64/cats-sndfile`. The PipeWire filter-chain plugin can use it to open, seek and read floating-point samples from local WAV and RF64 impulse responses. It uses the CATS WAV scanner and supports integer PCM, IEEE floating point, A-law and mu-law from 8 to 192 kHz, up to eight channels and 1 GiB per file. Nonfinite samples are replaced with zero. Writing, virtual I/O, other containers and the remaining libsndfile API require the distribution library.

The build uses the libpng 1.2.57 and libsndfile 1.2.2 ABI declarations in `libs/include`. Use `rpmbuild --without png12 --without sndfile` to build without these two adapters.

## JPEG 2000

`include/cats_jpeg2000.h` is an MPL-2.0, include-only JPEG 2000 Part 1 codec.
`cats_j2k_encode`, `cats_j2k_encode_jp2`, and `cats_j2k_decode` work with
interleaved samples at up to 16 bits. Existing `cats_jpeg.h` users keep the
JPEG 2000 encoder declarations through that header.

The decoder supports reversible 5/3 and irreversible 9/7, one quality layer,
and a single precinct per component and resolution. It accepts LRCP, RLCP and RPCL
packet ordering for these streams. The `cats_image` interface converts output
to RGBA8. `cats-ffmpeg` reads JP2 and raw J2K and writes lossless JP2 or J2K
from the output extension. `cats-ffprobe` identifies both as `jpeg2000`, and
the GdkPixbuf adapter loads both and saves JP2.

Use `cats_htj2k_encode` to write a raw HTJ2K codestream with explicit tile and
code-block sizes. The same `cats_j2k_decode` entry point reads Part 1 and
HTJ2K cleanup blocks.

## OpenH264 and OpenJPH on Berry Linux

The RPM supplies `libopenh264.so.8` and `libopenjph.so.0.25` for applications
such as Fedora 44's libheif. The development RPM includes the matching headers,
pkg-config files and the OpenJPH CMake package. Use `--without openh264` or
`--without openjph` in rpmbuild to omit either provider.

The OpenH264 2.6 adapter uses the CATS AVC decoder and H.264 encoder. It encodes
progressive 8-bit I420 with a single spatial and temporal layer, IDR and
P pictures, and CAVLC or CABAC according to the selected profile. Applications
that need OpenH264's SVC modes, parser-only API, error concealment, encoder
frame skipping or its full rate-control behavior require the upstream codec.

The OpenJPH 0.25 adapter uses the CATS JPEG 2000 implementation, including
native Part 15 HTJ2K cleanup blocks. It has no external codec dependency.
The adapter exposes the codestream and memory I/O methods used by libheif.
Its encoder accepts one to four equally sized, unsigned components with a
shared bit depth and one quality layer. HT refinement passes and external
packet headers are outside the supported decoding profile.

## LAME compatibility on Berry Linux

The runtime RPM installs `libmp3lame.so.0` under `/usr/lib64/cats-lame`.
It uses the native CATS Layer III encoder and the MP3-writing ABI used by
libsndfile. It streams mono or stereo integer and floating-point PCM in CBR,
ABR or VBR mode at the nine MPEG sample rates from 8 to 48 kHz. It includes
ID3v1 and UTF-8 ID3v2.4 metadata and writes Xing/Info seek and gapless fields.
The encoder disables the bit reservoir by default for compatibility with
readers that seek directly to an MP3 frame.
Some players, including the distribution's FFmpeg 2.2, omit gapless trimming
when they encounter the CATS encoder identifier. Resampling and LAME's
additional encoder, decoder and tagging APIs require a separate library.
Set `LD_LIBRARY_PATH=/usr/lib64/cats-lame` for the process using this ABI.
The devel RPM installs `lame/lame.h` under `/usr/include/cats-libav`.

## Opus compatibility on Berry Linux

The RPM installs `libopus.so.0` under `/usr/lib64/cats-opus`. The library
uses the native CATS CELT encoder and native CELT/SILK decoders without a
runtime dependency on the distribution Opus library. The ABI provides
48 kHz integer and float single-stream and multistream entry points, with
up to eight channels. The encoder writes CELT packets. The decoder handles
the native decoder's supported CELT and SILK modes. Hybrid Opus, high-rate
long CELT frames, packet loss concealment, FEC, and other sample rates
require the distribution library. To select CATS for a process working
with supported streams, set `LD_LIBRARY_PATH=/usr/lib64/cats-opus`.
The devel RPM installs headers in `/usr/include/cats-libav/opus`.

## GIFLIB compatibility on Berry Linux

The runtime RPM installs `libgif.so.7` in `/usr/lib64/cats-giflib`. Select it
per application with `LD_LIBRARY_PATH=/usr/lib64/cats-giflib`. It implements the
callback-based GIF reader used by Imlib2, plus the GIF reader and writer used
by Leptonica. Sequential and interlaced images, local and global palettes,
and GIF extension blocks are supported. Frame raster decoding and compression
use CATS GIF LZW. GIFLIB file-handle entry points and utility routines outside
this subset require the distribution library. The build uses `libs/include/gif_lib.h`. Use `rpmbuild --without giflib`
to build without this adapter.

## mpg123 file playback

Include `<mpg123.h>` from the CATS headers and link with `-lmpg123` through the CATS library directory. The runtime RPM installs `libmpg123.so.0` under `/usr/lib64/cats-mpg123`. Select it for an existing application with `LD_LIBRARY_PATH=/usr/lib64/cats-mpg123`. This build supports the libsndfile MPEG reader through file and callback input, signed 16-bit and float PCM, sample-accurate seeking and ID3v1 tags. On open it buffers up to 256 MiB of compressed input and up to 256 million decoded samples. ID3v2 metadata, feed mode, resampling, and the other libraries from `mpg123-libs` still require the distribution packages.

## GdkPixbuf compatibility on Berry Linux

The optional GIO/GModule, Cairo and libxml2 build provides `libgdk_pixbuf-2.0.so.0` and the `-lgdk_pixbuf-2.0` link name. The libraries and development headers install under `cats-libav/` alongside the FFmpeg compatibility libraries. Link applications with `-lgdk_pixbuf-2.0` and the flags from `pkg-config --cflags --libs gio-2.0`. To build without this library, use `make -C libs WITH_GDK_PIXBUF=0`.

The built-in loaders also read and write Windows ICO/CUR (PNG payloads and 1/4/8/24/32-bit DIB payloads with AND masks; the largest entry is loaded, saving writes one PNG-compressed entry of up to 256x256).

The built-in SVG/SVGZ loader uses the standalone [cats_svg.h](include/cats_svg.h) renderer with Cairo and libxml2. `make lpdf` builds the optional `lpdf` PDF viewer (cairo-based [cats_pdf.h](include/cats_pdf.h)) for verification; it is not part of `make all`, `make test` or the RPM. It renders paths, geometric shapes, local references, linear and radial gradients, repeating fill and stroke patterns, vertex markers on paths, lines and polygons, clipping, luminance masks, `<style>` CSS (type, class, id and attribute selectors with descendant/child combinators), basic text (`text`, `tspan`, `textPath`, font family/size/weight and `text-anchor`) and filters (`feGaussianBlur`, `feOffset`, `feFlood`, `feColorMatrix`, `feMerge`, `feBlend`, `feComposite`, `feDropShadow`, `feComponentTransfer`) and base64-embedded PNG images. Other filter primitives and external images are outside the current renderer's coverage; a standard SVG loader supplied through the module cache can cover these documents.

Built-in JPEG and PNG still-image loaders expose embedded orientation and density options and base64-encoded ICC profiles. TIFF exposes IFD0 orientation and resolution. JPEG XL exposes an embedded RGB profile when the decoded samples use that profile. Loading at a requested size preserves these options for applications that apply orientation or manage color.

Scaling and compositing share the nearest, tile-coverage, bilinear and hyper interpolation paths. The filtered modes interpolate premultiplied color to avoid halos around transparent pixels. The sampling rounds intermediate values differently from the stock GdkPixbuf pixops implementation.

The compatibility library provides GIF, APNG, JPEG XL and lossless WebP animation playback and frame iteration, still images, GdkPixbufLoader signals and format discovery, and synchronous and asynchronous GIO stream operations. The built-in decoders buffer image data and publish pixels when the loader closes. External incremental loaders can publish updates as they receive chunks.

To add formats, use a standard `loaders.cache` generated by `gdk-pixbuf-query-loaders`. The library reads `$LIBDIR/gdk-pixbuf-2.0/2.10.0/loaders.cache` by default. Use `GDK_PIXBUF_MODULE_FILE` for a different cache or call `gdk_pixbuf_init_modules()` with the directory containing one. External modules use the GdkPixbuf 2.x loader vtable and must be marked thread-safe. Available external formats depend on the modules shipped on the target system.

To try the installed compatibility library with an existing application on 64-bit Berry Linux:

```sh
env LD_LIBRARY_PATH="/usr/lib64/cats-libav${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" application
```

Built-in APNG playback supports subframes, blend and disposal. Built-in animated WebP supports VP8L replacement frames with no disposal. Formats and WebP modes beyond that support need an external loader that exposes animation frames. Compare the formats and image corpus used by your applications before substituting the library for the system GdkPixbuf package.

The native JPEG XL function `cats_jxl_read_icc` extracts the original embedded
profile from a codestream or container. The private libjxl ABI returns that
profile through the original-profile query and through the data-profile query
for non-XYB images. XYB decoding uses the existing sRGB output conversion.

The JPEG XL compatibility API reports the encoded bit depths, channel count,
and metadata and names for extra channels from the codestream. This includes
alpha channels whose samples are all opaque. It decodes JPEG XL animations
and reports frame durations, names and loop counts. GdkPixbuf uses the same
decoder for frame iteration. The decoder composites cropped and blended Modular
frames in the original color profile, as well as XYB Modular and VarDCT frames
with an sRGB color encoding. These paths support RGB and grayscale with one
optional alpha channel. Other XYB color encodings and multiple extra channels
require the system decoder for compositing.

On Berry Linux the runtime RPM replaces the distribution libjxl package.

## GStreamer file pipeline API

The private `libgstreamer-1.0.so.0` supports a subset of the GStreamer 1.x API for
applications that construct linear local-file pipelines. Use `gst_parse_launch()`
or construct and link the elements directly. The library supports `filesrc`,
`filesink`, `fakesink`, `identity`, `pngdec`/`pngenc`, `jpegdec`/`jpegenc`,
`wavparse`/`wavenc`, `flacdec`/`flacenc`, `bmpdec`/`bmpenc`, `gifdec`/`gifenc`, `tiffdec`/`tiffenc`,
`webpdec`/`webpenc`, `pnmdec`/`pnmenc`, `tgadec`/`tgaenc`, `jp2kdecimage`/`jp2kenc`,
`wavpackparse`/`wavpackenc`, `vorbisdec`/`vorbisenc`, `mpg123audiodec`/`lamemp3enc`, `faad`/`avenc_aac`,
`alacdec`/`avenc_alac` and `ttadec`/`ttaenc` (each pair maps to the CATS codec of the same format). Entering PLAYING processes the
file synchronously and posts EOS or ERROR on the bus.
The file pipelines also accept `heifdec` for HEIC and
`avdec_h264`, `avdec_h265`, `avdec_huffyuv`, `avdec_utvideo`, and `avdec_qtrle` for
video. `avdec_h265` supports Annex-B streams and MP4 tracks containing
only intra pictures with a fixed frame size and rate. Use `y4menc ! filesink` to write decoded video as YUV4MPEG2. The bus supports polling,
GLib main-loop watches, and synchronous handlers. Messages can carry typed
structures, including application messages and diagnostic details. Tag messages
carry tag lists with typed values, including dates and timestamps. Image and
attachment tags can carry samples with a byte buffer and typed caps. The bus
also reports state changes and supports context, buffering, progress, TOC and
property notifications. Berry Linux's `gst-launch-1.0` works with the supported
file chains when run with the CATS library on its loader path.

For development, use the `<gst/gst.h>` header from the `cats-libav` include
directory and link against `-L/usr/lib64/cats-gstreamer -lgstreamer-1.0` with
the flags from `pkg-config --cflags --libs gobject-2.0`. To select the
compatibility library for an application, use `/usr/lib64/cats-gstreamer` in
`LD_LIBRARY_PATH`. Existing binaries
can use this library when all of their GStreamer calls and elements are in the
supported subset. Plugin binaries, dynamic pads, playback, capture, streaming
and caps negotiation require the system GStreamer libraries.

## FLAC and FLAC++ compatibility

The CATS frame codec is in `include/cats_flac.h`. The CATS FLAC adapter
handles metadata validation, object editing, serialization and parsing.
The C++ encoder and decoder classes use the C adapter for stream and file I/O.

Use `flac-devel` to build applications against the system ABI.
The RPM and `make -C libs install` place the libraries under `cats-flac/` and the compatibility headers under
`cats-libav/`. You can select that private build for an existing application
with `LD_LIBRARY_PATH`.

The CATS frame codec reads and writes native FLAC and Ogg FLAC using file or
stream callbacks. Chained decoding supports link-by-link playback, reporting
link lengths and seeking across links. Ogg seeks scan forward within the
selected link. Decoder callbacks expose the encoded constant, verbatim,
fixed and LPC subframes, including warmup samples, coefficients, residuals
and Rice parameters.

The compatibility libraries also support CRC and optional MD5 checks,
encoder verification and the FLAC metadata API. Compression presets use
the CATS encoder's coding modes and a single encoding thread.

`libFLAC.so.14` is a single C file, `libs/flac.c` (format, metadata objects,
stream codec adapter, and metadata level 0/1/2 file editing). `libFLAC++.so.11`
is only a thin C++ shim (`flacxx-*.cpp`) because the FLAC++ ABI is C++ classes.
No Xiph source remains: the public headers under `libs/include/FLAC*` are
interface-only declarations released under MPL-2.0.

## 🛠 cats-ffmpeg

An ffmpeg-like tool using only the common API (`cats-ffmpeg.c`).

```
make
./build/cats-ffmpeg -y -i input.png output.jpg -q 90
./build/cats-ffmpeg -y -i input.wav -ar 22050 -ac 1 output.flac
./build/cats-ffmpeg -y -i input.png -vf scale=320:-1,hflip small.png
./build/cats-ffmpeg -y -i input.wav -af volume=0.5,aresample=22050 output.wav
./build/cats-ffmpeg -y -i input.wav -c:a libmp3lame -b:a 128k output.mp3
./build/cats-ffmpeg -y -i input.wav -c:a aac -b:a 128k output.m4a
./build/cats-ffmpeg -y -i input.ac3 output.wav
./build/cats-ffmpeg -y -i input.y4m -c:v h264 output.mp4
./build/cats-ffmpeg -y -i input.mov output.y4m
./build/cats-ffmpeg -i input.flac        # print info
./build/cats-ffmpeg -formats
```

The input format is detected from the content (TGA by extension only). M4A output defaults to ALAC. Select `-c:a aac` to write AAC-LC in M4A and use an `.aac` output for ADTS. The libavcodec AAC encoder produces ADTS. The `libmp3lame` and `libvorbis` encoder names select the bundled CATS implementations.

Video conversion covers Y4M, HuffYUV and Ut Video in AVI, QuickTime Animation in MOV, the bundled H.264 subset in Annex B and MP4, and VP8 output in IVF. H.264 encoding writes a single video track in 8-bit 4:2:0. MP4 decoding accepts the native CATS MP4 layout. Annex B input uses a 25 fps default. QuickTime Animation conversion supports a single video track at a constant frame rate. See `-formats` for available codecs.

## 📦 RPM

```
make rpm      # also: make srpm
```

| package | contents |
| --- | --- |
| `cats-codec` | `cats-ffmpeg`, `cats-ffprobe`, `cats-ffplay`, shared CATS codecs, and private compatibility libraries |
| `cats-codec-devel` | Single-header codecs, compatibility headers, static libraries and shared-library linker names |

The runtime RPM replaces the Berry Linux libraries declared in
`cats-codec.spec`, including libjxl and GdkPixbuf. It also ships the
`cats-*` commands and the libraries under the private subdirectories.
Select the FFmpeg command names for a shell or script by putting
`/usr/libexec/cats-codec` first in its `PATH`.

```sh
env PATH="/usr/libexec/cats-codec:$PATH" ffprobe -show_streams input.mp4
```
The CATS `ffprobe` can report stream and format
metadata for local inputs supported by the CATS decoders. It supports
`-show_entries`, `-show_streams`, `-show_format`, `-select_streams` and the
default, JSON and CSV output formats. It reads H.264 and AAC track metadata
directly from MP4, including fragmented files. Seekable MP4 inputs are
probed without reading the media payload. Other standalone formats use
the decoder to collect fields for one stream.

`ffplay` plays local files or standard input with the CATS decoders and system
SDL2. It reads packets as needed from seekable local H.264/AAC MP4, including
fragmented MP4, and signed 16-bit RIFF/RF64 audio. It presents frames by timestamp
and seeks directly to the requested position in PCM WAV files. Audio is
fed through a short SDL queue. H.264 decoding buffers the current GOP.
Other local formats and standard input retain the buffered playback path.
Supported options include
`-autoexit`, `-nodisp`, `-an`, `-vn`, `-ss`, `-t`, `-loop`, `-volume`, `-x`,
`-y`, `-fs` and `-window_title`. Space pauses playback, the left and right
arrows seek by ten seconds, F toggles fullscreen and Q exits. The build uses
`pkg-config sdl2` and the original SDL2 development headers. Network input,
subtitle playback, filtering, and unsupported CATS codecs and containers need
further work. The legacy server tool and FFmpeg shared-library ABIs also remain
outside the current replacement.

The RPM installs the CATS FLAC and Ogg libraries under
`/usr/lib64/cats-flac` and `/usr/lib64/cats-ogg`. Use the corresponding
directory in an application's library search path to select either one.
The CATS build uses the Ogg headers under `libs/include/ogg`. The
`cats-codec-devel` RPM installs the GIFLIB, FDK AAC, libpng 1.2, libsndfile
and Ogg headers under `/usr/include/cats-libav`, with linker names in the
corresponding private library directories.
CATS provides its own PNG, TIFF and Vorbis APIs through the single-header codecs.

`make test` runs during the build (plain `-O2`, no `-ffast-math`). The version is the date in Tokyo time.

## ✅ Tests

- `make test`: round trip through the common API for every codec (lossless = bit exact), all 44 headers in one translation unit, a CLI smoke test.
- `FFMPEG=/path/to/ffmpeg python3 tests/ffmpeg_crosscheck.py`: both directions against a real ffmpeg (cats-ffmpeg writes → ffmpeg reads, and the reverse). Lossless formats must match bit for bit; lossy ones are scored by PSNR/SNR.

## 📜 License

- Project code and the locally written compatibility ABI headers use MPL-2.0 (`LICENSE`). See each file’s `SPDX-License-Identifier` for its terms.
- Bundled MIT/BSD notices are in `licenses/` (AV1, JXL, Theora, Speex, and FilmCraft for Opus/CELT/SILK). Those parts keep their own license.
- Numeric tables fixed by a standard (Huffman/VLC, quantizers, windows) are treated as standard data; the standard is cited in each header.
- G.726 / G.722 are rewritten from the ITU-T block descriptions.
- This is not legal advice or a guarantee: check the licenses yourself before redistributing.
