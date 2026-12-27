/* SPDX-License-Identifier: MIT */
#pragma once
#include <string.h>

__declspec(dllimport) void *LocalAlloc(unsigned, size_t);
__declspec(dllimport) void *LocalFree(void *);
static inline void *malloc(size_t size) { return LocalAlloc(0, size); }
static inline void free(void *p) { if (p) LocalFree(p); }
