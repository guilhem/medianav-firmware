/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include "audio.h"
#include "micom_radio.h"
#ifdef MEDIANAV_PREVIEW
static int control(LabRequest request, const MicomAudio *a)
{
    (void)request;
    return lab_set_audio(a, 0, 0);
}
#else
#include "policy.h"

IMPORT HWND FindWindowW(const wchar_t *, const wchar_t *);
IMPORT BOOL PostMessageW(HWND, unsigned, unsigned, long);

static int returning;
static HWND manager;

void micom_return_to_radio(void)
{
    returning = 1;
}

static int post(HWND target, unsigned code, unsigned value)
{
    /* Sender 0x15, four-byte scalar. A queued message still needs readback. */
    unsigned w = code << 16 | (code == 0xb7 || code == 0x6d || code == 0x6e ? 0x1500 : 0x1504);
    int posted = PostMessageW(target, 0x8064, w, value);
    NKDbgPrintfW(L"LAB AppMain request w=%08X value=%u status=%d\n", w, value, posted ? 1 : -1);
    return posted;
}

/* MicomManager owns the hands-free echo canceller and both PCM devices. */
void micom_voice(int on)
{
    static HWND active;
    if (active != manager)
        active = NULL;
    if (manager && on != !!active && post(manager, 0x67, on))
        active = on ? manager : NULL;
}

void micom_ready(void)
{
    /* The manager defers steering keys until AppMain announces its window. */
    if (manager)
        post(manager, 0xb7, 0);
}

static int control(LabRequest request, const MicomAudio *a)
{
    static AudioCommand command;
    static int enabled = -1;
    if (enabled < 0)
        enabled = policy_audio();
    HWND target = enabled ? FindWindowW(L"MGRMCM", NULL) : NULL;
    if (target != manager) {
        command.status = 0;
        manager = target;
    }
    unsigned now = GetTickCount();
    audio_update(&command, a, now);
    if (returning && a->source >= 0 && !lab_standby()) {
        /* Preserve an active source when the phone lets go of the screen. */
        if (request.kind == LAB_NONE && a->source == 9)
            request = (LabRequest){LAB_SOURCE, SRC_FM};
        returning = 0;
    }
    if (target && !lab_standby() && audio_request(&command, request, a, now)) {
        if (!post(target, command.code, command.value) ||
            (command.code == 0x64 && !command.value && a->band != command.band &&
             !post(target, 0x65, command.band)))
            command.status = -1;
    }
    int changed = lab_set_audio(a, target != NULL && a->source >= 0, command.status);
    if (changed) {
        NKDbgPrintfW(L"LAB AppMain audio source=%d volume=%d band=%d khz=%u status=%d\n",
                     a->source, a->volume, a->band, a->station.khz, command.status);
        NKDbgPrintfW(L"LAB AppMain tuner preset=%d list=%d scan=%d progress=%d ps=%d text=%d\n",
                     a->preset, a->listed, a->scanning, a->progress, !!a->station.ps[0], !!a->station.text[0]);
        NKDbgPrintfW(L"LAB AppMain settings auto=%d tone=%d,%d,%d,%d,%d rds=%d,%d,%d\n",
                     a->setting[AUTO_VOLUME], a->setting[FADER], a->setting[BALANCE],
                     a->setting[BASS], a->setting[MID], a->setting[TREBLE],
                     a->setting[RDS], a->setting[TRAFFIC], a->setting[REGIONAL]);
    }
    return changed;
}

#endif

static HANDLE open_mapping(const wchar_t *name)
{
    /* A zero maximum size opens an existing named object or fails on CE. */
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READONLY, 0, 0, name);
    if (mapping && GetLastError() != ERROR_ALREADY_EXISTS) {
        CloseHandle(mapping);
        return NULL;
    }
    return mapping;
}

int micom_poll(LabRequest request)
{
    HANDLE mapping = open_mapping(L"MgrMcmShm");
    const void *view = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, MICOM_SIZE) : NULL;
    static MicomAudio audio;
    Vehicle vehicle;
    int valid = vehicle_read(&vehicle, view, MICOM_SIZE);
    enum MicomResult result = micom_audio(&audio, view, MICOM_SIZE);
    if (result == MICOM_RETRY)
        result = micom_audio(&audio, view, MICOM_SIZE);
    if (view)
        UnmapViewOfFile(view);
    if (mapping)
        CloseHandle(mapping);
    int changed = 0;
    if (valid != MICOM_RETRY) {
        static int previous = -1;
        if (vehicle.flags != previous) {
            previous = vehicle.flags;
            if (previous >= 0)
                NKDbgPrintfW(L"LAB AppMain lights=%d ignition=%d\n",
                             !!(previous & MICOM_LIGHTS), !!(previous & MICOM_IGNITION));
        }
        changed = lab_set_vehicle(&vehicle);
        if (changed) {
            const Trip *trip = &vehicle.trip;
            NKDbgPrintfW(L"LAB AppMain trip distance=%d avg=%d total=%d speed=%d score=%d\n",
                         trip->distance_tenths, trip->consumption_tenths, trip->total_tenths,
                         trip->speed_tenths, trip->score_overall);
        }
    }
    if (result != MICOM_RETRY)
        changed |= control(request, &audio);
    return changed;
}
