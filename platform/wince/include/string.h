/* SPDX-License-Identifier: MIT */
#pragma once
#include <stddef.h>

__declspec(dllimport) void *memmove(void *, const void *, size_t);
__declspec(dllimport) void *memcpy(void *, const void *, size_t);
__declspec(dllimport) void *memset(void *, int, size_t);
__declspec(dllimport) int memcmp(const void *, const void *, size_t);
__declspec(dllimport) size_t strlen(const char *);
