/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include <string.h>
#include "preferences.h"
#include "view.h"

static uint32_t checksum(const unsigned char *data)
{
    uint32_t crc = 0xffffffffu;
    for (int i = 0; i < 12; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

Preferences preferences_capture(unsigned sequence)
{
    /* Each nibble is validated separately. Existing clock-only records select French. */
    Preferences record = {{'M', 'N', 'P', 1, sequence, sequence >> 8,
                           ui.theme, ui.language << 4 | ui.twelve, ui.clock_offset, ui.clock_offset >> 8,
                           ui.volume, ui.unmuted}};
    uint32_t crc = checksum(record.bytes);
    for (int i = 0; i < 4; ++i)
        record.bytes[12 + i] = crc >> (8 * i);
    return record;
}

static int word(const unsigned char *data)
{
    return data[0] | data[1] << 8;
}

int preferences_sequence(const Preferences *record)
{
    const unsigned char *b = record->bytes;
    if (memcmp(b, "MNP\1", 4) || b[6] > 2 || (b[7] >> 4) >= LANG_COUNT ||
        (b[7] & 15) > 1 || word(b + 8) >= 1440 ||
        b[10] > 10 || !b[11] || b[11] > 10 || (b[10] && b[10] != b[11]))
        return -1;
    uint32_t crc = word(b + 12) | (uint32_t)word(b + 14) << 16;
    return checksum(b) == crc ? word(b + 4) : -1;
}

void preferences_restore(const Preferences *record)
{
    if (preferences_sequence(record) < 0)
        return;
    const unsigned char *b = record->bytes;
    ui.theme = b[6];
    ui.language = b[7] >> 4;
    ui.twelve = b[7] & 15;
    ui.clock_offset = word(b + 8);
    ui.volume = b[10];
    ui.unmuted = b[11];
}

int preferences_error(int failed)
{
    int changed = ui.save_error != failed;
    ui.save_error = failed;
    return changed;
}
