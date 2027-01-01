/* SPDX-License-Identifier: MIT */
/* These are file checks. Even exact matches cannot rule out a FAT cross-link. */
#include "session.h"
#include <bearssl_hash.h>
#include <string.h>
#include "stock.h"

static BYTE block[16384];

/* The build appends a digest to each lab executable. It detects an incomplete
   copy. It does not authenticate code that is already executing. */
static enum StockStatus check_file(LPCTSTR path, const BYTE *expected, BYTE *image,
                                   const volatile LONG *phase)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return STOCK_UNREADABLE;
    enum StockStatus status = STOCK_UNREADABLE;
    DWORD high = 0, size = GetFileSize(file, &high), count;
    if (high || size > 64u * 1024 * 1024 || (image && size <= 32))
        goto done;
    if (image)
        size -= 32;
    br_sha256_context ctx;
    br_sha256_init(&ctx);
    /* A continuous kernel scan can stall the LG reverse picture for seconds. */
    unsigned chunks = 0;
    while (size) {
        /* RestoreLG must not wait for the rest of a slow kernel scan. */
        if (phase && *phase >= STOPPING) {
            status = STOCK_CANCELLED;
            goto done;
        }
        DWORD chunk = size < sizeof block ? size : sizeof block;
        if (!ReadFile(file, block, chunk, &count, NULL) || count != chunk)
            goto done;
        br_sha256_update(&ctx, block, chunk);
        size -= chunk;
        if (size && ++chunks % 4 == 0)
            Sleep(1);
    }
    if (image) {
        if (!ReadFile(file, image, 32, &count, NULL) || count != 32)
            goto done;
        expected = image;
    }
    if (!ReadFile(file, block, 1, &count, NULL) || count)
        goto done;
    BYTE actual[32];
    br_sha256_out(&ctx, actual);
    status = memcmp(actual, expected, sizeof actual) ? STOCK_CHANGED : STOCK_MATCH;
done:
    return CloseHandle(file) ? status : STOCK_UNREADABLE;
}

BOOL check_image(LPCTSTR path, BYTE image[32])
{
    return check_file(path, NULL, image, NULL) == STOCK_MATCH;
}

/* Only the creating process may proceed. The name goes away with the last
   handle, even if CE terminates the process during a scan. */
HANDLE reserve_activity(LPCTSTR name)
{
    SetLastError(0);
    HANDLE handle = CreateMutexW(NULL, FALSE, name);
    if (handle && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(handle);
        return NULL;
    }
    return handle;
}

static enum StockStatus read_stock(const volatile LONG *phase)
{
    static const LPCTSTR markers[] = {
        LG_SYSTEM L"AppMain.lg", LG_SYSTEM L"AppMain.mnnew", LG_SYSTEM L"aausb.dll",
        LG_SYSTEM L"gal-root.pem", LG_SYSTEM L"unit.pem", LG_SYSTEM L"unit.key"
    };
    for (unsigned i = 0; i < sizeof markers / sizeof markers[0]; i++) {
        SetLastError(0);
        if (GetFileAttributesW(markers[i]) != (DWORD)-1)
            return STOCK_RESIDUE;
        if (GetLastError() != ERROR_FILE_NOT_FOUND)
            return STOCK_UNREADABLE;
    }
    static const struct { LPCTSTR path; const BYTE *digest; } files[] = {
        {LG_SYSTEM L"Version_Info.txt", version}, {LG_APP, original},
        {LG_SYSTEM L"MicomManager.exe", manager}, {LG_SYSTEM L"Blue.exe", blue},
        {L"\\Storage Card\\NK.bin", kernel}
    };
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; i++) {
        enum StockStatus status = check_file(files[i].path, files[i].digest, NULL, phase);
        if (status != STOCK_MATCH)
            return status;
    }
    return STOCK_MATCH;
}

enum StockStatus check_stock(const volatile LONG *phase)
{
    /* Overlapping scans can starve the camera even when both readers yield. */
    HANDLE scan = reserve_activity(L"MediaNavPreviewScan");
    if (!scan)
        return STOCK_UNREADABLE;
    enum StockStatus status = read_stock(phase);
    return CloseHandle(scan) ? status : STOCK_UNREADABLE;
}
