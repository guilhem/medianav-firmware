/* SPDX-License-Identifier: MIT */
#pragma once
#include <windows.h>

/* All session operations are serialized by the CE dashboard's core lock. */
int rt_init(void);
int rt_begin(HANDLE dev, int night, unsigned restrictions);
void rt_driving(unsigned restrictions);
int rt_poll(void);
void rt_end(void);
