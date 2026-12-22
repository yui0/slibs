# Copyright © 2026 Yuichiro Nakada / Project cats-codec
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# SPDX-License-Identifier: MPL-2.0

# --with legacy_avdevice: also build the libavdevice 55 compat layer (needs the ffmpeg 2.2 devel .pc files).
%bcond_with legacy_avdevice
# --with ffmpeg_replace: also replace the ffmpeg 2.2.3 package (see below).
%bcond_with ffmpeg_replace
# --with ffplay: also build cats-ffplay (needs SDL2 development files).
%bcond_with ffplay
# --without lmplayer: build lmplayer (luna-ui GUI player, GLFW/OpenGL, ALSA audio).
# luna-ui and slibs/alsa.h are vendored under third_party/.
%bcond_without lmplayer
%global luna_ui_dir third_party/luna-ui
%global slibs_dir third_party/slibs
%bcond_without fdk_aac
%bcond_without png12
%bcond_without sndfile
%bcond_without giflib
%bcond_without webp
%bcond_without vpx
%bcond_without dav1d
%bcond_without aom
%bcond_without openh264
%bcond_without openjph

%global libs_flags WITH_ALSA=1 WITH_FDK_AAC=%{with fdk_aac} WITH_PNG12=%{with png12} WITH_SNDFILE=%{with sndfile} WITH_GIFLIB=%{with giflib} WITH_WEBP=%{with webp} WITH_VPX=%{with vpx} WITH_DAV1D=%{with dav1d} WITH_AOM=%{with aom} WITH_OPENH264=%{with openh264} WITH_OPENJPH=%{with openjph} WITH_LEGACY_AVDEVICE=%{use_avdev} WITH_GDK_PIXBUF=1 WITH_GSTREAMER=1 WITH_OGG=1 WITH_FFPLAY=%{with ffplay} WITH_LMPLAYER=%{with lmplayer} LUNA_UI_DIR="$PWD/%{luna_ui_dir}" SLIBS_DIR="$PWD/%{slibs_dir}" PREFIX="%{_prefix}" LIBDIR="%{_libdir}" INCLUDEDIR="%{_includedir}" OPENJPH_INSTALL_LIBDIR="%{_libdir}" OPENJPH_INSTALL_INCLUDEDIR="%{_includedir}"
# The libav 55 avdevice shim needs the system FFmpeg libraries, so it is not
# built when that package is replaced.
%global use_avdev 0
%if %{with legacy_avdevice} && %{without ffmpeg_replace}
%global use_avdev 1
%endif

%global build_date %(TZ=Asia/Tokyo date +%Y%m%d)

# Private compatibility libraries do not provide system SONAMEs to RPM.
%global __provides_exclude ^(libgstreamer-1[.]0[.]so[.]0|libpostproc[.]so[.]52|libavresample[.]so[.]1|libavdevice[.]so[.]55).*$
# Development linker names select the private libraries from this same build.
%global __requires_exclude %{__provides_exclude}

Name:           cats-codec
Version:        %{build_date}
Release:        b1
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
BuildRequires:  pkgconfig(cairo)
BuildRequires:  pkgconfig(libxml-2.0)
BuildRequires:  gobject-introspection
BuildRequires:  pkgconfig(alsa)
%if %{with png12}
BuildRequires:  pkgconfig(libpng16)
%endif
%if %{use_avdev}
BuildRequires:  pkgconfig(libavformat) = 55.33.100
BuildRequires:  pkgconfig(libavcodec) = 55.52.102
BuildRequires:  pkgconfig(libavutil) = 52.66.100
BuildRequires:  pkgconfig(libavdevice) = 55.10.100
%endif
%if %{with ffplay}
BuildRequires:  pkgconfig(sdl2) >= 2.0.5
%endif
%if %{with lmplayer}
BuildRequires:  pkgconfig(glfw3)
BuildRequires:  pkgconfig(gl)
%endif
BuildRequires:  pkgconfig(gmodule-no-export-2.0)

# Replaces these distribution packages with CATS implementations of the same
# ABI. Every library listed has all symbols that the installed software imports.
Provides:       flac-libs = 1.5.0-100
Provides:       flac-libs%{?_isa} = 1.5.0-100
Obsoletes:      flac-libs < 1.5.0-100
Provides:       libogg = 2:1.3.6-100
Provides:       libogg%{?_isa} = 2:1.3.6-100
Obsoletes:      libogg < 2:1.3.6-100
Provides:       libjxl = 1:0.11.2-100
Provides:       libjxl%{?_isa} = 1:0.11.2-100
Obsoletes:      libjxl < 1:0.11.2-100
Provides:       giflib = 6.1.3-100
Provides:       giflib%{?_isa} = 6.1.3-100
Obsoletes:      giflib < 6.1.3-100
Provides:       libwebp = 1.6.0-100
Provides:       libwebp%{?_isa} = 1.6.0-100
Obsoletes:      libwebp < 1.6.0-100
Provides:       libvpx = 1.15.0-100
Provides:       libvpx%{?_isa} = 1.15.0-100
Obsoletes:      libvpx < 1.15.0-100
Provides:       libdav1d = 1.5.3-100
Provides:       libdav1d%{?_isa} = 1.5.3-100
Obsoletes:      libdav1d < 1.5.3-100
Provides:       libaom = 3.13.3-100
Provides:       libaom%{?_isa} = 3.13.3-100
Obsoletes:      libaom < 3.13.3-100
Provides:       lame-libs = 3.100-100
Provides:       lame-libs%{?_isa} = 3.100-100
Obsoletes:      lame-libs < 3.100-100
Provides:       libvisual = 0.4.2-100
Provides:       libvisual%{?_isa} = 0.4.2-100
Obsoletes:      libvisual < 0.4.2-100
Provides:       libtheora = 1.1.1-100
Provides:       libtheora%{?_isa} = 1.1.1-100
Obsoletes:      libtheora < 1.1.1-100
Provides:       mpg123-libs = 1.32.10-100
Provides:       mpg123-libs%{?_isa} = 1.32.10-100
Obsoletes:      mpg123-libs < 1.32.10-100
Provides:       libpng12 = 1.2.57-100
Provides:       libpng12%{?_isa} = 1.2.57-100
Obsoletes:      libpng12 < 1.2.57-100
Provides:       libsndfile = 1.2.2-100
Provides:       libsndfile%{?_isa} = 1.2.2-100
Obsoletes:      libsndfile < 1.2.2-100
Provides:       opus = 1.6-100
Provides:       opus%{?_isa} = 1.6-100
Obsoletes:      opus < 1.6-100
Provides:       fdk-aac-free = 2.0.3-100
Provides:       fdk-aac-free%{?_isa} = 2.0.3-100
Obsoletes:      fdk-aac-free < 2.0.3-100
Provides:       gdk-pixbuf2 = 2.44.6^really2.44.4-100
Provides:       gdk-pixbuf2%{?_isa} = 2.44.6^really2.44.4-100
Obsoletes:      gdk-pixbuf2 < 2.45
%if %{with openh264}
Provides:       openh264 = 2.6.0-100
Provides:       openh264%{?_isa} = 2.6.0-100
Provides:       noopenh264 = 2.6.0-100
Provides:       noopenh264%{?_isa} = 2.6.0-100
Obsoletes:      openh264 < 2.6.0-100
Obsoletes:      noopenh264 < 2.6.0-100
%endif
%if %{with openjph}
Provides:       libopenjph = 0.25.3-100
Provides:       libopenjph%{?_isa} = 0.25.3-100
Obsoletes:      libopenjph < 0.25.3-100
%endif

%if %{with ffmpeg_replace}
Provides:       ffmpeg = 2.2.3-100
Provides:       ffmpeg%{?_isa} = 2.2.3-100
Obsoletes:      ffmpeg < 3
%endif

%description
cats-codec is a collection of dependency-free C99 single-header codecs
(PNG, JPEG, GIF, BMP, TGA, TIFF, PNM, QOI, WebP, JPEG XL, WAV, FLAC, ALAC,
WavPack, TTA, CAF, QOA, MP3, AAC, AC-3, WMA, Vorbis, Opus, Speex, H.264,
HEVC, AV1, VP8/VP9 and more).  Image and audio codecs share one API:
cats_<codec>_{image,audio}_{decode,encode}.

This package provides FFmpeg-style conversion, probing and playback commands
and shared CATS codecs. It replaces the distribution packages flac-libs,
libogg, giflib, libwebp, libvpx, libdav1d, libaom, libjxl, lame-libs, mpg123-libs, libpng12, libsndfile, opus,
fdk-aac-free and gdk-pixbuf2 (libraries, plus gdk-pixbuf-query-loaders-64, gdk-pixbuf-csource and gdk-pixbuf-pixdata)
with the same sonames in %{_libdir}. Built with `--with ffmpeg_replace` it also
replaces ffmpeg and provides ffmpeg, ffprobe and ffplay (command line and
the cats libav API; the ffmpeg 2.2 binary ABI is not kept). FFmpeg libav 55 (avdevice, avresample),
libpostproc 52 and GStreamer compatibility libraries remain in private
subdirectories of %{_libdir}. When enabled, the package also supplies
libopenh264.so.8 using the CATS H.264 codecs and libopenjph.so.0.25 using
the CATS JPEG 2000 and HTJ2K codecs.

%package devel
Summary:        Headers and development libraries for cats-codec
Requires:       %{name}%{?_isa} = %{version}-%{release}
Requires:       pkgconfig(gio-2.0)
Provides:       cats-codec-devel = %{version}-%{release}
Provides:       cats-codec-libav-devel = %{version}-%{release}
Provides:       %{name}-static = %{version}-%{release}
Provides:       flac-devel = 1.5.0-100
Obsoletes:      flac-devel < 1.5.0-100
Provides:       libogg-devel = 2:1.3.6-100
Obsoletes:      libogg-devel < 2:1.3.6-100
Provides:       giflib-devel = 6.1.3-100
Obsoletes:      giflib-devel < 6.1.3-100
Provides:       libwebp-devel = 1.6.0-100
Obsoletes:      libwebp-devel < 1.6.0-100
Provides:       libvpx-devel = 1.15.0-100
Obsoletes:      libvpx-devel < 1.15.0-100
Provides:       libdav1d-devel = 1.5.3-100
Obsoletes:      libdav1d-devel < 1.5.3-100
Provides:       libaom-devel = 3.13.3-100
Obsoletes:      libaom-devel < 3.13.3-100
Provides:       lame-devel = 3.100-100
Obsoletes:      lame-devel < 3.100-100
Provides:       libvisual-devel = 0.4.2-100
Obsoletes:      libvisual-devel < 0.4.2-100
Provides:       libtheora-devel = 1.1.1-100
Obsoletes:      libtheora-devel < 1.1.1-100
Provides:       mpg123-devel = 1.32.10-100
Obsoletes:      mpg123-devel < 1.32.10-100
Provides:       libpng12-devel = 1.2.57-100
Obsoletes:      libpng12-devel < 1.2.57-100
Provides:       libsndfile-devel = 1.2.2-100
Obsoletes:      libsndfile-devel < 1.2.2-100
Provides:       opus-devel = 1.6-100
Obsoletes:      opus-devel < 1.6-100
Provides:       fdk-aac-free-devel = 2.0.3-100
Obsoletes:      fdk-aac-free-devel < 2.0.3-100
Provides:       gdk-pixbuf2-devel = 2.44.6-100
Obsoletes:      gdk-pixbuf2-devel < 2.45
%if %{with openh264}
Provides:       openh264-devel = 2.6.0-100
Provides:       openh264-devel%{?_isa} = 2.6.0-100
Provides:       noopenh264-devel = 2.6.0-100
Provides:       noopenh264-devel%{?_isa} = 2.6.0-100
Obsoletes:      openh264-devel < 2.6.0-100
Obsoletes:      noopenh264-devel < 2.6.0-100
%endif
%if %{with openjph}
Provides:       libopenjph-devel = 0.25.3-100
Provides:       libopenjph-devel%{?_isa} = 0.25.3-100
Obsoletes:      libopenjph-devel < 0.25.3-100
%endif
%if %{with ffmpeg_replace}
Provides:       ffmpeg-devel = 2.2.3-100
Obsoletes:      ffmpeg-devel < 3
%endif

%description devel
C99 single-header codecs, static and linker libraries, compatibility headers
and pkg-config files. Codec headers install under %{_includedir}/%{name}.
The headers of the replaced libraries (FLAC, ogg, opus, gif, lame, mpg123,
png12, sndfile, fdk-aac, gdk-pixbuf) install in their usual places.


%prep
%autosetup -p1
test -f cats-ffmpeg.c
test -f include/cats_png.h


%build
# Plain -O2: several codecs are bit-exact, so the distribution's
# -ffast-math style flags must not be applied.
%{__make} %{?_smp_mflags} build/cats-ffmpeg CFLAGS="-std=c99 -O2 -fPIE -Wall -Wno-misleading-indentation -Wno-maybe-uninitialized -Iinclude"
%{__make} %{?_smp_mflags} -C libs all %{libs_flags} CXXFLAGS="-std=c++11 -O2 -Wall" CFLAGS="-std=c99 -O2 -Wall -Wno-misleading-indentation -Wno-maybe-uninitialized"


%check
%{__make} %{?_smp_mflags} test %{libs_flags} CXXFLAGS="-std=c++11 -O1 -Wall" CFLAGS="-std=c99 -O1 -fPIE -Wno-misleading-indentation -Wno-maybe-uninitialized -Iinclude"


%install
install -Dpm0755 build/cats-ffmpeg %{buildroot}%{_bindir}/cats-ffmpeg
ln -s cats-ffmpeg %{buildroot}%{_bindir}/cats-ffprobe
install -d %{buildroot}%{_libexecdir}/cats-codec
ln -s ../../bin/cats-ffmpeg %{buildroot}%{_libexecdir}/cats-codec/ffmpeg
ln -s ../../bin/cats-ffprobe %{buildroot}%{_libexecdir}/cats-codec/ffprobe
%if %{with ffplay}
ln -s ../../bin/cats-ffplay %{buildroot}%{_libexecdir}/cats-codec/ffplay
%endif
%if %{with lmplayer}
install -Dpm0644 lmplayer.desktop %{buildroot}%{_datadir}/applications/lmplayer.desktop
%endif
%if %{with ffmpeg_replace}
ln -s cats-ffmpeg %{buildroot}%{_bindir}/ffmpeg
ln -s cats-ffprobe %{buildroot}%{_bindir}/ffprobe
%if %{with ffplay}
ln -s cats-ffplay %{buildroot}%{_bindir}/ffplay
%endif
%endif

install -d %{buildroot}%{_includedir}/%{name}
install -pm0644 include/*.h %{buildroot}%{_includedir}/%{name}/

# The replaced libraries install straight into %{_libdir}.
%{__make} -C libs install %{libs_flags} BINDIR="%{_bindir}" DESTDIR="%{buildroot}" \
  FLAC_INSTALL_LIBDIR="%{_libdir}" OGG_INSTALL_LIBDIR="%{_libdir}" LAME_INSTALL_LIBDIR="%{_libdir}" \
  OPENH264_INSTALL_LIBDIR="%{_libdir}" \
  OPUS_INSTALL_LIBDIR="%{_libdir}" THEORADEC_INSTALL_LIBDIR="%{_libdir}" MPG123_INSTALL_LIBDIR="%{_libdir}" GIFLIB_INSTALL_LIBDIR="%{_libdir}" WEBP_INSTALL_LIBDIR="%{_libdir}" VPX_INSTALL_LIBDIR="%{_libdir}" DAV1D_INSTALL_LIBDIR="%{_libdir}" AOM_INSTALL_LIBDIR="%{_libdir}" JXL_INSTALL_LIBDIR="%{_libdir}" \
  PNG12_INSTALL_LIBDIR="%{_libdir}" SNDFILE_INSTALL_LIBDIR="%{_libdir}" FDK_INSTALL_LIBDIR="%{_libdir}"

cd %{buildroot}%{_libdir}
ln -sfn libFLAC.so.14 libFLAC.so
ln -sfn libFLAC++.so.11 libFLAC++.so
ln -sfn libmpg123.so.0 libmpg123.so
# GdkPixbuf and its codec core sit next to the other replaced libraries.
mv cats-libav/libgdk_pixbuf-2.0.so.0 libgdk_pixbuf-2.0.so.0
ln -sfn libgdk_pixbuf-2.0.so.0 libgdk_pixbuf-2.0.so
rm -f cats-libav/libgdk_pixbuf-2.0.so
mv cats-libav/libcats_media.so.2 libcats_media.so.2
ln -s ../libcats_media.so.2 cats-libav/libcats_media.so.2
install -d gdk-pixbuf-2.0/2.10.0/loaders pkgconfig
touch gdk-pixbuf-2.0/2.10.0/loaders.cache
cd - >/dev/null

# Introspection: GdkPixbuf-2.0.typelib (runtime) and .gir (devel).
install -d %{buildroot}%{_libdir}/girepository-1.0 %{buildroot}%{_datadir}/gir-1.0
g-ir-compiler libs/gir/GdkPixbuf-2.0.gir -o %{buildroot}%{_libdir}/girepository-1.0/GdkPixbuf-2.0.typelib
install -pm0644 libs/gir/GdkPixbuf-2.0.gir %{buildroot}%{_datadir}/gir-1.0/

# Headers of the replaced libraries in their conventional locations.
cd libs/include
install -d %{buildroot}%{_includedir}/gdk-pixbuf-2.0
cp -a libvisual-0.4 FLAC FLAC++ ogg theora opus lame fdk-aac libpng12 %{buildroot}%{_includedir}/
install -pm0644 mpg123.h sndfile.h gif_lib.h %{buildroot}%{_includedir}/
cp -a gdk-pixbuf %{buildroot}%{_includedir}/gdk-pixbuf-2.0/
cp -a webp vpx %{buildroot}%{_includedir}/
%if %{with openh264}
cp -a wels %{buildroot}%{_includedir}/
%endif
cd ../..
%if %{with openh264}
sed -e 's|@PREFIX@|%{_prefix}|; s|@LIBDIR@|%{_libdir}|; s|@INCLUDEDIR@|%{_includedir}|' libs/pkgconfig/openh264.pc.in > %{buildroot}%{_libdir}/pkgconfig/openh264.pc
%endif
for n in flac flac++ ogg opus libvisual-0.4 theora theoradec theoraenc libmpg123 sndfile fdk-aac libpng12 gdk-pixbuf-2.0 libwebp libwebpdecoder libwebpdemux libwebpmux libsharpyuv vpx; do
  sed -e 's|@PREFIX@|%{_prefix}|; s|@LIBDIR@|%{_libdir}|; s|@INCLUDEDIR@|%{_includedir}|' libs/pkgconfig/$n.pc.in > %{buildroot}%{_libdir}/pkgconfig/$n.pc
done

%if %{with openjph}
sed -e 's|@PREFIX@|%{_prefix}|; s|@LIBDIR@|%{_libdir}|; s|@INCLUDEDIR@|%{_includedir}|' libs/pkgconfig/openjph.pc.in > %{buildroot}%{_libdir}/pkgconfig/openjph.pc
install -d %{buildroot}%{_libdir}/cmake/openjph
sed -e 's|@LIBDIR@|%{_libdir}|; s|@INCLUDEDIR@|%{_includedir}|' libs/openjph-config.cmake.in > %{buildroot}%{_libdir}/cmake/openjph/openjph-config.cmake
install -pm0644 libs/openjph-config-version.cmake %{buildroot}%{_libdir}/cmake/openjph/
%endif


%posttrans
%{_bindir}/gdk-pixbuf-query-loaders-64 --update-cache || :

%transfiletriggerin -- %{_libdir}/gdk-pixbuf-2.0/2.10.0/loaders
%{_bindir}/gdk-pixbuf-query-loaders-64 --update-cache || :

%transfiletriggerpostun -- %{_libdir}/gdk-pixbuf-2.0/2.10.0/loaders
%{_bindir}/gdk-pixbuf-query-loaders-64 --update-cache || :


%files
%license LICENSE licenses
%doc README.md
%{_bindir}/cats-ffmpeg
%{_bindir}/cats-ffprobe
%if %{with ffplay}
%{_bindir}/cats-ffplay
%endif
%if %{with lmplayer}
%{_bindir}/lmplayer
%{_datadir}/applications/lmplayer.desktop
%endif
%{_bindir}/gdk-pixbuf-query-loaders-64
%{_bindir}/gdk-pixbuf-csource
%{_bindir}/gdk-pixbuf-pixdata
%{_libdir}/girepository-1.0/GdkPixbuf-2.0.typelib
%if %{with ffmpeg_replace}
%{_bindir}/ffmpeg
%{_bindir}/ffprobe
%if %{with ffplay}
%{_bindir}/ffplay
%endif
%endif
%{_libexecdir}/cats-codec/
%{_libdir}/libcats_media.so.2
%{_libdir}/libFLAC.so.14*
%{_libdir}/libFLAC++.so.11*
%{_libdir}/libogg.so.0*
%{_libdir}/libgif.so.7
%{_libdir}/libwebp.so.7
%{_libdir}/libwebpdecoder.so.3
%{_libdir}/libwebpdemux.so.2
%{_libdir}/libwebpmux.so.3
%{_libdir}/libsharpyuv.so.0
%{_libdir}/libvpx.so.9
%if %{with dav1d}
%{_libdir}/libdav1d.so.7
%endif
%if %{with aom}
%{_libdir}/libaom.so.3
%endif
%if %{with openh264}
%{_libdir}/libopenh264.so.8
%endif
%if %{with openjph}
%{_libdir}/libopenjph.so.0.25
%endif
%{_libdir}/libjxl.so.0.11
%{_libdir}/libjxl_threads.so.0.11
%{_libdir}/libjxl_cms.so.0.11
%{_libdir}/libmp3lame.so.0
%{_libdir}/libmpg123.so.0
%{_libdir}/libtheora.so.0
%{_libdir}/libvisual-0.4.so.0
%{_libdir}/libtheoradec.so.1
%{_libdir}/libtheoraenc.so.1
%{_libdir}/libopus.so.0
%{_libdir}/libpng12.so.0
%{_libdir}/libsndfile.so.1
%{_libdir}/libfdk-aac.so.2
%{_libdir}/libgdk_pixbuf-2.0.so.0
%dir %{_libdir}/gdk-pixbuf-2.0
%dir %{_libdir}/gdk-pixbuf-2.0/2.10.0
%dir %{_libdir}/gdk-pixbuf-2.0/2.10.0/loaders
%ghost %{_libdir}/gdk-pixbuf-2.0/2.10.0/loaders.cache
%dir %{_libdir}/cats-libav
%{_libdir}/cats-libav/libcats_media.so.2
%{_libdir}/cats-libav/libcats_*.so
%exclude %{_libdir}/cats-libav/libcats_media.so
%{_libdir}/cats-libav/libmpg123.so
%dir %{_libdir}/cats-avresample
%{_libdir}/cats-avresample/libavresample.so.1
%dir %{_libdir}/cats-postproc
%{_libdir}/cats-postproc/libpostproc.so.52
%dir %{_libdir}/cats-gstreamer
%{_libdir}/cats-gstreamer/libgstreamer-1.0.so.0

%if %{use_avdev}
%dir %{_libdir}/cats-avdevice
%{_libdir}/cats-avdevice/libavdevice.so.55
%endif

%files devel
%license LICENSE licenses
%{_includedir}/%{name}/
%{_includedir}/cats-libav/
%{_includedir}/FLAC/
%{_includedir}/FLAC++/
%{_includedir}/ogg/
%{_includedir}/theora/
%{_includedir}/libvisual-0.4/
%{_includedir}/opus/
%{_includedir}/lame/
%{_includedir}/fdk-aac/
%{_includedir}/libpng12/
%{_includedir}/mpg123.h
%{_includedir}/sndfile.h
%{_includedir}/gif_lib.h
%{_includedir}/webp/
%{_includedir}/vpx/
%if %{with openh264}
%{_includedir}/wels/
%{_libdir}/libopenh264.so
%endif
%if %{with openjph}
%{_includedir}/openjph/
%{_libdir}/libopenjph.so
%{_libdir}/cmake/openjph/
%endif
%{_includedir}/gdk-pixbuf-2.0/
%{_libdir}/libFLAC.so
%{_libdir}/libFLAC++.so
%{_libdir}/libogg.so
%{_libdir}/libgif.so
%{_libdir}/libwebp.so
%{_libdir}/libwebpdecoder.so
%{_libdir}/libwebpdemux.so
%{_libdir}/libwebpmux.so
%{_libdir}/libsharpyuv.so
%{_libdir}/libvpx.so
%if %{with dav1d}
%{_libdir}/libdav1d.so
%endif
%if %{with aom}
%{_libdir}/libaom.so
%endif
%{_libdir}/libjxl.so
%{_libdir}/libjxl_threads.so
%{_libdir}/libmp3lame.so
%{_libdir}/libmpg123.so
%{_libdir}/libtheora.so
%{_libdir}/libvisual-0.4.so
%{_libdir}/libtheoradec.so
%{_libdir}/libtheoraenc.so
%{_libdir}/libopus.so
%{_libdir}/libpng12.so
%{_libdir}/libsndfile.so
%{_libdir}/libfdk-aac.so
%{_libdir}/libgdk_pixbuf-2.0.so
%{_datadir}/gir-1.0/GdkPixbuf-2.0.gir
%{_libdir}/pkgconfig/*.pc
%{_libdir}/cats-libav/libpostproc.a
%{_libdir}/cats-libav/libpostproc.so
%{_libdir}/cats-libav/libav*.a
%{_libdir}/cats-libav/libsw*.a
%{_libdir}/cats-libav/libav*.so
%{_libdir}/cats-libav/libsw*.so
%{_libdir}/cats-gstreamer/libgstreamer-1.0.so

%changelog
* Sun Dec 13 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261213-b1
- Bit-exact audio: WAV and CAF encoders keep 24/32-bit samples (they wrote 16 bits), TTA/ALAC/WavPack keep the level of in-between depths, lossy encoders use input below 16 bits.
- HEVC and VP9 decoders about four and two times faster with identical output (vector transforms, interpolation, SAO and loop filter, 64-bit CABAC window).
- Decoders faster again with identical output: HEVC 1.6 times, VP9 1.5 times, H.264 1.3 times (8-bit pictures are stored as bytes, reused frame buffers, SSSE3 filters chosen at run time, register-resident entropy decoding).
- HEVC decoder: refuse reference pictures whose size or depth differs from the current picture.
- MPEG-4 Part 2 decoder: data partitioning, interlaced B-VOPs, inverse transform identical to FFmpeg.
- HE-AAC decoder: damaged streams could write past the envelope resolution flags.
- HE-AAC decoder: SBR analysis phase and envelope scale follow the standard (the high band was 3 dB too quiet, the output half a sample late).
- MPEG-4 Part 2 decoder: quarter-sample B-VOPs. H.264 decoder: colour matrix and range of the VUI.
- Remove code that no public function reached (about 160,000 lines).
- lmplayer: bit-perfect ALSA output at the source rate (lmaudio.h), sinc resampler and dither when conversion is needed, 24-bit or float decoding of lossy formats.
- Headers no longer carry unused copies of other codecs (270,000 lines less). Outdated copies in cats_av1.h, cats_jxl.h, cats_theora.h, cats_wav.h and cats_bmp.h (Opus, IMA4, AV1, PNG, JPEG) now match the fixed originals, and the headers can be included in any order.
- Faster with identical output: WavPack, DSD, QOA, ALAC and JPEG XL encoders, DSD decoder.
- DSD: streaming decoder with exact seek, DoP output in lmplayer (D key, LMPLAYER_DOP).
- Add cats_mdct.h (shared FFT MDCT); faster AAC, AC-3, ALAC, WavPack, JPEG XL, Vorbis, WMA, MP3, H.264 and JPEG 2000, less memory when decoding.
- Add cats_theoradec.h (bit-exact Theora I decoder) and cats_theoraenc.h (keyframe and motion compensated encoder).
- Add an independent libvisual-0.4 compatible library (all 633 public visual_* entry points: VisBin/VisMorph/VisInput/VisTransform/VisUI/VisParam/VisConfig/containers/video ops, dlopen plugin registry for actor/input/morph/transform, built-in cats_* plugins) replacing libvisual.
- Replace the distribution package libtheora (libtheoradec.so.1, libtheoraenc.so.1, libtheora.so.0 and their -devel files) inside this single package.
- Add cats_dsd.h (DSF/DFF) and cats_visual.h (audio visualiser).
- Faster FLAC encode/decode, new psychoacoustic MP3 encoder (higher quality at the same bitrate, about twice as fast), faster WMA encode.

* Sat Dec 12 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261212-b1
- Add HEVC P/B picture decoding and streaming (cats_hevcs.h: mp4, Matroska, MPEG-TS, Annex B) and use it in lmplayer.
- Add libdav1d.so.7 (dav1d 1.5.3 API, output identical to dav1d) and libaom.so.3 (libaom 3.13 decoder API; encoder entry points report unsupported) replacements, built by default (`--without dav1d`, `--without aom` to skip).

* Fri Dec 11 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261211-b1
- Add lmplayer (built by default, `--without lmplayer` to skip; luna-ui and alsa.h vendored in third_party/): luna-ui GUI player using the CATS decoders and slibs/alsa.h (linear resampler, no SDL2), with lmplayer.desktop.

* Fri Dec 11 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261211-b1
- Add libwebp.so.7 / libwebpdecoder.so.3 / libwebpdemux.so.2 / libwebpmux.so.3 / libsharpyuv.so.0 replacements: lossy (VP8) and lossless decoding, alpha, animation, the encoder, the demux/mux APIs, and 1.6.0 headers and pkg-config files.
- Add libvpx.so.9 replacement (vpx_codec_* / vpx_img_*, VP8 and VP9 decoders bit-exact with libvpx 1.15, VP8/VP9 encoders) with the vpx headers and vpx.pc.
- cats_vpx.h: add a VP8 decoder, a VP9 decoder (profiles 0-3, 8/10/12 bit, scaled references, tiles) and VP8/VP9 video decoding of IVF and WebM.
- Fix GIF decoding in the giflib/gdk-pixbuf layers.

* Thu Dec 10 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261210-b1
- Add cats_avc, a general H.264 decoder (CAVLC/CABAC, I/P/B, multiple references, weighted prediction, 8x8 transform, cabac_init_idc 0-2) used by cats-ffmpeg and the libavcodec compatibility layer, which now decodes packet by packet.
- cats-ffmpeg: stream copy for MP4 files with unsupported tracks and edit lists, -ss/-t with -c copy, -c:a/-c:v copy, several -i inputs, and real -s, -r and -pix_fmt processing.
- Add gdk-pixbuf-csource and gdk-pixbuf-pixdata and the missing gdk-pixbuf-*.h compatibility headers.
- Ship the GdkPixbuf-2.0 introspection typelib (runtime) and gir (devel) so PyGObject/gjs keep working.
- Add --without ffplay for hosts without SDL2 development files.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b21
- Replace the last Xiph FLAC sources (metadata iterators, chains, FLAC++ metadata) and headers with CATS code.
- Merge flac-compat, flac-format and flac-metadata into libs/flac.c.
- Replace the distribution packages flac-libs, libogg, giflib, lame-libs, mpg123-libs, libpng12, libsndfile, opus, fdk-aac-free and gdk-pixbuf2 (and their -devel packages) inside this single package, installing the same sonames into %{_libdir}.
- Add gdk-pixbuf-query-loaders-64 and pkg-config files; add the opus_custom_* entry points.
- Add `--with ffmpeg_replace` to replace the ffmpeg package and install ffmpeg, ffprobe and ffplay; cats-ffmpeg accepts more ffmpeg options and `-f null`.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b20
- Replace the vendored FLAC++ stream and file encoder and decoder implementations.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b19
- Implement FLAC metadata objects, format validation and metadata parsing in CATS.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b18
- Write FLAC metadata with the CATS implementation and remove the upstream framing and bit-writer sources.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b17
- Add the native JPEG 2000 single-header codec and integrate JP2 and J2K.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b16
- Add a private native MP3 encoder ABI for libmp3lame clients.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b15
- Add private native Opus packet and multistream ABI libraries.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b14
- Use the existing slibs AUDIO API for ALSA and move the libavdevice device list code into alsa.h.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b13
- Share PCM operations and device enumeration with the slibs ALSA header.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b12
- Standardize the project copyright and MPL-2.0 notices.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b11
- Use project-written MPL-2.0 declarations for GIFLIB and Ogg.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b10
- Build GIFLIB, FDK AAC, libpng 1.2, libsndfile and Ogg using the CATS ABI headers.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b9
- Use CATS GIF compression and decoding through the GIFLIB 7 ABI used by Imlib2 and Leptonica.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b8
- Add a private mpg123 0 ABI with callback input and float decoding for libsndfile.
- Consolidate the runtime RPM and install the FFmpeg command names in a directory selectable through PATH.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b7
- Add private PNG 1.2 screenshot and libsndfile WAV read adapters.

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b6
- Provide a private FDK AAC 2 ABI adapter for AAC-LC

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b5
- Improve GdkPixbuf interpolation and alpha handling when scaling and compositing

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b4
- Expose embedded image orientation, resolution and ICC profiles in GdkPixbuf

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b3
- Remultiplex H.264 and AAC tracks into MP4 without decoding

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b2
- Play and seek large PCM WAV and RF64 recordings with bounded memory

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261209-b1
- Read and seek signed 16-bit PCM RIFF/RF64 in bounded packets
- Probe large WAV files from metadata

* Wed Dec 09 2026 Yuichiro Nakada <berry@berry-lab.net> - 20261208-b20
- Add the Berry Linux libavdevice 55 ABI for ALSA capture and playback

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
