/* SPDX-License-Identifier: MIT */
/* Installs the launcher or puts LG back. UpgradeManager starts this program from the
   stick as \MD\Special_tool.exe, with or without a working AppMain.exe, so the same
   stick finishes a run that lost power. */
#include "../session.h"
#include "disk.h"
#include "stock.h"
#include "launcher.h"

#define STICK L"\\MD\\MN\\"
#define LG_COPY LG_SYSTEM L"LGHome.exe"

IMPORT int MessageBoxW(HWND, LPCTSTR, LPCTSTR, unsigned);
IMPORT HWND CreateWindowExW(unsigned, LPCTSTR, LPCTSTR, unsigned, int, int, int, int, HWND, HANDLE, HINSTANCE, void *);
IMPORT BOOL UpdateWindow(HWND);
IMPORT HANDLE OpenProcess(DWORD, BOOL, DWORD);
IMPORT BOOL TerminateProcess(HANDLE, DWORD);
IMPORT DWORD SetFilePointer(HANDLE, LONG, LONG *, DWORD);
IMPORT int lstrcmpiW(LPCTSTR, LPCTSTR);

typedef struct {
    DWORD size, usage, pid, heap, module, threads, parent;
    LONG priority;
    DWORD flags;
    WCHAR name[260];
    DWORD base, key;
} Entry;
_Static_assert(sizeof(Entry) == 564, "CE process entry");
IMPORT HANDLE CreateToolhelp32Snapshot(DWORD, DWORD);
IMPORT BOOL Process32First(HANDLE, Entry *);
IMPORT BOOL Process32Next(HANDLE, Entry *);
IMPORT BOOL CloseToolhelp32Snapshot(HANDLE);

static BYTE data[2 * 1024 * 1024];

static DWORD load(LPCTSTR path)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    DWORD size = length(f);
    BOOL ok = size <= sizeof data && exact(f, data, size);
    return CloseHandle(f) && ok ? size : 0;
}

static DWORD load_exact(LPCTSTR path, const BYTE *digest)
{
    DWORD size = load(path);
    BYTE actual[32];
    hash(data, size, actual);
    return memcmp(actual, digest, 32) ? 0 : size;
}

/* Overwrite a file of the same size in place, so its FAT entries stay untouched. */
static BOOL store(LPCTSTR path, DWORD size)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    BOOL ready = f != INVALID_HANDLE_VALUE && length(f) == size;
    if (f != INVALID_HANDLE_VALUE)
        CloseHandle(f);
    if (!ready) {
        f = CreateFileW(path, GENERIC_WRITE, 0, NULL, 2 /* CREATE_ALWAYS */, 0, NULL);
        if (f == INVALID_HANDLE_VALUE)
            return FALSE;
        ready = SetFilePointer(f, size, NULL, 0) == size && SetEndOfFile(f) && FlushFileBuffers(f);
        if (!CloseHandle(f) || !ready)
            return FALSE;
    }
    BYTE digest[32];
    hash(data, size, digest);
    return write_fixed(path, data, size) && inspect(path, size, digest) == 1;
}

/* A running image cannot be opened for writing. End it, or only report whether it runs. */
static BOOL running(LPCTSTR name, BOOL end)
{
    static Entry e;
    HANDLE list = CreateToolhelp32Snapshot(2 | 0x40000000 /* processes, no heaps */, 0);
    if (list == INVALID_HANDLE_VALUE)
        return TRUE;
    BOOL left = FALSE;
    e.size = sizeof e;
    for (BOOL more = Process32First(list, &e); more; more = Process32Next(list, &e)) {
        if (lstrcmpiW(e.name, name))
            continue;
        HANDLE p = end ? OpenProcess(0x00100001, FALSE, e.pid) : NULL;
        left |= !p || !TerminateProcess(p, 1) || WaitForSingleObject(p, 5000) != 0;
        if (p)
            CloseHandle(p);
    }
    CloseToolhelp32Snapshot(list);
    return left;
}

/* The rest of the file is padding, so a cut there still leaves a complete launcher.
   Read no more than that. Loading all of it beside a live dashboard has frozen CE. */
static BOOL installed(void)
{
    BYTE actual[32];
    HANDLE f = CreateFileW(LG_APP, GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return FALSE;
    BOOL ok = exact(f, data, LAUNCHER_SIZE);
    CloseHandle(f);
    hash(data, LAUNCHER_SIZE, actual);
    return ok && !memcmp(actual, launcher_code, 32);
}

static const struct { LPCTSTR from, to; BOOL optional; } files[] = {
    {STICK L"aausb.dll", LG_SYSTEM L"aausb.dll", FALSE},
    {STICK L"gal-root.pem", LG_SYSTEM L"gal-root.pem", FALSE},
    {STICK L"unit.pem", LG_SYSTEM L"unit.pem", TRUE},
    {STICK L"unit.key", LG_SYSTEM L"unit.key", TRUE},
};
enum { FILES = sizeof files / sizeof *files };

static BOOL absent(unsigned i)
{
    return files[i].optional && GetFileAttributesW(files[i].from) == (DWORD)-1;
}

static BOOL same_files(void)
{
    for (unsigned i = 0; i < FILES; ++i) {
        BYTE digest[32];
        if (absent(i))
            continue;
        DWORD size = load(files[i].from);
        hash(data, size, digest);
        if (!size || inspect(files[i].to, size, digest) != 1)
            return FALSE;
    }
    return TRUE;
}

static BOOL journals(void)
{
    for (int i = 0; i < 2; ++i) {
        Journal *j = (Journal *)data;
        memset(data, 0, sizeof *j);
        memcpy(j->format, "MNJRNL01", 8);
        j->seq = i + 1;
        hash(j, offsetof(Journal, checksum), j->checksum);
        if (!store(pages[i], sizeof *j))
            return FALSE;
        memset(data, 0, CAPACITY);
        if (!store(slots[i + 1], CAPACITY))
            return FALSE;
    }
    return TRUE;
}

/* Everything the launcher needs exists and is verified before LG's file changes. */
static BOOL prepare(BOOL original_in_place)
{
    DWORD size;
    if (!load_exact(STICK L"Launch.bin", launcher))
        return FALSE;
    if (original_in_place && inspect(LG_COPY, 0, original) != 1 &&
        (!(size = load(LG_APP)) || !store(LG_COPY, size)))
        return FALSE;
    if (inspect(LG_COPY, 0, original) != 1)
        return FALSE;
    for (unsigned i = 0; i < FILES; ++i) {
        if (absent(i))
            continue;
        if (!(size = load(files[i].from)) || !store(files[i].to, size))
            return FALSE;
    }
    CreateDirectoryW(L"\\Storage Card4\\MN", NULL);
    CreateDirectoryW(DATA L"A", NULL);
    CreateDirectoryW(DATA L"B", NULL);
    return journals();
}

static BOOL replace(LPCTSTR from, const BYTE *digest)
{
    DWORD size = load_exact(from, digest);
    if (!size)
        return FALSE;
    NKDbgPrintfW(L"MN setup replacing\n");
    return !running(L"AppMain.exe", TRUE) && store(LG_APP, size);
}

static int finish(HINSTANCE instance, LPCTSTR text, BOOL stay)
{
    HWND window = CreateWindowExW(8 /* WS_EX_TOPMOST */, L"STATIC", text, 0x90800001u, 60, 160, 680, 160,
                                  NULL, NULL, instance, NULL);
    if (window)
        UpdateWindow(window);
    Sleep(stay ? INFINITE : 5000);
    return 0;
}

int WinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *command, int show)
{
    (void)previous; (void)command; (void)show;
    SetLastError(0);
    HANDLE once = CreateMutexW(NULL, FALSE, L"MediaNav.913.Setup");
    if (!once || GetLastError() == ERROR_ALREADY_EXISTS)
        return 1;
    NKDbgPrintfW(L"MN setup started\n");
    if (inspect(LG_SYSTEM L"Version_Info.txt", 0, version) != 1)
        return finish(instance, L"\nVersion différente de 9.1.3.\nRien n'a été modifié.", FALSE);
    BOOL live = running(L"APP.EXE", FALSE);
    BOOL current = installed();
    BOOL original_in_place = !current && !live && inspect(LG_APP, 0, original) == 1;
    /* Any launcher waits beside its dashboard and leaves once it has started LG.
       Give it time to choose. If it is still stuck after that, treat it as damaged,
       except that the install stick never replaces its own launcher. */
    for (int i = 0; !original_in_place && !live && i < 60 && running(L"AppMain.exe", FALSE); ++i) {
        Sleep(500);
        live = running(L"APP.EXE", FALSE);
    }
    if (GetFileAttributesW(STICK L"Launch.bin") == (DWORD)-1) {
        if (live) {
            /* Ending it has frozen CE. MN913.UPD on this stick makes the launcher
               choose LG at the next start, and then nothing holds AppMain.exe. */
            NKDbgPrintfW(L"MN setup needs restart\n");
            return finish(instance, L"\nRetour à LG au prochain démarrage.\nLaisser la clé, couper puis remettre le contact.", TRUE);
        }
        if (original_in_place)
            return finish(instance, L"\nL'interface LG est déjà en place.", FALSE);
        if (!replace(LG_COPY, original)) {
            NKDbgPrintfW(L"MN setup failed\n");
            return finish(instance, L"\nRetour à LG impossible.\nLaisser la clé, couper puis remettre le contact.", TRUE);
        }
        NKDbgPrintfW(L"MN setup LG restored\n");
        return finish(instance, L"\nInterface LG rétablie.\nRetirer la clé, couper puis remettre le contact.", TRUE);
    }
    if (live || (current && running(L"AppMain.exe", FALSE))) {
        if (current && same_files()) {
            NKDbgPrintfW(L"MN setup current\n");
            return 0;
        }
        NKDbgPrintfW(L"MN setup needs LG\n");
        return finish(instance, L"\nCette clé contient une autre version.\nRevenir d'abord à LG avec l'autre clé.", FALSE);
    }
    /* LG showing with the launcher in place means the last dashboard was cut or refused.
       Ask once. A damaged AppMain.exe means an earlier run was cut, so just finish it. */
    if ((current || original_in_place) &&
        MessageBoxW(NULL, L"Installer le nouveau tableau de bord ?\nMoteur tournant, à l'arrêt. Laisser la clé branchée.",
                    L"Media Nav 9.1.3", 0x50104 /* yes/no, default no, topmost, foreground */) != 6)
        return 0;
    NKDbgPrintfW(L"MN setup preparing\n");
    if (!prepare(original_in_place)) {
        NKDbgPrintfW(L"MN setup refused\n");
        return finish(instance, L"\nInstallation impossible.\nLe programme de démarrage n'a pas été modifié.", FALSE);
    }
    if (!current && !replace(STICK L"Launch.bin", launcher)) {
        NKDbgPrintfW(L"MN setup failed\n");
        return finish(instance, replace(LG_COPY, original) ?
                      L"\nÉchec. Interface LG rétablie.\nRetirer la clé, couper puis remettre le contact." :
                      L"\nInstallation incomplète.\nLaisser la clé, couper puis remettre le contact.", TRUE);
    }
    NKDbgPrintfW(L"MN setup installed\n");
    return finish(instance, L"\nInstallation terminée.\nLaisser la clé, couper puis remettre le contact.", TRUE);
}
