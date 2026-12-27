/* SPDX-License-Identifier: MIT */
#pragma once
typedef long long time_t;
time_t time(time_t *);
struct timespec { time_t tv_sec; long tv_nsec; };
