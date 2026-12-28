/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include "dashboard.h"
#include "blue_service.h"
#include "micom_radio.h"
#include "policy.h"

IMPORT HWND FindWindowW(const wchar_t *, const wchar_t *);
IMPORT BOOL PostMessageW(HWND, unsigned, unsigned, long);

/* The original service owns both objects. Open only existing mappings. */
static int exists(const wchar_t *name)
{
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READONLY, 0, 0, name);
    if (!mapping)
        return 0;
    int found = GetLastError() == ERROR_ALREADY_EXISTS;
    CloseHandle(mapping);
    return found;
}

static Bluetooth bt;
static HWND service;
static DWORD sent_at;

enum { REPLY_MS = 2000, VISIBLE_MS = 120000 };
static int pin, paired_before; /* pin stays set until Blue.exe confirms it is hidden again. */
static int enable_unanswered;
static DWORD pair_at, reconnect_at, retry_after;
enum { RECONNECT_MS = 6000, CONNECT_TIMEOUT_MS = 30000 };
static int streaming; /* A2DP streaming was requested for the Bluetooth source. */

static HWND target(void)
{
    HWND window = FindWindowW(L"BLUE", NULL);
    return window ? window : FindWindowW(NULL, L"BLUE");
}

static void query(enum BlueQuery request)
{
    sent_at = GetTickCount();
    int posted = PostMessageW(service, 0x8070, request, 0);
    if (request == BLUE_STATUS) {
        if (posted && bt.status == BLUE_READY)
            bt.status = BLUE_RECHECK; /* Keep active call priority until the result. */
        else
            blue_reset(&bt, posted ? BLUE_WAITING : BLUE_TIMEOUT);
    } else
        bt.paired = -1;
    NKDbgPrintfW(L"LAB Bluetooth query=%d posted=%d\n", request == BLUE_COUNT, posted);
}

static int post_visibility(int on)
{
    pair_at = GetTickCount();
    return PostMessageW(service, 0x8070, 0x01010901, pin << 16 | on);
}

static void hide(void)
{
    if (bt.visibility != BLUE_ABORTING)
        bt.visibility = BLUE_CLOSING;
    bt.pin = 0;
    post_visibility(0);
}

void bluetooth_pair(int on)
{
    if (!on) {
        if (pin)
            hide();
    } else if (!pin && service && bt.status == BLUE_READY && bt.paired >= 0) {
        int fresh = policy_pairing_pin();
        pin = fresh > 0 ? fresh : 0;
        paired_before = bt.paired;
        if (pin && post_visibility(1)) {
            enable_unanswered = 1;
            bt.visibility = BLUE_OPENING;
            bt.pin = pin;
        } else {
            pin = 0;
            bt.visibility = BLUE_PAIR_FAILED;
        }
    }
    lab_set_bluetooth(&bt);
}

static int blue_post(unsigned opcode, unsigned value)
{
    int posted = PostMessageW(service, 0x8070, opcode, value);
    NKDbgPrintfW(L"LAB Bluetooth command=%08X value=%u posted=%d\n", opcode, value, posted);
    return posted;
}

void bluetooth_command(int command)
{
    unsigned value, opcode = blue_command(&bt, command, &value);
    if (!opcode || !service || target() != service)
        return;
    blue_post(opcode, value);
}

/* Follow the source MicomManager reports, whoever selected it. */
static void follow_source(void)
{
    int wanted = lab_bluetooth_source() && bt.remote == 1 && bt.call == BLUE_IDLE;
    if (wanted != streaming && bt.remote == 1 &&
        !blue_post(wanted ? 0x01070502 : 0x01070503, 0))
        return;
    streaming = wanted;
}

int bluetooth_poll(int listener, int refresh)
{
    static int previous = -1;
    int present = exists(L"BlueEarth") && exists(L"BlueEarthBrowse");
    HWND next = present && listener ? target() : NULL;
    if (present != previous || next != service) {
        previous = present;
        service = next;
        pin = enable_unanswered = streaming = retry_after = 0; /* A new or vanished Blue.exe holds no request of ours. */
        blue_reset(&bt, present ? BLUE_STARTED : BLUE_ABSENT);
        NKDbgPrintfW(L"LAB AppMain Bluetooth service=%d\n", present);
    }
    if (service) {
        DWORD age = GetTickCount() - sent_at;
        if ((bt.status == BLUE_WAITING || bt.status == BLUE_RECHECK) && age >= 2000) {
            blue_reset(&bt, BLUE_TIMEOUT);
            NKDbgPrintfW(L"LAB Bluetooth readiness timeout\n");
        }
        int retry = bt.status == BLUE_TIMEOUT || bt.status == BLUE_OFFLINE;
        if (bt.status == BLUE_STARTED || (retry && (refresh || age >= 10000)) ||
            (bt.status == BLUE_READY && refresh))
            query(BLUE_STATUS);
        /* Let Blue tear down the other profiles before requesting its automatic reconnect. */
        if (retry_after && bt.status == BLUE_READY && !pin && GetTickCount() - reconnect_at >= retry_after) {
            reconnect_at = GetTickCount();
            retry_after = blue_post(0x01010501, 0) ? CONNECT_TIMEOUT_MS : RECONNECT_MS;
        }
        follow_source();
        if (pin) {
            /* BLUE_HIDDEN here means a readiness reset dropped the pairing: disable now. */
            DWORD elapsed = GetTickCount() - pair_at;
            if (bt.visibility == BLUE_OPENING && elapsed >= REPLY_MS)
                bt.visibility = BLUE_ABORTING;
            if (bt.visibility == BLUE_HIDDEN ||
                elapsed >= (bt.visibility == BLUE_VISIBLE ? VISIBLE_MS : REPLY_MS))
                hide();
        }
    }
    micom_voice(bt.call == BLUE_TALKING && bt.car_audio == 1);
    return lab_set_bluetooth(&bt);
}

int bluetooth_receive(unsigned event, unsigned value)
{
    if (!service || target() != service)
        return 0;
    if (event == 0x04010901 && enable_unanswered) {
        enable_unanswered = 0;
        if (bt.visibility != BLUE_OPENING)
            return 0; /* Late enable reply: it must not confirm the disable sent after it. */
    }
    /* Blue has exhausted its paired list. Retry only after an abnormal loss. */
    if (retry_after && event == 0x04010507) {
        retry_after = RECONNECT_MS;
        reconnect_at = GetTickCount();
        NKDbgPrintfW(L"LAB Bluetooth reconnect failed\n");
        return 0;
    }
    Bluetooth old = bt;
    if (!blue_event(&bt, event, value))
        return 0;
    if (event == 0x03040701) {
        retry_after = (value & 0xffff) == 1 ? RECONNECT_MS : 0;
        reconnect_at = GetTickCount();
    } else if (bt.hands_free == 1 || event == 0x04010901 || bt.paired == 0)
        retry_after = 0;
    if (old.call != bt.call || old.car_audio != bt.car_audio || old.remote != bt.remote)
        NKDbgPrintfW(L"LAB Bluetooth call=%d audio=%d remote=%d\n", bt.call, bt.car_audio, bt.remote);
    if (event == 0x04010702) {
        NKDbgPrintfW(L"LAB Bluetooth paired=%d\n", bt.paired);
        if (pin && bt.visibility < BLUE_CLOSING && bt.paired > paired_before)
            hide();
    }
    if (event == 0x04010901) {
        NKDbgPrintfW(L"LAB Bluetooth visible=%d\n", bt.visibility == BLUE_VISIBLE);
        if (bt.visibility == BLUE_ABORTING)
            hide();
        if (bt.visibility == BLUE_HIDDEN || bt.visibility == BLUE_PAIR_FAILED)
            pin = 0;
    }
    if (event == 0x03040101 || event == 0x03040701)
        NKDbgPrintfW(L"LAB Bluetooth hands_free=%d\n", bt.hands_free);
    if (event == 0x04010d01) {
        NKDbgPrintfW(L"LAB Bluetooth ready=%d\n", bt.status == BLUE_READY);
        if (bt.status == BLUE_READY)
            query(BLUE_COUNT);
    }
    return lab_set_bluetooth(&bt);
}
