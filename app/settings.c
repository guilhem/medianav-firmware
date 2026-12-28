/* SPDX-License-Identifier: MIT */
/* Settings and trip pages. Content area is x24..776, y88..383. */
#include "view.h"
#include <string.h>

enum { ROW_TOP = 140, ROW_STEP = 82, ROW_HEIGHT = 76 };

static const struct Row {
    const char *label;
    enum Setting setting;
} sound[] = {{"Fader avant / arrière", FADER}, {"Balance gauche / droite", BALANCE},
             {"Volume automatique", AUTO_VOLUME}},
  tone[] = {{"Graves", BASS}, {"Médiums", MID}, {"Aigus", TREBLE}},
  options[] = {{"RDS (FM)", RDS}, {"Infos trafic (TA)", TRAFFIC}, {"Mode régional", REGIONAL}};

static const struct Row *rows(void)
{
    return ui.page == SOUND ? sound : ui.page == TONE ? tone : options;
}

static int known(void)
{
    return ui.enabled && ui.audio.source >= 0;
}

/* An unavailable snapshot leaves the settings at zero, so check the source too. */
static int setting(enum Setting which)
{
    int value = ui.audio.setting[which];
    int low = which > AUTO_VOLUME && which < RDS ? 123 : 0;
    int high = which == AUTO_VOLUME ? 5 : which < RDS ? 133 : 1;
    return known() && value >= low && value <= high ? value : -1;
}

static LabRect row(int index)
{
    return (LabRect){24, ROW_TOP + ROW_STEP * index, 752, ROW_HEIGHT};
}

void settings_layout(void)
{
    switch (ui.page) {
    case SETTINGS: {
        static const struct {
            const char *label;
            enum Page page;
        } menu[] = {{"Son", SOUND}, {"Tonalité", TONE}, {"Options radio", OPTIONS},
                    {"Apparence", APPEARANCE}, {"Horloge", CLOCK}, {"Trajet", TRIP},
                    {"Éco-conduite", ECO}, {"Système", SYSTEM}};
        for (int i = 0; i < 8; i++)
            button((LabRect){24 + 191 * (i % 4), 88 + 150 * (i / 4), 179, 142},
                   menu[i].label, GO, menu[i].page, -1);
        break;
    }
    case SOUND:
    case TONE:
        for (int i = 0; i < 3; i++) {
            enum Setting which = rows()[i].setting;
            int valid = setting(which) >= 0, y = row(i).y + 10;
            button((LabRect){440, y, 96, 56}, "-", valid ? LAB_LESS : LAB_NONE, which, -1);
            button((LabRect){664, y, 96, 56}, "+", valid ? LAB_MORE : LAB_NONE, which, -1);
        }
        break;
    case OPTIONS:
        for (int i = 0; i < 3; i++) {
            enum Setting which = options[i].setting;
            int value = setting(which);
            button((LabRect){560, row(i).y + 10, 200, 56},
                   value < 0 ? "--" : value ? "Activé" : "Désactivé",
                   value < 0 ? LAB_NONE : value ? LAB_LESS : LAB_MORE, which, value == 1);
        }
        break;
    case APPEARANCE: {
        static const char *const themes[] = {"Automatique", "Jour", "Nuit"};
        for (int i = 0; i < 3; i++)
            button((LabRect){24 + 254 * i, 148, 244, 132}, themes[i], THEME, i, ui.theme == i);
        break;
    }
    case CLOCK:
        button((LabRect){540, 150, 106, 56}, "24 h", CLOCK_FORMAT, 0, !ui.twelve);
        button((LabRect){654, 150, 106, 56}, "12 h", CLOCK_FORMAT, 1, !!ui.twelve);
        for (int i = 1; i < 3; i++) {
            int step = i == 1 ? 60 : 1, y = row(i).y + 10;
            button((LabRect){540, y, 106, 56}, "-", CLOCK_ADJUST, -step, -1);
            button((LabRect){654, y, 106, 56}, "+", CLOCK_ADJUST, step, -1);
        }
        break;
    case TRIP:
        button((LabRect){576, 88, 200, 48}, "Éco-conduite", GO, ECO, -1);
        break;
    case ECO:
        button((LabRect){576, 88, 200, 48}, "Trajet", GO, TRIP, -1);
        break;
    case SYSTEM:
        button((LabRect){366, 88, 200, 48}, "Bluetooth", GO, BLUETOOTH, -1);
        button((LabRect){576, 88, 200, 48}, "Quitter", LAB_QUIT, 0, -1);
        break;
    case BLUETOOTH: {
        button((LabRect){366, 88, 200, 48}, "Retour", GO, SYSTEM, -1);
        enum BlueStatus status = ui.bluetooth.status;
        button((LabRect){576, 88, 200, 48}, "Actualiser",
               status == BLUE_READY || status == BLUE_TIMEOUT || status == BLUE_OFFLINE ?
               LAB_BLUE_REFRESH : LAB_NONE, 0, -1);
        enum BlueVisibility visibility = ui.bluetooth.visibility;
        int pairing = visibility >= BLUE_OPENING;
        int allowed = pairing ? visibility < BLUE_CLOSING :
                      status == BLUE_READY && ui.bluetooth.paired >= 0;
        button((LabRect){188, 88, 168, 48}, pairing ? "Annuler" : "Associer",
               allowed ? LAB_BLUE_PAIR : LAB_NONE, !pairing, -1);
        break;
    }
    default:
        break;
    }
}

static char *append(char *out, const char *part)
{
    while (*part)
        *out++ = *part++;
    *out = 0;
    return out;
}

static char *append_number(char *out, int value)
{
    char digits[12];
    digits[11] = 0;
    return append(out, number(digits + 11, value));
}

static char *append_two(char *out, int value)
{
    if (value < 10)
        out = append(out, "0");
    return append_number(out, value);
}

static char *append_hex(char *out, unsigned value, int digits)
{
    out = append(out, "0x");
    while (digits--)
        *out++ = "0123456789ABCDEF"[value >> (4 * digits) & 15];
    *out = 0;
    return out;
}

static void title(const char *label)
{
    text(24, 120, TITLE, label, p->ink);
}

static void audio_rows(const char *heading)
{
    title(heading);
    if (!known())
        text(240, 119, BODY, "Gestionnaire indisponible", p->caution);
    notice();
    for (int i = 0; i < 3; i++) {
        LabRect r = row(i);
        panel(r);
        text(48, r.y + 45, TITLE, rows()[i].label, p->ink);
        if (ui.page == OPTIONS)
            continue;
        enum Setting which = rows()[i].setting;
        int value = setting(which);
        char label[8] = "--";
        if (value >= 0) {
            if (which != AUTO_VOLUME)
                value -= 128;
            append_number(which != AUTO_VOLUME && value > 0 ? append(label, "+") : label, value);
        }
        centered((LabRect){536, r.y + 10, 128, 56}, TITLE, label, p->ink);
    }
}

static void appearance(void)
{
    title("Apparence");
    panel((LabRect){24, 296, 752, 84});
    text(48, 330, BODY, "Le mode automatique suit les feux du véhicule.", p->ink);
    text(48, 360, BODY,
         ui.lights == 2 ? "Feux allumés." :
         ui.lights == 1 ? "Feux éteints." :
                          "État des feux inconnu : le mode automatique reste en nuit.",
         p->low);
}

static void clock_page(void)
{
    title("Horloge");
    panel((LabRect){24, 140, 352, 240});
    text(48, 172, CAPTION, "Heure affichée", p->low);
    char now[9];
    clock_label(now);
    centered((LabRect){24, 184, 352, 80}, DISPLAY, now, p->ink);

    int offset = ui.clock_offset > 720 ? ui.clock_offset - 1440 : ui.clock_offset;
    int size = offset < 0 ? -offset : offset;
    char label[40];
    char *end = append(label, "Décalage local ");
    end = append(end, offset < 0 ? "-" : "+");
    end = append_number(end, size / 60);
    end = append(end, " h ");
    append_two(end, size % 60);
    centered((LabRect){24, 276, 352, 30}, BODY, label, p->ink);
    centered((LabRect){24, 320, 352, 24}, CAPTION, "L'horloge du véhicule", p->low);
    centered((LabRect){24, 342, 352, 24}, CAPTION, "n'est pas modifiée.", p->low);

    static const char *const labels[] = {"Format", "Heures", "Minutes"};
    for (int i = 0; i < 3; i++) {
        LabRect r = {392, row(i).y, 384, ROW_HEIGHT};
        panel(r);
        text(412, r.y + 45, TITLE, labels[i], p->ink);
    }
}

static void tile(int index, const char *heading, const char *value, const char *unit)
{
    LabRect r = {24 + 254 * (index % 3), 148 + 120 * (index / 3), 244, 112};
    panel(r);
    centered((LabRect){r.x, r.y + 10, r.width, 22}, CAPTION, heading, p->low);
    centered((LabRect){r.x, r.y + 34, r.width, 48}, DISPLAY, value, p->ink);
    centered((LabRect){r.x, r.y + 82, r.width, 22}, BODY, unit, p->low);
}

static void measure(int index, const char *heading, int tenths, const char *unit)
{
    char value[16] = "--";
    if (tenths >= 0 && unit) {
        char *end = append_number(value, tenths / 10);
        end = append(end, ",");
        append_number(end, tenths % 10);
    }
    tile(index, heading, value, unit ? unit : "");
}

static void trip(void)
{
    static const char *const consumption[] = {
        "l/100 km", "km/l", "mpg US", "mpg UK", "kWh/100 km", "miles/kWh",
    };
    const Trip *t = &ui.trip;
    int unit = t->consumption_unit;
    const char *distance = t->distance_unit == 0 ? "km" : t->distance_unit == 1 ? "miles" : 0;
    const char *speed = t->distance_unit == 0 ? "km/h" : t->distance_unit == 1 ? "mph" : 0;
    /* The unit of the total is not established when consumption is in MPG. */
    const char *total = unit == 0 || unit == 1 ? "litres" : unit == 4 || unit == 5 ? "kWh" : 0;

    title("Trajet");
    text(132, 110, CAPTION, "Valeurs non horodatées,", p->low);
    text(132, 130, CAPTION, "elles peuvent dater d'un trajet précédent.", p->low);
    measure(0, "Distance", t->distance_tenths, distance);

    char value[16] = "--", detail[20] = "";
    if (t->duration_s >= 0) {
        int days = t->duration_s / 86400, hours = t->duration_s / 3600 % 24;
        int minutes = t->duration_s / 60 % 60;
        char *end = append_number(value, days ? days : hours);
        if (days) {
            append(end, " j");
            end = append_number(detail, hours);
            end = append(end, " h ");
            end = append_two(end, minutes);
            append(end, " min");
        } else {
            end = append(end, " h ");
            append_two(end, minutes);
        }
    }
    tile(1, "Durée de fonctionnement", value, detail);

    measure(2, "Vitesse moyenne", t->speed_tenths, speed);
    measure(3, "Consommation moyenne", t->consumption_tenths,
            (unsigned)unit < 6 ? consumption[unit] : 0);
    measure(4, "Total consommé", t->total_tenths, total);
    measure(5, "Sans consommation", t->free_distance_tenths, distance);
}

static void score(char value[12], int points)
{
    append(value, "--");
    if (points >= 0 && points <= 100)
        append_number(value, points);
}

static void eco(void)
{
    static const char *const labels[] = {"Accélération", "Passage des vitesses", "Anticipation"};
    const int points[] = {ui.trip.score_acceleration, ui.trip.score_gear,
                          ui.trip.score_anticipation};
    char value[12];

    title("Éco-conduite");
    text(220, 110, CAPTION, "Scores non horodatés,", p->low);
    text(220, 130, CAPTION, "peut-être d'un trajet précédent.", p->low);
    panel((LabRect){24, 148, 260, 232});
    centered((LabRect){24, 168, 260, 24}, CAPTION, "Score global", p->low);
    score(value, ui.trip.score_overall);
    centered((LabRect){24, 222, 260, 70}, DISPLAY, value, p->accent);
    centered((LabRect){24, 310, 260, 30}, BODY, "sur 100", p->low);

    for (int i = 0; i < 3; i++) {
        int y = 148 + 80 * i;
        panel((LabRect){296, y, 480, 72});
        text(320, y + 34, TITLE, labels[i], p->ink);
        score(value, points[i]);
        text(752 - text_width(TITLE, value), y + 34, TITLE, value, p->ink);
        round_fill((LabRect){320, y + 48, 432, 10}, 4, p->edge);
        if (points[i] > 0 && points[i] <= 100) {
            int width = 432 * points[i] / 100;
            round_fill((LabRect){320, y + 48, width < 10 ? 10 : width, 10}, 4, p->accent);
        }
    }
}

static void system_row(int index, const char *heading, const char *value)
{
    LabRect r = {24, 140 + 49 * index, 752, 46};
    panel(r);
    text(48, r.y + 29, BODY, heading, p->low);
    text(752 - text_width(TITLE, value), r.y + 31, TITLE, value, p->ink);
}

int lab_bluetooth_ringing(void)
{
    return ui.bluetooth.call == BLUE_RINGING;
}

int lab_bluetooth_call(void)
{
    return ui.bluetooth.call != BLUE_IDLE;
}

int lab_set_bluetooth(const Bluetooth *bt)
{
    if (!memcmp(&ui.bluetooth, bt, sizeof *bt))
        return 0;
    /* A new call takes the screen; its end gives back the page the driver was on. */
    if (bt->call && !ui.bluetooth.call) {
        ui.before_call = ui.page;
        ui.page = CALL;
        ui.dark = 0;
    } else if (!bt->call && ui.page == CALL)
        ui.page = ui.before_call;
    ui.bluetooth = *bt;
    return 1;
}

static const char *profile(int connected)
{
    return connected < 0 ? "Inconnu" : connected ? "Connecté" : "Déconnecté";
}

static void bluetooth_page(void)
{
    static const char *const states[] = {
        "Service absent", "Service détecté", "Vérification...", "Sans réponse", "Indisponible", "Prêt", "Vérification..."
    };
    static const char *const calls[] = {"--", "Entrant", "Sortant", "En cours"};
    const Bluetooth *bt = &ui.bluetooth;
    title("Bluetooth");
    if (bt->visibility >= BLUE_OPENING) {
        panel((LabRect){24, 140, 752, 242});
        if (bt->visibility != BLUE_VISIBLE) {
            centered((LabRect){24, 230, 752, 60}, TITLE, bt->visibility == BLUE_OPENING ?
                     "Activation de la visibilité..." : "Arrêt de la visibilité...", p->ink);
            return;
        }
        char code[12] = "";
        centered((LabRect){24, 160, 752, 40}, BODY, "Saisissez ce code sur le téléphone", p->low);
        centered((LabRect){24, 214, 752, 90}, DISPLAY, number(code + 11, bt->pin), p->ink);
        centered((LabRect){24, 320, 752, 40}, BODY, "Visibilité limitée à 2 minutes.", p->low);
        return;
    }
    system_row(0, "Module Bluetooth", bt->visibility == BLUE_PAIR_FAILED ?
               "Association impossible" : states[bt->status]);
    char digits[12] = "";
    system_row(1, "Appareils associés", bt->paired < 0 ? "--" : number(digits + 11, bt->paired));
    system_row(2, "Mains libres", profile(bt->hands_free));
    system_row(3, "Commandes multimédias", profile(bt->remote));
    system_row(4, "Appel Bluetooth", calls[bt->call]);
}

static void system_page(void)
{
    title("Système");
    system_row(0, "Version MediaNav prise en charge", "9.1.3");
    system_row(1, "Gestionnaire radio", known() ? "Disponible" :
               ui.audio.source >= 0 ? "Lecture seule" : "Indisponible");
    system_row(2, "Dernière commande radio",
               !known() ? "--" : ui.status == 1 ? "En attente" :
               ui.status < 0 ? "Non confirmée" : "Aucune en attente");
    char message[40] = "--";
    if (ui.seen) {
        char *end = append_hex(message, ui.code, 4);
        end = append(end, " / ");
        append_hex(end, ui.value, 8);
    }
    system_row(3, "Message 0x8064 (code / valeur)", message);
    system_row(4, "Service Bluetooth", ui.bluetooth.status ? "Détecté" : "Non détecté");
}

void settings_draw(void)
{
    if (ui.save_error && (ui.page == APPEARANCE || ui.page == CLOCK))
        text(370, 119, BODY, "Réglages non enregistrés", p->caution);
    switch (ui.page) {
    case SOUND: audio_rows("Son"); break;
    case TONE: audio_rows("Tonalité"); break;
    case OPTIONS: audio_rows("Options radio"); break;
    case APPEARANCE: appearance(); break;
    case CLOCK: clock_page(); break;
    case TRIP: trip(); break;
    case ECO: eco(); break;
    case SYSTEM: system_page(); break;
    case BLUETOOTH: bluetooth_page(); break;
    default: break; /* The menu is made of buttons only. */
    }
}

void notice(void)
{
    if (ui.status)
        centered((LabRect){500, 88, 275, 48}, BUTTON, ui.status < 0 ? "Non confirmé" :
                 "En cours...", ui.status < 0 ? p->caution : p->accent);
}
