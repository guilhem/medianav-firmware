/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <limits.h>
#include <string.h>

#include "micom.h"

static void check_channel(unsigned khz, const char *label)
{
    unsigned char map[MICOM_SIZE] = {0};
    RadioStation station;
    for (unsigned i = 0; i < 4; i++)
        map[8 + i] = (unsigned char)(khz >> (i * 8));
    if (label) {
        char frequency[RADIO_LABEL];
        assert(micom_decode(&station, map, sizeof map) == MICOM_FM && station.khz == khz);
        radio_frequency(frequency, station.khz);
        assert(!strcmp(frequency, label));
    } else {
        assert(!micom_decode(&station, map, sizeof map) && !station.khz);
    }
}

int main(void)
{
    unsigned char car[MICOM_SIZE] = {0};
    assert(micom_flags(NULL, MICOM_SIZE) == -1 && micom_flags(car, MICOM_SIZE - 1) == -1);
    assert(micom_flags(car, MICOM_SIZE) == 0);
    car[0xb00] = 0xff;
    assert(micom_flags(car, MICOM_SIZE) == (MICOM_LIGHTS | MICOM_IGNITION));
    car[0xb00] = 2;
    assert(micom_flags(car, MICOM_SIZE) == MICOM_LIGHTS);
    Radio radio;
    radio_reset(&radio);
    assert(radio_current(&radio)->khz == 88400);
    radio_select(&radio, 2);
    radio_select(&radio, INT_MIN);
    radio_select(&radio, RADIO_PRESETS);
    assert(!strcmp(radio_current(&radio)->ps, "Rivage"));
    radio_select(&radio, 1);
    assert(!radio_current(&radio)->ps[0] && !radio_current(&radio)->text[0]);

    check_channel(87500, "FM 87,5");
    check_channel(107950, "FM 107,95");
    check_channel(108000, "FM 108,0");
    check_channel(87450, NULL);
    check_channel(108050, NULL);
    check_channel(102001, NULL);
    check_channel(UINT_MAX, NULL);

    unsigned char map[MICOM_SIZE] = {[8] = 0x20, [9] = 0x93, [10] = 1, [0xa8c] = 1};
    RadioStation station;
    memcpy(map + 0xa97, " CAF\xc2   ", 8);
    memcpy(map + 0xaa3, "  M\x82t\x82o  \n en ville\rX", sizeof "  M\x82t\x82o  \n en ville\rX");
    assert(micom_decode(&station, map, sizeof map) == MICOM_FM);
    assert(!strcmp(station.ps, "CAFÉ") && !strcmp(station.text, "Météo en ville"));
    radio_observe(&radio, &station);
    radio_select(&radio, 0);
    map[0xa96] = 1;
    assert(micom_decode(&station, map, sizeof map) == MICOM_FM);
    assert(!strcmp(station.ps, "CAF?") && !strcmp(radio_current(&radio)->ps, "CAFÉ"));

    memset(map + 0xa97, 0x82, 8);
    memset(map + 0xaa3, 0x82, 64);
    assert(micom_decode(&station, map, sizeof map) == MICOM_FM);
    assert(strlen(station.ps) == 16 && strlen(station.text) == 128);
    map[0xa8c] = 0;
    assert(micom_decode(&station, map, sizeof map) == MICOM_FM);
    assert(station.khz == 103200 && !station.ps[0] && !station.text[0]);
    map[0xa8c] = 1;
    map[4] = 1;
    assert(!micom_decode(&station, map, sizeof map));
    assert(!station.khz && !station.ps[0] && !station.text[0]);
    assert(!micom_decode(&station, NULL, sizeof map));
    assert(!micom_decode(&station, map, sizeof map - 1));
    assert(!micom_decode(&station, map, sizeof map + 1));
    radio_observe(&radio, &station);
    assert(!radio_current(&radio)->khz);
}
