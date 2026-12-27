/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <limits.h>
#include <string.h>

#include "audio.h"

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

static void check_audio(void)
{
    unsigned char map[MICOM_SIZE] = {[0xaec] = 9, [0xaee] = 15};
    MicomAudio a;
    AudioCommand c = {0};
    assert(!micom_audio(&a, NULL, MICOM_SIZE) && a.source == -1);
    assert(!micom_audio(&a, map, MICOM_SIZE - 1));
    assert(!audio_request(&c, LAB_SOURCE_FM, a, 0));
    assert(micom_audio(&a, map, MICOM_SIZE) && a.source == 9 && a.volume == 15);
    assert(!audio_request(&c, LAB_NAVIGATION, a, 0));
    assert(!audio_request(&c, LAB_FM_UP, a, 0));
    assert(audio_request(&c, LAB_SOURCE_FM, a, 0) && c.code == 0x64 && !c.value);
    assert(!audio_request(&c, LAB_SOURCE_USB, a, 1));
    a.source = 0;
    audio_update(&c, a, 50);
    assert(!c.status && !audio_request(&c, LAB_SOURCE_FM, a, 60));
    a.band = 1;
    assert(audio_request(&c, LAB_SOURCE_FM, a, 70) && c.code == 0x65 && !c.value);
    audio_update(&c, a, 80);
    assert(c.status == 1);
    a.band = 0;
    audio_update(&c, a, 90);
    assert(!c.status && !audio_request(&c, LAB_FM_UP, a, 100));
    a.khz = 102001;
    assert(!audio_request(&c, LAB_FM_DOWN, a, 100));
    a.khz = 87500;
    assert(audio_request(&c, LAB_FM_DOWN, a, UINT_MAX - 100));
    assert(c.code == 0x6f && c.value == 108000);
    audio_update(&c, a, 2398);
    assert(c.status == 1);
    audio_update(&c, a, 2399);
    assert(c.status == -1);
    a.khz = 108000;
    audio_update(&c, a, 2500); /* A late completion replaces the timeout. */
    assert(!c.status && audio_request(&c, LAB_FM_UP, a, 2600) && c.value == 87500);
    a.source = -1;
    audio_update(&c, a, 2700);
    assert(!c.status);

    map[0xaec] = 10;
    assert(!micom_audio(&a, map, MICOM_SIZE) && a.source == -1);
    map[0xaec] = 1;
    map[0xaee] = 32;
    assert(micom_audio(&a, map, MICOM_SIZE) && a.volume == -1);
    assert(!audio_request(&c, LAB_VOLUME_UP, a, 0));
    a.volume = 31;
    assert(!audio_request(&c, LAB_VOLUME_UP, a, 0));
    a.volume = 0;
    assert(!audio_request(&c, LAB_VOLUME_DOWN, a, 0));
    assert(audio_request(&c, LAB_VOLUME_UP, a, 0) && c.code == 0x72 && c.value == 1);
    audio_update(&c, a, 200);
    assert(c.status == 1);
    a.volume = 1;
    audio_update(&c, a, 300);
    assert(!c.status);
}

int main(void)
{
    check_audio();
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
