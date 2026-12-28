/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include <wincrypt.h>
#include "policy.h"

/* Only the private, version-checked installation uses the manager controls. */
#ifdef MEDIANAV_INSTALL
enum { installed = 1 };
#else
enum { installed = 0 };
#endif
int policy_audio(void) { return installed; }
int policy_bluetooth(void) { return installed; }
int policy_preferences(void) { return installed; }

int policy_pairing_pin(void)
{
    HCRYPTPROV provider;
    DWORD value = 0;
    if (!CryptAcquireContext(&provider, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT | CRYPT_SILENT))
        return -1;
    BOOL ok = CryptGenRandom(provider, sizeof value, (BYTE *)&value);
    return CryptReleaseContext(provider, 0) && ok ? (int)(value % 9000 + 1000) : -1;
}

int policy_phone(rtaa_tls_config *tls)
{
    return google_phone(tls);
}
