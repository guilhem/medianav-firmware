/* SPDX-License-Identifier: MIT */
#include <stddef.h>

#include "dashboard.h"
#include "micom_radio.h"
#include <string.h>
enum { RADIO_TIMER = 4 };
#include "projection_wince.h"
enum { PROJECTION_TIMER = 3 };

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
    Handle process, thread;
    unsigned process_id, thread_id;
} ProcessInfo;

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
IMPORT unsigned GetFileAttributesW(const wchar_t *);
IMPORT int CreateProcessW(const wchar_t *, wchar_t *, void *, void *, int,
                          unsigned, void *, const wchar_t *, void *, ProcessInfo *);
IMPORT int GetExitCodeProcess(Handle, unsigned *);
IMPORT int CloseHandle(Handle);
IMPORT unsigned SetTimer(Handle, unsigned, unsigned, void *);
IMPORT int KillTimer(Handle, unsigned);
IMPORT Handle FindWindowW(const wchar_t *, const wchar_t *);
IMPORT unsigned GetModuleFileNameW(Handle, wchar_t *, unsigned);
IMPORT void NKDbgPrintfW(const wchar_t *, ...);

enum {
    WIDTH = 800, HEIGHT = 480,
    BI_BITFIELDS = 3, DIB_RGB_COLORS = 0, SRCCOPY = 0x00cc0020,
    WM_DESTROY = 0x0002, WM_PAINT = 0x000f, WM_CLOSE = 0x0010,
    WM_ERASEBKGND = 0x0014, WM_KEYDOWN = 0x0100, WM_LBUTTONDOWN = 0x0201,
    WM_LBUTTONUP = 0x0202, WM_MOUSEMOVE = 0x0200, MK_LBUTTON = 1,
    WM_TIMER = 0x0113, VK_ESCAPE = 0x1b, PLAYER_TIMER = 1, STILL_ACTIVE = 259
};

static const wchar_t player[] = L"\\Storage Card\\System\\SnurkPlayer.exe";
static Handle window, memory_dc, child;
static unsigned short *pixels;

static int poll_radio(enum LabAction action)
{
    const RadioStation *last = lab_radio();
    RadioStation station = {0};
    int flags, changed = 0;
    MicomAudio audio;
    enum MicomResult result = micom_radio_read(&station, &flags, &audio);
    static int previous = -1;
    if (flags >= 0 && flags != previous) {
        previous = flags;
        changed = lab_set_lights(!!(flags & MICOM_LIGHTS));
        NKDbgPrintfW(L"LAB AppMain lights=%d ignition=%d\n", !!(flags & MICOM_LIGHTS),
                     !!(flags & MICOM_IGNITION));
        if (changed && window)
            projection_night(lab_night());
    }
    if (result == MICOM_RETRY)
        return changed;
    /* After projection, select FM only if the manager still has no source. */
    static int on_radio;
    if (last && !on_radio && action == LAB_NONE && audio.source == 9)
        action = LAB_SOURCE_FM;
    on_radio = last != NULL;
    changed |= micom_control(action, audio);
    if (!last) {
        lab_set_radio(&station); /* The Home tile also needs the current band. */
        return changed;
    }
    if (station.khz == last->khz && !memcmp(station.ps, last->ps, sizeof station.ps) &&
        !memcmp(station.text, last->text, sizeof station.text))
        return changed;
    lab_set_radio(&station);
    return 1;
}

static int is_file(const wchar_t *path)
{
    unsigned attributes = GetFileAttributesW(path);
    return attributes != ~0u && !(attributes & 0x10); /* FILE_ATTRIBUTE_DIRECTORY */
}

static enum LabPlayer play(Handle hwnd, enum LabAction action)
{
    wchar_t clip[] = L"\\MD\\video.avi";
    wchar_t mkv[] = L"\\MD\\video.mkv";
    wchar_t *path = action == LAB_PLAY_AVI ? clip : mkv;
    ProcessInfo info;

    if (!is_file(path))
        return LAB_USB_MISSING;
    if (!SetTimer(hwnd, PLAYER_TIMER, 200, NULL))
        return LAB_PLAYER_ERROR;
    /* SnurkPlayer consumes a raw media path as its entire command line. */
    if (!CreateProcessW(player, path, NULL, NULL, 0, 0, NULL, NULL, NULL, &info)) {
        KillTimer(hwnd, PLAYER_TIMER);
        return LAB_PLAYER_ERROR;
    }
    CloseHandle(info.thread);
    child = info.process;
    return LAB_USB_READY;
}

static long window_proc(Handle hwnd, unsigned message, unsigned wparam, long lparam)
{
    switch (message) {
    case 0x8064:
        NKDbgPrintfW(L"LAB AppMain 0x8064 w=%08X l=%08X\n", wparam, (unsigned)lparam);
        if ((wparam & 0xffff) == 0x0300) {
            lab_micom_event(wparam >> 16, (unsigned)lparam);
            if (window && !projection_draw(pixels)) {
                lab_draw(pixels);
                InvalidateRect(hwnd, NULL, 0);
            }
        }
        return 0;
    case WM_PAINT: {
        Paint paint;
        Handle dc = BeginPaint(hwnd, &paint);
        if (dc) {
            BitBlt(dc, 0, 0, WIDTH, HEIGHT, memory_dc, 0, 0, SRCCOPY);
            EndPaint(hwnd, &paint);
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case LAB_FRAME:
        if (!projection_draw(pixels))
            lab_draw(pixels);
        InvalidateRect(hwnd, NULL, 0);
        return 0;
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN: {
        int x = (short)(unsigned long)lparam;
        int y = (short)((unsigned long)lparam >> 16);
        if ((unsigned)x < WIDTH && (unsigned)y < HEIGHT) {
            if (message == WM_MOUSEMOVE && !(wparam & MK_LBUTTON))
                return 0;
            int touch = message == WM_LBUTTONDOWN ? AA_TOUCH_DOWN :
                        message == WM_LBUTTONUP ? AA_TOUCH_UP : AA_TOUCH_MOVE;
            if (projection_touch(touch, x, y) || message != WM_LBUTTONDOWN)
                return 0;
            int night = lab_night(), volume = lab_volume();
            enum LabAction action = lab_tap(x, y);
            poll_radio(action);
            if (lab_night() != night)
                projection_night(lab_night());
            if (lab_volume() != volume)
                projection_volume();
            if (action >= LAB_RELAUNCH_PHONE && action <= LAB_NAVIGATION)
                projection_action(action);
            if (action == LAB_QUIT) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (!child && (action == LAB_PLAY_AVI || action == LAB_PLAY_MKV))
                lab_set_player(play(hwnd, action));
            lab_draw(pixels);
            InvalidateRect(hwnd, NULL, 0);
        }
        return 0;
    }
    case WM_TIMER:
        if (wparam == RADIO_TIMER && poll_radio(LAB_NONE)) {
            if (projection_draw(pixels))
                return 0;
            lab_draw(pixels);
            InvalidateRect(hwnd, NULL, 0);
        }
        if (wparam == PROJECTION_TIMER)
            projection_tick();
        if (wparam == PLAYER_TIMER && child) {
            unsigned status;
            if (!GetExitCodeProcess(child, &status))
                status = ~0u;
            if (status == STILL_ACTIVE)
                return 0;
            KillTimer(hwnd, PLAYER_TIMER);
            CloseHandle(child);
            child = NULL;
            NKDbgPrintfW(L"LAB PLAYER EXIT %u\n", status);
            lab_set_player(status ? LAB_PLAYER_ERROR : LAB_USB_READY);
            lab_draw(pixels);
            InvalidateRect(hwnd, NULL, 0);
        }
        return 0;
    case WM_KEYDOWN:
        if (wparam != VK_ESCAPE)
            break;
        /* Fall through to the normal close path. */
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, RADIO_TIMER);
        KillTimer(hwnd, PROJECTION_TIMER);
        projection_stop();
        if (child) {
            KillTimer(hwnd, PLAYER_TIMER);
            CloseHandle(child);
            child = NULL;
        }
        window = NULL;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

int WinMain(Handle instance, Handle previous, wchar_t *command, int show)
{
    static const wchar_t name[] = L"AppMain";
    static const BitmapInfo info = {
        .size = 40, .width = WIDTH, .height = -HEIGHT,
        .planes = 1, .bit_count = 16, .compression = BI_BITFIELDS,
        .masks = {0xf800, 0x07e0, 0x001f},
    };
    WindowClass klass = { .proc = window_proc, .instance = instance, .class_name = name };
    void *bits = NULL;
    Handle dib = NULL, previous_bitmap = NULL;
    Message msg;
    int status = 1;

    (void)previous;
    (void)command;
    (void)show;
    memory_dc = CreateCompatibleDC(NULL);
    if (!memory_dc)
        return status;
    dib = CreateDIBSection(memory_dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dib || !bits)
        goto cleanup;
    previous_bitmap = SelectObject(memory_dc, dib);
    if (!previous_bitmap)
        goto cleanup;
    pixels = bits;
    lab_reset();
    lab_set_radio(&(RadioStation){0});
    poll_radio(LAB_NONE);
    lab_set_phone(LAB_PHONE_UNPLUGGED, 0, LAB_UNREPORTED);
    if (is_file(player))
        lab_set_player(LAB_USB_READY);
    lab_draw(pixels);

    if (!RegisterClassW(&klass))
        goto cleanup;
    window = CreateWindowExW(0, name, name, 0x90000000u /* WS_VISIBLE | WS_POPUP */,
                             0, 0, WIDTH, HEIGHT, NULL, NULL, instance, NULL);
    if (!window)
        goto cleanup;
    wchar_t path[260];
    unsigned length = GetModuleFileNameW(NULL, path, 260);
    if (!length || length >= 260 || FindWindowW(name, NULL) != window) {
        NKDbgPrintfW(L"LAB AppMain FAIL identity\n");
        DestroyWindow(window);
        goto cleanup;
    }
    NKDbgPrintfW(L"LAB AppMain path=%s\n", path);
    NKDbgPrintfW(L"LAB AppMain manager=%d camera=%d\n",
                  !!FindWindowW(L"MGRMCM", NULL), !!FindWindowW(L"RVC WND", NULL));
    NKDbgPrintfW(L"LAB AppMain window ready\n");
    if (!SetTimer(window, RADIO_TIMER, 200, NULL)) {
        DestroyWindow(window);
        goto cleanup;
    }
    if (!SetTimer(window, PROJECTION_TIMER, 1000, NULL) || !projection_start(window)) {
        NKDbgPrintfW(L"LAB projection FAIL startup\n");
        DestroyWindow(window);
        goto cleanup;
    }
    while ((status = GetMessageW(&msg, NULL, 0, 0)) > 0)
        DispatchMessageW(&msg);
    if (!status)
        NKDbgPrintfW(L"LAB projection quit\n");
    if (window)
        DestroyWindow(window);

cleanup:
    if (previous_bitmap)
        SelectObject(memory_dc, previous_bitmap);
    DeleteDC(memory_dc);
    if (dib)
        DeleteObject(dib);
    return status < 0 ? 1 : status;
}
