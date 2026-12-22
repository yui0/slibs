# Copyright © 2026 Yuichiro Nakada / Project cats-codec
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
#
# SPDX-License-Identifier: MPL-2.0

CC     ?= cc
CFLAGS ?= -std=c99 -Os -Wall -Wno-misleading-indentation -Wno-maybe-uninitialized -Iinclude

SPECFILE     ?= cats-codec.spec
# Spec Version is %{build_date} (Tokyo date); mirror it when rpmspec is missing.
RPM_NAME     := $(shell rpmspec -q --srpm --qf '%{name}\n' $(SPECFILE) 2>/dev/null | head -n1)
RPM_VERSION  := $(shell rpmspec -q --srpm --qf '%{version}\n' $(SPECFILE) 2>/dev/null | head -n1)
RPM_RELEASE  := $(shell rpmspec -q --srpm --qf '%{release}\n' $(SPECFILE) 2>/dev/null | head -n1)
ifeq ($(strip $(RPM_NAME)),)
RPM_NAME := $(shell awk '/^Name:/{print $$2; exit}' $(SPECFILE))
endif
ifeq ($(strip $(RPM_VERSION)),)
RPM_VERSION := $(shell TZ=Asia/Tokyo date +%Y%m%d)
endif
ifeq ($(strip $(RPM_RELEASE)),)
RPM_RELEASE := $(shell awk '/^Release:/{print $$2; exit}' $(SPECFILE))
endif
DIST_NAME    := $(RPM_NAME)-$(RPM_VERSION)
TARBALL      := $(DIST_NAME).tar
RPMBUILD_DIR := $(CURDIR)/rpmbuild
ALSA_HEADER  ?= $(firstword $(wildcard libs/include/alsa.h third_party/slibs/alsa.h ../alsa.h))
RPM_DIST     := $(CURDIR)/.rpm-dist
PREFIX       ?= /usr/local
DESTDIR      ?=

.PHONY: all test clean install libs dist-src rpm srpm lpdf
all: build/cats-ffmpeg build/cats-ffprobe

WITH_FFPLAY ?= $(shell pkg-config --exists sdl2 && echo 1 || echo 0)
ifeq ($(WITH_FFPLAY),1)
all: build/cats-ffplay
.PHONY: build/cats-ffplay
build/cats-ffplay: | cli-libs
	$(MAKE) -C libs build/cats-ffplay
	@mkdir -p build
	ln -sfn ../libs/build/cats-ffplay $@
endif

WITH_LMPLAYER ?= $(shell pkg-config --exists glfw3 gl alsa && echo 1 || echo 0)
ifeq ($(WITH_LMPLAYER),1)
all: build/lmplayer
.PHONY: build/lmplayer
build/lmplayer: | cli-libs
	$(MAKE) -C libs build/lmplayer WITH_LMPLAYER=1
	@mkdir -p build
	ln -sfn ../libs/build/lmplayer $@
endif

CLI_ARCHIVES := libavformat.a libavcodec.a libavfilter.a libswscale.a libswresample.a libavutil.a
CLI_LIBS := $(addprefix libs/build/,$(CLI_ARCHIVES))
CLI_DEPS := $(wildcard include/*.h libs/*.c libs/*.h libs/include/*/*.h libs/include/libcats/*.def)

.PHONY: cli-libs
cli-libs:
	$(MAKE) -C libs $(addprefix build/,$(CLI_ARCHIVES))

build/cats-ffmpeg: cats-ffmpeg.c Makefile libs/Makefile $(CLI_DEPS) | cli-libs
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -Ilibs/include $(LDFLAGS) $< $(CLI_LIBS) -lm -o $@

build/cats-ffprobe: build/cats-ffmpeg
	ln -sfn $(<F) $@

build/%: examples/%.c $(wildcard include/*.h)
	@mkdir -p build
	$(CC) $(CFLAGS) $< -lm -o $@

# Optional (not in `all`, `test` or the RPM): luna-ui PDF viewer/annotator reference build using the cairo-based include/cats_pdf.h.
lpdf: build/lpdf
build/lpdf: lpdf.c include/cats_pdf.h
	@mkdir -p build
	$(CC) -O2 -std=gnu11 -Iinclude -Ithird_party/luna-ui $< -o $@ $$(pkg-config --cflags --libs glfw3 gio-2.0 cairo cairo-ft freetype2) -lGL -lm

test: build/api_test build/video_test build/avc_test build/avif_test build/heic_test build/raw_test build/dsd_test build/visual_test build/all_headers build/cats-ffmpeg build/cats-ffprobe
	./build/api_test
	./build/video_test
	./build/avc_test
	./build/avif_test tests/fixtures
	./build/heic_test
	./build/raw_test
	./build/dsd_test
	./build/visual_test
	./build/cats-ffmpeg -y -i tests/fixtures/hevc-intra.hevc build/hevc.ppm
	./build/cats-ffmpeg -y -i tests/fixtures/heic-still.heic build/heic.ppm
	cmp build/hevc.ppm build/heic.ppm
	./build/all_headers && echo "all headers in one translation unit: ok"
	./build/cats-ffmpeg -formats > /dev/null && echo "cats-ffmpeg: ok"
	printf 'P6\n1 1\n255\n\000\000\000' > build/probe.ppm
	test "$$(./build/cats-ffprobe -v error -show_entries stream=width,height -of csv=p=0 build/probe.ppm)" = '1,1'
	for input in tests/fixtures/h264-aac-remux.mp4 tests/fixtures/h264-aac-fragmented.mp4; do \
	  printf '0,h264,video,32,32\n1,aac,audio,44100,1\n' | \
	    { ./build/cats-ffprobe -v error -show_entries stream=index,codec_name,codec_type,width,height,sample_rate,channels -of csv=p=0 "$$input" > build/probe-mp4.csv && cmp - build/probe-mp4.csv; } || exit 1; \
	done
	./build/cats-ffmpeg -y -i tests/fixtures/h264-aac-remux.mp4 -map 0:a:0 -map 0:v:0 -c copy build/remux.mp4
	printf '0,aac\n1,h264\n' > build/remux-expected.csv
	./build/cats-ffprobe -show_entries stream=index,codec_name -of csv=p=0 build/remux.mp4 > build/remux.csv
	cmp build/remux-expected.csv build/remux.csv
	./build/cats-ffmpeg -y -i tests/fixtures/h264-aac-fragmented.mp4 -map 0 -c copy build/remux-fragmented.mp4
	printf '0,h264\n1,aac\n' > build/remux-fragmented-expected.csv
	./build/cats-ffprobe -show_entries stream=index,codec_name -of csv=p=0 build/remux-fragmented.mp4 > build/remux-fragmented.csv
	cmp build/remux-fragmented-expected.csv build/remux-fragmented.csv
	test "$$(./build/cats-ffprobe -select_streams a:0 -show_entries stream=index -of csv=p=0 - < tests/fixtures/h264-aac-remux.mp4)" = 1
	test "$$(./build/cats-ffprobe -select_streams v:1 -show_entries stream=index:format=nb_streams -of json tests/fixtures/h264-aac-remux.mp4)" = '{"programs":[],"streams":[],"format":{"nb_streams":2}}'
	printf 'P6\n2 1\n255\n\377\000\000\000\377\000' > build/filter.ppm
	printf 'P6\n2 1\n255\n\000\377\000\377\000\000' > build/filter-expected.ppm
	./build/cats-ffmpeg -y -i build/filter.ppm -vf hflip,vflip build/filter-out.ppm
	cmp build/filter-expected.ppm build/filter-out.ppm
	printf 'RIFF\050\000\000\000WAVEfmt \020\000\000\000\001\000\001\000\100\037\000\000\200\076\000\000\002\000\020\000data\004\000\000\000\350\003\030\374' > build/filter.wav
	printf '\364\001\014\376' > build/filter-expected.s16le
	./build/cats-ffmpeg -y -i build/filter.wav -af volume=0.5 build/filter-out.wav
	tail -c 4 build/filter-out.wav | cmp build/filter-expected.s16le -
	./build/cats-ffmpeg -y -i build/filter.ppm build/test.jp2
	./build/cats-ffmpeg -y -i build/test.jp2 -c:v libopenjpeg build/test.j2k
	./build/cats-ffmpeg -y -i build/test.j2k build/test-jpeg2000.ppm
	cmp build/filter.ppm build/test-jpeg2000.ppm
	$(CC) $(CFLAGS) -Iinclude tests/bitperfect_test.c -lm -o build/bitperfect_test
	./build/bitperfect_test
	$(CC) $(CFLAGS) tests/lmaudio_test.c -lm -o build/lmaudio_test
	./build/lmaudio_test
	$(MAKE) -C libs test

libs:
	$(MAKE) -C libs

install: build/cats-ffmpeg build/cats-ffprobe
	install -Dpm0755 build/cats-ffmpeg $(DESTDIR)$(PREFIX)/bin/cats-ffmpeg
	ln -sfn cats-ffmpeg $(DESTDIR)$(PREFIX)/bin/cats-ffprobe
	install -d $(DESTDIR)$(PREFIX)/include/cats-codec
	install -pm0644 include/*.h $(DESTDIR)$(PREFIX)/include/cats-codec/
	$(MAKE) -C libs install DESTDIR="$(DESTDIR)" PREFIX="$(PREFIX)"

dist-src:
	rm -rf $(RPM_DIST) $(TARBALL)
	mkdir -p $(RPM_DIST)/$(DIST_NAME)
	tar -C . \
	  --exclude-vcs \
	  --exclude='.rpm-dist' \
	  --exclude='rpmbuild' \
	  --exclude='build' \
	  --exclude='$(DIST_NAME)' \
	  --exclude='$(TARBALL)' \
	  --exclude='*.tar' \
	  --exclude='*.tar.gz' \
	  --exclude='*.rpm' \
	  -cf - . | tar -C $(RPM_DIST)/$(DIST_NAME) -xf -
	install -m 0644 "$(ALSA_HEADER)" "$(RPM_DIST)/$(DIST_NAME)/libs/include/alsa.h"
	tar -C $(RPM_DIST) -cf $(TARBALL) $(DIST_NAME)
	rm -rf $(RPM_DIST)
	@echo "Created $(TARBALL)"

rpm: dist-src
	@command -v rpmbuild >/dev/null || { echo 'rpmbuild is required (dnf install rpm-build)'; exit 1; }
	rm -rf $(RPMBUILD_DIR)
	mkdir -p $(RPMBUILD_DIR)/BUILD $(RPMBUILD_DIR)/BUILDROOT $(RPMBUILD_DIR)/RPMS \
	         $(RPMBUILD_DIR)/SOURCES $(RPMBUILD_DIR)/SPECS $(RPMBUILD_DIR)/SRPMS
	cp -f $(TARBALL) $(RPMBUILD_DIR)/SOURCES/
	cp -f $(SPECFILE) $(RPMBUILD_DIR)/SPECS/
	rpmbuild -bb $(RPMBUILD_OPTS) --define "_topdir $(RPMBUILD_DIR)" $(RPMBUILD_DIR)/SPECS/$(notdir $(SPECFILE))
	@find $(RPMBUILD_DIR)/RPMS -name '*.rpm' -exec cp -f {} . \;
	@ls -1 $(RPM_NAME)-*.rpm

srpm: dist-src
	@command -v rpmbuild >/dev/null || { echo 'rpmbuild is required (dnf install rpm-build)'; exit 1; }
	mkdir -p $(RPMBUILD_DIR)/BUILD $(RPMBUILD_DIR)/BUILDROOT $(RPMBUILD_DIR)/RPMS \
	         $(RPMBUILD_DIR)/SOURCES $(RPMBUILD_DIR)/SPECS $(RPMBUILD_DIR)/SRPMS
	cp -f $(TARBALL) $(RPMBUILD_DIR)/SOURCES/
	cp -f $(SPECFILE) $(RPMBUILD_DIR)/SPECS/
	rpmbuild -bs --define "_topdir $(RPMBUILD_DIR)" $(RPMBUILD_DIR)/SPECS/$(notdir $(SPECFILE))
	@find $(RPMBUILD_DIR)/SRPMS -name '*.src.rpm' -exec cp -f {} . \;

clean:
	rm -rf build $(RPMBUILD_DIR) $(RPM_DIST)
	$(MAKE) -C libs clean
	rm -f $(TARBALL) $(RPM_NAME)-*.rpm
