/* SPDX-License-Identifier: MIT */
/* Fixed CE launcher for a provisioned lab image. No installer or shell. */
#include "boot.h"

IMPORT DWORD GetWindowThreadProcessId(HWND, DWORD *);
IMPORT BOOL TerminateProcess(HANDLE, DWORD);

static HANDLE pulse;
static Process child;
static LPCTSTR lg_command;

static BOOL start(LPCTSTR path, LPCTSTR args)
{
    if (!CreateProcessW(path, args, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &child)) {
        NKDbgPrintfW(L"MN boot cannot start %s error=%u\n", path, (unsigned)GetLastError());
        return FALSE;
    }
    CloseHandle(child.thread);
    return TRUE;
}

BOOL start_lg(void)
{
    NKDbgPrintfW(L"MN boot LG\n");
    if (!start(LG_COPY, lg_command))
        return FALSE;
    CloseHandle(child.process);
    return TRUE;
}

static enum Launch observe(BOOL trial)
{
    DWORD started = GetTickCount(), last = started, first = 0;
    unsigned beats = 0;
    BOOL stalled = FALSE;
    while (WaitForSingleObject(child.process, 0) == WAIT_TIMEOUT) {
        DWORD wait = WaitForSingleObject(pulse, 200);
        DWORD now = GetTickCount();
        if (wait != WAIT_TIMEOUT && wait != 0)
            break;
        /* CE can defer the first paint while the rear camera owns the display. */
        if (camera_visible()) {
            started = last = now;
            beats = 0;
            continue;
        }
        if (!wait) {
            DWORD pid = 0;
            HWND app = FindWindowW(L"AppMain", NULL);
            if (app && GetWindowThreadProcessId(app, &pid) && pid == child.pid) {
                if (!beats || now - last > 1000) {
                    beats = 0;
                    first = now;
                }
                last = now;
                beats++;
                if (trial && beats >= 10 && now - first >= 3000 && IsWindowVisible(app)
                    && WaitForSingleObject(child.process, 0) == WAIT_TIMEOUT)
                    return HEALTHY;
            }
        }
        if (trial ? now - started >= 15000 : now - last >= 8000) {
            stalled = TRUE;
            break;
        }
    }
    /* A voluntary exit can coincide with the last heartbeat deadline. */
    BOOL forced = WaitForSingleObject(child.process, 0) == WAIT_TIMEOUT &&
                  TerminateProcess(child.process, 1);
    BOOL gone = WaitForSingleObject(child.process, 2000) == 0;
    CloseHandle(child.process);
    CloseHandle(pulse);
    NKDbgPrintfW(L"MN boot stopped=%d\n", gone);
    if (!gone)
        return STOP_UNKNOWN;
    return stalled && forced ? STALLED : FAILED;
}

enum Launch supervise(LPCTSTR path)
{
    SetLastError(0);
    pulse = CreateEventW(NULL, FALSE, FALSE, HEALTH_EVENT);
    if (!pulse)
        return FAILED;
    if (GetLastError() == ERROR_ALREADY_EXISTS || !start(path, NULL)) {
        CloseHandle(pulse);
        return FAILED;
    }
    enum Launch result = observe(TRUE);
    if (result == HEALTHY)
        NKDbgPrintfW(L"MN boot responsive\n");
    return result;
}

enum Launch watch_dashboard(void)
{
    return observe(FALSE);
}

int WinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *command, int show)
{
    (void)instance; (void)previous; (void)show;
    /* LG exits with status zero if we drop MicomManager's launch arguments. */
    lg_command = command;
    SetLastError(0);
    HANDLE owner = CreateMutexW(NULL, FALSE, L"MediaNav.913.Launcher");
    if (!owner || GetLastError() == ERROR_ALREADY_EXISTS || FindWindowW(L"AppMain", NULL))
        return 1;
    select_dashboard();
    return 0;
}
