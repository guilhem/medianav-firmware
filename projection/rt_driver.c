/* SPDX-License-Identifier: MIT */
/* Only the first port exists in the emulator. No address supplied by the caller. */
#define AAU_IOControl stream_control
#include "aausb.c"
#undef AAU_IOControl
#include "rt_driver.h"

BOOL AAU_IOControl(DWORD ctx, DWORD code, PBYTE in, DWORD in_len, PBYTE out, DWORD out_len, PDWORD got)
{
    if (code != LAB_ATTACHED)
        return stream_control(ctx, code, in, in_len, out, out_len, got);
    if (!got || !out || out_len != sizeof(DWORD) || in_len)
        return FALSE;
    *got = 0;
    EnterCriticalSection(&io);
    if (opened && !host.taken &&
        (KSEG1(CTL_PHYS)[0x1C / 4] & HOST_CLOCKS) == HOST_CLOCKS) {
        DWORD present = host.regs[0x54 / 4] & 1;
        memcpy(out, &present, sizeof present);
        *got = sizeof present;
    }
    LeaveCriticalSection(&io);
    return *got != 0;
}
