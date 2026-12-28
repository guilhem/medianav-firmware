/* SPDX-License-Identifier: MIT */
/* Connect the RT receiver to the Windows CE dashboard. */
#include "accessory_wince.h"
#include "dashboard.h"
#include "mix.h"
#include "micom_radio.h"
#include "phone_media.h"
#include "projection_wince.h"
#include "video.h"
#include "win.h"
#include "ehci.h"
#include <aausb.h>
#include <wait.h>
#include "rt_session.h"
#include <rtaa_wince.h>
#include <rtaa/receiver.h>

IMPORT BOOL PostMessageW(HWND, unsigned, unsigned, long);
int audio_session_end(void);
static HWND window;
static HANDLE mutex, port;
static VideoDecoder *decoder;
static DWORD waiting_since;
static int retried, failed;

/* The window thread takes only ui. The other threads take the core lock
   first, then release ui before decoding or calling the phone. */
static CRITICAL_SECTION ui;
static HWAVEOUT outputs[3];
static AudioMix mix;
static void apply_mix(void);
int audio_speech_pending(void);
static HANDLE wake, closing, worker, controller, active;
static enum View { OFF, NATIVE, WAITING, PROJECTED, RETRY } view;
/* The port watcher owns the link. Only a live session can own video focus. */
static enum LabPhone link = LAB_PHONE_UNPLUGGED;
static int relaunch;
static unsigned short frames[2][AA_WIDTH * AA_HEIGHT];
static int front, displayed, pressed, night;
static struct Touch { int action, x, y; } release_touch;
/* No validated parked signal is available on this head unit. */
static unsigned driving = RTAA_DRIVING_RESTRICTED;
static unsigned phone_keys;
static enum LabPlayback playback;
static LabPhoneInfo phone_info = {.battery = -1};
static struct Controls {
    int night_changed, driving_changed, resume, tick, count, long_press;
    DWORD down_at;
    unsigned key;
    DWORD key_at;
    struct Touch touches[3]; /* DOWN, latest MOVE, UP */
} pending;

void core_lock(void) { WaitForSingleObject(mutex, INFINITE); }
void core_unlock(void) { ReleaseMutex(mutex); }
FILE *record_open(const char *name) { (void)name; return NULL; }
uint64_t plat_time_us(void) { return (uint64_t)GetTickCount() * 1000; }

void plat_log(const char *format, ...)
{
    char line[256];
    va_list ap;
    va_start(ap, format);
    _vsnprintf(line, sizeof(line), format, ap);
    va_end(ap);
    line[sizeof(line) - 1] = 0;
    NKDbgPrintfW(L"LAB core %hs\n", line);
}

/* Publish only complete frames. A focus change ends the current gesture. */
static void show(enum View next)
{
    EnterCriticalSection(&ui);
    if (view != next)
        pending.key = 0;
    view = next;
    pending.resume = 0;
    if (view == PROJECTED)
        front ^= 1;
    else
        pending.count = pressed = 0;
    if (view == OFF) {
        phone_info = (LabPhoneInfo){.battery = -1};
        phone_keys = 0;
        mix.call = mix.speech = mix.voice = 0;
        apply_mix();
        playback = LAB_UNREPORTED;
        pending = (struct Controls){0};
    }
    LeaveCriticalSection(&ui);
    if (!PostMessageW(window, LAB_FRAME, 0, 0) && WaitForSingleObject(closing, 0) != 0)
        failed = 1;
}

static void wait_picture(int retry)
{
    waiting_since = GetTickCount();
    retried = retry;
    show(WAITING);
}

void plat_show(int on)
{
    if (!on) {
        if (!video_reset(decoder))
            failed = 1;
        show(port ? NATIVE : OFF);
    } else if (view != PROJECTED && view != WAITING) {
        wait_picture(0);
    }
}

static void tick(void)
{
    if (port && view == WAITING && GetTickCount() - waiting_since >= 2000) {
        /* The phone starts a new stream on focus gain. Try once automatically. */
        aa_video_focus(0);
        if (!video_reset(decoder))
            failed = 1;
        if (retried) {
            show(RETRY);
        } else {
            wait_picture(1);
            aa_video_focus(1);
        }
    }
}

static DWORD controls(void *unused)
{
    (void)unused;
    while (WaitForSingleObject(wake, INFINITE) == 0) {
        if (WaitForSingleObject(closing, 0) == 0)
            return 0;
        /* Take the batch only after locking the session. Disconnect can
           then discard pending touches before the next phone connects. */
        core_lock();
        EnterCriticalSection(&ui);
        /* Discard an unsent press older than one keep-alive interval.
           A release for an already transmitted press must still go out. */
        if (pending.count && pending.touches[0].action == AA_TOUCH_DOWN &&
            GetTickCount() - pending.down_at >= 1000)
            pending.count = pressed = 0;
        struct Controls due = pending;
        int dark = night;
        unsigned restrictions = driving;
        pending = (struct Controls){0};
        LeaveCriticalSection(&ui);

        for (int i = 0; port && view == PROJECTED && i < due.count; ++i)
            aa_touch(due.touches[i].action, due.touches[i].x, due.touches[i].y);
        if (port && due.key && (view == NATIVE || view == RETRY || view == PROJECTED) && GetTickCount() - due.key_at < 1000)
            aa_phone_key(due.key - 1, due.long_press);
        if (port && due.night_changed)
            aa_night(dark);
        if (port && due.driving_changed)
            rt_driving(restrictions);
        if (due.resume && (view == NATIVE || view == RETRY)) {
            if (port) {
                wait_picture(0);
                aa_video_focus(1);
            } else {
                show(OFF);
            }
        }
        if (port && due.tick)
            tick();
        core_unlock();
    }
    NKDbgPrintfW(L"LAB projection FAIL control event\n");
    return 1;
}

int plat_video(const uint8_t *data, size_t length)
{
    /* h264bsd removes emulation-prevention bytes in place. */
    static unsigned char writable[AA_VIDEO_MSG_MAX];
    if (view != WAITING && view != PROJECTED)
        return 0; /* Acknowledge late frames without taking over the dashboard. */
    if (length > sizeof(writable)) {
        failed = 1;
        return 0;
    }
    memcpy(writable, data, length);
    switch (video_decode(decoder, writable, length, frames[front ^ 1])) {
    case VIDEO_FRAME:
        if (view == WAITING)
            NKDbgPrintfW(L"LAB projection decoded first picture\n");
        show(PROJECTED);
        break;
    case VIDEO_WAIT:
        break;
    case VIDEO_ERROR:
        NKDbgPrintfW(L"LAB projection rejected %u bytes\n", (unsigned)length);
        if (!video_reset(decoder))
            failed = 1;
        if (view != WAITING || !retried) {
            wait_picture(1);
            return 1; /* Ask the upstream core for a fresh keyframe. */
        }
        break;
    }
    return 0;
}

int projection_draw(unsigned short *pixels, int covered)
{
    EnterCriticalSection(&ui);
    displayed = view == PROJECTED;
    if (covered && pressed) {
        /* A camera or standby window can consume the physical release. */
        if (pending.count && pending.touches[0].action == AA_TOUCH_DOWN)
            pending.count = 0;
        else {
            pending.touches[pending.count++] = release_touch;
            SetEvent(wake);
        }
        pressed = 0;
    }
    static int projected;
    if (displayed)
        projected = 1;
    else if (projected && link == LAB_PHONE_UNPLUGGED) {
        projected = 0;
        lab_show_radio();
        micom_return_to_radio();
    }
    if (displayed && !covered)
        memcpy(pixels, frames[front], sizeof(frames[front]));
    lab_set_phone(pending.resume || view == WAITING ? LAB_PHONE_WAITING :
                  displayed || view == NATIVE ? LAB_PHONE_READY : view == RETRY ? LAB_PHONE_RETRY :
                  relaunch ? LAB_PHONE_DETECTING : link, phone_keys, playback);
    lab_set_phone_info(&phone_info);
    LeaveCriticalSection(&ui);
    return displayed;
}

int projection_touch(int action, int x, int y)
{
    EnterCriticalSection(&ui);
    int projected = view == PROJECTED;
    int start = action == AA_TOUCH_DOWN;
    if (displayed && projected && (start ? !pressed && !pending.count : pressed)) {
        /* Never queue a second gesture behind one the phone has not read. */
        if (start)
            pending.down_at = GetTickCount();
        if (action == AA_TOUCH_MOVE && pending.count &&
            pending.touches[pending.count - 1].action == AA_TOUCH_MOVE)
            --pending.count;
        pending.touches[pending.count++] = (struct Touch){action, x, y};
        release_touch = (struct Touch){AA_TOUCH_UP, x, y};
        pressed = action != AA_TOUCH_UP;
        SetEvent(wake);
    }
    LeaveCriticalSection(&ui);
    return displayed || projected; /* Never click through a focus change. */
}

void projection_night(int enabled)
{
    EnterCriticalSection(&ui);
    night = enabled;
    pending.night_changed = 1;
    LeaveCriticalSection(&ui);
    SetEvent(wake);
}

void projection_driving(unsigned restrictions)
{
    EnterCriticalSection(&ui);
    if (driving != restrictions) {
        driving = restrictions;
        pending.driving_changed = 1;
        SetEvent(wake);
    }
    LeaveCriticalSection(&ui);
}

/* Hold ui for all gain changes, including registration before the first write.
   A null wave handle could address the entire output device. */
static void set_gain(int i)
{
    if (outputs[i] && waveOutSetVolume(outputs[i], mix_gain(&mix, i == 0)))
        NKDbgPrintfW(L"LAB projection FAIL volume\n");
}

static void apply_mix(void)
{
    static int last_mode = -1, last_volume;
    int mode = mix_mode(&mix);
    if (mode == last_mode && mix.volume == last_volume)
        return;
    last_mode = mode;
    last_volume = mix.volume;
    for (int i = 0; i < 3; ++i)
        set_gain(i);
    NKDbgPrintfW(L"LAB projection mix=%d volume=%d\n", mode, mix.volume);
}

void audio_handle(int i, HWAVEOUT stream)
{
    EnterCriticalSection(&ui);
    outputs[i] = stream;
    set_gain(i);
    LeaveCriticalSection(&ui);
}

void projection_volume(void)
{
    EnterCriticalSection(&ui);
    mix.volume = lab_volume();
    mix.silent = lab_silent();
    mix.bluetooth_call = lab_bluetooth_call();
    apply_mix();
    LeaveCriticalSection(&ui);
}

void plat_voice(int speaking)
{
    EnterCriticalSection(&ui);
    mix.voice = speaking;
    apply_mix();
    LeaveCriticalSection(&ui);
}

static void redraw_dashboard(void)
{
    /* Steering keys need current playback state even over a still phone image. */
    if ((view == NATIVE || view == RETRY || view == PROJECTED) && !PostMessageW(window, LAB_FRAME, 0, 0))
        failed = 1;
}

void plat_phone_keys(unsigned mask)
{
    EnterCriticalSection(&ui);
    pending.key = 0;
    phone_keys = mask;
    LeaveCriticalSection(&ui);
    NKDbgPrintfW(L"LAB projection bindings=%u\n", mask);
    redraw_dashboard();
}

void plat_playback(unsigned state)
{
    EnterCriticalSection(&ui);
    int changed = playback != state;
    playback = (enum LabPlayback)state;
    LeaveCriticalSection(&ui);
    if (changed)
        redraw_dashboard();
}

void plat_phone_info(const LabPhoneInfo *info)
{
    EnterCriticalSection(&ui);
    int changed = memcmp(&phone_info, info, sizeof phone_info);
    phone_info = *info;
    mix.call = !!info->call;
    apply_mix();
    LeaveCriticalSection(&ui);
    if (changed)
        redraw_dashboard();
}

void projection_action(LabRequest request)
{
    enum LabAction action = request.kind;
    unsigned slot = action - LAB_PREVIOUS;
    EnterCriticalSection(&ui);
    DWORD now = GetTickCount();
    int can_queue = slot < PHONE_KEY_COUNT && (phone_keys & (1u << slot)) &&
                    (!pending.key || now - pending.key_at >= 1000);
    if (action == LAB_RELAUNCH_PHONE && view == OFF &&
        (link == LAB_PHONE_ENDED || link == LAB_PHONE_INTERRUPTED)) {
        relaunch = 1;
        lab_set_phone(LAB_PHONE_DETECTING, 0, LAB_UNREPORTED);
    } else if (((view == NATIVE || view == RETRY) && !pending.resume &&
                (action == LAB_RESUME_PHONE || can_queue)) ||
               (view == PROJECTED && can_queue && action != LAB_NAVIGATION)) {
        if (action != LAB_RESUME_PHONE) {
            pending.key = slot + 1;
            pending.key_at = now;
            pending.long_press = action == LAB_VOICE && request.value;
        }
        /* Send the navigation key pair before returning video focus to the phone. */
        if (action == LAB_RESUME_PHONE || action == LAB_NAVIGATION) {
            pending.resume = 1;
            lab_set_phone(LAB_PHONE_WAITING, 0, playback);
        }
        SetEvent(wake);
    }
    LeaveCriticalSection(&ui);
}

void projection_tick(void)
{
    EnterCriticalSection(&ui);
    pending.tick = 1;
    LeaveCriticalSection(&ui);
    SetEvent(wake);
}

/* A stalled USB write can hold the core lock. Stop the driver without that lock,
   serializing with window close so neither thread stops a released handle. */
static BOOL release_port(void)
{
    EnterCriticalSection(&ui);
    BOOL ok = !active || stop_accessory(active);
    active = NULL;
    LeaveCriticalSection(&ui);
    return ok;
}

static BOOL session(HANDLE device, wait_state *state, enum LabPhone *after)
{
    core_lock();
    port = device;
    EnterCriticalSection(&ui);
    int dark = night;
    unsigned restrictions = driving;
    pending = (struct Controls){0};
    LeaveCriticalSection(&ui);
    NKDbgPrintfW(L"LAB projection session start\n");
    int rc = rt_begin(device, dark, restrictions);
    while (!rc && !failed && WaitForSingleObject(closing, 0) != 0) {
        rc = rt_poll();
        /* RT can signal STOP while CE still has speech buffers queued. */
        int speech = audio_speech_pending();
        EnterCriticalSection(&ui);
        if (speech != mix.speech) {
            mix.speech = speech;
            apply_mix();
        }
        LeaveCriticalSection(&ui);
        core_unlock();
        Sleep(0); /* Give the microphone and input threads a turn between USB polls. */
        core_lock();
    }
    port = NULL;
    rt_end();
    /* Discard the previous phone's images before handing USB back to CE. */
    EnterCriticalSection(&ui);
    memset(frames, 0, sizeof frames);
    LeaveCriticalSection(&ui);
    BOOL ok = release_port();
    int detached = rc == RTAA_EDETACHED || (ok && accessory_attached(device) == AAU_PORT_ABSENT);
    if (rc == 1) {
        *after = LAB_PHONE_ENDED;
        NKDbgPrintfW(L"LAB RT closed\n");
    } else {
        NKDbgPrintfW(L"LAB RT result %d\n", rc);
    }
    if (detached) {
        *state = (wait_state){0};
        NKDbgPrintfW(L"LAB RT detached\n");
    }
    plat_mic(0);
    if (!audio_session_end())
        failed = 1;
    EnterCriticalSection(&ui);
    link = detached ? LAB_PHONE_UNPLUGGED : *after;
    LeaveCriticalSection(&ui);
    plat_show(0);
    ok = ok && !failed;
    core_unlock();
    return ok;
}

static BOOL watch_port(HANDLE dev)
{
    wait_state state = {0};
    enum LabPhone after = LAB_PHONE_INTERRUPTED;
    int ready = 0, seen_on_port = 0;
    DWORD status;
    while ((status = WaitForSingleObject(closing, 250)) == WAIT_TIMEOUT) {
        int plugged = dev ? accessory_attached(dev) : 0;
        if (plugged == AAU_PORT_UNAVAILABLE)
            continue;
        int stick = GetFileAttributesW(AAU_STICK) != (DWORD)-1;
        /* CE can retain an open mount after unplug. Only trust absence on a port that saw it. */
        if (!stick)
            seen_on_port = 0;
        else if (plugged)
            seen_on_port = 1;
        else if (seen_on_port)
            stick = 0;
        EnterCriticalSection(&ui);
        /* A removed stick cannot be a phone switching USB modes. Re-arm even on a quick swap. */
        if (!stick && (link == LAB_PHONE_STORAGE || (relaunch && plugged)))
            state = (wait_state){0};
        relaunch = 0;
        if (stick || !plugged)
            after = LAB_PHONE_INTERRUPTED;
        int start = dev && wait_step(&state, plugged, stick, GetTickCount());
        enum LabPhone next = stick ? LAB_PHONE_STORAGE : !dev ? LAB_PHONE_ERROR : !plugged ? LAB_PHONE_UNPLUGGED :
                             start ? LAB_PHONE_CONNECTING : state.used ? after : LAB_PHONE_DETECTING;
        int changed = link != next;
        link = next;
        LeaveCriticalSection(&ui);
        if (changed)
            show(OFF);
        int idle = dev && !plugged && !stick && !state.used;
        if (idle && !ready)
            NKDbgPrintfW(L"LAB AAU attach peer\n");
        ready = idle;
        if (!start)
            continue;
        /* START clears the driver's stop flag. Serialize it with Quitter. */
        EnterCriticalSection(&ui);
        if (WaitForSingleObject(closing, 0) == 0) {
            LeaveCriticalSection(&ui);
            return TRUE;
        }
        BOOL started = start_accessory(dev);
        if (started)
            active = dev;
        LeaveCriticalSection(&ui);
        if (!started)
            return FALSE;
        NKDbgPrintfW(L"LAB projection connecting\n");
        after = LAB_PHONE_INTERRUPTED;
        int result = connect_accessory(dev, 5000);
        if (result != EHCI_OK) {
            NKDbgPrintfW(L"LAB projection connect error %d\n", result);
            if (!release_port())
                return FALSE;
        } else if (!session(dev, &state, &after)) {
            return FALSE;
        }
    }
    return status == 0;
}

static void microphone(int event)
{
    if (event == MIC_CLOSED)
        NKDbgPrintfW(L"LAB projection microphone closed\n");
}

static void unavailable(void)
{
    EnterCriticalSection(&ui);
    link = LAB_PHONE_ERROR;
    relaunch = 0;
    LeaveCriticalSection(&ui);
    show(OFF);
    /* CE mounts flash drives independently of the projection driver and identity. */
    watch_port(NULL);
}

static DWORD run(void *unused)
{
    (void)unused;
    decoder = video_open();
    if (!decoder || rt_init()) {
        NKDbgPrintfW(L"LAB projection FAIL init\n");
        video_close(decoder);
        unavailable();
        return 1;
    }
    audio_mic_event = microphone;
    audio_init();
    BOOL ok = with_accessory_driver(watch_port);
    video_close(decoder);
    if (!ok) {
        NKDbgPrintfW(L"LAB projection FAIL session or handback\n");
        unavailable();
        return 1;
    }
    NKDbgPrintfW(L"LAB projection released\n");
    return 0;
}

int projection_start(void *hwnd)
{
    window = hwnd;
    night = lab_night();
    InitializeCriticalSection(&ui);
    projection_volume();
    mutex = CreateMutexW(NULL, FALSE, NULL);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    closing = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!mutex || !wake || !closing)
        return 0;
    controller = CreateThread(NULL, 0, controls, NULL, 0, NULL);
    if (!controller)
        return 0;
    worker = CreateThread(NULL, 0, run, NULL, 0, NULL);
    return worker != NULL;
}

void projection_stop(void)
{
    if (!controller)
        return;
    SetEvent(closing);
    SetEvent(wake);
    /* Only CANCEL may race with an RT transfer. The worker checks STOP after joining I/O. */
    EnterCriticalSection(&ui);
    DWORD got;
    if (active && !DeviceIoControl(active, RTAA_CE_CANCEL, NULL, 0, NULL, 0, &got, NULL))
        NKDbgPrintfW(L"LAB projection FAIL cancel\n");
    LeaveCriticalSection(&ui);
    if (worker) {
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
    }
    WaitForSingleObject(controller, INFINITE);
    CloseHandle(controller);
    CloseHandle(wake);
    CloseHandle(closing);
}
