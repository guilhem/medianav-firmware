/* SPDX-License-Identifier: MIT */
#pragma once
#include <windows.h>
#define AAU_STICK L"\\MD"
#define AAU_DLL L"\\Temp\\aa\\rtaausb.dll"

typedef BOOL (*AccessoryTask)(HANDLE);
BOOL with_accessory_driver(AccessoryTask task);
int accessory_attached(HANDLE device);
BOOL start_accessory(HANDLE device);
int connect_accessory(HANDLE device, DWORD timeout);
BOOL stop_accessory(HANDLE device);
BOOL read_stick(void);
