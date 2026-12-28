/* SPDX-License-Identifier: MIT */
#include "view.h"

void volume_layout(int phone)
{
    int volume = phone ? ui.volume : ui.audio.volume;
    int mute = phone ? PHONE_MUTE : volume == 0 ? LAB_RESTORE : LAB_SILENCE;
    if (!phone || ui.connected)
        icon_button((LabRect){622, 190, 136, 56}, volume == 0 ? "Rétablir" : "Couper",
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
    text(532, 180, BUTTON, !phone ? "Volume du poste" :
         ui.connected ? "Volume du téléphone" : "Volume à la reprise", p->low);
    char digits[12] = "";
    text(532, 234, DISPLAY, value < 0 ? "--" : number(digits + 11, value), p->ink);
    meter((LabRect){532, 254, 224, 8}, value, phone ? 10 : 31, p->accent);
    const char *status = phone ? (ui.save_error ? "Non enregistré" : "") :
                         ui.status < 0 ? "Non confirmé" : ui.status ? "En cours..." :
                         ui.muted ? "Sourdine" : !ui.enabled ? "Lecture seule" : "";
    text(532, 287, BUTTON, status, (phone ? ui.save_error : ui.status < 0) ? p->caution : p->low);
}

void transport(int live)
{
    int bt = bluetooth_music();
    int usb = !bt && ui.phone == LAB_PHONE_STORAGE;
    int playing = usb ? ui.usb.state == LOCAL_PLAYING : !bt && ui.playback == LAB_PLAYING;
    int paused = usb ? ui.usb.state == LOCAL_PAUSED : !bt && ui.playback == LAB_PAUSED;
    const char *toggle = playing ? "Pause" : paused ? "Reprendre" :
                         usb || (!bt && ui.playback == LAB_STOPPED) ? "Lecture" : "Lire / pause";
    static const enum BlueCommand commands[] = {BLUE_PREVIOUS, BLUE_TOGGLE, BLUE_NEXT};
    const char *labels[] = {"Précédent", toggle, "Suivant"};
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
            icon_button(shortcut, "Musique USB", LAB_SOURCE, SRC_USB, -1, USB);
        transport(ui.bluetooth.remote == 1 && !lab_bluetooth_call());
        volume_layout(0);
        return;
    }
    if (ui.phone == LAB_PHONE_STORAGE && ui.page != VIDEO)
        return usb_layout();
    if (video()) {
        back_button();
        icon_button((LabRect){44, 300, 436, 66}, "Lire la vidéo",
                    ui.mkv ? LAB_PLAY_MKV : LAB_PLAY_AVI, 0, 1, PLAYER);
        button((LabRect){530, 300, 109, 66}, "AVI", VIDEO_FORMAT, 0, !ui.mkv);
        button((LabRect){649, 300, 109, 66}, "MKV", VIDEO_FORMAT, 1, ui.mkv);
        return;
    }
    if (!lab_bluetooth_call()) {
        if (ui.bluetooth.remote == 1 && ui.enabled)
            icon_button(shortcut, "Audio Bluetooth", LAB_SOURCE, SRC_BLUETOOTH, -1, BT);
        else if (ui.bluetooth.status != BLUE_ABSENT)
            icon_button(shortcut, "Bluetooth", GO, BLUETOOTH, -1, BT);
    }
    if (ui.connected && (ui.phone_keys & 8))
        icon_button((LabRect){308, 88, 192, 52}, "Navigation", LAB_NAVIGATION, 0, -1, ROUTE);
    transport(ui.connected);
    volume_layout(1);
}

static void video_draw(void)
{
    text(184, 123, TITLE, "Vidéo USB", p->ink);
    panel((LabRect){24, 150, 476, 233});
    panel((LabRect){512, 150, 264, 233});
    icon(SCREEN, 56, 184, p->accent);
    text(82, 190, BUTTON, "Sur la clé USB", p->accent);
    text(44, 240, TITLE, ui.mkv ? "video.mkv" : "video.avi", p->ink);
    text(44, 274, BODY, ui.player == LAB_USB_MISSING ? "Fichier introuvable à la racine." :
         ui.player == LAB_PLAYER_ERROR ? "Échec de la lecture." : "Fichier à la racine de la clé.",
         ui.player == LAB_USB_READY ? p->low : p->caution);
    text(532, 190, BUTTON, "Format du fichier", p->low);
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
    text(24, 123, TITLE, bt ? "Audio Bluetooth" : "Android Auto", p->ink);
    panel((LabRect){24, 150, 476, 233});
    volume_draw(!bt);
    int ready = bt ? ui.bluetooth.remote == 1 : ui.connected;
    icon(bt ? BT : PHONE, 56, 183, ready ? p->accent : p->low);
    const char *status = bt ? (ready ? "Lecteur connecté" : "Lecteur déconnecté") :
                         !ready ? phone_status() : ui.phone == LAB_PHONE_WAITING ?
                         "Reprise en cours..." : ui.playback == LAB_PLAYING ? "En lecture" :
                         ui.playback == LAB_PAUSED ? "En pause" : ui.playback == LAB_STOPPED ?
                         "Lecture arrêtée" : "Téléphone connecté";
    text(80, 189, BUTTON, status, ready ? p->accent : p->low);
    const char *title = bt ? "Musique du téléphone" : ui.info.title[0] ? ui.info.title : "Musique du téléphone";
    const char *artist = bt ? (ready ? "Choisissez un titre sur le téléphone." : "Vérifiez la connexion Bluetooth.") :
                         !ready ? phone_hint() : ui.info.artist[0] ? ui.info.artist :
                         ui.phone_keys & 7 ? "Android Auto" : "Commandes indisponibles.";
    fit_text(44, 233, 436, TITLE, title, p->ink);
    fit_text(44, 268, 436, BODY, artist, p->low);
}
