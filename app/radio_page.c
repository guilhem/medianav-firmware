/* SPDX-License-Identifier: MIT */
#include "view.h"

static void preset_layout(void)
{
    int save = ui.enabled && ui.status != 1 && !ui.audio.source && ui.audio.station.khz && !ui.audio.scanning;
    back_button();
    icon_button((LabRect){563, 88, 213, 52}, tr(ui.saving ? T_CANCEL : T_RADIO_STORE),
           save || ui.saving ? SAVE_MODE : LAB_NONE, 0, ui.saving, ui.saving ? NONE : SAVE);
    for (int i = 0; i < RADIO_PRESETS; i++)
        control((LabRect){24 + i % 4 * 191, 151 + i / 4 * 80, 179, 71},
               ui.audio.name[i][0] ? ui.audio.name[i] : tr(T_RADIO_EMPTY), ui.saving ? LAB_STORE : LAB_RECALL, i,
               ui.audio.preset == i && ui.audio.name[i][0], NONE, SLOT);
}

static void list_layout(void)
{
    back_button();
    icon_button((LabRect){469, 88, 169, 52}, tr(ui.audio.scanning ? T_STOP : T_REFRESH),
           ui.audio.scanning ? LAB_STOP_SCAN : LAB_SCAN, 0, ui.audio.scanning, ui.audio.scanning ? STOP : RELOAD);
    control((LabRect){648, 88, 59, 52}, "<", ui.scroll > 0 ? SCROLL : LAB_NONE, ui.scroll - 1, -1, BACK, SYMBOL);
    control((LabRect){717, 88, 59, 52}, ">", ui.scroll < 3 ? SCROLL : LAB_NONE, ui.scroll + 1, -1, FORWARD, SYMBOL);
    for (int i = 0; i < 9; i++) {
        int entry = ui.scroll * 9 + i;
        int slot = RADIO_PRESETS + entry;
        control((LabRect){24 + i % 3 * 254, 151 + i / 3 * 80, 244, 71},
               ui.audio.name[slot][0] ? ui.audio.name[slot] : "--", LAB_RECALL, slot,
               ui.audio.listed == entry && ui.audio.name[slot][0], NONE, STATION);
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
        button((LabRect){24 + (sources == 4 ? 110 : 88) * i, 88, sources == 4 ? 100 : 80, 52},
               labels[i], LAB_SOURCE, i, selected);
    }
    icon_button((LabRect){464, 88, 167, 52}, tr(T_RADIO_PRESETS), a->source ? LAB_NONE : GO, PRESETS, -1, SAVE);
    icon_button((LabRect){641, 88, 135, 52}, tr(T_RADIO_LIST), a->source ? LAB_NONE : GO, STATIONS, -1, LIST);

    control((LabRect){42, 300, 103, 66}, "-", LAB_STEP, -1, -1, MINUS, SYMBOL);
    control((LabRect){154, 300, 103, 66}, "<<", LAB_SEEK, -1, -1, SEEK_DOWN, SYMBOL);
    control((LabRect){267, 300, 103, 66}, ">>", LAB_SEEK, 1, -1, SEEK_UP, SYMBOL);
    control((LabRect){379, 300, 103, 66}, "+", LAB_STEP, 1, -1, PLUS, SYMBOL);
    volume_layout(0);
}

static void station(const MicomAudio *a)
{
    panel((LabRect){24, 150, 476, 233});
    if (a->source > 0 && (ui.enabled || a->source != 9)) {
        text(44, 184, CAPTION, tr(T_RADIO_SOURCE_CAPTION), p->accent);
        text(43, 234, DISPLAY, tr(a->source == 1 ? T_RADIO_AUX_INPUT :
             a->source == 2 ? T_RADIO_USB_AUDIO : a->source == 5 ? T_BLUETOOTH :
             a->source == 9 ? T_RADIO_NO_SOURCE : T_RADIO_OTHER_SOURCE), p->ink);
        text(45, 271, BODY, tr(T_RADIO_SELECT_BAND), p->low);
        return;
    }
    const RadioStation *s = &a->station;
    text(44, 184, CAPTION, tr(!ui.enabled ? T_RADIO_TUNER_READ_ONLY :
            a->band ? T_RADIO_AM_CAPTION : T_RADIO_FM_CAPTION), p->accent);
    if (!s->khz) {
        text(44, 232, TITLE, tr(T_RADIO_UNAVAILABLE), p->ink);
        text(45, 269, BODY, tr(T_RADIO_WAITING_DATA), p->low);
        return;
    }
    char frequency[RADIO_LABEL];
    radio_frequency(frequency, s->khz, decimal_separator());
    if (s->ps[0] || s->text[0]) {
        LabRect badge = {414, 162, 66, 28};
        round_fill(badge, 10, p->tint);
        centered(badge, CAPTION, "RDS", p->accent);
    }
    if (s->ps[0]) {
        int x = 474 - text_width(TITLE, frequency);
        fit_text(43, 233, x - 55, text_width(DISPLAY, s->ps) < x - 56 ? DISPLAY : TITLE, s->ps, p->ink);
        text(x, 232, TITLE, frequency, p->low);
    } else
        text(43, 233, DISPLAY, frequency, p->ink);
    if (s->text[0]) {
        const char *line = s->text;
        line = text_line(45, 257, 431, BODY, line, p->low);
        fit_text(45, 280, 431, BODY, line, p->low);
    } else
        text(45, 269, BODY, tr(a->scanning ? T_RADIO_SEARCHING :
             a->band ? T_RADIO_AM_BANDS :
             s->ps[0] ? T_RADIO_NO_TEXT : T_RADIO_NO_NAME), p->low);
}

void radio_draw(void)
{
    const MicomAudio *a = &ui.audio;
    if (ui.page == PRESETS || ui.page == STATIONS) {
        char page[40];
        const char *title;
        if (ui.status)
            title = tr(ui.status < 0 ? T_UNCONFIRMED : T_IN_PROGRESS);
        else if (ui.saving)
            title = tr(T_RADIO_CHOOSE_PRESET);
        else if (ui.page == PRESETS)
            title = tr(a->band ? T_RADIO_PRESETS_AM : T_RADIO_PRESETS_FM);
        else {
            int scan = a->scanning;
            char *end = append(page, tr(scan ? T_RADIO_SCAN :
                               a->band ? T_RADIO_STATIONS_AM : T_RADIO_STATIONS_FM));
            end = append(end, scan ? "  " : "   ");
            end = append_number(end, scan ? (a->progress <= 9 ? a->progress : 9) : ui.scroll + 1);
            append(end, scan ? " / 10" : " / 4");
            title = page;
        }
        centered((LabRect){168, 88, ui.page == PRESETS ? 389 : 295, 52}, TITLE, title,
                 ui.status < 0 ? p->caution : p->ink);
        return;
    }
    station(a);
    volume_draw(0);
}
