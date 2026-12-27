/* SPDX-License-Identifier: MIT */
#pragma once
#define abs(value) __builtin_abs(value)
__declspec(dllimport) long strtol(const char *, char **, int);
