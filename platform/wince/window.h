/* SPDX-License-Identifier: MIT */
/* The WinCE MIPS ABI window declarations shared by the dashboard hosts. */
#pragma once
#include <stddef.h>

#include "dashboard.h"

/* The WinCE MIPS ABI declarations for the coredll imports used here. */
typedef void *Handle;
typedef long (*WindowProc)(Handle, unsigned, unsigned, long);

typedef struct {
    unsigned style;
    WindowProc proc;
    int class_extra, window_extra;
    Handle instance, icon, cursor, background;
    const wchar_t *menu_name, *class_name;
} WindowClass;

typedef struct {
    Handle window;
    unsigned message, wparam;
    long lparam;
    unsigned time;
    long x, y;
} Message;

typedef struct {
    Handle dc;
    int erase;
    long left, top, right, bottom;
    int restore, update;
    unsigned char reserved[32];
} Paint;

typedef struct {
    unsigned size;
    long width, height;
    unsigned short planes, bit_count;
    unsigned compression, image_size;
    long x_pixels_per_meter, y_pixels_per_meter;
    unsigned colors_used, colors_important;
    unsigned masks[3];
} BitmapInfo;

typedef struct {
    unsigned short year, month, weekday, day, hour, minute, second, millis;
} LocalTime;

_Static_assert(sizeof(WindowClass) == 40, "WinCE window class layout");
_Static_assert(sizeof(Message) == 28, "WinCE message layout");
_Static_assert(offsetof(BitmapInfo, masks) == 40, "WinCE DIB masks offset");
_Static_assert(sizeof(wchar_t) == 2, "WinCE wide characters");

#define IMPORT __declspec(dllimport)
IMPORT unsigned short RegisterClassW(const WindowClass *);
IMPORT Handle CreateWindowExW(unsigned, const wchar_t *, const wchar_t *,
                              unsigned, int, int, int, int, Handle, Handle,
                              Handle, void *);
IMPORT int DestroyWindow(Handle);
IMPORT long DefWindowProcW(Handle, unsigned, unsigned, long);
IMPORT int GetMessageW(Message *, Handle, unsigned, unsigned);
IMPORT long DispatchMessageW(const Message *);
IMPORT void PostQuitMessage(int);
IMPORT Handle BeginPaint(Handle, Paint *);
IMPORT int EndPaint(Handle, const Paint *);
IMPORT int InvalidateRect(Handle, const void *, int);
IMPORT Handle CreateCompatibleDC(Handle);
IMPORT Handle CreateDIBSection(Handle, const BitmapInfo *, unsigned, void **,
                               Handle, unsigned);
IMPORT Handle SelectObject(Handle, Handle);
IMPORT int DeleteObject(Handle);
IMPORT int DeleteDC(Handle);
IMPORT int BitBlt(Handle, int, int, int, int, Handle, int, int, unsigned);
IMPORT unsigned SetTimer(Handle, unsigned, unsigned, void *);
IMPORT int KillTimer(Handle, unsigned);
IMPORT Handle FindWindowW(const wchar_t *, const wchar_t *);
IMPORT void GetLocalTime(LocalTime *);
IMPORT int IsWindowVisible(Handle);
IMPORT int GetWindowRect(Handle, long *);

enum {
    WIDTH = 800, HEIGHT = 480,
    BI_BITFIELDS = 3, DIB_RGB_COLORS = 0, SRCCOPY = 0x00cc0020,
    WM_DESTROY = 0x0002, WM_PAINT = 0x000f, WM_CLOSE = 0x0010,
    WM_KILLFOCUS = 0x0008, WM_CANCELMODE = 0x001f, WM_CAPTURECHANGED = 0x0215,
    WM_ERASEBKGND = 0x0014, WM_KEYDOWN = 0x0100, WM_LBUTTONDOWN = 0x0201,
    WM_LBUTTONUP = 0x0202, WM_MOUSEMOVE = 0x0200, MK_LBUTTON = 1,
    WM_TIMER = 0x0113, VK_ESCAPE = 0x1b
};

static inline int update_clock(void)
{
    LocalTime now;
    GetLocalTime(&now);
    return lab_set_clock(now.hour, now.minute);
}

/* The 9.1.3 manager paints climate and other notices at this exact footprint. */
static inline int manager_banner(void)
{
    Handle manager = FindWindowW(L"MGRMCM", NULL);
    long r[4];
    return manager && IsWindowVisible(manager) && GetWindowRect(manager, r) &&
           r[0] == 108 && r[1] == 16 && r[2] == 690 && r[3] == 79;
}
