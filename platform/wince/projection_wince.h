/* SPDX-License-Identifier: MIT */
#pragma once
#include "aa.h"
#include "dashboard.h"

enum { LAB_FRAME = 0x8001 };
int projection_start(void *window);
void projection_stop(void);
int projection_draw(unsigned short *pixels, int covered);
int projection_touch(int action, int x, int y);
void projection_night(int enabled);
void projection_driving(unsigned restrictions);
void projection_volume(void);
void projection_action(enum LabAction action);
void projection_tick(void);
