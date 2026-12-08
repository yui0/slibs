/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#ifndef CATS_LIBAVDEVICE_H
#define CATS_LIBAVDEVICE_H
#include "../libavformat/avformat.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LIBAVDEVICE_VERSION_MAJOR 55
#define LIBAVDEVICE_VERSION_MINOR 10
#define LIBAVDEVICE_VERSION_MICRO 100
#define LIBAVDEVICE_VERSION_INT ((LIBAVDEVICE_VERSION_MAJOR << 16) | (LIBAVDEVICE_VERSION_MINOR << 8) | LIBAVDEVICE_VERSION_MICRO)

typedef struct AVDeviceInfo {
  char *device_name;
  char *device_description;
} AVDeviceInfo;

typedef struct AVDeviceInfoList {
  AVDeviceInfo **devices;
  int nb_devices;
  int default_device;
} AVDeviceInfoList;

unsigned avdevice_version(void);
const char *avdevice_configuration(void);
const char *avdevice_license(void);
void avdevice_register_all(void);
const AVInputFormat *av_input_audio_device_next(const AVInputFormat *current);
const AVOutputFormat *av_output_audio_device_next(const AVOutputFormat *current);
int avdevice_list_devices(AVFormatContext *s, AVDeviceInfoList **devices);
int avdevice_list_input_sources(const AVInputFormat *device, const char *name,
                                AVDictionary *options, AVDeviceInfoList **devices);
int avdevice_list_output_sinks(const AVOutputFormat *device, const char *name,
                               AVDictionary *options, AVDeviceInfoList **devices);
void avdevice_free_list_devices(AVDeviceInfoList **devices);

#ifdef __cplusplus
}
#endif
#endif
