/* SPDX-License-Identifier: MIT */
#include "view.h"

static void preset_layout(void)
{
    int save = ui.enabled && ui.status != 1 && !ui.audio.source && ui.audio.station.khz && !ui.audio.scanning;
    button((LabRect){24, 88, 140, 52}, "Retour", GO, RADIO, -1);
    button((LabRect){563, 88, 213, 52}, ui.saving ? "Annuler" : "Mémoriser",
           save || ui.saving ? SAVE_MODE : LAB_NONE, 0, ui.saving);
    for (int i = 0; i < RADIO_PRESETS; i++)
        button((LabRect){24 + i % 4 * 191, 151 + i / 4 * 80, 179, 71},
               ui.audio.name[i][0] ? ui.audio.name[i] : "Libre", ui.saving ? LAB_STORE : LAB_RECALL, i,
               ui.audio.preset == i && ui.audio.name[i][0]);
}

static void list_layout(void)
{
    button((LabRect){24, 88, 128, 52}, "Retour", GO, RADIO, -1);
    button((LabRect){469, 88, 169, 52}, ui.audio.scanning ? "Arrêter" : "Actualiser",
           ui.audio.scanning ? LAB_STOP_SCAN : LAB_SCAN, 0, ui.audio.scanning);
    button((LabRect){648, 88, 59, 52}, "<", ui.scroll > 0 ? SCROLL : LAB_NONE, ui.scroll - 1, -1);
    button((LabRect){717, 88, 59, 52}, ">", ui.scroll < 3 ? SCROLL : LAB_NONE, ui.scroll + 1, -1);
    for (int i = 0; i < 9; i++) {
        int entry = ui.scroll * 9 + i;
        int slot = RADIO_PRESETS + entry;
        button((LabRect){24 + i % 3 * 254, 151 + i / 3 * 80, 244, 71},
               ui.audio.name[slot][0] ? ui.audio.name[slot] : "--", LAB_RECALL, slot,
               ui.audio.listed == entry && ui.audio.name[slot][0]);
    }
}

void radio_layout(void)
{
    if (ui.page == PRESETS)
        return preset_layout();
    if (ui.page == STATIONS)
        return list_layout();
    static const char *const labels[] = {"FM", "AM", "AUX", "USB", "BT"};
    const MicomAudio *a = &ui.audio;
    /* Bluetooth is offered only while Blue.exe reports a media player. */
    int sources = ui.bluetooth.remote == 1 ||
                  (lab_bluetooth_source() && ui.bluetooth.status != BLUE_ABSENT) ? 5 : 4;
    for (int i = 0; i < sources; i++) {
        int selected = i < 2 ? a->source == 0 && a->band == i :
                       a->source == (i == SRC_BLUETOOTH ? 5 : i - 1);
        button((LabRect){24 + (sources == 4 ? 110 : 88) * i, 88, sources == 4 ? 100 : 80, 58},
               labels[i], LAB_SOURCE, i, selected);
    }
    button((LabRect){464, 88, 167, 58}, "Mémoires", a->source ? LAB_NONE : GO, PRESETS, -1);
    button((LabRect){641, 88, 135, 58}, "Liste", a->source ? LAB_NONE : GO, STATIONS, -1);

    button((LabRect){41, 301, 103, 68}, "-", LAB_STEP, -1, -1);
    button((LabRect){154, 301, 103, 68}, "<<", LAB_SEEK, -1, -1);
    button((LabRect){267, 301, 103, 68}, ">>", LAB_SEEK, 1, -1);
    button((LabRect){380, 301, 103, 68}, "+", LAB_STEP, 1, -1);
    button((LabRect){631, 198, 126, 54}, a->volume == 0 ? "Rétablir" : "Couper",
           a->volume == 0 ? LAB_RESTORE : LAB_SILENCE, ui.restore, a->volume == 0);
    button((LabRect){533, 301, 106, 68}, "-", LAB_VOLUME, -1, -1);
    button((LabRect){651, 301, 106, 68}, "+", LAB_VOLUME, 1, -1);
}

static void station(const MicomAudio *a)
{
    panel((LabRect){24, 156, 476, 227});
    if (a->source > 0 && (ui.enabled || a->source != 9)) {
        text(44, 184, CAPTION, "SOURCE AUDIO", p->accent);
        text(43, 234, DISPLAY, a->source == 1 ? "Entrée AUX" : a->source == 2 ? "Audio USB" :
             a->source == 5 ? "Bluetooth" : a->source == 9 ? "Aucune source" : "Autre source", p->ink);
        text(45, 271, BODY, "Sélectionnez FM ou AM pour écouter la radio.", p->low);
        return;
    }
    const RadioStation *s = &a->station;
    text(44, 184, CAPTION, !ui.enabled ? "TUNER EN LECTURE SEULE" :
         a->band ? "RADIO AM" : "RADIO FM", p->accent);
    if (!s->khz) {
        text(44, 232, TITLE, "Radio indisponible", p->ink);
        text(45, 269, BODY, "En attente des données du poste.", p->low);
        return;
    }
    char frequency[RADIO_LABEL];
    radio_frequency(frequency, s->khz);
    if (s->ps[0] || s->text[0])
        text(438, 184, CAPTION, "RDS", p->accent);
    if (s->ps[0]) {
        int x = 474 - text_width(TITLE, frequency);
        text(43, 233, text_width(DISPLAY, s->ps) < x - 56 ? DISPLAY : TITLE, s->ps, p->ink);
        text(x, 232, TITLE, frequency, p->low);
    } else
        text(43, 233, DISPLAY, frequency, p->ink);
    if (s->text[0]) {
        const char *line = s->text;
        for (int y = 257; *line && y < 297; y += 22)
            line = text_line(45, y, 431, BODY, line, p->low);
    } else
        text(45, 269, BODY, a->scanning ? "Recherche des stations..." :
             a->band ? "Grandes et moyennes ondes" :
             s->ps[0] ? "Aucun texte diffusé." : "Pas de nom de station.", p->low);
}

void radio_draw(void)
{
    const MicomAudio *a = &ui.audio;
    if (ui.page == PRESETS || ui.page == STATIONS) {
        char page[] = "Stations FM   1 / 4";
        page[9] = a->band ? 'A' : 'F';
        page[14] += ui.scroll;
        char progress[] = "Recherche  0 / 10";
        progress[11] += a->progress <= 9 ? a->progress : 9;
        const char *title = ui.saving ? "Choisissez une mémoire" : ui.page == PRESETS ?
                            (a->band ? "Mémoires AM" : "Mémoires FM") : a->scanning ? progress : page;
        centered((LabRect){168, 88, ui.page == PRESETS ? 389 : 295, 52}, TITLE,
                 ui.status < 0 ? "Non confirmé" : ui.status ? "En cours..." : title,
                 ui.status < 0 ? p->caution : p->ink);
        return;
    }
    station(a);
    panel((LabRect){512, 156, 264, 227});
    text(534, 184, CAPTION, "VOLUME DU POSTE", p->accent);
    char level[12] = "";
    text(534, 240, DISPLAY, a->volume < 0 ? "--" : number(level + 11, a->volume), p->ink);
    round_fill((LabRect){534, 261, 222, 6}, 3, p->edge);
    if (a->volume > 0)
        round_fill((LabRect){534, 261, 222 * a->volume / 31, 6}, 3, p->accent);
    const char *status = ui.status < 0 ? "Non confirmé" : ui.status ? "En cours..." :
                         ui.muted ? "Sourdine" : !ui.enabled ? "Lecture seule" : "";
    text(534, 291, BUTTON, status, ui.status < 0 ? p->caution : p->accent);
}
