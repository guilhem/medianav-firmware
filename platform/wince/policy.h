/* SPDX-License-Identifier: MIT */
#pragma once
#include <rtaa/tls.h>

int policy_audio(void);
int policy_bluetooth(void);
int policy_preferences(void);
int policy_pairing_pin(void); /* 1000..9999, or -1 without secure randomness. */
int policy_phone(rtaa_tls_config *tls);
int google_phone(rtaa_tls_config *tls);
