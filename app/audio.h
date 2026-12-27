/* SPDX-License-Identifier: MIT */
#pragma once
#include "dashboard.h"

typedef struct {
    unsigned code, value, started;
    int status; /* 1 awaiting readback, 0 idle, -1 unconfirmed. */
    int band, setting;
    unsigned previous;
} AudioCommand;

int audio_request(AudioCommand *command, LabRequest request, const MicomAudio *observed, unsigned now);
void audio_update(AudioCommand *command, const MicomAudio *observed, unsigned now);
