/* SPDX-License-Identifier: MIT */
/* Test only. The host starts with an empty QEMU bus and attaches devices on demand. */
#include "accessory_wince.h"
#include <string.h>
#include <aausb.h>
#include "ehci.h"
#include "rt_driver.h"

static BOOL request(HANDLE dev, DWORD code, DWORD *input, DWORD *output)
{
    DWORD count = 0;
    BOOL ok = DeviceIoControl(dev, code, input, input ? sizeof(*input) : 0,
                              output, sizeof(*output), &count, NULL);
    if (!ok || count != sizeof(*output)) {
        NKDbgPrintfW(L"LAB AAU ioctl %lu bytes %lu error %lu\n",
                     code, count, ok ? 0UL : GetLastError());
        return FALSE;
    }
    return TRUE;
}

int accessory_attached(HANDLE dev)
{
    /* Only the first port is wired on the synthetic board. */
    DWORD present;
    return request(dev, LAB_ATTACHED, NULL, &present) ? (int)present : -1;
}

BOOL start_accessory(HANDLE dev)
{
    DWORD result;
    return request(dev, IOCTL_AAU_START, NULL, &result) && result == EHCI_OK;
}

int connect_accessory(HANDLE dev, DWORD timeout)
{
    DWORD result;
    return request(dev, IOCTL_AAU_CONNECT, &timeout, &result) ? (int)result : EHCI_ERR;
}

BOOL stop_accessory(HANDLE dev)
{
    DWORD result;
    return request(dev, IOCTL_AAU_STOP, NULL, &result) && result == EHCI_OK;
}

BOOL read_stick(void)
{
    static const char expected[] = "LAB-USB\n";
    BYTE data[sizeof(expected)];
    DWORD count = 0;

    HANDLE file = CreateFileW(AAU_STICK L"\\HANDOFF.TXT", GENERIC_READ, 1, NULL,
                              OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return FALSE;
    BOOL ok = ReadFile(file, data, sizeof(data), &count, NULL);
    return CloseHandle(file) && ok && count == sizeof(expected) - 1 &&
           !memcmp(data, expected, count);
}

static BOOL test_driver(AccessoryTask task)
{
    HANDLE registration = RegisterDevice(L"AAU", 1, AAU_DLL, 0);
    BOOL ok = FALSE;
    if (!registration) {
        NKDbgPrintfW(L"LAB AAU registration error %lu\n", GetLastError());
        return FALSE;
    }
    HANDLE dev = CreateFileW(L"AAU1:", GENERIC_READ | GENERIC_WRITE, 0,
                             NULL, OPEN_EXISTING, 0, NULL);
    if (dev != INVALID_HANDLE_VALUE) {
        ok = task(dev);
        ok = CloseHandle(dev) && ok;
    }
    return DeregisterDevice(registration) && ok;
}

BOOL with_accessory_driver(AccessoryTask task)
{
    static const wchar_t dir[] = L"\\Temp\\aa";
    BOOL ok = FALSE;

    if (CreateDirectoryW(dir, NULL)) {
        if (CopyFileW(L"\\Storage Card\\System\\aausb.dll", AAU_DLL, TRUE)) {
            ok = test_driver(task);
            ok = DeleteFileW(AAU_DLL) && ok;
        }
        ok = RemoveDirectoryW(dir) && ok;
    }
    return ok;
}
