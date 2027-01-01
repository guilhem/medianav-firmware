/* SPDX-License-Identifier: MIT */
/* On-disk layout and verified file access shared by the launcher and its installer. */
#pragma once
#include <bearssl_hash.h>
#include <string.h>

#define DATA L"\\Storage Card4\\MN\\"
static const LPCTSTR pages[] = {DATA L"A\\BOOT.DAT", DATA L"B\\BOOT.DAT"};
static const LPCTSTR slots[] = {NULL, DATA L"A\\APP.EXE", DATA L"B\\APP.EXE"};

enum { DASHBOARD = 1, RESTORE_LG = 2, CAPACITY = 1024 * 1024 };
typedef struct {
    BYTE family[8];
    DWORD revision, action;
    BYTE image[32], driver[32], root[32], signature[256];
} Release;

typedef struct {
    BYTE format[8];
    DWORD seq, slot, highest;
    Release active;
    BYTE copying[32], target, reserved[59], checksum[32];
} Journal;
_Static_assert(sizeof(Release) == 368 && sizeof(Journal) == 512, "disk ABI");

static BYTE block[16384];

static void hash(const void *p, DWORD size, BYTE out[32])
{
    br_sha256_context ctx;
    br_sha256_init(&ctx);
    br_sha256_update(&ctx, p, size);
    br_sha256_out(&ctx, out);
}

static BOOL exact(HANDLE f, void *p, DWORD size)
{
    DWORD n = 0;
    return ReadFile(f, p, size, &n, NULL) && n == size;
}

static DWORD length(HANDLE f)
{
    DWORD high = 0, low = GetFileSize(f, &high);
    return high || low == (DWORD)-1 ? 0 : low;
}

/* A different digest can be normal for the inactive slot. A failed read cannot. */
static int inspect(LPCTSTR path, DWORD size, const BYTE *expected)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return -1;
    DWORD left = length(f);
    BOOL ok = left && (size ? left == size : left <= 8 * 1024 * 1024);
    br_sha256_context ctx;
    br_sha256_init(&ctx);
    while (ok && left) {
        DWORD n = left < sizeof block ? left : sizeof block;
        ok = exact(f, block, n);
        if (ok)
            br_sha256_update(&ctx, block, n);
        left -= n;
        if (!(left % 65536))
            Sleep(1);
    }
    BYTE digest[32];
    br_sha256_out(&ctx, digest);
    return CloseHandle(f) && ok ? !memcmp(digest, expected, 32) : -1;
}

static BOOL write_fixed(LPCTSTR path, const BYTE *data, DWORD size)
{
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return FALSE;
    BOOL ok = length(f) == size;
    for (DWORD i = 0; ok && i < size; i += sizeof block) {
        DWORD n = size - i < sizeof block ? size - i : sizeof block, written = 0;
        ok = WriteFile(f, data + i, n, &written, NULL) && written == n;
        if (i == CAPACITY / 2)
            NKDbgPrintfW(L"MN boot copying\n");
    }
    ok = ok && FlushFileBuffers(f);
    return CloseHandle(f) && ok;
}
