/* SPDX-License-Identifier: MIT */
#include <stddef.h>

#include "dashboard.h"
#include "micom_radio.h"
#include "policy.h"
#include "preferences_wince.h"
#include "blue_service.h"
#include "local_audio.h"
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
    WM_KILLFOCUS = 0x0008, WM_CANCELMODE = 0x001f, WM_CAPTURECHANGED = 0x0215,
    WM_ERASEBKGND = 0x0014, WM_KEYDOWN = 0x0100, WM_LBUTTONDOWN = 0x0201,
    WM_LBUTTONUP = 0x0202, WM_MOUSEMOVE = 0x0200, MK_LBUTTON = 1,
    WM_TIMER = 0x0113, VK_ESCAPE = 0x1b, PLAYER_TIMER = 1, STILL_ACTIVE = 259
};

static const wchar_t player[] = L"\\Storage Card\\System\\SnurkPlayer.exe";
static Handle window, memory_dc, child;
static unsigned short *pixels;

static int camera, projected;
static Handle bluetooth_window;
static const LabRequest idle = {0};
static LabRequest usb_pending;
static int usb_busy;

typedef struct {
    unsigned short year, month, weekday, day, hour, minute, second, millis;
} LocalTime;
IMPORT void GetLocalTime(LocalTime *);
IMPORT int IsWindowVisible(Handle);
IMPORT int GetWindowRect(Handle, long *);
IMPORT Handle GetForegroundWindow(void);

static int update_clock(void)
{
    LocalTime now;
    GetLocalTime(&now);
    return lab_set_clock(now.hour, now.minute);
}

/* The 9.1.3 manager paints climate and other notices in the same window.
   Reserve its exact footprint without moving the window or interpreting its content. */
static int update_banner(void)
{
    Handle manager = FindWindowW(L"MGRMCM", NULL);
    long r[4];
    int visible = manager && IsWindowVisible(manager) && GetWindowRect(manager, r) &&
                  r[0] == 108 && r[1] == 16 && r[2] == 690 && r[3] == 79;
    if (!lab_set_banner(visible))
        return 0;
    NKDbgPrintfW(L"LAB AppMain banner=%d\n", visible);
    return 1;
}

static int camera_active(void)
{
    static int last_visible = -1;
    Handle rvc = FindWindowW(L"RVC WND", NULL);
    int visible = rvc && IsWindowVisible(rvc);
    if (visible != last_visible) {
        last_visible = visible;
        NKDbgPrintfW(L"LAB AppMain camera visible=%d foreground=%d\n", visible,
                     rvc && rvc == GetForegroundWindow());
    }
    int changed = visible != camera;
    camera = visible;
    return changed;
}

static int usb_update(void)
{
    static int resume;
    /* DirectShow can dispatch a timer while it opens or closes a graph. */
    if (usb_busy)
        return 0;
    usb_busy = 1;
    enum UsbRoute route = lab_usb_route();
    /* Preserve position across standby and source changes, including manual pause. */
    if (route == USB_ABSENT)
        resume = 0;
    else if (route != USB_ROUTED && local_audio_status()->state == LOCAL_PLAYING) {
        local_audio_toggle();
        resume = local_audio_status()->state == LOCAL_PAUSED;
    }
    if (usb_pending.kind && (route != USB_PENDING || usb_pending.kind == LAB_USB_STOP)) {
        LabRequest request = usb_pending;
        usb_pending = idle;
        resume = 0;
        if (request.kind == LAB_USB_STOP)
            local_audio_stop();
        else if (request.kind == LAB_USB_SCAN)
            local_audio_scan();
        else if (route == USB_ROUTED && !camera && !child) {
            switch (request.kind) {
            case LAB_USB_TOGGLE: local_audio_toggle(); break;
            case LAB_USB_SKIP: local_audio_skip(request.value); break;
            case LAB_USB_TRACK: local_audio_play(request.value); break;
            default: break;
            }
        }
    } else if (resume && route == USB_ROUTED && !camera && !child) {
        resume = 0;
        if (local_audio_status()->state == LOCAL_PAUSED)
            local_audio_toggle();
    }
    int changed = local_audio_tick(route != USB_ABSENT);
    usb_busy = 0;
    if (!changed)
        return 0;
    const LocalAudioStatus *s = local_audio_status();
    lab_set_usb(s, local_audio_title);
    NKDbgPrintfW(L"LAB AppMain USB tracks=%d track=%d state=%d error=%d repeat=%d shuffle=%d second=%u scanning=%d partial=%d\n",
                 s->count, s->track, s->state, s->error, s->repeat, s->shuffle, s->elapsed_ms / 1000,
                 s->scanning, s->partial);
    return 1;
}

static void refresh(void)
{
    if (!window)
        return;
    /* An incoming call covers the projection so that it can be answered natively. */
    int call = lab_bluetooth_ringing();
    projected = projection_draw(pixels, camera || lab_standby() || call) && !call;
    usb_update();
    if (camera || (projected && !lab_standby()))
        lab_cancel();
    if (camera)
        return;
    if (!projected || lab_standby())
        lab_draw(pixels);
    InvalidateRect(window, NULL, 0);
}

static int poll_radio(LabRequest request)
{
    int night = lab_night(), silent = lab_silent();
    int changed = micom_poll(request);
    if (window && silent != lab_silent())
        projection_volume();
    if (window && night != lab_night())
        projection_night(lab_night());
    return changed;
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

static void dispatch(Handle hwnd, LabRequest request)
{
    switch (request.kind) {
    case LAB_BLUE_REFRESH:
        bluetooth_poll(!!bluetooth_window, 1);
        projection_volume();
        break;
    case LAB_BLUE_PAIR:
        bluetooth_pair(request.value);
        break;
    case LAB_BLUE_COMMAND:
        bluetooth_command(request.value);
        break;
    case LAB_USB_TOGGLE:
    case LAB_USB_SKIP:
    case LAB_USB_TRACK:
        usb_pending = request;
        if (lab_usb_route() == USB_SELECT)
            request = (LabRequest){LAB_SOURCE, SRC_USB};
        break;
    case LAB_PLAY_AVI:
    case LAB_PLAY_MKV:
        if (usb_busy)
            return;
        usb_pending = (LabRequest){LAB_USB_STOP, 0};
        usb_update();
        break;
    case LAB_USB_STOP:
    case LAB_USB_SCAN:
        usb_pending = request;
        break;
    case LAB_USB_REPEAT: local_audio_set_repeat(request.value); break;
    case LAB_USB_SHUFFLE: local_audio_set_shuffle(request.value); break;
    default: break;
    }
    poll_radio(request);
    if (request.kind >= LAB_RELAUNCH_PHONE && request.kind <= LAB_VOICE)
        projection_action(request);
    if (request.kind == LAB_QUIT) {
        DestroyWindow(hwnd);
        return;
    }
    if (!child && (request.kind == LAB_PLAY_AVI || request.kind == LAB_PLAY_MKV))
        lab_set_player(play(hwnd, request.kind));
    refresh();
}

static long bluetooth_proc(Handle hwnd, unsigned message, unsigned wparam, long lparam)
{
    if (message == 0x8066) {
        if (bluetooth_receive(wparam, (unsigned)lparam)) {
            projection_volume();
            refresh();
        }
        return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

static long window_proc(Handle hwnd, unsigned message, unsigned wparam, long lparam)
{
    switch (message) {
    case 0x8064:
        NKDbgPrintfW(L"LAB AppMain 0x8064 w=%08X l=%08X\n", wparam, (unsigned)lparam);
        if ((wparam & 0xffff) == 0x0300) {
            unsigned code = wparam >> 16;
            int silent = lab_silent();
            lab_micom_event(code, (unsigned)lparam);
            if (window && silent != lab_silent())
                projection_volume();
            if (code == 0x6f && (unsigned)lparam <= 1)
                camera = lparam;
            if (code == 0x75 && window && !camera)
                dispatch(hwnd, lab_key((unsigned)lparam, projected));
            else
                refresh();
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
        refresh();
        return 0;
    case WM_CANCELMODE:
    case WM_CAPTURECHANGED:
    case WM_KILLFOCUS:
        if (lab_cancel())
            refresh();
        break;
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN: {
        int x = (short)(unsigned long)lparam;
        int y = (short)((unsigned long)lparam >> 16);
        if (message == WM_MOUSEMOVE && !(wparam & MK_LBUTTON))
            return 0;
        if ((unsigned)x >= WIDTH || (unsigned)y >= HEIGHT || camera) {
            if (lab_cancel())
                refresh();
            return 0;
        }
        int touch = message == WM_LBUTTONDOWN ? AA_TOUCH_DOWN :
                    message == WM_LBUTTONUP ? AA_TOUCH_UP : AA_TOUCH_MOVE;
        if (!lab_standby() && !lab_bluetooth_ringing() && projection_touch(touch, x, y)) {
            lab_cancel();
            return 0;
        }
        if (message != WM_LBUTTONUP) {
            int changed = message == WM_LBUTTONDOWN && update_banner();
            changed |= message == WM_LBUTTONDOWN ? lab_press(x, y) : lab_move(x, y);
            if (changed)
                refresh();
            return 0;
        }
        update_banner();
        int night = lab_night(), volume = lab_volume();
        LabRequest request = lab_release(x, y);
        if (lab_night() != night)
            projection_night(lab_night());
        if (lab_volume() != volume)
            projection_volume();
        dispatch(hwnd, request);
        return 0;
    }
    case WM_TIMER:
        if (wparam == RADIO_TIMER) {
            static unsigned ticks;
            int changed = update_banner();
            if (!(ticks++ & 1))
                changed |= camera_active() | poll_radio(idle);
            changed |= preferences_tick(0);
            changed |= usb_update();
            if (changed)
                refresh();
        }
        if (wparam == PROJECTION_TIMER) {
            projection_tick();
            if (update_clock() | bluetooth_poll(!!bluetooth_window, 0)) {
                projection_volume();
                refresh();
            }
        }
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
            refresh();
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
        micom_voice(0);
        bluetooth_pair(0); /* Never leave the unit visible without its timer. */
        if (bluetooth_window)
            DestroyWindow(bluetooth_window);
        KillTimer(hwnd, RADIO_TIMER);
        KillTimer(hwnd, PROJECTION_TIMER);
        preferences_tick(1);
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
    preferences_load();
    update_clock();
    camera_active();
    poll_radio(idle);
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
    if (!SetTimer(window, RADIO_TIMER, 100, NULL)) {
        DestroyWindow(window);
        goto cleanup;
    }
    if (!SetTimer(window, PROJECTION_TIMER, 1000, NULL) || !projection_start(window)) {
        NKDbgPrintfW(L"LAB projection FAIL startup\n");
        DestroyWindow(window);
        goto cleanup;
    }
    if (policy_bluetooth()) {
        WindowClass blue = {.proc = bluetooth_proc, .instance = instance, .class_name = L"HOMER"};
        if (RegisterClassW(&blue))
            bluetooth_window = CreateWindowExW(0, blue.class_name, blue.class_name, 0x80000000u,
                                              0, 0, 1, 1, NULL, NULL, instance, NULL);
        NKDbgPrintfW(L"LAB Bluetooth listener=%d\n", !!bluetooth_window);
    }
    micom_ready();
    while ((status = GetMessageW(&msg, NULL, 0, 0)) > 0)
        DispatchMessageW(&msg);
    if (window)
        DestroyWindow(window);

cleanup:
    local_audio_shutdown();
    if (previous_bitmap)
        SelectObject(memory_dc, previous_bitmap);
    DeleteDC(memory_dc);
    if (dib)
        DeleteObject(dib);
    if (!status)
        NKDbgPrintfW(L"LAB projection quit\n");
    return status < 0 ? 1 : status;
}
