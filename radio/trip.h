/* SPDX-License-Identifier: MIT */
#ifndef RADIO_TRIP_H
#define RADIO_TRIP_H

#include "micom.h"

enum TripResult { TRIP_RETRY = -1, TRIP_UNAVAILABLE, TRIP_OK };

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

/* Reads a MgrMcmShm view of MICOM_SIZE bytes. Never writes to it.
   TRIP_OK means at least one field is available. It does not mean the values are recent:
   the mapping has no timestamp, and duration and scores can be restored from an earlier trip.
   TRIP_RETRY means the data changed during the read; every field is then -1. */
enum TripResult trip_read(Trip *out, const volatile unsigned char *map, unsigned size);

#endif
