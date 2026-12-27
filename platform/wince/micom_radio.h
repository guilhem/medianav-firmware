/* SPDX-License-Identifier: MIT */
#pragma once
#include "dashboard.h"

/* CE window thread only. */
void micom_ready(void);
int micom_poll(LabRequest request);
void micom_return_to_radio(void);
int bluetooth_poll(void);
