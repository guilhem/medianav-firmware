/* SPDX-License-Identifier: MIT */
/* Passive dashboard beside the stock interface. It reads shared state, paints its
   own window and sends nothing. Quit, Esc, WM_CLOSE, the reversing camera, a lost
   supervisor and any UI failure end it. */
#include "session.h"

#include "view.h"
#include "micom_radio.h"
#include "window.h"

IMPORT BOOL ShowWindow(HWND, int);

enum { TICK_TIMER = 1, TICK_MS = 100, POLL_TICKS = 2, BEAT_TICKS = 5 };

static Handle memory_dc;
static unsigned short *pixels;
static int failed;
static const LabRequest idle = {0};

static void fail(Handle hwnd, const wchar_t *operation, DWORD error)
{
    NKDbgPrintfW(L"LAB preview FAIL %s last=%u\n", operation, (unsigned)error);
    failed = 1;
    DestroyWindow(hwnd);
}

/* Phone controls stay local in the full dashboard, so this view covers them. */
static const LabRect *phone_area(void)
{
    static const LabRect card = {406, 88, 370, 224}, content = {24, 88, 752, 295};
    return ui.page == HOME ? &card : ui.page == MEDIA ? &content : NULL;
}

static int inside(const LabRect *r, int x, int y)
{
    return r && x >= r->x && x < r->x + r->width && y >= r->y && y < r->y + r->height;
}

static void draw(void)
{
    lab_draw(pixels);
    const LabRect *r = phone_area();
    if (!r)
        return;
    fill(*r, p->base);
    panel(*r);
    int middle = r->y + r->height / 2;
    centered((LabRect){r->x, middle - 40, r->width, 40}, TITLE, "Android Auto", p->ink);
    centered((LabRect){r->x, middle, r->width, 40}, BODY, tr(T_UNAVAILABLE), p->low);
}

static void refresh(Handle hwnd)
{
    draw();
    if (!InvalidateRect(hwnd, NULL, 0))
        fail(hwnd, L"InvalidateRect", GetLastError());
}

static long window_proc(Handle hwnd, unsigned message, unsigned wparam, long lparam)
{
    switch (message) {
    case WM_PAINT: {
        if (!view_active()) {
            DestroyWindow(hwnd);
            return 0;
        }
        Paint paint;
        Handle dc = BeginPaint(hwnd, &paint);
        if (!dc) {
            fail(hwnd, L"BeginPaint", GetLastError());
            return 0;
        }
        int painted = BitBlt(dc, 0, 0, WIDTH, HEIGHT, memory_dc, 0, 0, SRCCOPY);
        DWORD error = painted ? 0 : GetLastError();
        int ended = EndPaint(hwnd, &paint);
        if (!painted)
            fail(hwnd, L"BitBlt", error);
        else if (!ended)
            fail(hwnd, L"EndPaint", GetLastError());
        else if (!preview_painted()) {
            /* A stop or reverse can arrive during a successful paint. */
            NKDbgPrintfW(L"MN preview paint cancelled\n");
            DestroyWindow(hwnd);
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_TIMER: {
        static unsigned ticks;
        if (!view_active()) {
            DestroyWindow(hwnd);
            return 0;
        }
        ++ticks;
        int changed = lab_set_banner(manager_banner());
        changed |= update_clock();
        if (!(ticks % POLL_TICKS))
            changed |= micom_poll(idle);
        if (changed)
            refresh(hwnd);
        else if (!(ticks % BEAT_TICKS) && !InvalidateRect(hwnd, NULL, 0))
            fail(hwnd, L"InvalidateRect", GetLastError());
        return 0;
    }
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
    case WM_KILLFOCUS:
        if (lab_cancel())
            refresh(hwnd);
        break;
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN: {
        int x = (short)(unsigned long)lparam;
        int y = (short)((unsigned long)lparam >> 16);
        if (message == WM_MOUSEMOVE && !(wparam & MK_LBUTTON))
            return 0;
        if ((unsigned)x >= WIDTH || (unsigned)y >= HEIGHT ||
            (message == WM_LBUTTONDOWN && inside(phone_area(), x, y))) {
            if (lab_cancel())
                refresh(hwnd);
            return 0;
        }
        if (message != WM_LBUTTONUP) {
            if (message == WM_LBUTTONDOWN ? lab_press(x, y) : lab_move(x, y))
                refresh(hwnd);
            return 0;
        }
        /* Quit is the only request honoured. Everything else stays in this view. */
        if (lab_release(x, y).kind == LAB_QUIT)
            DestroyWindow(hwnd);
        else
            refresh(hwnd);
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam != VK_ESCAPE)
            break;
        /* Fall through to the normal close path. */
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, TICK_TIMER);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

int preview(HINSTANCE instance)
{
    static const wchar_t name[] = PREVIEW_CLASS;
    static const BitmapInfo info = {
        .size = 40, .width = WIDTH, .height = -HEIGHT,
        .planes = 1, .bit_count = 16, .compression = BI_BITFIELDS,
        .masks = {0xf800, 0x07e0, 0x001f},
    };
    WindowClass klass = { .proc = window_proc, .instance = instance, .class_name = name };
    void *bits = NULL;
    Handle dib = NULL, previous = NULL, window;
    Message msg;
    int status = 1;

    failed = 0;
    memory_dc = CreateCompatibleDC(NULL);
    if (!memory_dc)
        return status;
    dib = CreateDIBSection(memory_dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dib || !bits)
        goto cleanup;
    previous = SelectObject(memory_dc, dib);
    if (!previous)
        goto cleanup;
    pixels = bits;
    lab_reset();
    lab_set_phone(LAB_PHONE_ERROR, 0, LAB_UNREPORTED);
    lab_set_banner(manager_banner());
    update_clock();
    micom_poll(idle);
    draw();

    if (!RegisterClassW(&klass))
        goto cleanup;
    window = CreateWindowExW(0, name, name, 0x80000000u /* WS_POPUP, initially hidden */,
                             0, 0, WIDTH, HEIGHT, NULL, NULL, instance, NULL);
    if (!window)
        goto cleanup;
    if (!start_view()) {
        DestroyWindow(window);
        status = 0;
        goto cleanup;
    }
    ShowWindow(window, 5 /* SW_SHOW */);
    if (!IsWindowVisible(window))
        fail(window, L"IsWindowVisible", GetLastError());
    else if (!SetTimer(window, TICK_TIMER, TICK_MS, NULL))
        fail(window, L"SetTimer", GetLastError());
    while ((status = GetMessageW(&msg, NULL, 0, 0)) > 0)
        DispatchMessageW(&msg);
    if (status < 0)
        fail(window, L"GetMessageW", GetLastError());
    status = failed;

cleanup:
    if (previous)
        SelectObject(memory_dc, previous);
    DeleteDC(memory_dc);
    if (dib)
        DeleteObject(dib);
    return status;
}
