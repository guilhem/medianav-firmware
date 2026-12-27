/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include "micom_radio.h"

enum MicomResult micom_radio_read(RadioStation *out, int *flags)
{
    /* On CE a zero maximum size opens an existing named object or fails.
       Only the read-only view is used. The emulator also checks the missing-manager case. */
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READONLY,
                                        0, 0, L"MgrMcmShm");
    const void *view = mapping && GetLastError() == ERROR_ALREADY_EXISTS
        ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, MICOM_SIZE) : NULL;
    enum MicomResult result = micom_decode(out, view, MICOM_SIZE);
    if (flags)
        *flags = micom_flags(view, MICOM_SIZE);
    if (view)
        UnmapViewOfFile(view);
    if (mapping)
        CloseHandle(mapping);
    return result;
}
