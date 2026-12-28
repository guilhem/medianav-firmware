/* SPDX-License-Identifier: MIT */
#include <stdint.h>
#include "vehicle.h"

/* Observed Media Nav Evolution 9.1.3 layout. See the MediaNav Lab CAN bus notes. */
enum {
    CURRENT_SPEED = 0xb10, SECONDS = 0xb20, DAYS = 0xb24, CONSUMPTION_UNIT = 0xb28, DISTANCE_UNIT = 0xb2c,
    CONSUMPTION = 0xb30, DISTANCE = 0xb38, TOTAL = 0xb40, SPEED = 0xb48,
    ACCELERATION = 0xb50, GEAR = 0xb54, ANTICIPATION = 0xb58, OVERALL = 0xb5c,
    FREE_DISTANCE = 0xb60, START = 0xb68, PROGRAM = 0xb6c, TILT = 0xb70,
    FRONT = 0xb72, REAR = 0xb73, END = 0xb74
};

static unsigned word(const unsigned char *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24;
}

/* Rounds a shared double to tenths with integers only, so the CE build needs no float runtime.
   Returns -1 unless the result is above 0 and below limit. Zero is rejected because
   a lost frame, a reset and a mapping never written all look like that. */
static int tenths(const unsigned char *p, int limit)
{
    uint64_t bits = word(p) | (uint64_t)word(p + 4) << 32;
    unsigned exponent = bits >> 52; /* With the sign bit: negatives are 2048 and above. */
    /* Below 2^-5 rounds to zero. From 2^16, including NaN and infinity, is out of range. */
    if (exponent < 1023 - 5 || exponent > 1023 + 15)
        return -1;
    unsigned shift = 1023 + 52 - exponent;
    uint64_t mantissa = (bits & 0xfffffffffffffULL) | 1ULL << 52;
    int value = (int)((mantissa * 10 + (1ULL << (shift - 1))) >> shift);
    return value > 0 && value < limit ? value : -1;
}

#define AT(offset) (data + ((offset) - CURRENT_SPEED))

static void decode_trip(Trip *out, const unsigned char *data)
{
    /* A lost trip frame sets both units out of range, so require both. */
    unsigned consumption_unit = word(AT(CONSUMPTION_UNIT));
    unsigned distance_unit = word(AT(DISTANCE_UNIT));
    int distance = tenths(AT(DISTANCE), 131072);
    if (consumption_unit <= 5 && distance_unit <= 1 && distance > 0) {
        out->consumption_unit = (int)consumption_unit;
        out->distance_unit = (int)distance_unit;
        out->distance_tenths = distance;
        out->total_tenths = tenths(AT(TOTAL), consumption_unit >= 4 ? 327680 : 32768);
        out->consumption_tenths = tenths(AT(CONSUMPTION), 1022); /* 102.2 is the reset value. */
        out->speed_tenths = tenths(AT(SPEED), 4094);             /* 409.4 is the reset value. */
        int free_distance = tenths(AT(FREE_DISTANCE), 131072);
        if (free_distance <= distance)
            out->free_distance_tenths = free_distance;
    }

    unsigned seconds = word(AT(SECONDS)), days = word(AT(DAYS));
    if (seconds < 86400 && days < 1000 && (seconds || days))
        out->duration_s = (int)(days * 86400 + seconds);

    /* Overall 101 marks a reset. All four at zero means nothing was ever computed. */
    unsigned acceleration = word(AT(ACCELERATION)), gear = word(AT(GEAR));
    unsigned anticipation = word(AT(ANTICIPATION)), overall = word(AT(OVERALL));
    if (acceleration <= 100 && gear <= 100 && anticipation <= 100 && overall <= 100 &&
        (acceleration || gear || anticipation || overall)) {
        out->score_acceleration = (int)acceleration;
        out->score_gear = (int)gear;
        out->score_anticipation = (int)anticipation;
        out->score_overall = (int)overall;
    }
}

enum MicomResult vehicle_read(Vehicle *out, const volatile unsigned char *map, unsigned size)
{
    *out = (Vehicle){.trip = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1},
                     .flags = -1, .speed_tenths = -1, .front = -1, .rear = -1,
                     .tilt = {TILT_UNKNOWN, TILT_UNKNOWN}, .start_minutes = -1, .start_program = -1};
    if (!map || size != MICOM_SIZE)
        return MICOM_UNAVAILABLE;

    /* The manager takes no lock. Decode only a stable pair of samples. */
    unsigned char data[END - CURRENT_SPEED];
    int flags = micom_flags(map, size);
    for (unsigned i = 0; i < sizeof data; ++i)
        data[i] = map[CURRENT_SPEED + i];
    for (unsigned i = 0; i < sizeof data; ++i)
        if (data[i] != map[CURRENT_SPEED + i])
            return MICOM_RETRY;
    if (flags < 0 || flags != micom_flags(map, size))
        return MICOM_RETRY;
    out->flags = flags;
    decode_trip(&out->trip, data);
    if (out->trip.distance_unit >= 0)
        out->speed_tenths = tenths(AT(CURRENT_SPEED), 6554);

    unsigned minutes = word(AT(START));
    if (minutes > 0 && minutes < 2047 && *AT(PROGRAM) < 3) {
        out->start_minutes = (int)minutes;
        out->start_program = *AT(PROGRAM);
    }
    for (int i = 0; i < 2; ++i)
        if (*AT(TILT + i) >= 30 && *AT(TILT + i) <= 90)
            out->tilt[i] = *AT(TILT + i) - 60;
    /* Only the enabled flags are shared, never the obstacle distances. */
    if (*AT(FRONT) <= 1)
        out->front = *AT(FRONT);
    if (*AT(REAR) <= 1)
        out->rear = *AT(REAR);
    return MICOM_OK;
}

int vehicle_outside(unsigned value)
{
    int degrees = (int)value >> 8;
    int fahrenheit = (value & 255) == 2;
    /* The raw outside sensor spans -40..214 C. 0x1a2 means unavailable. */
    return degrees >= -40 && degrees <= (fahrenheit ? 417 : 214) ? degrees : TEMP_UNKNOWN;
}
