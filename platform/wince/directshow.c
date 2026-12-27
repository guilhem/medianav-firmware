/* SPDX-License-Identifier: MIT */
#include "directshow.h"
#include <stdint.h>
#include <windows.h>

typedef int32_t HRESULT;
typedef struct {
    uint32_t a;
    uint16_t b, c;
    uint8_t d[8];
} Guid;

IMPORT HRESULT CoInitializeEx(void *, DWORD);
IMPORT HRESULT CoCreateInstance(const Guid *, void *, DWORD, const Guid *, void **);

#define ABORTED ((HRESULT)0x80004004)            /* E_ABORT: still playing. */
#define NO_AUDIO_HARDWARE ((HRESULT)0x80040256)  /* VFW_E_NO_AUDIO_HARDWARE */
#define AUDIO_NOT_RENDERED ((HRESULT)0x00040258) /* VFW_S_AUDIO_NOT_RENDERED */
#define QUARTZ_IID(first) {first, 0x0ad4, 0x11ce, {0xb0, 0x3a, 0x00, 0x20, 0xaf, 0x0b, 0xa7, 0x70}}

static const Guid graph_class = {0xe436ebb3, 0x524f, 0x11ce,
                                 {0x9f, 0x53, 0x00, 0x20, 0xaf, 0x0b, 0xa7, 0x70}};
static const Guid builder_iid = QUARTZ_IID(0x56a868a9), control_iid = QUARTZ_IID(0x56a868b1),
                  event_iid = QUARTZ_IID(0x56a868b6);
static const Guid seeking_iid = {0x36b73880, 0xc2c8, 0x11cf,
                                 {0x8b, 0x46, 0x00, 0x80, 0x5f, 0x6c, 0xef, 0x60}};

/* Positions in each interface's method table, IUnknown first. */
enum {
    QUERY_INTERFACE = 0, RELEASE = 2,
    RENDER_FILE = 13,                /* IGraphBuilder */
    RUN = 7, PAUSE = 8, STOP = 9,    /* IMediaControl */
    WAIT_FOR_COMPLETION = 9,         /* IMediaEvent */
    GET_DURATION = 10, GET_POSITION = 12 /* IMediaSeeking */
};
#define METHOD(object, slot, type) ((type)(*(void ***)(object))[slot])
typedef HRESULT (*Plain)(void *);
typedef HRESULT (*Read)(void *, void *);
typedef HRESULT (*Query)(void *, const Guid *, void **);
typedef HRESULT (*Render)(void *, const wchar_t *, const wchar_t *);
typedef HRESULT (*Completion)(void *, int32_t, int32_t *);
typedef uint32_t (*Release)(void *);

static void *graph, *control, *events, *seeking;

static void release(void **object)
{
    if (*object)
        METHOD(*object, RELEASE, Release)(*object);
    *object = NULL;
}

static int query(const Guid *iid, void **out)
{
    if (METHOD(graph, QUERY_INTERFACE, Query)(graph, iid, out) >= 0)
        return 1;
    *out = NULL;
    return 0;
}

/* 100 ns units to milliseconds, without 64-bit division. */
static unsigned milliseconds(int64_t time)
{
    return time < 0 ? 0 : (uint32_t)(time >> 32) * 429497u + (uint32_t)time / 10000;
}

static int build(const wchar_t *path)
{
    HRESULT result = METHOD(graph, RENDER_FILE, Render)(graph, path, NULL);
    if (result == NO_AUDIO_HARDWARE || result == AUDIO_NOT_RENDERED)
        return LOCAL_OUTPUT_ERROR;
    if (result < 0)
        return LOCAL_BAD_FILE;
    if (!query(&control_iid, &control) || !query(&event_iid, &events) ||
        !query(&seeking_iid, &seeking))
        return LOCAL_OUTPUT_ERROR;
    return LOCAL_OK;
}

int directshow_open(const wchar_t *path, unsigned *duration_ms)
{
    static int initialized; /* For the life of the process. */

    directshow_close();
    *duration_ms = 0;
    if (!initialized && !(initialized = CoInitializeEx(NULL, 0 /* multithreaded */) >= 0))
        return LOCAL_OUTPUT_ERROR;
    if (CoCreateInstance(&graph_class, NULL, 1 /* in process */, &builder_iid, &graph) < 0) {
        graph = NULL;
        return LOCAL_OUTPUT_ERROR;
    }
    int error = build(path);
    if (error) {
        directshow_close();
        return error;
    }
    int64_t length = 0;
    if (METHOD(seeking, GET_DURATION, Read)(seeking, &length) >= 0)
        *duration_ms = milliseconds(length);
    return LOCAL_OK;
}

int directshow_run(void)
{
    return control && METHOD(control, RUN, Plain)(control) >= 0 ? LOCAL_OK : LOCAL_OUTPUT_ERROR;
}

int directshow_pause(void)
{
    return control && METHOD(control, PAUSE, Plain)(control) >= 0 ? LOCAL_OK : LOCAL_OUTPUT_ERROR;
}

int directshow_poll(unsigned *elapsed_ms, int *finished)
{
    int64_t position = 0;
    int32_t code = 0;

    *finished = 0;
    if (!events || !seeking)
        return LOCAL_OUTPUT_ERROR;
    if (METHOD(seeking, GET_POSITION, Read)(seeking, &position) >= 0)
        *elapsed_ms = milliseconds(position);
    HRESULT result = METHOD(events, WAIT_FOR_COMPLETION, Completion)(events, 0, &code);
    if (code == 1) /* EC_COMPLETE */
        *finished = 1;
    else if (code) /* EC_ERRORABORT and the like. */
        return LOCAL_READ_ERROR;
    else if (result < 0 && result != ABORTED)
        return LOCAL_OUTPUT_ERROR;
    return LOCAL_OK;
}

void directshow_close(void)
{
    if (control)
        METHOD(control, STOP, Plain)(control);
    release(&seeking);
    release(&events);
    release(&control);
    release(&graph);
}
