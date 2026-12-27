/* SPDX-License-Identifier: MIT */
#pragma once
#include "audio.h"

/* Poll and dispatch only from the CE window thread. */
enum MicomResult micom_radio_read(RadioStation *out, int *flags, MicomAudio *audio);
int micom_control(enum LabAction action, MicomAudio audio);
