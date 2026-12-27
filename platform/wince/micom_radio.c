/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include "micom_radio.h"

IMPORT HWND FindWindowW(const wchar_t *, const wchar_t *);
IMPORT BOOL PostMessageW(HWND, unsigned, unsigned, long);

enum MicomResult micom_radio_read(RadioStation *out, int *flags, MicomAudio *audio)
{
    /* On CE a zero maximum size opens an existing named object or fails.
       Only the read-only view is used. The emulator also checks the missing-manager case. */
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READONLY,
                                        0, 0, L"MgrMcmShm");
    const void *view = mapping && GetLastError() == ERROR_ALREADY_EXISTS
        ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, MICOM_SIZE) : NULL;
    enum MicomResult result = micom_decode(out, view, MICOM_SIZE);
    *flags = micom_flags(view, MICOM_SIZE);
    micom_audio(audio, view, MICOM_SIZE);
    if (result == MICOM_FM && !audio->band)
        audio->khz = out->khz;
    if (view)
        UnmapViewOfFile(view);
    if (mapping)
        CloseHandle(mapping);
    return result;
}

int micom_control(enum LabAction action, MicomAudio a)
{
    static AudioCommand command;
    static HWND manager;
    static int enabled = -1;
    if (enabled < 0) {
        /* Only the disposable QEMU fixture supplies this marker. */
        DWORD attr = GetFileAttributesW(L"\\Storage Card\\System\\qemu-audio.lab");
        enabled = attr != (DWORD)-1 && !(attr & 0x10);
    }
    HWND target = enabled ? FindWindowW(L"MGRMCM", NULL) : NULL;
    if (target != manager) {
        command.status = 0;
        manager = target;
    }
    if (!target)
        a.source = a.volume = -1;
    unsigned now = GetTickCount();
    audio_update(&command, a, now);
    if (target && audio_request(&command, action, a, now)) {
        /* Sender 0x15, four-byte scalar. A queued message still needs readback. */
        unsigned w = command.code << 16 | 0x1504;
        if (!PostMessageW(target, 0x8064, w, command.value) ||
            (action == LAB_SOURCE_FM && a.source != 0 && a.band == 1 &&
             !PostMessageW(target, 0x8064, 0x00651504, 0)))
            command.status = -1;
        NKDbgPrintfW(L"LAB AppMain request w=%08X value=%u status=%d\n", w, command.value, command.status);
    }
    static unsigned khz;
    int changed = lab_set_audio(a.source, a.volume, command.status);
    if (changed || khz != a.khz) {
        khz = a.khz;
        NKDbgPrintfW(L"LAB AppMain audio source=%d volume=%d band=%d khz=%u status=%d\n",
                     a.source, a.volume, a.band, khz, command.status);
    }
    return changed;
}
