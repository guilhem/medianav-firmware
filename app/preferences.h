/* SPDX-License-Identifier: MIT */
#pragma once

/* A versioned dashboard snapshot. Excludes vehicle state and phone identity. */
typedef struct { unsigned char bytes[16]; } Preferences;

Preferences preferences_capture(unsigned sequence);
int preferences_sequence(const Preferences *record); /* -1 for an invalid record. */
void preferences_restore(const Preferences *record);
int preferences_error(int failed);
