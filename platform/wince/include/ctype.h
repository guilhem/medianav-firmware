/* SPDX-License-Identifier: MIT */
#pragma once
/* NMEA input uses ASCII. */
static inline int isdigit(int c) { return c >= '0' && c <= '9'; }
static inline int isprint(int c) { return c >= 0x20 && c <= 0x7e; }
