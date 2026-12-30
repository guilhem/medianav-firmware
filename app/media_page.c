/* SPDX-License-Identifier: MIT */
#include "view.h"

void volume_layout(int phone)
{
    int volume = phone ? ui.volume : ui.audio.volume;
    int mute = phone ? PHONE_MUTE : volume == 0 ? LAB_RESTORE : LAB_SILENCE;
    if (!phone || ui.connected)
        icon_button((LabRect){622, 190, 136, 56}, tr(volume == 0 ? T_MEDIA_UNMUTE : T_MEDIA_MUTE),
                    mute, phone ? 0 : ui.restore, volume == 0, volume == 0 ? SPEAKER : MUTE);
    control((LabRect){530, 300, 109, 66}, "-", !phone ? LAB_VOLUME : volume ? GAIN : LAB_NONE,
                -1, -1, MINUS, SYMBOL);
    control((LabRect){649, 300, 109, 66}, "+", !phone ? LAB_VOLUME : volume < 10 ? GAIN : LAB_NONE,
                1, -1, PLUS, SYMBOL);
}

void volume_draw(int phone)
{
    int value = phone ? ui.volume : ui.audio.volume;
    panel((LabRect){512, 150, 264, 233});
    text(532, 180, BUTTON, tr(!phone ? T_MEDIA_CAR_VOLUME :
         ui.connected ? T_MEDIA_PHONE_VOLUME : T_MEDIA_RESUME_VOLUME), p->low);
    char digits[12] = "";
    text(532, 234, DISPLAY, value < 0 ? "--" : number(digits + 11, value), p->ink);
    meter((LabRect){532, 254, 224, 8}, value, phone ? 10 : 31, p->accent);
    const char *status = phone ? (ui.save_error ? tr(T_NOT_SAVED) : "") :
                         ui.status < 0 ? tr(T_UNCONFIRMED) : ui.status ? tr(T_IN_PROGRESS) :
                         ui.muted ? tr(T_MEDIA_MUTED) : !ui.enabled ? tr(T_READ_ONLY) : "";
    text(532, 287, BUTTON, status, (phone ? ui.save_error : ui.status < 0) ? p->caution : p->low);
}

void transport(int live)
{
    int bt = bluetooth_music();
    int usb = !bt && ui.phone == LAB_PHONE_STORAGE;
    int playing = usb ? ui.usb.state == LOCAL_PLAYING : !bt && ui.playback == LAB_PLAYING;
    int paused = usb ? ui.usb.state == LOCAL_PAUSED : !bt && ui.playback == LAB_PAUSED;
    const char *toggle = tr(playing ? T_PAUSE : paused ? T_RESUME :
                            usb || (!bt && ui.playback == LAB_STOPPED) ? T_PLAY : T_PLAY_PAUSE);
    static const enum BlueCommand commands[] = {BLUE_PREVIOUS, BLUE_TOGGLE, BLUE_NEXT};
    const char *labels[] = {tr(T_PREVIOUS), toggle, tr(T_NEXT)};
    const enum Icon icons[] = {PREV, playing ? PAUSE : PLAYER, NEXT};
    for (int i = 0; i < 3; ++i) {
        int action = bt ? LAB_BLUE_COMMAND : usb ? (i == 1 ? LAB_USB_TOGGLE : LAB_USB_SKIP) : LAB_PREVIOUS + i;
        int arg = bt ? (int)commands[i] : usb ? i - 1 : 0;
        int enabled = live && (bt || usb || (ui.phone_keys & (1u << i)));
        icon_button((LabRect){42 + 142 * i + (i == 2 ? 24 : 0), 300, i == 1 ? 156 : 132, 66},
                    labels[i], enabled ? action : LAB_NONE, arg, i == 1 && enabled, icons[i]);
    }
}

static int video(void)
{
    return ui.page == VIDEO && ui.phone == LAB_PHONE_STORAGE && ui.player != LAB_NO_PLAYER;
}

void media_layout(void)
{
    LabRect shortcut = {512, 88, 264, 52};
    if (bluetooth_music()) {
        if (ui.phone == LAB_PHONE_STORAGE && !lab_bluetooth_call())
            icon_button(shortcut, tr(T_USB_MUSIC), LAB_SOURCE, SRC_USB, -1, USB);
        transport(ui.bluetooth.remote == 1 && !lab_bluetooth_call());
        volume_layout(0);
        return;
    }
    if (ui.phone == LAB_PHONE_STORAGE && ui.page != VIDEO)
        return usb_layout();
    if (video()) {
        back_button();
        icon_button((LabRect){44, 300, 436, 66}, tr(T_MEDIA_PLAY_VIDEO),
                    ui.mkv ? LAB_PLAY_MKV : LAB_PLAY_AVI, 0, 1, PLAYER);
        button((LabRect){530, 300, 109, 66}, "AVI", VIDEO_FORMAT, 0, !ui.mkv);
        button((LabRect){649, 300, 109, 66}, "MKV", VIDEO_FORMAT, 1, ui.mkv);
        return;
    }
    if (!lab_bluetooth_call()) {
        if (ui.bluetooth.remote == 1 && ui.enabled)
            icon_button(shortcut, tr(T_MEDIA_BLUETOOTH_AUDIO), LAB_SOURCE, SRC_BLUETOOTH, -1, BT);
        else if (ui.bluetooth.status != BLUE_ABSENT)
            icon_button(shortcut, tr(T_BLUETOOTH), GO, BLUETOOTH, -1, BT);
    }
    if (ui.connected && (ui.phone_keys & 8))
        icon_button((LabRect){308, 88, 192, 52}, tr(T_MEDIA_NAVIGATION), LAB_NAVIGATION, 0, -1, ROUTE);
    transport(ui.connected);
    volume_layout(1);
}

static void video_draw(void)
{
    text(184, 123, TITLE, tr(T_MEDIA_USB_VIDEO), p->ink);
    panel((LabRect){24, 150, 476, 233});
    panel((LabRect){512, 150, 264, 233});
    icon(SCREEN, 56, 184, p->accent);
    text(82, 190, BUTTON, tr(T_MEDIA_ON_USB), p->accent);
    text(44, 240, TITLE, ui.mkv ? "video.mkv" : "video.avi", p->ink);
    text(44, 274, BODY, tr(ui.player == LAB_USB_MISSING ? T_MEDIA_VIDEO_MISSING :
            ui.player == LAB_PLAYER_ERROR ? T_MEDIA_PLAYBACK_FAILED : T_MEDIA_VIDEO_AT_ROOT),
         ui.player == LAB_USB_READY ? p->low : p->caution);
    text(532, 190, BUTTON, tr(T_MEDIA_FILE_FORMAT), p->low);
    text(532, 248, DISPLAY, ui.mkv ? "MKV" : "AVI", p->ink);
}

void media_draw(void)
{
    int bt = bluetooth_music();
    if (!bt) {
        if (ui.phone == LAB_PHONE_STORAGE && ui.page != VIDEO)
            return usb_draw();
        if (video())
            return video_draw();
    }
    text(24, 123, TITLE, bt ? tr(T_MEDIA_BLUETOOTH_AUDIO) : "Android Auto", p->ink);
    panel((LabRect){24, 150, 476, 233});
    volume_draw(!bt);
    int ready = bt ? ui.bluetooth.remote == 1 : ui.connected;
    icon(bt ? BT : PHONE, 56, 183, ready ? p->accent : p->low);
    const char *status = bt ? tr(ready ? T_MEDIA_PLAYER_CONNECTED : T_MEDIA_PLAYER_DISCONNECTED) :
                         !ready ? phone_status() : tr(ui.phone == LAB_PHONE_WAITING ? T_MEDIA_RESUMING :
                         ui.playback == LAB_PLAYING ? T_MEDIA_PLAYING :
                         ui.playback == LAB_PAUSED ? T_MEDIA_PAUSED :
                         ui.playback == LAB_STOPPED ? T_MEDIA_STOPPED : T_MEDIA_PHONE_CONNECTED);
    text(80, 189, BUTTON, status, ready ? p->accent : p->low);
    const char *title = !bt && ui.info.title[0] ? ui.info.title : tr(T_MEDIA_PHONE_MUSIC);
    const char *artist = bt ? tr(ready ? T_MEDIA_CHOOSE_ON_PHONE : T_MEDIA_CHECK_BLUETOOTH) :
                         !ready ? phone_hint() : ui.info.artist[0] ? ui.info.artist :
                         ui.phone_keys & 7 ? "Android Auto" : tr(T_MEDIA_NO_CONTROLS);
    fit_text(44, 233, 436, TITLE, title, p->ink);
    fit_text(44, 268, 436, BODY, artist, p->low);
}
