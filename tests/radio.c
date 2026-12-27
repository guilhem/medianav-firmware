/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <limits.h>
#include <string.h>
#include "audio.h"

static unsigned char map[MICOM_SIZE];
static MicomAudio a;
static AudioCommand c;

static void channel(int band, unsigned khz, const char *label)
{
    map[4] = band;
    for (int i = 0; i < 4; i++)
        map[8+i] = khz >> (i * 8);
    assert(micom_audio(&a, map, sizeof map) == MICOM_OK);
    assert(a.station.khz == (label ? khz : 0));
    if (label) {
        char text[RADIO_LABEL];
        radio_frequency(text, khz);
        assert(!strcmp(text, label));
    }
}

static void mapping(void)
{
    assert(micom_flags(NULL, MICOM_SIZE) == -1 && micom_flags(map, MICOM_SIZE - 1) == -1);
    assert(micom_flags(map, MICOM_SIZE) == 0);
    map[0xb00] = 0xff;
    assert(micom_flags(map, MICOM_SIZE) == (MICOM_LIGHTS | MICOM_IGNITION));
    map[0xb00] = 2;
    assert(micom_flags(map, MICOM_SIZE) == MICOM_LIGHTS);
    assert(!micom_audio(&a, NULL, MICOM_SIZE) && a.source == -1);
    assert(!micom_audio(&a, map, MICOM_SIZE - 1) && a.volume == -1);
    assert(!micom_audio(&a, map, MICOM_SIZE + 1));
    map[0xaec] = 10;
    assert(!micom_audio(&a, map, MICOM_SIZE));
    map[0xaec] = 0;
    map[4] = 2;
    assert(!micom_audio(&a, map, MICOM_SIZE));
    map[0xaee] = 32;
    map[0xaf3] = 6;
    map[0xaf4] = 122;
    map[0xaf5] = 134;
    map[0xaf6] = 128;
    map[0xa8c] = 1;
    map[0xa8e] = 2;
    map[0xa93] = 12;
    map[0xa94] = 36;
    channel(0, 87500, "FM 87,5");
    assert(a.volume == -1 && a.preset == -1 && a.listed == -1);
    assert(a.setting[AUTO_VOLUME] == -1 && a.setting[FADER] == -1 && a.setting[BALANCE] == -1);
    assert(a.setting[BASS] == 128 && a.setting[RDS] == 1 && a.setting[REGIONAL] == -1);
    channel(0, 107950, "FM 107,95");
    channel(0, 108000, "FM 108,0");
    channel(0, 87450, NULL);
    channel(0, 108050, NULL);
    channel(0, 102001, NULL);
    channel(0, UINT_MAX, NULL);
    channel(1, 149, "149 kHz");
    channel(1, 283, "283 kHz");
    channel(1, 284, NULL);
    channel(1, 521, NULL);
    channel(1, 522, "522 kHz");
    channel(1, 1611, "1611 kHz");
    channel(1, 1612, NULL);
    channel(1, 103200, NULL);
    memcpy(map + 0xa97, " CAF\xc2   ", 8);
    memcpy(map + 0xaa3, "  M\x82t\x82o  \n en ville\rX", sizeof "  M\x82t\x82o  \n en ville\rX");
    memcpy(map + 0x0c, " CAF\xc2   ", 8);
    memcpy(map + 0xcc, "RADIO", 5);
    memcpy(map + 0xdc, "103.20MHz", 9);
    memset(map + 0xcc + 35 * 32, 0x82, 16);
    channel(0, 103200, "FM 103,2");
    assert(!strcmp(a.station.ps, "CAFÉ") && !strcmp(a.station.text, "Météo en ville"));
    assert(!strcmp(a.name[0], "CAFÉ") && !strcmp(a.name[12], "RADIO") && !strcmp(a.frequency[0], "103.20MHz"));
    assert(strlen(a.name[47]) == 32);
    map[0xa96] = 1;
    assert(micom_audio(&a, map, sizeof map) == MICOM_OK && !strcmp(a.station.ps, "CAF?"));
    memset(map + 0xa97, 0x82, 8);
    memset(map + 0xaa3, 0x82, 64);
    assert(micom_audio(&a, map, sizeof map) == MICOM_OK);
    assert(strlen(a.station.ps) == 16 && strlen(a.station.text) == 128);
    map[0xa8c] = 0;
    assert(micom_audio(&a, map, sizeof map) == MICOM_OK && !a.station.ps[0] && !a.station.text[0]);
    map[0xa8c] = 1;
    memcpy(map + 0x54c, "900kHz", 6);
    channel(1, 900, "900 kHz");
    assert(!a.station.ps[0] && !a.station.text[0] && !strcmp(a.name[0], "900kHz"));
    assert(!a.name[12][0] && !a.name[47][0]);
}

static int request(enum LabAction action, int arg)
{
    return audio_request(&c, (LabRequest){action, arg}, &a, 0);
}

static void confirmed(void)
{
    assert(c.status == 1);
    audio_update(&c, &a, 450);
    assert(!c.status);
}

static void commands(void)
{
    a = (MicomAudio){.source = -1};
    assert(!request(LAB_SOURCE, SRC_FM));
    a.source = 9;
    assert(!request(LAB_NAVIGATION, 0) && !request(LAB_STEP, 1));
    assert(!request(LAB_SOURCE, -1) && !request(LAB_SOURCE, 4));
    assert(request(LAB_SOURCE, SRC_AM) && c.code == 0x64 && !c.value && c.band == 1);
    assert(!request(LAB_SOURCE, SRC_USB));
    a.source = 0;
    audio_update(&c, &a, 50);
    assert(c.status == 1);
    a.band = 1;
    confirmed();
    assert(request(LAB_SOURCE, SRC_FM) && c.code == 0x65 && !c.value);
    a.band = 0;
    confirmed();
    assert(!request(LAB_SOURCE, SRC_FM) && !request(LAB_STEP, 1));
    a.station.khz = 102001;
    assert(!request(LAB_STEP, -1));
    a.station.khz = 87500;
    assert(!request(LAB_STEP, 2));
    assert(audio_request(&c, (LabRequest){LAB_STEP, -1}, &a, UINT_MAX - 100));
    assert(c.code == 0x6f && c.value == 108000);
    audio_update(&c, &a, 2398);
    assert(c.status == 1);
    audio_update(&c, &a, 2399);
    assert(c.status == -1);
    a.station.khz = 108000;
    audio_update(&c, &a, 2500);
    assert(!c.status && request(LAB_STEP, 1) && c.value == 87500);
    a.source = -1;
    audio_update(&c, &a, 2700);
    assert(!c.status);

    a.source = 0;
    a.volume = -1;
    assert(!request(LAB_VOLUME, 1));
    a.volume = 31;
    assert(!request(LAB_VOLUME, 1) && !request(LAB_VOLUME, INT_MIN));
    assert(request(LAB_SILENCE, 0) && c.code == 0x72 && !c.value);
    a.volume = 0;
    confirmed();
    assert(!request(LAB_VOLUME, -1) && !request(LAB_RESTORE, 32));
    assert(request(LAB_RESTORE, 15) && c.value == 15);
    a.volume = 15;
    confirmed();

    assert(request(LAB_SEEK, 1) && c.code == 0x6a && !c.value);
    audio_update(&c, &a, 9500);
    assert(c.status == 1);
    a.station.khz = 87550;
    confirmed();
    assert(!request(LAB_STORE, -1) && !request(LAB_STORE, 12) && !request(LAB_RECALL, 0));
    a.preset = a.listed = -1;
    assert(request(LAB_STORE, 11) && c.code == 0x70 && c.value == 11);
    a.preset = 11;
    audio_update(&c, &a, 100);
    assert(c.status == 1);
    strcpy(a.name[11], "TEST");
    confirmed();
    assert(!request(LAB_RECALL, 11) && !request(LAB_RECALL, 48));
    assert(request(LAB_SCAN, 0) && c.code == 0x6d);
    a.scanning = 1;
    confirmed();
    assert(!request(LAB_STEP, 1) && !request(LAB_STORE, 3));
    a.progress = 10;
    assert(!request(LAB_STOP_SCAN, 0));
    a.progress = 9;
    assert(request(LAB_STOP_SCAN, 0) && c.code == 0x6e);
    a.scanning = 0;
    confirmed();
    strcpy(a.name[47], "TEST");
    assert(request(LAB_RECALL, 47) && c.code == 0x6f && c.value == 47);
    a.listed = 35;
    confirmed();

    assert(!request(LAB_MORE, -1) && !request(LAB_LESS, SETTING_COUNT));
    for (int i = 0; i < SETTING_COUNT; ++i) {
        int low = i == AUTO_VOLUME || i >= RDS ? 0 : 123;
        int high = i == AUTO_VOLUME ? 5 : i >= RDS ? 1 : 133;
        a.setting[i] = -1;
        assert(!request(LAB_MORE, i));
        a.setting[i] = low;
        assert(!request(LAB_LESS, i));
        while (a.setting[i] < high) {
            assert(request(LAB_MORE, i));
            assert(c.code == (unsigned)(i < RDS ? 0x77 + i : 0x81 + i - RDS));
            assert(c.value == (unsigned)++a.setting[i]);
            confirmed();
        }
        assert(!request(LAB_MORE, i));
    }
}

int main(void)
{
    mapping();
    commands();
}
