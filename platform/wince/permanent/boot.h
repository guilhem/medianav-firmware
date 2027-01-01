/* SPDX-License-Identifier: MIT */
#pragma once

#define HEALTH_EVENT L"MediaNav.913.Frame"

#ifndef MEDIANAV_SUPERVISED
#include "session.h"

#define LG_COPY LG_SYSTEM L"LGHome.exe"

/* A failed stop must never result in two owners of the display. */
enum Launch { FAILED, HEALTHY, STOP_UNKNOWN, STALLED };
enum Launch supervise(LPCTSTR path);
enum Launch watch_dashboard(void);
BOOL start_lg(void);
void select_dashboard(void);
#endif
