# Copyright © 2026 Yuichiro Nakada / Project cats-codec
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# SPDX-License-Identifier: MPL-2.0

%global build_date %(TZ=Asia/Tokyo date +%Y%m%d)

# These library ABIs are selected through the application library path.
%global __provides_exclude ^(libgdk_pixbuf-2[.]0[.]so[.]0|libgstreamer-1[.]0[.]so[.]0|libFLAC[.]so[.]14|libFLAC[+][+][.]so[.]11|libogg[.]so[.]0|libpostproc[.]so[.]52|libavresample[.]so[.]1).*$
# Development linker names select the private libraries from this same build.
%global __requires_exclude %{__provides_exclude}

Name:           cats-codec
Version:        %{build_date}
Release:        b19
Summary:        C codecs, FFmpeg-style converter and multimedia compatibility libraries

# Project code is MPL-2.0; a few bundled sections keep their BSD/MIT notices
# (see licenses/ and the notices inside the headers).
License:        MPL-2.0 AND BSD-2-Clause AND BSD-3-Clause AND MIT
URL:            https://github.com/yui0/slibs
# Produced by `make dist-src` / `make rpm`.
Source0:        %{name}-%{version}.tar

BuildRequires:  gcc
BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  pkgconfig(ogg)
BuildRequires:  pkgconfig(alsa)
BuildRequires:  pkgconfig(sdl2) >= 2.0.5
BuildRequires:  pkgconfig(gmodule-no-export-2.0)

%description
cats-codec is a collection of dependency-free C99 single-header codecs
(PNG, JPEG, GIF, BMP, TGA, TIFF, PNM, QOI, WebP, JPEG XL, WAV, FLAC, ALAC,
WavPack, TTA, CAF, QOA, MP3, AAC, AC-3, WMA, Vorbis, Opus, Speex, H.264,
HEVC, AV1, VP8/VP9 and more).  Image and audio codecs share one API:
cats_<codec>_{image,audio}_{decode,encode}.

This package provides FFmpeg-style conversion, probing and playback commands,
shared CATS codecs,
libav, mpg123 and GdkPixbuf compatibility under %{_libdir}/cats-libav,
and GStreamer, FLAC, Ogg, libpostproc 52 and libavresample 1 compatibility libraries in private subdirectories
of %{_libdir}.

%package ffmpeg
Summary:        FFmpeg command names for cats-codec
Requires:       %{name}%{?_isa} = %{version}-%{release}
Conflicts:      ffmpeg
Conflicts:      ffmpeg-free

%description ffmpeg
Install ffmpeg, ffprobe and ffplay as links to the CATS commands.

%package devel
Summary:        Headers and development libraries for cats-codec
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       pkgconfig(gio-2.0)
Provides:       cats-codec-devel = %{version}-%{release}
Provides:       cats-codec-libav-devel = %{version}-%{release}
Provides:       %{name}-static = %{version}-%{release}

%description devel
C99 single-header codecs, static and linker libraries, and compatibility
headers. Codec headers install under %{_includedir}/%{name}. Compatibility
headers and libraries are in the cats-libav include and library directories.


%prep
%autosetup -p1
test -f cats-ffmpeg.c
test -f include/cats_png.h


%build
# Plain -O2: several codecs are bit-exact, so the distribution's
# -ffast-math style flags must not be applied.
%{__make} build/cats-ffmpeg CFLAGS="-std=c99 -O2 -fPIE -Wall -Wno-misleading-indentation -Wno-maybe-uninitialized -Iinclude"
%{__make} -C libs all WITH_ALSA=1 WITH_GDK_PIXBUF=1 WITH_GSTREAMER=1 WITH_OGG=1 WITH_FFPLAY=1 LIBDIR="%{_libdir}" INCLUDEDIR="%{_includedir}" CXXFLAGS="-std=c++11 -O2 -Wall" CFLAGS="-std=c99 -O2 -Wall -Wno-misleading-indentation -Wno-maybe-uninitialized"


%check
%{__make} test WITH_ALSA=1 WITH_GDK_PIXBUF=1 WITH_GSTREAMER=1 WITH_OGG=1 WITH_FFPLAY=1 LIBDIR="%{_libdir}" INCLUDEDIR="%{_includedir}" CFLAGS="-std=c99 -O1 -fPIE -Wno-misleading-indentation -Wno-maybe-uninitialized -Iinclude"


%install
install -Dpm0755 build/cats-ffmpeg %{buildroot}%{_bindir}/cats-ffmpeg
ln -s cats-ffmpeg %{buildroot}%{_bindir}/cats-ffprobe
ln -s cats-ffmpeg %{buildroot}%{_bindir}/ffmpeg
ln -s cats-ffmpeg %{buildroot}%{_bindir}/ffprobe
ln -s cats-ffplay %{buildroot}%{_bindir}/ffplay

install -d %{buildroot}%{_includedir}/%{name}
install -pm0644 include/*.h %{buildroot}%{_includedir}/%{name}/

%{__make} -C libs install WITH_ALSA=1 WITH_GDK_PIXBUF=1 WITH_GSTREAMER=1 WITH_OGG=1 WITH_FFPLAY=1 BINDIR="%{_bindir}" DESTDIR="%{buildroot}" LIBDIR="%{_libdir}" INCLUDEDIR="%{_includedir}"


%files
%license LICENSE licenses
%doc README.md
%{_bindir}/cats-ffmpeg
%{_bindir}/cats-ffprobe
%{_bindir}/cats-ffplay
%dir %{_libdir}/cats-libav
%{_libdir}/cats-libav/libcats_media.so.2
%{_libdir}/cats-libav/libcats_*.so
%exclude %{_libdir}/cats-libav/libcats_media.so
%{_libdir}/cats-libav/libmpg123.so
%{_libdir}/cats-libav/libgdk_pixbuf-2.0.so.0
%dir %{_libdir}/cats-avresample
%{_libdir}/cats-avresample/libavresample.so.1
%dir %{_libdir}/cats-postproc
%{_libdir}/cats-postproc/libpostproc.so.52
%dir %{_libdir}/cats-gstreamer
%{_libdir}/cats-gstreamer/libgstreamer-1.0.so.0
%dir %{_libdir}/cats-ogg
%{_libdir}/cats-ogg/libogg.so.0*
%dir %{_libdir}/cats-flac
%{_libdir}/cats-flac/libFLAC.so.14
%{_libdir}/cats-flac/libFLAC++.so.11

%files ffmpeg
%{_bindir}/ffmpeg
%{_bindir}/ffprobe
%{_bindir}/ffplay

%files devel
%{_libdir}/cats-flac/libFLAC.so
%{_libdir}/cats-flac/libFLAC++.so
%license LICENSE licenses
%{_includedir}/%{name}/
%{_includedir}/cats-libav/
%{_libdir}/cats-libav/libpostproc.a
%{_libdir}/cats-libav/libpostproc.so
%{_libdir}/cats-libav/libav*.a
%{_libdir}/cats-libav/libsw*.a
%{_libdir}/cats-libav/libav*.so
%{_libdir}/cats-libav/libsw*.so
%{_libdir}/cats-libav/libgdk_pixbuf-2.0.so
%{_libdir}/cats-gstreamer/libgstreamer-1.0.so
%{_libdir}/cats-libav/libcats_media.so

%changelog
* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b19
- Add anti-aliased audio rate conversion and legacy resampler filter options

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b18
- Package the libavresample 1 ABI for Berry Linux
- Add channel matrices, channel mappings and sample-count compensation

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b17
- Probe interleaved and fragmented MP4 from the demuxer metadata

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b16
- Package the libpostproc 52 ABI in a private library directory
- Add deinterlacing modes and automatic level adjustment

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b15
- Stream local MP4 playback from packet indexes and schedule video by PTS

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b14
- Read large seekable MP4 inputs on demand and demux local MP4 fragments

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b13
- Read, seek and decode interleaved AVC and AAC packets from MP4
- Bump the CATS media SONAME for the public structure layout changes

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b12
- Add ALSA capture and playback via libavdevice

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b11
- Add video and audio filter graphs and use them from cats-ffmpeg

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b10
- Add source APIs for libavresample and libpostproc
- Support callback-based AVIO in libavformat
- Make the default RPM coexist with the distribution FFmpeg, FLAC and Ogg packages

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b9
- Play interleaved H.264 and AAC tracks in regular MP4 files

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b8
- Add local playback with cats-ffplay and package it as ffplay

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b7
- Implement and package the libogg ABI using CATS Ogg framing

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b6
- Package the CATS FLAC runtime for native system linking
- Add ffprobe metadata queries and GdkPixdata C source output
- Install the GStreamer compatibility library in its own directory
- Drop the bundled Ogg, PNG, TIFF, and Vorbis distribution releases

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b5
- Provide system Ogg, PNG, TIFF and Vorbis libraries and development files

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b4
- Add Ogg FLAC, chained decoding and compressed subframe inspection

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b3
- Add FLAC and FLAC++ compatibility libraries

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b2
- Rename to cats-codec and consolidate the runtime and development packages

* Tue Dec 08 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b1
- Create for Berry Linux
