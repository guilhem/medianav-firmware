/* SPDX-License-Identifier: MIT */
#include "view.h"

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
        *end++ = decimal_separator();
        append_number(end, tenths % 10);
    }
    tile(index, heading, value, unit ? unit : "");
}

static void trip(void)
{
    const char *const consumption[] = {
        "l/100 km", "km/l", "mpg US", "mpg UK", "kWh/100 km", tr(T_VEHICLE_MILES_PER_KWH),
    };
    const Trip *t = &ui.vehicle.trip;
    int unit = t->consumption_unit;
    const char *distance = t->distance_unit == 0 ? "km" : t->distance_unit == 1 ? tr(T_VEHICLE_MILES) : 0;
    const char *speed = t->distance_unit == 0 ? "km/h" : t->distance_unit == 1 ? "mph" : 0;
    /* The unit of the total is not established when consumption is in MPG. */
    const char *total = unit == 0 || unit == 1 ? tr(T_VEHICLE_LITRES) : unit == 4 || unit == 5 ? "kWh" : 0;

    measure(0, tr(T_VEHICLE_DISTANCE), t->distance_tenths, distance);

    char value[16] = "--", detail[20] = "";
    if (t->duration_s >= 0) {
        int days = t->duration_s / 86400, hours = t->duration_s / 3600 % 24;
        int minutes = t->duration_s / 60 % 60;
        char *end = append_number(value, days ? days : hours);
        if (days) {
            append(append(end, " "), tr(T_VEHICLE_DAY_UNIT));
            end = append_number(detail, hours);
            end = append(end, " h ");
            end = append_two(end, minutes);
            append(end, " min");
        } else {
            end = append(end, " h ");
            append_two(end, minutes);
        }
    }
    tile(1, tr(T_VEHICLE_DURATION), value, detail);

    measure(2, tr(T_VEHICLE_AVERAGE_SPEED), t->speed_tenths, speed);
    measure(3, tr(T_VEHICLE_AVERAGE_CONSUMPTION), t->consumption_tenths,
            (unsigned)unit < 6 ? consumption[unit] : 0);
    measure(4, tr(T_VEHICLE_TOTAL_CONSUMED), t->total_tenths, total);
    measure(5, tr(T_VEHICLE_FREE_DISTANCE), t->free_distance_tenths, distance);
}

static void score(char value[12], int points)
{
    append(value, "--");
    if (points >= 0 && points <= 100)
        append_number(value, points);
}

static void eco(void)
{
    static const enum TextId labels[] = {T_VEHICLE_ACCELERATION, T_VEHICLE_GEAR_SHIFTING,
                                         T_VEHICLE_ANTICIPATION};
    const int points[] = {ui.vehicle.trip.score_acceleration, ui.vehicle.trip.score_gear,
                          ui.vehicle.trip.score_anticipation};
    char value[12];

    panel((LabRect){24, 148, 260, 232});
    centered((LabRect){24, 168, 260, 24}, CAPTION, tr(T_VEHICLE_OVERALL_SCORE), p->low);
    score(value, ui.vehicle.trip.score_overall);
    centered((LabRect){24, 222, 260, 70}, DISPLAY, value, p->accent);
    centered((LabRect){24, 310, 260, 30}, BODY, tr(T_VEHICLE_OUT_OF_100), p->low);

    for (int i = 0; i < 3; i++) {
        int y = 148 + 80 * i;
        panel((LabRect){296, y, 480, 72});
        text(320, y + 34, TITLE, tr(labels[i]), p->ink);
        score(value, points[i]);
        text(752 - text_width(TITLE, value), y + 34, TITLE, value, p->ink);
        meter((LabRect){320, y + 48, 432, 10}, points[i], 100, p->accent);
    }
}

static void outside(int x, int y, enum Font face, Color ink)
{
    char digits[12] = "";
    int t = vehicle_outside(ui.temperature);
    int fahrenheit = (ui.temperature & 255) == 2;
    if (t == TEMP_UNKNOWN) {
        centered((LabRect){x - 44, y - 18, 88, 36}, BUTTON, "--", ink);
        return;
    }
    const char *label = number(digits + 11, t);
    int w = text_width(face, label);
    int baseline = y + (face == DISPLAY ? 15 : face == TITLE ? 10 : 7);
    int left = x - (w + 25) / 2;
    text(left, baseline, face, label, ink);
    ring(left + w + 6, baseline - (face == DISPLAY ? 26 : 15), 3, 1, ink);
    text(left + w + 12, baseline, BUTTON, fahrenheit ? "F" : "C", ink);
}

static const char *state(int bit, enum TextId on, enum TextId off)
{
    return ui.vehicle.flags < 0 ? "--" : tr(ui.vehicle.flags & bit ? on : off);
}

void vehicle_banner(void)
{
    /* The original window covers [108,690) x [16,79). Keep its entire centre clear. */
    char time[9];
    clock_label(time);
    Color accent = RGB(126, 193, 255), white = RGB(245, 249, 250);
    round_fill((LabRect){12, 8, 776, 77}, 19, 0);
    fill((LabRect){103, 26, 1, 42}, p->low);
    fill((LabRect){694, 26, 1, 42}, p->low);
    centered((LabRect){14, 15, 88, 22}, CAPTION, tr(T_VEHICLE_TIME), accent);
    centered((LabRect){14, 38, 88, 36}, ui.twelve ? CAPTION : BUTTON, time, white);
#ifndef MEDIANAV_PREVIEW
    centered((LabRect){695, 15, 92, 22}, CAPTION, tr(T_VEHICLE_OUTSIDE_BANNER), accent);
    outside(741, 56, BUTTON, white);
#endif
}

void vehicle_strip(void)
{
    panel((LabRect){24, 324, 752, 59});
    icon(CAR, 58, 353, p->accent);
    text(90, 361, TITLE, tr(T_VEHICLE), p->ink);
    fill((LabRect){220, 339, 1, 29}, p->edge);
    text(239, 359, BODY, tr(T_VEHICLE_CONTACT), p->low);
    text(316, 359, BUTTON, state(MICOM_IGNITION, T_VEHICLE_CONTACT_ON_SHORT, T_VEHICLE_CONTACT_OFF_SHORT), p->ink);
    fill((LabRect){393, 339, 1, 29}, p->edge);
    text(412, 359, BODY, tr(T_VEHICLE_LIGHTS), p->low);
    text(466, 359, BUTTON, state(MICOM_LIGHTS, T_VEHICLE_LIGHTS_ON_SHORT, T_VEHICLE_LIGHTS_OFF_SHORT), p->ink);
    fill((LabRect){564, 339, 1, 29}, p->edge);
    text(583, 359, BODY, tr(T_VEHICLE_OUTSIDE_SHORT), p->low);
    outside(666, 353, BUTTON, p->ink);
    icon(FORWARD, 742, 353, p->accent);
}

void vehicle_layout(void)
{
    back_button();
    static const enum TextId labels[] = {T_VEHICLE_OVERVIEW, T_VEHICLE_TRIP, T_VEHICLE_ECO,
                                         T_VEHICLE_SENSORS};
    static const enum Page pages[] = {VEHICLE, TRIP, ECO, SENSORS};
    for (int i = 0; i < 4; ++i)
        button((LabRect){176 + i * 152, 88, 144, 52}, tr(labels[i]), GO, pages[i], ui.page == pages[i]);
}

static void car(void)
{
    const int x = 186, y = 247;
    Color shell = p->accent, glass = p->base;
    int lit = ui.vehicle.flags >= 0 && (ui.vehicle.flags & MICOM_LIGHTS);
    Color lights = lit ? RGB(255, 223, 134) : p->raised;
    round_fill((LabRect){x - 115, y + 44, 230, 7}, 3, p->edge);
    round_fill((LabRect){x - 60, y - 52, 120, 45}, 22, shell);
    for (int i = 0; i < 32; ++i)
        fill((LabRect){x - 46 - i / 2, y - 46 + i, 92 + i, 1}, glass);
    for (int d = -1; d <= 1; d += 2) {
        round_fill((LabRect){x + d * 69 - 12, y + 16, 24, 31}, 6, RGB(54, 75, 88));
        round_fill((LabRect){x + d * 80 - 12, y - 23, 24, 10}, 4, shell);
        line(x + d * 44, y - 48, x + d * 66, y - 10, 4, shell);
    }
    round_fill((LabRect){x - 86, y - 16, 172, 50}, 17, shell);
    round_fill((LabRect){x - 52, y + 17, 104, 13}, 6, glass);
    round_fill((LabRect){x - 27, y + 20, 54, 7}, 2, p->low);
    for (int d = -1; d <= 1; d += 2) {
        line(x + d * 71, y - 4, x + d * 46, y + 2, 4, lights);
        line(x + d * 42, y + 3, x + d * 12, y + 3, 2, glass);
        if (lit)
            for (int i = -1; i <= 1; ++i)
                line(x + d * 96, y - 3 + 9 * i, x + d * 124, y - 3 + 16 * i, 2, p->caution);
    }
    ring(x, y + 3, 7, 2, glass);
}

static void overview(void)
{
    panel((LabRect){24, 148, 324, 232});
    centered((LabRect){24, 159, 324, 26}, CAPTION, tr(T_VEHICLE_STATUS), p->low);
    car();
    centered((LabRect){24, 309, 324, 50}, TITLE,
             ui.vehicle.flags < 0 ? tr(T_UNAVAILABLE) :
             state(MICOM_IGNITION, T_VEHICLE_CONTACT_ON, T_VEHICLE_CONTACT_OFF), p->ink);
    for (int i = 0; i < 4; ++i) {
        int x = 358 + 214 * (i % 2), y = 148 + 120 * (i / 2);
        panel((LabRect){x, y, 204, 112});
        static const enum TextId labels[] = {T_VEHICLE_EXTERIOR, T_VEHICLE_LIGHTS, T_VEHICLE_FRONT_RADAR,
                                             T_VEHICLE_REAR_RADAR};
        centered((LabRect){x, y + 13, 204, 24}, BODY, tr(labels[i]), p->low);
        if (!i) {
            outside(x + 102, y + 70, DISPLAY, p->ink);
            continue;
        }
        int enabled = i == 2 ? ui.vehicle.front : ui.vehicle.rear;
        const char *label = i == 1 ? state(MICOM_LIGHTS, T_VEHICLE_LIGHTS_ON, T_VEHICLE_LIGHTS_OFF) :
                            enabled < 0 ? "--" : enabled ? tr(T_ENABLED) : tr(T_VEHICLE_NOT_REPORTED);
        centered((LabRect){x, y + 43, 204, 52}, TITLE, label, p->ink);
    }
}

static void sensors(void)
{
    const Vehicle *v = &ui.vehicle;
    char value[16] = "--", detail[24] = "";
    measure(0, tr(T_VEHICLE_LAST_SPEED), v->speed_tenths, v->trip.distance_unit == 0 ?
            "km/h" : v->trip.distance_unit == 1 ? "mph" : 0);
    for (int i = 0; i < 2; ++i) {
        append(value, "--");
        if (v->tilt[i] != TILT_UNKNOWN)
            append_number(value, v->tilt[i]);
        tile(i + 1, tr(i ? T_VEHICLE_TILT_2 : T_VEHICLE_TILT_1), value, tr(T_VEHICLE_DEGREES));
    }
    panel((LabRect){24, 268, 752, 112});
    text(46, 303, BODY, tr(T_VEHICLE_REMOTE_START), p->low);
    if (v->start_minutes >= 0) {
        append(append_number(value, v->start_minutes), " min");
        append_number(append(append(detail, tr(T_VEHICLE_CODE)), " "), v->start_program);
        text(46, 345, TITLE, value, p->ink);
        text(180, 343, BODY, detail, p->low);
    } else
        text(46, 345, TITLE, tr(T_UNAVAILABLE), p->ink);
    text(358, 311, BUTTON, tr(T_VEHICLE_NO_TIMESTAMP), p->caution);
    text(358, 343, BODY, tr(T_VEHICLE_SPEED_MAY_FREEZE), p->low);
}

void vehicle_draw(void)
{
    switch (ui.page) {
    case TRIP: trip(); break;
    case ECO: eco(); break;
    case SENSORS: sensors(); break;
    default: overview(); break;
    }
}
