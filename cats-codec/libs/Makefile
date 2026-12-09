# Copyright © 2026 Yuichiro Nakada / Project cats-codec
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# SPDX-License-Identifier: MPL-2.0

CC      ?= cc
CXX     ?= c++
CXXFLAGS ?= -std=c++11 -O2 -Wall
CFLAGS  ?= -std=c99 -O2 -Wall -Wno-misleading-indentation -Wno-maybe-uninitialized
override CFLAGS += -D_DEFAULT_SOURCE -I../include -Iinclude -fPIC -MMD -MP
B       = build
.DEFAULT_GOAL := all
PREFIX  ?= /usr/local
LIBDIR  ?= $(PREFIX)/lib
INCLUDEDIR ?= $(PREFIX)/include
BINDIR ?= $(PREFIX)/bin
FLAC_INSTALL_LIBDIR ?= $(LIBDIR)/cats-flac
OGG_INSTALL_LIBDIR ?= $(LIBDIR)/cats-ogg
POSTPROC_INSTALL_LIBDIR ?= $(LIBDIR)/cats-postproc
AVDEVICE_INSTALL_LIBDIR ?= $(LIBDIR)/cats-avdevice
AVRESAMPLE_INSTALL_LIBDIR ?= $(LIBDIR)/cats-avresample

AV_COMPONENTS := avdevice avfilter avformat avcodec avresample postproc swscale swresample avutil
AV_OBJECTS := $(AV_COMPONENTS:%=$(B)/%.o) $(B)/mov.o $(B)/wav_demux.o $(B)/mp4_mux.o
AV_ARCHIVES := $(AV_COMPONENTS:%=$(B)/lib%.a)
AV_LINKS := $(AV_COMPONENTS:%=$(B)/lib%.so)
AV_LIBS := $(AV_COMPONENTS:%=-l%)

CODEC_DEFS := include/libcats/codecs.def
CODEC_NAMES := $(shell awk -F '[(), ]+' '/^CATS_CODEC/ {print $$2}' $(CODEC_DEFS))
CODEC_LINKS := $(CODEC_NAMES:%=$(B)/libcats_%.so)
SHARED := $(B)/libcats_media.so.2
POSTPROC_SHARED := $(B)/libpostproc.so.52
AVRESAMPLE_SHARED := $(B)/libavresample.so.1
LAME_ABI := $(B)/libmp3lame.so.0
LAME_INSTALL_LIBDIR ?= $(LIBDIR)/cats-lame
OPUS_ABI := $(B)/libopus.so.0
OPUS_INSTALL_LIBDIR ?= $(LIBDIR)/cats-opus
MPG123_ABI := $(B)/libmpg123.so.0
MPG123_INSTALL_LIBDIR ?= $(LIBDIR)/cats-mpg123
SHARED_LINKS := $(B)/libcats_media.so $(B)/libmpg123.so $(AV_LINKS) $(CODEC_LINKS)
ORIGIN := -Wl,-rpath,'$$ORIGIN'
PKG_CONFIG ?= pkg-config
WITH_ALSA ?= $(shell $(PKG_CONFIG) --exists alsa && echo 1 || echo 0)
ALSA_HEADER ?= $(firstword $(wildcard include/alsa.h ../../alsa.h))
ALSA_HEADER_CPPFLAGS = -I$(dir $(abspath $(ALSA_HEADER)))
ALSA_CONFIG := $(B)/.alsa-$(WITH_ALSA)
ifeq ($(WITH_ALSA),1)
ALSA_CFLAGS := $(shell $(PKG_CONFIG) --cflags alsa)
ALSA_LIBS := $(shell $(PKG_CONFIG) --libs alsa)
ALSA_TESTS := $(B)/test_avdevice $(B)/test_avdevice_shared
endif

WITH_LEGACY_AVDEVICE ?= $(shell $(PKG_CONFIG) --exists 'libavformat = 55.33.100' 'libavcodec = 55.52.102' 'libavutil = 52.66.100' && echo $(WITH_ALSA) || echo 0)
ifeq ($(WITH_LEGACY_AVDEVICE),1)
AVDEVICE_ABI := $(B)/libavdevice.so.55
LEGACY_AV_CFLAGS := $(shell $(PKG_CONFIG) --cflags libavformat libavcodec libavutil)
LEGACY_AV_LIBS := $(shell $(PKG_CONFIG) --libs libavformat libavcodec libavutil)
$(B)/avdevice-abi55.o: avdevice-abi55.c $(ALSA_HEADER) Makefile | $(B)
	$(CC) $(LEGACY_AV_CFLAGS) $(ALSA_CFLAGS) $(ALSA_HEADER_CPPFLAGS) $(CFLAGS) -Wno-attributes -pthread -c $< -o $@
$(AVDEVICE_ABI): $(B)/avdevice-abi55.o avdevice-abi55.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,avdevice-abi55.map $< $(LEGACY_AV_LIBS) $(ALSA_LIBS) -pthread -o $@
endif

WITH_FFPLAY ?= $(shell $(PKG_CONFIG) --exists sdl2 && echo 1 || echo 0)
ifeq ($(WITH_FFPLAY),1)
SDL_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl2)
SDL_LIBS := $(shell $(PKG_CONFIG) --libs sdl2)
FFPLAY := $(B)/cats-ffplay
endif
WITH_GDK_PIXBUF ?= $(shell $(PKG_CONFIG) --exists gio-2.0 gmodule-no-export-2.0 && echo 1 || echo 0)
GDK_CONFIG := $(B)/.gdk-pixbuf-$(WITH_GDK_PIXBUF)
ifeq ($(WITH_GDK_PIXBUF),1)
GDK_CFLAGS := $(shell $(PKG_CONFIG) --cflags gio-2.0 gmodule-no-export-2.0)
GDK_LIBS := $(shell $(PKG_CONFIG) --libs gio-2.0 gmodule-no-export-2.0)
GDK_OBJECT := $(B)/gdk-pixbuf.o
GDK_SHARED := $(B)/libgdk_pixbuf-2.0.so.0
GDK_CACHE ?= $(LIBDIR)/gdk-pixbuf-2.0/2.10.0/loaders.cache
GDK_TEST := $(B)/test_gdk_pixbuf
GDK_QUERY := $(B)/gdk-pixbuf-query-loaders
GDK_LOADER_DIR ?= $(LIBDIR)/gdk-pixbuf-2.0/2.10.0/loaders
GDK_TEST_MODULE := $(B)/test_pixbuf_module.so
GDK_HEADER := include/gdk-pixbuf
GDK_LINK := $(B)/libgdk_pixbuf-2.0.so
endif

WITH_GSTREAMER ?= $(shell $(PKG_CONFIG) --exists gobject-2.0 && echo 1 || echo 0)
ifeq ($(WITH_GSTREAMER),1)
GST_CFLAGS := $(shell $(PKG_CONFIG) --cflags gobject-2.0)
GST_LIBS := $(shell $(PKG_CONFIG) --libs gobject-2.0)
GST_INSTALL_LIBDIR ?= $(LIBDIR)/cats-gstreamer
GST_SHARED := $(B)/libgstreamer-1.0.so.0
GST_LINK := $(B)/libgstreamer-1.0.so
GST_HEADER := include/gst
GST_TEST := $(B)/test_gstreamer
endif

WITH_OGG ?= 1
ifeq ($(WITH_OGG),1)
OGG_SHARED := $(B)/libogg.so.0
OGG_TEST := $(B)/test_ogg_compat
endif

FLAC_CPPFLAGS := -D_FILE_OFFSET_BITS=64 -DFLAC__USE_VISIBILITY_ATTR
FLAC_O := $(B)/flac.o
FLACXX_O := $(B)/flacxx-decoder.o $(B)/flacxx-encoder.o $(B)/flacxx-metadata.o
FLAC_SHARED := $(B)/libFLAC.so.14
FLACXX_SHARED := $(B)/libFLAC++.so.11
FLAC_LINKS := $(B)/libFLAC.so $(B)/libFLAC++.so
FLAC_TESTS := $(B)/test_flac_compat $(B)/test_flac_metadata $(B)/test_flac_edit $(B)/test_flacxx_compat $(B)/test_flacxx_metadata $(B)/test_flac_ogg $(B)/test_flac_subframes

all: static shared $(FFPLAY)
static: $(AV_ARCHIVES)
FDK_INSTALL_LIBDIR ?= $(LIBDIR)/cats-fdk-aac
WITH_FDK_AAC ?= 1
ifeq ($(WITH_FDK_AAC),1)
FDK_AAC_SHARED := $(B)/libfdk-aac.so.2
$(B)/fdk-aac.o: CFLAGS += -Wno-unused-function
$(FDK_AAC_SHARED): $(B)/fdk-aac.o fdk-aac.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,fdk-aac.map $< -lm -o $@
$(B)/test_fdk_aac: tests/test_fdk_aac.c $(FDK_AAC_SHARED) Makefile
	$(CC) $(CFLAGS) -Wno-unused-function $(LDFLAGS) $< $(FDK_AAC_SHARED) $(ORIGIN) -lm -o $@

.PHONY: test-fdk-aac
test-fdk-aac: $(B)/test_fdk_aac
	for transport in 0 2 6 10; do \
	  $(B)/test_fdk_aac encode "$$transport" $(B)/fdk-test.aac && \
	  $(B)/test_fdk_aac decode "$$transport" $(B)/fdk-test.aac || exit 1; \
	done

test: test-fdk-aac
endif

PNG12_INSTALL_LIBDIR ?= $(LIBDIR)/cats-png12
WITH_PNG12 ?= 1
ifeq ($(WITH_PNG12),1)
PNG12_SHARED := $(B)/libpng12.so.0
$(PNG12_SHARED): $(B)/png12.o png12.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,png12.map $< -o $@
endif

SNDFILE_INSTALL_LIBDIR ?= $(LIBDIR)/cats-sndfile
WITH_SNDFILE ?= 1
ifeq ($(WITH_SNDFILE),1)
SNDFILE_SHARED := $(B)/libsndfile.so.1
$(SNDFILE_SHARED): $(B)/sndfile.o sndfile.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,sndfile.map $< -lm -o $@
endif

GIFLIB_INSTALL_LIBDIR ?= $(LIBDIR)/cats-giflib
WITH_GIFLIB ?= 1
ifeq ($(WITH_GIFLIB),1)
GIFLIB_ABI := $(B)/libgif.so.7
$(GIFLIB_ABI): $(B)/giflib.o giflib.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,giflib.map $< -o $@
endif

shared: $(LAME_ABI) $(OPUS_ABI) $(GIFLIB_ABI) $(MPG123_ABI) $(PNG12_SHARED) $(SNDFILE_SHARED) $(SHARED_LINKS) $(FDK_AAC_SHARED) $(AVDEVICE_ABI) $(POSTPROC_SHARED) $(AVRESAMPLE_SHARED) $(GDK_LINK) $(GDK_QUERY) $(GST_LINK) $(FLAC_LINKS) $(OGG_SHARED)

$(B)/%.o: %.c Makefile | $(B)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(B)/shared_codec_headers.h: $(CODEC_DEFS) Makefile | $(B)
	awk -F '[(), ]+' '/^CATS_CODEC/ && !seen[$$3]++ {printf "#include <cats_%s.h>\n", $$3}' $< > $@
$(B)/shared_codec.o: shared_codec.c $(B)/shared_codec_headers.h Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(B) -c $< -o $@

$(B)/libavcodec.a: $(B)/shared_codec.o
$(B)/libavformat.a: $(B)/mov.o $(B)/wav_demux.o $(B)/mp4_mux.o
$(AV_ARCHIVES): $(B)/lib%.a: $(B)/%.o
	$(AR) rcs $@ $^

$(POSTPROC_SHARED): $(B)/postproc.o postproc.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,postproc.map $< -o $@

$(B)/avresample-abi52.o: avresample.c avresample_abi52.h Makefile | $(B)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCATS_AVRESAMPLE_ABI_52 -c $< -o $@

$(AVRESAMPLE_SHARED): $(B)/avresample-abi52.o $(B)/swresample.o $(B)/avutil.o avresample.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,avresample.map $(filter %.o,$^) -lm -o $@

$(B)/avdevice.o: CPPFLAGS += -DCATS_WITH_ALSA=$(WITH_ALSA) $(ALSA_CFLAGS)
ifeq ($(WITH_ALSA),1)
$(B)/avdevice.o: $(ALSA_HEADER)
$(B)/avdevice.o: CPPFLAGS += $(ALSA_HEADER_CPPFLAGS)
endif
$(B)/avdevice.o: $(ALSA_CONFIG)

$(ALSA_CONFIG): | $(B)
	$(RM) $(B)/.alsa-0 $(B)/.alsa-1
	touch $@

$(GDK_CONFIG): | $(B)
	$(RM) $(B)/.gdk-pixbuf-0 $(B)/.gdk-pixbuf-1
	$(if $(filter 0,$(WITH_GDK_PIXBUF)),$(RM) $(B)/libgdk_pixbuf-2.0.so $(B)/libgdk_pixbuf-2.0.so.0)
	touch $@
ifeq ($(WITH_GDK_PIXBUF),1)
$(GDK_OBJECT): CPPFLAGS += $(GDK_CFLAGS) -DCATS_PIXBUF_MODULE_FILE='"$(GDK_CACHE)"'

$(GDK_SHARED): $(GDK_OBJECT) $(SHARED) gdk-pixbuf.map
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,gdk-pixbuf.map $(GDK_OBJECT) $(SHARED) $(GDK_LIBS) $(ORIGIN) -lm -o $@

$(GDK_LINK): $(GDK_SHARED)
	ln -sfn $(<F) $@

$(GDK_QUERY): gdk-pixbuf-query-loaders.c Makefile | $(B)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Iinclude -DCATS_PIXBUF_LOADER_DIR='"$(GDK_LOADER_DIR)"' $(GDK_CFLAGS) $< $(GDK_LIBS) -o $@
endif

ifeq ($(WITH_GSTREAMER),1)
$(B)/gstreamer.o: CPPFLAGS += $(GST_CFLAGS)
$(GST_SHARED): $(B)/gstreamer.o $(SHARED) gstreamer.map
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,gstreamer.map $(filter %.o,$^) $(SHARED) $(GST_LIBS) -Wl,-rpath,'$$ORIGIN:$$ORIGIN/../cats-libav' -o $@
$(GST_LINK): $(GST_SHARED)
	ln -sfn $(<F) $@
$(GST_TEST): tests/test_gstreamer.c $(GST_LINK)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(GST_CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lgstreamer-1.0 -lcats_media $(GST_LIBS) -o $@
endif

ifeq ($(WITH_FFPLAY),1)
$(FFPLAY): ../cats-ffplay.c $(SHARED) Makefile
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SDL_CFLAGS) $(LDFLAGS) $< $(SHARED) $(SDL_LIBS) -lm \
	  -Wl,-rpath,'$$ORIGIN:$$ORIGIN/../$(notdir $(LIBDIR))/cats-libav' -o $@

.PHONY: test-ffplay
# Exercise both SDL output paths without requiring a display or audio hardware.
test-ffplay: $(FFPLAY)
	printf 'RIFF\054\000\000\000WAVEfmt \020\000\000\000\001\000\001\000\100\037\000\000\200\076\000\000\002\000\020\000data\010\000\000\000\000\000\002\000\004\000\002\000' > $(B)/play.wav
	SDL_AUDIODRIVER=dummy $(FFPLAY) -v error -nodisp -autoexit -loop 2 $(B)/play.wav
	printf 'YUV4MPEG2 W2 H2 F25:1 Ip A1:1 C420jpeg\nFRAME\n\100\100\100\100\200\200' > $(B)/play.y4m
	SDL_VIDEODRIVER=dummy $(FFPLAY) -v error -autoexit $(B)/play.y4m
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(FFPLAY) -autoexit ../tests/fixtures/h264-aac-remux.mp4 > $(B)/play-mp4.log 2>&1
	grep -q '^ffplay: 32x32 picture$$' $(B)/play-mp4.log
	grep -q '^ffplay: 44100 Hz, 1-channel audio$$' $(B)/play-mp4.log
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 15 $(FFPLAY) -autoexit -loop 2 -ss 0.15 -t 0.3 ../tests/fixtures/h264-aac-fragmented.mp4 > $(B)/play-fragments.log 2>&1
	grep -q '^ffplay: 32x32 picture$$' $(B)/play-fragments.log
	grep -q '^ffplay: 44100 Hz, 1-channel audio$$' $(B)/play-fragments.log
	SDL_AUDIODRIVER=dummy timeout 15 $(FFPLAY) -nodisp -autoexit -ss 0.25 ../tests/fixtures/h264-aac-fragmented.mp4
	SDL_VIDEODRIVER=dummy timeout 15 $(FFPLAY) -an -autoexit -ss 0.25 ../tests/fixtures/h264-aac-fragmented.mp4

test: test-ffplay
endif

ifeq ($(WITH_OGG),1)
$(OGG_SHARED): $(B)/ogg-compat.o
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) $^ -o $@
$(OGG_TEST): tests/test_ogg_compat.c $(OGG_SHARED)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -l:$(notdir $(OGG_SHARED)) -o $@
endif

$(FLAC_O): CPPFLAGS += $(FLAC_CPPFLAGS)
$(FLAC_O): CFLAGS += -fvisibility=hidden
$(FLACXX_O): $(B)/%.o: %.cpp Makefile | $(B)
	$(CXX) $(CPPFLAGS) -DFLAC__USE_VISIBILITY_ATTR $(CXXFLAGS) -Iinclude -fPIC -fvisibility=hidden -MMD -MP -c $< -o $@
$(FLAC_SHARED): $(FLAC_O)
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) $^ -lm -o $@
$(FLACXX_SHARED): $(FLACXX_O) $(FLAC_SHARED)
	$(CXX) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) $^ $(ORIGIN) -o $@
$(B)/libFLAC.so: $(FLAC_SHARED)
	ln -sfn $(<F) $@
$(B)/libFLAC++.so: $(FLACXX_SHARED)
	ln -sfn $(<F) $@

$(B)/test_flac_ogg: tests/test_flac_ogg.c $(B)/libFLAC.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lFLAC -o $@
$(B)/test_flac_subframes: tests/test_flac_subframes.c $(B)/libFLAC.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lFLAC -o $@
$(B)/test_flac_compat: tests/test_flac_compat.c $(B)/libFLAC.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lFLAC -o $@
$(B)/test_flac_metadata: tests/test_flac_metadata.c $(B)/libFLAC.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lFLAC -o $@
$(B)/test_flac_edit: tests/test_flac_edit.c $(B)/libFLAC.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lFLAC -o $@
$(B)/test_flacxx_compat: tests/test_flacxx_compat.cpp $(FLAC_LINKS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Iinclude -fPIC $(LDFLAGS) $< -L$(B) $(ORIGIN) -lFLAC++ -lFLAC -o $@
$(B)/test_flacxx_metadata: tests/test_flacxx_metadata.cpp $(FLAC_LINKS)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -Iinclude -fPIC $(LDFLAGS) $< -L$(B) $(ORIGIN) -lFLAC++ -lFLAC -o $@

$(SHARED): $(AV_OBJECTS) $(B)/shared_codec.o $(B)/mpg123.o libav.map $(GDK_CONFIG)
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,libav.map $(filter %.o,$^) $(ALSA_LIBS) -lm -o $@

$(LAME_ABI): $(B)/lame.o lame.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-Bsymbolic-functions -Wl,-soname,$(@F) -Wl,--version-script,lame.map $< -lm -o $@

$(B)/test_lame_abi: tests/test_lame_abi.c $(LAME_ABI)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -l:$(notdir $(LAME_ABI)) -lm -o $@

.PHONY: test-lame-abi
test-lame-abi: $(B)/test_lame_abi
	$(B)/test_lame_abi
test: test-lame-abi

$(OPUS_ABI): $(B)/opus.o opus.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-Bsymbolic-functions -Wl,-soname,$(@F) -Wl,--version-script,opus.map $< -lm -o $@

$(B)/test_opus_abi: tests/test_opus_abi.c $(OPUS_ABI)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -l:$(notdir $(OPUS_ABI)) -lm -o $@

.PHONY: test-opus-abi
test-opus-abi: $(B)/test_opus_abi
	$(B)/test_opus_abi
test: test-opus-abi

$(MPG123_ABI): $(B)/mpg123.o mpg123.map Makefile
	$(CC) $(LDFLAGS) -shared -Wl,-z,defs -Wl,-soname,$(@F) -Wl,--version-script,mpg123.map $< -lm -o $@

$(SHARED_LINKS): $(SHARED)
	ln -sfn $(<F) $@

$(B):
	mkdir -p $(B)

$(B)/test_libav: tests/test_libav.c $(AV_ARCHIVES)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< $(AV_ARCHIVES) -lm -o $@
$(B)/test_libav_shared: tests/test_libav.c $(AV_LINKS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) $(AV_LIBS) -lm -o $@
$(B)/test_mov: tests/test_mov.c $(AV_ARCHIVES)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< $(AV_ARCHIVES) -lm -o $@
$(B)/test_mov_shared: tests/test_mov.c $(AV_LINKS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) $(AV_LIBS) -lm -o $@
$(B)/test_avfilter: tests/test_avfilter.c $(AV_ARCHIVES)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< $(AV_ARCHIVES) -lm -o $@
$(B)/test_avfilter_shared: tests/test_avfilter.c $(AV_LINKS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) $(AV_LIBS) -lm -o $@
$(B)/test_avdevice: tests/test_avdevice.c $(AV_ARCHIVES)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< $(AV_ARCHIVES) $(ALSA_LIBS) -lm -o $@
$(B)/test_avdevice_shared: tests/test_avdevice.c $(AV_LINKS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) $(AV_LIBS) -lm -o $@
$(B)/test_shared_codecs: tests/test_shared_codecs.c $(SHARED_LINKS)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lcats_png -lcats_wav -lcats_qtrle -lmpg123 -ldl -o $@
$(B)/test_pixbuf_module.so: tests/test_pixbuf_module.c $(B)/libgdk_pixbuf-2.0.so
	$(CC) $(CPPFLAGS) $(CFLAGS) $(GDK_CFLAGS) $(LDFLAGS) -shared -Wl,-z,defs $< -L$(B) $(ORIGIN) -lgdk_pixbuf-2.0 $(GDK_LIBS) -o $@
$(B)/test_gdk_pixbuf: tests/test_gdk_pixbuf.c $(B)/libgdk_pixbuf-2.0.so $(GDK_TEST_MODULE)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(GDK_CFLAGS) $(LDFLAGS) $< -L$(B) $(ORIGIN) -lgdk_pixbuf-2.0 $(GDK_LIBS) -o $@
test: $(B)/test_libav $(B)/test_libav_shared $(B)/test_mov $(B)/test_mov_shared $(B)/test_avfilter $(B)/test_avfilter_shared $(B)/test_shared_codecs $(GDK_TEST) $(GST_TEST) $(FLAC_TESTS) $(OGG_TEST) $(ALSA_TESTS)
	$(B)/test_libav
	$(B)/test_libav_shared
	$(B)/test_mov ../tests/fixtures/h264-aac-remux.mp4 ../tests/fixtures/h264-aac-fragmented.mp4 > $(B)/test_mov.log
	$(B)/test_mov_shared ../tests/fixtures/h264-aac-remux.mp4 ../tests/fixtures/h264-aac-fragmented.mp4 > $(B)/test_mov_shared.log
	cmp $(B)/test_mov.log $(B)/test_mov_shared.log
	tail -1 $(B)/test_mov.log
	$(B)/test_avfilter
	$(B)/test_avfilter_shared
	$(if $(ALSA_TESTS),$(B)/test_avdevice)
	$(if $(ALSA_TESTS),$(B)/test_avdevice_shared)
	$(B)/test_shared_codecs $(B)
	$(if $(GDK_TEST),$(GDK_TEST) $(abspath $(GDK_TEST_MODULE)))
	$(GST_TEST)
	$(B)/test_flac_compat
	$(B)/test_flac_metadata
	$(B)/test_flac_edit
	$(B)/test_flacxx_compat
	$(B)/test_flacxx_metadata
	$(B)/test_flac_ogg
	$(B)/test_flac_subframes
	$(OGG_TEST)

install: all
	install -Dpm0755 $(LAME_ABI) $(DESTDIR)$(LAME_INSTALL_LIBDIR)/$(notdir $(LAME_ABI))
	ln -sfn $(notdir $(LAME_ABI)) $(DESTDIR)$(LAME_INSTALL_LIBDIR)/libmp3lame.so
	install -Dpm0755 $(OPUS_ABI) $(DESTDIR)$(OPUS_INSTALL_LIBDIR)/$(notdir $(OPUS_ABI))
	ln -sfn $(notdir $(OPUS_ABI)) $(DESTDIR)$(OPUS_INSTALL_LIBDIR)/libopus.so
ifeq ($(WITH_GIFLIB),1)
	install -Dpm0755 $(GIFLIB_ABI) $(DESTDIR)$(GIFLIB_INSTALL_LIBDIR)/$(notdir $(GIFLIB_ABI))
	ln -sfn $(notdir $(GIFLIB_ABI)) $(DESTDIR)$(GIFLIB_INSTALL_LIBDIR)/libgif.so
endif
	install -Dpm0755 $(MPG123_ABI) $(DESTDIR)$(MPG123_INSTALL_LIBDIR)/$(notdir $(MPG123_ABI))
ifeq ($(WITH_PNG12),1)
	install -Dpm0755 $(PNG12_SHARED) $(DESTDIR)$(PNG12_INSTALL_LIBDIR)/$(notdir $(PNG12_SHARED))
	ln -sfn $(notdir $(PNG12_SHARED)) $(DESTDIR)$(PNG12_INSTALL_LIBDIR)/libpng12.so
endif
ifeq ($(WITH_SNDFILE),1)
	install -Dpm0755 $(SNDFILE_SHARED) $(DESTDIR)$(SNDFILE_INSTALL_LIBDIR)/$(notdir $(SNDFILE_SHARED))
	ln -sfn $(notdir $(SNDFILE_SHARED)) $(DESTDIR)$(SNDFILE_INSTALL_LIBDIR)/libsndfile.so
endif
ifeq ($(WITH_FDK_AAC),1)
	install -Dpm0755 $(FDK_AAC_SHARED) $(DESTDIR)$(FDK_INSTALL_LIBDIR)/$(notdir $(FDK_AAC_SHARED))
	ln -sfn $(notdir $(FDK_AAC_SHARED)) $(DESTDIR)$(FDK_INSTALL_LIBDIR)/libfdk-aac.so
endif
ifeq ($(WITH_LEGACY_AVDEVICE),1)
	install -Dpm0755 $(AVDEVICE_ABI) $(DESTDIR)$(AVDEVICE_INSTALL_LIBDIR)/$(notdir $(AVDEVICE_ABI))
endif
	install -Dpm0755 $(AVRESAMPLE_SHARED) $(DESTDIR)$(AVRESAMPLE_INSTALL_LIBDIR)/$(notdir $(AVRESAMPLE_SHARED))
	install -Dpm0755 $(POSTPROC_SHARED) $(DESTDIR)$(POSTPROC_INSTALL_LIBDIR)/$(notdir $(POSTPROC_SHARED))
ifeq ($(WITH_GDK_PIXBUF),1)
	install -Dpm0755 $(GDK_QUERY) $(DESTDIR)$(BINDIR)/gdk-pixbuf-query-loaders-64
endif
ifeq ($(WITH_FFPLAY),1)
	install -Dpm0755 $(FFPLAY) $(DESTDIR)$(BINDIR)/cats-ffplay
endif
ifeq ($(WITH_OGG),1)
	install -Dpm0755 $(OGG_SHARED) $(DESTDIR)$(OGG_INSTALL_LIBDIR)/$(notdir $(OGG_SHARED)).8.6
	ln -sfn $(notdir $(OGG_SHARED)).8.6 $(DESTDIR)$(OGG_INSTALL_LIBDIR)/$(notdir $(OGG_SHARED))
	ln -sfn $(notdir $(OGG_SHARED)) $(DESTDIR)$(OGG_INSTALL_LIBDIR)/libogg.so
endif
	install -d $(DESTDIR)$(LIBDIR)/cats-libav $(DESTDIR)$(INCLUDEDIR)/cats-libav
	install -pm0644 $(AV_ARCHIVES) $(DESTDIR)$(LIBDIR)/cats-libav/
	install -pm0755 $(SHARED) $(DESTDIR)$(LIBDIR)/cats-libav/
	cp -a $(SHARED_LINKS) $(GDK_SHARED) $(GDK_LINK) $(DESTDIR)$(LIBDIR)/cats-libav/
ifeq ($(WITH_GSTREAMER),1)
	install -d $(DESTDIR)$(GST_INSTALL_LIBDIR)
	cp -a $(GST_SHARED) $(GST_LINK) $(DESTDIR)$(GST_INSTALL_LIBDIR)/
endif
	install -d $(DESTDIR)$(FLAC_INSTALL_LIBDIR)
ifeq ($(FLAC_INSTALL_LIBDIR),$(LIBDIR))
	install -pm0755 $(FLAC_SHARED) $(DESTDIR)$(FLAC_INSTALL_LIBDIR)/$(notdir $(FLAC_SHARED)).0.0
	install -pm0755 $(FLACXX_SHARED) $(DESTDIR)$(FLAC_INSTALL_LIBDIR)/$(notdir $(FLACXX_SHARED)).0.0
	ln -sfn $(notdir $(FLAC_SHARED)).0.0 $(DESTDIR)$(FLAC_INSTALL_LIBDIR)/$(notdir $(FLAC_SHARED))
	ln -sfn $(notdir $(FLACXX_SHARED)).0.0 $(DESTDIR)$(FLAC_INSTALL_LIBDIR)/$(notdir $(FLACXX_SHARED))
else
	cp -a $(FLAC_SHARED) $(FLACXX_SHARED) $(FLAC_LINKS) $(DESTDIR)$(FLAC_INSTALL_LIBDIR)/
	cp -a include/FLAC include/FLAC++ $(DESTDIR)$(INCLUDEDIR)/cats-libav/
endif
	cp -a include/lib* include/mpg123.h include/fdk-aac include/ogg include/lame include/opus include/sndfile.h include/gif_lib.h $(GDK_HEADER) $(GST_HEADER) $(DESTDIR)$(INCLUDEDIR)/cats-libav/

clean:
	rm -rf $(B)
-include $(wildcard $(B)/*.d)
.PHONY: all static shared test install clean
