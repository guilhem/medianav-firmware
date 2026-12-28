/* SPDX-License-Identifier: MIT */
/* CE 6 MIPS declarations used by the dashboard. */
#pragma once
#include <stddef.h>

typedef unsigned short WORD;
typedef unsigned long DWORD, DWORD_PTR, ULONG, *PDWORD;
typedef long LONG;
typedef int BOOL;
typedef unsigned char BYTE, *PBYTE;
typedef wchar_t WCHAR;
typedef const WCHAR *LPCTSTR;
typedef const void *LPCVOID;
typedef void *HANDLE, *HINSTANCE, *HWAVEIN, *HWAVEOUT, *HWND, *HDC, *LPVOID;
typedef char *LPSTR;
#define WINAPI
#define TRUE 1
#define FALSE 0
#define INFINITE 0xffffffffUL
#define WAIT_TIMEOUT 258
#define WAVE_FORMAT_PCM 1
#define WHDR_DONE 1
#define WHDR_PREPARED 2
#define CALLBACK_NULL 0
#define CALLBACK_EVENT 0x50000
#define MMSYSERR_NOERROR 0

typedef struct {
    WORD wFormatTag, nChannels;
    DWORD nSamplesPerSec, nAvgBytesPerSec;
    WORD nBlockAlign, wBitsPerSample, cbSize;
} WAVEFORMATEX;
typedef struct {
    LPSTR lpData;
    DWORD dwBufferLength, dwBytesRecorded;
    DWORD_PTR dwUser;
    volatile DWORD dwFlags;
    DWORD dwLoops;
    void *lpNext;
    DWORD_PTR reserved;
} WAVEHDR;

_Static_assert(offsetof(WAVEFORMATEX, cbSize) == 16, "PCM format layout");
_Static_assert(sizeof(WAVEHDR) == 32, "CE wave header layout");

#define IMPORT __declspec(dllimport)
IMPORT unsigned waveOutOpen(HWAVEOUT *, unsigned, const WAVEFORMATEX *, DWORD_PTR, DWORD_PTR, DWORD);
IMPORT unsigned waveOutSetVolume(HWAVEOUT, DWORD);
IMPORT unsigned waveOutPrepareHeader(HWAVEOUT, WAVEHDR *, unsigned);
IMPORT unsigned waveOutWrite(HWAVEOUT, WAVEHDR *, unsigned);
IMPORT unsigned waveOutUnprepareHeader(HWAVEOUT, WAVEHDR *, unsigned);
IMPORT unsigned waveOutReset(HWAVEOUT);
IMPORT unsigned waveOutClose(HWAVEOUT);
IMPORT unsigned waveInOpen(HWAVEIN *, unsigned, const WAVEFORMATEX *, DWORD_PTR, DWORD_PTR, DWORD);
IMPORT unsigned waveInPrepareHeader(HWAVEIN, WAVEHDR *, unsigned);
IMPORT unsigned waveInAddBuffer(HWAVEIN, WAVEHDR *, unsigned);
IMPORT unsigned waveInStart(HWAVEIN);
IMPORT unsigned waveInReset(HWAVEIN);
IMPORT unsigned waveInUnprepareHeader(HWAVEIN, WAVEHDR *, unsigned);
IMPORT unsigned waveInClose(HWAVEIN);

IMPORT HANDLE CreateMutexW(void *, int, const wchar_t *);
IMPORT int ReleaseMutex(HANDLE);
IMPORT HANDLE CreateThread(void *, DWORD, DWORD (*)(LPVOID), LPVOID, DWORD, DWORD *);
IMPORT HANDLE CreateEventW(void *, int, int, const wchar_t *);
#define CreateEvent CreateEventW
IMPORT int EventModify(HANDLE, DWORD);
#define SetEvent(event) EventModify((event), 3)
IMPORT DWORD WaitForSingleObject(HANDLE, DWORD);
IMPORT int CloseHandle(HANDLE);
IMPORT void NKDbgPrintfW(const wchar_t *, ...);
IMPORT void Sleep(DWORD);
IMPORT DWORD GetTickCount(void);

/* CE accesses these critical sections only through its own functions. */
typedef union {
    unsigned long long alignment;
    unsigned char storage[64];
} CRITICAL_SECTION;

_Static_assert(sizeof(HANDLE) == 4 && sizeof(DWORD) == 4 && sizeof(WCHAR) == 2,
               "expected the Windows CE MIPS ABI");

#define DLL_PROCESS_DETACH 0
#define DLL_PROCESS_ATTACH 1
#define PAGE_READONLY 0x02
#define PAGE_READWRITE 0x04
#define FILE_MAP_READ 0x04
#define FILE_MAP_WRITE 0x02
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#define ERROR_NO_MORE_FILES 18
#define ERROR_ALREADY_EXISTS 183
#define PAGE_NOCACHE 0x200
#define ERROR_INVALID_PARAMETER 87
#define ERROR_TIMEOUT 1460
#define ERROR_DEVICE_NOT_CONNECTED 1167
#define ERROR_IO_DEVICE 1117
#define GENERIC_READ 0x80000000UL
#define GENERIC_WRITE 0x40000000UL
#define OPEN_EXISTING 3
#define OPEN_ALWAYS 4
#define INVALID_HANDLE_VALUE ((HANDLE)-1)

IMPORT void InitializeCriticalSection(CRITICAL_SECTION *);
IMPORT void DeleteCriticalSection(CRITICAL_SECTION *);
IMPORT void EnterCriticalSection(CRITICAL_SECTION *);
IMPORT void LeaveCriticalSection(CRITICAL_SECTION *);
IMPORT void SetLastError(DWORD);
IMPORT DWORD GetLastError(void);
IMPORT DWORD GetFileSize(HANDLE, DWORD *);
IMPORT HANDLE CreateFileMappingW(HANDLE, void *, DWORD, DWORD, DWORD, LPCTSTR);
IMPORT void *MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, DWORD);
IMPORT BOOL UnmapViewOfFile(const void *);
IMPORT HANDLE RegisterDevice(LPCTSTR, DWORD, LPCTSTR, DWORD);
IMPORT BOOL DeregisterDevice(HANDLE);
IMPORT HANDLE CreateFileW(LPCTSTR, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
IMPORT DWORD GetFileAttributesW(LPCTSTR);
IMPORT BOOL CreateDirectoryW(LPCTSTR, void *);
IMPORT BOOL RemoveDirectoryW(LPCTSTR);
IMPORT BOOL CopyFileW(LPCTSTR, LPCTSTR, BOOL);
IMPORT BOOL DeleteFileW(LPCTSTR);
IMPORT BOOL DeviceIoControl(HANDLE, DWORD, LPVOID, DWORD, LPVOID, DWORD, PDWORD, LPVOID);
IMPORT BOOL ReadFile(HANDLE, LPVOID, DWORD, PDWORD, LPVOID);
IMPORT BOOL WriteFile(HANDLE, LPCVOID, DWORD, PDWORD, LPVOID);
IMPORT BOOL FlushFileBuffers(HANDLE);
IMPORT BOOL SetEndOfFile(HANDLE);

typedef struct {
    DWORD length, baud, flags;
    WORD reserved, xon_limit, xoff_limit;
    BYTE bits, parity, stop;
    char chars[5];
    WORD reserved1;
} DCB;
_Static_assert(sizeof(DCB) == 28 && offsetof(DCB, bits) == 18, "CE serial port layout");
IMPORT BOOL GetCommState(HANDLE, DCB *);
IMPORT BOOL SetCommState(HANDLE, const DCB *);
IMPORT BOOL SetCommTimeouts(HANDLE, const DWORD *);
IMPORT BOOL ClearCommError(HANDLE, DWORD *, DWORD *);
