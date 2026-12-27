/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>
#include "dashboard.h"

/* Bit positions follow the dashboard actions from previous through navigation. */
enum { PHONE_KEY_COUNT = 4 };
static const uint32_t phone_codes[PHONE_KEY_COUNT] = {88, 85, 87, 65538};
void aa_phone_key(unsigned slot, int down);
void plat_phone_keys(unsigned mask);
void plat_playback(unsigned state);
void plat_phone_info(const LabPhoneInfo *info);
