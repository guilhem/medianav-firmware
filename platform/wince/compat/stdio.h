/* SPDX-License-Identifier: MIT */
#pragma once
#include <stddef.h>
#include <stdarg.h>
#include <string.h>

typedef struct FILE FILE;
__declspec(dllimport) size_t fwrite(const void *, size_t, size_t, FILE *);
__declspec(dllimport) int _vsnprintf(char *, size_t, const char *, va_list);
