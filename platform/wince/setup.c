/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include <string.h>
#include <bearssl_hash.h>

IMPORT BOOL MoveFileW(LPCTSTR, LPCTSTR);
IMPORT HWND FindWindowW(LPCTSTR, LPCTSTR);
IMPORT int MessageBoxW(HWND, LPCTSTR, LPCTSTR, unsigned);

#define SYS L"\\Storage Card\\System\\"
#define APP SYS L"AppMain.exe"
#define BACKUP SYS L"AppMain.lg"
#define STAGE SYS L"AppMain.mnnew"
#define COUNT (sizeof files / sizeof files[0])

typedef struct {
    LPCTSTR path;
    const BYTE *data;
    DWORD size;
    BYTE hash[32];
} File;
#include "payload.h"

static BOOL missing(LPCTSTR path)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    CloseHandle(f);
    return FALSE;
}

static BYTE block[16384];

static BOOL matches(LPCTSTR path, const BYTE *expected)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return FALSE;
    br_sha256_context ctx;
    br_sha256_init(&ctx);
    DWORD count;
    BOOL ok;
    while ((ok = ReadFile(f, block, sizeof block, &count, NULL)) && count)
        br_sha256_update(&ctx, block, count);
    BYTE hash[32];
    br_sha256_out(&ctx, hash);
    return CloseHandle(f) && ok && !memcmp(hash, expected, sizeof hash);
}

static BOOL write_new(LPCTSTR path, const File *file)
{
    NKDbgPrintfW(L"MN staging %s\n", path);
    enum { CREATE_NEW = 1 };
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return FALSE;
    // Avoid paging the embedded executable from the same volume inside WriteFile.
    DWORD offset = 0;
    while (offset < file->size) {
        DWORD n, size = file->size - offset;
        if (size > sizeof block)
            size = sizeof block;
        memcpy(block, file->data + offset, size);
        if (!WriteFile(f, block, size, &n, NULL) || n != size)
            break;
        offset += size;
    }
    BOOL ok = offset == file->size && FlushFileBuffers(f);
    if (CloseHandle(f) && ok && matches(path, file->hash))
        return TRUE;
    DeleteFileW(path);
    return FALSE;
}

static BOOL ready(BOOL verify_base)
{
    if (FindWindowW(L"AppMain", NULL) || !matches(SYS L"Version_Info.txt", version))
        return FALSE;
    if (RESTORE) {
        if (missing(BACKUP))
            return matches(APP, original) && matches(STAGE, files[0].hash);
        return matches(BACKUP, original) && (missing(APP) || matches(APP, files[0].hash));
    }
    if (!missing(BACKUP) || !missing(STAGE) || !matches(APP, original))
        return FALSE;
    if (!missing(SYS L"unit.pem") || !missing(SYS L"unit.key"))
        return FALSE;
    for (unsigned i = 1; i < COUNT; i++)
        if (!missing(files[i].path))
            return FALSE;
    return !verify_base || (matches(SYS L"MicomManager.exe", manager) && matches(SYS L"Blue.exe", blue)
        && matches(L"\\Storage Card\\NK.bin", kernel));
}

static BOOL remove_matching(LPCTSTR path, const BYTE *hash)
{
    return missing(path) || (matches(path, hash) && DeleteFileW(path));
}

static BOOL install(void)
{
    if (!write_new(STAGE, files))
        return FALSE;
    unsigned i = 1;
    while (i < COUNT && write_new(files[i].path, files + i))
        i++;
    NKDbgPrintfW(L"MN staged %u files\n", i);
    if (i == COUNT && !FindWindowW(L"AppMain", NULL) && matches(APP, original) && MoveFileW(APP, BACKUP)) {
        if (MoveFileW(STAGE, APP))
            return matches(APP, files[0].hash);
        MoveFileW(BACKUP, APP);
    }
    while (i > 1) {
        i--;
        remove_matching(files[i].path, files[i].hash);
    }
    remove_matching(STAGE, files[0].hash);
    return FALSE;
}

static BOOL restore(void)
{
    if (!missing(BACKUP)) {
        BOOL moved = !missing(APP);
        if (moved && !MoveFileW(APP, STAGE))
            return FALSE;
        if (!MoveFileW(BACKUP, APP)) {
            if (moved)
                MoveFileW(STAGE, APP);
            return FALSE;
        }
    }
    if (!matches(APP, original))
        return FALSE;
    // Keep the staged dashboard until cleanup completes so Restore can resume.
    BOOL clean = TRUE;
    for (unsigned i = COUNT; i > 1; i--)
        if (!remove_matching(files[i-1].path, files[i-1].hash))
            clean = FALSE;
    return clean && missing(SYS L"unit.key") && missing(SYS L"unit.pem")
        && remove_matching(STAGE, files[0].hash);
}

int WinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *command, int show)
{
    (void)instance; (void)previous; (void)command; (void)show;
    const WCHAR *title = L"Media Nav 9.1.3";
    enum { YES_NO_DEFAULT_NO = 0x104, YES = 6 };
    HANDLE lock = CreateMutexW(NULL, FALSE, L"MediaNavDashboardSetup");
    if (!lock || GetLastError() == ERROR_ALREADY_EXISTS)
        return 1;
    if (ready(TRUE)) {
        NKDbgPrintfW(RESTORE ? L"MN setup confirm restore\n" : L"MN setup confirm install\n");
        if (MessageBoxW(NULL, RESTORE ? L"Restaurer l'interface LG ?" :
                       L"Installer le tableau de bord experimental ?\nAlimentation stable et secours requis.",
                       title, YES_NO_DEFAULT_NO) == YES && ready(FALSE)) {
            if (RESTORE ? restore() : install()) {
                NKDbgPrintfW(RESTORE ? L"MN setup restored\n" : L"MN setup installed\n");
                MessageBoxW(NULL, L"Operation terminee. Redemarrez le poste.", title, 0);
                return 0;
            }
            NKDbgPrintfW(L"MN setup failed\n");
            MessageBoxW(NULL, L"Echec. Verifiez AppMain.exe et la sauvegarde avant de redemarrer.", title, 0);
            return 1;
        }
    }
    NKDbgPrintfW(L"MN setup refused\n");
    MessageBoxW(NULL, L"Operation annulee ou version incompatible.", title, 0);
    return 1;
}
