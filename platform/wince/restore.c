/* SPDX-License-Identifier: MIT */
/* Stop one matching preview and report what can be read. Never fix up a disk. */
#include "protocol.h"
#include "partner.h"

static BOOL stop(void)
{
    Session *s = map_session(TRUE);
    if (!s) {
        NKDbgPrintfW(L"MN restore no session confirmed\n");
        return FALSE;
    }
    if (memcmp(s->build, partner, sizeof partner) || !cancel(s)) {
        NKDbgPrintfW(L"MN restore unmatched session\n");
        return FALSE;
    }
    NKDbgPrintfW(L"MN restore requested\n");
    for (int i = 0; i < 80; ++i) {
        if (s->phase == STOPPED) {
            NKDbgPrintfW(L"MN restore stop confirmed\n");
            return TRUE;
        }
        Sleep(50);
    }
    NKDbgPrintfW(L"MN restore stop unconfirmed\n");
    return FALSE;
}

int WinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *command, int show)
{
    (void)previous; (void)command; (void)show;
    /* Keep this handle through exit. A second stop client must not race the
       first for its independent file check after the owner acknowledges. */
    if (!reserve_activity(L"MediaNavPreviewRestore")) {
        NKDbgPrintfW(L"MN restore unavailable\n");
        return 1;
    }
    WCHAR path[260];
    BYTE build[32];
    if (!identity(path, build)) {
        NKDbgPrintfW(L"MN restore refused\n");
        notice(instance, L"Outil incomplet. Aucun fichier réparé.");
        return 1;
    }
    BOOL stopped = stop();
    enum StockStatus status = check_stock(NULL);
    NKDbgPrintfW(L"MN restore files %u\n", (unsigned)status);
    if (status == STOCK_MATCH)
        notice(instance, stopped
               ? L"Aperçu fermé. Cinq fichiers LG conformes.\nAucune réparation du disque."
               : L"Fermeture non confirmée. Cinq fichiers LG conformes.\nAucune réparation du disque.");
    else
        notice(instance, stopped
               ? L"Aperçu fermé. Système LG non vérifié.\nAucune réparation. Préserver le disque."
               : L"Fermeture et système LG non vérifiés.\nAucune réparation. Préserver le disque.");
    return stopped && status == STOCK_MATCH ? 0 : 1;
}
