/* SPDX-License-Identifier: MIT */
#ifndef VEHICLE_H
#define VEHICLE_H

#include "micom.h"

/* Every field is -1 when unavailable. "_tenths" fields are the value times 10. */
typedef struct {
    int distance_unit;    /* 0 km (speed in km/h), 1 miles (mph) */
    int consumption_unit; /* 0 l/100 km, 1 km/l, 2 MPG US, 3 MPG UK, 4 kWh/100 km, 5 miles/kWh */
    int distance_tenths;
    /* Litres for units 0 and 1, kWh for 4 and 5. Not established for MPG units. */
    int total_tenths;
    int consumption_tenths; /* Average, in consumption_unit. */
    int speed_tenths;       /* Average. */
    int duration_s;         /* Running time of the head unit since the trip reset. */
    int score_acceleration, score_gear, score_anticipation, score_overall; /* 0 to 100 */
    int free_distance_tenths; /* Distance without consumption, in distance_unit. */
} Trip;

/* Observations only. No value (including zero) establishes that the car is parked. */
typedef struct {
    Trip trip;
    int flags; /* MICOM_LIGHTS | MICOM_IGNITION, -1 if unavailable */
    int speed_tenths, front, rear;
    int tilt[2]; /* Signed degrees, TILT_UNKNOWN when missing. Axis order is unknown. */
    int start_minutes, start_program;
} Vehicle;
enum { TILT_UNKNOWN = 127, TEMP_UNKNOWN = 0x1a2 };
int vehicle_outside(unsigned value); /* Signed temperature in the reported unit, or TEMP_UNKNOWN. */

/* Read-only MgrMcmShm. The manager may restore untimestamped data from older trips.
   On MICOM_RETRY discard the sample. On MICOM_UNAVAILABLE clear the display. */
enum MicomResult vehicle_read(Vehicle *out, const volatile unsigned char *map, unsigned size);

#endif
