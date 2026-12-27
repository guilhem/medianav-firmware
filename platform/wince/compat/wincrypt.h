/* SPDX-License-Identifier: MIT */
#pragma once
#include <windows.h>

typedef DWORD HCRYPTPROV;
#define PROV_RSA_FULL 1
#define CRYPT_VERIFYCONTEXT 0xf0000000UL
#define CRYPT_SILENT 0x40
#define CryptAcquireContext CryptAcquireContextW
IMPORT BOOL CryptAcquireContextW(HCRYPTPROV *, LPCTSTR, LPCTSTR, DWORD, DWORD);
IMPORT BOOL CryptGenRandom(HCRYPTPROV, DWORD, BYTE *);
IMPORT BOOL CryptReleaseContext(HCRYPTPROV, DWORD);
