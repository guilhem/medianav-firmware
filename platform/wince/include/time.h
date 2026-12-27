/* SPDX-License-Identifier: MIT */
#pragma once
/* The lab uses minmea's raw fields. The linker drops its Unix time conversion. */
typedef long long time_t;
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year; };
struct timespec { time_t tv_sec; long tv_nsec; };
/* shortcut: fail Unix conversion until a CE runtime supplies timegm. */
static inline time_t timegm(struct tm *value) { (void)value; return (time_t)-1; }
