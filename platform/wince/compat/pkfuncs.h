/* SPDX-License-Identifier: MIT */
#ifndef LAB_PKFUNCS_H
#define LAB_PKFUNCS_H
#include <windows.h>
IMPORT LPVOID AllocPhysMem(DWORD, DWORD, DWORD, DWORD, ULONG *);
IMPORT BOOL FreePhysMem(LPVOID);
#endif
