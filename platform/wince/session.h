/* SPDX-License-Identifier: MIT */
#pragma once
#include <windows.h>

#define LG_SYSTEM L"\\Storage Card\\System\\"
#define LG_APP LG_SYSTEM L"AppMain.exe"
#define PREVIEW_CLASS L"MediaNavPreview"

enum Phase { STARTING = 1, PROMPT, CHECKING, OPENING, LIVE, STOPPING, STOPPED };
enum StockStatus { STOCK_MATCH, STOCK_CHANGED, STOCK_UNREADABLE, STOCK_RESIDUE, STOCK_CANCELLED };
HANDLE reserve_activity(LPCTSTR name);
enum StockStatus check_stock(const volatile LONG *phase);
BOOL check_image(LPCTSTR path, BYTE image[32]);

typedef struct {
    HANDLE process, thread;
    DWORD pid, tid;
} Process;

IMPORT BOOL CreateProcessW(LPCTSTR, LPCTSTR, void *, void *, BOOL, DWORD, void *, LPCTSTR,
                           void *, Process *);
IMPORT HWND FindWindowW(LPCTSTR, LPCTSTR);
IMPORT BOOL IsWindowVisible(HWND);
IMPORT HWND GetForegroundWindow(void);
IMPORT BOOL SetForegroundWindow(HWND);
IMPORT long SendMessageW(HWND, unsigned, unsigned, long);

int preview(HINSTANCE instance);
BOOL start_view(void);
BOOL view_active(void);
BOOL preview_painted(void);

static inline BOOL camera_visible(void)
{
    HWND rvc = FindWindowW(L"RVC WND", NULL);
    return rvc && IsWindowVisible(rvc);
}
