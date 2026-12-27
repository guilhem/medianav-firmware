/* SPDX-License-Identifier: MIT */
/* CE dashboard bindings for the GPL-3.0-only receiver. */
#include "rt_session.h"
#include <rtaa_wince.h>
#include "ehci.h"
#include <rtaa/receiver.h>
#include <memory.h>
#include <wincrypt.h>
#include "aa.h"
#include "phone_media.h"
#include "dashboard.h"

void plat_mic_request(void);

_Static_assert(RTAA_CE_CHUNK == EHCI_BULK_MAX, "CE transport must fit a full bulk transfer");
enum { POLL_MS = 10 };
static rtaa_receiver *receiver;
static rtaa_wince port;
static rtaa_transport usb;
static char cert[4096], key[4096], ca[4096];
static int pinned;
static BYTE pin[32];
static unsigned bindings;
static LabPhoneInfo info;
static int dark, sensor_due, recover, video_open;
static struct {
    int open, voice, second, stalled;
    uint64_t us;
    size_t size;
    BYTE pcm[8192];
} mic;

static void *allocate(void *ctx, size_t size)
{
    (void)ctx;
    return malloc(size);
}

static void release(void *ctx, void *memory)
{
    (void)ctx;
    free(memory);
}

static int entropy(void *ctx, uint8_t *bytes, size_t size)
{
    (void)ctx;
    HCRYPTPROV provider;
    if (!CryptAcquireContext(&provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT))
        return -1;
    BOOL ok = CryptGenRandom(provider, size, bytes);
    return CryptReleaseContext(provider, 0) && ok ? 0 : -1;
}

static int verify_phone(void *ctx, const uint8_t fingerprint[32])
{
    (void)ctx;
    if (!memcmp(pin, fingerprint, sizeof pin))
        return 0;
    NKDbgPrintfW(L"LAB RT pin rejected\n");
    return -1;
}

static BOOL load_pem(const wchar_t *path, char *buffer)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    DWORD length = 0;
    BOOL ok = ReadFile(file, buffer, 4096, &length, NULL);
    if (!CloseHandle(file) || !ok || !length || length >= 4096)
        return FALSE;
    buffer[length] = 0;
    return strlen(buffer) == length;
}

int rt_init(void)
{
    if (!load_pem(L"\\Storage Card\\System\\unit.pem", cert) ||
        !load_pem(L"\\Storage Card\\System\\unit.key", key))
        return -1;

    HANDLE f = CreateFileW(L"\\Storage Card\\System\\phone.pin", GENERIC_READ, 1, NULL,
                           OPEN_EXISTING, 0, NULL);
    pinned = f != INVALID_HANDLE_VALUE;
    if (!pinned) {
        /* Only a missing file selects Google trust. Never retry a rejected peer with a pin. */
        if (GetLastError() != ERROR_FILE_NOT_FOUND ||
            !load_pem(L"\\Storage Card\\System\\gal-root.pem", ca))
            return -1;
        NKDbgPrintfW(L"LAB RT trust Google root\n");
    } else {
        DWORD high = 0, size = 0;
        BOOL ok = GetFileSize(f, &high) == sizeof pin && !high && ReadFile(f, pin, sizeof pin, &size, NULL);
        if (!CloseHandle(f) || !ok || size != sizeof pin)
            return -1;
        NKDbgPrintfW(L"LAB RT trust phone pin\n");
    }
    return 0;
}

static void tls_diagnostics(void *ctx, const rtaa_tls_diagnostics *info)
{
    (void)ctx;
    if (rtaa_tls_expired(info))
        NKDbgPrintfW(L"LAB RT certificate expired, check UTC clock\n");
    if (rtaa_tls_not_yet_valid(info))
        NKDbgPrintfW(L"LAB RT certificate not yet valid, check UTC clock\n");
    if (!info->handshake_complete)
        NKDbgPrintfW(L"LAB RT TLS handshake failed\n");
}

static int start(void *ctx, rtaa_role role, uint32_t rate, uint8_t channels, uint8_t bits)
{
    (void)ctx;
    if (role == RTAA_VIDEO)
        return RTAA_OK;
    int media = role == RTAA_MEDIA;
    return bits == 16 && rate == (media ? 48000u : 16000u) && channels == (media ? 2 : 1)
        ? RTAA_OK : RTAA_ENOTSUP;
}

static int data(void *ctx, rtaa_role role, const uint8_t *bytes, size_t size, uint64_t us)
{
    (void)ctx;
    (void)us;
    static const int audio[] = {[RTAA_MEDIA]=AA_CH_MEDIA, [RTAA_SYSTEM]=AA_CH_SYSTEM,
                                [RTAA_SPEECH]=AA_CH_SPEECH};
    if (role == RTAA_VIDEO)
        recover |= plat_video(bytes, size);
    else
        plat_audio(audio[role], bytes, size);
    return RTAA_OK;
}

static void stop(void *ctx, rtaa_role role)
{
    (void)ctx;
    /* Encoder restarts may stop video without giving up projected focus. */
    (void)role;
}

static int focus(void *ctx, bool projected)
{
    (void)ctx;
    plat_show(projected);
    return RTAA_OK;
}

static int sound(void *ctx, unsigned request)
{
    (void)ctx;
    if (request == 4)
        return RTAA_AUDIO_FOCUS_LOSS;
    return request == 1 ? RTAA_AUDIO_FOCUS_GAIN : RTAA_AUDIO_FOCUS_GAIN_TRANSIENT;
}

static void voice(void *ctx, bool started)
{
    (void)ctx;
    mic.voice = started;
    plat_mic(mic.voice || mic.open);
}

static int capture(void *ctx, bool open, uint32_t rate, bool ec, bool anc)
{
    (void)ctx;
    (void)ec;
    (void)anc;
    if (rate != 16000)
        return RTAA_ENOTSUP;
    mic.open = open;
    mic.size = mic.second = mic.us = mic.stalled = 0;
    if (open)
        plat_mic_request();
    else
        plat_mic(mic.voice);
    return RTAA_OK;
}

/* Preserve the same PCM timeline as the dashboard audio test. The next
   acknowledgement can unblock a packet even without another capture event. */
static void drain(void)
{
    while (mic.open) {
        size_t bytes = mic.second ? 1022 : 1020;
        if (mic.size < bytes)
            return;
        if (!mic.us)
            mic.us = plat_time_us();
        if (rtaa_receiver_microphone(receiver, mic.pcm, bytes, mic.us) != RTAA_OK)
            return;
        mic.us += mic.second ? 31937 : 31875;
        mic.second ^= 1;
        mic.size -= bytes;
        memmove(mic.pcm, mic.pcm + bytes, mic.size);
    }
}

void aa_mic_data(const uint8_t *pcm, size_t size)
{
    if (!mic.open)
        return;
    if (size > sizeof mic.pcm - mic.size) {
        if (!mic.stalled)
            plat_log("microphone window stalled, dropping samples");
        mic.stalled = 1;
        return;
    }
    mic.stalled = 0;
    memcpy(mic.pcm + mic.size, pcm, size);
    mic.size += size;
    drain();
}

static int subscribe(void *ctx, uint32_t type, int64_t interval)
{
    (void)ctx;
    (void)interval;
    if (type == 13)
        return RTAA_OK; /* RT replies with its stored value after the acknowledgement. */
    if (type != 10)
        return RTAA_ENOTSUP;
    sensor_due = 1;
    return RTAA_OK;
}

static void unsubscribe(void *ctx, uint32_t type)
{
    (void)ctx;
    if (type == 10)
        sensor_due = 0;
}

static int status(void *ctx, const rtaa_media_status *s)
{
    (void)ctx;
    if (s->has_state)
        plat_playback(s->state <= LAB_PAUSED ? s->state : LAB_UNREPORTED);
    return RTAA_OK;
}

static int metadata(void *ctx, const rtaa_media_metadata *m)
{
    (void)ctx;
    _Static_assert(sizeof info.title == sizeof m->title && sizeof info.artist == sizeof m->artist,
                   "Copy bounded receiver strings before the callback returns");
    memcpy(info.title, m->title, sizeof info.title);
    memcpy(info.artist, m->artist, sizeof info.artist);
    plat_phone_info(&info);
    return RTAA_OK;
}

static void reset(void *ctx)
{
    (void)ctx;
    memset(info.title, 0, sizeof info.title);
    memset(info.artist, 0, sizeof info.artist);
    plat_phone_info(&info);
    plat_playback(LAB_UNREPORTED);
}

static void battery(void *ctx, const rtaa_battery_status *status)
{
    (void)ctx;
    info.battery = status->has_level ? (int)status->level : -1;
    plat_phone_info(&info);
}

static int calls(void *ctx, const rtaa_phone_status *status)
{
    (void)ctx;
    info.call = 0;
    for (size_t i = 0; status && i < status->calls_count; ++i) {
        unsigned state = status->calls[i].state;
        if (state == 4 || (!info.call && state != 3))
            info.call = state;
    }
    plat_phone_info(&info);
    return RTAA_OK;
}

static void clear_calls(void *ctx)
{
    calls(ctx, NULL);
}

int rt_begin(HANDLE dev, int night, unsigned restrictions)
{
    info = (LabPhoneInfo){.battery = -1};
    dark = night;
    sensor_due = recover = bindings = video_open = mic.voice = 0;
    const rtaa_allocator memory = {NULL, allocate, release};
    rtaa_receiver_config c = {
        .memory = memory, .memory_limit = 2 * 1024 * 1024,
        .tls = {.memory = memory, .certificate = (const BYTE *)cert, .certificate_size = strlen(cert) + 1,
                .private_key = (const BYTE *)key, .private_key_size = strlen(key) + 1,
                .random = entropy,
                .trust_policy = pinned ? RTAA_TLS_CA_HOSTNAME : RTAA_TLS_ANDROID_AUTO_CA,
                .peer_fingerprint = pinned ? verify_phone : NULL,
                .ca = pinned ? NULL : (const BYTE *)ca, .ca_size = pinned ? 0 : strlen(ca) + 1},
        .sink = {.tls_diagnostics = tls_diagnostics, .start = start, .data = data, .stop = stop, .video_focus = focus, .audio_focus = sound,
                 .microphone = capture, .voice_session = voice, .sensor_start = subscribe, .sensor_stop = unsubscribe,
                 .media_status = status, .media_metadata = metadata, .media_info_reset = reset,
                 .battery_status = battery, .phone_status = calls, .phone_reset = clear_calls},
        .geometry = {LAB_WIDTH, LAB_HEIGHT, 0, 0, 0, 0, LAB_WIDTH, LAB_HEIGHT},
        .channels = {
            [RTAA_VIDEO] = {AA_CH_VIDEO, AA_VIDEO_MSG_MAX}, [RTAA_INPUT] = {AA_CH_INPUT, 4096},
            [RTAA_MEDIA] = {AA_CH_MEDIA, AA_MSG_MAX}, [RTAA_SYSTEM] = {AA_CH_SYSTEM, AA_MSG_MAX},
            [RTAA_SPEECH] = {AA_CH_SPEECH, AA_MSG_MAX}, [RTAA_SENSOR] = {AA_CH_SENSOR, 4096},
            [RTAA_MIC] = {AA_CH_MIC, 4096}, [RTAA_MEDIA_INFO] = {9, AA_VIDEO_MSG_MAX},
            [RTAA_PHONE] = {10, 65536},
        },
        .name = "Media Nav Lab", .manufacturer = "Lab", .model = "CE",
        .io_timeout_ms = POLL_MS, .write_timeout_ms = 2000, .version_write_timeout_ms = 5000,
        .heartbeat_ms = 1000, .session_timeout_ms = 10000, .idle_ping_after_open = true,
        .initial_video_focus = true, .video_fps = 30, .microphone_status_first = true,
        .sensor_mask = RTAA_SENSOR_NIGHT | RTAA_SENSOR_DRIVING, .input_keycode_count = PHONE_KEY_COUNT,
    };
    memcpy(c.input_keycodes, phone_codes, sizeof phone_codes);
    int rc = rtaa_wince_open(&port, dev, &usb);
    if (rc)
        return rc;
    /* The receiver borrows the watcher's handle. Only the watcher can check
       STOP and hand the bus back before it closes the exclusive handle. */
    c.transport = usb;
    c.transport.close = NULL;
    c.transport.read = NULL;
    rc = rtaa_receiver_create(&c, &receiver);
    if (!rc)
        rc = rtaa_receiver_driving(receiver, restrictions);
    return rc ? rc : rtaa_receiver_start(receiver);
}

int rt_poll(void)
{
    if (rtaa_receiver_state(receiver) == RTAA_FAILED)
        return rtaa_receiver_error(receiver);
    int rc = rtaa_receiver_poll(receiver);
    if (rc < 0)
        return rc;
    /* Use full CE transfers while poll handles the heartbeat and deadlines. */
    static BYTE input[RTAA_CE_CHUNK];
    int count = usb.read(usb.ctx, input, sizeof input, POLL_MS);
    if (count < 0)
        return count;
    if (count && (rc = rtaa_receiver_feed(receiver, input, count)) < 0)
        return rc;
    if (rtaa_receiver_state(receiver) == RTAA_CLOSED)
        return 1;
    /* No receiver reentry from the synchronous sink callbacks. */
    rtaa_snapshot snapshot;
    rc = rtaa_receiver_snapshot(receiver, &snapshot);
    if (rc)
        return rc;
    int open = snapshot.open_roles & (1u << RTAA_VIDEO);
    if (video_open && !open)
        plat_show(0);
    video_open = open;
    unsigned mask = rtaa_receiver_bound_keys(receiver);
    if (mask != bindings)
        plat_phone_keys(bindings = mask);
    if (sensor_due) {
        sensor_due = 0;
        rtaa_receiver_night(receiver, dark);
    }
    if (recover) {
        recover = rtaa_receiver_request_keyframe(receiver) == RTAA_AGAIN;
    }
    drain();
    return 0;
}

void rt_end(void)
{
    rtaa_receiver_destroy(receiver);
    receiver = NULL;
}

void aa_touch(int action, int x, int y)
{
    rtaa_receiver_touch(receiver, action, 0, x, y, plat_time_us());
}

void aa_phone_key(unsigned slot, int down)
{
    rtaa_receiver_key(receiver, phone_codes[slot], down, plat_time_us());
}

void aa_night(int enabled)
{
    dark = enabled;
    rtaa_receiver_night(receiver, dark);
}

void rt_driving(unsigned restrictions)
{
    rtaa_receiver_driving(receiver, restrictions);
}

void aa_video_focus(int projected)
{
    rtaa_receiver_video_focus(receiver, projected);
}
