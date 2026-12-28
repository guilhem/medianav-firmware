/* SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>
#include "dashboard.h"

/* Bit positions follow the dashboard actions. 84 is the projection voice/search key. */
static const uint32_t phone_codes[] = {88, 85, 87, 65538, 84};
enum { PHONE_KEY_COUNT = sizeof phone_codes / sizeof *phone_codes };
_Static_assert(LAB_VOICE - LAB_PREVIOUS + 1 == PHONE_KEY_COUNT, "Phone key slots");
void aa_phone_key(unsigned slot, int long_press);
void plat_phone_keys(unsigned mask);
void plat_playback(unsigned state);
void plat_phone_info(const LabPhoneInfo *info);
void plat_voice(int speaking);
