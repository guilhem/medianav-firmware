/* SPDX-License-Identifier: MIT */
/* Host stand-in for the parts of the CE windows.h that the player uses. */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef uint32_t DWORD;
typedef int32_t LONG;
typedef int BOOL;
typedef uint16_t WCHAR;
typedef const WCHAR *LPCTSTR;
typedef void *HANDLE, *LPVOID;
#define IMPORT
#define GENERIC_READ 0x80000000UL
#define OPEN_EXISTING 3
#define INVALID_HANDLE_VALUE ((HANDLE)-1)

HANDLE CreateFileW(LPCTSTR, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
BOOL ReadFile(HANDLE, LPVOID, DWORD, DWORD *, LPVOID);
BOOL CloseHandle(HANDLE);
DWORD GetFileAttributesW(LPCTSTR);
DWORD GetTickCount(void);
