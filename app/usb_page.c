/* SPDX-License-Identifier: MIT */
#include "view.h"

enum { PER_PAGE = 8 };

void lab_set_usb(const LocalAudioStatus *status, const char *(*title)(int))
{
    if (ui.usb.count != status->count || ui.usb.scanning != status->scanning ||
        (ui.press.action == LAB_USB_TOGGLE && ui.usb.state != status->state))
        lab_cancel();
    ui.usb = *status;
    ui.track_title = title;
    if (!status->count && ui.before_call == TRACKS)
        ui.before_call = MEDIA;
    if ((ui.page == TRACKS || (ui.page == CALL && ui.before_call == TRACKS)) &&
        ui.scroll * PER_PAGE >= status->count) {
        ui.scroll = 0;
        if (!status->count && ui.page == TRACKS)
            ui.page = MEDIA;
    }
}

enum UsbRoute lab_usb_route(void)
{
    if (ui.phone != LAB_PHONE_STORAGE)
        return USB_ABSENT;
    if (!ui.enabled || ui.standby || lab_bluetooth_call() || ui.audio.scanning)
        return USB_UNAVAILABLE;
    if (ui.audio.source == 2)
        return USB_ROUTED;
    return ui.status == 1 ? USB_PENDING : USB_SELECT;
}

static int can_play(void)
{
    enum UsbRoute route = lab_usb_route();
    return ui.usb.count && (route == USB_SELECT || route == USB_ROUTED);
}

void usb_layout(void)
{
    const LocalAudioStatus *s = &ui.usb;
    int live = can_play();
    if (ui.page == TRACKS) {
        back_button();
        control((LabRect){612, 88, 77, 52}, "<", ui.scroll ? SCROLL : LAB_NONE, ui.scroll - 1, -1, BACK, SYMBOL);
        control((LabRect){699, 88, 77, 52}, ">", (ui.scroll + 1) * PER_PAGE < s->count ?
               SCROLL : LAB_NONE, ui.scroll + 1, -1, FORWARD, SYMBOL);
        for (int i = 0; i < PER_PAGE; ++i) {
            int track = ui.scroll * PER_PAGE + i;
            if (track >= s->count)
                break;
            control((LabRect){24 + i % 2 * 381, 150 + i / 2 * 59, 371, 53},
                   ui.track_title(track), live ? LAB_USB_TRACK : LAB_NONE, track, track == s->track, NONE, TRACK);
        }
        return;
    }
    icon_button((LabRect){304, 88, 148, 52}, tr(T_USB_TRACKS), s->count ? GO : LAB_NONE, TRACKS, -1, LIST);
    icon_button((LabRect){462, 88, 164, 52}, tr(T_REFRESH),
                s->state || s->scanning ? LAB_NONE : LAB_USB_SCAN, 0, -1, RELOAD);
    if (ui.player)
        icon_button((LabRect){636, 88, 140, 52}, tr(T_USB_VIDEO), GO, VIDEO, -1, SCREEN);
    transport(live);
    icon_button((LabRect){530, 168, 228, 58}, tr(T_USB_SHUFFLE), live ? LAB_USB_SHUFFLE : LAB_NONE,
                !s->shuffle, s->shuffle, SHUFFLE);
    icon_button((LabRect){530, 237, 228, 58}, tr(s->repeat == LOCAL_REPEAT_ONE ? T_USB_REPEAT_ONE :
                   s->repeat == LOCAL_REPEAT_ALL ? T_USB_REPEAT_ALL : T_USB_REPEAT_OFF),
                live ? LAB_USB_REPEAT : LAB_NONE, (s->repeat + 1) % 3, !!s->repeat, REPEAT);
    icon_button((LabRect){530, 306, 228, 58}, tr(T_STOP), s->state ? LAB_USB_STOP : LAB_NONE, 0, -1, STOP);
}

static const char *duration(char buf[12], unsigned ms)
{
    unsigned seconds = ms / 1000;
    buf[11] = 0;
    buf[10] = '0' + seconds % 10;
    buf[9] = '0' + seconds / 10 % 6;
    buf[8] = ':';
    return number(buf + 8, seconds / 60);
}

void usb_draw(void)
{
    const LocalAudioStatus *s = &ui.usb;
    if (ui.page == TRACKS) {
        char digits[12] = "";
        text(190, 123, TITLE, tr(s->partial ? T_USB_PARTIAL_LIST : T_USB_LIST_TITLE),
             s->partial ? p->caution : p->ink);
        text(427, 120, BODY, tr(T_USB_PAGE), p->low);
        text(489, 120, BUTTON, number(digits + 11, ui.scroll + 1), p->ink);
        text(524, 120, BODY, "/", p->low);
        text(550, 120, BUTTON, number(digits + 11, (s->count + PER_PAGE - 1) / PER_PAGE), p->ink);
        return;
    }
    text(24, 123, TITLE, tr(T_USB_MUSIC), p->ink);
    panel((LabRect){24, 150, 476, 233});
    panel((LabRect){512, 150, 264, 233});
    static const enum TextId errors[] = {
        T_NONE, T_USB_ERR_DISCONNECTED, T_USB_ERR_EMPTY, T_USB_ERR_FORMAT,
        T_USB_ERR_PLAYBACK, T_USB_ERR_OUTPUT
    };
    const char *state = tr(s->scanning ? T_USB_SCANNING :
                           s->partial && !s->count ? T_USB_PARTIAL_LIST : s->error ? errors[s->error] :
                           !ui.enabled ? T_READ_ONLY : ui.status < 0 ? T_USB_SOURCE_UNCONFIRMED :
                           ui.status ? T_USB_WAITING : s->state == LOCAL_PLAYING ? T_MEDIA_PLAYING :
                           s->state == LOCAL_PAUSED ? T_MEDIA_PAUSED : T_READY);
    text(44, 182, BUTTON, state, s->error || ui.status < 0 ? p->caution : p->accent);
    if (s->count && s->track >= 0) {
        char label[24];
        char *end = append_number(label, s->track + 1);
        append_number(append(end, " / "), s->count);
        text(480 - text_width(BUTTON, label), 182, BUTTON, label, p->low);
    }
    fit_text(44, 223, 435, TITLE, s->count ? ui.track_title(s->track < 0 ? 0 : s->track) :
              tr(T_USB_FORMATS), p->ink);
    char digits[12];
    text(44, 255, BODY, duration(digits, s->elapsed_ms), p->low);
    const char *end = duration(digits, s->duration_ms);
    text(480 - text_width(BODY, end), 255, BODY, end, p->low);
    meter((LabRect){44, 270, 436, 8}, s->elapsed_ms / 1000, s->duration_ms / 1000, p->accent);
}
