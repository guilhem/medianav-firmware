/* SPDX-License-Identifier: MIT */
#include "radio.h"

/* Fictional services, including one with no RDS. */
static const RadioStation demo[RADIO_PRESETS] = {
    {88400, "Aurore", "Le réveil en direct"},
    {94700, "", ""},
    {103200, "Rivage", "Le journal de la région"},
};

void radio_reset(Radio *radio)
{
    radio->preset = 0;
    for (int i = 0; i < RADIO_PRESETS; i++) {
        RadioPreset *preset = &radio->presets[i];
        preset->station = &demo[i];
        char *label = preset->label;
        if (demo[i].ps[0]) {
            for (const char *s = demo[i].ps; *s; s++)
                *label++ = *s;
            *label++ = ' ';
        }
        radio_frequency(label, demo[i].khz);
    }
}

void radio_select(Radio *radio, int preset)
{
    if (radio->preset >= 0 && (unsigned)preset < RADIO_PRESETS)
        radio->preset = preset;
}

void radio_observe(Radio *radio, const RadioStation *station)
{
    radio->preset = -1;
    radio->received = *station;
    radio->received.ps[sizeof station->ps - 1] = 0;
    radio->received.text[sizeof station->text - 1] = 0;
}

const RadioStation *radio_current(const Radio *radio)
{
    return radio->preset < 0 ? &radio->received : radio->presets[radio->preset].station;
}

void radio_frequency(char label[RADIO_LABEL], unsigned khz)
{
    char *p = label;
    *p++ = 'F';
    *p++ = 'M';
    *p++ = ' ';
    if (khz >= 100000)
        *p++ = '1';
    *p++ = '0' + khz / 10000 % 10;
    *p++ = '0' + khz / 1000 % 10;
    *p++ = ',';
    *p++ = '0' + khz / 100 % 10;
    if (khz % 100)
        *p++ = '0' + khz / 10 % 10;
    *p = 0;
}
