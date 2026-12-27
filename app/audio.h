/* SPDX-License-Identifier: MIT */
#pragma once

#include "dashboard.h"
#include "micom.h"

typedef struct {
    unsigned code, value, started;
    int status; /* 1 awaiting readback, 0 idle, -1 unconfirmed. */
} AudioCommand;

int audio_request(AudioCommand *command, enum LabAction action, MicomAudio observed, unsigned now);
void audio_update(AudioCommand *command, MicomAudio observed, unsigned now);
