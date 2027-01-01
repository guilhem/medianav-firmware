/* SPDX-License-Identifier: MIT */
/* Runs after provisioning. All output files are preallocated on the data volume. */
#include "boot.h"
#include <bearssl_rsa.h>
#include "disk.h"
#include "stock.h"
#include "issuer.h"

static Journal current, prior;
static unsigned page;
static BYTE payload[CAPACITY];

static BOOL approved(const Release *r)
{
    static BYTE exponent[] = {1, 0, 1};
    br_rsa_public_key key = {issuer, sizeof issuer, exponent, sizeof exponent};
    BYTE expected[32], actual[32];
    hash(r, offsetof(Release, signature), expected);
    return !memcmp(r->family, "MN913v01", 8) && r->revision &&
           (r->action == DASHBOARD || r->action == RESTORE_LG) &&
           br_rsa_i31_pkcs1_vrfy(r->signature, sizeof r->signature, BR_HASH_OID_SHA256,
                                32, &key, actual) && !memcmp(actual, expected, 32);
}

static BOOL read_page(unsigned i, Journal *j)
{
    HANDLE f = CreateFileW(pages[i], GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return FALSE;
    BOOL ok = length(f) == sizeof *j && exact(f, j, sizeof *j);
    return CloseHandle(f) && ok;
}

static BOOL valid(const Journal *j)
{
    static const BYTE idle[32];
    BYTE digest[32];
    hash(j, offsetof(Journal, checksum), digest);
    return !memcmp(j->format, "MNJRNL01", 8) && !memcmp(j->checksum, digest, 32) &&
           j->seq && j->slot <= 2 &&
           (j->target ? j->target <= 2 && j->target != j->slot &&
                        memcmp(j->copying, idle, 32) : !memcmp(j->copying, idle, 32)) &&
           (!j->slot || (j->active.action == DASHBOARD && j->active.revision <= j->highest &&
                         approved(&j->active)));
}

static BOOL load(void)
{
    Journal j[2];
    /* I/O errors can hide a newer commit. Only a torn, readable page can be ignored. */
    if (!read_page(0, j) || !read_page(1, j + 1))
        return FALSE;
    BOOL a = valid(j), b = valid(j + 1);
    if (!a && !b)
        return FALSE;
    page = !a || (b && j[1].seq > j[0].seq);
    current = j[page];
    prior = j[1 - page];
    return !a || !b || (current.seq - prior.seq == 1 && current.highest >= prior.highest);
}

static BOOL save(Journal *next)
{
    Journal check;
    if (current.seq == (DWORD)-1)
        return FALSE;
    next->seq = current.seq + 1;
    hash(next, offsetof(Journal, checksum), next->checksum);
    if (!valid(next) || !write_fixed(pages[1 - page], (const BYTE *)next, sizeof *next) ||
        !read_page(1 - page, &check) || memcmp(&check, next, sizeof check))
        return FALSE;
    prior = current;
    current = *next;
    page = 1 - page;
    return TRUE;
}

static BOOL compatible(const Release *r)
{
    return inspect(LG_SYSTEM L"aausb.dll", 0, r->driver) == 1 &&
           inspect(LG_SYSTEM L"gal-root.pem", 0, r->root) == 1;
}

static BOOL candidate(Release *r)
{
    /* Only the provisioned launcher recognizes this project format. */
    HANDLE f = CreateFileW(L"\\MD\\MN913.UPD", GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return FALSE;
    DWORD size = length(f);
    BOOL ok = exact(f, r, sizeof *r) && approved(r) && r->revision >= current.highest;
    BYTE digest[32];
    if (ok && r->revision == current.highest) {
        hash(r, sizeof *r, digest);
        ok = !memcmp(current.copying, digest, 32);
    }
    if (ok && r->action == DASHBOARD) {
        ok = size == sizeof *r + CAPACITY && compatible(r);
        if (ok) {
            NKDbgPrintfW(L"MN boot reading\n");
            ok = exact(f, payload, CAPACITY);
        }
        if (ok) {
            hash(payload, CAPACITY, digest);
            ok = !memcmp(digest, r->image, 32);
        }
    } else if (ok)
        ok = size == sizeof *r;
    return CloseHandle(f) && ok;
}

static BOOL stage(const Release *r, unsigned target)
{
    LPCTSTR path = slots[target];
    int ready = inspect(path, CAPACITY, r->image);
    if (ready < 0 || (current.slot &&
        inspect(slots[current.slot], CAPACITY, current.active.image) != 1))
        return FALSE;
    Journal next = current;
    if (r->revision > current.highest) {
        next.highest = r->revision;
        next.target = (BYTE)target;
        hash(r, sizeof *r, next.copying);
        if (!save(&next))
            return FALSE;
    } else
        NKDbgPrintfW(L"MN boot resume\n");
    if (!ready && (!write_fixed(path, payload, CAPACITY) || inspect(path, CAPACITY, r->image) != 1))
        return FALSE;
    /* Spend the attempt before executing anything. A reset now chooses the old slot. */
    next.target = 0;
    memset(next.copying, 0, sizeof next.copying);
    return save(&next);
}

static void select_lg(const Release *requested)
{
    Journal restore = current;
    restore.slot = 0;
    memset(&restore.active, 0, sizeof restore.active);
    /* A freeze retires the old UI without cancelling an interrupted update. */
    if (requested) {
        restore.highest = requested->revision;
        restore.target = 0;
        memset(restore.copying, 0, sizeof restore.copying);
    }
    if (save(&restore))
        NKDbgPrintfW(L"MN boot LG selected\n");
    else
        NKDbgPrintfW(L"MN boot LG selection unconfirmed\n");
}

static BOOL can_retire(void)
{
    /* A page already torn at boot can be reused. A new discrepancy cannot. */
    Journal on_disk;
    return current.slot && read_page(page, &on_disk) && !memcmp(&current, &on_disk, sizeof current) &&
           read_page(1 - page, &on_disk) && !memcmp(&prior, &on_disk, sizeof prior) &&
           inspect(slots[current.slot], CAPACITY, current.active.image) == 1;
}

void select_dashboard(void)
{
    BOOL lg_ok = inspect(LG_COPY, 0, original) == 1;
    enum Launch result = FAILED;
    BOOL confirmed = FALSE;
    if (!lg_ok)
        NKDbgPrintfW(L"MN boot LG copy invalid\n");
    if (inspect(LG_SYSTEM L"Version_Info.txt", 0, version) != 1 || !load())
        goto lg;
    Release incoming;
    if (lg_ok && candidate(&incoming)) {
        if (incoming.action == RESTORE_LG) {
            select_lg(&incoming);
            goto lg;
        }
        unsigned target = current.target ? current.target : (current.slot == 1 ? 2 : 1);
        if (stage(&incoming, target)) {
            NKDbgPrintfW(L"MN boot trial %u\n", target);
            result = supervise(slots[target]);
            if (result == STOP_UNKNOWN)
                return;
            if (result == HEALTHY) {
                Journal next = current;
                next.slot = target;
                next.active = incoming;
                confirmed = save(&next);
                if (confirmed)
                    NKDbgPrintfW(L"MN boot confirmed %u\n", target);
                else
                    NKDbgPrintfW(L"MN boot confirmation unverified\n");
                result = watch_dashboard();
                goto stopped;
            }
        }
    }
    if (current.slot && compatible(&current.active) &&
        inspect(slots[current.slot], CAPACITY, current.active.image) == 1) {
        NKDbgPrintfW(L"MN boot previous %u\n", (unsigned)current.slot);
        confirmed = TRUE;
        result = supervise(slots[current.slot]);
        if (result == HEALTHY)
            result = watch_dashboard();
    }
stopped:
    if (result == STOP_UNKNOWN)
        return;
    /* The dashboard may have been running for hours since the startup checks. */
    if (lg_ok && confirmed)
        lg_ok = inspect(LG_COPY, 0, original) == 1;
    if (lg_ok && confirmed && result == STALLED && can_retire())
        select_lg(NULL);
lg:
    if (lg_ok)
        start_lg();
    else
        NKDbgPrintfW(L"MN boot no verified application\n");
}
